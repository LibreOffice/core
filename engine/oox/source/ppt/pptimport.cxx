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

#include <config_wasm_strip.h>

#include <sal/config.h>
#include <sal/log.hxx>

#include <com/sun/star/frame/XModel.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <cpo/uno/XComponentContext.hpp>
#include <com/sun/star/document/XUndoManager.hpp>
#include <com/sun/star/document/XUndoManagerSupplier.hpp>
#include <cpo/xml/dom/XDocument.hpp>
#include <cpo/xml/dom/XElement.hpp>
#include <cpo/xml/dom/XNode.hpp>
#include <cpo/xml/dom/XNodeList.hpp>
#include <com/sun/star/xml/sax/XFastSAXSerializable.hpp>
#include <comphelper/kit.hxx>
#include <comphelper/propertysequence.hxx>
#include <comphelper/sequenceashashmap.hxx>
#include <comphelper/scopeguard.hxx>
#include <vcl/svapp.hxx>
#include <vcl/weld.hxx>
#include <svtools/sfxecode.hxx>
#include <svtools/ehdl.hxx>
#include <tools/urlobj.hxx>
#include <svx/dialmgr.hxx>
#include <svx/strings.hrc>
#include <oox/ppt/pptimport.hxx>
#include <oox/drawingml/chart/chartconverter.hxx>
#include <oox/drawingml/theme.hxx>
#include <oox/drawingml/themefragmenthandler.hxx>
#include <oox/dump/pptxdumper.hxx>
#include <drawingml/table/tablestylelistfragmenthandler.hxx>
#include <oox/helper/graphichelper.hxx>
#include <oox/ole/vbaproject.hxx>
#include <oox/ppt/presentationfragmenthandler.hxx>
#include <oox/ppt/presPropsfragmenthandler.hxx>
#include <oox/token/namespaces.hxx>
#include <oox/token/tokens.hxx>

using namespace ::com::sun::star;
using namespace ::cpo;
using namespace ::cpo::uno;
using namespace ::com::sun::star::xml::sax;
using namespace oox::core;

using ::com::sun::star::beans::PropertyValue;
using ::com::sun::star::lang::XComponent;

namespace oox::ppt {

#if OSL_DEBUG_LEVEL > 0
XmlFilterBase* PowerPointImport::mpDebugFilterBase = nullptr;
#endif

PowerPointImport::PowerPointImport( const Reference< XComponentContext >& rxContext ) :
    XmlFilterBase( rxContext ),
#if ENABLE_WASM_STRIP_CHART
    // WASM_CHART change
    mxChartConv( )
#else
    mxChartConv( std::make_shared<::oox::drawingml::chart::ChartConverter>() )
#endif
{
#if OSL_DEBUG_LEVEL > 0
    mpDebugFilterBase = this;
#endif
}

PowerPointImport::~PowerPointImport()
{
}

bool PowerPointImport::importDocument()
{
    /*  to activate the PPTX dumper, define the environment variable
        OOO_PPTXDUMPER and insert the full path to the file
        file:///<path-to-oox-module>/source/dump/pptxdumper.ini. */
    OOX_DUMP_FILE( ::oox::dump::pptx::Dumper );

    uno::Reference< document::XUndoManagerSupplier > xUndoManagerSupplier (getModel(), UNO_QUERY );
    uno::Reference< util::XLockable > xUndoManager;
    bool bWasUnLocked = true;
    if(xUndoManagerSupplier.is())
    {
        xUndoManager = xUndoManagerSupplier->getUndoManager();
        if(xUndoManager.is())
        {
            bWasUnLocked = !xUndoManager->isLocked();
            xUndoManager->lock();
        }
    }

    importDocumentProperties();

    OUString aFragmentPath = getFragmentPathFromFirstTypeFromOfficeDoc( u"officeDocument" );
    FragmentHandlerRef xPresentationFragmentHandler( new PresentationFragmentHandler( *this, aFragmentPath ) );
    maTableStyleListPath = xPresentationFragmentHandler->getFragmentPathFromFirstTypeFromOfficeDoc( u"tableStyles" );
    const OUString sPresPropsPath
        = xPresentationFragmentHandler->getFragmentPathFromFirstTypeFromOfficeDoc(u"presProps");
    const OUString sViewPropsPath
        = xPresentationFragmentHandler->getFragmentPathFromFirstTypeFromOfficeDoc(u"viewProps");

    bool bRet = importFragment(xPresentationFragmentHandler);
    // Table styles can exist even without tables in the presentation
    if (bRet)
        getTableStyles();
    if (bRet && !sPresPropsPath.isEmpty())
    {
        FragmentHandlerRef xPresPropsFragmentHandler(
            new PresPropsFragmentHandler(*this, sPresPropsPath));
        importFragment(xPresPropsFragmentHandler);
    }
    if (bRet && !sViewPropsPath.isEmpty())
        keepViewProperties(sViewPropsPath);

    static bool bNoSmartartWarning = getenv("OOX_NO_SMARTART_WARNING");
    // The warning only informs, and under COKit no view exists yet to reach the client.
    if (!bNoSmartartWarning && mbMissingExtDrawing && !comphelper::COKit::isActive())
    {
        // Construct a warning message.
        INetURLObject aURL(getFileUrl());
        SfxErrorContext aContext(ERRCTX_SFX_OPENDOC, aURL.getName(INetURLObject::LAST_SEGMENT, true, INetURLObject::DecodeMechanism::WithCharset), nullptr, RID_ERRCTX);
        OUString aWarning;
        aContext.GetString(ERRCODE_NONE.MakeWarning(), aWarning);
        aWarning += ":\n" + SvxResId(RID_SVXSTR_WARN_MISSING_SMARTART);

        // Show it.
        std::unique_ptr<weld::MessageDialog> xWarn(Application::CreateMessageDialog(nullptr,
                                                   VclMessageType::Warning, VclButtonsType::Ok,
                                                   aWarning));
        xWarn->run();
    }

    if(xUndoManager.is() && bWasUnLocked)
        xUndoManager->unlock();

    return bRet;

}

bool PowerPointImport::exportDocument() noexcept
{
    return false;
}

void PowerPointImport::getSchemeColorToken(sal_Int32& nToken) const
{
    if (mpActualSlidePersist)
    {
        bool bColorMapped = false;
        oox::drawingml::ClrMapPtr pClrMapPtr(mpActualSlidePersist->getClrMap());
        if (pClrMapPtr)
            bColorMapped = pClrMapPtr->getColorMap(nToken);

        if (!bColorMapped)    // try masterpage mapping
        {
            SlidePersistPtr pMasterPersist = mpActualSlidePersist->getMasterPersist();
            if (pMasterPersist)
            {
                pClrMapPtr = pMasterPersist->getClrMap();
                if (pClrMapPtr)
                    pClrMapPtr->getColorMap(nToken);
            }
        }
    }
}

::Color PowerPointImport::getSchemeColor( sal_Int32 nToken ) const
{
    ::Color nColor;
    if ( mpActualSlidePersist )
    {
        bool bColorMapped = false;
        oox::drawingml::ClrMapPtr pClrMapPtr( mpActualSlidePersist->getClrMap() );
        if ( pClrMapPtr )
            bColorMapped = pClrMapPtr->getColorMap( nToken );

        if ( !bColorMapped )    // try masterpage mapping
        {
            SlidePersistPtr pMasterPersist = mpActualSlidePersist->getMasterPersist();
            if ( pMasterPersist )
            {
                pClrMapPtr = pMasterPersist->getClrMap();
                if ( pClrMapPtr )
                    pClrMapPtr->getColorMap( nToken );
            }
        }

        ::oox::drawingml::ThemePtr pTheme = mpActualSlidePersist->getTheme();
        if( pTheme )
        {
            pTheme->getClrScheme().getColor( nToken, nColor );
        }
        else
        {
            SAL_WARN("oox", "OOX: PowerPointImport::mpThemePtr is NULL");
        }
    }
    return nColor;
}

::oox::drawingml::ThemePtr PowerPointImport::importTheme(const OUString& rFragmentPath,
                                                        bool& rbRead)
{
    std::map<OUString, ::oox::drawingml::ThemePtr>::iterator aIter(maThemes.find(rFragmentPath));
    if (aIter != maThemes.end())
    {
        rbRead = false;
        return aIter->second;
    }

    ::oox::drawingml::ThemePtr pOoxTheme = std::make_shared<::oox::drawingml::Theme>();
    auto pTheme = std::make_shared<model::Theme>();
    pOoxTheme->setTheme(pTheme);

    Reference<cpo::xml::dom::XDocument> xDoc = importFragment(rFragmentPath);
    importFragment(
        new ::oox::drawingml::ThemeFragmentHandler(*this, rFragmentPath, *pOoxTheme, *pTheme),
        Reference<css::xml::sax::XFastSAXSerializable>(xDoc, UNO_QUERY_THROW));
    pOoxTheme->setFragment(xDoc);
    maThemes[rFragmentPath] = pOoxTheme;

    rbRead = true;
    return pOoxTheme;
}

const ::oox::drawingml::Theme* PowerPointImport::getCurrentTheme() const
{
    return mpActualSlidePersist ? mpActualSlidePersist->getTheme().get() : nullptr;
}

std::shared_ptr<::oox::drawingml::Theme> PowerPointImport::getCurrentThemePtr() const
{
    return mpActualSlidePersist ? mpActualSlidePersist->getTheme() : std::shared_ptr<::oox::drawingml::Theme>();
}

bool PowerPointImport::filter( const Sequence< PropertyValue >& rDescriptor )
{
    if( XmlFilterBase::filter( rDescriptor ) )
        return true;

    if (isExportFilter())
    {
        cpo::uno::Sequence<cpo::uno::Any> aArguments(comphelper::InitAnyPropertySequence(
        {
            {u"IsPPTM"_ustr, cpo::uno::Any(exportVBA())},
            {u"IsTemplate"_ustr, cpo::uno::Any(isExportTemplate())},
            {u"IsSlideShow"_ustr, cpo::uno::Any(isExportSlideShow())},
        }));

        Reference<css::lang::XMultiServiceFactory> aFactory(getComponentContext()->getServiceManager(), UNO_QUERY_THROW);
        Reference< XExporter > xExporter(aFactory->createInstanceWithArguments(u"com.sun.star.comp.Impress.oox.PowerPointExport"_ustr, aArguments), UNO_QUERY);

        if (Reference<XFilter> xFilter{ xExporter, UNO_QUERY })
        {
            Reference<util::XLockable> xUndoManager;
            bool bWasUnLocked = true;
            if (Reference<document::XUndoManagerSupplier> xUMS{ getModel(), UNO_QUERY })
            {
                xUndoManager = xUMS->getUndoManager();
                if (xUndoManager.is())
                {
                    bWasUnLocked = !xUndoManager->isLocked();
                    xUndoManager->lock();
                }
            }
            comphelper::ScopeGuard aGuard([xUndoManager, bWasUnLocked] {
                if (xUndoManager && bWasUnLocked)
                    xUndoManager->unlock();
            });

            Reference< XComponent > xDocument = getModel();
            xExporter->setSourceDocument(xDocument);
            if (xFilter->filter(rDescriptor))
                return true;
        }
    }

    return false;
}

::oox::vml::Drawing* PowerPointImport::getVmlDrawing()
{
    return mpActualSlidePersist ? mpActualSlidePersist->getDrawing() : nullptr;
}

oox::drawingml::table::TableStyleListPtr PowerPointImport::getTableStyles()
{
    if ( !mpTableStyleList && !maTableStyleListPath.isEmpty() )
    {
        mpTableStyleList = std::make_shared<oox::drawingml::table::TableStyleList>( );
        Reference<cpo::xml::dom::XDocument> xDoc = importFragment(maTableStyleListPath);
        if (!xDoc.is())
            return mpTableStyleList;
        importFragment( new oox::drawingml::table::TableStyleListFragmentHandler(
                            *this, maTableStyleListPath, *mpTableStyleList ),
                        Reference<css::xml::sax::XFastSAXSerializable>(xDoc, UNO_QUERY_THROW) );
        keepFragmentInGrabBag(u"OOXTableStyles"_ustr, xDoc, OOX_NS(dml));
    }
    return mpTableStyleList;
}

void PowerPointImport::keepFragmentInGrabBag(const OUString& rGrabBagKey,
                                    const Reference<cpo::xml::dom::XDocument>& xDocument,
                                    sal_Int32 nNamespaceId)
{
    if (!xDocument.is())
        return;

    try
    {
        // A save writes a transitional package, so only a part whose root is in the transitional
        // namespace is kept
        Reference<cpo::xml::dom::XElement> xRoot = xDocument->getDocumentElement();
        if (!xRoot.is() || xRoot->getNamespaceURI() != getNamespaceURL(nNamespaceId))
            return;

        Reference<beans::XPropertySet> xDocProps(getModel(), UNO_QUERY);
        if (!xDocProps.is())
            return;

        static constexpr OUString aGrabBagName = u"InteropGrabBag"_ustr;
        Reference<beans::XPropertySetInfo> xPropsInfo = xDocProps->getPropertySetInfo();
        if (!xPropsInfo.is() || !xPropsInfo->hasPropertyByName(aGrabBagName))
            return;

        comphelper::SequenceAsHashMap aGrabBag(xDocProps->getPropertyValue(aGrabBagName));
        aGrabBag[rGrabBagKey] <<= xDocument;
        xDocProps->setPropertyValue(aGrabBagName,
                                    Any(aGrabBag.getAsConstPropertyValueList()));
    }
    catch (const Exception&)
    {
        SAL_WARN("oox.ppt", "PowerPointImport::keepFragmentInGrabBag, failed to keep " << rGrabBagKey);
    }
}

void PowerPointImport::keepViewProperties(const OUString& rFragmentPath)
{
    Reference<cpo::xml::dom::XDocument> xDocument = importFragment(rFragmentPath);
    if (!xDocument.is())
        return;

    try
    {
        const OUString aNamespace = getNamespaceURL(OOX_NS(ppt));
        Reference<cpo::xml::dom::XNodeList> xSlideLists
            = xDocument->getElementsByTagNameNS(aNamespace, u"sldLst"_ustr);
        std::vector<Reference<cpo::xml::dom::XNode>> aSlideLists;
        for (sal_Int32 i = 0; i < xSlideLists->getLength(); ++i)
            aSlideLists.push_back(xSlideLists->item(i));
        for (const auto& xSlideList : aSlideLists)
            xSlideList->getParentNode()->removeChild(xSlideList);
    }
    catch (const Exception&)
    {
        SAL_WARN("oox.ppt", "PowerPointImport::keepViewProperties, failed to read the part");
        return;
    }

    keepFragmentInGrabBag(u"OOXViewProps"_ustr, xDocument, OOX_NS(ppt));
}

::oox::drawingml::chart::ChartConverter* PowerPointImport::getChartConverter()
{
    return mxChartConv.get();
}

namespace {

class PptGraphicHelper : public GraphicHelper
{
public:
    explicit            PptGraphicHelper( const PowerPointImport& rFilter );
    virtual ::Color     getSchemeColor( sal_Int32 nToken ) const override;
    virtual void        getSchemeColorToken( sal_Int32& nToken ) const override;
    virtual sal_Int32   getDefaultChartAreaFillStyle() const override;
private:
    const PowerPointImport& mrFilter;
};

PptGraphicHelper::PptGraphicHelper( const PowerPointImport& rFilter ) :
    GraphicHelper( rFilter.getComponentContext(), rFilter.getTargetFrame(), rFilter.getStorage() ),
    mrFilter( rFilter )
{
}

void PptGraphicHelper::getSchemeColorToken(sal_Int32& nToken) const
{
    return mrFilter.getSchemeColorToken(nToken);
}

::Color PptGraphicHelper::getSchemeColor( sal_Int32 nToken ) const
{
    return mrFilter.getSchemeColor( nToken );
}

sal_Int32 PptGraphicHelper::getDefaultChartAreaFillStyle() const
{
    return XML_noFill;
}

} // namespace

GraphicHelper* PowerPointImport::implCreateGraphicHelper() const
{
    return new PptGraphicHelper( *this );
}

::oox::ole::VbaProject* PowerPointImport::implCreateVbaProject() const
{
    return new ::oox::ole::VbaProject( getComponentContext(), getModel(), u"Impress" );
}

OUString PowerPointImport::getImplementationName()
{
    return u"com.sun.star.comp.oox.ppt.PowerPointImport"_ustr;
}

}

extern "C" SAL_DLLPUBLIC_EXPORT cpo::uno::XInterface*
com_sun_star_comp_oox_ppt_PowerPointImport_get_implementation(
    cpo::uno::XComponentContext* pCtx, cpo::uno::Sequence<cpo::uno::Any> const& /*rSeq*/)
{
    return cppu::acquire(new oox::ppt::PowerPointImport(pCtx));
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
