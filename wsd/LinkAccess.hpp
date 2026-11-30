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

#include <Poco/JSON/Array.h>
#include <Poco/JSON/Object.h>

#include <cstddef>
#include <functional>
#include <string>

class ClientSession;
class DocumentBroker;

/// The questions a document asks its storage about the files it links to, with a POST to
/// <WOPISrc>/linkaccess: the slides of a presentation name their sources by persistent links,
/// the sections of a text document their files by paths relative to the document. Both kinds
/// go to the same endpoint and are answered the same way, with a Links array of one entry per
/// file asked for.
namespace StorageLinkAccess
{
/// Takes the storage's answer: its HTTP status, 0 when no answer came, and its body.
using Completion = std::function<void(unsigned statusCode, const std::string& body)>;

/// Sends body to <WOPISrc>/linkaccess of the document of session, authorized the way every
/// other WOPI request of the session is, and calls onAnswer on the poll of the document with the
/// answer, or with status 0 when the storage cannot be reached. Returns false, without calling
/// onAnswer, when the question cannot be sent at all. what names the question in the log.
bool ask(const ClientSession& session, const DocumentBroker& docBroker,
         const Poco::JSON::Object::Ptr& body, const std::string& what, Completion onAnswer);

/// The largest answer that is read.
constexpr std::size_t MaxAnswerSize = 256 * 1024;

/// The body of an answer as JSON: only a 200 answer has one to read, of at most MaxAnswerSize.
/// Null for any other answer.
Poco::JSON::Object::Ptr readAnswer(unsigned statusCode, const std::string& body);

/// The entry of a Links array for one file asked for, named by keyField, PersistentLink or
/// RelativePath, and its Status, 200 when the entry has none. A file without an entry is one the
/// storage knows nothing of: a null entry and status 404.
struct Entry
{
    Poco::JSON::Object::Ptr object;
    unsigned status;
};
Entry findEntry(const Poco::JSON::Array::Ptr& links, const std::string& keyField,
                const std::string& key);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
