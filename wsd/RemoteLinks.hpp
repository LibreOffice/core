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

#include <wsd/LinkedFiles.hpp>
#include <wsd/RemoteLink.hpp>

#include <Poco/JSON/Object.h>

#include <algorithm>
#include <iosfwd>
#include <map>
#include <optional>
#include <memory>
#include <set>
#include <string>
#include <vector>

class ClientSession;
class DocumentBroker;
class RemoteLinkPrefetcher;

/// The remote links of one document, split into a shared part and a
/// private part per browser view.
///
/// The shared part, the same for every view, is the list of remote links
/// this document may open.
///
/// The private part belongs to one view, keyed by that view's tag.
///
/// A view's tag is its ClientSession id. It is the tag reported in
/// remotedocevent messages, so a remote document's reply reaches the one view
/// that opened the subscription.
class RemoteLinks
{
public:
    /// Records the public part of a remote link, the same for every view. The latest report
    /// per WOPISrc wins, and a report that carries no name or no persistent link keeps the
    /// recorded one. A persistent link belongs to one remote link, so recording it here takes
    /// it off any other. A view reaches a remote link by its persistent link alone, so a
    /// report of an address not recorded yet that names none is ignored. Every view that may
    /// change the document, holds no token for a source the document does not name, and has
    /// already asked its storage on load, asks its storage for that source.
    void setSource(DocumentBroker& docBroker, const RemoteLink& link);

    /// Records the public part of each of the given remote links the way setSource does, and
    /// asks the storage of each view for all the sources it needs from them in one request.
    void setSources(DocumentBroker& docBroker, const std::vector<RemoteLinkRegistration>& links);

    /// Records the source documents the open document's own content names, which is the whole of
    /// what it names: a name reported here and nowhere else stands for a document the storage
    /// listed no remote link for, so nothing can reach it. displayNames holds the name the
    /// document records for a source, by persistent link, for the sources it records one for.
    /// keptOnly holds the sources the document keeps on its own that none of its links reads
    /// from. The same for every view.
    void setNamedSources(DocumentBroker& docBroker, std::vector<std::string> names,
                         std::map<std::string, std::string> displayNames,
                         std::set<std::string> keptOnly);

    /// Stops naming a source the document keeps on its own that none of its links reads from,
    /// ahead of the document's own report that it keeps the source no more. Reports whether
    /// the source was one of those.
    bool forgetKeptSource(DocumentBroker& docBroker, const std::string& persistentLink);

    /// Drops the remote link bound to the given persistent link: the record of it, which is
    /// the same for every view, and in every view the token, the live link and the link
    /// access answer that reach it. Reports whether one was bound to it.
    bool removeSource(DocumentBroker& docBroker, const std::string& persistentLink);

    /// Records the access token one view holds for a remote link. Private
    /// to that view.
    void setViewToken(DocumentBroker& docBroker, const std::string& tag,
                      const std::string& wopiSrc, const std::string& accessToken);

    /// Records that storage answers link access requests, then asks it for every source the
    /// document names and every other listed source that the view holds no token for. Private
    /// to that view.
    void enableViewLinkAccess(DocumentBroker& docBroker, const std::string& tag);

    /// Takes the storage's answer to one view's link access request for the given sources. An
    /// answer that carries a Links array answers for each of them; any other answer is for the
    /// first source alone, and the others are asked for again.
    void completeLinkAccess(DocumentBroker& docBroker, const std::string& tag,
                            const std::vector<std::string>& persistentLinks, unsigned statusCode,
                            const std::string& body);

    /// Asks one view's storage again for the document behind one source the document names or
    /// a remote link stands for, at the request of the user of that view. Private to that view.
    void resolveSource(DocumentBroker& docBroker, const std::string& tag,
                       const std::string& persistentLink);

    /// Opens or drops one view's subscription to the remote document bound to the given
    /// persistent link. On subscribe the view's own token is used; a view without a token for
    /// the source is refused, and so is a persistent link no remote link is bound to. A
    /// subscription in the failed, missing or idle state holds no connection, so subscribing to
    /// its source again opens a fresh attempt.
    void handleSubscribe(DocumentBroker& docBroker, const std::string& tag,
                         const std::string& persistentLink, bool subscribe);

    /// Handles a remote document event addressed to one view: updates that
    /// view's connection state and re-sends its remote links list.
    /// Content events, which are the same for every view, are passed to the
    /// kit instead.
    void onRemoteEvent(DocumentBroker& docBroker, const std::string& tag,
                       const std::string& encodedWopiSrc, const std::string& eventArguments);

    /// Answers a read-only client command from one view about the remote document bound to
    /// the given persistent link, when that view is subscribed to it. The slides of the
    /// source are answered from its preview index, every other command goes to the live link.
    void sendCommand(DocumentBroker& docBroker, const std::string& tag,
                     const std::string& persistentLink, const std::string& command);

    /// Records that one view's subscription was refused: it stays listed as failed, with the
    /// kind of the refusal.
    void refuseSubscription(DocumentBroker& docBroker, const std::string& tag,
                            const std::string& wopiSrc, const std::string& kind);

    /// Drops everything one view held, its tokens and its subscriptions, when
    /// the view leaves.
    void removeView(DocumentBroker& docBroker, const std::string& tag);

    /// Drops every view's subscriptions when the document unloads.
    void unsubscribeAll(DocumentBroker& docBroker);

    /// Records the docKeys from a comma-separated chain as connected into this
    /// document through headless sessions, and drops any view's subscription
    /// back to one of them that would close a loop.
    void addToIncomingDocKeyChain(DocumentBroker& docBroker, const std::string& docKeyChain);

    /// Sends the given view its own remote links list.
    void sendTo(const std::shared_ptr<ClientSession>& session);

    /// The files the sections of the document link to, which the list reports to the views that
    /// are told about them, next to the sources of slides.
    LinkedFiles& linkedFiles() { return _linkedFiles; }

    /// Re-sends the list to the view tag when what it is told about the linked files changed, or
    /// to every view without a tag. A view that is not told about the files is sent nothing.
    void refreshFiles(DocumentBroker& docBroker, const std::string& tag)
    {
        if (_linkedFiles.hasView(tag))
            refreshView(docBroker, tag);
    }
    void refreshFiles(DocumentBroker& docBroker);

    /// The persistent link the remote link at the given WOPISrc is bound to. Empty when no
    /// remote link is recorded at that address.
    std::string persistentLinkOf(const std::string& wopiSrc) const;

    /// The name the remote link bound to the given persistent link goes by, as the user knows
    /// the document, for a view that holds a token for it. Nothing when no remote link is
    /// bound to the persistent link or the view holds no token for it.
    std::optional<std::string> listedName(const std::string& tag,
                                          const std::string& persistentLink) const
    {
        const auto it = persistentLink.empty() ? _entries.end() : findListed(persistentLink);
        const auto itView = _views.find(tag);
        if (it == _entries.end() || itView == _views.end() ||
            itView->second.tokens.find(it->first) == itView->second.tokens.end())
            return std::nullopt;
        return entryName(it->second);
    }

    /// True when no remote link source is known.
    bool empty() const { return _entries.empty() && _namedSources.empty(); }

    void dumpState(std::ostream& os) const;

private:
    /// One view's subscription to a remote document.
    struct Subscription
    {
        /// The remote document's WOPISrc, decoded.
        std::string wopiSrc;
        /// The token the subscription was opened with.
        std::string accessToken;
        /// The last connection event: subscribed, connected, disconnected, failed, missing or
        /// idle. A subscription is connected once the preview index of the source arrived or
        /// the live link is up, whichever comes first. It is idle once the remote document was
        /// unloaded because nobody used it for its idle timeout, which ended the live link.
        std::string state;
        /// Why the subscription is failed or missing: the kind the server or the remote
        /// document named, such as cycledetected. Empty while no kind was named.
        std::string error;
        /// The preview index of the source and the pictures of its slides, which answer the
        /// view before the live link is up.
        std::shared_ptr<RemoteLinkPrefetcher> prefetcher;
        /// Whether the live link to the source was dialed. It is dialed once the preview
        /// index answered, whether or not it came.
        bool liveLinkDialed = false;

        /// Whether the subscription holds a connection to the source, set up or being set up.
        /// A failed, missing or idle subscription holds none.
        bool isLive() const { return state != "failed" && state != "missing" && state != "idle"; }
    };

    /// What asking the storage for the document behind one persistent link came to.
    enum class LinkAccess
    {
        Pending, ///< The request is in flight.
        Resolved, ///< The storage named a document and gave this view a token for it.
        NotFound, ///< The storage knows no document for the reference.
        Denied, ///< This view's user may not reach the document.
        Failed, ///< Any other answer, or none.
    };

    /// The private state of one view.
    struct View
    {
        /// Access tokens the view holds, keyed by the remote document's docKey.
        std::map<std::string, std::string> tokens;
        /// The view's subscriptions, keyed by the remote document's docKey.
        std::map<std::string, Subscription> subscriptions;
        /// The last remotelinks: message sent to the view.
        std::string lastClientMessage;
        /// The last list of moved linked files given to the kit for the view, as JSON, empty
        /// before the first one.
        std::string kitMovedFiles;
        /// Whether this view's storage answers a POST to <WOPISrc>/linkaccess, from the
        /// SupportsLinkAccess of its CheckFileInfo.
        bool supportsLinkAccess = false;
        /// Whether the view has asked for the sources the document named when it found them.
        bool askedOnLoad = false;
        /// What asking the storage for each source came to, keyed by the persistent link. A
        /// persistent link with no record has not been asked for by this view.
        std::map<std::string, LinkAccess> linkAccess;
    };

    /// The document a WOPISrc names, as the user knows it: the last part of its path, decoded.
    static std::string documentName(const std::string& wopiSrc);

    /// The document one entry stands for, as the user knows it: the name the integrator gave it,
    /// or the one its WOPISrc names when the integrator gave none.
    static std::string entryName(const RemoteLink& entry);

    /// The remote link the given persistent link is bound to. The end of the entries when
    /// none is.
    std::map<std::string, RemoteLink>::const_iterator
    findListed(const std::string& persistentLink) const;

    /// True when a remote link stands for the source of the given persistent link.
    bool isListed(const std::string& persistentLink) const
    {
        return findListed(persistentLink) != _entries.end();
    }

    /// True when the view is to ask its storage for the listed source of the given docKey and
    /// persistent link: the document does not name the source, and the view holds no token for
    /// it and has not asked for it.
    bool needsListedSource(const View& view, const std::string& docKey,
                           const std::string& persistentLink) const;

    /// Asks the storage of every view that may change the document and has asked on load for
    /// the listed sources of the given persistent links that it needs, in one request per view.
    void askViewsForListedSources(DocumentBroker& docBroker,
                                  const std::vector<std::string>& persistentLinks);

    /// Records the public part of a remote link the way setSource describes, without asking any
    /// view or sending any list. A view loses what its storage answered for a persistent link
    /// that moves to another document, unless it holds a token for that document. False when
    /// nothing is recorded.
    bool recordSource(DocumentBroker& docBroker, const RemoteLink& link);

    /// True when the document's own content names the source of the given persistent link.
    bool isNamed(const std::string& persistentLink) const
    {
        return std::find(_namedSources.begin(), _namedSources.end(), persistentLink) !=
               _namedSources.end();
    }

    /// Asks the storage of every view, or of the given view alone, for the document behind
    /// each source the document names and each other listed source that the view holds no
    /// token for and has not asked for yet, and for the links the storage adds for the user on
    /// its own, which the request names as DefaultsPersistentLink. A view asks once, when the
    /// document has reported its sources, also when it reported none, so the sources editing
    /// names are left to the user to ask for.
    void resolveUnlistedSources(DocumentBroker& docBroker);
    void resolveUnlistedSources(DocumentBroker& docBroker, const std::string& tag);

    /// Sends one view's storage the question for the given sources in one request, authorized
    /// the way every WOPI request of that view is, and records each question as pending. The
    /// body names the first source in PersistentLink and all of them in PersistentLinks.
    void requestLinkAccess(DocumentBroker& docBroker, const std::string& tag,
                           std::vector<std::string> persistentLinks);

    /// Records what the storage's answer for one source came to, and when it named a document,
    /// records that document as the source for every view and its token for this view. The
    /// answer is the status the storage gave, with the object that names the document when
    /// there is one.
    void applyLinkAccessAnswer(DocumentBroker& docBroker, const std::string& tag,
                               const std::string& persistentLink, unsigned statusCode,
                               const Poco::JSON::Object::Ptr& answer);

    /// Records a link the storage adds for one view on its own, from an entry of its link
    /// access answer for a persistent link the request did not name: the document for every
    /// view and the token for this view. An entry that cannot be reached is ignored.
    void addLinkFromStorage(DocumentBroker& docBroker, const std::string& tag,
                            const Poco::JSON::Object::Ptr& entry);

    /// Why a document the storage named cannot stand for a remote link of the given document:
    /// it is that document itself, or its host is not allowed. Empty when it can.
    static std::string linkProblem(const DocumentBroker& docBroker,
                                   const RemoteLinkRegistration& link);

    /// The name of one link access outcome, for logs and the state dump.
    static const char* linkAccessName(LinkAccess access);

    /// Takes the answer to a preview index request of the given subscription of one view: the
    /// subscription is connected once an index is there, and the live link is dialed.
    void onIndexAnswered(DocumentBroker& docBroker, const std::string& tag,
                         const std::string& remoteDocKey);

    /// Opens the live link of the given subscription of one view, once.
    void dialLiveLink(DocumentBroker& docBroker, const std::string& tag,
                      const std::string& remoteDocKey);

    /// Answers one view's remote document subscription with an error event.
    static void sendError(DocumentBroker& docBroker, const std::string& tag,
                          const std::string& persistentLink, const std::string& kind);

    /// Tells the kit of an event about one view's subscription to a remote document, as
    /// "remotedocevent tag=<tag> source=<encoded persistent link> <event arguments>".
    static void sendEventToKit(DocumentBroker& docBroker, const std::string& tag,
                               const std::string& persistentLink,
                               const std::string& eventArguments);

    /// Builds the remotelinks: list for one view: every source the document names, and every
    /// other listed source the view holds a token for, stamped with that view's access and
    /// connection state.
    std::string buildJson(const std::string& tag) const;

    /// Re-sends the list to one view when it changed.
    void refreshView(DocumentBroker& docBroker, const std::string& tag);

    /// Re-sends the list to every view when the shared part changed.
    void refreshAllViews(DocumentBroker& docBroker);

    /// The remote link sources the document knows, keyed by their docKey.
    std::map<std::string, RemoteLink> _entries;

    /// The files the sections of the document link to, see linkedFiles().
    LinkedFiles _linkedFiles;

    /// The source documents the open document's own content names, by the persistent link its
    /// pages record, in the order the document names them. One a remote link is bound to is
    /// reported as that document; any other is reported as a document nothing can reach.
    std::vector<std::string> _namedSources;

    /// The name the open document records for a source it names, by persistent link. A source
    /// with no entry has no recorded name.
    std::map<std::string, std::string> _namedSourceNames;

    /// The sources the open document keeps on its own that none of its links reads from, by
    /// persistent link. Each is one of the named sources.
    std::set<std::string> _keptOnlySources;

    /// Whether the document has reported the sources its content names yet, also when it
    /// names none. A view asks its storage once the report is in.
    bool _namedSourcesKnown = false;

    /// docKeys of the documents connected into this document through headless
    /// sessions, from the remotechain option of the sessions' load messages.
    std::vector<std::string> _incomingDocKeyChain;

    /// The private state of each view, keyed by the view's tag.
    std::map<std::string, View> _views;
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
