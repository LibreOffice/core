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

#include <SlideLinkManager.hxx>

#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>

#include <COKit/COKitTypes.hxx>
#include <com/sun/star/drawing/XDrawPage.hpp>
#include <comphelper/propertyvalue.hxx>
#include <comphelper/scopeguard.hxx>
#include <comphelper/sequence.hxx>
#include <o3tl/safeint.hxx>
#include <sal/log.hxx>
#include <svl/undo.hxx>
#include <svx/svdundo.hxx>
#include <tools/Guid.hxx>
#include <tools/json_writer.hxx>
#include <tools/urlobj.hxx>

#include <DrawDocShell.hxx>
#include <SlideContentHash.hxx>
#include <SlideLink.hxx>
#include <SlideSectionManager.hxx>
#include <UndoSlideLink.hxx>
#include <UndoSlideSection.hxx>
#include <drawdoc.hxx>
#include <glob.hxx>
#include <sdpage.hxx>
#include <sdresid.hxx>
#include <strings.hrc>
#include <strings.hxx>
#include <unmodpg.hxx>
#include <unomodel.hxx>

using namespace ::com::sun::star;

namespace sd
{
namespace
{
constexpr OUString gSlideKindName = u"slide"_ustr;
constexpr OUString gSectionKindName = u"section"_ustr;
constexpr OUString gPresentationKindName = u"presentation"_ustr;
/// The unit under which the SlideLinks property holds a master page that is the document's own
/// design.
constexpr OUString gDesignUnitName = u"design"_ustr;

/// The name a record keeps for a unit of the source: rName itself, or none when the record
/// cannot keep it.
OUString getRecordableName(const OUString& rName)
{
    return SlideLink::IsReadableSourceString(rName) ? rName : OUString();
}

/// Whether rUnits names the unit rId.
bool contains(const std::vector<OUString>& rUnits, const OUString& rId)
{
    return std::find(rUnits.begin(), rUnits.end(), rId) != rUnits.end();
}

/// The record in rLinks of the slide link of the slide rId, whether it holds or not, or none.
SlideLinkRecord* findSlideRecord(std::vector<SlideLinkRecord>& rLinks, std::u16string_view rId)
{
    const auto it
        = std::find_if(rLinks.begin(), rLinks.end(), [rId](const SlideLinkRecord& rLink)
                       { return rLink.meKind == SlideLinkKind::Slide && rLink.maId == rId; });
    return it == rLinks.end() ? nullptr : &*it;
}

/// Where a link of kind eKind sorts among the links that start on the same slide: the one that
/// spans the most comes first.
int getKindRank(SlideLinkKind eKind)
{
    switch (eKind)
    {
        case SlideLinkKind::Presentation:
            return 0;
        case SlideLinkKind::Section:
            return 1;
        case SlideLinkKind::Slide:
            return 2;
    }
    return 3;
}

/// The content hash that the page rPage, read from a file for its slides, holds for its source
/// slide. A page written out of another document holds the hash of the slide it is a copy of. A
/// page of any other file counts as holding none, so a slide that follows it is read again at
/// each update.
OUString getSourceHash(const SdPage& rPage)
{
    return SlideLink::GetOriginPage(rPage).isEmpty() ? OUString() : rPage.GetContentHash();
}

/// The slide of rSourceDoc that the slide link rRecord follows: by the identifier of the source
/// slide, by its position, or by its name. Nothing when the file holds no slide for it.
const SdPage* findSourcePage(SdDrawDocument& rSourceDoc, const SlideLinkRecord& rRecord)
{
    const sal_uInt16 nCount = rSourceDoc.GetSdPageCount(PageKind::Standard);

    if (rRecord.maSourceId.startsWith("{"))
    {
        const sal_Int32 nIndex = SlideLink::GetPageIndex(rSourceDoc, rRecord.maSourceId);
        if (nIndex >= 0)
            return rSourceDoc.GetSdPage(static_cast<sal_uInt16>(nIndex), PageKind::Standard);
    }

    // A link to the position of a slide reads the slide standing there, whatever that slide is
    // named now.
    const sal_Int32 nPosition = SlideLink::GetNamedPosition(rRecord.maSourceId);
    if (nPosition > 0)
        return nPosition <= nCount ? rSourceDoc.GetSdPage(static_cast<sal_uInt16>(nPosition - 1),
                                                          PageKind::Standard)
                                   : nullptr;

    // The name finds a slide in a file that keeps no identifiers. A slide written out of another
    // document keeps the identifier it has there, so it is the slide of that identifier and of
    // no other, whatever its name.
    if (!rRecord.maName.isEmpty())
    {
        for (sal_uInt16 nIndex = 0; nIndex < nCount; ++nIndex)
        {
            const SdPage* pSourcePage = rSourceDoc.GetSdPage(nIndex, PageKind::Standard);
            if (pSourcePage && pSourcePage->GetName() == rRecord.maName
                && SlideLink::GetOriginPage(*pSourcePage).isEmpty())
                return pSourcePage;
        }
    }

    return nullptr;
}

/// The name a slide link records for a slide named rName: rName itself when it is a name the slide
/// has of its own and the record can keep it, and none otherwise.
OUString getOwnRecordableName(const OUString& rName)
{
    return SlideLink::GetNamedPosition(rName) == 0 && SlideLink::IsReadableSourceString(rName)
               ? rName
               : OUString();
}

/// The name the slide link rRecord records once it has read the slide named rReadName: a link to
/// a position keeps the name of that position, and any other link takes the name the slide has of
/// its own, or none when the slide has none or the record cannot keep it.
OUString getRefreshedName(const SlideLinkRecord& rRecord, const OUString& rReadName)
{
    if (SlideLink::GetNamedPosition(rRecord.maSourceId) > 0)
        return rRecord.maName;

    return getOwnRecordableName(rReadName);
}

/// The index of every slide of rDoc by its identifier.
std::map<OUString, sal_Int32> getPageIndices(SdDrawDocument& rDoc)
{
    std::map<OUString, sal_Int32> aPageIndices;
    for (sal_uInt16 nIndex = 0, nCount = rDoc.GetSdPageCount(PageKind::Standard); nIndex < nCount;
         ++nIndex)
    {
        if (const SdPage* pPage = rDoc.GetSdPage(nIndex, PageKind::Standard))
            aPageIndices[pPage->GetGuid().getOUString()] = nIndex;
    }
    return aPageIndices;
}

/// The master page that the slide rSlideId of rDoc uses, or none for a slide rDoc does not hold.
/// rPageIndices holds the index of every slide by its identifier.
const SdrPage* getMasterOfSlide(SdDrawDocument& rDoc,
                                const std::map<OUString, sal_Int32>& rPageIndices,
                                const OUString& rSlideId)
{
    const auto it = rPageIndices.find(rSlideId);
    const SdPage* pPage
        = it == rPageIndices.end()
              ? nullptr
              : rDoc.GetSdPage(static_cast<sal_uInt16>(it->second), PageKind::Standard);
    return pPage && pPage->TRG_HasMasterPage() ? &pPage->TRG_GetMasterPage() : nullptr;
}

/// The place in rOwnDesigns of the master page rMaster, or the end of rOwnDesigns when none is.
template <typename OwnDesigns> auto findOwnDesign(OwnDesigns& rOwnDesigns, const SdPage& rMaster)
{
    const OUString aId = rMaster.GetGuid().getOUString();
    return std::find_if(rOwnDesigns.begin(), rOwnDesigns.end(),
                        [&aId](const SlideLinkOwnDesign& rOwn) { return rOwn.maId == aId; });
}

/// Whether the content hashes rRecordedHash and rSourceHash differ in the part for the master page.
bool isDesignChanged(std::u16string_view rRecordedHash, std::u16string_view rSourceHash)
{
    const std::u16string_view aRecorded = GetDesignHash(rRecordedHash);
    const std::u16string_view aNow = GetDesignHash(rSourceHash);
    return !aRecorded.empty() && !aNow.empty() && aRecorded != aNow;
}

/// Whether the content hashes rRecordedHash and rSourceHash agree in the part for what the slide
/// holds of its own. An empty hash agrees with none.
bool isSameOwnContent(std::u16string_view rRecordedHash, std::u16string_view rSourceHash)
{
    return !rRecordedHash.empty() && !rSourceHash.empty()
           && GetOwnContentHash(rRecordedHash) == GetOwnContentHash(rSourceHash);
}

/// The master page of slides in the document of rSlide that follows the master page of the source
/// slide rSourceSlide, because it carries its identifier, whichever master page rSlide uses. None
/// when the document holds no such master page or either slide has no master page.
SdPage* findFollowingMaster(const SdPage& rSlide, const SdPage& rSourceSlide)
{
    if (!rSlide.TRG_HasMasterPage() || !rSourceSlide.TRG_HasMasterPage())
        return nullptr;

    const SdPage& rSourceMaster = static_cast<SdPage&>(rSourceSlide.TRG_GetMasterPage());
    SdPage* pMaster = static_cast<SdDrawDocument&>(rSlide.getSdrModelFromSdrPage())
                          .GetPageByGuid(rSourceMaster.GetGuid());
    if (!pMaster || !pMaster->IsMasterPage() || pMaster->GetPageKind() != PageKind::Standard)
        return nullptr;
    return pMaster;
}

/** The content hash the link of the kept slide rSlide records for its source slide rSourceSlide,
    whose hash in the file is rSourceHash, when the link recorded rRecordedHash.

    The link takes the part of rSourceHash for what the slide holds of its own. When rSlide uses
    the master page here that follows the master page of rSourceSlide, the link keeps the part of
    rRecordedHash for the master page. That master page still holds the design that part tells,
    so a later update takes the changed design with it. Otherwise the link takes rSourceHash as it
    is, and an empty rSourceHash leaves rRecordedHash.
*/
OUString getKeptHash(const SdPage& rSlide, const SdPage& rSourceSlide,
                     const OUString& rRecordedHash, const OUString& rSourceHash)
{
    if (rSourceHash.isEmpty())
        return rRecordedHash;
    if (!isDesignChanged(rRecordedHash, rSourceHash))
        return rSourceHash;

    const SdPage* pMaster = findFollowingMaster(rSlide, rSourceSlide);
    if (!pMaster || &rSlide.TRG_GetMasterPage() != pMaster)
        return rSourceHash;
    return OUString::Concat(GetOwnContentHash(rSourceHash)) + GetDesignHash(rRecordedHash);
}

/** Records on rLink, the link of the kept slide rSlide, that its source slide was read at
    rLastModifiedTime: pSourcePage of the file, or none when the file holds no source slide for
    it. See getKeptHash.

    @return whether the link changed.
*/
bool recordKeptSlide(SlideLinkRecord& rLink, const SdPage& rSlide, const SdPage* pSourcePage,
                     const OUString& rLastModifiedTime)
{
    const SlideLinkRecord aBefore = rLink;
    rLink.maLastModifiedTime = rLastModifiedTime;
    if (pSourcePage)
        rLink.maSourceHash
            = getKeptHash(rSlide, *pSourcePage, rLink.maSourceHash, getSourceHash(*pSourcePage));
    return rLink != aBefore;
}

/// Gives every page of rDoc that uses the master page rMaster the master page rSourceMaster of the
/// file rSource in its place, with the notes master page that goes with it, in the undo step in
/// hand. The new master page takes the name of rMaster and keeps the identifier of rSourceMaster,
/// which rMaster carries as well. rMaster takes an identifier of its own, and goes once no page
/// uses it, unless it is kept while unused.
///
/// @return the master page that took the place of rMaster, or none when no slide uses rMaster,
///         which then stays as it is.
SdPage* replaceDesign(SdDrawDocument& rDoc, SdDrawDocument& rSource, SdPage& rMaster,
                      SdPage& rSourceMaster)
{
    sal_Int32 nSlide = -1;
    for (sal_uInt16 nIndex = 0, nCount = rDoc.GetSdPageCount(PageKind::Standard); nIndex < nCount;
         ++nIndex)
    {
        const SdPage* pPage = rDoc.GetSdPage(nIndex, PageKind::Standard);
        if (pPage && pPage->TRG_HasMasterPage() && &pPage->TRG_GetMasterPage() == &rMaster)
        {
            nSlide = nIndex;
            break;
        }
    }
    if (nSlide < 0)
        return nullptr;

    // The pages that take the new master page are laid out again, which is no edit of theirs.
    const SdDrawDocument::KeepPageLinks aKeepLinks(rDoc);

    // The master page here goes under a free name, so the new one comes in under the name the
    // old one had, and so do its styles.
    const OUString aName = SdDrawDocument::GetBaseLayoutName(rMaster.GetLayoutName());
    const OUString aSpareName = SdDrawDocument::GetUnusedLayoutName(
        rDoc, &rSource, {}, SdDrawDocument::GenerateNewLayoutName(aName));
    SfxUndoManager* pUndoManager = rDoc.GetDocSh() ? rDoc.GetDocSh()->GetUndoManager() : nullptr;
    if (pUndoManager && rDoc.IsUndoEnabled())
        pUndoManager->AddUndoAction(std::make_unique<RenameLayoutTemplateUndoAction>(
            rDoc, rMaster.GetLayoutName(), aSpareName));
    rDoc.RenameLayoutTemplate(rMaster.GetLayoutName(), aSpareName);

    // The file is a copy written for this refresh, so the master page there takes that name as
    // well, and whatever holds the name there goes under a free name first.
    if (SdDrawDocument::GetBaseLayoutName(rSourceMaster.GetLayoutName()) != aName)
    {
        if (!SdDrawDocument::IsLayoutNameUnused(rSource, aName))
            rSource.RenameLayoutTemplate(
                aName + SD_LT_SEPARATOR + STR_LAYOUT_OUTLINE,
                SdDrawDocument::GetUnusedLayoutName(rSource, &rDoc, {},
                                                    SdDrawDocument::GenerateNewLayoutName(aName)));
        rSource.RenameLayoutTemplate(rSourceMaster.GetLayoutName(), aName);
    }

    // A document holds each identifier once, so the old master page takes another identifier
    // before the new one comes in with the identifier of the source master page. The old one is
    // out of the document afterwards, unless it is kept while unused.
    const tools::Guid aGuid = rMaster.GetGuid();
    rMaster.SetGuid(tools::Guid(tools::Guid::Generate));
    if (rDoc.IsUndoEnabled())
        rDoc.AddUndo(std::make_unique<UndoPageGuid>(rDoc, rMaster, aGuid));
    rDoc.SetMasterPage(static_cast<sal_uInt16>(nSlide), aName, &rSource, /*bMaster=*/true,
                       /*bCheckMasters=*/false);

    const SdPage* pSlide = rDoc.GetSdPage(static_cast<sal_uInt16>(nSlide), PageKind::Standard);
    if (!pSlide || !pSlide->TRG_HasMasterPage())
        return nullptr;

    SdPage& rNewMaster = static_cast<SdPage&>(pSlide->TRG_GetMasterPage());
    return rNewMaster.GetGuid() == aGuid
                   && SdDrawDocument::GetBaseLayoutName(rNewMaster.GetLayoutName()) == aName
               ? &rNewMaster
               : nullptr;
}

/** The master pages here whose source master page changed, as one refresh finds them in the file
    it reads, and the slide links that follow them.

    A master page here follows a source master page when it carries its identifier, which an
    earlier read brought over. A slide whose master page here follows the master page of its
    source slide takes a change of that master page with its master page, so its link records the
    new design without the slide being read again.
*/
class DesignUpdates
{
public:
    explicit DesignUpdates(const std::vector<SlideLinkOwnDesign>& rOwnDesigns)
        : mrOwnDesigns(rOwnDesigns)
    {
    }

    /** Notes that the slide rSlide here, linked by rRecord, reads the source slide rSourceSlide,
        whose hash in the file is rSourceHash.

        A master page here that carries the identifier of the master page of rSourceSlide
        follows it, and is noted as changed when the two hashes differ in the part for the
        master page, whichever master page rSlide uses.

        @return true when the master page is noted as changed and rSlide uses it.
    */
    bool add(const SdPage& rSlide, const SdPage& rSourceSlide, const SlideLinkRecord& rRecord,
             std::u16string_view rSourceHash)
    {
        if (!isDesignChanged(rRecord.maSourceHash, rSourceHash))
            return false;
        SdPage* pMaster = findFollowingMaster(rSlide, rSourceSlide);
        if (!pMaster)
            return false;

        // The part of the recorded hash for the master page tells the design the source master
        // page had when the slide was read.
        SdPage& rSourceMaster = static_cast<SdPage&>(rSourceSlide.TRG_GetMasterPage());
        const OUString aRecordedDesign(GetDesignHash(rRecord.maSourceHash));
        if (std::none_of(maChanges.begin(), maChanges.end(),
                         [&](const Change& rChange)
                         {
                             return rChange.mpMaster == pMaster
                                    && rChange.maSource == rRecord.maSource
                                    && rChange.maRecordedDesign == aRecordedDesign;
                         }))
            maChanges.push_back({ pMaster, &rSourceMaster, rRecord.maSource, aRecordedDesign,
                                  OUString(GetDesignHash(rSourceHash)) });
        return &rSlide.TRG_GetMasterPage() == pMaster;
    }

    /** Replaces each changed master page here that is none of the document's own designs with the
        master page of the file rSource, and gives every link of rLinks that follows a changed
        master page the new part for the master page and the time rLastModifiedTime. A link
        follows a changed master page when it is a slide link to the same source, its slide uses
        that master page here, and it recorded the design the master page held. The slides
        rExcluded are read again or go, so their links stay as they are. The slides rKept stay as
        they are, and their links follow a changed master page like the others, but count for
        no update.

        @param rUpdated takes the slide of every link that took the new design, apart from the
                        slides rKept.
        @return the number of those links whose master page was replaced.
    */
    sal_Int32 apply(SdDrawDocument& rDoc, SdDrawDocument& rSource,
                    std::vector<SlideLinkRecord>& rLinks, const std::vector<OUString>& rExcluded,
                    const std::vector<OUString>& rKept, const OUString& rLastModifiedTime,
                    std::vector<OUString>& rUpdated)
    {
        if (maChanges.empty())
            return 0;

        // The links are matched to the master pages before any is replaced.
        const std::map<OUString, sal_Int32> aPageIndices = getPageIndices(rDoc);
        std::vector<std::vector<size_t>> aFollowers(maChanges.size());
        for (size_t nLink = 0; nLink < rLinks.size(); ++nLink)
        {
            const SlideLinkRecord& rLink = rLinks[nLink];
            if (rLink.meKind != SlideLinkKind::Slide || contains(rExcluded, rLink.maId))
                continue;

            const SdrPage* pMaster = getMasterOfSlide(rDoc, aPageIndices, rLink.maId);
            for (size_t nChange = 0; nChange < maChanges.size(); ++nChange)
            {
                const Change& rChange = maChanges[nChange];
                if (pMaster && pMaster == rChange.mpMaster && rLink.maSource == rChange.maSource
                    && GetDesignHash(rLink.maSourceHash) == rChange.maRecordedDesign)
                    aFollowers[nChange].push_back(nLink);
            }
        }

        // A master page is replaced once, whichever designs its links recorded.
        std::vector<bool> aReplaced(maChanges.size(), false);
        for (size_t nChange = 0; nChange < maChanges.size(); ++nChange)
        {
            const Change& rChange = maChanges[nChange];
            const auto itFirst
                = std::find_if(maChanges.begin(), maChanges.end(), [&rChange](const Change& rOther)
                               { return rOther.mpMaster == rChange.mpMaster; });
            const size_t nFirst = itFirst - maChanges.begin();
            if (nFirst < nChange)
                aReplaced[nChange] = aReplaced[nFirst];
            else if (findOwnDesign(mrOwnDesigns, *rChange.mpMaster) == mrOwnDesigns.end())
                aReplaced[nChange]
                    = replaceDesign(rDoc, rSource, *rChange.mpMaster, *rChange.mpSourceMaster)
                      != nullptr;
        }

        sal_Int32 nReplaced = 0;
        for (size_t nChange = 0; nChange < maChanges.size(); ++nChange)
        {
            for (size_t nLink : aFollowers[nChange])
            {
                SlideLinkRecord& rLink = rLinks[nLink];
                rLink.maSourceHash
                    = GetOwnContentHash(rLink.maSourceHash) + maChanges[nChange].maSourceDesign;
                rLink.maLastModifiedTime = rLastModifiedTime;
                if (contains(rKept, rLink.maId))
                    continue;
                rUpdated.push_back(rLink.maId);
                if (aReplaced[nChange])
                    ++nReplaced;
            }
        }
        return nReplaced;
    }

private:
    /// One master page here, the source master page it follows, and the design one of its links
    /// recorded and the one the file holds.
    struct Change
    {
        SdPage* mpMaster;
        SdPage* mpSourceMaster;
        OUString maSource;
        OUString maRecordedDesign;
        OUString maSourceDesign;
    };

    const std::vector<SlideLinkOwnDesign>& mrOwnDesigns;
    std::vector<Change> maChanges;
};

/// Moves the slide at the index nFrom of rDoc, with its notes page, to the index nTo before it,
/// in the undo step in hand. The sections keep their start indices.
void moveSlideBack(SdDrawDocument& rDoc, sal_uInt16 nFrom, sal_uInt16 nTo)
{
    // The handout page comes first, and each slide is followed by its notes page.
    const sal_uInt16 nFromPage = 2 * nFrom + 1;
    const sal_uInt16 nToPage = 2 * nTo + 1;
    for (sal_uInt16 nOffset = 0; nOffset < 2; ++nOffset)
    {
        SdrPage* pPage = rDoc.GetPage(nFromPage + nOffset);
        if (!pPage)
            return;
        if (rDoc.IsUndoEnabled())
            rDoc.AddUndo(SdrUndoFactory::CreateUndoSetPageNum(*pPage, nFromPage + nOffset,
                                                              nToPage + nOffset));
        rDoc.MovePage(nFromPage + nOffset, nToPage + nOffset);
    }
}

/// The key the announced list keeps for one link.
OUString makeKey(const SlideLinkRecord& rRecord)
{
    return GetSlideLinkKindName(rRecord.meKind) + ":" + rRecord.maId
           + (rRecord.mbEdited ? u":edited"_ustr : OUString());
}

/// The key the announced list keeps for one kept source.
OUString makeKey(const SlideLinkSource& rSource)
{
    return "source:" + rSource.maSource + "\n" + rSource.maName;
}

/// The place in rSources of the source recorded under the persistent link rSource, or the end of
/// rSources when none is.
template <typename Sources> auto findSource(Sources& rSources, std::u16string_view rSource)
{
    return std::find_if(rSources.begin(), rSources.end(),
                        [&rSource](const SlideLinkSource& rKept)
                        { return rKept.maSource == rSource; });
}

/// Whether one of rSources is recorded under the persistent link rSource.
bool holdsSource(const std::vector<SlideLinkSource>& rSources, std::u16string_view rSource)
{
    return findSource(rSources, rSource) != rSources.end();
}

bool isSameUnit(const SlideLinkRecord& rOne, const SlideLinkRecord& rOther)
{
    return rOne.meKind == rOther.meKind && rOne.maId == rOther.maId;
}

/// Reports the slides rSlides as ones the file held nothing for.
void addNotUpdated(std::vector<OString>* pNotUpdated, const std::vector<OUString>& rSlides)
{
    if (!pNotUpdated)
        return;

    for (const OUString& rSlide : rSlides)
        pNotUpdated->push_back(OUStringToOString(rSlide, RTL_TEXTENCODING_ASCII_US));
}

}

OUString GetSlideLinkKindName(SlideLinkKind eKind)
{
    switch (eKind)
    {
        case SlideLinkKind::Slide:
            return gSlideKindName;
        case SlideLinkKind::Section:
            return gSectionKindName;
        case SlideLinkKind::Presentation:
            return gPresentationKindName;
    }
    return OUString();
}

std::optional<SlideLinkKind> ParseSlideLinkKind(std::u16string_view rName)
{
    if (rName == gSlideKindName)
        return SlideLinkKind::Slide;
    if (rName == gSectionKindName)
        return SlideLinkKind::Section;
    if (rName == gPresentationKindName)
        return SlideLinkKind::Presentation;
    return std::nullopt;
}

SlideLinkManager::SlideLinkManager(SdDrawDocument& rDoc)
    : mrDoc(rDoc)
{
}

cpo::uno::Sequence<beans::PropertyValue> SlideLinkManager::GetLinksAsPropertyValues() const
{
    std::vector<beans::PropertyValue> aList;
    const std::vector<SlideLinkRecord> aLinks = GetLinks();
    for (size_t nLink = 0; nLink < aLinks.size(); ++nLink)
    {
        const SlideLinkRecord& rRecord = aLinks[nLink];
        const std::vector<beans::PropertyValue> aProperties{
            comphelper::makePropertyValue(u"Unit"_ustr, GetSlideLinkKindName(rRecord.meKind)),
            comphelper::makePropertyValue(u"Id"_ustr, rRecord.maId),
            comphelper::makePropertyValue(u"Source"_ustr, rRecord.maSource),
            comphelper::makePropertyValue(u"SourceId"_ustr, rRecord.maSourceId),
            comphelper::makePropertyValue(u"Name"_ustr, rRecord.maName),
            comphelper::makePropertyValue(u"LastModifiedTime"_ustr, rRecord.maLastModifiedTime),
            comphelper::makePropertyValue(u"SourceHash"_ustr, rRecord.maSourceHash),
            comphelper::makePropertyValue(u"Slides"_ustr,
                                          comphelper::containerToSequence(rRecord.maSlides)),
            comphelper::makePropertyValue(u"Edited"_ustr, rRecord.mbEdited)
        };
        aList.push_back(
            comphelper::makePropertyValue(u"Link"_ustr + OUString::number(nLink),
                                          comphelper::containerToSequence(aProperties)));
    }
    size_t nEntry = aLinks.size();
    for (size_t nSource = 0; nSource < maSources.size(); ++nSource)
    {
        // The link to a whole presentation that took over the record of a kept source stands
        // for the source, so the two are one record.
        if (std::any_of(aLinks.begin(), aLinks.end(),
                        [this, nSource](const SlideLinkRecord& rRecord) {
                            return rRecord.meKind == SlideLinkKind::Presentation
                                   && rRecord.maId == maSources[nSource].maId;
                        }))
            continue;

        // A kept source is written as a link to a whole presentation that spans no slides.
        const std::vector<beans::PropertyValue> aProperties{
            comphelper::makePropertyValue(u"Unit"_ustr, gPresentationKindName),
            comphelper::makePropertyValue(u"Id"_ustr, maSources[nSource].maId),
            comphelper::makePropertyValue(u"Source"_ustr, maSources[nSource].maSource),
            comphelper::makePropertyValue(u"SourceId"_ustr, OUString()),
            comphelper::makePropertyValue(u"Name"_ustr, maSources[nSource].maName),
            comphelper::makePropertyValue(u"LastModifiedTime"_ustr, OUString()),
            comphelper::makePropertyValue(u"Slides"_ustr, cpo::uno::Sequence<OUString>())
        };
        aList.push_back(
            comphelper::makePropertyValue(u"Link"_ustr + OUString::number(nEntry++),
                                          comphelper::containerToSequence(aProperties)));
    }
    for (const SlideLinkOwnDesign& rOwnDesign : maOwnDesigns)
    {
        // A master page that left the document says nothing about the document any more.
        if (!mrDoc.GetPageByGuid(
                tools::Guid(OUStringToOString(rOwnDesign.maId, RTL_TEXTENCODING_ASCII_US))))
            continue;

        const std::vector<beans::PropertyValue> aProperties{
            comphelper::makePropertyValue(u"Unit"_ustr, gDesignUnitName),
            comphelper::makePropertyValue(u"Id"_ustr, rOwnDesign.maId),
            comphelper::makePropertyValue(u"Source"_ustr, rOwnDesign.maSource),
            comphelper::makePropertyValue(u"Slides"_ustr, cpo::uno::Sequence<OUString>())
        };
        aList.push_back(
            comphelper::makePropertyValue(u"Link"_ustr + OUString::number(nEntry++),
                                          comphelper::containerToSequence(aProperties)));
    }
    return comphelper::containerToSequence(aList);
}

void SlideLinkManager::SetLinksFromPropertyValues(
    const cpo::uno::Sequence<beans::PropertyValue>& rLinks)
{
    maLinks.clear();
    maSources.clear();
    maOwnDesigns.clear();

    // Records one kept source, under an identifier that is a GUID and a persistent link that is
    // readable and not listed yet, up to the number of sources a document keeps. A name that is
    // not readable is left empty, since the name only says what the source is called.
    const auto keepSource
        = [this](const OUString& rId, const OUString& rSource, const OUString& rName) {
              const OUString aId = SlideLink::NormaliseGuid(rId);
              if (aId.isEmpty() || maSources.size() >= MaxSources
                  || !SlideLink::IsReadablePersistentLink(rSource)
                  || holdsSource(maSources, rSource))
                  return false;
              maSources.push_back({ aId, rSource, getRecordableName(rName) });
              return true;
          };

    // A design of this document is one of its master pages, each one listed once, so these are
    // the master pages no design names yet.
    std::set<OUString> aUnmarkedMasters;
    for (sal_uInt16 nMaster = 0, nCount = mrDoc.GetMasterSdPageCount(PageKind::Standard);
         nMaster < nCount; ++nMaster)
    {
        if (const SdPage* pMaster = mrDoc.GetMasterSdPage(nMaster, PageKind::Standard))
            aUnmarkedMasters.insert(pMaster->GetGuid().getOUString());
    }

    for (const beans::PropertyValue& rLink : rLinks)
    {
        cpo::uno::Sequence<beans::PropertyValue> aProperties;
        rLink.Value >>= aProperties;

        SlideLinkRecord aRecord;
        OUString aUnit;
        cpo::uno::Sequence<OUString> aSlides;
        for (const beans::PropertyValue& rProp : aProperties)
        {
            if (rProp.Name == "Unit")
                rProp.Value >>= aUnit;
            else if (rProp.Name == "Id")
                rProp.Value >>= aRecord.maId;
            else if (rProp.Name == "Source")
                rProp.Value >>= aRecord.maSource;
            else if (rProp.Name == "SourceId")
                rProp.Value >>= aRecord.maSourceId;
            else if (rProp.Name == "Name")
                rProp.Value >>= aRecord.maName;
            else if (rProp.Name == "LastModifiedTime")
                rProp.Value >>= aRecord.maLastModifiedTime;
            else if (rProp.Name == "SourceHash")
                rProp.Value >>= aRecord.maSourceHash;
            else if (rProp.Name == "Slides")
                rProp.Value >>= aSlides;
            else if (rProp.Name == "Edited")
                rProp.Value >>= aRecord.mbEdited;
        }
        aRecord.maSlides = comphelper::sequenceToContainer<std::vector<OUString>>(aSlides);

        if (aUnit == gDesignUnitName)
        {
            const OUString aId = SlideLink::NormaliseGuid(aRecord.maId);
            if (!SlideLink::IsReadablePersistentLink(aRecord.maSource)
                || aUnmarkedMasters.erase(aId) == 0)
                SAL_WARN("sd", "dropping a design that names no master page of this document");
            else
                maOwnDesigns.push_back({ aId, aRecord.maSource });
            continue;
        }

        // A link to a whole presentation that spans no slides is a source the document keeps
        // with nothing linked to it yet.
        if (aUnit == gPresentationKindName && aRecord.maSlides.empty())
        {
            if (!keepSource(aRecord.maId, aRecord.maSource, aRecord.maName))
                SAL_WARN("sd", "dropping a source the document cannot keep");
            continue;
        }

        const std::optional<SlideLinkKind> oKind = ParseSlideLinkKind(aUnit);
        if (!oKind)
        {
            SAL_WARN("sd", "dropping a slide link of the unknown unit " << aUnit);
            continue;
        }
        aRecord.meKind = *oKind;

        // A link is read against the slides its unit spans once every page and section is in,
        // and a link that does not describe those slides is dropped, so the unit keeps its slides
        // alone.
        std::optional<SlideLinkRecord> oRecord = Validate(aRecord);
        // A link to a whole presentation stands for the kept source as well, under its own
        // identifier. The source stays kept when the link describes its slides no more.
        if (aRecord.meKind == SlideLinkKind::Presentation)
            keepSource(aRecord.maId, aRecord.maSource, aRecord.maName);
        if (!oRecord)
        {
            SAL_WARN("sd", "dropping the unreadable slide link of " << aRecord.maId);
            continue;
        }
        Put({ std::move(*oRecord) });
    }

    // The links and the sources read here are the ones the document starts with, so a later
    // change is announced against them.
    maAnnouncedLinks = GetHoldingKeys();
}

std::vector<OUString> SlideLinkManager::GetUnitSlides(const SlideLinkRecord& rRecord) const
{
    switch (rRecord.meKind)
    {
        case SlideLinkKind::Slide:
            if (SlideLink::GetPageIndex(mrDoc, rRecord.maId) >= 0)
                return { rRecord.maId };
            return {};
        case SlideLinkKind::Section:
        {
            const SlideSectionManager& rSections = mrDoc.GetSectionManager();
            return rSections.GetSectionPageGuids(rSections.GetSectionIndexForId(rRecord.maId));
        }
        case SlideLinkKind::Presentation:
        {
            const SlideSectionManager& rSections = mrDoc.GetSectionManager();
            std::vector<OUString> aSlides;
            for (const OUString& rSection : rRecord.maSections)
            {
                const sal_Int32 nSection = rSections.GetSectionIndexForId(rSection);
                if (nSection < 0)
                    return {};

                const std::vector<OUString> aSectionSlides
                    = rSections.GetSectionPageGuids(nSection);
                aSlides.insert(aSlides.end(), aSectionSlides.begin(), aSectionSlides.end());
            }
            return aSlides;
        }
    }
    return {};
}

bool SlideLinkManager::IsSectionRun(const std::vector<OUString>& rSections) const
{
    const SlideSectionManager& rManager = mrDoc.GetSectionManager();
    sal_Int32 nPrevious = -1;
    for (const OUString& rSection : rSections)
    {
        const sal_Int32 nSection = rManager.GetSectionIndexForId(rSection);
        if (nSection < 0 || (nPrevious >= 0 && nSection != nPrevious + 1))
            return false;
        nPrevious = nSection;
    }
    return !rSections.empty();
}

std::vector<OUString>
SlideLinkManager::GetSectionsOfSlides(const std::vector<OUString>& rSlides) const
{
    if (rSlides.empty())
        return {};

    const SlideSectionManager& rSections = mrDoc.GetSectionManager();
    const sal_Int32 nFirst = SlideLink::GetPageIndex(mrDoc, rSlides.front());
    if (nFirst < 0)
        return {};
    sal_Int32 nSection = rSections.GetSectionIndexForSlide(nFirst);
    if (nSection < 0 || rSections.GetSection(nSection).mnStartIndex != nFirst)
        return {};

    std::vector<OUString> aIds;
    sal_Int32 nCovered = 0;
    const sal_Int32 nSlideCount = static_cast<sal_Int32>(rSlides.size());
    while (nCovered < nSlideCount && nSection < rSections.GetSectionCount())
    {
        const OUString& rId = rSections.GetSection(nSection).maId;
        if (rId.isEmpty())
            return {};
        aIds.push_back(rId);
        nCovered += rSections.GetSectionSlideCount(nSection);
        ++nSection;
    }
    return nCovered == nSlideCount ? aIds : std::vector<OUString>();
}

bool SlideLinkManager::Holds(const SlideLinkRecord& rRecord) const
{
    if (rRecord.maSlides.empty() || rRecord.maSlides != GetUnitSlides(rRecord))
        return false;

    // The sections of a presentation stay one run in the order they were linked in. The slides
    // tell a section added or taken away, and the run tells a section moved within it.
    return rRecord.meKind != SlideLinkKind::Presentation || IsSectionRun(rRecord.maSections);
}

bool SlideLinkManager::Holds(const SlideLinkRecord& rRecord,
                             const std::map<OUString, sal_Int32>& rPageIndices) const
{
    if (rRecord.meKind == SlideLinkKind::Slide)
        return rRecord.maSlides.size() == 1 && rRecord.maSlides.front() == rRecord.maId
               && rPageIndices.contains(rRecord.maId);

    return Holds(rRecord);
}

std::optional<SlideLinkRecord> SlideLinkManager::Validate(const SlideLinkRecord& rRecord) const
{
    if (!SlideLink::IsReadablePersistentLink(rRecord.maSource)
        || !SlideLink::IsReadableSourceString(rRecord.maName)
        || !SlideLink::IsReadableSourceString(rRecord.maLastModifiedTime))
        return std::nullopt;

    SlideLinkRecord aRecord(rRecord);
    aRecord.maId = SlideLink::NormaliseGuid(rRecord.maId);
    if (aRecord.maId.isEmpty())
        return std::nullopt;

    // A hash of another shape says nothing about the source slide, so the link keeps none and
    // its slide is read again at the next refresh.
    if (!IsSlideContentHash(aRecord.maSourceHash))
        aRecord.maSourceHash.clear();

    for (OUString& rSlide : aRecord.maSlides)
    {
        rSlide = SlideLink::NormaliseGuid(rSlide);
        if (rSlide.isEmpty())
            return std::nullopt;
    }

    switch (aRecord.meKind)
    {
        case SlideLinkKind::Slide:
            // The source slide is found by its identifier, by its position, or by its name, so
            // the link names at least one of those.
            if (rRecord.maSourceId.startsWith("{"))
            {
                aRecord.maSourceId = SlideLink::NormaliseGuid(rRecord.maSourceId);
                if (aRecord.maSourceId.isEmpty())
                    return std::nullopt;
            }
            else if (!rRecord.maSourceId.isEmpty()
                     && SlideLink::GetNamedPosition(rRecord.maSourceId) <= 0)
                return std::nullopt;

            if (aRecord.maSourceId.isEmpty() && aRecord.maName.isEmpty())
                return std::nullopt;
            break;
        case SlideLinkKind::Section:
            // A section follows one section of the source, or the slides of the source outside
            // any section when it names none.
            if (!rRecord.maSourceId.isEmpty())
            {
                aRecord.maSourceId = SlideLink::NormaliseGuid(rRecord.maSourceId);
                if (aRecord.maSourceId.isEmpty())
                    return std::nullopt;
            }
            break;
        case SlideLinkKind::Presentation:
            // The whole source is the unit, so the link names nothing in it. The sections are
            // the ones given, or else the ones that hold the slides, as for a link read from
            // the file.
            if (!rRecord.maSourceId.isEmpty())
                return std::nullopt;
            for (OUString& rSection : aRecord.maSections)
            {
                rSection = SlideLink::NormaliseGuid(rSection);
                if (rSection.isEmpty())
                    return std::nullopt;
            }
            if (aRecord.maSections.empty())
                aRecord.maSections = GetSectionsOfSlides(aRecord.maSlides);
            if (aRecord.maSections.empty())
                return std::nullopt;
            break;
    }

    if (!Holds(aRecord))
        return std::nullopt;

    // Only a slide carries the edited mark.
    if (aRecord.meKind != SlideLinkKind::Slide)
        aRecord.mbEdited = false;

    return aRecord;
}

std::vector<SlideLinkRecord> SlideLinkManager::GetLinks() const
{
    std::vector<SlideLinkRecord> aLinks;
    if (maLinks.empty())
        return aLinks;

    const std::map<OUString, sal_Int32> aPageIndices = getPageIndices(mrDoc);
    for (const SlideLinkRecord& rRecord : maLinks)
    {
        if (Holds(rRecord, aPageIndices))
            aLinks.push_back(rRecord);
    }

    // A link that spans a slide comes before one that starts on it, so a presentation comes
    // before its first section and a section before its first slide.
    const auto aPosition = [&aPageIndices](const SlideLinkRecord& rRecord)
    {
        const auto it = aPageIndices.find(rRecord.maSlides.front());
        const sal_Int32 nIndex = it == aPageIndices.end() ? -1 : it->second;
        return std::make_pair(nIndex, getKindRank(rRecord.meKind));
    };
    std::stable_sort(aLinks.begin(), aLinks.end(),
                     [&aPosition](const SlideLinkRecord& rOne, const SlideLinkRecord& rOther)
                     { return aPosition(rOne) < aPosition(rOther); });
    return aLinks;
}

const SlideLinkRecord* SlideLinkManager::Find(SlideLinkKind eKind, std::u16string_view rId) const
{
    const OUString aId = SlideLink::NormaliseGuid(rId);
    if (aId.isEmpty())
        return nullptr;

    for (const SlideLinkRecord& rRecord : maLinks)
    {
        if (rRecord.meKind == eKind && rRecord.maId == aId)
            return Holds(rRecord) ? &rRecord : nullptr;
    }
    return nullptr;
}

OUString SlideLinkManager::GetParent(const SlideLinkRecord& rRecord) const
{
    if (rRecord.meKind == SlideLinkKind::Presentation)
        return OUString();

    // Few links span the unit, so the walk over the pages that Holds makes is the last test. A
    // slide is under the section that spans it, and under the presentation when no linked
    // section does.
    const auto aFindSpanning = [this, &rRecord](SlideLinkKind eKind)
    {
        for (const SlideLinkRecord& rCandidate : maLinks)
        {
            if (rCandidate.meKind != eKind)
                continue;

            const std::vector<OUString>& rUnits = rRecord.meKind == SlideLinkKind::Slide
                                                      ? rCandidate.maSlides
                                                      : rCandidate.maSections;
            if (contains(rUnits, rRecord.maId) && Holds(rCandidate))
                return rCandidate.maId;
        }
        return OUString();
    };

    if (rRecord.meKind == SlideLinkKind::Slide)
    {
        const OUString aSection = aFindSpanning(SlideLinkKind::Section);
        if (!aSection.isEmpty())
            return aSection;
    }
    return aFindSpanning(SlideLinkKind::Presentation);
}

void SlideLinkManager::WriteLinks(tools::JsonWriter& rJsonWriter) const
{
    const std::map<OUString, sal_Int32> aPageIndices = getPageIndices(mrDoc);
    {
        auto aLinksArray = rJsonWriter.startArray("links");
        for (const SlideLinkRecord& rRecord : GetLinks())
        {
            auto aLinkNode = rJsonWriter.startStruct();
            rJsonWriter.put("unit", GetSlideLinkKindName(rRecord.meKind));
            rJsonWriter.put("id", rRecord.maId);
            rJsonWriter.put("parent", GetParent(rRecord));
            rJsonWriter.put("source", rRecord.maSource);
            rJsonWriter.put("sourceId", rRecord.maSourceId);
            rJsonWriter.put("name", rRecord.maName);
            rJsonWriter.put("lastModifiedTime", rRecord.maLastModifiedTime);
            rJsonWriter.put("sourceHash", rRecord.maSourceHash);
            rJsonWriter.put("edited", rRecord.mbEdited);
            if (rRecord.meKind == SlideLinkKind::Slide)
            {
                if (const SdrPage* pMaster = getMasterOfSlide(mrDoc, aPageIndices, rRecord.maId))
                    rJsonWriter.put("master", pMaster->GetGuid().getOUString());
            }
            auto aSlidesArray = rJsonWriter.startArray("slides");
            for (const OUString& rSlide : rRecord.maSlides)
                rJsonWriter.putSimpleValue(rSlide);
        }
    }

    auto aSourcesArray = rJsonWriter.startArray("sources");
    for (const SlideLinkSource& rSource : maSources)
    {
        auto aSourceNode = rJsonWriter.startStruct();
        rJsonWriter.put("source", rSource.maSource);
        rJsonWriter.put("name", rSource.maName);
    }
}

bool SlideLinkManager::AddSource(const OUString& rSource, const OUString& rName)
{
    if (!SlideLink::IsReadablePersistentLink(rSource))
        return false;

    // The name only says what the source is called, so a source is kept without one. A source
    // linked as a whole goes by the name its link records, which is the one saved.
    const OUString aName = getRecordableName(rName);
    if (IsLinkedAsWhole(rSource))
        return false;

    std::optional<SlideLinkSource> oOldSource;
    SlideLinkSource aNewSource;
    size_t nPosition = maSources.size();
    const auto it = findSource(maSources, rSource);
    if (it != maSources.end())
    {
        if (it->maName == aName)
            return false;
        oOldSource = *it;
        it->maName = aName;
        aNewSource = *it;
        nPosition = it - maSources.begin();
    }
    else
    {
        if (maSources.size() >= MaxSources)
            return false;
        aNewSource = { tools::Guid(tools::Guid::Generate).getOUString(), rSource, aName };
        maSources.push_back(aNewSource);
    }

    if (mrDoc.IsUndoEnabled())
        mrDoc.AddUndo(std::make_unique<UndoSlideLinkSources>(
            mrDoc, SdResId(STR_UNDO_ADD_SLIDE_LINK_SOURCE), rSource, nPosition,
            std::move(oOldSource), std::move(aNewSource)));
    mrDoc.SetChanged();
    NotifyLinksIfChanged();
    return true;
}

bool SlideLinkManager::IsLinkedAsWhole(std::u16string_view rSource) const
{
    const std::vector<SlideLinkRecord> aLinks = GetLinks();
    return std::any_of(aLinks.begin(), aLinks.end(),
                       [&rSource](const SlideLinkRecord& rRecord) {
                           return rRecord.meKind == SlideLinkKind::Presentation
                                  && rRecord.maSource == rSource;
                       });
}

bool SlideLinkManager::RemoveSource(std::u16string_view rSource)
{
    // A source linked as a whole is kept for as long as the link holds.
    if (IsLinkedAsWhole(rSource))
        return false;

    const auto it = findSource(maSources, rSource);
    if (it == maSources.end())
        return false;
    const size_t nPosition = it - maSources.begin();
    SlideLinkSource aOldSource = std::move(*it);
    maSources.erase(it);

    if (mrDoc.IsUndoEnabled())
        mrDoc.AddUndo(std::make_unique<UndoSlideLinkSources>(
            mrDoc, SdResId(STR_UNDO_REMOVE_SLIDE_LINK_SOURCE), OUString(rSource), nPosition,
            std::move(aOldSource), std::nullopt));
    mrDoc.SetChanged();
    NotifyLinksIfChanged();
    return true;
}

void SlideLinkManager::RestoreSource(std::u16string_view rSource, size_t nPosition,
                                     const std::optional<SlideLinkSource>& rState)
{
    const auto it = findSource(maSources, rSource);
    if (!rState)
    {
        // A source linked as a whole stays kept for as long as the link holds.
        if (it != maSources.end() && !IsLinkedAsWhole(rSource))
            maSources.erase(it);
    }
    else if (it != maSources.end())
        *it = *rState;
    else if (maSources.size() < MaxSources)
        maSources.insert(maSources.begin() + std::min(nPosition, maSources.size()), *rState);
    NotifyLinksIfChanged();
}

void SlideLinkManager::Put(std::vector<SlideLinkRecord> aRecords)
{
    for (SlideLinkRecord& rRecord : aRecords)
    {
        auto it
            = std::find_if(maLinks.begin(), maLinks.end(), [&rRecord](const SlideLinkRecord& rHeld)
                           { return isSameUnit(rHeld, rRecord); });
        if (it == maLinks.end())
            maLinks.push_back(std::move(rRecord));
        else
            *it = std::move(rRecord);
    }
}

void SlideLinkManager::DropRecordsOfGoneUnits()
{
    std::erase_if(maLinks, [this](const SlideLinkRecord& rRecord)
                  { return GetUnitSlides(rRecord).empty(); });
}

void SlideLinkManager::AddUndo(std::vector<SlideLinkRecord> aOldLinks, const OUString& rComment)
{
    if (mrDoc.IsUndoEnabled())
        mrDoc.AddUndo(std::make_unique<UndoSlideLinks>(mrDoc, rComment, std::move(aOldLinks)));
}

bool SlideLinkManager::Set(std::vector<SlideLinkRecord> aRecords, const OUString& rComment)
{
    std::vector<SlideLinkRecord> aValidated;
    for (const SlideLinkRecord& rRecord : aRecords)
    {
        std::optional<SlideLinkRecord> oRecord = Validate(rRecord);
        if (!oRecord)
            return false;
        aValidated.push_back(std::move(*oRecord));
    }

    std::vector<SlideLinkRecord> aOldLinks = maLinks;
    Put(std::move(aValidated));
    AddUndo(std::move(aOldLinks), rComment);
    mrDoc.SetChanged();
    NotifyLinksIfChanged();
    return true;
}

std::vector<SlideLinkRecord> SlideLinkManager::MakeSlideRecords(
    SdDrawDocument& rSource, const std::vector<OUString>& rReadNames, sal_Int32 nFirstSlide,
    sal_Int32 nSlideCount, const std::vector<sal_Int32>& rSourcePositions,
    const OUString& rSourceName, const OUString& rLastModifiedTime) const
{
    std::vector<SlideLinkRecord> aRecords;
    if (nSlideCount <= 0 || rReadNames.size() != static_cast<size_t>(nSlideCount))
        return aRecords;

    // The run names the position of every page it inserts or of none of them.
    if (!rSourcePositions.empty() && rSourcePositions.size() != static_cast<size_t>(nSlideCount))
        return aRecords;

    for (sal_Int32 nSlide = 0; nSlide < nSlideCount; ++nSlide)
    {
        const SdPage* pPage
            = mrDoc.GetSdPage(static_cast<sal_uInt16>(nFirstSlide + nSlide), PageKind::Standard);
        if (!pPage)
            continue;

        SlideLinkRecord aRecord;
        aRecord.meKind = SlideLinkKind::Slide;
        aRecord.maId = pPage->GetGuid().getOUString();
        aRecord.maSource = rSourceName;
        aRecord.maLastModifiedTime = rLastModifiedTime;
        aRecord.maSlides = { aRecord.maId };

        if (!rSourcePositions.empty())
        {
            // The page follows the position its slide holds in the source and no one slide, so
            // an update reads whichever slide stands there.
            aRecord.maSourceId = SlideLink::MakePositionName(rSourcePositions[nSlide]);
            aRecord.maName = aRecord.maSourceId;
            aRecords.push_back(std::move(aRecord));
            continue;
        }

        bool bIsMasterPage = false;
        const sal_uInt16 nRead = rSource.GetPageByName(rReadNames[nSlide], bIsMasterPage);
        if (nRead == SDRPAGE_NOTFOUND || bIsMasterPage)
            continue;

        const SdPage* pReadPage = dynamic_cast<const SdPage*>(rSource.GetPage(nRead));
        if (!pReadPage)
            continue;

        // The page follows the slide of the source it came from, which is the slide the file was
        // written from rather than the page it holds in the file, and records the name that slide
        // has of its own. A slide with no name of its own is recorded with none, and so is one
        // whose name the record cannot keep: the identifier finds the slide, and the name is the
        // fallback for a file that lists no identifiers.
        const OUString aOriginPage = SlideLink::GetOriginPage(*pReadPage);
        const OUString aSourceSlideName = aOriginPage.isEmpty() ? rReadNames[nSlide] : aOriginPage;
        aRecord.maSourceId = pReadPage->GetGuid().getOUString();
        aRecord.maName = getOwnRecordableName(aSourceSlideName);
        aRecord.maSourceHash = getSourceHash(*pReadPage);
        aRecords.push_back(std::move(aRecord));
    }
    return aRecords;
}

bool SlideLinkManager::LinkInsertedPages(SdDrawDocument& rSource,
                                         const std::vector<OUString>& rReadNames,
                                         sal_Int32 nFirstSlide, sal_Int32 nSlideCount,
                                         const std::vector<sal_Int32>& rSourcePositions,
                                         const OUString& rSourceName,
                                         const OUString& rLastModifiedTime)
{
    std::vector<SlideLinkRecord> aRecords
        = MakeSlideRecords(rSource, rReadNames, nFirstSlide, nSlideCount, rSourcePositions,
                           rSourceName, rLastModifiedTime);
    if (aRecords.empty())
        return false;

    return Set(std::move(aRecords), SdResId(STR_UNDO_INSERTPAGES));
}

bool SlideLinkManager::LinkInsertedSection(sal_Int32 nFirstSlide, sal_Int32 nSlideCount,
                                           const SlideLinkSourceSection& rSection,
                                           const OUString& rSourceName,
                                           const OUString& rLastModifiedTime)
{
    SlideSectionManager& rSections = mrDoc.GetSectionManager();
    const std::vector<SlideSection> aSnapshot = rSections.GetSectionsSnapshot();

    const OUString aName
        = rSection.maName.isEmpty() ? SdResId(STR_DEFAULT_SLIDE_SECTION_NAME) : rSection.maName;
    if (!rSections.AddInsertedSection(nFirstSlide, nSlideCount, aName))
        return false;

    const sal_Int32 nSection = rSections.GetSectionIndexForSlide(nFirstSlide);
    SlideLinkRecord aRecord;
    aRecord.meKind = SlideLinkKind::Section;
    aRecord.maId = rSections.GetSection(nSection).maId;
    aRecord.maSource = rSourceName;
    aRecord.maSourceId = rSection.maId;
    aRecord.maName = rSection.maName;
    aRecord.maLastModifiedTime = rLastModifiedTime;
    aRecord.maSlides = rSections.GetSectionPageGuids(nSection);

    if (!Set({ aRecord }, SdResId(STR_UNDO_LINK_SLIDE_SECTION)))
    {
        rSections.RestoreSectionsSnapshot(aSnapshot);
        return false;
    }
    return true;
}

bool SlideLinkManager::LinkInsertedPresentation(SdDrawDocument& rSource, sal_Int32 nFirstSlide,
                                                sal_Int32 nSlideCount, const OUString& rFileName,
                                                const OUString& rSourceName,
                                                const OUString& rLastModifiedTime)
{
    // The sections of the source go over the slides read from it, which are every page of the
    // source in order, so the runs of the source add up to the slides.
    const std::vector<SlideSectionRun> aRuns
        = rSource.GetSectionManager().GetSlideRuns(rFileName);
    SlideSectionManager& rSections = mrDoc.GetSectionManager();
    const std::vector<SlideSection> aSnapshot = rSections.GetSectionsSnapshot();
    const std::vector<OUString> aSectionIds
        = rSections.AddInsertedSections(nFirstSlide, nSlideCount, aRuns);
    if (aSectionIds.empty())
        return false;

    // One record per section the source identifies, one for the run of its slides outside any
    // section, which names no section, and one over them all. A section the source does not
    // identify is linked to nothing.
    std::vector<SlideLinkRecord> aRecords;
    for (size_t nRun = 0; nRun < aRuns.size(); ++nRun)
    {
        const OUString aSourceId = SlideLink::NormaliseGuid(aRuns[nRun].maId);
        if (aSourceId.isEmpty() && !aRuns[nRun].mbLoose)
            continue;

        SlideLinkRecord aRecord;
        aRecord.meKind = SlideLinkKind::Section;
        aRecord.maId = aSectionIds[nRun];
        aRecord.maSource = rSourceName;
        aRecord.maSourceId = aSourceId;
        aRecord.maName = getRecordableName(aRuns[nRun].maName);
        aRecord.maLastModifiedTime = rLastModifiedTime;
        aRecord.maSlides
            = rSections.GetSectionPageGuids(rSections.GetSectionIndexForId(aRecord.maId));
        aRecords.push_back(std::move(aRecord));
    }

    SlideLinkRecord aPresentation;
    aPresentation.meKind = SlideLinkKind::Presentation;
    // The link takes over the record of the source when the document keeps it already with
    // nothing linked to it, so one record stands for the source. A second link to the same
    // source gets an identifier of its own.
    const auto itKept = findSource(maSources, rSourceName);
    const bool bTakeKept
        = itKept != maSources.end()
          && std::none_of(maLinks.begin(), maLinks.end(),
                          [&itKept](const SlideLinkRecord& rHeld) {
                              return rHeld.meKind == SlideLinkKind::Presentation
                                     && rHeld.maId == itKept->maId;
                          });
    aPresentation.maId
        = bTakeKept ? itKept->maId : tools::Guid(tools::Guid::Generate).getOUString();
    aPresentation.maSource = rSourceName;
    aPresentation.maName = rFileName;
    aPresentation.maLastModifiedTime = rLastModifiedTime;
    aPresentation.maSections = aSectionIds;
    aPresentation.maSlides = GetUnitSlides(aPresentation);
    // A source linked as a whole is kept, so it stays in the document when the link goes, also
    // when the linking is undone. The link and the kept source are announced together.
    const bool bKeepSource = itKept == maSources.end() && maSources.size() < MaxSources;
    // A source kept already goes by the name the link records from here on.
    const OUString aKeptName = itKept != maSources.end() ? itKept->maName : OUString();
    if (bKeepSource)
        maSources.push_back({ aPresentation.maId, rSourceName, aPresentation.maName });
    else if (itKept != maSources.end())
        itKept->maName = aPresentation.maName;
    aRecords.push_back(std::move(aPresentation));

    if (!Set(std::move(aRecords), SdResId(STR_UNDO_LINK_SLIDE_PRESENTATION)))
    {
        if (bKeepSource)
            maSources.pop_back();
        else if (itKept != maSources.end())
            itKept->maName = aKeptName;
        rSections.RestoreSectionsSnapshot(aSnapshot);
        return false;
    }
    return true;
}

std::optional<std::vector<OUString>>
SlideLinkManager::GetSectionReadNames(const SlideLinkRecord& rRecord, SdDrawDocument& rSource)
{
    const SlideSectionManager& rSections = rSource.GetSectionManager();
    const sal_Int32 nPageCount = rSource.GetSdPageCount(PageKind::Standard);
    sal_Int32 nStart = 0;
    sal_Int32 nEnd = 0;
    if (rRecord.maSourceId.isEmpty())
    {
        // The pages of the file outside any section sit before its first section.
        nEnd = rSections.GetSectionCount() > 0
                   ? std::min(rSections.GetSection(0).mnStartIndex, nPageCount)
                   : nPageCount;
    }
    else
    {
        const sal_Int32 nSection = rSections.GetSectionIndexForId(rRecord.maSourceId);
        if (nSection < 0)
        {
            SAL_WARN("sd",
                     "slide link refresh: the file lists no section " << rRecord.maSourceId);
            return std::nullopt;
        }
        nStart = rSections.GetSection(nSection).mnStartIndex;
        nEnd = nStart + rSections.GetSectionSlideCount(nSection);
    }

    // An empty list of names would stand for every page of the file, so a section with no slide
    // reads nothing.
    std::vector<OUString> aNames;
    for (sal_Int32 nPage = nStart; nPage < nEnd; ++nPage)
    {
        if (const SdPage* pPage
            = rSource.GetSdPage(static_cast<sal_uInt16>(nPage), PageKind::Standard))
            aNames.push_back(pPage->GetName());
    }
    if (aNames.empty())
        return std::nullopt;

    return aNames;
}

sal_Int32 SlideLinkManager::Refresh(SlideLinkKind eKind, std::u16string_view rId,
                                    const OUString& rSourceName, const OUString& rFileUrl,
                                    const OUString& rLastModifiedTime, const OUString& rName,
                                    std::vector<OString>* pNotUpdated, bool bKeepUnits,
                                    const std::vector<OUString>& rKeep)
{
    const SlideLinkRecord* pRecord = Find(eKind, rId);
    if (!pRecord || pRecord->maSource != rSourceName)
        return -1;

    if (!SlideLink::IsReadableSourceString(rName))
        return -1;

    // The update reads the slides its link spans, and keeps only slides among them.
    const std::optional<std::vector<OUString>> oKeep
        = GetSlidesToKeep(rKeep, pRecord->maSlides, rSourceName);
    if (!oKeep)
        return KeepRefused;

    // The list changes in the refresh, and the record says what the link was made with.
    std::vector<SlideLinkRecord> aSlides;
    std::vector<SlideLinkRecord> aSections;
    std::vector<SlideLinkRecord> aPresentations;
    TranslateId pUndoName = STR_UNDO_UPDATE_LINKED_SLIDES;
    switch (eKind)
    {
        case SlideLinkKind::Slide:
            aSlides.push_back(*pRecord);
            break;
        case SlideLinkKind::Section:
            aSections.push_back(*pRecord);
            pUndoName = STR_UNDO_UPDATE_LINKED_SECTION;
            break;
        case SlideLinkKind::Presentation:
            aPresentations.push_back(*pRecord);
            pUndoName = STR_UNDO_UPDATE_LINKED_PRESENTATION;
            break;
    }
    if (bKeepUnits && eKind != SlideLinkKind::Slide)
    {
        // The unit stays as it is, and the slide links it spans are read one by one.
        aSections.clear();
        aPresentations.clear();
        for (const SlideLinkRecord& rLink : GetLinks())
        {
            if (rLink.meKind == SlideLinkKind::Slide && rLink.maSource == rSourceName
                && contains(pRecord->maSlides, rLink.maId))
                aSlides.push_back(rLink);
        }
    }
    return RefreshRecords(aSlides, aSections, aPresentations, rFileUrl, rLastModifiedTime, rName,
                          pUndoName, pNotUpdated, *oKeep);
}

sal_Int32 SlideLinkManager::RefreshSource(const OUString& rSourceName, const OUString& rFileUrl,
                                          const OUString& rLastModifiedTime,
                                          std::vector<OString>* pNotUpdated, bool bKeepUnits,
                                          const std::vector<OUString>& rKeep)
{
    // The links under no other link: every presentation, every section outside a linked
    // presentation, and every slide outside a linked section or presentation. A link brings the
    // links it spans along. When the sections and the presentations stay as they are, the links
    // are every slide link, wherever it sits.
    std::vector<SlideLinkRecord> aSlides;
    std::vector<SlideLinkRecord> aSections;
    std::vector<SlideLinkRecord> aPresentations;
    for (const SlideLinkRecord& rRecord : GetLinks())
    {
        if (rRecord.maSource != rSourceName
            || (bKeepUnits ? rRecord.meKind != SlideLinkKind::Slide
                           : !GetParent(rRecord).isEmpty()))
            continue;

        switch (rRecord.meKind)
        {
            case SlideLinkKind::Slide:
                aSlides.push_back(rRecord);
                break;
            case SlideLinkKind::Section:
                aSections.push_back(rRecord);
                break;
            case SlideLinkKind::Presentation:
                aPresentations.push_back(rRecord);
                break;
        }
    }
    if (aSlides.empty() && aSections.empty() && aPresentations.empty())
        return -1;

    // The update reads the slides of every link it refreshes, and keeps only slides among them.
    std::vector<OUString> aReached;
    for (const std::vector<SlideLinkRecord>* pRecords : { &aSlides, &aSections, &aPresentations })
    {
        for (const SlideLinkRecord& rRecord : *pRecords)
            aReached.insert(aReached.end(), rRecord.maSlides.begin(), rRecord.maSlides.end());
    }
    const std::optional<std::vector<OUString>> oKeep
        = GetSlidesToKeep(rKeep, aReached, rSourceName);
    if (!oKeep)
        return KeepRefused;

    return RefreshRecords(aSlides, aSections, aPresentations, rFileUrl, rLastModifiedTime,
                          OUString(), STR_UNDO_UPDATE_LINKED_SLIDES, pNotUpdated, *oKeep);
}

std::optional<std::vector<OUString>>
SlideLinkManager::GetSlidesToKeep(const std::vector<OUString>& rKeep,
                                  const std::vector<OUString>& rReached,
                                  std::u16string_view rSourceName) const
{
    std::vector<OUString> aKeep;
    for (const OUString& rId : rKeep)
    {
        const SlideLinkRecord* pRecord = Find(SlideLinkKind::Slide, rId);
        if (!pRecord || !pRecord->mbEdited || pRecord->maSource != rSourceName
            || !contains(rReached, pRecord->maId))
        {
            SAL_WARN("sd", "slide link refresh: cannot keep the slide " << rId);
            return std::nullopt;
        }
        aKeep.push_back(pRecord->maId);
    }
    return aKeep;
}

sal_Int32 SlideLinkManager::RefreshRecords(const std::vector<SlideLinkRecord>& rSlides,
                                           const std::vector<SlideLinkRecord>& rSections,
                                           const std::vector<SlideLinkRecord>& rPresentations,
                                           const OUString& rFileUrl,
                                           const OUString& rLastModifiedTime, const OUString& rName,
                                           TranslateId pUndoName, std::vector<OString>* pNotUpdated,
                                           const std::vector<OUString>& rKeep)
{
    if (!SlideLink::IsReadableSourceString(rLastModifiedTime))
        return -1;

    // The slides come from a file on this machine, so that a refresh needs no network.
    if (!INetURLObject(rFileUrl).IsLocalFile())
    {
        SAL_WARN("sd", "slide link refresh: the slides are not staged in a file on this machine");
        return -1;
    }

    // The pages change in several steps below, and the links are announced once they are all
    // in place.
    const HoldAnnouncement aHold(*this);

    // A file staged under a name used before holds other slides this time, so the document reads
    // the file it is given now.
    mrDoc.CloseBookmarkDoc();
    SdDrawDocument* pSource = mrDoc.OpenBookmarkDoc(rFileUrl, /*bNoDialogs=*/true);
    if (!pSource)
        return -1;
    comphelper::ScopeGuard aCloseSource([this] { mrDoc.CloseBookmarkDoc(); });

    SfxUndoManager* pUndoManager = mrDoc.beginUndoAction(SdResId(pUndoName));
    comphelper::ScopeGuard aLeaveUndo([this, pUndoManager]
                                      { mrDoc.endUndoAction(/*bUndo=*/false, pUndoManager); });

    sal_Int32 nRefreshed = RefreshSlides(rSlides, *pSource, rLastModifiedTime, pNotUpdated, rKeep);
    for (const SlideLinkRecord& rSection : rSections)
    {
        // A section the file holds nothing for keeps the slides it holds, like a slide the file
        // holds nothing for, and so does a section whose slides could not be read. Both are
        // reported with the slides.
        const std::optional<std::vector<OUString>> oNames = GetSectionReadNames(rSection, *pSource);
        const sal_Int32 nCount
            = oNames ? RefreshSection(rSection, *pSource, *oNames, rLastModifiedTime, rName, rKeep)
                     : -1;
        if (nCount >= 0)
            nRefreshed += nCount;
        else
            addNotUpdated(pNotUpdated, rSection.maSlides);
    }
    for (const SlideLinkRecord& rPresentation : rPresentations)
    {
        // A presentation whose pages could not be read keeps its slides, reported the same way.
        const sal_Int32 nCount
            = RefreshPresentation(rPresentation, *pSource, rLastModifiedTime, rName, rKeep);
        if (nCount >= 0)
            nRefreshed += nCount;
        else
            addNotUpdated(pNotUpdated, rPresentation.maSlides);
    }
    return nRefreshed;
}

sal_Int32 SlideLinkManager::RefreshSlides(const std::vector<SlideLinkRecord>& rRecords,
                                          SdDrawDocument& rSource,
                                          const OUString& rLastModifiedTime,
                                          std::vector<OString>* pNotUpdated,
                                          const std::vector<OUString>& rKeep)
{
    /// One page to read again: where it stands, what it holds and what it reads.
    struct Target
    {
        sal_uInt16 mnIndex;
        OUString maId;
        OUString maSourcePage;
        OUString maRecordedName;
        OUString maSourceHash;
    };
    std::vector<Target> aTargets;
    // The slides whose source slide holds what it held when they were last read.
    std::vector<OUString> aUnchanged;
    // The slides to keep, each with its source slide in the file, or none.
    std::vector<std::pair<const SdPage*, const SdPage*>> aKept;
    // The links whose source slide the file does not hold.
    std::vector<const SlideLinkRecord*> aMissing;
    DesignUpdates aDesigns(maOwnDesigns);
    for (const SlideLinkRecord& rRecord : rRecords)
    {
        const sal_Int32 nIndex = SlideLink::GetPageIndex(mrDoc, rRecord.maId);
        if (nIndex < 0)
            continue;

        // A slide to keep stays the page it is, with its edits, whether or not the file holds its
        // source slide.
        const SdPage& rSlide
            = *mrDoc.GetSdPage(static_cast<sal_uInt16>(nIndex), PageKind::Standard);
        const SdPage* pSourcePage = findSourcePage(rSource, rRecord);
        if (contains(rKeep, rRecord.maId))
        {
            aKept.emplace_back(&rSlide, pSourcePage);
            continue;
        }

        if (!pSourcePage)
        {
            aMissing.push_back(&rRecord);
            continue;
        }

        // A slide whose source slide still has the content hash the link recorded holds that
        // content already. It stays the page it is, with the identifier it has, and the link
        // records that the source was read.
        const OUString aSourceHash = getSourceHash(*pSourcePage);
        if (!aSourceHash.isEmpty() && aSourceHash == rRecord.maSourceHash)
        {
            aUnchanged.push_back(rRecord.maId);
            continue;
        }

        // A slide whose source slide changed in its master page alone holds what its source slide
        // holds of its own already. When its master page here follows the master page of its
        // source slide, the slide takes the new design with that master page and stays the page it
        // is. A slide whose source slide uses another master page now is read again.
        if (aDesigns.add(rSlide, *pSourcePage, rRecord, aSourceHash)
            && isSameOwnContent(rRecord.maSourceHash, aSourceHash))
            continue;

        aTargets.push_back({ static_cast<sal_uInt16>(nIndex), rRecord.maId, pSourcePage->GetName(),
                             getRefreshedName(rRecord, pSourcePage->GetName()), aSourceHash });
    }
    std::sort(aTargets.begin(), aTargets.end(), [](const Target& rOne, const Target& rOther)
              { return rOne.mnIndex < rOther.mnIndex; });

    std::vector<SlideLinkRecord> aOldLinks = maLinks;
    sal_Int32 nRefreshed = 0;

    bool bTimeRecorded = false;
    for (const OUString& rId : aUnchanged)
    {
        SlideLinkRecord* pLink = findSlideRecord(maLinks, rId);
        if (pLink && pLink->maLastModifiedTime != rLastModifiedTime)
        {
            pLink->maLastModifiedTime = rLastModifiedTime;
            bTimeRecorded = true;
        }
    }

    // The link of a slide to keep records its source slide as read, so a later update finds what
    // the slide holds of its own up to date until the source slide changes again. That is part of
    // the undo step, so an undo makes the slide one to decide about again.
    std::vector<OUString> aExcluded;
    for (const Target& rTarget : aTargets)
        aExcluded.push_back(rTarget.maId);
    std::vector<OUString> aKeptIds;
    bool bKeptRecorded = false;
    for (const auto& [pSlide, pSourcePage] : aKept)
    {
        aKeptIds.push_back(pSlide->GetGuid().getOUString());
        SlideLinkRecord* pLink = findSlideRecord(maLinks, aKeptIds.back());
        if (pLink && recordKeptSlide(*pLink, *pSlide, pSourcePage, rLastModifiedTime))
            bKeptRecorded = true;
    }

    // The master pages are replaced before any slide is read, so a slide read afterwards takes
    // its master page as it is. A slide that takes the new design with its master page counts as
    // refreshed when that master page was replaced, whether the file holds its source slide or
    // not. The link of a slide to keep records the new design when another slide on its master
    // page brings it, and the slide counts for no update.
    std::vector<OUString> aFollowing;
    const sal_Int32 nFollowed = aDesigns.apply(mrDoc, rSource, maLinks, aExcluded, aKeptIds,
                                               rLastModifiedTime, aFollowing);
    nRefreshed += nFollowed;
    for (const SlideLinkRecord* pMissing : aMissing)
    {
        if (contains(aFollowing, pMissing->maId))
            continue;

        SAL_WARN("sd", "slide link refresh: the file holds no slide "
                           << pMissing->maSourceId << " and none named " << pMissing->maName);
        addNotUpdated(pNotUpdated, pMissing->maSlides);
    }

    // One resolution reads a run of slides into the pages from the position of its first one, so
    // the pages that sit next to each other are resolved together. Every resolution of its own
    // copies the styles of the file and sweeps the master pages of the whole document again.
    for (size_t nFirst = 0; nFirst < aTargets.size();)
    {
        size_t nPast = nFirst + 1;
        while (nPast < aTargets.size()
               && aTargets[nPast].mnIndex == aTargets[nPast - 1].mnIndex + 1)
            ++nPast;

        std::vector<OUString> aSourcePages;
        for (size_t nPosition = nFirst; nPosition < nPast; ++nPosition)
            aSourcePages.push_back(aTargets[nPosition].maSourcePage);

        // A resolution keeps the number of pages, so every position collected above still holds a
        // page.
        const sal_uInt16 nInsertPosition
            = mrDoc.GetSdPage(aTargets[nFirst].mnIndex, PageKind::Standard)->GetPageNum();
        mrDoc.ResolvePageLinks(aSourcePages, nInsertPosition, /*bNoDialogs=*/true,
                               /*bCopy=*/true);

        // A resolution puts the slide it read in place of the page at its position, and a page
        // read from a file holds an identifier of its own, so the identifier a position holds now
        // says whether that page was refreshed. The record takes the page read, the slide it names
        // now and the time its source was last modified, and loses the edited mark, because the
        // page holds what the source holds. The section and the presentation above take the page
        // in place of the old one.
        for (size_t nPosition = nFirst; nPosition < nPast; ++nPosition)
        {
            const Target& rTarget = aTargets[nPosition];
            SdPage* pPage = mrDoc.GetSdPage(rTarget.mnIndex, PageKind::Standard);
            if (!pPage || pPage->GetGuid().getOUString() == rTarget.maId)
                continue;

            // The page read records the file it was read from, as a page linked to a file by its
            // path does. The link lives in the record, so the page is the document's own.
            SlideLink::ClearPageReference(*pPage);

            const OUString aNewId = pPage->GetGuid().getOUString();
            for (SlideLinkRecord& rLink : maLinks)
            {
                if (rLink.meKind == SlideLinkKind::Slide && rLink.maId == rTarget.maId)
                {
                    rLink.maId = aNewId;
                    rLink.maSlides = { aNewId };
                    rLink.maName = rTarget.maRecordedName;
                    rLink.maLastModifiedTime = rLastModifiedTime;
                    rLink.maSourceHash = rTarget.maSourceHash;
                    rLink.mbEdited = false;
                }
                else if (rLink.meKind != SlideLinkKind::Slide)
                    std::replace(rLink.maSlides.begin(), rLink.maSlides.end(), rTarget.maId,
                                 aNewId);
            }
            ++nRefreshed;
        }

        nFirst = nPast;
    }

    // The links that took a new design are part of the undo step, whether or not their master
    // page was replaced, and so are the links of the slides kept.
    if (nRefreshed > 0 || !aFollowing.empty() || bKeptRecorded)
    {
        AddUndo(std::move(aOldLinks), SdResId(STR_UNDO_UPDATE_LINKED_SLIDES));
        mrDoc.SetChanged();
    }
    else if (bTimeRecorded)
    {
        // The time of a read that changed no slide is kept with the document, and is no step to
        // undo.
        mrDoc.SetChanged();
    }
    NotifyLinksIfChanged();
    return nRefreshed;
}

sal_Int32 SlideLinkManager::ReadUnitSlides(
    sal_Int32 nStart, sal_Int32 nEnd, SdDrawDocument& rSource,
    const std::vector<OUString>& rReadNames, const OUString& rSourceName,
    const OUString& rLastModifiedTime, const std::vector<OUString>& rKeep,
    std::vector<SlideLinkRecord>& rSlideRecords, std::vector<sal_Int32>& rReadIndices)
{
    rtl::Reference<SdXImpressDocument> xModel(mrDoc.getUnoModel());
    if (!xModel.is())
        return -1;
    rtl::Reference<SdDrawPagesAccess> xPages = xModel->getSdDrawPages();
    const InsertBookmarkOptions aOptions = InsertBookmarkOptions::ForSlideImport();
    // Reads the slides rNames in after the slide at nSlide, and links them. The slides keep the
    // design of the source, as a refreshed slide does.
    const auto aReadAfter
        = [&](const std::vector<OUString>& rNames, sal_Int32 nSlide) -> sal_Int32
    {
        const sal_Int32 nCount = SlideLink::InsertPages(
            mrDoc, rSource, rNames, aOptions,
            nSlide + 1 < mrDoc.GetSdPageCount(PageKind::Standard)
                ? static_cast<sal_uInt16>(2 * (nSlide + 1) + 1)
                : 0xFFFF);
        if (nCount > 0)
        {
            std::vector<SlideLinkRecord> aRecords = MakeSlideRecords(
                rSource, rNames, nSlide + 1, nCount, {}, rSourceName, rLastModifiedTime);
            rSlideRecords.insert(rSlideRecords.end(), aRecords.begin(), aRecords.end());
        }
        return nCount;
    };
    const auto aRemove = [&xPages](sal_Int32 nSlide)
    {
        cpo::uno::Reference<css::drawing::XDrawPage> xPage(xPages->getDrawPageByIndex(nSlide));
        xPages->remove(xPage);
    };

    // The slides of the run now, the link each one has to the source, and the slide that holds
    // each source slide already, by the identifier of the source slide: a slide linked to it under
    // a content hash, or a slide to keep.
    const sal_Int32 nOldCount = nEnd - nStart;
    std::vector<OUString> aOldIds(nOldCount);
    std::vector<std::optional<SlideLinkRecord>> aOldLinks(nOldCount);
    std::map<OUString, sal_Int32> aHeld;
    bool bAnyToKeep = false;
    for (sal_Int32 nOld = 0; nOld < nOldCount; ++nOld)
    {
        const SdPage* pPage
            = mrDoc.GetSdPage(static_cast<sal_uInt16>(nStart + nOld), PageKind::Standard);
        if (!pPage)
            return -1;
        aOldIds[nOld] = pPage->GetGuid().getOUString();
        const bool bToKeep = contains(rKeep, aOldIds[nOld]);
        bAnyToKeep = bAnyToKeep || bToKeep;
        const SlideLinkRecord* pLink = Find(SlideLinkKind::Slide, aOldIds[nOld]);
        if (!pLink || pLink->maSource != rSourceName)
            continue;
        aOldLinks[nOld] = *pLink;
        if (!pLink->maSourceHash.isEmpty() || bToKeep)
            aHeld.emplace(pLink->maSourceId, nOld);
    }

    // For each source slide, the slide that stays for it, or -1 for a slide to read.
    std::vector<sal_Int32> aMatch(rReadNames.size(), -1);
    std::vector<bool> aStays(nOldCount, false);
    // Each source slide in the file, with its identifier and its hash.
    std::vector<const SdPage*> aSourcePages(rReadNames.size(), nullptr);
    std::vector<OUString> aSourceIds(rReadNames.size());
    std::vector<OUString> aSourceHashes(rReadNames.size());
    DesignUpdates aDesigns(maOwnDesigns);
    bool bAllFound = true;
    for (size_t nRead = 0; nRead < rReadNames.size(); ++nRead)
    {
        bool bIsMasterPage = false;
        const sal_uInt16 nPage = rSource.GetPageByName(rReadNames[nRead], bIsMasterPage);
        const SdPage* pPage = nPage == SDRPAGE_NOTFOUND || bIsMasterPage
                                  ? nullptr
                                  : dynamic_cast<const SdPage*>(rSource.GetPage(nPage));
        if (!pPage)
        {
            bAllFound = false;
            break;
        }

        aSourcePages[nRead] = pPage;
        aSourceIds[nRead] = pPage->GetGuid().getOUString();
        aSourceHashes[nRead] = getSourceHash(*pPage);
        const auto itHeld = aHeld.find(aSourceIds[nRead]);
        if (itHeld == aHeld.end() || aStays[itHeld->second])
            continue;

        // A slide to keep stays whatever its source slide holds now. Any other slide stays when
        // its source slide holds what it held of its own, and it holds the design of its source
        // slide as well or takes the new one with its master page here.
        const sal_Int32 nOld = itHeld->second;
        const SlideLinkRecord& rHeld = *aOldLinks[nOld];
        bool bStays = contains(rKeep, aOldIds[nOld]);
        if (!bStays)
        {
            const bool bDesignFollows = aDesigns.add(
                *mrDoc.GetSdPage(static_cast<sal_uInt16>(nStart + nOld), PageKind::Standard),
                *pPage, rHeld, aSourceHashes[nRead]);
            bStays
                = isSameOwnContent(rHeld.maSourceHash, aSourceHashes[nRead])
                  && (bDesignFollows || !isDesignChanged(rHeld.maSourceHash, aSourceHashes[nRead]));
        }
        if (bStays)
        {
            aMatch[nRead] = nOld;
            aStays[nOld] = true;
        }
    }

    // Every source slide is found before any is read, so that no read fails once the first one is
    // done. A slide to keep is never replaced, so then nothing is read.
    if (!bAllFound)
    {
        if (bAnyToKeep)
        {
            SAL_WARN("sd", "slide link refresh: the file lacks a slide it lists");
            return -1;
        }
        std::fill(aMatch.begin(), aMatch.end(), -1);
        std::fill(aStays.begin(), aStays.end(), false);
    }

    // A slide to keep stays, whether or not the file holds its source slide, and its link records
    // its source slide as read. Every other slide that does not stay goes.
    std::vector<OUString> aExcluded;
    std::vector<OUString> aKeptIds;
    for (sal_Int32 nOld = 0; nOld < nOldCount; ++nOld)
    {
        if (contains(rKeep, aOldIds[nOld]))
        {
            aStays[nOld] = true;
            aKeptIds.push_back(aOldIds[nOld]);
            const auto itMatch = std::find(aMatch.begin(), aMatch.end(), nOld);
            if (SlideLinkRecord* pLink = findSlideRecord(maLinks, aOldIds[nOld]))
                recordKeptSlide(
                    *pLink,
                    *mrDoc.GetSdPage(static_cast<sal_uInt16>(nStart + nOld), PageKind::Standard),
                    itMatch == aMatch.end() ? nullptr : aSourcePages[itMatch - aMatch.begin()],
                    rLastModifiedTime);
        }
        else if (!aStays[nOld])
            aExcluded.push_back(aOldIds[nOld]);
    }

    // The master pages are replaced before any slide is read, so a slide read afterwards takes
    // its master page as it is. A slide that takes the new design with its master page counts as
    // refreshed when that master page was replaced. The link of a slide to keep records the new
    // design when another slide on its master page brings it, and the slide counts for no update.
    std::vector<OUString> aFollowing;
    const sal_Int32 nFollowed = aDesigns.apply(mrDoc, rSource, maLinks, aExcluded, aKeptIds,
                                               rLastModifiedTime, aFollowing);

    rReadIndices.clear();
    if (std::find(aStays.begin(), aStays.end(), true) == aStays.end())
    {
        // The fresh slides go in after the old ones, so they join the section the old ones are
        // in and the run always holds slides. Then the old slides go.
        const sal_Int32 nCount = aReadAfter(rReadNames, nEnd - 1);
        // A read that brought no slide in replaces nothing.
        if (nCount <= 0)
            return -1;

        for (sal_Int32 nSlide = nEnd - 1; nSlide >= nStart; --nSlide)
            aRemove(nSlide);
        for (sal_Int32 nRead = 0; nRead < nCount; ++nRead)
            rReadIndices.push_back(nRead);
        return nCount + nFollowed;
    }

    // The source slides no slide stays for are read in one go after the last slide of the run,
    // so they join the section the old slides are in. Then the slides that do not stay go.
    std::vector<OUString> aReadNames;
    for (size_t nRead = 0; nRead < rReadNames.size(); ++nRead)
    {
        if (aMatch[nRead] < 0)
            aReadNames.push_back(rReadNames[nRead]);
    }
    const sal_Int32 nReadCount = static_cast<sal_Int32>(aReadNames.size());
    if (nReadCount > 0 && aReadAfter(aReadNames, nEnd - 1) != nReadCount)
    {
        SAL_WARN("sd", "slide link refresh: a slide of the file could not be read");
        return -1;
    }

    // The slide that stands for each source slide afterwards: the slide that stays for it, or the
    // slide read for it, which come in the order of the file.
    std::vector<OUString> aStandIns;
    for (size_t nRead = 0, nNextRead = 0; nRead < rReadNames.size(); ++nRead)
    {
        aStandIns.push_back(
            aMatch[nRead] >= 0
                ? aOldIds[aMatch[nRead]]
                : mrDoc.GetSdPage(static_cast<sal_uInt16>(nEnd + nNextRead++), PageKind::Standard)
                      ->GetGuid()
                      .getOUString());
    }
    for (sal_Int32 nOld = nOldCount - 1; nOld >= 0; --nOld)
    {
        if (!aStays[nOld])
            aRemove(nStart + nOld);
    }

    // The slides stand in the order of the file. A slide to keep that holds no source slide
    // stands directly after the slide that stands for the slide before it, or first.
    std::vector<OUString> aOrder = aStandIns;
    for (sal_Int32 nOld = 0; nOld < nOldCount; ++nOld)
    {
        if (!aStays[nOld] || contains(aOrder, aOldIds[nOld]))
            continue;

        size_t nPosition = 0;
        for (sal_Int32 nBefore = nOld - 1; nBefore >= 0 && nPosition == 0; --nBefore)
        {
            OUString aStandIn = aOldIds[nBefore];
            if (!aStays[nBefore] && aOldLinks[nBefore])
            {
                const auto itSource = std::find(aSourceIds.begin(), aSourceIds.end(),
                                                aOldLinks[nBefore]->maSourceId);
                if (itSource != aSourceIds.end())
                    aStandIn = aStandIns[itSource - aSourceIds.begin()];
            }
            const auto it = std::find(aOrder.begin(), aOrder.end(), aStandIn);
            if (it != aOrder.end())
                nPosition = it - aOrder.begin() + 1;
        }
        aOrder.insert(aOrder.begin() + nPosition, aOldIds[nOld]);
    }

    // Each slide goes to its place, from the first one on, so the slides before it stand in their
    // places already. A move is no edit of the slide.
    {
        const SdDrawDocument::KeepPageLinks aKeepLinks(mrDoc);
        for (size_t nPosition = 0; nPosition < aOrder.size(); ++nPosition)
        {
            const sal_Int32 nTarget = nStart + static_cast<sal_Int32>(nPosition);
            const sal_Int32 nCurrent = SlideLink::GetPageIndex(mrDoc, aOrder[nPosition]);
            if (nCurrent > nTarget)
                moveSlideBack(mrDoc, static_cast<sal_uInt16>(nCurrent),
                              static_cast<sal_uInt16>(nTarget));
        }
    }

    // Each slide holds the source slide it stands for, or none. The other slides that stayed hold
    // what their source slides hold, as of this read.
    for (const OUString& rId : aOrder)
    {
        const auto it = std::find(aStandIns.begin(), aStandIns.end(), rId);
        const sal_Int32 nRead
            = it == aStandIns.end() ? -1 : static_cast<sal_Int32>(it - aStandIns.begin());
        rReadIndices.push_back(nRead);
        SlideLinkRecord* pLink = nRead >= 0 && aMatch[nRead] >= 0 && !contains(aKeptIds, rId)
                                     ? findSlideRecord(maLinks, rId)
                                     : nullptr;
        if (!pLink)
            continue;
        pLink->maLastModifiedTime = rLastModifiedTime;
        if (!aSourceHashes[nRead].isEmpty())
            pLink->maSourceHash = aSourceHashes[nRead];
    }
    return nReadCount + nFollowed;
}

sal_Int32 SlideLinkManager::RefreshSection(const SlideLinkRecord& rRecord, SdDrawDocument& rSource,
                                           const std::vector<OUString>& rReadNames,
                                           const OUString& rLastModifiedTime, const OUString& rName,
                                           const std::vector<OUString>& rKeep)
{
    SlideSectionManager& rSections = mrDoc.GetSectionManager();
    const sal_Int32 nSection = rSections.GetSectionIndexForId(rRecord.maId);
    rtl::Reference<SdXImpressDocument> xModel(mrDoc.getUnoModel());
    if (nSection < 0 || !xModel.is())
        return -1;

    std::vector<SlideLinkRecord> aOldLinks = maLinks;
    const OUString aPresentation = GetParent(rRecord);

    const sal_Int32 nStart = rSections.GetSection(nSection).mnStartIndex;
    const sal_Int32 nEnd = nStart + rSections.GetSectionSlideCount(nSection);
    std::vector<SlideLinkRecord> aSlideRecords;
    std::vector<sal_Int32> aReadIndices;
    const sal_Int32 nInsertedCount
        = ReadUnitSlides(nStart, nEnd, rSource, rReadNames, rRecord.maSource, rLastModifiedTime,
                         rKeep, aSlideRecords, aReadIndices);
    if (nInsertedCount < 0)
    {
        // A master page replaced before the read failed gave the slides that follow it the new
        // design in their records, and an undo of the update puts those records back with it.
        if (maLinks != aOldLinks)
            AddUndo(std::move(aOldLinks), SdResId(STR_UNDO_UPDATE_LINKED_SECTION));
        return -1;
    }

    const sal_Int32 nUpdated = rSections.GetSectionIndexForId(rRecord.maId);
    if (nUpdated < 0)
    {
        SAL_WARN("sd", "slide link refresh: the section is gone with its old slides");
        return -1;
    }

    // The section follows the name of its source section until somebody renames it here. That
    // name is the one given, or else the one the file lists for the section, since the file
    // carries the sections of its pages under the names they have in the source.
    OUString aSourceSectionName = rName;
    if (aSourceSectionName.isEmpty())
    {
        const SlideSectionManager& rSourceSections = rSource.GetSectionManager();
        const sal_Int32 nSourceSection = rSourceSections.GetSectionIndexForId(rRecord.maSourceId);
        if (nSourceSection >= 0
            && SlideLink::IsReadableSourceString(rSourceSections.GetSection(nSourceSection).maName))
            aSourceSectionName = rSourceSections.GetSection(nSourceSection).maName;
    }
    if (aSourceSectionName.isEmpty())
        aSourceSectionName = rRecord.maName;
    const OUString& rCurrentName = rSections.GetSection(nUpdated).maName;
    if (rCurrentName == rRecord.maName && !aSourceSectionName.isEmpty()
        && rCurrentName != aSourceSectionName)
    {
        if (mrDoc.IsUndoEnabled())
            mrDoc.AddUndo(
                std::make_unique<UndoSlideSection>(mrDoc, SdResId(STR_UNDO_RENAME_SLIDE_SECTION)));
        rSections.RenameSection(nUpdated, aSourceSectionName);
    }

    // The old slides are gone with their records. The section spans the fresh slides, each linked
    // to its source slide on its own as well.
    DropRecordsOfGoneUnits();
    SlideLinkRecord aSection = rRecord;
    aSection.maName = aSourceSectionName;
    aSection.maLastModifiedTime = rLastModifiedTime;
    aSection.maSlides = rSections.GetSectionPageGuids(nUpdated);
    aSlideRecords.push_back(std::move(aSection));
    Put(std::move(aSlideRecords));
    SAL_WARN_IF(!Find(SlideLinkKind::Section, rRecord.maId), "sd",
                "the updated section could not be linked again");

    // The presentation that held the section spans the fresh slides in place of the old ones.
    for (SlideLinkRecord& rLink : maLinks)
    {
        if (rLink.meKind == SlideLinkKind::Presentation && rLink.maId == aPresentation)
            rLink.maSlides = GetUnitSlides(rLink);
    }

    AddUndo(std::move(aOldLinks), SdResId(STR_UNDO_UPDATE_LINKED_SECTION));
    mrDoc.SetChanged();
    NotifyLinksIfChanged();
    return nInsertedCount;
}

sal_Int32 SlideLinkManager::RefreshPresentation(const SlideLinkRecord& rRecord,
                                                SdDrawDocument& rSource,
                                                const OUString& rLastModifiedTime,
                                                const OUString& rName,
                                                const std::vector<OUString>& rKeep)
{
    SlideSectionManager& rSections = mrDoc.GetSectionManager();
    rtl::Reference<SdXImpressDocument> xModel(mrDoc.getUnoModel());
    const sal_Int32 nFirstSection
        = rRecord.maSections.empty() ? -1
                                     : rSections.GetSectionIndexForId(rRecord.maSections.front());
    if (nFirstSection < 0 || !xModel.is())
        return -1;

    // The file is read whole: every page, in the sections the file lists, with the pages outside
    // any section first.
    const OUString aFileName = rName.isEmpty() ? rRecord.maName : rName;
    const std::vector<SlideSectionRun> aRuns
        = rSource.GetSectionManager().GetSlideRuns(aFileName);
    std::vector<OUString> aReadNames;
    for (sal_uInt16 nPage = 0, nCount = rSource.GetSdPageCount(PageKind::Standard); nPage < nCount;
         ++nPage)
    {
        if (const SdPage* pPage = rSource.GetSdPage(nPage, PageKind::Standard))
            aReadNames.push_back(pPage->GetName());
    }
    if (aRuns.empty() || aReadNames.empty())
        return -1;

    std::vector<SlideLinkRecord> aOldLinks = maLinks;
    const std::vector<SlideSection> aOldSections = rSections.GetSectionsSnapshot();

    // The slides of the presentation are made the slides of the file, and the sections of the
    // file are built over them afterwards.
    const sal_Int32 nStart = rSections.GetSection(nFirstSection).mnStartIndex;
    const sal_Int32 nEnd = nStart + static_cast<sal_Int32>(rRecord.maSlides.size());
    std::vector<SlideLinkRecord> aSlideRecords;
    std::vector<sal_Int32> aReadIndices;
    const sal_Int32 nInsertedCount
        = ReadUnitSlides(nStart, nEnd, rSource, aReadNames, rRecord.maSource, rLastModifiedTime,
                         rKeep, aSlideRecords, aReadIndices);
    const sal_Int32 nSlideCount = static_cast<sal_Int32>(aReadIndices.size());
    if (nInsertedCount < 0)
    {
        // A master page replaced before the read failed gave the slides that follow it the new
        // design in their records, and an undo of the update puts those records back with it.
        if (maLinks != aOldLinks)
            AddUndo(std::move(aOldLinks), SdResId(STR_UNDO_UPDATE_LINKED_PRESENTATION));
        return -1;
    }

    // A section of the file that is linked under the presentation keeps the identifier it has
    // here, the section of the pages outside any section among them, which names no section of
    // the source. A kept section follows the name of its source until somebody renames it
    // here. Any other section of the file is new here, a section the file lists with no
    // identifier among them, and any section of the presentation the file no longer lists goes.
    const auto aFindOldSection = [&aOldSections](const OUString& rId) -> const SlideSection*
    {
        for (const SlideSection& rSection : aOldSections)
            if (rSection.maId == rId)
                return &rSection;
        return nullptr;
    };
    const auto aFindOldLink
        = [&aOldLinks, &rRecord](const SlideSectionRun& rRun) -> const SlideLinkRecord*
    {
        const OUString aSourceId = SlideLink::NormaliseGuid(rRun.maId);
        if (aSourceId.isEmpty() && !rRun.mbLoose)
            return nullptr;

        for (const SlideLinkRecord& rLink : aOldLinks)
        {
            if (rLink.meKind == SlideLinkKind::Section && rLink.maSourceId == aSourceId
                && contains(rRecord.maSections, rLink.maId))
                return &rLink;
        }
        return nullptr;
    };

    const std::vector<SlideSection> aSectionsBetween = rSections.GetSectionsSnapshot();
    std::vector<SlideSection> aNewSections;
    for (const SlideSection& rSection : aSectionsBetween)
    {
        if (rSection.mnStartIndex < nStart)
            aNewSections.push_back(rSection);
    }

    // Each slide stands in the run of its source slide, and a kept slide that holds no source
    // slide in the run of the slide before it, or in the first run.
    std::vector<size_t> aRunOfRead;
    for (size_t nRun = 0; nRun < aRuns.size(); ++nRun)
        aRunOfRead.insert(aRunOfRead.end(),
                          static_cast<size_t>(std::max<sal_Int32>(aRuns[nRun].mnSlideCount, 0)),
                          nRun);
    std::vector<sal_Int32> aRunCounts(aRuns.size(), 0);
    size_t nRunOfSlide = 0;
    for (const sal_Int32 nRead : aReadIndices)
    {
        if (nRead >= 0)
            nRunOfSlide = o3tl::make_unsigned(nRead) < aRunOfRead.size() ? aRunOfRead[nRead]
                                                                          : aRuns.size() - 1;
        ++aRunCounts[nRunOfSlide];
    }

    std::vector<OUString> aPresentationSections;
    std::vector<SlideLinkRecord> aSectionRecords;
    sal_Int32 nRunStart = nStart;
    for (size_t nRun = 0; nRun < aRuns.size(); ++nRun)
    {
        const SlideSectionRun& rRun = aRuns[nRun];
        SlideSection aSection;
        aSection.mnStartIndex = nRunStart;
        aSection.maName = rRun.maName;
        nRunStart += aRunCounts[nRun];

        const OUString aSourceId = SlideLink::NormaliseGuid(rRun.maId);
        const SlideLinkRecord* pOldLink = aFindOldLink(rRun);
        const SlideSection* pKept = pOldLink ? aFindOldSection(pOldLink->maId) : nullptr;
        if (pKept)
        {
            aSection.maId = pKept->maId;
            if (pKept->maName != pOldLink->maName)
                aSection.maName = pKept->maName;
        }
        else
            aSection.maId = tools::Guid(tools::Guid::Generate).getOUString();

        if (rRun.mbLoose || !aSourceId.isEmpty())
        {
            SlideLinkRecord aLink;
            aLink.meKind = SlideLinkKind::Section;
            aLink.maId = aSection.maId;
            aLink.maSource = rRecord.maSource;
            aLink.maSourceId = aSourceId;
            aLink.maName = getRecordableName(rRun.maName);
            aLink.maLastModifiedTime = rLastModifiedTime;
            aSectionRecords.push_back(std::move(aLink));
        }
        aPresentationSections.push_back(aSection.maId);
        aNewSections.push_back(std::move(aSection));
    }
    for (const SlideSection& rSection : aSectionsBetween)
    {
        if (rSection.mnStartIndex >= nStart + nSlideCount)
            aNewSections.push_back(rSection);
    }
    rSections.RestoreSectionsSnapshot(aNewSections);
    if (mrDoc.IsUndoEnabled())
        mrDoc.AddUndo(std::make_unique<UndoSlideSection>(
            mrDoc, SdResId(STR_UNDO_UPDATE_LINKED_PRESENTATION), aSectionsBetween));

    // The old slides are gone with their records, and so is every section the file no longer
    // lists. The presentation spans the fresh sections and slides, each linked on its own as
    // well.
    DropRecordsOfGoneUnits();
    for (SlideLinkRecord& rLink : aSectionRecords)
        rLink.maSlides = rSections.GetSectionPageGuids(rSections.GetSectionIndexForId(rLink.maId));
    SlideLinkRecord aPresentation = rRecord;
    aPresentation.maName = aFileName;
    aPresentation.maLastModifiedTime = rLastModifiedTime;
    aPresentation.maSections = std::move(aPresentationSections);
    aPresentation.maSlides = GetUnitSlides(aPresentation);
    aSlideRecords.insert(aSlideRecords.end(), aSectionRecords.begin(), aSectionRecords.end());
    aSlideRecords.push_back(std::move(aPresentation));
    Put(std::move(aSlideRecords));
    SAL_WARN_IF(!Find(SlideLinkKind::Presentation, rRecord.maId), "sd",
                "the updated presentation could not be linked again");

    AddUndo(std::move(aOldLinks), SdResId(STR_UNDO_UPDATE_LINKED_PRESENTATION));
    mrDoc.SetChanged();
    NotifyLinksIfChanged();
    return nInsertedCount;
}

bool SlideLinkManager::MarkEdited(std::u16string_view rSlideId)
{
    const SlideLinkRecord* pRecord = Find(SlideLinkKind::Slide, rSlideId);
    if (!pRecord)
        return false;
    if (pRecord->mbEdited)
        return true;

    std::vector<SlideLinkRecord> aOldLinks = maLinks;
    findSlideRecord(maLinks, pRecord->maId)->mbEdited = true;

    AddUndo(std::move(aOldLinks), SdResId(STR_UNDO_EDIT_LINKED_SLIDE));
    mrDoc.SetChanged();
    NotifyLinksIfChanged();
    return true;
}

bool SlideLinkManager::Break(SlideLinkKind eKind, std::u16string_view rId, bool bDeep)
{
    const SlideLinkRecord* pRecord = Find(eKind, rId);
    if (!pRecord)
        return false;

    const SlideLinkRecord aRecord = *pRecord;
    std::vector<SlideLinkRecord> aOldLinks = maLinks;

    std::erase_if(maLinks,
                  [&aRecord](const SlideLinkRecord& rHeld) { return isSameUnit(rHeld, aRecord); });

    // The sections and the slides a link spans keep their own links unless they are asked off
    // as well.
    if (bDeep && aRecord.meKind != SlideLinkKind::Slide)
    {
        std::erase_if(maLinks,
                      [&aRecord](const SlideLinkRecord& rHeld)
                      {
                          switch (rHeld.meKind)
                          {
                              case SlideLinkKind::Slide:
                                  return contains(aRecord.maSlides, rHeld.maId);
                              case SlideLinkKind::Section:
                                  return contains(aRecord.maSections, rHeld.maId);
                              case SlideLinkKind::Presentation:
                                  return false;
                          }
                          return false;
                      });
    }

    TranslateId pUndoName = STR_UNDO_BREAK_SLIDE_LINK;
    switch (eKind)
    {
        case SlideLinkKind::Slide:
            break;
        case SlideLinkKind::Section:
            pUndoName = STR_UNDO_UNLINK_SLIDE_SECTION;
            break;
        case SlideLinkKind::Presentation:
            pUndoName = STR_UNDO_UNLINK_SLIDE_PRESENTATION;
            break;
    }
    AddUndo(std::move(aOldLinks), SdResId(pUndoName));
    mrDoc.SetChanged();
    NotifyLinksIfChanged();
    return true;
}

bool SlideLinkManager::MarkOwnDesign(const SdPage& rMaster)
{
    if (maLinks.empty() || !rMaster.IsMasterPage() || rMaster.GetPageKind() != PageKind::Standard
        || findOwnDesign(maOwnDesigns, rMaster) != maOwnDesigns.end())
        return false;

    // The source of a slide on the master page that is linked to its source slide is the source
    // the master page came from.
    const std::map<OUString, sal_Int32> aPageIndices = getPageIndices(mrDoc);
    const auto itLink = std::find_if(
        maLinks.begin(), maLinks.end(),
        [this, &aPageIndices, &rMaster](const SlideLinkRecord& rRecord)
        {
            return rRecord.meKind == SlideLinkKind::Slide && Holds(rRecord, aPageIndices)
                   && getMasterOfSlide(mrDoc, aPageIndices, rRecord.maId) == &rMaster;
        });
    if (itLink == maLinks.end())
        return false;

    std::vector<SlideLinkOwnDesign> aOldOwnDesigns = maOwnDesigns;
    maOwnDesigns.push_back({ rMaster.GetGuid().getOUString(), itLink->maSource });
    if (mrDoc.IsUndoEnabled())
        mrDoc.AddUndo(std::make_unique<UndoSlideLinkOwnDesigns>(mrDoc, std::move(aOldOwnDesigns)));
    mrDoc.SetChanged();
    return true;
}

void SlideLinkManager::ForgetOwnDesign(const SdPage& rMaster)
{
    // A copy of the master page made while pages are read in carries its identifier too, and
    // the master page is still in the document then.
    const auto it = findOwnDesign(maOwnDesigns, rMaster);
    if (it == maOwnDesigns.end() || mrDoc.GetPageByGuid(rMaster.GetGuid()))
        return;

    std::vector<SlideLinkOwnDesign> aOldOwnDesigns = maOwnDesigns;
    maOwnDesigns.erase(it);
    ::sd::DrawDocShell* pDocShell = mrDoc.GetDocSh();
    SfxUndoManager* pUndoManager = pDocShell ? pDocShell->GetUndoManager() : nullptr;
    if (mrDoc.IsUndoEnabled() && pUndoManager && pUndoManager->IsInListAction())
        mrDoc.AddUndo(std::make_unique<UndoSlideLinkOwnDesigns>(mrDoc, std::move(aOldOwnDesigns)));
}

void SlideLinkManager::RestoreOwnDesigns(std::vector<SlideLinkOwnDesign> aOwnDesigns)
{
    maOwnDesigns = std::move(aOwnDesigns);
}

std::vector<OUString> SlideLinkManager::GetHoldingKeys() const
{
    // The list names the master page of each linked slide, so a slide that takes another master
    // page changes the list. The slides are looked up only in a document that holds links.
    std::vector<OUString> aKeys;
    if (!maLinks.empty())
    {
        const std::map<OUString, sal_Int32> aPageIndices = getPageIndices(mrDoc);
        for (const SlideLinkRecord& rRecord : GetLinks())
        {
            const SdrPage* pMaster = rRecord.meKind == SlideLinkKind::Slide
                                         ? getMasterOfSlide(mrDoc, aPageIndices, rRecord.maId)
                                         : nullptr;
            aKeys.push_back(pMaster ? makeKey(rRecord) + ":" + pMaster->GetGuid().getOUString()
                                    : makeKey(rRecord));
        }
    }
    for (const SlideLinkSource& rSource : maSources)
        aKeys.push_back(makeKey(rSource));
    return aKeys;
}

void SlideLinkManager::NotifyLinksIfChanged()
{
    // An operation that holds the announcement back announces when it ends.
    if (mnAnnouncementsHeld > 0)
        return;

    std::vector<OUString> aKeys = GetHoldingKeys();
    if (aKeys == maAnnouncedLinks)
        return;

    maAnnouncedLinks = std::move(aKeys);
    mrDoc.NotifyViews(COKitCallbackType::SLIDE_LINKS_CHANGED, OString());
}

SlideLinkManager::HoldAnnouncement::HoldAnnouncement(SlideLinkManager& rManager)
    : mrManager(rManager)
{
    ++mrManager.mnAnnouncementsHeld;
}

SlideLinkManager::HoldAnnouncement::~HoldAnnouncement()
{
    if (--mrManager.mnAnnouncementsHeld == 0)
        mrManager.NotifyLinksIfChanged();
}

void SlideLinkManager::RestoreSnapshot(std::vector<SlideLinkRecord> aLinks)
{
    // The list reports what each link records, such as the content hash of its source slide,
    // and an undo or a redo can change that while every link stays in place. The list is
    // announced whenever the records change.
    if (aLinks != maLinks)
        maAnnouncedLinks.clear();
    maLinks = std::move(aLinks);
    NotifyLinksIfChanged();
}

} // namespace sd

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
