/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <test/bootstrapfixture.hxx>

#include <editeng/editdata.hxx>
#include <editeng/editeng.hxx>
#include <editeng/eeitem.hxx>
#include <sfx2/app.hxx>
#include <svl/intitem.hxx>
#include <svl/itemset.hxx>
#include <tools/stream.hxx>

#include <editdoc.hxx>

using namespace ::cpo;

namespace
{
/// Covers editeng/source/editeng/eehtml.cxx fixes.
class EditHtmlTest : public test::BootstrapFixture
{
public:
    EditHtmlTest() {}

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

CPPUNIT_TEST_FIXTURE(EditHtmlTest, testMergedPasteHtmlNestedBullet)
{
    // Given an editeng document whose destination paragraph is at bullet
    // depth 0, switched to merged-paste mode:
    EditEngine aEditEngine(mpItemPool.get());
    auto pDestAttrs = std::make_shared<SfxItemSet>(aEditEngine.GetEmptyItemSet());
    pDestAttrs->Put(SfxInt16Item(EE_PARA_OUTLLEVEL, 0));
    aEditEngine.SetParaAttribs(0, *pDestAttrs);
    aEditEngine.SetInMergedPaste(true);
    aEditEngine.SetMergedPasteDestParaAttrs(pDestAttrs);

    // When importing an HTML with three <ul><li> paragraphs nested at depths 1, 2 and 3:
    SvFileStream aStream(
        m_directories.getURLFromSrc(u"/editeng/qa/editeng/data/merged-paste-para-html-bullets.html"),
        StreamMode::READ);
    aEditEngine.Read(aStream, u""_ustr, EETextFormat::Html);

    // Then make sure each list item lands at outline level nesting - 1, i.e. 0, 1 and 2:
    CPPUNIT_ASSERT_EQUAL(sal_Int16(0),
                         aEditEngine.GetParaAttribs(0).Get(EE_PARA_OUTLLEVEL).GetValue());
    // Without the accompanying fix in place, this test would have failed with:
    // - Expected: 1
    // - Actual  : 0
    // i.e. the HTML parser never handled the outline level.
    CPPUNIT_ASSERT_EQUAL(sal_Int16(1),
                         aEditEngine.GetParaAttribs(1).Get(EE_PARA_OUTLLEVEL).GetValue());
    CPPUNIT_ASSERT_EQUAL(sal_Int16(2),
                         aEditEngine.GetParaAttribs(2).Get(EE_PARA_OUTLLEVEL).GetValue());
}

CPPUNIT_TEST_FIXTURE(EditHtmlTest, testPasteHtmlListLeaksOutlineLevel)
{
    // Given an editeng document:
    EditEngine aEditEngine(mpItemPool.get());

    // When importing an HTML with a <ul><li>a</li></ul> followed by a <p>b</p>:
    SvFileStream aStream(
        m_directories.getURLFromSrc(u"/editeng/qa/editeng/data/paste-html-list-leaks-outline-level.html"),
        StreamMode::READ);
    aEditEngine.Read(aStream, u""_ustr, EETextFormat::Html);

    // Then make sure the list item "a" has outline level 0 (a bullet), but the <p>
    // after </ul> keeps the pool default -1 (no bullet). Without the LI_ON set in
    // place, the first assertion would have failed with:
    // - Expected: 0
    // - Actual  : -1
    // i.e. the parser never handled the outline level at all.
    CPPUNIT_ASSERT_EQUAL(sal_Int16(0),
                         aEditEngine.GetParaAttribs(0).Get(EE_PARA_OUTLLEVEL).GetValue());
    // And without the UL_OFF reset, the second assertion would have failed with:
    // - Expected: -1
    // - Actual  : 0
    // i.e. the <p>b</p> inherited the outline level from the preceding list item,
    // so a stray bullet appears on text that follows a list.
    CPPUNIT_ASSERT_EQUAL(sal_Int16(-1),
                         aEditEngine.GetParaAttribs(1).Get(EE_PARA_OUTLLEVEL).GetValue());
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
