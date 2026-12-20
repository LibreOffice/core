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

#include <map>
#include <ostream>
#include <string>
#include <vector>

/// How the files that the sections of a text document link to are, the chapters of a master
/// document for example, next to the sources of linked slides in RemoteLinks and reported to the
/// clients with them. What the document keeps of each file is the same for every view; what the
/// storage said of a file is each view's own, as each view asks the storage with its own access.
class LinkedFiles
{
public:
    /// What the document keeps of a file: the storage's reference for it, when it was last
    /// modified as the section read it, and the names of the sections that show it.
    struct DocumentFile
    {
        std::string source;
        std::string modifiedTime;
        std::vector<std::string> sections;
    };

    /// What the storage said of a file to one view. The state is one of available, moved,
    /// missing, noaccess, failed and notchecked; newPath is where a moved file is now.
    struct Answer
    {
        std::string state = "notchecked";
        std::string persistentLink;
        std::string lastModifiedTime;
        std::string newPath;
    };

    /// The view tag is told how the files are from now on.
    void addView(const std::string& tag) { _views[tag]; }

    void removeView(const std::string& tag) { _views.erase(tag); }

    /// Whether the view tag is told how the files are.
    bool hasView(const std::string& tag) const { return _views.count(tag) != 0; }

    /// Takes the files the document links to now, by their path relative to the document. What
    /// the views heard of a file the document no longer links to is dropped, and so is a time
    /// the storage told a view that is not the time of what the document shows since it read the
    /// file anew.
    void setFiles(std::map<std::string, DocumentFile> files);

    /// Whether the document links to a file at the path id.
    bool isListed(const std::string& id) const { return _files.count(id) != 0; }

    /// What the storage said of the file id to the view tag, or null for a file the document
    /// does not link to or a view not told about the files.
    Answer* answer(const std::string& tag, const std::string& id);

    /// The view tag linked the sections that linked to the file id to path: what the storage
    /// said of the file to that view stays with it. The other views heard nothing of it there.
    void relinked(const std::string& tag, const std::string& id, const std::string& path);

    /// The files as the client of the view tag is told, or null for a view not told about them.
    Poco::JSON::Array::Ptr buildJson(const std::string& tag) const;

    /// The files that the storage told the view tag moved, as {"id":"<path>","path":"<new
    /// path>"} objects, or null for a view not told about the files.
    Poco::JSON::Array::Ptr buildMovedJson(const std::string& tag) const;

    void dumpState(std::ostream& os) const;

private:
    /// What the document keeps of each file, by its path relative to the document.
    std::map<std::string, DocumentFile> _files;
    /// What the storage said of each file to each view, by view tag and then by path.
    std::map<std::string, std::map<std::string, Answer>> _views;
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
