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

#include <common/RotatingToken.hpp>

#include <Poco/JSON/Object.h>

#include <chrono>
#include <deque>
#include <iosfwd>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

class CollabSocketHandler;
class StreamSocket;
class SocketDisposition;
class TerminatingPoll;

/// Token length for secure access tokens (32 bytes = 64 hex chars)
constexpr size_t CollabAccessTokenLength = 32;

/// How long before collab access tokens are rotated (5 minutes)
constexpr auto CollabAccessTokenRotation = std::chrono::minutes(5);

/// How long fetch tokens are valid (5 minutes)
constexpr auto CollabFetchTokenExpiry = std::chrono::minutes(5);

/// How long upload tokens are valid (5 minutes)
constexpr auto CollabUploadTokenExpiry = std::chrono::minutes(5);

/// Details for a pending fetch request (for HTTP download)
struct CollabFetchRequest
{
    std::string streamUrl;       ///< URL to fetch from
    bool wopiContents;           // Whether streamUrl is the /contents address of the WOPI file
    std::string accessToken;     ///< WOPI access token for streamUrl, or empty
    std::string wopiSrc;         ///< Original WOPISrc for validation
    std::string docKey;          ///< Document key to verify live CollabBroker
    std::string brokerTag;       ///< Broker access token at time of request
    std::string requestId;       ///< Client-provided request ID
    std::string stream;          ///< Stream name (contents)
    std::string handlerId;       // The ID of the /cool/collab connection that asked for the fetch
    std::chrono::steady_clock::time_point expiry;  ///< When this token expires

    /// Append the request to os, each line starting with indent.
    void dumpState(std::ostream& os, const std::string& indent) const;
};

/// Details for a pending upload request (for HTTP upload via PutFile)
struct CollabUploadRequest
{
    std::string targetUrl;       ///< WOPI /contents URL to upload to
    std::string accessToken;     ///< WOPI access token
    std::string wopiSrc;         ///< Original WOPISrc for validation
    std::string docKey;          ///< Document key to verify live CollabBroker
    std::string brokerTag;       ///< Broker access token at time of request
    std::string requestId;       ///< Client-provided request ID
    std::string lastModifiedTime; ///< The client's version in storage, if the upload checks it
    std::string handlerId;       // The ID of the /cool/collab connection that asked for the upload
    bool supportsLocks = false;  ///< Whether CheckFileInfo said the host takes LOCK and UNLOCK
    std::chrono::steady_clock::time_point expiry;  ///< When this token expires

    /// Append the request to os, each line starting with indent.
    void dumpState(std::ostream& os, const std::string& indent) const;
};

// The names of the users who edit a local copy of a document, and when they change at the end of a
// grace period (or the default value when they do not):
struct LocalEditors {
    std::set<std::string> names;
    std::chrono::steady_clock::time_point expiry;
};

/// Manages all CollabSocketHandler instances for a single document (docKey).
/// Similar to DocumentBroker, this class groups all collaboration WebSocket
/// connections that share the same WOPI source URL.
class CollabBroker : public std::enable_shared_from_this<CollabBroker>
{
    const std::string _docKey;
    const std::string _wopiSrc;

    /// Mutex protecting _handlers and other mutable state
    mutable std::mutex _mutex;

    /// Connected handlers
    std::vector<std::weak_ptr<CollabSocketHandler>> _handlers;

    /// Set when a user sends editing_started via the collab WebSocket.
    /// Survives a transient client disconnect (handlers temporarily
    /// empty within cleanupCollabBrokers' grace window) so a reconnect
    /// resumes editing; gets reset only when the broker is reclaimed.
    bool _editingStarted = false;

    /// The users (by ID) who sent editing_started and so edit a local copy (kept and reset along
    /// with _editingStarted):
    std::set<std::string> _editingUserIds;

    // The users in _editingUserIds whose last connection closed without a "bye", by ID, with their
    // names and the time it closed (as they still edit a local copy until the grace period ends):
    struct DisconnectedEditor {
        std::string username;
        std::chrono::steady_clock::time_point since;
    };
    std::map<std::string, DisconnectedEditor> _disconnectedEditors;

    /// The pages, by user ID and page ID, whose editing_started went out to the others.
    std::set<std::pair<std::string, std::string>> _announcedPages;

    /// When the broker last became idle (no handlers).  Used by
    /// cleanupCollabBrokers() to keep an idle broker alive for a
    /// short grace period so a transient client disconnect can
    /// reconnect to the same broker.  Set in the constructor and in
    /// removeHandler() whenever _handlers transitions to empty.
    std::chrono::steady_clock::time_point _idleSince;

    /// True when the last handler to leave announced an orderly
    /// departure via {"type":"bye"}.  In that case we know no
    /// reconnect is coming, so isReclaimable() returns true
    /// immediately, bypassing the grace period.
    bool _gracefulClose = false;

    /// WOPI info from the first authenticated handler (shared by all)
    Poco::JSON::Object::Ptr _wopiInfo;

    /// Rotating access tokens for secure download URLs
    RotatingToken _accessToken;

    /// Per-user avatar info registered by handlers when they
    /// authenticate.  The broker rewrites `avatar` URLs in
    /// outgoing user messages to a /cool/collab/avatar proxy URL,
    /// which proxies the fetch on-demand using the stored
    /// upstream URL.
    struct UserAvatar
    {
        std::string url;          ///< WOPI avatar URL
    };
    std::map<std::string, UserAvatar> _avatars;

    /// Plain-COOL (/cool/ws) sessions for the same docKey, pushed
    /// in by DocumentBroker.  Surfaced into the /cool/collab
    /// user_list so CODA/COWASM peers see live editors and run
    /// the edit-choice dialog rather than silently editing
    /// locally in parallel.
    struct ExternalSession
    {
        std::string userId;
        std::string username;
        bool editing;
        std::string connection;
        bool hasAvatar; ///< Whether the user's WOPI UserExtraInfo gave an avatar.
        // When the reload of the document after an upload through /cool/collab took the session
        // away, or the default value when that did not happen:
        std::chrono::steady_clock::time_point reloadingSince;
    };
    std::map<std::string, ExternalSession> _externalSessions;

    // The last-modified times that storage gave for the most recent uploads through
    // /cool/collab/put, the latest last:
    std::deque<std::string> _uploadedTimes;

public:
    CollabBroker(const std::string& docKey, const std::string& wopiSrc);
    ~CollabBroker();

    const std::string& getDocKey() const { return _docKey; }
    const std::string& getWopiSrc() const { return _wopiSrc; }

    /// Add a handler to this broker. Called when handler authenticates.
    void addHandler(const std::shared_ptr<CollabSocketHandler>& handler);

    /// Remove a handler from this broker. Called when handler disconnects.
    void removeHandler(const std::shared_ptr<CollabSocketHandler>& handler);

    /// Returns the number of active handlers
    size_t getHandlerCount() const;

    // Whether the connection with that handler ID is open:
    bool hasHandler(std::string const & handlerId) const;

    /// Returns true if there are no active handlers
    bool isEmpty() const;

    /// Returns true if there are no handlers connected.  Idle
    /// brokers are cleaned up by cleanupCollabBrokers().
    bool isIdle() const;

    /// Returns true if isIdle() has been true for at least @grace.
    /// cleanupCollabBrokers() uses this so a brief disconnect can
    /// reconnect within the grace window without losing broker
    /// state.
    bool isReclaimable(std::chrono::steady_clock::duration grace) const;

    /// Set WOPI info (from first authenticated handler)
    void setWopiInfo(Poco::JSON::Object::Ptr wopiInfo);

    /// Get WOPI info
    Poco::JSON::Object::Ptr getWopiInfo() const;

    /// Broadcast a message to all handlers
    void broadcastMessage(const std::string& message);

    /// Broadcast a message to all handlers except the specified one.
    void broadcastExcluding(const std::string& message,
                            const std::shared_ptr<CollabSocketHandler>& exclude);

    /// Send a message to the handlers of the users who sent editing_started, except the specified
    /// one:
    void sendToEditingUsers(
        std::string const & message, std::shared_ptr<CollabSocketHandler> const & exclude);

    // The users who sent editing_started (and so edit a local copy), connected or within the grace
    // period after their connection closed without a "bye":
    LocalEditors getLocalEditors() const;

    // End the editing of the users whose grace period is over at that time:
    void endExpiredGracePeriods(std::chrono::steady_clock::time_point now);

    // When the next grace period ends, or the default value when no user is in one:
    std::chrono::steady_clock::time_point getDisconnectedEditorsExpiry() const;

    // When the next grace period of a user or of a /cool/ws session that a reload took away ends,
    // or the default value when none is in one:
    std::chrono::steady_clock::time_point getGracePeriodsExpiry() const;

    // Send those names to the /cool/ws sessions of the document:
    void sendLocalEditorsToDocument() const;

    // Ask the users who edit a local copy to edit together with the /cool/ws user of that ID and
    // name (with a switch_to_collab from that user):
    void askLocalEditorsToJoin(std::string const & userId, std::string const & username);

    /// Get JSON array of current users (excluding the specified handler)
    /// Returns JSON like: {"users": [{"id": "...", "name": "..."}, ...]}
    std::string getUserListJson(const std::shared_ptr<CollabSocketHandler>& exclude);

    /// Notify all handlers that a user joined
    /// Sends: {"type": "user_joined", "user": {"id": "...", "name": "..."}}
    void notifyUserJoined(const std::shared_ptr<CollabSocketHandler>& handler);

    /// Notify all handlers that a user left
    /// Sends: {"type": "user_left", "user": {"id": "...", "name": "..."}}
    void notifyUserLeft(const std::shared_ptr<CollabSocketHandler>& handler);

    /// Notify all handlers that a user started editing
    /// Sends: {"type": "editing_started", "user": {"id": "...", "name": "..."}}
    void notifyEditingStarted(const std::shared_ptr<CollabSocketHandler>& handler);

    /// Get the current access token for secure download URLs
    std::string getCurrentAccessToken() const;

    /// Rotate the access token (old current becomes previous, new current is generated)
    void rotateAccessToken();

    /// Check if a tag matches either the current or previous access token
    bool matchesAccessToken(const std::string& tag) const;

    /// Register a user's avatar URL for later
    /// proxying via /cool/collab/avatar.
    void registerAvatar(const std::string& userId,
                        const std::string& url);

    /// Look up registered avatar for a user.  Returns
    /// its url or empty if not registered.
    UserAvatar lookupAvatar(const std::string& userId) const;

    /// Surface a plain-COOL (/cool/ws) session as a peer in the
    /// user_list, and broadcast user_joined (plus editing_started
    /// if editing) to existing handlers.  Pushed in from
    /// DocumentBroker::addSession via a WebServerPoll callback.
    /// The avatar is the address in the user's WOPI UserExtraInfo, or empty if there is none.
    void addExternalSession(const std::string& sessionId,
                            const std::string& userId,
                            const std::string& username,
                            const std::string& avatar,
                            bool editing);

    // Broadcast editing_started for that /cool/ws session once it starts editing:
    void startExternalEditing(std::string const & sessionId);

    // Stop counting that /cool/ws session as editing once it switches to viewing (and broadcast
    // editing_stopped if no one edits any longer):
    void stopExternalEditing(std::string const & sessionId);

    /// Drop a previously-added external session and broadcast
    /// user_left.  Pushed in from DocumentBroker::removeSession.
    void removeExternalSession(const std::string& sessionId);

    // Keep the /cool/ws sessions of the document, without announcing that they leave, through the
    // reload that an upload through /cool/collab causes (so that each one that comes back within
    // the grace period takes over its entry, as the same user to the others):
    void keepExternalSessionsForReload();

    // Record the last-modified time that storage gave for an upload through /cool/collab/put:
    void addUploadedTime(std::string const & time);

    // Whether storage gave that last-modified time for one of the most recent uploads through
    // /cool/collab/put:
    bool isUploadedTime(std::string const & time) const;

    /// Append the broker state, with the state of each connected handler, to os.
    void dumpState(std::ostream& os) const;

private:
    /// Generate a unique ID for a handler
    static std::string generateHandlerId();

    /// Clean up expired weak pointers
    void cleanupExpiredHandlers();

    /// Remove the users whose grace period is over at that time from _disconnectedEditors,
    /// _editingUserIds and _announcedPages.  Called with _mutex held.
    void expireDisconnectedEditors(std::chrono::steady_clock::time_point now);

    /// Set _editingStarted from the users and /cool/ws sessions that still edit.  Called with
    /// _mutex held.
    void updateEditingStarted();

    // Remove the /cool/ws sessions that did not come back from a reload within the grace period at
    // that time, and announce that they left (called with _mutex held):
    void expireReloadingSessions(
        std::chrono::steady_clock::time_point now, std::string const & tag);

    // Send a user_left with that user JSON to every handler (called with _mutex held):
    void sendUserLeft(std::string const & userJson);
};

/// Global CollabBrokers map and mutex - follows same pattern as DocBrokers
extern std::map<std::string, std::shared_ptr<CollabBroker>> CollabBrokers;
extern std::mutex CollabBrokersMutex;

/// Find or create a CollabBroker for the given docKey.
/// Returns nullptr if shutting down.
std::shared_ptr<CollabBroker> findOrCreateCollabBroker(const std::string& docKey,
                                                        const std::string& wopiSrc);

/// Remove empty CollabBrokers (called during cleanup)
void cleanupCollabBrokers();

/// Global fetch requests map and mutex
extern std::map<std::string, CollabFetchRequest> CollabFetchRequests;
extern std::mutex CollabFetchRequestsMutex;

/// Create a fetch request and return the token.
/// The token can be used with /cool/collab/fetch?token=... endpoint.
/// The brokerTag is the broker's current access token for validation.
std::string createCollabFetchRequest(const std::string& streamUrl,
                                      bool wopiContents,
                                      const std::string& accessToken,
                                      const std::string& wopiSrc,
                                      const std::string& docKey,
                                      const std::string& brokerTag,
                                      const std::string& requestId,
                                      const std::string& stream,
                                      std::string const & handlerId);

/// Find an existing CollabBroker by docKey (returns nullptr if not found or empty)
std::shared_ptr<CollabBroker> findCollabBroker(const std::string& docKey);

// The users who edit a local copy of the document with that key (also while its CollabBroker has
// no handlers):
LocalEditors findLocalEditors(std::string const & docKey);

// The query parameters, each starting with "&", that a /cool/collab address of the document with
// that WOPISrc carries, so that a load balancer that routes by WOPISrc sends it to the server of
// the document (the WOPISrc without its own query, as for the clipboard address):
std::string collabRoutingParameters(std::string const & wopiSrc);

/// Look up and consume a fetch request by token.
/// Returns true if found and valid, fills in the request details.
bool consumeCollabFetchRequest(const std::string& token, CollabFetchRequest& request);

/// Clean up expired fetch requests
void cleanupCollabFetchRequests();

/// Global upload requests map and mutex
extern std::map<std::string, CollabUploadRequest> CollabUploadRequests;
extern std::mutex CollabUploadRequestsMutex;

/// Create an upload request and return the token.
/// The token can be used with /cool/collab/put?token=... endpoint.
std::string createCollabUploadRequest(const std::string& targetUrl,
                                       const std::string& accessToken,
                                       const std::string& wopiSrc,
                                       const std::string& docKey,
                                       const std::string& brokerTag,
                                       const std::string& requestId,
                                       std::string const & lastModifiedTime,
                                       std::string const & handlerId,
                                       bool supportsLocks);

/// Look up and consume an upload request by token.
/// Returns true if found and valid, fills in the request details.
bool consumeCollabUploadRequest(const std::string& token, CollabUploadRequest& request);

/// Clean up expired upload requests
void cleanupCollabUploadRequests();

/// Append the state of the whole /cool/collab end-point to os: every broker with its handlers,
/// and the pending fetch and upload requests.
void dumpCollabState(std::ostream& os);

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
