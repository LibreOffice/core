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

/*
 * White box unit tests for various internal components.
 */

#include <config.h>

#include <common/Anonymizer.hpp>
#include <common/Common.hpp>
#include <common/FileUtil.hpp>
#include <common/JsonUtil.hpp>
#include <common/Log.hpp>
#include <common/Message.hpp>
#include <common/Protocol.hpp>
#include <common/Rectangle.hpp>
#include <common/RegexUtil.hpp>
#include <common/SaveResult.hpp>
#include <common/Seccomp.hpp>
#include <common/StateEnum.hpp>
#include <common/ThreadPool.hpp>
#include <common/Thumbnail.hpp>
#include <common/Util.hpp>
#include <kit/KitHelper.hpp>
#include <wsd/COOLWSD.hpp>
#include <wsd/TileCache.hpp>
#include <wsd/TileDesc.hpp>
#include <wsd/LinkAccess.hpp>
#include <wsd/wopi/WopiStorage.hpp>

#include <test/SavedEnvironmentVariable.hpp>
#include <test/lokassert.hpp>
#include <test/testlog.hpp>

#include <Poco/File.h>
#include <Poco/Net/HTTPRequest.h>
#include <Poco/Path.h>

#include <cppunit/TestAssert.h>
#include <cppunit/extensions/HelperMacros.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <ctime>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <unistd.h>

using namespace std::literals;

/// WhiteBox unit-tests.
class WhiteBoxTests : public CPPUNIT_NS::TestFixture
{
    CPPUNIT_TEST_SUITE(WhiteBoxTests);
    CPPUNIT_TEST(testCOOLProtocolFunctions);
    CPPUNIT_TEST(testInputSequence);
    CPPUNIT_TEST(testLinkAccessAnswer);
    CPPUNIT_TEST(testSplitting);
    CPPUNIT_TEST(testMessage);
    CPPUNIT_TEST(testPathPrefixTrimming);
    CPPUNIT_TEST(testMessageAbbreviation);
    CPPUNIT_TEST(testReplace);
    CPPUNIT_TEST(testReplaceChar);
    CPPUNIT_TEST(testReplaceCharInPlace);
    CPPUNIT_TEST(testReplaceAllOf);
    CPPUNIT_TEST(testRegexListMatcher);
    CPPUNIT_TEST(testRegexListMatcher_Init);
    CPPUNIT_TEST(testTileDesc);
    CPPUNIT_TEST(testTileCombinedImageSizes);
    CPPUNIT_TEST(testTileData);
    CPPUNIT_TEST(testRectanglesIntersect);
    CPPUNIT_TEST(testRectangleStaysInIntRange);
    CPPUNIT_TEST(testJson);
    CPPUNIT_TEST(testJsonFindIgnoreCase);
    CPPUNIT_TEST(testWopiSecurityLabelFlag);
    CPPUNIT_TEST(testAnonymization);
    CPPUNIT_TEST(testStat);
    CPPUNIT_TEST(testReadFile);
    CPPUNIT_TEST(testKeyedFromFile);
    CPPUNIT_TEST(testIsPlainFileName);
    CPPUNIT_TEST(testBuildLocalPathToJail);
    CPPUNIT_TEST(testResolveRealpath);
    CPPUNIT_TEST(testFindFileInJail);
    CPPUNIT_TEST(testMoveFileIntoJail);
    CPPUNIT_TEST(testOpenFileInJail);
    CPPUNIT_TEST(testStringCompare);
    CPPUNIT_TEST(testJsonUtilEscapeJSONValue);
    CPPUNIT_TEST(testStateEnum);
    CPPUNIT_TEST(testFindInVector);
    CPPUNIT_TEST(testJoinPair);
    CPPUNIT_TEST(testLoggedRequestHeaders);
    CPPUNIT_TEST(testThreadPool);
    CPPUNIT_TEST(testLogCaptureCaller);
    CPPUNIT_TEST(testIsIso8601);
    CPPUNIT_TEST(testSaveResult);
    CPPUNIT_TEST(testThumbnailPath);
    CPPUNIT_TEST(testThumbnailListSizes);
    CPPUNIT_TEST(testFitPageInBox);
    CPPUNIT_TEST(testThumbnailParseSize);
    CPPUNIT_TEST(testThumbnailParseSizeList);
    CPPUNIT_TEST(testParseThumbnailSizes);
    CPPUNIT_TEST(testRlimitInBytes);
    CPPUNIT_TEST(testKitVersion);
    CPPUNIT_TEST_SUITE_END();

    void testCOOLProtocolFunctions();
    void testInputSequence();
    void testLinkAccessAnswer();
    void testSplitting();
    void testMessage();
    void testPathPrefixTrimming();
    void testMessageAbbreviation();
    void testReplace();
    void testReplaceChar();
    void testReplaceCharInPlace();
    void testReplaceAllOf();
    void testRegexListMatcher();
    void testRegexListMatcher_Init();
    void testTileDesc();
    void testTileCombinedImageSizes();
    void testTileData();
    void testRectanglesIntersect();
    void testRectangleStaysInIntRange();
    void testJson();
    void testJsonFindIgnoreCase();
    void testWopiSecurityLabelFlag();
    void testAnonymization();
    void testStat();
    void testReadFile();
    void testKeyedFromFile();
    void testIsPlainFileName();
    void testBuildLocalPathToJail();
    void testResolveRealpath();
    void testFindFileInJail();
    void testMoveFileIntoJail();
    void testOpenFileInJail();
    void testStringCompare();
    void testJsonUtilEscapeJSONValue();
    void testStateEnum();
    void testFindInVector();
    void testJoinPair();
    void testLoggedRequestHeaders();
    void testThreadPool();
    void testLogCaptureCaller();
    void testIsIso8601();
    void testSaveResult();
    void testThumbnailPath();
    void testThumbnailListSizes();
    void testFitPageInBox();
    void testThumbnailParseSize();
    void testThumbnailParseSizeList();
    void testParseThumbnailSizes();
    void testRlimitInBytes();
    void testKitVersion();

    size_t waitForThreads(size_t count);
};

void WhiteBoxTests::testCOOLProtocolFunctions()
{
    constexpr std::string_view testname = __func__;

    int foo;
    LOK_ASSERT(COOLProtocol::getTokenInteger("foo=42", "foo", foo));
    LOK_ASSERT_EQUAL(42, foo);

    // A token whose value is not a number leaves the caller's variable alone.
    LOK_ASSERT(!COOLProtocol::getTokenInteger("foo=abc", "foo", foo));
    LOK_ASSERT_EQUAL(42, foo);

    LOK_ASSERT(!COOLProtocol::getTokenInteger("foo=abc", std::string_view("foo"), foo));
    LOK_ASSERT_EQUAL(42, foo);

    // A number that fits in 32 bits is accepted, also when other text follows it. A number that
    // does not fit, and a negative number, are refused and leave the variable alone.
    uint32_t id = 0;
    LOK_ASSERT(COOLProtocol::getTokenUInt32("id=4294967295", "id", id));
    LOK_ASSERT_EQUAL(uint32_t(4294967295), id);
    LOK_ASSERT(COOLProtocol::getTokenUInt32("id=12abc", "id", id));
    LOK_ASSERT_EQUAL(uint32_t(12), id);
    LOK_ASSERT(!COOLProtocol::getTokenUInt32("id=4294967296", "id", id));
    LOK_ASSERT_EQUAL(uint32_t(12), id);
    LOK_ASSERT(!COOLProtocol::getTokenUInt32("id=-1", "id", id));
    LOK_ASSERT_EQUAL(uint32_t(12), id);

    // A negative number is not a non-negative one, so it is not handed back either.
    LOK_ASSERT(!COOLProtocol::getNonNegTokenInteger("foo=-1", "foo", foo));
    LOK_ASSERT_EQUAL(42, foo);

    std::string bar;
    LOK_ASSERT(COOLProtocol::getTokenString("bar=hello-sailor", "bar", bar));
    LOK_ASSERT_EQUAL_STR("hello-sailor", bar);

    LOK_ASSERT(COOLProtocol::getTokenString("bar=", "bar", bar));
    LOK_ASSERT_EQUAL_STR("", bar);

    int mumble;
    std::map<std::string, int> map { { "hello", 1 }, { "goodbye", 2 }, { "adieu", 3 } };

    LOK_ASSERT(COOLProtocol::getTokenKeyword("mumble=goodbye", "mumble", map, mumble));
    LOK_ASSERT_EQUAL(2, mumble);

    std::string message("hello x=1 y=2 foo=42 bar=hello-sailor mumble='goodbye' zip zap");
    StringVector tokens(StringVector::tokenize(message));

    LOK_ASSERT(COOLProtocol::getTokenInteger(tokens, "foo", foo));
    LOK_ASSERT_EQUAL(42, foo);

    LOK_ASSERT(COOLProtocol::getTokenString(tokens, "bar", bar));
    LOK_ASSERT_EQUAL_STR("hello-sailor", bar);

    LOK_ASSERT(COOLProtocol::getTokenKeyword(tokens, "mumble", map, mumble));
    LOK_ASSERT_EQUAL(2, mumble);

    LOK_ASSERT(COOLProtocol::getTokenIntegerFromMessage(message, "foo", foo));
    LOK_ASSERT_EQUAL(42, foo);

    LOK_ASSERT(COOLProtocol::getTokenStringFromMessage(message, "bar", bar));
    LOK_ASSERT_EQUAL_STR("hello-sailor", bar);

    // An insert of slides adds pages to the document.
    LOK_ASSERT(COOLProtocol::tokenIndicatesDocumentModification(
        StringVector::tokenize("slideimport insert file=source.odp slides=0,1 at=2")));

    // Opening the quick find panel leaves the document as it was, with or without the argument.
    LOK_ASSERT(!COOLProtocol::tokenIndicatesDocumentModification(
        StringVector::tokenize("uno .uno:QuickFind")));
    LOK_ASSERT(!COOLProtocol::tokenIndicatesDocumentModification(
        StringVector::tokenize("uno .uno:QuickFind?QuickFind:bool=true")));

    LOK_ASSERT_EQUAL(static_cast<std::size_t>(1), Util::trimmed("A").size());
    LOK_ASSERT_EQUAL_STR("A", Util::trimmed("A"));

    LOK_ASSERT_EQUAL(static_cast<std::size_t>(1), Util::trimmed(" X").size());
    LOK_ASSERT_EQUAL_STR("X", Util::trimmed(" X"));

    LOK_ASSERT_EQUAL(static_cast<std::size_t>(1), Util::trimmed("Y ").size());
    LOK_ASSERT_EQUAL_STR("Y", Util::trimmed("Y "));

    LOK_ASSERT_EQUAL(static_cast<std::size_t>(1), Util::trimmed(" Z ").size());
    LOK_ASSERT_EQUAL_STR("Z", Util::trimmed(" Z "));

    LOK_ASSERT_EQUAL(static_cast<std::size_t>(0), Util::trimmed(" ").size());
    LOK_ASSERT_EQUAL_STR("", Util::trimmed(" "));

    LOK_ASSERT_EQUAL(static_cast<std::size_t>(0), Util::trimmed("   ").size());
    LOK_ASSERT_EQUAL_STR("", Util::trimmed("   "));

    std::string s;

    s = "A";
    LOK_ASSERT_EQUAL(static_cast<std::size_t>(1), Util::trim(s).size());
    s = "A";
    LOK_ASSERT_EQUAL_STR("A", Util::trim(s));

    s = " X";
    LOK_ASSERT_EQUAL(static_cast<std::size_t>(1), Util::trim(s).size());
    s = " X";
    LOK_ASSERT_EQUAL_STR("X", Util::trim(s));

    s = "Y ";
    LOK_ASSERT_EQUAL(static_cast<std::size_t>(1), Util::trim(s).size());
    s = "Y ";
    LOK_ASSERT_EQUAL_STR("Y", Util::trim(s));

    s = " Z ";
    LOK_ASSERT_EQUAL(static_cast<std::size_t>(1), Util::trim(s).size());
    s = " Z ";
    LOK_ASSERT_EQUAL_STR("Z", Util::trim(s));

    s = " ";
    LOK_ASSERT_EQUAL(static_cast<std::size_t>(0), Util::trim(s).size());
    s = " ";
    LOK_ASSERT_EQUAL_STR("", Util::trim(s));

    s = "   ";
    LOK_ASSERT_EQUAL(static_cast<std::size_t>(0), Util::trim(s).size());
    s = "   ";
    LOK_ASSERT_EQUAL_STR("", Util::trim(s));

    // Integer lists.
    std::vector<int> ints;

    ints = COOLProtocol::tokenizeInts(std::string("-1"));
    LOK_ASSERT_EQUAL(static_cast<std::size_t>(1), ints.size());
    LOK_ASSERT_EQUAL(-1, ints[0]);

    ints = COOLProtocol::tokenizeInts(std::string("1,2,3,4"));
    LOK_ASSERT_EQUAL(static_cast<std::size_t>(4), ints.size());
    LOK_ASSERT_EQUAL(1, ints[0]);
    LOK_ASSERT_EQUAL(2, ints[1]);
    LOK_ASSERT_EQUAL(3, ints[2]);
    LOK_ASSERT_EQUAL(4, ints[3]);

    ints = COOLProtocol::tokenizeInts("");
    LOK_ASSERT_EQUAL(static_cast<std::size_t>(0), ints.size());

    ints = COOLProtocol::tokenizeInts(std::string(",,,"));
    LOK_ASSERT_EQUAL(static_cast<std::size_t>(0), ints.size());

    // Arguments, a fragment and a sub-command are not part of the command name.
    LOK_ASSERT_EQUAL_STR("SecurityLabel", COOLProtocol::getUnoCommandName(".uno:SecurityLabel"));
    LOK_ASSERT_EQUAL_STR("securitylabel",
                         COOLProtocol::getUnoCommandName(".uno:securitylabel?Type:string=x"));
    LOK_ASSERT_EQUAL_STR("SecurityLabel", COOLProtocol::getUnoCommandName(".uno:SecurityLabel#x"));
    LOK_ASSERT_EQUAL_STR("SecurityLabel", COOLProtocol::getUnoCommandName(".uno:SecurityLabel.x"));
    LOK_ASSERT_EQUAL_STR("", COOLProtocol::getUnoCommandName("slot:1234"));
    LOK_ASSERT_EQUAL_STR("", COOLProtocol::getUnoCommandName("vnd.sun.star.script:a.py$b"));

    // The modified state command is recognized with arguments and in any letter case.
    LOK_ASSERT(COOLProtocol::isSetModifiedCommand(".uno:Modified"));
    LOK_ASSERT(COOLProtocol::isSetModifiedCommand(".uno:modified?Modified:bool=false"));
    LOK_ASSERT(!COOLProtocol::isSetModifiedCommand(".uno:ModifiedStatus"));
    LOK_ASSERT(!COOLProtocol::isSetModifiedCommand(".uno:fakeModified"));
    LOK_ASSERT(!COOLProtocol::isSetModifiedCommand(".uno:Save"));
}

void WhiteBoxTests::testLinkAccessAnswer()
{
    constexpr std::string_view testname = __func__;

    // Only a 200 answer of JSON is read.
    LOK_ASSERT(!StorageLinkAccess::readAnswer(404, "{}"));
    LOK_ASSERT(!StorageLinkAccess::readAnswer(200, "not json"));
    LOK_ASSERT(!StorageLinkAccess::readAnswer(
        200, std::string(StorageLinkAccess::MaxAnswerSize + 1, ' ')));

    // A file is answered by the entry that names it, by its persistent link or by its path.
    const Poco::JSON::Object::Ptr answer = StorageLinkAccess::readAnswer(
        200, R"({"Links":[{"PersistentLink":"a","WOPISrc":"https://host/wopi/files/1"},)"
             R"({"PersistentLink":"b","Status":403},{"RelativePath":"c.odt","Status":200}]})");
    LOK_ASSERT(answer);
    const Poco::JSON::Array::Ptr links = answer->getArray("Links");

    // An entry without a Status is a 200 one.
    const StorageLinkAccess::Entry first =
        StorageLinkAccess::findEntry(links, "PersistentLink", "a");
    LOK_ASSERT_EQUAL(200u, first.status);
    LOK_ASSERT_EQUAL(std::string("https://host/wopi/files/1"),
                     JsonUtil::getJSONValue<std::string>(first.object, "WOPISrc"));
    LOK_ASSERT_EQUAL(403u, StorageLinkAccess::findEntry(links, "PersistentLink", "b").status);
    LOK_ASSERT_EQUAL(200u, StorageLinkAccess::findEntry(links, "RelativePath", "c.odt").status);

    // A file without an entry is one the storage knows nothing of.
    const StorageLinkAccess::Entry missing =
        StorageLinkAccess::findEntry(links, "RelativePath", "d.odt");
    LOK_ASSERT(!missing.object);
    LOK_ASSERT_EQUAL(404u, missing.status);
    // A path is not taken for a persistent link of the same text.
    LOK_ASSERT_EQUAL(404u, StorageLinkAccess::findEntry(links, "PersistentLink", "c.odt").status);
}

void WhiteBoxTests::testInputSequence()
{
    constexpr std::string_view testname = __func__;

    // A numbered command gives its sequence number.
    int sequence = 0;
    LOK_ASSERT(COOLProtocol::getInputSequence(
        StringVector::tokenize("key type=input char=97 key=0 sequence=3"), 0, sequence));
    LOK_ASSERT_EQUAL(3, sequence);

    // The command follows the session id in a queued message.
    LOK_ASSERT(COOLProtocol::getInputSequence(
        StringVector::tokenize("sess setobjecttransform to=1,1,0,0,1,0,0 as=move sequence=4"), 1,
        sequence));
    LOK_ASSERT_EQUAL(4, sequence);

    // A selection of objects may be numbered.
    LOK_ASSERT(COOLProtocol::getInputSequence(
        StringVector::tokenize("selectobjects ids=12,13 sequence=6"), 0, sequence));
    LOK_ASSERT_EQUAL(6, sequence);
    LOK_ASSERT(!COOLProtocol::getInputSequence(StringVector::tokenize("selectobjects ids=12"), 0,
                                               sequence));

    // A numbered command without the token has no sequence number.
    LOK_ASSERT(!COOLProtocol::getInputSequence(
        StringVector::tokenize("mouse type=move x=1 y=2 count=1 buttons=0 modifier=0"), 0,
        sequence));

    // Only the last token is the sequence token.
    LOK_ASSERT(!COOLProtocol::getInputSequence(
        StringVector::tokenize("textinput id=0 sequence=5 text=a"), 0, sequence));

    // The last token of any other command is a part of that command.
    LOK_ASSERT(!COOLProtocol::getInputSequence(
        StringVector::tokenize("dialogevent 5 {\"id\":\"entry\"} sequence=999"), 0, sequence));
    LOK_ASSERT(!COOLProtocol::getInputSequence(StringVector::tokenize("sequence=7"), 0, sequence));
}

void WhiteBoxTests::testSplitting()
{
    constexpr std::string_view testname = __func__;

    LOK_ASSERT_EQUAL(std::string(), Util::getDelimitedInitialSubstring(nullptr, 5, '\n'));
    LOK_ASSERT_EQUAL(std::string(), Util::getDelimitedInitialSubstring(nullptr, -1, '\n'));
    LOK_ASSERT_EQUAL(std::string(), Util::getDelimitedInitialSubstring("abc", 0, '\n'));
    LOK_ASSERT_EQUAL(std::string(), Util::getDelimitedInitialSubstring("abc", -1, '\n'));
    LOK_ASSERT_EQUAL_STR("ab", Util::getDelimitedInitialSubstring("abc", 2, '\n'));

    std::string first;
    std::string second;

    std::tie(first, second) = Util::split(std::string(""), '.', true);
    std::tie(first, second) = Util::split(std::string(""), '.', false);

    std::tie(first, second) = Util::splitLast(std::string(""), '.', true);
    std::tie(first, second) = Util::splitLast(std::string(""), '.', false);

    // Split first, remove delim.
    std::tie(first, second) = Util::split(std::string("a"), '.', true);
    LOK_ASSERT_EQUAL_STR("a", first);
    LOK_ASSERT_EQUAL_STR("", second);

    // Split first, keep delim.
    std::tie(first, second) = Util::split(std::string("a"), '.', false);
    LOK_ASSERT_EQUAL_STR("a", first);
    LOK_ASSERT_EQUAL_STR("", second);

    // Split first, remove delim.
    std::tie(first, second) = Util::splitLast(std::string("a"), '.', true);
    LOK_ASSERT_EQUAL_STR("a", first);
    LOK_ASSERT_EQUAL_STR("", second);

    // Split first, keep delim.
    std::tie(first, second) = Util::splitLast(std::string("a"), '.', false);
    LOK_ASSERT_EQUAL_STR("a", first);
    LOK_ASSERT_EQUAL_STR("", second);

    // Split first, remove delim.
    std::tie(first, second) = Util::split(std::string("a."), '.', true);
    LOK_ASSERT_EQUAL_STR("a", first);
    LOK_ASSERT_EQUAL_STR("", second);

    // Split first, keep delim.
    std::tie(first, second) = Util::split(std::string("a."), '.', false);
    LOK_ASSERT_EQUAL_STR("a", first);
    LOK_ASSERT_EQUAL_STR(".", second);

    // Split first, remove delim.
    std::tie(first, second) = Util::splitLast(std::string("a."), '.', true);
    LOK_ASSERT_EQUAL_STR("a", first);
    LOK_ASSERT_EQUAL_STR("", second);

    // Split first, keep delim.
    std::tie(first, second) = Util::splitLast(std::string("a."), '.', false);
    LOK_ASSERT_EQUAL_STR("a", first);
    LOK_ASSERT_EQUAL_STR(".", second);

    // Split first, remove delim.
    std::tie(first, second) = Util::split(std::string("aa.bb"), '.', true);
    LOK_ASSERT_EQUAL_STR("aa", first);
    LOK_ASSERT_EQUAL_STR("bb", second);

    // Split first, keep delim.
    std::tie(first, second) = Util::split(std::string("aa.bb"), '.', false);
    LOK_ASSERT_EQUAL_STR("aa", first);
    LOK_ASSERT_EQUAL_STR(".bb", second);

    LOK_ASSERT_EQUAL(static_cast<std::size_t>(5), Util::getLastDelimiterPosition("aa.bb.cc", 8, '.'));

    // Split last, remove delim.
    std::tie(first, second) = Util::splitLast(std::string("aa.bb.cc"), '.', true);
    LOK_ASSERT_EQUAL_STR("aa.bb", first);
    LOK_ASSERT_EQUAL_STR("cc", second);

    // Split last, keep delim.
    std::tie(first, second) = Util::splitLast(std::string("aa.bb.cc"), '.', false);
    LOK_ASSERT_EQUAL_STR("aa.bb", first);
    LOK_ASSERT_EQUAL_STR(".cc", second);

    // Split last, remove delim.
    std::tie(first, second) = Util::splitLast(std::string("/owncloud/index.php/apps/richdocuments/wopi/files/13_ocgdpzbkm39u"), '/', true);
    LOK_ASSERT_EQUAL_STR("/owncloud/index.php/apps/richdocuments/wopi/files", first);
    LOK_ASSERT_EQUAL_STR("13_ocgdpzbkm39u", second);

    // Split last, keep delim.
    std::tie(first, second) = Util::splitLast(std::string("/owncloud/index.php/apps/richdocuments/wopi/files/13_ocgdpzbkm39u"), '/', false);
    LOK_ASSERT_EQUAL_STR("/owncloud/index.php/apps/richdocuments/wopi/files", first);
    LOK_ASSERT_EQUAL_STR("/13_ocgdpzbkm39u", second);

    std::string third;
    std::string fourth;

    std::tie(first, second, third, fourth) = Util::splitUrl("filename");
    LOK_ASSERT_EQUAL_STR("", first);
    LOK_ASSERT_EQUAL_STR("filename", second);
    LOK_ASSERT_EQUAL_STR("", third);
    LOK_ASSERT_EQUAL_STR("", fourth);

    std::tie(first, second, third, fourth) = Util::splitUrl("filename.ext");
    LOK_ASSERT_EQUAL_STR("", first);
    LOK_ASSERT_EQUAL_STR("filename", second);
    LOK_ASSERT_EQUAL_STR(".ext", third);
    LOK_ASSERT_EQUAL_STR("", fourth);

    std::tie(first, second, third, fourth) = Util::splitUrl("/path/to/filename");
    LOK_ASSERT_EQUAL_STR("/path/to/", first);
    LOK_ASSERT_EQUAL_STR("filename", second);
    LOK_ASSERT_EQUAL_STR("", third);
    LOK_ASSERT_EQUAL_STR("", fourth);

    std::tie(first, second, third, fourth) = Util::splitUrl("http://domain.com/path/filename");
    LOK_ASSERT_EQUAL_STR("http://domain.com/path/", first);
    LOK_ASSERT_EQUAL_STR("filename", second);
    LOK_ASSERT_EQUAL_STR("", third);
    LOK_ASSERT_EQUAL_STR("", fourth);

    std::tie(first, second, third, fourth) = Util::splitUrl("http://domain.com/path/filename.ext");
    LOK_ASSERT_EQUAL_STR("http://domain.com/path/", first);
    LOK_ASSERT_EQUAL_STR("filename", second);
    LOK_ASSERT_EQUAL_STR(".ext", third);
    LOK_ASSERT_EQUAL_STR("", fourth);

    std::tie(first, second, third, fourth) = Util::splitUrl("http://domain.com/path/filename.ext?params=3&command=5");
    LOK_ASSERT_EQUAL_STR("http://domain.com/path/", first);
    LOK_ASSERT_EQUAL_STR("filename", second);
    LOK_ASSERT_EQUAL_STR(".ext", third);
    LOK_ASSERT_EQUAL_STR("?params=3&command=5", fourth);
}

void WhiteBoxTests::testMessage()
{
    // try to force an isolated page alloc, likely to have
    // an invalid, electrified fence page after it.
    size_t sz = 4096*128;
    char *big = static_cast<char *>(malloc(sz));
    const char msg[] = "bogus-forward";
    char *dest = big + sz - (sizeof(msg) - 1);
    memcpy(dest, msg, sizeof (msg) - 1);
    Message overrun(dest, sizeof (msg) - 1, Message::Dir::Out);
    free(big);
}

void WhiteBoxTests::testPathPrefixTrimming()
{
    constexpr std::string_view testname = __func__;

    // These helpers are used by the logging macros.
    // See Log.hpp for details.

#ifdef IOS

    LOK_ASSERT_EQUAL(23UL, skipPathToFilename("./path/to/a/looooooong/filename.cpp"));
    LOK_ASSERT_EQUAL(21UL, skipPathToFilename("path/to/a/looooooong/filename.cpp"));
    LOK_ASSERT_EQUAL(22UL, skipPathToFilename("/path/to/a/looooooong/filename.cpp"));
    LOK_ASSERT_EQUAL(24UL, skipPathToFilename("../path/to/a/looooooong/filename.cpp"));
    LOK_ASSERT_EQUAL(0UL, skipPathToFilename(""));
    LOK_ASSERT_EQUAL(0UL, skipPathToFilename("/"));
    LOK_ASSERT_EQUAL(0UL, skipPathToFilename("."));

    LOK_ASSERT_EQUAL_STR("filename.cpp",
                         std::string(LOG_FILE_NAME("./path/to/a/looooooong/filename.cpp")));
    LOK_ASSERT_EQUAL_STR("filename.cpp",
                         std::string(LOG_FILE_NAME("path/to/a/looooooong/filename.cpp")));
    LOK_ASSERT_EQUAL_STR("filename.cpp",
                         std::string(LOG_FILE_NAME("/path/to/a/looooooong/filename.cpp")));
    LOK_ASSERT_EQUAL(std::string(), std::string(LOG_FILE_NAME("")));
    LOK_ASSERT_EQUAL(std::string(), std::string(LOG_FILE_NAME("/")));
    LOK_ASSERT_EQUAL(std::string(), std::string(LOG_FILE_NAME(".")));

#else

    LOK_ASSERT_EQUAL(2UL, skipPathPrefix("./path/to/a/looooooong/filename.cpp"));
    LOK_ASSERT_EQUAL(0UL, skipPathPrefix("path/to/a/looooooong/filename.cpp"));
    LOK_ASSERT_EQUAL(1UL, skipPathPrefix("/path/to/a/looooooong/filename.cpp"));
    LOK_ASSERT_EQUAL(3UL, skipPathPrefix("../path/to/a/looooooong/filename.cpp"));
    LOK_ASSERT_EQUAL(0UL, skipPathPrefix(""));
    LOK_ASSERT_EQUAL(1UL, skipPathPrefix("/"));
    LOK_ASSERT_EQUAL(1UL, skipPathPrefix("."));

    LOK_ASSERT_EQUAL_STR("path/to/a/looooooong/filename.cpp",
                         std::string(LOG_FILE_NAME("./path/to/a/looooooong/filename.cpp")));
    LOK_ASSERT_EQUAL_STR("path/to/a/looooooong/filename.cpp",
                         std::string(LOG_FILE_NAME("path/to/a/looooooong/filename.cpp")));
    LOK_ASSERT_EQUAL_STR("path/to/a/looooooong/filename.cpp",
                         std::string(LOG_FILE_NAME("/path/to/a/looooooong/filename.cpp")));
    LOK_ASSERT_EQUAL_STR("path/to/a/looooooong/filename.cpp",
                         std::string(LOG_FILE_NAME("../path/to/a/looooooong/filename.cpp")));
    LOK_ASSERT_EQUAL(std::string(), std::string(LOG_FILE_NAME("")));
    LOK_ASSERT_EQUAL(std::string(), std::string(LOG_FILE_NAME("/")));
    LOK_ASSERT_EQUAL(std::string(), std::string(LOG_FILE_NAME(".")));

#endif
}

void WhiteBoxTests::testMessageAbbreviation()
{
    constexpr std::string_view testname = __func__;

    LOK_ASSERT_EQUAL(std::string(), Util::getDelimitedInitialSubstring(nullptr, 5, '\n'));
    LOK_ASSERT_EQUAL(std::string(), Util::getDelimitedInitialSubstring(nullptr, -1, '\n'));
    LOK_ASSERT_EQUAL(std::string(), Util::getDelimitedInitialSubstring("abc", 0, '\n'));
    LOK_ASSERT_EQUAL(std::string(), Util::getDelimitedInitialSubstring("abc", -1, '\n'));
    LOK_ASSERT_EQUAL_STR("ab", Util::getDelimitedInitialSubstring("abc", 2, '\n'));

    // The end arg of getAbbreviatedMessage is the length of the first argument, not
    // the point at which it should be abbreviated. Abbreviation appends ... to the
    // result
    LOK_ASSERT_EQUAL(std::string(), COOLProtocol::getAbbreviatedMessage(nullptr, 5));
    LOK_ASSERT_EQUAL(std::string(), COOLProtocol::getAbbreviatedMessage(nullptr, -1));
    LOK_ASSERT_EQUAL(std::string(), COOLProtocol::getAbbreviatedMessage("abc", 0));
    LOK_ASSERT_EQUAL(std::string(), COOLProtocol::getAbbreviatedMessage("abc", -1));
    LOK_ASSERT_EQUAL_STR("ab", COOLProtocol::getAbbreviatedMessage("abc", 2));

    std::string s;
    std::string abbr;

    s = "abcdefg";
    LOK_ASSERT_EQUAL(s, COOLProtocol::getAbbreviatedMessage(s));

    s = "1234567890123\n45678901234567890123456789012345678901234567890123";
    abbr = "1234567890123...";
    LOK_ASSERT_EQUAL(abbr,
                     COOLProtocol::getAbbreviatedMessage(std::string_view(s.data(), s.size())));
    LOK_ASSERT_EQUAL(abbr, COOLProtocol::getAbbreviatedMessage(s));

    std::string long_utf8_str_a(COOLProtocol::maxNonAbbreviatedMsgLen - 3, 'a');
    LOK_ASSERT_EQUAL(long_utf8_str_a + std::string("mü..."),
                     COOLProtocol::getAbbreviatedMessage(long_utf8_str_a + "müsli"));

    // don't allow the ü sequence to be broken
    std::string long_utf8_str_b(COOLProtocol::maxNonAbbreviatedMsgLen - 2, 'a');
    LOK_ASSERT_EQUAL(long_utf8_str_b + std::string("mü..."),
                     COOLProtocol::getAbbreviatedMessage(long_utf8_str_b + "müsli"));
}

void WhiteBoxTests::testReplace()
{
    constexpr std::string_view testname = __func__;

    LOK_ASSERT_EQUAL_STR("zesz one zwo flee", Util::replace("test one two flee", "t", "z"));
    LOK_ASSERT_EQUAL_STR("testt one two flee", Util::replace("test one two flee", "tes", "test"));
    LOK_ASSERT_EQUAL_STR("testest one two flee",
                         Util::replace("test one two flee", "tes", "testes"));
    LOK_ASSERT_EQUAL_STR("tete one two flee", Util::replace("tettet one two flee", "tet", "te"));
    LOK_ASSERT_EQUAL_STR("t one two flee", Util::replace("test one two flee", "tes", ""));
    LOK_ASSERT_EQUAL_STR("test one two flee", Util::replace("test one two flee", "", "X"));
}

void WhiteBoxTests::testReplaceChar()
{
    constexpr std::string_view testname = __func__;

    LOK_ASSERT_EQUAL_STR("zesz one zwo flee", Util::replace("test one two flee", 't', 'z'));
    LOK_ASSERT_EQUAL_STR("test one two flee", Util::replace("test one two flee", ' ', ' '));
}

void WhiteBoxTests::testReplaceCharInPlace()
{
    constexpr std::string_view testname = __func__;

    // Can't compile, because the argument is a temporary.
    // LOK_ASSERT_EQUAL_STR("zesz one zwo flee", Util::replaceInPlace("test one two flee", 't', 'z'));
    std::string s = "test one two flee";
    LOK_ASSERT_EQUAL_STR("zesz one zwo flee", Util::replaceInPlace(s, 't', 'z'));
    LOK_ASSERT_EQUAL_STR("zesz one zwo flee", Util::replaceInPlace(s, ' ', ' '));
}

void WhiteBoxTests::testReplaceAllOf()
{
    constexpr std::string_view testname = __func__;

    LOK_ASSERT_EQUAL_STR("humvee", Util::replaceAllOf("humans", "san", "eve"));
    LOK_ASSERT_EQUAL_STR("simple.odt", Util::replaceAllOf("s#&-le.odt", "#&-", "imp"));
}

void WhiteBoxTests::testRegexListMatcher()
{
    constexpr std::string_view testname = __func__;

    RegexUtil::RegexListMatcher matcher;

    matcher.allow("localhost");
    LOK_ASSERT(matcher.match("localhost"));
    LOK_ASSERT(!matcher.match(""));
    LOK_ASSERT(!matcher.match("localhost2"));
    LOK_ASSERT(!matcher.match("xlocalhost"));
    LOK_ASSERT(!matcher.match("192.168.1.1"));

    matcher.deny("localhost");
    LOK_ASSERT(!matcher.match("localhost"));

    matcher.allow("www[0-9].*");
    LOK_ASSERT(matcher.match("www1example"));

    matcher.allow(R"(192\.168\..*\..*)");
    LOK_ASSERT(matcher.match("192.168.1.1"));
    LOK_ASSERT(matcher.match("192.168.159.1"));
    LOK_ASSERT(matcher.match("192.168.1.134"));
    LOK_ASSERT(!matcher.match("192.169.1.1"));
    LOK_ASSERT(matcher.match("192.168.."));

    matcher.deny(R"(192\.168\.1\..*)");
    LOK_ASSERT(!matcher.match("192.168.1.1"));

    matcher.allow("staging\\.collaboracloudsuite\\.com.*");
    matcher.deny(".*collaboracloudsuite.*");
    LOK_ASSERT(!matcher.match("staging.collaboracloudsuite"));
    LOK_ASSERT(!matcher.match("web.collaboracloudsuite"));
    LOK_ASSERT(!matcher.match("staging.collaboracloudsuite.com"));

    matcher.allow(R"(10\.10\.[0-9]{1,3}\.[0-9]{1,3})");
    matcher.deny(R"(10\.10\.10\.10)");
    LOK_ASSERT(matcher.match("10.10.001.001"));
    LOK_ASSERT(!matcher.match("10.10.10.10"));
    LOK_ASSERT(matcher.match("10.10.250.254"));

    // Networks in CIDR notation, mixed with the regular expressions above.
    matcher.allow("100.64.0.0/10");
    LOK_ASSERT(matcher.match("100.64.0.1"));
    LOK_ASSERT(matcher.match("100.127.255.254"));
    LOK_ASSERT(matcher.match("::ffff:100.100.1.1"));
    LOK_ASSERT(!matcher.match("100.128.0.1"));
    LOK_ASSERT(!matcher.match("100.64.0.0/10"));
    LOK_ASSERT(matcher.match("10.10.250.254"));
    LOK_ASSERT(matcher.match("www1example"));

    matcher.deny("100.64.5.0/24");
    LOK_ASSERT(matcher.match("100.64.4.255"));
    LOK_ASSERT(!matcher.match("100.64.5.1"));
    LOK_ASSERT(!matcher.match("::ffff:100.64.5.1"));
    LOK_ASSERT(matcher.match("100.64.6.0"));

    matcher.allow("fd00::/8");
    LOK_ASSERT(matcher.match("fd12::1"));
    LOK_ASSERT(!matcher.match("fe80::1"));

    // Denying a network that was allowed removes the allow, as for regexes.
    matcher.deny("fd00::/8");
    LOK_ASSERT(!matcher.match("fd12::1"));

    LOK_ASSERT(matcher.matchExist("100.64.5.1"));
    LOK_ASSERT(!matcher.matchExist("203.0.113.1"));

    matcher.clear();
    LOK_ASSERT(matcher.empty());
    LOK_ASSERT(!matcher.match("100.64.0.1"));
    matcher.allow("100.64.0.0/10");
    LOK_ASSERT(!matcher.empty());
}

void WhiteBoxTests::testRegexListMatcher_Init()
{
    constexpr std::string_view testname = __func__;

    RegexUtil::RegexListMatcher matcher;
    matcher.allow("localhost");
    matcher.allow("192\\..*");
    matcher.deny("192\\.168\\..*");

    LOK_ASSERT(matcher.match("localhost"));
    LOK_ASSERT(!matcher.match(""));
    LOK_ASSERT(!matcher.match("localhost2"));
    LOK_ASSERT(!matcher.match("xlocalhost"));
    LOK_ASSERT(!matcher.match("192.168.1.1"));
    LOK_ASSERT(matcher.match("192.172.10.122"));

    matcher.deny("localhost");
    LOK_ASSERT(!matcher.match("localhost"));

    matcher.allow("www[0-9].*");
    LOK_ASSERT(matcher.match("www1example"));

    matcher.allow(R"(192\.168\..*\..*)");
    LOK_ASSERT(!matcher.match("192.168.1.1"));
    LOK_ASSERT(!matcher.match("192.168.159.1"));
    LOK_ASSERT(!matcher.match("192.168.1.134"));
    LOK_ASSERT(matcher.match("192.169.1.1"));
    LOK_ASSERT(!matcher.match("192.168.."));

    matcher.clear();

    matcher.allow(R"(192\.168\..*\..*)");
    LOK_ASSERT(matcher.match("192.168.1.1"));
    LOK_ASSERT(matcher.match("192.168.159.1"));
    LOK_ASSERT(matcher.match("192.168.1.134"));
    LOK_ASSERT(!matcher.match("192.169.1.1"));
    LOK_ASSERT(matcher.match("192.168.."));
}

void WhiteBoxTests::testTileDesc()
{
    constexpr std::string_view testname = __func__;

    // simulate a previous overflow
    errno = ERANGE;
    TileDesc desc = TileDesc::parse(
        "tile nviewid=0 part=5 width=256 height=256 tileposx=0 tileposy=12288 tilewidth=3072 tileheight=3072 oldwid=0 wid=0 ver=33");
    (void)desc; // exception in parse if we have problems.

    // A tile with a negative image size is invalid.
    bool rejected = false;
    try
    {
        TileDesc::parse("tile nviewid=0 part=0 width=256 height=256 tileposx=0 tileposy=0 "
                        "tilewidth=3840 tileheight=3840 imgsize=-1");
    }
    catch (const BadArgumentException&)
    {
        rejected = true;
    }
    LOK_ASSERT(rejected);

    TileCombined combined = TileCombined::parse(
        "tilecombine nviewid=0 part=5 width=256 height=256 tileposx=0,3072,6144,9216,12288,15360,18432,21504,0,3072,6144,9216,12288,15360,18432,21504,0,3072,6144,9216,12288,15360,18432,21504,0,3072,6144,9216,12288,15360,18432,21504,0,3072,6144,9216,12288,15360,18432,21504,0,3072,6144,9216,12288,15360,18432,21504,0,3072,6144,9216,12288,15360,18432,21504 tileposy=0,0,0,0,0,0,0,0,3072,3072,3072,3072,3072,3072,3072,3072,6144,6144,6144,6144,6144,6144,6144,6144,9216,9216,9216,9216,9216,9216,9216,9216,12288,12288,12288,12288,12288,12288,12288,12288,15360,15360,15360,15360,15360,15360,15360,15360,18432,18432,18432,18432,18432,18432,18432,18432 oldwid=2,3,4,5,6,7,8,8,9,10,11,12,13,14,15,16,17,18,19,20,21,0,0,0,24,25,26,27,28,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0 tilewidth=3072 tileheight=3072");
    (void)combined; // exception in parse if we have problems.

    // Test parsing removing un-used pieces
    std::string base = "tilecombine nviewid=0 part=0 width=256 height=256 tileposx=0,3840 tileposy=0,0 ";
    struct {
        std::string inp;
        std::string outp;
    } tests[] = {
        { "imgsize=0,0 tilewidth=3840 tileheight=3840 ver=-1,-1",
          "tilewidth=3840 tileheight=3840 ver=-1,-1" },
        { "imgsize=1,0 tilewidth=3840 tileheight=3840 ver=-1,-1",
          "imgsize=1,0 tilewidth=3840 tileheight=3840 ver=-1,-1" },
        { "wid=0,0 tilewidth=3840 tileheight=3840 ver=-1,-1",
          "tilewidth=3840 tileheight=3840 ver=-1,-1" },
        { "tilewidth=3840 tileheight=3840 ver=-1,-1 wid=0,1",
          "tilewidth=3840 tileheight=3840 ver=-1,-1 wid=0,1" },
        { "oldwid=0,0 tilewidth=3840 tileheight=3840 ver=-1,-1",
          "tilewidth=3840 tileheight=3840 ver=-1,-1" },
        { "tilewidth=3840 tileheight=3840 ver=-1,-1 oldwid=0,1",
          "tilewidth=3840 tileheight=3840 ver=-1,-1 oldwid=0,1" },
    };
    for (auto &s : tests)
    {
        combined = TileCombined::parse(base + s.inp);
        LOK_ASSERT_EQUAL(combined.serialize("tilecombine"), base + s.outp);
    }
}

void WhiteBoxTests::testTileCombinedImageSizes()
{
    constexpr std::string_view testname = __func__;

    const std::string tile = "tile nviewid=0 part=0 width=256 height=256 tileposy=0 tilewidth=3840 "
                             "tileheight=3840 tileposx=";
    const TileDesc first = TileDesc::parse(tile + '0');
    const TileDesc second = TileDesc::parse(tile + "3840");

    // Rendered tiles carry their image sizes in order.
    TileCombinedBuilder rendered;
    rendered.pushRendered(first, 1, 100);
    rendered.pushRendered(second, 2, 0);
    const std::string message = rendered.serialize("tilecombine:");
    LOK_ASSERT_MESSAGE(message, message.find(" imgsize=100,0 ") != std::string::npos);

    // Rendered tiles that are all empty need no image sizes, and read back as empty.
    TileCombinedBuilder empty;
    empty.pushRendered(first, 1, 0);
    empty.pushRendered(second, 2, 0);
    const std::string emptyMessage = empty.serialize("tilecombine:");
    LOK_ASSERT_MESSAGE(emptyMessage, emptyMessage.find("imgsize") == std::string::npos);
    const TileCombined emptyParsed = TileCombined::parse(emptyMessage);
    for (const TileDesc& desc : emptyParsed.getTiles())
        LOK_ASSERT_EQUAL(std::size_t(0), desc.getImgSize());

    // A single tile keeps its image size, and has none when it was given none.
    const std::string single = TileCombined(TileDesc::parse(tile + "0 imgsize=42")).serialize();
    LOK_ASSERT_MESSAGE(single, single.find(" imgsize=42 ") != std::string::npos);
    LOK_ASSERT(TileCombined(first).serialize().find("imgsize") == std::string::npos);

    // A request to render tiles carries no image sizes.
    TileDesc sized = first;
    sized.setImgSize(42);
    const std::string request =
        TileCombined::create({ std::move(sized), second }).serialize("tilecombine");
    LOK_ASSERT_MESSAGE(request, request.find("imgsize") == std::string::npos);
}

void WhiteBoxTests::testTileData()
{
    constexpr std::string_view testname = __func__;

    TileData data(42, "Zfoo", 4);

    // replace keyframe
    data.appendBlob(43, "Zfoo", 4);
    LOK_ASSERT_EQUAL(size_t(3), data.size());

    // append a delta
    data.appendBlob(44, "Dbaa", 4);
    LOK_ASSERT_EQUAL(size_t(6), data.size());

    LOK_ASSERT_EQUAL(false, data.isPng());

    // validation.
    LOK_ASSERT_EQUAL(true, data.isValid());
    data.invalidate();
    LOK_ASSERT_EQUAL(false, data.isValid());

    std::vector<char> out;
    LOK_ASSERT_EQUAL(false, data.appendChangesSince(out, 128));
    LOK_ASSERT_EQUAL(size_t(0), out.size());

    LOK_ASSERT_EQUAL(true, data.appendChangesSince(out, 42));
    LOK_ASSERT_EQUAL_STR("foobaa", Util::toString(out));

    out.clear();
    LOK_ASSERT_EQUAL(true, data.appendChangesSince(out, 43));
    LOK_ASSERT_EQUAL_STR("baa", Util::toString(out));

    // append another delta
    data.appendBlob(47, "Dbaz", 4);
    LOK_ASSERT_EQUAL(size_t(9), data.size());

    out.clear();
    LOK_ASSERT_EQUAL(true, data.appendChangesSince(out, 1));
    LOK_ASSERT_EQUAL_STR("foobaabaz", Util::toString(out));

    out.clear();
    LOK_ASSERT_EQUAL(true, data.appendChangesSince(out, 43));
    LOK_ASSERT_EQUAL_STR("baabaz", Util::toString(out));

    // append an empty delta
    data.appendBlob(52, "D", 1);
    LOK_ASSERT_EQUAL(size_t(9), data.size());
    LOK_ASSERT_EQUAL(size_t(4), data._wids.size());
    LOK_ASSERT_EQUAL(unsigned(52), data._wids.back());

    // the next empty delta should pack into the last one
    data.appendBlob(54, "D", 1);
    LOK_ASSERT_EQUAL(size_t(9), data.size());
    LOK_ASSERT_EQUAL(size_t(4), data._wids.size());
    LOK_ASSERT_EQUAL(unsigned(54), data._wids.back());
}

void WhiteBoxTests::testRectanglesIntersect()
{
    constexpr std::string_view testname = __func__;

    // these intersect
    LOK_ASSERT(TileDesc::rectanglesIntersect(1000, 1000, 2000, 1000,
                                                 2000, 1000, 2000, 1000));
    LOK_ASSERT(TileDesc::rectanglesIntersect(2000, 1000, 2000, 1000,
                                                 1000, 1000, 2000, 1000));

    LOK_ASSERT(TileDesc::rectanglesIntersect(1000, 1000, 2000, 1000,
                                                 3000, 2000, 1000, 1000));
    LOK_ASSERT(TileDesc::rectanglesIntersect(3000, 2000, 1000, 1000,
                                                 1000, 1000, 2000, 1000));

    // these don't
    LOK_ASSERT(!TileDesc::rectanglesIntersect(1000, 1000, 2000, 1000,
                                                  2000, 3000, 2000, 1000));
    LOK_ASSERT(!TileDesc::rectanglesIntersect(2000, 3000, 2000, 1000,
                                                  1000, 1000, 2000, 1000));

    LOK_ASSERT(!TileDesc::rectanglesIntersect(1000, 1000, 2000, 1000,
                                                  2000, 3000, 1000, 1000));
    LOK_ASSERT(!TileDesc::rectanglesIntersect(2000, 3000, 1000, 1000,
                                                  1000, 1000, 2000, 1000));
}

void WhiteBoxTests::testRectangleStaysInIntRange()
{
    constexpr std::string_view testname = __func__;

    constexpr int max = std::numeric_limits<int>::max();
    constexpr int min = std::numeric_limits<int>::min();

    // An edge that would fall outside the range of int keeps its start position.
    const Util::Rectangle outside(max - 10, min + 10, 100, -100);
    LOK_ASSERT_EQUAL(max - 10, outside.getRight());
    LOK_ASSERT_EQUAL(min + 10, outside.getBottom());

    // An edge that reaches the end of the range of int is kept.
    const Util::Rectangle inside(max - 100, min + 100, 100, -100);
    LOK_ASSERT_EQUAL(max, inside.getRight());
    LOK_ASSERT_EQUAL(min, inside.getBottom());

    // A width or height larger than an int can hold is clamped to the range of int.
    const Util::Rectangle huge =
        Util::Rectangle::create(-2000000000, 2000000000, 2000000000, -2000000000);
    LOK_ASSERT_EQUAL(max, huge.getWidth());
    LOK_ASSERT_EQUAL(min, huge.getHeight());

    const Util::Rectangle normal(5, 10, 100, 50);
    LOK_ASSERT_EQUAL(100, normal.getWidth());
    LOK_ASSERT_EQUAL(50, normal.getHeight());
}

void WhiteBoxTests::testJson()
{
    constexpr std::string_view testname = __func__;

    static const char* testString =
        R"({"BaseFileName":"SomeFile.pdf","DisableCopy":true,"DisableExport":true,"DisableInactiveMessages":true,"DisablePrint":true,"EnableOwnerTermination":true,"HideExportOption":true,"HidePrintOption":true,"OwnerId":"id@owner.com","PostMessageOrigin":"*","Size":193551,"UserCanWrite":true,"UserFriendlyName":"Owning user","UserId":"user@user.com","WatermarkText":null})";

    Poco::JSON::Object::Ptr object;
    LOK_ASSERT(JsonUtil::parseJSON(testString, object));

    std::size_t intValue = 0;
    JsonUtil::findJSONValue(object, "Size", intValue);
    LOK_ASSERT_EQUAL(static_cast<std::size_t>(193551), intValue);

    bool boolValue = false;
    JsonUtil::findJSONValue(object, "DisableCopy", boolValue);
    LOK_ASSERT_EQUAL(true, boolValue);

    std::string stringValue;
    JsonUtil::findJSONValue(object, "BaseFileName", stringValue);
    LOK_ASSERT_EQUAL_STR("SomeFile.pdf", stringValue);

    // Don't accept inexact key names.
    stringValue.clear();
    JsonUtil::findJSONValue(object, "basefilename", stringValue);
    LOK_ASSERT_EQUAL(std::string(), stringValue);

    JsonUtil::findJSONValue(object, "invalid", stringValue);
    LOK_ASSERT_EQUAL(std::string(), stringValue);

    JsonUtil::findJSONValue(object, "UserId", stringValue);
    LOK_ASSERT_EQUAL_STR("user@user.com", stringValue);
}

void WhiteBoxTests::testJsonFindIgnoreCase()
{
    constexpr std::string_view testname = __func__;

    // A host's 428 (Precondition Required) body carries {"Message": "..."} in any case.
    const auto message = [](const char* json) -> std::string
    {
        Poco::JSON::Object::Ptr object;
        std::string value;
        if (JsonUtil::parseJSON(json, object))
            JsonUtil::findJSONValueIgnoreCase(object, "Message", value);
        return value;
    };

    LOK_ASSERT_EQUAL_STR("Label it first", message(R"({"Message":"Label it first"})"));
    LOK_ASSERT_EQUAL_STR("Label it first", message(R"({"message":"Label it first"})"));
    LOK_ASSERT_EQUAL_STR("Label it first", message(R"({"MESSAGE":"Label it first"})"));

    // A near miss is not a match, and neither is a missing key or a body that isn't JSON.
    LOK_ASSERT_EQUAL_STR("", message(R"({"Messages":"Label it first"})"));
    LOK_ASSERT_EQUAL_STR("", message(R"({"Reason":"Label it first"})"));
    LOK_ASSERT_EQUAL_STR("", message("Label it first"));
    LOK_ASSERT_EQUAL_STR("", message(""));
}

void WhiteBoxTests::testWopiSecurityLabelFlag()
{
    constexpr std::string_view testname = __func__;

    // The CheckFileInfo contract WOPIFileInfo relies on for UserCanChangeSecurityLabel:
    // findJSONValue leaves the caller's default untouched when the key is absent (so the
    // default-true "can change" holds for an unset host), and parses an explicit value.
    const auto canChange = [](const char* json) -> bool
    {
        Poco::JSON::Object::Ptr object;
        JsonUtil::parseJSON(json, object);
        bool value = true; // WOPIFileInfo's default
        JsonUtil::findJSONValue(object, "UserCanChangeSecurityLabel", value);
        return value;
    };

    // Absent => allowed (default): an unset host setting keeps today's behaviour.
    LOK_ASSERT_EQUAL(true, canChange(R"({"BaseFileName":"test.docx"})"));
    // Explicit false => the marking is locked.
    LOK_ASSERT_EQUAL(false, canChange(R"({"UserCanChangeSecurityLabel":false})"));
    // Explicit true => allowed.
    LOK_ASSERT_EQUAL(true, canChange(R"({"UserCanChangeSecurityLabel":true})"));
}

void WhiteBoxTests::testAnonymization()
{
    constexpr std::string_view testname = __func__;

    static const std::string name = "some name with space";
    static const std::string filename = "filename.ext";
    static const std::string filenameTestx = "testx (6).odt";
    static const std::string path = "/path/to/filename.ext";
    static const std::string plainUrl
        = "http://localhost/owncloud/index.php/apps/richdocuments/wopi/files/"
          "736_ocgdpzbkm39u?access_token=Hn0zttjbwkvGWb5BHbDa5ArgTykJAyBl&access_token_ttl=0&"
          "permission=edit";
    static const std::string fileUrl = "http://localhost/owncloud/index.php/apps/richdocuments/"
                                       "wopi/files/736_ocgdpzbkm39u/"
                                       "secret.odt?access_token=Hn0zttjbwkvGWb5BHbDa5ArgTykJAyBl&"
                                       "access_token_ttl=0&permission=edit";

    std::uint64_t anonymizationSalt = 1111111111182589933;
    Anonymizer::initialize(true, anonymizationSalt);

    LOK_ASSERT_EQUAL_STR("#0#5e45aef91248a8aa#", Anonymizer::anonymizeUrl(name));
    LOK_ASSERT_EQUAL_STR("#1#8f8d95bd2a202d00#.odt", Anonymizer::anonymizeUrl(filenameTestx));
    LOK_ASSERT_EQUAL_STR("/path/to/#2#5c872b2d82ecc8a0#.ext", Anonymizer::anonymizeUrl(path));
    LOK_ASSERT_EQUAL_STR("http://localhost/owncloud/index.php/apps/richdocuments/wopi/files/"
                         "#3#22c6f0caad277666#?access_token=<hidden>&"
                         "access_token_ttl=0&permission=edit",
                         Anonymizer::anonymizeUrl(plainUrl));
    LOK_ASSERT_EQUAL_STR(
        "http://localhost/owncloud/index.php/apps/richdocuments/wopi/files/736_ocgdpzbkm39u/"
        "#4#294f0dfb18f6a80b#.odt?access_token=<hidden>&access_token_ttl=0&"
        "permission=edit",
        Anonymizer::anonymizeUrl(fileUrl));

    // The token is hidden wherever it is in the query, an empty one stays empty.
    LOK_ASSERT_EQUAL_STR("/wopi/files/#5#cf7a9bd16e20e732#?testname=x&access_token=<hidden>",
                         Anonymizer::anonymizeUrl("/wopi/files/1?testname=x&access_token=secret"));
    LOK_ASSERT_EQUAL_STR(
        "/wopi/files/#5#cf7a9bd16e20e732#?access_header=<hidden>&access_token=&permission=edit",
        Anonymizer::anonymizeUrl("/wopi/files/1?access_header=Authorization%3A%20Basic%20abc"
                                 "&access_token=&permission=edit"));

    anonymizationSalt = 0;
    Anonymizer::initialize(true, anonymizationSalt);

    LOK_ASSERT_EQUAL_STR("#0#42027f9b6df09510#", Anonymizer::anonymizeUrl(name));
    Anonymizer::mapAnonymized(name, name);
    LOK_ASSERT_EQUAL(name, Anonymizer::anonymizeUrl(name));

    LOK_ASSERT_EQUAL_STR("#1#366ab9ebe19ea09e#.ext", Anonymizer::anonymizeUrl(filename));
    Anonymizer::mapAnonymized("filename",
                              "filename"); // Identity map of the filename without extension.
    LOK_ASSERT_EQUAL(filename, Anonymizer::anonymizeUrl(filename));

    LOK_ASSERT_EQUAL_STR("#2#eac31ed57854de54#.odt", Anonymizer::anonymizeUrl(filenameTestx));
    Anonymizer::mapAnonymized("testx (6)",
                              "testx (6)"); // Identity map of the filename without extension.
    LOK_ASSERT_EQUAL(filenameTestx, Anonymizer::anonymizeUrl(filenameTestx));

    LOK_ASSERT_EQUAL(path, Anonymizer::anonymizeUrl(path));

    // The token is hidden in a percent-encoded query too.
    LOK_ASSERT_EQUAL_STR(
        "/cool/http%3A%2F%2Fhost%2Fwopi%2Ffiles%2F1%3Faccess_token%3D<hidden>%26permission%3Dedit"
        "/ws?WOPISrc=http%3A%2F%2Fhost%2Fwopi%2Ffiles%2F1&compat=/ws",
        Anonymizer::hideAuthorization(
            "/cool/http%3A%2F%2Fhost%2Fwopi%2Ffiles%2F1%3Faccess_token%3Dsecret%26permission%3Dedit"
            "/ws?WOPISrc=http%3A%2F%2Fhost%2Fwopi%2Ffiles%2F1&compat=/ws"));
    LOK_ASSERT_EQUAL_STR(
        "/cool/http%3A%2F%2Fhost%2Fwopi%2Ffiles%2F1%3Faccess_token%3D<hidden>/ws",
        Anonymizer::hideAuthorization(
            "/cool/http%3A%2F%2Fhost%2Fwopi%2Ffiles%2F1%3Faccess_token%3Dsecret/ws"));
    LOK_ASSERT_EQUAL_STR("/cool/http%3a%2f%2fhost%2fwopi%2ffiles%2f1%3faccess_token%3d<hidden>/ws",
                         Anonymizer::hideAuthorization(
                             "/cool/http%3a%2f%2fhost%2fwopi%2ffiles%2f1%3faccess_token%3dsecret/ws"));
    LOK_ASSERT_EQUAL_STR("GET /wopi/files/1?access_token=<hidden> HTTP/1.1",
                         Anonymizer::hideAuthorization(
                             "GET /wopi/files/1?access_token=secret HTTP/1.1"));
    LOK_ASSERT_EQUAL_STR("/cool/a%3Faccess_header%3D<hidden>%26access_token%3D<hidden>/ws",
                         Anonymizer::hideAuthorization(
                             "/cool/a%3Faccess_header%3Dbasic%26access_token%3Dsecret/ws"));
    LOK_ASSERT_EQUAL_STR("?my_access_token=kept&access_token_ttl=0",
                         Anonymizer::hideAuthorization("?my_access_token=kept&access_token_ttl=0"));
    LOK_ASSERT_EQUAL_STR(
        "/cool/collab/avatar?userId=u&token=<hidden>&WOPISrc=x",
        Anonymizer::hideAuthorization("/cool/collab/avatar?userId=u&token=secret&WOPISrc=x"));
    LOK_ASSERT_EQUAL_STR("?csrf_token=kept&token_ttl=0",
                         Anonymizer::hideAuthorization("?csrf_token=kept&token_ttl=0"));
    LOK_ASSERT_EQUAL_STR(
        "/cool/signin/callback?code=<hidden>&state=s1",
        Anonymizer::hideAuthorization("/cool/signin/callback?code=secret&state=s1"));
    LOK_ASSERT_EQUAL_STR("?barcode=kept&code_type=0",
                         Anonymizer::hideAuthorization("?barcode=kept&code_type=0"));

    const std::string plainUrlHidden =
        Util::replace(plainUrl, "Hn0zttjbwkvGWb5BHbDa5ArgTykJAyBl", "<hidden>");
    const std::string fileUrlHidden =
        Util::replace(fileUrl, "Hn0zttjbwkvGWb5BHbDa5ArgTykJAyBl", "<hidden>");

    const std::string urlAnonymized =
        Util::replace(plainUrlHidden, "736_ocgdpzbkm39u", "#3#f64fbe55134cd5f0#");
    LOK_ASSERT_EQUAL(urlAnonymized, Anonymizer::anonymizeUrl(plainUrl));
    Anonymizer::mapAnonymized("736_ocgdpzbkm39u", "736_ocgdpzbkm39u");
    LOK_ASSERT_EQUAL(plainUrlHidden, Anonymizer::anonymizeUrl(plainUrl));

    const std::string urlAnonymized2 =
        Util::replace(fileUrlHidden, "secret", "#4#dcac6c9cae1b3b95#");
    LOK_ASSERT_EQUAL(urlAnonymized2, Anonymizer::anonymizeUrl(fileUrl));
    Anonymizer::mapAnonymized("secret", "736_ocgdpzbkm39u");
    const std::string urlAnonymized3 = Util::replace(fileUrlHidden, "secret", "736_ocgdpzbkm39u");
    LOK_ASSERT_EQUAL(urlAnonymized3, Anonymizer::anonymizeUrl(fileUrl));
}

void WhiteBoxTests::testStat()
{
    constexpr std::string_view testname = __func__;

    FileUtil::Stat invalid("/missing/file/path");
    LOK_ASSERT(!invalid.good());
    LOK_ASSERT(invalid.bad());
    LOK_ASSERT(!invalid.exists());

    const std::string tmpFile = FileUtil::getSysTempDirectoryPath() + "/test_stat";
    std::ofstream ofs(tmpFile);
    FileUtil::Stat st(tmpFile);
    LOK_ASSERT(st.good());
    LOK_ASSERT(!st.bad());
    LOK_ASSERT(st.exists());
    LOK_ASSERT(!st.isDirectory());
    LOK_ASSERT(st.isFile());
    LOK_ASSERT(!st.isLink());

    // Modified-time tests.
    // Some test might fail when the system has a different resolution for file timestamps
    // and time_point. Specifically, if the filesystem has microsecond precision but time_point
    // has lower resolution (milliseconds or seconds, f.e.), modifiedTimepoint() will not match
    // modifiedTimeUs(), and the checks will fail.
    // So far, microseconds seem to be the lower common denominator. At least on Android and
    // iOS that's the precision of time_point (as of late 2020), but Linux servers have
    // nanosecond precision.

    LOK_ASSERT(std::chrono::time_point_cast<std::chrono::microseconds>(st.modifiedTimepoint())
                   .time_since_epoch()
                   .count()
               == static_cast<long>(st.modifiedTimeUs()));
    LOK_ASSERT(std::chrono::time_point_cast<std::chrono::milliseconds>(st.modifiedTimepoint())
                   .time_since_epoch()
                   .count()
               == static_cast<long>(st.modifiedTimeMs()));
    LOK_ASSERT(std::chrono::time_point_cast<std::chrono::seconds>(st.modifiedTimepoint())
                   .time_since_epoch()
                   .count()
               == static_cast<long>(st.modifiedTimeMs() / 1000));
    LOK_ASSERT_EQUAL(static_cast<long>(st.modifiedTimeMs() / 1000), st.modifiedTime().tv_sec);
    LOK_ASSERT(st.modifiedTime().tv_nsec / 1000
               == static_cast<long>(st.modifiedTimeUs())
                      - (st.modifiedTime().tv_sec * 1000 * 1000));

    ofs.close();
    FileUtil::removeFile(tmpFile);
}

namespace
{
/// The largest single block PeakAllocator has been asked for, so a test can say what a read
/// reserved and not only what it returned.
std::size_t gPeakAllocation = 0;

/// Stateless on purpose. A string constructed from an allocator default-constructs one of its own
/// to compare against, which a copy-on-write string library does even for an empty string, so an
/// allocator that carries a pointer cannot be used here.
template <typename T> struct PeakAllocator
{
    using value_type = T;

    PeakAllocator() = default;

    template <typename U> PeakAllocator(const PeakAllocator<U>&) {}

    T* allocate(std::size_t n)
    {
        gPeakAllocation = std::max(gPeakAllocation, n * sizeof(T));
        return static_cast<T*>(::operator new(n * sizeof(T)));
    }

    void deallocate(T* p, std::size_t) { ::operator delete(p); }

    bool operator==(const PeakAllocator&) const { return true; }
    bool operator!=(const PeakAllocator&) const { return false; }
};

using CountedString = std::basic_string<char, std::char_traits<char>, PeakAllocator<char>>;
}

void WhiteBoxTests::testKeyedFromFile()
{
    constexpr std::string_view testname = __func__;

    const std::string tmpFile = FileUtil::getSysTempDirectoryPath() + "/test_keyed_from_file";

    // memory.events, where oom comes before oom_kill and is a prefix of it, so
    // a reader matching on a prefix answers either key with the wrong number.
    {
        std::ofstream ofs(tmpFile, std::ios::trunc);
        ofs << "low 0\nhigh 0\nmax 12\noom 3\noom_kill 42\noom_group_kill 7\n";
    }
    LOK_ASSERT_EQUAL(static_cast<std::size_t>(42), Util::getKeyedFromFile(tmpFile, "oom_kill"));
    LOK_ASSERT_EQUAL(static_cast<std::size_t>(3), Util::getKeyedFromFile(tmpFile, "oom"));
    LOK_ASSERT_EQUAL(static_cast<std::size_t>(7),
                     Util::getKeyedFromFile(tmpFile, "oom_group_kill"));

    // memory.oom_control of cgroup v1, which lists oom_kill_disable first and
    // is the other way a prefix match answers oom_kill with the wrong number.
    {
        std::ofstream ofs(tmpFile, std::ios::trunc);
        ofs << "oom_kill_disable 1\nunder_oom 0\noom_kill 9\n";
    }
    LOK_ASSERT_EQUAL(static_cast<std::size_t>(9), Util::getKeyedFromFile(tmpFile, "oom_kill"));
    LOK_ASSERT_EQUAL(static_cast<std::size_t>(1),
                     Util::getKeyedFromFile(tmpFile, "oom_kill_disable"));

    // A key the kernel does not write, a line with no value, and a value that
    // is not a number all read as zero rather than throwing.
    LOK_ASSERT_EQUAL(static_cast<std::size_t>(0), Util::getKeyedFromFile(tmpFile, "oom_kills"));
    {
        std::ofstream ofs(tmpFile, std::ios::trunc);
        ofs << "oom_kill\noom_kill unknown\n";
    }
    LOK_ASSERT_EQUAL(static_cast<std::size_t>(0), Util::getKeyedFromFile(tmpFile, "oom_kill"));

    FileUtil::removeFile(tmpFile);

    // A file that is not there is not an error either: the kernel adds these
    // keys over time and older ones have no such file at all.
    LOK_ASSERT_EQUAL(static_cast<std::size_t>(0), Util::getKeyedFromFile(tmpFile, "oom_kill"));
}

void WhiteBoxTests::testReadFile()
{
    constexpr std::string_view testname = __func__;

    const std::string tmpFile = FileUtil::getSysTempDirectoryPath() + "/test_read_file";

    // A file whose size the filesystem knows is read in one go.
    {
        std::ofstream ofs(tmpFile);
        ofs << "hello";
    }
    std::string data;
    LOK_ASSERT_EQUAL(static_cast<ssize_t>(5), FileUtil::readFile(tmpFile, data));
    LOK_ASSERT_EQUAL(std::string("hello"), data);

    // An empty file reads as empty, and asks for a block of its own size rather than one of
    // the size limit it was allowed to grow to.
    {
        std::ofstream ofs(tmpFile, std::ios::trunc);
    }
    constexpr std::size_t hugeLimit = 500 * 1024 * 1024;
    gPeakAllocation = 0;
    CountedString contents;
    LOK_ASSERT_EQUAL(static_cast<ssize_t>(0), FileUtil::readFile(tmpFile, contents, hugeLimit));
    LOK_ASSERT(contents.empty());
    LOK_ASSERT(gPeakAllocation < 1024 * 1024);

    FileUtil::removeFile(tmpFile);

#if defined(__linux__)
    // A file in /proc reports a size of zero and still has content, which is the case the
    // step-by-step read exists for.
    std::string status;
    const ssize_t size = FileUtil::readFile("/proc/self/status", status);
    LOK_ASSERT(size > 0);
    LOK_ASSERT_EQUAL(static_cast<std::size_t>(size), status.size());
    LOK_ASSERT(status.starts_with("Name:"));

    // Content over maxSize is an error also when the size is not known up front.
    std::string clipped;
    LOK_ASSERT_EQUAL(static_cast<ssize_t>(-1), FileUtil::readFile("/proc/self/status", clipped, 128));
    LOK_ASSERT(clipped.empty());

    // The overload that returns the buffer reads the same content.
    const std::unique_ptr<std::vector<char>> owned = FileUtil::readFile("/proc/self/status");
    LOK_ASSERT(owned);
    LOK_ASSERT(Util::toString(*owned).starts_with("Name:"));
#endif

    // A file that cannot be read yields a null pointer.
    LOK_ASSERT(!FileUtil::readFile("/missing/file/path"));
}

void WhiteBoxTests::testIsPlainFileName()
{
    constexpr std::string_view testname = __func__;

    LOK_ASSERT(FileUtil::isPlainFileName("hello.odt"));
    LOK_ASSERT(FileUtil::isPlainFileName("..hidden"));
    LOK_ASSERT(FileUtil::isPlainFileName("a..b"));

    LOK_ASSERT(!FileUtil::isPlainFileName(""));
    LOK_ASSERT(!FileUtil::isPlainFileName("."));
    LOK_ASSERT(!FileUtil::isPlainFileName(".."));
    LOK_ASSERT(!FileUtil::isPlainFileName("dir/file.odt"));
    LOK_ASSERT(!FileUtil::isPlainFileName("dir\\file.odt"));
    LOK_ASSERT(!FileUtil::isPlainFileName("/file.odt"));
    LOK_ASSERT(!FileUtil::isPlainFileName("file.odt/"));
    LOK_ASSERT(!FileUtil::isPlainFileName("file\nname.odt"));
    LOK_ASSERT(!FileUtil::isPlainFileName("file\x7fname.odt"));
}

namespace
{
/// The path buildLocalPathToJail gives, with each "//" made a single "/".
std::string jailPath(bool usingMountNamespaces, const std::string& jailRoot,
                     const std::string& path)
{
    return Poco::Path(FileUtil::buildLocalPathToJail(usingMountNamespaces, jailRoot, path))
        .toString();
}
} // namespace

void WhiteBoxTests::testBuildLocalPathToJail()
{
    constexpr std::string_view testname = __func__;

    const std::string dir = FileUtil::createRandomTmpDir();
    FileUtil::OwnedFile dirCleanup(dir, /*recursive=*/true);
    const std::string jailRoot = dir + "/jails/jailid";

    LOK_ASSERT_EQUAL(jailRoot + "/user/docs/hello.odt",
                     jailPath(false, jailRoot, "/user/docs/hello.odt"));
    LOK_ASSERT_EQUAL(jailRoot + "/tmp/", jailPath(false, jailRoot, "/tmp/"));
    LOK_ASSERT_EQUAL(jailRoot + "/user/hello.odt",
                     jailPath(false, jailRoot, "user/./docs/../hello.odt"));

    LOK_ASSERT_EQUAL(jailRoot + "/", jailPath(false, jailRoot, ""));
    LOK_ASSERT_EQUAL(jailRoot + "/", jailPath(false, jailRoot, "/"));
    LOK_ASSERT_EQUAL(jailRoot + "/user/", jailPath(false, jailRoot, "/user/docs/.."));
    // A ".." after "//" removes the name before the "//".
    LOK_ASSERT_EQUAL(jailRoot + "/hello.odt", jailPath(false, jailRoot, "/user//../hello.odt"));

    // A path with a ".." above the jail root gives no path.
    LOK_ASSERT_EQUAL(std::string(), jailPath(false, jailRoot, "../../hello.odt"));
    LOK_ASSERT_EQUAL(std::string(), jailPath(false, jailRoot, "/user/../../user/hello.odt"));
    LOK_ASSERT_EQUAL(std::string(), jailPath(false, jailRoot, "/.."));
    LOK_ASSERT_EQUAL(std::string(), jailPath(false, jailRoot, "//.."));
    LOK_ASSERT(!FileUtil::Stat(dir + "/hello.odt").exists());

    // With mount namespaces, the jail's /tmp is where it is mounted from.
    LOK_ASSERT_EQUAL(dir + "/jails/tmp/cool-jailid/hello.odt",
                     jailPath(true, jailRoot, "/tmp/hello.odt"));
    LOK_ASSERT_EQUAL(std::string(), jailPath(true, jailRoot, "../tmp/hello.odt"));
    LOK_ASSERT_EQUAL(jailRoot + "/user/hello.odt",
                     jailPath(true, jailRoot, "/user/hello.odt"));
    LOK_ASSERT_EQUAL(jailRoot + "/user/hello.odt",
                     jailPath(true, jailRoot, "/tmp/../user/hello.odt"));
    LOK_ASSERT_EQUAL(dir + "/jails/tmp/cool-jailid/", jailPath(true, jailRoot, "/tmp"));
    LOK_ASSERT_EQUAL(dir + "/jails/tmp/cool-jailid/", jailPath(true, jailRoot, "tmp"));
}

void WhiteBoxTests::testResolveRealpath()
{
    constexpr std::string_view testname = __func__;

    const std::string dir = FileUtil::createRandomTmpDir();
    FileUtil::OwnedFile dirCleanup(dir, /*recursive=*/true);
    const std::string realDir = FileUtil::realpath(dir);
    std::ofstream(dir + "/hello.odt") << "hello";
    LOK_ASSERT_EQUAL(0, symlink("hello.odt", (dir + "/same.odt").c_str()));
    LOK_ASSERT_EQUAL(0, symlink("loop.odt", (dir + "/loop.odt").c_str()));

    // An existing file and a link to it both resolve to the file.
    LOK_ASSERT_EQUAL(realDir + "/hello.odt",
                     FileUtil::resolveRealpath((dir + "/hello.odt").c_str()).value_or(""));
    LOK_ASSERT_EQUAL(realDir + "/hello.odt",
                     FileUtil::resolveRealpath((dir + "/same.odt").c_str()).value_or(""));

    // A missing file and a link that points to itself resolve to nothing.
    LOK_ASSERT(!FileUtil::resolveRealpath((dir + "/missing.odt").c_str()));
    LOK_ASSERT(!FileUtil::resolveRealpath((dir + "/loop.odt").c_str()));
}

void WhiteBoxTests::testFindFileInJail()
{
    constexpr std::string_view testname = __func__;

    const std::string dir = FileUtil::createRandomTmpDir();
    FileUtil::OwnedFile dirCleanup(dir, /*recursive=*/true);
    const std::string jailRoot = dir + "/jails/jailid";
    Poco::File(jailRoot + "/user/docs").createDirectories();
    std::ofstream(jailRoot + "/user/docs/hello.odt") << "hello";
    std::ofstream(dir + "/outside.odt") << "outside";
    LOK_ASSERT_EQUAL(0, symlink("hello.odt", (jailRoot + "/user/docs/same.odt").c_str()));
    LOK_ASSERT_EQUAL(0, symlink((dir + "/outside.odt").c_str(),
                                (jailRoot + "/user/docs/outside.odt").c_str()));
    LOK_ASSERT_EQUAL(0, symlink(dir.c_str(), (jailRoot + "/user/out").c_str()));

    LOK_ASSERT_EQUAL(jailRoot + "/user/docs/hello.odt",
                     FileUtil::findFileInJail(false, jailRoot, "user/docs/hello.odt"));
    LOK_ASSERT_EQUAL(std::string(),
                     FileUtil::findFileInJail(false, jailRoot, "../user/docs/hello.odt"));
    LOK_ASSERT_EQUAL(jailRoot + "/user/docs/same.odt",
                     FileUtil::findFileInJail(false, jailRoot, "user/docs/same.odt"));

    // A link whose target is outside the jail names no file in it.
    LOK_ASSERT_EQUAL(std::string(),
                     FileUtil::findFileInJail(false, jailRoot, "user/docs/outside.odt"));
    LOK_ASSERT_EQUAL(std::string(),
                     FileUtil::findFileInJail(false, jailRoot, "user/out/outside.odt"));

    // A missing file is not found, and no directory is made for it.
    LOK_ASSERT_EQUAL(std::string(),
                     FileUtil::findFileInJail(false, jailRoot, "user/docs/missing/hello.odt"));
    LOK_ASSERT(!FileUtil::Stat(jailRoot + "/user/docs/missing").exists());

    // With mount namespaces, a file in the jail's /tmp is found where /tmp is mounted from.
    Poco::File(dir + "/jails/tmp/cool-jailid").createDirectories();
    std::ofstream(dir + "/jails/tmp/cool-jailid/media.mp4") << "media";
    LOK_ASSERT_EQUAL(dir + "/jails/tmp/cool-jailid/media.mp4",
                     FileUtil::findFileInJail(true, jailRoot, "tmp/media.mp4"));
    LOK_ASSERT_EQUAL(0, symlink((dir + "/outside.odt").c_str(),
                                (dir + "/jails/tmp/cool-jailid/outside.mp4").c_str()));
    LOK_ASSERT_EQUAL(std::string(), FileUtil::findFileInJail(true, jailRoot, "tmp/outside.mp4"));
}

namespace
{
/// A new file in dir with the given content.
std::string stagedFile(const std::string& dir, const std::string& content)
{
    const std::string path = dir + "/staged-" + Util::rng::getFilename(8);
    std::ofstream(path) << content;
    return path;
}

/// The first line of the file at path.
std::string fileContents(const std::string& path)
{
    std::string line;
    std::getline(std::ifstream(path), line);
    return line;
}

/// The bytes of the file open at fd, which is closed afterwards, after checking that fd is in
/// blocking mode.
std::string openedContents(int fd)
{
    constexpr std::string_view testname = __func__;
    LOK_ASSERT(fd >= 0);

    const int flags = ::fcntl(fd, F_GETFL);
    std::string contents;
    char buffer[256];
    ssize_t count;
    while ((count = ::read(fd, buffer, sizeof(buffer))) > 0)
        contents.append(buffer, count);
    ::close(fd);
    LOK_ASSERT(flags >= 0);
    LOK_ASSERT_EQUAL(0, flags & O_NONBLOCK);
    LOK_ASSERT_EQUAL(ssize_t(0), count);
    return contents;
}
} // namespace

void WhiteBoxTests::testMoveFileIntoJail()
{
    constexpr std::string_view testname = __func__;

    const std::string dir = FileUtil::createRandomTmpDir();
    FileUtil::OwnedFile dirCleanup(dir, /*recursive=*/true);
    const std::string jailRoot = dir + "/jails/jailid";
    const std::string outside = dir + "/outside";
    Poco::File(jailRoot).createDirectories();
    Poco::File(outside).createDirectories();
    std::ofstream(outside + "/target.txt") << "untouched";

    // The directories on the way are made, and the file is moved in.
    std::string from = stagedFile(dir, "pasted");
    LOK_ASSERT(!FileUtil::moveFileIntoJail(false, jailRoot, "/user/docs/clipboards/clip.txt", from)
                    .empty());
    LOK_ASSERT(!FileUtil::Stat(from).exists());
    LOK_ASSERT_EQUAL(std::string("pasted"), fileContents(jailRoot + "/user/docs/clipboards/clip.txt"));

    // A directory on the way that is a link is not opened, and the staged file stays.
    LOK_ASSERT_EQUAL(0, symlink(outside.c_str(), (jailRoot + "/user/docs/linked").c_str()));
    from = stagedFile(dir, "pasted");
    LOK_ASSERT(FileUtil::moveFileIntoJail(false, jailRoot, "/user/docs/linked/new.txt", from)
                   .empty());
    LOK_ASSERT(!FileUtil::Stat(outside + "/new.txt").exists());
    LOK_ASSERT_EQUAL(std::string("pasted"), fileContents(from));

    // A link at the file's own name is replaced by the file.
    LOK_ASSERT_EQUAL(0, symlink((outside + "/target.txt").c_str(),
                                (jailRoot + "/user/docs/clipboards/target.txt").c_str()));
    LOK_ASSERT(!FileUtil::moveFileIntoJail(false, jailRoot, "/user/docs/clipboards/target.txt",
                                           stagedFile(dir, "pasted"))
                    .empty());
    LOK_ASSERT_EQUAL(std::string("untouched"), fileContents(outside + "/target.txt"));
    LOK_ASSERT(!FileUtil::Stat(jailRoot + "/user/docs/clipboards/target.txt", /*link=*/true)
                    .isLink());
    LOK_ASSERT_EQUAL(std::string("pasted"),
                     fileContents(jailRoot + "/user/docs/clipboards/target.txt"));

    // A path with ".." above the jail root moves nothing.
    LOK_ASSERT(FileUtil::moveFileIntoJail(false, jailRoot, "../../outside/climb.txt",
                                          stagedFile(dir, "pasted"))
                   .empty());
    LOK_ASSERT(!FileUtil::Stat(outside + "/climb.txt").exists());

    // With mount namespaces, the jail's /tmp is where /tmp is mounted from.
    Poco::File(dir + "/jails/tmp/cool-jailid").createDirectories();
    LOK_ASSERT(!FileUtil::moveFileIntoJail(true, jailRoot, "/tmp/user/docs/clipboards/clip.txt",
                                           stagedFile(dir, "pasted"))
                    .empty());
    LOK_ASSERT_EQUAL(std::string("pasted"),
                     fileContents(dir + "/jails/tmp/cool-jailid/user/docs/clipboards/clip.txt"));

    // Without bind mounts, where /tmp is mounted from is a link to the jail's own /tmp.
    const std::string linkedJailRoot = dir + "/jails/linkedid";
    Poco::File(linkedJailRoot + "/tmp").createDirectories();
    LOK_ASSERT_EQUAL(0, symlink((linkedJailRoot + "/tmp").c_str(),
                                (dir + "/jails/tmp/cool-linkedid").c_str()));
    LOK_ASSERT(!FileUtil::moveFileIntoJail(true, linkedJailRoot, "/tmp/clip.txt",
                                           stagedFile(dir, "pasted"))
                    .empty());
    LOK_ASSERT_EQUAL(std::string("pasted"), fileContents(linkedJailRoot + "/tmp/clip.txt"));

    // A jail /tmp that is itself a link is not followed.
    const std::string linkTmpJailRoot = dir + "/jails/linktmpid";
    Poco::File(linkTmpJailRoot).createDirectories();
    LOK_ASSERT_EQUAL(0, symlink(outside.c_str(), (linkTmpJailRoot + "/tmp").c_str()));
    LOK_ASSERT_EQUAL(0, symlink((linkTmpJailRoot + "/tmp").c_str(),
                                (dir + "/jails/tmp/cool-linktmpid").c_str()));
    LOK_ASSERT(FileUtil::moveFileIntoJail(true, linkTmpJailRoot, "/tmp/moved.txt",
                                          stagedFile(dir, "pasted"))
                   .empty());
    LOK_ASSERT(!FileUtil::Stat(outside + "/moved.txt").exists());

    // From another file system the file is copied in, and the staged one is still gone.
    // createRandomTmpDir returns its root when it cannot make a directory there.
    const std::string otherDir = FileUtil::Stat("/dev/shm").isDirectory()
                                     ? FileUtil::createRandomTmpDir("/dev/shm")
                                     : std::string();
    if (otherDir.starts_with("/dev/shm/") &&
        FileUtil::Stat(otherDir).sb().st_dev != FileUtil::Stat(jailRoot).sb().st_dev)
    {
        FileUtil::OwnedFile otherCleanup(otherDir, /*recursive=*/true);
        from = otherDir + "/staged";
        std::ofstream(from) << "copied";
        LOK_ASSERT(!FileUtil::moveFileIntoJail(false, jailRoot, "/user/docs/clipboards/copied.txt",
                                               from)
                        .empty());
        LOK_ASSERT_EQUAL(std::string("copied"),
                         fileContents(jailRoot + "/user/docs/clipboards/copied.txt"));
        LOK_ASSERT(!FileUtil::Stat(from).exists());
    }
    else
        TST_LOG("No second file system in /dev/shm, so the copy between file systems is untested");
}

void WhiteBoxTests::testOpenFileInJail()
{
    constexpr std::string_view testname = __func__;

    const std::string dir = FileUtil::createRandomTmpDir();
    FileUtil::OwnedFile dirCleanup(dir, /*recursive=*/true);
    const std::string jailRoot = dir + "/jails/jailid";
    const std::string outside = dir + "/outside";
    Poco::File(jailRoot + "/user/docs/abc").createDirectories();
    Poco::File(outside).createDirectories();
    std::ofstream(outside + "/secret.txt") << "secret";
    std::ofstream(jailRoot + "/user/docs/abc/doc.odt") << "document";

    // A file in the jail is opened.
    LOK_ASSERT_EQUAL(std::string("document"),
                     openedContents(FileUtil::openFileInJail(false, jailRoot,
                                                             "/user/docs/abc/doc.odt")));

    // A link at the file's own name is not followed.
    LOK_ASSERT_EQUAL(0, symlink((outside + "/secret.txt").c_str(),
                                (jailRoot + "/user/docs/abc/link.odt").c_str()));
    LOK_ASSERT_EQUAL(-1, FileUtil::openFileInJail(false, jailRoot, "/user/docs/abc/link.odt"));

    // A link to a directory on the way is not followed.
    LOK_ASSERT_EQUAL(0, symlink(outside.c_str(), (jailRoot + "/user/docs/linked").c_str()));
    LOK_ASSERT_EQUAL(-1, FileUtil::openFileInJail(false, jailRoot, "/user/docs/linked/secret.txt"));

    // A directory, a missing file and a path with ".." above the jail root are not opened, and
    // nothing is made on the way.
    LOK_ASSERT_EQUAL(-1, FileUtil::openFileInJail(false, jailRoot, "/user/docs/abc"));
    LOK_ASSERT_EQUAL(-1, FileUtil::openFileInJail(false, jailRoot, "/user/missing/doc.odt"));
    LOK_ASSERT(!FileUtil::Stat(jailRoot + "/user/missing").exists());
    LOK_ASSERT_EQUAL(-1, FileUtil::openFileInJail(false, jailRoot, "../../outside/secret.txt"));

    // A FIFO at the name is not opened, and the open returns without waiting for a writer.
    LOK_ASSERT_EQUAL(0, mkfifo((jailRoot + "/user/docs/abc/fifo.odt").c_str(), 0600));
    LOK_ASSERT_EQUAL(-1, FileUtil::openFileInJail(false, jailRoot, "/user/docs/abc/fifo.odt"));

    // With mount namespaces, the jail's /tmp is where /tmp is mounted from.
    Poco::File(dir + "/jails/tmp/cool-jailid/user/docs/abc").createDirectories();
    std::ofstream(dir + "/jails/tmp/cool-jailid/user/docs/abc/doc.odt") << "mounted";
    LOK_ASSERT_EQUAL(std::string("mounted"),
                     openedContents(FileUtil::openFileInJail(true, jailRoot,
                                                             "/tmp/user/docs/abc/doc.odt")));

    // A local path in the jail is opened from the jail root, or from where its /tmp is mounted
    // from, and a link to a directory on the way is not followed.
    LOK_ASSERT_EQUAL(std::string("document"),
                     openedContents(FileUtil::openLocalFileInJail(
                         false, jailRoot, jailRoot + "/user/docs/abc/doc.odt")));
    LOK_ASSERT_EQUAL(std::string("mounted"),
                     openedContents(FileUtil::openLocalFileInJail(
                         true, jailRoot, dir + "/jails/tmp/cool-jailid/user/docs/abc/doc.odt")));
    LOK_ASSERT_EQUAL(-1, FileUtil::openLocalFileInJail(false, jailRoot,
                                                       jailRoot + "/user/docs/linked/secret.txt"));
    LOK_ASSERT_EQUAL(-1, FileUtil::openLocalFileInJail(false, jailRoot, outside + "/secret.txt"));
    LOK_ASSERT_EQUAL(-1, FileUtil::openLocalFileInJail(false, jailRoot,
                                                       jailRoot + "-other/user/docs/abc/doc.odt"));
    LOK_ASSERT_EQUAL(-1, FileUtil::openLocalFileInJail(false, jailRoot,
                                                       jailRoot + "/../../outside/secret.txt"));

    // A file through a linked directory, a file outside the jail, a path with ".." and a
    // directory all stay.
    LOK_ASSERT(!FileUtil::removeLocalFileInJail(false, jailRoot,
                                                jailRoot + "/user/docs/linked/secret.txt"));
    LOK_ASSERT(!FileUtil::removeLocalFileInJail(false, jailRoot, outside + "/secret.txt"));
    LOK_ASSERT(!FileUtil::removeLocalFileInJail(false, jailRoot,
                                                jailRoot + "/../../outside/secret.txt"));
    LOK_ASSERT(!FileUtil::removeLocalFileInJail(false, jailRoot, jailRoot + "/user/docs/abc"));
    LOK_ASSERT(FileUtil::Stat(jailRoot + "/user/docs/abc").exists());

    // A file in the jail is copied out of it, and a file through a linked directory is not.
    LOK_ASSERT(FileUtil::copyLocalFileFromJail(false, jailRoot, jailRoot + "/user/docs/abc/doc.odt",
                                               dir + "/copy.odt"));
    LOK_ASSERT_EQUAL(std::string("document"),
                     openedContents(::open((dir + "/copy.odt").c_str(), O_RDONLY | O_CLOEXEC)));
    LOK_ASSERT(!FileUtil::copyLocalFileFromJail(
        false, jailRoot, jailRoot + "/user/docs/linked/secret.txt", dir + "/linked.txt"));
    LOK_ASSERT(!FileUtil::Stat(dir + "/linked.txt").exists());

    // A file that is already there is not copied over.
    std::ofstream(jailRoot + "/user/docs/abc/other.odt") << "other";
    LOK_ASSERT(!FileUtil::copyLocalFileFromJail(
        false, jailRoot, jailRoot + "/user/docs/abc/other.odt", dir + "/copy.odt"));
    LOK_ASSERT_EQUAL(std::string("document"),
                     openedContents(::open((dir + "/copy.odt").c_str(), O_RDONLY | O_CLOEXEC)));

    // A link at the name is removed and what it points to stays.
    LOK_ASSERT(FileUtil::removeLocalFileInJail(false, jailRoot,
                                               jailRoot + "/user/docs/abc/link.odt"));
    LOK_ASSERT(FileUtil::Stat(outside + "/secret.txt").exists());

    // A file in the jail is removed once, from the jail root or from where its /tmp is mounted
    // from.
    LOK_ASSERT(FileUtil::removeLocalFileInJail(false, jailRoot,
                                               jailRoot + "/user/docs/abc/doc.odt"));
    LOK_ASSERT(!FileUtil::Stat(jailRoot + "/user/docs/abc/doc.odt").exists());
    LOK_ASSERT(!FileUtil::removeLocalFileInJail(false, jailRoot,
                                                jailRoot + "/user/docs/abc/doc.odt"));
    LOK_ASSERT(FileUtil::removeLocalFileInJail(
        true, jailRoot, dir + "/jails/tmp/cool-jailid/user/docs/abc/doc.odt"));
    LOK_ASSERT(!FileUtil::Stat(dir + "/jails/tmp/cool-jailid/user/docs/abc/doc.odt").exists());

    // A file is renamed within its directory, and a link at the name is renamed itself. A name
    // in another directory, a missing file and a file through a linked directory are refused.
    const std::string abc = jailRoot + "/user/docs/abc";
    std::ofstream(abc + "/old.odt") << "old";
    LOK_ASSERT(FileUtil::renameLocalFileInJail(false, jailRoot, abc + "/old.odt",
                                               abc + "/new.odt"));
    LOK_ASSERT(!FileUtil::Stat(abc + "/old.odt").exists());
    LOK_ASSERT_EQUAL(std::string("old"),
                     openedContents(FileUtil::openFileInJail(false, jailRoot,
                                                             "/user/docs/abc/new.odt")));
    LOK_ASSERT(!FileUtil::renameLocalFileInJail(false, jailRoot, abc + "/new.odt",
                                                jailRoot + "/user/docs/new.odt"));
    Poco::File(jailRoot + "/user/docs/abd").createDirectories();
    LOK_ASSERT(!FileUtil::renameLocalFileInJail(false, jailRoot, abc + "/new.odt",
                                                jailRoot + "/user/docs/abd/new.odt"));
    LOK_ASSERT(FileUtil::Stat(abc + "/new.odt").exists());
    LOK_ASSERT(!FileUtil::renameLocalFileInJail(false, jailRoot, abc + "/missing.odt",
                                                abc + "/found.odt"));
    LOK_ASSERT_EQUAL(0, symlink((outside + "/secret.txt").c_str(), (abc + "/link.odt").c_str()));
    LOK_ASSERT(FileUtil::renameLocalFileInJail(false, jailRoot, abc + "/link.odt",
                                               abc + "/moved-link.odt"));
    LOK_ASSERT_EQUAL(-1,
                     FileUtil::openFileInJail(false, jailRoot, "/user/docs/abc/moved-link.odt"));
    LOK_ASSERT(!FileUtil::renameLocalFileInJail(false, jailRoot,
                                                jailRoot + "/user/docs/linked/secret.txt",
                                                jailRoot + "/user/docs/linked/renamed.txt"));
    LOK_ASSERT(FileUtil::Stat(outside + "/secret.txt").exists());
}

void WhiteBoxTests::testStringCompare()
{
    constexpr std::string_view testname = __func__;

    LOK_ASSERT(Util::iequal("abcd", "abcd"));
    LOK_ASSERT(Util::iequal("aBcd", "abCd"));
    LOK_ASSERT(Util::iequal("", ""));

    LOK_ASSERT(!Util::iequal("abcd", "abc"));
    LOK_ASSERT(!Util::iequal("abc", "abcd"));
    LOK_ASSERT(!Util::iequal("abc", "abcd"));

    LOK_ASSERT(!Util::iequal("abc", 3, "abcd", 4));

    // Bytes outside ASCII, which are negative where char is signed, are compared and lower-cased
    // as they are: the UTF-8 bytes of 'É' and 'é' differ, and neither changes.
    LOK_ASSERT(Util::iequal("caf\xC3\xA9", "CAF\xC3\xA9"));
    LOK_ASSERT(!Util::iequal("\xC3\x89", "\xC3\xA9"));
    LOK_ASSERT_EQUAL_STR("caf\xC3\x89\xFF", Util::toLower("CAF\xC3\x89\xFF"));
}

void WhiteBoxTests::testJsonUtilEscapeJSONValue()
{
    constexpr std::string_view testname = __func__;

    constexpr std::string_view in = "domain\\username";
    const std::string expected = "domain\\\\username";
    LOK_ASSERT_EQUAL(JsonUtil::escapeJSONValue(in), expected);

    LOK_ASSERT_EQUAL(
        std::string("a\\u0001b\\u001Bc\\u001F"),
        JsonUtil::escapeJSONValue("a\x01" "b\x1b" "c\x1f"));

    LOK_ASSERT_EQUAL(
        std::string("a\\u2028b\\u2029c"),
        JsonUtil::escapeJSONValue("a\xE2\x80\xA8" "b\xE2\x80\xA9" "c"));
}

namespace
{
STATE_ENUM(TestState, First, Second, Last);
}

void WhiteBoxTests::testStateEnum()
{
    constexpr std::string_view testname = __func__;

    LOK_ASSERT_EQUAL_STR("TestState::First", name(TestState::First));
    LOK_ASSERT_EQUAL_STR("TestState::Second", name(TestState::Second));
    LOK_ASSERT_EQUAL_STR("TestState::Last", name(TestState::Last));

    LOK_ASSERT_EQUAL_STR("First", nameShort(TestState::First));
    LOK_ASSERT_EQUAL_STR("Second", nameShort(TestState::Second));
    LOK_ASSERT_EQUAL_STR("Last", nameShort(TestState::Last));

    TestState e = TestState::First;

    e = TestState::First;
    LOK_ASSERT_EQUAL_STR("TestState::First", name(e));
    e = TestState::Second;
    LOK_ASSERT_EQUAL_STR("TestState::Second", name(e));
    e = TestState::Last;
    LOK_ASSERT_EQUAL_STR("TestState::Last", name(e));

    e = TestState::First;
    LOK_ASSERT_EQUAL_STR("First", nameShort(e));
    e = TestState::Second;
    LOK_ASSERT_EQUAL_STR("Second", nameShort(e));
    e = TestState::Last;
    LOK_ASSERT_EQUAL_STR("Last", nameShort(e));

    std::ostringstream oss;

    e = TestState::First;
    oss << e;
    LOK_ASSERT_EQUAL_STR("TestState::First", oss.str());
    oss.str("");

    e = TestState::Second;
    oss << e;
    LOK_ASSERT_EQUAL_STR("TestState::Second", oss.str());
    oss.str("");

    e = TestState::Last;
    oss << e;
    LOK_ASSERT_EQUAL_STR("TestState::Last", oss.str());
    oss.str("");
}

void WhiteBoxTests::testFindInVector()
{
    constexpr std::string_view testname = __func__;
    std::string s("fooBarfooBaz");
    std::vector<char> v(s.begin(), s.end());

    // Normal case, we find the first "foo".
    std::size_t ret = Util::findInVector(v, "foo");
    std::size_t expected = 0;
    LOK_ASSERT_EQUAL(expected, ret);

    // Offset, so we find the second "foo".
    ret = Util::findInVector(v, "foo", 1);
    expected = 6;
    LOK_ASSERT_EQUAL(expected, ret);

    // Negative testing.
    ret = Util::findInVector(v, "blah");
    expected = std::string::npos;
    LOK_ASSERT_EQUAL(expected, ret);
}

void WhiteBoxTests::testLoggedRequestHeaders()
{
    constexpr std::string_view testname = __func__;

    // A logged request shows its headers, two of them with a placeholder for the value.
    Poco::Net::HTTPRequest request(Poco::Net::HTTPRequest::HTTP_POST, "/cool/convert-to",
                                   Poco::Net::HTTPMessage::HTTP_1_1);
    request.set("Authorization", "Bearer one-two");
    request.set("Proxy-Authorization", "Basic three-four");
    request.set("Accept", "application/json");

    std::ostringstream stream;
    stream << request;
    const std::string logged = stream.str();
    LOK_ASSERT(logged.find("one-two") == std::string::npos);
    LOK_ASSERT(logged.find("three-four") == std::string::npos);
    LOK_ASSERT(logged.find("Authorization: <hidden>") != std::string::npos);
    LOK_ASSERT(logged.find("Accept: application/json") != std::string::npos);
}

void WhiteBoxTests::testJoinPair()
{
    constexpr std::string_view testname = __func__;

    LOK_ASSERT_EQUAL_STR(std::string(), Util::joinPair(std::vector<int>()));
    LOK_ASSERT_EQUAL_STR(std::string(), Util::joinPair(std::vector<int>(), "bazinga"));
    LOK_ASSERT_EQUAL_STR(std::string(), Util::joinPair(std::vector<int>(), "bazinga", "more"));

    LOK_ASSERT_EQUAL_STR("1", Util::joinPair<std::vector<int>>({ 1 }));
    LOK_ASSERT_EQUAL_STR("1", Util::joinPair<std::vector<int>>({ 1 }, "bazinga"));
    LOK_ASSERT_EQUAL_STR("1", Util::joinPair<std::vector<int>>({ 1 }, "bazinga", "more"));

    LOK_ASSERT_EQUAL_STR("1 / 2", Util::joinPair<std::vector<int>>({ 1, 2 }));
    LOK_ASSERT_EQUAL_STR("1bazinga2", Util::joinPair<std::vector<int>>({ 1, 2 }, "bazinga"));
    LOK_ASSERT_EQUAL_STR("1bazingamore2",
                         Util::joinPair<std::vector<int>>({ 1, 2 }, "bazinga", "more"));

    LOK_ASSERT_EQUAL_STR("1 / 2", Util::joinPair<std::vector<int>>({ 1, 2 }));
    LOK_ASSERT_EQUAL_STR("132", Util::joinPair<std::vector<int>>({ 1, 2 }, 3));
    LOK_ASSERT_EQUAL_STR("1342", Util::joinPair<std::vector<int>>({ 1, 2 }, 3, 4));

    LOK_ASSERT_EQUAL_STR("1 / 2 / 3 / 4 / 5 / 6 / 7",
                         Util::joinPair<std::vector<int>>({ 1, 2, 3, 4, 5, 6, 7 }));
    LOK_ASSERT_EQUAL_STR("1323334353637",
                         Util::joinPair<std::vector<int>>({ 1, 2, 3, 4, 5, 6, 7 }, 3));
    LOK_ASSERT_EQUAL_STR("1342343344345346347",
                         Util::joinPair<std::vector<int>>({ 1, 2, 3, 4, 5, 6, 7 }, 3, 4));
}

#if 0
size_t WhiteBoxTests::waitForThreads(size_t count)
{
    auto start = std::chrono::steady_clock::now();
    while (Util::getCurrentThreadCount() != count)
    {
        if (std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - start).count() >= 250)
        {
            std::cerr << "Failed to get correct thread count " << count <<
                " instead we have " << Util::getCurrentThreadCount() << "\n";
            break;
        }
        std::this_thread::sleep_for(10ms);
    }
    return Util::getCurrentThreadCount();
}
#endif

void WhiteBoxTests::testThreadPool()
{
    constexpr std::string_view testname = __func__;
    //    const size_t existingUnrelatedThreads = Util::getCurrentThreadCount();
    const SavedEnvironmentVariable maxConcurrency("MAX_CONCURRENCY");
    // coverity[tainted_data_argument : FALSE] - we trust this variable in tests
    setenv("MAX_CONCURRENCY","8",1);
    // coverity[tainted_argument] : don't warn that getenv("MAX_CONCURRENCY") is tainted
    ThreadPool pool;
    LOK_ASSERT_EQUAL(int(8), pool._maxConcurrency);
    LOK_ASSERT_EQUAL(size_t(7), pool._threads.size());
//    LOK_ASSERT_EQUAL(size_t(7 + existingUnrelatedThreads), waitForThreads(8 + existingUnrelatedThreads));

    pool.stop();
    LOK_ASSERT_EQUAL(size_t(0), pool._threads.size());
//    LOK_ASSERT_EQUAL(size_t(existingUnrelatedThreads), waitForThreads(existingUnrelatedThreads));

    pool.start();
    LOK_ASSERT_EQUAL(size_t(7), pool._threads.size());
//    LOK_ASSERT_EQUAL(size_t(7 + existingUnrelatedThreads), waitForThreads(8 + existingUnrelatedThreads));
}

void WhiteBoxTests::testLogCaptureCaller()
{
    constexpr std::string_view testname = __func__;

    const auto logWithoutCaller = []() -> std::string
    {
        std::ostringstream oss;
        LOG_END(oss);
        return oss.str();
    };
    // Should return an empty string.
    const std::string withoutCaller = logWithoutCaller();
    TST_LOG("Without caller: [" << withoutCaller << ']');
    LOK_ASSERT_MESSAGE("Unexpected to find the parent's source location",
                       withoutCaller.find("(from") == std::string::npos);

#line __LINE__ "WhiteBoxTests.cpp"
    const auto logWithCaller = [](LOG_CAPTURE_CALLER_DECLARATION) -> std::string
    {
        std::ostringstream oss;
        LOG_END(oss);
        return oss.str();
    };
    // Should return something like "(from WhiteBoxTests.cpp:1031)|"
    const std::string withCaller = logWithCaller();
    TST_LOG("With caller: [" << withCaller << ']');
    LOK_ASSERT_MESSAGE("Expected to find the parent's source location",
                       withCaller.find("|(from WhiteBoxTests.cpp:") != std::string::npos);
}

void WhiteBoxTests::testIsIso8601()
{
    constexpr auto testname = __func__;

    // The date and time with seconds is accepted on its own, with a fraction of a second, and
    // with the Z that marks UTC after either. The last of these is the WOPI round-trip form.
    LOK_ASSERT(Util::isIso8601("2021-03-04T05:06:07"));
    LOK_ASSERT(Util::isIso8601("2021-03-04T05:06:07Z"));
    LOK_ASSERT(Util::isIso8601("2021-03-04T05:06:07.1"));
    LOK_ASSERT(Util::isIso8601("2021-03-04T05:06:07.123456"));
    LOK_ASSERT(Util::isIso8601("2021-03-04T05:06:07.123456Z"));
    LOK_ASSERT(Util::isIso8601("2009-06-15T13:45:30.0000000Z"));
    LOK_ASSERT(Util::isIso8601(
        "2021-03-04T05:06:07.0000000000000000000000000000000000000000000000000000000000000000Z"));

    // Empty, non-timestamp text, a date with no time, and a time without seconds are rejected.
    LOK_ASSERT(!Util::isIso8601(""));
    LOK_ASSERT(!Util::isIso8601("not a timestamp"));
    LOK_ASSERT(!Util::isIso8601("2021-03-04"));
    LOK_ASSERT(!Util::isIso8601("2021-03-04T05:06"));
    LOK_ASSERT(!Util::isIso8601("2021-03-04T05:06Z"));

    // A dot with no following digit is rejected.
    LOK_ASSERT(!Util::isIso8601("2021-03-04T05:06:07."));
    LOK_ASSERT(!Util::isIso8601("2021-03-04T05:06:07.Z"));

    // A time zone offset is rejected, with or without a fraction of a second before it, and so
    // is anything after the Z.
    LOK_ASSERT(!Util::isIso8601("2021-03-04T05:06:07+01:00"));
    LOK_ASSERT(!Util::isIso8601("2021-03-04T05:06:07-01:00"));
    LOK_ASSERT(!Util::isIso8601("2021-03-04T05:06:07.123+01:00"));
    LOK_ASSERT(!Util::isIso8601("2021-03-04T05:06:07Z "));
    LOK_ASSERT(!Util::isIso8601("2021-03-04T05:06:07ZZ"));
}

void WhiteBoxTests::testSaveResult()
{
    constexpr std::string_view testname = __func__;

    const auto parse = [testname](const std::string& json)
    {
        Poco::JSON::Object::Ptr object;
        LOK_ASSERT(JsonUtil::parseJSON(json, object));
        return SaveResult::parse(object);
    };

    LOK_ASSERT_EQUAL(SaveResult::Outcome::Saved,
                     parse(R"({ "commandName": ".uno:Save", "success": true })").outcome);
    LOK_ASSERT_EQUAL(
        SaveResult::Outcome::Unmodified,
        parse(R"({ "commandName": ".uno:Save", "success": false, )"
              R"("result": { "type": "string", "value": "unmodified" } })")
            .outcome);
    LOK_ASSERT_EQUAL(SaveResult::Outcome::Failed,
                     parse(R"({ "commandName": ".uno:Save", "success": false })").outcome);

    // An answer that does not say whether the save worked is a save with an unknown outcome.
    LOK_ASSERT_EQUAL(SaveResult::Outcome::Unknown,
                     parse(R"({ "commandName": ".uno:Save" })").outcome);
}

void WhiteBoxTests::testThumbnailPath()
{
    constexpr auto testname = __func__;

    // A thumbnail is named after the file it belongs to, with its pixel size as given.
    LOK_ASSERT_EQUAL(std::string("/tmp/user/docs/abc/file.odt.upload-thumbnail-256x256.png"),
                     Thumbnail::filePath("/tmp/user/docs/abc/file.odt.upload", "256x256"));
    LOK_ASSERT_EQUAL(std::string("file.odt.uploading-thumbnail-1000x500.png"),
                     Thumbnail::filePath("file.odt.uploading", "1000x500"));

    // The name from the two sides is the name from the size written as "<W>x<H>".
    LOK_ASSERT_EQUAL(Thumbnail::filePath("file.odt.upload", "1000x500"),
                     Thumbnail::filePath("file.odt.upload", 1000, 500));
}

void WhiteBoxTests::testThumbnailListSizes()
{
    constexpr auto testname = __func__;

    const std::string dir = FileUtil::createRandomTmpDir();
    FileUtil::OwnedFile dirCleanup(dir, /*recursive=*/true);
    const auto touch = [&dir](const std::string& name)
    { std::ofstream(dir + '/' + name, std::ios::binary) << "png"; };

    // The sizes as one string, separated by commas.
    const auto sizes = [](const std::string& basePath)
    {
        std::string joined;
        for (const std::string& size : Thumbnail::listSizes(basePath))
            joined += (joined.empty() ? "" : ",") + size;
        return joined;
    };

    const std::string basePath = dir + "/file.odt.upload";

    // A file with no thumbnails next to it has no sizes, and so has a missing directory.
    LOK_ASSERT_EQUAL(std::string(), sizes(basePath));
    LOK_ASSERT_EQUAL(std::string(), sizes(dir + "/missing/file.odt"));

    // The sizes of the thumbnails of the file, in the order of the names, and nothing else:
    // the thumbnails of another file, a file without a size the kit writes, a file with
    // another extension, and a directory with the name of a thumbnail are not listed.
    touch("file.odt.upload-thumbnail-256x256.png");
    touch("file.odt.upload-thumbnail-100x60.png");
    touch("file.odt.uploading-thumbnail-256x256.png");
    touch("file.odt.upload-thumbnail-large.png");
    touch("file.odt.upload-thumbnail-2049x256.png");
    touch("file.odt.upload-thumbnail-256x256.png.tmp");
    touch("file.odt.upload-thumbnail-.png");
    touch("file.odt.upload-thumbnail-");
    std::filesystem::create_directory(dir + "/file.odt.upload-thumbnail-512x512.png");
    LOK_ASSERT_EQUAL(std::string("100x60,256x256"), sizes(basePath));

    // Each size names the file it was read from.
    for (const std::string& size : Thumbnail::listSizes(basePath))
        LOK_ASSERT(FileUtil::Stat(Thumbnail::filePath(basePath, size)).isFile());

    // The thumbnails of the other file are listed under its own name.
    LOK_ASSERT_EQUAL(std::string("256x256"), sizes(dir + "/file.odt.uploading"));
}

void WhiteBoxTests::testFitPageInBox()
{
    constexpr auto testname = __func__;

    // The result as "<W>x<H>", which reads like the sizes a host asks for.
    const auto fit = [](int boxWidth, int boxHeight, int64_t pageWidth, int64_t pageHeight)
    {
        const auto size = LOKitHelper::fitPageInBox(boxWidth, boxHeight, pageWidth, pageHeight);
        return std::to_string(size.first) + 'x' + std::to_string(size.second);
    };

    // An A4 page in twips, portrait and landscape.
    constexpr int64_t A4Short = 11906;
    constexpr int64_t A4Long = 16838;

    // In a square box, the long side of the page fills the box and the short side keeps the
    // aspect ratio of the page.
    LOK_ASSERT_EQUAL(std::string("707x1000"), fit(1000, 1000, A4Short, A4Long));
    LOK_ASSERT_EQUAL(std::string("1000x707"), fit(1000, 1000, A4Long, A4Short));

    // In a wide box, a portrait page is limited by the height of the box, and so is a landscape
    // page, since the page is less wide than the box.
    LOK_ASSERT_EQUAL(std::string("181x256"), fit(1000, 256, A4Short, A4Long));
    LOK_ASSERT_EQUAL(std::string("362x256"), fit(1000, 256, A4Long, A4Short));

    // In a tall box, a landscape page is limited by the width of the box.
    LOK_ASSERT_EQUAL(std::string("256x181"), fit(256, 1000, A4Long, A4Short));

    // A page with the aspect ratio of the box fills it.
    LOK_ASSERT_EQUAL(std::string("256x256"), fit(256, 256, 1000, 1000));
    LOK_ASSERT_EQUAL(std::string("1000x500"), fit(1000, 500, 2, 1));

    // The size is at least 1x1: a very wide or very tall page keeps one pixel on its short
    // side, and a page or a box without an area gives 1x1.
    LOK_ASSERT_EQUAL(std::string("256x1"), fit(256, 256, 100000, 1));
    LOK_ASSERT_EQUAL(std::string("1x256"), fit(256, 256, 1, 100000));
    LOK_ASSERT_EQUAL(std::string("1x1"), fit(256, 256, 0, A4Long));
    LOK_ASSERT_EQUAL(std::string("1x1"), fit(256, 256, A4Short, -1));
    LOK_ASSERT_EQUAL(std::string("1x1"), fit(0, 256, A4Short, A4Long));
}

void WhiteBoxTests::testThumbnailParseSize()
{
    constexpr auto testname = __func__;

    // The parsed size as "<W>x<H>" again, or "none" when the text is not a size.
    const auto parse = [](std::string_view text) -> std::string
    {
        const auto size = Thumbnail::parseSize(text);
        return size ? std::to_string(size->first) + 'x' + std::to_string(size->second)
                    : std::string("none");
    };

    // A size is two decimal integers with an 'x' between them, in pixels.
    LOK_ASSERT_EQUAL(std::string("256x256"), parse("256x256"));
    LOK_ASSERT_EQUAL(std::string("1000x500"), parse("1000x500"));

    // Each side is at least 16 and at most 2048.
    LOK_ASSERT_EQUAL(std::string("16x2048"), parse("16x2048"));
    LOK_ASSERT_EQUAL(std::string("none"), parse("15x256"));
    LOK_ASSERT_EQUAL(std::string("none"), parse("256x2049"));
    LOK_ASSERT_EQUAL(std::string("none"), parse("0x0"));
    LOK_ASSERT_EQUAL(std::string("none"), parse("100000x256"));

    // Only the plain form is a size: no sign, no leading zero, no spaces, no missing side,
    // no other separator, nothing after the height.
    LOK_ASSERT_EQUAL(std::string("none"), parse(""));
    LOK_ASSERT_EQUAL(std::string("none"), parse("256"));
    LOK_ASSERT_EQUAL(std::string("none"), parse("x256"));
    LOK_ASSERT_EQUAL(std::string("none"), parse("256x"));
    LOK_ASSERT_EQUAL(std::string("none"), parse("256X256"));
    LOK_ASSERT_EQUAL(std::string("none"), parse("256 x 256"));
    LOK_ASSERT_EQUAL(std::string("none"), parse("+256x256"));
    LOK_ASSERT_EQUAL(std::string("none"), parse("-256x256"));
    LOK_ASSERT_EQUAL(std::string("none"), parse("0256x256"));
    LOK_ASSERT_EQUAL(std::string("none"), parse("256x256px"));
    LOK_ASSERT_EQUAL(std::string("none"), parse("256x256x256"));
}

void WhiteBoxTests::testThumbnailParseSizeList()
{
    constexpr auto testname = __func__;

    // The parsed sizes written back as "<W>x<H>" separated by commas.
    const auto parse = [](std::string_view text)
    {
        std::string joined;
        for (const auto& [width, height] : Thumbnail::parseSizeList(text))
            joined +=
                (joined.empty() ? "" : ",") + std::to_string(width) + 'x' + std::to_string(height);
        return joined;
    };

    // The sizes keep their order.
    LOK_ASSERT_EQUAL(std::string("1000x1000,256x256"), parse("1000x1000,256x256"));
    LOK_ASSERT_EQUAL(std::string("256x256"), parse("256x256"));
    LOK_ASSERT_EQUAL(std::string(), parse(""));

    // An entry that is not a size is left out: empty entries, text, a side out of range.
    LOK_ASSERT_EQUAL(std::string("256x256"), parse(",256x256,"));
    LOK_ASSERT_EQUAL(std::string("256x256"), parse("large,256x256"));
    LOK_ASSERT_EQUAL(std::string("256x256"), parse("256x256,8x8,4096x4096"));
    LOK_ASSERT_EQUAL(std::string(), parse(",,,"));

    // At most four sizes are read.
    LOK_ASSERT_EQUAL(std::string("16x16,32x32,64x64,128x128"),
                     parse("16x16,32x32,64x64,128x128,256x256,512x512"));
}

void WhiteBoxTests::testParseThumbnailSizes()
{
    constexpr std::string_view testname = __func__;

    // The sizes read from a CheckFileInfo body, joined with commas.
    const auto sizes = [testname](const std::string& json)
    {
        Poco::JSON::Object::Ptr object;
        LOK_ASSERT(JsonUtil::parseJSON(json, object));
        std::string joined;
        for (const std::string& size : parseThumbnailSizes(object->getArray("ThumbnailSizes")))
            joined += (joined.empty() ? "" : ",") + size;
        return joined;
    };

    // The sizes come back as the host wrote them, in the host's order.
    LOK_ASSERT_EQUAL(std::string("1000x1000,256x256"),
                     sizes(R"({"ThumbnailSizes":["1000x1000","256x256"]})"));

    // A missing property, an empty list, and a property that is not a list give no sizes.
    LOK_ASSERT_EQUAL(std::string(), sizes(R"({"BaseFileName":"test.odt"})"));
    LOK_ASSERT_EQUAL(std::string(), sizes(R"({"ThumbnailSizes":[]})"));
    LOK_ASSERT_EQUAL(std::string(), sizes(R"({"ThumbnailSizes":"256x256"})"));
    LOK_ASSERT_EQUAL(std::string(), sizes(R"({"ThumbnailSizes":{"size":"256x256"}})"));

    // An entry that is not a size is left out and the others are kept: malformed text, a side
    // under 16, a side over 2048, and an entry that is not a string.
    LOK_ASSERT_EQUAL(std::string("1000x1000,256x256"),
                     sizes(R"({"ThumbnailSizes":["1000x1000","large","256x256"]})"));
    LOK_ASSERT_EQUAL(std::string("256x256"), sizes(R"({"ThumbnailSizes":["15x15","256x256"]})"));
    LOK_ASSERT_EQUAL(std::string("256x256"), sizes(R"({"ThumbnailSizes":["256x256","2049x256"]})"));
    LOK_ASSERT_EQUAL(std::string("256x256"), sizes(R"({"ThumbnailSizes":[256,"256x256",null]})"));

    // A size given twice is kept once, where it first appears.
    LOK_ASSERT_EQUAL(std::string("256x256,1000x1000"),
                     sizes(R"({"ThumbnailSizes":["256x256","1000x1000","256x256"]})"));

    // At most four sizes are kept, counted after the invalid ones and the duplicates are left
    // out.
    LOK_ASSERT_EQUAL(
        std::string("16x16,32x32,64x64,128x128"),
        sizes(R"({"ThumbnailSizes":["16x16","32x32","64x64","128x128","256x256","512x512"]})"));
    LOK_ASSERT_EQUAL(
        std::string("16x16,32x32,64x64,128x128"),
        sizes(R"({"ThumbnailSizes":["16x16","bad","32x32","16x16","64x64","128x128","256x256"]})"));
}

void WhiteBoxTests::testRlimitInBytes()
{
    constexpr std::string_view testname = __func__;

    LOK_ASSERT_EQUAL(std::uint64_t(8000) * 1024, Rlimit::limitInBytes("8000", 1024));

    // Limits of 2 GiB and more, in megabytes, are counted in full.
    LOK_ASSERT_EQUAL(std::uint64_t(2048) * 1024 * 1024, Rlimit::limitInBytes("2048", 1024 * 1024));
    LOK_ASSERT_EQUAL(std::uint64_t(3000) * 1024 * 1024, Rlimit::limitInBytes("3000", 1024 * 1024));
    LOK_ASSERT_EQUAL(std::uint64_t(4096) * 1024 * 1024, Rlimit::limitInBytes("4096", 1024 * 1024));
    LOK_ASSERT_EQUAL(std::uint64_t(2147483647) * 1024 * 1024,
                     Rlimit::limitInBytes("2147483647", 1024 * 1024));

    // Zero, and a negative count, stand for unlimited.
    LOK_ASSERT_EQUAL(std::uint64_t(0), Rlimit::limitInBytes("0", 1024 * 1024));
    LOK_ASSERT_EQUAL(std::uint64_t(0), Rlimit::limitInBytes("-1", 1024 * 1024));
}

void WhiteBoxTests::testKitVersion()
{
    constexpr std::string_view testname = __func__;

    const std::string initialJson = COOLWSD::getKitVersion()->json;

    // No coolwsd is of release 1.2.3.4, so the library differs from it.
    const std::string firstJson =
        R"({"ProductVersion":"1.2","ProductExtension":".3.4","BuildId":"0123456789abcdef"})";
    COOLWSD::setKitVersion(firstJson);
    const std::shared_ptr<const COOLWSD::KitVersion> first = COOLWSD::getKitVersion();
    LOK_ASSERT_EQUAL(firstJson, first->json);
    LOK_ASSERT_EQUAL(std::string("1.2.3.4"), first->number);
    LOK_ASSERT_EQUAL(std::string("01234567"), first->hash);
    LOK_ASSERT(!first->mismatch.empty());

    // Another Kit of the same library leaves the stored version as it is.
    COOLWSD::setKitVersion(firstJson);
    LOK_ASSERT(COOLWSD::getKitVersion() == first);

    // A library of another release is stored with all its fields, and a version returned before
    // keeps the fields of the first library.
    const std::string secondJson =
        R"({"ProductVersion":"5.6","ProductExtension":".7.8","BuildId":"fedcba9876543210"})";
    COOLWSD::setKitVersion(secondJson);
    const std::shared_ptr<const COOLWSD::KitVersion> second = COOLWSD::getKitVersion();
    LOK_ASSERT_EQUAL(secondJson, second->json);
    LOK_ASSERT_EQUAL(std::string("5.6.7.8"), second->number);
    LOK_ASSERT_EQUAL(std::string("fedcba98"), second->hash);
    LOK_ASSERT(second->mismatch.find("5.6.7.8") != std::string::npos);
    LOK_ASSERT_EQUAL(firstJson, first->json);
    LOK_ASSERT_EQUAL(std::string("1.2.3.4"), first->number);
    LOK_ASSERT(first->mismatch.find("1.2.3.4") != std::string::npos);

    // A version that is not JSON is kept as text, with the other fields empty.
    COOLWSD::setKitVersion("unknown");
    const std::shared_ptr<const COOLWSD::KitVersion> unknown = COOLWSD::getKitVersion();
    LOK_ASSERT_EQUAL(std::string("unknown"), unknown->json);
    LOK_ASSERT(unknown->number.empty());
    LOK_ASSERT(unknown->hash.empty());
    LOK_ASSERT(unknown->mismatch.empty());

    COOLWSD::setKitVersion(initialJson);
}

CPPUNIT_TEST_SUITE_REGISTRATION(WhiteBoxTests);

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
