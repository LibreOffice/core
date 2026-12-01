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

#include "LinkAccess.hpp"

#include <common/Anonymizer.hpp>
#include <common/JsonUtil.hpp>
#include <common/Log.hpp>
#include <net/HttpRequest.hpp>
#include <wsd/ClientSession.hpp>
#include <wsd/DocumentBroker.hpp>
#include <wsd/wopi/StorageConnectionManager.hpp>

#include <Poco/URI.h>

#include <sstream>

namespace StorageLinkAccess
{
bool ask(const ClientSession& session, const DocumentBroker& docBroker,
         const Poco::JSON::Object::Ptr& body, const std::string& what, Completion onAnswer)
{
    const Authorization& auth = session.getAuthorization();
    Poco::URI uri(session.getPublicUri());
    uri.setPath(uri.getPath() + "/linkaccess");
    auth.authorizeURI(uri);
    const std::string uriAnonym = Anonymizer::anonymizeUrl(uri.toString());

    // A relative URI has no host to send the question to.
    if (uri.isRelative())
    {
        LOG_WRN("Not asking for " << what << " of [" << docBroker.getDocKey()
                                  << "]: the WOPI URL [" << uriAnonym << "] is relative");
        return false;
    }

    std::ostringstream bodyStream;
    body->stringify(bodyStream);
    http::Request request = StorageConnectionManager::createHttpRequest(uri, auth);
    request.setVerb(http::Request::VERB_POST);
    request.setBody(bodyStream.str(), "application/json; charset=utf-8");

    std::shared_ptr<http::Session> httpSession = StorageConnectionManager::getWopiHttpSession(uri);
    if (!httpSession)
    {
        LOG_WRN("Not asking for " << what << " of [" << docBroker.getDocKey()
                                  << "]: no HTTP session to [" << uriAnonym << ']');
        return false;
    }

    httpSession->setFinishedHandler(
        [onAnswer](const std::shared_ptr<http::Session>& finished)
        {
            const std::shared_ptr<const http::Response> response = finished->response();
            onAnswer(response ? static_cast<unsigned>(response->statusLine().statusCode()) : 0,
                     response ? response->getBody() : std::string());
        });
    // A storage that cannot be reached gives no answer, which the question is told.
    httpSession->setConnectFailHandler(
        [onAnswer = std::move(onAnswer), uriAnonym](const std::shared_ptr<http::Session>&)
        {
            LOG_WRN("Cannot connect to [" << uriAnonym << "] to ask for linked files");
            onAnswer(0, std::string());
        });

    LOG_INF("Asking [" << uriAnonym << "] for " << what << " of [" << docBroker.getDocKey()
                       << ']');
    httpSession->asyncRequest(request, docBroker.getPoll());
    return true;
}

Poco::JSON::Object::Ptr readAnswer(const unsigned statusCode, const std::string& body)
{
    Poco::JSON::Object::Ptr object;
    if (statusCode != static_cast<unsigned>(http::StatusCode::OK))
        return object;

    if (body.size() > MaxAnswerSize)
    {
        LOG_ERR("The storage answered a question for linked files with " << body.size()
                                                                         << " bytes, too many");
        return object;
    }

    if (!JsonUtil::parseJSON(body, object))
    {
        LOG_ERR("The storage answered a question for linked files with a body that is not JSON");
        object.reset();
    }
    return object;
}

Entry findEntry(const Poco::JSON::Array::Ptr& links, const std::string& keyField,
                const std::string& key)
{
    for (std::size_t i = 0; links && i < links->size(); ++i)
    {
        const Poco::JSON::Object::Ptr candidate = JsonUtil::getObject(links, i);
        std::string answeredKey;
        if (candidate)
            JsonUtil::findJSONValue(candidate, keyField, answeredKey);
        if (!candidate || answeredKey != key)
            continue;

        int status = static_cast<int>(http::StatusCode::OK);
        JsonUtil::findJSONValue(candidate, "Status", status);
        return { candidate, status < 0 ? 0u : static_cast<unsigned>(status) };
    }
    return { Poco::JSON::Object::Ptr(), static_cast<unsigned>(http::StatusCode::NotFound) };
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
