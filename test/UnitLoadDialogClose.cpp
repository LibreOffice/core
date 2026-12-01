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
 * Closing the Text Import dialog of a CSV file before the document is loaded ends the load.
 */

#include <config.h>

#include <chrono>
#include <memory>
#include <string>

#include <Poco/JSON/Object.h>
#include <Poco/JSON/Parser.h>

#include <common/Unit.hpp>
#include <net/Socket.hpp>

#include <lokassert.hpp>
#include <helpers.hpp>

class UnitLoadDialogClose : public UnitWSD
{
public:
    UnitLoadDialogClose();

    void invokeWSDTest() override;
};

UnitLoadDialogClose::UnitLoadDialogClose()
    : UnitWSD("UnitLoadDialogClose")
{
    setTimeout(std::chrono::minutes(1));
}

void UnitLoadDialogClose::invokeWSDTest()
{
    std::string documentPath;
    std::string documentURL;
    helpers::getDocumentPathAndURL("text-import.csv", documentPath, documentURL, testname);

    std::shared_ptr<SocketPoll> socketPoll = std::make_shared<SocketPoll>("LoadDialogClosePoll");
    socketPoll->startThread();

    std::shared_ptr<http::WebSocketSession> socket =
        http::WebSocketSession::create(helpers::getTestServerURI());
    http::Request request(documentURL);
    socket->asyncRequest(request, socketPoll);
    helpers::sendTextFrame(socket, "load url=" + documentURL, testname);

    // Wait for the Text Import dialog, the first dialog message without an action.
    unsigned long long windowId = 0;
    while (windowId == 0)
    {
        const std::string message =
            helpers::getResponseString(socket, "jsdialog:", testname, std::chrono::seconds(30));
        LOK_ASSERT_MESSAGE("Expected the Text Import dialog", !message.empty());

        Poco::JSON::Parser parser;
        const auto object = parser.parse(message.substr(message.find('{')))
                                .extract<Poco::JSON::Object::Ptr>();
        if (object->optValue<std::string>("jsontype", std::string()) == "dialog" &&
            !object->has("action"))
            windowId = object->getValue<unsigned long long>("id");
    }

    helpers::sendTextFrame(socket, "windowcommand " + std::to_string(windowId) + " close",
                           testname);

    // The import is cancelled, so the load fails.
    const std::string error = helpers::getResponseString(socket, "error:", testname);
    LOK_ASSERT_MESSAGE("Expected the load to fail, got [" + error + ']',
                       error.starts_with("error: cmd=load kind=faileddocloading"));

    socket->asyncShutdown();
    exitTest(TestResult::Ok);
}

UnitBase* unit_create_wsd(void) { return new UnitLoadDialogClose(); }

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
