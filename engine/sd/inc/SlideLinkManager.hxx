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

#include <map>
#include <optional>
#include <string_view>
#include <vector>

#include <com/sun/star/beans/PropertyValue.hpp>
#include <cpo/uno/Sequence.hxx>
#include <rtl/ustring.hxx>
#include <sal/types.h>
#include <unotools/resmgr.hxx>

#include "sddllapi.h"

namespace tools
{
class JsonWriter;
}
class SdDrawDocument;
class SdPage;

namespace sd
{
/// The unit of a source document a link holds a copy of.
enum class SlideLinkKind
{
    Slide,
    Section,
    Presentation
};

/// The name a kind goes by outside the document: "slide", "section" or "presentation".
SD_DLLPUBLIC OUString GetSlideLinkKindName(SlideLinkKind eKind);

/// The kind named rName, or nothing when rName names no kind.
SD_DLLPUBLIC std::optional<SlideLinkKind> ParseSlideLinkKind(std::u16string_view rName);

/** A run of consecutive slides of this document that holds a copy of one unit of a source
    document: one slide of the source, one section of it, or the whole presentation.

    Every identifier is a GUID in braced form, the form a slide keeps its own identifier in.
*/
struct SlideLinkRecord
{
    SlideLinkKind meKind = SlideLinkKind::Slide;
    /// The unit of this document that holds the copy: the identifier of the page for a slide, the
    /// identifier of the section for a section, an identifier of its own for a presentation.
    OUString maId;
    /// The source document, as the user knows it: the persistent link the storage resolves.
    OUString maSource;
    /// The unit in the source. For a slide, the identifier of the source slide, or the name a
    /// slide holds by its position when the link follows a position of the source rather than one
    /// slide. For a section, the identifier of the source section, or empty for a section that
    /// holds the slides of the source outside any section. Empty for a presentation, which is
    /// the whole source.
    OUString maSourceId;
    /// The name of the unit in the source when it was last read: the name of the source slide,
    /// empty for a slide that has no name of its own, the name of the source section, or the name
    /// of the source document for a presentation and for a section of the slides outside any
    /// section.
    OUString maName;
    /// The time the source document was last modified when the unit was last read, as the
    /// integrator reported it. Empty when no time was reported.
    OUString maLastModifiedTime;
    /// The content hash the source slide had when it was last read, as ComputeSlideContentHashes
    /// makes it: 64 hexadecimal digits. Empty when the source reported none, and for a section
    /// and a presentation.
    OUString maSourceHash;
    /// The identifiers of the slides of this document the link spans, in slide order: the one page
    /// of a slide, the pages of the section, the pages of every section of the presentation.
    std::vector<OUString> maSlides;
    /// The identifiers of the sections of this document a presentation spans, in section order,
    /// one run of consecutive sections. Empty for a slide and for a section. The sections are
    /// not saved with the link: a presentation read from the file spans the sections that hold
    /// the slides it lists.
    std::vector<OUString> maSections;
    /// Whether somebody edited the slide here after its source slide was last read. Only the link
    /// of a slide holds the mark.
    bool mbEdited = false;

    bool operator==(const SlideLinkRecord&) const = default;
};

/// The section of a source document a run of inserted pages makes up.
struct SlideLinkSourceSection
{
    /// The identifier of the section in the source, in braced form.
    OUString maId;
    /// The name of the section in the source.
    OUString maName;
};

/// A source document the document keeps on its own, whether or not a link reads from it.
struct SlideLinkSource
{
    /// The identifier of the record, a GUID in braced form made when the source was recorded,
    /// the way a link to a whole presentation gets an identifier of its own.
    OUString maId;
    /// The source document, as the user knows it: the persistent link the storage resolves.
    OUString maSource;
    /// The name of the source document when it was recorded. Empty when none was given.
    OUString maName;

    bool operator==(const SlideLinkSource&) const = default;
};

/// A master page of the document that was edited here, so that it follows the master page of its
/// source document no more.
struct SlideLinkOwnDesign
{
    /// The identifier of the master page, in braced form. The master page of the source carries
    /// the same identifier.
    OUString maId;
    /// The source document the master page came from, as the user knows it: the persistent link
    /// the storage resolves.
    OUString maSource;

    bool operator==(const SlideLinkOwnDesign&) const = default;
};

/** Owns every link of the document to a unit of a source document, whatever its kind.

    A link holds while its span is what it was made with: the one page for a slide, the same
    slides in the same order for a section, the same sections in the same order spanning the
    same slides for a presentation. A link whose span changed is reported no more and is not
    saved, and an undo that gives the span back makes it hold again. Links nest: the slides of a
    linked section are linked to their source slides on their own, under the section, and the
    sections of a linked presentation are linked to their source sections on their own, under
    the presentation. A slide losing its own link does not end the section's, and a section
    losing its own link does not end the presentation's.

    The links are saved with the document as the SlideLinks property of the model, a sequence of
    one property value sequence per link that holds, with the fields of SlideLinkRecord under
    the names Unit, Id, Source, SourceId, Name, LastModifiedTime, SourceHash, Slides and Edited.

    The manager also keeps a list of source documents, each recorded once by its persistent
    link with the name it had then. A kept source stands on its own: it needs no link that
    reads from it, and it stays when the last link to it goes. A kept source is saved in the
    SlideLinks property after the links as a link to a whole presentation that spans no
    slides: the unit "presentation" under the name Unit, the fields of SlideLinkSource under
    the names Id, Source and Name, and an empty Slides. A link to the whole of a kept source
    takes over that record: it holds under the identifier of the kept source, and while it
    holds the two are saved as the one link. A source linked as a whole is kept from then on,
    so the record with no slides is saved again once the link is taken off or holds no more.

    A master page brought in with linked slides carries the identifier of the master page of
    its source, and follows that master page until it is edited here. The manager keeps the
    master pages that were edited here, the document's own designs. Each one is saved in the
    SlideLinks property after the kept sources, while the document holds the master page, as a
    link of the unit "design" that spans no slides: the fields of SlideLinkOwnDesign under the
    names Id and Source.
*/
class SD_DLLPUBLIC SlideLinkManager
{
public:
    explicit SlideLinkManager(SdDrawDocument& rDoc);

    /// The links that hold and the kept sources, as the SlideLinks property holds them.
    cpo::uno::Sequence<css::beans::PropertyValue> GetLinksAsPropertyValues() const;

    /** Takes the links and the kept sources of the SlideLinks property in place of every link
        and every source held now.

        A link that does not describe the slides it finds, or that holds a value of a shape the
        record cannot keep, is dropped. A link to a whole presentation that lists no slides is
        a kept source. It is dropped when its identifier is no GUID, when its persistent link
        is unreadable or listed already, and beyond the number of sources a document keeps. A
        source with an unreadable name is kept with no name.
    */
    void SetLinksFromPropertyValues(const cpo::uno::Sequence<css::beans::PropertyValue>& rLinks);

    /** The links that hold, in document order: a presentation before the sections it spans, a
        section before the slides it spans, and the links of one kind by the position of their
        first slide.
    */
    std::vector<SlideLinkRecord> GetLinks() const;

    /// The link of kind eKind to the unit rId of this document, when it holds.
    const SlideLinkRecord* Find(SlideLinkKind eKind, std::u16string_view rId) const;

    /** The identifier of the innermost holding link that spans the slides of rRecord, empty for
        none: for a slide, the section that spans it, or else the presentation that spans it; for
        a section, the presentation that spans it.
    */
    OUString GetParent(const SlideLinkRecord& rRecord) const;

    /** Writes the links that hold:

        {"links":[{"unit":"<slide|section|presentation>","id":"<id>","parent":"<id>",
                   "source":"<source>","sourceId":"<id>","name":"<name>",
                   "lastModifiedTime":"<time>","sourceHash":"<hash>","master":"<id>",
                   "edited":<true|false>,"slides":["<part>",...]},...],
         "sources":[{"source":"<source>","name":"<name>"},...]}

        The links are one flat array in document order, a presentation before its sections and
        a section before its slides. A part is the identifier the page holds now, and the parent
        is the innermost link that spans the unit, or empty. The master is the identifier of the
        master page a linked slide uses, and a section and a presentation have none. Edited is
        true for a slide that somebody edited here after its source slide was last read. The
        sources are the kept sources, in the order they were recorded.
    */
    void WriteLinks(tools::JsonWriter& rJsonWriter) const;

    /** Makes every link of rRecords hold, in place of the link of the same kind and unit when
        there is one. One undo action with the comment rComment.

        A record is taken as it is given when it holds now: its slides are the slides its unit
        spans, its identifiers are valid, and its name and time are readable. The identifiers
        are kept in braced form.

        @return true when every record was taken, false when one was refused and none was taken.
    */
    bool Set(std::vector<SlideLinkRecord> aRecords, const OUString& rComment);

    /** Links the nSlideCount slides from nFirstSlide on, read from the pages rReadNames of
        rSource in that order, each to the slide of rSourceName it came from.

        rSourcePositions, when it names any, names the position each page's slide holds in the
        source, counted from one, one for every page: a page given a position follows that
        position rather than one slide. Otherwise each page follows the identifier of the slide it
        was read from, and records the name that slide holds in the writing document. One undo
        action.
    */
    bool LinkInsertedPages(SdDrawDocument& rSource, const std::vector<OUString>& rReadNames,
                           sal_Int32 nFirstSlide, sal_Int32 nSlideCount,
                           const std::vector<sal_Int32>& rSourcePositions,
                           const OUString& rSourceName, const OUString& rLastModifiedTime);

    /** Adds a section for the nSlideCount slides from nFirstSlide on, named after rSection,
        linked to that section of rSourceName. The slides are linked already, each to its source
        slide. The section and its link each record an undo action.

        @return true when the section was added and linked, false when nothing changed.
    */
    bool LinkInsertedSection(sal_Int32 nFirstSlide, sal_Int32 nSlideCount,
                             const SlideLinkSourceSection& rSection, const OUString& rSourceName,
                             const OUString& rLastModifiedTime);

    /** Adds the sections of rSource over the nSlideCount slides from nFirstSlide on, which were
        read from every page of rSource in order, and links them and the run as a whole to
        rSourceName, the presentation named rFileName there.

        One section goes in per section of rSource, named after it and linked to it when rSource
        identifies it. The slides of rSource that sit in no section go into one section named
        rFileName at the start, linked to nothing of its own. The slides are linked already,
        each to its source slide. The sections and the links each record an undo action.

        @return true when the sections were added and the presentation linked, false when
                nothing changed.
    */
    bool LinkInsertedPresentation(SdDrawDocument& rSource, sal_Int32 nFirstSlide,
                                  sal_Int32 nSlideCount, const OUString& rFileName,
                                  const OUString& rSourceName, const OUString& rLastModifiedTime);

    /** Replaces the span of one link with what the file at rFileUrl holds for its unit.

        rFileUrl is a file on this machine, named by a file: URL, holding a presentation the
        source wrote out. A slide link takes the slide it follows: by identifier, by position, or
        by name. A section link takes the slides of the section the file lists under the
        identifier of the source section, in order, or the pages of the file outside any
        section for a section that names no section of the source. A presentation link takes
        every page and every section of the file: a section linked under the presentation
        already, the one of the pages outside any section among them, is read again in place and
        keeps its identifier here, a section new to the file comes in, and a section the file no
        longer lists goes. A slide of a section or a presentation that is linked to its source
        slide under the content hash the file records for that slide stays the page it is. Each
        page read is a page of its own with an identifier of its own, and a section and a
        presentation keep their own identifiers.

        A master page here follows the master page of a source slide when it carries the
        identifier of that master page. A slide whose source slide changed in its master page
        alone stays the page it is when its master page here follows the one of its source slide,
        and is read again otherwise. A changed master page here that follows the source and was
        not edited here is replaced in place by the master page of the file, under its name here,
        before any slide is read: every slide that uses it takes the new design, and a slide read
        afterwards takes it as it is. Every slide link to the same source on such a master page
        that recorded the design it held records the new design, whether the file holds its
        source slide or not, so one slide of the file on each changed master page is enough.

        A section takes the name rName when its own name is still the name the source section
        had, a presentation records rName as the name of the source document and gives it to the
        section of the pages outside any section the same way, and rLastModifiedTime is recorded
        either way. A unit the file holds nothing for, or whose slides could not be read, keeps
        the slides it holds. A slide read again holds what its source slide holds, so its link
        loses the edited mark, and a slide that stays keeps it. One undo step.

        With bKeepUnits a section and a presentation keep the slides and the sections they
        hold, and each slide link to rSourceName they span is read as a slide link is. The file
        then holds the source slides that changed in what they hold of their own, and one slide
        on each master page that changed.

        rKeep names, by their identifiers, the slides that stay as they are: each one a slide
        linked to rSourceName and marked as edited, which the link spans. A kept slide keeps its
        page, its identifier and its mark, and is never reported as not updated. Its link
        records the content hash the file holds for its source slide and rLastModifiedTime, so a
        later update reads it only when its source slide changes again. In a section or a
        presentation it stands in the place of its source slide among the slides of the file,
        and one whose source slide the file does not hold stands directly after the slide that
        stood before it, or first in the unit.

        @param pNotUpdated takes the identifier of every slide the file held nothing for or
               could not read, and that took no new design either.
        @return the number of slides replaced, and of linked slides that stayed and whose
                master page was replaced, which leaves the kept slides out. KeepRefused when a
                slide of rKeep is not one the update can keep. -1 for a link that does not hold
                or is not linked to rSourceName, a file that is no local file, a name or time
                that is not readable, or a file that could not be read.
    */
    sal_Int32 Refresh(SlideLinkKind eKind, std::u16string_view rId, const OUString& rSourceName,
                      const OUString& rFileUrl, const OUString& rLastModifiedTime,
                      const OUString& rName, std::vector<OString>* pNotUpdated = nullptr,
                      bool bKeepUnits = false, const std::vector<OUString>& rKeep = {});

    /** Refresh for every link of rSourceName that is under no other link, from one file, in one
        undo step. With bKeepUnits it is Refresh for every slide link of rSourceName, under
        another link or not, and every section and presentation stays as it is. rKeep is as for
        Refresh, for the slides those links span.

        @return the number of slides replaced, KeepRefused when a slide of rKeep is not one the
                update can keep, or -1 when no link of the source holds, when the file is no
                local file, or when it could not be read.
    */
    sal_Int32 RefreshSource(const OUString& rSourceName, const OUString& rFileUrl,
                            const OUString& rLastModifiedTime,
                            std::vector<OString>* pNotUpdated = nullptr, bool bKeepUnits = false,
                            const std::vector<OUString>& rKeep = {});

    /// What Refresh and RefreshSource answer when a slide they are asked to keep is not one the
    /// update can keep. Nothing changes then.
    static constexpr sal_Int32 KeepRefused = -2;

    /** Marks the link of the slide rSlideId as edited. The link still names its source slide.
        One undo action, and undoing it takes the mark off. A link that is marked already
        records no undo action.

        @return true when the slide has a link that holds, and the link is marked now.
    */
    bool MarkEdited(std::u16string_view rSlideId);

    /** Takes the link of kind eKind to the unit rId off. The unit keeps its slides and its
        sections and becomes the document's own. With bDeep, every link beneath comes off as
        well. One undo action, and undoing it gives them all back.

        @return true when the link held and is off now.
    */
    bool Break(SlideLinkKind eKind, std::u16string_view rId, bool bDeep);

    /// The kept sources, in the order they were recorded.
    const std::vector<SlideLinkSource>& GetSources() const { return maSources; }

    /// The most sources a document keeps.
    static constexpr size_t MaxSources = 64;

    /** Keeps the source document rSource under the name rName, or with no name when rName is
        not readable. A source kept already takes the name when it differs. One undo action.

        @return true when the list of kept sources changed, false when rSource is not readable,
                when the source is kept under that name already, when a link to the whole
                source holds, which then gives the source its name, or when the document keeps
                MaxSources sources.
    */
    bool AddSource(const OUString& rSource, const OUString& rName);

    /** Keeps the source document rSource no more. The links that read from it stay as they
        are. One undo action.

        @return true when the source was kept and is not now. False as well while a link to the
                whole source holds, since that link keeps the source.
    */
    bool RemoveSource(std::u16string_view rSource);

    /** Puts the kept record of the source document rSource in the state rState, with no undo
        action. An empty state means the source is not kept. A source that is kept again goes to
        the place nPosition in the list, or to the end when the list is shorter. The other kept
        sources stay as they are, and a source linked as a whole stays kept.
    */
    void RestoreSource(std::u16string_view rSource, size_t nPosition,
                       const std::optional<SlideLinkSource>& rState);

    /** Marks the master page rMaster as the document's own design when it is the master page of
        a slide that is linked to its source slide, so that an update leaves it as it is from
        then on. One undo action.

        @return true when the master page is marked now and was not before.
    */
    bool MarkOwnDesign(const SdPage& rMaster);

    /** Takes the mark of the document's own design off the master page rMaster, which left the
        document. One undo action when the page left in an undo step, so that an undo of that
        step gives the mark back with the page.
    */
    void ForgetOwnDesign(const SdPage& rMaster);

    /// The master pages marked as the document's own design, in the order they were marked.
    const std::vector<SlideLinkOwnDesign>& GetOwnDesigns() const { return maOwnDesigns; }

    /// Puts aOwnDesigns in place of the master pages marked now, with no undo action.
    void RestoreOwnDesigns(std::vector<SlideLinkOwnDesign> aOwnDesigns);

    /** Announces the link list as changed when the links that hold, or the kept sources, are
        not the ones they were at the last announcement.
    */
    void NotifyLinksIfChanged();

    /// Every record, holding or not, as it is.
    std::vector<SlideLinkRecord> GetSnapshot() const { return maLinks; }

    /// Puts the records of a snapshot back in place of every record held now, and announces the
    /// link list as changed when any record differs from the one it replaces.
    void RestoreSnapshot(std::vector<SlideLinkRecord> aLinks);

    /** Holds the announcement of the links back while it lives, for an operation that changes
        pages and records in several steps, and announces once when the last hold ends.
    */
    class HoldAnnouncement
    {
    public:
        explicit HoldAnnouncement(SlideLinkManager& rManager);
        ~HoldAnnouncement();
        HoldAnnouncement(const HoldAnnouncement&) = delete;
        HoldAnnouncement& operator=(const HoldAnnouncement&) = delete;

    private:
        SlideLinkManager& mrManager;
    };

private:
    SdDrawDocument& mrDoc;
    std::vector<SlideLinkRecord> maLinks;
    /// The kept sources, in the order they were recorded, each persistent link once.
    std::vector<SlideLinkSource> maSources;
    /// The master pages that were edited here, in the order they were marked. An update leaves
    /// such a master page as it is.
    std::vector<SlideLinkOwnDesign> maOwnDesigns;
    /// The keys of GetHoldingKeys when the link list was last announced as changed.
    std::vector<OUString> maAnnouncedLinks;
    /// How many operations hold the announcement back now. Zero when nothing does.
    sal_Int32 mnAnnouncementsHeld = 0;

    /// Whether rRecord spans the slides its unit holds now, and for a presentation whether its
    /// sections are still one run in the order it lists them.
    bool Holds(const SlideLinkRecord& rRecord) const;

    /// Holds, with the index of every page of the document by identifier in rPageIndices.
    bool Holds(const SlideLinkRecord& rRecord,
               const std::map<OUString, sal_Int32>& rPageIndices) const;

    /// The identifiers of the slides the unit of rRecord spans now, empty when the unit is gone:
    /// the page, the section, or any section of the presentation.
    std::vector<OUString> GetUnitSlides(const SlideLinkRecord& rRecord) const;

    /// Whether the sections rSections sit next to each other in the document in that order.
    bool IsSectionRun(const std::vector<OUString>& rSections) const;

    /// The identifiers of the sections that make up the run of slides rSlides, in order: the
    /// first section starts on the first slide and the last ends on the last. Empty when the
    /// slides are not whole sections, or when one of those sections has no identifier.
    std::vector<OUString> GetSectionsOfSlides(const std::vector<OUString>& rSlides) const;

    /// rRecord with its identifiers in braced form, or nothing when rRecord is one that cannot
    /// hold. A presentation that lists no sections takes the sections that hold its slides.
    std::optional<SlideLinkRecord> Validate(const SlideLinkRecord& rRecord) const;

    /// Whether a link to the whole of the source document rSource holds.
    bool IsLinkedAsWhole(std::u16string_view rSource) const;

    /// The kind, the identifier and the edited mark of every link that holds, with the master page
    /// its slide uses for a slide link, in document order, followed by the persistent link and the
    /// name of every kept source.
    std::vector<OUString> GetHoldingKeys() const;

    /// The records of the slides nFirstSlide on, each linked to the slide of rSource it was read
    /// from. See LinkInsertedPages.
    std::vector<SlideLinkRecord> MakeSlideRecords(SdDrawDocument& rSource,
                                                  const std::vector<OUString>& rReadNames,
                                                  sal_Int32 nFirstSlide, sal_Int32 nSlideCount,
                                                  const std::vector<sal_Int32>& rSourcePositions,
                                                  const OUString& rSourceName,
                                                  const OUString& rLastModifiedTime) const;

    /// Puts rRecords in place of the records of the same kind and unit, or adds them.
    void Put(std::vector<SlideLinkRecord> aRecords);

    /// Drops every record whose unit is gone from the document.
    void DropRecordsOfGoneUnits();

    /// Records an undo action that puts aOldLinks back, when undo is on.
    void AddUndo(std::vector<SlideLinkRecord> aOldLinks, const OUString& rComment);

    /** The slides of rKeep in braced form, when every one is a slide an update of rSourceName can
        keep: a slide linked to rSourceName on its own, marked as edited, and among the slides
        rReached the update reads. Nothing otherwise.
    */
    std::optional<std::vector<OUString>> GetSlidesToKeep(const std::vector<OUString>& rKeep,
                                                         const std::vector<OUString>& rReached,
                                                         std::u16string_view rSourceName) const;

    /** Refresh for the slide links rSlides, the section links rSections and the presentation
        links rPresentations from the file at rFileUrl, in one undo step named pUndoName. rName
        is the name the one unit refreshed has in the source, or empty for the name the file
        lists for a section and the name a presentation recorded. A unit the file holds nothing
        for, or whose slides could not be read, keeps its slides and has them reported in
        pNotUpdated. The slides rKeep stay as Refresh describes.

        @return the number of slides replaced, or -1 when the file is no local file, when the
                time is not readable, or when the file could not be read.
    */
    sal_Int32 RefreshRecords(const std::vector<SlideLinkRecord>& rSlides,
                             const std::vector<SlideLinkRecord>& rSections,
                             const std::vector<SlideLinkRecord>& rPresentations,
                             const OUString& rFileUrl, const OUString& rLastModifiedTime,
                             const OUString& rName, TranslateId pUndoName,
                             std::vector<OString>* pNotUpdated, const std::vector<OUString>& rKeep);

    /// Reads the source slide of each slide link of rRecords from rSource, in runs of consecutive
    /// pages, and replaces the master pages here whose source master page changed. The slides
    /// rKeep stay as they are. Returns how many slides were replaced, and how many stayed and had
    /// their master page replaced.
    sal_Int32 RefreshSlides(const std::vector<SlideLinkRecord>& rRecords, SdDrawDocument& rSource,
                            const OUString& rLastModifiedTime, std::vector<OString>* pNotUpdated,
                            const std::vector<OUString>& rKeep);

    /** Makes the slides from nStart up to nEnd hold what the slides rReadNames of rSource hold,
        in that order. A slide that is linked to one of those source slides under the content
        hash the file records for it stays the page it is, and so does a slide of rKeep whatever
        its source slide holds. Every other source slide is read into a new page, linked to
        rSourceName in rSlideRecords, and every other slide goes, except a slide of rKeep whose
        source slide the file does not hold. The slides then stand in the order of rReadNames,
        and a slide of rKeep that holds no source slide stands directly after the slide that
        stood before it, or first. A slide whose source slide changed in its master page alone
        stays as well, and the master page here is replaced first, as Refresh describes.

        @param rReadIndices takes, for each slide the run holds afterwards, in order, the index
               in rReadNames of the source slide it holds, or -1 for a slide of rKeep that holds
               none.
        @return the number of slides read, and of slides that stayed and whose master page was
                replaced, or -1 when the slides could not be read.
    */
    sal_Int32 ReadUnitSlides(sal_Int32 nStart, sal_Int32 nEnd, SdDrawDocument& rSource,
                             const std::vector<OUString>& rReadNames, const OUString& rSourceName,
                             const OUString& rLastModifiedTime, const std::vector<OUString>& rKeep,
                             std::vector<SlideLinkRecord>& rSlideRecords,
                             std::vector<sal_Int32>& rReadIndices);

    /// Gives the section of rRecord the slides rReadNames of rSource, and the name rName, or the
    /// name rSource lists for the section when rName is empty. The slides rKeep stay as they are.
    /// Returns how many slides were read, or -1 when the slides could not be read.
    sal_Int32 RefreshSection(const SlideLinkRecord& rRecord, SdDrawDocument& rSource,
                             const std::vector<OUString>& rReadNames,
                             const OUString& rLastModifiedTime, const OUString& rName,
                             const std::vector<OUString>& rKeep);

    /// Gives the presentation of rRecord every page and every section of rSource, and the name
    /// rName, or the name it recorded when rName is empty. The slides rKeep stay as they are,
    /// each in the section of its source slide, or of the slide before it when the file holds no
    /// source slide for it. Returns how many slides were read, or -1 when the pages could not be
    /// read.
    sal_Int32 RefreshPresentation(const SlideLinkRecord& rRecord, SdDrawDocument& rSource,
                                  const OUString& rLastModifiedTime, const OUString& rName,
                                  const std::vector<OUString>& rKeep);

    /// The pages of rSource the section link rRecord reads: the pages of the section the file
    /// lists under the source section identifier, or the pages before the first section for a
    /// link that names no section. Nothing when the file lists no such section or there is no
    /// such page.
    static std::optional<std::vector<OUString>> GetSectionReadNames(const SlideLinkRecord& rRecord,
                                                                    SdDrawDocument& rSource);
};

} // namespace sd

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
