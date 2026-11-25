/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <config.h>

#include <common/Log.hpp>
#include <common/Message.hpp>
#include <common/Unit.hpp>
#include <common/Util.hpp>
#include <net/HttpRequest.hpp>
#include <net/Socket.hpp>
#include <test/WopiTestServer.hpp>
#include <test/helpers.hpp>
#include <test/lokassert.hpp>
#include <wsd/ClientSession.hpp>

#include <Poco/Net/HTTPRequest.h>
#include <Poco/URI.h>
#include <Poco/Util/LayeredConfiguration.h>

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

/// A reconnecting browser gets its session back only when the host still gives it the same user and
/// permissions, and the session then uses the access token the browser brought.
class UnitReconnectWopi : public WopiTestServer
{
    static constexpr int ParkTimeoutSeconds = 3;

    std::vector<std::shared_ptr<TerminatingPoll>> _pollers;
    std::mutex _mutex;
    std::string _lastPutFileToken;
    std::atomic<int> _putFiles{ 0 };
    std::atomic<int> _viewsLoaded{ 0 };

    /// While set, the Kit's result of a save is dropped, so the save stays in progress.
    std::atomic<bool> _holdSave{ false };
    /// A save result was dropped.
    std::atomic<bool> _saveHeld{ false };
    /// The session that the broker started to remove while the save was held. Touched on the
    /// broker's thread only.
    std::string _leavingSessionId;
    /// That session is gone from the broker.
    std::atomic<bool> _leavingViewGone{ false };

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setInt("net.session_park_timeout_secs", ParkTimeoutSeconds);
    }

    /// The access_token query parameter of a WOPI request.
    static std::string accessTokenOf(const Poco::Net::HTTPRequest& request)
    {
        for (const auto& [key, value] : Poco::URI(request.getURI()).getQueryParameters())
            if (key == "access_token")
                return value;
        return std::string();
    }

    /// The host names the user by the part of the access token before the first '-', so "alice" and
    /// "alice-renewed" are the same user.
    void configCheckFileInfo(const Poco::Net::HTTPRequest& request,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        const std::string accessToken = accessTokenOf(request);
        const std::string userId = accessToken.substr(0, accessToken.find('-'));
        fileInfo->set("UserId", userId);
        fileInfo->set("UserFriendlyName", userId);
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& request) override
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _lastPutFileToken = accessTokenOf(request);
        ++_putFiles;
        return nullptr;
    }

    void onDocBrokerViewLoaded(const std::string&, const std::shared_ptr<ClientSession>&) override
    {
        ++_viewsLoaded;
    }

    void onDocBrokerRemovingSession(const std::string& /*docKey*/,
                                    const std::shared_ptr<ClientSession>& session) override
    {
        if (_holdSave && _leavingSessionId.empty())
            _leavingSessionId = session->getId();
    }

    void onDocBrokerRemoveSession(const std::string& /*docKey*/,
                                  const std::shared_ptr<ClientSession>& session) override
    {
        if (session->getId() == _leavingSessionId)
            _leavingViewGone = true;
    }

    bool onFilterLOKitMessage(const std::shared_ptr<Message>& message) override
    {
        if (_holdSave && message->firstTokenMatches("unocommandresult:") &&
            message->contains("\".uno:Save\""))
        {
            TST_LOG("Dropping the result of the save, so the save stays in progress");
            _saveHeld = true;
            return true;
        }

        return false;
    }

    /// Waits until the server has counted this many views as loaded. Only a loaded view is kept
    /// for its browser to reconnect to.
    bool waitForViewsLoaded(int count)
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (_viewsLoaded < count && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        return _viewsLoaded >= count;
    }

    std::string lastPutFileToken()
    {
        std::lock_guard<std::mutex> lock(_mutex);
        return _lastPutFileToken;
    }

    std::shared_ptr<SocketPoll> newPoller()
    {
        auto poller = std::make_shared<TerminatingPoll>(testname);
        poller->startThread();
        _pollers.push_back(poller);
        return poller;
    }

    /// The encoded WOPI document URL for a file name and an access token. Each case uses its own
    /// file name, so a session left parked by one case does not meet the next one.
    std::string wopiSrc(const std::string& fileName, const std::string& accessToken,
                        const std::string& extraParams = std::string())
    {
        return Uri::encode(helpers::getTestServerURI() + "/wopi/files/" + fileName +
                           "?access_token=" + accessToken + extraParams);
    }

    /// Connects and loads. The token, when given, rides on the URL.
    std::shared_ptr<http::WebSocketSession> connect(const std::string& documentURL,
                                                    const std::string& token = std::string())
    {
        auto session = http::WebSocketSession::create(helpers::getTestServerURI());
        http::Request request("/cool/" + documentURL + "/ws" +
                              (token.empty() ? std::string() : "?ReconnectToken=" + token));
        session->asyncRequest(request, newPoller());
        session->sendMessage("load url=" + documentURL);
        return session;
    }

    /// The token of the next reconnecttoken: message, or empty. The server sends it before the
    /// view's status, so call this first.
    std::string waitForToken(http::WebSocketSession& session)
    {
        static constexpr std::string_view prefix = "reconnecttoken: ";
        const std::vector<char> message =
            session.waitForMessage(prefix, std::chrono::seconds(30), testname);
        if (message.size() <= prefix.size())
            return std::string();
        return std::string(message.begin() + prefix.size(), message.end());
    }

    /// The viewid in the next status: message, or -1.
    static int waitForStatusViewId(http::WebSocketSession& session,
                                   std::chrono::milliseconds timeout)
    {
        const std::vector<char> status = session.waitForMessage("status:", timeout);
        if (status.empty())
            return -1;
        const std::string text(status.begin(), status.end());
        const auto pos = text.find("\"viewid\":");
        return pos == std::string::npos ? -1 : std::atoi(text.c_str() + pos + 9);
    }

    /// Waits for a viewinfo: message that lists a view with this user name. Returns false when
    /// none comes or the connection closes first.
    static bool waitForViewInfoNaming(http::WebSocketSession& session, const std::string& userName)
    {
        const std::string entry = "\"username\":\"" + userName + '"';
        const std::vector<char> message = session.poll(
            [&entry](const std::vector<char>& candidate)
            {
                const std::string text(candidate.begin(), candidate.end());
                return text.starts_with("viewinfo:") && text.find(entry) != std::string::npos;
            },
            std::chrono::seconds(30));
        return !message.empty();
    }

    void joinPollers()
    {
        for (const auto& poller : _pollers)
            poller->joinThread();
        _pollers.clear();
    }

#if ENABLE_DEBUG
    TestResult testChangedPermissionIsNotReattached();
    TestResult testReconnectRenewsAccessToken();
    TestResult testOtherUserGetsOwnView();
    TestResult testLeavingViewIsNotReattached();
#endif

public:
    UnitReconnectWopi()
        : WopiTestServer("UnitReconnectWopi", "hello.odt")
    {
        setTimeout(std::chrono::minutes(4));
    }

    /// Every case runs, so one failure does not hide another. The suite fails if any did.
    void invokeWSDTest() override
    {
#if ENABLE_DEBUG
        std::vector<std::string> failed;
        for (TestResult (UnitReconnectWopi::*test)() :
             { &UnitReconnectWopi::testChangedPermissionIsNotReattached,
               &UnitReconnectWopi::testReconnectRenewsAccessToken,
               &UnitReconnectWopi::testOtherUserGetsOwnView,
               &UnitReconnectWopi::testLeavingViewIsNotReattached })
        {
            if ((this->*test)() != TestResult::Ok)
                failed.push_back(testname);
            joinPollers();
        }
        if (!failed.empty())
        {
            for (const std::string& name : failed)
                TST_LOG("Failed case: " << name);
            exitTest(TestResult::Failed);
        }
#endif
        exitTest(TestResult::Ok);
    }
};

#if ENABLE_DEBUG
// (g) The same user comes back with permission=readonly. The editable session is not the view the
// browser asked for, so it gets a new one.
UnitBase::TestResult UnitReconnectWopi::testChangedPermissionIsNotReattached()
{
    setTestname(__func__);
    TST_LOG("Starting Test: " << testname);

    _viewsLoaded = 0;
    auto sessionA = connect(wopiSrc("permission.odt", "alice"));
    const std::string token = waitForToken(*sessionA);
    LOK_ASSERT(!token.empty());
    const int viewIdA = waitForStatusViewId(*sessionA, std::chrono::seconds(30));
    LOK_ASSERT(viewIdA >= 0);
    LOK_ASSERT(waitForViewsLoaded(1));
    sessionA->dropWS();
    LOK_ASSERT(sessionA->waitForDisconnection(std::chrono::seconds(10)));

    auto sessionA2 = connect(wopiSrc("permission.odt", "alice", "&permission=readonly"), token);
    const int viewIdA2 = waitForStatusViewId(*sessionA2, std::chrono::seconds(30));
    LOK_ASSERT(viewIdA2 >= 0);
    LOK_ASSERT_MESSAGE("A readonly connection took over the editable session",
                       viewIdA != viewIdA2);

    sessionA2->exitWS();
    joinPollers();
    return TestResult::Ok;
}

// (h) The browser brings a renewed access token on its reconnect. The next upload uses it.
UnitBase::TestResult UnitReconnectWopi::testReconnectRenewsAccessToken()
{
    setTestname(__func__);
    TST_LOG("Starting Test: " << testname);

    _viewsLoaded = 0;
    auto sessionA = connect(wopiSrc("renewed-token.odt", "alice"));
    const std::string token = waitForToken(*sessionA);
    LOK_ASSERT(!token.empty());
    const int viewIdA = waitForStatusViewId(*sessionA, std::chrono::seconds(30));
    LOK_ASSERT(viewIdA >= 0);
    sessionA->sendMessage("key type=input char=97 key=0");
    LOK_ASSERT_MESSAGE("The document did not become modified",
                       !sessionA->waitForMessage("statechanged: .uno:ModifiedStatus=true",
                                                 std::chrono::seconds(10))
                            .empty());
    LOK_ASSERT(waitForViewsLoaded(1));
    sessionA->dropWS();
    LOK_ASSERT(sessionA->waitForDisconnection(std::chrono::seconds(10)));

    auto sessionA2 = connect(wopiSrc("renewed-token.odt", "alice-renewed"), token);
    const int viewIdA2 = waitForStatusViewId(*sessionA2, std::chrono::seconds(30));
    LOK_ASSERT_EQUAL(viewIdA, viewIdA2);

    _putFiles = 0;
    sessionA2->sendMessage("save dontTerminateEdit=1 dontSaveIfUnmodified=0");
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (_putFiles == 0 && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    LOK_ASSERT_MESSAGE("The save did not reach the host", _putFiles.load() >= 1);
    LOK_ASSERT_EQUAL_MESSAGE("The upload did not use the renewed access token",
                             std::string("alice-renewed"), lastPutFileToken());

    sessionA2->exitWS();
    joinPollers();
    return TestResult::Ok;
}

// (i) Another user connects with the reconnect token of a view that is still open. The other user
// gets a view of its own, and the first view keeps its connection and sees the new user join.
UnitBase::TestResult UnitReconnectWopi::testOtherUserGetsOwnView()
{
    setTestname(__func__);
    TST_LOG("Starting Test: " << testname);

    _viewsLoaded = 0;
    auto sessionA = connect(wopiSrc("other-user.odt", "alice"));
    const std::string token = waitForToken(*sessionA);
    LOK_ASSERT(!token.empty());
    const int viewIdA = waitForStatusViewId(*sessionA, std::chrono::seconds(30));
    LOK_ASSERT(viewIdA >= 0);
    LOK_ASSERT(waitForViewsLoaded(1));

    auto sessionB = connect(wopiSrc("other-user.odt", "bob"), token);
    const int viewIdB = waitForStatusViewId(*sessionB, std::chrono::seconds(30));
    LOK_ASSERT(viewIdB >= 0);
    LOK_ASSERT_MESSAGE("The other user did not get a view of its own", viewIdA != viewIdB);
    LOK_ASSERT_MESSAGE("The first view did not see the other user join",
                       waitForViewInfoNaming(*sessionA, "bob"));

    sessionB->exitWS();
    sessionA->exitWS();
    joinPollers();
    return TestResult::Ok;
}

// (j) The last view that can edit is removed while its socket is still open, and it stays until
// its save and upload are done. Its browser reconnects with its token in that time, and gets a
// view of its own, and an upload with its access token is refused.
UnitBase::TestResult UnitReconnectWopi::testLeavingViewIsNotReattached()
{
    setTestname(__func__);
    TST_LOG("Starting Test: " << testname);

    _viewsLoaded = 0;
    const std::string documentURL = wopiSrc("leaving.odt", "alice");
    auto sessionA = connect(documentURL);
    const std::string token = waitForToken(*sessionA);
    LOK_ASSERT(!token.empty());
    const int viewIdA = waitForStatusViewId(*sessionA, std::chrono::seconds(30));
    LOK_ASSERT(viewIdA >= 0);
    sessionA->sendMessage("key type=input char=97 key=0");
    LOK_ASSERT_MESSAGE("The document did not become modified",
                       !sessionA->waitForMessage("statechanged: .uno:ModifiedStatus=true",
                                                 std::chrono::seconds(10))
                            .empty());
    LOK_ASSERT(waitForViewsLoaded(1));

    // The view removes itself. It has the only edits, so it is saved on its way out, and the save
    // stays in progress until the broker gives up on it, after 5 seconds for a document that
    // loads quickly. The rest of the case takes well under that.
    _saveHeld = false;
    _leavingViewGone = false;
    _holdSave = true;
    const helpers::ScopeGuard releaseSave([this]() { _holdSave = false; });
    sessionA->sendMessage("removesession " + std::to_string(viewIdA));
    LOK_ASSERT_MESSAGE("The leaving view was not saved", helpers::waitForFlag(_saveHeld));

    LOK_ASSERT_EQUAL_MESSAGE("A leaving view took an upload", http::StatusCode::Forbidden,
                             helpers::postToInsertFile("cool/" + documentURL + "/ws",
                                                       "access_token", "alice", "while leaving")
                                 ->statusCode());

    auto sessionA2 = connect(documentURL, token);
    const int viewIdA2 = waitForStatusViewId(*sessionA2, std::chrono::seconds(30));
    LOK_ASSERT(viewIdA2 >= 0);
    LOK_ASSERT_MESSAGE("A leaving view took the reconnecting browser", viewIdA != viewIdA2);

    // The checks above mean something only while the leaving view waits for its save. When the
    // broker gives up on the save first, the leaving view is gone, and the test fails here.
    LOK_ASSERT_MESSAGE("The leaving view was gone before the checks, too slow to test it",
                       !_leavingViewGone);

    sessionA2->exitWS();
    sessionA->exitWS();
    joinPollers();
    return TestResult::Ok;
}
#endif

UnitBase* unit_create_wsd(void) { return new UnitReconnectWopi(); }

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
