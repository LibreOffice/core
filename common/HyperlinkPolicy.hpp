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

#include <common/Log.hpp>
#include <common/Util.hpp>

#include <Poco/URI.h>

#include <optional>
#include <string>
#include <string_view>

#ifndef _WIN32
#include <cerrno>
#include <cstring>

#include <sys/stat.h>
#endif

/// Which link addresses from a document the apps hand to the system.
namespace HyperlinkPolicy
{
inline bool isWebOrMailAddress(std::string_view address)
{
    const std::size_t colon = address.find(':');
    if (colon == std::string_view::npos)
        return false;
    const std::string scheme = Util::toLower(std::string(address.substr(0, colon)));
    return scheme == "https" || scheme == "http" || scheme == "mailto";
}

#ifdef _WIN32
/// The file that path names, after following shortcuts, or nothing when the desktop would not
/// open it.
std::optional<std::wstring> openableLocalFile(const std::wstring& path);
#else
enum class LinkAction
{
    Refuse,
    Open,
    /// Show the file in the file manager without opening it.
    Reveal
};

struct LinkDecision
{
    LinkAction action;
    /// A web or mail address as given, or the path of a local file.
    std::string target;
};

/// Types shown in the file manager, not opened.
inline constexpr std::string_view REVEALED_EXTENSIONS[] = {
    ".class",   ".deb", ".desktop", ".dmg", ".fileloc",  ".flatpak", ".flatpakref",
    ".inetloc", ".ipa", ".jar",     ".rpm", ".terminal", ".webloc",
};

inline LinkAction localFileAction(const std::string& path)
{
    struct stat st;
    if (lstat(path.c_str(), &st) != 0)
    {
        const int error = errno;
        LOG_WRN("link: not opened: " << path << ": " << std::strerror(error));
        // A sandboxed app may not read a file that the user did not pick.
        return error == ENOENT || error == ENOTDIR ? LinkAction::Refuse : LinkAction::Reveal;
    }

    if (S_ISDIR(st.st_mode) || S_ISLNK(st.st_mode))
        return LinkAction::Reveal;

    if (!S_ISREG(st.st_mode))
    {
        LOG_WRN("link: not opened: " << path);
        return LinkAction::Refuse;
    }

    // Some file systems, such as FAT and SMB shares, mark every file executable.
    if ((st.st_mode & (S_IXUSR | S_IXGRP | S_IXOTH)) != 0)
        return LinkAction::Reveal;

    const std::string lowerPath = Util::toLower(path);
    for (std::string_view extension : REVEALED_EXTENSIONS)
    {
        if (lowerPath.ends_with(extension))
            return LinkAction::Reveal;
    }

    return LinkAction::Open;
}

inline LinkDecision decide(const std::string& address)
{
    if (isWebOrMailAddress(address))
        return { LinkAction::Open, address };

    if (Util::toLower(address).starts_with("file:"))
    {
        try
        {
            const Poco::URI uri(address);
            const std::string host = uri.getHost();
            const std::string path = uri.getPath();
            const bool isLocalHost = host.empty() || host == "localhost";
            if (isLocalHost && path.starts_with('/') && path.find('\0') == std::string::npos)
                return { localFileAction(path), path };
        }
        catch (const std::exception& exception)
        {
            LOG_WRN("link: not opened: " << address << ": " << exception.what());
            return { LinkAction::Refuse, std::string() };
        }
    }

    LOG_WRN("link: not opened: " << address);
    return { LinkAction::Refuse, std::string() };
}
#endif
} // namespace HyperlinkPolicy

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
