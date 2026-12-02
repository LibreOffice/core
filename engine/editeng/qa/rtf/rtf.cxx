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
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
