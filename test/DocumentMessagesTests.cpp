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

#include <cppunit/extensions/HelperMacros.h>

#include <common/DocumentMessages.hpp>
#include <test/lokassert.hpp>

// The messages that the native code of CODA-Q and CODA-W looks for as it forwards them:
class DocumentMessagesTests : public CPPUNIT_NS::TestFixture
{
    CPPUNIT_TEST_SUITE(DocumentMessagesTests);
    CPPUNIT_TEST(testLoadRefusedWhileUnloading);
    CPPUNIT_TEST(testSaveAsFailure);
    CPPUNIT_TEST(testEngineSettingsAnswer);
    CPPUNIT_TEST_SUITE_END();

    void testLoadRefusedWhileUnloading();
    void testSaveAsFailure();
    void testEngineSettingsAnswer();
};

void DocumentMessagesTests::testLoadRefusedWhileUnloading()
{
    constexpr std::string_view testname = __func__;

    LOK_ASSERT(
        DocumentMessages::isLoadRefusedWhileUnloading("error: cmd=load kind=docunloading"));
    LOK_ASSERT(
        !DocumentMessages::isLoadRefusedWhileUnloading("error: cmd=load kind=faileddocloading"));
    LOK_ASSERT(!DocumentMessages::isLoadRefusedWhileUnloading(""));
}

void DocumentMessagesTests::testSaveAsFailure()
{
    constexpr std::string_view testname = __func__;

    LOK_ASSERT(DocumentMessages::isSaveAsFailure("error: cmd=saveas kind=syntax"));
    // The answer to a Save As that worked, and the failure of an export.
    LOK_ASSERT(!DocumentMessages::isSaveAsFailure("saveas: url=file:///tmp/a.odt filename=a.odt"));
    LOK_ASSERT(!DocumentMessages::isSaveAsFailure("error: cmd=exportas kind=savefailed"));
}

void DocumentMessagesTests::testEngineSettingsAnswer()
{
    constexpr std::string_view testname = __func__;

    LOK_ASSERT(DocumentMessages::isEngineSettingsAnswer(
        "commandvalues: {\"commandName\":\".uno:TranslationProviders\",\"commandValues\":[]}"));
    // The answer to another command, and a message of another kind that names the command.
    LOK_ASSERT(!DocumentMessages::isEngineSettingsAnswer(
        "commandvalues: {\"commandName\":\".uno:DocumentFormat\",\"commandValues\":{}}"));
    LOK_ASSERT(!DocumentMessages::isEngineSettingsAnswer(
        "statechanged: .uno:TranslationProviders=enabled"));
}

CPPUNIT_TEST_SUITE_REGISTRATION(DocumentMessagesTests);

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
