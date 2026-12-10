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

/*
 * The main entry point for the COKit process serving
 * a document editing session.
 */

#include <net/WebSocketHandler.hpp>
#include <Poco/JSON/Object.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

class ChildSession;
class Document;
class KitQueue;
class KitSocketPoll;

struct COKit;

enum class BackgroundForkPurpose : std::uint8_t;
struct BackgroundExportHandlers;

class KitWebSocketHandler final : public WebSocketHandler
{
    std::string _socketName;
    std::shared_ptr<COKit> _loKit;
    std::string _jailId;
    std::string _docKey; ///< When we get it while creating a new view.
    std::shared_ptr<Document> _document;
    std::shared_ptr<KitSocketPoll> _ksPoll;
    const unsigned _mobileAppDocId;
    bool _backgroundSaver;

public:
    KitWebSocketHandler(const std::string& socketName, const std::shared_ptr<COKit>& loKit,
                        const std::string& jailId, std::shared_ptr<KitSocketPoll> ksPoll,
                        unsigned mobileAppDocId)
        : WebSocketHandler(/* isClient = */ true, /* isMasking */ false)
        , _socketName(socketName)
        , _loKit(loKit)
        , _jailId(jailId)
        , _ksPoll(std::move(ksPoll))
        , _mobileAppDocId(mobileAppDocId)
        , _backgroundSaver(false)
    {
    }

    // [-loplugin:unnecessaryoverride]
    ~KitWebSocketHandler()
    {
        // Just to make it easier to set a breakpoint
    }

    void shutdownForBackgroundSave();

protected:
    virtual void handleMessage(const std::vector<char>& data) override;
    virtual void enableProcessInput(bool enable = true) override;
    virtual void onDisconnect() override;
};

/// WebSocket for a background save child process to talk to its parent Kit
class BgSaveChildWebSocketHandler final : public WebSocketHandler
{
    std::string _socketName;

public:
    BgSaveChildWebSocketHandler(const std::string& socketName)
        : WebSocketHandler(/* isClient = */ true, /* isMasking */ false)
        , _socketName(socketName)
    {
    }

    ~BgSaveChildWebSocketHandler();

protected:
    virtual void handleMessage(const std::vector<char>& data) override;
    virtual void onDisconnect() override;
};

/// WebSocket for a Kit process to talk to its background save child
class BgSaveParentWebSocketHandler final : public WebSocketHandler
{
    pid_t _childPid;
    bool _saveCompleted;
    /// Whether waitpid has collected the child already.
    bool _childReaped;
    std::string _socketName;
    std::shared_ptr<Document> _document;
    std::shared_ptr<ChildSession> _session;
    BackgroundForkPurpose _purpose;
    /// The parent's part once an export ends, empty for a save. See BackgroundExportHandlers.
    std::function<void(bool success)> _exportFinished;
    std::function<void()> _exportInForeground;

public:
    BgSaveParentWebSocketHandler(const std::string& socketName, const pid_t childPid,
                                 std::shared_ptr<Document> document,
                                 const std::shared_ptr<ChildSession>& session,
                                 BackgroundForkPurpose purpose,
                                 const BackgroundExportHandlers& exportHandlers);

    ~BgSaveParentWebSocketHandler();

    // Decide if it is not an interactive prompt that the user must answer.
    static bool isBenignBgSaveJSDialog(const std::string& jsdialogPayload);

    // Whether the payload of a window message tells of a dialog that has just opened. Such a
    // dialog is drawn as a bitmap rather than built as a JSDialog.
    static bool isNewBgSaveWindowDialog(const std::string& windowPayload);

    // The .uno:Save result JSON for a background save that ended without an answer from Core.
    // It has the shape of Core's own answer, with the reason as the result text. A replaced
    // result also has "replaced": true, for a save that a newer save follows.
    static std::string buildFailedSaveResult(const std::string& reason, bool replaced = false);

    /// Ends the child because a newer save replaces its save, and waits up to 2 s until the child
    /// is gone. wsd gets a failed result for the save, unless the child has already reported one.
    void endForNewerSave();

protected:
    virtual void handleMessage(const std::vector<char>& data) override;
    virtual void onDisconnect() override;

    // interpret internal save result and report it
    void handleBgSaveResult(Poco::JSON::Object::Ptr& object,
                          const StringVector & tokens);

    // something weird happened, cleanup & report save failure
    void terminateSave(const std::string &reason);

    // A dialog opened in the forked process, which has no client to answer it. An export moves
    // to this process, and a save fails.
    void handleDialogInChild(const std::string& reason);

    // End a forked export and run it in this process, where its dialog can be answered.
    void terminateExportForForeground(const std::string& reason);

    // let WSD know something went wrong during the save
    void reportFailedSave(const std::string &reason);

    // Sends wsd a failed result for the save, and marks the document as modified when the
    // save may have missed edits.
    void sendFailedSaveResult(const std::string& reason, bool replaced);

    // let the client know the work the child was forked for did not happen
    void reportFailure(const std::string &reason);

    // Hand the end of an export to the parent's handler, once, whichever way it ended.
    void finishExport(bool success);
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
