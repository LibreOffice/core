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

#include <common/RecoveredDocuments.hpp>

#include <common/FileUtil.hpp>
#include <common/Log.hpp>

#include <Poco/DOM/AutoPtr.h>
#include <Poco/DOM/DOMParser.h>
#include <Poco/DOM/Document.h>
#include <Poco/DOM/Element.h>
#include <Poco/DOM/Node.h>
#include <Poco/Path.h>
#include <Poco/URI.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <utility>

namespace
{
constexpr const char* ModificationsFile = "registrymodifications.xcu";
constexpr const char* RemovedMarkerSuffix = ".removed";
constexpr const char* RecoveryListPath = "/org.openoffice.Office.Recovery/RecoveryList";

// The file that is there from the opening of the recovered documents until the user has decided
// on all of them.
std::string reopeningMarker;

std::vector<Poco::XML::Element*> childElements(Poco::XML::Node* parent)
{
    std::vector<Poco::XML::Element*> elements;
    for (Poco::XML::Node* node = parent->firstChild(); node; node = node->nextSibling())
    {
        if (node->nodeType() == Poco::XML::Node::ELEMENT_NODE)
            elements.push_back(static_cast<Poco::XML::Element*>(node));
    }
    return elements;
}

Poco::XML::Element* propertyElement(Poco::XML::Element* node, const std::string& name)
{
    for (Poco::XML::Element* element : childElements(node))
    {
        if (element->tagName() == "prop" && element->getAttribute("oor:name") == name)
            return element;
    }
    return nullptr;
}

std::string propertyValue(Poco::XML::Element* node, const std::string& name)
{
    Poco::XML::Element* element = propertyElement(node, name);
    return element ? element->innerText() : std::string();
}

std::string pathFromFileUri(const std::string& uri)
{
    const Poco::URI fileUri(uri);
    return FileUtil::localPathOfFileUri(fileUri.getHost(), fileUri.getPath());
}

using RecoveredDocuments::fromUtf8;
using RecoveredDocuments::normalPath;
using RecoveredDocuments::toUtf8;

std::string parentPath(const std::string& path) { return toUtf8(fromUtf8(path).parent_path()); }

std::string pathToURI(const Poco::Path& path)
{
    Poco::URI uri(path);
    if (!path.getNode().empty())
        uri.setHost(path.getNode());
    return uri.toString();
}

struct Entry
{
    RecoveredDocuments::Document document;
    std::filesystem::file_time_type copyTime;
    // The copy of an earlier crash that this entry replaces. A document without an original
    // loads from its copy, so the emergency save names that copy as its original.
    std::string replacedCopy;
};

// Reads one entry of the recovery list. Returns false when the entry has nothing to open.
bool readEntry(Poco::XML::Element* item, const std::string& backupDir,
               const std::string& temporaryDir, const std::string& remoteCopyPrefix, Entry& entry)
{
    RecoveredDocuments::Document& document = entry.document;
    document.title = propertyValue(item, "Title");

    // Only a copy in the backup directory of the profile, where the emergency save writes, is
    // recovered.
    std::string backupPath = normalPath(pathFromFileUri(propertyValue(item, "TempURL")));
    if (!backupPath.empty() && parentPath(backupPath) != normalPath(backupDir))
    {
        LOG_WRN("The recovered document [" << backupPath << "] is not in [" << backupDir << ']');
        backupPath.clear();
    }

    const std::string originalPath =
        normalPath(pathFromFileUri(propertyValue(item, "OriginalURL")));
    if (!originalPath.empty())
        document.originalUri = pathToURI(Poco::Path(originalPath));

    if (!backupPath.empty() && FileUtil::Stat(backupPath + RemovedMarkerSuffix).exists())
    {
        RecoveredDocuments::removeCopy(backupPath);
        return false;
    }

    // A document from a server opens without an original, and the server keeps its own version.
    if (!remoteCopyPrefix.empty() && originalPath.starts_with(normalPath(remoteCopyPrefix)))
        document.originalUri.clear();

    if (!originalPath.empty() && parentPath(originalPath) == normalPath(backupDir))
    {
        entry.replacedCopy = originalPath;
        document.originalUri.clear();
    }

    // A file in the temporary folder is a working copy of a template, and not a file of the user.
    if (!temporaryDir.empty() && originalPath.starts_with(normalPath(temporaryDir) + '/'))
        document.originalUri.clear();

    // The lowest bit of the state marks a document with unsaved changes. One without them has
    // everything in its own file.
    const int state = std::atoi(propertyValue(item, "DocumentState").c_str());
    if (!(state & 1))
        return false;

    std::error_code error;
    entry.copyTime = std::filesystem::last_write_time(fromUtf8(backupPath), error);
    if (backupPath.empty() || error)
        return false;
    document.backupPath = std::move(backupPath);

    // An original that is not there any more cannot be written, so the copy opens on its own.
    if (!document.originalUri.empty() && !FileUtil::Stat(originalPath).exists())
        document.originalUri.clear();
    return true;
}

std::vector<Entry> readEntries(const std::string& modificationsPath, const std::string& backupDir,
                               const std::string& temporaryDir,
                               const std::string& remoteCopyPrefix)
{
    std::vector<Entry> entries;
    try
    {
        Poco::XML::DOMParser parser;
        Poco::AutoPtr<Poco::XML::Document> profile = parser.parse(modificationsPath);
        Poco::XML::Element* root = profile->documentElement(); // <oor:items>
        if (!root)
            return entries;

        for (Poco::XML::Element* item : childElements(root))
        {
            if (item->getAttribute("oor:path") != RecoveryListPath)
                continue;
            for (Poco::XML::Element* node : childElements(item))
            {
                // The engine records removed entries too, which have nothing to open.
                if (node->getAttribute("oor:op") == "remove")
                    continue;
                Entry entry;
                try
                {
                    if (readEntry(node, backupDir, temporaryDir, remoteCopyPrefix, entry))
                        entries.push_back(std::move(entry));
                }
                catch (const std::exception& exception)
                {
                    LOG_ERR("Cannot read the recovery entry [" << node->getAttribute("oor:name")
                                                               << "]: " << exception.what());
                }
            }
        }
    }
    catch (const std::exception& exception)
    {
        LOG_ERR("Cannot read the recovered documents of [" << modificationsPath
                                                            << "]: " << exception.what());
    }
    return entries;
}

// Keeps one entry for each document. The copy of a later crash replaces the copy of an earlier
// one, which is removed. The engine drops the entries of removed copies from its list when it
// starts.
std::vector<Entry> latestEntries(std::vector<Entry> entries)
{
    for (const Entry& entry : entries)
    {
        if (!entry.replacedCopy.empty())
            FileUtil::removeFile(entry.replacedCopy);
    }
    std::erase_if(entries, [](const Entry& entry)
                  { return !FileUtil::Stat(entry.document.backupPath).exists(); });

    std::sort(entries.begin(), entries.end(),
              [](const Entry& left, const Entry& right) { return left.copyTime > right.copyTime; });
    std::vector<Entry> kept;
    for (Entry& entry : entries)
    {
        const std::string& originalUri = entry.document.originalUri;
        const auto sameOriginal = std::find_if(
            kept.begin(), kept.end(),
            [&originalUri](const Entry& keptEntry)
            { return !originalUri.empty() && keptEntry.document.originalUri == originalUri; });
        if (sameOriginal == kept.end())
        {
            kept.push_back(std::move(entry));
            continue;
        }
        FileUtil::removeFile(entry.document.backupPath);
    }
    return kept;
}

}

namespace RecoveredDocuments
{
std::vector<Document> takeOver(const std::string& userProfileDir, const std::string& temporaryDir,
                               const std::string& remoteCopyPrefix, const std::string& appDataDir)
{
    reopeningMarker = appDataDir + "/.recovery-reopening";

    std::vector<Document> documents;
    const std::string modificationsPath = userProfileDir + '/' + ModificationsFile;
    if (!FileUtil::Stat(modificationsPath).exists())
        return documents;

    for (Entry& entry : latestEntries(readEntries(modificationsPath, userProfileDir + "/backup",
                                                  temporaryDir, remoteCopyPrefix)))
    {
        LOG_INF("Recovered [" << entry.document.originalUri << "] from the emergency save ["
                              << entry.document.backupPath << ']');
        Registry::instance().add(entry.document);
        documents.push_back(std::move(entry.document));
    }
    return documents;
}

std::optional<std::vector<Document>>
documentsToReopen(std::vector<Document> documents, const PickFunction& pick,
                  const std::function<void(const Document& document)>& onDiscarded)
{
    if (!documents.empty() && reopeningFailed())
    {
        const std::vector<Document> all = std::move(documents);
        std::optional<std::vector<Document>> picked = pick(all);
        if (!picked)
            return std::nullopt;
        documents = std::move(*picked);
        for (const Document& document : all)
        {
            const std::string path = loadPath(document);
            const bool opens = std::any_of(documents.begin(), documents.end(),
                                           [&path](const Document& other)
                                           { return loadPath(other) == path; });
            if (opens)
                continue;
            discard(document);
            if (onDiscarded)
                onDiscarded(document);
        }
    }

    if (documents.empty())
        endReopening();
    else
        beginReopening();
    return documents;
}

bool reopeningFailed() { return FileUtil::Stat(reopeningMarker).exists(); }

void beginReopening()
{
    std::ofstream marker;
    FileUtil::openFileToOFStream(reopeningMarker, marker);
}

void endReopening()
{
    if (!reopeningMarker.empty())
        FileUtil::removeFile(reopeningMarker);
}

void endReopeningIfDecided()
{
    if (Registry::instance().empty())
        endReopening();
}

void removeCopy(const std::string& backupPath)
{
    const std::string markerPath = backupPath + RemovedMarkerSuffix;
    FileUtil::removeFile(backupPath);
    if (FileUtil::Stat(backupPath).exists())
    {
        std::ofstream marker;
        FileUtil::openFileToOFStream(markerPath, marker);
    }
    else
        FileUtil::removeFile(markerPath);
}

void discard(const Document& document)
{
    Registry::instance().remove(document);
    removeCopy(document.backupPath);
}

std::string shownName(const Document& document)
{
    if (document.originalUri.empty())
        return nameWithoutOriginal(document);
    return toUtf8(fromUtf8(loadPath(document)).filename());
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
