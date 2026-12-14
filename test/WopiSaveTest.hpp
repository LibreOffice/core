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

#pragma once

#include <JailUtil.hpp>
#include <common/FileUtil.hpp>
#include <common/Message.hpp>
#include <common/Unit.hpp>
#include <test/WopiTestServer.hpp>
#include <test/lokassert.hpp>

#include <Poco/Util/LayeredConfiguration.h>

#include <atomic>
#include <chrono>
#include <fstream>
#include <string>
#include <string_view>
#include <thread>

#include <fcntl.h>
#include <sys/file.h>

/// While this file exists in the jail, the first background save child does not save.
constexpr std::string_view HoldFirstSaveStamp = "holdfirstsave";

/// While this file exists in the jail, a later background save child does not save.
constexpr std::string_view HoldLaterSaveStamp = "holdlatersave";

/// A background save child holds a lock on this file from its start until it exits.
constexpr std::string_view SaveChildLock = "savechild.lock";

/// The first background save child creates this file when it starts.
constexpr std::string_view FirstSaveStartedStamp = "firstsavestarted";

/// A background save child creates this file when another save child still runs.
constexpr std::string_view SaveChildrenOverlapStamp = "savechildrenoverlap";

/// A test of saves to WOPI storage. It loads the document, types 'a' and saves. Only the saves
/// that the test asks for upload the document, and a failed save fails the test.
class WopiSaveTest : public WopiTestServer
{
protected:
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitModifiedStatus, WaitUploads) _phase;

    std::atomic<int> _uploads;
    std::atomic<int> _saveRequests;
    std::atomic<int> _saveResults;

    explicit WopiSaveTest(const std::string& name)
        : WopiTestServer(name)
        , _phase(Phase::Load)
        , _uploads(0)
        , _saveRequests(0)
        , _saveResults(0)
    {
        setHasKitHooks();
        setTimeout(std::chrono::seconds(60));
    }

    /// The Kit holds the background saves until releaseSaves.
    void holdSaves()
    {
        TST_LOG("Holding saves in the Kit");
        std::ofstream firstStamp(getJailTmpPath(HoldFirstSaveStamp));
        std::ofstream laterStamp(getJailTmpPath(HoldLaterSaveStamp));
    }

    void releaseLaterSaves()
    {
        TST_LOG("Releasing the later saves in the Kit");
        FileUtil::removeFile(getJailTmpPath(HoldLaterSaveStamp));
    }

    void releaseSaves()
    {
        TST_LOG("Releasing the saves in the Kit");
        FileUtil::removeFile(getJailTmpPath(HoldFirstSaveStamp));
        FileUtil::removeFile(getJailTmpPath(HoldLaterSaveStamp));
    }

    /// Whether a background save child started while another one still ran.
    bool haveSaveChildrenOverlapped()
    {
        return FileUtil::Stat(getJailTmpPath(SaveChildrenOverlapStamp)).exists();
    }

    /// Types the character in the view of the connection with the given index.
    void typeCharacter(char character, int connection = 0)
    {
        WSD_CMD_BY_CONNECTION_INDEX(connection, "key type=input char=" +
                                                    std::to_string(static_cast<int>(character)) +
                                                    " key=0");
        WSD_CMD_BY_CONNECTION_INDEX(connection, "key type=up char=0 key=512");
    }

    void typeFirstEdit()
    {
        TRANSITION_STATE(_phase, Phase::WaitModifiedStatus);
        typeCharacter('a');
    }

    /// The document is loaded. By default the first edit follows at once.
    virtual void onLoaded() { typeFirstEdit(); }

    /// The first edit has modified the document. By default it is saved.
    virtual void onFirstEdit() { WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0"); }

public:
    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);

        config.setInt("per_document.idlesave_duration_secs", 0);
        config.setInt("per_document.autosave_duration_secs", 0);
    }

    bool filterSessionInput(Session*, const char* buffer, std::size_t length,
                            std::unique_ptr<std::vector<char>>& /*replace*/) override
    {
        if (std::string_view(buffer, length).starts_with("save "))
            TST_LOG("Save request " << ++_saveRequests);

        return false;
    }

    bool onFilterLOKitMessage(const std::shared_ptr<Message>& message) override
    {
        if (message->firstTokenMatches("unocommandresult:") &&
            message->contains("\".uno:Save\""))
        {
            TST_LOG("Save result " << ++_saveResults << ": [" << message->firstLine() << ']');
        }

        return false;
    }

    bool onDocumentError(const std::string& message) override
    {
        TST_LOG("onDocumentError: [" << message << ']');
        LOK_ASSERT_MESSAGE("No save fails", message.find("savefailed") == std::string::npos);
        return false;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        // A save command result tells the pages whether a save reached storage.
        if (message.starts_with("commandresult:") &&
            message.find("\"command\": \"save\"") != std::string_view::npos)
        {
            TST_LOG("Save command result: [" << message << ']');
            LOK_ASSERT_MESSAGE("No save fails",
                               message.find("\"success\": false") == std::string_view::npos);
        }

        return false;
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);

        onLoaded();
        return true;
    }

    bool onDocumentModified(const std::string& message) override
    {
        TST_LOG("onDocumentModified: [" << message << ']');
        if (_phase != Phase::WaitModifiedStatus)
            return true;

        TRANSITION_STATE(_phase, Phase::WaitUploads);
        onFirstEdit();
        return true;
    }

    void invokeWSDTest() override
    {
        if (_phase != Phase::Load)
            return;

        TRANSITION_STATE(_phase, Phase::WaitLoadStatus);

        TST_LOG("Load: initWebsocket");
        initWebsocket("/wopi/files/0?access_token=anything");
        WSD_CMD("load url=" + getWopiSrc());
    }

private:
    /// The jail's own /tmp is resolved first, because buildLocalPathToJail creates a directory for
    /// every component it is given.
    std::string getJailTmpPath(std::string_view name)
    {
        const std::string jailTmp = FileUtil::buildLocalPathToJail(
            JailUtil::isMountNamespacesEnabled(), getJailRoot(), "/tmp/");
        return jailTmp + '/' + std::string(name);
    }
};

/// Inside the Kit: the first background save child waits while HoldFirstSaveStamp exists, and a
/// later child waits while HoldLaterSaveStamp exists.
class UnitKitHoldSave : public UnitKit
{
    static std::string getTmpPath(std::string_view name)
    {
        // The temporary directory of this process is the tmp directory of its own jail.
        return FileUtil::getSysTempDirectoryPath() + '/' + std::string(name);
    }

    /// A child saves after 10 s even when the stamp is still there. A first child that ends
    /// before it holds makes the next child hold as the first one, for those 10 s.
    void waitWhileStampExists(std::string_view name)
    {
        const std::string path = getTmpPath(name);
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (FileUtil::Stat(path).exists())
        {
            if (std::chrono::steady_clock::now() > deadline)
            {
                TST_LOG("Stamp file " << path << " is still there after 10 s, saving now");
                return;
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }

public:
    UnitKitHoldSave()
        : UnitKit("UnitKitHoldSave")
    {
    }

    void postBackgroundSaveFork() override
    {
        // The descriptor stays open, so the lock lasts until this process exits.
        const int lockFd = ::open(getTmpPath(SaveChildLock).c_str(), O_CREAT | O_RDWR, 0600);
        LOK_ASSERT_MESSAGE("The background save child opens its lock file", lockFd >= 0);
        if (::flock(lockFd, LOCK_EX | LOCK_NB) != 0)
        {
            TST_LOG("Another background save child still runs");
            std::ofstream overlapStamp(getTmpPath(SaveChildrenOverlapStamp));
            waitWhileStampExists(HoldLaterSaveStamp);
            return;
        }

        if (FileUtil::Stat(getTmpPath(FirstSaveStartedStamp)).exists())
        {
            waitWhileStampExists(HoldLaterSaveStamp);
            return;
        }

        std::ofstream startedStamp(getTmpPath(FirstSaveStartedStamp));
        startedStamp.close();
        waitWhileStampExists(HoldFirstSaveStamp);
    }
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
