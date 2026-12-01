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
 * Integration test for a storage that answers the questions about the sources of linked slides
 * only, and the questions about the files of a master document with an error, a bare 404. The
 * view of a master document that keeps when its chapter was last modified checks the chapter once
 * it is loaded: the chapter is shown as failed, not as missing, as the storage said nothing about
 * it, and the storage is asked once.
 */

#include <config.h>

#include <Unit.hpp>
#include <WopiTestServer.hpp>
#include <common/JsonUtil.hpp>
#include <test/testlog.hpp>

#include <Poco/JSON/Array.h>
#include <Poco/JSON/Object.h>
#include <Poco/Net/HTTPRequest.h>
#include <Poco/URI.h>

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

class UnitLinkedFilesOtherKind : public WopiTestServer
{
    STATE_ENUM(Phase, Load, WaitStatus, Done)
    _phase;

    bool _loadSent = false;

public:
    UnitLinkedFilesOtherKind()
        : WopiTestServer("UnitLinkedFilesOtherKind", "master-status.odm")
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
        if (uriReq.getPath().ends_with("/linkaccess"))
        {
            // The view checks its chapter once, and does not ask again by its reference, as
            // the storage said nothing about the chapter.
            TST_LOG("The storage is asked: " << request.getURI());
            LOK_ASSERT_STATE(_phase, Phase::Load);
            TRANSITION_STATE(_phase, Phase::WaitStatus);
            http::Response httpResponse(http::StatusCode::NotFound);
            httpResponse.setContentLength(0);
            socket->sendAndShutdown(httpResponse);
            return true;
        }
        return WopiTestServer::handleHttpRequest(request, message, socket);
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode /*code*/,
                                      const bool /*flush*/, int& /*unitReturn*/) override
    {
        if (_phase != Phase::WaitStatus || !isFilesMessage(message))
            return false;

        TST_LOG("The client is told: " << message);
        Poco::JSON::Object::Ptr object;
        LOK_ASSERT_MESSAGE(
            "The status is JSON",
            JsonUtil::parseJSON(std::string(message.substr(message.find('{'))), object));
        const Poco::JSON::Array::Ptr files = object->getArray("files");
        LOK_ASSERT_MESSAGE("The status has one file", files && files->size() == 1);
        const std::string state = files->getObject(0)->getValue<std::string>("state");
        if (state == "notchecked")
            return false;

        // Without the fix in place, the chapter was shown as missing.
        LOK_ASSERT_EQUAL(std::string("failed"), state);
        TRANSITION_STATE(_phase, Phase::Done);
        passTest("chapter-failed-on-a-storage-of-the-other-kind");
        return false;
    }

    void invokeWSDTest() override
    {
        if (_phase == Phase::Load && !_loadSent)
        {
            _loadSent = true;
            initWebsocket("/wopi/files/0?access_token=anything");
            WSD_CMD("load url=" + getWopiSrc());
        }
    }
};

UnitBase* unit_create_wsd(void) { return new UnitLinkedFilesOtherKind(); }

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
