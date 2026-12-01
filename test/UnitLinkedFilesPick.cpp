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
 * Integration test for a chapter the user inserts into a master document with Insert > File in
 * the Navigator: once the kit inserted the section that links to the file the user picked in the
 * storage, the client is told about the new chapter in the remote links list, next to the one
 * the document linked to before, without asking.
 */

#include <config.h>

#include <Unit.hpp>
#include <WopiTestServer.hpp>
#include <common/JsonUtil.hpp>
#include <helpers.hpp>
#include <test/testlog.hpp>

#include <Poco/JSON/Array.h>
#include <Poco/JSON/Object.h>
#include <Poco/Net/HTTPRequest.h>
#include <Poco/URI.h>

#include <algorithm>
#include <iterator>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace
{
/// The chapter the document links to, and the file the user picks for a new one.
constexpr std::string_view ChapterPath = "master-chapter.odt";
constexpr std::string_view PickedPath = "chapters/picked.odt";
/// The file on the WOPI host, and the token the storage gives for it.
constexpr std::string_view ChapterWopiPath = "/wopi/files/chapter";
constexpr std::string_view ChapterToken = "chaptertoken";

/// The ids of the files of a remotelinks: message, or none for any other message.
std::vector<std::string> fileIds(const std::string_view message)
{
    std::vector<std::string> ids;
    if (!message.starts_with("remotelinks:"))
        return ids;
    Poco::JSON::Object::Ptr object;
    if (!JsonUtil::parseJSON(std::string(message.substr(message.find('{'))), object))
        return ids;
    const Poco::JSON::Array::Ptr files = object->getArray("files");
    for (std::size_t i = 0; files && i < files->size(); ++i)
        ids.push_back(JsonUtil::getObject(files, i)->getValue<std::string>("id"));
    return ids;
}
} // namespace

class UnitLinkedFilesPick : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitListed, WaitNavigator, WaitLinkPicker, WaitPickLinkAccess,
               WaitPickChapter, WaitPickListed, Done)
    _phase;

    bool _loadSent = false;
    /// The messages the client sends next, one per call of invokeWSDTest().
    std::vector<std::string> _commandsDue;
    std::mutex _commandsDueMutex;

    void queueCommand(const std::string& command)
    {
        std::lock_guard<std::mutex> lock(_commandsDueMutex);
        _commandsDue.push_back(command);
    }

    bool takeCommand(std::string& command)
    {
        std::lock_guard<std::mutex> lock(_commandsDueMutex);
        if (_commandsDue.empty())
            return false;
        command = _commandsDue.front();
        _commandsDue.erase(_commandsDue.begin());
        return true;
    }

    /// Answers that the storage has the file at path.
    void sendFound(const std::shared_ptr<StreamSocket>& socket, const std::string_view path)
    {
        Poco::JSON::Object::Ptr entry = new Poco::JSON::Object();
        entry->set("RelativePath", std::string(path));
        entry->set("Status", 200);
        entry->set("WOPISrc", getWopiHostURI() + std::string(ChapterWopiPath));
        entry->set("AccessToken", std::string(ChapterToken));
        entry->set("LastModifiedTime", "2026-11-30T10:00:00.000000Z");
        Poco::JSON::Array::Ptr links = new Poco::JSON::Array();
        links->add(entry);
        Poco::JSON::Object::Ptr answer = new Poco::JSON::Object();
        answer->set("Links", links);
        std::ostringstream answerStream;
        answer->stringify(answerStream);
        http::Response httpResponse(http::StatusCode::OK);
        httpResponse.setBody(answerStream.str(), "application/json; charset=utf-8");
        socket->sendAndShutdown(httpResponse);
    }

public:
    UnitLinkedFilesPick()
        : WopiTestServer("UnitLinkedFilesPick", "master-status.odm")
        , _phase(Phase::Load)
    {
    }

    void configCheckFileInfo(const Poco::Net::HTTPRequest& /*request*/,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        fileInfo->set("SupportsLinkAccess", true);
    }

    bool handleHttpRequest(const Poco::Net::HTTPRequest& request, std::istream& message,
                           const std::shared_ptr<StreamSocket>& socket) override
    {
        const Poco::URI uriReq(request.getURI());
        const std::string path = uriReq.getPath();

        if (path.ends_with("/linkaccess"))
        {
            const std::string body(std::istreambuf_iterator<char>(message), {});
            TST_LOG("The storage is asked: " << body);
            Poco::JSON::Object::Ptr object;
            LOK_ASSERT_MESSAGE("The question is JSON", JsonUtil::parseJSON(body, object));
            const Poco::JSON::Array::Ptr paths = object->getArray("RelativePaths");
            LOK_ASSERT_MESSAGE("The question names one path", paths && paths->size() == 1);
            const std::string asked = paths->getElement<std::string>(0);
            if (_phase == Phase::WaitPickLinkAccess)
            {
                // The file the user picked.
                LOK_ASSERT_EQUAL(std::string(PickedPath), asked);
                TRANSITION_STATE(_phase, Phase::WaitPickChapter);
            }
            else
            {
                // The check of the chapter once the view is loaded.
                LOK_ASSERT_EQUAL(std::string(ChapterPath), asked);
            }
            sendFound(socket, asked);
            return true;
        }

        if (path == std::string(ChapterWopiPath) + "/contents")
        {
            TST_LOG("The picked file is downloaded: " << request.getURI());
            LOK_ASSERT_STATE(_phase, Phase::WaitPickChapter);
            TRANSITION_STATE(_phase, Phase::WaitPickListed);

            const std::vector<char> chapter = helpers::readDataFromFile("master-chapter.odt");
            http::Response httpResponse(http::StatusCode::OK);
            httpResponse.setBody(std::string(chapter.begin(), chapter.end()),
                                 "application/octet-stream");
            socket->sendAndShutdown(httpResponse);
            return true;
        }

        return WopiTestServer::handleHttpRequest(request, message, socket);
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        const std::vector<std::string> ids = fileIds(message);
        if (!ids.empty())
            TST_LOG("The client is told: " << message);

        // The view is told about the chapter the document links to: the user opens the
        // Navigator, to insert a file into the master document.
        if (_phase == Phase::WaitListed && ids.size() == 1)
        {
            LOK_ASSERT_EQUAL(std::string(ChapterPath), ids[0]);
            TRANSITION_STATE(_phase, Phase::WaitNavigator);
            queueCommand("uno .uno:Navigator?Navigator:bool=true");
            return false;
        }

        // The user picks Insert > File in the Navigator.
        if (_phase == Phase::WaitNavigator && message.starts_with("jsdialog:") &&
            message.find("\"jsontype\": \"navigator\"") != std::string_view::npos)
        {
            Poco::JSON::Object::Ptr dialog;
            LOK_ASSERT_MESSAGE(
                "The Navigator is JSON",
                JsonUtil::parseJSON(std::string(message.substr(message.find('{'))), dialog));
            const std::string window = dialog->get("id").toString();
            TRANSITION_STATE(_phase, Phase::WaitLinkPicker);
            const std::string event = "dialogevent " + window + ' ';
            queueCommand(event +
                         R"({"id":"globaltree","cmd":"select","data":"1","type":"treeview"})");
            queueCommand(event +
                         R"({"id":"global","cmd":"openmenu","data":"insert","type":"toolbox"})");
            queueCommand(event +
                         R"({"id":"__MENU__","cmd":"select","data":"insertfile","type":"menu"})");
            return false;
        }

        // The user picks the file in the storage.
        if (_phase == Phase::WaitLinkPicker && message.starts_with("linkpicker:"))
        {
            Poco::JSON::Object::Ptr request;
            LOK_ASSERT_MESSAGE(
                "The request is JSON",
                JsonUtil::parseJSON(std::string(message.substr(message.find('{'))), request));
            const std::string id = request->get("id").toString();
            TRANSITION_STATE(_phase, Phase::WaitPickLinkAccess);
            queueCommand("linkpickerresult id=" + id + " path=chapters%2Fpicked.odt");
            return false;
        }

        // The client is told about the new chapter, next to the one before. Without the fix in
        // place, it was told only once something asked for the list of the files.
        if (_phase == Phase::WaitPickListed && ids.size() == 2)
        {
            LOK_ASSERT_MESSAGE("The new chapter is listed",
                               std::find(ids.begin(), ids.end(), PickedPath) != ids.end());
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("picked-chapter-listed");
        }
        return false;
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');
        if (_phase == Phase::Load)
            TRANSITION_STATE(_phase, Phase::WaitListed);
        return true;
    }

    void invokeWSDTest() override
    {
        if (_phase == Phase::Load && !_loadSent)
        {
            _loadSent = true;
            initWebsocket("/wopi/files/0?access_token=anything");
            WSD_CMD("load url=" + getWopiSrc());
            return;
        }

        std::string command;
        if (takeCommand(command))
            WSD_CMD(command);
    }
};

UnitBase* unit_create_wsd(void) { return new UnitLinkedFilesPick(); }

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
