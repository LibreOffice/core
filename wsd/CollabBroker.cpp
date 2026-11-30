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

#include "CollabBroker.hpp"
#include "CollabSocketHandler.hpp"

#include <Anonymizer.hpp>
#include <wsd/COOLWSD.hpp>
#include <wsd/DocumentBroker.hpp>
#include <JsonUtil.hpp>
#include <Log.hpp>
#include <SigUtil.hpp>
#include <Uri.hpp>
#include <Util.hpp>

#include <algorithm>
#include <atomic>
#include <ostream>
#include <sstream>

#include <Poco/URI.h>

/// Global CollabBrokers map - keyed by docKey
std::map<std::string, std::shared_ptr<CollabBroker>> CollabBrokers;
std::mutex CollabBrokersMutex;

/// Global fetch requests map - keyed by token
std::map<std::string, CollabFetchRequest> CollabFetchRequests;
std::mutex CollabFetchRequestsMutex;

/// Global upload requests map - keyed by token
std::map<std::string, CollabUploadRequest> CollabUploadRequests;
std::mutex CollabUploadRequestsMutex;

namespace
{
std::atomic<uint64_t> HandlerIdCounter{0};

/// Grace period before reclaiming an idle broker, so a transient
/// client disconnect (network blip) can reconnect and re-find the
/// same broker with its state intact.
constexpr auto COLLAB_BROKER_GRACE = std::chrono::seconds(30);
}

CollabBroker::CollabBroker(const std::string& docKey, const std::string& wopiSrc)
    : _docKey(docKey)
    , _wopiSrc(wopiSrc)
    , _idleSince(std::chrono::steady_clock::now())
    , _accessToken(CollabAccessTokenLength, CollabAccessTokenRotation)
{
    LOG_INF("CollabBroker created for docKey [" << _docKey << ']');
}

CollabBroker::~CollabBroker()
{
    LOG_INF("CollabBroker destroyed for docKey [" << _docKey << ']');
}

std::string CollabBroker::generateHandlerId()
{
    return "collab_" + std::to_string(++HandlerIdCounter);
}

void CollabBroker::addHandler(const std::shared_ptr<CollabSocketHandler>& handler)
{
    std::lock_guard<std::mutex> lock(_mutex);

    const std::string handlerId = generateHandlerId();
    handler->setHandlerId(handlerId);
    _handlers.push_back(handler);
    expireDisconnectedEditors(std::chrono::steady_clock::now());
    _disconnectedEditors.erase(handler->getUserId());

    // A new handler is here; the previous "graceful close was the
    // last word" no longer holds.  Reset so the broker stays around
    // again on the next idle period.
    _gracefulClose = false;

    LOG_INF("CollabBroker [" << _docKey << "]: added handler [" << handlerId
            << "], total handlers: " << _handlers.size());
}

void CollabBroker::removeHandler(const std::shared_ptr<CollabSocketHandler>& handler)
{
    std::lock_guard<std::mutex> lock(_mutex);

    const std::string handlerId = handler->getHandlerId();

    // Use erase-remove idiom to find and remove the specific handler
    auto it = std::find_if(_handlers.begin(), _handlers.end(),
                           [&handler](const std::weak_ptr<CollabSocketHandler>& h) {
                               auto locked = h.lock();
                               return locked && locked.get() == handler.get();
                           });

    if (it != _handlers.end())
    {
        LOG_INF("CollabBroker [" << _docKey << "]: removed handler [" << handlerId << ']');
        _handlers.erase(it);
    }

    cleanupExpiredHandlers();
    LOG_DBG("CollabBroker [" << _docKey << "]: remaining handlers: " << _handlers.size());

    auto const now = std::chrono::steady_clock::now();

    // A user who edits a local copy and whose last connection closed without a "bye" (so that it
    // may connect again) still edits it during the grace period:
    if (_editingUserIds.contains(handler->getUserId())
        && std::none_of(
            _handlers.begin(), _handlers.end(),
            [&](auto const & weakHandler) {
                auto const otherHandler = weakHandler.lock();
                return otherHandler && otherHandler->getUserId() == handler->getUserId();
            }))
    {
        if (handler->isGracefulClose()) {
            // A "bye" ends the local editing of that user:
            _disconnectedEditors.erase(handler->getUserId());
            _editingUserIds.erase(handler->getUserId());
        } else {
            _disconnectedEditors[handler->getUserId()] = {handler->getUsername(), now};
        }
    }

    expireDisconnectedEditors(now);

    if (handler->isGracefulClose())
    {
        _announcedPages.erase({handler->getUserId(), handler->getPageId()});
        updateEditingStarted();
    }

    if (_handlers.empty())
    {
        _idleSince = now;
        // A "bye" is the last word only when no user whose connection closed without one can still
        // connect again within the grace period:
        if (handler->isGracefulClose() && _disconnectedEditors.empty())
        {
            // Client announced "bye": no reconnect is coming, so
            // drop the editing state now and let isReclaimable()
            // bypass the grace period so cleanupCollabBrokers reaps
            // the broker on its next pass.
            _editingStarted = false;
            _editingUserIds.clear();
            _announcedPages.clear();
            _gracefulClose = true;
        }
        // Otherwise (accidental disconnect): keep _editingStarted
        // set so a reconnect within the grace window finds the
        // session intact.
    }
}

size_t CollabBroker::getHandlerCount() const
{
    std::lock_guard<std::mutex> lock(_mutex);

    size_t count = 0;
    for (const auto& handler : _handlers)
    {
        if (!handler.expired())
            ++count;
    }
    return count;
}

bool CollabBroker::hasHandler(std::string const & handlerId) const {
    std::scoped_lock const lock(_mutex);
    for (auto const & handler: _handlers) {
        if (auto const locked = handler.lock(); locked && locked->getHandlerId() == handlerId) {
            return true;
        }
    }
    return false;
}

bool CollabBroker::isEmpty() const
{
    return getHandlerCount() == 0;
}

bool CollabBroker::isIdle() const
{
    std::lock_guard<std::mutex> lock(_mutex);
    return _handlers.empty();
}

bool CollabBroker::isReclaimable(
    std::chrono::steady_clock::duration grace) const
{
    std::lock_guard<std::mutex> lock(_mutex);
    if (!_handlers.empty())
        return false;
    if (_gracefulClose)
        return true;
    return std::chrono::steady_clock::now() - _idleSince >= grace;
}

void CollabBroker::setWopiInfo(Poco::JSON::Object::Ptr wopiInfo)
{
    std::lock_guard<std::mutex> lock(_mutex);
    if (!_wopiInfo)
    {
        _wopiInfo = wopiInfo;
        LOG_DBG("CollabBroker [" << _docKey << "]: WOPI info set");
    }
}

Poco::JSON::Object::Ptr CollabBroker::getWopiInfo() const
{
    std::lock_guard<std::mutex> lock(_mutex);
    return _wopiInfo;
}

void CollabBroker::broadcastMessage(const std::string& message)
{
    std::lock_guard<std::mutex> lock(_mutex);

    LOG_DBG("CollabBroker [" << _docKey << "]: broadcasting message to "
            << _handlers.size() << " handlers");

    for (auto& weakHandler : _handlers)
    {
        if (auto handler = weakHandler.lock())
        {
            handler->sendTextMessage(message);
        }
    }
}

void CollabBroker::broadcastExcluding(const std::string& message,
                                       const std::shared_ptr<CollabSocketHandler>& exclude)
{
    std::lock_guard<std::mutex> lock(_mutex);

    for (auto& weakHandler : _handlers)
    {
        auto h = weakHandler.lock();
        if (h && h.get() != exclude.get())
        {
            h->sendTextMessage(message);
        }
    }
}

void CollabBroker::sendToEditingUsers(
    std::string const & message, std::shared_ptr<CollabSocketHandler> const & exclude)
{
    std::scoped_lock const lock(_mutex);
    for (auto const & weakHandler: _handlers) {
        auto const h = weakHandler.lock();
        if (h && h.get() != exclude.get() && _editingUserIds.contains(h->getUserId())) {
            h->sendTextMessage(message);
        }
    }
}

void CollabBroker::endExpiredGracePeriods(std::chrono::steady_clock::time_point const now) {
    std::string const tag = getCurrentAccessToken();
    std::scoped_lock const lock(_mutex);
    expireDisconnectedEditors(now);
    expireReloadingSessions(now, tag);
}

std::chrono::steady_clock::time_point CollabBroker::getDisconnectedEditorsExpiry() const {
    std::scoped_lock const lock(_mutex);
    std::chrono::steady_clock::time_point expiry;
    for (auto const & [id, editor]: _disconnectedEditors) {
        auto const end = editor.since + COLLAB_BROKER_GRACE;
        if (expiry == std::chrono::steady_clock::time_point() || end < expiry) {
            expiry = end;
        }
    }
    return expiry;
}

std::chrono::steady_clock::time_point CollabBroker::getGracePeriodsExpiry() const {
    auto expiry = getDisconnectedEditorsExpiry();
    std::scoped_lock const lock(_mutex);
    for (auto const & [sessionId, session]: _externalSessions) {
        if (session.reloadingSince != std::chrono::steady_clock::time_point()) {
            auto const end = session.reloadingSince + COLLAB_BROKER_GRACE;
            if (expiry == std::chrono::steady_clock::time_point() || end < expiry) {
                expiry = end;
            }
        }
    }
    return expiry;
}

LocalEditors CollabBroker::getLocalEditors() const {
    std::scoped_lock const lock(_mutex);
    LocalEditors editors;
    // TODO: Within the grace period, _editingUserIds keeps the ID of a user whose connection closed
    // without a "bye", so that such a user who connects again only to view is named here too:
    for (auto const & weakHandler: _handlers) {
        auto const h = weakHandler.lock();
        if (h && _editingUserIds.contains(h->getUserId())) {
            editors.names.insert(h->getUsername());
        }
    }
    auto const now = std::chrono::steady_clock::now();
    for (auto const & [id, editor]: _disconnectedEditors) {
        auto const end = editor.since + COLLAB_BROKER_GRACE;
        if (end > now) {
            editors.names.insert(editor.username);
            if (editors.expiry == std::chrono::steady_clock::time_point() || end < editors.expiry) {
                editors.expiry = end;
            }
        }
    }
    return editors;
}

void CollabBroker::sendLocalEditorsToDocument() const {
    LocalEditors editors = getLocalEditors();
    std::shared_ptr<DocumentBroker> broker;
    {
        std::scoped_lock const lock(DocBrokersMutex);
        auto const it = DocBrokers.find(_docKey);
        if (it != DocBrokers.end()) {
            broker = it->second;
        }
    }
    if (broker) {
        broker->addCallback(
            [broker, editors = std::move(editors)] { broker->sendLocalEditors(editors); });
    }
}

void CollabBroker::askLocalEditorsToJoin(std::string const & userId, std::string const & username) {
    sendToEditingUsers(
        "{\"type\":\"switch_to_collab\",\"user\":{\"id\":\"" + JsonUtil::escapeJSONValue(userId)
        + "\",\"name\":\"" + JsonUtil::escapeJSONValue(username) + "\"}}",
        nullptr);
}

namespace
{
/// Serialize a user's info as a JSON object (fields: id, name,
/// connection, and avatar if the user has one).
///
/// The avatar URL is rewritten to a server-hosted proxy
/// (/cool/collab/avatar?...) which returns the cached image bytes.
/// This avoids two problems with forwarding the raw WOPI avatar
/// URL: cross-origin fetches from cool.html don't carry the
/// integrator's session cookies, and CSP may block them.
void appendUserJson(std::ostringstream& oss, const std::string& wopiSrc,
                    const std::string& brokerTag, const std::string& userId,
                    const std::string& username, const std::string& connection, bool hasAvatar)
{
    oss << "{\"id\":\"" << JsonUtil::escapeJSONValue(userId) << "\""
           ",\"name\":\"" << JsonUtil::escapeJSONValue(username) << "\""
           ",\"connection\":\"" << JsonUtil::escapeJSONValue(connection) << "\"";
    if (hasAvatar)
    {
        std::string proxy = "/cool/collab/avatar?userId="
            + Uri::encode(userId)
            + "&token=" + brokerTag + collabRoutingParameters(wopiSrc);
        oss << ",\"avatar\":\""
            << JsonUtil::escapeJSONValue(proxy) << "\"";
    }
    oss << '}';
}

void appendUserJson(std::ostringstream& oss,
                    const std::string& wopiSrc,
                    const std::string& brokerTag,
                    const std::shared_ptr<CollabSocketHandler>& h)
{
    appendUserJson(oss, wopiSrc, brokerTag, h->getUserId(), h->getUsername(), h->getHandlerId(),
                   !h->getAvatar().empty());
}

/// Serialize a plain-COOL (/cool/ws) session's user as a JSON user object.
std::string externalUserJson(const std::string& wopiSrc, const std::string& brokerTag,
                             const std::string& userId, const std::string& username,
                             const std::string& connection, bool hasAvatar)
{
    std::ostringstream oss;
    appendUserJson(oss, wopiSrc, brokerTag, userId, username, connection, hasAvatar);
    return oss.str();
}
} // namespace

std::string CollabBroker::getUserListJson(const std::shared_ptr<CollabSocketHandler>& exclude)
{
    const std::string tag = getCurrentAccessToken();
    std::lock_guard<std::mutex> lock(_mutex);
    expireDisconnectedEditors(std::chrono::steady_clock::now());
    expireReloadingSessions(std::chrono::steady_clock::now(), tag);

    std::ostringstream oss;
    oss << "{\"type\":\"user_list\",\"users\":[";

    bool first = true;
    for (const auto& weakHandler : _handlers)
    {
        auto handler = weakHandler.lock();
        if (handler && handler.get() != exclude.get())
        {
            if (!first)
                oss << ',';
            first = false;
            appendUserJson(oss, _wopiSrc, tag, handler);
        }
    }

    for (const auto& [sid, ext] : _externalSessions)
    {
        if (!first)
            oss << ',';
        first = false;
        oss << externalUserJson(_wopiSrc, tag, ext.userId, ext.username, ext.connection,
                                ext.hasAvatar);
    }

    oss << "],\"editingActive\":" << (_editingStarted ? "true" : "false")
        << '}';
    return oss.str();
}

void CollabBroker::notifyUserJoined(const std::shared_ptr<CollabSocketHandler>& handler)
{
    std::ostringstream oss;
    oss << "{\"type\":\"user_joined\",\"user\":";
    appendUserJson(oss, _wopiSrc, getCurrentAccessToken(), handler);
    oss << "}";
    const std::string message = oss.str();

    LOG_INF("CollabBroker [" << _docKey << "]: notifying user joined: "
            << Anonymizer::anonymize(handler->getUsername()));

    // Send to all handlers except the one that joined
    std::lock_guard<std::mutex> lock(_mutex);
    for (auto& weakHandler : _handlers)
    {
        auto h = weakHandler.lock();
        if (h && h.get() != handler.get())
        {
            h->sendTextMessage(message);
        }
    }
}

void CollabBroker::notifyUserLeft(const std::shared_ptr<CollabSocketHandler>& handler)
{
    std::ostringstream oss;
    oss << "{\"type\":\"user_left\",\"user\":";
    appendUserJson(oss, _wopiSrc, getCurrentAccessToken(), handler);
    oss << "}";
    const std::string message = oss.str();

    LOG_INF("CollabBroker [" << _docKey << "]: notifying user left: "
            << Anonymizer::anonymize(handler->getUsername()));

    // Send to all remaining handlers
    std::lock_guard<std::mutex> lock(_mutex);
    for (auto& weakHandler : _handlers)
    {
        auto h = weakHandler.lock();
        if (h && h.get() != handler.get())
        {
            h->sendTextMessage(message);
        }
    }
}

void CollabBroker::notifyEditingStarted(const std::shared_ptr<CollabSocketHandler>& handler)
{
    std::ostringstream oss;
    oss << "{\"type\":\"editing_started\",\"user\":";
    appendUserJson(oss, _wopiSrc, getCurrentAccessToken(), handler);
    oss << "}";
    const std::string message = oss.str();

    LOG_INF("CollabBroker [" << _docKey << "]: notifying editing started by: "
            << Anonymizer::anonymize(handler->getUsername()));

    std::lock_guard<std::mutex> lock(_mutex);
    _editingStarted = true;
    const bool newEditor = _editingUserIds.insert(handler->getUserId()).second;
    const bool newPage = _announcedPages.emplace(handler->getUserId(), handler->getPageId()).second;
    if (!newEditor && !newPage)
    {
        LOG_DBG("CollabBroker [" << _docKey << "]: editing by this page was announced before");
        return;
    }

    // Send to all handlers except the one that started editing
    for (auto& weakHandler : _handlers)
    {
        auto h = weakHandler.lock();
        if (h && h.get() != handler.get())
        {
            h->sendTextMessage(message);
        }
    }
}

void CollabBroker::updateEditingStarted()
{
    const bool sessionCanWrite =
        std::any_of(_externalSessions.begin(), _externalSessions.end(),
                    [](const auto& session) { return session.second.editing; });

    // A /cool/ws session that edits may change the stored file at any time. So it counts as
    // editing, and CODA users are told to join the server editor instead of a local copy.
    const bool wasStarted = _editingStarted;
    _editingStarted = !_editingUserIds.empty() || sessionCanWrite;
    if (!wasStarted || _editingStarted)
        return;

    // Clients get editingActive once, in the user_list when they connect,
    // so the ones still connected hear about the change here.
    LOG_INF("CollabBroker [" << _docKey << "]: editing stopped, telling the remaining clients");
    for (auto& weakHandler : _handlers)
    {
        if (auto h = weakHandler.lock())
            h->sendTextMessage("{\"type\":\"editing_stopped\"}");
    }
}

void CollabBroker::expireDisconnectedEditors(std::chrono::steady_clock::time_point const now)
{
    const bool expired = std::erase_if(_disconnectedEditors, [&](auto const & entry) {
        if (entry.second.since + COLLAB_BROKER_GRACE > now)
            return false;

        auto const isUserPage = [&](auto const & page) { return page.first == entry.first; };

        _editingUserIds.erase(entry.first);
        std::erase_if(_announcedPages, isUserPage);
        return true;
    }) != 0;
    if (expired)
        updateEditingStarted();
}

void CollabBroker::cleanupExpiredHandlers()
{
    // Called with _mutex held - use erase-remove idiom
    _handlers.erase(
        std::remove_if(_handlers.begin(), _handlers.end(),
                       [](const std::weak_ptr<CollabSocketHandler>& h) {
                           return h.expired();
                       }),
        _handlers.end());
}

std::string CollabBroker::getCurrentAccessToken() const
{
    // Rotate if needed (time-based)
    const_cast<CollabBroker*>(this)->_accessToken.rotateIfNeeded();
    return _accessToken.getCurrent();
}

void CollabBroker::rotateAccessToken()
{
    _accessToken.rotate();
    LOG_TRC("CollabBroker [" << _docKey << "]: access token rotated");
}

bool CollabBroker::matchesAccessToken(const std::string& tag) const
{
    if (tag.empty())
    {
        LOG_ERR("Invalid empty access token tag");
        return false;
    }

    // Rotate if needed before validation
    const_cast<CollabBroker*>(this)->_accessToken.rotateIfNeeded();

    if (_accessToken.matches(tag))
    {
        return true;
    }

    LOG_WRN("CollabBroker [" << _docKey << "]: access token mismatch");
    return false;
}

void CollabBroker::registerAvatar(const std::string& userId,
                                  const std::string& url)
{
    std::lock_guard<std::mutex> lock(_mutex);
    _avatars[userId] = UserAvatar{url};
}

CollabBroker::UserAvatar
CollabBroker::lookupAvatar(const std::string& userId) const
{
    std::lock_guard<std::mutex> lock(_mutex);
    auto it = _avatars.find(userId);
    if (it == _avatars.end())
        return {};
    return it->second;
}

void CollabBroker::addExternalSession(const std::string& sessionId,
                                      const std::string& userId,
                                      const std::string& username,
                                      const std::string& avatar,
                                      bool editing)
{
    // A session that comes back from a reload takes over the entry of a session of the same user
    // that the reload took away (or of the same name, as a guest can get another ID each time):
    bool tookOver = false;
    {
        std::scoped_lock const lock(_mutex);
        auto held = _externalSessions.end();
        for (auto it = _externalSessions.begin(); it != _externalSessions.end(); ++it) {
            if (it->second.reloadingSince == std::chrono::steady_clock::time_point()) {
                continue;
            }
            if (it->second.userId == userId) {
                held = it;
                break;
            }
            if (held == _externalSessions.end() && it->second.username == username) {
                held = it;
            }
        }
        if (held != _externalSessions.end() && !_externalSessions.contains(sessionId)) {
            auto entry = _externalSessions.extract(held);
            LOG_INF(
                "CollabBroker [" << _docKey << "]: external session [" << sessionId
                << "] takes over [" << entry.key() << "] after the reload");
            entry.key() = sessionId;
            entry.mapped().reloadingSince = {};
            _externalSessions.insert(std::move(entry));
            tookOver = true;
        }
    }
    if (tookOver) {
        if (editing) {
            startExternalEditing(sessionId);
        }
        return;
    }

    std::string const connection = generateHandlerId();
    const std::string userJson = externalUserJson(
        _wopiSrc, getCurrentAccessToken(), userId, username, connection, !avatar.empty());
    const std::string joined =
        "{\"type\":\"user_joined\",\"user\":" + userJson + "}";
    const std::string editStarted = editing
        ? "{\"type\":\"editing_started\",\"user\":" + userJson + "}"
        : std::string();

    std::lock_guard<std::mutex> lock(_mutex);
    auto [it, inserted] = _externalSessions.emplace(
        sessionId, ExternalSession{userId, username, editing, connection, !avatar.empty(), {}});
    if (!inserted)
        return;

    // The /cool/collab/avatar address in the user JSON gives the image at this address:
    if (!avatar.empty())
        _avatars[userId] = UserAvatar{avatar};

    LOG_INF("CollabBroker [" << _docKey << "]: external session ["
            << sessionId << "] joined, editing: " << editing);

    if (editing)
        _editingStarted = true;

    for (auto& weakHandler : _handlers)
    {
        if (auto h = weakHandler.lock())
        {
            h->sendTextMessage(joined);
            if (!editStarted.empty())
                h->sendTextMessage(editStarted);
        }
    }
}

void CollabBroker::removeExternalSession(const std::string& sessionId)
{
    const std::string tag = getCurrentAccessToken();
    std::lock_guard<std::mutex> lock(_mutex);
    auto it = _externalSessions.find(sessionId);
    if (it == _externalSessions.end())
        return;
    // A session that a reload took away stays until it comes back or its grace period ends:
    if (it->second.reloadingSince != std::chrono::steady_clock::time_point()) {
        return;
    }

    const std::string userJson
        = externalUserJson(_wopiSrc, tag, it->second.userId, it->second.username,
                           it->second.connection, it->second.hasAvatar);
    _externalSessions.erase(it);
    updateEditingStarted();

    LOG_INF("CollabBroker [" << _docKey << "]: external session ["
            << sessionId << "] left");

    sendUserLeft(userJson);
}

void CollabBroker::keepExternalSessionsForReload() {
    std::scoped_lock const lock(_mutex);
    auto const now = std::chrono::steady_clock::now();
    for (auto & [sessionId, session]: _externalSessions) {
        session.reloadingSince = now;
    }
}

void CollabBroker::expireReloadingSessions(
    std::chrono::steady_clock::time_point const now, std::string const & tag)
{
    std::vector<std::string> userJsons;
    std::erase_if(_externalSessions, [&](auto const & entry) {
        auto const & session = entry.second;
        if (session.reloadingSince == std::chrono::steady_clock::time_point()
            || session.reloadingSince + COLLAB_BROKER_GRACE > now)
        {
            return false;
        }
        LOG_INF(
            "CollabBroker [" << _docKey << "]: external session [" << entry.first
            << "] did not come back after the reload");
        userJsons.push_back(externalUserJson(
            _wopiSrc, tag, session.userId, session.username, session.connection,
            session.hasAvatar));
        return true;
    });
    if (userJsons.empty()) {
        return;
    }
    updateEditingStarted();
    for (auto const & userJson: userJsons) {
        sendUserLeft(userJson);
    }
}

void CollabBroker::sendUserLeft(std::string const & userJson) {
    const std::string msg =
        "{\"type\":\"user_left\",\"user\":" + userJson + "}";
    for (auto& weakHandler : _handlers)
    {
        if (auto h = weakHandler.lock())
            h->sendTextMessage(msg);
    }
}

void CollabBroker::addUploadedTime(std::string const & time) {
    std::scoped_lock const lock(_mutex);
    _uploadedTimes.push_back(time);
    // Keep only the most recent few (the document has long taken over the time of an older one):
    if (_uploadedTimes.size() > 4) {
        _uploadedTimes.pop_front();
    }
}

bool CollabBroker::isUploadedTime(std::string const & time) const {
    std::scoped_lock const lock(_mutex);
    return std::find(_uploadedTimes.begin(), _uploadedTimes.end(), time) != _uploadedTimes.end();
}

void CollabBroker::startExternalEditing(std::string const & sessionId) {
    std::string const tag = getCurrentAccessToken();
    std::scoped_lock const lock(_mutex);
    auto const it = _externalSessions.find(sessionId);
    if (it == _externalSessions.end() || it->second.editing) {
        return;
    }
    it->second.editing = true;
    _editingStarted = true;
    std::string const message
        = "{\"type\":\"editing_started\",\"user\":"
        + externalUserJson(_wopiSrc, tag, it->second.userId, it->second.username,
                           it->second.connection, it->second.hasAvatar)
        + "}";
    for (auto const & weakHandler: _handlers) {
        if (auto const h = weakHandler.lock()) {
            h->sendTextMessage(message);
        }
    }
}

void CollabBroker::stopExternalEditing(std::string const & sessionId) {
    std::scoped_lock const lock(_mutex);
    auto const it = _externalSessions.find(sessionId);
    if (it == _externalSessions.end() || !it->second.editing) {
        return;
    }
    it->second.editing = false;
    updateEditingStarted();
}

void CollabBroker::dumpState(std::ostream& os) const
{
    const auto now = std::chrono::steady_clock::now();
    std::lock_guard<std::mutex> lock(_mutex);

    os << "\nCollabBroker [" << _docKey << "]:";
    os << "\n  wopiSrc: " << Anonymizer::anonymizeUrl(_wopiSrc);
    os << "\n  editingStarted: " << _editingStarted;
    os << "\n  editingUserIds [" << _editingUserIds.size() << "]:";
    for (const std::string& userId : _editingUserIds)
        os << ' ' << Anonymizer::anonymize(userId);
    os << "\n  announcedPages [" << _announcedPages.size() << "]:";
    for (const auto& [userId, pageId] : _announcedPages)
        os << ' ' << Anonymizer::anonymize(userId) << '/' << pageId;
    os << "\n  disconnectedEditors [" << _disconnectedEditors.size() << "]:";
    for (const auto& [userId, editor] : _disconnectedEditors)
        os << "\n    " << Anonymizer::anonymize(userId) << ": username "
           << Anonymizer::anonymize(editor.username) << ", since "
           << Util::getTimeForLog(now, editor.since);
    os << "\n  idleSince: " << Util::getTimeForLog(now, _idleSince);
    os << "\n  gracefulClose: " << _gracefulClose;
    os << "\n  wopiInfo: " << (_wopiInfo ? "set" : "none");
    os << "\n  accessToken:";
    _accessToken.dumpState(os, "\n    ");
    os << "\n  avatars [" << _avatars.size() << "]:";
    for (const auto& [userId, avatar] : _avatars)
        os << "\n    " << Anonymizer::anonymize(userId) << ": "
           << Anonymizer::anonymizeUrl(avatar.url);
    os << "\n  externalSessions [" << _externalSessions.size() << "]:";
    for (const auto& [sessionId, session] : _externalSessions)
        os << "\n    " << sessionId << ": userId " << Anonymizer::anonymize(session.userId)
           << ", username " << Anonymizer::anonymize(session.username) << ", editing "
           << session.editing << ", connection " << session.connection << ", hasAvatar "
           << session.hasAvatar << ", reloadingSince "
           << Util::getTimeForLog(now, session.reloadingSince);
    os << "\n  uploadedTimes [" << _uploadedTimes.size() << "]:";
    for (std::string const & time: _uploadedTimes) {
        os << ' ' << time;
    }
    os << "\n  handlers [" << _handlers.size() << "]:";
    for (const auto& weakHandler : _handlers)
    {
        os << "\n    handler: ";
        if (const auto handler = weakHandler.lock())
            os << handler->getHandlerId();
        else
            os << "expired";
    }
}

std::shared_ptr<CollabBroker> findOrCreateCollabBroker(const std::string& docKey,
                                                        const std::string& wopiSrc)
{
    LOG_INF("Find or create CollabBroker for docKey [" << docKey << ']');

    std::unique_lock<std::mutex> lock(CollabBrokersMutex);

    // Check if shutting down
    if (SigUtil::getShutdownRequestFlag())
    {
        LOG_WRN("Shutdown requested, not creating new CollabBroker for docKey [" << docKey << ']');
        return nullptr;
    }

    // Look up existing broker
    auto it = CollabBrokers.find(docKey);
    if (it != CollabBrokers.end() && it->second)
    {
        if (it->second->isReclaimable(COLLAB_BROKER_GRACE))
        {
            LOG_INF("Removing idle CollabBroker for docKey [" << docKey
                                                             << "] after its grace period");
            CollabBrokers.erase(it);
        }
        else
        {
            LOG_DBG("Found existing CollabBroker for docKey [" << docKey << ']');
            return it->second;
        }
    }

    // Create new broker
    LOG_DBG("Creating new CollabBroker for docKey [" << docKey << ']');
    auto broker = std::make_shared<CollabBroker>(docKey, wopiSrc);
    CollabBrokers.emplace(docKey, broker);

    LOG_TRC("Have " << CollabBrokers.size() << " CollabBrokers after inserting [" << docKey << ']');

    return broker;
}

void cleanupCollabBrokers()
{
    std::lock_guard<std::mutex> lock(CollabBrokersMutex);

    for (auto it = CollabBrokers.begin(); it != CollabBrokers.end(); )
    {
        if (it->second && it->second->isReclaimable(COLLAB_BROKER_GRACE))
        {
            LOG_INF("Removing idle CollabBroker for docKey [" << it->first << ']');
            it = CollabBrokers.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

std::string createCollabFetchRequest(const std::string& streamUrl,
                                      bool wopiContents,
                                      const std::string& accessToken,
                                      const std::string& wopiSrc,
                                      const std::string& docKey,
                                      const std::string& brokerTag,
                                      const std::string& requestId,
                                      const std::string& stream,
                                      std::string const & handlerId)
{
    // Generate a unique token
    const std::string token = Util::rng::getHexString(CollabAccessTokenLength);

    CollabFetchRequest request;
    request.streamUrl = streamUrl;
    request.wopiContents = wopiContents;
    request.accessToken = accessToken;
    request.wopiSrc = wopiSrc;
    request.docKey = docKey;
    request.brokerTag = brokerTag;
    request.requestId = requestId;
    request.stream = stream;
    request.handlerId = handlerId;
    // Token expires after configured duration
    request.expiry = std::chrono::steady_clock::now() + CollabFetchTokenExpiry;

    {
        std::lock_guard<std::mutex> lock(CollabFetchRequestsMutex);
        CollabFetchRequests[token] = std::move(request);
    }

    LOG_DBG("Created fetch request for stream [" << stream << "] docKey [" << docKey << ']');
    return token;
}

std::shared_ptr<CollabBroker> findCollabBroker(const std::string& docKey)
{
    std::lock_guard<std::mutex> lock(CollabBrokersMutex);

    auto it = CollabBrokers.find(docKey);
    if (it != CollabBrokers.end() && it->second && !it->second->isEmpty())
    {
        return it->second;
    }
    return nullptr;
}

LocalEditors findLocalEditors(std::string const & docKey) {
    std::shared_ptr<CollabBroker> broker;
    {
        std::scoped_lock const lock(CollabBrokersMutex);
        auto const it = CollabBrokers.find(docKey);
        if (it != CollabBrokers.end()) {
            broker = it->second;
        }
    }
    if (broker) {
        return broker->getLocalEditors();
    } else {
        return {};
    }
}

std::string collabRoutingParameters(std::string const & wopiSrc) {
    Poco::URI uri(wopiSrc);
    uri.setQueryParameters(Poco::URI::QueryParameters());
    std::string parameters = "&WOPISrc=" + Uri::encode(uri.toString());
    std::string const routeToken = COOLWSD::getRouteToken();
    if (!routeToken.empty()) {
        parameters += "&RouteToken=" + routeToken;
    }
    return parameters;
}

bool consumeCollabFetchRequest(const std::string& token, CollabFetchRequest& request)
{
    std::lock_guard<std::mutex> lock(CollabFetchRequestsMutex);

    auto it = CollabFetchRequests.find(token);
    if (it == CollabFetchRequests.end())
    {
        LOG_WRN("Fetch request not found");
        return false;
    }

    // Check if expired
    if (std::chrono::steady_clock::now() > it->second.expiry)
    {
        LOG_WRN("Fetch request expired");
        CollabFetchRequests.erase(it);
        return false;
    }

    request = std::move(it->second);
    CollabFetchRequests.erase(it);

    LOG_DBG("Consumed fetch request for stream [" << request.stream << ']');
    return true;
}

void CollabFetchRequest::dumpState(std::ostream& os, const std::string& indent) const
{
    os << indent << "streamUrl: " << Anonymizer::anonymizeUrl(streamUrl);
    os << indent << "wopiContents: " << wopiContents;
    os << indent << "accessToken set: " << !accessToken.empty();
    os << indent << "wopiSrc: " << Anonymizer::anonymizeUrl(wopiSrc);
    os << indent << "docKey: " << docKey;
    os << indent << "brokerTag: " << Util::abbreviateToken(brokerTag);
    os << indent << "requestId: " << requestId;
    os << indent << "stream: " << stream;
    os << indent << "handlerId: " << handlerId;
    os << indent << "expiry: " << Util::getTimeForLog(std::chrono::steady_clock::now(), expiry);
}

void cleanupCollabFetchRequests()
{
    std::lock_guard<std::mutex> lock(CollabFetchRequestsMutex);

    const auto now = std::chrono::steady_clock::now();
    for (auto it = CollabFetchRequests.begin(); it != CollabFetchRequests.end(); )
    {
        if (now > it->second.expiry)
        {
            LOG_DBG("Removing expired fetch request");
            it = CollabFetchRequests.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

std::string createCollabUploadRequest(const std::string& targetUrl,
                                       const std::string& accessToken,
                                       const std::string& wopiSrc,
                                       const std::string& docKey,
                                       const std::string& brokerTag,
                                       const std::string& requestId,
                                       std::string const & lastModifiedTime,
                                       std::string const & handlerId,
                                       bool supportsLocks)
{
    const std::string token = Util::rng::getHexString(CollabAccessTokenLength);

    CollabUploadRequest request;
    request.targetUrl = targetUrl;
    request.accessToken = accessToken;
    request.wopiSrc = wopiSrc;
    request.docKey = docKey;
    request.brokerTag = brokerTag;
    request.requestId = requestId;
    request.lastModifiedTime = lastModifiedTime;
    request.handlerId = handlerId;
    request.supportsLocks = supportsLocks;
    request.expiry = std::chrono::steady_clock::now() + CollabUploadTokenExpiry;

    {
        std::lock_guard<std::mutex> lock(CollabUploadRequestsMutex);
        CollabUploadRequests[token] = std::move(request);
    }

    LOG_DBG("Created upload request for docKey [" << docKey << ']');
    return token;
}

bool consumeCollabUploadRequest(const std::string& token, CollabUploadRequest& request)
{
    std::lock_guard<std::mutex> lock(CollabUploadRequestsMutex);

    auto it = CollabUploadRequests.find(token);
    if (it == CollabUploadRequests.end())
    {
        LOG_WRN("Upload request not found");
        return false;
    }

    if (std::chrono::steady_clock::now() > it->second.expiry)
    {
        LOG_WRN("Upload request expired");
        CollabUploadRequests.erase(it);
        return false;
    }

    request = std::move(it->second);
    CollabUploadRequests.erase(it);

    LOG_DBG("Consumed upload request");
    return true;
}

void CollabUploadRequest::dumpState(std::ostream& os, const std::string& indent) const
{
    os << indent << "targetUrl: " << Anonymizer::anonymizeUrl(targetUrl);
    os << indent << "accessToken set: " << !accessToken.empty();
    os << indent << "wopiSrc: " << Anonymizer::anonymizeUrl(wopiSrc);
    os << indent << "docKey: " << docKey;
    os << indent << "brokerTag: " << Util::abbreviateToken(brokerTag);
    os << indent << "requestId: " << requestId;
    os << indent << "lastModifiedTime: " << lastModifiedTime;
    os << indent << "handlerId: " << handlerId;
    os << indent << "supportsLocks: " << supportsLocks;
    os << indent << "expiry: " << Util::getTimeForLog(std::chrono::steady_clock::now(), expiry);
}

void cleanupCollabUploadRequests()
{
    std::lock_guard<std::mutex> lock(CollabUploadRequestsMutex);

    const auto now = std::chrono::steady_clock::now();
    for (auto it = CollabUploadRequests.begin(); it != CollabUploadRequests.end(); )
    {
        if (now > it->second.expiry)
        {
            LOG_DBG("Removing expired upload request");
            it = CollabUploadRequests.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

void dumpCollabState(std::ostream& os)
{
    {
        std::lock_guard<std::mutex> lock(CollabBrokersMutex);
        os << "Collab brokers [ " << CollabBrokers.size() << " ]:";
        for (const auto& [docKey, broker] : CollabBrokers)
        {
            if (broker)
                broker->dumpState(os);
            else
                os << "\nCollabBroker [" << docKey << "]: null";
        }
    }

    {
        std::lock_guard<std::mutex> lock(CollabFetchRequestsMutex);
        os << "\nCollab fetch requests [ " << CollabFetchRequests.size() << " ]:";
        for (const auto& [token, request] : CollabFetchRequests)
        {
            os << "\n  token " << Util::abbreviateToken(token) << ':';
            request.dumpState(os, "\n    ");
        }
    }

    {
        std::lock_guard<std::mutex> lock(CollabUploadRequestsMutex);
        os << "\nCollab upload requests [ " << CollabUploadRequests.size() << " ]:";
        for (const auto& [token, request] : CollabUploadRequests)
        {
            os << "\n  token " << Util::abbreviateToken(token) << ':';
            request.dumpState(os, "\n    ");
        }
    }

    os << '\n';
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
