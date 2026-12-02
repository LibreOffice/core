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

// A load balancer that picks the server from the WOPISrc query parameter sends a media request to
// the server that holds its document, and that server answers it with the media's own type.

#include <config.h>

#include <Common.hpp>
#include <FileUtil.hpp>
#include <HttpRequest.hpp>
#include <Unit.hpp>
#include <UnitHTTP.hpp>
#include <Util.hpp>
#include <WebSocketSession.hpp>
#include <helpers.hpp>
#include <lokassert.hpp>
#include <test.hpp>
#include <wsd/COOLWSD.hpp>
#include <wsd/ClientSession.hpp>
#include <wsd/DocumentBroker.hpp>

#include <Poco/URI.h>

#include <fstream>
#include <future>

using namespace std::literals;

namespace
{
/// The raw value of a query parameter, read the way a load balancer reads it: the query is split
/// at each '&' and nothing is decoded.
std::string getRawQueryParameter(const std::string& uri, const std::string& name)
{
    const auto query = uri.find('?');
    if (query == std::string::npos)
        return std::string();

    for (const std::string& parameter : Util::splitStringToVector(uri.substr(query + 1), '&'))
    {
        if (parameter.starts_with(name + '='))
            return parameter.substr(name.size() + 1);
    }

    return std::string();
}
}

// Inside the WSD process
class UnitMediaURI : public UnitWSD
{
public:
    UnitMediaURI()
        : UnitWSD("UnitMediaURI")
    {
        setTimeout(30s);
    }

    void invokeWSDTest() override
    {
        std::string documentPath, documentURL;
        helpers::getDocumentPathAndURL("hello.odp", documentPath, documentURL, testname);

        std::shared_ptr<http::WebSocketSession> socket = helpers::loadDocAndGetSession(
            socketPoll(), Poco::URI(helpers::getTestServerURI()), documentURL, testname);

        std::vector<std::shared_ptr<DocumentBroker>> brokers = COOLWSD::getBrokersTestOnly();
        LOK_ASSERT(!brokers.empty());
        auto sessions = brokers[0]->getSessionsTestOnlyUnsafe();
        LOK_ASSERT(!sessions.empty());

        const std::string mediaURI = sessions[0]->createMediaURI("media", "no-such-media");
        const std::string clipboardURI = sessions[0]->getClipboardURI(false);
        TST_LOG("Media URI [" << mediaURI << "], clipboard URI [" << clipboardURI << ']');

        const std::string wopiSrc = getRawQueryParameter(clipboardURI, "WOPISrc");
        LOK_ASSERT(!wopiSrc.empty());
        LOK_ASSERT_EQUAL(wopiSrc, getRawQueryParameter(mediaURI, "WOPISrc"));
        LOK_ASSERT_EQUAL(Util::getProcessIdentifier(),
                         getRawQueryParameter(mediaURI, "ServerId"));
        LOK_ASSERT_EQUAL("no-such-media"s, getRawQueryParameter(mediaURI, "Tag"));

        // The server finds the document and the view from the URI, and only the media is unknown.
        const auto path = mediaURI.find("/cool/media?");
        LOK_ASSERT(path != std::string::npos);
        auto httpSession = http::Session::create(helpers::getTestServerURI());
        const auto response = httpSession->syncRequest(http::Request(mediaURI.substr(path)));
        LOK_ASSERT(response);
        LOK_ASSERT_EQUAL(http::StatusCode::NotFound, response->statusCode());

        // Known media is served with the type its record gives.
        const std::string localDir = FileUtil::createRandomTmpDir();
        const std::string localFile = localDir + "/sound.ogg";
        std::ofstream(localFile) << "media";
        const std::string kitFile = brokers[0]->moveFileIntoJail(
            localFile, JAILED_DOCUMENT_ROOT + std::string("media/sound.ogg"));
        LOK_ASSERT(!kitFile.empty());
        FileUtil::removeFile(localDir, true);

        const std::string json = R"({"id":"sound","url":"file://)" + kitFile
                                 + R"(","mimeType":"audio/ogg"})";
        std::shared_ptr<DocumentBroker> broker = brokers[0];
        broker->addCallback([broker, json]() { broker->addEmbeddedMedia("sound", json); });

        // Media whose id holds a query separator is served.
        const std::string ampersandJson = R"({"id":"a&b","url":"file://)" + kitFile + R"("})";
        broker->addCallback([broker, ampersandJson]()
                            { broker->addEmbeddedMedia("a&b", ampersandJson); });
        const std::string ampersandURI = sessions[0]->createMediaURI("media", "a&b");
        const auto ampersandResponse =
            http::Session::create(helpers::getTestServerURI())
                ->syncRequest(
                    http::Request(ampersandURI.substr(ampersandURI.find("/cool/media?"))));
        LOK_ASSERT(ampersandResponse);
        LOK_ASSERT_EQUAL(http::StatusCode::OK, ampersandResponse->statusCode());

        const std::string soundURI = sessions[0]->createMediaURI("media", "sound");
        const auto soundResponse = http::Session::create(helpers::getTestServerURI())
                                       ->syncRequest(http::Request(
                                           soundURI.substr(soundURI.find("/cool/media?"))));
        LOK_ASSERT(soundResponse);
        LOK_ASSERT_EQUAL(http::StatusCode::OK, soundResponse->statusCode());
        LOK_ASSERT_EQUAL("audio/ogg"s, soundResponse->header().getContentType());
        LOK_ASSERT_EQUAL("nosniff"s, soundResponse->get("X-Content-Type-Options"));
        LOK_ASSERT_EQUAL("sandbox"s, soundResponse->get("Content-Security-Policy"));

        // Media that an exported SVG names is served from the URI the SVG is rewritten to. The
        // rewrite looks for the path a file has inside a chroot.
        if (!COOLWSD::NoCapsForKit)
        {
            const std::string clipDir = FileUtil::createRandomTmpDir();
            const std::string clipLocal = clipDir + "/clip\\1.mp4";
            std::ofstream(clipLocal) << "clip";
            const std::string clipFile = broker->moveFileIntoJail(
                clipLocal, JAILED_DOCUMENT_ROOT + std::string("media/clip\\1.mp4"));
            LOK_ASSERT(!clipFile.empty());
            FileUtil::removeFile(clipDir, true);

            const std::string svg = "<video src=\"file://" + clipFile + "\"/>";
            std::shared_ptr<ClientSession> session = sessions[0];
            auto processed = std::make_shared<std::promise<std::string>>();
            broker->addCallback([session, svg, processed]()
                                { processed->set_value(session->processSVGContent(svg)); });
            auto processedFuture = processed->get_future();
            LOK_ASSERT(processedFuture.wait_for(10s) == std::future_status::ready);
            const std::string rewritten = processedFuture.get();
            TST_LOG("Rewritten SVG [" << rewritten << ']');

            const auto srcStart = rewritten.find("src=\"");
            LOK_ASSERT(srcStart != std::string::npos);
            const auto srcEnd = rewritten.find('"', srcStart + 5);
            LOK_ASSERT(srcEnd != std::string::npos);
            const std::string clipURI =
                Util::replace(rewritten.substr(srcStart + 5, srcEnd - srcStart - 5), "&amp;", "&");
            const auto clipPath = clipURI.find("/cool/media?");
            LOK_ASSERT(clipPath != std::string::npos);
            const auto clipResponse = http::Session::create(helpers::getTestServerURI())
                                          ->syncRequest(http::Request(clipURI.substr(clipPath)));
            LOK_ASSERT(clipResponse);
            LOK_ASSERT_EQUAL(http::StatusCode::OK, clipResponse->statusCode());
            LOK_ASSERT_EQUAL("clip"s, std::string(clipResponse->getBody()));
        }

        socket->asyncShutdown();
        LOK_ASSERT_MESSAGE("Expected successful disconnection of the WebSocket",
                           socket->waitForDisconnection(5s));

        passTest("The media URI reaches its document's server, which serves the media");
    }
};

UnitBase* unit_create_wsd(void) { return new UnitMediaURI(); }

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
