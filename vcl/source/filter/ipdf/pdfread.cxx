/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <vcl/pdfread.hxx>
#include <pdf/pdfcompat.hxx>

#include <pdf/PdfConfig.hxx>
#include <basegfx/vector/b2dsize.hxx>
#include <vcl/gfxlink.hxx>
#include <vcl/graph.hxx>
#include <vcl/BitmapWriteAccess.hxx>
#include <vcl/vectorgraphicdata.hxx>
#include <unotools/ucbstreamhelper.hxx>
#include <unotools/datetime.hxx>
#include <tools/UnitConversion.hxx>

#include <vcl/filter/PDFiumLibrary.hxx>
#include <vcl/pdf/PDFAnnotationMarker.hxx>
#include <vcl/pdf/PDFAnnotationSubType.hxx>
#include <vcl/pdf/PDFPageObjectType.hxx>
#include <o3tl/safeint.hxx>
#include <sal/log.hxx>

using namespace com::sun::star;

namespace vcl
{
size_t RenderPDFBitmaps(const void* pBuffer, int nSize, std::vector<Bitmap>& rBitmaps,
                        const size_t nFirstPage, int nPages, const basegfx::B2DTuple* pSizeHint)
{
    auto pPdfium = vcl::pdf::PDFiumLibrary::get();
    if (!pPdfium)
    {
        return 0;
    }

    // Load the buffer using pdfium.
    std::unique_ptr<vcl::pdf::PDFiumDocument> pPdfDocument
        = pPdfium->openDocument(pBuffer, nSize, OString());
    if (!pPdfDocument)
        return 0;

    static const double fResolutionDPI = vcl::pdf::getDefaultPdfResolutionDpi();

    const int nPageCount = pPdfDocument->getPageCount();
    if (nPages <= 0)
        nPages = nPageCount;
    const size_t nLastPage = std::min<int>(nPageCount, nFirstPage + nPages) - 1;
    for (size_t nPageIndex = nFirstPage; nPageIndex <= nLastPage; ++nPageIndex)
    {
        // Render next page.
        std::unique_ptr<vcl::pdf::PDFiumPage> pPdfPage = pPdfDocument->openPage(nPageIndex);
        if (!pPdfPage)
            break;

        // Calculate the bitmap size in points.
        double nPageWidthPoints = pPdfPage->getWidth();
        double nPageHeightPoints = pPdfPage->getHeight();
        if (pSizeHint && pSizeHint->getX() && pSizeHint->getY())
        {
            // Have a size hint, prefer that over the logic size from the PDF.
            nPageWidthPoints
                = o3tl::convert(pSizeHint->getX(), o3tl::Length::mm100, o3tl::Length::pt);
            nPageHeightPoints
                = o3tl::convert(pSizeHint->getY(), o3tl::Length::mm100, o3tl::Length::pt);
        }

        // Returned unit is points, convert that to pixel.

        int nPageWidth = std::round(vcl::pdf::pointToPixel(nPageWidthPoints, fResolutionDPI)
                                    * PDF_INSERT_MAGIC_SCALE_FACTOR);
        int nPageHeight = std::round(vcl::pdf::pointToPixel(nPageHeightPoints, fResolutionDPI)
                                     * PDF_INSERT_MAGIC_SCALE_FACTOR);
        std::unique_ptr<vcl::pdf::PDFiumBitmap> pPdfBitmap
            = pPdfium->createBitmap(nPageWidth, nPageHeight, /*nAlpha=*/1);
        if (!pPdfBitmap)
            break;

        bool bTransparent = pPdfPage->hasTransparency();
        if (pSizeHint)
        {
            // This is the PDF-in-EMF case: force transparency, even in case pdfium would tell us
            // the PDF is not transparent.
            bTransparent = true;
        }
        const sal_uInt32 nColor = bTransparent ? 0x00000000 : 0xFFFFFFFF;
        pPdfBitmap->fillRect(0, 0, nPageWidth, nPageHeight, nColor);
        pPdfBitmap->renderPageBitmap(pPdfDocument.get(), pPdfPage.get(), /*nStartX=*/0,
                                     /*nStartY=*/0, nPageWidth, nPageHeight);
        Bitmap aBitmap = pPdfBitmap->createBitmapFromBuffer();

        if (bTransparent)
        {
            rBitmaps.emplace_back(std::move(aBitmap));
        }
        else
        {
            rBitmaps.emplace_back(aBitmap.CreateColorBitmap());
        }
    }

    return rBitmaps.size();
}

bool ImportPDF(SvStream& rStream, Graphic& rGraphic, sal_Int32 nPageIndex,
               const css::uno::Reference<css::task::XInteractionHandler>& xInteractionHandler,
               bool& bEncrypted)
{
    BinaryDataContainer aDataContainer
        = vcl::pdf::createBinaryDataContainer(rStream, bEncrypted, xInteractionHandler);
    if (aDataContainer.isEmpty())
    {
        SAL_WARN("vcl.filter", "ImportPDF: empty PDF data array");
        return false;
    }
    std::shared_ptr<VectorGraphicData> pVectorGraphicData = std::make_shared<VectorGraphicData>(
        aDataContainer, VectorGraphicDataType::Pdf, nPageIndex);
    rGraphic = Graphic(pVectorGraphicData);
    return true;
}

namespace
{
basegfx::B2DPoint convertFromPDFInternalToHMM(basegfx::B2DPoint const& rInputPoint,
                                              basegfx::B2DSize const& rPageSize)
{
    double x = convertPointToMm100(rInputPoint.getX());
    double y = convertPointToMm100(rPageSize.getHeight() - rInputPoint.getY());
    return { x, y };
}

std::vector<PDFGraphicAnnotation>
findAnnotations(const std::unique_ptr<vcl::pdf::PDFiumPage>& pPage, basegfx::B2DSize aPageSize)
{
    std::vector<PDFGraphicAnnotation> aPDFGraphicAnnotations;
    if (!pPage)
    {
        return aPDFGraphicAnnotations;
    }

    for (int nAnnotation = 0; nAnnotation < pPage->getAnnotationCount(); nAnnotation++)
    {
        auto pAnnotation = pPage->getAnnotation(nAnnotation);
        if (pAnnotation)
        {
            auto eSubtype = pAnnotation->getSubType();

            if (eSubtype == vcl::pdf::PDFAnnotationSubType::Text
                || eSubtype == vcl::pdf::PDFAnnotationSubType::FreeText
                || eSubtype == vcl::pdf::PDFAnnotationSubType::Polygon
                || eSubtype == vcl::pdf::PDFAnnotationSubType::Circle
                || eSubtype == vcl::pdf::PDFAnnotationSubType::Square
                || eSubtype == vcl::pdf::PDFAnnotationSubType::Ink
                || eSubtype == vcl::pdf::PDFAnnotationSubType::Highlight
                || eSubtype == vcl::pdf::PDFAnnotationSubType::Line
                || eSubtype == vcl::pdf::PDFAnnotationSubType::Stamp)
            {
                basegfx::B2DRectangle rRectangle = pAnnotation->getRectangle();
                basegfx::B2DRectangle rRectangleHMM(
                    convertPointToMm100(rRectangle.getMinX()),
                    convertPointToMm100(aPageSize.getHeight() - rRectangle.getMinY()),
                    convertPointToMm100(rRectangle.getMaxX()),
                    convertPointToMm100(aPageSize.getHeight() - rRectangle.getMaxY()));

                OUString sDateTimeString
                    = pAnnotation->getString(vcl::pdf::constDictionaryKeyModificationDate);
                OUString sISO8601String = vcl::pdf::convertPdfDateToISO8601(sDateTimeString);

                css::util::DateTime aDateTime;
                if (!sISO8601String.isEmpty())
                {
                    utl::ISO8601parseDateTime(sISO8601String, aDateTime);
                }

                Color aColor = pAnnotation->getColor();

                aPDFGraphicAnnotations.emplace_back();

                auto& rPDFGraphicAnnotation = aPDFGraphicAnnotations.back();
                rPDFGraphicAnnotation.maRectangle = rRectangleHMM;
                rPDFGraphicAnnotation.maAuthor
                    = pAnnotation->getString(vcl::pdf::constDictionaryKeyTitle);
                rPDFGraphicAnnotation.maText
                    = pAnnotation->getString(vcl::pdf::constDictionaryKeyContents);
                rPDFGraphicAnnotation.maDateTime = aDateTime;
                rPDFGraphicAnnotation.meSubType = eSubtype;
                rPDFGraphicAnnotation.maColor = aColor;
                rPDFGraphicAnnotation.mnFlags = pAnnotation->getFlags();
                rPDFGraphicAnnotation.mnPdfiumIndex = nAnnotation;

                if (pAnnotation->hasKey(vcl::pdf::constDictionaryKey_InReplyTo))
                {
                    // PDF spec requires /IRT parent and child to live on the same page, so we
                    // only query the current page here. A malformed cross-page /IRT returns -1.
                    auto pParent = pAnnotation->getLinked(vcl::pdf::constDictionaryKey_InReplyTo);
                    if (pParent)
                        rPDFGraphicAnnotation.mnParentPdfiumIndex
                            = pPage->getAnnotationIndex(pParent);
                }

                if (pAnnotation->hasKey(vcl::pdf::constDictionaryKey_ReplyType))
                    rPDFGraphicAnnotation.maReplyType
                        = pAnnotation->getString(vcl::pdf::constDictionaryKey_ReplyType);
                if (pAnnotation->hasKey(vcl::pdf::constDictionaryKey_State))
                    rPDFGraphicAnnotation.maState
                        = pAnnotation->getString(vcl::pdf::constDictionaryKey_State);
                if (pAnnotation->hasKey(vcl::pdf::constDictionaryKey_StateModel))
                    rPDFGraphicAnnotation.maStateModel
                        = pAnnotation->getString(vcl::pdf::constDictionaryKey_StateModel);

                if (eSubtype == vcl::pdf::PDFAnnotationSubType::Polygon)
                {
                    auto const aVertices = pAnnotation->getVertices();
                    if (!aVertices.empty())
                    {
                        auto pMarker = std::make_shared<vcl::pdf::PDFAnnotationMarkerPolygon>();
                        rPDFGraphicAnnotation.mpMarker = pMarker;
                        for (auto const& rVertex : aVertices)
                        {
                            auto aPoint = convertFromPDFInternalToHMM(rVertex, aPageSize);
                            pMarker->maPolygon.append(aPoint);
                        }
                        pMarker->maPolygon.setClosed(true);
                        pMarker->mnWidth = convertPointToMm100(pAnnotation->getBorderWidth());
                        if (pAnnotation->hasKey(vcl::pdf::constDictionaryKeyInteriorColor))
                            pMarker->maFillColor = pAnnotation->getInteriorColor();
                    }
                }
                else if (eSubtype == vcl::pdf::PDFAnnotationSubType::Square)
                {
                    auto pMarker = std::make_shared<vcl::pdf::PDFAnnotationMarkerSquare>();
                    rPDFGraphicAnnotation.mpMarker = pMarker;
                    pMarker->mnWidth = convertPointToMm100(pAnnotation->getBorderWidth());
                    if (pAnnotation->hasKey(vcl::pdf::constDictionaryKeyInteriorColor))
                        pMarker->maFillColor = pAnnotation->getInteriorColor();
                }
                else if (eSubtype == vcl::pdf::PDFAnnotationSubType::Circle)
                {
                    auto pMarker = std::make_shared<vcl::pdf::PDFAnnotationMarkerCircle>();
                    rPDFGraphicAnnotation.mpMarker = pMarker;
                    pMarker->mnWidth = convertPointToMm100(pAnnotation->getBorderWidth());
                    if (pAnnotation->hasKey(vcl::pdf::constDictionaryKeyInteriorColor))
                        pMarker->maFillColor = pAnnotation->getInteriorColor();
                }
                else if (eSubtype == vcl::pdf::PDFAnnotationSubType::Ink)
                {
                    auto const aStrokesList = pAnnotation->getInkStrokes();
                    if (!aStrokesList.empty())
                    {
                        auto pMarker = std::make_shared<vcl::pdf::PDFAnnotationMarkerInk>();
                        rPDFGraphicAnnotation.mpMarker = pMarker;
                        for (auto const& rStrokes : aStrokesList)
                        {
                            basegfx::B2DPolygon aPolygon;
                            for (auto const& rVertex : rStrokes)
                            {
                                auto aPoint = convertFromPDFInternalToHMM(rVertex, aPageSize);
                                aPolygon.append(aPoint);
                            }
                            pMarker->maStrokes.push_back(aPolygon);
                        }
                        float fWidth = pAnnotation->getBorderWidth();
                        pMarker->mnWidth = convertPointToMm100(fWidth);
                        if (pAnnotation->hasKey(vcl::pdf::constDictionaryKeyInteriorColor))
                            pMarker->maFillColor = pAnnotation->getInteriorColor();
                    }
                }
                else if (eSubtype == vcl::pdf::PDFAnnotationSubType::Highlight)
                {
                    size_t nCount = pAnnotation->getAttachmentPointsCount();
                    if (nCount > 0)
                    {
                        auto pMarker = std::make_shared<vcl::pdf::PDFAnnotationMarkerHighlight>(
                            vcl::pdf::PDFTextMarkerType::Highlight);
                        rPDFGraphicAnnotation.mpMarker = pMarker;
                        for (size_t i = 0; i < nCount; ++i)
                        {
                            auto aAttachmentPoints = pAnnotation->getAttachmentPoints(i);
                            if (!aAttachmentPoints.empty())
                            {
                                basegfx::B2DPolygon aPolygon;
                                aPolygon.setClosed(true);

                                auto aPoint1
                                    = convertFromPDFInternalToHMM(aAttachmentPoints[0], aPageSize);
                                aPolygon.append(aPoint1);
                                auto aPoint2
                                    = convertFromPDFInternalToHMM(aAttachmentPoints[1], aPageSize);
                                aPolygon.append(aPoint2);
                                auto aPoint3
                                    = convertFromPDFInternalToHMM(aAttachmentPoints[3], aPageSize);
                                aPolygon.append(aPoint3);
                                auto aPoint4
                                    = convertFromPDFInternalToHMM(aAttachmentPoints[2], aPageSize);
                                aPolygon.append(aPoint4);

                                pMarker->maQuads.push_back(aPolygon);
                            }
                        }
                    }
                }
                else if (eSubtype == vcl::pdf::PDFAnnotationSubType::Line)
                {
                    auto const aLineGeometry = pAnnotation->getLineGeometry();
                    if (!aLineGeometry.empty())
                    {
                        auto pMarker = std::make_shared<vcl::pdf::PDFAnnotationMarkerLine>();
                        rPDFGraphicAnnotation.mpMarker = pMarker;

                        auto aPoint1 = convertFromPDFInternalToHMM(aLineGeometry[0], aPageSize);
                        pMarker->maLineStart = aPoint1;

                        auto aPoint2 = convertFromPDFInternalToHMM(aLineGeometry[1], aPageSize);
                        pMarker->maLineEnd = aPoint2;

                        float fWidth = pAnnotation->getBorderWidth();
                        pMarker->mnWidth = convertPointToMm100(fWidth);
                    }
                }
                else if (eSubtype == vcl::pdf::PDFAnnotationSubType::FreeText)
                {
                    auto pMarker = std::make_shared<vcl::pdf::PDFAnnotationMarkerFreeText>();
                    rPDFGraphicAnnotation.mpMarker = pMarker;
                    if (pAnnotation->hasKey(vcl::pdf::constDictionaryKey_DefaultStyle))
                    {
                        pMarker->maDefaultStyle
                            = pAnnotation->getString(vcl::pdf::constDictionaryKey_DefaultStyle);
                    }
                    if (pAnnotation->hasKey(vcl::pdf::constDictionaryKey_RichContent))
                    {
                        pMarker->maRichContent
                            = pAnnotation->getString(vcl::pdf::constDictionaryKey_RichContent);
                    }
                }
                else if (eSubtype == vcl::pdf::PDFAnnotationSubType::Stamp)
                {
                    auto pMarker = std::make_shared<vcl::pdf::PDFAnnotationMarkerStamp>();
                    rPDFGraphicAnnotation.mpMarker = pMarker;

                    auto nObjects = pAnnotation->getObjectCount();

                    for (int nIndex = 0; nIndex < nObjects; nIndex++)
                    {
                        auto pPageObject = pAnnotation->getObject(nIndex);
                        if (pPageObject->getType() == vcl::pdf::PDFPageObjectType::Image)
                        {
                            std::unique_ptr<vcl::pdf::PDFiumBitmap> pBitmap
                                = pPageObject->getImageBitmap();
                            if (!pBitmap)
                            {
                                continue;
                            }
                            pMarker->maBitmap = pBitmap->createBitmapFromBuffer();
                        }
                    }
                }
            }
        }
    }
    return aPDFGraphicAnnotations;
}

std::vector<std::pair<basegfx::B2DRectangle, OUString>>
findLinks(const std::unique_ptr<vcl::pdf::PDFiumPage>& pPage,
          const std::unique_ptr<vcl::pdf::PDFiumDocument>& pDocument, basegfx::B2DSize aPageSize)
{
    std::vector<std::pair<basegfx::B2DRectangle, OUString>> aResult;
    int nIndex = 0;
    std::unique_ptr<vcl::pdf::PDFiumLink> pLink;
    while ((pLink = pPage->enumerateLink(&nIndex, pDocument.get())))
    {
        if (!pLink->getURIPath().isEmpty())
        {
            basegfx::B2DRectangle rRectangle = pLink->getRectangle();
            basegfx::B2DRectangle rRectangleHMM(
                o3tl::convert(rRectangle.getMinX(), o3tl::Length::pt, o3tl::Length::twip),
                o3tl::convert(aPageSize.getHeight() - rRectangle.getMinY(), o3tl::Length::pt,
                              o3tl::Length::twip),
                o3tl::convert(rRectangle.getMaxX(), o3tl::Length::pt, o3tl::Length::twip),
                o3tl::convert(aPageSize.getHeight() - rRectangle.getMaxY(), o3tl::Length::pt,
                              o3tl::Length::twip));
            aResult.emplace_back(rRectangleHMM, pLink->getURIPath());
        }
    }
    return aResult;
}

} // end anonymous namespace

size_t
ImportPDFUnloaded(SvStream& rStream, std::vector<PDFGraphicResult>& rGraphics,
                  const css::uno::Reference<css::task::XInteractionHandler>& xInteractionHandler,
                  const OUString& rPassword, size_t nMaxPageCount)
{
    bool bEncrypted;

    // Save the original PDF stream for later use.
    BinaryDataContainer aDataContainer
        = vcl::pdf::createBinaryDataContainer(rStream, bEncrypted, xInteractionHandler, rPassword);
    if (aDataContainer.isEmpty())
        return 0;

    // Prepare the link with the PDF stream.
    auto pGfxLink = std::make_shared<GfxLink>(aDataContainer, GfxLinkType::NativePdf);

    auto pPdfium = vcl::pdf::PDFiumLibrary::get();
    if (!pPdfium)
    {
        return 0;
    }

    // Load the buffer using pdfium.
    auto pPdfDocument
        = pPdfium->openDocument(pGfxLink->GetData(), pGfxLink->GetDataSize(), OString());

    if (!pPdfDocument)
        return 0;

    const int nPageCount = pPdfDocument->getPageCount();
    if (nPageCount <= 0)
        return 0;

    if (o3tl::make_unsigned(nPageCount) > nMaxPageCount)
    {
        SAL_WARN("vcl.filter", "ImportPDF: " << nPageCount << " pages are too many");
        return 0;
    }

    // A page pdfium cannot read still gets an entry, so the result keeps one page per page the
    // pdf declares and every entry knows its own page number. Such a page takes the size of the
    // last page that did come through, starting at A4 in 1/100 mm.
    Size aLastGoodSize(21000, 29700);

    for (int nPageIndex = 0; nPageIndex < nPageCount; ++nPageIndex)
    {
        // Returned unit is points
        basegfx::B2DSize aPageSize = pPdfDocument->getPageSize(nPageIndex);

        std::unique_ptr<vcl::pdf::PDFiumPage> pPage;
        if (aPageSize.getWidth() > 0.0 && aPageSize.getHeight() > 0.0)
            pPage = pPdfDocument->openPage(nPageIndex);

        if (!pPage)
        {
            SAL_WARN("vcl.filter",
                     "ImportPDF: page " << nPageIndex << " is unreadable, importing it blank");
            rGraphics.emplace_back(Graphic(pGfxLink, nPageIndex), aLastGoodSize,
                                   std::vector<PDFGraphicAnnotation>(),
                                   std::vector<std::pair<basegfx::B2DRectangle, OUString>>());
            continue;
        }

        tools::Long nPageWidth = std::round(convertPointToMm100(aPageSize.getWidth()));
        tools::Long nPageHeight = std::round(convertPointToMm100(aPageSize.getHeight()));
        aLastGoodSize = Size(nPageWidth, nPageHeight);

        // Create the Graphic with the VectorGraphicDataPtr and link the original PDF stream.
        // We swap out this Graphic as soon as possible, and a later swap in
        // actually renders the correct Bitmap on demand.
        Graphic aGraphic(pGfxLink, nPageIndex);

        std::vector<PDFGraphicAnnotation> aPDFGraphicAnnotations
            = findAnnotations(pPage, aPageSize);

        std::vector<std::pair<basegfx::B2DRectangle, OUString>> aPDFLinksInfo
            = findLinks(pPage, pPdfDocument, aPageSize);

        rGraphics.emplace_back(std::move(aGraphic), aLastGoodSize, aPDFGraphicAnnotations,
                               aPDFLinksInfo);
    }

    return rGraphics.size();
}

size_t
ImportPDFUnloaded(const OUString& rURL, std::vector<PDFGraphicResult>& rGraphics,
                  const css::uno::Reference<css::task::XInteractionHandler>& xInteractionHandler,
                  const OUString& rPassword)
{
    std::unique_ptr<SvStream> xStream(
        ::utl::UcbStreamHelper::CreateStream(rURL, StreamMode::READ | StreamMode::SHARE_DENYNONE));
    return ImportPDFUnloaded(*xStream, rGraphics, xInteractionHandler, rPassword);
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
