/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <SlideSectionManager.hxx>
#include <DrawDocShell.hxx>
#include <SlideLinkManager.hxx>
#include <UndoSlideSection.hxx>
#include <drawdoc.hxx>
#include <sdpage.hxx>
#include <sdresid.hxx>
#include <strings.hrc>
#include <unomodel.hxx>

#include <com/sun/star/beans/PropertyValue.hpp>
#include <com/sun/star/drawing/XDrawPages.hpp>

#include <algorithm>
#include <numeric>

#include <COKit/COKit.hxx>
#include <comphelper/diagnose_ex.hxx>
#include <comphelper/kit.hxx>
#include <comphelper/propertyvalue.hxx>
#include <comphelper/sequence.hxx>
#include <comphelper/xmltools.hxx>
#include <sal/log.hxx>
#include <svl/undo.hxx>
#include <svx/svdmodel.hxx>
#include <tools/json_writer.hxx>

using namespace ::com::sun::star;

namespace
{
bool isInUndoRedo(const SdDrawDocument& rDoc)
{
    sd::DrawDocShell* pShell = rDoc.GetDocSh();
    if (!pShell)
        return false;
    SfxUndoManager* pMgr = pShell->GetUndoManager();
    return pMgr && pMgr->IsDoing();
}
}

namespace sd
{
SlideSectionManager::SlideSectionManager(SdDrawDocument& rDoc)
    : mrDoc(rDoc)
{
}

void SlideSectionManager::SetSectionsFromPropertyValues(
    const cpo::uno::Sequence<beans::PropertyValue>& rSections)
{
    maSections.clear();

    if (!rSections.hasElements())
        return;

    // Build page-name-to-index map
    sal_uInt16 nPageCount = mrDoc.GetSdPageCount(PageKind::Standard);
    std::map<OUString, sal_Int32> aNameToIndex;
    for (sal_uInt16 i = 0; i < nPageCount; ++i)
    {
        SdPage* pPage = mrDoc.GetSdPage(i, PageKind::Standard);
        if (pPage)
            aNameToIndex[pPage->GetName()] = i;
    }

    // Running index for position-based fallback when names don't match
    sal_Int32 nFallbackIdx = 0;
    for (const auto& rSectionProp : rSections)
    {
        cpo::uno::Sequence<beans::PropertyValue> aSectionProps;
        rSectionProp.Value >>= aSectionProps;

        SlideSection aSection;
        cpo::uno::Sequence<OUString> aSlideNames;

        for (const auto& rProp : aSectionProps)
        {
            if (rProp.Name == "Name")
                rProp.Value >>= aSection.maName;
            else if (rProp.Name == "Id")
                rProp.Value >>= aSection.maId;
            else if (rProp.Name == "SlideNameList")
                rProp.Value >>= aSlideNames;
        }

        // The section starts at the first slide in its list.
        // Try name lookup first; fall back to position if names don't match
        // (e.g. after ODP round-trip where page names change).
        if (aSlideNames.hasElements())
        {
            auto it = aNameToIndex.find(aSlideNames[0]);
            if (it != aNameToIndex.end())
                aSection.mnStartIndex = it->second;
            else
                aSection.mnStartIndex = nFallbackIdx;
        }
        else
        {
            aSection.mnStartIndex = nFallbackIdx;
        }

        nFallbackIdx += aSlideNames.getLength();
        maSections.push_back(aSection);
    }

    // Sort by start index
    std::sort(maSections.begin(), maSections.end(),
              [](const SlideSection& a, const SlideSection& b) {
                  return a.mnStartIndex < b.mnStartIndex;
              });
}

cpo::uno::Sequence<beans::PropertyValue> SlideSectionManager::GetSectionsAsPropertyValues() const
{
    sal_uInt16 nPageCount = mrDoc.GetSdPageCount(PageKind::Standard);

    std::vector<beans::PropertyValue> aSectionsList;
    for (size_t i = 0; i < maSections.size(); ++i)
    {
        const SlideSection& rSection = maSections[i];

        // Determine end index (start of next section, or page count)
        sal_Int32 nEndIndex
            = (i + 1 < maSections.size()) ? maSections[i + 1].mnStartIndex : nPageCount;

        // Collect slide names for this section
        std::vector<OUString> aSlideNames;
        for (sal_Int32 j = rSection.mnStartIndex; j < nEndIndex; ++j)
        {
            SdPage* pPage = mrDoc.GetSdPage(static_cast<sal_uInt16>(j), PageKind::Standard);
            if (pPage)
                aSlideNames.push_back(pPage->GetName());
        }

        // Build section properties
        std::vector<beans::PropertyValue> aProps;
        aProps.push_back(comphelper::makePropertyValue(u"Name"_ustr, rSection.maName));
        if (!rSection.maId.isEmpty())
            aProps.push_back(comphelper::makePropertyValue(u"Id"_ustr, rSection.maId));
        aProps.push_back(comphelper::makePropertyValue(
            u"SlideNameList"_ustr, comphelper::containerToSequence(aSlideNames)));

        aSectionsList.push_back(comphelper::makePropertyValue(
            u"Section"_ustr + OUString::number(i), comphelper::containerToSequence(aProps)));
    }

    return comphelper::containerToSequence(aSectionsList);
}

sal_Int32 SlideSectionManager::GetSectionCount() const { return maSections.size(); }

const SlideSection& SlideSectionManager::GetSection(sal_Int32 nIndex) const
{
    assert(nIndex >= 0 && o3tl::make_unsigned(nIndex) < maSections.size());
    return maSections[nIndex];
}

sal_Int32 SlideSectionManager::GetSectionSlideCount(sal_Int32 nSectionIndex) const
{
    if (nSectionIndex < 0 || nSectionIndex >= GetSectionCount())
        return 0;

    const sal_Int32 nEnd = (nSectionIndex + 1 < GetSectionCount())
                               ? maSections[nSectionIndex + 1].mnStartIndex
                               : static_cast<sal_Int32>(mrDoc.GetSdPageCount(PageKind::Standard));
    return std::max<sal_Int32>(0, nEnd - maSections[nSectionIndex].mnStartIndex);
}

std::vector<OUString> SlideSectionManager::GetSectionPageGuids(sal_Int32 nSectionIndex) const
{
    std::vector<OUString> aGuids;
    // The count is 0 for an index that names no section.
    const sal_Int32 nCount = GetSectionSlideCount(nSectionIndex);
    for (sal_Int32 i = 0; i < nCount; ++i)
    {
        const SdPage* pPage
            = mrDoc.GetSdPage(static_cast<sal_uInt16>(maSections[nSectionIndex].mnStartIndex + i),
                              PageKind::Standard);
        if (pPage)
            aGuids.push_back(pPage->GetGuid().getOUString());
    }
    return aGuids;
}

bool SlideSectionManager::AddInsertedSection(sal_Int32 nStartSlideIndex, sal_Int32 nSlideCount,
                                             const OUString& rName)
{
    const sal_Int32 nDeckSlideCount = mrDoc.GetSdPageCount(PageKind::Standard);
    const sal_Int32 nEnd = nStartSlideIndex + nSlideCount;
    if (nStartSlideIndex < 0 || nSlideCount <= 0 || nEnd > nDeckSlideCount)
        return false;

    const std::vector<SlideSection> aSnapshot = GetSectionsSnapshot();
    if (mrDoc.IsUndoEnabled())
        mrDoc.AddUndo(
            std::make_unique<UndoSlideSection>(mrDoc, SdResId(STR_UNDO_ADD_SLIDE_SECTION)));

    // A section spans up to the start of the next one, so the slides that follow the new ones
    // need a section start of their own to stay out of the new section.
    if (nEnd < nDeckSlideCount && !IsSectionStart(nEnd))
    {
        const sal_Int32 nOuter = GetSectionIndexForSlide(nStartSlideIndex);
        if (nOuter >= 0 && maSections[nOuter].mnStartIndex == nStartSlideIndex)
        {
            // No section starts among the new slides, so the sections stay in order.
            maSections[nOuter].mnStartIndex = nEnd;
            NotifySectionsChanged();
        }
        else
            AddSection(nEnd, nOuter >= 0 ? maSections[nOuter].maName
                                         : SdResId(STR_DEFAULT_SLIDE_SECTION_NAME));
    }

    if (IsSectionStart(nStartSlideIndex))
    {
        RestoreSectionsSnapshot(aSnapshot);
        return false;
    }
    AddSection(nStartSlideIndex, rName);
    return true;
}

std::vector<OUString>
SlideSectionManager::AddInsertedSections(sal_Int32 nStartSlideIndex, sal_Int32 nSlideCount,
                                         const std::vector<SlideSectionRun>& rRuns)
{
    sal_Int32 nRunSlides = 0;
    for (const SlideSectionRun& rRun : rRuns)
    {
        if (rRun.mnSlideCount <= 0)
            return {};
        nRunSlides += rRun.mnSlideCount;
    }
    if (rRuns.empty() || nRunSlides != nSlideCount)
        return {};

    // The first run goes in the way one inserted section does, which records the undo action
    // and keeps the slides that follow apart. Each other run starts a section inside it.
    const std::vector<SlideSection> aSnapshot = GetSectionsSnapshot();
    if (!AddInsertedSection(nStartSlideIndex, nSlideCount, rRuns.front().maName))
        return {};

    std::vector<OUString> aIds{ maSections[GetSectionIndexForSlide(nStartSlideIndex)].maId };
    sal_Int32 nRunStart = nStartSlideIndex + rRuns.front().mnSlideCount;
    for (size_t nRun = 1; nRun < rRuns.size(); ++nRun)
    {
        if (IsSectionStart(nRunStart))
        {
            RestoreSectionsSnapshot(aSnapshot);
            return {};
        }
        AddSection(nRunStart, rRuns[nRun].maName);
        aIds.push_back(maSections[GetSectionIndexForSlide(nRunStart)].maId);
        nRunStart += rRuns[nRun].mnSlideCount;
    }
    return aIds;
}

std::vector<SlideSectionRun> SlideSectionManager::GetSlideRuns(const OUString& rLooseName) const
{
    std::vector<SlideSectionRun> aRuns;
    const sal_Int32 nPageCount = mrDoc.GetSdPageCount(PageKind::Standard);
    const sal_Int32 nFirstStart
        = maSections.empty() ? nPageCount
                             : std::min<sal_Int32>(maSections.front().mnStartIndex, nPageCount);
    if (nFirstStart > 0)
    {
        SlideSectionRun aLoose;
        aLoose.mnSlideCount = nFirstStart;
        aLoose.maName
            = rLooseName.isEmpty() ? SdResId(STR_DEFAULT_SLIDE_SECTION_NAME) : rLooseName;
        aLoose.mbLoose = true;
        aRuns.push_back(std::move(aLoose));
    }

    for (sal_Int32 nSection = 0; nSection < GetSectionCount(); ++nSection)
    {
        const sal_Int32 nCount = GetSectionSlideCount(nSection);
        if (nCount > 0)
            aRuns.push_back({ nCount, maSections[nSection].maName, maSections[nSection].maId });
    }
    return aRuns;
}

void SlideSectionManager::WriteSectionsJson(::tools::JsonWriter& rJsonWriter,
                                            std::string_view aArrayName) const
{
    const sal_uInt16 nPageCount = mrDoc.GetSdPageCount(PageKind::Standard);
    const sal_Int32 nSectionCount = static_cast<sal_Int32>(maSections.size());
    auto aArray = rJsonWriter.startArray(aArrayName);
    for (sal_Int32 i = 0; i < nSectionCount; ++i)
    {
        const SlideSection& rSection = maSections[i];
        // A section spans up to the next section's first slide, and the last
        // section spans up to the end of the deck.
        const sal_Int32 nSectionSlideCount
            = (i + 1 < nSectionCount) ? maSections[i + 1].mnStartIndex - rSection.mnStartIndex
                                      : nPageCount - rSection.mnStartIndex;
        auto aNode = rJsonWriter.startStruct();
        rJsonWriter.put("name", rSection.maName);
        if (!rSection.maId.isEmpty())
            rJsonWriter.put("id", rSection.maId);
        rJsonWriter.put("startIndex", rSection.mnStartIndex);
        rJsonWriter.put("slideCount", nSectionSlideCount);
    }
}

sal_Int32 SlideSectionManager::GetSectionIndexForId(std::u16string_view rId) const
{
    if (rId.empty())
        return -1;

    for (sal_Int32 i = 0; i < GetSectionCount(); ++i)
    {
        if (maSections[i].maId == rId)
            return i;
    }
    return -1;
}

sal_Int32 SlideSectionManager::GetSectionIndexForSlide(sal_Int32 nSlideIndex) const
{
    // Sections are sorted by start index; find the last section whose start <= nSlideIndex
    sal_Int32 nResult = -1;
    for (sal_Int32 i = 0; i < static_cast<sal_Int32>(maSections.size()); ++i)
    {
        if (maSections[i].mnStartIndex <= nSlideIndex)
            nResult = i;
        else
            break;
    }
    return nResult;
}

bool SlideSectionManager::IsSectionStart(sal_Int32 nSlideIndex) const
{
    for (const auto& rSection : maSections)
    {
        if (rSection.mnStartIndex == nSlideIndex)
            return true;
    }
    return false;
}

std::vector<sal_Int32> SlideSectionManager::GetSectionStartIndices() const
{
    std::vector<sal_Int32> aResult;
    aResult.reserve(maSections.size());
    for (const auto& rSection : maSections)
        aResult.push_back(rSection.mnStartIndex);
    return aResult;
}

void SlideSectionManager::AddSection(sal_Int32 nStartSlideIndex, const OUString& rName)
{
    SlideSection aNewSection;
    aNewSection.maName = rName;
    aNewSection.maId
        = OStringToOUString(comphelper::xml::generateGUIDString(), RTL_TEXTENCODING_ASCII_US);
    aNewSection.mnStartIndex = nStartSlideIndex;

    maSections.push_back(aNewSection);

    // Re-sort
    std::sort(maSections.begin(), maSections.end(),
              [](const SlideSection& a, const SlideSection& b) {
                  return a.mnStartIndex < b.mnStartIndex;
              });

    NotifySectionsChanged();
}

void SlideSectionManager::RemoveSection(sal_Int32 nSectionIndex)
{
    if (nSectionIndex < 0 || nSectionIndex >= static_cast<sal_Int32>(maSections.size()))
        return;

    maSections.erase(maSections.begin() + nSectionIndex);

    NotifySectionsChanged();
}

void SlideSectionManager::RemoveSectionSlides(sal_Int32 nSectionIndex)
{
    if (nSectionIndex < 0 || nSectionIndex >= static_cast<sal_Int32>(maSections.size()))
        return;

    // Compute the [nStart, nEnd) range of slides in this section.  The
    // section list is sorted by start index, so the next section's start
    // (or the document's slide count) marks the end of this section.
    const sal_Int32 nStart = maSections[nSectionIndex].mnStartIndex;
    const sal_Int32 nEnd
        = (nSectionIndex + 1 < static_cast<sal_Int32>(maSections.size()))
              ? maSections[nSectionIndex + 1].mnStartIndex
              : static_cast<sal_Int32>(mrDoc.GetSdPageCount(PageKind::Standard));

    try
    {
        rtl::Reference<SdXImpressDocument> xModel(mrDoc.getUnoModel());
        if (!xModel.is())
            return;

        cpo::uno::Reference<css::drawing::XDrawPages> xPages(xModel->getDrawPages(),
                                                             cpo::uno::UNO_SET_THROW);

        // Iterate in reverse so that each remove() does not shift the
        // indices of the slides we still have to delete.  OnSlideRemoved
        // fires per page delete and auto-erases the now-empty section
        // metadata, so we deliberately do not call RemoveSection() here.
        for (sal_Int32 i = nEnd - 1; i >= nStart; --i)
        {
            // Do not delete the last slide in the document.
            if (xPages->getCount() <= 1)
                break;

            cpo::uno::Reference<css::drawing::XDrawPage> xPage(xPages->getDrawPageByIndex(i),
                                                               cpo::uno::UNO_SET_THROW);
            xPages->remove(xPage);
        }
    }
    catch (const cpo::uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION("sd", "SlideSectionManager::RemoveSectionSlides()");
    }
}

void SlideSectionManager::RenameSection(sal_Int32 nSectionIndex, const OUString& rNewName)
{
    if (nSectionIndex < 0 || nSectionIndex >= static_cast<sal_Int32>(maSections.size()))
        return;

    maSections[nSectionIndex].maName = rNewName;

    NotifySectionsChanged();
}

sal_Int32 SlideSectionManager::DuplicateSection(sal_Int32 nSectionIndex)
{
    if (nSectionIndex < 0 || nSectionIndex >= GetSectionCount())
        return -1;

    const OUString aName = maSections[nSectionIndex].maName;
    const sal_Int32 nStart = maSections[nSectionIndex].mnStartIndex;
    const sal_Int32 nEnd = nStart + GetSectionSlideCount(nSectionIndex);

    SfxUndoManager* pUndoManager
        = mrDoc.beginUndoAction(SdResId(STR_UNDO_DUPLICATE_SLIDE_SECTION));
    comphelper::ScopeGuard aLeaveUndo(
        [this, pUndoManager] { mrDoc.endUndoAction(/*bUndo=*/false, pUndoManager); });

    sal_Int32 nCopied = 0;
    for (sal_Int32 nSlide = nStart; nSlide < nEnd; ++nSlide)
    {
        // The handout page is page 0, and each slide is followed by its notes page.
        const sal_uInt16 nCopy = mrDoc.DuplicatePage(nSlide, (nEnd + nCopied) * 2 + 1);
        // The canvas page has no copy.
        if (nCopy == 0xffff)
            continue;
        ++nCopied;
        if (mrDoc.IsUndoEnabled())
        {
            for (PageKind eKind : { PageKind::Standard, PageKind::Notes })
                mrDoc.AddUndo(
                    SdrUndoFactory::CreateUndoNewPage(*mrDoc.GetSdPage(nCopy, eKind)));
        }
    }

    return AddInsertedSection(nEnd, nCopied, aName) ? nEnd : -1;
}

bool SlideSectionManager::MoveSection(sal_Int32 nOldIndex, sal_Int32 nNewIndex)
{
    if (nOldIndex < 0 || nOldIndex >= static_cast<sal_Int32>(maSections.size()))
        return false;
    if (nNewIndex < 0 || nNewIndex >= static_cast<sal_Int32>(maSections.size()))
        return false;
    if (nOldIndex == nNewIndex)
        return false;

    sal_uInt16 nPageCount = mrDoc.GetSdPageCount(PageKind::Standard);

    // 1. Capture slide counts per section BEFORE any moves
    std::vector<sal_Int32> aSlideCounts;
    for (size_t i = 0; i < maSections.size(); ++i)
    {
        sal_Int32 nEnd = (i + 1 < maSections.size()) ? maSections[i + 1].mnStartIndex
                                                     : static_cast<sal_Int32>(nPageCount);
        aSlideCounts.push_back(nEnd - maSections[i].mnStartIndex);
    }

    // The canvas page stays the first slide when the slides move, see
    // SdDrawDocument::MovePages(). In the first section it counts as a leading slide, which the
    // section that becomes the first one takes again in step 7.
    const bool bCanvasPageInSection
        = mrDoc.HasCanvasPage() && maSections[0].mnStartIndex == 0;
    if (bCanvasPageInSection)
        --aSlideCounts[0];
    // A first section of the canvas page alone would be left without slides by a section moved
    // above it, just as it has no slides to move below another one.
    if (bCanvasPageInSection && aSlideCounts[0] == 0 && nNewIndex == 0)
        return false;

    // 2. Calculate slide range for the source section
    sal_Int32 nSrcStart = maSections[nOldIndex].mnStartIndex;
    if (bCanvasPageInSection && nOldIndex == 0)
        ++nSrcStart;
    sal_Int32 nSrcEnd = nSrcStart + aSlideCounts[nOldIndex];
    sal_Int32 nSrcCount = aSlideCounts[nOldIndex];

    if (nSrcCount <= 0)
        return false;

    // 3. Mark the source section's slides as selected
    mrDoc.UnselectAllPages();
    for (sal_Int32 i = nSrcStart; i < nSrcEnd; ++i)
    {
        SdPage* pPage = mrDoc.GetSdPage(static_cast<sal_uInt16>(i), PageKind::Standard);
        if (pPage)
            mrDoc.SetSelected(pPage, true);
    }

    // 4. Calculate the target position
    // MoveSelectedPages takes 0-based page index to insert after (-1 = before first)
    sal_uInt16 nTargetPage;
    if (nNewIndex < nOldIndex)
    {
        // Moving up: place before the target section's first slide
        nTargetPage = (maSections[nNewIndex].mnStartIndex > 0)
                          ? static_cast<sal_uInt16>(maSections[nNewIndex].mnStartIndex - 1)
                          : sal_uInt16(-1);
    }
    else
    {
        // Moving down: place after the target section's last slide
        // MovePages() interprets nTargetPage as a 0-based standard-page index
        // in the current ordering (it does NOT pre-remove the selected pages),
        // so we pass the index of the target section's last slide directly.
        sal_Int32 nTargetEnd = maSections[nNewIndex].mnStartIndex + aSlideCounts[nNewIndex];
        nTargetPage = static_cast<sal_uInt16>(nTargetEnd - 1);
    }

    // 5. Move the pages in the document
    mrDoc.MoveSelectedPages(nTargetPage);

    // 6. Reorder section entries and their slide counts to match new order
    SlideSection aMovedSection = maSections[nOldIndex];
    sal_Int32 nMovedCount = aSlideCounts[nOldIndex];

    maSections.erase(maSections.begin() + nOldIndex);
    aSlideCounts.erase(aSlideCounts.begin() + nOldIndex);

    // After erasing nOldIndex, elements after it shift down by 1.
    // To place the moved section at nNewIndex in the original ordering:
    // - Moving up (nNewIndex < nOldIndex): insert at nNewIndex (no shift needed)
    // - Moving down (nNewIndex > nOldIndex): the target shifted down by 1,
    //   but we want to insert AFTER it, so nNewIndex - 1 + 1 = nNewIndex
    sal_Int32 nInsertAt = nNewIndex;
    maSections.insert(maSections.begin() + nInsertAt, aMovedSection);
    aSlideCounts.insert(aSlideCounts.begin() + nInsertAt, nMovedCount);

    // 7. Recalculate start indices from the (now correctly ordered) slide
    //    counts. Slides before the first section ("leading" slides that belong
    //    to no section) keep their place at the top of the deck, so the first
    //    section does not start at slide 0. Offset every recomputed start by
    //    that leading count. sum(aSlideCounts) is invariant across the reorder,
    //    so nPageCount - sum gives the leading-orphan count.
    sal_Int32 nSectionedSlides
        = std::accumulate(aSlideCounts.begin(), aSlideCounts.end(), sal_Int32(0));
    sal_Int32 nCurrentIdx = static_cast<sal_Int32>(nPageCount) - nSectionedSlides;
    for (size_t i = 0; i < maSections.size(); ++i)
    {
        maSections[i].mnStartIndex = nCurrentIdx;
        nCurrentIdx += aSlideCounts[i];
    }
    if (bCanvasPageInSection)
        maSections[0].mnStartIndex = 0;

    NotifySectionsChanged();
    return true;
}

void SlideSectionManager::OnSlideInserted(sal_Int32 nNewStandardIndex)
{
    if (maSections.empty())
        return;

    // An undo puts the sections back on its own.
    if (isInUndoRedo(mrDoc))
        return;

    const bool bUndoEnabled = mrDoc.IsUndoEnabled();
    std::vector<SlideSection> aSnapshot;
    if (bUndoEnabled)
        aSnapshot = GetSectionsSnapshot();

    bool bChanged = false;
    for (auto& rSec : maSections)
    {
        if (rSec.mnStartIndex < nNewStandardIndex)
            continue;

        // Keep first section at 0 so the new slide is not orphaned.
        if (nNewStandardIndex == 0 && &rSec == &maSections.front()
            && rSec.mnStartIndex == 0)
            continue;

        rSec.mnStartIndex += 1;
        bChanged = true;
    }

    if (bChanged)
    {
        if (bUndoEnabled)
            mrDoc.AddUndo(std::make_unique<UndoSlideSection>(
                mrDoc, SdResId(STR_UNDO_INSERTPAGES), std::move(aSnapshot)));
        NotifySectionsChanged();
    }
}

void SlideSectionManager::OnSlideRemoved(sal_Int32 nOldStandardIndex)
{
    if (maSections.empty())
        return;

    // An undo puts the sections back on its own.
    if (isInUndoRedo(mrDoc))
        return;

    const bool bUndoEnabled = mrDoc.IsUndoEnabled();
    std::vector<SlideSection> aSnapshot;
    if (bUndoEnabled)
        aSnapshot = GetSectionsSnapshot();

    bool bChanged = false;
    for (auto& rSec : maSections)
    {
        if (rSec.mnStartIndex > nOldStandardIndex)
        {
            rSec.mnStartIndex -= 1;
            bChanged = true;
        }
    }

    const sal_uInt16 nPageCount = mrDoc.GetSdPageCount(PageKind::Standard);
    auto it = maSections.begin();
    while (it != maSections.end())
    {
        const sal_Int32 nEnd = ((it + 1) != maSections.end())
                                   ? (it + 1)->mnStartIndex
                                   : static_cast<sal_Int32>(nPageCount);
        if (nEnd <= it->mnStartIndex)
        {
            it = maSections.erase(it);
            bChanged = true;
        }
        else
        {
            ++it;
        }
    }

    if (bChanged)
    {
        if (bUndoEnabled)
            mrDoc.AddUndo(std::make_unique<UndoSlideSection>(
                mrDoc, SdResId(STR_UNDO_DELETEPAGES), std::move(aSnapshot)));
        NotifySectionsChanged();
    }
}

std::vector<SlideSection> SlideSectionManager::GetSectionsSnapshot() const { return maSections; }

void SlideSectionManager::RestoreSectionsSnapshot(const std::vector<SlideSection>& rSections)
{
    maSections = rSections;

    // The slides stay where they are and only the section starts around them change, so the page
    // order change names no page.
    mrDoc.Broadcast(SdrHint(SdrHintKind::PageOrderChange));

    NotifySectionsChanged();
}

void SlideSectionManager::NotifySectionsChanged()
{
    // A section link holds while its section spans the slides it was linked with, so a change of
    // the sections can end one or give one back.
    mrDoc.GetSlideLinkManager().NotifyLinksIfChanged();

    if (!comphelper::COKit::isActive())
        return;

    ::tools::JsonWriter aWriter;
    aWriter.put("commandName", ".uno:SlideSections");
    WriteSectionsJson(aWriter, "state");

    // Deliver the same simple payload to every view of this document so all
    // collaborators update; NotifyOtherViews wraps the payload in a different
    // shape that the browser's commandstatechanged handler does not expect.
    mrDoc.NotifyViews(COKitCallbackType::STATE_CHANGED, aWriter.finishAndGetAsOString());
}

} // namespace sd

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
