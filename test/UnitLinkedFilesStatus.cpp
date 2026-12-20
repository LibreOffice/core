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
 * Integration test for how the files a master document links to are, as the client is told. The
 * document keeps when its chapter was last modified as it read it. Once the view is loaded, the
 * server asks the storage what it has of the chapter, without its contents, and tells the client
 * that the storage has a newer one. The user asks the storage again and is told the chapter is
 * missing. A second user opens the document; then the first user reads the chapter anew, which
 * changed once more, and the document keeps when the copy it read was last modified, which both
 * users are told.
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

#include <iterator>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace
{
/// The path the document links its section to, relative to it.
constexpr std::string_view ChapterPath = "master-chapter.odt";
/// The name of the section that shows the chapter.
constexpr std::string_view SectionName = "Chapter";
/// When the chapter was last modified as the document read it, and when it was last modified
/// on the storage.
constexpr std::string_view StoredTime = "2026-11-01T08:00:00.000000Z";
constexpr std::string_view StorageTime = "2026-11-30T10:00:00.000000Z";
/// When the chapter was last modified as the first user reads it anew.
constexpr std::string_view RefreshedTime = "2026-11-30T12:00:00.000000Z";
constexpr std::string_view ChapterReference = "chapter-reference-1";
/// The file on the WOPI host, and the token the storage gives for it.
constexpr std::string_view ChapterWopiPath = "/wopi/files/chapter";
constexpr std::string_view ChapterToken = "chaptertoken";
/// Whether a message tells the client how the linked files are: a remotelinks: list with files.
bool isFilesMessage(const std::string_view message)
{
    return message.starts_with("remotelinks:") &&
           message.find("\"files\"") != std::string_view::npos;
}
} // namespace

class UnitLinkedFilesStatus : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLoadCheck, WaitLoadStatus, WaitCheck, WaitCheckStatus,
               WaitSecondView, WaitSecondViewStatus, WaitRefresh, WaitChapter, WaitRefreshStatus,
               Done)
    _phase;

    bool _loadSent = false;
    bool _secondViewDue = false;
    /// The views that were told the chapter as the document read it anew: the one that read it,
    /// and the other one.
    bool _readerTold = false;
    bool _otherTold = false;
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

    /// Answers with the given JSON.
    static void sendJson(const std::shared_ptr<StreamSocket>& socket,
                         const Poco::JSON::Object::Ptr& answer)
    {
        std::ostringstream answerStream;
        answer->stringify(answerStream);
        http::Response httpResponse(http::StatusCode::OK);
        httpResponse.setBody(answerStream.str(), "application/json; charset=utf-8");
        socket->sendAndShutdown(httpResponse);
    }

    /// The one linked file of a remotelinks: message.
    Poco::JSON::Object::Ptr readStatus(const std::string_view message)
    {
        Poco::JSON::Object::Ptr object;
        LOK_ASSERT_MESSAGE(
            "The status is JSON",
            JsonUtil::parseJSON(std::string(message.substr(message.find('{'))), object));
        const Poco::JSON::Array::Ptr files = object->getArray("files");
        LOK_ASSERT_MESSAGE("The status has one file", files && files->size() == 1);
        const Poco::JSON::Object::Ptr file = files->getObject(0);
        LOK_ASSERT_EQUAL(std::string(ChapterPath), file->getValue<std::string>("id"));
        // The client is told which section shows the file, so it can show the status there.
        const Poco::JSON::Array::Ptr sections = file->getArray("sections");
        LOK_ASSERT_MESSAGE("The file is shown in one section", sections && sections->size() == 1);
        LOK_ASSERT_EQUAL(std::string(SectionName), sections->getElement<std::string>(0));
        return file;
    }

public:
    UnitLinkedFilesStatus()
        : WopiTestServer("UnitLinkedFilesStatus", "master-status.odm")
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
            if (JsonUtil::getJSONValue<std::string>(object, "Kind") == "persistent")
            {
                // The chapter gone from its path is asked for by its reference, which names a
                // file, but the storage does not say where it is. Without the fix in place, the
                // chapter was shown as there, and read from that file.
                LOK_ASSERT_STATE(_phase, Phase::WaitCheckStatus);
                Poco::JSON::Object::Ptr found = new Poco::JSON::Object();
                found->set("PersistentLink", std::string(ChapterReference));
                found->set("Status", 200);
                found->set("WOPISrc", getWopiHostURI() + std::string(ChapterWopiPath));
                found->set("AccessToken", std::string(ChapterToken));
                Poco::JSON::Array::Ptr links = new Poco::JSON::Array();
                links->add(found);
                Poco::JSON::Object::Ptr answer = new Poco::JSON::Object();
                answer->set("Links", links);
                sendJson(socket, answer);
                return true;
            }
            LOK_ASSERT_EQUAL(std::string("relative"),
                             JsonUtil::getJSONValue<std::string>(object, "Kind"));
            const Poco::JSON::Array::Ptr paths = object->getArray("RelativePaths");
            LOK_ASSERT_MESSAGE("The question names one path", paths && paths->size() == 1);
            LOK_ASSERT_EQUAL(std::string(ChapterPath), paths->getElement<std::string>(0));
            bool metadataOnly = false;
            JsonUtil::findJSONValue(object, "MetadataOnly", metadataOnly);

            Poco::JSON::Object::Ptr entry = new Poco::JSON::Object();
            entry->set("RelativePath", std::string(ChapterPath));
            if (_phase == Phase::WaitCheck)
            {
                // The user asks again, and the chapter is gone.
                LOK_ASSERT(metadataOnly);
                entry->set("Status", 404);
                TRANSITION_STATE(_phase, Phase::WaitCheckStatus);
            }
            else
            {
                // Once the view is loaded, the storage is asked what it has of the chapter, and
                // not for its contents, as the user did not allow the links to be updated.
                // Without the fix in place, the storage was not asked before that.
                // The view may be loaded as far as the server is concerned before the test is
                // told.
                if (_phase == Phase::Load || _phase == Phase::WaitLoadCheck)
                {
                    LOK_ASSERT(metadataOnly);
                    TRANSITION_STATE(_phase, Phase::WaitLoadStatus);
                }
                else if (_phase == Phase::WaitSecondView)
                {
                    // The view of the second user checks the chapter once it is loaded.
                    LOK_ASSERT(metadataOnly);
                    TRANSITION_STATE(_phase, Phase::WaitSecondViewStatus);
                }
                else
                {
                    // The user reads the chapter anew, which the storage gives.
                    LOK_ASSERT_STATE(_phase, Phase::WaitRefresh);
                    LOK_ASSERT(!metadataOnly);
                    TRANSITION_STATE(_phase, Phase::WaitChapter);
                }
                entry->set("Status", 200);
                entry->set("WOPISrc", getWopiHostURI() + std::string(ChapterWopiPath));
                entry->set("AccessToken", std::string(ChapterToken));
                entry->set("PersistentLink", std::string(ChapterReference));
                entry->set("LastModifiedTime",
                           std::string(_phase == Phase::WaitChapter ? RefreshedTime : StorageTime));
            }

            Poco::JSON::Object::Ptr answer = new Poco::JSON::Object();
            Poco::JSON::Array::Ptr links = new Poco::JSON::Array();
            links->add(entry);
            answer->set("Links", links);
            sendJson(socket, answer);
            return true;
        }

        if (path == std::string(ChapterWopiPath) + "/contents")
        {
            TST_LOG("The chapter is downloaded: " << request.getURI());
            LOK_ASSERT_STATE(_phase, Phase::WaitChapter);
            TRANSITION_STATE(_phase, Phase::WaitRefreshStatus);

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
        if (!isFilesMessage(message))
            return false;

        TST_LOG("The client is told: " << message);
        const Poco::JSON::Object::Ptr file = readStatus(message);
        const std::string state = file->getValue<std::string>("state");
        const std::string storedTime = file->getValue<std::string>("sourceModifiedTime");
        const std::string storageTime = file->getValue<std::string>("lastModifiedTime");

        if (_phase == Phase::WaitLoadStatus && state == "available")
        {
            // The client sees that the storage has a newer chapter than the document shows.
            LOK_ASSERT_EQUAL(std::string(StoredTime), storedTime);
            LOK_ASSERT_EQUAL(std::string(StorageTime), storageTime);
            LOK_ASSERT_EQUAL(std::string(ChapterReference),
                             file->getValue<std::string>("persistentLink"));
            TRANSITION_STATE(_phase, Phase::WaitCheck);
            queueCommand("linkedfile check");
        }
        else if (_phase == Phase::WaitCheckStatus && state == "missing")
        {
            LOK_ASSERT_EQUAL(std::string(StoredTime), storedTime);
            TRANSITION_STATE(_phase, Phase::WaitSecondView);
            _secondViewDue = true;
        }
        else if (_phase == Phase::WaitSecondViewStatus && state == "available")
        {
            // The second user sees the chapter outdated as well.
            LOK_ASSERT_EQUAL(std::string(StoredTime), storedTime);
            TRANSITION_STATE(_phase, Phase::WaitRefresh);
            queueCommand("linkedfile refresh id=" + std::string(ChapterPath));
        }
        else if (_phase == Phase::WaitRefreshStatus && state == "available" &&
                 storedTime == RefreshedTime)
        {
            // The document keeps when the copy it read was last modified, which both users are
            // told. Without the fix in place, the second user was not told.
            if (storageTime == RefreshedTime)
                _readerTold = true;
            else
            {
                // The second user heard an older time from the storage, which is not the time of
                // what it shows now. Without the fix in place, it was shown as changed.
                LOK_ASSERT_EQUAL(std::string(), storageTime);
                _otherTold = true;
            }
            if (!_readerTold || !_otherTold)
                return false;
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("linked-file-status");
        }
        return false;
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');
        if (_phase == Phase::Load)
            TRANSITION_STATE(_phase, Phase::WaitLoadCheck);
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

        if (_secondViewDue)
        {
            _secondViewDue = false;
            addWebSocket();
            WSD_CMD_BY_CONNECTION_INDEX(1, "load url=" + getWopiSrc());
            return;
        }

        std::string command;
        if (takeCommand(command))
            WSD_CMD(command);
    }
};

UnitBase* unit_create_wsd(void) { return new UnitLinkedFilesStatus(); }

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
