/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <test/bootstrapfixture.hxx>

#include <editeng/adjustitem.hxx>
#include <editeng/colritem.hxx>
#include <editeng/editdata.hxx>
#include <editeng/editeng.hxx>
#include <editeng/eeitem.hxx>
#include <editeng/flditem.hxx>
#include <editeng/lrspitem.hxx>
#include <editeng/numitem.hxx>
#include <editeng/postitem.hxx>
#include <editeng/wghtitem.hxx>
#include <sfx2/app.hxx>
#include <svl/intitem.hxx>
#include <svl/itemset.hxx>
#include <svl/style.hxx>
#include <tools/stream.hxx>

#include <editdoc.hxx>

using namespace ::cpo;

namespace
{
/// Covers editeng/source/rtf/ fixes.
class RtfTest : public test::BootstrapFixture
{
public:
    RtfTest() {}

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

protected:
    rtl::Reference<EditEngineItemPool> mpItemPool;
};

CPPUNIT_TEST_FIXTURE(RtfTest, testImportILVL)
{
    // Given an empty editeng document:
    EditEngine aEditEngine(mpItemPool.get());

    // When importing an RTF with two paragraphs at outline level 1 and 2:
    OString aRtf("{\\rtf1\\ansi\\pard\\ilvl1 a\\par\\pard\\ilvl2 b\\par}"_ostr);
    SvMemoryStream aStream(const_cast<char*>(aRtf.getStr()), aRtf.getLength(), StreamMode::READ);
    aEditEngine.Read(aStream, u""_ustr, EETextFormat::Rtf);

    // Then make sure the outline level reaches the paragraph attributes:
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : -1
    // i.e. the paragraph's bullet was lost.
    CPPUNIT_ASSERT_EQUAL(sal_Int16(1),
                         aEditEngine.GetParaAttribs(0).Get(EE_PARA_OUTLLEVEL).GetValue());
    CPPUNIT_ASSERT_EQUAL(sal_Int16(2),
                         aEditEngine.GetParaAttribs(1).Get(EE_PARA_OUTLLEVEL).GetValue());
}

CPPUNIT_TEST_FIXTURE(RtfTest, testImportLEVELNFC)
{
    // Given an empty editeng document:
    EditEngine aEditEngine(mpItemPool.get());

    // When importing an RTF where \listtable declares arabic numbering at
    // level 0 and upper-letter at level 1, and two paragraphs use \ls1 at
    // \ilvl0 and \ilvl1 (with text wrapped in a {...} group, like Writer
    // writes it):
    SvFileStream aStream(m_directories.getURLFromSrc(u"/editeng/qa/rtf/data/levelnfc.rtf"),
                         StreamMode::READ);
    aEditEngine.Read(aStream, u""_ustr, EETextFormat::Rtf);

    // Then make sure both paragraphs get their own numbering type, not the
    // default bullet:
    const SvxNumberFormat* pFmt0
        = aEditEngine.GetParaAttribs(0).Get(EE_PARA_NUMBULLET).GetNumRule().Get(0);
    CPPUNIT_ASSERT(pFmt0);
    CPPUNIT_ASSERT_EQUAL(SVX_NUM_ARABIC, pFmt0->GetNumberingType());
    // Without the accompanying fix in place, this would have failed, as the
    // \ilvl token lives in the paragraph's group, not in the run group that
    // was on top of the attribute stack at InsertText() time, so nLevel stayed
    // at 0 and the sub-item got no marker instead of an upper-letter one.
    const SvxNumberFormat* pFmt1
        = aEditEngine.GetParaAttribs(1).Get(EE_PARA_NUMBULLET).GetNumRule().Get(1);
    CPPUNIT_ASSERT(pFmt1);
    CPPUNIT_ASSERT_EQUAL(SVX_NUM_CHARS_UPPER_LETTER, pFmt1->GetNumberingType());
    // And the bullet paragraph that follows must not inherit the arabic rule
    // we put on the previous paragraph's node: without the accompanying fix,
    // InsertParaBreak copies our hard EE_PARA_NUMBULLET forward, and a bullet
    // list that follows a numbered one would be rendered with numbers.
    const SvxNumberFormat* pFmt2
        = aEditEngine.GetParaAttribs(2).Get(EE_PARA_NUMBULLET).GetNumRule().Get(0);
    CPPUNIT_ASSERT(!pFmt2 || pFmt2->GetNumberingType() != SVX_NUM_ARABIC);
}

CPPUNIT_TEST_FIXTURE(RtfTest, testImportMergedPaste)
{
    // Given an empty editeng document in merged-paste mode:
    EditEngine aEditEngine(mpItemPool.get());
    aEditEngine.SetInMergedPaste(true);

    // When importing an RTF with a bold, red run:
    SvFileStream aStream(m_directories.getURLFromSrc(u"/editeng/qa/rtf/data/merged-paste.rtf"),
                         StreamMode::READ);
    aEditEngine.Read(aStream, u""_ustr, EETextFormat::Rtf);

    // Then make sure bold survives but the red color is dropped, so the
    // destination paragraph's own color is used:
    SfxItemSet aAttribs = aEditEngine.GetAttribs(0, 0, 4);
    const SvxWeightItem* pWeight = aAttribs.GetItemIfSet(EE_CHAR_WEIGHT);
    CPPUNIT_ASSERT(pWeight);
    CPPUNIT_ASSERT_EQUAL(WEIGHT_BOLD, pWeight->GetWeight());
    // Without the accompanying fix in place, this test would have failed, the
    // red color was kept.
    CPPUNIT_ASSERT(!aAttribs.GetItemIfSet(EE_CHAR_COLOR));
}

CPPUNIT_TEST_FIXTURE(RtfTest, testMergedPasteParaProps)
{
    // Given an empty editeng document in merged-paste mode:
    EditEngine aEditEngine(mpItemPool.get());
    aEditEngine.SetInMergedPaste(true);

    // When importing an RTF with a center-aligned, bold paragraph:
    SvFileStream aStream(
        m_directories.getURLFromSrc(u"/editeng/qa/rtf/data/merged-paste-para.rtf"),
        StreamMode::READ);
    aEditEngine.Read(aStream, u""_ustr, EETextFormat::Rtf);

    // Then make sure bold survives but the paragraph alignment is dropped, so
    // the destination paragraph's own alignment is used:
    SfxItemSet aAttribs = aEditEngine.GetAttribs(0, 0, 4);
    const SvxWeightItem* pWeight = aAttribs.GetItemIfSet(EE_CHAR_WEIGHT);
    CPPUNIT_ASSERT(pWeight);
    CPPUNIT_ASSERT_EQUAL(WEIGHT_BOLD, pWeight->GetWeight());
    const SfxItemSet& rParaAttribs = aEditEngine.GetParaAttribs(0);
    // Without the accompanying fix in place, this test would have failed, the
    // center alignment was kept.
    CPPUNIT_ASSERT(!rParaAttribs.GetItemIfSet(EE_PARA_JUST));
}

CPPUNIT_TEST_FIXTURE(RtfTest, testMergedPasteParaBullet)
{
    // Given an editeng document whose destination paragraph is at bullet
    // depth 0, switched to merged-paste mode with that paragraph's attribs
    // captured as the paste-position snapshot:
    EditEngine aEditEngine(mpItemPool.get());
    auto pDestAttrs = std::make_shared<SfxItemSet>(aEditEngine.GetEmptyItemSet());
    pDestAttrs->Put(SfxInt16Item(EE_PARA_OUTLLEVEL, 0));
    aEditEngine.SetParaAttribs(0, *pDestAttrs);
    aEditEngine.SetInMergedPaste(true);
    aEditEngine.SetMergedPasteDestParaAttrs(pDestAttrs);

    // When importing an RTF with three plain paragraphs, each introduced by a
    // \pard that would carry the source's "no outline level" over:
    SvFileStream aStream(
        m_directories.getURLFromSrc(u"/editeng/qa/rtf/data/merged-paste-para-bullet.rtf"),
        StreamMode::READ);
    aEditEngine.Read(aStream, u""_ustr, EETextFormat::Rtf);

    // Then make sure every resulting paragraph has the destination's bullet
    // depth, not the source's lack of one.
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), aEditEngine.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(sal_Int16(0),
                         aEditEngine.GetParaAttribs(0).Get(EE_PARA_OUTLLEVEL).GetValue());
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 0
    // - Actual  : -1
    // i.e. the second paragraph wasn't a bullet.
    CPPUNIT_ASSERT_EQUAL(sal_Int16(0),
                         aEditEngine.GetParaAttribs(1).Get(EE_PARA_OUTLLEVEL).GetValue());
    CPPUNIT_ASSERT_EQUAL(sal_Int16(0),
                         aEditEngine.GetParaAttribs(2).Get(EE_PARA_OUTLLEVEL).GetValue());
}

CPPUNIT_TEST_FIXTURE(RtfTest, testMergedPasteParaNestedBullet)
{
    // Given an editeng document whose destination paragraph is at bullet
    // depth 0, switched to merged-paste mode:
    EditEngine aEditEngine(mpItemPool.get());
    auto pDestAttrs = std::make_shared<SfxItemSet>(aEditEngine.GetEmptyItemSet());
    pDestAttrs->Put(SfxInt16Item(EE_PARA_OUTLLEVEL, 0));
    aEditEngine.SetParaAttribs(0, *pDestAttrs);
    aEditEngine.SetInMergedPaste(true);
    aEditEngine.SetMergedPasteDestParaAttrs(pDestAttrs);

    // When importing an RTF with three paragraphs at outline levels 0, 1 and 2:
    SvFileStream aStream(
        m_directories.getURLFromSrc(u"/editeng/qa/rtf/data/merged-paste-para-nested-bullet.rtf"),
        StreamMode::READ);
    aEditEngine.Read(aStream, u""_ustr, EETextFormat::Rtf);

    // Then make sure the levels reach the destination shifted by the paste
    // position's level 0, i.e. unchanged:
    CPPUNIT_ASSERT_EQUAL(sal_Int32(3), aEditEngine.GetParagraphCount());
    CPPUNIT_ASSERT_EQUAL(sal_Int16(0),
                         aEditEngine.GetParaAttribs(0).Get(EE_PARA_OUTLLEVEL).GetValue());
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 0
    // i.e. the middle paragraph's level was the same as the first paragraph's level.
    CPPUNIT_ASSERT_EQUAL(sal_Int16(1),
                         aEditEngine.GetParaAttribs(1).Get(EE_PARA_OUTLLEVEL).GetValue());
    CPPUNIT_ASSERT_EQUAL(sal_Int16(2),
                         aEditEngine.GetParaAttribs(2).Get(EE_PARA_OUTLLEVEL).GetValue());
}

CPPUNIT_TEST_FIXTURE(RtfTest, testMergedPasteParaReshiftDestLevel1)
{
    // Given an editeng document whose destination paragraph is at outline
    // level 1, switched to merged-paste mode:
    EditEngine aEditEngine(mpItemPool.get());
    auto pDestAttrs = std::make_shared<SfxItemSet>(aEditEngine.GetEmptyItemSet());
    pDestAttrs->Put(SfxInt16Item(EE_PARA_OUTLLEVEL, 1));
    aEditEngine.SetParaAttribs(0, *pDestAttrs);
    aEditEngine.SetInMergedPaste(true);
    aEditEngine.SetMergedPasteDestParaAttrs(pDestAttrs);

    // When the HTML/markdown parser does its ImpSetAttribs-style round-trip
    // twice over the destination paragraph (each call merges the node's
    // current attribs with new items and hands the merged set back to
    // SetParaAttribs):
    for (int i = 0; i < 2; ++i)
    {
        SfxItemSet aItems(aEditEngine.GetParaAttribs(0));
        aEditEngine.SetParaAttribs(0, aItems);
    }

    // Then the outline level must not drift past the destination's level.
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 3
    // i.e. each round-trip reshifted the already-shifted value, so the level
    // climbed by 1 on every pass.
    CPPUNIT_ASSERT_EQUAL(sal_Int16(1),
                         aEditEngine.GetParaAttribs(0).Get(EE_PARA_OUTLLEVEL).GetValue());
}

CPPUNIT_TEST_FIXTURE(RtfTest, testMergedPasteParaStyle)
{
    // Given an editeng document with an empty paragraph-style pool, in merged-paste mode:
    EditEngine aEditEngine(mpItemPool.get());
    rtl::Reference<SfxStyleSheetPool> xStyles(new SfxStyleSheetPool(*mpItemPool));
    aEditEngine.SetStyleSheetPool(xStyles.get());
    aEditEngine.SetInMergedPaste(true);

    // When importing an RTF that applies MyStyle (italic, left/first-line indent) to the paragraph,
    // with a bold character run and an italic-off character run inside it:
    SvFileStream aStream(
            m_directories.getURLFromSrc(u"/editeng/qa/rtf/data/merged-paste-para-style.rtf"),
            StreamMode::READ);
    aEditEngine.Read(aStream, u""_ustr, EETextFormat::Rtf);

    // Then make sure the source style and the left/right margin are lost, but the italic-from-style
    // and the direct bold is kept:
    // Without the accompanying fix in place, this test would have failed, MyStyle was not converted
    // to direct formatting and the left margin of the paragraph was inconsistent.
    CPPUNIT_ASSERT(!aEditEngine.GetStyleSheet(0));
    SfxItemSet aAttribs = aEditEngine.GetAttribs(0, 1, 2);
    const SvxPostureItem* pPosture = aAttribs.GetItemIfSet(EE_CHAR_ITALIC);
    CPPUNIT_ASSERT(pPosture);
    CPPUNIT_ASSERT_EQUAL(ITALIC_NORMAL, pPosture->GetPosture());
    const SvxWeightItem* pWeight = aAttribs.GetItemIfSet(EE_CHAR_WEIGHT);
    CPPUNIT_ASSERT(pWeight);
    CPPUNIT_ASSERT_EQUAL(WEIGHT_BOLD, pWeight->GetWeight());
    const SfxItemSet& rParaAttribs = aEditEngine.GetParaAttribs(0);
    CPPUNIT_ASSERT(!rParaAttribs.GetItemIfSet(EE_PARA_LRSPACE));
    // Also make sure that where both the style and the direct formatting carry the same char property,
    // the direct formatting wins: the style sets italic on, the third character's run turns it off.
    SfxItemSet aAttribs2 = aEditEngine.GetAttribs(0, 2, 3);
    pPosture = aAttribs2.GetItemIfSet(EE_CHAR_ITALIC);
    CPPUNIT_ASSERT(pPosture);
    CPPUNIT_ASSERT_EQUAL(ITALIC_NONE, pPosture->GetPosture());
}

CPPUNIT_TEST_FIXTURE(RtfTest, testMergedPasteHyperlink)
{
    // Given an empty editeng document in merged-paste mode:
    EditEngine aEditEngine(mpItemPool.get());
    aEditEngine.SetInMergedPaste(true);

    // When importing an RTF with a hyperlink run:
    SvFileStream aStream(
        m_directories.getURLFromSrc(u"/editeng/qa/rtf/data/merged-paste-hyperlink.rtf"),
        StreamMode::READ);
    aEditEngine.Read(aStream, u""_ustr, EETextFormat::Rtf);

    // Then make sure the URL survives: the destination paragraph has no
    // hyperlink of its own, so dropping it would lose it entirely.
    SfxItemSet aAttribs = aEditEngine.GetAttribs(0, 0, 4);
    const SvxFieldItem* pField = aAttribs.GetItemIfSet(EE_CHAR_URL);
    // Without the accompanying fix in place, this test would have failed, the
    // hyperlink was dropped.
    CPPUNIT_ASSERT(pField);
    const SvxURLField* pUrl = dynamic_cast<const SvxURLField*>(pField->GetField());
    CPPUNIT_ASSERT(pUrl);
    CPPUNIT_ASSERT_EQUAL(u"http://example.com"_ustr, pUrl->GetURL());
}
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
