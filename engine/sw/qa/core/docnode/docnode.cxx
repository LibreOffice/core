/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <swmodeltestbase.hxx>

#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/text/SectionFileLink.hpp>
#include <com/sun/star/text/XTextSectionsSupplier.hpp>

#include <comphelper/kit.hxx>
#include <comphelper/scopeguard.hxx>
#include <com/sun/star/frame/XStorable.hpp>
#include <tools/urlobj.hxx>
#include <sfx2/linkmgr.hxx>
#include <tools/hostfilter.hxx>
#include <tools/json_writer.hxx>
#include <vcl/scheduler.hxx>

#include <boost/property_tree/json_parser.hpp>

#include <unotxdoc.hxx>
#include <docsh.hxx>

#include <IDocumentLinksAdministration.hxx>
#include <IDocumentRedlineAccess.hxx>
#include <IDocumentState.hxx>
#include <IDocumentStylePoolAccess.hxx>
#include <IDocumentUndoRedo.hxx>
#include <redline.hxx>
#include <doc.hxx>
#include <docary.hxx>
#include <node.hxx>
#include <swtable.hxx>
#include <section.hxx>
#include <itabenum.hxx>
#include <poolfmt.hxx>
#include <wrtsh.hxx>

/// Covers sw/source/core/docnode/ fixes.
class Test : public SwModelTestBase
{
public:
    Test()
        : SwModelTestBase(u"/sw/qa/core/docnode/data/"_ustr)
    {
    }

    OUString getSectionText(const OUString& rName)
    {
        cpo::uno::Reference<css::text::XTextSectionsSupplier> xSupplier(
            mxComponent, cpo::uno::UNO_QUERY_THROW);
        cpo::uno::Reference<css::text::XTextContent> xSection(
            xSupplier->getTextSections()->getByName(rName), cpo::uno::UNO_QUERY_THROW);
        return xSection->getAnchor()->getString();
    }

    // Whether the section of that name shows its file, or is a broken link.
    bool isSectionConnected(std::u16string_view rName)
    {
        const SwSection* pFound = nullptr;
        for (const SwSectionFormat* pFormat : getSwDoc()->GetSections())
        {
            const SwSection* pSection = pFormat->GetSection();
            if (pSection && pSection->GetSectionName() == rName)
            {
                pFound = pSection;
                break;
            }
        }
        CPPUNIT_ASSERT_MESSAGE("no such section", pFound);
        return pFound->IsConnectFlag();
    }
};

CPPUNIT_TEST_FIXTURE(Test, testLinkUpdateKeepsSectionOfMissingFile)
{
    // Given a master document whose two linked sections have their content cached, the file of
    // the second one is missing:
    createSwGlobalDoc("master-cached-sections.odm");
    SwDoc* pDoc = getSwDoc();

    // When updating the links:
    pDoc->getIDocumentLinksAdministration().GetLinkManager().UpdateAllLinks(false, u""_ustr);

    // Then the first section shows its file, and the second keeps its content. Without the fix,
    // the second section was emptied before its file was found missing.
    CPPUNIT_ASSERT_EQUAL(u"Text of the chapter file"_ustr, getSectionText(u"Present"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"Cached text of the missing chapter"_ustr,
                         getSectionText(u"Missing"_ustr));
    // And the second section is a broken link. Without the fix in place, keeping the content
    // also kept it connected, so the Navigator did not show the file as missing.
    CPPUNIT_ASSERT(isSectionConnected(u"Present"));
    CPPUNIT_ASSERT(!isSectionConnected(u"Missing"));
}

// HostFilter::setAllowedExtRefPaths takes colon-separated paths, which do not fit Windows paths.
#ifndef _WIN32
CPPUNIT_TEST_FIXTURE(Test, testLinkUpdateKeepsSectionOfForbiddenFile)
{
    // Given a master document with cached section content, where no file URL may be followed:
    comphelper::ScopeGuard g([]() { HostFilter::resetAllowedExtRefPaths(); });
    HostFilter::setAllowedExtRefPaths("");
    createSwGlobalDoc("master-cached-sections.odm");
    SwDoc* pDoc = getSwDoc();
    pDoc->getIDocumentState().ResetModified();

    // When updating the links:
    pDoc->getIDocumentLinksAdministration().GetLinkManager().UpdateAllLinks(false, u""_ustr);

    // Then both sections keep their content and the document is not modified. Without the fix,
    // both sections were emptied before the file URLs were found forbidden.
    CPPUNIT_ASSERT_EQUAL(u"Cached text of the present chapter"_ustr,
                         getSectionText(u"Present"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"Cached text of the missing chapter"_ustr,
                         getSectionText(u"Missing"_ustr));
    CPPUNIT_ASSERT(!pDoc->getIDocumentState().IsModified());
    // And both are broken links.
    CPPUNIT_ASSERT(!isSectionConnected(u"Present"));
    CPPUNIT_ASSERT(!isSectionConnected(u"Missing"));
}
#endif

CPPUNIT_TEST_FIXTURE(Test, testLinkedFilesOfWorkingCopy)
{
    // Given a master document loaded from a working copy somewhere else, as an app does that loads
    // a temporary copy of the file the user opened:
    createTempCopy(u"master-cached-sections.odm");
    const OUString aWorkingURL
        = INetURLObject(maTempFile.GetURL()).GetMainURL(INetURLObject::DecodeMechanism::NONE);
    comphelper::COKit::setOriginalDocumentUrl(aWorkingURL,
                                              createFileURL(u"master-cached-sections.odm"));
    comphelper::ScopeGuard g(
        [&aWorkingURL]() { comphelper::COKit::clearOriginalDocumentUrl(aWorkingURL); });
    loadFromURL(maTempFile.GetURL());

    // Then the links are relative to the file the user opened, so the chapter next to it is found.
    // Without the fix in place, they were relative to the working copy, where there is no chapter.
    tools::JsonWriter aJson;
    CPPUNIT_ASSERT(getSwTextDoc()->getLinkedFiles(aJson));
    std::stringstream aStream{ std::string(aJson.finishAndGetAsOString()) };
    boost::property_tree::ptree aTree;
    boost::property_tree::read_json(aStream, aTree);
    const boost::property_tree::ptree& rFirst = aTree.get_child("links").front().second;
    CPPUNIT_ASSERT_EQUAL(std::string("master-chapter.odt"), rFirst.get<std::string>("id"));
    CPPUNIT_ASSERT(rFirst.get<bool>("readable"));

    getSwDocShell()->AllowLinkUpdate();
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT_EQUAL(u"Text of the chapter file"_ustr, getSectionText(u"Present"_ustr));

    // And when the working copy is saved, the link is still relative to the file the user opened.
    // Without the fix in place, it was made relative to the working copy.
    cpo::uno::Reference<css::frame::XStorable> xStorable(mxComponent, cpo::uno::UNO_QUERY_THROW);
    xStorable->store();
    xmlDocUniquePtr pXmlDoc = parseExport(u"content.xml"_ustr);
    assertXPath(pXmlDoc, "(//text:section-source)[1]", "href", u"../master-chapter.odt");
}

CPPUNIT_TEST_FIXTURE(Test, testLinkedFileReadFromCopy)
{
    // Given a master document whose linked files may not be read where they are, as in a jail:
    comphelper::ScopeGuard g([]() { HostFilter::resetAllowedExtRefPaths(); });
    HostFilter::setAllowedExtRefPaths("");
    createSwGlobalDoc("master-cached-sections.odm");
    SwXTextDocument* pTextDoc = getSwTextDoc();

    // Then the document reports the files by their path relative to it, none of them readable:
    // The id, the section and whether it is readable, of each linked file.
    using LinkedFiles = std::vector<std::tuple<std::string, std::string, bool>>;
    std::function<LinkedFiles()> getLinks = [pTextDoc]() {
        tools::JsonWriter aJson;
        CPPUNIT_ASSERT(pTextDoc->getLinkedFiles(aJson));
        std::stringstream aStream{ std::string(aJson.finishAndGetAsOString()) };
        boost::property_tree::ptree aTree;
        boost::property_tree::read_json(aStream, aTree);
        LinkedFiles aLinks;
        for (const auto& rLink : aTree.get_child("links"))
            aLinks.emplace_back(rLink.second.get<std::string>("id"),
                                rLink.second.get<std::string>("section"),
                                rLink.second.get<bool>("readable"));
        return aLinks;
    };
    LinkedFiles aLinks = getLinks();
    CPPUNIT_ASSERT_EQUAL(size_t(2), aLinks.size());
    CPPUNIT_ASSERT_EQUAL(std::string("master-chapter.odt"), std::get<0>(aLinks[0]));
    CPPUNIT_ASSERT_EQUAL(std::string("Present"), std::get<1>(aLinks[0]));
    CPPUNIT_ASSERT(!std::get<2>(aLinks[0]));
    CPPUNIT_ASSERT_EQUAL(std::string("master-missing-chapter.odt"), std::get<0>(aLinks[1]));
    CPPUNIT_ASSERT(!std::get<2>(aLinks[1]));

    // When the host gives a copy of the missing file, which is read in its place, with what the
    // storage said about the file:
    CPPUNIT_ASSERT_EQUAL(sal_Int32(-1),
                         pTextDoc->setLinkedFileSource(u"no-such-file.odt"_ustr,
                                                       createFileURL(u"master-chapter.odt"),
                                                       OUString()));
    CPPUNIT_ASSERT_EQUAL(
        sal_Int32(1),
        pTextDoc->setLinkedFileSource(
            u"master-missing-chapter.odt"_ustr, createFileURL(u"master-chapter.odt"),
            u"{\"source\":\"storage-id-2\",\"sourceModifiedTime\":\"2026-11-30T10:00:00Z\"}"_ustr));
    aLinks = getLinks();
    CPPUNIT_ASSERT(!std::get<2>(aLinks[0]));
    CPPUNIT_ASSERT(std::get<2>(aLinks[1]));
    // Then the section knows the reference of the file at once, and the time only once it read
    // the copy, as the time is that of the content it shows. Without the fix in place, it knew
    // neither.
    cpo::uno::Reference<css::text::XTextSectionsSupplier> xSupplier(mxComponent,
                                                                    cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<css::beans::XPropertySet> xMissing(
        xSupplier->getTextSections()->getByName(u"Missing"_ustr), cpo::uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"storage-id-2"_ustr,
                         getProperty<OUString>(xMissing, u"LinkSourceDocument"_ustr));
    CPPUNIT_ASSERT(getProperty<OUString>(xMissing, u"LinkSourceModifiedTime"_ustr).isEmpty());

    // And the user allows the links to be updated:
    getSwDocShell()->AllowLinkUpdate();
    Scheduler::ProcessEventsToIdle();

    // Then the section of the file with a copy shows the copy, the other keeps its content.
    // Without the fix in place, both files were refused.
    CPPUNIT_ASSERT_EQUAL(u"Cached text of the present chapter"_ustr,
                         getSectionText(u"Present"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"Text of the chapter file"_ustr, getSectionText(u"Missing"_ustr));
    // And only the section without a copy is a broken link.
    CPPUNIT_ASSERT(!isSectionConnected(u"Present"));
    CPPUNIT_ASSERT(isSectionConnected(u"Missing"));
    // And the section that read the copy has the time of the copy.
    CPPUNIT_ASSERT_EQUAL(u"2026-11-30T10:00:00Z"_ustr,
                         getProperty<OUString>(xMissing, u"LinkSourceModifiedTime"_ustr));

    // And the document is saved with the link it had, not with the copy, and with what the
    // storage said about the file.
    save(TestFilter::ODM_GLOBAL);
    xmlDocUniquePtr pXmlDoc = parseExport(u"content.xml"_ustr);
    CPPUNIT_ASSERT(getXPath(pXmlDoc, "(//text:section-source)[2]", "href")
                       .endsWith("/master-missing-chapter.odt"));
    assertXPath(pXmlDoc, "(//text:section-source)[2]", "source-document", u"storage-id-2");
    assertXPath(pXmlDoc, "(//text:section-source)[2]", "source-modified-time",
                u"2026-11-30T10:00:00Z");
}

CPPUNIT_TEST_FIXTURE(Test, testLinkedFileRelink)
{
    // Given a master document whose linked files may not be read where they are, whose links the
    // user did not allow to be updated, whose second file moved, and which kept the reference the
    // storage gave for that file:
    comphelper::ScopeGuard g([]() { HostFilter::resetAllowedExtRefPaths(); });
    HostFilter::setAllowedExtRefPaths("");
    createSwGlobalDoc("master-cached-sections.odm");
    cpo::uno::Reference<css::text::XTextSectionsSupplier> xSupplier(mxComponent,
                                                                    cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<css::beans::XPropertySet> xMissing(
        xSupplier->getTextSections()->getByName(u"Missing"_ustr), cpo::uno::UNO_QUERY_THROW);
    xMissing->setPropertyValue(u"LinkSourceDocument"_ustr, cpo::uno::Any(u"storage-id-2"_ustr));

    // When the user links the section to where its file is now: the host gives a copy of the
    // file from there, a path with a space, and the section is to link to it there:
    CPPUNIT_ASSERT_EQUAL(
        sal_Int32(1),
        getSwTextDoc()->setLinkedFileSource(
            u"master-missing-chapter.odt"_ustr, createFileURL(u"master-chapter.odt"),
            u"{\"relinkTo\":\"chapters/new chapter.odt\",\"sourceModifiedTime\":\"T1\"}"_ustr));
    Scheduler::ProcessEventsToIdle();

    // Then the section links to the file at its new path, shows the copy the user chose, and
    // keeps the reference for the file and the time of the copy. Without the fix in place, a
    // section could not be linked to the new path of its file, a path that is encoded in the link
    // did not find its copy, and the copy was not read while the links were not allowed to be
    // updated.
    css::text::SectionFileLink aLink
        = getProperty<css::text::SectionFileLink>(xMissing, u"FileLink"_ustr);
    CPPUNIT_ASSERT(aLink.FileURL.endsWith("/chapters/new%20chapter.odt"));
    CPPUNIT_ASSERT_EQUAL(u"Text of the chapter file"_ustr, getSectionText(u"Missing"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"storage-id-2"_ustr,
                         getProperty<OUString>(xMissing, u"LinkSourceDocument"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"T1"_ustr, getProperty<OUString>(xMissing, u"LinkSourceModifiedTime"_ustr));
}

CPPUNIT_TEST_FIXTURE(Test, testLinkedFileRelinkUndo)
{
    // Given a master document whose second file moved, and which kept the reference the storage
    // gave for that file:
    comphelper::ScopeGuard g([]() { HostFilter::resetAllowedExtRefPaths(); });
    HostFilter::setAllowedExtRefPaths("");
    createSwGlobalDoc("master-cached-sections.odm");
    getSwDocShell()->AllowLinkUpdate();
    Scheduler::ProcessEventsToIdle();
    cpo::uno::Reference<css::text::XTextSectionsSupplier> xSupplier(mxComponent,
                                                                    cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<css::beans::XPropertySet> xMissing(
        xSupplier->getTextSections()->getByName(u"Missing"_ustr), cpo::uno::UNO_QUERY_THROW);
    xMissing->setPropertyValue(u"LinkSourceDocument"_ustr, cpo::uno::Any(u"storage-id-2"_ustr));
    xMissing->setPropertyValue(u"LinkSourceModifiedTime"_ustr, cpo::uno::Any(u"T0"_ustr));

    // When the section is linked to the new path of its file, with a copy that cannot be read,
    // which leaves the undo history as it is, and the relink is undone:
    CPPUNIT_ASSERT_EQUAL(
        sal_Int32(1),
        getSwTextDoc()->setLinkedFileSource(
            u"master-missing-chapter.odt"_ustr, createFileURL(u"no-such-copy.odt"),
            u"{\"relinkTo\":\"chapters/new-chapter.odt\",\"sourceModifiedTime\":\"T1\"}"_ustr));
    Scheduler::ProcessEventsToIdle();
    CPPUNIT_ASSERT(getProperty<css::text::SectionFileLink>(xMissing, u"FileLink"_ustr)
                       .FileURL.endsWith("/chapters/new-chapter.odt"));
    getSwDoc()->GetIDocumentUndoRedo().Undo();

    // Then the section links to its old path again, and still keeps the reference and the time.
    // Without the fix in place, the undo forgot both.
    CPPUNIT_ASSERT(getProperty<css::text::SectionFileLink>(xMissing, u"FileLink"_ustr)
                       .FileURL.endsWith("/master-missing-chapter.odt"));
    CPPUNIT_ASSERT_EQUAL(u"storage-id-2"_ustr,
                         getProperty<OUString>(xMissing, u"LinkSourceDocument"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"T0"_ustr,
                         getProperty<OUString>(xMissing, u"LinkSourceModifiedTime"_ustr));

    // And when the relink is redone, it links to the new path, still with the reference.
    getSwDoc()->GetIDocumentUndoRedo().Redo();
    CPPUNIT_ASSERT(getProperty<css::text::SectionFileLink>(xMissing, u"FileLink"_ustr)
                       .FileURL.endsWith("/chapters/new-chapter.odt"));
    CPPUNIT_ASSERT_EQUAL(u"storage-id-2"_ustr,
                         getProperty<OUString>(xMissing, u"LinkSourceDocument"_ustr));
}

CPPUNIT_TEST_FIXTURE(Test, testLinkedSectionSource)
{
    // Given a master document whose first section links to a file next to it:
    createSwGlobalDoc("master-cached-sections.odm");
    cpo::uno::Reference<css::text::XTextSectionsSupplier> xSupplier(mxComponent,
                                                                    cpo::uno::UNO_QUERY_THROW);
    cpo::uno::Reference<css::beans::XPropertySet> xSection(
        xSupplier->getTextSections()->getByName(u"Present"_ustr), cpo::uno::UNO_QUERY_THROW);

    // When the section is told what the storage said about its file:
    xSection->setPropertyValue(u"LinkSourceDocument"_ustr, cpo::uno::Any(u"storage-id-1"_ustr));
    xSection->setPropertyValue(u"LinkSourceModifiedTime"_ustr,
                               cpo::uno::Any(u"2026-11-30T10:00:00Z"_ustr));

    // Then it keeps both. Without the fix in place, a section had no such properties.
    CPPUNIT_ASSERT_EQUAL(u"storage-id-1"_ustr,
                         getProperty<OUString>(xSection, u"LinkSourceDocument"_ustr));
    CPPUNIT_ASSERT_EQUAL(u"2026-11-30T10:00:00Z"_ustr,
                         getProperty<OUString>(xSection, u"LinkSourceModifiedTime"_ustr));

    // And when it is linked to the same file again, it keeps them:
    css::text::SectionFileLink aLink
        = getProperty<css::text::SectionFileLink>(xSection, u"FileLink"_ustr);
    xSection->setPropertyValue(u"FileLink"_ustr, cpo::uno::Any(aLink));
    CPPUNIT_ASSERT_EQUAL(u"storage-id-1"_ustr,
                         getProperty<OUString>(xSection, u"LinkSourceDocument"_ustr));

    // But when it is linked to another file, it forgets them, as they name the old file:
    aLink.FileURL = createFileURL(u"master-missing-chapter.odt");
    xSection->setPropertyValue(u"FileLink"_ustr, cpo::uno::Any(aLink));
    CPPUNIT_ASSERT(getProperty<OUString>(xSection, u"LinkSourceDocument"_ustr).isEmpty());
    CPPUNIT_ASSERT(getProperty<OUString>(xSection, u"LinkSourceModifiedTime"_ustr).isEmpty());
}

CPPUNIT_TEST_FIXTURE(Test, testLinkedFileIdOfAbsoluteLink)
{
    // Given a master document:
    createSwGlobalDoc("master-cached-sections.odm");
    SwDocShell* pDocShell = getSwDocShell();

    // Then a file next to it is known by its path relative to it:
    CPPUNIT_ASSERT_EQUAL(u"master-chapter.odt"_ustr,
                         pDocShell->GetLinkedFileId(createFileURL(u"master-chapter.odt")));
    // And a file that shares no folder with it keeps its URL, which a host asks for no copy of.
    // Without the fix in place, the path climbed up to the root from where the document was.
    CPPUNIT_ASSERT_EQUAL(u"file:///chapter.odt"_ustr,
                         pDocShell->GetLinkedFileId(u"file:///chapter.odt"_ustr));
}

CPPUNIT_TEST_FIXTURE(Test, testRedlineEndsBeforeToC)
{
    // Load a document where a delete redline ends right before a ToC, then redlines are hidden at a
    // layout level.
    createSwDoc("redline-ends-before-toc.docx");
    SwDoc* pDoc = getSwDoc();
    const SwRedlineTable& rTable = pDoc->getIDocumentRedlineAccess().GetRedlineTable();
    // Without the accompanying fix in place, this test would have resulted in an assertion failure
    // in InsertCnt_(), because the start of the section was hidden, but not its end.
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(2), rTable.size());

    // The redline contained the newline, too
    CPPUNIT_ASSERT_EQUAL(u"<add-table-of-content>"_ustr, rTable[0]->GetText());
}

CPPUNIT_TEST_FIXTURE(Test, testTdf150086)
{
    // Load a document where an insert redline ends right before a ToC
    createSwDoc("tdf150086.docx");
    SwDoc* pDoc = getSwDoc();
    const SwRedlineTable& rTable = pDoc->getIDocumentRedlineAccess().GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(8), rTable.size());

    // This was "Conte" (stripped redline)
    CPPUNIT_ASSERT_EQUAL(u"Content\n"_ustr, rTable[6]->GetText());
}

CPPUNIT_TEST_FIXTURE(Test, testTdf156267)
{
    createSwDoc("tdf156267.docx");
    CPPUNIT_ASSERT_EQUAL(1, getPages());

    dispatchCommand(mxComponent, u".uno:SelectAll"_ustr, {});
    dispatchCommand(mxComponent, u".uno:Copy"_ustr, {});
    dispatchCommand(mxComponent, u".uno:Paste"_ustr, {});

    // Without the fix in place, it would have crashed here
    dispatchCommand(mxComponent, u".uno:Undo"_ustr, {});

    CPPUNIT_ASSERT_EQUAL(1, getPages());
}

namespace
{
/// Counts the boxes of all tables in the document, and the cell sections in the document.
std::pair<size_t, int> CountTableBoxesAndCellSections(SwDoc& rDoc)
{
    SwNodes& rNodes = rDoc.GetNodes();
    size_t nBoxes = 0;
    int nCellSections = 0;
    for (SwNodeOffset nNode(0); nNode < rNodes.Count(); ++nNode)
    {
        if (const SwTableNode* pTableNode = rNodes[nNode]->GetTableNode())
            nBoxes += pTableNode->GetTable().GetTabSortBoxes().size();
        const SwStartNode* pStartNode = rNodes[nNode]->GetStartNode();
        if (pStartNode && pStartNode->GetStartNodeType() == SwTableBoxStartNode)
            ++nCellSections;
    }
    return { nBoxes, nCellSections };
}
}

CPPUNIT_TEST_FIXTURE(Test, testTableBoxKeepsItsCellSection)
{
    // Given a document whose tracked deletion carries on across a cell mark, so applying it at
    // import empties one cell of the table:
    createSwDoc("ofz515655013.doc");

    // Then every box of every table still has a cell section of its own:
    auto [nBoxes, nCellSections] = CountTableBoxesAndCellSections(*getSwDoc());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(26), nBoxes);
    CPPUNIT_ASSERT_EQUAL(26, nCellSections);
}

CPPUNIT_TEST_FIXTURE(Test, testTableKeepsCellInsideDeletion)
{
    // Given a document whose tracked deletion starts in one cell and ends two cells later, so the
    // cell between them lies wholly inside the deletion:
    createSwDoc("ofz566727923.doc");

    // Then every box of every table still has a cell section of its own:
    auto [nBoxes, nCellSections] = CountTableBoxesAndCellSections(*getSwDoc());
    CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(25), nBoxes);
    CPPUNIT_ASSERT_EQUAL(25, nCellSections);
}

CPPUNIT_TEST_FIXTURE(Test, testTextToTableAcceptsAllTrackedChangesOfTheRange)
{
    // Given the paragraphs "a b c" and "d", where "z" is typed at the end of "a b c" while
    // recording changes, and "a b cz" is then set to the Heading 1 style, so the paragraph holds a
    // tracked insertion and a tracked paragraph format change:
    createSwDoc();
    SwDoc* pDoc = getSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"a b c"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"d"_ustr);
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    rIDRA.SetRedlineFlags(RedlineFlags::On | RedlineFlags::ShowInsert | RedlineFlags::ShowDelete);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->EndPara(/*bSelect=*/false);
    pWrtShell->Insert(u"z"_ustr);
    pWrtShell->SetTextFormatColl(
        pDoc->getIDocumentStylePoolAccess().GetTextCollFromPool(SwPoolFormatId::COLL_HEADLINE1));
    const SwRedlineTable& rRedlines = rIDRA.GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(2), rRedlines.size());

    // When converting "a b cz" to a table with one cell for each word:
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->EndPara(/*bSelect=*/true);
    SwInsertTableOptions aTableOptions(SwInsertTableFlags::DefaultBorder, 0);
    CPPUNIT_ASSERT(pWrtShell->TextToTable(aTableOptions, ' ', nullptr));

    // Then no tracked change is left in the converted range:
    CPPUNIT_ASSERT(rRedlines.empty());
}

CPPUNIT_TEST_FIXTURE(Test, testTextToTableInsideTrackedDeletionFinishes)
{
    // Given the paragraphs "a b c d e f" and "g", where "a b c d e f" is deleted while recording
    // changes:
    createSwDoc();
    SwDoc* pDoc = getSwDoc();
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    pWrtShell->Insert(u"a b c d e f"_ustr);
    pWrtShell->SplitNode();
    pWrtShell->Insert(u"g"_ustr);
    IDocumentRedlineAccess& rIDRA = pDoc->getIDocumentRedlineAccess();
    rIDRA.SetRedlineFlags(RedlineFlags::On | RedlineFlags::ShowInsert | RedlineFlags::ShowDelete);
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->EndPara(/*bSelect=*/true);
    pWrtShell->Delete();
    const SwRedlineTable& rRedlines = rIDRA.GetRedlineTable();
    CPPUNIT_ASSERT_EQUAL(static_cast<SwRedlineTable::size_type>(1), rRedlines.size());

    // When converting "b c d", a part of the deleted text, to a table:
    pWrtShell->SttEndDoc(/*bStt=*/true);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/false, 2, /*bBasicCall=*/false);
    pWrtShell->Right(SwCursorSkipMode::Chars, /*bSelect=*/true, 5, /*bBasicCall=*/false);
    SwInsertTableOptions aTableOptions(SwInsertTableFlags::DefaultBorder, 0);
    pWrtShell->TextToTable(aTableOptions, ' ', nullptr);

    // Then the conversion finishes, and the rest of the deleted text is still a tracked deletion:
    CPPUNIT_ASSERT(std::any_of(rRedlines.begin(), rRedlines.end(),
                               [](const SwRangeRedline* pRedline)
                               { return pRedline->GetType() == RedlineType::Delete; }));
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
