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

#include "slidedecktest.hxx"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <memory>
#include <set>
#include <string>
#include <vector>

#if defined LINUX
#include <sys/resource.h>
#endif

#include <com/sun/star/awt/Point.hpp>
#include <com/sun/star/awt/Size.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/drawing/XDrawPages.hpp>
#include <com/sun/star/drawing/XDrawPagesSupplier.hpp>
#include <com/sun/star/drawing/XMasterPageTarget.hpp>
#include <com/sun/star/drawing/XMasterPagesSupplier.hpp>
#include <com/sun/star/drawing/XShapes.hpp>
#include <com/sun/star/frame/XStorable.hpp>
#include <com/sun/star/graphic/XGraphic.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/text/XText.hpp>
#include <comphelper/propertyvalue.hxx>
#include <osl/file.hxx>
#include <unotools/tempfile.hxx>
#include <vcl/BitmapWriteAccess.hxx>
#include <vcl/bitmap.hxx>
#include <vcl/graph.hxx>

#include <SlideContentHash.hxx>
#include <SlideLinkManager.hxx>
#include <SlideSectionManager.hxx>
#include <drawdoc.hxx>
#include <sdpage.hxx>
#include <unomodel.hxx>

using namespace css;
using namespace ::cpo;

namespace
{
/// The time the links record for the first read of a source, and for a later read of it.
constexpr OString gFirstTime = "2026-11-01T09:00:00Z"_ostr;
constexpr OUString gLaterTime = u"2026-11-02T09:00:00Z"_ustr;

/// What a generated presentation holds.
struct DeckOptions
{
    sal_Int32 mnSlides = 1;
    /// The text boxes on each slide, each with a fill colour of its own.
    sal_Int32 mnTextBoxes = 8;
    /// The master pages the slides use in turn.
    sal_Int32 mnMasters = 1;
    /// The sections the slides are split into, in equal runs. Zero for no section.
    sal_Int32 mnSections = 0;
    /// Whether each slide holds an image of its own, of about 1.4 MB when written.
    bool mbImages = false;
};

/// One source presentation of a refresh, and what happens to it between the insert and the
/// refresh.
struct SourcePlan
{
    DeckOptions maDeck;
    /// The slides of the source the target document links, in source order.
    std::vector<sal_Int32> maLinked;
    /// The slides of the source that are revised after they were linked.
    std::vector<sal_Int32> maRevised;
    /// Whether a revised slide takes a new image. It takes a new text otherwise.
    bool mbReviseImage = false;
    /// Whether the first master page of the source is revised after the slides were linked.
    bool mbReviseFirstMaster = false;
};

/// The files of one source a refresh reads from.
struct StagedSource
{
    OUString maName;
    /// Holds every linked slide as the source wrote them first.
    OUString maFirstUrl;
    /// Holds every linked slide after the source was revised.
    OUString maAllUrl;
    /// Holds what an update of the revised slides reads: the linked slides the revision changed
    /// in what they hold of their own, and one linked slide on the revised master page when none
    /// of those uses it. Empty when the revision changed no linked slide.
    OUString maChangedUrl;
    sal_Int32 mnLinked = 0;
    sal_Int32 mnChanged = 0;
};

/// The time a run of exports took and the size of the files they wrote.
struct ExportTotal
{
    double mfMilliseconds = 0;
    sal_uInt64 mnBytes = 0;
};

/// The exports the sources of one refresh made, summed over the sources.
struct ExportTotals
{
    /// Every linked slide, before the sources were revised.
    ExportTotal maFirst;
    /// Every linked slide, after the sources were revised.
    ExportTotal maAll;
    /// Only the linked slides the revision changed.
    ExportTotal maChanged;
    /// The time the revised sources took to report the content hashes of their slides, which an
    /// update asks every source for before it reads any slide.
    double mfHashMilliseconds = 0;
};

template <typename Function> double timeMilliseconds(Function&& rFunction)
{
    const auto aStart = std::chrono::steady_clock::now();
    rFunction();
    const std::chrono::duration<double, std::milli> aElapsed
        = std::chrono::steady_clock::now() - aStart;
    return aElapsed.count();
}

/// nCount at the scale SLIDE_LINK_BENCHMARK_SCALE asks for, a percentage, and at least one. The
/// scale is 5 when nothing is asked for, which makes each case small enough to run with the other
/// tests. A measurement asks for 100.
sal_Int32 scaled(sal_Int32 nCount)
{
    const char* pScale = std::getenv("SLIDE_LINK_BENCHMARK_SCALE");
    const sal_Int32 nScale = pScale ? std::atoi(pScale) : 5;
    return std::max<sal_Int32>(1, nCount * std::max<sal_Int32>(1, nScale) / 100);
}

/// Whether the variant pVariant of a refresh is measured: both are, unless
/// SLIDE_LINK_BENCHMARK_VARIANT names one of them.
bool isVariantWanted(const char* pVariant)
{
    const char* pWanted = std::getenv("SLIDE_LINK_BENCHMARK_VARIANT");
    return !pWanted || !*pWanted || std::string(pWanted) == pVariant;
}

std::vector<sal_Int32> makeRange(sal_Int32 nFirst, sal_Int32 nCount, sal_Int32 nStep = 1)
{
    std::vector<sal_Int32> aRange;
    for (sal_Int32 i = 0; i < nCount; ++i)
        aRange.push_back(nFirst + i * nStep);
    return aRange;
}

sal_uInt64 getFileSize(const OUString& rUrl)
{
    osl::DirectoryItem aItem;
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None, osl::DirectoryItem::get(rUrl, aItem));
    osl::FileStatus aStatus(osl_FileStatus_Mask_FileSize);
    CPPUNIT_ASSERT_EQUAL(osl::FileBase::E_None, aItem.getFileStatus(aStatus));
    return aStatus.getFileSize();
}

/// An image of noise, which no compression makes smaller, so that a written presentation grows
/// by the full size of each image.
Graphic makeNoiseImage(sal_uInt32 nSeed)
{
    Bitmap aBitmap(Size(800, 600), vcl::PixelFormat::N24_BPP);
    {
        BitmapScopedWriteAccess pAccess(aBitmap);
        for (tools::Long nY = 0; nY < 600; ++nY)
        {
            for (tools::Long nX = 0; nX < 800; ++nX)
            {
                nSeed = nSeed * 1664525 + 1013904223;
                pAccess->SetPixel(nY, nX,
                                  BitmapColor(static_cast<sal_uInt8>(nSeed >> 24),
                                              static_cast<sal_uInt8>(nSeed >> 16),
                                              static_cast<sal_uInt8>(nSeed >> 8)));
            }
        }
    }
    return Graphic(aBitmap);
}

void addImage(const uno::Reference<lang::XMultiServiceFactory>& xFactory,
              const uno::Reference<drawing::XShapes>& xShapes, sal_uInt32 nSeed)
{
    uno::Reference<drawing::XShape> xShape(
        xFactory->createInstance(u"com.sun.star.drawing.GraphicObjectShape"_ustr),
        uno::UNO_QUERY_THROW);
    xShapes->add(xShape);
    xShape->setPosition(awt::Point(14000, 8000));
    xShape->setSize(awt::Size(8000, 6000));
    uno::Reference<beans::XPropertySet>(xShape, uno::UNO_QUERY_THROW)
        ->setPropertyValue(u"Graphic"_ustr, uno::Any(makeNoiseImage(nSeed).GetXGraphic()));
}

/** Measures the engine side of slide links: writing the slides out of a source, inserting them
    as links, and refreshing them.

    Each test is one case and reports its numbers as lines of the form
    "SLIDE_LINK_BENCHMARK,<case>,<metric>,<value>" on standard error, and appends the same lines
    to the file SLIDE_LINK_BENCHMARK_OUTPUT names. The presentations are generated, so a case
    needs no test document.

    A refresh of slide links is measured in two variants. The variant "all" reads a file that
    holds every linked slide of the source. The variant "changed" reads a file that holds only
    the slides the source changed, and skips a source that changed none. Both replace only the
    changed slides, since a refresh leaves a slide whose source slide kept its content hash, so
    the two differ by the size of the file that is written and read.
*/
class SlideLinkBenchmark : public SlideDeckTest
{
protected:
    void report(std::string_view aMetric, double fValue);
    void reportPeakMemory();

    /// How many of the identifiers rBefore no slide of the loaded presentation holds now.
    sal_Int32 countIdsGone(const std::vector<OUString>& rBefore);

    SdXImpressDocument& createDeck(const DeckOptions& rOptions);
    void reviseText(sal_Int32 nSlide);
    void reviseImage(sal_Int32 nSlide);
    void reviseFirstMaster();

    /// Writes the slides rPages of the loaded presentation to a new file, and adds the time
    /// that took and the size of the file to rTotal. No page at all writes every slide.
    OUString exportSlides(const std::vector<sal_Int32>& rPages, ExportTotal& rTotal);
    void reportExport(std::string_view aMetric, const ExportTotal& rTotal);
    /// The time the document takes to read the file at rUrl, without doing anything with it.
    double measureRead(SdDrawDocument& rDoc, const OUString& rUrl);

    StagedSource stageSource(const SourcePlan& rPlan, sal_Int32 nSource, ExportTotals& rTotals);
    void refreshSlideLinks(const OUString& rTargetUrl, const std::vector<StagedSource>& rSources,
                           bool bOnlyChanged);
    void runSlideRefresh(std::string_view aCase, const std::vector<SourcePlan>& rPlans);
    void runInsert(std::string_view aCase, const DeckOptions& rDeck, sal_Int32 nInserted);
    void runUnitRefresh(std::string_view aCase, bool bPresentation);

    std::string maCase;
};

void SlideLinkBenchmark::report(std::string_view aMetric, double fValue)
{
    const std::string aLine = "SLIDE_LINK_BENCHMARK," + maCase + "," + std::string(aMetric) + ","
                              + std::to_string(fValue);
    std::cerr << aLine << std::endl;
    if (const char* pOutput = std::getenv("SLIDE_LINK_BENCHMARK_OUTPUT"))
        std::ofstream(pOutput, std::ios::app) << aLine << std::endl;
}

void SlideLinkBenchmark::reportPeakMemory()
{
#if defined LINUX
    // The peak covers the whole process from its start, so it describes one case only when that
    // case runs in a process of its own.
    rusage aUsage;
    if (getrusage(RUSAGE_SELF, &aUsage) == 0)
        report("peak_memory_kilobytes", aUsage.ru_maxrss);
#endif
}

sal_Int32 SlideLinkBenchmark::countIdsGone(const std::vector<OUString>& rBefore)
{
    const std::vector<OUString> aNow = getSlideIds();
    return std::count_if(rBefore.begin(), rBefore.end(), [&aNow](const OUString& rId)
                         { return std::find(aNow.begin(), aNow.end(), rId) == aNow.end(); });
}

SdXImpressDocument& SlideLinkBenchmark::createDeck(const DeckOptions& rOptions)
{
    SdXImpressDocument& rDocument = newPresentation();
    uno::Reference<lang::XMultiServiceFactory> xFactory(mxComponent, uno::UNO_QUERY_THROW);

    // Each master page holds a shape of its own, so that a design is more than its styles.
    uno::Reference<drawing::XDrawPages> xMasters = getMasters();
    while (xMasters->getCount() < rOptions.mnMasters)
        xMasters->insertNewByIndex(xMasters->getCount() - 1);
    for (sal_Int32 nMaster = 0; nMaster < rOptions.mnMasters; ++nMaster)
        addTextBox(getPage(xMasters, nMaster), awt::Point(500, 14500), awt::Size(6000, 1000),
                   "Design " + OUString::number(nMaster + 1), 0x1F4E79 + nMaster * 0x030507);

    uno::Reference<drawing::XDrawPages> xSlides = getSlides();
    while (xSlides->getCount() < rOptions.mnSlides)
        xSlides->insertNewByIndex(xSlides->getCount() - 1);
    for (sal_Int32 nSlide = 0; nSlide < rOptions.mnSlides; ++nSlide)
    {
        const uno::Reference<drawing::XDrawPage> xSlide = getPage(xSlides, nSlide);
        uno::Reference<drawing::XMasterPageTarget>(xSlide, uno::UNO_QUERY_THROW)
            ->setMasterPage(getPage(xMasters, nSlide % rOptions.mnMasters));

        if (rOptions.mbImages)
            addImage(xFactory, uno::Reference<drawing::XShapes>(xSlide, uno::UNO_QUERY_THROW),
                     nSlide + 1);
        for (sal_Int32 nBox = 0; nBox < rOptions.mnTextBoxes; ++nBox)
        {
            addTextBox(xSlide, awt::Point(1000 + (nBox % 4) * 6500, 1500 + (nBox / 4) * 3200),
                       awt::Size(6000, 2800),
                       "Slide " + OUString::number(nSlide + 1) + ", box "
                           + OUString::number(nBox + 1),
                       (nSlide * 0x010203 + nBox * 0x1A2B3C) & 0xFFFFFF);
        }
    }

    sd::SlideSectionManager& rSections = rDocument.GetDoc()->GetSectionManager();
    for (sal_Int32 nSection = 0; nSection < rOptions.mnSections; ++nSection)
        rSections.AddSection(nSection * (rOptions.mnSlides / rOptions.mnSections),
                             "Section " + OUString::number(nSection + 1));

    return rDocument;
}

void SlideLinkBenchmark::reviseText(sal_Int32 nSlide)
{
    setBoxText(getPage(getSlides(), nSlide), "Slide " + OUString::number(nSlide + 1) + ", revised");
}

void SlideLinkBenchmark::reviseImage(sal_Int32 nSlide)
{
    uno::Reference<beans::XPropertySet>(
        findLastShape(getPage(getSlides(), nSlide), u"com.sun.star.drawing.GraphicObjectShape"),
        uno::UNO_QUERY_THROW)
        ->setPropertyValue(u"Graphic"_ustr,
                           uno::Any(makeNoiseImage(nSlide + 100000).GetXGraphic()));
}

void SlideLinkBenchmark::reviseFirstMaster()
{
    setBoxText(getPage(getMasters(), 0), u"Design 1, revised"_ustr);
}

OUString SlideLinkBenchmark::exportSlides(const std::vector<sal_Int32>& rPages, ExportTotal& rTotal)
{
    // A slide holds the hash of what it held when the presentation was last written, so the
    // source is saved first. That save is no part of the time the export takes.
    storePresentation(newFile());
    const OUString aUrl = newFile();
    SdXImpressDocument& rDocument = getDocument();
    rTotal.mfMilliseconds
        += timeMilliseconds([&] { CPPUNIT_ASSERT(rDocument.exportPages(rPages, aUrl)); });
    rTotal.mnBytes += getFileSize(aUrl);
    return aUrl;
}

void SlideLinkBenchmark::reportExport(std::string_view aMetric, const ExportTotal& rTotal)
{
    report(std::string(aMetric) + "_milliseconds", rTotal.mfMilliseconds);
    report(std::string(aMetric) + "_bytes", rTotal.mnBytes);
}

double SlideLinkBenchmark::measureRead(SdDrawDocument& rDoc, const OUString& rUrl)
{
    return timeMilliseconds(
        [&]
        {
            CPPUNIT_ASSERT(rDoc.OpenBookmarkDoc(rUrl, /*bNoDialogs=*/true));
            rDoc.CloseBookmarkDoc();
        });
}

StagedSource SlideLinkBenchmark::stageSource(const SourcePlan& rPlan, sal_Int32 nSource,
                                             ExportTotals& rTotals)
{
    StagedSource aStaged;
    aStaged.maName = "Source " + OUString::number(nSource + 1) + ".odp";
    aStaged.mnLinked = rPlan.maLinked.size();

    createDeck(rPlan.maDeck);
    aStaged.maFirstUrl = exportSlides(rPlan.maLinked, rTotals.maFirst);

    std::set<sal_Int32> aChanged(rPlan.maRevised.begin(), rPlan.maRevised.end());
    for (sal_Int32 nSlide : rPlan.maRevised)
    {
        if (rPlan.mbReviseImage)
            reviseImage(nSlide);
        else
            reviseText(nSlide);
    }
    if (rPlan.mbReviseFirstMaster)
    {
        reviseFirstMaster();
        // The slides take the master pages in turn, so every slide at a multiple of the number of
        // master pages uses the first one.
        for (sal_Int32 nSlide = 0; nSlide < rPlan.maDeck.mnSlides; nSlide += rPlan.maDeck.mnMasters)
            aChanged.insert(nSlide);
    }

    std::vector<sal_Int32> aChangedLinked;
    for (sal_Int32 nSlide : rPlan.maLinked)
        if (aChanged.contains(nSlide))
            aChangedLinked.push_back(nSlide);
    aStaged.mnChanged = aChangedLinked.size();

    // A slide on the revised master page takes the revision with its master page, so one of them
    // is enough, and none when a slide revised of its own uses that master page already.
    const auto isOnFirstMaster
        = [&rPlan](sal_Int32 nSlide) { return nSlide % rPlan.maDeck.mnMasters == 0; };
    std::vector<sal_Int32> aWritten;
    for (sal_Int32 nSlide : rPlan.maLinked)
        if (std::ranges::find(rPlan.maRevised, nSlide) != rPlan.maRevised.end())
            aWritten.push_back(nSlide);
    if (rPlan.mbReviseFirstMaster && std::ranges::none_of(aWritten, isOnFirstMaster))
    {
        const auto itFirst = std::ranges::find_if(rPlan.maLinked, isOnFirstMaster);
        if (itFirst != rPlan.maLinked.end())
            aWritten.insert(std::ranges::upper_bound(aWritten, *itFirst), *itFirst);
    }

    rTotals.mfHashMilliseconds
        += timeMilliseconds([this] { sd::ComputeSlideContentHashes(*getDocument().GetDoc()); });
    aStaged.maAllUrl = exportSlides(rPlan.maLinked, rTotals.maAll);
    if (!aWritten.empty())
        aStaged.maChangedUrl = exportSlides(aWritten, rTotals.maChanged);
    return aStaged;
}

void SlideLinkBenchmark::refreshSlideLinks(const OUString& rTargetUrl,
                                           const std::vector<StagedSource>& rSources,
                                           bool bOnlyChanged)
{
    const std::string aVariant = bOnlyChanged ? "changed" : "all";
    if (!isVariantWanted(aVariant.c_str()))
        return;

    SdXImpressDocument& rTarget = loadPresentation(rTargetUrl);
    SdDrawDocument& rDoc = *rTarget.GetDoc();
    const std::vector<OUString> aIdsBefore = getSlideIds();

    double fReadMilliseconds = 0;
    double fRefreshMilliseconds = 0;
    sal_Int32 nReplaced = 0;
    sal_Int32 nSourcesRead = 0;
    for (const StagedSource& rSource : rSources)
    {
        const OUString& rUrl = bOnlyChanged ? rSource.maChangedUrl : rSource.maAllUrl;
        if (rUrl.isEmpty())
            continue;

        ++nSourcesRead;
        fReadMilliseconds += measureRead(rDoc, rUrl);
        fRefreshMilliseconds += timeMilliseconds(
            [&]
            {
                // A slide whose source slide did not change is left as it is, whichever file
                // is read.
                const sal_Int32 nCount
                    = rTarget.refreshSlideLinks(rSource.maName, rUrl, gLaterTime);
                CPPUNIT_ASSERT_EQUAL(rSource.mnChanged, nCount);
                nReplaced += nCount;
            });
    }

    report("refresh_" + aVariant + "_sources_read", nSourcesRead);
    report("refresh_" + aVariant + "_read_file_milliseconds", fReadMilliseconds);
    report("refresh_" + aVariant + "_milliseconds", fRefreshMilliseconds);
    report("refresh_" + aVariant + "_slides_replaced", nReplaced);
    report("refresh_" + aVariant + "_identifiers_changed", countIdsGone(aIdsBefore));
}

void SlideLinkBenchmark::runSlideRefresh(std::string_view aCase,
                                         const std::vector<SourcePlan>& rPlans)
{
    maCase = aCase;

    std::vector<StagedSource> aSources;
    ExportTotals aExports;
    sal_Int32 nSourceSlides = 0;
    sal_Int32 nLinked = 0;
    sal_Int32 nChanged = 0;
    for (size_t nSource = 0; nSource < rPlans.size(); ++nSource)
    {
        aSources.push_back(stageSource(rPlans[nSource], nSource, aExports));
        nSourceSlides += rPlans[nSource].maDeck.mnSlides;
        nLinked += aSources.back().mnLinked;
        nChanged += aSources.back().mnChanged;
    }
    report("sources", rPlans.size());
    report("source_slides", nSourceSlides);
    report("linked_slides", nLinked);
    report("changed_linked_slides", nChanged);
    reportExport("export_first", aExports.maFirst);
    reportExport("export_all", aExports.maAll);
    reportExport("export_changed", aExports.maChanged);
    report("source_hashes_milliseconds", aExports.mfHashMilliseconds);

    // The target links the slides of every source and is saved, so that each variant of the
    // refresh starts from the same document, read from its file.
    SdXImpressDocument& rTarget = newPresentation();
    double fInsertMilliseconds = 0;
    for (const StagedSource& rSource : aSources)
    {
        const OString aOptions = "{\"link\":true,\"source\":\""
                                 + OUStringToOString(rSource.maName, RTL_TEXTENCODING_UTF8)
                                 + "\",\"lastModifiedTime\":\"" + gFirstTime + "\"}";
        fInsertMilliseconds += timeMilliseconds(
            [&] { CPPUNIT_ASSERT(rTarget.insertPagesFromFile(rSource.maFirstUrl, aOptions)); });
    }
    report("insert_milliseconds", fInsertMilliseconds);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(nLinked),
                         rTarget.GetDoc()->GetSlideLinkManager().GetLinks().size());
    const OUString aTargetUrl = newFile();
    storePresentation(aTargetUrl);

    refreshSlideLinks(aTargetUrl, aSources, /*bOnlyChanged=*/false);
    refreshSlideLinks(aTargetUrl, aSources, /*bOnlyChanged=*/true);
    reportPeakMemory();
}

void SlideLinkBenchmark::runInsert(std::string_view aCase, const DeckOptions& rDeck,
                                   sal_Int32 nInserted)
{
    maCase = aCase;
    createDeck(rDeck);
    report("source_slides", rDeck.mnSlides);
    report("inserted_slides", nInserted);
    ExportTotal aExport;
    const OUString aStagedUrl = exportSlides(makeRange(0, nInserted), aExport);
    reportExport("export", aExport);

    SdXImpressDocument& rTarget = newPresentation();
    report("read_file_milliseconds", measureRead(*rTarget.GetDoc(), aStagedUrl));
    report("insert_milliseconds",
           timeMilliseconds(
               [&]
               {
                   CPPUNIT_ASSERT(rTarget.insertPagesFromFile(
                       aStagedUrl, "{\"link\":true,\"source\":\"Source.odp\","
                                   "\"lastModifiedTime\":\""
                                       + gFirstTime + "\"}"));
               }));
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(nInserted),
                         rTarget.GetDoc()->GetSlideLinkManager().GetLinks().size());
    reportPeakMemory();
}

void SlideLinkBenchmark::runUnitRefresh(std::string_view aCase, bool bPresentation)
{
    maCase = aCase;

    // The source holds three sections. A section link takes the middle one.
    DeckOptions aDeck;
    aDeck.mnSections = 3;
    const sal_Int32 nSectionSlides = scaled(bPresentation ? 34 : 20);
    aDeck.mnSlides = nSectionSlides * aDeck.mnSections;
    SdXImpressDocument& rSource = createDeck(aDeck);
    const sd::SlideSection aSection = rSource.GetDoc()->GetSectionManager().GetSection(1);
    report("source_slides", aDeck.mnSlides);

    ExportTotal aFirstExport;
    const OUString aFirstUrl = exportSlides(
        bPresentation ? std::vector<sal_Int32>() : makeRange(nSectionSlides, nSectionSlides),
        aFirstExport);
    reportExport("export_first", aFirstExport);

    // One slide of the middle section is revised. For a section link one slide is added to the
    // section and one is taken out of it as well.
    reviseText(nSectionSlides + nSectionSlides / 4);
    sal_Int32 nChanged = 1;
    if (!bPresentation && nSectionSlides > 2)
    {
        nChanged = 3;
        uno::Reference<drawing::XDrawPages> xSlides = getSlides();
        xSlides->insertNewByIndex(nSectionSlides + nSectionSlides / 2);
        xSlides->remove(getPage(xSlides, nSectionSlides + 1));
    }
    // A unit that is no slide is found in the file by its identifier among the sections of the
    // whole presentation, so the source writes out every slide it holds.
    ExportTotal aAllExport;
    const OUString aAllUrl = exportSlides({}, aAllExport);
    reportExport("export_all", aAllExport);

    SdXImpressDocument& rTarget = newPresentation();
    OString aOptions = "{\"link\":true,\"source\":\"Source.odp\","
                       "\"lastModifiedTime\":\""
                       + gFirstTime + "\",";
    if (bPresentation)
        aOptions += "\"as\":\"presentation\",\"sourceName\":\"Source.odp\"}";
    else
        aOptions += "\"as\":\"section\",\"sourceId\":\""
                    + OUStringToOString(aSection.maId, RTL_TEXTENCODING_UTF8)
                    + "\",\"sourceName\":\""
                    + OUStringToOString(aSection.maName, RTL_TEXTENCODING_UTF8) + "\"}";
    report("insert_milliseconds",
           timeMilliseconds([&]
                            { CPPUNIT_ASSERT(rTarget.insertPagesFromFile(aFirstUrl, aOptions)); }));
    const sal_Int32 nLinked = rTarget.GetDoc()->GetSdPageCount(PageKind::Standard) - 1;
    report("linked_slides", nLinked);
    report("changed_linked_slides", nChanged);
    const OUString aTargetUrl = newFile();
    storePresentation(aTargetUrl);

    SdXImpressDocument& rLoaded = loadPresentation(aTargetUrl);
    SdDrawDocument& rDoc = *rLoaded.GetDoc();
    const sd::SlideLinkKind eKind
        = bPresentation ? sd::SlideLinkKind::Presentation : sd::SlideLinkKind::Section;
    const std::vector<sd::SlideLinkRecord> aLinks = rDoc.GetSlideLinkManager().GetLinks();
    CPPUNIT_ASSERT(std::any_of(aLinks.begin(), aLinks.end(),
                               [eKind](const sd::SlideLinkRecord& rLink)
                               { return rLink.meKind == eKind; }));
    const std::vector<OUString> aIdsBefore = getSlideIds();

    report("refresh_all_read_file_milliseconds", measureRead(rDoc, aAllUrl));
    sal_Int32 nReplaced = 0;
    report(
        "refresh_all_milliseconds",
        timeMilliseconds(
            [&]
            { nReplaced = rLoaded.refreshSlideLinks(u"Source.odp"_ustr, aAllUrl, gLaterTime); }));
    CPPUNIT_ASSERT(nReplaced > 0);
    report("refresh_all_slides_replaced", nReplaced);
    report("refresh_all_identifiers_changed", countIdsGone(aIdsBefore));
    reportPeakMemory();
}

/// A plan for one source of nSlides slides that are all linked, of which rRevised are revised.
SourcePlan makePlan(sal_Int32 nSlides, std::vector<sal_Int32> aRevised)
{
    SourcePlan aPlan;
    aPlan.maDeck.mnSlides = nSlides;
    aPlan.maLinked = makeRange(0, nSlides);
    aPlan.maRevised = std::move(aRevised);
    return aPlan;
}

// A big source of which every slide is linked and one slide changed.
CPPUNIT_TEST_FIXTURE(SlideLinkBenchmark, testRefreshBigSourceOneSlideChanged)
{
    const sal_Int32 nSlides = scaled(200);
    runSlideRefresh("refresh_big_source_one_changed", { makePlan(nSlides, { nSlides / 2 }) });
}

// A presentation made of the slides of ten sources, of which three changed a slide or two.
CPPUNIT_TEST_FIXTURE(SlideLinkBenchmark, testRefreshManySourcesFewSlidesChanged)
{
    const sal_Int32 nSlides = scaled(40);
    std::vector<SourcePlan> aPlans;
    for (sal_Int32 nSource = 0; nSource < 10; ++nSource)
    {
        SourcePlan aPlan;
        aPlan.maDeck.mnSlides = nSlides;
        // Half of each source is linked: every second slide.
        aPlan.maLinked = makeRange(0, (nSlides + 1) / 2, 2);
        if (nSource == 1 || nSource == 8)
            aPlan.maRevised = { 0 };
        else if (nSource == 4)
            aPlan.maRevised = { 0, 2 * ((nSlides - 1) / 2) };
        aPlans.push_back(aPlan);
    }
    runSlideRefresh("refresh_many_sources_few_changed", aPlans);
}

// A source that was saved again and changed nothing.
CPPUNIT_TEST_FIXTURE(SlideLinkBenchmark, testRefreshNothingChanged)
{
    runSlideRefresh("refresh_nothing_changed", { makePlan(scaled(200), {}) });
}

// A source of which every linked slide changed, where knowing the changed slides gains nothing.
CPPUNIT_TEST_FIXTURE(SlideLinkBenchmark, testRefreshEverySlideChanged)
{
    const sal_Int32 nSlides = scaled(200);
    runSlideRefresh("refresh_every_slide_changed", { makePlan(nSlides, makeRange(0, nSlides)) });
}

// A source with four master pages of which one changed, so a quarter of the slides changed.
CPPUNIT_TEST_FIXTURE(SlideLinkBenchmark, testRefreshMasterPageChanged)
{
    SourcePlan aPlan = makePlan(scaled(200), {});
    aPlan.maDeck.mnMasters = 4;
    aPlan.mbReviseFirstMaster = true;
    runSlideRefresh("refresh_master_page_changed", { aPlan });
}

// A source with an image on every slide, of which one slide took a new image.
CPPUNIT_TEST_FIXTURE(SlideLinkBenchmark, testRefreshOneImageReplaced)
{
    const sal_Int32 nSlides = scaled(40);
    SourcePlan aPlan = makePlan(nSlides, { nSlides / 2 });
    aPlan.maDeck.mbImages = true;
    aPlan.mbReviseImage = true;
    runSlideRefresh("refresh_one_image_replaced", { aPlan });
}

// Twenty changed slides that stand apart from each other, every tenth slide of the source.
CPPUNIT_TEST_FIXTURE(SlideLinkBenchmark, testRefreshScatteredSlidesChanged)
{
    const sal_Int32 nSlides = scaled(200);
    runSlideRefresh("refresh_scattered_changed",
                    { makePlan(nSlides, makeRange(0, (nSlides + 9) / 10, 10)) });
}

// Twenty changed slides that stand next to each other, to compare with the scattered ones.
CPPUNIT_TEST_FIXTURE(SlideLinkBenchmark, testRefreshConsecutiveSlidesChanged)
{
    const sal_Int32 nSlides = scaled(200);
    runSlideRefresh("refresh_consecutive_changed",
                    { makePlan(nSlides, makeRange(0, (nSlides + 9) / 10)) });
}

// A source of which half the slides are linked and only a slide that is not linked changed.
CPPUNIT_TEST_FIXTURE(SlideLinkBenchmark, testRefreshOnlyUnlinkedSlideChanged)
{
    const sal_Int32 nSlides = scaled(200);
    SourcePlan aPlan = makePlan(nSlides, {});
    aPlan.maLinked = makeRange(0, (nSlides + 1) / 2, 2);
    if (nSlides > 1)
        aPlan.maRevised = { 1 };
    runSlideRefresh("refresh_only_unlinked_changed", { aPlan });
}

// A linked section whose source section had one slide revised, one added and one removed.
CPPUNIT_TEST_FIXTURE(SlideLinkBenchmark, testRefreshSection)
{
    runUnitRefresh("refresh_section", /*bPresentation=*/false);
}

// A presentation linked as a whole, of which one slide changed.
CPPUNIT_TEST_FIXTURE(SlideLinkBenchmark, testRefreshPresentation)
{
    runUnitRefresh("refresh_presentation", /*bPresentation=*/true);
}

// The time the content hashes of every slide take: of the presentation SLIDE_LINK_BENCHMARK_SOURCE
// names, or of a generated one of 200 slides when it names none.
CPPUNIT_TEST_FIXTURE(SlideLinkBenchmark, testContentHashes)
{
    maCase = "content_hashes";
    const char* pSource = std::getenv("SLIDE_LINK_BENCHMARK_SOURCE");
    if (pSource && *pSource)
    {
        OUString aUrl;
        osl::FileBase::getFileURLFromSystemPath(OUString::fromUtf8(pSource), aUrl);
        report("load_milliseconds", timeMilliseconds([&] { loadPresentation(aUrl); }));
    }
    else
    {
        DeckOptions aDeck;
        aDeck.mnSlides = scaled(200);
        createDeck(aDeck);
    }

    SdDrawDocument& rDoc = *getDocument().GetDoc();
    report("slides", rDoc.GetSdPageCount(PageKind::Standard));
    std::vector<OUString> aHashes;
    const auto computeHashes = [&rDoc]
    {
        std::vector<OUString> aComputed;
        for (const sd::SlideContentHash& rSlide : sd::ComputeSlideContentHashes(rDoc))
            aComputed.push_back(rSlide.maHash);
        return aComputed;
    };
    ExportTotal aExport;
    report("first_milliseconds", timeMilliseconds([&] { aHashes = computeHashes(); }));
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(rDoc.GetSdPageCount(PageKind::Standard)),
                         aHashes.size());
    const std::vector<OUString> aFirstHashes = aHashes;
    report("second_milliseconds", timeMilliseconds([&] { aHashes = computeHashes(); }));
    // The document did not change in between, so every slide reports the hash it reported.
    size_t nUnstable = 0;
    for (size_t nSlide = 0; nSlide < aHashes.size(); ++nSlide)
        if (aHashes[nSlide] != aFirstHashes[nSlide])
            ++nUnstable;
    report("hashes_that_changed_with_no_edit", nUnstable);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), nUnstable);
    // Writing slides out leaves the document as it was as well.
    exportSlides({}, aExport);
    size_t nChangedByExport = 0;
    const std::vector<OUString> aAfterExport = computeHashes();
    for (size_t nSlide = 0; nSlide < aHashes.size(); ++nSlide)
        if (aAfterExport[nSlide] != aFirstHashes[nSlide])
            ++nChangedByExport;
    report("hashes_that_changed_by_an_export", nChangedByExport);
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(0), nChangedByExport);
    report("distinct_hashes", std::set<OUString>(aHashes.begin(), aHashes.end()).size());
    reportPeakMemory();
}

// A source that is closed and opened again between the insertion and the update, with nothing
// changed in it: the presentation SLIDE_LINK_BENCHMARK_SOURCE names, of any format. Reports how
// many slides come back under another identifier or another content hash, and how many slides
// the update replaces.
CPPUNIT_TEST_FIXTURE(SlideLinkBenchmark, testSourceOpenedAgain)
{
    maCase = "source_opened_again";
    const char* pSource = std::getenv("SLIDE_LINK_BENCHMARK_SOURCE");
    if (!pSource || !*pSource)
        return;

    OUString aSourceUrl;
    osl::FileBase::getFileURLFromSystemPath(OUString::fromUtf8(pSource), aSourceUrl);
    const auto hashSlides
        = [this] { return sd::ComputeSlideContentHashes(*getDocument().GetDoc()); };

    loadPresentation(aSourceUrl);
    const std::vector<sd::SlideContentHash> aFirst = hashSlides();
    ExportTotal aExport;
    const OUString aFirstUrl = exportSlides({}, aExport);

    loadPresentation(aSourceUrl);
    const std::vector<sd::SlideContentHash> aSecond = hashSlides();
    const OUString aSecondUrl = exportSlides({}, aExport);

    CPPUNIT_ASSERT_EQUAL(aFirst.size(), aSecond.size());
    size_t nIdentifiersChanged = 0;
    size_t nHashesChanged = 0;
    for (size_t nSlide = 0; nSlide < aFirst.size(); ++nSlide)
    {
        if (aFirst[nSlide].maGuid != aSecond[nSlide].maGuid)
            ++nIdentifiersChanged;
        if (aFirst[nSlide].maHash != aSecond[nSlide].maHash)
            ++nHashesChanged;
    }
    report("slides", aFirst.size());
    report("identifiers_changed", nIdentifiersChanged);
    report("hashes_changed", nHashesChanged);

    SdXImpressDocument& rTarget = newPresentation();
    CPPUNIT_ASSERT(rTarget.insertPagesFromFile(
        aFirstUrl, "{\"link\":true,\"source\":\"Source\","
                   "\"lastModifiedTime\":\""
                       + gFirstTime + "\"}"));
    report("linked_slides", rTarget.GetDoc()->GetSlideLinkManager().GetLinks().size());
    std::vector<OString> aNotUpdated;
    report("slides_replaced_by_update", rTarget.GetDoc()->GetSlideLinkManager().RefreshSource(
                                            u"Source"_ustr, aSecondUrl, gLaterTime, &aNotUpdated));
    report("slides_the_update_found_no_source_for", aNotUpdated.size());
}

// The first insertion of 1, 10, 50 and 200 slides of a source of 200 slides.
CPPUNIT_TEST_FIXTURE(SlideLinkBenchmark, testInsert1Slide)
{
    DeckOptions aDeck;
    aDeck.mnSlides = scaled(200);
    runInsert("insert_1_slide", aDeck, 1);
}

CPPUNIT_TEST_FIXTURE(SlideLinkBenchmark, testInsert10Slides)
{
    DeckOptions aDeck;
    aDeck.mnSlides = scaled(200);
    runInsert("insert_10_slides", aDeck, scaled(10));
}

CPPUNIT_TEST_FIXTURE(SlideLinkBenchmark, testInsert50Slides)
{
    DeckOptions aDeck;
    aDeck.mnSlides = scaled(200);
    runInsert("insert_50_slides", aDeck, scaled(50));
}

CPPUNIT_TEST_FIXTURE(SlideLinkBenchmark, testInsert200Slides)
{
    DeckOptions aDeck;
    aDeck.mnSlides = scaled(200);
    runInsert("insert_200_slides", aDeck, aDeck.mnSlides);
}

// The first insertion of 40 slides that each hold an image, to compare with slides of text.
CPPUNIT_TEST_FIXTURE(SlideLinkBenchmark, testInsertSlidesWithImages)
{
    DeckOptions aDeck;
    aDeck.mnSlides = scaled(40);
    aDeck.mbImages = true;
    runInsert("insert_slides_with_images", aDeck, aDeck.mnSlides);
}

// The first insertion of 50 slides that use 25 master pages, to compare with one master page.
CPPUNIT_TEST_FIXTURE(SlideLinkBenchmark, testInsertSlidesWithManyMasterPages)
{
    DeckOptions aDeck;
    aDeck.mnSlides = scaled(50);
    aDeck.mnMasters = std::max<sal_Int32>(1, aDeck.mnSlides / 2);
    runInsert("insert_slides_with_many_master_pages", aDeck, aDeck.mnSlides);
}
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
