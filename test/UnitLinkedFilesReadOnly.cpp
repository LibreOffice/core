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
 * Integration tests for views of a master document whose storage is asked nothing about its
 * chapters: a view that may not change the document, and a view of a document whose storage does
 * not say SupportsLinkAccess. The document keeps when its chapter was last modified, which makes
 * the server check the chapter once a view that may change the document is loaded, when the
 * storage answers for the files a document links to. Here the storage is asked nothing, neither
 * once the view is loaded nor when its client asks, and the client is told nothing about the
 * chapter, though it may still read which files the document links to. And a view that may
 * change a text document that links to no file, on a storage that answers for linked files: it
 * is sent no remote links list at all.
 */

#include <config.h>

#include <Unit.hpp>
#include <WopiTestServer.hpp>
#include <test/testlog.hpp>

#include <Poco/JSON/Object.h>
#include <Poco/Net/HTTPRequest.h>
#include <Poco/URI.h>

#include <chrono>
#include <memory>
#include <string>
#include <string_view>

namespace
{
/// Whether a message tells the client how the linked files are: a remotelinks: list with files.
bool isFilesMessage(const std::string_view message)
{
    return message.starts_with("remotelinks:") &&
           message.find("\"files\"") != std::string_view::npos;
}
} // namespace

class UnitLinkedFilesReadOnly : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitRefused, WaitList, WaitQuiet, Done)
    _phase;

    bool _loadSent = false;
    bool _commandDue = false;
    std::chrono::steady_clock::time_point _listed;

public:
    /// The view may not change the master document; its storage does not answer for the files
    /// the master document links to; or the document links to no file.
    enum class Kind
    {
        ReadOnly,
        NoLinkAccess,
        NoLinks
    };

private:
    const Kind _kind;

public:
    UnitLinkedFilesReadOnly(const std::string& name, Kind kind)
        : WopiTestServer(name, kind == Kind::NoLinks ? "hello.odt" : "master-status.odm")
        , _phase(Phase::Load)
        , _kind(kind)
    {
    }

    void configCheckFileInfo(const Poco::Net::HTTPRequest& /*request*/,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        fileInfo->set("UserCanWrite", _kind != Kind::ReadOnly);
        fileInfo->set("SupportsLinkAccess", _kind != Kind::NoLinkAccess);
    }

    bool handleHttpRequest(const Poco::Net::HTTPRequest& request, std::istream& message,
                           const std::shared_ptr<StreamSocket>& socket) override
    {
        const Poco::URI uriReq(request.getURI());
        // The storage is asked nothing.
        if (uriReq.getPath().ends_with("/linkaccess"))
        {
            failTest("The storage was asked: " + request.getURI());
            return true;
        }
        return WopiTestServer::handleHttpRequest(request, message, socket);
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (isFilesMessage(message))
        {
            failTest("The client was told how the linked files are");
            return false;
        }
        // The document has no remote link either, so the client is sent no list.
        if (message.starts_with("remotelinks:"))
        {
            failTest("The client was sent a remote links list: " + std::string(message));
            return false;
        }

        if (_phase == Phase::WaitRefused && message.starts_with("error: cmd=linkedfile"))
        {
            LOK_ASSERT_MESSAGE("The check is refused",
                               message.find("kind=notallowed") != std::string_view::npos);
            TRANSITION_STATE(_phase, Phase::WaitList);
            _commandDue = true;
            return false;
        }

        // The client may still read which files the document links to; by the time it does,
        // the kit answered the lists the server asked for before.
        if (_phase == Phase::WaitList && message.starts_with("linkedfiles:"))
        {
            TRANSITION_STATE(_phase, Phase::WaitQuiet);
            _listed = std::chrono::steady_clock::now();
        }
        return false;
    }

    bool onDocumentLoaded(const std::string& message) override
    {
        TST_LOG("onDocumentLoaded: [" << message << ']');
        LOK_ASSERT_STATE(_phase, Phase::Load);
        // A view that may change a document whose storage answers for linked files may check
        // them; it has none.
        TRANSITION_STATE(_phase, _kind == Kind::NoLinks ? Phase::WaitList : Phase::WaitRefused);
        _commandDue = true;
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

        if (_commandDue)
        {
            _commandDue = false;
            const std::string command =
                _phase == Phase::WaitRefused ? "linkedfile check" : "linkedfile list";
            WSD_CMD(command);
            return;
        }

        // A question the server sent would have reached the storage by now.
        if (_phase == Phase::WaitQuiet &&
            std::chrono::steady_clock::now() - _listed > std::chrono::seconds(1))
        {
            TRANSITION_STATE(_phase, Phase::Done);
            passTest("read-only-view-asks-nothing");
        }
    }
};

UnitBase** unit_create_wsd_multi(void)
{
    return new UnitBase*[4]{ new UnitLinkedFilesReadOnly("UnitLinkedFilesReadOnly",
                                                         UnitLinkedFilesReadOnly::Kind::ReadOnly),
                             new UnitLinkedFilesReadOnly(
                                 "UnitLinkedFilesNoLinkAccess",
                                 UnitLinkedFilesReadOnly::Kind::NoLinkAccess),
                             new UnitLinkedFilesReadOnly("UnitLinkedFilesNoLinks",
                                                         UnitLinkedFilesReadOnly::Kind::NoLinks),
                             nullptr };
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
