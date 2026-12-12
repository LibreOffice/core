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
 * Unit tests for subscriptions to remote documents: a document follows the
 * live state of another document through a headless client session.
 */

#include <config.h>

#include <common/JsonUtil.hpp>
#include <common/Protocol.hpp>
#include <common/Uri.hpp>
#include <helpers.hpp>
#include <lokassert.hpp>

#include <RemoteLinkHelpers.hpp>
#include <WopiTestServer.hpp>

#include <net/HttpRequest.hpp>
#include <wsd/COOLWSD.hpp>
#include <wsd/ClientSession.hpp>
#include <wsd/DocumentBroker.hpp>
#include <wsd/RemoteDocumentBroker.hpp>

#include <Poco/JSON/Array.h>
#include <Poco/Net/HTTPRequest.h>

#include <algorithm>
#include <atomic>
#include <functional>
#include <future>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using helpers::registerRemoteLink;

/// A document (file 1) subscribes to a remote document (file 2) that its
/// storage registered. Verifies that the subscriber receives
/// connected and modified events while another user edits the remote
/// document, and that unsubscribing closes the headless session.
class UnitRemoteDocument : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitConnected, LoadEditor, WaitEditorView, WaitModified,
               WaitHeadlessGone, Done)
    _phase;

    /// A second user editing the remote document (file 2).
    std::unique_ptr<UnitWebSocket> _editorWs;

    /// The subscription states seen in the remotelinks: messages.
    bool _sawAvailableState = false;
    bool _sawConnectedState = false;

    /// The last-modified time the storage registered for the remote document, which is the
    /// time the storage reports for it.
    std::string _sourceModifiedTime;

    std::string remoteWopiSrc() const
    {
        return getWopiHostURI() + "/wopi/files/2";
    }

    /// The persistent link the remote link is bound to, which is how the view names it.
    static constexpr auto SourceLink = "storage:quarter-3";

    std::string encodedSourceLink() const { return Uri::encode(SourceLink); }

public:
    UnitRemoteDocument()
        : WopiTestServer("UnitRemoteDocument")
        , _phase(Phase::Load)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        if (_phase == Phase::WaitLoadStatus)
        {
            // The subscriber document is up; the storage registers the remote link for the
            // user, and the view then asks for the remote document.
            TRANSITION_STATE(_phase, Phase::WaitConnected);
            _sourceModifiedTime = Util::getIso8601FracformatTime(getFileLastModifiedTime());
            registerRemoteLink(
                socketPoll(), getWopiHostURI() + "/wopi/files/1", "anything", remoteWopiSrc(),
                "remotetoken",
                [this](unsigned status)
                {
                    LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK), status);
                    WSD_CMD("remotedocsubscribe source=" + encodedSourceLink());
                },
                _sourceModifiedTime, SourceLink);
        }

        // The remote document loading through the headless session also
        // lands here; nothing to do for it.
        return true;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (message.starts_with("remotelinks:"))
        {
            TST_LOG("Got: [" << message << ']');
            LOK_ASSERT_MESSAGE("The remote links JSON must not carry access tokens",
                               message.find("remotetoken") == std::string_view::npos);
            LOK_ASSERT_MESSAGE("The remote links JSON must carry the last modified time",
                               message.find("\"lastModifiedTime\":\"" + _sourceModifiedTime +
                                            '"') != std::string_view::npos);
            LOK_ASSERT_MESSAGE("The remote links JSON must carry the persistent link",
                               message.find("\"persistentLink\":\"" + std::string(SourceLink) +
                                            '"') != std::string_view::npos);
            if (message.find("\"state\":\"available\"") != std::string_view::npos)
                _sawAvailableState = true;
            if (message.find("\"state\":\"connected\"") != std::string_view::npos)
                _sawConnectedState = true;
            return false;
        }

        return false;
    }

    void onDocBrokerRemoteDocumentEvent(const std::string& /*docKey*/,
                                        const std::string& message) override
    {
        TST_LOG("Got: [" << message << ']');

        if (message.find("event=connected") != std::string::npos)
        {
            LOK_ASSERT_STATE(_phase, Phase::WaitConnected);
            TRANSITION_STATE(_phase, Phase::LoadEditor);
        }
        else if (message.find("event=modified value=true") != std::string::npos)
        {
            LOK_ASSERT_STATE(_phase, Phase::WaitModified);
            TRANSITION_STATE(_phase, Phase::WaitHeadlessGone);
            WSD_CMD("remotedocunsubscribe source=" + encodedSourceLink());
        }
        else if (message.find("event=error") != std::string::npos)
        {
            failTest("Unexpected remote document error: " + std::string(message));
        }
    }

    bool onViewLoaded(const std::string& message) override
    {
        TST_LOG("onViewLoaded: [" << message << ']');

        if (_phase == Phase::WaitEditorView)
        {
            // The editor joined the remote document; modify it.
            TRANSITION_STATE(_phase, Phase::WaitModified);
            helpers::sendTextFrame(_editorWs->getWebSocket(), "key type=input char=97 key=0",
                                   getTestname());
            helpers::sendTextFrame(_editorWs->getWebSocket(), "key type=up char=0 key=512",
                                   getTestname());
        }

        return true;
    }

    void onDocBrokerRemoveSession(const std::string& docKey,
                                  const std::shared_ptr<ClientSession>& session) override
    {
        TST_LOG("onDocBrokerRemoveSession: [" << docKey << "], read-only: "
                                              << session->isReadOnly());

        // The headless session leaves the remote document after the
        // unsubscription, while the editor still holds it open.
        if (_phase == Phase::WaitHeadlessGone && docKey.ends_with("2") && session->isReadOnly())
        {
            LOK_ASSERT_MESSAGE("The clients saw the remote link as available",
                               _sawAvailableState);
            LOK_ASSERT_MESSAGE("The clients saw the remote link as connected",
                               _sawConnectedState);

            TRANSITION_STATE(_phase, Phase::Done);
            passTest("The remote document subscription connected, forwarded the modification "
                     "and disconnected cleanly");
        }
    }

    bool onDataLoss(const std::string& reason) override
    {
        // The editor's modification is intentionally never saved.
        TST_LOG("onDataLoss (expected): " << reason);
        return false;
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                initWebsocket("/wopi/files/1?access_token=anything");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::LoadEditor:
            {
                TRANSITION_STATE(_phase, Phase::WaitEditorView);

                const std::string editorWopiSrc =
                    Uri::encode(remoteWopiSrc() + "?access_token=anything");
                TST_LOG("Connecting an editor to the remote document: " << editorWopiSrc);
                _editorWs = std::make_unique<UnitWebSocket>(
                    socketPoll(), "/cool/" + editorWopiSrc + "/ws", getTestname());
                helpers::sendTextFrame(_editorWs->getWebSocket(), "load url=" + editorWopiSrc,
                                       getTestname());
                break;
            }
            case Phase::WaitLoadStatus:
            case Phase::WaitConnected:
            case Phase::WaitEditorView:
            case Phase::WaitModified:
            case Phase::WaitHeadlessGone:
            case Phase::Done:
            {
                break;
            }
        }
    }
};

/// A document (file 1) with two views: the first view subscribes to a remote document (file
/// 2), then its WebSocket closes without unsubscribing. The second view keeps the document
/// loaded, so the headless session leaves the remote document on the view's removal alone.
class UnitRemoteDocumentViewClose : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitFirstLoad, LoadSecond, WaitSecondView, WaitConnected,
               WaitHeadlessGone, Done)
    _phase;

    /// The second view of the subscriber document, which stays open.
    std::unique_ptr<UnitWebSocket> _secondWs;

    std::string remoteWopiSrc() const { return getWopiHostURI() + "/wopi/files/2"; }

    std::string encodedRemoteWopiSrc() const { return Uri::encode(remoteWopiSrc()); }

public:
    UnitRemoteDocumentViewClose()
        : WopiTestServer("UnitRemoteDocumentViewClose")
        , _phase(Phase::Load)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        if (_phase == Phase::WaitFirstLoad)
        {
            // The storage registers the remote link for the first user before the second
            // view joins.
            registerRemoteLink(socketPoll(), getWopiHostURI() + "/wopi/files/1", "firsttoken",
                               remoteWopiSrc(), "remotetoken",
                               [this](unsigned status)
                               {
                                   LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK),
                                                    status);
                                   TRANSITION_STATE(_phase, Phase::LoadSecond);
                               });
        }

        return true;
    }

    bool onViewLoaded(const std::string& message) override
    {
        TST_LOG("onViewLoaded: [" << message << ']');

        if (_phase == Phase::WaitSecondView)
        {
            TRANSITION_STATE(_phase, Phase::WaitConnected);
            WSD_CMD("remotedocsubscribe source=" + encodedRemoteWopiSrc());
        }

        return true;
    }

    void onDocBrokerRemoteDocumentEvent(const std::string& /*docKey*/,
                                        const std::string& message) override
    {
        TST_LOG("Got: [" << message << ']');

        if (message.find("event=connected") != std::string::npos &&
            _phase == Phase::WaitConnected)
        {
            TRANSITION_STATE(_phase, Phase::WaitHeadlessGone);

            // The subscribed view goes away without unsubscribing.
            TST_LOG("Closing the subscribed view's WebSocket");
            deleteSocketAt(0);
        }
        else if (message.find("event=error") != std::string::npos)
        {
            failTest("Unexpected remote document error: " + std::string(message));
        }
    }

    void onDocBrokerRemoveSession(const std::string& docKey,
                                  const std::shared_ptr<ClientSession>& session) override
    {
        TST_LOG("onDocBrokerRemoveSession: [" << docKey << "], read-only: "
                                              << session->isReadOnly());

        if (_phase == Phase::WaitHeadlessGone && docKey.ends_with("2") && session->isReadOnly())
        {
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("The headless session left the remote document when the subscribed view "
                     "closed");
        }
    }

    void onDocBrokerDestroy(const std::string& docKey) override
    {
        TST_LOG("onDocBrokerDestroy: [" << docKey << ']');

        // The second view holds the subscriber document open, so its unload
        // must not be what drops the headless session.
        if (_phase == Phase::WaitHeadlessGone && docKey.ends_with("1"))
            failTest("The subscriber document unloaded while a view still held it");
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitFirstLoad);

                initWebsocket("/wopi/files/1?access_token=firsttoken");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::LoadSecond:
            {
                TRANSITION_STATE(_phase, Phase::WaitSecondView);

                const std::string secondWopiSrc =
                    Uri::encode(getWopiHostURI() + "/wopi/files/1?access_token=secondtoken");
                TST_LOG("Connecting a second view: " << secondWopiSrc);
                _secondWs = std::make_unique<UnitWebSocket>(
                    socketPoll(), "/cool/" + secondWopiSrc + "/ws", getTestname());
                helpers::sendTextFrame(_secondWs->getWebSocket(), "load url=" + secondWopiSrc,
                                       getTestname());
                break;
            }
            default:
            {
                break;
            }
        }
    }
};

/// A document (file 1) subscribes to a remote document (file 2), then the subscriber document
/// is closed by the server, the way the admin console closes one. Its view never
/// unsubscribes; the headless session leaves the remote document and the subscriber document
/// is destroyed.
class UnitRemoteDocumentUnload : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitConnected, WaitUnload, Done) _phase;

    /// The docKey of the subscriber document, as the server names it.
    std::string _subscriberDocKey;

    bool _headlessGone = false;
    bool _subscriberDestroyed = false;

    std::string remoteWopiSrc() const { return getWopiHostURI() + "/wopi/files/2"; }

    std::string encodedRemoteWopiSrc() const { return Uri::encode(remoteWopiSrc()); }

public:
    UnitRemoteDocumentUnload()
        : WopiTestServer("UnitRemoteDocumentUnload")
        , _phase(Phase::Load)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
    }

    void onDocBrokerCreate(const std::string& docKey) override
    {
        TST_LOG("onDocBrokerCreate: [" << docKey << ']');

        if (docKey.ends_with("1"))
            _subscriberDocKey = docKey;
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        if (_phase == Phase::WaitLoadStatus)
        {
            // The storage registers the remote link for the user, and the view then asks
            // for the remote document.
            TRANSITION_STATE(_phase, Phase::WaitConnected);
            registerRemoteLink(socketPoll(), getWopiHostURI() + "/wopi/files/1", "anything",
                               remoteWopiSrc(), "remotetoken",
                               [this](unsigned status)
                               {
                                   LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK),
                                                    status);
                                   WSD_CMD("remotedocsubscribe source=" + encodedRemoteWopiSrc());
                               });
        }

        return true;
    }

    void onDocBrokerRemoteDocumentEvent(const std::string& /*docKey*/,
                                        const std::string& message) override
    {
        TST_LOG("Got: [" << message << ']');

        if (message.find("event=connected") != std::string::npos)
        {
            LOK_ASSERT_STATE(_phase, Phase::WaitConnected);
            LOK_ASSERT_MESSAGE("The subscriber document's docKey is known",
                               !_subscriberDocKey.empty());
            TRANSITION_STATE(_phase, Phase::WaitUnload);

            TST_LOG("Closing the subscriber document [" << _subscriberDocKey << ']');
            COOLWSD::closeDocument(_subscriberDocKey, "test");
        }
        else if (message.find("event=error") != std::string::npos)
        {
            failTest("Unexpected remote document error: " + std::string(message));
        }
    }

    void onDocBrokerRemoveSession(const std::string& docKey,
                                  const std::shared_ptr<ClientSession>& session) override
    {
        TST_LOG("onDocBrokerRemoveSession: [" << docKey << "], read-only: "
                                              << session->isReadOnly());

        if (_phase == Phase::WaitUnload && docKey.ends_with("2") && session->isReadOnly())
        {
            _headlessGone = true;
            checkOutcome();
        }
    }

    void onDocBrokerDestroy(const std::string& docKey) override
    {
        TST_LOG("onDocBrokerDestroy: [" << docKey << ']');

        if (_phase == Phase::WaitUnload && docKey == _subscriberDocKey)
        {
            _subscriberDestroyed = true;
            checkOutcome();
        }
    }

    void checkOutcome()
    {
        if (_headlessGone && _subscriberDestroyed)
        {
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("The headless session left the remote document when the subscriber "
                     "document was closed");
        }
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                initWebsocket("/wopi/files/1?access_token=anything");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            default:
            {
                break;
            }
        }
    }
};

/// A document (file 1) subscribes to a remote document (file 2). Once the link is connected and
/// the remote document finished loading, the remote document is unloaded for idleness. The link
/// ends: the view is told so, the source is listed as idle, and the remote stays unloaded while
/// the view asks for nothing. The source is then saved to storage while it is idle. Subscribing
/// again loads the remote document, asks for the preview index again and reports the save made
/// while the source was idle.
class UnitRemoteDocumentIdleUnload : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitConnected, WaitIdleUnload, WaitNoReload,
               WaitResubscribed, Done)
    _phase;

    /// The docKey of the remote document, as the server names it.
    std::string _remoteDocKey;

    /// When the remote document was unloaded for idleness.
    std::atomic<std::chrono::steady_clock::time_point> _unloadTime;

    /// The preview index requests the server answered, and how many there were when the first
    /// link connected.
    std::atomic<int> _indexRequests = 0;
    int _indexRequestsOnFirstLink = 0;

    /// Whether the view was told the link ended for idleness, and saw the source listed as idle.
    std::atomic<bool> _sawIdleEvent = false;
    std::atomic<bool> _sawIdleState = false;

    /// Whether the first link connected, and whether the remote document it reads finished
    /// loading. A new remote document broker starts out not loaded. The remote document is
    /// unloaded for idleness once both are true, and only once.
    std::atomic<bool> _linkConnected = false;
    std::atomic<bool> _remoteLoaded = false;
    std::atomic<bool> _idleUnloadRequested = false;

    /// Whether the remote document was loaded again after its idle unload.
    std::atomic<bool> _reloaded = false;

    /// The time the storage gave the source when it was saved while idle, and whether the new
    /// subscription connected and reported that save.
    std::string _idleSaveTime;
    std::atomic<bool> _resubscribedConnected = false;
    std::atomic<bool> _sawIdleSave = false;

    /// Passes once the new subscription connected and reported the save made while idle.
    void finishWhenResubscribed()
    {
        if (_phase != Phase::WaitResubscribed || !_resubscribedConnected || !_sawIdleSave)
            return;

        TRANSITION_STATE(_phase, Phase::Done);
        passTest("The link ended with the idle unload of the remote document, and a new "
                 "subscription read the document afresh and reported the save made while idle");
    }

    std::string remoteWopiSrc() const { return getWopiHostURI() + "/wopi/files/2"; }

    std::string encodedRemoteWopiSrc() const { return Uri::encode(remoteWopiSrc()); }

    /// Unloads the remote document for idleness when the first link is connected and the remote
    /// document finished loading. Either can come last, and the one that does unloads it.
    void unloadRemoteWhenReady()
    {
        if (!_linkConnected || !_remoteLoaded || _idleUnloadRequested.exchange(true))
            return;

        TRANSITION_STATE(_phase, Phase::WaitIdleUnload);
        TST_LOG("Unloading the remote document [" << _remoteDocKey << "] for idleness");
        COOLWSD::closeDocument(_remoteDocKey, "idle");
    }

public:
    UnitRemoteDocumentIdleUnload()
        : WopiTestServer("UnitRemoteDocumentIdleUnload")
        , _phase(Phase::Load)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
    }

    bool handleHttpRequest(const Poco::Net::HTTPRequest& request, std::istream& message,
                           const std::shared_ptr<StreamSocket>& socket) override
    {
        if (Poco::URI(request.getURI()).getPath() == "/cool/preview")
            ++_indexRequests;

        return WopiTestServer::handleHttpRequest(request, message, socket);
    }

    void onDocBrokerCreate(const std::string& docKey) override
    {
        TST_LOG("onDocBrokerCreate: [" << docKey << ']');

        if (!docKey.ends_with("2"))
            return;

        _remoteDocKey = docKey;
        _remoteLoaded = false;
        if (_phase == Phase::WaitNoReload)
            failTest("The remote document was loaded again while no view asked for it");
        else if (_phase == Phase::WaitResubscribed)
            _reloaded = true;
    }

    void onDocBrokerDestroy(const std::string& docKey) override
    {
        TST_LOG("onDocBrokerDestroy: [" << docKey << ']');

        if (_phase == Phase::WaitIdleUnload && docKey == _remoteDocKey)
        {
            _unloadTime = std::chrono::steady_clock::now();
            TRANSITION_STATE(_phase, Phase::WaitNoReload);
        }
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        if (_phase == Phase::WaitLoadStatus)
        {
            // The storage registers the remote link for the user, and the view then asks
            // for the remote document.
            TRANSITION_STATE(_phase, Phase::WaitConnected);
            registerRemoteLink(socketPoll(), getWopiHostURI() + "/wopi/files/1", "anything",
                               remoteWopiSrc(), "remotetoken",
                               [this](unsigned status)
                               {
                                   LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK),
                                                    status);
                                   WSD_CMD("remotedocsubscribe source=" + encodedRemoteWopiSrc());
                               },
                               Util::getIso8601FracformatTime(getFileLastModifiedTime()));
        }

        return true;
    }

    void onDocBrokerViewLoaded(const std::string& docKey,
                               const std::shared_ptr<ClientSession>& /*session*/) override
    {
        TST_LOG("onDocBrokerViewLoaded: [" << docKey << ']');

        // The broker of the remote document loads one view: the one that answers the preview
        // index, or the one of the link. A view loading means that broker finished loading the
        // document, and each new broker starts out not loaded.
        if (_phase == Phase::WaitConnected && docKey.ends_with("2"))
        {
            _remoteLoaded = true;
            unloadRemoteWhenReady();
        }
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (message.starts_with("remotelinks:") && _sawIdleEvent &&
            message.find("\"state\":\"idle\"") != std::string_view::npos)
        {
            TST_LOG("Got: [" << message << ']');
            _sawIdleState = true;
        }

        return false;
    }

    void onDocBrokerRemoteDocumentEvent(const std::string& /*docKey*/,
                                        const std::string& message) override
    {
        TST_LOG("Got: [" << message << ']');

        // The idle event is the last event of the link until the view subscribes again.
        if (_sawIdleEvent && (_phase == Phase::WaitIdleUnload || _phase == Phase::WaitNoReload))
        {
            failTest("The view was told about the link after it ended for idleness: " + message);
            return;
        }

        if (message.find("event=connected") != std::string::npos)
        {
            if (_phase == Phase::WaitConnected)
            {
                LOK_ASSERT_MESSAGE("The remote document's docKey is known",
                                   !_remoteDocKey.empty());
                _indexRequestsOnFirstLink = _indexRequests;

                // The idle unload happens to a remote document that finished loading, which
                // may come after the link connected.
                _linkConnected = true;
                unloadRemoteWhenReady();
            }
            else if (_phase == Phase::WaitResubscribed)
            {
                LOK_ASSERT_MESSAGE("The remote document was loaded again", _reloaded);
                LOK_ASSERT_MESSAGE("The new subscription fetched the preview index anew",
                                   _indexRequests > _indexRequestsOnFirstLink);
                _resubscribedConnected = true;
                finishWhenResubscribed();
            }
            else
            {
                failTest("The link connected again while no view asked for the remote "
                         "document");
            }
        }
        else if (message.find("event=idle") != std::string::npos)
        {
            if (_phase != Phase::WaitIdleUnload && _phase != Phase::WaitNoReload)
                failTest("The link ended for idleness without an idle unload");
            _sawIdleEvent = true;
        }
        else if (message.find("event=saved") != std::string::npos)
        {
            // The source is saved only while it is idle, so the new subscription reports that
            // save and no other.
            if (_phase != Phase::WaitResubscribed)
            {
                failTest("A save was reported before the source was saved: " +
                         std::string(message));
                return;
            }

            LOK_ASSERT_MESSAGE("The save reports the time the storage gave the source",
                               message.find("time=" + Uri::encode(_idleSaveTime)) !=
                                   std::string::npos);
            _sawIdleSave = true;
            finishWhenResubscribed();
        }
        else if (message.find("event=disconnected") != std::string::npos &&
                 ((_phase == Phase::WaitConnected && !_linkConnected) ||
                  (_phase == Phase::WaitResubscribed && !_resubscribedConnected)))
        {
            // The preview index request opens the remote document too, and its session leaves
            // once the index is refused. When that was the last session, the document closes as
            // the link joins it, and the link dials again after a delay.
            TST_LOG("The link dials again after losing the remote document while connecting");
        }
        else if (message.find("event=disconnected") != std::string::npos ||
                 message.find("event=failed") != std::string::npos ||
                 message.find("event=missing") != std::string::npos ||
                 message.find("event=error") != std::string::npos)
        {
            failTest("The view was told the link is down: " + std::string(message));
        }
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                initWebsocket("/wopi/files/1?access_token=anything");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitNoReload:
            {
                // A link that dialed again on its own would do it within the first reconnect
                // delay, so twice that delay without a load shows it waits for the view.
                if (std::chrono::steady_clock::now() - _unloadTime.load() <
                    2 * RemoteDocumentBroker::ReconnectBaseDelay)
                    break;

                LOK_ASSERT_MESSAGE("The view was told the link ended for idleness",
                                   _sawIdleEvent);
                LOK_ASSERT_MESSAGE("The view saw the source listed as idle", _sawIdleState);
                TRANSITION_STATE(_phase, Phase::WaitResubscribed);

                // Another client saves the source to storage while no link to it is open, which
                // gives the source a new last-modified time.
                setFileContent(getFileContent());
                _idleSaveTime = Util::getIso8601FracformatTime(getFileLastModifiedTime());

                // The view subscribes to the idle source again.
                WSD_CMD("remotedocsubscribe source=" + encodedRemoteWopiSrc());
                break;
            }
            default:
            {
                break;
            }
        }
    }
};

/// Verifies the failure answers: subscribing a document to itself is refused
/// as a connection cycle, and subscribing to a source no remote link is bound
/// to is refused.
class UnitRemoteDocumentCycle : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitCycleError, WaitNotFoundError, WaitRefusedState,
               Done)
    _phase;

    /// Whether the remote links list reported the refused subscription as failed, with the
    /// kind of the refusal.
    bool _sawRefusedState = false;

    std::string ownWopiSrc() const { return getWopiHostURI() + "/wopi/files/1"; }

public:
    UnitRemoteDocumentCycle()
        : WopiTestServer("UnitRemoteDocumentCycle")
        , _phase(Phase::Load)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);

        // The storage registers the document as a remote link of itself.
        TRANSITION_STATE(_phase, Phase::WaitCycleError);
        registerRemoteLink(socketPoll(), ownWopiSrc(), "anything", ownWopiSrc(), "remotetoken",
                           [this](unsigned status)
                           {
                               LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK),
                                                status);
                               WSD_CMD("remotedocsubscribe source=" + Uri::encode(ownWopiSrc()));
                           });
        return true;
    }

    void onDocBrokerRemoteDocumentEvent(const std::string& /*docKey*/,
                                        const std::string& message) override
    {
        TST_LOG("Got: [" << message << ']');

        if (_phase == Phase::WaitCycleError)
        {
            LOK_ASSERT_MESSAGE("Expected a cycle rejection",
                               message.find("event=error kind=cycledetected") !=
                                   std::string::npos);

            // A source no remote link of the document is bound to.
            TRANSITION_STATE(_phase, Phase::WaitNotFoundError);
            WSD_CMD("remotedocsubscribe source=" +
                    Uri::encode(getWopiHostURI() + "/wopi/files/3"));
        }
        else if (_phase == Phase::WaitNotFoundError)
        {
            LOK_ASSERT_MESSAGE("Expected a not-found rejection",
                               message.find("event=error kind=notfound") != std::string::npos);

            TRANSITION_STATE(_phase, Phase::WaitRefusedState);
            finishWhenRefusedStateSeen();
        }
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (!message.starts_with("remotelinks:"))
            return false;

        TST_LOG("Got: [" << message << ']');

        // The refused subscription stays on the list as failed, with the kind of the refusal,
        // so a view reads why it cannot open the source instead of asking again.
        if (message.find("\"state\":\"failed\"") != std::string_view::npos &&
            message.find("\"error\":\"cycledetected\"") != std::string_view::npos)
        {
            _sawRefusedState = true;
            finishWhenRefusedStateSeen();
        }

        return false;
    }

    void finishWhenRefusedStateSeen()
    {
        if (_phase != Phase::WaitRefusedState || !_sawRefusedState)
            return;

        TRANSITION_STATE(_phase, Phase::Done);
        passTest("Cycle and unbound-source subscriptions were both refused, and the refused "
                 "one stays listed as failed");
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                initWebsocket("/wopi/files/1?access_token=anything");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitLoadStatus:
            case Phase::WaitCycleError:
            case Phase::WaitNotFoundError:
            case Phase::WaitRefusedState:
            case Phase::Done:
            {
                break;
            }
        }
    }
};

/// Registers a remote link over POST /cool/links: the request
/// is authorized by the view's own one-time token, a wrong token is refused,
/// a body over the size a registration takes is refused before it is read,
/// the token is accepted only once, and the registered access token then
/// serves that view's subscription.
class UnitLinkPost : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitToken, Posting, WaitConnected, Done) _phase;

    /// The last-modified time the storage reports for the remote document, which the POST
    /// registers.
    const std::string _sourceModifiedTime;

    /// The one-time token the view was handed for the POST.
    std::string _oneTimeToken;
    bool _documentLoaded = false;

    std::thread _postThread;

    std::string documentWopiSrc() const
    {
        return getWopiHostURI() + "/wopi/files/1";
    }

    std::string remoteWopiSrc() const
    {
        return getWopiHostURI() + "/wopi/files/2";
    }

    /// POSTs the registration authorized by the given one-time token, naming the given access
    /// token, and returns the response status.
    unsigned postLink(const std::string& oneTimeToken,
                      const std::string& accessToken = "remotetoken")
    {
        http::Request request("/cool/links?WOPISrc=" + Uri::encode(documentWopiSrc()),
                              http::Request::VERB_POST);
        request.setBody("{\"Nonce\":\"" + oneTimeToken +
                            "\",\"Link\":{\"WOPISrc\":\"" + remoteWopiSrc() +
                            "\",\"AccessToken\":\"" + accessToken + "\""
                            ",\"PersistentLink\":\"" + remoteWopiSrc() + "\""
                            ",\"LastModifiedTime\":\"" + _sourceModifiedTime + "\"}}",
                        "application/json");

        auto session = http::Session::create(helpers::getTestServerURI());
        session->setTimeout(std::chrono::seconds(10));
        const std::shared_ptr<const http::Response> response = session->syncRequest(request);
        LOK_ASSERT_MESSAGE("The links endpoint must answer", response);
        if (!response)
            return 0;

        LOK_ASSERT_EQUAL(std::string("*"), response->header().get("Access-Control-Allow-Origin"));
        return static_cast<unsigned>(response->statusLine().statusCode());
    }

    /// Runs the POST sequence once the view has a token and the document is up.
    void maybeStartPost()
    {
        if (_phase != Phase::WaitToken || _oneTimeToken.empty() || !_documentLoaded ||
            _postThread.joinable())
            return;

        TRANSITION_STATE(_phase, Phase::Posting);
        _postThread = std::thread(
            [this, oneTimeToken = _oneTimeToken]
            {
                // A token no view holds is refused.
                LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::Unauthorized),
                                 postLink("wrongtoken"));

                // A body too large to name one document and one token is refused on its
                // length alone, before the token in it is read.
                LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::PayloadTooLarge),
                                 postLink(oneTimeToken, std::string(64 * 1024, 'x')));

                // The view's own one-time token authorizes the registration, so the refused
                // request above did not spend it.
                LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK),
                                 postLink(oneTimeToken));

                // The same token is not accepted a second time.
                LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::Unauthorized),
                                 postLink(oneTimeToken));

                // The registered token serves this view's subscription.
                TRANSITION_STATE(_phase, Phase::WaitConnected);
                WSD_CMD("remotedocsubscribe source=" + Uri::encode(remoteWopiSrc()));
            });
    }

public:
    UnitLinkPost()
        : WopiTestServer("UnitLinkPost")
        , _phase(Phase::Load)
        , _sourceModifiedTime(Util::getIso8601FracformatTime(getFileLastModifiedTime()))
    {
    }

    ~UnitLinkPost()
    {
        if (_postThread.joinable())
            _postThread.join();
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        _documentLoaded = true;
        maybeStartPost();
        return true;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (message.starts_with("linktoken:"))
        {
            TST_LOG("Got: [" << message << ']');
            // Keep the first token; a fresh one arrives after the accepted POST.
            if (_oneTimeToken.empty())
            {
                _oneTimeToken = std::string(message.substr(message.find(' ') + 1));
                maybeStartPost();
            }

            return false;
        }

        if (message.starts_with("remotelinks:"))
        {
            TST_LOG("Got: [" << message << ']');
            LOK_ASSERT_MESSAGE(
                "The POST-registered last modified time must reach the remote links JSON",
                message.find("\"lastModifiedTime\":\"" + _sourceModifiedTime + '"') !=
                    std::string_view::npos);
            return false;
        }

        return false;
    }

    void onDocBrokerRemoteDocumentEvent(const std::string& /*docKey*/,
                                        const std::string& message) override
    {
        TST_LOG("Got: [" << message << ']');

        if (message.find("event=connected") != std::string::npos)
        {
            if (_phase == Phase::WaitConnected)
            {
                TRANSITION_STATE(_phase, Phase::Done);
                passTest("The view's one-time token registered a remote link");
            }
        }
        else if (message.find("event=error") != std::string::npos)
        {
            failTest("Unexpected remote document error: " + std::string(message));
        }
    }

    void invokeWSDTest() override
    {
        if (_phase == Phase::Load)
        {
            TRANSITION_STATE(_phase, Phase::WaitToken);

            initWebsocket("/wopi/files/1?access_token=firsttoken");
            WSD_CMD("load url=" + getWopiSrc());
        }
    }
};

/// A POST to /cool/links may carry, instead of a view's one-time token, the access token
/// the view opened the document with, which the storage that issued it knows. Verifies that a
/// token no view opened the document with is refused, that a body naming neither a nonce nor
/// an access token is refused, that a link on a host that is not allowed is refused, that the
/// view's own access token registers the link, that the access token is not consumed, and that
/// the registered token serves the view's subscription.
class UnitLinkPostAccessToken : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoaded, Posting, WaitConnected, Done) _phase;

    /// The last-modified time the storage reports for the remote document, which the POST
    /// registers.
    const std::string _sourceModifiedTime;

    std::thread _postThread;

    std::string documentWopiSrc() const
    {
        return getWopiHostURI() + "/wopi/files/1";
    }

    std::string remoteWopiSrc() const
    {
        return getWopiHostURI() + "/wopi/files/2";
    }

    /// POSTs the registration with the given body fields before Link, and returns the response
    /// status. The link names the given document, or file 2 when none is given.
    unsigned postLink(const std::string& authorizationFields,
                      const std::string& linkWopiSrc = std::string())
    {
        const std::string wopiSrc = linkWopiSrc.empty() ? remoteWopiSrc() : linkWopiSrc;
        http::Request request("/cool/links?WOPISrc=" + Uri::encode(documentWopiSrc()),
                              http::Request::VERB_POST);
        request.setBody("{" + authorizationFields + "\"Link\":{\"WOPISrc\":\"" + wopiSrc +
                            "\",\"AccessToken\":\"remotetoken\"" +
                            ",\"PersistentLink\":\"" + wopiSrc + "\"" +
                            ",\"LastModifiedTime\":\"" + _sourceModifiedTime + "\"}}",
                        "application/json");

        auto session = http::Session::create(helpers::getTestServerURI());
        session->setTimeout(std::chrono::seconds(10));
        const std::shared_ptr<const http::Response> response = session->syncRequest(request);
        LOK_ASSERT_MESSAGE("The links endpoint must answer", response);
        if (!response)
            return 0;

        LOK_ASSERT_EQUAL(std::string("*"), response->header().get("Access-Control-Allow-Origin"));
        return static_cast<unsigned>(response->statusLine().statusCode());
    }

public:
    UnitLinkPostAccessToken()
        : WopiTestServer("UnitLinkPostAccessToken")
        , _phase(Phase::Load)
        , _sourceModifiedTime(Util::getIso8601FracformatTime(getFileLastModifiedTime()))
    {
    }

    ~UnitLinkPostAccessToken()
    {
        if (_postThread.joinable())
            _postThread.join();
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        if (_phase != Phase::WaitLoaded)
            return true;

        TRANSITION_STATE(_phase, Phase::Posting);
        _postThread = std::thread(
            [this]
            {
                // An access token no view opened the document with is refused.
                LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::Unauthorized),
                                 postLink("\"AccessToken\":\"wrongtoken\","));

                // A body naming neither a nonce nor an access token is refused.
                LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::BadRequest),
                                 postLink(std::string()));

                // A link on a host that is not allowed is refused.
                LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::BadRequest),
                                 postLink("\"AccessToken\":\"firsttoken\",",
                                          "http://links.invalid/wopi/files/2"));

                // The access token the view opened the document with registers the link.
                LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK),
                                 postLink("\"AccessToken\":\"firsttoken\","));

                // The access token is not consumed, so the storage may register again.
                LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK),
                                 postLink("\"AccessToken\":\"firsttoken\","));

                // The registered token serves this view's subscription.
                TRANSITION_STATE(_phase, Phase::WaitConnected);
                WSD_CMD("remotedocsubscribe source=" + Uri::encode(remoteWopiSrc()));
            });

        return true;
    }

    void onDocBrokerRemoteDocumentEvent(const std::string& /*docKey*/,
                                        const std::string& message) override
    {
        TST_LOG("Got: [" << message << ']');

        if (message.find("event=connected") != std::string::npos)
        {
            if (_phase == Phase::WaitConnected)
            {
                TRANSITION_STATE(_phase, Phase::Done);
                passTest("The view's access token registered a remote link");
            }
        }
        else if (message.find("event=error") != std::string::npos)
        {
            failTest("Unexpected remote document error: " + std::string(message));
        }
    }

    void invokeWSDTest() override
    {
        if (_phase == Phase::Load)
        {
            TRANSITION_STATE(_phase, Phase::WaitLoaded);

            initWebsocket("/wopi/files/1?access_token=firsttoken");
            WSD_CMD("load url=" + getWopiSrc());
        }
    }
};

/// A POST to /cool/links registers several links at once, in Links, and the one-time token is
/// consumed once for all of them. A batch with an incomplete link registers nothing and leaves
/// the token unspent.
class UnitLinkPostBatch : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitToken, Posting, WaitConnected, Done) _phase;

    /// The one-time token the view was handed for the POST.
    std::string _oneTimeToken;
    bool _documentLoaded = false;
    /// Whether the batch that is complete was accepted yet.
    std::atomic<bool> _registered = false;
    /// The connected events seen, one per link.
    std::atomic<int> _connectedCount = 0;

    std::thread _postThread;

    std::string documentWopiSrc() const { return getWopiHostURI() + "/wopi/files/1"; }

    std::string fileWopiSrc(int id) const
    {
        return getWopiHostURI() + "/wopi/files/" + std::to_string(id);
    }

    /// One entry of Links naming the given file, with the given token field.
    std::string linkEntry(int id, const std::string& tokenField) const
    {
        return "{\"WOPISrc\":\"" + fileWopiSrc(id) + "\"," + tokenField +
               "\"PersistentLink\":\"batch-" + std::to_string(id) + "\"}";
    }

    /// Sends the OPTIONS a browser sends before a cross-origin POST and returns the response.
    std::shared_ptr<const http::Response> preflight()
    {
        http::Request request("/cool/links?WOPISrc=" + Uri::encode(documentWopiSrc()), "OPTIONS");
        auto session = http::Session::create(helpers::getTestServerURI());
        session->setTimeout(std::chrono::seconds(10));
        return session->syncRequest(request);
    }

    /// POSTs a batch of two links authorized by the given one-time token, the second of them
    /// complete or not, and returns the response status. With a single link too, the body
    /// carries both Link and Links. The batch names the document that is open unless another
    /// WOPISrc is given. Every response lets a page of any origin read it.
    unsigned postLinks(const std::string& oneTimeToken, bool complete, bool withSingle = false,
                       const std::string& wopiSrc = std::string())
    {
        http::Request request("/cool/links?WOPISrc=" +
                                  Uri::encode(wopiSrc.empty() ? documentWopiSrc() : wopiSrc),
                              http::Request::VERB_POST);
        const std::string single =
            withSingle ? ",\"Link\":" + linkEntry(2, "\"AccessToken\":\"remotetoken\",") : "";
        request.setBody("{\"Nonce\":\"" + oneTimeToken + "\",\"Links\":[" +
                            linkEntry(2, "\"AccessToken\":\"remotetoken\",") + ',' +
                            linkEntry(3, complete ? "\"AccessToken\":\"remotetoken\"," : "") + "]" +
                            single + '}',
                        "application/json");

        auto session = http::Session::create(helpers::getTestServerURI());
        session->setTimeout(std::chrono::seconds(10));
        const std::shared_ptr<const http::Response> response = session->syncRequest(request);
        LOK_ASSERT_MESSAGE("The links endpoint must answer", response);
        if (!response)
            return 0;

        LOK_ASSERT_EQUAL(std::string("*"), response->header().get("Access-Control-Allow-Origin"));
        return static_cast<unsigned>(response->statusLine().statusCode());
    }

    /// Runs the POST sequence once the view has a token and the document is up.
    void maybeStartPost()
    {
        if (_phase != Phase::WaitToken || _oneTimeToken.empty() || !_documentLoaded ||
            _postThread.joinable())
            return;

        TRANSITION_STATE(_phase, Phase::Posting);
        _postThread = std::thread(
            [this, oneTimeToken = _oneTimeToken]
            {
                // The browser's preflight is answered with what the POST may carry.
                const std::shared_ptr<const http::Response> options = preflight();
                LOK_ASSERT_MESSAGE("The links endpoint must answer the preflight", options);
                if (options)
                {
                    LOK_ASSERT_EQUAL(http::StatusCode::NoContent, options->statusCode());
                    LOK_ASSERT_EQUAL(std::string("*"),
                                     options->header().get("Access-Control-Allow-Origin"));
                    LOK_ASSERT_EQUAL(std::string("POST, OPTIONS"),
                                     options->header().get("Access-Control-Allow-Methods"));
                    LOK_ASSERT_EQUAL(std::string("Content-Type"),
                                     options->header().get("Access-Control-Allow-Headers"));
                }

                // A batch with an incomplete link registers nothing.
                LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::BadRequest),
                                 postLinks(oneTimeToken, /*complete=*/false));

                // A body that carries both Link and Links registers nothing either.
                LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::BadRequest),
                                 postLinks(oneTimeToken, /*complete=*/true, /*withSingle=*/true));

                // A batch naming a document that is not open is refused the way a wrong token
                // is, and spends nothing either.
                LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::Unauthorized),
                                 postLinks(oneTimeToken, /*complete=*/true, /*withSingle=*/false,
                                           fileWopiSrc(9)));

                // The refused batches did not spend the token, so the complete batch is
                // registered with it.
                _registered = true;
                LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK),
                                 postLinks(oneTimeToken, /*complete=*/true));

                // The token was spent once, for the whole batch.
                LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::Unauthorized),
                                 postLinks(oneTimeToken, /*complete=*/true));

                // Both registered tokens serve this view's subscriptions.
                TRANSITION_STATE(_phase, Phase::WaitConnected);
                WSD_CMD("remotedocsubscribe source=batch-2");
                WSD_CMD("remotedocsubscribe source=batch-3");
            });
    }

public:
    UnitLinkPostBatch()
        : WopiTestServer("UnitLinkPostBatch")
        , _phase(Phase::Load)
    {
    }

    ~UnitLinkPostBatch()
    {
        if (_postThread.joinable())
            _postThread.join();
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        _documentLoaded = true;
        maybeStartPost();
        return true;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (message.starts_with("linktoken:"))
        {
            TST_LOG("Got: [" << message << ']');
            // Keep the first token; a fresh one arrives after the accepted POST.
            if (_oneTimeToken.empty())
            {
                _oneTimeToken = std::string(message.substr(message.find(' ') + 1));
                maybeStartPost();
            }

            return false;
        }

        if (message.starts_with("remotelinks:"))
        {
            TST_LOG("Got: [" << message << ']');
            if (!_registered && message.find("batch-") != std::string_view::npos)
                failTest("A refused batch must register nothing");
            return false;
        }

        return false;
    }

    void onDocBrokerRemoteDocumentEvent(const std::string& /*docKey*/,
                                        const std::string& message) override
    {
        TST_LOG("Got: [" << message << ']');

        if (message.find("event=connected") != std::string::npos)
        {
            if (_phase == Phase::WaitConnected && ++_connectedCount == 2)
            {
                TRANSITION_STATE(_phase, Phase::Done);
                passTest("One POST registered two links and spent the token once");
            }
        }
        else if (message.find("event=error") != std::string::npos)
        {
            failTest("Unexpected remote document error: " + std::string(message));
        }
    }

    void invokeWSDTest() override
    {
        if (_phase == Phase::Load)
        {
            TRANSITION_STATE(_phase, Phase::WaitToken);

            initWebsocket("/wopi/files/1?access_token=firsttoken");
            WSD_CMD("load url=" + getWopiSrc());
        }
    }
};

/// Drops a remote link over the remotelinkremove command: a view drops it for every view
class UnitLinkDelete : public WopiTestServer
{
    /// The persistent link the registered remote link is bound to.
    static constexpr auto SourceLink = "storage:quarter-3";

    STATE_ENUM(Phase, Load, WaitToken, Registering, WaitListed, WaitSyntaxError, WaitNotFound,
               WaitDropped, Done)
    _phase;

    /// The latest one-time token the view was handed.
    std::string _oneTimeToken;
    bool _documentLoaded = false;
    /// Whether the list the views are sent has named the remote document.
    bool _listed = false;

    /// Guards the phase against the thread the POST runs on.
    std::mutex _mutex;
    std::thread _postThread;

    std::string documentWopiSrc() const { return getWopiHostURI() + "/wopi/files/1"; }

    std::string remoteWopiSrc() const { return getWopiHostURI() + "/wopi/files/2"; }

    unsigned postLink(const std::string& oneTimeToken)
    {
        http::Request request("/cool/links?WOPISrc=" + Uri::encode(documentWopiSrc()),
                              http::Request::VERB_POST);
        request.setBody("{\"Nonce\":\"" + oneTimeToken + "\",\"Link\":{\"WOPISrc\":\"" +
                            remoteWopiSrc() + "\",\"AccessToken\":\"remotetoken\"," +
                            "\"PersistentLink\":\"" + std::string(SourceLink) + "\"}}",
                        "application/json");

        auto session = http::Session::create(helpers::getTestServerURI());
        session->setTimeout(std::chrono::seconds(10));
        const std::shared_ptr<const http::Response> response = session->syncRequest(request);
        LOK_ASSERT_MESSAGE("The links endpoint must answer", response);
        if (!response)
            return 0;

        LOK_ASSERT_EQUAL(std::string("*"), response->header().get("Access-Control-Allow-Origin"));
        return static_cast<unsigned>(response->statusLine().statusCode());
    }

    /// Registers the document once the view has a token and the document is up.
    void maybeStartPost()
    {
        std::lock_guard<std::mutex> lock(_mutex);

        if (_phase != Phase::WaitToken || _oneTimeToken.empty() || !_documentLoaded ||
            _postThread.joinable())
            return;

        TRANSITION_STATE(_phase, Phase::Registering);
        _postThread = std::thread(
            [this, oneTimeToken = _oneTimeToken]
            {
                LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK),
                                 postLink(oneTimeToken));
                TRANSITION_STATE(_phase, Phase::WaitListed);
                // The list may already have arrived while the POST was in flight, so
                // nothing else would start the drop.
                maybeStartRemove();
            });
    }

    /// Drops the document again, once the accepted POST has put it on the list.
    void maybeStartRemove()
    {
        std::lock_guard<std::mutex> lock(_mutex);

        if (_phase != Phase::WaitListed || !_listed)
            return;

        // A command that names no persistent link is refused.
        TRANSITION_STATE(_phase, Phase::WaitSyntaxError);
        WSD_CMD("remotelinkremove");
    }

public:
    UnitLinkDelete()
        : WopiTestServer("UnitLinkDelete")
        , _phase(Phase::Load)
    {
    }

    ~UnitLinkDelete()
    {
        if (_postThread.joinable())
            _postThread.join();
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        _documentLoaded = true;
        maybeStartPost();
        return true;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (message.starts_with("linktoken:"))
        {
            TST_LOG("Got: [" << message << ']');
            _oneTimeToken = std::string(message.substr(message.find(' ') + 1));
            maybeStartPost();
            return false;
        }

        if (message.starts_with("error: cmd=remotelinkremove"))
        {
            TST_LOG("Got: [" << message << ']');
            std::lock_guard<std::mutex> lock(_mutex);

            if (_phase == Phase::WaitSyntaxError)
            {
                LOK_ASSERT_MESSAGE("Expected a syntax rejection",
                                   message.find("kind=syntax") != std::string_view::npos);

                // A persistent link no remote link is bound to leaves the list as it is.
                TRANSITION_STATE(_phase, Phase::WaitNotFound);
                WSD_CMD("remotelinkremove source=" + Uri::encode("storage:other"));
            }
            else if (_phase == Phase::WaitNotFound)
            {
                LOK_ASSERT_MESSAGE("Expected a not-found rejection",
                                   message.find("kind=notfound") != std::string_view::npos);

                TRANSITION_STATE(_phase, Phase::WaitDropped);
                WSD_CMD("remotelinkremove source=" + Uri::encode(SourceLink));
            }
            else
            {
                LOK_ASSERT_FAIL("Unexpected remotelinkremove error");
            }

            return false;
        }

        if (message.starts_with("remotelinks:"))
        {
            TST_LOG("Got: [" << message << ']');
            const bool names = message.find(SourceLink) != std::string_view::npos;

            if (names)
            {
                _listed = true;
                maybeStartRemove();
                return false;
            }

            // The list that follows the accepted drop names the document no more.
            if (_phase == Phase::WaitDropped && _listed)
            {
                TRANSITION_STATE(_phase, Phase::Done);
                passTest("The dropped remote link left the list");
            }

            return false;
        }

        return false;
    }

    void invokeWSDTest() override
    {
        if (_phase == Phase::Load)
        {
            TRANSITION_STATE(_phase, Phase::WaitToken);

            initWebsocket("/wopi/files/1?access_token=firsttoken");
            WSD_CMD("load url=" + getWopiSrc());
        }
    }
};

/// A remote link registered for a presentation is on the list alone. A view that asks for it
/// has the document keep it with no slide linked to it, so it is saved with the document, and
/// has the document keep it no more.
class UnitLinkKeptSource : public WopiTestServer
{
    /// The persistent link the registered remote link is bound to.
    static constexpr auto SourceLink = "storage:library";

    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitListed, WaitRefused, WaitKept, WaitDropped, Done)
    _phase;

    /// The persistent links of the sources a slidelinks: message lists as kept.
    static std::vector<std::string> keptSources(const std::string_view message)
    {
        std::vector<std::string> kept;
        Poco::JSON::Object::Ptr root;
        const std::size_t start = message.find('{');
        if (start == std::string_view::npos || !JsonUtil::parseJSON(message.substr(start), root))
            return kept;

        const Poco::JSON::Array::Ptr sources = root->getArray("sources");
        for (std::size_t i = 0; sources && i < sources->size(); ++i)
            kept.push_back(
                JsonUtil::getObject(sources, i)->optValue<std::string>("source", std::string()));
        return kept;
    }

public:
    UnitLinkKeptSource()
        : WopiTestServer("UnitLinkKeptSource", "slide-link-source.odp")
        , _phase(Phase::Load)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        if (_phase == Phase::WaitLoadStatus)
        {
            TRANSITION_STATE(_phase, Phase::WaitListed);
            registerRemoteLink(
                socketPoll(), getWopiHostURI() + "/wopi/files/consumer.odp", "anything",
                getWopiHostURI() + "/wopi/files/slide-link-source.odp", "remotetoken",
                [this](unsigned status)
                { LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK), status); },
                std::string(), SourceLink);
        }

        return true;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (message.starts_with("remotelinks:") && _phase == Phase::WaitListed &&
            message.find(SourceLink) != std::string_view::npos)
        {
            // The link is on the list. A link that is not on it cannot be kept.
            TRANSITION_STATE(_phase, Phase::WaitRefused);
            WSD_CMD("remotelinkkeep source=" + Uri::encode("storage:other") + " keep=1");
            return false;
        }

        if (message.starts_with("error: cmd=remotelinkkeep") && _phase == Phase::WaitRefused)
        {
            LOK_ASSERT_MESSAGE("Expected a not-found rejection",
                               message.find("kind=notfound") != std::string_view::npos);
            TRANSITION_STATE(_phase, Phase::WaitKept);
            WSD_CMD("remotelinkkeep source=" + Uri::encode(SourceLink) + " keep=1");
            return false;
        }

        if (!message.starts_with("slidelinks:"))
            return false;

        TST_LOG("Got: [" << message << ']');
        const std::vector<std::string> kept = keptSources(message);

        // Registering the link alone keeps nothing in the document.
        LOK_ASSERT_MESSAGE("The document keeps a source nobody asked it to keep",
                           kept.empty() || _phase == Phase::WaitKept ||
                               _phase == Phase::WaitDropped);

        if (_phase == Phase::WaitKept && kept == std::vector<std::string>{ SourceLink })
        {
            // The document lists the kept link though no slide is linked to it.
            TRANSITION_STATE(_phase, Phase::WaitDropped);
            WSD_CMD("remotelinkkeep source=" + Uri::encode(SourceLink) + " keep=0");
        }
        else if (_phase == Phase::WaitDropped && kept.empty())
        {
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("The document kept the link when asked and let it go when asked");
        }

        return false;
    }

    void invokeWSDTest() override
    {
        if (_phase == Phase::Load)
        {
            TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

            initWebsocket("/wopi/files/consumer.odp?access_token=anything");
            WSD_CMD("load url=" + getWopiSrc());
        }
    }
};

/// Two documents subscribe to each other at the same moment. Exactly one
/// link survives and the other is refused as a cycle, so the pair cannot
/// keep each other loaded forever.
class UnitRemoteDocumentMutual : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitFirstLoad, LoadSecond, WaitSecondLoad, WaitOutcome, Done) _phase;

    /// The user of the second document.
    std::unique_ptr<UnitWebSocket> _secondWs;

    int _connectedCount = 0;
    int _cycleCount = 0;

    std::string fileWopiSrc(int fileId) const
    {
        return getWopiHostURI() + "/wopi/files/" + std::to_string(fileId);
    }

public:
    UnitRemoteDocumentMutual()
        : WopiTestServer("UnitRemoteDocumentMutual")
        , _phase(Phase::Load)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        if (_phase == Phase::WaitFirstLoad)
        {
            // The storage registers the second document as a remote link of the first.
            registerRemoteLink(
                socketPoll(), fileWopiSrc(1), "anything", fileWopiSrc(2), "remotetoken",
                [this](unsigned status)
                {
                    LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK), status);
                    TRANSITION_STATE(_phase, Phase::LoadSecond);
                });
        }
        else if (_phase == Phase::WaitSecondLoad)
        {
            // The storage registers the first document as a remote link of the second, then
            // both documents subscribe to each other back to back, before either connection
            // chain can have traveled.
            TRANSITION_STATE(_phase, Phase::WaitOutcome);
            registerRemoteLink(
                socketPoll(), fileWopiSrc(2), "anything", fileWopiSrc(1), "remotetoken",
                [this](unsigned status)
                {
                    LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK), status);
                    WSD_CMD("remotedocsubscribe source=" + Uri::encode(fileWopiSrc(2)));
                    helpers::sendTextFrame(
                        _secondWs->getWebSocket(),
                        "remotedocsubscribe source=" + Uri::encode(fileWopiSrc(1)), getTestname());
                });
        }

        return true;
    }

    void onDocBrokerRemoteDocumentEvent(const std::string& /*docKey*/,
                                        const std::string& message) override
    {
        if (_phase != Phase::WaitOutcome)
            return;

        TST_LOG("Got: [" << message << ']');

        if (message.find("event=connected") != std::string::npos)
        {
            ++_connectedCount;
            LOK_ASSERT_MESSAGE("Both mutual subscriptions connected, the documents keep each "
                               "other loaded",
                               _connectedCount < 2);
        }
        else if (message.find("event=error") != std::string::npos)
        {
            LOK_ASSERT_MESSAGE("Expected only cycle rejections",
                               message.find("kind=cycledetected") != std::string::npos);
            ++_cycleCount;
        }

        // Each document reports the rejection it was answered with, and the
        // registry and the connection chain can each refuse one end, so the
        // rejection may be seen more than once.
        if (_connectedCount == 1 && _cycleCount > 0)
        {
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("One of two mutual subscriptions connected, the other was refused");
        }
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitFirstLoad);

                initWebsocket("/wopi/files/1?access_token=anything");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::LoadSecond:
            {
                TRANSITION_STATE(_phase, Phase::WaitSecondLoad);

                const std::string secondWopiSrc =
                    Uri::encode(fileWopiSrc(2) + "?access_token=anything");
                TST_LOG("Connecting the second document: " << secondWopiSrc);
                _secondWs = std::make_unique<UnitWebSocket>(
                    socketPoll(), "/cool/" + secondWopiSrc + "/ws", getTestname());
                helpers::sendTextFrame(_secondWs->getWebSocket(), "load url=" + secondWopiSrc,
                                       getTestname());
                break;
            }
            default:
            {
                break;
            }
        }
    }
};

/// A read-only client command sent to a subscribed remote document travels
/// over the headless session and its reply comes back to the originating
/// view, stamped with the remote's WOPISrc; a modifying command is refused,
/// and so is a command whose name only starts like a read-only one.
class UnitRemoteDocumentCommand : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitConnected, WaitResult, Done) _phase;

    std::string remoteWopiSrc() const
    {
        return getWopiHostURI() + "/wopi/files/2";
    }

    std::string encodedRemoteWopiSrc() const { return Uri::encode(remoteWopiSrc()); }

public:
    UnitRemoteDocumentCommand()
        : WopiTestServer("UnitRemoteDocumentCommand")
        , _phase(Phase::Load)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        if (_phase == Phase::WaitLoadStatus)
        {
            // The storage registers the remote link for the user, and the view then asks
            // for the remote document.
            TRANSITION_STATE(_phase, Phase::WaitConnected);
            registerRemoteLink(socketPoll(), getWopiHostURI() + "/wopi/files/1", "anything",
                               remoteWopiSrc(), "remotetoken",
                               [this](unsigned status)
                               {
                                   LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK),
                                                    status);
                                   WSD_CMD("remotedocsubscribe source=" + encodedRemoteWopiSrc());
                               });
        }

        return true;
    }

    void onDocBrokerRemoteDocumentEvent(const std::string& /*docKey*/,
                                        const std::string& message) override
    {
        if (message.find("event=connected") != std::string_view::npos &&
            _phase == Phase::WaitConnected)
        {
            TRANSITION_STATE(_phase, Phase::WaitResult);

            // A modifying command must be refused by the read-only filter
            // and never reach the remote.
            WSD_CMD("remotedoccommand source=" + encodedRemoteWopiSrc() +
                    " key type=input char=97 key=0");
            WSD_CMD("remotedoccommand source=" + encodedRemoteWopiSrc() + " statusx");

            // A read-only command round-trips to the remote and back.
            WSD_CMD("remotedoccommand source=" + encodedRemoteWopiSrc() + " getslidesections");
        }
        else if (message.find("event=modified value=true") != std::string_view::npos)
        {
            failTest("A read-only command modified the remote document");
        }
        else if (message.find("event=error") != std::string_view::npos)
        {
            failTest("Unexpected remote document error: " + std::string(message));
        }
    }

    bool filterSessionInput(Session*, const char* buffer, std::size_t length,
                            std::unique_ptr<std::vector<char>>& /*replace*/) override
    {
        // The commands that reach the remote document arrive in order, so the refused one
        // would arrive before the reply the test passes on.
        if (std::string_view(buffer, length).starts_with("statusx"))
            failTest("A command that only starts like a read-only one reached the remote");

        return false;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        // The remote streams several frames once a command channel is open;
        // the test passes on the getslidesections reply and ignores the rest.
        if (message.starts_with("remotedoccommandresult:") && _phase == Phase::WaitResult &&
            message.find("slidesections:") != std::string_view::npos)
        {
            TST_LOG("Got: [" << message << ']');
            LOK_ASSERT_MESSAGE("The reply names the remote by its persistent link",
                               message.find(encodedRemoteWopiSrc()) != std::string_view::npos);

            TRANSITION_STATE(_phase, Phase::Done);
            passTest("A read-only command round-tripped to the remote and back");
        }

        return false;
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                initWebsocket("/wopi/files/1?access_token=anything");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            default:
            {
                break;
            }
        }
    }
};

/// A document subscribes to a remote link whose file is gone from storage.
/// The storage answers the remote load with 404, so the subscriber is told the
/// source is missing rather than merely disconnected. A source that cannot be
/// loaded then holds no connection of the process: with room for one remote
/// document at a time, a second source still connects after the first failed.
class UnitRemoteDocumentMissing : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitMissing, WaitReadableSource, Done) _phase;

    std::string remoteWopiSrc() const { return getWopiHostURI() + "/wopi/files/2"; }

    std::string encodedRemoteWopiSrc() const { return Uri::encode(remoteWopiSrc()); }

    /// A second source, whose file the storage serves normally.
    std::string readableWopiSrc() const { return getWopiHostURI() + "/wopi/files/3"; }

    std::string encodedReadableWopiSrc() const { return Uri::encode(readableWopiSrc()); }

public:
    UnitRemoteDocumentMissing()
        : WopiTestServer("UnitRemoteDocumentMissing")
        , _phase(Phase::Load)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
        // Room for one remote document at a time, so the second source connects
        // only if the first one stopped holding its slot.
        config.setInt("remote_links.max_remote_docs", 1);
    }

    std::unique_ptr<http::Response>
    assertCheckFileInfoRequest(const Poco::Net::HTTPRequest& request) override
    {
        // The remote link's file is gone, so the storage cannot find it.
        // The subscribing document itself still loads normally.
        if (Poco::URI(request.getURI()).getPath().ends_with("/2"))
            return std::make_unique<http::Response>(http::StatusCode::NotFound);

        return nullptr;
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        if (_phase == Phase::WaitLoadStatus)
        {
            // The subscriber document is up; the storage registers both the missing file
            // and the readable one as remote links, and the view asks for the missing one.
            TRANSITION_STATE(_phase, Phase::WaitMissing);
            const std::string documentWopiSrc = getWopiHostURI() + "/wopi/files/1";
            registerRemoteLink(
                socketPoll(), documentWopiSrc, "anything", remoteWopiSrc(), "remotetoken",
                [this, documentWopiSrc](unsigned status)
                {
                    LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK), status);
                    registerRemoteLink(
                        socketPoll(), documentWopiSrc, "anything", readableWopiSrc(), "remotetoken",
                        [this](unsigned readableStatus)
                        {
                            LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK),
                                             readableStatus);
                            WSD_CMD("remotedocsubscribe source=" + encodedRemoteWopiSrc());
                        });
                });
        }

        return true;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (!message.starts_with("remotelinks:"))
            return false;

        TST_LOG("Got: [" << message << ']');

        // The subscribe fails to read the source, so the entry ends up missing.
        if (_phase == Phase::WaitMissing &&
            message.find("\"state\":\"missing\"") != std::string_view::npos)
        {
            TST_LOG("The source that is gone was reported missing, asking for the readable one");
            TRANSITION_STATE(_phase, Phase::WaitReadableSource);
            WSD_CMD("remotedocsubscribe source=" + encodedReadableWopiSrc());
            return false;
        }

        // The source that is gone reports missing and never connects, so a
        // connected state here is the readable source's own.
        if (_phase == Phase::WaitReadableSource &&
            message.find("\"state\":\"connected\"") != std::string_view::npos)
        {
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("A source that could not be loaded stops holding a connection of the "
                     "process, so the next source connects");
        }

        return false;
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                initWebsocket("/wopi/files/1?access_token=anything");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitLoadStatus:
            case Phase::WaitMissing:
            case Phase::WaitReadableSource:
            case Phase::Done:
            {
                break;
            }
        }
    }
};

/// A view subscribes to sources whose files are gone from storage, and each report comes back
/// missing. A record in that state holds no connection: subscribing to the same source again
/// reads the storage afresh, and with as many missing sources as the per-view link limit, a
/// readable source still connects.
class UnitRemoteDocumentRetry : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitMissing, WaitRetryMissing, WaitAllMissing,
               WaitReadableSource, Done)
    _phase;

    /// CheckFileInfo requests answered with 404, counted per source file id.
    std::map<int, int> _goneRequests;

    std::string fileWopiSrc(int id) const
    {
        return getWopiHostURI() + "/wopi/files/" + std::to_string(id);
    }

    std::string encodedFileWopiSrc(int id) const { return Uri::encode(fileWopiSrc(id)); }

    /// How many sources the given list message reports in the given state.
    static std::size_t countStates(const std::string_view message, const std::string_view state)
    {
        const std::string needle = "\"state\":\"" + std::string(state) + '"';
        std::size_t count = 0;
        for (std::size_t pos = message.find(needle); pos != std::string_view::npos;
             pos = message.find(needle, pos + needle.size()))
            ++count;
        return count;
    }

    /// The storage registers the sources from the given file id up to 6 as remote links, one
    /// after the other: four sources whose files are gone, as many as the per-view link limit,
    /// and one readable source. The view then asks for the first source that is gone.
    void registerSources(int id)
    {
        if (id > 6)
        {
            WSD_CMD("remotedocsubscribe source=" + encodedFileWopiSrc(2));
            return;
        }

        registerRemoteLink(socketPoll(), fileWopiSrc(1), "anything", fileWopiSrc(id), "remotetoken",
                           [this, id](unsigned status)
                           {
                               LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK),
                                                status);
                               registerSources(id + 1);
                           });
    }

public:
    UnitRemoteDocumentRetry()
        : WopiTestServer("UnitRemoteDocumentRetry")
        , _phase(Phase::Load)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
        // Room for several remote documents at once, so the per-view link limit is the one
        // limit exercised here.
        config.setInt("remote_links.max_remote_docs", 16);
        config.setInt("remote_links.max_links_per_document", 4);
    }

    std::unique_ptr<http::Response>
    assertCheckFileInfoRequest(const Poco::Net::HTTPRequest& request) override
    {
        // The files of the sources 2 to 5 are gone, so the storage cannot find them. The
        // subscribing document itself and the source 6 load normally.
        const std::string path = Poco::URI(request.getURI()).getPath();
        for (int id = 2; id <= 5; ++id)
        {
            if (path.ends_with("/" + std::to_string(id)))
            {
                ++_goneRequests[id];
                return std::make_unique<http::Response>(http::StatusCode::NotFound);
            }
        }

        return nullptr;
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        if (_phase == Phase::WaitLoadStatus)
        {
            // The subscriber document is up; the storage registers the sources.
            TRANSITION_STATE(_phase, Phase::WaitMissing);
            registerSources(2);
        }

        return true;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (!message.starts_with("remotelinks:"))
            return false;

        TST_LOG("Got: [" << message << ']');

        // The first read of the source failed, so its entry reports missing. Subscribing to
        // the same source again opens a fresh attempt.
        if (_phase == Phase::WaitMissing && countStates(message, "missing") == 1)
        {
            TST_LOG("The source that is gone was reported missing, subscribing to it again");
            TRANSITION_STATE(_phase, Phase::WaitRetryMissing);
            WSD_CMD("remotedocsubscribe source=" + encodedFileWopiSrc(2));
            return false;
        }

        // The second subscribe read the storage again and came back missing again.
        if (_phase == Phase::WaitRetryMissing && countStates(message, "missing") == 1)
        {
            if (_goneRequests[2] < 2)
            {
                failTest("The second subscribe to a missing source must read the storage "
                         "again, but it was read " +
                         std::to_string(_goneRequests[2]) + " times");
                return false;
            }

            TST_LOG("The retried source was read again, filling the link limit with gone sources");
            TRANSITION_STATE(_phase, Phase::WaitAllMissing);
            for (int id = 3; id <= 5; ++id)
                WSD_CMD("remotedocsubscribe source=" + encodedFileWopiSrc(id));
            return false;
        }

        // All four sources that are gone report missing, so together they would fill the
        // per-view link limit if they counted. The readable source is asked for next.
        if (_phase == Phase::WaitAllMissing && countStates(message, "missing") == 4)
        {
            TST_LOG("All the gone sources report missing, asking for the readable one");
            TRANSITION_STATE(_phase, Phase::WaitReadableSource);
            WSD_CMD("remotedocsubscribe source=" + encodedFileWopiSrc(6));
            return false;
        }

        if (_phase == Phase::WaitReadableSource &&
            message.find("\"state\":\"connected\"") != std::string_view::npos)
        {
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("A missing source can be subscribed to again, and missing sources do not "
                     "count toward the per-view link limit");
        }

        return false;
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                initWebsocket("/wopi/files/1?access_token=anything");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitLoadStatus:
            case Phase::WaitMissing:
            case Phase::WaitRetryMissing:
            case Phase::WaitAllMissing:
            case Phase::WaitReadableSource:
            case Phase::Done:
            {
                break;
            }
        }
    }
};

/// Two views of one document hold different access to the same related source:
/// only the view the storage registered the token for can subscribe. The
/// other view, which sees the source but holds no token, is refused, so one
/// view's access is never borrowed by another.
class UnitRemoteDocumentIsolation : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitFirstLoad, LoadSecond, WaitSecondView, WaitOutcome, Done) _phase;

    /// The second view of the same document, holding no token for the source.
    std::unique_ptr<UnitWebSocket> _secondWs;

    bool _sawConnected = false;
    bool _sawNoToken = false;

    std::string remoteWopiSrc() const
    {
        return getWopiHostURI() + "/wopi/files/2";
    }

    std::string encodedRemoteWopiSrc() const { return Uri::encode(remoteWopiSrc()); }

public:
    UnitRemoteDocumentIsolation()
        : WopiTestServer("UnitRemoteDocumentIsolation")
        , _phase(Phase::Load)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        if (_phase == Phase::WaitFirstLoad)
        {
            // The storage registers the source for the first user only, so the second view
            // sees the source but holds no token for it.
            registerRemoteLink(socketPoll(), getWopiHostURI() + "/wopi/files/1", "firsttoken",
                               remoteWopiSrc(), "remotetoken",
                               [this](unsigned status)
                               {
                                   LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK),
                                                    status);
                                   TRANSITION_STATE(_phase, Phase::LoadSecond);
                               });
        }

        return true;
    }

    bool onViewLoaded(const std::string& message) override
    {
        TST_LOG("onViewLoaded: [" << message << ']');

        if (_phase == Phase::WaitSecondView)
        {
            TRANSITION_STATE(_phase, Phase::WaitOutcome);

            // The first view holds the token and connects.
            WSD_CMD("remotedocsubscribe source=" + encodedRemoteWopiSrc());

            // The second view holds no token for the source and is refused.
            helpers::sendTextFrame(_secondWs->getWebSocket(),
                                   "remotedocsubscribe source=" + encodedRemoteWopiSrc(),
                                   getTestname());
        }

        return true;
    }

    void onDocBrokerRemoteDocumentEvent(const std::string& /*docKey*/,
                                        const std::string& message) override
    {
        TST_LOG("Got: [" << message << ']');

        if (message.find("event=connected") != std::string::npos)
            _sawConnected = true;
        else if (message.find("event=error") != std::string::npos &&
                 message.find("kind=notoken") != std::string::npos)
            _sawNoToken = true;

        if (_phase == Phase::WaitOutcome && _sawConnected && _sawNoToken)
        {
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("Only the view holding the token subscribed; the other was refused");
        }
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitFirstLoad);

                initWebsocket("/wopi/files/1?access_token=firsttoken");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::LoadSecond:
            {
                TRANSITION_STATE(_phase, Phase::WaitSecondView);

                const std::string secondWopiSrc =
                    Uri::encode(getWopiHostURI() + "/wopi/files/1?access_token=secondtoken");
                TST_LOG("Connecting a second view: " << secondWopiSrc);
                _secondWs = std::make_unique<UnitWebSocket>(
                    socketPoll(), "/cool/" + secondWopiSrc + "/ws", getTestname());
                helpers::sendTextFrame(_secondWs->getWebSocket(), "load url=" + secondWopiSrc,
                                       getTestname());
                break;
            }
            default:
            {
                break;
            }
        }
    }
};

/// A document (file 1) has an editing view and a read-only view, and the editing view's storage
/// registered a remote document (file 2). The read-only view can neither bind the persistent
/// link to another document over POST /cool/links nor drop it with remotelinkremove, so the
/// editing view still reaches file 2 under it afterwards.
class UnitLinkReadOnlyView : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitFirstLoad, LoadSecond, WaitSecondView, WaitPostRefused,
               WaitRemoveRefused, WaitConnected, Done)
    _phase;

    /// The read-only view of the same document.
    std::unique_ptr<UnitWebSocket> _secondWs;

    std::string fileWopiSrc(int fileId) const
    {
        return getWopiHostURI() + "/wopi/files/" + std::to_string(fileId);
    }

public:
    UnitLinkReadOnlyView()
        : WopiTestServer("UnitLinkReadOnlyView")
        , _phase(Phase::Load)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
    }

    void configCheckFileInfo(const Poco::Net::HTTPRequest& request,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        if (request.getURI().find("access_token=secondtoken") != std::string::npos)
            fileInfo->set("UserCanWrite", "false");
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        if (_phase == Phase::WaitFirstLoad)
        {
            registerRemoteLink(socketPoll(), fileWopiSrc(1), "firsttoken", fileWopiSrc(2),
                               "remotetoken",
                               [this](unsigned status)
                               {
                                   LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK),
                                                    status);
                                   TRANSITION_STATE(_phase, Phase::LoadSecond);
                               });
        }

        return true;
    }

    bool onViewLoaded(const std::string& message) override
    {
        TST_LOG("onViewLoaded: [" << message << ']');

        if (_phase == Phase::WaitSecondView)
        {
            TRANSITION_STATE(_phase, Phase::WaitPostRefused);

            // The read-only view's storage binds the persistent link of file 2 to file 3.
            registerRemoteLink(
                socketPoll(), fileWopiSrc(1), "secondtoken", fileWopiSrc(3), "othertoken",
                [this](unsigned status)
                {
                    LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::Unauthorized),
                                     status);
                    TRANSITION_STATE(_phase, Phase::WaitRemoveRefused);
                    helpers::sendTextFrame(_secondWs->getWebSocket(),
                                           "remotelinkremove source=" +
                                               Uri::encode(fileWopiSrc(2)),
                                           getTestname());
                },
                std::string(), fileWopiSrc(2));
        }

        return true;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (message.starts_with("error: cmd=remotelinkremove"))
        {
            TST_LOG("Got: [" << message << ']');
            LOK_ASSERT_MESSAGE("Unexpected remotelinkremove error",
                               _phase == Phase::WaitRemoveRefused);
            LOK_ASSERT_MESSAGE("Expected a read-only rejection",
                               message.find("kind=readonly") != std::string_view::npos);

            TRANSITION_STATE(_phase, Phase::WaitConnected);
            WSD_CMD("remotedocsubscribe source=" + Uri::encode(fileWopiSrc(2)));
        }

        return false;
    }

    void onDocBrokerRemoteDocumentEvent(const std::string& /*docKey*/,
                                        const std::string& message) override
    {
        TST_LOG("Got: [" << message << ']');

        if (_phase != Phase::WaitConnected)
            return;

        LOK_ASSERT_MESSAGE("Expected no remote document error",
                           message.find("event=error") == std::string::npos);
        if (message.find("event=connected") != std::string::npos)
        {
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("The read-only view left the remote link as the editing view set it");
        }
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitFirstLoad);

                initWebsocket("/wopi/files/1?access_token=firsttoken");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::LoadSecond:
            {
                TRANSITION_STATE(_phase, Phase::WaitSecondView);

                const std::string secondWopiSrc =
                    Uri::encode(fileWopiSrc(1) + "?access_token=secondtoken");
                _secondWs = std::make_unique<UnitWebSocket>(
                    socketPoll(), "/cool/" + secondWopiSrc + "/ws", getTestname());
                helpers::sendTextFrame(_secondWs->getWebSocket(), "load url=" + secondWopiSrc,
                                       getTestname());
                break;
            }
            default:
            {
                break;
            }
        }
    }
};

/// A document (file 1) subscribes to a remote document (file 2). When another
/// user saves the remote document to storage, the subscriber's remote
/// links list picks up the source's new last-modified time and the client
/// is told the source is newer.
class UnitRemoteDocumentSaved : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitConnected, LoadEditor, WaitEditorView, WaitSaved,
               Done)
    _phase;

    /// A second user editing the remote document (file 2).
    std::unique_ptr<UnitWebSocket> _editorWs;

    /// The last-modified time last seen in a remote links list.
    std::string _lastSeenModifiedTime;
    /// The time seen just before the editor saved the remote document.
    std::string _modifiedTimeBeforeSave;
    bool _sawSavedEvent = false;
    bool _sawUpdatedTime = false;

    std::string remoteWopiSrc() const { return getWopiHostURI() + "/wopi/files/2"; }

    std::string encodedRemoteWopiSrc() const { return Uri::encode(remoteWopiSrc()); }

    static std::string modifiedTimeOf(std::string_view message)
    {
        static constexpr std::string_view key = "\"lastModifiedTime\":\"";
        const std::size_t start = message.find(key);
        if (start == std::string_view::npos)
            return std::string();
        const std::size_t from = start + key.size();
        const std::size_t end = message.find('"', from);
        if (end == std::string_view::npos)
            return std::string();
        return std::string(message.substr(from, end - from));
    }

    void finishWhenPropagated()
    {
        if (_phase == Phase::WaitSaved && _sawSavedEvent && _sawUpdatedTime)
        {
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("The remote save updated the remote link's last modified time and "
                     "notified the client");
        }
    }

public:
    UnitRemoteDocumentSaved()
        : WopiTestServer("UnitRemoteDocumentSaved")
        , _phase(Phase::Load)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        if (_phase == Phase::WaitLoadStatus)
        {
            // The storage registers the remote link for the user, and the view then asks
            // for the remote document.
            TRANSITION_STATE(_phase, Phase::WaitConnected);
            registerRemoteLink(
                socketPoll(), getWopiHostURI() + "/wopi/files/1", "anything", remoteWopiSrc(),
                "remotetoken",
                [this](unsigned status)
                {
                    LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK), status);
                    WSD_CMD("remotedocsubscribe source=" + encodedRemoteWopiSrc());
                },
                Util::getIso8601FracformatTime(getFileLastModifiedTime()));
        }

        return true;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (message.starts_with("remotelinks:"))
        {
            TST_LOG("Got: [" << message << ']');
            const std::string modifiedTime = modifiedTimeOf(message);
            if (!modifiedTime.empty())
                _lastSeenModifiedTime = modifiedTime;

            if (_phase == Phase::WaitSaved && !_modifiedTimeBeforeSave.empty() &&
                !modifiedTime.empty() && modifiedTime != _modifiedTimeBeforeSave)
            {
                _sawUpdatedTime = true;
                finishWhenPropagated();
            }
            return false;
        }

        return false;
    }

    void onDocBrokerRemoteDocumentEvent(const std::string& /*docKey*/,
                                        const std::string& message) override
    {
        TST_LOG("Got: [" << message << ']');

        if (message.find("event=connected") != std::string::npos)
        {
            if (_phase == Phase::WaitConnected)
                TRANSITION_STATE(_phase, Phase::LoadEditor);
        }
        else if (message.find("event=saved") != std::string::npos)
        {
            // The storage registered the time the source has, so only the editor's save is
            // reported.
            if (_phase != Phase::WaitSaved)
            {
                failTest("A save was reported before the source was saved: " +
                         std::string(message));
                return;
            }

            _sawSavedEvent = true;
            finishWhenPropagated();
        }
        else if (message.find("event=error") != std::string::npos)
        {
            failTest("Unexpected remote document error: " + std::string(message));
        }
    }

    bool onViewLoaded(const std::string& message) override
    {
        TST_LOG("onViewLoaded: [" << message << ']');

        if (_phase == Phase::WaitEditorView)
        {
            TRANSITION_STATE(_phase, Phase::WaitSaved);
            _modifiedTimeBeforeSave = _lastSeenModifiedTime;

            // Change the remote document and upload it to storage. The new
            // last-modified time must reach the subscriber.
            helpers::sendTextFrame(_editorWs->getWebSocket(), "key type=input char=97 key=0",
                                   getTestname());
            helpers::sendTextFrame(_editorWs->getWebSocket(), "key type=up char=0 key=512",
                                   getTestname());
            helpers::sendTextFrame(_editorWs->getWebSocket(),
                                   "save dontTerminateEdit=0 dontSaveIfUnmodified=0",
                                   getTestname());
        }

        return true;
    }

    bool onDataLoss(const std::string& reason) override
    {
        TST_LOG("onDataLoss: " << reason);
        return false;
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                initWebsocket("/wopi/files/1?access_token=anything");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::LoadEditor:
            {
                TRANSITION_STATE(_phase, Phase::WaitEditorView);

                const std::string editorWopiSrc =
                    Uri::encode(remoteWopiSrc() + "?access_token=anything");
                TST_LOG("Connecting an editor to the remote document: " << editorWopiSrc);
                _editorWs = std::make_unique<UnitWebSocket>(
                    socketPoll(), "/cool/" + editorWopiSrc + "/ws", getTestname());
                helpers::sendTextFrame(_editorWs->getWebSocket(), "load url=" + editorWopiSrc,
                                       getTestname());
                break;
            }
            case Phase::WaitLoadStatus:
            case Phase::WaitConnected:
            case Phase::WaitEditorView:
            case Phase::WaitSaved:
            case Phase::Done:
            {
                break;
            }
        }
    }
};

/// A headless connection names the documents already on the chain it was made for. Verifies
/// that a connection naming a chain loads the document.
class UnitRemoteDocumentChain : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, Connecting, Done) _phase;

    /// Carries the connection below, so that waiting for its answer leaves coolwsd's main
    /// thread free to fork the kit it loads in.
    std::thread _connectThread;

    std::string fileWopiSrc(int fileId) const
    {
        return getWopiHostURI() + "/wopi/files/" + std::to_string(fileId);
    }

    /// Loads the given document over a connection of its own, with the given options after
    /// the url. Returns the answer to the load: a status: for a document that loaded, an
    /// error: for a load that was refused, and an empty string when neither arrived.
    std::string loadOverHeadlessConnection(const std::string& wopiSrc,
                                           const std::string& loadOptions)
    {
        const std::string encodedWopiSrc =
            Uri::encode(wopiSrc + "?access_token=anything&permission=readonly");

        const std::shared_ptr<http::WebSocketSession> session =
            http::WebSocketSession::create(helpers::getTestServerURI());
        if (!session)
            return std::string();

        http::Request request("/cool/" + encodedWopiSrc + "/ws");
        session->asyncRequest(request, socketPoll());

        helpers::sendTextFrame(session, "load url=" + encodedWopiSrc + loadOptions,
                               getTestname());

        const std::string answer =
            helpers::getResponseStringAny(session, { "status:", "error:" }, getTestname());
        session->asyncShutdown();
        return answer;
    }

public:
    UnitRemoteDocumentChain()
        : WopiTestServer("UnitRemoteDocumentChain")
        , _phase(Phase::Load)
    {
    }

    ~UnitRemoteDocumentChain()
    {
        if (_connectThread.joinable())
            _connectThread.join();
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
    }

    bool onDataLoss(const std::string& reason) override
    {
        // The documents here are read for their load answer alone and none of
        // them is ever saved, so a document leaving with nothing uploaded is
        // what this test does rather than a loss it reports.
        TST_LOG("onDataLoss (expected): " << reason);
        return false;
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        // The source document loading over the second connection below also
        // lands here; only the first client drives the connection.
        if (_phase != Phase::WaitLoadStatus)
            return true;

        TRANSITION_STATE(_phase, Phase::Connecting);

        // An assertion failure throws, which would leave this thread through
        // no catch of its own, so the answer is reported instead.
        _connectThread = std::thread(
            [this]
            {
                const std::string loaded = loadOverHeadlessConnection(
                    fileWopiSrc(3), " remotechain=" + Uri::encode(fileWopiSrc(4)));
                if (!loaded.starts_with("status:"))
                {
                    failTest("A headless connection naming a chain must load the document, got [" +
                             loaded + ']');
                    return;
                }

                TRANSITION_STATE(_phase, Phase::Done);
                passTest("A headless connection naming a chain loads");
            });

        return true;
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                initWebsocket("/wopi/files/1?access_token=anything");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitLoadStatus:
            case Phase::Connecting:
            case Phase::Done:
            {
                break;
            }
        }
    }
};

/// A headless connection is read-only even when its load URL does not ask for that and the host
/// lets the user write: the last permission the view hears before the document's status is
/// readonly. The view list marks the view as the view of a linked document, with no part.
class UnitRemoteDocumentHeadlessReadOnly : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, Connecting, Done) _phase;

    /// Carries the connection below, so that waiting for its answer leaves coolwsd's main
    /// thread free to fork the kit it loads in.
    std::thread _connectThread;

    std::string fileWopiSrc(int fileId) const
    {
        return getWopiHostURI() + "/wopi/files/" + std::to_string(fileId);
    }

    /// Loads the document over a headless connection whose URL names no permission. Returns
    /// an empty string when the view is read-only and the view list marks it, else what is
    /// wrong.
    std::string checkHeadlessView(const std::string& wopiSrc)
    {
        const std::string encodedWopiSrc = Uri::encode(wopiSrc + "?access_token=anything");

        const std::shared_ptr<http::WebSocketSession> session =
            http::WebSocketSession::create(helpers::getTestServerURI());
        if (!session)
            return "no session";

        http::Request request("/cool/" + encodedWopiSrc + "/ws");
        session->asyncRequest(request, socketPoll());

        helpers::sendTextFrame(session,
                               "load url=" + encodedWopiSrc +
                                   " remotechain=" + Uri::encode(fileWopiSrc(4)),
                               getTestname());

        std::string permission;
        std::string viewInfo;
        std::string problem;
        for (;;)
        {
            const std::string answer = helpers::getResponseStringAny(
                session, { "perm:", "viewinfo:", "status:", "error:" }, getTestname());
            if (answer.starts_with("perm:"))
                permission = answer;
            else if (answer.starts_with("viewinfo:"))
                viewInfo = answer;
            else
            {
                if (!answer.starts_with("status:"))
                    problem = "no status, got [" + answer + ']';
                break;
            }
        }

        if (problem.empty())
        {
            if (viewInfo.empty())
                viewInfo = helpers::getResponseString(session, "viewinfo:", getTestname());

            if (permission != "perm: readonly")
                problem = "the view must be read-only, got [" + permission + ']';
            else if (viewInfo.find("\"remotelink\":\"true\"") == std::string::npos)
                problem = "the view list must mark the view, got [" + viewInfo + ']';
            else if (viewInfo.find("\"part\":") != std::string::npos)
                problem = "the view list must give the view no part, got [" + viewInfo + ']';
        }

        session->asyncShutdown();
        return problem;
    }

public:
    UnitRemoteDocumentHeadlessReadOnly()
        : WopiTestServer("UnitRemoteDocumentHeadlessReadOnly")
        , _phase(Phase::Load)
    {
    }

    ~UnitRemoteDocumentHeadlessReadOnly()
    {
        if (_connectThread.joinable())
            _connectThread.join();
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
    }

    bool onDataLoss(const std::string& reason) override
    {
        // The documents here are read for their load answer alone and none of them is ever
        // saved, so a document leaving with nothing uploaded is what this test does rather than
        // a loss it reports.
        TST_LOG("onDataLoss (expected): " << reason);
        return false;
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        // The document loading over the headless connection below also lands here; only the
        // first client drives the connection.
        if (_phase != Phase::WaitLoadStatus)
            return true;

        TRANSITION_STATE(_phase, Phase::Connecting);

        // An assertion failure throws, which would leave this thread through no catch of its
        // own, so the answer is reported instead.
        _connectThread = std::thread(
            [this]
            {
                const std::string problem = checkHeadlessView(fileWopiSrc(3));
                if (!problem.empty())
                {
                    failTest("Headless view: " + problem);
                    return;
                }

                TRANSITION_STATE(_phase, Phase::Done);
                passTest("A headless view is read-only and marked in the view list");
            });

        return true;
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                initWebsocket("/wopi/files/1?access_token=anything");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitLoadStatus:
            case Phase::Connecting:
            case Phase::Done:
            {
                break;
            }
        }
    }
};

/// A POST /cool/links whose Link object carries a PersistentLink binds the registered document to a
/// source the open document's pages name: the name stops being reported as missing, and the
/// views are sent the registered link, under the name the integrator gave it, standing for
/// that source.
class UnitLinkPostPersistentLink : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitToken, WaitMissing, Posting, WaitBound, Done) _phase;

    /// The source document the pages name, as the user knows it.
    static constexpr auto SourceName = "Q3 #1 100%.odp";

    /// The one-time token the view was handed for the POST.
    std::string _oneTimeToken;
    bool _documentLoaded = false;

    std::mutex _brokerMutex;
    std::weak_ptr<DocumentBroker> _docBroker;

    std::thread _postThread;

    std::string documentWopiSrc() const
    {
        return getWopiHostURI() + "/wopi/files/1";
    }

    std::string remoteWopiSrc() const
    {
        return getWopiHostURI() + "/wopi/files/2";
    }

    /// POSTs the registration, naming the source the pages store, and returns the status.
    unsigned postLink(const std::string& oneTimeToken)
    {
        http::Request request("/cool/links?WOPISrc=" + Uri::encode(documentWopiSrc()),
                              http::Request::VERB_POST);
        request.setBody("{\"Nonce\":\"" + oneTimeToken + "\",\"Link\":{\"WOPISrc\":\"" +
                            remoteWopiSrc() +
                            "\",\"AccessToken\":\"remotetoken\","
                            "\"BaseFileName\":\"Quarter.odp\",\"PersistentLink\":\"" +
                            std::string(SourceName) + "\"}}",
                        "application/json");

        auto session = http::Session::create(helpers::getTestServerURI());
        session->setTimeout(std::chrono::seconds(10));
        const std::shared_ptr<const http::Response> response = session->syncRequest(request);
        LOK_ASSERT_MESSAGE("The links endpoint must answer", response);
        if (!response)
            return 0;

        LOK_ASSERT_EQUAL(std::string("*"), response->header().get("Access-Control-Allow-Origin"));
        return static_cast<unsigned>(response->statusLine().statusCode());
    }

    /// Names the source on the document's own thread, the way the kit's slide link list does,
    /// once the view has its token and the document is up.
    void maybeNameSource()
    {
        if (_phase != Phase::WaitToken || _oneTimeToken.empty() || !_documentLoaded)
            return;

        std::shared_ptr<DocumentBroker> docBroker;
        {
            std::lock_guard<std::mutex> lock(_brokerMutex);
            docBroker = _docBroker.lock();
        }
        LOK_ASSERT_MESSAGE("The document has no broker to name a source on", docBroker);

        TRANSITION_STATE(_phase, Phase::WaitMissing);
        docBroker->addCallback(
            [docBroker]
            { docBroker->setRemoteDocumentNamedSources({ std::string(SourceName) }); });
    }

public:
    UnitLinkPostPersistentLink()
        : WopiTestServer("UnitLinkPostPersistentLink")
        , _phase(Phase::Load)
    {
    }

    ~UnitLinkPostPersistentLink()
    {
        if (_postThread.joinable())
            _postThread.join();
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
    }

    void onDocBrokerAddSession(const std::string&,
                               const std::shared_ptr<ClientSession>& session) override
    {
        std::lock_guard<std::mutex> lock(_brokerMutex);
        _docBroker = session->getDocumentBroker();
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        _documentLoaded = true;
        maybeNameSource();
        return true;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (message.starts_with("linktoken:"))
        {
            TST_LOG("Got: [" << message << ']');
            // Keep the first token; a fresh one arrives after the accepted POST.
            if (_oneTimeToken.empty())
            {
                _oneTimeToken = std::string(message.substr(message.find(' ') + 1));
                maybeNameSource();
            }

            return false;
        }

        if (!message.starts_with("remotelinks:"))
            return false;

        TST_LOG("Got: [" << message << ']');

        const std::string linkField = "\"persistentLink\":\"" + std::string(SourceName) + '"';
        const bool missing = message.find("\"state\":\"missing\"") != std::string_view::npos;

        if (_phase == Phase::WaitMissing)
        {
            if (!missing)
                return false;

            // A source no remote link stands for is reported under its name alone.
            LOK_ASSERT_MESSAGE("A missing source must carry its name as the persistent link",
                               message.find(linkField) != std::string_view::npos);

            TRANSITION_STATE(_phase, Phase::Posting);
            _postThread = std::thread(
                [this, oneTimeToken = _oneTimeToken]
                {
                    TRANSITION_STATE(_phase, Phase::WaitBound);
                    LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK),
                                     postLink(oneTimeToken));
                });
            return false;
        }

        if (_phase == Phase::WaitBound)
        {
            // The registered link is recorded before this view's token is, so the list may
            // arrive once more before the view holds access to it.
            if (message.find("\"state\":\"available\"") == std::string_view::npos)
                return false;

            LOK_ASSERT_MESSAGE("The registered link must stand for the named source",
                               message.find(linkField) != std::string_view::npos);
            LOK_ASSERT_MESSAGE("The registered link keeps the name the integrator gave it",
                               message.find("\"name\":\"Quarter.odp\"") != std::string_view::npos);
            LOK_ASSERT_MESSAGE("A source a remote link stands for is no longer missing",
                               !missing);

            TRANSITION_STATE(_phase, Phase::Done);
            passTest("A POST naming a PersistentLink bound the registered link to it");
        }

        return false;
    }

    void invokeWSDTest() override
    {
        if (_phase == Phase::Load)
        {
            TRANSITION_STATE(_phase, Phase::WaitToken);

            initWebsocket("/wopi/files/1?access_token=anything");
            WSD_CMD("load url=" + getWopiSrc());
        }
    }
};

/// What the fake link access endpoint was asked in one request.
struct LinkAccessRequest
{
    /// The path the request went to.
    std::string path;
    /// The access_token query parameter, empty when the URL carried none.
    std::string accessToken;
    /// The Authorization header, empty when the request carried none.
    std::string authorization;
    /// Whether the request carried the WOPI proof header.
    bool hasProofHeader = false;
    /// The PersistentLink of the body.
    std::string persistentLink;
    /// The PersistentLinks of the body, in order.
    std::vector<std::string> persistentLinks;
    /// The Kind of the body.
    std::string kind;
};

/// A fake WOPI host that lists no remote links and answers link access requests instead,
/// recording what it was asked. The document (file 1) names one source, which the storage
/// may resolve to a second document (file 2).
class LinkAccessTestServer : public WopiTestServer
{
protected:
    /// The source document the pages name, as the user knows it.
    static constexpr auto SourceName = "Q3 #1 100%.odp";
    static constexpr auto LinkAccessSuffix = "/linkaccess";
    /// The entry every request on load ends with, asking for the storage's own links.
    static constexpr auto Defaults = RemoteLink::DefaultsPersistentLink;

    std::mutex _requestsMutex;
    std::vector<LinkAccessRequest> _requests;

    std::mutex _brokerMutex;
    std::weak_ptr<DocumentBroker> _docBroker;

    /// The last-modified time the storage reports for the documents, which its answers name.
    const std::string _sourceModifiedTime;

    explicit LinkAccessTestServer(const std::string& name)
        : WopiTestServer(name)
        , _sourceModifiedTime(Util::getIso8601FracformatTime(getFileLastModifiedTime()))
    {
    }

    std::string remoteWopiSrc() const
    {
        return getWopiHostURI() + "/wopi/files/2";
    }

    /// The fields that name the given document for the given source, readable with the given
    /// token, the way one answer or one entry of a Links array carries them.
    std::string linkFields(const std::string& persistentLink, const std::string& wopiSrc,
                           const std::string& accessToken) const
    {
        return "\"WOPISrc\":\"" + wopiSrc + "\",\"AccessToken\":\"" + accessToken +
               "\",\"BaseFileName\":\"Quarter.odp\","
               "\"LastModifiedTime\":\"" + _sourceModifiedTime + "\",\"PersistentLink\":\"" +
               persistentLink + '"';
    }

    /// The 200 answer naming file 2 for the source, readable with the given token.
    std::string linkBody(const std::string& accessToken) const
    {
        return '{' + linkFields(SourceName, remoteWopiSrc(), accessToken) + '}';
    }

    /// The answer to one request: the status and the body.
    virtual std::pair<http::StatusCode, std::string>
    answerLinkAccess(const LinkAccessRequest& request) = 0;

    /// Whether a request asks for the storage's own links alone, the way a request left over
    /// for a storage that answers one source at a time does.
    static bool asksDefaultsAlone(const LinkAccessRequest& request)
    {
        return request.persistentLink == Defaults;
    }

    std::vector<LinkAccessRequest> requests()
    {
        std::lock_guard<std::mutex> lock(_requestsMutex);
        return _requests;
    }

    std::size_t requestCount()
    {
        std::lock_guard<std::mutex> lock(_requestsMutex);
        return _requests.size();
    }

    std::shared_ptr<DocumentBroker> docBroker()
    {
        std::lock_guard<std::mutex> lock(_brokerMutex);
        return _docBroker.lock();
    }

    /// Names the sources on the document's own thread, the way the kit's slide link list does.
    void nameSources(std::vector<std::string> names)
    {
        const std::shared_ptr<DocumentBroker> broker = docBroker();
        LOK_ASSERT_MESSAGE("The document has no broker to name a source on", broker);
        broker->addCallback([broker, names = std::move(names)]() mutable
                            { broker->setRemoteDocumentNamedSources(std::move(names)); });
    }

    /// The document's state dump, taken on its own thread.
    std::string dumpBrokerState()
    {
        const std::shared_ptr<DocumentBroker> broker = docBroker();
        LOK_ASSERT_MESSAGE("The document has no broker to dump", broker);

        auto promise = std::make_shared<std::promise<std::string>>();
        std::future<std::string> future = promise->get_future();
        broker->addCallback(
            [broker, promise]
            {
                std::ostringstream oss;
                broker->dumpState(oss);
                promise->set_value(oss.str());
            });
        LOK_ASSERT_MESSAGE("The document did not dump its state in time",
                           future.wait_for(std::chrono::seconds(10)) == std::future_status::ready);
        return future.get();
    }

    /// Waits until the state dump reports the given text, or gives up after a while.
    bool waitForBrokerState(const std::string& text)
    {
        for (int i = 0; i < 100; ++i)
        {
            if (dumpBrokerState().find(text) != std::string::npos)
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        return false;
    }

    /// Waits until the endpoint has seen at least the given number of requests.
    bool waitForRequests(std::size_t count)
    {
        for (int i = 0; i < 100; ++i)
        {
            if (requestCount() >= count)
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        return false;
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
    }

    void configCheckFileInfo(const Poco::Net::HTTPRequest& request,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        // The storage knows no links between its files: it lists none, and answers for a
        // source the document stores instead.
        if (Poco::URI(request.getURI()).getPath().ends_with("/1"))
            fileInfo->set("SupportsLinkAccess", true);
    }

    void onDocBrokerAddSession(const std::string&,
                               const std::shared_ptr<ClientSession>& session) override
    {
        std::lock_guard<std::mutex> lock(_brokerMutex);
        _docBroker = session->getDocumentBroker();
    }

    bool handleHttpPostRequest(const Poco::Net::HTTPRequest& request, std::istream& message,
                               const std::shared_ptr<StreamSocket>& socket) override
    {
        const Poco::URI uriReq(request.getURI());
        if (!uriReq.getPath().ends_with(LinkAccessSuffix))
            return WopiTestServer::handleHttpPostRequest(request, message, socket);

        LinkAccessRequest record;
        record.path = uriReq.getPath();
        for (const auto& param : uriReq.getQueryParameters())
        {
            if (param.first == "access_token")
                record.accessToken = param.second;
        }
        record.authorization = request.get("Authorization", std::string());
        record.hasProofHeader = request.has("X-WOPI-Proof");

        const std::string body(std::istreambuf_iterator<char>(message), {});
        Poco::JSON::Object::Ptr object;
        if (JsonUtil::parseJSON(body, object))
        {
            JsonUtil::findJSONValue(object, "PersistentLink", record.persistentLink);
            JsonUtil::findJSONValue(object, "Kind", record.kind);
            if (const auto links = object->getArray("PersistentLinks"))
            {
                for (std::size_t i = 0; i < links->size(); ++i)
                    record.persistentLinks.push_back(JsonUtil::getElement<std::string>(links, i));
            }
        }

        TST_LOG("Link access request for ["
                << record.persistentLink << "] and " << record.persistentLinks.size()
                << " sources with token [" << record.accessToken << ']');
        {
            std::lock_guard<std::mutex> lock(_requestsMutex);
            _requests.push_back(record);
        }

        const std::pair<http::StatusCode, std::string> answer = answerLinkAccess(record);
        http::Response response(answer.first);
        if (!answer.second.empty())
            response.setBody(answer.second, "application/json");
        socket->sendAndShutdown(response);
        return true;
    }

    /// Checks one request for what every link access request must be: sent next to the file,
    /// authorized like any WOPI request of the view, for the given sources, the first of them
    /// named on its own too. On load the request ends with the entry for the storage's own
    /// links.
    void assertRequest(const LinkAccessRequest& request, const std::string& accessToken,
                       const std::vector<std::string>& persistentLinks = { SourceName, Defaults })
    {
        LOK_ASSERT_EQUAL(std::string("/wopi/files/1") + LinkAccessSuffix, request.path);
        LOK_ASSERT_EQUAL(accessToken, request.accessToken);
        LOK_ASSERT_EQUAL("Bearer " + accessToken, request.authorization);
        // The request says what it names its files by, as the sections of a text document name
        // them by paths relative to it.
        LOK_ASSERT_EQUAL(std::string("persistent"), request.kind);
        LOK_ASSERT_EQUAL(persistentLinks.front(), request.persistentLink);
        LOK_ASSERT_EQUAL(persistentLinks.size(), request.persistentLinks.size());
        for (std::size_t i = 0; i < persistentLinks.size() && i < request.persistentLinks.size();
             ++i)
            LOK_ASSERT_EQUAL(persistentLinks[i], request.persistentLinks[i]);
    }
};

/// A storage that lists no remote links resolves a source the document names: the server
/// asks the storage with the view's own token, records the answer as a remote link standing
/// for that source, and the view reads the source through it.
class UnitLinkAccessResolve : public LinkAccessTestServer
{
    STATE_ENUM(Phase, Load, WaitLoad, WaitResolved, WaitConnected, Done) _phase;

    std::pair<http::StatusCode, std::string>
    answerLinkAccess(const LinkAccessRequest& request) override
    {
        // A storage that answers one source at a time, with no links of its own to add.
        if (asksDefaultsAlone(request))
            return { http::StatusCode::NotFound, std::string() };
        return { http::StatusCode::OK, linkBody("remotetoken") };
    }

public:
    UnitLinkAccessResolve()
        : LinkAccessTestServer("UnitLinkAccessResolve")
        , _phase(Phase::Load)
    {
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        if (_phase == Phase::WaitLoad)
        {
            TRANSITION_STATE(_phase, Phase::WaitResolved);
            nameSources({ std::string(SourceName) });
        }

        return true;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (message.starts_with("remotelinks:"))
        {
            TST_LOG("Got: [" << message << ']');

            if (_phase != Phase::WaitResolved ||
                message.find("\"state\":\"available\"") == std::string_view::npos)
                return false;

            const std::string linkField =
                "\"persistentLink\":\"" + std::string(SourceName) + '"';
            LOK_ASSERT_MESSAGE("The resolved link must stand for the named source",
                               message.find(linkField) != std::string_view::npos);
            LOK_ASSERT_MESSAGE("The resolved link keeps the name the storage gave it",
                               message.find("\"name\":\"Quarter.odp\"") != std::string_view::npos);
            LOK_ASSERT_MESSAGE("A source a remote link stands for is no longer missing",
                               message.find("\"state\":\"missing\"") == std::string_view::npos);

            // The request left over for the storage's own links may still be in flight.
            const std::vector<LinkAccessRequest> asked = requests();
            LOK_ASSERT_MESSAGE("The endpoint must have been asked", !asked.empty());
            assertRequest(asked[0], "anything");

            // The token the storage answered with serves this view's subscription.
            TRANSITION_STATE(_phase, Phase::WaitConnected);
            WSD_CMD("remotedocsubscribe source=" + Uri::encode(SourceName));
            return false;
        }

        return false;
    }

    void onDocBrokerRemoteDocumentEvent(const std::string& /*docKey*/,
                                        const std::string& message) override
    {
        TST_LOG("Got: [" << message << ']');

        if (message.find("event=connected") != std::string::npos)
        {
            if (_phase == Phase::WaitConnected)
            {
                TRANSITION_STATE(_phase, Phase::Done);
                passTest("The storage resolved the source the document names");
            }
        }
        else if (message.find("event=error") != std::string::npos)
        {
            failTest("Unexpected remote document error: " + std::string(message));
        }
    }

    void invokeWSDTest() override
    {
        if (_phase == Phase::Load)
        {
            TRANSITION_STATE(_phase, Phase::WaitLoad);

            initWebsocket("/wopi/files/1?access_token=anything");
            WSD_CMD("load url=" + getWopiSrc());
        }
    }
};

/// The storage knows no document for the source the document names: the source stays
/// missing, the question is asked once when the view finds the source, and editing asks
/// nothing more. Only the user asks again.
class UnitLinkAccessNotFound : public LinkAccessTestServer
{
    STATE_ENUM(Phase, Load, WaitLoad, Checking, Done) _phase;

    /// A second source the document comes to name.
    static constexpr auto OtherSourceName = "Q4 outlook.odp";

    /// The two sources as a client spells them in a command.
    static constexpr auto EncodedSourceName = "Q3%20%231%20100%25.odp";
    static constexpr auto EncodedOtherSourceName = "Q4%20outlook.odp";

    std::thread _checkThread;

    std::pair<http::StatusCode, std::string>
    answerLinkAccess(const LinkAccessRequest&) override
    {
        return { http::StatusCode::NotFound, std::string() };
    }

    /// How many requests named the given source.
    std::size_t countRequestsFor(const std::string& source)
    {
        const std::vector<LinkAccessRequest> asked = requests();
        return std::count_if(asked.begin(), asked.end(),
                             [&source](const LinkAccessRequest& request)
                             { return request.persistentLink == source; });
    }

public:
    UnitLinkAccessNotFound()
        : LinkAccessTestServer("UnitLinkAccessNotFound")
        , _phase(Phase::Load)
    {
    }

    ~UnitLinkAccessNotFound()
    {
        if (_checkThread.joinable())
            _checkThread.join();
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        if (_phase != Phase::WaitLoad)
            return true;

        TRANSITION_STATE(_phase, Phase::Checking);
        _checkThread = std::thread(
            [this]
            {
                nameSources({ std::string(SourceName) });

                // The storage says it knows no such document. It answers one source at a
                // time, so the storage's own links are asked for in a request of their own.
                LOK_ASSERT_MESSAGE("The endpoint must be asked for the source", waitForRequests(2));
                LOK_ASSERT_MESSAGE("The answer must be recorded as not found",
                                   waitForBrokerState("access: notfound"));
                const std::vector<LinkAccessRequest> asked = requests();
                LOK_ASSERT_EQUAL(static_cast<std::size_t>(2), asked.size());
                assertRequest(asked[0], "anything");
                assertRequest(asked[1], "anything", { Defaults });
                LOK_ASSERT_MESSAGE("Nothing is recorded for the storage's own links",
                                   dumpBrokerState().find(std::string("persistent link ") +
                                                          Defaults) == std::string::npos);

                // The same list again asks nothing more.
                nameSources({ std::string(SourceName) });
                LOK_ASSERT_MESSAGE("The endpoint must not be asked again for the same list",
                                   waitForBrokerState("sources the document names: 1") &&
                                       requestCount() == 2);

                // Editing names a source of its own. Neither it nor the source the storage
                // knew nothing of is asked for: the view asked when it found its sources.
                nameSources({ std::string(SourceName), std::string(OtherSourceName) });
                LOK_ASSERT_MESSAGE("A changed list must ask nothing",
                                   waitForBrokerState("sources the document names: 2") &&
                                       requestCount() == 2);

                // The user has the source the storage knew nothing of looked for again, and
                // that one alone is asked for.
                WSD_CMD(std::string("remotelinkresolve source=") + EncodedSourceName);
                LOK_ASSERT_MESSAGE("The user's request must ask the endpoint once more",
                                   waitForRequests(3));
                LOK_ASSERT_EQUAL(static_cast<std::size_t>(2), countRequestsFor(SourceName));
                LOK_ASSERT_EQUAL(static_cast<std::size_t>(0), countRequestsFor(OtherSourceName));
                assertRequest(requests()[2], "anything", { SourceName });

                // A source the document does not name is asked for by nobody, which the
                // request for one it does name, sent behind it, shows.
                WSD_CMD(std::string("remotelinkresolve source=Nothing.odp"));
                WSD_CMD(std::string("remotelinkresolve source=") + EncodedOtherSourceName);
                LOK_ASSERT_MESSAGE("The source the document names must be asked for",
                                   waitForRequests(4));
                LOK_ASSERT_MESSAGE("The answers must be recorded as not found",
                                   waitForBrokerState(std::string("persistent link ") +
                                                      OtherSourceName + " access: notfound"));
                LOK_ASSERT_EQUAL(static_cast<std::size_t>(4), requestCount());
                LOK_ASSERT_EQUAL(static_cast<std::size_t>(0), countRequestsFor("Nothing.odp"));

                TRANSITION_STATE(_phase, Phase::Done);
                passTest("A source the storage knows nothing of is asked for when the user asks");
            });

        return true;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (!message.starts_with("remotelinks:"))
            return false;

        TST_LOG("Got: [" << message << ']');

        // Nothing stands for the source, so it is reported missing whenever it is reported.
        LOK_ASSERT_MESSAGE("A source the storage knows nothing of stays missing",
                           message.find("\"state\":\"missing\"") != std::string_view::npos);
        LOK_ASSERT_MESSAGE("Nothing stands for the source, so the list holds no address",
                           message.find("\"state\":\"available\"") == std::string_view::npos);
        return false;
    }

    void invokeWSDTest() override
    {
        if (_phase == Phase::Load)
        {
            TRANSITION_STATE(_phase, Phase::WaitLoad);

            initWebsocket("/wopi/files/1?access_token=anything");
            WSD_CMD("load url=" + getWopiSrc());
        }
    }
};

/// The first view of a document adds a source over POST /cool/links that the document does not
/// name, and a second view joins. The second view asks the storage for the source with its own
/// token, and is listed the source only once it can read it.
class LinkAccessListedSourceTestServer : public LinkAccessTestServer
{
protected:
    STATE_ENUM(Phase, Load, WaitLoad, Checking, WaitConnected, Done) _phase;

    std::thread _checkThread;

    /// The second view of the same document.
    std::unique_ptr<UnitWebSocket> _secondWs;

    /// Whether the storage lets the user of the second view read the source.
    virtual bool secondUserMayRead() const = 0;

    /// Whether the second view is open before the first view adds the source, rather than
    /// joining after.
    virtual bool secondViewOpensFirst() const { return false; }

    /// Checks what the second view came to, once the storage's answer to it is recorded.
    virtual void checkSecondView() = 0;

    std::pair<http::StatusCode, std::string>
    answerLinkAccess(const LinkAccessRequest& request) override
    {
        // A storage that answers one source at a time, with no links of its own to add.
        if (asksDefaultsAlone(request))
            return { http::StatusCode::NotFound, std::string() };
        if (!secondUserMayRead())
            return { http::StatusCode::Forbidden, std::string() };
        return { http::StatusCode::OK, linkBody("remote-" + request.accessToken) };
    }

    explicit LinkAccessListedSourceTestServer(const std::string& name)
        : LinkAccessTestServer(name)
        , _phase(Phase::Load)
    {
    }

    ~LinkAccessListedSourceTestServer()
    {
        if (_checkThread.joinable())
            _checkThread.join();
    }

    /// The user of the first view adds a source, which the document does not name.
    void addSource() { addSource(remoteWopiSrc()); }

    /// The user of the first view adds the source as the document of the given WOPISrc.
    void addSource(const std::string& wopiSrc)
    {
        auto registered = std::make_shared<std::promise<unsigned>>();
        std::future<unsigned> status = registered->get_future();
        registerRemoteLink(
            socketPoll(), getWopiHostURI() + "/wopi/files/1", "firsttoken", wopiSrc,
            "remotetoken", [registered](unsigned answer) { registered->set_value(answer); },
            std::string(), SourceName);
        LOK_ASSERT_MESSAGE("The source was not added in time",
                           status.wait_for(std::chrono::seconds(10)) ==
                               std::future_status::ready);
        LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK), status.get());
    }

    /// Opens a second view of the document, which holds no token for the source.
    void openSecondView()
    {
        const std::string secondWopiSrc =
            Uri::encode(getWopiHostURI() + "/wopi/files/1?access_token=secondtoken");
        TST_LOG("Connecting a second view: " << secondWopiSrc);
        _secondWs = std::make_unique<UnitWebSocket>(
            socketPoll(), "/cool/" + secondWopiSrc + "/ws", getTestname());
        helpers::sendTextFrame(_secondWs->getWebSocket(), "load url=" + secondWopiSrc,
                               getTestname());
    }

    /// Waits until the second view can read the source, then subscribes it to the source. The
    /// test passes once the subscription is connected.
    void readSourceInSecondView()
    {
        LOK_ASSERT_MESSAGE("The answer must be recorded as resolved",
                           waitForBrokerState(std::string("persistent link ") + SourceName +
                                              " access: resolved"));

        TRANSITION_STATE(_phase, Phase::WaitConnected);
        helpers::sendTextFrame(_secondWs->getWebSocket(),
                               "remotedocsubscribe source=" + Uri::encode(SourceName),
                               getTestname());
    }

public:
    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        if (_phase != Phase::WaitLoad)
            return true;

        TRANSITION_STATE(_phase, Phase::Checking);
        _checkThread = std::thread(
            [this]
            {
                // The document names no source, so the first view asks for the storage's own
                // links alone.
                nameSources({});
                LOK_ASSERT_MESSAGE("The first view must ask for the storage's own links",
                                   waitForRequests(1));

                if (secondViewOpensFirst())
                {
                    // The second view asks for the storage's own links alone, and then for the
                    // source once the first view adds it.
                    openSecondView();
                    LOK_ASSERT_MESSAGE("The second view must ask for the storage's own links",
                                       waitForRequests(2));
                    addSource();
                    LOK_ASSERT_MESSAGE("The second view must ask for the source",
                                       waitForRequests(3));
                    const std::vector<LinkAccessRequest> asked = requests();
                    assertRequest(asked[0], "firsttoken", { Defaults });
                    assertRequest(asked[1], "secondtoken", { Defaults });
                    assertRequest(asked[2], "secondtoken", { SourceName });
                }
                else
                {
                    // The second view asks for the source with the storage's own links when it
                    // joins.
                    addSource();
                    openSecondView();
                    LOK_ASSERT_MESSAGE("The second view must ask for the source",
                                       waitForRequests(3));
                    const std::vector<LinkAccessRequest> asked = requests();
                    assertRequest(asked[0], "firsttoken", { Defaults });
                    assertRequest(asked[1], "secondtoken");
                    assertRequest(asked[2], "secondtoken", { Defaults });
                }

                checkSecondView();
            });

        return true;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (!message.starts_with("remotelinks:"))
            return false;

        TST_LOG("Got: [" << message << ']');

        // The first view reads the source, and the second view is listed it only once it can
        // read it too.
        LOK_ASSERT_MESSAGE("A view that cannot read the source must not be listed it",
                           message.find("\"state\":\"noaccess\"") == std::string_view::npos);
        return false;
    }

    std::unique_ptr<http::Response>
    assertCheckFileInfoRequest(const Poco::Net::HTTPRequest& request) override
    {
        // Only the second view subscribes, with the token the storage issued to it.
        if (Poco::URI(request.getURI()).getPath().ends_with("/2"))
        {
            LOK_ASSERT_MESSAGE("The source must be read with the second view's own token",
                               request.getURI().find("access_token=remote-secondtoken") !=
                                   std::string::npos);
        }

        return nullptr;
    }

    void onDocBrokerRemoteDocumentEvent(const std::string& /*docKey*/,
                                        const std::string& message) override
    {
        TST_LOG("Got: [" << message << ']');

        if (message.find("event=error") != std::string::npos)
            failTest("Unexpected remote document error: " + std::string(message));
        else if (message.find("event=connected") != std::string::npos &&
                 _phase == Phase::WaitConnected)
        {
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("The second view reads a source another view added with its own token");
        }
    }

    void invokeWSDTest() override
    {
        if (_phase == Phase::Load)
        {
            TRANSITION_STATE(_phase, Phase::WaitLoad);

            initWebsocket("/wopi/files/1?access_token=firsttoken");
            WSD_CMD("load url=" + getWopiSrc());
        }
    }
};

/// The storage lets the user of the second view read the source the first view added, and the
/// second view reads it with the token the storage gave it.
class UnitLinkAccessListedSource : public LinkAccessListedSourceTestServer
{
    bool secondUserMayRead() const override { return true; }

    void checkSecondView() override { readSourceInSecondView(); }

public:
    UnitLinkAccessListedSource()
        : LinkAccessListedSourceTestServer("UnitLinkAccessListedSource")
    {
    }
};

/// The second view is already open when the first view adds the source. The second view asks
/// the storage for the source then, and reads it with the token the storage gave it.
class UnitLinkAccessListedSourceOpenView : public LinkAccessListedSourceTestServer
{
    bool secondUserMayRead() const override { return true; }

    bool secondViewOpensFirst() const override { return true; }

    void checkSecondView() override { readSourceInSecondView(); }

public:
    UnitLinkAccessListedSourceOpenView()
        : LinkAccessListedSourceTestServer("UnitLinkAccessListedSourceOpenView")
    {
    }
};

/// The storage does not let the user of the second view read the source the first view added,
/// and the second view is never listed the source.
class UnitLinkAccessListedSourceDenied : public LinkAccessListedSourceTestServer
{
    bool secondUserMayRead() const override { return false; }

    void checkSecondView() override
    {
        LOK_ASSERT_MESSAGE("The answer must be recorded as denied",
                           waitForBrokerState(std::string("persistent link ") + SourceName +
                                              " access: denied"));

        TRANSITION_STATE(_phase, Phase::Done);
        passTest("A second view that may not read a source another view added is not listed it");
    }

public:
    UnitLinkAccessListedSourceDenied()
        : LinkAccessListedSourceTestServer("UnitLinkAccessListedSourceDenied")
    {
    }
};

/// Asking the storage for the source the first view added fails the first time for the second
/// view. The user of the second view has the source looked for again, and the second view then
/// reads it with the token the storage gave it.
class UnitLinkAccessListedSourceRetry : public LinkAccessListedSourceTestServer
{
    /// Whether the storage already failed the second view's question for the source.
    std::atomic<bool> _failedOnce = false;

    bool secondUserMayRead() const override { return true; }

    std::pair<http::StatusCode, std::string>
    answerLinkAccess(const LinkAccessRequest& request) override
    {
        if (request.persistentLink == SourceName && !_failedOnce.exchange(true))
            return { http::StatusCode::InternalServerError, std::string() };
        return LinkAccessListedSourceTestServer::answerLinkAccess(request);
    }

    void checkSecondView() override
    {
        LOK_ASSERT_MESSAGE("The answer must be recorded as failed",
                           waitForBrokerState(std::string("persistent link ") + SourceName +
                                              " access: failed"));

        helpers::sendTextFrame(_secondWs->getWebSocket(),
                               "remotelinkresolve source=" + Uri::encode(SourceName),
                               getTestname());
        LOK_ASSERT_MESSAGE("The user's request must ask the storage once more",
                           waitForRequests(4));
        assertRequest(requests()[3], "secondtoken", { SourceName });

        readSourceInSecondView();
    }

public:
    UnitLinkAccessListedSourceRetry()
        : LinkAccessListedSourceTestServer("UnitLinkAccessListedSourceRetry")
    {
    }
};

/// The storage of the second view names another document for the source the first view added.
/// The answer is not taken, so the source stays the document the first view added.
class UnitLinkAccessListedSourceOtherDocument : public LinkAccessListedSourceTestServer
{
    bool secondUserMayRead() const override { return true; }

    std::pair<http::StatusCode, std::string>
    answerLinkAccess(const LinkAccessRequest& request) override
    {
        if (request.persistentLink != SourceName)
            return LinkAccessListedSourceTestServer::answerLinkAccess(request);
        return { http::StatusCode::OK,
                 '{' +
                     linkFields(SourceName, getWopiHostURI() + "/wopi/files/3",
                                "remote-" + request.accessToken) +
                     '}' };
    }

    void checkSecondView() override
    {
        LOK_ASSERT_MESSAGE("The answer must be recorded as failed",
                           waitForBrokerState(std::string("persistent link ") + SourceName +
                                              " access: failed"));

        const std::string state = dumpBrokerState();
        LOK_ASSERT_MESSAGE("The document the second view's storage named must not be listed",
                           state.find("%2Ffiles%2F3") == std::string::npos);
        LOK_ASSERT_MESSAGE("The source must still be the document the first view added",
                           state.find(std::string("persistent link: ") + SourceName) !=
                               std::string::npos);

        TRANSITION_STATE(_phase, Phase::Done);
        passTest("An answer naming another document leaves the listed source as it is");
    }

public:
    UnitLinkAccessListedSourceOtherDocument()
        : LinkAccessListedSourceTestServer("UnitLinkAccessListedSourceOtherDocument")
    {
    }
};

/// The second view reads the source the first view added. The first view then adds the source
/// again as another document, and the second view asks its storage for the source once more.
class UnitLinkAccessListedSourceMoved : public LinkAccessListedSourceTestServer
{
    /// The document the source stands for now.
    std::string movedWopiSrc() const { return getWopiHostURI() + "/wopi/files/3"; }

    /// Whether the first view added the source again as the other document.
    std::atomic<bool> _moved = false;

    bool secondUserMayRead() const override { return true; }

    std::pair<http::StatusCode, std::string>
    answerLinkAccess(const LinkAccessRequest& request) override
    {
        if (request.persistentLink != SourceName)
            return LinkAccessListedSourceTestServer::answerLinkAccess(request);
        return { http::StatusCode::OK,
                 '{' +
                     linkFields(SourceName, _moved ? movedWopiSrc() : remoteWopiSrc(),
                                "remote-" + request.accessToken) +
                     '}' };
    }

    /// How many views hold a token for both documents.
    std::size_t viewsWithTwoTokens()
    {
        const std::string state = dumpBrokerState();
        std::size_t count = 0;
        for (std::size_t pos = state.find("tokens: 2"); pos != std::string::npos;
             pos = state.find("tokens: 2", pos + 1))
            ++count;
        return count;
    }

    void checkSecondView() override
    {
        LOK_ASSERT_MESSAGE("The answer must be recorded as resolved",
                           waitForBrokerState(std::string("persistent link ") + SourceName +
                                              " access: resolved"));

        _moved = true;
        addSource(movedWopiSrc());
        LOK_ASSERT_MESSAGE("The second view must ask for the moved source", waitForRequests(4));
        assertRequest(requests()[3], "secondtoken", { SourceName });

        // The first view was given a token for the other document when it added it, and the
        // second view is given one by its storage.
        bool bothHoldTokens = false;
        for (int i = 0; i < 100 && !bothHoldTokens; ++i)
        {
            bothHoldTokens = viewsWithTwoTokens() == 2;
            if (!bothHoldTokens)
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        LOK_ASSERT_MESSAGE("The second view must hold a token for the moved source",
                           bothHoldTokens);

        TRANSITION_STATE(_phase, Phase::Done);
        passTest("A view asks again for a source that moved to another document");
    }

public:
    UnitLinkAccessListedSourceMoved()
        : LinkAccessListedSourceTestServer("UnitLinkAccessListedSourceMoved")
    {
    }
};

/// Two views of one document each resolve the source the document names on their own: each
/// request carries that view's own token, and the answer's token serves that view alone. The
/// name and the time of the source reach a view once it holds a token for it; before that, the
/// second view knows the source by its persistent link alone.
class UnitLinkAccessPerView : public LinkAccessTestServer
{
    STATE_ENUM(Phase, Load, WaitFirstLoad, WaitFirstResolved, WaitSecondResolved,
               WaitConnected, Done)
    _phase;

    /// The second view of the same document.
    std::unique_ptr<UnitWebSocket> _secondWs;

    /// Whether the second view was listed the source without a token for it.
    bool _sawNoAccess = false;

    std::pair<http::StatusCode, std::string>
    answerLinkAccess(const LinkAccessRequest& request) override
    {
        // A storage that answers one source at a time, with no links of its own to add.
        if (asksDefaultsAlone(request))
            return { http::StatusCode::NotFound, std::string() };
        // Each view is given a token of its own for the source.
        return { http::StatusCode::OK, linkBody("remote-" + request.accessToken) };
    }

public:
    UnitLinkAccessPerView()
        : LinkAccessTestServer("UnitLinkAccessPerView")
        , _phase(Phase::Load)
    {
    }

    std::unique_ptr<http::Response>
    assertCheckFileInfoRequest(const Poco::Net::HTTPRequest& request) override
    {
        // The second view reads the source with the token the storage issued to it.
        if (Poco::URI(request.getURI()).getPath().ends_with("/2"))
        {
            LOK_ASSERT_MESSAGE("The source must be read with the second view's own token",
                               request.getURI().find("access_token=remote-secondtoken") !=
                                   std::string::npos);
        }

        return nullptr;
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        if (_phase == Phase::WaitFirstLoad)
        {
            TRANSITION_STATE(_phase, Phase::WaitFirstResolved);
            nameSources({ std::string(SourceName) });
        }

        return true;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (message.starts_with("remotelinks:"))
        {
            TST_LOG("Got: [" << message << ']');

            // Only the second view is ever without a token for a source the first view
            // resolved, so a list with the source in the noaccess state is its own. The
            // name and the time the first view's storage gave the source stay out of it.
            if (message.find("\"state\":\"noaccess\"") != std::string_view::npos)
            {
                LOK_ASSERT_MESSAGE("A view without a token must not be given the name",
                                   message.find("Quarter.odp") == std::string_view::npos);
                LOK_ASSERT_MESSAGE("A view without a token must not be given the time",
                                   message.find(_sourceModifiedTime) ==
                                       std::string_view::npos);
                LOK_ASSERT_MESSAGE("A view without a token knows the source by its link",
                                   message.find("\"name\":\"" + std::string(SourceName) +
                                                '"') != std::string_view::npos);
                _sawNoAccess = true;
                return false;
            }

            if (message.find("\"state\":\"available\"") == std::string_view::npos)
                return false;

            // A view that holds a token is given the name the storage gave the source.
            LOK_ASSERT_MESSAGE("A view with a token is given the name",
                               message.find("\"name\":\"Quarter.odp\"") !=
                                   std::string_view::npos);

            if (_phase == Phase::WaitFirstResolved)
            {
                // The first view reads the source. The second view joins a document whose
                // sources are already named, and holds no token for this one.
                const std::vector<LinkAccessRequest> asked = requests();
                LOK_ASSERT_MESSAGE("The endpoint must have been asked", !asked.empty());
                assertRequest(asked[0], "firsttoken");

                TRANSITION_STATE(_phase, Phase::WaitSecondResolved);
                const std::string secondWopiSrc = Uri::encode(
                    getWopiHostURI() + "/wopi/files/1?access_token=secondtoken");
                TST_LOG("Connecting a second view: " << secondWopiSrc);
                _secondWs = std::make_unique<UnitWebSocket>(
                    socketPoll(), "/cool/" + secondWopiSrc + "/ws", getTestname());
                helpers::sendTextFrame(_secondWs->getWebSocket(), "load url=" + secondWopiSrc,
                                       getTestname());
                return false;
            }

            if (_phase == Phase::WaitSecondResolved && requestCount() >= 3)
            {
                // The first view's list did not change, so this is the second view's, once
                // its own request was answered. The first view's request for the storage's
                // own links went out before the second view was opened.
                const std::vector<LinkAccessRequest> asked = requests();
                assertRequest(asked[1], "firsttoken", { Defaults });
                assertRequest(asked[2], "secondtoken");

                TRANSITION_STATE(_phase, Phase::WaitConnected);
                helpers::sendTextFrame(_secondWs->getWebSocket(),
                                       "remotedocsubscribe source=" + Uri::encode(SourceName),
                                       getTestname());
            }

            return false;
        }

        return false;
    }

    void onDocBrokerRemoteDocumentEvent(const std::string& /*docKey*/,
                                        const std::string& message) override
    {
        TST_LOG("Got: [" << message << ']');

        if (message.find("event=connected") != std::string::npos)
        {
            if (_phase == Phase::WaitConnected)
            {
                LOK_ASSERT_MESSAGE("The second view must have been listed the source "
                                   "without a token first",
                                   _sawNoAccess);
                TRANSITION_STATE(_phase, Phase::Done);
                passTest("Each view resolved the source with its own token");
            }
        }
        else if (message.find("event=error") != std::string::npos)
        {
            failTest("Unexpected remote document error: " + std::string(message));
        }
    }

    void invokeWSDTest() override
    {
        if (_phase == Phase::Load)
        {
            TRANSITION_STATE(_phase, Phase::WaitFirstLoad);

            initWebsocket("/wopi/files/1?access_token=firsttoken");
            WSD_CMD("load url=" + getWopiSrc());
        }
    }
};

/// The document names three sources and the storage answers for all of them in one request:
/// one it resolves, one it knows no document for and one this user may not read. Each answer
/// is recorded for its own source, and the resolved one is read through.
class UnitLinkAccessBatch : public LinkAccessTestServer
{
    STATE_ENUM(Phase, Load, WaitLoad, Checking, WaitConnected, Done) _phase;

    static constexpr auto NotFoundSourceName = "Q4 outlook.odp";
    static constexpr auto DeniedSourceName = "Board only.odp";

    std::thread _checkThread;

    std::pair<http::StatusCode, std::string> answerLinkAccess(const LinkAccessRequest&) override
    {
        return { http::StatusCode::OK,
                 "{\"Links\":[{" + linkFields(SourceName, remoteWopiSrc(), "remotetoken") +
                     "},{\"PersistentLink\":\"" + std::string(NotFoundSourceName) +
                     "\",\"Status\":404},{\"PersistentLink\":\"" + std::string(DeniedSourceName) +
                     "\",\"Status\":403}]}" };
    }

public:
    UnitLinkAccessBatch()
        : LinkAccessTestServer("UnitLinkAccessBatch")
        , _phase(Phase::Load)
    {
    }

    ~UnitLinkAccessBatch()
    {
        if (_checkThread.joinable())
            _checkThread.join();
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        if (_phase != Phase::WaitLoad)
            return true;

        TRANSITION_STATE(_phase, Phase::Checking);
        _checkThread = std::thread(
            [this]
            {
                nameSources({ std::string(SourceName), std::string(NotFoundSourceName),
                              std::string(DeniedSourceName) });

                // The three sources go to the storage in one request.
                LOK_ASSERT_MESSAGE("The endpoint must be asked for the sources",
                                   waitForRequests(1));
                const std::vector<LinkAccessRequest> asked = requests();
                LOK_ASSERT_EQUAL(static_cast<std::size_t>(1), asked.size());
                assertRequest(asked[0], "anything",
                              { SourceName, NotFoundSourceName, DeniedSourceName, Defaults });

                // Each entry of the answer is recorded for its own source.
                LOK_ASSERT_MESSAGE("The resolved source must be recorded",
                                   waitForBrokerState(std::string("persistent link ") + SourceName +
                                                      " access: resolved"));
                LOK_ASSERT_MESSAGE("The source the storage knows nothing of must be recorded",
                                   waitForBrokerState(std::string("persistent link ") +
                                                      NotFoundSourceName + " access: notfound"));
                LOK_ASSERT_MESSAGE("The denied source must be recorded",
                                   waitForBrokerState(std::string("persistent link ") +
                                                      DeniedSourceName + " access: denied"));
                LOK_ASSERT_EQUAL(static_cast<std::size_t>(1), requestCount());

                // The token the storage answered with serves this view's subscription.
                TRANSITION_STATE(_phase, Phase::WaitConnected);
                WSD_CMD("remotedocsubscribe source=" + Uri::encode(SourceName));
            });

        return true;
    }

    void onDocBrokerRemoteDocumentEvent(const std::string& /*docKey*/,
                                        const std::string& message) override
    {
        TST_LOG("Got: [" << message << ']');

        if (message.find("event=connected") != std::string::npos)
        {
            if (_phase == Phase::WaitConnected)
            {
                TRANSITION_STATE(_phase, Phase::Done);
                passTest("One request resolved three sources, each to its own answer");
            }
        }
        else if (message.find("event=error") != std::string::npos)
        {
            failTest("Unexpected remote document error: " + std::string(message));
        }
    }

    void invokeWSDTest() override
    {
        if (_phase == Phase::Load)
        {
            TRANSITION_STATE(_phase, Phase::WaitLoad);

            initWebsocket("/wopi/files/1?access_token=anything");
            WSD_CMD("load url=" + getWopiSrc());
        }
    }
};

/// The document names two sources and the storage answers for one source at a time, the one
/// named in PersistentLink, without a Links array. The first answer is taken for the first
/// source, and the second source is asked for again, on its own.
class UnitLinkAccessOneByOne : public LinkAccessTestServer
{
    STATE_ENUM(Phase, Load, WaitLoad, Checking, WaitConnected, Done) _phase;

    static constexpr auto OtherSourceName = "Q4 outlook.odp";

    std::thread _checkThread;

    std::string otherWopiSrc() const { return getWopiHostURI() + "/wopi/files/3"; }

    std::pair<http::StatusCode, std::string>
    answerLinkAccess(const LinkAccessRequest& request) override
    {
        if (asksDefaultsAlone(request))
            return { http::StatusCode::NotFound, std::string() };

        // The answer names a document for the one source in PersistentLink.
        const std::string wopiSrc =
            request.persistentLink == SourceName ? remoteWopiSrc() : otherWopiSrc();
        return { http::StatusCode::OK,
                 '{' + linkFields(request.persistentLink, wopiSrc, "remotetoken") + '}' };
    }

public:
    UnitLinkAccessOneByOne()
        : LinkAccessTestServer("UnitLinkAccessOneByOne")
        , _phase(Phase::Load)
    {
    }

    ~UnitLinkAccessOneByOne()
    {
        if (_checkThread.joinable())
            _checkThread.join();
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        if (_phase != Phase::WaitLoad)
            return true;

        TRANSITION_STATE(_phase, Phase::Checking);
        _checkThread = std::thread(
            [this]
            {
                nameSources({ std::string(SourceName), std::string(OtherSourceName) });

                // The first request names both sources, and the answer is for the first. The
                // second request names the other source alone, and the third asks for the
                // storage's own links.
                LOK_ASSERT_MESSAGE("The endpoint must be asked three times", waitForRequests(3));
                const std::vector<LinkAccessRequest> asked = requests();
                LOK_ASSERT_EQUAL(static_cast<std::size_t>(3), asked.size());
                assertRequest(asked[0], "anything", { SourceName, OtherSourceName, Defaults });
                assertRequest(asked[1], "anything", { OtherSourceName, Defaults });
                assertRequest(asked[2], "anything", { Defaults });

                LOK_ASSERT_MESSAGE("The first source must be recorded",
                                   waitForBrokerState(std::string("persistent link ") + SourceName +
                                                      " access: resolved"));
                LOK_ASSERT_MESSAGE("The other source must be recorded",
                                   waitForBrokerState(std::string("persistent link ") +
                                                      OtherSourceName + " access: resolved"));
                LOK_ASSERT_EQUAL(static_cast<std::size_t>(3), requestCount());

                // The other source is read with the token of its own answer.
                TRANSITION_STATE(_phase, Phase::WaitConnected);
                WSD_CMD("remotedocsubscribe source=" + Uri::encode(OtherSourceName));
            });

        return true;
    }

    void onDocBrokerRemoteDocumentEvent(const std::string& /*docKey*/,
                                        const std::string& message) override
    {
        TST_LOG("Got: [" << message << ']');

        if (message.find("event=connected") != std::string::npos)
        {
            if (_phase == Phase::WaitConnected)
            {
                TRANSITION_STATE(_phase, Phase::Done);
                passTest("A storage that answers one source at a time is asked again for the "
                         "rest");
            }
        }
        else if (message.find("event=error") != std::string::npos)
        {
            failTest("Unexpected remote document error: " + std::string(message));
        }
    }

    void invokeWSDTest() override
    {
        if (_phase == Phase::Load)
        {
            TRANSITION_STATE(_phase, Phase::WaitLoad);

            initWebsocket("/wopi/files/1?access_token=anything");
            WSD_CMD("load url=" + getWopiSrc());
        }
    }
};

/// The document names no source, and the storage is still asked, for the links it adds for
/// this user on its own. It answers with two files under persistent links of its own, next
/// to entries that cannot be used, and the two files are read through.
class UnitLinkAccessDefaults : public LinkAccessTestServer
{
    STATE_ENUM(Phase, Load, WaitLoad, Checking, WaitConnected, Done) _phase;

    static constexpr auto OtherSourceName = "Q4 outlook.odp";

    std::thread _checkThread;
    /// The connected events seen, one per file.
    std::atomic<int> _connectedCount = 0;

    std::string otherWopiSrc() const { return getWopiHostURI() + "/wopi/files/3"; }

    std::pair<http::StatusCode, std::string> answerLinkAccess(const LinkAccessRequest&) override
    {
        // Two files of the storage's own, an entry under the asking name itself, and one
        // without a token, which are ignored.
        return { http::StatusCode::OK,
                 "{\"Links\":[{" + linkFields(SourceName, remoteWopiSrc(), "remotetoken") +
                     "},{\"PersistentLink\":\"" + std::string(Defaults) + "\",\"WOPISrc\":\"" +
                     otherWopiSrc() + "\",\"AccessToken\":\"remotetoken\"},{" +
                     linkFields(OtherSourceName, otherWopiSrc(), "remotetoken") +
                     "},{\"PersistentLink\":\"No token.odp\",\"WOPISrc\":\"" + otherWopiSrc() +
                     "\"}]}" };
    }

public:
    UnitLinkAccessDefaults()
        : LinkAccessTestServer("UnitLinkAccessDefaults")
        , _phase(Phase::Load)
    {
    }

    ~UnitLinkAccessDefaults()
    {
        if (_checkThread.joinable())
            _checkThread.join();
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        if (_phase != Phase::WaitLoad)
            return true;

        TRANSITION_STATE(_phase, Phase::Checking);
        _checkThread = std::thread(
            [this]
            {
                // The document reports that it names no source.
                nameSources({});

                // The storage is asked for its own links alone.
                LOK_ASSERT_MESSAGE("The endpoint must be asked", waitForRequests(1));
                const std::vector<LinkAccessRequest> asked = requests();
                LOK_ASSERT_EQUAL(static_cast<std::size_t>(1), asked.size());
                assertRequest(asked[0], "anything", { Defaults });

                // The two files are recorded, the other entries are not.
                LOK_ASSERT_MESSAGE("The storage's own links must be recorded",
                                   waitForBrokerState("remote link sources: 2"));
                const std::string state = dumpBrokerState();
                LOK_ASSERT_MESSAGE("Nothing is recorded for the storage's own links",
                                   state.find(std::string("persistent link ") + Defaults) ==
                                       std::string::npos);
                LOK_ASSERT_MESSAGE("The view holds a token for each file",
                                   state.find("tokens: 2") != std::string::npos);
                LOK_ASSERT_EQUAL(static_cast<std::size_t>(1), requestCount());

                // The tokens the storage answered with serve this view's subscriptions.
                TRANSITION_STATE(_phase, Phase::WaitConnected);
                WSD_CMD("remotedocsubscribe source=" + Uri::encode(SourceName));
                WSD_CMD("remotedocsubscribe source=" + Uri::encode(OtherSourceName));
            });

        return true;
    }

    void onDocBrokerRemoteDocumentEvent(const std::string& /*docKey*/,
                                        const std::string& message) override
    {
        TST_LOG("Got: [" << message << ']');

        if (message.find("event=connected") != std::string::npos)
        {
            if (_phase == Phase::WaitConnected && ++_connectedCount == 2)
            {
                TRANSITION_STATE(_phase, Phase::Done);
                passTest("The storage added two links of its own for the user");
            }
        }
        else if (message.find("event=error") != std::string::npos)
        {
            failTest("Unexpected remote document error: " + std::string(message));
        }
    }

    void invokeWSDTest() override
    {
        if (_phase == Phase::Load)
        {
            TRANSITION_STATE(_phase, Phase::WaitLoad);

            initWebsocket("/wopi/files/1?access_token=anything");
            WSD_CMD("load url=" + getWopiSrc());
        }
    }
};

/// Reads the slides of a remote presentation over the subscription a view holds to it: the
/// presentation information, the slide sections and the picture of a slide are answered from
/// the preview index of the source, which the server holding it gives without a loaded
/// document, as the replies a loaded document gives.
class UnitRemoteDocumentPreview : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitConnected, WaitSlides, Done) _phase;

    /// The remote document, named by its fixture so the fake WOPI host reports that name and
    /// the document loads as a presentation.
    std::string remoteWopiSrc() const
    {
        return getWopiHostURI() + "/wopi/files/slide-link-source.odp";
    }

    std::string encodedRemoteWopiSrc() const { return Uri::encode(remoteWopiSrc()); }

    bool _gotSections = false;
    bool _gotPicture = false;

public:
    UnitRemoteDocumentPreview()
        : WopiTestServer("UnitRemoteDocumentPreview", "slide-link-source.odp")
        , _phase(Phase::Load)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        if (_phase == Phase::WaitLoadStatus)
        {
            // The subscribing document is up; the storage registers the remote presentation
            // for the user, and the view then subscribes to it.
            TRANSITION_STATE(_phase, Phase::WaitConnected);
            registerRemoteLink(socketPoll(), getWopiHostURI() + "/wopi/files/consumer.odp",
                               "anything", remoteWopiSrc(), "remotetoken",
                               [this](unsigned status)
                               {
                                   LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK),
                                                    status);
                                   WSD_CMD("remotedocsubscribe source=" +
                                           encodedRemoteWopiSrc());
                               });
        }

        return true;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (message.starts_with("remotelinks:") && _phase == Phase::WaitConnected &&
            message.find("\"state\":\"connected\"") != std::string_view::npos)
        {
            TRANSITION_STATE(_phase, Phase::WaitSlides);

            // The slides are asked for the way a browser view does once the link is up.
            WSD_CMD("remotedoccommand source=" + encodedRemoteWopiSrc() +
                    " getpresentationinfo");
            WSD_CMD("remotedoccommand source=" + encodedRemoteWopiSrc() + " getslidesections");
            return false;
        }

        if (!message.starts_with("remotedoccommandresult:") || _phase != Phase::WaitSlides)
            return false;

        const std::size_t newline = message.find('\n');
        LOK_ASSERT_MESSAGE("The reply carries the frame after its header",
                           newline != std::string_view::npos);
        LOK_ASSERT_MESSAGE("The reply names the remote by its persistent link",
                           message.substr(0, newline).find(encodedRemoteWopiSrc()) !=
                               std::string_view::npos);
        const std::string_view frame = message.substr(newline + 1);

        if (frame.starts_with("presentationinfo: "))
        {
            TST_LOG("Got: [" << COOLProtocol::getAbbreviatedMessage(frame) << ']');
            Poco::JSON::Object::Ptr info;
            LOK_ASSERT_MESSAGE("The presentation information is JSON",
                               JsonUtil::parseJSON(frame.substr(18), info));
            const int docWidth = info->optValue<int>("docWidth", 0);
            const int docHeight = info->optValue<int>("docHeight", 0);
            LOK_ASSERT_MESSAGE("The document size is reported", docWidth > 0 && docHeight > 0);
            const Poco::JSON::Array::Ptr slides = info->getArray("slides");
            LOK_ASSERT_MESSAGE("The slides are listed", slides && slides->size() == 10);
            const std::string part =
                slides->getObject(0)->optValue<std::string>("part", std::string());
            LOK_ASSERT_MESSAGE("A slide is named by its part", !part.empty());
            LOK_ASSERT_MESSAGE("The reply carries no token",
                               message.find("remotetoken") == std::string_view::npos);

            // The picture of the first slide, asked for at the size a browser view uses.
            WSD_CMD("remotedoccommand source=" + encodedRemoteWopiSrc() +
                    " tile nviewid=0 part=" + part +
                    " mode=0 width=160 height=90 tileposx=0 tileposy=0 tilewidth=" +
                    std::to_string(docWidth) + " tileheight=" + std::to_string(docHeight) +
                    " id=0");
        }
        else if (frame.starts_with("slidesections: "))
        {
            TST_LOG("Got: [" << frame << ']');
            _gotSections = true;
        }
        else if (frame.starts_with("zstdvectorthumbnail: "))
        {
            const std::size_t end = frame.find('\n');
            LOK_ASSERT_MESSAGE("The thumbnail comes after its header",
                               end != std::string_view::npos);
            const std::string_view header = frame.substr(0, end);
            TST_LOG("Got: [" << header << ']');
            LOK_ASSERT_MESSAGE("The thumbnail echoes the id of the request",
                               header.find(" id=0") != std::string_view::npos);
            // The preview index serves the slide as vector content, which the view draws at the
            // size it needs.
            const Poco::JSON::Object::Ptr thumbnail =
                helpers::readVectorThumbnail(frame.substr(end + 1));
            LOK_ASSERT_MESSAGE("The picture is a vector thumbnail", thumbnail);
            LOK_ASSERT_EQUAL(0, thumbnail->optValue<int>("part", -1));
            _gotPicture = true;
        }

        if (_gotSections && _gotPicture)
        {
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("The slides of a remote presentation reached the view over its link");
        }

        return false;
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                initWebsocket("/wopi/files/consumer.odp?access_token=anything");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            default:
            {
                break;
            }
        }
    }
};

/// A preview of a presentation is read through a view that the server makes. The other views
/// of the presentation see that view marked as the view of a linked document.
class UnitRemoteDocumentPreviewView : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitPreviewView, Done) _phase;

    /// Asks for the preview index, which the server answers through a view of its own.
    std::thread _previewThread;

public:
    UnitRemoteDocumentPreviewView()
        : WopiTestServer("UnitRemoteDocumentPreviewView", "slide-link-source.odp")
        , _phase(Phase::Load)
    {
    }

    ~UnitRemoteDocumentPreviewView()
    {
        if (_previewThread.joinable())
            _previewThread.join();
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        if (_phase != Phase::WaitLoadStatus)
            return true;

        TRANSITION_STATE(_phase, Phase::WaitPreviewView);

        _previewThread = std::thread(
            [this]
            {
                http::Request request("/cool/preview?WOPISrc=" +
                                      Uri::encode(getWopiHostURI() + "/wopi/files/source.odp") +
                                      "&access_token=anything");
                auto session = http::Session::create(helpers::getTestServerURI());
                session->setTimeout(std::chrono::seconds(30));
                const std::shared_ptr<const http::Response> response =
                    session->syncRequest(request);
                TST_LOG("The preview index answered "
                        << (response ? static_cast<int>(response->statusLine().statusCode()) : 0));
            });

        return true;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (_phase != Phase::WaitPreviewView || !message.starts_with("viewinfo:"))
            return false;

        // Only a list with a view beside our own tells anything.
        const std::size_t first = message.find("\"id\":");
        if (first == std::string_view::npos ||
            message.find("\"id\":", first + 1) == std::string_view::npos)
            return false;

        TRANSITION_STATE(_phase, Phase::Done);
        if (message.find("\"remotelink\":\"true\"") == std::string_view::npos)
            failTest("The view of a preview must be marked, got [" + std::string(message) + ']');
        else
            passTest("The view of a preview is marked as the view of a linked document");

        return false;
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                initWebsocket("/wopi/files/source.odp?access_token=anything");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitLoadStatus:
            case Phase::WaitPreviewView:
            case Phase::Done:
            {
                break;
            }
        }
    }
};

/// A view subscribes to a source its token sees watermarked. The source hands out no copies
/// of its slides to that user, so the link is refused on the source's side and the view is
/// told the source is missing, with no slides to show.
class UnitRemoteDocumentNoExport : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitMissing, Done) _phase;

    std::string remoteWopiSrc() const
    {
        return getWopiHostURI() + "/wopi/files/slide-link-source.odp";
    }

    std::string encodedRemoteWopiSrc() const { return Uri::encode(remoteWopiSrc()); }

public:
    UnitRemoteDocumentNoExport()
        : WopiTestServer("UnitRemoteDocumentNoExport", "slide-link-source.odp")
        , _phase(Phase::Load)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        config.setBool("remote_links.enable", true);
    }

    void configCheckFileInfo(const Poco::Net::HTTPRequest& request,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        // The source is watermarked for the token the subscription holds. The subscribing
        // document itself loads with its own token and no watermark.
        if (request.getURI().find("access_token=remotetoken") != std::string::npos)
            fileInfo->set("WatermarkText", "Confidential");
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');

        if (_phase == Phase::WaitLoadStatus)
        {
            TRANSITION_STATE(_phase, Phase::WaitMissing);
            registerRemoteLink(socketPoll(), getWopiHostURI() + "/wopi/files/consumer.odp",
                               "anything", remoteWopiSrc(), "remotetoken",
                               [this](unsigned status)
                               {
                                   LOK_ASSERT_EQUAL(static_cast<unsigned>(http::StatusCode::OK),
                                                    status);
                                   WSD_CMD("remotedocsubscribe source=" +
                                           encodedRemoteWopiSrc());
                               });
        }

        return true;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (!message.starts_with("remotelinks:") || _phase != Phase::WaitMissing)
            return false;

        TST_LOG("Got: [" << message << ']');

        // The source never connects for this user: neither its preview index nor its live
        // link gives the view anything.
        LOK_ASSERT_MESSAGE("A watermarked source must not connect",
                           message.find("\"state\":\"connected\"") == std::string_view::npos);

        if (message.find("\"state\":\"missing\"") != std::string_view::npos)
        {
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("A source watermarked for the user is reported missing, not linked");
        }

        return false;
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                initWebsocket("/wopi/files/consumer.odp?access_token=anything");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            default:
            {
                break;
            }
        }
    }
};

UnitBase** unit_create_wsd_multi(void)
{
    return new UnitBase* []
    {
        new UnitRemoteDocument(), new UnitRemoteDocumentViewClose(), new UnitRemoteDocumentUnload(),
            new UnitRemoteDocumentIdleUnload(), new UnitRemoteDocumentCycle(), new UnitLinkPost(),
            new UnitLinkPostAccessToken(), new UnitLinkPostBatch(), new UnitLinkDelete(),
            new UnitLinkKeptSource(),
            new UnitRemoteDocumentMutual(), new UnitRemoteDocumentCommand(),
            new UnitRemoteDocumentMissing(), new UnitRemoteDocumentRetry(),
            new UnitRemoteDocumentIsolation(), new UnitLinkReadOnlyView(),
            new UnitRemoteDocumentSaved(),
            new UnitRemoteDocumentChain(), new UnitRemoteDocumentHeadlessReadOnly(),
            new UnitLinkPostPersistentLink(),
            new UnitLinkAccessResolve(), new UnitLinkAccessNotFound(), new UnitLinkAccessPerView(),
            new UnitLinkAccessBatch(), new UnitLinkAccessOneByOne(), new UnitLinkAccessDefaults(),
            new UnitLinkAccessListedSource(), new UnitLinkAccessListedSourceOpenView(),
            new UnitLinkAccessListedSourceDenied(), new UnitLinkAccessListedSourceRetry(),
            new UnitLinkAccessListedSourceOtherDocument(), new UnitLinkAccessListedSourceMoved(),
            new UnitRemoteDocumentPreview(), new UnitRemoteDocumentPreviewView(),
            new UnitRemoteDocumentNoExport(), nullptr
    };
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
