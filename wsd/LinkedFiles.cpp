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

#include "LinkedFiles.hpp"

#include <common/Anonymizer.hpp>

#include <Poco/JSON/Object.h>

void LinkedFiles::setFiles(std::map<std::string, DocumentFile> files)
{
    for (std::pair<const std::string, std::map<std::string, Answer>>& view : _views)
    {
        std::map<std::string, Answer>& answers = view.second;
        for (std::map<std::string, Answer>::iterator it = answers.begin(); it != answers.end();)
        {
            const std::map<std::string, DocumentFile>::const_iterator itNew = files.find(it->first);
            if (itNew == files.end())
            {
                it = answers.erase(it);
                continue;
            }

            // The document read the file anew, in this view or another one: when the storage told
            // the view another time, the storage has a time the view does not know.
            const std::map<std::string, DocumentFile>::const_iterator itOld =
                _files.find(it->first);
            const std::string oldTime =
                itOld != _files.end() ? itOld->second.modifiedTime : std::string();
            if (itNew->second.modifiedTime != oldTime &&
                it->second.lastModifiedTime != itNew->second.modifiedTime)
                it->second.lastModifiedTime.clear();
            ++it;
        }
    }
    _files = std::move(files);
}

LinkedFiles::Answer* LinkedFiles::answer(const std::string& tag, const std::string& id)
{
    const std::map<std::string, std::map<std::string, Answer>>::iterator itView = _views.find(tag);
    if (itView == _views.end() || !isListed(id))
        return nullptr;
    return &itView->second[id];
}

void LinkedFiles::relinked(const std::string& tag, const std::string& id, const std::string& path)
{
    Answer moved;
    const std::map<std::string, std::map<std::string, Answer>>::iterator itView = _views.find(tag);
    if (itView != _views.end())
    {
        const std::map<std::string, Answer>::const_iterator itAnswer = itView->second.find(id);
        if (itAnswer != itView->second.end())
            moved = itAnswer->second;
    }

    for (std::pair<const std::string, std::map<std::string, Answer>>& view : _views)
        view.second.erase(id);

    // The file is where the sections link to it now.
    moved.state = "available";
    moved.newPath.clear();
    if (itView != _views.end())
        itView->second[path] = std::move(moved);

    // The sections keep what the document kept of the file, under its new path.
    const std::map<std::string, DocumentFile>::iterator itFile = _files.find(id);
    if (itFile != _files.end())
    {
        const DocumentFile file = itFile->second;
        _files.erase(itFile);
        _files[path] = file;
    }
}

Poco::JSON::Array::Ptr LinkedFiles::buildJson(const std::string& tag) const
{
    const std::map<std::string, std::map<std::string, Answer>>::const_iterator itView =
        _views.find(tag);
    if (itView == _views.end())
        return Poco::JSON::Array::Ptr();

    Poco::JSON::Array::Ptr files = new Poco::JSON::Array();
    for (const std::pair<const std::string, DocumentFile>& file : _files)
    {
        const std::map<std::string, Answer>::const_iterator itAnswer =
            itView->second.find(file.first);
        const Answer answer = itAnswer != itView->second.end() ? itAnswer->second : Answer();

        Poco::JSON::Object::Ptr entry = new Poco::JSON::Object();
        entry->set("id", file.first);
        entry->set("state", answer.state);
        entry->set("sourceModifiedTime", file.second.modifiedTime);
        entry->set("lastModifiedTime", answer.lastModifiedTime);
        entry->set("persistentLink",
                   answer.persistentLink.empty() ? file.second.source : answer.persistentLink);
        if (answer.state == "moved" && !answer.newPath.empty())
            entry->set("newPath", answer.newPath);
        Poco::JSON::Array::Ptr sections = new Poco::JSON::Array();
        for (const std::string& section : file.second.sections)
            sections->add(section);
        entry->set("sections", sections);
        files->add(entry);
    }
    return files;
}

Poco::JSON::Array::Ptr LinkedFiles::buildMovedJson(const std::string& tag) const
{
    const std::map<std::string, std::map<std::string, Answer>>::const_iterator itView =
        _views.find(tag);
    if (itView == _views.end())
        return Poco::JSON::Array::Ptr();

    Poco::JSON::Array::Ptr files = new Poco::JSON::Array();
    for (const std::pair<const std::string, Answer>& answer : itView->second)
    {
        if (answer.second.state != "moved" || answer.second.newPath.empty() ||
            !isListed(answer.first))
            continue;

        Poco::JSON::Object::Ptr entry = new Poco::JSON::Object();
        entry->set("id", answer.first);
        entry->set("path", answer.second.newPath);
        files->add(entry);
    }
    return files;
}

void LinkedFiles::dumpState(std::ostream& os) const
{
    os << "\n  linked files: " << _files.size() << " told to views: " << _views.size();
    for (const std::pair<const std::string, DocumentFile>& file : _files)
        os << "\n    " << Anonymizer::anonymize(file.first)
           << " modified: " << file.second.modifiedTime
           << " sections: " << file.second.sections.size();
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
