/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * Copyright the Collabora Online contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

/*
 * A server configured with a service root serves everything under that root: the discovery points
 * at an editor page under the root, the editor page links its own files under the root, those
 * files are served, the health check answers, and a document loads and renders over a WebSocket
 * under the root.
 */

#include <config.h>

#include <common/Unit.hpp>
#include <net/HttpRequest.hpp>
#include <test/WebSocketSession.hpp>
#include <test/helpers.hpp>
#include <test/lokassert.hpp>

#include <Poco/AutoPtr.h>
#include <Poco/DOM/DOMParser.h>
#include <Poco/DOM/Document.h>
#include <Poco/DOM/Element.h>
#include <Poco/DOM/NodeList.h>
#include <Poco/URI.h>
#include <Poco/Util/LayeredConfiguration.h>

#include <chrono>
#include <memory>
#include <string>

using namespace std::literals;

namespace
{
/// Two path segments, as a reverse proxy that hosts several services often has.
const std::string ServiceRoot = "/office/collabora";

/// The value of the attribute that starts at the first occurrence of attributeStart in html, such
/// as href=" for a link, or an empty string when there is none.
std::string attributeValueAfter(const std::string& html, const std::string& attributeStart,
                                std::size_t from = 0)
{
    const std::size_t start = html.find(attributeStart, from);
    if (start == std::string::npos)
        return std::string();

    const std::size_t valueStart = start + attributeStart.size();
    const std::size_t valueEnd = html.find('"', valueStart);
    if (valueEnd == std::string::npos)
        return std::string();

    return html.substr(valueStart, valueEnd - valueStart);
}
}

class UnitServiceRoot : public UnitWSD
{
    bool _started;

public:
    UnitServiceRoot()
        : UnitWSD("UnitServiceRoot")
        , _started(false)
    {
        setTimeout(2min);
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        UnitWSD::configure(config);

        config.setString("net.service_root", ServiceRoot);
    }

    /// The path of the editor page that the discovery gives for editing a text document.
    std::string testDiscovery()
    {
        const std::shared_ptr<const http::Response> discovery =
            http::get(helpers::getTestServerURI(), ServiceRoot + "/hosting/discovery");
        LOK_ASSERT_EQUAL(http::StatusCode::OK, discovery->statusLine().statusCode());

        Poco::XML::DOMParser parser;
        Poco::AutoPtr<Poco::XML::Document> xml = parser.parseString(discovery->getBody());
        Poco::AutoPtr<Poco::XML::NodeList> actions = xml->getElementsByTagName("action");
        std::string editorUrl;
        for (unsigned long i = 0; i < actions->length(); ++i)
        {
            Poco::XML::Element* action = static_cast<Poco::XML::Element*>(actions->item(i));
            if (action->getAttribute("name") == "edit" && action->getAttribute("ext") == "odt")
            {
                editorUrl = action->getAttribute("urlsrc");
                break;
            }
        }

        TST_LOG("Editor page in the discovery [" << editorUrl << ']');
        const std::string editorPath = Poco::URI(editorUrl).getPath();
        LOK_ASSERT_MESSAGE("The editor page is at " + editorPath,
                           editorPath.starts_with(ServiceRoot + "/browser/"));
        LOK_ASSERT_MESSAGE("The editor page is at " + editorPath,
                           editorPath.ends_with("/cool.html"));
        return editorPath;
    }

    /// The editor page fills in the service root everywhere, and the files it links are served.
    void testEditorPage(const std::string& editorPath)
    {
        const std::shared_ptr<const http::Response> page =
            http::get(helpers::getTestServerURI(), editorPath);
        LOK_ASSERT_EQUAL(http::StatusCode::OK, page->statusLine().statusCode());

        const std::string& html = page->getBody();
        LOK_ASSERT_MESSAGE("The editor page has an unfilled service root",
                           html.find("%SERVICE_ROOT%") == std::string::npos);
        LOK_ASSERT_EQUAL(ServiceRoot, attributeValueAfter(html, "data-service-root = \""));

        const std::size_t stylesheet = html.find("<link rel=\"stylesheet\"");
        LOK_ASSERT_MESSAGE("The editor page links no stylesheet", stylesheet != std::string::npos);
        const std::string stylesheetPath = attributeValueAfter(html, "href=\"", stylesheet);
        TST_LOG("First stylesheet [" << stylesheetPath << ']');
        LOK_ASSERT_MESSAGE("The stylesheet is at " + stylesheetPath,
                           stylesheetPath.starts_with(ServiceRoot + "/browser/"));

        const std::shared_ptr<const http::Response> css =
            http::get(helpers::getTestServerURI(), stylesheetPath);
        LOK_ASSERT_EQUAL(http::StatusCode::OK, css->statusLine().statusCode());
        LOK_ASSERT_MESSAGE("The stylesheet is empty", !css->getBody().empty());
    }

    /// The health check that a container runtime polls answers under the service root.
    void testHealthCheck()
    {
        const std::shared_ptr<const http::Response> response =
            http::get(helpers::getTestServerURI(), ServiceRoot + "/livez");
        LOK_ASSERT_EQUAL(http::StatusCode::OK, response->statusLine().statusCode());
    }

    /// A document opened over a WebSocket under the service root loads and renders a tile.
    void testDocumentLoad()
    {
        std::string documentPath, documentURL;
        helpers::getDocumentPathAndURL("hello.odt", documentPath, documentURL, testname);

        std::shared_ptr<SocketPoll> socketPoll = std::make_shared<SocketPoll>(testname + "Poll");
        socketPoll->startThread();

        std::shared_ptr<http::WebSocketSession> socket =
            helpers::loadDocAndGetSession(socketPoll, Poco::URI(helpers::getTestServerURI()),
                                          ServiceRoot + '/' + documentURL, testname);

        helpers::sendTextFrame(socket,
                               "tilecombine nviewid=0 part=0 width=256 height=256 tileposx=0 "
                               "tileposy=0 tilewidth=3840 tileheight=3840",
                               testname);
        const std::vector<char> tile = helpers::getTileMessage(socket, testname);
        LOK_ASSERT_MESSAGE("No tile came for the document", !tile.empty());

        socket->asyncShutdown();
        LOK_ASSERT_MESSAGE("Expected successful disconnection of the WebSocket",
                           socket->waitForDisconnection(10s));
    }

    void invokeWSDTest() override
    {
        if (_started)
            return;
        _started = true;

        const std::string editorPath = testDiscovery();
        testEditorPage(editorPath);
        testHealthCheck();
        testDocumentLoad();

        exitTest(TestResult::Ok);
    }
};

UnitBase* unit_create_wsd(void) { return new UnitServiceRoot(); }

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
