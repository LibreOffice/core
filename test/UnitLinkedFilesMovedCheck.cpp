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
 * Integration test for two chapters of a master document whose files are not where the document
 * links to them, found by the check once the view is loaded, which downloads nothing. The storage
 * answers for one reference at a time: the file of the first chapter was deleted, and so the
 * server asks for the second chapter again, whose file moved. Then the user links the second
 * chapter to where its file is now, which the server downloads for it first. The user asks for
 * that from the client, or from the context menu of the chapter in the Navigator, which offers it
 * because the server told the kit of the view which files moved.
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
/// The paths the document links its sections to, where the storage has no file, the references
/// the document kept for the files, and where the files are now.
constexpr std::string_view OldPathA = "chapter-a-old.odt";
constexpr std::string_view OldPathB = "chapter-b-old.odt";
constexpr std::string_view ReferenceA = "chapter-reference-a";
constexpr std::string_view ReferenceB = "chapter-reference-b";
constexpr std::string_view NewPathB = "chapters/b.odt";
/// The event for the context menu of the row of the second chapter, the third row after the text of
/// the master document and the first chapter.
constexpr std::string_view ContextMenuEvent =
    R"({"id":"globaltree","cmd":"contextmenu","data":"2","type":"treeview"})";
/// The file on the WOPI host, and the token the storage gives for it.
constexpr std::string_view ChapterWopiPath = "/wopi/files/chapter";
constexpr std::string_view ChapterToken = "chaptertoken";

/// The JSON object of a message, after its name, or null when there is none.
Poco::JSON::Object::Ptr jsonOf(const std::string_view message)
{
    Poco::JSON::Object::Ptr object;
    const std::size_t start = message.find('{');
    if (start == std::string_view::npos ||
        !JsonUtil::parseJSON(std::string(message.substr(start)), object))
        return Poco::JSON::Object::Ptr();
    return object;
}

/// Whether a message tells the client how the linked files are: a remotelinks: list with files.
bool isFilesMessage(const std::string_view message)
{
    if (!message.starts_with("remotelinks:"))
        return false;
    const Poco::JSON::Object::Ptr object = jsonOf(message);
    return object && object->has("files");
}

/// The rows of the menu that a jsdialog: message sends, or none when the message is no menu.
std::vector<std::string> menuRows(const Poco::JSON::Object::Ptr& dialog)
{
    std::vector<std::string> rows;
    if (!dialog || dialog->optValue<std::string>("type", std::string()) != "dropdown")
        return rows;
    const Poco::JSON::Array::Ptr children = dialog->getArray("children");
    for (std::size_t i = 0; children && i < children->size(); ++i)
    {
        const Poco::JSON::Object::Ptr child = JsonUtil::getObject(children, i);
        const Poco::JSON::Array::Ptr entries = child ? child->getArray("entries") : nullptr;
        for (std::size_t j = 0; entries && j < entries->size(); ++j)
        {
            const Poco::JSON::Object::Ptr entry = JsonUtil::getObject(entries, j);
            if (entry)
                rows.push_back(entry->optValue<std::string>("row", std::string()));
        }
    }
    return rows;
}

/// Whether rows has the row name.
bool hasRow(const std::vector<std::string>& rows, const std::string_view name)
{
    return std::find(rows.begin(), rows.end(), name) != rows.end();
}
} // namespace

class UnitLinkedFilesMovedCheck : public WopiTestServer
{
public:
    /// Where the user asks to link the chapter to where its file is now.
    enum class RelinkFrom
    {
        Client,
        Menu
    };

private:
    STATE_ENUM(Phase, Load, WaitLoadCheck, WaitFirstReference, WaitSecondReference, WaitMovedStatus,
               WaitNavigator, WaitLockLost, WaitMenuWithoutLock, WaitMenu, WaitRelinkAccess, WaitChapter, WaitRelinked,
               WaitRelinkedStatus, Done)
    _phase;

    const RelinkFrom _relinkFrom;
    /// Whether the storage refuses to keep the lock of the view before the user opens the menu.
    const bool _loseLock;
    bool _loadSent = false;
    /// The start of a message to the window of the Navigator.
    std::string _navigatorEvent;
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

    /// The file the storage has for a reference, or at a path, with where it is now.
    Poco::JSON::Object::Ptr fileEntry(const std::string_view reference,
                                      const std::string_view newPath)
    {
        Poco::JSON::Object::Ptr entry = new Poco::JSON::Object();
        entry->set("PersistentLink", std::string(reference));
        entry->set("Status", 200);
        entry->set("WOPISrc", getWopiHostURI() + std::string(ChapterWopiPath));
        entry->set("AccessToken", std::string(ChapterToken));
        entry->set("LastModifiedTime", "2026-11-30T10:00:00.000000Z");
        entry->set("RelativePath", std::string(newPath));
        return entry;
    }

    /// The file of the status message with the given id, or null.
    Poco::JSON::Object::Ptr statusOf(const std::string_view message, const std::string_view id)
    {
        const Poco::JSON::Object::Ptr object = jsonOf(message);
        LOK_ASSERT_MESSAGE("The status is JSON", object);
        const Poco::JSON::Array::Ptr files = object->getArray("files");
        for (std::size_t i = 0; files && i < files->size(); ++i)
        {
            const Poco::JSON::Object::Ptr file = JsonUtil::getObject(files, i);
            if (file && file->getValue<std::string>("id") == id)
                return file;
        }
        return Poco::JSON::Object::Ptr();
    }

public:
    UnitLinkedFilesMovedCheck(const std::string& name, RelinkFrom relinkFrom, bool loseLock)
        : WopiTestServer(name, "master-moved-two.odm")
        , _phase(Phase::Load)
        , _relinkFrom(relinkFrom)
        , _loseLock(loseLock)
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        WopiTestServer::configure(config);
        // The lock is refreshed every second, so the storage can refuse it soon.
        if (_loseLock)
            config.setInt("storage.wopi.locking.refresh", 1);
    }

    void configCheckFileInfo(const Poco::Net::HTTPRequest& /*request*/,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        fileInfo->set("SupportsLinkAccess", true);
        if (_loseLock)
            fileInfo->set("SupportsLocks", true);
    }

    std::unique_ptr<http::Response>
    assertLockRequest(const Poco::Net::HTTPRequest& request) override
    {
        // The storage keeps the lock until the Navigator is open, and then refuses it.
        if (_phase != Phase::WaitLockLost || request.get("X-WOPI-Override", "") != "LOCK")
            return nullptr;
        std::unique_ptr<http::Response> response =
            std::make_unique<http::Response>(http::StatusCode::Conflict);
        response->set("X-WOPI-LockFailureReason", "Locked by another application");
        response->setContentLength(0);
        return response;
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
            const std::string kind = JsonUtil::getJSONValue<std::string>(object, "Kind");
            bool metadataOnly = false;
            JsonUtil::findJSONValue(object, "MetadataOnly", metadataOnly);

            // The storage adds no links of its own for the user.
            const Poco::JSON::Array::Ptr persistentLinks = object->getArray("PersistentLinks");
            if (kind == "persistent" && persistentLinks && persistentLinks->size() == 1 &&
                persistentLinks->getElement<std::string>(0) == "DEFAULTS")
            {
                sendJson(socket, new Poco::JSON::Object());
                return true;
            }

            if (kind == "relative" && (_phase == Phase::Load || _phase == Phase::WaitLoadCheck))
            {
                // Once the view is loaded, both chapters are checked, without their contents.
                LOK_ASSERT(metadataOnly);
                const Poco::JSON::Array::Ptr paths = object->getArray("RelativePaths");
                LOK_ASSERT_MESSAGE("The question names both paths", paths && paths->size() == 2);
                Poco::JSON::Object::Ptr answer = new Poco::JSON::Object();
                Poco::JSON::Array::Ptr links = new Poco::JSON::Array();
                for (const std::string_view oldPath : { OldPathA, OldPathB })
                {
                    Poco::JSON::Object::Ptr missing = new Poco::JSON::Object();
                    missing->set("RelativePath", std::string(oldPath));
                    missing->set("Status", 404);
                    links->add(missing);
                }
                answer->set("Links", links);
                TRANSITION_STATE(_phase, Phase::WaitFirstReference);
                sendJson(socket, answer);
                return true;
            }

            if (kind == "persistent")
            {
                // This storage answers for one reference at a time, the one in PersistentLink.
                LOK_ASSERT(metadataOnly);
                const std::string first =
                    JsonUtil::getJSONValue<std::string>(object, "PersistentLink");
                if (_phase == Phase::WaitFirstReference)
                {
                    // The file of the first chapter was deleted.
                    LOK_ASSERT_MESSAGE("Both references are asked for",
                                       persistentLinks && persistentLinks->size() == 2);
                    LOK_ASSERT_EQUAL(std::string(ReferenceA), first);
                    TRANSITION_STATE(_phase, Phase::WaitSecondReference);
                    http::Response httpResponse(http::StatusCode::NotFound);
                    httpResponse.setContentLength(0);
                    socket->sendAndShutdown(httpResponse);
                    return true;
                }

                // The second chapter is asked for again on its own. Without the fix in place, the
                // answer for the first reference was taken for both.
                LOK_ASSERT_STATE(_phase, Phase::WaitSecondReference);
                LOK_ASSERT_MESSAGE("The second reference is asked for again",
                                   persistentLinks && persistentLinks->size() == 1);
                LOK_ASSERT_EQUAL(std::string(ReferenceB), first);
                TRANSITION_STATE(_phase, Phase::WaitMovedStatus);
                sendJson(socket, fileEntry(ReferenceB, NewPathB));
                return true;
            }

            // The user links the second chapter to its new path, where it is downloaded from.
            LOK_ASSERT_STATE(_phase, Phase::WaitRelinkAccess);
            LOK_ASSERT(!metadataOnly);
            const Poco::JSON::Array::Ptr paths = object->getArray("RelativePaths");
            LOK_ASSERT_MESSAGE("The question names the new path", paths && paths->size() == 1);
            LOK_ASSERT_EQUAL(std::string(NewPathB), paths->getElement<std::string>(0));
            Poco::JSON::Object::Ptr entry = fileEntry(ReferenceB, NewPathB);
            Poco::JSON::Object::Ptr answer = new Poco::JSON::Object();
            Poco::JSON::Array::Ptr links = new Poco::JSON::Array();
            links->add(entry);
            answer->set("Links", links);
            TRANSITION_STATE(_phase, Phase::WaitChapter);
            sendJson(socket, answer);
            return true;
        }

        if (path == std::string(ChapterWopiPath) + "/contents")
        {
            // Nothing is downloaded before the user relinks.
            TST_LOG("The chapter is downloaded: " << request.getURI());
            LOK_ASSERT_STATE(_phase, Phase::WaitChapter);
            TRANSITION_STATE(_phase, Phase::WaitRelinked);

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
        if (message.starts_with("error: cmd=linkedfilerelink"))
        {
            // Without the fix in place, the kit had no copy to relink from.
            failTest("relink-failed: " + std::string(message));
            return false;
        }

        const Poco::JSON::Object::Ptr dialog =
            message.starts_with("jsdialog:") ? jsonOf(message) : Poco::JSON::Object::Ptr();
        // The Navigator opens, and the user asks for the context menu of the second chapter.
        if (_phase == Phase::WaitNavigator && dialog &&
            dialog->optValue<std::string>("jsontype", std::string()) == "navigator")
        {
            _navigatorEvent = "dialogevent " + dialog->get("id").toString() + ' ';
            if (_loseLock)
            {
                // The storage refuses to keep the lock of the view first.
                TRANSITION_STATE(_phase, Phase::WaitLockLost);
                return false;
            }
            TRANSITION_STATE(_phase, Phase::WaitMenu);
            queueCommand(_navigatorEvent + std::string(ContextMenuEvent));
            return false;
        }

        if (_phase == Phase::WaitLockLost && message.starts_with("lockfailed:"))
        {
            TRANSITION_STATE(_phase, Phase::WaitMenuWithoutLock);
            queueCommand(_navigatorEvent + std::string(ContextMenuEvent));
            return false;
        }

        // The menu offers to link the chapter to where its file is now, which the user chooses.
        // Without the fix in place, the menu had no such entry.
        const std::vector<std::string> rows = menuRows(dialog);
        if (_phase == Phase::WaitMenuWithoutLock && hasRow(rows, "deleteentry"))
        {
            // A view that lost its lock may not change the document, and its menu offers to link
            // no file. Without the fix in place, the menu still offered it.
            LOK_ASSERT_MESSAGE("The menu offers no relink", !hasRow(rows, "relink"));
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("no-relink-after-lock-lost");
            return false;
        }

        if (_phase == Phase::WaitMenu && hasRow(rows, "deleteentry"))
        {
            LOK_ASSERT_MESSAGE("The menu offers to relink", hasRow(rows, "relink"));
            TRANSITION_STATE(_phase, Phase::WaitRelinkAccess);
            queueCommand(_navigatorEvent +
                         R"({"id":"__MENU__","cmd":"select","data":"relink","type":"menu"})");
            return false;
        }

        if (_phase == Phase::WaitRelinked && message.starts_with("linkedfile:"))
        {
            const Poco::JSON::Object::Ptr answer = jsonOf(message);
            LOK_ASSERT_MESSAGE("The section is relinked",
                               answer && answer->optValue<std::string>("status", std::string()) ==
                                             "relinked");
            TRANSITION_STATE(_phase, Phase::WaitRelinkedStatus);
            return false;
        }

        if (!isFilesMessage(message))
            return false;
        TST_LOG("The client is told: " << message);

        if (_phase == Phase::WaitMovedStatus)
        {
            // The first chapter is missing, the second one moved to where the storage said.
            const Poco::JSON::Object::Ptr fileA = statusOf(message, OldPathA);
            const Poco::JSON::Object::Ptr fileB = statusOf(message, OldPathB);
            if (!fileA || !fileB || fileB->getValue<std::string>("state") != "moved")
                return false;
            LOK_ASSERT_EQUAL(std::string("missing"), fileA->getValue<std::string>("state"));
            LOK_ASSERT_EQUAL(std::string(NewPathB), fileB->getValue<std::string>("newPath"));
            if (_relinkFrom == RelinkFrom::Menu)
            {
                TRANSITION_STATE(_phase, Phase::WaitNavigator);
                queueCommand("uno .uno:Navigator?Navigator:bool=true");
                return false;
            }

            TRANSITION_STATE(_phase, Phase::WaitRelinkAccess);
            // A second click while the first one is under way changes nothing.
            queueCommand("linkedfile relink id=" + std::string(OldPathB) +
                         " path=chapters%2Fb.odt");
            queueCommand("linkedfile relink id=" + std::string(OldPathB) +
                         " path=chapters%2Fb.odt");
            return false;
        }

        if (_phase == Phase::WaitRelinkedStatus)
        {
            // The second chapter is linked where it is now; the first one is still missing.
            const Poco::JSON::Object::Ptr fileA = statusOf(message, OldPathA);
            const Poco::JSON::Object::Ptr fileB = statusOf(message, NewPathB);
            if (!fileB || statusOf(message, OldPathB))
                return false;
            LOK_ASSERT_EQUAL(std::string("available"), fileB->getValue<std::string>("state"));
            LOK_ASSERT_MESSAGE("The first chapter is still there", fileA);
            LOK_ASSERT_EQUAL(std::string("missing"), fileA->getValue<std::string>("state"));
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("moved-chapters-relinked-after-check");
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

        std::string command;
        if (takeCommand(command))
            WSD_CMD(command);
    }
};

UnitBase** unit_create_wsd_multi(void)
{
    return new UnitBase*[4]{
        new UnitLinkedFilesMovedCheck("UnitLinkedFilesMovedCheck",
                                      UnitLinkedFilesMovedCheck::RelinkFrom::Client,
                                      /*loseLock=*/false),
        new UnitLinkedFilesMovedCheck("UnitLinkedFilesMovedMenu",
                                      UnitLinkedFilesMovedCheck::RelinkFrom::Menu,
                                      /*loseLock=*/false),
        new UnitLinkedFilesMovedCheck("UnitLinkedFilesMovedLockLost",
                                      UnitLinkedFilesMovedCheck::RelinkFrom::Menu,
                                      /*loseLock=*/true),
        nullptr
    };
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
