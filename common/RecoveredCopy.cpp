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

#include <common/RecoveredCopy.hpp>

#include <common/FileUtil.hpp>
#include <common/Message.hpp>
#include <common/Protocol.hpp>
#include <common/StringVector.hpp>
#include <common/Util.hpp>
#include <common/VersionStore.hpp>
#include <wsd/ClientSession.hpp>
#include <wsd/DocumentBroker.hpp>

#include <Poco/Path.h>

RecoveredCopy::RecoveredCopy(const Poco::URI& uriPublic)
    : _recovered(RecoveredDocuments::Registry::instance().find(
          FileUtil::localPathOfFileUri(uriPublic.getHost(), uriPublic.getPath())))
{
    if (_recovered)
        _copyTime = FileUtil::Stat(_recovered->backupPath).modifiedTimepoint();
}

RecoveredCopy::~RecoveredCopy()
{
    if (_released)
        RecoveredDocuments::removeCopy(_recovered->backupPath);
}

bool RecoveredCopy::handleAppMessage(DocumentBroker& broker,
                                     const std::shared_ptr<ClientSession>& session,
                                     const StringVector& tokens)
{
    if (tokens.equals(0, "discardrecovered"))
    {
        release(/*closesUnsaved=*/true);
        return true;
    }

    if (isOpen() && tokens.equals(0, "load"))
    {
        // A document with an original loads from the copy, and is the original with unsaved
        // changes.
        session->sendTextFrame("recovered:");
        if (!_recovered->originalUri.empty())
            session->setRecoveredFrom(Poco::URI(Poco::Path(_recovered->backupPath)).toString());
    }
    else if (isOpen() && tokens.equals(0, "save"))
    {
        // A recovered document is saved to the file it had before the crash, or to a file that
        // the user picks.
        const std::string uri = saveUri();
        if (uri.empty())
        {
            session->sendTextFrame("recovered: saveas");
            return true;
        }
        // The document stays loaded after this save, so it takes the saved file as its own.
        versioning::snapshotSync(RecoveredDocuments::loadPath(*_recovered),
                                 /*bypassMergeWindow=*/true);
        const std::string format = FileUtil::extractFileExtension(Poco::URI(uri).getPath());
        broker.forwardToChild(session,
                              "saveas url=" + uri + " format=" + format + " options=TakeOwnership");
        return true;
    }
    else if (isOpen() && tokens.equals(0, "saveas"))
    {
        // A Save As that the user points at the file of the document writes that file too.
        std::string url;
        if (COOLProtocol::getTokenString(tokens, "url", url) &&
            Poco::URI(url).getPath() == broker.getPublicUri().getPath())
            versioning::snapshotSync(RecoveredDocuments::loadPath(*_recovered),
                                     /*bypassMergeWindow=*/true);
    }

    return false;
}

bool RecoveredCopy::handleInput(DocumentBroker& broker, const std::shared_ptr<Message>& message)
{
    if (!isOpen() || COOLProtocol::getFirstToken(message->forwardToken(), '-') != "client" ||
        !message->firstTokenMatches("saveas:"))
        return false;

    // A recovered document saved to its own file stays loaded, and its views only leave the
    // recovered state.
    std::string url;
    const bool savedInPlace = COOLProtocol::getTokenString(message->tokens(), "url", url) &&
                              Poco::URI(url).getPath() == broker.getPublicUri().getPath();
    release(/*closesUnsaved=*/!savedInPlace);
    if (!savedInPlace)
        return false;

    versioning::snapshot(RecoveredDocuments::loadPath(*_recovered), /*bypassMergeWindow=*/true);
    broker.broadcastMessage("recovered: saved");
    return true;
}

bool RecoveredCopy::canWriteDocument() const
{
    // A recovered document loads as its original with unsaved changes, and only the user decides
    // whether those are written there. Once they were discarded or saved to another file, they
    // are never written.
    return !isOpen() && !_closesUnsaved;
}

std::string RecoveredCopy::shownFileName(const std::string& fileName) const
{
    if (isOpen() && _recovered->originalUri.empty())
        return RecoveredDocuments::nameWithoutOriginal(*_recovered);
    return fileName;
}

void RecoveredCopy::dumpState(std::ostream& os) const
{
    os << "  recovered: " << (_recovered ? "true" : "false")
       << "\n  recoveredCopyTime: " << Util::getIso8601FracformatTime(_copyTime)
       << "\n  recoveredCopyReleased: " << (_released ? "true" : "false")
       << "\n  recoveredClosesUnsaved: " << (_closesUnsaved ? "true" : "false") << '\n';
}

std::string RecoveredCopy::saveUri() const
{
    // A missing original, or one written after the emergency save, makes the save ask for a file.
    if (!_recovered || _recovered->originalUri.empty())
        return std::string();
    const FileUtil::Stat original(RecoveredDocuments::loadPath(*_recovered));
    if (!original.exists() || original.modifiedTimepoint() > _copyTime)
        return std::string();
    return _recovered->originalUri;
}

void RecoveredCopy::release(bool closesUnsaved)
{
    if (!isOpen())
        return;
    _released = true;
    _closesUnsaved = closesUnsaved;
    RecoveredDocuments::Registry::instance().remove(*_recovered);
    // A document without an original is loaded from the copy itself, which stays until the
    // document is unloaded.
    if (!_recovered->originalUri.empty())
        RecoveredDocuments::removeCopy(_recovered->backupPath);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
