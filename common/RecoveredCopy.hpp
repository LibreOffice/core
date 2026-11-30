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

#include <common/RecoveredDocuments.hpp>

#include <Poco/URI.h>

#include <chrono>
#include <memory>
#include <optional>
#include <ostream>
#include <string>

class ClientSession;
class DocumentBroker;
class Message;
class StringVector;

/// The copy of the emergency save that a recovered document loads from. Nothing saves the
/// document to its file until the user decides. Other documents pass through unchanged.
class RecoveredCopy
{
public:
    /// The document at uriPublic, which is recovered when the Registry has it.
    explicit RecoveredCopy(const Poco::URI& uriPublic);

    ~RecoveredCopy();

    /// Returns true when it consumed the message.
    bool handleAppMessage(DocumentBroker& broker, const std::shared_ptr<ClientSession>& session,
                          const StringVector& tokens);

    /// Returns true when it consumed the message.
    bool handleInput(DocumentBroker& broker, const std::shared_ptr<Message>& message);

    bool canWriteDocument() const;

    std::string shownFileName(const std::string& fileName) const;

    void dumpState(std::ostream& os) const;

private:
    /// True while the document is a recovered one that the user has neither saved nor discarded.
    bool isOpen() const { return _recovered && !_released; }

    /// Where a save writes, or empty when it has to ask for a file.
    std::string saveUri() const;

    /// The user decided, so the copy goes. With closesUnsaved nothing writes the document's file.
    void release(bool closesUnsaved);

    /// What the emergency save recorded of a recovered document. Unset for any other document.
    const std::optional<RecoveredDocuments::Document> _recovered;

    /// The modification time of the copy of the emergency save when the document loaded.
    std::chrono::system_clock::time_point _copyTime;

    /// True once the user saved or discarded the recovered document.
    bool _released = false;

    /// True once the changes were discarded or saved to another file.
    bool _closesUnsaved = false;
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
