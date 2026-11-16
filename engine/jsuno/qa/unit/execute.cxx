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

#include <sal/config.h>

#include <chrono>
#include <cstddef>
#include <string>

#include <cppunit/TestFixture.h>
#include <cppunit/extensions/HelperMacros.h>
#include <cppunit/plugin/TestPlugIn.h>

#include <jsuno/jsuno.hxx>
#include <rtl/string.hxx>

#include "testexec.hxx"

namespace
{
class Execute : public CppUnit::TestFixture
{
public:
    void testReturnValue()
    {
        CPPUNIT_ASSERT_EQUAL(std::string("42"), testexec("(function () { return 42; })"_ostr).json);
        CPPUNIT_ASSERT_EQUAL(
            std::string("true"), testexec("(function () { return true; })"_ostr).json);
        CPPUNIT_ASSERT_EQUAL(
            std::string("\"hello\""), testexec("(function () { return 'hello'; })"_ostr).json);
        CPPUNIT_ASSERT_EQUAL(
            std::string("null"), testexec("(function () { return null; })"_ostr).json);
        CPPUNIT_ASSERT_EQUAL(
            std::string("[1,2,3]"), testexec("(function () { return [1, 2, 3]; })"_ostr).json);
        CPPUNIT_ASSERT_EQUAL(std::string("{\"a\":1,\"b\":\"two\"}"),
                             testexec("(function () { return {a: 1, b: 'two'}; })"_ostr).json);
        CPPUNIT_ASSERT_EQUAL(std::string(""), testexec("(function () {})"_ostr).json);
        CPPUNIT_ASSERT_EQUAL(
            std::string(""), testexec("(function () { return function () {}; })"_ostr).json);
        try
        {
            testexec("(function () { return 1n; })"_ostr);
            CPPUNIT_FAIL("expected jsuno::Exception");
        }
        catch (jsuno::Exception const& e)
        {
            CPPUNIT_ASSERT_EQUAL(std::string("TypeError"), e.name);
        }
    }

    void testThrows()
    {
        try
        {
            testexec("(function () { throw new Error('boom'); })"_ostr);
            CPPUNIT_FAIL("expected jsuno::Exception");
        }
        catch (jsuno::Exception const& e)
        {
            CPPUNIT_ASSERT_EQUAL(std::string("boom"), e.message);
            CPPUNIT_ASSERT_EQUAL(std::size_t(1), e.stack.size());
            CPPUNIT_ASSERT_EQUAL(std::string("<input>"), e.stack[0].source);
            CPPUNIT_ASSERT_EQUAL(std::string("1"), e.stack[0].line);
            CPPUNIT_ASSERT_EQUAL(std::string("26"), e.stack[0].column);
            CPPUNIT_ASSERT_EQUAL(std::string("<anonymous>"), e.stack[0].functionName);
            CPPUNIT_ASSERT_EQUAL(std::string("Error"), e.name);
        }
        try
        {
            testexec("(function () { throw new TypeError('bad type'); })"_ostr);
            CPPUNIT_FAIL("expected jsuno::Exception");
        }
        catch (jsuno::Exception const& e)
        {
            CPPUNIT_ASSERT_EQUAL(std::string("bad type"), e.message);
            CPPUNIT_ASSERT_EQUAL(std::string("TypeError"), e.name);
        }
        try
        {
            testexec("@@@ not valid JS"_ostr);
            CPPUNIT_FAIL("expected jsuno::Exception");
        }
        catch (jsuno::Exception const& e)
        {
            CPPUNIT_ASSERT_EQUAL(std::string("SyntaxError"), e.name);
        }
        try
        {
            testexec("(function () { throw 'plain string'; })"_ostr);
            CPPUNIT_FAIL("expected jsuno::Exception");
        }
        catch (jsuno::Exception const& e)
        {
            CPPUNIT_ASSERT_EQUAL(std::string("plain string"), e.message);
            CPPUNIT_ASSERT_EQUAL(std::string(""), e.name);
        }
        // A lone surrogate in the message comes out as U+FFFD, so the message is well-formed UTF-8:
        try {
            testexec("(function () { throw new Error('a\\uD83Db'); })"_ostr);
            CPPUNIT_FAIL("expected jsuno::Exception");
        } catch (jsuno::Exception const & e) {
            CPPUNIT_ASSERT_EQUAL(std::string("a\xEF\xBF\xBD" "b"), e.message);
        }
        CPPUNIT_ASSERT_EQUAL(
            std::string("[\"boom\",\"cpo.uno.RuntimeException: boom\"]"),
            testexec(
                "(function () { var e = new uno.idl.cpo.uno.RuntimeException({message: 'boom'});"
                    " return [e.message, String(e)]; })"_ostr).json);
    }

    void testArguments() {
        // The function gets the elements of the arguments array as its arguments:
        CPPUNIT_ASSERT_EQUAL(
            std::string("[40,\"two\",null]"),
            testexec("(function (a, b, c) { return [a, b, c]; })"_ostr, "[40, \"two\"]"_ostr)
                .json);
        // A script whose value is not a function is an error:
        try {
            testexec("42"_ostr);
            CPPUNIT_FAIL("expected jsuno::Exception");
        } catch (jsuno::Exception const & e) {
            CPPUNIT_ASSERT_EQUAL(std::string("TypeError"), e.name);
            CPPUNIT_ASSERT_EQUAL(std::string("the script is not a function"), e.message);
        }
        // Arguments that are not an array are an error:
        try {
            testexec("(function () {})"_ostr, "{}"_ostr);
            CPPUNIT_FAIL("expected jsuno::Exception");
        } catch (jsuno::Exception const & e) {
            CPPUNIT_ASSERT_EQUAL(std::string("TypeError"), e.name);
            CPPUNIT_ASSERT_EQUAL(std::string("the arguments are not an array"), e.message);
        }
        // Arguments that are not JSON are an error:
        try {
            testexec("(function () {})"_ostr, "[x]"_ostr);
            CPPUNIT_FAIL("expected jsuno::Exception");
        } catch (jsuno::Exception const & e) {
            CPPUNIT_ASSERT_EQUAL(std::string("SyntaxError"), e.name);
        }
    }

    void testLegacyUnoApiUse() {
        CPPUNIT_ASSERT(
            testexec("(function () { uno.idl.com.sun.star.uno.XInterface; })"_ostr)
                .usedLegacyUnoApi);
        CPPUNIT_ASSERT(
            testexec("(function () { uno.idl.cpo.uno.XInterface; })"_ostr).usedLegacyUnoApi);
        CPPUNIT_ASSERT(
            !testexec("(function () { uno.idl.scriptinterop.XFactory; })"_ostr).usedLegacyUnoApi);
        CPPUNIT_ASSERT(
            !testexec(
                "(function () { $internal.suppressLegacyUnoApiStart();"
                " uno.idl.com.sun.star.uno.XInterface;"
                " $internal.suppressLegacyUnoApiEnd(); })"_ostr).usedLegacyUnoApi);
        // A UNO exception thrown into the script is not the script's own use of the legacy API,
        // even though its JS representation is a cpo.uno.RuntimeException:
        CPPUNIT_ASSERT(
            !testexec(
                "(function () { try { cool.newAffineTransformBuilder(); } catch (e) {} })"_ostr)
                .usedLegacyUnoApi);
    }

    void testRegistrations() {
        // The result lists what the script registered, in order, with the options as JSON text:
        auto const result = testexec(
            "(function () { $internal.register('one', 'com.example.a', { languages: ['en-US'] });"
            " $internal.register('two', 'com.example.b', 42); })"_ostr);
        CPPUNIT_ASSERT_EQUAL(std::size_t(2), result.registrations.size());
        CPPUNIT_ASSERT_EQUAL(std::string("one"), result.registrations[0].kind);
        CPPUNIT_ASSERT_EQUAL(std::string("com.example.a"), result.registrations[0].extensionId);
        CPPUNIT_ASSERT_EQUAL(
            std::string("{\"languages\":[\"en-US\"]}"), result.registrations[0].options);
        CPPUNIT_ASSERT_EQUAL(std::string("two"), result.registrations[1].kind);
        CPPUNIT_ASSERT_EQUAL(std::string("com.example.b"), result.registrations[1].extensionId);
        CPPUNIT_ASSERT_EQUAL(std::string("42"), result.registrations[1].options);
        // Options that have no JSON representation are an error:
        try {
            testexec(
                "(function () { $internal.register('one', 'com.example.a', undefined); })"_ostr);
            CPPUNIT_FAIL("expected jsuno::Exception");
        } catch (jsuno::Exception const & e) {
            CPPUNIT_ASSERT_EQUAL(std::string("TypeError"), e.name);
            CPPUNIT_ASSERT_EQUAL(
                std::string("$internal.register: the options must be a JSON value"), e.message);
        }
    }

    void testLimits() {
        // A script that runs longer than its time limit is stopped:
        try {
            testexec(
                "(function () { for (;;) {} })"_ostr, "[]"_ostr, std::chrono::milliseconds(100));
            CPPUNIT_FAIL("expected jsuno::Exception");
        } catch (jsuno::Exception const & e) {
            CPPUNIT_ASSERT_EQUAL(std::string("InternalError"), e.name);
            CPPUNIT_ASSERT_EQUAL(std::string("interrupted"), e.message);
        }
        // A script that allocates more than its memory limit fails:
        try {
            testexec(
                "(function () { const a = [];"
                " for (;;) { a.push(new Array(100000).fill(0)); } })"_ostr,
                "[]"_ostr, {}, 16 * 1024 * 1024);
            CPPUNIT_FAIL("expected jsuno::Exception");
        } catch (jsuno::Exception const & e) {
            CPPUNIT_ASSERT_EQUAL(std::string("InternalError"), e.name);
            CPPUNIT_ASSERT_EQUAL(std::string("out of memory"), e.message);
        }
        // A script whose UNO property name cannot be converted within its memory limit fails:
        try {
            testexec(
                "(function () {"
                " return uno.componentContext['\\u00e9'.repeat(6 * 1024 * 1024)]; })"_ostr,
                "[]"_ostr, {}, 16 * 1024 * 1024);
            CPPUNIT_FAIL("expected jsuno::Exception");
        } catch (jsuno::Exception const & e) {
            CPPUNIT_ASSERT_EQUAL(std::string("InternalError"), e.name);
            CPPUNIT_ASSERT_EQUAL(std::string("out of memory"), e.message);
        }
        // A script that recurses without end fails, without exhausting the thread's stack:
        try {
            testexec("(function f() { return f() + 1; })"_ostr);
            CPPUNIT_FAIL("expected jsuno::Exception");
        } catch (jsuno::Exception const & e) {
            CPPUNIT_ASSERT_EQUAL(std::string("RangeError"), e.name);
            CPPUNIT_ASSERT_EQUAL(std::string("Maximum call stack size exceeded"), e.message);
        }
    }

    void testProxyWithoutHook() {
        // A proxy call that needs an answer fails at once when no session can answer it:
        CPPUNIT_ASSERT_EQUAL(
            std::string("true"),
            testexec(
                "(function () {"
                " const proxy = $internal.createProxy("
                "uno.idl.com.sun.star.lang.XServiceName, 'unanswered');"
                " $internal.takeProxy('unanswered');"
                " try { proxy.getServiceName(); } catch (e) {"
                " return e.message.endsWith(' not made, as no session can answer it'); } })"_ostr)
                .json);
    }

    CPPUNIT_TEST_SUITE(Execute);
    CPPUNIT_TEST(testReturnValue);
    CPPUNIT_TEST(testThrows);
    CPPUNIT_TEST(testArguments);
    CPPUNIT_TEST(testLegacyUnoApiUse);
    CPPUNIT_TEST(testRegistrations);
    CPPUNIT_TEST(testLimits);
    CPPUNIT_TEST(testProxyWithoutHook);
    CPPUNIT_TEST_SUITE_END();
};

CPPUNIT_TEST_SUITE_REGISTRATION(Execute);
}

CPPUNIT_PLUGIN_IMPLEMENT();

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
