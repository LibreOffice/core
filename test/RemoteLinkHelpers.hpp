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

#include <common/Uri.hpp>
#include <helpers.hpp>
#include <net/HttpRequest.hpp>

#include <Poco/JSON/Object.h>

#include <chrono>
#include <functional>
#include <memory>
#include <sstream>
#include <string>

namespace helpers
{
/// Registers a remote link of the document over POST /cool/links, the way a storage does it for
/// a user: the access token the user opened the document with authorizes the request, and the
/// link names the remote document, the token to reach it, when it was last modified and the
/// persistent link the pages of the document record for it, which is the WOPISrc itself when
/// the test names none. The server's answer is awaited on the given poll, and the status it
/// answered with is handed to onDone, 0 when the server could not be reached.
inline void registerRemoteLink(const std::shared_ptr<SocketPoll>& poll,
                               const std::string& documentWopiSrc,
                               const std::string& documentAccessToken,
                               const std::string& remoteWopiSrc,
                               const std::string& remoteAccessToken,
                               std::function<void(unsigned)> onDone,
                               const std::string& lastModifiedTime = std::string(),
                               const std::string& persistentLink = std::string())
{
    Poco::JSON::Object::Ptr link = new Poco::JSON::Object();
    link->set("WOPISrc", remoteWopiSrc);
    link->set("AccessToken", remoteAccessToken);
    if (!lastModifiedTime.empty())
        link->set("LastModifiedTime", lastModifiedTime);
    link->set("PersistentLink", persistentLink.empty() ? remoteWopiSrc : persistentLink);

    Poco::JSON::Object::Ptr body = new Poco::JSON::Object();
    body->set("AccessToken", documentAccessToken);
    body->set("Link", link);
    std::ostringstream bodyStream;
    body->stringify(bodyStream);

    http::Request request("/cool/links?WOPISrc=" + Uri::encode(documentWopiSrc),
                          http::Request::VERB_POST);
    request.setBody(bodyStream.str(), "application/json");

    auto session = http::Session::create(helpers::getTestServerURI());
    session->setTimeout(std::chrono::seconds(10));
    session->setFinishedHandler(
        [onDone](const std::shared_ptr<http::Session>& finishedSession)
        {
            const std::shared_ptr<const http::Response> response = finishedSession->response();
            onDone(response ? static_cast<unsigned>(response->statusLine().statusCode()) : 0);
        });
    session->setConnectFailHandler([onDone](const std::shared_ptr<http::Session>&) { onDone(0); });
    session->asyncRequest(request, poll);
}
} // namespace helpers

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
