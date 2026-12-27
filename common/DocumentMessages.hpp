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

#include <string_view>
#include <utility>

/// The messages between the page of a document and the server that the native code of CODA-Q and
/// CODA-W looks for, as it forwards them, and the messages that it sends to the server itself.
namespace DocumentMessages
{
/// Tells the engine that the document has no changes to save. The end of the last session of a
/// document saves it only when it has changes.
inline constexpr std::string_view MARK_UNMODIFIED =
    "uno .uno:Modified {\"Modified\":{\"type\":\"boolean\",\"value\":\"false\"}}";

/// Each engine command whose answer is remembered, with the name of the query item for its values.
inline constexpr std::pair<std::string_view, const char*> ENGINE_SETTINGS_COMMANDS[] = {
    { ".uno:SentenceCheckingPackages", "sentence_checking" },
    { ".uno:RemoteGrammarCheckers", "remote_checkers" },
    { ".uno:TranslationProviders", "translation_providers" },
    { ".uno:BuiltInDictionaries", "builtin_dictionaries" },
};

/// The server refuses a load while the previous use of the same document is still unloading, and
/// then it drops the connection.
inline bool isLoadRefusedWhileUnloading(std::string_view message)
{
    return message.starts_with("error: cmd=load kind=docunloading");
}

/// The engine could not write the file of a Save As. The page loads no new file after this.
inline bool isSaveAsFailure(std::string_view message)
{
    return message.starts_with("error: cmd=saveas ");
}

/// The answer to one of the ENGINE_SETTINGS_COMMANDS.
inline bool isEngineSettingsAnswer(std::string_view message)
{
    if (!message.starts_with("commandvalues:"))
        return false;

    // The command name is near the start of the answer.
    const std::string_view start = message.substr(0, 100);
    for (const auto& [command, queryItem] : ENGINE_SETTINGS_COMMANDS)
        if (start.find(command) != std::string_view::npos)
            return true;
    return false;
}
} // namespace DocumentMessages

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
