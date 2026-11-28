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

#if !ENABLE_WOPI
#error This file should be excluded from builds without the WOPI storage backend
#endif // !ENABLE_WOPI

#include <common/Authorization.hpp>
#include <common/StateEnum.hpp>
#include <common/TraceEvent.hpp>
#include <net/HttpRequest.hpp>
#include <net/Socket.hpp>
#include <wopi/WopiStorage.hpp>
#include <wsd/RequestDetails.hpp>

#include <Poco/JSON/Object.h>
#include <Poco/URI.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>

class CheckFileInfo : public std::enable_shared_from_this<CheckFileInfo>
{
public:
    /// The CheckFileInfo State.
    STATE_ENUM(State, None, Active, NoAnswer, Transient, Unauthorized, Fail, Pass);

    /// Create an instance with a SocketPoll and a RequestDetails instance.
    CheckFileInfo(const std::shared_ptr<TerminatingPoll>& poll, const Poco::URI& url,
                  std::function<void(CheckFileInfo&)> onFinishCallback)
        : _url(url)
        , _urlFromRedirect(false)
        , _profileZone("WopiStorage::getWOPIFileInfo", { { "url", url.toString() } })
        , _poll(poll)
        , _docKey(RequestDetails::getDocKey(url))
        , _onFinishCallback(std::move(onFinishCallback))
        , _state(State::None)
    {
        assert(_url == RequestDetails::sanitizeURI(url.toString()) && "Expected sanitized URL");

    }

    /// Returns the state of the request.
    State state() const { return _state; }

    bool completed() const { return _state != State::None && _state != State::Active; }

    /// Returns the sanitized document URL.
    const Poco::URI& url() const { return _url; }

    /// Returns our unique DocKey.
    const std::string& docKey() const { return _docKey; }

    /// Sets the credential to send to the URL this instance was made with, in place of the one in
    /// that URL. A redirect target is asked with the credential in its own URL.
    void setAuthorization(const Authorization& auth) { _auth = auth; }

    /// Returns the parsed response JSON, if any.
    Poco::JSON::Object::Ptr wopiInfo() const { return _wopiInfo; }

    /// Returns the parsed wopiInfo JSON into FileInfo.
    std::unique_ptr<WopiStorage::WOPIFileInfo> wopiFileInfo(const Poco::URI& uriPublic) const;

    /// Start the actual request.
    /// Return false if we couldn't start it.
    bool checkFileInfo(int redirectionLimit);

    /// Start the request and wait for the response.
    /// In some scenarios we can't proceed without CheckFileInfo results.
    void checkFileInfoSync(int redirectionLimit);

    std::string getSslVerifyMessage()
    {
        if (_httpSession)
            return _httpSession->getSslVerifyMessage();
        return std::string();
    }

    /// Append the request state to os, each line starting with indent.
    void dumpState(std::ostream& os, const std::string& indent = "\n  ") const;

private:
    void logPrefix(std::ostream& os) const
    {
        if (_httpSession)
        {
            os << '#' << _httpSession->getFD() << ": ";
        }
    }

    /// Parses the CheckFileInfo response and validates it.
    bool parseResponseAndValidate(const std::string& response);

    Poco::URI _url; ///< Sanitized URL to the document. Can change through redirection.
    bool _urlFromRedirect; ///< True when _url is a redirect target, not the original URL.
    /// The credential for the original URL, when it is not the one in that URL.
    std::optional<Authorization> _auth;
    ProfileZone _profileZone;
    std::shared_ptr<http::Session> _httpSession;
    std::shared_ptr<TerminatingPoll> _poll;
    const std::string _docKey; ///< Unique DocKey.
    std::function<void(CheckFileInfo&)> _onFinishCallback;
    Poco::JSON::Object::Ptr _wopiInfo;
    std::atomic<State> _state;
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
