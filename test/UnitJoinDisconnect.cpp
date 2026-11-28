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
 * Unit test for client join and disconnect scenarios.
 */

#include <config.h>

#include <lokassert.hpp>
#include <Unit.hpp>
#include <WopiTestServer.hpp>
#include <common/Log.hpp>
#include <common/Message.hpp>
#include <helpers.hpp>
#include <wsd/ClientSession.hpp>

#include <Poco/Net/HTTPRequest.h>

#include <atomic>
#include <chrono>
#include <map>
#include <thread>

/// This is to test that dropping connection is seen as leaving the document
class SecondJoinQuit : public WopiTestServer
{
    STATE_ENUM(Phase, LoadUser1, WaitUser1Loaded, User1Loaded, LoadUser2, WaitUser2Loaded, User2Loaded, DropUser2, ModifyDoc, ModifiedDoc, Done) _phase;

    const bool _earlyQuit;

    std::size_t _checkFileInfoCount;
    std::size_t _viewCount;

public:
    SecondJoinQuit(const std::string& name, bool earlyQuit)
        : WopiTestServer(name)
        , _phase(Phase::LoadUser1)
        , _earlyQuit(earlyQuit)
        , _checkFileInfoCount(0)
        , _viewCount(0)
    {
    }

    void configCheckFileInfo(const Poco::Net::HTTPRequest& /*request*/,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        const bool firstView = _checkFileInfoCount++ == 0;

        TST_LOG("CheckFileInfo: " << (firstView ? "User#1" : "User#2"));

        fileInfo->set("UserCanWrite", "true");
    }

    bool onDocumentError(const std::string& message) override
    {
        TST_LOG("Testing " << name(_phase) << ": [" << message << ']');

        // The 'closedocument' command could race with the second load
        // such that the second load is rejected after we've transition to Done.
        if (_phase != Phase::Done)
            LOK_ASSERT_STATE(_phase, Phase::WaitUser2Loaded);

        LOK_ASSERT_EQUAL_MESSAGE("Expect only documentunloading errors",
                                 std::string("error: cmd=load kind=docunloading"), message);

        TRANSITION_STATE(_phase, Phase::Done);
        passTest("Loading failed, which is acceptable");

        return true;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /* code */,
                                      const bool /* flush */, int& /*unitReturn*/) override
    {
        TST_LOG("WS Message: [" << message << "] in phase: " << name(_phase));

        if (message.starts_with("viewinfo:"))
        {
            Poco::JSON::Parser parser0;
            Poco::JSON::Array::Ptr array =
                parser0.parse(std::string(message.substr(9))).extract<Poco::JSON::Array::Ptr>();
            auto const viewsActive = array->size();
            if (_phase == Phase::ModifiedDoc && viewsActive == 1)
            {
                TRANSITION_STATE(_phase, Phase::Done);
                WSD_CMD("closedocument");
            }
        }

        return false;
    }

    void onDocBrokerViewLoaded(const std::string&,
                               const std::shared_ptr<ClientSession>& session) override
    {
        TST_LOG("View #" << _viewCount + 1 << " [" << session->getName() << "] loaded");

        ++_viewCount;

        if (_viewCount == 1 && _phase == Phase::WaitUser1Loaded)
            TRANSITION_STATE(_phase, Phase::User1Loaded);

        if (_viewCount == 2 && _phase == Phase::WaitUser2Loaded)
            TRANSITION_STATE(_phase, Phase::User2Loaded);
    }

    void onDocBrokerDestroy(const std::string& docKey) override
    {
        TST_LOG("Destroyed dockey [" << docKey << "], phase: " << name(_phase));
        LOK_ASSERT_STATE(_phase, Phase::Done);

        passTest("View disconnection seen");
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::LoadUser1:
            {
                // Always transition before issuing commands.
                TRANSITION_STATE(_phase, Phase::WaitUser1Loaded);

                TST_LOG("Creating first connection");
                initWebsocket("/wopi/files/0?access_token=anything");

                TST_LOG("Loading first view");
                WSD_CMD_BY_CONNECTION_INDEX(0, "load url=" + getWopiSrc());
                break;
            }
            case Phase::User1Loaded:
            {
                TRANSITION_STATE(_phase, Phase::LoadUser2);
                break;
            }
            case Phase::LoadUser2:
            {
                if (!_earlyQuit)
                {
                    // normal case, user 2 loads then then quits after
                    // they have joined
                    TRANSITION_STATE(_phase, Phase::WaitUser2Loaded);
                }
                else
                {
                    // abnormal case, user 2 loses connection right
                    // after launching their load
                    TRANSITION_STATE(_phase, Phase::DropUser2);
                }

                TST_LOG("Creating second connection");
                addWebSocket();

                TST_LOG("Loading second view");
                WSD_CMD_BY_CONNECTION_INDEX(1, "load url=" + getWopiSrc());
                break;
            }
            case Phase::User2Loaded:
            {
                TRANSITION_STATE(_phase, Phase::DropUser2);
                break;
            }
            case Phase::DropUser2:
            {
                TRANSITION_STATE(_phase, Phase::ModifyDoc);

                TST_LOG("Disconnecting first view right after load start");
                deleteSocketAt(1);
                break;
            }
            case Phase::ModifyDoc:
            {
                TRANSITION_STATE(_phase, Phase::ModifiedDoc);

                // Modify the document.
                TST_LOG("Modifying");
                WSD_CMD_BY_CONNECTION_INDEX(0, "key type=input char=97 key=0");
                WSD_CMD_BY_CONNECTION_INDEX(0, "key type=up char=0 key=512");
                break;
            }
            case Phase::WaitUser1Loaded:
            case Phase::WaitUser2Loaded:
            case Phase::ModifiedDoc:
            case Phase::Done:
                break;
        }
    }
};

class SecondJoinQuitNormal : public SecondJoinQuit
{
public:
    SecondJoinQuitNormal()
        : SecondJoinQuit("SecondJoinQuitNormal", false)
    {
    }
};

/* In this case, we are currently failing.

   We have one user connected, the 2nd user join, and immediately drop
   connection after "load" is dispatched. While in the normal case we wait
   until the 2nd user join has completed, and then close the connection.

   In both cases we receive:

     ToClient-007: Send: [viewinfo: [{"id":4,...},
                                     {"id":5,...}]]| common/Session.cpp:62

   so two users are seen as joined, but in the 2nd case we don't get a
   follow up indicating that the 2nd user has dropped.
*/
class SecondJoinQuitEarly : public SecondJoinQuit
{
public:
    SecondJoinQuitEarly()
        : SecondJoinQuit("SecondJoinQuitEarly", true)
    {
        setTimeout(std::chrono::seconds(60));
    }
};

/// This is to test that when a second view join while the first
/// is quitting, we do load the document successfully.
class SecondJoinWhileFirstQuit : public WopiTestServer
{
    STATE_ENUM(Phase, LoadUser1, WaitUser1Loaded, User1Loaded, WaitUser2Loaded, User2Loaded, Done)
    _phase;

    std::size_t _checkFileInfoCount;
    std::size_t _viewCount;
    std::size_t _viewsActive;
    std::size_t _sessionCount;

public:
    SecondJoinWhileFirstQuit()
        : WopiTestServer("SecondJoinWhileFirstQuit")
        , _phase(Phase::LoadUser1)
        , _checkFileInfoCount(0)
        , _viewCount(0)
        , _viewsActive(0)
        , _sessionCount(0)
    {
    }

    void configCheckFileInfo(const Poco::Net::HTTPRequest& /*request*/,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        const bool firstView = _checkFileInfoCount++ == 0;

        TST_LOG("CheckFileInfo: " << (firstView ? "User#1" : "User#2"));

        fileInfo->set("UserCanWrite", "true");
    }

    bool onDocumentError(const std::string& message) override
    {
        TST_LOG("Testing " << name(_phase) << ": [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitUser2Loaded);

        LOK_ASSERT_EQUAL_MESSAGE("Expect only documentunloading errors",
                                 std::string("error: cmd=load kind=docunloading"), message);

        TRANSITION_STATE(_phase, Phase::Done);
        passTest("Loading failed, which is acceptable");

        return true;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /* code */,
                                      const bool /* flush */, int& /*unitReturn*/) override
    {
        TST_LOG("WS Message: [" << message << "] in phase: " << name(_phase));

        if (message.starts_with("viewinfo:"))
        {
            Poco::JSON::Parser parser0;
            Poco::JSON::Array::Ptr array =
                parser0.parse(std::string(message.substr(9))).extract<Poco::JSON::Array::Ptr>();
            _viewsActive = array->size();
            TST_LOG("Views active: " << _viewsActive);
        }

        return false;
    }

    void onDocBrokerViewLoaded(const std::string&,
                               const std::shared_ptr<ClientSession>& session) override
    {
        TST_LOG("View #" << _viewCount + 1 << " [" << session->getName() << "] loaded");

        ++_viewCount;

        if (_viewCount == 1 && _phase == Phase::WaitUser1Loaded)
        {
            TRANSITION_STATE(_phase, Phase::User1Loaded);
        }
        else if (_viewCount == 2 && _phase == Phase::WaitUser2Loaded)
        {
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("Second view loaded");
        }
    }

    void onDocBrokerDestroy(const std::string& docKey) override
    {
        TST_LOG("Destroyed dockey [" << docKey << "], phase: " << name(_phase));
        LOK_ASSERT_STATE(_phase, Phase::Done);
    }

    /// Called when a new client session is added to a DocumentBroker.
    void onDocBrokerAddSession(const std::string&,
                               const std::shared_ptr<ClientSession>& session) override
    {
        ++_sessionCount;
        TST_LOG("New Session [" << session->getName() << "] added. Have " << _sessionCount
                                << " sessions");
        if (_sessionCount == 2)
        {
            TST_LOG("Disconnecting the first session");
            deleteSocketAt(0);
        }
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::LoadUser1:
            {
                // Always transition before issuing commands.
                TRANSITION_STATE(_phase, Phase::WaitUser1Loaded);

                TST_LOG("Creating first connection");
                initWebsocket("/wopi/files/0?access_token=anything");

                TST_LOG("Loading first view");
                WSD_CMD_BY_CONNECTION_INDEX(0, "load url=" + getWopiSrc());
                break;
            }
            case Phase::User1Loaded:
            {
                TRANSITION_STATE(_phase, Phase::WaitUser2Loaded);

                TST_LOG("Creating second connection");
                addWebSocket();

                TST_LOG("Loading second view");
                WSD_CMD_BY_CONNECTION_INDEX(1, "load url=" + getWopiSrc());
                break;
            }
            case Phase::User2Loaded:
            {
                break;
            }
            case Phase::WaitUser1Loaded:
            case Phase::WaitUser2Loaded:
            case Phase::Done:
                break;
        }
    }
};

/// Closing a document takes its sessions down from the broker's side first, and their sockets
/// closing afterwards leaves them as they are: each session is saved, unlocked and disconnected
/// from the Kit once.
class UnitRemoveSessionOnce : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoad, WaitUnload, Done) _phase;

    /// How many times each session was taken out. Touched on the broker's thread only.
    std::map<std::string, std::size_t> _removals;

public:
    UnitRemoveSessionOnce()
        : WopiTestServer("UnitRemoveSessionOnce")
        , _phase(Phase::Load)
    {
    }

    void onDocBrokerRemovingSession(const std::string& /*docKey*/,
                                    const std::shared_ptr<ClientSession>& session) override
    {
        const std::size_t count = ++_removals[session->getId()];
        TST_LOG("Removing session [" << session->getId() << "], time #" << count);
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoad);

        TRANSITION_STATE(_phase, Phase::WaitUnload);

        // Unloads, and takes the session down from the broker's side.
        WSD_CMD("closedocument");

        return true;
    }

    void onDocBrokerDestroy(const std::string& /*docKey*/) override
    {
        LOK_ASSERT_MESSAGE("Expected the session to have been removed", !_removals.empty());
        for (const auto& [id, count] : _removals)
        {
            LOK_ASSERT_EQUAL_MESSAGE("Expected session [" + id + "] to be removed only once",
                                     static_cast<std::size_t>(1), count);
        }

        TRANSITION_STATE(_phase, Phase::Done);
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoad);

                TST_LOG("Load: initWebsocket");
                initWebsocket("/wopi/files/0?access_token=anything");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::Done:
            {
                passTest("Each session was removed once");
                break;
            }
            case Phase::WaitLoad:
            case Phase::WaitUnload:
                break;
        }
    }
};

namespace
{
using helpers::waitForFlag;

/// An upload that the host holds until the test releases it.
struct HeldUpload
{
    /// The upload reached the host and waits there.
    std::atomic<bool> held{ false };
    /// The test lets the upload go on.
    std::atomic<bool> released{ false };

    /// Holds the upload until it is released, for up to 30 seconds. Returns whether it was.
    bool hold()
    {
        held = true;
        return waitForFlag(released);
    }
};
} // namespace

/// A test of two views that can edit the document, on connections 0 and 1.
class TwoEditorsTest : public WopiTestServer
{
protected:
    explicit TwoEditorsTest(const std::string& name)
        : WopiTestServer(name)
    {
    }

    /// Connects a view, with the given access token, as the first connection of the list, and loads
    /// the document in it.
    void loadFirstView(const std::string& accessToken = "anything")
    {
        initWebsocket("/wopi/files/0?access_token=" + accessToken);
        WSD_CMD_BY_CONNECTION_INDEX(0, "load url=" + getWopiSrc());
    }

    /// Connects the second view, after the first, and loads the document in it.
    void loadSecondView()
    {
        addWebSocket();
        WSD_CMD_BY_CONNECTION_INDEX(1, "load url=" + getWopiSrc());
    }
};

/// A test of two views that can edit, where the Kit's message that the second view loaded is held
/// back until the test hands it on.
class HeldSecondLoadTest : public TwoEditorsTest
{
    /// The broker of the document, which the held message is handed to.
    std::weak_ptr<DocumentBroker> _docBroker;

    /// While set, the Kit's message that a view other than the first loaded is held back.
    std::atomic<bool> _holdSecondLoad{ false };
    /// The held message. Set on the broker's thread, before _secondLoadHeld.
    std::shared_ptr<Message> _secondLoaded;
    std::atomic<bool> _secondLoadHeld{ false };

protected:
    /// The sessions of the first and the second view, in the order their views loaded. Touched on
    /// the broker's thread only.
    std::string _firstSessionId;
    std::string _secondSessionId;

    /// The second view loaded, after its message was handed on.
    std::atomic<bool> _secondViewLoaded{ false };

    explicit HeldSecondLoadTest(const std::string& name)
        : TwoEditorsTest(name)
    {
    }

    /// Holds back the next message that a view other than the first loaded.
    void holdSecondLoad() { _holdSecondLoad = true; }

    /// Whether the message that the second view loaded is held back.
    bool isSecondLoadHeld() const { return _secondLoadHeld; }

    /// Hands the held message to the broker, which handles it on its own thread.
    void releaseSecondLoad()
    {
        const std::shared_ptr<DocumentBroker> docBroker = _docBroker.lock();
        LOK_ASSERT_MESSAGE("Expected the document's broker", docBroker);
        docBroker->addCallback([docBroker, message = _secondLoaded]()
                               { docBroker->handleInput(message); });
    }

    void onDocBrokerAddSession(const std::string& /*docKey*/,
                               const std::shared_ptr<ClientSession>& session) override
    {
        _docBroker = session->getDocumentBroker();
    }

    void onDocBrokerViewLoaded(const std::string& /*docKey*/,
                               const std::shared_ptr<ClientSession>& session) override
    {
        TST_LOG("View [" << session->getId() << "] loaded");
        if (_firstSessionId.empty())
            _firstSessionId = session->getId();
        else if (session->getId() != _firstSessionId)
        {
            _secondSessionId = session->getId();
            _secondViewLoaded = true;
        }
    }

    bool onFilterLOKitMessage(const std::shared_ptr<Message>& message) override
    {
        if (_holdSecondLoad && message->firstTokenMatches("loaded:") &&
            message->forwardToken() != "client-" + _firstSessionId)
        {
            TST_LOG("Holding back the message that the second view loaded");
            _holdSecondLoad = false;
            _secondLoaded = message;
            _secondLoadHeld = true;
            return true;
        }

        return false;
    }
};

/// A client that is disconnected for a full send queue leaves the way a closing view does: the
/// edits it made after the last upload are saved and uploaded on its way out. Its queue fills up as
/// an upload finishes, right before the broker disconnects the views that left during the upload.
class UnitSendQueueFullSaves : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoad, WaitModified, WaitUpload, WaitModifiedAgain, WaitUploaded,
               WaitExitUpload, Done)
    _phase;

    /// The first upload, which the host holds until the document has an edit that the upload does
    /// not carry.
    HeldUpload _firstUpload;

    /// The limit on the send queue that the test found, and puts back when it ends.
    const std::size_t _defaultLimit;

public:
    UnitSendQueueFullSaves()
        : WopiTestServer("UnitSendQueueFullSaves")
        , _phase(Phase::Load)
        , _defaultLimit(ClientSession::MaxSenderQueueBytes)
    {
    }

    ~UnitSendQueueFullSaves() { ClientSession::MaxSenderQueueBytes = _defaultLimit; }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& request) override
    {
        if (getCountPutFile() == 1)
        {
            TST_LOG("Holding the first upload until the document is modified again");
            LOK_ASSERT_STATE(_phase, Phase::WaitUpload);
            LOK_ASSERT_MESSAGE("Expected the document to be modified during the upload",
                               _firstUpload.hold());
            return nullptr;
        }

        TST_LOG("Upload of the view that left");
        LOK_ASSERT_STATE(_phase, Phase::WaitExitUpload);
        LOK_ASSERT_EQUAL_STR("true", request.get("X-COOL-WOPI-IsExitSave"));
        TRANSITION_STATE(_phase, Phase::Done);
        return nullptr;
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoad);

        TRANSITION_STATE(_phase, Phase::WaitModified);
        WSD_CMD("key type=input char=97 key=0");
        WSD_CMD("key type=up char=0 key=512");
        return true;
    }

    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("onDocumentModified: [" << message << ']');
        if (_phase == Phase::WaitModified)
        {
            TRANSITION_STATE(_phase, Phase::WaitUpload);
            WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");
        }
        else if (_phase == Phase::WaitModifiedAgain)
        {
            TRANSITION_STATE(_phase, Phase::WaitUploaded);
            _firstUpload.released = true;
        }

        return true;
    }

    void onDocumentUploaded(bool success) override
    {
        TST_LOG("onDocumentUploaded: " << (success ? "success" : "failure"));
        if (_phase == Phase::WaitUploaded)
        {
            LOK_ASSERT_MESSAGE("Expected the first upload to succeed", success);
            TRANSITION_STATE(_phase, Phase::WaitExitUpload);

            // The next message to the client finds its queue full, as it would if the client had
            // stopped reading.
            ClientSession::MaxSenderQueueBytes = 1;
        }
    }

    void onDocBrokerDestroy(const std::string& /*docKey*/) override
    {
        ClientSession::MaxSenderQueueBytes = _defaultLimit;
        LOK_ASSERT_STATE(_phase, Phase::Done);
        passTest("The edits of the disconnected view were uploaded");
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoad);

                initWebsocket("/wopi/files/0?access_token=anything");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitUpload:
            {
                if (_firstUpload.held)
                {
                    TRANSITION_STATE(_phase, Phase::WaitModifiedAgain);
                    WSD_CMD("key type=input char=98 key=0");
                    WSD_CMD("key type=up char=0 key=512");
                }
                break;
            }
            case Phase::WaitLoad:
            case Phase::WaitModified:
            case Phase::WaitModifiedAgain:
            case Phase::WaitUploaded:
            case Phase::WaitExitUpload:
            case Phase::Done:
                break;
        }
    }
};

/// A view that leaves while another stays leaves the document loaded for the other. Here the second
/// view removes the first, and the socket of the first closes while an upload is running, which
/// removes it a second time.
class UnitLeaveDuringUpload : public TwoEditorsTest
{
    STATE_ENUM(Phase, LoadFirst, WaitFirstLoaded, LoadSecond, WaitSecondLoaded, WaitModified,
               WaitUpload, WaitRemoved, CloseFirst, WaitDropped, WaitUploaded, ModifyAgain,
               WaitModifiedAgain, Done)
    _phase;

    /// The first upload, which the host holds until the first view is gone.
    HeldUpload _firstUpload;

    /// The number of views loaded. Touched on the broker's thread only.
    std::size_t _viewCount;

    /// The view id of the first view in the Kit.
    std::atomic<int> _firstViewId;

    /// The session of the first view. Touched on the broker's thread only.
    std::string _firstViewSessionId;

    /// Whether the broker started removing the first view. Touched on the broker's thread only.
    bool _firstViewRemoving;

public:
    UnitLeaveDuringUpload()
        : TwoEditorsTest("UnitLeaveDuringUpload")
        , _phase(Phase::LoadFirst)
        , _viewCount(0)
        , _firstViewId(-1)
        , _firstViewRemoving(false)
    {
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& /*request*/) override
    {
        if (getCountPutFile() == 1)
        {
            TST_LOG("Holding the first upload until the first view is gone");
            LOK_ASSERT_STATE(_phase, Phase::WaitUpload);
            LOK_ASSERT_MESSAGE("Expected the first view to be gone during the upload",
                               _firstUpload.hold());
        }

        return nullptr;
    }

    void onDocBrokerViewLoaded(const std::string& /*docKey*/,
                               const std::shared_ptr<ClientSession>& session) override
    {
        ++_viewCount;
        TST_LOG("View #" << _viewCount << " [" << session->getId() << "] loaded");

        if (_viewCount == 1 && _phase == Phase::WaitFirstLoaded)
        {
            _firstViewId = session->getKitViewId();
            _firstViewSessionId = session->getId();
            TRANSITION_STATE(_phase, Phase::LoadSecond);
        }
        else if (_viewCount == 2 && _phase == Phase::WaitSecondLoaded)
        {
            TRANSITION_STATE(_phase, Phase::WaitModified);
            WSD_CMD_BY_CONNECTION_INDEX(1, "key type=input char=97 key=0");
            WSD_CMD_BY_CONNECTION_INDEX(1, "key type=up char=0 key=512");
        }
    }

    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("onDocumentModified: [" << message << ']');
        if (_phase == Phase::WaitModified)
        {
            TRANSITION_STATE(_phase, Phase::WaitUpload);
            WSD_CMD_BY_CONNECTION_INDEX(1, "save dontTerminateEdit=0 dontSaveIfUnmodified=0");
        }
        else if (_phase == Phase::WaitModifiedAgain)
        {
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("The second view still edits the document");
        }

        return true;
    }

    void onDocBrokerRemovingSession(const std::string& /*docKey*/,
                                    const std::shared_ptr<ClientSession>& session) override
    {
        TST_LOG("Removing session [" << session->getId() << ']');
        if (_phase == Phase::WaitRemoved)
        {
            LOK_ASSERT_EQUAL_MESSAGE("Expected the first view to be removed", _firstViewSessionId,
                                     session->getId());
            _firstViewRemoving = true;
            TRANSITION_STATE(_phase, Phase::CloseFirst);
        }
    }

    bool onFilterLOKitMessage(const std::shared_ptr<Message>& message) override
    {
        // The Kit's confirmation keeps the first view waiting for it, so its socket closes first.
        if (_firstViewRemoving && message->forwardToken() == "client-" + _firstViewSessionId &&
            message->firstTokenMatches("disconnected:"))
        {
            TST_LOG("Dropping the Kit's confirmation that [" << _firstViewSessionId
                                                             << "] disconnected");
            return true;
        }

        return false;
    }

    void onDocBrokerRemoveSession(const std::string& /*docKey*/,
                                  const std::shared_ptr<ClientSession>& session) override
    {
        TST_LOG("Removed session [" << session->getId() << ']');
        if (_phase == Phase::WaitDropped && session->getId() == _firstViewSessionId)
        {
            TRANSITION_STATE(_phase, Phase::WaitUploaded);
            _firstUpload.released = true;
        }
    }

    void onDocumentUploaded(bool success) override
    {
        TST_LOG("onDocumentUploaded: " << (success ? "success" : "failure"));
        if (_phase == Phase::WaitUploaded)
        {
            LOK_ASSERT_MESSAGE("Expected the first upload to succeed", success);
            TRANSITION_STATE(_phase, Phase::ModifyAgain);
        }
    }

    void onDocBrokerDestroy(const std::string& /*docKey*/) override
    {
        TST_LOG("Destroyed in phase " << name(_phase));
        LOK_ASSERT_STATE(_phase, Phase::Done);
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::LoadFirst:
            {
                TRANSITION_STATE(_phase, Phase::WaitFirstLoaded);
                loadFirstView();
                break;
            }
            case Phase::LoadSecond:
            {
                TRANSITION_STATE(_phase, Phase::WaitSecondLoaded);
                loadSecondView();
                break;
            }
            case Phase::WaitUpload:
            {
                if (_firstUpload.held)
                {
                    // The second view removes the first, which the broker does at once.
                    TRANSITION_STATE(_phase, Phase::WaitRemoved);
                    WSD_CMD_BY_CONNECTION_INDEX(1, "removesession " +
                                                       std::to_string(_firstViewId.load()));
                }
                break;
            }
            case Phase::CloseFirst:
            {
                TRANSITION_STATE(_phase, Phase::WaitDropped);
                deleteSocketAt(0);
                break;
            }
            case Phase::ModifyAgain:
            {
                TRANSITION_STATE(_phase, Phase::WaitModifiedAgain);
                WSD_CMD_BY_CONNECTION_INDEX(1, "key type=input char=98 key=0");
                WSD_CMD_BY_CONNECTION_INDEX(1, "key type=up char=0 key=512");
                break;
            }
            case Phase::WaitFirstLoaded:
            case Phase::WaitSecondLoaded:
            case Phase::WaitModified:
            case Phase::WaitRemoved:
            case Phase::WaitDropped:
            case Phase::WaitUploaded:
            case Phase::WaitModifiedAgain:
            case Phase::Done:
                break;
        }
    }
};

/// A view that asks to remove another view removes that view, not itself.
class UnitRemoveView : public TwoEditorsTest
{
    STATE_ENUM(Phase, LoadFirst, WaitFirstLoaded, LoadSecond, WaitSecondLoaded, WaitRemoved, Done)
    _phase;

    /// The number of views loaded. Touched on the broker's thread only.
    std::size_t _viewCount;

    /// The session of the second view. Touched on the broker's thread only.
    std::string _secondSessionId;

public:
    UnitRemoveView()
        : TwoEditorsTest("UnitRemoveView")
        , _phase(Phase::LoadFirst)
        , _viewCount(0)
    {
    }

    void onDocBrokerViewLoaded(const std::string& /*docKey*/,
                               const std::shared_ptr<ClientSession>& session) override
    {
        ++_viewCount;
        TST_LOG("View #" << _viewCount << " [" << session->getId() << "] loaded with view id "
                         << session->getKitViewId());

        if (_viewCount == 1 && _phase == Phase::WaitFirstLoaded)
        {
            TRANSITION_STATE(_phase, Phase::LoadSecond);
        }
        else if (_viewCount == 2 && _phase == Phase::WaitSecondLoaded)
        {
            TRANSITION_STATE(_phase, Phase::WaitRemoved);
            _secondSessionId = session->getId();
            WSD_CMD_BY_CONNECTION_INDEX(0, "removesession " +
                                               std::to_string(session->getKitViewId()));
        }
    }

    void onDocBrokerRemovingSession(const std::string& /*docKey*/,
                                    const std::shared_ptr<ClientSession>& session) override
    {
        TST_LOG("Removing session [" << session->getId() << ']');
        if (_phase == Phase::WaitRemoved)
        {
            LOK_ASSERT_EQUAL_MESSAGE("Expected the named view to be removed", _secondSessionId,
                                     session->getId());
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("The named view was removed");
        }
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::LoadFirst:
            {
                TRANSITION_STATE(_phase, Phase::WaitFirstLoaded);
                loadFirstView();
                break;
            }
            case Phase::LoadSecond:
            {
                TRANSITION_STATE(_phase, Phase::WaitSecondLoaded);
                loadSecondView();
                break;
            }
            case Phase::WaitFirstLoaded:
            case Phase::WaitSecondLoaded:
            case Phase::WaitRemoved:
            case Phase::Done:
                break;
        }
    }
};

/// A view that finishes loading while the last other view leaves with an exit save keeps the
/// document. The first view edits and closes while the second view loads, and the second view
/// loads while the exit upload of the first runs.
class UnitLoadDuringExitUpload : public HeldSecondLoadTest
{
    STATE_ENUM(Phase, LoadFirst, WaitFirstLoaded, Modify, WaitModified, LoadSecond,
               WaitSecondHeld, WaitUploaded, ModifySecond, WaitSecondModified, Done)
    _phase;

public:
    UnitLoadDuringExitUpload()
        : HeldSecondLoadTest("UnitLoadDuringExitUpload")
        , _phase(Phase::LoadFirst)
    {
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& /*request*/) override
    {
        if (getCountPutFile() == 1)
        {
            // The first view is gone, and its edits are being uploaded. The second view loads
            // now, and the upload goes on once it has.
            TST_LOG("The second view loads during the exit upload of the first");
            LOK_ASSERT_STATE(_phase, Phase::WaitUploaded);
            releaseSecondLoad();
            LOK_ASSERT_MESSAGE("Expected the second view to load during the upload",
                               waitForFlag(_secondViewLoaded));
        }

        return nullptr;
    }

    void onDocBrokerViewLoaded(const std::string& docKey,
                               const std::shared_ptr<ClientSession>& session) override
    {
        HeldSecondLoadTest::onDocBrokerViewLoaded(docKey, session);
        if (_phase == Phase::WaitFirstLoaded)
            TRANSITION_STATE(_phase, Phase::Modify);
    }

    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("onDocumentModified: [" << message << ']');
        if (_phase == Phase::WaitModified)
        {
            TRANSITION_STATE(_phase, Phase::LoadSecond);
        }
        else if (_phase == Phase::WaitSecondModified)
        {
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("The view that loaded during the exit upload still edits the document");
        }

        return true;
    }

    void onDocumentUploaded(bool success) override
    {
        TST_LOG("onDocumentUploaded: " << (success ? "success" : "failure"));
        if (_phase == Phase::WaitUploaded)
        {
            LOK_ASSERT_MESSAGE("Expected the exit upload to succeed", success);
            TRANSITION_STATE(_phase, Phase::ModifySecond);
        }
    }

    void onDocBrokerDestroy(const std::string& /*docKey*/) override
    {
        TST_LOG("Destroyed in phase " << name(_phase));
        LOK_ASSERT_STATE(_phase, Phase::Done);
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::LoadFirst:
            {
                TRANSITION_STATE(_phase, Phase::WaitFirstLoaded);
                loadFirstView();
                break;
            }
            case Phase::Modify:
            {
                TRANSITION_STATE(_phase, Phase::WaitModified);
                WSD_CMD_BY_CONNECTION_INDEX(0, "key type=input char=97 key=0");
                WSD_CMD_BY_CONNECTION_INDEX(0, "key type=up char=0 key=512");
                break;
            }
            case Phase::LoadSecond:
            {
                TRANSITION_STATE(_phase, Phase::WaitSecondHeld);
                holdSecondLoad();
                loadSecondView();
                break;
            }
            case Phase::WaitSecondHeld:
            {
                if (isSecondLoadHeld())
                {
                    // The first view closes while the second still loads, so it is saved on its
                    // way out.
                    TRANSITION_STATE(_phase, Phase::WaitUploaded);
                    deleteSocketAt(0);
                }
                break;
            }
            case Phase::ModifySecond:
            {
                TRANSITION_STATE(_phase, Phase::WaitSecondModified);
                WSD_CMD_BY_CONNECTION_INDEX(1, "key type=input char=98 key=0");
                WSD_CMD_BY_CONNECTION_INDEX(1, "key type=up char=0 key=512");
                break;
            }
            case Phase::WaitFirstLoaded:
            case Phase::WaitModified:
            case Phase::WaitUploaded:
            case Phase::WaitSecondModified:
            case Phase::Done:
                break;
        }
    }
};

/// The view that leaves last saves the document on its way out through its own session, not
/// through a view that left before it and waits for its upload. The first view edits and closes,
/// and the second view loads and closes while the exit upload of the first runs.
class UnitExitSaveThroughLeavingView : public HeldSecondLoadTest
{
    STATE_ENUM(Phase, LoadFirst, WaitFirstLoaded, Modify, WaitModified, LoadSecond,
               WaitSecondHeld, WaitSecondLoaded, WaitSecondSaved, Done)
    _phase;

    /// The number of save results from the Kit. Touched on the broker's thread only.
    int _saveResults;
    /// The second save, the one of the second view on its way out, has its result.
    std::atomic<bool> _secondSaveDone;

public:
    UnitExitSaveThroughLeavingView()
        : HeldSecondLoadTest("UnitExitSaveThroughLeavingView")
        , _phase(Phase::LoadFirst)
        , _saveResults(0)
        , _secondSaveDone(false)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);

        // The second view has no edits of its own, and still saves on its way out.
        config.setBool("per_document.always_save_on_exit", true);
    }

    bool onFilterLOKitMessage(const std::shared_ptr<Message>& message) override
    {
        if (HeldSecondLoadTest::onFilterLOKitMessage(message))
            return true;

        if (message->firstTokenMatches("unocommandresult:") &&
            message->contains("\".uno:Save\"") && ++_saveResults == 2)
        {
            TST_LOG("The exit save of the second view came through ["
                    << message->forwardToken() << ']');
            LOK_ASSERT_EQUAL_MESSAGE("Expected the leaving view to save through its own session",
                                     "client-" + _secondSessionId, message->forwardToken());
            TRANSITION_STATE(_phase, Phase::Done);
            _secondSaveDone = true;
            passTest("The leaving view saved through its own session");
        }

        return false;
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& /*request*/) override
    {
        if (getCountPutFile() == 1)
        {
            // The first view is gone, and its edits are being uploaded. The second view loads
            // now, and closes, and the upload goes on once the second view has saved.
            TST_LOG("The second view loads during the exit upload of the first");
            releaseSecondLoad();
            LOK_ASSERT_MESSAGE("Expected the second view to save on its way out",
                               waitForFlag(_secondSaveDone));
        }

        return nullptr;
    }

    void onDocBrokerViewLoaded(const std::string& docKey,
                               const std::shared_ptr<ClientSession>& session) override
    {
        HeldSecondLoadTest::onDocBrokerViewLoaded(docKey, session);
        if (_phase == Phase::WaitFirstLoaded)
            TRANSITION_STATE(_phase, Phase::Modify);
    }

    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("onDocumentModified: [" << message << ']');
        if (_phase == Phase::WaitModified)
            TRANSITION_STATE(_phase, Phase::LoadSecond);

        return true;
    }

    void onDocBrokerDestroy(const std::string& /*docKey*/) override
    {
        TST_LOG("Destroyed in phase " << name(_phase));
        LOK_ASSERT_STATE(_phase, Phase::Done);
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::LoadFirst:
            {
                TRANSITION_STATE(_phase, Phase::WaitFirstLoaded);
                loadFirstView("alice");
                break;
            }
            case Phase::Modify:
            {
                TRANSITION_STATE(_phase, Phase::WaitModified);
                WSD_CMD_BY_CONNECTION_INDEX(0, "key type=input char=97 key=0");
                WSD_CMD_BY_CONNECTION_INDEX(0, "key type=up char=0 key=512");
                break;
            }
            case Phase::LoadSecond:
            {
                TRANSITION_STATE(_phase, Phase::WaitSecondHeld);

                // The second view, with a token of its own, comes first in the list.
                holdSecondLoad();
                loadFirstView("carol");
                break;
            }
            case Phase::WaitSecondHeld:
            {
                if (isSecondLoadHeld())
                {
                    // The first view closes while the second still loads, so it is saved on its
                    // way out.
                    TRANSITION_STATE(_phase, Phase::WaitSecondLoaded);
                    deleteSocketAt(1);
                }
                break;
            }
            case Phase::WaitSecondLoaded:
            {
                if (_secondViewLoaded)
                {
                    // The second view is the last that can edit, and closes during the upload.
                    TRANSITION_STATE(_phase, Phase::WaitSecondSaved);
                    deleteSocketAt(0);
                }
                break;
            }
            case Phase::WaitFirstLoaded:
            case Phase::WaitModified:
            case Phase::WaitSecondSaved:
            case Phase::Done:
                break;
        }
    }
};

UnitBase** unit_create_wsd_multi(void)
{
    return new UnitBase*[10]{ new SecondJoinQuitNormal(),
                              new SecondJoinQuitEarly(),
                              new SecondJoinWhileFirstQuit(),
                              new UnitRemoveSessionOnce(),
                              new UnitSendQueueFullSaves(),
                              new UnitLeaveDuringUpload(),
                              new UnitRemoveView(),
                              new UnitLoadDuringExitUpload(),
                              new UnitExitSaveThroughLeavingView(),
                              nullptr };
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
