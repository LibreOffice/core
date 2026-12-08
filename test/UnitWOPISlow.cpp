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
 * Unit test for WOPI slow connection scenarios.
 */

#include <config.h>

#include <atomic>
#include <chrono>

#include <HttpRequest.hpp>
#include <common/Util.hpp>
#include <lokassert.hpp>

#include <WopiTestServer.hpp>
#include <common/Log.hpp>
#include <common/Message.hpp>
#include <Unit.hpp>
#include <UnitHTTP.hpp>
#include <cstddef>
#include <helpers.hpp>
#include <Poco/Net/HTTPRequest.h>
#include <Poco/Util/LayeredConfiguration.h>

using namespace std::literals;

/// Test slow saving/uploading.
/// We modify the document, save, and immediately
/// modify again followed by closing the connection.
/// In this scenario, it's not just that the document
/// is modified at the time of unloading, which is
/// covered by the UnitWOPIAsncUpload_ModifyClose
/// test. Instead, here we close the connection
/// while the document is being saved and uploaded.
/// Unlike the failed upload scenario, this one
/// will hit "upload in progress" and will test
/// that in such a case we don't drop the latest
/// changes, which were done while save/upload
/// were in progress.
/// Modify, Save, Modify, Close -> No data loss.
class UnitWOPISlow : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitModifiedStatus, WaitPutFile) _phase;

    static constexpr auto LargeDocumentFilename = "large-six-hundred.odt";

    /// The number of key input sent.
    std::size_t _inputCount;

public:
    UnitWOPISlow()
        : WopiTestServer("UnitWOPISlow", LargeDocumentFilename)
        , _phase(Phase::Load)
        , _inputCount(0)
    {
        // We need more time than the default.
        setTimeout(10min);
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& request) override
    {
        TST_LOG("PutFile");
        LOK_ASSERT_STATE(_phase, Phase::WaitPutFile);

        // Triggered while closing.
        LOK_ASSERT_EQUAL_STR("false", request.get("X-COOL-WOPI-IsAutosave"));

        LOK_ASSERT_EQUAL_STR("true", request.get("X-COOL-WOPI-IsModifiedByUser"));

        passTest("Document uploaded on closing as expected.");
        return nullptr;
    }

    void onDocBrokerDestroy(const std::string& docKey) override
    {
        passTest("Document [" + docKey + "] uploaded and closed cleanly.");
    }

    /// The document is loaded.
    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("Doc (" << name(_phase) << "): [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);

        // Modify and wait for the notification.
        TRANSITION_STATE(_phase, Phase::WaitModifiedStatus);

        TST_LOG("Sending key input #" << ++_inputCount);
        WSD_CMD("key type=input char=97 key=0");
        WSD_CMD("key type=up char=0 key=512");

        return true;
    }

    /// The document is modified. Save, modify, and close it.
    bool onDocumentModified(const std::string& message) override
    {
        // We modify the document multiple times.
        // Only the first time is handled here.
        if (_phase == Phase::WaitModifiedStatus)
        {
            TST_LOG("Doc (" << name(_phase) << "): [" << message << ']');
            LOK_ASSERT_STATE(_phase, Phase::WaitModifiedStatus);

            // Save and immediately modify, then close the connection.
            WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0 "
                    "extendedData=CustomFlag%3DCustom%20Value%3BAnotherFlag%3DAnotherValue");

            TST_LOG("Sending key input #" << ++_inputCount);
            WSD_CMD("key type=input char=97 key=0");
            WSD_CMD("key type=up char=0 key=512");

            TST_LOG("Closing the connection.");
            deleteSocketAt(0);

            // Don't transition to WaitPutFile until after closing the socket.
            TRANSITION_STATE(_phase, Phase::WaitPutFile);
        }

        return true;
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                TST_LOG("Load: initWebsocket.");
                initWebsocket("/wopi/files/large-six-hundred.odt?access_token=anything");

                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitLoadStatus:
                break;
            case Phase::WaitModifiedStatus:
                break;
            case Phase::WaitPutFile:
                break;
        }
    }
};

/// Test superfluous saves.
class UnitSuperfluousSaves : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitModifiedStatus, WaitPutFile, Done) _phase;

    Util::Stopwatch _stopwatch;

    /// The number of key input sent.
    std::size_t _saveCount;
    int _uploadCount; ///< The number of times we uploaded.

public:
    UnitSuperfluousSaves()
        : WopiTestServer("UnitSuperfluousSaves")
        , _phase(Phase::Load)
        , _saveCount(0)
        , _uploadCount(0)
    {
        // We need more time than the default.
        setTimeout(2min);
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& request) override
    {
        ++_uploadCount;
        TST_LOG("PutFile #" << _uploadCount);

        LOK_ASSERT_EQUAL_STR("false", request.get("X-COOL-WOPI-IsAutosave"));
        LOK_ASSERT_EQUAL_STR("false", request.get("X-COOL-WOPI-IsExitSave"));

        if (_phase == Phase::WaitPutFile)
        {
            LOK_ASSERT_EQUAL_STR("true", request.get("X-COOL-WOPI-IsModifiedByUser"));
            LOK_ASSERT_EQUAL_MESSAGE("Expected to be in Phase::WaitPutFile", 1, _uploadCount);
            TRANSITION_STATE(_phase, Phase::Done);
        }
        else
        {
            LOK_ASSERT_EQUAL_STR("false", request.get("X-COOL-WOPI-IsModifiedByUser"));
            LOK_ASSERT_STATE(_phase, Phase::Done);
            // LOK_ASSERT_EQUAL_MESSAGE("Expected to be in Phase::WaitPutFile", 2, _uploadCount);
        }

        return nullptr;
    }

    /// The document is loaded.
    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("Doc (" << name(_phase) << "): [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);

        // Modify and wait for the notification.
        TRANSITION_STATE(_phase, Phase::WaitModifiedStatus);

        WSD_CMD("key type=input char=97 key=0");
        WSD_CMD("key type=up char=0 key=512");

        return true;
    }

    /// The document is modified. Save, modify, and close it.
    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("Doc (" << name(_phase) << "): [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitModifiedStatus);

        _stopwatch.restart();

        // Don't transition to WaitPutFile until after closing the socket.
        TRANSITION_STATE(_phase, Phase::WaitPutFile);

        return true;
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                TST_LOG("Load: initWebsocket.");
                initWebsocket("/wopi/files/" + getTestname() + "?access_token=anything");

                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitLoadStatus:
                break;
            case Phase::WaitModifiedStatus:
                break;
            case Phase::WaitPutFile:
            {
                // Save while we're waiting.
                TST_LOG("Sending key input #" << _saveCount);
                WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");
            }
            break;
            case Phase::Done:
            {
                if (_stopwatch.elapsed(10s))
                {
                    passTest("No unexpected conditions met");
                }
            }
            break;
        }
    }
};

/// The edits made while an upload runs reach storage when the view closes before that upload
/// ends. With always_save_on_exit, we modify and save, and the host takes its time to answer the
/// upload. Meanwhile, we modify again and close the view without saving. The save that closing
/// the view makes ends while the first upload still runs, so storage gets a second upload once
/// the first one ends, with both edits in it.
/// Modify, Save, (slow upload starts), Modify, Close -> Second upload with both edits.
class UnitWOPISaveDuringUpload : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitModifiedStatus, WaitFirstUpload,
               WaitSecondModifiedStatus, WaitDocClose)
    _phase;

    static constexpr auto OriginalDocumentContent = "Original contents";
    static constexpr auto FirstDocumentContent = "CCCCOriginal contents\n";
    static constexpr auto SecondDocumentContent = "CCCCDDDDOriginal contents\n";

    /// The first upload has reached the WOPI host.
    std::atomic<bool> _firstUploadStarted;
    /// Set once the view is closed.
    std::atomic<bool> _viewClosed;
    /// Set when the save made by closing the view ends.
    std::atomic<bool> _exitSaveEnded;

    void typeText(const std::string& text)
    {
        std::shared_ptr<http::WebSocketSession> ws = getWebSocketAt(0);
        helpers::sendText(ws, text, getTestname());
    }

public:
    UnitWOPISaveDuringUpload()
        : WopiTestServer("UnitWOPISaveDuringUpload", OriginalDocumentContent)
        , _phase(Phase::Load)
        , _firstUploadStarted(false)
        , _viewClosed(false)
        , _exitSaveEnded(false)
    {
        // The upload is held back on the WOPI host's own poll, so coolwsd keeps serving the
        // view while it waits.
        useOwnWopiHost();
        setTimeout(2min);
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);

        config.setBool("per_document.always_save_on_exit", true);
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& /*request*/) override
    {
        TST_LOG_SAFE("PutFile #" << getCountPutFile());

        if (getCountPutFile() == 1)
        {
            LOK_ASSERT_EQUAL_STR(FirstDocumentContent, getUploadedDocument());

            // Answer slowly, as a busy host would: the second edit, the closing of the view and
            // the save it makes all happen while this upload runs.
            _firstUploadStarted = true;
            LOK_ASSERT_MESSAGE("Expected the closing view to save the document",
                               helpers::waitForFlag(_exitSaveEnded, 60s));
            TST_LOG_SAFE("Answering the first upload now that the exit save has ended");
        }
        else
        {
            LOK_ASSERT_EQUAL_MESSAGE("Expected exactly two uploads", std::size_t(2),
                                     getCountPutFile());
            LOK_ASSERT_EQUAL_STR(SecondDocumentContent, getUploadedDocument());
        }

        return nullptr;
    }

    bool onFilterLOKitMessage(const std::shared_ptr<Message>& message) override
    {
        if (_viewClosed && message->firstTokenMatches("unocommandresult:") &&
            message->contains("\".uno:Save\""))
        {
            TST_LOG("The save made by closing the view has ended");
            _exitSaveEnded = true;
        }

        return false;
    }

    void onDocBrokerDestroy(const std::string& docKey) override
    {
        TST_LOG("Document [" << docKey << "] closed after " << getCountPutFile() << " uploads");
        LOK_ASSERT_STATE(_phase, Phase::WaitDocClose);

        LOK_ASSERT_EQUAL_MESSAGE("Expected both edits to be uploaded",
                                 std::string(SecondDocumentContent), getFileContent());
        LOK_ASSERT_EQUAL_MESSAGE("Expected two uploads", std::size_t(2), getCountPutFile());

        passTest("The edits made during the upload reached storage after it");
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("Doc (" << name(_phase) << "): [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);

        TRANSITION_STATE(_phase, Phase::WaitModifiedStatus);
        typeText("CCCC");

        return true;
    }

    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("Doc (" << name(_phase) << "): [" << message << ']');

        if (_phase == Phase::WaitModifiedStatus)
        {
            TRANSITION_STATE(_phase, Phase::WaitFirstUpload);
            WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");
        }
        else if (_phase == Phase::WaitSecondModifiedStatus)
        {
            // Close the view without saving.
            TRANSITION_STATE(_phase, Phase::WaitDocClose);
            TST_LOG("Closing the view while the first upload runs");
            _viewClosed = true;
            deleteSocketAt(0);
        }

        return true;
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                TST_LOG("Load: initWebsocket.");
                initWebsocket("/wopi/files/0?access_token=anything");

                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitFirstUpload:
            {
                if (_firstUploadStarted)
                {
                    TST_LOG("The first upload runs. Modifying the document again");
                    TRANSITION_STATE(_phase, Phase::WaitSecondModifiedStatus);
                    typeText("DDDD");
                }
                break;
            }
            case Phase::WaitLoadStatus:
            case Phase::WaitModifiedStatus:
            case Phase::WaitSecondModifiedStatus:
            case Phase::WaitDocClose:
                break;
        }
    }
};

/// A forced save made while an upload runs still overwrites storage when that upload fails. We
/// modify and save, and the host takes its time to answer the upload. Meanwhile, we modify again
/// and ask for a forced upload, as the user does when they choose to overwrite the document in
/// storage. The host then answers the first upload with an error, so the retry carries both edits
/// and is forced.
/// Modify, Save, (slow upload starts), Modify, Force upload, (first upload fails) -> Forced retry.
class UnitWOPIForcedSaveDuringFailedUpload : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitModifiedStatus, WaitFirstUpload,
               WaitSecondModifiedStatus, WaitRetry, Done)
    _phase;

    static constexpr auto OriginalDocumentContent = "Original contents";
    static constexpr auto FirstDocumentContent = "CCCCOriginal contents\n";
    static constexpr auto SecondDocumentContent = "CCCCDDDDOriginal contents\n";

    /// The first upload has reached the WOPI host.
    std::atomic<bool> _firstUploadStarted;
    /// Set once the forced upload is asked for.
    std::atomic<bool> _forcedUploadRequested;
    /// Set when the save made for the forced upload ends.
    std::atomic<bool> _forcedSaveEnded;

    void typeText(const std::string& text)
    {
        std::shared_ptr<http::WebSocketSession> ws = getWebSocketAt(0);
        helpers::sendText(ws, text, getTestname());
    }

public:
    UnitWOPIForcedSaveDuringFailedUpload()
        : WopiTestServer("UnitWOPIForcedSaveDuringFailedUpload", OriginalDocumentContent)
        , _phase(Phase::Load)
        , _firstUploadStarted(false)
        , _forcedUploadRequested(false)
        , _forcedSaveEnded(false)
    {
        // The upload is held back on the WOPI host's own poll, so coolwsd keeps serving the
        // view while it waits.
        useOwnWopiHost();
        setTimeout(2min);
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& request) override
    {
        TST_LOG_SAFE("PutFile #" << getCountPutFile());

        if (getCountPutFile() == 1)
        {
            LOK_ASSERT_EQUAL_STR(FirstDocumentContent, getUploadedDocument());

            // Answer slowly, as a busy host would: the second edit and the forced save both
            // happen while this upload runs.
            _firstUploadStarted = true;
            LOK_ASSERT_MESSAGE("Expected the forced save to end",
                               helpers::waitForFlag(_forcedSaveEnded, 60s));
            TST_LOG_SAFE("Failing the first upload now that the forced save has ended");
            return std::make_unique<http::Response>(http::StatusCode::InternalServerError);
        }

        LOK_ASSERT_EQUAL_MESSAGE("Expected the retry to be the second upload", std::size_t(2),
                                 getCountPutFile());
        LOK_ASSERT_EQUAL_STR(SecondDocumentContent, getUploadedDocument());

        // A forced upload carries no timestamp, so the host takes it whatever it holds.
        const std::string wopiTimestamp = request.get("X-COOL-WOPI-Timestamp", std::string());
        LOK_ASSERT_MESSAGE("Expected the retry to be forced", wopiTimestamp.empty());

        LOK_ASSERT_STATE(_phase, Phase::WaitRetry);
        TRANSITION_STATE(_phase, Phase::Done);
        passTest("The retry after the failed upload is forced");

        return nullptr;
    }

    bool onFilterLOKitMessage(const std::shared_ptr<Message>& message) override
    {
        if (_forcedUploadRequested && message->firstTokenMatches("unocommandresult:") &&
            message->contains("\".uno:Save\""))
        {
            TST_LOG("The save made for the forced upload has ended");
            _forcedSaveEnded = true;
        }

        return false;
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("Doc (" << name(_phase) << "): [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);

        TRANSITION_STATE(_phase, Phase::WaitModifiedStatus);
        typeText("CCCC");

        return true;
    }

    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("Doc (" << name(_phase) << "): [" << message << ']');

        if (_phase == Phase::WaitModifiedStatus)
        {
            TRANSITION_STATE(_phase, Phase::WaitFirstUpload);
            WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");
        }
        else if (_phase == Phase::WaitSecondModifiedStatus)
        {
            TRANSITION_STATE(_phase, Phase::WaitRetry);
            TST_LOG("Asking for a forced upload while the first upload runs");
            _forcedUploadRequested = true;
            WSD_CMD("savetostorage force=1");
        }

        return true;
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                TST_LOG("Load: initWebsocket.");
                initWebsocket("/wopi/files/0?access_token=anything");

                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitFirstUpload:
            {
                if (_firstUploadStarted)
                {
                    TST_LOG("The first upload runs. Modifying the document again");
                    TRANSITION_STATE(_phase, Phase::WaitSecondModifiedStatus);
                    typeText("DDDD");
                }
                break;
            }
            case Phase::WaitLoadStatus:
            case Phase::WaitModifiedStatus:
            case Phase::WaitSecondModifiedStatus:
            case Phase::WaitRetry:
            case Phase::Done:
                break;
        }
    }
};

/// The edits made while a retry upload runs reach storage when the view closes before that retry
/// ends. With always_save_on_exit, we modify and save, and the host fails the upload. The host
/// takes its time to answer the retry. Meanwhile, we modify again and close the view without
/// saving. The save that closing the view makes ends while the retry still runs, so storage gets
/// a third upload once the retry ends, with both edits in it.
/// Modify, Save, (upload fails), (slow retry), Modify, Close -> Third upload with both edits.
class UnitWOPISaveDuringRetryUpload : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitModifiedStatus, WaitRetry,
               WaitSecondModifiedStatus, WaitDocClose)
    _phase;

    static constexpr auto OriginalDocumentContent = "Original contents";
    static constexpr auto FirstDocumentContent = "CCCCOriginal contents\n";
    static constexpr auto SecondDocumentContent = "CCCCDDDDOriginal contents\n";

    /// The retry of the first upload has reached the WOPI host.
    std::atomic<bool> _retryStarted;
    /// Set once the view is closed.
    std::atomic<bool> _viewClosed;
    /// Set when the save made by closing the view ends.
    std::atomic<bool> _exitSaveEnded;

    void typeText(const std::string& text)
    {
        std::shared_ptr<http::WebSocketSession> ws = getWebSocketAt(0);
        helpers::sendText(ws, text, getTestname());
    }

public:
    UnitWOPISaveDuringRetryUpload()
        : WopiTestServer("UnitWOPISaveDuringRetryUpload", OriginalDocumentContent)
        , _phase(Phase::Load)
        , _retryStarted(false)
        , _viewClosed(false)
        , _exitSaveEnded(false)
    {
        // The upload is held back on the WOPI host's own poll, so coolwsd keeps serving the
        // view while it waits.
        useOwnWopiHost();
        setTimeout(2min);
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);

        config.setBool("per_document.always_save_on_exit", true);
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& /*request*/) override
    {
        TST_LOG_SAFE("PutFile #" << getCountPutFile());

        if (getCountPutFile() == 1)
        {
            LOK_ASSERT_EQUAL_STR(FirstDocumentContent, getUploadedDocument());

            TST_LOG_SAFE("Failing the first upload");
            return std::make_unique<http::Response>(http::StatusCode::BadRequest);
        }

        if (getCountPutFile() == 2)
        {
            LOK_ASSERT_EQUAL_STR(FirstDocumentContent, getUploadedDocument());

            // Answer slowly, as a busy host would: the second edit, the closing of the view and
            // the save it makes all happen while the retry runs.
            _retryStarted = true;
            LOK_ASSERT_MESSAGE("Expected the closing view to save the document",
                               helpers::waitForFlag(_exitSaveEnded, 60s));
            TST_LOG_SAFE("Answering the retry now that the exit save has ended");
            return nullptr;
        }

        LOK_ASSERT_EQUAL_MESSAGE("Expected exactly three uploads", std::size_t(3),
                                 getCountPutFile());
        LOK_ASSERT_EQUAL_STR(SecondDocumentContent, getUploadedDocument());

        return nullptr;
    }

    bool onFilterLOKitMessage(const std::shared_ptr<Message>& message) override
    {
        if (_viewClosed && message->firstTokenMatches("unocommandresult:") &&
            message->contains("\".uno:Save\""))
        {
            TST_LOG("The save made by closing the view has ended");
            _exitSaveEnded = true;
        }

        return false;
    }

    void onDocBrokerDestroy(const std::string& docKey) override
    {
        TST_LOG("Document [" << docKey << "] closed after " << getCountPutFile() << " uploads");
        LOK_ASSERT_STATE(_phase, Phase::WaitDocClose);

        LOK_ASSERT_EQUAL_MESSAGE("Expected both edits to be uploaded",
                                 std::string(SecondDocumentContent), getFileContent());
        LOK_ASSERT_EQUAL_MESSAGE("Expected three uploads", std::size_t(3), getCountPutFile());

        passTest("The edits made during the retry reached storage after it");
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("Doc (" << name(_phase) << "): [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);

        TRANSITION_STATE(_phase, Phase::WaitModifiedStatus);
        typeText("CCCC");

        return true;
    }

    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("Doc (" << name(_phase) << "): [" << message << ']');

        if (_phase == Phase::WaitModifiedStatus)
        {
            TRANSITION_STATE(_phase, Phase::WaitRetry);
            WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");
        }
        else if (_phase == Phase::WaitSecondModifiedStatus)
        {
            // Close the view without saving.
            TRANSITION_STATE(_phase, Phase::WaitDocClose);
            TST_LOG("Closing the view while the retry runs");
            _viewClosed = true;
            deleteSocketAt(0);
        }

        return true;
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                TST_LOG("Load: initWebsocket.");
                initWebsocket("/wopi/files/0?access_token=anything");

                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitRetry:
            {
                if (_retryStarted)
                {
                    TST_LOG("The retry runs. Modifying the document again");
                    TRANSITION_STATE(_phase, Phase::WaitSecondModifiedStatus);
                    typeText("DDDD");
                }
                break;
            }
            case Phase::WaitLoadStatus:
            case Phase::WaitModifiedStatus:
            case Phase::WaitSecondModifiedStatus:
            case Phase::WaitDocClose:
                break;
        }
    }
};

/// A save whose upload is throttled after a failed upload reaches storage once a Save As
/// succeeds. We modify and save, and the host fails the upload. We modify and save again, and the
/// upload of that save waits for the throttle. A Save As then succeeds, and the saved document is
/// uploaded right after it, with both edits in it, long before the throttle ends.
/// Modify, Save, (upload fails), Modify, Save, (throttled), Save As -> Upload with both edits.
class UnitWOPIThrottledSaveAfterSaveAs : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitModifiedStatus, WaitFailedUpload,
               WaitSecondModifiedStatus, WaitSecondSave, WaitSaveAs, WaitUpload, Done)
    _phase;

    static constexpr auto OriginalDocumentContent = "Original contents";
    static constexpr auto FirstDocumentContent = "CCCCOriginal contents\n";
    static constexpr auto SecondDocumentContent = "CCCCDDDDOriginal contents\n";

    /// Set once the second save is asked for.
    std::atomic<bool> _secondSaveRequested;
    /// Set when the second save ends.
    std::atomic<bool> _secondSaveEnded;

    void typeText(const std::string& text)
    {
        std::shared_ptr<http::WebSocketSession> ws = getWebSocketAt(0);
        helpers::sendText(ws, text, getTestname());
    }

public:
    UnitWOPIThrottledSaveAfterSaveAs()
        : WopiTestServer("UnitWOPIThrottledSaveAfterSaveAs", OriginalDocumentContent)
        , _phase(Phase::Load)
        , _secondSaveRequested(false)
        , _secondSaveEnded(false)
    {
        setTimeout(1min);
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);

        // The upload after a failure waits longer than the test runs.
        config.setUInt("per_document.min_time_between_uploads_ms", 300000);
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& /*request*/) override
    {
        TST_LOG("PutFile #" << getCountPutFile());

        if (getCountPutFile() == 1)
        {
            LOK_ASSERT_EQUAL_STR(FirstDocumentContent, getUploadedDocument());

            TST_LOG("Failing the first upload");
            return std::make_unique<http::Response>(http::StatusCode::BadRequest);
        }

        LOK_ASSERT_EQUAL_MESSAGE("Expected the saved document to be the second upload",
                                 std::size_t(2), getCountPutFile());
        LOK_ASSERT_EQUAL_STR(SecondDocumentContent, getUploadedDocument());

        LOK_ASSERT_MESSAGE("Expected the upload to follow the Save As",
                           _phase == Phase::WaitSaveAs || _phase == Phase::WaitUpload);
        TRANSITION_STATE(_phase, Phase::Done);
        passTest("The throttled save was uploaded after the Save As");

        return nullptr;
    }

    bool onFilterLOKitMessage(const std::shared_ptr<Message>& message) override
    {
        if (_secondSaveRequested && message->firstTokenMatches("unocommandresult:") &&
            message->contains("\".uno:Save\""))
        {
            TST_LOG("The second save has ended");
            _secondSaveRequested = false;
            _secondSaveEnded = true;
        }

        return false;
    }

    bool onDocumentError(const std::string& message) override
    {
        TST_LOG("onDocumentError: [" << message << ']');
        LOK_ASSERT_MESSAGE("Expected the upload to fail",
                           message.starts_with("error: cmd=storage kind=savefailed"));
        LOK_ASSERT_STATE(_phase, Phase::WaitFailedUpload);

        TRANSITION_STATE(_phase, Phase::WaitSecondModifiedStatus);
        typeText("DDDD");

        return true;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (message.starts_with("saveas: url="))
        {
            TST_LOG("The Save As has succeeded: [" << message << ']');
            if (_phase == Phase::WaitSaveAs)
                TRANSITION_STATE(_phase, Phase::WaitUpload);
        }

        return false;
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("Doc (" << name(_phase) << "): [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);

        TRANSITION_STATE(_phase, Phase::WaitModifiedStatus);
        typeText("CCCC");

        return true;
    }

    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("Doc (" << name(_phase) << "): [" << message << ']');

        if (_phase == Phase::WaitModifiedStatus)
        {
            TRANSITION_STATE(_phase, Phase::WaitFailedUpload);
            WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");
        }
        else if (_phase == Phase::WaitSecondModifiedStatus)
        {
            TRANSITION_STATE(_phase, Phase::WaitSecondSave);
            _secondSaveRequested = true;
            WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");
        }

        return true;
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                TST_LOG("Load: initWebsocket.");
                initWebsocket("/wopi/files/0?access_token=anything");

                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitSecondSave:
            {
                if (_secondSaveEnded)
                {
                    TST_LOG("The upload of the second save is throttled. Saving as a copy");
                    TRANSITION_STATE(_phase, Phase::WaitSaveAs);
                    WSD_CMD("saveas url=wopi:///path/to/copy.odt");
                }
                break;
            }
            case Phase::WaitLoadStatus:
            case Phase::WaitModifiedStatus:
            case Phase::WaitFailedUpload:
            case Phase::WaitSecondModifiedStatus:
            case Phase::WaitSaveAs:
            case Phase::WaitUpload:
            case Phase::Done:
                break;
        }
    }
};

/// A forced save made while an upload connects still overwrites storage when the upload cannot
/// connect. We modify and save, and the name lookup of the host takes its time. Meanwhile, we
/// modify again and ask for a forced upload. The name lookup then fails, so the upload never
/// reaches the host, and the retry carries both edits and is forced.
/// Modify, Save, (slow connection), Modify, Force upload, (connection fails) -> Forced retry.
class UnitWOPIForcedSaveDuringFailedConnect : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitModifiedStatus, WaitConnect,
               WaitSecondModifiedStatus, WaitRetry, Done)
    _phase;

    static constexpr auto OriginalDocumentContent = "Original contents";
    static constexpr auto SecondDocumentContent = "CCCCDDDDOriginal contents\n";

    /// Set when the next name lookup is held back and then fails.
    std::atomic<bool> _holdNextLookup;
    /// The upload is connecting, with its name lookup held back.
    std::atomic<bool> _connectStarted;
    /// Set once the forced upload is asked for.
    std::atomic<bool> _forcedUploadRequested;
    /// Set when the save made for the forced upload ends.
    std::atomic<bool> _forcedSaveEnded;

    void typeText(const std::string& text)
    {
        std::shared_ptr<http::WebSocketSession> ws = getWebSocketAt(0);
        helpers::sendText(ws, text, getTestname());
    }

public:
    UnitWOPIForcedSaveDuringFailedConnect()
        : WopiTestServer("UnitWOPIForcedSaveDuringFailedConnect", OriginalDocumentContent)
        , _phase(Phase::Load)
        , _holdNextLookup(false)
        , _connectStarted(false)
        , _forcedUploadRequested(false)
        , _forcedSaveEnded(false)
    {
        setTimeout(2min);
    }

    void filterResolveDNS(std::string& query) override
    {
        if (!_holdNextLookup.exchange(false))
            return;

        // Resolve slowly, as a busy name server would: the second edit and the forced save both
        // happen while the upload connects.
        _connectStarted = true;
        LOK_ASSERT_MESSAGE("Expected the forced save to end",
                           helpers::waitForFlag(_forcedSaveEnded, 60s));
        TST_LOG_SAFE("Failing the name lookup now that the forced save has ended");

        // The .invalid domain never resolves.
        query = "something.invalid";
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& request) override
    {
        TST_LOG("PutFile #" << getCountPutFile());

        LOK_ASSERT_EQUAL_MESSAGE("Expected the retry to be the first upload to arrive",
                                 std::size_t(1), getCountPutFile());
        LOK_ASSERT_EQUAL_STR(SecondDocumentContent, getUploadedDocument());

        // A forced upload carries no timestamp, so the host takes it whatever it holds.
        const std::string wopiTimestamp = request.get("X-COOL-WOPI-Timestamp", std::string());
        LOK_ASSERT_MESSAGE("Expected the retry to be forced", wopiTimestamp.empty());

        LOK_ASSERT_STATE(_phase, Phase::WaitRetry);
        TRANSITION_STATE(_phase, Phase::Done);
        passTest("The retry after the failed connection is forced");

        return nullptr;
    }

    bool onFilterLOKitMessage(const std::shared_ptr<Message>& message) override
    {
        if (_forcedUploadRequested && message->firstTokenMatches("unocommandresult:") &&
            message->contains("\".uno:Save\""))
        {
            TST_LOG("The save made for the forced upload has ended");
            _forcedSaveEnded = true;
        }

        return false;
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("Doc (" << name(_phase) << "): [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);

        TRANSITION_STATE(_phase, Phase::WaitModifiedStatus);
        typeText("CCCC");

        return true;
    }

    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("Doc (" << name(_phase) << "): [" << message << ']');

        if (_phase == Phase::WaitModifiedStatus)
        {
            TRANSITION_STATE(_phase, Phase::WaitConnect);
            _holdNextLookup = true;
            WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");
        }
        else if (_phase == Phase::WaitSecondModifiedStatus)
        {
            TRANSITION_STATE(_phase, Phase::WaitRetry);
            TST_LOG("Asking for a forced upload while the first upload connects");
            _forcedUploadRequested = true;
            WSD_CMD("savetostorage force=1");
        }

        return true;
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                TST_LOG("Load: initWebsocket.");
                initWebsocket("/wopi/files/0?access_token=anything");

                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitConnect:
            {
                if (_connectStarted)
                {
                    TST_LOG("The first upload connects. Modifying the document again");
                    TRANSITION_STATE(_phase, Phase::WaitSecondModifiedStatus);
                    typeText("DDDD");
                }
                break;
            }
            case Phase::WaitLoadStatus:
            case Phase::WaitModifiedStatus:
            case Phase::WaitSecondModifiedStatus:
            case Phase::WaitRetry:
            case Phase::Done:
                break;
        }
    }
};

UnitBase** unit_create_wsd_multi(void)
{
    return new UnitBase* [8] { new UnitWOPISlow(), new UnitSuperfluousSaves(),
                               new UnitWOPISaveDuringUpload(),
                               new UnitWOPIForcedSaveDuringFailedUpload(),
                               new UnitWOPISaveDuringRetryUpload(),
                               new UnitWOPIThrottledSaveAfterSaveAs(),
                               new UnitWOPIForcedSaveDuringFailedConnect(), nullptr };
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
