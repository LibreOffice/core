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

#include "ximpbody.hxx"
#include <xmloff/xmlnamespace.hxx>
#include <xmloff/xmltoken.hxx>
#include "ximpnote.hxx"
#include <com/sun/star/drawing/XDrawPage.hpp>
#include <com/sun/star/drawing/XDrawPages.hpp>
#include <com/sun/star/container/XNamed.hpp>
#include <com/sun/star/presentation/XPresentationPage.hpp>
#include "ximpstyl.hxx"
#include <com/sun/star/drawing/XMasterPageTarget.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/beans/XPropertySetInfo.hpp>
#include <com/sun/star/animations/XAnimationNodeSupplier.hpp>
#include <com/sun/star/frame/XModel.hpp>

#include <comphelper/propertyvalue.hxx>
#include <comphelper/sequence.hxx>
#include <xmloff/unointerfacetouniqueidentifiermapper.hxx>
#include <xmloff/families.hxx>
#include "ximpshow.hxx"
#include "layerimp.hxx"
#include <animationimport.hxx>
#include <sal/log.hxx>
#include <comphelper/diagnose_ex.hxx>
#include <optional>

using namespace ::com::sun::star;
using namespace ::cpo;
using namespace ::xmloff::token;

SdXMLDrawPageContext::SdXMLDrawPageContext( SdXMLImport& rImport,
    const cpo::uno::Reference< css::xml::sax::XFastAttributeList>& xAttrList,
    uno::Reference< drawing::XShapes > const & rShapes)
:   SdXMLGenericPageContext( rImport, xAttrList, rShapes )
,   mbHadSMILNodes( false )
{
    bool bHaveXmlId( false );
    OUString sXmlId, sStyleName, sContextName, sMasterPageName, sHREF;

    for (auto &aIter : sax_fastparser::castToFastAttributeList( xAttrList ))
    {
        OUString sValue = aIter.toString();
        switch(aIter.getToken())
        {
            case XML_ELEMENT(DRAW, XML_NAME):
            {
                sContextName = sValue;
                break;
            }
            case XML_ELEMENT(DRAW, XML_STYLE_NAME):
            {
                sStyleName = sValue;
                break;
            }
            case XML_ELEMENT(DRAW, XML_MASTER_PAGE_NAME):
            {
                sMasterPageName = sValue;
                break;
            }
            case XML_ELEMENT(PRESENTATION, XML_PRESENTATION_PAGE_LAYOUT_NAME):
            case XML_ELEMENT(PRESENTATION_SO52, XML_PRESENTATION_PAGE_LAYOUT_NAME):
            case XML_ELEMENT(PRESENTATION_OOO, XML_PRESENTATION_PAGE_LAYOUT_NAME):
            {
                maPageLayoutName =  sValue;
                break;
            }
            case XML_ELEMENT(PRESENTATION, XML_USE_HEADER_NAME):
            case XML_ELEMENT(PRESENTATION_SO52, XML_USE_HEADER_NAME):
            case XML_ELEMENT(PRESENTATION_OOO, XML_USE_HEADER_NAME):
            {
                maUseHeaderDeclName =  sValue;
                break;
            }
            case XML_ELEMENT(PRESENTATION, XML_USE_FOOTER_NAME):
            case XML_ELEMENT(PRESENTATION_SO52, XML_USE_FOOTER_NAME):
            case XML_ELEMENT(PRESENTATION_OOO, XML_USE_FOOTER_NAME):
            {
                maUseFooterDeclName =  sValue;
                break;
            }
            case XML_ELEMENT(PRESENTATION, XML_USE_DATE_TIME_NAME):
            case XML_ELEMENT(PRESENTATION_SO52, XML_USE_DATE_TIME_NAME):
            case XML_ELEMENT(PRESENTATION_OOO, XML_USE_DATE_TIME_NAME):
            {
                maUseDateTimeDeclName =  sValue;
                break;
            }
            case XML_ELEMENT(DRAW, XML_ID):
            {
                if (!bHaveXmlId) { sXmlId = sValue; }
            }
            break;
            case XML_ELEMENT(XML, XML_ID):
            {
                sXmlId = sValue;
                bHaveXmlId = true;
            }
            break;
            case XML_ELEMENT(XLINK, XML_HREF):
            {
                sHREF = sValue;
                break;
            }
        }
    }

    if (!sXmlId.isEmpty())
    {
        uno::Reference< cpo::uno::XInterface > const xRef( rShapes );
        GetImport().getInterfaceToIdentifierMapper().registerReference(
            sXmlId, xRef );
    }
    GetImport().GetShapeImport()->startPage( rShapes );

    uno::Reference< drawing::XDrawPage > xShapeDrawPage(rShapes, uno::UNO_QUERY);

    // set PageName?
    if(!sContextName.isEmpty())
    {
        if(xShapeDrawPage.is())
        {
            uno::Reference < container::XNamed > xNamed(xShapeDrawPage, uno::UNO_QUERY);
            if(xNamed.is())
                xNamed->setName(sContextName);
        }
    }

    // set MasterPage?
    if(!sMasterPageName.isEmpty())
    {
        // #85906# Code for setting masterpage needs complete rework
        // since GetSdImport().GetMasterStylesContext() gives always ZERO
        // because of content/style file split. Now the mechanism is to
        // compare the wanted masterpage-name with the existing masterpages
        // which were loaded and created in the styles section loading.
        uno::Reference< drawing::XDrawPages2 > xMasterPages(GetSdImport().GetLocalMasterPages());
        uno::Reference < drawing::XMasterPageTarget > xDrawPage(rShapes, uno::UNO_QUERY);
        uno::Reference< drawing::XDrawPage > xMasterPage;

        if(xDrawPage.is() && xMasterPages.is())
        {
            bool bDone(false);
            OUString sDisplayName( rImport.GetStyleDisplayName(
                            XmlStyleFamily::MASTER_PAGE, sMasterPageName ) );

            for(sal_Int32 a = 0; !bDone && a < xMasterPages->getCount(); a++)
            {
                xMasterPage = xMasterPages->getDrawPageByIndex(a);

                if(xMasterPage.is())
                {
                    uno::Reference < container::XNamed > xMasterNamed(xMasterPage, uno::UNO_QUERY);
                    if(xMasterNamed.is())
                    {
                        OUString sLoopMasterPageName = xMasterNamed->getName();

                        if(!sLoopMasterPageName.isEmpty() && sLoopMasterPageName == sDisplayName)
                        {
                            xDrawPage->setMasterPage(xMasterPage);
                            bDone = true;
                        }
                    }
                }
            }

            // The layout of the page tells which layout the master it uses stands for. The masters
            // the page does not use are none of its business, and a master each page in turn names
            // the layout of would end up with the layout of the page that came last.
            if (bDone)
            {
                uno::Reference< beans::XPropertySet > xPropSet(xMasterPage, uno::UNO_QUERY);
                uno::Reference< beans::XPropertySetInfo > xInfo(
                    xPropSet.is() ? xPropSet->getPropertySetInfo()
                                  : uno::Reference< beans::XPropertySetInfo >());
                OUString aPropName(u"SlideLayout"_ustr);
                if (xInfo.is() && xInfo->hasPropertyByName(aPropName))
                {
                    sal_Int32 nType = -1;
                    uno::Reference< container::XNameAccess > xPageLayouts(GetSdImport().getPageLayouts());
                    if (xPageLayouts.is() && xPageLayouts->hasByName(maPageLayoutName))
                        xPageLayouts->getByName(maPageLayoutName) >>= nType;
                    if (-1 != nType)
                        xPropSet->setPropertyValue(aPropName, cpo::uno::Any(static_cast<sal_Int16>(nType)));
                }
            }

            SAL_WARN_IF( !bDone, "xmloff", "xmloff::SdXMLDrawPageContext::SdXMLDrawPageContext(), could not find a master slide!" );
        }
    }

    SetStyle( sStyleName );

    if( !sHREF.isEmpty() )
    {
        uno::Reference< beans::XPropertySet > xProps( xShapeDrawPage, uno::UNO_QUERY );
        if( xProps.is() )
        {
            sal_Int32 nIndex = sHREF.lastIndexOf( '#' );
            if( nIndex != -1 )
            {
                OUString aFileName( sHREF.copy( 0, nIndex ) );
                std::u16string_view aBookmarkName( sHREF.subView( nIndex+1 ) );

                sHREF = GetImport().GetAbsoluteReference( aFileName ) + "#"
                    + aBookmarkName;
            }

            xProps->setPropertyValue(u"BookmarkURL"_ustr, cpo::uno::Any( sHREF ) );
        }
    }

    SetLayout();

    DeleteAllShapes();
}

SdXMLDrawPageContext::~SdXMLDrawPageContext()
{
}

cpo::uno::Reference< css::xml::sax::XFastContextHandler >  SdXMLDrawPageContext::createFastChildContext(sal_Int32 nElement,
        const cpo::uno::Reference<css::xml::sax::XFastAttributeList>& xAttrList)
{
    // some special objects inside draw:page context
    switch(nElement)
    {
        case XML_ELEMENT(PRESENTATION, XML_NOTES):
        case XML_ELEMENT(PRESENTATION_SO52, XML_NOTES):
        case XML_ELEMENT(PRESENTATION_OOO, XML_NOTES):
        {
            if( GetSdImport().IsImpress() )
            {
                // get notes page
                uno::Reference< presentation::XPresentationPage > xPresPage(GetLocalShapesContext(), uno::UNO_QUERY);
                if(xPresPage.is())
                {
                    uno::Reference< drawing::XDrawPage > xNotesDrawPage = xPresPage->getNotesPage();
                    if(xNotesDrawPage.is())
                    {
                        // presentation:notes inside draw:page context. Inside notes, thumbnails
                        // are fixed to this page, and actual page number attribute must be ignored
                        return new SdXMLNotesContext(GetSdImport(), xAttrList, xNotesDrawPage, true);
                    }
                }
            }
            break;
        }
        case XML_ELEMENT(ANIMATION, XML_PAR):
        case XML_ELEMENT(ANIMATION_OOO, XML_PAR):
        case XML_ELEMENT(ANIMATION, XML_SEQ):
        case XML_ELEMENT(ANIMATION_OOO, XML_SEQ):
        {
            if( GetSdImport().IsImpress() )
            {
                uno::Reference< animations::XAnimationNodeSupplier > xNodeSupplier(GetLocalShapesContext(), uno::UNO_QUERY);
                if(xNodeSupplier.is())
                {
                    mbHadSMILNodes = true;
                    return new xmloff::AnimationNodeContext( xNodeSupplier->getAnimationNode(), GetSdImport(), nElement, xAttrList );
                }
            }
            break;
        }
        case XML_ELEMENT(DRAW, XML_LAYER_SET):
        {
            return new SdXMLLayerSetContext( GetSdImport() );
        }
    }

    // call parent when no own context was created
    return SdXMLGenericPageContext::createFastChildContext(nElement, xAttrList);
}

void SdXMLDrawPageContext::endFastElement(sal_Int32 nElement)
{
    SdXMLGenericPageContext::endFastElement(nElement);
    GetImport().GetShapeImport()->endPage(GetLocalShapesContext());

    if( mbHadSMILNodes )
    {
        uno::Reference< animations::XAnimationNodeSupplier > xNodeSupplier(GetLocalShapesContext(), uno::UNO_QUERY);
        uno::Reference< beans::XPropertySet > xPageProps( GetLocalShapesContext(), uno::UNO_QUERY );
        if(xNodeSupplier.is())
            xmloff::AnimationNodeContext::postProcessRootNode( xNodeSupplier->getAnimationNode(), xPageProps );
    }
}

namespace {

/// Handles <loext:section> inside <loext:section-list>
class SdXMLSectionContext : public SvXMLImportContext
{
    OUString maSectionName;
    OUString maSectionId;
    std::vector<OUString> maSlideNames;

public:
    SdXMLSectionContext(SvXMLImport& rImport,
                        const cpo::uno::Reference<css::xml::sax::XFastAttributeList>& xAttrList)
        : SvXMLImportContext(rImport)
    {
        for (auto& aIter : sax_fastparser::castToFastAttributeList(xAttrList))
        {
            switch (aIter.getToken())
            {
                case XML_ELEMENT(LO_EXT, XML_NAME):
                    maSectionName = aIter.toString();
                    break;
                case XML_ELEMENT(LO_EXT, XML_IDENTIFIER):
                    maSectionId = aIter.toString();
                    break;
            }
        }
    }

    cpo::uno::Reference<css::xml::sax::XFastContextHandler> createFastChildContext(
        sal_Int32 nElement,
        const cpo::uno::Reference<css::xml::sax::XFastAttributeList>& xAttrList) override
    {
        if (nElement == XML_ELEMENT(LO_EXT, XML_SECTION_SLIDE))
        {
            for (auto& aIter : sax_fastparser::castToFastAttributeList(xAttrList))
            {
                if (aIter.getToken() == XML_ELEMENT(LO_EXT, XML_NAME))
                    maSlideNames.push_back(aIter.toString());
            }
        }
        return nullptr;
    }

    const OUString& getSectionName() const { return maSectionName; }
    const OUString& getSectionId() const { return maSectionId; }
    const std::vector<OUString>& getSlideNames() const { return maSlideNames; }
};

/// Handles <loext:section-list> inside <office:presentation>
class SdXMLSectionListContext : public SvXMLImportContext
{
    std::vector<rtl::Reference<SdXMLSectionContext>> maSections;

public:
    SdXMLSectionListContext(SvXMLImport& rImport)
        : SvXMLImportContext(rImport)
    {
    }

    cpo::uno::Reference<css::xml::sax::XFastContextHandler> createFastChildContext(
        sal_Int32 nElement,
        const cpo::uno::Reference<css::xml::sax::XFastAttributeList>& xAttrList) override
    {
        if (nElement == XML_ELEMENT(LO_EXT, XML_SECTION))
        {
            rtl::Reference<SdXMLSectionContext> pSection(new SdXMLSectionContext(GetImport(), xAttrList));
            maSections.push_back(pSection);
            return pSection;
        }
        return nullptr;
    }

    void endFastElement(sal_Int32) override
    {
        if (maSections.empty())
            return;

        try
        {
            uno::Reference<beans::XPropertySet> xDocProps(GetImport().GetModel(), uno::UNO_QUERY);
            if (!xDocProps.is())
                return;

            // Build section property values and set via "SlideSections" property
            std::vector<beans::PropertyValue> aSectionsList;
            for (size_t i = 0; i < maSections.size(); ++i)
            {
                const auto& pSection = maSections[i];

                std::vector<beans::PropertyValue> aProps;
                aProps.push_back(comphelper::makePropertyValue(u"Name"_ustr, pSection->getSectionName()));
                if (!pSection->getSectionId().isEmpty())
                    aProps.push_back(
                        comphelper::makePropertyValue(u"Id"_ustr, pSection->getSectionId()));
                aProps.push_back(comphelper::makePropertyValue(
                    u"SlideNameList"_ustr,
                    comphelper::containerToSequence(pSection->getSlideNames())));

                aSectionsList.push_back(
                    comphelper::makePropertyValue(u"Section"_ustr + OUString::number(i),
                                                  comphelper::containerToSequence(aProps)));
            }

            xDocProps->setPropertyValue(u"SlideSections"_ustr,
                                        cpo::uno::Any(comphelper::containerToSequence(aSectionsList)));
        }
        catch (const cpo::uno::Exception&)
        {
            SAL_WARN("xmloff.draw", "Failed to import sections");
        }
    }
};

/// Handles <coext:slide-link> inside <coext:slide-link-list>
class SdXMLSlideLinkContext : public SvXMLImportContext
{
    OUString maUnit;
    OUString maId;
    OUString maSource;
    OUString maSourceId;
    OUString maName;
    OUString maLastModifiedTime;
    OUString maSourceHash;
    bool mbEdited = false;
    std::vector<OUString> maSlides;

public:
    SdXMLSlideLinkContext(SvXMLImport& rImport,
                          const cpo::uno::Reference<css::xml::sax::XFastAttributeList>& xAttrList)
        : SvXMLImportContext(rImport)
    {
        for (auto& aIter : sax_fastparser::castToFastAttributeList(xAttrList))
        {
            switch (aIter.getToken())
            {
                case XML_ELEMENT(CO_EXT, XML_UNIT):
                    maUnit = aIter.toString();
                    break;
                case XML_ELEMENT(CO_EXT, XML_IDENTIFIER):
                    maId = aIter.toString();
                    break;
                case XML_ELEMENT(CO_EXT, XML_SOURCE_DOCUMENT):
                    maSource = aIter.toString();
                    break;
                case XML_ELEMENT(CO_EXT, XML_SOURCE_IDENTIFIER):
                    maSourceId = aIter.toString();
                    break;
                case XML_ELEMENT(CO_EXT, XML_SOURCE_NAME):
                    maName = aIter.toString();
                    break;
                case XML_ELEMENT(CO_EXT, XML_SOURCE_MODIFIED_TIME):
                    maLastModifiedTime = aIter.toString();
                    break;
                case XML_ELEMENT(CO_EXT, XML_SOURCE_CONTENT_HASH):
                    maSourceHash = aIter.toString();
                    break;
                case XML_ELEMENT(CO_EXT, XML_EDITED):
                    mbEdited = IsXMLToken(aIter, XML_TRUE);
                    break;
            }
        }
    }

    cpo::uno::Reference<css::xml::sax::XFastContextHandler> createFastChildContext(
        sal_Int32 nElement,
        const cpo::uno::Reference<css::xml::sax::XFastAttributeList>& xAttrList) override
    {
        if (nElement == XML_ELEMENT(CO_EXT, XML_SLIDE))
        {
            for (auto& aIter : sax_fastparser::castToFastAttributeList(xAttrList))
            {
                if (aIter.getToken() == XML_ELEMENT(CO_EXT, XML_GUID))
                    maSlides.push_back(aIter.toString());
            }
        }
        return nullptr;
    }

    /// The link as one entry of the SlideLinks property.
    cpo::uno::Sequence<beans::PropertyValue> getLinkProperties() const
    {
        return { comphelper::makePropertyValue(u"Unit"_ustr, maUnit),
                 comphelper::makePropertyValue(u"Id"_ustr, maId),
                 comphelper::makePropertyValue(u"Source"_ustr, maSource),
                 comphelper::makePropertyValue(u"SourceId"_ustr, maSourceId),
                 comphelper::makePropertyValue(u"Name"_ustr, maName),
                 comphelper::makePropertyValue(u"LastModifiedTime"_ustr, maLastModifiedTime),
                 comphelper::makePropertyValue(u"SourceHash"_ustr, maSourceHash),
                 comphelper::makePropertyValue(u"Slides"_ustr,
                                               comphelper::containerToSequence(maSlides)),
                 comphelper::makePropertyValue(u"Edited"_ustr, mbEdited) };
    }
};

/// Handles <coext:slide-link-list> inside <office:presentation>
class SdXMLSlideLinkListContext : public SvXMLImportContext
{
    std::vector<rtl::Reference<SdXMLSlideLinkContext>> maLinks;

public:
    SdXMLSlideLinkListContext(SvXMLImport& rImport)
        : SvXMLImportContext(rImport)
    {
    }

    cpo::uno::Reference<css::xml::sax::XFastContextHandler> createFastChildContext(
        sal_Int32 nElement,
        const cpo::uno::Reference<css::xml::sax::XFastAttributeList>& xAttrList) override
    {
        if (nElement == XML_ELEMENT(CO_EXT, XML_SLIDE_LINK))
        {
            rtl::Reference<SdXMLSlideLinkContext> pLink(
                new SdXMLSlideLinkContext(GetImport(), xAttrList));
            maLinks.push_back(pLink);
            return pLink;
        }
        return nullptr;
    }

    void endFastElement(sal_Int32) override
    {
        if (maLinks.empty())
            return;

        try
        {
            uno::Reference<beans::XPropertySet> xDocumentProperties(GetImport().GetModel(),
                                                                    uno::UNO_QUERY);
            if (!xDocumentProperties.is())
                return;

            std::vector<beans::PropertyValue> aLinkList;
            for (size_t i = 0; i < maLinks.size(); ++i)
            {
                aLinkList.push_back(comphelper::makePropertyValue(
                    u"Link"_ustr + OUString::number(i), maLinks[i]->getLinkProperties()));
            }

            xDocumentProperties->setPropertyValue(
                u"SlideLinks"_ustr, cpo::uno::Any(comphelper::containerToSequence(aLinkList)));
        }
        catch (const cpo::uno::Exception&)
        {
            SAL_WARN("xmloff.draw", "Failed to import slide links");
        }
    }
};

} // anonymous namespace

SdXMLBodyContext::SdXMLBodyContext( SdXMLImport& rImport )
:   SvXMLImportContext( rImport )
{
}

SdXMLBodyContext::~SdXMLBodyContext()
{
}

cpo::uno::Reference< css::xml::sax::XFastContextHandler > SdXMLBodyContext::createFastChildContext(
     sal_Int32 nElement,
     const cpo::uno::Reference< css::xml::sax::XFastAttributeList >& xAttrList )
{
    switch (nElement)
    {
        case XML_ELEMENT(PRESENTATION, XML_SETTINGS):
        case XML_ELEMENT(PRESENTATION_SO52, XML_SETTINGS):
        case XML_ELEMENT(PRESENTATION_OOO, XML_SETTINGS):
        {
            return new SdXMLShowsContext( GetSdImport(), xAttrList );
        }
        case XML_ELEMENT(DRAW, XML_PAGE):
        {
            // only read the first page in preview mode
            if( (GetSdImport().GetNewPageCount() == 0) || !GetSdImport().IsPreview() )
            {
                // import this page
                uno::Reference< drawing::XDrawPage > xNewDrawPage;
                uno::Reference< drawing::XDrawPages > xDrawPages(GetSdImport().GetLocalDrawPages());

                if( !xDrawPages.is() )
                    break;

                if(GetSdImport().GetNewPageCount() + 1 > xDrawPages->getCount())
                {
                    // new page, create and insert
                    xNewDrawPage = xDrawPages->insertNewByIndex(xDrawPages->getCount());
                }
                else
                {
                    // existing page, use it
                    xNewDrawPage = xDrawPages->getDrawPageByIndex(GetSdImport().GetNewPageCount());
                }

                // increment global import page counter
                GetSdImport().IncrementNewPageCount();

                if(xNewDrawPage.is())
                {
                    // draw:page inside office:body context
                    return new SdXMLDrawPageContext(GetSdImport(), xAttrList, xNewDrawPage);
                }
            }
            break;
        }
        case XML_ELEMENT(PRESENTATION, XML_HEADER_DECL):
        case XML_ELEMENT(PRESENTATION, XML_FOOTER_DECL):
        case XML_ELEMENT(PRESENTATION, XML_DATE_TIME_DECL):
        {
            return new SdXMLHeaderFooterDeclContext( GetImport(), xAttrList );
        }
        case XML_ELEMENT(LO_EXT, XML_SECTION_LIST):
        {
            return new SdXMLSectionListContext( GetImport() );
        }
        case XML_ELEMENT(CO_EXT, XML_SLIDE_LINK_LIST):
        {
            return new SdXMLSlideLinkListContext( GetImport() );
        }
        default:
            XMLOFF_WARN_UNKNOWN_ELEMENT("xmloff", nElement);
    }
    return nullptr;
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
