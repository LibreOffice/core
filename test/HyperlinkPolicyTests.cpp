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

#include <config.h>

#include <string_view>

#include <cppunit/extensions/HelperMacros.h>

#include <common/HyperlinkPolicy.hpp>
#include <test/lokassert.hpp>

class HyperlinkPolicyTests: public CppUnit::TestFixture {
    CPPUNIT_TEST_SUITE(HyperlinkPolicyTests);
    CPPUNIT_TEST(testWebAndMailAddresses);
    CPPUNIT_TEST(testSchemeIgnoresCase);
    CPPUNIT_TEST(testOtherAddresses);
    CPPUNIT_TEST_SUITE_END();

    void testWebAndMailAddresses() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(HyperlinkPolicy::isWebOrMailAddress("https://www.example.org/a.pdf"));
        LOK_ASSERT(HyperlinkPolicy::isWebOrMailAddress("http://www.example.org/"));
        LOK_ASSERT(HyperlinkPolicy::isWebOrMailAddress("mailto:someone@example.org"));
    }

    void testSchemeIgnoresCase() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(HyperlinkPolicy::isWebOrMailAddress("HTTPS://www.example.org/"));
        LOK_ASSERT(HyperlinkPolicy::isWebOrMailAddress("MailTo:someone@example.org"));
    }

    void testOtherAddresses() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!HyperlinkPolicy::isWebOrMailAddress("file:///home/user/report.pdf"));
        LOK_ASSERT(!HyperlinkPolicy::isWebOrMailAddress("ftp://ftp.example.org/a.txt"));
        LOK_ASSERT(!HyperlinkPolicy::isWebOrMailAddress("www.example.org"));
        LOK_ASSERT(!HyperlinkPolicy::isWebOrMailAddress(""));
        LOK_ASSERT(!HyperlinkPolicy::isWebOrMailAddress("http"));
        LOK_ASSERT(!HyperlinkPolicy::isWebOrMailAddress("mailto"));
    }
};

CPPUNIT_TEST_SUITE_REGISTRATION(HyperlinkPolicyTests);

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
