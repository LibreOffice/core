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

#include "CheckFileInfo.hpp"

#include <common/Anonymizer.hpp>
#include <common/JsonUtil.hpp>
#include <common/Log.hpp>
#include <common/TraceEvent.hpp>
#include <common/Util.hpp>
#include <wopi/StorageConnectionManager.hpp>
#include <wsd/COOLWSD.hpp>
#include <wsd/ClientSession.hpp>
#include <wsd/DocumentBroker.hpp>
#include <wsd/Exceptions.hpp>
#include <wsd/RequestDetails.hpp>

void CheckFileInfo::dumpState(std::ostream& os, const std::string& indent) const
{
    os << indent << "url: " << Anonymizer::anonymizeUrl(_url.toString());
    os << indent << "urlFromRedirect: " << _urlFromRedirect;
    os << indent << "auth: " << (_auth ? "own" : "from url");
    os << indent << "httpSession: ";
    if (_httpSession)
        os << '#' << _httpSession->getFD();
    else
        os << "none";
    os << indent << "docKey: " << _docKey;
    os << indent << "state: " << name(_state.load());
    os << indent << "wopiInfo: " << (_wopiInfo ? "set" : "none");
}

bool CheckFileInfo::checkFileInfo(int redirectLimit)
{
    std::string uriAnonym = Anonymizer::anonymizeUrl(_url.toString());

    LOG_DBG("Getting info for wopi uri [" << uriAnonym << ']');
    _httpSession = StorageConnectionManager::getWopiHttpSession(_url);
    Poco::URI uri = _url;
    Authorization auth = Authorization::create(_url);
    if (_auth && !_urlFromRedirect)
    {
        // The given credential goes in the query and in the header.
        auth = *_auth;
        auth.authorizeURI(uri);
    }

    const http::Request httpRequest = StorageConnectionManager::createHttpRequest(uri, auth);

    const auto startTime = std::chrono::steady_clock::now();

    LOG_TRC("WOPI::CheckFileInfo request header for URI [" << uriAnonym << "]:\n"
                                                           << httpRequest.header());

    http::Session::FinishedCallback finishedCallback =
        [selfWeak = weak_from_this(), this, startTime,
         uriAnonym = std::move(uriAnonym), redirectLimit](const std::shared_ptr<http::Session>& session)
    {
        std::shared_ptr<CheckFileInfo> selfLifecycle = selfWeak.lock();
        if (!selfLifecycle)
            return;

        _profileZone.end(); // Finish profiling.

        if (SigUtil::getShutdownRequestFlag())
        {
            LOG_DBG("Shutdown flagged, giving up on in-flight requests");
            return;
        }

        const std::shared_ptr<const http::Response> httpResponse = session->response();
        LOG_TRC("WOPI::CheckFileInfo returned " << httpResponse->statusLine().statusCode());

        const http::StatusCode statusCode = httpResponse->statusLine().statusCode();
        if (http::isRedirectStatusCode(statusCode))
        {
            if (redirectLimit != 0)
            {
                const std::string location = httpResponse->get("Location");
                LOG_INF("WOPI::CheckFileInfo redirect to URI ["
                        << Anonymizer::anonymizeUrl(location) << "]");

                _url = RequestDetails::sanitizeURI(location);
                _urlFromRedirect = true;
                checkFileInfo(redirectLimit - 1);
                return;
            }

            LOG_WRN("WOPI::CheckFileInfo redirected too many times. Giving up on URI [" << uriAnonym
                                                                                        << ']');
        }

        std::chrono::milliseconds callDurationMs =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() -
                                                                  startTime);

        // Note: we don't log the response if obfuscation is enabled, except for failures.
        const std::string& wopiResponse = httpResponse->getBody();
        const bool failed = (httpResponse->statusLine().statusCode() != http::StatusCode::OK);
        const bool unauthorized =
            http::isUnauthorizedStatusCode(httpResponse->statusLine().statusCode());

        if (Log::isEnabled(failed ? Log::Level::ERR : Log::Level::TRC))
        {
            std::ostringstream oss;
            oss << "WOPI::CheckFileInfo returned "
                << static_cast<int>(httpResponse->statusLine().statusCode()) << ' '
                << httpResponse->statusLine().reasonPhrase() << " for URI [" << uriAnonym
                << "]. Headers: " << httpResponse->header();

            if (failed)
            {
                oss << "\tBody: [" << COOLProtocol::getAbbreviatedMessage(wopiResponse) << ']';
                LOG_ERR(oss.str());
            }
            else
            {
                LOG_TRC(oss.str());
            }
        }

        if (failed)
        {
            // Getting no answer is not the same as getting one we don't like.
            // A host that is merely slow may well answer the next request, so
            // callers can retry where they could not retry a refusal. A connection
            // dropped before the answer arrived (State::Error, which covers a
            // reset, an early EOF and a reply we couldn't parse) tells us exactly
            // as little as one that never came, so it belongs here too. But once
            // the status line has arrived the host has answered, even if the
            // connection breaks after it, and its status says how.
            const bool gotStatus = httpResponse->statusLine().statusCategory() !=
                                   http::StatusLine::StatusCodeClass::Invalid;
            if (!gotStatus && (httpResponse->state() == http::Response::State::Timeout ||
                               httpResponse->state() == http::Response::State::Error))
            {
                _state = State::NoAnswer;
                LOG_ERR("No answer to CheckFileInfo [" << uriAnonym
                                                       << "]: " << httpResponse->state());
            }
            else if (http::isTransientStatusCode(statusCode))
            {
                _state = State::Transient;
                LOG_ERR("Transient failure of CheckFileInfo [" << uriAnonym << "]: " << statusCode);
            }
            else if (unauthorized)
            {
                _state = State::Unauthorized;
                LOG_ERR("Access denied to CheckFileInfo [" << uriAnonym << ']');
            }
            else
            {
                _state = State::Fail;
                LOG_ERR("Failed CheckFileInfo [" << uriAnonym << ']');
            }
        }
        else
        {
            if (parseResponseAndValidate(wopiResponse))
            {
                LOG_DBG("WOPI::CheckFileInfo ("
                        << callDurationMs
                        << "): " << (Anonymizer::enabled() ? "obfuscated" : wopiResponse));

                _state = State::Pass;
            }
            else
            {
                _state = State::Fail;

                LOG_ERR("WOPI::CheckFileInfo ("
                        << callDurationMs
                        << ") failed or no valid JSON payload returned. Access denied. "
                           "Original response: ["
                        << COOLProtocol::getAbbreviatedMessage(wopiResponse) << ']');
            }
        }

        if (_onFinishCallback)
        {
            _onFinishCallback(*this);
        }
    };

    _httpSession->setFinishedHandler(std::move(finishedCallback));

    http::Session::ConnectFailCallback connectFailCallback =
        [selfWeak = weak_from_this(), this](const std::shared_ptr<http::Session>& httpSession)
    {
        std::shared_ptr<CheckFileInfo> selfLifecycle = selfWeak.lock();
        if (!selfLifecycle)
            return;

        // None of the host's addresses is allowed, so asking again cannot succeed.
        if (httpSession->connectionResult() == net::AsyncConnectResult::AddressNotAllowed)
        {
            _state = State::Fail;
            LOG_ERR("CheckFileInfo host has no allowed address");

            if (_onFinishCallback)
                _onFinishCallback(*this);
            return;
        }

        // We never reached the host - it is down, unresolvable, or refusing
        // connections. That is no more an answer about this document, or about
        // this user's access to it, than a request that timed out in flight.
        _state = State::NoAnswer;
        LOG_ERR("Failed to start an async CheckFileInfo request");

        if (_onFinishCallback)
        {
            _onFinishCallback(*this);
        }
    };

    _httpSession->setConnectFailHandler(std::move(connectFailCallback));

    // We're in business.
    _state = State::Active;

    // Run the CheckFileInfo request on the WebServer Poll.
    return _httpSession->asyncRequest(httpRequest, _poll);
}

void CheckFileInfo::checkFileInfoSync(int redirectionLimit)
{
    checkFileInfo(redirectionLimit);

    assert(_poll);

    std::chrono::steady_clock::time_point deadline =
        std::chrono::steady_clock::now() +
        std::chrono::seconds(30); // hmm ?
    while (!completed())
    {
        const auto now = std::chrono::steady_clock::now();
        if (now > deadline)
        {
            LOG_WRN("timed out waiting for CheckFileInfo");
            break;
        }
        _poll->poll(std::chrono::duration_cast<
                    std::chrono::microseconds>(deadline - now));
    }
}

bool CheckFileInfo::parseResponseAndValidate(const std::string& response)
{
    if (JsonUtil::parseJSON(response, _wopiInfo))
    {
        // Validate the filename is sane.
        std::string filename;
        if (JsonUtil::findJSONValue(_wopiInfo, "BaseFileName", filename) &&
            filename.find_first_of('/') == std::string::npos)
        {
            return true; // We're good.
        }

        LOG_ERR("BaseFileName should be the name of the file without a path, but is: [" << filename
                                                                                        << ']');
    }

    _wopiInfo.reset(); // Clear the parsed JSON, if any.
    return false;
}

std::unique_ptr<WopiStorage::WOPIFileInfo>
CheckFileInfo::wopiFileInfo(const Poco::URI& uriPublic) const
{
    std::unique_ptr<WopiStorage::WOPIFileInfo> wopiFileInfo;
    if (_wopiInfo)
    {
        std::size_t size = 0;
        std::string filename;
        std::string ownerId;
        std::string modifiedTime;

        JsonUtil::findJSONValue(_wopiInfo, "Size", size);
        JsonUtil::findJSONValue(_wopiInfo, "OwnerId", ownerId);
        JsonUtil::findJSONValue(_wopiInfo, "BaseFileName", filename);
        JsonUtil::findJSONValue(_wopiInfo, "LastModifiedTime", modifiedTime);

        if (!modifiedTime.empty() && !Util::isIso8601(modifiedTime))
            LOG_WRN("CheckFileInfo returned a LastModifiedTime ["
                    << modifiedTime
                    << "] that is not an ISO 8601 timestamp in UTC. Expected the WOPI round-trip "
                       "form such as 2009-06-15T13:45:30.0000000Z, with the Z marking UTC. A time "
                       "zone offset is not accepted");

        assert(filename.find_first_of('/') == std::string::npos &&
               "Invalid BaseFileName, which had passed prior validation");

        Poco::JSON::Object::Ptr wopiInfo = _wopiInfo;
        wopiFileInfo = std::make_unique<WopiStorage::WOPIFileInfo>(
            StorageBase::FileInfo(size, std::move(filename), std::move(ownerId),
                                  std::move(modifiedTime)), wopiInfo, uriPublic);
    }

    return wopiFileInfo;
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
