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

// Test various copy/paste pieces ...

#include <config.h>

#include <HttpRequest.hpp>
#include <Unit.hpp>
#include <WebSocketSession.hpp>
#include <common/Clipboard.hpp>
#include <common/JsonUtil.hpp>
#include <helpers.hpp>
#include <lokassert.hpp>
#include <wsd/COOLWSD.hpp>
#include <wsd/ClientSession.hpp>

using namespace std::literals;
using namespace Poco::Net;

namespace
{
/// The plain text of bullets.odt, as copied after selecting all of it.
const std::string BulletsPlainText("    \xe2\x80\xa2 first\n"
                                   "    \xe2\x80\xa2 second\n"
                                   "    \xe2\x80\xa2 third");
}

std::shared_ptr<ClientSession> getChildSession(size_t session)
{
    std::shared_ptr<DocumentBroker> broker;
    std::shared_ptr<ClientSession> clientSession;

    std::vector<std::shared_ptr<DocumentBroker>> brokers = COOLWSD::getBrokersTestOnly();
    assert(brokers.size() > 0);
    broker = brokers[0];
    auto sessions = broker->getSessionsTestOnlyUnsafe();
    assert(sessions.size() > 0 && session < sessions.size());
    return sessions[session];
}

std::string getSessionClipboardURI(size_t session)
{
    std::shared_ptr<ClientSession> clientSession = getChildSession(session);

    std::string tag = clientSession->getClipboardURI(false); // nominally thread unsafe
    return tag;
}

// Inside the WSD process
class UnitCopyPasteWriter : public UnitWSD
{
    STATE_ENUM(Phase, RunTest, WaitDocClose, PostCloseTest, Done) _phase;

    /// The clipboard URI of the view, still valid for the clipboard saved when the view closed.
    std::string _clipURI;

    /// Fetches the clipboard at the URI and returns the body of the answer.
    std::string fetchClipboard(const std::string& clipURI)
    {
        std::shared_ptr<http::Session> httpSession = http::Session::create(clipURI);
        std::shared_ptr<const http::Response> httpResponse =
            httpSession->syncRequest(http::Request(Poco::URI(clipURI).getPathAndQuery()));
        LOK_ASSERT_EQUAL(http::StatusCode::OK, httpResponse->statusLine().statusCode());
        return httpResponse->getBody();
    }

    /// Returns the payload written again from the entries read from it. Equal to the payload when
    /// the size of each entry matches its content.
    std::string rewriteClipboard(const std::string& payload)
    {
        std::istringstream in(payload);
        ClipboardData data;
        LOK_ASSERT(data.read(in));
        std::ostringstream out;
        data.write(out);
        return out.str();
    }

public:
    UnitCopyPasteWriter()
        : UnitWSD("UnitCopyPasteWriter")
        , _phase(Phase::RunTest)
    {
    }

    void onDocBrokerDestroy(const std::string& /*docKey*/) override
    {
        LOK_ASSERT_STATE(_phase, Phase::WaitDocClose);
        TRANSITION_STATE(_phase, Phase::PostCloseTest);
    }

    void runTest()
    {
        // Given a Writer document with bullets:
        std::string documentPath, documentURL;
        helpers::getDocumentPathAndURL("bullets.odt", documentPath, documentURL, testname);
        std::shared_ptr<http::WebSocketSession> socket = helpers::loadDocAndGetSession(
            socketPoll(), Poco::URI(helpers::getTestServerURI()), documentURL, testname);
        helpers::sendTextFrame(socket, "uno .uno:SelectAll", testname);

        // When copying the content of the document:
        helpers::sendAndDrain(socket, testname, "uno .uno:Copy", "statechanged:");

        // Then make sure asking for multiple, specific formats results in a JSON answer, it's what
        // JS expects:
        {
            std::string clipURI = getSessionClipboardURI(0);
            clipURI += "&MimeType=text/html,text/plain;charset=utf-8";
            std::shared_ptr<http::Session> httpSession = http::Session::create(clipURI);
            std::shared_ptr<const http::Response> httpResponse =
                httpSession->syncRequest(http::Request(Poco::URI(clipURI).getPathAndQuery()));
            LOK_ASSERT_EQUAL(http::StatusCode::OK, httpResponse->statusLine().statusCode());
            const std::string& body = httpResponse->getBody();
            Poco::JSON::Object::Ptr object;
            // This failed, we didn't return JSON.
            LOK_ASSERT(JsonUtil::parseJSON(body, object));
            LOK_ASSERT(object->has("text/html"));
            std::string actualPlainText = object->get("text/plain;charset=utf-8").toString();
            LOK_ASSERT_EQUAL(actualPlainText, BulletsPlainText);
        }

        // Now also test HTML only:
        {
            std::string clipURI = getSessionClipboardURI(0);
            clipURI += "&MimeType=text/html";
            std::shared_ptr<http::Session> httpSession = http::Session::create(clipURI);
            std::shared_ptr<const http::Response> httpResponse =
                httpSession->syncRequest(http::Request(Poco::URI(clipURI).getPathAndQuery()));
            LOK_ASSERT_EQUAL(http::StatusCode::OK, httpResponse->statusLine().statusCode());
            const std::string& body = httpResponse->getBody();
            Poco::JSON::Object::Ptr object;
            LOK_ASSERT(JsonUtil::parseJSON(body, object));
            LOK_ASSERT(object->has("text/html"));
        }

        testMetaOriginKeepsSizes();

        _clipURI = getSessionClipboardURI(0);
        TRANSITION_STATE(_phase, Phase::WaitDocClose);
        socket->asyncShutdown();
        LOK_ASSERT(socket->waitForDisconnection(5s));
    }

    /// The meta-origin div goes into the HTML entry of a clipboard with every format, and the
    /// size of each entry still counts the bytes of its content, also for UTF-8 text.
    void testMetaOriginKeepsSizes()
    {
        const std::string plain("Gr\xc3\xbc\xc3\x9f\xc3\xa9");
        const std::string html("<!DOCTYPE html><html><body>" + plain + "</body></html>");
        std::ostringstream payload;
        payload << "text/html\n" << std::hex << html.size() << "\n" << html << "\n"
                << "text/plain;charset=utf-8\n" << plain.size() << "\n" << plain << "\n";

        std::shared_ptr<ClientSession> clientSession = getChildSession(0);
        std::istringstream copyIn(payload.str());
        std::ostringstream copyOut;
        LOK_ASSERT(clientSession->postProcessClipboardContent(copyIn, copyOut));
        const std::string copied = copyOut.str();
        LOK_ASSERT_EQUAL(rewriteClipboard(copied), copied);

        std::istringstream copiedIn(copied);
        ClipboardData data;
        LOK_ASSERT(data.read(copiedIn));
        std::string copiedHtml;
        LOK_ASSERT(data.findType("text/html", copiedHtml));
        LOK_ASSERT(copiedHtml.find("data-coolorigin=") != std::string::npos);
        LOK_ASSERT(copiedHtml.find(plain + "</div></body></html>") != std::string::npos);
        std::string copiedPlain;
        LOK_ASSERT(data.findType("text/plain;charset=utf-8", copiedPlain));
        LOK_ASSERT_EQUAL(plain, copiedPlain);

        // Pasting the copied clipboard takes the div out again and gives back what the kit wrote.
        std::istringstream pasteIn(copied);
        std::ostringstream pasteOut;
        LOK_ASSERT(clientSession->preProcessSetClipboardPayload(pasteIn, pasteOut));
        LOK_ASSERT_EQUAL(payload.str(), pasteOut.str());
    }

    /// The clipboard saved when the view closed answers each request in the same layout as the
    /// view did while it was open, with the meta origin in the HTML and the plain text alone.
    void postCloseTest()
    {
        // HTML and plain text, as the browser asks for when copying:
        {
            const std::string body =
                fetchClipboard(_clipURI + "&MimeType=text/html,text/plain;charset=utf-8");
            Poco::JSON::Object::Ptr object;
            // This failed, the saved clipboard was answered with every format instead of JSON.
            LOK_ASSERT(JsonUtil::parseJSON(body, object));
            const std::string html = object->get("text/html").toString();
            LOK_ASSERT(html.find("first") != std::string::npos);
            LOK_ASSERT(html.find("data-coolorigin=") != std::string::npos);
            LOK_ASSERT_EQUAL(BulletsPlainText,
                             object->get("text/plain;charset=utf-8").toString());
        }

        // HTML only:
        {
            const std::string body = fetchClipboard(_clipURI + "&MimeType=text/html");
            Poco::JSON::Object::Ptr object;
            LOK_ASSERT(JsonUtil::parseJSON(body, object));
            LOK_ASSERT(object->has("text/html"));
            LOK_ASSERT(!object->has("text/plain;charset=utf-8"));
        }

        // Every format, as another view downloads it to paste:
        {
            const std::string body = fetchClipboard(_clipURI);
            // This failed, the size of the HTML entry did not count the meta-origin div.
            LOK_ASSERT_EQUAL(rewriteClipboard(body), body);
            std::istringstream in(body);
            ClipboardData data;
            LOK_ASSERT(data.read(in));
            std::string html;
            LOK_ASSERT(data.findType("text/html", html));
            LOK_ASSERT(html.find("data-coolorigin=") != std::string::npos);
            std::string plain;
            LOK_ASSERT(data.findType("text/plain;charset=utf-8", plain));
            LOK_ASSERT_EQUAL(BulletsPlainText, plain);
        }

        TRANSITION_STATE(_phase, Phase::Done);
        passTest("Got the saved clipboard in the requested layouts");
    }

    void invokeWSDTest() override
    {
        switch (_phase)
        {
            case Phase::RunTest:
            {
                runTest();
                break;
            }
            case Phase::WaitDocClose:
                break;
            case Phase::PostCloseTest:
                postCloseTest();
                break;
            case Phase::Done:
                break;
        }
    }
};

UnitBase* unit_create_wsd(void) { return new UnitCopyPasteWriter(); }

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
