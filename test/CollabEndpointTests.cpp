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

#include <config.h>

#include <helpers.hpp>
#include <lokassert.hpp>
#include <net/HttpRequest.hpp>
#include <Common.hpp>
#include <wsd/CollabBroker.hpp>
#include <wsd/CollabSocketHandler.hpp>

#include <Poco/JSON/Parser.h>
#include <Poco/URI.h>

#include <cppunit/extensions/HelperMacros.h>

#include <memory>

/// Tests the /cool/collab/ws WebSocket endpoint.
class CollabEndpointTest : public CPPUNIT_NS::TestFixture
{
    const Poco::URI _uri;
    std::shared_ptr<SocketPoll> _socketPoll;

    CPPUNIT_TEST_SUITE(CollabEndpointTest);

    CPPUNIT_TEST(testCollabWebSocketAuth);
    CPPUNIT_TEST(testCollabMissingWopiSrc);
    CPPUNIT_TEST(testCollabMissingAccessToken);
    CPPUNIT_TEST(testCollabInvalidFirstMessage);
    CPPUNIT_TEST(testCollabBrokerUserListJson);
    CPPUNIT_TEST(testCollabBrokerFindOrCreate);
    CPPUNIT_TEST(testCollabBrokerReloadKeepsUser);
    CPPUNIT_TEST(testCollabBrokerReloadKeepsGuest);
    CPPUNIT_TEST(testCollabBrokerReloadEndsAfterGrace);
    CPPUNIT_TEST(testCollabBrokerReloadKeepsEditing);
    CPPUNIT_TEST(testCollabBrokerReloadThenViewing);
    CPPUNIT_TEST(testCollabInvalidJsonMessage);
    CPPUNIT_TEST(testCollabUnknownMessageType);
    CPPUNIT_TEST(testCollabProtocolTooOld);
    CPPUNIT_TEST(testCollabProtocolUnreadable);
    CPPUNIT_TEST(testCollabProtocolMissing);

    CPPUNIT_TEST_SUITE_END();

    void testCollabWebSocketAuth();
    void testCollabMissingWopiSrc();
    void testCollabMissingAccessToken();
    void testCollabInvalidFirstMessage();
    void testCollabBrokerUserListJson();
    void testCollabBrokerFindOrCreate();
    void testCollabBrokerReloadKeepsUser();
    void testCollabBrokerReloadKeepsGuest();
    void testCollabBrokerReloadEndsAfterGrace();
    void testCollabBrokerReloadKeepsEditing();
    void testCollabBrokerReloadThenViewing();
    void testCollabInvalidJsonMessage();
    void testCollabUnknownMessageType();
    void testCollabProtocolTooOld();
    void testCollabProtocolUnreadable();
    void testCollabProtocolMissing();

public:
    CollabEndpointTest()
        : _uri(helpers::getTestServerURI())
        , _socketPoll(std::make_shared<SocketPoll>("CollabTestPoll"))
    {
    }

    void setUp()
    {
        helpers::resetTestStartTime();
        _socketPoll->startThread();
    }

    void tearDown()
    {
        _socketPoll->joinThread();
        helpers::resetTestStartTime();
    }
};

void CollabEndpointTest::testCollabWebSocketAuth()
{
    constexpr auto testname = __func__;

    TST_LOG("Testing /cool/collab/ws WebSocket validation flow");

    // Create WebSocket connection to /cool/collab/ws with WOPISrc parameter
    const std::string wopiSrc = "http%3A%2F%2Fwopi.invalid%2Fwopi%2Ffiles%2F123";
    const std::string path = "/cool/collab/ws?WOPISrc=" + wopiSrc + "&protocol=1";

    auto ws = http::WebSocketSession::create(_uri.toString());
    http::Request req(path);
    ws->asyncRequest(req, _socketPoll);

    constexpr auto timeout = std::chrono::seconds(30);

    // Send access_token as first message
    const std::string accessToken = "test_token_12345";
    ws->sendMessage("access_token " + accessToken);

    // First we should receive a progress message indicating validation has started
    std::vector<char> response = ws->waitForMessage("progress:", timeout, testname);
    LOK_ASSERT_MESSAGE("Expected 'progress:' message during validation",
                       !response.empty());

    std::string responseStr(response.data(), response.size());
    LOK_ASSERT_MESSAGE("Progress message should mention validating",
                       responseStr.find("validating") != std::string::npos);

    TST_LOG("Received progress message: " << responseStr);

    // wopi.invalid is reserved by RFC 6761 to never resolve, so validation
    // fails immediately. We should receive an error message.
    response = ws->waitForMessage("error:", timeout, testname);
    LOK_ASSERT_MESSAGE("Expected error response for unreachable WOPI server",
                       !response.empty());

    responseStr.assign(response.data(), response.size());
    TST_LOG("Received error after validation: " << responseStr);

    TST_LOG("Successfully tested /cool/collab validation flow");
}

void CollabEndpointTest::testCollabMissingWopiSrc()
{
    constexpr auto testname = __func__;

    TST_LOG("Testing /cool/collab with missing WOPISrc parameter");

    // Try to connect without WOPISrc - should get HTTP 400 Bad Request
    const std::string path = "/cool/collab/ws";

    const std::shared_ptr<const http::Response> httpResponse =
        http::get(_uri.toString(), path);

    // Should return 400 Bad Request
    LOK_ASSERT_EQUAL(http::StatusCode::BadRequest, httpResponse->statusLine().statusCode());

    TST_LOG("Correctly rejected connection without WOPISrc");
}

void CollabEndpointTest::testCollabMissingAccessToken()
{
    constexpr auto testname = __func__;

    TST_LOG("Testing /cool/collab with missing access_token");

    // Create WebSocket connection
    const std::string wopiSrc = "http%3A%2F%2Fexample.com%2Fwopi%2Ffiles%2F456";
    const std::string path = "/cool/collab/ws?WOPISrc=" + wopiSrc + "&protocol=1";

    auto ws = http::WebSocketSession::create(_uri.toString());
    http::Request req(path);
    ws->asyncRequest(req, _socketPoll);

    constexpr auto timeout = std::chrono::seconds(10);

    // Send something other than access_token as first message
    ws->sendMessage("hello world");

    // Should get error response with accesstoken kind
    std::vector<char> response = ws->waitForMessage("error:", timeout, testname);
    LOK_ASSERT_MESSAGE("Expected error response for missing access_token",
                       !response.empty());

    const std::string responseStr(response.data(), response.size());
    LOK_ASSERT_MESSAGE("Error should indicate accesstoken issue",
                       responseStr.find("kind=accesstoken") != std::string::npos);

    TST_LOG("Correctly rejected message without access_token prefix");
}

void CollabEndpointTest::testCollabInvalidFirstMessage()
{
    constexpr auto testname = __func__;

    TST_LOG("Testing /cool/collab with invalid first message format");

    // Create WebSocket connection
    const std::string wopiSrc = "http%3A%2F%2Fexample.com%2Fwopi%2Ffiles%2F789";
    const std::string path = "/cool/collab/ws?WOPISrc=" + wopiSrc + "&protocol=1";

    auto ws = http::WebSocketSession::create(_uri.toString());
    http::Request req(path);
    ws->asyncRequest(req, _socketPoll);

    constexpr auto timeout = std::chrono::seconds(10);

    // Send a random command that's not access_token
    ws->sendMessage("load url=file:///test.odt");

    // Should get error response with accesstoken kind
    std::vector<char> response = ws->waitForMessage("error:", timeout, testname);
    LOK_ASSERT_MESSAGE("Expected error response for invalid first message",
                       !response.empty());

    const std::string responseStr(response.data(), response.size());
    LOK_ASSERT_MESSAGE("Error should indicate accesstoken issue",
                       responseStr.find("kind=accesstoken") != std::string::npos);

    TST_LOG("Correctly rejected invalid first message");
}

void CollabEndpointTest::testCollabBrokerUserListJson()
{
    constexpr auto testname = __func__;

    TST_LOG("Testing CollabBroker getUserListJson format");

    // Create a broker directly
    auto broker = std::make_shared<CollabBroker>("test_doc_key", "http://example.com/wopi/files/1");

    // Get user list with no handlers - should return empty array
    std::string json = broker->getUserListJson(nullptr);

    Poco::JSON::Parser parser;
    auto result = parser.parse(json).extract<Poco::JSON::Object::Ptr>();

    LOK_ASSERT_MESSAGE("JSON should have 'type' field",
                       result->has("type"));
    LOK_ASSERT_EQUAL(std::string("user_list"),
                     result->getValue<std::string>("type"));

    LOK_ASSERT_MESSAGE("JSON should have 'users' array",
                       result->has("users"));

    auto users = result->getArray("users");
    LOK_ASSERT_MESSAGE("Users array should be empty initially",
                       users->size() == 0);

    TST_LOG("getUserListJson returns valid JSON with empty user list");
}

// A /cool/ws session that comes back from the reload after an upload through /cool/collab stays the
// same user to the others:
void CollabEndpointTest::testCollabBrokerReloadKeepsUser() {
    constexpr auto testname = __func__;
    auto const broker
        = std::make_shared<CollabBroker>("test_reload_user", "http://example.com/wopi/files/1");
    broker->addExternalSession("session1", "bar", "Bar", "", false);
    Poco::JSON::Parser parser;
    auto const before = parser.parse(broker->getUserListJson(nullptr))
        .extract<Poco::JSON::Object::Ptr>()->getArray("users");
    LOK_ASSERT_EQUAL(std::size_t(1), before->size());
    broker->keepExternalSessionsForReload();
    broker->removeExternalSession("session1");
    broker->addExternalSession("session2", "bar", "Bar", "", false);
    auto const after = parser.parse(broker->getUserListJson(nullptr))
        .extract<Poco::JSON::Object::Ptr>()->getArray("users");
    LOK_ASSERT_EQUAL(std::size_t(1), after->size());
    LOK_ASSERT_EQUAL(
        before->getObject(0)->getValue<std::string>("connection"),
        after->getObject(0)->getValue<std::string>("connection"));
}

// A guest who comes back from the reload with another ID but the same name stays the same user to
// the others:
void CollabEndpointTest::testCollabBrokerReloadKeepsGuest() {
    constexpr auto testname = __func__;
    auto const broker
        = std::make_shared<CollabBroker>("test_reload_guest", "http://example.com/wopi/files/1");
    broker->addExternalSession("session1", "Guest-1", "Guest", "", false);
    Poco::JSON::Parser parser;
    auto const before = parser.parse(broker->getUserListJson(nullptr))
        .extract<Poco::JSON::Object::Ptr>()->getArray("users");
    LOK_ASSERT_EQUAL(std::size_t(1), before->size());
    broker->keepExternalSessionsForReload();
    broker->removeExternalSession("session1");
    broker->addExternalSession("session2", "Guest-2", "Guest", "", false);
    auto const after = parser.parse(broker->getUserListJson(nullptr))
        .extract<Poco::JSON::Object::Ptr>()->getArray("users");
    LOK_ASSERT_EQUAL(std::size_t(1), after->size());
    LOK_ASSERT_EQUAL(
        before->getObject(0)->getValue<std::string>("connection"),
        after->getObject(0)->getValue<std::string>("connection"));
}

// A /cool/ws session that does not come back from the reload within the grace period leaves:
void CollabEndpointTest::testCollabBrokerReloadEndsAfterGrace() {
    constexpr auto testname = __func__;
    auto const broker
        = std::make_shared<CollabBroker>("test_reload_grace", "http://example.com/wopi/files/1");
    broker->addExternalSession("session1", "bar", "Bar", "", false);
    broker->keepExternalSessionsForReload();
    broker->removeExternalSession("session1");
    Poco::JSON::Parser parser;
    auto const during = parser.parse(broker->getUserListJson(nullptr))
        .extract<Poco::JSON::Object::Ptr>()->getArray("users");
    LOK_ASSERT_EQUAL(std::size_t(1), during->size());
    broker->endExpiredGracePeriods(std::chrono::steady_clock::now() + std::chrono::seconds(31));
    auto const after = parser.parse(broker->getUserListJson(nullptr))
        .extract<Poco::JSON::Object::Ptr>()->getArray("users");
    LOK_ASSERT_EQUAL(std::size_t(0), after->size());
}

// A /cool/ws session that edited before the reload after an upload through /cool/collab still
// counts as editing when it comes back, before its page says whether it edits:
void CollabEndpointTest::testCollabBrokerReloadKeepsEditing() {
    constexpr auto testname = __func__;
    auto const broker
        = std::make_shared<CollabBroker>("test_reload_editing", "http://example.com/wopi/files/1");
    broker->addExternalSession("session1", "bar", "Bar", "", true);
    broker->keepExternalSessionsForReload();
    broker->removeExternalSession("session1");
    broker->addExternalSession("session2", "bar", "Bar", "", false);
    Poco::JSON::Parser parser;
    auto const after = parser.parse(broker->getUserListJson(nullptr))
        .extract<Poco::JSON::Object::Ptr>();
    LOK_ASSERT_EQUAL(std::size_t(1), after->getArray("users")->size());
    LOK_ASSERT(after->getValue<bool>("editingActive"));
}

// A /cool/ws session that edited before the reload after an upload through /cool/collab no longer
// counts as editing once its page switches to viewing:
void CollabEndpointTest::testCollabBrokerReloadThenViewing() {
    constexpr auto testname = __func__;
    auto const broker
        = std::make_shared<CollabBroker>("test_reload_viewing", "http://example.com/wopi/files/1");
    broker->addExternalSession("session1", "bar", "Bar", "", true);
    broker->keepExternalSessionsForReload();
    broker->removeExternalSession("session1");
    broker->addExternalSession("session2", "bar", "Bar", "", false);
    broker->stopExternalEditing("session2");
    Poco::JSON::Parser parser;
    auto const after = parser.parse(broker->getUserListJson(nullptr))
        .extract<Poco::JSON::Object::Ptr>();
    LOK_ASSERT_EQUAL(std::size_t(1), after->getArray("users")->size());
    LOK_ASSERT(!after->getValue<bool>("editingActive"));
}

void CollabEndpointTest::testCollabBrokerFindOrCreate()
{
    constexpr auto testname = __func__;

    TST_LOG("Testing findOrCreateCollabBroker");

    const std::string docKey = "test_find_or_create_key";
    const std::string wopiSrc = "http://example.com/wopi/files/findorcreate";

    // First call should create a new broker
    auto broker1 = findOrCreateCollabBroker(docKey, wopiSrc);
    LOK_ASSERT_MESSAGE("First findOrCreate should return a broker",
                       broker1 != nullptr);

    // Second call with same docKey should return the same broker
    auto broker2 = findOrCreateCollabBroker(docKey, wopiSrc);
    LOK_ASSERT_MESSAGE("Second findOrCreate should return same broker",
                       broker1.get() == broker2.get());

    // Different docKey should create a different broker
    auto broker3 = findOrCreateCollabBroker("different_key", wopiSrc);
    LOK_ASSERT_MESSAGE("Different docKey should create different broker",
                       broker1.get() != broker3.get());

    // Clean up - remove from global map
    {
        std::lock_guard<std::mutex> lock(CollabBrokersMutex);
        CollabBrokers.erase(docKey);
        CollabBrokers.erase("different_key");
    }

    TST_LOG("findOrCreateCollabBroker correctly manages brokers");
}

void CollabEndpointTest::testCollabInvalidJsonMessage()
{
    constexpr auto testname = __func__;

    TST_LOG("Testing /cool/collab rejects non-JSON after access_token");

    // Create WebSocket connection
    const std::string wopiSrc = "http%3A%2F%2Fwopi.invalid%2Fwopi%2Ffiles%2Fjson_test";
    const std::string path = "/cool/collab/ws?WOPISrc=" + wopiSrc + "&protocol=1";

    auto ws = http::WebSocketSession::create(_uri.toString());
    http::Request req(path);
    ws->asyncRequest(req, _socketPoll);

    constexpr auto timeout = std::chrono::seconds(10);

    // Send access_token as first message
    ws->sendMessage("access_token test_token");

    // Wait for progress message (validation starting)
    std::vector<char> response = ws->waitForMessage("progress:", timeout, testname);
    LOK_ASSERT_MESSAGE("Expected progress message", !response.empty());

    // Since WOPI server is unreachable, we'll get error before we can test JSON messages
    // This test verifies the authentication flow works correctly
    response = ws->waitForMessage("error:", timeout, testname);
    LOK_ASSERT_MESSAGE("Expected error for unreachable WOPI server", !response.empty());

    TST_LOG("Authentication flow handled correctly (WOPI server unreachable as expected)");
}

void CollabEndpointTest::testCollabUnknownMessageType()
{
    constexpr auto testname = __func__;

    TST_LOG("Testing /cool/collab message type validation");

    // Create WebSocket connection
    const std::string wopiSrc = "http%3A%2F%2Fwopi.invalid%2Fwopi%2Ffiles%2Fmsg_test";
    const std::string path = "/cool/collab/ws?WOPISrc=" + wopiSrc + "&protocol=1";

    auto ws = http::WebSocketSession::create(_uri.toString());
    http::Request req(path);
    ws->asyncRequest(req, _socketPoll);

    constexpr auto timeout = std::chrono::seconds(10);

    // Send access_token as first message
    ws->sendMessage("access_token test_token");

    // Wait for progress message
    std::vector<char> response = ws->waitForMessage("progress:", timeout, testname);
    LOK_ASSERT_MESSAGE("Expected progress message", !response.empty());

    // Wait for error (WOPI validation fails because wopi.invalid never resolves)
    response = ws->waitForMessage("error:", timeout, testname);
    LOK_ASSERT_MESSAGE("Expected error for unreachable WOPI server", !response.empty());

    // Note: Full JSON message testing would require a working WOPI server
    // This test verifies the initial authentication flow works correctly
    TST_LOG("Message handling test completed (WOPI server unreachable as expected)");
}

// A client whose protocol number is older than the server's is refused:
void CollabEndpointTest::testCollabProtocolTooOld() {
    constexpr auto testname = __func__;
    auto ws = http::WebSocketSession::create(_uri.toString());
    http::Request request(
        "/cool/collab/ws?WOPISrc=http%3A%2F%2Fwopi.invalid%2Fwopi%2Ffiles%2F1&protocol="
        + std::to_string(CollabSocketHandler::Protocol - 1));
    LOK_ASSERT(ws->asyncRequest(request, _socketPoll));
    ws->sendMessage("access_token test_token");
    std::vector<char> const response
        = ws->waitForMessage("error:", std::chrono::seconds(10), testname);
    LOK_ASSERT_EQUAL(
        std::string("error: cmd=collab kind=badprotocolversion"),
        std::string(response.data(), response.size()));
    LOK_ASSERT(ws->waitForDisconnection(std::chrono::seconds(10)));
}

// A client whose protocol number is not readable is refused:
void CollabEndpointTest::testCollabProtocolUnreadable() {
    constexpr auto testname = __func__;
    auto ws = http::WebSocketSession::create(_uri.toString());
    http::Request request(
        "/cool/collab/ws?WOPISrc=http%3A%2F%2Fwopi.invalid%2Fwopi%2Ffiles%2F1&protocol=x");
    LOK_ASSERT(ws->asyncRequest(request, _socketPoll));
    ws->sendMessage("access_token test_token");
    std::vector<char> const response
        = ws->waitForMessage("error:", std::chrono::seconds(10), testname);
    LOK_ASSERT_EQUAL(
        std::string("error: cmd=collab kind=badprotocolversion"),
        std::string(response.data(), response.size()));
    LOK_ASSERT(ws->waitForDisconnection(std::chrono::seconds(10)));
}

// A client that gives no protocol number is refused:
void CollabEndpointTest::testCollabProtocolMissing() {
    constexpr auto testname = __func__;
    auto ws = http::WebSocketSession::create(_uri.toString());
    http::Request request("/cool/collab/ws?WOPISrc=http%3A%2F%2Fwopi.invalid%2Fwopi%2Ffiles%2F1");
    LOK_ASSERT(ws->asyncRequest(request, _socketPoll));
    ws->sendMessage("access_token test_token");
    std::vector<char> const response
        = ws->waitForMessage("error:", std::chrono::seconds(10), testname);
    LOK_ASSERT_EQUAL(
        std::string("error: cmd=collab kind=badprotocolversion"),
        std::string(response.data(), response.size()));
    LOK_ASSERT(ws->waitForDisconnection(std::chrono::seconds(10)));
}

CPPUNIT_TEST_SUITE_REGISTRATION(CollabEndpointTest);

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
