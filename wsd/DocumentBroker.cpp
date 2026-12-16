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
 * Implementation of document broker and session management.
 * Classes: DocumentBroker, ConvertToBroker
 */

#include <config.h>

#include "DocumentBroker.hpp"

#include <common/Anonymizer.hpp>
#include <common/Authorization.hpp>
#include <common/Clipboard.hpp>
#include <common/CommandControl.hpp>
#include <common/Common.hpp>
#include <common/ConfigUtil.hpp>
#include <common/FileUtil.hpp>
#include <common/HexUtil.hpp>
#include <common/JailUtil.hpp>
#include <common/JsonUtil.hpp>
#include <common/LoadCommand.hpp>
#include <common/Log.hpp>
#include <common/Message.hpp>
#include <common/NumUtil.hpp>
#include <common/Protocol.hpp>
#include <common/SaveResult.hpp>
#include <common/ServerPrivateInfo.hpp>
#include <common/SettingsStorage.hpp>
#include <common/Thumbnail.hpp>
#include <common/TilePrioritizer.hpp>
#include <common/TraceEvent.hpp>
#include <common/Unit.hpp>
#include <common/Uri.hpp>
#include <common/Util.hpp>
#include <common/VersionStore.hpp>
#include <net/HttpRequest.hpp>
#include <net/HttpServer.hpp>
#include <net/HttpHelper.hpp>
#include <net/Socket.hpp>
#include <net/WebSocketHandler.hpp>
#include <wsd/COOLWSD.hpp>
#include <wsd/CacheUtil.hpp>
#include <wsd/ClientSession.hpp>
#include <wsd/ContentType.hpp>
#if !MOBILEAPP
#include <wsd/AdminModel.hpp>
#include <wsd/CollabBroker.hpp>
#include <wsd/PreviewSession.hpp>
#endif
#include <wsd/Exceptions.hpp>
#include <wsd/Extensions.hpp>
#include <wsd/FilePlugin.hpp>
#include <wsd/FilePluginSignIn.hpp>
#include <wsd/FileServer.hpp>
#include <wsd/HostUtil.hpp>
#include <wsd/PlatformDesktop.hpp>
#include <wsd/PresetsInstall.hpp>
#include <wsd/Process.hpp>
#include <wsd/ProxyProtocol.hpp>
#include <wsd/QuarantineUtil.hpp>
#include <wsd/RemoteDocumentBroker.hpp>
#if !MOBILEAPP
#include <wsd/SpecialBrokers.hpp>
#endif
#include <wsd/Storage.hpp>
#include <wsd/TileCache.hpp>
#include <wsd/Unzip.hpp>

#include <functional>

#include <Poco/DigestStream.h>
#include <Poco/DirectoryIterator.h>
#include <Poco/DOM/AutoPtr.h>
#include <Poco/DOM/DOMParser.h>
#include <Poco/DOM/DOMWriter.h>
#include <Poco/DOM/Document.h>
#include <Poco/DOM/Element.h>
#include <Poco/DOM/Node.h>
#include <Poco/Exception.h>
#include <Poco/File.h>
#include <Poco/Path.h>
#include <Poco/SHA1Engine.h>
#include <Poco/StreamCopier.h>
#include <Poco/URI.h>
#include <Poco/UTF8Encoding.h>
#include <Poco/XML/XMLWriter.h>

#include <algorithm>
#include <atomic>
#include <cassert>
#include <chrono>
#include <ctime>
#include <deque>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <sys/types.h>
#ifndef _WIN32
#include <sysexits.h>
#endif
#include <utility>

using namespace std::literals;
using namespace COOLProtocol;

using Poco::JSON::Object;

#if !MOBILEAPP
namespace
{
/// Counts one more failure on its save_errors_* line of getMetrics.
template <typename Failure> void countSaveError(Failure failure)
{
    Admin::instance().addSaveError(AdminModel::saveErrorName(failure));
}
} // namespace
#endif

void UrpHandler::handleIncomingMessage(SocketDisposition&)
{
    std::shared_ptr<StreamSocket> socket = _socket.lock();
    if (!socket)
    {
        LOG_ERR("Invalid socket while handling incoming client request");
        return;
    }

    Buffer& data = socket->getInBuffer();
    if (data.empty())
    {
        LOG_DBG("No data to process from the socket");
        return;
    }

    ChildProcess* child = _childProcess;
    std::shared_ptr<DocumentBroker> docBroker =
        child && child->getPid() > 0 ? child->getDocumentBroker() : nullptr;
    if (docBroker)
        docBroker->onUrpMessage(data.data(), data.size());

    // Remove consumed data.
    data.clear();
}

void ChildProcess::setDocumentBroker(const std::shared_ptr<DocumentBroker>& docBroker)
{
    assert(docBroker && "Invalid DocumentBroker instance.");
    _docBroker = docBroker;

    // The prisoner socket is added in 'takeSocket'

    // if URP is enabled, also add its socket to the poll
    if (_urpFromKitFD != -1 && _urpToKitFD != -1)
    {
        std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();

        std::shared_ptr<StreamSocket> urpFromKit = StreamSocket::create<StreamSocket>(
            std::string(), _urpFromKitFD, Socket::Type::Unix, /*isClient=*/false,
            HostType::Other, std::make_shared<UrpHandler>(this),
            StreamSocket::ReadType::NormalRead, now);
        docBroker->addSocketToPoll(urpFromKit);
        _urpFromKit = urpFromKit;

        std::shared_ptr<StreamSocket> urpToKit = StreamSocket::create<StreamSocket>(
            std::string(), _urpToKitFD, Socket::Type::Unix, /*isClient=*/false,
            HostType::Other, std::make_shared<UrpHandler>(this),
            StreamSocket::ReadType::NormalRead, now);
        docBroker->addSocketToPoll(urpToKit);
        _urpToKit = urpToKit;
    }

    if (UnitWSD::isUnitTesting())
    {
        UNITWSD_CALL(onDocBrokerAttachKitProcess(docBroker->getDocKey(), getPid()));
    }
}

void DocumentBroker::broadcastLastModificationTime(
    const std::shared_ptr<ClientSession>& session) const
{
    if (_storageManager.getLastModifiedServerTimeString().empty())
        // No time from the storage (e.g., SharePoint 2013 and 2016) -> don't send
        return;

    std::ostringstream stream;
    stream << "lastmodtime: " << _storageManager.getLastModifiedServerTimeString();
    const std::string message = stream.str();

    // While loading, the current session is not yet added to
    // the sessions container, so we need to send to it directly.
    if (session)
        session->sendTextFrame(message);
    broadcastMessage(message);
}

/// The Document Broker Poll - one of these in a thread per document
class DocumentBroker::DocumentBrokerPoll final : public TerminatingPoll
{
    /// The DocumentBroker owning us.
    DocumentBroker& _docBroker;

public:
    DocumentBrokerPoll(const std::string &threadName, DocumentBroker& docBroker) :
        TerminatingPoll(threadName),
        _docBroker(docBroker)
    {
    }

    void pollingThread() override
    {
        // Delegate to the docBroker.
        _docBroker.pollThread();

        // We are done; let's clean up. (Is it excessive to be impatient?)
        LOG_TRC("Waking up world after finishing DocBroker poll");
        SocketPoll::wakeupWorld();
    }
};

std::atomic<unsigned> DocumentBroker::DocBrokerId(1);

namespace
{
DocumentBroker::BrokerFactory GlobalBrokerFactory;

#if !MOBILEAPP
/// The address of the avatar in the WOPI UserExtraInfo of a user, or empty if it gives none.
std::string getAvatarOfUser(const std::string& userExtraInfo)
{
    Poco::JSON::Object::Ptr extra;
    if (userExtraInfo.empty() || !JsonUtil::parseJSON(userExtraInfo, extra) || !extra)
        return std::string();

    return extra->optValue<std::string>("avatar", std::string());
}
#endif

/// How long to wait before asking again, when a host is too busy to refresh a
/// lock we already hold. Used only when the host doesn't say in Retry-After.
constexpr std::chrono::seconds LockRetryDelay(30);

/// How many such failures to ride out before telling the user. The lease has a
/// refresh period's worth of life left, so a few unanswered attempts cost us
/// nothing; carrying on indefinitely would mean editing against a lock that has
/// quietly expired.
constexpr std::size_t MaxLockRetries = 3;

/// How long to wait for the WOPI Unlock we send while unloading. The default
/// connection timeout is sized for requests a user is waiting on; nobody is
/// waiting on this one, and the document cannot finish unloading until it
/// returns, so a host that has stopped answering must not hold up teardown.
constexpr std::chrono::seconds UnlockTimeoutWhileUnloading(3);

/// How long to keep trying to unlock while unloading. A lock we fail to release
/// stays held until the host expires its lease, which costs the next person to
/// open the document a read-only session, so this is worth a few seconds.
constexpr std::chrono::seconds UnlockRetryBudget(10);

/// How long to pause between those attempts.
constexpr std::chrono::microseconds UnlockRetryDelay(std::chrono::milliseconds(500));

#if !MOBILEAPP
std::string localEditorsMessage(std::set<std::string> const & names) {
    std::string message = "localeditors: [";
    bool first = true;
    for (auto const & name: names) {
        if (!first) {
            message += ',';
        }
        first = false;
        message += '"' + JsonUtil::escapeJSONValue(name) + '"';
    }
    return message + ']';
}
#endif
}

void DocumentBroker::setBrokerFactory(BrokerFactory factory)
{
    GlobalBrokerFactory = std::move(factory);
}

std::shared_ptr<DocumentBroker> DocumentBroker::create(ChildType type, const std::string& uri,
                                                       const Poco::URI& uriPublic,
                                                       const std::string& docKey,
                                                       const std::string& configId,
                                                       unsigned mobileAppDocId)
{
    if (GlobalBrokerFactory)
        return GlobalBrokerFactory(type, uri, uriPublic, docKey, configId, mobileAppDocId);

    return std::make_shared<DocumentBroker>(type, uri, uriPublic, docKey, configId, mobileAppDocId);
}

DocumentBroker::DocumentBroker(ChildType type, const std::string& uri, const Poco::URI& uriPublic,
                               const std::string& docKey, const std::string& configId,
                               unsigned mobileAppDocId)
    : _unitWsd(UnitWSD::isUnitTesting() ? &UnitWSD::get() : nullptr)
    , _uriOrig(uri)
    , _limitLifeSeconds(std::chrono::seconds::zero())
    , _uriPublic(uriPublic)
    , _saveManager((std::getenv("COOL_NO_AUTOSAVE") != nullptr)
                       ? std::chrono::seconds::zero()
                       : ConfigUtil::getConfigValue<std::chrono::seconds>(
                             "per_document.idlesave_duration_secs", 30),
                   (std::getenv("COOL_NO_AUTOSAVE") != nullptr)
                       ? std::chrono::seconds::zero()
                       : ConfigUtil::getConfigValue<std::chrono::seconds>(
                             "per_document.autosave_duration_secs", 300),
                   ConfigUtil::getConfigValue<std::chrono::milliseconds>(
                       "per_document.min_time_between_saves_ms", 500))
    , _storageManager(ConfigUtil::getConfigValue<std::chrono::milliseconds>(
          "per_document.min_time_between_uploads_ms", 5000))
    , _docKey(docKey)
    , _docId(HexUtil::encodeId(DocBrokerId++, 3))
    , _configId(configId)
    , _poll(
          std::make_shared<DocumentBrokerPoll>("doc" SHARED_DOC_THREADNAME_SUFFIX + _docId, *this))
    , _slideLayerCache(25)
    , _lockCtx(std::make_unique<LockContext>(docKey))
    , _createTime(std::chrono::steady_clock::now())
    , _loadDuration(0)
    , _wopiDownloadDuration(0)
    , _tileVersion(0)
    , _cursorPosX(0)
    , _cursorPosY(0)
    , _cursorWidth(0)
    , _cursorHeight(0)
    , _debugRenderedTileCount(0)
    , _mobileAppDocId(mobileAppDocId)
    , _detached(false)
    , _type(type)
    , _isModified(false)
    , _stop(false)
    , _documentChangedInStorage(false)
    , _documentChangedInStorageByCollab(false)
    , _forceUploadAfterSave(false)
    , _forceUploadOfSavedFile(false)
    , _savesWaitingInKit(0)
    , _lastUploadDefinitelyFailed(false)
    , _lastResortUpload(false)
    , _lastResortUploadFailed(false)
    , _uploadWaiting(false)
    , _uploadWaitingForced(false)
    , _isViewFileExtension(false)
    , _isViewSettingsUpdated(false)
    , _alwaysSaveOnExit(ConfigUtil::getConfigValue<bool>("per_document.always_save_on_exit", false))
    , _backgroundAutoSave(
          ConfigUtil::getConfigValue<bool>("per_document.background_autosave", true))
    , _backgroundManualSave(
          ConfigUtil::getConfigValue<bool>("per_document.background_manualsave", true))
    , _anySaveEverFailed(false)
{
    assert(!_docKey.empty());
    assert(!COOLWSD::ChildRoot.empty());

    if (!Util::isMobileApp())
        assert(_mobileAppDocId == 0 && "Unexpected to have mobileAppDocId in the non-mobile build");
#if DOCS_SHARE_PROCESS
    assert(_mobileAppDocId > 0 && "Unexpected to have no mobileAppDocId in a mobile app");
#endif

    LOG_INF("DocumentBroker [" << Anonymizer::anonymizeUrl(_uriPublic.toString())
                               << "] created with docKey [" << _docKey
                               << "], always_save_on_exit: " << _alwaysSaveOnExit);

    UNITWSD_CALL_INSTANCE(_unitWsd, DocBrokerCreate(_docKey));
}

pid_t DocumentBroker::getPid() const { return _childProcess ? _childProcess->getPid() : 0; }

void DocumentBroker::setupPriorities()
{
    if (Util::isMobileApp())
        return;
    if (_type == ChildType::Batch)
    {
        const int prio = ConfigUtil::getConfigValue<int>("per_document.batch_priority", 5);
        ProcUtil::setProcessAndThreadPriorities(_childProcess->getPid(), prio);
    }
}

void DocumentBroker::setupTransfer(SocketDisposition &disposition,
                                   SocketDisposition::MoveFunction transferFn)
{
    disposition.setTransfer(*_poll, std::move(transferFn));
}

void DocumentBroker::setupTransfer(SocketPoll& from, const std::weak_ptr<StreamSocket>& socket,
                                   SocketDisposition::MoveFunction transferFn) const
{
    from.transferSocketTo(socket, getPoll(), std::move(transferFn), nullptr);
}

static std::chrono::seconds getLimitLoadSecs()
{
    // 0 = infinite.
    CONFIG_STATIC const auto value =
        ConfigUtil::getConfigValue<std::chrono::seconds>("per_document.limit_load_secs", 100, 0);
    if (value < std::chrono::seconds::zero())
    {
        return std::chrono::seconds(100);
    }

    return value;
}

void DocumentBroker::assertCorrectThread(LOG_CAPTURE_CALLER) const
{
    _poll->assertCorrectThread(LOG_PASS_PARENT_CALLER);
}

void DocumentBroker::invalidateTiles(const std::string& tiles, CanonicalViewId canonicalViewId)
{
    // Remove from cache.
    _tileCache->invalidateTiles(tiles, canonicalViewId);
    //Tiles invalidate also mean slidelayers are also invalid now
    // slides modified so need to rerender on request
    invalidateSlideLayerCache();
}

void DocumentBroker::clearCaches()
{
    if (_tileCache)
        _tileCache->clear();
    _slideLayerCache.erase_all();
}

// The inner heart of the DocumentBroker - our poll loop.
void DocumentBroker::pollThread()
{
    ASSERT_CORRECT_THREAD();

    std::chrono::steady_clock::time_point threadStart = std::chrono::steady_clock::now();

    // The error kind of what stopped this broker:
    // - docloadtimeout - for the load deadline,
    // - docexpired     - for the limit on its life
    // - docunloading   - which loading sessions get at the end for any other reason.
    std::string stopErrorKind = "docunloading";

    LOG_INF("Starting docBroker polling thread for docKey [" << _docKey << ']' << " and configId [" << _configId << ']');

    loadTimings().record("childRequested");

    // Request a kit process for this doc.
    do
    {
        static constexpr std::chrono::milliseconds timeoutMs(COMMAND_TIMEOUT_MS * 5);
        _childProcess = getNewChild_Blocks(_poll, _configId, _mobileAppDocId);
        if (_childProcess || (std::chrono::steady_clock::now() - threadStart) > timeoutMs)
            break;

        // Nominal time between retries, lest we busy-loop. getNewChild could also wait, so don't double that here.
        std::this_thread::sleep_for(std::chrono::milliseconds(CHILD_REBALANCE_INTERVAL_MS / 10));
    } while (!_stop && _poll->continuePolling() && !SigUtil::getShutdownRequestFlag());

    if (!_childProcess)
    {
        // Let the client know we can't serve now.
        LOG_ERR("Failed to get new child.");

        // FIXME: need to notify all clients and shut this down ...
        // FIXME: return something good down the websocket ...
#if 0
        const std::string msg = SERVICE_UNAVAILABLE_INTERNAL_ERROR;
        ws.sendMessage(msg);
        // abnormal close frame handshake
        ws.shutdown(WebSocketHandler::StatusCodes::ENDPOINT_GOING_AWAY);
#endif
        // A request that waits for this broker's outcome gets the failure as its answer when its
        // socket reaches this poll, and the flush runs the poll until that answer is sent.
        failWaitingRequest("no document engine process was free; try again shortly");

        stop("Failed to get new child.");
        flushSockets();

        // Stop to mark it done and cleanup.
        _poll->stop();

        // Async cleanup.
        COOLWSD::doHousekeeping();

        LOG_INF("Finished docBroker polling thread for docKey [" << _docKey << ']');
        return;
    }

    // We have a child process.
    _childProcess->setDocumentBroker(shared_from_this());
    loadTimings().record("childAssigned");
    LOG_INF("Doc [" << _docKey << "] attached to child [" << _childProcess->getPid() << ']');

    setupPriorities();

    CONFIG_STATIC const std::chrono::seconds IdleDocTimeoutSecs =
        ConfigUtil::getConfigValue<std::chrono::seconds>("per_document.idle_timeout_secs", 3600);
#if !MOBILEAPP
    if (IdleDocTimeoutSecs <= std::chrono::seconds(15))
    {
        LOG_WRN("The configured per_document.idle_timeout_secs ["
                << IdleDocTimeoutSecs << "] is too low, consider increasing it");
    }

    // Used to accumulate B/W deltas.
    uint64_t adminSent = 0;
    uint64_t adminRecv = 0;
    auto lastBWUpdateTime = std::chrono::steady_clock::now();
    auto lastClipboardHashUpdateTime = std::chrono::steady_clock::now();
    auto lastStaleRenderCheck = std::chrono::steady_clock::now();

    const std::chrono::seconds limit_load_secs =
#if ENABLE_DEBUG
        // paused waiting for a debugger to attach
        // ignore load time out
        std::getenv("PAUSEFORDEBUGGER") ? std::chrono::seconds::zero() :
#endif
                                        getLimitLoadSecs();

    auto loadDeadline = std::chrono::steady_clock::now() + limit_load_secs;
#endif

    const auto limStoreFailures =
        ConfigUtil::getConfigValue<int>("per_document.limit_store_failures", 5);

    // Stops the document when saving or uploading has failed limStoreFailures times in a row, and
    // returns true if it did.
    const auto stopOnStoreFailures = [this, limStoreFailures]()
    {
        if (limStoreFailures <= 0 ||
            (_saveManager.saveFailureCount() < NumUtil::makeUnsigned(limStoreFailures) &&
             _storageManager.uploadFailureCount() < NumUtil::makeUnsigned(limStoreFailures)))
        {
            return false;
        }

#if !MOBILEAPP
        LOG_ERR("Failed to store the document and reached maximum retry count of "
                << limStoreFailures << " Save failures: " << _saveManager.saveFailureCount()
                << ", Upload failures: " << _storageManager.uploadFailureCount() << ". Giving up"
                << (_storage && _quarantine && Quarantine::isEnabled()
                        ? ". The document should be recoverable from the quarantine. "
                        : ", but Quarantine is disabled. "));
        countSaveError(AdminModel::SaveError::GIVE_UP);
#else
        LOG_ERR("Failed to store the document and reached maximum retry count of "
                << limStoreFailures << " Save failures: " << _saveManager.saveFailureCount()
                << ", Upload failures: " << _storageManager.uploadFailureCount());
#endif // !MOBILEAPP
        stop("storefailed");
        return true;
    };

    bool waitingForMigrationMsg = false;
    std::chrono::time_point<std::chrono::steady_clock> migrationMsgStartTime;
    CONFIG_STATIC const std::chrono::microseconds migrationMsgTimeout =
        ConfigUtil::getConfigValue<std::chrono::seconds>(
            "indirection_endpoint.migration_timeout_secs", 180);

    const auto defaultPollTimeout = std::min<std::chrono::microseconds>(
        _lockCtx->refreshPeriod(), SocketPoll::DefaultPollTimeoutMicroS);

    const int parkTimeoutSecs =
        ConfigUtil::getConfigValue<int>("net.session_park_timeout_secs", 5);

    // Main polling loop goodness.
    while (!_stop && _poll->continuePolling() && !SigUtil::getTerminationFlag())
    {
        // Poll more frequently while unloading to cleanup sooner.
        auto pollTimeout =
            isUnloading() ? SocketPoll::DefaultPollTimeoutMicroS / 16 : defaultPollTimeout;

        // Don't sleep through a grace we are waiting out; without this the poll
        // could sit here for its full timeout and turn a short wait into a long
        // one. Nothing else wakes us, as the upload we are reconciling is over.
        const auto capPollTimeout = [&pollTimeout](std::chrono::steady_clock::time_point until)
        {
            if (until == std::chrono::steady_clock::time_point())
                return;

            if (const auto remaining = until - std::chrono::steady_clock::now();
                remaining > std::chrono::steady_clock::duration::zero())
            {
                pollTimeout = std::min<std::chrono::microseconds>(
                    pollTimeout,
                    std::chrono::duration_cast<std::chrono::microseconds>(remaining));
            }
        };

        capPollTimeout(_checkFileInfoNotBefore);
#if !MOBILEAPP
        capPollTimeout(nextAccessCheck());
        capPollTimeout(_userConfigUploadDue);
        capPollTimeout(_localEditorsExpiry);

        // The load deadline and the conversion time limit have to wake the poll too,
        // since a Kit that is stuck sends nothing that would.
        if (!isLoaded() && limit_load_secs > std::chrono::seconds::zero())
            capPollTimeout(loadDeadline);
        if (_limitLifeSeconds > std::chrono::seconds::zero())
            capPollTimeout(threadStart + _limitLifeSeconds);
#endif
        if (_lockCtx)
            capPollTimeout(_lockCtx->nextRefresh());

#if !MOBILEAPP
        // A preview session's expiry and request deadlines have to wake the poll too, since
        // nothing else does while the document is idle.
        for (const auto& it : _previewSessions)
            capPollTimeout(it.second->nextDeadline());
        for (const auto& it : _signInWaits)
            capPollTimeout(it.second.deadline);
#endif

        // A parked session's deadline has to wake the poll too, since its browser is away and
        // nothing else does. A deadline already passed polls once without sleeping.
        for (const auto& it : _sessions)
        {
            if (!it.second->isParked())
                continue;
            const auto remaining = it.second->parkedSince() +
                                   std::chrono::seconds(parkTimeoutSecs) -
                                   std::chrono::steady_clock::now();
            pollTimeout = std::min<std::chrono::microseconds>(
                pollTimeout, std::chrono::duration_cast<std::chrono::microseconds>(std::max(
                                 remaining, std::chrono::steady_clock::duration::zero())));
        }

        _poll->poll(pollTimeout);

#if !MOBILEAPP
        // A preview view has no socket to write its frames to, so they are handed over here.
        for (const auto& it : _previewSessions)
            it.second->pumpView();
        sweepPreviewSessions(std::chrono::steady_clock::now());
#endif

        // Consolidate updates across multiple processed events.
        processBatchUpdates();

#if !MOBILEAPP
        if (_labelGenerationInSave < _labelGeneration)
            saveForSecurityLabel();

        if (!_accessChecks.empty())
            processAccessChecks(std::chrono::steady_clock::now());
#endif

        if (_stop)
        {
            LOG_DBG("Doc [" << _docKey << "] is flagged to stop after returning from poll.");
            break;
        }

        if (UNITWSD_CALL_INSTANCE(_unitWsd, isFinished()))
        {
            stop("UnitTestFinished");
            break;
        }

        const auto now = std::chrono::steady_clock::now();

#if !MOBILEAPP
        if (_userConfigUploadDue != std::chrono::steady_clock::time_point() &&
            now >= _userConfigUploadDue)
            flushUserConfigUpload();

        if (_localEditorsExpiry != std::chrono::steady_clock::time_point()
            && now >= _localEditorsExpiry)
        {
            sendLocalEditors(findLocalEditors(_docKey));
        }

        // A parked session that nobody claimed goes the way a closed one does. This runs before the
        // branches that skip to the next pass, as a passed deadline keeps the poll from sleeping.
        for (const auto& it : _sessions)
        {
            const std::shared_ptr<ClientSession>& session = it.second;
            if (session->isParked() &&
                now - session->parkedSince() >= std::chrono::seconds(parkTimeoutSecs))
            {
                LOG_INF("Session [" << session->getId() << "] stayed parked for over "
                                    << parkTimeoutSecs << " seconds, removing it");
                // The session is leaving, so it is marked the way a closed connection is.
                session->closeFrame();
                removeSession(session);
                break; // _sessions may have changed under the iterator.
            }
        }
#endif

#if !MOBILEAPP || defined(QTAPP) || defined(MACOS) || defined(_WIN32)
        // a tile's data is ~8k, a 4k screen is ~256 256x256 tiles -
        // so double that - 4Mb per view.
        if (_tileCache)
            _tileCache->setMaxCacheSize(8 * 1024 * 256 * 2 * _sessions.size());
#endif
#if !MOBILEAPP
        // The stale-render sweep runs every COMMAND_TIMEOUT_MS. It always drops
        // entries whose subscribers are gone; re-issuing the remaining stale
        // tiles to the kit is compiled in only when ENABLE_STALE_TILE_REISSUE is
        // on, so the returned list is empty by default.
        if (_tileCache &&
            (now - lastStaleRenderCheck) >= std::chrono::milliseconds(COMMAND_TIMEOUT_MS))
        {
            lastStaleRenderCheck = now;
            auto stale = _tileCache->takeStaleRendersForReissue(now);
            // stale spans the whole render map, which is keyed including
            // canonicalViewId, so it can mix tiles from several views. Bucket
            // by tilecombine params before sending.
            for (const auto& combine : TileCombined::createGroups(stale))
                sendTileCombine(combine);
        }

        if (isInteractive())
        {
            // It is possible to dismiss the interactive dialog,
            // exit the Kit process, or even crash. We would deadlock.
            if (isUnloading())
            {
                // We expect to have either isMarkedToDestroy() or
                // isCloseRequested() in that case.
                stop("abortedinteractive");
            }

            // Extend the deadline while we are interactiving with the user.
            loadDeadline = now + limit_load_secs;
            continue;
        }

#if !MOBILEAPP
        expireFilePluginSignIns(now);
        // The load starts once a user has signed in.
        if (!_signInWaits.empty() && _sessions.empty())
            loadDeadline = now + limit_load_secs;
#endif // !MOBILEAPP

        if (!isLoaded() && (limit_load_secs > std::chrono::seconds::zero()) && (now > loadDeadline))
        {
            LOG_ERR("Doc [" << _docKey << "] is taking too long to load. Will kill process ["
                    << _childProcess->getPid() << "]. per_document.limit_load_secs set to "
                    << limit_load_secs << " secs.");
            broadcastMessage("error: cmd=load kind=docloadtimeout");
            stopErrorKind = "docloadtimeout";

            // Brutal but effective.
            if (_childProcess)
                _childProcess->terminate();

            stop("Doc lifetime expired");
            continue;
        }

        // Check if we had a sunset time and expired.
        if (_limitLifeSeconds > std::chrono::seconds::zero() &&
            (now - threadStart) > _limitLifeSeconds)
        {
            LOG_WRN("Doc [" << _docKey << "] is taking too long to convert. Will kill process ["
                            << _childProcess->getPid()
                            << "]. per_document.limit_convert_secs set to "
                            << _limitLifeSeconds.count() << " secs.");
            broadcastMessage("error: cmd=load kind=docexpired");
            stopErrorKind = "docexpired";

            // Brutal but effective.
            if (_childProcess)
                _childProcess->terminate();

            stop("Convert-to timed out");
            continue;
        }

        if ((now - lastBWUpdateTime) >= std::chrono::milliseconds(COMMAND_TIMEOUT_MS))
        {
            lastBWUpdateTime = now;
            uint64_t sent = 0, recv = 0;
            getIOStats(sent, recv);

            uint64_t deltaSent = 0, deltaRecv = 0;

            // connection drop transiently reduces this.
            if (sent > adminSent)
            {
                deltaSent = sent - adminSent;
                adminSent = sent;
            }
            if (recv > adminRecv)
            {
                deltaRecv = recv - adminRecv;
                adminRecv = recv;
            }
            LOG_TRC("Doc [" << _docKey << "] added stats sent: +" << deltaSent << ", recv: +" << deltaRecv << " bytes to totals.");

            // send change since last notification.
            Admin::instance().addBytes(getDocKey(), deltaSent, deltaRecv);
        }

        if (_storage && !_lockStateUpdateRequest && _lockCtx->needsRefresh(now))
        {
            refreshLock();
        }
#endif

        LOG_TRC("Poll: current activity: " << DocumentState::name(_docState.activity()));
        switch (_docState.activity())
        {
            case DocumentState::Activity::None:
            {
#if !MOBILEAPP
                if (_checkFileInfo)
                {
                    // We are done. Safe to reset.
                    LOG_TRC("Resetting checkFileInfo instance");
                    _checkFileInfo.reset();
                }
#endif

                if (_uploadRequest && _uploadRequest->isComplete())
                {
                    // We are done. Safe to reset.
                    LOG_TRC("Resetting uploadRequest instance");
                    _uploadRequest.reset();
                }

                // Check if any session's token refresh wait has timed out.
                for (const auto& it : _sessions)
                {
                    const auto& session = it.second;
#if !MOBILEAPP || defined(QTAPP) || defined(MACOSAPP) || defined(_WIN32)
                    session->checkAIRequestTimeout(now);
#endif
                    if (session->isTokenRefreshTimedOut(now))
                    {
                        LOG_WRN("Token refresh timed out for session ["
                                << session->getId() << "] on docKey [" << _docKey << ']');
                        session->sendTextFrameAndLogError(
                            "error: cmd=storage kind=saveunauthorized");
                        session->invalidateAuthorizationToken();
                        broadcastSaveResult(false, "Invalid or expired access token");
                        break; // Only one refresh at a time.
                    }
                }

                // Check if there are queued activities.
                if (!_renameFilename.empty() && !_renameSessionId.empty())
                {
                    startRenameFileCommand();
                    // Nothing more to do until the save is complete.
                    continue;
                }

                // Remove idle documents after the configured time.
                if (!Util::isMobileApp() && isLoaded() && getIdleTime() >= IdleDocTimeoutSecs)
                {
                    // Unloading an idle document is closing it, so the same limit on failed saves
                    // and uploads applies, even while views are still connected.
                    if (!stopOnStoreFailures())
                        autoSaveAndStop("idle");
                }
                // A detached document has dropped its views on purpose, so an empty
                // session list is the expected state and the document stays loaded. Its
                // unsaved changes stay in memory until a view comes back, because a save
                // needs a session to go through. A document that never finished loading
                // is ended as usual, detached or not.
                else if (_sessions.empty() && !(isDetached() && isLoaded()) &&
                         (isLoaded() || _docState.isMarkedToDestroy()))
                {
                    if (!isLoaded())
                    {
                        // Nothing to do; no sessions, not loaded, marked to destroy.
                        stop("dead");
                    }
                    else if (_saveManager.isSaving() || isAsyncUploading())
                    {
                        LOG_DBG("Don't terminate dead DocumentBroker: async saving in progress for "
                                "docKey ["
                                << getDocKey() << ']');
                        continue;
                    }

                    autoSaveAndStop("dead");
                }
                else if (COOLWSD::IndirectionServerEnabled && SigUtil::getShutdownRequestFlag() &&
                         !_migrateMsgReceived)
                {
                    if (!waitingForMigrationMsg)
                    {
                        migrationMsgStartTime = std::chrono::steady_clock::now();
                        waitingForMigrationMsg = true;
                        break;
                    }

                    const auto timeNow = std::chrono::steady_clock::now();
                    const auto elapsedMicroS =
                        std::chrono::duration_cast<std::chrono::microseconds>(
                            timeNow - migrationMsgStartTime);
                    if (elapsedMicroS > migrationMsgTimeout)
                    {
                        LOG_WRN("Timeout waiting for migration message for docKey[" << _docKey
                                                                                    << ']');
                        _migrateMsgReceived = true;
                        break;
                    }
                    LOG_DBG("Waiting for migration message to arrive before closing the document "
                            "for docKey["
                            << _docKey << ']');
                }
                else if (_docState.isUnloadRequested() || SigUtil::getShutdownRequestFlag() ||
                         _docState.isCloseRequested())
                {
                    if (stopOnStoreFailures())
                        continue;

                    const std::string reason =
                        SigUtil::getShutdownRequestFlag()
                            ? "recycling"
                            : (!_closeReason.empty() ? _closeReason : "unloading");
                    autoSaveAndStop(reason);
                }
                else if (!_stop && _saveManager.needAutoSaveCheck())
                {
                    LOG_TRC("Triggering an autosave by timer");
                    autoSave(/*force=*/false, /*dontSaveIfUnmodified=*/true);
                }
                else
                {
                    retryFailedUpload();
                }
            }
            break;

            case DocumentState::Activity::Save:
            case DocumentState::Activity::SaveAs:
            {
                if (_docState.isKitDisconnected())
                {
                    // We will never save. No need to wait for timeout.
                    LOG_DBG("Doc disconnected while saving. Ending save activity.");
                    _saveManager.setLastSaveResult(/*success=*/false, /*newVersion=*/false);
                    clearSavesWaitingInKit();
                    endActivity();
                }
                else
                if (_saveManager.hasSavingTimedOut())
                {
                    LOG_DBG("Saving timedout. Ending save activity.");
#if !MOBILEAPP
                    countSaveError(AdminModel::SaveError::TIMEOUT);
#endif
                    _saveManager.setLastSaveResult(/*success=*/false, /*newVersion=*/false);
                    clearSavesWaitingInKit();
                    endActivity();
                }
            }
            break;

            case DocumentState::Activity::SyncFileTimestamp:
            {
                // Last upload failed, redo CheckFileInfo to reset the modified time.
                assert(!isAsyncUploading() && "Unexpected async-upload in progress");

#if !MOBILEAPP
                if (now < _checkFileInfoNotBefore)
                {
                    // Waiting out the grace given to a host that may still be
                    // writing an upload we never got a response to.
                    LOG_TRC("Deferring CheckFileInfo for ["
                            << _docKey << "] for another "
                            << std::chrono::duration_cast<std::chrono::milliseconds>(
                                   _checkFileInfoNotBefore - now));
                }
                else if (!_checkFileInfo)
                {
                    const auto session = getFirstAuthorizedSession();
                    if (!session)
                    {
                        // No session to synchronize the timestamp with.
                        // Last resort; reset the timestamp and let it be.
                        // We can't upload without a valid token anyway.
                        LOG_WRN("No valid session to synchronize the timestamp with. Setting "
                                "timestamp as unsafe");
                        assert(_storage && "existed at uploadLocalFileToStorageAsync call");
                        _storage->setLastModifiedTimeUnSafe();
                        endActivity(); // End the SyncFileTimestamp activity.
                    }
                    else
                    {
                        checkFileInfo(session, HTTP_REDIRECTION_LIMIT);
                    }
                }
#endif
            }
            break;

            case DocumentState::Activity::Rename:
            {
                // A rename that has saved the document waits for its upload, so an upload that
                // failed is retried meanwhile.
                // TODO: Switching to offline waits for the upload in the same way, so it can also
                // stay stuck behind the throttle.
                if (!_saveManager.isSaving())
                    retryFailedUpload();
            }
            [[fallthrough]];

            // We have some activity ongoing.
            default:
            {
                static constexpr std::chrono::seconds postponeAutosaveDuration(30);
                LOG_TRC("Postponing autosave check by " << postponeAutosaveDuration);
                _saveManager.postponeAutosave(postponeAutosaveDuration);
            }
            break;
        }

#if !MOBILEAPP
        if ((now - lastClipboardHashUpdateTime) >= 2min)
        {
            for (const auto& it : _sessions)
            {
                if (it.second->staleWaitDisconnect(now))
                {
                    LOG_WRN("Unusual, Kit session " << it.second->getId()
                                                    << " failed its disconnect handshake, killing");
                    finalRemoveSession(it.second);
                    break; // it invalid.
                }
            }
        }

        if ((now - lastClipboardHashUpdateTime) >= 5min)
        {
            LOG_TRC("Rotating clipboard keys");
            for (const auto& it : _sessions)
            {
                it.second->rotateClipboardKey(true);
                it.second->rotateReconnectToken(true);
            }

            lastClipboardHashUpdateTime = now;
        }
#endif
    }

    LOG_INF("Finished polling doc ["
            << _docKey << "]. stop: " << _stop << ", continuePolling: " << _poll->continuePolling()
            << ", CloseReason: [" << _closeReason << ']'
            << ", ShutdownRequestFlag: " << SigUtil::getShutdownRequestFlag()
            << ", TerminationFlag: " << SigUtil::getTerminationFlag());

    // Check for data-loss.
    std::string reason;
#if !MOBILEAPP
    bool dataLoss = false;
#endif
    if (haveModifyActivityAfterSaveRequest() || !_saveManager.lastSaveSuccessful() ||
        !_storageManager.lastUploadSuccessful() || isStorageOutdated())
    {
        // If we are exiting because the owner discarded conflict changes, don't detect data loss.
        if (!(_docState.isCloseRequested() && _documentChangedInStorage))
        {
#if !MOBILEAPP
            dataLoss = true;
            using DataLoss = AdminModel::DataLoss;
            countSaveError(haveModifyActivityAfterSaveRequest()     ? DataLoss::UNSAVED_EDITS
                           : !_saveManager.lastSaveSuccessful()     ? DataLoss::SAVE_FAILED
                           : !_storageManager.lastUploadSuccessful() ? DataLoss::UPLOAD_FAILED
                                                                     : DataLoss::NOT_UPLOADED);
#endif
            if (haveModifyActivityAfterSaveRequest())
                reason = "have unsaved modifications";
            else
                reason = !_saveManager.lastSaveSuccessful() ? "flagged as modified"
                                                            : "not uploaded to storage";

            // The test may override (if it was expected).
            if (_unitWsd &&
                !UNITWSD_CALL_INSTANCE(_unitWsd, onDataLoss("Data-loss detected while exiting [" +
                                                            _docKey + "]: " + reason)))
                reason.clear();
        }
    }

    if (!reason.empty() || (UNITWSD_CALL_INSTANCE(_unitWsd, isFinished()) &&
                            UNITWSD_CALL_INSTANCE(_unitWsd, failed())))
    {
        std::ostringstream state(Util::makeDumpStateStream());
        state << "DocBroker [" << _docKey << "] stopped "
              << (reason.empty() ? "because of test failure" : ("although " + reason));
        if (!UnitWSD::isUnitTesting())
        {
            // When running unit-tests, we issue USR1.
            state << ": ";
            dumpState(state);
        }

        LOG_WRN(state.str());
    }

#if !MOBILEAPP
    // A batch request, such as a conversion, has a document of its own, which was quarantined
    // when it was opened. It is kept only when the request went wrong.
    const bool batchSucceeded =
        _type == ChildType::Batch && _batchSucceeded &&
        _docState.kitDisconnected() != DocumentState::KitDisconnected::Unexpected;

    // Quarantine as soon as the polling ends, before anything that takes time and before the kit
    // is asked to exit: once the kit is gone, the forkit removes its jail, and the files of the
    // document in it.
    if (batchSucceeded)
    {
        if (_quarantine)
            _quarantine->removeQuarantinedFiles();
    }
    else if (dataLoss || _docState.kitDisconnected() == DocumentState::KitDisconnected::Unexpected)
    {
        // Quarantine the last copy, if different.
        LOG_WRN((dataLoss ? "Data loss " : "Crash ")
                << "detected on [" << getDocKey() << ']'
                << (_storage && _quarantine && Quarantine::isEnabled()
                        ? ". Will quarantine the last version. "
                        : ", but Quarantine is disabled. ")
                << "Storage available: " << bool(_storage));
        if (_storage && _quarantine && Quarantine::isEnabled())
        {
            // Its versions are what is left to find out what went wrong. They are protected
            // first, so the last version, which is protected too, pushes out the versions that
            // are not protected before them.
            _quarantine->protectVersions();

            const std::string uploading = _storage->getRootFilePathUploading();
            if (FileUtil::Stat(uploading).exists())
            {
                LOG_WRN("Quarantining the .uploading file: " << uploading);
                _quarantine->quarantineFile(uploading);
            }
            else
            {
                const std::string upload = _storage->getRootFilePathToUpload();
                if (FileUtil::Stat(upload).exists())
                {
                    LOG_WRN("Quarantining the .upload file: " << upload);
                    _quarantine->quarantineFile(upload);
                }
                else
                {
                    // Fallback to quarantining the original document.
                    LOG_WRN("Quarantining the original document file: " << _filename);
                    _quarantine->quarantineFile(_storage->getRootFilePath(), /*copy=*/true);
                }
            }
        }
    }

    if (_quarantine && !batchSucceeded)
        _quarantine->markClosed();
#endif

#if !MOBILEAPP
    // The user's settings saved since the last session left would be lost with
    // the document otherwise.
    flushUserConfigUpload();
    abandonPreviewSessions();
#endif

#if (defined(ENABLE_PYTHON_COMPUTE) && ENABLE_PYTHON_COMPUTE) && !MOBILEAPP
    // Teardown starts: cancel =PY() POSTs so their sockets do not outlive the document.
    shutdownPythonCompute();
#endif

    if (_childProcess && _sessions.empty())
    {
        LOG_INF("Requesting termination of child [" << getPid() << "] for doc [" << _docKey
                                                    << "] as there are no sessions");
        _childProcess->requestTermination();
    }

    if (_lockCtx && _lockCtx->supportsLocks() && _lockCtx->isLocked())
    {
        LOG_DBG("Document [" << _docKey << "] is locked and needs unlocking before unloading");
        const std::shared_ptr<ClientSession> session = getWriteableSession();
        if (!session)
        {
            LOG_ERR("No write-able session to unlock with");
            _lockCtx->bumpTimer();
        }
        else if (!session->getAuthorization().isValid())
        {
            LOG_ERR("No write-able session with valid authorization to unlock with");
            _lockCtx->bumpTimer();
        }
        else
        {
            const std::string unlockSessionId = session->getId();
            LOG_INF("Unlocking " << _lockCtx->lockToken() << " with session [" << unlockSessionId
                                 << ']');
            const auto deadline = std::chrono::steady_clock::now() + UnlockRetryBudget;
            for (;;)
            {
                // Re-read it: waiting below drives our poll, which can dispose
                // the session we started with and take it out of _sessions.
                const std::shared_ptr<ClientSession> unlocker = getWriteableSession();
                if (!unlocker || !unlocker->getAuthorization().isValid())
                {
                    LOG_ERR("No session left to unlock docKey [" << _docKey << "] with. The lock "
                            << _lockCtx->lockToken() << " stays held until the host expires it");
                    break;
                }

                std::string error;
                auto status = StorageBase::LockUpdateResult::Status::FAILED;
                // We are past the polling loop, so this is the only thing driving
                // the broker's sockets: wait on them rather than leaving them
                // unattended.
                if (updateStorageLockState(*unlocker, StorageBase::LockState::UNLOCK, error,
                                           UnlockTimeoutWhileUnloading, _poll.get(), &status))
                    break;

                // Polling above may have unlocked it for us by way of the last
                // editable session disconnecting.
                if (!_lockCtx->isLocked())
                    break;

                // Leave room for the attempt itself, or the budget overruns by
                // as long as one takes.
                const bool retry =
                    status == StorageBase::LockUpdateResult::Status::TRANSIENT &&
                    std::chrono::steady_clock::now() + UnlockTimeoutWhileUnloading +
                            UnlockRetryDelay <
                        deadline;
                if (!retry)
                {
                    LOG_ERR("Failed to unlock docKey ["
                            << _docKey << "] with session [" << unlocker->getId()
                            << "]: " << error << ". The lock " << _lockCtx->lockToken()
                            << " stays held until the host expires it");
                    break;
                }

                LOG_INF("Failed to unlock docKey [" << _docKey << "] with session ["
                                                    << unlocker->getId() << "]: " << error
                                                    << ". Trying again");

                // Pause on our own poll, so the sockets keep moving meanwhile.
                // poll() returns on the first event rather than at the end of
                // its timeout, so keep going until the pause is spent: without
                // this the attempts run back to back and we hammer a host that
                // has just told us it is struggling.
                // Whatever the host asked for in Retry-After is ignored here:
                // the budget is what we can afford to hold the document open.
                const auto pauseUntil = std::chrono::steady_clock::now() + UnlockRetryDelay;
                for (auto now = std::chrono::steady_clock::now(); now < pauseUntil;
                     now = std::chrono::steady_clock::now())
                {
                    _poll->poll(std::chrono::duration_cast<std::chrono::microseconds>(pauseUntil -
                                                                                      now));
                }
            }
        }
    }

    failLoadingSessions(/*remove=*/false);
#if !MOBILEAPP
    failFilePluginSignIns();
#endif // !MOBILEAPP

    // The polling thread is ending and the sessions go with it, so a request that installed a
    // responder and has not been answered is answered here. This runs on this broker's own poll
    // thread, and before the flush below, so the answer still reaches the client socket that was
    // moved into this poll.
    //
    // A conversion request that has no answer yet gets a failure here for the same reason.
    for (const auto& sessionIt : _sessions)
    {
        sessionIt.second->failPendingResponder(
            "the document engine stopped before the result was ready");
        sessionIt.second->failConversion(stopErrorKind);
    }

    // Flush socket data first, if any.
    flushSockets();

    // Terminate properly while we can.
    LOG_DBG("Terminating child with reason: [" << _closeReason << ']');
    terminateChild(_closeReason);

#if (defined(ENABLE_PYTHON_COMPUTE) && ENABLE_PYTHON_COMPUTE) && !MOBILEAPP
    // The unlock and flush loops above still polled: cancel anything they let in.
    shutdownPythonCompute();
#endif

    // Stop to mark it done and cleanup.
    _poll->stop();

#if !MOBILEAPP
    // Async cleanup.
    COOLWSD::doHousekeeping();
#endif

    clearCaches();

    LOG_INF("Finished docBroker polling thread for docKey [" << _docKey << ']');
}

bool DocumentBroker::isAlive() const
{
    if (!_stop || _poll->isAlive())
        return true; // Polling thread not started or still running.

    // Shouldn't have live child process outside of the polling thread.
    return _childProcess && _childProcess->isAlive();
}

void DocumentBroker::timeoutNotLoaded(std::chrono::steady_clock::time_point now)
{
    // Broker may be pre-created for a client that never connects.
    std::chrono::seconds limitLoadSecs = getLimitLoadSecs();
    if (limitLoadSecs == std::chrono::seconds::zero())
        limitLoadSecs = std::chrono::seconds(100);

    if (!_stop && !_poll->isAlive() && !isLoaded() && now - _createTime > limitLoadSecs)
        stop("neverloaded");
}

DocumentBroker::~DocumentBroker()
{
    ASSERT_CORRECT_THREAD();

    LOG_INF("~DocumentBroker [" << _docKey << "] destroyed with " << _sessions.size()
                                << " sessions left");

#if !MOBILEAPP
    _remoteLinks.unsubscribeAll(*this);
#endif

    // Do this early - to avoid operating on _childProcess from two threads.
    _poll->joinThread();

    for (const auto& [id, session] : _sessions)
    {
        if (session->isLive())
        {
            LOG_WRN("Destroying DocumentBroker ["
                    << _docKey << "] while having " << _sessions.size()
                    << " unremoved sessions, at least one is still live");
            break;
        }

        if (session.use_count() > 1)
        {
            LOG_WRN("Destroying DocumentBroker [" << _docKey << "] while having session [" << id
                                                  << "] with " << session.use_count()
                                                  << " references");
        }
    }

    _sessions.clear();

    // Need to first make sure the child exited, socket closed,
    // and thread finished before we are destroyed.
    _childProcess.reset();

#if !MOBILEAPP
    // Remove from the admin last, to avoid racing the next test.
    Admin::instance().rmDoc(_docKey);
#endif

    UNITWSD_CALL_INSTANCE(_unitWsd, DocBrokerDestroy(_docKey));
}

void DocumentBroker::joinThread()
{
    _poll->joinThread();
}

void DocumentBroker::flushSockets()
{
    ASSERT_CORRECT_THREAD();

    if (!_poll->getSocketCount() && !hasWaitingRequestSocket())
        return;

    static constexpr std::chrono::microseconds flushTimeoutMicroS(std::chrono::seconds(2));
    LOG_INF("Flushing " << _poll->getSocketCount() << " sockets for doc [" << _docKey
                        << "] for " << flushTimeoutMicroS);

    // With no session left, the kit has been asked to exit already.
    bool exitRequested = _sessions.empty();

    const auto flushStartTime = std::chrono::steady_clock::now();
    while (_poll->getSocketCount() || hasWaitingRequestSocket())
    {
        const auto now = std::chrono::steady_clock::now();
        const auto elapsedMicroS =
            std::chrono::duration_cast<std::chrono::microseconds>(now - flushStartTime);
        if (elapsedMicroS > flushTimeoutMicroS)
            break;

        const std::chrono::microseconds timeoutMicroS =
            std::min(flushTimeoutMicroS - elapsedMicroS, flushTimeoutMicroS/10);
        if (_poll->poll(timeoutMicroS) == 0 && UnitWSD::isUnitTesting())
        {
            // Polling timed out, no more data to flush.
            break;
        }

        processBatchUpdates();

        // A session that was still disconnecting finishes its handshake with the kit here. Once
        // the last one is gone the kit is asked to exit, so its connection closes and the flush
        // ends without running into the timeout.
        if (!exitRequested && _childProcess && _sessions.empty())
        {
            exitRequested = true;
            _childProcess->requestTermination();
        }
    }

    LOG_INF("Finished flushing socket for doc [" << _docKey << ']');
}

void DocumentBroker::stop(const std::string_view reason)
{
    if (_closeReason.empty() || _closeReason == reason)
    {
        LOG_DBG("Stopping DocumentBroker for docKey [" << _docKey << "] with reason: " << reason);
        _closeReason = reason; // used later in the polling loop
    }
    else
    {
        LOG_DBG("Stopping DocumentBroker for docKey ["
                << _docKey << "] with existing close reason: " << _closeReason
                << " (ignoring requested reason: " << reason << ')');
    }

    _stop = true;
    _poll->wakeup();
}

bool DocumentBroker::download(
    const std::shared_ptr<ClientSession>& session, const std::string& jailId,
    const Poco::URI& uriPublic,
    const AdditionalFilePocoUris& additionalFileUrisPublic,
    [[maybe_unused]] std::unique_ptr<WopiStorage::WOPIFileInfo> wopiFileInfo)
{
    ASSERT_CORRECT_THREAD();

    const std::string sessionId = session ? session->getId() : "000";
    LOG_INF("Loading [" << _docKey << "] for session [" << sessionId << "] in jail [" << jailId
                        << "] from URI [" << Anonymizer::anonymizeUrl(uriPublic.toString())
                        << ']');

    {
        bool result = false;
        if (UNITWSD_CALL_INSTANCE(_unitWsd, filterLoad(sessionId, jailId, result)))
            return result;
    }

    if (_docState.isMarkedToDestroy())
    {
        // Tearing down.
        LOG_WRN("Will not load document marked to destroy. DocKey: [" << _docKey << ']');
        return false;
    }

    _jailId = jailId;

    // The URL is the publicly visible one, not visible in the chroot jail.
    // We need to map it to a jailed path and copy the file there.

    // /tmp/user/docs/<dirName>, root under getJailRoot()
    const Poco::Path jailPath(JAILED_DOCUMENT_ROOT, Util::rng::getFilename(16));
    const std::string jailRoot = getJailRoot();

    LOG_INF("JailPath for docKey [" << _docKey << "]: [" << jailPath.toString() << "], jailRoot: ["
                                    << jailRoot << ']');

    bool firstInstance = false;
    if (_storage == nullptr)
    {
        _docState.setStatus(DocumentState::Status::Downloading);

        UNITWSD_CALL_INSTANCE(_unitWsd, onPerfDocumentLoading());

        // Pass the public URI to storage as it needs to load using the token
        // and other storage-specific data provided in the URI.
        LOG_DBG("Creating new storage instance for URI ["
                << Anonymizer::anonymizeUrl(uriPublic.toString()) << ']');

        try
        {
            _storage = StorageBase::create(uriPublic, jailRoot, jailPath.toString(),
                                           /*takeOwnership=*/isConvertTo(),
                                           additionalFileUrisPublic);
        }
        catch (...)
        {
            if (session)
                session->sendTextFrame("loadstorage: failed");
            throw;
        }

        if (_storage == nullptr)
        {
            // We should get an exception, not null.
            LOG_ERR("Failed to create Storage instance for [" << _docKey << "] in "
                                                              << jailPath.toString());
            return false;
        }
        firstInstance = true;
    }

    LOG_ASSERT(_storage);

    // Call the storage specific fileinfo functions
    std::string templateSource;

#if !MOBILEAPP
    std::string userSettingsUri;

    std::chrono::milliseconds checkFileInfoCallDurationMs = std::chrono::milliseconds::zero();
    WopiStorage* wopiStorage = dynamic_cast<WopiStorage*>(_storage.get());
    if (wopiStorage != nullptr)
    {
        LOG_DBG("CheckFileInfo for docKey [" << _docKey << "] "
                                             << (wopiFileInfo ? "already exists" : "is missing"));
        if (!wopiFileInfo)
        {
            std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();

            if (!session)
                LOG_ERR("No session for CheckFileInfo");
            else
            {
                auto poller = std::make_shared<TerminatingPoll>("CFISynReqPoll");
                poller->runOnClientThread();
                auto checkFileInfo = std::make_shared<CheckFileInfo>(poller, session->getPublicUri(), [](CheckFileInfo&) {});
                checkFileInfo->checkFileInfoSync(HTTP_REDIRECTION_LIMIT);
                wopiFileInfo = checkFileInfo->wopiFileInfo(session->getPublicUri());
            }
            if (!wopiFileInfo)
            {
                throw std::runtime_error(
                    "CheckFileInfo failed or timed out while adding session #" + sessionId);
            }

            checkFileInfoCallDurationMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - start);
        }

        if (session && FilePlugin::isEnabled() && _storage->isDownloaded())
        {
            const std::optional<FilePlugin::Access> answer = session->getFilePluginJoinAnswer();
            if (answer == FilePlugin::Access::Failed)
                throw FilePluginException("The file plugin could not answer whether session [" +
                                          sessionId + "] may join");
            else if (answer != FilePlugin::Access::Allowed &&
                     answer != FilePlugin::Access::ReadOnly)
            {
                // Refused, or a user who came another way and was not asked about.
                LOG_WRN("Refusing session [" << sessionId << "] to join [" << _docKey
                                             << "]: the file plugin did not allow the user");
                throw AccessDeniedException("The file plugin did not allow the user to join");
            }
        }

        wopiStorage->handleWOPIFileInfo(*wopiFileInfo, *_lockCtx);
        _isViewFileExtension =
            !_isHybridPDF && COOLWSD::IsViewFileExtension(wopiStorage->getFileExtension());

        if (session)
        {
            userSettingsUri = wopiFileInfo->getUserSettingsUri();
            templateSource =
                updateSessionWithWopiInfo(session, wopiStorage, std::move(wopiFileInfo));
        }
    }
    else
#endif
    {
        // Could be a conversion request.
        LocalStorage* localStorage = dynamic_cast<LocalStorage*>(_storage.get());
        if (localStorage != nullptr)
        {
            std::unique_ptr<LocalStorage::LocalFileInfo> localfileinfo =
                localStorage->getLocalFileInfo();

            _isViewFileExtension =
                !_isHybridPDF && COOLWSD::IsViewFileExtension(localStorage->getFileExtension());
            if (session)
            {
                // A view that joins a document already loaded as a hybrid PDF learns that before
                // its permission.
                if (_isHybridPDF)
                    session->sendTextFrame("hybridpdf:");

                if (_isViewFileExtension)
                {
                    LOG_DBG("Setting session [" << sessionId << "] as readonly");
                    if (!session->isReadOnly() && localfileinfo->getUserCanWrite())
                        session->setReadOnlyForViewFile(true);
                    session->setReadOnly(true);
                    LOG_DBG("Allow session [" << sessionId
                                              << "] to change comments on document with extension ["
                                              << localStorage->getFileExtension() << ']');
                    session->setAllowChangeComments(true);

                    // A view that joins a PDF that a save cannot write back is only a viewer.
                    if (_isViewOnlyPDF)
                        session->setWritable(false);

                    // Related to fix for issue #5887: only send a read-only
                    // message for "view file extension" document types
                    session->sendFileMode(session->isReadOnly(), session->isAllowChangeComments(), session->isAllowManageRedlines());
                }
                else if (Util::isMobileApp())
                {
                    if (localfileinfo->getUserCanWrite())
                    {
                        LOG_DBG("Setting session [" << sessionId
                                                    << "] to writable and allowing comments");
                        session->setWritable(true);
                        session->setReadOnly(false);
                        session->setAllowChangeComments(true);
                    }
                    else
                    {
                        // Open the file read-only rather than let the user edit work that
                        // the first save cannot write.
                        LOG_DBG("Setting session [" << sessionId
                                                    << "] as readonly, the file cannot be written");
                        session->setWritable(false);
                        session->sendFileMode(session->isReadOnly(),
                                              session->isAllowChangeComments(),
                                              session->isAllowManageRedlines(),
                                              /*readOnlyFile=*/true);
                    }
                }

                session->setUserId(localfileinfo->getUserId());
                session->setUserName(localfileinfo->getUsername());

#if !WASMAPP
                // In the desktop and mobile apps the user opened their own local file, so they
                // own it: that lets them set a document password, for one. For the local copy of
                // a remote document, the page keeps the IsOwner of the integrator instead. In the
                // WASM build the page does not, so leave the user there without ownership.
                if (Util::isMobileApp())
                    session->setDocumentOwner(true);
#endif

                Object::Ptr wopiInfo = new Object();
                wopiInfo->set("BaseFileName",
                              shownFileName(localStorage->getFileInfo().getFilename()));
                wopiInfo->set("UserCanWrite", !session->isReadOnly());
                wopiInfo->set("IsOwner", session->isDocumentOwner());
                std::ostringstream ossWopiInfo;
                wopiInfo->stringify(ossWopiInfo);
                session->sendTextFrame("wopi: " + ossWopiInfo.str());
            }
        }
        else
        {
            LOG_FTL("Unknown or unsupported storage");
            Util::forcedExit(EX_SOFTWARE);
        }
    }

    if (session)
    {
        LOG_DBG("Setting username ["
                << Anonymizer::anonymize(session->getUserName()) << "] and userId ["
                << Anonymizer::anonymize(session->getUserId()) << "] for session [" << sessionId
                << "] with canonical id " << session->getCanonicalViewId());
    }

    // Basic file information was stored by the above getWOPIFileInfo() or getLocalFileInfo() calls
    const StorageBase::FileInfo fileInfo = _storage->getFileInfo();
    if (!fileInfo.isValid())
    {
        LOG_ERR("Invalid fileinfo for URI [" << Anonymizer::anonymizeUrl(uriPublic.toString())
                                             << ']');
        return false;
    }

    if (firstInstance)
    {
        _storageManager.setLastModifiedServerTimeString(fileInfo.getLastModifiedServerTimeString());
        LOG_DBG("Document timestamp: " << _storageManager.getLastModifiedServerTimeString());
    }
    else
    {
        // Check if document has been modified by some external action,
        // but only if *we* aren't uploading. Otherwise, it might be us.
        LOG_TRC("Document modified time: " << fileInfo.getLastModifiedServerTimeString());
        if (!_storageManager.getLastModifiedServerTimeString().empty() &&
            !fileInfo.getLastModifiedServerTimeString().empty() &&
            _storageManager.getLastModifiedServerTimeString() !=
                fileInfo.getLastModifiedServerTimeString())
        {
            if (_uploadRequest)
            {
                LOG_DBG("Document ["
                        << _docKey << "] timestamp checked for a match during an up-load (started "
                        << Util::getTimeForLog(std::chrono::steady_clock::now(),
                                               _uploadRequest->startTime())
                        << ", " << (_uploadRequest->isComplete() ? "" : "in")
                        << "complete), results may race, "
                           "so ignoring inconsistent timestamp. Expected: "
                        << _storageManager.getLastModifiedServerTimeString()
                        << ", Actual: " << fileInfo.getLastModifiedServerTimeString());
            }
            else if (_storageManager.isEarlierModifiedServerTimeString(
                         fileInfo.getLastModifiedServerTimeString()))
            {
                // An earlier time of our own, not an outside edit.
                LOG_DBG("Document ["
                        << _docKey << "] timestamp [" << fileInfo.getLastModifiedServerTimeString()
                        << "] is an earlier one the document is known to have had, "
                           "so ignoring inconsistent timestamp. Expected: "
                        << _storageManager.getLastModifiedServerTimeString());

                // The prefetched CheckFileInfo has already overwritten the storage's own
                // last-modified time with this earlier value. That is the value sent as the
                // precondition on the next upload, so leaving it in place makes the next save
                // fail with a spurious conflict from storage. Put our known-current time back.
                _storage->setLastModifiedTime(_storageManager.getLastModifiedServerTimeString());
            }
#if !MOBILEAPP
            else if (std::shared_ptr<CollabBroker> const collab = findCollabBroker(_docKey);
                     collab && collab->isUploadedTime(fileInfo.getLastModifiedServerTimeString()))
            {
                // A /cool/collab CollabBroker is live for this docKey, and a peer has uploaded
                // this version via /cool/collab/put between the firstInstance
                // CheckFileInfo and this one; treating that as "modified behind our back" would
                // close the freshly-joining peer with documentconflict and tear down the kit, so
                // accept the new value as authoritative instead:
                LOG_INF(
                    "Document [" << _docKey << "] timestamp moved during live /cool/collab editing;"
                    " accepting Actual: " << fileInfo.getLastModifiedServerTimeString()
                    << " over stored " << _storageManager.getLastModifiedServerTimeString());
                _storageManager.setLastModifiedServerTimeString(
                    fileInfo.getLastModifiedServerTimeString());
            }
#endif
            else
            {
                LOG_WRN("Document [" << _docKey << "] has been modified behind our back. "
                                        "Informing all clients. Expected: "
                                     << _storageManager.getLastModifiedServerTimeString()
                                     << ", Actual: " << fileInfo.getLastModifiedServerTimeString());

                handleDocumentConflict("Document changed in storage (timestamp mismatch).\nLast "
                                       "known timestamp: " +
                                       _storageManager.getLastModifiedServerTimeString() +
                                       "\nTimestamp in storage: " +
                                       fileInfo.getLastModifiedServerTimeString());
            }
        }
    }

    if (session)
        broadcastLastModificationTime(session);

    // Let's download the document now, if not downloaded.
    std::chrono::milliseconds getFileCallDurationMs = std::chrono::milliseconds::zero();
    if (!_storage->isDownloaded())
    {
        loadTimings().record("wopiDownloadStart");
        const Authorization auth =
            session ? session->getAuthorization() : Authorization::create(uriPublic);
        if (!doDownloadDocument(auth, templateSource, fileInfo.getFilename(),
                                getFileCallDurationMs))
        {
            LOG_DBG("Failed to download or process downloaded document");
            return false;
        }
        loadTimings().record("wopiDownloadEnd");
    }

#if !MOBILEAPP
    COOLWSD::dumpNewSessionTrace(getJailId(), sessionId, _uriOrig, _storage->getRootFilePath());

    // Since document has been loaded, send the stats if its WOPI
    if (wopiStorage != nullptr)
    {
        // Add the time taken to load the file from storage and to check file info.
        _wopiDownloadDuration += getFileCallDurationMs + checkFileInfoCallDurationMs;
        if (session)
        {
            const auto downloadSecs = _wopiDownloadDuration.count() / 1000.;
            const std::string msg =
                "stats: wopiloadduration " + std::to_string(downloadSecs); // In seconds.
            LOG_TRC("Sending to Client [" << msg << ']');
            session->sendTextFrame(msg);
        }
    }

    // if async browsersetting json request is not downloaded even after document download is complete
    // we do sync request to make sure the browser setting json sent before document starts to load
    if (session && !userSettingsUri.empty())
    {
        LOG_DBG("browsersetting for docKey ["
                << _docKey << "] for session #" << session->getId()
                << (session->getSentBrowserSetting() ? " already exists" : " is missing"));
        if (!session->getSentBrowserSetting())
        {
            getBrowserSettingSync(session, userSettingsUri);
            if (!session->getSentBrowserSetting())
            {
                const std::string uriAnonym = Anonymizer::anonymizeUrl(userSettingsUri);
                LOG_ERR("Request to uri["
                        << uriAnonym
                        << "] failed or timedout while adding session #" + session->getId());
            }
        }
    }

#endif // !MOBILEAPP

    return true;
}

void DocumentBroker::lockIfEditing(const std::shared_ptr<ClientSession>& session)
{
    if (_lockCtx == nullptr || !_lockCtx->supportsLocks() || _lockCtx->isLocked())
    {
        return; // Nothing to do.
    }

    // If we have a session, isReadOnly() will be correctly set
    // based on the URI (which may include a readonly permission),
    // as well as the WOPI Info that we got above.
    if (!session->isReadOnly())
    {
        LOG_DBG("Locking docKey [" << _docKey
                                   << "] asynchronously, which is editable, with session ["
                                   << session->getId() << ']');
        //TODO: Convert to Async. Unfortunately, that complicates
        // things quite a bit and makes tests tricky.
        std::string error;
        if (!updateStorageLockState(*session, StorageBase::LockState::LOCK, error))
        {
            LOG_ERR("Failed to lock docKey ["
                    << _docKey << "] with session [" << session->getId()
                    << "] before downloading. Session will be read-only: " << error);
            session->setWritable(false);
        }
    }
    else
    {
        LOG_DBG("Session [" << session->getId() << "] is read-only and cannot lock the document");
    }
}

bool DocumentBroker::doDownloadDocument(const Authorization& auth,
                                        const std::string& templateSource,
                                        const std::string& filename,
                                        std::chrono::milliseconds& getFileCallDurationMs)
{
    assert(_storage && !_storage->isDownloaded());

    LOG_DBG("Download file for docKey [" << _docKey << ']');
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    AdditionalFilePaths additionalFileLocalPaths;
    std::string localPath = _storage->downloadStorageFileToLocal(auth, *_lockCtx, templateSource, additionalFileLocalPaths);
    if (localPath.empty())
    {
        throw std::runtime_error("Failed to retrieve document from storage");
    }

    getFileCallDurationMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - start);

    _docState.setStatus(DocumentState::Status::Loading); // Done downloading.

    const std::string localFilePath =
        // The apps have no jail, and without capabilities there is no chroot, so in both cases
        // the storage gives a local path that is already usable.
        Util::isMobileApp() || COOLWSD::NoCapsForKit
            ? localPath
            : Poco::Path(FileUtil::buildLocalPathToJail(COOLWSD::EnableMountNamespaces,
                                                        getJailRoot(), localPath))
                  .toString();

    // The log gets no digest of a document that a file plugin decrypted, because a digest
    // confirms a guess of the content.
#if !MOBILEAPP
    const bool filePluginEnabled = FilePlugin::isEnabled();
#else
    const bool filePluginEnabled = false;
#endif
    if (Log::isEnabled(Log::Level::INF) && !filePluginEnabled)
    {
        std::ifstream istr;
        FileUtil::openFileToIFStream(localFilePath, istr, std::ios::in | std::ios::binary);
        Poco::SHA1Engine sha1;
        Poco::DigestOutputStream dos(sha1);
        Poco::StreamCopier::copyStream(istr, dos);
        dos.close();
        LOG_INF("SHA1 for DocKey [" << _docKey << "] of [" << Anonymizer::anonymizeUrl(localPath)
                                    << "]: " << Poco::DigestEngine::digestToHex(sha1.digest()));
    }

    std::string localPathEncoded;
    Poco::URI::encode(localPath, "#?", localPathEncoded);
    _uriJailed = Poco::URI(Poco::Path(localPath)).toString();
    _uriJailedAnonym = Poco::URI(Poco::Path(Anonymizer::anonymizeUrl(localPathEncoded))).toString();
    for (const auto& it : additionalFileLocalPaths)
    {
        std::string additionalFileLocalPathEncoded;
        Poco::URI::encode(it.second, "#?", additionalFileLocalPathEncoded);
        _additionalFileUrisJailed[it.first] = Poco::URI(Poco::Path(additionalFileLocalPathEncoded)).toString();
    }

    _filename = filename;
    if constexpr (!Util::isMobileAppBuild())
    {
        // The quarantine keeps the document as the kit saved it, which is the decrypted document
        // when a file plugin passes it.
        if (filePluginEnabled)
            LOG_INF("No quarantine for [" << _docKey
                                          << "], because it passes through a file plugin");
        else
        {
            _quarantine = std::make_unique<Quarantine>(*this, _filename);

            // Keep the document as it was opened, so it is there even when the kit goes away
            // before its first save. The jail, and the file in it, may be gone by the time we
            // learn that.
            if (Quarantine::isEnabled())
            {
                _quarantine->markOpen();
                _quarantine->quarantineFile(localFilePath, /*copy=*/true);
            }
        }
    }
    else if (templateSource.empty())
    {
        // Autosave overwrites localPath in place; the first save keeps a
        // copy of the file as opened, so the open itself does not wait.
        _snapshotBeforeFirstWrite = true;
    }

    if (!templateSource.empty())
    {
        // Invalid timestamp for templates, to force uploading once we save-after-loading.
        _saveManager.setLastModifiedLocalTime(std::chrono::system_clock::time_point());
        _storageManager.setLastUploadedFileModifiedLocalTime(
            std::chrono::system_clock::time_point());
    }
    else
    {
        // Use the local temp file's timestamp.
        const auto timepoint = FileUtil::Stat(localFilePath).modifiedTimepoint();
        _saveManager.setLastModifiedLocalTime(timepoint);
        _storageManager.setLastUploadedFileModifiedLocalTime(
            timepoint); // Used to detect modifications.
    }

#if defined(QTAPP) || defined(MACOS) || defined(_WIN32)
    // The Qt, macOS and Windows apps run the kit in-process. Keep the
    // in-memory tile cache so the delta generator has a stored keyframe to
    // diff against and repeat tile requests are answered without re-rendering
    // in the kit.
    const bool dontUseCache = false;
#else
    const bool dontUseCache = Util::isMobileApp();
#endif

    _tileCache = std::make_unique<TileCache>(_storage->getUri().toString(),
                                             _saveManager.getLastModifiedLocalTime(), dontUseCache);
    _tileCache->setThreadOwner(ProcUtil::getThreadId());

    return true;
}

#if !MOBILEAPP
static void applySharedServerPrivateInfo(const std::shared_ptr<ClientSession>& session,
                                         const std::string& configId)
{
    if (configId.empty())
        return;

    Poco::JSON::Object::Ptr serverInfo;
    if (session->getServerPrivateInfo().empty() ||
        !JsonUtil::parseJSON(session->getServerPrivateInfo(), serverInfo) || !serverInfo)
        return;

    const std::string sharedPresets =
        Poco::Path(COOLWSD::ChildRoot, JailUtil::CHILDROOT_TMP_SHARED_PRESETS_PATH).toString();
    std::string sharedConfigPath = Poco::Path(sharedPresets, Uri::encode(configId)).toString();
    sharedConfigPath.push_back('/');
    sharedConfigPath.append(ServerPrivateInfo::GroupName);
    sharedConfigPath.push_back('/');
    sharedConfigPath.append(ServerPrivateInfo::FileName);

    if (!FileUtil::Stat(sharedConfigPath).exists())
        return;

    Poco::JSON::Object::Ptr sharedConfig;
    try
    {
        std::ifstream ifs(sharedConfigPath);
        Poco::JSON::Parser parser;
        sharedConfig = parser.parse(ifs).extract<Poco::JSON::Object::Ptr>();
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Failed to parse " << ServerPrivateInfo::FileName << ": " << exc.what());
        return;
    }

    if (!sharedConfig)
        return;

    bool overridden = false;
    for (const std::string_view& field : ServerPrivateInfo::OverrideFields)
    {
        const std::string name(field);
        std::string stored;
        JsonUtil::findJSONValue(sharedConfig, name, stored);
        if (stored.empty())
            continue;

        serverInfo->set(name, stored);
        overridden = true;
    }

    if (overridden)
    {
        LOG_DBG("Overriding electronic signature settings from " << ServerPrivateInfo::FileName);
        session->setServerPrivateInfo(JsonUtil::jsonToString(serverInfo));
    }

    bool missingValue = false;
    for (const std::string_view& field : ServerPrivateInfo::Fields)
    {
        const std::string name(field);
        std::string stored;
        JsonUtil::findJSONValue(sharedConfig, name, stored);
        if (!stored.empty())
            continue;

        std::string inUse;
        JsonUtil::findJSONValue(serverInfo, name, inUse);
        if (!inUse.empty())
        {
            missingValue = true;
            break;
        }
    }

    if (!missingValue)
        return;

    if (!session->getIsAdminUser().value_or(false))
    {
        LOG_DBG("Not writing " << ServerPrivateInfo::FileName << ": the user is not an admin");
        return;
    }

    LOG_INF("Recording the values in use in " << ServerPrivateInfo::FileName);
    session->uploadServerPrivateInfoToWopiHost();
}

Poco::JSON::Object::Ptr
DocumentBroker::makeEditorFileInfo(WopiStorage::WOPIFileInfo& wopiFileInfo,
                                   const std::string& baseFileName,
                                   const std::string& watermarkText)
{
    Object::Ptr wopiInfo = new Object();
    if (!wopiFileInfo.getPostMessageOrigin().empty())
    {
        wopiInfo->set("PostMessageOrigin", wopiFileInfo.getPostMessageOrigin());
    }

    // If print, export are disabled, order client to hide these options in the UI
    if (wopiFileInfo.getDisablePrint())
        wopiFileInfo.setHidePrintOption(true);
    if (wopiFileInfo.getDisableExport())
        wopiFileInfo.setHideExportOption(true);

    wopiInfo->set("BaseFileName", baseFileName);
    if (wopiFileInfo.getBreadcrumbDocName().size())
        wopiInfo->set("BreadcrumbDocName", wopiFileInfo.getBreadcrumbDocName());

    if (!wopiFileInfo.getTemplateSaveAs().empty())
        wopiInfo->set("TemplateSaveAs", wopiFileInfo.getTemplateSaveAs());

    wopiInfo->set("HidePrintOption", wopiFileInfo.getHidePrintOption());
    wopiInfo->set("HideSaveOption", wopiFileInfo.getHideSaveOption());
    wopiInfo->set("HideExportOption", wopiFileInfo.getHideExportOption());
    wopiInfo->set("HideRepairOption", wopiFileInfo.getHideRepairOption());
    wopiInfo->set("DisablePrint", wopiFileInfo.getDisablePrint());
    wopiInfo->set("DisableExport", wopiFileInfo.getDisableExport());
    wopiInfo->set("DisableCopy", wopiFileInfo.getDisableCopy());
    wopiInfo->set("DisableInactiveMessages", wopiFileInfo.getDisableInactiveMessages());
    wopiInfo->set("DownloadAsPostMessage", wopiFileInfo.getDownloadAsPostMessage());
    wopiInfo->set("UserCanNotWriteRelative", wopiFileInfo.getUserCanNotWriteRelative());
    wopiInfo->set("EnableInsertRemoteImage", wopiFileInfo.getEnableInsertRemoteImage());
    wopiInfo->set("EnableInsertRemoteFile", wopiFileInfo.getEnableInsertRemoteFile());
    wopiInfo->set("DisableInsertLocalImage", wopiFileInfo.getDisableInsertLocalImage());
    wopiInfo->set("EnableRemoteLinkPicker", wopiFileInfo.getEnableRemoteLinkPicker());
    wopiInfo->set("SupportsLinkAccess", wopiFileInfo.getSupportsLinkAccess());
    wopiInfo->set("EnableRemoteAIContent", wopiFileInfo.getEnableRemoteAIContent());
    wopiInfo->set("DisableAISettings",
                  !ConfigUtil::getConfigValue<bool>("ai.enabled", false) ||
                      !ConfigUtil::getConfigValue<bool>("ai.allow_user_settings", true) ||
                      wopiFileInfo.getDisableAISettings());
    // An anonymous user cannot configure or use AI, so the client hides the
    // AI entry points for them.
    wopiInfo->set("IsAnonymousUser", wopiFileInfo.getIsAnonymousUser());
    wopiInfo->set("EnableShare", wopiFileInfo.getEnableShare());
    wopiInfo->set("HideUserList", wopiFileInfo.getHideUserList());
    wopiInfo->set("SupportsRename", wopiFileInfo.getSupportsRename());
    wopiInfo->set("UserCanRename", wopiFileInfo.getUserCanRename());
    wopiInfo->set("UserCanChangeSecurityLabel", wopiFileInfo.getUserCanChangeSecurityLabel());
    wopiInfo->set("FileUrl", wopiFileInfo.getFileUrl());
    if (wopiFileInfo.getHideChangeTrackingControls() != WopiStorage::WOPIFileInfo::TriState::Unset)
        wopiInfo->set("HideChangeTrackingControls", wopiFileInfo.getHideChangeTrackingControls() ==
                                                        WopiStorage::WOPIFileInfo::TriState::True);

    if (!wopiFileInfo.getPresentationLeader().empty())
        wopiInfo->set("PresentationLeader", wopiFileInfo.getPresentationLeader());

    bool disablePresentation = wopiFileInfo.getDisableExport() || wopiFileInfo.getHideExportOption();
    // the new slideshow supports watermarking, anyway it's still an experimental features
    disablePresentation = disablePresentation || (!ConfigUtil::getBool("canvas_slideshow_enabled", true) && !watermarkText.empty());
    wopiInfo->set("DisablePresentation", disablePresentation);

    const std::string commentAvatarUrl = ConfigUtil::getString("comment_avatar", "");
    if (!commentAvatarUrl.empty())
        wopiInfo->set("CommentAvatarUrl", commentAvatarUrl);

    if (!wopiFileInfo.getWopiHostName().empty()) {
        wopiInfo->set("HostName", wopiFileInfo.getWopiHostName());
    }

    return wopiInfo;
}

std::string DocumentBroker::getWatermarkText(const WOPIFileInfo& wopiFileInfo)
{
    if (ConfigUtil::isSupportKeyEnabled() && !COOLWSD::OverrideWatermark.empty())
        return COOLWSD::OverrideWatermark;
    return wopiFileInfo.getWatermarkText();
}

std::string
DocumentBroker::updateSessionWithWopiInfo(const std::shared_ptr<ClientSession>& session,
                                          WopiStorage* wopiStorage,
                                          std::unique_ptr<WopiStorage::WOPIFileInfo> wopiFileInfo)
{
    ASSERT_CORRECT_THREAD();

    const std::string sessionId = session->getId();

    const std::string userId = wopiFileInfo->getUserId();
    const std::string username = wopiFileInfo->getUsername();
    const std::string userExtraInfo = wopiFileInfo->getUserExtraInfo();
    const std::string userPrivateInfo = wopiFileInfo->getUserPrivateInfo();
    const std::string serverPrivateInfo = wopiFileInfo->getServerPrivateInfo();
    const std::string watermarkText = getWatermarkText(*wopiFileInfo);
    std::string templateSource = wopiFileInfo->getTemplateSource();

    std::optional<bool> isAdminUser = wopiFileInfo->getIsAdminUser();
    if (!wopiFileInfo->getIsAdminUserError().empty())
        _serverAudit.set("is_admin", wopiFileInfo->getIsAdminUserError());

    if (!COOLWSD::getHardwareResourceWarning().empty())
        _serverAudit.set("hardwarewarning", COOLWSD::getHardwareResourceWarning());

    const std::string wopiHostStatus = HostUtil::getWopiHostAuditStatus();
    if (!wopiHostStatus.empty())
        _serverAudit.set("wopihost", wopiHostStatus);

    if (_childProcess)
        _serverAudit.mergeSettings(_childProcess);

    // Explicitly set the write-permission to match the UserCanWrite flag.
    // Technically, we only need to disable it when UserCanWrite=false,
    // but this is more readily comprehensible and easier to reason about.
    session->setWritePermission(wopiFileInfo->getUserCanWrite());

    // A view that joins a document already loaded as a hybrid PDF learns that before its
    // permission.
    if (_isHybridPDF)
        session->sendTextFrame("hybridpdf:");

    if (wopiFileInfo->getUserCanOnlyComment())
    {
        LOG_DBG("Setting session ["
                << sessionId << "] to readonly for UserCanOnlyComment=true and allowing comments");
        session->setWritePermission(true);
        session->setWritable(true);
        session->setReadOnly(true);
        session->setAllowChangeComments(true);
    }
    else if (wopiFileInfo->getUserCanOnlyManageRedlines())
    {
        LOG_DBG("Setting session ["
                << sessionId << "] to readonly for UserCanOnlyManageRedlines=true and allowing redline management");
        session->setWritePermission(true);
        session->setWritable(true);
        session->setReadOnly(true);
        session->setAllowManageRedlines(true);
    }
    else if (!wopiFileInfo->getUserCanWrite())
    {
        // We can't write in the storage, so we can't even add comments.
        LOG_DBG("Setting session [" << sessionId << "] to readonly for UserCanWrite=false");
        session->setWritePermission(false); // Disable editing and commenting.
    }
    else if (session->isReadOnly()) // Readonly. Checks for URL "permission=readonly".
    {
        LOG_DBG("Setting session [" << sessionId << "] to readonly for permission=readonly");
        session->setWritable(false);
        // TODO: Somewhere around here, we need to put "setAllowChangeComments" if we allow editing comments in readonly mode.
    }
    else if (CommandControl::LockManager::isLockedReadOnlyUser()) // Readonly.
    {
        LOG_DBG("Setting session [" << sessionId << "] to readonly for LockedReadOnlyUser");
        session->setWritable(false);
    }
    else if (_isViewFileExtension) // PDF and the like: only commenting, no editing.
    {
        LOG_DBG("Setting session [" << sessionId << "] to readonly for ViewFileExtension ["
                                    << wopiStorage->getFileExtension()
                                    << "] and allowing comments");
        session->setWritable(true);
        session->setReadOnly(true);
        session->setReadOnlyForViewFile(true);
        session->setAllowChangeComments(true);
    }
    else // Fully writable document, with comments.
    {
        LOG_DBG("Setting session [" << sessionId << "] to writable and allowing comments");
        session->setWritable(true);
        session->setReadOnly(false);
        session->setAllowChangeComments(true);
    }

    // A view that joins a PDF that a save cannot write back is only a viewer.
    if (_isViewOnlyPDF)
    {
        LOG_DBG("Setting session [" << sessionId << "] to readonly for a view-only PDF");
        session->setWritable(false);
    }

    if (session->getFilePluginJoinAnswer() == FilePlugin::Access::ReadOnly)
    {
        LOG_DBG("Setting session [" << sessionId << "] to readonly for the file plugin");
        session->setWritePermission(false);
    }

    // Mark the session as 'Document owner' if WOPI hosts supports it
    if (!userId.empty() && userId == _storage->getFileInfo().getOwnerId())
    {
        LOG_DBG("Session [" << sessionId << "] is the document owner");
        session->setDocumentOwner(true);
    }

    // We will send the client about information of the usage type of the file.
    // Some file types may be treated differently than others.
    session->sendFileMode(session->isReadOnly(), session->isAllowChangeComments(), session->isAllowManageRedlines());

    // Construct a JSON containing relevant WOPI host properties
    Object::Ptr wopiInfo =
        makeEditorFileInfo(*wopiFileInfo, wopiStorage->getFileInfo().getFilename(), watermarkText);
    if (!templateSource.empty())
        wopiInfo->set("TemplateSource", templateSource);

    wopiInfo->set("UserCanWrite", wopiFileInfo->getUserCanWrite() && !session->isReadOnly());
    wopiInfo->set("IsOwner", session->isDocumentOwner());

    // The AI credential resolution below refuses AI for an anonymous user, so
    // set that flag before it runs rather than only in the block at the end of
    // this function.
    session->setIsAnonymousUser(wopiFileInfo->getIsAnonymousUser());

    // Resolve default AI credentials from UserPrivateInfo, falling back to
    // coolwsd.xml. This makes AI usable on integrations that don't implement
    // the UserSettings preset storage (where viewsetting.json would never
    // exist). User View Settings, if present, override these later via
    // extractViewSettings / handleUpdateViewSettings.
    Object::Ptr userPrivateInfoObj;
    if (!userPrivateInfo.empty())
        (void)JsonUtil::parseJSON(userPrivateInfo, userPrivateInfoObj);
    bool unusedMutated = false;
    std::string resolvedAIModel, resolvedAIRating;
    Object::Ptr noViewSettings;
    const bool aiConfigured = session->resolveAndApplyAICredentials(
        noViewSettings, userPrivateInfoObj,
        wopiFileInfo->getDisableAISettings(), unusedMutated,
        resolvedAIModel, resolvedAIRating);
    session->resolveAndApplyAIImageCredentials(noViewSettings, userPrivateInfoObj, unusedMutated);
    wopiInfo->set("AIConfigured", aiConfigured);
    if (aiConfigured)
        wopiInfo->set("AIModelName", resolvedAIModel);
    wopiInfo->set("AIEthicalRating", resolvedAIRating);

    std::ostringstream ossWopiInfo;
    wopiInfo->stringify(ossWopiInfo);
    const std::string wopiInfoString = ossWopiInfo.str();
    LOG_TRC("Sending wopi info to client: " << wopiInfoString);

    // Contains PostMessageOrigin property which is necessary to post messages to parent
    // frame. Important to send this message immediately and not enqueue it so that in case
    // document load fails, cool is able to tell its parent frame via PostMessage API.
    session->sendTextFrame("wopi: " + wopiInfoString);

    if (ConfigUtil::getBool("logging.userstats", false))
    {
        // using json because fetching details from json string is easier and will be consistent
        Object::Ptr userStats = new Object();
        userStats->set("PostMessageOrigin", wopiFileInfo->getPostMessageOrigin());
        userStats->set("UserID", Anonymizer::anonymize(userId));
        userStats->set("BaseFileName", wopiStorage->getFileInfo().getFilename());
        userStats->set("UserCanWrite", wopiFileInfo->getUserCanWrite());

        std::ostringstream ossUserStats;
        userStats->stringify(ossUserStats);
        const std::string userStatsString = ossUserStats.str();

        LOG_ANY("User stats: " << userStatsString);
    }

    if (ConfigUtil::getBool("logging.disable_server_audit", false))
    {
        _serverAudit.disable();
    }

    std::string userSettingsUri = wopiFileInfo->getUserSettingsUri();
    // Once per document: the kit keeps the configuration it was given, also
    // through a moment without sessions, so a later first session must not
    // install another user's on top of it.
    if (_sessions.empty() && _userConfigId.empty() && !userSettingsUri.empty())
    {
        std::string jailPresetsPath = FileUtil::buildLocalPathToJail(COOLWSD::EnableMountNamespaces,
                                                                     getJailRoot(),
                                                                     JAILED_CONFIG_ROOT);
        _userConfigId = "user-" + userId + "-" + Cache::getConfigId(userSettingsUri);

        _userSettingsUri = userSettingsUri;
        asyncInstallPresets(session, _userConfigId, userSettingsUri, jailPresetsPath);
        session->setUserPresetsApplied(true);
    }

    // The document runs with one configuration, that of the user who opened it,
    // the same user from the same settings host. Everyone on it shares that, but
    // only that user's views may change it: another user's change would
    // otherwise end up in settings that are not theirs, and theirs are not the
    // ones in force here anyway.
    // Nobody's were installed when the first user had none, or the host keeps
    // none for anyone.
    if (_userConfigId.empty())
        session->setUserSettingsRole(Session::UserSettingsRole::NoOwner);
    else if (!userSettingsUri.empty()
             && _userConfigId == "user-" + userId + "-" + Cache::getConfigId(userSettingsUri))
        session->setUserSettingsRole(Session::UserSettingsRole::Owner);
    else if (!userSettingsUri.empty())
    {
        // Unlike a guest, such a user can change their settings, just not here.
        session->setUserSettingsRole(Session::UserSettingsRole::OtherUser);
    }
    else
        session->setUserSettingsRole(Session::UserSettingsRole::Guest);

    // Pass the ownership to the client session.
    session->setWopiFileInfo(std::move(wopiFileInfo));
    session->setUserId(userId);
    session->setUserName(username);
    session->setUserExtraInfo(userExtraInfo);
    session->setIsAdminUser(isAdminUser);
    session->setUserPrivateInfo(userPrivateInfo);
    session->setServerPrivateInfo(serverPrivateInfo);
    applySharedServerPrivateInfo(session, _configId);
    session->setWatermarkText(watermarkText);

    return templateSource;
}

void PresetsInstallTask::asyncInstall(const std::string& uri, const std::string& stamp, const std::string& fileName,
                                      const std::shared_ptr<ClientSession>& session)
{
    std::shared_ptr<SocketPoll> poll = _poll.lock();
    if (!poll)
    {
        LOG_WRN("asyncInstall started after poll was destroyed");
        return;
    }

    auto presetInstallFinished = [selfWeak = weak_from_this(), this,
                                  fileName](const std::string& id, bool presetResult)
    {
        std::shared_ptr<PresetsInstallTask> selfLifecycle = selfWeak.lock();
        if (!selfLifecycle)
            return;

        installPresetFinished(id, fileName, presetResult);
    };

    // just something unique for this resource
    std::string id = std::to_string(_idCount++);

    installPresetStarted(id);

    DocumentBroker::asyncInstallPreset(poll, _configId, uri, stamp, fileName, id,
                                       presetInstallFinished, session);
}

void PresetsInstallTask::installPresetStarted(const std::string& id)
{
    _installingPresets.insert(id);
}

void PresetsInstallTask::installPresetFinished(const std::string& id, const std::string& fileName,
                                               bool presetResult)
{
    // One preset the host could not give us is left out: the document opens with the others
    // rather than not at all (cool#16479).
    if (!presetResult)
        _failedPresets.push_back(fileName);
    _installingPresets.erase(id);

    launchNextPreset();

    // If there are no remaining or queued presets to fetch, then we can respond.
    if (_installingPresets.empty() && _queuedPresets.empty() && !_reportedStatus)
    {
        LOG_INF("Async fetch of presets for " << _configId << " completed. Left out: "
                                              << _failedPresets.size());
        completed();
    }
}

void PresetsInstallTask::launchNextPreset()
{
    if (_queuedPresets.empty() || _installingPresets.size() >= MaxConcurrentFetches)
        return;

    const CacheQuery preset = std::move(_queuedPresets.back());
    _queuedPresets.pop_back();
    asyncInstall(preset._uri, preset._stamp, preset._dest, _session);
}

void PresetsInstallTask::sweepStaleExtensions() {
    if (!_sharedPresets) {
        return;
    }
    // The destination dir is resolved the same way addGroup does for the extensions group, so a
    // sweep still works when the integrator just turned the array empty (addGroup bails early but
    // stale entries from the previous round are still on disk):
    Poco::Path const extDir(_presetsPath, "extensions");
    try {
        Poco::File dir(extDir);
        if (!dir.exists() || !dir.isDirectory()) {
            return;
        }
        for (Poco::DirectoryIterator it(extDir), end; it != end; ++it) {
            if (!it->isDirectory()) {
                continue;
            }
            std::string const name = it.name();
            if (_expectedExtensions.contains(name)) {
                continue;
            }
            // Anything modified after this task started belongs to a concurrent install (its own
            // ~new/~old swap intermediates, or an extension a sibling task just finished unpacking
            // with its own newer expected set); leave it alone (crashed-prior ~new/~old leftovers
            // fall outside the window and get swept here, which is what we want; a skewed FS clock
            // could theoretically defeat this filter):
            if (it->getLastModified() > _installStartTime) {
                continue;
            }
            LOG_DBG("Sweeping stale extension preset [" << it->path() << ']');
            FileUtil::removeFile(it->path(), true);
        }
    } catch (Poco::Exception const & e) {
        LOG_WRN(
            "Failed to sweep stale extensions in [" << extDir.toString() << "]: "
            << e.displayText());
    }
}

void PresetsInstallTask::completed()
{
    auto selfLifecycle = shared_from_this();
    _reportedStatus = true;
    sweepStaleExtensions();
    for (const auto& cb : _installFinishedCBs)
        cb(_overallSuccess, _failedPresets);
}

void PresetsInstallTask::addGroup(const Poco::JSON::Object::Ptr& settings, const std::string& groupName,
              std::vector<CacheQuery>& queries)
{
    if (!settings->has(groupName))
        return;

    auto group = settings->get(groupName).extract<Poco::JSON::Array::Ptr>();
    for (std::size_t i = 0, count = group->size(); i < count; ++i)
    {
        auto elem = JsonUtil::get(group, i).extract<Poco::JSON::Object::Ptr>();
        if (!elem)
            continue;

        const std::string uri = JsonUtil::getJSONValue<std::string>(elem, "uri");
        const std::string stamp = JsonUtil::getJSONValue<std::string>(elem, "stamp");

        Poco::Path destDir(_presetsPath, groupName);
        // A template root's subdirectory names are its template group names, and the engine's own
        // installation keeps the presentation templates in "presnt".
        if (_sharedPresets && groupName == "template")
        {
            destDir.makeDirectory();
            destDir.pushDirectory("presnt");
        }
        Poco::File(destDir).createDirectories();
        std::string filePath;
        // browsersetting, viewsetting and serverprivateinfo are read by fixed
        // name; other groups derive the filename from the URL so multiple files
        // per group can coexist (xcu: admin defaults + per-user
        // registrymodifications).
        if (groupName == "browsersetting")
            filePath = Poco::Path(destDir.toString(), "browsersetting.json").toString();
        else if (groupName == "viewsetting")
            filePath = Poco::Path(destDir.toString(), "viewsetting.json").toString();
        else if (groupName == ServerPrivateInfo::GroupName)
            filePath =
                Poco::Path(destDir.toString(), std::string(ServerPrivateInfo::FileName)).toString();
        else
        {
            // Check for a file_name='something' and use that if it exists and
            // if it is safe to use, otherwise use a file name derived from the
            // url itself.
            std::string fileName;
            for (const auto& param : Poco::URI(uri).getQueryParameters())
            {
                if (param.first == "file_name")
                    fileName = param.second;
            }

            if (fileName.empty())
                fileName = Uri::getFilenameWithExtFromURL(uri);

            if (!FileUtil::isPlainFileName(fileName))
            {
                LOG_ERR("Invalid settings filename of: " << fileName);
                continue;
            }

            if (groupName == "extensions") {
                if (!fileName.ends_with(".zip")) {
                    LOG_WRN("Skipping non-zip extensions entry: " << fileName);
                    continue;
                }
                // Reserve ~new/~old suffixes for the atomic-swap unpack in asyncInstallPreset; an
                // ID whose name ends in either would collide with the intermediate directory of a
                // sibling unpack (and '~' is illegal in reverse-DNS names, so a well-formed ID
                // should never trip this):
                if (fileName.ends_with("~new.zip") || fileName.ends_with("~old.zip")) {
                    LOG_WRN("Skipping extensions entry with reserved suffix: " << fileName);
                    continue;
                }
                _expectedExtensions.insert(fileName.substr(0, fileName.size() - 4));
            }

            filePath = Poco::Path(destDir.toString(), fileName).toString();
        }

        queries.emplace_back(uri, stamp, filePath);
    }
}

PresetsInstallTask::PresetsInstallTask(const std::shared_ptr<SocketPoll>& poll,
                   const std::string& configId,
                   const std::string& presetsPath, bool sharedPresets,
                   const FinishedCallback& installFinishedCB)
    : _configId(configId)
    , _presetsPath(presetsPath)
    , _sharedPresets(sharedPresets)
    , _poll(poll)
    , _idCount(0)
    , _reportedStatus(false)
    , _overallSuccess(true)
{
    appendCallback(installFinishedCB);
}

// Preset groups whose files we round-trip back to the host on document
// close, or, those marked onlyWhenPersisted, when the kit saved the user's
// settings from a view of theirs (userconfigchanged:). The first element is the preset directory name (matching the
// addGroup() name and the engine's $(userurl)/<group> directory); the
// second flag means "only upload files we already saw at install time,
// plus 'standard.dic' as a one-off exception". Themes have no such
// exception: every .theme file in the user dir is something the user
// created or edited and is worth preserving.
namespace
{
/// How long saves of the user's settings are collected before they go up.
constexpr std::chrono::seconds UserConfigUploadDelay(2);

struct RoundTripPresetGroup
{
    std::string name;
    bool onlyKnownOrStandardDic;
    // Scrub each file in this group to the allowed officecfg node subset
    // before upload (see scrubXcuForUpload). Only meaningful for xcu.
    bool scrubXcu = false;
    // When set, only files whose name ends with this go up; anything else the
    // engine leaves in the directory stays in the jail.
    std::string requiredSuffix{};
    // Upload only when the kit says the user's settings were saved from a view
    // of theirs, not on session teardown: the files change whichever user
    // changes them, as everyone on the document shares them.
    bool onlyWhenPersisted = false;
};

const std::vector<RoundTripPresetGroup>& getRoundTripPresetGroups()
{
    static const std::vector<RoundTripPresetGroup> sGroups = {
        { "wordbook", true, /*scrubXcu=*/false, /*requiredSuffix=*/"",
          /*onlyWhenPersisted=*/true },
        { "themes", false },
        // upload-all keeps the kit-written registrymodifications.xcu; scrubXcu
        // trims it to the allowed nodes.
        { "xcu", false, /*scrubXcu=*/true },
        // The AutoCorrect Replace and Exception lists, acor_<lang>.dat. The
        // engine creates a user file on the first change to a language's
        // list, so a new one is uploaded too.
        { "autocorr", false, /*scrubXcu=*/false, /*requiredSuffix=*/".dat",
          /*onlyWhenPersisted=*/true },
    };
    return sGroups;
}

// Scrub the kit-written registrymodifications.xcu to these roots before upload;
// anything outside the list is dropped.
//
// These are what the engine saves for the user itself, with
// comphelper::COKit::persistUserSettings(), where only the owner of the
// settings can change them. The file holds the whole of the kit's
// configuration, which every view shares, so anything else in it, such as the
// grid or print options changed by whoever is on the document, must not go
// into the owner's settings. The settings dialog keeps those in a file of its
// own (documentView.xcu), which the kit never writes.
//
// A subset of aAllowedSubset in engine/desktop/source/lib/init.cxx (the apply
// side). No shared symbol exists across the kit<->wsd boundary, so a root the
// engine starts to save needs the edit here too.
const std::vector<std::string>& getUploadableXcuPaths()
{
    static const std::vector<std::string> sPaths = {
        // AutoCorrect Options, and AutoCorrect While Typing.
        "/org.openoffice.Office.Common/AutoCorrect",
        "/org.openoffice.Office.Writer/AutoFunction",

        // Set as My Default in Bullets and Numbering.
        "/org.openoffice.Office.Common/BulletsNumbering",
    };
    return sPaths;
}
} // namespace

// True if an <item>'s oor:path is at or below one of the allowed roots.
// Matches the prefix only on a path-segment boundary so that e.g.
// ".../BulletsNumbering" does not also let ".../BulletsNumberingFoo"
// through.
bool isAllowedXcuPath(const std::string& path)
{
    for (const std::string& allowed : getUploadableXcuPaths())
    {
        if (path == allowed ||
            (path.size() > allowed.size() &&
             path.compare(0, allowed.size(), allowed) == 0 && path[allowed.size()] == '/'))
            return true;
    }
    return false;
}

// Drops every top-level <item> with a disallowed oor:path and writes the
// rest to a sibling temp file, returning its path for upload. Returns ""
// (caller skips the upload) on parse/write failure, or when nothing allowed
// remains — so we never push unscrubbed data nor clobber the host's copy
// with an empty file.
std::string scrubXcuForUpload(const std::string& rawPath)
{
    try
    {
        Poco::XML::DOMParser parser;
        Poco::AutoPtr<Poco::XML::Document> doc = parser.parse(rawPath);
        Poco::XML::Element* root = doc->documentElement(); // <oor:items>
        if (!root)
            return std::string();

        std::vector<Poco::XML::Node*> toRemove;
        std::size_t kept = 0;
        for (Poco::XML::Node* node = root->firstChild(); node; node = node->nextSibling())
        {
            if (node->nodeType() != Poco::XML::Node::ELEMENT_NODE)
                continue;
            auto* element = static_cast<Poco::XML::Element*>(node);
            if (isAllowedXcuPath(element->getAttribute("oor:path")))
                ++kept;
            else
                toRemove.push_back(node);
        }

        if (kept == 0)
        {
            LOG_DBG("Scrubbed xcu [" << rawPath << "] has no uploadable nodes; skipping upload");
            return std::string();
        }

        for (Poco::XML::Node* node : toRemove)
            root->removeChild(node);

        const std::string outPath = rawPath + ".scrubbed";
        std::ofstream ofs(outPath, std::ios::binary | std::ios::trunc);
        if (!ofs)
        {
            LOG_ERR("Failed to open scrubbed xcu [" << outPath << "] for writing");
            return std::string();
        }
        Poco::XML::DOMWriter writer;
        writer.setOptions(Poco::XML::XMLWriter::WRITE_XML_DECLARATION);
        writer.writeNode(ofs, doc);
        ofs.close();
        return outPath;
    }
    catch (const std::exception& ex)
    {
        LOG_ERR("Failed to scrub xcu [" << rawPath << "] for upload: " << ex.what());
        return std::string();
    }
}

void PresetsInstallTask::install(const Poco::JSON::Object::Ptr& settings,
             const std::shared_ptr<ClientSession>& session)
{
    try
    {
        std::vector<CacheQuery> presets;
        if (!settings)
            _overallSuccess = false;
        else
        {
            addGroup(settings, "browsersetting", presets);
            addGroup(settings, "autotext", presets);
            addGroup(settings, "wordbook", presets);
            addGroup(settings, "viewsetting", presets);
            addGroup(settings, "xcu", presets);
            addGroup(settings, "autocorr", presets);
            addGroup(settings, "template", presets);
            addGroup(settings, "themes", presets);
            if (_sharedPresets) {
                addGroup(settings, "extensions", presets);
            }
            // SPIF security-label policies. Read-only to the engine (which scans
            // the jail's spif/ config dir at label-dialog build time), so this is
            // not a round-trip group; persistence is the Settings-UI upload.
            addGroup(settings, "spif", presets);
            addGroup(settings, std::string(ServerPrivateInfo::GroupName), presets);

            // Ensure round-trip group directories exist in the jail even
            // when the host advertised no entries for them. Without this
            // a brand-new user (no themes/wordbook on the host yet) would
            // hit a chicken-and-egg: the engine writes new files to
            // $(userurl)/<group>/, that directory doesn't exist, the
            // write silently fails, and nothing ever reaches the host.
            for (const RoundTripPresetGroup& group : getRoundTripPresetGroups())
                Poco::File(Poco::Path(_presetsPath, group.name)).createDirectories();
        }

        Cache::supplyConfigFiles(_configId, presets);

        // If there are no presets to fetch then we can respond now, otherwise
        // that happens when the last preset is installed.
        if (!presets.empty())
        {
            LOG_INF("Async fetch of presets for " << _configId << " launched");
            _session = session;
            _queuedPresets = std::move(presets);
            for (std::size_t i = 0; i < MaxConcurrentFetches && !_queuedPresets.empty(); ++i)
                launchNextPreset();
        }
        else
        {
            LOG_INF("Fetch of presets for "
                    << _configId << " completed immediately. Success: " << _overallSuccess);
            completed();
        }
    }
    catch (const std::exception& exc)
    {
        LOG_WRN("Failed to install presets with exception: " << exc.what());
    }
}

static std::string extractViewSettings(const std::string& viewSettingsPath,
                                       const std::shared_ptr<ClientSession>& session,
                                       const std::string& docKey,
                                       bool& _isViewSettingsUpdated)
{
    std::string viewSettingsString;
    std::ifstream ifs(viewSettingsPath);
    try
    {
        LOG_TRC("Parsing view settings JSON");
        Poco::JSON::Parser parser;
        auto result = parser.parse(ifs);
        Poco::JSON::Object::Ptr viewSettings = result.extract<Poco::JSON::Object::Ptr>();

        const std::string& userPrivateInfo = session->getUserPrivateInfo();
        Object::Ptr userPrivateInfoObj;
        if (!userPrivateInfo.empty())
        {
            try
            {
                Poco::JSON::Parser privateInfoParser;
                Poco::Dynamic::Var var = privateInfoParser.parse(userPrivateInfo);
                userPrivateInfoObj = var.extract<Object::Ptr>();
            }
            catch (const std::exception& exc)
            {
                LOG_DBG("User private data is not valid JSON: " << exc.what());
            }
        }

        std::string zoteroAPIKey, signatureCertificate, signatureKey, signatureCa;

        bool viewSettingsNeedUpdate = false;

        auto migrateViewSettingsField = [&](const std::string& viewSettingKey,
                                          const std::string& privateInfoKey,
                                          std::string& value) -> bool
        {
            JsonUtil::findJSONValue(viewSettings, viewSettingKey, value);
            if (value.empty() && userPrivateInfoObj)
            {
                std::string migratedValue;
                JsonUtil::findJSONValue(userPrivateInfoObj, privateInfoKey, migratedValue);
                if (!migratedValue.empty())
                {
                    LOG_INF("Migrating field [" << viewSettingKey << "] from user private info");
                    viewSettings->set(viewSettingKey, migratedValue);
                    value = std::move(migratedValue);
                    return true;
                }
            }
            return false;
        };

        viewSettingsNeedUpdate |= migrateViewSettingsField("zoteroAPIKey", "ZoteroAPIKey", zoteroAPIKey);
        session->setZoteroAPIKey(zoteroAPIKey);

        viewSettingsNeedUpdate |= migrateViewSettingsField("signatureCert", "SignatureCert", signatureCertificate);
        session->setSignatureCertificate(signatureCertificate);

        viewSettingsNeedUpdate |= migrateViewSettingsField("signatureKey", "SignatureKey", signatureKey);
        session->setSignatureKey(signatureKey);

        viewSettingsNeedUpdate |= migrateViewSettingsField("signatureCa", "SignatureCa", signatureCa);
        session->setSignatureCa(signatureCa);

        _isViewSettingsUpdated = true;

        std::string resolvedAIModel, resolvedAIRating;
        const bool aiConfigured = session->resolveAndApplyAICredentials(
            viewSettings, userPrivateInfoObj, session->isDisableAISettings(),
            viewSettingsNeedUpdate, resolvedAIModel, resolvedAIRating);

        session->resolveAndApplyAIImageCredentials(viewSettings, userPrivateInfoObj,
                                                   viewSettingsNeedUpdate);

        // Resolve the remembered view mode for this document (Impress notes/
        // master, Writer multi-page). The full per-document map stays
        // server-side; only this document's mode is sent to the client (see the
        // sanitized copy below).
        std::string presentationViewMode;
        if (viewSettings->has("presentationViewModes"))
        {
            const Object::Ptr modes = viewSettings->getObject("presentationViewModes");
            if (modes && modes->has(docKey))
            {
                const Object::Ptr entry = modes->getObject(docKey);
                if (entry)
                    JsonUtil::findJSONValue(entry, "mode", presentationViewMode);
            }
        }

        // Keep the full settings (AI keys, signature material and the complete
        // per-document view-mode map) as the authoritative in-memory copy that
        // later uploads merge into; stripping happens only on the client copy.
        session->setViewSettingsJSON(viewSettings);

        if (viewSettingsNeedUpdate)
        {
            LOG_INF("View settings updated with migrated fields, uploading to WOPI host");
            session->uploadViewSettingsToWopiHost();
        }

        // Build a sanitized copy for the client by round-tripping through JSON
        // (a deep copy, so the strips below don't mutate the authoritative
        // object stored above).
        Object::Ptr clientView;
        {
            std::ostringstream full;
            viewSettings->stringify(full);
            Poco::JSON::Parser clientParser;
            clientView = clientParser.parse(full.str()).extract<Object::Ptr>();
        }

        // remove API key from view settings before sending to client, client doesn't need to know about it
        // and it will be set in session for later use when calling AI provider,
        // also it is safer to not expose it to client side
        clientView->remove("aiProviderAPIKey");
        clientView->remove("aiProviderModel");
        clientView->remove("aiProviderURL");
        clientView->remove("aiImageProviderAPIKey");
        clientView->remove("aiImageProviderURL");
        clientView->remove("aiImageModel");
        // The client never sees other documents' keys; it only gets the
        // resolved mode for the document it is opening.
        clientView->remove("presentationViewModes");

        clientView->set("aiConfigured", aiConfigured);
        if (aiConfigured)
            clientView->set("aiModelName", resolvedAIModel);
        clientView->set("aiEthicalRating", resolvedAIRating);
        if (!presentationViewMode.empty())
            clientView->set("presentationViewMode", presentationViewMode);
        viewSettingsString = JsonUtil::jsonToString(clientView);
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Failed to parse view settings JSON with[" << ifs.rdbuf() << "] error[" << exc.what()
                                                         << "], for session[" << session->getId()
                                                         << ']');
        return viewSettingsString;
    }
    return viewSettingsString;
}

void DocumentBroker::reinstallUserPresets(const std::shared_ptr<ClientSession>& session)
{
    ASSERT_CORRECT_THREAD();

    // One document is one kit and one configuration. Re-reading it is only
    // this user's to ask for while they are alone on the document: with anyone
    // else here the configuration in force is whoever opened it's, and taking
    // it out from under them mid-session would be a worse surprise than
    // waiting for the next document.
    if (_sessions.size() != 1)
    {
        LOG_DBG("Not re-reading the settings for [" << session->getId() << "]: the document has "
                                                    << _sessions.size() << " sessions");
        return;
    }

    if (!session->areUserPresetsApplied() || _userConfigId.empty())
    {
        LOG_DBG("Not re-reading the settings for [" << session->getId()
                                                    << "]: none were installed for this session");
        return;
    }

    if (_userSettingsUri.empty())
        return;

    const std::string jailPresetsPath = FileUtil::buildLocalPathToJail(
        COOLWSD::EnableMountNamespaces, getJailRoot(), JAILED_CONFIG_ROOT);

    LOG_DBG("Re-reading the settings of [" << session->getId() << "] into the jail");
    asyncInstallPresets(session, _userConfigId, _userSettingsUri, jailPresetsPath,
                        /*onlyWhileAlone=*/true);
}

void DocumentBroker::notePresetFetchFailures(const std::string& presetsPath,
                                             const std::vector<std::string>& failedPresets)
{
    // Every install reads the user's list from the host anew, and fetches again whatever was
    // left out last time, so only this one's failures count.
    _presetFetchFailed.clear();
    for (const std::string& path : failedPresets)
    {
        // "group/file", as the round-trip upload names it.
        std::string key = path;
        if (key.starts_with(presetsPath))
            key.erase(0, presetsPath.size());
        else
        {
            const Poco::Path file(path);
            if (file.depth() > 0)
                key = file.directory(file.depth() - 1) + '/' + file.getFileName();
        }

        LOG_WRN("Left out preset [" << key << "] of [" << getDocKey()
                                    << "]: it could not be fetched from the host");
        _presetFetchFailed.insert(std::move(key));
    }
}

void DocumentBroker::asyncInstallPresets(const std::shared_ptr<ClientSession>& session,
                                         const std::string& configId,
                                         const std::string& userSettingsUri,
                                         const std::string& presetsPath,
                                         bool onlyWhileAlone)
{
    auto installFinishedCB = [selfWeak = weak_from_this(), this, session, userSettingsUri,
                              presetsPath,
                              onlyWhileAlone](bool success,
                                              const std::vector<std::string>& failedPresets)
    {
        std::shared_ptr<DocumentBroker> selfLifecycle = selfWeak.lock();
        if (!selfLifecycle)
            return;

        ASSERT_CORRECT_THREAD();

        loadTimings().record("presetsInstallEnd");

        // The jail now has what this install fetched, applied or not, so what it left out
        // is known whatever happens below.
        if (success)
            notePresetFetchFailures(presetsPath, failedPresets);

        // The fetch went to the host and came back, and a view can have joined
        // while it was away. What was asked for alone is applied alone: the
        // files are in the jail either way, but the kit is not told to read
        // them under somebody else's document.
        if (success && onlyWhileAlone && _sessions.size() != 1)
        {
            LOG_DBG("Not applying the settings read for ["
                    << session->getId() << "]: the document now has " << _sessions.size()
                    << " sessions");
            UNITWSD_CALL_INSTANCE(_unitWsd, onDocBrokerPresetsInstallEnd(success));
            return;
        }

        if (success)
        {
            // Record the on-disk timestamps of every file we just installed
            // for groups that get uploaded back to the host on document
            // close, so we can tell later which files the user actually
            // modified. Keyed by "group/file" to keep distinct groups in
            // the same map without name collisions.
            for (const RoundTripPresetGroup& group : getRoundTripPresetGroups())
            {
                std::string searchDir = presetsPath + group.name;
                const auto fileNames = FileUtil::getDirEntries(searchDir);
                std::error_code ec;
                for (const auto& fileName : fileNames)
                {
                    std::string filePath = searchDir;
                    filePath.push_back('/');
                    filePath.append(fileName);
                    std::filesystem::file_time_type ts
                        = std::filesystem::last_write_time(filePath, ec);
                    if (ec)
                    {
                        LOG_ERR("File[" << group.name << '/' << fileName << "] doesn't exist");
                        continue;
                    }
                    _presetTimestamp[group.name + "/" + fileName] = ts;
                }
            }

            const std::string viewSettings = presetsPath + "viewsetting/viewsetting.json";
            if (FileUtil::Stat(viewSettings).exists())
            {
                const std::string settings = extractViewSettings(viewSettings, session, getDocKey(), _isViewSettingsUpdated);
                session->sendTextFrame("viewsetting: " + settings);
            }
            // A user re-reading their own settings, alone on the document, may
            // have dropped some: the kit takes the server's anew before theirs.
            // A view joining a shared document only lays its own over what is
            // in force, as the others' settings are not its to drop.
            forwardToChild(session, onlyWhileAlone ? "addconfig reset" : "addconfig");
        }
        else
        {
            const std::string uriAnonym = Anonymizer::anonymizeUrl(userSettingsUri);
            LOG_ERR("Failed to load the settings list from [" << uriAnonym << ']');
            session->sendTextFrameAndLogError("error: cmd=internal kind=configfailed");
            stop("configfailed");
        }

        UNITWSD_CALL_INSTANCE(_unitWsd, onDocBrokerPresetsInstallEnd(success));
    };

    UNITWSD_CALL_INSTANCE(_unitWsd, onDocBrokerPresetsInstallStart());
    loadTimings().record("presetsInstallStart");
    _asyncInstallTask = asyncInstallPresets(_poll, configId, userSettingsUri,
                                            presetsPath,
                                            /*sharedPresets=*/false, session, installFinishedCB);
    _asyncInstallTask->appendCallback([selfWeak = weak_from_this(), this,
                                       keepPollAlive=_poll](bool, const std::vector<std::string>&){
        // For the edge case where the DocumentBroker lifecycle ends before the document
        // gets loaded, extend life of _poll to ensure it exists until any pending
        // asyncConnect have completed (which require the poll to exist), and their
        // callbacks detect that the DocumentBroker has been destroyed.
        std::shared_ptr<DocumentBroker> selfLifecycle = selfWeak.lock();
        if (!selfLifecycle)
            return;

        _asyncInstallTask.reset();
    });
}

std::shared_ptr<const http::Response>
DocumentBroker::sendHttpSyncRequest(const std::string& url, const std::string& logContext)
{
    const Poco::URI uri{ url };
    std::shared_ptr<http::Session> httpSession(StorageConnectionManager::getWopiHttpSession(uri));
    http::Request request(uri.getPathAndQuery());

    const std::string uriAnonym = Anonymizer::anonymizeUrl(url);
    LOG_DBG("Getting " << logContext << " from [" << uriAnonym << "] using sync request");
    std::shared_ptr<const http::Response> httpResponse = httpSession->syncRequest(request);
    const http::StatusLine statusLine = httpResponse->statusLine();

    LOG_TRC("sendHttpSyncRequest returned " << statusLine.statusCode() << " when fetching "
                                            << logContext << " json");

    if (statusLine.statusCode() != http::StatusCode::OK)
    {
        LOG_ERR("Failed to get " << logContext << " json from [" << uriAnonym << "] with status["
                                 << statusLine.reasonPhrase() << ']');
        return nullptr;
    }

    return httpResponse;
}

void DocumentBroker::sendBrowserSetting(const std::shared_ptr<ClientSession>& session)
{
    auto browsersetting = session->getBrowserSettingJSON();
    std::ostringstream jsonStream;
    browsersetting->stringify(jsonStream, 2);
    const std::string jsonStr = jsonStream.str();
    session->sendTextFrame("browsersetting: " + jsonStr);
    session->setSentBrowserSetting(true);
    LOG_TRC("Sent browsersetting json[" << jsonStr << "] to client with sessionId["
                                        << session->getId() << ']');
}

void DocumentBroker::getBrowserSettingSync(const std::shared_ptr<ClientSession>& session,
                                           const std::string& userSettingsUri)
{
    if (session == nullptr || session->getSentBrowserSetting())
        return;

    const auto userSettingsResponse = sendHttpSyncRequest(userSettingsUri, "usersetting");
    if (!userSettingsResponse)
        return;

    const std::string& body = userSettingsResponse->getBody();
    Poco::JSON::Object::Ptr settings;
    if (!JsonUtil::parseJSON(body, settings))
    {
        LOG_ERR("Failed to parse usersetting json");
        return;
    }

    const auto browsersetting = settings->getArray("browsersetting");
    if (!browsersetting || browsersetting->size() == 0)
    {
        LOG_INF("browsersetting doesn't exist in usersetting json or empty");
        sendBrowserSetting(session);
        return;
    }

    const auto firstElem = browsersetting->get(0).extract<Poco::JSON::Object::Ptr>();
    if (!firstElem)
    {
        sendBrowserSetting(session);
        return;
    }

    const std::string browsersettingUri = JsonUtil::getJSONValue<std::string>(firstElem, "uri");

    const auto browsersettingResponse = sendHttpSyncRequest(browsersettingUri, "browsersetting");
    if (!browsersettingResponse)
    {
        sendBrowserSetting(session);
        return;
    }

    if (parseBrowserSettings(session, browsersettingResponse->getBody()))
        sendBrowserSetting(session);
}

std::shared_ptr<PresetsInstallTask>
DocumentBroker::asyncInstallPresets(const std::shared_ptr<SocketPoll>& poll, const std::string& configId,
                                    const std::string& userSettingsUri,
                                    const std::string& presetsPath,
                                    bool sharedPresets,
                                    const std::shared_ptr<ClientSession>& session,
                                    const PresetsInstallTask::FinishedCallback& installFinishedCB)
{
    // Download the json for settings
    const Poco::URI settingsUri{userSettingsUri};
    std::shared_ptr<http::Session> httpSession(
        StorageConnectionManager::getWopiHttpSession(settingsUri));
    http::Request request(settingsUri.getPathAndQuery());

    std::string uriAnonym = Anonymizer::anonymizeUrl(userSettingsUri);
    LOG_DBG("Getting settings from [" << uriAnonym << ']');

    auto presetTasks = std::make_shared<PresetsInstallTask>(poll, configId, presetsPath,
                                                            sharedPresets, installFinishedCB);

    // Without a connection there is no list of settings, so the install ends as failed.
    httpSession->setConnectFailHandler(
        [uriAnonym, presetTasks](const std::shared_ptr<http::Session>& configSession)
        {
            LOG_ERR("Failed to connect to get settings json from ["
                    << uriAnonym << "]: " << configSession->getConnectFailureReason());
            presetTasks->install(nullptr, nullptr);
        });

    // When result arrives, extract uris of what we want to install to the jail's user presets
    // and async download and install those.
    http::Session::FinishedCallback finishedCallback =
        [uriAnonym = std::move(uriAnonym), presetsPath, presetTasks,
         session](const std::shared_ptr<http::Session>& configSession)
    {
        if (SigUtil::getShutdownRequestFlag())
        {
            LOG_DBG("Shutdown flagged, giving up on in-flight requests");
            presetTasks->install(nullptr, nullptr);
            return;
        }

        const std::shared_ptr<const http::Response> httpResponse = configSession->response();
        const http::StatusLine statusLine = httpResponse->statusLine();

        LOG_TRC("DocumentBroker::asyncInstallPresets returned " << statusLine.statusCode());
        const bool failed = (statusLine.statusCode() != http::StatusCode::OK);
        if (failed)
        {
            LOG_ERR("Failed to get settings json from [" << uriAnonym << "] with status["
                                                         << statusLine.reasonPhrase() << ']');
            presetTasks->install(nullptr, nullptr);
            return;
        }

        const std::string& body = httpResponse->getBody();

        LOG_DBG("Presets JSON for [" << uriAnonym << "] is: " << body);

        Poco::JSON::Object::Ptr settings;
        if (!JsonUtil::parseJSON(body, settings))
        {
            LOG_ERR("Parse of userSettings json: " << uriAnonym << " failed");
            presetTasks->install(nullptr, nullptr);
            return;
        }

        presetTasks->install(settings, session);
    };

    httpSession->setFinishedHandler(std::move(finishedCallback));

    // Run the request on the WebServer Poll.
    httpSession->asyncRequest(request, poll);

    return presetTasks;
}

void DocumentBroker::asyncInstallPreset(
    const std::shared_ptr<SocketPoll>& poll, const std::string& configId, const std::string& presetUri,
    const std::string& presetStamp, const std::string& presetFile, const std::string& id,
    const std::function<void(const std::string&, bool)>& finishedCB,
    const std::shared_ptr<ClientSession>& session)
{
    std::string uriAnonym = Anonymizer::anonymizeUrl(presetUri);
    LOG_DBG("Getting preset from [" << uriAnonym << ']');

    const Poco::URI uri{presetUri};
    std::shared_ptr<http::Session> httpSession(StorageConnectionManager::getWopiHttpSession(uri));
    http::Request request(uri.getPathAndQuery());

    httpSession->setConnectFailHandler(
        [uriAnonym, presetFile, id,
         finishedCB](const std::shared_ptr<http::Session>& presetSession)
        {
            LOG_ERR("Failed to connect to fetch preset uri["
                    << uriAnonym << "]: " << presetSession->getConnectFailureReason());
            FileUtil::removeFile(presetFile);
            if (finishedCB)
                finishedCB(id, false);
        });

    http::Session::FinishedCallback finishedCallback =
        [configId, presetUri, presetStamp, uriAnonym=std::move(uriAnonym),
         presetFile, id, finishedCB](const std::shared_ptr<http::Session>& presetSession)
    {
        if (SigUtil::getShutdownRequestFlag())
        {
            LOG_DBG("Shutdown flagged, giving up on in-flight requests");
            return;
        }

        const std::shared_ptr<const http::Response> presetHttpResponse = presetSession->response();

        bool success = false;
        const http::StatusLine statusLine = presetHttpResponse->statusLine();
        if (statusLine.statusCode() != http::StatusCode::OK)
        {
            LOG_ERR("Failed to fetch preset uri[" << uriAnonym << "] with status["
                                                  << statusLine.reasonPhrase() << ']');
            FileUtil::removeFile(presetFile);
        }
        else
        {
            success = true;
            LOG_INF("Fetch of preset uri[" << uriAnonym << "] to " << presetFile << " succeeded");
            Cache::cacheConfigFile(configId, presetUri, presetStamp, presetFile);

            // delete the browsersetting json from jail
            // we only saved it to make sure cache util can copy it
            if (presetFile.ends_with("browsersetting.json"))
                FileUtil::removeFile(presetFile);

            // Extension preset .zip files unpack into a sibling directory (the layout
            // serveBrowserPresetExtensionFile expects); the zip itself is removed so the index
            // synthesis only sees the unpacked extension roots:
            if (presetFile.ends_with(".zip")) {
                auto const lastSlash = presetFile.find_last_of('/');
                auto const prevSlash = lastSlash == std::string::npos
                    ? std::string::npos : presetFile.find_last_of('/', lastSlash - 1);
                if (prevSlash != std::string::npos
                    && std::string_view(presetFile).substr(prevSlash + 1, lastSlash - prevSlash - 1)
                       == "extensions")
                {
                    // Unpack into a sibling ~new directory, then swap it over destDir with two
                    // renames (TODO: the window in which destDir does not exist is just one rename
                    // syscall, so a concurrent fileserver fetch can only race over that narrow gap
                    // rather than over the whole extract, but it can still race):
                    auto const destDir = presetFile.substr(0, presetFile.size() - 4);
                    auto const newDir = destDir + "~new";
                    auto const oldDir = destDir + "~old";
                    if (FileUtil::Stat(newDir).exists()) {
                        FileUtil::removeFile(newDir, true);
                    }
                    if (FileUtil::Stat(oldDir).exists()) {
                        FileUtil::removeFile(oldDir, true);
                    }
                    if (Unzip::extract(presetFile, newDir)) {
                        try {
                            if (FileUtil::Stat(destDir).exists()) {
                                Poco::File(destDir).renameTo(oldDir);
                            }
                            Poco::File(newDir).renameTo(destDir);
                            if (FileUtil::Stat(oldDir).exists()) {
                                FileUtil::removeFile(oldDir, true);
                            }
                            LOG_INF("Unzipped extension preset to [" << destDir << ']');
                        } catch (Poco::Exception const & e) {
                            LOG_ERR(
                                "Failed to swap unpacked extension into [" << destDir << "]: "
                                << e.displayText());
                            success = false;
                        }
                    } else {
                        LOG_ERR("Failed to unzip extension preset [" << presetFile << ']');
                        if (FileUtil::Stat(newDir).exists()) {
                            FileUtil::removeFile(newDir, true);
                        }
                        success = false;
                    }
                    FileUtil::removeFile(presetFile);
                }
            }
        }

        if (finishedCB)
            finishedCB(id, success);
    };

    httpSession->setFinishedHandler(std::move(finishedCallback));

    // Run the request on the WebServer Poll.
    httpSession->asyncRequest(request, poll);

    const std::shared_ptr<http::Response> presetHttpResponse = httpSession->response();

    if (presetFile == "browsersetting.json")
    {
        if (session == nullptr || session->getSentBrowserSetting())
            return;
        const std::string& body = presetHttpResponse->getBody();
        if (DocumentBroker::parseBrowserSettings(session, body))
            DocumentBroker::sendBrowserSetting(session);
    }

    LOG_DBG("Saving preset file to jailPath[" << presetFile << ']');
    presetHttpResponse->saveBodyToFile(presetFile);
}

bool DocumentBroker::parseBrowserSettings(const std::shared_ptr<ClientSession>& session,
                                          const std::string& responseBody)
{
    try
    {
        LOG_TRC("Parsing browsersetting json from repsonseBody[" << responseBody << ']');
        Poco::JSON::Parser parser;
        auto result = parser.parse(responseBody);
        const auto& browsersetting = result.extract<Poco::JSON::Object::Ptr>();
        if (browsersetting.isNull())
        {
            LOG_INF("browsersetting.json is empty");
            return true;
        }

        LOG_TRC("Setting _browserSettingsJSON for clientsession[" << session->getId() << ']');
        session->setBrowserSettingsJSON(browsersetting);
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Failed to parse browsersetting json["
                << responseBody << "] with error[" << exc.what()
                << "], disabling browsersetting for session[" << session->getId() << ']');
        return false;
    }
    return true;
}

#endif // !MOBILEAPP

std::string DocumentBroker::handleRenameFileCommand(std::string sessionId,
                                                    std::string newFilename)
{
    // The new name goes to the storage as the requested name, and a host is free to take it
    // literally. A name with a path separator in it then creates the folders it names and puts
    // the document in the last of them. A document name is one plain path component.
    if (!FileUtil::isPlainFileName(newFilename))
    {
        LOG_ERR("Invalid filename for rename: [" << newFilename << ']');
        return "error: cmd=renamefile kind=invalid";
    }

    if (_docState.activity() == DocumentState::Activity::Rename)
    {
        if (_renameFilename != newFilename)
            return "error: cmd=renamefile kind=conflict"; // Renaming in progress.
    }

    _renameFilename = std::move(newFilename);
    _renameSessionId = std::move(sessionId);

    if (_docState.activity() == DocumentState::Activity::None)
    {
        // We can start by saving now.
        startRenameFileCommand();
    }

    return std::string();
}

void DocumentBroker::startRenameFileCommand()
{
    ASSERT_CORRECT_THREAD();

    LOG_DBG("Starting renamefile command execution");

    if (_renameSessionId.empty() || _renameFilename.empty())
    {
        assert(!"Saving before renaming without valid filename or sessionId.");
        LOG_DBG("Error: Trying to saveBeforeRename with invalid filename ["
                << _renameFilename << "] and/or sessionId [" << _renameSessionId << "]");
        return;
    }

    // Transition.
    if (!startActivity(DocumentState::Activity::Rename))
    {
        return;
    }

    blockUI("rename"); // Prevent user interaction while we start renaming.

    const auto it = _sessions.find(_renameSessionId);
    if (it == _sessions.end())
    {
        LOG_ERR("Session [" << _renameSessionId << "] not found to save docKey [" << _docKey
                            << "] before renaming. The document will not be renamed.");
        broadcastSaveResult(false, "Renaming session not found");
        endRenameFileCommand();
        return;
    }

    constexpr bool dontTerminateEdit = false; // We will save, rename, and reload: terminate.
    constexpr bool dontSaveIfUnmodified = true;
    constexpr bool isAutosave = false;
    constexpr bool finalWrite = true;
    sendUnoSave(it->second, dontTerminateEdit, dontSaveIfUnmodified, isAutosave, finalWrite);
}

void DocumentBroker::endRenameFileCommand()
{
    LOG_DBG("Ending renamefile command execution");

    _renameSessionId.clear();
    _renameFilename.clear();

    unblockUI();

    endActivity();
}

void DocumentBroker::renameInStorage(const std::string_view reason)
{
    ASSERT_CORRECT_THREAD();

    const auto it = _sessions.find(_renameSessionId);
    if (it == _sessions.end())
    {
        LOG_ERR("Session [" << _renameSessionId << "] not found to rename docKey [" << _docKey
                            << "]. The document will not be renamed.");
        broadcastSaveResult(false, "Renaming session not found");
        endRenameFileCommand();
        return;
    }

    LOG_DBG("Renaming in storage as " << reason);
    uploadAsToStorage(it->second, /*uploadAsPath=*/std::string(), _renameFilename,
                      /*isRename=*/true, /*isExport=*/false);
}

bool DocumentBroker::updateStorageLockState(ClientSession& session, StorageBase::LockState lock,
                                            std::string& error, std::chrono::seconds timeout,
                                            SocketPoll* poller,
                                            StorageBase::LockUpdateResult::Status* status)
{
    LOG_TRC("Requesting async " << StorageBase::nameShort(lock) << "ing of [" << _docKey
                                << "] by session #" << session.getId());

    if (!session.getAuthorization().isValid())
    {
        error = "Expired authorization token";
        return false;
    }

    if (lock == StorageBase::LockState::LOCK && session.isReadOnly())
    {
        // Readonly sessions cannot lock, only editors can.
        error = "Readonly session";
        return false;
    }

    if (!_storage)
    {
        error = "Missing storage";
        return false;
    }

    const StorageBase::LockUpdateResult result = _storage->updateLockState(
        session.getAuthorization(), *_lockCtx, lock, _currentStorageAttrs, timeout, poller);

    if (status)
        *status = result.getStatus();

    return handleLockResult(session, result);
}

bool DocumentBroker::updateStorageLockStateAsync(const std::shared_ptr<ClientSession>& session,
                                                 StorageBase::LockState lock, std::string& error)
{
    LOG_TRC("Requesting async " << StorageBase::nameShort(lock) << "ing of [" << _docKey
                                << "] by session #" << session->getId());

    if (!session->getAuthorization().isValid())
    {
        error = "Expired authorization token";
        return false;
    }

    if (lock == StorageBase::LockState::LOCK && session->isReadOnly())
    {
        // Readonly sessions cannot lock, only editors can.
        error = "Readonly session";
        return false;
    }

    if (_lockStateUpdateRequest)
    {
        error = "A lock-update request is already in progress";
        return false;
    }

    // Do *not* capture the session shared_ptr, to let it close if necessary.
    // Instead, we capture a weak_ptr, which allows for graceful cleanup of closed sessions.
    StorageBase::AsyncLockStateCallback asyncLockCallback =
        [this](const StorageBase::AsyncLockUpdate& asyncLock)
    {
        if (!_lockStateUpdateRequest)
        {
            LOG_ERR("There is no asynchronous lock-state update request to process callback");
            return;
        }

        if (asyncLock.state() == StorageBase::AsyncLockUpdate::State::Running)
        {
            LOG_TRC("Async locking of [" << _docKey << "] is in progress during "
                                         << DocumentState::name(_docState.activity()));
            return;
        }

        const std::shared_ptr<ClientSession> requestingSession = _lockStateUpdateRequest->session();
        _lockStateUpdateRequest.reset(); // No longer needed.

        if (!requestingSession)
        {
            LOG_DBG("RequestingSession no longer exists");
            return;
        }

        // We have some result, look at the result status.
        handleLockResult(*requestingSession, asyncLock.result());
    };

    _lockStateUpdateRequest = std::make_unique<LockStateUpdateRequest>(lock, session);

    _storage->updateLockStateAsync(session->getAuthorization(), *_lockCtx, lock,
                                   _currentStorageAttrs, _poll, asyncLockCallback);
    return true;
}

bool DocumentBroker::handleLockResult(ClientSession& session,
                                      const StorageBase::LockUpdateResult& result)
{
    const StorageBase::LockState requestedLock = result.requestedLockState();
    const std::string& reason = result.getReason();

    switch (result.getStatus())
    {
        case StorageBase::LockUpdateResult::Status::UNSUPPORTED:
            _lockCtx->clearRetry();
            LOG_DBG("Locks on docKey [" << _docKey << "] are unsupported while trying to "
                                        << StorageBase::nameShort(requestedLock));
            return true; // Not an error.
            break;

        case StorageBase::LockUpdateResult::Status::OK:
            LOG_DBG(StorageBase::nameShort(requestedLock)
                    << "ed docKey [" << _docKey << "] successfully");
            _lockCtx->setState(requestedLock);
            return true;
            break;

        case StorageBase::LockUpdateResult::Status::UNAUTHORIZED:
        {
            _lockCtx->clearRetry();
            LOG_ERR("Failed to " << StorageBase::nameShort(requestedLock) << " docKey [" << _docKey
                                 << "]. Invalid or expired access token. Notifying client and "
                                    "invalidating the authorization token of session ["
                                 << session.getId() << "]. This session will now be read-only");
            session.invalidateAuthorizationToken();
            if (requestedLock == StorageBase::LockState::LOCK)
            {
                // If we can't unlock, we don't want to set the document to read-only mode.
                session.setLockFailed(reason);
            }
        }
        break;

        case StorageBase::LockUpdateResult::Status::TRANSIENT:
        {
            // A lock we already hold is worth keeping hold of. The host is busy,
            // not refusing us, and our lease still has most of the refresh period
            // left to run, so ask again shortly rather than taking the document
            // away from someone who is in the middle of editing it.
            if (_lockCtx->isLocked() && requestedLock == StorageBase::LockState::LOCK)
            {
                const std::chrono::seconds delay =
                    result.getRetryAfter().value_or(LockRetryDelay);
                const std::size_t failures = _lockCtx->deferRetry(delay);
                if (failures <= MaxLockRetries)
                {
                    LOG_INF("Failed to refresh the lock on docKey ["
                            << _docKey << "] with reason [" << reason << "]; attempt " << failures
                            << " of " << MaxLockRetries << ", trying again in " << delay);
                    return true; // Not an error yet.
                }

                LOG_ERR("Failed to refresh the lock on docKey ["
                        << _docKey << "] " << failures << " times, the last with reason [" << reason
                        << "]. Giving up and making session [" << session.getId()
                        << "] read-only");
            }

            [[fallthrough]];
        }

        case StorageBase::LockUpdateResult::Status::FAILED:
        {
            _lockCtx->clearRetry();
            LOG_ERR("Failed to " << StorageBase::nameShort(requestedLock) << " docKey [" << _docKey
                                 << "] with reason [" << reason
                                 << "]. Notifying client and making session [" << session.getId()
                                 << "] read-only");

            if (requestedLock == StorageBase::LockState::LOCK)
            {
                // If we can't unlock, we don't want to set the document to read-only mode.
                session.setLockFailed(reason);
            }
        }
        break;
    }

    return false;
}

bool DocumentBroker::attemptLock(ClientSession& session, std::string& failReason)
{
    return updateStorageLockState(session, StorageBase::LockState::LOCK, failReason);
}

DocumentBroker::NeedToUpload DocumentBroker::needToUploadToStorage() const
{
    const CanUpload canUpload = canUploadToStorage();
    if (canUpload != CanUpload::Yes)
    {
        // This can happen when we reject the connection (unauthorized).
        LOG_TRC("Cannot upload to storage: " << name(canUpload));
        return NeedToUpload::No;
    }

    // When destroying, we might have to force uploading if always_save_on_exit=true.
    // If unloadRequested is set, assume we will unload after uploading and exit.
    if (isUnloading() && _alwaysSaveOnExit && _saveManager.version() > 0)
    {
        if (_documentChangedInStorage)
        {
            LOG_INF("Need to upload per always_save_on_exit config while the document has a "
                    "conflict");
        }
        else
        {
            LOG_INF("Need to upload per always_save_on_exit config "
                    << (isMarkedToDestroy() ? "MarkedToDestroy" : "Unloading"));
        }

        return NeedToUpload::Yes;
    }

    if (isRefusedUpload())
    {
        LOG_TRC("Not uploading: this file was refused, waiting for a newer save");
        return NeedToUpload::No;
    }

    // Retry uploading only for retryable failures, not conflicts.
    if (!_storageManager.lastUploadSuccessful() && !_documentChangedInStorage)
    {
        LOG_DBG("Uploading to storage as last attempt had failed");
        return NeedToUpload::Yes;
    }

    // Finally, see if we have a newer version than storage.
    if (isStorageOutdated())
    {
        if (_documentChangedInStorage
            && (!_storageManager.lastUploadSuccessful() || _documentChangedInStorageByCollab))
        {
            // Our last upload was refused (or a /cool/collab client uploaded its
            // own version) and storage has moved on, so the two versions have
            // genuinely diverged and the user has been asked which one to keep.
            // Sending ours again before they answer would decide it for them.
            // Their answer comes back as a forced upload, which does not pass
            // through here.
            //
            // A conflict found any other way - a peer joining a document whose
            // timestamp moved, say - leaves our uploads working: giving up on
            // them would mean the next edit is silently never stored.
            LOG_TRC(
                "Not uploading: "
                << (_documentChangedInStorageByCollab
                    ? "a /cool/collab client uploaded its own version"
                    : "our last upload was refused")
                << " and the conflict is unresolved");
            return NeedToUpload::No;
        }

        return NeedToUpload::Yes; // Timestamp changed, upload.
    }

    return NeedToUpload::No; // No reason to upload, seems up-to-date.
}

bool DocumentBroker::isRefusedUpload() const
{
    if (!_storage || _refusedUploadFileTime == std::chrono::system_clock::time_point())
    {
        return false;
    }

    const auto st = FileUtil::Stat(_storage->getRootFilePathUploading());
    return st.exists() && st.modifiedTimepoint() <= _refusedUploadFileTime;
}

bool DocumentBroker::isStorageOutdated() const
{
    if (!_storage)
    {
        return false;
    }

    // Get the modified-time of the file on disk.
    const auto st = FileUtil::Stat(_storage->getRootFilePathUploading());
    if (!st.exists())
    {
        LOG_TRC("File to upload to storage [" << _storage->getRootFilePathUploading()
                                              << "] does not exist");
        return false;
    }

    const std::chrono::system_clock::time_point currentModifiedTime = st.modifiedTimepoint();
    const std::chrono::system_clock::time_point lastModifiedTime =
        _storageManager.getLastUploadedFileModifiedLocalTime();

    LOG_TRC("File to upload to storage ["
            << _storage->getRootFilePathUploading() << "] was modified at " << currentModifiedTime
            << " and the last uploaded file was modified at " << lastModifiedTime << ", which are "
            << (currentModifiedTime == lastModifiedTime ? "identical" : "different"));

    if (Util::isDebugEnabled() && _storageManager.getLastUploadedFileModifiedLocalTime() !=
                                      _saveManager.getLastModifiedLocalTime())
    {
        const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
        LOG_ERR("StorageManager's lastModifiedTime ["
                << Util::getTimeForLog(now, _storageManager.getLastUploadedFileModifiedLocalTime())
                << "] doesn't match that of SaveManager's ["
                << Util::getTimeForLog(now, _saveManager.getLastModifiedLocalTime())
                << "]. File lastModifiedTime: [" << Util::getTimeForLog(now, currentModifiedTime)
                << ']');
    }

    // Compare to the last uploaded file's modified-time.
    return currentModifiedTime != lastModifiedTime;
}

bool DocumentBroker::isSavedFileNew() const
{
    if (!_storage)
        return false;

    // On a mobile app the engine writes the user's own file. Otherwise the kit renames the file it
    // wrote for upload, and the rename keeps the modified time.
    const FileUtil::Stat st(Util::isMobileApp() ? _storage->getRootFilePath()
                                                : _storage->getRootFilePathToUpload());
    return st.exists() &&
           st.modifiedTimepoint() != _storageManager.getLastUploadedFileModifiedLocalTime();
}

bool DocumentBroker::isNextSaveAutosave() const
{
    return _nextStorageAttrs.isAutosave();
}

bool DocumentBroker::skipEarlierSaveResult(const std::string& sessionId, bool replaced)
{
    ASSERT_CORRECT_THREAD();

    if (_savesWaitingInKit == 0 && !replaced)
        return false;

    LOG_DBG("Save result for docKey [" << _docKey << "] of session [" << sessionId
                                       << "] is followed by " << _savesWaitingInKit << " more");
    if (_savesWaitingInKit > 0)
        --_savesWaitingInKit;

    addSessionOfSkippedSave(sessionId);
    return true;
}

void DocumentBroker::addSessionOfSkippedSave(const std::string& sessionId)
{
    if (!sessionId.empty() &&
        std::find(_sessionsOfSkippedSaves.begin(), _sessionsOfSkippedSaves.end(), sessionId) ==
            _sessionsOfSkippedSaves.end())
        _sessionsOfSkippedSaves.push_back(sessionId);
}

void DocumentBroker::clearSavesWaitingInKit()
{
    ASSERT_CORRECT_THREAD();

    _savesWaitingInKit = 0;
    _sessionsOfSkippedSaves.clear();
}

void DocumentBroker::sendSaveResultToSkippedSessions(const std::string& message,
                                                     const std::string& exceptSessionId)
{
    ASSERT_CORRECT_THREAD();

    const std::vector<std::string> sessionIds = std::move(_sessionsOfSkippedSaves);
    _sessionsOfSkippedSaves.clear();
    for (const std::string& sessionId : sessionIds)
    {
        if (sessionId == exceptSessionId)
            continue;

        const auto it = _sessions.find(sessionId);
        if (it == _sessions.end())
            continue;

        LOG_DBG("Sending the result of the last save to session [" << sessionId << ']');
        it->second->enqueueSendMessage(std::make_shared<Message>(message, Message::Dir::Out));
    }
}

void DocumentBroker::handleSaveResponse(const std::shared_ptr<ClientSession>& session,
                                        const Poco::JSON::Object::Ptr& json)
{
    ASSERT_CORRECT_THREAD();

    const SaveResult::Result saveResult = SaveResult::parse(json);
    bool wroteNewVersion = saveResult.outcome == SaveResult::Outcome::Saved;
    const bool upToDate = saveResult.outcome != SaveResult::Outcome::Failed;
    if (saveResult.outcome == SaveResult::Outcome::Unknown)
    {
        // Core ran the save without saying whether it wrote the document, so the file tells: a new
        // version has a modified time other than that of the file last uploaded.
        wroteNewVersion = isSavedFileNew();
        LOG_DBG("Save result from Core has no outcome, and the file on disk is "
                << (wroteNewVersion ? "" : "not ") << "a new version");
    }

    // wasModified is only set when LOKit saves the document.
    // If the document was modified before saving, it would
    // be true. Otherwise, it's false. Meaningful when forced
    // saving (i.e. dontSaveIfUnmodified=false), otherwise
    // result is blank in that case and we can't know if
    // the document saved was modified or not.
    if (json->has("wasModified"))
    {
        // If Core reports the modified state before saving,
        // use it to report to the Storage with more confidence.
        const bool wasModified = (json->get("wasModified").toString() == "true");
        LOG_DBG("Core reported that the file was " << (wasModified ? "" : "not ")
                                                   << "modified before saving");
        _nextStorageAttrs.setUserModified(wasModified);
    }

    // Update the storage attributes to capture what's
    // new and applies to this new version and reset the next.
    // These are the attributes of the version to be uploaded.
    // Note: these are owned by us and this is thread-safe.
    _currentStorageAttrs.merge(_nextStorageAttrs);
    _nextStorageAttrs.reset();

    // Record that we got a response to avoid timing out on saving.
    _saveManager.setLastSaveResult(upToDate, /*newVersion=*/wroteNewVersion);

#if !MOBILEAPP
    // The file on disk now holds the security label changes made before the save was asked for.
    if (upToDate)
        _labelGenerationSaved = _labelGenerationInSave;
#endif

    if (!upToDate)
        _anySaveEverFailed = true;

    if (wroteNewVersion)
        LOG_DBG("Save result from Core: saved (during " << DocumentState::name(_docState.activity())
                                                        << ") in "
                                                        << _saveManager.lastSaveDuration());
    else if (upToDate)
        LOG_DBG("Save result from Core: unmodified (during "
                << DocumentState::name(_docState.activity()) << ") in "
                << _saveManager.lastSaveDuration());
    else // Failure with error.
        LOG_WRN("Save result from Core (failure): " << saveResult.text << " (during "
                                                    << DocumentState::name(_docState.activity())
                                                    << ") in " << _saveManager.lastSaveDuration());

    if constexpr (Util::isMobileAppBuild())
    {
        // The apps have no jail: the kit saved directly to the user's file.
        if (wroteNewVersion && _storage)
        {
            const bool isAutosave =
                json->has("isAutosave") && json->get("isAutosave").toString() == "true";
            versioning::snapshot(_storage->getRootFilePath(),
                                 /*bypassMergeWindow=*/!isAutosave);
        }
    }
    else
    {
        // Create the 'upload' file regardless of success or failure,
        // because we don't know if the last upload worked or not.
        // DocBroker will have to decide to upload or skip.
        const std::string oldName = _storage->getRootFilePathToUpload();
        if (FileUtil::Stat(oldName).exists())
        {
            if (_quarantine && Quarantine::isEnabled())
            {
                // Quarantine the file before renaming, if it exists.
                LOG_DBG("Quarantining the old file after saving: " << oldName);
                _quarantine->quarantineFile(oldName);
            }

            // A running upload sends the file that this save replaces. Keep its hash, in case the
            // upload gets no clear answer and storage has to be compared with what it sent.
#if !MOBILEAPP
            const bool keepSentHash = !FilePlugin::isEnabled();
#else
            constexpr bool keepSentHash = true;
#endif
            const std::string newName = _storage->getRootFilePathUploading();
            if (keepSentHash && isAsyncUploading() && _uploadRequest &&
                _uploadRequest->isPutFile() && _uploadRequest->sentFileHash().empty() &&
                FileUtil::Stat(newName).exists())
            {
                _uploadRequest->setSentFileHash(FileUtil::sha256Base64(newName));
            }

            // Rename even if no new save, in case we have an older version.
            if (renameInJail(oldName, newName))
                renameThumbnailsForUpload(wroteNewVersion);
        }
    }

    if (Util::isMobileApp())
    {
        // The engine writes the user's own file here, so the file's new modified time is the
        // document's new time in storage.
        if (wroteNewVersion)
        {
            const std::string modifiedTime = Util::getIso8601FracformatTime(
                FileUtil::Stat(_storage->getRootFilePath()).modifiedTimepoint());
            _storage->setLastModifiedTime(modifiedTime);
            _storageManager.setLastModifiedServerTimeString(modifiedTime);
            LOG_DBG("Saved docKey [" << _docKey << "], whose time in storage is now "
                                     << _storageManager.getLastModifiedServerTimeString());
        }
    }

    const bool wasBackgroundSave =
        json->has("background") && json->get("background").toString() == "true";

    const bool backgroundSaveFailed = wasBackgroundSave && !upToDate;
#if !MOBILEAPP
    if (backgroundSaveFailed)
        Admin::instance().addSaveError(AdminModel::BgSaveErrorName);
    else if (!upToDate)
        countSaveError(AdminModel::SaveError::CORE);
#endif

    // A background save can be aborted while running (for example an
    // interactive dialog appeared in the child).
    // Before uploading possibly half-done save - fall back to an ordinary
    // foreground save first and upload its result.
    if (backgroundSaveFailed && sendUnoSave(session, /*dontTerminateEdit=*/true,
                                            /*dontSaveIfUnmodified=*/false,
                                            /*isAutosave=*/false, /*finalWrite=*/false))
    {
        LOG_DBG("Background save of docKey [" << _docKey
                                              << "] failed; retrying as a foreground save");
        return;
    }

    // Let the clients know of any save failures.
    if (!upToDate)
    {
        LOG_INF("Failed to save docKey [" << _docKey
                                          << "] as .uno:Save has failed in COKit. Notifying clients");
#if defined(QTAPP) || defined(_WIN32)
        // The desktop apps' page prompts from the save result itself, with Save As; the
        // storage error would put a second dialog over it.
        const bool pagePrompts = Util::isMobileApp();
#else
        const bool pagePrompts = false;
#endif
        if (!pagePrompts)
            session->sendTextFrameAndLogError(
                COOLProtocol::buildErrorFrame("storage", "savefailed", saveResult.text));
        broadcastSaveResult(false, "Could not save the document");
        _forceUploadAfterSave = false;
        _forceUploadOfSavedFile = false;
    }

    checkAndUploadToStorage(session, /*justSaved=*/upToDate);
}

// This is called when either we just got save response, or,
// there was nothing to save and want to check for uploading.
void DocumentBroker::onTokenRefreshed(const std::shared_ptr<ClientSession>& session)
{
    ASSERT_CORRECT_THREAD();
    assert(session && "Expected a valid session for onTokenRefreshed");

    if (!_storageManager.lastUploadSuccessful())
    {
        LOG_INF("Token refreshed for session [" << session->getId() << "] on docKey [" << _docKey
                                                << "]. Retrying upload");
        checkAndUploadToStorage(session, /*justSaved=*/false);
    }
    else
    {
        LOG_INF("Token refreshed for session [" << session->getId() << "] on docKey [" << _docKey
                                                << "] but no upload needs retrying");
    }
}

void DocumentBroker::retryFailedUpload()
{
    if (!isAsyncUploading() && !_storageManager.lastUploadSuccessful() &&
        needToUploadToStorage() != NeedToUpload::No)
    {
        // Retry uploading, if the last one failed and we can try again.
        const auto session = getWriteableSession();
        if (session && canUploadWith(*session))
        {
            checkAndUploadToStorage(session, /*justSaved=*/false);
        }
    }
}

void DocumentBroker::checkAndUploadToStorage(const std::shared_ptr<ClientSession>& session,
                                             bool justSaved)
{
    ASSERT_CORRECT_THREAD();

    const std::string sessionId = session->getId();
    LOG_TRC("checkAndUploadToStorage with session [" << sessionId << "], justSaved: " << justSaved);

    // See if we have anything to upload.
    const NeedToUpload needToUploadState = needToUploadToStorage();

    LOG_TRC("checkAndUploadToStorage with session ["
            << sessionId << "], justSaved: " << justSaved
            << ", activity: " << DocumentState::name(_docState.activity())
            << ", needToUpload: " << name(needToUploadState));

    // Handle activity-specific logic.
    switch (_docState.activity())
    {
        case DocumentState::Activity::Rename:
        {
            // If we have nothing to upload, do the rename now.
            if (needToUploadState == NeedToUpload::No)
            {
                renameInStorage("there is no new version to upload first");
                return;
            }
        }
        break;

        case DocumentState::Activity::Save:
        {
            // Done saving.
            endActivity();
        }
        break;

        case DocumentState::Activity::SyncFileTimestamp:
        {
            // A fresh save replaces the pending CheckFileInfo: end the activity and upload the new
            // version.
            if (_checkFileInfo)
            {
                LOG_TRC("Deferring upload: CheckFileInfo in flight during "
                        "Activity::SyncFileTimestamp");
                if (justSaved && _forceUploadAfterSave)
                    _forceUploadOfSavedFile = true;
                return;
            }
            endActivity();
        }
        break;

#if !MOBILEAPP && !WASMAPP
        case DocumentState::Activity::SwitchingToOffline:
        {
            // If we have nothing to upload, do the switching now.
            if (needToUploadState == NeedToUpload::No)
            {
                switchToOffline();
                return;
            }
        }
        break;
#endif // !MOBILEAPP && !WASMAPP

        default:
        break;
    }

    if (!Util::isMobileApp())
    {
        // Avoid multiple uploads during unloading if we know we need to save a new version.
        const bool unloading = isUnloading();
        const bool modified =
            justSaved ? haveModifyActivityAfterSaveRequest() : needToSaveToDisk() != NeedToSave::No;

        if (modified && unloading)
        {
            // We are unloading but have possible modifications. Save again (done in poll).
            LOG_DBG(
                "Document [" << getDocKey()
                             << "] is unloading, but was possibly modified during saving. Skipping "
                                "upload to save again before unloading");

            assert(canSaveToDisk() == CanSave::Yes && "Cannot save to disk");
            return;
        }
    }

    if (_forceUploadAfterSave && (justSaved || _forceUploadOfSavedFile))
    {
        _forceUploadAfterSave = false;
        _forceUploadOfSavedFile = false;
        uploadToStorage(session, /*force=*/true);
    }
    else if (needToUploadState != NeedToUpload::No)
    {
        uploadToStorage(session, /*force=*/false);
    }
    else if (_documentChangedInStorage
             && (!_storageManager.lastUploadSuccessful() || _documentChangedInStorageByCollab))
    {
        // We are holding back because the versions have diverged and the user
        // has not said which to keep. Saying nothing would have them save, be
        // told it worked, and find later that storage never had it, so put the
        // question back to them instead.
        LOG_INF("Not uploading [" << _docKey
                                  << "]: the conflict with storage is unresolved. Asking again");
        handleDocumentConflict("Document changed in storage.\nThe copy in storage is not the one "
                               "you are editing; choose which to keep.");
    }
    else if (!isAsyncUploading())
    {
        // The removed sessions that waited for the save are disconnected now.
        LOG_TRC("Nothing to upload, disconnecting removed sessions");
        disconnectRemovedSessions();
    }
}

void DocumentBroker::uploadToStorage(const std::shared_ptr<ClientSession>& session, bool force)
{
    ASSERT_CORRECT_THREAD();

    LOG_TRC("uploadToStorage [" << session->getId() << "]: " << (force ? "" : "not") << " forced");

    // Upload immediately if forced or had no failures. Otherwise, throttle (on failure). While an
    // upload runs, the file waits for that upload to end, whatever the throttle.
    if (force || _storageManager.lastUploadSuccessful() || isAsyncUploading() ||
        _storageManager.canUploadNow(isUnloading()))
    {
        constexpr bool isRename = false;
        constexpr bool isExport = false;
        uploadToStorageInternal(session, /*saveAsPath*/ std::string(),
                                /*saveAsFilename*/ std::string(), isRename, isExport, force);
    }
    else
    {
        // The file waits for the retry, or for the next upload that succeeds.
        LOG_DBG("Last upload had failed and it's only been "
                << _storageManager.timeSinceLastUploadResponse()
                << " since. Min time between uploads: " << _storageManager.minTimeBetweenUploads());
        _uploadWaiting = true;
    }
}

void DocumentBroker::saveAndForceUploadToStorage(const std::shared_ptr<ClientSession>& session)
{
    ASSERT_CORRECT_THREAD();

    // A save that is already running writes the file to upload.
    const bool canSave = session->isWritable() && session->isEditable();
    if (canSave &&
        (_docState.activity() == DocumentState::Activity::Save ||
         sendUnoSave(session, /*dontTerminateEdit=*/true, /*dontSaveIfUnmodified=*/false)))
    {
        LOG_DBG("Will upload docKey [" << _docKey << "] with force after saving");
        _forceUploadAfterSave = true;
        return;
    }

    LOG_DBG("Cannot save docKey [" << _docKey << "], uploading the last saved file with force");
    uploadToStorage(session, /*force=*/true);
}

void DocumentBroker::uploadAsToStorage(const std::shared_ptr<ClientSession>& session,
                                       const std::string& uploadAsPath,
                                       const std::string& uploadAsFilename, const bool isRename,
                                       const bool isExport)
{
    ASSERT_CORRECT_THREAD();

    uploadToStorageInternal(session, uploadAsPath, uploadAsFilename, isRename, isExport, /*force=*/false);
}

void DocumentBroker::uploadAfterLoadingTemplate(const std::shared_ptr<ClientSession>& session)
{
    LOG_ASSERT_MSG(session, "Must have a valid ClientSession");

    if (!Util::isMobileApp())
    {
        // Create the 'upload' file as it gets created only when
        // handling .uno:Save, which isn't issued for templates
        // (save is done in Kit right after loading a template).
        const std::string oldName = _storage->getRootFilePathToUpload();
        const std::string newName = _storage->getRootFilePathUploading();
        // It's not an error if there was no file to rename, when the document isn't modified.
        if (renameInJail(oldName, newName))
            renameThumbnailsForUpload(/*wroteNewVersion=*/true);
    }

    uploadToStorage(session, /*force=*/false);
}

bool DocumentBroker::renameInJail([[maybe_unused]] const std::string& oldName,
                                  [[maybe_unused]] const std::string& newName) const
{
#if !MOBILEAPP
    if (FileUtil::renameLocalFileInJail(COOLWSD::EnableMountNamespaces, getJailRoot(), oldName,
                                        newName))
    {
        LOG_TRC("Renamed [" << oldName << "] to [" << newName << ']');
        return true;
    }
#endif // !MOBILEAPP
    return false;
}

void DocumentBroker::renameThumbnailsForUpload([[maybe_unused]] const bool wroteNewVersion)
{
#if !MOBILEAPP
    // Thumbnails are rendered only for the sizes a WOPI host lists, so only a server has them.
    // A new version makes the images of the save before out of date, so they go first. Without
    // one, the .uploading copy is still the document those images show, and they stay for the
    // upload that retries it.
    const std::string uploading = _storage->getRootFilePathUploading();
    if (wroteNewVersion)
    {
        const std::string jailRoot = getJailRoot();
        for (const std::string& size : Thumbnail::listSizes(uploading))
        {
            FileUtil::removeLocalFileInJail(COOLWSD::EnableMountNamespaces, jailRoot,
                                            Thumbnail::filePath(uploading, size));
        }
    }

    const std::string toUpload = _storage->getRootFilePathToUpload();
    for (const std::string& size : Thumbnail::listSizes(toUpload))
    {
        renameInJail(Thumbnail::filePath(toUpload, size), Thumbnail::filePath(uploading, size));
    }
#endif // !MOBILEAPP
}

std::vector<DocumentBroker::UploadedThumbnail>
DocumentBroker::listThumbnails([[maybe_unused]] const std::string& basePath)
{
    std::vector<UploadedThumbnail> thumbnails;
#if !MOBILEAPP
    // Thumbnails are rendered only for the sizes a WOPI host lists, so only a server has them.
    for (const std::string& size : Thumbnail::listSizes(basePath))
    {
        const std::string path = Thumbnail::filePath(basePath, size);
        const FileUtil::Stat stat(path);
        thumbnails.push_back(UploadedThumbnail{ path, stat.inodeNumber(), stat.modifiedTimeUs() });
    }
#endif // !MOBILEAPP

    return thumbnails;
}

void DocumentBroker::removeThumbnails(
    [[maybe_unused]] const std::vector<UploadedThumbnail>& thumbnails) const
{
#if !MOBILEAPP
    const std::string jailRoot = getJailRoot();
    for (const UploadedThumbnail& thumbnail : thumbnails)
    {
        const FileUtil::Stat stat(thumbnail.path);
        if (!stat.exists())
            continue;

        // A file with another inode or modified time is the image of a later save.
        if (stat.inodeNumber() != thumbnail.inode ||
            stat.modifiedTimeUs() != thumbnail.modifiedTimeUs)
        {
            LOG_DBG("The thumbnail [" << thumbnail.path << "] is of a newer save and stays");
            continue;
        }

        FileUtil::removeLocalFileInJail(COOLWSD::EnableMountNamespaces, jailRoot, thumbnail.path);
    }
#endif // !MOBILEAPP
}

void DocumentBroker::uploadToStorageInternal(const std::shared_ptr<ClientSession>& session,
                                             const std::string& saveAsPath,
                                             const std::string& saveAsFilename, const bool isRename,
                                             const bool isExport, const bool force)
{
    ASSERT_CORRECT_THREAD();
    LOG_ASSERT_MSG(session, "Must have a valid ClientSession");

    const std::string sessionId = session->getId();
    if (!session->isEditable())
    {
        LOG_WRN("Session [" << sessionId << "] is read-only and cannot upload docKey [" << _docKey
                            << ']');
        return;
    }

    // An expired or rejected token gets one last upload. After that failed, it gets no more.
    if (_lastResortUploadFailed && !session->getAuthorization().isValid())
    {
        LOG_WRN("Session [" << sessionId << "] has an expired access token, which already failed "
                            "to upload docKey [" << _docKey << "]. Not uploading again");
        return;
    }

    LOG_DBG("Uploading to storage docKey [" << _docKey << "] for session [" << sessionId
                                            << "]. Force: " << force);

    const bool isSaveAs = !saveAsPath.empty();
    const std::string uri = isSaveAs ? saveAsPath : session->getPublicUri().toString();

    // Map the FileId from the docKey to the new filename to anonymize the new filename as the FileId.
    const std::string newFilename = Uri::getFilenameFromURL(uri);
    if (Anonymizer::enabled())
    {
        const std::string fileId = Uri::getFilenameFromURL(Uri::decode(_docKey));
        LOG_DBG("New filename [" << Anonymizer::anonymizeUrl(newFilename)
                                 << "] will be known by its fileId [" << fileId << ']');

        Anonymizer::mapAnonymized(newFilename, fileId);
    }

    if (!_storage)
    {
        LOG_WRN("Expected to have a valid Storage instance, but doesn't have one");
        return;
    }

    // Storage takes one upload at a time, so nothing is uploaded while an upload runs, and the
    // record of the running upload stays as it is. The document and a rename wait for that upload
    // to end. The view of a Save As or an export is told that it failed, so it can try again.
    const bool isDocument = !isSaveAs && !isRename && !isExport;
    if (isAsyncUploading())
    {
        LOG_DBG("Not uploading docKey [" << _docKey << "] for session [" << sessionId
                                         << "] while another upload is in progress");
        if (isDocument)
        {
            _uploadWaiting = true;
            _uploadWaitingForced = _uploadWaitingForced || force;
        }
        else if (isSaveAs)
        {
            removeThumbnails(listThumbnails(saveAsPath));
            session->sendTextFrameAndLogError("error: cmd=storage kind=saveasfailed");
        }

        return;
    }

    if (isDocument)
    {
        // An upload of the document takes the newest saved file, so no upload waits any more.
        clearWaitingUpload();
#if !MOBILEAPP
        _labelGenerationUploading = _labelGenerationSaved;
#endif
    }

    const std::string uriAnonym = Anonymizer::anonymizeUrl(uri);

    // If the file timestamp hasn't changed, skip uploading.
    const std::chrono::system_clock::time_point newFileModifiedTime
        = FileUtil::Stat(_storage->getRootFilePathUploading()).modifiedTimepoint();
    if (!isSaveAs && newFileModifiedTime == _saveManager.getLastModifiedLocalTime() && !isRename &&
        !force)
    {
        // We can end up here when an earlier upload attempt had failed because
        // of a connection failure. In that case, _storageManger.lastUploadSuccessful()
        // will be false (see below: _storageManager.setLastUploadResult()), so
        // needToUploadToStorage() will return true. However, since there are no
        // new document saves, the timestamps will match. Instead of skipping uploading,
        // which would leave the lastUplaodSuccessful() as false permanently, we upload.
        const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
        LOG_WRN("Uploading to URI ["
                << uriAnonym << "] with docKey [" << _docKey
                << "] even though it's unnecessary as the file lastModifiedTime [].  File "
                   "lastModifiedTime ["
                << Util::getTimeForLog(now, newFileModifiedTime)
                << "] is identical to the SaveManager's ["
                << Util::getTimeForLog(now, _saveManager.getLastModifiedLocalTime())
                << "]. StorageManager's lastModifiedTime ["
                << Util::getTimeForLog(now, _storageManager.getLastUploadedFileModifiedLocalTime())
                << ']');
    }

    LOG_DBG("Uploading [" << _docKey << "] after saving to URI [" << uriAnonym << ']');

    // The thumbnails that go with the file. A rename and an export send none.
    std::vector<UploadedThumbnail> thumbnails;
    if (!isRename && !isExport)
        thumbnails = listThumbnails(isSaveAs ? saveAsPath : _storage->getRootFilePathUploading());

    _uploadRequest = std::make_unique<UploadRequest>(uriAnonym, newFileModifiedTime, session,
                                                     isSaveAs, std::move(thumbnails), isExport,
                                                     isRename);

    StorageBase::AsyncUploadCallback asyncUploadCallback =
        [this](const StorageBase::AsyncUpload& asyncUp)
    {
        ASSERT_CORRECT_THREAD();

        // asyncUploadCallback called twice, 2nd time with onHandshakeFail/callOnConnectFail
        if (!_uploadRequest)
        {
            LOG_WRN("Expected to have a valid UploadRequest instance");
            return;
        }

        switch (asyncUp.state())
        {
            case StorageBase::AsyncUpload::State::Running:
                LOG_TRC("Async upload of [" << _docKey << "] is in progress during "
                                            << DocumentState::name(_docState.activity()));
                return;

            case StorageBase::AsyncUpload::State::Complete:
            {
                LOG_TRC("Finished uploading [" << _docKey << "] during "
                                               << DocumentState::name(_docState.activity())
                                               << ", processing results.");
                _uploadRequest->setComplete();
                return handleUploadToStorageResponse(asyncUp.result());
            }

            case StorageBase::AsyncUpload::State::None: // Unexpected: fallback.
            case StorageBase::AsyncUpload::State::Error:
                _uploadRequest->setComplete();
                cleanUpAfterFailedUpload();
                broadcastSaveResult(false, "Could not upload document to storage",
                                    asyncUp.result().getReason());
                // [[fallthrough]]
        }

        LOG_WRN("Failed to upload [" << _docKey << "] asynchronously. "
                                     << DocumentState::name(_docState.activity())
                                     << ", reason: " << asyncUp.result().getReason());
        _storageManager.setLastUploadResult(false);

        // Keep the attributes for the retry, as when the host fails the upload.
        _currentStorageAttrs.merge(_lastStorageAttrs);
        _lastStorageAttrs.reset();

        switch (_docState.activity())
        {
            case DocumentState::Activity::Rename:
            {
                LOG_DBG("Failed to renameFile because uploading post-save failed.");
                const std::string renameSessionId = _renameSessionId;
                endRenameFileCommand();

                auto it = _sessions.find(renameSessionId);
                if (it != _sessions.end() && it->second)
                    it->second->sendTextFrameAndLogError("error: cmd=renamefile kind=failed");
            }
            break;

#if !MOBILEAPP && !WASMAPP
            case DocumentState::Activity::SwitchingToOffline:
            {
                LOG_DBG("Failed to switch to Offline because uploading post-save failed");
                endSwitchingToOffline();
                //TODO: Send error to the user.
            }
            break;
#endif // !MOBILEAPP && !WASMAPP

            default:
                reportUploadToStorageFailed();
            break;
        }
    };

    _lastStorageAttrs = _currentStorageAttrs;
    _currentStorageAttrs.reset();

    // Once set, isUnloading shouldn't be unset.
    _lastStorageAttrs.setIsExitSave(isUnloading());

    if (force)
    {
        // Don't reset the force flag if it was set
        // (which would imply we failed to upload).
        _lastStorageAttrs.setForced(true);
    }

    _nextStorageAttrs.reset();

    // A token that has expired, or that the host has rejected, is still the only one this
    // session has. Send it anyway, as the last way left to store the document.
    _lastResortUpload = !session->getAuthorization().isValid();
    if (_lastResortUpload)
    {
        LOG_WRN("Uploading docKey [" << _docKey << "] with the expired access token of session ["
                                     << sessionId << "] as a last resort");
    }

    _storageManager.markLastUploadRequestTime();
    const std::size_t size = _storage->uploadLocalFileToStorageAsync(
        _lastResortUpload ? session->getAuthorization().withExpiredCredential()
                          : session->getAuthorization(),
        *_lockCtx, saveAsPath, saveAsFilename, isRename, _lastStorageAttrs, _poll,
        asyncUploadCallback);

    _storageManager.setSizeAsUploaded(size);
}

bool DocumentBroker::uploadSavedDuringUpload()
{
    ASSERT_CORRECT_THREAD();

    // A save whose upload could not start left its file waiting. The record of it is used once.
    // A forced upload goes up as it is. Any other goes up only when needToUploadToStorage allows
    // it, which excludes an unresolved conflict and a refusal by the host.
    if (!_uploadWaiting)
        return false;

    const bool force = _uploadWaitingForced;
    clearWaitingUpload();
    if (!isStorageOutdated())
        return false;

    if (!force && needToUploadToStorage() == NeedToUpload::No)
        return false;

    // A session removed while the upload ran saved the document as it closed, and can upload it.
    const std::shared_ptr<ClientSession> session = getWriteableSession();
    if (!session || !session->isEditable())
        return false;

    LOG_DBG("Uploading docKey [" << _docKey << "] again, as it was saved during the upload"
                                 << (force ? ", forced" : ""));
    // A request with another start time is a new upload, and its own result handler has dealt
    // with it, or will.
    const std::chrono::steady_clock::time_point lastStartTime = _uploadRequest->startTime();
    uploadToStorage(session, force);
    return _uploadRequest && _uploadRequest->startTime() != lastStartTime;
}

void DocumentBroker::continueActivityAfterUpload()
{
    ASSERT_CORRECT_THREAD();

    // Handle activity-specific logic.
    switch (_docState.activity())
    {
        case DocumentState::Activity::Rename:
            renameInStorage("we just finished pending upload");
            break;

#if !MOBILEAPP && !WASMAPP
        case DocumentState::Activity::SwitchingToOffline:
        {
            switchToOffline();
        }
        break;
#endif // !MOBILEAPP && !WASMAPP

        default:
        {
            // Check stop conditions.
        }
        break;
    }
}

namespace
{
std::string withoutAccessToken(const std::string& url)
{
    Poco::URI uri(url);
    Poco::URI::QueryParameters queryParams = uri.getQueryParameters();
    queryParams.erase(std::remove_if(queryParams.begin(), queryParams.end(),
                                     [](const std::pair<std::string, std::string>& pair)
                                     { return pair.first == "access_token"; }),
                      queryParams.end());
    uri.setQueryParameters(queryParams);
    return uri.toString();
}
} // namespace

void DocumentBroker::handleUploadToStorageSuccessful(const StorageBase::UploadResult& uploadResult)
{
    ASSERT_CORRECT_THREAD();

    assert(_uploadRequest && "Expected to have a valid UploadRequest instance");
    LOG_DBG("Last upload result: OK");

    // The host has these thumbnails now.
    removeThumbnails(_uploadRequest->thumbnails());

    if (const auto session = _uploadRequest->session())
    {
        session->resetTokenRefreshAttempts();
    }

#if !MOBILEAPP
    WopiStorage* wopiStorage = dynamic_cast<WopiStorage*>(_storage.get());
    if (wopiStorage != nullptr)
        Admin::instance().setDocWopiUploadDuration(_docKey, wopiStorage->getWopiSaveDuration());
#endif

    if (!_uploadRequest->isSaveAs() && !_uploadRequest->isRename())
    {
#if !MOBILEAPP
        // The host has the latest security label now, and may have changed who can access the
        // document with it. An export leaves the document on the host as it was. Only a WOPI
        // host decides access.
        if (wopiStorage != nullptr && !_uploadRequest->isExport() &&
            _labelGenerationUploading > _labelGenerationChecked)
        {
            _labelGenerationChecked = _labelGenerationUploading;
            if (_labelGenerationUploading == _labelGenerationRemoved)
            {
                // The host stores the document without a label now, which takes no access away.
                LOG_INF("Uploaded the removal of the security label of docKey [" << _docKey << ']');
                _accessChecks.clear();
            }
            else
                startAccessChecks();

            // The plugin judges the document as stored now, which keeps the protection of an
            // earlier label after a removal. Answers about the document stored before are dropped.
            withdrawFilePluginRechecks();
            // On the next pass of the poll loop, where removing a session is safe.
            _poll->addCallback([this]() { recheckUsersWithFilePlugin(); });
        }
#endif

        // Saved and stored; update flags.
        _saveManager.setLastModifiedLocalTime(_uploadRequest->newFileModifiedLocalTime());

        // Save the storage timestamp.
        _storageManager.setLastModifiedServerTimeString(_storage->getLastModifiedTime());

        // Set the timestamp of the file we uploaded, to detect changes.
        _storageManager.setLastUploadedFileModifiedLocalTime(
            _uploadRequest->newFileModifiedLocalTime());

        // After a successful save, we are sure that document in the storage is same as ours
        _documentChangedInStorage = false;
        _documentChangedInStorageByCollab = false;

        // Reset the storage attributes; They've been used and we can discard them.
        _lastStorageAttrs.reset();

        LOG_DBG("Uploaded docKey ["
                << _docKey << "] to URI [" << _uploadRequest->uriAnonym()
                << "] and updated timestamps. Document modified timestamp: "
                << _storageManager.getLastModifiedServerTimeString()
                << ", newFileModifiedTime: " << _uploadRequest->newFileModifiedLocalTime()
                << ". Current Activity: " << DocumentState::name(_docState.activity()));

        // Resume polling.
        _poll->wakeup();
    }
    else if (_uploadRequest->isRename())
    {
        endRenameFileCommand();

        // encode the name
        const std::string& filename = uploadResult.getSaveAsName();
        const std::string url = withoutAccessToken(uploadResult.getSaveAsUrl());
        std::string encodedName = Uri::encode(filename);
        std::ostringstream oss;
        oss << "renamefile: " "filename=" << encodedName << " url=" << url;
        broadcastMessage(oss.str());
        broadcastMessage("close: reloadafterrename");
    }
    else
    {
        // normalize the url (mainly to " " -> "%20")
        const std::string url = Poco::URI(uploadResult.getSaveAsUrl()).toString();

        const std::string& filename = uploadResult.getSaveAsName();

        // encode the name
        std::string encodedName;
        Poco::URI::encode(filename, "", encodedName);
        const std::string filenameAnonym = Anonymizer::anonymizeUrl(filename);

        const auto session = _uploadRequest->session();
        if (session)
        {
            LOG_DBG("Uploaded SaveAs docKey [" << _docKey << "] to URI ["
                                               << Anonymizer::anonymizeUrl(url) << "] with name ["
                                               << filenameAnonym << "] successfully.");

            std::ostringstream oss;
            oss << (_uploadRequest->isExport() ? "exportas:" : "saveas:") << " url=" << url
                << " filename=" << encodedName << " xfilename=" << filenameAnonym;
            session->sendTextFrame(oss.str());

            const std::string fileExtension = Poco::Path(_filename).getExtension();
            if (Util::iequal(fileExtension, "csv") || Util::iequal(fileExtension, "txt"))
            {
                std::ostringstream warning;
                warning << "warn: " << (_uploadRequest->isExport() ? "exportas:" : "saveas:")
                        << " url=" << withoutAccessToken(url)
                        << " filename=" << encodedName << " xfilename=" << filenameAnonym
                        << " username=" << session->getUserName();
                broadcastMessageToOthers(warning.str(), session);
            }
        }
        else
        {
            LOG_DBG("Uploaded SaveAs docKey ["
                    << _docKey << "] to URI [" << Anonymizer::anonymizeUrl(url) << "] with name ["
                    << filenameAnonym << "] successfully, but the client session is closed.");
        }
    }

    broadcastLastModificationTime();

    if (!_uploadRequest->isRename())
    {
        // A save that ended while this upload ran wrote a newer file. The activity, the unloading
        // and the removed sessions wait for it to be in storage.
        if (uploadSavedDuringUpload())
            return;

        // An activity that is saving goes on once its save ends.
        if (!_saveManager.isSaving())
            continueActivityAfterUpload();
    }

    if (_docState.isUnloadRequested())
    {
        // We just uploaded, flag to destroy if unload is requested.
        LOG_DBG("Unload requested after uploading, marking to destroy.");
        _docState.markToDestroy();
    }

    // If marked to destroy, and there are no late-arriving modifications, then stop.
    if ((_docState.isMarkedToDestroy() || _sessions.empty()) && !isPossiblyModified())
    {
        // Stop so we get cleaned up and removed.
        LOG_DBG("Stopping after uploading because "
                << (_sessions.empty() ? "there are no active sessions left."
                                      : "the document is marked to destroy."));
        stop("unloading");
    }

    // After uploading, disconnect the removed sessions that waited for the upload.
    disconnectRemovedSessions();
}

void DocumentBroker::handleUploadToStorageResponse(const StorageBase::UploadResult& uploadResult)
{
    assert(_uploadRequest && "Expected to have a valid UploadRequest instance");

    // Storage upload is considered successful only when storage returns OK.
    const bool lastUploadSuccessful =
        uploadResult.getResult() == StorageBase::UploadResult::Result::OK;
    const bool previousUploadSuccessful = _storageManager.lastUploadSuccessful();
    LOG_TRC("lastUploadSuccessful: " << lastUploadSuccessful
                                     << ", previousUploadSuccessful: " << previousUploadSuccessful);
    // A Save As, an export or a rename that the file plugin refused says nothing about the
    // document's own upload.
    const bool refusedCopy =
        uploadResult.getResult() == StorageBase::UploadResult::Result::FILE_PLUGIN_REFUSED &&
        !_uploadRequest->isPutFile();
    if (!refusedCopy)
        _storageManager.setLastUploadResult(lastUploadSuccessful);
    else
        _storageManager.markLastUploadResponseTime();
    _lastResortUploadFailed = _lastResortUpload && !lastUploadSuccessful;
    if (const std::optional<std::size_t> pluginOutputSize = uploadResult.getFilePluginOutputSize())
        _storageManager.setSizeAsUploaded(*pluginOutputSize);

    UNITWSD_CALL_INSTANCE(_unitWsd, onDocumentUploaded(lastUploadSuccessful));

#if !MOBILEAPP
    if (lastUploadSuccessful && !isModified())
    {
        // Flag the document as uploaded in the admin console.
        // But only when isModified() == false because it might happen
        // by the time we finish uploading there is further modification
        // to the document.
        Admin::instance().uploadedAlert(_docKey, getPid(), lastUploadSuccessful);
    }
    Admin::instance().getModel().sendMigrateMsgAfterSave(lastUploadSuccessful, _docKey);
#endif

    if (uploadResult.getResult() == StorageBase::UploadResult::Result::OK)
    {
        // The host took the document itself, so a refusal of an older file no longer applies. A
        // save-as or an export is a different file and leaves that refusal in place.
        if (_uploadRequest->isPutFile())
        {
            _refusedUploadFileTime = std::chrono::system_clock::time_point();
        }

        return handleUploadToStorageSuccessful(uploadResult);
    }

    handleUploadToStorageFailed(uploadResult);
}

void DocumentBroker::reportUploadToStorageFailed(std::string_view reason)
{
    const auto session = _uploadRequest->session();
    if (session)
    {
        LOG_ERR("Failed to upload docKey [" << _docKey << "] to URI [" << _uploadRequest->uriAnonym()
                                            << "]. Notifying client.");
        const std::string msg = COOLProtocol::buildErrorFrame(
            "storage", _uploadRequest->isRename() ? "renamefailed" : "savefailed", reason);
        session->sendTextFrame(msg);
    }
    else
    {
        LOG_ERR("Failed to upload docKey [" << _docKey << "] to URI [" << _uploadRequest->uriAnonym()
                                            << "]. The client session is closed.");
    }
}

void DocumentBroker::removeFailedSaveAsThumbnails()
{
    // A Save As writes to a directory of its own, and a retry of it to another, so its
    // thumbnails have no upload to wait for. Those of the document stay for the retry.
    if (_uploadRequest->isSaveAs())
        removeThumbnails(_uploadRequest->thumbnails());
}

void DocumentBroker::cleanUpAfterFailedUpload()
{
    removeFailedSaveAsThumbnails();

    // A file saved during the upload goes up with the retry of the upload, or, after a conflict,
    // with the user's answer to it. The retry keeps the force of the upload that waited.
    if (_uploadWaitingForced)
        _currentStorageAttrs.setForced(true);

    clearWaitingUpload();
}

void DocumentBroker::handleUploadToStorageFailed(const StorageBase::UploadResult& uploadResult)
{
    ASSERT_CORRECT_THREAD();

    assert(uploadResult.getResult() != StorageBase::UploadResult::Result::OK &&
           "Expected upload failure");
    assert(_uploadRequest && "Expected to have a valid UploadRequest instance");

#if !MOBILEAPP
    Admin::instance().addSaveError(AdminModel::saveErrorName(uploadResult.getResult()));
    if (uploadResult.getResult() == StorageBase::UploadResult::Result::FAILED)
        Admin::instance().addSaveError(AdminModel::uploadFailureName(uploadResult.getHttpStatus()));
#endif

    cleanUpAfterFailedUpload();

    if (_docState.activity() == DocumentState::Activity::Rename)
    {
        // Must end the renaming, as we've failed.
        LOG_DBG("Failed to renameFile because uploading pre-renaming failed");

        const auto it = _sessions.find(_renameSessionId);
        endRenameFileCommand();
        if (it == _sessions.end() || it->second == nullptr)
        {
            LOG_WRN("Session [" << _renameSessionId << "] not found to rename docKey [" << _docKey
                                << "]. The document will not be renamed.");
        }
        else
        {
            it->second->sendTextFrameAndLogError("error: cmd=renamefile kind=failed");
        }
    }

    if (uploadResult.getResult() == StorageBase::UploadResult::Result::TOO_LARGE)
    {
        LOG_WRN(
            "Got Entitity Too Large while uploading docKey ["
            << _docKey << "] to URI [" << _uploadRequest->uriAnonym() << "] of "
            << _storageManager.getSizeAsUploaded()
            << " bytes. If a reverse-proxy is used, it might be misconfigured. Alternatively, the "
               "WOPI host might be low on disk or hitting a quota limit. Making all sessions "
               "on doc read-only and notifying clients.");

        // Make everyone readonly and tell everyone that the file is too large for the storage.
        const std::string toolargeMsg = COOLProtocol::buildErrorFrame(
            "storage", "savetoolarge", uploadResult.getReason());
        for (const auto& sessionIt : _sessions)
        {
            sessionIt.second->setWritable(false);
            sessionIt.second->sendTextFrameAndLogError(toolargeMsg);
        }

        broadcastSaveResult(false, "Too large", uploadResult.getReason());
    }
    else if (uploadResult.getResult() == StorageBase::UploadResult::Result::DISKFULL)
    {
        LOG_WRN("Disk full while uploading docKey ["
                << _docKey << "] to URI [" << _uploadRequest->uriAnonym() << "] of "
                << _storageManager.getSizeAsUploaded()
                << " bytes. Making all sessions on doc read-only and notifying clients.");

        // Make everyone readonly and tell everyone that storage is low on diskspace.
        const std::string diskfullMsg = COOLProtocol::buildErrorFrame(
            "storage", "savediskfull", uploadResult.getReason());
        for (const auto& sessionIt : _sessions)
        {
            sessionIt.second->setWritable(false);
            sessionIt.second->sendTextFrameAndLogError(diskfullMsg);
        }

        broadcastSaveResult(false, "Disk full", uploadResult.getReason());
    }
    else if (uploadResult.getResult() == StorageBase::UploadResult::Result::UNAUTHORIZED)
    {
        LOG_DBG("Last upload result: UNAUTHORIZED");
        const auto session = _uploadRequest->session();

        // Bound the refresh-on-unauthorized retry loop: a successful resetaccesstoken
        // flips state back to Token, so isRefreshingToken() alone can't gate further attempts.
        constexpr int MaxTokenRefreshAttempts = 3;
        if (session && !session->isRefreshingToken() &&
            session->tokenRefreshAttempts() < MaxTokenRefreshAttempts)
        {
            // Ask the host for a fresh token before giving up.
            LOG_WRN("Cannot upload docKey ["
                    << _docKey << "] to storage URI [" << _uploadRequest->uriAnonym()
                    << "]. Invalid or expired access token. "
                       "Requesting token refresh from session ["
                    << session->getId() << "] (attempt " << (session->tokenRefreshAttempts() + 1)
                    << " of " << MaxTokenRefreshAttempts << ')');
            session->sendTextFrame("tokenexpired");

            CONFIG_STATIC const auto refreshTimeout =
                ConfigUtil::getConfigValue<std::chrono::seconds>(
                    "storage.wopi.access_token.refresh_timeout_secs", 60);
            session->startTokenRefresh(refreshTimeout);
        }
        else
        {
            // No session, mid-refresh (refresh arrived but upload failed again),
            // or hit the retry cap.
            if (session)
            {
                LOG_ERR("Cannot upload docKey ["
                        << _docKey << "] to storage URI [" << _uploadRequest->uriAnonym() << "] of "
                        << _storageManager.getSizeAsUploaded()
                        << " bytes. Invalid or expired access token. Notifying client and "
                           "invalidating the authorization token of session ["
                        << session->getId() << ']');
                session->sendTextFrameAndLogError("error: cmd=storage kind=saveunauthorized");
                session->invalidateAuthorizationToken();
            }
            else
            {
                LOG_ERR("Cannot upload docKey ["
                        << _docKey << "] to storage URI [" << _uploadRequest->uriAnonym() << "] of "
                        << _storageManager.getSizeAsUploaded()
                        << " bytes. Invalid or expired access token. The client session is closed");
            }

            broadcastSaveResult(false, "Invalid or expired access token");
        }
    }
    else if (uploadResult.getResult() == StorageBase::UploadResult::Result::FILE_PLUGIN_REFUSED)
    {
        // The file plugin refused the user, not the file, so only that user is told.
        const auto session = _uploadRequest->session();
        LOG_WRN("The file plugin refused to upload docKey ["
                << _docKey << "] for session [" << (session ? session->getId() : "closed")
                << ']');
        const bool documentUpload = _uploadRequest->isPutFile();
        // A user whose credential the plugin withdrew uploads again once they have signed in, and
        // the other users upload this file meanwhile.
        const bool withdrawn =
            session && session->getAuthorization().getFilePluginCredential()->withdrawn;
        if (documentUpload)
        {
            _lastUploadDefinitelyFailed = true;
            // After any other refusal the file waits for a newer save, as a file that the host
            // refused with 428 does.
            if (!withdrawn)
                _refusedUploadFileTime = _uploadRequest->newFileModifiedLocalTime();
        }

        if (session)
        {
            const bool signInAgain = withdrawn && !session->isRemoved();
            // A Save As or an export is not sent again, so its view is told in any case.
            if (!signInAgain || !documentUpload)
                session->sendTextFrameAndLogError("error: cmd=storage kind=savefailed");
#if !MOBILEAPP
            if (signInAgain)
                signInAgainThroughFilePlugin(session);
#endif // !MOBILEAPP
        }
    }
    else if (uploadResult.getResult() == StorageBase::UploadResult::Result::PRECONDITION)
    {
        LOG_WRN("The host refused to store docKey ["
                << _docKey << "] to URI [" << _uploadRequest->uriAnonym()
                << "] with 428 (Precondition Required): " << uploadResult.getReason());

        const std::string preconditionMessage = COOLProtocol::buildErrorFrame(
            "storage", "saveprecondition", uploadResult.getReason());
        if (!_uploadRequest->isPutFile())
        {
            // The host refused a save-as, an export or a rename. Only the view that asked for it
            // is told, and the document's own pending upload stays as it was.
            if (const auto session = _uploadRequest->session())
            {
                session->sendTextFrameAndLogError(preconditionMessage);
            }
        }
        else
        {
            // Record which file was refused, by the time it had when it was sent. The host
            // refuses the same file again, and the next save writes a newer one, which is uploaded
            // as usual.
            _refusedUploadFileTime = _uploadRequest->newFileModifiedLocalTime();

            // Tell the views that can upload, which are the ones that can act on it. A view that
            // may only comment or manage tracked changes uploads its edits too.
            for (const auto& sessionIt : _sessions)
            {
                if (sessionIt.second->isWritable() && sessionIt.second->isEditable())
                {
                    sessionIt.second->sendTextFrameAndLogError(preconditionMessage);
                }
            }

            broadcastSaveResult(false, "Precondition required", uploadResult.getReason());
        }
    }
    else if (uploadResult.getResult() == StorageBase::UploadResult::Result::FAILED)
    {
        // Likely timed out.
        LOG_INF("Failed to upload docKey [" << _docKey << "] to storage URI ["
                                            << _uploadRequest->uriAnonym() << "] of "
                                            << _storageManager.getSizeAsUploaded()
                                            << " bytes with reason: " << uploadResult.getReason());

        // We may not know whether the Storage has been updated, so we need to
        // re-sync the document's last modified timestamp.
        _lastUploadDefinitelyFailed = uploadResult.isDefiniteFailure();
        _lastUploadedFileHash.clear();
        _checkFileInfoNotBefore = std::chrono::steady_clock::time_point();
        if (!_lastUploadDefinitelyFailed)
        {
            // Our upload may have landed. Hash what we sent, so that we can tell our
            // own version from somebody else's when we ask storage what it holds.
            _lastUploadedFileHash = uploadResult.getFilePluginOutputHash();
            if (_lastUploadedFileHash.empty())
                _lastUploadedFileHash =
                    !_uploadRequest->sentFileHash().empty()
                        ? _uploadRequest->sentFileHash()
                        : FileUtil::sha256Base64(_storage->getRootFilePathUploading());

            // The host either never answered or asked us to come back later, so
            // it may still be writing what we sent. Give it a moment before
            // asking what it holds, or we read the state from before our upload
            // and re-send the whole document for nothing.
            //
            // Prefer the delay the host asked for; it knows how busy it is. Our
            // own throttle is the fallback, and it is what bounds the cost of
            // waiting: we could not have re-uploaded any sooner than that anyway.
            const std::chrono::milliseconds grace =
                uploadResult.getRetryAfter()
                    ? std::chrono::duration_cast<std::chrono::milliseconds>(
                          *uploadResult.getRetryAfter())
                    : _storageManager.minTimeBetweenUploads();
            _checkFileInfoNotBefore =
                std::chrono::steady_clock::now() + (isUnloading() ? grace / 4 : grace);
            LOG_DBG("Upload of [" << _docKey << "] got no response; deferring CheckFileInfo by "
                                  << grace << " to let the host finish writing our upload");
        }

        endActivity(); // Probably in Activity::Upload.
        startActivity(DocumentState::Activity::SyncFileTimestamp);

        reportUploadToStorageFailed(uploadResult.getReason());

        // Notify all.
        broadcastSaveResult(false, "Save failed", uploadResult.getReason());
    }
    else if (uploadResult.getResult() == StorageBase::UploadResult::Result::DOC_CHANGED
             || uploadResult.getResult() == StorageBase::UploadResult::Result::CONFLICT)
    {
        LOG_ERR("PutFile failed for docKey ["
                << _docKey << "] to storage URI [" << _uploadRequest->uriAnonym() << "] of "
                << _storageManager.getSizeAsUploaded() << " bytes because it's changed in storage");
        broadcastSaveResult(false, "Conflict: Document changed in storage",
                            uploadResult.getReason());
        handleDocumentConflict("Document changed in storage during upload.\nLast known timestamp: " +
                               _storageManager.getLastModifiedServerTimeString() +
                               "\nStorage response: " +
                               getAbbreviatedMessage(uploadResult.getReason()));
    }

    // We failed to upload, merge the last attributes into the current one.
    _currentStorageAttrs.merge(_lastStorageAttrs);
    _lastStorageAttrs.reset();
}

void DocumentBroker::handleDocumentConflict(std::string details)
{
    _documentChangedInStorage = true;
    // The user answers this conflict again, so neither the pending, the waiting nor the failed
    // upload keeps the force of an earlier Overwrite.
    _forceUploadAfterSave = false;
    _forceUploadOfSavedFile = false;
    _uploadWaitingForced = false;
    _lastStorageAttrs.setForced(false);
    _currentStorageAttrs.setForced(false);

    // Do not reload the document ("close: documentconflict") if there are
    // any changes in the loaded document, either saved or unsaved. Only the
    // dialog (error:) path forwards the technical details; the silent reload
    // (close:) path has no use for them.
    const std::string message =
        (_lastStorageAttrs.isUserModified() || _currentStorageAttrs.isUserModified() ||
         isPossiblyModified())
            ? COOLProtocol::buildErrorFrame("storage", "documentconflict", details)
            : "close: documentconflict";

    const std::size_t activeClients = broadcastMessage(message);
    LOG_TRC("There are " << activeClients << " active clients after broadcasting documentconflict");
    // A document that its clients reload after a /cool/collab upload unloads at once (so that they
    // get the uploaded version, not this one):
    if (_documentChangedInStorageByCollab && message.starts_with("close:")) {
#if !MOBILEAPP
        // The users on /cool/collab keep the /cool/ws sessions through the reload:
        if (auto const poll = COOLWSD::getWebServerPoll()) {
            poll->addCallback([docKey = _docKey] {
                if (auto const collabBroker = findCollabBroker(docKey)) {
                    collabBroker->keepExternalSessionsForReload();
                }
            });
        }
#endif
        stop("documentconflict");
        return;
    }
    if (activeClients == 0 && isDetached())
    {
        // A detached document has no client to answer right now. The conflict is put to
        // the next session as soon as it has loaded, so the document stays.
        LOG_INF("Doc [" << _docKey
                        << "] is detached, so the conflict waits for its next client");
    }
    else if (activeClients == 0)
    {
        // No clients were contacted; we will never resolve this conflict.
        std::string recovery = ". ";
#if !MOBILEAPP
        if (!Util::isMobileApp())
            recovery = _storage && _quarantine && Quarantine::isEnabled()
                           ? ". The document should be recoverable from the quarantine. "
                           : ", but Quarantine is disabled. ";
#endif
        LOG_WRN("The document ["
                << _docKey
                << "] could not be uploaded to storage because there is a newer version there, "
                   "and no active clients exist to resolve the conflict"
                << recovery << "Stopping.");

        // Nothing more to do.
        stop("conflict");
    }
}

void DocumentBroker::broadcastSaveResult(bool success, const std::string_view result,
                                         const std::string& errorMsg) const
{
    const std::string_view resultstr = success ? "true" : "false";
    // Some sane limit, otherwise we get problems transferring this to the client with large strings (can be a whole webpage)
    std::string errorMsgFormatted = COOLProtocol::getAbbreviatedMessage(errorMsg);
    std::ostringstream oss;
    oss << "commandresult: { \"command\": \"save\", \"success\": " << resultstr
        << ", \"result\": \"" << result << "\", \"errorMsg\": \""
        << Util::replaceInPlace(errorMsgFormatted, '"', '\'') // Replace reserved characters
        << "\"}";
    broadcastMessage(oss.str());
}

void DocumentBroker::recordFirstTileSent()
{
    if (_firstTileSent)
        return;
    _firstTileSent = true;
    _loadTimings.record("firstTileSent");

    if (_loadStampsSent || _loadTimings.empty())
        return;
    _loadStampsSent = true;

    const std::string msg = _loadTimings.format("serverloadtimings:");
    LOG_DBG("Broadcasting [" << msg << ']');
    broadcastMessage(msg);
}

void DocumentBroker::setLoaded()
{
    if (!isLoaded())
    {
        _docState.setLive();
        _loadDuration = std::chrono::duration_cast<std::chrono::milliseconds>(
                                std::chrono::steady_clock::now() - _createTime);
        const auto minTimeoutSecs = ((_loadDuration * 4).count() + 500) / 1000;
        _saveManager.setSavingTimeout(
            std::max(std::chrono::seconds(minTimeoutSecs), std::chrono::seconds(5)));
        LOG_INF("Document [" << _docKey << "] loaded in " << _loadDuration
                             << ", saving-timeout set to " << _saveManager.getSavingTimeout());
        LOG_DBG("Document [" << _docKey
                             << "] PSS: " << ProcUtil::getMemoryUsagePSS(_childProcess->getPid())
                             << " KB, total PSS: "
                             << ProcUtil::getProcessTreePss(ProcUtil::getProcessId()) << " KB");

        UNITWSD_CALL_INSTANCE(_unitWsd, onPerfDocumentLoaded());
    }
}

void DocumentBroker::setInteractive(bool value)
{
    if (isInteractive() != value)
    {
        _docState.setInteractive(value);
        LOG_TRC("Document has interactive dialogs before load");
    }
}

void DocumentBroker::onHybridPDFLoaded(const std::shared_ptr<ClientSession>& session)
{
    if (!_isHybridPDF)
    {
        LOG_INF("Document [" << _docKey << "] is a hybrid PDF, it opens for editing");
        _isHybridPDF = true;
        _isViewFileExtension = false;
    }

    // The status comes again after every change of the document size, and the session changes
    // only once.
    if (!session || !session->isReadOnlyForViewFile())
        return;

    session->setReadOnlyForViewFile(false);
    LOG_DBG("Setting session [" << session->getId() << "] of hybrid PDF to writable");
    session->setReadOnly(false);
    lockIfEditing(session);
    if (!session->isWritable())
    {
        // The storage refused the lock, so the session stays read-only.
        if (!session->isReadOnly())
            session->setReadOnly(true);
        session->sendTextFrame("hybridpdf:");
        return;
    }

    // "hybridpdf: edit" says that the view, which opened read-only, may edit the document now.
    session->sendTextFrame("hybridpdf: edit");
    session->sendFileMode(session->isReadOnly(), session->isAllowChangeComments(),
                          session->isAllowManageRedlines());
    forwardToChild(session, "setviewreadonly value=false");
}

void DocumentBroker::onViewOnlyPDFLoaded(const std::shared_ptr<ClientSession>& session)
{
    if (!_isViewOnlyPDF)
    {
        LOG_INF("Document [" << _docKey << "] is a PDF whose passwords or permissions a save "
                                           "would not keep, it opens for viewing only");
        _isViewOnlyPDF = true;
    }

    // The status comes again after every change of the document size, and the session changes
    // only once.
    if (!session || !session->isWritable())
        return;

    LOG_DBG("Setting session [" << session->getId() << "] of view-only PDF to readonly");
    session->setReadOnlyForViewFile(false);
    session->setWritable(false);
    session->sendTextFrame("perm: readonly");
    session->sendFileMode(session->isReadOnly(), session->isAllowChangeComments(),
                          session->isAllowManageRedlines());
    forwardToChild(session, "setviewreadonly value=true");
}

void DocumentBroker::keepLoaded(std::string_view reason)
{
    if (_docState.isUnloadRequested())
    {
        LOG_DBG("Unload was requested after uploading, but " << reason << ". Recovering");
        _docState.resetUnloadRequested();
    }
}

void DocumentBroker::onViewLoaded(const std::shared_ptr<ClientSession>& session)
{
    // A view that loads while the document waits to unload after its save and upload keeps the
    // document loaded, unless the view has left already.
    if (!session->isRemoved())
        keepLoaded("a view has loaded");

    // Only lock the document on storage for editing sessions.
    lockIfEditing(session);

#if !MOBILEAPP || defined QTAPP || defined MACOSAPP || defined _WIN32
    startExtensions(session);
#endif

    // A view loaded.
    if (UnitWSD::isUnitTesting())
    {
        UNITWSD_CALL(onDocBrokerViewLoaded(getDocKey(), session));
    }
}

#if !MOBILEAPP || defined QTAPP || defined MACOSAPP || defined _WIN32

void DocumentBroker::startExtensions(std::shared_ptr<ClientSession> const & session) {
    // The extensions start with the first view that may run them, through that view (so their
    // console output goes to its page):
    if (_extensionsStarted || !session->allowsExtensions()) {
        return;
    }
    _extensionsStarted = true;
    std::string const childRoot = getPresetsChildRoot();
    for (auto const & id:
         Extensions::startupExtensions(childRoot, _configId, session->getDocumentType()))
    {
        std::string error;
        auto const script
            = Extensions::makeCallScript(childRoot, _configId, id, "remote", "onStartup", error);
        if (!script) {
            LOG_WRN("Cannot start extension " << id << ": " << error);
            continue;
        }
#if MOBILEAPP
        // Each extension starts only once, as all documents share one process (and so the
        // registrations of the extensions):
        {
            static std::mutex mutex;
            static std::set<std::string> started;
            std::scoped_lock const lock(mutex);
            if (!started.insert(id).second) {
                continue;
            }
        }
#endif
        forwardToChild(
            session,
            Extensions::makeExecuteScriptMessage(
                *script, std::string(Extensions::startupCallIdPrefix) + id,
                Extensions::makeRemoteCallArguments("onStartup", "[]"),
                Extensions::startupTimeLimit, Extensions::startupMemoryLimit));
    }
}

#endif

std::string DocumentBroker::getPresetsChildRoot() {
#if !MOBILEAPP
    return COOLWSD::ChildRoot;
#else
    return "";
#endif
}

std::shared_ptr<ClientSession> DocumentBroker::getFirstAuthorizedSession() const
{
    ASSERT_CORRECT_THREAD();

    std::shared_ptr<ClientSession> removedSession;
    for (const auto& sessionIt : _sessions)
    {
        const auto& session = sessionIt.second;
        if (!session->getAuthorization().isValid())
            continue;

        // A removed session is used only when no other has a valid token, as its token may
        // expire, or be rejected, before it is gone.
        if (!session->isRemoved())
            return session;

        if (!removedSession)
            removedSession = session;
    }

    return removedSession;
}

bool DocumentBroker::canUploadWith(const ClientSession& session)
{
    // An owner that has not entered the document's edit password is not editable, as it has no
    // changes of its own.
    return session.isEditable() && session.getAuthorization().isValid() &&
           !session.getAuthorization().getFilePluginCredential()->withdrawn;
}

bool DocumentBroker::canSaveWith(const ClientSession& session)
{
    // Note that isViewLoaded() precludes inWaitDisconnected().
    return session.isViewLoaded() && canUploadWith(session);
}

std::shared_ptr<ClientSession> DocumentBroker::getWriteableSession() const
{
    ASSERT_CORRECT_THREAD();

    // Save the document using a session that can save, else a removed session that can save, else
    // the first session.
    std::shared_ptr<ClientSession> savingSession;
    std::shared_ptr<ClientSession> removedSession;
    std::shared_ptr<ClientSession> firstSession;
    for (const auto& sessionIt : _sessions)
    {
        const auto& session = sessionIt.second;
        const bool canSave = canSaveWith(*session);

        // A removed session saves only when no other session can, as its token may have expired
        // since it left.
        if (canSave && session->isRemoved())
        {
            if (!removedSession)
                removedSession = session;
            continue;
        }

        if (!firstSession)
            firstSession = session;

        if (canSave)
        {
            savingSession = session;

            // Among the sessions that can save, the document owner comes first. An owner whose
            // view is read-only, or whose token the host has rejected, is passed over like any
            // other.
            if (session->isDocumentOwner())
                break;
        }
    }

    if (savingSession)
        return savingSession;
    if (removedSession)
        return removedSession;
    return firstSession;
}

void DocumentBroker::refreshLock()
{
    ASSERT_CORRECT_THREAD();

    UNITWSD_CALL_INSTANCE(_unitWsd, onDocBrokerRefreshLock(_docKey));

    const std::shared_ptr<ClientSession> session = getWriteableSession();
    if (!session)
    {
        LOG_ERR("No write-able session to refresh lock with");
        _lockCtx->clearRetry();
        _lockCtx->bumpTimer();
    }
    else if (!session->getAuthorization().isValid())
    {
        LOG_ERR("No write-able session with valid authorization to refresh lock with");
        _lockCtx->clearRetry();
        _lockCtx->bumpTimer();
    }
    else
    {
        const std::string savingSessionId = session->getId();
        LOG_TRC("Refresh lock " << _lockCtx->lockToken() << " with session [" << savingSessionId
                                << ']');
        std::string error;
        if (!updateStorageLockStateAsync(session, StorageBase::LockState::LOCK, error))
        {
            // No request went out, so no answer will reset the timer. Wait for the next refresh
            // period, as the branches above do.
            LOG_ERR("Failed to refresh lock of docKey [" << _docKey << "] with session ["
                                                         << savingSessionId << "]: " << error);
            _lockCtx->clearRetry();
            _lockCtx->bumpTimer();
        }
    }
}

DocumentBroker::NeedToSave DocumentBroker::needToSaveToDisk() const
{
    if (!_saveManager.lastSaveSuccessful())
    {
        // When saving is attempted and fails, we have no file on disk.
        return NeedToSave::Yes_LastSaveFailed;
    }

    if (isModified())
    {
        // ViewFileExtensions do not update the ModifiedStatus, but,
        // we expect a successful save anyway (including unmodified).
        if (!_isViewFileExtension)
        {
            return NeedToSave::Yes_Modified;
        }

        assert(_isViewFileExtension && "Not a view-file");
        // Fallback to check for activity post-saving.
    }

    assert(_saveManager.lastSaveSuccessful() && "Last save failed");

    if (haveModifyActivityAfterSaveRequest())
    {
        return NeedToSave::Maybe;
    }

    return NeedToSave::No;
}

bool DocumentBroker::manualSave(const std::shared_ptr<ClientSession>& session,
                                bool dontTerminateEdit, bool dontSaveIfUnmodified,
                                const std::string& extendedData)
{
    // If we aren't saving already.
    if (_docState.activity() != DocumentState::Activity::Save)
    {
        LOG_DBG("Manual save by " << session->getName() << " on docKey [" << _docKey << ']');
        return sendUnoSave(session, dontTerminateEdit, dontSaveIfUnmodified,
                           /*isAutosave=*/false, /*finalWrite=*/false, extendedData);
    }

    if (!haveModifyActivityAfterSaveRequest())
    {
        LOG_DBG("Document [" << _docKey << "] is currently saving and has no input since that "
                                           "save was asked for, so it does not issue another save");
        // The running save has every edit of this session, so its result is the result of this
        // save too.
        addSessionOfSkippedSave(session->getId());
        return false;
    }

    // The upload after this save carries the extendedData of the running save, unless this
    // save has its own.
    LOG_DBG("Manual save by " << session->getName() << " on docKey [" << _docKey
                              << "] follows the running save");
    if (!sendUnoSave(session, dontTerminateEdit, dontSaveIfUnmodified, /*isAutosave=*/false,
                     /*finalWrite=*/false,
                     extendedData.empty() ? _nextStorageAttrs.getExtendedData() : extendedData))
        return false;

    ++_savesWaitingInKit;
    return true;
}

bool DocumentBroker::isBackgroundSaveWorking(bool canBackground) const
{
    // A background save runs in a forked process, which only the server builds have.
    if constexpr (Util::isMobileAppBuild())
        return false;

    // The Kit stops background saving for the life of the document after one failure, so a
    // later success says nothing about whether the next save can be backgrounded.
    return canBackground && !_anySaveEverFailed;
}

std::shared_ptr<ClientSession> DocumentBroker::getSavingSession() const
{
    ASSERT_CORRECT_THREAD();

    // Prefer the last editing view, if still valid, otherwise, find the first writable sessionId.
    // A removed view is passed over, as its token may have expired since it left. Note: a loaded
    // view cannot be disconnecting.
    const auto itLastEditingSession = _sessions.find(_lastEditingSessionId);
    if (itLastEditingSession != _sessions.end())
    {
        const std::shared_ptr<ClientSession>& lastEditingSession = itLastEditingSession->second;
        if (lastEditingSession->isEditable() && lastEditingSession->isViewLoaded() &&
            !lastEditingSession->isRemoved())
            return lastEditingSession;
    }

    return getWriteableSession();
}

std::shared_ptr<ClientSession>
DocumentBroker::getExitSavingSession(const std::shared_ptr<ClientSession>& session) const
{
    if (canSaveWith(*session))
        return session;

    // Another session saves for it when it can, as when the token of the leaving one has expired.
    // Otherwise the leaving one still tries, rather than a session that can't save at all.
    const std::shared_ptr<ClientSession> savingSession = getSavingSession();
    return savingSession && canSaveWith(*savingSession) ? savingSession : session;
}

bool DocumentBroker::autoSave(const bool force, const bool dontSaveIfUnmodified,
                              const bool finalWrite)
{
    return autoSave(nullptr, force, dontSaveIfUnmodified, finalWrite);
}

bool DocumentBroker::autoSave(std::shared_ptr<ClientSession> savingSession, const bool force,
                              const bool dontSaveIfUnmodified, const bool finalWrite)
{
    ASSERT_CORRECT_THREAD();

    // If we aren't saving already.
    if (_docState.activity() == DocumentState::Activity::Save)
    {
        LOG_DBG("Document [" << _docKey
                             << "] is currently saving and cannot issue another save for autosave");
        return true; // We are saving, wait for the results.
    }

    _saveManager.autoSaveChecked();

    LOG_TRC("autoSave(): forceful? " << force <<
            ", dontSaveIfUnmodified: " << dontSaveIfUnmodified <<
            " finalWrite : " << finalWrite);

    const CanSave canSave = canSaveToDisk();
    if (canSave != CanSave::Yes)
    {
        LOG_DBG("Cannot save to disk: " << name(canSave));
        return false;
    }

    if (!isModified() && !force)
    {
        // Nothing to do.
        LOG_TRC("Nothing to autosave [" << _docKey << ']');
        return false;
    }

    if (!savingSession)
        savingSession = getSavingSession();

    if (!savingSession)
    {
        LOG_ERR("No session to use for saving");
        return false;
    }

    const std::string savingSessionId = savingSession->getId();

    // Remember the last save time, since this is the predicate.
    LOG_TRC("Checking to autosave [" << _docKey << "] using session [" << savingSessionId << ']');

    bool sent = false;
    if (force)
    {
        LOG_TRC("Sending forced save command for [" << _docKey << ']');
        // Don't terminate editing as this can be invoked by the admin OOM, but otherwise force saving anyway.
        // Flag isAutosave=false so the WOPI host wouldn't think this is a regular checkpoint and
        // potentially optimize it away. This is as good as user-issued save, since this is
        // triggered when the document is closed. In the case of network disconnection or browser crash
        // most users would want to have had the chance to hit save before the document unloaded.
        sent = sendUnoSave(savingSession, /*dontTerminateEdit=*/true, dontSaveIfUnmodified,
                           /*isAutosave=*/false, finalWrite);
    }
    else if (isModified())
    {
        const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
        const std::chrono::milliseconds inactivityTime
            = std::chrono::duration_cast<std::chrono::milliseconds>(now - _lastModifyActivityTime);
        const auto timeSinceLastSave = std::min(_saveManager.timeSinceLastSaveRequest(),
                                                _storageManager.timeSinceLastUploadResponse());
        LOG_TRC("DocKey [" << _docKey << "] is modified. It has been " << timeSinceLastSave
                           << " since last save and the most recent modifying activity was " << inactivityTime
                           << " ago. Idle save is "
                           << (_saveManager.isIdleSaveEnabled() ? "" : "not ")
                           << "enabled, auto save is "
                           << (_saveManager.isAutoSaveEnabled() ? "" : "not ")
                           << "enabled with interval of " << _saveManager.autoSaveInterval());

        // When background save is working, save on the idle-save interval
        // without waiting for inactivity, since the save does not block the
        // user. Only gate on inactivity when background save is off or failing.
        bool save = _saveManager.isIdleSaveEnabled() &&
                    timeSinceLastSave >= _saveManager.idleSaveInterval() &&
                    (isBackgroundSaveWorking(_backgroundAutoSave) ||
                     inactivityTime >= _saveManager.idleSaveInterval());

        // Save if it's been long enough since the last save and/or upload.
        if (!save && _saveManager.isAutoSaveEnabled() &&
            timeSinceLastSave >= _saveManager.autoSaveInterval())
        {
            save = true;
        }

        if (save)
        {
            LOG_TRC("Sending timed save command for [" << _docKey << ']');
            sent = sendUnoSave(savingSession, /*dontTerminateEdit=*/true,
                               /*dontSaveIfUnmodified=*/true, /*isAutosave=*/true,
                               finalWrite);
        }
    }

    return sent;
}

void DocumentBroker::autoSaveAndStop(const std::string_view reason)
{
    ASSERT_CORRECT_THREAD();

    if (_saveManager.isSaving() || isAsyncUploading())
    {
        LOG_TRC("autoSaveAndStop ["
                << reason << "] skipped for docKey [" << getDocKey() << "] because an async "
                << (_saveManager.isSaving() ? "saving" : "uploading") << " is in progress");
        return;
    }

    const NeedToSave needToSave = needToSaveToDisk();
    const NeedToUpload needToUpload = needToUploadToStorage();
    bool canStop = (needToSave == NeedToSave::No && needToUpload == NeedToUpload::No);
    LOG_TRC("autoSaveAndStop [" << reason << "] for docKey [" << getDocKey()
                                << "]: " << name(needToSave) << ", " << name(needToUpload)
                                << ", canStop: " << canStop);

    if (!canStop && _lastResortUploadFailed)
    {
        // The upload with an expired token was the last way to store the document. Try again
        // once a session has a valid token, and wait while a new token is being requested.
        const auto session = getWriteableSession();
        if (!session ||
            (!session->getAuthorization().isValid() && !session->isRefreshingToken()))
        {
            LOG_ERR("Uploading docKey ["
                    << getDocKey()
                    << "] with an expired access token failed and no session has a valid one. "
                       "May have data loss, but must stop");
            canStop = true;
        }
    }

    if (!canStop && needToSave == NeedToSave::No && !isStorageOutdated())
    {
        if (_alwaysSaveOnExit && !_storageManager.lastUploadSuccessful())
        {
            CONFIG_STATIC const auto limStoreFailures =
                ConfigUtil::getConfigValue<int>("per_document.limit_store_failures", 5);

            if (limStoreFailures > 0 &&
                _storageManager.uploadFailureCount() >= NumUtil::makeUnsigned(limStoreFailures))
            {
                LOG_TRC("Uploads for always-save-on-exit are failing. Will stop");
                canStop = true;
            }
            else
            {
                LOG_TRC("Always-save-on-exit is set but last upload failed. Cannot stop.");
                canStop = false;
            }
        }
        else
        {
            LOG_TRC("autoSaveAndStop for docKey ["
                    << getDocKey()
                    << "] has nothing to save and Storage is up-to-date, canStop: true");
            canStop = true;
        }
    }

    if (!canStop && needToSave != NeedToSave::No)
    {
        // Check that we *can* save, now that we know we need to.
        const CanSave canSave = canSaveToDisk();
        if (canSave != CanSave::Yes)
        {
            LOG_ERR("Cannot save because " << name(canSave) << " though " << name(needToSave)
                                           << ". May have data loss, but must stop");
            canStop = true;
        }
    }

    if (!canStop && needToUpload == NeedToUpload::No)
    {
        // Here we don't check for the modified flag because it can come in
        // very late, or not at all. We care that there is nothing to upload
        // and the last save succeeded, possibly because there was no
        // modifications, and there has been no activity since.
        LOG_ASSERT_MSG(_saveManager.lastSaveRequestTime() <= _saveManager.lastSaveResponseTime(),
                       "Unexpected active save in flight");
        LOG_ASSERT_MSG(!_saveManager.isSaving(), "Unexpected active save in flight");
        if (!haveModifyActivityAfterSaveRequest() && _saveManager.lastSaveSuccessful())
        {
            // We can stop, but the modified flag is set. Delayed ModifiedStatus?
            if (isModified())
            {
                if (_saveManager.timeSinceLastSaveResponse() < std::chrono::seconds(2))
                {
                    LOG_INF("Can stop " << reason << " DocumentBroker for docKey [" << getDocKey()
                                        << "] but will wait for isModified to clear.");
                    return;
                }

                LOG_WRN("Will stop " << reason << " DocumentBroker for docKey [" << getDocKey()
                                     << "] even with isModified, which is not clearing.");
            }

            // Nothing to upload and last save was successful; stop.
            canStop = true;
            LOG_TRC("autoSaveAndStop for docKey ["
                    << getDocKey() << "]: no modifications since last successful save. Stopping.");
        }
        else if (needToSave == NeedToSave::No)
        {
            // Nothing to upload and no modifications; stop.
            LOG_ASSERT_MSG(!isPossiblyModified(), "Unexpected isPossiblyModified with NeedToSave::No");
            canStop = true;
            LOG_TRC("autoSaveAndStop for docKey [" << getDocKey() << "]: not modified. Stopping.");
        }
    }

    // Don't hammer on saving.
    if (!canStop && _saveManager.canSaveNow(isUnloading()))
    {
        // Stop if there is nothing to save.
        const bool possiblyModified = isPossiblyModified();
        const bool lastSaveSuccessful = _saveManager.lastSaveSuccessful();
        LOG_INF("Autosaving " << reason << " DocumentBroker for docKey [" << getDocKey()
                              << "] before terminating. isPossiblyModified: "
                              << (possiblyModified ? "yes" : "no")
                              << ", lastSaveSuccessful: " << (lastSaveSuccessful ? "yes" : "no")
                              << ", conflict: " << (_documentChangedInStorage ? "yes" : "no"));
        if (!autoSave(/*force=*/possiblyModified || !lastSaveSuccessful,
                      /*dontSaveIfUnmodified=*/true, /*finalWrite=*/true))
        {
            // Nothing to save. Try to upload if necessary. getWriteableSession returns a session
            // that cannot upload when there is no other.
            const auto session = getWriteableSession();
            if (session && canUploadWith(*session))
            {
                checkAndUploadToStorage(session, /*justSaved=*/false);
                if (isAsyncUploading())
                {
                    LOG_DBG("Uploading document before stopping.");
                    return;
                }
            }
            else
            {
                // There is nothing to do here except to detect data-loss and stop.
                if (isStorageOutdated())
                {
                    LOG_WRN("The document ["
                            << _docKey
                            << "] could not be uploaded to storage because there are no writable "
                               "sessions, or no authorization tokens, to upload. The document "
                               "should be recoverable from the quarantine. Stopping.");
                }

                canStop = true;
            }
        }
    }
    else if (!canStop)
    {
        LOG_TRC("Too soon to issue another save on ["
                << getDocKey() << "], need at least " << _saveManager.timeToNextSave(isUnloading())
                << ": " << _saveManager.timeSinceLastSaveRequest() << " since last save request, "
                << _saveManager.timeSinceLastSaveResponse()
                << " since last save response, and last save took "
                << _saveManager.lastSaveDuration()
                << ". Min time between saves: " << _saveManager.minTimeBetweenSaves());
    }

    if (canStop)
    {
        // Nothing to save, nothing to upload, and no modifications. Stop.
        LOG_INF("Nothing to save or upload. Terminating "
                << reason << " DocumentBroker for docKey [" << getDocKey() << ']');
        stop(reason);
    }
}

bool DocumentBroker::sendUnoSave(const std::shared_ptr<ClientSession>& session,
                                 bool dontTerminateEdit, bool dontSaveIfUnmodified,
                                 bool isAutosave, bool finalWrite,
                                 const std::string& extendedData)
{
    ASSERT_CORRECT_THREAD();

    if (!canWriteDocument())
        return false;

    LOG_ASSERT_MSG(session, "Got null ClientSession");
    const std::string sessionId = session->getId();

    LOG_INF("Saving doc [" << _docKey << "] using session [" << sessionId << ']');

    // Invalidate the timestamp to force persisting.
    _saveManager.setLastModifiedLocalTime(std::chrono::system_clock::time_point());

    static const bool forceBackgroundEnv = !!getenv("COOL_FORCE_BGSAVE");

    // Note: It's odd to capture these here, but this function is used from ClientSession too.
    const bool autosave = isAutosave || UNITWSD_CALL_INSTANCE(_unitWsd, isAutosave());
    const bool backgroundConfigured = (autosave && _backgroundAutoSave) || _backgroundManualSave;
    const bool canBackground = forceBackgroundEnv || (!finalWrite && backgroundConfigured);
    const bool background = isBackgroundSaveWorking(canBackground);

    std::ostringstream oss;
    // arguments init
    oss << '{';

    // We do not want save to terminate editing mode if we are in edit mode now.
    // We want to terminate if forced by the user, otherwise autosave doesn't terminate.
    // Note: We always force terminating edit when saving in the background.
    dontTerminateEdit = dontTerminateEdit && background == false;

    oss << "\"DontTerminateEdit\" : { \"type\":\"boolean\", \"value\":"
        << (dontTerminateEdit ? "true" : "false") << " }";

    if (dontSaveIfUnmodified)
    {
        oss << ",\"DontSaveIfUnmodified\" : { \"type\":\"boolean\", \"value\":true }";
    }

    // arguments end
    oss << '}';

    // At this point, if we have any potential modifications, we need to capture the fact.
    // If Core does report something different after saving, we'll update this flag.
    _nextStorageAttrs.setUserModified(isModified() || haveModifyActivityAfterSaveRequest());

    if (finalWrite)
        LOG_TRC("suspected final save: don't do background write");

    _nextStorageAttrs.setIsAutosave(autosave);
    _nextStorageAttrs.setExtendedData(extendedData);

    const std::string saveArgs = oss.str();

    if constexpr (Util::isMobileAppBuild())
    {
        // The kit writes straight to the user's file, so this is the last
        // moment the file as opened is still on disk. Synchronous: the write
        // must not land first. The kit writes an unmodified document too,
        // unless the save asks it not to.
        if (_snapshotBeforeFirstWrite && _storage &&
            (!dontSaveIfUnmodified || isModified() || haveModifyActivityAfterSaveRequest()))
        {
            _snapshotBeforeFirstWrite = false;
            const versioning::SnapshotResult result = versioning::snapshotSync(
                _storage->getRootFilePath(), /*bypassMergeWindow=*/true);
            if (result == versioning::SnapshotResult::Failed ||
                result == versioning::SnapshotResult::TooLarge)
                LOG_WRN("No version of [" << _docKey
                                          << "] as opened; the save goes on without one");
        }
    }

    // re-written to .uno:Save in the Kit.
    const auto command = std::string("save background=") + (background ? "true " : " ") + saveArgs;
    if (forwardToChild(session, command))
    {
        LOG_DBG("Saving [" << _docKey << "] using [" << sessionId << "]: " << command);

        _saveManager.markLastSaveRequestTime();
#if !MOBILEAPP
        _labelGenerationInSave = _labelGeneration;
#endif
        if (_docState.activity() == DocumentState::Activity::None)
        {
            // If we aren't in the midst of any particular activity,
            // then this is a generic save on its own.
            startActivity(DocumentState::Activity::Save);
        }

        return true;
    }

    LOG_ERR("Failed to save doc ["
            << _docKey << "]: Failed to forward .uno:Save command to session [" << sessionId
            << ']');
    return false;
}

#if !MOBILEAPP
std::string DocumentBroker::findFileInJail(std::string kitPath) const
{
    if (kitPath.starts_with('/'))
        kitPath.erase(0, 1);

    const std::string jailRoot = getJailRoot();
    if (COOLWSD::NoCapsForKit)
    {
        std::string jailRootPrefix = jailRoot.substr(jailRoot.starts_with('/') ? 1 : 0);
        if (!jailRootPrefix.ends_with('/'))
            jailRootPrefix += '/';
        if (jailRoot.empty() || !kitPath.starts_with(jailRootPrefix))
        {
            LOG_WRN("File [" << Anonymizer::anonymizeUrl(kitPath) << "] is outside the jail");
            return std::string();
        }
        kitPath.erase(0, jailRootPrefix.size());
    }

    return FileUtil::findFileInJail(COOLWSD::EnableMountNamespaces, jailRoot, std::move(kitPath));
}
#endif

#if !MOBILEAPP
std::string DocumentBroker::moveFileIntoJail(const std::string& localPath,
                                             const std::string& jailPath) const
{
    std::string moved = FileUtil::moveFileIntoJail(COOLWSD::EnableMountNamespaces, getJailRoot(),
                                                   jailPath, localPath);
    // Without capabilities there is no chroot, so the kit names the file by its local path.
    if (moved.empty() || COOLWSD::NoCapsForKit)
        return moved;
    return jailPath;
}
#endif

std::string DocumentBroker::getJailRoot() const
{
    if (!Util::isMobileApp())
    {
        if (!_jailId.empty())
        {
            return Poco::Path(COOLWSD::ChildRoot, _jailId).toString();
        }

        LOG_WRN("Trying to get the jail root of a not yet downloaded document (no jailId)");
    }

    return std::string();
}

#if MOBILEAPP
static std::string localStagingDirectory(const std::string& jailId)
{
    return FileUtil::buildLocalPathToJail(COOLWSD::EnableMountNamespaces,
                                          COOLWSD::ChildRoot + jailId,
                                          JAILED_DOCUMENT_ROOT + std::string("insertfile"));
}
#endif

std::string DocumentBroker::newStagingPath() const
{
#if !MOBILEAPP
    return COOLWSD::ChildRoot + JailUtil::CHILDROOT_TMP_INCOMING_PATH + '/' +
           Util::rng::getFilename(16);
#else
    // There is no kit process to keep the file from, so it is written in place.
    const std::string directory = localStagingDirectory(getJailId());
    Poco::File(directory).createDirectories();
    return directory + '/' + Util::rng::getFilename(16);
#endif
}

bool DocumentBroker::moveToInsertFile(const std::string& localPath, const std::string& name) const
{
#if !MOBILEAPP
    return !moveFileIntoJail(localPath, JAILED_DOCUMENT_ROOT + std::string("insertfile/") + name)
                .empty();
#else
    try
    {
        Poco::File(localPath).renameTo(localStagingDirectory(getJailId()) + '/' + name);
        return true;
    }
    catch (const Poco::Exception& exc)
    {
        LOG_ERR("Failed to stage [" << name << "]: " << exc.displayText());
        return false;
    }
#endif
}

void DocumentBroker::sendDocumentSettingsLive()
{
    ASSERT_CORRECT_THREAD();

    for (const auto& it : _sessions)
    {
        const std::shared_ptr<ClientSession>& session = it.second;
        if (!session || session->isCloseFrame())
            continue;

        session->sendTextFrame(std::string("documentsettingslive: ") +
                               (isDocumentSettingsLive(session) ? "true" : "false"));
    }
}

bool DocumentBroker::isDocumentSettingsLive(const std::shared_ptr<ClientSession>& session) const
{
    ASSERT_CORRECT_THREAD();

    // One person, one document, and the shell applies the file as it writes
    // it, so a change is always felt here.
    if (Util::isMobileApp())
        return true;

    // A change is felt here only when this user's configuration is the one the
    // document is running with, and they are the only one on it: with anyone
    // else here it stays as whoever opened it left it.
    return _sessions.size() == 1 && session->areUserPresetsApplied();
}

std::size_t DocumentBroker::addSession(const std::shared_ptr<ClientSession>& session,
                                       std::unique_ptr<WopiStorage::WOPIFileInfo> wopiFileInfo)
{
    ASSERT_CORRECT_THREAD();

    const std::string id = session->getId();
    LOG_TRC("Adding " << (session->isReadOnly() ? "readonly" : "non-readonly") << " session [" << id
                      << "] to docKey [" << _docKey << ']');

    try
    {
#if !MOBILEAPP
        const bool supportsLinkAccess = wopiFileInfo && wopiFileInfo->getSupportsLinkAccess();
#endif

        // First, download the document, since this can fail.
        if (!download(session, _childProcess->getJailId(), session->getPublicUri(),
                      session->getAdditionalFilePublicUri(),
                      std::move(wopiFileInfo)))
        {
            const auto msg = "Failed to load document with URI [" + session->getPublicUri().toString() + "].";
            LOG_ERR(msg);
            throw std::runtime_error(msg);
        }

        // Request a new session from the child kit.
        std::string message = "session " + id + ' ' + _docKey + ' ' + _docId;
#if MOBILEAPP
        // In the apps any kit thread can serve any document, so the message names the document of
        // the app that this broker loads.
        message += " appdocid=" + std::to_string(_mobileAppDocId);
#endif
        _childProcess->sendTextFrame(message);

#if !MOBILEAPP
        // Tell the admin console about this new doc
        const Poco::URI& uri = _storage->getUri();
        // Create uri without query parameters
        const std::string wopiSrc(uri.getScheme() + "://" + uri.getAuthority() + uri.getPath());
        Admin::instance().addDoc(_docKey, getPid(), getFilename(), id, session->getUserName(),
                                 session->getUserId(), _childProcess->getSMapsFp(), wopiSrc,
                                 session->isReadOnly());
        Admin::instance().setDocWopiDownloadDuration(_docKey, _wopiDownloadDuration);
#endif

        // Add and attach the session.
        _sessions.emplace(session->getId(), session);
        session->setState(ClientSession::SessionState::LOADING);

        // The document has a view again from the moment this session joins.
        setDetached(false);

#if !MOBILEAPP
        // The joining session gets the current remote links list; later
        // changes are broadcast.
        if (!_remoteLinks.empty())
            _remoteLinks.sendTo(session);

        // Give the view its first one-time token for registering a remote
        // link over POST /cool/links.
        if (RemoteDocumentBroker::isEnabled())
            session->rotateLinkToken(/*notifyClient=*/true);

        // The storage answers the questions about the files the document links to, the sources
        // of slides and the files of sections alike.
        if (supportsLinkAccess)
        {
            _remoteLinks.enableViewLinkAccess(*this, id);
            session->enableLinkedFiles();
        }
#endif

        const std::size_t count = _sessions.size();
        LOG_TRC("Added " << (session->isReadOnly() ? "readonly" : "non-readonly") << " session ["
                         << id << "] to docKey [" << _docKey << "] with appDocId ["
                         << _mobileAppDocId << "] to have " << count << " sessions.");

        UNITWSD_CALL_INSTANCE(_unitWsd, onDocBrokerAddSession(_docKey, session));

#if APP_HAS_SETTINGS_STORE
        // The apps have no settings host to fetch presets from and no jail to
        // stage into: the engine reads the user's own profile, which is where
        // the dialog writes. Send the message once a view is there to carry it.
        if (count == 1)
            installUserPresets();

        // That profile outlives the app, so what the engine's own dialogs
        // write into it (AutoCorrect Options, Set as Default in Bullets and
        // Numbering) is kept too.
        session->setUserSettingsRole(Session::UserSettingsRole::Owner);
#endif

        // Sent unconditionally - anonymous sessions explicitly say "false"
        // rather than relying on signal absence.
        forwardToChild(session, "userpersistence " + session->getUserPersistenceState());

        // The configId is pre-encoded so that it matches the name of its on-disk
        // sharedpresets/<configId>/ directory:
        if (!_configId.empty()) {
            session->sendTextFrame("presetconfigid: " + Uri::encode(_configId));
        }

        // Whether the document is running with this user's own configuration,
        // which decides what the settings dialog has to explain when a change
        // will not be felt here.
        session->sendTextFrame(std::string("userpresetsapplied: ") +
                               (session->areUserPresetsApplied() ? "true" : "false"));

        // And whether a change made now is felt here at all, which depends on
        // who else is on the document and so changes as people come and go.
        sendDocumentSettingsLive();

#if !MOBILEAPP
        // Surface this session into any /cool/collab CollabBroker for the
        // same docKey so CODA/COWASM peers see plain-COOL editors and
        // can prompt the user with the edit-choice dialog rather than
        // silently editing locally in parallel.
        if (auto poll = COOLWSD::getWebServerPoll())
        {
            const std::string sessionId = id;
            const std::string userId = session->getUserId();
            const std::string username = session->getUserName();
            const std::string avatar = getAvatarOfUser(session->getUserExtraInfo());
            const bool editing = session->getClientEditMode().value_or(false);
            const std::string docKey = _docKey;
            poll->addCallback(
                [sessionId, userId, username, avatar, editing, docKey]
                {
                    if (auto cb = findCollabBroker(docKey))
                        cb->addExternalSession(sessionId, userId,
                                               username, avatar, editing);
                });
        }

        // A user who can edit hears of those who edit a local copy, also of none (so that the page
        // starts viewing while there are any, also when it joins again after a reload):
        sendLocalEditors(*session);
#endif

        return count;
    }
    catch (const StorageSpaceLowException& exc)
    {
        LOG_ERR("Out of storage while loading document with URI ["
                << Anonymizer::anonymizeUrl(session->getPublicUri().toString()) << ']');

        // We use the same message as is sent when some of cool's own locations are full,
        // even if in this case it might be a totally different location (file system, or
        // some other type of storage somewhere). This message is not sent to all clients,
        // though, just to all sessions of this document.
        alertAllUsers("internal", "diskfull", exc.what());
        throw;
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Failed to add session to ["
                << _docKey << "] with URI ["
                << Anonymizer::anonymizeUrl(session->getPublicUri().toString())
                << "]: " << exc.what());
        if (_sessions.empty() && !hasSignInWaits())
        {
            LOG_INF("Doc [" << _docKey << "] has no more sessions. Marking to destroy.");
            _docState.markToDestroy();
        }
        throw;
    }
}

void DocumentBroker::rememberViewPosition(const ClientSession& session)
{
    // The values arrive in separate messages, so a view that goes early has said some of
    // them and not others. Each value the view said replaces the one from the view before
    // it, and each value it never said is left as it was.
    if (!session.getClientSelectedPart().empty())
        _lastViewPosition.part = session.getClientSelectedPart();
    if (session.getClientZoomPercent() > 0)
        _lastViewPosition.zoomPercent = session.getClientZoomPercent();
    if (const std::optional<bool> editMode = session.getClientEditMode())
        _lastViewPosition.editMode = *editMode;
    if (session.getVisibleArea().hasSurface())
        _lastViewPosition.visibleArea = session.getVisibleArea();
    // The cursor and the two selection ends describe one state, so they replace the
    // earlier ones together.
    if (session.getClientCursor().getHeight() > 0)
    {
        _lastViewPosition.cursor = session.getClientCursor();
        _lastViewPosition.selectionStart = session.getClientSelectionStart();
        _lastViewPosition.selectionEnd = session.getClientSelectionEnd();
    }
    if (!session.getClientCellAddress().empty())
        _lastViewPosition.cellAddress = session.getClientCellAddress();

    LOG_DBG("Doc [" << _docKey << "] remembers view position: part "
                    << _lastViewPosition.part << ", zoom " << _lastViewPosition.zoomPercent
                    << ", edit mode "
                    << _lastViewPosition.editMode << ", area "
                    << _lastViewPosition.visibleArea.getLeft() << ','
                    << _lastViewPosition.visibleArea.getTop() << ' '
                    << _lastViewPosition.visibleArea.getWidth() << 'x'
                    << _lastViewPosition.visibleArea.getHeight() << ", cursor "
                    << _lastViewPosition.cursor.getLeft() << ','
                    << _lastViewPosition.cursor.getTop() << ", selection "
                    << _lastViewPosition.selectionStart.getLeft() << ','
                    << _lastViewPosition.selectionStart.getTop() << " to "
                    << _lastViewPosition.selectionEnd.getLeft() << ','
                    << _lastViewPosition.selectionEnd.getTop() << ", cell ["
                    << _lastViewPosition.cellAddress << ']');
}

std::size_t DocumentBroker::removeSession(const std::shared_ptr<ClientSession>& session)
{
    ASSERT_CORRECT_THREAD();

    LOG_ASSERT_MSG(session, "Got null ClientSession");

    // Cancel any pending token refresh for this session.
    if (session->isRefreshingToken())
    {
        LOG_WRN("Session [" << session->getId() << "] removed while waiting for token refresh");
        session->invalidateAuthorizationToken();
        broadcastSaveResult(false, "Session closed during token refresh");
    }

    const std::string id = session->getId();
#if !MOBILEAPP
    // A session that waits for its user's first sign-in has no view yet, so it has nothing to
    // save or disconnect. A document that no other session opened ends with it.
    if (const auto it = _signInWaits.find(id); it != _signInWaits.end())
    {
        const bool hasView = it->second.again;
        _signInWaits.erase(it);
        if (!hasView)
        {
            if (_sessions.empty() && _signInWaits.empty() && !isLoaded())
                _docState.markToDestroy();
            return _sessions.size();
        }
    }
#endif // !MOBILEAPP

    try
    {
        // A session that was removed before has had its save, the upload of its presets and the
        // rescue of its clipboard. Only its disconnection and the decision whether to destroy
        // the document are left.
        const bool alreadyRemoved = session->isRemoved();
        if (!alreadyRemoved)
        {
            session->setRemoved();
            UNITWSD_CALL_INSTANCE(_unitWsd, onDocBrokerRemovingSession(_docKey, session));
        }

        // This session is removed, so these are the other views, whether this one was still live
        // or not.
        const std::size_t activeSessionCount = countActiveSessions();

        const bool lastEditableSession = session->isEditable() && !haveAnotherEditableSession(id);
        // Forcing a save when always_save_on_exit=true creates a new
        // file on disk, with a new timestamp, which makes it hard to
        // avoid uploading when there really isn't any modifications.
        // Instead, we rely on always issuing a save through forced
        // auto-save and expect Core has the correct modified flag.
        constexpr bool dontSaveIfUnmodified = true;

        // A detached document is losing this view on purpose and will open another, so keep
        // where this one was looking.
        if (isDetached() && !alreadyRemoved)
            rememberViewPosition(*session);

        LOG_INF("Removing session [" << id << "] on docKey [" << _docKey << "] with appDocId ["
                                     << _mobileAppDocId << "]. Have "
                                     << _sessions.size() << " sessions (" << activeSessionCount
                                     << " others active). IsLive: " << session->isLive()
                                     << ", IsReadOnly: " << session->isReadOnly()
                                     << ", IsAllowChangeComments: " << session->isAllowChangeComments()
                                     << ", IsAllowManageRedlines: " << session->isAllowManageRedlines()
                                     << ", IsEditable: " << session->isEditable()
                                     << ", Unloading: " << _docState.isUnloadRequested()
                                     << ", MarkToDestroy: " << _docState.isMarkedToDestroy()
                                     << ", LastEditableSession: " << lastEditableSession
                                     << ", DontSaveIfUnmodified: " << dontSaveIfUnmodified
                                     << ", IsPossiblyModified: " << isPossiblyModified()
                                     << ", AlreadyRemoved: " << alreadyRemoved);

#if !MOBILEAPP
        if (!isConvertTo() && !alreadyRemoved)
        {
            try
            {
                /// make sure to upload preset to WOPIHost, with the user's
                /// settings that wait to go up, if any, as the broker may be
                /// gone by then
                const bool bPersisted
                    = _userConfigUploadDue != std::chrono::steady_clock::time_point();
                _userConfigUploadDue = std::chrono::steady_clock::time_point();
                uploadPresetsToWopiHost(bPersisted);
            }
            catch (const std::exception& exc)
            {
                LOG_WRN("Failed to upload presets for session [" << id << "]: " << exc.what());
            }

            // Rescue the clipboard before the session goes away so its copied
            // content lands in the global SavedClipboards cache. The clipboard
            // tag is tied to this view, so once the session is gone no live one
            // can serve it; caching here lets a later paste still fetch it,
            // including from another session of the same document. The session
            // lingers in WAIT_DISCONNECT until the 'disconnected' handshake,
            // leaving time for the getclipboard response to arrive and cache.
            LOG_TRC("request/rescue clipboard on disconnect for " << session->getId());
            forwardToChild(session, "getclipboard name=shutdown-" + session->getId());
        }
#endif

        // In theory, we almost could do this here:

        // #if MOBILEAPP
        // There is always just one "session" in a mobile app, and the same one process continues
        // running, so no need to delay the disconnectSessionInternal() call. Doing it like this
        // will also get rid of the docbroker and lokit_main thread for the document quicker.

        // But, in reality it has unintended side effects on iOS because if you have done changes to
        // the document, it does get saved, but that is only to the temporary copy. It is only in
        // the document callback handler for COKitCallbackType::UNO_COMMAND_RESULT that we then call the
        // system API to save that copy back to where it came from. See the
        // COKitCallbackType::UNO_COMMAND_RESULT case in ChildSession::loKitCallback() in
        // ChildSession.cpp. If we did use the below code snippet here, the document callback would
        // get unregistered right away in Document::onUnload in Kit.cpp.

        // autoSave(isPossiblyModified(), dontSaveIfUnmodified);
        // disconnectSessionInternal(id);
        // stop("stopped");

        // So just go down the same code path as for normal Online:

        // If last editable, save (if not saving already) and
        // don't remove until after uploading to storage.
        // If always_save_on_exit=true, issue a save to guarantee uploading if necessary.
        // A detached document keeps its edits in memory for the view that is coming back,
        // so it writes nothing here. The app writes the user's own file only while the
        // document is marked as edited, and a save would clear that mark.
        if (alreadyRemoved)
        {
            // A session that waits for the Kit to confirm its disconnection is dropped now. One
            // that waits for the save and upload is disconnected after the upload, or here when
            // neither is running any more.
            if (session->inWaitDisconnected())
                finalRemoveSession(session);
            else if (!_saveManager.isSaving() && !isAsyncUploading())
                disconnectSessionInternal(session);
        }
        else if (isDetached() || !lastEditableSession ||
                 (!_saveManager.isSaving() &&
                  !autoSave(getExitSavingSession(session),
                            /*force=*/_alwaysSaveOnExit || isPossiblyModified(),
                            dontSaveIfUnmodified, /*finalWrite=*/true)))
        {
            disconnectSessionInternal(session);
        }

        // Last view going away; can destroy?
        if (activeSessionCount == 0)
        {
            if (isDetached())
            {
                // The views were dropped on purpose and one is coming back, so the
                // document outlives its last session. A save already in flight still
                // finishes; it just no longer decides the document's lifetime.
                LOG_DBG("Removing last session of a detached document. It stays loaded.");
            }
            else if (_saveManager.isSaving() || isAsyncUploading())
            {
                // Don't destroy just yet, wait until save and upload are done.
                // Notice that the save and/or upload could have been triggered
                // earlier, and not necessarily here when removing this last session.
                _docState.setUnloadRequested();
                LOG_DBG("Removing last session and will unload after saving and uploading. Setting "
                        "UnloadRequested flag.");
            }
            else if (_sessions.empty())
            {
                // Nothing to save, and we were the last.
                _docState.markToDestroy();
                LOG_DBG("No more sessions after removing last. Setting MarkToDestroy flag.");
            }
        }
        else
        {
            LOG_ASSERT_MSG(!_docState.isMarkedToDestroy(),
                           "Have active sessions while marked to destroy");
        }
    }
    catch (const std::exception& ex)
    {
        LOG_ERR("Error while removing session [" << id << "]: " << ex.what());
    }

#if !MOBILEAPP
    // Mirror the addExternalSession hook in addSession.
    if (auto poll = COOLWSD::getWebServerPoll())
    {
        const std::string docKey = _docKey;
        poll->addCallback([docKey, id]
        {
            if (auto cb = findCollabBroker(docKey))
                cb->removeExternalSession(id);
        });
    }
#endif

    return _sessions.size();
}

#if !MOBILEAPP

void DocumentBroker::sendLocalEditors(ClientSession & session) {
    ASSERT_CORRECT_THREAD();
    if (COOLWSD::ClientDocumentLoadingEnabled && !session.isReadOnly()) {
        LocalEditors const editors = findLocalEditors(_docKey);
        _localEditorsExpiry = editors.expiry;
        session.sendTextFrame(localEditorsMessage(editors.names));
    }
}

void DocumentBroker::sendLocalEditors(LocalEditors const & editors) {
    ASSERT_CORRECT_THREAD();
    _localEditorsExpiry = editors.expiry;
    std::string const message = localEditorsMessage(editors.names);
    for (auto const & pair: _sessions) {
        if (!pair.second->isReadOnly()) {
            pair.second->sendTextFrame(message);
        }
    }
}

#endif

void DocumentBroker::pushSessionsToCollabBroker()
{
    ASSERT_CORRECT_THREAD();

#if !MOBILEAPP
    struct Snapshot
    {
        std::string sessionId;
        std::string userId;
        std::string username;
        std::string avatar;
        bool editing;
    };
    std::vector<Snapshot> snapshot;
    snapshot.reserve(_sessions.size());
    for (const auto& [id, session] : _sessions)
    {
        if (!session)
            continue;
        snapshot.push_back({session->getId(), session->getUserId(),
                            session->getUserName(),
                            getAvatarOfUser(session->getUserExtraInfo()),
                            session->getClientEditMode().value_or(false)});
    }
    if (snapshot.empty())
        return;

    auto poll = COOLWSD::getWebServerPoll();
    if (!poll)
        return;
    const std::string docKey = _docKey;
    poll->addCallback([docKey, snapshot = std::move(snapshot)]
    {
        auto cb = findCollabBroker(docKey);
        if (!cb)
            return;
        for (const auto& s : snapshot)
            cb->addExternalSession(s.sessionId, s.userId,
                                   s.username, s.avatar, s.editing);
    });
#endif
}

void DocumentBroker::disconnectRemovedSessions()
{
    ASSERT_CORRECT_THREAD();

    // Disconnecting a session can drop sessions from the map, so the ones to disconnect are
    // collected first.
    std::vector<std::shared_ptr<ClientSession>> removed;
    for (const auto& pair : _sessions)
    {
        if (pair.second->isRemoved() && !pair.second->inWaitDisconnected())
            removed.push_back(pair.second);
    }

    for (const std::shared_ptr<ClientSession>& session : removed)
    {
        if (_sessions.find(session->getId()) == _sessions.end())
            continue; // Dropped by an earlier disconnection.

        LOG_TRC("Disconnecting removed session [" << session->getName() << ']');
        disconnectSessionInternal(session);
    }
}

void DocumentBroker::disconnectSessionInternal(const std::shared_ptr<ClientSession>& session)
{
    ASSERT_CORRECT_THREAD();

    LOG_ASSERT_MSG(session, "Got null ClientSession");
    LOG_ASSERT_MSG(session->isRemoved(), "Disconnecting a session that was not removed");
    const std::string id = session->getId();
    try
    {
#if !MOBILEAPP
        Admin::instance().rmDoc(_docKey, id);
        COOLWSD::dumpEndSessionTrace(getJailId(), id, _uriOrig);
        // Drop the tokens and subscriptions this view held for remote links.
        removeRemoteDocumentView(id);
#endif
        if (_docState.isUnloadRequested())
        {
            // This session is removed, and no other is active, so flag to destroy if unload is
            // requested.
            LOG_ASSERT_MSG(countActiveSessions() == 0,
                           "Unload-requested with other active sessions");
            LOG_TRC("Unload requested while disconnecting session ["
                    << id << "], having " << _sessions.size() << " sessions, marking to destroy");
            _docState.markToDestroy();
        }

        const bool lastEditableSession = session->isEditable() && !haveAnotherEditableSession(id);

        LOG_TRC("Disconnect session internal "
                << id << ", LastEditableSession: " << lastEditableSession << " destroy? "
                << _docState.isMarkedToDestroy() << " locked? " << _lockCtx->isLocked() << ", have "
                << _sessions.size() << " sessions (inclusive)");

        // Unlock the document, if last editable sessions, before we lose a token that can unlock.
        std::string error;
        // Short wait, as for the unlock while unloading: this can be reached
        // from underneath that one, where it would otherwise block on a private
        // poll for the whole connection timeout and strand the outer request.
        // It keeps that private poll, though. We are inside a poll callback
        // here, and driving our own poll from within one re-enters it.
        if (lastEditableSession && _lockCtx->isLocked() && _storage &&
            !updateStorageLockState(*session, StorageBase::LockState::UNLOCK, error,
                                    UnlockTimeoutWhileUnloading))
        {
            LOG_ERR("Failed to unlock docKey [" << _docKey
                                                << "] before disconnecting last editable session ["
                                                << session->getName() << "]: " << error);
        }

        bool hardDisconnect;
        if (session->inWaitDisconnected())
        {
            LOG_TRC("Removing session [" << id << "] while waiting for disconnected handshake");
            hardDisconnect = true;
        }
        else
        {
            // Disconnect before potentially failing and removing (won't send to removed sessions).
            LOG_DBG("Disconnecting session [" << id << "] from Kit");
            hardDisconnect = session->disconnectFromKit();

            // Clean-up and close loading sessions, if necessary. Where several documents share
            // one process the document outlives its last session, so a session loading against
            // it has a document to finish on.
            const std::size_t loadingSessions = countLoadingSessions();
            if (_sessions.size() == loadingSessions + 1 && !(DOCS_SHARE_PROCESS && isLoaded()))
            {
                // This session is the last loaded one.
                // If we remove it, the loading one(s) will never load.
                // Instead, fail the loading ones and remove them.
                failLoadingSessions(/*remove=*/true);
            }

            if (!isLoaded() &&
                _sessions.size() <= 1) // We remove the session below, so we still have it here.
            {
                if (Util::isMobileApp())
                {
                    // The kit shares our process, so there is nothing to kill. Marking the
                    // document to destroy lets the poll loop stop it once this last session is
                    // gone, which it does not do for an unloaded document otherwise.
                    LOG_INF("Session [" << session->getName() << "] disconnected but DocKey ["
                                        << _docKey
                                        << "] isn't loaded yet. Marking it to destroy");
                    _docState.markToDestroy();
                }
                else
                {
                    // We aren't even loaded and no other views--kill.
                    // If we send disconnect, we risk hanging because we flag Core for
                    // quiting via unipoll, but Core would still continue loading.
                    // If at the end of loading it shows a dialog (such as the macro or
                    // csv import dialogs), it will wait for their dismissal indefinitely.
                    // Neither would our load-timeout kick in, since we would be gone.
                    LOG_INF("Session [" << session->getName() << "] disconnected but DocKey ["
                                        << _docKey
                                        << "] isn't loaded yet. Terminating the child roughly");
                    if (_childProcess)
                        _childProcess->terminate();

                    stop("Disconnected before loading");
                }
            }
        }

        if (hardDisconnect)
            finalRemoveSession(session);
        // else wait for disconnected.
    }
    catch (const std::exception& ex)
    {
        LOG_ERR("Error while disconnecting session [" << id << "]: " << ex.what());
    }
}

void DocumentBroker::finalRemoveSession(const std::shared_ptr<ClientSession>& session)
{
    ASSERT_CORRECT_THREAD();

    LOG_ASSERT_MSG(session, "Got null ClientSession");
    const std::string sessionId = session->getId();
    try
    {
        // Notify test code before removal.
        UNITWSD_CALL_INSTANCE(_unitWsd, onDocBrokerRemoveSession(_docKey, session));

        const bool readonly = session->isReadOnly();
        session->dispose();

#if !MOBILEAPP
        // Withdraws its question, as nobody waits for the answer.
        _labelRequests.erase(sessionId);
#endif

        // Remove. The caller must have a reference to the session
        // in question, lest we destroy from underneath them.
        _sessions.erase(sessionId);

        // Whoever is left may now be alone, and a change they make would be
        // felt here after all.
        sendDocumentSettingsLive();

        LOG_TRC("Removed " << (readonly ? "" : "non-") << "readonly session [" << sessionId
                           << "] from docKey [" << _docKey << "] to have " << _sessions.size()
                           << " session(s): " <<
                [&](auto& log)
                {
                    ASSERT_CORRECT_THREAD();
                    for (const auto& pair : _sessions)
                        log << pair.second->getId() << ' ';
                });
    }
    catch (const std::exception& ex)
    {
        LOG_ERR("Error while removing session [" << sessionId << "]: " << ex.what());
    }
}

void DocumentBroker::parkSession(const std::shared_ptr<ClientSession>& session)
{
    ASSERT_CORRECT_THREAD();
    LOG_ASSERT_MSG(session, "Got null ClientSession");

    session->park();
    forwardToChild(session, "viewparked value=1");
}

#if !MOBILEAPP
bool DocumentBroker::unparkSession(std::string_view reconnectToken,
                                   const std::shared_ptr<WebSocketHandler>& ws,
                                   const Poco::URI& uriPublic, bool isReadOnly,
                                   const WOPIFileInfo* wopiFileInfo)
{
    ASSERT_CORRECT_THREAD();
    LOG_ASSERT_MSG(ws, "Need a connection");

    std::shared_ptr<ClientSession> session;
    for (const auto& it : _sessions)
    {
        if (!it.second->getReconnectTokens().matches(reconnectToken))
            continue;
        if (it.second->isRemoved() || (!it.second->isParked() && !it.second->isLive()))
            continue; // Still loading, or already on its way out.
        session = it.second;
        break;
    }

    if (!session)
        return false;

    // The view the browser asks for has the user and permissions of this request. A session with
    // another user or other permissions is a different view, so a new one is made.
    if (session->isReadOnly() != isReadOnly ||
        (wopiFileInfo && (session->getUserId() != wopiFileInfo->getUserId() ||
                          session->getWritePermission() != wopiFileInfo->getUserCanWrite())))
    {
        LOG_INF("Session [" << session->getName()
                            << "] has another user or other permissions than this request");
        return false;
    }

    LOG_INF("Reattaching session [" << session->getName() << "] for [" << _docKey << ']');

    static constexpr std::string_view statusReady = "progress: { \"id\":\"ready\" }";
    ws->sendTextMessage(statusReady);

    session->unpark(ws, uriPublic);
    forwardToChild(session, "viewparked value=0");

    return true;
}
#endif // !MOBILEAPP

std::shared_ptr<ClientSession> DocumentBroker::createNewClientSession(
    const std::shared_ptr<ProtocolHandlerInterface> &ws,
    const std::string& id,
    const Poco::URI& uriPublic,
    const bool isReadOnly,
    const RequestDetails &requestDetails)
{
    ASSERT_CORRECT_THREAD();

    LOG_TRC("Creating new client session " << (isReadOnly ? "readonly" : "non-readonly")
                                           << " session [" << id << "] to docKey ["
                                           << requestDetails.getDocKey() << ']');

    try
    {
        if (isMarkedToDestroy() || _docState.isCloseRequested())
        {
            LOG_WRN("DocBroker [" << getDocKey()
                                  << "] is unloading. Rejecting client request to load session ["
                                  << id << ']');
            if (ws)
            {
                static constexpr std::string_view msg("error: cmd=load kind=docunloading");
                ws->sendTextMessage(msg);
                ws->shutdown(true, msg);
            }

            return nullptr;
        }

#if !MOBILEAPP
        // A session of a document that is in conflict with a /cool/collab upload waits like one of
        // an unloading document while a user here decides (as the version here is the one that
        // the upload replaced):
        if (_documentChangedInStorage && _documentChangedInStorageByCollab
            && countActiveSessions() > 0) {
            LOG_INF(
                "DocBroker [" << getDocKey() << "] is in conflict with storage. Rejecting client"
                " request to load session [" << id << "] until a user decides");
            if (ws) {
                std::set<std::string> userNames;
                for (auto const & pair: _sessions) {
                    if (pair.second->isLiveAndNotRemoved()) {
                        userNames.insert(pair.second->getUserName());
                    }
                }
                std::string names;
                for (std::string const & name: userNames) {
                    names += (names.empty() ? "" : ", ") + name;
                }
                static constexpr std::string_view reason(
                    "error: cmd=load kind=docunloading:collabconflict");
                std::string const msg(std::string(reason) + " username=" + Uri::encode(names));
                ws->sendTextMessage(msg);
                ws->shutdown(true, reason);
            }

            return nullptr;
        }
#endif

        // Now we have a DocumentBroker and we're ready to process client commands.
        if (ws)
        {
            static constexpr std::string_view statusReady = "progress: { \"id\":\"ready\" }";
            LOG_TRC("Sending to Client [" << statusReady << ']');
            ws->sendTextMessage(statusReady);
        }

        // The compact /cool/ws?WOPISrc=... URL supersedes the legacy
        // /cool/<encoded-document-URI>/ws URL. The browser connects over the
        // compact URL by default and only drops to the legacy URL when a
        // reverse proxy fails to tunnel the compact one. So a WOPI connection
        // still arriving on the legacy URL means that fallback happened. Flag
        // it in the server audit so the admin hears about the proxy that needs
        // fixing.
#if !MOBILEAPP && !WASMAPP
        if (!requestDetails.isCool2() &&
            !requestDetails.getField(RequestDetails::Field::WOPISrc).empty())
        {
            _serverAudit.set("wsurl", "not_recommended");
        }
#endif

#if !MOBILEAPP
        // fold this document's audit into the admin console's instance view
        if (!_serverAudit.isDisabled())
            Admin::instance().mergeServerAudit(_serverAudit.getEntries());

#endif

        // In case of WOPI, if this session is not set as readonly, it might be set so
        // later after making a call to WOPI host which tells us the permission on files
        // (UserCanWrite param).
        auto session = std::make_shared<ClientSession>(ws, id, shared_from_this(), uriPublic, isReadOnly, requestDetails);
        session->construct();

        keepLoaded("a new client has connected");

        return session;
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Exception while preparing session [" << id << "]: " << exc.what());
    }

    if (ws)
    {
        static constexpr std::string_view msg("error: cmd=internal kind=load");
        ws->sendTextMessage(msg);
        ws->shutdown(true, msg);
    }

    return nullptr;
}

bool DocumentBroker::addCallback(const SocketPoll::CallbackFn& fn)
{
    return _poll->addCallback(fn);
}

void DocumentBroker::endActivity()
{
    LOG_DBG("Ending [" << DocumentState::name(_docState.activity()) << "] activity");
    _docState.setActivity(DocumentState::Activity::None);

#if !MOBILEAPP
    // A security label change waits for the activity to end before it is saved, and the poll
    // loop saves it on its next pass.
    if (_labelGenerationInSave < _labelGeneration)
        _poll->wakeup();
#endif
}

void DocumentBroker::onSecurityLabelChanged(
    [[maybe_unused]] const std::shared_ptr<ClientSession>& session,
    [[maybe_unused]] const FilePlugin::SecurityLabelChange& change,
    [[maybe_unused]] std::uint32_t requestId)
{
    ASSERT_CORRECT_THREAD();

#if !MOBILEAPP
    ++_labelGeneration;
    if (change.action == "removed")
        _labelGenerationRemoved = _labelGeneration;

    _labelSession = session;
    LOG_INF("Security label change #" << _labelGeneration << " in session [" << session->getId()
                                      << "] of docKey [" << _docKey
                                      << "]. Saving it, for the host to re-check access");

    // The plugin already allowed this label, so a second run would only say the same again.
    bool allowed = false;
    const auto it = requestId ? _labelRequests.find(session->getId()) : _labelRequests.end();
    if (it != _labelRequests.end() && it->second.id == requestId)
    {
        allowed = it->second.allowed && it->second.label == change.label;
        _labelRequests.erase(it);
    }

    if (!allowed)
        tellFilePluginLabelChanged(session, change);
    saveForSecurityLabel();
#endif
}

void DocumentBroker::askFilePluginAboutLabel(
    [[maybe_unused]] const std::shared_ptr<ClientSession>& session,
    [[maybe_unused]] std::uint32_t requestId,
    [[maybe_unused]] const FilePlugin::SecurityLabelChange& change)
{
    ASSERT_CORRECT_THREAD();

#if !MOBILEAPP
    const std::string sessionId = session->getId();
    if (requestId == 0)
    {
        LOG_ERR("Security label request without an id in session [" << sessionId
                                                                     << "] of docKey [" << _docKey
                                                                     << ']');
        return;
    }

    // The kit asks one question at a time, so an older request of the session is gone there. It
    // still gets its answer, as every request does.
    const auto old = _labelRequests.find(sessionId);
    if (old != _labelRequests.end())
    {
        const std::uint32_t oldId = old->second.id;
        const bool waiting = !old->second.allowed;
        _labelRequests.erase(old);
        if (waiting)
            answerLabelRequest(session, oldId, FilePlugin::Access::Failed);
    }

    LOG_INF("Asking the file plugin about security label request #"
            << requestId << " of session [" << sessionId << "] of docKey [" << _docKey << ']');
    LabelRequest& request = _labelRequests[sessionId];
    request.id = requestId;
    request.label = change.label;

    // The plugin answers later, from the poll, so the request is in place by then.
    WopiStorage* wopiStorage = dynamic_cast<WopiStorage*>(_storage.get());
    if (wopiStorage && FilePlugin::isEnabled())
    {
        std::weak_ptr<ClientSession> weakSession = session;
        request.question = wopiStorage->tellLabelChanged(
            session->getAuthorization(), change, _poll,
            [this, weakSession, sessionId, requestId](FilePlugin::Access access)
            {
                ASSERT_CORRECT_THREAD();
                const auto it = _labelRequests.find(sessionId);
                if (it == _labelRequests.end() || it->second.id != requestId)
                    return;

                LOG_INF("The file plugin answers " << access << " to security label request #"
                                                   << requestId << " of session [" << sessionId
                                                   << "] of docKey [" << _docKey << ']');
                if (access == FilePlugin::Access::Allowed)
                {
                    it->second.allowed = true;
                    it->second.question.reset();
                }
                else
                    _labelRequests.erase(it);

                if (const std::shared_ptr<ClientSession> asking = weakSession.lock())
                    answerLabelRequest(asking, requestId, access);
            });
    }

    // The plugin may have dropped the command since the document was loaded.
    if (!request.question)
    {
        LOG_WRN("The file plugin cannot check security label request #"
                << requestId << " of session [" << sessionId << "] of docKey [" << _docKey
                << ']');
        _labelRequests.erase(sessionId);
        answerLabelRequest(session, requestId, FilePlugin::Access::Failed);
    }
#endif
}

#if !MOBILEAPP
void DocumentBroker::answerLabelRequest(const std::shared_ptr<ClientSession>& session,
                                        std::uint32_t requestId, FilePlugin::Access access)
{
    ASSERT_CORRECT_THREAD();

    std::string result = "failed";
    if (access == FilePlugin::Access::Allowed)
        result = "allowed";
    else if (access == FilePlugin::Access::Refused)
        result = "refused";

    Poco::JSON::Object::Ptr arguments = new Poco::JSON::Object();
    arguments->set("RequestId", JsonUtil::makePropertyValue("uint32", requestId));
    arguments->set("Result", JsonUtil::makePropertyValue("string", result));
    const std::string message = "uno .uno:SecurityLabelAnswer " + JsonUtil::jsonToString(arguments);
    forwardToChild(session, message);
    UNITWSD_CALL_INSTANCE(_unitWsd, onFilePluginLabelRequestAnswer(_docKey, message));
}
#endif // !MOBILEAPP

bool DocumentBroker::sendTextFrameToKit(const std::string& message)
{
    ASSERT_CORRECT_THREAD();

    if (!_childProcess)
    {
        LOG_DBG("No kit child to send [" << COOLProtocol::getAbbreviatedMessage(message) << "] to");
        return false;
    }

    return _childProcess->sendTextFrame(message);
}

#if (defined(ENABLE_PYTHON_COMPUTE) && ENABLE_PYTHON_COMPUTE) && !MOBILEAPP
namespace
{
/// =PY() requests POSTed at once per document; more wait, in order, in the per-document
/// queue. The queue needs no cap of its own: the AddIn hands the kit at most
/// 16 x max_payload_bytes of requests without a result (bridge.cxx kHandedOffPayloads).
constexpr std::size_t MAX_PYTHON_COMPUTE_IN_FLIGHT = 8;
/// Default of security.python_compute.timeout_secs, also used for a value <= 0.
constexpr int DEFAULT_PYTHON_COMPUTE_TIMEOUT_SECS = 60;
/// Default of security.python_compute.max_payload_bytes, also used for a value <= 0.
constexpr int DEFAULT_PYTHON_COMPUTE_MAX_PAYLOAD_BYTES = 16 * 1024 * 1024;

int pythonComputeMaxPayload()
{
    const int bytes = ConfigUtil::getConfigValue<int>("security.python_compute.max_payload_bytes",
                                                      DEFAULT_PYTHON_COMPUTE_MAX_PAYLOAD_BYTES);
    return bytes > 0 ? bytes : DEFAULT_PYTHON_COMPUTE_MAX_PAYLOAD_BYTES;
}

/// Strict UTF-8, as the AddIn decodes it: no overlong, surrogate or >U+10FFFF sequences.
bool isStrictUtf8(std::string_view str)
{
    const auto* bytes = reinterpret_cast<const unsigned char*>(str.data());
    for (std::size_t i = 0; i < str.size();)
    {
        const int len = bytes[i] < 0x80 ? 1 : bytes[i] < 0xE0 ? 2 : bytes[i] < 0xF0 ? 3 : 4;
        if (str.size() - i < static_cast<std::size_t>(len)
            || !Poco::UTF8Encoding::isLegal(bytes + i, len))
            return false;
        i += len;
    }
    return true;
}

/// Releases a request's in-flight slot exactly once, also if a handler never runs
/// (only at teardown, when the kit goes away too).
class PythonComputeSlot final
{
public:
    explicit PythonComputeSlot(std::function<void()> release)
        : _release(std::move(release))
    {
    }
    ~PythonComputeSlot() { release(); }
    void release() noexcept
    {
        if (!_release)
            return;
        try
        {
            auto fn = std::move(_release);
            _release = nullptr;
            fn();
        }
        catch (const std::exception& ex)
        {
            LOG_ERR_S("Python compute: slot release failed: " << ex.what());
        }
    }

private:
    std::function<void()> _release;
};
} // namespace

void DocumentBroker::replyPythonComputeError(const std::string& id, const std::string& error)
try
{
    // coolwsd's own errors are transient for the AddIn: it retries after its retry window.
    Poco::JSON::Object::Ptr obj = new Poco::JSON::Object();
    if (!id.empty())
        obj->set("id", id);
    obj->set("status", "error");
    obj->set("error", error);
    obj->set("transient", true);
    std::ostringstream oss;
    obj->stringify(oss);
    sendTextFrameToKit("pythoncomputeresult: " + oss.str());
}
catch (const std::exception& ex)
{
    // Only if the kit socket is gone; the kit then exits.
    LOG_ERR("Python compute: error reply failed id=[" << id << "]: " << ex.what());
}

void DocumentBroker::handlePythonComputeRequest(const std::shared_ptr<Message>& payload)
{
    ASSERT_CORRECT_THREAD();
    std::string requestId;
    try
    {
        std::string json(Util::trimmed(payload->jsonString()));
        Poco::JSON::Object::Ptr reqObj;
        if (json.empty() || !JsonUtil::parseJSON(json, reqObj) || !reqObj)
        {
            LOG_WRN("Python compute: invalid request bytes=" << json.size());
            return; // no id: nothing to reply to
        }
        JsonUtil::findJSONValue(reqObj, "id", requestId);
        if (requestId.empty())
        {
            LOG_WRN("Python compute: request without id");
            return;
        }

        if (_stop)
        {
            // Teardown has cancelled everything; the AddIn goes away with the kit.
            LOG_DBG("Python compute: broker stopping; dropped id=[" << requestId << ']');
            return;
        }

        if (!ConfigUtil::getConfigValue<bool>("security.python_compute.enable", false))
        {
            LOG_INF("Python compute: disabled; rejecting id=[" << requestId << ']');
            replyPythonComputeError(requestId, "Python compute is disabled");
            return;
        }

        if (json.size() > static_cast<std::size_t>(pythonComputeMaxPayload()))
        {
            LOG_WRN("Python compute: request too large id=[" << requestId << "] bytes=" << json.size());
            replyPythonComputeError(requestId, "too_large");
            return;
        }

        if (_pythonComputeInFlight.size() < MAX_PYTHON_COMPUTE_IN_FLIGHT)
        {
            startPythonCompute(requestId, std::move(json)); // keep requestId for the catch
            return;
        }

        LOG_DBG("Python compute: queued id=[" << requestId << "] queue=" << _pythonComputeQueue.size() + 1);
        _pythonComputeQueue.push_back(PythonComputeQueued{ requestId, std::move(json) });
    }
    catch (const std::exception& ex)
    {
        LOG_ERR("Python compute: request failed id=[" << requestId << "]: " << ex.what());
        if (!requestId.empty())
            replyPythonComputeError(requestId, "Python compute request failed");
    }
}

void DocumentBroker::startPythonCompute(std::string id, std::string json)
{
    ASSERT_CORRECT_THREAD();
    if (_stop)
        return;
    try
    {
        const std::string url = ConfigUtil::getConfigValue<std::string>(
            "security.python_compute.url", "http://localhost:8000/v1/execute");
        if (url.empty())
        {
            replyPythonComputeError(id, "python_compute.url is empty");
            return;
        }

        const Poco::URI uri(url); // throws on a malformed URL
        if (HostUtil::isForbiddenKitHost(uri.getHost()))
        {
            LOG_WRN("Rejected python compute request to host not in KIT allowlist ["
                    << Anonymizer::anonymizeUrl(url) << ']');
            replyPythonComputeError(id, "Target host \"" + uri.getHost()
                                            + "\" is not in the allowed host list, contact your "
                                              "administrator");
            return;
        }

        int timeoutSec = ConfigUtil::getConfigValue<int>("security.python_compute.timeout_secs",
                                                         DEFAULT_PYTHON_COMPUTE_TIMEOUT_SECS);
        if (timeoutSec <= 0)
            timeoutSec = DEFAULT_PYTHON_COMPUTE_TIMEOUT_SECS;

        std::shared_ptr<http::Session> httpSession = http::Session::create(url);
        if (!httpSession)
        {
            replyPythonComputeError(id, "Failed to create HTTP session");
            return;
        }
        httpSession->setTimeout(std::chrono::seconds(timeoutSec));

        // Handlers hold only a weak broker: an in-flight POST never keeps the broker alive.
        const std::weak_ptr<DocumentBroker> weakBroker = shared_from_this();
        // The slot posts the release to the broker poll and locks the broker only there,
        // so whichever thread drops the last Session reference never owns the broker.
        const std::weak_ptr<SocketPoll> weakPoll = getPoll();
        auto slot = std::make_shared<PythonComputeSlot>([weakPoll, weakBroker, id]() {
            if (auto poll = weakPoll.lock())
                poll->addCallback([weakBroker, id]() {
                    if (auto broker = weakBroker.lock())
                        broker->finishPythonCompute(id);
                });
        });
        auto reply = [weakBroker](const std::string& body) {
            if (auto broker = weakBroker.lock())
                broker->sendTextFrameToKit("pythoncomputeresult: " + body);
        };
        auto replyError = [weakBroker, id](const std::string& error) {
            if (auto broker = weakBroker.lock())
                broker->replyPythonComputeError(id, error);
        };

        httpSession->setFinishedHandler(
            [id, slot, reply, replyError](const std::shared_ptr<http::Session>& session) {
                try
                {
                    const std::shared_ptr<const http::Response> response = session->response();
                    if (!response || response->state() == http::Response::State::Timeout)
                        replyError("Request timeout");
                    else if (response->state() != http::Response::State::Complete)
                        // Refused or broken connection, or a reply over max_payload_bytes:
                        // the parser cannot tell them apart.
                        replyError("Network error or reply over max_payload_bytes");
                    else
                    {
                        const int statusCode = static_cast<int>(response->statusLine().statusCode());
                        LOG_INF_S("Python compute: HTTP " << statusCode << " id=[" << id
                                                          << "] bodyBytes=" << response->getBody().size());
                        Poco::JSON::Object::Ptr obj;
                        const bool isJson = JsonUtil::parseJSON(response->getBody(), obj) && obj;
                        if (statusCode != 200)
                        {
                            // Only a 200 body is a real result. Any other status (401 from a
                            // wrong api_key, 5xx, 429...) is transient: retried after the
                            // AddIn's window, never cached for the document's life. The body
                            // goes on only as the error text of coolwsd's own reply: its
                            // "error" string, else the whole body as a string. Invalid UTF-8
                            // would make the AddIn reject, and cache, the reply.
                            std::string error;
                            if (isJson)
                            {
                                const Poco::Dynamic::Var var = obj->get("error");
                                if (var.isString())
                                    error = var.extract<std::string>();
                            }
                            if (error.empty() && isStrictUtf8(response->getBody()))
                                error = response->getBody();
                            replyError(error.empty()
                                           ? "Python compute HTTP " + std::to_string(statusCode)
                                           : error);
                        }
                        else if (!isJson)
                            replyError("Python compute returned non-JSON body");
                        else
                        {
                            // Always stamp the request id; never trust the service's.
                            obj->set("id", id);
                            std::ostringstream oss;
                            obj->stringify(oss);
                            reply(oss.str());
                        }
                    }
                }
                catch (const std::exception& ex)
                {
                    LOG_ERR_S("Python compute: result handling failed id=[" << id << "]: " << ex.what());
                    replyError("Python compute result handling failed");
                }
                slot->release();
            });

        httpSession->setConnectFailHandler(
            [id, slot, replyError](const std::shared_ptr<http::Session>&) {
                LOG_WRN_S("Python compute: network error id=[" << id << ']');
                try
                {
                    replyError("Network error reaching Python compute service");
                }
                catch (const std::exception& ex)
                {
                    LOG_ERR_S("Python compute: error reply failed id=[" << id << "]: " << ex.what());
                }
                slot->release();
            });

        http::Request httpRequest(uri.getPathAndQuery());
        httpRequest.setVerb(http::Request::VERB_POST);
        httpRequest.set("Content-Type", "application/json");
        // Send Bearer only when a key is set.
        const std::string apiKey =
            ConfigUtil::getConfigValue<std::string>("security.python_compute.api_key", "");
        if (!apiKey.empty())
            httpRequest.set("Authorization", "Bearer " + apiKey);
        httpRequest.setBody(std::move(json), "application/json");

        LOG_INF("Python compute: POST id=[" << id << "] timeoutSec=" << timeoutSec
                                            << " auth=" << (apiKey.empty() ? "no" : "yes")
                                            << " inFlight=" << _pythonComputeInFlight.size() + 1
                                            << " to " << Anonymizer::anonymizeUrl(url));
        _pythonComputeInFlight[id] = httpSession;
        // Single attempt: formula execution is not idempotent.
        // On failure asyncRequest() has already run the connect-fail handler above:
        // it replied the error to the kit and released the slot.
        if (!httpSession->asyncRequest(httpRequest, _poll))
        {
            LOG_WRN("Python compute: asyncRequest failed id=[" << id << ']');
            return;
        }
        httpSession->response()->setBodySizeLimit(pythonComputeMaxPayload());
    }
    catch (const std::exception& ex)
    {
        LOG_ERR("Python compute: POST failed id=[" << id << "]: " << ex.what());
        _pythonComputeInFlight.erase(id);
        replyPythonComputeError(id, "Python compute request failed");
    }
}

void DocumentBroker::finishPythonCompute(const std::string& id)
{
    ASSERT_CORRECT_THREAD();
    _pythonComputeInFlight.erase(id);
    while (_pythonComputeInFlight.size() < MAX_PYTHON_COMPUTE_IN_FLIGHT
           && !_pythonComputeQueue.empty() && !_stop)
    {
        PythonComputeQueued next = std::move(_pythonComputeQueue.front());
        _pythonComputeQueue.pop_front();
        startPythonCompute(std::move(next.id), std::move(next.json));
    }
}

void DocumentBroker::shutdownPythonCompute()
{
    ASSERT_CORRECT_THREAD();
    if (_pythonComputeQueue.empty() && _pythonComputeInFlight.empty())
        return;
    LOG_INF("Python compute: cancelling " << _pythonComputeInFlight.size() << " in flight, "
                                          << _pythonComputeQueue.size() << " queued");
    _pythonComputeQueue.clear();
    // Move out first: asyncShutdown may run handlers that call finishPythonCompute.
    auto inFlight = std::move(_pythonComputeInFlight);
    _pythonComputeInFlight.clear();
    for (auto& [id, weakSession] : inFlight)
        if (auto session = weakSession.lock())
            session->asyncShutdown();
}
#endif // ENABLE_PYTHON_COMPUTE && !MOBILEAPP

std::shared_ptr<ClientSession> DocumentBroker::findSessionByViewId(int viewId) const
{
    ASSERT_CORRECT_THREAD();

    for (const auto& pair : _sessions)
    {
        if (pair.second->getKitViewId() == viewId && !pair.second->isRemoved())
            return pair.second;
    }

    return nullptr;
}

#if !MOBILEAPP
void DocumentBroker::setRemoteDocumentSources(const std::vector<RemoteLinkRegistration>& links)
{
    _remoteLinks.setSources(*this, links);
}

void DocumentBroker::setRemoteDocumentNamedSources(std::vector<std::string> names,
                                                   std::map<std::string, std::string> displayNames,
                                                   std::set<std::string> keptOnly)
{
    _remoteLinks.setNamedSources(*this, std::move(names), std::move(displayNames),
                                 std::move(keptOnly));
}

void DocumentBroker::setRemoteDocumentViewToken(const std::string& tag,
                                                const std::string& wopiSrc,
                                                const std::string& accessToken)
{
    _remoteLinks.setViewToken(*this, tag, wopiSrc, accessToken);
}

void DocumentBroker::enableRemoteDocumentLinkAccess(const std::string& tag)
{
    _remoteLinks.enableViewLinkAccess(*this, tag);
}

void DocumentBroker::completeRemoteDocumentLinkAccess(
    const std::string& tag, const std::vector<std::string>& persistentLinks, unsigned statusCode,
    const std::string& body)
{
    _remoteLinks.completeLinkAccess(*this, tag, persistentLinks, statusCode, body);
}

void DocumentBroker::resolveRemoteDocumentSource(const std::string& tag,
                                                 const std::string& persistentLink)
{
    _remoteLinks.resolveSource(*this, tag, persistentLink);
}

bool DocumentBroker::registerRemoteDocumentLinks(const std::string& oneTimeToken,
                                                 const std::string& documentAccessToken,
                                                 const std::vector<RemoteLinkRegistration>& links)
{
    ASSERT_CORRECT_THREAD();

    // The tokens are private to the views the request names, not to every view
    // of the document. Nothing is recorded for a request that names none.
    bool registered = false;
    for (const auto& it : _sessions)
    {
        const bool byOneTimeToken =
            !oneTimeToken.empty() && it.second->matchesLinkToken(oneTimeToken);
        // The same user may hold several views, each of them gets the tokens.
        const bool byAccessToken = !byOneTimeToken && !documentAccessToken.empty() &&
                                   it.second->getAuthorization().matchesToken(documentAccessToken);
        // The remote links are the same for every view, so only a view that may change the
        // document records them.
        if ((!byOneTimeToken && !byAccessToken) || !it.second->canChangeDocument())
            continue;

        for (const RemoteLinkRegistration& link : links)
            setRemoteDocumentViewToken(it.first, link.wopiSrc, link.accessToken);

        // Consume the one-time token and hand the view its next one.
        if (byOneTimeToken)
            it.second->rotateLinkToken(/*notifyClient=*/true);

        registered = true;
    }

    // The tokens of every view the request names are recorded first, so the list each of them
    // gets for a new source names the document from the start, and only the other views ask
    // their storage for it.
    if (registered)
        setRemoteDocumentSources(links);

    return registered;
}

bool DocumentBroker::keepRemoteDocumentSource(const std::shared_ptr<ClientSession>& session,
                                              const std::string& persistentLink, bool keep)
{
    ASSERT_CORRECT_THREAD();

    if (!RemoteDocumentBroker::isEnabled())
        return false;

    std::string message = std::string("slidelink ") + (keep ? "addsource" : "removesource") +
                          " source=" + Uri::encode(persistentLink);
    if (keep)
    {
        // The document records the name the remote link goes by, so only a link on the list
        // that the view can read is kept.
        const std::optional<std::string> name =
            _remoteLinks.listedName(session->getId(), persistentLink);
        if (!name)
            return false;
        if (!name->empty())
            message += " name=" + Uri::encode(*name);
    }

    return forwardToChild(session, message);
}

bool DocumentBroker::removeRemoteDocumentSource(const std::string& persistentLink)
{
    ASSERT_CORRECT_THREAD();

    const bool forgotten = _remoteLinks.forgetKeptSource(*this, persistentLink);
    return _remoteLinks.removeSource(*this, persistentLink) || forgotten;
}

void DocumentBroker::handleRemoteDocumentSubscribe(const std::string& tag,
                                                   const std::string& persistentLink,
                                                   const bool subscribe)
{
    _remoteLinks.handleSubscribe(*this, tag, persistentLink, subscribe);
}

void DocumentBroker::sendRemoteDocumentEvent(const std::string& tag,
                                             const std::string& encodedWopiSrc,
                                             const std::string& eventArguments)
{
    _remoteLinks.onRemoteEvent(*this, tag, encodedWopiSrc, eventArguments);
}

std::shared_ptr<ClientSession> DocumentBroker::findSession(const std::string& id) const
{
    ASSERT_CORRECT_THREAD();

    const auto it = _sessions.find(id);
    return it != _sessions.end() ? it->second : nullptr;
}

std::vector<std::string> DocumentBroker::getSessionIds() const
{
    ASSERT_CORRECT_THREAD();

    std::vector<std::string> ids;
    ids.reserve(_sessions.size());
    for (const auto& it : _sessions)
        ids.push_back(it.first);

    return ids;
}

void DocumentBroker::sendRemoteDocumentCommand(const std::string& tag,
                                               const std::string& persistentLink,
                                               const std::string& command)
{
    _remoteLinks.sendCommand(*this, tag, persistentLink, command);
}

void DocumentBroker::sendRemoteDocumentCommandResult(const std::string& tag,
                                                     const std::string& encodedWopiSrc,
                                                     const std::vector<char>& payload)
{
    ASSERT_CORRECT_THREAD();

    // The tag is the requesting view's session id.
    const auto it = _sessions.find(tag);
    if (it == _sessions.end())
    {
        LOG_DBG("No view [" << tag << "] for a remote document reply on [" << _docKey << ']');
        return;
    }

    // The broker names the remote by its WOPISrc, and the view knows it by the persistent link
    // of the remote link recorded at that address.
    const std::string persistentLink =
        _remoteLinks.persistentLinkOf(Uri::decode(encodedWopiSrc));
    if (persistentLink.empty())
    {
        LOG_DBG("No remote link of [" << _docKey
                                      << "] stands for the remote document that answered");
        return;
    }

    const std::string header = "remotedoccommandresult: source=" + Uri::encode(persistentLink);

#if !MOBILEAPP
    // The pages a source wrote are the one reply the client is not handed as it stands. They
    // are written into the staging area of this document's jail, and the client is told the
    // name they were staged under, which is what an insert or a link update then names. A
    // path of another jail is nothing a client is given, and the presentation itself has no
    // business travelling on to the browser.
    static constexpr std::string_view ExportPrefix = "exportslides: ";
    if (COOLProtocol::matchPrefix(ExportPrefix, payload))
    {
        const std::string_view body(payload.data() + ExportPrefix.size(),
                                    payload.size() - ExportPrefix.size());
        const std::string stagedName = stageExportedSlides(body);
        std::string status = "{\"status\":\"failed\"}";
        if (!stagedName.empty())
        {
            status = "{\"status\":\"staged\",\"name\":\"" +
                     JsonUtil::escapeJSONValue(stagedName) + "\"}";
        }
        else if (!body.empty() && body.size() <= 256 &&
                 body.find('\n') == std::string_view::npos)
        {
            // A source that wrote no pages says why in its answer, which is one line and the
            // whole of it. An answer carrying pages holds a header line and then the file, so
            // one that could not be staged tells the client that much and no more.
            status = std::string(body);
        }

        const std::string answer = header + "\nexportslides: " + status;
        it->second->sendTextFrame(answer);
        return;
    }
#endif // !MOBILEAPP

    std::string frame = header + '\n';
    frame.append(payload.begin(), payload.end());
    it->second->sendBinaryFrame(frame.data(), frame.size());
}

void DocumentBroker::addToIncomingDocKeyChain(const std::string& docKeyChain)
{
    _remoteLinks.addToIncomingDocKeyChain(*this, docKeyChain);
}

void DocumentBroker::refuseRemoteSubscription(const std::string& tag, const std::string& wopiSrc,
                                              const std::string& kind)
{
    _remoteLinks.refuseSubscription(*this, tag, wopiSrc, kind);
}

void DocumentBroker::removeRemoteDocumentView(const std::string& tag)
{
    _remoteLinks.removeView(*this, tag);
}

#endif // !MOBILEAPP

bool DocumentBroker::isKnownAccessToken(const std::string& accessToken) const
{
    ASSERT_CORRECT_THREAD();

    if (accessToken.empty())
        return false;

    for (const auto& it : _sessions)
    {
        if (it.second->getAuthorization().matchesToken(accessToken))
            return true;
    }

    return false;
}

void DocumentBroker::addSocketToPoll(const std::shared_ptr<StreamSocket>& socket)
{
    _poll->insertNewSocket(socket);
}

std::weak_ptr<SocketPoll> DocumentBroker::getPoll() const
{
    return _poll;
}

void DocumentBroker::alertAllUsers(const std::string& msg)
{
    ASSERT_CORRECT_THREAD();

    if (UNITWSD_CALL_INSTANCE(_unitWsd, filterAlertAllusers(msg)))
        return;

    auto payload = std::make_shared<Message>(msg, Message::Dir::Out);

    LOG_DBG("Alerting all users of [" << _docKey << "]: " << msg);
    for (const auto& it : _sessions)
    {
        if (!it.second->inWaitDisconnected())
            it.second->enqueueSendMessage(payload);
    }
}

#if !MOBILEAPP
void DocumentBroker::syncBrowserSettings(const std::string& userId, const std::string& json)
{
    ASSERT_CORRECT_THREAD();
    LOG_DBG("Updating browsersetting with json[" << json
                                                 << "] for all sessions with userId [" << userId
                                                 << ']');

    for (const auto& it : _sessions)
    {
        if (it.second->getUserId() != userId)
            continue;

        try
        {
            LOG_TRC("Updating browsersetting with json[" << json << "] for session["
                                                         << it.second->getId() << ']');
            it.second->updateBrowserSettingsJSON(json);
        }
        catch (const std::exception& exc)
        {
            LOG_WRN("Failed to update browsersetting json for session["
                    << it.second->getId() << "] with error[" << exc.what()
                    << "], skipping the browsersetting upload step");
            return;
        }
    }
}

Poco::URI DocumentBroker::getPresetUploadBaseUrl(const Poco::URI& uriObject)
{
    std::string path = uriObject.getPath();
    size_t pos = path.find("/files/");
    if (pos != std::string::npos)
        path = path.substr(0, pos);
    path.append("/settings/upload");
    Poco::URI result(uriObject);
    result.setPath(path);
    return result;
}

void DocumentBroker::flushUserConfigUpload()
{
    if (_userConfigUploadDue == std::chrono::steady_clock::time_point())
        return;

    _userConfigUploadDue = std::chrono::steady_clock::time_point();
    try
    {
        uploadPresetsToWopiHost(/*bPersisted=*/true);
    }
    catch (const std::exception& exc)
    {
        LOG_WRN("Failed to upload the user's settings for docKey [" << _docKey
                                                                   << "]: " << exc.what());
    }
}

void DocumentBroker::uploadPresetsToWopiHost(bool bPersisted)
{
    // Only to a host that has settings for the user, as it told in CheckFileInfo.
    if (_userSettingsUri.empty())
    {
        LOG_TRC("Not uploading presets: the WOPI host has no user settings");
        return;
    }

    const std::string jailPresetsPath = FileUtil::buildLocalPathToJail(
        COOLWSD::EnableMountNamespaces, getJailRoot(), JAILED_CONFIG_ROOT);

    const Poco::URI uploadBaseUri = DocumentBroker::getPresetUploadBaseUrl(_uriPublic);

    // A relative URI has no host to send the request to.
    if (uploadBaseUri.isRelative())
    {
        LOG_WRN("Not uploading presets: WOPI base URL ["
                << Anonymizer::anonymizeUrl(uploadBaseUri.toString()) << "] is relative");
        return;
    }

    LOG_DBG("Uploading presets from jailPath[" << jailPresetsPath << "] to wopiHost["
                                               << uploadBaseUri.toString() << ']');

    // The completion handlers below run on the web server poll, which outlives this broker,
    // so they carry their own copy of the document key.
    const std::string docKey = _docKey;

    // The files this call sends, for the unit tests.
    std::vector<std::string> uploadedKeys;

    for (const RoundTripPresetGroup& group : getRoundTripPresetGroups())
    {
        if (group.onlyWhenPersisted && !bPersisted)
            continue;

        std::string searchDir = jailPresetsPath;
        searchDir.append(group.name);
        const auto fileNames = FileUtil::getDirEntries(searchDir);
        std::error_code ec;
        for (const auto& fileName : fileNames)
        {
            std::string fileJailPath = searchDir;
            fileJailPath.push_back('/');
            fileJailPath.append(fileName);
            std::filesystem::file_time_type currentTimestamp =
                std::filesystem::last_write_time(fileJailPath, ec);

            const std::string key = group.name + "/" + fileName;
            if (_presetFetchFailed.contains(key))
            {
                LOG_DBG("Not uploading preset file ["
                        << key << "]: the host's copy could not be fetched, so this is not it");
                continue;
            }

            auto it = _presetTimestamp.find(key);
            bool skipUpload = false;
            if (ec)
                skipUpload = true;
            else if (it != _presetTimestamp.end())
                skipUpload = (currentTimestamp <= it->second);
            else if (group.onlyKnownOrStandardDic && fileName != "standard.dic")
                skipUpload = true;
            if (!group.requiredSuffix.empty() && !fileName.ends_with(group.requiredSuffix))
                skipUpload = true;

            if (skipUpload)
            {
                LOG_TRC("Skip uploading preset file [" << key << "] to wopiHost["
                                                       << uploadBaseUri.toString() << "], "
                                                       << (ec ? "missing" : "no modification"));
                continue;
            }

            // For xcu, upload a scrubbed copy holding only the allowed
            // nodes instead of the full local registry configmgr wrote.
            // bodyPath points at whatever we actually send; scrubbedPath is
            // the temp file to clean up afterwards (empty if none).
            std::string bodyPath = fileJailPath;
            std::string scrubbedPath;
            std::optional<FileUtil::OwnedFile> scrubbedFile;
            if (group.scrubXcu)
            {
                scrubbedPath = scrubXcuForUpload(fileJailPath);
                if (scrubbedPath.empty())
                {
                    // Either nothing allowed remained or scrubbing failed;
                    // in both cases don't push anything for this file. Record
                    // the timestamp so the next session removal reaches the
                    // same conclusion without parsing the file again.
                    _presetTimestamp[key] = currentTimestamp;
                    continue;
                }
                bodyPath = scrubbedPath;
                scrubbedFile.emplace(scrubbedPath);
            }

            std::string filePath = "/settings/userconfig/";
            filePath.append(group.name);
            filePath.push_back('/');
            filePath.append(fileName);

            // Build a fresh URI per upload so the fileId query parameter
            // doesn't accumulate across iterations.
            Poco::URI uriObject = uploadBaseUri;
            uriObject.addQueryParameter("fileId", filePath);

            auto httpRequest = StorageConnectionManager::createHttpRequest(
                uriObject, Authorization::create(_uriPublic));
            httpRequest.setVerb(http::Request::VERB_POST);

            const std::string uriAnonym = Anonymizer::anonymizeUrl(uriObject.toString());
            LOG_TRC("Uploading file from jailPath[" << filePath << "] to wopiHost[" << uriAnonym
                                                    << ']');

            httpRequest.setBodyFile(bodyPath);
            httpRequest.set("Content-Type", "application/octet-stream");

            // Mark the file as handled before the request goes out, so a second session
            // leaving while this one is in flight leaves it alone. A failed upload waits
            // for the next change to the file.
            _presetTimestamp[key] = currentTimestamp;
            uploadedKeys.push_back(key);

            auto reportResult = [key, uriAnonym, docKey](const http::StatusLine& statusLine)
            {
                if (statusLine.statusCode() != http::StatusCode::OK)
                {
                    LOG_ERR_S("Failed to upload file["
                              << key << "] for docKey[" << docKey << "] to wopiHost[" << uriAnonym
                              << "] with status[" << statusLine.reasonPhrase() << ']');
                    return;
                }

                LOG_DBG_S("Successfully uploaded presetFile[" << key << "] for docKey[" << docKey
                                                              << ']');
            };

            auto httpSession = StorageConnectionManager::getWopiHttpSession(uriObject);

            const std::shared_ptr<TerminatingPoll> webServerPoll = COOLWSD::getWebServerPoll();
            if (!webServerPoll || !webServerPoll->isAlive())
            {
                // At shutdown the web server poll is joined before the documents are
                // drained, so there is no thread left to carry an asynchronous request.
                // Blocking is harmless at that point: the clients have already been told
                // the server is going away.
                reportResult(httpSession->syncRequest(httpRequest)->statusLine());
                continue;
            }

            // These run on the web server poll, which outlives this broker, so they hold
            // a copy of everything they report.
            httpSession->setFinishedHandler(
                [reportResult = std::move(reportResult)](
                    const std::shared_ptr<http::Session>& session)
                { reportResult(session->response()->statusLine()); });

            httpSession->setConnectFailHandler(
                [key, uriAnonym, docKey](const std::shared_ptr<http::Session>&)
                {
                    LOG_ERR_S("Failed to connect to wopiHost[" << uriAnonym << "] to upload file["
                                                               << key << "] for docKey[" << docKey
                                                               << ']');
                });

            httpSession->asyncRequest(httpRequest, webServerPoll);
        }
    }

    UNITWSD_CALL_INSTANCE(_unitWsd, onDocBrokerPresetsUpload(bPersisted, uploadedKeys));
}
#endif

void DocumentBroker::setKitLogLevel(const std::string& level)
{
    ASSERT_CORRECT_THREAD();
    _childProcess->sendTextFrame("setloglevel " + level);
}

std::string DocumentBroker::getDownloadURL(const std::string& downloadId)
{
    auto found = _registeredDownloadLinks.find(downloadId);
    if (found != _registeredDownloadLinks.end())
        return found->second.url;

    return std::string();
}

bool DocumentBroker::isConvertedDownload(const std::string& downloadId) const
{
    auto found = _registeredDownloadLinks.find(downloadId);
    return found != _registeredDownloadLinks.end() && found->second.converted;
}

void DocumentBroker::unregisterDownloadId(const std::string& downloadId)
{
    auto found = _registeredDownloadLinks.find(downloadId);
    if (found != _registeredDownloadLinks.end())
        _registeredDownloadLinks.erase(found);
}

/// Handles input from the prisoner / child kit process
#if !MOBILEAPP
std::string DocumentBroker::stageExportedSlides(const std::string_view answer)
{
    ASSERT_CORRECT_THREAD();

    // The answer is a header line and then the presentation the source wrote. It is written
    // into the staging area of this document's jail, under a name of wsd's own, so that the
    // source is read wherever it is being served from and no jail of another document is
    // reached into.
    const std::size_t header = answer.find('\n');
    Poco::JSON::Object::Ptr written;
    if (header == std::string_view::npos ||
        !JsonUtil::parseJSON(answer.substr(0, header), written) ||
        JsonUtil::getJSONValue<std::string>(written, "status") != "written")
    {
        LOG_ERR("A source document of [" << _docKey << "] wrote no pages to take");
        return std::string();
    }

    const std::string stagedName = "sourceslides-" + Util::rng::getHexString(8) + ".odp";
    const std::string stagingPath = newStagingPath();

    const std::size_t size = answer.size() - header - 1;
    std::ofstream staged(stagingPath, std::ios::binary);
    staged.write(answer.data() + header + 1, size);
    staged.close();

    if (!staged || size == 0 || !moveToInsertFile(stagingPath, stagedName))
    {
        LOG_ERR("Failed to stage the " << size << " bytes of pages a source of [" << _docKey
                                       << "] wrote");
        FileUtil::removeFile(stagingPath);
        return std::string();
    }

    LOG_DBG("Staged " << size << " bytes of pages a source of [" << _docKey << "] wrote as ["
                      << stagedName << ']');
    return stagedName;
}

std::string DocumentBroker::stageUpload(const std::string& credential,
                                        const std::string& uploadedPath)
{
    ASSERT_CORRECT_THREAD();

    std::shared_ptr<ClientSession> session;
    for (const auto& it : _sessions)
    {
        const std::shared_ptr<ClientSession>& candidate = it.second;
        if (candidate->getAuthorization().matchesCredential(credential) &&
            candidate->isLiveAndNotRemoved() && !candidate->isParked() && !candidate->isReadOnly())
        {
            session = candidate;
            break;
        }
    }

    if (!session)
    {
        LOG_ERR("Refused an upload to [" << _docKey << "] that no live view able to edit made");
        return std::string();
    }

    // The name is "<random hex>-<file name>": a fresh random string of wsd's own, then the cleaned
    // name the file was uploaded under.
    const std::string stagedName =
        Util::rng::getHexString(16) + '-' + Poco::Path(uploadedPath).getFileName();
    if (!moveToInsertFile(uploadedPath, stagedName))
    {
        LOG_ERR("Failed to stage an upload to [" << _docKey << ']');
        return std::string();
    }

    LOG_DBG("Staged an upload of session [" << session->getId() << "] to [" << _docKey
                                            << "] as [" << stagedName << ']');
    return stagedName;
}

void DocumentBroker::handleUploadRequest(const std::shared_ptr<Socket>& socket,
                                         const std::string& credential,
                                         const std::string& uploadedPath)
{
    assertCorrectThread();

    auto streamSocket = std::static_pointer_cast<StreamSocket>(socket);

    const std::string stagedName = stageUpload(credential, uploadedPath);
    StatelessBatchBroker::removeFile(uploadedPath);
    if (stagedName.empty())
    {
        HttpHelper::sendErrorAndShutdown(http::StatusCode::Forbidden, streamSocket);
        return;
    }

    // The body is the name to give the insert command for this file.
    http::Response httpResponse(http::StatusCode::OK);
    FileServerRequestHandler::hstsHeaders(httpResponse);
    httpResponse.setBody(stagedName, "text/plain");
    streamSocket->sendAndShutdown(httpResponse);
}

#endif // !MOBILEAPP

bool DocumentBroker::handleInput(const std::shared_ptr<Message>& message)
{
    ASSERT_CORRECT_THREAD();

    LOG_TRC("DocumentBroker handling child message: [" << message->abbr() << ']');

    if (!Util::isMobileApp())
    {
        if (COOLWSD::TraceDumper)
            COOLWSD::dumpOutgoingTrace(getJailId(), "0", message->abbr());
    }

    if (UNITWSD_CALL_INSTANCE(_unitWsd, filterLOKitMessage(message)))
        return true;

    if (COOLProtocol::getFirstToken(message->forwardToken(), '-') == "client")
    {
        if (message->firstTokenMatches("loadtiming:"))
        {
            loadTimings().parse(message->firstLine());
        }
        else if (message->firstTokenMatches("slidelayer:") ||
            message->firstTokenMatches("zstdslidelayer:") ||
            message->firstTokenMatches("sliderenderingcomplete:"))
        {
            handleSlideLayerResponse(message);
        }
        else
            forwardToClient(message);
    }
    else
    {
        if (message->firstTokenMatches("tile:"))
        {
            handleTileResponse(message);
        }
        else if (message->firstTokenMatches("tilecombine:"))
        {
            handleTileCombinedResponse(message);
        }
        else if (message->firstTokenMatches("tilegone:"))
        {
            handleTileGoneResponse(message);
        }
        else if (message->firstTokenMatches("errortoall:"))
        {
            LOG_CHECK_RET(message->tokens().size() == 3, false);
            std::string cmd, kind;
            LOG_CHECK_RET(COOLProtocol::getTokenString((*message)[1], "cmd", cmd) &&
                              !cmd.empty(),
                          false);
            LOG_CHECK_RET(COOLProtocol::getTokenString((*message)[2], "kind", kind) &&
                              !kind.empty(),
                          false);
            Util::alertAllUsers(cmd, kind);
        }
        else if (message->firstTokenMatches("registerdownload:"))
        {
            LOG_CHECK_RET(message->tokens().size() == 5, false);
            std::string downloadid, url, clientId, source;
            LOG_CHECK_RET(COOLProtocol::getTokenString((*message)[1], "downloadid", downloadid) &&
                              !downloadid.empty(),
                          false);
            LOG_CHECK_RET(COOLProtocol::getTokenString((*message)[2], "url", url) &&
                              !url.empty(),
                          false);
            LOG_CHECK_RET(COOLProtocol::getTokenString((*message)[3], "clientid", clientId) &&
                              !clientId.empty(),
                          false);
            LOG_CHECK_RET(COOLProtocol::getTokenString((*message)[4], "source", source) &&
                              (source == "downloadas" || source == "export"),
                          false);

            const std::string decoded = Uri::decode(url);
            const std::string filePath(FileUtil::findFileInJail(COOLWSD::EnableMountNamespaces,
                                                                COOLWSD::ChildRoot + getJailId(),
                                                                JAILED_DOCUMENT_ROOT + decoded));

            const FileUtil::Stat downloadStat(filePath);
            if (!downloadStat.good() || downloadStat.size() == 0)
                LOG_WRN("Empty download: [id: " << downloadid << ", url: " << url << ']');

            // Only an SVG carries references to media files sitting in the jail's own
            // /tmp, which the client has no way to reach. Reading and rewriting a whole
            // spreadsheet or PDF here would cost the same as the export itself, and on
            // the thread every session of this document shares.
            if (!filePath.empty() && FileUtil::extractFileExtension(decoded) == "svg")
            {
                std::ifstream ifs;
                FileUtil::openFileToIFStream(filePath, ifs);
                const std::string svg((std::istreambuf_iterator<char>(ifs)),
                                    (std::istreambuf_iterator<char>()));
                ifs.close();

                const auto it = _sessions.find(clientId);
                if (it != _sessions.end())
                {
                    std::ofstream ofs;
                    FileUtil::openFileToOFStream(filePath, ofs);
                    ofs << it->second->processSVGContent(svg);
                }
            }

            _registeredDownloadLinks[downloadid] = { std::move(url), source == "downloadas" };
        }
        else if (message->firstTokenMatches("traceevent:"))
        {
            LOG_CHECK_RET(message->tokens().size() == 1, false);
            if (COOLWSD::TraceEventFile != nullptr && TraceEvent::isRecordingOn())
            {
                const auto& firstLine = message->firstLine();
                if (firstLine.size() < message->size())
                    COOLWSD::writeTraceEventRecording(message->data().data() + firstLine.size() + 1,
                                                      message->size() - firstLine.size() - 1);
            }
        }
        else if (message->firstTokenMatches("forcedtraceevent:"))
        {
            LOG_CHECK_RET(message->tokens().size() == 1, false);
            if (COOLWSD::TraceEventFile != nullptr)
            {
                const auto& firstLine = message->firstLine();
                if (firstLine.size() < message->size())
                    COOLWSD::writeTraceEventRecording(message->data().data() + firstLine.size() + 1,
                                                      message->size() - firstLine.size() - 1);
            }
        }
        else if (message->firstTokenMatches("memorytrimmed:"))
        {
            clearCaches();
        }
        else if (message->firstTokenMatches("userconfigchanged:"))
        {
#if !MOBILEAPP
            // A dialog such as AutoCorrect Options, or a word added to a dictionary, wrote
            // the per-user settings out. Upload them shortly, not at session teardown, so
            // that a crash of the kit or another document of the same user opened before
            // this one is closed does not miss them, and the Custom Dictionaries settings
            // panel (which reads the WOPI host's copy, not the jail's live one) shows a new
            // word without a reopen. Saves in quick succession go up together.
            if (_userConfigUploadDue == std::chrono::steady_clock::time_point())
                _userConfigUploadDue = std::chrono::steady_clock::now() + UserConfigUploadDelay;
            // With no session left, the document may go before the wait is over.
            if (_sessions.empty())
                flushUserConfigUpload();
#endif
        }
        else if (Util::isDebugEnabled() && message->firstTokenMatches("unitresult:"))
        {
            UNITWSD_CALL(processUnitResult(message->tokens()));
        }
        else
        {
            LOG_ERR("Unexpected message: [" << message->abbr() << ']');
            return false;
        }
    }

    return true;
}

// Expected to be legacy, ~all new requests are tilecombinedRequests
void DocumentBroker::handleTileRequest(const StringVector &tokens, bool forceKeyframe,
                                       const std::shared_ptr<ClientSession>& session)
{
    ASSERT_CORRECT_THREAD();

    TileDesc tile = TileDesc::parse(tokens);
    tile.setCanonicalViewId(session->getCanonicalViewId());
    tile.setVersion(++_tileVersion);
    const std::string tileMsg = tile.serialize();
    LOG_TRC("Tile request for " << tileMsg);

    if (!hasTileCache())
    {
        LOG_WRN("Tile request without a loaded document?");
        return;
    }

    if (forceKeyframe)
    {
        LOG_TRC("forcing a keyframe for tilecombined tile");
        session->resetTileSeq(tile);
    }

    Tile cachedTile = _tileCache->lookupTile(tile);
    if (cachedTile && cachedTile->isValid())
    {
        if (tile.getWireId() == 0)
            tile.setWireId(cachedTile->_wids.back());

        session->sendTileNow(tile, cachedTile);
        return;
    }

    if (!cachedTile || cachedTile->tooLarge())
        tile.forceKeyframe();

    auto now = std::chrono::steady_clock::now();
    tileCache().subscribeToTileRendering(tile, session, now);

    // Forward to child to render.
    LOG_DBG("Sending render request for tile (" << tile.getPart() << ',' <<
            tile.getEditMode() << ',' << tile.getTilePosX() << ',' << tile.getTilePosY() << ").");
    const std::string request = "tile " + tileMsg;
    _childProcess->sendTextFrame(request);
    _debugRenderedTileCount++;
}

void DocumentBroker::sendTileCombine(const TileCombined& newTileCombined)
{
    assert(!newTileCombined.hasDuplicates());

    // Forward to child to render.
    const std::string req = newTileCombined.serialize("tilecombine");
    LOG_TRC("Some of the tiles were not prerendered. Sending residual tilecombine: " << req);
    _childProcess->sendTextFrame(req);
}

void DocumentBroker::handleTileCombinedRequest(TileCombined& tileCombined, bool canForceKeyframe,
                                               const std::shared_ptr<ClientSession>& session)
{
    ASSERT_CORRECT_THREAD();

    assert(!tileCombined.hasDuplicates());

    LOG_TRC("TileCombined request for " << tileCombined.serialize() << " from " <<
            (canForceKeyframe ? "client" : "wsd"));
    if (!hasTileCache())
    {
        LOG_WRN("Combined tile request without a loaded document?");
        return;
    }

    // Check which newly requested tiles need rendering.
    const auto now = std::chrono::steady_clock::now();
    std::vector<TileDesc> tilesNeedsRendering;
    bool hasOldWireId = false;
    ++_tileVersion; // bump only once
    for (auto& tile : tileCombined.getTiles())
    {
        tile.setVersion(_tileVersion);

        // client can force keyframe with an oldWid == 0 on tile
        if (canForceKeyframe && tile.isForcedKeyFrame())
        {
            // combinedtiles requests direct from the browser get flagged.
            // The browser may have dropped / cleaned its cache, so we can't
            // rely on what we think we have sent it to send a delta in this
            // case; so forget what we last sent.
            LOG_TRC("forcing a keyframe for tilecombined tile (" << tile.getPart() << ',' <<
                    tile.getEditMode() << ',' << tile.getTilePosX() << ',' << tile.getTilePosY() << ").");
            session->resetTileSeq(tile);
            // don't force a keyframe to be rendered, only to be sent.
            tile.setOldWireId(1);
            hasOldWireId = true;
        }

        Tile cachedTile = _tileCache->lookupTile(tile);
        bool tooLarge = cachedTile && cachedTile->tooLarge();
        if(!cachedTile || !cachedTile->isValid() || tooLarge)
        {
            bool forceKeyFrame = false;
            if (!cachedTile || tooLarge)
            {
                forceKeyFrame = true;
                tile.forceKeyframe();
            }

            requestTileRendering(tile, forceKeyFrame, _tileVersion, now, tilesNeedsRendering, session);
        }
    }
    if (hasOldWireId)
        tileCombined.setHasOldWireId();

    // Send rendering request, prerender before we actually send the tiles
    if (!tilesNeedsRendering.empty())
        sendTileCombine(TileCombined::create(tilesNeedsRendering));

    // Accumulate tiles
    std::deque<TileDesc>& requestedTiles = session->getRequestedTiles();
    if (requestedTiles.empty())
    {
        requestedTiles = std::deque<TileDesc>(tileCombined.getTiles().begin(), tileCombined.getTiles().end());
    }
    // Drop duplicated tiles, but use newer version number
    else
    {
        // Make sure that the old request has the same canonicalviewid with the new request.
        for (size_t i = 0; i < requestedTiles.size(); i++) {
            if (requestedTiles[i].getCanonicalViewId() != session->getCanonicalViewId())
                requestedTiles[i].setCanonicalViewId(session->getCanonicalViewId());
        }

        for (const auto& newTile : tileCombined.getTiles())
        {
            bool tileFound = false;
            for (auto& oldTile : requestedTiles)
            {
                if(oldTile.getTilePosX() == newTile.getTilePosX() &&
                   oldTile.getTilePosY() == newTile.getTilePosY() &&
                   oldTile.sameTileCombineParams(newTile))
                {
                    oldTile.setVersion(newTile.getVersion());
                    oldTile.setOldWireId(newTile.getOldWireId());
                    oldTile.setWireId(newTile.getWireId());
                    tileFound = true;
                    break;
                }
            }
            if(!tileFound)
                requestedTiles.push_back(newTile);
        }
    }

    sendRequestedTiles(session);
}

/// Sends the messages of one slide rendering to a single view.
static void sendSlideLayers(const std::shared_ptr<ClientSession>& session,
                            const std::vector<std::shared_ptr<Message>>& messages)
{
    for (const auto& message : messages)
    {
        session->sendBinaryFrame(message->data().data(), message->size());
    }
}

void DocumentBroker::handleGetSlideRequest(const StringVector& tokens,
                                           const std::shared_ptr<ClientSession>& session)
{
    if (!EnableExperimental)
    {
        forwardToChild(session, tokens.substrFromToken(0));
        return;
    }

    // cacheKey example:
    // hash=108777063986320 part=0 width=1919 height=1080 renderBackground=1 renderMasterPage=1 devicePixelRatio=1 compressedLayers=0 uniqueID=324
    std::string cacheKey = tokens.substrFromToken(1);
    if (auto itr = _slideLayerCache.find(cacheKey); itr != _slideLayerCache.end())
    {
        LOG_INF("Slideshow: Cached slide layer reused by canonical view ID "
                << session->getCanonicalViewId());
        sendSlideLayers(session, itr->second);
        return;
    }

    if (auto itr = _pendingSlideRenders.find(cacheKey); itr != _pendingSlideRenders.end())
    {
        LOG_INF("Slideshow: Canonical view ID "
                << session->getCanonicalViewId()
                << " waits for the slide layer the kit is rendering, cache key: " << cacheKey);
        itr->second.waiters.emplace_back(session);
        return;
    }

    LOG_INF("Slideshow: Cached slide layer not found, slides layer is freshely rendered by "
            "canonical view ID "
            << session->getCanonicalViewId());
    std::string request = tokens.substrFromToken(0);
    // A request that the kit never receives finishes with no message of its own, so it leaves
    // nothing for another view to wait for.
    if (forwardToChild(session, request))
        _pendingSlideRenders[std::move(cacheKey)].request = std::move(request);
}

void DocumentBroker::finishPendingSlideRender(const std::string& cacheKey,
                                              const std::shared_ptr<Message>& completion,
                                              bool cached)
{
    auto itr = _pendingSlideRenders.find(cacheKey);
    if (itr == _pendingSlideRenders.end())
        return;

    const PendingSlideRender pending = std::move(itr->second);
    _pendingSlideRenders.erase(itr);

    if (pending.waiters.empty())
        return;

    const auto entry = _slideLayerCache.find(cacheKey);
    const bool replay = cached && entry != _slideLayerCache.end();

    // A request that is sent again lands back here and starts a rendering of its own, which
    // the other waiting views then wait for in turn.
    const StringVector requestTokens = StringVector::tokenize(pending.request);

    for (const auto& waiter : pending.waiters)
    {
        const std::shared_ptr<ClientSession> session = waiter.lock();
        if (!session)
            continue;

        if (replay)
        {
            LOG_INF("Slideshow: Sending the rendered slide layer to waiting canonical view ID "
                    << session->getCanonicalViewId());
            sendSlideLayers(session, entry->second);
        }
        else if (cached || pending.outdated)
        {
            LOG_INF("Slideshow: The rendered slide layer is gone, asking for it again for "
                    "canonical view ID "
                    << session->getCanonicalViewId());
            handleGetSlideRequest(requestTokens, session);
        }
        else
        {
            LOG_INF("Slideshow: Reporting the failed slide rendering to waiting canonical view "
                    "ID "
                    << session->getCanonicalViewId());
            session->sendBinaryFrame(completion->data().data(), completion->size());
        }
    }
}

void DocumentBroker::handleSlideLayerResponse(const std::shared_ptr<Message>& message)
{
    if (EnableExperimental)
    {
        size_t pos = Util::findInVector(message->data(), "\n");
        std::string msg(message->data().data(), pos == std::string::npos ? message->size() : pos);
        Poco::JSON::Object::Ptr jsonPtr;
        if (!JsonUtil::parseJSON(msg, jsonPtr))
        {
            LOG_ERR("Invalid slide layer response, could not parse JSON: " << msg);
            return;
        }
        const std::string key = JsonUtil::getJSONValue<std::string>(jsonPtr, "cacheKey");
        const bool complete = message->firstTokenMatches("sliderenderingcomplete:");
        const bool failed =
            complete && JsonUtil::getJSONValue<std::string>(jsonPtr, "status") != "success";

        const auto pending = _pendingSlideRenders.find(key);
        const bool outdated =
            pending != _pendingSlideRenders.end() && pending->second.outdated;

        if (key.empty())
        {
            // A rendering that fails before it parses its parameters reports no cacheKey.
            LOG_INF("Slideshow: Not caching a slide layer message without a cache key");
        }
        else if (failed)
        {
            // The rendering failed. Throw away its layers so the next request for this key is
            // rendered afresh instead of replaying the failure.
            _slideLayerCache.erase(key);
            LOG_INF("Slideshow: Dropped the cache entry of a failed rendering, cache key: "
                    << key);
        }
        else if (outdated)
        {
            LOG_INF("Slideshow: Not caching a slide layer of a rendering that the document "
                    "changed under, cache key: " << key);
        }
        else
        {
            // This message has forwardToken which can cause issue if reused for forwardToClient when using cache.
            // But we ignore it because when reusing cache we only send data from the message and not entire message
            _slideLayerCache.insert(key, message);
            LOG_INF("Slideshow: Cached a slide layer with cache key: " << key);
        }

        if (complete)
            finishPendingSlideRender(key, message, !failed && !outdated);
    }
    forwardToClient(message);
}

std::string DocumentBroker::getClipboardMimeTypes(ClipboardRequest type)
{
    switch (type)
    {
        case CLIP_REQUEST_GET_RICH_HTML_ONLY:
            return "text/html";
        case CLIP_REQUEST_GET_HTML_PLAIN_ONLY:
            return "text/html,text/plain;charset=utf-8";
        case CLIP_REQUEST_GET_MARKDOWN_ONLY:
            return "text/markdown";
        case CLIP_REQUEST_SET:
        case CLIP_REQUEST_GET:
            break;
    }
    return std::string();
}

/// lookup in global clipboard cache and send response, send error if missing if @sendError
bool DocumentBroker::handlePersistentClipboardRequest(ClipboardRequest type,
                                                      const std::shared_ptr<StreamSocket> &socket,
                                                      const std::string &tag, bool sendError)
{
    LOG_TRC("Clipboard request " << tag << " not for a live session - check cache.");
#if !MOBILEAPP
    std::shared_ptr<FileUtil::OwnedFile> clipFile;
    if (!Util::isMobileApp() && type != ClipboardRequest::CLIP_REQUEST_SET)
        clipFile = COOLWSD::SavedClipboards->getClipboard(tag);
    if (clipFile)
    {
        std::string responseFile = clipFile->_file;
        std::shared_ptr<FileUtil::OwnedFile> jsonFile;

        // A saved clipboard lists every format, while a request for specific formats expects the
        // JSON object that the kit writes for it. Those formats are picked out of the list into a
        // JSON object of their own.
        const std::string mimeTypes = getClipboardMimeTypes(type);
        std::ifstream ifs(responseFile);
        if (!mimeTypes.empty() && ifs.peek() != '{' && ClipboardData::isOwnFormat(ifs))
        {
            ifs.clear();
            ifs.seekg(0, std::ios::beg);
            ClipboardData all;
            ClipboardData requested;
            if (all.read(ifs))
            {
                for (const std::string& mimeType : Util::splitStringToVector(mimeTypes, ','))
                {
                    std::string content;
                    if (all.findType(mimeType, content))
                    {
                        requested._mimeTypes.push_back(mimeType);
                        requested._content.push_back(std::move(content));
                    }
                }
            }

            jsonFile = std::make_shared<FileUtil::OwnedFile>(
                COOLWSD::SavedClipboards->nextClipFileName());
            responseFile = jsonFile->_file;
            std::ofstream ofs(responseFile);
            requested.writeJSON(ofs);
        }
        ifs.close();

        auto session = std::make_shared<http::ServerSession>();

        http::ServerSession::ResponseHeaders headers;
        headers.emplace_back("Last-Modified", Util::getHttpTimeNow());
        headers.emplace_back("Content-Type", "application/octet-stream");
        headers.emplace_back("X-Content-Type-Options", "nosniff");
        headers.emplace_back("X-COOL-Clipboard", "true");
        headers.emplace_back("Cache-Control", "no-cache");
        headers.emplace_back("Connection", "close");

        // hold the files until session dtor to guarantee they persist until completion
        session->setFinishedHandler(
            [clipFile, jsonFile = std::move(jsonFile)](const std::shared_ptr<http::ServerSession>&)
            {});

        // Hand over socket to ServerSession which will async provide
        // clipboard content backed by responseFile
        session->asyncUpload(std::move(responseFile), std::move(headers));
        socket->setHandler(std::static_pointer_cast<ProtocolHandlerInterface>(session));

        LOG_INF("Found and queued clipboard response for send of size " << FileUtil::Stat(clipFile->_file).size());
        return true;
    }
#else
    (void)type;
#endif

    if (!sendError)
        return false;

    if (!Util::isMobileApp())
    {
        // Bad request.
        HttpHelper::sendError(http::StatusCode::BadRequest, socket, "Failed to find this clipboard",
                              "Connection: close\r\n");
    }

    socket->asyncShutdown();
    socket->ignoreInput();

    return false;
}

#if !MOBILEAPP

std::shared_ptr<ClientSession> DocumentBroker::getSessionFromClipboardTag(const std::string &viewId, const std::string &tag)
{
    ASSERT_CORRECT_THREAD();

    for (const auto& it : _sessions)
    {
        if (it.second->matchesClipboardKeys(viewId, tag))
        {
            return it.second;
        }
    }
    return nullptr;
}

void DocumentBroker::handleClipboardRequest(ClipboardRequest type, const std::shared_ptr<StreamSocket> &socket,
                                            const std::string &viewId, const std::string &tag,
                                            const std::string &clipFile,
                                            const std::shared_ptr<FileUtil::OwnedFile>& stagedClipFile)
{
    ASSERT_CORRECT_THREAD();

    if (std::shared_ptr<ClientSession> session = getSessionFromClipboardTag(viewId, tag))
    {
        session->handleClipboardRequest(type, socket, tag, clipFile, stagedClipFile);
        return;
    }

    if (!handlePersistentClipboardRequest(type, socket, tag, true))
        LOG_ERR("Could not find matching session to handle clipboard request for " << viewId << " tag: " << tag);
}

void DocumentBroker::handleDownloadRequest(const std::shared_ptr<Socket>& socket,
                                           const std::string& downloadId, bool serveAsAttachment)
{
    ASSERT_CORRECT_THREAD();

    auto streamSocket = std::static_pointer_cast<StreamSocket>(socket);
    const std::string url = getDownloadURL(downloadId);
    const bool converted = isConvertedDownload(downloadId);
    unregisterDownloadId(downloadId);

    bool foundDownloadId = !url.empty();

    const std::string decoded = Uri::decode(url);

    const std::string jailRoot = COOLWSD::ChildRoot + _jailId;
    const Poco::Path filePath(FileUtil::findFileInJail(COOLWSD::EnableMountNamespaces, jailRoot,
                                                       JAILED_DOCUMENT_ROOT + decoded));
    const std::string filePathAnonym = Anonymizer::anonymizeUrl(filePath.toString());

    if (foundDownloadId && filePath.isAbsolute() && FileUtil::Stat(filePath.toString()).exists())
    {
        LOG_INF("HTTP request for: " << filePathAnonym);

        const std::string& fileName = filePath.getFileName();
        http::Response response(http::StatusCode::OK);
        FileServerRequestHandler::hstsHeaders(response);

        const std::string_view contentType = ContentType::fromFileName(fileName);
        response.setContentType(std::string(contentType));
        response.set("X-Content-Type-Options", "nosniff");
        if (serveAsAttachment)
            response.set("Content-Disposition",
                         FileServerRequestHandler::attachmentDisposition(fileName));

        // The slideshow is shown as an inline SVG with its own script.
        if (serveAsAttachment || !converted || contentType != "image/svg+xml")
            response.set("Content-Security-Policy", "sandbox");

        if (COOLWSD::WASMEnabled)
        {
            response.add("Cross-Origin-Opener-Policy", "same-origin");
            response.add("Cross-Origin-Embedder-Policy", "require-corp");
            response.add("Cross-Origin-Resource-Policy", "cross-origin");
        }

        try
        {
            http::InputFile file(FileUtil::openLocalFileInJail(
                COOLWSD::EnableMountNamespaces, jailRoot, filePath.toString()));
            HttpHelper::sendFileAndShutdown(streamSocket, file, response);
        }
        catch (const Poco::Exception& exc)
        {
            LOG_ERR("Error sending file to client: "
                    << exc.displayText()
                    << (exc.nested() ? " (" + exc.nested()->displayText() + ")" : ""));
            HttpHelper::sendErrorAndShutdown(http::StatusCode::InternalServerError, streamSocket);
        }

        FileUtil::removeLocalFileInJail(COOLWSD::EnableMountNamespaces, jailRoot,
                                        filePath.toString());
    }
    else
    {
        if (foundDownloadId)
            LOG_ERR("Download file [" << filePathAnonym << "] not found.");
        else
            LOG_ERR("Download with id [" << downloadId << "] not found.");

        HttpHelper::sendErrorAndShutdown(http::StatusCode::NotFound, streamSocket);
    }
}

void DocumentBroker::handleMediaRequest(const std::string_view range,
                                        const std::shared_ptr<Socket>& socket,
                                        const std::string& tag,
                                        const std::string& mediaKey,
                                        const std::string& field)
{
    assertCorrectThread();

    LOG_DBG("handleMediaRequest: " << tag);

    auto streamSocket = std::static_pointer_cast<StreamSocket>(socket);
    if (!streamSocket)
    {
        LOG_ERR("Invalid socket to handle media request in Doc [" << _docId << "] with tag [" << tag
                                                                  << ']');
        return;
    }

    // A media URL is served to the view of this document whose key it carries.
    const bool knownKey =
        std::any_of(_sessions.begin(), _sessions.end(),
                    [&mediaKey](const auto& it) { return it.second->matchesMediaKey(mediaKey); });
    if (!knownKey)
    {
        LOG_ERR("Media request in Doc [" << _docId << "] with tag [" << tag
                                         << "] matches no view");
        HttpHelper::sendErrorAndShutdown(http::StatusCode::Forbidden, streamSocket);
        return;
    }

    const auto it = _embeddedMedia.find(tag);
    if (it == _embeddedMedia.end())
    {
        LOG_ERR("Invalid media request in Doc [" << _docId << "] with tag [" << tag << ']');
        HttpHelper::sendErrorAndShutdown(http::StatusCode::NotFound, streamSocket);
        return;
    }

    LOG_DBG("Media: " << it->second);
    Poco::JSON::Object::Ptr object;
    std::string url;
    if (JsonUtil::parseJSON(it->second, object))
    {
        LOG_ASSERT(JsonUtil::getJSONValue<std::string>(object, "id") == tag);
        url = JsonUtil::getJSONValue<std::string>(object, field);
    }

    // For now, we only support file:// schemes.
    // In the future, we may/should support http.
    if (!Util::toLower(url).starts_with("file://"))
    {
        LOG_ERR("Media request in Doc [" << _docId << "] with tag [" << tag
                                         << "] has no file to serve");
        HttpHelper::sendErrorAndShutdown(http::StatusCode::NotFound, streamSocket);
        return;
    }

    std::string localPath = url.substr(sizeof("file:///") - 1);
    std::string path = getAbsoluteMediaPath(std::move(localPath));

    std::string contentType = JsonUtil::getJSONValue<std::string>(object, "mimeType");
    // FIXME: fallback, but we can define it every time and remove below code
    if (contentType.empty())
        contentType = (field == "url" ? "video/mp4" : "text/plain");

    auto session = std::make_shared<http::ServerSession>();
    http::ServerSession::ResponseHeaders responseHeaders;
    responseHeaders.emplace_back("Content-Type", contentType);
    responseHeaders.emplace_back("X-Content-Type-Options", "nosniff");
    responseHeaders.emplace_back("Content-Security-Policy", "sandbox");
    session->asyncUpload(std::move(path), std::move(responseHeaders), range);
    streamSocket->setHandler(std::static_pointer_cast<ProtocolHandlerInterface>(session));
}

#endif

bool DocumentBroker::requestTileRendering(TileDesc& tile, bool forceKeyframe, int version,
                                          const std::chrono::steady_clock::time_point now,
                                          std::vector<TileDesc>& tilesNeedsRendering,
                                          const std::shared_ptr<ClientSession>& session)
{
    bool allSamePartAndSize = true;
    if (!tileCache().hasTileBeingRendered(tile, &now) || // There is no in progress rendering of the given tile
        tileCache().getTileBeingRenderedVersion(tile) < tile.getVersion()) // We need a newer version
    {
        tile.setVersion(version);

        if (forceKeyframe)
        {
            LOG_TRC("Forcing keyframe for tile was oldwid " << tile.getOldWireId());
            tile.forceKeyframe();
        }
        allSamePartAndSize &= tilesNeedsRendering.empty() || tile.sameTileCombineParams(tilesNeedsRendering.back());
        tilesNeedsRendering.push_back(tile);
        _debugRenderedTileCount++;
    }

    tileCache().subscribeToTileRendering(tile, session, now);
    return allSamePartAndSize;
}

void DocumentBroker::sendRequestedTiles(const std::shared_ptr<ClientSession>& session)
{
    ASSERT_CORRECT_THREAD();

    auto now = std::chrono::steady_clock::now();

    // Drop tiles which we are waiting for too long
    session->removeOutdatedTilesOnFly(now);

    // Every tile the session has asked for is dealt with here: one that is cached goes to the
    // client, one that is not goes to the kit to be rendered. What the client receives of it is
    // decided as each tile is handed over, so the queue empties on every pass and holds only the
    // tiles asked for since the last one.
    std::deque<TileDesc>& requestedTiles = session->getRequestedTiles();
    bool bumpedVersion = false;
    if (!requestedTiles.empty() && hasTileCache())
    {
        std::vector<TileDesc> tilesNeedsRendering;
        bool allSamePartAndSize = true;
        auto handOverTile = [&](TileDesc& tile)
        {
            // Satisfy as many tiles from the cache.
            Tile cachedTile = _tileCache->lookupTile(tile);
            if (cachedTile && cachedTile->isValid())
            {
                // It is typical for a request not to have a wireId. If the result is generated
                // without using the cache then doRender will send a timecombine result with wireIds
                // set. But if we use the cache here we send a response using the wireId of the request.

                // With no wireId in the request the result will have wireId of 0 and
                // in CanvasTileLayer.js tile::needsFetch such a tile will always return true
                // for needsFetch and is wasted.
                if (tile.getWireId() == 0)
                    tile.setWireId(cachedTile->_wids.back());

                // TODO: Combine the response to reduce latency.
                session->sendTileNow(tile, cachedTile);
            }
            else
            {
                // Not cached, needs rendering.
                if (!bumpedVersion)
                {
                    ++_tileVersion; // only once
                    bumpedVersion = true;
                }
                bool forceKeyFrame = !cachedTile;
                allSamePartAndSize &= requestTileRendering(tile, forceKeyFrame, _tileVersion, now, tilesNeedsRendering, session);
            }
        };

        // A cached tile goes straight out and takes a place in what the client has yet to
        // acknowledge, so the room the client has left can run out part way through this pass. The
        // tiles the client is looking at are handed over first for that reason, and the rest keeps
        // the order it was asked in. Two rounds are enough for that, and they cost no sorting.
        std::vector<TileDesc> distantTiles;
        while (!requestedTiles.empty())
        {
            TileDesc& tile = *(requestedTiles.begin());
            if (session->getTilePriority(tile) >= TilePrioritizer::Priority::VERYHIGH)
                handOverTile(tile);
            else
                distantTiles.push_back(tile);

            requestedTiles.pop_front();
        }

        for (TileDesc& tile : distantTiles)
            handOverTile(tile);

        // Send rendering request for those tiles which were not prerendered
        if (!tilesNeedsRendering.empty())
        {
            if (allSamePartAndSize)
            {
                // typically all requests match sufficiently to form a single tilecombine
                sendTileCombine(TileCombined::create(tilesNeedsRendering));
            }
            else
            {
                // but if not, split them by matching groups of requests to send a separate
                // tilecombine for each group
                for (const auto& combine : TileCombined::createGroups(tilesNeedsRendering))
                    sendTileCombine(combine);
            }
        }
    }
}

void DocumentBroker::handleTileResponse(const std::shared_ptr<Message>& message)
{
    ASSERT_CORRECT_THREAD();

    const std::string firstLine = message->firstLine();
    LOG_DBG("Handling tile: " << firstLine);

    try
    {
        const std::size_t length = message->size();
        if (firstLine.size() < static_cast<std::string::size_type>(length) - 1)
        {
            const TileDesc tile = TileDesc::parse(firstLine);
            const char* buffer = message->data().data();
            const std::size_t offset = firstLine.size() + 1;

            tileCache().saveTileAndNotify(tile, buffer + offset, length - offset);
        }
        else
        {
            LOG_WRN("Dropping empty tile response: " << firstLine);
            // They will get re-issued if we don't forget them.
        }
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Failed to process tile response [" << firstLine << "]: " << exc.what() << '.');
    }
}

void DocumentBroker::handleTileCombinedResponse(const std::shared_ptr<Message>& message)
{
    const std::string firstLine = message->firstLine();
    LOG_DBG("Handling tile combined: " << firstLine);

    ASSERT_CORRECT_THREAD();

    try
    {
        const std::size_t length = message->size();
        if (firstLine.size() <= static_cast<std::string::size_type>(length) - 1)
        {
            const TileCombined tileCombined = TileCombined::parse(firstLine);
            const char* buffer = message->data().data();
            std::size_t offset = firstLine.size() + 1;

            for (const auto& tile : tileCombined.getTiles())
            {
                tileCache().saveTileAndNotify(tile, buffer + offset, tile.getImgSize());
                offset += tile.getImgSize();
            }
        }
        else
        {
            LOG_INF("Dropping empty tilecombine response: " << firstLine);
            // They will get re-issued if we don't forget them.
        }
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Failed to process tile response [" << firstLine << "]: " << exc.what() << '.');
    }
}

void DocumentBroker::handleTileGoneResponse(const std::shared_ptr<Message>& message)
{
    ASSERT_CORRECT_THREAD();

    const std::string firstLine = message->firstLine();
    LOG_DBG("Handling gone tile: " << firstLine);

    try
    {
        tileCache().forgetGoneTile(TileDesc::parse(firstLine));
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Failed to process gone tile [" << firstLine << "]: " << exc.what() << '.');
    }
}

bool DocumentBroker::haveAnotherEditableSession(const std::string& id) const
{
    ASSERT_CORRECT_THREAD();

    for (const auto& it : _sessions)
    {
        if (it.second->getId() != id && it.second->isViewLoaded() && it.second->isEditable() &&
            !it.second->isRemoved())
        {
            // This is a loaded session that is non-readonly.
            return true;
        }
    }

    // None found.
    return false;
}

std::size_t DocumentBroker::countActiveSessions() const
{
    ASSERT_CORRECT_THREAD();

    std::size_t count = 0;
    for (const auto& it : _sessions)
    {
        if (it.second->isLiveAndNotRemoved())
        {
            ++count;
        }
    }

    return count;
}

std::size_t DocumentBroker::countLoadingSessions() const
{
    ASSERT_CORRECT_THREAD();

    std::size_t count = 0;
    for (const auto& session : _sessions)
    {
        if (!session.second->isLive() && !session.second->inWaitDisconnected())
        {
            ++count;
        }
    }

    return count;
}

void DocumentBroker::setModified(const bool value)
{
#if !MOBILEAPP
    // Flag the document as modified in the admin console.
    Admin::instance().modificationAlert(_docKey, getPid(), value);

    // Flag the document as uploaded in the admin console.
    Admin::instance().uploadedAlert(
        _docKey, getPid(), !isAsyncUploading() && needToUploadToStorage() == NeedToUpload::No);
#endif

    LOG_DBG("Modified state set to " << value << " for Doc [" << _docId << ']');
    _isModified = value;
}

bool DocumentBroker::isInitialSettingSet(const std::string& name) const
{
    return _isInitialStateSet.find(name) != _isInitialStateSet.end();
}

void DocumentBroker::setInitialSetting(const std::string& name)
{
    _isInitialStateSet.emplace(name);
}

bool DocumentBroker::forwardUrpToChild(const std::string& message)
{
    return _childProcess && _childProcess->sendUrpMessage(message);
}

void DocumentBroker::applySignViewSettings(LoadCommand& command,
                                           const std::shared_ptr<ClientSession>& session) const
{
    if (!_isViewSettingsUpdated)
    {
        return;
    }

    Poco::JSON::Object::Ptr signatureJson = new Poco::JSON::Object();

    std::string signatureCert = session->getSignatureCertificate();
    std::string signatureKey = session->getSignatureKey();
    std::string signatureCa = session->getSignatureCa();

    signatureJson->set("SignatureCert", signatureCert);
    signatureJson->set("SignatureKey", signatureKey);
    signatureJson->set("SignatureCa", signatureCa);

    command.set(LoadOption::SignatureConfig, JsonUtil::jsonToString(signatureJson));

    LOG_INF("Sent signatureconfig with values");
}

void DocumentBroker::applyBrowserAccessibility(LoadCommand& command, const std::string& viewId)
{
    ASSERT_CORRECT_THREAD();

    bool accessibilityEnabled = false;
    bool lockAccessibilityOn = false;
    const auto it = _sessions.find(viewId);
    if (it != _sessions.end())
    {
        auto session = it->second;
        auto json = session->getBrowserSettingJSON();
        JsonUtil::findJSONValue(json, "accessibilityState", accessibilityEnabled);
        JsonUtil::findJSONValue(json, "lockAccessibilityOn", lockAccessibilityOn);
    }
    else
        LOG_WRN("Cannot lock accessibility on for ClientSession [" << viewId << ']');

    if (!accessibilityEnabled)
        return;

    if (lockAccessibilityOn && it != _sessions.end())
    {
        auto session = it->second;
        session->sendTextFrame("lockaccessibilityon");
    }

    command.set(LoadOption::AccessibilityState, true);
}

bool DocumentBroker::sendLoadToChild(const std::shared_ptr<ClientSession>& session,
                                     LoadCommand command)
{
    const std::string& viewId = session->getId();
    // The command may have waited since it was built, and the session may have lost the right to
    // write meanwhile.
    if (!session->isWritable())
    {
        command.set(LoadOption::ReadOnly, true);
        command.set(LoadOption::AllowChangeComments, false);
        command.set(LoadOption::AllowManageRedlines, false);
    }
    applySignViewSettings(command, session);
    applyBrowserAccessibility(command, viewId);
    return _childProcess->sendFrame("child-" + viewId + ' ' + command.serialize());
}

bool DocumentBroker::forwardLoadToChild(const std::shared_ptr<ClientSession>& session,
                                        LoadCommand command)
{
    ASSERT_CORRECT_THREAD();
    LOG_ASSERT_MSG(session, "Must have a valid ClientSession");
    if (_sessions.find(session->getId()) == _sessions.end())
    {
        LOG_WRN("Cannot forward the load to unknown ClientSession [" << session->getId() << ']');
        return false;
    }

    LOG_ASSERT_MSG(!_uriJailed.empty(), "Must have valid _uriJailed");
    command.set(LoadOption::Jail, _uriJailed);
    command.set(LoadOption::AnonymizedJail, _uriJailedAnonym);

    LOG_TRC("Forwarding the load to child [" << session->getId() << ']');

#if !MOBILEAPP
    if (_asyncInstallTask)
    {
        auto sendLoad = [selfWeak = weak_from_this(), this, command = std::move(command),
                         session](bool success, const std::vector<std::string>&)
        {
            if (!success)
                return;
            std::shared_ptr<DocumentBroker> selfLifecycle = selfWeak.lock();
            if (!selfLifecycle)
                return;

            sendLoadToChild(session, command);
        };
        _asyncInstallTask->appendCallback(sendLoad);
        return true;
    }
#endif
    return sendLoadToChild(session, std::move(command));
}

bool DocumentBroker::forwardToChild(const std::shared_ptr<ClientSession>& session,
                                    const std::string& message, bool binary)
{
    if (message.starts_with("urp "))
        return forwardUrpToChild(message);

    ASSERT_CORRECT_THREAD();
    LOG_ASSERT_MSG(session, "Must have a valid ClientSession");
    if (_sessions.find(session->getId()) == _sessions.end())
    {
        LOG_WRN("Cannot forward to unknown ClientSession [" << session->getId()
                                                            << "]: " << message);
        return false;
    }

    // Ignore userinactive, useractive message until document is loaded
    if (!isLoaded() && (message == "userinactive" || message == "useractive"))
    {
        return true;
    }

    // Ignore textinput, mouse and key message when document is unloading
    if (isUnloading() && (message.starts_with("textinput ") || message.starts_with("mouse ") ||
                          message.starts_with("key ")))
    {
        return true;
    }

    std::string viewId = session->getId();

    // Should not get through; we have our own save command.
    // .uno:SaveGraphic is not a document save - it exports an image to a temp file.
    assert(!message.starts_with("uno .uno:Save") || message.starts_with("uno .uno:SaveGraphic"));

    // Nor should a load, which goes to the child as a LoadCommand.
    assert(!message.starts_with("load "));

    LOG_TRC("Forwarding payload to child [" << viewId << "]: " << getAbbreviatedMessage(message));

#if 0 // extreme paste debugging - message can be giant and binary
    if (Log::traceEnabled() && message.starts_with("paste "))
        LOG_TRC("Logging paste payload (" << message.size() << " bytes) '" << message << "' end paste");
#endif

#if !MOBILEAPP
    if (forwardPasteToChild(viewId, message, binary))
        return true;
#endif

    // Forward message with prefix to the Kit.
    return _childProcess->sendFrame("child-" + viewId + ' ' + message, binary);
}

bool DocumentBroker::forwardToClient(const std::shared_ptr<Message>& payload)
{
    ASSERT_CORRECT_THREAD();

    const std::string& prefix = payload->forwardToken();
    LOG_TRC("Forwarding payload to [" << prefix << "]: " << payload->abbr());

    std::string name;
    std::string sid;
    if (COOLProtocol::parseNameValuePair(prefix, name, sid, '-') && name == "client")
    {
        if (sid == "all")
        {
            // Broadcast to all.
            // Events could cause the removal of sessions.
            std::map<std::string, std::shared_ptr<ClientSession>> sessions(_sessions);
            for (const auto& it : sessions)
            {
                if (!it.second->inWaitDisconnected())
                    it.second->handleKitToClientMessage(payload);
            }
        }
        else
        {
            const auto it = _sessions.find(sid);
            if (it != _sessions.end())
            {
                // Take a ref as the session could be removed from _sessions
                // if it's the save confirmation keeping a stopped session alive.
                std::shared_ptr<ClientSession> session = it->second;
                return session->handleKitToClientMessage(payload);
            }

#if (defined(ENABLE_PYTHON_COMPUTE) && ENABLE_PYTHON_COMPUTE) && !MOBILEAPP
            // =PY() requests belong to the document: the view the kit picked may have
            // closed while the frame was in transit.
            if (payload->firstTokenMatches("pythoncompute:"))
            {
                handlePythonComputeRequest(payload);
                return true;
            }
#endif
            // The result of a save still counts when the session that asked for it is gone. The
            // last save result is not handled then, so no session gets it.
            if (payload->firstTokenMatches("unocommandresult:") &&
                payload->contains("\".uno:Save\"") &&
                !skipEarlierSaveResult(std::string(), payload->contains("\"replaced\"")))
                _sessionsOfSkippedSaves.clear();

            LOG_WRN("Client session [" << sid << "] not found to forward message: "
                                       << (Anonymizer::enabled() ? "..." : payload->abbr()));
        }
    }
    else
    {
        LOG_ERR("Unexpected prefix of forward-to-client message: " << prefix);
    }

    return false;
}

void DocumentBroker::shutdownClients(const std::string_view closeReason)
{
    ASSERT_CORRECT_THREAD();
    LOG_INF("Terminating " << _sessions.size() << " clients of doc [" << _docKey << "] with reason: " << closeReason);

    // First copy into local container, since removeSession
    // will erase from _sessions, but will leave the last.
    std::map<std::string, std::shared_ptr<ClientSession>> sessions = _sessions;
    for (const auto& pair : sessions)
    {
        const std::shared_ptr<ClientSession>& session = pair.second;
        try
        {
            if (session->inWaitDisconnected())
                finalRemoveSession(session);
            else
            {
                // Notify the client and disconnect.
                session->shutdownGoingAway(closeReason);

                // Remove session, save, and mark to destroy.
                removeSession(session);
            }
        }
        catch (const std::exception& exc)
        {
            LOG_ERR("Error while shutting down client [" <<
                    session->getName() << "]: " << exc.what());
        }
    }
}

void DocumentBroker::terminateChild(const std::string_view closeReason)
{
    ASSERT_CORRECT_THREAD();

    LOG_INF("Terminating doc [" << _docKey << "] with reason: " << closeReason);

    // Close all running sessions first.
    shutdownClients(closeReason);

    if (_childProcess)
    {
        LOG_INF("Terminating child [" << getPid() << "] of doc [" << _docKey << ']');

        COOLWSD::closeOrKillChild(_childProcess);
    }
    stop(closeReason);
}

void DocumentBroker::closeDocument(const std::string& reason)
{
    ASSERT_CORRECT_THREAD();

#if !MOBILEAPP
    if (reason == "oom")
    {
        // This is an internal close request, coming from Admin::triggerMemoryCleanup().
        // Dump the state now, since it's unsafe to do it from outside our poll thread.

        // But first signal the Kit, because we might kill it soon after returning.
        ::kill(getPid(), SIGUSR1);

        std::ostringstream oss(Util::makeDumpStateStream());
        dumpState(oss);
        LOG_WRN("OOM-closing Document [" << _docId << "]: " << oss.str());
    }
#endif

    _docState.setCloseRequested();
    _closeReason = reason;
    if (_documentChangedInStorage)
    {
        // Discarding changes in the face of conflict in storage.
        LOG_DBG("Closing DocumentBroker for docKey ["
                << _docKey << "] and discarding changes with reason: " << reason);
        stop(reason);
    }
    else
    {
        LOG_DBG("Closing DocumentBroker for docKey [" << _docKey << "] with reason: " << reason);
    }
}

void DocumentBroker::disconnectedFromKit(bool unexpected)
{
    ASSERT_CORRECT_THREAD();

    // Always set the kit disconnected flag.
    _docState.setKitDisconnected(unexpected ? DocumentState::KitDisconnected::Unexpected
                                            : DocumentState::KitDisconnected::Normal);
    if (_closeReason.empty())
    {
        // If we have a reason to close, no advantage in clobbering it.
        LOG_INF("DocBroker [" << _docKey << "] Disconnected from Kit. Flagging to close");
        closeDocument("docdisconnected");
    }
    else
    {
        LOG_INF("DocBroker [" << _docKey << "] Disconnected from Kit while closing with reason ["
                              << _closeReason << ']');
    }

    failLoadingSessions(/*remove=*/false);
}

void DocumentBroker::failLoadingSessions(bool remove)
{
    ASSERT_CORRECT_THREAD();

    // All the sessions waiting to load need to be notified and removed.
    LOG_TRC("Failing any loading sessions with" << (remove ? "" : "out") << " removal");
    for (auto it = _sessions.rbegin(); it != _sessions.rend();)
    {
        const auto& pair = *it;
        if (!pair.second->isLive() && !pair.second->inWaitDisconnected() &&
            !pair.second->isCloseFrame())
        {
            const std::string msg("error: cmd=load kind=docunloading");
            LOG_INF("Rejecting loading session [" << pair.first << "] with " << msg);
            pair.second->sendTextFrame(msg);
            if (remove)
            {
                it = decltype(it)(_sessions.erase(std::next(it).base()));
                continue;
            }
        }

        ++it;
    }
}

std::size_t DocumentBroker::broadcastMessage(const std::string& message) const
{
    ASSERT_CORRECT_THREAD();

    LOG_DBG("Broadcasting message [" << message << "] to all " << _sessions.size() << " sessions.");
    std::size_t count = 0;
    for (const auto& sessionIt : _sessions)
    {
        count += (!sessionIt.second->isCloseFrame() && sessionIt.second->sendTextFrame(message)) ? 1 : 0;
    }

    return count;
}

void DocumentBroker::broadcastMessageToOthers(const std::string& message,
                                              const std::shared_ptr<ClientSession>& session) const
{
    ASSERT_CORRECT_THREAD();

    LOG_DBG("Broadcasting message [" << message << "] to all " << _sessions.size()
                                     << " sessions, except for " << session->getId());
    for (const auto& sessionIt : _sessions)
    {
        if (sessionIt.second != session)
            sessionIt.second->sendTextFrame(message);
    }
}

#if !MOBILEAPP
void DocumentBroker::askLinkedFilesStatus()
{
    ASSERT_CORRECT_THREAD();

    for (const auto& sessionIt : _sessions)
        sessionIt.second->askLinkedFilesStatus(shared_from_this());
}
#endif // !MOBILEAPP

void DocumentBroker::processBatchUpdates()
{
#if !MOBILEAPP
    if ((_lastActivityTime - _lastNotifiedActivityTime) > 250ms)
    {
        Admin::instance().updateLastActivityTime(_docKey);
        _lastNotifiedActivityTime = _lastActivityTime;
    }
#endif
}

void DocumentBroker::getIOStats(uint64_t &sent, uint64_t &recv)
{
    sent = 0;
    recv = 0;
    ASSERT_CORRECT_THREAD();
    for (const auto& sessionIt : _sessions)
    {
        uint64_t s = 0, r = 0;
        sessionIt.second->getIOStats(s, r);
        sent += s;
        recv += r;
    }
}

#if !MOBILEAPP
void DocumentBroker::checkFileInfo(const std::shared_ptr<ClientSession>& session, int redirectLimit)
{
    assert(_docState.activity() == DocumentState::Activity::SyncFileTimestamp &&
           "Unexpected activity for CheckFileInfo");
    assert(_storage && "Unexpected to not have Storage instance duing SyncFileTimestamp");

    if (!session)
    {
        assert(session && "Expected a valid session to CheckFileInfo");
        return;
    }

    if (_checkFileInfo)
    {
        LOG_DBG("CheckFileInfo is in progress already");
        return;
    }

    std::weak_ptr<ClientSession> weakSession = session;
    auto cfiContinuation = [this, weakSession]([[maybe_unused]] CheckFileInfo& checkFileInfo)
    {
        assert(_docState.activity() == DocumentState::Activity::SyncFileTimestamp &&
               "Expected to be in SyncFileTimestamp activity");
        assert(&checkFileInfo == _checkFileInfo.get() && "Unknown CheckFileInfo instance");
        assert(checkFileInfo.completed() &&
               "Expected CheckFileInfo to be completed when calling the continuation");

        // End the SyncFileTimestamp activity, but don't reset _checkFileInfo yet (it's our caller).
        endActivity();

        if (checkFileInfo.state() == CheckFileInfo::State::Pass && checkFileInfo.wopiInfo())
        {
            Poco::JSON::Object::Ptr object = _checkFileInfo->wopiInfo();

            std::string lastModifiedTime;
            JsonUtil::findJSONValue(object, "LastModifiedTime", lastModifiedTime);

            const std::string& lastKnownTime = _storageManager.getLastModifiedServerTimeString();
            if (lastKnownTime.empty())
            {
                // We have no timestamp to compare against, because the response
                // to an earlier upload carried none and we marked ours unsafe;
                // SharePoint does this. Nothing can be inferred from a timestamp
                // we never had, so take what storage reports as the new baseline
                // rather than read a change into it. This also puts uploads back
                // under the timestamp guard, which an unsafe time disables.
                LOG_INF("After failing to upload ["
                        << _docKey
                        << "], we have no last-known timestamp to compare against. Taking the one "
                           "in storage ["
                        << lastModifiedTime << "] as our baseline");

                _storage->setLastModifiedTime(lastModifiedTime);
                _storageManager.setLastModifiedServerTimeString(lastModifiedTime);
            }
            else if (lastModifiedTime == lastKnownTime)
            {
                // Storage still carries the timestamp we last saw, so nothing has
                // been written since. Our upload didn't land and nobody else has
                // touched the file. There is nothing to reconcile and no conflict;
                // the pending upload can simply be retried.
                LOG_INF("After failing to upload ["
                        << _docKey << "], the timestamp in storage is unchanged at ["
                        << lastModifiedTime
                        << "]. The document in storage is intact; will retry uploading");
            }
            else if (_lastUploadDefinitelyFailed)
            {
                // Our upload did not reach storage, so the new timestamp is
                // somebody else's doing. The user has to decide whether to keep
                // their version or the one in storage.
                LOG_WRN("After our upload definitely failed, the timestamp in storage ["
                        << lastModifiedTime << "] no longer matches our last known ["
                        << lastKnownTime << "]. The document was changed in storage");

                countSaveError(AdminModel::SaveError::CONFLICT_AFTER_FAILED_UPLOAD);
                handleDocumentConflict("Document changed in storage (timestamp changed after a "
                                       "rejected upload).\nLast known timestamp: " +
                                       lastKnownTime + "\nTimestamp in storage: " +
                                       lastModifiedTime);
            }
            else
            {
                // We never got an answer, so our upload may well have landed and
                // the timeout happened after the host had written the file. Work
                // out whether the document in storage is the one we sent.
                std::string storageHash;
                JsonUtil::findJSONValue(object, "SHA256", storageHash);

                std::size_t size = 0;
                JsonUtil::findJSONValue(object, "Size", size);

                // A hash settles it. Only fall back on the size when the host
                // reports no hash, or we could not take one of our own: a byte
                // count is weak evidence of identity, but it beats asking the
                // user to resolve a conflict on every upload that times out.
                const bool haveHashes = !storageHash.empty() && !_lastUploadedFileHash.empty();
                const bool isOurs = haveHashes ? storageHash == _lastUploadedFileHash
                                               : size == _storageManager.getSizeAsUploaded();

                const std::string evidence =
                    haveHashes ? "the SHA-256 in storage [" + storageHash + "] and ours [" +
                                     _lastUploadedFileHash + ']'
                               : "the size in storage " + std::to_string(size) + " and ours " +
                                     std::to_string(_storageManager.getSizeAsUploaded());

                if (isOurs)
                {
                    LOG_INF("After failing to get a response to our upload of ["
                            << _docKey << "], " << evidence
                            << " agree. Assuming our upload did land and synchronizing the "
                               "timestamp to ["
                            << lastModifiedTime << "] (from [" << lastKnownTime << "])");

                    _storage->setLastModifiedTime(lastModifiedTime);
                    _storageManager.setLastModifiedServerTimeString(lastModifiedTime);
                }
                else
                {
                    LOG_WRN("After failing to get a response to our upload, "
                            << evidence << " differ, and the timestamp [" << lastModifiedTime
                            << "] no longer matches our last known [" << lastKnownTime
                            << "]. The document was changed in storage");

                    countSaveError(AdminModel::SaveError::CONFLICT_AFTER_FAILED_UPLOAD);
                    handleDocumentConflict("Document changed in storage (timestamp changed after "
                                           "an upload with no response).\nLast known timestamp: " +
                                           lastKnownTime + "\nTimestamp in storage: " +
                                           lastModifiedTime);
                }
            }
        }
        else
        {
            // We failed to get CheckFileInfo.
            _storage->setLastModifiedTimeUnSafe(); // We can't trust the LastModifiedTime.

            std::shared_ptr<ClientSession> failedSession = weakSession.lock();
            if (checkFileInfo.state() == CheckFileInfo::State::Unauthorized)
            {
                if (failedSession)
                {
                    // Got some response, but not positive. This is an expired session.
                    LOG_WRN("CheckFileInfo on ["
                            << failedSession->getId()
                            << "] failed because it has invalid access_token for [" << _docKey
                            << "], resetting the authorization token");
                    failedSession->invalidateAuthorizationToken();
                }
                else
                {
                    LOG_WRN("CheckFileInfo failed and its session is expired");
                }
            }
            else
            {
                assert(checkFileInfo.state() == CheckFileInfo::State::NoAnswer ||
                       checkFileInfo.state() == CheckFileInfo::State::Transient ||
                       checkFileInfo.state() == CheckFileInfo::State::Fail);
                LOG_INF("CheckFileInfo on ["
                        << _docKey << "] for session #"
                        << (failedSession ? failedSession->getId() : "<expired>") << " timed-out");
            }
        }
    };

    // CheckFileInfo asynchronously.
    assert(!_checkFileInfo && "Unexpected CheckFileInfo in progress");
    _checkFileInfo =
        std::make_shared<CheckFileInfo>(_poll, session->getPublicUri(), std::move(cfiContinuation));
    if (!_checkFileInfo->checkFileInfo(redirectLimit))
    {
        LOG_INF("Resetting async CheckFileInfo as it failed to start");
        _checkFileInfo.reset();
    }
}

bool DocumentBroker::forwardPasteToChild(const std::string& viewId, const std::string& message,
                                         bool binary)
{
    // Intercept a paste of an external URL pointing at an SVG.
    static constexpr std::string_view uriListPastePrefix = "paste mimetype=text/uri-list\n";
    if (!message.starts_with(uriListPastePrefix))
        return false;

    std::string url(message.substr(uriListPastePrefix.size()));
    while (!url.empty() && (url.back() == '\r' || url.back() == '\n'))
        url.pop_back();
    if (!url.starts_with("http"))
        return false;

    try
    {
        const Poco::URI uri{ url };
        // Does the path (ignoring e.g. the fragment) end with SVG?
        if (!uri.getPath().ends_with(".svg"))
            return false;
        // Reject forbidden hosts.
        if (HostUtil::isForbiddenKitHost(uri.getHost()))
            return false;
        std::shared_ptr<http::Session> httpSession(
            StorageConnectionManager::getHttpSession(uri));
        if (!httpSession)
            return false;

        http::Request request(uri.getPathAndQuery());

        http::Session::FinishedCallback finishedCallback =
            [selfWeak = weak_from_this(), viewId, binary,
             uriAnonym = Anonymizer::anonymizeUrl(url)](
                const std::shared_ptr<http::Session>& fetchSession) {
                std::shared_ptr<DocumentBroker> self = selfWeak.lock();
                if (!self)
                    return;
                const std::shared_ptr<const http::Response> response = fetchSession->response();
                if (response->state() != http::Response::State::Complete)
                {
                    LOG_WRN("Paste-of-URL: fetch of [" << uriAnonym << "] did not complete");
                    return;
                }
                if (response->statusLine().statusCode() != http::StatusCode::OK)
                {
                    LOG_WRN("Paste-of-URL: fetch of [" << uriAnonym << "] failed with status "
                                                       << response->statusLine().reasonPhrase());
                    return;
                }
                const std::string& body = response->getBody();
                std::string rewritten
                    = "child-" + viewId
                    + R"( paste mimetype=image/svg+xml;windows_formatname="image/svg+xml")"
                    + '\n' + body;
                self->_childProcess->sendFrame(rewritten, binary);
            };

        httpSession->setFinishedHandler(std::move(finishedCallback));
        if (!httpSession->asyncRequest(request, getPoll()))
            return false;
        httpSession->response()->setBodySizeLimit(MaxHttpFetchSizeBytes);

        // We consumed the message, the caller doesn't forward the original one.
        return true;
    }
    catch (const Poco::Exception& e)
    {
        LOG_WRN("Paste-of-URL: not fetching malformed URL: " << e.displayText());
    }

    // Forward the original message.
    return false;
}

void DocumentBroker::saveForSecurityLabel()
{
    // Any save asked for since the change holds it; a running one may not. While another
    // activity, a save or an upload runs, the poll loop tries again once it ends, so that the
    // labelled file is uploaded after the one in flight.
    if (_labelGenerationInSave >= _labelGeneration ||
        _docState.activity() != DocumentState::Activity::None || _saveManager.isSaving() ||
        isAsyncUploading())
    {
        return;
    }

    std::shared_ptr<ClientSession> session = _labelSession.lock();
    if (!session || !session->isWritable() || session->isReadOnly())
        session = getWriteableSession();

    if (!session || !session->isWritable() || session->isReadOnly())
    {
        // Then no view can upload it either, so the host never sees it.
        LOG_WRN("No view can save the security label change #"
                << _labelGeneration << " of docKey [" << _docKey << ']');
        _labelGenerationInSave = _labelGeneration;
        return;
    }

    // An autosave, written even if Core sees nothing new and uploaded right after.
    if (!sendUnoSave(session, /*dontTerminateEdit=*/true, /*dontSaveIfUnmodified=*/false,
                     /*isAutosave=*/true, /*finalWrite=*/false, std::string()))
    {
        // The next save of the document, by autosave or by a user, carries the change instead.
        LOG_WRN("Failed to save the security label change #" << _labelGeneration << " of docKey ["
                                                              << _docKey << ']');
        _labelGenerationInSave = _labelGeneration;
    }
}

void DocumentBroker::startAccessChecks()
{
    ASSERT_CORRECT_THREAD();

    LOG_INF("Uploaded security label change #"
            << _labelGenerationChecked << " of docKey [" << _docKey << "]. Asking the host whether "
            << _sessions.size() << " view(s) may still access it");

    // A newer label supersedes the checks still running for an older one.
    _accessChecks.clear();

    const auto now = std::chrono::steady_clock::now();
    for (const auto& it : _sessions)
    {
        if (!it.second->isCloseFrame() && !it.second->inWaitDisconnected())
            _accessChecks[it.first].notBefore = now;
    }

    // The checks start on the next pass of the poll loop, where removing a session is safe.
    _poll->wakeup();
}

void DocumentBroker::processAccessChecks(std::chrono::steady_clock::time_point now)
{
    ASSERT_CORRECT_THREAD();

    // Requests that got no answer, or a transient one, are tried this many times in all.
    constexpr unsigned MaxAccessCheckAttempts = 5;

    for (auto it = _accessChecks.begin(); it != _accessChecks.end();)
    {
        const auto sessionIt = _sessions.find(it->first);
        if (sessionIt == _sessions.end())
        {
            it = _accessChecks.erase(it); // The view is gone.
            continue;
        }

        const std::shared_ptr<ClientSession> session = sessionIt->second;
        if (session->isCloseFrame() || session->inWaitDisconnected())
        {
            it = _accessChecks.erase(it); // The view is closing.
            continue;
        }

        AccessCheck& check = it->second;
        if (check.request)
        {
            if (!check.request->completed())
            {
                ++it;
                continue;
            }

            if (!handleAccessCheck(session, *check.request))
            {
                it = _accessChecks.erase(it);
                continue;
            }

            check.request.reset();
            ++check.attempts;
        }
        else if (now >= check.notBefore && session->getAuthorization().isRefreshingToken())
        {
            // The host is giving this view a new token. The check waits for it, so that it asks
            // with the token the view has now.
            check.notBefore = now + std::chrono::seconds(1);
            ++it;
            continue;
        }
        else if (now >= check.notBefore)
        {
            check.request = std::make_shared<CheckFileInfo>(_poll, session->getPublicUri(),
                                                            [](CheckFileInfo&) {});

            // The view's current token, which a refresh may have replaced since the view
            // connected with the one in its URI. A token past its expiry time is sent as it is,
            // as the host may still take it.
            check.request->setAuthorization(session->getAuthorization().withExpiredCredential());
            if (check.request->checkFileInfo(HTTP_REDIRECTION_LIMIT))
            {
                ++it;
                continue;
            }

            LOG_WRN("Failed to start the access check of session [" << session->getId() << ']');
            check.request.reset();
            ++check.attempts;
        }
        else
        {
            ++it;
            continue;
        }

        if (check.attempts >= MaxAccessCheckAttempts)
        {
            LOG_WRN("Giving up the access check of session ["
                    << session->getId() << "] on docKey [" << _docKey << "] after "
                    << check.attempts << " attempts");
            accessUndecided(session);
            it = _accessChecks.erase(it);
            continue;
        }

        // Back off: 1, 2, 4, 8 seconds.
        check.notBefore = now + std::chrono::seconds(1 << (check.attempts - 1));
        ++it;
    }
}

std::chrono::steady_clock::time_point DocumentBroker::nextAccessCheck() const
{
    std::chrono::steady_clock::time_point next;
    for (const auto& it : _accessChecks)
    {
        if (!it.second.request &&
            (next == std::chrono::steady_clock::time_point() || it.second.notBefore < next))
        {
            next = it.second.notBefore;
        }
    }

    return next;
}

bool DocumentBroker::handleAccessCheck(const std::shared_ptr<ClientSession>& session,
                                       CheckFileInfo& check)
{
    const std::string& sessionId = session->getId();
    switch (check.state())
    {
        case CheckFileInfo::State::Pass:
        {
            std::unique_ptr<WOPIFileInfo> wopiFileInfo;
            try
            {
                wopiFileInfo = check.wopiFileInfo(session->getPublicUri());
            }
            catch (const std::exception& exc)
            {
                LOG_WRN("Invalid CheckFileInfo in the access check of session ["
                        << sessionId << "]: " << exc.what());
                accessUndecided(session);
                return false;
            }

            if (!wopiFileInfo)
            {
                LOG_WRN("No CheckFileInfo in the access check of session [" << sessionId << ']');
                accessUndecided(session);
                return false;
            }

            // The host grants full editing, commenting only, managing tracked changes only, or
            // viewing only. A view keeps its access when the host still grants each thing the view
            // can do.
            const bool canOnlyComment = wopiFileInfo->getUserCanOnlyComment();
            const bool canOnlyManageRedlines = wopiFileInfo->getUserCanOnlyManageRedlines();
            const bool canEdit =
                wopiFileInfo->getUserCanWrite() && !canOnlyComment && !canOnlyManageRedlines;
            const bool canComment = canEdit || canOnlyComment;
            const bool canManageRedlines = canEdit || canOnlyManageRedlines;
            session->setWopiFileInfo(std::move(wopiFileInfo));

            const bool viewEdits = session->isWritable() && !session->isReadOnly();
            const bool viewComments = session->isWritable() && session->isAllowChangeComments();
            const bool viewManagesRedlines =
                session->isWritable() && session->isAllowManageRedlines();
            if ((viewEdits && !canEdit) || (viewComments && !canComment) ||
                (viewManagesRedlines && !canManageRedlines))
            {
                LOG_INF("The user of session [" << sessionId << "] can no longer write docKey ["
                                                << _docKey << "] with the security label change");
                revokeAccess(session, "accessdowngraded");
            }
            else
            {
                LOG_DBG("Session [" << sessionId << "] keeps its access to docKey [" << _docKey
                                    << ']');
            }

            return false;
        }

        case CheckFileInfo::State::Unauthorized:
            if (session->getAuthorization().isExpired())
            {
                // The host may have refused the token for its age alone, which says nothing
                // about the label.
                LOG_WRN("The host refused the expired token of session ["
                        << sessionId << "] in its access check");
                break;
            }

            LOG_INF("The user of session [" << sessionId << "] lost access to docKey [" << _docKey
                                            << "] with the security label change");
            revokeAccess(session, "accessrevoked");
            return false;

        case CheckFileInfo::State::NoAnswer:
        case CheckFileInfo::State::Transient:
            LOG_WRN("The access check of session ["
                    << sessionId << "] got " << CheckFileInfo::name(check.state()) << ". Retrying");
            return true;

        case CheckFileInfo::State::None:
        case CheckFileInfo::State::Active:
        case CheckFileInfo::State::Fail:
            break;
    }

    LOG_WRN("The access check of session [" << sessionId << "] failed with "
                                            << CheckFileInfo::name(check.state()));
    accessUndecided(session);
    return false;
}

void DocumentBroker::revokeAccess(const std::shared_ptr<ClientSession>& session,
                                  const std::string& kind)
{
    LOG_WRN("Disconnecting session [" << session->getId() << "] of docKey [" << _docKey
                                      << "] after the security label change: " << kind);

    // Nothing is saved or uploaded on behalf of this view any more.
    session->setWritable(false);
    session->invalidateAuthorizationToken();

    session->closeWithError(kind);
    removeSession(session);
}

void DocumentBroker::accessUndecided(const std::shared_ptr<ClientSession>& session)
{
    // The view closes as when its user closes it: it keeps its token, so its edits are saved
    // and uploaded with it. Opening the document again asks the host anew.
    LOG_WRN("No decision on the access of session ["
            << session->getId() << "] to docKey [" << _docKey
            << "] with the security label change. Closing the view");
    session->closeWithError("accessunverified");
    removeSession(session);
}

bool DocumentBroker::mustAskFilePluginAboutJoin() const
{
    ASSERT_CORRECT_THREAD();
    return FilePlugin::isEnabled() && _storage && _storage->isDownloaded() &&
           dynamic_cast<WopiStorage*>(_storage.get());
}

bool DocumentBroker::filePluginChecksLabels() const
{
    ASSERT_CORRECT_THREAD();
    return FilePlugin::isEnabled() && dynamic_cast<WopiStorage*>(_storage.get()) &&
           FilePlugin::checksLabels();
}

void DocumentBroker::askFilePluginAboutJoin(const std::shared_ptr<ClientSession>& session,
                                            std::function<void(FilePlugin::Access)> onAnswer)
{
    ASSERT_CORRECT_THREAD();

    const std::string sessionId = session->getId();
    std::function<void(FilePlugin::Access)> answer =
        [this, session, onAnswer = std::move(onAnswer)](FilePlugin::Access access)
    {
        ASSERT_CORRECT_THREAD();
        _joinQuestions.erase(session->getId());
        LOG_INF("The file plugin answers " << access << " for session [" << session->getId()
                                           << "] to join docKey [" << _docKey << ']');
        session->setFilePluginJoinAnswer(access);
        onAnswer(access);
    };

    WopiStorage* wopiStorage = dynamic_cast<WopiStorage*>(_storage.get());
    assert(wopiStorage && "Expected a WOPI document");
    std::unique_ptr<FilePlugin::Question> question =
        wopiStorage->askCanJoin(session->getAuthorization(), _poll, answer);
    if (!question)
    {
        LOG_ERR("No document as storage has it to ask the file plugin about session ["
                << sessionId << "] joining docKey [" << _docKey << ']');
        answer(FilePlugin::Access::Failed);
        return;
    }

    _joinQuestions[sessionId] = std::move(question);
}

void DocumentBroker::recheckUsersWithFilePlugin()
{
    ASSERT_CORRECT_THREAD();

    if (!mustAskFilePluginAboutJoin())
        return;

    // A copy, as an answer can remove its session.
    std::vector<std::shared_ptr<ClientSession>> sessions;
    for (const auto& it : _sessions)
    {
        if (!it.second->isCloseFrame() && !it.second->inWaitDisconnected())
            sessions.push_back(it.second);
    }

    for (const std::shared_ptr<ClientSession>& session : sessions)
    {
        askFilePluginAboutJoin(session, [this, sessionId = session->getId()](
                                            FilePlugin::Access access)
                               { handleFilePluginRecheckAnswer(sessionId, access); });
    }
}

void DocumentBroker::withdrawFilePluginRechecks()
{
    ASSERT_CORRECT_THREAD();

    // A view that is open has a session. A user who is still joining has none yet.
    std::erase_if(_joinQuestions, [this](const auto& question)
                  { return _sessions.contains(question.first); });
}

void DocumentBroker::handleFilePluginRecheckAnswer(const std::string& sessionId,
                                              FilePlugin::Access access)
{
    ASSERT_CORRECT_THREAD();

    const auto it = _sessions.find(sessionId);
    if (it == _sessions.end())
        return;

    // A copy, as losing access removes the session from _sessions.
    const std::shared_ptr<ClientSession> session = it->second;
    if (session->isCloseFrame() || session->inWaitDisconnected())
        return;

    switch (access)
    {
        case FilePlugin::Access::Allowed:
            break;
        case FilePlugin::Access::ReadOnly:
        {
            const bool wasWritable = session->isWritable();
            if (wasWritable)
            {
                LOG_INF("The user of session [" << sessionId << "] can no longer write docKey ["
                                                << _docKey << "] with the security label change");
                // The browser offers a switch to editing while it holds the host's word that
                // the user can write. It loses that before it hears of the read-only view.
                session->sendTextFrame(R"(wopi: {"UserCanWrite":false})");
            }
            // Sends the browser "perm: readonly", and tells the kit.
            session->setWritePermission(false);
            if (wasWritable)
                session->sendFileMode(session->isReadOnly(), session->isAllowChangeComments(),
                                      session->isAllowManageRedlines());
            break;
        }
        case FilePlugin::Access::Refused:
            // The plugin cannot judge a user who has to sign in again. Their page loads again,
            // which signs them in and asks about them anew.
            if (session->getAuthorization().getFilePluginCredential()->withdrawn)
                accessUndecided(session);
            else
                revokeAccess(session, "accessrevoked");
            break;
        case FilePlugin::Access::Failed:
            accessUndecided(session);
            break;
    }
}

void DocumentBroker::tellFilePluginLabelChanged(const std::shared_ptr<ClientSession>& session,
                                                const FilePlugin::SecurityLabelChange& change)
{
    ASSERT_CORRECT_THREAD();

    WopiStorage* wopiStorage = dynamic_cast<WopiStorage*>(_storage.get());
    if (!wopiStorage || !FilePlugin::isEnabled())
        return;

    // The question belongs to the document, so it stops when the document closes.
    const std::uint64_t id = ++_labelQuestionCount;
    std::unique_ptr<FilePlugin::Question> question = wopiStorage->tellLabelChanged(
        session->getAuthorization(), change, _poll,
        [this, id](FilePlugin::Access access)
        {
            ASSERT_CORRECT_THREAD();
            _labelQuestions.erase(id);

            if (access == FilePlugin::Access::Allowed)
                LOG_INF("The file plugin took the security label change of docKey [" << _docKey
                                                                                     << ']');
            else
                LOG_WRN("The file plugin answers " << access
                                                   << " to the security label change of docKey ["
                                                   << _docKey << "], which changes nothing");

            UNITWSD_CALL_INSTANCE(_unitWsd, onFilePluginLabelAnswer(
                                                _docKey, std::string(FilePlugin::nameShort(access))));
        });

    if (question)
        _labelQuestions.emplace(id, std::move(question));
}

namespace
{
/// How often a session's user can start to sign in.
constexpr int MaxSignInAttempts = 5;

/// The state parameter of callbackQuery, or empty when it does not have exactly one.
std::string stateOfSignInAnswer(const std::string& callbackQuery)
{
    std::string state;
    int states = 0;
    try
    {
        Poco::URI callback;
        callback.setRawQuery(callbackQuery);
        for (const auto& [name, value] : callback.getQueryParameters())
        {
            if (name == "state")
            {
                state = value;
                ++states;
            }
        }
    }
    catch (const Poco::Exception&)
    {
        return std::string();
    }

    return states == 1 ? state : std::string();
}
} // namespace

void DocumentBroker::signInThroughFilePlugin(
    const std::shared_ptr<ClientSession>& session, const std::string& userId,
    const std::string& redirect, const std::string& postMessageOrigin,
    const std::string& wopiBaseFileName, std::function<void(FilePlugin::Access, bool)> onSignedIn)
{
    ASSERT_CORRECT_THREAD();

    addSignInWait(session, userId, redirect, postMessageOrigin, wopiBaseFileName,
                  /*again=*/false, std::move(onSignedIn));
    startFilePluginSignIn(session->getId(), /*retry=*/false);
}

void DocumentBroker::signInAgainThroughFilePlugin(const std::shared_ptr<ClientSession>& session)
{
    ASSERT_CORRECT_THREAD();

    // One request to sign in covers every upload that is refused while the user answers it.
    if (_signInWaits.contains(session->getId()))
        return;

    WopiStorage* wopiStorage = dynamic_cast<WopiStorage*>(_storage.get());
    addSignInWait(session, session->getUserId(),
                  session->getSubURLForEndpoint(std::string(FilePluginSignIn::CallbackPath)),
                  std::string(), wopiStorage ? wopiStorage->getStorageFilename() : std::string(),
                  /*again=*/true,
                  [this, session](FilePlugin::Access access, bool /*documentEnds*/)
                  { answerFilePluginSignInAgain(session, access); });
    startFilePluginSignIn(session->getId(), /*retry=*/false);
}

void DocumentBroker::answerFilePluginSignInAgain(const std::shared_ptr<ClientSession>& session,
                                                 FilePlugin::Access access)
{
    ASSERT_CORRECT_THREAD();

    // The wait of a sign-in that failed is still there.
    _signInWaits.erase(session->getId());

    const bool uploadWaits = !_storageManager.lastUploadSuccessful();
    if (access != FilePlugin::Access::Allowed)
    {
        session->sendTextFrame("signinfailed:");
        if (uploadWaits)
            session->sendTextFrameAndLogError("error: cmd=storage kind=savefailed");
        return;
    }

    if (uploadWaits)
    {
        LOG_INF("Session [" << session->getId() << "] of docKey [" << _docKey
                            << "] signed in again. Retrying upload");
        checkAndUploadToStorage(session, /*justSaved=*/false);
    }
}

void DocumentBroker::addSignInWait(const std::shared_ptr<ClientSession>& session,
                                   const std::string& userId, const std::string& redirect,
                                   const std::string& postMessageOrigin,
                                   const std::string& wopiBaseFileName, bool again,
                                   std::function<void(FilePlugin::Access, bool)> onSignedIn)
{
    const std::string sessionId = session->getId();
    LOG_INF("Session [" << sessionId << "] of docKey [" << _docKey
                        << "] waits for the file plugin to start a sign-in");
    SignInWait& wait = _signInWaits[sessionId];
    wait.session = session;
    wait.userId = userId;
    wait.redirect = redirect;
    wait.postMessageOrigin = postMessageOrigin;
    wait.wopiBaseFileName = wopiBaseFileName;
    wait.again = again;
    wait.onSignedIn = std::move(onSignedIn);
    if (const std::chrono::seconds limit = FilePluginSignIn::getWaitLimit(); limit.count() > 0)
        wait.deadline = std::chrono::steady_clock::now() + limit;
}

void DocumentBroker::startFilePluginSignIn(const std::string& sessionId, bool retry)
{
    ASSERT_CORRECT_THREAD();

    const auto it = _signInWaits.find(sessionId);
    if (it == _signInWaits.end())
        return;

    SignInWait& wait = it->second;
    if (++wait.attempts > MaxSignInAttempts)
    {
        LOG_WRN("The user of session [" << sessionId << "] of docKey [" << _docKey
                                        << "] did not sign in after " << MaxSignInAttempts
                                        << " attempts");
        failFilePluginSignIn(sessionId);
        return;
    }

    wait.state = Util::rng::getHexString(32);
    wait.pending.clear();
    wait.question = FilePlugin::startSignIn(
        wait.session->getAuthorization(), wait.redirect, wait.state, wait.userId,
        wait.wopiBaseFileName, _poll,
        [this, sessionId, retry](FilePlugin::Access access, const FilePlugin::SignInWindow& window)
        { answerFilePluginSignInStart(sessionId, retry, access, window); });
}

void DocumentBroker::answerFilePluginSignInStart(const std::string& sessionId, bool retry,
                                                 FilePlugin::Access access,
                                                 const FilePlugin::SignInWindow& window)
{
    ASSERT_CORRECT_THREAD();

    const auto it = _signInWaits.find(sessionId);
    if (it == _signInWaits.end())
        return;

    SignInWait& wait = it->second;
    wait.question.reset();
    // The address is one word of the message to the client.
    if (access != FilePlugin::Access::Allowed || window.url.find(' ') != std::string::npos)
    {
        LOG_ERR("The file plugin cannot start a sign-in for session ["
                << sessionId << "] of docKey [" << _docKey << ']');
        failFilePluginSignIn(sessionId);
        return;
    }

    if (!window.needed)
    {
        LOG_INF("Session [" << sessionId << "] of docKey [" << _docKey << "] needs no sign-in");
        // With no sign-in to renew, a user whose upload was refused stays refused.
        if (wait.again)
        {
            failFilePluginSignIn(sessionId);
            return;
        }

        // The page of the sign-in that did not succeed hides.
        if (retry)
            wait.session->sendTextFrame("signedin:");
        allowFilePluginSignIn(sessionId);
        return;
    }

    wait.pending = window.pending;
    std::string message = "signin: " + window.url;
    if (!wait.postMessageOrigin.empty())
        message += " origin=" + wait.postMessageOrigin;
    if (retry)
        message += " retry";
    if (wait.again)
        message += " again";
    wait.session->sendTextFrame(message);
}

void DocumentBroker::finishFilePluginSignIn(const std::string& sessionId,
                                            const std::string& callbackQuery)
{
    ASSERT_CORRECT_THREAD();

    const auto it = _signInWaits.find(sessionId);
    if (it == _signInWaits.end() || !it->second.onSignedIn || it->second.question)
        return;

    SignInWait& wait = it->second;
    if (wait.state.empty() || stateOfSignInAnswer(callbackQuery) != wait.state)
    {
        LOG_WRN("Session [" << sessionId << "] of docKey [" << _docKey
                            << "] sent the answer of a sign-in that it does not wait for");
        startFilePluginSignIn(sessionId, /*retry=*/true);
        return;
    }

    // A sign-in is answered once.
    wait.state.clear();
    wait.question =
        FilePlugin::finishSignIn(wait.session->getAuthorization(), wait.pending, callbackQuery,
                                 wait.userId, _poll, [this, sessionId](FilePlugin::Access access)
                                 { answerFilePluginSignInFinish(sessionId, access); });
}

void DocumentBroker::answerFilePluginSignInFinish(const std::string& sessionId,
                                                  FilePlugin::Access access)
{
    ASSERT_CORRECT_THREAD();

    const auto it = _signInWaits.find(sessionId);
    if (it == _signInWaits.end())
        return;

    if (access != FilePlugin::Access::Allowed)
    {
        LOG_WRN("The sign-in of session [" << sessionId << "] of docKey [" << _docKey
                                           << "] ended with " << access << ", starting again");
        startFilePluginSignIn(sessionId, /*retry=*/true);
        return;
    }

    LOG_INF("The user of session [" << sessionId << "] of docKey [" << _docKey
                                    << "] signed in through the file plugin");
    it->second.session->sendTextFrame("signedin:");
    allowFilePluginSignIn(sessionId);
}

void DocumentBroker::allowFilePluginSignIn(const std::string& sessionId)
{
    ASSERT_CORRECT_THREAD();

    const auto it = _signInWaits.find(sessionId);
    if (it == _signInWaits.end() || !it->second.onSignedIn)
        return;

    std::function<void(FilePlugin::Access, bool)> onSignedIn = std::move(it->second.onSignedIn);
    _signInWaits.erase(it);
    onSignedIn(FilePlugin::Access::Allowed, /*documentEnds=*/false);
}

void DocumentBroker::failFilePluginSignIn(const std::string& sessionId, bool documentEnds)
{
    ASSERT_CORRECT_THREAD();

    const auto it = _signInWaits.find(sessionId);
    if (it == _signInWaits.end() || !it->second.onSignedIn)
        return;

    SignInWait& wait = it->second;
    wait.question.reset();
    wait.state.clear();
    std::function<void(FilePlugin::Access, bool)> onSignedIn = std::move(wait.onSignedIn);
    wait.onSignedIn = nullptr;
    onSignedIn(FilePlugin::Access::Failed, documentEnds);
}

void DocumentBroker::failFilePluginSignIns()
{
    ASSERT_CORRECT_THREAD();

    std::vector<std::string> waiting;
    for (const auto& [sessionId, wait] : _signInWaits)
        waiting.push_back(sessionId);

    for (const std::string& sessionId : waiting)
        failFilePluginSignIn(sessionId, /*documentEnds=*/true);
}

void DocumentBroker::expireFilePluginSignIns(std::chrono::steady_clock::time_point now)
{
    ASSERT_CORRECT_THREAD();

    std::vector<std::string> expired;
    for (const auto& [sessionId, wait] : _signInWaits)
    {
        if (wait.onSignedIn && wait.deadline != std::chrono::steady_clock::time_point() &&
            now > wait.deadline)
            expired.push_back(sessionId);
    }

    for (const std::string& sessionId : expired)
    {
        LOG_WRN("The user of session [" << sessionId << "] of docKey [" << _docKey
                                        << "] did not sign in in time");
        failFilePluginSignIn(sessionId);
    }
}
#endif // !MOBILEAPP

std::vector<std::shared_ptr<ClientSession>> DocumentBroker::getSessionsTestOnlyUnsafe()
{
    std::vector<std::shared_ptr<ClientSession>> result;
    for (const auto& it : _sessions)
        result.push_back(it.second);
    return result;
}

void DocumentBroker::dumpState(std::ostream& os)
{
    uint64_t sent = 0, recv = 0;
    getIOStats(sent, recv);

    const auto now = std::chrono::steady_clock::now();

    os << "\nDocumentBroker [" << _docId << "] Dump: [" << getDocKey() << "], pid: " << getPid();
    if (_docState.isMarkedToDestroy())
        os << " *** Marked to destroy ***";
    else
        os << " has live sessions";
    if (isLoaded())
        os << "\n  loaded in: " << _loadDuration;
    else
        os << "\n  still loading... "
           << std::chrono::duration_cast<std::chrono::seconds>(now - _createTime);
    os << "\n  now: " << Util::getClockAsString(now);
    os << "\n  detached: " << isDetached();
    std::size_t parkedSessions = 0;
    for (const auto& it : _sessions)
        if (it.second->isParked())
            ++parkedSessions;
    os << "\n  parked sessions: " << parkedSessions;
#if !MOBILEAPP
    os << "\n  preview sessions: " << _previewSessions.size();
    for (const auto& it : _previewSessions)
        it.second->dumpState(os);
#endif
    os << "\n  last view position: part " << _lastViewPosition.part << ", zoom "
       << _lastViewPosition.zoomPercent << ", edit mode "
       << _lastViewPosition.editMode << ", area "
       << _lastViewPosition.visibleArea.getLeft() << ','
       << _lastViewPosition.visibleArea.getTop() << ' '
       << _lastViewPosition.visibleArea.getWidth() << 'x'
       << _lastViewPosition.visibleArea.getHeight() << ", cursor "
       << _lastViewPosition.cursor.getLeft() << ',' << _lastViewPosition.cursor.getTop()
       << ", selection " << _lastViewPosition.selectionStart.getLeft() << ','
       << _lastViewPosition.selectionStart.getTop() << " to "
       << _lastViewPosition.selectionEnd.getLeft() << ','
       << _lastViewPosition.selectionEnd.getTop() << ", cell ["
       << _lastViewPosition.cellAddress << ']';
    const int childPid = _childProcess ? _childProcess->getPid() : 0;
    os << "\n  child PID: " << childPid;
    os << "\n  sent: " << sent << " bytes";
    os << "\n  recv: " << recv << " bytes";
    os << "\n  jail id: " << _jailId;
    os << "\n  filename: " << Anonymizer::anonymizeUrl(_filename);
    os << "\n  public uri: " << _uriPublic.toString();
    os << "\n  jailed uri: " << Anonymizer::anonymizeUrl(_uriJailed);
    os << "\n  doc key: " << _docKey;
    os << "\n  doc id: " << _docId;
    os << "\n  num sessions: " << _sessions.size();
#if !MOBILEAPP
    os << "\n  file plugin join questions: " << _joinQuestions.size();
    os << "\n  security label requests: " << _labelRequests.size();
    os << "\n  file plugin sign-in waits: " << _signInWaits.size();
    _remoteLinks.dumpState(os);
#endif
    os << "\n  createTime: " << Util::getTimeForLog(now, _createTime);
    os << "\n  stop: " << _stop;
    os << "\n  closeReason: " << _closeReason;
    os << "\n  modified?: " << isModified();
    os << "\n  possibly-modified: " << isPossiblyModified();
    os << "\n  canSave: " << name(canSaveToDisk());
    os << "\n  canUpload: " << name(canUploadToStorage());
    os << "\n  isStorageOutdated: " << isStorageOutdated();
    os << "\n  needToUpload: " << name(needToUploadToStorage());
    os << "\n  documentChangedInStorage: " << _documentChangedInStorage;
    os << "\n  documentChangedInStorageByCollab: " << _documentChangedInStorageByCollab;
    os << "\n  forceUploadAfterSave: " << _forceUploadAfterSave;
    os << "\n  forceUploadOfSavedFile: " << _forceUploadOfSavedFile;
    os << "\n  lastUploadDefinitelyFailed: " << _lastUploadDefinitelyFailed;
    os << "\n  refusedUpload: " << isRefusedUpload();
    os << "\n  lastResortUpload: " << _lastResortUpload;
    os << "\n  lastResortUploadFailed: " << _lastResortUploadFailed;
    os << "\n  uploadWaiting: " << _uploadWaiting;
    os << "\n  uploadWaitingForced: " << _uploadWaitingForced;
    os << "\n  lastUploadedFileHash: "
       << (_lastUploadedFileHash.empty() ? "<none>" : _lastUploadedFileHash);
    os << "\n  checkFileInfo grace: ";
    if (_checkFileInfoNotBefore > now)
        os << "waiting "
           << std::chrono::duration_cast<std::chrono::milliseconds>(_checkFileInfoNotBefore - now);
    else
        os << "none";
#if !MOBILEAPP
    os << "\n  localEditorsExpiry: ";
    if (_localEditorsExpiry != std::chrono::steady_clock::time_point()) {
        os << "in "
           << std::chrono::duration_cast<std::chrono::milliseconds>(_localEditorsExpiry - now);
    } else {
        os << "none";
    }
    os << "\n  labelGeneration: " << _labelGeneration;
    os << "\n  labelGenerationInSave: " << _labelGenerationInSave;
    os << "\n  labelGenerationSaved: " << _labelGenerationSaved;
    os << "\n  labelGenerationUploading: " << _labelGenerationUploading;
    os << "\n  labelGenerationChecked: " << _labelGenerationChecked;
    os << "\n  labelGenerationRemoved: " << _labelGenerationRemoved;
    const std::shared_ptr<ClientSession> labelSession = _labelSession.lock();
    os << "\n  labelSession: " << (labelSession ? labelSession->getId() : "<none>");
    os << "\n  accessChecks: " << _accessChecks.size();
    for (const auto& it : _accessChecks)
    {
        os << "\n    session [" << it.first << "]: attempts: " << it.second.attempts;
        if (it.second.request)
            os << ", request: " << CheckFileInfo::name(it.second.request->state());
        else if (it.second.notBefore > now)
            os << ", next in: "
               << std::chrono::duration_cast<std::chrono::milliseconds>(it.second.notBefore - now);
        else
            os << ", due";
    }
#endif
    os << "\n  lastActivityTime: " << Util::getTimeForLog(now, _lastActivityTime);
    os << "\n  haveActivityAfterSaveRequest: " << haveActivityAfterSaveRequest();
    os << "\n  lastModifyActivityTime: " << Util::getTimeForLog(now, _lastModifyActivityTime);
    os << "\n  haveModifyActivityAfterSaveRequest: " << haveModifyActivityAfterSaveRequest();
    os << "\n  loadDuration (ms): " << _loadDuration.count();
    os << "\n  wopiDownloadDuration (ms): " << _wopiDownloadDuration.count();
    os << "\n  alwaysSaveOnExit: " << (_alwaysSaveOnExit?"true":"false");
    os << "\n  backgroundAutoSave: " << (_backgroundAutoSave?"true":"false");
    os << "\n  backgroundManualSave: " << (_backgroundManualSave?"true":"false");
    os << "\n  anySaveEverFailed: " << (_anySaveEverFailed?"true":"false");
    os << "\n  isViewFileExtension: " << _isViewFileExtension;
    os << "\n  isHybridPDF: " << _isHybridPDF;
    os << "\n  isViewOnlyPDF: " << _isViewOnlyPDF;
    os << "\n  Total PSS: " << ProcUtil::getProcessTreePss(ProcUtil::getProcessId()) << " KB";
    if (childPid)
        os << "\n  Doc PSS: " << ProcUtil::getProcessTreePss(childPid) << " KB";
    if constexpr (!Util::isMobileAppBuild())
    {
        os << "\n  last quarantined version: "
           << (_quarantine && Quarantine::isEnabled() ? _quarantine->lastQuarantinedFilePath()
                                                       : "<unavailable>");
    }

    if (_limitLifeSeconds > std::chrono::seconds::zero())
        os << "\n  life limit in seconds: " << _limitLifeSeconds.count();
    os << "\n  upload in flight: " << bool(_uploadRequest);
    os << "\n  lock update in flight: " << bool(_lockStateUpdateRequest);
#if !MOBILEAPP
    os << "\n  checkFileInfo in flight: " << bool(_checkFileInfo);
    os << "\n  presets install in flight: " << bool(_asyncInstallTask);
#endif
    os << "\n  configId: " << _configId;
    os << "\n  extensionsStarted: " << _extensionsStarted;
    os << "\n  userConfigId: " << _userConfigId;
    os << "\n  orig uri: " << Anonymizer::anonymizeUrl(_uriOrig);
    os << "\n  lastEditingSessionId: "
       << (_lastEditingSessionId.empty() ? "<none>" : _lastEditingSessionId);
    os << "\n  renameSessionId: " << (_renameSessionId.empty() ? "<none>" : _renameSessionId);
    os << "\n  isViewSettingsUpdated: " << _isViewSettingsUpdated;
    os << "\n  migrateMsgReceived: " << _migrateMsgReceived;
    os << "\n  firstTileSent: " << _firstTileSent;
    os << "\n  loadStampsSent: " << _loadStampsSent;
    os << "\n  tileVersion: " << _tileVersion;
    os << "\n  renderedTileCount: " << _debugRenderedTileCount;
    os << "\n  lastNotifiedActivityTime: " << Util::getTimeForLog(now, _lastNotifiedActivityTime);
    // Counts only: the contents are per-document data, and a state dump is not
    // the place to spill it.
    os << "\n  registeredDownloadLinks: " << _registeredDownloadLinks.size();
    os << "\n  embeddedMedia: " << _embeddedMedia.size();
    os << "\n  initialStateSet: " << _isInitialStateSet.size();
#if !MOBILEAPP
    os << "\n  presetTimestamps: " << _presetTimestamp.size();
#endif
    os << "\n  idle time: " << getIdleTime();
    os << "\n  cursor X: " << _cursorPosX << ", Y: " << _cursorPosY << ", W: " << _cursorWidth
       << ", H: " << _cursorHeight;

    os << "\n  DocumentState:";
    _docState.dumpState(os, "\n    ");

    if (_docState.activity() == DocumentState::Activity::Rename)
        os << "\n  (new name: " << _renameFilename << ')';

    os << "\n  SaveManager:";
    _saveManager.dumpState(os, "\n    ");
    os << "\n    saves waiting in kit: " << _savesWaitingInKit;
    os << "\n    sessions of skipped saves: " << _sessionsOfSkippedSaves.size();

    os << "\n  StorageManager:";
    _storageManager.dumpState(os, "\n    ");

    os << "\n    Last StorageAttributes:";
    _lastStorageAttrs.dumpState(os, "\n      ");
    os << "\n    Current StorageAttributes:";
    _currentStorageAttrs.dumpState(os, "\n      ");
    os << "\n    Next StorageAttributes:";
    _nextStorageAttrs.dumpState(os, "\n      ");

    os << "\n  Storage:";
    if (_storage)
        _storage->dumpState(os, "\n    ");
    else
        os << " none";

    if (_lockCtx)
    {
        os << '\n';
        _lockCtx->dumpState(os);
    }

    if (_tileCache)
    {
        os << '\n';
        _tileCache->dumpState(os);
    }

    os << '\n';
    _poll->dumpState(os);

    if constexpr (!Util::isMobileAppBuild())
    {
        // Bit nasty - need a cleaner way to dump state.
        if (!_sessions.empty())
        {
            os << "\n  Document broker sessions [" << _sessions.size()
               << "], should duplicate the above:";
            for (const auto& it : _sessions)
            {
                auto proto = it.second->getProtocol();
                auto proxy = dynamic_cast<ProxyProtocolHandler*>(proto.get());
                if (proxy)
                    proxy->dumpProxyState(os);
                else
                    std::static_pointer_cast<MessageHandlerInterface>(it.second)->dumpState(os);
            }
        }
    }

    os << "\n End DocumentBroker [" << _docId << "] Dump\n";
}

bool DocumentBroker::isAsyncUploading() const
{
    if (!_storage)
        return false;

    StorageBase::AsyncUpload::State state = _storage->queryLocalFileToStorageAsyncUploadState().state();

    return state == StorageBase::AsyncUpload::State::Running;
}

void DocumentBroker::addEmbeddedMedia(const std::string& id, const std::string& json)
{
    LOG_TRC("Adding embeddedmedia with id [" << id << "]: " << json);

    // Store the original json with the internal, temporary, file URI.
    _embeddedMedia[id] = json;
}

void DocumentBroker::removeEmbeddedMedia(const std::string& json)
{
    Poco::JSON::Object::Ptr object;
    if (JsonUtil::parseJSON(json, object))
    {
        const std::string id = JsonUtil::getJSONValue<std::string>(object, "id");
        if (id.empty())
        {
            LOG_ERR("Invalid embeddedmedia json without id: " << json);
        }
        else
        {
            LOG_TRC("Removing embeddedmedia with id [" << id << "]: " << json);
            _embeddedMedia.erase(id);
        }
    }
}

// This is used on mobile to allow our custom URL handling to get the media path
//
// on iOS this works through CoolURLSchemeHandler.mm, which handles cool:/cool/media?Tag=... requests in much the same way as
// https://.../cool/media?Tag=... would be handled by COOLWSD on a server. As part of that, we need to get the media path from
// the tag using this function
std::string DocumentBroker::getEmbeddedMediaPath(const std::string& id, const std::string& field)
{
    const auto it = _embeddedMedia.find(id);

    if (it == _embeddedMedia.end())
    {
        LOG_ERR("Invalid media request in Doc [" << _docId << "] with tag [" << id << ']');
        return std::string();
    }

    LOG_TRC("Media: " << it->second);
    Poco::JSON::Object::Ptr object;

    if (!JsonUtil::parseJSON(it->second, object))
    {
        LOG_ERR("Invalid media object in Doc [" << _docId << "] with tag [" << id << "] (could not parse JSON)");
        return std::string();
    }

    if (JsonUtil::getJSONValue<std::string>(object, "id") != id)
    {
        LOG_ERR("Invalid media object in Doc [" << _docId << "] with tag [" << id << "] (ID does not match search)");
        return std::string();
    }

    const std::string url = JsonUtil::getJSONValue<std::string>(object, field);
    if (url.empty())
    {
        LOG_DBG("Media object in Doc [" << _docId << "] with tag [" << id << "] has no [" << field << ']');
        return std::string();
    }

    if (!Util::toLower(url).starts_with("file://"))
    {
        LOG_ERR("Invalid media object in Doc [" << _docId << "] with tag [" << id << "] (URL does not start with file://)");
        return std::string();
    }

    std::string localPath = url.substr(sizeof("file:///") - 1);
    return getAbsoluteMediaPath(std::move(localPath));
}

std::string DocumentBroker::getAbsoluteMediaPath(std::string localPath)
{
#if !MOBILEAPP
    if (!Util::isMobileApp())
        return findFileInJail(std::move(localPath));
#endif
    return getJailRoot() + "/" + localPath;
}

void DocumentBroker::onUrpMessage(const char* data, size_t len)
{
    const auto session = getWriteableSession();
    if (session)
    {
        static constexpr std::string_view header = "urp: ";
        const size_t responseSize = header.size() + len;
        std::vector<char> response(responseSize);
        std::memcpy(response.data(), header.data(), header.size());
        std::memcpy(response.data() + header.size(), data, len);
        session->sendBinaryFrame(response.data(), responseSize);
    }
}

#if !MOBILEAPP && !WASMAPP

void DocumentBroker::switchMode(const std::shared_ptr<ClientSession>& session,
                                const std::string& mode)
{
    ASSERT_CORRECT_THREAD();

    if (mode == "online")
    {
        //TODO: Sanity check that we aren't running in WASM, otherwise we can't do anything.
        startSwitchingToOnline();
    }
    else if (mode == "offline")
    {
        // We must be in Collaborative mode.

        if (_sessions.size() > 1)
        {
            session->sendTextFrame("error: cmd=switch kind=multiviews");
            return;
        }

        startSwitchingToOffline(session);
    }
}

void DocumentBroker::startSwitchingToOffline(const std::shared_ptr<ClientSession>& session)
{
    LOG_DBG("Starting switching to Offline mode");

    if (_docState.activity() != DocumentState::Activity::None)
    {
        // It's not safe to call startActivity() while executing another.
        return;
    }

    // Transition.
    if (!startActivity(DocumentState::Activity::SwitchingToOffline))
    {
        // The issue is logged.
        return;
    }

    // Block the UI to prevent further changes and notify the user.
    blockUI("switchingtooffline");

    constexpr bool dontTerminateEdit = false; // We will save and reload: terminate.
    constexpr bool dontSaveIfUnmodified = true;
    constexpr bool isAutosave = false;
    constexpr bool finalWrite = true;
    sendUnoSave(session, dontTerminateEdit, dontSaveIfUnmodified, isAutosave, finalWrite);
}

void DocumentBroker::endSwitchingToOffline()
{
    LOG_DBG("Ending switching to Offline mode");

    unblockUI();

    endActivity();
}

void DocumentBroker::startSwitchingToOnline()
{
    LOG_DBG("Starting switching to Online mode");

    if (_docState.activity() != DocumentState::Activity::None)
    {
        // It's not safe to call startActivity() while executing another.
        return;
    }

    // Transition.
    if (!startActivity(DocumentState::Activity::SwitchingToOnline))
    {
        // The issue is logged.
        return;
    }

    // Block the UI to prevent further changes and notify the user.
    blockUI("switchingtoonline");
}

void DocumentBroker::switchToOffline()
{
    ASSERT_CORRECT_THREAD();

    // We should end SwitchingToOffline if the conditions change.
    LOG_ASSERT_MSG(_sessions.size() == 1,
                   "Unexpected number of sessions for SwitchingToOffline in post-upload");
    LOG_DBG("Switch to Offline post uploading");

    std::shared_ptr<ClientSession> session = _sessions.begin()->second;

    RequestDetails details(session->getPublicUri().toString());
    std::string access_token;
    details.getParamByName("access_token", access_token);
    // const std::string wopiSrc = session->getPublicUri().getPath() + "?access_token=" + access_token;
    const std::string wopiSrc = session->getPublicUri().getPath();
    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    // The web server poll runs its callbacks before it reads new requests, so the entry is in
    // the map before the reloaded page asks for its files.
    if (const std::shared_ptr<TerminatingPoll> webServerPoll = COOLWSD::getWebServerPoll())
        webServerPoll->addCallback([wopiSrc, now]() { COOLWSD::Uri2WasmModeMap[wopiSrc] = now; });

    // End activity to allow for unloading.
    endActivity();

    // We are done with this instance. The user will reconnect; don't reuse.
    _docState.markToDestroy();

    session->sendTextFrame("reload");
}

void DocumentBroker::endSwitchingToOnline()
{
    LOG_DBG("Ending switching to Online mode");

    unblockUI();

    endActivity();
}

#endif // !MOBILEAPP && !WASMAPP

std::shared_ptr<DocumentBroker> findBrokerByMobileAppDocId(unsigned mobileAppDocId)
{
    std::lock_guard<std::mutex> lock(DocBrokersMutex);
    for (const auto& it : DocBrokers)
    {
        if (it.second && it.second->getMobileAppDocId() == mobileAppDocId)
            return it.second;
    }

    return nullptr;
}

void closeDetachedDocument(unsigned mobileAppDocId)
{
    auto broker = findBrokerByMobileAppDocId(mobileAppDocId);
    if (!broker || !broker->isDetached())
        return;

    LOG_INF("Closing detached document with appDocId [" << mobileAppDocId << ']');
    broker->setDetached(false);
    // The callback runs on the broker's own poll, so it holds the broker weakly and does
    // nothing once the broker is gone.
    broker->addCallback([weakBroker = std::weak_ptr<DocumentBroker>(broker)]
    {
        if (auto docBroker = weakBroker.lock())
            docBroker->closeDocument("closed");
    });
}

// not beautiful - but neither is editing mobile project files.
#if MOBILEAPP

#  include "Exceptions.cpp"
#endif

#if !MOBILEAPP
void DocumentBroker::handlePreviewIndex(const std::shared_ptr<StreamSocket>& socket,
                                        const std::string& id, const Poco::URI& uriPublic,
                                        std::unique_ptr<WOPIFileInfo> wopiFileInfo)
{
    ASSERT_CORRECT_THREAD();

    const auto now = std::chrono::steady_clock::now();

    // A live session opened for the same document and token answers again, with its tag.
    for (const auto& it : _previewSessions)
    {
        if (it.second->getState() != PreviewSession::State::Failed &&
            it.second->matches(uriPublic))
        {
            LOG_DBG("Preview index of [" << _docKey << "] answered by the live session ["
                                         << it.first << ']');
            it.second->requestIndex(socket, now);
            return;
        }
    }

    const std::chrono::seconds ttl = PreviewSession::TagTtl;
    const std::chrono::seconds timeout(
        ConfigUtil::getConfigValue<int>("remote_links.preview_timeout_secs", 60));

    std::string fileName;
    std::string lastModifiedTime;
    std::size_t fileSize = 0;
    if (wopiFileInfo)
    {
        fileName = wopiFileInfo->getFilename();
        lastModifiedTime = wopiFileInfo->getLastModifiedServerTimeString();
        fileSize = wopiFileInfo->getSize();
    }

    auto session = std::make_shared<PreviewSession>(PreviewSession::generateTag(), uriPublic,
                                                    std::move(fileName),
                                                    std::move(lastModifiedTime), fileSize, ttl,
                                                    timeout);
    LOG_INF("Preview session [" << session->getTag() << "] opens a view of [" << _docKey << ']');

    // The request waits in the session, so a failure to open the view answers it.
    session->requestIndex(socket, now);
    session->attach(*this, id, std::move(wopiFileInfo));
    if (session->getState() == PreviewSession::State::Failed)
        return;

    _previewSessions.emplace(session->getTag(), std::move(session));
}

void DocumentBroker::handlePreviewContent(const std::shared_ptr<StreamSocket>& socket,
                                          const std::string& tag, const std::string& guid)
{
    ASSERT_CORRECT_THREAD();

    const auto now = std::chrono::steady_clock::now();
    const auto it = _previewSessions.find(tag);
    if (it == _previewSessions.end() || it->second->isExpired(now) ||
        it->second->getState() == PreviewSession::State::Failed)
    {
        LOG_DBG("Preview content of [" << _docKey << "] asked with a tag no live session holds");
        HttpHelper::sendErrorAndShutdown(http::StatusCode::Gone, socket,
                                         "the preview tag is gone");
        return;
    }

    it->second->requestContent(socket, guid, now);
}

void DocumentBroker::sweepPreviewSessions(const std::chrono::steady_clock::time_point now)
{
    ASSERT_CORRECT_THREAD();

    for (auto it = _previewSessions.begin(); it != _previewSessions.end();)
    {
        it->second->checkTimers(now);

        const bool expired = it->second->isExpired(now);
        const bool done = it->second->getState() == PreviewSession::State::Failed &&
                          !it->second->hasPendingRequests();
        if (expired || done)
        {
            LOG_DBG("Preview session [" << it->first << "] of [" << _docKey << "] is "
                                        << (expired ? "expired" : "done") << ", dropped");
            it->second->close(*this, http::StatusCode::Gone);
            it = _previewSessions.erase(it);
            continue;
        }

        ++it;
    }
}

void DocumentBroker::abandonPreviewSessions()
{
    ASSERT_CORRECT_THREAD();

    for (const auto& it : _previewSessions)
        it.second->abandon(http::StatusCode::ServiceUnavailable);
    _previewSessions.clear();
}
#endif // !MOBILEAPP

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
