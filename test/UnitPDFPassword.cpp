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
 * Unit tests for PDFs with passwords. A PDF that a save writes back with the same passwords opens
 * for commenting, or for editing when it carries the ODF document it was made from. A PDF that a
 * save cannot write back as it was, such as one whose permissions deny changes, opens for viewing
 * only.
 */

#include <config.h>

#include <Unit.hpp>
#include <WebSocketSession.hpp>
#include <common/JsonUtil.hpp>
#include <helpers.hpp>
#include <test/lokassert.hpp>

#include <Poco/Path.h>
#include <Poco/URI.h>

#include <chrono>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <thread>

using namespace std::literals;

namespace
{
std::string readFile(const std::string& path)
{
    std::ifstream stream(path, std::ios::binary);
    std::ostringstream contents;
    contents << stream.rdbuf();
    return contents.str();
}

Poco::JSON::Object::Ptr parseStatus(const std::string& status, const std::string& testname)
{
    Poco::JSON::Object::Ptr object;
    LOK_ASSERT(JsonUtil::parseJSON(status.substr(strlen("status: ")), object));
    return object;
}

/// Waits for the file mode message that tells the view it may not comment.
void assertViewOnly(const std::shared_ptr<http::WebSocketSession>& socket,
                    const std::string& testname)
{
    for (int message = 0; message < 10; ++message)
    {
        const std::string fileMode = helpers::assertResponseString(socket, "filemode:", testname);
        if (fileMode.find("\"editComment\": false") != std::string::npos)
        {
            LOK_ASSERT(fileMode.find("\"readOnly\": true") != std::string::npos);
            return;
        }
    }
    LOK_ASSERT_FAIL("The view kept the permission to comment");
}

/// The view adds no comment to the document.
void assertCommentRefused(const std::shared_ptr<http::WebSocketSession>& socket,
                          const std::string& testname)
{
    helpers::sendTextFrame(
        socket, "uno .uno:InsertAnnotation {\"Text\":{\"type\":\"string\",\"value\":\"Note\"}}",
        testname);
    LOK_ASSERT(helpers::getResponseString(socket, "comment:", testname, 3s).empty());
}
}

/// A hybrid PDF with an open password opens for editing with that password, saves with it, and
/// opens again with its text.
class UnitPDFPasswordHybrid : public UnitWSD
{
public:
    UnitPDFPasswordHybrid()
        : UnitWSD("UnitPDFPasswordHybrid")
    {
        setTimeout(120s);
    }

    void invokeWSDTest() override
    {
        std::string documentPath, documentURL;
        helpers::getDocumentPathAndURL("hybrid_writer_password.pdf", documentPath, documentURL,
                                       testname);
        const std::string originalContents = readFile(documentPath);

        std::shared_ptr<SocketPoll> socketPoll = std::make_shared<SocketPoll>(testname + "Poll");
        socketPoll->startThread();
        Poco::URI uri(helpers::getTestServerURI());

        {
            std::shared_ptr<http::WebSocketSession> socket =
                helpers::connectLOKit(socketPoll, uri, documentURL, testname);
            helpers::sendTextFrame(socket, "load url=" + documentURL + " password=test123",
                                   testname);
            helpers::assertResponseString(socket, "hybridpdf: edit", testname);
            helpers::assertResponseString(socket, "status:", testname);

            helpers::sendTextFrame(socket, "textinput id=0 text=x", testname);
            helpers::assertResponseString(socket, "statechanged: .uno:ModifiedStatus=true",
                                          testname);
            helpers::sendTextFrame(socket, "save dontTerminateEdit=0 dontSaveIfUnmodified=0",
                                   testname);
            helpers::assertResponseString(socket, "statechanged: .uno:ModifiedStatus=false",
                                          testname);
            socket->asyncShutdown();
        }

        // The stored PDF is encrypted and carries the document.
        std::string savedContents;
        for (int attempt = 0; attempt < 100; ++attempt)
        {
            savedContents = readFile(documentPath);
            if (savedContents != originalContents)
                break;
            std::this_thread::sleep_for(100ms);
        }
        LOK_ASSERT_MESSAGE("The saved file did not reach the storage",
                           savedContents != originalContents);
        LOK_ASSERT(savedContents.find("/Encrypt") != std::string::npos);
        LOK_ASSERT(savedContents.find("/Type /EmbeddedFile") != std::string::npos);

        // The password opens the saved file for editing again, with the text typed before. The
        // saved file loads under a name of its own, as a document that is not open yet.
        const std::string savedPath = documentPath + "-saved.pdf";
        {
            std::ofstream saved(savedPath, std::ios::binary);
            saved << savedContents;
        }
        std::string encodedUri;
        Poco::URI::encode("file://" + Poco::Path(savedPath).makeAbsolute().toString(), ":/?",
                          encodedUri);
        const std::string savedURL = "cool/" + encodedUri + "/ws";
        std::shared_ptr<http::WebSocketSession> socket =
            helpers::connectLOKit(socketPoll, uri, savedURL, testname);
        helpers::sendTextFrame(socket, "load url=" + savedURL + " password=test123", testname);
        helpers::assertResponseString(socket, "hybridpdf: edit", testname);
        helpers::assertResponseString(socket, "status:", testname);
        helpers::sendTextFrame(socket, "uno .uno:SelectAll", testname);
        helpers::sendTextFrame(socket, "gettextselection mimetype=text/plain;charset=utf-8",
                               testname);
        const std::string text =
            helpers::assertResponseString(socket, "textselectioncontent:", testname);
        LOK_ASSERT_MESSAGE(text, text.find("xHello world") != std::string::npos);

        exitTest(TestResult::Ok);
    }
};

/// A PDF whose permissions deny changes and comments opens for viewing only and stays as it was.
class UnitPDFPasswordRestricted : public UnitWSD
{
public:
    UnitPDFPasswordRestricted()
        : UnitWSD("UnitPDFPasswordRestricted")
    {
        setTimeout(120s);
    }

    void invokeWSDTest() override
    {
        std::string documentPath, documentURL;
        helpers::getDocumentPathAndURL("pdf_permission_password.pdf", documentPath, documentURL,
                                       testname);
        const std::string originalContents = readFile(documentPath);

        std::shared_ptr<SocketPoll> socketPoll = std::make_shared<SocketPoll>(testname + "Poll");
        socketPoll->startThread();
        Poco::URI uri(helpers::getTestServerURI());
        std::shared_ptr<http::WebSocketSession> socket =
            helpers::connectLOKit(socketPoll, uri, documentURL, testname);

        // The view learns that it may not comment, then gets the status of the document. A
        // comment sent at once after the load, before the status, is refused too.
        helpers::sendTextFrame(socket, "load url=" + documentURL, testname);
        helpers::sendTextFrame(socket,
                               "uno .uno:InsertAnnotation "
                               "{\"Text\":{\"type\":\"string\",\"value\":\"Early\"}}",
                               testname);
        assertViewOnly(socket, testname);
        const std::string status = helpers::assertResponseString(socket, "status:", testname);
        LOK_ASSERT_EQUAL(true, JsonUtil::getJSONValue<bool>(parseStatus(status, testname),
                                                            "viewonlypdf"));
        assertCommentRefused(socket, testname);

        // A second view is a viewer from the start.
        std::shared_ptr<http::WebSocketSession> second =
            helpers::connectLOKit(socketPoll, uri, documentURL, testname);
        helpers::sendTextFrame(second, "load url=" + documentURL, testname);
        assertViewOnly(second, testname);
        helpers::assertResponseString(second, "status:", testname);
        assertCommentRefused(second, testname);

        // The PDF is not written again, neither to the storage nor as a download.
        helpers::sendTextFrame(socket, "save dontTerminateEdit=0 dontSaveIfUnmodified=0",
                               testname);
        helpers::sendTextFrame(socket, "downloadas name=copy.pdf id=export format=pdf options=",
                               testname);
        LOK_ASSERT(helpers::getResponseString(socket, "downloadas:", testname, 3s).empty());
        LOK_ASSERT(readFile(documentPath) == originalContents);

        exitTest(TestResult::Ok);
    }
};

/// A hybrid PDF whose embedded document is locked with its permission password, and whose
/// permissions restrict nothing, opens with the open password as a PDF, for viewing only.
class UnitPDFPasswordHybridLocked : public UnitWSD
{
public:
    UnitPDFPasswordHybridLocked()
        : UnitWSD("UnitPDFPasswordHybridLocked")
    {
        setTimeout(120s);
    }

    void invokeWSDTest() override
    {
        std::string documentPath, documentURL;
        helpers::getDocumentPathAndURL("hybrid_writer_source_password.pdf", documentPath,
                                       documentURL, testname);

        std::shared_ptr<SocketPoll> socketPoll = std::make_shared<SocketPoll>(testname + "Poll");
        socketPoll->startThread();
        Poco::URI uri(helpers::getTestServerURI());
        std::shared_ptr<http::WebSocketSession> socket =
            helpers::connectLOKit(socketPoll, uri, documentURL, testname);

        helpers::sendTextFrame(socket, "load url=" + documentURL + " password=test123", testname);
        assertViewOnly(socket, testname);
        const std::string status = helpers::assertResponseString(socket, "status:", testname);
        Poco::JSON::Object::Ptr object = parseStatus(status, testname);
        LOK_ASSERT_EQUAL(std::string("drawing"),
                         JsonUtil::getJSONValue<std::string>(object, "type"));
        LOK_ASSERT_EQUAL(true, JsonUtil::getJSONValue<bool>(object, "viewonlypdf"));
        assertCommentRefused(socket, testname);

        exitTest(TestResult::Ok);
    }
};

UnitBase** unit_create_wsd_multi(void)
{
    return new UnitBase* [4]
    {
        new UnitPDFPasswordHybrid(), new UnitPDFPasswordRestricted(),
            new UnitPDFPasswordHybridLocked(), nullptr
    };
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
