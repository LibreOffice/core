/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sal/config.h>

#include <cppunit/TestFixture.h>
#include <cppunit/extensions/HelperMacros.h>

#include <o3tl/deleter.hxx>
#include <rtl/strbuf.hxx>
#include <rtl/ustring.hxx>
#include <tools/json_writer.hxx>

namespace
{
class JsonWriterTest : public CppUnit::TestFixture
{
public:
    void test1();
    void test2();
    void testArray();
    void testArrayNameEscaped();
    void testNodeNameEscaped();
    void testNameEscapedLonger();
    void testUtf8NameEscaped();
    void testEmptyDocument();
    void testBase64();
    void testQuote();

    CPPUNIT_TEST_SUITE(JsonWriterTest);
    CPPUNIT_TEST(test1);
    CPPUNIT_TEST(test2);
    CPPUNIT_TEST(testArray);
    CPPUNIT_TEST(testArrayNameEscaped);
    CPPUNIT_TEST(testNodeNameEscaped);
    CPPUNIT_TEST(testNameEscapedLonger);
    CPPUNIT_TEST(testUtf8NameEscaped);
    CPPUNIT_TEST(testEmptyDocument);
    CPPUNIT_TEST(testBase64);
    CPPUNIT_TEST(testQuote);
    CPPUNIT_TEST_SUITE_END();
};

void JsonWriterTest::test1()
{
    tools::JsonWriter aJson;

    {
        auto testNode = aJson.startNode("node");
        aJson.put("oustring", u"val1"_ustr);
        aJson.put("charptr", "val3");
        aJson.put("int", static_cast<sal_Int32>(12));
        aJson.putNull("none");
    }

    OString result(aJson.finishAndGetAsOString());

    CPPUNIT_ASSERT_EQUAL("{ \"node\": { \"oustring\": \"val1\", "
                         "\"charptr\": \"val3\", \"int\": 12, \"none\": null}}"_ostr,
                         result);
}

void JsonWriterTest::test2()
{
    tools::JsonWriter aJson;

    {
        auto testNode = aJson.startNode("node");
        aJson.put("field1", u"val1"_ustr);
        aJson.put("field2", u"val2"_ustr);
        {
            auto testNode2 = aJson.startNode("node");
            aJson.put("field3", u"val3"_ustr);
            {
                auto testNode3 = aJson.startNode("node");
                aJson.put("field4", u"val4"_ustr);
                aJson.put("field5", u"val5"_ustr);
            }
        }
    }

    OString result(aJson.finishAndGetAsOString());

    CPPUNIT_ASSERT_EQUAL("{ \"node\": { \"field1\": \"val1\", \"field2\": \"val2\", "
                         "\"node\": { \"field3\": \"val3\", \"node\": { \"field4\": "
                         "\"val4\", \"field5\": \"val5\"}}}}"_ostr,
                         result);
}

void JsonWriterTest::testArray()
{
    tools::JsonWriter aJson;
    {
        auto aArray = aJson.startArray("items");
        aJson.putSimpleValue(u"foo");
        aJson.putSimpleValue(u"bar");
    }

    OString aResult(aJson.finishAndGetAsOString());

    CPPUNIT_ASSERT_EQUAL("{ \"items\": [ \"foo\", \"bar\"]}"_ostr, aResult);
}

void JsonWriterTest::testArrayNameEscaped()
{
    // An array named by any text gets a valid JSON name, here with a quote, a slash and a
    // character outside ASCII.
    tools::JsonWriter aJson;
    {
        auto aArray = aJson.startArray(u"Font \"A\"/\u00e9");
        aJson.putSimpleValue(u"10");
    }

    OString aResult(aJson.finishAndGetAsOString());

    CPPUNIT_ASSERT_EQUAL("{ \"Font \\\"A\\\"\\/\xc3\xa9\": [ \"10\"]}"_ostr, aResult);
}

void JsonWriterTest::testNodeNameEscaped()
{
    // A node named by any text gets a valid JSON name, here with a quote, a slash and a
    // character outside ASCII.
    tools::JsonWriter aJson;
    {
        auto aNode = aJson.startNode(u"Table \"A\"/\u00e9");
        aJson.put("editable", true);
    }
    aJson.putNull(u"Table \"B\"");

    OString aResult(aJson.finishAndGetAsOString());

    CPPUNIT_ASSERT_EQUAL(
        "{ \"Table \\\"A\\\"\\/\xc3\xa9\": { \"editable\": true}, \"Table \\\"B\\\"\": null}"_ostr,
        aResult);
}

void JsonWriterTest::testNameEscapedLonger()
{
    // Each U+2028 of a name is written as the 6 bytes of \u2028, so the name takes 6 times
    // its length, here more than the initial buffer.
    tools::JsonWriter aJson;
    const std::u16string aName(400, u'\u2028');
    aJson.put(aName, u"x");

    OString aResult(aJson.finishAndGetAsOString());

    OStringBuffer aExpected("{ \"");
    for (size_t i = 0; i < aName.size(); ++i)
        aExpected.append("\\u2028");
    aExpected.append("\": \"x\"}");
    CPPUNIT_ASSERT_EQUAL(aExpected.makeStringAndClear(), aResult);
}

void JsonWriterTest::testUtf8NameEscaped()
{
    // A name given as UTF-8 is escaped the same way as one given as UTF-16.
    tools::JsonWriter aJson;
    const OString aName = "Table \"A\"/\xc3\xa9\t"_ostr;
    {
        auto aNode = aJson.startNode(aName);
        aJson.put(aName, "x");
    }

    OString aResult(aJson.finishAndGetAsOString());

    CPPUNIT_ASSERT_EQUAL(
        "{ \"Table \\\"A\\\"\\/\xc3\xa9\\t\": { \"Table \\\"A\\\"\\/\xc3\xa9\\t\": "
        "\"x\"}}"_ostr,
        aResult);
}

void JsonWriterTest::testEmptyDocument()
{
    // Finishing a writer that was given nothing yields the empty document.
    tools::JsonWriter aJson;
    CPPUNIT_ASSERT_EQUAL(tools::JsonWriter::EMPTY_DOCUMENT, aJson.finishAndGetAsOString());
}

void JsonWriterTest::testBase64()
{
    // The prefix comes first, and the padding of each length that is not a multiple of 3 is kept.
    tools::JsonWriter aJson;
    const sal_uInt8 aBytes[] = { 0xfb, 0xff, 0x00, 'a' };
    aJson.putBase64("png", "data:image/png;base64,", aBytes, 4);
    aJson.putBase64("three", "", aBytes, 3);
    aJson.putBase64("two", "", aBytes, 2);
    aJson.putBase64("none", "", aBytes, 0);
    aJson.put("after", "x");

    CPPUNIT_ASSERT_EQUAL("{ \"png\": \"data:image/png;base64,+/8AYQ==\", \"three\": \"+/8A\", "
                         "\"two\": \"+/8=\", \"none\": \"\", \"after\": \"x\"}"_ostr,
                         aJson.finishAndGetAsOString());
}

void JsonWriterTest::testQuote() {
    CPPUNIT_ASSERT_EQUAL(
        "\"a \\\"b\\\"\\/\\\\\\n\xc3\xa9\xf0\x9f\x98\x80\\u2028\""_ostr,
        tools::JsonWriter::quote(u"a \"b\"/\\\n\u00e9\U0001F600\u2028"));
}

CPPUNIT_TEST_SUITE_REGISTRATION(JsonWriterTest);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
