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

// The clipboardData struct

#pragma once

#include <Poco/JSON/Object.h>

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

/// The pasted file list under paths this process can read, one file: URL
/// per line. A provider offers it when the source's own text/uri-list names
/// paths the process cannot open, as under the flatpak. The kit prefers it.
constexpr const char* ReadableUriListMimeType = "text/x-coda-readable-uri-list";

struct ClipboardData
{
    std::vector<std::string> _mimeTypes;
    std::vector<std::string> _content;
    ClipboardData()
    {
    }

    /// Determines if inStream is a list of mimetype-length-bytes tuples, as expected.
    static bool isOwnFormat(std::istream& inStream)
    {
        if (inStream.eof())
        {
            return false;
        }

        std::string mime, hexLen;
        std::getline(inStream, mime, '\n');
        if (mime.empty())
        {
            return false;
        }

        std::getline(inStream, hexLen, '\n');
        if (hexLen.empty())
        {
            return false;
        }

        uint64_t len = strtoll(hexLen.c_str(), nullptr, 16);
        if (len == 0)
        {
            return false;
        }

        return true;
    }

    bool read(std::istream& inStream)
    {
        while (!inStream.eof() && !inStream.fail())
        {
            std::string mime, hexLen, newline;
            std::getline(inStream, mime, '\n');
            std::getline(inStream, hexLen, '\n');
            if (mime.length() && hexLen.length() && !inStream.fail())
            {
                uint64_t len = strtoll( hexLen.c_str(), nullptr, 16 );
                // The content is read in steps, and an entry shorter than its size fails the read.
                std::string content;
                while (content.size() < len)
                {
                    const std::size_t offset = content.size();
                    const std::size_t step = std::min<uint64_t>(len - offset, 64 * 1024);
                    content.resize(offset + step);
                    inStream.read(content.data() + offset, step);
                    if (inStream.fail())
                        return false;
                }
                std::getline(inStream, newline, '\n');
                if (mime.length() > 0)
                {
                    _mimeTypes.push_back(std::move(mime));
                    _content.push_back(std::move(content));
                }
            }
        }
        return true;
    }

    /// Writes the entries in the layout read() parses: for each entry its MIME type, a newline, the
    /// size of its content in bytes as a hexadecimal number, a newline, the content and a newline.
    void write(std::ostream& outStream) const
    {
        for (std::size_t i = 0; i < size(); ++i)
        {
            outStream << _mimeTypes[i] << '\n'
                      << std::hex << _content[i].size() << std::dec << '\n';
            outStream.write(_content[i].data(), _content[i].size());
            outStream << '\n';
        }
    }

    /// Writes the entries as a JSON object that maps each MIME type to its content.
    void writeJSON(std::ostream& outStream) const
    {
        Poco::JSON::Object object;
        for (std::size_t i = 0; i < size(); ++i)
            object.set(_mimeTypes[i], _content[i]);
        object.stringify(outStream);
    }

    std::size_t size() const
    {
        assert(_mimeTypes.size() == _content.size());
        return _mimeTypes.size();
    }

    void dumpState(std::ostream& os)
    {
        os << "Clipboard with " << size() << " entries:\n";
        for (size_t i = 0; i < size(); ++i)
            os << "\t[" << i << "] - size " << _content[i].size() <<
                " type: '" << _mimeTypes[i] << "'\n";
    }

    /// Returns the content of the first entry of the given MIME type, or nullptr if there is none.
    std::string* findContent(const std::string& mime)
    {
        for (std::size_t i = 0; i < _mimeTypes.size(); ++i)
        {
            if (_mimeTypes[i] == mime)
                return &_content[i];
        }
        return nullptr;
    }

    bool findType(const std::string &mime, std::string &value)
    {
        for (size_t i = 0; i < _mimeTypes.size(); ++i)
        {
            if (_mimeTypes[i] == mime)
            {
                value = _content[i];
                return true;
            }
        }
        value.clear();
        return false;
    }
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
