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

#include <typeinfo>
#include <Poco/Path.h>

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace Desktop
{
    struct FileResult
    {
        std::string fileName;
        std::string mimeType;
        std::string content;
    };

    Poco::Path getConfigPath();
    std::string getDataDir();

    // Stores one settings file the Options dialog has uploaded. Returns whether
    // it belongs to a group the engine reads (xcu or wordbook).
    bool uploadSettings(const std::string& payload);

    // Deletes one settings file, by its path below the configuration folder.
    // Returns whether a file of a group the engine reads (xcu or wordbook) was
    // deleted.
    bool deleteSettingsFile(const std::string& relPath);

    FileResult fetchSettingsFile(const std::string& relPath);

    std::string fetchSettingsConfig();

    // Sends the user's view settings, with the stored secrets left blank and flagged as kept unless
    // withSecrets is true:
    void syncSettings(
        const std::function<void(const std::vector<char>&)>& sendFileCallback, bool withSecrets);

    // The configuration the engine reads: the directory the dialog writes its
    // groups into, in the user's own profile. An app has no jail, so nothing
    // is staged anywhere and the engine is pointed straight at it.
    Poco::Path getUserConfigRoot();

    // Native-owned per-user UI preferences (preferences.json in the config dir).
    // getDarkMode() returns nullopt when the user has not chosen yet.
    std::optional<bool> getDarkMode();
    void setDarkMode(bool value);

    // The zoom of the whole application user interface, as a percentage.
    // Zero means no explicit zoom is stored and the system scaling applies.
    int getUIZoomPercent();
    void setUIZoomPercent(int percent);

    // Whether the user chose not to see again the notice that says why a document from the server
    // with that origin is open in the server's own editor, for that reason (one of those in
    // common/EditorFrameScripts.hpp, and for the reason that the app is too old only as long as the
    // app has the version that it had then):
    bool isServerEditorNoticeHidden(std::string const & reason, std::string const & origin);
    void hideServerEditorNotice(std::string const & reason, std::string const & origin);

    // Fetch the AI provider's model list (proxy for the desktop, which has no
    // server). payload is {"provider","apiKey","baseUrl"}; returns the provider's
    // JSON body or {"error":...}.
    std::string fetchAIModels(const std::string& payload);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
