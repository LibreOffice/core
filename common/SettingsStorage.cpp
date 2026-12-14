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

#include "SettingsStorage.hpp"

#include <common/base64.hpp>
#include <common/ConfigUtil.hpp>
#include <common/EditorFrameScripts.hpp>
#include <common/Log.hpp>
#include <common/SettingsSecrets.hpp>
#include <common/Util.hpp>
#include <common/ViewSettings.hpp>
#include <wsd/COOLWSD.hpp>
#include <wsd/DocumentBroker.hpp>

#include <Poco/DirectoryIterator.h>
#include <Poco/File.h>
#include <Poco/JSON/Array.h>
#include <Poco/JSON/Object.h>
#include <Poco/JSON/Parser.h>
#include <Poco/Path.h>

#include <exception>
#include <fstream>
#include <sstream>

namespace Desktop
{

// Whether target, a path appended to the config folder, names a file in <config folder>/settings/.
static bool fileInSettingsFolder(const Poco::Path& target)
{
    const int configDepth = Poco::Path(getConfigPath()).makeDirectory().depth();
    if (target.depth() <= configDepth || target.directory(configDepth) != "settings")
        return false;

    for (int i = configDepth; i < target.depth(); ++i)
        if (target.directory(i) == "..")
            return false;

    const std::string fileName = target.getFileName();
    return !fileName.empty() && fileName != "..";
}

// Whether the file at target is in a group the engine reads. The group of a file is the directory
// it sits in.
static bool inEngineGroup(const Poco::Path& target)
{
    if (target.depth() == 0)
        return false;
    const std::string& group = target.directory(target.depth() - 1);
    return group == "xcu" || group == "wordbook";
}

bool uploadSettings(const std::string& payload)
{
    try
    {
        Poco::JSON::Parser parser;
        const auto obj = parser.parse(payload).extract<Poco::JSON::Object::Ptr>();

        const std::string fileName = obj->getValue<std::string>("fileName");
        const std::string filePath = obj->getValue<std::string>("filePath");
        std::string content;
        const std::string decodeError
            = macaron::Base64::Decode(obj->getValue<std::string>("content"), content);
        if (!decodeError.empty())
        {
            LOG_WRN("uploadSettings refused: " << decodeError);
            return false;
        }

        Poco::Path target = getConfigPath();
        target.append(filePath).append(fileName);
        if (!fileInSettingsFolder(target))
        {
            LOG_WRN("uploadSettings refused: " << target.toString()
                                               << " is not a file in the settings folder");
            return false;
        }

        Poco::File(target.parent()).createDirectories();

        std::ofstream out(target.toString(), std::ios::binary | std::ios::trunc);
        if (!out.is_open())
        {
            LOG_ERR("uploadSettings failed: Could not open " << target.toString()
                                                             << " for writing");
            return false;
        }
        out << content;

        return inEngineGroup(target);
    }
    catch (const std::exception& ex)
    {
        LOG_ERR("uploadSettings failed: " << ex.what());
        return false;
    }
}

bool deleteSettingsFile(const std::string& relPath)
{
    Poco::Path target = getConfigPath();
    target.append(relPath);
    if (!fileInSettingsFolder(target))
    {
        LOG_WRN("deleteSettingsFile refused: " << target.toString()
                                               << " is not a file in the settings folder");
        return false;
    }

    try
    {
        Poco::File file(target);
        if (!file.exists() || !file.isFile())
            return false;
        file.remove();
    }
    catch (const std::exception& ex)
    {
        LOG_ERR("deleteSettingsFile failed: " << ex.what());
        return false;
    }

    return inEngineGroup(target);
}

FileResult fetchSettingsFile(const std::string& relPath)
{
    Poco::Path target = getConfigPath();
    target.append(relPath);
    if (!fileInSettingsFolder(target))
    {
        LOG_WRN("fetchSettingsFile refused: " << target.toString()
                                              << " is not a file in the settings folder");
        return {};
    }

    if (!Poco::File(target).exists())
        return {};

    std::ifstream in(target.toString(), std::ios::binary);
    if (!in.is_open())
    {
        LOG_ERR("fetchSettingsFile failed: Could not open " << target.toString());
        return {};
    }
    std::ostringstream ss;
    ss << in.rdbuf();

    return { target.getFileName(), "text/plain", ss.str() };
}

static void traverseSettings(const Poco::Path& configPath, const Poco::Path& current,
                             Poco::JSON::Object::Ptr json)
{
    Poco::File dir(current);

    if (!dir.exists() || !dir.isDirectory())
        return;

    Poco::DirectoryIterator end;
    for (Poco::DirectoryIterator it(dir); it != end; ++it)
    {
        if (it->isDirectory())
        {
            traverseSettings(configPath, Poco::Path(it->path()), json);
        }

        else if (it->isFile())
        {
            Poco::Path filePath(it->path());
            std::string filePathStr = filePath.toString();
            std::string configPathStr = configPath.toString();

            if (configPathStr.back() != Poco::Path::separator())
                configPathStr += Poco::Path::separator();

            if (filePathStr.find(configPathStr) == 0)
            {
                std::string relPath = filePathStr.substr(configPathStr.length());
                Poco::Path p(relPath);

                if (p.depth() > 0)
                {
                    std::string key = p.directory(p.depth() - 1);

                    // The uri is sent to the browser inside JSON that is eval'd as a
                    // JS string literal; a native Windows separator would turn
                    // "...\userconfig\..." into the invalid escape "\u" and break
                    // JSON.parse. Emit forward slashes, as the macOS/Online uris do.
                    for (char& c : relPath)
                    {
                        if (c == '\\')
                            c = '/';
                    }

                    Poco::JSON::Object::Ptr item = new Poco::JSON::Object();
                    item->set("stamp", "");
                    item->set("uri", relPath);
                    Poco::JSON::Array::Ptr arr;
                    if (json->has(key))
                        arr = json->getArray(key);
                    else
                    {
                        arr = new Poco::JSON::Array();
                        json->set(key, arr);
                    }
                    arr->add(item);
                }
            }
        }
    }
}

std::string fetchSettingsConfig()
{
    Poco::JSON::Object::Ptr obj = new Poco::JSON::Object();
    obj->set("kind", "user");
    try
    {
        Poco::Path configPath = getConfigPath();
        Poco::Path settingsPath = configPath;
        settingsPath.append("settings");
        traverseSettings(configPath, settingsPath, obj);
        std::ostringstream oss;
        obj->stringify(oss);
        return oss.str();
    }
    catch (const std::exception& ex)
    {
        LOG_ERR("fetchSettingsConfig failed: " << ex.what());
        return "{\"kind\":\"user\"}";
    }
}

void syncSettings(
    const std::function<void(const std::vector<char>&)>& sendFileCallback, bool withSecrets)
{
    try
    {
        Poco::Path base = getConfigPath();

        auto sendFile = [&](const std::string& key) {
            // The group's file named after the group (the one that the Options dialog writes, even
            // when the group's folder holds other files):
            Poco::Path path = base;
            path.append("settings").append("userconfig").append(key).append(key + ".json");

            if (Poco::File(path).exists())
            {
                std::ifstream in(path.toString(), std::ios::binary);
                if (!in.is_open())
                {
                    LOG_ERR("syncSettings failed: Could not open file for key '"
                            << key << "' at " << path.toString());
                    return;
                }
                std::ostringstream ss;
                ss << in.rdbuf();
                std::string content = ss.str();
                if (!withSecrets) {
                    content = SettingsSecrets::redactSettingSecrets(
                        content, ViewSettings::SecretFields);
                    if (content.empty()) {
                        LOG_WRN(
                            "syncSettings: not sending " << key
                            << ", as it does not parse");
                        return;
                    }
                }

                const std::string payload = key + ": " + content;

                sendFileCallback(std::vector<char>(payload.begin(), payload.end()));
                return;
            }
            LOG_TRC("syncSettings failed: no " << key << " found");
        };

        sendFile("viewsetting");
        // browsersetting.json is unused on the desktop apps: the Options
        // dialog's Interface Settings section is hidden, View-menu toggles
        // persist via localStorage, and AI/Zotero/signature credentials live
        // in viewsetting.json. Skip the sync to avoid stale values shadowing
        // anything.
    }
    catch (const std::exception& ex)
    {
        LOG_ERR("syncSettings failed: " << ex.what());
    }
}

Poco::Path getUserConfigRoot()
{
    // The dialog writes through uploadSettings(), which puts a group under
    // settings/<config type>/. The apps have no admin iframe, so the type is
    // always userconfig.
    Poco::Path root = getConfigPath();
    root.append("settings").append("userconfig");
    root.makeDirectory();
    return root;
}

static Poco::Path preferencesPath()
{
    Poco::Path path = getConfigPath();
    path.append("preferences.json");
    return path;
}

// Parse preferences.json. Returns an empty object when the file is missing
// or unreadable.
static Poco::JSON::Object::Ptr readPreferences()
{
    Poco::JSON::Object::Ptr obj;
    try
    {
        const Poco::Path path = preferencesPath();
        if (Poco::File(path).exists())
        {
            std::ifstream in(path.toString(), std::ios::binary);
            if (in.is_open())
            {
                std::ostringstream ss;
                ss << in.rdbuf();
                Poco::JSON::Parser parser;
                obj = parser.parse(ss.str()).extract<Poco::JSON::Object::Ptr>();
            }
        }
    }
    catch (const std::exception&)
    {
        obj = nullptr;
    }
    if (!obj)
        obj = new Poco::JSON::Object();
    return obj;
}

// Write one key into preferences.json, preserving the other keys.
static void writePreference(const std::string& key, const Poco::Dynamic::Var& value)
{
    try
    {
        const Poco::Path path = preferencesPath();
        Poco::JSON::Object::Ptr obj = readPreferences();
        obj->set(key, value);

        Poco::File(path.parent()).createDirectories();
        std::ofstream out(path.toString(), std::ios::trunc);
        if (!out.is_open())
        {
            LOG_ERR("writePreference failed: could not open " << path.toString());
            return;
        }
        obj->stringify(out);
    }
    catch (const std::exception& ex)
    {
        LOG_ERR("writePreference failed: " << ex.what());
    }
}

std::optional<bool> getDarkMode()
{
    try
    {
        const Poco::JSON::Object::Ptr obj = readPreferences();
        if (obj->has("darkMode"))
            return obj->getValue<bool>("darkMode");
    }
    catch (const std::exception& ex)
    {
        LOG_ERR("getDarkMode failed: " << ex.what());
    }
    return std::nullopt;
}

void setDarkMode(bool value)
{
    writePreference("darkMode", value);
}

int getUIZoomPercent()
{
    try
    {
        const Poco::JSON::Object::Ptr obj = readPreferences();
        if (obj->has("uiZoomPercent"))
        {
            const int percent = obj->getValue<int>("uiZoomPercent");
            if (percent > 0)
                return percent;
        }
    }
    catch (const std::exception& ex)
    {
        LOG_ERR("getUIZoomPercent failed: " << ex.what());
    }
    return 0;
}

void setUIZoomPercent(int percent)
{
    writePreference("uiZoomPercent", percent);
}

// The notices that the user chose not to see again, which preferences.json keeps under this key as
// an object that maps each reason to an array of origins (or, for the reason that the app is too
// old, to the app's version at that time):
static char const hiddenServerEditorNoticesKey[] = "hiddenServerEditorNotices";

static std::string serverEditorNoticeEntry(std::string const & reason, std::string const & origin) {
    return reason == EditorFrameScripts::outdatedReason
        ? Util::getCoolVersion() + ' ' + Util::getCoolVersionHash()
        : origin;
}

bool isServerEditorNoticeHidden(std::string const & reason, std::string const & origin) {
    try {
        Poco::JSON::Object::Ptr const notices
            = readPreferences()->getObject(hiddenServerEditorNoticesKey);
        Poco::JSON::Array::Ptr const entries = notices ? notices->getArray(reason) : nullptr;
        if (entries) {
            std::string const entry = serverEditorNoticeEntry(reason, origin);
            for (auto const & value: *entries) {
                if (value.isString() && value.extract<std::string>() == entry) {
                    return true;
                }
            }
        }
    } catch (std::exception const & ex) {
        LOG_ERR("isServerEditorNoticeHidden failed: " << ex.what());
    }
    return false;
}

void hideServerEditorNotice(std::string const & reason, std::string const & origin) {
    try {
        Poco::JSON::Object::Ptr notices
            = readPreferences()->getObject(hiddenServerEditorNoticesKey);
        if (!notices) {
            notices = new Poco::JSON::Object();
        }
        // The version of the app replaces that of an older one:
        Poco::JSON::Array::Ptr entries
            = reason == EditorFrameScripts::outdatedReason ? nullptr : notices->getArray(reason);
        if (!entries) {
            entries = new Poco::JSON::Array();
        }
        entries->add(serverEditorNoticeEntry(reason, origin));
        notices->set(reason, entries);
        writePreference(hiddenServerEditorNoticesKey, notices);
    } catch (std::exception const & ex) {
        LOG_ERR("hideServerEditorNotice failed: " << ex.what());
    }
}

} // namespace Desktop

bool DocumentBroker::installUserPresets()
{
    ASSERT_CORRECT_THREAD();

    // The message goes to the kit through a session's channel, and the kit applies the
    // whole preset directory, so any one session carries it for the document.
    if (_sessions.empty())
        return false;

    // Nothing is staged: an app has no jail, and the engine reads the
    // configuration out of the profile the dialog wrote it to. Create it when
    // there is none yet, as the engine also writes its own settings there and
    // learns where from this message.
    try
    {
        Poco::File(Desktop::getUserConfigRoot()).createDirectories();
    }
    catch (const Poco::Exception& exc)
    {
        LOG_WRN("installUserPresets: cannot create "
                << Desktop::getUserConfigRoot().toString() << ": " << exc.displayText());
        return false;
    }

    // The app's user is alone on the document: what they dropped goes back
    // to the defaults.
    return forwardToChild(_sessions.begin()->second, "addconfig reset");
}

// Every open document reads the same store, so they all take a change to it.
static void applySettingsToOpenDocuments()
{
    std::vector<std::shared_ptr<DocumentBroker>> brokers;
    {
        std::lock_guard<std::mutex> lock(DocBrokersMutex);
        brokers.reserve(DocBrokers.size());
        for (const auto& it : DocBrokers)
        {
            if (it.second)
                brokers.push_back(it.second);
        }
    }

    for (const std::shared_ptr<DocumentBroker>& broker : brokers)
    {
        // The callback runs on the broker's own poll, so it holds the broker weakly and
        // does nothing once the broker is gone.
        broker->addCallback([weakBroker = std::weak_ptr<DocumentBroker>(broker)]
        {
            if (auto docBroker = weakBroker.lock())
                docBroker->installUserPresets();
        });
    }
}

void uploadAndApplySettings(const std::string& payload)
{
    if (Desktop::uploadSettings(payload))
        applySettingsToOpenDocuments();
}

void deleteAndApplySettings(const std::string& relPath)
{
    if (Desktop::deleteSettingsFile(relPath))
        applySettingsToOpenDocuments();
}
