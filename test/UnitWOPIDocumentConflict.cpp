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
 * Unit test for WOPI document conflict resolution.
 */

#include <config.h>

#include <WOPIUploadConflictCommon.hpp>
#include <wsd/COOLWSD.hpp>

#include <atomic>
#include <ctime>
#include <string>
#include <memory>

#include <Poco/Net/HTTPRequest.h>

#include <lokassert.hpp>

using namespace std::literals;

class UnitWOPIDocumentConflict : public WOPIUploadConflictCommon
{
    using Base = WOPIUploadConflictCommon;

    using Base::Phase;
    using Base::Scenario;

    using Base::ConflictingDocContent;
    using Base::ModifiedOriginalDocContent;
    using Base::OriginalDocContent;

public:
    UnitWOPIDocumentConflict()
        : Base("UnitWOPIDocumentConflict", OriginalDocContent)
    {
    }

    std::unique_ptr<http::Response>
    assertGetFileRequest(const Poco::Net::HTTPRequest& /*request*/) override
    {
        TST_LOG("Testing " << name(_scenario));
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);

        assertGetFileCount();

        return nullptr; // Success.
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& /*request*/) override
    {
        TST_LOG("Testing " << name(_scenario));
        LOK_ASSERT_STATE(_phase, Phase::WaitDocClose);

        assertPutFileCount();

        switch (_scenario)
        {
            case Scenario::Disconnect:
            case Scenario::SaveDiscard:
            case Scenario::CloseDiscard:
            case Scenario::VerifyOverwrite:
                LOK_ASSERT_FAIL("Unexpectedly overwritting the document in storage");
                break;
            case Scenario::SaveOverwrite:
                TST_LOG("Closing the document to verify its contents after reloading");
                WSD_CMD("closedocument");
                break;
        }

        return nullptr;
    }

    void onDocBrokerDestroy(const std::string& docKey) override
    {
        TST_LOG("Testing " << name(_scenario) << " with dockey [" << docKey << "] closed.");
        LOK_ASSERT_STATE(_phase, Phase::WaitDocClose);

        std::string expectedContents;
        switch (_scenario)
        {
            case Scenario::Disconnect:
                expectedContents = ConflictingDocContent; //TODO: save-as in this case.
                break;
            case Scenario::SaveDiscard:
                expectedContents = ConflictingDocContent;
                break;
            case Scenario::CloseDiscard:
                expectedContents = ConflictingDocContent;
                break;
            case Scenario::SaveOverwrite:
                expectedContents = ModifiedOriginalDocContent;
                break;
            case Scenario::VerifyOverwrite:
                expectedContents = OriginalDocContent;
                break;
        }

        LOK_ASSERT_EQUAL_MESSAGE("Unexpected contents in storage", expectedContents,
                                 getFileContent());

        Base::onDocBrokerDestroy(docKey);
    }
};

/// Simulate an upload timeout that precipitates a "conflict."
/// When the upload times out (i.e. takes longer than *we* expected),
/// there are really two outcomes: 1) the upload eventually was
/// successful (this case), and the document has been updated in storage,
/// or, 2) the upload fails (UnitConflictAfterTimeoutFailure), and the
/// document is not updated in storage. Either way, since we timed out, we
/// never know the result. In case #1, the modified timestamp in
/// storage would have changed, and any subsequent upload will fail,
/// since the timestamp that we will send with subsequent uploads,
/// which represents the expected last-modify date/time, will be invalid.
/// This test simulates this particular scenario and verifies that
/// we are able to recover gracefully from it.
class UnitConflictAfterTimeoutSuccess : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitModifiedStatus, WaitUploaded, WaitDestroy)
    _phase;

    std::atomic_int _uploadAttemptCount;

    static constexpr int ConnectionTimeoutSeconds = 1;

public:
    UnitConflictAfterTimeoutSuccess()
        : WopiTestServer("UnitConflictAfterTimeoutSuccess")
        , _phase(Phase::Load)
        , _uploadAttemptCount(0)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);

        // We intentionally fail uploading twice, so need at least 3 tries.
        config.setUInt("per_document.limit_store_failures", 3);
        config.setBool("per_document.always_save_on_exit", false);
        config.setUInt("net.connection_timeout_secs", ConnectionTimeoutSeconds); // Timeout quickly.
        config.setUInt("per_document.min_time_between_uploads_ms", 100); // Short retry interval.
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& request) override
    {
        ++_uploadAttemptCount;
        TST_LOG("PutFile: " << _uploadAttemptCount << ", Phase: " << name(_phase));

        const std::string wopiTimestamp = request.get("X-COOL-WOPI-Timestamp", std::string());
        LOK_ASSERT_MESSAGE("Unexpected forced upload", !wopiTimestamp.empty());

        if (_uploadAttemptCount == 1)
        {
            // First attempt, timeout.
            TST_LOG("PutFile: sleeping");
            sleep(ConnectionTimeoutSeconds); // Connection timeout.
            usleep(300'000); // Go over, to be certain we timed-out the upload.
            // Don't sleep for 2 x ConnectionTimeoutSeconds, as the
            // CheckFileInfo request may timeout, since we're stuck here.
        }

        // Success.
        TST_LOG("PutFile: returning success");
        return nullptr;
    }

    /// The document is loaded.
    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("Got: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);

        TRANSITION_STATE(_phase, Phase::WaitModifiedStatus);
        WSD_CMD("key type=input char=97 key=0");
        WSD_CMD("key type=up char=0 key=512");

        return true;
    }

    /// The document is modified. Save it.
    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("Got: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitModifiedStatus);

        TRANSITION_STATE(_phase, Phase::WaitUploaded);
        WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");

        return true;
    }

    void onDocumentUploaded(bool success) override
    {
        TST_LOG("Uploaded: " << (success ? "success" : "failure"));
        LOK_ASSERT_STATE(_phase, Phase::WaitUploaded);
        LOK_ASSERT_EQUAL_MESSAGE("Expected the first upload to fail", _uploadAttemptCount == 1,
                                 !success);

        if (success)
        {
            // We are done!
            TRANSITION_STATE(_phase, Phase::WaitDestroy);

            WSD_CMD("closedocument");
        }
    }

    // Wait for clean unloading.
    void onDocBrokerDestroy(const std::string& docKey) override
    {
        TST_LOG("Destroyed dockey [" << docKey << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitDestroy);

        passTest("Document uploaded on closing as expected.");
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
            case Phase::WaitLoadStatus:
            case Phase::WaitModifiedStatus:
            case Phase::WaitUploaded:
            case Phase::WaitDestroy:
                break;
        }
    }
};

/// Simulate an upload timeout that precipitates a "conflict."
/// When the upload times out (i.e. takes longer than *we* expected),
/// there are really two outcomes: 1) the upload eventually was
/// successful (UnitConflictAfterTimeoutSuccess), and the document
/// has been updated in storage, or, 2) the upload fails (this case),
/// and the document is not updated in storage. Either way, since we
/// timed out, we never know the result. In case #1, the modified
/// timestamp in storage would have changed, and any subsequent upload
/// will fail, since the timestamp that we will send with subsequent uploads,
/// which represents the expected last-modify date/time, will be invalid.
/// This test simulates this particular scenario and verifies that
/// we are able to recover gracefully from it.
class UnitConflictAfterTimeoutFailure : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitModifiedStatus, WaitUploaded, WaitDestroy)
    _phase;

    std::atomic_int _uploadAttemptCount;

    static constexpr int ConnectionTimeoutSeconds = 1;

public:
    UnitConflictAfterTimeoutFailure()
        : WopiTestServer("UnitConflictAfterTimeoutFailure")
        , _phase(Phase::Load)
        , _uploadAttemptCount(0)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);

        // We intentionally fail uploading twice, so need at least 3 tries.
        config.setUInt("per_document.limit_store_failures", 3);
        config.setBool("per_document.always_save_on_exit", false);
        config.setUInt("net.connection_timeout_secs", ConnectionTimeoutSeconds); // Timeout quickly.
        config.setUInt("per_document.min_time_between_uploads_ms", 100); // Short retry interval.
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& request) override
    {
        TST_LOG("PutFile: " << _uploadAttemptCount << ", Phase: " << name(_phase));

        const std::string wopiTimestamp = request.get("X-COOL-WOPI-Timestamp", std::string());
        LOK_ASSERT_MESSAGE("Unexpected forced upload", !wopiTimestamp.empty());

        // First attempt, timeout.
        TST_LOG("PutFile: sleeping");
        sleep(ConnectionTimeoutSeconds); // Connection timeout.
        usleep(300'000); // Go over, to be certain we timed-out the upload.
        // Don't sleep for 2 x ConnectionTimeoutSeconds, as the
        // CheckFileInfo request may timeout, since we're stuck here.

        // Simulate a conflict. Make the size different, otherwise
        // we can't yet detect same-size changes.
        // We do this after the first upload attempt (which will timeout)
        // because otherwise we would've not reached here and returned
        // 'conflict' sooner, in WopiTestServer::handleWopiUpload().
        TST_LOG("Simulating conflict in storage");
        setFileContent("Modified data in storage");

        // Fail.
        TST_LOG("PutFile: returning a bogus failure");
        return std::make_unique<http::Response>(http::StatusCode::InternalServerError);
    }

    /// The document is loaded.
    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("Got: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);

        TRANSITION_STATE(_phase, Phase::WaitModifiedStatus);
        WSD_CMD("key type=input char=97 key=0");
        WSD_CMD("key type=up char=0 key=512");

        return true;
    }

    /// The document is modified. Save it.
    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("Got: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitModifiedStatus);

        TRANSITION_STATE(_phase, Phase::WaitUploaded);
        WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");

        return true;
    }

    void onDocumentUploaded(bool success) override
    {
        TST_LOG("Uploaded #" << _uploadAttemptCount << ": " << (success ? "success" : "failure"));
        LOK_ASSERT_STATE(_phase, Phase::WaitUploaded);
        LOK_ASSERT_MESSAGE("Expected Phase::WaitUploaded or Phase::WaitDestroy",
                           _phase == Phase::WaitUploaded || _phase == Phase::WaitDestroy);
        // LOK_ASSERT_EQUAL_MESSAGE("Expected the first upload to fail", _uploadAttemptCount == 1,
        //                          !success);
    }

    bool onDocumentError(const std::string& message) override
    {
        TST_LOG("Testing " << name(_phase) << ": [" << message << ']');
        // LOK_ASSERT_STATE(_phase, Phase::WaitDocClose);

        ++_uploadAttemptCount;
        TST_LOG("uploadAttemptCount: " << _uploadAttemptCount);
        if (_uploadAttemptCount == 1)
        {
            LOK_ASSERT_MESSAGE("Expect only savefailed errors",
                               message.starts_with("error: cmd=storage kind=savefailed"));
        }
        else
        {
            // The conflict error may carry a trailing " errordetail=" token.
            LOK_ASSERT_MESSAGE("Expect only documentconflict errors",
                               message.starts_with("error: cmd=storage kind=documentconflict"));

            // We are done!
            TRANSITION_STATE(_phase, Phase::WaitDestroy);

            TST_LOG("Discarding own changes via closedocument");
            WSD_CMD("closedocument");
        }

        return true;
    }

    // Wait for clean unloading.
    void onDocBrokerDestroy(const std::string& docKey) override
    {
        TST_LOG("Destroyed dockey [" << docKey << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitDestroy);

        passTest("Document uploaded on closing as expected.");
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
            case Phase::WaitLoadStatus:
            case Phase::WaitModifiedStatus:
            case Phase::WaitUploaded:
            case Phase::WaitDestroy:
                break;
        }
    }
};

/// Simulate an upload timeout that precipitates a "conflict."
/// When the upload times out (i.e. takes longer than *we* expected),
/// there are really two outcomes: 1) the upload eventually was
/// successful (this case), and the document has been updated in storage,
/// or, 2) the upload fails (UnitConflictAfterTimeoutFailure), and the
/// document is not updated in storage. Either way, since we timed out, we
/// never know the result. In case #1, the modified timestamp in
/// storage would have changed, and any subsequent upload will fail,
/// since the timestamp that we will send with subsequent uploads,
/// which represents the expected last-modify date/time, will be invalid.
/// This test simulates this particular scenario and verifies that
/// we are able to recover gracefully from it.
class UnitConflictRecoveryTimeout : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitModifiedStatus, WaitUploaded, WaitDestroy)
    _phase;

    std::atomic_int _uploadAttemptCount;

    static constexpr int ConnectionTimeoutSeconds = 1;

public:
    UnitConflictRecoveryTimeout()
        : WopiTestServer("UnitConflictRecoveryTimeout")
        , _phase(Phase::Load)
        , _uploadAttemptCount(0)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);

        // We intentionally fail uploading twice, so need at least 3 tries.
        config.setUInt("per_document.limit_store_failures", 3);
        config.setBool("per_document.always_save_on_exit", false);
        config.setUInt("net.connection_timeout_secs", ConnectionTimeoutSeconds); // Timeout quickly.
        config.setUInt("per_document.min_time_between_uploads_ms", 100); // Short retry interval.
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& request) override
    {
        ++_uploadAttemptCount;
        TST_LOG("PutFile: " << _uploadAttemptCount << ", Phase: " << name(_phase));

        const std::string wopiTimestamp = request.get("X-COOL-WOPI-Timestamp", std::string());

        if (_uploadAttemptCount == 1)
        {
            LOK_ASSERT_MESSAGE("Unexpected forced upload", !wopiTimestamp.empty());

            // First attempt, timeout.
            TST_LOG("PutFile: sleeping");
            // Don't sleep for 2 x ConnectionTimeoutSeconds, as the
            // CheckFileInfo request may timeout, since we're stuck here.
            sleep(ConnectionTimeoutSeconds); // Connection timeout.
            usleep(300'000); // Go over, to be certain we timed-out the upload.
            TST_LOG("PutFile: woke up");
        }
        else
        {
            LOK_ASSERT_MESSAGE("Expected forced upload", wopiTimestamp.empty());
        }

        // Success.
        TST_LOG("PutFile: returning success");
        return nullptr;
    }

    virtual std::unique_ptr<http::Response>
    assertCheckFileInfoRequest(const Poco::Net::HTTPRequest& /*request*/) override
    {
        if (_uploadAttemptCount == 1)
        {
            // The CheckFileInfo following an upload timeout.
            // While we're "processing" the slow upload request, close the document.
            TRANSITION_STATE(_phase, Phase::WaitDestroy);
            WSD_CMD("closedocument");

            TST_LOG("CheckFileInfo: sleeping");
            sleep(ConnectionTimeoutSeconds); // Connection timeout.
            usleep(300'000); // Go over, to be certain we timed-out the upload.
            TST_LOG("CheckFileInfo: woke up");
        }

        return nullptr; // Success.
    }

    /// The document is loaded.
    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("Got: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);

        TRANSITION_STATE(_phase, Phase::WaitModifiedStatus);
        WSD_CMD("key type=input char=97 key=0");
        WSD_CMD("key type=up char=0 key=512");

        return true;
    }

    /// The document is modified. Save it.
    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("Got: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitModifiedStatus);

        TRANSITION_STATE(_phase, Phase::WaitUploaded);
        WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");

        return true;
    }

    void onDocumentUploaded(bool success) override
    {
        TST_LOG("Uploaded: " << (success ? "success" : "failure"));
        LOK_ASSERT(_phase == Phase::WaitUploaded || _phase == Phase::WaitDestroy);
        LOK_ASSERT_EQUAL_MESSAGE("Expected the first upload to fail", _uploadAttemptCount == 1,
                                 !success);
    }

    // Wait for clean unloading.
    void onDocBrokerDestroy(const std::string& docKey) override
    {
        TST_LOG("Destroyed dockey [" << docKey << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitDestroy);

        passTest("Document uploaded on closing as expected.");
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
            case Phase::WaitLoadStatus:
            case Phase::WaitModifiedStatus:
            case Phase::WaitUploaded:
            case Phase::WaitDestroy:
                break;
        }
    }
};

/// A CheckFileInfo prefetched before our own save carries the older pre-save time.
/// A joining view served that time must load without a spurious document conflict, and a
/// later save must still upload rather than being rejected by storage as a stale timestamp.
class UnitWOPIStaleCheckFileInfo : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitViewLoaded, WaitModified, WaitUpload, WaitSecondView,
               WaitSecondModified, WaitSecondUpload, Done)
    _phase;

    /// The last-modified time reported before the upload, replayed as a stale prefetch.
    std::string _staleModifiedTime;
    bool _injectedStale = false;
    std::size_t _checkFileInfoBeforeSecondView = 0;

public:
    UnitWOPIStaleCheckFileInfo()
        : WopiTestServer("UnitWOPIStaleCheckFileInfo")
        , _phase(Phase::Load)
    {
        setTimeout(60s);
    }

    void configCheckFileInfo(const Poco::Net::HTTPRequest& /*request*/,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        if (_staleModifiedTime.empty())
        {
            // The first view's prefetch, before the upload. Remember the time so it can be
            // replayed later as a result fetched before our own save.
            _staleModifiedTime = fileInfo->getValue<std::string>("LastModifiedTime");
        }
        else if (_phase == Phase::WaitSecondView && !_injectedStale)
        {
            // The second view's prefetch. Answer with the pre-upload time, standing in for a
            // result fetched before our own save moved the stored time on.
            fileInfo->set("LastModifiedTime", _staleModifiedTime);
            _injectedStale = true;
        }
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitViewLoaded);
        TRANSITION_STATE(_phase, Phase::WaitModified);

        // Modify the first view so the next save uploads and advances the stored time.
        WSD_CMD_BY_CONNECTION_INDEX(0, "key type=input char=97 key=0");
        WSD_CMD_BY_CONNECTION_INDEX(0, "key type=up char=0 key=512");
        return true;
    }

    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("onDocumentModified: [" << message << ']');

        if (_phase == Phase::WaitModified)
        {
            TRANSITION_STATE(_phase, Phase::WaitUpload);
            WSD_CMD_BY_CONNECTION_INDEX(0, "save dontTerminateEdit=0 dontSaveIfUnmodified=0");
        }
        else if (_phase == Phase::WaitSecondModified)
        {
            // The second modification, after the stale view has joined.
            TRANSITION_STATE(_phase, Phase::WaitSecondUpload);
            WSD_CMD_BY_CONNECTION_INDEX(0, "save dontTerminateEdit=0 dontSaveIfUnmodified=0");
        }

        // A modified notification reaches every joined view, so this fires more than once
        // after the second view arrives. Only the first one for each phase does the work.
        return true;
    }

    void onDocumentUploaded(bool success) override
    {
        TST_LOG("onDocumentUploaded: success=" << success);

        if (_phase == Phase::WaitSecondUpload)
        {
            // The save after the stale join must reach storage. If the stale prefetch time is
            // still held as the storage timestamp, it is sent as the precondition and storage
            // rejects the upload with COOLStatusCode 1010.
            LOK_ASSERT_MESSAGE("A save after a stale prefetch must still upload", success);
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("Second view joined and a later save still uploaded");
            return;
        }

        LOK_ASSERT_STATE(_phase, Phase::WaitUpload);
        LOK_ASSERT_MESSAGE("Expected the first view's save to upload", success);
        TRANSITION_STATE(_phase, Phase::WaitSecondView);

        _checkFileInfoBeforeSecondView = getCountCheckFileInfo();

        // Join a second view. Its prefetch is answered with the stale pre-upload time.
        TST_LOG("Joining a second view");
        addWebSocket();
        WSD_CMD_BY_CONNECTION_INDEX(1, "load url=" + getWopiSrc());
    }

    bool onFilterSendWebSocketMessage(std::string_view data, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        // A stale prefetch reaches the client either as an "error: ... kind=documentconflict"
        // frame or, when it happens as the view joins, as a "close: documentconflict". Neither
        // should appear.
        LOK_ASSERT_MESSAGE("A stale prefetch must not raise a document conflict: [" +
                               std::string(data) + ']',
                           data.find("documentconflict") == std::string_view::npos);
        return false;
    }

    bool onViewLoaded(const std::string& message) override
    {
        TST_LOG("onViewLoaded: [" << message << ']');
        if (_phase != Phase::WaitSecondView)
            return false;

        TRANSITION_STATE(_phase, Phase::WaitSecondModified);

        // The stale prefetch is accepted as an earlier time of our own document, so the join
        // makes only the one prefetch CheckFileInfo request and no second fetch.
        LOK_ASSERT_EQUAL(static_cast<std::size_t>(1),
                         getCountCheckFileInfo() - _checkFileInfoBeforeSecondView);

        // Modify the first view again. The following save must still upload; it fails if the
        // stale prefetch time is still held as the precondition for the next upload.
        WSD_CMD_BY_CONNECTION_INDEX(0, "key type=input char=98 key=0");
        WSD_CMD_BY_CONNECTION_INDEX(0, "key type=up char=0 key=512");
        return true;
    }

    void invokeWSDTest() override
    {
        if (_phase == Phase::Load)
        {
            TRANSITION_STATE(_phase, Phase::WaitViewLoaded);

            initWebsocket("/wopi/files/0?access_token=anything");
            WSD_CMD_BY_CONNECTION_INDEX(0, "load url=" + getWopiSrc());
        }
    }
};

/// This test that we don't fail the upload if we get no JSON payload on PutFile.
/// This happens when using sharepoint.
class UnitPutFileNoJSON : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitModifiedStatus, WaitUploaded,
               WaitSecondModifiedStatus, WaitSecondUploaded, Done)
    _phase;

public:
    UnitPutFileNoJSON()
        : WopiTestServer("UnitPutFileNoJSON")
        , _phase(Phase::Load)
    {
        _dontSendJSONOnPutFile = true;
        setTimeout(60s);
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);
        TRANSITION_STATE(_phase, Phase::WaitModifiedStatus);

        // Modify the view so the next save uploads and advances the stored time.
        WSD_CMD_BY_CONNECTION_INDEX(0, "key type=input char=97 key=0");
        WSD_CMD_BY_CONNECTION_INDEX(0, "key type=up char=0 key=512");
        return true;
    }

    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("onDocumentModified: [" << message << ']');

        if (_phase == Phase::WaitModifiedStatus)
        {
            TRANSITION_STATE(_phase, Phase::WaitUploaded);
            WSD_CMD_BY_CONNECTION_INDEX(0, "save dontTerminateEdit=0 dontSaveIfUnmodified=0");
        }
        else if (_phase == Phase::WaitSecondModifiedStatus)
        {
            TRANSITION_STATE(_phase, Phase::WaitSecondUploaded);
            WSD_CMD_BY_CONNECTION_INDEX(0, "save dontTerminateEdit=0 dontSaveIfUnmodified=0");
        }
        else
        {
            LOK_ASSERT_MESSAGE("state is neither Phase::WaitModifiedStatus nor Phase::WaitSecondModifiedStatus", false);
        }

        // A modified notification reaches every modification, so this fires more than once
        return true;
    }

    void onDocumentUploaded(bool success) override
    {
        TST_LOG("onDocumentUploaded: success=" << success);

        if (_phase == Phase::WaitUploaded)
        {
            LOK_ASSERT_MESSAGE("Upload should be successful", success);
            TRANSITION_STATE(_phase, Phase::WaitSecondModifiedStatus);

            // Modify the view again so the next save uploads and advances the stored time.
            WSD_CMD_BY_CONNECTION_INDEX(0, "key type=input char=97 key=0");
            WSD_CMD_BY_CONNECTION_INDEX(0, "key type=up char=0 key=512");
            return;
        }
        else if (_phase == Phase::WaitSecondUploaded)
        {
            LOK_ASSERT_MESSAGE("Second upload should be successful", success);
            TRANSITION_STATE(_phase, Phase::Done);
            return;
        }

        LOK_ASSERT_MESSAGE("state is neither Phase::WaitUploaded nor Phase::WaitSecondUploaded",
                           (_phase != Phase::WaitUploaded) && (_phase != Phase::WaitSecondUploaded));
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
            case Phase::WaitLoadStatus:
            case Phase::WaitModifiedStatus:
            case Phase::WaitUploaded:
            case Phase::WaitSecondModifiedStatus:
            case Phase::WaitSecondUploaded:
                break;
            case Phase::Done:
                passTest("No conflict triggered with an empty JSON reply.");
                break;
        }
    }
};

/// A forced upload stores the document as it is at that moment: when no save has written a file
/// yet, and when the last saved file is older than the last edit.
class UnitOverwriteAfterEdit : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitModifiedStatus, WaitFirstOverwrite,
               WaitSecondModifiedStatus, WaitSecondOverwrite, Done)
    _phase;

    static constexpr auto OriginalDocContent = "Original contents";
    static constexpr auto ConflictingDocContent = "Modified in-storage contents";
    static constexpr auto FirstOverwriteDocContent = "aOriginal contents\n";
    static constexpr auto SecondOverwriteDocContent = "abOriginal contents\n";

public:
    UnitOverwriteAfterEdit()
        : WopiTestServer("UnitOverwriteAfterEdit", OriginalDocContent)
        , _phase(Phase::Load)
    {
        setTimeout(60s);
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);
        TRANSITION_STATE(_phase, Phase::WaitModifiedStatus);

        // Type 'a'.
        WSD_CMD("key type=input char=97 key=0");
        WSD_CMD("key type=up char=0 key=512");
        return true;
    }

    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("onDocumentModified: [" << message << ']');
        if (_phase == Phase::WaitModifiedStatus)
        {
            TST_LOG("Changing document contents in storage, then overwriting with no save before");
            setFileContent(ConflictingDocContent);

            TRANSITION_STATE(_phase, Phase::WaitFirstOverwrite);
            WSD_CMD("savetostorage force=1");
        }
        else if (_phase == Phase::WaitSecondModifiedStatus)
        {
            TST_LOG("Overwriting again with no save in between");
            TRANSITION_STATE(_phase, Phase::WaitSecondOverwrite);
            WSD_CMD("savetostorage force=1");
        }

        return true;
    }

    void onDocumentUploaded(bool success) override
    {
        TST_LOG("onDocumentUploaded: success=" << success);
        if (_phase != Phase::WaitFirstOverwrite && _phase != Phase::WaitSecondOverwrite)
            return;

        LOK_ASSERT_MESSAGE("Expected the overwrite to succeed", success);

        if (_phase == Phase::WaitFirstOverwrite)
        {
            LOK_ASSERT_EQUAL_MESSAGE("Unexpected contents in storage",
                                     std::string(FirstOverwriteDocContent), getFileContent());
            TRANSITION_STATE(_phase, Phase::WaitSecondModifiedStatus);

            // Type 'b'.
            WSD_CMD("key type=input char=98 key=0");
            WSD_CMD("key type=up char=0 key=512");
        }
        else
        {
            LOK_ASSERT_EQUAL_MESSAGE("Unexpected contents in storage",
                                     std::string(SecondOverwriteDocContent), getFileContent());
            TRANSITION_STATE(_phase, Phase::Done);
        }
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                initWebsocket("/wopi/files/0?access_token=anything");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitLoadStatus:
            case Phase::WaitModifiedStatus:
            case Phase::WaitFirstOverwrite:
            case Phase::WaitSecondModifiedStatus:
            case Phase::WaitSecondOverwrite:
                break;
            case Phase::Done:
                passTest("Each overwrite stored the document with the last edit.");
                break;
        }
    }
};

/// An Overwrite while the CheckFileInfo after a failed upload is unanswered.
///
/// When storage is unchanged, the upload after the CheckFileInfo is forced, and a save of a later
/// edit uploads as usual, with the storage timestamp. When storage changed, the user is asked
/// again, and after a Cancel a save of a later edit uploads nothing and asks again.
class UnitOverwriteDuringCheckFileInfo : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitModifiedStatus, WaitFailedUpload,
               WaitCheckFileInfo, SendOverwrite, WaitOverwrite, WaitForcedUpload, WaitConflict,
               WaitSecondModifiedStatus, WaitSecondUpload, WaitConflictAgain, Done)
    _phase;

    static constexpr auto SecondEditDocContent = "abOriginal contents\n";

    /// Whether somebody else writes the file in storage before the held CheckFileInfo is
    /// answered.
    const bool _storageChanged;

    /// The members below belong to the thread of the host.
    std::weak_ptr<StreamSocket> _heldSocket;
    std::string _heldUri;

    /// Whether the last PutFile had no timestamp, so it replaced the file in storage whatever
    /// storage held.
    std::atomic<bool> _lastUploadForced;

public:
    explicit UnitOverwriteDuringCheckFileInfo(bool storageChanged)
        : WopiTestServer(storageChanged ? "UnitOverwriteDuringCheckFileInfoConflict"
                                        : "UnitOverwriteDuringCheckFileInfo",
                         "Original contents")
        , _phase(Phase::Load)
        , _storageChanged(storageChanged)
        , _lastUploadForced(false)
    {
        setTimeout(60s);
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);

        config.setInt("per_document.idlesave_duration_secs", 0);
        config.setInt("per_document.autosave_duration_secs", 0);
        config.setUInt("per_document.limit_store_failures", 5);
        config.setUInt("per_document.min_time_between_uploads_ms", 100);
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& request) override
    {
        _lastUploadForced = request.get("X-COOL-WOPI-Timestamp", std::string()).empty();
        TST_LOG("PutFile in phase " << name(_phase) << ", forced: " << _lastUploadForced);

        if (_phase == Phase::WaitFailedUpload)
            return std::make_unique<http::Response>(http::StatusCode::InternalServerError);

        return nullptr;
    }

    bool handleCheckFileInfoRequest(const Poco::Net::HTTPRequest& request,
                                    const std::shared_ptr<StreamSocket>& socket) override
    {
        if (_phase == Phase::WaitCheckFileInfo)
        {
            // The host answers the CheckFileInfo after the failed upload only once the Overwrite
            // has been handled.
            TST_LOG("Holding the CheckFileInfo answer");
            _heldSocket = socket;
            _heldUri = request.getURI();
            TRANSITION_STATE(_phase, Phase::SendOverwrite);
            return true;
        }

        return WopiTestServer::handleCheckFileInfoRequest(request, socket);
    }

    /// The thread of the host answers the held CheckFileInfo, with what storage holds now.
    void releaseCheckFileInfo()
    {
        COOLWSD::getWebServerPoll()->addCallback(
            [this]
            {
                // The size differs from the size of the failed upload, so coolwsd cannot take
                // this version for its own.
                if (_storageChanged)
                    setFileContent("Somebody else changed the document in storage\n");

                if (std::shared_ptr<StreamSocket> socket = _heldSocket.lock())
                {
                    TST_LOG("Answering the held CheckFileInfo");
                    const Poco::Net::HTTPRequest request(Poco::Net::HTTPRequest::HTTP_GET,
                                                         _heldUri,
                                                         Poco::Net::HTTPMessage::HTTP_1_1);
                    socket->sendAndShutdown(*makeCheckFileInfoResponse(request));
                }
            });
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);
        TRANSITION_STATE(_phase, Phase::WaitModifiedStatus);

        // Type 'a'.
        WSD_CMD("key type=input char=97 key=0");
        WSD_CMD("key type=up char=0 key=512");
        return true;
    }

    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("onDocumentModified: [" << message << ']');
        if (_phase == Phase::WaitModifiedStatus)
        {
            TRANSITION_STATE(_phase, Phase::WaitFailedUpload);
            WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");
        }
        else if (_phase == Phase::WaitSecondModifiedStatus)
        {
            if (_storageChanged)
                TRANSITION_STATE(_phase, Phase::WaitConflictAgain);
            else
                TRANSITION_STATE(_phase, Phase::WaitSecondUpload);

            WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");
        }

        return true;
    }

    bool onDocumentSaved(const std::string& message, bool success,
                         const std::string& /*result*/) override
    {
        TST_LOG("onDocumentSaved: success=" << success << " [" << message << ']');
        if (_phase == Phase::WaitOverwrite)
        {
            // The save of the Overwrite has written the file to upload.
            if (_storageChanged)
                TRANSITION_STATE(_phase, Phase::WaitConflict);
            else
                TRANSITION_STATE(_phase, Phase::WaitForcedUpload);

            releaseCheckFileInfo();
        }

        return false;
    }

    void onDocumentUploaded(bool success) override
    {
        TST_LOG("onDocumentUploaded: success=" << success << " in phase " << name(_phase));
        if (_phase == Phase::WaitFailedUpload)
        {
            LOK_ASSERT_MESSAGE("Expected the first upload to fail", !success);
            TRANSITION_STATE(_phase, Phase::WaitCheckFileInfo);
        }
        else if (_phase == Phase::WaitForcedUpload)
        {
            LOK_ASSERT_MESSAGE("Expected the upload of the Overwrite to succeed", success);
            LOK_ASSERT_MESSAGE("Expected the upload of the Overwrite to be forced",
                               _lastUploadForced);
            typeSecondEdit();
        }
        else if (_phase == Phase::WaitSecondUpload && getFileContent() == SecondEditDocContent)
        {
            LOK_ASSERT_MESSAGE("Expected the upload of the second edit to succeed", success);
            LOK_ASSERT_MESSAGE("Expected the upload of the second edit not to be forced",
                               !_lastUploadForced);
            TRANSITION_STATE(_phase, Phase::Done);
        }
        else if (_phase == Phase::WaitConflict || _phase == Phase::WaitSecondModifiedStatus
                 || _phase == Phase::WaitConflictAgain)
        {
            LOK_ASSERT_FAIL("Expected no upload while the conflict is unresolved, but got one "
                            "in phase " << name(_phase) << ", forced: " << _lastUploadForced);
        }
    }

    bool onDocumentError(const std::string& message) override
    {
        TST_LOG("onDocumentError: [" << message << ']');
        if (_phase == Phase::WaitConflict || _phase == Phase::WaitConflictAgain)
        {
            LOK_ASSERT_MESSAGE("Expected a documentconflict error",
                               message.starts_with("error: cmd=storage kind=documentconflict"));

            // The user picks Cancel, which sends nothing to the server.
            if (_phase == Phase::WaitConflict)
                typeSecondEdit();
            else
                TRANSITION_STATE(_phase, Phase::Done);
        }

        return false;
    }

    void typeSecondEdit()
    {
        TRANSITION_STATE(_phase, Phase::WaitSecondModifiedStatus);

        // Type 'b'.
        WSD_CMD("key type=input char=98 key=0");
        WSD_CMD("key type=up char=0 key=512");
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                initWebsocket("/wopi/files/0?access_token=anything");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::SendOverwrite:
            {
                TRANSITION_STATE(_phase, Phase::WaitOverwrite);
                WSD_CMD("savetostorage force=1");
                break;
            }
            case Phase::WaitLoadStatus:
            case Phase::WaitModifiedStatus:
            case Phase::WaitFailedUpload:
            case Phase::WaitCheckFileInfo:
            case Phase::WaitOverwrite:
            case Phase::WaitForcedUpload:
            case Phase::WaitConflict:
            case Phase::WaitSecondModifiedStatus:
            case Phase::WaitSecondUpload:
            case Phase::WaitConflictAgain:
                break;
            case Phase::Done:
                passTest(_storageChanged
                             ? "After a Cancel, the save of a later edit asked again."
                             : "The Overwrite was forced and the later edit was not.");
                break;
        }
    }
};

/// After an Overwrite whose upload fails, the user is asked again and picks Cancel. Nobody writes
/// the file in between. The upload when the last view closes, with always_save_on_exit, carries
/// the storage timestamp.
class UnitCancelAfterFailedOverwrite : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitModifiedStatus, WaitFirstConflict,
               WaitForcedUpload, WaitSecondConflict, WaitExitUpload, WaitDestroy)
    _phase;

public:
    UnitCancelAfterFailedOverwrite()
        : WopiTestServer("UnitCancelAfterFailedOverwrite", "Original contents")
        , _phase(Phase::Load)
    {
        setTimeout(60s);
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);

        config.setInt("per_document.idlesave_duration_secs", 0);
        config.setInt("per_document.autosave_duration_secs", 0);
        config.setUInt("per_document.limit_store_failures", 5);
        config.setUInt("per_document.min_time_between_uploads_ms", 100);
        config.setBool("per_document.always_save_on_exit", true);
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& request) override
    {
        const bool forced = request.get("X-COOL-WOPI-Timestamp", std::string()).empty();
        TST_LOG("PutFile in phase " << name(_phase) << ", forced: " << forced);

        // The host answers an upload with an older timestamp with a conflict before it comes here,
        // so only a forced upload arrives while storage holds the version of somebody else.
        switch (_phase)
        {
            case Phase::WaitForcedUpload:
            {
                LOK_ASSERT_MESSAGE("Expected the upload of the Overwrite to be forced", forced);

                // This upload fails. Storage still holds the version of somebody else, so the
                // CheckFileInfo after the failure reports a conflict again.
                TRANSITION_STATE(_phase, Phase::WaitSecondConflict);
                return std::make_unique<http::Response>(http::StatusCode::InternalServerError);
            }
            case Phase::WaitExitUpload:
                LOK_ASSERT_FAIL("Expected the upload on exit after a Cancel not to be forced");
                break;
            case Phase::Load:
            case Phase::WaitLoadStatus:
            case Phase::WaitModifiedStatus:
            case Phase::WaitFirstConflict:
            case Phase::WaitSecondConflict:
            case Phase::WaitDestroy:
                LOK_ASSERT_FAIL("Unexpected upload in phase " << name(_phase));
                break;
        }

        return nullptr;
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);
        TRANSITION_STATE(_phase, Phase::WaitModifiedStatus);

        // Type 'a'.
        WSD_CMD("key type=input char=97 key=0");
        WSD_CMD("key type=up char=0 key=512");
        return true;
    }

    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("onDocumentModified: [" << message << ']');
        if (_phase == Phase::WaitModifiedStatus)
        {
            // Somebody else writes the file before our first upload.
            setFileContent("Somebody else changed the document in storage\n");
            TRANSITION_STATE(_phase, Phase::WaitFirstConflict);
            WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");
        }

        return true;
    }

    bool onDocumentError(const std::string& message) override
    {
        TST_LOG("onDocumentError in phase " << name(_phase) << ": [" << message << ']');
        if (!message.starts_with("error: cmd=storage kind=documentconflict"))
            return false;

        if (_phase == Phase::WaitFirstConflict)
        {
            TRANSITION_STATE(_phase, Phase::WaitForcedUpload);
            WSD_CMD("savetostorage force=1");
        }
        else if (_phase == Phase::WaitSecondConflict)
        {
            // The user picks Cancel, which sends nothing to the server, and closes the document.
            TRANSITION_STATE(_phase, Phase::WaitExitUpload);
            deleteSocketAt(0);
        }

        return false;
    }

    bool onDataLoss(const std::string& reason) override
    {
        // The host refuses the upload on exit as a conflict, because it carries the timestamp of
        // the load. Storage keeps the version of somebody else.
        TST_LOG("onDataLoss in phase " << name(_phase) << ": " << reason);
        LOK_ASSERT_STATE(_phase, Phase::WaitExitUpload);
        TRANSITION_STATE(_phase, Phase::WaitDestroy);
        return false;
    }

    void onDocBrokerDestroy(const std::string& docKey) override
    {
        TST_LOG("Destroyed dockey [" << docKey << "] in phase " << name(_phase));
        LOK_ASSERT_STATE(_phase, Phase::WaitDestroy);

        passTest("The upload on exit after a Cancel carried the storage timestamp.");
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                initWebsocket("/wopi/files/0?access_token=anything");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitLoadStatus:
            case Phase::WaitModifiedStatus:
            case Phase::WaitFirstConflict:
            case Phase::WaitForcedUpload:
            case Phase::WaitSecondConflict:
            case Phase::WaitExitUpload:
            case Phase::WaitDestroy:
                break;
        }
    }
};

/// A Save As made while a conflict waits for the user's answer leaves the document in storage as
/// it is. The next upload of the document is the user's answer, an overwrite that carries the edit
/// made after the Save As.
class UnitSaveAsDuringConflict : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitModifiedStatus, WaitConflict, WaitSaveAs,
               WaitSecondModifiedStatus, WaitOverwrite, Done)
    _phase;

    static constexpr auto OriginalDocContent = "Original contents";
    static constexpr auto ConflictingDocContent = "Modified in-storage contents";
    static constexpr auto OverwriteDocContent = "abOriginal contents\n";

public:
    UnitSaveAsDuringConflict()
        : WopiTestServer("UnitSaveAsDuringConflict", OriginalDocContent)
        , _phase(Phase::Load)
    {
        setTimeout(60s);
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& request) override
    {
        // The host answers an upload with an old timestamp with a conflict before it gets here.
        TST_LOG("PutFile #" << getCountPutFile() << ", Phase: " << name(_phase));
        LOK_ASSERT_EQUAL_MESSAGE("Expected the overwrite to be the next upload of the document",
                                 std::string(OverwriteDocContent), getUploadedDocument());
        LOK_ASSERT_EQUAL_MESSAGE("Expected the overwrite to be the second upload of the document",
                                 std::size_t(2), getCountPutFile());
        LOK_ASSERT_MESSAGE("Expected the overwrite to be forced",
                           request.get("X-COOL-WOPI-Timestamp", std::string()).empty());
        LOK_ASSERT_STATE(_phase, Phase::WaitOverwrite);
        return nullptr;
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);
        TRANSITION_STATE(_phase, Phase::WaitModifiedStatus);

        // Type 'a'.
        WSD_CMD("key type=input char=97 key=0");
        WSD_CMD("key type=up char=0 key=512");
        return true;
    }

    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("onDocumentModified: [" << message << ']');
        if (_phase == Phase::WaitModifiedStatus)
        {
            TST_LOG("Changing document contents in storage, then saving");
            setFileContent(ConflictingDocContent);

            TRANSITION_STATE(_phase, Phase::WaitConflict);
            WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");
        }
        else if (_phase == Phase::WaitSecondModifiedStatus)
        {
            TST_LOG("Overwriting the document in storage");
            TRANSITION_STATE(_phase, Phase::WaitOverwrite);
            WSD_CMD("savetostorage force=1");
        }

        return true;
    }

    bool onDocumentError(const std::string& message) override
    {
        TST_LOG("onDocumentError: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitConflict);
        LOK_ASSERT_MESSAGE("Expected a documentconflict error",
                           message.starts_with("error: cmd=storage kind=documentconflict"));

        TRANSITION_STATE(_phase, Phase::WaitSaveAs);
        WSD_CMD("saveas url=wopi:///path/to/copy.odt");
        return true;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (_phase == Phase::WaitSaveAs && message.starts_with("saveas: url="))
        {
            TST_LOG("Saved as a copy, typing again");
            TRANSITION_STATE(_phase, Phase::WaitSecondModifiedStatus);

            // Type 'b'.
            WSD_CMD("key type=input char=98 key=0");
            WSD_CMD("key type=up char=0 key=512");
        }

        return false;
    }

    void onDocumentUploaded(bool success) override
    {
        TST_LOG("onDocumentUploaded: success=" << success << ", Phase: " << name(_phase));
        if (_phase != Phase::WaitOverwrite)
            return;

        LOK_ASSERT_MESSAGE("Expected the overwrite to succeed", success);
        LOK_ASSERT_EQUAL_MESSAGE("Unexpected contents in storage",
                                 std::string(OverwriteDocContent), getFileContent());
        TRANSITION_STATE(_phase, Phase::Done);
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

                initWebsocket("/wopi/files/0?access_token=anything");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitLoadStatus:
            case Phase::WaitModifiedStatus:
            case Phase::WaitConflict:
            case Phase::WaitSaveAs:
            case Phase::WaitSecondModifiedStatus:
            case Phase::WaitOverwrite:
                break;
            case Phase::Done:
                passTest("The Save As left the document in storage to the user's answer.");
                break;
        }
    }
};

UnitBase** unit_create_wsd_multi(void)
{
    return new UnitBase*[12]{ new UnitConflictRecoveryTimeout(), new UnitWOPIDocumentConflict(),
                              new UnitConflictAfterTimeoutSuccess(),
                              new UnitConflictAfterTimeoutFailure(),
                              new UnitWOPIStaleCheckFileInfo(),
                              new UnitPutFileNoJSON(), new UnitOverwriteAfterEdit(),
                              new UnitOverwriteDuringCheckFileInfo(/*storageChanged=*/false),
                              new UnitOverwriteDuringCheckFileInfo(/*storageChanged=*/true),
                              new UnitCancelAfterFailedOverwrite(), new UnitSaveAsDuringConflict(),
                              nullptr };
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
