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
 * Unit tests for the file plugin that documents pass through between WOPI storage and the kit.
 */

#include <config.h>

#include <WopiTestServer.hpp>

#include <common/Common.hpp>
#include <common/FileUtil.hpp>
#include <common/JailUtil.hpp>
#include <common/Log.hpp>
#include <common/Unit.hpp>
#include <helpers.hpp>
#include <lokassert.hpp>
#include <test/SecurityLabelTest.hpp>
#include <wsd/ClientSession.hpp>

#include <Poco/JSON/Object.h>
#include <Poco/Net/HTTPRequest.h>
#include <Poco/Util/LayeredConfiguration.h>

#include <atomic>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <mutex>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <unistd.h>

namespace
{
/// The first line test/data/file-plugin-marker takes off documents going in and puts back on
/// documents going out.
constexpr std::string_view Marker = "COOL-FILE-PLUGIN-TEST";

/// Makes documents pass through the file plugin at path.
void useFilePlugin(Poco::Util::LayeredConfiguration& config, const std::string& path)
{
    EnableExperimental = true;
    config.setString("storage.wopi.file_plugin.path", path);
}

/// The document in storage, as the marker plugin wants it.
std::string markedDocument() { return std::string(Marker) + "\nHello, world\n"; }

/// The state of the sign-in that message, a "signin: " one, asks the client for, or empty.
std::string signInState(const std::string_view message)
{
    const std::size_t start = message.find("state=");
    if (start == std::string_view::npos)
        return std::string();

    const std::string_view state = message.substr(start + 6);
    return std::string(state.substr(0, state.find(' ')));
}
} // namespace

/// Loads, modifies and saves a document through test/data/file-plugin-marker: the kit must get
/// the document without the marker, and storage must get it back with the marker, once.
class UnitWOPIFilePlugin : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitModifiedStatus, WaitUpload, WaitDestroy) _phase;

public:
    UnitWOPIFilePlugin()
        : WopiTestServer("UnitWOPIFilePlugin", markedDocument())
        , _phase(Phase::Load)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);

        useFilePlugin(config, TDOC "/file-plugin-marker");
    }

    void configCheckFileInfo(const Poco::Net::HTTPRequest& /*request*/,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        // A thumbnail would show the document as the kit has it.
        Poco::JSON::Array::Ptr sizes = new Poco::JSON::Array();
        sizes->add("64x64");
        fileInfo->set("ThumbnailSizes", sizes);
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("Loaded: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);

        TRANSITION_STATE(_phase, Phase::WaitModifiedStatus);
        WSD_CMD("key type=input char=97 key=0");
        WSD_CMD("key type=up char=0 key=512");

        return true;
    }

    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("Modified: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitModifiedStatus);

        TRANSITION_STATE(_phase, Phase::WaitUpload);
        WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");

        return true;
    }

    void onDocumentUploaded(bool success) override
    {
        TST_LOG("Uploaded: " << (success ? "success" : "failure"));
        LOK_ASSERT_STATE(_phase, Phase::WaitUpload);
        LOK_ASSERT_MESSAGE("Expected the upload to succeed", success);

        const std::string& stored = getFileContent();
        const std::string markerLine = std::string(Marker) + '\n';
        LOK_ASSERT_MESSAGE("Expected the plugin to put the marker back on the way out: [" + stored +
                               ']',
                           stored.starts_with(markerLine));

        // Had the plugin not taken the marker off on the way in, the kit would have saved it
        // in the document, and the plugin would have added a second one on the way out.
        const std::string saved = stored.substr(markerLine.size());
        LOK_ASSERT_MESSAGE("Expected the kit to get the document without the marker: [" + stored +
                               ']',
                           saved.find(Marker) == std::string::npos);
        LOK_ASSERT_MESSAGE("Expected the modified document: [" + stored + ']',
                           saved.find("aHello") != std::string::npos);
        LOK_ASSERT_EQUAL_MESSAGE("Expected no thumbnails with the document", std::size_t(0),
                                 getUploadedParts().size());
        // The document loads as the file plugin checked it.
        LOK_ASSERT_EQUAL_MESSAGE("Expected one download", std::size_t(1), getCountGetFile());

        TRANSITION_STATE(_phase, Phase::WaitDestroy);
        WSD_CMD("closedocument");
    }

    void onDocBrokerDestroy(const std::string& docKey) override
    {
        TST_LOG("Destroyed dockey [" << docKey << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitDestroy);

        passTest("The document passed through the file plugin both ways");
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
            case Phase::WaitUpload:
            case Phase::WaitDestroy:
                break;
        }
    }
};

/// Edits hello.txt.tdf through test/data/file-plugin-rename, which names it hello.txt: the
/// document must be editable, as a .txt is, and the kit must have it as hello.txt, which the
/// plugin reports on the way out.
class UnitWOPIFilePluginRename : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitModifiedStatus, WaitUpload, WaitDestroy) _phase;

public:
    UnitWOPIFilePluginRename()
        : WopiTestServer("UnitWOPIFilePluginRename", "Hello, world\n")
        , _phase(Phase::Load)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);

        useFilePlugin(config, TDOC "/file-plugin-rename");
    }

    void configCheckFileInfo(const Poco::Net::HTTPRequest& /*request*/,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        fileInfo->set("BaseFileName", "hello.txt.tdf");
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("Loaded: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);

        TRANSITION_STATE(_phase, Phase::WaitModifiedStatus);
        WSD_CMD("key type=input char=97 key=0");
        WSD_CMD("key type=up char=0 key=512");

        return true;
    }

    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("Modified: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitModifiedStatus);

        TRANSITION_STATE(_phase, Phase::WaitUpload);
        WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");

        return true;
    }

    void onDocumentUploaded(bool success) override
    {
        TST_LOG("Uploaded: " << (success ? "success" : "failure"));
        LOK_ASSERT_STATE(_phase, Phase::WaitUpload);
        LOK_ASSERT_MESSAGE("Expected the upload to succeed", success);

        // The kit saved hello.txt, which became hello.txt.upload and then hello.txt.uploading.
        const std::string& stored = getFileContent();
        LOK_ASSERT_MESSAGE("Expected the kit to have the document as hello.txt: [" + stored + ']',
                           stored.starts_with("saved-from=hello.txt.uploading\n"));
        LOK_ASSERT_MESSAGE("Expected the modified document: [" + stored + ']',
                           stored.find("aHello") != std::string::npos);

        TRANSITION_STATE(_phase, Phase::WaitDestroy);
        WSD_CMD("closedocument");
    }

    void onDocBrokerDestroy(const std::string& docKey) override
    {
        TST_LOG("Destroyed dockey [" << docKey << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitDestroy);

        passTest("The document had the name the file plugin gave it");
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
            case Phase::WaitUpload:
            case Phase::WaitDestroy:
                break;
        }
    }
};

/// A file plugin that does not pass a document must stop it from loading, not let it load
/// unchanged: one that is set but cannot run, and one that names the document outside its
/// directory.
class UnitWOPIFilePluginLoadFail : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadError, Done) _phase;

    const std::string _plugin;

public:
    UnitWOPIFilePluginLoadFail(const std::string& name, std::string plugin)
        : WopiTestServer("UnitWOPIFilePluginLoadFail_" + name, markedDocument())
        , _phase(Phase::Load)
        , _plugin(std::move(plugin))
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);

        useFilePlugin(config, _plugin);
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        failTest("Loaded a document the file plugin did not pass: [" + message + ']');
        return true;
    }

    bool onDocumentError(const std::string& message) override
    {
        TST_LOG("Error: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadError);
        LOK_ASSERT_MESSAGE("Expected the load to fail: [" + message + ']',
                           message.starts_with("error: cmd=storage kind=loadfailed"));

        TRANSITION_STATE(_phase, Phase::Done);
        passTest("The document did not load without the file plugin");
        return true;
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& /*request*/) override
    {
        failTest("Uploaded a document that never loaded");
        return nullptr;
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoadError);

                initWebsocket("/wopi/files/0?access_token=anything");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitLoadError:
            case Phase::Done:
                break;
        }
    }
};

/// An upload through test/data/file-plugin-marker that storage writes but answers with 500 must
/// not raise a conflict: storage holds the bytes that the plugin passed, so those, and not the
/// document as the kit saved it, are what coolwsd compares with storage.
class UnitWOPIFilePluginUploadLanded : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitModifiedStatus, WaitFailedUpload, WaitRecovery,
               Done)
    _phase;

public:
    UnitWOPIFilePluginUploadLanded()
        : WopiTestServer("UnitWOPIFilePluginUploadLanded", markedDocument())
        , _phase(Phase::Load)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);

        useFilePlugin(config, TDOC "/file-plugin-marker");
        config.setUInt("per_document.min_time_between_saves_ms", 100);
        config.setUInt("per_document.min_time_between_uploads_ms", 100);
        config.setUInt("per_document.limit_store_failures", 3);
        config.setBool("per_document.always_save_on_exit", false);
    }

    void configCheckFileInfo(const Poco::Net::HTTPRequest& /*request*/,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        fileInfo->set("SHA256", getFileContentSha256Base64());
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& /*request*/) override
    {
        if (getCountPutFile() == 1)
        {
            LOK_ASSERT_STATE(_phase, Phase::WaitFailedUpload);

            // Write what the plugin passed, then fail the request, as a host does that gets as
            // far as writing and then falls over on the way back.
            TST_LOG("PutFile #1: writing the document, then answering 500");
            setFileContent(getUploadedDocument());

            TRANSITION_STATE(_phase, Phase::WaitRecovery);

            return std::make_unique<http::Response>(http::StatusCode::InternalServerError);
        }

        TST_LOG("PutFile #" << getCountPutFile() << ": accepting");
        return nullptr;
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("Loaded: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);

        TRANSITION_STATE(_phase, Phase::WaitModifiedStatus);
        WSD_CMD("key type=input char=97 key=0");
        WSD_CMD("key type=up char=0 key=512");

        return true;
    }

    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("Modified: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitModifiedStatus);

        TRANSITION_STATE(_phase, Phase::WaitFailedUpload);
        WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");

        return true;
    }

    bool onDocumentError(const std::string& message) override
    {
        TST_LOG("Error: [" << message << ']');

        // The failed request is reported as a failed save. A conflict is not right: storage
        // holds what we sent.
        LOK_ASSERT_MESSAGE("Reported a conflict over our own upload: " + message,
                           !message.starts_with("error: cmd=storage kind=documentconflict"));

        return true;
    }

    void onDocumentUploaded(bool success) override
    {
        TST_LOG("Uploaded: " << (success ? "success" : "failure") << ", PutFile count "
                             << getCountPutFile());
        if (!success)
            return;

        LOK_ASSERT_STATE(_phase, Phase::WaitRecovery);
        TRANSITION_STATE(_phase, Phase::Done);

        const std::string& stored = getFileContent();
        LOK_ASSERT_MESSAGE("Expected the document as the plugin passed it: [" + stored + ']',
                           stored.starts_with(std::string(Marker) + '\n') &&
                               stored.find("aHello") != std::string::npos);

        passTest("Recognized our own upload through the file plugin instead of a conflict");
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
            case Phase::WaitFailedUpload:
            case Phase::WaitRecovery:
            case Phase::Done:
                break;
        }
    }
};

/// A save that the file plugin refuses is not uploaded, and the user who saved is told:
/// test/data/file-plugin-out refuses "out" for "no-out". The document closes with the change
/// reported as lost, and storage keeps the original.
class UnitWOPIFilePluginSaveRefused : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitModifiedStatus, WaitRefusal, WaitDestroy) _phase;

    bool _dataLoss;

public:
    UnitWOPIFilePluginSaveRefused()
        : WopiTestServer("UnitWOPIFilePluginSaveRefused", "Hello, world\n")
        , _phase(Phase::Load)
        , _dataLoss(false)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);

        useFilePlugin(config, TDOC "/file-plugin-out");
        config.setUInt("storage.wopi.file_plugin.timeout_secs", 30);
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("Loaded: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);

        TRANSITION_STATE(_phase, Phase::WaitModifiedStatus);
        WSD_CMD("key type=input char=97 key=0");
        WSD_CMD("key type=up char=0 key=512");

        return true;
    }

    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("Modified: [" << message << ']');
        if (_phase != Phase::WaitModifiedStatus)
            return true;

        TRANSITION_STATE(_phase, Phase::WaitRefusal);
        WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");

        return true;
    }

    bool onDocumentError(const std::string& message) override
    {
        TST_LOG("Error in " << name(_phase) << ": [" << message << ']');
        LOK_ASSERT_MESSAGE("Expected only the refusal: [" + message + ']',
                           message.starts_with("error: cmd=storage kind=savefailed"));
        if (_phase == Phase::WaitRefusal)
        {
            TRANSITION_STATE(_phase, Phase::WaitDestroy);
            WSD_CMD("closedocument");
        }

        return true;
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& /*request*/) override
    {
        failTest("Uploaded a document that the file plugin refused");
        return nullptr;
    }

    bool onDataLoss(const std::string& reason) override
    {
        TST_LOG("Data loss: " << reason);
        _dataLoss = true;
        return failed();
    }

    void onDocBrokerDestroy(const std::string& docKey) override
    {
        TST_LOG("Destroyed dockey [" << docKey << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitDestroy);
        LOK_ASSERT_MESSAGE("Expected the loss to be reported", _dataLoss);
        LOK_ASSERT_EQUAL_MESSAGE("Expected storage to keep the original",
                                 std::string("Hello, world\n"), getFileContent());

        passTest("The refused save was not uploaded, and the user was told");
    }

    void invokeWSDTest() override
    {
        if (_phase == Phase::Load)
        {
            TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

            initWebsocket("/wopi/files/0?access_token=no-out");
            WSD_CMD("load url=" + getWopiSrc());
        }
    }
};


/// A save that the file plugin refused is not sent again, under any user's token, until a newer
/// save: test/data/file-plugin-out refuses "out" for "no-out", and "editor2" may upload.
class UnitWOPIFilePluginSaveRefusedNoRetry : public SecurityLabelTest
{
public:
    UnitWOPIFilePluginSaveRefusedNoRetry()
        : SecurityLabelTest("UnitWOPIFilePluginSaveRefusedNoRetry", { "no-out", "editor2" })
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        SecurityLabelTest::configure(config);

        useFilePlugin(config, TDOC "/file-plugin-out");
        config.setUInt("storage.wopi.file_plugin.timeout_secs", 30);
        config.setUInt("per_document.min_time_between_uploads_ms", 100); // Short retry interval.
    }

    void onViewsLoaded() override { modifyAndSave(); }

    bool isSettled() override { return getErrorCount("savefailed") > 0; }

    void verify() override
    {
        LOK_ASSERT_EQUAL_MESSAGE("Expected the refused user to be told once", std::size_t(1),
                                 getErrorCount("savefailed"));
        LOK_ASSERT_EQUAL_MESSAGE("Expected no upload of the refused file", std::size_t(0),
                                 getUploadCount());
    }
};

/// A Save As that the file plugin refuses is only that: the user is told, and the document's own
/// upload stays as it was, so closing the unchanged document uploads nothing.
class UnitWOPIFilePluginSaveAsRefused : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitRefused, WaitDestroy) _phase;

    int _uploads;

public:
    UnitWOPIFilePluginSaveAsRefused()
        : WopiTestServer("UnitWOPIFilePluginSaveAsRefused", "Hello, world\n")
        , _phase(Phase::Load)
        , _uploads(0)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);

        useFilePlugin(config, TDOC "/file-plugin-out");
        config.setUInt("storage.wopi.file_plugin.timeout_secs", 30);
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("Loaded: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);

        TRANSITION_STATE(_phase, Phase::WaitRefused);
        WSD_CMD("saveas url=wopi:///path/to/copy.txt");

        return true;
    }

    bool onDocumentError(const std::string& message) override
    {
        TST_LOG("Error in " << name(_phase) << ": [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitRefused);
        LOK_ASSERT_MESSAGE("Expected the refusal: [" + message + ']',
                           message.starts_with("error: cmd=storage kind=savefailed"));

        TRANSITION_STATE(_phase, Phase::WaitDestroy);
        WSD_CMD("closedocument");

        return true;
    }

    void onDocumentUploaded(bool success) override
    {
        TST_LOG("Uploaded: " << success << " in " << name(_phase));
        ++_uploads;
    }

    void assertPutRelativeFileRequest(const Poco::Net::HTTPRequest& /*request*/) override
    {
        failTest("Sent a Save As that the file plugin refused");
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& /*request*/) override
    {
        failTest("Uploaded the unchanged document");
        return nullptr;
    }

    void onDocBrokerDestroy(const std::string& docKey) override
    {
        TST_LOG("Destroyed dockey [" << docKey << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitDestroy);
        LOK_ASSERT_EQUAL_MESSAGE("Expected the refused Save As as the only upload", 1, _uploads);

        passTest("The refused Save As left the document's upload as it was");
    }

    void invokeWSDTest() override
    {
        if (_phase == Phase::Load)
        {
            TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

            initWebsocket("/wopi/files/0?access_token=no-out");
            WSD_CMD("load url=" + getWopiSrc());
        }
    }
};


/// The file plugin gets the document as storage has it on the way out, to make the upload the
/// same way, e.g. with the same classification: first the download, then what the last upload
/// stored. test/data/file-plugin-out records it for "out-original".
class UnitWOPIFilePluginOutOriginal : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitModified, WaitUpload, WaitModifiedAgain,
               WaitUploadAgain, WaitDestroy)
    _phase;

    const std::string _recordFile;
    const std::string _pathFile;

public:
    UnitWOPIFilePluginOutOriginal()
        : WopiTestServer("UnitWOPIFilePluginOutOriginal", "Hello, world\n")
        , _phase(Phase::Load)
        , _recordFile("/tmp/file-plugin-out." + std::to_string(getpid()) + ".out-original")
        , _pathFile(_recordFile + "-path")
    {
        FileUtil::removeFile(_recordFile);
        FileUtil::removeFile(_pathFile);
    }

    ~UnitWOPIFilePluginOutOriginal()
    {
        FileUtil::removeFile(_recordFile);
        FileUtil::removeFile(_pathFile);
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);

        useFilePlugin(config, TDOC "/file-plugin-out");
        config.setUInt("storage.wopi.file_plugin.timeout_secs", 30);
        config.setBool("per_document.always_save_on_exit", false);
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("Loaded: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);

        TRANSITION_STATE(_phase, Phase::WaitModified);
        WSD_CMD("key type=input char=97 key=0");
        WSD_CMD("key type=up char=0 key=512");

        return true;
    }

    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("Modified in " << name(_phase) << ": [" << message << ']');
        if (_phase == Phase::WaitModified)
        {
            TRANSITION_STATE(_phase, Phase::WaitUpload);
            WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");
        }
        else if (_phase == Phase::WaitModifiedAgain)
        {
            TRANSITION_STATE(_phase, Phase::WaitUploadAgain);
            WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");
        }

        return true;
    }

    void onDocumentUploaded(bool success) override
    {
        TST_LOG("Uploaded: " << success << " in " << name(_phase) << ", storage: ["
                             << getFileContent() << ']');
        LOK_ASSERT_MESSAGE("Expected the upload to succeed", success);
        if (_phase == Phase::WaitUpload)
        {
            TRANSITION_STATE(_phase, Phase::WaitModifiedAgain);
            WSD_CMD("key type=input char=98 key=0");
            WSD_CMD("key type=up char=0 key=512");
        }
        else
        {
            LOK_ASSERT_STATE(_phase, Phase::WaitUploadAgain);
            TRANSITION_STATE(_phase, Phase::WaitDestroy);
            WSD_CMD("closedocument");
        }
    }

    void onDocBrokerDestroy(const std::string& docKey) override
    {
        TST_LOG("Destroyed dockey [" << docKey << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitDestroy);

        std::string record;
        LOK_ASSERT_MESSAGE("Expected the plugin to record the originals",
                           FileUtil::readFile(_recordFile, record) >= 0);
        LOK_ASSERT_EQUAL_MESSAGE("Expected the download, and then what the first save stored",
                                 std::string("Hello, world\naHello, world\n"), record);

        // The kit must not change the original, which decides how the plugin makes the upload.
        std::string paths;
        LOK_ASSERT_MESSAGE("Expected the plugin to record where the originals were",
                           FileUtil::readFile(_pathFile, paths) >= 0);
        std::istringstream lines(paths);
        int count = 0;
        for (std::string path; std::getline(lines, path); ++count)
            LOK_ASSERT_MESSAGE("Expected the original outside the jail: [" + path + ']',
                               path.find(JailUtil::CHILDROOT_TMP_INCOMING_PATH + '/') !=
                                   std::string::npos);
        LOK_ASSERT_EQUAL_MESSAGE("Expected an original for each upload", 2, count);

        passTest("The plugin got the document as storage had it on each way out");
    }

    void invokeWSDTest() override
    {
        if (_phase == Phase::Load)
        {
            TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

            initWebsocket("/wopi/files/0?access_token=out-original");
            WSD_CMD("load url=" + getWopiSrc());
        }
    }
};

/// After the plugin fails "out" once, the retry still says that the user modified the document.
class UnitWOPIFilePluginOutFailsOnce : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitModified, WaitUpload, Done) _phase;

    /// The file that test/data/file-plugin-out makes when it fails "out" for "out-fails-once".
    const std::string _markerFile;

public:
    UnitWOPIFilePluginOutFailsOnce()
        : WopiTestServer("UnitWOPIFilePluginOutFailsOnce", "Hello, world\n")
        , _phase(Phase::Load)
        , _markerFile("/tmp/file-plugin-out." + std::to_string(getpid()) + ".out-fails-once")
    {
        FileUtil::removeFile(_markerFile);
    }

    ~UnitWOPIFilePluginOutFailsOnce() { FileUtil::removeFile(_markerFile); }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);

        useFilePlugin(config, TDOC "/file-plugin-out");
        config.setUInt("storage.wopi.file_plugin.timeout_secs", 30);
        config.setUInt("per_document.min_time_between_uploads_ms", 100);
        config.setBool("per_document.always_save_on_exit", false);
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& request) override
    {
        LOK_ASSERT_STATE(_phase, Phase::WaitUpload);
        LOK_ASSERT_MESSAGE("Expected the file plugin to have failed once before",
                           FileUtil::Stat(_markerFile).exists());
        LOK_ASSERT_EQUAL_MESSAGE("Expected the retry to be marked as modified by the user",
                                 std::string("true"),
                                 request.get("X-COOL-WOPI-IsModifiedByUser", ""));
        return nullptr;
    }

    void onDocumentUploaded(bool success) override
    {
        TST_LOG("Uploaded: " << success << " in " << name(_phase));
        if (_phase == Phase::WaitUpload && success)
        {
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("The retry after the file plugin failed kept its attributes");
        }
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("Loaded: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);

        TRANSITION_STATE(_phase, Phase::WaitModified);
        WSD_CMD("key type=input char=97 key=0");
        WSD_CMD("key type=up char=0 key=512");

        return true;
    }

    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("Modified in " << name(_phase) << ": [" << message << ']');
        if (_phase == Phase::WaitModified)
        {
            TRANSITION_STATE(_phase, Phase::WaitUpload);
            WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");
        }

        return true;
    }

    void invokeWSDTest() override
    {
        if (_phase == Phase::Load)
        {
            TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

            initWebsocket("/wopi/files/0?access_token=out-fails-once");
            WSD_CMD("load url=" + getWopiSrc());
        }
    }
};

/// A second user joins a document that the first user has open, through
/// test/data/file-plugin-access, which decides by the second user's token: the second user gets
/// a view, a view that cannot change the document, or no view.
class UnitWOPIFilePluginJoin : public WopiTestServer
{
    STATE_ENUM(Phase, LoadUser1, WaitUser1Loaded, LoadUser2, WaitUser2, Done) _phase;

    const std::string _token;
    const bool _allowed;
    std::size_t _viewCount;

public:
    UnitWOPIFilePluginJoin(const std::string& token, bool allowed)
        : WopiTestServer("UnitWOPIFilePluginJoin_" + token)
        , _phase(Phase::LoadUser1)
        , _token(token)
        , _allowed(allowed)
        , _viewCount(0)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);

        useFilePlugin(config, TDOC "/file-plugin-access");
    }

    void onDocBrokerViewLoaded(const std::string& /*docKey*/,
                               const std::shared_ptr<ClientSession>& session) override
    {
        ++_viewCount;
        TST_LOG("View #" << _viewCount << " [" << session->getName() << "] loaded");

        if (_viewCount == 1)
        {
            LOK_ASSERT_STATE(_phase, Phase::WaitUser1Loaded);
            TRANSITION_STATE(_phase, Phase::LoadUser2);
            return;
        }

        LOK_ASSERT_STATE(_phase, Phase::WaitUser2);
        LOK_ASSERT_MESSAGE("Expected the second user to be refused", _allowed);
        LOK_ASSERT_EQUAL_MESSAGE("Expected only a reader to be unable to change the document",
                                 _token != "reader", session->canChangeDocument());

        TRANSITION_STATE(_phase, Phase::Done);
        passTest("The second user joined as the file plugin answered");
    }

    bool onDocumentError(const std::string& message) override
    {
        TST_LOG("Error: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitUser2);
        LOK_ASSERT_MESSAGE("Expected only the refused user to get an error", !_allowed);
        LOK_ASSERT_EQUAL(std::string("error: cmd=internal kind=accessdenied"), message);

        TRANSITION_STATE(_phase, Phase::Done);
        passTest("The file plugin kept the second user out");
        return true;
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::LoadUser1:
            {
                TRANSITION_STATE(_phase, Phase::WaitUser1Loaded);

                initWebsocket("/wopi/files/0?access_token=editor");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::LoadUser2:
            {
                TRANSITION_STATE(_phase, Phase::WaitUser2);

                // The load goes at once, while "join" is still running for this user.
                initWebsocket("/wopi/files/0?access_token=" + _token);
                WSD_CMD_BY_CONNECTION_INDEX(0, "load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitUser1Loaded:
            case Phase::WaitUser2:
            case Phase::Done:
                break;
        }
    }
};

/// The last user leaves while another user signs in, through test/data/file-plugin-signin: the
/// document closes as it does without the waiting user, and that user is told to load it again.
class UnitWOPIFilePluginSignInDocumentEnds : public WopiTestServer
{
    STATE_ENUM(Phase, LoadEditor, WaitEditorLoaded, LoadSigner, WaitSignIn, CloseEditor,
               WaitDocumentEnd, Done);
    // Changed by the hooks on the document broker's thread and by invokeWSDTest().
    std::atomic<Phase> _phase;

public:
    UnitWOPIFilePluginSignInDocumentEnds()
        : WopiTestServer("UnitWOPIFilePluginSignInDocumentEnds")
        , _phase(Phase::LoadEditor)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);

        useFilePlugin(config, TDOC "/file-plugin-signin");
    }

    void onDocBrokerViewLoaded(const std::string& /*docKey*/,
                               const std::shared_ptr<ClientSession>& session) override
    {
        TST_LOG("View [" << session->getName() << "] loaded");
        LOK_ASSERT_STATE(_phase, Phase::WaitEditorLoaded);
        TRANSITION_STATE(_phase, Phase::LoadSigner);
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (message.starts_with("signin: "))
        {
            TST_LOG("Sign-in: [" << message << ']');
            LOK_ASSERT_STATE(_phase, Phase::WaitSignIn);
            TRANSITION_STATE(_phase, Phase::CloseEditor);
        }

        return false;
    }

    // The editor's view is not always removed first: the kit can exit before coolwsd hears that
    // the view closed, and the document ends without it.
    bool onDocumentError(const std::string& message) override
    {
        TST_LOG("Error: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitDocumentEnd);
        LOK_ASSERT_EQUAL(std::string("error: cmd=load kind=docunloading"), message);

        TRANSITION_STATE(_phase, Phase::Done);
        passTest("The waiting user was told to load the document again");
        return true;
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::LoadEditor:
            {
                TRANSITION_STATE(_phase, Phase::WaitEditorLoaded);

                initWebsocket("/wopi/files/0?access_token=editor");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::LoadSigner:
            {
                TRANSITION_STATE(_phase, Phase::WaitSignIn);

                // The signer's connection goes first, so the editor's is the second one.
                initWebsocket("/wopi/files/0?access_token=signer");
                WSD_CMD_BY_CONNECTION_INDEX(0, "load url=" + getWopiSrc());
                break;
            }
            case Phase::CloseEditor:
            {
                TRANSITION_STATE(_phase, Phase::WaitDocumentEnd);

                deleteSocketAt(1);
                break;
            }
            case Phase::WaitEditorLoaded:
            case Phase::WaitSignIn:
            case Phase::WaitDocumentEnd:
            case Phase::Done:
                break;
        }
    }
};

/// A user signs in, and the credential that they get has expired by the time that they save:
/// test/data/file-plugin-signin refuses the credential "expired" on the way out, with
/// signin=again. The user is asked to sign in again over the loaded document, and once they have
/// a working credential the refused file reaches storage, without a second save.
class UnitWOPIFilePluginSignInAgain : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitSignIn, AnswerSignIn, WaitLoaded, WaitModified, WaitSignInAgain,
               AnswerSignInAgain, WaitUpload, Done);
    // Changed by the hooks on the document broker's thread and by invokeWSDTest().
    std::atomic<Phase> _phase;

    std::atomic<int> _signedIn;

    std::mutex _stateMutex;
    /// The state of the sign-in that the client was asked for.
    std::string _signInState;

public:
    UnitWOPIFilePluginSignInAgain()
        : WopiTestServer("UnitWOPIFilePluginSignInAgain")
        , _phase(Phase::Load)
        , _signedIn(0)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);

        useFilePlugin(config, TDOC "/file-plugin-signin");
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (message.starts_with("signin: "))
        {
            TST_LOG("Sign-in: [" << message << ']');
            const bool again = message.ends_with(" again");
            {
                std::lock_guard<std::mutex> lock(_stateMutex);
                _signInState = signInState(message);
            }

            if (_phase == Phase::WaitSignIn)
            {
                LOK_ASSERT_MESSAGE("Expected the first sign-in", !again);
                TRANSITION_STATE(_phase, Phase::AnswerSignIn);
            }
            else
            {
                LOK_ASSERT_STATE(_phase, Phase::WaitSignInAgain);
                LOK_ASSERT_MESSAGE("Expected a sign-in over the loaded document", again);
                TRANSITION_STATE(_phase, Phase::AnswerSignInAgain);
            }
        }
        else if (message.starts_with("signedin:"))
            ++_signedIn;
        else if (message.starts_with("signinfailed:") ||
                 message.find("kind=savefailed") != std::string_view::npos)
            failTest("Unexpected [" + std::string(message) + ']');

        return false;
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("Loaded: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoaded);
        LOK_ASSERT_EQUAL(1, _signedIn.load());

        TRANSITION_STATE(_phase, Phase::WaitModified);
        WSD_CMD("key type=input char=97 key=0");
        WSD_CMD("key type=up char=0 key=512");

        return true;
    }

    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("Modified: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitModified);

        TRANSITION_STATE(_phase, Phase::WaitSignInAgain);
        WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");

        return true;
    }

    void onDocumentUploaded(bool success) override
    {
        TST_LOG("Uploaded: " << (success ? "success" : "failure"));
        if (!success)
        {
            // The refusal of the expired credential, before the sign-in is asked for.
            LOK_ASSERT_STATE(_phase, Phase::WaitSignInAgain);
            return;
        }

        LOK_ASSERT_STATE(_phase, Phase::WaitUpload);
        LOK_ASSERT_EQUAL(2, _signedIn.load());
        LOK_ASSERT_MESSAGE("Expected the modified document: [" + getFileContent() + ']',
                           getFileContent().find("aHello") != std::string::npos);

        TRANSITION_STATE(_phase, Phase::Done);
        passTest("The refused file was uploaded after the user signed in again");
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitSignIn);

                initWebsocket("/wopi/files/0?access_token=renewer");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::AnswerSignIn:
            case Phase::AnswerSignInAgain:
            {
                // The first credential has expired by the time of the save.
                const bool again = _phase == Phase::AnswerSignInAgain;
                TRANSITION_STATE(_phase, again ? Phase::WaitUpload : Phase::WaitLoaded);

                std::string state;
                {
                    std::lock_guard<std::mutex> lock(_stateMutex);
                    state = _signInState;
                }
                WSD_CMD("signin state=" + state + "&code=" + (again ? "renewed" : "expired"));
                break;
            }
            case Phase::WaitSignIn:
            case Phase::WaitLoaded:
            case Phase::WaitModified:
            case Phase::WaitSignInAgain:
            case Phase::WaitUpload:
            case Phase::Done:
                break;
        }
    }
};

/// Two users have a document open, and the credential of one of them has expired by the time
/// that they save, as in UnitWOPIFilePluginSignInAgain. That user does not sign in again, and
/// the refused file reaches storage under the other user.
class UnitWOPIFilePluginSignInAgainOtherUser : public WopiTestServer
{
    STATE_ENUM(Phase, LoadRenewer, WaitSignIn, AnswerSignIn, WaitRenewerLoaded, LoadEditor,
               WaitEditorLoaded, WaitModified, WaitRefusal, WaitUpload, Done);
    // Changed by the hooks on the document broker's thread and by invokeWSDTest().
    std::atomic<Phase> _phase;

    std::size_t _viewCount;

    std::mutex _stateMutex;
    /// The state of the sign-in that the client was asked for.
    std::string _signInState;

public:
    UnitWOPIFilePluginSignInAgainOtherUser()
        : WopiTestServer("UnitWOPIFilePluginSignInAgainOtherUser")
        , _phase(Phase::LoadRenewer)
        , _viewCount(0)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);

        useFilePlugin(config, TDOC "/file-plugin-signin");
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        // The renewer answers the first sign-in only.
        if (message.starts_with("signin: ") && _phase == Phase::WaitSignIn)
        {
            TST_LOG("Sign-in: [" << message << ']');
            {
                std::lock_guard<std::mutex> lock(_stateMutex);
                _signInState = signInState(message);
            }
            TRANSITION_STATE(_phase, Phase::AnswerSignIn);
        }

        return false;
    }

    void onDocBrokerViewLoaded(const std::string& /*docKey*/,
                               const std::shared_ptr<ClientSession>& session) override
    {
        ++_viewCount;
        TST_LOG("View #" << _viewCount << " [" << session->getName() << "] loaded");
        if (_viewCount == 1)
        {
            LOK_ASSERT_STATE(_phase, Phase::WaitRenewerLoaded);
            TRANSITION_STATE(_phase, Phase::LoadEditor);
            return;
        }

        LOK_ASSERT_STATE(_phase, Phase::WaitEditorLoaded);
        TRANSITION_STATE(_phase, Phase::WaitModified);
        WSD_CMD_BY_CONNECTION_INDEX(1, "key type=input char=97 key=0");
        WSD_CMD_BY_CONNECTION_INDEX(1, "key type=up char=0 key=512");
    }

    bool onDocumentModified(const std::string& message) override
    {
        // Each of the two views is told.
        if (_phase != Phase::WaitModified)
            return false;

        TST_LOG("Modified: [" << message << ']');
        TRANSITION_STATE(_phase, Phase::WaitRefusal);
        WSD_CMD_BY_CONNECTION_INDEX(1, "save dontTerminateEdit=0 dontSaveIfUnmodified=0");
        return true;
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& request) override
    {
        LOK_ASSERT_STATE(_phase, Phase::WaitUpload);
        LOK_ASSERT_MESSAGE("Expected the upload under the editor: [" + request.getURI() + ']',
                           request.getURI().find("access_token=editor") != std::string::npos);
        return nullptr;
    }

    void onDocumentUploaded(bool success) override
    {
        TST_LOG("Uploaded: " << (success ? "success" : "failure"));
        if (!success)
        {
            // Only the upload under the expired credential is refused.
            LOK_ASSERT_STATE(_phase, Phase::WaitRefusal);
            TRANSITION_STATE(_phase, Phase::WaitUpload);
            return;
        }

        LOK_ASSERT_STATE(_phase, Phase::WaitUpload);
        LOK_ASSERT_MESSAGE("Expected the modified document: [" + getFileContent() + ']',
                           getFileContent().find("aHello") != std::string::npos);

        TRANSITION_STATE(_phase, Phase::Done);
        passTest("The document was uploaded under the user who can upload");
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::LoadRenewer:
            {
                TRANSITION_STATE(_phase, Phase::WaitSignIn);

                initWebsocket("/wopi/files/0?access_token=renewer");
                WSD_CMD("load url=" + getWopiSrc());
                break;
            }
            case Phase::AnswerSignIn:
            {
                TRANSITION_STATE(_phase, Phase::WaitRenewerLoaded);

                std::string state;
                {
                    std::lock_guard<std::mutex> lock(_stateMutex);
                    state = _signInState;
                }
                WSD_CMD("signin state=" + state + "&code=expired");
                break;
            }
            case Phase::LoadEditor:
            {
                TRANSITION_STATE(_phase, Phase::WaitEditorLoaded);

                // The editor's connection goes first, so the renewer's is the second one.
                initWebsocket("/wopi/files/0?access_token=editor");
                WSD_CMD_BY_CONNECTION_INDEX(0, "load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitSignIn:
            case Phase::WaitRenewerLoaded:
            case Phase::WaitEditorLoaded:
            case Phase::WaitModified:
            case Phase::WaitRefusal:
            case Phase::WaitUpload:
            case Phase::Done:
                break;
        }
    }
};

/// A user applies a security label, changes only its categories, and removes it with a payload
/// that has no categories, as an editor that does not send them. coolwsd tells the file plugin
/// each time: test/data/file-plugin-label records the classifications it gets as arguments and
/// the action, markings and labels in its environment, and refuses the change for
/// "label-refused". Its answer changes nothing, so the save of the label reaches storage and the
/// user keeps their view. A plugin that does not list "label" in its commands is not run.
class UnitWOPIFilePluginLabel : public SecurityLabelTest
{
    /// The categories of the two labels, as the kit sends them. A value of the second has a
    /// quote, a non-ASCII letter and a line break, which reach the plugin escaped, on one line.
    static constexpr const char* ReleasableToGbr =
        R"([{"tagName":"Releasable To","values":["GBR"]}])";
    static constexpr const char* ReleasableToGbrUsa =
        R"([{"tagName":"Releasable To","values":["GBR","USA"]},)"
        R"({"tagName":"Handling","values":["\u00d6 \"x\"\nnext"]}])";
    /// ReleasableToGbrUsa as coolwsd writes it, with the letter in UTF-8.
    static constexpr const char* ReleasableToGbrUsaWritten =
        R"([{"tagName":"Releasable To","values":["GBR","USA"]},)"
        R"({"tagName":"Handling","values":[")" "\xC3\x96" R"( \"x\"\nnext"]}])";

    const std::string _token;
    const std::string _plugin;
    /// The answers expected, comma-separated, or empty when the plugin must not run.
    const std::string _expectedAnswers;
    /// Where test/data/file-plugin-label records its "label" runs.
    const std::string _recordFile;

    std::mutex _answersMutex;
    std::vector<std::string> _answers;

public:
    UnitWOPIFilePluginLabel(const std::string& name, const std::string& token,
                            const std::string& plugin, const std::string& expectedAnswers)
        : SecurityLabelTest("UnitWOPIFilePluginLabel" + name, { token })
        , _token(token)
        , _plugin(plugin)
        , _expectedAnswers(expectedAnswers)
        , _recordFile("/tmp/file-plugin-label." + std::to_string(getpid()))
    {
    }

    ~UnitWOPIFilePluginLabel() { FileUtil::removeFile(_recordFile); }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        SecurityLabelTest::configure(config);

        useFilePlugin(config, _plugin);
        config.setUInt("storage.wopi.file_plugin.timeout_secs", 30);

        // The tests of this coolwsd share the record, as its name has the pid.
        FileUtil::removeFile(_recordFile);
    }

    void onViewsLoaded() override { changeLabel("GBR SECRET", "SECRET", ReleasableToGbr); }

    void onFilePluginLabelAnswer(const std::string& /*docKey*/,
                                 const std::string& answer) override
    {
        TST_LOG("The file plugin answers " << answer << " to the label change");
        std::size_t count;
        {
            std::lock_guard<std::mutex> lock(_answersMutex);
            _answers.push_back(answer);
            count = _answers.size();
        }

        // One change at a time, so that the record has them in order.
        if (count == 1)
            changeLabel("GBR USA SECRET", "SECRET", ReleasableToGbrUsa);
        else if (count == 2)
            changeLabel(std::string(), std::string(), std::string());
    }

    bool isSettled() override
    {
        std::lock_guard<std::mutex> lock(_answersMutex);
        const std::size_t expected = _expectedAnswers.empty() ? 0 : 3;
        return _answers.size() == expected && getUploadedCount() > 0;
    }

    void verify() override
    {
        std::string answers;
        {
            std::lock_guard<std::mutex> lock(_answersMutex);
            for (const std::string& answer : _answers)
                answers += (answers.empty() ? "" : ",") + answer;
        }
        LOK_ASSERT_EQUAL_MESSAGE("Expected the plugin's answers", _expectedAnswers, answers);
        if (const std::shared_ptr<DocumentBroker> docBroker =
                getSession(_token)->getDocumentBroker())
            LOK_ASSERT_EQUAL_MESSAGE("Expected only a plugin that takes label to check labels",
                                     !_expectedAnswers.empty(),
                                     docBroker->filePluginChecksLabels());

        std::ifstream recordStream(_recordFile);
        const std::string record((std::istreambuf_iterator<char>(recordStream)),
                                 std::istreambuf_iterator<char>());
        // coolwsd writes the keys of a label in alphabetical order.
        const auto secret = [](const std::string& categories)
        { return "{\"categories\":" + categories + ",\"classification\":\"SECRET\"}"; };
        const std::string expected =
            _expectedAnswers.empty()
                ? std::string()
                : "0||SECRET|applied||GBR SECRET|{}|" + secret(ReleasableToGbr) + '\n' +
                      "0|SECRET|SECRET|changed|GBR SECRET|GBR USA SECRET|" +
                      secret(ReleasableToGbr) + '|' + secret(ReleasableToGbrUsaWritten) + '\n' +
                      "0|SECRET||removed|GBR USA SECRET|||\n";
        LOK_ASSERT_EQUAL_MESSAGE("Expected the label runs", expected, record);

        LOK_ASSERT_EQUAL_MESSAGE("Expected the user to keep their view", std::string(),
                                 getRemoved());
    }
};

/// The kit asks before it applies a new security label from the label dialog. coolwsd sets that
/// up, as test/data/file-plugin-label takes "label", runs the plugin for each request and answers
/// the kit, with "refused" for "label-refused" and "failed" for "label-failed". No client sees a
/// request, and nothing is saved for one. A request that a newer one replaces gets "failed".
/// With "allowed", the kit applies the label: the plugin is not run again for the same label of
/// the allowed request, but it is for another label.
class UnitWOPIFilePluginLabelRequest : public SecurityLabelTest
{
    static constexpr const char* ReleasableToGbr =
        R"([{"tagName":"Releasable To","values":["GBR"]}])";
    static constexpr const char* ReleasableToUsa =
        R"([{"tagName":"Releasable To","values":["USA"]}])";
    static constexpr const char* ReleasableToGbrUsa =
        R"([{"tagName":"Releasable To","values":["GBR","USA"]}])";

    const std::string _token;
    /// The answer that the plugin gives, or "replaced" for two requests in a row.
    const std::string _result;
    /// Where test/data/file-plugin-label records its "label" runs.
    const std::string _recordFile;

    std::mutex _answersMutex;
    /// The answers that coolwsd sends the kit.
    std::vector<std::string> _kitAnswers;
    std::atomic<std::size_t> _changeAnswers = 0;
    std::atomic_bool _clientGotRequest = false;

public:
    UnitWOPIFilePluginLabelRequest(const std::string& name, const std::string& token,
                                   std::string result)
        : SecurityLabelTest("UnitWOPIFilePluginLabelRequest" + name, { token })
        , _token(token)
        , _result(std::move(result))
        , _recordFile("/tmp/file-plugin-label." + std::to_string(getpid()))
    {
    }

    ~UnitWOPIFilePluginLabelRequest() { FileUtil::removeFile(_recordFile); }

    /// The answer to request id, as the kit has to get it to read it.
    static std::string answerTo(std::uint32_t id, const std::string& result)
    {
        return R"(uno .uno:SecurityLabelAnswer {"RequestId":{"type":"uint32","value":)" +
               std::to_string(id) + R"(},"Result":{"type":"string","value":")" + result + "\"}}";
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        SecurityLabelTest::configure(config);

        useFilePlugin(config, TDOC "/file-plugin-label");
        config.setUInt("storage.wopi.file_plugin.timeout_secs", 30);

        // The tests of this coolwsd share the record, as its name has the pid.
        FileUtil::removeFile(_recordFile);
    }

    void onViewsLoaded() override
    {
        requestLabel(1, "GBR SECRET", "SECRET", ReleasableToGbr);
        if (_result == "replaced")
            requestLabel(2, "GBR USA SECRET", "SECRET", ReleasableToGbrUsa);
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (message.find(".uno:SecurityLabelRequest") != std::string_view::npos)
            _clientGotRequest = true;
        return false;
    }

    void onFilePluginLabelRequestAnswer(const std::string& /*docKey*/,
                                        const std::string& message) override
    {
        TST_LOG("coolwsd answers: " << message);
        {
            std::lock_guard<std::mutex> lock(_answersMutex);
            _kitAnswers.push_back(message);
        }

        // As the kit does once the plugin allows: the first label is applied, and the second
        // request is for another label than the one applied for it.
        if (_result != "allowed")
            return;
        if (message == answerTo(1, "allowed"))
        {
            changeLabel("GBR SECRET", "SECRET", ReleasableToGbr, 1);
            requestLabel(2, "GBR USA SECRET", "SECRET", ReleasableToGbrUsa);
        }
        else if (message == answerTo(2, "allowed"))
            changeLabel("USA SECRET", "SECRET", ReleasableToUsa, 2);
    }

    void onFilePluginLabelAnswer(const std::string& /*docKey*/,
                                 const std::string& answer) override
    {
        TST_LOG("The file plugin answers " << answer << " to the label change");
        ++_changeAnswers;
    }

    bool isSettled() override
    {
        std::lock_guard<std::mutex> lock(_answersMutex);
        if (_result == "allowed")
            return _kitAnswers.size() == 2 && _changeAnswers >= 1 && getUploadedCount() > 0;
        if (_result == "replaced")
            return _kitAnswers.size() == 2;
        return _kitAnswers.size() == 1;
    }

    void verify() override
    {
        std::string answers;
        {
            std::lock_guard<std::mutex> lock(_answersMutex);
            for (const std::string& answer : _kitAnswers)
                answers += answer + '\n';
        }
        if (const std::shared_ptr<DocumentBroker> docBroker =
                getSession(_token)->getDocumentBroker())
            LOK_ASSERT_MESSAGE("Expected a plugin that checks labels",
                               docBroker->filePluginChecksLabels());
        LOK_ASSERT_MESSAGE("Expected no client to see a label request", !_clientGotRequest);

        if (_result == "replaced")
        {
            LOK_ASSERT_EQUAL_MESSAGE("Expected coolwsd's answers",
                                     answerTo(1, "failed") + '\n' + answerTo(2, "allowed") + '\n',
                                     answers);
            LOK_ASSERT_EQUAL_MESSAGE("Expected no upload", std::size_t(0), getUploadCount());
            return;
        }

        std::ifstream recordStream(_recordFile);
        const std::string record((std::istreambuf_iterator<char>(recordStream)),
                                 std::istreambuf_iterator<char>());
        // coolwsd writes the keys of a label in alphabetical order.
        const auto secret = [](const std::string& categories)
        { return "{\"categories\":" + categories + ",\"classification\":\"SECRET\"}"; };
        const std::string firstRun = "0||SECRET|applied||GBR SECRET|{}|" + secret(ReleasableToGbr);
        if (_result != "allowed")
        {
            LOK_ASSERT_EQUAL_MESSAGE("Expected coolwsd's answer", answerTo(1, _result) + '\n',
                                     answers);
            LOK_ASSERT_EQUAL_MESSAGE("Expected one label run", firstRun + '\n', record);
            LOK_ASSERT_EQUAL_MESSAGE("Expected no upload", std::size_t(0), getUploadCount());
            return;
        }

        LOK_ASSERT_EQUAL_MESSAGE("Expected coolwsd's answers",
                                 answerTo(1, "allowed") + '\n' + answerTo(2, "allowed") + '\n',
                                 answers);
        const std::string expected =
            firstRun + '\n' + "0|SECRET|SECRET|changed|GBR SECRET|GBR USA SECRET|" +
            secret(ReleasableToGbr) + '|' + secret(ReleasableToGbrUsa) + '\n' +
            "0|SECRET|SECRET|changed|GBR SECRET|USA SECRET|" + secret(ReleasableToGbr) + '|' +
            secret(ReleasableToUsa) + '\n';
        LOK_ASSERT_EQUAL_MESSAGE("Expected the label runs", expected, record);
        LOK_ASSERT_EQUAL_MESSAGE("Expected the user to keep their view", std::string(),
                                 getRemoved());
    }
};

/// A security label change reaches storage while five users have the document open. coolwsd
/// then asks the file plugin about each of them again, on the document as it is stored now:
/// test/data/file-plugin-label-join refuses "leaver", lets "reader" only read, and fails for
/// "unknown". The refused user and the one without an answer lose their views, the reader stays
/// and can no longer write, and the others are left alone.
class UnitWOPIFilePluginLabelJoin : public SecurityLabelTest
{
public:
    UnitWOPIFilePluginLabelJoin()
        : SecurityLabelTest("UnitWOPIFilePluginLabelJoin",
                            { "editor", "keeper", "reader", "leaver", "unknown" })
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        SecurityLabelTest::configure(config);

        useFilePlugin(config, TDOC "/file-plugin-label-join");
        config.setUInt("storage.wopi.file_plugin.timeout_secs", 30);
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (message == R"(wopi: {"UserCanWrite":false})")
            ++_toldCannotWrite;

        return false;
    }

    bool isSettled() override
    {
        return getRemoved() == "leaver,unknown" && getErrorCount("accessrevoked") >= 1 &&
               getErrorCount("accessunverified") >= 1 && _toldCannotWrite >= 1;
    }

    void verify() override
    {
        LOK_ASSERT_EQUAL_STR("leaver,unknown", getRemoved());
        LOK_ASSERT_EQUAL(std::size_t(1), getErrorCount("accessrevoked"));
        LOK_ASSERT_EQUAL(std::size_t(1), getErrorCount("accessunverified"));
        LOK_ASSERT_MESSAGE("Expected the reader to be unable to change the document",
                           !getSession("reader")->canChangeDocument());
        LOK_ASSERT_EQUAL_MESSAGE("Expected only the reader's browser to be told it cannot write",
                                 1, _toldCannotWrite.load());
        LOK_ASSERT_MESSAGE("Expected the editor to keep the right to change the document",
                           getSession("editor")->canChangeDocument());
        LOK_ASSERT_MESSAGE("Expected the keeper to keep the right to change the document",
                           getSession("keeper")->canChangeDocument());
    }

private:
    /// How many views were sent that their user cannot write.
    std::atomic<int> _toldCannotWrite{ 0 };
};

UnitBase** unit_create_wsd_multi(void)
{
    return new UnitBase* []{
        new UnitWOPIFilePlugin(),
        new UnitWOPIFilePluginRename(),
        new UnitWOPIFilePluginLoadFail("Missing", TDOC "/file-plugin-missing"),
        new UnitWOPIFilePluginLoadFail("BadName", TDOC "/file-plugin-bad-name"),
        new UnitWOPIFilePluginUploadLanded(),
        new UnitWOPIFilePluginSaveRefused(),
        new UnitWOPIFilePluginSaveRefusedNoRetry(),
        new UnitWOPIFilePluginSaveAsRefused(),
        new UnitWOPIFilePluginOutOriginal(),
        new UnitWOPIFilePluginOutFailsOnce(),
        new UnitWOPIFilePluginJoin("editor2", true),
        new UnitWOPIFilePluginJoin("reader", true),
        new UnitWOPIFilePluginJoin("refused", false),
        new UnitWOPIFilePluginSignInDocumentEnds(),
        new UnitWOPIFilePluginSignInAgain(),
        new UnitWOPIFilePluginSignInAgainOtherUser(),
        new UnitWOPIFilePluginLabel("Allowed", "editor", TDOC "/file-plugin-label",
                                    "Allowed,Allowed,Allowed"),
        new UnitWOPIFilePluginLabel("Refused", "label-refused", TDOC "/file-plugin-label",
                                    "Refused,Refused,Refused"),
        new UnitWOPIFilePluginLabel("Unlisted", "editor", TDOC "/file-plugin-label-unlisted",
                                    std::string()),
        new UnitWOPIFilePluginLabelRequest("Allowed", "editor", "allowed"),
        new UnitWOPIFilePluginLabelRequest("Refused", "label-refused", "refused"),
        new UnitWOPIFilePluginLabelRequest("Failed", "label-failed", "failed"),
        new UnitWOPIFilePluginLabelRequest("Replaced", "editor", "replaced"),
        new UnitWOPIFilePluginLabelJoin(),
        nullptr,
    };
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
