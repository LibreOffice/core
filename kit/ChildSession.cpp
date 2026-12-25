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
 * Kit process child session handling COKit commands.
 * Classes: ChildSession - Document session command processing
 */

#include <config.h>

#include "ChildSession.hpp"

#include <common/Common.hpp>

#if APP_HAS_SETTINGS_STORE
#include <common/SettingsStorage.hpp>
#endif

#include <cstdlib>

#include <common/Anonymizer.hpp>
#include <common/Clipboard.hpp>
#include <common/ClipboardData.hpp>
#include <common/CommandControl.hpp>
#include <common/ConfigUtil.hpp>
#include <common/FileUtil.hpp>
#include <common/HexUtil.hpp>
#include <common/JsonUtil.hpp>
#include <common/LoadCommand.hpp>
#include <common/Log.hpp>
#include <common/NumUtil.hpp>
#include <common/Png.hpp>
#include <common/SpookyV2.h>
#include <common/Thumbnail.hpp>
#include <common/TraceEvent.hpp>
#include <common/Unit.hpp>
#include <common/Uri.hpp>
#include <common/Util.hpp>
#include <common/base64.hpp>
#include <kit/KitHelper.hpp>
#include <kit/PythonComputeEmitter.hpp>
#include <kit/SlideCompressor.hpp>

#include <COKit/COKit.hxx>

#include <Poco/Path.h>
#include <Poco/StreamCopier.h>
#include <Poco/URI.h>
#include <Poco/BinaryReader.h>
#if !MOBILEAPP
#include <Poco/Net/HTTPResponse.h>
#include <Poco/Net/HTTPSClientSession.h>
#include <Poco/Net/SSLManager.h>
#include <Poco/Net/KeyConsoleHandler.h>
#include <Poco/Net/AcceptCertificateHandler.h>
#endif

#ifdef __ANDROID__
#include <androidapp.hpp>
#endif

#ifdef IOS
#include "DocumentViewController.h"
#endif

#if WASMAPP
#include <wasmapp.hpp>
#endif

#include <algorithm>
#include <cstdint>
#include <cassert>
#include <climits>
#include <fstream>
#include <cctype>
#include <cstdio>
#include <iomanip>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <zlib.h>
#include <zstd.h>

using Poco::JSON::Object;
using Poco::JSON::Parser;
using Poco::URI;

using namespace COOLProtocol;

bool ChildSession::NoCapsForKit = false;

namespace {

/// Formats the uno command information for logging
std::string formatUnoCommandInfo(const std::string_view unoCommand)
{
    // E.g. '2023-09-06 12:19:32', matching systemd format.
    std::string recorded_time = Util::getTimeNow("%Y-%m-%d %T");

    std::string unoCommandInfo;
    unoCommandInfo.reserve(unoCommand.size() * 2);

    // unoCommand(sessionId) : command - time
    unoCommandInfo.append("unoCommand");
    unoCommandInfo.append(" : ");
    unoCommandInfo.append(Util::eliminatePrefix(unoCommand,".uno:"));
    unoCommandInfo.append(" - ");
    unoCommandInfo.append(std::move(recorded_time));

    return unoCommandInfo;
}

}

ChildSession::ChildSession(const std::shared_ptr<ProtocolHandlerInterface>& protocol,
                           const std::string& id, const std::string& jailId,
                           const std::string& jailRoot, Document& docManager)
    : Session(protocol, "ToMaster-" + id, id, false)
    , _jailId(jailId)
    , _jailRoot(jailRoot)
    , _docManager(&docManager)
    , _viewId(-1)
    , _isDocLoaded(false)
    , _isDocPasswordToModifyEntered(false)
    , _copyToClipboard(false)
    , _canonicalViewId(CanonicalViewId::Invalid)
    , _isDumpingTiles(false)
    , _clientVisibleArea(0, 0, 0, 0)
    , _urpContext(nullptr)
    , _hasURP(false)
{
#if !MOBILEAPP
    if (isURPEnabled())
    {
        LOG_WRN("URP is enabled in the config: Starting a URP tunnel for this session ["
                << getName() << "]");

        _hasURP = startURP(docManager.getLOKit(), &_urpContext);

        if (!_hasURP)
            LOG_INF("Failed to start a URP bridge for this session [" << getName()
                                                                      << "], disabling URP");
    }
#endif
    LOG_INF("ChildSession ctor [" << getName() << "]. JailRoot: [" << _jailRoot << ']');
}

ChildSession::~ChildSession()
{
    LOG_INF("~ChildSession dtor [" << getName() << ']');
    disconnect();

    if (_hasURP)
    {
        _docManager->getLOKit()->stopURP(_urpContext);
    }

    // The iframe that would have answered this session's in-flight proxy listener calls is gone:
    cancelPendingProxyCalls();
}

void ChildSession::cancelPendingProxyCalls() {
    if (_docManager != nullptr)
    {
        _docManager->getLOKit()->detachProxyCallback(this);
        std::set<std::string> callIds;
        {
            std::scoped_lock lock(_pendingProxyCallIdsMutex);
            callIds.swap(_pendingProxyCallIds);
        }
        for (const std::string& callId : callIds)
        {
            _docManager->getLOKit()->cancelProxyCall(callId);
        }
    }
}

void ChildSession::disconnect()
{
    if (!isDisconnected())
    {
        if (_viewId >= 0)
        {
            if (_docManager != nullptr)
            {
                _docManager->onUnload(*this);

                // Notify that we've unloaded this view.
                std::ostringstream oss;
                oss << "unloaded: viewid=" << _viewId
                    << " views=" << _docManager->getViewsCount();
                sendTextFrame(oss.str());
            }
        }
        else
        {
            LOG_WRN("Skipping unload on incomplete view [" << getName()
                                                           << "], viewId: " << _viewId);
        }

// This shuts down the shared socket, which is not what we want.
//        Session::disconnect();
    }
}

namespace
{
    // disable Watchdog for scope
    class WatchdogGuard
    {
    public:
        WatchdogGuard()
        {
            // disable watchdog - we want to just watch interactive responsiveness
            if (KitSocketPoll* kitPoll = KitSocketPoll::getMainPoll())
                kitPoll->disableWatchdog();
        }

        ~WatchdogGuard()
        {
            // reenable watchdog
            if (KitSocketPoll* kitPoll = KitSocketPoll::getMainPoll())
                kitPoll->enableWatchdog();
        }
    };
}

bool ChildSession::_handleInput(const char *buffer, std::size_t length)
{
    const std::string_view message(buffer, length);
    LOG_TRC("handling [" << getAbbreviatedMessage(message) << ']');
    const std::string firstLine = getFirstLine(message);
    const StringVector tokens = StringVector::tokenize(firstLine.data(), firstLine.size());

    // if _clientVisibleArea.getWidth() == 0, then it is probably not a real user.. probably is a convert-to or similar
    LogUiCommands logUndoRelatedcommandAtfunctionEnd(*this, &tokens);
    if (_isDocLoaded && Log::isLogUIEnabled() && _clientVisibleArea.getWidth() != 0)
    {
        std::string undoCountString(getLOKitDocument()->getCommandValues(".uno:UndoCount"));
        logUndoRelatedcommandAtfunctionEnd._lastUndoCount = !undoCountString.empty() ? atoi(undoCountString.c_str()) : 0;
    }

    if (COOLProtocol::tokenIndicatesUserInteraction(tokens[0]))
    {
        // Keep track of timestamps of incoming client messages that indicate user activity.
        updateLastActivityTime();
    }

    if (tokens.size() > 0 && tokens.equals(0, "useractive") && getLOKitDocument() != nullptr)
    {
        LOG_DBG("Handling message after inactivity of " << getInactivityMS());
        setIsActive(true);

        // Client is getting active again.
        // Send invalidation and other sync-up messages.
        getLOKitDocument()->setView(_viewId);

        std::string curPart("0");
        int curMode = 0;
        if (getLOKitDocument()->getDocumentType() != COKitDocumentType::TEXT)
        {
            curPart = getLOKitDocument()->getPart();
            curMode = getLOKitDocument()->getEditMode();
        }

        // Notify all views about updated view info
        _docManager->notifyViewInfo();

        if (getLOKitDocument()->getDocumentType() != COKitDocumentType::TEXT)
        {
            sendTextFrame("curpart: part=" + curPart);
            sendTextFrame("setpart: part=" + curPart);
        }

        // Invalidate if we have to
        // TODO instead just a "_invalidate" flag, we should remember / grow
        // the rectangle to invalidate; invalidating everything is sub-optimal
        if (_stateRecorder.isInvalidate())
        {
            const std::string payload = "0, 0, 1000000000, 1000000000, " +
                curPart + ", " + std::to_string(curMode);
            loKitCallback(COKitCallbackType::INVALIDATE_TILES, payload);
        }

        for (const auto& viewPair : _stateRecorder.getRecordedViewEvents())
        {
            for (const auto& eventPair : viewPair.second)
            {
                const RecordedEvent& event = eventPair.second;
                LOG_TRC("Replaying missed view event: " << viewPair.first << ' '
                                                        << kitCallbackTypeToString(event.getType())
                                                        << ": " << event.getPayload());
                loKitCallback(event.getType(), event.getPayload());
            }
        }

        for (const auto& eventPair : _stateRecorder.getRecordedEvents())
        {
            const RecordedEvent& event = eventPair.second;
            LOG_TRC("Replaying missed event: " << kitCallbackTypeToString(event.getType()) << ": "
                                               << event.getPayload());
            loKitCallback(event.getType(), event.getPayload());
        }

        for (const auto& pair : _stateRecorder.getRecordedStates())
        {
            LOG_TRC("Replaying missed state-change: " << pair.second);
            loKitCallback(COKitCallbackType::STATE_CHANGED, pair.second);
        }

        for (const auto& event : _stateRecorder.getRecordedEventsVector())
        {
            LOG_TRC("Replaying missed event (part of sequence): " <<
                    kitCallbackTypeToString(event.getType()) << ": " << event.getPayload());
            loKitCallback(event.getType(), event.getPayload());
        }

        _stateRecorder.clear();

        LOG_TRC("Finished replaying messages.");
    }

    if (tokens.equals(0, "dummymsg"))
    {
        // Just to update the activity of a view-only client.
        return true;
    }
    else if (tokens.equals(0, "commandvalues"))
    {
        return getCommandValues(tokens);
    }
    else if (tokens.equals(0, "dialogevent"))
    {
        return dialogEvent(tokens);
    }
    else if (tokens.equals(0, "windowcommand") && tokens.equals(2, "close") && !_isDocLoaded)
    {
        // A dialog the load opens, such as the text import dialog, can be closed before the
        // document exists. The close goes to the dialog as the event of its close button.
        getLOKit()->sendDialogEvent(NumUtil::u64FromString(tokens[1], 0), DialogCloseEvent);
        return true;
    }
    else if (tokens.equals(0, "load"))
    {
        if (_isDocLoaded)
        {
            sendTextFrameAndLogError("error: cmd=load kind=docalreadyloaded");
            return false;
        }

        std::chrono::steady_clock::time_point timeStart = std::chrono::steady_clock::now();

        // Disable processing of other messages while loading document
        InputProcessingManager processInput(getProtocol(), false);
        // disable watchdog while loading
        WatchdogGuard watchdogGuard;
        _isDocLoaded = loadDocument(tokens);

        LogUiCommands uiLog(*this);
        uiLog.logSaveLoad("load", Poco::URI(getJailedFilePath()).getPath(), timeStart);

        LOG_TRC("isDocLoaded state after loadDocument: " << _isDocLoaded);
        return _isDocLoaded;
    }
    else if (tokens.equals(0, "extractlinktargets"))
    {
        if (tokens.size() < 2)
        {
            sendTextFrameAndLogError("error: cmd=extractlinktargets kind=syntax");
            return false;
        }

        if (!_isDocLoaded)
        {
            sendTextFrameAndLogError("error: cmd=extractlinktargets kind=docnotloaded");
            return false;
        }

        assert(!getDocURL().empty());
        assert(!getJailedFilePath().empty());

        std::string json;
        // Interactive AI calls run against the live in-memory document so the
        // result reflects unsaved edits (a heading the user just typed must
        // appear in the picker, since the subsequent filter=text scoped read
        // would see it too). Writer wires .uno:ExtractLinkTargets through
        // getCommandValues; document types without that command fall back to
        // the disk-reload path below. Non-interactive callers (the HTTP
        // /cool/extract-link-targets endpoint) always use the reload.
        if (tokens.equals(1, "url=interactive"))
        {
            std::string data(getLOKitDocument()->getCommandValues(".uno:ExtractLinkTargets"));
            if (!data.empty())
                json = std::move(data);
        }
        if (json.empty())
        {
            std::string data(
                _docManager->getLOKit()->extractRequest(getJailedFilePath().c_str()));
            if (!data.empty())
                json = std::move(data);
        }
        if (json.empty())
        {
            LOG_TRC("extractRequest returned no data.");
            sendTextFrame("extractedlinktargets: { }");
            return false;
        }

        LOG_TRC("Extracted link targets: " << json);
        bool success = sendTextFrame("extractedlinktargets: " + json);

        return success;
    }
    else if (tokens.equals(0, "extractdocumentstructure"))
    {
        if (tokens.size() < 2)
        {
            sendTextFrameAndLogError("error: cmd=extractdocumentstructure kind=syntax");
            return false;
        }

        if (!_isDocLoaded)
        {
            sendTextFrameAndLogError("error: cmd=extractdocumentstructure kind=docnotloaded");
            return false;
        }

        assert(!getDocURL().empty());
        assert(!getJailedFilePath().empty());

        std::string filter;
        if (tokens.size() > 2)
        {
            getTokenString(tokens[2], "filter", filter);
        }

        std::string json;
        // TODO: route every filter through the live document (the branch below),
        // not just text, so structure and text reflect the same unsaved state.
        // Needs: confirm the trackchanges/slides extractors are side-effect-free
        // on the live doc, and re-test each filter. The reload path stays for the
        // HTTP /cool/extract-document-structure endpoint, which has no live session.
        if (filter.starts_with("text"))
        {
            // The body-text filter reads the live in-memory document so it
            // reflects unsaved edits and (for Calc) the active sheet and an
            // optional cell range. The other structure filters run against an
            // on-disk reload via extractDocumentStructureRequest.
            const std::string command = ".uno:ExtractDocumentStructure?filter=" + filter;
            std::string data(getLOKitDocument()->getCommandValues(command.c_str()));
            if (!data.empty())
                json = std::move(data);
        }
        else
        {
            std::string data(_docManager->getLOKit()->extractDocumentStructureRequest(
                getJailedFilePath().c_str(), filter.c_str()));
            if (!data.empty())
                json = std::move(data);
        }

        if (json.empty())
        {
            LOG_TRC("extractDocumentStructureRequest returned no data.");
            sendTextFrame("extracteddocumentstructure: { }");
            return false;
        }

        LOG_TRC("Extracted document structure: " << json);
        bool success = sendTextFrame("extracteddocumentstructure: " + json);

        return success;
    }
    else if (tokens.equals(0, "transformdocumentstructure"))
    {
        if (tokens.size() < 3)
        {
            sendTextFrameAndLogError("error: cmd=transformdocumentstructure kind=syntax");
            return false;
        }

        if (!_isDocLoaded)
        {
            sendTextFrameAndLogError("error: cmd=transformdocumentstructure kind=docnotloaded");
            return false;
        }

        assert(!getDocURL().empty());
        assert(!getJailedFilePath().empty());

        const std::string command = ".uno:TransformDocumentStructure";

        std::string encodedTransformQueryJSON;
        getTokenString(tokens[2], "transform", encodedTransformQueryJSON);

        if (encodedTransformQueryJSON.empty())
        {
            LOG_TRC("Transformation JSON was not provided.");
            return false;
        }
        // Send encoded string, this way it survive until it arrive at core.
        const std::string arguments = "{"
            "\"DataJson\":{"
                "\"type\":\"string\","
                "\"value\":\"" + encodedTransformQueryJSON + "\""
            "}}";

        // An interactive session, and a request that names notify=true, get the outcome of the
        // transform as a transformeddocumentstructure: message. Other requests go on to save the
        // document whatever the outcome.
        std::string url;
        getTokenString(tokens[1], "url", url);
        const bool notify =
            url == "interactive" || (tokens.size() > 3 && tokens.equals(3, "notify=true"));

        // A spreadsheet has no transforms to apply.
        if (notify && getLOKitDocument()->getDocumentType() == COKitDocumentType::SPREADSHEET)
        {
            sendTextFrame("transformeddocumentstructure: {\"success\":false,\"error\":\"A "
                          "spreadsheet has no transforms. Only text documents and presentations "
                          "can be transformed.\"}");
            return true;
        }

        try
        {
            getLOKitDocument()->postUnoCommand(command.c_str(), arguments.c_str(), notify);
        }
        catch (const std::exception& exc)
        {
            LOG_ERR("transformdocumentstructure: postUnoCommand failed: " << exc.what());
            sendTextFrameAndLogError("error: cmd=transformdocumentstructure kind=parseerror");
        }

        LOG_TRC("Transformation JSON application was requested.");

        return true;
    }
    else if (tokens.equals(0, "getthumbnail"))
    {
        if (tokens.size() < 3)
        {
            sendTextFrameAndLogError("error: cmd=getthumbnail kind=syntax");
            return false;
        }

        if (!_isDocLoaded)
        {
            sendTextFrameAndLogError("error: cmd=getthumbnail kind=docnotloaded");
            return false;
        }

        int x, y;
        if (!getTokenInteger(tokens[1], "x", x))
            x = 0;

        if (!getTokenInteger(tokens[2], "y", y))
            y = 0;

        bool success = false;

        // Size of thumbnail in pixels
        constexpr int width = 1200;
        constexpr int height = 630;

        // Unclear what this "zoom" level means
        constexpr float zoom = 2;

        // The magic number 15 is the number of twips per pixel for a resolution of 96 pixels per
        // inch, which apparently is some "standard".
        constexpr int widthTwips = width * 15 / zoom;
        constexpr int heightTwips = height * 15 / zoom;
        constexpr int offsetXTwips = 15 * 15; // start 15 pixels before the target to get a clearer thumbnail
        constexpr int offsetYTwips = 15 * 15;

        std::vector<char> pngThumbnail;
        if (renderToPng(width, height, x - offsetXTwips, y - offsetYTwips, widthTwips, heightTwips,
                        std::string(), /*preview=*/false, pngThumbnail))
        {
            std::ostringstream oss;
            oss << "sendthumbnail:\n";
            oss.write(pngThumbnail.data(), pngThumbnail.size());

            std::string sendThumbnailCommand = oss.str();
            success = sendBinaryFrame(sendThumbnailCommand.data(), sendThumbnailCommand.size());
        }
        else
        {
            LOG_ERR("Encoding thumbnail failed.");
            std::string error = "sendthumbnail: error";
            sendTextFrame(error.data(), error.size());
            success = false;
        }

        return success;
    }
    else if (tokens.equals(0, "getslidesheet"))
    {
        if (!_isDocLoaded)
        {
            LOG_ERR("getslidesheet: the document is not loaded.");
            const std::string error = "sendslidesheet: error";
            sendTextFrame(error.data(), error.size());
            return false;
        }

        return renderSlideSheet();
    }
    else if (tokens.equals(0, "addconfig"))
    {
#if APP_HAS_SETTINGS_STORE
        // No jail to stage into, and no need of one: the engine reads the
        // configuration out of the user's own profile, which is where the
        // settings dialog writes it.
        const Poco::Path presetsPath(Desktop::getUserConfigRoot());
        // The user's dictionaries are kept in the store too, as its wordbook group, with the rest
        // of the user's settings. A word the user adds goes there.
        Poco::Path dictionaryFolder(presetsPath);
        dictionaryFolder.pushDirectory("wordbook");
        getLOKit()->setOption("userdictionaryfolder",
                              Poco::URI(dictionaryFolder).toString().c_str());
#else
        const Poco::Path presetsPath(getJailRoot() + JAILED_CONFIG_ROOT);
#endif
        // "reset" puts the server's settings back before the user's are
        // applied, for settings the user dropped from their own.
        const bool reset = tokens.size() > 1 && tokens.equals(1, "reset");
        getLOKit()->setOption(reset ? "resetconfig" : "addconfig",
                              Poco::URI(presetsPath).toString().c_str());
    }
    else if (tokens.equals(0, "userpersistence"))
    {
        if (tokens.size() >= 2)
        {
            // It belongs to the view, which is normally created later and
            // picks it up then (see Document::load).
            setUserSettingsRole(userSettingsRoleFromState(tokens[1]));
            if (_isDocLoaded && getLOKitDocument())
            {
                getLOKitDocument()->setView(_viewId);
                getLOKitDocument()->setViewOption("userpersistence",
                                                  getUserPersistenceState().c_str());
            }
        }
    }
    else if (tokens.equals(0, "setsessionreadonly"))
    {
        // Accepted before the view is loaded too, when the load command carries the state.
        return setSessionReadOnly();
    }
    else if (!_isDocLoaded)
    {
        sendTextFrameAndLogError("error: cmd=" + tokens[0] + " kind=nodocloaded");
        return false;
    }
    else if (tokens.equals(0, "setclientpart"))
    {
        return setClientPart(tokens);
    }
    else if (tokens.equals(0, "selectclientpart"))
    {
        return selectClientPart(tokens);
    }
    else if (tokens.equals(0, "moveselectedclientparts"))
    {
        return moveSelectedClientParts(tokens);
    }
    else if (tokens.equals(0, "setpage"))
    {
        return setPage(tokens);
    }
    else if (tokens.equals(0, "status"))
    {
        return getStatus();
    }
    else if (tokens.equals(0, "editwithpassword"))
    {
        return editWithPassword(tokens);
    }
    else if (tokens.equals(0, "getslide"))
    {
        return renderSlide(tokens);
    }
    else if (tokens.equals(0, "paintwindow"))
    {
        return renderWindow(tokens);
    }
    else if (tokens.equals(0, "resizewindow"))
    {
        return resizeWindow(tokens);
    }
    else if (tokens.equals(0, "tile") || tokens.equals(0, "tilecombine"))
    {
        assert(false && "Tile traffic should go through the DocumentBroker-LoKit WS.");
    }
    else if (tokens.equals(0, "blockingcommandstatus"))
    {
#if (ENABLE_FEATURE_LOCK || ENABLE_FEATURE_RESTRICTION || ENABLE_DEBUG) && !MOBILEAPP
        return updateBlockingCommandStatus(tokens);
#endif
    }
    else
    {
        // All other commands are such that they always require a COKitDocument session,
        // i.e. need to be handled in a child process.

        assert(Util::isFuzzing() ||
               tokens.equals(0, "clientzoom") ||
               tokens.equals(0, "clientvisiblearea") ||
               tokens.equals(0, "outlinestate") ||
               tokens.equals(0, "reportmousepointer") ||
               tokens.equals(0, "setlocalcellcursor") ||
               tokens.equals(0, "selectobjects") ||
               tokens.equals(0, "convertobjects") ||
               tokens.equals(0, "deleteobjects") ||
               tokens.equals(0, "setobjectpoints") ||
               tokens.equals(0, "splitobjectpath") ||
               tokens.equals(0, "setobjectpathclosed") ||
               tokens.equals(0, "setobjectgluepoint") ||
               tokens.equals(0, "insertobjectgluepoint") ||
               tokens.equals(0, "deleteobjectgluepoint") ||
               tokens.equals(0, "setobjectgluepointwayout") ||
               tokens.equals(0, "setobjectgluepointanchor") ||
               tokens.equals(0, "setobjecttransform") ||
               tokens.equals(0, "setobjectcontrolpoint") ||
               tokens.equals(0, "setobjecthandle") ||
               tokens.equals(0, "cropobject") ||
               tokens.equals(0, "formcontrol") ||
               tokens.equals(0, "selectcells") ||
               tokens.equals(0, "setconnectorend") ||
               tokens.equals(0, "downloadas") ||
               tokens.equals(0, "getchildid") ||
               tokens.equals(0, "gettextselection") ||
               tokens.equals(0, "getclipboard") ||
               tokens.equals(0, "clipboardhascontents") ||
               tokens.equals(0, "setclipboard") ||
               tokens.equals(0, "paste") ||
               tokens.equals(0, "insertfile") ||
               tokens.equals(0, "insertfilelist") ||
               tokens.equals(0, "videoposter") ||
               tokens.equals(0, "slideimport") ||
               tokens.equals(0, "slidelink") ||
               tokens.equals(0, "linkedfile") ||
               tokens.equals(0, "key") ||
               tokens.equals(0, "textinput") ||
               tokens.equals(0, "windowkey") ||
               tokens.equals(0, "mouse") ||
               tokens.equals(0, "windowmouse") ||
               tokens.equals(0, "windowgesture") ||
               tokens.equals(0, "uno") ||
               tokens.equals(0, "save") ||
               tokens.equals(0, "selecttext") ||
               tokens.equals(0, "windowselecttext") ||
               tokens.equals(0, "selectgraphic") ||
               tokens.equals(0, "inplaceobjectarea") ||
               tokens.equals(0, "resetselection") ||
               tokens.equals(0, "saveas") ||
               tokens.equals(0, "exportas") ||
               tokens.equals(0, "useractive") ||
               tokens.equals(0, "userinactive") ||
               tokens.equals(0, "viewparked") ||
               tokens.equals(0, "windowcommand") ||
               tokens.equals(0, "asksignaturestatus") ||
               tokens.equals(0, "rendershapeselection") ||
               tokens.equals(0, "removetextcontext") ||
               tokens.equals(0, "textcursor") ||
               tokens.equals(0, "setcellcursor") ||
               tokens.equals(0, "dialogevent") ||
               tokens.equals(0, "completefunction")||
               tokens.equals(0, "formfieldevent") ||
               tokens.equals(0, "traceeventrecording") ||
               tokens.equals(0, "sallogoverride") ||
               tokens.equals(0, "allowlinkupdate") ||
               tokens.equals(0, "originaldocumenturl") ||
               tokens.equals(0, "setviewreadonly") ||
               tokens.equals(0, "rendersearchresult") ||
               tokens.equals(0, "contentcontrolevent") ||
               tokens.equals(0, "filepickerresult") ||
               tokens.equals(0, "linkpickerresult") ||
               tokens.equals(0, "a11ystate") ||
               tokens.equals(0, "firsttilesent") ||
               tokens.equals(0, "geta11yfocusedparagraph") ||
               tokens.equals(0, "geta11ycaretposition") ||
               tokens.equals(0, "seta11ycaretincell") ||
               tokens.equals(0, "toggletiledumping") ||
               tokens.equals(0, "getpresentationinfo") ||
               tokens.equals(0, "exportslides") ||
               tokens.equals(0, "executescript") ||
               tokens.equals(0, "proxyreturn") ||
               tokens.equals(0, "getslidesections") ||
               tokens.equals(0, "getslidecontenthashes") ||
               tokens.equals(0, "createvectorthumbnail"));

        ProfileZone pz("ChildSession::_handleInput:" + tokens[0]);

        // The callbacks go out after the whole batch, so the number covers them. A rejected command
        // counts as applied too: it changed nothing, so the document the callbacks report already
        // reflects everything up to its number.
        noteInputSequence(tokens);

        if (tokens.equals(0, "clientzoom"))
        {
            return clientZoom(tokens);
        }
        else if (tokens.equals(0, "clientvisiblearea"))
        {
            return clientVisibleArea(tokens);
        }
        else if (tokens.equals(0, "outlinestate"))
        {
            return outlineState(tokens);
        }
        else if (tokens.equals(0, "reportmousepointer"))
        {
            return reportMousePointer(tokens);
        }
        else if (tokens.equals(0, "setlocalcellcursor"))
        {
            return setLocalCellCursor(tokens);
        }
        else if (tokens.equals(0, "selectobjects"))
        {
            return selectObjects(tokens);
        }
        else if (tokens.equals(0, "convertobjects"))
        {
            return convertObjects(tokens);
        }
        else if (tokens.equals(0, "deleteobjects"))
        {
            return deleteObjects(tokens);
        }
        else if (tokens.equals(0, "setobjectpoints"))
        {
            return setObjectPoints(tokens);
        }
        else if (tokens.equals(0, "splitobjectpath"))
        {
            return splitObjectPath(tokens);
        }
        else if (tokens.equals(0, "setobjectpathclosed"))
        {
            return setObjectPathClosed(tokens);
        }
        else if (tokens.equals(0, "setobjectgluepoint"))
        {
            return setObjectGluePoint(tokens);
        }
        else if (tokens.equals(0, "insertobjectgluepoint"))
        {
            return insertObjectGluePoint(tokens);
        }
        else if (tokens.equals(0, "deleteobjectgluepoint"))
        {
            return deleteObjectGluePoint(tokens);
        }
        else if (tokens.equals(0, "setobjectgluepointwayout"))
        {
            return setObjectGluePointWayOut(tokens);
        }
        else if (tokens.equals(0, "setobjectgluepointanchor"))
        {
            return setObjectGluePointAnchor(tokens);
        }
        else if (tokens.equals(0, "setobjecttransform"))
        {
            return setObjectTransform(tokens);
        }
        else if (tokens.equals(0, "setobjectcontrolpoint"))
        {
            return setObjectControlPoint(tokens);
        }
        else if (tokens.equals(0, "setobjecthandle"))
        {
            return setObjectHandle(tokens);
        }
        else if (tokens.equals(0, "cropobject"))
        {
            return cropObject(tokens);
        }
        else if (tokens.equals(0, "formcontrol"))
        {
            return formControl(tokens);
        }
        else if (tokens.equals(0, "selectcells"))
        {
            return selectCells(tokens);
        }
        else if (tokens.equals(0, "setconnectorend"))
        {
            return setConnectorEnd(tokens);
        }
        else if (tokens.equals(0, "downloadas"))
        {
#if defined(QTAPP)
            try
            {
                return downloadAs(tokens);
            }
            catch (const std::exception& exc)
            {
                LOG_ERR("downloadas failed with an exception: " << exc.what());
                std::string id;
                getTokenString(tokens, "id", id);
                sendTextFrameAndLogError("error: cmd=downloadas kind=saveasfailed id=" + id);
                return false;
            }
#else
            return downloadAs(tokens);
#endif
        }
        else if (tokens.equals(0, "getchildid"))
        {
            return getChildId();
        }
        else if (tokens.equals(0, "gettextselection")) // deprecated.
        {
            return getTextSelection(tokens);
        }
        else if (tokens.equals(0, "getclipboard"))
        {
            return getClipboard(tokens);
        }
        else if (tokens.equals(0, "clipboardhascontents")) {
            getLOKitDocument()->setView(_viewId);
            sendTextFrame(
                std::string("clipboardhascontents: ")
                + (getLOKitDocument()->hasClipboardContents() ? "true" : "false"));
            return true;
        }
        else if (tokens.equals(0, "setclipboard"))
        {
            return setClipboard(tokens);
        }
        else if (tokens.equals(0, "paste"))
        {
            return paste(buffer, length, tokens);
        }
        else if (tokens.equals(0, "insertfile"))
        {
            return insertFile(tokens);
        }
        else if (tokens.equals(0, "videoposter"))
        {
            return setVideoPoster(tokens);
        }
        else if (tokens.equals(0, "insertfilelist"))
        {
            return insertFileList(buffer, length, tokens);
        }
        else if (tokens.equals(0, "slideimport"))
        {
            return slideImportInsert(tokens);
        }
        else if (tokens.equals(0, "slidelink"))
        {
            return slideLink(tokens);
        }
        else if (tokens.equals(0, "linkedfile"))
        {
            return linkedFile(tokens);
        }
        else if (tokens.equals(0, "key"))
        {
            return keyEvent(tokens, LokEventTargetEnum::Document);
        }
        else if (tokens.equals(0, "textinput"))
        {
            return extTextInputEvent(tokens);
        }
        else if (tokens.equals(0, "windowkey"))
        {
            return keyEvent(tokens, LokEventTargetEnum::Window);
        }
        else if (tokens.equals(0, "mouse"))
        {
            return mouseEvent(tokens, LokEventTargetEnum::Document);
        }
        else if (tokens.equals(0, "windowmouse"))
        {
            return mouseEvent(tokens, LokEventTargetEnum::Window);
        }
        else if (tokens.equals(0, "windowgesture"))
        {
            return gestureEvent(tokens);
        }
        else if (tokens.equals(0, "uno"))
        {
            // SpellCheckApplySuggestion and AddToWordbook might contain non separator spaces
            if (tokens[1].find(".uno:SpellCheckApplySuggestion") != std::string::npos ||
                tokens[1].find(".uno:LanguageStatus") != std::string::npos ||
                tokens[1].find(".uno:AddToWordbook") != std::string::npos)
            {
                StringVector newTokens;
                newTokens.push_back(tokens[0]);
                newTokens.push_back(firstLine.substr(4)); // Copy the remaining part.
                return unoCommand(newTokens);
            }
            else if (tokens[1].find(".uno:SaveGraphic") != std::string::npos)
            {
                // SaveGraphic is not a document save - it exports an image
                return unoCommand(tokens);
            }
            else if (tokens[1].find(".uno:Save") != std::string::npos)
            {
                LOG_ERR("Unexpected UNO Save command in client");
                // save should go through path below
                assert(false);
                return false;
            }
            else if (tokens[1].find(".uno:SetDocumentProperties") != std::string::npos && tokens.size() == 2)
            {
                // Don't append anything if command has any parameters
                // It maybe json and appending plain string makes everything broken
                std::string PossibleFileExtensions[3] = {"", TO_UPLOAD_SUFFIX + std::string(UPLOADING_SUFFIX), TO_UPLOAD_SUFFIX};
                for (size_t i = 0; i < 3; i++)
                {
                    const auto st = FileUtil::Stat(Poco::URI(getJailedFilePath()).getPath() + PossibleFileExtensions[i]);
                    if (st.exists())
                    {
                        const std::size_t size = (st.good() ? st.size() : 0);
                        std::string addedProperty = firstLine + "?FileSize:string=" + std::to_string(size);
                        StringVector newTokens = StringVector::tokenize(addedProperty.data(), addedProperty.size());
                        return unoCommand(newTokens);
                    }
                }
            }
            else if (tokens[1] == ".uno:Signature" || tokens[1] == ".uno:InsertSignatureLine"
                     || tokens[1] == ".uno:ExportToPDF")
            {
                // See if the command has parameters: if not, annotate with sign cert/key.
                // For .uno:ExportToPDF this puts the certificate on the view before the
                // export dialog is created, so its signature tab is offered.
                if (tokens.size() == 2 && unoSignatureCommand(tokens[1]))
                {
                    // The command has been sent with parameters from user private info, done.
                    return true;
                }
            }

            return unoCommand(tokens);
        }
        else if (tokens.equals(0, "save"))
        {
            bool background = tokens[1] == "background=true";
            SigUtil::addActivity(getId(), (background ? "bg " : "") + firstLine);

            // This save writes the edits of a save that still runs in a child too, and has to be
            // the one that writes the file last.
            if constexpr (!Util::isMobileAppBuild())
                _docManager->endRunningSave();

            StringVector unoSave = StringVector::tokenize("uno .uno:Save " + tokens.cat(' ', 2));

            bool saving = false;
            if (background)
                saving = saveDocumentBackground(unoSave);

            if (!saving)
            { // fallback to foreground save

                if (!Util::isMobileApp())
                    UnitKit::get().preSaveHook();

                // Disable processing of other messages while saving document
                InputProcessingManager processInput(getProtocol(), false);
                // disable watchdog while saving
                WatchdogGuard watchdogGuard;

                std::chrono::steady_clock::time_point timeStart = std::chrono::steady_clock::now();
                bool result = unoCommand(unoSave);
                if (result)
                {
#if WASMAPP
                    saveToServer();
#endif
                    LogUiCommands uiLog(*this);
                    uiLog.logSaveLoad("save", Poco::URI(getJailedFilePath()).getPath(), timeStart);
                }

                return result;
            }

            return true;
        }
        else if (tokens.equals(0, "selecttext"))
        {
            return selectText(tokens, LokEventTargetEnum::Document);
        }
        else if (tokens.equals(0, "windowselecttext"))
        {
            return selectText(tokens, LokEventTargetEnum::Window);
        }
        else if (tokens.equals(0, "selectgraphic"))
        {
            return selectGraphic(tokens);
        }
        else if (tokens.equals(0, "inplaceobjectarea"))
        {
            return setInPlaceObjectArea(tokens);
        }
        else if (tokens.equals(0, "resetselection"))
        {
            return resetSelection(tokens);
        }
        else if (tokens.equals(0, "saveas"))
        {
            std::chrono::steady_clock::time_point timeStart = std::chrono::steady_clock::now();
            bool result = saveAs(tokens);
            if (result)
            {
                LogUiCommands uiLog(*this);
                uiLog.logSaveLoad("saveas", Poco::URI(getJailedFilePath()).getPath(), timeStart);
            }
            return result;
        }
        else if (tokens.equals(0, "exportas"))
        {
            std::chrono::steady_clock::time_point timeStart = std::chrono::steady_clock::now();
            bool result = exportAs(tokens);
            if (result)
            {
                LogUiCommands uiLog(*this);
                uiLog.logSaveLoad("exportas", Poco::URI(getJailedFilePath()).getPath(), timeStart);
            }
            return result;
        }
        else if (tokens.equals(0, "useractive"))
        {
            setIsActive(true);
        }
        else if (tokens.equals(0, "userinactive"))
        {
            setIsActive(false);
            _docManager->trimIfInactive();
        }
        else if (tokens.equals(0, "viewparked"))
        {
            int value = 0;
            if (tokens.size() != 2 || !getTokenInteger(tokens[1], "value", value))
            {
                sendTextFrameAndLogError("error: cmd=viewparked kind=syntax");
                return false;
            }
            _docManager->setViewParked(_viewId, value != 0);
        }
        else if (tokens.equals(0, "windowcommand"))
        {
            sendWindowCommand(tokens);
        }
        else if (tokens.equals(0, "asksignaturestatus"))
        {
            askSignatureStatus(buffer, length, tokens);
        }
        else if (tokens.equals(0, "rendershapeselection"))
        {
            return renderShapeSelection(tokens);
        }
        else if (tokens.equals(0, "removetextcontext"))
        {
            return removeTextContext(tokens);
        }
        else if (tokens.equals(0, "textcursor"))
        {
            return setTextCursor(tokens);
        }
        else if (tokens.equals(0, "setcellcursor"))
        {
            return setCellCursor(tokens);
        }
        else if (tokens.equals(0, "completefunction"))
        {
            return completeFunction(tokens);
        }
        else if (tokens.equals(0, "formfieldevent"))
        {
            return formFieldEvent(buffer, length, tokens);
        }
        else if (tokens.equals(0, "contentcontrolevent"))
        {
            return contentControlEvent(tokens);
        }
        else if (tokens.equals(0, "filepickerresult"))
        {
            return filePickerResult(tokens);
        }
        else if (tokens.equals(0, "linkpickerresult"))
        {
            return linkPickerResult(tokens);
        }
        else if (tokens.equals(0, "traceeventrecording"))
        {
            static const bool traceEventsEnabled =
                ConfigUtil::getBool("trace_event[@enable]", false);
            if (traceEventsEnabled)
            {
                if (tokens.size() > 0)
                {
                    if (tokens.equals(1, "start"))
                    {
                        getLOKit()->setOption("traceeventrecording", "start");
                        TraceEvent::startRecording();
                        LOG_INF("Trace Event recording in this Kit process turned on (might have been on already)");
                    }
                    else if (tokens.equals(1, "stop"))
                    {
                        getLOKit()->setOption("traceeventrecording", "stop");
                        TraceEvent::stopRecording();
                        LOG_INF("Trace Event recording in this Kit process turned off (might have been off already)");
                    }
                }
            }
        }
        else if (tokens.equals(0, "sallogoverride"))
        {
            if (tokens.empty() || tokens.equals(1, "default"))
            {
                getLOKit()->setOption("sallogoverride", nullptr);
            }
            else if (tokens.size() > 0 && tokens.equals(1, "off"))
            {
                getLOKit()->setOption("sallogoverride", "-WARN-INFO");
            }
            else if (tokens.size() > 0)
            {
                getLOKit()->setOption("sallogoverride", tokens[1].c_str());
            }
        }
        else if (tokens.equals(0, "originaldocumenturl"))
        {
            // An app that saves its working copy as another file the user chose names that
            // file before the copy is written, so the relative links are written for it.
            std::string encodedUrl;
            std::string url;
            if (tokens.size() == 2 && getTokenString(tokens[1], "url", encodedUrl))
            {
                try
                {
                    URI::decode(encodedUrl, url);
                }
                catch (const Poco::Exception&)
                {
                    url.clear();
                }
            }
            if (!url.starts_with("file://"))
            {
                sendTextFrameAndLogError("error: cmd=originaldocumenturl kind=syntax");
                return false;
            }
            getLOKitDocument()->setView(_viewId);
            getLOKit()->setOption("originaldocumenturl", url.c_str());
        }
        else if (tokens.equals(0, "allowlinkupdate"))
        {
            // The user accepted the per-document prompt to enable external
            // links. Calls setUserAllowsLinkUpdate + link refresh in core.
            getLOKit()->setOption("allowlinkupdate", "");
        }
        else if (tokens.equals(0, "setviewreadonly"))
        {
            // Propagate the browser-side Viewing/Editing toggle to core so it can
            // block direct-canvas interactions (shape drag, arrow-key move) and
            // gate comment/redline commands via the dispatch filter.
            bool readOnly = false;
            std::string value;
            if (tokens.size() > 1 && getTokenString(tokens[1], "value", value))
                readOnly = (value == "true");

            // A document with a password to modify keeps this view read-only
            // until the view has entered that password.
            if (_docManager->hasPasswordToModify() && !_isDocPasswordToModifyEntered)
                readOnly = true;

            // A value of false means that the session may edit. A session that was loaded
            // read-only, such as one for a hybrid PDF, becomes editable here.
            if (!readOnly && isReadOnly())
            {
                setReadOnly(false);
                _docManager->setViewReadOnly(_viewId, false);
            }

            if (getLOKitDocument())
            {
                // Browser only sends setviewreadonly when the user has WOPI
                // write permission, so this path is the Viewing/Editing toggle
                // on a fully editable doc. Block comments and redline management
                // in Viewing mode too - comment-only docs (e.g. PDFs) are set
                // up separately at session start and never reach this branch.
                setLOKitViewReadOnly(readOnly);

                LOG_DBG("setviewreadonly: viewId=" << _viewId
                        << " readOnly=" << readOnly);
            }
        }
        else if (tokens.equals(0, "rendersearchresult"))
        {
            return renderSearchResult(buffer, length, tokens);
        }
        else if (tokens.equals(0, "a11ystate"))
        {
            return setAccessibilityState(tokens[1] == "true");
        }
        else if (tokens.equals(0, "firsttilesent"))
        {
            return firstTileSent();
        }
        else if (tokens.equals(0, "geta11yfocusedparagraph"))
        {
            return getA11yFocusedParagraph();
        }
        else if (tokens.equals(0, "geta11ycaretposition"))
        {
            return getA11yCaretPosition();
        }
        else if (tokens.equals(0, "seta11ycaretincell"))
        {
            return setA11yCaretInCell(tokens);
        }
        else if (tokens.equals(0, "toggletiledumping"))
        {
            setDumpTiles(tokens[1] == "true");
        }
        else if (tokens.equals(0, "exportslides"))
        {
            return exportSlides(tokens);
        }
        else if (tokens.equals(0, "getpresentationinfo"))
        {
            return getPresentationInfo();
        }
        else if (tokens.equals(0, "executescript"))
        {
            return executeScript(buffer, length, tokens);
        }
        else if (tokens.equals(0, "proxyreturn"))
        {
            return proxyReturn(buffer, length);
        }
        else if (tokens.equals(0, "getslidesections"))
        {
            return getSlideSections();
        }
        else if (tokens.equals(0, "getslidecontenthashes"))
        {
            return getSlideContentHashes();
        }
        else if (tokens.equals(0, "createvectorthumbnail"))
        {
            return createVectorThumbnail(tokens);
        }
        else
        {
            assert(Util::isFuzzing() && "Unknown command token.");
        }
    }

    return true;
}

namespace {

    /**
     * Create the 'upload' file regardless of success or failure,
     * because we don't know if the last upload worked or not.
     * DocBroker will have to decide to upload or skip.
     */
    [[maybe_unused]]
    void copyForUpload(const std::string& url)
    {
        const std::string oldName = Poco::URI(url).getPath();
        const std::string newName = oldName + TO_UPLOAD_SUFFIX;
        if (!FileUtil::copyAtomic(oldName, newName, /*preserveTimestamps=*/true))
        {
            // It's not an error if there was no file to copy, when the document isn't modified.
            LOG_TRC_SYS("Failed to copy [" << oldName << "] to [" << newName << ']');
        }
        else
        {
            LOG_TRC("Copied [" << oldName << "] to [" << newName << ']');
        }
    }
}

void ChildSession::parseLoadCommand(const StringVector& tokens, std::string& part)
{
    std::optional<std::string> signatureConfig;
    for (auto& [option, value] : LoadCommand::parse(tokens))
    {
        switch (option)
        {
            case LoadOption::Jail:
                _jailedFilePath = std::move(value);
                break;
            case LoadOption::AnonymizedJail:
                _jailedFilePathAnonym = std::move(value);
                break;
            case LoadOption::AuthorId:
                _userId = std::move(value);
                break;
            case LoadOption::AnonymizedAuthorId:
                _userIdAnonym = std::move(value);
                break;
            case LoadOption::Author:
                _userName = std::move(value);
                break;
            case LoadOption::AnonymizedAuthor:
                _userNameAnonym = std::move(value);
                break;
            case LoadOption::AuthorExtraInfo:
                _userExtraInfo = std::move(value);
                break;
            case LoadOption::AuthorPrivateInfo:
                _userPrivateInfo = std::move(value);
                break;
            case LoadOption::SignatureConfig:
                signatureConfig = std::move(value);
                break;
            case LoadOption::ServerPrivateInfo:
                _serverPrivateInfo = std::move(value);
                break;
            case LoadOption::ReadOnly:
                // The view is writable only when told so, whatever else the value holds.
                _isReadOnly = value != "false";
                break;
            case LoadOption::RemoteLink:
                _isRemoteLink = value == "true";
                break;
            case LoadOption::SecurityLabelApproval:
                _isSecurityLabelApproval = value == "true";
                break;
            case LoadOption::AllowChangeComments:
                _isAllowChangeComments = value == "true";
                break;
            case LoadOption::AllowManageRedlines:
                _isAllowManageRedlines = value == "true";
                break;
            case LoadOption::WatermarkText:
                _watermarkText = std::move(value);
                break;
            case LoadOption::WatermarkOpacity:
                _watermarkOpacity = std::stod(value);
                break;
            case LoadOption::Template:
                _docTemplate = std::move(value);
                break;
            case LoadOption::ThumbnailSizes:
                _thumbnailSizes = Thumbnail::parseSizeList(value);
                LOG_DBG("Read " << _thumbnailSizes.size() << " thumbnail sizes from [" << value
                                << ']');
                break;
            case LoadOption::EnableMacrosExecution:
                _enableMacrosExecution = std::move(value);
                break;
            case LoadOption::MacroSecurityLevel:
                _macroSecurityLevel = std::move(value);
                break;
            case LoadOption::OriginalDocumentUrl:
                _originalDocUrl = std::move(value);
                break;
            case LoadOption::RecoveredFrom:
                setRecoveredFrom(value);
                break;
            case LoadOption::VerifyHost:
                _disableVerifyHost = value == "false";
                break;
            case LoadOption::InFilterOptions:
                _inFilterOptions = std::move(value);
                break;
            case LoadOption::Url:
            case LoadOption::Part:
            case LoadOption::Password:
            case LoadOption::Lang:
            case LoadOption::DeviceFormFactor:
            case LoadOption::Timezone:
            case LoadOption::SpellOnline:
            case LoadOption::FormattingMarks:
            case LoadOption::DarkTheme:
            case LoadOption::DarkBackground:
            case LoadOption::FocusRingColor:
            case LoadOption::ClientVisibleArea:
            case LoadOption::AccessibilityState:
            case LoadOption::VectorRendering:
            case LoadOption::Batch:
                applyBrowserLoadOption(option, std::move(value), part);
                break;
        }
    }

    // The signing certificates are added to the user private info, which is complete now that
    // every option is read.
    if (signatureConfig)
        applySignatureConfig(*signatureConfig);

    if (Anonymizer::enabled())
    {
        Anonymizer::mapAnonymized(_userId, _userIdAnonym);
        Anonymizer::mapAnonymized(_userName, _userNameAnonym);
        Anonymizer::mapAnonymized(_jailedFilePath, _jailedFilePathAnonym);
    }

    disableSpellCheckIfReadOnly();
}

void ChildSession::applySignatureConfig(const std::string& signatureData)
{
    if (_userPrivateInfo.empty())
    {
        LOG_WRN("signatureconfig: User private info not set, skipping signature configuration");
        return;
    }

    if (signatureData == "{}")
    {
        LOG_INF("signatureconfig: Empty signature data received, skipping processing");
        return;
    }

    Poco::JSON::Object::Ptr signatureDataObject;
    if (!JsonUtil::parseJSON(signatureData, signatureDataObject))
    {
        LOG_ERR("signatureconfig: Failed to parse signature data as JSON: " << signatureData);
        return;
    }

    Poco::JSON::Object::Ptr userPrivateInfoObject;
    if (!JsonUtil::parseJSON(_userPrivateInfo, userPrivateInfoObject))
    {
        LOG_ERR("signatureconfig: Failed to parse user private info as JSON: "
                << _userPrivateInfo);
        return;
    }

    setSignToUserPrivateConfig("SignatureCert", signatureDataObject, userPrivateInfoObject);
    setSignToUserPrivateConfig("SignatureKey", signatureDataObject, userPrivateInfoObject);
    setSignToUserPrivateConfig("SignatureCa", signatureDataObject, userPrivateInfoObject);

    _userPrivateInfo = JsonUtil::jsonToString(userPrivateInfoObject);
    LOG_INF("signatureconfig: Successfully updated user private info with signature data");
}

bool ChildSession::setSessionReadOnly()
{
    setReadOnly(true);
    setAllowChangeComments(false);
    setAllowManageRedlines(false);

    if (!_isDocLoaded || !getLOKitDocument())
        return true;

    LOG_INF("View [" << _viewId << "] of session [" << getId() << "] is now read-only");
    setLOKitViewReadOnly(true);
    _docManager->setViewReadOnly(_viewId, true);

    return true;
}

void ChildSession::setLOKitViewReadOnly(bool readOnly)
{
    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->setViewReadOnly(_viewId, readOnly);
    getLOKitDocument()->setAllowChangeComments(_viewId, !readOnly);
    getLOKitDocument()->setAllowManageRedlines(_viewId, !readOnly);
}

bool ChildSession::loadDocument(const StringVector& tokens)
{
    // KitLoadTimings holds the stamps of the process. A process loads more than one view, and in
    // the apps more than one document, so the stamps of this load are kept apart.
    Util::LoadTimings loadTimings;
    loadTimings.record("loadDocumentStart");

    std::string part;
    if (tokens.size() < 2)
    {
        sendTextFrameAndLogError("error: cmd=load kind=syntax");
        return false;
    }

    parseLoadCommand(tokens, part);

    assert(!getDocURL().empty());
    assert(!getJailedFilePath().empty());

#if ENABLE_DEBUG && !MOBILEAPP
    if (std::getenv("PAUSEFORDEBUGGER"))
    {
        std::cerr << getDocURL()
                  << " paused waiting for a debugger to attach: " << ProcUtil::getProcessId()
                  << std::endl;
        SigUtil::setDebuggerSignal();
        pause();
    }
#endif

    SigUtil::addActivity(getId(), "load doc: " + getJailedFilePathAnonym());

    // Note: _isDocLoaded is set on our return.
    const bool isFirstView = !_docManager->isLoaded();

    const bool loaded = _docManager->onLoad(getId(), getJailedFilePathAnonym());
    if (!loaded || _viewId < 0)
    {
        // Failed and communicated with the reason; do not send errors to the client.
        LOG_ERR("Failed to get LoKitDocument instance for [" << getJailedFilePathAnonym() << ']');
        return false;
    }

    assert(getLOKitDocument() && "Expected valid LOKitDocument instance");
    LOG_INF("Created new view with viewid: [" << _viewId << "] for username: ["
                                              << getUserNameAnonym() << "] in session: [" << getId()
                                              << "], template: [" << getDocTemplate() << ']');

    // Requests queued by the on-load recalc (or while no view was live) go out now.
    try
    {
        if (getLOKitDocument()->getDocumentType() == COKitDocumentType::SPREADSHEET)
            pythoncompute::drain(*_docManager);
    }
    catch (const std::exception& ex)
    {
        // The load succeeded; queued requests go out on the next drain.
        LOG_ERR("pythoncompute: post-load drain failed: " << ex.what());
    }

    if (!getDocTemplate().empty())
    {
        // If we aren't chroot-ed, we need to use the absolute path.
        // Because that's where Storage in WSD expects the document.
        std::string url;
        if (!_jailRoot.empty())
        {
            static constexpr std::string_view Protocol = "file://";

            url = std::string(Protocol) + _jailRoot;
            if (getJailedFilePath().starts_with(url))
                url = getJailedFilePath(); // JailedFilePath is already the absolute path.
            else if (getJailedFilePath().starts_with(Protocol))
                url += getJailedFilePath().substr(Protocol.size());
            else
                url += getJailedFilePath();
        }
        else
            url += getJailedFilePath();

        LOG_INF("Saving the template document after loading to ["
                << url << "], jailRoot: [" << _jailRoot << "], jailedFilePath: ["
                << getJailedFilePath() << ']');

        Poco::JSON::Object::Ptr arguments = new Poco::JSON::Object();
        arguments->set("TakeOwnership", JsonUtil::makePropertyValue("boolean", std::string("true")));
        arguments->set("FromTemplate", JsonUtil::makePropertyValue("boolean", std::string("true")));
        const bool success = getLOKitDocument()->saveAs(url.c_str(), nullptr, nullptr,
                                                        JsonUtil::jsonToString(arguments).c_str());
        if (!success)
        {
            LOG_ERR("Failed to save template [" << url << ']');
            return false;
        }

        if (!Util::isMobileApp())
        {
            copyForUpload(url);

            // The thumbnails go with the copy that is uploaded, like after any other save.
            renderThumbnails(Poco::URI(url).getPath() + TO_UPLOAD_SUFFIX);
        }
    }

    getLOKitDocument()->setView(_viewId);

    _docType = LOKitHelper::getDocumentTypeAsString(getLOKitDocument().get());
    if (_docType != "text" && !part.empty())
    {
        // The load option normally names the part by its index in document order, except when
        // reattaching, where it is already the part identifier. The document boundary names parts
        // by their identifiers, so resolve an index to the identifier before selecting it.
        std::string partId;
        int index = 0;
        if (COOLProtocol::stringToInteger(part, index))
            partId = getLOKitDocument()->getPartId(index, 0);
        else if (COOLProtocol::isValidPartId(part))
            partId = std::move(part);

        if (!partId.empty())
            getLOKitDocument()->setPart(partId.c_str());
    }
    _currentPartId = getLOKitDocument()->getPart();

    // Respond by the document status
    LOG_DBG("Sending status after loading view " << _viewId);
    const std::string status = LOKitHelper::documentStatus(getLOKitDocument().get());

    loadTimings.record("loadDocumentEnd");
    const std::string loadTimingMsg = KitLoadTimings.format("loadtiming:", loadTimings);
    if (!loadTimingMsg.empty())
        sendTextFrame(loadTimingMsg);

    // The document has an edit password, so this view is read-only. The client
    // can provide the password with an 'editwithpassword' message to make this
    // view editable. This goes out before the status message, so the server
    // knows the view is locked by the time it counts the view as loaded.
    if (_docManager->hasPasswordToModify() && !_isDocPasswordToModifyEntered)
        sendTextFrame("haspasswordtomodify: true");

    if (status.empty() || !sendTextFrame("status: " + status))
    {
        LOG_ERR("Failed to get/forward document status [" << status << ']');
        return false;
    }

    // Inform everyone (including this one) about updated view info
    _docManager->notifyViewInfo();
    sendTextFrame("editor: " + std::to_string(_docManager->getEditorId()));

    // now we have the doc options parsed and set.
    _docManager->updateActivityHeader();

    // Notify that we've loaded this view.
    std::ostringstream oss;
    oss << "loaded: viewid=" << _viewId << " views=" << _docManager->getViewsCount()
        << " isfirst=" << (isFirstView ? "true" : "false");
    sendTextFrame(oss.str());

    LOG_INF("Loaded session " << getId());
    return true;
}

// attempt to shutdown threads, fork and execute in the background
bool ChildSession::saveDocumentBackground([[maybe_unused]] const StringVector& tokens)
{
    if constexpr (!Util::isMobileAppBuild())
    {
        LOG_TRC("Attempting background save");
        _logUiSaveBackGroundTimeStart = std::chrono::steady_clock::now();

        // Keep the session alive over the lifetime of an async save
        if (_docManager->forkToSave(
                [this, tokens]
                {
                    // Called back in the bgsave process: so do the save !

                    // FIXME: re-directing our sockets perhaps over
                    // a pipe to our parent process ?
                    unoCommand(tokens);

                    // FIXME: did we send our responses properly ? ...
                    SigUtil::addActivity("async save process exiting");

                    LOG_TRC("Finished synchronous background saving ...");
                    // Next: we wait for an async UNO_COMMAND_RESULT on .uno:Save
                    // cf. Document::handleSaveMessage.
                },
                getViewId(), BackgroundForkPurpose::Save))
        {
            LOG_TRC("saveDocumentBackground returns successful start");
            return true;
        }

        // fork failed
    }

    return false;
}

void ChildSession::updateStatusAfterCallback()
{
    // An edit can send thousands of comment callbacks at once, and building the status takes
    // long, so a batch sends it once.
    if (_inCallbackBatch)
        _statusPending = true;
    else
        getStatus();
}

void ChildSession::endCallbackBatch(bool sendStatus)
{
    _inCallbackBatch = false;
    if (!_statusPending)
        return;
    _statusPending = false;
    if (sendStatus && !isCloseFrame() && !isDisconnected())
        getStatus();
}

bool ChildSession::getStatus()
{
    std::string status;

    getLOKitDocument()->setView(_viewId);

    status = LOKitHelper::documentStatus(getLOKitDocument().get());

    if (status.empty())
    {
        LOG_ERR("Failed to get document status.");
        return false;
    }

    return sendTextFrame("status: " + status);
}

bool ChildSession::getPartStatus()
{
    std::string status;

    getLOKitDocument()->setView(_viewId);

    status = LOKitHelper::documentStatus(getLOKitDocument().get(), true);

    if (status.empty())
    {
        LOG_ERR("Failed to get part status.");
        return false;
    }

    return sendTextFrame("partstatus:" + status);
}

namespace
{

/// Given a view ID <-> user name map and a .uno:DocumentRepair result, annotate with user names.
void insertUserNames(const std::map<int, UserInfo>& viewInfo, std::string& json)
{
    Poco::JSON::Parser parser;
    const Poco::JSON::Object::Ptr root = parser.parse(json).extract<Poco::JSON::Object::Ptr>();
    std::vector<std::string> directions { "Undo", "Redo" };
    for (const auto& directionName : directions)
    {
        Poco::JSON::Object::Ptr direction = root->get(directionName).extract<Poco::JSON::Object::Ptr>();
        if (direction->get("actions").type() == typeid(Poco::JSON::Array::Ptr))
        {
            Poco::JSON::Array::Ptr actions = direction->get("actions").extract<Poco::JSON::Array::Ptr>();
            for (const auto& actionVar : *actions)
            {
                Poco::JSON::Object::Ptr action = actionVar.extract<Poco::JSON::Object::Ptr>();
                int viewId = action->getValue<int>("viewId");
                auto it = viewInfo.find(viewId);
                if (it != viewInfo.end())
                    action->set("userName", Poco::Dynamic::Var(it->second.getUserName()));
            }
        }
    }
    std::stringstream ss;
    root->stringify(ss);
    json = ss.str();
}

}

// zstd's default compression level, a middle-of-the-road trade-off
// between compression ratio and speed.
constexpr int zstdCompressionLevel = 3;

std::vector<char> ChildSession::zstdFrame(std::string_view headerName, const char* data,
                                          size_t size)
{
    const size_t bound = ZSTD_COMPRESSBOUND(size);
    std::vector<char> output(headerName.size() + bound);
    std::memcpy(output.data(), headerName.data(), headerName.size());

    const size_t compressedSize =
        ZSTD_compress(output.data() + headerName.size(), bound, data, size, zstdCompressionLevel);
    if (ZSTD_isError(compressedSize))
    {
        LOG_WRN_S("Failed to zstd-compress " << headerName << ": "
                                             << ZSTD_getErrorName(compressedSize));
        return {};
    }

    output.resize(headerName.size() + compressedSize);
    return output;
}

bool ChildSession::sendZstdFrame(std::string_view headerName, const char* data, size_t size)
{
    const std::vector<char> output = zstdFrame(headerName, data, size);
    if (output.empty())
        return false;
    return sendBinaryFrame(output.data(), output.size());
}

void ChildSession::sendVectorDelta(const std::vector<char>& compressed, std::string_view payload)
{
    bool sent;
    if (compressed.empty())
    {
        // Without a compressed delta the JSON goes as a command values text frame.
        std::string message = "commandvalues:" + inputSequenceToken() + ' ';
        message.reserve(message.size() + payload.size());
        message.append(payload);
        sent = sendTextFrame(message);
    }
    else
    {
        // The compressed delta is shared by every session that holds the part, so this session's
        // input sequence goes in its own header line.
        std::string header("zstdvectorprimitivesdelta:" + inputSequenceToken() + '\n');
        std::vector<char> frame(header.begin(), header.end());
        frame.insert(frame.end(), compressed.begin(), compressed.end());
        sent = sendBinaryFrame(frame.data(), frame.size());
    }
    // The engine moved the mark for the part when it wrote the delta, so a failed send is
    // logged.
    if (!sent)
        LOG_WRN("Failed to send a vector primitives delta to session [" << getId() << ']');
}

bool ChildSession::getCommandValues(const StringVector& tokens)
{
    bool success;
    std::string command;
    if (tokens.size() != 2 || !getTokenString(tokens[1], "command", command))
    {
        sendTextFrameAndLogError("error: cmd=commandvalues kind=syntax");
        return false;
    }

    // Password checks go through the 'editwithpassword' message only.
    if (command.rfind(".uno:VerifyPasswordToModify", 0) == 0)
    {
        sendTextFrameAndLogError("error: cmd=commandvalues kind=syntax");
        return false;
    }

    // The engine knows a command by its whole name, the text before the parameters.
    const COOLProtocol::CommandParts parts = COOLProtocol::splitCommand(command);

    // The content hashes of the slides go through the 'getslidecontenthashes' message only.
    if (parts.name == ".uno:SlideContentHashes")
    {
        sendTextFrameAndLogError("error: cmd=commandvalues kind=syntax");
        return false;
    }

    const bool isForgetPart = parts.name == ".uno:VectorForgetPart";
    const bool isPrimitives = parts.name == ".uno:VectorPrimitives";
    const bool isFont = parts.name == ".uno:VectorRenderingFont";
    const bool isGraphic = parts.name == ".uno:VectorRenderingGraphics";

    // A part is named by one part id of letters, digits, braces and hyphens, which the kit and
    // the engine read alike.
    std::string partId;
    if ((isForgetPart || isPrimitives)
        && !COOLProtocol::readVectorPartId(parts.parameters, partId))
    {
        sendTextFrameAndLogError("error: cmd=commandvalues kind=syntax");
        return false;
    }

    // The client dropped the part from its cache and gets no more deltas for it. The engine
    // forgets the part too when no other session of the document holds it, through a command
    // the kit builds from the checked id. Nothing is answered.
    if (isForgetPart)
    {
        if (!partId.empty())
            _docManager->releaseVectorParts(*this, { std::move(partId) });
        return true;
    }

    getLOKitDocument()->setView(_viewId);

    // A client that draws from tiles again says so, and is sent tiles from here on. It drops
    // the parts it held with its cache, so the engine forgets the ones no other session holds.
    if (command == ".uno:DrawFromTiles")
        _docManager->releaseVectorParts(*this, _vectorParts);

    if (command == ".uno:DocumentRepair")
    {
        std::string values(getLOKitDocument()->getCommandValues(".uno:Redo"));
        std::string undo(getLOKitDocument()->getCommandValues(".uno:Undo"));
        std::ostringstream jsonTemplate;
        jsonTemplate << R"({"commandName":".uno:DocumentRepair","Redo":)"
                     << values
                     << ",\"Undo\":" << undo << "}";
        std::string json = jsonTemplate.str();
        // json only contains view IDs, insert matching user names.
        std::map<int, UserInfo> viewInfo = _docManager->getViewInfo();
        insertUserNames(viewInfo, json);
        success = sendTextFrame("commandvalues: " + json);
    }
    else if (isGraphic)
    {
        // The answer is a line of JSON, then the bytes of the image after a newline. An image
        // file is already compressed, so the bytes go out as they are. An answer without an image
        // ends its line too, as the first line of every binary frame does.
        const std::string answer(getLOKitDocument()->getCommandValues(command.c_str()));
        std::string frame =
            "vectorrenderinggraphics: " + (answer.empty() ? std::string("{}") : answer);
        if (frame.find('\n') == std::string::npos)
            frame += '\n';
        success = sendBinaryFrame(frame.data(), frame.size());
    }
    else if (isFont)
    {
        // The answer is a line of JSON, then the bytes of the font file after a newline. A font
        // file compresses well, so the bytes go out compressed with zstd. An answer without a font,
        // or one that fails to compress, goes out as the line alone, and the client takes the font
        // as unavailable.
        const std::string answer(getLOKitDocument()->getCommandValues(command.c_str()));
        const std::size_t newline = answer.find('\n');
        const std::string json = answer.substr(0, newline);
        const std::string header =
            "zstdvectorrenderingfont: " + (json.empty() ? std::string("{}") : json) + '\n';
        success = newline != std::string::npos &&
                  sendZstdFrame(header, answer.data() + newline + 1, answer.size() - newline - 1);
        if (!success)
            success = sendBinaryFrame(header.data(), header.size());
    }
    else if (isPrimitives)
    {
        // The primitive-tree JSON is large, so compress it with zstd. Fall back to an
        // uncompressed text frame if compression fails.
        std::string json(getLOKitDocument()->getCommandValues(command.c_str()));
        if (json.empty())
            json = "{}";

        // The answer for a part of the document carries the version of the part, written after
        // the header and the list of blocks asked for. The answer for an id that names no part
        // is the header alone, a few short fields. The session holds the part from here on when
        // the document served it, and a client that holds a part draws the document from
        // primitives.
        if (!partId.empty() && json.find("\"version\"") != std::string::npos)
            _vectorParts.insert(partId);
        // A primitive tree reflects every input applied so far, so it carries the input sequence.
        const std::string sequence = inputSequenceToken();
        const std::string header = "zstdvectorprimitives:" + sequence + '\n';
        success = sendZstdFrame(header, json.data(), json.size());
        if (!success)
            success = sendTextFrame("commandvalues:" + sequence + ' ' + json);
    }
    else
    {
        std::string values(getLOKitDocument()->getCommandValues(command.c_str()));
        success = sendTextFrame("commandvalues: " + (values.empty() ? std::string("{}") : values));
    }

    return success;
}

bool ChildSession::clientZoom(const StringVector& tokens)
{
    int tilePixelWidth = 0, tilePixelHeight = 0, tileTwipWidth = 0, tileTwipHeight = 0;
    std::string dpiScale, zoom;

    if (tokens.size() < 5 ||
        !getTokenInteger(tokens[1], "tilepixelwidth", tilePixelWidth) ||
        !getTokenInteger(tokens[2], "tilepixelheight", tilePixelHeight) ||
        !getTokenInteger(tokens[3], "tiletwipwidth", tileTwipWidth) ||
        !getTokenInteger(tokens[4], "tiletwipheight", tileTwipHeight))
    {
        sendTextFrameAndLogError("error: cmd=clientzoom kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);

    getLOKitDocument()->setClientZoom(tilePixelWidth, tilePixelHeight, tileTwipWidth, tileTwipHeight);

    if (tokens.size() == 7 &&
        getTokenString(tokens[5], "dpiscale", dpiScale) &&
        getTokenString(tokens[6], "zoompercent", zoom))
    {
        getLOKitDocument()->setViewOption("dpiscale", dpiScale.c_str());
        getLOKitDocument()->setViewOption("zoom", zoom.c_str());
    }

    return true;
}

bool ChildSession::clientVisibleArea(const StringVector& tokens)
{
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    if ((tokens.size() != 5 && tokens.size() != 7) ||
        !getTokenInteger(tokens[1], "x", x) ||
        !getTokenInteger(tokens[2], "y", y) ||
        !getTokenInteger(tokens[3], "width", width) ||
        !getTokenInteger(tokens[4], "height", height))
    {
        sendTextFrameAndLogError("error: cmd=clientvisiblearea kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);

    _clientVisibleArea = Util::Rectangle(x, y, width, height);
    getLOKitDocument()->setClientVisibleArea(x, y, width, height);
    return true;
}

TilePrioritizer::Priority ChildSession::getTilePriority(const TileDesc &tile) const
{
    // One tile past the visible area counts as pre-loading, which is more interesting to render
    // than a tile further out.
    return TilePrioritizer::rankTile(tile, tile.getPart() == _currentPartId, _cursorPosition,
                                     _clientVisibleArea, tile.getTileWidth(),
                                     tile.getTileHeight());
}

bool ChildSession::outlineState(const StringVector& tokens)
{
    std::string type, state;
    int level = 0, index = 0;

    if (tokens.size() != 5 ||
        !getTokenString(tokens[1], "type", type) ||
        (type != "column" && type != "row") ||
        !getTokenInteger(tokens[2], "level", level) ||
        !getTokenInteger(tokens[3], "index", index) ||
        !getTokenString(tokens[4], "state", state) ||
        (state != "visible" && state != "hidden"))
    {
        sendTextFrameAndLogError("error: cmd=outlinestate kind=syntax");
        return false;
    }

    bool column = type == "column";
    bool hidden = state == "hidden";

    getLOKitDocument()->setView(_viewId);

    getLOKitDocument()->setOutlineState(column, level, index, hidden);
    return true;
}

bool ChildSession::reportMousePointer(const StringVector& tokens)
{
    std::string wanted;

    if (tokens.size() != 2 || !getTokenString(tokens[1], "wanted", wanted) ||
        (wanted != "true" && wanted != "false"))
    {
        sendTextFrameAndLogError("error: cmd=reportmousepointer kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);

    // A client that works out the pointer from the geometry it holds is sent none.
    getLOKitDocument()->setViewOption("mousepointer", wanted == "true" ? "on" : "off");
    return true;
}

bool ChildSession::setLocalCellCursor(const StringVector& tokens)
{
    std::string enabled;

    if (tokens.size() != 2 || !getTokenString(tokens[1], "enabled", enabled) ||
        (enabled != "true" && enabled != "false"))
    {
        sendTextFrameAndLogError("error: cmd=setlocalcellcursor kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->setViewOption("localcellcursor", enabled.c_str());
    return true;
}

namespace
{
/// Whether the command has that many tokens, or one more that is the client's input sequence.
bool hasTokens(const StringVector& tokens, std::size_t count)
{
    return tokens.size() == count
           || (tokens.size() == count + 1 && tokens.startsWith(count, "sequence="));
}
}

bool ChildSession::setObjectPoints(const StringVector& tokens)
{
    std::string objectId;
    std::string changes;

    // A change that names no step is a move.
    std::string step = "move";
    const std::size_t count = tokens.size() > 3 && tokens.startsWith(3, "as=") ? 4 : 3;

    if (!hasTokens(tokens, count) || !getTokenString(tokens[1], "id", objectId)
        || !getTokenString(tokens[2], "changes", changes)
        || (count == 4 && !getTokenString(tokens[3], "as", step)))
    {
        sendTextFrameAndLogError("error: cmd=setobjectpoints kind=syntax");
        return false;
    }

    // The id an object is named by counts as far as an unsigned long long does.
    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->setObjectPoints(std::strtoull(objectId.c_str(), nullptr, 10),
                                        changes.c_str(), step.c_str());
    return true;
}

bool ChildSession::readObjectToChange(const StringVector& tokens,
                                      const std::string_view command,
                                      unsigned long long& objectId)
{
    std::string id;

    if (tokens.size() < 2 || !getTokenString(tokens[1], "id", id))
    {
        sendTextFrameAndLogError("error: cmd=" + std::string(command) + " kind=syntax");
        return false;
    }

    // Changing a path changes the document, which a read-only view may not do.
    if (isReadOnly())
    {
        sendTextFrameAndLogError("error: cmd=" + std::string(command) + " kind=failure");
        return false;
    }

    // The id an object is named by counts as far as an unsigned long long does.
    objectId = std::strtoull(id.c_str(), nullptr, 10);
    getLOKitDocument()->setView(_viewId);
    return true;
}

bool ChildSession::readPointToChange(const StringVector& tokens,
                                     const std::string_view command,
                                     unsigned long long& objectId, int& polygon, int& point)
{
    if (tokens.size() < 4 || !getTokenInteger(tokens[2], "polygon", polygon)
        || !getTokenInteger(tokens[3], "point", point))
    {
        sendTextFrameAndLogError("error: cmd=" + std::string(command) + " kind=syntax");
        return false;
    }

    return readObjectToChange(tokens, command, objectId);
}

bool ChildSession::splitObjectPath(const StringVector& tokens)
{
    unsigned long long objectId = 0;
    int polygon = 0;
    int point = 0;
    // Without newid the second object takes an id of its own.
    uint64_t newId = 0;

    if ((tokens.size() != 4 && tokens.size() != 5)
        || (tokens.size() == 5 && !getTokenUInt64(tokens[4], "newid", newId)))
    {
        sendTextFrameAndLogError("error: cmd=splitobjectpath kind=syntax");
        return false;
    }

    if (!readPointToChange(tokens, "splitobjectpath", objectId, polygon, point))
        return false;

    getLOKitDocument()->splitObjectPath(objectId, polygon, point, newId);
    return true;
}

namespace
{
/// Reads "polygon,point", two numbers from zero. Returns false for anything else.
bool readPlace(const std::string& place, int& polygon, int& point)
{
    char* end = nullptr;
    const long first = std::strtol(place.c_str(), &end, 10);
    if (end == place.c_str() || *end != ',')
        return false;

    const char* const rest = end + 1;
    const long second = std::strtol(rest, &end, 10);
    if (end == rest || *end != '\0' || first < 0 || second < 0 || first > INT_MAX
        || second > INT_MAX)
        return false;

    polygon = static_cast<int>(first);
    point = static_cast<int>(second);
    return true;
}
}

bool ChildSession::setObjectPathClosed(const StringVector& tokens)
{
    unsigned long long objectId = 0;
    std::string closed;
    // Without at a closed path opens by the edge from its last point to its first.
    std::string at;
    int atPolygon = -1;
    int atPoint = -1;

    if ((tokens.size() != 3 && tokens.size() != 4) || !getTokenString(tokens[2], "closed", closed)
        || (closed != "true" && closed != "false")
        || (tokens.size() == 4
            && (!getTokenString(tokens[3], "at", at) || !readPlace(at, atPolygon, atPoint))))
    {
        sendTextFrameAndLogError("error: cmd=setobjectpathclosed kind=syntax");
        return false;
    }

    if (!readObjectToChange(tokens, "setobjectpathclosed", objectId))
        return false;

    getLOKitDocument()->setObjectPathClosed(objectId, closed == "true", atPolygon, atPoint);
    return true;
}

bool ChildSession::setObjectGluePoint(const StringVector& tokens)
{
    std::string objectId;
    std::string across;
    std::string down;
    int glueId = 0;

    if (!hasTokens(tokens, 5) || !getTokenString(tokens[1], "id", objectId)
        || !getTokenInteger(tokens[2], "glue", glueId) || !getTokenString(tokens[3], "x", across)
        || !getTokenString(tokens[4], "y", down))
    {
        sendTextFrameAndLogError("error: cmd=setobjectgluepoint kind=syntax");
        return false;
    }

    // The id an object is named by counts as far as an unsigned long long does, and the place on
    // the object is a share of its width and of its height.
    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->setObjectGluePoint(std::strtoull(objectId.c_str(), nullptr, 10), glueId,
                                           std::strtod(across.c_str(), nullptr),
                                           std::strtod(down.c_str(), nullptr));
    return true;
}

bool ChildSession::insertObjectGluePoint(const StringVector& tokens)
{
    std::string objectId;
    std::string across;
    std::string down;
    int glueId = 0;

    if (tokens.size() != 5 || !getTokenString(tokens[1], "id", objectId)
        || !getTokenInteger(tokens[2], "glue", glueId) || !getTokenString(tokens[3], "x", across)
        || !getTokenString(tokens[4], "y", down))
    {
        sendTextFrameAndLogError("error: cmd=insertobjectgluepoint kind=syntax");
        return false;
    }

    // A new point is a change of the document, which a read-only view does not make.
    if (isReadOnly())
    {
        sendTextFrameAndLogError("error: cmd=insertobjectgluepoint kind=failure");
        return false;
    }

    // The id an object is named by counts as far as an unsigned long long does, and the place on
    // the object is a share of its width and of its height.
    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->insertObjectGluePoint(std::strtoull(objectId.c_str(), nullptr, 10),
                                              glueId, std::strtod(across.c_str(), nullptr),
                                              std::strtod(down.c_str(), nullptr));
    return true;
}

bool ChildSession::deleteObjectGluePoint(const StringVector& tokens)
{
    std::string objectId;
    int glueId = 0;

    if (tokens.size() != 3 || !getTokenString(tokens[1], "id", objectId)
        || !getTokenInteger(tokens[2], "glue", glueId))
    {
        sendTextFrameAndLogError("error: cmd=deleteobjectgluepoint kind=syntax");
        return false;
    }

    // Taking a point away is a change of the document, which a read-only view does not make.
    if (isReadOnly())
    {
        sendTextFrameAndLogError("error: cmd=deleteobjectgluepoint kind=failure");
        return false;
    }

    // The id an object is named by counts as far as an unsigned long long does.
    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->deleteObjectGluePoint(std::strtoull(objectId.c_str(), nullptr, 10),
                                              glueId);
    return true;
}

bool ChildSession::setObjectGluePointWayOut(const StringVector& tokens)
{
    std::string objectId;
    std::string way;
    int glueId = 0;

    if (tokens.size() != 4 || !getTokenString(tokens[1], "id", objectId)
        || !getTokenInteger(tokens[2], "glue", glueId) || !getTokenString(tokens[3], "way", way))
    {
        sendTextFrameAndLogError("error: cmd=setobjectgluepointwayout kind=syntax");
        return false;
    }

    // The way out of a point is part of the document, which a read-only view does not change.
    if (isReadOnly())
    {
        sendTextFrameAndLogError("error: cmd=setobjectgluepointwayout kind=failure");
        return false;
    }

    // The id an object is named by counts as far as an unsigned long long does.
    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->setObjectGluePointWayOut(std::strtoull(objectId.c_str(), nullptr, 10),
                                                 glueId, way.c_str());
    return true;
}

bool ChildSession::setObjectGluePointAnchor(const StringVector& tokens)
{
    std::string objectId;
    std::string anchor;
    int glueId = 0;

    if (tokens.size() != 4 || !getTokenString(tokens[1], "id", objectId)
        || !getTokenInteger(tokens[2], "glue", glueId)
        || !getTokenString(tokens[3], "anchor", anchor))
    {
        sendTextFrameAndLogError("error: cmd=setobjectgluepointanchor kind=syntax");
        return false;
    }

    // What a point is anchored to is part of the document, which a read-only view does not
    // change.
    if (isReadOnly())
    {
        sendTextFrameAndLogError("error: cmd=setobjectgluepointanchor kind=failure");
        return false;
    }

    // The id an object is named by counts as far as an unsigned long long does.
    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->setObjectGluePointAnchor(std::strtoull(objectId.c_str(), nullptr, 10),
                                                 glueId, anchor.c_str());
    return true;
}

bool ChildSession::setObjectControlPoint(const StringVector& tokens)
{
    std::string objectId;
    int nAt = 0;
    int nX = 0;
    int nY = 0;
    int nWithTheShape = 0;

    if (!hasTokens(tokens, 6) || !getTokenString(tokens[1], "id", objectId)
        || !getTokenInteger(tokens[2], "at", nAt) || !getTokenInteger(tokens[3], "x", nX)
        || !getTokenInteger(tokens[4], "y", nY)
        || !getTokenInteger(tokens[5], "withtheshape", nWithTheShape))
    {
        sendTextFrameAndLogError("error: cmd=setobjectcontrolpoint kind=syntax");
        return false;
    }

    // The id an object is named by counts as far as an unsigned long long does.
    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->setObjectControlPoint(std::strtoull(objectId.c_str(), nullptr, 10), nAt,
                                              nX, nY, nWithTheShape != 0);
    return true;
}

bool ChildSession::setObjectHandle(const StringVector& tokens)
{
    std::string objectId;
    int nKind = 0;
    int nPolygon = 0;
    int nPoint = 0;
    int nAt = -1;
    int nX = 0;
    int nY = 0;
    int nOrtho = 0;

    // An ortho=1 after the place asks for the move the office makes while Shift is held.
    const bool bOrtho = tokens.size() > 8 && tokens.startsWith(8, "ortho=");
    if (!hasTokens(tokens, bOrtho ? 9 : 8) || !getTokenString(tokens[1], "id", objectId)
        || !getTokenInteger(tokens[2], "kind", nKind)
        || !getTokenInteger(tokens[3], "polygon", nPolygon)
        || !getTokenInteger(tokens[4], "point", nPoint) || !getTokenInteger(tokens[5], "at", nAt)
        || !getTokenInteger(tokens[6], "x", nX) || !getTokenInteger(tokens[7], "y", nY)
        || (bOrtho && !getTokenInteger(tokens[8], "ortho", nOrtho)))
    {
        sendTextFrameAndLogError("error: cmd=setobjecthandle kind=syntax");
        return false;
    }

    // The id an object is named by counts as far as an unsigned long long does.
    getLOKitDocument()->setView(_viewId);

    getLOKitDocument()->setObjectHandle(std::strtoull(objectId.c_str(), nullptr, 10), nKind,
                                        nPolygon, nPoint, nAt, nX, nY, nOrtho != 0);

    return true;
}

bool ChildSession::cropObject(const StringVector& tokens)
{
    std::string objectId;
    int nUpperLeftX = 0;
    int nUpperLeftY = 0;
    int nLowerRightX = 0;
    int nLowerRightY = 0;

    if (!hasTokens(tokens, 6) || !getTokenString(tokens[1], "id", objectId)
        || !getTokenInteger(tokens[2], "x1", nUpperLeftX)
        || !getTokenInteger(tokens[3], "y1", nUpperLeftY)
        || !getTokenInteger(tokens[4], "x2", nLowerRightX)
        || !getTokenInteger(tokens[5], "y2", nLowerRightY))
    {
        sendTextFrameAndLogError("error: cmd=cropobject kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->cropObject(std::strtoull(objectId.c_str(), nullptr, 10), nUpperLeftX,
                                   nUpperLeftY, nLowerRightX, nLowerRightY);

    return true;
}

bool ChildSession::formControl(const StringVector& tokens)
{
    std::string objectId;
    std::string action;
    std::string value;

    if (!hasTokens(tokens, 4) || !getTokenString(tokens[1], "id", objectId)
        || !getTokenString(tokens[2], "action", action)
        || !getTokenString(tokens[3], "value", value))
    {
        sendTextFrameAndLogError("error: cmd=formcontrol kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->formControlAction(std::strtoull(objectId.c_str(), nullptr, 10),
                                          action.c_str(), Uri::decode(value).c_str());

    return true;
}

bool ChildSession::selectCells(const StringVector& tokens)
{
    std::string objectId;
    int firstColumn = -1;
    int firstRow = -1;
    int lastColumn = -1;
    int lastRow = -1;

    if (!hasTokens(tokens, 6) || !getTokenString(tokens[1], "id", objectId)
        || !getTokenInteger(tokens[2], "firstcolumn", firstColumn)
        || !getTokenInteger(tokens[3], "firstrow", firstRow)
        || !getTokenInteger(tokens[4], "lastcolumn", lastColumn)
        || !getTokenInteger(tokens[5], "lastrow", lastRow))
    {
        sendTextFrameAndLogError("error: cmd=selectcells kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->selectTableCells(std::strtoull(objectId.c_str(), nullptr, 10),
                                         firstColumn, firstRow, lastColumn, lastRow);

    return true;
}

bool ChildSession::setConnectorEnd(const StringVector& tokens)
{
    std::string connectorId;
    std::string tiedTo;
    int start = 0;
    int x = 0;
    int y = 0;
    int gluePoint = -1;

    if (!hasTokens(tokens, 7) || !getTokenString(tokens[1], "id", connectorId)
        || !getTokenInteger(tokens[2], "start", start) || !getTokenInteger(tokens[3], "x", x)
        || !getTokenInteger(tokens[4], "y", y) || !getTokenString(tokens[5], "tiedto", tiedTo)
        || !getTokenInteger(tokens[6], "gluepoint", gluePoint))
    {
        sendTextFrameAndLogError("error: cmd=setconnectorend kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->setConnectorEnd(std::strtoull(connectorId.c_str(), nullptr, 10),
                                        start != 0, x, y,
                                        std::strtoull(tiedTo.c_str(), nullptr, 10), gluePoint);

    return true;
}

bool ChildSession::setObjectTransform(const StringVector& tokens)
{
    std::string mappings;
    std::string what;

    if (!hasTokens(tokens, 3) || !getTokenString(tokens[1], "to", mappings)
        || !getTokenString(tokens[2], "as", what))
    {
        sendTextFrameAndLogError("error: cmd=setobjecttransform kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->setObjectTransform(mappings.c_str(), what.c_str());
    return true;
}

bool ChildSession::selectObjects(const StringVector& tokens)
{
    std::string objectIds;

    // The optional last token is the input sequence.
    int sequence = 0;
    const bool numbered = getInputSequence(tokens, 0, sequence);
    if (tokens.size() != (numbered ? 3 : 2) || !getTokenString(tokens[1], "ids", objectIds))
    {
        sendTextFrameAndLogError("error: cmd=selectobjects kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->selectObjects(objectIds.c_str());
    return true;
}

bool ChildSession::convertObjects(const StringVector& tokens)
{
    std::string objectIds;
    std::string to;

    if (tokens.size() != 3 || !getTokenString(tokens[1], "ids", objectIds)
        || !getTokenString(tokens[2], "to", to))
    {
        sendTextFrameAndLogError("error: cmd=convertobjects kind=syntax");
        return false;
    }

    // Converting objects changes the document, which a read-only view may not do.
    if (isReadOnly())
    {
        sendTextFrameAndLogError("error: cmd=convertobjects kind=failure");
        return false;
    }

    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->convertObjects(objectIds.c_str(), to.c_str());
    return true;
}

bool ChildSession::deleteObjects(const StringVector& tokens)
{
    std::string objectIds;

    if (tokens.size() != 2 || !getTokenString(tokens[1], "ids", objectIds))
    {
        sendTextFrameAndLogError("error: cmd=deleteobjects kind=syntax");
        return false;
    }

    // The client shows the objects as gone at once, and the error brings them back. It names
    // the objects, since several deletes can be on their way.
    const std::string refused = "error: cmd=deleteobjects kind=failure ids=" + objectIds;
    if (isReadOnly())
    {
        sendTextFrameAndLogError(refused);
        return false;
    }

    getLOKitDocument()->setView(_viewId);
    if (!getLOKitDocument()->deleteObjects(objectIds.c_str()))
    {
        sendTextFrameAndLogError(refused);
        return false;
    }
    return true;
}

std::string ChildSession::getJailDocRoot() const
{
    std::string jailDoc = JAILED_DOCUMENT_ROOT;
    if (NoCapsForKit)
    {
        jailDoc = Poco::URI(getJailedFilePath()).getPath();
        jailDoc = jailDoc.substr(0, jailDoc.find(JAILED_DOCUMENT_ROOT)) + JAILED_DOCUMENT_ROOT;
    }
    return jailDoc;
}

#if !defined(IOS) && !defined(_WIN32)
namespace
{
/// The PDF export options with encryption turned off. Options that are not JSON stay as they are.
std::string withoutEncryption(const std::string& filterOptions)
{
    Poco::JSON::Object::Ptr options = new Poco::JSON::Object();
    if (!filterOptions.empty() && !JsonUtil::parseJSON(filterOptions, options))
        return filterOptions;
    options->set("EncryptFile", JsonUtil::makePropertyValue("boolean", std::string("false")));
    return JsonUtil::jsonToString(options);
}
}
#endif

bool ChildSession::downloadAs([[maybe_unused]] const StringVector& tokens)
{
#ifdef IOS
    NSLog(@"We should never come here, aborting");
    std::abort();
#elif defined(_WIN32)
    // Presumably ditto for CODA-W
    std::abort();
#else
    std::string name, id, format, filterOptions;

    if (tokens.size() < 5 ||
        !getTokenString(tokens[1], "name", name) ||
        !getTokenString(tokens[2], "id", id))
    {
        sendTextFrameAndLogError("error: cmd=downloadas kind=syntax");
        return false;
    }

    // `name` arrives URL-encoded; validate the decoded form before the
    // path-component strip below.
    if (Uri::decode(name).find('/') != std::string::npos)
    {
        sendTextFrameAndLogError("error: cmd=downloadas kind=syntax id=" + id);
        return false;
    }

    // Obfuscate the new name.
    if (Anonymizer::enabled())
    {
        Anonymizer::mapAnonymized(Uri::getFilenameFromURL(name),
                                  _docManager->getObfuscatedFileId());
    }

    (void)getTokenString(tokens[3], "format", format);

    if (getTokenString(tokens[4], "options", filterOptions))
    {
        if (tokens.size() > 5)
        {
            filterOptions += tokens.cat(' ', 5);
        }
    }

    if (filterOptions.empty() && format == "html")
    {
        // Opt-in to avoid linked images, those would not leave the chroot.
        filterOptions = "EmbedImages";
    }

    // A printout is never a protected file, so the PDF for printing has no password.
    if (id == "print" && format == "pdf")
        filterOptions = withoutEncryption(filterOptions);

    // Prevent user inputting anything funny here.
    // A "name" should always be a name, not a path
    const Poco::Path filenameParam(name);
#if defined(QTAPP)
    {
        // The in-process kit has no jail and no HTTP download service: save
        // into a fresh private temp directory and hand the absolute path, as
        // a file URI, to the app code in the reply. The directory is removed,
        // file included, by the receiver of the reply.
        std::string tmpDir;
        try
        {
            tmpDir = FileUtil::createRandomTmpDir();
            if (tmpDir == FileUtil::getSysTempDirectoryPath())
            {
                // A failed directory creation
                sendTextFrameAndLogError("error: cmd=downloadas kind=saveasfailed id=" + id);
                return false;
            }

            const std::string filePath =
                tmpDir + '/' + Poco::Path(Uri::decode(name)).getFileName();

            LOG_DBG("Calling COKit's saveAs with URL: ["
                    << anonymizeUrl(filePath) << "], Format: ["
                    << (format.empty() ? "(nullptr)" : format.c_str()) << "], Filter Options: ["
                    << (filterOptions.empty() ? "(nullptr)" : filterOptions.c_str()) << ']');

            // saveAs takes a URI, not a plain path, and decodes any
            // percent-escapes in it.
            const std::string fileUri = Poco::URI(Poco::Path(filePath)).toString();
            const bool ok = exportCopy(fileUri, format, filterOptions);
            // A true return from saveAs does not guarantee the output landed on
            // disk: an edge-case document or filter can produce a missing or
            // empty file.
            const FileUtil::Stat outStat(filePath);
            if (!ok || !outStat.exists() || outStat.size() == 0)
            {
                LOG_ERR("SaveAs Failed for id=" << id << " [" << anonymizeUrl(filePath)
                                                << "]. error= " << getLOKitLastError());
                FileUtil::removeFile(tmpDir, /*recursive=*/true);
                sendTextFrameAndLogError("error: cmd=downloadas kind=saveasfailed id=" + id);
                return false;
            }

            sendTextFrame("downloadas: id=" + id + " url=" + fileUri);
            return true;
        }
        catch (const std::exception& exc)
        {
            LOG_ERR("SaveAs failed for id=" << id << " with an exception: " << exc.what());
        }
        catch (...)
        {
            LOG_ERR("SaveAs failed for id=" << id << " with an unknown exception");
        }

        if (!tmpDir.empty() && tmpDir != FileUtil::getSysTempDirectoryPath())
            FileUtil::removeFile(tmpDir, /*recursive=*/true);
        sendTextFrameAndLogError("error: cmd=downloadas kind=saveasfailed id=" + id);
        return false;
    }
#endif
    const std::string nameAnonym = anonymizeUrl(name);

    const std::string jailDoc = getJailDocRoot();

    if (!Util::isMobileApp())
        consistencyCheckJail();

    // The file is removed upon downloading.
    const auto download = FileUtil::createDownloadJailPath(jailDoc, filenameParam.getFileName());
    const std::string filename = Poco::Path(nameAnonym).getFileName();
    const std::string urlAnonym = jailDoc + download.tmpDir + '/' + filename;

    LOG_DBG("Calling COKit's saveAs with URL: ["
            << urlAnonym << "], Format: [" << (format.empty() ? "(nullptr)" : format.c_str())
            << "], Filter Options: ["
            << (filterOptions.empty() ? "(nullptr)" : filterOptions.c_str()) << ']');

    const DownloadAsRequest request{ download, std::move(id), filename, std::move(format),
                                     std::move(filterOptions) };

    // A second download from the same session while one is still running in a forked
    // process has nowhere to park its reply, so it is exported here instead.
    if (!_downloadAs && downloadAsBackground(request))
        return true;

    return downloadAsHere(request);
#endif
}

bool ChildSession::downloadAsHere([[maybe_unused]] const DownloadAsRequest& request)
{
#if MOBILEAPP
    return false;
#else
    // Nothing else on this document is served while the export runs here, so hold off
    // the other messages and let the responsiveness watchdog know this wait is expected.
    // An export that asks the user something keeps taking messages, because the answer to
    // its dialog arrives as one.
    const std::shared_ptr<ProtocolHandlerInterface> heldProtocol =
        exportRaisesDialog(request._format) ? std::shared_ptr<ProtocolHandlerInterface>()
                                            : getProtocol();
    InputProcessingManager processInput(heldProtocol, false);
    WatchdogGuard watchdogGuard;

    const std::chrono::steady_clock::time_point timeStart = std::chrono::steady_clock::now();
    const bool success =
        exportCopy(request._path.absolutePath, request._format, request._filterOptions);
    if (success)
    {
        LogUiCommands uiLog(*this);
        uiLog.logSaveLoad("downloadas", Poco::URI(getJailedFilePath()).getPath(), timeStart);
    }

    sendDownloadAsResult(request, success);
    return success;
#endif
}

void ChildSession::downloadAsInForeground()
{
    if (!_downloadAs)
    {
        LOG_WRN("No export waiting to be run in the foreground");
        return;
    }

    const DownloadAsRequest request = *_downloadAs;
    _downloadAs.reset();

    LOG_DBG("Running the export for id=" << request._id << " here after all");
    downloadAsHere(request);
}

bool ChildSession::exportRaisesDialog(const std::string& format)
{
    if (!_isDocLoaded)
        return false;

    const std::string reply(getLOKitDocument()->getCommandValues(
        (".uno:ExportRaisesDialog?format=" + format).c_str()));

    Poco::JSON::Object::Ptr object;
    if (!JsonUtil::parseJSON(reply, object))
    {
        LOG_WRN("Could not read whether exporting to " << format << " asks anything");
        return false;
    }

    const Poco::Dynamic::Var var = object->get("raisesDialog");
    return !var.isEmpty() && var.convert<bool>();
}

bool ChildSession::addPasswordArguments(Poco::JSON::Object::Ptr& arguments) const
{
    if (!_docManager->isDocPasswordProtected() || !_docManager->haveDocPassword())
        return false;

    const std::string argument =
        _docManager->getDocPasswordType() == DocumentPasswordType::ToView ? "Password"
                                                                         : "PasswordToModify";
    arguments->set(argument, JsonUtil::makePropertyValue("string", _docManager->getDocPassword()));
    return true;
}

bool ChildSession::exportCopy(const std::string& path, const std::string& format,
                              const std::string& filterOptions)
{
    getLOKitDocument()->setView(_viewId);

    Poco::JSON::Object::Ptr arguments = new Poco::JSON::Object();
    if (!getWatermarkText().empty())
        arguments->set("Watermark", JsonUtil::makePropertyValue("string", getWatermarkText()));
    addPasswordArguments(arguments);

    const bool success = getLOKitDocument()->saveAs(
        path.c_str(), format.empty() ? nullptr : format.c_str(),
        filterOptions.empty() ? nullptr : filterOptions.c_str(),
        JsonUtil::jsonToString(arguments).c_str());
    if (!success)
        LOG_ERR("SaveAs Failed for [" << path << "]. error= " << getLOKitLastError());

    return success;
}

// attempt to shutdown threads, fork and export in the background
bool ChildSession::downloadAsBackground([[maybe_unused]] const DownloadAsRequest& request)
{
    if constexpr (!Util::isMobileAppBuild())
    {
        if (!ConfigUtil::getBool("per_document.background_downloadas", true))
            return false;

        // Core knows before the export starts when writing this format puts a question to
        // the person. The forked process has nobody to ask, so that export stays here.
        if (exportRaisesDialog(request._format))
        {
            LOG_DBG("Exporting to " << request._format << " here, because it asks something");
            return false;
        }

        LOG_TRC("Attempting background download");
        _logUiDownloadBackGroundTimeStart = std::chrono::steady_clock::now();

        const std::string path = request._path.absolutePath;
        const std::string format = request._format;
        const std::string filterOptions = request._filterOptions;

        const std::weak_ptr<ChildSession> weakSelf =
            std::static_pointer_cast<ChildSession>(shared_from_this());
        BackgroundExportHandlers handlers;
        handlers.finished = [weakSelf](bool success)
        {
            if (const std::shared_ptr<ChildSession> self = weakSelf.lock())
                self->sendBackgroundDownloadAsResult(success);
        };
        handlers.runInForeground = [weakSelf]
        {
            if (const std::shared_ptr<ChildSession> self = weakSelf.lock())
                self->downloadAsInForeground();
        };

        if (_docManager->forkToSave(
                [this, path, format, filterOptions]
                {
                    // Called back in the forked process: so do the export !
                    const bool success = exportCopy(path, format, filterOptions);

                    // Whatever core raised on the way is still queued. It goes out ahead
                    // of the result, so the parent has seen any question this export needs
                    // answered before it acts on the result.
                    _docManager->drainCallbacks();

                    sendTextFrame(std::string("exportresult: success=") +
                                  (success ? "true" : "false"));
                    SigUtil::addActivity("async download process exiting");
                },
                getViewId(), BackgroundForkPurpose::Export, handlers))
        {
            _downloadAs = request;
            return true;
        }

        // fork failed
    }

    return false;
}

void ChildSession::sendBackgroundDownloadAsResult(bool success)
{
    if (!_downloadAs)
    {
        LOG_WRN("No background download in flight to report on");
        return;
    }

    const DownloadAsRequest request = *_downloadAs;
    _downloadAs.reset();

    if (success)
    {
        LogUiCommands uiLog(*this);
        uiLog.logSaveLoad("downloadasbg", Poco::URI(getJailedFilePath()).getPath(),
                          _logUiDownloadBackGroundTimeStart);
    }

    sendDownloadAsResult(request, success);
}

void ChildSession::sendDownloadAsResult([[maybe_unused]] const DownloadAsRequest& request,
                                        [[maybe_unused]] bool success)
{
#if !MOBILEAPP
    if (!success)
    {
        FileUtil::removeFile(getJailDocRoot() + request._path.tmpDir, /*recursive=*/true);
        sendTextFrameAndLogError("error: cmd=downloadas kind=saveasfailed id=" + request._id);
        return;
    }

    // Register download id -> URL mapping in the DocumentBroker
    const std::string docBrokerMessage = "registerdownload: downloadid=" + request._path.tmpDir
                                         + " url=" + request._path.urlInJail +
                                         " clientid=" + getId() + " source=downloadas";
    _docManager->sendFrame(docBrokerMessage);

    // Send download id to the client
    sendTextFrame("downloadas: downloadid=" + request._path.tmpDir
                  + " port=" + std::to_string(ClientPortNumber) + " id=" + request._id
                  + " filename=" + request._filename);
#endif
}

bool ChildSession::getChildId()
{
    sendTextFrame("getchildid: id=" + _jailId);
    return true;
}

std::string ChildSession::getTextSelectionInternal(const std::string& mimeType)
{
    getLOKitDocument()->setView(_viewId);

    return getLOKitDocument()->getTextSelection(mimeType);
}

bool ChildSession::getTextSelection(const StringVector& tokens)
{
    std::string mimeTypeList;

    if (tokens.size() != 2 ||
        !getTokenString(tokens[1], "mimetype", mimeTypeList))
    {
        sendTextFrameAndLogError("error: cmd=gettextselection kind=syntax");
        return false;
    }

    std::vector<std::string> mimeTypes = Util::splitStringToVector(mimeTypeList, ',');
    if (mimeTypes.empty())
    {
        sendTextFrameAndLogError("error: cmd=gettextselection kind=syntax");
        return false;
    }

    std::string mimeType = mimeTypes[0];
    SigUtil::addActivity(getId(), "getTextSelection");

    if (getLOKitDocument()->getDocumentType() != COKitDocumentType::TEXT &&
        getLOKitDocument()->getDocumentType() != COKitDocumentType::SPREADSHEET)
    {
        const std::string selection = getTextSelectionInternal(mimeType);
        if (selection.size() >= 1024 * 1024) // Don't return huge data.
        {
            // Flag complex data so the client will download async.
            sendTextFrame("complexselection:");
            return true;
        }

        sendTextFrame("textselectioncontent: " + selection);
        return true;
    }

    getLOKitDocument()->setView(_viewId);
    Poco::JSON::Object selectionObject;
    for (const auto& type : mimeTypes)
    {
        const COKitSelection aSelection
            = getLOKitDocument()->getSelectionTypeAndText(type.c_str());
        if (aSelection.eType == COKitSelectionType::COMPLEX)
        {
            // Flag complex data so the client will download async.
            sendTextFrame("complexselection:");
            return true;
        }
        if (mimeTypes.size() == 1)
        {
            // Single format: send that as-is.
            sendTextFrame("textselectioncontent: " + aSelection.aText);
            return true;
        }

        selectionObject.set(type, aSelection.aText);
    }

    // Multiple formats: send in JSON.
    std::stringstream selectionStream;
    selectionObject.stringify(selectionStream);
    std::string selection = selectionStream.str();
    sendTextFrame("textselectioncontent:\n" + selection);
    return true;
}

bool ChildSession::getClipboard(const StringVector& tokens)
{
    // The mime types to fetch. Empty fetches every type.
    std::vector<std::string> specifics;

    std::string tagName;
    if (tokens.size() < 2 || !getTokenString(tokens[1], "name", tagName))
    {
        sendTextFrameAndLogError("error: cmd=getclipboard kind=syntax");
        return false;
    }

    std::string mimeType;
    bool hasMimeRequest = tokens.size() > 2 && getTokenString(tokens[2], "mimetype", mimeType);
    if (hasMimeRequest)
        specifics = Util::splitStringToVector(mimeType, ',');

    SigUtil::addActivity(getId(), "getClipboard");

    getLOKitDocument()->setView(_viewId);

    const std::vector<COKitClipboardItem> items =
        getLOKitDocument()->getClipboard(specifics, /*bSkipDuplicateRenderings=*/true);

    if (items.empty())
    {
        LOG_WRN("Get clipboard failed " << getLOKitLastError());
        sendTextFrame("clipboardcontent: error");
        return false;
    }

    size_t outGuess = 32;
    for (const auto& item : items)
        outGuess += item.aData.size() + item.aMimeType.length() + 10;

    std::vector<char> output;
    output.reserve(outGuess);

    bool json = !specifics.empty();
    Poco::JSON::Object selectionObject;
    LOG_TRC("Building clipboardcontent: " << items.size() << " items");
    for (size_t i = 0; i < items.size(); ++i)
    {
        const COKitClipboardItem& item = items[i];
        LOG_TRC("\t[" << i << " - type " << item.aMimeType << " size " << item.aData.size());
        if (json)
        {
            std::string selection(item.aData.data(), item.aData.size());
            selectionObject.set(item.aMimeType, selection);
        }
        else
        {
            Util::vectorAppend(output, item.aMimeType.c_str());
            Util::vectorAppend(output, "\n", 1);
            std::stringstream sstream;
            sstream << std::hex << item.aData.size();
            std::string hex = sstream.str();
            Util::vectorAppend(output, hex.data(), hex.size());
            Util::vectorAppend(output, "\n", 1);
            Util::vectorAppend(output, item.aData.data(), item.aData.size());
            Util::vectorAppend(output, "\n", 1);
        }
    }
    if (json)
    {
        std::stringstream selectionStream;
        selectionObject.stringify(selectionStream);
        std::string selection = selectionStream.str();
        Util::vectorAppend(output, selection.c_str(), selection.size());
    }

    std::string clipFile = ChildSession::getJailDocRoot() + "clipboard." + tagName;

    std::ofstream fileStream;
    fileStream.open(clipFile);
    fileStream.write(output.data(), output.size());
    fileStream.close();

    if (fileStream.fail())
    {
        LOG_ERR("GetClipboard Failed for tag: " << tagName);
        return false;
    }

    LOG_TRC("Sending clipboardcontent of size " << output.size() << " bytes");
    sendTextFrame("clipboardcontent: file=" + clipFile);

    return true;
}

bool ChildSession::setClipboard(const StringVector& tokens)
{
    std::string clipFile;

    if (tokens.size() < 2 || !getTokenString(tokens[1], "name", clipFile))
    {
        sendTextFrameAndLogError("error: cmd=setclipboard name=filename");
        return false;
    }

    // Each set clipboard request has its own file.
    const FileUtil::OwnedFile clipFileOwner(clipFile);

    try {
        ClipboardData data;
        std::ifstream stream(clipFile);

        if (!stream)
        {
            LOG_ERR("unable to open clipboard: " << clipFile);
            return false;
        }

        const auto clipFileSize = FileUtil::Stat(clipFile).size();
        SigUtil::addActivity(getId(), "setClipboard " + std::to_string(clipFileSize) + " bytes");

        if (clipFileSize == 0)
        {
            LOG_WRN("Ignoring empty clipboard file: " << clipFile);
            return false;
        }

        // See if the data is in the usual mimetype-size-content format or is just plain HTML.
        std::string firstLine;
        std::getline(stream, firstLine, '\n');
        std::vector<char> html;
        bool hasHTML = firstLine.starts_with("<!DOCTYPE html>");
        stream.seekg(0, stream.beg);
        if (hasHTML)
        {
            // It's just HTML: copy that as-is.
            std::vector<char> buf(std::istreambuf_iterator<char>(stream), {});
            html = std::move(buf);
        }
        else
        {
            data.read(stream);
        }

        std::vector<COKitClipboardItem> items;
        if (html.empty())
        {
            items.reserve(data.size());
            for (size_t i = 0; i < data.size(); ++i)
                items.push_back({ data._mimeTypes[i],
                                  std::vector<char>(data._content[i].begin(),
                                                    data._content[i].end()) });
        }
        else
        {
            items.push_back({ "text/html", std::move(html) });
        }

        getLOKitDocument()->setView(_viewId);

        if (!getLOKitDocument()->setClipboard(items))
            LOG_ERR("set clipboard returned failure");
        else
            LOG_TRC("set clipboard succeeded");
    } catch (const std::exception& ex) {
        LOG_ERR("set clipboard failed with exception: " << ex.what());
    } catch (...) {
        LOG_ERR("set clipboard failed with exception");
    }
    // FIXME: implement me [!] ...
    return false;
}

namespace
{
/// Returns the part of a message after the newline that ends its first line. A message with no
/// newline has an empty body.
std::string_view getMessageBody(const char* buffer, const std::size_t length)
{
    const std::string_view message(buffer, length);
    const std::size_t newline = message.find('\n');
    if (newline == std::string_view::npos)
        return std::string_view();

    return message.substr(newline + 1);
}

/// Returns true when every entry in the body of a text/uri-list is a web address. In that format
/// an empty line or a line starting with '#' is a comment, so those lines are skipped.
bool uriListHasOnlyWebAddresses(const std::string_view body)
{
    for (const std::string& line : Util::splitStringToVector(std::string(body), '\n'))
    {
        const std::string entry =
            Util::toLower(std::string(Util::trimmed(Util::rtrim(line, '\r'))));
        if (entry.empty() || entry[0] == '#')
            continue;
        if (!entry.starts_with("http://") && !entry.starts_with("https://"))
            return false;
    }

    return true;
}
}

bool ChildSession::paste(const char* buffer, std::size_t length, const StringVector& tokens)
{
    std::string mimeType;
    if (tokens.size() < 2 || !getTokenString(tokens[1], "mimetype", mimeType) ||
        mimeType.empty())
    {
        sendTextFrameAndLogError("error: cmd=paste kind=syntax");
        return false;
    }

    if (mimeType.find("application/x-openoffice-embed-source-xml") == 0)
    {
        LOG_TRC("Re-writing garbled mime-type " << mimeType);
        mimeType = "application/x-openoffice-embed-source-xml;windows_formatname=\"Star Embed Source (XML)\"";
    }

    const std::string_view body = getMessageBody(buffer, length);
    const char* data = body.data();
    std::size_t size = body.size();
#if MOBILEAPP
    // The app builds talk to the native side over a string-only bridge that cannot carry a binary
    // payload, so _pasteTypedBlob in browser/src/map/Clipboard.js base64-encoded it. (The bridge
    // surfaces as a qtwebchannel "Could not convert argument QJsonValue(object, QJsonObject()) to
    // target type QString ." bug on CODA-Q, a "the server encountered a unknown error while parsing
    // the [object command" error on CODA-W, and string-typed WebView message handlers on the Mac
    // and iOS.) Decode it back to the raw bytes here.
    std::string dec;
    [[maybe_unused]] auto const res = macaron::Base64::Decode(std::string_view(data, size), dec);
    assert(res.empty());
    data = dec.data();
    size = dec.size();
#endif

    // Core registers no image/gif clipboard format (FormatArray_Impl in
    // sot/source/base/exchange.cxx), so pasting one inserts nothing, and the
    // paste paths that do take an image flatten it to a Bitmap, dropping the
    // animation. .uno:InsertGraphic reads the file through GraphicFilter,
    // which keeps it.
    if (size > 0 && mimeType == "image/gif" && !isReadOnly())
        return insertPastedGif(data, size);

    // The browser puts only web addresses on a uri-list and never offers a file name format, so a
    // paste in the server build accepts exactly that. The app build reads the system clipboard
    // through its own provider and does not pass through here for files.
    if (!Util::isMobileApp() &&
        (mimeType.starts_with("application/x-openoffice-file") ||
         (mimeType.starts_with("text/uri-list") &&
          !uriListHasOnlyWebAddresses(std::string_view(data, size)))))
    {
        sendTextFrameAndLogError("error: cmd=paste kind=notallowed");
        return false;
    }

    bool success = false;
    std::string result = "pasteresult: ";
    if (size > 0)
    {
        getLOKitDocument()->setView(_viewId);

        if (Log::traceEnabled())
        {
            // Ensure 8 byte alignment for the start of the data, SpookyHash needs it.
            std::vector<char> toHash(data, data + size);
            LOG_TRC("Paste data of size " << size << " bytes and hash " << SpookyHash::Hash64(toHash.data(), toHash.size(), 0));
        }
        success = getLOKitDocument()->paste(mimeType.c_str(), std::span(data, size));
        if (!success)
            LOG_WRN("Paste failed " << getLOKitLastError());
    }
    if (success)
        result += "success";
    else
        result += "fallback";
    sendTextFrame(result);

    return true;
}

std::string ChildSession::writeFileToJail(const std::string& path, const char* data,
                                          std::size_t size)
{
    std::ofstream stream(path, std::ios::out | std::ios::binary);
    stream.write(data, size);
    stream.close();
    if (!stream)
    {
        LOG_ERR("Failed to write " << size << " bytes to [" << path << ']');
        return std::string();
    }

    return Poco::URI(Poco::Path(path)).toString();
}

void ChildSession::postInsertCommand(const std::string& type, const std::string& url,
                                     int multimedia_width, int multimedia_height)
{
    const std::string escapedUrl = JsonUtil::escapeJSONValue(url);

    std::string command;
    std::string arguments;
    if (type == "multimedia" || type == "multimediaurl") {
        command = ".uno:InsertAVMedia";
        arguments = "{"
            "\"URL\":{"
                "\"type\":\"string\","
                "\"value\":\"" + escapedUrl + "\""
            "},"
            "\"IsLink\":{"
                "\"type\":\"boolean\","
                "\"value\":\"false\""
            "},"
            "\"Size\":{"
                "\"type\":\"any\","
                "\"value\":{"
                    "\"type\":\"com.sun.star.awt.Size\","
                    "\"value\":{"
                        // Core can't calculate the size for us due to a lack of gstreamer,
                        // but for multimedia (not multimediaurl) we can do it in online with a <video> element
                        "\"Width\":{"
                            "\"type\":\"long\","
                            "\"value\":" + std::to_string(multimedia_width) +
                        "},"
                        "\"Height\":{"
                            "\"type\":\"long\","
                            "\"value\":" + std::to_string(multimedia_height) +
                        "}"
                    "}"
                "}"
            "}"
        "}";
    }
    else if (type == "videobackground")
    {
        command = ".uno:InsertVideoBackground";
        arguments = "{"
            "\"FileName\":{"
                "\"type\":\"string\","
                "\"value\":\"" + escapedUrl + "\""
            "}}";
    }
    else if (type == "comparedocuments" || type == "comparedocumentsurl")
    {
        command = ".uno:CompareDocuments";
        arguments = "{"
            "\"URL\":{"
                "\"type\":\"string\","
                "\"value\":\"" + escapedUrl + "\""
            "}}";
    } else {
        command = (type == "selectbackground" ? ".uno:SelectBackground" : ".uno:InsertGraphic");
        arguments = "{"
            "\"FileName\":{"
                "\"type\":\"string\","
                "\"value\":\"" + escapedUrl + "\""
            "}}";
    }

    getLOKitDocument()->setView(_viewId);

    LOG_TRC("Inserting " << type << ": " << command << ' ' << arguments.c_str());

    if (!Util::isMobileApp() && UnitKit::get().filterInsertCommand(command, arguments))
        return;

    // Inserting a remote multimedia URL downloads the file here and can block for a while, so ask
    // to be told when the command finishes. The result of a media insert carries the id of the new
    // video, and it goes to this view only.
    const bool notifyWhenFinished =
        (type == "multimedia" || type == "multimediaurl" || type == "videobackground");
    getLOKitDocument()->postUnoCommand(command.c_str(), arguments.c_str(), notifyWhenFinished);
}

bool ChildSession::insertPastedGif(const char* data, std::size_t size)
{
    // .uno:InsertGraphic takes a URL, so the bytes become a file in the same
    // jail directory the /insertfile upload writes to.
    const std::string dir = getJailDocRoot() + "insertfile";
    FileUtil::createDirectories(dir);

    // The name is a hash of the bytes, so the same image reuses one file and a retry rewrites it.
    SpookyHash hash;
    hash.Init(0, 0);
    hash.Update(data, size);
    uint64_t hash1;
    uint64_t hash2;
    hash.Final(&hash1, &hash2);

    const std::string url =
        writeFileToJail(dir + "/paste-" + HexUtil::encodeId(hash1, 16) + ".gif", data, size);
    if (url.empty())
    {
        sendTextFrame("pasteresult: fallback");
        return false;
    }

    postInsertCommand("graphic", url, 0, 0);

    sendTextFrame("pasteresult: success");

    return true;
}

namespace
{
/// The file name of a picked upload "<random hex>-<file name>", or empty for any other shape.
std::string pickedFileName(const std::string& uploadName)
{
    const std::size_t dash = uploadName.find('-');
    if (dash == std::string::npos || dash == 0 || dash + 1 >= uploadName.size() ||
        !std::all_of(uploadName.begin(), uploadName.begin() + dash,
                     [](unsigned char c) { return std::isxdigit(c) != 0; }))
        return std::string();

    const std::string fileName = uploadName.substr(dash + 1);
    if (!Util::isPlainFileName(fileName))
        return std::string();
    return fileName;
}

/// The local path a file: URL names, or empty for any other URL. A host in
/// the URL names a network share on Windows and a remote file elsewhere.
std::string localPathOfFileUrl(const std::string& url)
{
    try
    {
        const Poco::URI uri(url);
        if (uri.getScheme() != "file")
            return std::string();
#ifndef _WIN32
        if (!uri.getHost().empty())
            return std::string();
#endif

        return FileUtil::localPathOfFileUri(uri.getHost(), uri.getPath());
    }
    catch (const std::exception&)
    {
        return std::string();
    }
}

/// Whether url is a file: URL, with no query or fragment, naming one plain file directly in
/// folder, which ends with '/'.
bool isFileUrlDirectlyIn(const std::string& url, const std::string& folder)
{
    const std::string path = localPathOfFileUrl(url);
    if (!path.starts_with(folder) || !Util::isPlainFileName(path.substr(folder.size())))
        return false;

    const Poco::URI uri(url);
    return uri.getRawQuery().empty() && uri.getRawFragment().empty();
}

/// Whether url is an http or https URL.
bool isHttpUrl(const std::string& url)
{
    const std::string lower = Util::toLower(url);
    return lower.starts_with("http://") || lower.starts_with("https://");
}
}

std::size_t ChildSession::insertReadableFiles(std::string_view uriList)
{
    const StringVector lines = StringVector::tokenizeAnyOf(std::string(uriList), "\r\n");
    std::vector<std::string> urls;
    for (const StringToken& line : lines)
    {
        const std::string url = lines.getParam(line);
        // A line starting with '#' is a comment (RFC 2483).
        if (url[0] == '#')
            continue;
        const std::string path = localPathOfFileUrl(url);
        if (path.empty())
            continue;

        std::ifstream file;
        FileUtil::openFileToIFStream(path, file);
        if (!file.good())
        {
            LOG_WRN("Skipping the file [" << path << "] of the list: cannot read it");
            continue;
        }
        urls.push_back(url);
    }

    if (urls.empty())
        return 0;
    // The engine inserts the list when every file is a picture or media, else nothing.
    return getLOKitDocument()->insertFiles(urls);
}

bool ChildSession::insertFileList(const char* buffer, std::size_t length, const StringVector& /*tokens*/)
{
    // Only the in-process apps read local files, and only an editing view
    // inserts.
    if (!Util::isMobileApp() || isReadOnly())
    {
        sendTextFrameAndLogError("error: cmd=insertfilelist kind=notallowed");
        return false;
    }

    const std::string firstLine = getFirstLine(std::string_view(buffer, length));
    const std::size_t bodyStart = firstLine.size() + 1;
    if (bodyStart >= length)
        return true;

    getLOKitDocument()->setView(_viewId);
    insertReadableFiles(std::string_view(buffer + bodyStart, length - bodyStart));
    return true;
}

bool ChildSession::pasteFileList()
{
    // The engine's own copy has no uri-list, so this reads only a foreign
    // clipboard. Both lists come from one read: a provider's readable list
    // wins, and the source's own list keeps the paths that the engine links.
    const std::string mimeTypes[] = { "text/uri-list", ReadableUriListMimeType };
    const std::vector<COKitClipboardItem> items = getLOKitDocument()->getClipboard(mimeTypes);
    if (items.size() != 2 || items[0].aData.empty())
        return false;
    const std::vector<char>& list = items[1].aData.empty() ? items[0].aData : items[1].aData;

    return insertReadableFiles(std::string_view(list.data(), list.size())) > 0;
}

// videoposter name=<staged file> id=<unique id of the video shape>
// The client produced a preview image out of the video and uploaded it
bool ChildSession::setVideoPoster(const StringVector& tokens)
{
    std::string name;
    std::string id;
    if (tokens.size() != 3 || !getTokenString(tokens[1], "name", name) ||
        !getTokenString(tokens[2], "id", id) || id.empty() ||
        !std::all_of(id.begin(), id.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)); }))
    {
        sendTextFrameAndLogError("error: cmd=videoposter kind=syntax");
        return false;
    }

    if (isReadOnly())
    {
        sendTextFrameAndLogError("error: cmd=videoposter kind=failure");
        return false;
    }

    const std::string jailDoc = getJailDocRoot();
    const std::string url = "file://" + jailDoc + "insertfile/" + name;
    if (!isFileUrlDirectlyIn(url, jailDoc + "insertfile/"))
    {
        sendTextFrameAndLogError("error: cmd=videoposter kind=syntax");
        return false;
    }

    const std::string arguments = "{"
        "\"FileName\":{"
            "\"type\":\"string\","
            "\"value\":\"" + JsonUtil::escapeJSONValue(url) + "\""
        "},"
        "\"ObjectId\":{"
            "\"type\":\"string\","
            "\"value\":\"" + id + "\""
        "}}";

    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->postUnoCommand(".uno:SetVideoPoster", arguments.c_str(), false);
    return true;
}

bool ChildSession::insertFile(const StringVector& tokens)
{
    std::string name, type, data;
    int multimedia_width = 0;
    int multimedia_height = 0;
    int filePickId = 0;

    if (!Util::isMobileApp())
    {
        if (tokens.size() < 3 || !getTokenString(tokens[1], "name", name) ||
            !getTokenString(tokens[2], "type", type))
        {
            sendTextFrameAndLogError("error: cmd=insertfile kind=syntax");
            return false;
        }

        if (type == "multimedia") {
            if (tokens.size() != 5 || !getTokenInteger(tokens[3], "width", multimedia_width) ||
                !getTokenInteger(tokens[4], "height", multimedia_height)) {
                sendTextFrameAndLogError("error: cmd=insertfile kind=syntax");
                return false;
            }
        } else if (tokens.size() != 3) {
            sendTextFrameAndLogError("error: cmd=insertfile kind=syntax");
            return false;
        }
    }
    else
    {
        if (tokens.size() < 4 || !getTokenString(tokens[1], "name", name) ||
            !getTokenString(tokens[2], "type", type) || !getTokenString(tokens[3], "data", data))
        {
            sendTextFrameAndLogError("error: cmd=insertfile kind=syntax");
            return false;
        }

        if (type == "multimedia") {
            if (tokens.size() != 6 || !getTokenInteger(tokens[4], "width", multimedia_width) ||
                !getTokenInteger(tokens[5], "height", multimedia_height)) {
                sendTextFrameAndLogError("error: cmd=insertfile kind=syntax");
                return false;
            }
        } else if (type == "filepicker") {
            if (tokens.size() != 5 || !getTokenInteger(tokens[4], "id", filePickId) ||
                filePickId < 0) {
                sendTextFrameAndLogError("error: cmd=insertfile kind=syntax");
                return false;
            }
        } else if (tokens.size() != 4) {
            sendTextFrameAndLogError("error: cmd=insertfile kind=syntax");
            return false;
        }
    }

    SigUtil::addActivity(getId(), "insertFile " + type);

    LOG_TRC("InsertFile with arguments: " << type << ": " << (data.empty() ? name : std::string("binary data")));

    if (type == "filepicker" && Util::isMobileApp())
    {
        // The name is URL-encoded and "<random hex>-<file name>" like an upload on the server.
        std::string uploadName;
        try
        {
            URI::decode(name, uploadName);
        }
        catch (const Poco::SyntaxException&)
        {
        }

        std::string url;
        const std::string fileName = pickedFileName(uploadName);
        if (fileName.empty())
            sendTextFrameAndLogError("error: cmd=insertfile kind=syntax");
        else
        {
            const std::string directory = FileUtil::createRandomTmpDir();
            // The temp root comes back when the directory could not be made.
            if (directory != FileUtil::getSysTempDirectoryPath())
            {
                std::string binaryData;
                macaron::Base64::Decode(data, binaryData);
                url = writeFileToJail(directory + '/' + fileName, binaryData.data(),
                                      binaryData.size());
            }

            if (url.empty())
                sendTextFrameAndLogError("error: cmd=insertfile kind=failure");
        }

        getLOKitDocument()->setView(_viewId);
        _docManager->completeFilePick(static_cast<unsigned>(filePickId), _viewId, url);
        return !url.empty();
    }

    if (type == "graphic" ||
        type == "graphicurl" ||
        type == "selectbackground" ||
        type == "videobackground" ||
        type == "comparedocuments" ||
        type == "comparedocumentsurl" ||
        type == "multimedia" ||
        type == "multimediaurl" )
    {
        std::string url;

        if (!Util::isMobileApp())
        {
            if (type == "graphic" || type == "selectbackground" || type == "videobackground" ||
                type == "multimedia" || type == "comparedocuments")
            {
                std::string jailDoc = getJailDocRoot();
                url = "file://" + jailDoc + "insertfile/" + name;
                if (!isFileUrlDirectlyIn(url, jailDoc + "insertfile/"))
                {
                    sendTextFrameAndLogError("error: cmd=insertfile kind=syntax");
                    return false;
                }
            }
            else if (type == "graphicurl" || type == "multimediaurl" || type == "comparedocumentsurl")
            {
                URI::decode(name, url);
                if (!isHttpUrl(url))
                {
                    sendTextFrameAndLogError("error: cmd=insertfile kind=syntax");
                    return false;
                }
            }
            else
                sendTextFrameAndLogError("error: cmd=insertfile kind=syntax");
        }
        else
        {
            // An app inserts only the data that comes with the message, not a URL:
            if (type == "graphicurl" || type == "multimediaurl" || type == "comparedocumentsurl") {
                sendTextFrameAndLogError("error: cmd=insertfile kind=syntax");
                return false;
            }

            assert(type == "graphic" || type == "multimedia" || type == "selectbackground" ||
                   type == "videobackground" || type == "comparedocuments");
            std::string binaryData;
            macaron::Base64::Decode(data, binaryData);

            std::string decodedName;
            // Both names arrive URL-encoded.
            if (type == "graphic" || type == "videobackground")
            {
                URI::decode(name, decodedName);
            }
            else
            {
                decodedName = std::move(name);
            }

            if (!Util::isPlainFileName(decodedName))
            {
                sendTextFrameAndLogError("error: cmd=insertfile kind=syntax");
                return false;
            }

            const std::string directory = FileUtil::createRandomTmpDir();
            const bool tmpDirCreationFailed = directory == FileUtil::getSysTempDirectoryPath();
            const std::string path = directory + '/' + decodedName;
            const bool pathNotInTmpDir = Poco::Path(path).parent().toString() !=
                                         Poco::Path::forDirectory(directory).toString();
            if (tmpDirCreationFailed || pathNotInTmpDir)
            {
                sendTextFrameAndLogError("error: cmd=insertfile kind=failure");
                return false;
            }

            url = writeFileToJail(path, binaryData.data(), binaryData.size());
        }

        postInsertCommand(type, url, multimedia_width, multimedia_height);
    }

    return true;
}

namespace
{
/// Parses a comma separated list of 0-based slide indices. Returns false on
/// an empty list or a non-numeric entry.
bool parseSlideIndexList(const std::string& list, std::vector<int>& indices)
{
    const StringVector entries = StringVector::tokenize(list, ',');
    if (entries.empty())
        return false;

    indices.reserve(entries.size());
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        const auto [index, valid] = NumUtil::i32FromString(entries[i]);
        if (!valid)
            return false;
        indices.push_back(index);
    }

    return true;
}

/// Whether entry is the identifier a slide keeps in ODF: a braced GUID string.
bool isSlideGuid(const std::string& entry)
{
    if (entry.size() != 38 || entry.front() != '{' || entry.back() != '}')
        return false;

    for (std::size_t i = 1; i + 1 < entry.size(); ++i)
    {
        // The groups of a GUID stand apart at these places.
        if (i == 9 || i == 14 || i == 19 || i == 24)
        {
            if (entry[i] != '-')
                return false;

            continue;
        }

        if (!std::isxdigit(static_cast<unsigned char>(entry[i])))
            return false;
    }

    return true;
}

/// Parses a comma separated list of slide identifiers, each a braced GUID string. Returns false on
/// an empty list or an entry that is no identifier.
bool parseSlideGuidList(const std::string& list, std::vector<std::string>& guids)
{
    const StringVector entries = StringVector::tokenize(list, ',');
    if (entries.empty())
        return false;

    guids.reserve(entries.size());
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        const std::string entry = entries[i];
        if (!isSlideGuid(entry))
            return false;

        guids.push_back(entry);
    }

    return true;
}

/// Joins slide identifiers into a comma separated list.
std::string joinSlideGuidList(const std::vector<std::string>& guids)
{
    std::ostringstream list;
    for (std::size_t i = 0; i < guids.size(); ++i)
        list << (i ? "," : "") << guids[i];
    return list.str();
}

/// Joins 0-based slide indices into a comma separated list.
std::string joinSlideIndexList(const std::vector<int>& indices)
{
    std::ostringstream list;
    for (std::size_t i = 0; i < indices.size(); ++i)
        list << (i ? "," : "") << indices[i];
    return list.str();
}

/// Parses a comma separated list of part identifiers. Returns false on an
/// empty list or an entry that names no part.
bool parsePartIdList(const std::string& list, std::vector<std::string>& parts)
{
    const StringVector entries = StringVector::tokenize(list, ',');
    if (entries.empty())
        return false;

    parts.reserve(entries.size());
    for (std::size_t i = 0; i < entries.size(); ++i)
    {
        const std::string entry = entries[i];
        if (!isValidPartId(entry))
            return false;

        parts.push_back(entry);
    }

    return true;
}

/// Joins part identifiers into a comma separated list.
std::string joinPartIdList(const std::vector<std::string>& parts)
{
    std::ostringstream list;
    for (std::size_t i = 0; i < parts.size(); ++i)
        list << (i ? "," : "") << parts[i];
    return list.str();
}

/// The file a slide export writes, in the directory of its own that the export uses.
std::string slideExportPath(const std::string& directory)
{
    return directory + "/sourceslides.odp";
}

/// Minimal validation of a value recorded about the source, such as its time or the identifier
/// and the name of a source section
bool isRecordableSourceString(const std::string& value)
{
    constexpr std::size_t MaxLength = 128;
    return value.size() <= MaxLength && !Util::holdsControlCharacter(value);
}

/// The number of UTF-16 code units that a UTF-8 string takes, which is how the document measures
/// a name. Every byte that starts a sequence counts one unit, and a four-byte sequence, a code
/// point outside the basic plane, counts two.
std::size_t utf16Length(const std::string& value)
{
    std::size_t length = 0;
    for (const unsigned char byte : value)
    {
        if ((byte & 0xC0) != 0x80)
            length += byte >= 0xF0 ? 2 : 1;
    }
    return length;
}

/// Minimal validation of a name recorded about the source. The document limits the name to 128
/// UTF-16 code units, so the name is measured the same way here.
bool isRecordableSourceName(const std::string& name)
{
    constexpr std::size_t MaxLength = 128;
    return utf16Length(name) <= MaxLength && !Util::holdsControlCharacter(name);
}

bool isRecordablePersistentLink(const std::string& link)
{
    constexpr std::size_t MaxPersistentLinkLength = 1024;
    return !link.empty() && link.size() <= MaxPersistentLinkLength &&
           !Util::holdsControlCharacter(link);
}

}

bool ChildSession::exportSlides(const StringVector& tokens)
{
    // Every request for the pages of this document is answered by an exportslides frame,
    // whether the pages were written or not, so that a view waiting on the pages of a document
    // it reads through a remote link hears the answer to its own request.
    // The pages to write are named either by their part, which is what a client picking slides
    // of this document holds, or by the identifier each one keeps in ODF, which is what a
    // document holding pages read from this one records for them.
    std::string slideList;
    std::string guidList;
    if (tokens.size() > 2 ||
        (tokens.size() == 2 && !getTokenString(tokens[1], "slides", slideList) &&
         !getTokenString(tokens[1], "guids", guidList)))
    {
        LOG_ERR("exportslides: the request names no pages this document can write");
        return sendTextFrame("exportslides: {\"status\":\"failed\",\"kind\":\"syntax\"}");
    }

    // No list of pages at all writes every page of the document out.
    std::vector<std::string> slides;
    if (!slideList.empty() && !parsePartIdList(slideList, slides))
    {
        LOG_ERR("exportslides: [" << slideList << "] is no list of parts");
        return sendTextFrame("exportslides: {\"status\":\"failed\",\"kind\":\"syntax\"}");
    }

    std::vector<std::string> guids;
    if (!guidList.empty() && !parseSlideGuidList(guidList, guids))
    {
        LOG_ERR("exportslides: [" << guidList << "] is no list of slide identifiers");
        return sendTextFrame("exportslides: {\"status\":\"failed\",\"kind\":\"syntax\"}");
    }

    const std::string pages =
        guids.empty() ? joinPartIdList(slides) : joinSlideGuidList(guids);

    // Writing the pages out holds the document for as long as it takes, so it runs in a forked
    // child where one can be had, and the other views go on working meanwhile.
    _docManager->queueSlideExport(std::static_pointer_cast<ChildSession>(shared_from_this()),
                                  pages);
    return true;
}

std::string ChildSession::createSlideExportDirectory()
{
    // The presentation is written in a directory of this document's own and travels back as
    // the answer, so that whoever asked for it reads no file of this jail and needs to be on
    // no particular machine to have it.
    const std::string directory = FileUtil::createRandomTmpDir();
    if (directory == FileUtil::getSysTempDirectoryPath())
    {
        // A failed directory creation makes createRandomTmpDir fall back to returning the
        // shared system temp root unchanged, and writing the presentation there and removing
        // it again would reach every file this jail keeps in it.
        LOG_ERR("exportslides: there is no directory of this document's own to write in");
        return std::string();
    }

    return directory;
}

bool ChildSession::writeSlides(const std::string& pages, const std::string& directory)
{
    SigUtil::addActivity(getId(), "exportslides");

    getLOKitDocument()->setView(_viewId);

    // Each written slide carries the content hash that its source slide holds.
    refreshSlideContentHashes();

    const std::string url = Poco::URI(Poco::Path(slideExportPath(directory))).toString();
    return getLOKitDocument()->exportPages(pages.c_str(), url.c_str());
}

bool ChildSession::sendWrittenSlides(bool written, const std::string& directory)
{
    try
    {
        const std::string path = slideExportPath(directory);

        // Currently the presentation travels as one frame, limit the max size
        constexpr std::size_t MaxExportSize = 100 * 1024 * 1024;

        std::vector<char> answer;
        bool tooLarge = false;
        if (written)
        {
            const FileUtil::Stat exported(path);
            tooLarge = exported.exists() && exported.size() > MaxExportSize;
            if (tooLarge)
            {
                LOG_ERR("exportslides: the pages of this document come to "
                        << exported.size() << " bytes, over the " << MaxExportSize
                        << " one export carries");
            }
            else
            {
                static constexpr std::string_view Header =
                    "exportslides: {\"status\":\"written\"}\n";
                answer.assign(Header.begin(), Header.end());
                // A presentation that could not be read back, or that holds nothing, is no answer.
                if (FileUtil::readFile(path, answer, MaxExportSize) <= 0)
                    answer.clear();
            }
        }

        FileUtil::removeFile(directory, true);

        if (tooLarge)
            return sendTextFrame("exportslides: {\"status\":\"failed\",\"kind\":\"toolarge\"}");

        if (answer.empty())
        {
            // The pages could not be written, which is what a document holding none of the slides
            // that were asked for by identifier comes to.
            LOG_ERR("exportslides: the pages of this document were not written");
            return sendTextFrame("exportslides: {\"status\":\"failed\",\"kind\":\"failed\"}");
        }

        return sendBinaryFrame(answer.data(), answer.size());
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("exportslides: the written pages could not be sent: " << exc.what());
        FileUtil::removeFile(directory, true);
        return sendTextFrame("exportslides: {\"status\":\"failed\",\"kind\":\"failed\"}");
    }
}

bool ChildSession::exportSlidesHere(const std::string& pages)
{
    const std::string directory = createSlideExportDirectory();
    if (directory.empty())
        return sendTextFrame("exportslides: {\"status\":\"failed\",\"kind\":\"failed\"}");

    return sendWrittenSlides(writeSlides(pages, directory), directory);
}

bool ChildSession::exportSlidesBackground([[maybe_unused]] const std::string& pages,
                                          [[maybe_unused]] const std::function<void()>& ended)
{
    if constexpr (!Util::isMobileAppBuild())
    {
        // The directory is made here, so that this process knows where the child writes and
        // reads the presentation from there once the child is done.
        const std::string directory = createSlideExportDirectory();
        if (directory.empty())
            return false;

        const std::weak_ptr<ChildSession> weakSelf =
            std::static_pointer_cast<ChildSession>(shared_from_this());
        BackgroundExportHandlers handlers;
        handlers.finished = [weakSelf, directory, ended](bool success)
        {
            if (const std::shared_ptr<ChildSession> self = weakSelf.lock())
                self->sendWrittenSlides(success, directory);
            else
                FileUtil::removeFile(directory, true);
            ended();
        };
        handlers.runInForeground = [weakSelf, directory, pages, ended]
        {
            FileUtil::removeFile(directory, true);
            if (const std::shared_ptr<ChildSession> self = weakSelf.lock())
                self->exportSlidesHere(pages);
            ended();
        };

        if (_docManager->forkToSave(
                [this, pages, directory]
                {
                    // This runs in the forked process, and writes the pages out.
                    const bool written = writeSlides(pages, directory);

                    // Whatever core raised on the way goes out ahead of the result, so the
                    // parent has seen any question the export needs answered before it acts
                    // on the result.
                    _docManager->drainCallbacks();

                    sendTextFrame(std::string("exportresult: success=") +
                                  (written ? "true" : "false"));
                    SigUtil::addActivity("async slide export process exiting");
                },
                getViewId(), BackgroundForkPurpose::Export, handlers))
            return true;

        FileUtil::removeFile(directory, true);
    }

    return false;
}

bool ChildSession::slideImportInsert(const StringVector& tokens)
{
    // The one subcommand of the family is insert.
    if (tokens.size() < 2 || !tokens.equals(1, "insert"))
    {
        sendTextFrameAndLogError("error: cmd=slideimport kind=syntax");
        return false;
    }

    std::string encodedFile;
    std::string encodedSource;
    // The time the source was last modified now, recorded on linked pages so a
    // later comparison tells whether they are up to date. Optional.
    std::string encodedTime;
    std::string slideList;
    // The positions the slides of a linked insert hold in the source, which links each page to a
    // position rather than to one slide. Optional.
    std::string sourcePositionList;
    // How the pages go in: as plain slides, as a section of their own holding the section of
    // the source they make up, or as the whole presentation in the sections of the source.
    // Optional, slides when absent.
    std::string as;
    // The identifier and the name of the unit of the source the pages make up, which a section
    // insert records with the section, and the name of the source, which a presentation insert
    // records. A slides insert names no unit.
    std::string encodedId;
    std::string encodedName;
    int at = -1;
    bool link = false;
    bool haveFile = false;
    bool haveSource = false;
    bool haveTime = false;
    bool haveAs = false;
    bool haveId = false;
    bool haveName = false;
    bool malformed = false;
    for (std::size_t i = 2; i < tokens.size() && !malformed; ++i)
    {
        // Each option is given once, and an insert carries nothing else.
        std::string value;
        int number = 0;
        if (getTokenString(tokens[i], "file", value))
        {
            malformed = std::exchange(haveFile, true);
            encodedFile = std::move(value);
        }
        else if (getTokenString(tokens[i], "source", value))
        {
            malformed = std::exchange(haveSource, true);
            encodedSource = std::move(value);
        }
        else if (getTokenString(tokens[i], "time", value))
        {
            malformed = std::exchange(haveTime, true);
            encodedTime = std::move(value);
        }
        else if (getTokenString(tokens[i], "slides", value))
        {
            slideList = std::move(value);
        }
        else if (getTokenString(tokens[i], "sourcepositions", value))
        {
            sourcePositionList = std::move(value);
        }
        else if (getTokenString(tokens[i], "as", value))
        {
            malformed = std::exchange(haveAs, true);
            as = std::move(value);
        }
        else if (getTokenString(tokens[i], "id", value))
        {
            malformed = std::exchange(haveId, true);
            encodedId = std::move(value);
        }
        else if (getTokenString(tokens[i], "name", value))
        {
            malformed = std::exchange(haveName, true);
            encodedName = std::move(value);
        }
        else if (getTokenInteger(tokens[i], "at", number))
        {
            at = number;
        }
        else if (getTokenInteger(tokens[i], "link", number))
        {
            link = number != 0;
        }
        else
        {
            malformed = true;
        }
    }

    // The name of the staged file is read on its own and before the rest of the command, so
    // that the file it names is owned from here on and goes whatever the rest comes to.
    std::string file;
    if (haveFile)
    {
        try
        {
            URI::decode(encodedFile, file);
        }
        catch (const Poco::Exception& exc)
        {
            LOG_ERR("slideimport insert: cannot decode the staged name: " << exc.displayText());
            file.clear();
        }
    }

    // The pages come from a file staged in the jail, picked out of the staging area by name,
    // so the name is a plain file name: no path separator and not a directory reference. A
    // name of any other shape names nothing in the staging area.
    if (!Util::isPlainFileName(file))
    {
        sendTextFrameAndLogError("error: cmd=slideimport kind=syntax");
        return false;
    }

    // The file was staged for this one insert, so it leaves the staging area when this call
    // returns, whether the insert runs or not.
    const FileUtil::OwnedFile stagedFile(getJailDocRoot() + "insertfile/" + file,
                                         /*recursive=*/true);
    const std::string& sharedStagedPath = stagedFile._file;

    std::vector<int> slides;
    if (!slideList.empty() && !parseSlideIndexList(slideList, slides))
        malformed = true;

    std::vector<int> sourcePositions;
    if (!sourcePositionList.empty() && !parseSlideIndexList(sourcePositionList, sourcePositions))
        malformed = true;

    std::string source;
    std::string lastModifiedTime;
    std::string sourceId;
    std::string sourceName;
    if (!malformed)
    {
        try
        {
            URI::decode(encodedSource, source);
            URI::decode(encodedTime, lastModifiedTime);
            URI::decode(encodedId, sourceId);
            URI::decode(encodedName, sourceName);
        }
        catch (const Poco::Exception& exc)
        {
            LOG_ERR("slideimport insert: cannot decode the command: " << exc.displayText());
            malformed = true;
        }
    }

    if (malformed)
    {
        sendTextFrameAndLogError("error: cmd=slideimport kind=syntax");
        return false;
    }

    if (haveSource && !isRecordablePersistentLink(source))
    {
        sendTextFrameAndLogError("error: cmd=slideimport kind=syntax");
        return false;
    }

    // The time is recorded on the pages the insert links, and is written out with them.
    if (!isRecordableSourceString(lastModifiedTime))
    {
        sendTextFrameAndLogError("error: cmd=slideimport kind=syntax");
        return false;
    }

    // The pages go in as slides, as a section or as a whole presentation. A section is the one
    // unit of the source the insert names, by its identifier, a GUID, and its name, both
    // recorded with the section whether it is linked or not. Its slides are read by the
    // identifier of each source slide, so it takes no positions. A presentation is every page of
    // the source in the sections of the source, so it names no slides and no positions. It is
    // named by the name of the source document, which the link records and which the section of
    // the pages outside any section takes, so that name is given and is not empty. A slides
    // insert names no unit. The name of a unit is recorded like the source time.
    const bool asSection = as == "section";
    const bool asPresentation = as == "presentation";
    bool wellFormed = false;
    if (asSection)
        wellFormed = haveId && isSlideGuid(sourceId) && haveName && sourcePositions.empty();
    else if (asPresentation)
        wellFormed = !haveId && haveName && !sourceName.empty() && slides.empty() &&
                     sourcePositions.empty();
    else
        wellFormed = (!haveAs || as == "slides") && !haveId && !haveName;
    if (!wellFormed || !isRecordableSourceName(sourceName))
    {
        sendTextFrameAndLogError("error: cmd=slideimport kind=syntax");
        return false;
    }

    // Pages are linked to the source document the insert names, so a link insert needs one.
    if (link && !haveSource)
    {
        sendTextFrameAndLogError("error: cmd=slideimport kind=nosource");
        return false;
    }

    // An insert adds pages to the document, which a view that cannot edit does not do.
    if (isReadOnly())
    {
        LOG_ERR("slideimport insert: a read-only view does not insert slides");
        sendTextFrameAndLogError("error: cmd=slideimport kind=failure");
        return false;
    }

    if (!FileUtil::Stat(sharedStagedPath).exists())
    {
        LOG_ERR("slideimport insert: no file staged as [" << file << ']');
        sendTextFrameAndLogError("error: cmd=slideimport kind=cantload");
        return false;
    }

    SigUtil::addActivity(getId(), "slideimport insert");

    getLOKitDocument()->setView(_viewId);

    std::ostringstream options;
    options << "{\"slides\":[" << joinSlideIndexList(slides) << "],\"sourcePositions\":["
            << joinSlideIndexList(sourcePositions) << "],\"at\":" << at
            << ",\"link\":" << (link ? "true" : "false") << ",\"source\":\""
            << JsonUtil::escapeJSONValue(source) << "\",\"lastModifiedTime\":\""
            << JsonUtil::escapeJSONValue(lastModifiedTime) << "\",\"as\":\""
            << (asSection ? "section" : asPresentation ? "presentation" : "slides")
            << "\",\"sourceId\":\""
            << JsonUtil::escapeJSONValue(sourceId) << "\",\"sourceName\":\""
            << JsonUtil::escapeJSONValue(sourceName) << "\"}";

    const int slidesBefore = getLOKitDocument()->getParts();

    // The document reads the staged file within this call, so the pages of it belong to the
    // document from here on and the file itself is wanted no longer.
    const std::string url = Poco::URI(Poco::Path(sharedStagedPath)).toString();
    const bool inserted =
        getLOKitDocument()->insertPagesFromFile(url.c_str(), options.str().c_str());

    if (!inserted)
    {
        sendTextFrameAndLogError("error: cmd=slideimport kind=failure");
        return false;
    }

    // The slides the document gained are the ones this insert added. An insert naming no
    // slides takes every page of the staged file, so the count is read off the document
    // rather than off the command.
    const int insertedCount = std::max(0, getLOKitDocument()->getParts() - slidesBefore);

    return sendTextFrame("slideimport: {\"status\":\"inserted\",\"count\":" +
                         std::to_string(insertedCount) + '}');
}

namespace
{
/// Whether a link list holds a link of the given unit, "slide", "section" or "presentation", to
/// the named source document. An id names the one unit to look for; an empty id takes any link
/// of that unit, or of any unit when the unit is empty too.
bool linksToSource(const std::string& linksJson, const std::string& source,
                   const std::string& unit = std::string(), const std::string& id = std::string())
{
    Object::Ptr object;
    if (!JsonUtil::parseJSON(linksJson, object))
        return false;

    const Poco::JSON::Array::Ptr links = object->getArray("links");
    for (std::size_t i = 0; links && i < links->size(); ++i)
    {
        const Object::Ptr entry = JsonUtil::getObject(links, i);
        if (!entry || JsonUtil::getJSONValue<std::string>(entry, "source") != source)
            continue;
        if (!unit.empty() && JsonUtil::getJSONValue<std::string>(entry, "unit") != unit)
            continue;
        if (id.empty() || JsonUtil::getJSONValue<std::string>(entry, "id") == id)
            return true;
    }

    return false;
}

/// The options a slidelink command carries after its subcommand and, for an update, after the
/// source and the file: each one at most once, in any order.
struct SlideLinkOptions
{
    /// The unit the command names, unit=<slide|section|presentation> and id=<identifier>, as
    /// they came.
    std::string encodedUnit;
    std::string encodedId;
    /// The time the source was last modified now, and the name the unit has in the source now,
    /// as they came.
    std::string encodedTime;
    std::string encodedName;
    /// The slides an update leaves as they are, a comma separated list of identifiers, as it
    /// came.
    std::string encodedKeepSlides;
    bool haveUnit = false;
    bool haveId = false;
    bool haveTime = false;
    bool haveName = false;
    bool haveDeep = false;
    bool haveKeep = false;
    bool haveKeepSlides = false;
    /// Whether every link beneath the unit comes off with it.
    bool deep = false;
    /// Whether the sections and the presentations keep the slides they hold in an update.
    bool keep = false;

    /// What every answer names the unit by: unit= and id= as the command spelled them, once the
    /// command carries both.
    std::string named() const
    {
        if (!haveUnit || !haveId)
            return std::string();

        return " unit=" + encodedUnit + " id=" + encodedId;
    }
};

/// Reads the options of a slidelink command from tokens[first] on. False when a token is no
/// option of the family, or when one comes twice. A token that comes twice ends the read before
/// its second value is taken, so an answer names the unit as the command spelled it first.
bool readSlideLinkOptions(const StringVector& tokens, std::size_t first,
                          SlideLinkOptions& options)
{
    for (std::size_t i = first; i < tokens.size(); ++i)
    {
        std::string value;
        int number = 0;
        if (getTokenString(tokens[i], "unit", value))
        {
            if (std::exchange(options.haveUnit, true))
                return false;
            options.encodedUnit = std::move(value);
        }
        else if (getTokenString(tokens[i], "id", value))
        {
            if (std::exchange(options.haveId, true))
                return false;
            options.encodedId = std::move(value);
        }
        else if (getTokenString(tokens[i], "time", value))
        {
            if (std::exchange(options.haveTime, true))
                return false;
            options.encodedTime = std::move(value);
        }
        else if (getTokenString(tokens[i], "name", value))
        {
            if (std::exchange(options.haveName, true))
                return false;
            options.encodedName = std::move(value);
        }
        else if (getTokenString(tokens[i], "keepslides", value))
        {
            if (std::exchange(options.haveKeepSlides, true))
                return false;
            options.encodedKeepSlides = std::move(value);
        }
        else if (getTokenInteger(tokens[i], "deep", number) && (number == 0 || number == 1))
        {
            if (std::exchange(options.haveDeep, true))
                return false;
            options.deep = number != 0;
        }
        else if (getTokenInteger(tokens[i], "keep", number) && (number == 0 || number == 1))
        {
            if (std::exchange(options.haveKeep, true))
                return false;
            options.keep = number != 0;
        }
        else
        {
            return false;
        }
    }

    return true;
}

/// Decodes the unit the options name. unit comes out as "slide", "section" or "presentation" and
/// id as the identifier of the unit in this document, a GUID spelled the way the document spells
/// it. False when the options name no unit, a unit of no known kind, or an identifier that is no
/// GUID.
bool decodeSlideLinkUnit(const SlideLinkOptions& options, std::string& unit, std::string& id)
{
    if (!options.haveUnit || !options.haveId)
        return false;

    if (options.encodedUnit != "slide" && options.encodedUnit != "section" &&
        options.encodedUnit != "presentation")
        return false;

    std::string decoded;
    try
    {
        URI::decode(options.encodedId, decoded);
    }
    catch (const Poco::Exception& exc)
    {
        LOG_ERR("slidelink: cannot decode the identifier: " << exc.displayText());
        return false;
    }

    if (!isSlideGuid(decoded))
        return false;

    // The document spells an identifier in upper case.
    std::transform(decoded.begin(), decoded.end(), decoded.begin(),
                   [](unsigned char c) { return std::toupper(c); });
    unit = options.encodedUnit;
    id = std::move(decoded);
    return true;
}
}

bool ChildSession::slideLink(const StringVector& tokens)
{
    if (tokens.size() >= 2)
    {
        if (tokens.equals(1, "list"))
            return slideLinkList();
        if (tokens.equals(1, "update"))
            return slideLinkUpdate(tokens);
        if (tokens.equals(1, "break"))
            return slideLinkBreak(tokens);
        if (tokens.equals(1, "addsource") || tokens.equals(1, "removesource"))
            return slideLinkKeepSource(tokens);
    }

    sendTextFrameAndLogError("error: cmd=slidelink kind=syntax");
    return false;
}

std::string ChildSession::getSlideLinksJson()
{
    getLOKitDocument()->setView(_viewId);

    const std::string links = getLOKitDocument()->getSlideLinks();
    if (links.empty())
        return "{\"links\":[]}";

    return links;
}

bool ChildSession::slideLinkList() { return sendTextFrame("slidelinks: " + getSlideLinksJson()); }

bool ChildSession::slideLinkUpdate(const StringVector& tokens)
{
    std::string encodedSource;
    std::string encodedFile;
    if (tokens.size() < 4 || !getTokenString(tokens[2], "source", encodedSource) ||
        !getTokenString(tokens[3], "file", encodedFile))
    {
        sendTextFrameAndLogError("error: cmd=slidelink kind=syntax");
        return false;
    }

    // Every answer of an update names the source it was sent for, and the unit when it names
    // one, so that a reader of these messages tells the answers of one command of the family
    // from those of another.
    std::string named = " source=" + encodedSource;

    // The name of the staged file is read on its own and before the rest of the command, so
    // that the file it names is owned from here on and goes whatever the rest comes to.
    std::string file;
    try
    {
        URI::decode(encodedFile, file);
    }
    catch (const Poco::Exception& exc)
    {
        LOG_ERR("slidelink update: cannot decode the file: " << exc.displayText());
        sendTextFrameAndLogError("error: cmd=slidelink kind=syntax" + named);
        return false;
    }

    // The pages are read from a file staged in the jail, picked out of the
    // staging area by name, so the name is a plain file name: no path separator
    // and not a directory reference. A name of any other shape names nothing in
    // the staging area.
    if (!Util::isPlainFileName(file))
    {
        sendTextFrameAndLogError("error: cmd=slidelink kind=syntax" + named);
        return false;
    }

    // The file was staged for this one refresh, so it leaves the staging area
    // when this call returns, whether the refresh runs or not.
    const FileUtil::OwnedFile stagedFile(getJailDocRoot() + "insertfile/" + file,
                                         /*recursive=*/true);
    const std::string& sharedStagedPath = stagedFile._file;

    // The other tokens are optional, in any order: time= names the time the source was last
    // modified now, which the refreshed links record. unit= and id= name the one link to
    // refresh, where no unit refreshes every link of the source that is under no other link,
    // and name= the name that unit has in the source now. keep=1 says the file holds single
    // slides, so a section and a presentation keep the slides they hold and the slide links
    // they span are read. keepslides= names the edited slides that stay as they are.
    SlideLinkOptions options;
    const bool wellFormed = readSlideLinkOptions(tokens, 4, options);
    named += options.named();

    // A unit is named by both of its tokens, a name goes with a unit, and deep is a matter of
    // a break alone, as keep and keepslides are a matter of an update alone.
    std::string unit;
    std::string id;
    if (!wellFormed || options.haveDeep || options.haveUnit != options.haveId ||
        (options.haveName && !options.haveUnit) ||
        (options.haveUnit && !decodeSlideLinkUnit(options, unit, id)))
    {
        sendTextFrameAndLogError("error: cmd=slidelink kind=syntax" + named);
        return false;
    }

    std::string source;
    std::string lastModifiedTime;
    std::string name;
    std::string keepSlides;
    try
    {
        URI::decode(encodedSource, source);
        URI::decode(options.encodedTime, lastModifiedTime);
        URI::decode(options.encodedName, name);
        URI::decode(options.encodedKeepSlides, keepSlides);
    }
    catch (const Poco::Exception& exc)
    {
        LOG_ERR("slidelink update: cannot decode the source, the time or the name: "
                << exc.displayText());
        sendTextFrameAndLogError("error: cmd=slidelink kind=syntax" + named);
        return false;
    }

    // A refresh covers the links to one source document.
    if (!isRecordablePersistentLink(source))
    {
        sendTextFrameAndLogError("error: cmd=slidelink kind=syntax" + named);
        return false;
    }

    // The refreshed links record the time, and a section the name of its source section, and
    // write them out. The slides to keep are named by their GUIDs, at least one.
    std::vector<std::string> keepGuids;
    if (!isRecordableSourceString(lastModifiedTime) || !isRecordableSourceName(name) ||
        (options.haveKeepSlides && !parseSlideGuidList(keepSlides, keepGuids)))
    {
        sendTextFrameAndLogError("error: cmd=slidelink kind=syntax" + named);
        return false;
    }

    // A refresh replaces pages of the document, which is an edit.
    if (isReadOnly())
    {
        LOG_ERR("slidelink update: a read-only view does not refresh links");
        sendTextFrameAndLogError("error: cmd=slidelink kind=failed" + named);
        return false;
    }

    if (!FileUtil::Stat(sharedStagedPath).exists())
    {
        LOG_ERR("slidelink update: no file staged as [" << file << ']');
        sendTextFrameAndLogError("error: cmd=slidelink kind=failed" + named);
        return false;
    }

    SigUtil::addActivity(getId(), "slidelink update");

    getLOKitDocument()->setView(_viewId);

    // The document reads the staged file within this call, so the file itself is wanted no
    // longer. Each link records the source document it is to, and a later refresh of that
    // source reads the file it is given then.
    const std::string url = Poco::URI(Poco::Path(sharedStagedPath)).toString();

    // One link alone is read when the command names it, and every link of the source otherwise.
    std::string notUpdated;
    const int count =
        unit.empty()
            ? getLOKitDocument()->refreshSlideLinks(source.c_str(), url.c_str(),
                                                    lastModifiedTime.c_str(), &notUpdated,
                                                    options.keep, keepSlides.c_str())
            : getLOKitDocument()->refreshSlideLink(
                  unit.c_str(), id.c_str(), source.c_str(), url.c_str(), lastModifiedTime.c_str(),
                  name.c_str(), &notUpdated, options.keep, keepSlides.c_str());

    if (count < 0)
    {
        // The document answers COKIT_SLIDE_LINK_KEEP_REFUSED when a slide to keep is not an edited
        // slide under a link the update reaches: keep. Otherwise it reports only that it refreshed
        // nothing. A source no link of the document is to, or a unit that is not linked to it, is
        // a different matter from a file whose pages could not be read, and a caller can act on
        // the second one.
        const char* kind = "failed";
        if (count == COKIT_SLIDE_LINK_KEEP_REFUSED)
            kind = "keep";
        else if (!linksToSource(getSlideLinksJson(), source, unit, id))
            kind = "notlinked";
        sendTextFrameAndLogError(std::string("error: cmd=slidelink kind=") + kind + named);
        return false;
    }

    // Each refreshed page is the page read for it, so the parts of that source are new ones
    // for every view of the document, and the list goes out before the reply that reports
    // them.
    if (!_docManager->notifyAll("slidelinks: " + getSlideLinksJson()))
        return false;

    std::string reply = "slidelink: {\"status\":\"updated\",\"source\":\"" +
                        JsonUtil::escapeJSONValue(source) + '"';
    if (!unit.empty())
        reply += ",\"unit\":\"" + unit + "\",\"id\":\"" + JsonUtil::escapeJSONValue(id) + '"';

    return sendTextFrame(reply + ",\"count\":" + std::to_string(count) + ",\"notUpdated\":" +
                         (notUpdated.empty() ? "[]" : notUpdated) + '}');
}

bool ChildSession::linkedFile(const StringVector& tokens)
{
    if (tokens.size() == 2 && tokens.equals(1, "list"))
        return sendTextFrame("linkedfiles: " + getLinkedFilesJson());
    if (tokens.size() >= 4 && tokens.size() <= 6 && tokens.equals(1, "source"))
        return linkedFileSource(tokens);
    if (tokens.size() >= 4 && tokens.size() <= 5 && tokens.equals(1, "relink"))
        return linkedFileRelink(tokens);
    if (tokens.size() == 3 && tokens.equals(1, "moved"))
        return linkedFileMoved(tokens);
#if !defined(MACOSAPP) && !defined(QTAPP) && !defined(_WIN32) && !defined(IOS) && !defined(__ANDROID__)
    if (tokens.size() == 2 && tokens.equals(1, "enablepick"))
    {
        _docManager->enableLinkPicks();
        return true;
    }
#endif

    sendTextFrameAndLogError("error: cmd=linkedfile kind=syntax");
    return false;
}

std::string ChildSession::getLinkedFilesToRefreshJson(const Poco::JSON::Object::Ptr& requestObject)
{
    const std::string links = getLinkedFilesJson();

    // The request names the files to read anew by their ids, or names none for every file.
    if (!requestObject || !requestObject->has("ids"))
        return links;
    const Poco::JSON::Array::Ptr ids = requestObject->getArray("ids");
    Poco::JSON::Object::Ptr linksObject;
    if (!ids || !JsonUtil::parseJSON(links, linksObject) || !linksObject->getArray("links"))
        return links;

    std::set<std::string> asked;
    for (std::size_t i = 0; i < ids->size(); ++i)
        asked.insert(JsonUtil::getElement<std::string>(ids, i));

    const Poco::JSON::Array::Ptr all = linksObject->getArray("links");
    Poco::JSON::Array::Ptr chosen = new Poco::JSON::Array();
    for (std::size_t i = 0; i < all->size(); ++i)
    {
        const Poco::JSON::Object::Ptr link = JsonUtil::getObject(all, i);
        if (link && asked.count(JsonUtil::getJSONValue<std::string>(link, "id")))
            chosen->add(link);
    }
    linksObject->set("links", chosen);
    std::ostringstream oss;
    linksObject->stringify(oss);
    return oss.str();
}

std::string ChildSession::getLinkedFilesJson()
{
    getLOKitDocument()->setView(_viewId);

    const std::string links = getLOKitDocument()->getLinkedFiles();
    if (links.empty())
        return "{\"links\":[]}";

    return links;
}

bool ChildSession::linkedFileSource(const StringVector& tokens)
{
    std::string encodedId;
    std::string encodedFile;
    if (!getTokenString(tokens[2], "id", encodedId) || !getTokenString(tokens[3], "file", encodedFile))
    {
        sendTextFrameAndLogError("error: cmd=linkedfile kind=syntax");
        return false;
    }

    std::string id;
    std::string file;
    try
    {
        URI::decode(encodedId, id);
        URI::decode(encodedFile, file);
    }
    catch (const Poco::Exception& exc)
    {
        LOG_ERR("linkedfile source: cannot decode the id or the file: " << exc.displayText());
        sendTextFrameAndLogError("error: cmd=linkedfile kind=syntax");
        return false;
    }

    // What the storage said about the file: its reference for it, source=, and when it was last
    // modified, time=, both percent-encoded and optional.
    std::string source;
    std::string time;
    for (std::size_t i = 4; i < tokens.size(); ++i)
    {
        std::string encoded;
        std::string* value = nullptr;
        if (getTokenString(tokens[i], "source", encoded) && source.empty())
            value = &source;
        else if (getTokenString(tokens[i], "time", encoded) && time.empty())
            value = &time;
        try
        {
            if (value)
                URI::decode(encoded, *value);
        }
        catch (const Poco::Exception&)
        {
            value = nullptr;
        }
        const std::size_t maxLength = value == &time ? 64 : 1024;
        if (!value || value->empty() || value->size() > maxLength ||
            std::any_of(value->begin(), value->end(),
                        [](unsigned char c) { return c < 0x20 || c == 0x7f; }))
        {
            sendTextFrameAndLogError("error: cmd=linkedfile kind=syntax");
            return false;
        }
    }

    // On a server the copy is picked out of the staging area by name, so the name is a plain file
    // name: no path separator and not a directory reference. In an app, the app itself names its
    // copy, or the file where it may read it, by a file URL.
    const bool appFile = Util::isMobileApp() && file.starts_with("file://");
    if (id.empty() || (!appFile && !Util::isPlainFileName(file)))
    {
        sendTextFrameAndLogError("error: cmd=linkedfile kind=syntax");
        return false;
    }

    // A copy the server staged stays in the staging area until a fresh copy of the same file
    // replaces it, as every update of the link reads it again; one the kit does not take goes at
    // once. The app keeps its own copies.
    const std::string path =
        appFile ? Poco::URI(file).getPath() : getJailDocRoot() + "insertfile/" + file;
    if (!FileUtil::Stat(path).exists())
    {
        LOG_ERR("linkedfile source: no file staged as [" << file << ']');
        sendTextFrameAndLogError("error: cmd=linkedfile kind=failed");
        return false;
    }

    // Reading a linked file anew changes the document, which is an edit.
    if (isReadOnly())
    {
        LOG_ERR("linkedfile source: a read-only view does not read linked files");
        if (!appFile)
            FileUtil::removeFile(path);
        sendTextFrameAndLogError("error: cmd=linkedfile kind=failed");
        return false;
    }

    getLOKitDocument()->setView(_viewId);
    const std::string url = appFile ? std::move(file) : Poco::URI(Poco::Path(path)).toString();
    std::string options;
    if (!source.empty() || !time.empty())
    {
        options = "{\"source\":\"" + JsonUtil::escapeJSONValue(source) +
                  "\",\"sourceModifiedTime\":\"" + JsonUtil::escapeJSONValue(time) + "\"}";
    }
    const int count = getLOKitDocument()->setLinkedFileSource(
        id.c_str(), url.c_str(), options.empty() ? nullptr : options.c_str());
    if (count < 0)
    {
        if (!appFile)
            FileUtil::removeFile(path);
        sendTextFrameAndLogError("error: cmd=linkedfile kind=notlinked");
        return false;
    }
    if (!appFile)
        _docManager->keepLinkedFileCopy(id, path);

    return sendTextFrame("linkedfile: {\"status\":\"registered\",\"id\":\"" +
                         JsonUtil::escapeJSONValue(id) + "\",\"count\":" + std::to_string(count) +
                         '}');
}

bool ChildSession::linkedFileRelink(const StringVector& tokens)
{
    // linkedfile relink id=<path> path=<new path> [time=<time>]: the sections that link to the
    // file with the path id link to it at its new path from now on, read from the copy the
    // server gave for it. All percent-encoded.
    std::string encodedId;
    std::string encodedPath;
    std::string encodedTime;
    std::string id;
    std::string path;
    std::string time;
    bool wellFormed = getTokenString(tokens[2], "id", encodedId) &&
                      getTokenString(tokens[3], "path", encodedPath) &&
                      (tokens.size() == 4 || getTokenString(tokens[4], "time", encodedTime));
    try
    {
        URI::decode(encodedId, id);
        URI::decode(encodedPath, path);
        URI::decode(encodedTime, time);
    }
    catch (const Poco::Exception&)
    {
        wellFormed = false;
    }
    if (!wellFormed || id.empty() || path.empty())
    {
        sendTextFrameAndLogError("error: cmd=linkedfilerelink kind=syntax");
        return false;
    }

    // Linking to another path changes the document, which is an edit.
    const std::string copy = _docManager->linkedFileCopy(id);
    if (isReadOnly() || copy.empty())
    {
        LOG_ERR("linkedfile relink: no copy of [" << id << "] to read, or a read-only view");
        sendTextFrameAndLogError("error: cmd=linkedfilerelink kind=failed id=" + encodedId);
        return false;
    }

    getLOKitDocument()->setView(_viewId);
    const std::string url = Poco::URI(Poco::Path(copy)).toString();
    const std::string options = "{\"relinkTo\":\"" + JsonUtil::escapeJSONValue(path) +
                                "\",\"sourceModifiedTime\":\"" +
                                JsonUtil::escapeJSONValue(time) + "\"}";
    const int count = getLOKitDocument()->setLinkedFileSource(id.c_str(), url.c_str(),
                                                              options.c_str());
    if (count < 0)
    {
        sendTextFrameAndLogError("error: cmd=linkedfilerelink kind=notlinked id=" + encodedId);
        return false;
    }
    _docManager->renameLinkedFileCopy(id, path);

    return sendTextFrame("linkedfile: {\"status\":\"relinked\",\"id\":\"" +
                         JsonUtil::escapeJSONValue(id) + "\",\"path\":\"" +
                         JsonUtil::escapeJSONValue(path) + "\",\"count\":" +
                         std::to_string(count) + '}');
}

bool ChildSession::linkedFileMoved(const StringVector& tokens)
{
    // linkedfile moved files=<JSON>: the files the storage said moved, as the user of this view
    // may see them, in place of the ones it said before. Percent-encoded.
    std::string encodedFiles;
    std::string files;
    bool wellFormed = getTokenString(tokens[2], "files", encodedFiles);
    try
    {
        URI::decode(encodedFiles, files);
    }
    catch (const Poco::Exception&)
    {
        wellFormed = false;
    }
    if (!wellFormed || files.empty())
    {
        sendTextFrameAndLogError("error: cmd=linkedfilemoved kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->setViewOption("movedlinkedfiles", files.c_str());
    return true;
}

bool ChildSession::slideLinkBreak(const StringVector& tokens)
{
    // A break names the unit it takes the link off, by unit= and id=, and may add deep=1 to take
    // every link beneath off as well.
    SlideLinkOptions options;
    const bool wellFormed = readSlideLinkOptions(tokens, 2, options);

    // Every answer of a break names the unit it was asked for, the way an update names its
    // source, so that a reader of these messages tells the answers of one command of the family
    // from those of another.
    const std::string named = options.named();

    std::string unit;
    std::string id;
    if (!wellFormed || options.haveTime || options.haveName || options.haveKeep ||
        options.haveKeepSlides || !decodeSlideLinkUnit(options, unit, id))
    {
        sendTextFrameAndLogError("error: cmd=slidelink kind=syntax" + named);
        return false;
    }

    // Taking the link off a unit changes the document.
    if (isReadOnly())
    {
        LOG_ERR("slidelink break: a read-only view does not change links");
        sendTextFrameAndLogError("error: cmd=slidelink kind=failed" + named);
        return false;
    }

    SigUtil::addActivity(getId(), "slidelink break");

    getLOKitDocument()->setView(_viewId);

    // The document reports its links again when a link comes off, so the fresh list goes out on
    // its own and the reply names the unit alone.
    if (!getLOKitDocument()->breakSlideLink(unit.c_str(), id.c_str(), options.deep))
    {
        sendTextFrameAndLogError("error: cmd=slidelink kind=notlinked" + named);
        return false;
    }

    return sendTextFrame("slidelink: {\"status\":\"broken\",\"unit\":\"" + unit + "\",\"id\":\"" +
                         JsonUtil::escapeJSONValue(id) + "\"}");
}

bool ChildSession::slideLinkKeepSource(const StringVector& tokens)
{
    // Nothing is answered. The document reports its links again when its kept sources change. A
    // source that is kept already, or was not kept, leaves the document as it is.
    const bool add = tokens.equals(1, "addsource");
    std::string encodedSource;
    std::string encodedName;
    if (tokens.size() < 3 || tokens.size() > (add ? 4 : 3) ||
        !getTokenString(tokens[2], "source", encodedSource) ||
        (tokens.size() == 4 && !getTokenString(tokens[3], "name", encodedName)))
    {
        LOG_ERR("slidelink " << tokens[1] << ": bad syntax");
        return false;
    }

    std::string source;
    std::string name;
    try
    {
        URI::decode(encodedSource, source);
        URI::decode(encodedName, name);
    }
    catch (const Poco::Exception& exc)
    {
        LOG_ERR("slidelink " << tokens[1] << ": cannot decode: " << exc.displayText());
        return false;
    }

    // Keeping a source, or keeping it no more, changes the document.
    if (isReadOnly())
    {
        LOG_ERR("slidelink " << tokens[1] << ": a read-only view does not change sources");
        return false;
    }

    SigUtil::addActivity(getId(), "slidelink " + tokens[1]);

    getLOKitDocument()->setView(_viewId);

    const bool changed = add ? getLOKitDocument()->addSlideLinkSource(source.c_str(), name.c_str())
                             : getLOKitDocument()->removeSlideLinkSource(source.c_str());
    LOG_DBG("slidelink " << tokens[1] << (changed ? ": the kept sources changed"
                                                  : ": the kept sources stay as they are"));
    return true;
}

bool ChildSession::extTextInputEvent(const StringVector& tokens)
{
    int id = -1;
    std::string text;
    bool error = false;

    if (tokens.size() < 3)
        error = true;
    else if (!getTokenInteger(tokens[1], "id", id) || id < 0)
        error = true;
    else {
        error = !getTokenString(tokens[2], "text", text);
    }

    if (error)
    {
        sendTextFrameAndLogError("error: cmd=" + tokens[0] + " kind=syntax");
        return false;
    }

    std::string decodedText;
    URI::decode(text, decodedText);

    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->postWindowExtTextInputEvent(id, COKitExtTextInputType::TEXTINPUT, decodedText.c_str());
    getLOKitDocument()->postWindowExtTextInputEvent(id, COKitExtTextInputType::TEXTINPUT_END, decodedText.c_str());

    return true;
}

bool ChildSession::keyEvent(const StringVector& tokens,
                            const LokEventTargetEnum target)
{
    COKitKeyEventType type = COKitKeyEventType::DOWN;
    int charcode = 0;
    int keycode = 0;
    unsigned winId = 0;
    unsigned counter = 1;
    unsigned expectedTokens = 4; // cmdname(key), type, char, key are strictly required
    if (target == LokEventTargetEnum::Window)
    {
        if (tokens.size() <= counter ||
            !getTokenUInt32(tokens[counter++], "id", winId))
        {
            LOG_ERR("Window key event expects a valid id= attribute");
            sendTextFrameAndLogError("error: cmd=" + tokens[0] + " kind=syntax");
            return false;
        }
        else // id= attribute is found
            expectedTokens++;
    }

    // A trailing sequence= token is optional.
    const bool hasSequence = tokens.size() == expectedTokens + 1 &&
                             tokens.startsWith(expectedTokens, "sequence=");
    if ((tokens.size() != expectedTokens && !hasSequence) ||
        !getTokenKeyword(tokens[counter++], "type",
                         {{"input", COKitKeyEventType::DOWN}, {"up", COKitKeyEventType::UP}},
                         type) ||
        !getTokenInteger(tokens[counter++], "char", charcode) ||
        !getTokenInteger(tokens[counter++], "key", keycode))
    {
        sendTextFrameAndLogError("error: cmd=" + tokens[0] + "  kind=syntax");
        return false;
    }

    // Don't close LO window!
    constexpr int KEY_CTRL = 0x2000;
    constexpr int KEY_W = 0x0216;
#if !MOBILEAPP
    constexpr int KEY_INSERT = 0x0505;
#endif
    if (keycode == (KEY_CTRL | KEY_W))
    {
        return true;
    }

    // Ctrl+Tab switching browser tabs,
    // Doesn't insert tabs.
    constexpr int KEY_TAB = 0x0502;
    if (keycode == (KEY_CTRL | KEY_TAB))
    {
        return true;
    }

    getLOKitDocument()->setView(_viewId);
    if (target == LokEventTargetEnum::Document)
    {
#if !MOBILEAPP
        // Check if override mode is disabled.
        if (type == COKitKeyEventType::DOWN && charcode == 0 && keycode == KEY_INSERT &&
            !ConfigUtil::getBool("overwrite_mode.enable", false))
            return true;
#endif
        getLOKitDocument()->postKeyEvent(type, charcode, keycode);
    }
    else if (winId != 0)
        getLOKitDocument()->postWindowKeyEvent(winId, type, charcode, keycode);

    return true;
}

bool ChildSession::gestureEvent(const StringVector& tokens)
{
    bool success = true;

    unsigned int windowID = 0;
    int x = 0;
    int y = 0;
    int offset = 0;
    std::string type;

    if (tokens.size() < 6)
        success = false;

    if (!success ||
        !getTokenUInt32(tokens[1], "id", windowID) ||
        !getTokenString(tokens[2], "type", type) ||
        !getTokenInteger(tokens[3], "x", x) ||
        !getTokenInteger(tokens[4], "y", y) ||
        !getTokenInteger(tokens[5], "offset", offset))
    {
        success = false;
    }

    if (!success)
    {
        sendTextFrameAndLogError("error: cmd=" +  tokens[0] + " kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);

    getLOKitDocument()->postWindowGestureEvent(windowID, type.c_str(), x, y, offset);

    return true;
}

bool ChildSession::mouseEvent(const StringVector& tokens,
                              const LokEventTargetEnum target)
{
    bool success = true;

    // default values for compatibility reasons with older cools
    int buttons = 1; // left button
    int modifier = 0;

    unsigned winId = 0;
    unsigned counter = 1;
    unsigned minTokens = 5; // cmdname(mouse), type, x, y, count are strictly required
    if (target == LokEventTargetEnum::Window)
    {
        if (tokens.size() <= counter ||
            !getTokenUInt32(tokens[counter++], "id", winId))
        {
            LOG_ERR("Window mouse event expects a valid id= attribute");
            success = false;
        }
        else // id= attribute is found
            minTokens++;
    }

    COKitMouseEventType type = COKitMouseEventType::BUTTONDOWN;
    int x = 0;
    int y = 0;
    int count = 0;
    if (tokens.size() < minTokens ||
        !getTokenKeyword(tokens[counter++], "type",
                         {{"buttondown", COKitMouseEventType::BUTTONDOWN},
                          {"buttonup", COKitMouseEventType::BUTTONUP},
                          {"move", COKitMouseEventType::MOVE}},
                         type) ||
        !getTokenInteger(tokens[counter++], "x", x) ||
        !getTokenInteger(tokens[counter++], "y", y) ||
        !getTokenInteger(tokens[counter++], "count", count))
    {
        success = false;
    }

    // compatibility with older cools
    if (success && tokens.size() > counter && !getTokenInteger(tokens[counter++], "buttons", buttons))
        success = false;

    // compatibility with older cools
    if (success && tokens.size() > counter && !getTokenInteger(tokens[counter++], "modifier", modifier))
        success = false;

    if (!success)
    {
        sendTextFrameAndLogError("error: cmd=" +  tokens[0] + " kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);
    switch (target)
    {
    case LokEventTargetEnum::Document:
        getLOKitDocument()->postMouseEvent(type, x, y, count, buttons, modifier);
        break;
    case LokEventTargetEnum::Window:
        getLOKitDocument()->postWindowMouseEvent(winId, type, x, y, count, buttons, modifier);
        break;
    default:
        assert(false && "Unsupported mouse target type");
    }

    return true;
}

bool ChildSession::dialogEvent(const StringVector& tokens)
{
    if (tokens.size() <= 2)
    {
        sendTextFrameAndLogError("error: cmd=dialogevent kind=syntax");
        return false;
    }

    unsigned long long int lokWindowId = 0;

    try
    {
        lokWindowId = std::stoull(tokens[1]);
    }
    catch (const std::exception&)
    {
        sendTextFrameAndLogError("error: cmd=dialogevent kind=syntax");
        return false;
    }

    if (_isDocLoaded)
    {
        getLOKitDocument()->setView(_viewId);
        getLOKitDocument()->sendDialogEvent(lokWindowId,
                                            tokens.substrFromToken(2).c_str());
    }
    else
    {
        getLOKit()->sendDialogEvent(lokWindowId, tokens.substrFromToken(2).c_str());
    }

    return true;
}

bool ChildSession::formFieldEvent(const char* buffer, std::size_t length, const StringVector& /*tokens*/)
{
    std::string firstLine = getFirstLine(std::string_view(buffer, length));
    std::string arguments = firstLine.substr(std::string_view("formfieldevent ").size());

    if (arguments.empty())
    {
        sendTextFrameAndLogError("error: cmd=formfieldevent kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->sendFormFieldEvent(arguments.c_str());

    return true;
}

bool ChildSession::contentControlEvent(const StringVector& tokens)
{
    std::string type;
    if (tokens.size() != 3 || !getTokenString(tokens[1], "type", type))
    {
        sendTextFrameAndLogError("error: cmd=contentcontrolevent kind=syntax");
        return false;
    }
    std::string arguments = R"({"type":")" + JsonUtil::escapeJSONValue(type) + "\",";

    if (type == "picture")
    {
        std::string name;
        if (getTokenString(tokens[2], "name", name))
        {
            std::string jailDoc = getJailDocRoot();
            std::string url = "file://" + jailDoc + "insertfile/" + name;
            if (!isFileUrlDirectlyIn(url, jailDoc + "insertfile/"))
            {
                sendTextFrameAndLogError("error: cmd=contentcontrolevent kind=syntax");
                return false;
            }
            arguments += R"("changed":")" + JsonUtil::escapeJSONValue(url) + "\"}";
        }
    }
    else if (type == "pictureurl")
    {
        std::string name;
        if (getTokenString(tokens[2], "name", name))
        {
            std::string url;
            try
            {
                URI::decode(name, url);
                if (isHttpUrl(url))
                    arguments = R"({"type":"picture","changed":")" +
                                JsonUtil::escapeJSONValue(url) + "\"}";
            }
            catch (const Poco::SyntaxException&)
            {
                // arguments stays open, so the message is refused below.
            }
        }
    }
    else if (type == "date" || type == "drop-down")
    {
        std::string data;
        if (getTokenString(tokens[2], "selected", data))
            arguments += R"("selected":")" + JsonUtil::escapeJSONValue(data) + "\"}";
    }

    // Each form above closes the object, so an open one is a message of another form.
    if (!arguments.ends_with('}'))
    {
        sendTextFrameAndLogError("error: cmd=contentcontrolevent kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->sendContentControlEvent(arguments.c_str());

    return true;
}

bool ChildSession::filePickerResult(const StringVector& tokens)
{
    // filepickerresult id=<n> [name=<name>]: the URL-encoded name of the file the browser
    // uploaded for the pick with request id <n>, or no name when the user cancelled.
    int id = 0;
    std::string name;
    const bool wellFormed = (tokens.size() == 2 || tokens.size() == 3) &&
                            getTokenInteger(tokens[1], "id", id) && id >= 0 &&
                            (tokens.size() == 2 || getTokenString(tokens[2], "name", name));
    // The file is picked out of the insertfile directory by name, so a name is a plain file
    // name: no path separator and not a directory reference.
    if (!wellFormed || (!name.empty() && !Util::isPlainFileName(name)))
    {
        sendTextFrameAndLogError("error: cmd=filepickerresult kind=syntax");
        return false;
    }

    bool answered = true;
    std::string url;
    if (!name.empty())
    {
        std::string uploadName;
        try
        {
            URI::decode(name, uploadName);
        }
        catch (const Poco::SyntaxException&)
        {
            // uploadName stays empty and fails the shape check.
        }

        const std::string fileName = pickedFileName(uploadName);
        if (fileName.empty())
        {
            answered = false;
            sendTextFrameAndLogError("error: cmd=filepickerresult kind=syntax");
        }
        else
        {
            const std::string uploaded = getJailDocRoot() + "insertfile/" + uploadName;
            const std::string directory = FileUtil::createRandomTmpDir();
            // The temp root comes back when the directory could not be made.
            if (directory == FileUtil::getSysTempDirectoryPath())
                answered = false;
            else
            {
                const std::string path = directory + '/' + fileName;
                if (std::rename(uploaded.c_str(), path.c_str()) == 0)
                    url = Poco::URI(Poco::Path(path)).toString();
                else
                {
                    answered = false;
                    LOG_WRN_SYS("Failed to move the picked file [" << uploadName << "] to ["
                                                                   << path << ']');
                }
            }

            if (!answered)
                sendTextFrameAndLogError("error: cmd=filepickerresult kind=failure");
        }
    }

    _docManager->completeFilePick(static_cast<unsigned>(id), _viewId, url);
    return answered;
}

bool ChildSession::linkPickerResult(const StringVector& tokens)
{
    // linkpickerresult id=<n> [path=<path> file=<name>]: the URL-encoded path of the picked file
    // relative to the document, and the name of its copy the server staged, or neither when
    // there is no file.
    int id = 0;
    std::string encodedPath;
    std::string encodedFile;
    const bool wellFormed = (tokens.size() == 2 || tokens.size() == 4) &&
                            getTokenInteger(tokens[1], "id", id) && id >= 0 &&
                            (tokens.size() == 2 || (getTokenString(tokens[2], "path", encodedPath) &&
                                                    getTokenString(tokens[3], "file", encodedFile)));
    std::string relativePath;
    std::string file;
    if (wellFormed && tokens.size() == 4)
    {
        try
        {
            URI::decode(encodedPath, relativePath);
            URI::decode(encodedFile, file);
        }
        catch (const Poco::Exception&)
        {
            // The strings stay empty and fail the check below.
        }
    }
    // The copy is picked out of the staging area by name.
    if (!wellFormed ||
        (tokens.size() == 4 && (relativePath.empty() || !Util::isPlainFileName(file))))
    {
        sendTextFrameAndLogError("error: cmd=linkpickerresult kind=syntax");
        return false;
    }

    // The copy of the picked file is kept as the one the engine reads when the pick takes it, and
    // goes otherwise.
    std::string path;
    std::string readUrl;
    if (!file.empty())
    {
        path = getJailDocRoot() + "insertfile/" + file;
        if (!FileUtil::Stat(path).exists())
        {
            LOG_ERR("linkpickerresult: no file staged as [" << file << ']');
            path.clear();
        }
        else if (!isReadOnly())
            readUrl = Poco::URI(Poco::Path(path)).toString();
    }

    const bool taken = _docManager->completeLinkPick(
        static_cast<unsigned>(id), _viewId, readUrl.empty() ? std::string() : relativePath, readUrl);
    if (!path.empty())
    {
        if (taken && !readUrl.empty())
            _docManager->keepLinkedFileCopy(relativePath, path);
        else
            FileUtil::removeFile(path);
    }
    return true;
}

bool ChildSession::renderSearchResult(const char* buffer, std::size_t length, const StringVector& /*tokens*/)
{
    std::string content(buffer, length);
    std::string command("rendersearchresult ");
    std::string arguments = content.substr(command.size());

    if (arguments.empty())
    {
        sendTextFrameAndLogError("error: cmd=rendersearchresult kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);

    const auto tileMode = getLOKitDocument()->getTileMode();

    const COKitBitmap aResult = getLOKitDocument()->renderSearchResult(arguments.c_str());

    if (!aResult.aPixels.empty())
    {
        std::vector<char> output;
        output.reserve(aResult.aPixels.size() * 3 / 4); // reserve 75% of original size

        if (Png::encodeBufferToPNG(aResult.aPixels.data(), aResult.nWidth, aResult.nHeight, output,
                                   tileMode))
        {
            static constexpr std::string_view header = "rendersearchresult:\n";
            const size_t responseSize = header.size() + output.size();
            std::vector<char> response(responseSize);
            std::copy(header.begin(), header.end(), response.begin());
            std::copy(output.begin(), output.end(), response.begin() + header.size());
            sendBinaryFrame(response.data(), response.size());
        }
        else
        {
            sendTextFrameAndLogError("error: cmd=rendersearchresult kind=failure");
        }
    }
    else
    {
        sendTextFrameAndLogError("error: cmd=rendersearchresult kind=failure");
    }

    return true;
}


bool ChildSession::completeFunction(const StringVector& tokens)
{
    std::string functionName;

    if (tokens.size() != 2 ||
        !getTokenString(tokens[1], "name", functionName) ||
        functionName.empty())
    {
        sendTextFrameAndLogError("error: cmd=completefunction kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);

    getLOKitDocument()->completeFunction(functionName.c_str());
    return true;
}

bool ChildSession::addSignatureArguments(Object::Ptr& argumentsObj)
{
    // See if user private info has a signing key/cert: if so, add those to the arguments.
    const std::string& userPrivateInfo = getUserPrivateInfo();
    if (userPrivateInfo.empty())
    {
        return false;
    }

    Object::Ptr userPrivateInfoObj;
    Parser parser;
    Poco::Dynamic::Var var = parser.parse(userPrivateInfo);
    try
    {
        userPrivateInfoObj = var.extract<Object::Ptr>();
    }
    catch (const Poco::BadCastException& exception)
    {
        LOG_DBG("user private data is not a dictionary: " << exception.what());
    }
    if (!userPrivateInfoObj)
    {
        return false;
    }

    std::string signatureCert;
    JsonUtil::findJSONValue(userPrivateInfoObj, "SignatureCert", signatureCert);
    if (signatureCert.empty())
    {
        return false;
    }

    std::string signatureKey;
    JsonUtil::findJSONValue(userPrivateInfoObj, "SignatureKey", signatureKey);
    if (signatureKey.empty())
    {
        return false;
    }

    argumentsObj->set("SignatureCert", JsonUtil::makePropertyValue("string", signatureCert));
    argumentsObj->set("SignatureKey", JsonUtil::makePropertyValue("string", signatureKey));
    return true;
}

bool ChildSession::unoSignatureCommand(const std::string_view commandName)
{
    // See if user private info has a signing key/cert: if so, annotate the UNO command with those
    // parameters before sending.
    Object::Ptr argumentsObj = new Object();
    if (!addSignatureArguments(argumentsObj))
    {
        return false;
    }

    std::ostringstream oss;
    oss << "uno ";
    oss << commandName;
    oss << " ";
    argumentsObj->stringify(oss);
    std::string str = oss.str();
    StringVector tokens = StringVector::tokenize(str.data(), str.size());
    return unoCommand(tokens);
}

bool ChildSession::unoCommand(const StringVector& tokens)
{
    if (tokens.size() <= 1)
    {
        sendTextFrameAndLogError("error: cmd=uno kind=syntax");
        return false;
    }

    // The caret is placed through the 'textcursor' message only.
    if (COOLProtocol::splitCommand(tokens[1]).name == ".uno:SetTextCursor")
    {
        sendTextFrameAndLogError("error: cmd=uno kind=syntax");
        return false;
    }

    // A video gets its preview image through the 'videoposter' message only. The engine finds
    // the command by its name in any letter case.
    if (Util::iequal(COOLProtocol::getUnoCommandName(tokens[1]), "SetVideoPoster"))
    {
        sendTextFrameAndLogError("error: cmd=uno kind=syntax");
        return false;
    }

    SigUtil::addActivity(getId(), formatUnoCommandInfo(tokens[1]));

    // we need to get COKitCallbackType::UNO_COMMAND_RESULT callback when saving
    const bool notify = (tokens.equals(1, ".uno:Save") ||
                          tokens.equals(1, ".uno:Undo") ||
                          tokens.equals(1, ".uno:Redo") ||
                          // A view that draws from objects takes deleted objects away at once,
                          // and needs to know where the engine refused to delete them.
                          tokens.equals(1, ".uno:Delete") ||
                          tokens.equals(1, ".uno:Cut") ||
                          tokens.equals(1, ".uno:Copy") ||
                          tokens.equals(1, ".uno:CopySlide") ||
                          tokens.equals(1, ".uno:OpenHyperlink") ||
                          tokens.startsWith(1, "vnd.sun.star.script:") ||
                          tokens.equals(1, ".uno:Paste") ||
                          tokens.equals(1, ".uno:PasteSpecial") ||
                          // Carries the dictionary name as a query after the command.
                          tokens.startsWith(1, ".uno:AddToWordbook") ||
                          // Both answer with how long the calculation took.
                          tokens.equals(1, ".uno:CalculateSheet") ||
                          tokens.equals(1, ".uno:CalculateHard"));

    const std::string saveArgs = tokens.substrFromToken(2);
    LOG_TRC("uno command " << tokens[1] << " " << saveArgs << " notify: " << notify);

    // check that internal UNO commands don't make it to the core
    assert (!tokens.equals(1, ".uno:AutoSave"));

    getLOKitDocument()->setView(_viewId);

    if (tokens.equals(1, ".uno:Copy") || tokens.equals(1, ".uno:CopyHyperlinkLocation")
        || tokens.equals(1, ".uno:Cut") || tokens.equals(1, ".uno:CopySlide"))
        _copyToClipboard = true;

    if (tokens.size() == 2 && tokens.equals(1, ".uno:fakeDiskFull") && Util::isDebugEnabled())
    {
        _docManager->alertAllUsers("internal", "diskfull");
        return true;
    }

    // Sets the modified state with the arguments of .uno:Modified.
    if (tokens.equals(1, ".uno:fakeModified") && Util::isDebugEnabled())
    {
        getLOKitDocument()->postUnoCommand(".uno:Modified", saveArgs.c_str(), notify);
        return true;
    }

    // The engine links a pasted file list in Writer; the in-process apps
    // embed its pictures and media files instead.
    if (Util::isMobileApp() && tokens.equals(1, ".uno:Paste") && pasteFileList())
        return true;

    getLOKitDocument()->postUnoCommand(tokens[1].c_str(), saveArgs.c_str(), notify);
    return true;
}

bool ChildSession::editWithPassword(const StringVector& tokens)
{
    if (isReadOnly() || !_docManager->hasPasswordToModify())
    {
        sendTextFrameAndLogError("error: cmd=editwithpassword kind=notallowed");
        return false;
    }

    std::string password;
    if (tokens.size() < 2 || !getTokenString(tokens[1], "password", password) || password.empty())
    {
        sendTextFrameAndLogError("error: cmd=editwithpassword kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);

    // Check the provided password against the one stored in the document.
    const std::string verifyCommand = ".uno:VerifyPasswordToModify?password=" + password;
    const std::string verifyResult(getLOKitDocument()->getCommandValues(verifyCommand.c_str()));
    if (verifyResult.find("true") == std::string::npos)
    {
        sendTextFrameAndLogError("error: cmd=editwithpassword kind=wrongpassword");
        return false;
    }

    // The password is right. Only this view becomes editable.
    _isDocPasswordToModifyEntered = true;
    getLOKitDocument()->setViewReadOnly(_viewId, false);

    const std::string stillLocked(
        getLOKitDocument()->getCommandValues(".uno:HasPasswordToModify"));
    if (stillLocked.find("true") != std::string::npos)
    {
        _docManager->setDocPasswordToModify(Uri::decode(password));
        getLOKitDocument()->postUnoCommand(".uno:EditDoc?Editable:bool=true", "", true);

        const std::string lockedAfterReopen(
            getLOKitDocument()->getCommandValues(".uno:HasPasswordToModify"));
        if (lockedAfterReopen.find("true") != std::string::npos)
        {
            // The reopen did not go through, so this view stays read-only.
            _isDocPasswordToModifyEntered = false;
            getLOKitDocument()->setViewReadOnly(_viewId, true);
            sendTextFrameAndLogError("error: cmd=editwithpassword kind=failed");
            return false;
        }
    }

    return sendTextFrame("editwithpassword: success");
}

bool ChildSession::selectText(const StringVector& tokens,
                              const LokEventTargetEnum target)
{
    std::string swap;
    unsigned winId = 0;
    COKitSetTextSelectionType type = COKitSetTextSelectionType::START;
    int x = 0, y = 0;
    if (target == LokEventTargetEnum::Window)
    {
        if (tokens.size() != 5 ||
            !getTokenUInt32(tokens[1], "id", winId) ||
            !getTokenString(tokens[2], "swap", swap) ||
            (swap != "true" && swap != "false") ||
            !getTokenInteger(tokens[3], "x", x) ||
            !getTokenInteger(tokens[4], "y", y))
        {
            LOG_ERR("error: cmd=windowselecttext kind=syntax");
            return false;
        }
    }
    else if (target == LokEventTargetEnum::Document)
    {
        if (tokens.size() != 4 ||
            !getTokenKeyword(tokens[1], "type",
                             {{"start", COKitSetTextSelectionType::START},
                              {"end", COKitSetTextSelectionType::END},
                              {"reset", COKitSetTextSelectionType::RESET}},
                             type) ||
            !getTokenInteger(tokens[2], "x", x) ||
            !getTokenInteger(tokens[3], "y", y))
        {
            sendTextFrameAndLogError("error: cmd=selecttext kind=syntax");
            return false;
        }
    }

    getLOKitDocument()->setView(_viewId);

    switch (target)
    {
    case LokEventTargetEnum::Document:
        getLOKitDocument()->setTextSelection(type, x, y);
        break;
    case LokEventTargetEnum::Window:
        getLOKitDocument()->setWindowTextSelection(winId, swap == "true", x, y);
        break;
    default:
        assert(false && "Unsupported select text target type");
    }

    return true;
}

// FIXME: remove SpookyHash et. al.

namespace {
inline
uint64_t hashSubBuffer(unsigned char* pixmap, size_t startX, size_t startY,
                       long width, long height, int bufferWidth, int bufferHeight)
{
    if (bufferWidth < width || bufferHeight < height)
        return 0; // magic invalid hash.

    // assume a consistent mode - RGBA vs. BGRA for process
    SpookyHash hash;
    hash.Init(1073741789, 1073741789); // Seeds can be anything.
    for (long y = 0; y < height; ++y)
    {
        const size_t position = ((startY + y) * bufferWidth * 4) + (startX * 4);
        hash.Update(pixmap + position, width * 4);
    }

    uint64_t hash1;
    uint64_t hash2;
    hash.Final(&hash1, &hash2);
    return hash1;
}
}

bool ChildSession::renderNextSlideLayer(SlideCompressor& scomp, const unsigned width,
                                        const unsigned height, double devicePixelRatio, bool& done,
                                        const std::string& cacheKey, bool isCompressed = false)
{
    // FIXME: we need a multi-user / view cache somewhere here (?)
    auto pixmap = std::make_shared<std::vector<unsigned char>>(static_cast<size_t>(4) * width * height);
    const COKitSlideLayer layer
        = getLOKitDocument()->renderNextSlideLayer(*pixmap, devicePixelRatio);
    done = layer.bIsDone;
    const bool isBitmapLayer = layer.bIsBitmapLayer;
    devicePixelRatio = layer.fScale;
    std::string jsonMsg = layer.aJsonMessage;

    if (jsonMsg.empty())
        return true;

    const auto tileMode = getLOKitDocument()->getTileMode();
    scomp.pushWork(
        [=, this, pixmap = std::move(pixmap),
         jsonMsg = std::move(jsonMsg)](std::vector<char>& output)
        {
            std::string json = jsonMsg;
            Poco::JSON::Parser parser;
            Poco::JSON::Object::Ptr root = parser.parse(json).extract<Poco::JSON::Object::Ptr>();
            root->set("cacheKey", cacheKey);
            root->set("isCompressed", isCompressed);

            json = JsonUtil::jsonToString(root);

            if (!isBitmapLayer)
            {
                std::string response = "slidelayer: " + json;
                Util::vectorAppend(output, response);
                return;
            }

            if (watermark())
            {
                const int watermarkWidth = width / 4;
                const int watermarkHeight = height / 3;
                const int stampsByX = 4;
                const int stampsByY = 3;
                for (int i = 0; i < stampsByX; ++i)
                {
                    int offsetX = i * watermarkWidth;
                    for (int j = 0; j < stampsByY; ++j)
                    {
                        int offsetY = j * watermarkHeight;
                        // presumed thread-safe
                        watermark()->blending(pixmap->data(), offsetX, offsetY,
                                              width, height, watermarkWidth, watermarkHeight,
                                              tileMode, /*isSlideShowLayer*/ true);
                    }
                }
            }

            uint64_t pixmapHash = hashSubBuffer(pixmap->data(), 0, 0, width, height, width, height) + getViewId();
            if (size_t start = json.find("%IMAGECHECKSUM%"); start != std::string::npos)
                json.replace(start, 15, std::to_string(pixmapHash));

            // Use ZSTD to compress the slide layer
            if (size_t start = json.find("%IMAGETYPE%"); start != std::string::npos)
                json.replace(start, 11, "zstd");

            root = parser.parse(json).extract<Poco::JSON::Object::Ptr>();
            root->set("width", width);
            root->set("height", height);
            json = JsonUtil::jsonToString(root);

            std::string response = "zstdslidelayer: " + json;

            response += "\n";

            size_t compressed_max_size = ZSTD_COMPRESSBOUND(pixmap->size());
            size_t max_required_size = response.size() + compressed_max_size;
            output.resize(max_required_size);
            std::memcpy(output.data(), response.data(), response.size());

            // The layer goes out as RGBA with straight alpha, in either tile mode. The functions
            // only need the row size, and the pixmap is one flat array, so it passes as one row.
            png_row_info rowInfo;
            rowInfo.rowbytes = pixmap->size();
            if (tileMode == COKitTileMode::BGRA)
                Png::unpremultiply_bgra_data(nullptr, &rowInfo, pixmap->data());
            else
                Png::unpremultiply_rgba_data(nullptr, &rowInfo, pixmap->data());
            size_t compSize = ZSTD_compress(&output[response.size()], compressed_max_size,
                                            pixmap->data(), pixmap->size(), -3);

            if (ZSTD_isError(compSize))
            {
                output.resize(0);
                LOG_ERR("Failed to compress slidelayer of size " << pixmap->size() << " with "
                                                                << ZSTD_getErrorName(compSize));
                return;
            }
            output.resize(response.size() + compSize);

            LOG_TRC("Compressed slidelayer of size " << pixmap->size() << " to size " << compSize);
        });
    return true;
}

bool ChildSession::renderToPng(int width, int height, int xTwips, int yTwips, int widthTwips,
                               int heightTwips, const std::string& partId, bool preview,
                               std::vector<char>& png)
{
    std::vector<unsigned char> pixels(static_cast<std::size_t>(width) * height * 4);
    if (partId.empty())
        getLOKitDocument()->paintTile(pixels, width, height, xTwips, yTwips, widthTwips,
                                      heightTwips);
    else
        getLOKitDocument()->paintPartTile(pixels, partId.c_str(), /*mode=*/0, width, height, xTwips,
                                          yTwips, widthTwips, heightTwips, preview);

    return Png::encodeBufferToPNG(pixels.data(), width, height, png,
                                  getLOKitDocument()->getTileMode());
}

void ChildSession::renderThumbnails(const std::string& basePath)
{
    // The thumbnails of an earlier save go first. From here on, an image under one of these
    // names is of the document as it is now.
    for (const auto& [boxWidth, boxHeight] : _thumbnailSizes)
        FileUtil::removeFile(Thumbnail::filePath(basePath, boxWidth, boxHeight));

    if (_thumbnailSizes.empty())
        return;

    if (_docManager->isDocPasswordProtected())
    {
        LOG_DBG("No thumbnails of [" << anonymizeUrl(basePath)
                                     << "]: the document is password protected");
        return;
    }

    if (!getWatermarkText().empty())
    {
        LOG_DBG("No thumbnails of [" << anonymizeUrl(basePath) << "]: the session has a watermark");
        return;
    }

    try
    {
        getLOKitDocument()->setView(_viewId);

        // The page to paint: its size in twips, where it starts and the part it is on. A
        // spreadsheet has no page to fit in the box, so the box is filled from the top left
        // corner of the first sheet at 100% zoom instead.
        int x = 0;
        int y = 0;
        int64_t pageWidth = 0;
        int64_t pageHeight = 0;
        std::string partId;
        bool preview = false;
        bool fillBox = false;
        switch (getLOKitDocument()->getDocumentType())
        {
            case COKitDocumentType::TEXT:
            {
                // The page rectangles are "x, y, w, h; x, y, w, h; ..." in document order.
                const std::string rectangles = getLOKitDocument()->getWriterPageRectangles();
                const StringVector sides =
                    StringVector::tokenize(rectangles.substr(0, rectangles.find(';')), ',');
                int width = 0;
                int height = 0;
                if (sides.size() != 4 || !COOLProtocol::stringToInteger(sides[0], x) ||
                    !COOLProtocol::stringToInteger(sides[1], y) ||
                    !COOLProtocol::stringToInteger(sides[2], width) ||
                    !COOLProtocol::stringToInteger(sides[3], height))
                {
                    LOG_ERR("No thumbnails of [" << anonymizeUrl(basePath)
                                                 << "]: cannot read the page rectangles ["
                                                 << rectangles << ']');
                    return;
                }

                pageWidth = width;
                pageHeight = height;
                break;
            }
            case COKitDocumentType::PRESENTATION:
            case COKitDocumentType::DRAWING:
            {
                // The document size is that of the page the view shows. In the slides and the
                // slide masters, modes 0 and 1, that is the size of the slide that is painted.
                // The notes and handout pages of the other modes have a size of their own.
                const int mode = getLOKitDocument()->getEditMode();
                if (mode > 1)
                {
                    LOG_DBG("No thumbnails of [" << anonymizeUrl(basePath)
                                                 << "]: the view shows the notes or handout "
                                                    "pages, edit mode "
                                                 << mode);
                    return;
                }

                // Every slide or page has the size of the document, so the first one is painted
                // as a preview, which hides the editing grid.
                const COKitSize size = getLOKitDocument()->getDocumentSize();
                pageWidth = size.nWidth;
                pageHeight = size.nHeight;
                partId = getLOKitDocument()->getPartId(0, 0);
                preview = true;
                break;
            }
            case COKitDocumentType::SPREADSHEET:
                partId = getLOKitDocument()->getPartId(0, 0);
                fillBox = true;
                break;
            default:
                LOG_DBG("No thumbnails of [" << anonymizeUrl(basePath)
                                             << "]: the document type has no page to paint");
                return;
        }

        for (const auto& [boxWidth, boxHeight] : _thumbnailSizes)
        {
            // At 100% zoom a pixel is 15 twips, so a filled box paints that many twips per side.
            constexpr int TwipsPerPixel = 15;
            std::pair<int, int> size(boxWidth, boxHeight);
            int widthTwips = boxWidth * TwipsPerPixel;
            int heightTwips = boxHeight * TwipsPerPixel;
            if (!fillBox)
            {
                size = LOKitHelper::fitPageInBox(boxWidth, boxHeight, pageWidth, pageHeight);
                widthTwips = static_cast<int>(pageWidth);
                heightTwips = static_cast<int>(pageHeight);
            }

            std::vector<char> png;
            if (!renderToPng(size.first, size.second, x, y, widthTwips, heightTwips, partId,
                             preview, png))
            {
                LOG_ERR("Failed to encode the " << boxWidth << 'x' << boxHeight << " thumbnail of ["
                                                << anonymizeUrl(basePath) << ']');
                continue;
            }

            // The file is written under a temporary name and renamed into place, so under its
            // own name it is either whole or absent.
            const std::string path = Thumbnail::filePath(basePath, boxWidth, boxHeight);
            const std::string temporaryPath = path + Util::rng::getFilename(12);
            if (writeFileToJail(temporaryPath, png.data(), png.size()).empty())
            {
                FileUtil::removeFile(temporaryPath);
                continue;
            }

            if (rename(temporaryPath.c_str(), path.c_str()) != 0)
            {
                LOG_SYS("Failed to rename [" << temporaryPath << "] to [" << path << ']');
                FileUtil::removeFile(temporaryPath);
                continue;
            }

            LOG_DBG("Wrote the " << size.first << 'x' << size.second << " pixel thumbnail ["
                                 << anonymizeUrl(path) << ']');
        }
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Failed to render the thumbnails of [" << anonymizeUrl(basePath)
                                                       << "]: " << exc.what());
    }
}

bool ChildSession::renderSlide(const StringVector& tokens)
{
    // A view that asked for a slide waits for the rendering to report that it ended, so every
    // way out of this function reports it, and names the rendering that ended.
    const auto sendRenderingFailed = [this, &tokens]()
    {
        std::ostringstream msg;
        msg << "sliderenderingcomplete: " R"({"status": "fail")";
        if (EnableExperimental)
            msg << R"(, "cacheKey": ")" << tokens.substrFromToken(1) << '"';
        msg << '}';
        sendTextFrame(msg.str());
    };

    if (tokens.size() < 5)
    {
        sendTextFrameAndLogError("error: cmd=getslide kind=syntax");
        sendRenderingFailed();
        return false;
    }

    std::string hash;
    (void)getTokenString(tokens[1], "hash", hash);

    // The message names the slide by its part identifier; the slideshow
    // renderer takes the index the page holds now.
    int part = -1;
    std::string partString;
    if (getTokenString(tokens[2], "part", partString) && !partString.empty())
        part = getLOKitDocument()->getPartIndex(partString.c_str(), 0);

    unsigned suggestedWidth = 0;
    std::string widthString;
    if (getTokenString(tokens[3], "width", widthString))
        suggestedWidth = NumUtil::stoi(widthString);

    unsigned suggestedHeight = 0;
    std::string heightString;
    if (getTokenString(tokens[4], "height", heightString))
        suggestedHeight = NumUtil::stoi(heightString);

    if (hash.empty() || part < 0 || suggestedWidth == 0 || suggestedHeight == 0)
    {
        sendTextFrameAndLogError("error: cmd=getslide kind=syntax");
        sendRenderingFailed();
        return false;
    }

    bool renderBackground = true;
    std::string renderBackgroundString;
    if (tokens.size() > 5 && getTokenString(tokens[5], "renderBackground", renderBackgroundString))
        renderBackground = NumUtil::stoi(renderBackgroundString) > 0;

    bool renderMasterPage = true;
    std::string renderMasterPageString;
    if (tokens.size() > 6 && getTokenString(tokens[6], "renderMasterPage", renderMasterPageString))
        renderMasterPage = NumUtil::stoi(renderMasterPageString) > 0;

    double devicePixelRatio = 1.0;
    std::string devicePixelRatioString;
    if (tokens.size() > 7 && getTokenString(tokens[7], "devicePixelRatio", devicePixelRatioString))
        devicePixelRatio = std::stod(devicePixelRatioString);

    bool compressedLayers = false;
    std::string compressedLayersString;
    if (tokens.size() > 8 && getTokenString(tokens[8], "compressedLayers", compressedLayersString))
        compressedLayers = NumUtil::stoi(compressedLayersString) > 0;

    const std::optional<COKitPixelSize> oBufferSize = getLOKitDocument()->createSlideRenderer(
        hash.c_str(), part, COKitPixelSize{ suggestedWidth, suggestedHeight },
        renderBackground, renderMasterPage);
    if (!oBufferSize) {
        sendRenderingFailed();
        return false;
    }

    const unsigned bufferWidth = oBufferSize->nWidth;
    const unsigned bufferHeight = oBufferSize->nHeight;
    assert(bufferWidth <= suggestedWidth);
    assert(bufferHeight <= suggestedHeight);

    bool done = false;
    // The renderer was made, so nothing has failed yet. The loop below sets this.
    bool success = true;
    SlideCompressor scomp(_docManager->getSyncPool());
    while (!done)
    {
        success = renderNextSlideLayer(scomp, bufferWidth, bufferHeight, devicePixelRatio, done,
                                       tokens.substrFromToken(1), compressedLayers);
        if (!success)
            break;
    }

    scomp.compress([this](const std::vector<char>& output) {
        size_t pos = Util::findInVector(output, "\n");
        LOG_TRC("Sending response (" << output.size() << " bytes) for: " <<
                std::string(output.data(), pos == std::string::npos ? output.size() : pos - 1));
        sendBinaryFrame(output.data(), output.size());
    });

    getLOKitDocument()->postSlideshowCleanup();

    std::ostringstream msg;
    msg << "sliderenderingcomplete: " R"({"status": ")" << (success ? "success" : "fail");
    if (EnableExperimental)
    {
        msg << R"(", "slidehash": ")" << hash << R"(", "compressedLayers": )"
            << (compressedLayers ? "true" : "false") << R"(, "cacheKey": ")"
            << tokens.substrFromToken(1);
    }

    msg << "\"}";
    sendTextFrame(msg.str());

    return success;
}

bool ChildSession::getWindowId(const StringVector& tokens, unsigned& winId)
{
    winId = 0;
    if (tokens.size() <= 1)
        return true;

    const auto [parsed, success] = NumUtil::u32FromString(tokens[1]);
    if (!success)
    {
        LOG_WRN("Invalid window id in: " << tokens[0] << ' ' << tokens[1]);
        sendTextFrameAndLogError("error: cmd=" + tokens[0] + " kind=syntax");
        return false;
    }

    winId = parsed;
    return true;
}

bool ChildSession::renderWindow(const StringVector& tokens)
{
    unsigned winId;
    if (!getWindowId(tokens, winId))
        return false;

    int startX = 0, startY = 0;
    int bufferWidth = 800, bufferHeight = 600;
    double dpiScale = 1.0;
    std::string paintRectangle;
    if (tokens.size() > 2 && getTokenString(tokens[2], "rectangle", paintRectangle)
        && paintRectangle != "undefined")
    {
        const StringVector rectParts
            = StringVector::tokenize(paintRectangle.c_str(), paintRectangle.length(), ',');
        if (rectParts.size() == 4)
        {
            startX = std::atoi(rectParts[0].c_str());
            startY = std::atoi(rectParts[1].c_str());
            bufferWidth = std::atoi(rectParts[2].c_str());
            bufferHeight = std::atoi(rectParts[3].c_str());
        }
    }
    else
        LOG_WRN("windowpaint command doesn't specify a rectangle= attribute.");

    std::string dpiScaleString;
    if (tokens.size() > 3 && getTokenString(tokens[3], "dpiscale", dpiScaleString))
    {
        dpiScale = std::stod(dpiScaleString);
        if (dpiScale < 0.001)
            dpiScale = 1.0;
    }

    constexpr int maxDimension = 4096;
    if (bufferWidth <= 0 || bufferHeight <= 0 || bufferWidth > maxDimension || bufferHeight > maxDimension)
    {
        LOG_WRN("paintwindow: rejecting invalid dimensions " << bufferWidth << 'x' << bufferHeight);
        return true;
    }

    const size_t pixmapDataSize = static_cast<size_t>(4) * bufferWidth * bufferHeight;
    std::vector<unsigned char> pixmap(pixmapDataSize);
    const int width = bufferWidth;
    const int height = bufferHeight;
    const auto start = std::chrono::steady_clock::now();
    getLOKitDocument()->paintWindowForView(winId, pixmap, startX, startY, width, height,
                                           dpiScale, _viewId);
    const double area = width * height;

    const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start);
    const double elapsedMics = elapsedMs.count() * 1000.; // Need MPixels/second, use Pixels/mics.
    LOG_TRC("paintWindow for " << winId << " returned " << width << 'X' << height << "@(" << startX
                               << ',' << startY << ',' << " with dpi scale: " << dpiScale
                               << " and rendered in " << elapsedMs << " (" << (elapsedMics ? area / elapsedMics : 0)
                               << " MP/s).");

    uint64_t pixmapHash = hashSubBuffer(pixmap.data(), 0, 0, width, height, bufferWidth, bufferHeight) + getViewId();

    auto found = std::find(_pixmapCache.begin(), _pixmapCache.end(), pixmapHash);

    assert(_pixmapCache.size() <= LOKitHelper::tunnelledDialogImageCacheSize);

    // If not found in cache, we need to encode to PNG and send to client

    // To artificially induce intentional cache inconsistency between server and client, to be able
    // to test error handling, you can do something like:
    // const bool doPng = (found == _pixmapCache.end() || (time(NULL) % 10 == 0)) && ((time(NULL) % 10) < 8);

    const bool doPng = (found == _pixmapCache.end());

    LOG_DBG("Pixmap hash: " << pixmapHash << (doPng ? " NOT in cache, doing PNG" : " in cache, not encoding to PNG") << ", cache size now:" << _pixmapCache.size());

    // If it is already the first in the cache, no need to do anything. Otherwise, if in cache, move
    // to beginning. If not in cache, add it as first. Keep cache size limited.
    if (_pixmapCache.size() > 0)
    {
        if (found != _pixmapCache.begin())
        {
            if (found != _pixmapCache.end())
            {
                LOG_DBG("Erasing found entry");
                _pixmapCache.erase(found);
            }
            else if (_pixmapCache.size() == LOKitHelper::tunnelledDialogImageCacheSize)
            {
                LOG_DBG("Popping last entry");
                _pixmapCache.pop_back();
            }
            _pixmapCache.insert(_pixmapCache.begin(), pixmapHash);
        }
    }
    else
        _pixmapCache.insert(_pixmapCache.begin(), pixmapHash);

    LOG_DBG("Pixmap cache size now:" << _pixmapCache.size());

    assert(_pixmapCache.size() <= LOKitHelper::tunnelledDialogImageCacheSize);

    std::string response = "windowpaint: id=" + std::to_string(winId) + " width=" + std::to_string(width)
                           + " height=" + std::to_string(height);

    if (!paintRectangle.empty())
        response += " rectangle=" + paintRectangle;

    response += " hash=" + std::to_string(pixmapHash);

    if (!doPng)
    {
        // Just so that we might see in the client console log that no PNG was included.
        response += " nopng";
        sendTextFrame(response);
        return true;
    }

    response += "\n";

    std::vector<char> output;
    output.reserve(response.size() + pixmapDataSize);
    output.resize(response.size());
    std::memcpy(output.data(), response.data(), response.size());

    const auto mode = getLOKitDocument()->getTileMode();

    // TODO: use png cache for dialogs too
    if (!Png::encodeSubBufferToPNG(pixmap.data(), 0, 0, width, height, bufferWidth, bufferHeight, output, mode))
    {
        LOG_ERR("Failed to encode into PNG.");
        return false;
    }

#if 0
    {
        static const std::string tempDir = FileUtil::createRandomTmpDir();
        static int pngDumpCounter = 0;
        std::stringstream ss;
        ss << tempDir << "/" << "renderwindow-" << pngDumpCounter++ << ".png";
        LOG_INF("Dumping PNG to '"<< ss.str() << "'");
        FILE *f = fopen(ss.str().c_str(), "w");
        fwrite(output.data() + response.size(), output.size() - response.size(), 1, f);
        fclose(f);
    }
#endif

    LOG_TRC("Sending response (" << output.size() << " bytes) for: " << std::string(output.data(), response.size() - 1));
    sendBinaryFrame(output.data(), output.size());
    return true;
}

bool ChildSession::resizeWindow(const StringVector& tokens)
{
    unsigned winId;
    if (!getWindowId(tokens, winId))
        return false;

    getLOKitDocument()->setView(_viewId);

    std::string size;
    if (tokens.size() > 2 && getTokenString(tokens[2], "size", size))
    {
        const std::vector<int> sizeParts = COOLProtocol::tokenizeInts(size, ',');
        if (sizeParts.size() == 2)
        {
            getLOKitDocument()->resizeWindow(winId, sizeParts[0], sizeParts[1]);
            return true;
        }
    }

    LOG_WRN("resizewindow command doesn't specify sensible size= attribute.");
    return true;
}

bool ChildSession::sendWindowCommand(const StringVector& tokens)
{
    unsigned winId;
    if (!getWindowId(tokens, winId))
        return false;

    getLOKitDocument()->setView(_viewId);

    if (tokens.size() > 2 && tokens.equals(2, "close"))
        getLOKitDocument()->postWindow(winId, COKitWindowAction::CLOSE, nullptr);
    else if (tokens.size() > 3 && tokens.equals(2, "paste"))
        getLOKitDocument()->postWindow(winId, COKitWindowAction::PASTE, tokens[3].c_str());

    return true;
}

namespace
{

std::string extractCertificate(const std::string & certificate)
{
    static constexpr std::string_view header("-----BEGIN CERTIFICATE-----");
    static constexpr std::string_view footer("-----END CERTIFICATE-----");

    size_t pos1 = certificate.find(header);
    if (pos1 == std::string::npos)
        return std::string();

    size_t pos2 = certificate.find(footer, pos1 + 1);
    if (pos2 == std::string::npos)
        return std::string();

    pos1 = pos1 + header.length();
    pos2 = pos2 - pos1;

    return certificate.substr(pos1, pos2);
}

}

bool ChildSession::askSignatureStatus(const char* buffer, std::size_t length, const StringVector& /*tokens*/)
{
    bool result = true;

    const std::string json(getMessageBody(buffer, length));

    Poco::JSON::Parser parser;
    Poco::JSON::Object::Ptr root = parser.parse(json).extract<Poco::JSON::Object::Ptr>();

    if (root)
    {
        for (const auto& chainPtr : *root->getArray("certificates"))
        {
            if (!chainPtr.isString())
                return false;

            std::string chainCertificate = chainPtr;
            std::string binaryChainCertificate;
            macaron::Base64::Decode(extractCertificate(chainCertificate), binaryChainCertificate);

            result = getLOKitDocument()->addCertificate(std::span(
                reinterpret_cast<const unsigned char*>(binaryChainCertificate.data()),
                binaryChainCertificate.size()));

            if (!result)
                return false;
        }
    }

    int status = getLOKitDocument()->getSignatureState();

    sendTextFrame("signaturestatus: " + std::to_string(status));
    return true;
}

bool ChildSession::selectGraphic(const StringVector& tokens)
{
    COKitSetGraphicSelectionType type = COKitSetGraphicSelectionType::START;
    int x = 0, y = 0;
    if (tokens.size() != 4 ||
        !getTokenKeyword(tokens[1], "type",
                         {{"start", COKitSetGraphicSelectionType::START},
                          {"end", COKitSetGraphicSelectionType::END}},
                         type) ||
        !getTokenInteger(tokens[2], "x", x) ||
        !getTokenInteger(tokens[3], "y", y))
    {
        sendTextFrameAndLogError("error: cmd=selectgraphic kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);

    getLOKitDocument()->setGraphicSelection(type, x, y);

    return true;
}

bool ChildSession::setInPlaceObjectArea(const StringVector& tokens)
{
    int x = 0, y = 0, width = 0, height = 0;
    if (tokens.size() != 5 ||
        !getTokenInteger(tokens[1], "x", x) ||
        !getTokenInteger(tokens[2], "y", y) ||
        !getTokenInteger(tokens[3], "width", width) ||
        !getTokenInteger(tokens[4], "height", height) ||
        width <= 0 || height <= 0)
    {
        sendTextFrameAndLogError("error: cmd=inplaceobjectarea kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);

    getLOKitDocument()->setInPlaceObjectArea(x, y, width, height);

    return true;
}

bool ChildSession::resetSelection(const StringVector& tokens)
{
    if (tokens.size() != 1)
    {
        sendTextFrameAndLogError("error: cmd=resetselection kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);

    getLOKitDocument()->resetSelection();

    return true;
}

bool ChildSession::saveAs(const StringVector& tokens)
{
    try
    {
        std::string wopiFilename, url, format, filterOptions;

        if (tokens.size() <= 1 ||
            !getTokenString(tokens[1], "url", url))
        {
            sendTextFrameAndLogError("error: cmd=saveas kind=syntax");
            return false;
        }

        // if the url is a 'wopi:///something/blah.odt', then save to a temporary
        Poco::URI wopiURL(url);
        bool encodeURL = false;
        if (wopiURL.getScheme() == "wopi")
        {
            std::vector<std::string> pathSegments;
            wopiURL.getPathSegments(pathSegments);

            if (pathSegments.empty())
            {
                sendTextFrameAndLogError("error: cmd=saveas kind=syntax");
                return false;
            }

            std::string jailDoc = getJailDocRoot();

            const std::string tmpDir = Util::rng::getFilename(64);
            FileUtil::createDirectory(jailDoc + '/' + tmpDir);
            const Poco::Path filenameParam(pathSegments[pathSegments.size() - 1]);
            url = std::string("file://") + jailDoc + tmpDir + '/' + filenameParam.getFileName();
            // url becomes decoded at this stage
            // on saveAs we should send encoded!
            encodeURL = true;
            wopiFilename = wopiURL.getPath();
        }
        else if (!Util::isMobileApp() && !isFileUrlDirectlyIn(url, getJailDocRoot()))
        {
            // On a server any other target is a file directly in the document folder of the jail.
            sendTextFrameAndLogError("error: cmd=saveas kind=syntax");
            return false;
        }

        Poco::JSON::Object::Ptr arguments = new Poco::JSON::Object();
        for (std::size_t i = 2; i < tokens.size(); ++i)
        {
            std::string value;
            if (getTokenString(tokens[i], "options", filterOptions))
            {
                // <options> is the rest of the line and may contain spaces.
                if (i + 1 < tokens.size())
                    filterOptions += " " + tokens.cat(' ', i + 1);
                break;
            }
            if (getTokenString(tokens[i], "pdfver", value))
                arguments->set("PDFVer", JsonUtil::makePropertyValue("string", value));
            else if (getTokenString(tokens[i], "fullsheetpreview", value))
                arguments->set("FullSheetPreview", JsonUtil::makePropertyValue("boolean", value));
            else if (getTokenString(tokens[i], "takeownership", value))
            {
                if (Util::isMobileApp())
                    arguments->set("TakeOwnership", JsonUtil::makePropertyValue("boolean", value));
                else
                    LOG_WRN("Ignoring takeownership in saveas");
            }
            else
                (void)getTokenString(tokens[i], "format", format);
        }

        bool success = false;

        if (filterOptions.empty() && format == "html")
        {
            // Opt-in to avoid linked images, those would not leave the chroot.
            filterOptions = "EmbedImages";
        }

        // The local path of the target. On Windows the path of a file URL starts with a slash
        // before the drive letter, which Poco::Path does not take, so the path is converted first.
        const Poco::Path targetPath(
            FileUtil::localPathOfFileUri(wopiURL.getHost(), wopiURL.getPath()));

        // A document opened from a hybrid PDF stays hybrid when it is saved as PDF again, so the
        // PDF keeps carrying the ODF document. The format comes from the file name when it is not
        // given.
        const std::string saveFormat =
            format.empty() ? Util::toLower(targetPath.getExtension()) : format;
        if (saveFormat == "pdf" && LOKitHelper::isHybridPDF(getLOKitDocument().get()))
            arguments->set("AddStream",
                           JsonUtil::makePropertyValue("boolean", std::string("true")));

        if (addPasswordArguments(arguments))
        {
            // Password might have changed since load
            setHaveDocPassword(true);
            setDocPassword(_docManager->getDocPassword());
        }

        // We don't have the FileId at this point, just a new filename to save-as.
        // So here the filename will be obfuscated with some hashing, which later will
        // get a proper FileId that we will use going forward.
        LOG_DBG("Calling COKit's saveAs with URL: ["
                << anonymizeUrl(wopiFilename) << "], Format: ["
                << (format.empty() ? "(nullptr)" : format.c_str()) << "], Filter Options: ["
                << (filterOptions.empty() ? "(nullptr)" : filterOptions.c_str()) << ']');

        getLOKitDocument()->setView(_viewId);

        // The URL as the engine takes it, encoded here unless it came encoded.
        const auto encodeUrl = [encodeURL](const std::string& text)
        {
            std::string encoded;
            if (encodeURL)
                Poco::URI::encode(text, "", encoded);
            else
                encoded = text;
            return encoded;
        };

        std::string encodedURL = encodeUrl(url);

        if (!Util::isMobileApp())
            consistencyCheckJail();

        // The desktop apps give no filename token, so a failure names the file from the URL.
        std::string encodedTargetName;
        Poco::URI::encode(targetPath.getFileName(), "", encodedTargetName);

        const std::string argumentsJSON = JsonUtil::jsonToString(arguments);
        success = getLOKitDocument()->saveAs(
            encodedURL.c_str(), format.empty() ? nullptr : format.c_str(),
            filterOptions.empty() ? nullptr : filterOptions.c_str(), argumentsJSON.c_str());

        // A target without an extension gets the one of the document type and a second try. A
        // target that has one failed for another reason, such as the user cancelling a question
        // the save asked, and is not tried again.
        if (!success && targetPath.getExtension().empty())
        {
            bool retry = true;
            switch (getLOKitDocument()->getDocumentType())
            {
                case COKitDocumentType::TEXT:         url += ".odt"; wopiFilename += ".odt"; break;
                case COKitDocumentType::SPREADSHEET:  url += ".ods"; wopiFilename += ".ods"; break;
                case COKitDocumentType::PRESENTATION: url += ".odp"; wopiFilename += ".odp"; break;
                case COKitDocumentType::DRAWING:      url += ".odg"; wopiFilename += ".odg"; break;
                default:                       retry = false; break;
            }

            if (retry)
            {
                LOG_DBG("Retry: calling COKit's saveAs with URL: ["
                        << url << "], Format: [" << (format.empty() ? "(nullptr)" : format.c_str())
                        << "], Filter Options: ["
                        << (filterOptions.empty() ? "(nullptr)" : filterOptions.c_str()) << ']');

                encodedURL = encodeUrl(url);
                success = getLOKitDocument()->saveAs(
                    encodedURL.c_str(), format.empty() ? nullptr : format.c_str(),
                    filterOptions.empty() ? nullptr : filterOptions.c_str(),
                    argumentsJSON.c_str());
            }
        }

        if (success)
        {
            // The thumbnails go next to the new file, at the path the saveas message names.
            renderThumbnails(Poco::URI(encodedURL).getPath());

            std::string encodedWopiFilename;
            Poco::URI::encode(wopiFilename, "", encodedWopiFilename);
            sendTextFrame("saveas: url=" + encodedURL + " filename=" + encodedWopiFilename);
        }
        else
            sendTextFrameAndLogError("error: cmd=saveas kind=savefailed filename=" +
                                     encodedTargetName);

        return true;
    }
    catch (const std::exception& exc)
    {
        // The client waits for a result, so a failure that throws is reported like one the engine
        // returns. The target name may be what failed, so the message leaves it out.
        LOG_ERR("Save As failed: " << exc.what());
        sendTextFrameAndLogError("error: cmd=saveas kind=savefailed");
        return false;
    }
}

bool ChildSession::exportAs(const StringVector& tokens)
{
    try
    {
        std::string wopiFilename, url;

        if (tokens.size() <= 1 ||
            !getTokenString(tokens[1], "url", url))
        {
            sendTextFrameAndLogError("error: cmd=exportas kind=syntax");
            return false;
        }

        Poco::URI wopiURL(url);
        if (wopiURL.getScheme() == "wopi")
        {
            std::vector<std::string> pathSegments;
            wopiURL.getPathSegments(pathSegments);

            if (pathSegments.empty())
            {
                sendTextFrameAndLogError("error: cmd=exportas kind=syntax");
                return false;
            }

            wopiFilename = wopiURL.getPath();
        }
        else
        {
            sendTextFrameAndLogError("error: cmd=exportas kind=syntax");
            return false;
        }

        // for PDF and EPUB show dialog with export options first
        // when options will be chosen and file exported we will
        // receive COKitCallbackType::EXPORT_FILE message
        std::string extension = FileUtil::extractFileExtension(wopiFilename);

        const bool isPDF = extension == "pdf";
        const bool isEPUB = extension == "epub";

        // We don't have the FileId at this point, just a new filename to save-as.
        // So here the filename will be obfuscated with some hashing, which later will
        // get a proper FileId that we will use going forward.
        LOG_DBG("Calling COKit's exportAs with: [" << anonymizeUrl(wopiFilename) << ']');

        getLOKitDocument()->setView(_viewId);

        std::string encodedWopiFilename;
        Poco::URI::encode(wopiFilename, "", encodedWopiFilename);

        _exportAsWopiUrl = std::move(encodedWopiFilename);

        if (isPDF || isEPUB)
        {
            Object::Ptr argumentsObj = new Object();
            argumentsObj->set("SynchronMode", JsonUtil::makePropertyValue("boolean", false));

            if (isPDF)
            {
                // Put the signing certificate from user private info on the view, so
                // the export dialog offers its signature tab.
                addSignatureArguments(argumentsObj);
            }

            std::ostringstream oss;
            argumentsObj->stringify(oss);
            const std::string arguments = oss.str();

            if (isPDF)
                getLOKitDocument()->postUnoCommand(".uno:ExportToPDF", arguments.c_str(), false);
            else if (isEPUB)
                getLOKitDocument()->postUnoCommand(".uno:ExportToEPUB", arguments.c_str(), false);

            return true;
        }

        // For image export (triggered from the image context menu).
        // SaveGraphic writes the image in its native format to /tmp/
        // and fires COKitCallbackType::EXPORT_FILE. If no graphic is selected,
        // the command is a no-op.
        // NOTE: new document export formats must be handled above this,
        // like PDF and EPUB.
        getLOKitDocument()->postUnoCommand(".uno:SaveGraphic", nullptr, false);
        return true;
    }
    catch (const std::exception& exc)
    {
        // The client waits for a result, so a failure that throws is reported like a failed export.
        LOG_ERR("Export failed: " << exc.what());
        sendTextFrameAndLogError("error: cmd=exportas kind=saveasfailed");
        return false;
    }
}

bool ChildSession::setClientPart(const StringVector& tokens)
{
    std::string part;
    if (tokens.size() < 2 ||
        !getTokenString(tokens[1], "part", part) || !isValidPartId(part))
    {
        sendTextFrameAndLogError("error: cmd=setclientpart kind=invalid");
        return false;
    }

    getLOKitDocument()->setView(_viewId);

    if (getLOKitDocument()->getDocumentType() == COKitDocumentType::TEXT)
        return true;

    if (part != getLOKitDocument()->getPart())
        getLOKitDocument()->setPart(part.c_str());

    // The identifier of a gone page selects nothing in the document, so the
    // part read back is the one actually shown.
    _currentPartId = getLOKitDocument()->getPart();

    return true;
}

bool ChildSession::selectClientPart(const StringVector& tokens)
{
    std::string part;
    int select = 0;
    if (tokens.size() < 3 ||
        !getTokenString(tokens[1], "part", part) || !isValidPartId(part) ||
        !getTokenInteger(tokens[2], "how", select))
    {
        sendTextFrameAndLogError("error: cmd=selectclientpart kind=invalid");
        return false;
    }

    getLOKitDocument()->setView(_viewId);

    if (getLOKitDocument()->getDocumentType() != COKitDocumentType::TEXT)
    {
        // The request carries a change the client has already made, so the selection is
        // applied without a reply. A range comes as one request per slide, and a status
        // after each would show the range only partly selected.
        if (part != getLOKitDocument()->getPart())
            getLOKitDocument()->selectPart(part.c_str(), select);
    }
    else
    {
        LOG_WRN("ChildSession::selectClientPart[" << getName() << "]: error selecting part on text documents.");
    }

    return true;
}

bool ChildSession::moveSelectedClientParts(const StringVector& tokens)
{
    int position = 0;
    if (tokens.size() < 2 ||
        !getTokenInteger(tokens[1], "position", position))
    {
        sendTextFrameAndLogError("error: cmd=moveselectedclientparts kind=invalid");
        return false;
    }

    // Optional: re-anchor the named section to the first moved slide so
    // the dragged slide becomes that section's new first slide.
    int intoSection = -1;
    int value;
    if (getTokenInteger(tokens, "intoSection", value))
        intoSection = value;

    getLOKitDocument()->setView(_viewId);

    if (getLOKitDocument()->getDocumentType() != COKitDocumentType::TEXT)
    {
        getLOKitDocument()->moveSelectedParts(position, false, intoSection); // Move, don't duplicate.

        // Get the status to notify clients of the reordering and selection change.
        const std::string status = LOKitHelper::documentStatus(getLOKitDocument().get());
        if (!status.empty())
            return _docManager->notifyAll("statusupdate: " + status);
    }
    else
    {
        LOG_WRN("ChildSession::moveSelectedClientParts[" << getName() << "]: error moving parts on text documents.");
    }

    return true; // Non-fatal to fail.
}


/// Only used for writer
bool ChildSession::setPage(const StringVector& tokens)
{
    int page = 0;
    if (tokens.size() < 2 ||
        !getTokenInteger(tokens[1], "page", page))
    {
        sendTextFrameAndLogError("error: cmd=setpage kind=invalid");
        return false;
    }

    getLOKitDocument()->setView(_viewId);

    // A text document's part identifier is the page index in decimal form.
    const std::string pageString = std::to_string(page);
    getLOKitDocument()->setPart(pageString.c_str());

    return true;
}

bool ChildSession::renderSlideSheet()
{
    const std::shared_ptr<COKitDocument> document = getLOKitDocument();
    const COKitDocumentType type = document->getDocumentType();
    const int slideCount = document->getParts();

    // Every slide of a presentation or drawing has the size of the document.
    const COKitSize slideSize = document->getDocumentSize();

    if (type != COKitDocumentType::PRESENTATION && type != COKitDocumentType::DRAWING)
    {
        LOG_DBG("getslidesheet: the document is not a presentation or a drawing.");
        const std::string error = "sendslidesheet: error";
        sendTextFrame(error.data(), error.size());
        return false;
    }

    if (slideCount <= 0 || slideSize.nWidth <= 0 || slideSize.nHeight <= 0)
    {
        LOG_ERR("getslidesheet: the document has no slides to paint.");
        const std::string error = "sendslidesheet: error";
        sendTextFrame(error.data(), error.size());
        return false;
    }

    // The sheet is 1200 pixels wide, with a gap around each slide. It holds up to four slides in
    // a row. A deck of more than 32 slides gets more slides to a row, up to ten. The first 100
    // slides are painted, so the sheet has at most ten rows. Each cell keeps the proportions of
    // the page, held between four times as wide as tall and four times as tall as wide, and the
    // cells are made shorter when the sheet would be more than 4096 pixels tall. Each slide is
    // painted at the proportions of the page, as large as fits in the middle of its cell.
    constexpr int sheetWidth = 1200;
    constexpr int maxSheetHeight = 4096;
    constexpr int maxPaintedSlides = 100;
    constexpr int gap = 8;
    const int paintedSlides = std::min(slideCount, maxPaintedSlides);
    int columns = 1;
    while (columns < 4 && columns * columns < paintedSlides)
        ++columns;
    columns = std::clamp((paintedSlides + 7) / 8, columns, 10);
    const int rows = (paintedSlides + columns - 1) / columns;
    const int cellWidth = (sheetWidth - gap * (columns + 1)) / columns;
    const std::int64_t cellPageHeight =
        std::clamp(slideSize.nHeight, slideSize.nWidth / 4, slideSize.nWidth * 4);
    const int cellHeight = std::clamp(
        static_cast<int>((cellWidth * cellPageHeight + slideSize.nWidth / 2) / slideSize.nWidth),
        1, (maxSheetHeight - gap * (rows + 1)) / rows);
    const int sheetHeight = rows * cellHeight + gap * (rows + 1);

    const std::int64_t fullWidthHeight =
        (cellWidth * slideSize.nHeight + slideSize.nWidth / 2) / slideSize.nWidth;
    int drawWidth = cellWidth;
    int drawHeight = static_cast<int>(std::clamp<std::int64_t>(fullWidthHeight, 1, cellHeight));
    if (fullWidthHeight > cellHeight)
        drawWidth = static_cast<int>(std::clamp<std::int64_t>(
            (cellHeight * slideSize.nWidth + slideSize.nHeight / 2) / slideSize.nHeight, 1,
            cellWidth));
    const int drawLeft = (cellWidth - drawWidth) / 2;
    const int drawTop = (cellHeight - drawHeight) / 2;

    // The gaps are an opaque mid grey, which reads the same in either pixel order.
    std::vector<unsigned char> sheet(static_cast<std::size_t>(sheetWidth) * sheetHeight * 4);
    for (std::size_t index = 0; index < sheet.size(); index += 4)
    {
        sheet[index] = sheet[index + 1] = sheet[index + 2] = 0xc0;
        sheet[index + 3] = 0xff;
    }

    std::vector<unsigned char> cell(static_cast<std::size_t>(drawWidth) * drawHeight * 4);
    for (int slide = 0; slide < paintedSlides; ++slide)
    {
        const std::string partId = document->getPartId(slide, /*nMode=*/0);
        std::fill(cell.begin(), cell.end(), 0);
        document->paintPartTile(cell, partId.c_str(), /*nMode=*/0, drawWidth, drawHeight, 0, 0,
                                NumUtil::narrowing<int>(slideSize.nWidth),
                                NumUtil::narrowing<int>(slideSize.nHeight), /*bIsPreview=*/true);

        const int left = gap + (slide % columns) * (cellWidth + gap) + drawLeft;
        const int top = gap + (slide / columns) * (cellHeight + gap) + drawTop;
        for (int row = 0; row < drawHeight; ++row)
        {
            std::copy_n(cell.begin() + static_cast<std::size_t>(row) * drawWidth * 4,
                        drawWidth * 4,
                        sheet.begin() +
                            (static_cast<std::size_t>(top + row) * sheetWidth + left) * 4);
        }
    }

    std::vector<char> png;
    if (!Png::encodeBufferToPNG(sheet.data(), sheetWidth, sheetHeight, png,
                                document->getTileMode()))
    {
        LOG_ERR("getslidesheet: encoding the slide sheet failed.");
        const std::string error = "sendslidesheet: error";
        sendTextFrame(error.data(), error.size());
        return false;
    }

    std::string frame = "sendslidesheet: slides=" + std::to_string(slideCount) +
                        " painted=" + std::to_string(paintedSlides) + '\n';
    frame.append(png.data(), png.size());
    return sendBinaryFrame(frame.data(), frame.size());
}

bool ChildSession::renderShapeSelection(const StringVector& tokens)
{
    std::string mimeType;
    if (tokens.size() != 2 ||
        !getTokenString(tokens[1], "mimetype", mimeType) ||
        mimeType != "image/svg+xml")
    {
        sendTextFrameAndLogError("error: cmd=rendershapeselection kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);

    std::vector<char> output = getLOKitDocument()->renderShapeSelection();
    if (output.size() > 0)
    {
        static constexpr std::string_view header = "shapeselectioncontent:\n";
        const size_t responseSize = header.size() + output.size();
        std::unique_ptr<char[]> response(new char[responseSize]);
        std::memcpy(response.get(), header.data(), header.size());
        std::memcpy(response.get() + header.size(), output.data(), output.size());

        LOG_TRC("Sending response (" << responseSize << " bytes) for shapeselectioncontent on view #" << _viewId);
        sendBinaryFrame(response.get(), responseSize);
    }
    else
    {
        LOG_ERR("Failed to renderShapeSelection for view #" << _viewId);
    }

    return true;
}

bool ChildSession::removeTextContext(const StringVector& tokens)
{
    int id = 0, before = 0, after = 0;
    if (tokens.size() < 4 ||
        !getTokenInteger(tokens[1], "id", id) || id < 0 ||
        !getTokenInteger(tokens[2], "before", before) ||
        !getTokenInteger(tokens[3], "after", after))
    {
        sendTextFrameAndLogError("error: cmd=" + tokens[0] + " kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->removeTextContext(id, before, after);

    return true;
}

bool ChildSession::setTextCursor(const StringVector& tokens)
{
    uint64_t object = 0;
    int paragraph = 0, index = 0;
    if (tokens.size() < 4 || !getTokenUInt64(tokens[1], "object", object) ||
        !getTokenInteger(tokens[2], "paragraph", paragraph) || paragraph < 0 ||
        !getTokenInteger(tokens[3], "index", index) || index < 0)
    {
        sendTextFrameAndLogError("error: cmd=" + tokens[0] + " kind=syntax");
        return false;
    }

    std::string command = ".uno:SetTextCursor?object=" + std::to_string(object) +
                          "&paragraph=" + std::to_string(paragraph) +
                          "&index=" + std::to_string(index);

    // A selection names its other end as well.
    int anchorParagraph;
    int anchorIndex;
    if (getTokenInteger(tokens, "anchorparagraph", anchorParagraph) &&
        getTokenInteger(tokens, "anchorindex", anchorIndex) && anchorParagraph >= 0 &&
        anchorIndex >= 0)
    {
        command += "&anchorparagraph=" + std::to_string(anchorParagraph) +
                   "&anchorindex=" + std::to_string(anchorIndex);
    }

    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->postUnoCommand(command.c_str(), "", false);

    return true;
}

bool ChildSession::setCellCursor(const StringVector& tokens)
{
    int part = 0;
    int col = 0;
    int row = 0;
    if (tokens.size() < 4 || !getTokenInteger(tokens[1], "part", part) || part < 0 ||
        !getTokenInteger(tokens[2], "col", col) || col < 0 ||
        !getTokenInteger(tokens[3], "row", row) || row < 0)
    {
        sendTextFrameAndLogError("error: cmd=" + tokens[0] + " kind=syntax");
        return false;
    }

    // Translate it to the command form.
    std::string command = ".uno:SetCellCursor?part=" + std::to_string(part) +
                          "&col=" + std::to_string(col) + "&row=" + std::to_string(row);

    // There may be an optional anchor position.
    int anchorCol;
    int anchorRow;
    if (getTokenInteger(tokens, "anchorcol", anchorCol) &&
        getTokenInteger(tokens, "anchorrow", anchorRow) && anchorCol >= 0 && anchorRow >= 0)
    {
        command += "&anchorcol=" + std::to_string(anchorCol) +
                   "&anchorrow=" + std::to_string(anchorRow);
    }

    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->postUnoCommand(command.c_str(), "", false);

    // Send the final cell cursor and selection state back to the client in
    // case they differ from what the client has sent.
    const std::string state(getLOKitDocument()->getCommandValues(".uno:CellCursorState"));
    if (!state.empty())
        sendTextFrame("commandvalues:" + inputSequenceToken() + ' ' + state);

    return true;
}

bool ChildSession::setAccessibilityState(bool enable)
{
    getLOKitDocument()->setAccessibilityState(_viewId, enable);
    return true;
}

bool ChildSession::firstTileSent()
{
    getLOKitDocument()->viewGotFirstTile(_viewId);
    return true;
}

bool ChildSession::getA11yFocusedParagraph()
{
    getLOKitDocument()->setView(_viewId);

    std::string paragraph(getLOKitDocument()->getA11yFocusedParagraph());
    sendTextFrame("a11yfocusedparagraph: " + paragraph);
    return true;
}

bool ChildSession::getA11yCaretPosition()
{
    getLOKitDocument()->setView(_viewId);
    int pos = getLOKitDocument()->getA11yCaretPosition();
    sendTextFrame("a11ycaretposition: " + std::to_string(pos));
    return true;
}

bool ChildSession::setA11yCaretInCell(const StringVector& tokens)
{
    int row = -1;
    int col = -1;
    int end = 0;
    if (tokens.size() != 4 || !getTokenInteger(tokens[1], "row", row) ||
        !getTokenInteger(tokens[2], "col", col) || !getTokenInteger(tokens[3], "end", end))
    {
        sendTextFrameAndLogError("error: cmd=seta11ycaretincell kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);
    getLOKitDocument()->setA11yCaretInTableCell(row, col, end != 0);
    return true;
}

bool ChildSession::getPresentationInfo()
{
    getLOKitDocument()->setView(_viewId);

    std::string data(getLOKitDocument()->getPresentationInfo());
    sendTextFrame("presentationinfo: " + data);
    return true;
}

bool ChildSession::executeScript(char const * buffer, std::size_t length, StringVector const & tokens) {
    // Wire format: "executescript <id> <line> <timeLimit> <memoryLimit> <argumentsLength>
    // <source>\n<arguments><script>".
    // The ID is opaque to us; the
    // iframe uses it to correlate the result with the originating call.  The source and line are
    // used for any exception stack frames that are reported back.  The arguments (argumentsLength
    // bytes of JSON, possibly none) and the script are the tail
    // after the newline and can contain any bytes.  The time limit (in milliseconds) and the memory
    // limit (in bytes) of the script are zero for none.
    if (tokens.size() != 7) {
        sendTextFrameAndLogError("error: cmd=executescript kind=syntax");
        return false;
    }
    std::string_view const full(buffer, length);
    auto const headerEnd = full.find('\n');
    if (headerEnd == std::string_view::npos) {
        sendTextFrameAndLogError("error: cmd=executescript kind=syntax");
        return false;
    }
    std::string const callId(tokens[1]);
    int line;
    std::chrono::milliseconds timeLimit;
    std::size_t memoryLimit;
    std::size_t argumentsLength;
    try {
        line = std::stoi(tokens[2]);
        timeLimit = std::chrono::milliseconds(std::stoul(tokens[3]));
        memoryLimit = std::stoul(tokens[4]);
        argumentsLength = std::stoul(tokens[5]);
    } catch (std::exception const &) {
        sendTextFrameAndLogError("error: cmd=executescript kind=syntax");
        return false;
    }
    if (argumentsLength > full.size() - headerEnd - 1) {
        sendTextFrameAndLogError("error: cmd=executescript kind=syntax");
        return false;
    }
    auto const source = tokens[6];
    std::string const arguments(full.substr(headerEnd + 1, argumentsLength));
    std::string const script(full.substr(headerEnd + 1 + argumentsLength));

    getLOKitDocument()->setView(_viewId);

    // The proxy callback can fire long after executeScript has returned, until
    // cancelPendingProxyCalls detaches it from this session:
    const COKitScriptResult aScriptResult = _docManager->getLOKit()->executeScript(
        script, source, line, arguments, timeLimit, memoryLimit,
        [](void * data, std::string_view level, std::string_view message) {
            static_cast<ChildSession *>(data)->sendTextFrame(
                std::string("consolemsg ").append(level).append("\n").append(message));
        },
        this,
        [](void * data, std::string_view payload) {
            auto const session = static_cast<ChildSession *>(data);
            // A call that waits for its result has a callId:
            Poco::JSON::Object::Ptr object;
            if (JsonUtil::parseJSON(payload, object) && object->has("callId"))
            {
                std::scoped_lock lock(session->_pendingProxyCallIdsMutex);
                session->_pendingProxyCallIds.insert(object->getValue<std::string>("callId"));
            }
            session->sendTextFrame(std::string("proxycall: ").append(payload));
        },
        this);

    // Build the response by string concatenation rather than via Poco JSON,
    // because oResult is already a JSON value (whatever JSON.stringify
    // produced for the script's last expression) and feeding it through a
    // JSON parser/serializer would either re-quote scalars or fail.
    std::string body = "{\"id\":\"" + JsonUtil::escapeJSONValue(callId) + "\"";
    if (aScriptResult.oError)
    {
        // A jsuno::Exception arrives as a JSON object, any other exception is a plain message
        // string:
        body += ",\"err\":";
        if (aScriptResult.oError->starts_with('{')) {
            body += *aScriptResult.oError;
        } else {
            body += "\"" + JsonUtil::escapeJSONValue(*aScriptResult.oError) + "\"";
        }
    }
    else if (aScriptResult.oResult)
    {
        body += ",\"ok\":";
        body += *aScriptResult.oResult;
    }
    if (aScriptResult.bUsedLegacyUnoApi)
    {
        body += ",\"legacyUnoApi\":true";
    }
    // else: the script ran but its value was something JSON.stringify drops
    // (undefined, a function, a symbol).  Emit neither "ok" nor "err" so the
    // iframe-side Promise resolves to undefined, preserving the original JS
    // semantics (rather than collapsing it to JSON null).
    body += '}';
    sendTextFrame("executescriptresult: " + body);
    return true;
}

bool ChildSession::proxyReturn(char const * buffer, std::size_t length) {
    // Wire format: "proxyreturn <callId> <json-value>"; hand off to deliverProxyResult to
    // unblock the engine-side proxy spinning on Application::Yield for this callId:
    std::string_view const full(buffer, length);
    static constexpr std::string_view prefix("proxyreturn ");
    auto const idEnd = full.find(' ', prefix.size());
    if (idEnd == std::string_view::npos)
    {
        sendTextFrameAndLogError("error: cmd=proxyreturn kind=syntax");
        return false;
    }
    std::string_view const callId = full.substr(prefix.size(), idEnd - prefix.size());
    {
        std::scoped_lock lock(_pendingProxyCallIdsMutex);
        if (_pendingProxyCallIds.erase(std::string(callId)) == 0) {
            LOG_WRN("Ignoring proxyreturn for call [" << callId << "] not pending in this session");
            return true;
        }
    }
    _docManager->getLOKit()->deliverProxyResult(callId, full.substr(idEnd + 1));
    return true;
}

bool ChildSession::createVectorThumbnail(const StringVector& tokens)
{
    int part = -1;
    int dpi = 0;
    std::string id;
    bool valid = tokens.size() >= 2 && getTokenInteger(tokens[1], "part", part) && part >= 0;
    for (std::size_t i = 2; valid && i < tokens.size(); ++i)
    {
        if (getTokenInteger(tokens[i], "dpi", dpi))
            valid = dpi > 0;
        else
            valid = getTokenString(tokens[i], "id", id) && !id.empty();
    }
    if (!valid)
    {
        sendTextFrameAndLogError("error: cmd=createvectorthumbnail kind=syntax");
        return false;
    }

    getLOKitDocument()->setView(_viewId);

    // The answer names the part and the id of the request, so a client with several requests out
    // knows which one it answers.
    const std::string request = "part=" + std::to_string(part) + (id.empty() ? "" : " id=" + id);

    const COKitDocumentType type = getLOKitDocument()->getDocumentType();
    if (type != COKitDocumentType::PRESENTATION && type != COKitDocumentType::DRAWING)
    {
        sendTextFrameAndLogError("error: cmd=createvectorthumbnail kind=unsupported " + request);
        return false;
    }

    std::string command = ".uno:VectorThumbnail?part=" + std::to_string(part);
    if (dpi > 0)
        command += "&dpi=" + std::to_string(dpi);
    std::string json(getLOKitDocument()->getCommandValues(command.c_str()));

    // A thumbnail always holds its objects. An answer without them names a page that is not in the
    // document.
    if (json.find("\"objects\"") == std::string::npos)
    {
        sendTextFrameAndLogError("error: cmd=createvectorthumbnail kind=nopage " + request);
        return false;
    }

    // The thumbnail carries its images and fonts, so it is large and goes compressed. Without
    // compression it goes as a text frame.
    if (sendZstdFrame("zstdvectorthumbnail: " + request + '\n', json.data(), json.size()))
        return true;
    return sendTextFrame("vectorthumbnail: " + request + ' ' + json);
}

void ChildSession::refreshSlideContentHashes()
{
    // A slide holds the hash of what it held when the document was last saved. A save in a
    // forked child is no save of this process, so after one every hash is made anew here.
    if (_docManager->takeSlideContentHashesStale())
        getLOKitDocument()->getCommandValues(".uno:SlideContentHashes?update=true");
}

bool ChildSession::getSlideContentHashes()
{
    getLOKitDocument()->setView(_viewId);

    refreshSlideContentHashes();

    // A document that reports nothing is answered with no slide.
    const std::string hashes(getLOKitDocument()->getCommandValues(".uno:SlideContentHashes"));
    return sendTextFrame("slidecontenthashes: " +
                         (hashes.empty() ? std::string("{\"slides\":[]}") : hashes));
}

bool ChildSession::getSlideSections()
{
    getLOKitDocument()->setView(_viewId);

    std::string data(getLOKitDocument()->getPresentationInfo());
    if (data.empty())
    {
        sendTextFrame("slidesections: []");
        return true;
    }

    // Extract just the "sections" array from the full presentation info
    try
    {
        Poco::JSON::Parser parser;
        auto result = parser.parse(data);
        auto obj = result.extract<Poco::JSON::Object::Ptr>();
        if (obj && obj->has("sections"))
        {
            std::ostringstream oss;
            obj->getArray("sections")->stringify(oss);
            sendTextFrame("slidesections: " + oss.str());
        }
        else
        {
            sendTextFrame("slidesections: []");
        }
    }
    catch (const std::exception& e)
    {
        LOG_ERR("Failed to parse presentation info for sections: " << e.what());
        sendTextFrame("slidesections: []");
    }

    return true;
}

/* If the user is inactive we have to remember important events so that when
 * the user becomes active again, we can replay the events.
 */
void ChildSession::rememberEventsForInactiveUser(const COKitCallbackType type,
                                                 const std::string& payload)
{
    if (type == COKitCallbackType::INVALIDATE_TILES)
    {
        _stateRecorder.recordInvalidate(); // TODO remember the area, not just a bool ('true' invalidates everything)
    }
    else if (type == COKitCallbackType::VECTOR_PART_IDS)
    {
        // The status names the pages as they are when the user is active again, so a change of
        // the page list is remembered as a document size change, which sends the status.
        _stateRecorder.recordEvent(COKitCallbackType::DOCUMENT_SIZE_CHANGED, std::string());
    }
    else if (type == COKitCallbackType::PRESENTATION_INFO)
    {
        // The presentation info is read from the document when it is sent, so the last change
        // stands for all of them, and the user gets the info as it is when they are active again.
        _stateRecorder.recordEvent(type, payload);
    }
    else if (type == COKitCallbackType::INVALIDATE_VISIBLE_CURSOR ||
             type == COKitCallbackType::CURSOR_VISIBLE ||
             type == COKitCallbackType::TEXT_SELECTION ||
             type == COKitCallbackType::TEXT_SELECTION_START ||
             type == COKitCallbackType::TEXT_SELECTION_END ||
             type == COKitCallbackType::CELL_FORMULA ||
             type == COKitCallbackType::CELL_CURSOR ||
             type == COKitCallbackType::CELL_SELECTION ||
             type == COKitCallbackType::CELL_CURSOR_STATE ||
             type == COKitCallbackType::GRAPHIC_SELECTION ||
             type == COKitCallbackType::DOCUMENT_SIZE_CHANGED ||
             type == COKitCallbackType::INVALIDATE_HEADER ||
             type == COKitCallbackType::INVALIDATE_SHEET_GEOMETRY ||
             type == COKitCallbackType::CELL_ADDRESS ||
             type == COKitCallbackType::REFERENCE_MARKS ||
             type == COKitCallbackType::A11Y_FOCUS_CHANGED ||
             type == COKitCallbackType::A11Y_CARET_CHANGED ||
             type == COKitCallbackType::A11Y_TEXT_SELECTION_CHANGED)
    {
        _stateRecorder.recordEvent(type, payload);
    }
    else if (type == COKitCallbackType::INVALIDATE_VIEW_CURSOR ||
             type == COKitCallbackType::TEXT_VIEW_SELECTION ||
             type == COKitCallbackType::CELL_VIEW_SELECTION ||
             type == COKitCallbackType::CELL_VIEW_CURSOR ||
             type == COKitCallbackType::GRAPHIC_VIEW_SELECTION ||
             type == COKitCallbackType::VIEW_CURSOR_VISIBLE ||
             type == COKitCallbackType::VIEW_LOCK)
    {
        Poco::JSON::Parser parser;

        Poco::JSON::Object::Ptr root = parser.parse(payload).extract<Poco::JSON::Object::Ptr>();
        int viewId = root->getValue<int>("viewId");
        _stateRecorder.recordViewEvent(viewId, type, payload);
    }
    else if (type == COKitCallbackType::STATE_CHANGED)
    {
        std::string name;
        std::string value;
        if (payload.find("\".uno:TextEditLocked\"") != std::string::npos)
        {
            rememberTextEditLockedForInactiveUser(payload);
        }
        // These are JSON and hold the whole state, so the last one of each is kept.
        else if (payload.find("\".uno:TrackedChangeAuthors\"") != std::string::npos)
        {
            _stateRecorder.recordState(".uno:TrackedChangeAuthors", payload);
        }
        else if (payload.find("\".uno:TrackedChangeColors\"") != std::string::npos)
        {
            _stateRecorder.recordState(".uno:TrackedChangeColors", payload);
        }
        else if (COOLProtocol::parseNameValuePair(payload, name, value, '='))
        {
            _stateRecorder.recordState(name, payload);
        }
    }
    else if (type == COKitCallbackType::REDLINE_TABLE_SIZE_CHANGED ||
             type == COKitCallbackType::REDLINE_TABLE_ENTRY_MODIFIED ||
             type == COKitCallbackType::COMMENT ||
             type == COKitCallbackType::INVALIDATE_SHEET_INVENTORY ||
             type == COKitCallbackType::SHEET_INVENTORY_DELTA)
    {
        // Each of these changes what the client holds, so all of them are replayed, in order.
        _stateRecorder.recordEventSequence(type, payload);
    }
}

void ChildSession::rememberTextEditLockedForInactiveUser(const std::string& payload)
{
    Poco::JSON::Object::Ptr root;
    if (!JsonUtil::parseJSON(payload, root) ||
        root->optValue<std::string>("commandName", std::string()) != ".uno:TextEditLocked")
        return;

    const Poco::JSON::Object::Ptr state = root->getObject("state");
    if (!state)
        return;

    // Another view took over the text this view edited, or gave it back. The last of these from
    // each view is kept, as a view event of that view. The other reasons are about a request or
    // an attempt that is over by the time the user is back.
    const std::string reason = state->optValue<std::string>("reason", std::string());
    if (reason == "takenover" || reason == "returned")
        _stateRecorder.recordViewEvent(state->getValue<int>("viewId"),
                                       COKitCallbackType::STATE_CHANGED, payload);
}

void ChildSession::dropOldCursorEvents(std::chrono::steady_clock::time_point now)
{
    while (_cursorInvalidatedEvent.size() != 0 &&
           (now - _cursorInvalidatedEvent.front()) > EventStorageInterval)
    {
        _cursorInvalidatedEvent.pop();
    }
}

void ChildSession::updateSpeed()
{
    std::chrono::steady_clock::time_point now(std::chrono::steady_clock::now());
    dropOldCursorEvents(now);
    _cursorInvalidatedEvent.push(now);
    _docManager->updateEditorSpeeds(_viewId, _cursorInvalidatedEvent.size());
}

std::size_t ChildSession::getSpeed()
{
    dropOldCursorEvents(std::chrono::steady_clock::now());
    return _cursorInvalidatedEvent.size();
}

#if (ENABLE_FEATURE_LOCK || ENABLE_FEATURE_RESTRICTION || ENABLE_DEBUG) && !MOBILEAPP
bool ChildSession::updateBlockingCommandStatus(const StringVector& tokens)
{
    std::string lockStatus, restrictedStatus;
    if (tokens.size() < 2 || !getTokenString(tokens[1], "isRestrictedUser", restrictedStatus))
    {
        sendTextFrameAndLogError("error: cmd=restrictionstatus kind=failure");
        return false;
    }
    else if (tokens.size() < 2 || !getTokenString(tokens[2], "isLockedUser", lockStatus))
    {
        sendTextFrameAndLogError("error: cmd=lockstatus kind=failure");
        return false;
    }
    _isRestrictedUser = restrictedStatus == "true";
    std::string blockedCommands;
    if (_isRestrictedUser)
    {
        blockedCommands += CommandControl::RestrictionManager::getRestrictedCommandListString();
#if ENABLE_DEBUG
        // Extract restricted commands passed from the wsd process.
        // Format: blockingcommandstatus isRestrictedUser=true isLockedUser=... test_restrictedCommands=cmd1 cmd2 ...
        std::string firstCmd;
        if (tokens.size() > 3 && getTokenString(tokens[3], "test_restrictedCommands", firstCmd))
        {
            blockedCommands += firstCmd;
            for (std::size_t i = 4; i < tokens.size(); ++i)
                blockedCommands += " " + tokens[i];
        }
#endif
    }
    if (lockStatus == "true")
        blockedCommands += blockedCommands.empty()
                               ? CommandControl::LockManager::getLockedCommandListString()
                               : " " + CommandControl::LockManager::getLockedCommandListString();

    getLOKitDocument()->setBlockedCommandList(_viewId, blockedCommands.c_str());
    return true;
}

std::string ChildSession::getBlockedCommandType(const std::string& command) const
{
    if (_isRestrictedUser &&
        CommandControl::RestrictionManager::getRestrictedCommandList().find(command) !=
            CommandControl::RestrictionManager::getRestrictedCommandList().end())
        return "restricted";

    if (CommandControl::LockManager::getLockedCommandList().find(command) !=
        CommandControl::LockManager::getLockedCommandList().end())
        return "locked";

    return std::string();
}
#endif

bool ChildSession::sendProgressFrame(const char* id, const std::string& jsonProps,
                                     const std::string& forcedID)
{
    std::string msg = R"(progress: { "id":")";
    msg += id;
    msg += "\"";
    if (_docManager->isBackgroundSaveProcess())
        msg += R"(, "type":"bg")";
    if (!jsonProps.empty())
    {
        msg += ", ";
        msg += jsonProps;
    }
    if (!forcedID.empty())
    {
        msg += R"(, "forceid": ")" + forcedID + "\"";
    }
    msg += " }";
    return sendTextFrame(msg);
}

void ChildSession::loKitCallback(const COKitCallbackType type, const std::string& payload)
{
    const char* const typeName = kitCallbackTypeToString(type);
    LOG_TRC("ChildSession::loKitCallback: " << typeName << " [" << payload << ']');

    if (!Util::isMobileApp() && UnitKit::get().filterLoKitCallback(type, payload))
        return;

    if (isCloseFrame())
    {
        LOG_TRC("Skipping callback [" << typeName << "] on closing session " << getName());
        return;
    }

    if (isDisconnected())
    {
        LOG_TRC("Skipping callback [" << typeName << "] on disconnected session " << getName());
        return;
    }

    if (!isActive())
    {
        rememberEventsForInactiveUser(type, payload);

        // Pass save and ModifiedStatus notifications through, block others.
        if (type != COKitCallbackType::UNO_COMMAND_RESULT || payload.find(".uno:Save") == std::string::npos)
        {
            if (payload.find(".uno:ModifiedStatus") == std::string::npos)
            {
                LOG_TRC("Skipping callback [" << typeName << "] on inactive session " << getName());
                return;
            }
        }
    }

    switch (type)
    {
    case COKitCallbackType::VECTOR_PRIMITIVES_DELTA:
        // A delta describes the part rather than one view, so a session has nothing of its own
        // to send for it.
        break;
    case COKitCallbackType::VECTOR_PART_IDS:
        // The payload is the JSON object with the ids and the rectangles of the pages.
        sendTextFrame("vectorpartids: " + payload);
        break;
    case COKitCallbackType::PRESENTATION_INFO:
        // The engine signalled that the presentation info changed. Rebuild
        // and resend it through the same path the getpresentationinfo
        // command uses, so the frame and the media-URL rewrite in wsd are
        // identical to the pull path.
        getPresentationInfo();
        break;
    case COKitCallbackType::SLIDE_LINKS_CHANGED:
        // The engine signalled that the pages linked to a source document are
        // not what they were. Read the list and send it the way a slidelink
        // list is answered, so a client learns of the change through the
        // message it already knows.
        slideLinkList();
        break;
    case COKitCallbackType::INVALIDATE_TILES:
        {
            StringVector tokens(StringVector::tokenize(payload, ','));
            if (tokens.size() == 5 || tokens.size() == 6)
            {
                int x, y, width, height, mode = 0;
                std::string part("0");
                try
                {
                    x = NumUtil::stoi(tokens[0]);
                    y = NumUtil::stoi(tokens[1]);
                    width = NumUtil::stoi(tokens[2]);
                    height = NumUtil::stoi(tokens[3]);
                    if (_docType != "text") // Writer renders everything as part 0.
                        part = Util::trimmed(tokens[4]);
                    if (tokens.size() == 6)
                        mode = NumUtil::stoi(tokens[5]);
                }
                catch (const std::out_of_range&)
                {
                    // We might get INT_MAX +/- some delta that
                    // can overflow signed int and we end up here.
                    x = 0;
                    y = 0;
                    width = INT_MAX;
                    height = INT_MAX;
                    part = "0";
                    mode = 0;
                }

                sendTextFrame("invalidatetiles:"
                              " part=" + part +
                              " mode=" + std::to_string(mode) +
                              " x=" + std::to_string(x) +
                              " y=" + std::to_string(y) +
                              " width=" + std::to_string(width) +
                              " height=" + std::to_string(height) +
                              " wid=" + std::to_string(getCurrentWireId()));
            }
            else if ((tokens.size() == 2 || tokens.size() == 3) && tokens.equals(0, "EMPTY"))
            {
                // "EMPTY, <part>" or "EMPTY, <part>, <mode>"
                const std::string part =
                    (_docType != "text" ? Util::trimmed(tokens[1])
                                        : std::string("0")); // Writer renders everything as part 0.
                const int mode = (tokens.size() == 3 ? std::atoi(tokens[2].c_str()) : 0);
                sendTextFrame("invalidatetiles: EMPTY, " + part + ", " +
                              std::to_string(mode) + " wid=" + std::to_string(getCurrentWireId()));
            }
            else
            {
                sendTextFrame("invalidatetiles: " + payload +
                              " wid=" + std::to_string(getCurrentWireId()));
            }
        }
        break;
    case COKitCallbackType::INVALIDATE_VISIBLE_CURSOR:
        updateSpeed();
        updateCursorPositionJSON(payload);
        sendTextFrame("invalidatecursor: " + withInputSequence(payload));
        break;
    case COKitCallbackType::TEXT_SELECTION:
        sendTextFrame("textselection: " + payload + inputSequenceToken());
        break;
    case COKitCallbackType::TEXT_SELECTION_START:
        sendTextFrame("textselectionstart: " + payload);
        break;
    case COKitCallbackType::TEXT_SELECTION_END:
        sendTextFrame("textselectionend: " + payload);
        break;
    case COKitCallbackType::CURSOR_VISIBLE:
        sendTextFrame("cursorvisible: " + payload + inputSequenceToken());
        break;
    case COKitCallbackType::GRAPHIC_SELECTION:
        sendTextFrame("graphicselection: " + payload);
        break;
    case COKitCallbackType::SHAPE_DRAG_PREVIEW:
        sendTextFrame("shapedragpreview: " + payload);
        break;
    case COKitCallbackType::CELL_CURSOR:
        updateCursorPosition(payload);
        sendTextFrame("cellcursor: " + payload + inputSequenceToken());
        break;
    case COKitCallbackType::CELL_FORMULA:
        sendTextFrame("cellformula: " + payload);
        break;
    case COKitCallbackType::MOUSE_POINTER:
        sendTextFrame("mousepointer: " + payload);
        break;
    case COKitCallbackType::HYPERLINK_CLICKED:
        sendTextFrame("hyperlinkclicked: " + payload);
        break;
    case COKitCallbackType::STATE_CHANGED:
    {
        if (payload == ".uno:NotesMode=true" || payload == ".uno:NotesMode=false" ||
            payload == ".uno:RedlineRenderMode=true" || payload == ".uno:RedlineRenderMode=false")
        {
            getLOKitDocument()->setView(_viewId);
            std::string status = LOKitHelper::documentStatus(getLOKitDocument().get());
            sendTextFrame("statusupdate: " + status);
        }
        else if (payload.find(".uno:ModifiedStatus") != std::string::npos)
        {
            if (!_docManager->trackDocModifiedState(payload))
            {
                LOG_TRC("Forwarding " << payload << " after tracking modified state");
                sendTextFrame("statechanged: " + payload);
            }
            else
                LOG_TRC("Ignoring " << payload << " after tracking modified state");
        }
        else if (payload.find(".uno:CurrentPageResize") != std::string::npos)
        {
            getPartStatus();
        }
        else if (payload.find(".uno:PageZoomChange") != std::string::npos)
        {
            std::string zoomPercent = getZoomPercent(payload);
            sendTextFrame("changepagezoom:" + zoomPercent);
        }
        else if (payload.find("\"CellRangeMarker\"") != std::string::npos)
            sendTextFrame("statechanged: " + withInputSequence(payload));
        else
            sendTextFrame("statechanged: " + payload);

        break;
    }
    case COKitCallbackType::SEARCH_NOT_FOUND:
        sendTextFrame("searchnotfound: " + payload);
        break;
    case COKitCallbackType::SEARCH_RESULT_SELECTION:
        sendTextFrame("searchresultselection: " + payload);
        break;
    case COKitCallbackType::DOCUMENT_SIZE_CHANGED:
        getStatus();
        break;
    case COKitCallbackType::SET_PART:
    {
        // The payload is the identifier of the part the view switched to.
        if (getLOKitDocument()->getDocumentType() != COKitDocumentType::TEXT && !payload.empty())
        {
            _currentPartId = payload;
            // The view of a linked document has no person looking at a part, so the other views
            // hear nothing of its moves.
            if (_docManager && !_isRemoteLink)
                _docManager->notifyViewPart(getViewId(), _currentPartId);
        }

        sendTextFrame("setpart: part=" + payload);
        break;
    }
    case COKitCallbackType::UNO_COMMAND_RESULT:
    {
        Parser parser;
        Poco::Dynamic::Var var = parser.parse(payload);
        const Object::Ptr& object = var.extract<Object::Ptr>();

        auto commandName = object->get("commandName");
        auto success = object->get("success");

        bool saveCommand = false;

        if (!commandName.isEmpty() && commandName.toString() == ".uno:Save")
        {
            if (!Util::isMobileApp())
            {
                consistencyCheckJail();

                copyForUpload(getJailedFilePath());

                // The thumbnails go with the copy that is uploaded, and only a save that
                // wrote a new version of the document gets new ones.
                if (!success.isEmpty() && success.toString() == "true")
                {
                    renderThumbnails(Poco::URI(getJailedFilePath()).getPath() + TO_UPLOAD_SUFFIX);
                }

                saveCommand = true;
            }
            else
            {
                // After the document has been saved (into the temporary copy that we set up in
                // -[CODocument loadFromContents:ofType:error:]), save it also using the system API so
                // that file provider extensions notice.
                if (!success.isEmpty() && success.toString() == "true")
                {
#if defined(IOS)
                    CODocument* document =
                        DocumentData::get(_docManager->getMobileAppDocId()).coDocument;
                    [document saveToURL:[document fileURL]
                         forSaveOperation:UIDocumentSaveForOverwriting
                        completionHandler:^(BOOL success) {
                          LOG_TRC("ChildSession::loKitCallback() save completion handler gets "
                                  << (success ? "YES" : "NO"));
                          if (![[NSFileManager defaultManager] removeItemAtURL:document->copyFileURL
                                                                         error:nil])
                          {
                              LOG_SYS("Could not remove copy of document at "
                                      << [[document->copyFileURL path] UTF8String]);
                          }
                        }];
#elif defined(__ANDROID__)
                    postDirectMessage(_docManager->getMobileAppDocId(), "SAVE " + payload);
#endif
                }
            }
        }

        if (!commandName.isEmpty() &&
            commandName.toString() == ".uno:TransformDocumentStructure")
        {
            // Core may return a detailed JSON result via SetReturnValue.
            // Extract the result string value if present; otherwise fall back
            // to the simple success boolean from the dispatch result.
            std::string resultJson;
            auto resultObj = object->getObject("result");
            if (resultObj)
            {
                std::string resultType;
                JsonUtil::findJSONValue(resultObj, "type", resultType);
                if (resultType == "string")
                    JsonUtil::findJSONValue(resultObj, "value", resultJson);
            }

            if (resultJson.empty())
            {
                bool bSuccess = !success.isEmpty() && success.toString() == "true";
                resultJson = "{\"success\":" + std::string(bSuccess ? "true" : "false") + "}";
            }
            sendTextFrame("transformeddocumentstructure: " + resultJson);
            break;
        }

        const std::string saveMessage = "unocommandresult: " + payload;
        sendTextFrame(saveMessage);
        if (saveCommand)
            _docManager->handleSaveMessage(saveMessage);
    }
    break;
    case COKitCallbackType::ERROR_REPORT:
        {
            LOG_ERR("CALLBACK_ERROR: " << payload);
            Parser parser;
            Poco::Dynamic::Var var = parser.parse(payload);
            const Object::Ptr& object = var.extract<Object::Ptr>();

            const std::string message =
                object->has("message") ? object->get("message").toString() : std::string();
            if (object->get("kind").toString() == "network" && object->has("host"))
                LOG_WRN("The host [" << object->get("host").toString()
                                     << "] is not an allowed data source. To allow it, add it to"
                                        " net.lok_allow in coolwsd.xml");
            std::string frame = COOLProtocol::buildErrorFrame(
                object->get("cmd").toString(), object->get("kind").toString(), message);
            frame += " code=" + object->get("code").toString();
            sendTextFrameAndLogError(frame);
        }
        break;
    case COKitCallbackType::CONTEXT_MENU:
        sendTextFrame("contextmenu: " + payload);
        break;
    case COKitCallbackType::STATUS_INDICATOR_START:
        sendProgressFrame("start",
                          std::string(R"("text": ")") + JsonUtil::escapeJSONValue(payload) + "\"");
        break;
    case COKitCallbackType::STATUS_INDICATOR_SET_VALUE:
        sendProgressFrame("setvalue", std::string("\"value\": ") + payload);
        break;
    case COKitCallbackType::STATUS_INDICATOR_FINISH:
        sendProgressFrame("finish", "");
        break;
    case COKitCallbackType::INVALIDATE_VIEW_CURSOR:
        updateCursorPositionJSON(payload);
        sendTextFrame("invalidateviewcursor: " + payload);
        break;
    case COKitCallbackType::TEXT_VIEW_SELECTION:
        sendTextFrame("textviewselection: " + payload);
        break;
    case COKitCallbackType::CELL_VIEW_SELECTION:
        sendTextFrame("cellviewselection: " + payload);
        break;
    case COKitCallbackType::CELL_VIEW_CURSOR:
        updateCursorPositionJSON(payload);
        sendTextFrame("cellviewcursor: " + payload);
        break;
    case COKitCallbackType::GRAPHIC_VIEW_SELECTION:
        sendTextFrame("graphicviewselection: " + payload);
        break;
    case COKitCallbackType::VIEW_CURSOR_VISIBLE:
        sendTextFrame("viewcursorvisible: " + payload);
        break;
    case COKitCallbackType::VIEW_LOCK:
        sendTextFrame("viewlock: " + payload);
        break;
    case COKitCallbackType::REDLINE_TABLE_SIZE_CHANGED:
        sendTextFrame("redlinetablechanged: " + payload);
        // Tracked changes count as comments in the status, the client makes room for them.
        updateStatusAfterCallback();
        break;
    case COKitCallbackType::REDLINE_TABLE_ENTRY_MODIFIED:
        sendTextFrame("redlinetablemodified: " + payload);
        break;
    case COKitCallbackType::REDLINE_RECORDING_FOR_ALL_VIEWS:
        sendTextFrame("redlinerecordingforallviews: " + payload);
        break;
    case COKitCallbackType::OPEN_LINKED_DOCUMENT:
        sendTextFrame("openlinkeddocument: " + payload);
        break;
    case COKitCallbackType::REFRESH_LINKED_FILES:
    {
        // The request stays null when the payload is not JSON.
        Poco::JSON::Object::Ptr request;
        // A request for the files that moved asks to link them to where they are now.
        if (JsonUtil::parseJSON(payload, request) && request->optValue<bool>("moved", false))
            sendTextFrame("linkedfilesrelink: " + payload);
        else
            // The files to give fresh copies of go with the request.
            sendTextFrame("linkedfilesrefresh: " + getLinkedFilesToRefreshJson(request));
        break;
    }
    case COKitCallbackType::LINKED_FILES_CHANGED:
        sendTextFrame("linkedfileschanged: " + payload);
        break;
    case COKitCallbackType::COMMENT:
    {
        sendTextFrame("comment: " + payload);
        updateStatusAfterCallback();
        break;
    }
    case COKitCallbackType::INVALIDATE_HEADER:
        sendTextFrame("invalidateheader: " + payload);
        break;
    case COKitCallbackType::CELL_ADDRESS:
        sendTextFrame("celladdress: " + payload);
        break;
    case COKitCallbackType::RULER_UPDATE:
        sendTextFrame("hrulerupdate: " + payload);
        break;
    case COKitCallbackType::VERTICAL_RULER_UPDATE:
        sendTextFrame("vrulerupdate: " + payload);
        break;
    case COKitCallbackType::WINDOW:
        sendTextFrame("window: " + payload);
        break;
    case COKitCallbackType::VALIDITY_LIST_BUTTON:
        sendTextFrame("validitylistbutton: " + payload);
        break;
    case COKitCallbackType::VALIDITY_INPUT_HELP:
        sendTextFrame("validityinputhelp: " + payload);
        break;
    case COKitCallbackType::CLIPBOARD_CHANGED:
    {
        if (_copyToClipboard)
        {
            _copyToClipboard = false;
            if (payload.empty())
                getTextSelectionInternal("");
            else
                sendTextFrame("clipboardchanged: " + payload);
        }

        break;
    }
    case COKitCallbackType::CONTEXT_CHANGED:
        sendTextFrame("context: " + payload);
        break;
    case COKitCallbackType::SIGNATURE_STATUS:
        sendTextFrame("signaturestatus: " + payload);
        break;

    case COKitCallbackType::PROFILE_FRAME:
    case COKitCallbackType::DOCUMENT_PASSWORD:
    case COKitCallbackType::DOCUMENT_PASSWORD_TO_MODIFY:
    case COKitCallbackType::DOCUMENT_PASSWORD_RESET:
    case COKitCallbackType::USER_SETTINGS_PERSISTED:
        // these are not handled here.
        break;
    case COKitCallbackType::CELL_SELECTION_AREA:
        sendTextFrame("cellselectionarea: " + payload + inputSequenceToken());
        break;
    case COKitCallbackType::CELL_SELECTION:
        sendTextFrame("cellselection: " + withInputSequence(payload));
        break;
    case COKitCallbackType::CELL_CURSOR_STATE:
        sendTextFrame("cellcursorstate: " + withInputSequence(payload));
        break;
    case COKitCallbackType::CELL_AUTO_FILL_AREA:
        sendTextFrame("cellautofillarea: " + payload + inputSequenceToken());
        break;
    case COKitCallbackType::TABLE_SELECTED:
        sendTextFrame("tableselected: " + payload);
        break;
    case COKitCallbackType::REFERENCE_MARKS:
        sendTextFrame("referencemarks: " + payload);
        break;
    case COKitCallbackType::JSDIALOG:
        sendTextFrame("jsdialog: " + payload);
        break;
    case COKitCallbackType::CALC_FUNCTION_LIST:
        sendTextFrame("calcfunctionlist: " + payload);
        break;
    case COKitCallbackType::TAB_STOP_LIST:
        sendTextFrame("tabstoplistupdate: " + payload);
        break;
    case COKitCallbackType::FORM_FIELD_BUTTON:
        sendTextFrame("formfieldbutton: " + payload);
        break;
    case COKitCallbackType::INVALIDATE_SHEET_GEOMETRY:
        sendTextFrame("invalidatesheetgeometry: " + payload);
        break;
    case COKitCallbackType::INVALIDATE_SHEET_INVENTORY:
        sendTextFrame("invalidatesheetinventory: " + payload);
        break;
    case COKitCallbackType::SHEET_INVENTORY_DELTA:
        sendTextFrame("sheetinventorydelta: " + payload);
        break;
    case COKitCallbackType::DOCUMENT_BACKGROUND_COLOR:
        sendTextFrame("documentbackgroundcolor: " + payload);
        break;
    case COKitCallbackType::APPLICATION_BACKGROUND_COLOR:
        sendTextFrame("applicationbackgroundcolor: " + payload);
        break;
    case COKitCallbackType::MEDIA_SHAPE:
        sendTextFrame("mediashape: " + payload);
        break;
    case COKitCallbackType::CONTENT_CONTROL:
        sendTextFrame("contentcontrol: " + payload);
        break;
    case COKitCallbackType::COMMAND_BLOCKED:
        {
#if ENABLE_FEATURE_LOCK || ENABLE_FEATURE_RESTRICTION
            LOG_INF("COMMAND_BLOCKED: " << payload);
            Parser parser;
            Poco::Dynamic::Var var = parser.parse(payload);
            Object::Ptr object = var.extract<Object::Ptr>();

            std::string cmd = object->get("cmd").toString();
            sendTextFrame("blockedcommand: cmd=" + cmd +
                    " kind=" + getBlockedCommandType(cmd) + " code=" + object->get("code").toString());
#endif
        }
        break;
    case COKitCallbackType::PRINT_RANGES:
        sendTextFrame("printranges: " + payload);
        break;
    case COKitCallbackType::FONTS_MISSING:
        if (!Util::isMobileApp())
        {
            // This environment variable is always set in COOLWSD::innerInitialize().
            static std::string fontsMissingHandling(std::getenv("FONTS_MISSING_HANDLING"));
            if (fontsMissingHandling == "report" || fontsMissingHandling == "both")
                sendTextFrame("fontsmissing: " + payload);
            if (fontsMissingHandling == "log" || fontsMissingHandling == "both")
            {
#if 0
                Poco::JSON::Parser parser;
                Poco::JSON::Object::Ptr root = parser.parse(payload).extract<Poco::JSON::Object::Ptr>();

                const Poco::Dynamic::Var fontsMissing = root->get("fontsmissing");
                if (fontsMissing.isArray())
                    for (const auto &f : fontsMissing)
                        LOG_INF("Font missing: " << f.convert<std::string>());
#else
                LOG_INF("Fonts missing: " << payload);
#endif
            }
        }
        break;
    case COKitCallbackType::EXPORT_FILE:
    {
        bool isAbort = payload == "ABORT";
        bool isError = payload == "ERROR";
        bool isPending = payload == "PENDING";
        // "DONE": the store already delivered the file to its final location
        // (CODA-W, where the Win32 file-save callback both picked the path and
        // wrote there), so we only have to dismiss the export UI - there is no
        // file left to hand to the host.
        bool isDone = payload == "DONE";
        bool exportWasRequested = !_exportAsWopiUrl.empty();

        if (isPending) // dialog ret=ok, local save has been started
        {
            _exportBlockedUI = true;
            sendTextFrame("blockui: ");
            sendProgressFrame("start", "", "exporting");
            return;
        }

        // The export was aborted or this is its status message. Only lift the block that
        // "PENDING" set.
        if (_exportBlockedUI)
            sendTextFrame("unblockui: ");
        _exportBlockedUI = false;
        sendProgressFrame("finish", "", "exporting");

        if (isAbort) // dialog ret=cancel, local save was aborted
        {
            _exportAsWopiUrl.clear();
            return;
        }

        if (isError) // local save failed
        {
            _exportAsWopiUrl.clear();
            sendTextFrameAndLogError("error: cmd=exportas kind=saveasfailed");
            return;
        }

        if (isDone) // file already delivered by the store; nothing left to do
        {
            _exportAsWopiUrl.clear();
            return;
        }

        // local save was successful

        if (exportWasRequested)
        {
            // The payload from LOKit is already a properly encoded file:// URL
            // (e.g., spaces as %20). Pass it through as-is — do NOT re-encode
            // with Poco::URI::encode(), which would double-encode percent signs
            // (%20 -> %2520) producing a path that doesn't match the file on disk.
            sendTextFrame("exportas: url=" + payload + " filename=" + _exportAsWopiUrl);

            _exportAsWopiUrl.clear();
            return;
        }

        // it was download request

#ifdef IOS
        NSURL *payloadURL = [NSURL URLWithString:[NSString stringWithUTF8String:payload.c_str()]];
        dispatch_async(dispatch_get_main_queue(), ^{
            CODocument *document = DocumentData::get(_docManager->getMobileAppDocId()).coDocument;
            [[document viewController] exportFileURL:payloadURL];
        });
#elif !MOBILEAPP
        // Browser COOL: kit/Kit.cpp's downloadAsFileSaveDialogCallback wrote the
        // export under getJailDocRoot() + <random>/<filename>. Recover the
        // <random> dir (= downloadId) and the WSD-side relative URL from the
        // payload, then drive the standard browser download flow.
        std::string filePath;
        try
        {
            filePath = Poco::URI(payload).getPath();
        }
        catch (const std::exception& exc)
        {
            LOG_ERR("Bad export payload [" << payload << "]: " << exc.what());
            sendTextFrameAndLogError("error: cmd=exportas kind=saveasfailed");
            return;
        }
        const std::string jailDoc = getJailDocRoot();
        if (filePath.compare(0, jailDoc.size(), jailDoc) != 0)
        {
            LOG_ERR("Export payload [" << payload << "] not under jail doc root ["
                                       << jailDoc << ']');
            sendTextFrameAndLogError("error: cmd=exportas kind=saveasfailed");
            return;
        }
        const std::string urlInJail = filePath.substr(jailDoc.size());
        const auto sep = urlInJail.find('/');
        if (sep == std::string::npos)
        {
            LOG_ERR("Export payload [" << payload << "] missing tmp dir component");
            sendTextFrameAndLogError("error: cmd=exportas kind=saveasfailed");
            return;
        }
        const std::string downloadId = urlInJail.substr(0, sep);
        const std::string filename = urlInJail.substr(sep + 1);

        // Poco::URI(payload).getPath() above returned the decoded path, so
        // urlInJail and filename may contain literal spaces (and other
        // characters that need encoding). Both downstream protocol messages
        // are space-delimited — the wsd-side handlers re-decode via
        // Uri::decode() — so re-encode before embedding them.
        std::string encodedUrlInJail, encodedFilename;
        Poco::URI::encode(urlInJail, "", encodedUrlInJail);
        Poco::URI::encode(filename, "", encodedFilename);

        // Register download id -> URL mapping in the DocumentBroker
        const std::string docBrokerMessage = "registerdownload: downloadid=" + downloadId
                                             + " url=" + encodedUrlInJail + " clientid=" + getId()
                                             + " source=export";
        _docManager->sendFrame(docBrokerMessage);
        sendTextFrame("downloadas: downloadid=" + downloadId
                      + " port=" + std::to_string(ClientPortNumber) + " id=export filename="
                      + encodedFilename);
#else
        // CODA-W / CODA-Q / CODA-M / Android: hand the exported file URL to JS,
        // which forwards it to the platform's native message handler for
        // presenting a save dialog to the user (Win32 IFileSaveDialog,
        // QFileDialog, NSSavePanel, Android SAF).
        sendTextFrame("exportfile: url=" + payload);
#endif
        break;
    }
    case COKitCallbackType::A11Y_FOCUS_CHANGED:
    {
        sendTextFrame("a11yfocuschanged: " + payload);
        break;
    }
    case COKitCallbackType::A11Y_CARET_CHANGED:
    {
        sendTextFrame("a11ycaretchanged: " + withInputSequence(payload));
        break;
    }
    case COKitCallbackType::A11Y_TEXT_SELECTION_CHANGED:
    {
        sendTextFrame("a11ytextselectionchanged: " + withInputSequence(payload));
        break;
    }
    case COKitCallbackType::A11Y_FOCUSED_CELL_CHANGED:
    {
        sendTextFrame("a11yfocusedcellchanged: " + payload);
        break;
    }
    case COKitCallbackType::COLOR_PALETTES:
        sendTextFrame("colorpalettes: " + payload);
        break;
    case COKitCallbackType::A11Y_EDITING_IN_SELECTION_STATE:
    {
        sendTextFrame("a11yeditinginselectionstate: " + payload);
        break;
    }
    case COKitCallbackType::A11Y_SELECTION_CHANGED:
    {
        sendTextFrame("a11yselectionchanged: " + payload);
        break;
    }
    case COKitCallbackType::CORE_LOG:
    {
        sendTextFrame("corelog: " + payload);
        break;
    }
    case COKitCallbackType::TOOLTIP:
    {
        sendTextFrame("tooltip: " + payload);
        break;
    }
    default:
        LOG_ERR("Unknown callback event (" << kitCallbackTypeToString(type) << "): " << payload);
    }
}

void ChildSession::saveLogUiBackground()
{
    LogUiCommands uiLog(*this);
    uiLog.logSaveLoad("savebg", Poco::URI(getJailedFilePath()).getPath(), _logUiSaveBackGroundTimeStart);
}

void LogUiCommands::logLine(LogUiCommandsLine &line, bool isUndoChange)
{
    if (Util::isMobileApp())
        return;

    // log command
    double timeDiffStart = std::chrono::duration<double>(line._timeStart - _session._docManager->getLogUiCmd().getKitStartTimeSec()).count();

    // Load / Save event made by application will reach here.
    // In that case save without real userID
    int userID = _session._viewId;
    if (_session._clientVisibleArea.getWidth() == 0)
        userID = -1;

    std::stringstream strToLog;
    strToLog << "kit=" << _session._docManager->getDocId();
    strToLog << " time=" << std::fixed << std::setprecision(3) << timeDiffStart;
    if (Log::isLogUITimeEnd())
    {
        double timeDiffEnd = std::chrono::duration<double>(line._timeEnd - line._timeStart).count();
        strToLog << " dur=" << std::fixed << std::setprecision(3) << timeDiffEnd;
    }
    strToLog << " user=" << userID;
    if (!isUndoChange)
    {
        strToLog << " rep=" << line._repeat;
        strToLog << " cmd:" << line._cmd;
        if (line._subCmd != "")
            strToLog << " " << line._subCmd;
    }
    else
    {
        int changeRep=line._undoChange > 0 ? line._undoChange : -line._undoChange;
        strToLog << " rep=" << changeRep;
        strToLog << " undo-count-change:";
        if (line._undoChange > 0)
            strToLog << "+1";
        else
            strToLog << "-1";

        if (line._cmd == "uno" && (line._subCmd == ".uno:Undo" || line._subCmd == ".uno:Redo"))
        {
            strToLog << " " << line._subCmd;
        }
    }

    _session._docManager->getLogUiCmd().logUiCmdLine(userID, strToLog.str());

    if (!isUndoChange && line._undoChange != 0)
    {
        logLine(line, true);
    }
}

void LogUiCommands::logSaveLoad(std::string cmd, const std::string & path, std::chrono::steady_clock::time_point timeStart)
{
    if (Util::isMobileApp())
        return;

    LogUiCommandsLine uiLogLine;
    uiLogLine._timeStart = timeStart;
    uiLogLine._timeEnd = std::chrono::steady_clock::now();
    uiLogLine._repeat = 1;
    uiLogLine._cmd = std::move(cmd);

    std::size_t size = 0;
    const auto st = FileUtil::Stat(path);
    if (st.exists() && st.good())
    {
        size = st.size();
    }

    std::set<std::string> fileExtensions = { "sxw", "odt", "fodt", "sxc", "ods", "fods", "sxi", "odp", "fodp", "sxd", "odg", "fodg", "doc", "xls", "ppt", "docx", "xlsx", "pptx" };
    std::string extension = Poco::Path(path).getExtension();
    if (fileExtensions.find(extension) == fileExtensions.end())
        extension = "unknown";

    std::stringstream strToLog;
    strToLog << "size=" << size;
    strToLog << " ext=" << extension;

    uiLogLine._subCmd = strToLog.str();

    logLine(uiLogLine);
}

LogUiCommands::LogUiCommands(ChildSession& session, const StringVector* tokens)
    : _session(session), _tokens(tokens)
{
    if (Util::isMobileApp())
        return;

    if (_session._isDocLoaded)
        _document = session.getLOKitDocument();
}

LogUiCommands::~LogUiCommands()
{
    if (Util::isMobileApp())
        return;

    auto document = _document.lock();
    if (!document)
        return;
    if (!Log::isLogUIEnabled() || _session._clientVisibleArea.getWidth() == 0)
        return;
    if (_tokens->empty() || _cmdToLog.find((*_tokens)[0]) == _cmdToLog.end())
        return;
    int& lineCount = _session._lastUiCmdLinesLoggedCount;
    LogUiCommandsLine& line0 = _session._lastUiCmdLinesLogged[0];
    LogUiCommandsLine& line1 = _session._lastUiCmdLinesLogged[1];
    std::string actCmd;
    std::string actSubCmd;
    bool commandHandled = false;
    // drop, or modify some of the commands
    if (_tokens->equals(0, "key"))
    {
        // Do not log key release
        if (_tokens->equals(1, "type=up"))
            return;
        if (_tokens->equals(2, "char=0"))
        {
            uint32_t keyCode=0;
            (void)_tokens->getUInt32(3,"key",keyCode);
            actSubCmd.clear();
            if (keyCode & 8192)
                actSubCmd += "ctrl-";
            if (keyCode & 4096)
                actSubCmd += "shft-";
            keyCode &= 4095;
            if (keyCode >= 1024 && keyCode <= 1031)
            {
                // arrow keys = 1024-1027  home/end = 1028-1029  page up/down = 1030-1031
                const std::vector<std::string> navigationKeys = {"down","up","left","right","home","end","page-up","page-down"};
                actCmd = "key";
                actSubCmd += navigationKeys[keyCode-1024];
            }
            else
            {
                return;
            }
        }
        else
        {
            // if char!=0, this is probably a textinput key
            actCmd = "textinput";
        }
    }
    else if (_tokens->equals(0, "uno"))
    {
        if ( std::find_if(_unoCmdToNotLog.begin(), _unoCmdToNotLog.end(), [this](std::string const &S) { return (*_tokens)[1].starts_with(S); }) != _unoCmdToNotLog.end() )
            return;
        actCmd = (*_tokens)[0];
        actSubCmd = (*_tokens)[1];
        std::size_t pos = actSubCmd.find_first_of ('?');
        if (pos != std::string::npos) {
            actSubCmd = actSubCmd.substr (0,pos);
        }
    }
    else if (_tokens->equals(0, "mouse"))
    {
        actCmd = (*_tokens)[0];
        if ((*_tokens)[1].starts_with("type="))
        {
            actSubCmd = (*_tokens)[1].substr(5);

            // If it is a buttonup and we have a saved buttondown, than exchange it to click
            if (actSubCmd == "buttonup" && lineCount > 0
                && _session._lastUiCmdLinesLogged[lineCount - 1]._cmd == "mouse"
                && _session._lastUiCmdLinesLogged[lineCount - 1]._subCmd == "buttondown")
            {
                if (lineCount == 1)
                {
                    line0._subCmd = "click";
                    commandHandled = true;
                }
                else
                {
                    // drop the previous "buttondown", and change the actual to click
                    lineCount = 1;
                    actSubCmd = "click";
                    // If "buttondown" generated an undo state change, we should save it too.
                    line0._undoChange += line1._undoChange;
                }
            }
        }
        else
        {
            actSubCmd = (*_tokens)[1];
        }
    }
    else
    {
        actCmd = (*_tokens)[0];
    }

    // Here we are sure we want to log this command sometime...
    std::chrono::steady_clock::time_point actTime = std::chrono::steady_clock::now();

    // We have to check if undo-count-change happened because of it
    int undoAct = 0;
    int undoChg = 0;
    std::string undoCountString(document->getCommandValues(".uno:UndoCount"));
    undoAct = !undoCountString.empty() ? atoi(undoCountString.c_str()) : 0;
    // If undo count decrease without an undo .uno:Undo, then it is probably a fake (when cap reached)
    if (_lastUndoCount!=undoAct && (_lastUndoCount<undoAct || actSubCmd == ".uno:Undo"))
    {
        if (undoAct - _lastUndoCount > 0)
            undoChg = 1;
        else
            undoChg = -1;
    }
    if (commandHandled)
    {
        // Now, possible only if a buttonup become click
        line0._undoChange += undoChg;
        line0._timeEnd = actTime;
        return;
    }

    // If there is a Stored command, we check if the new is mergeable
    //  Megre if we can
    //  Log previous and store new command, if we cannot merge
    if (lineCount >= 2)
    {
        // Possible only if, the stored commands are: mouse click + mouse button down
        // but the actual is not a mouse up .. that was handled before
        // We have to log the 1. line, and copy the 2. to the first.
        logLine(line1);
        line0 = line1;
        lineCount = 1;
    }
    if (lineCount > 0)
    {
        // Can we merge?
        if (line0._cmd == actCmd && line0._subCmd == actSubCmd)
        {
            // We can merge. We just change the last stored command
            line0._repeat += 1;
            line0._timeEnd = actTime;
            line0._undoChange += undoChg;
            return;
        }
        else if (line0._cmd == "mouse" && line0._subCmd == "click"
                 && actCmd == "mouse" && actSubCmd == "buttondown")
        {
            // mouse button down after a click, may become 2x click later, do not log it yet
            // Nothing to do here now. (lineCount == 1)
        }
        else
        {
            // We can not merge. We log the last stored command, and continue to store the actual command
            logLine(line0);
            lineCount = 0;
        }
    }
    // Store new command
    LogUiCommandsLine& lineAct = _session._lastUiCmdLinesLogged[lineCount];
    lineAct._cmd = std::move(actCmd);
    lineAct._subCmd = std::move(actSubCmd);
    lineAct._repeat = 1;
    lineAct._undoChange = undoChg;
    lineAct._timeStart = actTime;
    lineAct._timeEnd = actTime;
    lineCount++;

    if (!Log::isLogUIMerged())
    {
        // If we are not to merge the commands, then log the saved command now.
        logLine(line0);
        lineCount = 0;
    }
}


void ChildSession::updateCursorPosition(const std::string &rect)
{
    Util::Rectangle r(rect);
    if (r.getWidth() != 0 && r.getHeight() != 0)
        _cursorPosition = r;
    // else 'EMPTY' eg.
}

void ChildSession::updateCursorPositionJSON(const std::string &rect)
{
    Poco::JSON::Parser parser;
    const Poco::Dynamic::Var result = parser.parse(rect);
    const auto& command = result.extract<Poco::JSON::Object::Ptr>();
    updateCursorPosition(command->get("rectangle").toString());
}

void ChildSession::noteInputSequence(const StringVector& tokens)
{
    int sequence = 0;
    if (getInputSequence(tokens, 0, sequence) && sequence > _inputSequence)
        _inputSequence = sequence;
}

bool ChildSession::answerAppliedInput()
{
    if (!owesAppliedInputAnswer())
        return false;
    _inputSequenceAnswered = _inputSequence;
    return sendTextFrame("inputapplied:" + inputSequenceToken());
}

// Inputs are applied while their messages are handled, and the callbacks they raise are sent after
// the whole batch, each built from the document as the batch left it. So the current sequence
// covers every input a payload reflects.
std::string ChildSession::inputSequenceToken() const
{
    return _inputSequence > 0 ? " inputSequence=" + std::to_string(_inputSequence) : std::string();
}

// The caret payloads are JSON objects, so the sequence is one of their fields. The JSON is compact,
// so the closing brace follows the last value directly. A payload that is not a JSON object is
// returned unchanged.
std::string ChildSession::withInputSequence(const std::string& json) const
{
    if (_inputSequence <= 0)
        return json;
    const size_t close = json.rfind('}');
    if (close == std::string::npos)
        return json;
    const bool empty = close > 0 && json[close - 1] == '{';
    std::string stamped = json;
    stamped.insert(close, (empty ? "\"inputSequence\":" : ",\"inputSequence\":") +
                              std::to_string(_inputSequence));
    return stamped;
}

std::string ChildSession::getZoomPercent(const std::string &payload)
{
    const auto eq = payload.find('=');
    if (eq == std::string::npos || eq + 1 >= payload.size())
        return std::string();

    size_t i = eq + 1;
    while (i < payload.size() && std::isdigit(static_cast<unsigned char>(payload[i])))
        ++i;

    return payload.substr(eq + 1, i - (eq + 1));
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
