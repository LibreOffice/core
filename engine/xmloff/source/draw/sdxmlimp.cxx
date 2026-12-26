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

#include <osl/thread.h>
#include <sal/log.hxx>
#include <comphelper/sequence.hxx>

#include <xmloff/xmlscripti.hxx>
#include "sdxmlimp_impl.hxx"
#include "ximpbody.hxx"

#include <xmloff/xmlmetai.hxx>
#include "ximpstyl.hxx"
#include <xmloff/xmlnamespace.hxx>
#include <xmloff/xmltoken.hxx>
#include <xmloff/DocumentSettingsContext.hxx>
#include <com/sun/star/awt/Rectangle.hpp>
#include <com/sun/star/form/XFormsSupplier.hpp>
#include <com/sun/star/frame/XModel.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/style/XStyleFamiliesSupplier.hpp>
#include <com/sun/star/drawing/XMasterPagesSupplier.hpp>
#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <xmloff/settingsstore.hxx>
#include <xmloff/ProgressBarHelper.hxx>

#include <xmloff/XMLFontStylesContext.hxx>

#include <com/sun/star/document/XDocumentProperties.hpp>
#include <com/sun/star/document/XDocumentPropertiesSupplier.hpp>
#include <com/sun/star/beans/XPropertyState.hpp>
#include <com/sun/star/drawing/XMasterPageTarget.hpp>
#include <com/sun/star/drawing/XShapes.hpp>
#include <com/sun/star/util/XComplexColor.hpp>
#include <docmodel/theme/ColorSet.hxx>
#include <docmodel/theme/Theme.hxx>
#include <docmodel/uno/UnoComplexColor.hxx>
#include <xmloff/autolayout.hxx>

#include <algorithm>
#include <cstdlib>

using namespace ::com::sun::star;
using namespace ::cpo;
using namespace ::xmloff::token;

namespace {

class SdXMLBodyContext_Impl : public SvXMLImportContext
{
    SdXMLImport& GetSdImport() { return static_cast<SdXMLImport&>(GetImport()); }

public:

    SdXMLBodyContext_Impl( SdXMLImport& rImport );

    virtual cpo::uno::Reference< css::xml::sax::XFastContextHandler > createFastChildContext(
                sal_Int32 nElement, const cpo::uno::Reference< css::xml::sax::XFastAttributeList >& AttrList ) override;
};

}

SdXMLBodyContext_Impl::SdXMLBodyContext_Impl( SdXMLImport& rImport ) :
    SvXMLImportContext( rImport )
{
}

cpo::uno::Reference< css::xml::sax::XFastContextHandler > SdXMLBodyContext_Impl::createFastChildContext(
        sal_Int32 /*nElement*/,
        const uno::Reference< css::xml::sax::XFastAttributeList > & /*xAttrList*/ )
{
    return new SdXMLBodyContext(GetSdImport());
}

namespace {

// NB: virtually inherit so we can multiply inherit properly
//     in SdXMLFlatDocContext_Impl
class SdXMLDocContext_Impl : public virtual SvXMLImportContext
{
protected:
    SdXMLImport& GetSdImport() { return static_cast<SdXMLImport&>(GetImport()); }

public:
    SdXMLDocContext_Impl( SdXMLImport& rImport );

    virtual cpo::uno::Reference< css::xml::sax::XFastContextHandler > createFastChildContext(
        sal_Int32 nElement, const cpo::uno::Reference< css::xml::sax::XFastAttributeList >& xAttrList ) override;
};

}

SdXMLDocContext_Impl::SdXMLDocContext_Impl(
    SdXMLImport& rImport )
:   SvXMLImportContext(rImport)
{
}

uno::Reference< css::xml::sax::XFastContextHandler > SdXMLDocContext_Impl::createFastChildContext(
    sal_Int32 nElement, const uno::Reference< css::xml::sax::XFastAttributeList >& /*xAttrList*/ )
{
    switch (nElement)
    {
        case XML_ELEMENT(OFFICE, XML_SCRIPTS):
        {
            if( GetImport().getImportFlags() & SvXMLImportFlags::SCRIPTS )
            {
                // office:script inside office:document
                return new XMLScriptContext( GetSdImport(), GetSdImport().GetModel() );
            }
            break;
        }
        case XML_ELEMENT(OFFICE, XML_MASTER_STYLES):
        {
            if( GetImport().getImportFlags() & SvXMLImportFlags::MASTERSTYLES )
            {
                // office:master-styles inside office:document
                return GetSdImport().CreateMasterStylesContext();
            }
            break;
        }
        case XML_ELEMENT(OFFICE, XML_BODY):
        {
            if( GetImport().getImportFlags() & SvXMLImportFlags::CONTENT )
            {
                // office:body inside office:document
                return new SdXMLBodyContext_Impl(GetSdImport());
            }
            break;
        }
        case XML_ELEMENT(OFFICE, XML_SETTINGS):
        {
            if( GetImport().getImportFlags() & SvXMLImportFlags::SETTINGS )
            {
                return new XMLDocumentSettingsContext(GetImport());
            }
            break;
        }
        case XML_ELEMENT(OFFICE, XML_STYLES):
        {
            if( GetImport().getImportFlags() & SvXMLImportFlags::STYLES )
            {
                // office:styles inside office:document
                return GetSdImport().CreateStylesContext();
            }
            break;
        }
        case XML_ELEMENT(OFFICE, XML_AUTOMATIC_STYLES):
        {
            if( GetImport().getImportFlags() & SvXMLImportFlags::AUTOSTYLES )
            {
                // office:automatic-styles inside office:document
                return GetSdImport().CreateAutoStylesContext();
            }
            break;
        }
        case XML_ELEMENT(OFFICE, XML_FONT_FACE_DECLS):
        {
            return GetSdImport().CreateFontDeclsContext();
        }
        case XML_ELEMENT(OFFICE, XML_META):
        {
            SAL_INFO("xmloff.draw", "XML_ELEMENT(OFFICE, XML_META): should not have come here, maybe document is invalid?");
            break;
        }
    }
    return nullptr;
}

namespace {

// context for flat file xml format
class SdXMLFlatDocContext_Impl
    : public SdXMLDocContext_Impl, public SvXMLMetaDocumentContext
{
public:
    SdXMLFlatDocContext_Impl( SdXMLImport& i_rImport,
        const uno::Reference<document::XDocumentProperties>& i_xDocProps );

    virtual cpo::uno::Reference< css::xml::sax::XFastContextHandler > createFastChildContext(
        sal_Int32 nElement, const cpo::uno::Reference< css::xml::sax::XFastAttributeList >& xAttrList ) override;
};

}

SdXMLFlatDocContext_Impl::SdXMLFlatDocContext_Impl( SdXMLImport& i_rImport,
        const uno::Reference<document::XDocumentProperties>& i_xDocProps) :
    SvXMLImportContext(i_rImport),
    SdXMLDocContext_Impl(i_rImport),
    SvXMLMetaDocumentContext(i_rImport, i_xDocProps)
{
}

uno::Reference< css::xml::sax::XFastContextHandler > SdXMLFlatDocContext_Impl::createFastChildContext(
    sal_Int32 nElement, const uno::Reference< css::xml::sax::XFastAttributeList >& xAttrList )
{
    // behave like meta base class iff we encounter office:meta
    if ( nElement == XML_ELEMENT( OFFICE, XML_META ) ) {
        return SvXMLMetaDocumentContext::createFastChildContext(
                    nElement, xAttrList );
    } else {
        return SdXMLDocContext_Impl::createFastChildContext(
                    nElement, xAttrList );
    }
}

extern "C" SAL_DLLPUBLIC_EXPORT cpo::uno::XInterface*
com_sun_star_comp_Impress_XMLOasisImporter_get_implementation(
    cpo::uno::XComponentContext* pCtx, cpo::uno::Sequence<cpo::uno::Any> const& /*rSeq*/)
{
    return cppu::acquire(
        new SdXMLImport(pCtx, u"XMLImpressImportOasis"_ustr, false, SvXMLImportFlags::ALL));
}

extern "C" SAL_DLLPUBLIC_EXPORT cpo::uno::XInterface*
com_sun_star_comp_Draw_XMLOasisImporter_get_implementation(cpo::uno::XComponentContext* pCtx,
                                                           cpo::uno::Sequence<cpo::uno::Any> const& /*rSeq*/)
{
    return cppu::acquire(new SdXMLImport(pCtx, u"XMLDrawImportOasis"_ustr, true, SvXMLImportFlags::ALL));
}

extern "C" SAL_DLLPUBLIC_EXPORT cpo::uno::XInterface*
com_sun_star_comp_Draw_XMLOasisStylesImporter_get_implementation(cpo::uno::XComponentContext* pCtx,
                                                           cpo::uno::Sequence<cpo::uno::Any> const& /*rSeq*/)
{
    return cppu::acquire(new SdXMLImport(pCtx, u"XMLDrawStylesImportOasis"_ustr, true,
                                         SvXMLImportFlags::STYLES | SvXMLImportFlags::AUTOSTYLES
                                             | SvXMLImportFlags::MASTERSTYLES));
}

extern "C" SAL_DLLPUBLIC_EXPORT cpo::uno::XInterface*
com_sun_star_comp_Draw_XMLOasisContentImporter_get_implementation(
    cpo::uno::XComponentContext* pCtx, cpo::uno::Sequence<cpo::uno::Any> const& /*rSeq*/)
{
    return cppu::acquire(new SdXMLImport(pCtx, u"XMLDrawContentImportOasis"_ustr, true,
                                         SvXMLImportFlags::AUTOSTYLES | SvXMLImportFlags::CONTENT
                                             | SvXMLImportFlags::SCRIPTS
                                             | SvXMLImportFlags::FONTDECLS));
}

extern "C" SAL_DLLPUBLIC_EXPORT cpo::uno::XInterface*
com_sun_star_comp_Draw_XMLOasisMetaImporter_get_implementation(
    cpo::uno::XComponentContext* pCtx, cpo::uno::Sequence<cpo::uno::Any> const& /*rSeq*/)
{
    return cppu::acquire(
        new SdXMLImport(pCtx, u"XMLDrawMetaImportOasis"_ustr, true, SvXMLImportFlags::META));
}

extern "C" SAL_DLLPUBLIC_EXPORT cpo::uno::XInterface*
com_sun_star_comp_Draw_XMLOasisSettingsImporter_get_implementation(
    cpo::uno::XComponentContext* pCtx, cpo::uno::Sequence<cpo::uno::Any> const& /*rSeq*/)
{
    return cppu::acquire(
        new SdXMLImport(pCtx, u"XMLDrawSettingsImportOasis"_ustr, true, SvXMLImportFlags::SETTINGS));
}

extern "C" SAL_DLLPUBLIC_EXPORT cpo::uno::XInterface*
com_sun_star_comp_Impress_XMLOasisStylesImporter_get_implementation(
    cpo::uno::XComponentContext* pCtx, cpo::uno::Sequence<cpo::uno::Any> const& /*rSeq*/)
{
    return cppu::acquire(new SdXMLImport(pCtx, u"XMLImpressStylesImportOasis"_ustr, false,
                                         SvXMLImportFlags::STYLES | SvXMLImportFlags::AUTOSTYLES
                                             | SvXMLImportFlags::MASTERSTYLES));
}

extern "C" SAL_DLLPUBLIC_EXPORT cpo::uno::XInterface*
com_sun_star_comp_Impress_XMLOasisContentImporter_get_implementation(
    cpo::uno::XComponentContext* pCtx, cpo::uno::Sequence<cpo::uno::Any> const& /*rSeq*/)
{
    return cppu::acquire(new SdXMLImport(pCtx, u"XMLImpressContentImportOasis"_ustr, false,
                                         SvXMLImportFlags::AUTOSTYLES | SvXMLImportFlags::CONTENT
                                             | SvXMLImportFlags::SCRIPTS
                                             | SvXMLImportFlags::FONTDECLS));
}

extern "C" SAL_DLLPUBLIC_EXPORT cpo::uno::XInterface*
com_sun_star_comp_Impress_XMLOasisMetaImporter_get_implementation(
    cpo::uno::XComponentContext* pCtx, cpo::uno::Sequence<cpo::uno::Any> const& /*rSeq*/)
{
    return cppu::acquire(
        new SdXMLImport(pCtx, u"XMLImpressMetaImportOasis"_ustr, false, SvXMLImportFlags::META));
}

extern "C" SAL_DLLPUBLIC_EXPORT cpo::uno::XInterface*
com_sun_star_comp_Impress_XMLOasisSettingsImporter_get_implementation(
    cpo::uno::XComponentContext* pCtx, cpo::uno::Sequence<cpo::uno::Any> const& /*rSeq*/)
{
    return cppu::acquire(
        new SdXMLImport(pCtx, u"XMLImpressSettingsImportOasis"_ustr, false, SvXMLImportFlags::SETTINGS));
}

SdXMLImport::SdXMLImport(
    const cpo::uno::Reference< cpo::uno::XComponentContext >& xContext,
    OUString const & implementationName,
    bool bIsDraw, SvXMLImportFlags nImportFlags )
:   SvXMLImport( xContext, implementationName, nImportFlags ),
    mnNewPageCount(0),
    mnNewMasterPageCount(0),
    mbIsDraw(bIsDraw),
    mbLoadDoc(true),
    mbPreview(false)
{
    // add namespaces
    GetNamespaceMap().Add(
        GetXMLToken(XML_NP_PRESENTATION),
        GetXMLToken(XML_N_PRESENTATION),
        XML_NAMESPACE_PRESENTATION);

    GetNamespaceMap().Add(
        GetXMLToken(XML_NP_SMIL),
        GetXMLToken(XML_N_SMIL_COMPAT),
        XML_NAMESPACE_SMIL);
}

namespace
{
// Sets the layout of the first slide of the document. The slide a new presentation starts with
// stands on a master. A first page without a master belongs to a model the import builds up from
// nothing, such as one for pasting, and keeps its layout.
void lcl_SetFirstSlideLayout(const uno::Reference<drawing::XDrawPages>& rDrawPages,
                             AutoLayout eLayout)
{
    if (!rDrawPages.is() || rDrawPages->getCount() == 0)
        return;

    uno::Reference<drawing::XMasterPageTarget> xMasterTarget(rDrawPages->getDrawPageByIndex(0),
                                                             uno::UNO_QUERY);
    if (!xMasterTarget.is() || !xMasterTarget->getMasterPage().is())
        return;

    uno::Reference<beans::XPropertySet> xSlide(xMasterTarget, uno::UNO_QUERY);
    if (xSlide.is() && xSlide->getPropertySetInfo()->hasPropertyByName(u"Layout"_ustr))
        xSlide->setPropertyValue(u"Layout"_ustr, uno::Any(static_cast<sal_Int16>(eLayout)));
}
}

// XImporter
void SdXMLImport::setTargetDocument( const uno::Reference< lang::XComponent >& xDoc )
{
    SvXMLImport::setTargetDocument( xDoc );

    uno::Reference< lang::XServiceInfo > xDocServices( GetModel(), uno::UNO_QUERY );
    if( !xDocServices.is() )
        throw lang::IllegalArgumentException();

    mbIsDraw = !xDocServices->supportsService(u"com.sun.star.presentation.PresentationDocument"_ustr);

    // prepare access to styles
    uno::Reference< style::XStyleFamiliesSupplier > xFamSup( GetModel(), uno::UNO_QUERY );
    if(xFamSup.is())
        mxDocStyleFamilies = xFamSup->getStyleFamilies();

    if (!mbLoadDoc)
        return;

    // prepare access to master pages
    uno::Reference < drawing::XMasterPagesSupplier > xMasterPagesSupplier(GetModel(), uno::UNO_QUERY);
    if(xMasterPagesSupplier.is())
        mxDocMasterPages.set(xMasterPagesSupplier->getMasterPages(), uno::UNO_QUERY_THROW);

    // prepare access to draw pages
    uno::Reference <drawing::XDrawPagesSupplier> xDrawPagesSupplier(GetModel(), uno::UNO_QUERY);
    if(!xDrawPagesSupplier.is())
        throw lang::IllegalArgumentException();

    mxDocDrawPages = xDrawPagesSupplier->getDrawPages();
    if(!mxDocDrawPages.is())
        throw lang::IllegalArgumentException();

    // The first slide of the file is read into the slide a new presentation starts with, and the
    // masters of the file are read before it. That slide has no layout until the file gives it
    // one, so the masters keep the shapes the file gives them.
    if (IsImpress() && (getImportFlags() & SvXMLImportFlags::MASTERSTYLES))
        lcl_SetFirstSlideLayout(mxDocDrawPages, AUTOLAYOUT_NONE);

    if( mxDocDrawPages.is() && mxDocDrawPages->getCount() > 0 )
    {
        uno::Reference< form::XFormsSupplier > xFormsSupp(
            mxDocDrawPages->getDrawPageByIndex(0), uno::UNO_QUERY);
        mbIsFormsSupported = xFormsSupp.is();
    }

    // #88546# enable progress bar increments, SdXMLImport is only used for
    // draw/impress import
    GetShapeImport()->enableHandleProgressBar();

    uno::Reference< lang::XMultiServiceFactory > xFac( GetModel(), uno::UNO_QUERY );
    if( xFac.is() )
    {
        cpo::uno::Sequence< OUString > sSNS( xFac->getAvailableServiceNames() );
        if (comphelper::findValue(sSNS, "com.sun.star.drawing.TableShape") != -1)
            mbIsTableShapeSupported = true;
    }
}

// XInitialization
void SdXMLImport::initialize( const cpo::uno::Sequence< cpo::uno::Any >& aArguments )
{
    SvXMLImport::initialize( aArguments );

    static constexpr OUString sOrganizerMode(u"OrganizerMode"_ustr);
    bool bStyleOnly(false);

    css::beans::PropertyValue aPropValue;
    if (aArguments.hasElements() && (aArguments[0] >>= aPropValue) && aPropValue.Name == sOrganizerMode)
    {
        aPropValue.Value >>= bStyleOnly;
        mbLoadDoc = !bStyleOnly;
    }

    uno::Reference< beans::XPropertySet > xInfoSet( getImportInfo() );
    if( !xInfoSet.is() )
        return;

    uno::Reference< beans::XPropertySetInfo > xInfoSetInfo( xInfoSet->getPropertySetInfo() );

    if( xInfoSetInfo->hasPropertyByName( gsPageLayouts ) )
        xInfoSet->getPropertyValue( gsPageLayouts ) >>= mxPageLayouts;

    if( xInfoSetInfo->hasPropertyByName( gsPreview ) )
        xInfoSet->getPropertyValue( gsPreview ) >>= mbPreview;

    if (xInfoSetInfo->hasPropertyByName(sOrganizerMode))
    {
        if (xInfoSet->getPropertyValue(sOrganizerMode) >>= bStyleOnly)
        {
            mbLoadDoc = !bStyleOnly;
        }
    }
}

// Documents saved before a fill or a line kept its plain color and its theme color in step can
// carry a theme color that no longer gives the color that is shown. The shown color is the one the
// user chose, so the theme color is dropped.
namespace
{
using ThemeList = std::vector<std::shared_ptr<model::Theme>>;

void addTheme(ThemeList& rThemes, const std::shared_ptr<model::Theme>& pTheme)
{
    if (pTheme && pTheme->getColorSet()
        && std::find(rThemes.begin(), rThemes.end(), pTheme) == rThemes.end())
        rThemes.push_back(pTheme);
}

std::shared_ptr<model::Theme> getTheme(const uno::Reference<uno::XInterface>& xObject)
{
    uno::Reference<beans::XPropertySet> xSet(xObject, uno::UNO_QUERY);
    if (!xSet.is() || !xSet->getPropertySetInfo()->hasPropertyByName(u"Theme"_ustr))
        return nullptr;
    return model::Theme::FromAny(xSet->getPropertyValue(u"Theme"_ustr));
}

bool resolvesToColor(const model::ComplexColor& rComplexColor, const ThemeList& rThemes,
                     Color aColor)
{
    // The luminance transformations go through HSL, which can round a channel by a step or two.
    auto isNearly = [aColor](Color aResolved)
    {
        constexpr int ROUNDING_TOLERANCE = 2;
        return std::abs(aResolved.GetRed() - aColor.GetRed()) <= ROUNDING_TOLERANCE
               && std::abs(aResolved.GetGreen() - aColor.GetGreen()) <= ROUNDING_TOLERANCE
               && std::abs(aResolved.GetBlue() - aColor.GetBlue()) <= ROUNDING_TOLERANCE;
    };
    return std::any_of(rThemes.begin(), rThemes.end(),
                       [&](const auto& pTheme)
                       {
                           const model::ColorSet& rColorSet = *pTheme->getColorSet();
                           return isNearly(rColorSet.resolveColor(rComplexColor))
                                  || isNearly(rColorSet.resolveOOXMLColor(rComplexColor));
                       });
}

void dropStaleThemeColor(const uno::Reference<beans::XPropertySet>& xSet,
                         const OUString& rColorName, const OUString& rComplexColorName,
                         const ThemeList& rThemes)
{
    if (rThemes.empty())
        return;
    uno::Reference<beans::XPropertyState> xState(xSet, uno::UNO_QUERY);
    uno::Reference<beans::XPropertySetInfo> xInfo = xSet->getPropertySetInfo();
    if (!xState.is() || !xInfo->hasPropertyByName(rColorName)
        || !xInfo->hasPropertyByName(rComplexColorName)
        || xState->getPropertyState(rColorName) != beans::PropertyState_DIRECT_VALUE)
        return;

    uno::Reference<util::XComplexColor> xComplexColor;
    xSet->getPropertyValue(rComplexColorName) >>= xComplexColor;
    if (!xComplexColor.is())
        return;
    model::ComplexColor aComplexColor = model::color::getFromXComplexColor(xComplexColor);
    Color aColor;
    if (aComplexColor.getThemeColorType() == model::ThemeColorType::Unknown
        || !(xSet->getPropertyValue(rColorName) >>= aColor)
        || resolvesToColor(aComplexColor, rThemes, aColor))
        return;

    xSet->setPropertyValue(rComplexColorName,
                           uno::Any(model::color::createXComplexColor(model::ComplexColor())));
}

void dropStaleThemeColors(const uno::Reference<beans::XPropertySet>& xSet, const ThemeList& rThemes)
{
    dropStaleThemeColor(xSet, u"FillColor"_ustr, u"FillComplexColor"_ustr, rThemes);
    dropStaleThemeColor(xSet, u"LineColor"_ustr, u"LineComplexColor"_ustr, rThemes);
}

void dropStaleThemeColorsOfShapes(const uno::Reference<drawing::XShapes>& xShapes,
                                  const ThemeList& rThemes)
{
    for (sal_Int32 i = 0; i < xShapes->getCount(); ++i)
    {
        uno::Reference< drawing::XShape > xShape = xShapes->getShapeByIndex(i);
        if (uno::Reference<drawing::XShapes> xGroup{ xShape, uno::UNO_QUERY })
            dropStaleThemeColorsOfShapes(xGroup, rThemes);
        else if (xShape)
            dropStaleThemeColors(xShape, rThemes);
    }
}

void dropStaleThemeColorsOfDocument(const uno::Reference<frame::XModel>& xModel)
{
    std::shared_ptr<model::Theme> pDocumentTheme = getTheme(xModel);

    uno::Reference<drawing::XMasterPagesSupplier> xMasterPagesSupplier(xModel, uno::UNO_QUERY);
    uno::Reference<drawing::XDrawPagesSupplier> xDrawPagesSupplier(xModel, uno::UNO_QUERY);
    if (!xMasterPagesSupplier.is() || !xDrawPagesSupplier.is())
        return;

    ThemeList aAllThemes;
    for (const auto& xPages :
         { xMasterPagesSupplier->getMasterPages(), xDrawPagesSupplier->getDrawPages() })
    {
        for (sal_Int32 i = 0; i < xPages->getCount(); ++i)
        {
            uno::Reference<drawing::XDrawPage> xPage(xPages->getDrawPageByIndex(i));
            // A shape takes the theme of its master page, or else the one of the document. A
            // master page is not a master page target, and its shapes take its own theme.
            uno::Reference<drawing::XMasterPageTarget> xTarget(xPage, uno::UNO_QUERY);
            ThemeList aThemes;
            addTheme(aThemes, getTheme(xTarget.is() ? xTarget->getMasterPage() : xPage));
            if (aThemes.empty())
                addTheme(aThemes, pDocumentTheme);
            dropStaleThemeColorsOfShapes(xPage, aThemes);
            for (const auto& pTheme : aThemes)
                addTheme(aAllThemes, pTheme);
        }
    }
    addTheme(aAllThemes, pDocumentTheme);

    // A style can be used on any page, so its theme color is kept when any theme gives its color.
    uno::Reference<style::XStyleFamiliesSupplier> xFamiliesSupplier(xModel, uno::UNO_QUERY);
    if (!xFamiliesSupplier.is())
        return;
    uno::Reference<style::XStyleFamilies> xFamilies = xFamiliesSupplier->getStyleFamilies();
    for (const OUString& rFamilyName : xFamilies->getElementNames())
    {
        uno::Reference<style::XStyleFamily> xFamily(xFamilies->getStyleFamilyByName(rFamilyName));
        if (!xFamily.is())
            continue;
        for (const OUString& rStyleName : xFamily->getElementNames())
        {
            uno::Reference<style::XStyle> xStyle(xFamily->getStyleByName(rStyleName));
            if (xStyle.is())
                dropStaleThemeColors(xStyle, aAllThemes);
        }
    }
}
}

void SdXMLImport::endDocument()
{
    SvXMLImport::endDocument();

    // Resolve SdrPageObj references that couldn't be resolved during import
    // (because the target page didn't exist yet at import time).
    for (const auto& rRef : maPageShapeRefs)
    {
        if (!rRef.mxShape.is())
            continue;

        if (rRef.mxShape->getPropertySetInfo()->hasPropertyByName(u"PageNumber"_ustr))
        {
            sal_Int32 nPageNum = 0;
            if ((rRef.mxShape->getPropertyValue(u"PageNumber"_ustr) >>= nPageNum) && nPageNum == 0)
            {
                rRef.mxShape->setPropertyValue(u"PageNumber"_ustr, cpo::uno::Any(rRef.mnPageNumber));
            }
        }
    }

    maPageShapeRefs.clear();

    // The content comes last, so its import sees every page, style and theme of the document.
    if (mbLoadDoc && (getImportFlags() & SvXMLImportFlags::CONTENT))
        dropStaleThemeColorsOfDocument(GetModel());

    // A file without slides opens on the slide a new presentation starts with, which has title
    // and subtitle.
    if (mbLoadDoc && IsImpress() && (getImportFlags() & SvXMLImportFlags::CONTENT)
        && GetNewPageCount() == 0)
        lcl_SetFirstSlideLayout(mxDocDrawPages, AUTOLAYOUT_TITLE);
}

SvXMLImportContext *SdXMLImport::CreateFastContext( sal_Int32 nElement,
        const uno::Reference< css::xml::sax::XFastAttributeList >& xAttrList )
{
    SvXMLImportContext* pContext = nullptr;

    switch (nElement)
    {
        case XML_ELEMENT( OFFICE, XML_DOCUMENT_STYLES ):
        case XML_ELEMENT( OFFICE, XML_DOCUMENT_CONTENT ):
        case XML_ELEMENT( OFFICE, XML_DOCUMENT_SETTINGS ):
            pContext = new SdXMLDocContext_Impl(*this);
        break;
        case XML_ELEMENT( OFFICE, XML_DOCUMENT_META ):
            pContext = CreateMetaContext(nElement, xAttrList);
        break;
        case XML_ELEMENT( OFFICE, XML_DOCUMENT ):
        {
            uno::Reference<document::XDocumentPropertiesSupplier> xDPS(
                GetModel(), uno::UNO_QUERY_THROW);
            // flat OpenDocument file format
            pContext = new SdXMLFlatDocContext_Impl( *this, xDPS->getDocumentProperties());
        }
        break;
        case XML_ELEMENT( OFFICE, XML_STYLES ):
            // internal xml file for built in styles
            if (!mbLoadDoc)
                pContext = CreateStylesContext();
        break;
    }
    return pContext;
}

SvXMLImportContext *SdXMLImport::CreateMetaContext(const sal_Int32 /*nElement*/,
    const uno::Reference<css::xml::sax::XFastAttributeList>&)
{
    SvXMLImportContext* pContext = nullptr;

    if (getImportFlags() & SvXMLImportFlags::META)
    {
        uno::Reference<document::XDocumentPropertiesSupplier> xDPS(
            GetModel(), uno::UNO_QUERY_THROW);
        uno::Reference<document::XDocumentProperties> const xDocProps(
            !mbLoadDoc ? nullptr : xDPS->getDocumentProperties());
        pContext = new SvXMLMetaDocumentContext(*this, xDocProps);
    }

    return pContext;
}

SvXMLStylesContext *SdXMLImport::CreateStylesContext()
{
    if(GetShapeImport()->GetStylesContext())
        return GetShapeImport()->GetStylesContext();

    GetShapeImport()->SetStylesContext(new SdXMLStylesContext(
        *this, false));

    return GetShapeImport()->GetStylesContext();
}

SvXMLStylesContext *SdXMLImport::CreateAutoStylesContext()
{
    if(GetShapeImport()->GetAutoStylesContext())
        return GetShapeImport()->GetAutoStylesContext();

    GetShapeImport()->SetAutoStylesContext(new SdXMLStylesContext(
        *this, true));

    return GetShapeImport()->GetAutoStylesContext();
}

SvXMLImportContext* SdXMLImport::CreateMasterStylesContext()
{
    if (!mxMasterStylesContext.is())
        mxMasterStylesContext.set(new SdXMLMasterStylesContext(*this));
    return mxMasterStylesContext.get();
}

SvXMLImportContext *SdXMLImport::CreateFontDeclsContext()
{
    XMLFontStylesContext *pFSContext =
            new XMLFontStylesContext( *this, osl_getThreadTextEncoding() );
    SetFontDecls( pFSContext );
    return pFSContext;
}

void SdXMLImport::SetViewSettings(const cpo::uno::Sequence<css::beans::PropertyValue>& aViewProps)
{
    uno::Reference< beans::XPropertySet > xPropSet( GetModel(), uno::UNO_QUERY );
    if( !xPropSet.is() )
        return;

    awt::Rectangle aVisArea( 0,0, 28000, 21000 );

    for( const auto& rViewProp : aViewProps )
    {
        const OUString& rName = rViewProp.Name;
        const cpo::uno::Any rValue = rViewProp.Value;

        if ( rName == "VisibleAreaTop" )
        {
            rValue >>= aVisArea.Y;
        }
        else if ( rName == "VisibleAreaLeft" )
        {
            rValue >>= aVisArea.X;
        }
        else if ( rName == "VisibleAreaWidth" )
        {
            rValue >>= aVisArea.Width;
        }
        else if ( rName == "VisibleAreaHeight" )
        {
            rValue >>= aVisArea.Height;
        }
    }

    try
    {
        xPropSet->setPropertyValue(u"VisibleArea"_ustr, cpo::uno::Any( aVisArea )  );
    }
    catch(const cpo::uno::Exception&)
    {
/* #i79978# since old documents may contain invalid view settings, this is nothing to worry the user about.
        SetError( XMLERROR_FLAG_WARNING | XMLERROR_API, {}, e.Message, NULL );
*/
    }
}

void SdXMLImport::SetConfigurationSettings(const cpo::uno::Sequence<css::beans::PropertyValue>& aConfigProps)
{
    uno::Reference< lang::XMultiServiceFactory > xFac( GetModel(), uno::UNO_QUERY );
    if( !xFac.is() )
        return;

    uno::Reference< beans::XPropertySet > xProps( xFac->createInstance(u"com.sun.star.document.Settings"_ustr), uno::UNO_QUERY );
    if( !xProps.is() )
        return;

    uno::Reference< beans::XPropertySetInfo > xInfo( xProps->getPropertySetInfo() );
    if( !xInfo.is() )
        return;

    // Documents written after these were introduced store them, in the settings below or in the
    // view settings, and those values replace these.
    static constexpr OUString aLegacyFlags[] = {
        u"AnchoredTextOverflowLegacy"_ustr, // tdf#99729
        u"LegacySingleLineFontwork"_ustr, // tdf#148000
        u"LineSpacingBelowBaselineLegacy"_ustr, // tdf#163590
        u"TextFittingLegacy"_ustr, // tdf#163590
        u"LegacyHyperlinksWraps"_ustr,
    };
    for (const OUString& rName : aLegacyFlags)
    {
        if (xInfo->hasPropertyByName(rName))
            xProps->setPropertyValue(rName, uno::Any(true));
    }

    const cpo::uno::Sequence<beans::PropertyValue>* pValues = &aConfigProps;

    DocumentSettingsSerializer *pFilter;
    pFilter = dynamic_cast<DocumentSettingsSerializer *>(xProps.get());
    cpo::uno::Sequence<beans::PropertyValue> aFiltered;
    if( pFilter )
    {
        aFiltered = pFilter->filterStreamsFromStorage( GetDocumentBase(), GetSourceStorage(), aConfigProps );
        pValues = &aFiltered;
    }

    for( const auto& rValue : *pValues )
    {
        try
        {
            const OUString& rProperty = rValue.Name;
            if( xInfo->hasPropertyByName( rProperty ) )
                xProps->setPropertyValue( rProperty, rValue.Value );
        }
        catch(const cpo::uno::Exception&)
        {
            SAL_INFO("xmloff.draw",  "#SdXMLImport::SetConfigurationSettings: Exception!" );
        }
    }
}

// #80365# override this method to read and use the hint value from the
// written meta information. If no info is found, guess 10 draw objects
//void SdXMLImport::SetStatisticAttributes(const uno::Reference<xml::sax::XAttributeList>& xAttrList)
void SdXMLImport::SetStatistics(
        const cpo::uno::Sequence<beans::NamedValue> & i_rStats)
{
    static const char* const s_stats[] =
        { "ObjectCount", nullptr };

    SvXMLImport::SetStatistics(i_rStats);

    sal_uInt32 nCount(10);
    for (const auto& rStat : i_rStats) {
        for (const char*const* pStat = s_stats; *pStat != nullptr; ++pStat) {
            if (rStat.Name.equalsAscii(*pStat)) {
                sal_Int32 val = 0;
                if (rStat.Value >>= val) {
                    nCount = val;
                } else {
                    SAL_WARN("xmloff.draw", "SdXMLImport::SetStatistics: invalid entry");
                }
            }
        }
    }

    if(nCount)
    {
        GetProgressBarHelper()->SetReference(nCount);
        GetProgressBarHelper()->SetValue(0);
    }
}

void SdXMLImport::AddHeaderDecl( const OUString& rName, const OUString& rText )
{
    if( !rName.isEmpty() && !rText.isEmpty() )
        maHeaderDeclsMap[rName] = rText;
}

void SdXMLImport::AddFooterDecl( const OUString& rName, const OUString& rText )
{
    if( !rName.isEmpty() && !rText.isEmpty() )
        maFooterDeclsMap[rName] = rText;
}

void SdXMLImport::AddDateTimeDecl( const OUString& rName, const OUString& rText, bool bFixed, const OUString& rDateTimeFormat )
{
    if( !rName.isEmpty() && (!rText.isEmpty() || !bFixed) )
    {
        DateTimeDeclContextImpl aDecl;
        aDecl.maStrText = rText;
        aDecl.mbFixed = bFixed;
        aDecl.maStrDateTimeFormat = rDateTimeFormat;
        maDateTimeDeclsMap[rName] = std::move(aDecl);
    }
}

void SdXMLImport::AddPageShapePageNum(const cpo::uno::Reference<css::drawing::XShape>& rxShape, sal_Int32 nPageNumber)
{
    maPageShapeRefs.push_back({rxShape, nPageNumber});
}

OUString SdXMLImport::GetHeaderDecl( const OUString& rName ) const
{
    OUString aRet;
    HeaderFooterDeclMap::const_iterator aIter( maHeaderDeclsMap.find( rName ) );
    if( aIter != maHeaderDeclsMap.end() )
        aRet = (*aIter).second;

    return aRet;
}

OUString SdXMLImport::GetFooterDecl( const OUString& rName ) const
{
    OUString aRet;
    HeaderFooterDeclMap::const_iterator aIter( maFooterDeclsMap.find( rName ) );
    if( aIter != maFooterDeclsMap.end() )
        aRet = (*aIter).second;

    return aRet;
}

OUString SdXMLImport::GetDateTimeDecl( const OUString& rName, bool& rbFixed, OUString& rDateTimeFormat )
{
    DateTimeDeclContextImpl aDecl;

    DateTimeDeclMap::const_iterator aIter( maDateTimeDeclsMap.find( rName ) );
    if( aIter != maDateTimeDeclsMap.end() )
        aDecl = (*aIter).second;

    rbFixed = aDecl.mbFixed;
    rDateTimeFormat = aDecl.maStrDateTimeFormat;
    return aDecl.maStrText;
}

void SdXMLImport::NotifyContainsEmbeddedFont()
{
    uno::Reference< lang::XMultiServiceFactory > xFac( GetModel(), uno::UNO_QUERY );
    if( xFac.is() )
    {
        uno::Reference< beans::XPropertySet > xProps( xFac->createInstance(u"com.sun.star.document.Settings"_ustr), uno::UNO_QUERY );
        if( xProps.is() )
            xProps->setPropertyValue(u"EmbedFonts"_ustr, cpo::uno::Any( true ) );
    }
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
