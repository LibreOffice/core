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
#include <com/sun/star/style/LineSpacing.hpp>
#include <com/sun/star/style/XStyleFamiliesSupplier.hpp>
#include <com/sun/star/text/XTextTablesSupplier.hpp>
#include <com/sun/star/text/XTextDocument.hpp>

#include <fmtcntnt.hxx>
#include <ndtxt.hxx>
#include <docsh.hxx>
#include <frameformats.hxx>
#include <wrtsh.hxx>
#include <rootfrm.hxx>
#include <pagefrm.hxx>
#include <txtfrm.hxx>
#include <sortedobjs.hxx>
#include <anchoredobject.hxx>
#include <flyfrm.hxx>
#include <tabfrm.hxx>
#include <IDocumentFieldsAccess.hxx>
#include <docufld.hxx>
#include <fmtfld.hxx>
#include <txtfld.hxx>

using namespace ::com::sun::star;
using namespace ::cpo;

namespace
{
/// Tests for sw/source/writerfilter/ooxml/.
class Test : public SwModelTestBase
{
public:
    Test()
        : SwModelTestBase(u"/sw/qa/writerfilter/ooxml/data/"_ustr)
    {
    }
};

CPPUNIT_TEST_FIXTURE(Test, testFloatingTablesLost)
{
    // Given a document with 2 floating tables, the 2nd has an inner floating table as well:
    loadFromFile(u"floattable-tables-lost.docx");

    // When counting the created Writer tables:
    uno::Reference<text::XTextTablesSupplier> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<container::XIndexAccess> xTables(xTextDocument->getTextTables(), uno::UNO_QUERY);

    // Then make sure that all 3 tables are imported:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 3
    // - Actual  : 1
    // i.e. only the inner table was imported, the 2 others were lost.
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(3), xTables->getCount());
}

CPPUNIT_TEST_FIXTURE(Test, testFloatingTableLeak)
{
    // Given an outer table and 2 inner tables at B1 start:
    // When importing that document:
    loadFromFile(u"floattable-leak.docx");

    // Then make sure the body text only contains a table and an empty final paragraph:
    uno::Reference<text::XTextDocument> xTextDocument(mxComponent, uno::UNO_QUERY);
    uno::Reference<container::XEnumerationAccess> xParaEnumAccess(xTextDocument->getText(),
                                                                  uno::UNO_QUERY);
    uno::Reference<container::XEnumeration> xParaEnum = xParaEnumAccess->createEnumeration();
    uno::Reference<lang::XServiceInfo> xTable(xParaEnum->nextElement(), uno::UNO_QUERY);
    // Without the accompanying fix in place, this test would have failed, the document started with
    // a paragraph instead of a table.
    CPPUNIT_ASSERT(xTable->supportsService(u"com.sun.star.text.TextTable"_ustr));
    uno::Reference<lang::XServiceInfo> xParagraph(xParaEnum->nextElement(), uno::UNO_QUERY);
    CPPUNIT_ASSERT(xParagraph->supportsService(u"com.sun.star.text.Paragraph"_ustr));
    CPPUNIT_ASSERT(!xParaEnum->hasMoreElements());
}

CPPUNIT_TEST_FIXTURE(Test, testRecursiveHeaderRels)
{
    // Given a document with self-referencing rels in a header/footer:
    loadFromFile(u"recursive_header_rels.docx");
    // It should not crash/hang on load

    // given an essentially corrupt document, which parses styles.xml multiple times,
    uno::Reference<style::XStyleFamiliesSupplier> xSupplier(mxComponent, uno::UNO_QUERY);
    uno::Reference<style::XStyleFamilies> xStyleFamilies = xSupplier->getStyleFamilies();
    uno::Reference<container::XNameAccess> xStyleFamily(
        xStyleFamilies->getStyleFamilyByName(u"ParagraphStyles"_ustr), uno::UNO_QUERY_THROW);
    uno::Reference<beans::XPropertySet> xStandard(xStyleFamily->getByName(u"Standard"_ustr),
                                                  uno::UNO_QUERY_THROW);
    style::LineSpacing aLineSpacing;
    xStandard->getPropertyValue(u"ParaLineSpacing"_ustr) >>= aLineSpacing;
    // the proportional line spacing defined as default for the entire document should be 108%
    CPPUNIT_ASSERT_EQUAL_MESSAGE("Default para style has 1.08 line-spacing", sal_Int16(108),
                                 aLineSpacing.Height);
}

CPPUNIT_TEST_FIXTURE(Test, testNestedRuns)
{
    // Given a document with nested <w:r> in a shape text:
    // When importing that document:
    createSwDoc("nested-runs.docx");

    // Then make sure the shape text is not lost:
    SwDoc* pDoc = getSwDoc();
    sw::FrameFormats<sw::SpzFrameFormat*>& rFlys = *pDoc->GetSpzFrameFormats();
    CPPUNIT_ASSERT(!rFlys.empty());
    sw::SpzFrameFormat* pFly = rFlys[0];
    const SwNodeIndex* pFlyStartIndex = pFly->GetContent().GetContentIdx();
    CPPUNIT_ASSERT(pFlyStartIndex);
    SwNodeIndex aNodeIndex(*pFlyStartIndex);
    ++aNodeIndex;
    SwTextNode* pTextNode = aNodeIndex.GetNode().GetTextNode();
    CPPUNIT_ASSERT(pTextNode);
    // Without the accompanying fix in place, this test would have failed, the shape was empty.
    CPPUNIT_ASSERT_EQUAL(u"Test text box"_ustr, pTextNode->GetText());
}

CPPUNIT_TEST_FIXTURE(Test, testFloatingTableAnchorPos)
{
    // Given a document with a floating table (text: C) and a visually first body paragraph (text:
    // D):
    // When loading that document:
    createSwDoc("floattable-anchorpos.docx");

    // Then make sure that D is not shifted down vertically, compared to C:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwRootFrame* pLayout = pWrtShell->GetLayout();
    SwPageFrame* pPage = pLayout->GetLower()->DynCastPageFrame();
    SwTextFrame* pBodyPara1 = pPage->FindFirstBodyContent()->DynCastTextFrame();
    CPPUNIT_ASSERT(pBodyPara1->HasSplitFlyDrawObjs());
    SwSortedObjs& rFlys1 = *pBodyPara1->GetDrawObjs();
    SwFlyFrame* pFly1 = rFlys1[0]->DynCastFlyFrame();
    SwTextFrame* pFly1Text = pFly1->ContainsContent()->DynCastTextFrame();
    CPPUNIT_ASSERT_EQUAL(u"C"_ustr, pFly1Text->GetText());
    SwTwips nFlyTop = pFly1Text->getFrameArea().Top();
    SwTextFrame* pBodyPara2 = pBodyPara1->GetNext()->DynCastTextFrame();
    CPPUNIT_ASSERT_EQUAL(u"D"_ustr, pBodyPara2->GetText());
    SwTwips nBodyTop = pBodyPara2->getFrameArea().Top();
    SwTwips nDiff = std::abs(nBodyTop - nFlyTop);
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected less or equal than: 1
    // - Actual  : 243
    // i.e. the vertical position of D was too big.
    CPPUNIT_ASSERT_LESSEQUAL(static_cast<SwTwips>(1), nDiff);
}

CPPUNIT_TEST_FIXTURE(Test, testTableWafterRowHeight)
{
    // Given a document with a table, 2 rows, 2nd row's height is 12pt:
    // When laying out that document:
    createSwDoc("table-wafter-row-height.docx");

    // Then make sure that <w:gridAfter> / <w:wAfter> doesn't increase the row height:
    SwWrtShell* pWrtShell = getSwDocShell()->GetWrtShell();
    SwRootFrame* pLayout = pWrtShell->GetLayout();
    SwPageFrame* pPage = pLayout->GetLower()->DynCastPageFrame();
    auto pBeforeTableFrame = pPage->FindFirstBodyContent()->DynCastTextFrame();
    auto pTabFrame = pBeforeTableFrame->GetNext()->DynCastTabFrame();
    const SwFrame* pRow1Frame = pTabFrame->Lower();
    assert(pRow1Frame);
    const SwFrame* pRow2Frame = pRow1Frame->GetNext();
    SwTwips nRow2Height = pRow2Frame->getFrameArea().Height();
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 240
    // - Actual  : 580
    // i.e. the row height was too large, should be exactly 12 points (11 points from line spacing,
    // 1 point for the border).
    CPPUNIT_ASSERT_EQUAL(static_cast<SwTwips>(240), nRow2Height);
}

CPPUNIT_TEST_FIXTURE(Test, testFloattableMultiNested)
{
    // Given a document with 3 nested floating tables (outer, middle, inner):
    // When laying out that document:
    createSwDoc("floattable-multi-nested.docx");

    // Then no layout loop should happen:
    // Without the accompanying fix in place, this test would have failed with a layout loop.
    xmlDocUniquePtr pXmlDoc = parseLayoutDump();
    // Page 1 has the 3 fly masters, the innermost as inline is OK:
    int nPage1Flys = countXPathNodes(pXmlDoc, "//page[1]/sorted_objs/fly");
    CPPUNIT_ASSERT_GREATEREQUAL(2, nPage1Flys);
    // Page 2 has the 3 fly follows, the innermost as inline is OK:
    int nPage2Flys = countXPathNodes(pXmlDoc, "//page[2]/sorted_objs/fly");
    CPPUNIT_ASSERT_GREATEREQUAL(2, nPage2Flys);
    // 6 table frames: 3 masters and 3 follows, all listed on the page of the master's anchor:
    int nTables = countXPathNodes(pXmlDoc, "//page[1]//tab");
    CPPUNIT_ASSERT_EQUAL(6, nTables);
}

CPPUNIT_TEST_FIXTURE(Test, testCommentInFootnoteAndHeader)
{
    // Given a document with a comment in a footnote and another comment in a header:
    // When importing that document:
    createSwDoc("comment-in-footnote-and-header.docx");

    // Then make sure both comments are imported, one in each of those texts:
    SwFieldType* pPostitFieldType
        = getSwDoc()->getIDocumentFieldsAccess().GetSysFieldType(SwFieldIds::Postit);
    std::vector<SwFormatField*> aFormatFields;
    pPostitFieldType->GatherFields(aFormatFields);
    // Without the accompanying fix in place, this test would have failed, the load failed, as the
    // comments part was looked up from the footnotes part and the header part.
    CPPUNIT_ASSERT_EQUAL(size_t(2), aFormatFields.size());
    int nInFootnote = 0;
    int nInHeader = 0;
    for (const SwFormatField* pFormatField : aFormatFields)
    {
        const SwTextNode& rNode = pFormatField->GetTextField()->GetTextNode();
        if (rNode.FindFootnoteStartNode())
            ++nInFootnote;
        else if (rNode.FindHeaderStartNode())
            ++nInHeader;
    }
    CPPUNIT_ASSERT_EQUAL(1, nInFootnote);
    CPPUNIT_ASSERT_EQUAL(1, nInHeader);
}

CPPUNIT_TEST_FIXTURE(Test, testTextBoxUnsupportedChoice)
{
    // A VML text box holds an unsupported mc:Choice with nested elements, and an mc:Fallback:
    createSwDoc("textbox-unsupported-choice.docx");

    uno::Reference<text::XTextRange> xTextBox(getShape(1), uno::UNO_QUERY_THROW);
    CPPUNIT_ASSERT_EQUAL(u"fallback"_ustr, xTextBox->getString());
}
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
