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
 * Unit test for fake socket functionality used in testing.
 */

#include <config.h>

#include <algorithm>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <regex>
#include <vector>

#include <test/lokassert.hpp>

#include <cppunit/BriefTestProgressListener.h>
#include <cppunit/CompilerOutputter.h>
#include <cppunit/TestResult.h>
#include <cppunit/TestResultCollector.h>
#include <cppunit/TestRunner.h>
#include <cppunit/TextTestProgressListener.h>
#include <cppunit/extensions/HelperMacros.h>
#include <cppunit/extensions/TestFactoryRegistry.h>

#include "FakeSocket.hpp"

bool EnableExperimental = false;

class FakeSocketTest : public CPPUNIT_NS::TestFixture
{
    CPPUNIT_TEST_SUITE(FakeSocketTest);

    CPPUNIT_TEST(testBasic);

    CPPUNIT_TEST_SUITE_END();

    void testBasic();

public:
    FakeSocketTest()
    {
    }

    void setUp()
    {
        fakeSocketSetLoggingCallback([](const std::string& line)
                                     {
                                         std::cerr << line << '\n';
                                     });
    }

    void tearDown()
    {
    }
};

void FakeSocketTest::testBasic()
{
    constexpr std::string_view testname = __func__;

    int rc;
    ssize_t len;
    char buf[100];

    // First check invalid fds.

    rc = fakeSocketListen(10);
    LOK_ASSERT_EQUAL(-1, rc);
    LOK_ASSERT_EQUAL(EBADF, errno);

    len = fakeSocketWrite(20, "hah", 3);
    LOK_ASSERT_EQUAL(ssize_t(-1), len);
    LOK_ASSERT_EQUAL(EBADF, errno);

    len = fakeSocketRead(30, buf, 3);
    LOK_ASSERT_EQUAL(ssize_t(-1), len);
    LOK_ASSERT_EQUAL(EBADF, errno);

    // Create three sockets: s0, s1 and s2.
    int s0 = fakeSocketSocket();
    LOK_ASSERT(s0 >= 0);
    int s1 = fakeSocketSocket();
    LOK_ASSERT(s1 >= 0);
    int s2 = fakeSocketSocket();
    LOK_ASSERT(s2 >= 0);

    LOK_ASSERT(s0 != s1);
    LOK_ASSERT(s1 != s2);

    // Close s1 and create it anew
    fakeSocketClose(s1);

    s1 = fakeSocketSocket();
    LOK_ASSERT(s1 >= 0);

    // Listen on s0
    rc = fakeSocketListen(s0);
    LOK_ASSERT(rc != -1);

    // Start threads that accept connections to s0
    const int nthreads = 20;
    int acceptedSockets[nthreads];
    std::thread threads[nthreads];

    for (int i = 0; i < nthreads; i++)
    {
        threads[i] = std::thread([i, s0, &acceptedSockets] {
            // Cannot use LOK_ASSERT here as that throws and this thread has no Cppunit
            // exception handler. We check below after joining this thread.
            acceptedSockets[i] = fakeSocketAccept4(s0);
        });
    }

    int clientSockets[nthreads];
    for (int i = 0; i < nthreads; i++)
    {
        clientSockets[i] = fakeSocketSocket();
        fakeSocketConnect(clientSockets[i], s0);
    }

    // Verify that we got all connected up
    for (int i = 0; i < nthreads; i++)
        threads[i].join();

    for (int i = 0; i < nthreads; i++)
    {
        bool haveMatch = false;
        LOK_ASSERT(clientSockets[i] != -1);
        LOK_ASSERT(acceptedSockets[i] != -1);
        LOK_ASSERT(fakeSocketPeer(acceptedSockets[i]) != -1);
        LOK_ASSERT(fakeSocketPeer(clientSockets[i]) != -1);
        LOK_ASSERT(fakeSocketPeer(acceptedSockets[i]) != acceptedSockets[i]);
        LOK_ASSERT(fakeSocketPeer(clientSockets[i]) != clientSockets[i]);
        for (int j = 0; j < nthreads; j++)
        {
            LOK_ASSERT(clientSockets[i] != acceptedSockets[j]);
            if (fakeSocketPeer(clientSockets[i]) == acceptedSockets[j])
            {
                LOK_ASSERT_EQUAL(clientSockets[i], fakeSocketPeer(acceptedSockets[j]));
                LOK_ASSERT(!haveMatch);
                haveMatch = true;
            }
        }
        LOK_ASSERT(haveMatch);
    }

    // Some writing and reading
    len = fakeSocketWrite(clientSockets[0], "hello", 5);
    LOK_ASSERT(len != -1);

    len = fakeSocketWrite(clientSockets[0], "greetings", 9);
    LOK_ASSERT(len != -1);

    len = fakeSocketWrite(clientSockets[7], "moin", 4);
    LOK_ASSERT(len != -1);

    // fakeSocketAvailableDataLength() returns the length of the *first* buffer only, if any
    len = fakeSocketAvailableDataLength(fakeSocketPeer(clientSockets[0]));
    LOK_ASSERT_EQUAL(ssize_t(5), len);

    len = fakeSocketRead(fakeSocketPeer(clientSockets[0]), buf, 10);
    LOK_ASSERT_EQUAL(ssize_t(5), len);
    LOK_ASSERT_EQUAL(0, memcmp(buf, "hello", 5));

    len = fakeSocketAvailableDataLength(fakeSocketPeer(clientSockets[0]));
    LOK_ASSERT_EQUAL(ssize_t(9), len);

    len = fakeSocketRead(fakeSocketPeer(clientSockets[0]), buf, 100);
    LOK_ASSERT_EQUAL(ssize_t(9), len);
    LOK_ASSERT_EQUAL(0, memcmp(buf, "greetings", 9));

    len = fakeSocketRead(fakeSocketPeer(clientSockets[7]), buf, 100);
    LOK_ASSERT_EQUAL(ssize_t(4), len);
    LOK_ASSERT_EQUAL(0, memcmp(buf, "moin", 4));

    len = fakeSocketWrite(fakeSocketPeer(clientSockets[9]), "goodbye", 7);
    LOK_ASSERT(len > 0);

    len = fakeSocketRead(clientSockets[9], buf, 4);
    LOK_ASSERT_EQUAL(ssize_t(-1), len);
    // Note: not really the right errno, but what else? See FakeSocket.cpp.
    LOK_ASSERT_EQUAL(EAGAIN, errno);

    len = fakeSocketRead(clientSockets[9], buf, 100);
    LOK_ASSERT_EQUAL(ssize_t(7), len);

    // Close a socket. Reading from its peer should then return an EOF indication (0).
    fakeSocketClose(fakeSocketPeer(clientSockets[5]));

    len = fakeSocketAvailableDataLength(clientSockets[5]);
    LOK_ASSERT_EQUAL(ssize_t(0), len);

    len = fakeSocketRead(clientSockets[5], buf, 100);
    LOK_ASSERT_EQUAL(ssize_t(0), len);

    len = fakeSocketAvailableDataLength(clientSockets[5]);
    LOK_ASSERT_EQUAL(ssize_t(0), len);

    len = fakeSocketRead(clientSockets[5], buf, 100);
    LOK_ASSERT_EQUAL(ssize_t(0), len);

    // Test the "pipe" functionality, that creates an already connected socket pair.
    int pipe[2];
    rc = fakeSocketPipe2(pipe);
    LOK_ASSERT_EQUAL(0, rc);

    len = fakeSocketWrite(pipe[0], "x", 1);
    LOK_ASSERT_EQUAL(ssize_t(1), len);

    len = fakeSocketAvailableDataLength(pipe[1]);
    LOK_ASSERT_EQUAL(ssize_t(1), len);

    len = fakeSocketRead(pipe[1], buf, 1);
    LOK_ASSERT_EQUAL(ssize_t(1), len);

    LOK_ASSERT_EQUAL('x', buf[0]);

    len = fakeSocketWrite(pipe[1], "y", 1);
    LOK_ASSERT_EQUAL(ssize_t(1), len);

    len = fakeSocketRead(pipe[0], buf, 1);
    LOK_ASSERT_EQUAL(ssize_t(1), len);
    LOK_ASSERT_EQUAL('y', buf[0]);

    len = fakeSocketWrite(pipe[0], "z", 1);
    LOK_ASSERT_EQUAL(ssize_t(1), len);

    rc = fakeSocketShutdown(pipe[0]);
    LOK_ASSERT_EQUAL(0, rc);

    len = fakeSocketRead(pipe[1], buf, 1);
    LOK_ASSERT_EQUAL(ssize_t(1), len);
    LOK_ASSERT_EQUAL('z', buf[0]);

    len = fakeSocketWrite(pipe[0], "a", 1);
    LOK_ASSERT_EQUAL(ssize_t(-1), len);
    LOK_ASSERT_EQUAL(EPIPE, errno);

    len = fakeSocketRead(pipe[0], buf, 1);
    LOK_ASSERT_EQUAL(ssize_t(0), len);

    len = fakeSocketRead(pipe[0], buf, 1);
    LOK_ASSERT_EQUAL(ssize_t(0), len);

    rc = fakeSocketClose(pipe[0]);
    LOK_ASSERT_EQUAL(0, rc);

    rc = fakeSocketClose(pipe[0]);
    LOK_ASSERT_EQUAL(-1, rc);
    LOK_ASSERT_EQUAL(EBADF, errno);

    rc = fakeSocketClose(pipe[1]);
    LOK_ASSERT_EQUAL(0, rc);

    rc = fakeSocketClose(pipe[1]);
    LOK_ASSERT_EQUAL(-1, rc);
    LOK_ASSERT_EQUAL(EBADF, errno);

    // Create a pipe again.

    rc = fakeSocketPipe2(pipe);
    LOK_ASSERT_EQUAL(0, rc);

    len = fakeSocketAvailableDataLength(pipe[0]);
    LOK_ASSERT_EQUAL(ssize_t(-1), len);
    LOK_ASSERT_EQUAL(EAGAIN, errno);

    len = fakeSocketAvailableDataLength(pipe[1]);
    LOK_ASSERT_EQUAL(ssize_t(-1), len);
    LOK_ASSERT_EQUAL(EAGAIN, errno);

    // Test poll functionality.

    struct pollfd pollfds[4];

    pollfds[0].fd = s0;
    pollfds[0].events = POLLIN | POLLOUT;
    pollfds[1].fd = clientSockets[5];
    pollfds[1].events = POLLIN | POLLOUT;
    pollfds[2].fd = clientSockets[7];
    pollfds[2].events = POLLIN | POLLOUT;
    pollfds[3].fd = 1234;
    pollfds[3].events = POLLIN | POLLOUT;

    rc = fakeSocketPoll(pollfds, 4, -1);
    LOK_ASSERT_EQUAL(3, rc);
    // s0 is a listening socket, nothing.
    // Hmm, does a real poll() set POLLIN for a listening socket? Probably only if there is a
    // connection in progress, and that is not the case here for s0.
    LOK_ASSERT_EQUAL(0, static_cast<int>(pollfds[0].revents));
    // clientSockets[5] has a closed peer, apparently POLLIN is what should be set then?
    LOK_ASSERT_EQUAL(POLLIN, static_cast<int>(pollfds[1].revents));
    // clientSockets[7] has nothing to be read, but can be written to
    LOK_ASSERT_EQUAL(POLLOUT, static_cast<int>(pollfds[2].revents));
    // 1234 is invalid
    LOK_ASSERT_EQUAL(POLLNVAL, static_cast<int>(pollfds[3].revents));
}

CPPUNIT_TEST_SUITE_REGISTRATION(FakeSocketTest);

int main(int, char**)
{
    const char* envar = std::getenv("CPPUNIT_TEST_NAME");
    std::string testName;
    if (envar)
    {
        testName = std::string(envar);
    }
    if (!testName.empty() && testName != "FakeSocketTest")
    {
        return 0;
    }

    // Initialize logging that LOK_ASSERT() uses.
    std::string logLevel("fatal");
    bool withColor = false;
    bool logToFile = false;
    std::map<std::string, std::string> logProperties;
    Log::initialize("wsd", logLevel, withColor, logToFile, logProperties, false, {});

    CPPUNIT_NS::TestResult controller;
    CPPUNIT_NS::TestResultCollector result;
    controller.addListener(&result);
    CPPUNIT_NS::BriefTestProgressListener progress;
    controller.addListener(&progress);
    CPPUNIT_NS::TextTestProgressListener listener;
    controller.addListener(&listener);

    CPPUNIT_NS::Test* testRegistry = CPPUNIT_NS::TestFactoryRegistry::getRegistry().makeTest();

    CPPUNIT_NS::TestRunner runner;
    runner.addTest(testRegistry);
    runner.run(controller);

    CPPUNIT_NS::CompilerOutputter outputter(&result, std::cerr);
    outputter.setNoWrap();
    outputter.write();

    fakeSocketDumpState();

    return result.wasSuccessful() ? 0 : 1;
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
