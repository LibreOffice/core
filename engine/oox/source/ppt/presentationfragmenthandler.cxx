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

#include <sal/config.h>

#include <unordered_set>

#include <comphelper/anytostring.hxx>
#include <comphelper/propertyvalue.hxx>
#include <comphelper/sequence.hxx>
#include <comphelper/sequenceashashmap.hxx>
#include <o3tl/string_view.hxx>
#include <sal/log.hxx>
#include <tools/multisel.hxx>
#include <comphelper/diagnose_ex.hxx>
#include <i18nlangtag/languagetag.hxx>
#include <i18nlangtag/mslangid.hxx>

#include <frozen/bits/defines.h>
#include <frozen/bits/elsa_std.h>
#include <frozen/unordered_map.h>

#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/container/XNamed.hpp>
#include <com/sun/star/document/XDocumentProperties.hpp>
#include <com/sun/star/document/XDocumentPropertiesSupplier.hpp>
#include <com/sun/star/drawing/XMasterPagesSupplier.hpp>
#include <com/sun/star/drawing/XDrawPages.hpp>
#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <com/sun/star/drawing/XMasterPageTarget.hpp>
#include <com/sun/star/frame/XModel.hpp>
#include <com/sun/star/i18n/ScriptType.hpp>
#include <com/sun/star/io/XInputStream.hpp>
#include <com/sun/star/text/XTextField.hpp>
#include <com/sun/star/xml/dom/XDocument.hpp>
#include <com/sun/star/xml/sax/XFastSAXSerializable.hpp>
#include <com/sun/star/presentation/XPresentationPage.hpp>
#include <com/sun/star/task/XStatusIndicator.hpp>
#include <com/sun/star/presentation/XCustomPresentationSupplier.hpp>
#include <com/sun/star/container/XIndexContainer.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/lang/XSingleServiceFactory.hpp>
#include <com/sun/star/container/XNameContainer.hpp>
#include <com/sun/star/beans/XPropertyState.hpp>
#include <com/sun/star/style/XStyleFamiliesSupplier.hpp>
#include <com/sun/star/util/XComplexColor.hpp>

#include <docmodel/theme/ColorSet.hxx>
#include <docmodel/theme/Theme.hxx>
#include <docmodel/uno/UnoComplexColor.hxx>
#include <oox/drawingml/theme.hxx>
#include <oox/drawingml/drawingmltypes.hxx>
#include <oox/drawingml/themefragmenthandler.hxx>
#include <drawingml/textbody.hxx>
#include <drawingml/textfield.hxx>
#include <drawingml/textliststylecontext.hxx>
#include <drawingml/textparagraph.hxx>
#include <drawingml/textrun.hxx>
#include <oox/helper/attributelist.hxx>
#include <oox/ole/olestorage.hxx>
#include <oox/ole/vbaproject.hxx>
#include <oox/ppt/pptshape.hxx>
#include <oox/ppt/presentationfragmenthandler.hxx>
#include <ppt/pageidentifier.hxx>
#include <oox/ppt/slidefragmenthandler.hxx>
#include <oox/ppt/layoutfragmenthandler.hxx>
#include <oox/ppt/moderncommentsfragmenthandler.hxx>
#include <oox/ppt/pptimport.hxx>
#include <oox/token/namespaces.hxx>
#include <oox/token/relationship.hxx>
#include <oox/token/tokens.hxx>
#include <sax/fastattribs.hxx>
#include <sax/tools/converter.hxx>
#include <svx/annotation/Annotation.hxx>
#include <o3tl/safeint.hxx>
#include <o3tl/unit_conversion.hxx>

#include <com/sun/star/office/XAnnotation.hpp>
#include <com/sun/star/office/XAnnotationAccess.hpp>
#include <ooxresid.hxx>
#include <strings.hrc>

#include "EmbeddedFontListContext.hxx"

using namespace ::com::sun::star;
using namespace ::oox::core;
using namespace ::oox::drawingml;
using namespace ::cpo;
using namespace ::cpo::uno;
using namespace ::com::sun::star::beans;
using namespace ::com::sun::star::drawing;
using namespace ::com::sun::star::presentation;
using namespace ::com::sun::star::xml::sax;

namespace oox::ppt
{

namespace
{
constexpr auto constPredefinedClrTokens = frozen::make_unordered_map<PredefinedClrSchemeId, sal_Int32>
({
    { dk1, XML_dk1 },
    { lt1, XML_lt1 },
    { dk2, XML_dk2 },
    { lt2, XML_lt2 },
    { accent1, XML_accent1 },
    { accent2, XML_accent2 },
    { accent3, XML_accent3 },
    { accent4, XML_accent4 },
    { accent5, XML_accent5 },
    { accent6, XML_accent6 },
    { hlink, XML_hlink },
    { folHlink, XML_folHlink }
});

sal_Int32 getPredefinedClrTokens(PredefinedClrSchemeId eID)
{
    auto iterator = constPredefinedClrTokens.find(eID);
    if (iterator == constPredefinedClrTokens.end())
        return XML_TOKEN_INVALID;
    return iterator->second;
}

/** Reads a slide master's <p:sldLayoutIdLst> */
class SldLayoutIdListFragmentHandler final : public FragmentHandler2
{
public:
    SldLayoutIdListFragmentHandler(XmlFilterBase& rFilter, const OUString& rFragmentPath,
                                   std::vector<OUString>& rRelIds)
        : FragmentHandler2(rFilter, rFragmentPath)
        , mrRelIds(rRelIds)
    {
    }

    ContextHandlerRef onCreateContext(sal_Int32 nElement, const AttributeList& rAttribs) override
    {
        switch (nElement)
        {
            case PPT_TOKEN(sldMaster):
            case PPT_TOKEN(sldLayoutIdLst):
                return this;
            case PPT_TOKEN(sldLayoutId):
                mrRelIds.push_back(rAttribs.getStringDefaulted(R_TOKEN(id)));
                break;
        }
        return nullptr;
    }

private:
    std::vector<OUString>& mrRelIds;
};

/** The layouts of a slide master, in the order the master lists them.

    The relations carry no order at all: a relationship id is opaque, and a producer may assign any
    id to any part. */
std::vector<OUString> getLayoutFragmentPaths(XmlFilterBase& rFilter,
                                             const OUString& rMasterFragmentPath,
                                             const Relations& rMasterRelations)
{
    std::vector<OUString> aRelIds;
    rFilter.importFragment(
        new SldLayoutIdListFragmentHandler(rFilter, rMasterFragmentPath, aRelIds));

    std::vector<OUString> aPaths;
    std::unordered_set<OUString> aNamedRelIds;
    for (const OUString& rRelId : aRelIds)
    {
        OUString aPath = rMasterRelations.getFragmentPathFromRelId(rRelId);
        if (aPath.isEmpty())
            continue;

        aPaths.push_back(aPath);
        aNamedRelIds.insert(rRelId);
    }

    // A layout the list does not name still gets its master page, as it did before the list was
    // consulted at all.
    for (const auto& [rRelId, rRelation] : rMasterRelations)
    {
        if (!rRelation.maType.endsWith("relationships/slideLayout")
            || aNamedRelIds.contains(rRelId))
            continue;

        aPaths.push_back(rMasterRelations.getFragmentPathFromRelation(rRelation));
    }

    return aPaths;
}

/** Turns the threaded comments of one slide into annotations on that slide.

    Each entry becomes one annotation, and a reply is linked to the root it
    hangs off. The time an entry carries is stored as the file has it, and so is
    the position a root gives.
 */
void lcl_insertModernComments(const std::vector<ModernComment>& rComments,
                              const ModernCommentAuthorList& rAuthors,
                              const uno::Reference<drawing::XDrawPage>& xSlide)
{
    uno::Reference<office::XAnnotationAccess> xAnnotationAccess(xSlide, uno::UNO_QUERY);
    if (!xAnnotationAccess.is())
        return;

    std::vector<rtl::Reference<sdr::annotation::Annotation>> aInserted;
    aInserted.reserve(rComments.size());
    for (auto const& rComment : rComments)
    {
        uno::Reference<office::XAnnotation> xAnnotation(
            xAnnotationAccess->createAndInsertAnnotation());
        xAnnotation->setAuthor(rAuthors.getName(rComment.maAuthorId));
        xAnnotation->setInitials(rAuthors.getInitials(rComment.maAuthorId));
        util::DateTime aDateTime;
        if (::sax::Converter::parseDateTime(aDateTime, rComment.maCreated))
        {
            // The value is a moment in UTC, so it goes in both slots: as the moment, and as the
            // wall clock, which is the best the entry can offer for one since the file records
            // no zone for its author.
            xAnnotation->setDateTime(aDateTime);
            xAnnotation->setDateTimeUTC(aDateTime);
        }
        // A reply has no position of its own in the file, and it is shown beside the root it
        // answers, so it takes the position of that root. The annotation holds millimetres.
        const ModernComment& rPositioned
            = rComment.mnParentIndex >= 0
                      && o3tl::make_unsigned(rComment.mnParentIndex) < rComments.size()
                  ? rComments[rComment.mnParentIndex]
                  : rComment;
        if (rPositioned.mbHasPosition)
        {
            xAnnotation->setPosition(geometry::RealPoint2D(
                o3tl::convert(double(rPositioned.mnPositionX), o3tl::Length::emu, o3tl::Length::mm),
                o3tl::convert(double(rPositioned.mnPositionY), o3tl::Length::emu, o3tl::Length::mm)));
        }
        uno::Reference<text::XText> xText(xAnnotation->getTextRange());
        xText->setString(rComment.maText);

        rtl::Reference<sdr::annotation::Annotation> xInserted(
            dynamic_cast<sdr::annotation::Annotation*>(xAnnotation.get()));
        if (xInserted.is())
        {
            // Every one of these comments can be replied to and resolved.
            xInserted->SetThreaded(true);
            xInserted->SetResolved(rComment.mbResolved);
            if (rComment.mnParentIndex >= 0
                && o3tl::make_unsigned(rComment.mnParentIndex) < aInserted.size()
                && aInserted[rComment.mnParentIndex].is())
            {
                xInserted->SetParentId(aInserted[rComment.mnParentIndex]->GetId());
            }
        }
        aInserted.push_back(xInserted);
    }
}

/** Gives each theme color of the drawing styles the color it has in the theme of the file.

    The drawing styles start with the colors of the built-in theme, and a shape drawn later takes
    them. Its theme colors are saved as references to the theme of the file, so the color the shape
    shows has to come from that theme too.
 */
void lcl_applyThemeToDrawingStyles(const Reference<frame::XModel>& xModel,
                                   const model::ColorSet& rColorSet)
{
    Reference<style::XStyleFamiliesSupplier> xFamiliesSupplier(xModel, UNO_QUERY);
    if (!xFamiliesSupplier.is())
        return;
    Reference<style::XStyleFamilies> xFamilies = xFamiliesSupplier->getStyleFamilies();
    if (!xFamilies->hasByName(u"graphics"_ustr))
        return;
    Reference<container::XNameAccess> xStyles(xFamilies->getStyleFamilyByName(u"graphics"_ustr),
                                              UNO_QUERY_THROW);
    for (const OUString& rStyleName : xStyles->getElementNames())
    {
        Reference<beans::XPropertySet> xStyle(xStyles->getByName(rStyleName), UNO_QUERY);
        Reference<beans::XPropertyState> xState(xStyle, UNO_QUERY);
        if (!xStyle.is() || !xState.is())
            continue;
        Reference<beans::XPropertySetInfo> xInfo = xStyle->getPropertySetInfo();
        for (const auto& [rColorName, rComplexColorName] :
             { std::pair(u"FillColor"_ustr, u"FillComplexColor"_ustr),
               std::pair(u"LineColor"_ustr, u"LineComplexColor"_ustr),
               std::pair(u"CharColor"_ustr, u"CharComplexColor"_ustr) })
        {
            if (!xInfo->hasPropertyByName(rColorName)
                || !xInfo->hasPropertyByName(rComplexColorName)
                || xState->getPropertyState(rComplexColorName) != beans::PropertyState_DIRECT_VALUE)
                continue;
            Reference<util::XComplexColor> xComplexColor;
            xStyle->getPropertyValue(rComplexColorName) >>= xComplexColor;
            if (!xComplexColor.is())
                continue;
            model::ComplexColor aComplexColor = model::color::getFromXComplexColor(xComplexColor);
            if (!aComplexColor.isValidThemeType())
                continue;
            ::Color aColor = rColorSet.resolveOOXMLColor(aComplexColor);
            aComplexColor.setFinalColor(aColor);
            // A new plain color clears the theme color, so the theme color is set after it.
            xStyle->setPropertyValue(rColorName, Any(aColor));
            xStyle->setPropertyValue(rComplexColorName,
                                     Any(model::color::createXComplexColor(aComplexColor)));
        }
    }
}
} // end anonymous ns

PresentationFragmentHandler::PresentationFragmentHandler(XmlFilterBase& rFilter, const OUString& rFragmentPath)
    : FragmentHandler2( rFilter, rFragmentPath )
    , mpTextListStyle( std::make_shared<TextListStyle>() )
    , mbCommentAuthorsRead(false)
{
    TextParagraphPropertiesArray& rParagraphDefaultsVector( mpTextListStyle->getListStyle() );
    for (auto & elem : rParagraphDefaultsVector)
    {
        // ppt is having zero bottom margin per default, whereas OOo is 0,5cm,
        // so this attribute needs to be set always
        elem.getParaBottomMargin() = TextSpacing( 0 );
    }
}

PresentationFragmentHandler::~PresentationFragmentHandler() noexcept
{
}

void PresentationFragmentHandler::importSlideNames(const XmlFilterBase& rFilter, const std::vector<SlidePersistPtr>& rSlidePersist)
{
    sal_Int32 nMaxPages = rSlidePersist.size();
    for (sal_Int32 nPage = 0; nPage < nMaxPages; nPage++)
    {
        OUString aTitleText = rSlidePersist[nPage]->getTitleText();
        if (!aTitleText.isEmpty())
        {
            // just a magic value but we don't want to drop out slide names which are too long
            if (aTitleText.getLength() > 63)
                aTitleText = aTitleText.copy(0, 63);
            bool bUseTitleAsSlideName = !aTitleText.isEmpty();
            // check duplicated title name
            if (bUseTitleAsSlideName)
            {
                sal_Int32 nCount = 1;
                Reference<XDrawPagesSupplier> xDPS(rFilter.getModel(), UNO_QUERY_THROW);
                Reference<XDrawPages> xDrawPages(xDPS->getDrawPages(), UNO_SET_THROW);
                for (sal_Int32 i = 0; i < nPage; ++i)
                {
                    Reference<XDrawPage> xDrawPage(xDrawPages->getDrawPageByIndex(i));
                    Reference<container::XNamed> xNamed(xDrawPage, UNO_QUERY_THROW);
                    std::u16string_view sRest;
                    if (o3tl::starts_with(xNamed->getName(), aTitleText, &sRest)
                        && (sRest.empty()
                            || (o3tl::starts_with(sRest, u" (") && o3tl::ends_with(sRest, u")")
                                && o3tl::toInt32(sRest.substr(2, sRest.size() - 3)) > 0)))
                        nCount++;
                }
                Reference<container::XNamed> xName(rSlidePersist[nPage]->getPage(), UNO_QUERY_THROW);
                xName->setName(
                    aTitleText
                    + (nCount == 1 ? u""_ustr : " (" + OUString::number(nCount) + ")"));
            }
        }
    }
}

void PresentationFragmentHandler::importCustomSlideShow(std::vector<CustomShow>& rCustomShowList)
{
    PowerPointImport& rFilter = dynamic_cast<PowerPointImport&>(getFilter());
    Reference<frame::XModel> xModel(rFilter.getModel());
    Reference<XDrawPagesSupplier> xDrawPagesSupplier(xModel, UNO_QUERY_THROW);
    Reference<XDrawPages> xDrawPages(xDrawPagesSupplier->getDrawPages(), UNO_SET_THROW);

    Reference<css::lang::XSingleServiceFactory> mxShowFactory;
    Reference<css::container::XNameContainer> mxShows;
    Reference<XCustomPresentationSupplier> xShowsSupplier(xModel, UNO_QUERY);
    if (xShowsSupplier.is())
    {
        mxShows = xShowsSupplier->getCustomPresentations();
        mxShowFactory.set(mxShows, UNO_QUERY);
    }

    for (size_t i = 0; i < rCustomShowList.size(); ++i)
    {
        Reference<css::container::XIndexContainer> xShow(mxShowFactory->createInstance(),
                                                                    UNO_QUERY);
        if (xShow.is())
        {
            static constexpr OUString sSlide = u"slides/slide"_ustr;
            for (size_t j = 0; j < rCustomShowList[i].maSldLst.size(); ++j)
            {
                OUString sCustomSlide = rCustomShowList[i].maSldLst[j];
                sal_Int32 nPageNumber = 0;
                if (sCustomSlide.match(sSlide))
                    nPageNumber = o3tl::toInt32(sCustomSlide.subView(sSlide.getLength()));

                Reference<XDrawPage> xPage = xDrawPages->getDrawPageByIndex(nPageNumber - 1);
                if (xPage.is())
                    xShow->insertByIndex(xShow->getCount(), Any(xPage));
            }

            Any aAny;
            aAny <<= xShow;
            mxShows->insertByName(rCustomShowList[i].maCustomShowName, aAny);
        }
    }
}

namespace
{
/** Gathers the placeholders a slide master states for itself.

    A master page of the model stands for one layout and holds what that layout states, so a
    placeholder the master states and the layout leaves out has nowhere to live. Its name, its
    index and the place it takes are kept beside the model, in the units the file states them in. */
// What an area of the master says, line by line. A field stands for a value that a reader
// fills in, such as the number of a slide, so an area holding one says nothing of its own.
OUString masterPlaceholderText(const oox::drawingml::ShapePtr& rxShape)
{
    const oox::drawingml::TextBodyPtr& rxTextBody = rxShape->getTextBody();
    if (!rxTextBody)
        return OUString();

    OUStringBuffer aText;
    for (const auto& rxParagraph : rxTextBody->getParagraphs())
    {
        if (!aText.isEmpty())
            aText.append("\n");
        for (const auto& rxRun : rxParagraph->getRuns())
        {
            if (dynamic_cast<const oox::drawingml::TextField*>(rxRun.get()))
                return OUString();
            aText.append(rxRun->getText());
        }
    }

    const OUString aLines = aText.makeStringAndClear();
    return o3tl::trim(aLines).empty() ? OUString() : aLines;
}

void collectMasterPlaceholders(const std::vector<oox::drawingml::ShapePtr>& rShapes,
                               std::vector<beans::PropertyValue>& rList)
{
    for (const auto& pShape : rShapes)
    {
        const auto* pPPTShape = dynamic_cast<const PPTShape*>(pShape.get());
        if (pPPTShape && pPPTShape->getSubType() && pPPTShape->getShapeLocation() == Master)
        {
            const cpo::uno::Sequence<beans::PropertyValue> aOne{
                comphelper::makePropertyValue(u"Type"_ustr, pPPTShape->getSubType()),
                comphelper::makePropertyValue(
                    u"Index"_ustr, pPPTShape->getSubTypeIndex().value_or(sal_Int32(-1))),
                comphelper::makePropertyValue(u"X"_ustr, pShape->getPosition().X),
                comphelper::makePropertyValue(u"Y"_ustr, pShape->getPosition().Y),
                comphelper::makePropertyValue(u"Width"_ustr, pShape->getSize().Width),
                comphelper::makePropertyValue(u"Height"_ustr, pShape->getSize().Height),
                comphelper::makePropertyValue(u"Text"_ustr, masterPlaceholderText(pShape))
            };
            rList.push_back(
                comphelper::makePropertyValue(OUString::number(rList.size()), aOne));
        }

        collectMasterPlaceholders(pShape->getChildren(), rList);
    }
}
}

void PresentationFragmentHandler::importMasterSlide(const Reference<frame::XModel>& xModel,
                                                    PowerPointImport& rFilter,
                                                    const OUString& rMasterFragmentPath)
{
    SlidePersistPtr pMasterPersistPtr;
    Reference< drawing::XDrawPage > xMasterPage;
    Reference< drawing::XMasterPagesSupplier > xMPS( xModel, uno::UNO_QUERY_THROW );
    Reference< drawing::XDrawPages > xMasterPages( xMPS->getMasterPages(), uno::UNO_SET_THROW );
    RelationsRef xMasterRelations = rFilter.importRelations( rMasterFragmentPath );

    for (const OUString& aLayoutFragmentPath :
         getLayoutFragmentPaths(rFilter, rMasterFragmentPath, *xMasterRelations))
    {
        sal_Int32 nIndex;
        if( rFilter.getMasterPages().empty() )
        {
            nIndex = 0;
            xMasterPage = xMasterPages->getDrawPageByIndex( nIndex );
        }
        else
        {
            nIndex = xMasterPages->getCount();
            xMasterPage = xMasterPages->insertNewByIndex( nIndex );
        }

        pMasterPersistPtr = std::make_shared<SlidePersist>( rFilter, true, false, xMasterPage,
                                                            std::make_shared<PPTShape>( Master, u"com.sun.star.drawing.GroupShape"_ustr ), mpTextListStyle );
        pMasterPersistPtr->setLayoutPath( aLayoutFragmentPath );
        rFilter.getMasterPages().push_back( pMasterPersistPtr );
        rFilter.setActualSlidePersist( pMasterPersistPtr );
        FragmentHandlerRef xMasterFragmentHandler( new SlideFragmentHandler( rFilter, rMasterFragmentPath, pMasterPersistPtr, Master ) );

        // set the correct theme
        OUString aThemeFragmentPath = xMasterFragmentHandler->getFragmentPathFromFirstTypeFromOfficeDoc( u"theme" );
        if( !aThemeFragmentPath.isEmpty() )
        {
            bool bRead = false;
            oox::drawingml::ThemePtr pThemePtr = rFilter.importTheme(aThemeFragmentPath, bRead);
            pMasterPersistPtr->setTheme(pThemePtr);
            if (bRead)
                saveThemeToGrabBag(pThemePtr, nIndex + 1);
        }
        importSlide( xMasterFragmentHandler, pMasterPersistPtr );

        // What the master states for itself, read before the layout adds its own shapes
        std::vector<beans::PropertyValue> aMasterPlaceholders;
        collectMasterPlaceholders(pMasterPersistPtr->getShapes()->getChildren(),
                                  aMasterPlaceholders);

        /* Save the master's clrMap before importing the layouts. A layout's
        clrMapOvr/overrideClrMapping element replaces the shared master persist's
        clrMap with the layout-local override */
        oox::drawingml::ClrMapPtr pMasterClrMap = pMasterPersistPtr->getClrMap();
        saveColorMapToGrabBag(pMasterClrMap);

        rFilter.importFragment( new LayoutFragmentHandler( rFilter, aLayoutFragmentPath, pMasterPersistPtr ) );

        // Check if layout had a color map override (clrMap changed during layout import)
        if (pMasterPersistPtr->getClrMap() != pMasterClrMap && pMasterPersistPtr->getClrMap())
        {
            saveLayoutColorMapToGrabBag(pMasterPersistPtr->getClrMap(), nIndex);
        }

        pMasterPersistPtr->createBackground( rFilter );
        pMasterPersistPtr->createXShapes( rFilter );

        uno::Reference< beans::XPropertySet > xSet(pMasterPersistPtr->getPage(), uno::UNO_QUERY_THROW);
        xSet->setPropertyValue(u"SlideLayout"_ustr, Any(pMasterPersistPtr->getLayoutFromValueToken()));

        saveMasterPlaceholdersToGrabBag(pMasterPersistPtr->getPage(), aMasterPlaceholders);

        oox::drawingml::ThemePtr pTheme = pMasterPersistPtr->getTheme();
        if (pTheme)
        {
            pTheme->addTheme(pMasterPersistPtr->getPage());
        }
    }
}

void PresentationFragmentHandler::saveMasterPlaceholdersToGrabBag(
    const cpo::uno::Reference<drawing::XDrawPage>& rxPage,
    const std::vector<beans::PropertyValue>& rPlaceholders)
{
    if (rPlaceholders.empty())
        return;

    try
    {
        const OUString aPageKey = getPageIdentifier(rxPage);
        uno::Reference<beans::XPropertySet> xDocProps(getFilter().getModel(), uno::UNO_QUERY);
        if (aPageKey.isEmpty() || !xDocProps.is())
            return;

        uno::Reference<beans::XPropertySetInfo> xPropsInfo = xDocProps->getPropertySetInfo();
        static constexpr OUString aGrabBagPropName = u"InteropGrabBag"_ustr;
        if (!xPropsInfo.is() || !xPropsInfo->hasPropertyByName(aGrabBagPropName))
            return;

        comphelper::SequenceAsHashMap aGrabBag(xDocProps->getPropertyValue(aGrabBagPropName));

        // One entry for every master page, under the identifier the page holds, which stays
        // the same when the page is renamed and when the pages are numbered differently
        static constexpr OUString aKey = u"OOXMasterPlaceholders"_ustr;
        comphelper::SequenceAsHashMap aPerPage;
        const auto aIter = aGrabBag.find(aKey);
        if (aIter != aGrabBag.end())
            aPerPage << aIter->second;

        aPerPage[aPageKey] <<= comphelper::containerToSequence(rPlaceholders);

        aGrabBag[aKey] <<= aPerPage.getAsConstPropertyValueList();
        xDocProps->setPropertyValue(aGrabBagPropName,
                                    cpo::uno::Any(aGrabBag.getAsConstPropertyValueList()));
    }
    catch (const cpo::uno::Exception&)
    {
        SAL_WARN("oox", "oox::ppt::PresentationFragmentHandler::saveMasterPlaceholdersToGrabBag,"
                        " Failed to save grab bag");
    }
}

void PresentationFragmentHandler::saveThemeToGrabBag(const oox::drawingml::ThemePtr& pThemePtr,
                                                     sal_Int32 nThemeIdx)
{
    if (!pThemePtr)
        return;

    try
    {
        uno::Reference<beans::XPropertySet> xDocProps(getFilter().getModel(), uno::UNO_QUERY);
        if (xDocProps.is())
        {
            uno::Reference<beans::XPropertySetInfo> xPropsInfo = xDocProps->getPropertySetInfo();

            static constexpr OUString aGrabBagPropName = u"InteropGrabBag"_ustr;
            if (xPropsInfo.is() && xPropsInfo->hasPropertyByName(aGrabBagPropName))
            {
                // get existing grab bag
                comphelper::SequenceAsHashMap aGrabBag(xDocProps->getPropertyValue(aGrabBagPropName));

                comphelper::SequenceAsHashMap aThemesHashMap;

                // create current theme
                cpo::uno::Sequence<beans::PropertyValue> aCurrentTheme(PredefinedClrSchemeId::Count);
                auto pCurrentTheme = aCurrentTheme.getArray();

                ClrScheme rClrScheme = pThemePtr->getClrScheme();
                for (int nId = PredefinedClrSchemeId::dk2; nId != PredefinedClrSchemeId::Count; nId++)
                {
                    auto eID = static_cast<PredefinedClrSchemeId>(nId);
                    sal_uInt32 nToken = getPredefinedClrTokens(eID);
                    OUString sName(getPredefinedClrNames(eID));
                    ::Color nColor;

                    rClrScheme.getColor(nToken, nColor);

                    pCurrentTheme[nId].Name = sName;
                    pCurrentTheme[nId].Value <<= nColor;
                }


                cpo::uno::Sequence<beans::PropertyValue> aTheme{
                    // add new theme to the sequence
                    // Export code uses the master slide's index to find the right theme
                    // so use the same index in the grabbag.
                    comphelper::makePropertyValue(
                        "ppt/theme/theme" + OUString::number(nThemeIdx) + ".xml", aCurrentTheme),
                    // store DOM fragment for SmartArt re-generation
                    comphelper::makePropertyValue(u"OOXTheme"_ustr, pThemePtr->getFragment())
                };

                aThemesHashMap << aTheme;

                // put the new items
                aGrabBag.update(aThemesHashMap);

                // put it back to the document
                xDocProps->setPropertyValue(aGrabBagPropName, cpo::uno::Any(aGrabBag.getAsConstPropertyValueList()));
            }
        }
    }
    catch (const cpo::uno::Exception&)
    {
        SAL_WARN("oox", "oox::ppt::PresentationFragmentHandler::saveThemeToGrabBag, Failed to save grab bag");
    }
}

void PresentationFragmentHandler::saveColorMapToGrabBag(const oox::drawingml::ClrMapPtr& pClrMapPtr)
{
    if (!pClrMapPtr)
        return;

    try
    {
        uno::Reference<beans::XPropertySet> xDocProps(getFilter().getModel(), uno::UNO_QUERY);
        if (xDocProps.is())
        {
            uno::Reference<beans::XPropertySetInfo> xPropsInfo = xDocProps->getPropertySetInfo();

            static constexpr OUString aGrabBagPropName = u"InteropGrabBag"_ustr;
            if (xPropsInfo.is() && xPropsInfo->hasPropertyByName(aGrabBagPropName))
            {
                static constexpr auto constTokenArray = std::to_array<sal_Int32>({
                        XML_bg1,     XML_tx1,     XML_bg2,     XML_tx2,
                        XML_accent1, XML_accent2, XML_accent3, XML_accent4,
                        XML_accent5, XML_accent6, XML_hlink,   XML_folHlink
                });

                comphelper::SequenceAsHashMap aClrMapHashMap;
                comphelper::SequenceAsHashMap aGrabBag(
                    xDocProps->getPropertyValue(aGrabBagPropName));

                std::vector<beans::PropertyValue> aClrMapList;
                size_t nColorMapSize = constTokenArray.size();
                aClrMapList.reserve(nColorMapSize);
                for (size_t i = 0; i < nColorMapSize; ++i)
                {
                    sal_Int32 nToken = constTokenArray[i];
                    pClrMapPtr->getColorMap(nToken);
                    aClrMapList.push_back(
                        comphelper::makePropertyValue(OUString::number(i), nToken));
                }

                cpo::uno::Sequence<beans::PropertyValue> aClrMapPropValue{ comphelper::makePropertyValue(
                    u"OOXColorMap"_ustr,
                    cpo::uno::Any(comphelper::containerToSequence(aClrMapList))) };

                aClrMapHashMap << aClrMapPropValue;
                aGrabBag.update(aClrMapHashMap);

                xDocProps->setPropertyValue(aGrabBagPropName,
                                            cpo::uno::Any(aGrabBag.getAsConstPropertyValueList()));
            }
        }
    }
    catch (const cpo::uno::Exception&)
    {
        SAL_WARN("oox", "oox::ppt::PresentationFragmentHandler::saveColorMapToGrabBag, Failed to save grab bag");
    }
}

// The document language: PowerPoint writes it into the default text style, dc:language is the
// fallback
static void importDocumentLanguage(const XmlFilterBase& rFilter,
                                   const TextListStyle& rTextListStyle)
{
    try
    {
        const std::optional<OUString>& oLang
            = rTextListStyle.getListStyle()[0].getTextCharacterProperties().moLang;
        lang::Locale aLocale;
        if (oLang && !oLang->isEmpty())
            aLocale = LanguageTag::convertToLocale(*oLang);
        else
        {
            uno::Reference<document::XDocumentPropertiesSupplier> xSupplier(rFilter.getModel(),
                                                                            uno::UNO_QUERY_THROW);
            aLocale = xSupplier->getDocumentProperties()->getLanguage();
        }
        if (aLocale.Language.isEmpty())
            return;

        // PPTX has one language, it goes to the slot of its script, as for text runs
        OUString aProperty;
        switch (MsLangId::getScriptType(LanguageTag(aLocale).getLanguageType()))
        {
            case i18n::ScriptType::ASIAN:
                aProperty = u"CharLocaleAsian"_ustr;
                break;
            case i18n::ScriptType::COMPLEX:
                aProperty = u"CharLocaleComplex"_ustr;
                break;
            default:
                aProperty = u"CharLocale"_ustr;
                break;
        }
        uno::Reference<beans::XPropertySet> xDefaults(
            rFilter.getModelFactory()->createInstance(u"com.sun.star.drawing.Defaults"_ustr),
            uno::UNO_QUERY_THROW);
        xDefaults->setPropertyValue(aProperty, uno::Any(aLocale));

        // Export writes it back while the document still has it
        uno::Reference<beans::XPropertySet> xDocProps(rFilter.getModel(), uno::UNO_QUERY_THROW);
        comphelper::SequenceAsHashMap aGrabBag(xDocProps->getPropertyValue(u"InteropGrabBag"_ustr));
        aGrabBag[u"OOXDocumentLanguage"_ustr] <<= LanguageTag(aLocale).getBcp47MS();
        xDocProps->setPropertyValue(u"InteropGrabBag"_ustr,
                                    uno::Any(aGrabBag.getAsConstPropertyValueList()));
    }
    catch (const uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION("oox", "importDocumentLanguage");
    }
}

void PresentationFragmentHandler::saveSections()
{
    if (maSectionList.empty())
        return;

    try
    {
        uno::Reference<beans::XPropertySet> xDocProps(getFilter().getModel(), uno::UNO_QUERY);
        if (!xDocProps.is())
            return;

        // Get draw pages to resolve slide IDs to page names
        uno::Reference<drawing::XDrawPagesSupplier> xDPS(getFilter().getModel(), uno::UNO_QUERY);
        if (!xDPS.is())
            return;
        uno::Reference<drawing::XDrawPages> xDrawPages(xDPS->getDrawPages());
        if (!xDrawPages.is())
            return;

        // Build a sequence of sections, each section containing name, id, and slide names
        std::vector<beans::PropertyValue> aSectionsList;
        for (size_t i = 0; i < maSectionList.size(); ++i)
        {
            const SectionData& rSection = maSectionList[i];

            // Convert slide IDs to page names (stable across edits)
            std::vector<OUString> aSlideNames;
            for (sal_Int32 nSldId : rSection.maSldIdList)
            {
                auto it = maSlideIdToIndexMap.find(nSldId);
                if (it != maSlideIdToIndexMap.end())
                {
                    sal_Int32 nIndex = it->second;
                    if (nIndex < xDrawPages->getCount())
                    {
                        uno::Reference<drawing::XDrawPage> xPage
                            = xDrawPages->getDrawPageByIndex(nIndex);
                        uno::Reference<container::XNamed> xNamed(xPage, uno::UNO_QUERY);
                        if (xNamed.is())
                            aSlideNames.push_back(xNamed->getName());
                    }
                }
            }

            cpo::uno::Sequence<beans::PropertyValue> aSectionProps{
                comphelper::makePropertyValue(u"Name"_ustr, rSection.maName),
                comphelper::makePropertyValue(u"Id"_ustr, rSection.maId),
                comphelper::makePropertyValue(u"SlideNameList"_ustr,
                                              comphelper::containerToSequence(aSlideNames))
            };

            aSectionsList.push_back(
                comphelper::makePropertyValue(u"Section"_ustr + OUString::number(i), aSectionProps));
        }

        xDocProps->setPropertyValue(u"SlideSections"_ustr,
                                    cpo::uno::Any(comphelper::containerToSequence(aSectionsList)));
    }
    catch (const cpo::uno::Exception&)
    {
        SAL_WARN("oox", "oox::ppt::PresentationFragmentHandler::saveSections failed");
    }
}

void PresentationFragmentHandler::saveLayoutColorMapToGrabBag(
    const oox::drawingml::ClrMapPtr& pClrMapPtr,
    sal_Int32 nMasterIndex)
{
    if (!pClrMapPtr)
        return;

    try
    {
        uno::Reference<beans::XPropertySet> xDocProps(getFilter().getModel(), uno::UNO_QUERY);
        if (xDocProps.is())
        {
            uno::Reference<beans::XPropertySetInfo> xPropsInfo = xDocProps->getPropertySetInfo();

            static constexpr OUString aGrabBagPropName = u"InteropGrabBag"_ustr;
            if (xPropsInfo.is() && xPropsInfo->hasPropertyByName(aGrabBagPropName))
            {
                static constexpr auto constTokenArray = std::to_array<sal_Int32>({
                        XML_bg1,     XML_tx1,     XML_bg2,     XML_tx2,
                        XML_accent1, XML_accent2, XML_accent3, XML_accent4,
                        XML_accent5, XML_accent6, XML_hlink,   XML_folHlink
                });

                comphelper::SequenceAsHashMap aGrabBag(
                    xDocProps->getPropertyValue(aGrabBagPropName));

                std::vector<beans::PropertyValue> aClrMapList;
                size_t nColorMapSize = constTokenArray.size();
                aClrMapList.reserve(nColorMapSize);
                for (size_t i = 0; i < nColorMapSize; ++i)
                {
                    sal_Int32 nToken = constTokenArray[i];
                    pClrMapPtr->getColorMap(nToken);
                    aClrMapList.push_back(
                        comphelper::makePropertyValue(OUString::number(i), nToken));
                }

                // Build key: "OOXLayoutClrMapOvr_<masterIndex>"
                OUString sKey = "OOXLayoutClrMapOvr_" + OUString::number(nMasterIndex);

                aGrabBag[sKey] <<= comphelper::containerToSequence(aClrMapList);

                xDocProps->setPropertyValue(aGrabBagPropName,
                                            cpo::uno::Any(aGrabBag.getAsConstPropertyValueList()));
            }
        }
    }
    catch (const cpo::uno::Exception&)
    {
        SAL_WARN("oox", "oox::ppt::PresentationFragmentHandler::saveLayoutColorMapToGrabBag, Failed to save grab bag");
    }
}

void PresentationFragmentHandler::importMasterSlides()
{
    OUString aMasterFragmentPath;
    PowerPointImport& rFilter = dynamic_cast<PowerPointImport&>(getFilter());
    Reference<frame::XModel> xModel(rFilter.getModel());

    for (size_t nMaster = 0; nMaster < maSlideMasterVector.size(); ++nMaster)
    {
        aMasterFragmentPath = getFragmentPathFromRelId(maSlideMasterVector[nMaster]);
        importMasterSlide(xModel, rFilter, aMasterFragmentPath);
    }

    // The styles are shared by all the master pages, so they take the theme of the first one.
    if (rFilter.getMasterPages().empty())
        return;
    oox::drawingml::ThemePtr pTheme = rFilter.getMasterPages().front()->getTheme();
    if (!pTheme || !pTheme->getTheme() || !pTheme->getTheme()->getColorSet())
        return;
    try
    {
        lcl_applyThemeToDrawingStyles(xModel, *pTheme->getTheme()->getColorSet());
    }
    catch (const cpo::uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION("oox", "oox::ppt::PresentationFragmentHandler::importMasterSlides");
    }
}

void PresentationFragmentHandler::importSlide(sal_uInt32 nSlide, sal_Int32 nPagesImported, bool bImportNotesPage)
{
    PowerPointImport& rFilter = dynamic_cast< PowerPointImport& >( getFilter() );

    Reference< frame::XModel > xModel( rFilter.getModel() );
    Reference< drawing::XDrawPage > xSlide;

    // importing slide pages and its corresponding notes page
    Reference< drawing::XDrawPagesSupplier > xDPS( xModel, uno::UNO_QUERY_THROW );
    Reference< drawing::XDrawPages > xDrawPages( xDPS->getDrawPages(), uno::UNO_SET_THROW );

    try {

        if( !nPagesImported )
        {
            xSlide = xDrawPages->getDrawPageByIndex( 0 );
            importMasterSlides();
        }
        else
            xSlide = xDrawPages->insertNewByIndex( nPagesImported );

        OUString aSlideFragmentPath = getFragmentPathFromRelId( maSlidesVector[ nSlide ] );
        if( !aSlideFragmentPath.isEmpty() )
        {
            SlidePersistPtr pMasterPersistPtr;
            SlidePersistPtr pSlidePersistPtr = std::make_shared<SlidePersist>( rFilter, false, false, xSlide,
                                std::make_shared<PPTShape>( Slide, u"com.sun.star.drawing.GroupShape"_ustr ), mpTextListStyle );

            FragmentHandlerRef xSlideFragmentHandler( new SlideFragmentHandler( rFilter, aSlideFragmentPath, pSlidePersistPtr, Slide ) );

            // importing the corresponding masterpage/layout
            OUString aLayoutFragmentPath = xSlideFragmentHandler->getFragmentPathFromFirstTypeFromOfficeDoc( u"slideLayout" );
            OUString aCommentFragmentPath = xSlideFragmentHandler->getFragmentPathFromFirstTypeFromOfficeDoc( u"comments" );
            if ( !aLayoutFragmentPath.isEmpty() )
            {
                // importing layout
                RelationsRef xLayoutRelations = rFilter.importRelations( aLayoutFragmentPath );
                OUString aMasterFragmentPath = xLayoutRelations->getFragmentPathFromFirstTypeFromOfficeDoc( u"slideMaster" );
                if( !aMasterFragmentPath.isEmpty() )
                {
                    // check if the corresponding masterpage+layout has already been imported
                    std::vector< SlidePersistPtr >& rMasterPages( rFilter.getMasterPages() );
                    for (auto const& masterPage : rMasterPages)
                    {
                        if ( ( masterPage->getPath() == aMasterFragmentPath ) && ( masterPage->getLayoutPath() == aLayoutFragmentPath ) )
                        {
                            pMasterPersistPtr = masterPage;
                            break;
                        }
                    }
                }
            }

            // importing slide page
            if (pMasterPersistPtr) {
                pSlidePersistPtr->setMasterPersist( pMasterPersistPtr );
                pSlidePersistPtr->setTheme( pMasterPersistPtr->getTheme() );
                Reference< drawing::XMasterPageTarget > xMasterPageTarget( pSlidePersistPtr->getPage(), UNO_QUERY );
                if( xMasterPageTarget.is() )
                    xMasterPageTarget->setMasterPage( pMasterPersistPtr->getPage() );
            }
            rFilter.getDrawPages().push_back( pSlidePersistPtr );
            rFilter.setActualSlidePersist( pSlidePersistPtr );
            importSlide( xSlideFragmentHandler, pSlidePersistPtr );
            pSlidePersistPtr->createBackground( rFilter );
            pSlidePersistPtr->createXShapes( rFilter );
            pSlidePersistPtr->releaseShapes();

            if(bImportNotesPage) {

                // now importing the notes page
                OUString aNotesFragmentPath = xSlideFragmentHandler->getFragmentPathFromFirstTypeFromOfficeDoc( u"notesSlide" );
                if( !aNotesFragmentPath.isEmpty() )
                {
                    Reference< XPresentationPage > xPresentationPage( xSlide, UNO_QUERY );
                    if ( xPresentationPage.is() )
                    {
                        Reference< XDrawPage > xNotesPage( xPresentationPage->getNotesPage() );
                        if ( xNotesPage.is() )
                        {
                            SlidePersistPtr pNotesPersistPtr = std::make_shared<SlidePersist>( rFilter, false, true, xNotesPage,
                                std::make_shared<PPTShape>( Slide, u"com.sun.star.drawing.GroupShape"_ustr ), mpTextListStyle );
                            FragmentHandlerRef xNotesFragmentHandler( new SlideFragmentHandler( getFilter(), aNotesFragmentPath, pNotesPersistPtr, Slide ) );
                            rFilter.getNotesPages().push_back( pNotesPersistPtr );
                            rFilter.setActualSlidePersist( pNotesPersistPtr );
                            importSlide( xNotesFragmentHandler, pNotesPersistPtr );
                            pNotesPersistPtr->createBackground( rFilter );
                            pNotesPersistPtr->createXShapes( rFilter );
                            pNotesPersistPtr->releaseShapes();
                        }
                    }
                }
            }

            OUString aModernCommentPath = xSlideFragmentHandler->getFragmentPathFromFirstType(
                getRelationship(Relationship::MODERNCOMMENTS));
            // A file can carry both parts, so that a reader which predates the newer one still
            // finds the comments. The newer one is the fuller record, so when it yields any
            // comments it wins and the older one is left alone rather than adding every comment
            // a second time. When it yields none, the older part is the only record there is.
            if (!aModernCommentPath.isEmpty())
            {
                if (!mbModernCommentAuthorsRead)
                {
                    mbModernCommentAuthorsRead = true;
                    OUString aAuthorsPath = getFragmentPathFromFirstType(
                        getRelationship(Relationship::MODERNCOMMENTAUTHORS));
                    if (!aAuthorsPath.isEmpty())
                    {
                        getFilter().importFragment(new ModernCommentAuthorsFragmentHandler(
                            getFilter(), aAuthorsPath, maModernAuthorList));
                    }
                }

                rtl::Reference<ModernCommentsFragmentHandler> xModernCommentsHandler(
                    new ModernCommentsFragmentHandler(getFilter(), aModernCommentPath));
                if (getFilter().importFragment(xModernCommentsHandler)
                    && !xModernCommentsHandler->getComments().empty())
                {
                    lcl_insertModernComments(xModernCommentsHandler->getComments(),
                                             maModernAuthorList, xSlide);
                    aCommentFragmentPath.clear();
                    mbModernCommentsRead = true;
                }
            }

            if( !mbCommentAuthorsRead && !aCommentFragmentPath.isEmpty() )
            {
                // Comments are present and commentAuthors.xml has still not been read
                mbCommentAuthorsRead = true;
                Reference< XPresentationPage > xPresentationPage( xSlide, UNO_QUERY );
                Reference< XDrawPage > xCommentAuthorsPage( xPresentationPage->getNotesPage() );
                SlidePersistPtr pCommentAuthorsPersistPtr =
                    std::make_shared<SlidePersist>( rFilter, false, true, xCommentAuthorsPage,
                                      std::make_shared<PPTShape>(
                                              Slide, u"com.sun.star.drawing.GroupShape"_ustr ),
                                      mpTextListStyle );
                FragmentHandlerRef xCommentAuthorsFragmentHandler(
                    new SlideFragmentHandler( getFilter(),
                                              u"ppt/commentAuthors.xml"_ustr,
                                              pCommentAuthorsPersistPtr,
                                              Slide ) );

                getFilter().importFragment( xCommentAuthorsFragmentHandler );
                maAuthorList.setValues( pCommentAuthorsPersistPtr->getCommentAuthors() );
            }
            if( !aCommentFragmentPath.isEmpty() )
            {
                Reference< XPresentationPage > xPresentationPage( xSlide, UNO_QUERY );
                Reference< XDrawPage > xCommentsPage( xPresentationPage->getNotesPage() );
                SlidePersistPtr pCommentsPersistPtr =
                    std::make_shared<SlidePersist>(
                        rFilter, false, true, xCommentsPage,
                        std::make_shared<PPTShape>(
                                Slide, u"com.sun.star.drawing.GroupShape"_ustr ),
                        mpTextListStyle );

                FragmentHandlerRef xCommentsFragmentHandler(
                    new SlideFragmentHandler(
                        getFilter(),
                        aCommentFragmentPath,
                        pCommentsPersistPtr,
                        Slide ) );
                pCommentsPersistPtr->getCommentsList().cmLst.clear();
                getFilter().importFragment( xCommentsFragmentHandler );

                if (!pCommentsPersistPtr->getCommentsList().cmLst.empty())
                {
                    mbOlderCommentsRead = true;
                    //set comment chars for last comment on slide
                    SlideFragmentHandler* comment_handler =
                        dynamic_cast<SlideFragmentHandler*>(xCommentsFragmentHandler.get());
                    assert(comment_handler);
                    // some comments have no text -> set empty string as text to avoid
                    // crash (back() on empty vector is undefined) and losing other
                    // comment data that might be there (author, position, timestamp etc.)
                    pCommentsPersistPtr->getCommentsList().cmLst.back().setText(
                            comment_handler->getCharVector().empty() ? u""_ustr :
                            comment_handler->getCharVector().back() );
                }
                pCommentsPersistPtr->getCommentAuthors().setValues(maAuthorList);

                //insert all comments from commentsList
                for(int i=0; i<pCommentsPersistPtr->getCommentsList().getSize(); i++)
                {
                    try {
                        Comment aComment = pCommentsPersistPtr->getCommentsList().getCommentAtIndex(i);
                        uno::Reference< office::XAnnotationAccess > xAnnotationAccess( xSlide, UNO_QUERY_THROW );
                        uno::Reference< office::XAnnotation > xAnnotation( xAnnotationAccess->createAndInsertAnnotation() );
                        int nPosX = aComment.getIntX();
                        int nPosY = aComment.getIntY();
                        xAnnotation->setPosition(
                            geometry::RealPoint2D(
                                ::oox::drawingml::convertEmuToHmm( nPosX ) * 15.87,
                                ::oox::drawingml::convertEmuToHmm( nPosY ) * 15.87 ) );
                        xAnnotation->setAuthor( aComment.getAuthor(maAuthorList) );
                        xAnnotation->setInitials( aComment.getInitials(maAuthorList) );
                        xAnnotation->setDateTime( aComment.getDateTime() );
                        uno::Reference< text::XText > xText( xAnnotation->getTextRange() );
                        xText->setString( aComment.get_text());
                    } catch( css::lang::IllegalArgumentException& ) {}
                }
            }
        }
    }
    catch( cpo::uno::Exception& )
    {
        TOOLS_WARN_EXCEPTION( "oox", "oox::ppt::PresentationFragmentHandler::EndDocument()" );
    }
}

/** Gives every notes page of a presentation the size the presentation states for them.

    A presentation states one size for all of its notes pages. Every page has a notes page,
    while a document carries one only for the pages that have something written on them, so the
    size is given to all of them rather than to the few the document spells out. */
static void applyNotesPageSize(const Reference<frame::XModel>& xModel, const awt::Size& rSize)
{
    if (rSize.Width <= 0 || rSize.Height <= 0)
        return;

    try
    {
        Reference<XDrawPagesSupplier> xSupplier(xModel, UNO_QUERY_THROW);
        Reference<XDrawPages> xDrawPages(xSupplier->getDrawPages(), UNO_SET_THROW);
        for (sal_Int32 nPage = 0; nPage < xDrawPages->getCount(); ++nPage)
        {
            Reference<XPresentationPage> xSlide(xDrawPages->getByIndex(nPage), UNO_QUERY);
            if (!xSlide.is())
                continue;
            Reference<XPropertySet> xNotes(xSlide->getNotesPage(), UNO_QUERY);
            if (!xNotes.is())
                continue;
            xNotes->setPropertyValue(u"Width"_ustr, Any(rSize.Width));
            xNotes->setPropertyValue(u"Height"_ustr, Any(rSize.Height));
        }
    }
    catch (const Exception&)
    {
        SAL_WARN("oox.ppt", "applyNotesPageSize: failed to give the notes pages their size");
    }
}

/** Records in the document that the comments of the presentation were all in the older comment
    part. */
static void keepOlderCommentPart(const XmlFilterBase& rFilter)
{
    try
    {
        uno::Reference<beans::XPropertySet> xDocProps(rFilter.getModel(), uno::UNO_QUERY_THROW);
        comphelper::SequenceAsHashMap aGrabBag(xDocProps->getPropertyValue(u"InteropGrabBag"_ustr));
        aGrabBag[u"OOXOlderCommentPart"_ustr] <<= true;
        xDocProps->setPropertyValue(u"InteropGrabBag"_ustr,
                                    uno::Any(aGrabBag.getAsConstPropertyValueList()));
    }
    catch (const uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION("oox", "keepOlderCommentPart");
    }
}

void PresentationFragmentHandler::finalizeImport()
{
    PowerPointImport& rFilter = dynamic_cast< PowerPointImport& >( getFilter() );

    importDocumentLanguage(rFilter, *mpTextListStyle);

    sal_Int32 nPageCount = maSlidesVector.size();

    // we will take the FilterData property "PageRange" if available, otherwise full range is used
    comphelper::SequenceAsHashMap& rFilterData = rFilter.getFilterData();

    // writing back the original PageCount of this document, it can be accessed from the XModel
    // via getArgs after the import.
    rFilterData[u"OriginalPageCount"_ustr] <<= nPageCount;
    bool bImportNotesPages = rFilterData.getUnpackedValueOrDefault(u"ImportNotesPages"_ustr, true);
    OUString aPageRange = rFilterData.getUnpackedValueOrDefault(u"PageRange"_ustr, OUString());

    if( !aPageRange.getLength() )
    {
        aPageRange = "1-" + OUString::number( nPageCount );
    }

    StringRangeEnumerator aRangeEnumerator( aPageRange, 0, nPageCount - 1 );
    if (aRangeEnumerator.size())
    {
        // todo: localized progress bar text
        const Reference< task::XStatusIndicator >& rxStatusIndicator( getFilter().getStatusIndicator() );
        if ( rxStatusIndicator.is() )
            rxStatusIndicator->start( OUString(), 10000 );

        try
        {
            int nPagesImported = 0;
            for (sal_Int32 elem : aRangeEnumerator)
            {
                if ( rxStatusIndicator.is() )
                    rxStatusIndicator->setValue((nPagesImported * 10000) / aRangeEnumerator.size());

                importSlide(elem, nPagesImported, bImportNotesPages);
                nPagesImported++;
            }
            importSlideNames( rFilter, rFilter.getDrawPages());
            if (!maCustomShowList.empty())
                importCustomSlideShow(maCustomShowList);

            saveSections();
            applyNotesPageSize(rFilter.getModel(), maNotesSize);
            if (mbOlderCommentsRead && !mbModernCommentsRead)
                keepOlderCommentPart(rFilter);
        }
        catch( cpo::uno::Exception& )
        {
            TOOLS_WARN_EXCEPTION( "oox", "oox::ppt::PresentationFragmentHandler::finalizeImport()" );
        }
        // todo error handling;
        if ( rxStatusIndicator.is() )
            rxStatusIndicator->end();
    }

    // open the VBA project storage
    OUString aVbaFragmentPath = getFragmentPathFromFirstType(CREATE_MSOFFICE_RELATION_TYPE("vbaProject"));
    if (!aVbaFragmentPath.isEmpty())
    {
        uno::Reference<io::XInputStream> xInStrm = getFilter().openInputStream(aVbaFragmentPath);
        if (xInStrm.is())
        {
            StorageRef xPrjStrg = std::make_shared<oox::ole::OleStorage>(getFilter().getComponentContext(), xInStrm, false);
            getFilter().getVbaProject().importVbaProject(*xPrjStrg);
        }
    }
}

/** Keeps the attributes of the presentation element that the model has no place for. */
static void keepPresentationAttributes(const XmlFilterBase& rFilter,
                                       const AttributeList& rAttribs)
{
    const std::pair<sal_Int32, OUString> aAttributes[]
        = { { XML_showSpecialPlsOnTitleSld, u"showSpecialPlsOnTitleSld"_ustr },
            { XML_strictFirstAndLastChars, u"strictFirstAndLastChars"_ustr },
            { XML_saveSubsetFonts, u"saveSubsetFonts"_ustr },
            { XML_autoCompressPictures, u"autoCompressPictures"_ustr } };

    comphelper::SequenceAsHashMap aStated;
    for (const auto& [nToken, rName] : aAttributes)
    {
        if (const std::optional<bool> oValue = rAttribs.getBool(nToken))
            aStated[rName] <<= *oValue;
    }
    if (aStated.empty())
        return;

    try
    {
        uno::Reference<beans::XPropertySet> xDocProps(rFilter.getModel(), uno::UNO_QUERY_THROW);
        comphelper::SequenceAsHashMap aGrabBag(xDocProps->getPropertyValue(u"InteropGrabBag"_ustr));
        aGrabBag[u"OOXPresentationAttributes"_ustr] <<= aStated.getAsConstPropertyValueList();
        xDocProps->setPropertyValue(u"InteropGrabBag"_ustr,
                                    uno::Any(aGrabBag.getAsConstPropertyValueList()));
    }
    catch (const uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION("oox", "keepPresentationAttributes");
    }
}

// CT_Presentation
::oox::core::ContextHandlerRef PresentationFragmentHandler::onCreateContext( sal_Int32 aElementToken, const AttributeList& rAttribs )
{
    switch( aElementToken )
    {
    case PPT_TOKEN( presentation ):
        mbEmbedTrueTypeFonts = rAttribs.getBool(XML_embedTrueTypeFonts, false);
        keepPresentationAttributes(getFilter(), rAttribs);
        return this;
    case PPT_TOKEN( sldMasterIdLst ):
    case PPT_TOKEN( notesMasterIdLst ):
    case PPT_TOKEN( sldIdLst ):
        return this;
    case PPT_TOKEN( sldMasterId ):
        maSlideMasterVector.push_back( rAttribs.getStringDefaulted( R_TOKEN( id )) );
        return this;
    case PPT_TOKEN( sldId ):
    {
        maSlidesVector.push_back( rAttribs.getStringDefaulted( R_TOKEN( id )) );
        sal_Int32 nSldId = rAttribs.getInteger( XML_id, 0 );
        if ( nSldId )
            maSlideIdToIndexMap[ nSldId ] = maSlidesVector.size() - 1;
        return this;
    }
    case PPT_TOKEN( notesMasterId ):
        maNotesMasterVector.push_back( rAttribs.getStringDefaulted( R_TOKEN( id )) );
        return this;
    case PPT_TOKEN( sldSz ):
        maSlideSize = GetSize2D( rAttribs.getFastAttributeList() );
        return this;
    case PPT_TOKEN( notesSz ):
        maNotesSize = GetSize2D( rAttribs.getFastAttributeList() );
        return this;
    case PPT_TOKEN( custShowLst ):
        return new CustomShowListContext( *this, maCustomShowList );
    case PPT_TOKEN( defaultTextStyle ):
        return new TextListStyleContext( *this, *mpTextListStyle );
    case PPT_TOKEN(embeddedFontLst):
    {
        uno::Reference<beans::XPropertySet> xDocSettings(getFilter().getModelFactory()->createInstance(u"com.sun.star.document.Settings"_ustr), uno::UNO_QUERY);
        return new EmbeddedFontListContext(*this, mbEmbedTrueTypeFonts, xDocSettings);
    }
    case PPT_TOKEN( extLst ):
        return this;
    case PPT_TOKEN( ext ):
    {
        mbInSectionExtension = false;
        // https://learn.microsoft.com/en-us/openspecs/office_standards/ms-pptx/1f21a089-944d-410b-bd47-4f5e692c2532
        static constexpr OUString aSectionExtUri
            = u"{521415D9-36F7-43E2-AB2F-B90AF26B5E84}"_ustr;
        OUString sUri = rAttribs.getStringDefaulted( XML_uri );
        if ( sUri == aSectionExtUri )
        {
            mbInSectionExtension = true;
            return this;
        }
        return nullptr;
    }
    case P14_TOKEN( sectionLst ):
        if ( !mbInSectionExtension )
            return nullptr;
        return this;
    case P14_TOKEN( section ):
    {
        if ( !mbInSectionExtension )
            return nullptr;
        SectionData aSection;
        aSection.maName = rAttribs.getStringDefaulted( XML_name );
        aSection.maId = rAttribs.getStringDefaulted( XML_id );
        maSectionList.push_back( aSection );
        return this;
    }
    case P14_TOKEN( sldIdLst ):
        if ( !mbInSectionExtension )
            return nullptr;
        return this;
    case P14_TOKEN( sldId ):
    {
        if ( !mbInSectionExtension || maSectionList.empty() )
            return nullptr;
        sal_Int32 nSldId = rAttribs.getInteger( XML_id, 0 );
        if ( nSldId )
            maSectionList.back().maSldIdList.push_back( nSldId );
        return this;
    }
    case PPT_TOKEN( modifyVerifier ):
        OUString sAlgorithmClass = rAttribs.getStringDefaulted(XML_cryptAlgorithmClass);
        OUString sAlgorithmType = rAttribs.getStringDefaulted(XML_cryptAlgorithmType);
        sal_Int32 nAlgorithmSid = rAttribs.getInteger(XML_cryptAlgorithmSid, 0);
        sal_Int32 nSpinCount = rAttribs.getInteger(XML_spinCount, 0);
        OUString sSalt = rAttribs.getStringDefaulted(XML_saltData);
        OUString sHash = rAttribs.getStringDefaulted(XML_hashData);
        if (sAlgorithmClass == "hash" && sAlgorithmType == "typeAny" && nAlgorithmSid != 0
            && !sSalt.isEmpty() && !sHash.isEmpty())
        {
            OUString sAlgorithmName;
            switch (nAlgorithmSid)
            {
                case 1:
                    sAlgorithmName = u"MD2"_ustr;
                    break;
                case 2:
                    sAlgorithmName = u"MD4"_ustr;
                    break;
                case 3:
                    sAlgorithmName = u"MD5"_ustr;
                    break;
                case 4:
                    sAlgorithmName = u"SHA-1"_ustr;
                    break;
                case 5:
                    sAlgorithmName = u"MAC"_ustr;
                    break;
                case 6:
                    sAlgorithmName = u"RIPEMD"_ustr;
                    break;
                case 7:
                    sAlgorithmName = u"RIPEMD-160"_ustr;
                    break;
                case 9:
                    sAlgorithmName = u"HMAC"_ustr;
                    break;
                case 12:
                    sAlgorithmName = u"SHA-256"_ustr;
                    break;
                case 13:
                    sAlgorithmName = u"SHA-384"_ustr;
                    break;
                case 14:
                    sAlgorithmName = u"SHA-512"_ustr;
                    break;
                default:; // 8, 10, 11, any other value: Undefined.
            }

            if (!sAlgorithmName.isEmpty())
            {
                cpo::uno::Sequence<beans::PropertyValue> aResult{
                    comphelper::makePropertyValue(u"algorithm-name"_ustr, sAlgorithmName),
                    comphelper::makePropertyValue(u"salt"_ustr, sSalt),
                    comphelper::makePropertyValue(u"iteration-count"_ustr, nSpinCount),
                    comphelper::makePropertyValue(u"hash"_ustr, sHash)
                };
                try
                {
                    uno::Reference<beans::XPropertySet> xDocSettings(
                        getFilter().getModelFactory()->createInstance(
                            u"com.sun.star.document.Settings"_ustr),
                        uno::UNO_QUERY);
                    xDocSettings->setPropertyValue(u"ModifyPasswordInfo"_ustr, cpo::uno::Any(aResult));
                }
                catch (const cpo::uno::Exception&)
                {
                }
            }
        }
        return this;
    }
    return this;
}

void PresentationFragmentHandler::importSlide( const FragmentHandlerRef& rxSlideFragmentHandler,
        const SlidePersistPtr& rSlidePersistPtr )
{
    Reference< drawing::XDrawPage > xSlide( rSlidePersistPtr->getPage() );
    SlidePersistPtr pMasterPersistPtr( rSlidePersistPtr->getMasterPersist() );
    if ( pMasterPersistPtr )
    {
        // Setting "Layout" property adds extra title and outliner preset shapes to the master slide
        Reference< drawing::XDrawPage > xMasterSlide(pMasterPersistPtr->getPage());
        const int nCount = xMasterSlide->getCount();

        uno::Reference< beans::XPropertySet > xSet( xSlide, uno::UNO_QUERY_THROW );
        xSet->setPropertyValue( u"Layout"_ustr, Any( pMasterPersistPtr->getLayoutFromValueToken() ) );

        while( nCount < xMasterSlide->getCount())
        {
            Reference< drawing::XShape > xShape = xMasterSlide->getShapeByIndex(xMasterSlide->getCount()-1);
            xMasterSlide->remove(xShape);
        }
    }
    while( xSlide->getCount() )
    {
        Reference< drawing::XShape > xShape = xSlide->getShapeByIndex(0);
        xSlide->remove( xShape );
    }

    Reference< XPropertySet > xPropertySet( xSlide, UNO_QUERY );
    if ( xPropertySet.is() )
    {
        awt::Size& rPageSize( rSlidePersistPtr->isNotesPage() ? maNotesSize : maSlideSize );
        xPropertySet->setPropertyValue( u"Width"_ustr, Any( rPageSize.Width ) );
        xPropertySet->setPropertyValue( u"Height"_ustr, Any( rPageSize.Height ) );

        oox::ppt::HeaderFooter aHeaderFooter( rSlidePersistPtr->getHeaderFooter() );
        if ( !rSlidePersistPtr->isMasterPage() )
            aHeaderFooter.mbSlideNumber = aHeaderFooter.mbHeader = aHeaderFooter.mbFooter = aHeaderFooter.mbDateTime = false;
        try
        {
            if ( rSlidePersistPtr->isNotesPage() )
                xPropertySet->setPropertyValue( u"IsHeaderVisible"_ustr, Any( aHeaderFooter.mbHeader ) );
            xPropertySet->setPropertyValue( u"IsFooterVisible"_ustr, Any( aHeaderFooter.mbFooter ) );
            xPropertySet->setPropertyValue( u"IsDateTimeVisible"_ustr, Any( aHeaderFooter.mbDateTime ) );
            xPropertySet->setPropertyValue( u"IsPageNumberVisible"_ustr, Any( aHeaderFooter.mbSlideNumber ) );
        }
        catch( cpo::uno::Exception& )
        {
        }
    }
    rSlidePersistPtr->setPath( rxSlideFragmentHandler->getFragmentPath() );
    getFilter().importFragment( rxSlideFragmentHandler );
}

}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
