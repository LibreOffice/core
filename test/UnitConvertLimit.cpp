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
 * A conversion request that arrives while the server runs as many conversions as it may is
 * refused with 503 Service Unavailable and a Retry-After header. Once a running conversion ends,
 * a new one is accepted again.
 */

#include <config.h>

#include <common/Common.hpp>
#include <common/Unit.hpp>
#include <net/HttpRequest.hpp>

#include <test/helpers.hpp>

#include <Poco/Util/LayeredConfiguration.h>

#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <thread>

namespace
{
/// How long each kit holds the start of its conversion, so a conversion is still running when the
/// next request arrives.
constexpr std::chrono::seconds ConversionHold(5);

std::shared_ptr<const http::Response> sendConvertTo(const std::string& testname)
{
    std::shared_ptr<http::Session> session = http::Session::create(helpers::getTestServerURI());
    session->setTimeout(std::chrono::seconds(60));

    http::Request request("/cool/convert-to/pdf", http::Request::VERB_POST);
    helpers::MultipartFormBody form;
    form.addStringPart("data", "Hello World Content", "text/plain", "hello.txt");
    form.applyTo(request);

    std::shared_ptr<const http::Response> response = session->syncRequest(request);
    TST_LOG("Conversion request answered with status "
            << (response ? static_cast<int>(response->statusCode()) : 0));
    return response;
}

bool hasStatus(const std::shared_ptr<const http::Response>& response, http::StatusCode status)
{
    return response && response->state() == http::Response::State::Complete &&
           response->statusCode() == status;
}
} // namespace

class UnitConvertLimit : public UnitWSD
{
    bool _workerStarted = false;
    std::thread _worker;
    std::atomic<int> _brokersCreated = 0;

public:
    UnitConvertLimit()
        : UnitWSD("UnitConvertLimit")
    {
        setHasKitHooks();
        setTimeout(std::chrono::minutes(3));
    }

    ~UnitConvertLimit() override
    {
        if (_worker.joinable())
            _worker.join();
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        UnitWSD::configure(config);

        config.setBool("storage.filesystem[@allow]", false);
        config.setUInt("per_document.max_concurrent_conversions", 1);
    }

    void onDocBrokerCreate(const std::string&) override { ++_brokersCreated; }

    void invokeWSDTest() override
    {
        if (_workerStarted)
            return;
        _workerStarted = true;

        _worker = std::thread([this] { runTest(); });
    }

    void runTest()
    {
        std::shared_ptr<const http::Response> firstResponse;
        std::thread first([this, &firstResponse] { firstResponse = sendConvertTo(testname); });

        // The first conversion is running once its broker exists.
        const std::chrono::steady_clock::time_point deadline =
            std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (_brokersCreated == 0 && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds(50));

        if (_brokersCreated == 0)
        {
            first.join();
            failTest("The first conversion did not start");
            return;
        }

        std::shared_ptr<const http::Response> refused = sendConvertTo(testname);
        first.join();

        if (!hasStatus(refused, http::StatusCode::ServiceUnavailable))
        {
            failTest("A conversion above the limit was not refused with 503");
            return;
        }

        if (refused->header().get("Retry-After").empty())
        {
            failTest("The refused conversion has no Retry-After header");
            return;
        }

        if (!hasStatus(firstResponse, http::StatusCode::OK))
        {
            failTest("The conversion within the limit did not succeed");
            return;
        }

        // The ended conversion frees its place once its kit has gone, which can take a moment
        // after the answer.
        std::shared_ptr<const http::Response> accepted;
        const std::chrono::steady_clock::time_point retryDeadline =
            std::chrono::steady_clock::now() + std::chrono::seconds(20);
        do
        {
            accepted = sendConvertTo(testname);
            if (!hasStatus(accepted, http::StatusCode::ServiceUnavailable))
                break;
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
        } while (std::chrono::steady_clock::now() < retryDeadline);

        if (!hasStatus(accepted, http::StatusCode::OK))
        {
            failTest("A conversion after the running one ended was not accepted");
            return;
        }

        passTest("Conversions above the limit are refused and accepted again later");
    }
};

class UnitConvertLimitKit : public UnitKit
{
public:
    UnitConvertLimitKit()
        : UnitKit("UnitConvertLimitKit")
    {
        setTimeout(std::chrono::minutes(3));
    }

    bool filterKitMessage(WebSocketHandler*, std::string& message) override
    {
        // The session message starts the conversion in this kit.
        if (message.starts_with("session "))
        {
            TST_LOG("Holding the conversion for " << ConversionHold.count() << " seconds");
            std::this_thread::sleep_for(ConversionHold);
        }

        return false;
    }
};

UnitBase* unit_create_wsd(void) { return new UnitConvertLimit(); }

UnitBase* unit_create_kit(void) { return new UnitConvertLimitKit(); }

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
