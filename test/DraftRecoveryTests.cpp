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

#include <test/lokassert.hpp>

#include <common/DraftRecovery.hpp>
#include <common/FileUtil.hpp>

#include <Poco/Path.h>
#include <Poco/URI.h>

#include <cppunit/extensions/HelperMacros.h>

#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include <sys/stat.h>

// What opens again at the start of CODA-Q and CODA-W, after a run that left recovered documents and
// drafts behind:
class DraftRecoveryTests : public CPPUNIT_NS::TestFixture
{
    CPPUNIT_TEST_SUITE(DraftRecoveryTests);

    CPPUNIT_TEST(testRecoveredDraftOpensWithTheDrafts);
    CPPUNIT_TEST(testDraftThatIsNotPickedIsDiscarded);
    CPPUNIT_TEST(testNothingOpensWhenTheDialogIsClosed);
    CPPUNIT_TEST(testNoDraftsWhenTheyAreNotWanted);

    CPPUNIT_TEST_SUITE_END();

    void testRecoveredDraftOpensWithTheDrafts();
    void testDraftThatIsNotPickedIsDiscarded();
    void testNothingOpensWhenTheDialogIsClosed();
    void testNoDraftsWhenTheyAreNotWanted();

    std::string _root;
    // A draft with a recovered copy, a draft without one, and a file of the user with a recovered
    // copy.
    std::string _recoveredDraft;
    std::string _otherDraft;
    std::string _userFile;
    std::vector<RecoveredDocuments::Document> _recovered;

public:
    void setUp() override
    {
        constexpr std::string_view testname = __func__;
        _root = FileUtil::createRandomTmpDir();
        LOK_ASSERT(drafts::initialize(_root));
        // The profile has no recovery list. The call sets the place of the reopening mark.
        LOK_ASSERT(RecoveredDocuments::takeOver(_root + "/profile", std::string(), std::string(),
                                                _root)
                       .empty());
        RecoveredDocuments::endReopening();

        _recoveredDraft = drafts::directory() + "/Recovered.odt";
        _otherDraft = drafts::directory() + "/Other.odt";
        _userFile = _root + "/Letter.odt";
        LOK_ASSERT_EQUAL(0, ::mkdir((_root + "/backup").c_str(), 0700));
        for (const std::string& path :
             { _recoveredDraft, _otherDraft, _userFile, _root + "/backup/Recovered.odt",
               _root + "/backup/Letter.odt" })
            std::ofstream(path, std::ios::trunc | std::ios::binary) << 'x';

        _recovered = { { fileUri(_recoveredDraft), _root + "/backup/Recovered.odt", "Recovered" },
                       { fileUri(_userFile), _root + "/backup/Letter.odt", "Letter" } };
    }

    void tearDown() override
    {
        if (!_root.empty())
            FileUtil::removeFile(_root, /*recursive=*/true);
    }

private:
    static std::string fileUri(const std::string& path)
    {
        return Poco::URI(Poco::Path(path)).toString();
    }

    static bool exists(const std::string& path) { return FileUtil::Stat(path).exists(); }
};

void DraftRecoveryTests::testRecoveredDraftOpensWithTheDrafts()
{
    constexpr std::string_view testname = __func__;

    // The last run ended normally as far as the reopening goes, so the user is not asked.
    bool asked = false;
    const std::optional<drafts::Reopened> reopened = drafts::reopenAtStart(
        _recovered,
        [&asked](const std::vector<RecoveredDocuments::Document>& documents)
            -> std::optional<std::vector<RecoveredDocuments::Document>>
        {
            asked = true;
            return documents;
        },
        /*openDrafts=*/true);

    LOK_ASSERT(!asked);
    LOK_ASSERT(reopened.has_value());
    LOK_ASSERT_EQUAL(static_cast<std::size_t>(1), reopened->recovered.size());
    LOK_ASSERT_EQUAL(_userFile, RecoveredDocuments::loadPath(reopened->recovered[0]));
    const std::vector<std::string> bothDrafts = { _otherDraft, _recoveredDraft };
    LOK_ASSERT(reopened->draftPaths == bothDrafts);
}

void DraftRecoveryTests::testDraftThatIsNotPickedIsDiscarded()
{
    constexpr std::string_view testname = __func__;

    // An earlier reopening did not finish, so the user picks, here only the file of the user.
    RecoveredDocuments::beginReopening();
    const std::optional<drafts::Reopened> reopened = drafts::reopenAtStart(
        _recovered,
        [](const std::vector<RecoveredDocuments::Document>& documents)
            -> std::optional<std::vector<RecoveredDocuments::Document>>
        { return std::vector<RecoveredDocuments::Document>{ documents[1] }; },
        /*openDrafts=*/true);

    LOK_ASSERT(reopened.has_value());
    LOK_ASSERT_EQUAL(static_cast<std::size_t>(1), reopened->recovered.size());
    LOK_ASSERT_EQUAL(_userFile, RecoveredDocuments::loadPath(reopened->recovered[0]));
    const std::vector<std::string> otherDraftOnly = { _otherDraft };
    LOK_ASSERT(reopened->draftPaths == otherDraftOnly);
    LOK_ASSERT(!exists(_recoveredDraft));
    LOK_ASSERT(!exists(_root + "/backup/Recovered.odt"));
    LOK_ASSERT(exists(_otherDraft));
    LOK_ASSERT(exists(_userFile));
}

void DraftRecoveryTests::testNothingOpensWhenTheDialogIsClosed()
{
    constexpr std::string_view testname = __func__;

    RecoveredDocuments::beginReopening();
    const std::optional<drafts::Reopened> reopened = drafts::reopenAtStart(
        _recovered,
        [](const std::vector<RecoveredDocuments::Document>&)
            -> std::optional<std::vector<RecoveredDocuments::Document>> { return std::nullopt; },
        /*openDrafts=*/true);

    LOK_ASSERT(!reopened.has_value());
    LOK_ASSERT(exists(_recoveredDraft));
    LOK_ASSERT(exists(_root + "/backup/Recovered.odt"));
}

void DraftRecoveryTests::testNoDraftsWhenTheyAreNotWanted()
{
    constexpr std::string_view testname = __func__;

    const std::optional<drafts::Reopened> reopened =
        drafts::reopenAtStart(_recovered, RecoveredDocuments::PickFunction(), /*openDrafts=*/false);

    LOK_ASSERT(reopened.has_value());
    LOK_ASSERT_EQUAL(static_cast<std::size_t>(1), reopened->recovered.size());
    LOK_ASSERT(reopened->draftPaths.empty());
    LOK_ASSERT(exists(_recoveredDraft));
}

CPPUNIT_TEST_SUITE_REGISTRATION(DraftRecoveryTests);

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
