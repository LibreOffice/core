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

#include <string>
#include <string_view>

#include <cppunit/extensions/HelperMacros.h>

#include <common/EditorFrameMessages.hpp>
#include <test/lokassert.hpp>

// The messages that the editor frame of a remote document may send:
class EditorFrameMessagesTests: public CppUnit::TestFixture {
    CPPUNIT_TEST_SUITE(EditorFrameMessagesTests);
    CPPUNIT_TEST(testLinkUpdateRefused);
    CPPUNIT_TEST(testLinkUpdateCommandsRefused);
    CPPUNIT_TEST(testLinkedFileSourceRefused);
    CPPUNIT_TEST(testNewWindowRefused);
    CPPUNIT_TEST(testSigningRefused);
    CPPUNIT_TEST(testPasteOfFileNameRefused);
    CPPUNIT_TEST(testPasteOfAddressRefused);
    CPPUNIT_TEST(testPasteOfUnlistedFormatRefused);
    CPPUNIT_TEST(testPasteOfContentAllowed);
    CPPUNIT_TEST(testCommandWithKelvinSignRefused);
    CPPUNIT_TEST(testUnlistedMixedCaseCommandRefused);
    CPPUNIT_TEST(testVersionInfoRefused);
    CPPUNIT_TEST(testMessageWithNulByteRefused);
    CPPUNIT_TEST(testUnoFileArgumentRefused);
    CPPUNIT_TEST(testUnoFileArgumentWithEscapesRefused);
    CPPUNIT_TEST(testUnoFileQueryValueRefused);
    CPPUNIT_TEST(testUnoTextWithEscapesAllowed);
    CPPUNIT_TEST(testUnoPlainPathRefused);
    CPPUNIT_TEST(testUnoRelativePathRefused);
    CPPUNIT_TEST(testUnoHttpUrlArgumentRefused);
    CPPUNIT_TEST(testUnoFileArgumentInQueryRefused);
    CPPUNIT_TEST(testUnoLinkNameRefused);
    CPPUNIT_TEST(testUnoInsertDocNameRefused);
    CPPUNIT_TEST(testUnoTargetInDocumentAllowed);
    CPPUNIT_TEST(testUnoHyperlinkToPathRefused);
    CPPUNIT_TEST(testUnoTargetWithSecondUrlRefused);
    CPPUNIT_TEST(testUnoInsertGraphicWithoutFileAllowed);
    CPPUNIT_TEST(testCannotReadStoredFiles);
    CPPUNIT_TEST(testCannotClearStoredFiles);
    CPPUNIT_TEST(testCanSendEditorCommands);
    CPPUNIT_TEST(testCanCallTheAccountStore);
    CPPUNIT_TEST_SUITE_END();

    void testLinkUpdateRefused() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed("allowlinkupdate"));
    }

    void testLinkUpdateCommandsRefused() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed("uno .uno:UpdateAllLinks"));
        LOK_ASSERT(!EditorFrameMessages::isAllowed("uno .uno:updatealllinks"));
        LOK_ASSERT(!EditorFrameMessages::isAllowed("uno .uno:Update%41llLinks"));
        LOK_ASSERT(!EditorFrameMessages::isAllowed("uno .uno:UpdateTableLinks?Name:string=x"));
        LOK_ASSERT(!EditorFrameMessages::isAllowed("uno .uno:LinkDialog"));
        LOK_ASSERT(!EditorFrameMessages::isAllowed("uno .uno:EditLinks"));
        LOK_ASSERT(!EditorFrameMessages::isAllowed("uno .uno:ManageLinks"));
    }

    void testNewWindowRefused() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed("uno .uno:NewWindow"));
        LOK_ASSERT(!EditorFrameMessages::isAllowed("uno .uno:newwindow"));
        LOK_ASSERT(!EditorFrameMessages::isAllowed("uno .uno:New%57indow"));
    }

    void testLinkedFileSourceRefused() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed(
            "linkedfile source id=a.odt file=file%3A%2F%2F%2Ftmp%2Fa.odt"));
    }

    void testSigningRefused() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed("uno .uno:Signature"));
        LOK_ASSERT(!EditorFrameMessages::isAllowed("uno .uno:signature"));
        LOK_ASSERT(!EditorFrameMessages::isAllowed("uno .uno:%53ignature"));
        LOK_ASSERT(!EditorFrameMessages::isAllowed("uno .uno:Signature?x:string=y"));
        LOK_ASSERT(!EditorFrameMessages::isAllowed("uno .uno:Signature {}"));
        LOK_ASSERT(!EditorFrameMessages::isAllowed("uno .uno:MacroSignature"));
        LOK_ASSERT(!EditorFrameMessages::isAllowed("uno .uno:SignSignatureLine"));
        LOK_ASSERT(EditorFrameMessages::isAllowed("uno .uno:InsertSignatureLine"));
    }

    void testPasteOfFileNameRefused() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed(
            "paste mimetype=application/x-openoffice-file;windows_formatname=\"FileNameW\"\n"
            "/tmp/a.png"));
        LOK_ASSERT(!EditorFrameMessages::isAllowed(
            "paste mimetype=Application/X-OpenOffice-File;windows_formatname=\"FileNameW\"\n"
            "/tmp/a.png"));
        LOK_ASSERT(!EditorFrameMessages::isAllowed(
            "paste mimetype=application/x-openoffice-filelist;windows_formatname=\"FileList\"\n"
            "/tmp/a.png"));
        LOK_ASSERT(
            !EditorFrameMessages::isAllowed("paste mimetype=text/uri-list\nfile:///tmp/a.png"));
    }

    void testPasteOfAddressRefused() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed(
            "paste mimetype=text/uri-list\nhttps://example.com/a.png"));
        LOK_ASSERT(!EditorFrameMessages::isAllowed(
            "paste mimetype=application/x-openoffice-inet-image;"
            "windows_formatname=\"SO-INet-Image\"\nhttps://example.com/a.png"));
    }

    void testPasteOfUnlistedFormatRefused() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed("paste mimetype=text/rtf\n{\\rtf1 a}"));
        LOK_ASSERT(!EditorFrameMessages::isAllowed("paste mimetype=text/html-x\n<p>a</p>"));
        LOK_ASSERT(!EditorFrameMessages::isAllowed("paste\n<p>a</p>"));
    }

    void testPasteOfContentAllowed() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(EditorFrameMessages::isAllowed("paste mimetype=text/html\n<p>a</p>"));
        LOK_ASSERT(EditorFrameMessages::isAllowed("paste mimetype=text/plain;charset=utf-8\na"));
        LOK_ASSERT(
            EditorFrameMessages::isAllowed("paste mimetype=text/markdown;charset=utf-8\n*a*"));
        LOK_ASSERT(EditorFrameMessages::isAllowed("paste mimetype=image/png\niVBORw0KGgo="));
        LOK_ASSERT(EditorFrameMessages::isAllowed("paste mimetype=image/svg+xml\nPHN2Zz4="));
    }

    void testCommandWithKelvinSignRefused() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed("HYPERLIN\u212A file:///Applications/Calc.app"));
    }

    void testUnlistedMixedCaseCommandRefused() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed("crashReportDone dontask"));
    }

    void testVersionInfoRefused() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed("GETVERSIONINFO"));
        LOK_ASSERT(!EditorFrameMessages::isAllowedCall("GETVERSIONINFO"));
    }

    void testMessageWithNulByteRefused() {
        constexpr std::string_view testname = __func__;
        using namespace std::string_literals;
        LOK_ASSERT(!EditorFrameMessages::isAllowed("uno .uno:UpdateAllLinks\0x"s));
        LOK_ASSERT(!EditorFrameMessages::isAllowed("uno .uno:Bold\0"s));
    }

    void testUnoFileArgumentRefused() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed(
            R"(uno .uno:InsertDoc {"Name":{"type":"string","value":"file:///tmp/a.txt"}})"));
    }

    void testUnoFileArgumentWithEscapesRefused() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed(
            R"(uno .uno:InsertDoc {"Name":{"type":"string","value":"fil\u0065:///tmp/a.txt"}})"));
    }

    void testUnoFileQueryValueRefused() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed(
            "uno .uno:InsertDoc?Name:string=file%3A%2F%2F%2Ftmp%2Fa.odt"));
        LOK_ASSERT(!EditorFrameMessages::isAllowed(
            "uno .uno:InsertSection?RegionName:string=x&LinkName:string=fil%65%3A%2F%2F%2Fa.odt"));
    }

    void testUnoTextWithEscapesAllowed() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(EditorFrameMessages::isAllowed(
            R"(uno .uno:InsertText {"Text":{"type":"string","value":"caf\u00e9 \u0041\u0042"}})"));
    }

    void testUnoPlainPathRefused() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed(
            R"(uno .uno:InsertGraphic {"FileName":{"type":"string","value":"/home/user/a.png"}})"));
    }

    void testUnoRelativePathRefused() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed(
            R"(uno .uno:InsertGraphic {"FileName":{"type":"string","value":"../a.png"}})"));
    }

    void testUnoHttpUrlArgumentRefused() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed(
            R"(uno .uno:InsertGraphic )"
            R"({"FileName":{"type":"string","value":"http://10.0.0.1/a.png"}})"));
    }

    void testUnoFileArgumentInQueryRefused() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed(
            "uno .uno:InsertGraphic?FileName:string=%2Fhome%2Fuser%2Fa.png"));
    }

    void testUnoLinkNameRefused() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed(
            R"(uno .uno:InsertSection {"LinkName":{"type":"string","value":"a.odt"}})"));
    }

    void testUnoInsertDocNameRefused() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed(
            R"(uno .uno:InsertDoc {"Name":{"type":"string","value":"/home/user/a.odt"}})"));
    }

    void testUnoTargetInDocumentAllowed() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(EditorFrameMessages::isAllowed(
            R"(uno .uno:OpenHyperlink {"Name":{"type":"string","value":"URL"},)"
            R"("URL":{"type":"string","value":"#bookmark"}})"));
    }

    void testUnoHyperlinkToPathRefused() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed(
            R"(uno .uno:OpenHyperlink {"URL":{"type":"string","value":"/home/user/a.odt"}})"));
    }

    void testUnoTargetWithSecondUrlRefused() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed(
            R"(uno .uno:OpenHyperlink {"URL":{"type":"string","value":"#bookmark"},)"
            R"("URL":{"type":"string","value":"/home/user/a.odt"}})"));
    }

    void testUnoInsertGraphicWithoutFileAllowed() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(EditorFrameMessages::isAllowed("uno .uno:InsertGraphic"));
    }

    void testCannotReadStoredFiles() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed("GETACCOUNTCLOUDPROVIDERS"));
        LOK_ASSERT(!EditorFrameMessages::isAllowed("GETACCOUNTTEMPLATES"));
    }

    void testCannotClearStoredFiles() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(!EditorFrameMessages::isAllowed("CLEARACCOUNTPRESETS account=x"));
        LOK_ASSERT(!EditorFrameMessages::isAllowed("removecloudaccount account=x"));
    }

    void testCanSendEditorCommands() {
        constexpr std::string_view testname = __func__;
        // App commands from the list, a bridge call, and a command for the document session.
        LOK_ASSERT(EditorFrameMessages::isAllowed("HULLO"));
        LOK_ASSERT(EditorFrameMessages::isAllowed("switchToServerMode"));
        LOK_ASSERT(EditorFrameMessages::isAllowed("getBundledFile [\"device-desktop.css\"]"));
        LOK_ASSERT(EditorFrameMessages::isAllowed("uno .uno:Bold"));
        LOK_ASSERT(EditorFrameMessages::isAllowed("uno .uno:UpdateAll"));
        LOK_ASSERT(EditorFrameMessages::isAllowed("linkedfile list"));
    }

    void testCanCallTheAccountStore() {
        constexpr std::string_view testname = __func__;
        LOK_ASSERT(EditorFrameMessages::isAllowedCall("applyAccountPresetList"));
        LOK_ASSERT(EditorFrameMessages::isAllowedCall("storeAccountPresetPart"));
        LOK_ASSERT(EditorFrameMessages::isAllowedCall("finishAccountPresetFile"));
        LOK_ASSERT(!EditorFrameMessages::isAllowedCall("removeCloudAccount"));
    }
};

CPPUNIT_TEST_SUITE_REGISTRATION(EditorFrameMessagesTests);

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
