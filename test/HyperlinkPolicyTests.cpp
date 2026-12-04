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

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

#include <unistd.h>

#include <cppunit/extensions/HelperMacros.h>

#include <common/HyperlinkPolicy.hpp>
#include <test/lokassert.hpp>

class HyperlinkPolicyTests: public CppUnit::TestFixture {
    CPPUNIT_TEST_SUITE(HyperlinkPolicyTests);
    CPPUNIT_TEST(testWebAndMailAddresses);
    CPPUNIT_TEST(testSchemeIgnoresCase);
    CPPUNIT_TEST(testOtherAddresses);
    CPPUNIT_TEST(testWebLinkOpens);
    CPPUNIT_TEST(testLocalDocumentOpens);
    CPPUNIT_TEST(testFolderIsShown);
    CPPUNIT_TEST(testSymbolicLinkIsShown);
    CPPUNIT_TEST(testDiskImageIsShown);
    CPPUNIT_TEST(testUnreadableFileIsShown);
    CPPUNIT_TEST(testRelativePathIsRefused);
    CPPUNIT_TEST(testMissingFileIsRefused);
    CPPUNIT_TEST(testOtherSchemeIsRefused);
    CPPUNIT_TEST_SUITE_END();

    std::filesystem::path _folder;

public:
    void setUp() override
    {
        _folder = std::filesystem::temp_directory_path()
                  / ("HyperlinkPolicyTests-" + std::to_string(getpid()));
        std::filesystem::create_directory(_folder);
        std::ofstream(_folder / "report.pdf") << "%PDF-1.4";
        std::ofstream(_folder / "backup.dmg") << "data";
        std::filesystem::create_symlink(_folder / "report.pdf", _folder / "latest.pdf");
        std::filesystem::create_directory(_folder / "private");
        std::ofstream(_folder / "private" / "notes.pdf") << "%PDF-1.4";
        std::filesystem::permissions(_folder / "private", std::filesystem::perms::none);
    }

    void tearDown() override
    {
        std::filesystem::permissions(_folder / "private", std::filesystem::perms::owner_all);
        std::filesystem::remove_all(_folder);
    }

private:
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

    void testWebLinkOpens() {
        constexpr std::string_view testname = __func__;
        const HyperlinkPolicy::LinkDecision decision
            = HyperlinkPolicy::decide("https://www.example.org/a.pdf");
        LOK_ASSERT(decision.action == HyperlinkPolicy::LinkAction::Open);
        LOK_ASSERT_EQUAL(std::string("https://www.example.org/a.pdf"), decision.target);
    }

    void testLocalDocumentOpens() {
        constexpr std::string_view testname = __func__;
        const std::string path = (_folder / "report.pdf").string<char>();
        const HyperlinkPolicy::LinkDecision decision = HyperlinkPolicy::decide("file://" + path);
        LOK_ASSERT(decision.action == HyperlinkPolicy::LinkAction::Open);
        LOK_ASSERT_EQUAL(path, decision.target);
    }

    void testFolderIsShown() {
        constexpr std::string_view testname = __func__;
        const HyperlinkPolicy::LinkDecision decision
            = HyperlinkPolicy::decide("file://" + _folder.string<char>());
        LOK_ASSERT(decision.action == HyperlinkPolicy::LinkAction::Reveal);
    }

    void testSymbolicLinkIsShown() {
        constexpr std::string_view testname = __func__;
        const HyperlinkPolicy::LinkDecision decision
            = HyperlinkPolicy::decide("file://" + (_folder / "latest.pdf").string<char>());
        LOK_ASSERT(decision.action == HyperlinkPolicy::LinkAction::Reveal);
    }

    void testDiskImageIsShown() {
        constexpr std::string_view testname = __func__;
        const HyperlinkPolicy::LinkDecision decision
            = HyperlinkPolicy::decide("file://" + (_folder / "backup.dmg").string<char>());
        LOK_ASSERT(decision.action == HyperlinkPolicy::LinkAction::Reveal);
    }

    void testUnreadableFileIsShown() {
        constexpr std::string_view testname = __func__;
        const HyperlinkPolicy::LinkDecision decision
            = HyperlinkPolicy::decide(
                "file://" + (_folder / "private" / "notes.pdf").string<char>());
        LOK_ASSERT(decision.action == HyperlinkPolicy::LinkAction::Reveal);
    }

    void testRelativePathIsRefused() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(HyperlinkPolicy::decide("file:report.pdf").action
                   == HyperlinkPolicy::LinkAction::Refuse);
    }

    void testMissingFileIsRefused() {
        constexpr std::string_view testname = __func__;
        const HyperlinkPolicy::LinkDecision decision
            = HyperlinkPolicy::decide("file://" + (_folder / "missing.pdf").string<char>());
        LOK_ASSERT(decision.action == HyperlinkPolicy::LinkAction::Refuse);
    }

    void testOtherSchemeIsRefused() {
        constexpr std::string_view testname = __func__;
        const HyperlinkPolicy::LinkDecision decision
            = HyperlinkPolicy::decide("ftp://ftp.example.org/a.txt");
        LOK_ASSERT(decision.action == HyperlinkPolicy::LinkAction::Refuse);
    }
};

CPPUNIT_TEST_SUITE_REGISTRATION(HyperlinkPolicyTests);

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
