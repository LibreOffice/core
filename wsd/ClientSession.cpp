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
 * Implementation of client session handling and message processing.
 * Classes: ClientSession
 */

#include <config.h>

#include "ClientSession.hpp"

#include <common/Anonymizer.hpp>
#include <common/Clipboard.hpp>
#include <common/CommandControl.hpp>
#include <common/Common.hpp>
#include <common/ConfigUtil.hpp>
#include <common/ContainerUtil.hpp>
#include <common/FileExtensions.hpp>
#include <common/HexUtil.hpp>
#include <common/JsonUtil.hpp>
#include <common/LoadCommand.hpp>
#if defined(QTAPP) || defined(MACOSAPP) || defined(_WIN32)
#include <common/SettingsStorage.hpp>
#endif
#include <common/NumUtil.hpp>
#include <common/Log.hpp>
#include <common/MobileApp.hpp>
#include <common/Protocol.hpp>
#include <common/ServerPrivateInfo.hpp>
#include <common/Session.hpp>
#include <common/SettingsSecrets.hpp>
#include <common/TraceEvent.hpp>
#include <common/Util.hpp>
#include <common/VersionStore.hpp>
#include <common/ViewSettings.hpp>
#include <net/HttpHelper.hpp>
#include <net/HttpServer.hpp>
#include <net/WebSocketHandler.hpp>
#include <wsd/wopi/StorageConnectionManager.hpp>
#if !MOBILEAPP
#include <wsd/Admin.hpp>
#endif
#include <wsd/COOLWSD.hpp>
#include <wsd/CollabBroker.hpp>
#include <wsd/DocumentBroker.hpp>
#include <wsd/Extensions.hpp>
#include <wsd/FileServer.hpp>
#if !MOBILEAPP
#include <wsd/HostUtil.hpp>
#include <wsd/LinkAccess.hpp>
#include <wsd/RemoteLink.hpp>
#include <wsd/RemoteDocumentBroker.hpp>
#endif
#if !MOBILEAPP || defined(QTAPP) || defined(MACOSAPP) || defined(_WIN32)
#include <wsd/AIChatSession.hpp>
#endif
#include <wsd/TileDesc.hpp>

#include <common/base64.hpp>

#include <Poco/File.h>
#include <Poco/JSON/Array.h>
#include <Poco/JSON/Parser.h>
#include <Poco/MemoryStream.h>
#include <Poco/Net/HTTPResponse.h>
#include <Poco/Net/MessageHeader.h>
#include <Poco/Net/NameValueCollection.h>
#include <Poco/Path.h>
#include <Poco/StreamCopier.h>
#include <Poco/Timestamp.h>
#include <Poco/URI.h>

#include <limits>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ios>
#include <map>
#include <memory>
#include <numeric>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>

using namespace COOLProtocol;

constexpr float TILES_ON_FLY_MIN_UPPER_LIMIT = 10.0;
constexpr int SYNTHETIC_COOL_PID_OFFSET = 10000000;

/// How many screenfuls beyond its visible area a client is taken to be preloading.
constexpr int TILE_PRELOAD_SCREENS = 2;

std::atomic<std::size_t> ClientSession::MaxSenderQueueBytes = 400 * 1024 * 1024;

/// The heap that each queued message takes whatever its size: the Message object, its list of
/// tokens, the control block of its shared pointer and its slot in the queue. It came to about 520
/// bytes on 64-bit Linux.
constexpr std::size_t SenderQueueMessageOverheadBytes = 512;

#if !MOBILEAPP
/// The most that a client can send, in messages and in bytes, while its messages are set aside.
constexpr std::size_t MaxHeldMessages = 64;
constexpr std::size_t MaxHeldInput = 256 * 1024;
#endif // !MOBILEAPP

namespace
{
/// Closes a WebSocket at once, dropping what it had left to write, and without a close: message.
/// It sends its Close frame with the reason and doesn't wait for the answer. Returns false, and
/// leaves the connection as it is, for any other protocol.
bool closeAtOnce(const std::shared_ptr<ProtocolHandlerInterface>& protocol,
                 const std::string_view reason)
{
    const auto ws = std::dynamic_pointer_cast<WebSocketHandler>(protocol);
    if (!ws)
        return false;

    ws->shutdown(WebSocketHandler::StatusCodes::ENDPOINT_GOING_AWAY, reason,
                 /*hardShutdown=*/true);
    return true;
}
} // namespace

using Poco::Path;

// rotates regularly
const int ClipboardTokenLengthBytes = 16;
// One-time token authorizing a POST to /cool/links, rotated per use.
const int LinkTokenLengthBytes = 32;
// The key a view's media URLs carry, kept for the life of the view.
const int MediaKeyLengthBytes = 32;
// home-use, disabled by default.
const int ProxyAccessTokenLengthBytes = 32;
// The token that lets a new connection take over a view.
constexpr int ReconnectTokenLengthBytes = 32;

namespace
{
std::mutex GlobalSessionMapMutex;
Util::UnorderedStringMap<std::weak_ptr<ClientSession>> GlobalSessionMap;

} // namespace

namespace
{
/// The view that presents to all, as the JSON that follows a slideshowfollow message.
std::string leaderViewIdJSON(const std::shared_ptr<DocumentBroker>& docBroker)
{
    return "{\"viewId\": " + std::to_string(docBroker->getLeaderViewId()) + '}';
}

void clearIfInvalidBrowserSetting(LoadOption option, std::string& value)
{
    if (LoadCommand::isValidBrowserValue(option, value))
        return;

    LOG_WRN("Ignoring the browser setting for the load option ["
            << LoadCommand::getOptionInfo(option).name << "]: its value is not valid");
    value.clear();
}

void logSyntaxErrorDetails(const StringVector& tokens, const std::string& firstLine)
{
    LOG_WRN("Invalid syntax for '" << tokens[0] << "' message: [" << firstLine << ']');
}
}

ClientSession::ClientSession(const std::shared_ptr<ProtocolHandlerInterface>& ws,
                             const std::string& id,
                             const std::shared_ptr<DocumentBroker>& docBroker,
                             const Poco::URI& uriPublic, const bool readOnly,
                             const RequestDetails& requestDetails,
                             const AdditionalFilePocoUris& additionalFileUrisPublic)
    : Session(ws, "ToClient-" + id, id, readOnly)
    , _uriPublic(uriPublic)
    , _additionalFileUrisPublic(additionalFileUrisPublic)
    , _serverURL(requestDetails)
    , _auth(Authorization::create(uriPublic))
    , _tokenRefreshAttempts(0)
    , _clipboardKeys(ClipboardTokenLengthBytes)
    , _reconnectTokens(2 * ReconnectTokenLengthBytes)
    , _mediaKey(Util::rng::getHexString(MediaKeyLengthBytes))
    , _docBroker(docBroker)
    , _lastStateTime(std::chrono::steady_clock::now())
    , _parkedSince()
    , _clientVisibleArea(0, 0, 0, 0)
    , _visibleAreaMode(0)
    , _keyEvents(1)
    , _performanceCounterEpoch(0)
    , _splitX(0)
    , _splitY(0)
    , _clientSelectedMode(0)
    , _tileWidthPixel(0)
    , _tileHeightPixel(0)
    , _tileWidthTwips(0)
    , _tileHeightTwips(0)
    , _clientZoomPercent(0)
    , _restoredLastViewPosition(false)
    , _kitViewId(-1)
    , _canonicalViewId(CanonicalViewId::None)
    , _state(SessionState::DETACHED)
    , _isDocumentOwner(false)
    , _isTextDocument(false)
    , _thumbnailSession(false)
    , _sentAudit(false)
    , _sentBrowserSetting(false)
    , _isConvertTo(false)
    , _isRemoteDocumentConnection(false)
    , _resyncOnNextLoad(false)
    , _nextStatusReattached(false)
    , _firstTileSent(false)
{
    const std::size_t curConnections = ++COOLWSD::NumConnections;
    LOG_INF("ClientSession ctor [" << getName() << "] for URI: ["
                                   << Anonymizer::anonymizeUrl(_uriPublic.toString())
                                   << "], current number of connections: " << curConnections);

    // Emit metadata Trace Events for the synthetic pid used for the Trace Events coming in from the
    // client's cool, and for its dummy thread.
    TraceEvent::emitOneRecordingIfEnabled(
        R"({"name":"process_name","ph":"M","args":{"name":"cool-)" + id + R"("},"pid":)" +
        std::to_string(ProcUtil::getProcessId() + SYNTHETIC_COOL_PID_OFFSET) + ",\"tid\":1},\n");
    TraceEvent::emitOneRecordingIfEnabled(
        R"({"name":"thread_name","ph":"M","args":{"name":"JS"},"pid":)" +
        std::to_string(ProcUtil::getProcessId() + SYNTHETIC_COOL_PID_OFFSET) + ",\"tid\":1},\n");

    _browserSettingsJSON = new Poco::JSON::Object();

#if !MOBILEAPP || defined(QTAPP) || defined(MACOSAPP) || defined(_WIN32)
    _aiChat = std::make_unique<AIChatSession>(*this);
#endif
}

// Can't take a reference in the constructor.
void ClientSession::construct()
{
    std::unique_lock<std::mutex> lock(GlobalSessionMapMutex);
    MessageHandlerInterface::initialize();
    GlobalSessionMap[getId()] = client_from_this();
}

ClientSession::~ClientSession()
{
    const std::size_t curConnections = --COOLWSD::NumConnections;
    LOG_INF("~ClientSession dtor [" << getName() << "], current number of connections: " << curConnections);

    std::unique_lock<std::mutex> lock(GlobalSessionMapMutex);
    GlobalSessionMap.erase(getId());
}

void ClientSession::setState(SessionState newState)
{
    LOG_TRC("transition from " << name(_state) << " to " << name(newState));

    // we can get incoming messages while our disconnection is in transit.
    if (_state == SessionState::WAIT_DISCONNECT)
    {
        if (newState != SessionState::WAIT_DISCONNECT)
            LOG_WRN("Unusual race - attempts to transition from " << name(_state) << " to "
                                                                  << name(newState));
        return;
    }

    switch (newState)
    {
    case SessionState::DETACHED:
        assert(_state == SessionState::DETACHED);
        break;
    case SessionState::LOADING:
        assert(_state == SessionState::DETACHED);
        break;
    case SessionState::LIVE:
        assert(_state == SessionState::LIVE ||
               _state == SessionState::LOADING);
        break;
    case SessionState::WAIT_DISCONNECT:
        assert(_state == SessionState::LOADING ||
               _state == SessionState::LIVE);
        break;
    }
    _state = newState;
    _lastStateTime = std::chrono::steady_clock::now();
}

bool ClientSession::disconnectFromKit()
{
    assert(_state != SessionState::WAIT_DISCONNECT);
    auto docBroker = getDocumentBroker();
    if (docBroker && (_state == SessionState::LIVE || _state == SessionState::LOADING))
    {
        setState(SessionState::WAIT_DISCONNECT);

        // handshake nicely; so wait for 'disconnected'
        LOG_TRC("Sending 'disconnect' command to session " << getId());
        docBroker->forwardToChild(client_from_this(), "disconnect");

        return false;
    }

    return true; // just get on with it
}

// Allow 20secs for the clipboard and disconnection to come.
bool ClientSession::staleWaitDisconnect(const std::chrono::steady_clock::time_point now)
{
    return _state == SessionState::WAIT_DISCONNECT &&
           (now - _lastStateTime) >= std::chrono::seconds(20);
}

void ClientSession::rotateClipboardKey(bool notifyClient)
{
    if (_state == SessionState::WAIT_DISCONNECT)
        return;

    _clipboardKeys.rotate();
    LOG_TRC("Clipboard key on [" << getId() << "] set to " << _clipboardKeys.getCurrent() <<
            " last was " << _clipboardKeys.getPrevious());
    if (notifyClient)
        sendTextFrame("clipboardkey: " + _clipboardKeys.getCurrent());
}

void ClientSession::rotateLinkToken(bool notifyClient)
{
    if (_state == SessionState::WAIT_DISCONNECT)
        return;

    // A fresh hard-to-guess token. The previous one, if any, stops being
    // accepted, so an accepted POST cannot be replayed.
    _linkToken = Util::rng::getHexString(LinkTokenLengthBytes);
    if (notifyClient)
        sendTextFrame("linktoken: " + _linkToken);
}

void ClientSession::rotateReconnectToken(bool notifyClient)
{
    // A parked view keeps its tokens, so the browser's token still matches when it comes back.
    if (!isReconnectable() || _state == SessionState::WAIT_DISCONNECT || isParked())
        return;

    _reconnectTokens.rotate();
    if (notifyClient)
        sendTextFrame("reconnecttoken: " + _reconnectTokens.getCurrent());
}

std::string ClientSession::getClipboardURI(bool encode)
{
    if (_wopiFileInfo && _wopiFileInfo->getDisableCopy())
        return std::string();

    return createPublicURI("clipboard", _clipboardKeys.getCurrent(), encode);
}

std::string ClientSession::createMediaURI(const std::string& subPath, const std::string& id)
{
    return createPublicURI(subPath, id, /*encode=*/false, "&MediaKey=" + _mediaKey);
}

std::string ClientSession::createPublicURI(const std::string& subPath, const std::string& tag, bool encode,
                                           const std::string& query)
{
    Poco::URI wopiSrc = getDocumentBroker()->getPublicUri();
    wopiSrc.setQueryParameters(Poco::URI::QueryParameters());

    const std::string encodedFrom = Uri::encode(wopiSrc.toString());

    const std::string path = "/cool/" + subPath + "?WOPISrc=" + encodedFrom +
                             "&ServerId=" + Util::getProcessIdentifier() +
                             "&ViewId=" + std::to_string(getKitViewId()) +
                             "&Tag=" + Uri::encode(tag) + query;

    std::string meta;
#if MOBILEAPP && defined(_WIN32)
    // The Windows app serves media from an https host of its own, see CODA_MEDIA_HOST.
    if (subPath == "media" || subPath == "mediavtt")
        meta = "https://" + std::string(CODA_MEDIA_HOST) + path;
    else
#endif
        meta = _serverURL.getSubURLForEndpoint(path);

#if !MOBILEAPP
    const std::string routeToken = COOLWSD::getRouteToken();
    if (!routeToken.empty())
        meta += "&RouteToken=" + routeToken;
#endif // !MOBILEAPP

    if (!encode)
        return meta;

    return Uri::encode(meta);
}

bool ClientSession::matchesClipboardKeys(const std::string &/*viewId*/, const std::string &tag)
{
    if (tag.empty())
    {
        LOG_ERR("Invalid, empty clipboard tag");
        return false;
    }

    // FIXME: check viewId for paranoia if we can.
    return _clipboardKeys.matches(tag);
}

void ClientSession::handleClipboardRequest(DocumentBroker::ClipboardRequest     type,
                                           const std::shared_ptr<StreamSocket> &socket,
                                           const std::string                   &tag,
                                           const std::string                   &clipFile,
                                           const std::shared_ptr<FileUtil::OwnedFile>& stagedClipFile)
{
    // Move the socket into our DocBroker.
    auto docBroker = getDocumentBroker();
    docBroker->addSocketToPoll(socket);

    if (_state == SessionState::WAIT_DISCONNECT)
    {
        LOG_TRC("Clipboard request " << tag << " for disconnecting session");
        if (DocumentBroker::handlePersistentClipboardRequest(type, socket, tag, false))
            return; // the getclipboard already completed.
        if (type == DocumentBroker::CLIP_REQUEST_SET)
        {
            if (!Util::isMobileApp())
                HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket);
        }
        else // will be handled during shutdown
        {
            LOG_TRC("Clipboard request " << tag << " queued for shutdown");
            _clipSockets.push_back(socket);
        }
    }

    std::string specific = DocumentBroker::getClipboardMimeTypes(type);
    if (!specific.empty())
        specific = " mimetype=" + specific;

    if (type != DocumentBroker::CLIP_REQUEST_SET)
    {
        if (_wopiFileInfo && _wopiFileInfo->getDisableCopy())
        {
            // Unsupported clipboard request.
            LOG_ERR("Unsupported Clipboard Request from socket #" << socket->getFD()
                                                                  << ". Terminating connection.");

            HttpHelper::sendErrorAndShutdown(http::StatusCode::Forbidden, socket);
            return;
        }

        LOG_TRC("Session [" << getId() << "] sending getclipboard name=" << tag << specific);
        docBroker->forwardToChild(client_from_this(), "getclipboard name=" + tag + specific);
        _clipSockets.push_back(socket);
    }
    else // REQUEST_SET
    {
        LOG_TRC("Session [" << getId() << "] sending setclipboard");
#if MOBILEAPP
        (void)stagedClipFile;
#endif
        if (!clipFile.empty())
        {
            std::string preProcessedClipFile = clipFile + ".preproc";
            std::ofstream ofs(preProcessedClipFile, std::ofstream::out);
            std::ifstream ifs(clipFile, std::ifstream::in);
            bool preProcesed = preProcessSetClipboardPayload(ifs, ofs);
            ifs.close();
            ofs.close();

            if (!preProcesed)
                FileUtil::removeFile(preProcessedClipFile);
            else
            {
                if (::rename(preProcessedClipFile.c_str(), clipFile.c_str()) < 0)
                {
                    LOG_SYS("Failed to rename [" << preProcessedClipFile << "] to [" << clipFile << ']');
                    FileUtil::removeFile(preProcessedClipFile);
                }
                else
                {
                    LOG_TRC("Renamed [" << preProcessedClipFile << "] to [" << clipFile << ']');
                }
            }

#if !MOBILEAPP
            ifs.open(clipFile, std::ifstream::in);
            if (ifs.get() == '{')
            {
                ifs.seekg(0, std::ios_base::beg);

                // We got JSON, extract the URL and the UNO command name.
                Poco::JSON::Object::Ptr json;

                Poco::JSON::Parser parser;
                try
                {
                    const Poco::Dynamic::Var result = parser.parse(ifs);
                    json = result.extract<Poco::JSON::Object::Ptr>();
                }
                catch (const Poco::JSON::JSONException& exception)
                {
                    LOG_WRN("parseJSON: failed to parse '" << clipFile << "': '" << exception.what() << "'");
                }

                ifs.close();

                if (json)
                {
                    std::string url;
                    JsonUtil::findJSONValue(json, "url", url);
                    std::string commandName;
                    JsonUtil::findJSONValue(json, "commandName", commandName);
                    if (commandName != ".uno:PasteSpecial")
                        commandName = ".uno:Paste";
                    http::Session::FinishedCallback finishedCallback =
                        [selfWeak = weak_from_this(), this, commandName=std::move(commandName),
                         docBroker, clipFile, tag, stagedClipFile](const std::shared_ptr<http::Session>& session)
                    {
                        std::shared_ptr<MessageHandlerInterface> selfLifecycle = selfWeak.lock();
                        if (!selfLifecycle)
                        {
                            LOG_ERR_S("Session that requested: " << clipFile << " has already ended.");
                            if (UnitWSD::isUnitTesting())
                                UnitWSD::get().onClipboardDownloadSessionGone();
                            return;
                        }

                        const std::shared_ptr<const http::Response> httpResponse =
                            session->response();
                        if (httpResponse->statusLine().statusCode() != http::StatusCode::OK)
                        {
                            LOG_ERR("Clipboard download request failed");
                            return;
                        }

                        // Check if this is likely produced by us.
                        std::string clipboardHeader = httpResponse->get("X-COOL-Clipboard");
                        if (clipboardHeader != "true")
                        {
                            LOG_ERR("Clipboard response is missing the required 'X-COOL-Clipboard: true' header");
                            return;
                        }

                        std::ifstream stream(clipFile, std::ifstream::in);
                        const bool ownFormat = ClipboardData::isOwnFormat(stream);
                        stream.close();
                        if (ownFormat)
                        {
                            if (forwardSetClipboard(*docBroker, clipFile))
                                docBroker->forwardToChild(client_from_this(), "uno " + commandName);
                            else
                                LOG_ERR("Downloaded clipboard [" << tag << "] could not be passed on");
                        }
                        else
                        {
                            LOG_ERR("Clipboard download: unexpected data format");
                            return;
                        }
                    };

                    if (UnitWSD::isUnitTesting())
                        UnitWSD::get().filterClipboardDownloadURL(url);

                    std::string scheme, clipHost, clipPort, pathAndQuery;
                    if (!net::parseUri(url, scheme, clipHost, clipPort, pathAndQuery))
                    {
                        LOG_ERR("Malformed clipboard download URL [" << url << ']');
                        pathAndQuery.clear();
                    }
                    // Any service_root may come before it, so only the end of the path is fixed.
                    const std::string_view clipPath =
                        std::string_view(pathAndQuery).substr(0, pathAndQuery.find_first_of("?#"));
                    if (clipPath.ends_with("/cool/clipboard"))
                    {
                        std::shared_ptr<http::Session> httpSession = http::Session::create(url);
                        if (httpSession)
                        {
                            httpSession->setFinishedHandler(std::move(finishedCallback));

                            http::Session::ConnectFailCallback connectFailCallback = [this, url = std::move(url)](const std::shared_ptr<http::Session>& /* session */)
                            {
                                LOG_ERR(
                                    "Failed to start an async clipboard download request with URL ["
                                    << url << ']');
                            };
                            httpSession->setConnectFailHandler(std::move(connectFailCallback));
                            http::Request httpRequest(std::move(pathAndQuery));
                            httpSession->asyncRequest(httpRequest, docBroker->getPoll());

                            if (UnitWSD::isUnitTesting())
                                UnitWSD::get().onClipboardDownloadRequest(httpSession);

                            const std::shared_ptr<http::Response> httpResponse = httpSession->response();
                            httpResponse->saveBodyToFile(clipFile);
                        }
                        else
                        {
                            LOG_ERR("Failed to create clipboard request with URL [" << url << ']');
                        }
                    }
                    else
                    {
                        LOG_ERR("Clipboard download URL ["
                                << url << "] does not look like a clipboard one");
                    }
                }
            }
            else
#endif
            {
                // List of mimetype-size-data tuples, pass that over as-is.
                if (!forwardSetClipboard(*docBroker, clipFile))
                {
                    HttpHelper::sendErrorAndShutdown(http::StatusCode::InternalServerError, socket);
                    return;
                }
            }

            // FIXME: work harder for error detection ?
            http::Response httpResponse(http::StatusCode::OK);
            httpResponse.setContentLength(0);
            httpResponse.set("Connection", "close");
            socket->send(httpResponse);
            socket->asyncShutdown();
        }
        else
        {
            LOG_DBG("clipboardcontent produced no output in '" << clipFile << "'");
            if (!Util::isMobileApp())
                HttpHelper::sendErrorAndShutdown(http::StatusCode::BadRequest, socket);
        }
    }
}

bool ClientSession::forwardSetClipboard(DocumentBroker& docBroker, const std::string& clipFile)
{
    std::string kitClipFile = clipFile;
#if !MOBILEAPP
    if (!Util::isMobileApp())
    {
        kitClipFile = docBroker.moveFileIntoJail(
            clipFile, JAILED_DOCUMENT_ROOT + std::string("clipboards/") +
                          Poco::Path(clipFile).getFileName());
        if (kitClipFile.empty())
            return false;
    }
#endif
    docBroker.forwardToChild(client_from_this(), "setclipboard name=" + kitClipFile, true);
    return true;
}

bool ClientSession::removeTileOnFly(TileWireId wireId)
{
    auto iter = std::find_if(_tilesOnFly.begin(), _tilesOnFly.end(),
    [wireId](const std::pair<TileWireId, std::chrono::steady_clock::time_point>& curTile)
    {
        return curTile.first == wireId;
    });

    if (iter != _tilesOnFly.end())
    {
        _tilesOnFly.erase(iter);
        return true;
    }
    return false;
}

void ClientSession::onTileProcessed(TileWireId wireId)
{
    if (!removeTileOnFly(wireId))
        LOG_INF("Tileprocessed message with an unknown wire-id '" << wireId << "' from session " << getId());
}

namespace
{
/// The type a video is served with, by the extension of its file: WebM and Ogg have their own
/// types and every other video is video/mp4. A browser told video/mp4 reads the container from
/// the file itself, so a QuickTime or Matroska file holding H.264 plays under that type too.
std::string videoMimeTypeOf(const std::string& url)
{
    std::string extension = Poco::Path(url).getExtension();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    if (extension == "webm")
        return "video/webm";
    if (extension == "ogv")
        return "video/ogg";
    return "video/mp4";
}
} // namespace

#if !MOBILEAPP
namespace
{
std::shared_ptr<http::Session>
makeSignatureActionSession(std::shared_ptr<ClientSession> clientSession,
                           std::string commandName, const std::string& requestUrl)
{
    // Create the session and set a finished callback
    std::shared_ptr<http::Session> httpSession = http::Session::create(requestUrl);
    if (!httpSession)
    {
        LOG_WRN("SignatureAction: failed to create HTTP session");
        return nullptr;
    }

    http::Session::FinishedCallback finishedCallback =
        [clientSession = std::move(clientSession),
         commandName = std::move(commandName)](const std::shared_ptr<http::Session>& session)
    {
        const std::shared_ptr<const http::Response> httpResponse = session->response();
        Poco::JSON::Object::Ptr resultArguments = new Poco::JSON::Object();
        resultArguments->set("commandName", commandName);

        bool ok = httpResponse->statusLine().statusCode() == http::StatusCode::OK;
        resultArguments->set("success", ok);

        const std::string& responseBody = httpResponse->getBody();
        Poco::JSON::Object::Ptr responseBodyObject = new Poco::JSON::Object();
        if (!JsonUtil::parseJSON(responseBody, responseBodyObject))
        {
            LOG_WRN("SignatureAction: failed to parse response body as JSON");
            return;
        }
        resultArguments->set("result", responseBodyObject);

        std::ostringstream oss;
        resultArguments->stringify(oss);
        std::string result = "unocommandresult: " + oss.str();
        clientSession->sendTextFrame(result);
    };
    httpSession->setFinishedHandler(std::move(finishedCallback));
    return httpSession;
}

/// The most redirects followed to download the document to compare against.
constexpr int CompareRedirectLimit = 5;

/// True when coolwsd downloads the document to compare against from this URL: an http or https
/// URL with the same scheme, host and port as the URL of the document, documentUri, on an allowed
/// WOPI host.
bool isCompareDownloadUrl(const Poco::URI& uri, const Poco::URI& documentUri)
{
    const std::string scheme = Util::toLower(uri.getScheme());
    return (scheme == "http" || scheme == "https") &&
           scheme == Util::toLower(documentUri.getScheme()) &&
           Util::iequal(uri.getHost(), documentUri.getHost()) &&
           uri.getPort() == documentUri.getPort() &&
           HostUtil::allowedWopiHost(uri.getHost(), uri.getPort());
}

/// The extension of a file name, with its dot, when it is one to ten letters and digits. Empty
/// otherwise.
std::string fileExtension(const std::string& fileName)
{
    const std::string extension = Poco::Path(fileName).getExtension();
    if (extension.empty() || extension.size() > 10 ||
        !std::all_of(extension.begin(), extension.end(),
                     [](unsigned char c) { return std::isalnum(c); }))
    {
        return std::string();
    }

    return '.' + extension;
}

/// The extension of the downloaded document: the one of the file name the server gives in
/// Content-Disposition, or else the one at the end of the path of the URL.
std::string downloadedFileExtension(const http::Response& response, const Poco::URI& uri)
{
    const std::string disposition = response.get("Content-Disposition");
    if (!disposition.empty())
    {
        std::string label;
        Poco::Net::NameValueCollection parameters;
        Poco::Net::MessageHeader::splitParameters(disposition, label, parameters);
        const std::string extension = fileExtension(parameters.get("filename", ""));
        if (!extension.empty())
            return extension;
    }

    return fileExtension(uri.getPath());
}
} // namespace

bool ClientSession::handleSignatureAction(const StringVector& tokens)
{
    // Make the HTTP session: this requires an URL
    Poco::JSON::Object::Ptr serverPrivateInfoObject = new Poco::JSON::Object();
    if (!JsonUtil::parseJSON(getServerPrivateInfo(), serverPrivateInfoObject))
    {
        LOG_WRN("SignatureAction: failed to parse server private info as JSON");
        return false;
    }
    std::string requestUrl;
    JsonUtil::findJSONValue(serverPrivateInfoObject, "ESignatureBaseUrl", requestUrl);
    std::string commandName = tokens[1];
    if (commandName == ".uno:PrepareSignature")
    {
        requestUrl += "/api/signatures/prepare-files-for-signing";
    }
    else if (commandName == ".uno:DownloadSignature")
    {
        requestUrl += "/api/signatures/download-signed-file";
    }
    std::shared_ptr<http::Session> httpSession =
        makeSignatureActionSession(client_from_this(), std::move(commandName), requestUrl);
    if (!httpSession)
    {
        return false;
    }

    // Make the request: this requires a JSON body, where we set the secret
    std::string commandArguments = tokens.cat(' ', 2);
    Poco::JSON::Object::Ptr commandArgumentsObject;
    if (!JsonUtil::parseJSON(commandArguments, commandArgumentsObject))
    {
        LOG_WRN("SignatureAction: failed to parse arguments as JSON");
        return false;
    }
    Poco::JSON::Object::Ptr requestBodyObject = commandArgumentsObject->getObject("body");
    if (!requestBodyObject)
    {
        LOG_WRN("SignatureAction: no body in arguments");
        return false;
    }
    std::string secret;
    JsonUtil::findJSONValue(serverPrivateInfoObject, "ESignatureSecret", secret);
    requestBodyObject->set("secret", secret);
    std::stringstream oss;
    requestBodyObject->stringify(oss);
    http::Request httpRequest(Poco::URI(requestUrl).getPathAndQuery());
    httpRequest.setVerb(http::Request::VERB_POST);
    httpRequest.setBody(oss.str(), "application/json");
    std::shared_ptr<DocumentBroker> docBroker = getDocumentBroker();
    httpSession->asyncRequest(httpRequest, docBroker->getPoll());
    return true;
}

bool ClientSession::handleCompareDocumentsUrl(const std::string& firstLine,
                                              const StringVector& tokens,
                                              const std::shared_ptr<DocumentBroker>& docBroker)
{
    std::string name;
    if (tokens.size() != 3 || !getTokenString(tokens[1], "name", name))
        return forwardToChild(firstLine, docBroker);

    Poco::URI uri;
    try
    {
        uri = Poco::URI(Uri::decode(name));
    }
    catch (const Poco::Exception& exc)
    {
        LOG_WRN("The URL of the document to compare against is malformed: " << exc.displayText());
        return forwardToChild(firstLine, docBroker);
    }

    // The kit fetches a URL on any host other than the WOPI host of the document.
    // The engine refuses to compare in a read-only view, so that view downloads nothing here.
    if (isReadOnly() || !isCompareDownloadUrl(uri, getPublicUri()))
        return forwardToChild(firstLine, docBroker);

    downloadCompareDocument(uri, CompareRedirectLimit);
    return true;
}

void ClientSession::downloadCompareDocument(const Poco::URI& uri, int redirectLimit)
{
    const std::shared_ptr<DocumentBroker> docBroker = getDocumentBroker();
    if (!docBroker)
        return;

    const std::string stagedName = "compare-" + Util::rng::getHexString(16);
    const std::string stagedPath = docBroker->newStagingPath();
    if (!FileUtil::checkDiskSpace(Poco::Path(stagedPath).parent().toString()))
    {
        LOG_ERR("Low disk space to download the document to compare against");
        sendTextFrameAndLogError("error: cmd=insertfile kind=failure");
        return;
    }

    // The proof is over the access_token in the URL, which is empty when the URL has none, as a
    // WOPI host that checks the proof reads it from the URL.
    std::string accessToken;
    for (const auto& param : uri.getQueryParameters())
    {
        if (param.first == "access_token")
            accessToken = param.second;
    }

    const std::string uriAnonym = Anonymizer::anonymizeUrl(uri.toString());
    http::Session::FinishedCallback finishedCallback =
        [selfWeak = weak_from_this(), this, uri, redirectLimit, stagedName, stagedPath,
         uriAnonym](const std::shared_ptr<http::Session>& session)
    {
        std::shared_ptr<MessageHandlerInterface> selfLifecycle = selfWeak.lock();
        const std::shared_ptr<DocumentBroker> broker =
            selfLifecycle ? getDocumentBroker() : nullptr;
        if (!broker)
        {
            LOG_WRN_S("The session that asked to compare against [" << uriAnonym << "] has ended");
            FileUtil::removeFile(stagedPath);
            return;
        }

        const std::shared_ptr<const http::Response> httpResponse = session->response();
        const http::StatusCode statusCode = httpResponse->statusLine().statusCode();
        // A redirect needs only its status line and Location header, so its body may end when
        // the connection closes.
        if (http::isRedirectStatusCode(statusCode) && redirectLimit > 0)
        {
            FileUtil::removeFile(stagedPath);

            Poco::URI target(uri);
            try
            {
                target.resolve(httpResponse->get("Location"));
            }
            catch (const Poco::Exception& exc)
            {
                LOG_ERR("The redirect from [" << uriAnonym
                                              << "] is malformed: " << exc.displayText());
                sendTextFrameAndLogError("error: cmd=insertfile kind=failure");
                return;
            }

            LOG_INF("The document to compare against at ["
                    << uriAnonym << "] is redirected to ["
                    << Anonymizer::anonymizeUrl(target.toString()) << ']');

            // The proof headers go only to the WOPI host of the document, and the kit fetches
            // from any other host.
            if (isCompareDownloadUrl(target, getPublicUri()))
                downloadCompareDocument(target, redirectLimit - 1);
            else
                forwardToChild("insertfile name=" + Uri::encode(target.toString()) +
                                   " type=comparedocumentsurl",
                               broker);
            return;
        }

        if (httpResponse->state() != http::Response::State::Complete ||
            statusCode != http::StatusCode::OK)
        {
            LOG_ERR("Failed to download the document to compare against from ["
                    << uriAnonym << "]: " << httpResponse->statusLine().reasonPhrase());
            FileUtil::removeFile(stagedPath);
            sendTextFrameAndLogError("error: cmd=insertfile kind=failure");
            return;
        }

        // The engine detects the type of the file from its extension as well as its content.
        const std::string fileName = stagedName + downloadedFileExtension(*httpResponse, uri);
        if (!broker->moveToInsertFile(stagedPath, fileName))
        {
            FileUtil::removeFile(stagedPath);
            sendTextFrameAndLogError("error: cmd=insertfile kind=failure");
            return;
        }

        forwardToChild("insertfile name=" + fileName + " type=comparedocuments", broker);
    };

    LOG_DBG("Downloading the document to compare against from [" << uriAnonym << ']');
    std::shared_ptr<http::Session> httpSession = StorageConnectionManager::getWopiHttpSession(uri);
    httpSession->setFinishedHandler(std::move(finishedCallback));
    const http::Request httpRequest =
        StorageConnectionManager::createProofSignedRequest(uri, accessToken);
    if (!httpSession->asyncRequest(httpRequest, docBroker->getPoll()))
    {
        FileUtil::removeFile(stagedPath);
        sendTextFrameAndLogError("error: cmd=insertfile kind=failure");
        return;
    }

    httpSession->response()->saveBodyToFile(stagedPath);
    httpSession->response()->setBodySizeLimit(StorageConnectionManager::getMaxFileSize());
}

namespace
{
/// The most linked files of a document that are asked for, and the longest path of one, as both
/// come out of the content of the document.
constexpr std::size_t MaxLinkedFiles = 64;
constexpr std::size_t MaxLinkedFilePathLength = 1024;

/// Whether a time the storage gave for a linked file is of the expected syntax: short, and no
/// space or control character, as the time goes to the kit in a command.
bool isValidLinkedFileTime(std::string_view time)
{
    constexpr std::size_t MaxLength = 64;
    return time.size() <= MaxLength &&
           std::none_of(time.begin(), time.end(),
                        [](unsigned char c) { return c <= 0x20 || c == 0x7f; });
}

/// The state of a linked file the storage answered for with status.
std::string linkedFileState(const unsigned status)
{
    switch (static_cast<http::StatusCode>(status))
    {
        case http::StatusCode::OK:
            return "available";
        case http::StatusCode::NotFound:
            return "missing";
        case http::StatusCode::Unauthorized:
        case http::StatusCode::Forbidden:
            return "noaccess";
        default:
            return "failed";
    }
}

/// Whether the storage is asked for a linked file by this path: one relative to the document, as
/// the storage resolves it against the folder of the document. A path from the root, and a URL or
/// a drive, which name a file wherever the document is, are not asked for.
bool isRelativeLinkPath(const std::string& path)
{
    if (path.empty() || path.size() > MaxLinkedFilePathLength ||
        path.find('\0') != std::string::npos || path[0] == '/' || path[0] == '\\')
        return false;

    const std::size_t colon = path.find(':');
    if (colon == std::string::npos || colon == 0 || !std::isalpha(static_cast<unsigned char>(path[0])))
        return true;
    for (std::size_t i = 1; i < colon; ++i)
    {
        const unsigned char c = static_cast<unsigned char>(path[i]);
        if (!std::isalnum(c) && c != '+' && c != '-' && c != '.')
            return true;
    }
    return false;
}
}

bool ClientSession::forwardWithoutJailUrls(const std::shared_ptr<Message>& payload)
{
    // The URLs the kit gives name files in the jail, which the client has no business knowing;
    // it knows the files by their paths relative to the document.
    const std::string message(payload->data().data(), payload->size());
    const std::size_t jsonStart = message.find('{');
    Poco::JSON::Object::Ptr object;
    if (jsonStart == std::string::npos || !JsonUtil::parseJSON(message.substr(jsonStart), object))
        return forwardToClient(payload);

    object->remove("url");
    const Poco::JSON::Array::Ptr links = object->getArray("links");
    for (std::size_t i = 0; links && i < links->size(); ++i)
    {
        Poco::JSON::Object::Ptr link = JsonUtil::getObject(links, i);
        if (link)
            link->remove("url");
    }

    std::ostringstream oss;
    oss << message.substr(0, jsonStart);
    object->stringify(oss);
    return forwardToClient(std::make_shared<Message>(oss.str(), Message::Dir::Out));
}

void ClientSession::askLinkedFilesList(LinkedFilesListRequest request,
                                       const std::shared_ptr<DocumentBroker>& docBroker)
{
    // A request the server makes that is still waiting for the same list is not made twice, so
    // a client that repeats a check or a refresh does not make the storage asked again and again.
    if (request.purpose != LinkedFilesListPurpose::Client)
    {
        for (const LinkedFilesListRequest& waiting : _linkedFilesLists)
        {
            if (waiting.purpose == request.purpose && waiting.ids == request.ids &&
                waiting.unreadable == request.unreadable)
                return;
        }
    }
    if (forwardToChild("linkedfile list", docBroker))
        _linkedFilesLists.push_back(std::move(request));
}

void ClientSession::handleLinkedFilesList(const std::shared_ptr<Message>& payload,
                                          const std::shared_ptr<DocumentBroker>& docBroker,
                                          const LinkedFilesListRequest& request)
{
    const std::string message(payload->data().data(), payload->size());
    const std::size_t jsonStart = message.find('{');
    Poco::JSON::Object::Ptr root;
    if (jsonStart == std::string::npos || !JsonUtil::parseJSON(message.substr(jsonStart), root))
        return;

    const Poco::JSON::Array::Ptr links = root->getArray("links");
    if (!links)
        return;

    // The files are the ones the document links to now, with what it keeps of each, which is
    // the same for every view.
    std::map<std::string, LinkedFiles::DocumentFile> files;
    bool anyModifiedTime = false;
    for (std::size_t i = 0; i < links->size() && files.size() < MaxLinkedFiles; ++i)
    {
        const Poco::JSON::Object::Ptr link = JsonUtil::getObject(links, i);
        const std::string id =
            link ? JsonUtil::getJSONValue<std::string>(link, "id") : std::string();
        if (!isRelativeLinkPath(id))
            continue;

        // Several sections can show the same file. The first one gives what the document keeps
        // of the file, and every one adds its name.
        const std::string section = JsonUtil::getJSONValue<std::string>(link, "section");
        const std::map<std::string, LinkedFiles::DocumentFile>::iterator itFile = files.find(id);
        if (itFile != files.end())
        {
            if (!section.empty() && itFile->second.sections.size() < MaxLinkedFiles)
                itFile->second.sections.push_back(section);
            continue;
        }

        const std::string source = JsonUtil::getJSONValue<std::string>(link, "source");
        const std::string time = JsonUtil::getJSONValue<std::string>(link, "sourceModifiedTime");
        LinkedFiles::DocumentFile& file = files[id];
        file.source = RemoteLink::isValidPersistentLink(source) ? source : std::string();
        file.modifiedTime = isValidLinkedFileTime(time) ? time : std::string();
        if (!section.empty())
            file.sections.push_back(section);
        anyModifiedTime = anyModifiedTime || !file.modifiedTime.empty();
    }

    // A view is told about the files once the document links to any.
    LinkedFiles& linkedFiles = docBroker->getLinkedFiles();
    if (!files.empty())
        linkedFiles.addView(getId());
    linkedFiles.setFiles(std::move(files));
    // The other views are told what the document keeps of the files now; this one once the
    // storage answered, when it is asked.
    docBroker->linkedFilesChangedForOthers(getId());

    // Only a document that keeps when its files were last modified can tell that one changed
    // since it was loaded; the storage is not asked about the files of any other.
    if ((request.purpose != LinkedFilesListPurpose::LoadCheck || anyModifiedTime) &&
        requestLinkedFiles(links, docBroker, request))
        return;
    tellLinkedFiles();
}

bool ClientSession::requestLinkedFiles(const Poco::JSON::Array::Ptr& links,
                                       const std::shared_ptr<DocumentBroker>& docBroker,
                                       const LinkedFilesListRequest& request)
{
    const bool metadataOnly = request.purpose == LinkedFilesListPurpose::Check ||
                              request.purpose == LinkedFilesListPurpose::LoadCheck;
    if (!metadataOnly && request.purpose != LinkedFilesListPurpose::Fetch &&
        request.purpose != LinkedFilesListPurpose::Refresh)
        return false;

    // A file the kit reads already, from where it is or from a copy, is not asked for, unless the
    // user asked to read the files anew: the copy is what the storage had when it was made.
    std::vector<std::string> asked;
    // The storage's reference for a file the document kept, which finds the file when its path
    // does not, after it was moved or renamed.
    std::map<std::string, std::string> references;
    for (std::size_t i = 0; i < links->size() && asked.size() < MaxLinkedFiles; ++i)
    {
        const Poco::JSON::Object::Ptr link = JsonUtil::getObject(links, i);
        if (!link)
            continue;

        bool readable = false;
        JsonUtil::findJSONValue(link, "readable", readable);
        const std::string id = JsonUtil::getJSONValue<std::string>(link, "id");
        bool wanted = metadataOnly || !readable;
        if (request.purpose == LinkedFilesListPurpose::Refresh)
            wanted =
                request.ids.empty() || request.ids.count(id) || (request.unreadable && !readable);
        if (!wanted || !isRelativeLinkPath(id) ||
            std::find(asked.begin(), asked.end(), id) != asked.end())
            continue;

        asked.push_back(id);
        const std::string reference = JsonUtil::getJSONValue<std::string>(link, "source");
        if (!reference.empty() && RemoteLink::isValidPersistentLink(reference))
            references[id] = reference;
    }
    if (asked.empty())
        return false;

    // Each copy is given to the kit as the file it reads for the links to its path.
    // Only the files the user named one by one may be read where their reference finds them.
    const std::map<std::string, std::string> readByReference =
        request.purpose == LinkedFilesListPurpose::Refresh ? request.ids
                                                           : std::map<std::string, std::string>();
    fetchLinkedFiles(
        asked, references, docBroker, metadataOnly, readByReference,
        [this, docBroker](const std::string& relativePath, const std::string& stagedName)
        {
            if (stagedName.empty())
            {
                // The storage had the file, but no copy of it came.
                LinkedFiles::Answer* answer = linkedFileAnswer(relativePath);
                if (answer && (answer->state == "available" || answer->state == "moved"))
                {
                    answer->state = "failed";
                    tellLinkedFiles();
                }
                return;
            }
            giveLinkedFileSource(relativePath, relativePath, stagedName, docBroker);
        });
    return true;
}

bool ClientSession::giveLinkedFileSource(const std::string& id, const std::string& originPath,
                                         const std::string& stagedName,
                                         const std::shared_ptr<DocumentBroker>& docBroker)
{
    // With what the storage said about the file, which the document keeps.
    std::string command =
        "linkedfile source id=" + Uri::encode(id) + " file=" + Uri::encode(stagedName);
    const std::map<std::string, LinkedFileOrigin>::const_iterator itOrigin =
        _linkedFileOrigins.find(originPath);
    if (itOrigin != _linkedFileOrigins.end())
    {
        if (!itOrigin->second.persistentLink.empty())
            command += " source=" + Uri::encode(itOrigin->second.persistentLink);
        if (!itOrigin->second.lastModifiedTime.empty())
            command += " time=" + Uri::encode(itOrigin->second.lastModifiedTime);
    }
    if (!forwardToChild(command, docBroker))
        return false;
    ++_linkedFileSourcesPending;
    return true;
}

void ClientSession::noteLinkedFileAnswer(const std::string& relativePath,
                                         const StorageLinkAccess::Entry& entry)
{
    // An answer that comes after the document stopped linking to the file is for no file.
    LinkedFiles::Answer* answer = linkedFileAnswer(relativePath);
    if (!answer)
        return;
    LinkedFiles::Answer& file = *answer;
    file.state = linkedFileState(entry.status);
    file.persistentLink.clear();
    file.lastModifiedTime.clear();
    if (!entry.object || entry.status != static_cast<unsigned>(http::StatusCode::OK))
        return;

    // What is not of the expected syntax is left out.
    RemoteLink origin;
    origin.readFrom(entry.object);
    if (RemoteLink::isValidPersistentLink(origin.persistentLink))
        file.persistentLink = origin.persistentLink;
    if (isValidLinkedFileTime(origin.lastModifiedTime))
        file.lastModifiedTime = origin.lastModifiedTime;
}

LinkedFiles::Answer* ClientSession::linkedFileAnswer(const std::string& id)
{
    const std::shared_ptr<DocumentBroker> docBroker = getDocumentBroker();
    return docBroker ? docBroker->getLinkedFiles().answer(getId(), id) : nullptr;
}

void ClientSession::askLinkedFilesStatus(const std::shared_ptr<DocumentBroker>& docBroker)
{
    if (_isTextDocument && _linkedFilesEnabled && canChangeDocument())
        askLinkedFilesList({ LinkedFilesListPurpose::Status, {}, false }, docBroker);
}

void ClientSession::tellLinkedFiles()
{
    // The client is sent the remote links list again when what it is told changed, so the files
    // a pick or a relink fetches send nothing when they change nothing.
    const std::shared_ptr<DocumentBroker> docBroker = getDocumentBroker();
    if (docBroker)
        docBroker->linkedFilesChanged(getId());
}

bool ClientSession::handleLinkedFileRequest(const StringVector& tokens,
                                            const std::shared_ptr<DocumentBroker>& docBroker)
{
    // linkedfile refresh [id=<path>]: read one linked file anew, or every one.
    // linkedfile check: ask the storage what it has of the linked files, without their contents.
    const bool refresh = tokens.equals(1, "refresh");
    std::map<std::string, std::string> ids;
    if (refresh && tokens.size() == 3)
    {
        std::string encodedId;
        std::string id;
        bool wellFormed = getTokenString(tokens[2], "id", encodedId);
        try
        {
            Poco::URI::decode(encodedId, id);
        }
        catch (const Poco::Exception&)
        {
            wellFormed = false;
        }
        if (!wellFormed || !isRelativeLinkPath(id))
        {
            sendTextFrameAndLogError("error: cmd=linkedfile kind=syntax");
            return false;
        }
        // What the view had been told when the user asked: a file that moved is read where it
        // is now only when the user was shown where that is before asking.
        const LinkedFiles::Answer* told = linkedFileAnswer(id);
        ids[id] = told && told->state == "moved" ? told->newPath : std::string();
    }

    if (!_isTextDocument || !_linkedFilesEnabled || !canChangeDocument())
    {
        LOG_WRN("Not asking the storage for the linked files of [" << docBroker->getDocKey()
                                                                   << "] for this view");
        sendTextFrameAndLogError("error: cmd=linkedfile kind=notallowed");
        return false;
    }

    if (!refresh)
    {
        askLinkedFilesList({ LinkedFilesListPurpose::Check, {}, false }, docBroker);
        return true;
    }

    // Reading a file anew is updating its links, which the user allows with this, and so the
    // files the kit cannot read are fetched as well, as after an allowlinkupdate.
    LinkedFilesListRequest request{ LinkedFilesListPurpose::Refresh, std::move(ids), false };
    if (!_linkedFilesAsked)
    {
        if (!forwardToChild("allowlinkupdate", docBroker))
            return false;
        _linkedFilesAsked = true;
        request.unreadable = true;
    }
    askLinkedFilesList(std::move(request), docBroker);
    return true;
}

void ClientSession::fetchLinkedFiles(const std::vector<std::string>& relativePaths,
                                     const std::map<std::string, std::string>& references,
                                     const std::shared_ptr<DocumentBroker>& docBroker,
                                     const bool metadataOnly,
                                     const std::map<std::string, std::string>& readByReference,
                                     const LinkedFileStaged& onStaged)
{
    const std::function<void()> noCopies = [this, &relativePaths, metadataOnly, &onStaged]()
    {
        for (const std::string& relativePath : relativePaths)
        {
            noteLinkedFileAnswer(relativePath, { Poco::JSON::Object::Ptr(), 0 });
            if (!metadataOnly)
                onStaged(relativePath, std::string());
        }
        tellLinkedFiles();
    };

    Poco::JSON::Object::Ptr body = new Poco::JSON::Object();
    body->set("Kind", "relative");
    Poco::JSON::Array::Ptr paths = new Poco::JSON::Array();
    for (const std::string& relativePath : relativePaths)
        paths->add(relativePath);
    body->set("RelativePaths", paths);
    // The storage says what it has of each file, which is not downloaded.
    if (metadataOnly)
        body->set("MetadataOnly", true);

    // A storage that cannot be reached answers with status 0 and gives no file.
    const bool asked = StorageLinkAccess::ask(
        *this, *docBroker, body, std::to_string(relativePaths.size()) + " linked files",
        [selfWeak = weak_from_this(), this, relativePaths, references, metadataOnly,
         readByReference, onStaged](const unsigned statusCode, const std::string& answer)
        {
            std::shared_ptr<MessageHandlerInterface> selfLifecycle = selfWeak.lock();
            if (!selfLifecycle || SigUtil::getShutdownRequestFlag())
                return;

            completeLinkedFiles(relativePaths, references, metadataOnly, readByReference,
                                statusCode, answer, onStaged);
        });
    if (!asked)
        noCopies();
}

void ClientSession::fetchLinkedFilesByReference(
    const std::map<std::string, std::string>& references,
    const std::shared_ptr<DocumentBroker>& docBroker, const bool metadataOnly,
    const std::map<std::string, std::string>& readByReference, const LinkedFileStaged& onStaged)
{
    Poco::JSON::Object::Ptr body = new Poco::JSON::Object();
    body->set("Kind", "persistent");
    body->set("PersistentLink", references.begin()->second);
    Poco::JSON::Array::Ptr links = new Poco::JSON::Array();
    for (const std::pair<const std::string, std::string>& reference : references)
        links->add(reference.second);
    body->set("PersistentLinks", links);
    if (metadataOnly)
        body->set("MetadataOnly", true);

    const bool asked = StorageLinkAccess::ask(
        *this, *docBroker, body, std::to_string(references.size()) + " moved linked files",
        [selfWeak = weak_from_this(), this, references, metadataOnly, readByReference,
         onStaged](const unsigned statusCode, const std::string& answer)
        {
            std::shared_ptr<MessageHandlerInterface> selfLifecycle = selfWeak.lock();
            if (!selfLifecycle || SigUtil::getShutdownRequestFlag())
                return;

            completeLinkedFilesByReference(references, metadataOnly, readByReference, statusCode,
                                           answer, onStaged);
        });
    if (!asked)
    {
        // The file is still missing where the document links to it.
        for (const std::pair<const std::string, std::string>& reference : references)
        {
            if (!metadataOnly)
                onStaged(reference.first, std::string());
        }
        tellLinkedFiles();
    }
}

void ClientSession::completeLinkedFilesByReference(
    const std::map<std::string, std::string>& references, const bool metadataOnly,
    const std::map<std::string, std::string>& readByReference, const unsigned statusCode,
    const std::string& body, const LinkedFileStaged& onStaged)
{
    const Poco::JSON::Object::Ptr object = StorageLinkAccess::readAnswer(statusCode, body);
    const Poco::JSON::Array::Ptr links = object ? object->getArray("Links") : nullptr;
    // A storage that answers for one reference at a time answers with the file itself, for the
    // first reference asked, PersistentLink of the question; the others are asked for again.
    std::map<std::string, std::string> answered = references;
    std::map<std::string, std::string> rest;
    // A 401 is about the access of the session, not about one file: it answers for all.
    const bool answersFirst = object ||
                              statusCode == static_cast<unsigned>(http::StatusCode::NotFound) ||
                              statusCode == static_cast<unsigned>(http::StatusCode::Forbidden);
    if (!links && answersFirst && references.size() > 1)
    {
        rest = references;
        rest.erase(references.begin()->first);
        answered = { *references.begin() };
    }
    for (const std::pair<const std::string, std::string>& reference : answered)
    {
        const std::string& relativePath = reference.first;
        // An answer of 200 that cannot be read is no answer.
        StorageLinkAccess::Entry entry{
            Poco::JSON::Object::Ptr(),
            object || statusCode != static_cast<unsigned>(http::StatusCode::OK) ? statusCode : 0
        };
        if (links)
            entry = StorageLinkAccess::findEntry(links, "PersistentLink", reference.second);
        else if (object)
            entry.object = object;

        // The storage may say where the file is now, relative to the document, which the user
        // can link to instead.
        std::string newPath;
        if (entry.object)
            JsonUtil::findJSONValue(entry.object, "RelativePath", newPath);
        const bool moved =
            !newPath.empty() && newPath != relativePath && isRelativeLinkPath(newPath);

        // The reference comes out of the document, which anyone who may edit it could have
        // written, so the file it names is read only when the user asked for this one file,
        // having been shown that it moved to where the storage says it is now: until then the
        // user is only shown that it moved, and where to.
        const std::map<std::string, std::string>::const_iterator itRead =
            readByReference.find(relativePath);
        const bool shown =
            itRead != readByReference.end() && !itRead->second.empty() && itRead->second == newPath;
        const bool read = !metadataOnly && moved && shown;
        if (read)
            stageLinkedFile(relativePath, entry, onStaged);
        else
            noteLinkedFileAnswer(relativePath, entry);
        LinkedFiles::Answer* answer = linkedFileAnswer(relativePath);
        if (answer)
        {
            answer->newPath = moved ? std::move(newPath) : std::string();
            // A file the storage found by its reference without saying where it is could be any
            // file: it is not read, and the chapter stays missing.
            if (answer->state == "available")
                answer->state = moved ? "moved" : "missing";
        }
    }
    if (!rest.empty())
    {
        // The view is told where each file is before the next is asked for, so what the user
        // asks to read was sent before.
        tellLinkedFiles();
        const std::shared_ptr<DocumentBroker> docBroker = getDocumentBroker();
        if (docBroker)
        {
            fetchLinkedFilesByReference(rest, docBroker, metadataOnly, readByReference, onStaged);
            return;
        }
    }
    tellLinkedFiles();
}

void ClientSession::completeLinkedFiles(const std::vector<std::string>& asked,
                                        const std::map<std::string, std::string>& references,
                                        const bool metadataOnly,
                                        const std::map<std::string, std::string>& readByReference,
                                        const unsigned statusCode, const std::string& body,
                                        const LinkedFileStaged& onStaged)
{
    const std::shared_ptr<DocumentBroker> docBroker = getDocumentBroker();
    if (!docBroker)
        return;

    // A file the storage gives no copy of is answered as such.
    const std::function<void()> noCopies = [this, &asked, metadataOnly, statusCode, &onStaged]()
    {
        // An answer without a Links array is no answer for any file, as from a storage that
        // answers the other kind of question only; only a refused access is about every file.
        const bool refused = statusCode == static_cast<unsigned>(http::StatusCode::Unauthorized) ||
                             statusCode == static_cast<unsigned>(http::StatusCode::Forbidden);
        const unsigned status = refused ? statusCode : 0;
        for (const std::string& relativePath : asked)
        {
            noteLinkedFileAnswer(relativePath, { Poco::JSON::Object::Ptr(), status });
            if (!metadataOnly)
                onStaged(relativePath, std::string());
        }
        tellLinkedFiles();
    };

    const Poco::JSON::Object::Ptr object = StorageLinkAccess::readAnswer(statusCode, body);
    const Poco::JSON::Array::Ptr links = object ? object->getArray("Links") : nullptr;
    if (!links)
    {
        LOG_WRN("The storage gave no answer for the files linked from ["
                << docBroker->getDocKey() << "], status " << statusCode);
        noCopies();
        return;
    }

    // Each entry names its file by the path it was asked for. A file the storage knows no file
    // for at that path is asked for by its reference, when the document kept one.
    std::map<std::string, std::string> moved;
    for (const std::string& relativePath : asked)
    {
        const StorageLinkAccess::Entry entry =
            StorageLinkAccess::findEntry(links, "RelativePath", relativePath);
        const std::map<std::string, std::string>::const_iterator itReference =
            references.find(relativePath);
        if (entry.status == static_cast<unsigned>(http::StatusCode::NotFound) &&
            itReference != references.end())
        {
            moved.insert(*itReference);
            continue;
        }
        LinkedFiles::Answer* answer = linkedFileAnswer(relativePath);
        if (answer)
            answer->newPath.clear();
        if (metadataOnly)
            noteLinkedFileAnswer(relativePath, entry);
        else
            stageLinkedFile(relativePath, entry, onStaged);
    }
    if (!moved.empty())
    {
        // Until the storage says otherwise, the files are missing where the document links to
        // them. The storage is asked for their contents only when the user asked to read one of
        // them that the view was told moved.
        bool readAny = false;
        for (const std::pair<const std::string, std::string>& reference : moved)
        {
            noteLinkedFileAnswer(
                reference.first,
                { Poco::JSON::Object::Ptr(), static_cast<unsigned>(http::StatusCode::NotFound) });
            const std::map<std::string, std::string>::const_iterator itRead =
                readByReference.find(reference.first);
            readAny = readAny || (itRead != readByReference.end() && !itRead->second.empty());
        }
        fetchLinkedFilesByReference(moved, docBroker, metadataOnly || !readAny, readByReference,
                                    onStaged);
    }
    else
        tellLinkedFiles();
}

void ClientSession::stageLinkedFile(const std::string& relativePath,
                                    const StorageLinkAccess::Entry& entry,
                                    const LinkedFileStaged& onStaged)
{
    const std::shared_ptr<DocumentBroker> docBroker = getDocumentBroker();
    if (!docBroker)
        return;

    const Poco::JSON::Object::Ptr link = entry.object;
    const unsigned status = entry.status;
    const std::string wopiSrc =
        link ? JsonUtil::getJSONValue<std::string>(link, "WOPISrc") : std::string();
    const std::string accessToken =
        link ? JsonUtil::getJSONValue<std::string>(link, "AccessToken") : std::string();
    const std::string pathAnonym = Anonymizer::anonymize(relativePath);
    _linkedFileOrigins.erase(relativePath);
    noteLinkedFileAnswer(relativePath, entry);
    if (status != static_cast<unsigned>(http::StatusCode::OK) || wopiSrc.empty() ||
        accessToken.empty())
    {
        LinkedFiles::Answer* answer = linkedFileAnswer(relativePath);
        if (status == static_cast<unsigned>(http::StatusCode::OK) && answer)
            answer->state = "failed";
        LOG_INF("The storage has no file [" << pathAnonym << "] linked from ["
                                            << docBroker->getDocKey() << "], status " << status);
        onStaged(relativePath, std::string());
        return;
    }

    Poco::URI uri;
    try
    {
        uri = Poco::URI(wopiSrc);
        uri.setPath(uri.getPath() + "/contents");
        uri.addQueryParameter("access_token", accessToken);
    }
    catch (const Poco::Exception& exc)
    {
        LOG_ERR("The storage named the file [" << pathAnonym << "] linked from ["
                                               << docBroker->getDocKey()
                                               << "] by a malformed URL: " << exc.displayText());
        onStaged(relativePath, std::string());
        return;
    }

    // The file comes from the storage of the document and from nowhere else.
    if (!isCompareDownloadUrl(uri, getPublicUri()))
    {
        LOG_WRN("Not downloading the file [" << pathAnonym << "] linked from ["
                                             << docBroker->getDocKey()
                                             << "]: it is not on the WOPI host of the document");
        onStaged(relativePath, std::string());
        return;
    }

    // What the storage says about the file goes to the document with the copy; what is not of
    // the expected syntax is left out.
    RemoteLink origin;
    origin.readFrom(link);
    LinkedFileOrigin& kept = _linkedFileOrigins[relativePath];
    if (RemoteLink::isValidPersistentLink(origin.persistentLink))
        kept.persistentLink = origin.persistentLink;
    if (isValidLinkedFileTime(origin.lastModifiedTime))
        kept.lastModifiedTime = origin.lastModifiedTime;

    downloadLinkedFile(relativePath, uri, accessToken, CompareRedirectLimit, onStaged);
}

bool ClientSession::relinkLinkedFile(const StringVector& tokens,
                                     const std::shared_ptr<DocumentBroker>& docBroker)
{
    // linkedfile relink id=<path> path=<new path>: the user links the sections that link to a
    // file that moved to it where it is now, which only the storage may say.
    std::string encodedId;
    std::string encodedPath;
    std::string id;
    std::string path;
    bool wellFormed =
        getTokenString(tokens[2], "id", encodedId) && getTokenString(tokens[3], "path", encodedPath);
    try
    {
        Poco::URI::decode(encodedId, id);
        Poco::URI::decode(encodedPath, path);
    }
    catch (const Poco::Exception&)
    {
        wellFormed = false;
    }
    if (!wellFormed)
    {
        sendTextFrameAndLogError("error: cmd=linkedfilerelink kind=syntax");
        return false;
    }

    return relinkLinkedFile(std::move(id), std::move(path), docBroker);
}

void ClientSession::relinkMovedLinkedFiles(const std::string& firstLine,
                                           const std::shared_ptr<DocumentBroker>& docBroker)
{
    Poco::JSON::Object::Ptr object;
    const std::size_t jsonStart = firstLine.find('{');
    if (jsonStart == std::string::npos || !JsonUtil::parseJSON(firstLine.substr(jsonStart), object))
        return;
    const Poco::JSON::Array::Ptr ids = object->getArray("ids");
    if (!ids)
        return;

    for (std::size_t index = 0; index < ids->size() && index < MaxLinkedFiles; ++index)
    {
        const Poco::Dynamic::Var element = ids->get(NumUtil::narrowing<unsigned int>(index));
        if (!element.isString())
            continue;
        const std::string id = element.toString();
        const LinkedFiles::Answer* answer = linkedFileAnswer(id);
        // The document offers the files the server said moved, which may have changed since.
        if (!answer || answer->state != "moved" || answer->newPath.empty())
            continue;
        relinkLinkedFile(id, answer->newPath, docBroker);
    }
}

bool ClientSession::relinkLinkedFile(std::string id, std::string path,
                                     const std::shared_ptr<DocumentBroker>& docBroker)
{
    // A relink the user asked for again while the first one is under way is the same one.
    if (_linkedFileRelinks.count(id))
    {
        LOG_DBG("Already relinking [" << Anonymizer::anonymize(id) << "] of ["
                                      << docBroker->getDocKey() << ']');
        return true;
    }

    const LinkedFiles::Answer* answer = linkedFileAnswer(id);
    if (!_linkedFilesEnabled || !canChangeDocument() || !answer || answer->newPath != path ||
        !isRelativeLinkPath(path))
    {
        LOG_WRN("Not relinking [" << Anonymizer::anonymize(id) << "] of ["
                                  << docBroker->getDocKey()
                                  << "]: the storage did not say the file is there");
        sendTextFrameAndLogError("error: cmd=linkedfilerelink kind=notmoved");
        return false;
    }

    // The kit links the sections to the new path reading a copy of the file, which it has only
    // when the file was downloaded: a check of the files downloads none. So the file is
    // downloaded from where it is now, given to the kit for the path the sections link to, and
    // then the sections are linked to the new path. What the server knows of the file changes
    // once the kit says it relinked them.
    _linkedFileRelinks.insert(id);
    fetchLinkedFiles(
        { std::move(path) }, {}, docBroker, /*metadataOnly=*/false, {},
        [this, docBroker,
         id = std::move(id)](const std::string& newPath, const std::string& stagedName)
        {
            if (stagedName.empty())
            {
                LOG_WRN("Not relinking [" << Anonymizer::anonymize(id) << "] of ["
                                          << docBroker->getDocKey()
                                          << "]: the storage gave no copy of the file");
                _linkedFileRelinks.erase(id);
                sendTextFrameAndLogError("error: cmd=linkedfilerelink kind=failed");
                return;
            }

            // The copy is read with the time the storage gave, so the sections show it once.
            if (!giveLinkedFileSource(id, newPath, stagedName, docBroker))
            {
                _linkedFileRelinks.erase(id);
                return;
            }
            std::string command =
                "linkedfile relink id=" + Uri::encode(id) + " path=" + Uri::encode(newPath);
            const std::map<std::string, LinkedFileOrigin>::const_iterator itOrigin =
                _linkedFileOrigins.find(newPath);
            if (itOrigin != _linkedFileOrigins.end() && !itOrigin->second.lastModifiedTime.empty())
                command += " time=" + Uri::encode(itOrigin->second.lastModifiedTime);
            // A relink the kit never got is not under way.
            if (!forwardToChild(command, docBroker))
                _linkedFileRelinks.erase(id);
        });
    return true;
}

void ClientSession::linkedFileRelinked(const std::string& firstLine,
                                       const std::shared_ptr<DocumentBroker>& docBroker)
{
    Poco::JSON::Object::Ptr object;
    const std::size_t jsonStart = firstLine.find('{');
    if (jsonStart == std::string::npos || !JsonUtil::parseJSON(firstLine.substr(jsonStart), object))
        return;
    const std::string id = JsonUtil::getJSONValue<std::string>(object, "id");
    const std::string path = JsonUtil::getJSONValue<std::string>(object, "path");

    // The file is the same: what the storage said about it stays with it, under its new path.
    _linkedFileRelinks.erase(id);
    _linkedFileOrigins.erase(id);
    _linkedFileOrigins.erase(path);
    docBroker->getLinkedFiles().relinked(getId(), id, path);
    // The clients are told how the files are, with the link the document has now.
    askLinkedFilesList({ LinkedFilesListPurpose::Status, {}, false }, docBroker);
}

void ClientSession::downloadLinkedFile(const std::string& relativePath, const Poco::URI& uri,
                                       const std::string& accessToken, int redirectLimit,
                                       const LinkedFileStaged& onStaged)
{
    const std::shared_ptr<DocumentBroker> docBroker = getDocumentBroker();
    if (!docBroker)
        return;

    // The engine detects the type of the file from its extension as well as its content.
    const std::string stagedName =
        "linkedfile-" + Util::rng::getHexString(16) + fileExtension(relativePath);
    const std::string stagedPath = docBroker->newStagingPath();
    if (!FileUtil::checkDiskSpace(Poco::Path(stagedPath).parent().toString()))
    {
        LOG_ERR("Low disk space to download a file linked from [" << docBroker->getDocKey() << ']');
        onStaged(relativePath, std::string());
        return;
    }

    const std::string uriAnonym = Anonymizer::anonymizeUrl(uri.toString());
    http::Session::FinishedCallback finishedCallback =
        [selfWeak = weak_from_this(), this, relativePath, uri, accessToken, redirectLimit,
         stagedName, stagedPath, uriAnonym, onStaged](const std::shared_ptr<http::Session>& session)
    {
        std::shared_ptr<MessageHandlerInterface> selfLifecycle = selfWeak.lock();
        const std::shared_ptr<DocumentBroker> broker =
            selfLifecycle ? getDocumentBroker() : nullptr;
        if (!broker)
        {
            FileUtil::removeFile(stagedPath);
            return;
        }

        const std::shared_ptr<const http::Response> httpResponse = session->response();
        const http::StatusCode statusCode = httpResponse->statusLine().statusCode();
        if (http::isRedirectStatusCode(statusCode) && redirectLimit > 0)
        {
            FileUtil::removeFile(stagedPath);

            Poco::URI target(uri);
            try
            {
                target.resolve(httpResponse->get("Location"));
            }
            catch (const Poco::Exception& exc)
            {
                LOG_ERR("The redirect from [" << uriAnonym
                                              << "] is malformed: " << exc.displayText());
                onStaged(relativePath, std::string());
                return;
            }

            if (isCompareDownloadUrl(target, getPublicUri()))
                downloadLinkedFile(relativePath, target, accessToken, redirectLimit - 1, onStaged);
            else
            {
                LOG_WRN("Not following the redirect from ["
                        << uriAnonym << "]: it leaves the WOPI host of the document");
                onStaged(relativePath, std::string());
            }
            return;
        }

        if (httpResponse->state() != http::Response::State::Complete ||
            statusCode != http::StatusCode::OK)
        {
            LOG_ERR("Failed to download a linked file from ["
                    << uriAnonym << "]: " << httpResponse->statusLine().reasonPhrase());
            FileUtil::removeFile(stagedPath);
            onStaged(relativePath, std::string());
            return;
        }

        if (!broker->moveToInsertFile(stagedPath, stagedName))
        {
            FileUtil::removeFile(stagedPath);
            onStaged(relativePath, std::string());
            return;
        }

        onStaged(relativePath, stagedName);
    };

    LOG_DBG("Downloading a linked file from [" << uriAnonym << ']');
    std::shared_ptr<http::Session> httpSession = StorageConnectionManager::getWopiHttpSession(uri);
    httpSession->setFinishedHandler(std::move(finishedCallback));
    httpSession->setConnectFailHandler(
        [selfWeak = weak_from_this(), this, relativePath, stagedPath, uriAnonym,
         onStaged](const std::shared_ptr<http::Session>&)
        {
            FileUtil::removeFile(stagedPath);
            std::shared_ptr<MessageHandlerInterface> selfLifecycle = selfWeak.lock();
            if (!selfLifecycle || SigUtil::getShutdownRequestFlag())
                return;

            LOG_ERR("Cannot connect to [" << uriAnonym << "] to download a linked file");
            onStaged(relativePath, std::string());
        });
    const http::Request httpRequest =
        StorageConnectionManager::createProofSignedRequest(uri, accessToken);
    // A request that does not start is answered by the handler above.
    if (!httpSession->asyncRequest(httpRequest, docBroker->getPoll()))
        return;

    httpSession->response()->saveBodyToFile(stagedPath);
    httpSession->response()->setBodySizeLimit(
        ConfigUtil::getConfigValue<int64_t>("storage.wopi.max_file_size", 0));
}

bool ClientSession::linkPickerResult(const StringVector& tokens,
                                     const std::shared_ptr<DocumentBroker>& docBroker)
{
    // linkpickerresult id=<n> [path=<path>]: the URL-encoded path of the picked file relative to
    // the document, or no path when the user cancelled.
    int id = 0;
    std::string encodedPath;
    const bool wellFormed = (tokens.size() == 2 || tokens.size() == 3) &&
                            getTokenInteger(tokens[1], "id", id) && id >= 0 &&
                            (tokens.size() == 2 || getTokenString(tokens[2], "path", encodedPath));
    std::string relativePath;
    if (wellFormed && !encodedPath.empty())
    {
        try
        {
            Poco::URI::decode(encodedPath, relativePath);
        }
        catch (const Poco::Exception&)
        {
            // relativePath stays empty and fails the check below.
        }
    }
    if (!wellFormed || (!encodedPath.empty() && !isRelativeLinkPath(relativePath)))
    {
        LOG_ERR("Bad syntax for: " << tokens.cat(' ', 0));
        sendTextFrameAndLogError("error: cmd=linkpickerresult kind=syntax");
        return false;
    }

    if (id != _openLinkPick)
    {
        LOG_WRN("The client answers a pick of a file to link to [" << id
                                                                    << "] the kit did not ask for");
        sendTextFrameAndLogError("error: cmd=linkpickerresult kind=notasked");
        return false;
    }
    _openLinkPick = -1;

    const std::string answer = "linkpickerresult id=" + std::to_string(id);
    if (relativePath.empty() || !_linkedFilesEnabled || !canChangeDocument())
        return forwardToChild(answer, docBroker);

    // The kit gets the file the storage keeps under that path, or no file.
    fetchLinkedFiles({ std::move(relativePath) }, {}, docBroker, /*metadataOnly=*/false, {},
                     [this, docBroker, answer](const std::string& path,
                                               const std::string& stagedName)
                     {
                         if (stagedName.empty())
                             forwardToChild(answer, docBroker);
                         else
                             forwardToChild(answer + " path=" + Uri::encode(path) +
                                                " file=" + Uri::encode(stagedName),
                                            docBroker);
                     });
    return true;
}

#endif

#if !MOBILEAPP || defined(QTAPP) || defined(MACOSAPP) || defined(_WIN32)
void ClientSession::checkAIRequestTimeout(std::chrono::steady_clock::time_point now)
{
    if (_aiChat)
        _aiChat->checkDesignFetchTimeout(now);
}
#endif

void ClientSession::releaseHeldInput()
{
    if (!_heldInput)
        return;

    const std::vector<std::vector<char>> held = std::move(*_heldInput);
    _heldInput.reset();
    for (const std::vector<char>& message : held)
        handleMessage(message);
}

bool ClientSession::_handleInput(const char *buffer, std::size_t length)
{
    const std::string_view message(buffer, length);
    const std::string firstLine = getFirstLine(message);
    const StringVector tokens = StringVector::tokenize(firstLine.data(), firstLine.size());
    // The answer of a sign-in holds the user's authorization code, which stays out of the log.
    const bool signInAnswer = tokens.equals(0, "signin");
    LOG_TRC("handling incoming ["
            << (signInAnswer ? std::string("signin") : getAbbreviatedMessage(message)) << ']');

    std::shared_ptr<DocumentBroker> docBroker = getDocumentBroker();
    if (!docBroker || docBroker->isMarkedToDestroy())
    {
        LOG_ERR("No DocBroker found, or DocBroker marked to be destroyed. Terminating session " << getName());
        return false;
    }

    if (tokens.size() < 1)
    {
        sendTextFrameAndLogError("error: cmd=empty kind=unknown");
        return false;
    }

#if !MOBILEAPP
    if (signInAnswer)
    {
        docBroker->finishFilePluginSignIn(getId(), tokens.size() == 2 ? tokens[1] : std::string());
        return true;
    }

    if (_heldInput)
    {
        std::size_t held = length;
        for (const std::vector<char>& earlier : *_heldInput)
            held += earlier.size();
        if (_heldInput->size() >= MaxHeldMessages || held > MaxHeldInput)
        {
            LOG_WRN("Session " << getName() << " sent too much before its user signed in");
            closeFrame();
            shutdownGoingAway("too much input before the sign-in");
            return false;
        }

        _heldInput->emplace_back(buffer, buffer + length);
        return true;
    }
#endif // !MOBILEAPP

    if (docBroker->handleAppMessage(client_from_this(), tokens, firstLine))
        return true;

    if (tokens.equals(0, "DEBUG"))
    {
        LOG_DBG("From client: " << std::string(buffer, length).substr(strlen("DEBUG") + 1));
        return false;
    }
    else if (tokens.equals(0, "ERROR"))
    {
        LOG_ERR("From client: " << std::string(buffer, length).substr(strlen("ERROR") + 1));
        return false;
    }
    else if (tokens.equals(0, "TRACEEVENT"))
    {
        if (COOLWSD::EnableTraceEventLogging)
        {
            if (_performanceCounterEpoch == 0)
            {
                static bool warnedOnce = false;
                if (!warnedOnce)
                {
                    LOG_WRN("For some reason the _performanceCounterEpoch is still zero, ignoring TRACEEVENT from cool as the timestamp would be garbage");
                    warnedOnce = true;
                }

                return false;
            }

            if (_performanceCounterEpoch < 1620000000000000ull ||
                _performanceCounterEpoch > 2000000000000000ull)
            {
                static bool warnedOnce = false;
                if (!warnedOnce)
                {
                    LOG_WRN("For some reason the _performanceCounterEpoch is bogus, ignoring TRACEEVENT from cool as the timestamp would be garbage");
                    warnedOnce = true;
                }

                return false;
            }

            if (tokens.size() >= 4)
            {
                // The intent is that when doing Trace Event generation, the web browser client and
                // the server run on the same machine, so there is no clock skew problem.
                std::string name;
                std::string ph;
                uint64_t ts = 0;
                if (getTokenString(tokens[1], "name", name) &&
                    getTokenString(tokens[2], "ph", ph) &&
                    getTokenUInt64(tokens[3], "ts", ts))
                {
                    std::string args;
                    if (tokens.size() >= 5 && getTokenString(tokens, "args", args))
                        args = ",\"args\":" + args;

                    uint64_t id = 0, tid = 0;
                    uint64_t dur = 0;
                    if (ph == "i")
                    {
                        COOLWSD::writeTraceEventRecording(
                            "{\"name\":" + name + R"(,"ph":"i")" + args + ",\"ts\":" +
                            std::to_string(ts + _performanceCounterEpoch) + ",\"pid\":" +
                            std::to_string(ProcUtil::getProcessId() + SYNTHETIC_COOL_PID_OFFSET) +
                            ",\"tid\":1},\n");
                    }
                    // Should the first getTokenUInt64()'s return value really
                    // be ignored?
                    else if ((ph == "S" || ph == "F") &&
                             (static_cast<void>(getTokenUInt64(tokens[4], "id", id)),
                             getTokenUInt64(tokens[5], "tid", tid)))
                    {
                        COOLWSD::writeTraceEventRecording(
                            "{\"name\":" + name + R"(,"ph":")" + ph + "\"" + args + ",\"ts\":" +
                            std::to_string(ts + _performanceCounterEpoch) + ",\"pid\":" +
                            std::to_string(ProcUtil::getProcessId() + SYNTHETIC_COOL_PID_OFFSET) +
                            ",\"tid\":" + std::to_string(tid) + ",\"id\":" + std::to_string(id) +
                            "},\n");
                    }
                    else if (ph == "X" &&
                             getTokenUInt64(tokens[4], "dur", dur))
                    {
                        COOLWSD::writeTraceEventRecording(
                            "{\"name\":" + name + R"(,"ph":"X")" + args + ",\"ts\":" +
                            std::to_string(ts + _performanceCounterEpoch) + ",\"pid\":" +
                            std::to_string(ProcUtil::getProcessId() + SYNTHETIC_COOL_PID_OFFSET) +
                            ",\"tid\":1"
                            ",\"dur\":" +
                            std::to_string(dur) + "},\n");
                    }
                    else
                    {
                        LOG_WRN("Unrecognized TRACEEVENT message");
                    }
                }
            }
            else
                LOG_WRN("Unrecognized TRACEEVENT message");
        }
        return false;
    }

    COOLWSD::dumpIncomingTrace(docBroker->getJailId(), getId(), firstLine);

    if (COOLProtocol::tokenIndicatesUserInteraction(tokens[0]))
    {
        // Keep track of timestamps of incoming client messages that indicate user activity.
        updateLastActivityTime();
        docBroker->updateLastActivityTime();

        if (isEditable() && isViewLoaded())
        {
            assert(!inWaitDisconnected() && "A writable view can't be waiting disconnection.");
            docBroker->updateEditingSessionId(getId());
        }
    }

    if (tokens.equals(0, "urp"))
    {
        // This can't be pushed down into the long list of tokens that are
        // forwarded to the child later as we need it to be able to run before
        // documents are loaded
        LOG_TRC("UNO remote protocol message (from client): " << firstLine);
        return forwardToChild(std::string(buffer, length), docBroker);
    }

    if (tokens.equals(0, "coolclient"))
    {
        if (tokens.size() < 2)
        {
            sendTextFrameAndLogError("error: cmd=coolclient kind=badprotocolversion");
            return false;
        }

        const std::tuple<int, int, std::string> versionTuple = ParseVersion(tokens[1]);
        if (std::get<0>(versionTuple) != ProtocolMajorVersionNumber ||
            std::get<1>(versionTuple) != ProtocolMinorVersionNumber)
        {
            sendTextFrameAndLogError("error: cmd=coolclient kind=badprotocolversion");
            return false;
        }

        _performanceCounterEpoch = 0;
        if (tokens.size() >= 4)
        {
            const std::string timestamp = tokens[2];
            const char* str = timestamp.c_str();
            char* endptr = nullptr;
            uint64_t ts = strtoull(str, &endptr, 10);
            if (*endptr == '\0')
            {
                const std::string perfcounter = tokens[3];
                str = perfcounter.data();
                endptr = nullptr;
                double counter = strtod(str, &endptr);
                if (*endptr == '\0' && counter > 0 &&
                    (counter < double(uint64_t(std::numeric_limits<uint64_t>::max() / 1000))))
                {
                    // Now we know how to translate from the client's performance.now() values to
                    // microseconds since the epoch.
                    _performanceCounterEpoch = ts * 1000 - uint64_t(counter * 1000);
                    LOG_INF("Client timestamps: Date.now():" << ts <<
                            ", performance.now():" << counter
                            << " => " << _performanceCounterEpoch);
                }
            }
        }

        // Send COOL version information
        sendTextFrame("coolserver " + Util::getVersionJSON(EnableExperimental));
        // Send LOKit version information
        sendTextFrame("lokitversion " + COOLWSD::getKitVersion()->json);

        // If Trace Event generation and logging is enabled (whether it can be turned on), tell it
        // to cool
        if (COOLWSD::EnableTraceEventLogging)
            sendTextFrame("enabletraceeventlogging yes");

        if (!Util::isMobileApp())
        {
            // If it is not mobile, it must be Linux (for now).
            std::string osVersionInfo(
                ConfigUtil::getConfigValue<std::string>("per_view.custom_os_info", ""));
            if (osVersionInfo.empty())
            {
                CONFIG_STATIC const bool sig = ConfigUtil::getBool("security.server_signature", false);
                // Honour security.server_signature for reporting OS details too
                if (sig)
                    osVersionInfo = Util::getLinuxVersion();
                else
                    osVersionInfo = "unknown";
            }

            sendTextFrame(std::string("osinfo ") + osVersionInfo);
        }

        // Send clipboard key
        rotateClipboardKey(true);

        return true;
    }

    if (tokens.equals(0, "versionbar"))
    {
#if !MOBILEAPP
        std::string versionBar;
        {
            std::lock_guard<std::mutex> lock(COOLWSD::FetchUpdateMutex);
            versionBar = COOLWSD::LatestVersion;
        }

        if (!versionBar.empty())
            sendTextFrame("versionbar: " + versionBar);
#endif
    }
    else if (tokens.equals(0, "jserror") || tokens.equals(0, "jsexception"))
    {
        LOG_ERR(std::string(buffer, length));
        return true;
    }
    else if (tokens.equals(0, "load"))
    {
        if (!getDocURL().empty())
        {
            if (_resyncOnNextLoad)
            {
                _resyncOnNextLoad = false;
                return resyncAfterReconnect(tokens, docBroker);
            }

            sendTextFrameAndLogError("error: cmd=load kind=docalreadyloaded");
            return false;
        }

        return loadDocument(buffer, length, tokens, docBroker);
    }
    else if (tokens.equals(0, "loadwithpassword"))
    {
        std::string docPassword;
        if (tokens.size() > 1 && getTokenString(tokens[1], "password", docPassword))
        {
            if (!docPassword.empty())
            {
                setHaveDocPassword(true);
                setDocPassword(docPassword);
            }
        }
        return loadDocument(buffer, length, tokens, docBroker);
    }
    else if (getDocURL().empty())
    {
        sendTextFrameAndLogError("error: cmd=" + tokens[0] + " kind=nodocloaded");
        return false;
    }
    else if (tokens.equals(0, "commandvalues"))
    {
        return getCommandValues(buffer, length, tokens, docBroker);
    }
    else if (tokens.equals(0, "closedocument"))
    {
        // If this session is the owner of the file & 'EnableOwnerTermination' feature
        // is turned on by WOPI, let it close all sessions
        if (isDocumentOwner() && _wopiFileInfo && _wopiFileInfo->getEnableOwnerTermination())
        {
            LOG_DBG("Session [" << getId() << "] requested owner termination");
            docBroker->closeDocument("ownertermination");
        }
        else if (docBroker->isDocumentChangedInStorage())
        {
            LOG_DBG("Document marked as changed in storage and user ["
                    << getUserId() << ", " << getUserName()
                    << "] wants to refresh the document for all.");
            docBroker->stop("documentconflict " + getUserName());
        }

        return true;
    }
    else if (tokens.equals(0, "versionrestore"))
    {
        if (tokens.size() > 1 && tokens.equals(1, "prerestore"))
        {
            // green signal to WOPI host to restore the version *after* saving
            // any unsaved changes, if any, to the storage
            docBroker->closeDocument("versionrestore: prerestore_ack");
        }
    }
    else if (tokens.equals(0, "versionhistory"))
    {
        // The server delegates revision history to the WOPI host.
        if constexpr (Util::isMobileAppBuild())
            return handleVersionHistory(tokens, docBroker);
        else
            sendTextFrameAndLogError("error: cmd=versionhistory kind=unknown");
    }
    else if (tokens.equals(0, "partpagerectangles"))
    {
        // We don't support partpagerectangles any more, will be removed in the
        // next version
        sendTextFrame("partpagerectangles: ");
        return true;
    }
    else if (tokens.equals(0, "ping"))
    {
        std::string count = std::to_string(docBroker->getRenderedTileCount());
        sendTextFrame("pong rendercount=" + count);
        return true;
    }
#if ENABLE_DEBUG
    else if (tokens.equals(0, "debugdropconnection"))
    {
        // A test needs a connection that dies the way a broken network kills one.
        if (const auto ws = std::dynamic_pointer_cast<WebSocketHandler>(_protocol))
            ws->debugDropConnection();
        return true;
    }
#endif
    else if (tokens.equals(0, "status") || tokens.equals(0, "statusupdate"))
    {
        assert(firstLine.size() == length);
        return forwardToChild(firstLine, docBroker);
    }
    else if (tokens.equals(0, "tile"))
    {
        const int canonicalViewId = to_underlying(getCanonicalViewId());
        if (!UnitWSD::isUnitTesting() && canonicalViewId < 1000)
        {
            LOG_WRN("Got tile request for session ["
                    << getId() << "] on document [" << docBroker->getDocKey()
                    << "] with invalid view ID [" << canonicalViewId << ']');
        }
        return sendTile(buffer, length, tokens, docBroker);
    }
    else if (tokens.equals(0, "tilecombine"))
    {
        const int canonicalViewId = to_underlying(getCanonicalViewId());
        if (!UnitWSD::isUnitTesting() && canonicalViewId < 1000)
        {
            LOG_WRN("Got tilecombine request for session ["
                    << getId() << "] on document [" << docBroker->getDocKey()
                    << "] with invalid view ID [" << canonicalViewId << ']');
        }
        return sendCombinedTiles(buffer, length, tokens, docBroker);
    }
    else if (tokens.equals(0, "save"))
    {
        // If we can't write to Storage, there is no point in saving.
        if (!isWritable())
        {
            LOG_WRN("Session [" << getId() << "] on document [" << docBroker->getDocKey()
                                << "] has no write permissions in Storage and cannot save.");
            sendTextFrameAndLogError("error: cmd=save kind=savefailed");
        }
        else
        {
            // Don't save unmodified docs by default.
            int dontSaveIfUnmodified = 1;
            int dontTerminateEdit = 1;
            std::string extendedData;

            // We expect at most 3 arguments.
            for (int i = 0; i < 3; ++i)
            {
                // +1 to skip the command token.
                const StringVector attr = StringVector::tokenize(tokens[i + 1], '=');
                if (attr.size() == 2)
                {
                    if (attr[0] == "dontTerminateEdit")
                        COOLProtocol::stringToInteger(attr[1], dontTerminateEdit);
                    else if (attr[0] == "dontSaveIfUnmodified")
                        COOLProtocol::stringToInteger(attr[1], dontSaveIfUnmodified);
                    else if (attr[0] == "extendedData")
                    {
                        extendedData = Uri::decode(attr[1]);
                    }
                }
            }

            if (isLockedByPassword())
            {
                // This view has no changes of its own, so the save is answered like a save of
                // an unmodified document.
                LOG_INF("Session [" << getId() << "] on document [" << docBroker->getDocKey()
                                    << "] is locked by the password to modify and the "
                                       "document is unmodified.");
                sendTextFrame("unocommandresult: {\"commandName\":\".uno:Save\","
                              "\"success\":false,\"result\":{\"type\":\"string\","
                              "\"value\":\"unmodified\"}}");
            }
            else
            {
                docBroker->manualSave(client_from_this(), dontTerminateEdit != 0,
                                      dontSaveIfUnmodified != 0, extendedData);
            }
        }
    }
    else if (tokens.equals(0, "savetostorage"))
    {
        // By default savetostorage implies forcing.
        int force = 1;
        if (tokens.size() > 1)
            (void)getTokenInteger(tokens[1], "force", force);

        // The savetostorage command is really only used to resolve save conflicts
        // and it seems to always have force=1. However, we should still honor the
        // contract and do as told, not as we expect the API to be used. Use force if provided.
        if (force != 0)
            docBroker->saveAndForceUploadToStorage(client_from_this());
        else
            docBroker->uploadToStorage(client_from_this(), /*force=*/false);
    }
    else if (tokens.equals(0, "clientvisiblearea"))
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
            // Be forgiving and log instead of disconnecting.
            // sendTextFrameAndLogError("error: cmd=clientvisiblearea kind=syntax");
            logSyntaxErrorDetails(tokens, firstLine);
            return true;
        }

        if (tokens.size() == 7)
        {
            int splitX;
            int splitY = 0;
            if (!getTokenInteger(tokens[5], "splitx", splitX) ||
                !getTokenInteger(tokens[6], "splity", splitY))
            {
                logSyntaxErrorDetails(tokens, firstLine);
                return true;
            }

            _splitX = splitX;
            _splitY = splitY;
        }

        // Untrusted user input, make sure these are not negative.
        if (width < 0)
        {
            width = 0;
        }

        if (height < 0)
        {
            height = 0;
        }

        _clientVisibleArea = Util::Rectangle(x, y, width, height);
        _visibleAreaPart = _clientSelectedPart;
        _visibleAreaMode = _clientSelectedMode;
        return forwardToChild(std::string(buffer, length), docBroker);
    }
    else if (tokens.equals(0, "setclientpart"))
    {
        if(!_isTextDocument)
        {
            std::string temp;
            if (tokens.size() != 2 ||
                !getTokenString(tokens[1], "part", temp) || !isValidPartId(temp))
            {
                logSyntaxErrorDetails(tokens, firstLine);
                return false;
            }

            _clientSelectedPart = std::move(temp);
            return forwardToChild(std::string(buffer, length), docBroker);
        }
    }
    else if (tokens.equals(0, "selectclientpart"))
    {
        if(!_isTextDocument)
        {
            std::string part;
            int how;
            if (tokens.size() != 3 ||
                !getTokenString(tokens[1], "part", part) || !isValidPartId(part) ||
                !getTokenInteger(tokens[2], "how", how))
            {
                sendTextFrameAndLogError("error: cmd=selectclientpart kind=syntax");
                return false;
            }

            return forwardToChild(std::string(buffer, length), docBroker);
        }
    }
    else if (tokens.equals(0, "moveselectedclientparts"))
    {
        if (!_isTextDocument)
        {
            int position;
            int intoSection;
            if (tokens.size() < 2 || tokens.size() > 3 ||
                !getTokenInteger(tokens[1], "position", position) ||
                (tokens.size() == 3 &&
                 !getTokenInteger(tokens[2], "intoSection", intoSection)))
            {
                sendTextFrameAndLogError("error: cmd=moveselectedclientparts kind=syntax");
                return false;
            }

            if (isEditable())
                docBroker->updateLastModifyingActivityTime();
            return forwardToChild(std::string(buffer, length), docBroker);
        }
    }
    else if (tokens.equals(0, "clientzoom"))
    {
        int tilePixelWidth = 0;
        int tilePixelHeight = 0;
        int tileTwipWidth = 0;
        int tileTwipHeight = 0;
        if (tokens.size() < 5 ||
            !getTokenInteger(tokens[1], "tilepixelwidth", tilePixelWidth) ||
            !getTokenInteger(tokens[2], "tilepixelheight", tilePixelHeight) ||
            !getTokenInteger(tokens[3], "tiletwipwidth", tileTwipWidth) ||
            !getTokenInteger(tokens[4], "tiletwipheight", tileTwipHeight) ||
            !TileDesc::isValidTilePixelSize(tilePixelWidth, tilePixelHeight, false))
        {
            // Be forgiving and log instead of disconnecting.
            // sendTextFrameAndLogError("error: cmd=clientzoom kind=syntax");
            logSyntaxErrorDetails(tokens, firstLine);
            return true;
        }

        _tileWidthPixel = tilePixelWidth;
        _tileHeightPixel = tilePixelHeight;
        _tileWidthTwips = tileTwipWidth;
        _tileHeightTwips = tileTwipHeight;

        int zoomPercent = 0;
        if (tokens.size() > 6 && getTokenInteger(tokens[6], "zoompercent", zoomPercent) &&
            zoomPercent > 0)
        {
            _clientZoomPercent = zoomPercent;
        }

        return forwardToChild(std::string(buffer, length), docBroker);
    }
    else if (tokens.equals(0, "tileprocessed"))
    {
        std::string wids;
        if (tokens.size() != 2 ||
            !getTokenString(tokens[1], "wids", wids))
        {
            // Be forgiving and log instead of disconnecting.
            // sendTextFrameAndLogError("error: cmd=tileprocessed kind=syntax");
            logSyntaxErrorDetails(tokens, firstLine);
            LOG_WRN("Invalid syntax for tileprocessed");
            return true;
        }

        // call onTileProcessed on each tileID of tileid1, tileid2, ...
        auto lambda = [this](size_t /*nIndex*/, const std::string_view token)
        {
            const auto [wireId, res] = NumUtil::i32FromString(token);
            if (!res)
                LOG_WRN("Invalid syntax for tileprocessed wireid '" << token << "'");
            onTileProcessed(wireId);
            return false;
        };
        StringVector::tokenize_foreach(lambda, wids.data(), wids.size(), ',');

        docBroker->sendRequestedTiles(client_from_this());
        return true;
    }
    else if (tokens.equals(0, "removesession"))
    {
        int viewId = -1;
        if (tokens.size() < 2 || !COOLProtocol::stringToInteger(tokens[1], viewId) ||
            viewId < 0)
        {
            LOG_WRN("Session [" << getId() << "] asked to remove a view without its id");
        }
        else if (!isDocumentOwner() && isReadOnly())
        {
            LOG_WRN("Readonly session [" << getId() << "] trying to kill another view");
        }
        else if (const std::shared_ptr<ClientSession> session =
                     docBroker->findSessionByViewId(viewId))
        {
            // The browser of the view closes itself on the message, and the broker removes the
            // session of that view.
            docBroker->broadcastMessage(firstLine);
            docBroker->removeSession(session);
        }
        else
        {
            LOG_WRN("Session [" << getId() << "] asked to remove view " << viewId
                                << ", which has no session");
        }
    }
    else if (tokens.equals(0, "renamefile"))
    {
        std::string encodedWopiFilename;
        if (tokens.size() < 2 || !getTokenString(tokens[1], "filename", encodedWopiFilename))
        {
            LOG_ERR("Bad syntax for: " << firstLine);
            sendTextFrameAndLogError("error: cmd=renamefile kind=syntax");
            return false;
        }

        std::string wopiFilename = Uri::decode(encodedWopiFilename);
        const std::string error =
            docBroker->handleRenameFileCommand(getId(), std::move(wopiFilename));
        if (!error.empty())
        {
            sendTextFrameAndLogError(error);
            return false;
        }

        return true;
    }
    else if (tokens.equals(0, "dialogevent"))
    {
        if (tokens.size() > 2)
        {
            std::string jsonString = tokens.cat("", 2);
            try
            {
                Poco::JSON::Parser parser;
                const Poco::Dynamic::Var result = parser.parse(jsonString);
                const auto& object = result.extract<Poco::JSON::Object::Ptr>();
                const std::string id = object->has("id") ? object->get("id").toString() : "";
                if (id == "changepass" && _wopiFileInfo && !isDocumentOwner())
                {
                    sendTextFrameAndLogError("error: cmd=dialogevent kind=cantchangepass");
                    return false;
                }
            }
            catch (const std::exception&)
            {
                // Child will handle this case
            }
        }

        return forwardToChild(firstLine, docBroker);
    }
    else if (tokens.equals(0, "setviewreadonly"))
    {
        // only if the session has WOPI write permission
        if (!canChangeDocument())
            return false;

        std::string value;
        const bool haveValue = tokens.size() > 1 && getTokenString(tokens[1], "value", value);

        if (haveValue)
            _clientEditMode = value != "true";

#if !MOBILEAPP
        // The users on /cool/collab hear when this view starts or stops editing:
        if (haveValue) {
            if (auto const poll = COOLWSD::getWebServerPoll()) {
                poll->addCallback(
                    [docKey = docBroker->getDocKey(), id = getId(), editing = value != "true"] {
                        if (auto const collabBroker = findCollabBroker(docKey)) {
                            if (editing) {
                                collabBroker->startExternalEditing(id);
                            } else {
                                collabBroker->stopExternalEditing(id);
                            }
                        }
                    });
            }
        }
#endif

        if (haveValue && value == "true" && !isLockedByPassword())
        {
            // Write the modifications right away, while the view may still save; the kit's
            // read-only command filters do not dispatch .uno:Save for a read-only view
            // (ie. after we switch).
            docBroker->manualSave(client_from_this(), /*dontTerminateEdit=*/true,
                                  /*dontSaveIfUnmodified=*/true, std::string());
        }

        return forwardToChild(firstLine, docBroker);
    }
    else if (tokens.equals(0, "originaldocumenturl"))
    {
        // Only an app works on a copy of a file of its own, and saves it as another one.
        if (!Util::isMobileApp() || !canChangeDocument())
            return false;
        return forwardToChild(firstLine, docBroker);
    }
    else if (tokens.equals(0, "allowlinkupdate"))
    {
        // The browser only hides the prompt, this is the enforcement that only
        // editors can update links.
        if (!canChangeDocument())
            return false;
        if (!forwardToChild(firstLine, docBroker))
            return false;
#if !MOBILEAPP
        // Once the user allowed the links of a text document to be updated, the files it links
        // to and the kit cannot read are asked for.
        if (_isTextDocument && _linkedFilesEnabled && !_linkedFilesAsked)
        {
            _linkedFilesAsked = true;
            askLinkedFilesList({ LinkedFilesListPurpose::Fetch, {}, false }, docBroker);
        }
#endif // !MOBILEAPP
        return true;
    }
    else if (tokens.equals(0, "formfieldevent") ||
             tokens.equals(0, "sallogoverride") ||
             tokens.equals(0, "contentcontrolevent"))
    {
        return forwardToChild(firstLine, docBroker);
    }
    else if (tokens.equals(0, "loggingleveloverride"))
    {
        if (tokens.size() > 0)
        {
            // Note that these LOG_INF() messages won't necessarily show up if the current logging
            // level is higher, of course.
            if (tokens.equals(1, "default"))
            {
                LOG_INF("Thread-local logging level being set to default ["
                        << Log::getLevel()
                        << "]");
                Log::setThreadLocalLogLevel(Log::getLevelName());
            }
            else
            {
                try
                {
                    auto leastVerboseAllowed = Poco::Logger::parseLevel(COOLWSD::LeastVerboseLogLevelSettableFromClient);
                    auto mostVerboseAllowed = Poco::Logger::parseLevel(COOLWSD::MostVerboseLogLevelSettableFromClient);

                    if (tokens.equals(1, "verbose"))
                    {
                        LOG_INF("Client sets thread-local logging level to the most verbose allowed ["
                                << COOLWSD::MostVerboseLogLevelSettableFromClient
                                << "]");
                        Log::setThreadLocalLogLevel(COOLWSD::MostVerboseLogLevelSettableFromClient);
                        LOG_INF("Thread-local logging level was set to ["
                                << COOLWSD::MostVerboseLogLevelSettableFromClient
                                << "]");
                    }
                    else if (tokens.equals(1, "terse"))
                    {
                        LOG_INF("Client sets thread-local logging level to the least verbose allowed ["
                                << COOLWSD::LeastVerboseLogLevelSettableFromClient
                                << "]");
                        Log::setThreadLocalLogLevel(COOLWSD::LeastVerboseLogLevelSettableFromClient);
                        LOG_INF("Thread-local logging level was set to ["
                                << COOLWSD::LeastVerboseLogLevelSettableFromClient
                                << "]");
                    }
                    else
                    {
                        auto level = Poco::Logger::parseLevel(tokens[1]);
                        // Note that numerically the higher priority levels are lower in value.
                        if (level >= leastVerboseAllowed && level <= mostVerboseAllowed)
                        {
                            LOG_INF("Thread-local logging level being set to ["
                                    << tokens[1]
                                    << "]");
                            Log::setThreadLocalLogLevel(tokens[1]);
                        }
                        else
                        {
                            LOG_WRN("Client tries to set logging level to ["
                                    << tokens[1]
                                    << "] which is outside of bounds ["
                                    << COOLWSD::LeastVerboseLogLevelSettableFromClient << ","
                                    << COOLWSD::MostVerboseLogLevelSettableFromClient << "]");
                        }
                    }
                }
                catch (const Poco::Exception &e)
                {
                    LOG_WRN("Exception while handling loggingleveloverride message: " << e.message());
                }
            }
        }
    }
    else if (tokens.equals(0, "traceeventrecording"))
    {
        if (ConfigUtil::getConfigValue<bool>("trace_event[@enable]", false))
        {
            if (tokens.size() > 0)
            {
                if (tokens.equals(1, "start"))
                {
                    TraceEvent::startRecording();
                    LOG_INF("Trace Event recording in this WSD process turned on (might have been on already)");
                }
                else if (tokens.equals(1, "stop"))
                {
                    TraceEvent::stopRecording();
                    LOG_INF("Trace Event recording in this WSD process turned off (might have been off already)");
                }
            }
            forwardToChild(firstLine, docBroker);
        }
        return true;
    }
    else if (tokens.equals(0, "a11ystate"))
    {
        if (ConfigUtil::getConfigValue<bool>("accessibility.enable", Util::isMobileApp()))
        {
            return forwardToChild(std::string(buffer, length), docBroker);
        }
    }
    else if (tokens.equals(0, "completefunction"))
    {
        return forwardToChild(std::string(buffer, length), docBroker);
    }
#if !MOBILEAPP || defined(QTAPP) || defined(MACOSAPP) || defined(_WIN32)
    else if (tokens.equals(0, "aichat:"))
    {
        return _aiChat->handleAction(firstLine);
    }
    else if (tokens.equals(0, "aichatcancel:"))
    {
        return _aiChat->handleCancel(firstLine);
    }
    else if (tokens.equals(0, "aichatapprove:"))
    {
        return _aiChat->handleApprove(firstLine);
    }
#endif
    else if (tokens.equals(0, "resetaccesstoken"))
    {
        if (tokens.size() <= 1 || tokens.size() > 3)
        {
            LOG_ERR("Bad syntax for: " << tokens[0]);
            sendTextFrameAndLogError("error: cmd=" + tokens[0] + " kind=syntax");
            return false;
        }

        // Get the access_token_ttl, if provided. 0 means no expiry tracking
        // (the legacy single-arg form of the command implied this too).
        const auto rawExpiryEpoch = std::chrono::milliseconds(
            (tokens.size() == 3) ? NumUtil::u64FromString(tokens[2], 0) : 0);
        const auto expiryEpoch = Authorization::adjustExpiryEpoch(rawExpiryEpoch);

        LOG_DBG("Resetting access token for " << getName() << " with expiry at " << expiryEpoch
                                              << ": " << tokens[1]);
        _auth.resetAccessToken(tokens[1], expiryEpoch);

        // Notify the DocumentBroker in case a save is waiting for a token refresh.
        docBroker->onTokenRefreshed(client_from_this());

        return true;
    }
#if !MOBILEAPP && !WASMAPP
    else if (tokens.equals(0, "switch_request"))
    {
        if (tokens.size() != 2)
        {
            LOG_ERR("Bad syntax for: " << tokens[0]);
            sendTextFrameAndLogError("error: cmd=switch_request kind=syntax");
            return false;
        }

        docBroker->switchMode(client_from_this(), tokens[1]);
        return true;
    }
    else if (tokens.equals(0, "remotedoccommand"))
    {
        std::string encodedSource;
        if (tokens.size() < 3 || !COOLProtocol::getTokenString(tokens[1], "source", encodedSource)
            || encodedSource.empty())
        {
            sendTextFrameAndLogError("error: cmd=remotedoccommand kind=syntax");
            return false;
        }

        // The inner command is everything after the source token.
        docBroker->sendRemoteDocumentCommand(getId(), Uri::decode(encodedSource),
                                             tokens.cat(' ', 2));
        return true;
    }
    else if (tokens.equals(0, "remotedocsubscribe") || tokens.equals(0, "remotedocunsubscribe"))
    {
        std::string encodedSource;
        if (tokens.size() < 2 || !COOLProtocol::getTokenString(tokens[1], "source", encodedSource) ||
            encodedSource.empty())
        {
            sendTextFrameAndLogError("error: cmd=remotedocsubscribe kind=syntax");
            return false;
        }

        docBroker->handleRemoteDocumentSubscribe(getId(), Uri::decode(encodedSource),
                                                 tokens.equals(0, "remotedocsubscribe"));
        return true;
    }
    else if (tokens.equals(0, "remotelinkresolve"))
    {
        std::string encodedSource;
        if (tokens.size() < 2 || !COOLProtocol::getTokenString(tokens[1], "source", encodedSource) ||
            encodedSource.empty())
        {
            sendTextFrameAndLogError("error: cmd=remotelinkresolve kind=syntax");
            return false;
        }

        docBroker->resolveRemoteDocumentSource(getId(), Uri::decode(encodedSource));
        return true;
    }
    else if (tokens.equals(0, "remotelinkkeep"))
    {
        std::string encodedSource;
        int keep = 0;
        if (tokens.size() != 3 ||
            !COOLProtocol::getTokenString(tokens[1], "source", encodedSource) ||
            encodedSource.empty() || !COOLProtocol::getTokenInteger(tokens[2], "keep", keep) ||
            (keep != 0 && keep != 1))
        {
            sendTextFrameAndLogError("error: cmd=remotelinkkeep kind=syntax");
            return false;
        }

        // The sources a document keeps are saved with it, so only a view that may change the
        // document changes them.
        if (!canChangeDocument())
        {
            sendTextFrameAndLogError("error: cmd=remotelinkkeep kind=readonly");
            return false;
        }

        if (!docBroker->keepRemoteDocumentSource(client_from_this(), Uri::decode(encodedSource),
                                                 keep == 1))
        {
            sendTextFrameAndLogError("error: cmd=remotelinkkeep kind=notfound");
            return false;
        }

        return true;
    }
    else if (tokens.equals(0, "remotelinkremove"))
    {
        std::string encodedSource;
        if (tokens.size() < 2 || !COOLProtocol::getTokenString(tokens[1], "source", encodedSource) ||
            encodedSource.empty())
        {
            sendTextFrameAndLogError("error: cmd=remotelinkremove kind=syntax");
            return false;
        }

        // The list of remote links is the same for every view, so only a view that may change
        // the document may change it.
        if (!canChangeDocument())
        {
            sendTextFrameAndLogError("error: cmd=remotelinkremove kind=readonly");
            return false;
        }

        // A source the document keeps goes out of the document as well, so it does not come
        // back with the next load. That one may be a source no remote link is bound to. The
        // document leaves a source it does not keep, or one linked as a whole, as it is.
        const std::string source = Uri::decode(encodedSource);
        if (RemoteDocumentBroker::isEnabled())
            docBroker->forwardToChild(client_from_this(),
                                      "slidelink removesource source=" + Uri::encode(source));

        if (!docBroker->removeRemoteDocumentSource(source))
        {
            sendTextFrameAndLogError("error: cmd=remotelinkremove kind=notfound");
            return false;
        }

        return true;
    }
#endif // !MOBILEAPP && !WASMAPP
#if !MOBILEAPP
    else if (tokens.equals(0, "linkpickerresult"))
    {
        return linkPickerResult(tokens, docBroker);
    }
#endif // !MOBILEAPP
    else if (tokens.equals(0, "linkedfile"))
    {
        // A client reads which files its document links to. Which file a link is read from is
        // for the server to say, and in an app for the app, which is where its client runs.
        const bool listsFiles = tokens.size() == 2 && tokens.equals(1, "list");
        const bool givesSource = Util::isMobileApp() && tokens.size() == 4 && tokens.equals(1, "source");
#if !MOBILEAPP
        if (tokens.size() == 4 && tokens.equals(1, "relink"))
            return relinkLinkedFile(tokens, docBroker);
        if ((tokens.size() == 2 || tokens.size() == 3) && tokens.equals(1, "refresh"))
            return handleLinkedFileRequest(tokens, docBroker);
        if (tokens.size() == 2 && tokens.equals(1, "check"))
            return handleLinkedFileRequest(tokens, docBroker);
#endif // !MOBILEAPP
        if (!listsFiles && !givesSource)
        {
            LOG_ERR("Bad syntax for: " << firstLine);
            sendTextFrameAndLogError("error: cmd=linkedfile kind=syntax");
            return false;
        }

#if !MOBILEAPP
        if (listsFiles)
        {
            askLinkedFilesList({ LinkedFilesListPurpose::Client, {}, false }, docBroker);
            return true;
        }
#endif // !MOBILEAPP
        return forwardToChild(firstLine, docBroker);
    }
    else if (tokens.equals(0, "slidelink"))
    {
        // A client reads the links its own document holds, takes the link off one unit of it,
        // and refreshes the links of one source, or one of them, from a presentation that source
        // wrote and the server staged in the jail.
        const bool readsLinks = tokens.size() == 2 && tokens.equals(1, "list");
        // A break names its unit by unit= and id=, and may carry deep= as well.
        const bool breaksLink =
            (tokens.size() == 4 || tokens.size() == 5) && tokens.equals(1, "break");
        // An update may carry optional time=, unit=, id=, name=, keep= and keepslides= tokens
        // besides source= and file=.
        const bool updatesLinks =
            tokens.size() >= 4 && tokens.size() <= 10 && tokens.equals(1, "update");
        if (!readsLinks && !breaksLink && !updatesLinks)
        {
            LOG_ERR("Bad syntax for: " << firstLine);
            sendTextFrameAndLogError("error: cmd=slidelink kind=syntax");
            return false;
        }

        return forwardToChild(firstLine, docBroker);
    }
    else if (tokens.equals(0, "createvectorthumbnail"))
    {
        // A thumbnail carries the images and fonts of the slide, so it puts the content of the
        // document in a file of its own, the way an export does.
        if (!allowsCleanExport())
        {
            LOG_WRN("Refusing to write a vector thumbnail: the host allows no export");
            return sendTextFrameAndLogError("error: cmd=createvectorthumbnail kind=noexport");
        }

        return forwardToChild(firstLine, docBroker);
    }
#if !MOBILEAPP
    else if (tokens.equals(0, "exportslides"))
    {
        if (!RemoteDocumentBroker::isEnabled())
        {
            LOG_WRN("Refusing to write the pages of a document out: remote_links is disabled");
            return sendTextFrame("exportslides: {\"status\":\"failed\",\"kind\":\"disabled\"}");
        }

        // Writing pages out puts the content of the document in a file of its own. A host
        // that allows no export, or that has what leaves the document watermarked, is
        // answered here, before any page is written. This holds for the session a browser
        // drives and for the one another document reads a source through alike.
        if (!allowsCleanExport())
        {
            LOG_WRN("Refusing to write the pages of a document out: the host allows no export");
            // The request is answered by the frame that answers every request for these pages,
            // so a view waiting on them hears the answer to its own request.
            return sendTextFrame("exportslides: {\"status\":\"failed\",\"kind\":\"noexport\"}");
        }

        return forwardToChild(firstLine, docBroker);
    }
#endif // !MOBILEAPP
    else if (tokens.equals(0, "outlinestate") ||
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
             tokens.equals(0, "clipboardhascontents") ||
             tokens.equals(0, "gettextselection") ||
             tokens.equals(0, "paste") ||
             tokens.equals(0, "insertfile") ||
             tokens.equals(0, "insertfilelist") ||
             tokens.equals(0, "videoposter") ||
             tokens.equals(0, "filepickerresult") ||
             tokens.equals(0, "slideimport") ||
             tokens.equals(0, "key") ||
             tokens.equals(0, "textinput") ||
             tokens.equals(0, "windowkey") ||
             tokens.equals(0, "mouse") ||
             tokens.equals(0, "windowmouse") ||
             tokens.equals(0, "windowgesture") ||
             tokens.equals(0, "resetselection") ||
             tokens.equals(0, "saveas") ||
             tokens.equals(0, "exportas") ||
             tokens.equals(0, "selectgraphic") ||
             tokens.equals(0, "inplaceobjectarea") ||
             tokens.equals(0, "selecttext") ||
             tokens.equals(0, "windowselecttext") ||
             tokens.equals(0, "setpage") ||
             tokens.equals(0, "uno") ||
             tokens.equals(0, "urp") ||
             tokens.equals(0, "editwithpassword") ||
             tokens.equals(0, "useractive") ||
             tokens.equals(0, "userinactive") ||
             tokens.equals(0, "paintwindow") ||
             tokens.equals(0, "windowcommand") ||
             tokens.equals(0, "asksignaturestatus") ||
             tokens.equals(0, "rendershapeselection") ||
             tokens.equals(0, "resizewindow") ||
             tokens.equals(0, "removetextcontext") ||
             tokens.equals(0, "textcursor") ||
             tokens.equals(0, "setcellcursor") ||
             tokens.equals(0, "rendersearchresult") ||
             tokens.equals(0, "geta11yfocusedparagraph") ||
             tokens.equals(0, "geta11ycaretposition") ||
             tokens.equals(0, "seta11ycaretincell") ||
             tokens.equals(0, "getpresentationinfo") ||
             tokens.equals(0, "getslidesections") ||
             tokens.equals(0, "getslidecontenthashes") ||
             tokens.equals(0, "slideshowfollow"))
    {
#if !MOBILEAPP
        if (tokens.equals(0, "uno"))
        {
            if (tokens.startsWith(1, "vnd.sun.star.script:"))
            {
                if (!ConfigUtil::getConfigValue<bool>("security.enable_macros_execution", false))
                {
                    LOG_WRN("Dropping script command because macro execution is disabled");
                    return true;
                }
                if (isReadOnly())
                {
                    LOG_WRN("Dropping script command from a read-only session");
                    return true;
                }
            }
            else if (!tokens.startsWith(1, ".uno:"))
            {
                LOG_WRN("Dropping uno command that is not a .uno: or script command");
                return true;
            }
            if (tokens.equals(1, ".uno:PrepareSignature") || tokens.equals(1, ".uno:DownloadSignature"))
            {
                return handleSignatureAction(tokens);
            }
            // Host locked the security marking (per-file/per-token UserCanChangeSecurityLabel):
            // drop the command so the label dialog never opens in core, blocking apply/change/
            // remove together. Dropped here, before forwarding to the child, so the kit/core
            // never sees it regardless of what the client sends.
            // The engine finds the command by its name in any letter case.
            if (Util::iequal(COOLProtocol::getUnoCommandName(tokens[1]), "SecurityLabel") &&
                _wopiFileInfo && !_wopiFileInfo->getUserCanChangeSecurityLabel())
            {
                LOG_WRN("Blocking .uno:SecurityLabel: host set UserCanChangeSecurityLabel=false");
                return true;
            }
            // The kit sets the modified state to track saves, and a client never sets it.
            if (COOLProtocol::isSetModifiedCommand(tokens[1]))
            {
                LOG_WRN("Dropping " << tokens[1] << " from a client");
                return true;
            }
            // Only coolwsd answers a security label request, with the decision of the file plugin.
            if (Util::iequal(COOLProtocol::getUnoCommandName(tokens[1]), "SecurityLabelAnswer"))
            {
                LOG_WRN("Dropping " << tokens[1] << " from a client");
                return true;
            }
        }
#endif

        if (tokens.equals(0, "key"))
        {
            _keyEvents++;

            // Suppress Ctrl+q, which exits Core immediately.
            // key type=input char=0 key=8720
            if (tokens.size() >= 4 && tokens.equals(2, "char=0") && tokens.equals(3, "key=8720"))
            {
                LOG_DBG("Suppressing Ctrl+q");
                return true;
            }
        }

        if (isEditable() && COOLProtocol::tokenIndicatesDocumentModification(tokens))
        {
            docBroker->updateLastModifyingActivityTime();
        }

        if ((tokens.equals(0, "saveas") || tokens.equals(0, "exportas")) && !_isConvertTo &&
            !Util::isMobileApp() && _wopiFileInfo && _wopiFileInfo->getUserCanNotWriteRelative())
        {
            LOG_WRN("Refusing [" << tokens[0] << "], the host allows no new file");
            sendTextFrameAndLogError("error: cmd=" + tokens[0] + " kind=saveasfailed");
            return true;
        }

        if (tokens.equals(0, "exportas") && _wopiFileInfo && _wopiFileInfo->getDisableExport())
        {
            LOG_WRN("Refusing [exportas], the host has disabled export for this session");
            sendTextFrameAndLogError("error: cmd=exportas kind=saveasfailed");
            return true;
        }

        if (!filterMessage(firstLine))
        {
            const std::string dummyFrame = "dummymsg";
            return forwardToChild(dummyFrame, docBroker);
        }

#if !MOBILEAPP
        if (tokens.equals(0, "insertfile") && tokens.equals(2, "type=comparedocumentsurl"))
            return handleCompareDocumentsUrl(firstLine, tokens, docBroker);
#endif

        if (tokens.equals(0, "slideshowfollow"))
        {
            std::string msg = tokens.substrFromToken(0);
            if(tokens.equals(1, "newfollowmepresentation"))
            {
                docBroker->setIsFollowmeSlideShowOn(true);
                // The session that starts the slideshow presents, so the others learn its view
                // from the server.
                docBroker->setLeaderViewId(getKitViewId());
                msg = "slideshowfollow newfollowmepresentation " + leaderViewIdJSON(docBroker);
            }
            else if(tokens.equals(1, "endpresentation"))
            {
                docBroker->setIsFollowmeSlideShowOn(false);
                docBroker->setLeaderViewId(-1);
            }
            else if(tokens.equals(1, "effect")){
                Poco::JSON::Parser parser;
                auto result = parser.parse(tokens[2]);
                int effectNumber = JsonUtil::getJSONValue<int>(result.extract<Poco::JSON::Object::Ptr>(), "currentEffect");
                docBroker->setLeaderEffect(effectNumber);
            }
            else if(tokens.equals(1, "displayslide")) {
                Poco::JSON::Parser parser;
                auto result = parser.parse(tokens[2]);
                int slideNumber = JsonUtil::getJSONValue<int>(result.extract<Poco::JSON::Object::Ptr>(), "currentSlide");
                docBroker->setLeaderSlide(slideNumber);
                docBroker->setLeaderEffect(0);
            }
            docBroker->broadcastMessageToOthers(msg, client_from_this());
            return true;
        }

        return forwardToChild(std::string(buffer, length), docBroker);
    }
    else if (tokens.equals(0, "attemptlock"))
    {
        return attemptLock(docBroker);
    }
    else if (tokens.equals(0, "blockingcommandstatus"))
    {
        return forwardToChild(std::string(buffer, length), docBroker);
    }
    else if (tokens.equals(0, "toggletiledumping"))
    {
        return forwardToChild(std::string(buffer, length), docBroker);
    }
    else if (tokens.equals(0, "getslide"))
    {
        return handleGetSlideRequest(tokens, docBroker);
    }
    else if (tokens.equals(0, "updateviewsettings") && tokens.size() >= 2)
    {
        // Applies the AI/Zotero/signature credentials to this session (WOPI-free).
        // On the desktop apps this is how the native settings reach the session.
        return handleUpdateViewSettings(firstLine);
    }

#if !MOBILEAPP
    else if (tokens.equals(0, "reloadconfig"))
    {
        // The settings dialog has just written this user's document settings.
        // They are read when a document opens, so the document in front of
        // them is still running with what it read then. The apps have a path
        // of their own for this, taken when the shell writes the file.
        docBroker->reinstallUserPresets(client_from_this());
    }
    else if (tokens.equals(0, "routetokensanitycheck"))
    {
        Admin::instance().routeTokenSanityCheck();
    }
    else if (tokens.equals(0, "updateviewmode") && tokens.size() >= 2)
    {
        return handleUpdateViewMode(tokens);
    }
    else if (tokens.equals(0, "browsersetting") && tokens.size() >= 3)
    {
        std::string action, json;
        if (getTokenString(tokens[1], "action", action) && action == "update" &&
            getTokenString(tokens, "json", json))
        {
            // The settings file is written out again with the changes, unless the
            // client says the file already holds them: then only the copies are
            // brought up to date.
            std::string upload;
            (void)getTokenString(tokens, "upload", upload);
            try
            {
                updateBrowserSettingsJSON(json);
                COOLWSD::syncUsersBrowserSettings(getUserId(), docBroker->getPid(), json);
                if (upload != "false")
                    uploadBrowserSettingsToWopiHost();
            }
            catch (const std::exception& exc)
            {
                LOG_WRN("Failed to upload browsersetting json for session ["
                        << getId() << "] with error[" << exc.what() << ']');
            }
        }
    }
    else if (tokens.equals(0, "requestcollabediting")) {
        if (isReadOnly()) {
            return false;
        }
        if (auto const poll = COOLWSD::getWebServerPoll()) {
            poll->addCallback(
                [docKey = docBroker->getDocKey(), userId = getUserId(), username = getUserName()] {
                    if (auto const collabBroker = findCollabBroker(docKey)) {
                        collabBroker->askLocalEditorsToJoin(userId, username);
                    }
                });
        }
        return true;
    }
#endif
    else if (tokens.equals(0, "callextension"))
    {
        if (!allowsExtensions())
        {
            LOG_WRN("Dropping callextension from a session where extensions are off");
            return true;
        }
        return runExtensionCall(std::string_view(buffer, length), tokens, docBroker);
    }
    else if (tokens.equals(0, "proxyreturn"))
    {
        return forwardToChild(std::string(buffer, length), docBroker);
    }
    else
    {
        LOG_ERR("Session [" << getId() << "] got unknown command [" << tokens[0] << ']');
        sendTextFrameAndLogError("error: cmd=" + tokens[0] + " kind=unknown");
    }

    return false;
}

#if !MOBILEAPP
void ClientSession::uploadBrowserSettingsToWopiHost()
{
    std::ostringstream jsonStream;
    _browserSettingsJSON->stringify(jsonStream, 2);
    uploadSettingsToWopiHost("/settings/userconfig/browsersetting/browsersetting.json",
                             jsonStream.str(), "browsersetting");
}

void ClientSession::uploadSettingsToWopiHost(const std::string& filePath,
                                             const std::string& jsonBody,
                                             const std::string& settingName)
{
    try
    {
        const Authorization& auth = getAuthorization();
        Poco::URI uriObject = DocumentBroker::getPresetUploadBaseUrl(_uriPublic);

        // A relative URI has no host to send the request to.
        if (uriObject.isRelative())
        {
            LOG_WRN("Not uploading " << settingName << ": WOPI base URL ["
                                     << Anonymizer::anonymizeUrl(uriObject.toString())
                                     << "] is relative");
            return;
        }

        uriObject.addQueryParameter("fileId", filePath);
        auth.authorizeURI(uriObject);

        const std::string uriAnonym = Anonymizer::anonymizeUrl(uriObject.toString());

        auto httpRequest = StorageConnectionManager::createHttpRequest(uriObject, auth);
        httpRequest.setVerb(http::Request::VERB_POST);
        auto httpSession = StorageConnectionManager::getWopiHttpSession(uriObject);

        httpRequest.setBody(jsonBody, "application/json; charset=utf-8");

        const std::string logPfx = getLogPrefix();
        http::Session::FinishedCallback finishedCallback =
            [uriAnonym, logPfx, settingName](const std::shared_ptr<http::Session>& wopiSession)
        {
            wopiSession->asyncShutdown();

            const std::shared_ptr<const http::Response> httpResponse = wopiSession->response();
            const http::StatusLine statusLine = httpResponse->statusLine();
            if (statusLine.statusCode() != http::StatusCode::OK)
            {
                LOG_ERR_S(logPfx << "Failed to upload updated " << settingName << " to wopiHost["
                                 << uriAnonym << "] with status[" << statusLine.reasonPhrase()
                                 << ']');
                return;
            }
            LOG_TRC_S(logPfx << "Successfully uploaded " << settingName << " to wopiHost");
        };

        LOG_DBG("Uploading " << settingName << " to wopiHost[" << uriAnonym << ']');
        httpSession->setFinishedHandler(std::move(finishedCallback));
        httpSession->asyncRequest(httpRequest, COOLWSD::getWebServerPoll());
    }
    catch (const std::exception& e)
    {
        LOG_ERR("Failed to upload " << settingName << " to WOPI host: " << e.what());
    }
}

void ClientSession::uploadViewSettingsToWopiHost()
{
    std::ostringstream jsonStream;
    _viewSettingsJSON->stringify(jsonStream, 2);
    uploadSettingsToWopiHost("/settings/userconfig/viewsetting/viewsetting.json", jsonStream.str(),
                             "viewsetting");
}

void ClientSession::uploadServerPrivateInfoToWopiHost()
{
    Poco::JSON::Object::Ptr serverInfo;
    if (getServerPrivateInfo().empty() || !JsonUtil::parseJSON(getServerPrivateInfo(), serverInfo) ||
        !serverInfo)
        return;

    Poco::JSON::Object::Ptr body = new Poco::JSON::Object();
    for (const std::string_view& field : ServerPrivateInfo::Fields)
    {
        const std::string name(field);
        std::string value;
        JsonUtil::findJSONValue(serverInfo, name, value);
        body->set(name, value);
    }

    uploadSettingsToWopiHost(std::string(ServerPrivateInfo::FilePath), JsonUtil::jsonToString(body),
                             std::string(ServerPrivateInfo::GroupName));
}
#endif // !MOBILEAPP

// The AI credential resolution below (and the helpers it uses) is needed on the
// desktop apps too: handleUpdateViewSettings applies the native AI settings to
// the session so the AI proxy can authenticate.

bool ClientSession::isDisableAISettings() const
{
#if MOBILEAPP
    // No WOPI host on the desktop apps, so nothing disables AI settings here.
    return false;
#else
    return _wopiFileInfo && _wopiFileInfo->getDisableAISettings();
#endif
}

namespace
{

bool isProprietaryModel(const std::string& model)
{
    if (model.empty())
        return false;

    if (model.starts_with("gpt-") && !model.starts_with("gpt-oss"))
        return true;
    // OpenAI o-series reasoning models
    if (model.starts_with("o1") || model.starts_with("o3") || model.starts_with("o4"))
        return true;
    if (model.starts_with("claude-"))
        return true;
    if (model.starts_with("gemini-"))
        return true;
    return false;
}

bool isKnownCloudProvider(const std::string& url)
{
    if (url.empty())
        return false;

    std::string host;
    try
    {
        host = Poco::URI(url).getHost();
    }
    catch (const std::exception&)
    {
        return false;
    }

    // Convert to lowercase for comparison.
    std::transform(host.begin(), host.end(), host.begin(),
                   [](unsigned char c) { return std::tolower(c); });

    static const std::string cloudDomains[] = {
        "api.openai.com",   "api.anthropic.com", "generativelanguage.googleapis.com",
        "api.mistral.ai",   "openrouter.ai",     "api.deepseek.com",
        "api.together.xyz", "api.fireworks.ai",
    };

    for (const auto& domain : cloudDomains)
        if (host == domain)
            return true;

    return false;
}

// Ethical AI rating: A (open+self-hosted), B (open+cloud), C (proprietary), U (unknown).
std::string computeEthicalRating(const std::string& model, const std::string& url)
{
    if (model.empty())
        return "U";

    if (isProprietaryModel(model))
        return "C";

    return isKnownCloudProvider(url) ? "B" : "A";
}

} // anonymous namespace

std::string ClientSession::resolveAISetting(Poco::JSON::Object::Ptr& viewSettings,
                                            const Poco::JSON::Object::Ptr& userPrivateInfoObj,
                                            bool& viewSettingsMutated, const std::string& vsKey,
                                            const std::string& upiKey,
                                            const std::string& cfgKey) const
{
    std::string value;
    // When users are locked to the central endpoint, ignore any per-user
    // View Settings / UserPrivateInfo and use only the coolwsd.xml value,
    // so a user cannot point AI at their own endpoint via the settings UI,
    // stale stored settings, or a crafted updateviewsettings request.
    if (ConfigUtil::getConfigValue<bool>("ai.allow_user_settings", true))
    {
        if (viewSettings)
            JsonUtil::findJSONValue(viewSettings, vsKey, value);
        if (value.empty() && userPrivateInfoObj)
        {
            JsonUtil::findJSONValue(userPrivateInfoObj, upiKey, value);
            if (!value.empty() && viewSettings)
            {
                LOG_INF("Migrating field [" << vsKey << "] from user private info");
                viewSettings->set(vsKey, value);
                viewSettingsMutated = true;
            }
        }
    }
    if (value.empty())
        value = ConfigUtil::getConfigValue<std::string>(cfgKey, "");
    return value;
}

bool ClientSession::resolveAndApplyAICredentials(Poco::JSON::Object::Ptr& viewSettings,
                                                 const Poco::JSON::Object::Ptr& userPrivateInfoObj,
                                                 bool disableAISettings, bool& viewSettingsMutated,
                                                 std::string& outModel, std::string& outRating)
{
    const std::string apiKey =
        resolveAISetting(viewSettings, userPrivateInfoObj, viewSettingsMutated, "aiProviderAPIKey",
                         "AIProviderAPIKey", "ai.api_key");
    const std::string model =
        resolveAISetting(viewSettings, userPrivateInfoObj, viewSettingsMutated, "aiProviderModel",
                         "AIProviderModel", "ai.model");
    const std::string url = resolveAISetting(viewSettings, userPrivateInfoObj, viewSettingsMutated,
                                             "aiProviderURL", "AIProviderURL", "ai.api_url");

    setAIProviderAPIKey(apiKey);
    setAIProviderModel(model);
    setAIProviderURL(url);

    // On a server the API key is optional: self-hosted, OpenAI-compatible
    // endpoints (Ollama, vLLM, LM Studio) often accept requests without
    // one, so a provider is usable once it has a base URL and a model.
    // The key, when present, is sent as a Bearer token by the chat
    // request path. AI is enabled server-wide by the ai.enabled switch.
    // AI is refused for an anonymous user (for example a public share-link
    // visitor with no account), so a server-wide provider is not spent on
    // them.
    // The apps enable AI per-user via the Options dialog, and they fetch
    // the provider's model list natively with a request that
    // authenticates with the API key, so a provider needs a key to
    // complete setup there.
    const bool providerAllowed =
        Util::isMobileApp()
            ? !apiKey.empty()
            : ConfigUtil::getConfigValue<bool>("ai.enabled", false) && !isAnonymousUser();
    const bool configured =
        providerAllowed && !disableAISettings && !model.empty() && !url.empty();
    outModel = configured ? model : std::string{};
    outRating = configured ? computeEthicalRating(model, url) : "U";
    return configured;
}

void ClientSession::resolveAndApplyAIImageCredentials(
    Poco::JSON::Object::Ptr& viewSettings, const Poco::JSON::Object::Ptr& userPrivateInfoObj,
    bool& viewSettingsMutated)
{
    setAIImageProviderAPIKey(resolveAISetting(viewSettings, userPrivateInfoObj, viewSettingsMutated,
                                              "aiImageProviderAPIKey", "AIImageProviderAPIKey",
                                              "ai.image_api_key"));
    setAIImageProviderURL(resolveAISetting(viewSettings, userPrivateInfoObj, viewSettingsMutated,
                                           "aiImageProviderURL", "AIImageProviderURL",
                                           "ai.image_api_url"));
    setAIImageModel(resolveAISetting(viewSettings, userPrivateInfoObj, viewSettingsMutated,
                                     "aiImageModel", "AIImageModel", "ai.image_model"));
    setAIImageSize(resolveAISetting(viewSettings, userPrivateInfoObj, viewSettingsMutated,
                                    "aiImageSize", "AIImageSize", "ai.image_size"));
}

void ClientSession::restoreKeptViewSettingSecrets(Poco::JSON::Object::Ptr& viewSettings)
{
    if (!viewSettings)
        return;

    const Poco::SharedPtr<Poco::JSON::Object> stored = getViewSettingsJSON();

    // A field the browser left untouched arrives flagged to keep and with an
    // empty value. Put back the value the session already holds so applying the
    // settings does not wipe it; fall back to the stored settings for fields
    // the session has not applied yet (zotero and signature are applied on an
    // updateviewsettings, not at load). Then drop the transport-only flag. The
    // fields here must match ViewSettings::SecretFields.
    auto keep = [&](const std::string& field, const std::string& applied)
    {
        const std::string flag = field + std::string(SettingsSecrets::StoredFlagSuffix);
        bool wantKeep = false;
        if (viewSettings->has(flag))
        {
            JsonUtil::findJSONValue(viewSettings, flag, wantKeep);
            viewSettings->remove(flag);
        }
        if (!wantKeep)
            return;
        std::string value = applied;
        if (value.empty() && stored)
            JsonUtil::findJSONValue(stored, field, value);
        viewSettings->set(field, value);
    };

    keep("aiProviderAPIKey", getAIProviderAPIKey());
    keep("aiImageProviderAPIKey", getAIImageProviderAPIKey());
    keep("zoteroAPIKey", getZoteroAPIKey());
    keep("signatureKey", getSignatureKey());
}

bool ClientSession::handleUpdateViewSettings(const std::string& firstLine)
{
    const std::string jsonPayload = firstLine.substr(strlen("updateviewsettings "));

    Poco::JSON::Object::Ptr viewSettings;
    if (!JsonUtil::parseJSON(jsonPayload, viewSettings))
    {
        LOG_WRN("Failed to parse updateviewsettings JSON");
        return true;
    }

    // The secrets that the page left untouched (which the "viewsetting:" answer below carries blank
    // and flagged again, as the page sent them, unless it leaves them out altogether):
    std::vector<std::string> keptSecrets;
    for (std::string_view const & field: ViewSettings::SecretFields) {
        std::string const name(field);
        std::string const flag = name + std::string(SettingsSecrets::StoredFlagSuffix);
        bool kept = false;
        JsonUtil::findJSONValue(viewSettings, flag, kept);
        if (kept) {
            keptSecrets.push_back(name);
        }
    }

#if MOBILEAPP && DOCS_SHARE_PROCESS
    // The page of an integrator's editor frame (from the remote server's origin) gets the AI
    // providers and their keys from the stored settings, whatever it sends instead (as each stored
    // key belongs to its stored provider), and so does the page of a document without DocumentData
    // (whose ID outlived the document that it was created for, which may have been in such a
    // frame):
    if (std::shared_ptr<DocumentBroker> const docBroker = getDocumentBroker()) {
        DocumentData const * const data = DocumentData::getIfExists(docBroker->getMobileAppDocId());
        if (data == nullptr || data->inEditorFrame) {
            Poco::JSON::Object::Ptr stored = getViewSettingsJSON();
#if APP_HAS_SETTINGS_STORE
            // The stored settings are read again, because the user may have changed them in the
            // Options dialog since this document was loaded.
            const Desktop::FileResult vs = Desktop::fetchSettingsFile(
                "settings/userconfig/viewsetting/viewsetting.json");
            if (!vs.content.empty()) {
                Poco::JSON::Object::Ptr current;
                if (JsonUtil::parseJSON(vs.content, current)) {
                    stored = current;
                }
            }
#endif
            for (char const * field:
                 {"aiProviderAPIKey", "aiProviderURL", "aiProviderModel", "aiImageProviderAPIKey",
                  "aiImageProviderURL", "aiImageModel"})
            {
                std::string value;
                if (stored && JsonUtil::findJSONValue(stored, field, value)) {
                    viewSettings->set(field, value);
                } else {
                    viewSettings->remove(field);
                }
                viewSettings->remove(field + std::string(SettingsSecrets::StoredFlagSuffix));
            }
            // The signatureKey that the page flags as kept stays blank (the stored signing key is
            // only for local documents):
            viewSettings->remove("signatureKey" + std::string(SettingsSecrets::StoredFlagSuffix));
        }
    }
#endif

    // The browser never receives stored secrets, so a save it did not change
    // arrives asking to keep them. Put those back before the settings are
    // applied, so the session keeps working with its current credentials.
    restoreKeptViewSettingSecrets(viewSettings);

    bool viewSettingsMutated = false;
    std::string resolvedModel, resolvedRating;
    const bool aiConfigured =
        resolveAndApplyAICredentials(viewSettings, /*userPrivateInfoObj=*/nullptr,
                                     isDisableAISettings(), viewSettingsMutated,
                                     resolvedModel, resolvedRating);

    resolveAndApplyAIImageCredentials(viewSettings, /*userPrivateInfoObj=*/nullptr,
                                      viewSettingsMutated);

    std::string aiRequestTimeout;
    JsonUtil::findJSONValue(viewSettings, "aiRequestTimeout", aiRequestTimeout);
    setAIRequestTimeout(aiRequestTimeout);

    std::string zoteroAPIKey, signatureCert, signatureKey, signatureCa;
    JsonUtil::findJSONValue(viewSettings, "zoteroAPIKey", zoteroAPIKey);
    JsonUtil::findJSONValue(viewSettings, "signatureCert", signatureCert);
    JsonUtil::findJSONValue(viewSettings, "signatureKey", signatureKey);
    JsonUtil::findJSONValue(viewSettings, "signatureCa", signatureCa);
    setZoteroAPIKey(zoteroAPIKey);
    setSignatureCertificate(signatureCert);
    setSignatureKey(signatureKey);
    setSignatureCa(signatureCa);

    // ChildSession::unoSignatureCommand reads the signing cert/key/ca from
    // getUserPrivateInfo() at dispatch time. On COOL the WOPI flow seeds
    // _userPrivateInfo with whatever the host provides; on the desktop apps
    // nothing else populates it, so the kit would fall back to NSS and complain
    // about a missing Mozilla profile. Mirror the dialog's values into
    // _userPrivateInfo so the kit picks them up regardless of platform.
    if (!signatureCert.empty() || !signatureKey.empty() || !signatureCa.empty())
    {
        Poco::JSON::Object::Ptr upi;
        if (getUserPrivateInfo().empty() || !JsonUtil::parseJSON(getUserPrivateInfo(), upi))
            upi = new Poco::JSON::Object();
        upi->set("SignatureCert", signatureCert);
        upi->set("SignatureKey", signatureKey);
        upi->set("SignatureCa", signatureCa);
        setUserPrivateInfo(JsonUtil::jsonToString(upi));
    }

    // Strip sensitive fields before sending sanitized version to client
    viewSettings->remove("aiProviderAPIKey");
    viewSettings->remove("aiProviderModel");
    viewSettings->remove("aiProviderURL");
    viewSettings->remove("aiImageProviderAPIKey");
    viewSettings->remove("aiImageProviderURL");
    viewSettings->remove("aiImageModel");

    for (std::string const & name: keptSecrets) {
        if (viewSettings->has(name)) {
            viewSettings->set(name, std::string());
            viewSettings->set(name + std::string(SettingsSecrets::StoredFlagSuffix), true);
        }
    }

    viewSettings->set("aiConfigured", aiConfigured);
    if (aiConfigured)
        viewSettings->set("aiModelName", resolvedModel);
    viewSettings->set("aiEthicalRating", resolvedRating);

    sendTextFrame("viewsetting: " + JsonUtil::jsonToString(viewSettings));

    LOG_DBG("Updated view settings for session [" << getId() << "], aiConfigured=" << aiConfigured);
    return true;
}

#if !MOBILEAPP
bool ClientSession::handleUpdateViewMode(const StringVector& tokens)
{
    std::string mode;
    if (!getTokenString(tokens[1], "mode", mode) ||
        (mode != "normal" && mode != "notes" && mode != "master" && mode != "multipage"))
    {
        LOG_WRN("Ignoring updateviewmode with invalid payload [" << tokens[1] << ']');
        return true;
    }

    const std::shared_ptr<DocumentBroker> docBroker = getDocumentBroker();
    if (!docBroker)
        return true;

    // The per-user dimension is implicit in where viewsetting.json lives, so we
    // only key by document here. docKey is path-based (token/host stripped), so
    // it is stable across reopens of the same document.
    const std::string& docKey = docBroker->getDocKey();

    // Bound the growth of viewsetting.json: keep at most this many documents,
    // evicting the least-recently-updated entry when over the cap.
    constexpr std::size_t MaxRememberedDocs = 100;

    if (!_viewSettingsJSON)
        _viewSettingsJSON = new Poco::JSON::Object();

    Poco::JSON::Object::Ptr modes;
    if (_viewSettingsJSON->has("presentationViewModes"))
        modes = _viewSettingsJSON->getObject("presentationViewModes");
    if (!modes)
    {
        modes = new Poco::JSON::Object();
        _viewSettingsJSON->set("presentationViewModes", modes);
    }

    // Nothing changed: don't generate a redundant WOPI upload.
    if (modes->has(docKey))
    {
        const Poco::JSON::Object::Ptr existing = modes->getObject(docKey);
        std::string existingMode;
        if (existing)
            JsonUtil::findJSONValue(existing, "mode", existingMode);
        if (existingMode == mode)
            return true;
    }

    Poco::JSON::Object::Ptr entry = new Poco::JSON::Object();
    entry->set("mode", mode);
    entry->set("updatedAt", static_cast<Poco::Int64>(Poco::Timestamp().epochTime()));
    modes->set(docKey, entry);

    // Timestamped LRU eviction: while over the cap, drop the oldest updatedAt.
    while (modes->size() > MaxRememberedDocs)
    {
        std::string oldestKey;
        Poco::Int64 oldestTs = std::numeric_limits<Poco::Int64>::max();
        for (const auto& name : modes->getNames())
        {
            const Poco::JSON::Object::Ptr e = modes->getObject(name);
            const Poco::Int64 ts = e ? e->optValue<Poco::Int64>("updatedAt", 0) : 0;
            if (ts < oldestTs)
            {
                oldestTs = ts;
                oldestKey = name;
            }
        }
        if (oldestKey.empty())
            break;
        modes->remove(oldestKey);
    }

    uploadViewSettingsToWopiHost();

    LOG_DBG("Stored presentation view mode [" << mode << "] for docKey [" << docKey
            << "], remembered docs=" << modes->size());
    return true;
}

void ClientSession::updateBrowserSettingsJSON(const std::string& json)
{
    Poco::JSON::Parser parser;
    auto result = parser.parse(json);
    const auto& extractedObject = result.extract<Poco::JSON::Object::Ptr>();
    for (const auto& key : extractedObject->getNames())
    {
        // Every value in the message is text, and it is written to the file as that text.
        const Poco::Dynamic::Var value = extractedObject->get(key);
        std::vector<std::string> vec = Util::splitStringToVector(key, '.');
        if (vec.size() == 2)
        {
            const std::string& parentKey = vec[0];
            const std::string& childKey = vec[1];
            if (!childKey.empty() && !parentKey.empty())
            {
                Poco::JSON::Object::Ptr jsonObject;
                if (_browserSettingsJSON->has(parentKey))
                    jsonObject = _browserSettingsJSON->getObject(parentKey);
                else
                    jsonObject = new Poco::JSON::Object();

                jsonObject->set(childKey, value);
                _browserSettingsJSON->set(parentKey, jsonObject);
            }
        }
        else
        {
            _browserSettingsJSON->set(key, value);
        }
    }
}
#endif

void ClientSession::overrideDocOption()
{
    if (!_sentBrowserSetting)
    {
        LOG_DBG("Browser settings not fetched, skipping DocOption override.");
        return;
    }

    std::string darkTheme, darkBackgroundForTheme, accessibilityState;
    JsonUtil::findJSONValue(_browserSettingsJSON, "darkTheme", darkTheme);
    clearIfInvalidBrowserSetting(LoadOption::DarkTheme, darkTheme);
    JsonUtil::findJSONValue(_browserSettingsJSON, "accessibilityState", accessibilityState);
    Poco::JSON::Object::Ptr darkBackgroundObj =
        _browserSettingsJSON->getObject("darkBackgroundForTheme");

    // follow darkTheme preference if darkBackgroundForTheme is not set
    if (darkBackgroundObj.isNull())
    {
        if (!darkTheme.empty())
            setDarkBackground(darkTheme);
    }
    else
    {
        JsonUtil::findJSONValue(darkBackgroundObj, darkTheme == "true" ? "dark" : "light",
                                darkBackgroundForTheme);
        clearIfInvalidBrowserSetting(LoadOption::DarkBackground, darkBackgroundForTheme);
    }

    if (!darkTheme.empty())
    {
        setDarkTheme(darkTheme);
        LOG_DBG("Overriding parsed docOption darkTheme[" << darkTheme << ']');
    }

    if (!darkBackgroundForTheme.empty())
    {
        setDarkBackground(darkBackgroundForTheme);
        LOG_DBG("Overriding parsed docOption darkBackgroundForTheme[" << darkBackgroundForTheme
                                                                      << ']');
    }

    // The automatic spell checking choice is stored per document type, because a
    // spreadsheet of codes and abbreviations wants a different default from a text
    // document. Which one applies is only known once the document is loaded, so
    // hand the kit every choice that was made and let it pick.
    //
    // A setting written before the choice became per document type names no type: it
    // was whatever the user last chose in any application, so it still stands for the
    // document types that shared its default. Calc no longer does, and is left to its
    // own default of off. The browser migrates its own copy of that setting on
    // startup, but this one lives in the integrator's store, which a client cannot
    // rewrite, so the untyped value has to keep being read here.
    std::string shared;
    JsonUtil::findJSONValue(_browserSettingsJSON, "spellOnline", shared);

    std::string spellOnline;
    for (const std::string_view docType : { "text", "spreadsheet", "presentation", "drawing" })
    {
        std::string value;
        if (Poco::JSON::Object::Ptr docTypeObj = _browserSettingsJSON->getObject(std::string(docType)))
            JsonUtil::findJSONValue(docTypeObj, "spellOnline", value);
        if (value.empty() && docType != "spreadsheet")
            value = shared;
        if (value.empty())
            continue;

        if (!spellOnline.empty())
            spellOnline += ',';
        spellOnline += docType;
        spellOnline += ':';
        spellOnline += value;
    }

    clearIfInvalidBrowserSetting(LoadOption::SpellOnline, spellOnline);
    if (!spellOnline.empty())
    {
        setSpellOnline(spellOnline);
        LOG_DBG("Overriding parsed docOption spellOnline[" << spellOnline << ']');
    }

    if (!accessibilityState.empty())
    {
        setAccessibilityState(accessibilityState == "true" ? true : false);
        LOG_DBG("Overriding parsed docOption accessibilityState[" << accessibilityState << ']');
    }
}

bool ClientSession::parseRectangle(const std::string& text, Util::Rectangle& rectangle)
{
    StringVector parts(StringVector::tokenize(text, ','));
    if (parts.size() < 4)
        return false;

    int x = 0, y = 0, width = 0, height = 0;
    if (!stringToInteger(parts[0], x) || !stringToInteger(parts[1], y) ||
        !stringToInteger(parts[2], width) || !stringToInteger(parts[3], height))
        return false;

    rectangle = Util::Rectangle(x, y, width, height);
    return true;
}

void ClientSession::sendLastViewPosition(const std::shared_ptr<DocumentBroker>& docBroker)
{
    const DocumentBroker::ViewPosition& position = docBroker->getLastViewPosition();
    if (!position.hasZoom() && !position.hasVisibleArea() && !position.editMode)
        return;

    std::ostringstream oss;
    oss << "viewposition:";
    if (position.editMode)
        oss << " editmode=1";
    if (position.hasZoom())
        oss << " zoompercent=" << position.zoomPercent;
    if (position.hasVisibleArea())
    {
        // Document twips, as the client sends up in clientvisiblearea.
        oss << " x=" << position.visibleArea.getLeft() << " y=" << position.visibleArea.getTop()
            << " width=" << position.visibleArea.getWidth()
            << " height=" << position.visibleArea.getHeight();
    }

    LOG_DBG("Sending the position the last view of this document left: " << oss.str());
    sendTextFrame(oss.str());
}

// The ends the kit reports are thin upright bars, and a corner of one can fall on the next
// character, so selecttext aims at the middle of the height.
static int middleY(const Util::Rectangle& rectangle)
{
    return std::midpoint(rectangle.getTop(), rectangle.getBottom());
}

void ClientSession::restoreLastViewSelection(const std::shared_ptr<DocumentBroker>& docBroker)
{
    const DocumentBroker::ViewPosition& position = docBroker->getLastViewPosition();

    if (position.hasCellAddress())
    {
        // Naming the cell lands on it whatever the view is showing.
        Poco::JSON::Object::Ptr arguments = new Poco::JSON::Object();
        arguments->set("ToPoint", JsonUtil::makePropertyValue("string", position.cellAddress));
        const std::string command = "uno .uno:GoToCell " + JsonUtil::jsonToString(arguments);
        docBroker->forwardToChild(client_from_this(), command);
        LOG_DBG("Put the cursor back on cell [" << position.cellAddress
                                                << "] the last view of this document was on");
        return;
    }

    if (position.hasSelection())
    {
        // start puts the anchor down and end drags to the far edge, leaving the cursor there.
        docBroker->forwardToChild(client_from_this(),
                                  "selecttext type=start x=" +
                                      std::to_string(position.selectionStart.getLeft()) + " y=" +
                                      std::to_string(middleY(position.selectionStart)));
        docBroker->forwardToChild(client_from_this(),
                                  "selecttext type=end x=" +
                                      std::to_string(position.selectionEnd.getRight()) + " y=" +
                                      std::to_string(middleY(position.selectionEnd)));
        LOG_DBG("Put back the selection the last view of this document had");
        return;
    }

    if (position.hasCursor())
    {
        // Both ends at one point leave a cursor there with nothing selected.
        const std::string at = " x=" + std::to_string(position.cursor.getLeft()) + " y=" +
                               std::to_string(middleY(position.cursor));
        docBroker->forwardToChild(client_from_this(), "selecttext type=start" + at);
        docBroker->forwardToChild(client_from_this(), "selecttext type=end" + at);
        LOG_DBG("Put the cursor back where the last view of this document had it");
    }
}

bool ClientSession::resyncAfterReconnect(const StringVector& tokens,
                                         const std::shared_ptr<DocumentBroker>& docBroker)
{
    LOG_INF("Browser of session [" << getId() << "] is back, resyncing its view");

    // The part the browser was on when it lost the connection.
    std::string part;
    for (std::size_t i = 1; i < tokens.size(); ++i)
        if (getTokenString(tokens[i], "part", part))
            break;

    if (!_isTextDocument && !part.empty() && isValidPartId(part))
    {
        _clientSelectedPart = part;
        docBroker->forwardToChild(client_from_this(), "setclientpart part=" + part);
    }

    // A fresh status carries the view id the browser's document layer is rebuilt around.
    _nextStatusReattached = true;
    docBroker->forwardToChild(client_from_this(), "status");

    // useractive makes the kit send everyone a new viewinfo, this view its current part, and the
    // invalidations that fetch the tiles the browser threw away.
    docBroker->forwardToChild(client_from_this(), "useractive");

#if !MOBILEAPP
    // The browser missed any change while its session was parked:
    docBroker->sendLocalEditors(*this);
#endif

    // The reconnect token was seen on the new socket URL, so the browser gets a new one.
    rotateReconnectToken(true);
    return true;
}

bool ClientSession::loadDocument(const char* /*buffer*/, std::size_t /*length*/,
                                 const StringVector& tokens,
                                 const std::shared_ptr<DocumentBroker>& docBroker)
{
    if (tokens.size() < 2)
    {
        // Failed loading ends connection.
        sendTextFrameAndLogError("error: cmd=load kind=syntax");
        return false;
    }

    _viewLoadStart = std::chrono::steady_clock::now();
    LOG_INF("Requesting document load from child.");
    try
    {
        std::string loadPart;
        for (std::size_t i = 1; i < tokens.size(); ++i)
        {
            std::string name;
            std::string value;
            if (!COOLProtocol::parseNameValuePair(tokens[i], name, value))
            {
                LOG_WRN("Unexpected load token [" << tokens[i] << "]. Skipping.");
                continue;
            }

            if (name == "timestamp")
            {
                // The browser sends the document's timestamp, and nothing reads it.
                continue;
            }

#if !MOBILEAPP
            if (name == "remotechain")
            {
                // A headless session names the docKeys already on its connection chain, so a
                // subscription that would close a cycle can be refused. Naming a chain is what
                // makes the connection a headless one.
                if (value.empty())
                    continue;

                if (!RemoteDocumentBroker::isEnabled())
                {
                    LOG_WRN("Refusing to load a view of [" << docBroker->getDocKey()
                            << "] for another document: remote_links is disabled");
                    sendTextFrameAndLogError("error: cmd=load kind=disabled");
                    return false;
                }

                _isRemoteDocumentConnection = true;
                docBroker->addToIncomingDocKeyChain(value);
                continue;
            }
#endif

            const LoadOptionInfo* info = LoadCommand::findOption(name);
            if (!info || !info->isValidBrowserValue)
            {
                LOG_WRN("Ignoring the load option [" << name
                        << "]: a browser's load message does not carry it");
                continue;
            }

            if (!info->isValidBrowserValue(value))
            {
                LOG_WRN("Ignoring the load option [" << name << "]: its value is not valid");
                continue;
            }

            if (!applyBrowserLoadOption(info->option, std::move(value), loadPart))
                LOG_ERR("Nothing applies the load option [" << name << ']');
        }

#if !MOBILEAPP
        // Another document reads this one through a headless session to show its slides and
        // take copies of them. The host's answer for the token names what may leave the
        // document: with a watermark, or export or copy disabled, nothing may, so the
        // session is not loaded at all.
        if (_isRemoteDocumentConnection && !allowsCleanExport())
        {
            LOG_WRN("Refusing to load a headless view of [" << docBroker->getDocKey()
                    << "]: the host allows no export for this user");
            sendTextFrameAndLogError("error: cmd=load kind=noexport");
            return false;
        }

        // Another document reads this one through the view, so it is read-only whatever the host
        // allows the user, with no comments and no tracked changes.
        if (_isRemoteDocumentConnection && isWritable())
        {
            LOG_DBG("Setting the view [" << getId() << "] of a linked document to readonly");
            setWritable(false);
        }
#endif

        disableSpellCheckIfReadOnly();
        overrideDocOption();

        // If an earlier view of this document recorded a part, this view opens on that part.
        const DocumentBroker::ViewPosition& lastPosition = docBroker->getLastViewPosition();
        if (loadPart.empty() && lastPosition.hasPart())
        {
            loadPart = lastPosition.part;
            LOG_DBG("Loading on part " << loadPart << ", where the last view of this document was");
        }

#if defined(QTAPP) || defined(MACOSAPP) || defined(_WIN32)
        // The kit reads SignatureCert/Key/Ca from authorprivateinfo (set at load
        // time and frozen there). On the desktop apps there is no WOPI host to
        // seed _userPrivateInfo, so the engine would fall back to NSS and
        // complain about a missing Mozilla profile. Hydrate it from the user's
        // viewsetting.json so the kit sees the credentials when building the
        // .uno:Signature arguments. All CODA platforms link
        // common/SettingsStorage.cpp and so get the Desktop:: layer; the other
        // app builds stay without signing support until they pick it up.
        {
            const Desktop::FileResult vs = Desktop::fetchSettingsFile(
                "settings/userconfig/viewsetting/viewsetting.json");
            if (!vs.content.empty())
            {
                Poco::JSON::Object::Ptr viewSettings;
                if (JsonUtil::parseJSON(vs.content, viewSettings))
                {
                    // The stored settings, which supply each secret that a page sends back blank
                    // and flagged as kept (a remote page never gets the secrets):
                    setViewSettingsJSON(viewSettings);

                    std::string cert, key, ca;
                    JsonUtil::findJSONValue(viewSettings, "signatureCert", cert);
                    JsonUtil::findJSONValue(viewSettings, "signatureKey", key);
                    JsonUtil::findJSONValue(viewSettings, "signatureCa", ca);
                    // Only a document known to be local gets the stored signing credentials (the
                    // page of a document in an integrator's editor frame comes from the remote
                    // server's origin, and a document without DocumentData, whose ID outlived the
                    // document that it was created for, may have been in such a frame):
                    DocumentData const * const data
                        = DocumentData::getIfExists(docBroker->getMobileAppDocId());
                    if (data != nullptr && !data->inEditorFrame
                        && (!cert.empty() || !key.empty() || !ca.empty()))
                    {
                        Poco::JSON::Object::Ptr upi;
                        if (!getUserPrivateInfo().empty())
                            JsonUtil::parseJSON(getUserPrivateInfo(), upi);
                        if (!upi)
                            upi = new Poco::JSON::Object();
                        upi->set("SignatureCert", cert);
                        upi->set("SignatureKey", key);
                        upi->set("SignatureCa", ca);
                        setUserPrivateInfo(JsonUtil::jsonToString(upi));
                    }
                }
            }
        }
#endif

        auto publicUri = docBroker->getPublicUri();
#ifdef _WIN32
        // See comment in RequestDetails::sanitizeURI()
        auto p = publicUri.getPath();
        if (p.length() > 3 && isalpha(static_cast<unsigned char>(p[0])) && p[1] == ':' &&
            p[2] == '/')
            publicUri.setPath("/" + p);
#endif

        LoadCommand command;
        command.set(LoadOption::Url, publicUri.toString());

        if constexpr (Util::isWopiSupported())
        {
            // if ssl client verification was disabled in online for the wopi server,
            // then exempt that host from ssl host verification also in core
            if (StorageConnectionManager::isStorageVerificationDisabled())
                command.set(LoadOption::VerifyHost, false);
        }

        if (!getUserId().empty() && !getUserName().empty())
        {
            command.set(LoadOption::AuthorId, getUserId());
            command.set(LoadOption::AnonymizedAuthorId, Anonymizer::anonymize(getUserId()));
            command.set(LoadOption::Author, getUserName());
            command.set(LoadOption::AnonymizedAuthor, Anonymizer::anonymize(getUserName()));
        }

        if (!getUserExtraInfo().empty())
        {
            //TODO: could this include PII?
            command.set(LoadOption::AuthorExtraInfo, getUserExtraInfo());
        }

        if (!getUserPrivateInfo().empty())
        {
            command.set(LoadOption::AuthorPrivateInfo, getUserPrivateInfo());
        }

        if (!getServerPrivateInfo().empty())
        {
            command.set(LoadOption::ServerPrivateInfo, getServerPrivateInfo());
        }

        command.set(LoadOption::ReadOnly, isReadOnly());

        if (_isRemoteDocumentConnection)
        {
            command.set(LoadOption::RemoteLink, true);
        }

#if !MOBILEAPP
        if (docBroker->filePluginChecksLabels())
        {
            command.set(LoadOption::SecurityLabelApproval, true);
        }
#endif

        if (isAllowChangeComments())
        {
            command.set(LoadOption::AllowChangeComments, true);
        }

        if (isAllowManageRedlines())
        {
            command.set(LoadOption::AllowManageRedlines, true);
        }

        if (!loadPart.empty())
        {
            command.set(LoadOption::Part, std::move(loadPart));
        }

        if (getHaveDocPassword())
        {
            command.set(LoadOption::Password, getDocPassword());
        }

        if (!getLang().empty())
        {
            command.set(LoadOption::Lang, getLang());
        }

        if (!getDeviceFormFactor().empty())
        {
            command.set(LoadOption::DeviceFormFactor, getDeviceFormFactor());
        }

        if (!getTimezone().empty())
        {
            command.set(LoadOption::Timezone, getTimezone());
        }

        if (!getSpellOnline().empty())
        {
            command.set(LoadOption::SpellOnline, getSpellOnline());
        }

        if (!getFormattingMarks().empty())
        {
            command.set(LoadOption::FormattingMarks, getFormattingMarks());
        }

        if (!getDarkTheme().empty())
        {
            command.set(LoadOption::DarkTheme, getDarkTheme());
        }

        if (!getDarkBackground().empty())
        {
            command.set(LoadOption::DarkBackground, getDarkBackground());
        }

        if (!getFocusRingColor().empty())
        {
            command.set(LoadOption::FocusRingColor, getFocusRingColor());
        }

        if (!getWatermarkText().empty())
        {
            command.set(LoadOption::WatermarkText, getWatermarkText());
            command.set(LoadOption::WatermarkOpacity,
                        ConfigUtil::getConfigValue<double>("watermark.opacity", 0.2));
        }

        if (ConfigUtil::hasProperty("security.enable_macros_execution"))
        {
            command.set(
                LoadOption::EnableMacrosExecution,
                ConfigUtil::getConfigValue<bool>("security.enable_macros_execution", false));
        }

        if (ConfigUtil::hasProperty("security.macro_security_level"))
        {
            command.set(LoadOption::MacroSecurityLevel,
                        ConfigUtil::getConfigValue<int>("security.macro_security_level", 1));
        }

        if (!getInitialClientVisibleArea().empty())
        {
            command.set(LoadOption::ClientVisibleArea, getInitialClientVisibleArea());
        }

        if (!getOriginalDocUrl().empty())
        {
            command.set(LoadOption::OriginalDocumentUrl, getOriginalDocUrl());
        }

        if (!getRecoveredFrom().empty())
        {
            command.set(LoadOption::RecoveredFrom, getRecoveredFrom());
        }

        if (ConfigUtil::getConfigValue<bool>("accessibility.enable", Util::isMobileApp()))
        {
            command.set(LoadOption::AccessibilityState, getAccessibilityState());
        }

        if (getVectorRendering())
        {
            command.set(LoadOption::VectorRendering, true);
        }

        if (_wopiFileInfo && !_wopiFileInfo->getTemplateSource().empty())
        {
            command.set(LoadOption::Template, _wopiFileInfo->getTemplateSource());
        }

        if (_wopiFileInfo && !_wopiFileInfo->getThumbnailSizes().empty())
        {
            std::string sizes;
            const char* separator = "";
            for (const std::string& size : _wopiFileInfo->getThumbnailSizes())
            {
                sizes += separator;
                sizes += size;
                separator = ",";
            }
            command.set(LoadOption::ThumbnailSizes, std::move(sizes));
        }

        if (!getBatchMode().empty())
        {
            command.set(LoadOption::Batch, getBatchMode());
        }

        if (!getInFilterOption().empty())
        {
            command.set(LoadOption::InFilterOptions, getInFilterOption());
        }
        else if (auto it = docBroker->getAdditionalFileUrisJailed().find("template"); it != docBroker->getAdditionalFileUrisJailed().end())
        {
            Poco::JSON::Object::Ptr options = new Poco::JSON::Object();
            options->set("TemplateURL", JsonUtil::makePropertyValue("string", it->second));
            command.set(LoadOption::InFilterOptions, JsonUtil::jsonToString(options));
        }

#if ENABLE_FEATURE_LOCK
        sendLockedInfo();
#endif

#if ENABLE_FEATURE_RESTRICTION
        sendRestrictionInfo();
#endif
        if (docBroker->getIsFollowmeSlideShowOn())
        {
            sendTextFrame("slideshowfollow displayslide {\"currentSlide\": " + std::to_string(docBroker->getLeaderSlide()) +"}");
            sendTextFrame("slideshowfollow effect {\"currentEffect\": " + std::to_string(docBroker->getLeaderEffect()) +"}");
            sendTextFrame("slideshowfollow slideshowfollowon " + leaderViewIdJSON(docBroker));
        }

        // The browser gets its first reconnect token here.
        rotateReconnectToken(true);

        return docBroker->forwardLoadToChild(client_from_this(), std::move(command));
    }
    catch (const Poco::SyntaxException&)
    {
        sendTextFrameAndLogError("error: cmd=load kind=uriinvalid");
    }

    return false;
}

#if ENABLE_FEATURE_LOCK
void ClientSession::sendLockedInfo()
{
    Poco::JSON::Object::Ptr lockInfo = new Poco::JSON::Object();
    CommandControl::LockManager::setTranslationPath(getLang());
    lockInfo->set("IsLockedUser", CommandControl::LockManager::isLockedUser());
    lockInfo->set("IsLockReadOnly", CommandControl::LockManager::isLockReadOnly());

    // Poco:Dynamic:Var does not support std::unordred_set so converted to std::vector
    std::vector<std::string> lockedCommandList(
        CommandControl::LockManager::getLockedCommandList().begin(),
        CommandControl::LockManager::getLockedCommandList().end());
    lockInfo->set("LockedCommandList", lockedCommandList);
    lockInfo->set("UnlockTitle", CommandControl::LockManager::getUnlockTitle());
    lockInfo->set("UnlockLink", CommandControl::LockManager::getUnlockLink());
    lockInfo->set("UnlockDescription", CommandControl::LockManager::getUnlockDescription());
    lockInfo->set("WriterHighlights", CommandControl::LockManager::getWriterHighlights());
    lockInfo->set("CalcHighlights", CommandControl::LockManager::getCalcHighlights());
    lockInfo->set("ImpressHighlights", CommandControl::LockManager::getImpressHighlights());
    lockInfo->set("DrawHighlights", CommandControl::LockManager::getDrawHighlights());

    const Poco::URI unlockImageUri = CommandControl::LockManager::getUnlockImageUri();
    if (!unlockImageUri.empty())
        lockInfo->set("UnlockImageUrlPath", unlockImageUri.getPath());
    CommandControl::LockManager::resetTransalatioPath();
    std::ostringstream ossLockInfo;
    lockInfo->stringify(ossLockInfo);
    const std::string lockInfoString = ossLockInfo.str();
    LOG_TRC("Sending feature locking info to client: " << lockInfoString);
    sendTextFrame("featurelock: " + lockInfoString);
}
#endif

#if ENABLE_FEATURE_RESTRICTION
void ClientSession::sendRestrictionInfo()
{
    Poco::JSON::Object::Ptr restrictionInfo = new Poco::JSON::Object();
    restrictionInfo->set("IsRestrictedUser", _wopiFileInfo && _wopiFileInfo->getIsUserRestricted());

    // Poco:Dynamic:Var does not support std::unordred_set so converted to std::vector
    std::vector<std::string> restrictedCommandList(
        CommandControl::RestrictionManager::getRestrictedCommandList().begin(),
        CommandControl::RestrictionManager::getRestrictedCommandList().end());
#if ENABLE_DEBUG
    // Enable testing feature restriction
    if (_wopiFileInfo)
    {
        const StringVector testCommands =
            StringVector::tokenize(_wopiFileInfo->getRestrictedCommands());
        for (std::size_t i = 0; i < testCommands.size(); ++i)
            restrictedCommandList.emplace_back(testCommands[i]);
    }
#endif
    restrictionInfo->set("RestrictedCommandList", restrictedCommandList);

    std::ostringstream ossRestrictionInfo;
    restrictionInfo->stringify(ossRestrictionInfo);
    const std::string restrictionInfoString = ossRestrictionInfo.str();
    LOG_TRC("Sending command restriction info to client: " << restrictionInfoString);
    sendTextFrame("restrictedCommands: " + restrictionInfoString);
}
#endif

bool ClientSession::getCommandValues(const char *buffer, std::size_t length, const StringVector& tokens,
                                     const std::shared_ptr<DocumentBroker>& docBroker)
{
    std::string command;
    if (tokens.size() != 2 || !getTokenString(tokens[1], "command", command))
        return sendTextFrameAndLogError("error: cmd=commandvalues kind=syntax");

    // A request for primitives has this whole name and names at most one part, by an id of
    // ASCII letters, digits, braces and hyphens. Such a request switches the session to drawing
    // from primitives.
    const COOLProtocol::CommandParts parts = COOLProtocol::splitCommand(command);
    if (parts.name == ".uno:VectorPrimitives")
    {
        std::string partId;
        if (COOLProtocol::readVectorPartId(parts.parameters, partId))
            _isVectorRendering = true;
    }
    else if (command == ".uno:DrawFromTiles")
        _isVectorRendering = false;

    std::string cmdValues;
    if (docBroker->hasTileCache() && docBroker->tileCache().getTextStream(TileCache::StreamType::CmdValues, commandValuesCacheKey(command), cmdValues))
        return sendTextFrame(cmdValues);

    return forwardToChild(std::string(buffer, length), docBroker);
}

bool ClientSession::sendTile(const char * /*buffer*/, std::size_t /*length*/, const StringVector& tokens,
                             const std::shared_ptr<DocumentBroker>& docBroker)
{
    try
    {
        docBroker->handleTileRequest(tokens, true, client_from_this());
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Failed to process tile command: " << exc.what());
        return sendTextFrameAndLogError(
            COOLProtocol::buildErrorFrame("tile", "invalid", exc.what()));
    }

    return true;
}

bool ClientSession::sendCombinedTiles(const char* /*buffer*/, std::size_t /*length*/, const StringVector& tokens,
                                      const std::shared_ptr<DocumentBroker>& docBroker)
{
    try
    {
        TileCombined tileCombined = TileCombined::parse(tokens);
        tileCombined.setCanonicalViewId(getCanonicalViewId());
        if (tileCombined.hasDuplicates())
        {
            LOG_ERR("Dangerous, tilecombine with duplicates is not acceptable");
            return sendTextFrameAndLogError("error: cmd=tile kind=invalid");
        }
        docBroker->handleTileCombinedRequest(tileCombined, true, client_from_this());
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Failed to process tilecombine command: " << exc.what());
        // Be forgiving and log instead of disconnecting.
        // return sendTextFrameAndLogError("error: cmd=tile kind=invalid");
    }

    return true;
}

bool ClientSession::handleGetSlideRequest(const StringVector& tokens,
                                          const std::shared_ptr<DocumentBroker>& docBroker)
{
    docBroker->handleGetSlideRequest(tokens, client_from_this());
    return true;
}

bool ClientSession::handleVersionHistory(const StringVector& tokens,
                                         const std::shared_ptr<DocumentBroker>& docBroker)
{
    StorageBase* storage = docBroker->getStorage();
    const std::string docPath = storage ? storage->getRootFilePath() : std::string();
    if (docPath.empty())
    {
        sendTextFrameAndLogError("error: cmd=versionhistory kind=nodocument");
        return true;
    }

    if (tokens.size() >= 3 && tokens.equals(1, "opencopy"))
    {
        std::string name;
        if (!getTokenString(tokens[2], "name", name) || name.empty())
        {
            sendTextFrameAndLogError("error: cmd=versionhistory kind=syntax");
            return true;
        }

        const std::string exported = versioning::exportVersion(docPath, name);
        if (exported.empty())
        {
            sendTextFrameAndLogError("error: cmd=versionhistory kind=exportfailed");
            return true;
        }

        Poco::JSON::Object::Ptr json = new Poco::JSON::Object();
        json->set("exportedUri", Poco::URI(Poco::Path(exported)).toString());
        sendTextFrame("versionhistory: " + JsonUtil::jsonToString(json));
        return true;
    }

    if (tokens.size() >= 2 && tokens.equals(1, "clear"))
        versioning::clearHistory(docPath);
    else if (tokens.size() < 2 || !tokens.equals(1, "list"))
    {
        sendTextFrameAndLogError("error: cmd=versionhistory kind=syntax");
        return true;
    }

    // The list, also sent as the refreshed (now empty) state after a clear.
    Poco::JSON::Object::Ptr json = new Poco::JSON::Object();
    Poco::JSON::Array::Ptr entries = new Poco::JSON::Array();
    for (const versioning::VersionInfo& version : versioning::listVersions(docPath))
    {
        Poco::JSON::Object::Ptr entry = new Poco::JSON::Object();
        entry->set("name", version.fileName);
        entry->set("timestamp", std::chrono::duration_cast<std::chrono::milliseconds>(
                                    version.timestamp.time_since_epoch())
                                    .count());
        entry->set("size", version.size);
        entries->add(entry);
    }
    json->set("entries", entries);
    json->set("storeSize", versioning::storeSizeBytes());
    json->set("enabled", versioning::isEnabled());
    sendTextFrame("versionhistory: " + JsonUtil::jsonToString(json));
    return true;
}

bool ClientSession::forwardToChild(const std::string& message,
                                   const std::shared_ptr<DocumentBroker>& docBroker)
{
    const bool binary = message.starts_with("paste") || message.starts_with("urp");
    return docBroker->forwardToChild(client_from_this(), message, binary);
}

bool ClientSession::runExtensionCall(
    std::string_view message, StringVector const & tokens,
    std::shared_ptr<DocumentBroker> const & docBroker)
{
    // The message is "callextension <callId> <extensionId> <kind> <name>\n<arguments>" (with the
    // arguments as JSON text, where empty stands for none), and the kit gets a script made only of
    // the extension's installed code, together with the arguments as data:
    if (tokens.size() < 2) {
        sendTextFrameAndLogError("error: cmd=callextension kind=syntax");
        return false;
    }
    std::string const callId = tokens[1];
    std::string error;
    std::optional<Extensions::CallScript> script;
    if (tokens.size() != 5) {
        error = "malformed callextension";
    } else if (!Extensions::isPageCallable(tokens[3], tokens[4])) {
        error = tokens[4] + " is not a remote function that the page can call";
    } else {
#if !MOBILEAPP || defined(QTAPP) || defined(MACOSAPP) || defined(_WIN32)
        script = Extensions::makeCallScript(
            DocumentBroker::getPresetsChildRoot(), docBroker->getConfigId(), tokens[2], tokens[3],
            tokens[4], error);
#else
        error = "no extensions in this app";
#endif
    }
    if (!script) {
        LOG_WRN("Refusing callextension [" << callId << "]: " << error);
        sendTextFrame(
            "executescriptresult: {\"id\":\"" + JsonUtil::escapeJSONValue(callId)
            + "\",\"err\":{\"name\":\"Error\",\"message\":\"" + JsonUtil::escapeJSONValue(error)
            + "\"}}");
        return true;
    }
    auto const newline = message.find('\n');
    std::string arguments(
        newline == std::string_view::npos ? std::string_view() : message.substr(newline + 1));
    if (arguments.empty()) {
        arguments = "[]";
    }
    // The script of a remote call takes the call's name and the array of its arguments:
    if (tokens.equals(3, "remote")) {
        arguments = Extensions::makeRemoteCallArguments(tokens[4], arguments);
    }
    return forwardToChild(
        Extensions::makeExecuteScriptMessage(*script, callId, arguments, {}, 0), docBroker);
}

namespace
{
/// The extension of a URI-encoded download name, or empty when the name does not decode.
std::string downloadExtension(const std::string& encodedName)
{
    try
    {
        return FileUtil::extractFileExtension(Uri::decode(encodedName));
    }
    catch (const Poco::Exception&)
    {
        return std::string();
    }
}
}

bool ClientSession::filterMessage(const std::string& message) const
{
    bool allowed = true;
    StringVector tokens(StringVector::tokenize(message, ' '));

    // Set allowed flag to false depending on if particular WOPI properties are set
    if (tokens.equals(0, "downloadas"))
    {
        std::string id;
        allowed = tokens.size() >= 3 && getTokenString(tokens[2], "id", id) && filterDownloadAs(id);

        std::string format;
        if (tokens.size() >= 4)
            (void)getTokenString(tokens[3], "format", format);

        // Printing produces a PDF, so a print in any other format is an export.
        if (allowed && id == "print" && format != "pdf")
        {
            allowed = false;
            LOG_WRN("Refusing a print to format [" << format << ']');
        }

        // The download is served with the content type of its name, so the name says what
        // the format is. With no format the engine takes it from the name.
        std::string name;
        if (allowed && !format.empty() &&
            (!getTokenString(tokens[1], "name", name) || downloadExtension(name) != format))
        {
            allowed = false;
            LOG_WRN("Refusing a download named [" << Anonymizer::anonymizeUrl(name)
                                                  << "] in format [" << format << ']');
        }
    }
    else if (tokens.equals(0, "gettextselection"))
    {
        // Copying/pasting *within* the document is fine,
        // so keep .uno:Copy and .uno:Paste, but exporting is not.
        if (_wopiFileInfo && _wopiFileInfo->getDisableCopy())
        {
            allowed = false;
            LOG_WRN("WOPI host has disabled copying from the document");
        }
    }

    return allowed;
}

bool ClientSession::filterDownloadAs(const std::string& id) const
{
    bool allowed = true;

    if (!id.empty())
    {
        if (id == "print" && _wopiFileInfo && _wopiFileInfo->getDisablePrint())
        {
            allowed = false;
            LOG_WRN("WOPI host has disabled print for this session");
        }
        else if (id == "export" && _wopiFileInfo && _wopiFileInfo->getDisableExport())
        {
            allowed = false;
            LOG_WRN("WOPI host has disabled export for this session");
        }
        else if (id == "slideshow" && !allowsCleanExport())
        {
            allowed = false;
            LOG_WRN("WOPI host has disabled slideshow for this session");
        }
        else if (id != "print" && id != "export" && id != "slideshow")
        {
            allowed = false;
            LOG_WRN("Unknown downloadas id [" << id << ']');
        }
    }
    else
    {
        allowed = false;
        LOG_WRN("No value of id in downloadas message");
    }
    return allowed;
}

void ClientSession::setReadOnly(bool val)
{
    Session::setReadOnly(val);

    // Also inform the client.
    const std::string perm = isReadOnly() ? "readonly" : "edit";
    sendTextFrame("perm: " + perm);
#if !MOBILEAPP
    // The kit of the view is given its list of moved linked files again, which is empty while the
    // view may not change the document.
    tellLinkedFiles();
#endif // !MOBILEAPP
}

void ClientSession::setWritable(bool writable)
{
    Session::setWritable(writable);

    // Nothing gives the right to write back, so only its loss is sent to the kit.
    if (!writable && (_state == SessionState::LOADING || _state == SessionState::LIVE))
    {
        if (const std::shared_ptr<DocumentBroker> docBroker = getDocumentBroker())
            docBroker->forwardToChild(client_from_this(), "setsessionreadonly");
    }
#if !MOBILEAPP
    // The kit of the view is given its list of moved linked files again, which is empty while the
    // view may not change the document.
    tellLinkedFiles();
#endif // !MOBILEAPP
}

void ClientSession::sendFileMode(const bool readOnly, const bool editComments, bool manageRedlines,
                                 bool readOnlyFile)
{
    std::string result = "filemode:{\"readOnly\": ";
    result += readOnly ? "true": "false";
    if (readOnlyFile)
        result += ", \"readOnlyFile\": true";
    result += ", \"editComment\": ";
    result += editComments ? "true": "false";
    result += ", \"manageRedlines\": ";
    result += manageRedlines ? "true" : "false";

    // Add the view mode extensions list from configuration
    result += ", \"viewModeExtensions\": \"";
    result += COOLWSD::ViewModeFileExtensions;
    result += "\"";

    result += "}";
    sendTextFrame(result);
}

void ClientSession::setLockFailed(const std::string& reason)
{
    // TODO: make this "read-only" a special one with a notification (infobar? balloon tip?)
    //       and a button to unlock
    _isLockFailed = true;
    setReadOnly(true);
    sendTextFrame("lockfailed:" + reason);
}

bool ClientSession::attemptLock(const std::shared_ptr<DocumentBroker>& docBroker)
{
    if (!isReadOnly())
        return true;
    // We are only allowed to change into edit mode if the read-only mode is because of failed lock
    if (!_isLockFailed)
        return false;
    // The view of a linked document stays read-only.
    if (_isRemoteDocumentConnection)
        return false;

    std::string failReason;
    const bool result = docBroker->attemptLock(*this, failReason);
    if (result)
    {
        setReadOnly(false);
#if !MOBILEAPP || defined QTAPP || defined MACOSAPP || defined _WIN32
        // The view may run extensions now:
        docBroker->startExtensions(client_from_this());
#endif
    }
    else
        sendTextFrame("lockfailed:" + failReason);

    return result;
}

void ClientSession::closeWithError(const std::string& kind)
{
    sendTextFrameAndLogError("error: cmd=internal kind=" + kind);

    // The close frame goes to the socket directly, so the queue, with the error at its end, is
    // written out to the socket first.
    writeQueuedMessages(std::numeric_limits<std::size_t>::max());
    shutdownGoingAway(kind);
}

void ClientSession::writeQueuedMessages(std::size_t capacity)
{
    LOG_TRC("performing writes, up to " << capacity << " bytes");

    std::shared_ptr<Message> item;
    std::size_t wrote = 0;
    try
    {
        // Drain the queue, for efficient communication.
        while (capacity > wrote && _senderQueue.dequeue(item) && item)
        {
            const std::vector<char>& data = item->data();
            const auto size = data.size();
            assert(size && "Zero-sized messages must never be queued for sending.");

            if (item->isBinary())
            {
                Session::sendBinaryFrame(data.data(), size);
            }
            else
            {
                Session::sendTextFrame(data.data(), size);
            }

            wrote += size;
            LOG_TRC("wrote " << size << ", total " << wrote << " bytes");
        }
    }
    catch (const std::exception& ex)
    {
        LOG_ERR("Failed to send message " << (item ? item->abbr() : "<empty-item>")
                                          << " to client: " << ex.what());
    }

    LOG_TRC("performed write, wrote " << wrote << " bytes");
}

namespace
{
/// Copies the HTML from in to out without the meta-origin div. Returns false, with out
/// incomplete, if the HTML has no complete div.
bool removeMetaOrigin(std::istream& in, std::ostream& out)
{
    if (!Util::copyToMatch(in, out, R"(<div id="meta-origin" data-coolorigin=")"))
        return false;

    const std::string_view endtag = "\">\n";
    // discard this tag
    if (!Util::seekToMatch(in, endtag))
    {
        LOG_DBG("Found unbalanced starting meta <div> tag in setclipboard payload.");
        return false;
    }
    in.seekg(endtag.size(), std::ios_base::cur);

    if (!Util::copyToMatch(in, out, "</div></body>"))
    {
        LOG_DBG("Found unbalanced ending meta <div> tag in setclipboard payload.");
        return false;
    }

    in.seekg(strlen("</div>"), std::ios_base::cur);

    // write the remainder to out
    Poco::StreamCopier::copyStream(in, out);

    return true;
}

/// Reads every format from in, in the layout of ClipboardData, changes the HTML entry with
/// processHtml and writes every format to out. The sizes written count the changed HTML. Returns
/// false if in has no HTML entry or processHtml fails on it.
bool processClipboardHtml(std::istream& in, std::ostream& out,
                          const std::function<bool(std::istream&, std::ostream&)>& processHtml)
{
    ClipboardData data;
    std::string* html = data.read(in) ? data.findContent("text/html") : nullptr;
    if (!html)
        return false;

    std::istringstream htmlIn(*html);
    std::ostringstream htmlOut;
    if (!processHtml(htmlIn, htmlOut))
        return false;

    *html = htmlOut.str();
    data.write(out);
    return true;
}
}

// Insert our meta origin if we can
// Note: If @in is Poco::MemoryStream there is a bug in versions < 1.13.3 that
// Poco::BasicMemoryStreamBuf doesn't implement seekpos, so use of the single
// argument seekg fails, this can be worked around by using the double argument
// seekg variant which uses seekoff which was implemented
bool ClientSession::postProcessCopyPayload(std::istream& in, std::ostream& out)
{
    static constexpr std::string_view textPlain = "text/plain";

    char data[textPlain.size()];
    in.read(data, textPlain.size());
    if (in.gcount() == textPlain.size() &&
        std::string_view(data, textPlain.size()) == textPlain)
    {
        // Single format and it's plain text (not HTML): no need to rewrite anything.
        return false;
    }

    // back to start
    in.clear();
    in.seekg(0, std::ios::beg);

    bool json = in.get() == '{';

    in.clear();
    in.seekg(0, std::ios::beg);

    // copy as far as body
    bool match = Util::copyToMatch(in, out, "<body");
    if (match)
    {
        // copy as far as the closing tag
        match = Util::copyToMatch(in, out, ">");
    }

    // cf. TileLayer.js /_dataTransferToDocument/
    if (match)
    {
        // write the output tag close
        out.write(">", 1);
        // skip the input tag close
        in.seekg(1, std::ios_base::cur);

        const std::string meta = getClipboardURI();
        LOG_TRC("Inject clipboard cool origin of '" << meta << "'");

        std::string origin = R"(<div id="meta-origin" data-coolorigin=")" + meta + "\">\n";
        if (json)
        {
            origin = R"(<div id=\"meta-origin\" data-coolorigin=\")" + meta + R"(\">\n)";
        }
        out.write(origin.data(), origin.size());

        // if there is a closing body tag, match style and write closing div tag before it
        if (Util::copyToMatch(in, out, "</body>"))
            out.write("</div>", 6);

        // write the remainder to out
        Poco::StreamCopier::copyStream(in, out);

        return true;
    }

    if (json)
    {
        // The content may not be json or any textual form. For example:
        // clipboardcontent: content.application/x-openoffice-svxb;windows_formatname="SVXB (StarView Bitmap/Animation)"
        LOG_DBG("Missing <body> in textselectioncontent/clipboardcontent payload");
    }

    return false;
}

bool ClientSession::postProcessClipboardContent(std::istream& in, std::ostream& out)
{
    if (in.peek() == '{' || !ClipboardData::isOwnFormat(in))
    {
        in.clear();
        in.seekg(0, std::ios::beg);
        return postProcessCopyPayload(in, out);
    }

    in.clear();
    in.seekg(0, std::ios::beg);
    return processClipboardHtml(in, out, [this](std::istream& htmlIn, std::ostream& htmlOut)
                                { return postProcessCopyPayload(htmlIn, htmlOut); });
}

// NB. also see browser/src/map/Clipboard.js that does this in JS for stubs.
// See also ClientSession::preProcessSetClipboardPayload() which removes the
// <div id="meta-origin"...>  tag added here.
void ClientSession::postProcessCopyPayload(const std::shared_ptr<Message>& payload)
{
    // Insert our meta origin if we can
    payload->rewriteDataBody([this](std::vector<char>& data) {
            const char* start = data.data();
            size_t size = data.size();

            std::ostringstream oss;

            std::string_view sv(start, size);
            std::string_view prefix("textselectioncontent:\n");
            if (sv.starts_with(prefix))
            {
                oss.write(prefix.data(), prefix.size());
                start += prefix.size();
                size -= prefix.size();
            }

            Poco::MemoryInputStream iss(start, size);
            if (postProcessCopyPayload(iss, oss))
            {
                std::string str(oss.str());
                data.assign(str.begin(), str.end());
                return true;
            }
            return false;
        });
}

std::string ClientSession::registerEmbeddedMedia(const std::shared_ptr<DocumentBroker>& docBroker,
                                                 const std::string& id, const std::string& url,
                                                 const std::string& mimeType)
{
    // The broker keeps the internal URL, the client gets the public one.
    Poco::JSON::Object record;
    record.set("id", id);
    record.set("url", url);
    if (!mimeType.empty())
        record.set("mimeType", mimeType);
    std::ostringstream recordStr;
    record.stringify(recordStr);
    docBroker->addEmbeddedMedia(id, recordStr.str());

    return createMediaURI("media", id);
}

bool ClientSession::publishSound(Poco::JSON::Object::Ptr sound, const std::string& urlKey,
                                 const std::shared_ptr<DocumentBroker>& docBroker)
{
    const std::string id = JsonUtil::getJSONValue<std::string>(sound, "id");
    const std::string url = JsonUtil::getJSONValue<std::string>(sound, urlKey);
    if (id.empty() || !Util::toLower(url).starts_with("file://"))
        return false;

    std::string mimeType = JsonUtil::getJSONValue<std::string>(sound, "mimeType");
    if (mimeType.empty())
        mimeType = "application/octet-stream";

    sound->set(urlKey, registerEmbeddedMedia(docBroker, id, url, mimeType));
    return true;
}

bool ClientSession::publishAnimatedGifs(const Poco::JSON::Array::Ptr& gifs,
                                        const std::shared_ptr<DocumentBroker>& docBroker)
{
    if (gifs.isNull())
        return false;

    bool modified = false;
    for (size_t gifIndex = 0; gifIndex < gifs->size(); gifIndex++)
    {
        Poco::JSON::Object::Ptr gif = JsonUtil::getObject(gifs, gifIndex);
        if (gif.isNull())
            continue;

        // A gif with a mediaId is served under it, otherwise under its id.
        std::string id = JsonUtil::getJSONValue<std::string>(gif, "mediaId");
        if (id.empty())
            id = JsonUtil::getJSONValue<std::string>(gif, "id");
        const std::string url = JsonUtil::getJSONValue<std::string>(gif, "url");
        const std::string checksum = JsonUtil::getJSONValue<std::string>(gif, "checksum");
        std::string mimeType = JsonUtil::getJSONValue<std::string>(gif, "mimeType");
        if (mimeType.empty())
            mimeType = "image/gif";

        if (!id.empty() && !url.empty())
        {
            std::string mediaUrl = registerEmbeddedMedia(docBroker, id, url, mimeType);
            if (!checksum.empty())
                mediaUrl += "&Ver=" + checksum;
            gif->set("url", mediaUrl);
            modified = true;
        }
    }
    return modified;
}

bool ClientSession::handleAnimatedImages(const std::shared_ptr<Message>& payload,
                                         const std::shared_ptr<DocumentBroker>& docBroker)
{
    std::string json(payload->data().data(), payload->size());
    const auto iterator = json.find('{');
    if (iterator == std::string::npos)
        return forwardToClient(payload);

    const std::string prefix = json.substr(0, iterator);
    json.erase(0, iterator);

    // The reply is {"commandName": ".uno:AnimatedImages", "commandValues": {"images": [...]}},
    // each image in the form of a gif of the presentation info.
    Poco::JSON::Object::Ptr rootObject;
    bool modified = false;
    try
    {
        if (JsonUtil::parseJSON(json, rootObject) &&
            JsonUtil::getJSONValue<std::string>(rootObject, "commandName") ==
                ".uno:AnimatedImages")
        {
            Poco::JSON::Object::Ptr values = rootObject->getObject("commandValues");
            if (!values.isNull())
                modified = publishAnimatedGifs(values->getArray("images"), docBroker);
        }
    }
    catch (const std::exception& exception)
    {
        LOG_ERR("animated images parsing failure: " << exception.what());
    }

    if (!modified)
        return forwardToClient(payload);

    std::ostringstream imagesStr;
    rootObject->stringify(imagesStr);
    return forwardToClient(
        std::make_shared<Message>(prefix + imagesStr.str(), Message::Dir::Out));
}

bool ClientSession::handlePresentationInfo(const std::shared_ptr<Message>& payload, const std::shared_ptr<DocumentBroker>& docBroker)
{
    std::string json(payload->data().data(), payload->size());

    const auto iterator = json.find('{');
    const std::string prefix = json.substr(0, iterator);
    json.erase(0, iterator); // Remove the prefix to parse the purse JSON part.

    bool modified = false;

    Poco::JSON::Object::Ptr rootObject;
    try
    {
        if (JsonUtil::parseJSON(json, rootObject))
        {
            Poco::JSON::Array::Ptr slides = rootObject->getArray("slides");
            if (!slides.isNull() && slides->size() > 0)
            {
                for (size_t slideIndex = 0; slideIndex < slides->size(); slideIndex++)
                {
                    Poco::JSON::Object::Ptr slide = JsonUtil::getObject(slides, slideIndex);
                    for (const char* videoListName : { "videos", "masterVideos" })
                    {
                        Poco::JSON::Array::Ptr videos = slide->getArray(videoListName);
                        if (videos.isNull())
                            continue;

                        for (size_t videoIndex = 0; videoIndex < videos->size(); videoIndex++)
                        {
                            Poco::JSON::Object::Ptr video = JsonUtil::getObject(videos, videoIndex);
                            const std::string id = JsonUtil::getJSONValue<std::string>(video, "id");
                            const std::string url = JsonUtil::getJSONValue<std::string>(video, "url");

                            if (!id.empty() && !url.empty())
                            {
                                // The engine does not know the type of the file reliably, so
                                // the file name says what the video is.
                                const std::string mimeType = videoMimeTypeOf(url);
                                video->set("url",
                                           registerEmbeddedMedia(docBroker, id, url, mimeType));
                                video->set("mimeType", mimeType);
                                modified = true;
                            }
                        }
                    }

                    if (publishAnimatedGifs(slide->getArray("gifs"), docBroker))
                        modified = true;

                    // Sound click actions are served like videos.
                    Poco::JSON::Array::Ptr interactions = slide->getArray("interactions");
                    if (!interactions.isNull() && interactions->size() > 0)
                    {
                        for (size_t index = 0; index < interactions->size(); index++)
                        {
                            Poco::JSON::Object::Ptr interaction =
                                JsonUtil::getObject(interactions, index);
                            Poco::JSON::Object::Ptr clickAction =
                                interaction->getObject("clickAction");
                            if (!clickAction.isNull() &&
                                JsonUtil::getJSONValue<std::string>(clickAction, "action") ==
                                    "sound" &&
                                publishSound(std::move(clickAction), "sound", docBroker))
                                modified = true;
                        }
                    }

                    // The client only gets a transition sound that it can fetch.
                    Poco::JSON::Object::Ptr transitionSound = slide->getObject("transitionSound");
                    if (!transitionSound.isNull())
                    {
                        if (!publishSound(std::move(transitionSound), "url", docBroker))
                            slide->remove("transitionSound");
                        modified = true;
                    }
                }
            }
        }
    }
    catch (const std::exception& exception)
    {
        LOG_ERR("unocommandresult parsing failure: " << exception.what());
    }

    if (modified)
    {
        std::ostringstream mediaStr;
        rootObject->stringify(mediaStr);
        const std::string newMessage = prefix + mediaStr.str();
        forwardToClient(std::make_shared<Message>(newMessage, Message::Dir::Out));
        return true;
    }

    return forwardToClient(payload);
}

#if !MOBILEAPP
void ClientSession::recordSlideLinkSources(const std::shared_ptr<Message>& payload,
                                           const std::shared_ptr<DocumentBroker>& docBroker)
{
    // The list names every source the document is linked to, so it is the whole of what the
    // document names and replaces what was taken from it before.
    const std::string message(payload->data().data(), payload->size());
    const std::size_t jsonStart = message.find('{');
    if (jsonStart == std::string::npos)
        return;

    std::vector<std::string> names;
    std::map<std::string, std::string> displayNames;
    std::set<std::string> keptOnly;
    Poco::JSON::Object::Ptr rootObject;
    try
    {
        if (!JsonUtil::parseJSON(message.substr(jsonStart), rootObject))
            return;

        Poco::JSON::Array::Ptr links = rootObject->getArray("links");
        if (links.isNull())
            return;

        // The persistent links come out of the document's own content, so a document holding
        // many links, or a long one, names no more than this.
        constexpr std::size_t MaxSources = 64;
        constexpr std::size_t MaxNameLength = 1024;

        // Every link names its source, whatever it holds a copy of.
        for (std::size_t i = 0; i < links->size() && names.size() < MaxSources; ++i)
        {
            Poco::JSON::Object::Ptr link = JsonUtil::getObject(links, i);
            if (link.isNull())
                continue;

            const std::string source = JsonUtil::getJSONValue<std::string>(link, "source");
            if (source.empty() || source.size() > MaxNameLength ||
                std::find(names.begin(), names.end(), source) != names.end())
                continue;

            names.push_back(source);
        }

        // The document also keeps sources on their own, whether or not a link reads from one,
        // each with the name it had when it was recorded.
        Poco::JSON::Array::Ptr sources = rootObject->getArray("sources");
        // The document keeps a name of up to 128 UTF-16 code units, and one of those takes up
        // to three bytes here.
        constexpr std::size_t MaxDisplayNameLength = 3 * 128;
        for (std::size_t i = 0; !sources.isNull() && i < sources->size(); ++i)
        {
            Poco::JSON::Object::Ptr kept = JsonUtil::getObject(sources, i);
            if (kept.isNull())
                continue;

            const std::string source = JsonUtil::getJSONValue<std::string>(kept, "source");
            if (source.empty() || source.size() > MaxNameLength)
                continue;

            if (std::find(names.begin(), names.end(), source) == names.end())
            {
                if (names.size() >= MaxSources)
                    continue;
                names.push_back(source);
                keptOnly.insert(source);
            }

            const std::string name = JsonUtil::getJSONValue<std::string>(kept, "name");
            if (!name.empty() && name.size() <= MaxDisplayNameLength &&
                std::none_of(name.begin(), name.end(),
                             [](unsigned char c) { return c < 0x20 || c == 0x7f; }))
                displayNames[source] = name;
        }
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Ignoring the slide links of [" << docBroker->getDocKey() << "]: " << exc.what());
        return;
    }

    docBroker->setRemoteDocumentNamedSources(std::move(names), std::move(displayNames),
                                             std::move(keptOnly));
}
#endif // !MOBILEAPP

namespace
{
/// True when an extraction result is a JSON object with something in it.
bool hasExtractedData(const std::string& json)
{
    Poco::JSON::Object::Ptr object;
    return JsonUtil::parseJSON(json, object) && object && object->size() > 0;
}
} // namespace

bool ClientSession::handleKitToClientMessage(const std::shared_ptr<Message>& payload)
{
    LOG_TRC("handling kit-to-client [" << payload->abbr() << ']');
    const std::string& firstLine = payload->firstLine();

    const std::shared_ptr<DocumentBroker> docBroker = _docBroker.lock();
    if (!docBroker)
    {
        LOG_ERR("No DocBroker to handle kit-to-client message: " << firstLine);
        return false;
    }

    std::shared_ptr<StreamSocket> saveAsSocket = _saveAsSocket.lock();

    if (!Util::isMobileApp())
        COOLWSD::dumpOutgoingTrace(docBroker->getJailId(), getId(), firstLine);

    const auto& tokens = payload->tokens();
    if (tokens.equals(0, "downloadas:"))
    {
        std::string id;
        if (tokens.size() < 4 || !getTokenString(tokens[3], "id", id) || !filterDownloadAs(id))
        {
            LOG_WRN("Ignoring kit to client message of: " << firstLine);
            return false;
        }
    }
    else if (tokens.equals(0, "haspasswordtomodify:"))
    {
        setLockedByPassword(true);
    }
    else if (tokens.equals(0, "editwithpassword:"))
    {
        if (tokens.equals(1, "success"))
            setLockedByPassword(false);
    }
    else if (tokens.equals(0, "unocommandresult:"))
    {
        LOG_INF("Command: " << firstLine);
        const std::string stringJSON = payload->jsonString();
        if (!stringJSON.empty())
        {
            try
            {
                Poco::JSON::Parser parser;
                const Poco::Dynamic::Var parsedJSON = parser.parse(stringJSON);
                auto object = parsedJSON.extract<Poco::JSON::Object::Ptr>();
                if (object->get("commandName").toString() == ".uno:Save")
                {
                    // A later save writes the edits of this one too. Its result ends the save,
                    // starts the upload and goes to this client too.
                    if (docBroker->skipEarlierSaveResult(getId(),
                                                         object->optValue("replaced", false)))
                        return true;

                    // Capture isNextSaveAutosave flag before calling handleSaveResponse as it will reset the value!
                    // Add it to the JSON so clients can differentiate between manual saves and autosaves
                    const bool isAutosave = docBroker->isNextSaveAutosave();
                    object->set("isAutosave", isAutosave);

                    // Save to Storage and log result.
                    docBroker->handleSaveResponse(client_from_this(), object);

                    // create new payload with the updated JSON
                    std::ostringstream oss;
                    object->stringify(oss);
                    const std::string updatedMessage = "unocommandresult: " + oss.str();
                    if (!isCloseFrame())
                        forwardToClient(std::make_shared<Message>(updatedMessage, Message::Dir::Out));

                    docBroker->sendSaveResultToSkippedSessions(updatedMessage, getId());

                    return true;
                }
            }
            catch (const std::exception& exception)
            {
                LOG_ERR("Failed to handle [" << firstLine << "]: " << exception.what());
            }
        }
        else
        {
            LOG_WRN("Expected json unocommandresult. Ignoring: " << firstLine);
        }
    }
#if !MOBILEAPP && (defined(ENABLE_PYTHON_COMPUTE) && ENABLE_PYTHON_COMPUTE)
    else if (tokens.equals(0, "pythoncompute:"))
    {
        // Kit asks coolwsd to POST; do not forward the raw request to the browser.
        return handlePythonComputeFromKit(payload);
    }
#else
    else if (tokens.equals(0, "pythoncompute:"))
    {
        LOG_WRN("pythoncompute: ignored (built without python compute)");
        return true; // swallow — do not forward to client
    }
#endif
    else if (tokens.equals(0, "error:"))
    {
        std::string errorCommand;
        std::string errorKind;
        if (getTokenString(tokens[1], "cmd", errorCommand) &&
            getTokenString(tokens[2], "kind", errorKind))
        {
            if (errorCommand == "load")
            {
                LOG_ERR("Document load failed: " << errorKind);
                if (errorKind == "passwordrequired:to-view" ||
                    errorKind == "passwordrequired:to-modify" || errorKind == "wrongpassword")
                {
                    if (_isConvertTo)
                    {
                        abortConversion(docBroker, saveAsSocket, std::move(errorKind));
                    }
                    else
                    {
                        forwardToClient(payload);
                    }
                    return false;
                }

                // Handle all other load failures in convert-to mode.
                if (_isConvertTo)
                {
                    abortConversion(docBroker, saveAsSocket, std::move(errorKind));
                    return false;
                }
            }
            else if (_isConvertTo && errorCommand == "saveas")
            {
                // Conversion failed.
                abortConversion(docBroker, saveAsSocket, std::move(errorKind));
                return false;
            }
            else if (_isConvertTo &&
                     (errorCommand == "extractlinktargets" ||
                      errorCommand == "extractdocumentstructure" ||
                      errorCommand == "transformdocumentstructure"))
            {
                // The command the request was made for failed, so its failure is the answer.
                abortConversion(docBroker, saveAsSocket, std::move(errorKind));
                return false;
            }
#if !MOBILEAPP || defined(QTAPP) || defined(MACOSAPP) || defined(_WIN32)
            else if (_aiChat->tryConsumeKitError(errorCommand, errorKind))
            {
                return true;
            }
#endif
            else
            {
                LOG_ERR(errorCommand << " error failure: " << errorKind);
            }
        }
    }
    else if (tokens.equals(0, "curpart:") && tokens.size() == 2)
    {
        //TODO: Should forward to client?
        std::string curPart;
        return getTokenString(tokens[1], "part", curPart);
    }
    else if (tokens.equals(0, "setpart:") && tokens.size() == 2)
    {
        if (!_isTextDocument)
        {
            std::string setPart;
            if (getTokenString(tokens[1], "part", setPart) && isValidPartId(setPart))
            {
                _clientSelectedPart = std::move(setPart);
            }
            else if (isValidPartId(tokens[1]))
            {
                // The whole token is a bare part identifier without the part= prefix.
                _clientSelectedPart = tokens[1];
            }
            else
                return false;
        }
    }
#if !MOBILEAPP
    else if (tokens.size() == 3 && !Util::isMobileApp() &&
             (tokens.equals(0, "saveas:") || tokens.equals(0, "exportas:")))
    {
        return handleSaveAs(payload, docBroker, saveAsSocket);
    }
#endif
#if !MOBILEAPP || defined(QTAPP) || defined(_WIN32)
    else if (tokens.size() == 3 && Util::isMobileApp() && tokens.equals(0, "saveas:"))
    {
        // For mobile/desktop apps, the file has been saved directly by LOKit
        // Forward the saveas message to the client - Socket.js _renameOrSaveAsCallback()
        // will handle it and trigger load of the new document with a new FakeSocket.
        return forwardToClient(payload);
    }
#endif
    else if (tokens.equals(0, "statechanged:") &&
             firstLine.find(".uno:SecurityLabel") != std::string::npos)
    {
        Poco::JSON::Object::Ptr object;
        if (!JsonUtil::parseJSON(firstLine, object))
            return forwardToClient(payload);

        const std::string commandName = object->optValue<std::string>("commandName", std::string());
        const Poco::JSON::Object::Ptr state = object->getObject("state");
        FilePlugin::SecurityLabelChange change;
        std::uint32_t requestId = 0;
        if (state)
        {
            change.action = state->optValue<std::string>("action", std::string());
            change.oldClassification =
                state->optValue<std::string>("oldClassification", std::string());
            change.classification = state->optValue<std::string>("classification", std::string());
            change.oldMarking = state->optValue<std::string>("oldMarking", std::string());
            change.marking = state->optValue<std::string>("marking", std::string());
            if (const Poco::JSON::Object::Ptr label = state->getObject("oldLabel"))
                change.oldLabel = JsonUtil::jsonToString(label);
            if (const Poco::JSON::Object::Ptr label = state->getObject("label"))
                change.label = JsonUtil::jsonToString(label);
            requestId = state->optValue<std::uint32_t>("requestId", 0);
        }

        if (commandName == ".uno:SecurityLabelRequest")
        {
            // A label that the kit applies only once the file plugin allows it. Until then it is
            // not in the document, so no view hears of it and nothing is saved.
            docBroker->askFilePluginAboutLabel(client_from_this(), requestId, change);
            return true;
        }

        if (commandName != ".uno:SecurityLabel")
            return forwardToClient(payload);

        // A security-label lifecycle event (apply/change/remove). The banner it drives
        // is client-side chrome, not document content, so it must reach EVERY session,
        // not just the originating view: broadcast rather than forward. The originating
        // view is included, so this replaces the single forward below.
        docBroker->broadcastMessage(firstLine);

        // The host may give or take access by the label, once it has stored it, and a file plugin
        // hears of it.
        docBroker->onSecurityLabelChanged(client_from_this(), change, requestId);
        return true;
    }
    else if (tokens.size() == 2 && tokens.equals(0, "statechanged:"))
    {
        StringVector stateTokens(StringVector::tokenize(tokens[1], '='));
        if (stateTokens.size() == 2 && stateTokens.equals(0, ".uno:ModifiedStatus"))
        {
            // Always update the modified flag in the DocBroker faithfully.
            // Let it deal with the upload failure scenario and the admin console.
            docBroker->setModified(stateTokens.equals(1, "true"));
        }
        else
        {
            // Set the initial settings per the user's request.
            const std::pair<std::string, std::string> unoStatePair = Util::split(tokens[1], '=');

            if (!docBroker->isInitialSettingSet(unoStatePair.first))
            {
                docBroker->setInitialSetting(unoStatePair.first);
                if (unoStatePair.first == ".uno:TrackChanges")
                {
                    if ((unoStatePair.second == "true" &&
                         _wopiFileInfo && _wopiFileInfo->getDisableChangeTrackingRecord() == WopiStorage::WOPIFileInfo::TriState::True) ||
                        (unoStatePair.second == "false" &&
                         _wopiFileInfo && _wopiFileInfo->getDisableChangeTrackingRecord() == WopiStorage::WOPIFileInfo::TriState::False))
                    {
                        // Toggle the TrackChanges state.
                        LOG_DBG("Forcing " << unoStatePair.first << " toggle per user settings.");
                        forwardToChild("uno .uno:TrackChanges", docBroker);
                    }
                }
                else if (unoStatePair.first == ".uno:ShowTrackedChanges")
                {
                    if ((unoStatePair.second == "true" &&
                         _wopiFileInfo && _wopiFileInfo->getDisableChangeTrackingShow() == WopiStorage::WOPIFileInfo::TriState::True) ||
                        (unoStatePair.second == "false" &&
                         _wopiFileInfo && _wopiFileInfo->getDisableChangeTrackingShow() == WopiStorage::WOPIFileInfo::TriState::False))
                    {
                        // Toggle the ShowTrackChanges state.
                        LOG_DBG("Forcing " << unoStatePair.first << " toggle per user settings.");
                        forwardToChild("uno .uno:ShowTrackedChanges", docBroker);
                    }
                }
            }
        }
    }
    else if (tokens.equals(0, "textselectioncontent:"))
    {
        postProcessCopyPayload(payload);
        return forwardToClient(payload);
    }
    else if (tokens.equals(0, "presentationinfo:"))
    {
        return handlePresentationInfo(payload, docBroker);
    }
    else if (tokens.equals(0, "slidesections:") || tokens.equals(0, "slidecontenthashes:"))
    {
        return forwardToClient(payload);
    }
    else if (tokens.equals(0, "slidelinks:"))
    {
#if !MOBILEAPP
        recordSlideLinkSources(payload, docBroker);
#endif // !MOBILEAPP
        return forwardToClient(payload);
    }
    else if (tokens.equals(0, "linkedfiles:"))
    {
#if !MOBILEAPP
        // The kit answers the lists in the order they were asked for. A list the server asked
        // for is the server's business, not the client's.
        if (!_linkedFilesLists.empty())
        {
            const LinkedFilesListRequest request = std::move(_linkedFilesLists.front());
            _linkedFilesLists.pop_front();
            if (request.purpose != LinkedFilesListPurpose::Client)
            {
                handleLinkedFilesList(payload, docBroker, request);
                return true;
            }
        }
        return forwardWithoutJailUrls(payload);
#else
        return forwardToClient(payload);
#endif // !MOBILEAPP
    }
#if !MOBILEAPP
    else if (tokens.equals(0, "openlinkeddocument:"))
    {
        return forwardWithoutJailUrls(payload);
    }
#endif // !MOBILEAPP
#if !MOBILEAPP
    else if (tokens.equals(0, "linkpicker:"))
    {
        // The client answers this pick only, so the storage is asked for no file the kit did not
        // ask for.
        Poco::JSON::Object::Ptr object;
        const std::string message(payload->data().data(), payload->size());
        const std::size_t jsonStart = message.find('{');
        int id = -1;
        if (jsonStart != std::string::npos && JsonUtil::parseJSON(message.substr(jsonStart), object))
            JsonUtil::findJSONValue(object, "id", id);
        _openLinkPick = id;
        return forwardToClient(payload);
    }
#endif // !MOBILEAPP
    else if (tokens.equals(0, "linkedfileschanged:"))
    {
#if !MOBILEAPP
        // The document links to other files now, the chapter the user inserted for example:
        // every view that may change it is told how the files are.
        docBroker->askLinkedFilesStatus();
#endif // !MOBILEAPP
        return true;
    }
    else if (tokens.equals(0, "linkedfilesrelink:"))
    {
#if !MOBILEAPP
        // The user asked in the document to link the sections to the files that moved.
        relinkMovedLinkedFiles(firstLine, docBroker);
#endif // !MOBILEAPP
        return true;
    }
    else if (tokens.equals(0, "linkedfilesrefresh:"))
    {
#if !MOBILEAPP
        // The user asked to read the linked files anew, which the storage gives fresh copies of.
        if (_linkedFilesEnabled && canChangeDocument())
        {
            const std::string message(payload->data().data(), payload->size());
            const std::size_t jsonStart = message.find('{');
            Poco::JSON::Object::Ptr root;
            const Poco::JSON::Array::Ptr links =
                jsonStart != std::string::npos &&
                        JsonUtil::parseJSON(message.substr(jsonStart), root)
                    ? root->getArray("links")
                    : Poco::JSON::Array::Ptr();
            if (links)
                requestLinkedFiles(links, docBroker,
                                   { LinkedFilesListPurpose::Refresh, {}, false });
        }
        return true;
#else
        return forwardToClient(payload);
#endif // !MOBILEAPP
    }
#if !MOBILEAPP
    else if (tokens.equals(0, "linkedfile:") &&
             firstLine.find("\"status\":\"relinked\"") != std::string::npos)
    {
        linkedFileRelinked(firstLine, docBroker);
        return forwardToClient(payload);
    }
    else if (tokens.equals(0, "error:") && tokens.equals(1, "cmd=linkedfilerelink"))
    {
        // The relink of the file that the kit names is under way no longer, and the user may ask
        // again. An error that names no file is for a command that the kit could not read, and
        // ends every relink.
        std::string encodedId;
        std::string id;
        bool named = getTokenString(tokens, "id", encodedId);
        try
        {
            Poco::URI::decode(encodedId, id);
        }
        catch (const Poco::Exception&)
        {
            named = false;
        }
        if (named)
            _linkedFileRelinks.erase(id);
        else
            _linkedFileRelinks.clear();
        return forwardToClient(payload);
    }
    else if (tokens.equals(0, "error:") && tokens.equals(1, "cmd=linkedfile") &&
             tokens.equals(2, "kind=nodocloaded") && !_linkedFilesLists.empty())
    {
        // A list asked for before the document was loaded is answered with this, in its place.
        const LinkedFilesListPurpose purpose = _linkedFilesLists.front().purpose;
        _linkedFilesLists.pop_front();
        if (purpose == LinkedFilesListPurpose::Client)
            return forwardToClient(payload);
        return true;
    }
#endif // !MOBILEAPP
    else if ((tokens.equals(0, "linkedfile:") ||
              (tokens.equals(0, "error:") && tokens.equals(1, "cmd=linkedfile"))) &&
             _linkedFileSourcesPending > 0 &&
             firstLine.find("\"status\":\"relinked\"") == std::string::npos)
    {
        // The kit answers for a linked file the server gave it. Once it answered for every one,
        // the client is told how the files are, with what the document keeps of them now.
        --_linkedFileSourcesPending;
        LOG_DBG("The kit answered for a linked file of [" << docBroker->getDocKey()
                                                          << "]: " << firstLine);
#if !MOBILEAPP
        if (_linkedFileSourcesPending == 0)
            askLinkedFilesList({ LinkedFilesListPurpose::Status, {}, false }, docBroker);
#endif // !MOBILEAPP
        return true;
    }
    else if (tokens.equals(0, "clipboardcontent:"))
    {
#if !MOBILEAPP // Most likely nothing of this makes sense in a mobile app

        // FIXME: Ash: we need to return different content depending
        // on whether this is a download-everything, or an individual
        // 'download' and/or providing our helpful / user page.

        // for now just for remote sockets.
        LOG_TRC("Got clipboard content of size " << payload->size() << " to send to "
                                                 << _clipSockets.size() << " sockets in state "
                                                 << name(_state));

        std::string clipFile;
        if (!getTokenString(tokens[1], "file", clipFile))
        {
            LOG_ERR("Bad syntax for: " << firstLine);
            return false;
        }

        LOG_TRC("clipboardcontent path: " << clipFile);

        const std::string jailClipFile = docBroker->findFileInJail(clipFile);
        if (jailClipFile.empty())
            LOG_DBG("clipboardcontent produced no output in '" << clipFile << "'");

        std::string clipboardFile;
        if (!jailClipFile.empty())
        {
            const std::string jailRoot = docBroker->getJailRoot();
            clipboardFile = COOLWSD::SavedClipboards->nextClipFileName();
            if (!FileUtil::copyLocalFileFromJail(COOLWSD::EnableMountNamespaces, jailRoot,
                                                 jailClipFile, clipboardFile))
            {
                clipboardFile.clear();
            }
            FileUtil::removeLocalFileInJail(COOLWSD::EnableMountNamespaces, jailRoot,
                                            jailClipFile);
        }

        bool empty = clipboardFile.empty() || FileUtil::Stat(clipboardFile).size() == 0;

        if (!empty)
        {
            std::string postProcessedClipFile = COOLWSD::SavedClipboards->nextClipFileName();
            std::ofstream ofs(postProcessedClipFile, std::ofstream::out);
            std::ifstream ifs(clipboardFile, std::ifstream::in);
            bool postProcesed = postProcessClipboardContent(ifs, ofs);
            ifs.close();
            ofs.close();

            if (!postProcesed)
                FileUtil::removeFile(postProcessedClipFile);
            else
            {
                FileUtil::removeFile(clipboardFile);
                clipboardFile = std::move(postProcessedClipFile);
            }
        }

        // final cleanup via clipFileRemove dtor
        std::shared_ptr<FileUtil::OwnedFile> clipFileRemove;

        bool removeClipFile = true;
        if (!empty && (!_wopiFileInfo || !_wopiFileInfo->getDisableCopy()))
        {
            // returns same filename as its arg on rename failure
            std::string cacheFile =
                COOLWSD::SavedClipboards->insertClipboard(_clipboardKeys, clipboardFile);
            if (cacheFile != clipboardFile)
            {
                clipboardFile = std::move(cacheFile);
                removeClipFile = false;
            }
        }

        if (removeClipFile)
            clipFileRemove = std::make_shared<FileUtil::OwnedFile>(clipboardFile);

        for (const auto& it : _clipSockets)
        {
            auto socket = it.lock();
            if (!socket)
                continue;

            // The custom header for the clipboard of a living document.
            auto session = std::make_shared<http::ServerSession>();

            http::ServerSession::ResponseHeaders headers;
            headers.emplace_back("Last-Modified", Util::getHttpTimeNow());
            headers.emplace_back("Content-Type", "application/octet-stream");
            headers.emplace_back("X-Content-Type-Options", "nosniff");
            headers.emplace_back("X-COOL-Clipboard", "true");
            headers.emplace_back("Cache-Control", "no-cache");
            headers.emplace_back("Connection", "close");

            // on final session dtor clipFileRemove cleanup removes clipboard file
            session->setFinishedHandler([clipFileRemove](const std::shared_ptr<http::ServerSession>&) {});

            // Hand over socket to ServerSession which will async provide
            // clipboard content backed by clipboardFile
            session->asyncUpload(clipboardFile, std::move(headers));
            socket->setHandler(std::static_pointer_cast<ProtocolHandlerInterface>(session));

            LOG_INF("Queued " << (empty?"empty":"clipboard") << " response for send.");
        }
#endif
        _clipSockets.clear();
        return true;
    }
    else if (tokens.equals(0, "disconnected:"))
    {
        LOG_INF("End of disconnection handshake for " << getId());
        docBroker->finalRemoveSession(client_from_this());
        return true;
    }
    else if (tokens.equals(0, "graphicselection:") || tokens.equals(0, "graphicviewselection:"))
    {
        if (_thumbnailSession)
        {
            int x = 0, y = 0;
            if (stringToInteger(tokens[1], x) &&
                stringToInteger(tokens[2], y))
            {
                std::ostringstream renderThumbnailCmd;
                renderThumbnailCmd << "getthumbnail x=" << x << " y=" << y;
                docBroker->forwardToChild(client_from_this(), renderThumbnailCmd.str());
            }
        }

        if (payload->contains("url"))
        {
            std::string json(payload->data().data(), payload->size());
            const auto it = json.find('{');
            const std::string prefix = json.substr(0, it);
            json.erase(0, it); // Remove the prefix to parse the purse JSON part.

            Poco::JSON::Object::Ptr object;
            if (JsonUtil::parseJSON(json, object))
            {
                const std::string url = JsonUtil::getJSONValue<std::string>(object, "url");
                if (!url.empty())
                {
                    const std::string id = JsonUtil::getJSONValue<std::string>(object, "id");
                    if (!id.empty())
                    {
                        docBroker->addEmbeddedMedia(
                            id, json); // Capture the original message with internal URL.

                        const std::string mediaUrl = createMediaURI("media", id);
                        const std::string mediaVTT = createMediaURI("mediavtt", id);
                        object->set("url", mediaUrl); // Replace the url with the public one.
                        object->set("mimeType", videoMimeTypeOf(url));
                        if (!mediaVTT.empty())
                        {
                            object->set("srt", mediaVTT);
                        }

                        std::ostringstream mediaStr;
                        object->stringify(mediaStr);
                        const std::string msg = prefix + mediaStr.str();
                        forwardToClient(std::make_shared<Message>(msg, Message::Dir::Out));
                        return true;
                    }

                    LOG_ERR("Invalid embeddedmedia json without id: " << json);
                }
            }
        }

        // Non-Media graphic selsection.
        forwardToClient(payload);
        return true;
    }
    else if (tokens.equals(0, "formfieldbutton:")) {
        // Do not send redundant messages
        if (_lastSentFormFielButtonMessage == firstLine)
            return true;
        _lastSentFormFielButtonMessage = firstLine;
    }
    else if (tokens.equals(0, "canonicalidchange:")) {
        int viewId = 0, canonicalId = 0;
        if (getTokenInteger(tokens[1], "viewid", viewId) &&
            getTokenInteger(tokens[2], "canonicalid", canonicalId))
        {
            _canonicalViewId = CanonicalViewId(canonicalId);
        }
    }
#if (ENABLE_FEATURE_LOCK || ENABLE_FEATURE_RESTRICTION || ENABLE_DEBUG) && !MOBILEAPP
    else if (tokens.equals(0, "status:") && !isViewLoaded())
    {
        std::ostringstream blockingCommandStatus;
        blockingCommandStatus << "blockingcommandstatus isRestrictedUser="
                              << (_wopiFileInfo && _wopiFileInfo->getIsUserRestricted() ? "true"
                                                                                        : "false")
                              << " isLockedUser="
                              << (CommandControl::LockManager::isLockedUser() ? "true" : "false");
#if ENABLE_DEBUG
        // Enable testing feature restriction
        const std::string restrictedCmds =
            _wopiFileInfo ? _wopiFileInfo->getRestrictedCommands() : std::string();
        if (!restrictedCmds.empty())
            blockingCommandStatus << " test_restrictedCommands=" << restrictedCmds;
#endif
        docBroker->forwardToChild(client_from_this(), blockingCommandStatus.str());
    }
#endif
    if (!isDocPasswordProtected())
    {
        std::optional<bool> result =
            handleOpenDocKitToClientMessage(payload, docBroker, saveAsSocket);
        if (result)
        {
            return *result;
        }
    }
    else
    {
        LOG_INF("Ignoring notification on password protected document: " << firstLine);
    }

    // Forward everything else.
    return forwardToClient(payload);
}

std::optional<bool>
ClientSession::handleOpenDocKitToClientMessage(const std::shared_ptr<Message>& payload,
                                               const std::shared_ptr<DocumentBroker>& docBroker,
                                               const std::shared_ptr<StreamSocket>& saveAsSocket)
{
    const auto& tokens = payload->tokens();
    const std::string& firstLine = payload->firstLine();

    if (tokens.equals(0, "tile:"))
    {
        assert(false && "Tile traffic should go through the DocumentBroker-LoKit WS.");
    }
    else if (tokens.equals(0, "executescriptresult:")
             && firstLine.starts_with(
                 "executescriptresult: {\"id\":\"" + std::string(Extensions::startupCallIdPrefix)))
    {
        // The result of a call of an extension's onStartup function, which the document broker
        // made, goes to no page:
        if (firstLine.find("\"err\":") != std::string::npos) {
            LOG_WRN("Extension failed to start: " << firstLine);
        }
        return true;
    }
    else if (tokens.equals(0, "jsdialog:") && _state == ClientSession::SessionState::LOADING)
    {
        docBroker->setInteractive(true);
    }
    else if (tokens.equals(0, "loaded:"))
    {
        // We expect to be in the Loading state, as set in
        // DocumentBroker::addSession().
        if (_state == ClientSession::SessionState::LOADING)
        {
            setState(ClientSession::SessionState::LIVE);

            // A conflict found while the document had no client is put to this one.
            if (Util::isMobileApp() && docBroker->isDocumentChangedInStorage())
                docBroker->handleDocumentConflict();

            if (firstLine.find("isfirst=true") != std::string::npos)
            {
                // The document has just loaded.
                docBroker->setInteractive(false);
                docBroker->setLoaded();

                // Wopi post load actions.
                if (_wopiFileInfo && !_wopiFileInfo->getTemplateSource().empty())
                {
                    LOG_DBG("Uploading template [" << _wopiFileInfo->getTemplateSource()
                                                   << "] to storage after loading.");
                    docBroker->uploadAfterLoadingTemplate(client_from_this());
                }
            }

            docBroker->onViewLoaded(client_from_this());

#if !MOBILEAPP
            Admin::instance().setViewLoadDuration(
                docBroker->getDocKey(), getId(),
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - _viewLoadStart));
#endif
        }
        else
        {
            LOG_WRN("Document loaded while we are not loading. Likely the client gave up and "
                    "abandoned the document");
        }
    }
    else if (tokens.equals(0, "status:"))
    {
        // position cursor for thumbnail rendering
        if (_thumbnailSession)
        {
            //check whether we have a target!
            Poco::JSON::Object::Ptr arguments = new Poco::JSON::Object();
            arguments->set("Name", JsonUtil::makePropertyValue("string", std::string("URL")));
            arguments->set("URL",
                           JsonUtil::makePropertyValue("string", '#' + getThumbnailTarget()));

            const std::string renderThumbnailCmd =
                "uno .uno:OpenHyperLink " + JsonUtil::jsonToString(arguments);
            docBroker->forwardToChild(client_from_this(), renderThumbnailCmd);
        }

        Poco::JSON::Parser parser;
        Poco::Dynamic::Var statusJsonVar = parser.parse(firstLine.substr(7));
        const Poco::SharedPtr<Poco::JSON::Object>& statusJsonObject =
            statusJsonVar.extract<Poco::JSON::Object::Ptr>();

        if (statusJsonObject->has("selectedpart"))
            _clientSelectedPart = statusJsonObject->get("selectedpart").toString();

        if (statusJsonObject->has("mode"))
            _clientSelectedMode = std::atoi(statusJsonObject->get("mode").toString().c_str());
        if (statusJsonObject->has("type"))
        {
            _documentType = statusJsonObject->get("type").toString();
            _isTextDocument = _documentType == "text";
        }

#if !MOBILEAPP
        // The storage gives the file the user picks for a new link in a text document, to a
        // view that may change the document.
        if (_isTextDocument && _linkedFilesEnabled && !_linkPicksEnabled && canChangeDocument())
        {
            _linkPicksEnabled = true;
            forwardToChild("linkedfile enablepick", docBroker);
        }
        // Once the view is loaded, the storage says what it has of the files the document links
        // to, without their contents, so the user sees which ones changed or moved.
        if (_isTextDocument && _linkedFilesEnabled && !_linkedFilesLoadChecked &&
            canChangeDocument())
        {
            _linkedFilesLoadChecked = true;
            askLinkedFilesList({ LinkedFilesListPurpose::LoadCheck, {}, false }, docBroker);
        }
#endif // !MOBILEAPP
        if (statusJsonObject->has("viewid"))
            _kitViewId = std::atoi(statusJsonObject->get("viewid").toString().c_str());
        if (statusJsonObject->has("viewonlypdf") &&
            statusJsonObject->get("viewonlypdf").toString() == "true")
            docBroker->onViewOnlyPDFLoaded(client_from_this());
        else if (statusJsonObject->has("hybridpdf") &&
                 statusJsonObject->get("hybridpdf").toString() == "true")
            docBroker->onHybridPDFLoaded(client_from_this());

        // Forward the status response to the client. The first one after a reconnect says that
        // the view is the one the browser had, so the browser keeps what it has set up for it.
        bool forwarded;
        if (_nextStatusReattached)
        {
            _nextStatusReattached = false;
            Poco::JSON::Object::Ptr reattachedStatus = statusJsonObject;
            reattachedStatus->set("reattached", true);
            std::ostringstream oss;
            oss << "status: ";
            reattachedStatus->stringify(oss);
            forwarded = forwardToClient(std::make_shared<Message>(oss.str(), Message::Dir::Out));
        }
        else
            forwarded = forwardToClient(payload);

        // The position the last view of this document left goes on once, after the first
        // status. The kit sends a status again whenever the document size changes.
        if (!_restoredLastViewPosition)
        {
            _restoredLastViewPosition = true;

            // The client places its own view; the cursor and the selection go to the kit.
            sendLastViewPosition(docBroker);
            restoreLastViewSelection(docBroker);
        }

        return forwarded;
    }
    else if (tokens.equals(0, "statusupdate:"))
    {
        Poco::JSON::Parser parser;
        Poco::Dynamic::Var statusJsonVar = parser.parse(firstLine.substr(13));
        const Poco::SharedPtr<Poco::JSON::Object>& statusJsonObject =
            statusJsonVar.extract<Poco::JSON::Object::Ptr>();

        // A status update carries the selection of the view that produced it,
        // Taking the part from another view's update would move this view's selection.
        bool ownUpdate = true;
        if (statusJsonObject->has("viewid"))
            ownUpdate =
                std::atoi(statusJsonObject->get("viewid").toString().c_str()) == _kitViewId;

        if (ownUpdate)
        {
            // The normal, master and notes pages of one slide have different
            // part identifiers, so switching view mode changes the selected
            // part as well as the mode. Both must be tracked together.
            if (statusJsonObject->has("selectedpart"))
                _clientSelectedPart = statusJsonObject->get("selectedpart").toString();

            if (statusJsonObject->has("mode"))
                _clientSelectedMode = std::atoi(statusJsonObject->get("mode").toString().c_str());
        }
    }
    else if (tokens.equals(0, "commandvalues:"))
    {
#if !MOBILEAPP || defined(QTAPP) || defined(MACOSAPP) || defined(_WIN32)
        // Offer the reply to the design fetch before the tool loop. A tool loop
        // left waiting for a commandvalues-based kit response from an earlier
        // turn would otherwise take the design reply as its own, so the design
        // fetch must be tried first.
        if (_aiChat->tryConsumeDesignFetch(payload))
            return true;
        if (_aiChat->tryConsumeCommandValues(payload))
            return true;
#endif

        // Only the answers to .uno:CharFontName and .uno:StyleApply are cached, so only a frame
        // that names one of them is parsed.
        const std::string stringJSON =
            payload->contains(".uno:CharFontName") || payload->contains(".uno:StyleApply")
                ? payload->jsonString()
                : std::string();
        if (!stringJSON.empty())
        {
            try
            {
                Poco::JSON::Parser parser;
                const Poco::Dynamic::Var result = parser.parse(stringJSON);
                const auto& object = result.extract<Poco::JSON::Object::Ptr>();
                const std::string commandName =
                    object->has("commandName") ? object->get("commandName").toString() : "";
                // Another answer can name one of them in its values.
                if (commandName == ".uno:CharFontName" || commandName == ".uno:StyleApply")
                {
                    docBroker->tileCache().saveTextStream(TileCache::StreamType::CmdValues,
                                                          commandValuesCacheKey(commandName), payload->data());
                }
            }
            catch (const std::exception& exception)
            {
                LOG_ERR("commandvalues parsing failure: " << exception.what());
            }
        }

        // The answer to .uno:AnimatedImages names files in the jail, which get public URLs.
        if (payload->contains(".uno:AnimatedImages"))
            return handleAnimatedImages(payload, docBroker);
    }
    else if (tokens.equals(0, "invalidatetiles:"))
    {
        assert(firstLine.size() == payload->size() &&
               "Unexpected multiline data in invalidatetiles");

        // First forward invalidation
        bool ret = forwardToClient(payload);

        handleTileInvalidation(firstLine, docBroker);
        return ret;
    }
    else if (tokens.equals(0, "statechanged:"))
    {
        if (_thumbnailSession)
        {
            // fallback in case we setup target at first character in the text document,
            // or not existing target and we will not enter invalidatecursor second time
            std::ostringstream renderThumbnailCmd;
            auto position = getThumbnailPosition();
            renderThumbnailCmd << "getthumbnail x=" << position.first << " y=" << position.second;
            docBroker->forwardToChild(client_from_this(), renderThumbnailCmd.str());
        }
    }
    else if (tokens.equals(0, "textselectionstart:") || tokens.equals(0, "textselectionend:"))
    {
        // The payload is a rectangle in document twips, or "EMPTY" when nothing is selected.
        const bool isStart = tokens.equals(0, "textselectionstart:");
        Util::Rectangle rectangle;
        if (parseRectangle(firstLine.substr(firstLine.find(':') + 1), rectangle))
        {
            if (isStart)
                _clientSelectionStart = rectangle;
            else
                _clientSelectionEnd = rectangle;
        }
        else if (isStart)
            _clientSelectionStart = Util::Rectangle();
        else
            _clientSelectionEnd = Util::Rectangle();

        return forwardToClient(payload);
    }
    else if (tokens.equals(0, "celladdress:"))
    {
        _clientCellAddress = Util::trimmed(firstLine.substr(firstLine.find(':') + 1));

        return forwardToClient(payload);
    }
    else if (tokens.equals(0, "invalidatecursor:"))
    {
        assert(firstLine.size() == payload->size() &&
               "Unexpected multiline data in invalidatecursor");

        const std::string stringJSON = payload->jsonString();
        Poco::JSON::Parser parser;
        try
        {
            const Poco::Dynamic::Var result = parser.parse(stringJSON);
            const auto& object = result.extract<Poco::JSON::Object::Ptr>();
            std::string rectangle = object->get("rectangle").toString();
            StringVector rectangleTokens(StringVector::tokenize(std::move(rectangle), ','));
            int x = 0, y = 0, w = 0, h = 0;
            if (rectangleTokens.size() > 2 && stringToInteger(rectangleTokens[0], x) &&
                stringToInteger(rectangleTokens[1], y))
            {
                if (rectangleTokens.size() > 3)
                {
                    stringToInteger(rectangleTokens[2], w);
                    stringToInteger(rectangleTokens[3], h);
                }

                docBroker->invalidateCursor(x, y, w, h);
                _clientCursor = Util::Rectangle(x, y, w, h);

                // session used for thumbnailing and target already was set
                if (_thumbnailSession)
                {
                    setThumbnailPosition(std::make_pair(x, y));

                    bool cursorAlreadyAtTargetPosition = getThumbnailTarget().empty();
                    if (cursorAlreadyAtTargetPosition)
                    {
                        std::ostringstream renderThumbnailCmd;
                        renderThumbnailCmd << "getthumbnail x=" << x << " y=" << y;
                        docBroker->forwardToChild(client_from_this(), renderThumbnailCmd.str());
                    }
                    else
                    {
                        // this is initial cursor position message
                        // wait for second invalidatecursor message
                        // reset target so we will proceed next time
                        setThumbnailTarget(std::string());
                    }
                }
            }
            else
            {
                LOG_ERR("Unable to parse " << firstLine);
            }
        }
        catch (const std::exception& exception)
        {
            LOG_ERR("invalidatecursor parsing failure: " << exception.what());
        }
    }
#if !MOBILEAPP
    // don't sent it again, eg when some user joins
    else if (!_sentAudit && tokens.equals(0, "viewinfo:"))
    {
        bool status = forwardToClient(payload);

        if (docBroker)
        {
            _sentAudit = true;
            // send information about admin user
            const std::string admin = std::string("adminuser: ") + getIsAdminUserStatus();
            forwardToClient(std::make_shared<Message>(admin, Message::Dir::Out));

            // send server audit results after we received information about users (who is admin)
            const ServerAuditUtil& serverAudit = docBroker->getServerAudit();
            std::string audit =
                serverAudit.isDisabled() ? "disabled" : serverAudit.getResultsJSON();
            const std::string auditMessage = std::string("serveraudit: ") + audit;
            forwardToClient(std::make_shared<Message>(auditMessage, Message::Dir::Out));
        }

        return status;
    }
#endif
    else if (tokens.equals(0, "extractedlinktargets:"))
    {
#if !MOBILEAPP || defined(QTAPP) || defined(MACOSAPP) || defined(_WIN32)
        if (_aiChat->tryConsumeExtractedLinkTargets(payload))
            return true;
#endif

        LOG_TRC("Sending extracted link targets response.");
        if (_convertResponders && _convertResponders->extract)
        {
            auto responder = std::move(_convertResponders->extract);
            responder(true, payload->jsonString());
        }
        else if (!saveAsSocket)
            LOG_ERR("Error in extractedlinktargets: not in isConvertTo mode");
        else
        {
            http::Response httpResponse(http::StatusCode::OK);
            FileServerRequestHandler::hstsHeaders(httpResponse);
            httpResponse.set("Last-Modified", Util::getHttpTimeNow());
            httpResponse.set("X-Content-Type-Options", "nosniff");
            httpResponse.setBody(payload->jsonString(), "application/json");
            saveAsSocket->sendAndShutdown(httpResponse);
        }

        // The engine produced the result, also when its client is gone by now. It answers with an
        // empty object when it could not read the document.
        if (hasExtractedData(payload->jsonString()))
            docBroker->setBatchSucceeded();

        // Now terminate.
        docBroker->closeDocument("extractedlinktargets");
        return true;
    }
    else if (tokens.equals(0, "extracteddocumentstructure:"))
    {
#if !MOBILEAPP || defined(QTAPP) || defined(MACOSAPP) || defined(_WIN32)
        if (_aiChat->tryConsumeExtractedDocumentStructure(payload))
            return true;
#endif

        LOG_TRC("Sending extracted document structure response.");
        if (_convertResponders && _convertResponders->extract)
        {
            auto responder = std::move(_convertResponders->extract);
            responder(true, payload->jsonString());
        }
        else if (!saveAsSocket)
            LOG_ERR("Error in extracteddocumentstructure: not in isConvertTo mode");
        else
        {
            http::Response httpResponse(http::StatusCode::OK);
            FileServerRequestHandler::hstsHeaders(httpResponse);
            httpResponse.set("Last-Modified", Util::getHttpTimeNow());
            httpResponse.set("X-Content-Type-Options", "nosniff");
            httpResponse.setBody(payload->jsonString(), "application/json");
            saveAsSocket->sendAndShutdown(httpResponse);
        }

        // The engine produced the result, also when its client is gone by now. It answers with an
        // empty object when it could not read the document.
        if (hasExtractedData(payload->jsonString()))
            docBroker->setBatchSucceeded();

        // Now terminate.
        docBroker->closeDocument("extracteddocumentstructure");
        return true;
    }
    else if (tokens.equals(0, "transformeddocumentstructure:"))
    {
#if !MOBILEAPP || defined(QTAPP) || defined(MACOSAPP) || defined(_WIN32)
        if (_aiChat->tryConsumeTransformedDocumentStructure(payload))
            return true;
#endif

        LOG_TRC("Sending transformed document structure response.");
        if (_convertResponders && _convertResponders->extract)
        {
            auto responder = std::move(_convertResponders->extract);
            responder(true, payload->jsonString());
        }
        else if (_convertResponders && _convertResponders->saveAs)
        {
            // The kit reports the outcome here, as the engine's own result or as
            // {"success":false} when the engine produced no result. The engine reports a
            // transform with parts it did not know or allow as not successful, with a "message"
            // that names those parts, and it has applied all the rest. A transform that was
            // applied, in whole or in part, is passed over, because what this request answers
            // with is the transformed document and that arrives later as a save-as. A transform
            // that failed, which carries an "error" or nothing, is itself the outcome, so it goes
            // back through the responder and the document is closed here.
            bool succeeded = false;
            std::string message;
            std::string error;
            Poco::JSON::Object::Ptr result;
            if (JsonUtil::parseJSON(payload->jsonString(), result))
            {
                JsonUtil::findJSONValue(result, "success", succeeded);
                message = result->optValue<std::string>("message", std::string());
                error = result->optValue<std::string>("error", std::string());
            }

            if (result && (succeeded || (!message.empty() && error.empty())))
            {
                // The parts that were not applied and the warnings go with the document, as
                // its note.
                std::string& note = _convertResponders->transformNote;
                if (!succeeded)
                    note = message + " The rest of the transform was applied.";
                Poco::JSON::Array::Ptr warnings = result->getArray("warnings");
                if (warnings && warnings->size() > 0)
                {
                    note += std::string(note.empty() ? "" : "\n") +
                            "The transform ran with these warnings:";
                    for (std::size_t i = 0; i < warnings->size(); ++i)
                        note += "\n- " + JsonUtil::getElement<std::string>(warnings, i);
                }

                LOG_TRC("Transformed document structure passed over, the document follows.");
                docBroker->saveConvertedDocument();
                return true;
            }

            if (!error.empty())
                message = std::move(error);

            LOG_DBG("Transform of [" << docBroker->getDocKey()
                                     << "] was not applied: " << payload->jsonString());
            auto responder = std::move(_convertResponders->saveAs);
            responder(/*success=*/false,
                      message.empty() ? std::string("The transform was not applied.") : message,
                      std::string(), std::string());

            LOG_DBG("Removing transform ClientSession after failure.");
            docBroker->removeSession(client_from_this());
            docBroker->stop("Aborting transform handler.");
            return true;
        }
        else if (!saveAsSocket)
            LOG_ERR("Error in transformeddocumentstructure: not in isConvertTo mode");
        else
        {
            http::Response httpResponse(http::StatusCode::OK);
            FileServerRequestHandler::hstsHeaders(httpResponse);
            httpResponse.set("Last-Modified", Util::getHttpTimeNow());
            httpResponse.set("X-Content-Type-Options", "nosniff");
            httpResponse.setBody(payload->jsonString(), "application/json");
            saveAsSocket->sendAndShutdown(httpResponse);
        }

        // The request went well when the engine applied the transform, in whole or in part, also
        // when its client is gone by now.
        Poco::JSON::Object::Ptr transformResult;
        if (JsonUtil::parseJSON(payload->jsonString(), transformResult))
        {
            bool applied = false;
            JsonUtil::findJSONValue(transformResult, "success", applied);
            const std::string message =
                transformResult->optValue<std::string>("message", std::string());
            const std::string error = transformResult->optValue<std::string>("error", std::string());
            if (applied || (!message.empty() && error.empty()))
                docBroker->setBatchSucceeded();
        }

        // Now terminate.
        docBroker->closeDocument("transformeddocumentstructure");
        return true;
    }
    else if (tokens.equals(0, "sendthumbnail:"))
    {
        LOG_TRC("Sending get-thumbnail response.");
        const bool error = firstLine.find("error") != std::string::npos;

        // The engine produced the thumbnail, also when its client is gone by now.
        if (!error)
            docBroker->setBatchSucceeded();

        if (!saveAsSocket)
            LOG_ERR("Error in sendthumbnail: not in isConvertTo mode");
        else
        {
            if (!error)
            {
                const std::size_t firstLineSize = firstLine.size() + 1;
                std::string thumbnail(payload->data().data() + firstLineSize,
                                      payload->data().size() - firstLineSize);

                http::Response httpResponse(http::StatusCode::OK);
                FileServerRequestHandler::hstsHeaders(httpResponse);
                httpResponse.set("Last-Modified", Util::getHttpTimeNow());
                httpResponse.set("X-Content-Type-Options", "nosniff");
                httpResponse.setBody(std::move(thumbnail), "image/png");
                saveAsSocket->sendAndShutdown(httpResponse);
            }

            if (error)
            {
                HttpHelper::sendErrorAndShutdown(http::StatusCode::InternalServerError,
                                                 saveAsSocket);
            }
        }

        docBroker->closeDocument("thumbnailgenerated");
    }
    else if (tokens.equals(0, "sendslidesheet:"))
    {
        // The payload is the first line followed by the PNG bytes of the sheet. The first line
        // says how many slides the deck has and how many of them the sheet shows. The document
        // stays open, since the save that follows the sheet still has to run.
        const std::size_t firstLineSize = firstLine.size() + 1;
        if (!_convertResponders || !_convertResponders->slideSheet)
            LOG_WRN("Received a slide sheet that nothing asked for.");
        else if (firstLine.find("error") != std::string::npos ||
                 payload->data().size() <= firstLineSize)
        {
            auto responder = std::move(_convertResponders->slideSheet);
            responder(false, "the slides could not be painted", std::string());
        }
        else
        {
            int slides = 0;
            int painted = 0;
            std::string note;
            if (getTokenInteger(tokens, "slides", slides) &&
                getTokenInteger(tokens, "painted", painted) && painted < slides)
                note = "The picture shows the first " + std::to_string(painted) + " of the " +
                       std::to_string(slides) + " slides.";

            auto responder = std::move(_convertResponders->slideSheet);
            responder(true,
                      std::string(payload->data().data() + firstLineSize,
                                  payload->data().size() - firstLineSize),
                      note);
        }

        return true;
    }

    // Fall-through, as we couldn't handle the message.
    return std::nullopt;
}

namespace
{
/// Answer a convert-to request with 500, and with the kind of the failure in X-ERROR-KIND.
void sendConversionFailure(const std::shared_ptr<StreamSocket>& socket, std::string errorKind)
{
    http::Response response(http::StatusCode::InternalServerError);
    response.set("X-ERROR-KIND", std::move(errorKind));
    socket->sendAndShutdown(response);
}
} // namespace

void ClientSession::failConversion(const std::string& errorKind)
{
    // A request with a responder gets its outcome through the responder.
    if (_convertResponders)
        return;

    // A socket that is shutting down has already had its answer.
    const std::shared_ptr<StreamSocket> saveAsSocket = _saveAsSocket.lock();
    if (!saveAsSocket || saveAsSocket->isShutdownSignalled())
        return;

    LOG_WRN("Answering an unfinished conversion request with the failure [" << errorKind << ']');
    sendConversionFailure(saveAsSocket, errorKind);

    // Forget the socket once the request has been answered, so a late result from
    // the Kit doesn't send a second answer.
    _saveAsSocket.reset();
}

void ClientSession::failPendingResponder(const std::string& message)
{
    if (!_convertResponders)
        return;

    if (_convertResponders->extract)
    {
        LOG_DBG("Reporting an unfinished extract request as a failure: " << message);
        auto responder = std::move(_convertResponders->extract);
        responder(false, message);
    }

    if (_convertResponders->saveAs)
    {
        LOG_DBG("Reporting an unfinished convert request as a failure: " << message);
        auto responder = std::move(_convertResponders->saveAs);
        responder(false, message, std::string(), std::string());
    }

    if (_convertResponders->slideSheet)
    {
        LOG_DBG("Reporting an unfinished slide sheet request as a failure: " << message);
        auto responder = std::move(_convertResponders->slideSheet);
        responder(false, message, std::string());
    }
}

void ClientSession::abortConversion(const std::shared_ptr<DocumentBroker>& docBroker,
                                    const std::shared_ptr<StreamSocket>& saveAsSocket,
                                    std::string errorKind)
{
    assert(_isConvertTo && "Expected convert-to context");

    LOG_DBG("Conversion request of [" << docBroker->getDocKey() << "] failed: " << errorKind);

    // A document with a password is answered as intended, with its icon or with the note that it
    // has one, also when the client is gone.
    if (errorKind == "passwordrequired:to-view" || errorKind == "passwordrequired:to-modify")
        docBroker->setBatchSucceeded();

    // When an extract responder is installed, the failure is passed to it as the outcome of the
    // request.
    if (_convertResponders && _convertResponders->extract)
    {
        auto responder = std::move(_convertResponders->extract);
        responder(false, errorKind);

        LOG_DBG("Removing extract ClientSession after failure.");
        docBroker->removeSession(client_from_this());
        docBroker->stop("Aborting extract handler.");
        return;
    }

    // A conversion or transform responder reports the failure the same way.
    if (_convertResponders && _convertResponders->saveAs)
    {
        auto responder = std::move(_convertResponders->saveAs);
        responder(false, errorKind, std::string(), std::string());

        LOG_DBG("Removing convert ClientSession after failure.");
        docBroker->removeSession(client_from_this());
        docBroker->stop("Aborting convert handler.");
        return;
    }

    // Once the responders have answered the request, a later failure is dropped, since the client
    // has its answer already.
    if (_convertResponders)
    {
        LOG_DBG("Dropping a failure that came after the request was answered: " << errorKind);
        return;
    }

    if (!saveAsSocket)
        LOG_WRN("Conversion of [" << docBroker->getDocKey() << "] failed with [" << errorKind
                                  << "] after the client disconnected, "
                                  << std::chrono::duration_cast<std::chrono::milliseconds>(
                                         std::chrono::steady_clock::now() - _viewLoadStart)
                                  << " after the load started. Nothing to report back.");
    else if (errorKind == "passwordrequired:to-view" ||
             errorKind == "passwordrequired:to-modify")
    {
        // Return a locked document icon as the thumbnail.
        const std::string docPath = docBroker->getPublicUri().getPath();
        const auto dotPos = docPath.find_last_of('.');
        const std::string ext = (dotPos != std::string::npos)
                                    ? docPath.substr(dotPos + 1)
                                    : std::string();
        const std::string docType = FileExtensions::getDocTypeFromExtension(ext);

        const std::string iconPath = COOLWSD::FileServerRoot +
            "/browser/dist/images/password-protected-" + docType + ".png";

        std::vector<char> iconData;
        if (FileUtil::readFile(iconPath, iconData) > 0)
        {
            http::Response response(http::StatusCode::OK);
            FileServerRequestHandler::hstsHeaders(response);
            response.setBody(std::string(iconData.data(), iconData.size()), "image/png");
            response.set("X-ERROR-KIND", std::move(errorKind));
            saveAsSocket->sendAndShutdown(response);
        }
        else
        {
            LOG_ERR("Failed to read locked document icon: " << iconPath);
            http::Response response(http::StatusCode::Unauthorized);
            response.set("X-ERROR-KIND", std::move(errorKind));
            saveAsSocket->sendAndShutdown(response);
        }
    }
    else
        sendConversionFailure(saveAsSocket, std::move(errorKind));

    // Conversion failed, cleanup fake session.
    LOG_DBG("Removing save-as ClientSession after conversion error.");
    // Remove us.
    docBroker->removeSession(client_from_this());
    // Now terminate.
    docBroker->stop("Aborting saveas handler.");
}

#if !MOBILEAPP
#if (defined(ENABLE_PYTHON_COMPUTE) && ENABLE_PYTHON_COMPUTE)
bool ClientSession::handlePythonComputeFromKit(const std::shared_ptr<Message>& payload)
{
    // The kit sends =PY() requests through any live view; the request belongs to the
    // document, so the broker owns it and replies to the kit without this session.
    const std::shared_ptr<DocumentBroker> docBroker = _docBroker.lock();
    if (!docBroker)
    {
        LOG_ERR("No DocBroker for pythoncompute request");
        return false;
    }

    docBroker->handlePythonComputeRequest(payload);
    return true;
}
#endif // ENABLE_PYTHON_COMPUTE

bool ClientSession::handleSaveAs(const std::shared_ptr<Message>& payload,
                                 const std::shared_ptr<DocumentBroker>& docBroker,
                                 const std::shared_ptr<StreamSocket>& saveAsSocket)
{
    const auto& tokens = payload->tokens();
    const std::string& firstLine = payload->firstLine();

    bool isExportAs = tokens.equals(0, "exportas:");

    std::string encodedURL;
    if (!getTokenString(tokens[1], "url", encodedURL))
    {
        LOG_ERR("Bad syntax for: " << firstLine);
        // we must not return early with convert-to so that we clean up
        // the session
        if (!_isConvertTo)
        {
            sendTextFrameAndLogError("error: cmd=saveas kind=syntax");
            return false;
        }
    }

    std::string encodedWopiFilename;
    if (!_isConvertTo && !getTokenString(tokens[2], "filename", encodedWopiFilename))
    {
        LOG_ERR("Bad syntax for: " << firstLine);
        sendTextFrameAndLogError("error: cmd=saveas kind=syntax");
        return false;
    }

    // Save-as completed, inform the ClientSession.
    const std::string wopiFilename = Uri::decode(encodedWopiFilename);

    // URI constructor implicitly decodes when it gets std::string as param
    Poco::URI resultURL(encodedURL);

    if (resultURL.getScheme() == "file")
    {
        // getPath() already returns the decoded path (Poco::URI decodes
        // percent-encoded sequences internally), so no extra Uri::decode().
        const std::string relative = resultURL.getPath();

        // Rewrite file:// URLs to be visible to the outside world.
        const std::string path = docBroker->findFileInJail(relative);
        if (!path.empty())
        {
            // Encode path for special characters (i.e '%') since Poco::URI::setPath implicitly decodes the input param
            std::string encodedPath;
            Poco::URI::encode(path, "", encodedPath);

            resultURL.setPath(encodedPath);
        }
        else
        {
            // Blank for failure.
            LOG_DBG("SaveAs produced no output in '" << relative << "', producing blank url.");
            resultURL.clear();
        }
    }

    LOG_TRC("Save-as URL: " << resultURL.toString());

    if (!_isConvertTo)
    {
        // Normal SaveAs - save to Storage and log result.
        if (resultURL.getScheme() == "file" && !resultURL.getPath().empty())
        {
            // this also sends the saveas: result
            LOG_TRC("Save-as path: " << resultURL.getPath());
            docBroker->uploadAsToStorage(client_from_this(), resultURL.getPath(), wopiFilename,
                                         false, isExportAs);
        }
        else
            sendTextFrameAndLogError("error: cmd=storage kind=savefailed");
    }
    else
    {
        // using the convert-to REST API
        // Once the responders have answered the request, a later result is dropped, since the
        // client has its answer already.
        if (_convertResponders && !_convertResponders->saveAs)
        {
            LOG_DBG("Dropping a save-as result that came after the request was answered.");
            return true;
        }

        // With a save-as responder, the produced document goes to it by its path.
        if (_convertResponders)
        {
            // The produced document is bounded by the same ai.mcp.max_file_size setting that
            // bounds the input. Zero means no limit.
            const std::size_t maxProducedBytes =
                ConfigUtil::getConfigValue<std::size_t>("ai.mcp.max_file_size", 0);

            auto responder = std::move(_convertResponders->saveAs);
            const std::string resultPath = resultURL.getPath();
            const std::size_t producedBytes =
                resultPath.empty() ? 0 : FileUtil::Stat(resultPath).size();
            if (resultPath.empty() || producedBytes == 0)
            {
                responder(false, "the conversion produced no document", std::string(),
                          std::string());
            }
            else if (maxProducedBytes != 0 && producedBytes > maxProducedBytes)
            {
                responder(false, "the produced document is larger than the server accepts",
                          std::string(), std::string());
            }
            else
            {
                responder(true, resultPath, Poco::Path(resultPath).getFileName(),
                          _convertResponders->transformNote);
                docBroker->setBatchSucceeded();
            }

            LOG_TRC("Removing save-as ClientSession after conversion.");
            docBroker->removeSession(client_from_this());
            docBroker->stop("Finished saveas handler.");
            return true;
        }

        if (!resultURL.getPath().empty())
        {
            LOG_TRC("Sending file: " << resultURL.getPath());

            const std::string fileName = Poco::Path(resultURL.getPath()).getFileName();
            http::Response response(http::StatusCode::OK);
            FileServerRequestHandler::hstsHeaders(response);
            if (!fileName.empty())
                response.set("Content-Disposition",
                             FileServerRequestHandler::attachmentDisposition(fileName));
            response.setContentType("application/octet-stream");

            // The conversion worked, also when its client is gone by now.
            docBroker->setBatchSucceeded();

            if (!saveAsSocket)
                LOG_WRN("Conversion of [" << docBroker->getDocKey()
                                          << "] finished after the client disconnected, "
                                          << std::chrono::duration_cast<std::chrono::milliseconds>(
                                                 std::chrono::steady_clock::now() - _viewLoadStart)
                                          << " after the load started. Dropping the result.");
            else
            {
                http::InputFile file(FileUtil::openLocalFileInJail(COOLWSD::EnableMountNamespaces,
                                                                   docBroker->getJailRoot(),
                                                                   resultURL.getPath()));
                HttpHelper::sendFileAndShutdown(saveAsSocket, file, response);
            }
        }
        else if (saveAsSocket)
        {
            // The conversion produced no file, so the client gets an error status.
            LOG_WRN("Conversion of [" << docBroker->getDocKey() << "] produced no output");
            sendConversionFailure(saveAsSocket, "nooutput");
        }

        // Conversion is done, cleanup this fake session.
        LOG_TRC("Removing save-as ClientSession after conversion.");

        // Remove us.
        docBroker->removeSession(client_from_this());

        // Now terminate.
        docBroker->stop("Finished saveas handler.");
    }

    return true;
}
#endif // !MOBILEAPP

bool ClientSession::forwardToClient(const std::shared_ptr<Message>& payload)
{
    if (isCloseFrame())
    {
        LOG_TRC("peer began the closing handshake. Dropping forward message [" << payload->abbr()
                                                                               << ']');
        return true;
    }

    enqueueSendMessage(payload);
    return true;
}

void ClientSession::enqueueSendMessage(const std::shared_ptr<Message>& data)
{
    if (isCloseFrame())
    {
        LOG_TRC("Connection closed, dropping message " << data->id());
        return;
    }

    if (isParked())
    {
        LOG_TRC("Session parked, dropping message " << data->id());
        return;
    }

    const std::shared_ptr<DocumentBroker> docBroker = _docBroker.lock();
    LOG_CHECK_RET(docBroker && "Null DocumentBroker instance", );
    docBroker->ASSERT_CORRECT_THREAD();

    TileWireId wireId = 0;
    bool haveWireId = false;
    if (data->firstTokenMatches("tile:") ||
        data->firstTokenMatches("delta:"))
    {
        // Avoid sending tile or delta if it has the same wireID as the
        // previously sent tile
        wireId = TileDesc::parse(data->firstLine()).getWireId();
        haveWireId = true;
    }

    // The queue is measured by its payload and by the heap each message takes besides, so that
    // many small messages count for what they hold.
    LOG_TRC("Enqueueing client message " << data->id());
    const std::size_t queueBytesBefore = _senderQueue.bytes(SenderQueueMessageOverheadBytes);
    TileWireId droppedTileWireId = 0;
    const bool enqueued = _senderQueue.enqueue(data, &droppedTileWireId);
    const std::size_t queueBytes = _senderQueue.bytes(SenderQueueMessageOverheadBytes);
    const std::size_t maxQueueBytes = MaxSenderQueueBytes;

    // A client whose queue grows past the limit is not reading. Its messages are dropped and it
    // is disconnected, and the broker removes its session, which saves the edits made in it. A
    // session without a protocol, as a conversion has, has no client to read its queue, so the
    // limit is for sessions with one. The check looks at the size of the queue only, not at
    // whether it drains, so a single message larger than the limit disconnects a client that is
    // reading too.
    if (_protocol && queueBytes > maxQueueBytes)
    {
        LOG_ERR("Send queue for session ["
                << getId() << "] of doc [" << Anonymizer::hideAuthorization(getDocURL())
                << "] has grown to "
                << _senderQueue.size() << " messages taking " << queueBytes
                << " bytes, over the limit of "
                << maxQueueBytes << "; the client is not reading. Disconnecting it");
        _senderQueue.clear();
        closeFrame(); // Drop what comes next.

        // A WebSocket is closed at once, as its client reads nothing. A client on another
        // protocol, such as the proxy, gets a close: message with the reason.
        if (!closeAtOnce(_protocol, "send queue full"))
            shutdownGoingAway("send queue full");

        // The broker removes the session on the next pass of its poll.
        const std::weak_ptr<ClientSession> weakSession = client_from_this();
        docBroker->addCallback(
            [weakSession]()
            {
                const std::shared_ptr<ClientSession> session = weakSession.lock();
                if (!session || session->isRemoved())
                    return;

                if (const std::shared_ptr<DocumentBroker> broker = session->getDocumentBroker())
                    broker->removeSession(session);
            });

        return;
    }

    // Half the limit is logged once per crossing, so a client that falls behind shows in the logs
    // before it is disconnected.
    const std::size_t warnBytes = maxQueueBytes / 2;
    if (_protocol && queueBytesBefore <= warnBytes && queueBytes > warnBytes)
    {
        LOG_WRN("Send queue for session ["
                << getId() << "] of doc [" << Anonymizer::hideAuthorization(getDocURL())
                << "] has grown to "
                << _senderQueue.size() << " messages taking " << queueBytes
                << " bytes, over half the limit of "
                << maxQueueBytes << "; the client appears to be reading slowly");
    }

    // If the new tile deduplicated a previously-queued tile, that older tile was
    // counted in _tilesOnFly when first enqueued but will never reach the
    // client (and thus never be acked via tileprocessed). Forget it now to
    // keep the on-fly count accurate; otherwise it leaks until the 10s
    // round-trip timeout and can push us over tilesOnFlyUpperLimit, stalling
    // tile delivery on big screens where dedup happens often.
    if (droppedTileWireId != 0)
        removeTileOnFly(droppedTileWireId);

    // Track sent tile
    if (haveWireId && enqueued)
        addTileOnFly(wireId);
}

void ClientSession::addTileOnFly(TileWireId wireId)
{
    _tilesOnFly.emplace_back(wireId, std::chrono::steady_clock::now());
}

size_t ClientSession::getTilesOnFlyUpperLimit() const
{
    // How many tiles we have on the visible area, set the upper limit accordingly
    Util::Rectangle normalizedVisArea = getNormalizedVisibleArea();

    float tilesOnFlyUpperLimit = 0;
    if (normalizedVisArea.hasSurface() && getTileWidthInTwips() != 0 && getTileHeightInTwips() != 0)
    {
        const int tilesFitOnWidth = (normalizedVisArea.getRight() / getTileWidthInTwips()) -
                                    (normalizedVisArea.getLeft() / getTileWidthInTwips()) + 1;
        const int tilesFitOnHeight = (normalizedVisArea.getBottom() / getTileHeightInTwips()) -
                                     (normalizedVisArea.getTop() / getTileHeightInTwips()) + 1;
        const int tilesInVisArea = tilesFitOnWidth * tilesFitOnHeight;

        tilesOnFlyUpperLimit = std::max(TILES_ON_FLY_MIN_UPPER_LIMIT, tilesInVisArea * 1.1f);
    }
    else
    {
        tilesOnFlyUpperLimit = 200; // Have a big number here to get all tiles requested by file opening
    }
    return tilesOnFlyUpperLimit;
}

void ClientSession::removeOutdatedTilesOnFly(const std::chrono::steady_clock::time_point now)
{
    size_t dropped = 0;
    const auto highTimeoutMs = std::chrono::milliseconds(TILE_ROUNDTRIP_TIMEOUT_MS);
    const auto lowTimeoutMs = std::chrono::milliseconds(int(0.9 * TILE_ROUNDTRIP_TIMEOUT_MS));
    // Check only the beginning of the list, tiles are ordered by timestamp
    while(!_tilesOnFly.empty())
    {
        auto tileIter = _tilesOnFly.begin();
        const auto elapsedTimeMs = std::chrono::duration_cast<
            std::chrono::milliseconds>(now - tileIter->second);
        if (elapsedTimeMs > highTimeoutMs ||
            // once we start dropping - drop lots in a similar range of time
            (dropped > 0 && elapsedTimeMs > lowTimeoutMs))
        {
            LOG_TRC("Tracker tileID " << tileIter->first << " was dropped because of time out ("
                    << elapsedTimeMs
                    << "). Tileprocessed message did not arrive in time.");
            dropped++;
            _tilesOnFly.erase(tileIter);
        }
        else
            break;
    }
    if (dropped > 0)
        LOG_WRN("client not consuming tiles; stalled for " << (TILE_ROUNDTRIP_TIMEOUT_MS/1000) << " seconds: removed tracking for " << dropped << " on the fly tiles");
}

Util::Rectangle ClientSession::getNormalizedVisibleArea() const
{
    Util::Rectangle normalizedVisArea;
    normalizedVisArea.setLeft(std::max(_clientVisibleArea.getLeft(), 0));
    normalizedVisArea.setTop(std::max(_clientVisibleArea.getTop(), 0));
    normalizedVisArea.setRight(_clientVisibleArea.getRight());
    normalizedVisArea.setBottom(_clientVisibleArea.getBottom());
    return normalizedVisArea;
}

void ClientSession::onDisconnect()
{
    LOG_INF("Disconnected, current global number of connections (inclusive): "
            << COOLWSD::NumConnections);

    const std::shared_ptr<DocumentBroker> docBroker = getDocumentBroker();
    LOG_CHECK_RET(docBroker && "Null DocumentBroker instance", );
    docBroker->ASSERT_CORRECT_THREAD();
    const std::string docKey = docBroker->getDocKey();

    // Keep self alive, so that our own dtor runs only at the end of this function. Without this,
    // removeSession() may destroy us and then we can't call our own member functions anymore.
    std::shared_ptr<ClientSession> session = client_from_this();
    try
    {
        if (shouldPark(docBroker))
        {
            docBroker->parkSession(session);
            return;
        }

        // Connection terminated. Destroy session.
        LOG_DBG("on docKey [" << docKey << "] terminated. Cleaning up");

        docBroker->removeSession(session);
    }
    catch (const UnauthorizedRequestException& exc)
    {
        LOG_ERR("Error in client request handler: " << exc.toString());
        const std::string status = "error: cmd=internal kind=unauthorized";
        LOG_TRC("Sending to Client [" << status << ']');
        sendTextFrame(status);
        // We are disconnecting, no need to close the socket here.
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Error in client request handler: " << exc.what());
    }

    try
    {
        if (isCloseFrame())
        {
            LOG_TRC("Normal close handshake.");
            // Client initiated close handshake
            // respond with close frame
            shutdownNormal();
        }
        else if (!SigUtil::getShutdownRequestFlag())
        {
            // something wrong, with internal exceptions
            LOG_TRC("Abnormal close handshake.");
            closeFrame();
            shutdownGoingAway();
        }
        else
        {
            LOG_TRC("Server recycling.");
            closeFrame();
            shutdownGoingAway();
        }
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Exception while closing socket for docKey [" << docKey << "]: " << exc.what());
    }
}

bool ClientSession::shouldPark(const std::shared_ptr<DocumentBroker>& docBroker) const
{
    if (!isReconnectable() || _state != SessionState::LIVE || isRemoved() ||
        isParked() || docBroker->isUnloading() || SigUtil::getShutdownRequestFlag() ||
        SigUtil::getTerminationFlag())
        return false;

    if (ConfigUtil::getConfigValue<int>("net.session_park_timeout_secs", 5) <= 0)
        return false;

    const auto ws = std::dynamic_pointer_cast<WebSocketHandler>(_protocol);
    if (!ws)
        return false; // The proxy protocol has no socket of its own to lose.

    // A proxy can send a Close frame of its own, so only a client that left on purpose, or a close
    // from this side, ends the session at once.
    const WebSocketHandler::CloseOrigin origin = ws->closeOrigin();
    return origin != WebSocketHandler::CloseOrigin::UserExit &&
           origin != WebSocketHandler::CloseOrigin::Local;
}

void ClientSession::park()
{
    const std::shared_ptr<DocumentBroker> docBroker = getDocumentBroker();
    LOG_CHECK_RET(docBroker && "Null DocumentBroker instance", );
    docBroker->ASSERT_CORRECT_THREAD();

    LOG_INF("Parking session [" << getId() << "] of docKey [" << docBroker->getDocKey()
                                << "] until its browser reconnects");

    // The dead connection's handler forgets us, so its socket going away later is silent.
    if (_protocol)
    {
        _protocol->dispose();
        _protocol.reset();
    }

    // The browser rebuilds its document layer from a fresh status, so nothing queued for the old
    // connection is worth keeping.
    _senderQueue.clear();
    _tilesOnFly.clear();
    _parkedSince = std::chrono::steady_clock::now();
}

void ClientSession::unpark(const std::shared_ptr<ProtocolHandlerInterface>& ws,
                           const Poco::URI& uriPublic)
{
    const std::shared_ptr<DocumentBroker> docBroker = getDocumentBroker();
    LOG_CHECK_RET(docBroker && "Null DocumentBroker instance", );
    docBroker->ASSERT_CORRECT_THREAD();
    LOG_ASSERT_MSG(ws, "Need a connection to unpark");

    if (!isParked())
    {
        // The browser came back before this side noticed its old connection was gone. That
        // connection is closed and forgotten, and the new one takes its place.
        LOG_INF("Session [" << getId() << "] takes a new connection while its old one is open");
        const std::shared_ptr<ProtocolHandlerInterface> old = _protocol;
        park();
        closeAtOnce(old, "replaced by a reconnect");
    }
    else
    {
        LOG_INF("Session [" << getId() << "] of docKey [" << docBroker->getDocKey()
                            << "] gets its browser back after "
                            << std::chrono::duration_cast<std::chrono::seconds>(
                                   std::chrono::steady_clock::now() - _parkedSince));
    }

    _protocol = ws;
    ws->setMessageHandler(shared_from_this());
    _parkedSince = std::chrono::steady_clock::time_point();
    // The host may have renewed the access token while the browser was away. The new request
    // carries the current one, so uploads from now on use it.
    Authorization auth = Authorization::create(uriPublic);
    auth.shareFilePluginCredential(_auth);
    _auth = std::move(auth);
    _resyncOnNextLoad = true;
}

void ClientSession::dumpState(std::ostream& os)
{
    Session::dumpState(os);
    const std::shared_ptr<DocumentBroker> docBroker = _docBroker.lock();

    os << "\t\tisLive: " << isLive()
       << "\n\t\tisViewLoaded: " << isViewLoaded()
       << "\n\t\tisDocumentOwner: " << isDocumentOwner()
       << "\n\t\tstate: " << name(_state)
       << "\n\t\tisRemoved: " << _isRemoved
       << "\n\t\theldInput: " << (_heldInput ? _heldInput->size() : 0);

    _auth.dumpState(os);

    os << "\n\t\tkeyEvents: " << _keyEvents
//       << "\n\t\tvisibleArea: " << _clientVisibleArea
       << "\n\t\tclientSelectedPart: " << _clientSelectedPart
       << "\n\t\tvisibleAreaPart: " << _visibleAreaPart
       << "\n\t\ttile size Pixel: " << _tileWidthPixel << 'x' << _tileHeightPixel
       << "\n\t\ttile size Twips: " << _tileWidthTwips << 'x' << _tileHeightTwips
       << "\n\t\tclientZoomPercent: " << _clientZoomPercent
       << "\n\t\tclientEditMode: "
       << (_clientEditMode.has_value() ? (*_clientEditMode ? "editing" : "viewing") : "unknown")
       << "\n\t\trestoredLastViewPosition: " << _restoredLastViewPosition
       << "\n\t\tclientCursor: " << _clientCursor.getLeft() << ',' << _clientCursor.getTop()
       << "\n\t\tclientSelection: " << _clientSelectionStart.getLeft() << ','
       << _clientSelectionStart.getTop() << " to " << _clientSelectionEnd.getLeft() << ','
       << _clientSelectionEnd.getTop()
       << "\n\t\tkit ViewId: " << _kitViewId
       << "\n\t\tour URL (un-trusted): " << _serverURL.getSubURLForEndpoint("")
       << "\n\t\tisTextDocument: " << _isTextDocument
       << "\n\t\tdocumentType: " << _documentType
       << "\n\t\tisReadOnlyForViewFile: " << _isReadOnlyForViewFile
       << "\n\t\tisVectorRendering: " << _isVectorRendering
       << "\n\t\tclipboardKeys[0]: " << _clipboardKeys.getCurrent()
       << "\n\t\tclipboardKeys[1]: " << _clipboardKeys.getPrevious()
       << "\n\t\tclip sockets: " << _clipSockets.size()
       << "\n\t\tproxy access:: " << _proxyAccess
       << "\n\t\tlinkToken set: " << !_linkToken.empty()
       << "\n\t\tmediaKey set: " << !_mediaKey.empty()
       << "\n\t\tisRemoteDocumentConnection: " << _isRemoteDocumentConnection
       << "\n\t\tfilePluginJoinAnswer: "
       << (_filePluginJoinAnswer ? FilePlugin::name(*_filePluginJoinAnswer) : "none")
       << "\n\t\tparked: " << isParked()
       << "\n\t\tparkedFor: "
       << (isParked() ? std::chrono::duration_cast<std::chrono::seconds>(
                            std::chrono::steady_clock::now() - _parkedSince).count()
                      : 0)
       << " s\n\t\tresyncOnNextLoad: " << _resyncOnNextLoad
       << "\n\t\tnextStatusReattached: " << _nextStatusReattached
       << "\n\t\tclientSelectedMode: " << _clientSelectedMode
       << "\n\t\tvisibleAreaMode: " << _visibleAreaMode
       << "\n\t\tconvertResponders: " << static_cast<bool>(_convertResponders)
       << "\n\t\textractResponder: "
       << (_convertResponders && _convertResponders->extract)
       << "\n\t\tsaveAsResponder: " << (_convertResponders && _convertResponders->saveAs)
       << "\n\t\ttransformNote: "
       << (_convertResponders ? _convertResponders->transformNote : std::string())
       << "\n\t\tslideSheetResponder: "
       << (_convertResponders && _convertResponders->slideSheet)
       << "\n\t\trequestedTiles: " << getRequestedTiles().size()
       << "\n\t\tbeingRendered: " << (!docBroker ? -1 : docBroker->tileCache().countTilesBeingRenderedForSession(client_from_this(), std::chrono::steady_clock::now()));

    if (_protocol)
    {
        uint64_t sent = 0;
        uint64_t recv = 0;
        _protocol->getIOStats(sent, recv);
        os << "\n\t\tsent: " << sent / 1024 << " Kbytes";
        os << "\n\t\trecv: " << recv / 1024 << " Kbytes";
        os << "\n\t\tsent/keystroke: " << sent / 1024. / _keyEvents << " Kbytes";
    }

    os << "\n\t\tonFlyUpperLimit: " << getTilesOnFlyUpperLimit();
    os << "\n\t\tonFlyCount: " << getTilesOnFlyCount();
    if (_tilesOnFly.size() > 0)
        os << " between wid: " << _tilesOnFly.front().first << " as of " <<
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - _tilesOnFly.front().second) << " ms "
              " and wid: " << _tilesOnFly.back().first << " as of " <<
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - _tilesOnFly.back().second) << " ms ";

    os << '\n';
    _senderQueue.dumpState(os);

    // FIXME: need to dump other bits ...
}

const std::string &ClientSession::getOrCreateProxyAccess()
{
    if (_proxyAccess.empty())
        _proxyAccess = Util::rng::getHexString(
            ProxyAccessTokenLengthBytes);
    return _proxyAccess;
}

void ClientSession::handleTileInvalidation(const std::string& message,
    const std::shared_ptr<DocumentBroker>& docBroker)
{
    docBroker->invalidateTiles(message, getCanonicalViewId());

    // A client that draws from vector primitives gets its changes as pushed deltas.
    if (_isVectorRendering)
    {
        LOG_TRC("Session [" << getId() << "] draws from vector primitives - skip invalidation");
        return;
    }

    // Skip requesting new tiles if we don't have client visible area data yet.
    if(!_clientVisibleArea.hasSurface() ||
       _tileWidthPixel == 0 || _tileHeightPixel == 0 ||
       _tileWidthTwips == 0 || _tileHeightTwips == 0 ||
       (_clientSelectedPart.empty() && !_isTextDocument))
    {
        LOG_TRC("No visible area received yet - skip invalidation");
        return;
    }

    // While saving / shutting down we can get big invalidatiions: ignore them
    if (isCloseFrame()) {
        LOG_TRC("Session [" << getId() << "] ignoring invalidation during close: '" << message);
        return;
    }

    std::string part("0");
    int mode = 0;
    TileWireId wireId = 0;
    Util::Rectangle invalidateRect = TileCache::parseInvalidateMsg(message, part, mode, wireId);

    static constexpr SplitPaneName panes[4] = {
        TOPLEFT_PANE,
        TOPRIGHT_PANE,
        BOTTOMLEFT_PANE,
        BOTTOMRIGHT_PANE
    };
    Util::Rectangle paneRects[4];
    int numPanes = 0;
    for(int i = 0; i < 4; ++i)
    {
        if(!isSplitPane(panes[i]))
            continue;

        Util::Rectangle rect = getNormalizedVisiblePaneArea(panes[i]);
        if (rect.intersects(invalidateRect)) {
            paneRects[numPanes++] = rect;
        }
    }

    // We can ignore the invalidation if it's outside of all split-panes.
    if(!numPanes)
        return;

    if( part == "-1" ) // If no part is specified we use the part used by the client
        part = _clientSelectedPart;

    CanonicalViewId canonicalViewId = getCanonicalViewId();

    std::vector<TileDesc> invalidTiles;
    if((part == _clientSelectedPart && mode == _clientSelectedMode) || _isTextDocument)
    {
        for(int paneIdx = 0; paneIdx < numPanes; ++paneIdx)
        {
            const Util::Rectangle& normalizedVisArea = paneRects[paneIdx];
            // The area ends just before its bottom and right edges.
            const int lastVertTile = (normalizedVisArea.getBottom() - 1) / _tileHeightTwips;
            const int lastHoriTile = (normalizedVisArea.getRight() - 1) / _tileWidthTwips;

            // Iterate through visible tiles
            for(int i = normalizedVisArea.getTop() / _tileHeightTwips; i <= lastVertTile; ++i)
            {
                for(int j = normalizedVisArea.getLeft() / _tileWidthTwips; j <= lastHoriTile; ++j)
                {
                    // Find tiles affected by invalidation
                    Util::Rectangle tileRect (j * _tileWidthTwips, i * _tileHeightTwips, _tileWidthTwips, _tileHeightTwips);
                    if(invalidateRect.intersects(tileRect))
                    {
                        TileDesc desc(canonicalViewId, part, mode,
                                      _tileWidthPixel, _tileHeightPixel,
                                      j * _tileWidthTwips, i * _tileHeightTwips,
                                      _tileWidthTwips, _tileHeightTwips, -1, 0, -1);

                        bool dup = false;
                        // Check we don't have duplicates
                        for (const auto &it : invalidTiles)
                        {
                            if (it == desc)
                            {
                                LOG_TRC("Duplicate tile skipped from invalidation " << desc.debugName());
                                dup = true;
                                break;
                            }
                        }

                        if (!dup)
                        {
                            invalidTiles.push_back(desc);

                            TileWireId makeDelta = 1;
                            // FIXME: mobile with no TileCache & flushed kit cache
                            // FIXME: out of (a)sync kit vs. TileCache re: keyframes ?
                            if (getDocumentBroker()->hasTileCache() &&
                                !getDocumentBroker()->tileCache().lookupTile(desc))
                                makeDelta = 0; // force keyframe
                            invalidTiles.back().setOldWireId(makeDelta);
                            invalidTiles.back().setWireId(0);
                        }
                    }
                }
            }
        }
    }

    if(!invalidTiles.empty())
    {
        TileCombined tileCombined = TileCombined::create(invalidTiles);
        tileCombined.setCanonicalViewId(canonicalViewId);
        docBroker->handleTileCombinedRequest(tileCombined, false, client_from_this());
    }
}

bool ClientSession::isSplitPane(const SplitPaneName paneName) const
{
    if (paneName == BOTTOMRIGHT_PANE)
        return true;

    if (paneName == TOPLEFT_PANE)
        return (_splitX && _splitY);

    if (paneName == TOPRIGHT_PANE)
        return _splitY;

    if (paneName == BOTTOMLEFT_PANE)
        return _splitX;

    return false;
}

Util::Rectangle ClientSession::getNormalizedVisiblePaneArea(const SplitPaneName paneName) const
{
    Util::Rectangle normalizedVisArea = getNormalizedVisibleArea();
    if (!_splitX && !_splitY)
        return paneName == BOTTOMRIGHT_PANE ? normalizedVisArea : Util::Rectangle();

    int freeStartX = normalizedVisArea.getLeft() + _splitX;
    int freeStartY = normalizedVisArea.getTop()  + _splitY;
    int freeWidth = normalizedVisArea.getWidth() - _splitX;
    int freeHeight = normalizedVisArea.getHeight() - _splitY;

    switch (paneName)
    {
    case BOTTOMRIGHT_PANE:
        return Util::Rectangle(freeStartX, freeStartY, freeWidth, freeHeight);
    case TOPLEFT_PANE:
        return (_splitX && _splitY) ? Util::Rectangle(0, 0, _splitX, _splitY) : Util::Rectangle();
    case TOPRIGHT_PANE:
        return _splitY ? Util::Rectangle(freeStartX, 0, freeWidth, _splitY) : Util::Rectangle();
    case BOTTOMLEFT_PANE:
        return _splitX ? Util::Rectangle(0, freeStartY, _splitX, freeHeight) : Util::Rectangle();
    default:
        assert(false && "Unknown split-pane name");
    }

    return Util::Rectangle();
}

TilePrioritizer::Priority ClientSession::getTilePriority(const TileDesc& tile) const
{
    // A text document renders one continuous part, so its tiles always belong to the part the
    // client is looking at. Elsewhere the client asks for another part to have it ready for a part
    // switch.
    const bool isVisiblePart = _isTextDocument || (tile.getPart() == _clientSelectedPart &&
                                                   tile.getEditMode() == _clientSelectedMode);

    const Util::Rectangle visibleArea = getNormalizedVisibleArea();
    if (!visibleArea.hasSurface())
        return TilePrioritizer::Priority::NORMAL;

    const int preloadMargin =
        TILE_PRELOAD_SCREENS * std::max(visibleArea.getWidth(), visibleArea.getHeight());

    static constexpr SplitPaneName panes[4] = {
        BOTTOMRIGHT_PANE,
        TOPLEFT_PANE,
        TOPRIGHT_PANE,
        BOTTOMLEFT_PANE
    };

    // Only a spreadsheet freezes rows or columns. Without a split the bottom right pane is the
    // whole visible area and ranks the tile on its own; with one, a frozen pane stays at the
    // document origin while the rest of the view scrolls away from it, so every pane is ranked and
    // the highest rank wins. The caret is followed in the kit and not here, so no cursor area is
    // given and no tile is ranked by it.
    const int paneCount = (_splitX || _splitY) ? 4 : 1;
    TilePrioritizer::Priority priority = TilePrioritizer::Priority::NONE;
    for (int i = 0; i < paneCount; ++i)
    {
        if (!isSplitPane(panes[i]))
            continue;

        // The bottom right pane is the one that scrolls, so it is the only one that fills in ahead
        // of itself. A frozen pane keeps showing the same rows or columns, so its tiles rank by
        // what it shows now.
        const int margin = panes[i] == BOTTOMRIGHT_PANE ? preloadMargin : 0;

        priority = std::max(priority, TilePrioritizer::rankTile(
                                          tile, isVisiblePart, Util::Rectangle(),
                                          getNormalizedVisiblePaneArea(panes[i]), margin, margin));
    }

    return priority;
}

bool ClientSession::canSendTile(const TileDesc& tile) const
{
    // A client that has room for another tile gets whatever it asked for, so where the tile sits
    // matters only while its capacity is spent.
    if (getTilesOnFlyCount() < getTilesOnFlyUpperLimit())
        return true;

    // A preview is drawn for a slide panel or a thumbnail, so it belongs to no visible area and
    // there is nothing to judge it by. The client asks for one when the panel needs it rather than
    // as it scrolls, so it goes out.
    if (tile.isPreview())
        return true;

    // Nothing is known yet about what the client is looking at, so its tiles get the benefit of
    // the doubt.
    if (!getNormalizedVisibleArea().hasSurface())
        return true;

    // The client has moved to another part or edit mode since it last told us what it was looking
    // at, so the visible area describes where it used to be and there is nothing to place this
    // tile against. The tiles of the part it has moved to go out, and the ones it is leaving
    // behind wait, until it reports the area it is looking at now.
    if (_visibleAreaPart != _clientSelectedPart || _visibleAreaMode != _clientSelectedMode)
        return tile.getPart() == _clientSelectedPart && tile.getEditMode() == _clientSelectedMode;

    // What the client shows now and what it is about to show go out. A tile it has scrolled away
    // from, or one of a part it is not looking at, waits in the cache until it is asked for again.
    return getTilePriority(tile) >= TilePrioritizer::Priority::HIGH;
}

// This removes the <div id="meta-origin" ...> tag which was added in
// ClientSession::postProcessCopyPayload(), else the payload parsing
// in ChildSession::setClipboard() will fail.
// To see why, refer
// 1. ChildSession::getClipboard() where the data for various
//    flavours along with flavour-type and length fields are packed into the payload.
// 2. The clipboard payload parsing code in ClipboardData::read().
bool ClientSession::preProcessSetClipboardPayload(std::istream& in, std::ostream& out)
{
    // Every format, in the layout of ClipboardData: the div goes from the HTML entry, and the size
    // written for that entry counts what is left. An older server counts the size of the HTML
    // entry without the div, so that entry ends before the closing tags, and the div goes from the
    // payload as a whole, which leaves its sizes right.
    if (in.peek() != '<' && in.peek() != '{' && ClipboardData::isOwnFormat(in))
    {
        in.clear();
        in.seekg(0, std::ios::beg);
        std::ostringstream processed;
        if (processClipboardHtml(in, processed, removeMetaOrigin))
        {
            const std::string payload = processed.str();
            out.write(payload.data(), payload.size());
            return true;
        }
    }

    in.clear();
    in.seekg(0, std::ios::beg);
    return removeMetaOrigin(in, out);
}

std::string ClientSession::processSVGContent(const std::string& svg)
{
    const std::shared_ptr<DocumentBroker> docBroker = _docBroker.lock();
    if (!docBroker)
    {
        LOG_ERR("No DocBroker to process SVG content");
        return svg;
    }

    bool broken = false;
    std::ostringstream oss;
    std::string::size_type pos = 0;
    for (;;)
    {
        static constexpr std::string_view prefix = "src=\"file:///tmp/";
        const auto start = svg.find(prefix, pos);
        if (start == std::string::npos)
        {
            // Copy the rest and finish.
            oss << svg.substr(pos);
            break;
        }

        const auto startFilename = start + prefix.size();
        const auto end = svg.find('"', startFilename);
        if (end == std::string::npos)
        {
            // Broken file; leave it as-is. Better to have no video than no slideshow.
            broken = true;
            break;
        }

        auto dot = svg.find('.', startFilename);
        if (dot == std::string::npos || dot > end)
            dot = end;

        const std::string id = svg.substr(startFilename, dot - startFilename);
        oss << svg.substr(pos, start - pos);

        const std::string fileUrl = svg.substr(start + 5, end - start - 5);
        const std::string mediaUrl = registerEmbeddedMedia(docBroker, id, fileUrl, std::string());
        oss << "src=\"" << Util::replace(mediaUrl, "&", "&amp;") << '"';
        pos = end + 1;
    }

    return broken ? svg : oss.str();
}

std::string ClientSession::getIsAdminUserStatus() const
{
    return getIsAdminUser().has_value() ? (getIsAdminUser().value() ? "true" : "false") : "null";
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
