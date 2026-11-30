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
 * Integration test for a view that may not change a master document. The document keeps when
 * its chapter was last modified, which makes the server check the chapter once a view that may
 * change the document is loaded. This view is not one: the storage is asked nothing, neither
 * once the view is loaded nor when its client asks, and the client is told nothing about the
 * chapter, though it may still read which files the document links to.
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

class UnitLinkedFilesReadOnly : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitRefused, WaitList, WaitQuiet, Done)
    _phase;

    bool _loadSent = false;
    bool _commandDue = false;
    std::chrono::steady_clock::time_point _listed;

public:
    UnitLinkedFilesReadOnly()
        : WopiTestServer("UnitLinkedFilesReadOnly", "master-status.odm")
        , _phase(Phase::Load)
    {
    }

    void configCheckFileInfo(const Poco::Net::HTTPRequest& /*request*/,
                             Poco::JSON::Object::Ptr& fileInfo) override
    {
        fileInfo->set("UserCanWrite", false);
        fileInfo->set("SupportsRelativeLinkAccess", true);
        fileInfo->set("SupportsLinkAccess", true);
    }

    bool handleHttpRequest(const Poco::Net::HTTPRequest& request, std::istream& message,
                           const std::shared_ptr<StreamSocket>& socket) override
    {
        const Poco::URI uriReq(request.getURI());
        // A view that may not change the document asks the storage nothing.
        if (uriReq.getPath().ends_with("/linkaccess"))
        {
            failTest("A read-only view asked the storage: " + request.getURI());
            return true;
        }
        return WopiTestServer::handleHttpRequest(request, message, socket);
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (message.starts_with("linkedfilestatus:"))
        {
            failTest("A read-only view was told how the linked files are");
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
        TRANSITION_STATE(_phase, Phase::WaitRefused);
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

UnitBase* unit_create_wsd(void) { return new UnitLinkedFilesReadOnly(); }

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
