/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <sdtiledrenderingtest.hxx>

#include <memory>
#include <string_view>
#include <vector>

#include <com/sun/star/awt/Point.hpp>
#include <com/sun/star/awt/Size.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/drawing/XDrawPages.hpp>
#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <com/sun/star/drawing/XMasterPagesSupplier.hpp>
#include <com/sun/star/drawing/XShapes.hpp>
#include <com/sun/star/frame/XStorable.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/text/XText.hpp>
#include <comphelper/propertyvalue.hxx>
#include <unotools/tempfile.hxx>

#include <drawdoc.hxx>
#include <sdpage.hxx>
#include <unomodel.hxx>

/// A test that builds its presentations itself, slide by slide, and so needs no test document.
class SlideDeckTest : public SdTiledRenderingTest
{
protected:
    SdXImpressDocument& getDocument()
    {
        SdXImpressDocument* pDocument = dynamic_cast<SdXImpressDocument*>(mxComponent.get());
        CPPUNIT_ASSERT(pDocument);
        return *pDocument;
    }

    /// Loads the presentation at rUrl in place of the one that is loaded.
    SdXImpressDocument& loadPresentation(const OUString& rUrl)
    {
        loadFromURL(rUrl);
        getDocument().initializeForTiledRendering({});
        return getDocument();
    }

    /// Loads a new presentation, which holds one slide.
    SdXImpressDocument& newPresentation()
    {
        return loadPresentation(u"private:factory/simpress"_ustr);
    }

    /// The URL of a new file that is removed when the test ends.
    OUString newFile()
    {
        maFiles.push_back(std::make_unique<utl::TempFileNamed>(u"", true, u".odp"));
        maFiles.back()->EnableKillingFile();
        return maFiles.back()->GetURL();
    }

    void storePresentation(const OUString& rUrl)
    {
        cpo::uno::Reference<css::frame::XStorable>(mxComponent, cpo::uno::UNO_QUERY_THROW)
            ->storeToURL(rUrl,
                         { comphelper::makePropertyValue(u"FilterName"_ustr, u"impress8"_ustr) });
    }

    cpo::uno::Reference<css::drawing::XDrawPages> getSlides()
    {
        return cpo::uno::Reference<css::drawing::XDrawPagesSupplier>(mxComponent,
                                                                     cpo::uno::UNO_QUERY_THROW)
            ->getDrawPages();
    }

    cpo::uno::Reference<css::drawing::XDrawPages> getMasters()
    {
        return cpo::uno::Reference<css::drawing::XMasterPagesSupplier>(mxComponent,
                                                                       cpo::uno::UNO_QUERY_THROW)
            ->getMasterPages();
    }

    /// The slide or the master page at nIndex of xPages.
    static cpo::uno::Reference<css::drawing::XDrawPage>
    getPage(const cpo::uno::Reference<css::drawing::XDrawPages>& xPages, sal_Int32 nIndex)
    {
        return cpo::uno::Reference<css::drawing::XDrawPage>(xPages->getByIndex(nIndex),
                                                            cpo::uno::UNO_QUERY_THROW);
    }

    /// Adds a box with the text rText and the fill colour nFillColor to xPage.
    void addTextBox(const cpo::uno::Reference<css::drawing::XDrawPage>& xPage,
                    const css::awt::Point& rPosition, const css::awt::Size& rSize,
                    const OUString& rText, sal_Int32 nFillColor)
    {
        cpo::uno::Reference<css::drawing::XShape> xShape(
            cpo::uno::Reference<css::lang::XMultiServiceFactory>(mxComponent,
                                                                 cpo::uno::UNO_QUERY_THROW)
                ->createInstance(u"com.sun.star.drawing.RectangleShape"_ustr),
            cpo::uno::UNO_QUERY_THROW);
        cpo::uno::Reference<css::drawing::XShapes>(xPage, cpo::uno::UNO_QUERY_THROW)->add(xShape);
        xShape->setPosition(rPosition);
        xShape->setSize(rSize);
        cpo::uno::Reference<css::beans::XPropertySet>(xShape, cpo::uno::UNO_QUERY_THROW)
            ->setPropertyValue(u"FillColor"_ustr, cpo::uno::Any(nFillColor));
        cpo::uno::Reference<css::text::XText>(xShape, cpo::uno::UNO_QUERY_THROW)->setString(rText);
    }

    /// The last shape of xPage that is of the type rType.
    static cpo::uno::Reference<css::drawing::XShape>
    findLastShape(const cpo::uno::Reference<css::drawing::XDrawPage>& xPage,
                  std::u16string_view rType)
    {
        for (sal_Int32 nShape = xPage->getCount(); nShape > 0; --nShape)
        {
            cpo::uno::Reference<css::drawing::XShape> xShape(xPage->getByIndex(nShape - 1),
                                                             cpo::uno::UNO_QUERY);
            if (xShape.is() && xShape->getShapeType() == rType)
                return xShape;
        }
        CPPUNIT_FAIL("the page holds no shape of the wanted type");
        return nullptr;
    }

    /// Gives the last box of xPage the text rText.
    static void setBoxText(const cpo::uno::Reference<css::drawing::XDrawPage>& xPage,
                           const OUString& rText)
    {
        cpo::uno::Reference<css::text::XText>(
            findLastShape(xPage, u"com.sun.star.drawing.RectangleShape"), cpo::uno::UNO_QUERY_THROW)
            ->setString(rText);
    }

    /// The identifier of every slide of the loaded presentation, in slide order.
    std::vector<OUString> getSlideIds()
    {
        SdDrawDocument* pDoc = getDocument().GetDoc();
        std::vector<OUString> aIds;
        for (sal_uInt16 nSlide = 0; nSlide < pDoc->GetSdPageCount(PageKind::Standard); ++nSlide)
            aIds.push_back(pDoc->GetSdPage(nSlide, PageKind::Standard)->GetGuid().getOUString());
        return aIds;
    }

private:
    std::vector<std::unique_ptr<utl::TempFileNamed>> maFiles;
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
