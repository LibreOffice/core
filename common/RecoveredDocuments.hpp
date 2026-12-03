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

#include <common/FileUtil.hpp>
#include <common/Util.hpp>

#include <Poco/URI.h>

#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

// The documents that were open when the app crashed, as the emergency save of the engine
// recorded them in its recovery list. The saved copies stay in the backup directory of the engine
// until the user saves or discards them.
namespace RecoveredDocuments
{
struct Document
{
    // The file URI of the document when the app crashed, or empty when the document has no file
    // of the user that can be written.
    std::string originalUri;
    // The copy that the emergency save wrote, in the backup directory of the engine.
    std::string backupPath;
    // The title of the document, which names a document without an original.
    std::string title;
};

// A narrow path is not UTF-8 on Windows.
inline std::filesystem::path fromUtf8(const std::string& path)
{
#ifdef _WIN32
    return Util::string_to_wide_string(path);
#else
    return path;
#endif
}

inline std::string toUtf8(const std::filesystem::path& path)
{
#ifdef _WIN32
    return Util::wide_string_to_string(path.generic_wstring());
#else
    return path.generic_string<char>();
#endif
}

// The path with its "." and ".." parts resolved and with forward slashes, so paths compare on
// every platform.
inline std::string normalPath(const std::string& path)
{
    return toUtf8(fromUtf8(path).lexically_normal());
}

// The path of the file that the tab of the document loads, which is its original, or the copy
// when it has no original.
inline std::string loadPath(const Document& document)
{
    if (document.originalUri.empty())
        return document.backupPath;
    const Poco::URI originalUri(document.originalUri);
    return FileUtil::localPathOfFileUri(originalUri.getHost(), originalUri.getPath());
}

// The file name of a document without an original, which is its title with the extension of the
// copy, unless the title ends with it already.
inline std::string nameWithoutOriginal(const Document& document)
{
    const std::filesystem::path copy(fromUtf8(document.backupPath));
    if (document.title.empty())
        return toUtf8(copy.filename());
    const std::string extension = toUtf8(copy.extension());
    return document.title.ends_with(extension) ? document.title : document.title + extension;
}

// The recovered documents of this run of the app, by the path of the file that their tab loads.
class Registry
{
public:
    static Registry& instance()
    {
        static Registry registry;
        return registry;
    }

    void add(const Document& document)
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _documents[key(loadPath(document))] = document;
    }

    // The recovered document whose tab loads the file at uriPath, the path of a file URI.
    std::optional<Document> find(const std::string& uriPath) const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        const auto it = _documents.find(key(FileUtil::fixPocoURIgetPathReturnValue(uriPath)));
        if (it == _documents.end())
            return std::nullopt;
        return it->second;
    }

    void remove(const Document& document)
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _documents.erase(key(loadPath(document)));
    }

    bool empty() const
    {
        std::lock_guard<std::mutex> lock(_mutex);
        return _documents.empty();
    }

private:
    static std::string key(const std::string& path) { return normalPath(path); }

    mutable std::mutex _mutex;
    std::map<std::string, Document> _documents;
};

// Reads the documents of the last emergency save from the engine profile at userProfileDir, adds
// them to the Registry, and returns the documents to open. A file under temporaryDir is a working
// copy and no original, unless temporaryDir is empty, and so is a path that starts with
// remoteCopyPrefix, the working copy of a document opened from a server. The marker goes into
// appDataDir.
std::vector<Document> takeOver(const std::string& userProfileDir, const std::string& temporaryDir,
                               const std::string& remoteCopyPrefix, const std::string& appDataDir);

// Returns the documents that the user picks, or nothing when the user closes the dialog.
using PickFunction =
    std::function<std::optional<std::vector<Document>>(const std::vector<Document>& documents)>;

// The recovered documents that open now. After an unfinished reopening pick asks the user, and
// the others are discarded. Nothing comes back when the user closes the dialog.
std::optional<std::vector<Document>>
documentsToReopen(std::vector<Document> documents, const PickFunction& pick,
                  const std::function<void(const Document& document)>& onDiscarded = {});

// True when the last run left recovered documents that the user has not decided on, or ended
// without a normal exit while they were open.
bool reopeningFailed();

// Marks that the recovered documents are being opened.
void beginReopening();

// Removes the mark, so the next start opens the recovered documents without asking.
void endReopening();

// Removes the mark once the user has decided on all the recovered documents.
void endReopeningIfDecided();

// Removes the copy, or marks it for the next start when the engine still has it open.
void removeCopy(const std::string& backupPath);

// Removes the copy of the document and takes the document out of the Registry.
void discard(const Document& document);

// The name of the document in the list of the documents to recover.
std::string shownName(const Document& document);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
