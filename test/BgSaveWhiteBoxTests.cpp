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

#include <kit/KitWebSocket.hpp>

#include <test/lokassert.hpp>

#include <cppunit/TestAssert.h>
#include <cppunit/extensions/HelperMacros.h>

#include <string>
#include <string_view>

/// Unit-tests for how the parent classifies jsdialog messages that arrive
/// from the background save child process.
class BgSaveWhiteBoxTests : public CPPUNIT_NS::TestFixture
{
    CPPUNIT_TEST_SUITE(BgSaveWhiteBoxTests);
    CPPUNIT_TEST(testQuickFindDoesNotFailSave);
    CPPUNIT_TEST(testToolbarNotificationsDoNotFailSave);
    CPPUNIT_TEST(testChangeToOpenDialogDoesNotFailSave);
    CPPUNIT_TEST(testInteractiveDialogFailsSave);
    CPPUNIT_TEST(testBitmapDialogOpensInChild);
    CPPUNIT_TEST(testOtherWindowMessagesInChild);
    CPPUNIT_TEST_SUITE_END();

    void testQuickFindDoesNotFailSave();
    void testToolbarNotificationsDoNotFailSave();
    void testChangeToOpenDialogDoesNotFailSave();
    void testInteractiveDialogFailsSave();
    void testBitmapDialogOpensInChild();
    void testOtherWindowMessagesInChild();
};

// A quickfind notification can arrive from the child while a background save
// is running. It is a search-panel update, not a prompt the user.
void BgSaveWhiteBoxTests::testQuickFindDoesNotFailSave()
{
    constexpr std::string_view testname = __func__;
    const std::string quickFind = "{ \"id\": 0, \"jsontype\": \"quickfind\"}";
    LOK_ASSERT_EQUAL(true,
                     BgSaveParentWebSocketHandler::isBenignBgSaveJSDialog(quickFind));
}

// The toolbar-shaped notifications and a closing dialog are leftover pre-fork
// messages, so they are dropped rather than failing the save.
void BgSaveWhiteBoxTests::testToolbarNotificationsDoNotFailSave()
{
    constexpr std::string_view testname = __func__;
    for (const auto& jsontype : { "notebookbar", "sidebar", "formulabar", "addressinputfield",
                                  "navigator", "popup", "menu" })
    {
        const std::string payload = std::string("{ \"jsontype\": \"") + jsontype + "\"}";
        LOK_ASSERT_EQUAL_MESSAGE(
            payload, true, BgSaveParentWebSocketHandler::isBenignBgSaveJSDialog(payload));
    }

    LOK_ASSERT_EQUAL(true, BgSaveParentWebSocketHandler::isBenignBgSaveJSDialog(
                               "{ \"jsontype\": \"dialog\", \"action\": \"close\"}"));
}

// A widget shown or updated in a dialog that was open before the fork, such as the Header and
// Footer dialog, is not a new prompt, so the save goes on.
void BgSaveWhiteBoxTests::testChangeToOpenDialogDoesNotFailSave()
{
    constexpr std::string_view testname = __func__;
    LOK_ASSERT_EQUAL(true, BgSaveParentWebSocketHandler::isBenignBgSaveJSDialog(
                               "{ \"jsontype\": \"dialog\", \"action\": \"action\", \"id\": 45, "
                               "\"data\": { \"control_id\": \"labelFT_H_DEFINED\", "
                               "\"action_type\": \"show\"}}"));
    LOK_ASSERT_EQUAL(true, BgSaveParentWebSocketHandler::isBenignBgSaveJSDialog(
                               "{ \"jsontype\": \"dialog\", \"action\": \"update\", \"id\": 45, "
                               "\"control\": { \"id\": \"comboLB_DEFINED\"}}"));
}

// A dialog that opens is a real interactive prompt during the save, so it must
// still fail the background save. A window the engine could not name may be one
// of those dialogs. Payloads with no type and unparseable payloads fail it too.
void BgSaveWhiteBoxTests::testInteractiveDialogFailsSave()
{
    constexpr std::string_view testname = __func__;
    LOK_ASSERT_EQUAL(false, BgSaveParentWebSocketHandler::isBenignBgSaveJSDialog(
                                "{ \"jsontype\": \"dialog\", \"action\": \"show\"}"));
    LOK_ASSERT_EQUAL(false, BgSaveParentWebSocketHandler::isBenignBgSaveJSDialog(
                                "{ \"jsontype\": \"dialog\"}"));
    LOK_ASSERT_EQUAL(false, BgSaveParentWebSocketHandler::isBenignBgSaveJSDialog(
                                "{ \"jsontype\": \"unknown\"}"));
    LOK_ASSERT_EQUAL(false, BgSaveParentWebSocketHandler::isBenignBgSaveJSDialog("{ \"id\": 0}"));
    LOK_ASSERT_EQUAL(false,
                     BgSaveParentWebSocketHandler::isBenignBgSaveJSDialog("not json"));
}

// A dialog drawn as a bitmap, such as one not built as a JSDialog, opens with a window message.
// It waits for an answer that the forked process cannot get, like a JSDialog that opens.
void BgSaveWhiteBoxTests::testBitmapDialogOpensInChild()
{
    constexpr std::string_view testname = __func__;
    LOK_ASSERT_EQUAL(true, BgSaveParentWebSocketHandler::isNewBgSaveWindowDialog(
                               "{ \"id\": \"4\", \"action\": \"created\", \"type\": "
                               "\"dialog\", \"size\": \"400, 300\", \"title\": \"Re-type\"}"));
}

// A window message that does not open a dialog, such as a repaint of a window or a popup in a
// dialog that was open before the fork, asks nothing.
void BgSaveWhiteBoxTests::testOtherWindowMessagesInChild()
{
    constexpr std::string_view testname = __func__;
    LOK_ASSERT_EQUAL(false, BgSaveParentWebSocketHandler::isNewBgSaveWindowDialog(
                                "{ \"id\": \"4\", \"action\": \"invalidate\", "
                                "\"rectangle\": \"0, 0, 400, 300\"}"));
    LOK_ASSERT_EQUAL(false, BgSaveParentWebSocketHandler::isNewBgSaveWindowDialog(
                                "{ \"id\": \"5\", \"action\": \"created\", \"type\": "
                                "\"child\", \"parentId\": \"4\"}"));
    LOK_ASSERT_EQUAL(false, BgSaveParentWebSocketHandler::isNewBgSaveWindowDialog(
                                "{ \"id\": \"4\", \"action\": \"close\"}"));
    LOK_ASSERT_EQUAL(false,
                     BgSaveParentWebSocketHandler::isNewBgSaveWindowDialog("not json"));
}

CPPUNIT_TEST_SUITE_REGISTRATION(BgSaveWhiteBoxTests);

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
