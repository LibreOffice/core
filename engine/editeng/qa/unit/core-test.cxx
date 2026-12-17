/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <config_fonts.h>

#include <test/bootstrapfixture.hxx>

#include <cppunit/extensions/HelperMacros.h>

#include <editdoc.hxx>
#include <EditLine.hxx>
#include <EditSelection.hxx>
#include <ParagraphPortion.hxx>
#include <ParagraphPortionList.hxx>
#include <TextPortion.hxx>

#include <sfx2/app.hxx>
#include <svl/eitem.hxx>
#include <svl/itempool.hxx>
#include <editeng/adjustitem.hxx>
#include <editeng/editeng.hxx>
#include <editeng/editview.hxx>
#include <editeng/editund2.hxx>
#include <vcl/commandevent.hxx>
#include <vcl/event.hxx>
#include <vcl/keycodes.hxx>
#include <editeng/eeitem.hxx>
#include <editeng/lrspitem.hxx>
#include <editeng/lspcitem.hxx>
#include <editeng/numitem.hxx>
#include <editeng/ulspitem.hxx>
#include <editeng/unofield.hxx>
#include <editeng/unofored.hxx>
#include <editeng/unoforou.hxx>
#include <editeng/unotext.hxx>
#include <editeng/wghtitem.hxx>
#include <editeng/postitem.hxx>
#include <editeng/section.hxx>
#include <editeng/editobj.hxx>
#include <editeng/flditem.hxx>
#include <editeng/udlnitem.hxx>
#include <editeng/colritem.hxx>
#include <editeng/escapementitem.hxx>
#include <editeng/StripPortionsHelper.hxx>
#include <svl/srchitem.hxx>
#include <svl/voiditem.hxx>
#include <editeng/fontitem.hxx>
#include <editeng/fhgtitem.hxx>
#include <vcl/salgtype.hxx>
#include <vcl/outdev.hxx>
#include <vcl/virdev.hxx>
#include <vcl/transfer.hxx>
#include <vcl/wrkwin.hxx>
#include <editeng/editview.hxx>
#include <svtools/stringtransfer.hxx>
#include <sot/exchange.hxx>
#include <com/sun/star/datatransfer/XTransferable.hpp>
#include <com/sun/star/linguistic2/XHyphenatedWord.hpp>
#include <com/sun/star/linguistic2/XHyphenator.hpp>
#include <com/sun/star/linguistic2/XPossibleHyphens.hpp>
#include <cppuhelper/implbase.hxx>
#include <com/sun/star/text/textfield/Type.hpp>

#include <drawinglayer/primitive2d/textprimitive2d.hxx>
#include <drawinglayer/primitive2d/texthierarchyprimitive2d.hxx>

#include <algorithm>
#include <memory>
#include <vector>
#include <editeng/outliner.hxx>
#include <editeng/bulletinfo.hxx>
#include <editeng/outlobj.hxx>
#include <editeng/editund2.hxx>
#include <comphelper/scopeguard.hxx>
#include <tools/stream.hxx>

using namespace com::sun::star;
using namespace ::cpo;

namespace
{
class Test : public test::BootstrapFixture
{
public:
    Test() {}

    void setUp() override
    {
        test::BootstrapFixture::setUp();
        mpItemPool = new EditEngineItemPool();
        SfxApplication::GetOrCreate();
    }

    void tearDown() override
    {
        mpItemPool.clear();
        test::BootstrapFixture::tearDown();
    }

#if HAVE_MORE_FONTS
    /// Test text portions position when percentage line spacing is set
    void testLineSpacing();
#endif

    void testConstruction();

    /// Test UNO service class that implements text field items.
    void testUnoTextFields();

    /// Test Copy/Paste with hyperlinks in text using Legacy Format
    void testHyperlinkCopyPaste();

    /// A hyperlink spans real text, and typing or deleting inside it grows or shrinks it.
    void testHyperlinkSpanFollowsEdits();

    /// A hyperlink span is listed as a field with its current text.
    void testHyperlinkSpanListedAsField();

    /// Removing a hyperlink keeps its text.
    void testHyperlinkSpanRemove();

    /// A URL span survives a copy and paste as a hyperlink with the same target.
    void testHyperlinkSpanCopyPaste();

    /// An inserted hyperlink is a span over real text.
    void testHyperlinkInsertAsSpan();

    /// Clearing direct formatting drops other attributes but keeps the link.
    void testHyperlinkSpanKeptOnClearFormatting();
    /// The text forwarder removes one attribute from a selection, part of a span included.
    void testForwarderRemovesOneAttribute();
    void testResetAllPropertiesBatchesItems();

    /// A hyperlink span wraps like ordinary text, a legacy wrap span moves to the next line whole.
    void testHyperlinkSpanNoWrapInside();

    /// A legacy wrap link wider than the line breaks at character cells.
    void testHyperlinkSpanLegacyCellBreak();

    /// The text after a wrapped legacy wrap link starts a new line.
    void testHyperlinkSpanLegacyLineEndsAfterLink();

    /// Text glued to a legacy wrap link breaks away from it, like from a placeholder field.
    void testHyperlinkSpanLegacyGluedText();

    /// A word inside a hyperlink span is not split by automatic hyphenation.
    void testHyperlinkSpanNoHyphenation();

    /// A hyperlink span stretches like ordinary text when the line is justified.
    void testHyperlinkSpanJustifiedLikeText();

    /// A legacy wrap link keeps its width when the line is justified, like a placeholder field.
    void testHyperlinkSpanLegacyRigidInJustifiedText();

    /// Test Copy/Paste using Legacy Format
    void testCopyPaste();

    /// Copied text keeps the header, footer and date and time placeholder fields of Impress.
    void testCopyKeepsPresentationFields();

    /// Test that copied list paragraphs keep their bullets and numbers as plain text
    void testCopyListAsPlainText();

    /// Test Paste using HTML
    void testHTMLPaste();

    /// Test Paste using an HTML fragment
    void testHTMLFragmentPaste();

    /// Test Paste using an RTF
    void testRTFPaste();

    /// Test Paste preference HTML/
    void testRTFHTMLPaste();

    /// Test Copy/Paste with selective selection over multiple paragraphs
    void testMultiParaSelCopyPaste();

    /// Test Copy/Paste with Tabs
    void testTabsCopyPaste();

    /// Test hyperlinks
    void testHyperlinkSearch();

    /// Test Copy/Paste with Bold/Italic text using Legacy Format
    void testBoldItalicCopyPaste();

    /// Test Copy/Paste with Underline text using Legacy Format
    void testUnderlineCopyPaste();

    /// Test Copy/Paste with multiple paragraphs
    void testMultiParaCopyPaste();

    /// Test Copy/Paste with multiple paragraphs having Bold/Italic text
    void testParaBoldItalicCopyPaste();

    void testParaStartCopyPaste();

    void testSectionAttributes();

    void testLargeParaCopyPaste();

    void testTransliterate();

    void testTdf147196();

    void testTdf148148();

    void testSingleLine();
    void testMoveParagraph();
    void testCreateLines();
    void testTdf154248MultilineFieldWrapping();
    void testMultilineFieldClipInvariance();
    void testColumnsClippedToTopBand();
    void testMultilineFieldSublineSpacing();
    void testMultilineFieldSelectionHighlight();
    void testTdf151748StaleKashidaArray();
    void testTdf162803StaleKashidaArray();
    void testEscapementNotPreservedOnParaBreak();
    void testJustifyDeleteOverlap();

#if HAVE_MORE_FONTS
    void testAscentCompressedWithLineSpacing();
    void testFillColorMaxAscentFraction();
#endif

    /// Test pasting a URL over selected text creates a hyperlink field
    void testPasteURLOverSelection();

    /// Test that the whole space kept for a bullet selects the paragraph
    void testBulletHitAreaAroundTheBullet();

    void testOutlinerRemoveTrailingParagraphs();
    void testOutlinerAddTextNumbering();
    void testOutlinerLastParagraphIsChild();
    void testOutlinerUndoParaFlag();
    void testOutlinerReadDepth();
    void testNumberStringJoinsCountingLevels();
    void testOutlinerLabelShowsUpperLevels();
    void testNewParagraphRenumbersTheSublevelsBelowIt();
    void testSiblingsOfOneLevelCountUpUnderTheirParent();
    void testASublevelWithNoParentStartsAtOne();
    void testRemovingAnItemRenumbersTheOnesAfterIt();
    void testMovingAnItemToAnotherLevelRenumbersIt();
    // Numbers the paragraphs of rOutliner so that each level shows the levels above it.
    static void prepareChainedNumbering(Outliner& rOutliner, const std::vector<sal_Int16>& rDepths);

    // Fills rOutliner with two bulleted paragraphs whose label runs from 300 to 1200
    // twips, where the second paragraph keeps 500 twips of space above itself.
    static void prepareBulletedParagraphs(Outliner& rOutliner);

    // The y coordinate halfway down the first line of the paragraph.
    static tools::Long firstLineMiddle(Outliner& rOutliner, sal_Int32 nPara);

    /// Test that a character typed over a selection through an input method is one undo step
    void testExtTextInputOverSelectionIsOneUndoStep();
    void testKeyInDeletedParagraph();
    void testOutlinerKeyInDeletedParagraph();
    void testCursorReachesTheSameDepthBelowTheBaseline();
    void testCursorTallerThanTheOutputAreaKeepsItsTop();
    void testCursorTallerThanTheOutputAreaKeepsItsBottom();
    void testEmptyLineNamesTheLineItGetsWithText();
    void testParagraphBreakSpaceIsTheSpaceBetweenParagraphs();
    void testPositionInTheOnlyLineOfFittedText();

    // Fills rOutliner's edit engine so that paragraph 0 holds one URL field
    // long enough to wrap onto several sublines, with rTailText supplying
    // the paragraphs after it, and formats the document.
    static EditEngine& prepareWrappedFieldDocument(Outliner& rOutliner, const OUString& rTailText);

    // Asserts that the field in paragraph 0 wrapped onto several sublines
    // and returns its portion info.
    static const ExtraPortionInfo* getWrappedFieldInfo(EditEngine& rEditEngine);

    DECL_STATIC_LINK(Test, CalcFieldValueHdl, EditFieldInfo*, void);

    CPPUNIT_TEST_SUITE(Test);
#if HAVE_MORE_FONTS
    CPPUNIT_TEST(testLineSpacing);
#endif
    CPPUNIT_TEST(testConstruction);
    CPPUNIT_TEST(testUnoTextFields);
    CPPUNIT_TEST(testHyperlinkCopyPaste);
    CPPUNIT_TEST(testHyperlinkSpanFollowsEdits);
    CPPUNIT_TEST(testHyperlinkSpanListedAsField);
    CPPUNIT_TEST(testHyperlinkSpanRemove);
    CPPUNIT_TEST(testHyperlinkSpanCopyPaste);
    CPPUNIT_TEST(testHyperlinkInsertAsSpan);
    CPPUNIT_TEST(testHyperlinkSpanKeptOnClearFormatting);
    CPPUNIT_TEST(testForwarderRemovesOneAttribute);
    CPPUNIT_TEST(testResetAllPropertiesBatchesItems);
    CPPUNIT_TEST(testHyperlinkSpanNoWrapInside);
    CPPUNIT_TEST(testHyperlinkSpanLegacyCellBreak);
    CPPUNIT_TEST(testHyperlinkSpanLegacyLineEndsAfterLink);
    CPPUNIT_TEST(testHyperlinkSpanLegacyGluedText);
    CPPUNIT_TEST(testHyperlinkSpanNoHyphenation);
    CPPUNIT_TEST(testHyperlinkSpanJustifiedLikeText);
    CPPUNIT_TEST(testHyperlinkSpanLegacyRigidInJustifiedText);
    CPPUNIT_TEST(testCopyPaste);
    CPPUNIT_TEST(testCopyKeepsPresentationFields);
    CPPUNIT_TEST(testCopyListAsPlainText);
    CPPUNIT_TEST(testHTMLPaste);
    CPPUNIT_TEST(testHTMLFragmentPaste);
    CPPUNIT_TEST(testRTFPaste);
    CPPUNIT_TEST(testRTFHTMLPaste);
    CPPUNIT_TEST(testMultiParaSelCopyPaste);
    CPPUNIT_TEST(testTabsCopyPaste);
    CPPUNIT_TEST(testHyperlinkSearch);
    CPPUNIT_TEST(testBoldItalicCopyPaste);
    CPPUNIT_TEST(testUnderlineCopyPaste);
    CPPUNIT_TEST(testMultiParaCopyPaste);
    CPPUNIT_TEST(testParaBoldItalicCopyPaste);
    CPPUNIT_TEST(testParaStartCopyPaste);
    CPPUNIT_TEST(testSectionAttributes);
    CPPUNIT_TEST(testLargeParaCopyPaste);
    CPPUNIT_TEST(testTransliterate);
    CPPUNIT_TEST(testTdf147196);
    CPPUNIT_TEST(testTdf148148);
    CPPUNIT_TEST(testSingleLine);
    CPPUNIT_TEST(testMoveParagraph);
    CPPUNIT_TEST(testCreateLines);
    CPPUNIT_TEST(testTdf154248MultilineFieldWrapping);
    CPPUNIT_TEST(testMultilineFieldClipInvariance);
    CPPUNIT_TEST(testColumnsClippedToTopBand);
    CPPUNIT_TEST(testMultilineFieldSublineSpacing);
    CPPUNIT_TEST(testMultilineFieldSelectionHighlight);
    CPPUNIT_TEST(testTdf151748StaleKashidaArray);
    CPPUNIT_TEST(testTdf162803StaleKashidaArray);
    CPPUNIT_TEST(testEscapementNotPreservedOnParaBreak);
    CPPUNIT_TEST(testJustifyDeleteOverlap);
#if HAVE_MORE_FONTS
    CPPUNIT_TEST(testAscentCompressedWithLineSpacing);
    CPPUNIT_TEST(testFillColorMaxAscentFraction);
#endif
    CPPUNIT_TEST(testPasteURLOverSelection);
    CPPUNIT_TEST(testBulletHitAreaAroundTheBullet);
    CPPUNIT_TEST(testOutlinerRemoveTrailingParagraphs);
    CPPUNIT_TEST(testOutlinerAddTextNumbering);
    CPPUNIT_TEST(testOutlinerLastParagraphIsChild);
    CPPUNIT_TEST(testOutlinerUndoParaFlag);
    CPPUNIT_TEST(testOutlinerReadDepth);
    CPPUNIT_TEST(testNumberStringJoinsCountingLevels);
    CPPUNIT_TEST(testOutlinerLabelShowsUpperLevels);
    CPPUNIT_TEST(testNewParagraphRenumbersTheSublevelsBelowIt);
    CPPUNIT_TEST(testSiblingsOfOneLevelCountUpUnderTheirParent);
    CPPUNIT_TEST(testASublevelWithNoParentStartsAtOne);
    CPPUNIT_TEST(testRemovingAnItemRenumbersTheOnesAfterIt);
    CPPUNIT_TEST(testMovingAnItemToAnotherLevelRenumbersIt);
    CPPUNIT_TEST(testExtTextInputOverSelectionIsOneUndoStep);
    CPPUNIT_TEST(testKeyInDeletedParagraph);
    CPPUNIT_TEST(testOutlinerKeyInDeletedParagraph);
    CPPUNIT_TEST(testCursorReachesTheSameDepthBelowTheBaseline);
    CPPUNIT_TEST(testCursorTallerThanTheOutputAreaKeepsItsTop);
    CPPUNIT_TEST(testCursorTallerThanTheOutputAreaKeepsItsBottom);
    CPPUNIT_TEST(testEmptyLineNamesTheLineItGetsWithText);
    CPPUNIT_TEST(testParagraphBreakSpaceIsTheSpaceBetweenParagraphs);
    CPPUNIT_TEST(testPositionInTheOnlyLineOfFittedText);
    CPPUNIT_TEST_SUITE_END();

private:
    rtl::Reference<EditEngineItemPool> mpItemPool;
};

#if HAVE_MORE_FONTS
void Test::testLineSpacing()
{
    // Create EditEngine's instance
    EditEngine aEditEngine(mpItemPool.get());

    if (aEditEngine.GetRefDevice()->GetDPIY() != 96
        || aEditEngine.GetRefDevice()->GetDPIScaleFactor() != 1.0)
        return;

    // Get EditDoc for current EditEngine's instance
    EditDoc& rDoc = aEditEngine.GetEditDoc();

    // Initially no text should be there
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(OUString(), rDoc.GetParaAsString(sal_Int32(0)));

    // Set initial text
    OUString aText = u"This is multi-line paragraph"_ustr;

    sal_Int32 aTextLen = aText.getLength();
    aEditEngine.SetText(aText);

    // Assert changes - text insertion
    CPPUNIT_ASSERT_EQUAL(aTextLen, rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(aText, rDoc.GetParaAsString(sal_Int32(0)));

    // Select all paragraphs
    ESelection aSelection(0, 0, 0, aTextLen);

    auto doTest = [&](sal_uInt16 nSpace, sal_uInt16 nExpMaxAscent, sal_uInt32 nExpLineHeight) {
        std::unique_ptr<SfxItemSet> pSet(new SfxItemSet(aEditEngine.GetEmptyItemSet()));
        SvxLineSpacingItem aLineSpacing(LINE_SPACE_DEFAULT_HEIGHT, EE_PARA_SBL);
        aLineSpacing.SetPropLineSpace(nSpace);
        pSet->Put(aLineSpacing);

        // Set font
        SvxFontItem aFont(EE_CHAR_FONTINFO);
        aFont.SetFamilyName(u"Liberation Sans"_ustr);
        pSet->Put(aFont);
        SvxFontHeightItem aFontSize(240, 100, EE_CHAR_FONTHEIGHT);
        pSet->Put(aFontSize);

        CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(3), pSet->Count());

        aEditEngine.QuickSetAttribs(*pSet, aSelection);

        // Assert changes
        ParaPortion const& rParaPortion = aEditEngine.GetParaPortions().getRef(0);
        ContentNode* const pNode = &rParaPortion.GetNode();
        const SvxLineSpacingItem& rLSItem = pNode->GetContentAttribs().GetItem(EE_PARA_SBL);
        CPPUNIT_ASSERT_EQUAL(SvxInterLineSpaceRule::Prop, rLSItem.GetInterLineSpaceRule());
        CPPUNIT_ASSERT_EQUAL(nSpace, rLSItem.GetPropLineSpace());

        // Check the first line
        ParagraphInfos aInfo = aEditEngine.GetParagraphInfos(0);
        CPPUNIT_ASSERT_EQUAL(nExpMaxAscent, aInfo.nFirstLineMaxAscent);
        CPPUNIT_ASSERT_EQUAL(nExpLineHeight, aEditEngine.GetLineHeight(0));
    };

    // Test first case - 60%
    doTest(60, 122, 153);

    // Force multiple lines
    aEditEngine.SetPaperSize(Size(1000, 6000));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4), aEditEngine.GetLineCount(0));

    // Test second case - 150%
    doTest(150, 337, 382);

    // Test lower Word limit - 6% (factor 0.06)
    doTest(6, 12, 15);

    // Test upper Word limit - 13200% (factor 132)
    doTest(13200, 33615, 33660);
}
#endif

void Test::testConstruction()
{
    EditEngine aEngine(mpItemPool.get());

    aEngine.SetText(u"I am Edit Engine."_ustr);
}

bool includes(const cpo::uno::Sequence<OUString>& rSeq, std::u16string_view rVal)
{
    for (OUString const& s : rSeq)
        if (s == rVal)
            return true;

    return false;
}

void Test::testUnoTextFields()
{
    {
        // DATE
        rtl::Reference<SvxUnoTextField> xField(new SvxUnoTextField(text::textfield::Type::DATE));
        cpo::uno::Sequence<OUString> aSvcs = xField->getSupportedServiceNames();
        bool bGood = includes(aSvcs, u"com.sun.star.text.textfield.DateTime");
        CPPUNIT_ASSERT_MESSAGE("expected service is not present.", bGood);
    }

    {
        // URL
        rtl::Reference<SvxUnoTextField> xField(new SvxUnoTextField(text::textfield::Type::URL));
        cpo::uno::Sequence<OUString> aSvcs = xField->getSupportedServiceNames();
        bool bGood = includes(aSvcs, u"com.sun.star.text.textfield.URL");
        CPPUNIT_ASSERT_MESSAGE("expected service is not present.", bGood);
    }

    {
        // PAGE
        rtl::Reference<SvxUnoTextField> xField(new SvxUnoTextField(text::textfield::Type::PAGE));
        cpo::uno::Sequence<OUString> aSvcs = xField->getSupportedServiceNames();
        bool bGood = includes(aSvcs, u"com.sun.star.text.textfield.PageNumber");
        CPPUNIT_ASSERT_MESSAGE("expected service is not present.", bGood);
    }

    {
        // PAGES
        rtl::Reference<SvxUnoTextField> xField(new SvxUnoTextField(text::textfield::Type::PAGES));
        cpo::uno::Sequence<OUString> aSvcs = xField->getSupportedServiceNames();
        bool bGood = includes(aSvcs, u"com.sun.star.text.textfield.PageCount");
        CPPUNIT_ASSERT_MESSAGE("expected service is not present.", bGood);
    }

    {
        // TIME
        rtl::Reference<SvxUnoTextField> xField(new SvxUnoTextField(text::textfield::Type::TIME));
        cpo::uno::Sequence<OUString> aSvcs = xField->getSupportedServiceNames();
        bool bGood = includes(aSvcs, u"com.sun.star.text.textfield.DateTime");
        CPPUNIT_ASSERT_MESSAGE("expected service is not present.", bGood);
    }

    {
        // FILE
        rtl::Reference<SvxUnoTextField> xField(
            new SvxUnoTextField(text::textfield::Type::DOCINFO_TITLE));
        cpo::uno::Sequence<OUString> aSvcs = xField->getSupportedServiceNames();
        bool bGood = includes(aSvcs, u"com.sun.star.text.textfield.docinfo.Title");
        CPPUNIT_ASSERT_MESSAGE("expected service is not present.", bGood);
    }

    {
        // TABLE
        rtl::Reference<SvxUnoTextField> xField(new SvxUnoTextField(text::textfield::Type::TABLE));
        cpo::uno::Sequence<OUString> aSvcs = xField->getSupportedServiceNames();
        bool bGood = includes(aSvcs, u"com.sun.star.text.textfield.SheetName");
        CPPUNIT_ASSERT_MESSAGE("expected service is not present.", bGood);
    }

    {
        // EXTENDED TIME
        rtl::Reference<SvxUnoTextField> xField(
            new SvxUnoTextField(text::textfield::Type::EXTENDED_TIME));
        cpo::uno::Sequence<OUString> aSvcs = xField->getSupportedServiceNames();
        bool bGood = includes(aSvcs, u"com.sun.star.text.textfield.DateTime");
        CPPUNIT_ASSERT_MESSAGE("expected service is not present.", bGood);
    }

    {
        // EXTENDED FILE
        rtl::Reference<SvxUnoTextField> xField(
            new SvxUnoTextField(text::textfield::Type::EXTENDED_FILE));
        cpo::uno::Sequence<OUString> aSvcs = xField->getSupportedServiceNames();
        bool bGood = includes(aSvcs, u"com.sun.star.text.textfield.FileName");
        CPPUNIT_ASSERT_MESSAGE("expected service is not present.", bGood);
    }

    {
        // AUTHOR
        rtl::Reference<SvxUnoTextField> xField(new SvxUnoTextField(text::textfield::Type::AUTHOR));
        cpo::uno::Sequence<OUString> aSvcs = xField->getSupportedServiceNames();
        bool bGood = includes(aSvcs, u"com.sun.star.text.textfield.Author");
        CPPUNIT_ASSERT_MESSAGE("expected service is not present.", bGood);
    }

    {
        // MEASURE
        rtl::Reference<SvxUnoTextField> xField(new SvxUnoTextField(text::textfield::Type::MEASURE));
        cpo::uno::Sequence<OUString> aSvcs = xField->getSupportedServiceNames();
        bool bGood = includes(aSvcs, u"com.sun.star.text.textfield.Measure");
        CPPUNIT_ASSERT_MESSAGE("expected service is not present.", bGood);
    }

    {
        // PRESENTATION HEADER
        rtl::Reference<SvxUnoTextField> xField(
            new SvxUnoTextField(text::textfield::Type::PRESENTATION_HEADER));
        cpo::uno::Sequence<OUString> aSvcs = xField->getSupportedServiceNames();
        bool bGood = includes(aSvcs, u"com.sun.star.presentation.textfield.Header");
        CPPUNIT_ASSERT_MESSAGE("expected service is not present.", bGood);
    }

    {
        // PRESENTATION FOOTER
        rtl::Reference<SvxUnoTextField> xField(
            new SvxUnoTextField(text::textfield::Type::PRESENTATION_FOOTER));
        cpo::uno::Sequence<OUString> aSvcs = xField->getSupportedServiceNames();
        bool bGood = includes(aSvcs, u"com.sun.star.presentation.textfield.Footer");
        CPPUNIT_ASSERT_MESSAGE("expected service is not present.", bGood);
    }

    {
        // PRESENTATION DATE TIME
        rtl::Reference<SvxUnoTextField> xField(
            new SvxUnoTextField(text::textfield::Type::PRESENTATION_DATE_TIME));
        cpo::uno::Sequence<OUString> aSvcs = xField->getSupportedServiceNames();
        bool bGood = includes(aSvcs, u"com.sun.star.presentation.textfield.DateTime");
        CPPUNIT_ASSERT_MESSAGE("expected service is not present.", bGood);
    }
}

IMPL_STATIC_LINK(Test, CalcFieldValueHdl, EditFieldInfo*, pInfo, void)
{
    if (!pInfo)
        return;

    const SvxFieldItem& rField = pInfo->GetField();
    const SvxFieldData* pField = rField.GetField();
    if (const SvxURLField* pURLField = dynamic_cast<const SvxURLField*>(pField))
    {
        // URLField
        OUString aURL = pURLField->GetURL();
        switch (pURLField->GetFormat())
        {
            case SvxURLFormat::AppDefault:
            case SvxURLFormat::Repr:
            {
                pInfo->SetRepresentation(pURLField->GetRepresentation());
            }
            break;

            case SvxURLFormat::Url:
            {
                pInfo->SetRepresentation(aURL);
            }
            break;
        }
    }
    else
    {
        OSL_FAIL("Unknown Field");
        pInfo->SetRepresentation(OUString('?'));
    }
}

void Test::testHyperlinkCopyPaste()
{
    // Create Outliner instance
    Outliner aOutliner(mpItemPool.get(), OutlinerMode::TextObject);
    aOutliner.SetCalcFieldValueHdl(LINK(nullptr, Test, CalcFieldValueHdl));

    // Create EditEngine's instance
    EditEngine& aEditEngine = aOutliner.GetEditEngine();

    // Get EditDoc for current EditEngine's instance
    EditDoc& rDoc = aEditEngine.GetEditDoc();

    // New instance must be empty - no initial text
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(OUString(), rDoc.GetParaAsString(sal_Int32(0)));

    // Get corresponding Field Item for inserting URLs in text
    // URL 1
    OUString aURL1 = u"mailto:///user@example.com"_ustr;
    OUString aRepres1 = u"user@example.com"_ustr;
    SvxURLField aURLField1( aURL1, aRepres1, SvxURLFormat::Repr );
    SvxFieldItem aField1( aURLField1, EE_FEATURE_FIELD );
    // URL 2
    OUString aURL2 = u"mailto:///example@domain.com"_ustr;
    OUString aRepres2 = u"example@domain.com"_ustr;
    SvxURLField aURLField2( aURL2, aRepres2, SvxURLFormat::Repr );
    SvxFieldItem aField2( aURLField2, EE_FEATURE_FIELD );

    // Insert initial text
    OUString aParaText = u"sampletextfortestingfeaturefields"_ustr;
    // Positions Ref      .............*13....*20..........
    sal_Int32 aTextLen = aParaText.getLength();
    aEditEngine.SetText(aParaText);

    // Assert changes
    CPPUNIT_ASSERT_EQUAL(aTextLen, rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(aParaText, rDoc.GetParaAsString(sal_Int32(0)));

    // Insert URL 1 as a placeholder field, as document import still does.
    aEditEngine.QuickInsertField(aField1, ESelection(0, 13, 0, 13));

    // Assert Field Count
    CPPUNIT_ASSERT_EQUAL(size_t(1), aEditEngine.GetFieldInfo(0).size());

    // Insert URL 2 after the first field's single placeholder character.
    aEditEngine.QuickInsertField(aField2, ESelection(0, 20 + 1, 0, 20 + 1));

    // Assert Field Count
    CPPUNIT_ASSERT_EQUAL(size_t(2), aEditEngine.GetFieldInfo(0).size());

    // Assert URL Fields and text before copy
    // Check text
    CPPUNIT_ASSERT_EQUAL( aTextLen + aRepres1.getLength() + aRepres2.getLength(), rDoc.GetTextLen() );
    CPPUNIT_ASSERT_EQUAL( u"sampletextforuser@example.comtestingexample@domain.comfeaturefields"_ustr, rDoc.GetParaAsString(sal_Int32(0)) );

    // Check Field 1
    EFieldInfo aURLFieldInfo1 = aEditEngine.GetFieldInfo(sal_Int32(0))[0];
    CPPUNIT_ASSERT_EQUAL(sal_Int32(13), aURLFieldInfo1.aPosition.nIndex);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(EE_FEATURE_FIELD), aURLFieldInfo1.pFieldItem->Which());
    SvxURLField* pURLField1 = dynamic_cast<SvxURLField*>(
        const_cast<SvxFieldData*>(aURLFieldInfo1.pFieldItem->GetField()));
    CPPUNIT_ASSERT(pURLField1);
    CPPUNIT_ASSERT_EQUAL(aURL1, pURLField1->GetURL());
    CPPUNIT_ASSERT_EQUAL(aRepres1, pURLField1->GetRepresentation());

    // Check Field 2
    EFieldInfo aURLFieldInfo2 = aEditEngine.GetFieldInfo(sal_Int32(0))[1];
    CPPUNIT_ASSERT_EQUAL(sal_Int32(21), aURLFieldInfo2.aPosition.nIndex);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(EE_FEATURE_FIELD), aURLFieldInfo2.pFieldItem->Which());
    SvxURLField* pURLField2 = dynamic_cast<SvxURLField*>(
        const_cast<SvxFieldData*>(aURLFieldInfo2.pFieldItem->GetField()));
    CPPUNIT_ASSERT(pURLField2);
    CPPUNIT_ASSERT_EQUAL(aURL2, pURLField2->GetURL());
    CPPUNIT_ASSERT_EQUAL(aRepres2, pURLField2->GetRepresentation());

    // Copy text using legacy format
    uno::Reference<datatransfer::XTransferable> xData
        = aEditEngine.CreateTransferable(ESelection(0, 10, 0, 21));

    // Paste text at the end
    aEditEngine.InsertText(xData, OUString(), rDoc.GetEndPaM(), true);

    // Assert Changes ACP, ACP: after Copy/Paste

    // Check the fields count
    CPPUNIT_ASSERT_EQUAL(size_t(3), aEditEngine.GetFieldInfo(0).size());

    // Check the updated text length
    CPPUNIT_ASSERT_EQUAL(aTextLen + 10 + aRepres1.getLength() * 2 + aRepres2.getLength(),
                         rDoc.GetTextLen());

    // Check the updated text contents
    CPPUNIT_ASSERT_EQUAL( u"sampletextforuser@example.comtestingexample@domain.comfeaturefieldsforuser@example.comtesting"_ustr, rDoc.GetParaAsString(sal_Int32(0)) );

    // Check the Fields and their values

    // Field 1
    EFieldInfo aACPURLFieldInfo1 = aEditEngine.GetFieldInfo(sal_Int32(0))[0];
    CPPUNIT_ASSERT_EQUAL(sal_Int32(13), aACPURLFieldInfo1.aPosition.nIndex);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(EE_FEATURE_FIELD), aACPURLFieldInfo1.pFieldItem->Which());
    SvxURLField* pACPURLField1 = dynamic_cast<SvxURLField*>(
        const_cast<SvxFieldData*>(aACPURLFieldInfo1.pFieldItem->GetField()));
    CPPUNIT_ASSERT(pACPURLField1);
    CPPUNIT_ASSERT_EQUAL(aURL1, pACPURLField1->GetURL());
    CPPUNIT_ASSERT_EQUAL(aRepres1, pACPURLField1->GetRepresentation());

    // Field 2
    EFieldInfo aACPURLFieldInfo2 = aEditEngine.GetFieldInfo(sal_Int32(0))[1];
    CPPUNIT_ASSERT_EQUAL(sal_Int32(21), aACPURLFieldInfo2.aPosition.nIndex);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(EE_FEATURE_FIELD), aACPURLFieldInfo2.pFieldItem->Which());
    SvxURLField* pACPURLField2 = dynamic_cast<SvxURLField*>(
        const_cast<SvxFieldData*>(aACPURLFieldInfo2.pFieldItem->GetField()));
    CPPUNIT_ASSERT(pACPURLField2);
    CPPUNIT_ASSERT_EQUAL(aURL2, pACPURLField2->GetURL());
    CPPUNIT_ASSERT_EQUAL(aRepres2, pACPURLField2->GetRepresentation());

    // Field 3 is the pasted copy, which comes back from flat ODF as a span.
    EFieldInfo aACPURLFieldInfo3 = aEditEngine.GetFieldInfo(sal_Int32(0))[2];
    CPPUNIT_ASSERT_EQUAL(sal_Int32(38), aACPURLFieldInfo3.aPosition.nIndex);
    CPPUNIT_ASSERT_EQUAL(sal_uInt16(EE_CHAR_URL), aACPURLFieldInfo3.pFieldItem->Which());
    SvxURLField* pACPURLField3 = dynamic_cast<SvxURLField*>(
        const_cast<SvxFieldData*>(aACPURLFieldInfo3.pFieldItem->GetField()));
    CPPUNIT_ASSERT(pACPURLField3);
    CPPUNIT_ASSERT_EQUAL(aURL1, pACPURLField3->GetURL());
    CPPUNIT_ASSERT_EQUAL(aRepres1, pACPURLField3->GetRepresentation());
}

// Returns the EE_CHAR_URL attribute of the first paragraph, if there is one.
EECharAttrib lcl_findUrlSpan(EditEngine& rEditEngine)
{
    std::vector<EECharAttrib> aAttribs;
    rEditEngine.GetCharAttribs(0, aAttribs);
    for (const auto& rAttrib : aAttribs)
    {
        if (rAttrib.pAttr && rAttrib.pAttr->Which() == EE_CHAR_URL)
            return rAttrib;
    }
    return EECharAttrib(-1, -1, nullptr);
}

void Test::testHyperlinkSpanFollowsEdits()
{
    EditEngine aEditEngine(mpItemPool.get());
    EditDoc& rDoc = aEditEngine.GetEditDoc();

    aEditEngine.SetText(u"Hello World"_ustr);
    CPPUNIT_ASSERT_EQUAL(u"Hello World"_ustr, rDoc.GetParaAsString(sal_Int32(0)));

    // Mark the word "World" (indices 6 to 11) as a link.
    OUString aURL = u"http://example.com/"_ustr;
    SvxURLField aURLField(aURL, u"World"_ustr, SvxURLFormat::Repr);
    SfxItemSet aSet(aEditEngine.GetEmptyItemSet());
    aSet.Put(SvxFieldItem(aURLField, EE_CHAR_URL));
    aEditEngine.QuickSetAttribs(aSet, ESelection(0, 6, 0, 11));

    // The text keeps its characters, with no placeholder.
    CPPUNIT_ASSERT_EQUAL(u"Hello World"_ustr, rDoc.GetParaAsString(sal_Int32(0)));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(11), rDoc.GetTextLen());

    // The attribute spans exactly the marked text and carries the URL.
    EECharAttrib aSpan = lcl_findUrlSpan(aEditEngine);
    CPPUNIT_ASSERT(aSpan.pAttr);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(6), aSpan.nStart);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(11), aSpan.nEnd);
    auto pField = dynamic_cast<const SvxFieldItem*>(aSpan.pAttr);
    CPPUNIT_ASSERT(pField);
    auto pURLField = dynamic_cast<const SvxURLField*>(pField->GetField());
    CPPUNIT_ASSERT(pURLField);
    CPPUNIT_ASSERT_EQUAL(aURL, pURLField->GetURL());

    // Typing inside the link extends it, the way an ordinary attribute grows.
    aEditEngine.QuickInsertText(u"XX"_ustr, ESelection(0, 8, 0, 8));
    CPPUNIT_ASSERT_EQUAL(u"Hello WoXXrld"_ustr, rDoc.GetParaAsString(sal_Int32(0)));
    aSpan = lcl_findUrlSpan(aEditEngine);
    CPPUNIT_ASSERT(aSpan.pAttr);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(6), aSpan.nStart);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(13), aSpan.nEnd);

    // Deleting inside the link shrinks it again.
    aEditEngine.QuickDelete(ESelection(0, 8, 0, 10));
    CPPUNIT_ASSERT_EQUAL(u"Hello World"_ustr, rDoc.GetParaAsString(sal_Int32(0)));
    aSpan = lcl_findUrlSpan(aEditEngine);
    CPPUNIT_ASSERT(aSpan.pAttr);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(6), aSpan.nStart);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(11), aSpan.nEnd);
}

void Test::testHyperlinkSpanListedAsField()
{
    EditEngine aEditEngine(mpItemPool.get());

    aEditEngine.SetText(u"Hello World"_ustr);

    OUString aURL = u"http://example.com/"_ustr;
    SvxURLField aURLField(aURL, u"World"_ustr, SvxURLFormat::Repr);
    SfxItemSet aSet(aEditEngine.GetEmptyItemSet());
    aSet.Put(SvxFieldItem(aURLField, EE_CHAR_URL));
    aEditEngine.QuickSetAttribs(aSet, ESelection(0, 6, 0, 11));

    // A URL span is reported as a field whose text is the spanned characters.
    std::vector<EFieldInfo> aFieldInfos = aEditEngine.GetFieldInfo(0);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aFieldInfos.size());
    const EFieldInfo& rInfo = aFieldInfos[0];
    CPPUNIT_ASSERT_EQUAL(sal_Int32(6), rInfo.aPosition.nIndex);
    CPPUNIT_ASSERT(rInfo.bTextIsSpanned);
    CPPUNIT_ASSERT_EQUAL(u"World"_ustr, rInfo.aCurrentText);
    auto pUrlField = dynamic_cast<const SvxURLField*>(rInfo.pFieldItem->GetField());
    CPPUNIT_ASSERT(pUrlField);
    CPPUNIT_ASSERT_EQUAL(aURL, pUrlField->GetURL());

    // The field reports the live link text.
    aEditEngine.QuickInsertText(u"XX"_ustr, ESelection(0, 8, 0, 8));
    aFieldInfos = aEditEngine.GetFieldInfo(0);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aFieldInfos.size());
    CPPUNIT_ASSERT_EQUAL(u"WoXXrld"_ustr, aFieldInfos[0].aCurrentText);
    auto pEditedField = dynamic_cast<const SvxURLField*>(aFieldInfos[0].pFieldItem->GetField());
    CPPUNIT_ASSERT(pEditedField);
    CPPUNIT_ASSERT_EQUAL(u"WoXXrld"_ustr, pEditedField->GetRepresentation());
}

void Test::testHyperlinkSpanRemove()
{
    EditEngine aEditEngine(mpItemPool.get());
    EditDoc& rDoc = aEditEngine.GetEditDoc();
    aEditEngine.SetText(u"Hello World"_ustr);

    SvxURLField aURLField(u"http://example.com/"_ustr, u"World"_ustr, SvxURLFormat::Repr);
    SfxItemSet aSet(aEditEngine.GetEmptyItemSet());
    aSet.Put(SvxFieldItem(aURLField, EE_CHAR_URL));
    aEditEngine.QuickSetAttribs(aSet, ESelection(0, 6, 0, 11));
    CPPUNIT_ASSERT(lcl_findUrlSpan(aEditEngine).pAttr);

    // Removing the link attribute over the span drops the link.
    aEditEngine.RemoveAttribs(ESelection(0, 6, 0, 11), false, EE_CHAR_URL);

    // The link is gone but its text stays.
    CPPUNIT_ASSERT(!lcl_findUrlSpan(aEditEngine).pAttr);
    CPPUNIT_ASSERT_EQUAL(u"Hello World"_ustr, rDoc.GetParaAsString(sal_Int32(0)));
}

void Test::testHyperlinkSpanCopyPaste()
{
    Outliner aOutliner(mpItemPool.get(), OutlinerMode::TextObject);
    aOutliner.SetCalcFieldValueHdl(LINK(nullptr, Test, CalcFieldValueHdl));
    EditEngine& rEditEngine = aOutliner.GetEditEngine();
    EditDoc& rDoc = rEditEngine.GetEditDoc();

    rEditEngine.SetText(u"Hello World"_ustr);

    OUString aURL = u"http://example.com/"_ustr;
    SvxURLField aURLField(aURL, u"World"_ustr, SvxURLFormat::Repr);
    SfxItemSet aSet(rEditEngine.GetEmptyItemSet());
    aSet.Put(SvxFieldItem(aURLField, EE_CHAR_URL));
    rEditEngine.QuickSetAttribs(aSet, ESelection(0, 6, 0, 11));

    // Before copying there is exactly the one link.
    CPPUNIT_ASSERT_EQUAL(size_t(1), rEditEngine.GetFieldInfo(0).size());

    uno::Reference<datatransfer::XTransferable> xData
        = rEditEngine.CreateTransferable(ESelection(0, 0, 0, 11));
    rEditEngine.InsertText(xData, OUString(), rDoc.GetEndPaM(), true);

    // The copy adds hyperlinks, all of them spans to the same target.
    std::vector<EFieldInfo> aFieldInfos = rEditEngine.GetFieldInfo(0);
    CPPUNIT_ASSERT(aFieldInfos.size() > 1);
    for (const EFieldInfo& rInfo : aFieldInfos)
    {
        auto pUrlField = dynamic_cast<const SvxURLField*>(rInfo.pFieldItem->GetField());
        CPPUNIT_ASSERT(pUrlField);
        CPPUNIT_ASSERT_EQUAL(aURL, pUrlField->GetURL());
        CPPUNIT_ASSERT(rInfo.bTextIsSpanned);
    }
}

void Test::testHyperlinkInsertAsSpan()
{
    EditEngine aEditEngine(mpItemPool.get());
    EditDoc& rDoc = aEditEngine.GetEditDoc();
    aEditEngine.SetText(u"Go "_ustr);

    // Insert a hyperlink whose shown text is "here" at the end.
    ContentNode* pNode = &rDoc.GetObject(0);
    EditSelection aSel(EditPaM(pNode, 3), EditPaM(pNode, 3));
    SvxURLField aURLField(u"http://example.com/"_ustr, u"here"_ustr, SvxURLFormat::Repr);
    aEditEngine.InsertField(aSel, SvxFieldItem(aURLField, EE_FEATURE_FIELD));

    // The link text is real characters with a URL span, with no placeholder.
    CPPUNIT_ASSERT_EQUAL(u"Go here"_ustr, rDoc.GetParaAsString(sal_Int32(0)));
    EECharAttrib aSpan = lcl_findUrlSpan(aEditEngine);
    CPPUNIT_ASSERT(aSpan.pAttr);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), aSpan.nStart);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(7), aSpan.nEnd);

    std::vector<EFieldInfo> aFieldInfos = aEditEngine.GetFieldInfo(0);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aFieldInfos.size());
    CPPUNIT_ASSERT(aFieldInfos[0].bTextIsSpanned);
    CPPUNIT_ASSERT_EQUAL(u"here"_ustr, aFieldInfos[0].aCurrentText);

    // Typing right after the link does not pull the new text into it.
    aEditEngine.QuickInsertText(u"!"_ustr, ESelection(0, 7, 0, 7));
    CPPUNIT_ASSERT_EQUAL(u"Go here!"_ustr, rDoc.GetParaAsString(sal_Int32(0)));
    aSpan = lcl_findUrlSpan(aEditEngine);
    CPPUNIT_ASSERT(aSpan.pAttr);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), aSpan.nStart);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(7), aSpan.nEnd);
}

void Test::testForwarderRemovesOneAttribute()
{
    // Given a text whose second word is bold:
    EditEngine aEditEngine(mpItemPool.get());
    aEditEngine.SetText(u"Hello World"_ustr);
    SfxItemSet aSet(aEditEngine.GetEmptyItemSet());
    aSet.Put(SvxWeightItem(WEIGHT_BOLD, EE_CHAR_WEIGHT));
    aEditEngine.QuickSetAttribs(aSet, ESelection(0, 6, 0, 11));
    SvxEditEngineForwarder aForwarder(aEditEngine);
    CPPUNIT_ASSERT_EQUAL(SfxItemState::SET,
                         aForwarder.GetItemState(ESelection(0, 6, 0, 11), EE_CHAR_WEIGHT));

    // When removing the weight from the first two letters of that word:
    aForwarder.RemoveAttribs(ESelection(0, 6, 0, 8), EE_CHAR_WEIGHT);

    // Then those letters have no weight of their own and the rest of the word keeps its bold
    CPPUNIT_ASSERT_EQUAL(SfxItemState::DEFAULT,
                         aForwarder.GetItemState(ESelection(0, 6, 0, 8), EE_CHAR_WEIGHT));
    CPPUNIT_ASSERT_EQUAL(SfxItemState::SET,
                         aForwarder.GetItemState(ESelection(0, 8, 0, 11), EE_CHAR_WEIGHT));

    // and removing it from the rest leaves the paragraph without a weight attribute
    aForwarder.RemoveAttribs(ESelection(0, 8, 0, 11), EE_CHAR_WEIGHT);
    std::vector<EECharAttrib> aAttribs;
    aEditEngine.GetCharAttribs(0, aAttribs);
    bool bHasWeight = false;
    for (const EECharAttrib& rAttrib : aAttribs)
        if (rAttrib.pAttr->Which() == EE_CHAR_WEIGHT)
            bHasWeight = true;
    CPPUNIT_ASSERT(!bHasWeight);
    CPPUNIT_ASSERT_EQUAL(u"Hello World"_ustr, aEditEngine.GetText(0));
}

void Test::testResetAllPropertiesBatchesItems()
{
    EditEngine aEngine(mpItemPool.get());
    aEngine.SetText(u"Hello World"_ustr);
    SfxItemSet aParagraph(aEngine.GetEmptyItemSet());
    aParagraph.Put(SvxWeightItem(WEIGHT_LIGHT, EE_CHAR_WEIGHT));
    aParagraph.Put(SvxAdjustItem(SvxAdjust::Right, EE_PARA_JUST));
    aEngine.SetParaAttribs(0, aParagraph);
    aEngine.SetNumberingStartValue(0, 3);
    aEngine.SetNumberingRestart(0, true);
    SfxItemSet aDirect(aEngine.GetEmptyItemSet());
    aDirect.Put(SvxWeightItem(WEIGHT_BOLD, EE_CHAR_WEIGHT));
    aDirect.Put(SvxPostureItem(ITALIC_NORMAL, EE_CHAR_ITALIC));
    aEngine.QuickSetAttribs(aDirect, ESelection(0, 0, 0, 11));
    SfxItemSet aLink(aEngine.GetEmptyItemSet());
    aLink.Put(SvxFieldItem(SvxURLField(u"https://example.com/"_ustr, u"World"_ustr,
                                     SvxURLFormat::Repr), EE_CHAR_URL));
    aEngine.QuickSetAttribs(aLink, ESelection(0, 6, 0, 11));

    SvxEditEngineForwarder aForwarder(aEngine);
    sal_Int32 nUpdates = 0;
    class Source final : public SvxEditSource
    {
        SvxTextForwarder& mrForwarder;
        sal_Int32& mrUpdates;

    public:
        Source(SvxTextForwarder& rForwarder, sal_Int32& rUpdates)
            : mrForwarder(rForwarder)
            , mrUpdates(rUpdates)
        {
        }
        std::unique_ptr<SvxEditSource> Clone() const override
        {
            return std::make_unique<Source>(mrForwarder, mrUpdates);
        }
        SvxTextForwarder* GetTextForwarder() override { return &mrForwarder; }
        void UpdateData() override { ++mrUpdates; }
    } aSource(aForwarder, nUpdates);
    rtl::Reference<SvxUnoText> xText(new SvxUnoText(
        &aSource, ImplGetSvxUnoOutlinerTextCursorSvxPropertySet(), {}));
    rtl::Reference<SvxUnoTextRange> xRange(new SvxUnoTextRange(*xText));
    xRange->SetSelection(ESelection(0, 6, 0, 11));
    aEngine.EnableUndo(true);
    aEngine.GetUndoManager().Clear();
    nUpdates = 0;

    xRange->setAllPropertiesToDefault();

    // Aliases of one item must not create more reset actions than the item range allows.
    const size_t nActions = aEngine.GetUndoManager().GetUndoActionCount();
    CPPUNIT_ASSERT_MESSAGE("reset actions: " + std::to_string(nActions)
                               + ", model updates: " + std::to_string(nUpdates),
                           nActions <= EE_CHAR_END - EE_CHAR_START + 3);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), nUpdates);
    CPPUNIT_ASSERT_EQUAL(WEIGHT_LIGHT, aEngine.GetParaAttribs(0).Get(EE_CHAR_WEIGHT).GetWeight());
    CPPUNIT_ASSERT_EQUAL(SvxAdjust::Right, aEngine.GetParaAttribs(0).Get(EE_PARA_JUST).GetAdjust());
    CPPUNIT_ASSERT_EQUAL(WEIGHT_BOLD,
                         aForwarder.GetAttribs(ESelection(0, 0, 0, 5)).Get(EE_CHAR_WEIGHT).GetWeight());
    CPPUNIT_ASSERT_EQUAL(WEIGHT_LIGHT,
                         aForwarder.GetAttribs(ESelection(0, 6, 0, 11)).Get(EE_CHAR_WEIGHT).GetWeight());
    CPPUNIT_ASSERT_EQUAL(ITALIC_NONE,
                         aForwarder.GetAttribs(ESelection(0, 6, 0, 11)).Get(EE_CHAR_ITALIC).GetPosture());
    // The plain EditEngine forwarder does not implement numbering resets.
    CPPUNIT_ASSERT_EQUAL(sal_Int16(3), aEngine.GetNumberingStartValue(0));
    CPPUNIT_ASSERT(aEngine.IsNumberingRestart(0));
    const auto aFields = aEngine.GetFieldInfo(0);
    CPPUNIT_ASSERT_EQUAL(size_t(1), aFields.size());
    const auto* pURL = dynamic_cast<const SvxURLField*>(aFields[0].pFieldItem->GetField());
    CPPUNIT_ASSERT(pURL);
    CPPUNIT_ASSERT_EQUAL(u"https://example.com/"_ustr, pURL->GetURL());
    CPPUNIT_ASSERT_EQUAL(u"Hello World"_ustr, aEngine.GetText(0));

    // The Outliner forwarder does implement the special numbering properties.
    Outliner aOutliner(mpItemPool.get(), OutlinerMode::OutlineObject);
    aOutliner.SetText(u"Hello World"_ustr, 0);
    aOutliner.SetNumberingStartValue(0, 3);
    aOutliner.SetParaIsNumberingRestart(0, true);
    SvxOutlinerForwarder aOutlineForwarder(aOutliner, false);
    Source aOutlineSource(aOutlineForwarder, nUpdates);
    rtl::Reference<SvxUnoText> xOutlineText(new SvxUnoText(
        &aOutlineSource, ImplGetSvxUnoOutlinerTextCursorSvxPropertySet(), {}));
    nUpdates = 0;
    xOutlineText->setAllPropertiesToDefault();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), nUpdates);
    CPPUNIT_ASSERT_EQUAL(sal_Int16(-1), aOutliner.GetNumberingStartValue(0));
    CPPUNIT_ASSERT(!aOutliner.IsParaIsNumberingRestart(0));
}

void Test::testHyperlinkSpanKeptOnClearFormatting()
{
    EditEngine aEditEngine(mpItemPool.get());
    EditDoc& rDoc = aEditEngine.GetEditDoc();
    aEditEngine.SetText(u"Hello World"_ustr);

    // Mark "World" as a link and also make it bold.
    SvxURLField aURLField(u"http://example.com/"_ustr, u"World"_ustr, SvxURLFormat::Repr);
    SfxItemSet aSet(aEditEngine.GetEmptyItemSet());
    aSet.Put(SvxFieldItem(aURLField, EE_CHAR_URL));
    aSet.Put(SvxWeightItem(WEIGHT_BOLD, EE_CHAR_WEIGHT));
    aEditEngine.QuickSetAttribs(aSet, ESelection(0, 6, 0, 11));
    CPPUNIT_ASSERT(lcl_findUrlSpan(aEditEngine).pAttr);

    // Clearing all direct character formatting removes the bold.
    aEditEngine.RemoveCharAttribs(0, 0);

    std::vector<EECharAttrib> aAttribs;
    aEditEngine.GetCharAttribs(0, aAttribs);
    bool bHasWeight = false;
    for (const auto& rAttrib : aAttribs)
        if (rAttrib.pAttr && rAttrib.pAttr->Which() == EE_CHAR_WEIGHT)
            bHasWeight = true;
    CPPUNIT_ASSERT(!bHasWeight);

    // But the link and its text stay.
    CPPUNIT_ASSERT(lcl_findUrlSpan(aEditEngine).pAttr);
    CPPUNIT_ASSERT_EQUAL(u"Hello World"_ustr, rDoc.GetParaAsString(sal_Int32(0)));
}

// Marks [nStart, nEnd) of the first paragraph as a hyperlink span, legacy wrap or not.
void lcl_markLink(EditEngine& rEditEngine, sal_Int32 nStart, sal_Int32 nEnd, bool bLegacyWrap)
{
    SvxURLField aURLField(u"http://example.com/"_ustr,
                          rEditEngine.GetText(0).copy(nStart, nEnd - nStart), SvxURLFormat::Repr);
    aURLField.SetLegacyWrap(bLegacyWrap);
    SfxItemSet aSet(rEditEngine.GetEmptyItemSet());
    aSet.Put(SvxFieldItem(aURLField, EE_CHAR_URL));
    rEditEngine.QuickSetAttribs(aSet, ESelection(0, nStart, 0, nEnd));
}

// Width of rText laid out alone.
tools::Long lcl_getTextWidth(EditEngine& rEditEngine, const OUString& rText)
{
    rEditEngine.SetPaperSize(Size(100000, 2000));
    rEditEngine.SetText(rText);
    rEditEngine.QuickFormatDoc(false);
    return rEditEngine.CalcTextWidth();
}

// Sets rText with a hyperlink span over [nStart, nEnd), on a paper just wider than rFittingText.
void lcl_setLinkText(EditEngine& rEditEngine, const OUString& rText, sal_Int32 nStart,
                     sal_Int32 nEnd, const OUString& rFittingText, bool bLegacyWrap)
{
    const tools::Long nWidth = lcl_getTextWidth(rEditEngine, rFittingText);
    rEditEngine.SetText(rText);
    lcl_markLink(rEditEngine, nStart, nEnd, bLegacyWrap);
    rEditEngine.SetPaperSize(Size(nWidth + 1, 2000));
    rEditEngine.QuickFormatDoc(false);
}

sal_Int32 lcl_getLineStart(EditEngine& rEditEngine, sal_Int32 nLine)
{
    return rEditEngine.GetParaPortions().getRef(0).GetLines()[nLine].GetStart();
}

void Test::testHyperlinkSpanNoWrapInside()
{
    EditEngine aEditEngine(mpItemPool.get());

    // The paper holds "ab example li".
    lcl_setLinkText(aEditEngine, u"ab example link"_ustr, 3, 15, u"ab example li"_ustr, false);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aEditEngine.GetLineCount(0));

    // An ordinary link breaks at the blank inside it.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(11), lcl_getLineStart(aEditEngine, 1));

    // A legacy wrap link moves to the second line whole.
    lcl_setLinkText(aEditEngine, u"ab example link"_ustr, 3, 15, u"ab example li"_ustr, true);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aEditEngine.GetLineCount(0));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), lcl_getLineStart(aEditEngine, 1));
}

void Test::testHyperlinkSpanLegacyCellBreak()
{
    EditEngine aEditEngine(mpItemPool.get());

    // The paper holds "cc dd e". An ordinary link breaks after "ab cc ".
    lcl_setLinkText(aEditEngine, u"ab cc dd ee ff gg hh"_ustr, 3, 20, u"cc dd e"_ustr, false);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(6), lcl_getLineStart(aEditEngine, 1));

    // A legacy wrap link starts the second line and breaks inside "ee".
    lcl_setLinkText(aEditEngine, u"ab cc dd ee ff gg hh"_ustr, 3, 20, u"cc dd e"_ustr, true);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), lcl_getLineStart(aEditEngine, 1));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(10), lcl_getLineStart(aEditEngine, 2));
}

void Test::testHyperlinkSpanLegacyLineEndsAfterLink()
{
    EditEngine aEditEngine(mpItemPool.get());

    // The legacy wrap link "cc dd ee" wraps onto a third line, which has room for " ff gg".
    lcl_setLinkText(aEditEngine, u"ab cc dd ee ff gg"_ustr, 3, 11, u"cc dd e"_ustr, true);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4), aEditEngine.GetLineCount(0));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(10), lcl_getLineStart(aEditEngine, 2));

    // The text after the link starts a new line.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(11), lcl_getLineStart(aEditEngine, 3));
}

void Test::testHyperlinkSpanLegacyGluedText()
{
    EditEngine aEditEngine(mpItemPool.get());

    // The legacy wrap link "cc dd" follows "(", and the paper holds "aa (cc". The "(" stays on the
    // first line.
    lcl_setLinkText(aEditEngine, u"aa (cc dd"_ustr, 4, 9, u"aa (cc"_ustr, true);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(4), lcl_getLineStart(aEditEngine, 1));

    // The legacy wrap link "bb cc" is followed by ".", and the paper holds the text up to the link
    // end. Only the "." moves.
    lcl_setLinkText(aEditEngine, u"aa bb cc."_ustr, 3, 8, u"aa bb cc"_ustr, true);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(8), lcl_getLineStart(aEditEngine, 1));

    // An ordinary link takes the "." along, from the blank inside it.
    lcl_setLinkText(aEditEngine, u"aa bb cc."_ustr, 3, 8, u"aa bb cc"_ustr, false);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(6), lcl_getLineStart(aEditEngine, 1));
}

class TestHyphenatedWord : public cppu::WeakImplHelper<css::linguistic2::XHyphenatedWord>
{
    OUString maWord;
    css::lang::Locale maLocale;
    sal_Int16 mnPos;

public:
    TestHyphenatedWord(OUString aWord, css::lang::Locale aLocale, sal_Int16 nPos)
        : maWord(std::move(aWord))
        , maLocale(std::move(aLocale))
        , mnPos(nPos)
    {
    }

    virtual OUString getWord() override { return maWord; }
    virtual css::lang::Locale getLocale() override { return maLocale; }
    virtual sal_Int16 getHyphenationPos() override { return mnPos; }
    virtual OUString getHyphenatedWord() override { return maWord; }
    virtual sal_Int16 getHyphenPos() override { return mnPos; }
    virtual bool isAlternativeSpelling() override { return false; }
};

// Splits any word at the largest allowed position, so no dictionary is needed.
class TestHyphenator : public cppu::WeakImplHelper<css::linguistic2::XHyphenator>
{
public:
    virtual cpo::uno::Sequence<css::lang::Locale> getLocales() override { return {}; }
    virtual bool hasLocale(const css::lang::Locale&) override { return true; }

    virtual cpo::uno::Reference<css::linguistic2::XHyphenatedWord>
    hyphenate(const OUString& rWord, const css::lang::Locale& rLocale, sal_Int16 nMaxLeading,
              const cpo::uno::Sequence<css::beans::PropertyValue>&) override
    {
        const sal_Int16 nLeading
            = std::min<sal_Int16>(nMaxLeading, static_cast<sal_Int16>(rWord.getLength() - 2));
        if (nLeading < 2)
            return nullptr;
        return new TestHyphenatedWord(rWord, rLocale, nLeading - 1);
    }

    virtual cpo::uno::Reference<css::linguistic2::XHyphenatedWord>
    queryAlternativeSpelling(const OUString&, const css::lang::Locale&, sal_Int16,
                             const cpo::uno::Sequence<css::beans::PropertyValue>&) override
    {
        return nullptr;
    }

    virtual cpo::uno::Reference<css::linguistic2::XPossibleHyphens>
    createPossibleHyphens(const OUString&, const css::lang::Locale&,
                          const cpo::uno::Sequence<css::beans::PropertyValue>&) override
    {
        return nullptr;
    }
};

void Test::testHyperlinkSpanNoHyphenation()
{
    EditEngine aEditEngine(mpItemPool.get());
    cpo::uno::Reference<css::linguistic2::XHyphenator> xHyphenator(new TestHyphenator);
    aEditEngine.SetHyphenator(xHyphenator);
    aEditEngine.SetPaperSize(Size(10000, 2000));
    aEditEngine.SetText(u"aa hyphenation"_ustr);

    SfxItemSet aParaSet(aEditEngine.GetEmptyItemSet());
    aParaSet.Put(SfxBoolItem(EE_PARA_HYPHENATE, true));
    aEditEngine.SetParaAttribs(0, aParaSet);

    // Narrow the paper so "hyphenation" no longer fits on the first line.
    aEditEngine.QuickFormatDoc(false);
    const tools::Long nFullWidth = aEditEngine.CalcTextWidth();
    aEditEngine.SetPaperSize(Size(nFullWidth - 10, 2000));
    aEditEngine.QuickFormatDoc(false);

    // The plain word is hyphenated: part of it stays on the first line.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aEditEngine.GetLineCount(0));
    CPPUNIT_ASSERT_GREATER(sal_Int32(3),
                           aEditEngine.GetParaPortions().getRef(0).GetLines()[1].GetStart());

    // As a hyperlink the word is not hyphenated and moves to the second line.
    SvxURLField aURLField(u"http://example.com/"_ustr, u"hyphenation"_ustr, SvxURLFormat::Repr);
    SfxItemSet aSet(aEditEngine.GetEmptyItemSet());
    aSet.Put(SvxFieldItem(aURLField, EE_CHAR_URL));
    aEditEngine.QuickSetAttribs(aSet, ESelection(0, 3, 0, 14));
    aEditEngine.QuickFormatDoc(false);

    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aEditEngine.GetLineCount(0));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3),
                         aEditEngine.GetParaPortions().getRef(0).GetLines()[1].GetStart());
}

// Lays out "aa bb cc dd end" on two lines with "bb cc" as a hyperlink span, then justifies the
// paragraph. Returns how much the blank inside the link and the blank before it widen.
std::pair<double, double> lcl_getJustifiedGapGrowth(EditEngine& rEditEngine, bool bLegacyWrap)
{
    rEditEngine.SetPaperSize(Size(10000, 2000));
    rEditEngine.SetText(u"aa bb cc dd end"_ustr);
    // The blank at 5 is inside the link, the ones at 2, 8 and 11 are outside.
    lcl_markLink(rEditEngine, 3, 8, bLegacyWrap);
    rEditEngine.QuickFormatDoc(false);
    const tools::Long nFullWidth = rEditEngine.CalcTextWidth();

    // Two lines: "aa bb cc dd " and "end". Only the first line is justified.
    rEditEngine.SetPaperSize(Size(nFullWidth - 10, 2000));
    rEditEngine.QuickFormatDoc(false);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rEditEngine.GetLineCount(0));

    const auto aGapAt = [&rEditEngine](sal_Int32 nCharacter) {
        EditLine const& rLine = rEditEngine.GetParaPortions().getRef(0).GetLines()[0];
        return rLine.GetCharPosArray()[nCharacter] - rLine.GetCharPosArray()[nCharacter - 1];
    };
    // Justification widens a blank by moving the character positions up to the end of its text
    // portion. The blank at 8 starts the portion after the link, so its width does not show as a
    // difference of two positions, while the blank at 2 and the one at 5 sit inside a portion.
    const double fInsideGap = aGapAt(5);
    const double fOutsideGap = aGapAt(2);

    SfxItemSet aParagraphSet(rEditEngine.GetEmptyItemSet());
    aParagraphSet.Put(SvxAdjustItem(SvxAdjust::Block, EE_PARA_JUST));
    rEditEngine.SetParaAttribs(0, aParagraphSet);
    rEditEngine.QuickFormatDoc(false);

    return { aGapAt(5) - fInsideGap, aGapAt(2) - fOutsideGap };
}

void Test::testHyperlinkSpanJustifiedLikeText()
{
    EditEngine aEditEngine(mpItemPool.get());
    const auto [fInsideGrowth, fOutsideGrowth]
        = lcl_getJustifiedGapGrowth(aEditEngine, /*bLegacyWrap=*/false);

    // The blank inside the link stretches like the one outside it. The space left over after an
    // even split goes to some blanks only, one unit each.
    CPPUNIT_ASSERT(fOutsideGrowth > 0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(fOutsideGrowth, fInsideGrowth, 1.01);
}

void Test::testHyperlinkSpanLegacyRigidInJustifiedText()
{
    EditEngine aEditEngine(mpItemPool.get());
    const auto [fInsideGrowth, fOutsideGrowth]
        = lcl_getJustifiedGapGrowth(aEditEngine, /*bLegacyWrap=*/true);

    // Only the blank outside the link stretches.
    CPPUNIT_ASSERT(fOutsideGrowth > 0);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.0, fInsideGrowth, 0.01);
}

void Test::testCopyPaste()
{
    // Create EditEngine's instance
    EditEngine aEditEngine(mpItemPool.get());

    // Get EditDoc for current EditEngine's instance
    EditDoc& rDoc = aEditEngine.GetEditDoc();

    // Initially no text should be there
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(OUString(), rDoc.GetParaAsString(sal_Int32(0)));

    // Set initial text
    OUString aText = u"This is custom initial text"_ustr;
    sal_Int32 aTextLen = aText.getLength();
    aEditEngine.SetText(aText);

    // Assert changes
    CPPUNIT_ASSERT_EQUAL(aTextLen, rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(aText, rDoc.GetParaAsString(sal_Int32(0)));

    // Copy initial text using legacy format
    uno::Reference<datatransfer::XTransferable> xData
        = aEditEngine.CreateTransferable(ESelection(0, 0, 0, aTextLen));

    // Paste text at the end
    aEditEngine.InsertText(xData, OUString(), rDoc.GetEndPaM(), true);

    // Assert changes
    CPPUNIT_ASSERT_EQUAL(aTextLen + aTextLen, rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(OUString(aText + aText), rDoc.GetParaAsString(sal_Int32(0)));
}

void Test::testCopyKeepsPresentationFields()
{
    // Given a paragraph with a header, a footer and a date and time field:
    EditEngine aEditEngine(mpItemPool.get());
    aEditEngine.SetText(u"x"_ustr);
    aEditEngine.QuickInsertField(SvxFieldItem(SvxHeaderField(), EE_FEATURE_FIELD),
                                 ESelection(0, 1, 0, 1));
    aEditEngine.QuickInsertField(SvxFieldItem(SvxFooterField(), EE_FEATURE_FIELD),
                                 ESelection(0, 2, 0, 2));
    aEditEngine.QuickInsertField(SvxFieldItem(SvxDateTimeField(), EE_FEATURE_FIELD),
                                 ESelection(0, 3, 0, 3));
    CPPUNIT_ASSERT_EQUAL(size_t(3), aEditEngine.GetFieldInfo(0).size());

    // When the whole paragraph is copied:
    EditDoc& rDoc = aEditEngine.GetEditDoc();
    uno::Reference<datatransfer::XTransferable> xData
        = aEditEngine.CreateTransferable(ESelection(0, 0, 0, rDoc.GetObject(0).Len()));

    // Then the ODF text of the copy has the three fields as elements of the presentation
    // namespace:
    datatransfer::DataFlavor aFlavor;
    SotExchange::GetFormatDataFlavor(SotClipboardFormatId::EDITENGINE_ODF_TEXT_FLAT, aFlavor);
    CPPUNIT_ASSERT(xData->isDataFlavorSupported(aFlavor));
    uno::Sequence<sal_Int8> aBytes;
    xData->getTransferData(aFlavor) >>= aBytes;
    OString aXml(reinterpret_cast<const char*>(aBytes.getConstArray()), aBytes.getLength());
    CPPUNIT_ASSERT_MESSAGE(aXml.getStr(), aXml.indexOf("<presentation:header") >= 0);
    CPPUNIT_ASSERT_MESSAGE(aXml.getStr(), aXml.indexOf("<presentation:footer") >= 0);
    CPPUNIT_ASSERT_MESSAGE(aXml.getStr(), aXml.indexOf("<presentation:date-time") >= 0);
}

void Test::testCopyListAsPlainText()
{
    // Given a bulleted paragraph, a numbered paragraph one level below it and a paragraph that
    // is not in the list:
    Outliner aOutliner(mpItemPool.get(), OutlinerMode::TextObject);
    aOutliner.SetText(u"First\nSecond\nThird"_ustr, 0);
    SvxNumRule aNumRule(SvxNumRuleFlags::BULLET_REL_SIZE, 2, false);
    SvxNumberFormat aBulletFormat(SVX_NUM_CHAR_SPECIAL);
    aBulletFormat.SetBulletChar(0x2022);
    aNumRule.SetLevel(0, aBulletFormat);
    SvxNumberFormat aNumberFormat(SVX_NUM_ARABIC);
    aNumberFormat.SetListFormat(u""_ustr, u"."_ustr, 1);
    aNumRule.SetLevel(1, aNumberFormat);
    SfxItemSet aAttribs(aOutliner.GetEmptyItemSet());
    aAttribs.Put(SvxNumBulletItem(std::move(aNumRule), EE_PARA_NUMBULLET));
    for (sal_Int32 nPara = 0; nPara < 3; ++nPara)
        aOutliner.SetParaAttribs(nPara, aAttribs);
    aOutliner.SetDepth(0, 0);
    aOutliner.SetDepth(1, 1);
    aOutliner.SetDepth(2, -1);
    EditEngine& rEditEngine = aOutliner.GetEditEngine();

    auto getPlainText = [&rEditEngine](const ESelection& rSelection) {
        uno::Reference<datatransfer::XTransferable> xData
            = rEditEngine.CreateTransferable(rSelection);
        datatransfer::DataFlavor aFlavor;
        SotExchange::GetFormatDataFlavor(SotClipboardFormatId::STRING, aFlavor);
        OUString aText;
        xData->getTransferData(aFlavor) >>= aText;
        return aText;
    };

    // When copying all three paragraphs, then the plain text starts each list paragraph with its
    // label, and the nested one is indented:
    CPPUNIT_ASSERT_EQUAL(u"\u2022 First\n    1. Second\nThird"_ustr,
                         getPlainText(ESelection(0, 0, 2, 5)));

    // When the copy starts inside a paragraph, then that paragraph has no label:
    CPPUNIT_ASSERT_EQUAL(u"rst\n    1. Second"_ustr, getPlainText(ESelection(0, 2, 1, 6)));

    // When the copy ends at the start of the next paragraph, then that paragraph adds no label:
    CPPUNIT_ASSERT_EQUAL(u"\u2022 First\n"_ustr, getPlainText(ESelection(0, 0, 1, 0)));

    // When copying a part of a single paragraph, then the plain text is just that part:
    CPPUNIT_ASSERT_EQUAL(u"First"_ustr, getPlainText(ESelection(0, 0, 0, 5)));
}

/// XTransferable implementation that provides simple HTML content.
class TestTransferable : public cppu::WeakImplHelper<datatransfer::XTransferable>
{
    std::vector<OString> m_aContent;
    std::vector<OUString> m_aMimeType;

public:
    TestTransferable(const std::vector<OString>& rContent, const std::vector<OUString>& rMimeType);
    cpo::uno::Any getTransferData(const datatransfer::DataFlavor& rFlavor) override;
    cpo::uno::Sequence<datatransfer::DataFlavor> getTransferDataFlavors() override;
    bool isDataFlavorSupported(const datatransfer::DataFlavor& rFlavor) override;
};

TestTransferable::TestTransferable(const std::vector<OString>& rContent, const std::vector<OUString>& rMimeType)
    : m_aContent(rContent)
    , m_aMimeType(rMimeType)
{
    CPPUNIT_ASSERT_EQUAL(m_aContent.size(), m_aMimeType.size());
}

cpo::uno::Any TestTransferable::getTransferData(const datatransfer::DataFlavor& rFlavor)
{
    for (size_t nType = 0; nType < m_aMimeType.size(); ++nType)
    {
        if (rFlavor.MimeType == m_aMimeType[nType])
        {
            cpo::uno::Any aRet;
            SvMemoryStream aStream;
            aStream.WriteOString(m_aContent[nType]);
            aRet <<= cpo::uno::Sequence<sal_Int8>(static_cast<const sal_Int8*>(aStream.GetData()),
                                             aStream.GetSize());
            return aRet;
        }
    }
    return {};
}

cpo::uno::Sequence<datatransfer::DataFlavor> TestTransferable::getTransferDataFlavors()
{
    std::vector<datatransfer::DataFlavor> aFlavourVac;
    for (size_t nType = 0; nType < m_aMimeType.size(); ++nType)
    {
        datatransfer::DataFlavor aFlavor;
        aFlavor.DataType = cppu::UnoType<cpo::uno::Sequence<sal_Int8>>::get();
        aFlavor.MimeType = m_aMimeType[nType];
        aFlavor.HumanPresentableName = aFlavor.MimeType;
        aFlavourVac.push_back(aFlavor);
    }
    cpo::uno::Sequence<datatransfer::DataFlavor> aFlavors(aFlavourVac.data(), m_aMimeType.size());
    return aFlavors;
}

bool TestTransferable::isDataFlavorSupported(const datatransfer::DataFlavor& rFlavor)
{
    for (size_t nType = 0; nType < m_aMimeType.size(); ++nType)
    {
        if (rFlavor.MimeType == m_aMimeType[nType]
            && rFlavor.DataType == cppu::UnoType<cpo::uno::Sequence<sal_Int8>>::get())
            return true;
    }
    return false;
}

void Test::testHTMLPaste()
{
    // Given an empty editeng document:
    EditEngine aEditEngine(mpItemPool.get());
    EditDoc& rDoc = aEditEngine.GetEditDoc();
    //OString aHTML("<!DOCTYPE html>\n<html><body>test</body></html>"_ostr);
    std::vector<OString> aContent({ "<!DOCTYPE html>\n<html><body>test</body></html>"_ostr });
    std::vector<OUString> aMime({ u"text/html"_ustr });

    uno::Reference<datatransfer::XTransferable> xData(new TestTransferable(aContent, aMime));
    // When trying to paste HTML:
    aEditEngine.InsertText(xData, OUString(), rDoc.GetEndPaM(), true);

    // Then make sure the text gets pasted:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: test
    // - Actual  :
    // i.e. RTF and plain text paste worked, but not HTML.
    CPPUNIT_ASSERT_EQUAL(u"test"_ustr, rDoc.GetParaAsString(static_cast<sal_Int32>(0)));
}

void Test::testHTMLFragmentPaste()
{
    // Given an empty editeng document:
    EditEngine aEditEngine(mpItemPool.get());
    EditDoc& rDoc = aEditEngine.GetEditDoc();
    std::vector<OString> aContent({ "a<b>b</b>c"_ostr });
    std::vector<OUString> aMime({ u"text/html"_ustr });

    uno::Reference<datatransfer::XTransferable> xData(new TestTransferable(aContent, aMime));

    // When trying to paste an HTML fragment:
    aEditEngine.InsertText(xData, OUString(), rDoc.GetEndPaM(), true);

    // Then make sure the text gets pasted:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: abc
    // - Actual  :
    // i.e. a HTML fragment without a proper header was ignored on paste.
    CPPUNIT_ASSERT_EQUAL(u"abc"_ustr, rDoc.GetParaAsString(static_cast<sal_Int32>(0)));
}

void Test::testRTFPaste()
{
    // Given an empty editeng document:
    EditEngine aEditEngine(mpItemPool.get());
    EditDoc& rDoc = aEditEngine.GetEditDoc();
    std::vector<OString> aContent(
        { "{\\rtf1\\adeflang1025\\ansi{\\ul www.libreoffice.org}}"_ostr });
    std::vector<OUString> aMime({ u"text/richtext"_ustr });
    uno::Reference<datatransfer::XTransferable> xData(new TestTransferable(aContent, aMime));

    // When trying to paste HTML:
    aEditEngine.InsertText(xData, OUString(), rDoc.GetEndPaM(), true);

    // Then make sure the text gets pasted:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: www.libreoffice.org
    // - Actual  :
    // i.e. RTF and plain text paste worked, but not HTML.
    CPPUNIT_ASSERT_EQUAL(u"www.libreoffice.org"_ustr,
                         rDoc.GetParaAsString(static_cast<sal_Int32>(0)));
}

void Test::testRTFHTMLPaste()
{
    // Given an empty editeng document:
    EditEngine aEditEngine(mpItemPool.get());
    EditDoc& rDoc = aEditEngine.GetEditDoc();
    std::vector<OString> aContent(
        { "{\\rtf1\\adeflang1025\\ansi{\\ul www.libreoffice.org}}"_ostr,
          "Version:1.0\nStartHTML:0000000121\n"
          "EndHTML:0000000596\n"
          "StartFragment:0000000519\n"
          "EndFragment:0000000579\n"
          "<!DOCTYPE html><html><head><meta http-equiv=\"content-type\" content=\"text/html; "
          "charset=utf-8\"/>"
          "<title></title><meta name=\"generator\" content=\"LibreOffice 7.4.5.1 (Windows)\"/>"
          "<style type=\"text/css\">@page { size: 21cm 29.7cm; margin: 2cm }"
          "p{ line-height: 115%; margin-bottom: 0.25cm; background: transparent }</style>"
          "</head><body lang=\"de-DE\" link=\"#000080\" vlink=\"#800000\" dir=\"ltr\">"
          "<p style=\"line-height: 100%; margin-bottom: 0cm\">abc</p></body></html>"_ostr });
    std::vector<OUString> aMime(
        { u"text/richtext"_ustr,
          u"application/x-openoffice-html-simple;windows_formatname=\"HTML Format\""_ustr });
    uno::Reference<datatransfer::XTransferable> xData(new TestTransferable(aContent, aMime));

    // When trying to paste HTML:
    aEditEngine.InsertText(xData, OUString(), rDoc.GetEndPaM(), true);

    // Then make sure the text gets pasted:
    // expected "abc"
    // wrong: www.libreoffice.org
    // i.e. HTML is preferred over HTML.
    CPPUNIT_ASSERT_EQUAL(u"abc"_ustr, rDoc.GetParaAsString(static_cast<sal_Int32>(0)));
}
void Test::testMultiParaSelCopyPaste()
{
    // Create EditEngine's instance
    EditEngine aEditEngine(mpItemPool.get());

    // Get EditDoc for current EditEngine's instance
    EditDoc& rDoc = aEditEngine.GetEditDoc();

    // Initially no text should be there
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(OUString(), rDoc.GetParaAsString(sal_Int32(0)));

    // Insert initial text
    OUString aFirstPara = u"This is first paragraph"_ustr;
    // Selection Ref       ........8..............
    OUString aSecondPara = u"This is second paragraph"_ustr;
    // Selection Ref        .............14.........
    OUString aThirdPara = u"This is third paragraph"_ustr;
    OUString aText = aFirstPara + "\n" + aSecondPara + "\n" + aThirdPara;
    sal_Int32 aTextLen = aFirstPara.getLength() + aSecondPara.getLength() + aThirdPara.getLength();
    aEditEngine.SetText( aText );
    OUString aCopyText = u"first paragraphThis is second"_ustr;
    sal_Int32 aCopyTextLen = aCopyText.getLength();

    // Assert changes
    CPPUNIT_ASSERT_EQUAL(aTextLen, rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(aFirstPara, rDoc.GetParaAsString(sal_Int32(0)));
    CPPUNIT_ASSERT_EQUAL(aSecondPara, rDoc.GetParaAsString(sal_Int32(1)));
    CPPUNIT_ASSERT_EQUAL(aThirdPara, rDoc.GetParaAsString(sal_Int32(2)));

    // Copy initial text using legacy format
    uno::Reference<datatransfer::XTransferable> xData
        = aEditEngine.CreateTransferable(ESelection(0, 8, 1, 14));

    // Paste text at the end
    aEditEngine.InsertText(xData, OUString(), rDoc.GetEndPaM(), true);

    // Assert changes
    OUString aThirdParaAfterCopyPaste = aThirdPara + "first paragraph";
    CPPUNIT_ASSERT_EQUAL( aTextLen + aCopyTextLen, rDoc.GetTextLen() );
    CPPUNIT_ASSERT_EQUAL( aFirstPara, rDoc.GetParaAsString(sal_Int32(0)) );
    CPPUNIT_ASSERT_EQUAL( aSecondPara, rDoc.GetParaAsString(sal_Int32(1)) );
    CPPUNIT_ASSERT_EQUAL( aThirdParaAfterCopyPaste, rDoc.GetParaAsString(sal_Int32(2)) );
    CPPUNIT_ASSERT_EQUAL( u"This is second"_ustr, rDoc.GetParaAsString(sal_Int32(3)) );
}

void Test::testTabsCopyPaste()
{
    // Create EditEngine's instance
    EditEngine aEditEngine(mpItemPool.get());

    // Get EditDoc for current EditEngine's instance
    EditDoc& rDoc = aEditEngine.GetEditDoc();

    // New instance must be empty - no initial text
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(OUString(), rDoc.GetParaAsString(sal_Int32(0)));

    // Get corresponding Item for inserting tabs in the text
    SfxVoidItem aTab(EE_FEATURE_TAB);

    // Insert initial text
    OUString aParaText = u"sampletextfortestingtab"_ustr;
    // Positions Ref      ......*6...............*23
    sal_Int32 aTextLen = aParaText.getLength();
    aEditEngine.SetText(aParaText);

    // Assert changes
    CPPUNIT_ASSERT_EQUAL(aTextLen, rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(aParaText, rDoc.GetParaAsString(sal_Int32(0)));

    // Insert tab 1 at desired position
    ContentNode* pNode = &rDoc.GetObject(0);
    EditSelection aSel1(EditPaM(pNode, 6), EditPaM(pNode, 6));
    aEditEngine.InsertFeature(aSel1, aTab);

    // Assert changes
    CPPUNIT_ASSERT_EQUAL( aTextLen + 1, rDoc.GetTextLen() );
    CPPUNIT_ASSERT_EQUAL( u"sample\ttextfortestingtab"_ustr, rDoc.GetParaAsString(sal_Int32(0)) );

    // Insert tab 2 at desired position
    EditSelection aSel2(EditPaM(pNode, 23 + 1), EditPaM(pNode, 23 + 1));
    aEditEngine.InsertFeature(aSel2, aTab);

    // Assert changes
    CPPUNIT_ASSERT_EQUAL( aTextLen + 2, rDoc.GetTextLen() );
    CPPUNIT_ASSERT_EQUAL( u"sample\ttextfortestingtab\t"_ustr, rDoc.GetParaAsString(sal_Int32(0)) );

    // Copy text using legacy format
    uno::Reference<datatransfer::XTransferable> xData
        = aEditEngine.CreateTransferable(ESelection(0, 6, 0, aTextLen + 2));

    // Paste text at the end
    aEditEngine.InsertText(xData, OUString(), rDoc.GetEndPaM(), true);

    // Assert changes
    CPPUNIT_ASSERT_EQUAL( aTextLen + aTextLen - 6 + 4, rDoc.GetTextLen() );
    CPPUNIT_ASSERT_EQUAL( u"sample\ttextfortestingtab\t\ttextfortestingtab\t"_ustr, rDoc.GetParaAsString(sal_Int32(0)) );
}

class UrlEditEngine : public EditEngine
{
public:
    explicit UrlEditEngine(SfxItemPool* pPool)
        : EditEngine(pPool)
    {
    }

    virtual OUString CalcFieldValue(const SvxFieldItem&, sal_Int32, sal_Int32,
                                    std::optional<Color>&, std::optional<Color>&,
                                    std::optional<FontLineStyle>&) override
    {
        return u"jim@bob.com"_ustr; // a sophisticated view of value:
    }
};

// Odd accounting for hyperlink position & size etc.
// https://bugzilla.novell.com/show_bug.cgi?id=467459
void Test::testHyperlinkSearch()
{
    UrlEditEngine aEngine(mpItemPool.get());
    EditDoc& rDoc = aEngine.GetEditDoc();

    OUString aSampleText = u"Please write email to . if you find a fish(not a dog)."_ustr;
    aEngine.SetText(aSampleText);

    CPPUNIT_ASSERT_EQUAL_MESSAGE("set text", aSampleText, rDoc.GetParaAsString(sal_Int32(0)));

    ContentNode* pNode = &rDoc.GetObject(0);
    SvxURLField aURLField(u"mailto:///jim@bob.com"_ustr, u"jim@bob.com"_ustr,
                          SvxURLFormat::Repr);
    SvxFieldItem aField(aURLField, EE_FEATURE_FIELD);

    // A placeholder field, to test the expand and unexpand handling.
    aEngine.QuickInsertField(aField, ESelection(0, 22, 0, 22));

    OUString aContent = pNode->GetExpandedText();
    CPPUNIT_ASSERT_EQUAL_MESSAGE("get text", u"Please write email to jim@bob.com. if you find a fish(not a dog)."_ustr,
                           aContent);
    CPPUNIT_ASSERT_EQUAL_MESSAGE("wrong length", aContent.getLength(), rDoc.GetTextLen());

    // Check expansion and positioning re-work
    CPPUNIT_ASSERT_EQUAL_MESSAGE("wrong length", aContent.getLength(), pNode->GetExpandedLen());
    for (sal_Int32 n = 0; n < aContent.getLength(); n++)
    {
        sal_Int32 nStart = n, nEnd = n;
        pNode->UnExpandPositions(nStart, nEnd);
        CPPUNIT_ASSERT_MESSAGE("out of bound start", nStart < pNode->Len());
        CPPUNIT_ASSERT_MESSAGE("out of bound end", nEnd <= pNode->Len());
    }

    static const struct
    {
        sal_Int32 mnStart, mnEnd;
        sal_Int32 mnNewStart, mnNewEnd;
    } aTrickyOnes[] = { { 0, 1, /* -> */ 0, 1 },
                        { 21, 25, /* -> */ 21, 23 }, // the field is really just one char
                        { 25, 27, /* -> */ 22, 23 },
                        { 50, 56, /* -> */ 40, 46 } };
    for (size_t n = 0; n < std::size(aTrickyOnes); n++)
    {
        sal_Int32 nStart = aTrickyOnes[n].mnStart;
        sal_Int32 nEnd = aTrickyOnes[n].mnEnd;
        pNode->UnExpandPositions(nStart, nEnd);

        CPPUNIT_ASSERT_EQUAL_MESSAGE(OString("in row " + OString::number(n)).getStr(),
                                     aTrickyOnes[n].mnNewStart, nStart);
        CPPUNIT_ASSERT_EQUAL_MESSAGE(OString("in row " + OString::number(n)).getStr(),
                                     aTrickyOnes[n].mnNewEnd, nEnd);
    }

    SvxSearchItem aItem(1); //SID_SEARCH_ITEM);
    aItem.SetBackward(false);
    aItem.SetSelection(false);
    aItem.SetSearchString(u"fish"_ustr);
    CPPUNIT_ASSERT_MESSAGE("no fish", aEngine.HasText(aItem));
    aItem.SetSearchString(u"dog"_ustr);
    CPPUNIT_ASSERT_MESSAGE("no dog", aEngine.HasText(aItem));
}

bool hasBold(const editeng::Section& rSecAttr)
{
    return std::any_of(
        rSecAttr.maAttributes.begin(), rSecAttr.maAttributes.end(), [](const SfxPoolItem* p) {
            return p->Which() == EE_CHAR_WEIGHT
                   && static_cast<const SvxWeightItem*>(p)->GetWeight() == WEIGHT_BOLD;
        });
}

bool hasItalic(const editeng::Section& rSecAttr)
{
    return std::any_of(
        rSecAttr.maAttributes.begin(), rSecAttr.maAttributes.end(), [](const SfxPoolItem* p) {
            return p->Which() == EE_CHAR_ITALIC
                   && static_cast<const SvxPostureItem*>(p)->GetPosture() == ITALIC_NORMAL;
        });
}

void Test::testBoldItalicCopyPaste()
{
    // Create EditEngine's instance
    EditEngine aEditEngine(mpItemPool.get());

    // Get EditDoc for current EditEngine's instance
    EditDoc& rDoc = aEditEngine.GetEditDoc();

    // New instance must be empty - no initial text
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(OUString(), rDoc.GetParaAsString(sal_Int32(0)));

    // Get corresponding ItemSet for inserting Bold/Italic text
    std::unique_ptr<SfxItemSet> pSet(new SfxItemSet(aEditEngine.GetEmptyItemSet()));
    SvxWeightItem aBold(WEIGHT_BOLD, EE_CHAR_WEIGHT);
    SvxPostureItem aItalic(ITALIC_NORMAL, EE_CHAR_ITALIC);

    // Insert initial text
    OUString aParaText = u"boldeditengineitalic"_ustr;
    // Positions Ref      ..*2....*8...*13.*17
    // Bold Ref           ..[   BOLD   ]......
    // Italic Ref         ........[ ITALIC ]..
    sal_Int32 aTextLen = aParaText.getLength();
    aEditEngine.SetText(aParaText);

    // Assert changes - text insertion
    CPPUNIT_ASSERT_EQUAL(aTextLen, rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(aParaText, rDoc.GetParaAsString(sal_Int32(0)));

    // Apply Bold to appropriate selection
    pSet->Put(aBold);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(1), pSet->Count());
    aEditEngine.QuickSetAttribs(*pSet, ESelection(0, 2, 0, 14));

    // Assert changes
    EditTextObject aEditText1(aEditEngine.CreateTextObject());
    std::vector<editeng::Section> aAttrs1;
    aEditText1.GetAllSections(aAttrs1);
    // There should be 3 sections - woBold - wBold - woBold (w - with, wo - without)
    CPPUNIT_ASSERT_EQUAL(size_t(3), aAttrs1.size());

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs1[0].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs1[0].mnStart));
    CPPUNIT_ASSERT_EQUAL(2, static_cast<int>(aAttrs1[0].mnEnd));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs1[0].maAttributes.size()));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs1[1].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(2, static_cast<int>(aAttrs1[1].mnStart));
    CPPUNIT_ASSERT_EQUAL(14, static_cast<int>(aAttrs1[1].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs1[1].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold.", hasBold(aAttrs1[1]));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs1[2].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(14, static_cast<int>(aAttrs1[2].mnStart));
    CPPUNIT_ASSERT_EQUAL(20, static_cast<int>(aAttrs1[2].mnEnd));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs1[2].maAttributes.size()));

    // Apply Italic to appropriate selection
    pSet.reset(new SfxItemSet(aEditEngine.GetEmptyItemSet()));
    pSet->Put(aItalic);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(1), pSet->Count());
    aEditEngine.QuickSetAttribs(*pSet, ESelection(0, 8, 0, 18));

    // Assert changes
    EditTextObject aEditText2(aEditEngine.CreateTextObject());
    std::vector<editeng::Section> aAttrs2;
    aEditText2.GetAllSections(aAttrs2);
    // There should be 5 sections - woBold&woItalic - wBold&woItalic - wBold&wItalic - woBold&wItalic - woBold&woItalic (w - with, wo - without)
    CPPUNIT_ASSERT_EQUAL(size_t(5), aAttrs2.size());

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[0].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[0].mnStart));
    CPPUNIT_ASSERT_EQUAL(2, static_cast<int>(aAttrs2[0].mnEnd));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[0].maAttributes.size()));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[1].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(2, static_cast<int>(aAttrs2[1].mnStart));
    CPPUNIT_ASSERT_EQUAL(8, static_cast<int>(aAttrs2[1].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs2[1].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold.", hasBold(aAttrs2[1]));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[2].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(8, static_cast<int>(aAttrs2[2].mnStart));
    CPPUNIT_ASSERT_EQUAL(14, static_cast<int>(aAttrs2[2].mnEnd));
    CPPUNIT_ASSERT_EQUAL(2, static_cast<int>(aAttrs2[2].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold and italic.", hasBold(aAttrs2[2]));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold and italic.", hasItalic(aAttrs2[2]));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[3].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(14, static_cast<int>(aAttrs2[3].mnStart));
    CPPUNIT_ASSERT_EQUAL(18, static_cast<int>(aAttrs2[3].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs2[3].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be italic.", hasItalic(aAttrs2[3]));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[4].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(18, static_cast<int>(aAttrs2[4].mnStart));
    CPPUNIT_ASSERT_EQUAL(20, static_cast<int>(aAttrs2[4].mnEnd));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[4].maAttributes.size()));

    // Copy text using legacy format
    uno::Reference<datatransfer::XTransferable> xData
        = aEditEngine.CreateTransferable(ESelection(0, 1, 0, aTextLen - 1));

    // Paste text at the end
    aEditEngine.InsertText(xData, OUString(), rDoc.GetEndPaM(), true);

    // Assert changes
    CPPUNIT_ASSERT_EQUAL(aTextLen + aTextLen - 2, rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(OUString(aParaText + "oldeditengineitali"),
                         rDoc.GetParaAsString(sal_Int32(0)));

    // Check updated text for appropriate Bold/Italics
    EditTextObject aEditText3(aEditEngine.CreateTextObject());
    std::vector<editeng::Section> aAttrs3;
    aEditText3.GetAllSections(aAttrs3);
    // There should be 9 sections - woBold&woItalic - wBold&woItalic - wBold&wItalic - woBold&wItalic - woBold&woItalic - wBold&woItalic
    // - wBold&wItalic - woBold&wItalic - woBold&woItalic(w - with, wo - without)
    CPPUNIT_ASSERT_EQUAL(size_t(9), aAttrs3.size());

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[0].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[0].mnStart));
    CPPUNIT_ASSERT_EQUAL(2, static_cast<int>(aAttrs3[0].mnEnd));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[0].maAttributes.size()));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[1].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(2, static_cast<int>(aAttrs3[1].mnStart));
    CPPUNIT_ASSERT_EQUAL(8, static_cast<int>(aAttrs3[1].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs3[1].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold.", hasBold(aAttrs3[1]));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[2].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(8, static_cast<int>(aAttrs3[2].mnStart));
    CPPUNIT_ASSERT_EQUAL(14, static_cast<int>(aAttrs3[2].mnEnd));
    CPPUNIT_ASSERT_EQUAL(2, static_cast<int>(aAttrs3[2].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold and italic.", hasBold(aAttrs3[2]));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold and italic.", hasItalic(aAttrs3[2]));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[3].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(14, static_cast<int>(aAttrs3[3].mnStart));
    CPPUNIT_ASSERT_EQUAL(18, static_cast<int>(aAttrs3[3].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs3[3].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be italic.", hasItalic(aAttrs3[3]));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[4].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(18, static_cast<int>(aAttrs3[4].mnStart));
    CPPUNIT_ASSERT_EQUAL(21, static_cast<int>(aAttrs3[4].mnEnd));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[4].maAttributes.size()));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[5].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(21, static_cast<int>(aAttrs3[5].mnStart));
    CPPUNIT_ASSERT_EQUAL(27, static_cast<int>(aAttrs3[5].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs3[5].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold.", hasBold(aAttrs3[5]));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[6].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(27, static_cast<int>(aAttrs3[6].mnStart));
    CPPUNIT_ASSERT_EQUAL(33, static_cast<int>(aAttrs3[6].mnEnd));
    CPPUNIT_ASSERT_EQUAL(2, static_cast<int>(aAttrs3[6].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold and italic.", hasBold(aAttrs3[6]));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold and italic.", hasItalic(aAttrs3[6]));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[7].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(33, static_cast<int>(aAttrs3[7].mnStart));
    CPPUNIT_ASSERT_EQUAL(37, static_cast<int>(aAttrs3[7].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs3[7].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be italic.", hasItalic(aAttrs3[7]));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[8].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(37, static_cast<int>(aAttrs3[8].mnStart));
    CPPUNIT_ASSERT_EQUAL(38, static_cast<int>(aAttrs3[8].mnEnd));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[8].maAttributes.size()));
}

// Auxiliary function to test Underline text Copy/Paste using Legacy Format
bool hasUnderline(const editeng::Section& rSecAttr)
{
    return std::any_of(
        rSecAttr.maAttributes.begin(), rSecAttr.maAttributes.end(), [](const SfxPoolItem* p) {
            return p->Which() == EE_CHAR_UNDERLINE
                   && static_cast<const SvxUnderlineItem*>(p)->GetLineStyle() == LINESTYLE_SINGLE;
        });
}

void Test::testUnderlineCopyPaste()
{
    // Create EditEngine's instance
    EditEngine aEditEngine(mpItemPool.get());

    // Get EditDoc for current EditEngine's instance
    EditDoc& rDoc = aEditEngine.GetEditDoc();

    // New instance must be empty - no initial text
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(OUString(), rDoc.GetParaAsString(sal_Int32(0)));

    // Get corresponding ItemSet for inserting Underline text
    std::unique_ptr<SfxItemSet> pSet(new SfxItemSet(aEditEngine.GetEmptyItemSet()));
    SvxUnderlineItem aULine(LINESTYLE_SINGLE, EE_CHAR_UNDERLINE);

    // Insert initial text
    OUString aParaText = u"sampletextforunderline"_ustr;
    // Positions Ref      ......*6.........*17..
    // Underline Ref      ......[UNDERLINE ]....
    sal_Int32 aTextLen = aParaText.getLength();
    aEditEngine.SetText(aParaText);

    // Apply Underline style
    pSet->Put(aULine);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(1), pSet->Count());
    aEditEngine.QuickSetAttribs(*pSet, ESelection(0, 6, 0, 18));

    // Assert changes
    EditTextObject aEditText1(aEditEngine.CreateTextObject());
    std::vector<editeng::Section> aAttrs1;
    aEditText1.GetAllSections(aAttrs1);

    // There should be 3 sections - woUnderline - wUnderline - woUnderline (w - with, wo - without)
    CPPUNIT_ASSERT_EQUAL(size_t(3), aAttrs1.size());

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs1[0].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs1[0].mnStart));
    CPPUNIT_ASSERT_EQUAL(6, static_cast<int>(aAttrs1[0].mnEnd));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs1[0].maAttributes.size()));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs1[1].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(6, static_cast<int>(aAttrs1[1].mnStart));
    CPPUNIT_ASSERT_EQUAL(18, static_cast<int>(aAttrs1[1].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs1[1].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be underlined.", hasUnderline(aAttrs1[1]));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs1[2].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(18, static_cast<int>(aAttrs1[2].mnStart));
    CPPUNIT_ASSERT_EQUAL(22, static_cast<int>(aAttrs1[2].mnEnd));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs1[2].maAttributes.size()));

    // Copy text using legacy format
    uno::Reference<datatransfer::XTransferable> xData
        = aEditEngine.CreateTransferable(ESelection(0, 6, 0, aTextLen - 4));

    // Paste text at the end
    aEditEngine.InsertText(xData, OUString(), rDoc.GetEndPaM(), true);

    // Assert changes
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(aTextLen + strlen("textforunder")),
                         rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(OUString(aParaText + "textforunder"), rDoc.GetParaAsString(sal_Int32(0)));

    // Check updated text for appropriate Underline
    EditTextObject aEditText2(aEditEngine.CreateTextObject());
    std::vector<editeng::Section> aAttrs2;
    aEditText2.GetAllSections(aAttrs2);

    // There should be 4 sections - woUnderline - wUnderline - woUnderline - wUnderline (w - with, wo - without)
    CPPUNIT_ASSERT_EQUAL(size_t(4), aAttrs2.size());

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[0].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[0].mnStart));
    CPPUNIT_ASSERT_EQUAL(6, static_cast<int>(aAttrs2[0].mnEnd));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[0].maAttributes.size()));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[1].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(6, static_cast<int>(aAttrs2[1].mnStart));
    CPPUNIT_ASSERT_EQUAL(18, static_cast<int>(aAttrs2[1].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs2[1].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be underlined.", hasUnderline(aAttrs2[1]));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[2].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(18, static_cast<int>(aAttrs2[2].mnStart));
    CPPUNIT_ASSERT_EQUAL(22, static_cast<int>(aAttrs2[2].mnEnd));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[2].maAttributes.size()));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[3].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(22, static_cast<int>(aAttrs2[3].mnStart));
    CPPUNIT_ASSERT_EQUAL(34, static_cast<int>(aAttrs2[3].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs2[3].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be underlined.", hasUnderline(aAttrs2[3]));
}

void Test::testMultiParaCopyPaste()
{
    // Create EditEngine's instance
    EditEngine aEditEngine(mpItemPool.get());

    // Get EditDoc for current EditEngine's instance
    EditDoc& rDoc = aEditEngine.GetEditDoc();

    // Initially no text should be there
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(OUString(), rDoc.GetParaAsString(sal_Int32(0)));

    // Insert initial text
    OUString aFirstPara = u"This is first paragraph"_ustr;
    OUString aSecondPara = u"This is second paragraph"_ustr;
    OUString aThirdPara = u"This is third paragraph"_ustr;
    OUString aText = aFirstPara + "\n" + aSecondPara + "\n" + aThirdPara;
    sal_Int32 aTextLen = aFirstPara.getLength() + aSecondPara.getLength() + aThirdPara.getLength();
    aEditEngine.SetText(aText);
    sal_Int32 aCopyTextLen = aFirstPara.getLength() + aSecondPara.getLength();

    // Assert changes
    CPPUNIT_ASSERT_EQUAL(aTextLen, rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(aFirstPara, rDoc.GetParaAsString(sal_Int32(0)));
    CPPUNIT_ASSERT_EQUAL(aSecondPara, rDoc.GetParaAsString(sal_Int32(1)));
    CPPUNIT_ASSERT_EQUAL(aThirdPara, rDoc.GetParaAsString(sal_Int32(2)));

    // Copy initial text using legacy format
    uno::Reference<datatransfer::XTransferable> xData
        = aEditEngine.CreateTransferable(ESelection(0, 0, 1, aSecondPara.getLength()));

    // Paste text at the end
    aEditEngine.InsertText(xData, OUString(), rDoc.GetEndPaM(), true);

    // Assert changes
    OUString aThirdParaAfterCopyPaste = aThirdPara + aFirstPara;
    CPPUNIT_ASSERT_EQUAL(aTextLen + aCopyTextLen, rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(aFirstPara, rDoc.GetParaAsString(sal_Int32(0)));
    CPPUNIT_ASSERT_EQUAL(aSecondPara, rDoc.GetParaAsString(sal_Int32(1)));
    CPPUNIT_ASSERT_EQUAL(aThirdParaAfterCopyPaste, rDoc.GetParaAsString(sal_Int32(2)));
    CPPUNIT_ASSERT_EQUAL(aSecondPara, rDoc.GetParaAsString(sal_Int32(3)));
}

void Test::testParaBoldItalicCopyPaste()
{
    // Create EditEngine's instance
    EditEngine aEditEngine(mpItemPool.get());

    // Get EditDoc for current EditEngine's instance
    EditDoc& rDoc = aEditEngine.GetEditDoc();

    // Initially no text should be there
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(OUString(), rDoc.GetParaAsString(sal_Int32(0)));

    // Get corresponding ItemSet for inserting Bold/Italic text
    std::unique_ptr<SfxItemSet> pSet(new SfxItemSet(aEditEngine.GetEmptyItemSet()));
    SvxWeightItem aBold(WEIGHT_BOLD, EE_CHAR_WEIGHT);
    SvxPostureItem aItalic(ITALIC_NORMAL, EE_CHAR_ITALIC);

    // Insert initial text
    OUString aFirstPara = u"This is first paragraph"_ustr;
    // Positions Ref       .....*5.*8....*14*17...
    // Bold Ref            .....[    BOLD   ].....
    // Italic Ref          ..............[     ITA
    // Copy Ref            ........[      Copy Sel
    OUString aSecondPara = u"This is second paragraph"_ustr;
    // Positions Ref        .....*5.*8...*13..*18...
    // Bold Ref             .....[    BOLD    ].....
    // Italic Ref           LIC     ]...............
    // Copy Ref             ection       ]..........
    OUString aThirdPara = u"This is third paragraph"_ustr;
    OUString aText = aFirstPara + "\n" + aSecondPara + "\n" + aThirdPara;
    sal_Int32 aTextLen = aFirstPara.getLength() + aSecondPara.getLength() + aThirdPara.getLength();
    aEditEngine.SetText( aText );
    OUString aCopyText = u"first paragraphThis is second"_ustr;
    sal_Int32 aCopyTextLen = aCopyText.getLength();

    // Assert changes - text insertion
    CPPUNIT_ASSERT_EQUAL(aTextLen, rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(aFirstPara, rDoc.GetParaAsString(sal_Int32(0)));
    CPPUNIT_ASSERT_EQUAL(aSecondPara, rDoc.GetParaAsString(sal_Int32(1)));
    CPPUNIT_ASSERT_EQUAL(aThirdPara, rDoc.GetParaAsString(sal_Int32(2)));

    // Apply Bold to appropriate selections
    pSet->Put(aBold);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(1), pSet->Count());
    aEditEngine.QuickSetAttribs(*pSet, ESelection(0, 5, 0, 18));
    aEditEngine.QuickSetAttribs(*pSet, ESelection(1, 5, 1, 19));

    // Assert changes
    EditTextObject aEditText1(aEditEngine.CreateTextObject());
    std::vector<editeng::Section> aAttrs1;
    aEditText1.GetAllSections(aAttrs1);
    // There should be 7 sections - woB - wB - woB -woB -wB -woB -woB (w - with, wo - without, B - Bold, I - Italic)
    CPPUNIT_ASSERT_EQUAL(size_t(7), aAttrs1.size());

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs1[0].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs1[0].mnStart));
    CPPUNIT_ASSERT_EQUAL(5, static_cast<int>(aAttrs1[0].mnEnd));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs1[0].maAttributes.size()));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs1[1].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(5, static_cast<int>(aAttrs1[1].mnStart));
    CPPUNIT_ASSERT_EQUAL(18, static_cast<int>(aAttrs1[1].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs1[1].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold.", hasBold(aAttrs1[1]));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs1[2].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(18, static_cast<int>(aAttrs1[2].mnStart));
    CPPUNIT_ASSERT_EQUAL(23, static_cast<int>(aAttrs1[2].mnEnd));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs1[2].maAttributes.size()));

    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs1[3].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs1[3].mnStart));
    CPPUNIT_ASSERT_EQUAL(5, static_cast<int>(aAttrs1[3].mnEnd));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs1[3].maAttributes.size()));

    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs1[4].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(5, static_cast<int>(aAttrs1[4].mnStart));
    CPPUNIT_ASSERT_EQUAL(19, static_cast<int>(aAttrs1[4].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs1[4].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold.", hasBold(aAttrs1[4]));

    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs1[5].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(19, static_cast<int>(aAttrs1[5].mnStart));
    CPPUNIT_ASSERT_EQUAL(24, static_cast<int>(aAttrs1[5].mnEnd));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs1[5].maAttributes.size()));

    CPPUNIT_ASSERT_EQUAL(2, static_cast<int>(aAttrs1[6].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs1[6].mnStart));
    CPPUNIT_ASSERT_EQUAL(23, static_cast<int>(aAttrs1[6].mnEnd));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs1[6].maAttributes.size()));

    // Apply Italic to appropriate selection
    pSet.reset(new SfxItemSet(aEditEngine.GetEmptyItemSet()));
    pSet->Put(aItalic);
    CPPUNIT_ASSERT_EQUAL(static_cast<sal_uInt16>(1), pSet->Count());
    aEditEngine.QuickSetAttribs(*pSet, ESelection(0, 14, 1, 9));

    // Assert changes
    EditTextObject aEditText2(aEditEngine.CreateTextObject());
    std::vector<editeng::Section> aAttrs2;
    aEditText2.GetAllSections(aAttrs2);
    // There should be 9 sections - woB&woI - wB&woI - wB&wI -woB&wI - woB&wI - wB&wI - wB&woI - woB&woI - woB&woI (w - with, wo - without, B - Bold, I - Italic)
    CPPUNIT_ASSERT_EQUAL(size_t(9), aAttrs2.size());

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[0].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[0].mnStart));
    CPPUNIT_ASSERT_EQUAL(5, static_cast<int>(aAttrs2[0].mnEnd));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[0].maAttributes.size()));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[1].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(5, static_cast<int>(aAttrs2[1].mnStart));
    CPPUNIT_ASSERT_EQUAL(14, static_cast<int>(aAttrs2[1].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs2[1].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold.", hasBold(aAttrs2[1]));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[2].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(14, static_cast<int>(aAttrs2[2].mnStart));
    CPPUNIT_ASSERT_EQUAL(18, static_cast<int>(aAttrs2[2].mnEnd));
    CPPUNIT_ASSERT_EQUAL(2, static_cast<int>(aAttrs2[2].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold and italic.", hasBold(aAttrs2[2]));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold and italic.", hasItalic(aAttrs2[2]));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[3].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(18, static_cast<int>(aAttrs2[3].mnStart));
    CPPUNIT_ASSERT_EQUAL(23, static_cast<int>(aAttrs2[3].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs2[3].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be italic.", hasItalic(aAttrs2[3]));

    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs2[4].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[4].mnStart));
    CPPUNIT_ASSERT_EQUAL(5, static_cast<int>(aAttrs2[4].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs2[4].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be italic.", hasItalic(aAttrs2[4]));

    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs2[5].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(5, static_cast<int>(aAttrs2[5].mnStart));
    CPPUNIT_ASSERT_EQUAL(9, static_cast<int>(aAttrs2[5].mnEnd));
    CPPUNIT_ASSERT_EQUAL(2, static_cast<int>(aAttrs2[5].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold and italic.", hasBold(aAttrs2[5]));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold and italic.", hasItalic(aAttrs2[5]));

    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs2[6].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(9, static_cast<int>(aAttrs2[6].mnStart));
    CPPUNIT_ASSERT_EQUAL(19, static_cast<int>(aAttrs2[6].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs2[6].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold.", hasBold(aAttrs2[6]));

    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs2[7].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(19, static_cast<int>(aAttrs2[7].mnStart));
    CPPUNIT_ASSERT_EQUAL(24, static_cast<int>(aAttrs2[7].mnEnd));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[7].maAttributes.size()));

    CPPUNIT_ASSERT_EQUAL(2, static_cast<int>(aAttrs2[8].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[8].mnStart));
    CPPUNIT_ASSERT_EQUAL(23, static_cast<int>(aAttrs2[8].mnEnd));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs2[8].maAttributes.size()));

    // Copy text using legacy format
    uno::Reference<datatransfer::XTransferable> xData
        = aEditEngine.CreateTransferable(ESelection(0, 8, 1, 14));

    // Paste text at the end
    aEditEngine.InsertText(xData, OUString(), rDoc.GetEndPaM(), true);

    // Assert changes
    OUString aThirdParaAfterCopyPaste = aThirdPara + "first paragraph";
    CPPUNIT_ASSERT_EQUAL( aTextLen + aCopyTextLen, rDoc.GetTextLen() );
    CPPUNIT_ASSERT_EQUAL( aFirstPara, rDoc.GetParaAsString(sal_Int32(0)) );
    CPPUNIT_ASSERT_EQUAL( aSecondPara, rDoc.GetParaAsString(sal_Int32(1)) );
    CPPUNIT_ASSERT_EQUAL( aThirdParaAfterCopyPaste, rDoc.GetParaAsString(sal_Int32(2)) );
    CPPUNIT_ASSERT_EQUAL( u"This is second"_ustr, rDoc.GetParaAsString(sal_Int32(3)) );

    // Check updated text for appropriate Bold/Italics
    EditTextObject aEditText3(aEditEngine.CreateTextObject());
    std::vector<editeng::Section> aAttrs3;
    aEditText3.GetAllSections(aAttrs3);
    // There should be 15 sections - woB&woI - wB&woI - wB&wI -woB&wI - woB&wI - wB&wI - wB&woI - woB&woI - woB&woI
    // - wB&woI - wB&wI - woB&wI - -woB&wI - wB&wI - wB&woI (w - with, wo - without, B - Bold, I - Italic)
    CPPUNIT_ASSERT_EQUAL(size_t(15), aAttrs3.size());

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[0].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[0].mnStart));
    CPPUNIT_ASSERT_EQUAL(5, static_cast<int>(aAttrs3[0].mnEnd));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[0].maAttributes.size()));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[1].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(5, static_cast<int>(aAttrs3[1].mnStart));
    CPPUNIT_ASSERT_EQUAL(14, static_cast<int>(aAttrs3[1].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs3[1].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold.", hasBold(aAttrs3[1]));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[2].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(14, static_cast<int>(aAttrs3[2].mnStart));
    CPPUNIT_ASSERT_EQUAL(18, static_cast<int>(aAttrs3[2].mnEnd));
    CPPUNIT_ASSERT_EQUAL(2, static_cast<int>(aAttrs3[2].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold and italic.", hasBold(aAttrs3[2]));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold and italic.", hasItalic(aAttrs3[2]));

    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[3].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(18, static_cast<int>(aAttrs3[3].mnStart));
    CPPUNIT_ASSERT_EQUAL(23, static_cast<int>(aAttrs3[3].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs3[3].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be italic.", hasItalic(aAttrs3[3]));

    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs3[4].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[4].mnStart));
    CPPUNIT_ASSERT_EQUAL(5, static_cast<int>(aAttrs3[4].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs3[4].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be italic.", hasItalic(aAttrs3[4]));

    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs3[5].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(5, static_cast<int>(aAttrs3[5].mnStart));
    CPPUNIT_ASSERT_EQUAL(9, static_cast<int>(aAttrs3[5].mnEnd));
    CPPUNIT_ASSERT_EQUAL(2, static_cast<int>(aAttrs3[5].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold and italic.", hasBold(aAttrs3[5]));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold and italic.", hasItalic(aAttrs3[5]));

    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs3[6].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(9, static_cast<int>(aAttrs3[6].mnStart));
    CPPUNIT_ASSERT_EQUAL(19, static_cast<int>(aAttrs3[6].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs3[6].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold.", hasBold(aAttrs3[6]));

    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs3[7].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(19, static_cast<int>(aAttrs3[7].mnStart));
    CPPUNIT_ASSERT_EQUAL(24, static_cast<int>(aAttrs3[7].mnEnd));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[7].maAttributes.size()));

    CPPUNIT_ASSERT_EQUAL(2, static_cast<int>(aAttrs3[8].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[8].mnStart));
    CPPUNIT_ASSERT_EQUAL(23, static_cast<int>(aAttrs3[8].mnEnd));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[8].maAttributes.size()));

    CPPUNIT_ASSERT_EQUAL(2, static_cast<int>(aAttrs3[9].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(23, static_cast<int>(aAttrs3[9].mnStart));
    CPPUNIT_ASSERT_EQUAL(29, static_cast<int>(aAttrs3[9].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs3[9].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold.", hasBold(aAttrs3[9]));

    CPPUNIT_ASSERT_EQUAL(2, static_cast<int>(aAttrs3[10].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(29, static_cast<int>(aAttrs3[10].mnStart));
    CPPUNIT_ASSERT_EQUAL(33, static_cast<int>(aAttrs3[10].mnEnd));
    CPPUNIT_ASSERT_EQUAL(2, static_cast<int>(aAttrs3[10].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold and italic.", hasBold(aAttrs3[10]));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold and italic.", hasItalic(aAttrs3[10]));

    CPPUNIT_ASSERT_EQUAL(2, static_cast<int>(aAttrs3[11].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(33, static_cast<int>(aAttrs3[11].mnStart));
    CPPUNIT_ASSERT_EQUAL(38, static_cast<int>(aAttrs3[11].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs3[11].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be italic.", hasItalic(aAttrs3[11]));

    CPPUNIT_ASSERT_EQUAL(3, static_cast<int>(aAttrs3[12].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs3[12].mnStart));
    CPPUNIT_ASSERT_EQUAL(5, static_cast<int>(aAttrs3[12].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs3[12].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be italic.", hasItalic(aAttrs3[12]));

    CPPUNIT_ASSERT_EQUAL(3, static_cast<int>(aAttrs3[13].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(5, static_cast<int>(aAttrs3[13].mnStart));
    CPPUNIT_ASSERT_EQUAL(9, static_cast<int>(aAttrs3[13].mnEnd));
    CPPUNIT_ASSERT_EQUAL(2, static_cast<int>(aAttrs3[13].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold and italic.", hasBold(aAttrs3[13]));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold and italic.", hasItalic(aAttrs3[13]));

    CPPUNIT_ASSERT_EQUAL(3, static_cast<int>(aAttrs3[14].mnParagraph));
    CPPUNIT_ASSERT_EQUAL(9, static_cast<int>(aAttrs3[14].mnStart));
    CPPUNIT_ASSERT_EQUAL(14, static_cast<int>(aAttrs3[14].mnEnd));
    CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs3[14].maAttributes.size()));
    CPPUNIT_ASSERT_MESSAGE("This section must be bold.", hasBold(aAttrs3[14]));
}

void Test::testParaStartCopyPaste()
{
    // Create EditEngine's instance
    EditEngine aEditEngine(mpItemPool.get());

    // Get EditDoc for current EditEngine's instance
    EditDoc& rDoc = aEditEngine.GetEditDoc();

    // Initially no text should be there
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(OUString(), rDoc.GetParaAsString(sal_Int32(0)));

    // Insert initial text
    OUString aFirstPara = u"This is first paragraph"_ustr;
    // Selection Ref       ........8..............
    OUString aSecondPara = u"This is second paragraph"_ustr;
    // Selection Ref        .............14.........
    OUString aThirdPara = u"This is third paragraph"_ustr;
    OUString aText = aFirstPara + "\n" + aSecondPara + "\n" + aThirdPara;
    sal_Int32 aTextLen = aFirstPara.getLength() + aSecondPara.getLength() + aThirdPara.getLength();
    aEditEngine.SetText( aText );
    OUString aCopyText = u"first paragraphThis is second"_ustr;
    sal_Int32 aCopyTextLen = aCopyText.getLength();

    // Assert changes
    CPPUNIT_ASSERT_EQUAL(aTextLen, rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(aFirstPara, rDoc.GetParaAsString(sal_Int32(0)));
    CPPUNIT_ASSERT_EQUAL(aSecondPara, rDoc.GetParaAsString(sal_Int32(1)));
    CPPUNIT_ASSERT_EQUAL(aThirdPara, rDoc.GetParaAsString(sal_Int32(2)));

    // Copy initial text using legacy format
    uno::Reference<datatransfer::XTransferable> xData
        = aEditEngine.CreateTransferable(ESelection(0, 8, 1, 14));

    // Paste text at the start
    aEditEngine.InsertText(xData, OUString(), rDoc.GetStartPaM(), true);

    // Assert changes
    OUString aSecondParaAfterCopyPaste = "This is second" + aFirstPara;
    CPPUNIT_ASSERT_EQUAL( aTextLen + aCopyTextLen, rDoc.GetTextLen() );
    CPPUNIT_ASSERT_EQUAL( u"first paragraph"_ustr, rDoc.GetParaAsString(sal_Int32(0)) );
    CPPUNIT_ASSERT_EQUAL( aSecondParaAfterCopyPaste, rDoc.GetParaAsString(sal_Int32(1)) );
    CPPUNIT_ASSERT_EQUAL( aSecondPara, rDoc.GetParaAsString(sal_Int32(2)) );
    CPPUNIT_ASSERT_EQUAL( aThirdPara, rDoc.GetParaAsString(sal_Int32(3)) );
}

void Test::testSectionAttributes()
{
    EditEngine aEngine(mpItemPool.get());

    std::unique_ptr<SfxItemSet> pSet(new SfxItemSet(aEngine.GetEmptyItemSet()));
    SvxWeightItem aBold(WEIGHT_BOLD, EE_CHAR_WEIGHT);
    SvxPostureItem aItalic(ITALIC_NORMAL, EE_CHAR_ITALIC);

    {
        aEngine.SetText(u"aaabbbccc"_ustr);
        pSet->Put(aBold);
        CPPUNIT_ASSERT_EQUAL_MESSAGE("There should be exactly one item.",
                                     static_cast<sal_uInt16>(1), pSet->Count());
        aEngine.QuickSetAttribs(*pSet,
                                ESelection(0, 0, 0, 6)); // 'aaabbb' - end point is not inclusive.
        pSet.reset(new SfxItemSet(aEngine.GetEmptyItemSet()));
        pSet->Put(aItalic);
        CPPUNIT_ASSERT_EQUAL_MESSAGE("There should be exactly one item.",
                                     static_cast<sal_uInt16>(1), pSet->Count());

        aEngine.QuickSetAttribs(*pSet, ESelection(0, 3, 0, 9)); // 'bbbccc'
        EditTextObject aEditText(aEngine.CreateTextObject());
        std::vector<editeng::Section> aAttrs;
        aEditText.GetAllSections(aAttrs);

        // Now, we should have a total of 3 sections.
        CPPUNIT_ASSERT_EQUAL_MESSAGE("There should be 3 sections.", static_cast<size_t>(3),
                                     aAttrs.size());

        // First section should be 0-3 of paragraph 0, and it should only have boldness applied.
        CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs[0].mnParagraph));
        CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs[0].mnStart));
        CPPUNIT_ASSERT_EQUAL(3, static_cast<int>(aAttrs[0].mnEnd));
        CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs[0].maAttributes.size()));
        CPPUNIT_ASSERT_MESSAGE("This section must be bold.", hasBold(aAttrs[0]));

        // Second section should be 3-6, and it should be both bold and italic.
        CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs[1].mnParagraph));
        CPPUNIT_ASSERT_EQUAL(3, static_cast<int>(aAttrs[1].mnStart));
        CPPUNIT_ASSERT_EQUAL(6, static_cast<int>(aAttrs[1].mnEnd));
        CPPUNIT_ASSERT_EQUAL(2, static_cast<int>(aAttrs[1].maAttributes.size()));
        CPPUNIT_ASSERT_MESSAGE("This section must be bold and italic.", hasBold(aAttrs[1]));
        CPPUNIT_ASSERT_MESSAGE("This section must be bold and italic.", hasItalic(aAttrs[1]));

        // Third section should be 6-9, and it should be only italic.
        CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs[2].mnParagraph));
        CPPUNIT_ASSERT_EQUAL(6, static_cast<int>(aAttrs[2].mnStart));
        CPPUNIT_ASSERT_EQUAL(9, static_cast<int>(aAttrs[2].mnEnd));
        CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs[2].maAttributes.size()));
        CPPUNIT_ASSERT_MESSAGE("This section must be italic.", hasItalic(aAttrs[2]));
    }

    {
        // Set text consisting of 5 paragraphs with the 2nd and 4th paragraphs
        // being empty.
        aEngine.Clear();
        aEngine.SetText(u"one\n\ntwo\n\nthree"_ustr);
        sal_Int32 nParaCount = aEngine.GetParagraphCount();
        CPPUNIT_ASSERT_EQUAL(sal_Int32(5), nParaCount);

        // Apply boldness to paragraphs 1, 3, 5 only. Leave 2 and 4 unformatted.
        pSet.reset(new SfxItemSet(aEngine.GetEmptyItemSet()));
        pSet->Put(aBold);
        CPPUNIT_ASSERT_EQUAL_MESSAGE("There should be exactly one item.",
                                     static_cast<sal_uInt16>(1), pSet->Count());
        aEngine.QuickSetAttribs(*pSet, ESelection(0, 0, 0, 3));
        aEngine.QuickSetAttribs(*pSet, ESelection(2, 0, 2, 3));
        aEngine.QuickSetAttribs(*pSet, ESelection(4, 0, 4, 5));

        EditTextObject aEditText(aEngine.CreateTextObject());
        std::vector<editeng::Section> aAttrs;
        aEditText.GetAllSections(aAttrs);
        CPPUNIT_ASSERT_EQUAL(size_t(5), aAttrs.size());

        // 1st, 3rd and 5th sections should correspond with 1st, 3rd and 5th paragraphs.
        CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs[0].mnParagraph));
        CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs[0].mnStart));
        CPPUNIT_ASSERT_EQUAL(3, static_cast<int>(aAttrs[0].mnEnd));
        CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs[0].maAttributes.size()));
        CPPUNIT_ASSERT_MESSAGE("This section must be bold.", hasBold(aAttrs[0]));

        CPPUNIT_ASSERT_EQUAL(2, static_cast<int>(aAttrs[2].mnParagraph));
        CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs[2].mnStart));
        CPPUNIT_ASSERT_EQUAL(3, static_cast<int>(aAttrs[2].mnEnd));
        CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs[2].maAttributes.size()));
        CPPUNIT_ASSERT_MESSAGE("This section must be bold.", hasBold(aAttrs[2]));

        CPPUNIT_ASSERT_EQUAL(4, static_cast<int>(aAttrs[4].mnParagraph));
        CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs[4].mnStart));
        CPPUNIT_ASSERT_EQUAL(5, static_cast<int>(aAttrs[4].mnEnd));
        CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs[4].maAttributes.size()));
        CPPUNIT_ASSERT_MESSAGE("This section must be bold.", hasBold(aAttrs[4]));

        // The 2nd and 4th paragraphs should be empty.
        CPPUNIT_ASSERT_EQUAL(1, static_cast<int>(aAttrs[1].mnParagraph));
        CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs[1].mnStart));
        CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs[1].mnEnd));
        CPPUNIT_ASSERT_MESSAGE("Attribute array should be empty.", aAttrs[1].maAttributes.empty());

        CPPUNIT_ASSERT_EQUAL(3, static_cast<int>(aAttrs[3].mnParagraph));
        CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs[3].mnStart));
        CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs[3].mnEnd));
        CPPUNIT_ASSERT_MESSAGE("Attribute array should be empty.", aAttrs[3].maAttributes.empty());
    }

    {
        aEngine.Clear();
        aEngine.SetText(u"one\ntwo"_ustr);
        CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(2), aEngine.GetParagraphCount());

        // embolden 2nd paragraph
        pSet.reset(new SfxItemSet(aEngine.GetEmptyItemSet()));
        pSet->Put(aBold);
        aEngine.QuickSetAttribs(*pSet, ESelection(1, 0, 1, 3));
        // disboldify 1st paragraph
        SvxWeightItem aNotSoBold(WEIGHT_NORMAL, EE_CHAR_WEIGHT);
        pSet->Put(aNotSoBold);
        aEngine.QuickSetAttribs(*pSet, ESelection(0, 0, 0, 3));

        // now delete & join the paragraphs - this is fdo#85496 scenario
        aEngine.QuickDelete(ESelection(0, 0, 1, 3));
        CPPUNIT_ASSERT_EQUAL(static_cast<sal_Int32>(1), aEngine.GetParagraphCount());

        EditTextObject aEditText(aEngine.CreateTextObject());
        std::vector<editeng::Section> aAttrs;
        aEditText.GetAllSections(aAttrs);

        CPPUNIT_ASSERT_EQUAL(static_cast<size_t>(1), aAttrs.size());

        CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs[0].mnParagraph));
        CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs[0].mnStart));
        CPPUNIT_ASSERT_EQUAL(0, static_cast<int>(aAttrs[0].mnEnd));
        std::set<sal_uInt16> whiches;
        for (size_t i = 0; i < aAttrs[0].maAttributes.size(); ++i)
        {
            sal_uInt16 const nWhich(aAttrs[0].maAttributes[i]->Which());
            CPPUNIT_ASSERT_MESSAGE("duplicate item in text portion attributes",
                                   whiches.insert(nWhich).second);
        }
    }
}

void Test::testLargeParaCopyPaste()
{
    // Create EditEngine's instance
    EditEngine aEditEngine(mpItemPool.get());

    // Get EditDoc for current EditEngine's instance
    EditDoc& rDoc = aEditEngine.GetEditDoc();

    // Initially no text should be there
    CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(OUString(), rDoc.GetParaAsString(sal_Int32(0)));

    // Insert initial text
    OUString aFirstPara = u"This is first paragraph"_ustr;
    OUString aSecondPara = u"This is second paragraph"_ustr;
    OUString aThirdPara = u"This is third paragraph"_ustr;
    OUString aFourthPara = u"This is fourth paragraph"_ustr;
    OUString aFifthPara = u"This is fifth paragraph"_ustr;
    OUString aSixthPara = u"This is sixth paragraph"_ustr;
    //Positions Ref:       ........*8.............
    OUString aSeventhPara = u"This is seventh paragraph"_ustr;
    OUString aEighthPara = u"This is eighth paragraph"_ustr;
    //Positions Ref:        .............*13
    OUString aNinthPara = u"This is ninth paragraph"_ustr;
    OUString aTenthPara = u"This is tenth paragraph"_ustr;
    OUString aText = aFirstPara + "\n" + aSecondPara + "\n" + aThirdPara + "\n" +
        aFourthPara + "\n" + aFifthPara + "\n" + aSixthPara + "\n" + aSeventhPara + "\n" +
        aEighthPara + "\n" + aNinthPara + "\n" + aTenthPara;
    sal_Int32 aTextLen = aFirstPara.getLength() + aSecondPara.getLength() + aThirdPara.getLength() +
        aFourthPara.getLength() + aFifthPara.getLength() + aSixthPara.getLength() +
        aSeventhPara.getLength() + aEighthPara.getLength() + aNinthPara.getLength() + aTenthPara.getLength();
    aEditEngine.SetText( aText );
    OUString aCopyText = u"sixth paragraphThis is seventh paragraphThis is eighth"_ustr;
    sal_Int32 aCopyTextLen = aCopyText.getLength();

    // Assert changes
    CPPUNIT_ASSERT_EQUAL(aTextLen, rDoc.GetTextLen());
    CPPUNIT_ASSERT_EQUAL(aFirstPara, rDoc.GetParaAsString(sal_Int32(0)));
    CPPUNIT_ASSERT_EQUAL(aSecondPara, rDoc.GetParaAsString(sal_Int32(1)));
    CPPUNIT_ASSERT_EQUAL(aThirdPara, rDoc.GetParaAsString(sal_Int32(2)));
    CPPUNIT_ASSERT_EQUAL(aFourthPara, rDoc.GetParaAsString(sal_Int32(3)));
    CPPUNIT_ASSERT_EQUAL(aFifthPara, rDoc.GetParaAsString(sal_Int32(4)));
    CPPUNIT_ASSERT_EQUAL(aSixthPara, rDoc.GetParaAsString(sal_Int32(5)));
    CPPUNIT_ASSERT_EQUAL(aSeventhPara, rDoc.GetParaAsString(sal_Int32(6)));
    CPPUNIT_ASSERT_EQUAL(aEighthPara, rDoc.GetParaAsString(sal_Int32(7)));
    CPPUNIT_ASSERT_EQUAL(aNinthPara, rDoc.GetParaAsString(sal_Int32(8)));
    CPPUNIT_ASSERT_EQUAL(aTenthPara, rDoc.GetParaAsString(sal_Int32(9)));

    // Copy initial text using legacy format
    uno::Reference<datatransfer::XTransferable> xData
        = aEditEngine.CreateTransferable(ESelection(5, 8, 7, 14));

    // Paste text at the end of 4th Para
    ContentNode* pLastNode = &rDoc.GetObject(3);
    aEditEngine.InsertText(xData, OUString(), EditPaM(pLastNode, pLastNode->Len()), true);

    // Assert changes
    OUString aFourthParaAfterCopyPaste = aFourthPara + "sixth paragraph";
    CPPUNIT_ASSERT_EQUAL( aTextLen + aCopyTextLen, rDoc.GetTextLen() );
    CPPUNIT_ASSERT_EQUAL( aFirstPara, rDoc.GetParaAsString(sal_Int32(0)) );
    CPPUNIT_ASSERT_EQUAL( aSecondPara, rDoc.GetParaAsString(sal_Int32(1)) );
    CPPUNIT_ASSERT_EQUAL( aThirdPara, rDoc.GetParaAsString(sal_Int32(2)) );
    CPPUNIT_ASSERT_EQUAL( aFourthParaAfterCopyPaste, rDoc.GetParaAsString(sal_Int32(3)) );
    CPPUNIT_ASSERT_EQUAL( aSeventhPara, rDoc.GetParaAsString(sal_Int32(4)) );
    CPPUNIT_ASSERT_EQUAL( u"This is eighth"_ustr, rDoc.GetParaAsString(sal_Int32(5)) );
    CPPUNIT_ASSERT_EQUAL( aFifthPara, rDoc.GetParaAsString(sal_Int32(6)) );
    CPPUNIT_ASSERT_EQUAL( aSixthPara, rDoc.GetParaAsString(sal_Int32(7)) );
    CPPUNIT_ASSERT_EQUAL( aSeventhPara, rDoc.GetParaAsString(sal_Int32(8)) );
    CPPUNIT_ASSERT_EQUAL( aEighthPara, rDoc.GetParaAsString(sal_Int32(9)) );
    CPPUNIT_ASSERT_EQUAL( aNinthPara, rDoc.GetParaAsString(sal_Int32(10)) );
    CPPUNIT_ASSERT_EQUAL( aTenthPara, rDoc.GetParaAsString(sal_Int32(11)) );
}

OUString lcl_translitTest(EditEngine& aEditEngine, const OUString& text, const ESelection& esel,
                          const TransliterationFlags nType)
{
    aEditEngine.SetText(text);
    aEditEngine.TransliterateText(esel, nType);
    return aEditEngine.GetText();
}

void Test::testTransliterate()
{
    // Create EditEngine's instance
    EditEngine editEng(mpItemPool.get());

    OUString sText(u"one (two) three"_ustr);
    editEng.SetText(sText);
    editEng.TransliterateText(ESelection(0, 0, 0, sText.getLength()), TransliterationFlags::TITLE_CASE);
    CPPUNIT_ASSERT_EQUAL(u"One (Two) Three"_ustr, editEng.GetText());

    using TF = TransliterationFlags;
    static constexpr OUString sText2 = u"Mary Jones met joe Smith. Time Passed."_ustr;
    int selStart = 12;
    int selEnd = 12;
    ESelection esel(0, selStart, 0, selEnd);
    ESelection eSentenSel(0, 0, 0, 25);

    /* DocumentContentOperationsManager checks if the cursor is inside of a word before transliterating,
     * but Edit Engine has no such check. Therefore, behavior is different between these two when the
     * cursor is on a word boundary. */

    /* No selection tests. Cursor between the ' ' and 'm' before 'met' - except in SENTENCE_CASE where the complete sentence is selected.*/
    CPPUNIT_ASSERT_EQUAL(u""_ustr, editEng.GetText(esel));
    CPPUNIT_ASSERT_EQUAL(u"Mary jones met joe smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, eSentenSel, TF::SENTENCE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones Met joe Smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::TITLE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones MET joe Smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::LOWERCASE_UPPERCASE));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones met joe Smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::UPPERCASE_LOWERCASE));

    /* No selection tests. Cursor between the 't' and the ' ' after 'met'. */
    selStart = 14;
    selEnd = 14;
    esel = ESelection(0, selStart, 0, selEnd);
    CPPUNIT_ASSERT_EQUAL(u""_ustr, editEng.GetText(esel));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones Met joe Smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::TITLE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones MET joe Smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::LOWERCASE_UPPERCASE));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones met joe Smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::UPPERCASE_LOWERCASE));

    /* No selection tests. Cursor between the 'h' and the '.' after 'Smith'. */
    selStart = 24;
    selEnd = 24;
    esel = ESelection(0, selStart, 0, selEnd);
    CPPUNIT_ASSERT_EQUAL(u""_ustr, editEng.GetText(esel));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones met joe Smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::TITLE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones met joe SMITH. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::LOWERCASE_UPPERCASE));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones met joe smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::UPPERCASE_LOWERCASE));

    /* No selection tests. Cursor between the 'm' and 'e' in 'met'. */
    selStart = 12;
    selEnd = 12;
    esel = ESelection(0, selStart, 0, selEnd);
    CPPUNIT_ASSERT_EQUAL(u""_ustr, editEng.GetText(esel));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones Met joe Smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::TITLE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones MET joe Smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::LOWERCASE_UPPERCASE));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones met joe Smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::UPPERCASE_LOWERCASE));

    /* Test behavior when there is a selection that does not cross a word boundary: "met" */
    selStart = 11;
    selEnd = 14;
    esel = ESelection(0, selStart, 0, selEnd);
    CPPUNIT_ASSERT_EQUAL(u"met"_ustr, editEng.GetText(esel));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones Met joe Smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::TITLE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones MET joe Smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::LOWERCASE_UPPERCASE));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones met joe Smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::UPPERCASE_LOWERCASE));

    /* Test behavior when there is a selection that does not begin at a word boundary: "et" */
    selStart = 12;
    selEnd = 14;
    esel = ESelection(0, selStart, 0, selEnd);
    CPPUNIT_ASSERT_EQUAL(u"et"_ustr, editEng.GetText(esel));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones mEt joe Smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::TITLE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones mET joe Smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::LOWERCASE_UPPERCASE));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones met joe Smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::UPPERCASE_LOWERCASE));

    /* Test behavior when there is a selection that ends in the middle of a word */
    selStart = 11;
    selEnd = 13;
    esel = ESelection(0, selStart, 0, selEnd);
    CPPUNIT_ASSERT_EQUAL(u"me"_ustr, editEng.GetText(esel));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones Met joe Smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::TITLE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones MEt joe Smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::LOWERCASE_UPPERCASE));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones met joe Smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::UPPERCASE_LOWERCASE));

    /* Test behavior when there is a selection that crosses a word boundary: "nes met joe Sm" */
    selStart = 7;
    selEnd = 21;
    esel = ESelection(0, selStart, 0, selEnd);
    CPPUNIT_ASSERT_EQUAL(u"nes met joe Sm"_ustr, editEng.GetText(esel));
    CPPUNIT_ASSERT_EQUAL(u"Mary JoNes met joe smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::SENTENCE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"Mary JoNes Met Joe Smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::TITLE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"Mary JoNES MET JOE SMith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::LOWERCASE_UPPERCASE));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones met joe smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::UPPERCASE_LOWERCASE));

    /* Test behavior when there is a selection that crosses a sentence boundary: "joe Smith. Time Passed." */
    selStart = 15;
    selEnd = 38;
    esel = ESelection(0, selStart, 0, selEnd);
    editEng.SetText(sText2);
    CPPUNIT_ASSERT_EQUAL(u"joe Smith. Time Passed."_ustr, editEng.GetText(esel));

    CPPUNIT_ASSERT_EQUAL(u"Mary Jones met Joe smith. Time passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::SENTENCE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones met Joe Smith. Time Passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::TITLE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones met JOE SMITH. TIME PASSED."_ustr, lcl_translitTest(editEng, sText2, esel, TF::LOWERCASE_UPPERCASE));
    CPPUNIT_ASSERT_EQUAL(u"Mary Jones met joe smith. time passed."_ustr, lcl_translitTest(editEng, sText2, esel, TF::UPPERCASE_LOWERCASE));

    /* Test behavior when sentence ends with a capital that is not selected: "CURRENT IS EQUAL TO 10 A" */
    selStart = 0;
    selEnd = 19;
    esel = ESelection(0, selStart, 0, selEnd);
    static constexpr OUString sText3(u"CURRENT IS EQUAL TO 10 A"_ustr);
    editEng.SetText(sText3);
    CPPUNIT_ASSERT_EQUAL(u"CURRENT IS EQUAL TO"_ustr, editEng.GetText(esel));

    CPPUNIT_ASSERT_EQUAL(u"Current is equal to 10 A"_ustr, lcl_translitTest(editEng, sText3, esel, TF::SENTENCE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"Current Is Equal To 10 A"_ustr, lcl_translitTest(editEng, sText3, esel, TF::TITLE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"CURRENT IS EQUAL TO 10 A"_ustr, lcl_translitTest(editEng, sText3, esel, TF::LOWERCASE_UPPERCASE));
    CPPUNIT_ASSERT_EQUAL(u"current is equal to 10 A"_ustr, lcl_translitTest(editEng, sText3, esel, TF::UPPERCASE_LOWERCASE));

}

void Test::testTdf147196()
{
    EditEngine editEng( mpItemPool.get() );
    editEng.SetText(u"2.2 Publication of information - CAA\nSection 4.2 of a CA\'s Certificate Policy and/or Certification Practice Statement SHALL state the CA\'s policy or practice on processing CAA Records for Fully Qualified Domain Names; that policy shall be consistent with these Requirements. \n\nIt shall clearly specify the set of Issuer Domain Names that the CA recognises in CAA \"issue\" or \"issuewild\" records as permitting it to issue. The CA SHALL log all actions taken, if any, consistent with its processing practice."_ustr);
    editEng.TransliterateText(ESelection(0, 0, 3, 232), TransliterationFlags::TITLE_CASE);
    CPPUNIT_ASSERT_EQUAL(u"2.2 Publication Of Information - Caa\nSection 4.2 Of A Ca\'s Certificate Policy And/Or Certification Practice Statement Shall State The Ca\'s Policy Or Practice On Processing Caa Records For Fully Qualified Domain Names; That Policy Shall Be Consistent With These Requirements. \n\nIt Shall Clearly Specify The Set Of Issuer Domain Names That The Ca Recognises In Caa \"Issue\" Or \"Issuewild\" Records As Permitting It To Issue. The Ca Shall Log All Actions Taken, If Any, Consistent With Its Processing Practice."_ustr, editEng.GetText());
}

void Test::testTdf148148()
{
    using TF = TransliterationFlags;
    EditEngine editEng(mpItemPool.get());

    /* Test what happens when node contains text but selection does not contain any text */
    int selStart = 0;
    int selEnd = 3;
    ESelection esel(0, selStart, 0, selEnd);
    static constexpr OUString sText1(u"   text"_ustr);
    editEng.SetText(sText1);
    CPPUNIT_ASSERT_EQUAL(u"   "_ustr, editEng.GetText(esel));

    CPPUNIT_ASSERT_EQUAL(u"   text"_ustr, lcl_translitTest(editEng, sText1, esel, TF::SENTENCE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"   text"_ustr, lcl_translitTest(editEng, sText1, esel, TF::TITLE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"   text"_ustr, lcl_translitTest(editEng, sText1, esel, TF::LOWERCASE_UPPERCASE));
    CPPUNIT_ASSERT_EQUAL(u"   text"_ustr, lcl_translitTest(editEng, sText1, esel, TF::UPPERCASE_LOWERCASE));

    selStart = 4;
    selEnd = 8;
    esel = ESelection(0, selStart, 0, selEnd);
    static constexpr OUString sText2(u"text    "_ustr);
    editEng.SetText(sText2);
    CPPUNIT_ASSERT_EQUAL(u"    "_ustr, editEng.GetText(esel));

    CPPUNIT_ASSERT_EQUAL(u"text    "_ustr, lcl_translitTest(editEng, sText2, esel, TF::SENTENCE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"text    "_ustr, lcl_translitTest(editEng, sText2, esel, TF::TITLE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"text    "_ustr, lcl_translitTest(editEng, sText2, esel, TF::LOWERCASE_UPPERCASE));
    CPPUNIT_ASSERT_EQUAL(u"text    "_ustr, lcl_translitTest(editEng, sText2, esel, TF::UPPERCASE_LOWERCASE));

    /* Test what happens when node contains only non-word text but selection does not contain any text */
    selStart = 0;
    selEnd = 3;
    esel = ESelection(0, selStart, 0, selEnd);
    static constexpr OUString sText3(u"   -1"_ustr);
    editEng.SetText(sText3);
    CPPUNIT_ASSERT_EQUAL(u"   "_ustr, editEng.GetText(esel));

    CPPUNIT_ASSERT_EQUAL(u"   -1"_ustr, lcl_translitTest(editEng, sText3, esel, TF::SENTENCE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"   -1"_ustr, lcl_translitTest(editEng, sText3, esel, TF::TITLE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"   -1"_ustr, lcl_translitTest(editEng, sText3, esel, TF::LOWERCASE_UPPERCASE));
    CPPUNIT_ASSERT_EQUAL(u"   -1"_ustr, lcl_translitTest(editEng, sText3, esel, TF::UPPERCASE_LOWERCASE));

    selStart = 2;
    selEnd = 6;
    esel = ESelection(0, selStart, 0, selEnd);
    static constexpr OUString sText4(u"-1    "_ustr);
    editEng.SetText(sText4);
    CPPUNIT_ASSERT_EQUAL(u"    "_ustr, editEng.GetText(esel));

    CPPUNIT_ASSERT_EQUAL(u"-1    "_ustr, lcl_translitTest(editEng, sText4, esel, TF::SENTENCE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"-1    "_ustr, lcl_translitTest(editEng, sText4, esel, TF::TITLE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"-1    "_ustr, lcl_translitTest(editEng, sText4, esel, TF::LOWERCASE_UPPERCASE));
    CPPUNIT_ASSERT_EQUAL(u"-1    "_ustr, lcl_translitTest(editEng, sText4, esel, TF::UPPERCASE_LOWERCASE));

    /* Test what happens when node and selection contains only non-word text */
    selStart = 0;
    selEnd = 5;
    esel = ESelection(0, selStart, 0, selEnd);
    static constexpr OUString sText5(u"   -1"_ustr);
    editEng.SetText(sText3);
    CPPUNIT_ASSERT_EQUAL(u"   -1"_ustr, editEng.GetText(esel));

    CPPUNIT_ASSERT_EQUAL(u"   -1"_ustr, lcl_translitTest(editEng, sText5, esel, TF::SENTENCE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"   -1"_ustr, lcl_translitTest(editEng, sText5, esel, TF::TITLE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"   -1"_ustr, lcl_translitTest(editEng, sText5, esel, TF::LOWERCASE_UPPERCASE));
    CPPUNIT_ASSERT_EQUAL(u"   -1"_ustr, lcl_translitTest(editEng, sText5, esel, TF::UPPERCASE_LOWERCASE));

    selStart = 0;
    selEnd = 5;
    esel = ESelection(0, selStart, 0, selEnd);
    static constexpr OUString sText6(u"-1   "_ustr);
    editEng.SetText(sText4);
    CPPUNIT_ASSERT_EQUAL(u"-1   "_ustr, editEng.GetText(esel));

    CPPUNIT_ASSERT_EQUAL(u"-1   "_ustr, lcl_translitTest(editEng, sText6, esel, TF::SENTENCE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"-1   "_ustr, lcl_translitTest(editEng, sText6, esel, TF::TITLE_CASE));
    CPPUNIT_ASSERT_EQUAL(u"-1   "_ustr, lcl_translitTest(editEng, sText6, esel, TF::LOWERCASE_UPPERCASE));
    CPPUNIT_ASSERT_EQUAL(u"-1   "_ustr, lcl_translitTest(editEng, sText6, esel, TF::UPPERCASE_LOWERCASE));


}

void Test::testSingleLine()
{
    EditEngine aEditEngine(mpItemPool.get());

    aEditEngine.SetSingleLine(true);
    aEditEngine.SetText(u"Bolivian\nSanta Cruz de la Sierra"_ustr);
    aEditEngine.QuickFormatDoc(true);
    CPPUNIT_ASSERT_EQUAL(true, aEditEngine.IsFormatted());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), aEditEngine.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), aEditEngine.GetLineCount(0));
}

void Test::testMoveParagraph()
{
    EditEngine aEditEngine(mpItemPool.get());
    aEditEngine.SetPaperSize(Size(5000, 5000));
    aEditEngine.SetText(u"Paragraph 1\nParagraph 2\nParagraph 3\nParagraph 4\nParagraph 5"_ustr);

    CPPUNIT_ASSERT_EQUAL(true, aEditEngine.IsFormatted());

    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), aEditEngine.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 1"_ustr, aEditEngine.GetText(0));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 2"_ustr, aEditEngine.GetText(1));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 3"_ustr, aEditEngine.GetText(2));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 4"_ustr, aEditEngine.GetText(3));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 5"_ustr, aEditEngine.GetText(4));

    aEditEngine.MoveParagraphs(Range(1, 1), 4); // Move paragraph 2 (index 1) -> to before index 4

    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), aEditEngine.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 1"_ustr, aEditEngine.GetText(0));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 3"_ustr, aEditEngine.GetText(1));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 4"_ustr, aEditEngine.GetText(2));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 2"_ustr, aEditEngine.GetText(3));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 5"_ustr, aEditEngine.GetText(4));

    aEditEngine.MoveParagraphs(Range(3, 3), 1); // Move paragraph 2 (index 3) -> to before index 1

    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), aEditEngine.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 1"_ustr, aEditEngine.GetText(0));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 2"_ustr, aEditEngine.GetText(1));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 3"_ustr, aEditEngine.GetText(2));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 4"_ustr, aEditEngine.GetText(3));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 5"_ustr, aEditEngine.GetText(4));

    aEditEngine.MoveParagraphs(Range(1, 2), 4); // Move paragraph 2, 3 -> to before index 4

    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), aEditEngine.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 1"_ustr, aEditEngine.GetText(0));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 4"_ustr, aEditEngine.GetText(1));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 2"_ustr, aEditEngine.GetText(2));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 3"_ustr, aEditEngine.GetText(3));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 5"_ustr, aEditEngine.GetText(4));

    aEditEngine.MoveParagraphs(Range(2, 3), 1); // Move paragraph 2, 3 -> to before index 2

    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), aEditEngine.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 1"_ustr, aEditEngine.GetText(0));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 2"_ustr, aEditEngine.GetText(1));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 3"_ustr, aEditEngine.GetText(2));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 4"_ustr, aEditEngine.GetText(3));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 5"_ustr, aEditEngine.GetText(4));

    aEditEngine.MoveParagraphs(Range(2, 4), 0); // Move paragraph 3, 4, 5 -> to before index 0

    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), aEditEngine.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 3"_ustr, aEditEngine.GetText(0));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 4"_ustr, aEditEngine.GetText(1));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 5"_ustr, aEditEngine.GetText(2));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 1"_ustr, aEditEngine.GetText(3));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 2"_ustr, aEditEngine.GetText(4));

    aEditEngine.MoveParagraphs(Range(0, 2), 5); // Move paragraph 3, 4, 5 -> to before index 0

    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), aEditEngine.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 1"_ustr, aEditEngine.GetText(0));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 2"_ustr, aEditEngine.GetText(1));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 3"_ustr, aEditEngine.GetText(2));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 4"_ustr, aEditEngine.GetText(3));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 5"_ustr, aEditEngine.GetText(4));

    aEditEngine.MoveParagraphs(Range(0, 0),
                               8); // Move paragraph 1 -> to before index 8 but 8 is out of bounds

    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), aEditEngine.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 2"_ustr, aEditEngine.GetText(0));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 3"_ustr, aEditEngine.GetText(1));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 4"_ustr, aEditEngine.GetText(2));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 5"_ustr, aEditEngine.GetText(3));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 1"_ustr, aEditEngine.GetText(4));

    aEditEngine.MoveParagraphs(Range(4, 4), 0); // Move paragraph 1 -> to before index 0

    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), aEditEngine.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 1"_ustr, aEditEngine.GetText(0));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 2"_ustr, aEditEngine.GetText(1));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 3"_ustr, aEditEngine.GetText(2));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 4"_ustr, aEditEngine.GetText(3));
    CPPUNIT_ASSERT_EQUAL(u"Paragraph 5"_ustr, aEditEngine.GetText(4));
}

void Test::testCreateLines()
{
    ScopedVclPtrInstance<VirtualDevice> pVirtualDevice(DeviceFormat::WITHOUT_ALPHA);

    EditEngine aEditEngine(mpItemPool.get());
    aEditEngine.SetRefDevice(pVirtualDevice.get());
    aEditEngine.SetPaperSize(Size(500, 500));
    aEditEngine.SetText(u"ABC\nABC DEF ABC DEFGH"_ustr);

    CPPUNIT_ASSERT_EQUAL(true, aEditEngine.IsFormatted());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aEditEngine.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), aEditEngine.GetLineCount(0));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), aEditEngine.GetLineCount(1));

    ParaPortionList& rParagraphPortionList = aEditEngine.GetParaPortions();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rParagraphPortionList.Count());

    {
        EditLineList& rLines = rParagraphPortionList.getRef(0).GetLines();
        CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rLines.Count());
        EditLine const& rLine = rLines[0];

        CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rLine.GetStart());
        CPPUNIT_ASSERT_EQUAL(sal_Int32(3), rLine.GetEnd());

        KernArray const& rArray = rLine.GetCharPosArray();
        CPPUNIT_ASSERT_EQUAL(size_t(3), rArray.size());

        CPPUNIT_ASSERT_EQUAL(sal_Int32(173), sal_Int32(rArray[0]));
        CPPUNIT_ASSERT_EQUAL(sal_Int32(333), sal_Int32(rArray[1]));
        CPPUNIT_ASSERT_EQUAL(sal_Int32(493), sal_Int32(rArray[2]));
    }

    {
        EditLineList& rLines = rParagraphPortionList.getRef(1).GetLines();
        CPPUNIT_ASSERT_EQUAL(sal_Int32(5), rLines.Count());

        {
            EditLine const& rLine = rLines[0];
            CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rLine.GetStart());
            CPPUNIT_ASSERT_EQUAL(sal_Int32(4), rLine.GetEnd());
        }

        {
            EditLine const& rLine = rLines[1];
            CPPUNIT_ASSERT_EQUAL(sal_Int32(4), rLine.GetStart());
            CPPUNIT_ASSERT_EQUAL(sal_Int32(8), rLine.GetEnd());
        }

        {
            EditLine const& rLine = rLines[2];
            CPPUNIT_ASSERT_EQUAL(sal_Int32(8), rLine.GetStart());
            CPPUNIT_ASSERT_EQUAL(sal_Int32(12), rLine.GetEnd());
        }

        {
            EditLine const& rLine = rLines[3];
            CPPUNIT_ASSERT_EQUAL(sal_Int32(12), rLine.GetStart());
            CPPUNIT_ASSERT_EQUAL(sal_Int32(15), rLine.GetEnd());
        }

        {
            EditLine const& rLine = rLines[4];
            CPPUNIT_ASSERT_EQUAL(sal_Int32(15), rLine.GetStart());
            CPPUNIT_ASSERT_EQUAL(sal_Int32(17), rLine.GetEnd());
        }
    }

    // CPPUNIT_ASSERT_MESSAGE("INTENTIONALLY FALSE", false);
}

void Test::testTdf154248MultilineFieldWrapping()
{
    // If field wrapping changes, this test may need to be updated

    // Create Outliner instance
    Outliner aOutliner(mpItemPool.get(), OutlinerMode::TextObject);
    aOutliner.SetCalcFieldValueHdl(LINK(nullptr, Test, CalcFieldValueHdl));

    // Create EditEngine's instance
    EditEngine& aEditEngine = aOutliner.GetEditEngine();
    aEditEngine.SetPaperSize(Size(2000, 2000));
    aEditEngine.SetText(u"ABC  DEF ABC DEFGH"_ustr);
    // Positions Ref     ....*4............

    // Get Field Item for inserting URLs in text
    SvxURLField aURLField(u"http://not.a.real.link"_ustr,
                          u"Really long hyperlink text that won't fit in 1 line, no matter what."_ustr,
                          SvxURLFormat::Repr);
    SvxFieldItem aField(aURLField, EE_FEATURE_FIELD);

    // A placeholder field, whose multi-line wrapping this test measures.
    aEditEngine.QuickInsertField(aField, ESelection(0, 4, 0, 4));

    // Assert Field Count
    CPPUNIT_ASSERT_EQUAL(size_t(1), aEditEngine.GetFieldInfo(0).size());

    aEditEngine.QuickFormatDoc(false);
    CPPUNIT_ASSERT_EQUAL(true, aEditEngine.IsFormatted());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), aEditEngine.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), aEditEngine.GetLineCount(0));

    ParaPortionList& rParagraphPortionList = aEditEngine.GetParaPortions();
    EditLineList& rLines = rParagraphPortionList.getRef(0).GetLines();
    {
        EditLine const& rLine = rLines[0];
        CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rLine.GetStart());
        // Line 1 contains the beginning of the link.
        CPPUNIT_ASSERT_EQUAL(sal_Int32(5), rLine.GetEnd());
    }

    {
        EditLine const& rLine = rLines[1];
        CPPUNIT_ASSERT_EQUAL(sal_Int32(5), rLine.GetStart());
        //Line 2 contains the end of the link and the text that follows it
        CPPUNIT_ASSERT_EQUAL(sal_Int32(14), rLine.GetEnd());
    }

    {
        EditLine const& rLine = rLines[2];
        //line 3 contains the last word that does not fit in line 2
        CPPUNIT_ASSERT_EQUAL(sal_Int32(14), rLine.GetStart());
        CPPUNIT_ASSERT_EQUAL(sal_Int32(19), rLine.GetEnd());
    }
}

// Records where each stripped text portion was drawn so a test can look up
// the document position of a given piece of text.
class PortionPositionCollector : public StripPortionsHelper
{
public:
    struct Portion
    {
        OUString maText;
        sal_Int32 mnPara;
        sal_Int32 mnTextStart;
        tools::Long mnY;
    };
    std::vector<Portion> maPortions;

    void processDrawPortionInfo(const DrawPortionInfo& rInfo) override
    {
        maPortions.push_back(
            { rInfo.maText, rInfo.mnPara, rInfo.mnTextStart, rInfo.mrStartPos.Y() });
    }
    void processDrawBulletInfo(const DrawBulletInfo&) override {}
    void directlyAddB2DPrimitive(const drawinglayer::primitive2d::Primitive2DReference&) override {}

    // Document Y of the first portion that carries rNeedle, or -1 if absent.
    tools::Long findTextY(std::u16string_view rNeedle) const
    {
        for (const auto& rPortion : maPortions)
            if (rPortion.maText.indexOf(rNeedle) >= 0)
                return rPortion.mnY;
        return -1;
    }

    // Document Y of the first portion of paragraph nPara that starts at
    // nTextStart, or -1 if absent.
    tools::Long findPortionY(sal_Int32 nPara, sal_Int32 nTextStart) const
    {
        for (const auto& rPortion : maPortions)
            if (rPortion.mnPara == nPara && rPortion.mnTextStart == nTextStart)
                return rPortion.mnY;
        return -1;
    }
};

// Records the line of the first stripped text portion.
class FirstLineCollector : public StripPortionsHelper
{
public:
    std::optional<sal_uInt16> moHeight;
    sal_uInt16 mnAscent = 0;
    sal_Int32 mnCaretTop = 0;
    sal_Int32 mnCaretHeight = 0;
    std::optional<DrawPortionLineWithText> moLineWithText;

    void processDrawPortionInfo(const DrawPortionInfo& rInfo) override
    {
        if (moHeight)
            return;
        moHeight = rInfo.mnLineHeight;
        mnAscent = rInfo.mnLineAscent;
        mnCaretTop = rInfo.mnLineCaretTop;
        mnCaretHeight = rInfo.mnLineCaretHeight;
        moLineWithText = rInfo.moLineWithText;
    }
    void processDrawBulletInfo(const DrawBulletInfo&) override {}
    void directlyAddB2DPrimitive(const drawinglayer::primitive2d::Primitive2DReference&) override {}
};

EditEngine& Test::prepareWrappedFieldDocument(Outliner& rOutliner, const OUString& rTailText)
{
    rOutliner.SetCalcFieldValueHdl(LINK(nullptr, Test, CalcFieldValueHdl));

    EditEngine& rEditEngine = rOutliner.GetEditEngine();
    rEditEngine.SetPaperSize(Size(2000, 5000));
    rEditEngine.SetText(rTailText);

    SvxURLField aURLField(
        u"http://not.a.real.link"_ustr,
        u"A hyperlink long enough to wrap over several lines no matter the paper width"_ustr,
        SvxURLFormat::Repr);
    SvxFieldItem aField(aURLField, EE_FEATURE_FIELD);

    // A placeholder field is what wraps into sublines as one PortionKind::FIELD.
    rEditEngine.QuickInsertField(aField, ESelection(0, 0, 0, 0));

    rEditEngine.QuickFormatDoc(false);
    CPPUNIT_ASSERT_EQUAL(true, rEditEngine.IsFormatted());
    return rEditEngine;
}

const ExtraPortionInfo* Test::getWrappedFieldInfo(EditEngine& rEditEngine)
{
    ParaPortion const& rFieldPara = rEditEngine.GetParaPortions().getRef(0);
    const TextPortion& rFieldPortion = rFieldPara.GetTextPortions()[0];
    CPPUNIT_ASSERT_EQUAL(PortionKind::FIELD, rFieldPortion.GetKind());
    const ExtraPortionInfo* pExtraInfo = rFieldPortion.GetExtraInfos();
    CPPUNIT_ASSERT(pExtraInfo);
    CPPUNIT_ASSERT_GREATER(size_t(1), pExtraInfo->lineBreaksList.size());
    return pExtraInfo;
}

void Test::testMultilineFieldClipInvariance()
{
    // A long hyperlink field wraps onto several sublines that are not real
    // layout lines. The text below the field must land at the same document
    // position whether the clip rectangle covers the whole field or starts
    // below the field's first subline, the way edit mode clips a shape into
    // tile-sized bands.
    Outliner aOutliner(mpItemPool.get(), OutlinerMode::TextObject);

    // Paragraph 0 holds only the wrapping field, paragraph 1 the marker text
    // whose position is measured.
    EditEngine& rEditEngine = prepareWrappedFieldDocument(aOutliner, u"\nBELOWFIELDMARKER"_ustr);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rEditEngine.GetParagraphCount());

    // The field must actually wrap, otherwise the bug cannot occur.
    getWrappedFieldInfo(rEditEngine);

    // Reference layout: clip rectangle covering everything.
    const tools::Rectangle aFullClip(Point(0, 0), Size(0x7FFFFFFF, 0x7FFFFFFF));
    PortionPositionCollector aFull;
    rEditEngine.StripPortions(aFull, aFullClip);
    const tools::Long nReferenceY = aFull.findTextY(u"BELOWFIELDMARKER");
    CPPUNIT_ASSERT_MESSAGE("marker not drawn in the full render", nReferenceY >= 0);

    // Clip rectangle whose top sits one unit below the field's first subline.
    // The first subline ends above this line, so the line-level visibility
    // test once skipped the whole field, while the field paragraph and the
    // marker below it stay inside the rectangle.
    const tools::Long nFirstSublineHeight
        = rEditEngine.GetParaPortions().getRef(0).GetLines()[0].GetHeight();
    const tools::Rectangle aClip(Point(0, nFirstSublineHeight + 1),
                                 Size(0x7FFFFFFF, 0x7FFFFFFF));
    PortionPositionCollector aClipped;
    rEditEngine.StripPortions(aClipped, aClip);
    const tools::Long nClippedY = aClipped.findTextY(u"BELOWFIELDMARKER");
    CPPUNIT_ASSERT_MESSAGE("marker not drawn in the clipped render", nClippedY >= 0);

    // The skipped field no longer pulls the text below it upward.
    CPPUNIT_ASSERT_EQUAL(nReferenceY, nClippedY);
}

void Test::testColumnsClippedToTopBand()
{
    // Text in three columns, painted through a clip rectangle that covers only the top of the
    // text, the way edit mode paints a shape in tile-sized bands. The first line of every column
    // lies in that band, so all three columns show text there.
    Outliner aOutliner(mpItemPool.get(), OutlinerMode::TextObject);
    aOutliner.SetTextColumns(3, 100);

    EditEngine& rEditEngine = aOutliner.GetEditEngine();
    rEditEngine.SetPaperSize(Size(9000, 5000));
    rEditEngine.SetText(u"COLUMNA1\nCOLUMNA2\nCOLUMNB1\nCOLUMNB2\nCOLUMNC1\nCOLUMNC2"_ustr);
    rEditEngine.QuickFormatDoc(false);

    // The six one-line paragraphs balance into three columns of two lines each.
    const tools::Rectangle aFullClip(Point(0, 0), Size(0x7FFFFFFF, 0x7FFFFFFF));
    PortionPositionCollector aFull;
    rEditEngine.StripPortions(aFull, aFullClip);
    const tools::Long nFirstLineY = aFull.findTextY(u"COLUMNA1");
    CPPUNIT_ASSERT_MESSAGE("first line not drawn in the full render", nFirstLineY >= 0);
    CPPUNIT_ASSERT_EQUAL(nFirstLineY, aFull.findTextY(u"COLUMNB1"));
    CPPUNIT_ASSERT_EQUAL(nFirstLineY, aFull.findTextY(u"COLUMNC1"));

    // The band ends inside the first line.
    const tools::Long nLineHeight = rEditEngine.GetParaPortions().getRef(0).GetHeight();
    const tools::Rectangle aBand(Point(0, 0), Size(0x7FFFFFFF, nLineHeight / 2));
    PortionPositionCollector aClipped;
    rEditEngine.StripPortions(aClipped, aBand);
    CPPUNIT_ASSERT_EQUAL(nFirstLineY, aClipped.findTextY(u"COLUMNA1"));
    // Without the fix in place, only the first column was drawn in the band.
    CPPUNIT_ASSERT_EQUAL(nFirstLineY, aClipped.findTextY(u"COLUMNB1"));
    CPPUNIT_ASSERT_EQUAL(nFirstLineY, aClipped.findTextY(u"COLUMNC1"));
}

void Test::testMultilineFieldSublineSpacing()
{
    // A long hyperlink field wraps onto sublines that are not real layout
    // lines. The vertical distance between two of its sublines must match
    // the distance between two ordinary wrapped lines of the same font,
    // otherwise the wrapped link looks compressed and overlaps the line
    // above it.
    Outliner aOutliner(mpItemPool.get(), OutlinerMode::TextObject);

    // Paragraph 0 holds the wrapping field, paragraph 1 plain text that
    // wraps over the same paper width and provides the reference spacing.
    EditEngine& rEditEngine = prepareWrappedFieldDocument(
        aOutliner,
        u"\nA plain paragraph long enough to wrap over several lines no matter the paper width"_ustr);

    // The field must actually wrap, otherwise the bug cannot occur.
    const ExtraPortionInfo* pExtraInfo = getWrappedFieldInfo(rEditEngine);

    // The reference paragraph must wrap as well.
    ParaPortion const& rPlainPara = rEditEngine.GetParaPortions().getRef(1);
    CPPUNIT_ASSERT_GREATER(sal_Int32(1), rPlainPara.GetLines().Count());

    const tools::Rectangle aFullClip(Point(0, 0), Size(0x7FFFFFFF, 0x7FFFFFFF));
    PortionPositionCollector aCollector;
    rEditEngine.StripPortions(aCollector, aFullClip);

    // The field is drawn once per subline, each draw starting deeper into
    // the field text; the second subline begins at the field's first break.
    const tools::Long nFirstSublineY = aCollector.findPortionY(0, 0);
    const tools::Long nSecondSublineY = aCollector.findPortionY(0, pExtraInfo->lineBreaksList[1]);
    CPPUNIT_ASSERT_MESSAGE("first subline not drawn", nFirstSublineY >= 0);
    CPPUNIT_ASSERT_MESSAGE("second subline not drawn", nSecondSublineY >= 0);

    const tools::Long nFirstLineY = aCollector.findPortionY(1, 0);
    const tools::Long nSecondLineY
        = aCollector.findPortionY(1, rPlainPara.GetLines()[1].GetStart());
    CPPUNIT_ASSERT_MESSAGE("first plain line not drawn", nFirstLineY >= 0);
    CPPUNIT_ASSERT_MESSAGE("second plain line not drawn", nSecondLineY >= 0);

    CPPUNIT_ASSERT_EQUAL(nSecondLineY - nFirstLineY, nSecondSublineY - nFirstSublineY);
}

void Test::testMultilineFieldSelectionHighlight()
{
    // A long hyperlink field wraps onto several rows. Selecting the whole
    // field, as a double click on the link does, must highlight every row the
    // link is drawn on, and no row may reach past the paper the link wrapped
    // against.
    Outliner aOutliner(mpItemPool.get(), OutlinerMode::TextObject);

    // Paragraph 0 holds only the wrapping field.
    const tools::Long nPaperWidth = 2000;
    EditEngine& rEditEngine = prepareWrappedFieldDocument(aOutliner, OUString());

    // The field must actually wrap, otherwise the bug cannot occur.
    const ExtraPortionInfo* pExtraInfo = getWrappedFieldInfo(rEditEngine);
    const sal_Int32 nRows = static_cast<sal_Int32>(pExtraInfo->lineBreaksList.size());

    ScopedVclPtrInstance<WorkWindow> xWindow(nullptr, WB_APP | WB_STDWORK);
    EditView aEditView(rEditEngine, xWindow.get());
    aEditView.SetOutputArea(tools::Rectangle(Point(0, 0), Size(nPaperWidth, 5000)));

    // The field counts as a single character, so this selects all of it.
    aEditView.SetSelection(ESelection(0, 0, 0, 1));

    std::vector<tools::Rectangle> aRects;
    aEditView.GetSelectionRectangles(aRects);
    CPPUNIT_ASSERT_MESSAGE("the selected link is not highlighted at all", !aRects.empty());

    // Every row of the link carries highlight, and none of it spills past the
    // width the link wrapped against.
    const tools::Long nRowHeight
        = rEditEngine.GetParaPortions().getRef(0).GetLines()[0].GetHeight();
    for (sal_Int32 nRow = 0; nRow < nRows; ++nRow)
    {
        // A point inside the row, far enough from its edges to stay clear of
        // where one row ends and the next begins.
        const tools::Long nRowMiddleY = nRow * nRowHeight + nRowHeight / 2;
        const bool bCovered = std::any_of(aRects.begin(), aRects.end(),
                                          [nRowMiddleY](const tools::Rectangle& rRect) {
                                              return rRect.Top() <= nRowMiddleY
                                                     && nRowMiddleY <= rRect.Bottom();
                                          });
        CPPUNIT_ASSERT_MESSAGE("a row of the selected link is not highlighted", bCovered);
    }

    for (const tools::Rectangle& rRect : aRects)
        CPPUNIT_ASSERT_LESSEQUAL(nPaperWidth, rRect.Right());
}

// Backspacing inside a justified, multi-line paragraph must not leave words on
// the following lines drawn on top of each other.
void Test::testJustifyDeleteOverlap()
{
    ScopedVclPtrInstance<VirtualDevice> pVirtualDevice(DeviceFormat::WITHOUT_ALPHA);

    EditEngine aEditEngine(mpItemPool.get());
    aEditEngine.SetRefDevice(pVirtualDevice.get());
    // Narrow enough that the single paragraph wraps into several lines.
    aEditEngine.SetPaperSize(Size(3000, 6000));

    aEditEngine.SetText(u"Lorem ipsum odor amet, consectetuer adipiscing elit. "
                        "Quisque consectetur nam sem mattis volutpat nam. "
                        "Ullamcorper massa sodales nostra morbi quam. "
                        "Morbi accumsan vehicula non mattis molestie dis ornare ad fusce."_ustr);

    SfxItemSet aSet{ aEditEngine.GetParaAttribs(0) };
    aSet.Put(SvxAdjustItem{ SvxAdjust::Block, EE_PARA_JUST });
    aEditEngine.SetParaAttribs(0, aSet);

    // The on-screen X of every character, reproduced the way painting derives
    // it: a portion is placed after the summed widths of the portions before
    // it, and the portion's own character position array gives the advance
    // inside it. When two characters land at decreasing X their glyphs overlap.
    auto bHasOverlap = [&aEditEngine]() -> bool
    {
        ParaPortion& rPara = aEditEngine.GetParaPortions().getRef(0);
        EditLineList& rLines = rPara.GetLines();
        for (sal_Int32 nL = 0; nL < rLines.Count(); ++nL)
        {
            EditLine const& rLine = rLines[nL];
            KernArray const& rArray = rLine.GetCharPosArray();
            tools::Long nBaseX = rLine.GetStartPosX();
            double fPrevAbs = -1.0;
            for (sal_Int32 nP = rLine.GetStartPortion(); nP <= rLine.GetEndPortion(); ++nP)
            {
                TextPortion const& rTP = rPara.GetTextPortions()[nP];
                sal_Int32 nPortStart = rPara.GetTextPortions().GetStartPos(nP);
                for (sal_Int32 nChar = 0; nChar < rTP.GetLen(); ++nChar)
                {
                    sal_Int32 nArrIdx = nPortStart - rLine.GetStart() + nChar;
                    if (nArrIdx < 0 || o3tl::make_unsigned(nArrIdx) >= rArray.size())
                        continue;
                    double fAbs = nBaseX + rArray[nArrIdx];
                    if (fAbs + 1 < fPrevAbs)
                        return true;
                    fPrevAbs = fAbs;
                }
                nBaseX += rTP.GetSize().Width();
            }
        }
        return false;
    };

    CPPUNIT_ASSERT(!bHasOverlap());

    // Put the cursor right after "quam" and hold backspace, reformatting after
    // each keystroke the way interactive editing does. As the deletions pull
    // words up onto earlier lines, a later line stops being reformatted but its
    // starting portion is reset to its natural width, so without the fix its
    // justification-expanded positions no longer match and words overlap.
    sal_Int32 nCursor = aEditEngine.GetText().indexOf(u"quam") + 4;
    CPPUNIT_ASSERT(nCursor > 4);
    for (int i = 0; i < 12; ++i)
    {
        aEditEngine.QuickDelete(ESelection(0, nCursor - 1, 0, nCursor));
        aEditEngine.QuickFormatDoc(false);
        --nCursor;
        CPPUNIT_ASSERT_MESSAGE("overlapping glyphs after backspace", !bHasOverlap());
    }
}

// tdf#151748: Verify that editeng produces an empty kashida array if the line does not have room
void Test::testTdf151748StaleKashidaArray()
{
    ScopedVclPtrInstance<VirtualDevice> pVirtualDevice(DeviceFormat::WITHOUT_ALPHA);

    EditEngine aEditEngine(mpItemPool.get());
    aEditEngine.SetRefDevice(pVirtualDevice.get());
    aEditEngine.SetPaperSize(Size(1600, 500));
    aEditEngine.SetDefaultHorizontalTextDirection(EEHorizontalTextDirection::R2L);
    aEditEngine.SetText(u"خط تخوردگی وتوسسسسط"_ustr);

    CPPUNIT_ASSERT_EQUAL(true, aEditEngine.IsFormatted());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), aEditEngine.GetParagraphCount());

    SfxItemSet aSet{ aEditEngine.GetParaAttribs(0) };
    aSet.Put(SvxAdjustItem{ SvxAdjust::Block, EE_PARA_JUST });
    aEditEngine.SetParaAttribs(0, aSet);

    CPPUNIT_ASSERT_EQUAL(SvxAdjust::Block, aEditEngine.GetParaAttrib(0, EE_PARA_JUST).GetAdjust());
    CPPUNIT_ASSERT_EQUAL(true, aEditEngine.IsFormatted());

    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aEditEngine.GetLineCount(0));

    // Initial state: Check that a kashida array has been created
    {
        ParaPortionList& rParagraphPortionList = aEditEngine.GetParaPortions();
        CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rParagraphPortionList.Count());

        EditLineList& rLines = rParagraphPortionList.getRef(0).GetLines();
        CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rLines.Count());
        EditLine const& rLine = rLines[0];

        CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rLine.GetStart());
        CPPUNIT_ASSERT_EQUAL(sal_Int32(11), rLine.GetEnd());

        boost::container::vector< bool > const& rArray = rLine.GetKashidaArray();
        CPPUNIT_ASSERT_EQUAL(size_t(19), rArray.size());
    }

    // Resize the paper so there is no longer room for kashida
    aEditEngine.SetPaperSize(Size(1400, 500));

    // Follow-up state: Check that the kashida array has been cleared
    {
        ParaPortionList& rParagraphPortionList = aEditEngine.GetParaPortions();
        CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rParagraphPortionList.Count());

        EditLineList& rLines = rParagraphPortionList.getRef(0).GetLines();
        CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rLines.Count());
        EditLine const& rLine = rLines[0];

        CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rLine.GetStart());
        CPPUNIT_ASSERT_EQUAL(sal_Int32(11), rLine.GetEnd());

        boost::container::vector< bool > const& rArray = rLine.GetKashidaArray();

        // Since there is no room for kashida, the kashida array should be empty.
        // Without the bug fix, this will be 17:
        CPPUNIT_ASSERT_EQUAL(size_t(0), rArray.size());
    }
}

// tdf#162803: Verify that editeng clears stale kashida data during layout
void Test::testTdf162803StaleKashidaArray()
{
    ScopedVclPtrInstance<VirtualDevice> pVirtualDevice(DeviceFormat::WITHOUT_ALPHA);

    EditEngine aEditEngine(mpItemPool.get());
    aEditEngine.SetRefDevice(pVirtualDevice.get());
    aEditEngine.SetPaperSize(Size(1600, 500));
    aEditEngine.SetDefaultHorizontalTextDirection(EEHorizontalTextDirection::R2L);
    aEditEngine.SetText(u"خط تخوردگی وتوسسسسط"_ustr);

    CPPUNIT_ASSERT_EQUAL(true, aEditEngine.IsFormatted());
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), aEditEngine.GetParagraphCount());

    SfxItemSet aSet{ aEditEngine.GetParaAttribs(0) };
    aSet.Put(SvxAdjustItem{ SvxAdjust::Block, EE_PARA_JUST });
    aEditEngine.SetParaAttribs(0, aSet);

    CPPUNIT_ASSERT_EQUAL(SvxAdjust::Block, aEditEngine.GetParaAttrib(0, EE_PARA_JUST).GetAdjust());
    CPPUNIT_ASSERT_EQUAL(true, aEditEngine.IsFormatted());

    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aEditEngine.GetLineCount(0));

    // Initial state: Check that a kashida array has been created
    {
        ParaPortionList& rParagraphPortionList = aEditEngine.GetParaPortions();
        CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rParagraphPortionList.Count());

        EditLineList& rLines = rParagraphPortionList.getRef(0).GetLines();
        CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rLines.Count());
        EditLine const& rLine = rLines[0];

        CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rLine.GetStart());
        CPPUNIT_ASSERT_EQUAL(sal_Int32(11), rLine.GetEnd());

        boost::container::vector< bool > const& rArray = rLine.GetKashidaArray();
        CPPUNIT_ASSERT_EQUAL(size_t(19), rArray.size());
    }

    // Resize the paper so the entire text fits on a single line
    aEditEngine.SetPaperSize(Size(4000, 500));

    // Follow-up state: Check that the kashida array has been cleared
    {
        ParaPortionList& rParagraphPortionList = aEditEngine.GetParaPortions();
        CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rParagraphPortionList.Count());

        EditLineList& rLines = rParagraphPortionList.getRef(0).GetLines();
        CPPUNIT_ASSERT_EQUAL(sal_Int32(1), rLines.Count());
        EditLine const& rLine = rLines[0];

        CPPUNIT_ASSERT_EQUAL(sal_Int32(0), rLine.GetStart());
        CPPUNIT_ASSERT_EQUAL(sal_Int32(19), rLine.GetEnd());

        boost::container::vector< bool > const& rArray = rLine.GetKashidaArray();

        // Since there is no room for kashida, the kashida array should be empty.
        // Without the bug fix, this will be 17:
        CPPUNIT_ASSERT_EQUAL(size_t(0), rArray.size());
    }
}

void Test::testEscapementNotPreservedOnParaBreak()
{
    EditEngine aEditEngine(mpItemPool.get());
    EditDoc& rDoc = aEditEngine.GetEditDoc();

    OUString aParaText = u"item 1st"_ustr;
    aEditEngine.SetText(aParaText);
    CPPUNIT_ASSERT_EQUAL(aParaText, rDoc.GetParaAsString(0));

    {
        std::unique_ptr<SfxItemSet> pSet(new SfxItemSet(aEditEngine.GetEmptyItemSet()));
        SvxEscapementItem aSuperscript(SvxEscapement::Superscript, EE_CHAR_ESCAPEMENT);
        pSet->Put(aSuperscript);
        aEditEngine.QuickSetAttribs(*pSet, ESelection(0, 6, 0, 8));
    }

    {
        std::unique_ptr<SfxItemSet> pSet(new SfxItemSet(aEditEngine.GetEmptyItemSet()));
        SvxWeightItem aBold(WEIGHT_BOLD, EE_CHAR_WEIGHT);
        pSet->Put(aBold);
        aEditEngine.QuickSetAttribs(*pSet, ESelection(0, 6, 0, 8));
    }

    // new para break at the end of the text (cf. pressing enter)
    ContentNode* pNode = &rDoc.GetObject(0);
    EditPaM aEndPaM(pNode, pNode->Len());
    rDoc.InsertParaBreak(aEndPaM, true /* bKeepEndingAttribs */);

    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rDoc.Count());
    CPPUNIT_ASSERT_EQUAL(aParaText, rDoc.GetParaAsString(0));
    CPPUNIT_ASSERT_EQUAL(OUString(), rDoc.GetParaAsString(1));

    // Check new para's character attributes
    pNode = &rDoc.GetObject(1);

    const EditCharAttrib* pBoldAttr = pNode->GetCharAttribs().FindEmptyAttrib(EE_CHAR_WEIGHT, 0);
    CPPUNIT_ASSERT_MESSAGE("Bold attribute should be carried over.", pBoldAttr != nullptr);

    const EditCharAttrib* pEscAttr = pNode->GetCharAttribs().FindEmptyAttrib(EE_CHAR_ESCAPEMENT, 0);
    CPPUNIT_ASSERT_MESSAGE("Escapement attribute should NOT be included.", !pEscAttr);
}

void Test::testPasteURLOverSelection()
{
    Outliner aOutliner(mpItemPool.get(), OutlinerMode::TextObject);
    aOutliner.SetCalcFieldValueHdl(LINK(nullptr, Test, CalcFieldValueHdl));
    EditEngine& aEditEngine = aOutliner.GetEditEngine();
    EditDoc& rDoc = aEditEngine.GetEditDoc();

    OUString aParaText = u"Click here for details"_ustr;
    aEditEngine.SetText(aParaText);
    CPPUNIT_ASSERT_EQUAL(aParaText, rDoc.GetParaAsString(sal_Int32(0)));

    OUString aURL = u"https://www.example.com"_ustr;
    rtl::Reference<svt::OStringTransferable> xTransferable(new svt::OStringTransferable(aURL));
    TransferableDataHelper aDataHelper(xTransferable);
    OUString sURL = aDataHelper.GetSimpleURL();
    CPPUNIT_ASSERT_EQUAL(aURL, sURL);

    OUString aSelectedText = u"here"_ustr;
    ContentNode* pNode = &rDoc.GetObject(0);
    EditSelection aSel(EditPaM(pNode, 6), EditPaM(pNode, 10));
    CPPUNIT_ASSERT_EQUAL(aSelectedText, aEditEngine.GetSelected(aSel));

    SvxURLField aURLField(sURL, aSelectedText, SvxURLFormat::Repr);
    SvxFieldItem aFieldItem(aURLField, EE_FEATURE_FIELD);

    aSel = aEditEngine.DeleteSelection(aSel);
    aEditEngine.InsertField(aSel, aFieldItem);

    CPPUNIT_ASSERT_EQUAL(size_t(1), aEditEngine.GetFieldInfo(0).size());
    EFieldInfo aFieldInfo = aEditEngine.GetFieldInfo(sal_Int32(0))[0];
    CPPUNIT_ASSERT_EQUAL(sal_Int32(6), aFieldInfo.aPosition.nIndex);

    const SvxURLField* pURLField
        = dynamic_cast<const SvxURLField*>(aFieldInfo.pFieldItem->GetField());
    CPPUNIT_ASSERT(pURLField);
    CPPUNIT_ASSERT_EQUAL(aURL, pURLField->GetURL());
    CPPUNIT_ASSERT_EQUAL(aSelectedText, pURLField->GetRepresentation());
    CPPUNIT_ASSERT_EQUAL(u"Click here for details"_ustr,
                         rDoc.GetParaAsString(sal_Int32(0)));

    // A regular string must not be treated as a URL ex: "Cool" -> "http://Cool"
    rtl::Reference<svt::OStringTransferable> xPlain(new svt::OStringTransferable(u"Cool"_ustr));
    TransferableDataHelper aPlainHelper(xPlain);
    CPPUNIT_ASSERT_EQUAL(OUString(), aPlainHelper.GetSimpleURL());
}

#if HAVE_MORE_FONTS
void Test::testAscentCompressedWithLineSpacing()
{
    // Proportional line spacing below 100% compresses MaxAscent on each
    // EditLine. Spacing at or above 100% must not set the flag.
    EditEngine aEditEngine(mpItemPool.get());

    if (aEditEngine.GetRefDevice()->GetDPIY() != 96
        || aEditEngine.GetRefDevice()->GetDPIScaleFactor() != 1.0)
        return;

    OUString aText = u"Line spacing test"_ustr;
    aEditEngine.SetText(aText);
    ESelection aSel(0, 0, 0, aText.getLength());

    auto setSpacing = [&](sal_uInt16 nProp) {
        std::unique_ptr<SfxItemSet> pSet(new SfxItemSet(aEditEngine.GetEmptyItemSet()));
        SvxLineSpacingItem aLineSpacing(LINE_SPACE_DEFAULT_HEIGHT, EE_PARA_SBL);
        aLineSpacing.SetPropLineSpace(nProp);
        pSet->Put(aLineSpacing);

        SvxFontItem aFont(EE_CHAR_FONTINFO);
        aFont.SetFamilyName(u"Liberation Sans"_ustr);
        pSet->Put(aFont);
        SvxFontHeightItem aFontSize(240, 100, EE_CHAR_FONTHEIGHT);
        pSet->Put(aFontSize);

        aEditEngine.QuickSetAttribs(*pSet, aSel);
    };

    // 60% spacing compresses the ascent.
    setSpacing(60);
    aEditEngine.GetLineHeight(0);
    {
        ParaPortion const& rPara = aEditEngine.GetParaPortions().getRef(0);
        EditLine const& rLine = rPara.GetLines()[0];
        CPPUNIT_ASSERT_EQUAL(true, rLine.IsAscentCompressed());
    }

    // 100% spacing leaves the ascent unchanged.
    setSpacing(100);
    aEditEngine.GetLineHeight(0);
    {
        ParaPortion const& rPara = aEditEngine.GetParaPortions().getRef(0);
        EditLine const& rLine = rPara.GetLines()[0];
        CPPUNIT_ASSERT_EQUAL(false, rLine.IsAscentCompressed());
    }

    // 150% spacing also leaves the ascent unchanged.
    setSpacing(150);
    aEditEngine.GetLineHeight(0);
    {
        ParaPortion const& rPara = aEditEngine.GetParaPortions().getRef(0);
        EditLine const& rLine = rPara.GetLines()[0];
        CPPUNIT_ASSERT_EQUAL(false, rLine.IsAscentCompressed());
    }
}

void Test::testFillColorMaxAscentFraction()
{
    // When text has a fill color and the line spacing compresses the ascent,
    // the text primitive must carry a non-zero ascent fraction so the
    // highlight rectangle does not overlap the preceding line.
    EditEngine aEditEngine(mpItemPool.get());

    if (aEditEngine.GetRefDevice()->GetDPIY() != 96
        || aEditEngine.GetRefDevice()->GetDPIScaleFactor() != 1.0)
        return;

    OUString aText = u"Highlighted text"_ustr;
    aEditEngine.SetText(aText);
    ESelection aSel(0, 0, 0, aText.getLength());

    auto setupAndGetFraction = [&](sal_uInt16 nProp, bool bWithFillColor) -> double {
        aEditEngine.SetText(aText);

        std::unique_ptr<SfxItemSet> pSet(new SfxItemSet(aEditEngine.GetEmptyItemSet()));
        SvxLineSpacingItem aLineSpacing(LINE_SPACE_DEFAULT_HEIGHT, EE_PARA_SBL);
        aLineSpacing.SetPropLineSpace(nProp);
        pSet->Put(aLineSpacing);

        SvxFontItem aFont(EE_CHAR_FONTINFO);
        aFont.SetFamilyName(u"Liberation Sans"_ustr);
        pSet->Put(aFont);
        SvxFontHeightItem aFontSize(240, 100, EE_CHAR_FONTHEIGHT);
        pSet->Put(aFontSize);

        if (bWithFillColor)
        {
            SvxColorItem aBkgColor(COL_YELLOW, EE_CHAR_BKGCOLOR);
            pSet->Put(aBkgColor);
        }

        aEditEngine.QuickSetAttribs(*pSet, aSel);

        TextHierarchyBreakup aHelper;
        aEditEngine.StripPortions(aHelper);

        double fMaxFraction = 0.0;
        const drawinglayer::primitive2d::Primitive2DContainer& rPrimitives
            = aHelper.getTextPortionPrimitives();
        for (const auto& rPrim : rPrimitives)
        {
            auto* pPara
                = dynamic_cast<drawinglayer::primitive2d::TextHierarchyParagraphPrimitive2D*>(
                    rPrim.get());
            if (!pPara)
                continue;
            for (const auto& rLinePrim : pPara->getChildren())
            {
                auto* pLine
                    = dynamic_cast<drawinglayer::primitive2d::TextHierarchyLinePrimitive2D*>(
                        rLinePrim.get());
                if (!pLine)
                    continue;
                for (const auto& rTextPrim : pLine->getChildren())
                {
                    auto* pText
                        = dynamic_cast<drawinglayer::primitive2d::TextSimplePortionPrimitive2D*>(
                            rTextPrim.get());
                    if (!pText)
                        continue;
                    double fFrac = pText->getFillColorMaxAscentFraction();
                    if (fFrac > fMaxFraction)
                        fMaxFraction = fFrac;
                }
            }
        }
        return fMaxFraction;
    };

    // Fill color + compressed spacing: fraction must be positive and below 1.0.
    double fFrac60 = setupAndGetFraction(60, true);
    CPPUNIT_ASSERT_GREATER(0.0, fFrac60);
    CPPUNIT_ASSERT_LESS(1.0, fFrac60);

    // Fill color + normal spacing: no clamping needed, fraction stays at 0.
    double fFrac100 = setupAndGetFraction(100, true);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.0, fFrac100, 1e-10);

    // Compressed spacing but no fill color: fraction stays at 0 because
    // there is no background rectangle to clamp.
    double fFrac60NoFill = setupAndGetFraction(60, false);
    CPPUNIT_ASSERT_DOUBLES_EQUAL(0.0, fFrac60NoFill, 1e-10);
}
#endif

void Test::prepareBulletedParagraphs(Outliner& rOutliner)
{
    rOutliner.SetPaperSize(Size(10000, 5000));
    rOutliner.SetText(u"First\nSecond"_ustr, 0);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), rOutliner.GetParagraphCount());

    SvxNumRule aNumRule(SvxNumRuleFlags::BULLET_REL_SIZE, 1, false);
    SvxNumberFormat aFormat(SVX_NUM_CHAR_SPECIAL);
    aFormat.SetBulletChar(0x25CF);
    // A bullet drawn at 45 percent of the size of the text covers about a tenth of the
    // space kept for it.
    aFormat.SetBulletRelSize(45);
    vcl::Font aBulletFont(u"OpenSymbol"_ustr, Size(0, 100));
    aFormat.SetBulletFont(&aBulletFont);
    // The text starts 1200 twips from the left edge and the label takes the 900 twips
    // before it, so the label runs from 300 to 1200.
    aFormat.SetAbsLSpace(1200);
    aFormat.SetFirstLineOffset(-900);
    aNumRule.SetLevel(0, aFormat);

    SfxItemSet aAttribs(rOutliner.GetEmptyItemSet());
    aAttribs.Put(SvxNumBulletItem(std::move(aNumRule), EE_PARA_NUMBULLET));
    // The space above a paragraph pushes its first line down, and its bullet down with it.
    aAttribs.Put(SvxULSpaceItem(500, 0, EE_PARA_ULSPACE));
    for (sal_Int32 nPara = 0; nPara < 2; ++nPara)
    {
        rOutliner.SetDepth(nPara, 0);
        rOutliner.SetParaAttribs(nPara, aAttribs);
    }
}

tools::Long Test::firstLineMiddle(Outliner& rOutliner, sal_Int32 nPara)
{
    EditEngine& rEditEngine = rOutliner.GetEditEngine();
    const ParaPortion& rParaPortion = rEditEngine.GetParaPortions().getRef(nPara);
    return rEditEngine.GetDocPosTopLeft(nPara).Y() + rParaPortion.GetFirstLineOffset()
           + rEditEngine.GetParagraphInfos(nPara).nFirstLineHeight / 2;
}

void Test::testBulletHitAreaAroundTheBullet()
{
    Outliner aOutliner(mpItemPool.get(), OutlinerMode::OutlineObject);
    prepareBulletedParagraphs(aOutliner);

    // The second paragraph is the one that keeps space above itself.
    const EditEngine& rEditEngine = aOutliner.GetEditEngine();
    CPPUNIT_ASSERT_EQUAL(sal_Int32(500),
                         rEditEngine.GetParaPortions().getRef(1).GetFirstLineOffset());
    const tools::Long nMiddle = firstLineMiddle(aOutliner, 1);
    const tools::Long nLineHeight
        = aOutliner.GetEditEngine().GetParagraphInfos(1).nFirstLineHeight;
    const tools::Rectangle aBullet = aOutliner.GetBulletInfo(1).aBounds;

    // The bullet itself counts as the bullet.
    bool bBullet = false;
    CPPUNIT_ASSERT(aOutliner.IsTextPos(Point(aBullet.Center().X(), nMiddle), 0, &bBullet));
    CPPUNIT_ASSERT(bBullet);

    // So does the space next to it, up to a tenth of the line height away, over the whole
    // height of the line.
    bBullet = false;
    const tools::Long nLineTop = nMiddle - nLineHeight / 2 + 1;
    CPPUNIT_ASSERT(aOutliner.IsTextPos(Point(aBullet.Right() + nLineHeight / 20, nLineTop), 0,
                                       &bBullet));
    CPPUNIT_ASSERT(bBullet);

    // The space kept for the label further from the bullet belongs to the text, so a click
    // there puts the cursor in front of it.
    const tools::Long nGap = aBullet.Right() + nLineHeight / 5;
    CPPUNIT_ASSERT_LESS(tools::Long(1200), nGap);
    bBullet = true;
    aOutliner.IsTextPos(Point(nGap, nMiddle), 0, &bBullet);
    CPPUNIT_ASSERT(!bBullet);

    // The text itself is not the bullet either.
    bBullet = true;
    CPPUNIT_ASSERT(aOutliner.IsTextPos(Point(1300, nMiddle), 0, &bBullet));
    CPPUNIT_ASSERT(!bBullet);
}

void Test::testOutlinerRemoveTrailingParagraphs()
{
    Outliner aOutliner(mpItemPool.get(), OutlinerMode::OutlineObject);
    aOutliner.SetText(u"a\nb\nc"_ustr, 0);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), aOutliner.GetParagraphCount());

    // The last removal leaves no paragraph at the removed position.
    aOutliner.Remove(1, 2);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(1), aOutliner.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(u"a"_ustr, aOutliner.GetText(0));
}

void Test::testNumberStringJoinsCountingLevels()
{
    SvxNumRule aRule(SvxNumRuleFlags::NONE, 3, false);

    SvxNumberFormat aNumber(SVX_NUM_ARABIC);
    aNumber.SetIncludeUpperLevels(3);
    for (sal_uInt16 nLevel = 0; nLevel < 3; ++nLevel)
        aRule.SetLevel(nLevel, aNumber);

    SvxNodeNum aNum;
    aNum.SetLevel(2);
    aNum.GetLevelVal()[0] = 1;
    aNum.GetLevelVal()[1] = 2;
    aNum.GetLevelVal()[2] = 3;

    // A level that shows its parents reads as the whole chain of numbers.
    CPPUNIT_ASSERT_EQUAL(u"1.2.3"_ustr, aRule.MakeNumString(aNum));

    SvxNumberFormat aBullet(SVX_NUM_CHAR_SPECIAL);
    aBullet.SetBulletChar(0x2022);
    aRule.SetLevel(0, aBullet);

    // The outermost level draws a bullet, so the chain starts at the first level that counts.
    CPPUNIT_ASSERT_EQUAL(u"2.3"_ustr, aRule.MakeNumString(aNum));
}

void Test::prepareChainedNumbering(Outliner& rOutliner, const std::vector<sal_Int16>& rDepths)
{
    rOutliner.SetPaperSize(Size(10000, 5000));

    SvxNumRule aNumRule(SvxNumRuleFlags::NONE, 3, false);
    SvxNumberFormat aFormat(SVX_NUM_ARABIC);
    for (sal_uInt16 nLevel = 0; nLevel < 3; ++nLevel)
    {
        aFormat.SetIncludeUpperLevels(nLevel + 1);
        aNumRule.SetLevel(nLevel, aFormat);
    }

    SfxItemSet aAttribs(rOutliner.GetEmptyItemSet());
    aAttribs.Put(SvxNumBulletItem(std::move(aNumRule), EE_PARA_NUMBULLET));

    for (size_t nPara = 0; nPara < rDepths.size(); ++nPara)
    {
        rOutliner.SetDepth(nPara, rDepths[nPara]);
        rOutliner.SetParaAttribs(nPara, aAttribs);
    }
}

void Test::testOutlinerLabelShowsUpperLevels()
{
    Outliner aOutliner(mpItemPool.get(), OutlinerMode::OutlineObject);
    aOutliner.SetText(u"One\nOne one\nOne one one\nTwo\nTwo one"_ustr, 0);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(5), aOutliner.GetParagraphCount());
    prepareChainedNumbering(aOutliner, { 0, 1, 2, 0, 1 });

    // A level that shows the levels above it reads as the whole chain of numbers, and the
    // chain starts again under the next paragraph of the outermost level.
    const EditEngine& rEditEngine = aOutliner.GetEditEngine();
    CPPUNIT_ASSERT_EQUAL(u"1"_ustr, rEditEngine.GetBulletText(0));
    CPPUNIT_ASSERT_EQUAL(u"1.1"_ustr, rEditEngine.GetBulletText(1));
    CPPUNIT_ASSERT_EQUAL(u"1.1.1"_ustr, rEditEngine.GetBulletText(2));
    CPPUNIT_ASSERT_EQUAL(u"2"_ustr, rEditEngine.GetBulletText(3));
    CPPUNIT_ASSERT_EQUAL(u"2.1"_ustr, rEditEngine.GetBulletText(4));
}

void Test::testSiblingsOfOneLevelCountUpUnderTheirParent()
{
    Outliner aOutliner(mpItemPool.get(), OutlinerMode::OutlineObject);
    aOutliner.SetText(u"One\nOne one\nOne two\nOne three\nTwo\nTwo one"_ustr, 0);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(6), aOutliner.GetParagraphCount());
    prepareChainedNumbering(aOutliner, { 0, 1, 1, 1, 0, 1 });

    // Paragraphs of one level that share a parent count up, and each one keeps the number of
    // the parent in front of its own.
    const EditEngine& rEditEngine = aOutliner.GetEditEngine();
    CPPUNIT_ASSERT_EQUAL(u"1"_ustr, rEditEngine.GetBulletText(0));
    CPPUNIT_ASSERT_EQUAL(u"1.1"_ustr, rEditEngine.GetBulletText(1));
    CPPUNIT_ASSERT_EQUAL(u"1.2"_ustr, rEditEngine.GetBulletText(2));
    CPPUNIT_ASSERT_EQUAL(u"1.3"_ustr, rEditEngine.GetBulletText(3));
    CPPUNIT_ASSERT_EQUAL(u"2"_ustr, rEditEngine.GetBulletText(4));
    CPPUNIT_ASSERT_EQUAL(u"2.1"_ustr, rEditEngine.GetBulletText(5));
}

void Test::testASublevelWithNoParentStartsAtOne()
{
    Outliner aOutliner(mpItemPool.get(), OutlinerMode::OutlineObject);
    aOutliner.SetText(u"One one\nOne two"_ustr, 0);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aOutliner.GetParagraphCount());
    prepareChainedNumbering(aOutliner, { 1, 1 });

    // No paragraph of the level above stands in front of these two, and the level they show
    // there reads as the first item of that level.
    const EditEngine& rEditEngine = aOutliner.GetEditEngine();
    CPPUNIT_ASSERT_EQUAL(u"1.1"_ustr, rEditEngine.GetBulletText(0));
    CPPUNIT_ASSERT_EQUAL(u"1.2"_ustr, rEditEngine.GetBulletText(1));
}

void Test::testNewParagraphRenumbersTheSublevelsBelowIt()
{
    Outliner aOutliner(mpItemPool.get(), OutlinerMode::OutlineObject);
    ScopedVclPtrInstance<WorkWindow> xWindow(nullptr, WB_APP | WB_STDWORK);
    OutlinerView aView(aOutliner, xWindow.get());
    aOutliner.InsertView(&aView);
    comphelper::ScopeGuard aGuard([&aOutliner, &aView] { aOutliner.RemoveView(&aView); });
    aView.SetOutputArea(tools::Rectangle(Point(0, 0), Size(2000, 2000)));

    aOutliner.SetText(u"One\nOne one"_ustr, 0);
    prepareChainedNumbering(aOutliner, { 0, 1 });

    const EditEngine& rEditEngine = aOutliner.GetEditEngine();
    CPPUNIT_ASSERT_EQUAL(u"1.1"_ustr, rEditEngine.GetBulletText(1));

    // A second paragraph of the outermost level starts a chain of its own, and the paragraph
    // below it reads as part of that chain.
    aView.GetEditView().SetSelection(ESelection(0, 3));
    aView.PostKeyEvent(KeyEvent(0, vcl::KeyCode(KEY_RETURN)));
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), aOutliner.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(u"1"_ustr, rEditEngine.GetBulletText(0));
    CPPUNIT_ASSERT_EQUAL(u"2"_ustr, rEditEngine.GetBulletText(1));
    CPPUNIT_ASSERT_EQUAL(u"2.1"_ustr, rEditEngine.GetBulletText(2));
}

void Test::testRemovingAnItemRenumbersTheOnesAfterIt()
{
    Outliner aOutliner(mpItemPool.get(), OutlinerMode::OutlineObject);
    ScopedVclPtrInstance<WorkWindow> xWindow(nullptr, WB_APP | WB_STDWORK);
    OutlinerView aView(aOutliner, xWindow.get());
    aOutliner.InsertView(&aView);
    comphelper::ScopeGuard aGuard([&aOutliner, &aView] { aOutliner.RemoveView(&aView); });
    aView.SetOutputArea(tools::Rectangle(Point(0, 0), Size(2000, 2000)));

    aOutliner.SetText(u"One\nOne one\nOne two"_ustr, 0);
    prepareChainedNumbering(aOutliner, { 0, 1, 1 });

    const EditEngine& rEditEngine = aOutliner.GetEditEngine();
    CPPUNIT_ASSERT_EQUAL(u"1.2"_ustr, rEditEngine.GetBulletText(2));

    // Taking the first child away moves the one below it up into its number.
    aOutliner.Remove(1, 1);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aOutliner.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(u"1"_ustr, rEditEngine.GetBulletText(0));
    CPPUNIT_ASSERT_EQUAL(u"1.1"_ustr, rEditEngine.GetBulletText(1));
}

void Test::testMovingAnItemToAnotherLevelRenumbersIt()
{
    Outliner aOutliner(mpItemPool.get(), OutlinerMode::OutlineObject);
    ScopedVclPtrInstance<WorkWindow> xWindow(nullptr, WB_APP | WB_STDWORK);
    OutlinerView aView(aOutliner, xWindow.get());
    aOutliner.InsertView(&aView);
    comphelper::ScopeGuard aGuard([&aOutliner, &aView] { aOutliner.RemoveView(&aView); });
    aView.SetOutputArea(tools::Rectangle(Point(0, 0), Size(2000, 2000)));

    aOutliner.SetText(u"One\nOne one\nTwo"_ustr, 0);
    prepareChainedNumbering(aOutliner, { 0, 1, 0 });

    const EditEngine& rEditEngine = aOutliner.GetEditEngine();
    CPPUNIT_ASSERT_EQUAL(u"2"_ustr, rEditEngine.GetBulletText(2));

    // Pushing the last paragraph in one level makes it the second child of the first one.
    aView.GetEditView().SetSelection(ESelection(2, 0));
    aView.Indent(1);
    CPPUNIT_ASSERT_EQUAL(u"1"_ustr, rEditEngine.GetBulletText(0));
    CPPUNIT_ASSERT_EQUAL(u"1.1"_ustr, rEditEngine.GetBulletText(1));
    CPPUNIT_ASSERT_EQUAL(u"1.2"_ustr, rEditEngine.GetBulletText(2));

    // Pulling it back out makes it the second paragraph of the outermost level again.
    aView.Indent(-1);
    CPPUNIT_ASSERT_EQUAL(u"2"_ustr, rEditEngine.GetBulletText(2));
}

void Test::testOutlinerAddTextNumbering()
{
    Outliner aSource(mpItemPool.get(), OutlinerMode::OutlineObject);
    aSource.SetText(u"x\ny"_ustr, 0);
    aSource.SetNumberingStartValue(1, 5);
    std::optional<OutlinerParaObject> oParaObj = aSource.CreateParaObject();
    CPPUNIT_ASSERT(oParaObj);

    Outliner aOutliner(mpItemPool.get(), OutlinerMode::OutlineObject);
    aOutliner.SetText(u"a"_ustr, 0);
    aOutliner.AddText(*oParaObj);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), aOutliner.GetParagraphCount());

    // The start value belongs to the appended "y", not to the paragraph at its source index.
    CPPUNIT_ASSERT_EQUAL(sal_Int16(-1), aOutliner.GetNumberingStartValue(1));
    CPPUNIT_ASSERT_EQUAL(sal_Int16(5), aOutliner.GetNumberingStartValue(2));
}

void Test::testOutlinerLastParagraphIsChild()
{
    Outliner aOutliner(mpItemPool.get(), OutlinerMode::OutlineObject);
    aOutliner.SetText(u"a\nb\nc"_ustr, 0);
    aOutliner.SetDepth(0, 0);
    aOutliner.SetDepth(1, 0);
    aOutliner.SetDepth(2, 1);

    // "c", the last paragraph, is a child of "b".
    CPPUNIT_ASSERT(aOutliner.HasChildren(1));
    CPPUNIT_ASSERT(aOutliner.IsExpanded(1));
    CPPUNIT_ASSERT(!aOutliner.HasChildren(0));
}

void Test::testOutlinerUndoParaFlag()
{
    Outliner aOutliner(mpItemPool.get(), OutlinerMode::OutlineView);
    ScopedVclPtrInstance<WorkWindow> xWindow(nullptr, WB_APP | WB_STDWORK);
    OutlinerView aView(aOutliner, xWindow.get());
    aOutliner.InsertView(&aView);
    comphelper::ScopeGuard aGuard([&aOutliner, &aView] { aOutliner.RemoveView(&aView); });
    aOutliner.SetText(u"a"_ustr, 0);
    aOutliner.EnableUndo(true);

    aOutliner.SetParaFlag(0, ParaFlag::ISPAGE);
    CPPUNIT_ASSERT(aOutliner.GetEditEngine().HasParaFlag(0, ParaFlag::ISPAGE));

    // Undo clears the flag again.
    CPPUNIT_ASSERT(aOutliner.GetUndoManager().Undo());
    CPPUNIT_ASSERT(!aOutliner.GetEditEngine().HasParaFlag(0, ParaFlag::ISPAGE));
}

void Test::testOutlinerReadDepth()
{
    Outliner aOutliner(mpItemPool.get(), OutlinerMode::OutlineView);
    SvMemoryStream aStream;
    aStream.WriteOString("a\n\tb");
    aStream.Seek(0);
    aOutliner.Read(aStream, OUString(), EETextFormat::Text);
    // The text is read into the empty paragraph in front, which stays.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), aOutliner.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(u"a"_ustr, aOutliner.GetText(0));
    CPPUNIT_ASSERT_EQUAL(u"b"_ustr, aOutliner.GetText(1));

    // Each paragraph takes the depth of its outline level, not the depth set before reading.
    CPPUNIT_ASSERT_EQUAL(sal_Int16(-1), aOutliner.GetDepth(0));
    CPPUNIT_ASSERT_EQUAL(sal_Int16(-1), aOutliner.GetDepth(1));
}

/*
 * A character typed over a selection through an input method, which is how a browser client sends
 * every keystroke, has to cost one undo step, as a key press does. The text that was selected is
 * taken away as part of that input rather than as a step of its own.
 */
void Test::testExtTextInputOverSelectionIsOneUndoStep()
{
    EditEngine aEditEngine(mpItemPool.get());
    aEditEngine.EnableUndo(true);
    aEditEngine.SetText(u"Hello"_ustr);

    // The view needs a window of its own: setting a selection draws it, and drawing goes through
    // the output device of that window.
    ScopedVclPtrInstance<WorkWindow> xWindow(nullptr, WB_APP | WB_STDWORK);
    EditView aEditView(aEditEngine, xWindow.get());
    aEditEngine.InsertView(&aEditView);
    aEditView.SetOutputArea(tools::Rectangle(Point(0, 0), Size(2000, 2000)));
    aEditView.SetSelection(ESelection(0, 0, 0, 5));

    CommandEvent aStart(Point(), CommandEventId::StartExtTextInput, false);
    aEditView.Command(aStart);

    CommandExtTextInputData aInputData(u"X"_ustr, nullptr, 1, 0, false);
    CommandEvent aInput(Point(), CommandEventId::ExtTextInput, false, &aInputData);
    aEditView.Command(aInput);

    CommandEvent aEnd(Point(), CommandEventId::EndExtTextInput, false);
    aEditView.Command(aEnd);

    CPPUNIT_ASSERT_EQUAL(u"X"_ustr, aEditEngine.GetText());

    aEditEngine.GetUndoManager().Undo();
    CPPUNIT_ASSERT_EQUAL(u"Hello"_ustr, aEditEngine.GetText());

    aEditEngine.RemoveView(&aEditView);
}

/*
 * A key press has to cope with a selection in a paragraph that is gone, as Impress saw it on Enter:
 * the paragraphs were merged without the view being told, and the key read the deleted paragraph.
 */
void Test::testKeyInDeletedParagraph()
{
    // Given a view that selects text in the second paragraph:
    EditEngine aEditEngine(mpItemPool.get());
    aEditEngine.SetText(u"Hello\nworld"_ustr);
    ScopedVclPtrInstance<WorkWindow> xWindow(nullptr, WB_APP | WB_STDWORK);
    EditView aEditView(aEditEngine, xWindow.get());
    aEditEngine.InsertView(&aEditView);
    aEditView.SetOutputArea(tools::Rectangle(Point(0, 0), Size(2000, 2000)));
    aEditView.SetSelection(ESelection(1, 1, 1, 4));

    // When the two paragraphs are merged without the view being told, and Enter is pressed:
    EditDoc& rDoc = aEditEngine.GetEditDoc();
    aEditEngine.ConnectParagraphs(&rDoc.GetObject(0), &rDoc.GetObject(1), /*bBackward=*/false);
    aEditView.PostKeyEvent(KeyEvent(0, vcl::KeyCode(KEY_RETURN)));

    // Then make sure the key went to a position that is in the text:
    // Without the accompanying fix in place, this test would have failed, the key worked with the
    // selection in the deleted paragraph.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aEditEngine.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(u"Helloworld"_ustr, aEditEngine.GetText(0));
    CPPUNIT_ASSERT_EQUAL(u""_ustr, aEditEngine.GetText(1));

    aEditEngine.RemoveView(&aEditView);
}

/*
 * The same in an outliner view, as a text shape in Impress has: the outliner reads the selection
 * before the key reaches the edit engine.
 */
void Test::testOutlinerKeyInDeletedParagraph()
{
    // Given an outliner view that selects text in the second paragraph:
    Outliner aOutliner(mpItemPool.get(), OutlinerMode::TextObject);
    ScopedVclPtrInstance<WorkWindow> xWindow(nullptr, WB_APP | WB_STDWORK);
    OutlinerView aView(aOutliner, xWindow.get());
    aOutliner.InsertView(&aView);
    comphelper::ScopeGuard aGuard([&aOutliner, &aView] { aOutliner.RemoveView(&aView); });
    aView.SetOutputArea(tools::Rectangle(Point(0, 0), Size(2000, 2000)));
    aOutliner.SetText(u"Hello\nworld"_ustr, 0);
    CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aOutliner.GetParagraphCount());
    aView.GetEditView().SetSelection(ESelection(1, 1, 1, 4));

    // When the two paragraphs are merged without the view being told, and Enter is pressed:
    EditEngine& rEditEngine = aOutliner.GetEditEngine();
    EditDoc& rDoc = rEditEngine.GetEditDoc();
    rEditEngine.ConnectParagraphs(&rDoc.GetObject(0), &rDoc.GetObject(1), /*bBackward=*/false);
    aView.PostKeyEvent(KeyEvent(0, vcl::KeyCode(KEY_RETURN)));

    // Then make sure the key went to a position that is in the text:
    // Without the accompanying fix in place, this test would have failed, the outliner looked up
    // the flags of the deleted paragraph.
    CPPUNIT_ASSERT_EQUAL(u"Helloworld"_ustr, rEditEngine.GetText(0));
}

/*
 * With font independent line spacing, part of the height a line gains from its line spacing sits
 * below the text. The cursor covers the text, so it reaches as far below the baseline at double
 * spacing as at single spacing.
 */
void Test::testCursorReachesTheSameDepthBelowTheBaseline()
{
    EditEngine aEditEngine(mpItemPool.get());
    aEditEngine.SetFixedCellHeight(true);
    aEditEngine.SetText(u"Line"_ustr);

    ScopedVclPtrInstance<WorkWindow> xWindow(nullptr, WB_APP | WB_STDWORK);
    EditView aEditView(aEditEngine, xWindow.get());
    aEditEngine.InsertView(&aEditView);
    aEditView.SetOutputArea(tools::Rectangle(Point(0, 0), Size(10000, 10000)));

    auto depthBelowBaseline = [&](sal_uInt16 nSpace) {
        SfxItemSet aSet(aEditEngine.GetEmptyItemSet());
        SvxLineSpacingItem aLineSpacing(LINE_SPACE_DEFAULT_HEIGHT, EE_PARA_SBL);
        aLineSpacing.SetPropLineSpace(nSpace);
        aSet.Put(aLineSpacing);
        aSet.Put(SvxFontHeightItem(706, 100, EE_CHAR_FONTHEIGHT));
        aEditEngine.QuickSetAttribs(aSet, ESelection(0, 0, 0, 4));

        aEditView.SetSelection(ESelection(0, 4, 0, 4));
        const tools::Rectangle aCursor = aEditView.GetEditCursor();
        return aCursor.Bottom() - tools::Long(aEditEngine.GetParagraphInfos(0).nFirstLineMaxAscent);
    };

    const tools::Long nSingle = depthBelowBaseline(100);
    CPPUNIT_ASSERT_GREATER(tools::Long(0), nSingle);
    CPPUNIT_ASSERT_EQUAL(nSingle, depthBelowBaseline(200));

    aEditEngine.RemoveView(&aEditView);
}

// The cursor after the fourth character of the first paragraph, in a view whose output area is
// nOutputHeight high.
tools::Rectangle cursorAfterFourCharacters(EditEngine& rEditEngine, tools::Long nOutputHeight)
{
    ScopedVclPtrInstance<WorkWindow> xWindow(nullptr, WB_APP | WB_STDWORK);
    EditView aEditView(rEditEngine, xWindow.get());
    rEditEngine.InsertView(&aEditView);
    aEditView.SetOutputArea(tools::Rectangle(Point(0, 0), Size(10000, nOutputHeight)));
    aEditView.SetSelection(ESelection(0, 4, 0, 4));
    const tools::Rectangle aCursor = aEditView.GetEditCursor();
    rEditEngine.RemoveView(&aEditView);
    return aCursor;
}

// The attributes of a line spacing of 70%, at a font height that makes the text taller than its
// line.
SfxItemSet textTallerThanItsLine(EditEngine& rEditEngine)
{
    SfxItemSet aSet(rEditEngine.GetEmptyItemSet());
    SvxLineSpacingItem aLineSpacing(LINE_SPACE_DEFAULT_HEIGHT, EE_PARA_SBL);
    aLineSpacing.SetPropLineSpace(70);
    aSet.Put(aLineSpacing);
    aSet.Put(SvxFontHeightItem(706, 100, EE_CHAR_FONTHEIGHT));
    return aSet;
}

/*
 * At single line spacing, a cursor in an output area shorter than its line keeps its top and is
 * shortened at its bottom.
 */
void Test::testCursorTallerThanTheOutputAreaKeepsItsTop()
{
    EditEngine aEditEngine(mpItemPool.get());
    aEditEngine.SetText(u"Line"_ustr);

    const tools::Rectangle aCursor = cursorAfterFourCharacters(aEditEngine, 10000);
    const tools::Long nShortHeight = aCursor.GetHeight() / 2;
    CPPUNIT_ASSERT(nShortHeight > 0);

    const tools::Rectangle aShortCursor = cursorAfterFourCharacters(aEditEngine, nShortHeight);
    CPPUNIT_ASSERT_EQUAL(aCursor.Top(), aShortCursor.Top());
    CPPUNIT_ASSERT_EQUAL(nShortHeight, aShortCursor.GetHeight());
}

/*
 * At a line spacing below 100%, the text is taller than its line. In an output area as tall as that
 * line, the cursor keeps its bottom and is shortened at its top.
 */
void Test::testCursorTallerThanTheOutputAreaKeepsItsBottom()
{
    EditEngine aEditEngine(mpItemPool.get());
    aEditEngine.SetText(u"Line"_ustr);

    const SfxItemSet aSet(textTallerThanItsLine(aEditEngine));
    aEditEngine.QuickSetAttribs(aSet, ESelection(0, 0, 0, 4));

    const tools::Rectangle aCursor = cursorAfterFourCharacters(aEditEngine, 10000);
    const tools::Long nTextHeight = aEditEngine.GetTextHeight();
    CPPUNIT_ASSERT_LESS(aCursor.GetHeight(), nTextHeight);

    const tools::Rectangle aShortCursor = cursorAfterFourCharacters(aEditEngine, nTextHeight);
    CPPUNIT_ASSERT_EQUAL(aCursor.Bottom(), aShortCursor.Bottom());
    CPPUNIT_ASSERT_EQUAL(nTextHeight, aShortCursor.GetHeight());
}

/*
 * The first character typed into an empty first line gives it the line that the empty line named.
 */
void Test::testEmptyLineNamesTheLineItGetsWithText()
{
    EditEngine aEditEngine(mpItemPool.get());
    aEditEngine.SetPaperSize(Size(10000, 10000));

    const SfxItemSet aSet(textTallerThanItsLine(aEditEngine));
    aEditEngine.SetParaAttribs(0, aSet);

    const tools::Rectangle aClip(Point(0, 0), Size(0x7FFFFFFF, 0x7FFFFFFF));
    FirstLineCollector aEmpty;
    aEditEngine.StripPortions(aEmpty, aClip);
    CPPUNIT_ASSERT(aEmpty.moHeight);
    CPPUNIT_ASSERT(aEmpty.moLineWithText);
    CPPUNIT_ASSERT(aEmpty.moLineWithText->mnHeight != *aEmpty.moHeight);

    aEditEngine.QuickInsertText(u"x"_ustr, ESelection(0, 0, 0, 0));
    FirstLineCollector aTyped;
    aEditEngine.StripPortions(aTyped, aClip);
    CPPUNIT_ASSERT(aTyped.moHeight);
    CPPUNIT_ASSERT_EQUAL(aEmpty.moLineWithText->mnHeight, *aTyped.moHeight);
    CPPUNIT_ASSERT_EQUAL(aEmpty.moLineWithText->mnAscent, aTyped.mnAscent);
    CPPUNIT_ASSERT_EQUAL(aEmpty.moLineWithText->mnCaretTop, aTyped.mnCaretTop);
    CPPUNIT_ASSERT_EQUAL(aEmpty.moLineWithText->mnCaretHeight, aTyped.mnCaretHeight);
    CPPUNIT_ASSERT(!aTyped.moLineWithText);
}

/*
 * The space that a paragraph names for a paragraph break is the space that the layout puts between
 * two paragraphs with its attributes: the larger of the space below and the space above, or their
 * sum where the text adds the two up.
 */
void Test::testParagraphBreakSpaceIsTheSpaceBetweenParagraphs()
{
    struct Spacing
    {
        sal_uInt16 mnUpper;
        sal_uInt16 mnLower;
        bool mbSummation;
        sal_Int32 mnBetween;
    };
    for (const Spacing& rSpacing :
         { Spacing{ 300, 500, false, 500 }, Spacing{ 500, 300, false, 500 },
           Spacing{ 300, 500, true, 800 } })
    {
        EditEngine aEditEngine(mpItemPool.get());
        if (rSpacing.mbSummation)
            aEditEngine.SetControlWord(aEditEngine.GetControlWord()
                                       | EEControlBits::ULSPACESUMMATION);
        aEditEngine.SetPaperSize(Size(10000, 10000));
        aEditEngine.SetText(u"One\nTwo"_ustr);
        CPPUNIT_ASSERT_EQUAL(sal_Int32(2), aEditEngine.GetParagraphCount());

        SfxItemSet aSet(aEditEngine.GetEmptyItemSet());
        aSet.Put(SvxULSpaceItem(rSpacing.mnUpper, rSpacing.mnLower, EE_PARA_ULSPACE));
        aEditEngine.SetParaAttribs(0, aSet);
        aEditEngine.SetParaAttribs(1, aSet);

        // The first paragraph is one line at the top of the text.
        const tools::Long nUpperBottom = aEditEngine.GetParagraphInfos(0).nFirstLineHeight;
        const tools::Long nLowerTop
            = aEditEngine.GetDocPosTopLeft(1).Y()
              + aEditEngine.GetParaPortions().getRef(1).GetFirstLineOffset();
        CPPUNIT_ASSERT_EQUAL(tools::Long(rSpacing.mnBetween), nLowerTop - nUpperBottom);

        CPPUNIT_ASSERT_EQUAL(rSpacing.mnBetween, aEditEngine.GetParagraphBreakSpace(0));
    }
}

/*
 * Fitted text leaves the space below its last line out of the text height. In a single column,
 * that must not put the last line into a column of its own: a point on that line found no line at
 * all, and a click there left the view with a selection in no paragraph.
 */
void Test::testPositionInTheOnlyLineOfFittedText()
{
    EditEngine aEditEngine(mpItemPool.get());
    aEditEngine.SetFixedCellHeight(true);
    aEditEngine.setTextFitting(EETextFitting::Body);
    aEditEngine.SetPaperSize(Size(10000, 10000));
    aEditEngine.SetText(u"A x B x C x 0 x E = 0"_ustr);

    SfxItemSet aSet(aEditEngine.GetEmptyItemSet());
    SvxLineSpacingItem aLineSpacing(LINE_SPACE_DEFAULT_HEIGHT, EE_PARA_SBL);
    aLineSpacing.SetPropLineSpace(150);
    aSet.Put(aLineSpacing);
    aEditEngine.QuickSetAttribs(aSet, ESelection(0, 0, 0, 21));
    aEditEngine.QuickFormatDoc();

    // The text height leaves out part of the line.
    const tools::Long nTextHeight = aEditEngine.GetTextHeight();
    CPPUNIT_ASSERT_LESS(tools::Long(aEditEngine.GetLineHeight(0)), nTextHeight);

    // Without the fix in place, this was EPaM::NotFound().
    const EPaM aPos = aEditEngine.FindDocPosition(Point(0, nTextHeight / 2));
    CPPUNIT_ASSERT_EQUAL(EPaM(0, 0), aPos);
}

CPPUNIT_TEST_SUITE_REGISTRATION(Test);
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
