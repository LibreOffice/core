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
 * Integration test for a file a master document links to that was moved. The document links its
 * section to a file by its path relative to it, and kept the reference the storage gave for the
 * file. The storage knows no file at that path any more, so the server asks it again by the
 * reference, and the client is told where the file is now; the file is not read, as the reference
 * comes out of the document, also not when the user asked to read that chapter before being told
 * that it moved. Once the user, told so, asks to read that chapter, the server downloads the file
 * the storage names into the jail and gives it to the kit for the path the document links to.
 * Then the user links the section to the file where the storage said it is now, and to nowhere
 * else.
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

#include <chrono>
#include <iterator>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace
{
/// The path the document links its section to, relative to it, where the storage has no file.
constexpr std::string_view OldPath = "master-old-chapter.odt";
/// The reference the document kept for the file, and where the file is now.
constexpr std::string_view ChapterReference = "chapter-reference-1";
constexpr std::string_view NewPath = "chapters/master-chapter.odt";
/// The file on the WOPI host, and the token the storage gives for it.
constexpr std::string_view ChapterWopiPath = "/wopi/files/chapter";
constexpr std::string_view ChapterToken = "chaptertoken";
}

class UnitLinkedFilesMoved : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitLinkAccess, WaitReferenceCheck, WaitMovedStatus,
               WaitRefreshLinkAccess, WaitReferenceAccess, WaitChapter, WaitRegistered, WaitList,
               WaitRelinkRefused, WaitRelinked, WaitRelinkedList, Done)
    _phase;

    std::chrono::steady_clock::time_point _chapterServed;
    int _listsAsked = 0;
    bool _loadSent = false;
    /// The file was asked for at its new path, to relink the section to it.
    bool _relinkCopyAsked = false;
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

public:
    UnitLinkedFilesMoved()
        : WopiTestServer("UnitLinkedFilesMoved", "master-moved.odm")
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
            Poco::JSON::Object::Ptr object;
            LOK_ASSERT_MESSAGE("The question is JSON", JsonUtil::parseJSON(body, object));
            const std::string kind = JsonUtil::getJSONValue<std::string>(object, "Kind");
            TST_LOG("The storage is asked: " << body);

            Poco::JSON::Object::Ptr answer = new Poco::JSON::Object();
            Poco::JSON::Array::Ptr links = new Poco::JSON::Array();
            answer->set("Links", links);

            // The storage adds no links of its own for the user.
            const Poco::JSON::Array::Ptr persistentLinks = object->getArray("PersistentLinks");
            if (kind == "persistent" && persistentLinks && persistentLinks->size() == 1 &&
                persistentLinks->getElement<std::string>(0) == "DEFAULTS")
            {
                sendJson(socket, answer);
                return true;
            }

            if (kind == "relative" && _phase == Phase::WaitRelinked)
            {
                // The user links the section to where the file is now, which is downloaded from
                // there for it.
                const Poco::JSON::Array::Ptr paths = object->getArray("RelativePaths");
                LOK_ASSERT_MESSAGE("The question names the new path", paths && paths->size() == 1);
                LOK_ASSERT_EQUAL(std::string(NewPath), paths->getElement<std::string>(0));
                Poco::JSON::Object::Ptr found = new Poco::JSON::Object();
                found->set("RelativePath", std::string(NewPath));
                found->set("WOPISrc", getWopiHostURI() + std::string(ChapterWopiPath));
                found->set("AccessToken", std::string(ChapterToken));
                found->set("PersistentLink", std::string(ChapterReference));
                links->add(found);
                _relinkCopyAsked = true;
                sendJson(socket, answer);
                return true;
            }

            if (kind == "relative")
            {
                // The file is asked for by its path, where the storage has nothing: once the user
                // allowed the links to be updated, and again when the user reads it anew.
                LOK_ASSERT_MESSAGE("The path is asked for when expected",
                                   _phase == Phase::WaitLinkAccess ||
                                       _phase == Phase::WaitRefreshLinkAccess);
                const Poco::JSON::Array::Ptr paths = object->getArray("RelativePaths");
                LOK_ASSERT_MESSAGE("The question names the path", paths);
                LOK_ASSERT_EQUAL(static_cast<std::size_t>(1), paths->size());
                LOK_ASSERT_EQUAL(std::string(OldPath), paths->getElement<std::string>(0));
                Poco::JSON::Object::Ptr missing = new Poco::JSON::Object();
                missing->set("RelativePath", std::string(OldPath));
                missing->set("Status", 404);
                links->add(missing);
                TRANSITION_STATE(_phase, _phase == Phase::WaitLinkAccess
                                             ? Phase::WaitReferenceCheck
                                             : Phase::WaitReferenceAccess);
                sendJson(socket, answer);
                return true;
            }

            // Then by the reference the document kept, which names the file where it is now. The
            // file is not read while the user was not told that it moved, also when the user asked
            // to read this chapter: the question is about where the file is. Without the fix in
            // place, it was read at once.
            bool metadataOnly = false;
            JsonUtil::findJSONValue(object, "MetadataOnly", metadataOnly);
            LOK_ASSERT_MESSAGE("The reference is asked for when expected",
                               _phase == Phase::WaitReferenceCheck ||
                                   _phase == Phase::WaitReferenceAccess);
            LOK_ASSERT_EQUAL(_phase == Phase::WaitReferenceCheck, metadataOnly);
            LOK_ASSERT_EQUAL(std::string("persistent"), kind);
            LOK_ASSERT_MESSAGE("The question names the reference", persistentLinks);
            LOK_ASSERT_EQUAL(static_cast<std::size_t>(1), persistentLinks->size());
            LOK_ASSERT_EQUAL(std::string(ChapterReference),
                             persistentLinks->getElement<std::string>(0));
            Poco::JSON::Object::Ptr found = new Poco::JSON::Object();
            found->set("PersistentLink", std::string(ChapterReference));
            found->set("Status", 200);
            found->set("WOPISrc", getWopiHostURI() + std::string(ChapterWopiPath));
            found->set("AccessToken", std::string(ChapterToken));
            found->set("LastModifiedTime", "2026-11-30T10:00:00.000000Z");
            found->set("RelativePath", std::string(NewPath));
            links->add(found);
            TRANSITION_STATE(_phase, _phase == Phase::WaitReferenceCheck ? Phase::WaitMovedStatus
                                                                         : Phase::WaitChapter);
            sendJson(socket, answer);
            return true;
        }

        if (path == std::string(ChapterWopiPath) + "/contents")
        {
            TST_LOG("The moved file is downloaded: " << request.getURI());
            if (_phase == Phase::WaitRelinked)
                LOK_ASSERT_MESSAGE("The new path was asked for first", _relinkCopyAsked);
            else
            {
                LOK_ASSERT_STATE(_phase, Phase::WaitChapter);
                _chapterServed = std::chrono::steady_clock::now();
                TRANSITION_STATE(_phase, Phase::WaitRegistered);
            }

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
        // The client is told that the chapter moved, and where to; the user reads that chapter.
        if (_phase == Phase::WaitMovedStatus && message.starts_with("remotelinks:") &&
            message.find("\"files\"") != std::string_view::npos)
        {
            Poco::JSON::Object::Ptr object;
            LOK_ASSERT_MESSAGE(
                "The list is JSON",
                JsonUtil::parseJSON(std::string(message.substr(message.find('{'))), object));
            const Poco::JSON::Array::Ptr files = object->getArray("files");
            LOK_ASSERT_MESSAGE("The list has one file", files && files->size() == 1);
            const Poco::JSON::Object::Ptr file = files->getObject(0);
            if (file->getValue<std::string>("state") != "moved")
                return false;
            LOK_ASSERT_EQUAL(std::string(OldPath), file->getValue<std::string>("id"));
            LOK_ASSERT_EQUAL(std::string(NewPath), file->getValue<std::string>("newPath"));
            TRANSITION_STATE(_phase, Phase::WaitRefreshLinkAccess);
            queueCommand("linkedfile refresh id=" + std::string(OldPath));
            return false;
        }

        // A section is not linked to a path the storage did not give for its file.
        if (_phase == Phase::WaitRelinkRefused &&
            message.starts_with("error: cmd=linkedfilerelink"))
        {
            LOK_ASSERT_MESSAGE("The relink is refused",
                               message.find("kind=notmoved") != std::string_view::npos);
            TRANSITION_STATE(_phase, Phase::WaitRelinked);
            queueCommand("linkedfile relink id=" + std::string(OldPath) +
                         " path=" + std::string(NewPath));
            return false;
        }

        // It is linked to where the storage said the file is now.
        if (_phase == Phase::WaitRelinked && message.starts_with("linkedfile:"))
        {
            LOK_ASSERT_MESSAGE("The section is relinked",
                               message.find("\"status\":\"relinked\"") != std::string_view::npos);
            TRANSITION_STATE(_phase, Phase::WaitRelinkedList);
            queueCommand("linkedfile list");
            return false;
        }

        if (_phase == Phase::WaitRelinkedList && message.starts_with("linkedfiles:"))
        {
            Poco::JSON::Object::Ptr object;
            LOK_ASSERT_MESSAGE("The list is JSON",
                               JsonUtil::parseJSON(std::string(message.substr(message.find('{'))),
                                                   object));
            const Poco::JSON::Array::Ptr links = object->getArray("links");
            LOK_ASSERT_MESSAGE("The list has one link", links && links->size() == 1);
            const Poco::JSON::Object::Ptr link = links->getObject(0);
            // Then the section links to the new path, still reads the copy, and keeps the
            // reference. Without the fix in place, a moved file could not be linked again.
            LOK_ASSERT_EQUAL(std::string(NewPath), link->getValue<std::string>("id"));
            LOK_ASSERT(link->getValue<bool>("readable"));
            LOK_ASSERT_EQUAL(std::string(ChapterReference),
                             link->getValue<std::string>("source"));
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("moved-file-relinked");
            return false;
        }

        if (_phase != Phase::WaitList || !message.starts_with("linkedfiles:"))
            return false;

        Poco::JSON::Object::Ptr object;
        LOK_ASSERT_MESSAGE("The list is JSON",
                           JsonUtil::parseJSON(std::string(message.substr(message.find('{'))),
                                               object));
        const Poco::JSON::Array::Ptr links = object->getArray("links");
        LOK_ASSERT_MESSAGE("The list has one link", links && links->size() == 1);
        const Poco::JSON::Object::Ptr link = links->getObject(0);
        if (!link->getValue<bool>("readable"))
        {
            // The kit may not have taken the copy yet when the client asks.
            TRANSITION_STATE(_phase, Phase::WaitRegistered);
            return false;
        }

        // The section still links to the path it had, and reads the file the reference found.
        // Without the fix in place, the file was not asked for by its reference.
        LOK_ASSERT_EQUAL(std::string(OldPath), link->getValue<std::string>("id"));
        LOK_ASSERT_EQUAL(std::string(ChapterReference), link->getValue<std::string>("source"));

        // The user tries to link the section to another file than the storage gave.
        TRANSITION_STATE(_phase, Phase::WaitRelinkRefused);
        queueCommand("linkedfile relink id=" + std::string(OldPath) + " path=elsewhere.odt");
        return false;
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::Load);
        TRANSITION_STATE(_phase, Phase::WaitLinkAccess);
        // The user reads the chapter, which the list shows as not checked yet.
        queueCommand("linkedfile refresh id=" + std::string(OldPath));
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
        {
            WSD_CMD(command);
            return;
        }

        if (_phase == Phase::WaitRegistered &&
            std::chrono::steady_clock::now() - _chapterServed > std::chrono::milliseconds(500))
        {
            if (++_listsAsked > 20)
            {
                failTest("copy-never-readable");
                return;
            }

            TRANSITION_STATE(_phase, Phase::WaitList);
            _chapterServed = std::chrono::steady_clock::now();
            WSD_CMD("linkedfile list");
        }
    }
};

UnitBase* unit_create_wsd(void) { return new UnitLinkedFilesMoved(); }

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
