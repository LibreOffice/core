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
 * Implementation of request vetting and validation.
 * Classes: RequestVettingStation
 */

#include <config.h>

#include "RequestVettingStation.hpp"

#include <common/Anonymizer.hpp>
#include <common/FileUtil.hpp>
#include <common/JsonUtil.hpp>
#include <common/Log.hpp>
#include <common/TraceEvent.hpp>
#include <common/Util.hpp>
#include <wsd/COOLWSD.hpp>
#include <wsd/CacheUtil.hpp>
#include <wsd/ClientRequestDispatcher.hpp>
#include <wsd/ClientSession.hpp>
#include <wsd/DocumentBroker.hpp>
#include <wsd/Exceptions.hpp>
#include <wsd/FilePluginSignIn.hpp>
#include <wsd/RequestDetails.hpp>
#include <wsd/ServerAuditUtil.hpp>
#include <wsd/ServerURL.hpp>
#include <wsd/SharedSettings.hpp>
#include <wsd/Storage.hpp>

#include <Poco/File.h>
#include <Poco/Path.h>

#if !MOBILEAPP
#include <common/JailUtil.hpp>
#include <wsd/wopi/CheckFileInfo.hpp>
#endif // !MOBILEAPP

namespace
{
void sendLoadResult(const std::shared_ptr<ClientSession>& clientSession, bool success,
                    const std::string& errorMsg)
{
    const std::string result = success ? "" : "Error while loading document";
    const std::string resultstr = success ? "true" : "false";
    // Some sane limit, otherwise we get problems transferring this
    // to the client with large strings (can be a whole webpage)
    // Replace reserved characters before sending.
    std::string errorMsgFormatted = COOLProtocol::getAbbreviatedMessage(errorMsg);
    Util::replaceInPlace(errorMsgFormatted, '"', '\'');
    clientSession->sendTextFrame(
        "commandresult: { \"command\": \"load\", \"success\": " + resultstr + ", \"result\": \"" +
        result + "\", \"errorMsg\": \"" + errorMsgFormatted + "\"}");
}

} // anonymous namespace

void RequestVettingStation::handleRequest(const std::string& id)
{
    _id = id;

    const std::string url = _requestDetails.getDocumentURI();

    const auto uriPublic = RequestDetails::sanitizeURI(url);
    const auto docKey = RequestDetails::getDocKey(uriPublic);
    const std::string fileId = Uri::getFilenameFromURL(Uri::decode(docKey));
    if (Anonymizer::enabled())
    {
        Anonymizer::mapAnonymized(fileId,
                                  fileId); // Identity mapping, since fileId is already obfuscated
    }

    // Check if readonly session is required.
    const bool isReadOnly = Uri::hasReadonlyPermission(uriPublic.toString());

    LOG_INF("URL [" << Anonymizer::anonymizeUrl(url)
                    << "] will be proactively vetted. Sanitized uriPublic: ["
                    << Anonymizer::anonymizeUrl(uriPublic.toString()) << "], docKey: [" << docKey
                    << "], session: [" << _id << "], fileId: [" << fileId << "] "
                    << (isReadOnly ? "(readonly)" : "(writable)"));

    // Before we create DocBroker with a SocketPoll thread, a ClientSession, and a Kit process,
    // we need to vet this request by invoking CheckFileInfo.
    // For that, we need the storage settings to create a connection.
    const StorageBase::StorageType storageType =
        StorageBase::validate(uriPublic, /*takeOwnership=*/false);
    switch (storageType)
    {
        case StorageBase::StorageType::Unsupported:
            LOG_ERR("Unsupported URI [" << Anonymizer::anonymizeUrl(uriPublic.toString())
                                        << "] or no storage configured");
            throw BadRequestException("No Storage configured or invalid URI " +
                                      Anonymizer::anonymizeUrl(uriPublic.toString()) + ']');

            break;
        case StorageBase::StorageType::Unauthorized:
            LOG_ERR("No authorized hosts found matching the target host [" << uriPublic.getHost()
                                                                           << "] in config");
            sendUnauthorizedErrorAndShutdown();
            break;

        case StorageBase::StorageType::Conversion:
            LOG_INF("URI [" << Anonymizer::anonymizeUrl(uriPublic.toString()) << "] on docKey ["
                            << docKey << "] is for a document conversion");
            break;

#if ENABLE_LOCAL_FILESYSTEM
        case StorageBase::StorageType::FileSystem:
            LOG_INF("URI [" << Anonymizer::anonymizeUrl(uriPublic.toString()) << "] on docKey ["
                            << docKey << "] is for a FileSystem document");
            break;
#endif // ENABLE_LOCAL_FILESYSTEM

#if !MOBILEAPP
        case StorageBase::StorageType::Wopi:
            LOG_INF("URI [" << Anonymizer::anonymizeUrl(uriPublic.toString()) << "] on docKey ["
                            << docKey << "] is for a WOPI document");

            // CheckFileInfo asynchronously.
            checkFileInfo(uriPublic, HTTP_REDIRECTION_LIMIT);
            break;
#endif //!MOBILEAPP
    }
}

void RequestVettingStation::sendUnauthorizedErrorAndShutdown()
{
    std::string error = "error: cmd=internal kind=unauthorized";

#if !MOBILEAPP
    if (_checkFileInfo)
    {
        std::string sslVerifyResult = _checkFileInfo->getSslVerifyMessage();
        if (!sslVerifyResult.empty())
            error += " code=" + Util::base64Encode(sslVerifyResult);
    }
#endif
    sendErrorAndShutdown(error, WebSocketHandler::StatusCodes::POLICY_VIOLATION);
}

#if !MOBILEAPP

void RequestVettingStation::sendCheckFileInfoErrorAndShutdown()
{
    // A host that gave no answer, or a transient error, is unavailable, and the user is told so. A
    // host that refused the user, or whose certificate we refused, is reported as unauthorized,
    // with the reason.
    const CheckFileInfo::State state =
        _checkFileInfo ? _checkFileInfo->state() : CheckFileInfo::State::None;
    if ((state == CheckFileInfo::State::NoAnswer || state == CheckFileInfo::State::Transient) &&
        _checkFileInfo->getSslVerifyMessage().empty())
    {
        sendErrorAndShutdown("error: cmd=internal kind=storageunavailable",
                             WebSocketHandler::StatusCodes::UNEXPECTED_CONDITION);
    }
    else
        sendUnauthorizedErrorAndShutdown();
}

void RequestVettingStation::launchInstallPresets()
{
    SharedSettings sharedSettings(_checkFileInfo->url(), _checkFileInfo->wopiInfo());
    if (sharedSettings.getUri().empty())
        return;

    const std::string& configId = sharedSettings.getConfigId();

    auto finishedCallback = [selfWeak = weak_from_this(), this,
                             configId](bool success, const std::vector<std::string>& failedPresets)
    {
        std::shared_ptr<RequestVettingStation> selfLifecycle = selfWeak.lock();
        if (!selfLifecycle)
            return;

        // A shared configuration is installed once for everyone who uses it, so it is only
        // used whole.
        if (!success || !failedPresets.empty())
        {
            LOG_ERR("Failed to install config [" << configId << "]");
            sendErrorAndShutdown("error: cmd=internal kind=configfailed",
                                 WebSocketHandler::StatusCodes::UNEXPECTED_CONDITION);
        }
        else
        {
            COOLWSD::checkDiskSpaceAndWarnClients(true);
            COOLWSD::ensureSubForKit(configId);
        }
        _asyncInstallTask.reset();
    };

    // if this wopi server has some shared settings we want to have a subForKit for those settings
    std::string presetsPath = Poco::Path(COOLWSD::ChildRoot, JailUtil::CHILDROOT_TMP_SHARED_PRESETS_PATH).toString();
    std::string configIdPresets = Poco::Path(presetsPath, Uri::encode(configId)).toString();
    if (!FileUtil::Stat(configIdPresets).exists())
        LOG_INF("Shared settings config id " << configId << " is from: "
                << Anonymizer::anonymizeUrl(sharedSettings.getConfigIdSource()));
    Poco::File(Poco::Path(configIdPresets, "autotext")).createDirectories();
    Poco::File(Poco::Path(configIdPresets, "wordbook")).createDirectories();
    Poco::File(Poco::Path(configIdPresets, "themes")).createDirectories();
    Poco::Path sharedTemplates(configIdPresets, "template");
    sharedTemplates.makeDirectory();
    sharedTemplates.pushDirectory("presnt");
    Poco::File(sharedTemplates).createDirectories();
    // ensure the server config is downloaded and populate a subforkit when config is available
    _asyncInstallTask = DocumentBroker::asyncInstallPresets(_poll, configId, sharedSettings.getUri(), configIdPresets,
                                                            /*sharedPresets=*/true, nullptr,
                                                            finishedCallback);
}

#endif

void RequestVettingStation::handleRequest(const std::string& id,
                                          const RequestDetails& requestDetails,
                                          const std::shared_ptr<WebSocketHandler>& ws,
                                          const std::shared_ptr<StreamSocket>& socket,
                                          unsigned mobileAppDocId, const std::string& originalDocUrl,
                                          SocketDisposition& /*disposition*/)
{
    _id = id;
    _requestDetails = requestDetails;
    _ws = ws;
    _socket = socket;
    _mobileAppDocId = mobileAppDocId;
    _originalDocUrl = originalDocUrl;

    std::string url = _requestDetails.getDocumentURI();

    const auto uriPublic = RequestDetails::sanitizeURI(url);
    std::string docKey = RequestDetails::getDocKey(uriPublic);
    const std::string fileId = Uri::getFilenameFromURL(Uri::decode(docKey));
    if (Anonymizer::enabled())
    {
        Anonymizer::mapAnonymized(fileId,
                                  fileId); // Identity mapping, since fileId is already obfuscated
    }

    // Check if readonly session is required.
    const bool isReadOnly = Uri::hasReadonlyPermission(uriPublic.toString());

    LOG_INF("URL [" << Anonymizer::anonymizeUrl(url) << "] for WS Request. Sanitized uriPublic: ["
                    << Anonymizer::anonymizeUrl(uriPublic.toString()) << "], docKey: [" << docKey
                    << "], session: [" << _id << "], fileId: [" << fileId << "] "
                    << (isReadOnly ? "(readonly)" : "(writable)"));

    // Before we create DocBroker with a SocketPoll thread, a ClientSession, and a Kit process,
    // we need to vet this request by invoking CheckFileInfo.
    // For that, we need the storage settings to create a connection.
    const StorageBase::StorageType storageType =
        StorageBase::validate(uriPublic, /*takeOwnership=*/false);
    switch (storageType)
    {
        case StorageBase::StorageType::Unsupported:
            LOG_ERR("Unsupported URI [" << Anonymizer::anonymizeUrl(uriPublic.toString())
                                        << "] or no storage configured");
            throw BadRequestException("No Storage configured or invalid URI " +
                                      Anonymizer::anonymizeUrl(uriPublic.toString()) + ']');

            break;
        case StorageBase::StorageType::Unauthorized:
            LOG_ERR("No authorized hosts found matching the target host [" << uriPublic.getHost()
                                                                           << "] in config");
            sendUnauthorizedErrorAndShutdown();
            break;

        case StorageBase::StorageType::Conversion:
            LOG_INF("URI [" << Anonymizer::anonymizeUrl(uriPublic.toString()) << "] on docKey ["
                            << docKey << "] is for a document conversion");

            LOG_TRC("Dissociating client socket from "
                    "ClientRequestDispatcher and creating DocBroker for ["
                    << docKey << ']');

            // Create the DocBroker.
            if (std::shared_ptr<DocumentBroker> docBroker =
                    createDocBroker(docKey, "", url, uriPublic))
            {
                createClientSession(docBroker, docKey, url, uriPublic);
            }
            break;

#if ENABLE_LOCAL_FILESYSTEM
        case StorageBase::StorageType::FileSystem:
            LOG_INF("URI [" << Anonymizer::anonymizeUrl(uriPublic.toString()) << "] on docKey ["
                            << docKey << "] is for a FileSystem document");

            LOG_TRC("Dissociating client socket from "
                             "ClientRequestDispatcher and creating DocBroker for ["
                          << docKey << ']');

            // Create the DocBroker.
            if (std::shared_ptr<DocumentBroker> docBroker = createDocBroker(docKey, "",
                        url, uriPublic))
            {
                createClientSession(docBroker, docKey, url, uriPublic);
            }
            break;
#endif // ENABLE_LOCAL_FILESYSTEM

#if !MOBILEAPP
        case StorageBase::StorageType::Wopi:
            LOG_INF("URI [" << Anonymizer::anonymizeUrl(uriPublic.toString()) << "] on docKey ["
                            << docKey << "] is for a WOPI document");
            // Remove from the current poll and transfer.
            LOG_TRC("Dissociating client socket from "
                             "ClientRequestDispatcher and invoking CheckFileInfo for ["
                          << docKey << "], "
                          << (_checkFileInfo ? CheckFileInfo::name(_checkFileInfo->state())
                                             : "no CheckFileInfo"));

            // CheckFileInfo and only when it's good create DocBroker.
            if (_checkFileInfo && _checkFileInfo->state() == CheckFileInfo::State::Active)
            {
                // Wait for CheckFileInfo result.
                LOG_DBG("CheckFileInfo request is in progress. Will resume when done");
            }
            else if (_checkFileInfo &&
                     _checkFileInfo->state() == CheckFileInfo::State::Pass &&
                     _checkFileInfo->wopiInfo())
            {
                SharedSettings sharedSettings(_checkFileInfo->url(), _checkFileInfo->wopiInfo());
                transferToDocBroker(_checkFileInfo->url().toString(),
                                    sharedSettings.getConfigId(),
                                    _checkFileInfo->getSslVerifyMessage());
            }
            else if (_checkFileInfo == nullptr ||
                     _checkFileInfo->state() == CheckFileInfo::State::None ||
                     _checkFileInfo->state() == CheckFileInfo::State::NoAnswer ||
                     _checkFileInfo->state() == CheckFileInfo::State::Transient)
            {
                // We haven't tried, or the host didn't answer in time or asked
                // us to come back later. Either way it hasn't refused us, so
                // retry rather than report the user as unauthorized.
                _checkFileInfo.reset();
                checkFileInfo(uriPublic, HTTP_REDIRECTION_LIMIT);
            }
            else
            {
                // We had a response, but it was empty/error. Meaning the user is unauthorized.
                assert(_checkFileInfo && !_checkFileInfo->wopiInfo() &&
                       "Unexpected to have wopiInfo");

                LOG_ERR("CheckFileInfo failed for [" << docKey
                          << "], "
                          << (_checkFileInfo ? CheckFileInfo::name(_checkFileInfo->state())
                                             : "no CheckFileInfo"));

                sendCheckFileInfoErrorAndShutdown();
            }
            break;
#endif //!MOBILEAPP
    }
}

#if !MOBILEAPP
void RequestVettingStation::transferToDocBroker(const std::string& url,
                                                const std::string& configId,
                                                const std::string& sslVerifyResult)
{
    // The final URL might be different due to redirection.
    const auto uriPublic = RequestDetails::sanitizeURI(url);
    const auto docKey = RequestDetails::getDocKey(uriPublic);
    LOG_DBG("WOPI::CheckFileInfo succeeded and will create DocBroker ["
            << docKey << "] now with URL: [" << url << ']');
    if (std::shared_ptr<DocumentBroker> docBroker = createDocBroker(docKey, configId, url, uriPublic))
    {
        launchInstallPresets();
        if (_ws)
        {
            // If we don't have the WebSocket, defer creating the client session.
            createClientSession(docBroker, docKey, url, uriPublic);
        }
        else
        {
            LOG_DBG("WOPI::CheckFileInfo succeeded but we don't have the client's "
                    "WebSocket yet. Deferring the ClientSession creation.");
        }

        // If there is anything dubious about the ssl connection provide a
        // warning about that.
        if (!sslVerifyResult.empty())
        {
            LOG_WRN("SSL verification warning: '" << sslVerifyResult << "' seen on CheckFileInfo for ["
                    << docKey << "]");
#if !WASMAPP
            docBroker->setCertAuditWarning();
#endif
        }
    }
}

void RequestVettingStation::checkFileInfo(const Poco::URI& uri, int redirectLimit)
{
    auto cfiContinuation = [this](CheckFileInfo& checkFileInfo)
    {
        _checkFileInfoEnd = std::chrono::steady_clock::now();
        assert(&checkFileInfo == _checkFileInfo.get() && "Unknown CheckFileInfo instance");
        if (_checkFileInfo && _checkFileInfo->state() == CheckFileInfo::State::Pass &&
            _checkFileInfo->wopiInfo())
        {
            SharedSettings sharedSettings(checkFileInfo.url(), _checkFileInfo->wopiInfo());
            transferToDocBroker(checkFileInfo.url().toString(),
                                sharedSettings.getConfigId(),
                                checkFileInfo.getSslVerifyMessage());
        }
        else
        {
            if (_ws)
            {
                LOG_DBG("WOPI::CheckFileInfo failed, sending error and closing connection now");
                sendCheckFileInfoErrorAndShutdown();
            }
            else
            {
                LOG_DBG("WOPI::CheckFileInfo failed but no client WebSocket to send error to");
            }
        }
    };

    // CheckFileInfo asynchronously.
    assert(_checkFileInfo == nullptr);
    _checkFileInfo = std::make_shared<CheckFileInfo>(_poll, uri, std::move(cfiContinuation));
    _checkFileInfoStart = std::chrono::steady_clock::now();
    _checkFileInfo->checkFileInfo(redirectLimit);
}
#endif //!MOBILEAPP

std::shared_ptr<DocumentBroker> RequestVettingStation::createDocBroker(
        const std::string& docKey, const std::string& configId,
        const std::string& url, const Poco::URI& uriPublic)
{
    // Request a kit process for this doc.
    auto [docBroker, error] =
        findOrCreateDocBroker(DocumentBroker::ChildType::Interactive, url, docKey,
                              configId, _id, uriPublic, _mobileAppDocId);

    if (docBroker)
    {
        docBroker->loadTimings().record("wopiPostReceived", _wopiPostReceived);
        if (_checkFileInfoStart.time_since_epoch().count() != 0)
            docBroker->loadTimings().record("checkFileInfoStart", _checkFileInfoStart);
        if (_checkFileInfoEnd.time_since_epoch().count() != 0)
            docBroker->loadTimings().record("checkFileInfoEnd", _checkFileInfoEnd);

        // Indicate to the client that we're connecting to the docbroker.
        if (_ws)
        {
            static constexpr std::string_view statusConnect = "progress: { \"id\":\"connect\" }";
            LOG_TRC("Sending to Client [" << statusConnect << ']');
            _ws->sendTextMessage(statusConnect);
        }

        LOG_DBG("DocBroker [" << docKey << "] acquired for [" << url << ']');
        return docBroker;
    }

    // Failed.
    LOG_ERR("Failed to create DocBroker [" << docKey << "]: " << error);
    sendErrorAndShutdown(error, WebSocketHandler::StatusCodes::UNEXPECTED_CONDITION);

    return nullptr;
}

namespace
{
void sendErrorAndShutdownWS(const std::shared_ptr<WebSocketHandler>& ws, const std::string_view msg,
                            WebSocketHandler::StatusCodes statusCode)
{
    if (ws)
    {
        ws->sendTextMessage(msg);
        ws->shutdown(statusCode, msg); // And ignore input (done in shutdown()).
    }
}

/// Adds clientSession to docBroker, which loads the document for it, and tells the client of
/// the result. fd is the client's socket, for the log.
void addSessionAndReport(const std::shared_ptr<DocumentBroker>& docBroker,
                         const std::shared_ptr<ClientSession>& clientSession,
                         std::unique_ptr<WopiStorage::WOPIFileInfo> wopiFileInfo,
                         const std::shared_ptr<WebSocketHandler>& ws, int fd)
{
    try
    {
        // Will download synchronously, but in own docBroker thread.
        docBroker->addSession(clientSession, std::move(wopiFileInfo));

        COOLWSD::checkDiskSpaceAndWarnClients(true);
        // Users of development versions get just an info
        // when reaching max documents or connections
        COOLWSD::checkSessionLimitsAndWarnClients();

        sendLoadResult(clientSession, /*success=*/true, /*errorMsg=*/std::string());
        clientSession->releaseHeldInput();
    }
    catch (const UnauthorizedRequestException& exc)
    {
        LOG_ERR_S("Unauthorized Request while starting session on "
                  << docBroker->getDocKey() << " for socket #" << fd
                  << ". Terminating connection. Error: " << exc.what());
        sendErrorAndShutdownWS(ws, "error: cmd=internal kind=unauthorized",
                               WebSocketHandler::StatusCodes::POLICY_VIOLATION);
    }
    catch (const AccessDeniedException& exc)
    {
        LOG_WRN_S("Access denied while starting session on "
                  << docBroker->getDocKey() << " for socket #" << fd
                  << ". Terminating connection. Error: " << exc.what());
        sendErrorAndShutdownWS(ws, "error: cmd=internal kind=accessdenied",
                               WebSocketHandler::StatusCodes::POLICY_VIOLATION);
    }
    catch (const StorageConnectionException& exc)
    {
        LOG_ERR_S("Storage error while starting session on "
                  << docBroker->getDocKey() << " for socket #" << fd
                  << ". Terminating connection. Error: " << exc.what());
        sendErrorAndShutdownWS(
            ws, COOLProtocol::buildErrorFrame("storage", "loadfailed", exc.what()),
            WebSocketHandler::StatusCodes::POLICY_VIOLATION);
    }
    catch (const StorageSpaceLowException& exc)
    {
        LOG_ERR_S("Disk-Full error while starting session on "
                  << docBroker->getDocKey() << " for socket #" << fd
                  << ". Terminating connection. Error: " << exc.what());
        sendErrorAndShutdownWS(
            ws, COOLProtocol::buildErrorFrame("internal", "diskfull", exc.what()),
            WebSocketHandler::StatusCodes::UNEXPECTED_CONDITION);
    }
    catch (const std::exception& exc)
    {
        LOG_ERR_S("Error while starting session on "
                  << docBroker->getDocKey() << " for socket #" << fd
                  << ". Terminating connection. Error: " << exc.what());
        sendErrorAndShutdownWS(ws, "error: cmd=storage kind=loadfailed",
                               WebSocketHandler::StatusCodes::POLICY_VIOLATION);
    }
}

using SharedFileInfo = std::shared_ptr<std::unique_ptr<WopiStorage::WOPIFileInfo>>;

#if !MOBILEAPP
/// Adds clientSession, which joins a document that another user opened, once the file plugin
/// allows its user. The client's messages, such as "load", wait until then, and the user gets
/// nothing of the document, nor of the others in it, before.
void addAfterFilePluginJoin(const std::shared_ptr<DocumentBroker>& docBroker,
                            const std::shared_ptr<ClientSession>& clientSession,
                            const SharedFileInfo& wopiFileInfo,
                            const std::shared_ptr<WebSocketHandler>& ws,
                            const std::shared_ptr<StreamSocket>& streamSocket)
{
    streamSocket->enableProcessInput(false);
    const int fd = streamSocket->getFD();
    const std::weak_ptr<StreamSocket> weakSocket = streamSocket;
    // The broker keeps the question, so the answer holds it weakly.
    const std::weak_ptr<DocumentBroker> weakBroker = docBroker;
    docBroker->askFilePluginAboutJoin(
        clientSession,
        [weakBroker, clientSession, wopiFileInfo, ws, fd, weakSocket](FilePlugin::Access)
        {
            const std::shared_ptr<DocumentBroker> broker = weakBroker.lock();
            const std::shared_ptr<StreamSocket> joining = weakSocket.lock();
            if (!broker || !joining || !joining->isOpen())
                return;

            addSessionAndReport(broker, clientSession, std::move(*wopiFileInfo), ws, fd);
            joining->enableProcessInput(true);
            const std::weak_ptr<SocketPoll> weakPoll = broker->getPoll();
            if (const std::shared_ptr<SocketPoll> poll = weakPoll.lock())
                poll->wakeup();
        });
}
#endif // !MOBILEAPP

/// Adds clientSession to docBroker, after the file plugin allows its user to join when it must.
void addSession(const std::shared_ptr<DocumentBroker>& docBroker,
                const std::shared_ptr<ClientSession>& clientSession,
                const SharedFileInfo& wopiFileInfo, const std::shared_ptr<WebSocketHandler>& ws,
                const std::shared_ptr<StreamSocket>& streamSocket)
{
#if !MOBILEAPP
    if (docBroker->mustAskFilePluginAboutJoin())
    {
        addAfterFilePluginJoin(docBroker, clientSession, wopiFileInfo, ws, streamSocket);
        return;
    }
#endif // !MOBILEAPP

    addSessionAndReport(docBroker, clientSession, std::move(*wopiFileInfo), ws,
                        streamSocket->getFD());
}

#if !MOBILEAPP
/// Adds clientSession once its user has signed in through the file plugin, or once the plugin
/// says that the document needs no sign-in. The client's messages are set aside until then, but
/// for the answer of the sign-in. redirect is where the identity provider sends the sign-in
/// window back.
void addAfterFilePluginSignIn(const std::shared_ptr<DocumentBroker>& docBroker,
                              const std::shared_ptr<ClientSession>& clientSession,
                              const SharedFileInfo& wopiFileInfo,
                              const std::shared_ptr<WebSocketHandler>& ws,
                              const std::shared_ptr<StreamSocket>& streamSocket,
                              const std::string& redirect)
{
    clientSession->holdInput();
    const std::string userId = (*wopiFileInfo)->getUserId();
    const std::weak_ptr<StreamSocket> weakSocket = streamSocket;
    // The broker keeps the sign-in, so the answer holds it weakly.
    const std::weak_ptr<DocumentBroker> weakBroker = docBroker;
    docBroker->signInThroughFilePlugin(
        clientSession, userId, redirect, (*wopiFileInfo)->getPostMessageOrigin(),
        (*wopiFileInfo)->getFilename(),
        [weakBroker, clientSession, wopiFileInfo, ws, weakSocket](FilePlugin::Access access,
                                                                  bool documentEnds)
        {
            const std::shared_ptr<DocumentBroker> broker = weakBroker.lock();
            const std::shared_ptr<StreamSocket> socket = weakSocket.lock();
            if (!broker || !socket || !socket->isOpen())
                return;

            // The browser loads again after this, as for a document that unloads while it
            // loads, and its user signs in to the next one.
            if (documentEnds)
            {
                sendErrorAndShutdownWS(ws, "error: cmd=load kind=docunloading",
                                       WebSocketHandler::StatusCodes::UNEXPECTED_CONDITION);
                return;
            }

            if (access != FilePlugin::Access::Allowed)
            {
                sendErrorAndShutdownWS(ws, "error: cmd=internal kind=signinfailed",
                                       WebSocketHandler::StatusCodes::POLICY_VIOLATION);
                return;
            }

            addSession(broker, clientSession, wopiFileInfo, ws, socket);
        });
}
#endif // !MOBILEAPP
} // namespace

void RequestVettingStation::createClientSession(const std::shared_ptr<DocumentBroker>& docBroker,
                                                const std::string& docKey, const std::string& url,
                                                const Poco::URI& uriPublic)
{
    assert(docBroker && "Must have DocBroker");
    assert(_ws && "Must have WebSocket");

    if (docBroker->isUnloadingUnrecoverably())
    {
        LOG_INF("Cannot create client session to DocBroker ["
                << docKey << "] while it's unloading unrecoverably");
        sendErrorAndShutdown("error: cmd=load kind=docunloading",
                             WebSocketHandler::StatusCodes::UNEXPECTED_CONDITION);
        return;
    }

    std::unique_ptr<WopiStorage::WOPIFileInfo> realWopiFileInfo;
#if !MOBILEAPP
    assert((!_checkFileInfo || _checkFileInfo->wopiInfo()) &&
           "Must have WopiInfo when CheckFileInfo exists");
    realWopiFileInfo = _checkFileInfo ? _checkFileInfo->wopiFileInfo(uriPublic) : nullptr;
#endif // !MOBILEAPP

    // std::unique_ptr is not copyable, so cannot be captured in a std::function-wrapped lambda.
    SharedFileInfo wopiFileInfo =
        std::make_shared<std::unique_ptr<WopiStorage::WOPIFileInfo>>(std::move(realWopiFileInfo));

    std::weak_ptr<StreamSocket> socket = _socket;
    _socket.reset();

    const std::weak_ptr<SocketPoll> weakPoll = docBroker->getPoll();
    const std::shared_ptr<SocketPoll> docBrokerPoll = weakPoll.lock();
    assert(docBrokerPoll && "Must have DocBroker SocketPoll");

    LOG_TRC("Transfering DocBroker [" << docKey << "] from vetting station to own thread ["
                                      << docBrokerPoll->name() << ']');

    // Transfer the client socket to the DocumentBroker when we get back to the poll:
    std::shared_ptr<WebSocketHandler> ws = _ws;
    docBroker->setupTransfer(*_poll, socket,
        [wopiFileInfo = std::move(wopiFileInfo), ws = std::move(ws), id = _id,
         requestDetails = _requestDetails, docBroker, docKey, url, uriPublic,
         originalDocUrl = _originalDocUrl,
         selfLifecycle = shared_from_this()](const std::shared_ptr<Socket>& moveSocket)
        {
            try
            {
                LOG_DBG_S("Transfering docBroker [" << docBroker->getDocKey() << ']');

                auto streamSocket = std::static_pointer_cast<StreamSocket>(moveSocket);

                // Set WebSocketHandler's socket after its construction for shared_ptr goodness.
                // Note: this replaces ClientRequestDispatcher, which owns us.
                streamSocket->setHandler(ws);

                std::string logPrefix = '#' + std::to_string(moveSocket->getFD()) + ' ';

                const bool isReadOnly = Uri::hasReadonlyPermission(uriPublic.toString());

#if !MOBILEAPP
                // A browser that lost its connection presents its token. The session it left behind
                // takes this connection.
                const std::string reconnectToken = requestDetails.getParam("ReconnectToken");
                if (!reconnectToken.empty() &&
                    docBroker->unparkSession(reconnectToken, ws, uriPublic, isReadOnly,
                                             wopiFileInfo->get()))
                {
                    return;
                }
#endif // !MOBILEAPP

                std::shared_ptr<ClientSession> clientSession = docBroker->createNewClientSession(
                    ws, id, uriPublic, isReadOnly, requestDetails);
                if (!clientSession)
                {
                    // createNewClientSession() has sent the error to the client WebSocket.
                    LOG_ERR_S(logPrefix << "Failed to create Client Session [" << id
                                        << "] on docKey [" << docKey << ']');
                    return;
                }

                if (!originalDocUrl.empty())
                    clientSession->setOriginalDocUrl(originalDocUrl);

                LOG_DBG_S(logPrefix << "handler is " << clientSession->getName());

                LOG_DBG_S(logPrefix << "ClientSession [" << clientSession->getName() << "] for ["
                                    << docKey << "] acquired for [" << url << ']');

#if !MOBILEAPP
                if (*wopiFileInfo && FilePlugin::needsSignIn())
                {
                    addAfterFilePluginSignIn(
                        docBroker, clientSession, wopiFileInfo, ws, streamSocket,
                        ServerURL(requestDetails)
                            .getSubURLForEndpoint(std::string(FilePluginSignIn::CallbackPath)));
                    return;
                }
#endif // !MOBILEAPP

                addSession(docBroker, clientSession, wopiFileInfo, ws, streamSocket);
            }
            catch (const std::exception& exc)
            {
                LOG_ERR_S("Error while starting session on "
                          << docBroker->getDocKey() << " for socket #" << moveSocket->getFD()
                          << ". Terminating connection. Error: " << exc.what());
                sendErrorAndShutdownWS(ws, "error: cmd=storage kind=loadfailed",
                                       WebSocketHandler::StatusCodes::POLICY_VIOLATION);
            }
        });
}

void RequestVettingStation::sendErrorAndShutdown(const std::string_view msg,
                                                 WebSocketHandler::StatusCodes statusCode)
{
    sendErrorAndShutdownWS(_ws, msg, statusCode);
    // abandon responsibility for _socket now
    _socket.reset();
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
