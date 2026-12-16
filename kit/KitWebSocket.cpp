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
 * The main entry point for the COKit process serving
 * a document editing session.
 */

#include <config.h>

#include "KitWebSocket.hpp"

// Work around a problem in Poco 1.14.2 and/or Visual Studio and clang-cl: Include <typeinfo> here.
#include <typeinfo>

#include <common/Anonymizer.hpp>
#include <common/JsonUtil.hpp>
#include <common/SaveResult.hpp>
#include <common/Seccomp.hpp>
#include <common/SigUtil.hpp>
#include <common/TraceEvent.hpp>
#include <common/Uri.hpp>
#include <common/Util.hpp>
#include <kit/ChildSession.hpp>
#include <kit/Kit.hpp>

#include <Poco/URI.h>

#include <sstream>
#include <thread>

#include <sys/types.h>

#ifndef _WIN32
#include <sys/wait.h>
#include <sysexits.h>
#endif


void KitWebSocketHandler::handleMessage(const std::vector<char>& data)
{
    // To get A LOT of Trace Events, to exercise their handling, uncomment this:
    // ProfileZone profileZone("KitWebSocketHandler::handleMessage");

    std::string message(data.data(), data.size());

    if (!Util::isMobileApp() && UnitKit::get().filterKitMessage(this, message))
        return;

    StringVector tokens = StringVector::tokenize(message);

    LOG_DBG(_socketName << ": recv [" << [&](auto& log) {
        for (const auto& token : tokens)
        {
            // Don't log user-data, there are anonymized versions that get logged instead.
            if (tokens.startsWith(token, "jail") || tokens.startsWith(token, "author") ||
                tokens.startsWith(token, "name") || tokens.startsWith(token, "url"))
                continue;

            std::string tokenStr = tokens.getParam(token);

            std::string::size_type pos = tokenStr.find("\"Author\":{\"type\":\"string\",\"value\":\"");
            if (pos != std::string::npos) {
                auto start = tokenStr.find("\"value\":\"", pos) + 9;
                auto end = tokenStr.find('\"', start);
                std::string value = tokenStr.substr(start, end - start);
                tokenStr.replace(start, end - start, Anonymizer::anonymize(value));
            }

            log << tokenStr << ' ';
        }
    });

    // Note: Syntax or parsing errors here are unexpected and fatal.
    if (SigUtil::getTerminationFlag())
    {
        LOG_DBG("Too late, TerminationFlag is set, we're going down");
    }
    else if (tokens.equals(0, "session"))
    {
        const std::string sessionId = tokens[1];
        _docKey = tokens[2];
        const std::string docId = tokens[3];
        // The optional appdocid token names the document of the app, which can differ from the
        // one that this kit thread was started for.
        uint32_t mobileAppDocId = _mobileAppDocId;
        tokens.getUInt32(4, "appdocid", mobileAppDocId);
        const std::string url = Uri::decode(_docKey);
        if (Anonymizer::enabled())
        {
            const std::string fileId = Uri::getFilenameFromURL(url);
            Anonymizer::mapAnonymized(
                fileId,
                fileId); // Identity mapping, since fileId is already obfuscated
        }

        if (!_document)
        {
#if !DOCS_SHARE_PROCESS
            ProcUtil::setThreadName("kit" SHARED_DOC_THREADNAME_SUFFIX + docId);
#endif
            _document = std::make_shared<Document>(
                _loKit, _jailId, _docKey, docId, url,
                std::static_pointer_cast<WebSocketHandler>(shared_from_this()), mobileAppDocId);
            _ksPoll->setDocument(_document);

            // We need to send the process name information to WSD if Trace Event recording is enabled (but
            // not turned on) because it might be turned on later.
            // We can do this only after creating the Document object.
            TraceEvent::emitOneRecordingIfEnabled(
                std::string("{\"name\":\"process_name\",\"ph\":\"M\",\"args\":{\"name\":\"") +
                "Kit-" + docId + "\"},\"pid\":" + std::to_string(ProcUtil::getProcessId()) +
                ",\"tid\":" + std::to_string(ProcUtil::getThreadId()) + "},\n");
        }

        // Validate and create session.
        if (!(url == _document->getUrl() && _document->createSession(sessionId)))
        {
            LOG_DBG("CreateSession failed.");
        }
    }
    else if (!Util::isFuzzing() && tokens.equals(0, "exit"))
    {
        if (!Util::isMobileApp())
        {
            LOG_INF("Terminating immediately due to parent 'exit' command.");
            flushTraceEventRecordings();
            // flushes logging
            if (_document)
                _document->joinThreads();
            _document.reset();
            if (!Util::isKitInProcess())
                Util::forcedExit(EX_OK);
            else
                SigUtil::setTerminationFlag();
        }
        else
        {
            // The document is finished with, so the view held open for a session that was
            // coming back goes now and the engine disposes of the document.
            if (_document)
                _document->destroyKeptView();

#if DOCS_SHARE_PROCESS
            LOG_INF("Setting our KitSocketPoll's termination flag due to 'exit' command.");
            std::unique_lock<std::mutex> lock(_ksPoll->termination->mutex);
            _ksPoll->termination->flag = true;
            _ksPoll->termination->cv.notify_all();
#else
            LOG_INF("Setting TerminationFlag due to 'exit' command.");
            SigUtil::setTerminationFlag();
#endif
            _document.reset();
#if DOCS_SHARE_PROCESS
            // The connection to wsd closes here, as it does when a kit process exits, so wsd sees
            // the kit gone at once.
            shutdownAfterWriting();
#endif
        }
    }
    else if (tokens.equals(0, "tile") || tokens.equals(0, "tilecombine") ||
             tokens.equals(0, "getslide") ||
             tokens.equals(0, "paintwindow") || tokens.equals(0, "resizewindow") ||
             tokens.equals(0, "remotedocevent") || tokens.equals(0, "pythoncomputeresult:") ||
             COOLProtocol::getFirstToken(tokens[0], '-') == "child")
    {
        if (_document)
        {
            _document->queueMessage(message);
        }
        else
        {
            LOG_WRN("No document while processing " << tokens[0] << " request.");
        }
    }
    else if (!Util::isFuzzing() && tokens.size() == 3 && tokens.equals(0, "setconfig"))
    {
#if !MOBILEAPP
        // Currently only rlimit entries are supported.
        if (!Rlimit::handleSetrlimitCommand(tokens))
        {
            LOG_ERR("Unknown setconfig command: " << message);
        }
#endif
    }
    else if (!Util::isFuzzing() && tokens.equals(0, "setloglevel"))
    {
        Log::setLevel(tokens[1]);
    }
    else if constexpr (!Util::isFuzzing())
    {
        LOG_ERR("Bad or unknown token [" << tokens[0] << ']');
    }
}

void KitWebSocketHandler::enableProcessInput(bool enable)
{
    LOG_TRC("Kit socket - input processing now: " <<
            (enable ? "enabled" : "disabled") <<
            " was " <<
            (WebSocketHandler::processInputEnabled() ? "enabled" : "disabled"));
    WebSocketHandler::enableProcessInput(enable);

    // Wake up poll to process data from socket input buffer
    if (enable && _ksPoll)
        _ksPoll->wakeup();
}

void KitWebSocketHandler::shutdownForBackgroundSave()
{
    // Don't shutdown the app when this socket closes
    _backgroundSaver = true;
}

void KitWebSocketHandler::onDisconnect()
{
    if (_backgroundSaver)
    {
        LOG_TRC("Ignoring hard disconnect of duplicate kit -> wsd socket in wsd");
        return;
    }

    if (!Util::isMobileApp())
    {
        //FIXME: We could try to recover.
        LOG_ERR("Kit for DocBroker ["
                << _docKey
                << "] connection lost without exit arriving from wsd.");
        if (Util::isKitInProcess()) {
            SigUtil::setTerminationFlag();
        } else {
            Util::forcedExit(EX_OK);
        }
    }
#if DOCS_SHARE_PROCESS
    {
        std::unique_lock<std::mutex> lock(_ksPoll->termination->mutex);
        _ksPoll->termination->flag = true;
        _ksPoll->termination->cv.notify_all();
    }
#endif
    _ksPoll.reset();
}

// transient background save child message handler

void BgSaveChildWebSocketHandler::handleMessage(const std::vector<char>& data)
{
    LOG_DBG(_socketName << ": recv from parent [" <<
            COOLProtocol::getAbbreviatedMessage(data));
}

void BgSaveChildWebSocketHandler::onDisconnect()
{
    LOG_TRC("Disconnected background web socket to parent kit");
    UnitKit::get().preBackgroundSaveExit();
#if !MOBILEAPP
    Document::shutdownBackgroundWatchdog();
#endif
    Util::forcedExit(EX_OK);
}

BgSaveChildWebSocketHandler::~BgSaveChildWebSocketHandler()
{
    LOG_TRC("Close web socket to parent kit");
}

// Kit handler for messages from transient background save Kit

BgSaveParentWebSocketHandler::BgSaveParentWebSocketHandler(
    const std::string& socketName, const pid_t childPid, std::shared_ptr<Document> document,
    const std::shared_ptr<ChildSession>& session, BackgroundForkPurpose purpose,
    const BackgroundExportHandlers& exportHandlers)
    : WebSocketHandler(/* isClient = */ false, /* isMasking */ false)
    , _childPid(childPid)
    , _saveCompleted(false)
    , _childReaped(false)
    , _socketName(socketName)
    , _document(std::move(document))
    , _session(session)
    , _purpose(purpose)
    , _exportFinished(exportHandlers.finished)
    , _exportInForeground(exportHandlers.runInForeground)
{
    _document->bgSaveStarted();
}

BgSaveParentWebSocketHandler::~BgSaveParentWebSocketHandler() { _document->bgSaveEnded(); }

void BgSaveParentWebSocketHandler::terminateSave(const std::string &reason)
{
    LOG_TRC("terminating bgsave: " << reason);

    // Hard terminate the bgsave child
    sendTextMessage("exit");
    shutdown(true, "unexpected dialog");

    reportFailure(reason);
}

void BgSaveParentWebSocketHandler::endForNewerSave()
{
    if (!_saveCompleted)
    {
        // Each save sent to the kit gets exactly one result.
        LOG_DBG("A newer save replaces the background save of process " << _childPid);
        sendFailedSaveResult("replaced by a newer save", /*replaced=*/true);
    }

    shutdown(true, "newer save");

#if !MOBILEAPP
    // The child exits as soon as it sees the socket close. The kit closes the socket only on a
    // later poll, so this shuts it down now.
    if (const std::shared_ptr<StreamSocket> socket = getSocket().lock())
        net::shutdownDescriptor(socket->getFD());

    // A child in slow I/O, or one that unmaps a large memory, takes longer to exit. After the
    // limit the kit goes on and reaps the child later. The watchdog of the child calls _Exit
    // within 20 ms of the close, and its other threads then end before they run more code.
    static constexpr std::chrono::milliseconds waitLimit(2000);
    static constexpr std::chrono::milliseconds slowWait(100);
    const auto start = std::chrono::steady_clock::now();
    int status = 0;
    pid_t waitResult;
    for (;;)
    {
        waitResult = ::waitpid(_childPid, &status, WNOHANG);
        if (waitResult != 0 && !(waitResult < 0 && errno == EINTR))
            break;
        if (std::chrono::steady_clock::now() - start >= waitLimit)
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    const int waitErrno = errno;
    const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start);
    if (waitResult == 0)
    {
        LOG_WRN("Background save process " << _childPid << " has not exited after " << elapsed
                                           << ", the newer save starts anyway");
        return;
    }

    _childReaped = true;
    if (waitResult < 0)
    {
        LOG_DBG("Background save process " << _childPid << " was reaped already: "
                                           << Util::symbolicErrno(waitErrno));
        return;
    }

    std::ostringstream end;
    if (WIFSIGNALED(status))
        end << "ended by signal " << SigUtil::signalName(WTERMSIG(status));
    else
        end << "exited with code " << WEXITSTATUS(status);
    if (elapsed >= slowWait)
        LOG_WRN("Background save process " << _childPid << ' ' << end.str() << " after "
                                           << elapsed);
    else
        LOG_DBG("Background save process " << _childPid << ' ' << end.str() << " after "
                                           << elapsed);
#endif
}

void BgSaveParentWebSocketHandler::terminateExportForForeground(const std::string& reason)
{
    if (_saveCompleted)
    {
        LOG_DBG("Forked export is already completed: " << reason);
        return;
    }

    LOG_TRC("Taking the export back from the forked process: " << reason);

    // Hard terminate the child: the copy it wrote is of no use now.
    sendTextMessage("exit");
    shutdown(true, "export needs a dialog");

    // Nothing more is expected of the child, so its going is not a failure.
    _saveCompleted = true;

    if (_exportInForeground)
        _exportInForeground();
}

void BgSaveParentWebSocketHandler::reportFailure(const std::string &reason)
{
    if (_purpose == BackgroundForkPurpose::Export)
    {
        LOG_WRN("Background export failed " << reason);
        finishExport(false);
        return;
    }

    reportFailedSave(reason);
}

void BgSaveParentWebSocketHandler::finishExport(bool success)
{
    // A child can crash after it has reported, and the export then has its answer already.
    if (_saveCompleted)
        return;

    _saveCompleted = true;
    if (_exportFinished)
        _exportFinished(success);
}

std::string BgSaveParentWebSocketHandler::buildFailedSaveResult(const std::string& reason,
                                                                bool replaced)
{
    // wsd reads the result text of a failed save and passes it on to the client in the save
    // error, so the reason ends up in the client's log.
    return std::string("{ \"commandName\": \".uno:Save\", \"success\": false, "
                       "\"background\": true, ") +
           (replaced ? "\"replaced\": true, " : "") +
           "\"result\": { \"type\": \"string\", \"value\": \"" +
           JsonUtil::escapeJSONValue(reason) + "\" } }";
}

void BgSaveParentWebSocketHandler::sendFailedSaveResult(const std::string& reason, bool replaced)
{
    _document->sendFrame("client-" + _session->getId() + " unocommandresult: " +
                             buildFailedSaveResult(reason, replaced),
                         WSOpCode::Text);

    // The next save writes the edits of this one only when the document is modified.
    _document->updateModifiedOnFailedBgSave();
    _saveCompleted = true;
}

void BgSaveParentWebSocketHandler::reportFailedSave(const std::string &reason)
{
    // A child that ends after its save has a result, for example after a newer save replaced
    // it, adds nothing to that result.
    if (_saveCompleted)
    {
        LOG_DBG("Background save of process " << _childPid << " has a result already: "
                                              << reason);
        return;
    }

    // next time we get a non-background save.
    _document->disableBgSave(reason);

    // Synthesize a failed save result
    // FIXME: could this allow another new manual save to race against the ongoing bgsave ?
    // either way - that's better than hanging and blocking if we get interactive dialogs on save.
    sendFailedSaveResult(reason, /*replaced=*/false);
}

bool BgSaveParentWebSocketHandler::isBenignBgSaveJSDialog(const std::string& jsdialogPayload)
{
    Poco::JSON::Object::Ptr object;
    if (!JsonUtil::parseJSON(jsdialogPayload, object))
        return false;

    std::string jsontype;
    if (!JsonUtil::findJSONValue(object, "jsontype", jsontype))
        return false;

    // Every other type is a bar, a panel, a picker or a context menu, which the engine only
    // builds when somebody clicks one.
    if (jsontype == "dialog")
    {
        // A dialog that opens arrives whole, with no action. An update, an action or a close
        // changes a dialog that was already open in the Kit before the fork.
        std::string action;
        return JsonUtil::findJSONValue(object, "action", action) &&
               (action == "close" || action == "update" || action == "action");
    }

    return jsontype != "unknown";
}

bool BgSaveParentWebSocketHandler::isNewBgSaveWindowDialog(const std::string& windowPayload)
{
    Poco::JSON::Object::Ptr object;
    if (!JsonUtil::parseJSON(windowPayload, object))
        return false;

    std::string action;
    std::string type;
    return JsonUtil::findJSONValue(object, "action", action) && action == "created" &&
           JsonUtil::findJSONValue(object, "type", type) && type == "dialog";
}

void BgSaveParentWebSocketHandler::handleDialogInChild(const std::string& reason)
{
    // The work has ended once its result arrived, so a dialog that opens afterwards has nothing
    // left to end.
    if (_saveCompleted)
    {
        LOG_DBG("Forked work is already completed: " << reason);
        return;
    }

    // The forked process has no client of its own to answer a question, so the work moves to
    // where one is. A download is waiting on this export, so run it here rather than give up on
    // it as a save does.
    if (_purpose == BackgroundForkPurpose::Export)
    {
        terminateExportForForeground("Export needs an answer only the Kit can get: " + reason);
        return;
    }

    terminateSave("Unexpected dialog: " + reason);
}

void BgSaveParentWebSocketHandler::handleMessage(const std::vector<char>& data)
{
    const StringVector tokens = StringVector::tokenize(data.data(), data.size());

    // Only accept messages that make sense
    if (tokens[1] != "error:" &&
        tokens[1] != "jsdialog:" &&
        tokens[1] != "progress:" &&
        tokens[1] != "traceevent:" &&
        tokens[1] != "forcedtraceevent:" &&
        tokens[1] != "exportresult:" &&
        tokens[1] != "unocommandresult:" &&
        tokens[1] != "window:")
    {
        LOG_TRC("Ignore un-wanted message from bg child: " <<
                COOLProtocol::getAbbreviatedMessage(data));
        return;
    }

    // A dialog drawn as a bitmap opens with a window message and waits for an answer, as a
    // JSDialog does. The other window messages repaint the forked process's copies of windows,
    // which nobody sees.
    if (tokens[1] == "window:")
    {
        if (isNewBgSaveWindowDialog(tokens.cat(' ', 2)))
            handleDialogInChild(COOLProtocol::getAbbreviatedMessage(data));
        else
            LOG_TRC("Ignore window message from bg child: "
                    << COOLProtocol::getAbbreviatedMessage(data));
        return;
    }

    LOG_DBG(_socketName << ": recv from bg child [" <<
            COOLProtocol::getAbbreviatedMessage(data));

    if (tokens[1] == "exportresult:")
    {
        // The reply the client waits for depends on what the parent kept of the request,
        // so the parent sends it rather than forwarding this on.
        std::string success;
        finishExport(tokens.size() > 2 &&
                     COOLProtocol::getTokenString(tokens[2], "success", success) &&
                     success == "true");
        return;
    }

    if (tokens[1] == "jsdialog:")
    {
        if (isBenignBgSaveJSDialog(tokens.cat(' ', 2)))
        {
            LOG_DBG("Unexpected but benign jsdialog message from bgsave process " <<
                    COOLProtocol::getAbbreviatedMessage(data));
            return;
        }

        handleDialogInChild(COOLProtocol::getAbbreviatedMessage(data));
        return;
    }

    // An export that goes wrong says nothing about whether saving still works.
    if (tokens[1] == "error:" && _purpose == BackgroundForkPurpose::Save)
        _document->disableBgSave("on save error");

    // Status update messages are stuck in the bgsave's Idle CallbackFlushHandler
    if (tokens[1] == "unocommandresult:")
    {
        std::string msg(data.data(), data.size());
        Poco::JSON::Object::Ptr object;
        if (JsonUtil::parseJSON(msg, object) &&
            object->get("commandName").toString() == ".uno:Save")
        {
            handleBgSaveResult(object, tokens);
            return;
        }
    }

    // Messages already include client-foo prefixes inherited from ourselves
    _document->sendFrame(std::string_view(data.data(), data.size()), WSOpCode::Text);
}

void BgSaveParentWebSocketHandler::handleBgSaveResult(Poco::JSON::Object::Ptr& object,
                                                    const StringVector & tokens)
{
    LOG_DBG("Handling background save .uno:Save result");

    // Mark as background save result
    object->set("background", true);

    // Generate updated JSON
    std::ostringstream oss;
    object->stringify(oss);

    // Modify original message:
    // client-00e unocommandresult: { "commandName": ".uno:Save", "success": true, ...
    // to:
    // client-00e unocommandresult: {"background":true,"commandName":".uno:Save", ...

    // <client> <command> <JSON>
    std::string newMsg = tokens[0] + " " + tokens[1] + " " + oss.str();

    _document->sendFrame(newMsg, WSOpCode::Text);

    const SaveResult::Result saveResult = SaveResult::parse(object);
    switch (saveResult.outcome)
    {
        case SaveResult::Outcome::Saved:
            _document->notifySyntheticUnmodifiedState();
            _session->saveLogUiBackground();
            break;

        case SaveResult::Outcome::Unmodified:
            LOG_DBG("Background save wrote nothing, the document is unmodified");
            _document->notifySyntheticUnmodifiedState();
            break;

        case SaveResult::Outcome::Failed:
            _document->updateModifiedOnFailedBgSave();
            LOG_DBG("Failed to save, not synthesizing modified state");
            _document->disableBgSave("on failed save");
            break;

        case SaveResult::Outcome::Unknown:
            // The save ran, but may not have written the document, so the document stays modified
            // and a later save writes it for sure. Saving in the background goes on.
            _document->updateModifiedOnFailedBgSave();
            LOG_DBG("Background save did not say whether it wrote the document");
            break;
    }
    _saveCompleted = true;
}

void BgSaveParentWebSocketHandler::onDisconnect()
{
    LOG_TRC("Disconnected background web socket to child " << _childPid);

    if constexpr (!Util::isMobileAppBuild())
    {
        if (!_childReaped)
        {
            // reap and de-zombify children.
            const auto [ret, sig] = SigUtil::reapZombieChild(_childPid, /*sighandler=*/false);
            if (sig)
                reportFailure(std::string("crashed with status ") + SigUtil::signalName(sig));
            else if (ret <= 0)
                LOG_DBG("Background save process disconnected but not terminated yet "
                        << _childPid);
        }
    }

    if (!_saveCompleted)
        reportFailure("terminated without saving");

    WebSocketHandler::onDisconnect(); // Invoke the default handler.
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
