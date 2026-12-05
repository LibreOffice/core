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

#include "RequestDetails.hpp"

#include <common/FileUtil.hpp>
#include <net/HttpRequest.hpp>
#include <net/Socket.hpp>

#include <Poco/URI.h>

#include <cstddef>
#include <functional>
#include <istream>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

class Authorization;
class CheckFileInfo;

/// Proxies file download/upload through the /cool/collab endpoint
/// using token-based authentication.
class CollabFileProxy: public std::enable_shared_from_this<CollabFileProxy>
{
public:
    CollabFileProxy(std::string id, const RequestDetails& requestDetails,
                    const std::shared_ptr<StreamSocket>& socket,
                    const std::string& wopiSrc, const std::string& accessToken);

    /// Releases a lock that the upload still holds, as after a dropped connection.
    ~CollabFileProxy();

    /// Handle a fetch request with a pre-authorized URL (from WebSocket token)
    /// This bypasses CheckFileInfo since the token already validated access.
    /// The body goes to the client with the value of each of secretFields left empty.
    void handleFetchRequest(const std::string& streamUrl, bool wopiContents,
                            const std::shared_ptr<TerminatingPoll>& poll,
                            SocketDisposition& disposition,
                            std::span<const std::string_view> secretFields = {});

    /// Handle an upload request with a pre-authorized URL (from WebSocket token)
    /// This bypasses CheckFileInfo since the token already validated access.
    void handleUploadRequest(const std::string& targetUrl, std::string const & lastModifiedTime,
                             bool supportsLocks, std::istream& message,
                             const std::shared_ptr<TerminatingPoll>& poll,
                             SocketDisposition& disposition);

private:
    inline void logPrefix(std::ostream& os) const { os << '#' << _logFD << ": "; }

    void doDownload(const std::shared_ptr<TerminatingPoll>& poll, const Poco::URI& uri,
                    Authorization const & auth, int redirectionLimit, int retriesLeft);
    void doLock(const std::shared_ptr<TerminatingPoll>& poll, const Poco::URI& uri);
    void handleLockResponse(const std::shared_ptr<TerminatingPoll>& poll, const Poco::URI& uri,
                            const std::shared_ptr<http::Session>& session);
    void doUpload(const std::shared_ptr<TerminatingPoll>& poll, const Poco::URI& uri);
    void answerUploaded(std::shared_ptr<TerminatingPoll> const & poll,
                        std::string const & wopiResponse);
    /// Unlocks the file, unless an editor on /cool/ws holds the lock, then runs afterUnlock.
    void releaseLock(std::shared_ptr<SocketPoll> const & poll,
                     std::function<void()> const & afterUnlock);
    /// Answers the client after releaseLock, when the upload locked the file.
    void answer(std::shared_ptr<TerminatingPoll> const & poll, http::StatusCode statusCode,
                std::optional<std::string> const & body = std::nullopt);
    void checkUploadOutcome(std::shared_ptr<TerminatingPoll> const & poll, Poco::URI const & uri);

    const std::string _id;
    const RequestDetails _requestDetails;
    const std::weak_ptr<StreamSocket> _socket;
    const std::string _wopiSrc;
    const std::string _accessToken;
    /// The fields of the downloaded body that hold a stored secret. The lists have static
    /// storage duration.
    std::span<const std::string_view> _secretFields;
    // The upload, in the file _uploadPath of a directory of its own that goes away with this proxy:
    std::unique_ptr<FileUtil::OwnedFile> _uploadDir;
    std::string _uploadPath;
    std::size_t _uploadSize = 0;
    std::string _uploadLastModifiedTime;
    // Whether the upload was tried again, or checked in storage, after a temporary error or no
    // answer from the host:
    bool _uploadRetried = false;
    // Tells whether an upload without a clear answer from the host is in storage:
    std::shared_ptr<CheckFileInfo> _uploadCheck;
    Poco::URI _lockUri;
    // Whether the host took the LOCK:
    bool _locked = false;
    int _logFD;
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
