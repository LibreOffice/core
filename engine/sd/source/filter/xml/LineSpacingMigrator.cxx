/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <LineSpacingMigrator.hxx>

#include <comphelper/scopeguard.hxx>
#include <sal/log.hxx>

#include <editeng/editdata.hxx>
#include <editeng/editobj.hxx>
#include <editeng/eeitem.hxx>
#include <editeng/fontitem.hxx>
#include <editeng/lspcitem.hxx>
#include <editeng/outlobj.hxx>

#include <svx/sdr/properties/properties.hxx>
#include <svx/sdtfchim.hxx>
#include <svx/svddef.hxx>
#include <svx/svdotable.hxx>
#include <svx/svdotext.hxx>
#include <svx/svdtext.hxx>

#include <com/sun/star/beans/XPropertySet.hpp>

#include <vcl/font.hxx>
#include <vcl/metric.hxx>

#include <Outliner.hxx>
#include <drawdoc.hxx>

namespace sd
{
namespace
{
constexpr double constFontIndependentBase = 1.2;

// Arbitrary font height for metric queries. Exact value doesn't matter.
constexpr sal_Int32 constReferenceHeight = 2048;

bool hasCharacters(const EditTextObject& rEditText)
{
    for (sal_Int32 nParagraph = 0; nParagraph < rEditText.GetParagraphCount(); ++nParagraph)
    {
        if (rEditText.HasText(nParagraph))
            return true;
    }
    return false;
}
}

void LineSpacingMigrator::migrate(SdDrawDocument* pDocument)
{
    auto pMigrator = std::make_shared<LineSpacingMigrator>();
    pMigrator->mpOutliner = pDocument->GetInternalOutliner();

    ModelTraverser aTraverser(pDocument, { .mbMasterPages = true });
    aTraverser.addNodeHandler(pMigrator);
    aTraverser.traverse();
}

void LineSpacingMigrator::handleSdrObject(SdrObject* pObject)
{
    // Laying the text out again makes a text frame grow, and a page answers a shape that grows
    // by letting go of the placeholder it stands for, as it does when the user resizes one by
    // hand. The shape keeps the page it listened to before.
    SdrObjUserCall* pUserCall = pObject->GetUserCall();

    if (auto pTableObject = dynamic_cast<sdr::table::SdrTableObj*>(pObject))
        migrateTable(pTableObject);
    else if (SdrTextObj* pTextObject = DynCastSdrTextObj(pObject))
        migrateShape(pTextObject);

    if (pUserCall && pObject->GetUserCall() != pUserCall)
        pObject->SetUserCall(pUserCall);
}

double LineSpacingMigrator::getConversionFactor(const OUString& rFontName)
{
    auto it = maFactorCache.find(rFontName);
    if (it != maFactorCache.end())
        return it->second;

    vcl::Font aFont(rFontName, Size(0, constReferenceHeight));
    mpVirtualDevice->SetFont(aFont);

    FontMetric aMetric = mpVirtualDevice->GetFontMetric();

    double fRatio = 0.0;
    if (rFontName == u"Carlito")
    {
        // For backwards compatibility with different Carlito versions it's best to use
        // the hhea metrics. That way the opening the document will not use different line
        // spacing for existing shapes as long as it is opened with same font version.
        fRatio = mpVirtualDevice->GetHheaLineHeightRatio();
    }
    else
    {
        double fLineHeight = aMetric.GetAscent() + aMetric.GetDescent();
        if (fLineHeight > 0 && constReferenceHeight > 0)
            fRatio = fLineHeight / constReferenceHeight;
    }

    double fFactor = (fRatio > 0.0) ? fRatio / constFontIndependentBase : 0.0;
    maFactorCache[rFontName] = fFactor;

    SAL_INFO("sd.filter", "Computed line spacing conversion for '"
                              << rFontName << "': metric ratio=" << fRatio
                              << ", conversion factor=" << fFactor);
    return fFactor;
}

void LineSpacingMigrator::migrateShape(SdrTextObj* pTextObject)
{
    // Already using font independent line spacing
    if (pTextObject->GetMergedItem(SDRATTR_TEXT_USEFIXEDCELLHEIGHT).GetValue())
        return;

    OutlinerParaObject* pOutlinerParaObject = pTextObject->GetOutlinerParaObject();
    if (!pOutlinerParaObject)
        return;

    const OUString& rShapeFont = pTextObject->GetMergedItem(EE_CHAR_FONTINFO).GetFamilyName();
    std::optional<OutlinerParaObject> oMigrated = migrateText(*pOutlinerParaObject, rShapeFont);
    if (oMigrated)
    {
        // The font independent line spacing flag belongs to the shape alone, so it goes
        // straight into the shape's own attributes. A shape that is told about an attribute
        // change copies the attributes of its first paragraph onto itself, and those belong
        // to that paragraph.
        pTextObject->GetProperties().SetObjectItemDirect(SdrTextFixedCellHeightItem(true));
        pTextObject->SetOutlinerParaObject(std::move(oMigrated));
    }
}

void LineSpacingMigrator::migrateTable(sdr::table::SdrTableObj* pTableObject)
{
    // Each cell has its own text and its own font independent line spacing flag, and the flag
    // is saved with the cell style. The text index of a cell is row * column count + column.
    cpo::uno::Reference<css::table::XTable> xTable = pTableObject->getTable();
    const sal_Int32 nColumnCount = pTableObject->getColumnCount();
    if (!xTable.is() || nColumnCount <= 0)
        return;

    // The table holds back its layout while it is locked, and lays itself out once on unlock.
    pTableObject->uno_lock();
    comphelper::ScopeGuard aUnlockGuard([pTableObject] { pTableObject->uno_unlock(); });

    for (sal_Int32 nText = 0; nText < pTableObject->getTextCount(); ++nText)
    {
        SdrText* pCell = pTableObject->getText(nText);
        if (!pCell || pCell->GetItemSet().Get(SDRATTR_TEXT_USEFIXEDCELLHEIGHT).GetValue())
            continue;

        // An empty cell keeps its line spacing. Its first line is laid out without the
        // proportional line spacing, so in font independent mode the empty cell would be taller.
        OutlinerParaObject* pOutlinerParaObject = pCell->GetOutlinerParaObject();
        if (!pOutlinerParaObject || !hasCharacters(pOutlinerParaObject->GetTextObject()))
            continue;

        const OUString& rCellFont = pCell->GetItemSet().Get(EE_CHAR_FONTINFO).GetFamilyName();
        std::optional<OutlinerParaObject> oMigrated = migrateText(*pOutlinerParaObject, rCellFont);
        if (!oMigrated)
            continue;

        cpo::uno::Reference<css::beans::XPropertySet> xCell(
            xTable->getCellByPosition(nText % nColumnCount, nText / nColumnCount),
            cpo::uno::UNO_QUERY);
        if (!xCell.is())
            continue;
        // A cell property set on a cell also copies the attributes of its first paragraph into
        // the cell, and those then override later edits of the paragraph. While the flag is set,
        // the cell holds only an empty paragraph with no attributes, so it gets the flag alone.
        pCell->RemoveOutlinerParaObject();
        xCell->setPropertyValue(u"FontIndependentLineSpacing"_ustr, cpo::uno::Any(true));
        pCell->SetOutlinerParaObject(std::move(oMigrated));
    }
}

std::optional<OutlinerParaObject>
LineSpacingMigrator::migrateText(const OutlinerParaObject& rOutlinerParaObject,
                                 const OUString& rFontName)
{
    double fShapeFactor = getConversionFactor(rFontName);

    mpOutliner->Clear();
    mpOutliner->SetText(rOutlinerParaObject);

    bool bModified = false;
    const sal_Int32 nParagraphCount = mpOutliner->GetParagraphCount();
    for (sal_Int32 nParagraph = 0; nParagraph < nParagraphCount; ++nParagraph)
    {
        if (migrateParagraph(rOutlinerParaObject, nParagraph, fShapeFactor))
            bModified = true;
    }

    std::optional<OutlinerParaObject> oMigrated;
    if (bModified)
        oMigrated = mpOutliner->CreateParaObject(0, nParagraphCount);
    mpOutliner->Clear();
    return oMigrated;
}

bool LineSpacingMigrator::migrateParagraph(const OutlinerParaObject& rOutlinerParaObject,
                                           sal_Int32 nParagraph, double fShapeFactor)
{
    SfxItemSet aAttrs(mpOutliner->GetParaAttribs(nParagraph));

    const SvxLineSpacingItem& rLineSpacing = aAttrs.Get(EE_PARA_SBL);
    if (rLineSpacing.GetLineSpaceRule() != SvxLineSpaceRule::Auto)
        return false;

    sal_uInt16 nOldProportion = 100;
    if (rLineSpacing.GetInterLineSpaceRule() == SvxInterLineSpaceRule::Off)
        nOldProportion = 100;
    else if (rLineSpacing.GetInterLineSpaceRule() == SvxInterLineSpaceRule::Prop)
        nOldProportion = rLineSpacing.GetPropLineSpace();
    else
        return false;

    double fFactor = fShapeFactor;
    const EditTextObject& rEditText = rOutlinerParaObject.GetTextObject();
    std::vector<EECharAttrib> aCharAttribs;
    rEditText.GetCharAttribs(nParagraph, aCharAttribs);
    for (const auto& rAttrib : aCharAttribs)
    {
        if (rAttrib.pAttr->Which() == EE_CHAR_FONTINFO
            || rAttrib.pAttr->Which() == EE_CHAR_FONTINFO_CJK
            || rAttrib.pAttr->Which() == EE_CHAR_FONTINFO_CTL)
        {
            const auto* pFont = static_cast<const SvxFontItem*>(rAttrib.pAttr);
            double fCharFactor = getConversionFactor(pFont->GetFamilyName());
            if (fCharFactor > 0.0)
                fFactor = fCharFactor;
            break;
        }
    }

    if (fFactor <= 0.0)
        return false;

    sal_uInt16 nNewProportion = sal_uInt16(std::lround(nOldProportion * fFactor));
    if (nNewProportion == 0)
        nNewProportion = 1;

    SAL_INFO("sd.filter", "Migrating paragraph " << nParagraph << " line spacing from "
                                                 << nOldProportion << "% to font-independent "
                                                 << nNewProportion << "%");

    SvxLineSpacingItem aNewLineSpacing(rLineSpacing);
    aNewLineSpacing.SetPropLineSpace(nNewProportion);
    aAttrs.Put(aNewLineSpacing);
    mpOutliner->SetParaAttribs(nParagraph, aAttrs);
    return true;
}

} // namespace sd

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
