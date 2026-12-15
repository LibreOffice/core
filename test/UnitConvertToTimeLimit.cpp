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
 * A convert-to request gets an HTTP answer also when its conversion does not finish:
 * - A conversion that runs past per_document.limit_convert_secs gets 500 with X-ERROR-KIND
 *   docexpired, soon after the limit.
 * - A conversion whose Kit ends gets 500 with X-ERROR-KIND docunloading.
 */

#include <config.h>

#include <common/Unit.hpp>

#include <test/helpers.hpp>

#include <Poco/Net/FilePartSource.h>
#include <Poco/Net/HTMLForm.h>
#include <Poco/Net/HTTPClientSession.h>
#include <Poco/Net/HTTPRequest.h>
#include <Poco/Net/HTTPResponse.h>
#include <Poco/Path.h>
#include <Poco/StreamCopier.h>
#include <Poco/URI.h>
#include <Poco/Util/LayeredConfiguration.h>

#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <unistd.h>

namespace
{
/// The time limit of a conversion in this test. The limit counts from the start of the conversion.
constexpr std::chrono::seconds ConvertLimit(15);

/// How long a Kit stops responding for. It is longer than the time limit, so the limit ends the
/// conversion. Same if a  Kit receives SIGTERM signal.
constexpr std::chrono::seconds StallDuration(60);

/// The conversion of a document uploaded under this name does not finish within the time limit,
/// because its Kit stops responding when asked to save.
const std::string StallName = "timelimitstall.odt";

/// The Kit of a document uploaded under this name ends when asked to save.
const std::string KitEndName = "timelimitkitend.odt";
} // namespace

class UnitConvertToTimeLimit : public UnitWSD
{
    bool _workerStarted = false;
    std::thread _worker;

    /// The number of Kits that have started.
    int _kitCount = 0;
    std::mutex _kitMutex;
    std::condition_variable _kitStarted;

    /// Wait until "count" number of Kits have started. Each conversion takes a Kit of its own.
    bool waitForKits(int count)
    {
        std::unique_lock<std::mutex> lock(_kitMutex);
        if (_kitStarted.wait_for(lock, std::chrono::seconds(60),
                                 [this, count] { return _kitCount >= count; }))
            return true;

        TST_LOG("Expected " << count << " Kits to have started, but " << _kitCount << " did");
        return false;
    }

    /// Convert hello.odt, uploaded with the name uploadName to PDF. Returns the HTTP status,
    /// or -1  when no answer came, and sets errorKind to the X-ERROR-KIND header.
    int convert(const std::string& uploadName, std::string& errorKind)
    {
        try
        {
            std::unique_ptr<Poco::Net::HTTPClientSession> session(
                helpers::createSession(Poco::URI(helpers::getTestServerURI())));
            session->setTimeout(Poco::Timespan(120, 0));

            Poco::Net::HTTPRequest request(Poco::Net::HTTPRequest::HTTP_POST,
                                           "/cool/convert-to/pdf");
            Poco::Net::HTMLForm form;
            form.setEncoding(Poco::Net::HTMLForm::ENCODING_MULTIPART);
            form.addPart("data",
                         new Poco::Net::FilePartSource(Poco::Path(TDOC, "hello.odt").toString(),
                                                       uploadName, "application/octet-stream"));
            form.prepareSubmit(request);
            form.write(session->sendRequest(request));

            Poco::Net::HTTPResponse response;
            std::istream& stream = session->receiveResponse(response);
            std::ostringstream body;
            Poco::StreamCopier::copyStream(stream, body);
            errorKind = response.has("X-ERROR-KIND") ? response.get("X-ERROR-KIND") : "";
            return static_cast<int>(response.getStatus());
        }
        catch (const std::exception& exception)
        {
            TST_LOG("No answer to the conversion of " << uploadName << ": " << exception.what());
            return -1;
        }
    }

    /// Check that the conversion of the upload is answered with 500 and the expected kind.
    bool expectFailure(const std::string& uploadName, const std::string& expectedKind,
                       std::chrono::seconds maxDuration)
    {
        const auto start = std::chrono::steady_clock::now();
        std::string errorKind;
        const int status = convert(uploadName, errorKind);
        const auto duration = std::chrono::steady_clock::now() - start;
        TST_LOG("The conversion of "
                << uploadName << " was answered with " << status << " and X-ERROR-KIND ["
                << errorKind << "] after "
                << std::chrono::duration_cast<std::chrono::milliseconds>(duration));

        if (status != 500 || errorKind != expectedKind)
        {
            TST_LOG("Expected 500 with X-ERROR-KIND [" << expectedKind << ']');
            return false;
        }

        if (duration > maxDuration)
        {
            TST_LOG("Expected the answer within " << maxDuration);
            return false;
        }

        return true;
    }

public:
    UnitConvertToTimeLimit()
        : UnitWSD("UnitConvertToTimeLimit")
    {
        setHasKitHooks();
        setTimeout(std::chrono::minutes(5));
    }

    ~UnitConvertToTimeLimit()
    {
        if (_worker.joinable())
            _worker.join();
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        UnitWSD::configure(config);

        config.setBool("ssl.enable", true);
        config.setInt("per_document.limit_convert_secs", ConvertLimit.count());
        config.setBool("storage.filesystem[@allow]", false);
    }

    void newChild(const std::shared_ptr<ChildProcess>& /*child*/) override
    {
        std::lock_guard<std::mutex> lock(_kitMutex);
        ++_kitCount;
        _kitStarted.notify_all();
    }

    void invokeWSDTest() override
    {
        if (_workerStarted)
            return;
        _workerStarted = true;

        _worker = std::thread(
            [this]
            {
                // The answer comes soon after the limit.
                const std::chrono::seconds stallMaxDuration =
                    ConvertLimit + std::chrono::seconds(20);
                if (!waitForKits(1) || !expectFailure(StallName, "docexpired", stallMaxDuration))
                {
                    exitTest(TestResult::Failed);
                    return;
                }

                if (!waitForKits(2) ||
                    !expectFailure(KitEndName, "docunloading", std::chrono::seconds(60)))
                {
                    exitTest(TestResult::Failed);
                    return;
                }

                exitTest(TestResult::Ok);
            });
    }
};

class UnitKitConvertToTimeLimit : public UnitKit
{
public:
    UnitKitConvertToTimeLimit()
        : UnitKit("UnitKitConvertToTimeLimit")
    {
        setTimeout(std::chrono::minutes(5));
    }

    bool filterKitMessage(WebSocketHandler*, std::string& message) override
    {
        if (message.find(" saveas ") == std::string::npos)
            return false;

        if (message.find(Poco::Path(StallName).getBaseName()) != std::string::npos)
        {
            TST_LOG("Not responding for " << StallDuration << ", on [" << message << ']');
            std::this_thread::sleep_for(StallDuration);
            return false;
        }

        if (message.find(Poco::Path(KitEndName).getBaseName()) != std::string::npos)
        {
            TST_LOG("Ending the Kit on [" << message << ']');
            _exit(0);
        }

        return false;
    }
};

UnitBase* unit_create_wsd(void) { return new UnitConvertToTimeLimit(); }

UnitBase* unit_create_kit(void) { return new UnitKitConvertToTimeLimit(); }

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
