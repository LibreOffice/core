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

#include <config.h>

#include "WopiStorage.hpp"

#include <common/Anonymizer.hpp>
#include <common/CommandControl.hpp>
#include <common/Common.hpp>
#include <common/FileUtil.hpp>
#include <common/JailUtil.hpp>
#include <common/JsonUtil.hpp>
#include <common/Log.hpp>
#include <common/Thumbnail.hpp>
#include <common/TraceEvent.hpp>
#include <common/Unit.hpp>
#include <common/Uri.hpp>
#include <common/Util.hpp>
#include <net/HttpRequest.hpp>
#include <net/NetUtil.hpp>
#include <wopi/StorageConnectionManager.hpp>
#include <wsd/Auth.hpp>
#include <wsd/Exceptions.hpp>
#include <wsd/FilePlugin.hpp>
#include <wsd/HostUtil.hpp>
#include <wsd/ProofKey.hpp>

#include <Poco/Exception.h>
#include <Poco/File.h>
#include <Poco/Net/AcceptCertificateHandler.h>
#include <Poco/Net/Context.h>
#include <Poco/Net/DNS.h>
#include <Poco/Net/HTTPClientSession.h>
#include <Poco/Net/HTTPRequest.h>
#include <Poco/Net/HTTPResponse.h>
#include <Poco/Net/HTTPSClientSession.h>
#include <Poco/Net/KeyConsoleHandler.h>
#include <Poco/Net/NameValueCollection.h>
#include <Poco/Net/SSLManager.h>
#include <Poco/Path.h>
#include <Poco/StreamCopier.h>
#include <Poco/URI.h>

#include <fcntl.h>

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <memory>
#include <optional>
#include <string>

namespace
{

constexpr bool isTemplate(const std::string_view filename)
{
    constexpr std::string_view extensions[] = { ".stw",  ".ott",  ".dot",  ".dotx", ".dotm", ".otm",
                                                ".stc",  ".ots",  ".xltx", ".xltm", ".sti",  ".otp",
                                                ".potx", ".potm", ".std",  ".otg" };
    for (const std::string_view& extension : extensions)
    {
        if (filename.ends_with(extension))
            return true;
    }

    return false;
}

/// The message for the user in the body of a 428 (Precondition Required) refusal of an upload:
/// the value of "Message", with the key in any case. Empty when the body has none. At most 1024
/// bytes long, cut at the start of a UTF-8 sequence.
std::string getUploadRefusalMessage(const std::string& body)
{
    constexpr std::size_t MaxLength = 1024;

    std::string message;
    Poco::JSON::Object::Ptr object;
    if (!JsonUtil::parseJSON(body, object) ||
        !JsonUtil::findJSONValueIgnoreCase(object, "Message", message))
    {
        return std::string();
    }

    if (message.size() > MaxLength)
    {
        // Move the cut back to the first byte of the UTF-8 sequence it falls in.
        std::size_t length = MaxLength;
        while (length > 0 && (static_cast<unsigned char>(message[length]) & 0xC0) == 0x80)
        {
            --length;
        }

        message.resize(length);
    }

    return message;
}

/// A helper class to invoke the callback of an async
/// request when it exits its scope.
/// By default it invokes the callback with a failure state.
template <typename TCallback, typename TArg> class ScopedInvokeAsyncRequestCallback
{
public:
    ScopedInvokeAsyncRequestCallback(TCallback callback, TArg arg)
        : _callback(std::move(callback))
        , _arg(std::move(arg))
    {
    }

    ~ScopedInvokeAsyncRequestCallback()
    {
        if (_callback)
            _callback(_arg);
    }

    /// Set a new callback argument.
    void setArg(TArg arg) { _arg = std::move(arg); }

private:
    TCallback _callback;
    TArg _arg;
};

void anonymizeAvatarURL(Poco::JSON::Object::Ptr& userExtraInfo)
{
    auto avatarURL = userExtraInfo->getValue<std::string>("avatar");
    if (!avatarURL.empty())
    {
        const std::string avatar_path = "/avatar/";
        const std::size_t pos = avatarURL.find(avatar_path);
        if (pos == std::string::npos)
            return;

        const std::size_t startPos = pos + avatar_path.length();
        const std::size_t endPos = avatarURL.find("/", startPos);

        if (endPos != std::string::npos)
        {
            std::string avatarUserName = avatarURL.substr(startPos, endPos - startPos);
            avatarURL.replace(startPos, endPos - startPos, Anonymizer::anonymize(avatarUserName));
        }
        userExtraInfo->set("avatar", avatarURL);
    }
}

void anonymizeUserPrivateInfo(Poco::JSON::Object::Ptr& userPrivateInfo)
{
    auto keys = userPrivateInfo->getNames();
    for (const auto& key : keys)
    {
        auto value = userPrivateInfo->getValue<std::string>(key);
        if(!value.empty())
            userPrivateInfo->set(key, Anonymizer::anonymize(value));
    }
}

} // anonymous namespace

void WopiStorage::handleWOPIFileInfo(const WOPIFileInfo& wopiFileInfo, LockContext& lockCtx)
{
    // An installed file plugin may name the document differently from storage, e.g. without the
    // extension of an encrypted container. Everything but storage uses that name: the kit loads
    // the document by it, the user sees it, and its extension decides whether the document can
    // be edited. This runs for every user who opens the document, before any of that is decided.
    // The plugin is asked first, so that one that fails for a user who joins leaves the file
    // info of the open document as it was.
    const std::string& storageFilename = wopiFileInfo.getFilename();
    if (FilePlugin::isEnabled())
    {
        const std::optional<std::string> name = FilePlugin::documentName(storageFilename);
        if (!name)
            throw FilePluginException("WOPI::CheckFileInfo: the file plugin did not name [" +
                                      Anonymizer::anonymizeUrl(storageFilename) + ']');

        if (*name != storageFilename)
            setFileInfo(FileInfo(wopiFileInfo.getSize(), *name, wopiFileInfo.getOwnerId(),
                                 wopiFileInfo.getLastModifiedServerTimeString()));
        else
            setFileInfo(wopiFileInfo);
    }
    else
        setFileInfo(wopiFileInfo);

    _storageFilename = storageFilename;

    if (Anonymizer::enabled())
    {
        Anonymizer::mapAnonymized(Uri::getFilenameFromURL(wopiFileInfo.getFilename()),
                                  Uri::getFilenameFromURL(getUri().toString()));
    }

    if (wopiFileInfo.getSupportsLocks())
        lockCtx.initSupportsLocks();

    // If FileUrl is set, we use it for GetFile.
    _fileUrl = wopiFileInfo.getFileUrl();
}

std::vector<std::string> parseThumbnailSizes(const Poco::JSON::Array::Ptr& sizes)
{
    std::vector<std::string> result;
    if (!sizes)
        return result;

    for (std::size_t i = 0; i < sizes->size(); ++i)
    {
        const Poco::Dynamic::Var entry = JsonUtil::get(sizes, i);
        const std::string text = entry.isString() ? entry.extract<std::string>() : std::string();
        if (!Thumbnail::parseSize(text))
        {
            LOG_WRN("Ignoring the ThumbnailSizes entry ["
                    << text << "] of CheckFileInfo, which is not \"<W>x<H>\" with each side from "
                    << Thumbnail::MinSide << " to " << Thumbnail::MaxSide << " pixels");
            continue;
        }

        if (std::find(result.begin(), result.end(), text) != result.end())
            continue;

        if (result.size() >= Thumbnail::MaxCount)
        {
            LOG_WRN("Ignoring the ThumbnailSizes entry ["
                    << text << "] of CheckFileInfo and any after it, past the "
                    << Thumbnail::MaxCount << " sizes allowed");
            break;
        }

        result.push_back(text);
    }

    return result;
}

WopiStorage::WOPIFileInfo::WOPIFileInfo(const FileInfo& fileInfo, Poco::JSON::Object::Ptr& object,
                                        const Poco::URI& uriObject)
    : FileInfo(fileInfo)
    , _hideUserList("false")
{
    JsonUtil::findJSONValue(object, "UserId", _userId);
    JsonUtil::findJSONValue(object, "UserFriendlyName", _username);
    JsonUtil::findJSONValue(object, "TemplateSaveAs", _templateSaveAs);
    JsonUtil::findJSONValue(object, "TemplateSource", _templateSource);
    // A thumbnail is a readable picture of the document, and a file plugin keeps the document
    // encrypted in storage. So storage gets no thumbnails.
    if (FilePlugin::isEnabled())
    {
        if (object->has("ThumbnailSizes"))
            LOG_INF("Ignoring ThumbnailSizes, because documents pass through a file plugin");
    }
    else
        _thumbnailSizes = parseThumbnailSizes(object->getArray("ThumbnailSizes"));

    // UserFriendlyName is used as the Author when loading the document.
    // If it's missing, document loading fails. Since the UserFriendlyName
    // field is optional in WOPI specs, it's often left out by integrators.
    if (_username.empty())
    {
        _username = "UnknownUser"; // Default to something sensible yet friendly.
        if (!_userId.empty())
            _username += '_' + _userId;

        LOG_ERR("WOPI::CheckFileInfo does not specify a valid UserFriendlyName for the current "
                "user. Temporarily ["
                << _username << "] will be used until a valid name is specified.");
    }

    // An access token of a remote link that a storage puts in UserPrivateInfo.RemoteLinks is
    // private to its view, so it leaves the info that is stored and logged.
    if (auto userPrivateInfo = object->getObject("UserPrivateInfo"))
        userPrivateInfo->remove("RemoteLinks");

    std::ostringstream wopiResponse;

    // Anonymize key values.
    if (Anonymizer::enabled())
    {
        JsonUtil::findJSONValue(object, "ObfuscatedUserId", _obfuscatedUserId);
        if (!_obfuscatedUserId.empty())
        {
            Anonymizer::mapAnonymized(getOwnerId(), _obfuscatedUserId);
            Anonymizer::mapAnonymized(_userId, _obfuscatedUserId);
            Anonymizer::mapAnonymized(_username, _obfuscatedUserId);
        }

        // Set anonymized version of the above fields before logging.
        // Note: anonymization caches the result, so we don't need to store here.
        object->set("BaseFileName", Anonymizer::anonymizeUrl(getFilename()));

        // If obfuscatedUserId is provided, then don't log the originals and use it.
        if (_obfuscatedUserId.empty())
        {
            object->set("OwnerId", Anonymizer::anonymize(getOwnerId()));
            object->set("UserId", Anonymizer::anonymize(_userId));
            object->set("UserFriendlyName", Anonymizer::anonymize(_username));
        }

        if (auto userExtraInfo = object->getObject("UserExtraInfo"))
        {
            anonymizeAvatarURL(userExtraInfo);
        }

        if (auto userPrivateInfo = object->getObject("UserPrivateInfo"))
        {
            anonymizeUserPrivateInfo(userPrivateInfo);
        }
    }
    object->stringify(wopiResponse);

    LOG_DBG("WOPI::CheckFileInfo: " << wopiResponse.str());

    JsonUtil::findJSONValue(object, "UserExtraInfo", _userExtraInfo);
    JsonUtil::findJSONValue(object, "UserPrivateInfo", _userPrivateInfo);
    JsonUtil::findJSONValue(object, "ServerPrivateInfo", _serverPrivateInfo);
    if (auto settingsJSON = object->getObject("UserSettings"))
        JsonUtil::findJSONValue(settingsJSON, "uri", _userSettingsUri);

    JsonUtil::findJSONValue(object, "WatermarkText", _watermarkText);
    JsonUtil::findJSONValue(object, "UserCanWrite", _userCanWrite);
    JsonUtil::findJSONValue(object, "IsAnonymousUser", _isAnonymousUser);
    JsonUtil::findJSONValue(object, "PostMessageOrigin", _postMessageOrigin);
    JsonUtil::findJSONValue(object, "HidePrintOption", _hidePrintOption);
    JsonUtil::findJSONValue(object, "HideSaveOption", _hideSaveOption);
    JsonUtil::findJSONValue(object, "HideExportOption", _hideExportOption);
    JsonUtil::findJSONValue(object, "HideRepairOption", _hideRepairOption);
    JsonUtil::findJSONValue(object, "EnableOwnerTermination", _enableOwnerTermination);
    JsonUtil::findJSONValue(object, "DisablePrint", _disablePrint);
    JsonUtil::findJSONValue(object, "DisableExport", _disableExport);
    JsonUtil::findJSONValue(object, "DisableCopy", _disableCopy);
    JsonUtil::findJSONValue(object, "DisableInactiveMessages", _disableInactiveMessages);
    JsonUtil::findJSONValue(object, "DownloadAsPostMessage", _downloadAsPostMessage);
    JsonUtil::findJSONValue(object, "UserCanNotWriteRelative", _userCanNotWriteRelative);
    JsonUtil::findJSONValue(object, "EnableInsertRemoteImage", _enableInsertRemoteImage);
    JsonUtil::findJSONValue(object, "EnableInsertRemoteFile", _enableInsertRemoteFile);
    JsonUtil::findJSONValue(object, "DisableInsertLocalImage", _disableInsertLocalImage);
    JsonUtil::findJSONValue(object, "EnableRemoteLinkPicker", _enableRemoteLinkPicker);
    JsonUtil::findJSONValue(object, "EnableRemoteAIContent", _enableRemoteAIContent);
    JsonUtil::findJSONValue(object, "DisableAISettings", _disableAISettings);
    JsonUtil::findJSONValue(object, "EnableShare", _enableShare);
    JsonUtil::findJSONValue(object, "HideUserList", _hideUserList);
    JsonUtil::findJSONValue(object, "SupportsLocks", _supportsLocks);
    JsonUtil::findJSONValue(object, "SupportsRename", _supportsRename);
    JsonUtil::findJSONValue(object, "SupportsLinkAccess", _supportsLinkAccess);
    JsonUtil::findJSONValue(object, "UserCanRename", _userCanRename);
    JsonUtil::findJSONValue(object, "BreadcrumbDocName", _breadcrumbDocName);
    JsonUtil::findJSONValue(object, "FileUrl", _fileUrl);
    JsonUtil::findJSONValue(object, "UserCanOnlyComment", _userCanOnlyComment);
    JsonUtil::findJSONValue(object, "UserCanOnlyManageRedlines", _userCanOnlyManageRedlines);
    JsonUtil::findJSONValue(object, "UserCanChangeSecurityLabel", _userCanChangeSecurityLabel);
    JsonUtil::findJSONValue(object, "PresentationLeader", _presentationLeader);
    JsonUtil::findJSONValue(object, "HostName", _hostName);

    // check if user is admin on the integrator side
    bool isAdminUser = false;
    if (!JsonUtil::findJSONValue(object, "IsAdminUser", isAdminUser))
    {
        _isAdminUserError = "missing";

        // check deprecated is_admin inside UserExtraInfo
        if (_userExtraInfo.find("is_admin") != std::string::npos)
            _isAdminUserError = "deprecated";
    }
    else
    {
        _isAdminUser = isAdminUser;
    }

    // Update the scheme to https if ssl or ssl termination is on
    if (_postMessageOrigin.starts_with("http://") &&
        (ConfigUtil::isSslEnabled() || ConfigUtil::isSSLTermination()))
    {
        _postMessageOrigin.replace(0, 4, "https");
        LOG_DBG("Updating PostMessageOrigin scheme to HTTPS. Updated origin is now ["
                << _postMessageOrigin << ']');
    }

#if ENABLE_FEATURE_LOCK
    bool isUserLocked = false;
    JsonUtil::findJSONValue(object, "IsUserLocked", isUserLocked);

    if (ConfigUtil::getBool("feature_lock.locked_hosts[@allow]", false))
    {
        bool isReadOnly = false;
        isUserLocked = false;
        CommandControl::LockManager::setUnlockLink(uriObject.getHost());
        Poco::URI newUri(HostUtil::getNewLockedUri(uriObject));
        const std::string& host = newUri.getHost();

        if (CommandControl::LockManager::hostExist(host))
        {
            isReadOnly = CommandControl::LockManager::isHostReadOnly(host);
            isUserLocked = CommandControl::LockManager::isHostCommandDisabled(host);
        }
        else
        {
            LOG_INF("Could not find matching locked_host: " << host
                                                            << ",applying fallback settings");
            isReadOnly =
                ConfigUtil::getBool("feature_lock.locked_hosts.fallback[@read_only]", false);
            isUserLocked = ConfigUtil::getBool(
                "feature_lock.locked_hosts.fallback[@disabled_commands]", false);
        }

        if (isReadOnly)
        {
            isUserLocked = true;
            _userCanWrite = false;
            LOG_DBG("Feature lock is enabled and " << host
                                                   << " is in the list of read-only members. "
                                                      "Therefore, document is set to read-only.");
        }
        CommandControl::LockManager::setHostReadOnly(isReadOnly);
    }
    CommandControl::LockManager::setLockedUser(isUserLocked);
#else
    (void)uriObject;
#endif

    bool booleanFlag = false;
    JsonUtil::findJSONValue(object, "IsUserRestricted", booleanFlag);
    _isUserRestricted = booleanFlag;

#if ENABLE_DEBUG
    // Enable testing feature restriction
    JsonUtil::findJSONValue(object, "Test_RestrictedCommandList", _restrictedCommands);
#endif

    if (JsonUtil::findJSONValue(object, "DisableChangeTrackingRecord", booleanFlag))
        _disableChangeTrackingRecord =
            (booleanFlag ? WOPIFileInfo::TriState::True : WOPIFileInfo::TriState::False);
    if (JsonUtil::findJSONValue(object, "DisableChangeTrackingShow", booleanFlag))
        _disableChangeTrackingShow =
            (booleanFlag ? WOPIFileInfo::TriState::True : WOPIFileInfo::TriState::False);
    if (JsonUtil::findJSONValue(object, "HideChangeTrackingControls", booleanFlag))
        _hideChangeTrackingControls =
            (booleanFlag ? WOPIFileInfo::TriState::True : WOPIFileInfo::TriState::False);

    CONFIG_STATIC const std::string overrideWatermarks =
        ConfigUtil::getConfigValue<std::string>("watermark.text", "");
    if (!overrideWatermarks.empty())
        _watermarkText = overrideWatermarks;
    if (isTemplate(getFilename()))
        _disableExport = true;
}

void WopiStorage::setWopiHeader(http::Request& httpRequest, const std::string& suffix,
                                const std::string& value)
{
    httpRequest.set("X-COOL-WOPI-" + suffix, value);
    if (isLegacyServer())
        httpRequest.set("X-LOOL-WOPI-" + suffix, value);
}

http::Request WopiStorage::createLockRequest(const Poco::URI& uriObject, const Authorization& auth,
                                             LockContext& lockCtx, LockState lock,
                                             const Attributes& attribs)
{
    http::Request httpRequest = StorageConnectionManager::createHttpRequest(uriObject, auth);
    httpRequest.setVerb(http::Request::VERB_POST);

    httpRequest.set("X-WOPI-Override",
                    lock == StorageBase::LockState::LOCK ? "LOCK" : "UNLOCK");
    httpRequest.set("X-WOPI-Lock", lockCtx.lockToken());
    if (!attribs.getExtendedData().empty())
        setWopiHeader(httpRequest, "ExtendedData", attribs.getExtendedData());

    // IIS requires content-length for POST requests: see https://forums.iis.net/t/1119456.aspx
    httpRequest.setContentLength(0);

    return httpRequest;
}

namespace
{
/// Works out what a lock request's answer means. Shared by the synchronous and
/// asynchronous paths, which ask the same question of the same response.
StorageBase::LockUpdateResult
classifyLockResponse(const std::shared_ptr<const http::Response>& httpResponse,
                     StorageBase::LockState lock, std::string failureReason)
{
    using Status = StorageBase::LockUpdateResult::Status;

    const http::StatusCode statusCode = httpResponse->statusLine().statusCode();

    // No answer at all - timed out in flight, or the connection broke before a
    // status line arrived - says nothing about whether the host would grant the
    // lock, so it is worth asking again rather than taking the document away
    // from the user. An answer whose body we could not make sense of is still
    // an answer: the status is what we classify on, and we have it.
    const bool noAnswer =
        httpResponse->state() == http::Response::State::Timeout ||
        (httpResponse->state() == http::Response::State::Error &&
         http::StatusLine(statusCode).statusCategory() ==
             http::StatusLine::StatusCodeClass::Invalid);
    const bool unauthorized = !noAnswer && http::isUnauthorizedStatusCode(statusCode);
    const bool transient = !unauthorized && (noAnswer || http::isTransientStatusCode(statusCode));

    StorageBase::LockUpdateResult result(unauthorized ? Status::UNAUTHORIZED
                                                      : (transient ? Status::TRANSIENT
                                                                   : Status::FAILED),
                                         lock, std::move(failureReason));
    if (transient && !noAnswer)
        result.setRetryAfter(http::parseRetryAfter(httpResponse->get("Retry-After")));

    return result;
}
} // namespace

StorageBase::LockUpdateResult WopiStorage::updateLockState(const Authorization& auth,
                                                           LockContext& lockCtx,
                                                           StorageBase::LockState lock,
                                                           const Attributes& attribs,
                                                           std::chrono::seconds timeout,
                                                           SocketPoll* poller)
{
    if (!lockCtx.supportsLocks())
        return LockUpdateResult(LockUpdateResult::Status::UNSUPPORTED, lock);

    Poco::URI uriObject(getUri());
    auth.authorizeURI(uriObject);

    const std::string uriAnonym = getAnonymizedUri();

    const auto wopiLog = (lock == StorageBase::LockState::LOCK ? "WOPI::Lock" : "WOPI::Unlock");
    LOG_DBG(wopiLog << " requesting: " << uriAnonym);

    std::string failureReason("Internal error");
    try
    {
        std::shared_ptr<http::Session> httpSession =
            StorageConnectionManager::getWopiHttpSession(uriObject, timeout);

        http::Request httpRequest = createLockRequest(uriObject, auth, lockCtx, lock, attribs);

        // Wait on the caller's poll where we have one, so that its sockets keep
        // being served while we are blocked here. Otherwise the request gets a
        // private poll and everything else waits with us.
        const std::shared_ptr<const http::Response> httpResponse =
            poller ? httpSession->syncRequest(httpRequest, *poller)
                   : httpSession->syncRequest(httpRequest);
        const std::string& responseString = httpResponse->getBody();

        LOG_INF(wopiLog << " status: " << httpResponse->statusLine().statusCode()
                        << ", response: " << responseString);

        if (httpResponse->statusLine().statusCode() == http::StatusCode::OK)
        {
            lockCtx.setState(lock);
            return LockUpdateResult(LockUpdateResult::Status::OK, lock);
        }

        failureReason = httpResponse->get("X-WOPI-LockFailureReason", "");

        LOG_ERR("Un-successful " << wopiLog << " with HTTP status "
                                 << httpResponse->statusLine().statusCode()
                                 << ", response state " << httpResponse->state()
                                 << ", failure reason: [" << failureReason << "] and response: ["
                                 << responseString << ']');

        return classifyLockResponse(httpResponse, lock, std::move(failureReason));
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Cannot " << wopiLog << " uri [" << uriAnonym << "]. Error: " << exc.what());
        failureReason = std::string("Internal error: ") + exc.what();
    }

    return LockUpdateResult(LockUpdateResult::Status::FAILED, lock, std::move(failureReason));
}

void WopiStorage::updateLockStateAsync(const Authorization& auth, LockContext& lockCtx,
                                       LockState lock, const Attributes& attribs,
                                       const std::shared_ptr<SocketPoll>& socketPoll,
                                       const AsyncLockStateCallback& asyncLockStateCallback)
{
    auto profileZone = std::make_shared<ProfileZone>(
        std::string("WopiStorage::uploadLockStateAsync"),
        std::map<std::string, std::string>{ { "url", getUri().toString() } });

    // Always invoke the callback with the result of the async locking.
    ScopedInvokeAsyncRequestCallback<AsyncLockStateCallback, AsyncLockUpdate> scopedInvokeCallback(
        asyncLockStateCallback, AsyncLockUpdate(AsyncLockUpdate::State::Error,
                                                LockUpdateResult(LockUpdateResult::Status::FAILED,
                                                                 lock, "Internal error")));

    if (!lockCtx.supportsLocks())
    {
        scopedInvokeCallback.setArg(
            AsyncLockUpdate(AsyncLockUpdate::State::Complete,
                            LockUpdateResult(LockUpdateResult::Status::UNSUPPORTED, lock)));
        return;
    }

    if (_lockHttpSession)
    {
        LOG_WRN("Locking is already in progress.");
        return;
    }

    const auto startTime = std::chrono::steady_clock::now();

    Poco::URI uriObject(getUri());
    auth.authorizeURI(uriObject);

    const std::string uriAnonym = getAnonymizedUri();

    const auto wopiLog = (lock == StorageBase::LockState::LOCK ? "WOPI::Lock" : "WOPI::Unlock");
    LOG_DBG(wopiLog << " requesting: " << uriAnonym);

    _lockHttpSession = StorageConnectionManager::getWopiHttpSession(uriObject);

    http::Request httpRequest = createLockRequest(uriObject, auth, lockCtx, lock, attribs);

    http::Session::FinishedCallback finishedCallback =
        [this, startTime, lock, wopiLog, asyncLockStateCallback,
         profileZone =
             std::move(profileZone)](const std::shared_ptr<http::Session>& httpSession)
    {
        profileZone->end();

        // Retire.
        _lockHttpSession.reset();

        assert(httpSession && "Expected a valid http::Session");
        const std::shared_ptr<const http::Response> httpResponse = httpSession->response();

        _wopiSaveDuration = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - startTime);
        LOG_TRC(wopiLog << " finished async request in " << _wopiSaveDuration);

        // Handle the response.
        const std::string& responseString = httpResponse->getBody();

        LOG_INF(wopiLog << " status: " << httpResponse->statusLine().statusCode()
                        << ", response: " << responseString);

        if (httpResponse->statusLine().statusCode() == http::StatusCode::OK)
        {
            return asyncLockStateCallback(
                AsyncLockUpdate(AsyncLockUpdate::State::Complete,
                                LockUpdateResult(LockUpdateResult::Status::OK, lock)));
        }

        std::string failureReason = httpResponse->get("X-WOPI-LockFailureReason", "");

        LOG_ERR("Un-successful " << wopiLog << " with HTTP status "
                                 << httpResponse->statusLine().statusCode()
                                 << ", response state " << httpResponse->state()
                                 << ", failure reason: [" << failureReason << "] and response: ["
                                 << responseString << ']');

        return asyncLockStateCallback(AsyncLockUpdate(
            AsyncLockUpdate::State::Error,
            classifyLockResponse(httpResponse, lock, std::move(failureReason))));
    };

    _lockHttpSession->setFinishedHandler(std::move(finishedCallback));

    LOG_DBG("Async " << wopiLog << " request: " << httpRequest.header());

    // Notify client via callback that the request is in progress...
    scopedInvokeCallback.setArg(AsyncLockUpdate(
        AsyncLockUpdate::State::Running, LockUpdateResult(LockUpdateResult::Status::OK, lock)));

    // Make the request.
    _lockHttpSession->asyncRequest(httpRequest, socketPoll);
}

/// uri format: http://server/<...>/wopi*/files/<id>/content
std::string WopiStorage::downloadStorageFileToLocal(const Authorization& auth,
                                                    LockContext& /*lockCtx*/,
                                                    const std::string& templateUri,
                                                    AdditionalFilePaths& /*additionalFileLocalPaths*/)
{
    ProfileZone profileZone("WopiStorage::downloadStorageFileToLocal", { { "url", _fileUrl } });

    if (!templateUri.empty())
    {
        // Download the template file and load it normally.
        // The document will get saved once loading in Core is complete.
        const std::string templateUriAnonym = Anonymizer::anonymizeUrl(templateUri);
        try
        {
            LOG_INF("WOPI::GetFile template source: " << templateUriAnonym);
            return downloadDocument(Poco::URI(templateUri), templateUriAnonym, auth,
                                    HTTP_REDIRECTION_LIMIT);
        }
        catch (const std::exception& ex)
        {
            LOG_ERR("Could not download template from [" << templateUriAnonym << "]. Error: "
                    << ex.what());
            throw; // Bubble-up the exception.
        }
    }

    // First try the FileUrl, if provided.
    if (!_fileUrl.empty())
    {
        const std::string fileUrlAnonym = Anonymizer::anonymizeUrl(_fileUrl);
        try
        {
            LOG_INF("WOPI::GetFile using FileUrl: " << fileUrlAnonym);
            return downloadDocument(Poco::URI(_fileUrl), fileUrlAnonym, auth,
                                    HTTP_REDIRECTION_LIMIT);
        }
        catch (const StorageSpaceLowException&)
        {
            throw; // Bubble-up the exception.
        }
        catch (const FilePluginException&)
        {
            throw; // Downloaded, but the file plugin refused it; another URL won't change that.
        }
        catch (const AccessDeniedException&)
        {
            throw; // Downloaded, but the user may not have it; another URL won't change that.
        }
        catch (const std::exception& ex)
        {
            LOG_ERR("Could not download document from WOPI FileUrl [" << fileUrlAnonym <<
                        "]. Will use default URL. Error: "
                    << ex.what());
        }
    }

    // Try the default URL, we either don't have FileUrl, or it failed.
    // WOPI URI to download files ends in '/contents'.
    // Add it here to get the payload instead of file info.
    Poco::URI uriObject(getUri());
    uriObject.setPath(uriObject.getPath() + "/contents");
    auth.authorizeURI(uriObject);

    const std::string uriAnonym = getAnonymizedUri("/contents");

    try
    {
        LOG_INF("WOPI::GetFile using default URI: " << uriAnonym);
        return downloadDocument(uriObject, uriAnonym, auth, HTTP_REDIRECTION_LIMIT);
    }
    catch (const std::exception& ex)
    {
        LOG_ERR("Cannot download document from WOPI storage uri [" << uriAnonym << "]. Error: "
                << ex.what());
        throw; // Bubble-up the exception.
    }
}

std::string WopiStorage::downloadDocument(const Poco::URI& uriObject, const std::string& uriAnonym,
                                          const Authorization& auth, unsigned redirectLimit)
{
    const auto startTime = std::chrono::steady_clock::now();
    std::shared_ptr<http::Session> httpSession =
        StorageConnectionManager::getWopiHttpSession(uriObject);

    const http::Request httpRequest = StorageConnectionManager::createHttpRequest(uriObject, auth);

    setRootFilePath(Poco::Path(getLocalRootPath(), getFileInfo().getFilename()).toString());
    setRootFilePathAnonym(Anonymizer::anonymizeUrl(getRootFilePath()));

    // Make sure the path is valid.
    const Poco::Path downloadPath = Poco::Path(getRootFilePath()).parent();
    Poco::File(downloadPath).createDirectories();

    // Check for available space.
    if (!FileUtil::checkDiskSpace(downloadPath.toString()))
    {
        throw StorageSpaceLowException("Low disk space for " + getRootFilePathAnonym());
    }

    LOG_TRC("Downloading from [" << uriAnonym << "] to [" << getRootFilePath()
                                 << "]: " << httpRequest.header());

    std::string wopiCert;
    std::string subjectHash;
    http::Session::FinishedCallback finishedCallback =
        [&wopiCert, &subjectHash](const std::shared_ptr<http::Session>& session)
    {
        wopiCert = session->getSslCert(subjectHash);
    };
    httpSession->setFinishedHandler(std::move(finishedCallback));

    const int64_t maxFileSize = StorageConnectionManager::getMaxFileSize();
    const std::shared_ptr<const http::Response> httpResponse =
        httpSession->syncDownload(httpRequest, getRootFilePath(), maxFileSize);

    const std::chrono::milliseconds diff = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - startTime);

    const http::StatusCode statusCode = httpResponse->statusLine().statusCode();
    if (statusCode == http::StatusCode::OK)
    {
        // Log the response header.
        LOG_TRC("WOPI::GetFile response header for URI [" << uriAnonym << "]:\n"
                                                          << httpResponse->header());

        if (httpResponse->bodySizeLimitExceeded())
        {
            throw StorageConnectionException("WOPI::GetFile [" + uriAnonym +
                                             "] failed: larger than " +
                                             std::to_string(maxFileSize) + " bytes");
        }
    }
    else if (http::isRedirectStatusCode(statusCode))
    {
        if (redirectLimit)
        {
            const std::string location = httpResponse->get("Location");
            LOG_TRC("WOPI::GetFile redirect to URI [" << Anonymizer::anonymizeUrl(location) << ']');

            Poco::URI redirectUriObject(location);
            // A redirect to another origin is fetched without the token.
            const bool sameOrigin = redirectUriObject.getScheme() == uriObject.getScheme() &&
                                    redirectUriObject.getHost() == uriObject.getHost() &&
                                    redirectUriObject.getPort() == uriObject.getPort();
            const Authorization redirectAuth =
                sameOrigin ? auth : Authorization(Authorization::Type::None, std::string(), false);
            return downloadDocument(redirectUriObject, uriAnonym, redirectAuth, redirectLimit - 1);
        }
        else
        {
            throw StorageConnectionException("WOPI::GetFile [" + uriAnonym +
                                             "] failed: redirected too many times");
        }
    }
    else
    {
        const std::string& responseString = httpResponse->getBody();
        LOG_ERR("WOPI::GetFile [" << uriAnonym << "] failed with Status Code: "
                                  << httpResponse->statusLine().statusCode());
        throw StorageConnectionException("WOPI::GetFile [" + uriAnonym +
                                         "] failed: " + responseString);
    }

    // Successful
    const FileUtil::Stat fileStat(getRootFilePath());
    const std::size_t filesize = (fileStat.good() ? fileStat.size() : 0);
    LOG_INF("WOPI::GetFile downloaded " << filesize << " bytes from [" << uriAnonym << "] -> "
                                        << getRootFilePathAnonym() << " in " << diff);

    return finishDownload(uriAnonym, auth, wopiCert, subjectHash);
}

std::string WopiStorage::getPluginDirectory()
{
    if (!_pluginDir)
    {
        // Where coolwsd keeps the files that come in, outside the jails.
        const std::string root = COOLWSD::ChildRoot + JailUtil::CHILDROOT_TMP_INCOMING_PATH;
        const std::string dir = FileUtil::createRandomTmpDir(root);
        if (dir == root)
        {
            LOG_ERR("No directory outside the jail for the file plugin");
            return std::string();
        }

        _pluginDir = std::make_shared<FileUtil::OwnedFile>(dir, /*recursive=*/true);
    }

    return _pluginDir->_file;
}

std::unique_ptr<FilePlugin::Question>
WopiStorage::askCanJoin(const Authorization& auth, const std::shared_ptr<SocketPoll>& poll,
                        std::function<void(FilePlugin::Access)> onAnswer) const
{
    const std::string original = getOriginalFilePath();
    if (original.empty())
        return nullptr;

    return FilePlugin::checkAccess(auth, original, poll, std::move(onAnswer));
}

std::unique_ptr<FilePlugin::Question>
WopiStorage::tellLabelChanged(const Authorization& auth,
                              const FilePlugin::SecurityLabelChange& change,
                              const std::shared_ptr<SocketPoll>& poll,
                              std::function<void(FilePlugin::Access)> onAnswer) const
{
    return FilePlugin::labelChanged(auth, _storageFilename, change, poll, std::move(onAnswer));
}

bool WopiStorage::keepOriginal(const std::string& path)
{
    if (getPluginDirectory().empty())
    {
        LOG_ERR("No directory to keep the document as storage has it for the file plugin");
        return false;
    }

    const std::string original = getOriginalFilePath();
    if (::rename(path.c_str(), original.c_str()) == 0)
        return true;

    // The jail can be on another file system. A copy that fails midway leaves the older original.
    if (FileUtil::copyAtomic(path, original, /*preserveTimestamps=*/false))
    {
        FileUtil::removeFile(path);
        return true;
    }

    LOG_SYS("Cannot keep the document as storage has it for the file plugin");
    return false;
}

std::string WopiStorage::finishDownload(const std::string& uriAnonym, const Authorization& auth,
                                        const std::string& wopiCert,
                                        const std::string& subjectHash)
{
    // An installed file plugin gets the document before the kit does.
    if (FilePlugin::isEnabled())
    {
        const std::string passedPath = getRootFilePath() + ".plugin";
        const FilePlugin::Access passed =
            FilePlugin::openFile(auth, getRootFilePath(), passedPath);
        if (passed != FilePlugin::Access::Allowed)
        {
            FileUtil::removeFile(passedPath);
            if (passed == FilePlugin::Access::Refused)
                throw AccessDeniedException("The file plugin refused the user");
            throw FilePluginException("WOPI::GetFile [" + uriAnonym +
                                      "]: the file plugin did not pass the document");
        }

        // The document as storage has it stays for the plugin, which gets it on the way out.
        if (!keepOriginal(getRootFilePath()))
        {
            FileUtil::removeFile(passedPath);
            throw FilePluginException("WOPI::GetFile [" + uriAnonym +
                                      "]: cannot keep the document as storage has it");
        }

        if (::rename(passedPath.c_str(), getRootFilePath().c_str()) != 0)
        {
            LOG_SYS("Cannot put the document the file plugin passed in place of ["
                    << getRootFilePathAnonym() << ']');
            FileUtil::removeFile(passedPath);
            throw FilePluginException("WOPI::GetFile [" + uriAnonym +
                                      "]: cannot use the document the file plugin passed");
        }
    }

    if (!wopiCert.empty() && !subjectHash.empty())
    {
        // Put the wopi server cert, which has been designated valid by 'online',
        // into the "certs" dir so 'core' will designate it valid too.
        std::string wopiCertDestDir = getRootFilePath() + ".certs";
        if (::mkdir(wopiCertDestDir.c_str(), S_IRWXU) < 0)
            LOG_SYS("Failed to create certificate authority directory [" << wopiCertDestDir << ']');
        else
        {
            // save as "subjectHash".0 to be a suitable entry for caPath
            std::string wopiCertDest = Poco::Path(wopiCertDestDir, subjectHash + ".0").toString();
            std::ofstream outfile;
            outfile.open(wopiCertDest);
            if (!outfile.is_open())
            {
                const std::string wopiCertDestAnonym = Anonymizer::anonymizeUrl(wopiCertDest);
                LOG_ERR("Cannot open file [" << wopiCertDestAnonym << "] to save wopi cert.");
            }
            else
            {
                outfile.write(wopiCert.data(), wopiCert.size());
                outfile.close();
            }
        }
    }

    setDownloaded(true);

    // Now return the jailed path.
    if (COOLWSD::NoCapsForKit)
        return getRootFilePath();
    else
        return Poco::Path(getJailPath(), getFileInfo().getFilename()).toString();
}

int WopiStorage::openFileToUpload(const std::string& saveAsPath, bool isSaveAs,
                                  const std::string& thumbnailSize) const
{
    if (!isSaveAs)
        return openFileUploading(thumbnailSize);

    const std::string path =
        thumbnailSize.empty() ? saveAsPath : Thumbnail::filePath(saveAsPath, thumbnailSize);
    return openLocalFileInJail(path);
}

namespace
{
/// Reports an upload that the file plugin kept from being made, so storage was not written.
void reportFilePluginFailure(const StorageBase::AsyncUploadCallback& asyncUploadCallback)
{
    StorageBase::UploadResult res(StorageBase::UploadResult::Result::FAILED,
                                  "File plugin failed.");
    res.setDefiniteFailure(true);
    asyncUploadCallback(
        StorageBase::AsyncUpload(StorageBase::AsyncUpload::State::Error, std::move(res)));
}

/// Writes what is left to read of file to path, a new file.
bool writeToFile(http::InputFile& file, const std::string& path)
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    char buffer[64 * 1024];
    int64_t length;
    while ((length = file.read(buffer, sizeof(buffer))) > 0)
        out.write(buffer, length);
    out.close();
    return length == 0 && out;
}
} // namespace

std::size_t WopiStorage::uploadLocalFileToStorageAsync(
    const Authorization& auth, LockContext& lockCtx, const std::string& saveAsPath,
    const std::string& saveAsFilename, const bool isRename, const Attributes& attribs,
    const std::shared_ptr<SocketPoll>& socketPoll, const AsyncUploadCallback& asyncUploadCallback)
{
    auto profileZone =
        std::make_shared<ProfileZone>(std::string("WopiStorage::uploadLocalFileToStorageAsync"),
                                      std::map<std::string, std::string>{ { "url", _fileUrl } });

    // TODO: Check if this URI has write permission (canWrite = true)

    //TODO: replace with state machine.
    if (_uploadHttpSession || _uploadQuestion)
    {
        LOG_INF("Upload is already in progress");
        asyncUploadCallback(
            AsyncUpload(AsyncUpload::State::Running,
                        UploadResult(UploadResult::Result::OK, "Already in progress.")));
        return 0;
    }

    const bool isSaveAs = !saveAsPath.empty() && !saveAsFilename.empty();
    const std::string filePath(isSaveAs ? saveAsPath : getRootFilePathUploading());
    std::string filePathAnonym = Anonymizer::anonymizeUrl(filePath);

    const auto file =
        std::make_shared<http::InputFile>(openFileToUpload(saveAsPath, isSaveAs, std::string()));
    if (file->size() < 0)
    {
        LOG_ERR("Cannot access file [" << filePathAnonym << "] to upload to wopi storage.");
        asyncUploadCallback(
            AsyncUpload(AsyncUpload::State::Error,
                UploadResult(UploadResult::Result::FAILED, "File not found.")));
        return 0;
    }

    if (FilePlugin::isEnabled())
        return uploadThroughFilePlugin(auth, lockCtx, filePath, file, saveAsFilename, isSaveAs,
                                       isRename, attribs, socketPoll, asyncUploadCallback,
                                       std::move(profileZone));

    return sendUpload(auth, lockCtx, filePath, file, std::string(), saveAsFilename, isSaveAs,
                      isRename, attribs, socketPoll, asyncUploadCallback, std::move(profileZone));
}

std::size_t WopiStorage::uploadThroughFilePlugin(
    const Authorization& auth, LockContext& lockCtx, const std::string& filePath,
    const std::shared_ptr<http::InputFile>& file, const std::string& saveAsFilename,
    const bool isSaveAs, const bool isRename, const Attributes& attribs,
    const std::shared_ptr<SocketPoll>& socketPoll, const AsyncUploadCallback& asyncUploadCallback,
    std::shared_ptr<ProfileZone> profileZone)
{
    const std::string filePathAnonym = Anonymizer::anonymizeUrl(filePath);

    // Every upload sends the file, a rename included, so each one passes through the plugin. The
    // plugin runs as a part of the upload, which counts as running meanwhile, so that another
    // upload, or the unloading of the document, waits for it. It reads a copy of the file that
    // was opened in the jail, under the same name, and writes a file of its own, both in its
    // directory, outside the jail. So a save that comes meanwhile cannot change what it reads,
    // and a run that was stopped but did not end yet cannot write over the output of the next one.
    const std::string pluginDir = getPluginDirectory();
    if (pluginDir.empty())
    {
        LOG_ERR("No directory outside the jail to pass [" << filePathAnonym
                                                          << "] through the file plugin");
        reportFilePluginFailure(asyncUploadCallback);
        return 0;
    }

    const std::string uploadPath = pluginDir + "/upload." + Util::rng::getFilename(8);
    const std::string snapshotDir = uploadPath + ".source";
    const std::string sourcePath = snapshotDir + '/' + Poco::Path(filePath).getFileName();
    auto snapshot = std::make_shared<FileUtil::OwnedFile>(snapshotDir, /*recursive=*/true);
    if (FileUtil::makeDirectory(snapshotDir) != 0 || !writeToFile(*file, sourcePath))
    {
        LOG_ERR("Cannot take a snapshot of [" << filePathAnonym << "] for the file plugin");
        reportFilePluginFailure(asyncUploadCallback);
        return 0;
    }

    const std::string storageName = (isSaveAs || isRename) ? saveAsFilename : _storageFilename;
    LockContext* const lockContext = &lockCtx;
    asyncUploadCallback(
        AsyncUpload(AsyncUpload::State::Running, UploadResult(UploadResult::Result::OK)));
    const std::string originalPath = getOriginalFilePath();
    _uploadQuestion = FilePlugin::saveFile(
        auth, sourcePath, uploadPath,
        FileUtil::Stat(originalPath).exists() ? originalPath : std::string(), storageName,
        socketPoll,
        [this, auth, lockContext, filePath, filePathAnonym, snapshot = std::move(snapshot),
         uploadPath, saveAsFilename, isSaveAs,
         isRename, attribs, socketPoll, asyncUploadCallback, storageName,
         profileZone = std::move(profileZone)](FilePlugin::Access access) mutable
        {
            _uploadQuestion.reset();
            snapshot.reset();
            if (access == FilePlugin::Access::Allowed)
            {
                // The plugin's output is outside the jail, so a plain open is enough.
                const auto output = std::make_shared<http::InputFile>(
                    ::open(uploadPath.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW));
                if (output->size() >= 0)
                {
                    sendUpload(auth, *lockContext, filePath, output, uploadPath, saveAsFilename,
                               isSaveAs, isRename, attribs, socketPoll, asyncUploadCallback,
                               std::move(profileZone));
                    return;
                }

                LOG_ERR("The file plugin wrote no file to upload for [" << filePathAnonym
                                                                        << ']');
                access = FilePlugin::Access::Failed;
            }

            // We never made the request, so storage cannot have been written.
            FileUtil::removeFile(uploadPath);
            if (access == FilePlugin::Access::Refused)
            {
                LOG_WRN("The file plugin refused to upload ["
                        << Anonymizer::anonymizeUrl(storageName) << "] for this user");
                UploadResult res(UploadResult::Result::FILE_PLUGIN_REFUSED);
                res.setDefiniteFailure(true);
                asyncUploadCallback(AsyncUpload(AsyncUpload::State::Complete, std::move(res)));
                return;
            }

            reportFilePluginFailure(asyncUploadCallback);
        });

    return file->size();
}

std::size_t WopiStorage::sendUpload(const Authorization& auth, LockContext& lockCtx,
                                    const std::string& filePath,
                                    const std::shared_ptr<http::InputFile>& file,
                                    const std::string& pluginOutput,
                                    const std::string& saveAsFilename, const bool isSaveAs,
                                    const bool isRename, const Attributes& attribs,
                                    const std::shared_ptr<SocketPoll>& socketPoll,
                                    const AsyncUploadCallback& asyncUploadCallback,
                                    std::shared_ptr<ProfileZone> profileZone)
{
    std::string filePathAnonym = Anonymizer::anonymizeUrl(filePath);

    // What the file plugin passed exists only for this upload.
    const auto removePluginOutput = [pluginOutput]()
    {
        if (!pluginOutput.empty())
            FileUtil::removeFile(pluginOutput);
    };

    const std::size_t size = file->size();

    Poco::URI uriObject(getUri());
    uriObject.setPath(isSaveAs || isRename ? uriObject.getPath()
                                           : uriObject.getPath() + "/contents");
    auth.authorizeURI(uriObject);

    std::string uriAnonym = Anonymizer::anonymizeUrl(uriObject.toString());

    const std::string wopiLog(isSaveAs ? "WOPI::PutRelativeFile"
                                       : (isRename ? "WOPI::RenameFile" : "WOPI::PutFile"));
    LOG_INF(wopiLog << " uploading " << size << " bytes from [" << filePathAnonym
                    << "] to URI via WOPI [" << uriAnonym << ']');

    const auto startTime = std::chrono::steady_clock::now();
    try
    {
        assert(!_uploadHttpSession && "Unexpected to have an upload http::session");
        _uploadHttpSession = StorageConnectionManager::getWopiHttpSession(uriObject);

        http::Request httpRequest = StorageConnectionManager::createHttpRequest(uriObject, auth);
        httpRequest.setVerb(http::Request::VERB_POST);

        // must include this header except for SaveAs
        if (!isSaveAs && lockCtx.supportsLocks())
            httpRequest.set("X-WOPI-Lock", lockCtx.lockToken());

        if (!isSaveAs && !isRename)
        {
            // normal save
            httpRequest.set("X-WOPI-Override", "PUT");
            setWopiHeader(httpRequest, "IsModifiedByUser",
                          attribs.isUserModified() ? "true" : "false");
            setWopiHeader(httpRequest, "IsAutosave", attribs.isAutosave() ? "true" : "false");
            setWopiHeader(httpRequest, "IsExitSave", attribs.isExitSave() ? "true" : "false");

            if (attribs.isExitSave())
            {
                // Don't maintain the socket if we are exiting.
                httpRequest.setConnectionToken(http::Header::ConnectionToken::Close);
            }
            if (!attribs.getExtendedData().empty())
                setWopiHeader(httpRequest, "ExtendedData", attribs.getExtendedData());

            if (!attribs.isForced() && isLastModifiedTimeSafe())
            {
                // Request WOPI host to not overwrite if timestamps mismatch
                setWopiHeader(httpRequest, "Timestamp", getLastModifiedTime());
            }
        }
        else
        {
            // the suggested target has to be in UTF-7; default to extension
            // only when the conversion fails
            std::string suggestedTarget = '.' + Poco::Path(saveAsFilename).getExtension();
            suggestedTarget = _utf7Converter.convert(saveAsFilename);
            LOG_TRC(wopiLog << " converted [" << saveAsFilename << "] to UTF-7 as ["
                            << suggestedTarget << ']');

            if (isRename)
            {
                // rename file
                httpRequest.set("X-WOPI-Override", "RENAME_FILE");
                httpRequest.set("X-WOPI-RequestedName", std::move(suggestedTarget));
            }
            else
            {
                // save as
                httpRequest.set("X-WOPI-Override", "PUT_RELATIVE");
                httpRequest.set("X-WOPI-Size", std::to_string(size));
                LOG_TRC("Save as: suggested target is '" << suggestedTarget << "'.");
                httpRequest.set("X-WOPI-SuggestedTarget", std::move(suggestedTarget));
            }
        }

        // The thumbnails the kit wrote next to the file go with it. A rename sends none.
        const std::vector<std::string> thumbnailSizes =
            isRename || !pluginOutput.empty() ? std::vector<std::string>()
                                              : Thumbnail::listSizes(filePath);

        bool bodySet = false;
        if (!thumbnailSizes.empty())
        {
            // The document is the first part, so a host can read it before the thumbnails.
            http::MultipartFormDataSource multipart;
            if (multipart.addFilePart("file", file, "application/octet-stream",
                                      isSaveAs ? saveAsFilename : getFileInfo().getFilename()))
            {
                for (const std::string& thumbnailSize : thumbnailSizes)
                {
                    if (!multipart.addFilePart(
                            "thumbnail-" + thumbnailSize,
                            std::make_shared<http::InputFile>(
                                openFileToUpload(filePath, isSaveAs, thumbnailSize)),
                            "image/png", "thumbnail-" + thumbnailSize + ".png"))
                    {
                        LOG_WRN(wopiLog << " cannot read the thumbnail ["
                                        << Anonymizer::anonymizeUrl(
                                               Thumbnail::filePath(filePath, thumbnailSize))
                                        << "] to send it");
                    }
                }
            }

            // The header says there are thumbnail parts, so it goes out only with them.
            if (multipart.partCount() > 1)
            {
                setWopiHeader(httpRequest, "HasThumbnails", "true");
                multipart.applyTo(httpRequest);
                bodySet = true;
                LOG_DBG(wopiLog << " sends " << multipart.partCount() - 1
                                << " thumbnails with the file, " << multipart.size()
                                << " bytes in all");
            }
        }

        if (!bodySet)
        {
            httpRequest.setContentType("application/octet-stream");
            httpRequest.setContentLength(size);

            httpRequest.setBodyFile(file);
        }

        http::Session::FinishedCallback finishedCallback =
            [this, startTime, wopiLog,
             filePathAnonym = std::move(filePathAnonym),
             uriAnonym = std::move(uriAnonym),
             size, isSaveAs, isRename, asyncUploadCallback, removePluginOutput, pluginOutput,
             profileZone = std::move(profileZone)](
                const std::shared_ptr<http::Session>& httpSession)
        {
            profileZone->end();

            // Retire.
            _uploadHttpSession.reset();

            assert(httpSession && "Expected a valid http::Session");
            const std::shared_ptr<const http::Response> httpResponse = httpSession->response();

            _wopiSaveDuration = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - startTime);
            LOG_TRC(wopiLog << " finished async uploading in " << _wopiSaveDuration);

            WopiUploadDetails details = { filePathAnonym,
                                          uriAnonym,
                                          httpResponse->statusLine().reasonPhrase(),
                                          size,
                                          httpResponse->statusLine().statusCode(),
                                          isSaveAs,
                                          isRename,
                                          httpResponse->header().has("X-WOPI-Lock"),
                                          http::parseRetryAfter(
                                              httpResponse->get("Retry-After")) };

            // Handle the response.
            StorageBase::UploadResult res =
                handleUploadToStorageResponse(details, httpResponse->getBody());

            // Storage got what the file plugin passed, not the document as the kit saved it.
            if (!pluginOutput.empty() && !isSaveAs && !isRename &&
                res.getResult() == UploadResult::Result::FAILED && !res.isDefiniteFailure())
            {
                res.setFilePluginOutputHash(FileUtil::sha256Base64(pluginOutput));
            }

            // coolwsd had only the size of the document when the upload started.
            if (!pluginOutput.empty())
                res.setFilePluginOutputSize(size);

            // Storage now has what the plugin made of the document, which the plugin gets on the
            // way out next time. A Save As is another file.
            if (!pluginOutput.empty() && !isSaveAs &&
                res.getResult() == UploadResult::Result::OK && !keepOriginal(pluginOutput))
            {
                LOG_ERR("Cannot keep what the file plugin made for storage of ["
                        << filePathAnonym << "], so the next upload gets an older original");
            }

            removePluginOutput();

            // Fire the callback to our client (DocBroker, typically).
            asyncUploadCallback(AsyncUpload(AsyncUpload::State::Complete, std::move(res)));
        };

        _uploadHttpSession->setFinishedHandler(std::move(finishedCallback));

        LOG_DBG(wopiLog << " async upload request: " << httpRequest.header());

        _uploadHttpSession->setConnectFailHandler(
            [this, asyncUploadCallback, removePluginOutput,
             uri=uriObject.toString()](const std::shared_ptr<http::Session>& httpSession)
            {
                const std::string reason = httpSession->getConnectFailureReason();
                LOG_DBG("Cannot connect to [" << uri << "] for uploading to wopi storage: "
                        << reason);
                // Retire.
                _uploadHttpSession.reset();
                removePluginOutput();
                // We never connected, so storage cannot have been written.
                UploadResult res(UploadResult::Result::FAILED, "Connection failed: " + reason);
                res.setDefiniteFailure(true);
                asyncUploadCallback(AsyncUpload(AsyncUpload::State::Error, std::move(res)));
            });

        // Notify client via callback that the request is in progress...
        asyncUploadCallback(
            AsyncUpload(AsyncUpload::State::Running, UploadResult(UploadResult::Result::OK)));

        // Make the request.
        _uploadHttpSession->asyncRequest(httpRequest, socketPoll);

        return size;
    }
    catch (const Poco::Exception& ex)
    {
        LOG_ERR(wopiLog << " cannot upload file to WOPI storage uri [" << uriAnonym
                        << "]. Error: " << ex.displayText()
                        << (ex.nested() ? " (" + ex.nested()->displayText() + ')' : ""));
        _uploadHttpSession.reset();
    }
    catch (const std::exception& ex)
    {
        LOG_ERR(wopiLog << " cannot upload file to WOPI storage uri [" << uriAnonym << "]. Error: "
                        << ex.what());
        _uploadHttpSession.reset();
    }

    removePluginOutput();

    // We never made the request, so storage cannot have been written.
    UploadResult res(UploadResult::Result::FAILED, "Internal error.");
    res.setDefiniteFailure(true);
    asyncUploadCallback(AsyncUpload(AsyncUpload::State::Error, std::move(res)));

    return 0;
}

StorageBase::UploadResult
WopiStorage::handleUploadToStorageResponse(const WopiUploadDetails& details,
                                           std::string responseString)
{
    // Assume we failed, unless we have confirmation of success.
    StorageBase::UploadResult result(UploadResult::Result::FAILED, responseString);

    // An Invalid status category means we never got a response: the request
    // timed out or the connection was dropped, and the host may or may not have
    // written the file. A transient status is the host asking us to come back
    // later, which says just as little: it may have written the file and failed
    // afterwards, or never got that far. Only a settled answer that isn't
    // success tells us the file was not written.
    const bool answered = http::StatusLine(details.httpResponseCode).statusCategory() !=
                          http::StatusLine::StatusCodeClass::Invalid;
    result.setDefiniteFailure(answered && !http::isTransientStatusCode(details.httpResponseCode));
    result.setHttpStatus(answered ? static_cast<int>(details.httpResponseCode) : 0);
    result.setRetryAfter(details.retryAfter);
    try
    {
        // Save a copy of the response because we might need to anonymize.
        const std::string origResponseString = responseString;

        const std::string wopiLog(details.isSaveAs
                                      ? "WOPI::PutRelativeFile"
                                      : (details.isRename ? "WOPI::RenameFile" : "WOPI::PutFile"));

        if (Log::isEnabled(Log::Level::INF))
        {
            if (Anonymizer::enabled())
            {
                Poco::JSON::Object::Ptr object;
                if (JsonUtil::parseJSON(responseString, object))
                {
                    // Anonymize the filename
                    std::string url;
                    std::string filename;
                    if (JsonUtil::findJSONValue(object, "Url", url) &&
                        JsonUtil::findJSONValue(object, "Name", filename))
                    {
                        // Get the FileId form the URL, which we use as the anonymized filename.
                        const std::string decodedUrl = Uri::decode(url);
                        const std::string obfuscatedFileId = Uri::getFilenameFromURL(decodedUrl);
                        Anonymizer::mapAnonymized(
                            obfuscatedFileId,
                            obfuscatedFileId); // Identity, to avoid re-anonymizing.

                        const std::string filenameOnly = Uri::getFilenameFromURL(filename);
                        Anonymizer::mapAnonymized(filenameOnly, obfuscatedFileId);
                        object->set("Name", Anonymizer::anonymizeUrl(filename));
                    }

                    // Stringify to log.
                    std::ostringstream ossResponse;
                    object->stringify(ossResponse);
                    responseString = ossResponse.str();
                }
            }

            LOG_INF(wopiLog << " uploaded " << details.size << " bytes in " << _wopiSaveDuration
                            << " from [" << details.filePathAnonym << "] -> [" << details.uriAnonym
                            << "]: " << static_cast<int>(details.httpResponseCode) << ' '
                            << details.httpResponseReason << ": " << responseString);
        }

        if (details.httpResponseCode == http::StatusCode::OK)
        {
            result.setResult(StorageBase::UploadResult::Result::OK);
            Poco::JSON::Object::Ptr object;
            if (JsonUtil::parseJSON(origResponseString, object))
            {
                const std::string lastModifiedTime =
                    JsonUtil::getJSONValue<std::string>(object, "LastModifiedTime");
                LOG_TRC(wopiLog << " returns LastModifiedTime [" << lastModifiedTime << "].");
                if (!lastModifiedTime.empty() && !Util::isIso8601(lastModifiedTime))
                    LOG_WRN(wopiLog << " returned a LastModifiedTime [" << lastModifiedTime
                                    << "] that is not an ISO 8601 timestamp in UTC. Expected the "
                                       "WOPI round-trip form such as "
                                       "2009-06-15T13:45:30.0000000Z, with the Z marking UTC. A "
                                       "time zone offset is not accepted");
                setLastModifiedTime(lastModifiedTime);

                if (details.isSaveAs || details.isRename)
                {
                    const std::string name = JsonUtil::getJSONValue<std::string>(object, "Name");
                    LOG_TRC(wopiLog << " returns Name [" << Anonymizer::anonymizeUrl(name) << "].");

                    const std::string url = JsonUtil::getJSONValue<std::string>(object, "Url");
                    LOG_TRC(wopiLog << " returns Url [" << Anonymizer::anonymizeUrl(url) << "].");

                    result.setSaveAsResult(name, url);
                }
            }
            else
            {
                // An empty payload is valid.
                setLastModifiedTimeUnSafe();
                if (!origResponseString.empty())
                {
                    LOG_WRN("Invalid JSON in " << wopiLog << " HTTP_OK response. Expected JSON object with a LastModifiedTime value, marking LastModifiedTime as unsafe.");
                }
                else
                {
                    LOG_DBG("Empty response in " << wopiLog << " HTTP_OK response. Marking LastModifiedTime as unsafe.");
                }
            }
        }
        else if (details.httpResponseCode == http::StatusCode::PayloadTooLarge)
        {
            result.setResult(StorageBase::UploadResult::Result::TOO_LARGE);
        }
        else if (http::isUnauthorizedStatusCode(details.httpResponseCode))
        {
            // The ms-wopi specs recognizes 401 and 404 for invalid token
            // and file unknown/user unauthorized, respectively.
            // We also handle 403 that some implementation use.
            result.setResult(StorageBase::UploadResult::Result::UNAUTHORIZED);
        }
        else if (details.httpResponseCode == http::StatusCode::PreconditionRequired)
        {
            // The host won't take this file as it is, and says why for the user to act on.
            result.setResult(StorageBase::UploadResult::Result::PRECONDITION);
            result.setReason(getUploadRefusalMessage(origResponseString));
            if (result.getReason().empty())
            {
                LOG_WRN(wopiLog << " was refused with 428 without a message for the user");
            }
        }
        else if (details.httpResponseCode == http::StatusCode::Conflict)
        {
            result.setResult(StorageBase::UploadResult::Result::CONFLICT);
            Poco::JSON::Object::Ptr object;
            bool docChanged = false;
            if (JsonUtil::parseJSON(origResponseString, object))
            {
                const unsigned coolStatusCode =
                    JsonUtil::getJSONValue<unsigned>(object, "COOLStatusCode");
                if (coolStatusCode == static_cast<unsigned>(COOLStatusCode::DOC_CHANGED) ||
                    JsonUtil::getJSONValue<unsigned>(object, "LOOLStatusCode") ==
                        static_cast<unsigned>(COOLStatusCode::DOC_CHANGED))
                {
                    docChanged = true;
                    result.setResult(StorageBase::UploadResult::Result::DOC_CHANGED);
                }
            }
            else
            {
                LOG_ERR("Invalid or missing JSON in " << wopiLog << " HTTP_CONFLICT response.");
            }

            if (!docChanged && details.hasWopiLockHeader)
            {
                // Per the WOPI protocol a 409 carrying X-WOPI-Lock is a lock
                // mismatch: the host refused the write because someone else holds
                // the lock. It says nothing about the document having changed, so
                // treat it as an ordinary rejected upload and let the timestamp in
                // storage decide whether there is anything to reconcile.
                LOG_INF(wopiLog << " was rejected with a lock mismatch, not a change in storage");
                result.setResult(StorageBase::UploadResult::Result::FAILED);
                result.setReason("Locked by another editor");
            }
        }
        else
        {
            // Internal server error, and other failures.
            if (responseString.empty())
            {
                if (http::StatusLine(details.httpResponseCode).statusCategory() ==
                    http::StatusLine::StatusCodeClass::Invalid)
                {
                    responseString = "No response received. Connection terminated or timed-out.";
                }
                else
                {
                    std::ostringstream oss;
                    oss << static_cast<int>(details.httpResponseCode) << ' '
                        << details.httpResponseReason;
                    responseString = oss.str();
                }
            }
            else
            {
                std::ostringstream oss;
                oss << static_cast<int>(details.httpResponseCode) << ' '
                    << details.httpResponseReason << " - " << responseString;
                responseString = oss.str();
            }

            LOG_ERR("Unexpected response to "
                    << wopiLog << ". Cannot upload file to WOPI storage uri [" << details.uriAnonym
                    << "]: " << responseString);
            result.setResult(StorageBase::UploadResult::Result::FAILED);
            result.setReason(responseString);

            // If we cannot be sure whether we up-loaded successfully eg. we got
            // a timeout then try to recover in DocBroker.
        }
    }
    catch (const Poco::Exception& pexc)
    {
        LOG_ERR("Cannot upload file to WOPI storage uri ["
                << details.uriAnonym << "]. Error: " << pexc.displayText()
                << (pexc.nested() ? " (" + pexc.nested()->displayText() + ')' : ""));
        result.setResult(StorageBase::UploadResult::Result::FAILED);
    }
    catch (const BadRequestException& exc)
    {
        LOG_ERR("Cannot upload file to WOPI storage uri [" << details.uriAnonym << "]. Error: "
                << exc.what());
        result.setResult(StorageBase::UploadResult::Result::FAILED);
    }

    return result;
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
