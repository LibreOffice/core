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

#include <common/HyperlinkPolicy.hpp>
#include <common/Log.hpp>
#include <common/Protocol.hpp>
#include <common/StringVector.hpp>
#include <common/Util.hpp>

#include <algorithm>
#include <charconv>
#include <iterator>
#include <string>
#include <string_view>

/// The messages CODA's editor page in an integrator's editor frame may send to native code. The
/// frame edits one remote document, so nothing names a local file or opens another document.
namespace EditorFrameMessages
{
/// Allowed app commands from the editor page.
inline constexpr std::string_view ALLOWED_APP_COMMANDS[] = {
    "ABOUT",         "BYE",                   "CLOSE_CANCELLED",    "CLOSE_WINDOW",
    "COMMANDRESULT", "COMMANDSTATECHANGED",   "FOCUSIFHWKBD",       "FONTPICKER",
    "HULLO",         "HYPERLINK",             "LICENSE",            "OPENSETTINGS",
    "PRINT",         "REMOTEBOOTSTRAPFAILED", "REMOTEUNSAVED",      "SAVECOMPLETED",
    "SAVEFAILED",    "SAVESTARTED",           "SETDARKMODE",        "SYNCSETTINGS",
    "TEXTCLIPBOARD", "WELCOME",               "switchToServerMode",
};

/// Commands that name a local file or open another document, or let the document read the files
/// that it links to.
inline constexpr std::string_view REFUSED_COMMANDS[] = {
    "allowlinkupdate", "exportfile", "extensionsavefile", "insertfilelist",     "loaddocument",
    "newdoc",          "opendoc",    "openremote",        "removecloudaccount",
};

// UNO commands (by name in lower case) that update the links of the document, or open the dialog
// that does, without the user's consent:
inline constexpr std::string_view REFUSED_UNO_COMMANDS[] = {
    "editlinks", "linkdialog", "managelinks", "updatealllinks", "updatetablelinks",
};

// UNO commands (by name in lower case) that sign the document or its macros.
inline constexpr std::string_view SIGNING_UNO_COMMANDS[] = {
    "macrosignature", "signature", "signsignatureline",
};

// The arguments of UNO commands (by name in lower case) that name a file or a URL for the command
// to read (the editor page sends none, as the engine asks the app for a file itself, except a
// target in the document for .uno:OpenHyperlink):
inline constexpr std::string_view FILE_ARGUMENTS[] = { "filename", "linkname", "url" };

// The paste formats (as lower-case MIME types without parameters) that the editor page sends (none
// of them a file name or an address for the engine to read):
inline constexpr std::string_view PASTE_FORMATS[] = {
    "image/bmp",     "image/gif", "image/jpeg",    "image/png",
    "image/svg+xml", "text/html", "text/markdown", "text/plain",
};

/// Bridge calls the editor page makes, by name.
/// TODO: Qt's CloudAccountPage::callBridge handles these by name; let it use this list too.
inline constexpr std::string_view ALLOWED_BRIDGE_CALLS[] = {
    "applyAccountPresetList", "finishAccountPresetFile", "getAllPrefs",
    "getBundledFile",         "readLocalDocBytes",       "saveCompleted",
    "serverEditor",           "setPref",                 "storeAccountPresetPart",
    "writeRemoteDocFile",
};

/// URL schemes that name a local or network file, or a file of the engine itself.
inline constexpr std::string_view FILE_SCHEMES[] = {
    "file:", "ftp:", "sftp:", "smb:", "vnd.sun.star.",
};

// The text with each URL escape %XX of an ASCII character replaced by that character (as the engine
// decodes the string values of a UNO command's query):
inline std::string decodePercentEscapes(std::string_view text) {
    std::string decoded;
    for (std::size_t i = 0; i != text.size(); ++i) {
        if (text[i] == '%' && text.size() - i >= 3) {
            unsigned value = 0;
            char const * const digits = text.data() + i + 1;
            auto const [end, error] = std::from_chars(digits, digits + 2, value, 16);
            if (error == std::errc() && end == digits + 2 && value < 0x80) {
                decoded.push_back(value);
                i += 2;
                continue;
            }
        }
        decoded.push_back(text[i]);
    }
    return decoded;
}

// The text with each JSON escape \uXXXX of an ASCII character replaced by that character (as a JSON
// parser reads them, so that a URL scheme spelled with such escapes is found too):
inline std::string decodeAsciiEscapes(std::string_view text) {
    std::string decoded;
    for (std::size_t i = 0; i != text.size(); ++i) {
        if (text[i] == '\\' && text.size() - i >= 6 && text[i + 1] == 'u') {
            unsigned value = 0;
            char const * const digits = text.data() + i + 2;
            auto const [end, error] = std::from_chars(digits, digits + 4, value, 16);
            if (error == std::errc() && end == digits + 4 && value < 0x80) {
                decoded.push_back(value);
                i += 5;
                continue;
            }
        }
        decoded.push_back(text[i]);
    }
    return decoded;
}

// The number of arguments named name in text (a UNO command with its arguments, in lower case), as
// keys of JSON arguments or as names in a query:
inline std::size_t countArguments(std::string_view text, std::string_view name) {
    std::size_t count = 0;
    for (auto i = text.find(name); i != std::string_view::npos; i = text.find(name, i + 1)) {
        auto const end = i + name.size();
        if (i == 0 || end == text.size()) {
            continue;
        }
        if ((text[i - 1] == '?' || text[i - 1] == '&') && (text[end] == ':' || text[end] == '=')) {
            ++count;
        } else if (text[i - 1] == '"' && text[end] == '"') {
            auto const next = text.find_first_not_of(" \t\r\n", end + 1);
            if (next != std::string_view::npos && text[next] == ':') {
                ++count;
            }
        }
    }
    return count;
}

/// Whether the editor frame may send message, a command followed by its arguments.
inline bool isAllowed(const std::string& message)
{
    // A message with a NUL byte is refused (as the kit passes a UNO command on as a C string, which
    // ends at the first NUL):
    if (message.find('\0') != std::string::npos) {
        LOG_WRN("editor frame: refused: a message with a NUL byte");
        return false;
    }

    const StringVector tokens = StringVector::tokenize(message);
    if (tokens.empty())
    {
        LOG_WRN("editor frame: refused: an empty message");
        return false;
    }

    const std::string command = tokens[0];
    // Only a plain ASCII command is allowed (as the macOS app compares strings by canonical
    // equivalence, under which e.g. the Kelvin sign is the letter K):
    if (std::any_of(command.begin(), command.end(), [](char c) { return (c & 0x80) != 0; })) {
        LOG_WRN("editor frame: refused: " << command << " is not plain ASCII");
        return false;
    }

    const bool isRefused = std::find(std::begin(REFUSED_COMMANDS), std::end(REFUSED_COMMANDS),
                                     command) != std::end(REFUSED_COMMANDS);
    if (isRefused)
    {
        LOG_WRN(
            "editor frame: refused: " << command
            << " names a local file, opens another document or updates the document's links");
        return false;
    }

    // A command with a capital letter is for the app (or a bridge call, as the macOS app takes
    // those as messages):
    bool const isAppCommand
        = std::any_of(command.begin(), command.end(), [](char c) { return c >= 'A' && c <= 'Z'; });
    const bool isListed = std::find(std::begin(ALLOWED_APP_COMMANDS),
                                    std::end(ALLOWED_APP_COMMANDS),
                                    command) != std::end(ALLOWED_APP_COMMANDS)
        || std::find(std::begin(ALLOWED_BRIDGE_CALLS), std::end(ALLOWED_BRIDGE_CALLS), command)
            != std::end(ALLOWED_BRIDGE_CALLS);
    if (isAppCommand && !isListed)
    {
        LOG_WRN("editor frame: refused: " << command << " is not allowed");
        return false;
    }

    if (command == "HYPERLINK")
    {
        const std::string address = tokens.substrFromToken(1);
        if (!HyperlinkPolicy::isWebOrMailAddress(address))
        {
            LOG_WRN("editor frame: refused: HYPERLINK to " << address << " is not a web address");
            return false;
        }

        return true;
    }

    if (command == "linkedfile" && !tokens.equals(1, "list")) {
        LOG_WRN("editor frame: refused: linkedfile other than list names a local file");
        return false;
    }

    if (command == "paste") {
        // The MIME type as the kit reads it, from the second token of the first line:
        StringVector const firstLine
            = StringVector::tokenize(message.substr(0, message.find('\n')));
        std::string mimeType;
        if (firstLine.size() > 1) {
            (void)COOLProtocol::getTokenString(firstLine[1], "mimetype", mimeType);
        }
        std::string const format = Util::toLower(mimeType.substr(0, mimeType.find(';')));
        if (std::find(std::begin(PASTE_FORMATS), std::end(PASTE_FORMATS), format)
            == std::end(PASTE_FORMATS))
        {
            LOG_WRN("editor frame: refused: paste of " << mimeType << " is not of a listed format");
            return false;
        }

        return true;
    }

    if (command == "OPENSETTINGS")
    {
#if defined(MACOSAPP)
        // The macOS app has no handler for this command.
        LOG_WRN("editor frame: refused: OPENSETTINGS is not allowed");
        return false;
#endif
        // The message is the command alone, or the command, one space and the id of a section.
        // The whole message is checked, because the tokens end at a line break.
        const std::string_view rest =
            std::string_view(message).substr(std::min(message.size(), command.size()));
        const auto isIdChar = [](char c)
        {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
                   || c == '-' || c == '_';
        };
        const bool isId = message.starts_with(command)
                          && (rest.empty()
                              || (rest[0] == ' ' && rest.size() <= 65
                                  && std::all_of(rest.begin() + 1, rest.end(), isIdChar)));
        if (!isId)
        {
            LOG_WRN("editor frame: refused: OPENSETTINGS names no section of the dialog");
            return false;
        }

        return true;
    }

    if (command == "saveas")
    {
        std::string url;
        COOLProtocol::getTokenString(tokens, "url", url);
        if (!Util::toLower(url).starts_with("wopi:"))
        {
            LOG_WRN("editor frame: refused: saveas to " << url << " is not to the WOPI host");
            return false;
        }

        std::string takeOwnership;
        if (COOLProtocol::getTokenString(tokens, "takeownership", takeOwnership))
        {
            LOG_WRN("editor frame: refused: saveas with takeownership");
            return false;
        }

        return true;
    }

    if (command == "uno")
    {
        std::string unoCommand;
        if (tokens.size() > 1)
            unoCommand = tokens[1];

        if (!unoCommand.starts_with(".uno:"))
        {
            LOG_WRN("editor frame: refused: uno " << unoCommand << " is a script or a macro");
            return false;
        }

        std::string const name
            = Util::toLower(decodePercentEscapes(COOLProtocol::getUnoCommandName(unoCommand)));
        if (std::find(std::begin(REFUSED_UNO_COMMANDS), std::end(REFUSED_UNO_COMMANDS), name)
            != std::end(REFUSED_UNO_COMMANDS))
        {
            LOG_WRN("editor frame: refused: uno " << unoCommand << " updates the document's links");
            return false;
        }

        if (std::find(std::begin(SIGNING_UNO_COMMANDS), std::end(SIGNING_UNO_COMMANDS), name)
            != std::end(SIGNING_UNO_COMMANDS))
        {
            LOG_WRN("editor frame: refused: uno " << unoCommand << " is a signing command");
            return false;
        }

        // A new window of the document is a view that the app did not create (with none of the
        // settings that the app gives the document's views, such as its own clipboard):
        if (name == "newwindow") {
            LOG_WRN("editor frame: refused: uno " << unoCommand << " opens another window");
            return false;
        }

        // Without a file argument, a command that opens or saves a file shows a file dialog.
        const std::string lowerMessage
            = Util::toLower(decodePercentEscapes(decodeAsciiEscapes(message)));

        for (std::string_view scheme : FILE_SCHEMES)
        {
            if (lowerMessage.find(scheme) != std::string::npos)
            {
                LOG_WRN("editor frame: refused: uno " << unoCommand << " names a file");
                return false;
            }
        }

        // Allow only an argument in the shape that the editor page sends for a target in the
        // document:
        if (name == "openhyperlink" && countArguments(lowerMessage, "url") == 1
            && lowerMessage.find(R"("url":{"type":"string","value":"#)") != std::string::npos)
        {
            return true;
        }
        for (std::string_view argument : FILE_ARGUMENTS) {
            if (countArguments(lowerMessage, argument) != 0) {
                LOG_WRN("editor frame: refused: uno " << unoCommand << " has a file argument");
                return false;
            }
        }
        if (name == "insertdoc" && countArguments(lowerMessage, "name") != 0) {
            LOG_WRN("editor frame: refused: uno " << unoCommand << " has a file argument");
            return false;
        }

        return true;
    }

    return true;
}

inline bool isAllowedCall(const std::string& name)
{
    for (std::string_view allowed : ALLOWED_BRIDGE_CALLS)
        if (name == allowed)
            return true;

    LOG_WRN("editor frame: refused: the call " << name << " is not allowed");
    return false;
}
} // namespace EditorFrameMessages

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
