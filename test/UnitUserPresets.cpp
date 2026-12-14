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

/*
 * Unit test for user preset functionality.
 */

#include <config.h>

#include <WopiTestServer.hpp>
#include <Unit.hpp>
#include <lokassert.hpp>
#include <testlog.hpp>
#include <common/FileUtil.hpp>
#include <common/JailUtil.hpp>
#include <wsd/DocumentBroker.hpp>
#include <wsd/Process.hpp>
#include <wsd/ClientSession.hpp>

#include <Poco/Net/HTTPRequest.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

using namespace std::literals;

/// This test ensures that a document which has presets, but whose load is
/// canceled before the presets are installed, gracefully handles the case that
/// the document broker poll no longer exists when the response from async dns
/// arrives and the preset download attempt cannot be attached to the dead
/// poll.
class UnitEarlyDocDeath : public WopiTestServer
{
    using Base = WopiTestServer;

    STATE_ENUM(Phase, Load, WaitDocPresetsInstallStart, DocPresetsInstallStart, WaitDocClose, ResumeDNS, Finish, Done) _phase;

    std::mutex _dns_mutex;
    std::condition_variable _dns_cv;
    bool _dnsResumed = false;

public:
    UnitEarlyDocDeath()
        : Base("UnitEarlyDocDeath")
        , _phase(Phase::Load)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        Base::configure(config);

        // Set to 0 to immediately discard any unused subforkits
        config.setUInt("serverside_config.idle_timeout_secs", 0);
    }

    // Give the preset asset uri the host name presetasset, whatever host the settings list used,
    // so dns requests for them can be identified when they are queried and their resolution
    // delayed until the document load is abandoned.
    void filterRegisterPresetAsset(std::string& uri) override
    {
        TST_LOG("filterRegisterPresetAsset before: " << uri);
        Poco::URI presetUri(uri);
        presetUri.setHost("presetasset");
        uri = presetUri.toString();
        TST_LOG("filterRegisterPresetAsset after: " << uri);
    }

    // delay the resolution of these queries so we can cancel
    // the document load and let the dns complete when the
    // document has cancelled to test we don't crash under
    // this circumstance
    void filterResolveDNS(std::string& query) override
    {
        if (query == "presetasset")
        {
            query = "localhost";
            std::unique_lock<std::mutex> lock(_dns_mutex);
            // Block only the first preset-asset lookup, until the doc broker is
            // destroyed. There are several preset assets, so more lookups arrive
            // later; once resumed we must never block again, or a straggler would
            // re-stall the shared asyncdns thread and hang the next unit test.
            if (!_dnsResumed)
            {
                TST_LOG(
                    "delaying dns resolution of preset host until document broker is destroyed");
                _dns_cv.wait(lock, [this]() { return _dnsResumed; });
                TST_LOG("dns resumed after doc broker destruction");
                if (_phase == Phase::ResumeDNS)
                {
                    TRANSITION_STATE(_phase, Phase::Finish);
                }
            }
        }
    }

    // as soon as presets install starts, then cancel the load of the
    // document.
    void onDocBrokerPresetsInstallStart() override
    {
        TST_LOG("onDocBrokerPresetsInstallStart");
        LOK_ASSERT_STATE(_phase, Phase::WaitDocPresetsInstallStart);
        TRANSITION_STATE(_phase, Phase::DocPresetsInstallStart);
        SocketPoll::wakeupWorld();
    }

    // presets install is delayed until document should be destroyed
    void onDocBrokerPresetsInstallEnd(bool /*success*/) override
    {
        failTest("Document should be destroyed before presets are installed");
    }

    void onDocBrokerDestroy(const std::string& /*docKey*/) override
    {
        LOK_ASSERT_STATE(_phase, Phase::WaitDocClose);
        TRANSITION_STATE(_phase, Phase::ResumeDNS);
        TST_LOG("resume dns resolution after doc broker was destroyed");
        {
            std::unique_lock<std::mutex> lock(_dns_mutex);
            _dnsResumed = true;
        }
        _dns_cv.notify_all();
        SocketPoll::wakeupWorld();
    }

    // document shouldn't get loaded until presets are installed,
    // and we delay preset installation via stalled dns lookup
    // and cancel the load, so the doc should never get loaded
    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');
        failTest("Document should not get loaded.");
        return true;
    }

    void configCheckFileInfo(const Poco::Net::HTTPRequest& request,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        const Poco::URI uriReq(request.getURI());
        Poco::JSON::Object::Ptr userSettings = new Poco::JSON::Object();
        std::string uri = helpers::getTestServerURI() + "/wopi/settings/userconfig.json?testname=UnitEarlyDocDeath";
        userSettings->set("uri", Util::trim(uri));
        userSettings->set("stamp", "something");
        fileInfo->set("UserSettings", userSettings);
    }

    std::map<std::string, std::string>
        parallelizeCheckInfo(const Poco::Net::HTTPRequest& request,
                             std::istream& /*message*/,
                             const std::shared_ptr<StreamSocket>& /*socket*/) override
    {
        std::string uri = Uri::decode(request.getURI());
        TST_LOG("parallelizeCheckInfo requested: " << uri);
        return std::map<std::string, std::string>{
            {"wopiSrc", "/wopi/files/0"},
            {"accessToken", "anything"},
            {"noAuthHeader", ""},
            {"permission", ""},
            {"configid", ""}
        };
    }

    // on loading this document, a new subforkit is needed, so that should
    // be created on demand, and then the document loaded via that subforkit
    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                // Always transition before issuing commands.
                TRANSITION_STATE(_phase, Phase::WaitDocPresetsInstallStart);

                TST_LOG("Creating first connection");
                initWebsocket("/wopi/files/0?access_token=anything");

                TST_LOG("Loading view");
                WSD_CMD_BY_CONNECTION_INDEX(0, "load url=" + getWopiSrc());
                break;
            }
            case Phase::DocPresetsInstallStart:
                TRANSITION_STATE(_phase, Phase::WaitDocClose);
                TST_LOG("Close document just after preset install starts");
                WSD_CMD_BY_CONNECTION_INDEX(0, "closedocument");
                break;
            case Phase::WaitDocPresetsInstallStart:
            case Phase::WaitDocClose:
            case Phase::ResumeDNS:
            case Phase::Done:
            {
                // just wait for the results
                break;
            }
            case Phase::Finish:
            {
                TRANSITION_STATE(_phase, Phase::Done);
                passTest("Document load successfully abandoned");
            }
        }
    }
};

/// Advertises a single SPIF security-label policy in the UserSettings "spif"
/// group, serves it, and asserts the install machinery fetched it (so the host's
/// spif group is delivered into the jail's user config dir like the other groups).
class UnitSpifPreset : public WopiTestServer
{
    using Base = WopiTestServer;

    STATE_ENUM(Phase, Load, WaitInstall, Done) _phase;

    bool _spifAssetRequested = false;

public:
    UnitSpifPreset()
        : Base("UnitSpifPreset")
        , _phase(Phase::Load)
    {
    }

    // Point the document's UserSettings at our settings JSON.
    void configCheckFileInfo(const Poco::Net::HTTPRequest& /*request*/,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        Poco::JSON::Object::Ptr userSettings = new Poco::JSON::Object();
        std::string uri =
            helpers::getTestServerURI() + "/wopi/settings/userconfig.json?testname=UnitSpifPreset";
        userSettings->set("uri", Util::trim(uri));
        userSettings->set("stamp", "spifstamp");
        fileInfo->set("UserSettings", userSettings);
    }

    // Serve the settings JSON (advertising the spif group) and the policy asset.
    bool handleHttpGetRequest(const Poco::Net::HTTPRequest& request,
                              const std::shared_ptr<StreamSocket>& socket) override
    {
        const Poco::URI uriReq(request.getURI());
        const std::string path = uriReq.getPath();

        if (path == "/wopi/settings/userconfig.json")
        {
            const std::string assetUri =
                helpers::getTestServerURI()
                + "/wopi/settings/systemconfig/spif/spif-test.xml?testname=UnitSpifPreset";
            const std::string json =
                "{\"kind\":\"user\",\"spif\":[{\"uri\":\"" + assetUri + "\",\"stamp\":\"s1\"}]}";
            TST_LOG("Serving userconfig.json: " << json);
            http::Response httpResponse(http::StatusCode::OK);
            httpResponse.setBody(json, "application/json; charset=utf-8");
            socket->sendAndShutdown(httpResponse);
            return true;
        }

        if (path.find("/spif/") != std::string::npos)
        {
            _spifAssetRequested = true;
            TST_LOG("Serving SPIF policy asset: " << path);
            static constexpr auto spif =
                "<?xml version=\"1.0\" encoding=\"utf-8\"?>"
                "<spif:SPIF xmlns:spif=\"http://www.xmlspif.org/spif\" schemaVersion=\"1.0\" "
                "version=\"1\"><spif:securityPolicyId name=\"Test\" id=\"1.2.3\" />"
                "</spif:SPIF>"sv;
            http::Response httpResponse(http::StatusCode::OK);
            httpResponse.setBody(std::string(spif), "application/xml; charset=utf-8");
            socket->sendAndShutdown(httpResponse);
            return true;
        }

        return Base::handleHttpGetRequest(request, socket);
    }

    void onDocBrokerPresetsInstallEnd(bool success) override
    {
        TST_LOG("onDocBrokerPresetsInstallEnd: success=" << success);
        LOK_ASSERT_STATE(_phase, Phase::WaitInstall);
        LOK_ASSERT_MESSAGE("preset install should succeed", success);
        LOK_ASSERT_MESSAGE("the spif policy asset should have been fetched", _spifAssetRequested);
        TRANSITION_STATE(_phase, Phase::Done);
        passTest("spif preset group installed");
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitInstall);
                TST_LOG("Creating connection and loading view");
                initWebsocket("/wopi/files/0?access_token=anything");
                WSD_CMD_BY_CONNECTION_INDEX(0, "load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitInstall:
            case Phase::Done:
                break;
        }
    }
};

/// Two people open the same document, each with settings of their own.
///
/// Both users' settings are fetched, because the browser settings are per
/// session, but the presets are installed once: one document is one kit and
/// one configuration, and it is the first user's. The second user's dialog
/// still shows what they saved, because it reads that back from the host
/// rather than from the kit, so their setting looks applied while the
/// document goes on checking with the first user's.
class UnitSecondUserPresets : public WopiTestServer
{
    using Base = WopiTestServer;

    STATE_ENUM(Phase, Load, WaitFirstInstall, SecondView, WaitSecondView, Done) _phase;

    /// The users whose settings the server was asked for.
    std::set<std::string> _settingsAsked;
    int _installs = 0;
    int _viewsLoaded = 0;
    /// The userpresetsapplied answers the clients were given.
    std::vector<std::string> _presetsApplied;
    /// And the documentsettingslive ones, which change as people arrive.
    std::vector<std::string> _settingsLive;

public:
    UnitSecondUserPresets()
        : Base("UnitSecondUserPresets")
        , _phase(Phase::Load)
    {
    }

    static std::string userOf(const Poco::URI& uri, const std::string& name)
    {
        for (const auto& parameter : uri.getQueryParameters())
        {
            if (parameter.first == name)
                return parameter.second;
        }
        return std::string();
    }

    /// The access token names the user, so the two views are two people, each
    /// with a settings store of their own.
    void configCheckFileInfo(const Poco::Net::HTTPRequest& request,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        const std::string user = userOf(Poco::URI(request.getURI()), "access_token");
        fileInfo->set("UserId", user);
        fileInfo->set("UserFriendlyName", user);

        Poco::JSON::Object::Ptr userSettings = new Poco::JSON::Object();
        std::string uri = helpers::getTestServerURI() + "/wopi/settings/userconfig.json?user="
                          + user + "&testname=UnitSecondUserPresets";
        userSettings->set("uri", Util::trim(uri));
        userSettings->set("stamp", user);
        fileInfo->set("UserSettings", userSettings);
    }

    bool handleHttpGetRequest(const Poco::Net::HTTPRequest& request,
                              const std::shared_ptr<StreamSocket>& socket) override
    {
        const Poco::URI uriReq(request.getURI());
        if (uriReq.getPath() == "/wopi/settings/userconfig.json")
        {
            const std::string user = userOf(uriReq, "user");
            TST_LOG("Settings asked for user [" << user << ']');
            _settingsAsked.insert(user);

            http::Response httpResponse(http::StatusCode::OK);
            httpResponse.setBody("{\"kind\":\"user\"}", "application/json; charset=utf-8");
            socket->sendAndShutdown(httpResponse);
            return true;
        }

        return Base::handleHttpGetRequest(request, socket);
    }

    /// The dialog is told whether the document is running with this user's
    /// own settings, so it can say that a change will only show in the next
    /// document rather than leave them wondering.
    bool onFilterSendWebSocketMessage(std::string_view data, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        constexpr std::string_view prefix = "userpresetsapplied: ";
        if (data.rfind(prefix, 0) == 0)
        {
            const std::string value(data.substr(prefix.size()));
            TST_LOG("Client told userpresetsapplied: " << value);
            _presetsApplied.push_back(value);
        }

        constexpr std::string_view livePrefix = "documentsettingslive: ";
        if (data.rfind(livePrefix, 0) == 0)
        {
            const std::string value(data.substr(livePrefix.size()));
            TST_LOG("Client told documentsettingslive: " << value);
            _settingsLive.push_back(value);
        }
        return false;
    }

    void onDocBrokerPresetsInstallEnd(bool success) override
    {
        ++_installs;
        TST_LOG("onDocBrokerPresetsInstallEnd: success=" << success
                                                         << " install #" << _installs);
        LOK_ASSERT_MESSAGE("the presets should install", success);
    }

    void onDocBrokerViewLoaded(const std::string&,
                               const std::shared_ptr<ClientSession>&) override
    {
        ++_viewsLoaded;
        TST_LOG("onDocBrokerViewLoaded: " << _viewsLoaded << " view(s), "
                                          << _installs << " preset install(s)");

        if (_viewsLoaded == 1)
        {
            LOK_ASSERT_STATE(_phase, Phase::WaitFirstInstall);
            LOK_ASSERT_EQUAL(1, _installs);
            TRANSITION_STATE(_phase, Phase::SecondView);
            return;
        }

        LOK_ASSERT_STATE(_phase, Phase::WaitSecondView);

        // A document does not load until its presets are installed, so by the
        // time the second view is up a second install would have finished.
        // There is only ever one: the configuration this document checks with
        // is the one the first user brought.
        LOK_ASSERT_EQUAL(1, _installs);

        // Both users' settings were fetched all the same - the browser
        // settings are per session - so an untouched second user's store is
        // not what makes their options do nothing.
        LOK_ASSERT_MESSAGE("both users' settings should have been fetched",
                           _settingsAsked.count("first") == 1
                               && _settingsAsked.count("second") == 1);

        // And each is told which of the two they are, so the dialog can say
        // what a change will do.
        LOK_ASSERT_EQUAL(static_cast<std::size_t>(2), _presetsApplied.size());
        LOK_ASSERT_EQUAL(std::string("true"), _presetsApplied[0]);
        LOK_ASSERT_EQUAL(std::string("false"), _presetsApplied[1]);

        // Alone, the first user's change would have been felt here; once the
        // second arrives it would not, and both are told so.
        LOK_ASSERT_EQUAL(static_cast<std::size_t>(3), _settingsLive.size());
        LOK_ASSERT_EQUAL(std::string("true"), _settingsLive[0]);
        LOK_ASSERT_EQUAL(std::string("false"), _settingsLive[1]);
        LOK_ASSERT_EQUAL(std::string("false"), _settingsLive[2]);

        TRANSITION_STATE(_phase, Phase::Done);
        passTest("the second user's presets are not installed");
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitFirstInstall);
                TST_LOG("First user opens the document");
                initWebsocket("/wopi/files/0?access_token=first");
                WSD_CMD_BY_CONNECTION_INDEX(0, "load url=" + getWopiSrc());
                break;
            }
            case Phase::SecondView:
            {
                TRANSITION_STATE(_phase, Phase::WaitSecondView);
                TST_LOG("Second user joins the same document");
                // A connection of their own, with their own token: the doc key
                // is the WOPISrc path, so the token names the user without
                // making it a different document. initWebsocket puts the new
                // connection at index 0.
                initWebsocket("/wopi/files/0?access_token=second");
                WSD_CMD_BY_CONNECTION_INDEX(0, "load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitFirstInstall:
            case Phase::WaitSecondView:
            case Phase::Done:
                break;
        }
    }
};

/// A user alone on a document asks for their settings to be read again, which
/// is what the dialog does after writing them: a document reads them when it
/// opens, so without this a change waits for the next one.
class UnitLoneUserReloadsPresets : public WopiTestServer
{
    using Base = WopiTestServer;

    STATE_ENUM(Phase, Load, WaitInstall, Reload, WaitReload, Done) _phase;

    int _installs = 0;

public:
    UnitLoneUserReloadsPresets()
        : Base("UnitLoneUserReloadsPresets")
        , _phase(Phase::Load)
    {
    }

    void configCheckFileInfo(const Poco::Net::HTTPRequest& /*request*/,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        Poco::JSON::Object::Ptr userSettings = new Poco::JSON::Object();
        std::string uri = helpers::getTestServerURI()
                          + "/wopi/settings/userconfig.json?testname=UnitLoneUserReloadsPresets";
        userSettings->set("uri", Util::trim(uri));
        userSettings->set("stamp", "lonestamp");
        fileInfo->set("UserSettings", userSettings);
    }

    bool handleHttpGetRequest(const Poco::Net::HTTPRequest& request,
                              const std::shared_ptr<StreamSocket>& socket) override
    {
        const Poco::URI uriReq(request.getURI());
        if (uriReq.getPath() == "/wopi/settings/userconfig.json")
        {
            http::Response httpResponse(http::StatusCode::OK);
            httpResponse.setBody("{\"kind\":\"user\"}", "application/json; charset=utf-8");
            socket->sendAndShutdown(httpResponse);
            return true;
        }

        return Base::handleHttpGetRequest(request, socket);
    }

    void onDocBrokerPresetsInstallEnd(bool success) override
    {
        ++_installs;
        TST_LOG("onDocBrokerPresetsInstallEnd: success=" << success << " install #" << _installs);
        LOK_ASSERT_MESSAGE("the presets should install", success);

        if (_installs < 2)
            return;

        LOK_ASSERT_STATE(_phase, Phase::WaitReload);
        TRANSITION_STATE(_phase, Phase::Done);
        passTest("a lone session has its settings read again");
    }

    void onDocBrokerViewLoaded(const std::string&,
                               const std::shared_ptr<ClientSession>&) override
    {
        if (_phase != Phase::WaitInstall)
            return;

        LOK_ASSERT_EQUAL(1, _installs);
        TRANSITION_STATE(_phase, Phase::Reload);
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitInstall);
                TST_LOG("Opening the document");
                initWebsocket("/wopi/files/0?access_token=lone");
                WSD_CMD_BY_CONNECTION_INDEX(0, "load url=" + getWopiSrc());
                break;
            }
            case Phase::Reload:
            {
                TRANSITION_STATE(_phase, Phase::WaitReload);
                TST_LOG("The settings dialog has saved, so ask for them again");
                WSD_CMD_BY_CONNECTION_INDEX(0, "reloadconfig");
                break;
            }
            case Phase::WaitInstall:
            case Phase::WaitReload:
            case Phase::Done:
                break;
        }
    }
};

/// A host that has no settings for the user, as its CheckFileInfo gives no UserSettings, is sent
/// none when the document closes. Before, it was sent the user's standard.dic.
class UnitNoUserSettingsNoUpload : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadStatus, WaitDestroy, Done) _phase;

    std::atomic<int> _settingsUploads;

public:
    UnitNoUserSettingsNoUpload()
        : WopiTestServer("UnitNoUserSettingsNoUpload")
        , _phase(Phase::Load)
        , _settingsUploads(0)
    {
    }

    bool handleHttpRequest(const Poco::Net::HTTPRequest& request, std::istream& message,
                           const std::shared_ptr<StreamSocket>& socket) override
    {
        if (request.getURI().find("/settings/upload") != std::string::npos)
        {
            ++_settingsUploads;
            TST_LOG("Settings upload: " << request.getURI());
        }

        return WopiTestServer::handleHttpRequest(request, message, socket);
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::WaitLoadStatus);
        TRANSITION_STATE(_phase, Phase::WaitDestroy);

        // The user's dictionary, as the Kit writes it once the user adds a word.
        const std::string wordbook = FileUtil::buildLocalPathToJail(
            JailUtil::isMountNamespacesEnabled(), getJailRoot(), "/tmp/user/user/wordbook/");
        TST_LOG("Writing standard.dic in " << wordbook);
        std::ofstream(wordbook + "/standard.dic") << "OOoUserDict1\nlang: <none>\n---\nword\n";

        WSD_CMD("closedocument");
        return true;
    }

    void onDocBrokerDestroy(const std::string& docKey) override
    {
        LOK_ASSERT_STATE(_phase, Phase::WaitDestroy);
        TRANSITION_STATE(_phase, Phase::Done);

        LOK_ASSERT_EQUAL_MESSAGE("Expected no settings uploaded to a host without settings", 0,
                                 _settingsUploads.load());
        passTest("Nothing was uploaded to the settings of a host without settings");
        WopiTestServer::onDocBrokerDestroy(docKey);
    }

    void invokeWSDTest() override
    {
        if (_phase == Phase::Load)
        {
            TRANSITION_STATE(_phase, Phase::WaitLoadStatus);
            initWebsocket("/wopi/files/0?access_token=anything");
            WSD_CMD("load url=" + getWopiSrc());
        }
    }
};

namespace
{
/// The fileId under which the host receives the user dictionary.
constexpr std::string_view WordbookFileId = "/settings/userconfig/wordbook/standard.dic";

/// The fileId of a preset upload, or an empty string for any other request.
std::string presetUploadFileId(const Poco::Net::HTTPRequest& request)
{
    const Poco::URI uri(request.getURI());
    if (uri.getPath() != "/wopi/settings/upload")
        return std::string();

    for (const auto& parameter : uri.getQueryParameters())
    {
        if (parameter.first == "fileId")
            return parameter.second;
    }
    return std::string();
}

/// The directory of the user configuration inside the jail of the document of the session, or
/// an empty string when the session has no document.
std::string jailConfigPath(const std::shared_ptr<ClientSession>& session)
{
    const std::shared_ptr<DocumentBroker> docBroker = session->getDocumentBroker();
    if (!docBroker)
        return std::string();
    return FileUtil::buildLocalPathToJail(JailUtil::isMountNamespacesEnabled(),
                                          docBroker->getJailRoot(), JAILED_CONFIG_ROOT);
}

/// Writes the user dictionary in the jail with the given words, in the format the engine
/// stores it in. The engine adds a word only once its background spell check has marked it,
/// so the tests write the dictionary themselves.
void writeJailWordbook(const std::string& configPath, const std::vector<std::string>& words)
{
    const std::string directory = configPath + "wordbook";
    std::filesystem::create_directories(directory);
    std::ofstream file(directory + "/standard.dic", std::ios::trunc);
    file << "OOoUserDict1\nlang: <none>\ntype: positive\n---\n";
    for (const std::string& word : words)
        file << word << '\n';
}
} // namespace

/// A word added to the user dictionary reaches the host while the document is still open. The
/// settings dialog reads the dictionary from the host, so it shows the word without a reopen.
/// The engine saves the user's settings when it stores a dictionary; toggling AutoCorrect While
/// Typing stands in for that, both are announced the same way.
class UnitWordbookLiveUpload : public WopiTestServer
{
    using Base = WopiTestServer;

    STATE_ENUM(Phase, Load, WaitLoad, AddWord, WaitUpload, Done) _phase;

    std::string _jailConfigPath;

public:
    UnitWordbookLiveUpload()
        : Base("UnitWordbookLiveUpload")
        , _phase(Phase::Load)
    {
    }

    void configCheckFileInfo(const Poco::Net::HTTPRequest& /*request*/,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        // Presets go only to a host that has settings for the user.
        Poco::JSON::Object::Ptr userSettings = new Poco::JSON::Object();
        std::string uri = helpers::getTestServerURI()
                          + "/wopi/settings/userconfig.json?testname=UnitWordbookLiveUpload";
        userSettings->set("uri", Util::trim(uri));
        userSettings->set("stamp", "wordbookstamp");
        fileInfo->set("UserSettings", userSettings);
    }

    bool handleHttpGetRequest(const Poco::Net::HTTPRequest& request,
                              const std::shared_ptr<StreamSocket>& socket) override
    {
        const Poco::URI uriReq(request.getURI());
        if (uriReq.getPath() == "/wopi/settings/userconfig.json")
        {
            http::Response httpResponse(http::StatusCode::OK);
            httpResponse.setBody("{\"kind\":\"user\"}", "application/json; charset=utf-8");
            socket->sendAndShutdown(httpResponse);
            return true;
        }
        return Base::handleHttpGetRequest(request, socket);
    }

    bool handleHttpPostRequest(const Poco::Net::HTTPRequest& request, std::istream& message,
                               const std::shared_ptr<StreamSocket>& socket) override
    {
        const std::string fileId = presetUploadFileId(request);
        if (fileId.empty())
            return Base::handleHttpPostRequest(request, message, socket);

        const std::string body(std::istreambuf_iterator<char>(message), {});
        TST_LOG("Preset upload of [" << fileId << "]: " << body);
        http::Response httpResponse(http::StatusCode::OK);
        socket->sendAndShutdown(httpResponse);

        if (fileId == WordbookFileId)
        {
            LOK_ASSERT_STATE(_phase, Phase::WaitUpload);
            LOK_ASSERT_MESSAGE("the uploaded dictionary should hold the new word",
                               body.find("Plorkvane") != std::string::npos);
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("the dictionary reached the host while the document is open");
        }
        return true;
    }

    void onDocBrokerViewLoaded(const std::string&,
                               const std::shared_ptr<ClientSession>& session) override
    {
        LOK_ASSERT_STATE(_phase, Phase::WaitLoad);
        _jailConfigPath = jailConfigPath(session);
        LOK_ASSERT_MESSAGE("the session should have a document", !_jailConfigPath.empty());
        TRANSITION_STATE(_phase, Phase::AddWord);
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoad);
                initWebsocket("/wopi/files/0?access_token=anything");
                WSD_CMD_BY_CONNECTION_INDEX(0, "load url=" + getWopiSrc());
                break;
            }
            case Phase::AddWord:
            {
                TRANSITION_STATE(_phase, Phase::WaitUpload);
                writeJailWordbook(_jailConfigPath, { "Plorkvane" });
                WSD_CMD_BY_CONNECTION_INDEX(0, "uno .uno:OnlineAutoFormat");
                break;
            }
            case Phase::WaitLoad:
            case Phase::WaitUpload:
            case Phase::Done:
                break;
        }
    }
};

namespace
{
/// The name of the AutoCorrect list the host keeps for the user.
constexpr std::string_view AutocorrFileName = "acor_en-US.dat";

/// The fileId under which the host receives that list.
constexpr std::string_view AutocorrFileId = "/settings/userconfig/autocorr/acor_en-US.dat";

/// The fileId under which the host receives the configuration the engine wrote.
constexpr std::string_view RegistryFileId = "/settings/userconfig/xcu/registrymodifications.xcu";
} // namespace

/// The AutoCorrect Replace and Exception lists round-trip like the other user settings: the
/// host's list is installed into the jail where the engine looks for it, and once an AutoCorrect
/// setting changes, the list and the configuration go back to the host while the document is
/// still open. Toggling AutoCorrect While Typing stands in for the dialog, both persist the
/// same way; the test writes the list into the jail itself, as a change in the dialog would.
class UnitAutocorrRoundTrip : public WopiTestServer
{
    using Base = WopiTestServer;

    STATE_ENUM(Phase, Load, WaitLoad, Toggle, WaitUpload, Done) _phase;

    std::string _jailConfigPath;
    bool _listUploaded = false;
    bool _registryUploaded = false;

public:
    UnitAutocorrRoundTrip()
        : Base("UnitAutocorrRoundTrip")
        , _phase(Phase::Load)
    {
    }

    void configCheckFileInfo(const Poco::Net::HTTPRequest& /*request*/,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        Poco::JSON::Object::Ptr userSettings = new Poco::JSON::Object();
        std::string uri = helpers::getTestServerURI()
                          + "/wopi/settings/userconfig.json?testname=UnitAutocorrRoundTrip";
        userSettings->set("uri", Util::trim(uri));
        userSettings->set("stamp", "autocorrstamp");
        fileInfo->set("UserSettings", userSettings);
    }

    bool handleHttpGetRequest(const Poco::Net::HTTPRequest& request,
                              const std::shared_ptr<StreamSocket>& socket) override
    {
        const Poco::URI uriReq(request.getURI());
        const std::string path = uriReq.getPath();
        if (path == "/wopi/settings/userconfig.json")
        {
            std::string assetUri = helpers::getTestServerURI()
                                   + "/wopi/settings/userconfig/autocorr/"
                                   + std::string(AutocorrFileName)
                                   + "?testname=UnitAutocorrRoundTrip";
            Util::trim(assetUri);
            const std::string json = "{\"kind\":\"user\",\"autocorr\":[{\"uri\":\"" + assetUri
                                     + "\",\"stamp\":\"s1\"}]}";
            TST_LOG("Serving userconfig.json: " << json);
            http::Response httpResponse(http::StatusCode::OK);
            httpResponse.setBody(json, "application/json; charset=utf-8");
            socket->sendAndShutdown(httpResponse);
            return true;
        }

        if (path.ends_with(AutocorrFileName))
        {
            TST_LOG("Serving the AutoCorrect list: " << path);
            http::Response httpResponse(http::StatusCode::OK);
            httpResponse.setBody("host-list", "application/octet-stream");
            socket->sendAndShutdown(httpResponse);
            return true;
        }

        return Base::handleHttpGetRequest(request, socket);
    }

    bool handleHttpPostRequest(const Poco::Net::HTTPRequest& request, std::istream& message,
                               const std::shared_ptr<StreamSocket>& socket) override
    {
        const std::string fileId = presetUploadFileId(request);
        if (fileId.empty())
            return Base::handleHttpPostRequest(request, message, socket);

        const std::string body(std::istreambuf_iterator<char>(message), {});
        TST_LOG("Preset upload of [" << fileId << "]: " << body.size() << " bytes");
        http::Response httpResponse(http::StatusCode::OK);
        socket->sendAndShutdown(httpResponse);

        LOK_ASSERT_MESSAGE("only the lists of the AutoCorrect directory should go up",
                           fileId.find("scratch.tmp") == std::string::npos);

        if (fileId == AutocorrFileId)
        {
            LOK_ASSERT_STATE(_phase, Phase::WaitUpload);
            LOK_ASSERT_EQUAL_MESSAGE("the changed list should go up", std::string("changed-list"),
                                     body);
            _listUploaded = true;
        }
        else if (fileId == RegistryFileId)
        {
            LOK_ASSERT_STATE(_phase, Phase::WaitUpload);
            LOK_ASSERT_MESSAGE("the uploaded configuration should hold the AutoCorrect change",
                               body.find("/org.openoffice.Office.Writer/AutoFunction")
                                   != std::string::npos);
            _registryUploaded = true;
        }

        if (_listUploaded && _registryUploaded)
        {
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("the AutoCorrect settings reached the host while the document is open");
        }
        return true;
    }

    void onDocBrokerViewLoaded(const std::string&,
                               const std::shared_ptr<ClientSession>& session) override
    {
        LOK_ASSERT_STATE(_phase, Phase::WaitLoad);
        _jailConfigPath = jailConfigPath(session);
        LOK_ASSERT_MESSAGE("the session should have a document", !_jailConfigPath.empty());

        // The host's list is where the engine looks for the user's lists.
        std::ifstream file(_jailConfigPath + "autocorr/" + std::string(AutocorrFileName));
        const std::string content(std::istreambuf_iterator<char>(file), {});
        LOK_ASSERT_EQUAL_MESSAGE("the host's AutoCorrect list should be in the jail",
                                 std::string("host-list"), content);
        TRANSITION_STATE(_phase, Phase::Toggle);
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoad);
                initWebsocket("/wopi/files/0?access_token=anything");
                WSD_CMD_BY_CONNECTION_INDEX(0, "load url=" + getWopiSrc());
                break;
            }
            case Phase::Toggle:
            {
                TRANSITION_STATE(_phase, Phase::WaitUpload);
                {
                    std::ofstream file(_jailConfigPath + "autocorr/"
                                           + std::string(AutocorrFileName),
                                       std::ios::trunc);
                    file << "changed-list";
                }
                // Something the engine leaves beside the lists stays in the jail.
                {
                    std::ofstream file(_jailConfigPath + "autocorr/scratch.tmp", std::ios::trunc);
                    file << "scratch";
                }
                WSD_CMD_BY_CONNECTION_INDEX(0, "uno .uno:OnlineAutoFormat");
                break;
            }
            case Phase::WaitLoad:
            case Phase::WaitUpload:
            case Phase::Done:
                break;
        }
    }
};

/// Everyone on a document shares the configuration of the user who opened it, but only that
/// user may change it: another user's attempt is refused with a message. The lists and
/// dictionaries go up only with the owner's saved change, not when anyone leaves.
class UnitAutocorrOtherUser : public WopiTestServer
{
    using Base = WopiTestServer;

    STATE_ENUM(Phase, Load, WaitFirstView, SecondView, WaitSecondView, OtherToggles,
               WaitOtherToggled, WaitOtherLeft, OwnerToggles, WaitUpload, Done)
    _phase;

    std::string _jailConfigPath;
    std::chrono::steady_clock::time_point _otherLeft;
    bool _listUploaded = false;
    bool _registryUploaded = false;
    bool _wordbookUploaded = false;

public:
    UnitAutocorrOtherUser()
        : Base("UnitAutocorrOtherUser")
        , _phase(Phase::Load)
    {
    }

    /// The access token names the user, so the two views are two people, each
    /// with a settings store of their own.
    void configCheckFileInfo(const Poco::Net::HTTPRequest& request,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        const std::string user
            = UnitSecondUserPresets::userOf(Poco::URI(request.getURI()), "access_token");
        fileInfo->set("UserId", user);
        fileInfo->set("UserFriendlyName", user);

        Poco::JSON::Object::Ptr userSettings = new Poco::JSON::Object();
        std::string uri = helpers::getTestServerURI() + "/wopi/settings/userconfig.json?user="
                          + user + "&testname=UnitAutocorrOtherUser";
        userSettings->set("uri", Util::trim(uri));
        userSettings->set("stamp", user);
        fileInfo->set("UserSettings", userSettings);
    }

    bool handleHttpGetRequest(const Poco::Net::HTTPRequest& request,
                              const std::shared_ptr<StreamSocket>& socket) override
    {
        const Poco::URI uriReq(request.getURI());
        const std::string path = uriReq.getPath();
        if (path == "/wopi/settings/userconfig.json")
        {
            std::string assetUri = helpers::getTestServerURI()
                                   + "/wopi/settings/userconfig/autocorr/"
                                   + std::string(AutocorrFileName)
                                   + "?testname=UnitAutocorrOtherUser";
            Util::trim(assetUri);
            const std::string json = "{\"kind\":\"user\",\"autocorr\":[{\"uri\":\"" + assetUri
                                     + "\",\"stamp\":\"s1\"}]}";
            http::Response httpResponse(http::StatusCode::OK);
            httpResponse.setBody(json, "application/json; charset=utf-8");
            socket->sendAndShutdown(httpResponse);
            return true;
        }

        if (path.ends_with(AutocorrFileName))
        {
            http::Response httpResponse(http::StatusCode::OK);
            httpResponse.setBody("host-list", "application/octet-stream");
            socket->sendAndShutdown(httpResponse);
            return true;
        }

        return Base::handleHttpGetRequest(request, socket);
    }

    bool handleHttpPostRequest(const Poco::Net::HTTPRequest& request, std::istream& message,
                               const std::shared_ptr<StreamSocket>& socket) override
    {
        const std::string fileId = presetUploadFileId(request);
        if (fileId.empty())
            return Base::handleHttpPostRequest(request, message, socket);

        const std::string body(std::istreambuf_iterator<char>(message), {});
        TST_LOG("Preset upload of [" << fileId << "] in phase " << name(_phase));
        http::Response httpResponse(http::StatusCode::OK);
        socket->sendAndShutdown(httpResponse);

        if (fileId != AutocorrFileId && fileId != RegistryFileId && fileId != WordbookFileId)
            return true;

        // Without the accompanying fix in place, this test would have failed, as
        // the other user's change went up into the owner's store.
        LOK_ASSERT_STATE(_phase, Phase::WaitUpload);
        if (fileId == AutocorrFileId)
        {
            LOK_ASSERT_EQUAL_MESSAGE("the list as the owner sees it should go up",
                                     std::string("other-list"), body);
            _listUploaded = true;
        }
        else if (fileId == WordbookFileId)
        {
            LOK_ASSERT_MESSAGE("the dictionary as the owner has it should go up",
                               body.find("Otherword") != std::string::npos);
            _wordbookUploaded = true;
        }
        else
        {
            // The owner turned While Typing off. Without the accompanying fix in
            // place, this test would have failed, as the other user had turned it
            // off already, and the owner's toggle turned it back on.
            LOK_ASSERT_MESSAGE("only the owner's change should be in the settings",
                               body.find("ByInput\"><prop oor:name=\"Enable\" oor:op=\"fuse\">"
                                         "<value>false")
                                   != std::string::npos);
            _registryUploaded = true;
        }

        if (_listUploaded && _registryUploaded && _wordbookUploaded)
        {
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("only the owner's change reached the owner's settings");
        }
        return true;
    }

    void onDocBrokerViewLoaded(const std::string&,
                               const std::shared_ptr<ClientSession>& session) override
    {
        if (_phase == Phase::WaitFirstView)
        {
            LOK_ASSERT_MESSAGE("the owner's view should change the settings",
                               session->isUserSettingsOwner());
            LOK_ASSERT_EQUAL(std::string("true"), session->getUserPersistenceState());
            _jailConfigPath = jailConfigPath(session);
            LOK_ASSERT_MESSAGE("the session should have a document", !_jailConfigPath.empty());
            TRANSITION_STATE(_phase, Phase::SecondView);
            return;
        }

        LOK_ASSERT_STATE(_phase, Phase::WaitSecondView);
        LOK_ASSERT_MESSAGE("the other user's view should not change the settings",
                           !session->isUserSettingsOwner());
        // Not as a guest, though, which the dialogs tell them apart by.
        LOK_ASSERT_EQUAL(std::string("otheruser"), session->getUserPersistenceState());
        TRANSITION_STATE(_phase, Phase::OtherToggles);
    }

    /// The toggle is done once its new state is reported.
    bool onFilterSendWebSocketMessage(std::string_view data, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (_phase == Phase::WaitOtherToggled
            && data.find("only they can change them") != std::string_view::npos)
        {
            TRANSITION_STATE(_phase, Phase::WaitOtherLeft);
            // The other user leaves; their connection is at index 0.
            deleteSocketAt(0);
        }
        return false;
    }

    void onDocBrokerRemoveSession(const std::string&,
                                  const std::shared_ptr<ClientSession>&) override
    {
        if (_phase != Phase::WaitOtherLeft)
            return;

        _otherLeft = std::chrono::steady_clock::now();
        TRANSITION_STATE(_phase, Phase::OwnerToggles);
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitFirstView);
                initWebsocket("/wopi/files/0?access_token=first");
                WSD_CMD_BY_CONNECTION_INDEX(0, "load url=" + getWopiSrc());
                break;
            }
            case Phase::SecondView:
            {
                TRANSITION_STATE(_phase, Phase::WaitSecondView);
                // initWebsocket puts the new connection at index 0.
                initWebsocket("/wopi/files/0?access_token=second");
                WSD_CMD_BY_CONNECTION_INDEX(0, "load url=" + getWopiSrc());
                break;
            }
            case Phase::OtherToggles:
            {
                TRANSITION_STATE(_phase, Phase::WaitOtherToggled);
                // The shared list and dictionary change in the jail, and the other
                // user tries to change an option.
                {
                    std::ofstream file(_jailConfigPath + "autocorr/"
                                           + std::string(AutocorrFileName),
                                       std::ios::trunc);
                    file << "other-list";
                }
                writeJailWordbook(_jailConfigPath, { "Otherword" });
                WSD_CMD_BY_CONNECTION_INDEX(0, "uno .uno:OnlineAutoFormat");
                break;
            }
            case Phase::OwnerToggles:
            {
                // Give an upload on the other user's leaving the time to arrive
                // while the owner has done nothing yet.
                if (std::chrono::steady_clock::now() - _otherLeft < std::chrono::seconds(2))
                    break;

                TRANSITION_STATE(_phase, Phase::WaitUpload);
                WSD_CMD_BY_CONNECTION_INDEX(1, "uno .uno:OnlineAutoFormat");
                break;
            }
            case Phase::WaitFirstView:
            case Phase::WaitSecondView:
            case Phase::WaitOtherToggled:
            case Phase::WaitOtherLeft:
            case Phase::WaitUpload:
            case Phase::Done:
                break;
        }
    }
};

/// A document opened first by a user without settings runs with nobody's, so anyone may change
/// them for as long as it is open: that user and one with settings of their own who joins later,
/// rather than being told to sign in or that the settings are someone else's.
class UnitNoSettingsOwner : public WopiTestServer
{
    using Base = WopiTestServer;

    STATE_ENUM(Phase, Load, WaitFirstView, SecondView, WaitSecondView, Done) _phase;

    int _installs = 0;

public:
    UnitNoSettingsOwner()
        : Base("UnitNoSettingsOwner")
        , _phase(Phase::Load)
    {
    }

    /// The access token names the user; only "member" has settings.
    void configCheckFileInfo(const Poco::Net::HTTPRequest& request,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        const std::string user
            = UnitSecondUserPresets::userOf(Poco::URI(request.getURI()), "access_token");
        fileInfo->set("UserId", user);
        fileInfo->set("UserFriendlyName", user);
        if (user != "member")
            return;

        Poco::JSON::Object::Ptr userSettings = new Poco::JSON::Object();
        std::string uri = helpers::getTestServerURI()
                          + "/wopi/settings/userconfig.json?testname=UnitNoSettingsOwner";
        userSettings->set("uri", Util::trim(uri));
        userSettings->set("stamp", user);
        fileInfo->set("UserSettings", userSettings);
    }

    void onDocBrokerPresetsInstallStart() override { ++_installs; }

    void onDocBrokerViewLoaded(const std::string&,
                               const std::shared_ptr<ClientSession>& session) override
    {
        // Without the accompanying fix in place, this test would have failed, as
        // the guest was told to sign in, and the member it was someone else's.
        LOK_ASSERT_EQUAL(std::string("noowner"), session->getUserPersistenceState());

        if (_phase == Phase::WaitFirstView)
        {
            TRANSITION_STATE(_phase, Phase::SecondView);
            return;
        }

        LOK_ASSERT_STATE(_phase, Phase::WaitSecondView);
        LOK_ASSERT_EQUAL_MESSAGE("nobody's settings should be installed", 0, _installs);
        TRANSITION_STATE(_phase, Phase::Done);
        passTest("the document runs with nobody's settings, and everyone knows it");
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitFirstView);
                initWebsocket("/wopi/files/0?access_token=guest");
                WSD_CMD_BY_CONNECTION_INDEX(0, "load url=" + getWopiSrc());
                break;
            }
            case Phase::SecondView:
            {
                TRANSITION_STATE(_phase, Phase::WaitSecondView);
                // initWebsocket puts the new connection at index 0.
                initWebsocket("/wopi/files/0?access_token=member");
                WSD_CMD_BY_CONNECTION_INDEX(0, "load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitFirstView:
            case Phase::WaitSecondView:
            case Phase::Done:
                break;
        }
    }
};

/// The owner saves their settings and leaves at once, so the kit can tell wsd only after the last
/// session is gone. The settings still go up, rather than wait for an upload that the document,
/// going away, would never make.
class UnitUserConfigAfterLeaving : public WopiTestServer
{
    using Base = WopiTestServer;

    STATE_ENUM(Phase, Load, WaitLoad, ToggleAndLeave, WaitUpload, Done) _phase;

public:
    UnitUserConfigAfterLeaving()
        : Base("UnitUserConfigAfterLeaving")
        , _phase(Phase::Load)
    {
    }

    void configCheckFileInfo(const Poco::Net::HTTPRequest& /*request*/,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        Poco::JSON::Object::Ptr userSettings = new Poco::JSON::Object();
        std::string uri = helpers::getTestServerURI()
                          + "/wopi/settings/userconfig.json?testname=UnitUserConfigAfterLeaving";
        userSettings->set("uri", Util::trim(uri));
        userSettings->set("stamp", "leavingstamp");
        fileInfo->set("UserSettings", userSettings);
    }

    bool handleHttpGetRequest(const Poco::Net::HTTPRequest& request,
                              const std::shared_ptr<StreamSocket>& socket) override
    {
        if (Poco::URI(request.getURI()).getPath() == "/wopi/settings/userconfig.json")
        {
            http::Response httpResponse(http::StatusCode::OK);
            httpResponse.setBody("{\"kind\":\"user\"}", "application/json; charset=utf-8");
            socket->sendAndShutdown(httpResponse);
            return true;
        }
        return Base::handleHttpGetRequest(request, socket);
    }

    bool handleHttpPostRequest(const Poco::Net::HTTPRequest& request, std::istream& message,
                               const std::shared_ptr<StreamSocket>& socket) override
    {
        const std::string fileId = presetUploadFileId(request);
        if (fileId.empty())
            return Base::handleHttpPostRequest(request, message, socket);

        const std::string body(std::istreambuf_iterator<char>(message), {});
        http::Response httpResponse(http::StatusCode::OK);
        socket->sendAndShutdown(httpResponse);

        if (fileId == RegistryFileId && _phase == Phase::WaitUpload)
        {
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("the settings went up although the owner had left");
        }
        return true;
    }

    void onDocBrokerViewLoaded(const std::string&, const std::shared_ptr<ClientSession>&) override
    {
        LOK_ASSERT_STATE(_phase, Phase::WaitLoad);
        TRANSITION_STATE(_phase, Phase::ToggleAndLeave);
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoad);
                initWebsocket("/wopi/files/0?access_token=anything");
                WSD_CMD_BY_CONNECTION_INDEX(0, "load url=" + getWopiSrc());
                break;
            }
            case Phase::ToggleAndLeave:
            {
                TRANSITION_STATE(_phase, Phase::WaitUpload);
                // Without the accompanying fix in place, this test would have
                // failed when the kit told wsd after the session was gone: the
                // upload was put off, and the document went away first.
                WSD_CMD_BY_CONNECTION_INDEX(0, "uno .uno:OnlineAutoFormat");
                deleteSocketAt(0);
                break;
            }
            case Phase::WaitLoad:
            case Phase::WaitUpload:
            case Phase::Done:
                break;
        }
    }
};

/// A preset the host fails to give is left out, and the document still opens with the others
/// (cool#16479). Here one of two presentation templates and the AutoCorrect list fail with
/// HTTP 500. The list the engine then writes under that name is not the user's, so it does not go
/// up over the host's, while the rest of the user's settings still do.
class UnitPresetFetchFails : public WopiTestServer
{
    using Base = WopiTestServer;

    STATE_ENUM(Phase, Load, WaitLoad, Toggle, WaitUpload, Done) _phase;

    static constexpr std::string_view GoodTemplate = "good.otp";
    static constexpr std::string_view BadTemplate = "bad.otp";
    static constexpr std::string_view AutocorrKey = "autocorr/acor_en-US.dat";
    static constexpr std::string_view RegistryKey = "xcu/registrymodifications.xcu";

    std::string _jailConfigPath;
    bool _installEnded = false;
    bool _badTemplateRequested = false;
    bool _autocorrRequested = false;

public:
    UnitPresetFetchFails()
        : Base("UnitPresetFetchFails")
        , _phase(Phase::Load)
    {
    }

    void configCheckFileInfo(const Poco::Net::HTTPRequest& /*request*/,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        Poco::JSON::Object::Ptr userSettings = new Poco::JSON::Object();
        std::string uri = helpers::getTestServerURI()
                          + "/wopi/settings/userconfig.json?testname=UnitPresetFetchFails";
        userSettings->set("uri", Util::trim(uri));
        userSettings->set("stamp", "fetchfailsstamp");
        fileInfo->set("UserSettings", userSettings);
    }

    static std::string assetUri(const std::string& group, std::string_view fileName)
    {
        std::string uri = helpers::getTestServerURI() + "/wopi/settings/userconfig/" + group + '/'
                          + std::string(fileName) + "?testname=UnitPresetFetchFails";
        Util::trim(uri);
        return uri;
    }

    bool handleHttpGetRequest(const Poco::Net::HTTPRequest& request,
                              const std::shared_ptr<StreamSocket>& socket) override
    {
        const Poco::URI uriReq(request.getURI());
        const std::string path = uriReq.getPath();
        if (path == "/wopi/settings/userconfig.json")
        {
            const std::string json =
                "{\"kind\":\"user\",\"template\":[{\"uri\":\"" + assetUri("template", GoodTemplate)
                + "\",\"stamp\":\"t1\"},{\"uri\":\"" + assetUri("template", BadTemplate)
                + "\",\"stamp\":\"t2\"}],\"autocorr\":[{\"uri\":\""
                + assetUri("autocorr", AutocorrFileName) + "\",\"stamp\":\"a1\"}]}";
            TST_LOG("Serving userconfig.json: " << json);
            http::Response httpResponse(http::StatusCode::OK);
            httpResponse.setBody(json, "application/json; charset=utf-8");
            socket->sendAndShutdown(httpResponse);
            return true;
        }

        if (path.ends_with(BadTemplate) || path.ends_with(AutocorrFileName))
        {
            if (path.ends_with(BadTemplate))
                _badTemplateRequested = true;
            else
                _autocorrRequested = true;
            TST_LOG("Failing the preset: " << path);
            http::Response httpResponse(http::StatusCode::InternalServerError);
            socket->sendAndShutdown(httpResponse);
            return true;
        }

        if (path.ends_with(GoodTemplate))
        {
            TST_LOG("Serving the preset: " << path);
            http::Response httpResponse(http::StatusCode::OK);
            httpResponse.setBody("good-template", "application/octet-stream");
            socket->sendAndShutdown(httpResponse);
            return true;
        }

        return Base::handleHttpGetRequest(request, socket);
    }

    bool handleHttpPostRequest(const Poco::Net::HTTPRequest& request, std::istream& message,
                               const std::shared_ptr<StreamSocket>& socket) override
    {
        const std::string fileId = presetUploadFileId(request);
        if (fileId.empty())
            return Base::handleHttpPostRequest(request, message, socket);

        const std::string body(std::istreambuf_iterator<char>(message), {});
        TST_LOG("Preset upload of [" << fileId << "]: " << body.size() << " bytes");
        http::Response httpResponse(http::StatusCode::OK);
        socket->sendAndShutdown(httpResponse);
        return true;
    }

    // The uploads go out as separate requests and can arrive in any order, so the test checks
    // what wsd decided to send, all of which is known here, rather than what has arrived.
    void onDocBrokerPresetsUpload(bool persisted,
                                  const std::vector<std::string>& uploaded) override
    {
        TST_LOG("onDocBrokerPresetsUpload: persisted=" << persisted << ", files="
                                                       << uploaded.size());
        const auto sent = [&uploaded](std::string_view key)
        { return std::find(uploaded.begin(), uploaded.end(), key) != uploaded.end(); };

        // Without the accompanying fix in place, this test would have failed, as the
        // document was not loaded at all; and had it been, this list would have gone up over the
        // host's, which could not be fetched.
        LOK_ASSERT_MESSAGE("the AutoCorrect list that could not be fetched should not go up",
                           !sent(AutocorrKey));

        if (!persisted || _phase != Phase::WaitUpload)
            return;

        // The saved settings themselves go up as usual, so the list was left out on its own.
        LOK_ASSERT_MESSAGE("the user's saved settings should go up", sent(RegistryKey));
        TRANSITION_STATE(_phase, Phase::Done);
        passTest("the document opened without the presets the host failed to give");
    }

    void onDocBrokerPresetsInstallEnd(bool success) override
    {
        TST_LOG("onDocBrokerPresetsInstallEnd: success=" << success);
        LOK_ASSERT_MESSAGE("a preset that could not be fetched should not fail the install",
                           success);
        LOK_ASSERT_MESSAGE("the failing template should have been asked for",
                           _badTemplateRequested);
        LOK_ASSERT_MESSAGE("the failing AutoCorrect list should have been asked for",
                           _autocorrRequested);
        _installEnded = true;
    }

    void onDocBrokerViewLoaded(const std::string&,
                               const std::shared_ptr<ClientSession>& session) override
    {
        LOK_ASSERT_STATE(_phase, Phase::WaitLoad);
        LOK_ASSERT_MESSAGE("the presets should be installed before the view loads",
                           _installEnded);
        _jailConfigPath = jailConfigPath(session);
        LOK_ASSERT_MESSAGE("the session should have a document", !_jailConfigPath.empty());

        std::ifstream file(_jailConfigPath + "template/" + std::string(GoodTemplate));
        const std::string content(std::istreambuf_iterator<char>(file), {});
        LOK_ASSERT_EQUAL_MESSAGE("the template the host gave should be in the jail",
                                 std::string("good-template"), content);
        LOK_ASSERT_MESSAGE(
            "the template the host failed to give should not be in the jail",
            !FileUtil::Stat(_jailConfigPath + "template/" + std::string(BadTemplate)).exists());
        TRANSITION_STATE(_phase, Phase::Toggle);
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoad);
                initWebsocket("/wopi/files/0?access_token=anything");
                WSD_CMD_BY_CONNECTION_INDEX(0, "load url=" + getWopiSrc());
                break;
            }
            case Phase::Toggle:
            {
                TRANSITION_STATE(_phase, Phase::WaitUpload);
                // What the engine would write on the first change to the list.
                {
                    std::ofstream file(_jailConfigPath + "autocorr/"
                                           + std::string(AutocorrFileName),
                                       std::ios::trunc);
                    file << "new-list";
                }
                WSD_CMD_BY_CONNECTION_INDEX(0, "uno .uno:OnlineAutoFormat");
                break;
            }
            case Phase::WaitLoad:
            case Phase::WaitUpload:
            case Phase::Done:
                break;
        }
    }
};

/// The settings URL of this test server, on an address that is not an allowed WOPI host, so
/// connecting to it fails.
std::string unreachableSettingsUri(const std::string& path)
{
    constexpr std::string_view testname = __func__;
    std::string uri = helpers::getTestServerURI();
    Util::trim(uri);
    const std::size_t hostPos = uri.find("127.0.0.1");
    LOK_ASSERT_MESSAGE("the test server should be on 127.0.0.1", hostPos != std::string::npos);
    uri.replace(hostPos, std::string_view("127.0.0.1").size(), "127.0.0.2");
    return uri + path;
}

/// The client is told that the settings could not be loaded when the host of the settings list
/// cannot be reached.
class UnitPresetsListUnreachable : public WopiTestServer
{
    using Base = WopiTestServer;

    STATE_ENUM(Phase, Load, WaitFailure, Done) _phase;

    bool _installFailed = false;
    bool _clientTold = false;

    // The error goes out while the install ends, so the two arrive in either order.
    void checkDone()
    {
        if (!_installFailed || !_clientTold)
            return;

        TRANSITION_STATE(_phase, Phase::Done);
        passTest("the client was told that the settings could not be loaded");
    }

public:
    UnitPresetsListUnreachable()
        : Base("UnitPresetsListUnreachable")
        , _phase(Phase::Load)
    {
    }

    void configCheckFileInfo(const Poco::Net::HTTPRequest& /*request*/,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        Poco::JSON::Object::Ptr userSettings = new Poco::JSON::Object();
        userSettings->set("uri", unreachableSettingsUri("/wopi/settings/userconfig.json"));
        userSettings->set("stamp", "unreachableliststamp");
        fileInfo->set("UserSettings", userSettings);
    }

    void onDocBrokerPresetsInstallEnd(bool success) override
    {
        TST_LOG("onDocBrokerPresetsInstallEnd: success=" << success);
        // Without the accompanying fix in place, this test would have failed, as the install
        // never ended.
        LOK_ASSERT_STATE(_phase, Phase::WaitFailure);
        LOK_ASSERT_MESSAGE("the install should fail without the settings list", !success);
        _installFailed = true;
        checkDone();
    }

    bool onFilterSendWebSocketMessage(std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (_phase == Phase::WaitFailure && message.starts_with("error:"))
        {
            TST_LOG("Load failed with: " << message);
            LOK_ASSERT_EQUAL_STR("error: cmd=internal kind=configfailed", message);
            _clientTold = true;
            checkDone();
        }

        return false;
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitFailure);
                initWebsocket("/wopi/files/0?access_token=anything");
                WSD_CMD_BY_CONNECTION_INDEX(0, "load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitFailure:
            case Phase::Done:
                break;
        }
    }
};

/// A preset whose host cannot be reached is left out, and the document opens with the others.
class UnitPresetUnreachable : public WopiTestServer
{
    using Base = WopiTestServer;

    STATE_ENUM(Phase, Load, WaitLoad, Done) _phase;

    static constexpr std::string_view GoodTemplate = "good.otp";
    static constexpr std::string_view UnreachableTemplate = "unreachable.otp";

    bool _installEnded = false;

public:
    UnitPresetUnreachable()
        : Base("UnitPresetUnreachable")
        , _phase(Phase::Load)
    {
    }

    void configCheckFileInfo(const Poco::Net::HTTPRequest& /*request*/,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        Poco::JSON::Object::Ptr userSettings = new Poco::JSON::Object();
        std::string uri = helpers::getTestServerURI()
                          + "/wopi/settings/userconfig.json?testname=UnitPresetUnreachable";
        userSettings->set("uri", Util::trim(uri));
        userSettings->set("stamp", "unreachablepresetstamp");
        fileInfo->set("UserSettings", userSettings);
    }

    bool handleHttpGetRequest(const Poco::Net::HTTPRequest& request,
                              const std::shared_ptr<StreamSocket>& socket) override
    {
        const std::string path = Poco::URI(request.getURI()).getPath();
        if (path == "/wopi/settings/userconfig.json")
        {
            std::string goodUri = helpers::getTestServerURI()
                                  + "/wopi/settings/userconfig/template/"
                                  + std::string(GoodTemplate);
            Util::trim(goodUri);
            const std::string unreachableUri = unreachableSettingsUri(
                "/wopi/settings/userconfig/template/" + std::string(UnreachableTemplate));
            const std::string json = "{\"kind\":\"user\",\"template\":[{\"uri\":\"" + goodUri
                                     + "\",\"stamp\":\"t1\"},{\"uri\":\"" + unreachableUri
                                     + "\",\"stamp\":\"t2\"}]}";
            TST_LOG("Serving userconfig.json: " << json);
            http::Response httpResponse(http::StatusCode::OK);
            httpResponse.setBody(json, "application/json; charset=utf-8");
            socket->sendAndShutdown(httpResponse);
            return true;
        }

        if (path.ends_with(GoodTemplate))
        {
            TST_LOG("Serving the preset: " << path);
            http::Response httpResponse(http::StatusCode::OK);
            httpResponse.setBody("good-template", "application/octet-stream");
            socket->sendAndShutdown(httpResponse);
            return true;
        }

        return Base::handleHttpGetRequest(request, socket);
    }

    void onDocBrokerPresetsInstallEnd(bool success) override
    {
        TST_LOG("onDocBrokerPresetsInstallEnd: success=" << success);
        LOK_ASSERT_MESSAGE("a preset that could not be reached should not fail the install",
                           success);
        _installEnded = true;
    }

    void onDocBrokerViewLoaded(const std::string&,
                               const std::shared_ptr<ClientSession>& session) override
    {
        LOK_ASSERT_STATE(_phase, Phase::WaitLoad);
        // Without the accompanying fix in place, this test would have failed, as the install
        // never ended and the document did not load.
        LOK_ASSERT_MESSAGE("the presets should be installed before the view loads",
                           _installEnded);
        const std::string configPath = jailConfigPath(session);
        LOK_ASSERT_MESSAGE("the session should have a document", !configPath.empty());

        std::ifstream file(configPath + "template/" + std::string(GoodTemplate));
        const std::string content(std::istreambuf_iterator<char>(file), {});
        LOK_ASSERT_EQUAL_MESSAGE("the template the host gave should be in the jail",
                                 std::string("good-template"), content);
        LOK_ASSERT_MESSAGE(
            "the template that could not be reached should not be in the jail",
            !FileUtil::Stat(configPath + "template/" + std::string(UnreachableTemplate)).exists());
        TRANSITION_STATE(_phase, Phase::Done);
        passTest("the document opened without the preset that could not be reached");
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::Load:
            {
                TRANSITION_STATE(_phase, Phase::WaitLoad);
                initWebsocket("/wopi/files/0?access_token=anything");
                WSD_CMD_BY_CONNECTION_INDEX(0, "load url=" + getWopiSrc());
                break;
            }
            case Phase::WaitLoad:
            case Phase::Done:
                break;
        }
    }
};

UnitBase** unit_create_wsd_multi(void)
{
    return new UnitBase*[14]{ new UnitEarlyDocDeath(),
                             new UnitSpifPreset(),
                             new UnitSecondUserPresets(),
                             new UnitLoneUserReloadsPresets(),
                             new UnitNoUserSettingsNoUpload(),
                             new UnitWordbookLiveUpload(),
                             new UnitAutocorrRoundTrip(),
                             new UnitAutocorrOtherUser(),
                             new UnitNoSettingsOwner(),
                             new UnitUserConfigAfterLeaving(),
                             new UnitPresetFetchFails(),
                             new UnitPresetsListUnreachable(),
                             new UnitPresetUnreachable(),
                             nullptr };
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
