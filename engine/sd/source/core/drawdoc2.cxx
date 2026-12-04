/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * This file incorporates work covered by the following license notice:
 *
 *   Licensed to the Apache Software Foundation (ASF) under one or more
 *   contributor license agreements. See the NOTICE file distributed
 *   with this work for additional information regarding copyright
 *   ownership. The ASF licenses this file to you under the Apache
 *   License, Version 2.0 (the "License"); you may not use this file
 *   except in compliance with the License. You may obtain a copy of
 *   the License at http://www.apache.org/licenses/LICENSE-2.0 .
 */

#include <algorithm>
#include <unordered_set>
#include <utility>
#include <basegfx/numeric/ftools.hxx>
#include <o3tl/unit_conversion.hxx>
#include <vcl/settings.hxx>

#include <sal/log.hxx>
#include <tools/debug.hxx>
#include <sfx2/printer.hxx>
#include <editeng/paperinf.hxx>
#include <svx/svdopage.hxx>
#include <svx/svdoole2.hxx>
#include <svx/svdundo.hxx>
#include <svx/svdoedge.hxx>
#include <vcl/svapp.hxx>
#include <editeng/eeitem.hxx>
#include <editeng/editobj.hxx>
#include <editeng/fieldupdater.hxx>
#include <editeng/langitem.hxx>
#include <svl/itempool.hxx>
#include <editeng/flditem.hxx>

#include <sfx2/linkmgr.hxx>
#include <svx/svdoutl.hxx>
#include <svx/svdlayer.hxx>

#include <svx/svditer.hxx>
#include <comphelper/kit.hxx>
#include <comphelper/scopeguard.hxx>
#include <xmloff/autolayout.hxx>

#include <sdresid.hxx>
#include <drawdoc.hxx>
#include <SlideLinkManager.hxx>
#include <SlideSectionManager.hxx>
#include <UndoSlideSection.hxx>
#include <sdpage.hxx>
#include <strings.hrc>
#include <glob.hxx>
#include <stlpool.hxx>
#include <anminfo.hxx>
#include <undo/undomanager.hxx>
#include <sfx2/kit/helper.hxx>
#include <unomodel.hxx>
#include <svx/constructhelper.hxx>

#include <svx/strings.hrc>
#include <svx/svdobj.hxx>
#include <svx/svdotext.hxx>
#include <svx/svdtext.hxx>
#include <svx/sxekitm.hxx>
#include <svx/xlnedit.hxx>
#include <svx/xlnedwit.hxx>
#include <editeng/outlobj.hxx>
#include <com/sun/star/text/textfield/Type.hpp>
#include <tools/json_writer.hxx>

#include <DrawDocShell.hxx>
#include <ViewShell.hxx>
#include <DrawViewShell.hxx>

#include <COKit/COKit.hxx>
#include "PageListWatcher.hxx"
#include <strings.hxx>
#include <unokywds.hxx>

using namespace ::sd;

const ::tools::Long PRINT_OFFSET = 30;       // see /svx/source/dialog/page.cxx

using namespace com::sun::star;

// Looks up an object by name
SdrObject* SdDrawDocument::GetObj(std::u16string_view rObjName) const
{
    SdrObject* pObj = nullptr;
    SdrObject* pObjFound = nullptr;
    const SdPage* pPage = nullptr;

    // First search in all pages
    sal_uInt16 nPage = 0;
    const sal_uInt16 nMaxPages = GetPageCount();

    while (nPage < nMaxPages && !pObjFound)
    {
        pPage = static_cast<const SdPage*>( GetPage(nPage) );
        SdrObjListIter aIter(pPage, SdrIterMode::DeepWithGroups);

        while (aIter.IsMore() && !pObjFound)
        {
            pObj = aIter.Next();

            if( ( pObj->GetName() == rObjName ) ||
                ( SdrInventor::Default == pObj->GetObjInventor() &&
                  SdrObjKind::OLE2 == pObj->GetObjIdentifier() &&
                  rObjName == static_cast< SdrOle2Obj* >( pObj )->GetPersistName() ) )
            {
                pObjFound = pObj;
            }
        }

        nPage++;
    }

    // If it couldn't be found, look through all master pages
    nPage = 0;
    const sal_uInt16 nMaxMasterPages = GetMasterPageCount();

    while (nPage < nMaxMasterPages && !pObjFound)
    {
        pPage = static_cast<const SdPage*>( GetMasterPage(nPage) );
        SdrObjListIter aIter(pPage, SdrIterMode::DeepWithGroups);

        while (aIter.IsMore() && !pObjFound)
        {
            pObj = aIter.Next();

            if( ( pObj->GetName() == rObjName ) ||
                ( SdrInventor::Default == pObj->GetObjInventor() &&
                  SdrObjKind::OLE2 == pObj->GetObjIdentifier() &&
                  rObjName == static_cast< SdrOle2Obj* >( pObj )->GetPersistName() ) )
            {
                pObjFound = pObj;
            }
        }

        nPage++;
    }

    return pObjFound;
}

// Find SdPage by name
sal_uInt16 SdDrawDocument::GetPageByName(std::u16string_view rPgName, bool& rbIsMasterPage) const
{
    const SdPage* pPage = nullptr;
    sal_uInt16 nPage = 0;
    const sal_uInt16 nMaxPages = GetPageCount();
    sal_uInt16 nPageNum = SDRPAGE_NOTFOUND;

    rbIsMasterPage = false;

    // Search all regular pages and all notes pages (handout pages are
    // ignored)
    while (nPage < nMaxPages && nPageNum == SDRPAGE_NOTFOUND)
    {
        pPage = static_cast<const SdPage*>(GetPage(nPage));

        if (pPage != nullptr
            && pPage->GetPageKind() != PageKind::Handout
            && pPage->GetName() == rPgName)
        {
            nPageNum = nPage;
        }

        nPage++;
    }

    // Search all master pages when not found among non-master pages
    const sal_uInt16 nMaxMasterPages = GetMasterPageCount();
    nPage = 0;

    while (nPage < nMaxMasterPages && nPageNum == SDRPAGE_NOTFOUND)
    {
        pPage = static_cast<const SdPage*>(GetMasterPage(nPage));

        if (pPage && pPage->GetName() == rPgName)
        {
            nPageNum = nPage;
            rbIsMasterPage = true;
        }

        nPage++;
    }

    return nPageNum;
}

bool SdDrawDocument::IsPageNameUnique( std::u16string_view rPgName ) const
{
    sal_uInt16 nCount = 0;
    const SdPage* pPage = nullptr;

    // Search all regular pages and all notes pages (handout pages are ignored)
    sal_uInt16 nPage = 0;
    sal_uInt16 nMaxPages = GetPageCount();
    while (nPage < nMaxPages)
    {
        pPage = static_cast<const SdPage*>(GetPage(nPage));

        if (pPage && pPage->GetName() == rPgName && pPage->GetPageKind() != PageKind::Handout)
            nCount++;

        nPage++;
    }

    // Search all master pages
    nPage = 0;
    nMaxPages = GetMasterPageCount();
    while (nPage < nMaxPages)
    {
        pPage = static_cast<const SdPage*>(GetMasterPage(nPage));

        if (pPage && pPage->GetName() == rPgName)
            nCount++;

        nPage++;
    }

    return nCount == 1;
}

SdPage* SdDrawDocument::GetSdPage(sal_uInt16 nPgNum, PageKind ePgKind) const
{
    return mpDrawPageListWatcher->GetSdPage(ePgKind, sal_uInt32(nPgNum));
}

SdPage* SdDrawDocument::GetPageByGuid(const tools::Guid& rGuid)
{
    for (sal_uInt16 nPage = 0, nCount = GetPageCount(); nPage < nCount; ++nPage)
    {
        SdPage* pPage = static_cast<SdPage*>(GetPage(nPage));
        if (pPage->GetGuid() == rGuid)
            return pPage;
    }

    for (sal_uInt16 nPage = 0, nCount = GetMasterPageCount(); nPage < nCount; ++nPage)
    {
        SdPage* pPage = static_cast<SdPage*>(GetMasterPage(nPage));
        if (pPage->GetGuid() == rGuid)
            return pPage;
    }

    return nullptr;
}

void SdDrawDocument::EnsureUniquePageGuid(SdPage& rPage)
{
    // A copy of a page starts out holding the identifier of its source, so it gets a fresh
    // one when the source is part of the same document. That keeps the identifiers of a
    // document unique.
    SdPage* pHolder = GetPageByGuid(rPage.GetGuid());
    if (pHolder && pHolder != &rPage)
        rPage.SetGuid(tools::Guid(tools::Guid::Generate));
}

sal_uInt16 SdDrawDocument::GetSdPageCount(PageKind ePgKind) const
{
    return static_cast<sal_uInt16>(mpDrawPageListWatcher->GetSdPageCount(ePgKind));
}

SdPage* SdDrawDocument::GetMasterSdPage(sal_uInt16 nPgNum, PageKind ePgKind)
{
    return mpMasterPageListWatcher->GetSdPage(ePgKind, sal_uInt32(nPgNum));
}

sal_uInt16 SdDrawDocument::GetMasterSdPageCount(PageKind ePgKind) const
{
    return static_cast<sal_uInt16>(mpMasterPageListWatcher->GetSdPageCount(ePgKind));
}

sal_uInt16 SdDrawDocument::GetActiveSdPageCount() const
{
    return static_cast<sal_uInt16>(mpDrawPageListWatcher->GetVisibleSdPageCount());
}

// Adapt the page numbers that are registered in the page objects of the notes
// pages
void SdDrawDocument::UpdatePageObjectsInNotes(sal_uInt16 nStartPos)
{
    sal_uInt16  nPageCount  = GetPageCount();
    SdPage* pPage       = nullptr;

    for (sal_uInt16 nPage = nStartPos; nPage < nPageCount; nPage++)
    {
        pPage = static_cast<SdPage*>( GetPage(nPage) );

        // If this is a notes page, find its page object and correct the page
        // number
        if (pPage && pPage->GetPageKind() == PageKind::Notes)
        {
            for (const rtl::Reference<SdrObject>& pObj : *pPage)
            {
                if (pObj->GetObjIdentifier() == SdrObjKind::Page &&
                    pObj->GetObjInventor() == SdrInventor::Default)
                {
                    // The page object is the preceding page (drawing page)
                    SAL_WARN_IF(!nStartPos, "sd", "Position of notes page must not be 0.");

                    SAL_WARN_IF(nPage <= 1, "sd", "Page object must not be a handout.");

                    if (nStartPos > 0 && nPage > 1)
                        static_cast<SdrPageObj*>(pObj.get())->SetReferencedPage(GetPage(nPage - 1));
                }
            }
        }
    }
}

namespace
{
class SvxFieldItemUpdater_BaseProperties final : public editeng::SvxFieldItemUpdater
{
    sdr::properties::BaseProperties& mrProps;

public:
    SvxFieldItemUpdater_BaseProperties(sdr::properties::BaseProperties& rProps)
        : mrProps(rProps) {}

    virtual void SetItem(const SvxFieldItem& rNew) override
    {
        mrProps.SetObjectItem(rNew);
    }
};
}

static void UpdatePageRelativeURLs(SdrObject& rObj, const std::function<void(const SvxFieldItem & rFieldItem, editeng::SvxFieldItemUpdater& rFieldItemUpdater)>& rItemCallback)
{
    if (SdrObjList* pChildrenObjs = rObj.getChildrenOfSdrObject())
    {
        for (const rtl::Reference<SdrObject>& pSubObj : *pChildrenObjs)
            UpdatePageRelativeURLs(*pSubObj, rItemCallback);
    }

    // cannot call GetObjectItemSet on a group
    if (rObj.GetObjIdentifier() != SdrObjKind::Group)
    {
        sdr::properties::BaseProperties& rProps = rObj.GetProperties();
        const SfxItemSet& rSet = rProps.GetObjectItemSet();
        if (const SvxFieldItem* pFieldItem = rSet.GetItemIfSet(EE_FEATURE_FIELD))
        {
            SvxFieldItemUpdater_BaseProperties aItemUpdater(rProps);
            rItemCallback(*pFieldItem, aItemUpdater);
        }
    }

    SdrTextObj* pTxtObj = DynCastSdrTextObj(&rObj);
    if (!pTxtObj)
        return;
    OutlinerParaObject* pOutlinerParagraphObject = pTxtObj->GetOutlinerParaObject();
    if (!pOutlinerParagraphObject)
        return;
    EditTextObject& aEdit = const_cast<EditTextObject&>(pOutlinerParagraphObject->GetTextObject());
    aEdit.GetFieldUpdater().UpdatePageRelativeURLs(rItemCallback);
};

void SdDrawDocument::UpdatePageRelativeURLsImpl(const std::function<void(const SvxFieldItem & rFieldItem, editeng::SvxFieldItemUpdater& rFieldItemUpdater)>& rItemCallback)
{
    for (sal_uInt16 nPage = 0, nPageCount = GetPageCount(); nPage < nPageCount; ++nPage)
    {
        SdrPage* pPage = GetPage(nPage);
        for(size_t nObj = 0, nObjCount = pPage->GetObjCount(); nObj < nObjCount; ++nObj)
            ::UpdatePageRelativeURLs(*pPage->GetObj(nObj), rItemCallback);
    }
}

void SdDrawDocument::UpdatePageRelativeURLs(std::u16string_view aOldName, std::u16string_view aNewName)
{
    if (aNewName.empty())
        return;

    const OUString sNotes(SdResId(STR_NOTES));
    auto aItemCallback = [&sNotes, &aOldName, &aNewName](const SvxFieldItem & rFieldItem, editeng::SvxFieldItemUpdater& rFieldItemUpdater) -> void
    {
        const SvxFieldData* pFieldData = rFieldItem.GetField();
        if (pFieldData->GetClassId() != SvxURLField::CLASS_ID)
            return;
        const SvxURLField* pURLField(static_cast<const SvxURLField*>(pFieldData));
        OUString aURL(pURLField->GetURL());
        if (aURL.isEmpty() || (aURL[0] != 35) || (aURL.indexOf(aOldName, 1) != 1))
            return;

        bool bURLChange(false);

        if (aURL.getLength() == sal_Int32(aOldName.size() + 1)) // standard page name
        {
            aURL = aURL.replaceAt(1, aURL.getLength() - 1, u"") +
                aNewName;
            bURLChange = true;
        }
        else
        {
            if (aURL.getLength() == sal_Int32(aOldName.size()) + 2 + sNotes.getLength()
                && aURL.indexOf(sNotes, aOldName.size() + 2) == sal_Int32(aOldName.size() + 2))
            {
                aURL = aURL.replaceAt(1, aURL.getLength() - 1, u"") +
                    aNewName + " " + sNotes;
                bURLChange = true;
            }
        }

        if(bURLChange)
        {
            SvxFieldItem aNewFieldItem(rFieldItem);
            const_cast<SvxURLField*>(static_cast<const SvxURLField*>(aNewFieldItem.GetField()))->SetURL(aURL);
            rFieldItemUpdater.SetItem(aNewFieldItem);
        }
    };

    UpdatePageRelativeURLsImpl(aItemCallback);
}

void SdDrawDocument::UpdatePageRelativeURLs(SdPage const * pPage, sal_uInt16 nPos, sal_Int32 nIncrement)
{
    bool bNotes = (pPage->GetPageKind() == PageKind::Notes);

    auto aItemCallback = [this, nPos, bNotes, nIncrement](const SvxFieldItem & rFieldItem, editeng::SvxFieldItemUpdater& rFieldItemUpdater) -> void
    {
        const SvxURLField* pURLField(dynamic_cast<const SvxURLField*>(rFieldItem.GetField()));

        if (nullptr == pURLField)
            return;

        OUString aURL(pURLField->GetURL());

        if (aURL.isEmpty() || (aURL[0] != 35))
            return;

        OUString aHashSlide;
        if (meDocType == DocumentType::Draw)
            aHashSlide = "#" + SdResId(STR_PAGE_NAME);
        else
            aHashSlide = "#" + SdResId(STR_PAGE);

        if (!aURL.startsWith(aHashSlide))
            return;

        OUString aURLCopy = aURL;
        const OUString sNotes(SdResId(STR_NOTES));

        aURLCopy = aURLCopy.replaceAt(0, aHashSlide.getLength(), u"");

        bool bNotesLink = ( aURLCopy.getLength() >= sNotes.getLength() + 3
            && aURLCopy.endsWith(sNotes) );

        if (bNotesLink != bNotes)
            return; // no compatible link and page

        if (bNotes)
            aURLCopy = aURLCopy.replaceAt(aURLCopy.getLength() - sNotes.getLength(), sNotes.getLength(), u"");

        sal_Int32 number = aURLCopy.toInt32();
        sal_uInt16 realPageNumber = (nPos + 1)/ 2;

        if ( number < realPageNumber )
            return;

        // update link page number
        number += nIncrement;
        aURL = aURL.replaceAt(aHashSlide.getLength() + 1, aURL.getLength() - aHashSlide.getLength() - 1, u"") +
            OUString::number(number);
        if (bNotes)
        {
            aURL += " " + sNotes;
        }

        SvxFieldItem aNewFieldItem(rFieldItem);
        const_cast<SvxURLField*>(static_cast<const SvxURLField*>(aNewFieldItem.GetField()))->SetURL(aURL);
        rFieldItemUpdater.SetItem(aNewFieldItem);
    };

    UpdatePageRelativeURLsImpl(aItemCallback);
}

sal_Int32 SdDrawDocument::GetStandardPageIndex(SdPage const * pPage) const
{
    const sal_uInt16 nStandardCount = GetSdPageCount(PageKind::Standard);
    for (sal_uInt16 i = 0; i < nStandardCount; ++i)
    {
        if (GetSdPage(i, PageKind::Standard) == pPage)
            return i;
    }
    return -1;
}

namespace
{

// The rectangles on a page, in twips, of the text objects whose rendered text depends on the page
// numbering: one list for the objects showing the page number, one for the objects showing the
// page count.
struct PageFieldRectangles
{
    std::vector<::tools::Rectangle> aNumberRectangles;
    std::vector<::tools::Rectangle> aCountRectangles;
};

// Whether any text of the object, including each cell of a table, holds a field of the given
// type.
bool lcl_objectHasField(SdrObject* pObj, sal_Int32 nFieldType)
{
    auto* pTextObj = dynamic_cast<SdrTextObj*>(pObj);
    if (!pTextObj)
        return false;

    const sal_Int32 nTextCount = pTextObj->getTextCount();
    for (sal_Int32 nText = 0; nText < nTextCount; ++nText)
    {
        SdrText* pText = pTextObj->getText(nText);
        const OutlinerParaObject* pParaObject = pText ? pText->GetOutlinerParaObject() : nullptr;
        if (pParaObject && pParaObject->GetTextObject().HasField(nFieldType))
            return true;
    }
    return false;
}

// Whether the given master-page object renders on a page that uses the master. The header,
// footer, date-time and slide-number placeholders render only when the page's header-and-footer
// settings show them. The other presentation objects of a master never render on the page, and
// its plain objects always do.
bool lcl_masterObjectShowsOnPage(SdPage* pMasterPage, SdrObject* pObj, const SdPage* pPage)
{
    const sd::HeaderFooterSettings& rSettings = pPage->getHeaderFooterSettings();
    switch (pMasterPage->GetPresObjKind(pObj))
    {
        case PresObjKind::NONE:
            return true;
        case PresObjKind::Header:
            return rSettings.mbHeaderVisible;
        case PresObjKind::Footer:
            return rSettings.mbFooterVisible;
        case PresObjKind::DateTime:
            return rSettings.mbDateTimeVisible;
        case PresObjKind::SlideNumber:
            return rSettings.mbSlideNumberVisible;
        default:
            return false;
    }
}

// Appends the object's rectangle to the list matching each page-dependent field its text holds:
// the page-number field and the page-count field.
void lcl_collectObjectFieldRectangles(SdrObject* pObj, PageFieldRectangles& rRectangles)
{
    const bool bNumber = lcl_objectHasField(pObj, text::textfield::Type::PAGE);
    const bool bCount = lcl_objectHasField(pObj, text::textfield::Type::PAGES);
    if (!bNumber && !bCount)
        return;

    const ::tools::Rectangle aRectangle
        = o3tl::convert(pObj->GetCurrentBoundRect(), o3tl::Length::mm100, o3tl::Length::twip);
    if (bNumber)
        rRectangles.aNumberRectangles.push_back(aRectangle);
    if (bCount)
        rRectangles.aCountRectangles.push_back(aRectangle);
}

// Collects the field rectangles that page renumbering can change on the page as it renders: from
// the objects of the page itself and from the master-page objects the page shows.
void lcl_collectPageFieldRectangles(SdPage* pPage, PageFieldRectangles& rRectangles)
{
    SdrObjListIter aIter(pPage, SdrIterMode::DeepNoGroups);
    while (aIter.IsMore())
        lcl_collectObjectFieldRectangles(aIter.Next(), rRectangles);

    if (!pPage->TRG_HasMasterPage())
        return;

    auto* pMasterPage = static_cast<SdPage*>(&pPage->TRG_GetMasterPage());
    SdrObjListIter aMasterIter(pMasterPage, SdrIterMode::DeepNoGroups);
    while (aMasterIter.IsMore())
    {
        SdrObject* pObj = aMasterIter.Next();
        if (lcl_masterObjectShowsOnPage(pMasterPage, pObj, pPage))
            lcl_collectObjectFieldRectangles(pObj, rRectangles);
    }
}

// Emits the tile invalidations that renumbering the standard pages from position nFirstRenumbered
// on makes necessary. Tiles are keyed by each page's stable unique id, so a surviving page keeps
// its tiles wherever it moves: only the text that renders the page number or the page count
// changes. The page number changes on the renumbered pages, the page count can change anywhere,
// and the canvas page shows a preview grid of every page, so it repaints fully. The edit modes
// address separate page lists: 0 the standard pages, 2 the notes pages. Master pages render page
// fields as fixed placeholder text, so views in master mode (1) keep all their tiles.
void lcl_invalidateRenumberedPageFields(SdDrawDocument& rDoc, SdXImpressDocument* pModel,
                                        sal_Int32 nFirstRenumbered)
{
    // With no view yet, during load and teardown, no client holds tiles to refresh.
    ::sd::DrawDocShell* pDocShell = rDoc.GetDocSh();
    if (!pModel || !pDocShell || !pDocShell->GetViewShell())
        return;

    if (nFirstRenumbered < 0)
        nFirstRenumbered = 0;

    const sal_uInt16 nStandardCount = rDoc.GetSdPageCount(PageKind::Standard);
    // Which standard pages render differently, for the preview each notes page shows of its
    // standard page.
    std::vector<bool> aStandardPageChanged(nStandardCount, false);
    for (sal_uInt16 nIndex = 0; nIndex < nStandardCount; ++nIndex)
    {
        SdPage* pPage = rDoc.GetSdPage(nIndex, PageKind::Standard);
        if (pPage->IsCanvasPage())
        {
            KitHelper::notifyInvalidationViewsInMode(pModel, nIndex, 0, nullptr);
            continue;
        }

        PageFieldRectangles aRectangles;
        lcl_collectPageFieldRectangles(pPage, aRectangles);

        const bool bRenumbered = nIndex >= nFirstRenumbered;
        aStandardPageChanged[nIndex] = !aRectangles.aCountRectangles.empty()
                                       || (bRenumbered && !aRectangles.aNumberRectangles.empty());

        for (const ::tools::Rectangle& rRectangle : aRectangles.aCountRectangles)
            KitHelper::notifyInvalidationViewsInMode(pModel, nIndex, 0, &rRectangle);
        if (bRenumbered)
            for (const ::tools::Rectangle& rRectangle : aRectangles.aNumberRectangles)
                KitHelper::notifyInvalidationViewsInMode(pModel, nIndex, 0, &rRectangle);
    }

    const sal_uInt16 nNotesCount = rDoc.GetSdPageCount(PageKind::Notes);
    for (sal_uInt16 nIndex = 0; nIndex < nNotesCount; ++nIndex)
    {
        SdPage* pNotesPage = rDoc.GetSdPage(nIndex, PageKind::Notes);
        PageFieldRectangles aRectangles;
        lcl_collectPageFieldRectangles(pNotesPage, aRectangles);

        for (const ::tools::Rectangle& rRectangle : aRectangles.aCountRectangles)
            KitHelper::notifyInvalidationViewsInMode(pModel, nIndex, 2, &rRectangle);
        if (nIndex >= nFirstRenumbered)
            for (const ::tools::Rectangle& rRectangle : aRectangles.aNumberRectangles)
                KitHelper::notifyInvalidationViewsInMode(pModel, nIndex, 2, &rRectangle);

        // The preview the notes page shows of its standard page renders that page's changed
        // fields too. The standard list and the notes list are updated one page at a time, so
        // while this runs the pairing around the renumbering point sits one step to either
        // side. Checking the neighbouring standard pages as well covers every alignment.
        bool bPairedStandardPageChanged = false;
        for (sal_Int32 nPaired = std::max<sal_Int32>(0, sal_Int32(nIndex) - 1);
             nPaired <= std::min<sal_Int32>(nStandardCount - 1, sal_Int32(nIndex) + 1); ++nPaired)
        {
            if (aStandardPageChanged[nPaired])
                bPairedStandardPageChanged = true;
        }
        if (bPairedStandardPageChanged)
        {
            if (SdrObject* pPreviewObject = pNotesPage->GetPresObj(PresObjKind::Page))
            {
                const ::tools::Rectangle aRectangle
                    = o3tl::convert(pPreviewObject->GetCurrentBoundRect(), o3tl::Length::mm100,
                                    o3tl::Length::twip);
                KitHelper::notifyInvalidationViewsInMode(pModel, nIndex, 2, &aRectangle);
            }
        }
    }
}

}

// Move page
void SdDrawDocument::MovePage(sal_uInt16 nPgNum, sal_uInt16 nNewPos)
{
    if (HasCanvasPage())
    {
        if (nPgNum == 1)
            return;
        if (nNewPos == 1)
            nNewPos = 3;
    }
    // MovePage does remove+insert internally; suppress anchor updates.
    const bool bOldInternalPageMove = mbInternalPageMove;
    mbInternalPageMove = true;
    comphelper::ScopeGuard aGuard([this, bOldInternalPageMove]() {
        mbInternalPageMove = bOldInternalPageMove;
    });
    FmFormModel::MovePage(nPgNum, nNewPos);

    sal_uInt16 nMin = std::min(nPgNum, nNewPos);

    UpdatePageObjectsInNotes(nMin);

    if (comphelper::COKit::isActive())
    {
        // The move renumbers the pages from the lower of its two positions on.
        auto* pMinPage = static_cast<SdPage*>(GetPage(nMin));
        if (pMinPage && pMinPage->GetPageKind() == PageKind::Standard)
            lcl_invalidateRenumberedPageFields(*this, getUnoModel(),
                                               GetStandardPageIndex(pMinPage));
    }

    // A slide moved within a linked section, or out of one, unlinks that section, and the undo of
    // the move puts the slide back and links the section again.
    if (mpSlideLinkManager)
        mpSlideLinkManager->NotifyLinksIfChanged();
}

// Insert page
void SdDrawDocument::InsertPage(SdrPage* pPage, sal_uInt16 nPos)
{
    bool bLast = (nPos == GetPageCount());

    SdPage* pSdPage = static_cast<SdPage*>(pPage);

    EnsureUniquePageGuid(*pSdPage);

    FmFormModel::InsertPage(pPage, nPos);

    // A canvas page that comes back, for example when its deletion is undone, is the canvas page
    // of the document again.
    if (pSdPage->IsCanvasPage() && mpCanvasPage.get() != pSdPage)
    {
        StoreCanvasPage(pSdPage);
        NotifyKitHasOverviewPage(true);
    }

    pSdPage->ConnectLink();

    UpdatePageObjectsInNotes(nPos);

    if (!bLast)
        UpdatePageRelativeURLs(pSdPage, nPos, 1);

    if (comphelper::COKit::isActive() && pSdPage->GetPageKind() == PageKind::Standard)
    {
        SdXImpressDocument* pDoc = getUnoModel();
        // The existing pages keep their tiles: only the text that renders a page number or the
        // page count changes, on the pages from the insertion point on. An internal page move
        // renumbers from the lower of the move's two positions, and emits its invalidations
        // once the whole move is done.
        if (!mbInternalPageMove)
            lcl_invalidateRenumberedPageFields(*this, pDoc, GetStandardPageIndex(pSdPage));
        KitHelper::notifyDocumentSizeChangedAllViews(pDoc, /*bInvalidateAllParts=*/false);
    }

    if (!mbInternalPageMove && !pSdPage->IsMasterPage()
        && pSdPage->GetPageKind() == PageKind::Standard)
    {
        const sal_Int32 nStandardIndex = GetStandardPageIndex(pSdPage);
        if (nStandardIndex >= 0 && mpSectionManager)
            mpSectionManager->OnSlideInserted(nStandardIndex);

        // A slide that comes back makes its link hold again, and a slide that goes into a linked
        // section ends the link of that section.
        if (mpSlideLinkManager)
            mpSlideLinkManager->NotifyLinksIfChanged();
    }

    // The previews on a canvas page that comes back are already in place. Its notes page, which
    // follows it, updates the grid once the page numbers are whole again.
    if (HasCanvasPage() && !pSdPage->IsCanvasPage())
        updatePagePreviewsGrid(pSdPage);
}

// Override SfxBaseModel::getUnoModel and return a more concrete type
SdXImpressDocument* SdDrawDocument::getUnoModel()
{
    return comphelper::getFromUnoTunnel<SdXImpressDocument>(FmFormModel::getUnoModel());
}

// Delete page
void SdDrawDocument::DeletePage(sal_uInt16 nPgNum)
{
    FmFormModel::DeletePage(nPgNum);

    UpdatePageObjectsInNotes(nPgNum);

    // if (HasCanvasPage())
    // {
    //     SdPage* pPage = static_cast<SdPage*>(GetPage(nPgNum));
    //     updatePagePreviewsGrid(pPage);
    // }
}

// Remove page
rtl::Reference<SdrPage> SdDrawDocument::RemovePage(sal_uInt16 nPgNum)
{
    // Do not remove the only non-canvas page. Once a slide is removed, its notes page is the page
    // at its place, and that goes as well.
    const SdPage* pPageToRemove = static_cast<const SdPage*>(GetPage(nPgNum));
    if (!mbDestroying && pPageToRemove && IsOnlySlideBesidesCanvasPage(*pPageToRemove))
        return nullptr;

    // Computed before the erase, while the page is still in the model.
    sal_Int32 nRemovedStandardIndex = -1;
    if (!mbDestroying)
    {
        SdPage* pOldPage = static_cast<SdPage*>(GetPage(nPgNum));
        if (pOldPage && !pOldPage->IsMasterPage()
            && pOldPage->GetPageKind() == PageKind::Standard)
        {
            nRemovedStandardIndex = GetStandardPageIndex(pOldPage);
        }
    }

    rtl::Reference<SdrPage> pPage = FmFormModel::RemovePage(nPgNum);
    auto pSdPage = static_cast<SdPage*>(pPage.get());

    // The notes page of a canvas page goes after the canvas page, and its notes master page with it.
    SfxUndoManager* pDocUndoManager = mpDocSh ? mpDocSh->GetUndoManager() : nullptr;
    const bool bUndoDoing = pDocUndoManager && pDocUndoManager->IsDoing();
    if (!maCanvasNotesMasterLayout.isEmpty())
    {
        const OUString aLayout = std::exchange(maCanvasNotesMasterLayout, OUString());
        if (!bUndoDoing && pSdPage->GetPageKind() == PageKind::Notes)
            RemoveUnusedNotesMasterPage(aLayout);
    }

    bool bLast = ((nPgNum+1)/2 == (GetPageCount()+1)/2);

    if (pSdPage->IsCanvasPage())
    {
        // The master page of the canvas page goes with it. Its removal is recorded after the
        // removal of the page, so undo inserts the master page first and the page after it. While
        // an undo or redo runs, the recorded action of the master page removes or inserts it.
        // A master page that another page uses stays: a document can have the canvas page on the
        // master page of the slides.
        SdPage* pMPage = pPage->TRG_HasMasterPage()
                             ? static_cast<SdPage*>(&pPage->TRG_GetMasterPage())
                             : nullptr;
        if (!bUndoDoing && pMPage && pMPage->IsCanvasMasterPage()
            && GetMasterPageUserCount(pMPage) == 0)
        {
            const OUString aLayout = pMPage->GetLayoutName();
            if (IsUndoEnabled() && !mbDestroying)
                AddUndo(SdrUndoFactory::CreateUndoDeletePage(*pMPage));
            RemoveMasterPage(pMPage->GetPageNum());
            if (!RemoveUnusedNotesMasterPage(aLayout))
                maCanvasNotesMasterLayout = aLayout;
        }
        if (comphelper::COKit::isActive())
        {
            // Destruction removes the pages after the view shell is gone
            if (auto* pDrawViewSh = dynamic_cast<DrawViewShell*>(mpDocSh->GetViewShell()))
                pDrawViewSh->RememberCanvasPageVisArea(::tools::Rectangle());
        }
        NotifyKitHasOverviewPage(false);
        mpCanvasPage = nullptr;
    }
    pSdPage->DisconnectLink();
    ReplacePageInCustomShows( pSdPage, nullptr );
    UpdatePageObjectsInNotes(nPgNum);

    if (!bLast)
        UpdatePageRelativeURLs(pSdPage, nPgNum, -1);

    if (comphelper::COKit::isActive() && pSdPage->GetPageKind() == PageKind::Standard)
    {
        SdXImpressDocument* pDoc = getUnoModel();
        // The surviving pages keep their tiles: only the text that renders a page number or the
        // page count changes, on the pages from the removal point on.
        if (!mbDestroying)
            lcl_invalidateRenumberedPageFields(*this, pDoc, nRemovedStandardIndex);
        KitHelper::notifyDocumentSizeChangedAllViews(pDoc, /*bInvalidateAllParts=*/false);
    }

    if (HasCanvasPage() && pSdPage->GetPageKind() == PageKind::Standard && !mbDestroying)
    {
        updatePagePreviewsGrid(pSdPage);
    }

    if (nRemovedStandardIndex >= 0 && !mbInternalPageMove)
    {
        if (mpSectionManager)
            mpSectionManager->OnSlideRemoved(nRemovedStandardIndex);

        // A linked slide that goes ends its link, and one that leaves a linked section ends the
        // link of that section.
        if (mpSlideLinkManager && !mbDestroying)
            mpSlideLinkManager->NotifyLinksIfChanged();
    }

    return pPage;
}

// Warning: This is not called for new master pages created from SdrModel::Merge,
// you also have to modify code in SdDrawDocument::Merge!
void SdDrawDocument::InsertMasterPage(SdrPage* pPage, sal_uInt16 nPos )
{
    SdPage* pSdPage = static_cast<SdPage*>(pPage);

    EnsureUniquePageGuid(*pSdPage);

    FmFormModel::InsertMasterPage( pPage, nPos );
    if( pPage->IsMasterPage() && (static_cast<SdPage*>(pPage)->GetPageKind() == PageKind::Standard) )
    {
        // new master page created, add its style family
        SdStyleSheetPool* pStylePool = static_cast<SdStyleSheetPool*>( GetStyleSheetPool() );
        if( pStylePool )
            pStylePool->AddStyleFamily( static_cast<SdPage*>(pPage) );

        // In master view the parts are the master pages, so their count has changed.
        if (comphelper::COKit::isActive())
            KitHelper::notifyDocumentSizeChangedAllViews(getUnoModel(),
                                                         /*bInvalidateAllParts=*/false);
    }

    // In master view the parts are the standard master pages, so their count changed.
    if (pSdPage->GetPageKind() == PageKind::Standard)
    {
        if (SdXImpressDocument* pDoc = getUnoModel())
            KitHelper::notifyDocumentSizeChangedAllViews(pDoc, /*bInvalidateAllParts=*/false);
    }
}

rtl::Reference<SdrPage> SdDrawDocument::RemoveMasterPage(sal_uInt16 nPgNum)
{
    SdPage* pPage = static_cast<SdPage*>(GetMasterPage(nPgNum ));
    if( pPage && pPage->IsMasterPage() && (pPage->GetPageKind() == PageKind::Standard) )
    {
        // master page removed, remove its style family
        SdStyleSheetPool* pStylePool = static_cast<SdStyleSheetPool*>( GetStyleSheetPool() );
        if( pStylePool )
            pStylePool->RemoveStyleFamily( pPage );
    }

    rtl::Reference<SdrPage> pRemovedPage = FmFormModel::RemoveMasterPage(nPgNum);

    // In master view the parts are the standard master pages, so their count changed.
    if (!mbDestroying && pPage && pPage->GetPageKind() == PageKind::Standard)
    {
        if (SdXImpressDocument* pDoc = getUnoModel())
            KitHelper::notifyDocumentSizeChangedAllViews(pDoc, /*bInvalidateAllParts=*/false);
    }

    return pRemovedPage;
}

//Select pages
void SdDrawDocument::SetSelected(SdPage* pPage, bool bSelect)
{
    PageKind ePageKind = pPage->GetPageKind();

    if (ePageKind == PageKind::Standard)
    {
        pPage->SetSelected(bSelect);

        const sal_uInt16 nDestPageNum(pPage->GetPageNum() + 1);
        SdPage* pNotesPage = nullptr;

        if(nDestPageNum < GetPageCount())
        {
            pNotesPage = static_cast<SdPage*>(GetPage(nDestPageNum));
        }

        if (pNotesPage && pNotesPage->GetPageKind() == PageKind::Notes)
        {
            pNotesPage->SetSelected(bSelect);
        }
    }
    else if (ePageKind == PageKind::Notes)
    {
        pPage->SetSelected(bSelect);
        SdPage* pStandardPage = static_cast<SdPage*>( GetPage( pPage->GetPageNum() - 1 ) );

        if (pStandardPage && pStandardPage->GetPageKind() == PageKind::Standard)
            pStandardPage->SetSelected(bSelect);
    }
}

// If no pages exist yet, create them now
void SdDrawDocument::CreateFirstPages( SdDrawDocument const * pRefDocument /* = 0 */ )
{
    // If no page exists yet in the model, (File -> New), insert a page
    sal_uInt16 nPageCount = GetPageCount();

    if (nPageCount > 1)
        return;

    // #i57181# Paper size depends on Language, like in Writer
    Size aDefSize = SvxPaperInfo::GetDefaultPaperSize( MapUnit::Map100thMM );

    // Insert handout page
    rtl::Reference<SdPage> pHandoutPage = AllocSdPage(false);

    SdPage* pRefPage = nullptr;

    if( pRefDocument )
        pRefPage = pRefDocument->GetSdPage( 0, PageKind::Handout );

    if( pRefPage )
    {
        pHandoutPage->SetSize(pRefPage->GetSize());
        pHandoutPage->SetBorder( pRefPage->GetLeftBorder(), pRefPage->GetUpperBorder(), pRefPage->GetRightBorder(), pRefPage->GetLowerBorder() );
    }
    else
    {
        pHandoutPage->SetSize(aDefSize);
        pHandoutPage->SetBorder(0, 0, 0, 0);
    }

    pHandoutPage->SetPageKind(PageKind::Handout);
    pHandoutPage->SetName( SdResId(STR_HANDOUT) );
    InsertPage(pHandoutPage.get(), 0);

    // Insert master page and register this with the handout page
    rtl::Reference<SdPage> pHandoutMPage = AllocSdPage(true);
    pHandoutMPage->SetSize( pHandoutPage->GetSize() );
    pHandoutMPage->SetPageKind(PageKind::Handout);
    pHandoutMPage->SetBorder( pHandoutPage->GetLeftBorder(),
                              pHandoutPage->GetUpperBorder(),
                              pHandoutPage->GetRightBorder(),
                              pHandoutPage->GetLowerBorder() );
    InsertMasterPage(pHandoutMPage.get(), 0);
    pHandoutPage->TRG_SetMasterPage( *pHandoutMPage );

    // Insert page
    // If nPageCount==1 is, the model for the clipboard was created, thus a
    // default page must already exist
    rtl::Reference<SdPage> pPage;
    bool bClipboard = false;

    if( pRefDocument )
        pRefPage = pRefDocument->GetSdPage( 0, PageKind::Standard );

    if (nPageCount == 0)
    {
        pPage = AllocSdPage(false);

        if( pRefPage )
        {
            pPage->SetSize( pRefPage->GetSize() );
            pPage->SetBorder( pRefPage->GetLeftBorder(), pRefPage->GetUpperBorder(), pRefPage->GetRightBorder(), pRefPage->GetLowerBorder() );
        }
        else if (meDocType == DocumentType::Draw)
        {
            // Draw: always use default size with margins
            pPage->SetSize(aDefSize);

            SfxPrinter* pPrinter = mpDocSh->GetPrinter(false);
            if (pPrinter && pPrinter->IsValid())
            {
                Size aOutSize(pPrinter->GetOutputSize());
                Point aPageOffset(pPrinter->GetPageOffset());
                aPageOffset -= pPrinter->PixelToLogic( Point() );
                ::tools::Long nOffset = !aPageOffset.X() && !aPageOffset.Y() ? 0 : PRINT_OFFSET;

                sal_uLong nTop    = aPageOffset.Y();
                sal_uLong nLeft   = aPageOffset.X();
                sal_uLong nBottom = std::max(::tools::Long(aDefSize.Height() - aOutSize.Height() - nTop + nOffset), ::tools::Long(0));
                sal_uLong nRight  = std::max(::tools::Long(aDefSize.Width() - aOutSize.Width() - nLeft + nOffset), ::tools::Long(0));

                pPage->SetBorder(nLeft, nTop, nRight, nBottom);
            }
            else
            {
                // The printer is not available.  Use a border of 10mm
                // on each side instead.
                // This has to be kept synchronized with the border
                // width set in the
                // SvxPageDescPage::PaperSizeSelect_Impl callback.
                pPage->SetBorder(1000, 1000, 1000, 1000);
            }
        }
        else
        {
            // Impress: always use screen format, landscape.
            Size aSz( SvxPaperInfo::GetPaperSize(PAPER_WIDESCREEN, MapUnit::Map100thMM) );
            pPage->SetSize( Size( aSz.Height(), aSz.Width() ) );
            pPage->SetBorder(0, 0, 0, 0);
        }

        InsertPage(pPage.get(), 1);
    }
    else
    {
        bClipboard = true;
        pPage = static_cast<SdPage*>( GetPage(1) );
    }

    // Insert master page, then register this with the page
    rtl::Reference<SdPage> pMPage = AllocSdPage(true);
    pMPage->SetSize( pPage->GetSize() );
    pMPage->SetBorder( pPage->GetLeftBorder(),
                       pPage->GetUpperBorder(),
                       pPage->GetRightBorder(),
                       pPage->GetLowerBorder() );
    InsertMasterPage(pMPage.get(), 1);
    pPage->TRG_SetMasterPage( *pMPage );
    if( bClipboard )
        pMPage->SetLayoutName( pPage->GetLayoutName() );

    // Insert notes page
    rtl::Reference<SdPage> pNotesPage = AllocSdPage(false);

    if( pRefDocument )
        pRefPage = pRefDocument->GetSdPage( 0, PageKind::Notes );

    if( pRefPage )
    {
        pNotesPage->SetSize( pRefPage->GetSize() );
        pNotesPage->SetBorder( pRefPage->GetLeftBorder(), pRefPage->GetUpperBorder(), pRefPage->GetRightBorder(), pRefPage->GetLowerBorder() );
    }
    else
    {
        // Always use portrait format
        if (aDefSize.Height() >= aDefSize.Width())
        {
            pNotesPage->SetSize(aDefSize);
        }
        else
        {
            pNotesPage->SetSize( Size(aDefSize.Height(), aDefSize.Width()) );
        }

        pNotesPage->SetBorder(0, 0, 0, 0);
    }
    pNotesPage->SetPageKind(PageKind::Notes);
    InsertPage(pNotesPage.get(), 2);
    if( bClipboard )
        pNotesPage->SetLayoutName( pPage->GetLayoutName() );

    // Insert master page, then register this with the notes page
    rtl::Reference<SdPage> pNotesMPage = AllocSdPage(true);
    pNotesMPage->SetSize( pNotesPage->GetSize() );
    pNotesMPage->SetPageKind(PageKind::Notes);
    pNotesMPage->SetBorder( pNotesPage->GetLeftBorder(),
                            pNotesPage->GetUpperBorder(),
                            pNotesPage->GetRightBorder(),
                            pNotesPage->GetLowerBorder() );
    InsertMasterPage(pNotesMPage.get(), 2);
    pNotesPage->TRG_SetMasterPage( *pNotesMPage );
    if( bClipboard )
        pNotesMPage->SetLayoutName( pPage->GetLayoutName() );

    if( !pRefPage && (meDocType != DocumentType::Draw) )
        pPage->SetAutoLayout( AUTOLAYOUT_TITLE, true, true );

    mpWorkStartupTimer.reset( new Timer("DrawWorkStartupTimer") );
    mpWorkStartupTimer->SetInvokeHandler( LINK(this, SdDrawDocument, WorkStartupHdl) );
    mpWorkStartupTimer->SetTimeout(2000);
    mpWorkStartupTimer->Start();

    SetChanged(false);
}

// Creates missing notes and handout pages (after PowerPoint import).
// We assume that at least one default page and one default master page exist.

bool SdDrawDocument::CreateMissingNotesAndHandoutPages()
{
    bool bOK = false;
    sal_uInt16 nPageCount = GetPageCount();

    if (nPageCount != 0)
    {
        // Set PageKind
        SdPage* pHandoutMPage = static_cast<SdPage*>( GetMasterPage(0) );
        pHandoutMPage->SetPageKind(PageKind::Handout);

        SdPage* pHandoutPage = static_cast<SdPage*>( GetPage(0) );
        pHandoutPage->SetPageKind(PageKind::Handout);
        pHandoutPage->TRG_SetMasterPage( *pHandoutMPage );

        for (sal_uInt16 i = 1; i < nPageCount; i = i + 2)
        {
            SdPage* pPage = static_cast<SdPage*>( GetPage(i) );

            if(!pPage->TRG_HasMasterPage())
            {
                // No master page set -> use first default master page
                // (If there was no default page in the PPT)
                pPage->TRG_SetMasterPage(*GetMasterPage(1));
            }

            SdPage* pNotesPage = static_cast<SdPage*>( GetPage(i+1) );
            pNotesPage->SetPageKind(PageKind::Notes);

            // Set notes master page
            sal_uInt16 nMasterPageAfterPagesMasterPage = pPage->TRG_GetMasterPage().GetPageNum() + 1;
            pNotesPage->TRG_SetMasterPage(*GetMasterPage(nMasterPageAfterPagesMasterPage));
        }

        // The page lists sort the pages by their kind, and the kinds changed above.
        PageListChanged();
        MasterPageListChanged();

        bOK = true;
        StopWorkStartupDelay();
        SetChanged(false);
    }

    return bOK;
}

void SdDrawDocument::UnselectAllPages()
{
    sal_uInt16 nNoOfPages = GetSdPageCount(PageKind::Standard);
    for (sal_uInt16 nPage = 0; nPage < nNoOfPages; ++nPage)
    {
        SdPage* pPage = GetSdPage(nPage, PageKind::Standard);
        pPage->SetSelected(false);
    }
}

bool SdDrawDocument::MoveSelectedPages(sal_uInt16 nTargetPage)
{
    sal_uInt16 nNoOfPages = GetSdPageCount(PageKind::Standard);
    std::vector<SdPage*> aPageList;
    for (sal_uInt16 nPage = 0; nPage < nNoOfPages; nPage++)
    {
        SdPage* pPage = GetSdPage(nPage, PageKind::Standard);

        if (pPage->IsSelected())
        {
            aPageList.push_back(pPage);
        }
    }
    return MovePages(nTargetPage, aPageList);
}

// + Move selected pages after said page
//   (nTargetPage = (sal_uInt16)-1  --> move before first page)
// + Returns true when the page has been moved
bool SdDrawDocument::MovePages(sal_uInt16 nTargetPage, const std::vector<SdPage*>& rSelectedPages)
{
    SdPage* pPage              = nullptr;
    sal_uInt16 nPage;
    bool    bSomethingHappened = false;

    // A target past the last slide comes from a position that is not a slide position, such as
    // that of a master in master view.
    if (nTargetPage != sal_uInt16(-1) && nTargetPage >= GetSdPageCount(PageKind::Standard))
        return false;

    // The canvas page stays the first slide. It is not moved, and the slides moved to the start go
    // after it. MovePage() keeps the canvas page in place, but not its notes page, which would be
    // moved away from it.
    std::vector<SdPage*> aMovedPages;
    for (SdPage* pSelectedPage : rSelectedPages)
        if (!pSelectedPage->IsCanvasPage())
            aMovedPages.push_back(pSelectedPage);
    if (HasCanvasPage() && nTargetPage == sal_uInt16(-1))
        nTargetPage = 0;

    const bool bUndo = IsUndoEnabled();

    if( bUndo )
        BegUndo(SdResId(STR_UNDO_MOVEPAGES));

    // If necessary, look backwards, until we find a page that wasn't selected
    nPage = nTargetPage;

    if (nPage != sal_uInt16(-1))
    {
        pPage = GetSdPage(nPage, PageKind::Standard);
        while (nPage > 0 && pPage->IsSelected())
        {
            nPage--;
            pPage = GetSdPage(nPage, PageKind::Standard);
        }

        if (pPage->IsSelected() && !pPage->IsCanvasPage())
        {
            nPage = sal_uInt16(-1);
        }
    }

    // Insert before the first page
    if (nPage == sal_uInt16(-1))
    {
        for (auto iter = aMovedPages.rbegin(); iter != aMovedPages.rend(); ++iter)
        {
            nPage = (*iter)->GetPageNum();
            if (nPage != 0)
            {
                SdrPage* pPg = GetPage(nPage);
                if( bUndo )
                    AddUndo(SdrUndoFactory::CreateUndoSetPageNum(*pPg, nPage, 1));
                MovePage(nPage, 1);
                pPg = GetPage(nPage+1);
                if( bUndo )
                    AddUndo(SdrUndoFactory::CreateUndoSetPageNum(*pPg, nPage+1, 2));
                MovePage(nPage+1, 2);
                bSomethingHappened = true;
            }
        }
    }
    // Insert after <nPage>
    else
    {
        nTargetPage = 2 * nPage + 1;    // PageKind::Standard --> absolute

        for (const auto& rpPage : aMovedPages)
        {
            nPage = rpPage->GetPageNum();
            if (nPage > nTargetPage)
            {
                nTargetPage += 2;        // Insert _after_ the page

                if (nPage != nTargetPage)
                {
                    SdrPage* pPg = GetPage(nPage);
                    if( bUndo )
                        AddUndo(SdrUndoFactory::CreateUndoSetPageNum(*pPg, nPage, nTargetPage));
                    MovePage(nPage, nTargetPage);
                    pPg = GetPage(nPage+1);
                    if( bUndo )
                        AddUndo(SdrUndoFactory::CreateUndoSetPageNum(*pPg, nPage+1, nTargetPage+1));
                    MovePage(nPage+1, nTargetPage+1);
                    bSomethingHappened = true;
                }
            }
            else
            {
                if (nPage != nTargetPage)
                {
                    SdrPage* pPg = GetPage(nPage+1);
                    if( bUndo )
                        AddUndo(SdrUndoFactory::CreateUndoSetPageNum(*pPg, nPage+1, nTargetPage+1));
                    MovePage(nPage+1, nTargetPage+1);
                    pPg = GetPage(nPage);
                    if( bUndo )
                        AddUndo(SdrUndoFactory::CreateUndoSetPageNum(*pPg, nPage, nTargetPage));
                    MovePage(nPage, nTargetPage);
                    bSomethingHappened = true;
                }
            }
            nTargetPage = rpPage->GetPageNum();
        }
    }

    if( bUndo )
        EndUndo();

    return bSomethingHappened;
}

// Return number of links in sfx2::LinkManager
sal_uLong SdDrawDocument::GetLinkCount() const
{
    return m_pLinkManager->GetLinks().size();
}

// Set Language
void SdDrawDocument::SetLanguage( const LanguageType eLang, const sal_uInt16 nId )
{
    bool bChanged = false;

    if( nId == EE_CHAR_LANGUAGE && meLanguage != eLang )
    {
        meLanguage = eLang;
        bChanged = true;
    }
    else if( nId == EE_CHAR_LANGUAGE_CJK && meLanguageCJK != eLang )
    {
        meLanguageCJK = eLang;
        bChanged = true;
    }
    else if( nId == EE_CHAR_LANGUAGE_CTL && meLanguageCTL != eLang )
    {
        meLanguageCTL = eLang;
        bChanged = true;
    }

    if( bChanged )
    {
        GetDrawOutliner().SetDefaultLanguage( Application::GetSettings().GetLanguageTag().getLanguageType() );
        m_pHitTestOutliner->SetDefaultLanguage( Application::GetSettings().GetLanguageTag().getLanguageType() );
        m_pItemPool->SetUserDefaultItem( SvxLanguageItem( eLang, nId ) );
        SetChanged( bChanged );
    }
}

// Return language
LanguageType SdDrawDocument::GetLanguage( const sal_uInt16 nId ) const
{
    LanguageType eLangType = meLanguage;

    if( nId == EE_CHAR_LANGUAGE_CJK )
        eLangType = meLanguageCJK;
    else if( nId == EE_CHAR_LANGUAGE_CTL )
        eLangType = meLanguageCTL;

    return eLangType;
}

// Initiate WorkStartup
IMPL_LINK_NOARG(SdDrawDocument, WorkStartupHdl, Timer *, void)
{
    if (IsTransportContainer())
        return;

    if( mpDocSh )
        mpDocSh->SetWaitCursor( true );

    bool bChanged = IsChanged();        // remember this

    // Initialize Autolayouts
    SdPage* pHandoutMPage = GetMasterSdPage(0, PageKind::Handout);

    if (pHandoutMPage->GetAutoLayout() == AUTOLAYOUT_NONE)
    {
        // No AutoLayout yet -> initialize
        pHandoutMPage->SetAutoLayout(AUTOLAYOUT_HANDOUT6, true, true);
    }

    SdPage* pPage = GetSdPage(0, PageKind::Standard);

    if (pPage->GetAutoLayout() == AUTOLAYOUT_NONE)
    {
        // No AutoLayout yet -> initialize
        pPage->SetAutoLayout(AUTOLAYOUT_NONE, true, true);
    }

    SdPage* pNotesPage = GetSdPage(0, PageKind::Notes);

    if (pNotesPage->GetAutoLayout() == AUTOLAYOUT_NONE)
    {
        // No AutoLayout yet -> initialize
        pNotesPage->SetAutoLayout(AUTOLAYOUT_NOTES, true, true);
    }

    SetChanged(bChanged);

    if( mpDocSh )
        mpDocSh->SetWaitCursor( false );
}

// When the WorkStartupTimer has been created (this only happens in
// SdDrawViewShell::Construct() ), the timer may be stopped and the WorkStartup
// may be initiated.
void SdDrawDocument::StopWorkStartupDelay()
{
    if (mpWorkStartupTimer)
    {
        if ( mpWorkStartupTimer->IsActive() )
        {
            // Timer not yet expired -> initiate WorkStartup
            mpWorkStartupTimer->Stop();
            WorkStartupHdl(nullptr);
        }

        mpWorkStartupTimer.reset();
    }
}

// When the WorkStartupTimer has been created (this only happens in
// SdDrawViewShell::Construct() ), the timer may be stopped and the WorkStartup
// may be initiated.
SdAnimationInfo* SdDrawDocument::GetAnimationInfo(SdrObject* pObject)
{
    DBG_ASSERT(pObject, "sd::SdDrawDocument::GetAnimationInfo(), invalid argument!");
    if( pObject )
        return GetShapeUserData( *pObject );
    else
        return nullptr;
}

SdAnimationInfo* SdDrawDocument::GetShapeUserData(SdrObject& rObject, bool bCreate /* = false */ )
{
    SdAnimationInfo* pRet(dynamic_cast<SdAnimationInfo*>(rObject.getUserData(UserDataID::ID_SdAnimationInfo)));

    if (nullptr == pRet && bCreate)
    {
        pRet = new SdAnimationInfo( rObject );
        rObject.appendUserData( std::unique_ptr<SdrObjUserData>(pRet) );
    }

    return pRet;
}

/** this method enforces that the masterpages are in the correct order,
    that is at position 1 is a PageKind::Standard masterpage followed by a
    PageKind::Notes masterpage and so on. #
*/
void SdDrawDocument::CheckMasterPages()
{
    sal_uInt16 nMaxPages = GetMasterPageCount();

    // we need at least a handout master and one master page
    if( nMaxPages < 2 )
    {
        return;
    }

    SdPage* pPage = nullptr;

    sal_uInt16 nPage;

    // first see if the page order is correct
    for( nPage = 1; nPage < nMaxPages; nPage++ )
    {
        pPage = static_cast<SdPage*> (GetMasterPage( nPage ));
        // if an odd page is not a standard page or an even page is not a notes page
        if( ((1 == (nPage & 1)) && (pPage->GetPageKind() != PageKind::Standard) ) ||
            ((0 == (nPage & 1)) && (pPage->GetPageKind() != PageKind::Notes) ) )
            break; // then we have a fatal error
    }

    if( nPage >= nMaxPages )
        return;

    SdPage* pNotesPage = nullptr;

    // there is a fatal error in the master page order,
    // we need to repair the document
    bool bChanged = false;

    nPage = 1;
    while( nPage < nMaxPages )
    {
        pPage = static_cast<SdPage*> (GetMasterPage( nPage ));
        if( pPage->GetPageKind() != PageKind::Standard )
        {
            bChanged = true;
            sal_uInt16 nFound = nPage + 1;
            while( nFound < nMaxPages )
            {
                pPage = static_cast<SdPage*>(GetMasterPage( nFound ));
                if( PageKind::Standard == pPage->GetPageKind() )
                {
                    MoveMasterPage( nFound, nPage );
                    pPage->SetInserted();
                    break;

                }

                nFound++;
            }

            // if we don't have any more standard pages, were done
            if( nMaxPages == nFound )
                break;
        }

        nPage++;

        if( nPage < nMaxPages )
            pNotesPage = static_cast<SdPage*>(GetMasterPage( nPage ));
        else
            pNotesPage = nullptr;

        if( (nullptr == pNotesPage) || (pNotesPage->GetPageKind() != PageKind::Notes) || ( pPage->GetLayoutName() != pNotesPage->GetLayoutName() ) )
        {
            bChanged = true;

            sal_uInt16 nFound = nPage + 1;
            while( nFound < nMaxPages )
            {
                pNotesPage = static_cast<SdPage*>(GetMasterPage( nFound ));
                if( (PageKind::Notes == pNotesPage->GetPageKind()) && ( pPage->GetLayoutName() == pNotesPage->GetLayoutName() ) )
                {
                    MoveMasterPage( nFound, nPage );
                    pNotesPage->SetInserted();
                    break;
                }

                nFound++;
            }

            // looks like we lost a notes page
            if( nMaxPages == nFound )
            {
                // so create one

                // first find a reference notes page for size
                SdPage* pRefNotesPage = nullptr;
                nFound = 0;
                while( nFound < nMaxPages )
                {
                    pRefNotesPage = static_cast<SdPage*>(GetMasterPage( nFound ));
                    if( PageKind::Notes == pRefNotesPage->GetPageKind() )
                        break;
                    nFound++;
                }
                if( nFound == nMaxPages )
                    pRefNotesPage = nullptr;

                rtl::Reference<SdPage> pNewNotesPage = AllocSdPage(true);
                pNewNotesPage->SetPageKind(PageKind::Notes);
                if( pRefNotesPage )
                {
                    pNewNotesPage->SetSize( pRefNotesPage->GetSize() );
                    pNewNotesPage->SetBorder( pRefNotesPage->GetLeftBorder(),
                                            pRefNotesPage->GetUpperBorder(),
                                            pRefNotesPage->GetRightBorder(),
                                            pRefNotesPage->GetLowerBorder() );
                }
                InsertMasterPage(pNewNotesPage.get(),  nPage );
                pNewNotesPage->SetLayoutName( pPage->GetLayoutName() );
                pNewNotesPage->SetAutoLayout(AUTOLAYOUT_NOTES, true, true );
                nMaxPages++;
            }
        }

        nPage++;
    }

    // now remove all remaining and unused non PageKind::Standard slides
    while( nPage < nMaxPages )
    {
        bChanged = true;

        RemoveMasterPage( nPage );
        nMaxPages--;
    }

    if( bChanged )
    {
        OSL_FAIL( "master pages where in a wrong order" );
        RecalcPageNums( true);
    }
}

sal_uInt16 SdDrawDocument::CreatePage (
    SdPage* pActualPage,
    PageKind ePageKind,
    const OUString& sStandardPageName,
    const OUString& sNotesPageName,
    AutoLayout eStandardLayout,
    AutoLayout eNotesLayout,
    bool bIsPageBack,
    bool bIsPageObj,
    const sal_Int32 nInsertPosition)
{
    if (pActualPage->IsCanvasPage())
        return 0xffff;
    SdPage* pPreviousStandardPage;
    SdPage* pPreviousNotesPage;
    rtl::Reference<SdPage> pStandardPage;
    rtl::Reference<SdPage> pNotesPage;

    // From the given page determine the standard page and notes page of which
    // to take the layout and the position where to insert the new pages.
    if (ePageKind == PageKind::Notes)
    {
        pPreviousNotesPage = pActualPage;
        sal_uInt16 nNotesPageNum = pPreviousNotesPage->GetPageNum() + 2;
        pPreviousStandardPage = static_cast<SdPage*>( GetPage(nNotesPageNum - 3) );
        eStandardLayout = pPreviousStandardPage->GetAutoLayout();
    }
    else
    {
        pPreviousStandardPage = pActualPage;
        sal_uInt16 nStandardPageNum = pPreviousStandardPage->GetPageNum() + 2;
        pPreviousNotesPage = static_cast<SdPage*>( GetPage(nStandardPageNum - 1) );
        eNotesLayout = pPreviousNotesPage->GetAutoLayout();
    }

    // Create new standard page and set it up
    pStandardPage = AllocSdPage(false);

    // Set the size here since else the presobj autolayout
    // will be wrong.
    pStandardPage->SetSize( pPreviousStandardPage->GetSize() );
    pStandardPage->SetBorder( pPreviousStandardPage->GetLeftBorder(),
                              pPreviousStandardPage->GetUpperBorder(),
                              pPreviousStandardPage->GetRightBorder(),
                              pPreviousStandardPage->GetLowerBorder() );

    // Use master page of current page.
    pStandardPage->TRG_SetMasterPage(pPreviousStandardPage->TRG_GetMasterPage());

    // User layout of current standard page
    pStandardPage->SetLayoutName( pPreviousStandardPage->GetLayoutName() );
    pStandardPage->SetAutoLayout(eStandardLayout, true);
    pStandardPage->setHeaderFooterSettings( pPreviousStandardPage->getHeaderFooterSettings() );

    // transition settings of current page
    pStandardPage->setTransitionType( pPreviousStandardPage->getTransitionType() );
    pStandardPage->setTransitionSubtype( pPreviousStandardPage->getTransitionSubtype() );
    pStandardPage->setTransitionDirection( pPreviousStandardPage->getTransitionDirection() );
    pStandardPage->setTransitionFadeColor( pPreviousStandardPage->getTransitionFadeColor() );
    pStandardPage->setTransitionDuration( pPreviousStandardPage->getTransitionDuration() );

    // apply previous animation timing
    pStandardPage->SetPresChange( pPreviousStandardPage->GetPresChange() );
    pStandardPage->SetTime( pPreviousStandardPage->GetTime() );

    // Create new notes page and set it up
    pNotesPage = AllocSdPage(false);
    pNotesPage->SetPageKind(PageKind::Notes);

    // Use master page of current page
    pNotesPage->TRG_SetMasterPage(pPreviousNotesPage->TRG_GetMasterPage());

    // Use layout of current notes page
    pNotesPage->SetLayoutName( pPreviousNotesPage->GetLayoutName() );
    pNotesPage->SetAutoLayout(eNotesLayout, true);
    pNotesPage->setHeaderFooterSettings( pPreviousNotesPage->getHeaderFooterSettings() );

    return InsertPageSet (
        pActualPage,
        ePageKind,
        sStandardPageName,
        sNotesPageName,
        bIsPageBack,
        bIsPageObj,
        pStandardPage.get(),
        pNotesPage.get(),
        nInsertPosition);
}

sal_uInt16 SdDrawDocument::DuplicatePage (sal_uInt16 nPageNum)
{
    PageKind ePageKind = PageKind::Standard;

    // Get current page
    SdPage* pActualPage = GetSdPage(nPageNum, ePageKind);

    if (pActualPage->IsCanvasPage())
        return 0xffff;

    // Get background flags
    SdrLayerAdmin& rLayerAdmin = GetLayerAdmin();
    SdrLayerID aBckgrnd = rLayerAdmin.GetLayerID(sUNO_LayerName_background);
    SdrLayerID aBckgrndObj = rLayerAdmin.GetLayerID(sUNO_LayerName_background_objects);
    SdrLayerIDSet aVisibleLayers = pActualPage->TRG_GetMasterPageVisibleLayers();

    return DuplicatePage (
        pActualPage, ePageKind,
        // No names for the new slides
        OUString(), OUString(),
        aVisibleLayers.IsSet(aBckgrnd),
        aVisibleLayers.IsSet(aBckgrndObj), -1);
}

sal_uInt16 SdDrawDocument::DuplicatePage (
    SdPage* pActualPage,
    PageKind ePageKind,
    const OUString& sStandardPageName,
    const OUString& sNotesPageName,
    bool bIsPageBack,
    bool bIsPageObj,
    const sal_Int32 nInsertPosition)
{
    if (pActualPage->IsCanvasPage())
        return 0xffff;
    SdPage* pPreviousStandardPage;
    SdPage* pPreviousNotesPage;
    rtl::Reference<SdPage> pStandardPage;
    rtl::Reference<SdPage> pNotesPage;

    // From the given page determine the standard page and the notes page
    // of which to make copies.
    if (ePageKind == PageKind::Notes)
    {
        pPreviousNotesPage = pActualPage;
        sal_uInt16 nNotesPageNum = pPreviousNotesPage->GetPageNum() + 2;
        pPreviousStandardPage = static_cast<SdPage*>( GetPage(nNotesPageNum - 3) );
    }
    else
    {
        pPreviousStandardPage = pActualPage;
        sal_uInt16 nStandardPageNum = pPreviousStandardPage->GetPageNum() + 2;
        pPreviousNotesPage = static_cast<SdPage*>( GetPage(nStandardPageNum - 1) );
    }

    // Create duplicates of a standard page and the associated notes page
    pStandardPage = static_cast<SdPage*>( pPreviousStandardPage->CloneSdrPage(*this).get() );
    pNotesPage = static_cast<SdPage*>( pPreviousNotesPage->CloneSdrPage(*this).get() );

    return InsertPageSet (
        pActualPage,
        ePageKind,
        sStandardPageName,
        sNotesPageName,
        bIsPageBack,
        bIsPageObj,
        pStandardPage.get(),
        pNotesPage.get(),
        nInsertPosition);
}

sal_uInt16 SdDrawDocument::InsertPageSet (
    SdPage* pActualPage,
    PageKind ePageKind,
    const OUString& sStandardPageName,
    const OUString& sNotesPageName,
    bool bIsPageBack,
    bool bIsPageObj,
    SdPage* pStandardPage,
    SdPage* pNotesPage,
    sal_Int32 nInsertPosition)
{
    SdPage* pPreviousStandardPage;
    SdPage* pPreviousNotesPage;
    sal_uInt16 nStandardPageNum;
    sal_uInt16 nNotesPageNum;
    OUString aNotesPageName(sNotesPageName);

    sal_uInt16 nCount = GetPageCount();
    if (nInsertPosition > nCount)
        nInsertPosition = nCount;

    // Gather some information about the standard page and the notes page
    // that are to be inserted. This makes sure that there is always one
    // standard page followed by one notes page.
    if (ePageKind == PageKind::Notes)
    {
        pPreviousNotesPage = pActualPage;
        nNotesPageNum = pPreviousNotesPage->GetPageNum() + 2;
        pPreviousStandardPage = static_cast<SdPage*>( GetPage(nNotesPageNum - 3) );
        nStandardPageNum = nNotesPageNum - 1;
    }
    else
    {
        pPreviousStandardPage = pActualPage;
        nStandardPageNum = pPreviousStandardPage->GetPageNum() + 2;
        pPreviousNotesPage = static_cast<SdPage*>( GetPage(nStandardPageNum - 1) );
        nNotesPageNum = nStandardPageNum + 1;
        aNotesPageName = sStandardPageName;
    }

    OSL_ASSERT(nNotesPageNum==nStandardPageNum+1);
    if (nInsertPosition < 0)
        nInsertPosition = nStandardPageNum;

    // Set up and insert the standard page
    SetupNewPage (
        pPreviousStandardPage,
        pStandardPage,
        sStandardPageName,
        nInsertPosition,
        bIsPageBack,
        bIsPageObj);

    // Set up and insert the notes page
    pNotesPage->SetPageKind(PageKind::Notes);
    SetupNewPage (
        pPreviousNotesPage,
        pNotesPage,
        aNotesPageName,
        nInsertPosition+1,
        bIsPageBack,
        bIsPageObj);

    // Return an index that allows the caller to access the newly inserted
    // pages by using GetSdPage()
    return pStandardPage->GetPageNum() / 2;
}

void SdDrawDocument::SetupNewPage (
    SdPage const * pPreviousPage,
    SdPage* pPage,
    const OUString& sPageName,
    sal_uInt16 nInsertionPoint,
    bool bIsPageBack,
    bool bIsPageObj)
{
    if (pPreviousPage != nullptr)
    {
        pPage->SetSize( pPreviousPage->GetSize() );
        pPage->SetBorder( pPreviousPage->GetLeftBorder(),
            pPreviousPage->GetUpperBorder(),
            pPreviousPage->GetRightBorder(),
            pPreviousPage->GetLowerBorder() );
    }
    pPage->SetName(sPageName);

    InsertPage(pPage, nInsertionPoint);

    if (pPreviousPage != nullptr)
    {
        SdrLayerAdmin& rLayerAdmin = GetLayerAdmin();
        SdrLayerID aBckgrnd = rLayerAdmin.GetLayerID(sUNO_LayerName_background);
        SdrLayerID aBckgrndObj = rLayerAdmin.GetLayerID(sUNO_LayerName_background_objects);
        SdrLayerIDSet aVisibleLayers = pPreviousPage->TRG_GetMasterPageVisibleLayers();
        aVisibleLayers.Set(aBckgrnd, bIsPageBack);
        aVisibleLayers.Set(aBckgrndObj, bIsPageObj);
        pPage->TRG_SetMasterPageVisibleLayers(aVisibleLayers);
    }
}

bool SdDrawDocument::IsOnlySlideBesidesCanvasPage(const SdPage& rPage) const
{
    return HasCanvasPage() && GetSdPageCount(PageKind::Standard) == 2 && !rPage.IsMasterPage()
           && rPage.GetPageKind() == PageKind::Standard && !rPage.IsCanvasPage();
}

bool SdDrawDocument::ValidateCanvasPage(const SdPage* pPage) const
{
    std::unordered_set<SdrPage*> aPreviewPageSet;
    SdrObjListIter aIter(pPage, SdrIterMode::Flat);
    for (SdrObject* pObj = aIter.Next(); pObj; pObj = aIter.Next())
    {
        if (pObj->GetObjIdentifier() != SdrObjKind::Page)
            continue;
        SdrPageObj* pPageObj = static_cast<SdrPageObj*>(pObj);
        SdrPage* pPreviewPage = pPageObj->GetReferencedPage();
        if (!pPreviewPage)
        {
            SAL_WARN("sd", "SdrObject does point to a valid page");
            return false;
        }
        if (aPreviewPageSet.contains(pPreviewPage))
            return false;
        else
            aPreviewPageSet.insert(pPreviewPage);
    }
    if (aPreviewPageSet.size() != o3tl::make_unsigned(GetSdPageCount(PageKind::Standard) - 1))
        return false;
    return true;
}

namespace
{
// The master page of the canvas page was created together with a notes master page of the same
// layout, which follows it. Puts the notes page of the canvas page on that one and returns it, or
// returns null when there is none.
SdPage* putCanvasNotesPageOnItsNotesMaster(SdDrawDocument& rDoc, const SdPage& rCanvasPage)
{
    const SdrPage& rMaster = rCanvasPage.TRG_GetMasterPage();
    const sal_uInt16 nNotesMasterNum = rMaster.GetPageNum() + 1;
    SdPage* pNotesMaster = nNotesMasterNum < rDoc.GetMasterPageCount()
                               ? static_cast<SdPage*>(rDoc.GetMasterPage(nNotesMasterNum))
                               : nullptr;
    if (!pNotesMaster || pNotesMaster->GetPageKind() != PageKind::Notes
        || pNotesMaster->GetLayoutName() != static_cast<const SdPage&>(rMaster).GetLayoutName())
        return nullptr;
    if (SdrPage* pNotesPage = rDoc.GetPage(rCanvasPage.GetPageNum() + 1))
        pNotesPage->TRG_SetMasterPage(*pNotesMaster);
    return pNotesMaster;
}
}

void SdDrawDocument::ImportCanvasPage()
{
    // A view that joins later reads the view settings stored with the document too, while the
    // canvas page may have been removed since: the first slide would be taken for it.
    if (std::exchange(mbCanvasPageSettingUsed, true))
        return;
    if (mpDocSh && mpDocSh->IsLoading())
    {
        mbCanvasPageImportPending = true;
        return;
    }
    ImportLoadedCanvasPage();
}

void SdDrawDocument::FinishCanvasPageImport(bool bLoaded)
{
    if (std::exchange(mbCanvasPageImportPending, false) && bLoaded)
        ImportLoadedCanvasPage();
}

void SdDrawDocument::ImportLoadedCanvasPage()
{
    // what if canvas page is not the first page?
    SdPage* pPage = GetSdPage(0, PageKind::Standard);
    bool bIsCanvasPageValid = ValidateCanvasPage(pPage);
    pPage->SetCanvasPage();
    SdPage* pMPage = static_cast<SdPage*>(&pPage->TRG_GetMasterPage());
    // A document can have the canvas page on the master page of the slides. The canvas page gets a
    // master page of its own then, without objects, as an inserted canvas page has, and its notes
    // page the notes master page that comes with it. This runs at the end of the loading or when
    // the first view reads the view settings, before any edit, so nothing is recorded for undo.
    if (GetMasterPageUserCount(pMPage) > 1)
    {
        pMPage = AddNewMasterPageFromExisting(pMPage, nullptr, /*bUndo=*/false);
        pPage->TRG_SetMasterPage(*pMPage);
        while (pMPage->GetObjCount() > 0)
            pMPage->NbcRemoveObject(0);
        putCanvasNotesPageOnItsNotesMaster(*this, *pPage);
    }
    pMPage->SetCanvasMasterPage();
    // re-populate the previews grid if not valid
    if (!bIsCanvasPageValid)
    {
        while (pPage->GetObjCount() > 0)
        {
            // maybe only SdrPageObj(s) should be removed?
            pPage->NbcRemoveObject(0);
        }
        populatePagePreviewsGrid();
        connectPagePreviews();
    }
    NotifyKitHasOverviewPage(true);
    NotifyKitCanvasPreviewRectangles();
}

OString SdDrawDocument::GetHasOverviewPagePayload(bool bHasOverviewPage)
{
    ::tools::JsonWriter aJsonWriter;
    aJsonWriter.put("commandName", ".uno:HasOverviewPage");
    aJsonWriter.put("state", bHasOverviewPage ? std::string_view("true") : std::string_view("false"));
    return aJsonWriter.finishAndGetAsOString();
}

void SdDrawDocument::NotifyKitHasOverviewPage(bool bHasOverviewPage)
{
    if (!comphelper::COKit::isActive() || !mpDocSh)
        return;
    const OString aPayload = GetHasOverviewPagePayload(bHasOverviewPage);
    // Every view of the document gets the state, because the overview page belongs to the
    // document and not to the view that inserted or deleted it.
    for (SfxViewShell* pViewShell = SfxViewShell::GetFirst(); pViewShell;
         pViewShell = SfxViewShell::GetNext(*pViewShell))
    {
        if (pViewShell->GetObjectShell() == mpDocSh)
            pViewShell->viewCallback(COKitCallbackType::STATE_CHANGED, aPayload);
    }
}

void SdDrawDocument::NotifyViews(COKitCallbackType eType, const OString& rPayload) const
{
    if (!mpDocSh)
        return;

    for (SfxViewShell* pViewShell = SfxViewShell::GetFirst(false); pViewShell;
         pViewShell = SfxViewShell::GetNext(*pViewShell, false))
    {
        if (pViewShell->GetObjectShell() == mpDocSh)
            pViewShell->viewCallback(eType, rPayload);
    }
}

sal_uInt16 SdDrawDocument::GetOrInsertCanvasPage()
{
    if (HasCanvasPage())
        return mpCanvasPage->GetPageNum() / 2;

    // The canvas page is built with undo off. One undo action, recorded once the canvas page is
    // complete, removes and inserts the finished pages and restores the sections.
    const bool bUndo = IsUndoEnabled();
    std::vector<sd::SlideSection> aOldSections;
    if (bUndo)
        aOldSections = GetSectionManager().GetSectionsSnapshot();
    EnableUndo(false);
    comphelper::ScopeGuard aUndoGuard([this, bUndo]() { EnableUndo(bUndo); });

    sal_uInt16 nLastPageNum = GetSdPageCount(PageKind::Standard);
    SdPage* pLastStandardPage = GetSdPage(nLastPageNum - 1, PageKind::Standard);

    sal_uInt16 nCanvasPageIndex = CreatePage(pLastStandardPage, PageKind::Standard,
                                           u"Canvas Page"_ustr, u"Canvas notes page"_ustr,
                                           AutoLayout::AUTOLAYOUT_NONE, AutoLayout::AUTOLAYOUT_NONE,
                                           false, false, pLastStandardPage->GetPageNum() + 2);

    SdPage* pCanvasPage = GetSdPage(nCanvasPageIndex, PageKind::Standard);
    if (!pCanvasPage)
        return 0xffff;

    // move the canvas page to the top
    sal_uInt16 nCanvasPageNum = 2 * nCanvasPageIndex + 1;
    MovePage(nCanvasPageNum, 1); // Canvas page
    MovePage(nCanvasPageNum + 1, 2); // Canvas notes page
    // The page was inserted as the last slide, where it shifted no section. As the first slide,
    // it joins the first section and every later section starts one slide further on.
    GetSectionManager().OnSlideInserted(0);

    const Size aCanvasSize(500000, 500000);

    ResizeCurrentPage(pCanvasPage, aCanvasSize, PageKind::Standard);
    pCanvasPage->SetCanvasPage();

    SdPage* pMasterCanvas = static_cast<SdPage*>(&pCanvasPage->TRG_GetMasterPage());
    pMasterCanvas->SetCanvasMasterPage();

    // Remove all objects inherited from previous page's master page
    while (pMasterCanvas->GetObjCount() > 0)
    {
        pMasterCanvas->NbcRemoveObject(0);
    }

    // The notes page of the canvas page takes the notes master page made with the master page of
    // the canvas page, as it has when the document is loaded, not the notes master of the slide it
    // was made from, which the slides may leave behind for another master.
    SdPage* pNotesMasterCanvas = putCanvasNotesPageOnItsNotesMaster(*this, *pCanvasPage);

    populatePagePreviewsGrid();
    connectPagePreviews();
    NotifyKitCanvasPreviewRectangles();

    aUndoGuard.dismiss();
    EnableUndo(bUndo);
    if (bUndo)
    {
        // Undo runs the actions in reverse order: it removes the notes page, the canvas page and
        // then its master pages, and restores the sections last. Redo inserts the master pages
        // before the canvas page, so the canvas page finds its master page in the document.
        BegUndo(SdResId(STR_INSERTPAGE));
        AddUndo(std::make_unique<sd::UndoSlideSection>(*this, SdResId(STR_INSERTPAGE),
                                                       std::move(aOldSections)));
        AddUndo(SdrUndoFactory::CreateUndoNewPage(*pMasterCanvas));
        // Undo removes the notes master page of the canvas page too.
        if (pNotesMasterCanvas)
            AddUndo(SdrUndoFactory::CreateUndoNewPage(*pNotesMasterCanvas));
        AddUndo(SdrUndoFactory::CreateUndoNewPage(*pCanvasPage));
        if (SdrPage* pCanvasNotesPage = GetPage(pCanvasPage->GetPageNum() + 1))
            AddUndo(SdrUndoFactory::CreateUndoNewPage(*pCanvasNotesPage));
        EndUndo();
    }

    return pCanvasPage->GetPageNum() / 2;
}

sd::UndoManager* SdDrawDocument::GetUndoManager() const
{
    return mpDocSh ? dynamic_cast< sd::UndoManager* >(mpDocSh->GetUndoManager()) : nullptr;
}

static int calculateGridColumns(const sal_uInt16 nCnt)
{
    int n = static_cast<int>(nCnt);
    int srqtN = std::round(std::sqrt(n));

    return (n % srqtN) ? srqtN + 1 : srqtN;
}

void SdDrawDocument::populatePagePreviewsGrid()
{
    sal_uInt16 nPageCnt = GetSdPageCount(PageKind::Standard);
    sal_uInt16 nTotalCol = static_cast<sal_uInt16>(calculateGridColumns(nPageCnt - 1));
    sal_uInt16 nTotalRow = (nPageCnt - 1) / nTotalCol + ((nPageCnt - 1) % nTotalCol ? 1 : 0);

    // width and height of a standard 16:9 page
    sal_uInt16 nWidth = 28000;
    sal_uInt16 nHeight = 15750;

    // the factor by which width & height will be divided
    sal_uInt8 nFactor = 3;

    // TODO: this should also vary based on the available space
    sal_uInt16 nGapWidth = 500;
    sal_uInt16 nGapHeight = 500;

    ::tools::Long nPreviewWidth;
    ::tools::Long nPreviewHeight;
    ::tools::Long nTotalGridWidth;
    ::tools::Long nTotalGridHeight;
    do
    {
        nTotalGridWidth = (nTotalCol - 1) * nGapWidth;
        nTotalGridHeight = (nTotalRow - 1) * nGapHeight;
        nPreviewWidth = (nWidth / nFactor);
        nPreviewHeight = (nHeight / nFactor);
        nTotalGridWidth += nPreviewWidth * nTotalCol;
        nTotalGridHeight += nPreviewHeight * nTotalRow;
        nFactor++;
    }
    while (nTotalGridWidth >= mpCanvasPage->GetWidth() ||
            nTotalGridHeight >= mpCanvasPage->GetHeight());

    ::tools::Long nY = (mpCanvasPage->GetHeight() - nTotalGridHeight) / 2;
    for (sal_uInt16 nRow = 0; nRow < nTotalRow; nRow++)
    {
        ::tools::Long nX = (mpCanvasPage->GetWidth() - nTotalGridWidth) / 2;
        for (sal_uInt16 nCol = 0; nCol < nTotalCol; nCol++)
        {
            sal_uInt16 nCurrentPageIndex = nTotalCol * nRow + nCol + 1;
            if (nCurrentPageIndex == nPageCnt)
                return;
            SdPage* pPage = GetSdPage(nCurrentPageIndex, PageKind::Standard);
            if (pPage->IsCanvasPage()) break;
            const sal_uInt16 nPageNum = pPage->GetPageNum();
            mpCanvasPage->CreatePresObj(PresObjKind::PagePreview, true, ::tools::Rectangle(Point(nX, nY), Size(nPreviewWidth, nPreviewHeight)), OUString(), nPageNum);
            nX += nPreviewWidth + nGapWidth;
        }
        nY += nPreviewHeight + nGapHeight;
    }
}

void SdDrawDocument::updatePagePreviewsGrid(const SdPage* pPage)
{
    if (mbSkipCanvasPreviewUpdates)
        return;
    SdrObjList* pObjList = mpCanvasPage.get();
    sal_uInt16 nTotalPreviews = 0;
    sal_uInt16 nPageCnt = GetSdPageCount(PageKind::Standard) - 1; // do not count canvas page

    std::vector<SdrObject*> aToRemove;
    SdrObjListIter aIter(pObjList, SdrIterMode::Flat);
    for (SdrObject* pObj = aIter.Next(); pObj; pObj = aIter.Next())
    {
        if (pObj->GetObjIdentifier() == SdrObjKind::Page)
        {
            nTotalPreviews++;
            SdrPageObj* pPageObj = static_cast<SdrPageObj*>(pObj);
            if (pPage == pPageObj->GetReferencedPage())
            {
                aToRemove.push_back(pObj);
            }
        }
    }
    for (SdrObject* pObject : aToRemove)
        pObjList->NbcRemoveObject(pObject->GetOrdNum());

    // page inserted
    if (nTotalPreviews < nPageCnt)
    {
        const sal_uInt16 nPageNum = pPage->GetPageNum();
        const ::tools::Long nPreviewWidth = pPage->GetWidth() / 5;
        const ::tools::Long nPreviewHeight = pPage->GetHeight() / 5;
        const ::tools::Long nX = (mpCanvasPage->GetWidth() - nPreviewWidth) / 2;
        const ::tools::Long nY = (mpCanvasPage->GetHeight() - nPreviewHeight) / 2;

        mpCanvasPage->CreatePresObj(PresObjKind::PagePreview, true, ::tools::Rectangle(Point(nX,nY), Size(nPreviewWidth, nPreviewHeight)), OUString(), nPageNum);
    }
    connectPagePreviews();
    NotifyKitCanvasPreviewRectangles();
}

void SdDrawDocument::connectPagePreviews()
{
    if (!HasCanvasPage())
        return;
    SdrObjList* pObjList = mpCanvasPage.get();
    sal_uInt16 nPageCount = GetSdPageCount(PageKind::Standard);
    std::vector<SdrPageObj*> aPageOrder(nPageCount - 1, nullptr);

    SdrObjListIter aIter(pObjList, SdrIterMode::Flat);
    for (SdrObject* pObj = aIter.Next(); pObj; pObj = aIter.Next())
    {
        //remove the existing connectors
        if (pObj->GetObjIdentifier() == SdrObjKind::Edge)
        {
            pObjList->NbcRemoveObject(pObj->GetOrdNum());
        }
        else if (pObj->GetObjIdentifier() == SdrObjKind::Page)
        {
            SdrPageObj* pPageObj = static_cast<SdrPageObj*>(pObj);
            SdPage* pPage = static_cast<SdPage*>(pPageObj->GetReferencedPage());
            sal_uInt16 nIndex = (pPage->GetPageNum() - 1) / 2 - 1; // without canvas page
            aPageOrder[nIndex] = pPageObj;
        }
    }

    // return if the document has only one non-canvas page
    if (nPageCount == 2)
        return;

    for (size_t i = 0; i < aPageOrder.size() - 1; i++)
    {
        SdrPageObj* pPageObj1 = aPageOrder[i];
        SdrPageObj* pPageObj2 = aPageOrder[i + 1];

        if (!pPageObj1 || !pPageObj2)
            continue;

        ::tools::Rectangle aRect1 = pPageObj1->GetSnapRect();
        ::tools::Rectangle aRect2 = pPageObj2->GetSnapRect();

        Point aStart(aRect1.RightCenter());
        Point aEnd(aRect2.LeftCenter());

        rtl::Reference<SdrObject> pObj(
            SdrObjFactory::MakeNewObject(*this, SdrInventor::Default, SdrObjKind::Edge));

        SdrEdgeObj* pEdge = dynamic_cast<SdrEdgeObj*>(pObj.get());
        pEdge->SetTailPoint(true, aStart);
        pEdge->SetTailPoint(false, aEnd);

        // glue the connectors to preview shapes
        pEdge->ConnectToNode(true,  pPageObj1);
        pEdge->ConnectToNode(false, pPageObj2);

        SfxItemSet aAttr(GetPool());

        // curved connector
        aAttr.Put(SdrEdgeKindItem(SdrEdgeKind::Bezier));

        // copied from FuConstructRectangle::SetLineEnds
        ::basegfx::B2DPolyPolygon aArrow(
            ConstructHelper::GetLineEndPoly(RID_SVXSTR_ARROW, *this));
        if (!aArrow.count())
        {
            ::basegfx::B2DPolygon aNewArrow;
            aNewArrow.append(::basegfx::B2DPoint(10.0, 0.0));
            aNewArrow.append(::basegfx::B2DPoint(0.0, 30.0));
            aNewArrow.append(::basegfx::B2DPoint(20.0, 30.0));
            aNewArrow.setClosed(true);
            aArrow.append(aNewArrow);
        }

        ::tools::Long nWidth = 600;
        aAttr.Put(XLineEndItem(SdResId(RID_SVXSTR_ARROW), aArrow));
        aAttr.Put(XLineEndWidthItem(nWidth));

        pEdge->SetMergedItemSet(aAttr);

        pObj->SetMarkProtect(true);
        mpCanvasPage->NbcInsertObject(pObj.get());
    }
}

SdrPageObj* SdDrawDocument::GetCanvasPreviewForPart(sal_uInt16 nPart) const
{
    if (!HasCanvasPage())
        return nullptr;
    SdrObjListIter aIter(mpCanvasPage.get(), SdrIterMode::Flat);
    for (SdrObject* pObject = aIter.Next(); pObject; pObject = aIter.Next())
    {
        if (pObject->GetObjIdentifier() != SdrObjKind::Page)
            continue;
        SdrPageObj* pPageObject = static_cast<SdrPageObj*>(pObject);
        SdrPage* pPage = pPageObject->GetReferencedPage();
        if (pPage && (pPage->GetPageNum() - 1) / 2 == nPart)
            return pPageObject;
    }
    return nullptr;
}

OString SdDrawDocument::GetCanvasPreviewRectanglesPayload() const
{
    ::tools::JsonWriter aJsonWriter;
    aJsonWriter.put("commandName", ".uno:CanvasPreviewRects");
    {
        auto aState = aJsonWriter.startNode("state");
        auto aPreviews = aJsonWriter.startArray("previews");
        SdrObjListIter aIter(mpCanvasPage.get(), SdrIterMode::Flat);
        for (SdrObject* pObject = aIter.Next(); pObject; pObject = aIter.Next())
        {
            if (pObject->GetObjIdentifier() != SdrObjKind::Page)
                continue;
            SdrPageObj* pPageObject = static_cast<SdrPageObj*>(pObject);
            SdrPage* pPage = pPageObject->GetReferencedPage();
            if (!pPage)
                continue;
            const ::tools::Rectangle aRectangle = pPageObject->GetSnapRect();
            auto aEntry = aJsonWriter.startStruct();
            aJsonWriter.put("part", static_cast<sal_Int32>((pPage->GetPageNum() - 1) / 2));
            aJsonWriter.put("x", o3tl::toTwips(aRectangle.Left(), o3tl::Length::mm100));
            aJsonWriter.put("y", o3tl::toTwips(aRectangle.Top(), o3tl::Length::mm100));
            aJsonWriter.put("width", o3tl::toTwips(aRectangle.GetWidth(), o3tl::Length::mm100));
            aJsonWriter.put("height", o3tl::toTwips(aRectangle.GetHeight(), o3tl::Length::mm100));
        }
    }
    return aJsonWriter.finishAndGetAsOString();
}

void SdDrawDocument::NotifyKitCanvasPreviewRectangles()
{
    if (!comphelper::COKit::isActive() || !HasCanvasPage())
        return;
    const OString aPayload = GetCanvasPreviewRectanglesPayload();
    // The current view can be the one of another document, while this one is loaded as embedded.
    if (SfxViewShell* pViewShell = SfxViewShell::Current();
        pViewShell && pViewShell->GetObjectShell() == mpDocSh)
    {
        pViewShell->viewCallback(COKitCallbackType::STATE_CHANGED, aPayload);
        pViewShell->NotifyOtherViews(COKitCallbackType::STATE_CHANGED,
                                     ".uno:CanvasPreviewRects"_ostr, aPayload);
    }
}

Point SdDrawDocument::ConvertCanvasPointToSlide(const Point& rCanvasPoint,
                                                const SdrPageObj& rPreview)
{
    const ::tools::Rectangle aPreviewRectangle = rPreview.GetSnapRect();
    const SdrPage* pSlide = rPreview.GetReferencedPage();
    if (!pSlide || aPreviewRectangle.IsEmpty())
        return Point();
    const double fScaleX = double(pSlide->GetWidth()) / aPreviewRectangle.GetWidth();
    const double fScaleY = double(pSlide->GetHeight()) / aPreviewRectangle.GetHeight();
    return Point(basegfx::fround((rCanvasPoint.X() - aPreviewRectangle.Left()) * fScaleX),
                 basegfx::fround((rCanvasPoint.Y() - aPreviewRectangle.Top()) * fScaleY));
}

::tools::Rectangle
SdDrawDocument::ConvertCanvasRectangleToSlide(const ::tools::Rectangle& rCanvasRectangle,
                                              const SdrPageObj& rPreview)
{
    return ::tools::Rectangle(ConvertCanvasPointToSlide(rCanvasRectangle.TopLeft(), rPreview),
                              ConvertCanvasPointToSlide(rCanvasRectangle.BottomRight(), rPreview));
}

::tools::Rectangle
SdDrawDocument::ConvertSlideRectangleToCanvas(const ::tools::Rectangle& rSlideRectangle,
                                              const SdrPageObj& rPreview)
{
    const ::tools::Rectangle aPreviewRectangle = rPreview.GetSnapRect();
    const SdrPage* pSlide = rPreview.GetReferencedPage();
    if (!pSlide || !pSlide->GetWidth() || !pSlide->GetHeight())
        return ::tools::Rectangle();
    const double fScaleX = double(aPreviewRectangle.GetWidth()) / pSlide->GetWidth();
    const double fScaleY = double(aPreviewRectangle.GetHeight()) / pSlide->GetHeight();
    const Point aTopLeft(
        aPreviewRectangle.Left() + basegfx::fround(rSlideRectangle.Left() * fScaleX),
        aPreviewRectangle.Top() + basegfx::fround(rSlideRectangle.Top() * fScaleY));
    const Point aBottomRight(
        aPreviewRectangle.Left() + basegfx::fround(rSlideRectangle.Right() * fScaleX),
        aPreviewRectangle.Top() + basegfx::fround(rSlideRectangle.Bottom() * fScaleY));
    return ::tools::Rectangle(aTopLeft, aBottomRight);
}

void SdDrawDocument::MoveShapeBetweenPages(SdrObject& rObject, SdPage& rTargetPage,
                                           const ::tools::Rectangle& rNewRectangle)
{
    SdrPage* pSourcePage = rObject.getSdrPageFromSdrObject();
    if (!pSourcePage || pSourcePage == &rTargetPage)
        return;

    // The object leaves its page mid-way through; the reference keeps it alive until it is
    // inserted again.
    rtl::Reference<SdrObject> xObject(&rObject);
    const bool bUndo = IsUndoEnabled();

    if (bUndo)
    {
        BegUndo(SdResId(STR_UNDO_MOVE_SHAPE_TO_PAGE));
        AddUndo(GetSdrUndoFactory().CreateUndoRemoveObject(rObject));
    }
    pSourcePage->RemoveObject(rObject.GetOrdNum());

    std::unique_ptr<SdrUndoAction> pGeometryUndo;
    if (bUndo)
        pGeometryUndo = GetSdrUndoFactory().CreateUndoGeoObject(rObject);
    rObject.SetLogicRect(rNewRectangle);
    if (bUndo)
        AddUndo(std::move(pGeometryUndo));

    rTargetPage.InsertObject(&rObject);
    if (bUndo)
    {
        AddUndo(SdrUndoFactory::CreateUndoInsertObject(rObject));
        EndUndo();
    }
}
/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
