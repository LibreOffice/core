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

#include "RemoteLinks.hpp"

#include <common/Anonymizer.hpp>
#include <common/ConfigUtil.hpp>
#include <common/JsonUtil.hpp>
#include <common/Log.hpp>
#include <common/Protocol.hpp>
#include <common/SigUtil.hpp>
#include <common/StringVector.hpp>
#include <common/Unit.hpp>
#include <common/Uri.hpp>
#include <net/HttpRequest.hpp>
#include <wsd/ClientSession.hpp>
#include <wsd/DocumentBroker.hpp>
#include <wsd/HostUtil.hpp>
#include <wsd/RemoteDocumentBroker.hpp>
#include <wsd/RemoteLinkPrefetcher.hpp>
#include <wsd/RequestDetails.hpp>
#include <wsd/wopi/StorageConnectionManager.hpp>

#include <Poco/JSON/Array.h>
#include <Poco/JSON/Object.h>
#include <Poco/URI.h>

#include <algorithm>
#include <sstream>

void RemoteLinks::setSource(DocumentBroker& docBroker, const RemoteLink& link)
{
    docBroker.assertCorrectThread();

    if (!recordSource(docBroker, link))
        return;

    if (!link.persistentLink.empty())
        askViewsForListedSources(docBroker, { link.persistentLink });
    refreshAllViews(docBroker);
}

void RemoteLinks::setSources(DocumentBroker& docBroker,
                             const std::vector<RemoteLinkRegistration>& links)
{
    docBroker.assertCorrectThread();

    std::vector<std::string> persistentLinks;
    bool recorded = false;
    for (const RemoteLinkRegistration& link : links)
    {
        if (!recordSource(docBroker, link))
            continue;

        recorded = true;
        if (!link.persistentLink.empty())
            persistentLinks.push_back(link.persistentLink);
    }

    if (!recorded)
        return;

    askViewsForListedSources(docBroker, persistentLinks);
    refreshAllViews(docBroker);
}

bool RemoteLinks::recordSource(DocumentBroker& docBroker, const RemoteLink& link)
{
    // Key by the docKey, so encoded and decoded spellings of the same
    // WOPISrc resolve to one source.
    try
    {
        const std::string docKey = RequestDetails::getDocKey(link.wopiSrc);

        // A view reaches a remote link by its persistent link alone, so a document that is
        // not recorded yet is recorded with one.
        if (link.persistentLink.empty() && _entries.find(docKey) == _entries.end())
        {
            LOG_WRN("Ignoring the remote link [" << Anonymizer::anonymizeUrl(link.wopiSrc)
                                                 << "] of [" << docBroker.getDocKey()
                                                 << "]: it names no persistent link");
            return false;
        }

        // The entry keeps the WOPISrc without its query parameters.
        RemoteLink& entry = _entries[docKey];
        entry.wopiSrc = link.wopiSrc.substr(0, link.wopiSrc.find('?'));
        entry.lastModifiedTime = link.lastModifiedTime;
        // A report that names no document leaves the name it is known by as it is, so a later
        // report of the time alone keeps the name the integrator gave it.
        if (!link.name.empty())
            entry.name = link.name;

        // The pages that store a persistent link come from one document, so the link moves to
        // the remote link reported for it and leaves any other.
        if (!link.persistentLink.empty())
        {
            bool moved = false;
            for (auto& it : _entries)
            {
                if (it.first != docKey && it.second.persistentLink == link.persistentLink)
                {
                    it.second.persistentLink.clear();
                    moved = true;
                }
            }
            entry.persistentLink = link.persistentLink;

            // What a view's storage answered for the persistent link was about the document it
            // stood for before, so a view with no token for the new document asks again.
            if (moved)
            {
                for (auto& itView : _views)
                {
                    View& view = itView.second;
                    const auto itAccess = view.linkAccess.find(link.persistentLink);
                    if (itAccess != view.linkAccess.end() &&
                        itAccess->second != LinkAccess::Pending &&
                        view.tokens.find(docKey) == view.tokens.end())
                        view.linkAccess.erase(itAccess);
                }
            }
        }

        return true;
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Ignoring the invalid remote link WOPISrc ["
                << Anonymizer::anonymizeUrl(link.wopiSrc) << "]: " << exc.what());
        return false;
    }
}

bool RemoteLinks::removeSource(DocumentBroker& docBroker, const std::string& persistentLink)
{
    docBroker.assertCorrectThread();

    const std::string linkAnonym = Anonymizer::anonymize(persistentLink);
    const auto itEntry = persistentLink.empty() ? _entries.end() : findListed(persistentLink);
    if (itEntry == _entries.end())
    {
        LOG_INF("No remote link of [" << docBroker.getDocKey() << "] is bound to ["
                                      << linkAnonym << ']');
        return false;
    }

    const std::string docKey = itEntry->first;
    const std::string wopiSrc = itEntry->second.wopiSrc;
    _entries.erase(itEntry);

    // The document is gone for every view, so the live links to it go down and the tokens that
    // opened them go with it.
    for (auto& itView : _views)
    {
        itView.second.linkAccess.erase(persistentLink);
        const auto itSubscription = itView.second.subscriptions.find(docKey);
        if (itSubscription != itView.second.subscriptions.end())
        {
            if (RemoteDocumentBroker::isInitialized())
                RemoteDocumentBroker::instance().unsubscribeAsync(
                    itSubscription->second.wopiSrc, itSubscription->second.accessToken,
                    docBroker.getDocKey(), itView.first);
            itView.second.subscriptions.erase(itSubscription);
        }
        itView.second.tokens.erase(docKey);
    }

    LOG_INF("Dropped the remote link [" << Anonymizer::anonymizeUrl(wopiSrc) << "] bound to ["
                                        << linkAnonym << "] of [" << docBroker.getDocKey()
                                        << ']');
    refreshAllViews(docBroker);
    return true;
}

void RemoteLinks::setNamedSources(DocumentBroker& docBroker, std::vector<std::string> names,
                                  std::map<std::string, std::string> displayNames,
                                  std::set<std::string> keptOnly)
{
    docBroker.assertCorrectThread();

    if (!RemoteDocumentBroker::isEnabled())
        return;

    const bool firstReport = !_namedSourcesKnown;
    _namedSourcesKnown = true;
    if (!firstReport && names == _namedSources && displayNames == _namedSourceNames &&
        keptOnly == _keptOnlySources)
        return;

    _namedSources = std::move(names);
    _namedSourceNames = std::move(displayNames);
    _keptOnlySources = std::move(keptOnly);

    for (auto& itView : _views)
    {
        std::map<std::string, LinkAccess>& linkAccess = itView.second.linkAccess;
        for (auto it = linkAccess.begin(); it != linkAccess.end();)
        {
            // The question for the storage's own links keeps its record while it is in flight,
            // so its answer is taken when it comes.
            const bool pendingDefaults = it->first == RemoteLink::DefaultsPersistentLink &&
                                         it->second == LinkAccess::Pending;
            if (!pendingDefaults && !isNamed(it->first) && !isListed(it->first))
                it = linkAccess.erase(it);
            else
                ++it;
        }
    }

    resolveUnlistedSources(docBroker);
    refreshAllViews(docBroker);
}

bool RemoteLinks::forgetKeptSource(DocumentBroker& docBroker, const std::string& persistentLink)
{
    docBroker.assertCorrectThread();

    if (_keptOnlySources.erase(persistentLink) == 0)
        return false;

    std::erase(_namedSources, persistentLink);
    _namedSourceNames.erase(persistentLink);
    for (auto& itView : _views)
        itView.second.linkAccess.erase(persistentLink);

    refreshAllViews(docBroker);
    return true;
}

void RemoteLinks::setViewToken(DocumentBroker& docBroker, const std::string& tag,
                                    const std::string& wopiSrc, const std::string& accessToken)
{
    docBroker.assertCorrectThread();

    try
    {
        const std::string docKey = RequestDetails::getDocKey(wopiSrc);
        _views[tag].tokens[docKey] = accessToken;
        // The token shows in the view's list once the source is listed.
        if (_entries.find(docKey) != _entries.end())
            refreshView(docBroker, tag);
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Ignoring the access token for the invalid remote link WOPISrc ["
                << Anonymizer::anonymizeUrl(wopiSrc) << "]: " << exc.what());
    }
}

void RemoteLinks::enableViewLinkAccess(DocumentBroker& docBroker, const std::string& tag)
{
    docBroker.assertCorrectThread();

    if (!RemoteDocumentBroker::isEnabled())
        return;

    _views[tag].supportsLinkAccess = true;
    resolveUnlistedSources(docBroker, tag);
}

void RemoteLinks::resolveUnlistedSources(DocumentBroker& docBroker)
{
    std::vector<std::string> tags;
    tags.reserve(_views.size());
    for (const auto& itView : _views)
        tags.push_back(itView.first);

    for (const std::string& tag : tags)
        resolveUnlistedSources(docBroker, tag);
}

void RemoteLinks::resolveUnlistedSources(DocumentBroker& docBroker, const std::string& tag)
{
    const auto itView = _views.find(tag);
    if (itView == _views.end() || !itView->second.supportsLinkAccess)
        return;

    // The sources the view finds on the document are asked once
    if (itView->second.askedOnLoad || !_namedSourcesKnown)
        return;

    itView->second.askedOnLoad = true;

    std::vector<std::string> toAsk;
    for (const std::string& name : _namedSources)
    {
        // A source this view can already read needs no question
        const auto itEntry = findListed(name);
        if (itEntry != _entries.end() &&
            itView->second.tokens.find(itEntry->first) != itView->second.tokens.end())
            continue;
        if (itView->second.linkAccess.find(name) != itView->second.linkAccess.end())
            continue;
        if (name == RemoteLink::DefaultsPersistentLink)
            continue;

        toAsk.push_back(name);
    }

    // A source another view added is listed for every view, and this view reads it only with a
    // token of its own, which the storage gives when this user may read the source
    for (const auto& itEntry : _entries)
    {
        if (needsListedSource(itView->second, itEntry.first, itEntry.second.persistentLink))
            toAsk.push_back(itEntry.second.persistentLink);
    }

    // The same request asks for the links the storage adds for the user on its own
    toAsk.push_back(RemoteLink::DefaultsPersistentLink);
    requestLinkAccess(docBroker, tag, std::move(toAsk));

    refreshView(docBroker, tag);
}

bool RemoteLinks::needsListedSource(const View& view, const std::string& docKey,
                                    const std::string& persistentLink) const
{
    return !persistentLink.empty() && persistentLink != RemoteLink::DefaultsPersistentLink &&
           !isNamed(persistentLink) && view.tokens.find(docKey) == view.tokens.end() &&
           view.linkAccess.find(persistentLink) == view.linkAccess.end();
}

void RemoteLinks::askViewsForListedSources(DocumentBroker& docBroker,
                                           const std::vector<std::string>& persistentLinks)
{
    // A view that has not asked on load yet asks for the sources with the rest then, and a
    // view that may not change the document asks for none.
    std::vector<std::pair<std::string, std::vector<std::string>>> questions;
    for (const auto& itView : _views)
    {
        if (!itView.second.supportsLinkAccess || !itView.second.askedOnLoad)
            continue;

        const std::shared_ptr<ClientSession> session = docBroker.findSession(itView.first);
        if (!session || !session->canChangeDocument())
            continue;

        std::vector<std::string> toAsk;
        for (const std::string& persistentLink : persistentLinks)
        {
            const auto itEntry = findListed(persistentLink);
            if (itEntry != _entries.end() &&
                needsListedSource(itView.second, itEntry->first, persistentLink) &&
                std::find(toAsk.begin(), toAsk.end(), persistentLink) == toAsk.end())
                toAsk.push_back(persistentLink);
        }

        if (!toAsk.empty())
            questions.emplace_back(itView.first, std::move(toAsk));
    }

    for (auto& question : questions)
        requestLinkAccess(docBroker, question.first, std::move(question.second));
}

void RemoteLinks::resolveSource(DocumentBroker& docBroker, const std::string& tag,
                                const std::string& persistentLink)
{
    docBroker.assertCorrectThread();

    const auto itView = _views.find(tag);
    if (itView == _views.end() || !itView->second.supportsLinkAccess)
        return;

    // Only a source the document names or a remote link stands for is asked for, and only once
    // at a time: the answer to the question in flight is the answer to this one.
    if (!isNamed(persistentLink) && !isListed(persistentLink))
    {
        LOG_WRN("Not asking view [" << tag << "] for a source of [" << docBroker.getDocKey()
                                    << "] that the document does not name or list");
        return;
    }

    const auto itAccess = itView->second.linkAccess.find(persistentLink);
    if (itAccess != itView->second.linkAccess.end() && itAccess->second == LinkAccess::Pending)
        return;

    requestLinkAccess(docBroker, tag, { persistentLink });
    refreshView(docBroker, tag);
}

void RemoteLinks::requestLinkAccess(DocumentBroker& docBroker, const std::string& tag,
                                    std::vector<std::string> persistentLinks)
{
    if (persistentLinks.empty())
        return;

    View& view = _views[tag];
    const std::shared_ptr<ClientSession> session = docBroker.findSession(tag);
    if (!session)
        return;

    // The storage's answer names the document behind a source for every view, so only a view
    // that may change the document asks.
    if (!session->canChangeDocument())
    {
        LOG_INF("Not asking for the " << persistentLinks.size() << " sources of ["
                                      << docBroker.getDocKey() << "] for view [" << tag
                                      << "]: it may not change the document");
        return;
    }

    const auto markAll = [&view, &persistentLinks](const LinkAccess access)
    {
        for (const std::string& persistentLink : persistentLinks)
            view.linkAccess[persistentLink] = access;
    };

    // The question goes to the storage of this document.
    // Is authorized the way every other WOPI request of this view is.
    const Authorization& auth = session->getAuthorization();
    Poco::URI uri(session->getPublicUri());
    uri.setPath(uri.getPath() + "/linkaccess");
    auth.authorizeURI(uri);

    const std::string uriAnonym = Anonymizer::anonymizeUrl(uri.toString());
    const std::string linkAnonym = Anonymizer::anonymize(persistentLinks.front());

    // A relative URI has no host to send the request to.
    if (uri.isRelative())
    {
        LOG_WRN("Not asking for the " << persistentLinks.size() << " sources from [" << linkAnonym
                                      << "] of [" << docBroker.getDocKey() << "]: the WOPI URL ["
                                      << uriAnonym << "] is relative");
        markAll(LinkAccess::Failed);
        return;
    }

    // The first source is named on its own too, so a storage that answers for one source at a
    // time answers for that one.
    Poco::JSON::Object::Ptr body = new Poco::JSON::Object();
    body->set("PersistentLink", persistentLinks.front());
    Poco::JSON::Array::Ptr links = new Poco::JSON::Array();
    for (const std::string& persistentLink : persistentLinks)
        links->add(persistentLink);
    body->set("PersistentLinks", links);
    std::ostringstream bodyStream;
    body->stringify(bodyStream);

    http::Request request = StorageConnectionManager::createHttpRequest(uri, auth);
    request.setVerb(http::Request::VERB_POST);
    request.setBody(bodyStream.str(), "application/json; charset=utf-8");

    std::shared_ptr<http::Session> httpSession = StorageConnectionManager::getWopiHttpSession(uri);
    if (!httpSession)
    {
        LOG_WRN("Not asking for the " << persistentLinks.size() << " sources from [" << linkAnonym
                                      << "] of [" << docBroker.getDocKey()
                                      << "]: no HTTP session to [" << uriAnonym << ']');
        markAll(LinkAccess::Failed);
        return;
    }

    std::weak_ptr<DocumentBroker> weakBroker = docBroker.weak_from_this();
    const auto complete =
        [weakBroker, tag, persistentLinks](unsigned statusCode, const std::string& answer)
    {
        if (SigUtil::getShutdownRequestFlag())
            return;

        const std::shared_ptr<DocumentBroker> broker = weakBroker.lock();
        if (!broker || broker->isMarkedToDestroy())
            return;

        broker->completeRemoteDocumentLinkAccess(tag, persistentLinks, statusCode, answer);
    };
    httpSession->setFinishedHandler(
        [complete](const std::shared_ptr<http::Session>& finishedSession)
        {
            const std::shared_ptr<const http::Response> response = finishedSession->response();
            complete(response ? static_cast<unsigned>(response->statusLine().statusCode()) : 0,
                     response ? response->getBody() : std::string());
        });
    httpSession->setConnectFailHandler([complete](const std::shared_ptr<http::Session>&)
                                       { complete(0, std::string()); });

    markAll(LinkAccess::Pending);
    LOG_INF("Asking [" << uriAnonym << "] for " << persistentLinks.size() << " sources from ["
                       << linkAnonym << "] of [" << docBroker.getDocKey() << "] for view [" << tag
                       << ']');
    httpSession->asyncRequest(request, docBroker.getPoll());
}

void RemoteLinks::completeLinkAccess(DocumentBroker& docBroker, const std::string& tag,
                                     const std::vector<std::string>& persistentLinks,
                                     const unsigned statusCode, const std::string& body)
{
    docBroker.assertCorrectThread();

    const auto itView = _views.find(tag);
    if (itView == _views.end())
        return;

    // A source dropped while the question was in flight has no answer to take.
    std::vector<std::string> asked;
    for (const std::string& persistentLink : persistentLinks)
    {
        const auto itAccess = itView->second.linkAccess.find(persistentLink);
        if (itAccess != itView->second.linkAccess.end() && itAccess->second == LinkAccess::Pending)
            asked.push_back(persistentLink);
    }
    if (asked.empty())
        return;

    const bool askedDefaults =
        std::find(asked.begin(), asked.end(), RemoteLink::DefaultsPersistentLink) != asked.end();
    const auto forgetDefaults = [this, &tag]
    {
        const auto it = _views.find(tag);
        if (it != _views.end())
            it->second.linkAccess.erase(RemoteLink::DefaultsPersistentLink);
    };

    // Only a 200 answer carries a body to read; any other status is the whole answer.
    constexpr std::size_t MaxAnswerSize = 256 * 1024;
    Poco::JSON::Object::Ptr object;
    if (statusCode == static_cast<unsigned>(http::StatusCode::OK))
    {
        if (body.size() > MaxAnswerSize)
        {
            LOG_ERR("The storage answered the question for " << asked.size() << " sources of ["
                                                             << docBroker.getDocKey() << "] with "
                                                             << body.size() << " bytes, too many");
        }
        else if (!JsonUtil::parseJSON(body, object))
        {
            LOG_ERR("The storage answered the question for " << asked.size() << " sources of ["
                                                             << docBroker.getDocKey()
                                                             << "] with a body that is not JSON");
        }
    }

    // A Links array answers for every source asked for. Each entry names its source in
    // PersistentLink and carries a Status, 200 when absent; a source without an entry is one
    // the storage knows no document for.
    const Poco::JSON::Array::Ptr links = object ? object->getArray("Links") : nullptr;
    if (links)
    {
        for (const std::string& persistentLink : asked)
        {
            if (persistentLink == RemoteLink::DefaultsPersistentLink)
                continue;

            unsigned entryStatus = static_cast<unsigned>(http::StatusCode::NotFound);
            Poco::JSON::Object::Ptr entry;
            for (std::size_t i = 0; i < links->size(); ++i)
            {
                const Poco::JSON::Object::Ptr candidate = links->getObject(i);
                std::string answeredLink;
                if (candidate)
                    JsonUtil::findJSONValue(candidate, "PersistentLink", answeredLink);
                if (answeredLink != persistentLink)
                    continue;

                entry = candidate;
                int status = static_cast<int>(http::StatusCode::OK);
                JsonUtil::findJSONValue(entry, "Status", status);
                entryStatus = status < 0 ? 0 : static_cast<unsigned>(status);
                break;
            }

            applyLinkAccessAnswer(docBroker, tag, persistentLink, entryStatus, entry);
        }

        // The entries for persistent links added by the storage itself
        if (askedDefaults)
        {
            for (std::size_t i = 0; i < links->size(); ++i)
            {
                const Poco::JSON::Object::Ptr candidate = links->getObject(i);
                std::string answeredLink;
                if (candidate)
                    JsonUtil::findJSONValue(candidate, "PersistentLink", answeredLink);
                if (!candidate ||
                    (answeredLink != RemoteLink::DefaultsPersistentLink &&
                     std::find(asked.begin(), asked.end(), answeredLink) != asked.end()))
                    continue;

                addLinkFromStorage(docBroker, tag, candidate);
            }

            forgetDefaults();
        }

        refreshView(docBroker, tag);
        return;
    }

    // Any other answer is for the first source alone (old single-item API)
    if (asked.front() == RemoteLink::DefaultsPersistentLink)
    {
        if (statusCode == static_cast<unsigned>(http::StatusCode::OK) && object)
            addLinkFromStorage(docBroker, tag, object);
        forgetDefaults();
    }
    else
        applyLinkAccessAnswer(docBroker, tag, asked.front(), statusCode, object);
    if (asked.size() > 1)
        requestLinkAccess(docBroker, tag, std::vector<std::string>(asked.begin() + 1, asked.end()));

    refreshView(docBroker, tag);
}

void RemoteLinks::applyLinkAccessAnswer(DocumentBroker& docBroker, const std::string& tag,
                                        const std::string& persistentLink,
                                        const unsigned statusCode,
                                        const Poco::JSON::Object::Ptr& answer)
{
    const auto itView = _views.find(tag);
    if (itView == _views.end())
        return;

    const auto itAccess = itView->second.linkAccess.find(persistentLink);
    if (itAccess == itView->second.linkAccess.end() || itAccess->second != LinkAccess::Pending)
        return;

    const std::string linkAnonym = Anonymizer::anonymize(persistentLink);

    if (statusCode == static_cast<unsigned>(http::StatusCode::NotFound))
    {
        LOG_INF("The storage knows no document for the source ["
                                << linkAnonym << "] of [" << docBroker.getDocKey() << ']');
        itAccess->second = LinkAccess::NotFound;
        return;
    }

    if (statusCode == static_cast<unsigned>(http::StatusCode::Unauthorized) ||
        statusCode == static_cast<unsigned>(http::StatusCode::Forbidden))
    {
        LOG_INF("The storage denies view [" << tag << "] the source ["
                                << linkAnonym << "] of [" << docBroker.getDocKey() << ']');
        itAccess->second = LinkAccess::Denied;
        return;
    }

    if (statusCode != static_cast<unsigned>(http::StatusCode::OK))
    {
        LOG_WRN("The storage answered the question for the source ["
                                << linkAnonym << "] of [" << docBroker.getDocKey()
                                << "] with status " << statusCode);
        itAccess->second = LinkAccess::Failed;
        return;
    }

    if (!answer)
    {
        LOG_ERR("The storage answered the question for the source ["
                                << linkAnonym << "] of [" << docBroker.getDocKey()
                                << "] with a body that is not a link");
        itAccess->second = LinkAccess::Failed;
        return;
    }

    RemoteLinkRegistration link;
    link.readFrom(answer);

    std::string reason;
    if (link.wopiSrc.empty() || link.accessToken.empty())
        reason = "names no document or no token";
    else if (!link.persistentLink.empty() && link.persistentLink != persistentLink)
        reason = "answers for another persistent link";
    else
        reason = linkProblem(docBroker, link);

    // A source the document does not name stands for the document another view added, and
    // the answer of this view's storage gives this view a token for that same document. The
    // document's own pages name a source, so for a named one the answer says which document
    // the source is.
    if (reason.empty() && !isNamed(persistentLink))
    {
        const auto itListed = findListed(persistentLink);
        if (itListed != _entries.end() &&
            RequestDetails::getDocKey(link.wopiSrc) != itListed->first)
            reason = "names another document than the one listed for the source";
    }

    if (!reason.empty())
    {
        LOG_ERR("The storage answered the question for the source ["
                                << linkAnonym << "] of [" << docBroker.getDocKey()
                                << "] with a link that " << reason);
        itAccess->second = LinkAccess::Failed;
        return;
    }

    itAccess->second = LinkAccess::Resolved;
    LOG_INF("The storage named [" << Anonymizer::anonymizeUrl(link.wopiSrc) << "] for the source ["
                                  << linkAnonym << "] of [" << docBroker.getDocKey()
                                  << "] for view [" << tag << ']');

    // The token is this view's own, and the document stands for the source asked for, for
    // every view. The token is recorded first, so the list this view gets for the new source
    // names the document from the start.
    link.persistentLink = persistentLink;
    setViewToken(docBroker, tag, link.wopiSrc, link.accessToken);
    setSource(docBroker, link);
}

void RemoteLinks::addLinkFromStorage(DocumentBroker& docBroker, const std::string& tag,
                                     const Poco::JSON::Object::Ptr& entry)
{
    RemoteLinkRegistration link;
    link.readFrom(entry);

    // The persistent link of the entry is what the slides store once a page is read from the
    // file, so the entry needs one of its own, not the name the request asked with.
    std::string reason;
    if (link.persistentLink == RemoteLink::DefaultsPersistentLink)
        reason = "names DEFAULTS in place of a persistent link of its own";
    else if (!RemoteLink::isValidPersistentLink(link.persistentLink))
        reason = "names a persistent link of an unexpected syntax";
    else if (!link.isComplete())
        reason = "names no document, no token or no persistent link";
    else
        reason = linkProblem(docBroker, link);

    if (!reason.empty())
    {
        LOG_ERR("The storage added a link for view [" << tag << "] of [" << docBroker.getDocKey()
                                                      << "] that " << reason);
        return;
    }

    LOG_INF("The storage added [" << Anonymizer::anonymizeUrl(link.wopiSrc) << "] as ["
                                  << Anonymizer::anonymize(link.persistentLink) << "] of ["
                                  << docBroker.getDocKey() << "] for view [" << tag << ']');

    // The token is this view's own, and the document stands for its persistent link for every
    // view. The token is recorded first, so the list this view gets for the new source names
    // the document from the start.
    setViewToken(docBroker, tag, link.wopiSrc, link.accessToken);
    setSource(docBroker, link);
}

std::string RemoteLinks::linkProblem(const DocumentBroker& docBroker,
                                     const RemoteLinkRegistration& link)
{
    if (!HostUtil::allowedWopiUrl(link.wopiSrc))
        return "names a document on a host that is not allowed";

    try
    {
        if (RequestDetails::getDocKey(link.wopiSrc) == docBroker.getDocKey())
            return "names this document itself";
    }
    catch (const std::exception& exc)
    {
        return std::string("names an invalid document: ") + exc.what();
    }

    return std::string();
}

void RemoteLinks::handleSubscribe(DocumentBroker& docBroker, const std::string& tag,
                                  const std::string& persistentLink, const bool subscribe)
{
    docBroker.assertCorrectThread();

    const std::string linkAnonym = Anonymizer::anonymize(persistentLink);

    LOG_INF("Remote document " << (subscribe ? "subscribe" : "unsubscribe") << " by view ["
                               << tag << "] to [" << linkAnonym << ']');

    if (!RemoteDocumentBroker::isEnabled() || !RemoteDocumentBroker::isInitialized())
    {
        LOG_ERR("Remote document subscribe by view [" << tag
                                                      << "] rejected: remote_links is disabled");
        sendError(docBroker, tag, persistentLink, "disabled");
        return;
    }

    // A view names the remote document by its persistent link, and the address it is reached
    // at is the one the remote link records.
    const auto itEntry = findListed(persistentLink);
    if (itEntry == _entries.end())
    {
        LOG_WRN("Remote document subscribe by view [" << tag << "] rejected: no remote link of ["
                                                      << docBroker.getDocKey() << "] is bound to ["
                                                      << linkAnonym << ']');
        sendError(docBroker, tag, persistentLink, "notfound");
        return;
    }

    const std::string remoteDocKey = itEntry->first;
    const std::string wopiSrc = itEntry->second.wopiSrc;

    if (subscribe && !HostUtil::allowedWopiUrl(wopiSrc))
    {
        LOG_WRN("Remote document [" << Anonymizer::anonymizeUrl(wopiSrc)
                                    << "] is not on an allowed WOPI host");
        sendError(docBroker, tag, persistentLink, "hostnotallowed");
        return;
    }

    View& view = _views[tag];

    if (!subscribe)
    {
        const auto it = view.subscriptions.find(remoteDocKey);
        if (it != view.subscriptions.end())
        {
            RemoteDocumentBroker::instance().unsubscribeAsync(
                it->second.wopiSrc, it->second.accessToken, docBroker.getDocKey(), tag);
            view.subscriptions.erase(it);
            refreshView(docBroker, tag);
        }

        return;
    }

    const auto itToken = view.tokens.find(remoteDocKey);
    if (itToken == view.tokens.end())
    {
        LOG_ERR("Remote document subscribe by view ["
                << tag << "] rejected: the view holds no access token for [" << remoteDocKey
                << ']');
        sendError(docBroker, tag, persistentLink, "notoken");
        return;
    }

    const std::string serverUrl = RemoteDocumentBroker::getServerUrl();
    if (serverUrl.empty())
    {
        LOG_ERR("Remote document subscribe by view ["
                << tag
                << "] rejected: no server URL to dial through; set server_name in the "
                   "configuration");
        sendError(docBroker, tag, persistentLink, "noserver");
        return;
    }

    // A view already subscribed to the source has nothing to do.
    const auto itSubscription = view.subscriptions.find(remoteDocKey);
    if (itSubscription != view.subscriptions.end() && itSubscription->second.isLive())
        return;

    // 0 means no limit.
    const size_t maxLinks =
        ConfigUtil::getConfigValue<unsigned int>("remote_links.max_links_per_document", 0);
    const size_t liveLinks =
        std::count_if(view.subscriptions.begin(), view.subscriptions.end(),
                      [](const auto& it) { return it.second.isLive(); });
    if (maxLinks > 0 && liveLinks >= maxLinks)
    {
        LOG_ERR("Remote document subscribe by view ["
                << tag << "] rejected: the view already holds " << liveLinks
                << " subscriptions of the maximum " << maxLinks);
        sendError(docBroker, tag, persistentLink, "limitreached");
        return;
    }

    Subscription subscription;
    subscription.wopiSrc = wopiSrc;
    subscription.accessToken = itToken->second;
    subscription.state = "subscribed";
    subscription.prefetcher = std::make_shared<RemoteLinkPrefetcher>(
        wopiSrc, itToken->second, tag,
        [this, tag, remoteDocKey](DocumentBroker& broker)
        { onIndexAnswered(broker, tag, remoteDocKey); });
    view.subscriptions[remoteDocKey] = std::move(subscription);
    refreshView(docBroker, tag);

    // The preview index of the source comes first: the server holding the source answers it
    // from its cache, without loading the document. The live link is dialed once the index
    // answered.
    view.subscriptions[remoteDocKey].prefetcher->fetchIndex(docBroker);
}

void RemoteLinks::onIndexAnswered(DocumentBroker& docBroker, const std::string& tag,
                                  const std::string& remoteDocKey)
{
    docBroker.assertCorrectThread();

    const auto itView = _views.find(tag);
    if (itView == _views.end())
        return;

    const auto itSub = itView->second.subscriptions.find(remoteDocKey);
    if (itSub == itView->second.subscriptions.end())
        return;

    // The slides of the source are at hand, so the link is connected for the view before the
    // live link is up.
    Subscription& subscription = itSub->second;
    if (subscription.prefetcher->hasIndex() && subscription.state == "subscribed")
    {
        subscription.state = "connected";
        refreshView(docBroker, tag);
    }

    // The live link joins the document the index was read from once the view that read it
    // is done with it, so the two never cross while one of them is loading.
    dialLiveLink(docBroker, tag, remoteDocKey);
}

void RemoteLinks::dialLiveLink(DocumentBroker& docBroker, const std::string& tag,
                               const std::string& remoteDocKey)
{
    docBroker.assertCorrectThread();

    const auto itView = _views.find(tag);
    if (itView == _views.end())
        return;

    const auto itSub = itView->second.subscriptions.find(remoteDocKey);
    if (itSub == itView->second.subscriptions.end())
        return;

    Subscription& subscription = itSub->second;
    if (subscription.liveLinkDialed || !RemoteDocumentBroker::isInitialized())
        return;

    subscription.liveLinkDialed = true;

    RemoteDocumentRequest request;
    request.wopiSrc = subscription.wopiSrc;
    request.accessToken = subscription.accessToken;
    request.tag = tag;
    request.localDocKey = docBroker.getDocKey();
    request.docKeyChain = _incomingDocKeyChain;
    request.serverUrl = RemoteDocumentBroker::getServerUrl();
    request.consumer = docBroker.shared_from_this();

    // The link reports a save made to the source since the time this document has on record,
    // including one made while the view held no link to it, such as while the source was idle.
    const auto itEntry = _entries.find(remoteDocKey);
    if (itEntry != _entries.end())
        request.lastModifiedTime = itEntry->second.lastModifiedTime;
    RemoteDocumentBroker::instance().subscribeAsync(std::move(request));
}

void RemoteLinks::onRemoteEvent(DocumentBroker& docBroker, const std::string& tag,
                                const std::string& encodedWopiSrc,
                                const std::string& eventArguments)
{
    docBroker.assertCorrectThread();

    // The broker names the remote document by its WOPISrc, and a view knows it by the
    // persistent link of the remote link recorded at that address.
    std::string docKey;
    try
    {
        docKey = RequestDetails::getDocKey(Uri::decode(encodedWopiSrc));
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Cannot mirror the remote document event: " << exc.what());
        return;
    }

    const auto itEntry = _entries.find(docKey);
    if (itEntry == _entries.end())
    {
        LOG_DBG("Ignoring an event of [" << docKey << "]: no remote link of ["
                                         << docBroker.getDocKey() << "] is recorded there");
        return;
    }

    const std::string persistentLink = itEntry->second.persistentLink;
    const std::string wopiSrc = itEntry->second.wopiSrc;

    const StringVector arguments = StringVector::tokenize(eventArguments);
    std::string event;
    if (arguments.size())
        (void)COOLProtocol::getTokenString(arguments[0], "event", event);

    // The kind of a failed or missing event says why the source cannot be read.
    std::string kind;
    for (std::size_t i = 1; i < arguments.size(); ++i)
        if (COOLProtocol::getTokenString(arguments[i], "kind", kind))
            break;

    // Every event reaches the kit, which will drive the shared freshness of
    // linked slides once the engine reads these events.
    sendEventToKit(docBroker, tag, persistentLink, eventArguments);

    // The index of a source that changed is fetched anew the next time its slides are asked
    // for.
    if (event == "modified" || event == "invalidated" || event == "structure" || event == "saved")
    {
        const auto itStaleView = _views.find(tag);
        if (itStaleView != _views.end())
        {
            const auto itStaleSub = itStaleView->second.subscriptions.find(docKey);
            if (itStaleSub != itStaleView->second.subscriptions.end())
                itStaleSub->second.prefetcher->markStale();
        }
    }

    // A save on the source uploaded a new file to storage. The new last-modified
    // time is the same for every view, so refresh the shared source record.
    if (event == "saved")
    {
        std::string time;
        if (arguments.size() > 1)
            (void)COOLProtocol::getTokenString(arguments[1], "time", time);
        RemoteLink saved;
        saved.wopiSrc = wopiSrc;
        saved.lastModifiedTime = Uri::decode(time);
        setSource(docBroker, saved);
        return;
    }

    // Content events carry no per-view connection change.
    if (event == "modified" || event == "invalidated" || event == "structure" || event.empty())
        return;

    // Connection events belong to the one view that opened the subscription.
    const auto itView = _views.find(tag);
    if (itView == _views.end())
        return;

    const auto itSub = itView->second.subscriptions.find(docKey);
    if (itSub == itView->second.subscriptions.end())
        return;

    // An unsubscribed link is gone with its subscription. The other connection events set the
    // state of the subscription. A source unloaded for idleness ended the link, so an idle
    // subscription holds no connection, and the next subscription to the source dials the link
    // again and asks for the index again.
    if (event == "unsubscribed")
        itView->second.subscriptions.erase(itSub);
    else if (event == "connected" || event == "disconnected" || event == "failed" ||
             event == "missing" || event == "idle")
    {
        itSub->second.state = std::move(event);
        itSub->second.error = std::move(kind);
    }

    refreshView(docBroker, tag);
}

void RemoteLinks::sendCommand(DocumentBroker& docBroker, const std::string& tag,
                              const std::string& persistentLink, const std::string& command)
{
    docBroker.assertCorrectThread();

    if (!RemoteDocumentBroker::isEnabled() || !RemoteDocumentBroker::isInitialized())
        return;

    const std::string linkAnonym = Anonymizer::anonymize(persistentLink);
    const auto itEntry = findListed(persistentLink);
    if (itEntry == _entries.end())
    {
        LOG_DBG("Ignoring a remote document command from view ["
                << tag << "] for [" << linkAnonym << "]: no remote link of ["
                << docBroker.getDocKey() << "] is bound to it");
        return;
    }

    // A command only reaches a remote the view itself is subscribed to. A subscription that
    // failed, found the source missing or ended for idleness holds no connection and answers
    // nothing, its preview index included.
    const auto itView = _views.find(tag);
    if (itView != _views.end())
    {
        const auto itSub = itView->second.subscriptions.find(itEntry->first);
        if (itSub != itView->second.subscriptions.end())
        {
            if (!itSub->second.isLive())
            {
                LOG_DBG("Ignoring a remote document command from view ["
                        << tag << "] for [" << linkAnonym << "]: the subscription is "
                        << itSub->second.state);
                return;
            }

            itSub->second.prefetcher->handleCommand(docBroker, command);
            return;
        }
    }

    LOG_DBG("Ignoring a remote document command from view [" << tag << "] for [" << linkAnonym
                                                             << "]: no live subscription");
}

void RemoteLinks::refuseSubscription(DocumentBroker& docBroker, const std::string& tag,
                                     const std::string& wopiSrc, const std::string& kind)
{
    docBroker.assertCorrectThread();

    const auto itView = _views.find(tag);
    if (itView == _views.end())
        return;

    try
    {
        const std::string docKey = RequestDetails::getDocKey(wopiSrc);
        const auto itSub = itView->second.subscriptions.find(docKey);
        if (itSub == itView->second.subscriptions.end())
            return;

        // The refused subscription stays listed, so the view reads why it was refused and
        // asks for the source again only on purpose.
        itSub->second.state = "failed";
        itSub->second.error = kind;
        refreshView(docBroker, tag);
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("Cannot record the refused remote document subscription: " << exc.what());
    }
}

void RemoteLinks::removeView(DocumentBroker& docBroker, const std::string& tag)
{
    docBroker.assertCorrectThread();

    const auto itView = _views.find(tag);
    if (itView == _views.end())
        return;

    if (RemoteDocumentBroker::isInitialized())
    {
        for (const auto& it : itView->second.subscriptions)
            RemoteDocumentBroker::instance().unsubscribeAsync(
                it.second.wopiSrc, it.second.accessToken, docBroker.getDocKey(), tag);
    }

    _views.erase(itView);
}

void RemoteLinks::unsubscribeAll(DocumentBroker& docBroker)
{
    if (RemoteDocumentBroker::isInitialized())
    {
        for (const auto& itView : _views)
        {
            for (const auto& it : itView.second.subscriptions)
                RemoteDocumentBroker::instance().unsubscribeAsync(
                    it.second.wopiSrc, it.second.accessToken, docBroker.getDocKey(), itView.first);
        }
    }

    for (auto& itView : _views)
        itView.second.subscriptions.clear();
}

void RemoteLinks::addToIncomingDocKeyChain(DocumentBroker& docBroker,
                                                const std::string& docKeyChain)
{
    docBroker.assertCorrectThread();

    if (!RemoteDocumentBroker::isEnabled())
        return;

    // A subscription reaches through at most this many documents, so a chain
    // holds that many docKeys and the record keeps that many.
    static const std::size_t maxChainDepth =
        std::max(0, ConfigUtil::getConfigValue<int>("remote_links.max_chain_depth", 3));

    const StringVector docKeys = StringVector::tokenize(docKeyChain, ',');
    for (std::size_t i = 0; i < docKeys.size(); ++i)
    {
        if (_incomingDocKeyChain.size() >= maxChainDepth)
        {
            LOG_WRN("The connection chain of ["
                    << docBroker.getDocKey() << "] holds " << _incomingDocKeyChain.size()
                    << " docKeys, as many as a chain reaches, so the remaining "
                    << docKeys.size() - i << " are ignored");
            break;
        }

        std::string docKey = docKeys[i];
        if (docKey.empty() ||
            std::find(_incomingDocKeyChain.begin(), _incomingDocKeyChain.end(), docKey) !=
                _incomingDocKeyChain.end())
            continue;

        LOG_DBG("The docKey [" << docKey << "] is on the connection chain of ["
                               << docBroker.getDocKey() << ']');

        // The chain proves this docKey (transitively) subscribes to this
        // document. A live subscription of ours back to it closes a loop that
        // would keep both documents loaded forever. When documents subscribed
        // to each other at the same moment, each end sees the other's chain;
        // the greater docKey yields so one link survives.
        if (docBroker.getDocKey() > docKey && RemoteDocumentBroker::isInitialized())
        {
            for (auto& itView : _views)
            {
                const auto itSub = itView.second.subscriptions.find(docKey);
                if (itSub == itView.second.subscriptions.end())
                    continue;

                LOG_WRN("Dropping the remote document link of view ["
                        << itView.first << "] in [" << docBroker.getDocKey() << "] to [" << docKey
                        << "]: it subscribes back to this document");
                RemoteDocumentBroker::instance().unsubscribeAsync(itSub->second.wopiSrc,
                                                                  itSub->second.accessToken,
                                                                  docBroker.getDocKey(),
                                                                  itView.first);
                const auto itEntry = _entries.find(docKey);
                sendError(docBroker, itView.first,
                          itEntry != _entries.end() ? itEntry->second.persistentLink
                                                    : std::string(),
                          "cycledetected");
                itSub->second.state = "failed";
                itSub->second.error = "cycledetected";
                refreshView(docBroker, itView.first);
            }
        }

        _incomingDocKeyChain.push_back(std::move(docKey));
    }
}

void RemoteLinks::sendError(DocumentBroker& docBroker, const std::string& tag,
                            const std::string& persistentLink, const std::string& kind)
{
    sendEventToKit(docBroker, tag, persistentLink, "event=error kind=" + kind);
}

void RemoteLinks::sendEventToKit(DocumentBroker& docBroker, const std::string& tag,
                                 const std::string& persistentLink,
                                 const std::string& eventArguments)
{
    const std::string message = "remotedocevent tag=" + tag +
                                " source=" + Uri::encode(persistentLink) + ' ' + eventArguments;
    docBroker.sendTextFrameToKit(message);

    if (UnitWSD::isUnitTesting())
        UnitWSD::get().onDocBrokerRemoteDocumentEvent(docBroker.getDocKey(), message);
}

std::string RemoteLinks::persistentLinkOf(const std::string& wopiSrc) const
{
    try
    {
        const auto itEntry = _entries.find(RequestDetails::getDocKey(wopiSrc));
        return itEntry != _entries.end() ? itEntry->second.persistentLink : std::string();
    }
    catch (const std::exception& exc)
    {
        LOG_ERR("No remote link at the invalid WOPISrc [" << Anonymizer::anonymizeUrl(wopiSrc)
                                                          << "]: " << exc.what());
        return std::string();
    }
}

std::string RemoteLinks::documentName(const std::string& wopiSrc)
{
    const std::string path = wopiSrc.substr(0, wopiSrc.find('?'));
    const std::size_t lastSlash = path.rfind('/');
    const std::string name = lastSlash == std::string::npos ? path : path.substr(lastSlash + 1);
    return Uri::decode(name);
}

std::string RemoteLinks::entryName(const RemoteLink& entry)
{
    return entry.name.empty() ? documentName(entry.wopiSrc) : entry.name;
}

std::map<std::string, RemoteLink>::const_iterator
RemoteLinks::findListed(const std::string& persistentLink) const
{
    return std::find_if(_entries.begin(), _entries.end(),
                        [&persistentLink](const auto& it)
                        { return it.second.persistentLink == persistentLink; });
}

const char* RemoteLinks::linkAccessName(const LinkAccess access)
{
    switch (access)
    {
        case LinkAccess::Pending:
            return "pending";
        case LinkAccess::Resolved:
            return "resolved";
        case LinkAccess::NotFound:
            return "notfound";
        case LinkAccess::Denied:
            return "denied";
        case LinkAccess::Failed:
            return "failed";
    }
    return "unknown";
}

std::string RemoteLinks::buildJson(const std::string& tag) const
{
    const auto itView = _views.find(tag);
    const View* view = itView != _views.end() ? &itView->second : nullptr;

    // What asking this view's storage for a source came to, empty for one it never asked for.
    const auto access = [&view](const std::string& persistentLink) -> std::string
    {
        if (!view || persistentLink.empty())
            return std::string();

        const auto it = view->linkAccess.find(persistentLink);
        return it == view->linkAccess.end() ? std::string() : linkAccessName(it->second);
    };

    // The name the document records for a source, or the persistent link when it records none.
    // The document is open in the view, so the name says nothing the view cannot read.
    const auto recordedName = [this](const std::string& persistentLink) -> const std::string&
    {
        const auto it = _namedSourceNames.find(persistentLink);
        return it == _namedSourceNames.end() || it->second.empty() ? persistentLink : it->second;
    };

    Poco::JSON::Array::Ptr documents = new Poco::JSON::Array();
    for (const auto& it : _entries)
    {
        // The state is this view's own: its live connection when subscribed, otherwise
        // whether it holds a token to reach the source at all.
        std::string state = "noaccess";
        std::string error;
        if (view)
        {
            const auto itSub = view->subscriptions.find(it.first);
            if (itSub != view->subscriptions.end())
            {
                state = itSub->second.state;
                error = itSub->second.error;
            }
            else if (view->tokens.find(it.first) != view->tokens.end())
                state = "available";
        }

        const bool readable = state != "noaccess";

        // A source the document does not name is shown only to a view that can read it.
        if (!readable && !isNamed(it.second.persistentLink))
            continue;

        Poco::JSON::Object::Ptr entry = new Poco::JSON::Object();
        entry->set("name",
                   readable ? entryName(it.second) : recordedName(it.second.persistentLink));
        entry->set("state", state);
        entry->set("error", error);
        entry->set("lastModifiedTime", readable ? it.second.lastModifiedTime : std::string());
        entry->set("persistentLink", it.second.persistentLink);
        entry->set("access", access(it.second.persistentLink));
        documents->add(entry);
    }

    // A source the document names that no remote link stands for is reported under its name
    // alone: it says what this document was made from, and no remote link is bound to it that
    // a view could read.
    for (const std::string& name : _namedSources)
    {
        if (isListed(name))
            continue;

        Poco::JSON::Object::Ptr entry = new Poco::JSON::Object();
        entry->set("name", recordedName(name));
        entry->set("state", "missing");
        entry->set("error", std::string());
        entry->set("lastModifiedTime", std::string());
        entry->set("persistentLink", name);
        entry->set("access", access(name));
        documents->add(entry);
    }

    Poco::JSON::Object::Ptr root = new Poco::JSON::Object();
    root->set("documents", documents);

    std::ostringstream oss;
    root->stringify(oss);
    return oss.str();
}

void RemoteLinks::sendTo(const std::shared_ptr<ClientSession>& session)
{
    const std::string tag = session->getId();
    const std::string message = "remotelinks: " + buildJson(tag);
    _views[tag].lastClientMessage = message;
    session->sendTextFrame(message);
}

void RemoteLinks::refreshView(DocumentBroker& docBroker, const std::string& tag)
{
    const std::shared_ptr<ClientSession> session = docBroker.findSession(tag);
    if (!session)
        return;

    const std::string message = "remotelinks: " + buildJson(tag);
    View& view = _views[tag];
    if (message == view.lastClientMessage)
        return;

    view.lastClientMessage = message;
    session->sendTextFrame(message);
}

void RemoteLinks::refreshAllViews(DocumentBroker& docBroker)
{
    for (const std::string& tag : docBroker.getSessionIds())
        refreshView(docBroker, tag);
}

void RemoteLinks::dumpState(std::ostream& os) const
{
    os << "\n  remote link sources: " << _entries.size();
    for (const auto& it : _entries)
        os << "\n    " << it.first << " name: " << Anonymizer::anonymize(it.second.name)
           << " last modified: " << it.second.lastModifiedTime
           << " persistent link: " << Anonymizer::anonymize(it.second.persistentLink);
    os << "\n  sources the document names: " << _namedSources.size()
       << " reported: " << (_namedSourcesKnown ? "yes" : "no");
    for (const std::string& name : _namedSources)
    {
        const auto itName = _namedSourceNames.find(name);
        os << "\n    " << Anonymizer::anonymize(name) << " recorded name: "
           << (itName == _namedSourceNames.end() ? std::string()
                                                 : Anonymizer::anonymize(itName->second));
    }
    os << "\n  sources the document keeps with no link: " << _keptOnlySources.size();
    for (const std::string& name : _keptOnlySources)
        os << "\n    " << Anonymizer::anonymize(name);
    os << "\n  incoming docKey chain: " << _incomingDocKeyChain.size();
    for (const std::string& docKey : _incomingDocKeyChain)
        os << "\n    " << docKey;
    os << "\n  views: " << _views.size();
    for (const auto& itView : _views)
    {
        os << "\n    view " << itView.first << " tokens: " << itView.second.tokens.size()
           << " subscriptions: " << itView.second.subscriptions.size()
           << " link access: " << (itView.second.supportsLinkAccess ? "yes" : "no")
           << " asked on load: " << (itView.second.askedOnLoad ? "yes" : "no")
           << " link access asked: " << itView.second.linkAccess.size();
        for (const auto& it : itView.second.subscriptions)
        {
            os << "\n      " << Anonymizer::anonymizeUrl(it.second.wopiSrc)
               << " state: " << it.second.state << " error: " << it.second.error
               << " live link dialed: " << (it.second.liveLinkDialed ? "yes" : "no");
            it.second.prefetcher->dumpState(os);
        }
        for (const auto& it : itView.second.linkAccess)
            os << "\n      persistent link " << Anonymizer::anonymize(it.first) << " access: "
               << linkAccessName(it.second);
    }
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
