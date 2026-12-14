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

#include <net/HttpRequest.hpp>
#include <test/WopiSaveTest.hpp>

#include <Poco/Net/HTTPRequest.h>

#include <string>

/// What the user does while the Kit still writes the first save.
enum class DuringSave
{
    EditAndSave, ///< Types 'b' and saves.
    SaveTwice, ///< Saves twice with no edit.
    EditAndSwitchToViewing, ///< Types 'b' and switches to viewing mode, which saves first.
    EditSaveAndOtherViewTypes, ///< Types 'b' and saves, then the second view types 'c'.
    MoveAndSwitchToViewing, ///< Moves the cursor and switches to viewing mode, which saves first.
    /// The second view types 'b' and saves, then the first view types 'c' and saves.
    TwoViewsEditAndSave,
    OtherViewSaves, ///< The second view saves with no edit.
};

/// A save made while the previous save still runs reaches storage when it has an edit, and is
/// not sent to the Kit when it has none. The first save child holds until the newer save ends it,
/// and two save children never run at the same time.
class UnitWOPISaveDuringSave : public WopiSaveTest
{
    const DuringSave _duringSave;

    /// A second view in edit mode is in the document.
    const bool _secondView;

    std::atomic<bool> _secondViewLoading;

    /// The results of saves that a newer save replaced in the Kit.
    std::atomic<int> _replacedResults;

    /// The .uno:Save results that the clients got.
    std::atomic<int> _clientSaveResults;

    std::atomic<bool> _uploaded;

    std::atomic<bool> _passed;

    /// The number of saves that a newer save replaces.
    int expectedReplacedResults() const
    {
        switch (_duringSave)
        {
            case DuringSave::SaveTwice:
            case DuringSave::OtherViewSaves:
                return 0;
            case DuringSave::TwoViewsEditAndSave:
                return 2;
            default:
                return 1;
        }
    }

    /// Each view that asked for a save gets one result.
    int expectedClientSaveResults() const
    {
        return _duringSave == DuringSave::TwoViewsEditAndSave ||
                       _duringSave == DuringSave::OtherViewSaves
                   ? 2
                   : 1;
    }

    /// The test passes when the upload has come and every view has its save result.
    void passWhenDone()
    {
        if (!_uploaded || _clientSaveResults < expectedClientSaveResults() ||
            _passed.exchange(true))
            return;

        LOK_ASSERT_EQUAL_MESSAGE("Each view that asked for a save gets one result",
                                 expectedClientSaveResults(), _clientSaveResults.load());
        releaseSaves();
        passTest("The upload has every edit saved");
    }

public:
    UnitWOPISaveDuringSave(const std::string& name, DuringSave duringSave, bool secondView)
        : WopiSaveTest(name)
        , _duringSave(duringSave)
        , _secondView(secondView)
        , _secondViewLoading(false)
        , _replacedResults(0)
        , _clientSaveResults(0)
        , _uploaded(false)
        , _passed(false)
    {
    }

    std::unique_ptr<http::Response>
    assertPutFileRequest(const Poco::Net::HTTPRequest& /*request*/) override
    {
        LOK_ASSERT_STATE(_phase, Phase::WaitUploads);

        const int uploads = ++_uploads;
        TST_LOG("PutFile " << uploads << ": [" << getUploadedDocument() << ']');
        LOK_ASSERT_EQUAL_MESSAGE("One upload for all the saves", 1, uploads);
        LOK_ASSERT_EQUAL_MESSAGE("A save with an edit after it replaces the running save",
                                 expectedReplacedResults(), _replacedResults.load());
        LOK_ASSERT_MESSAGE("Two save children never run at the same time",
                           !haveSaveChildrenOverlapped());
        if (_duringSave == DuringSave::SaveTwice || _duringSave == DuringSave::OtherViewSaves)
        {
            LOK_ASSERT_MESSAGE("The upload has the edit",
                               getUploadedDocument().find('a') != std::string::npos);
            LOK_ASSERT_EQUAL_MESSAGE("Core saves only once, as the later saves have no edit", 1,
                                     _saveResults.load());
        }
        else if (_duringSave == DuringSave::MoveAndSwitchToViewing)
        {
            LOK_ASSERT_MESSAGE("The upload has the edit of the replaced save",
                               getUploadedDocument().find('a') != std::string::npos);
            LOK_ASSERT_EQUAL_MESSAGE("Core saves the edit again, before the upload", 2,
                                     _saveResults.load());
        }
        else if (_duringSave == DuringSave::EditSaveAndOtherViewTypes)
        {
            // The second view typed after the second save reached the Kit, so its edit waits for
            // the next save.
            const std::string document = getUploadedDocument();
            LOK_ASSERT_MESSAGE("The upload has both edits of the first view",
                               document.find('a') != std::string::npos &&
                                   document.find('b') != std::string::npos);
            LOK_ASSERT_EQUAL_MESSAGE("Each save has one result, one of them replaced", 2,
                                     _saveResults.load());
        }
        else if (_duringSave == DuringSave::TwoViewsEditAndSave)
        {
            const std::string document = getUploadedDocument();
            LOK_ASSERT_MESSAGE("The upload has the edits of both views",
                               document.find('a') != std::string::npos &&
                                   document.find('b') != std::string::npos &&
                                   document.find('c') != std::string::npos);
            LOK_ASSERT_EQUAL_MESSAGE("Each save has one result, two of them replaced", 3,
                                     _saveResults.load());
        }
        else
        {
            LOK_ASSERT_MESSAGE("The upload has both edits",
                               getUploadedDocument().find("ab") != std::string::npos);
            LOK_ASSERT_EQUAL_MESSAGE("Each save has one result, one of them replaced", 2,
                                     _saveResults.load());
        }

        _uploaded = true;
        passWhenDone();
        return nullptr;
    }

    bool onFilterSendWebSocketMessage(const std::string_view message, const WSOpCode code,
                                      const bool flush, int& unitReturn) override
    {
        WopiSaveTest::onFilterSendWebSocketMessage(message, code, flush, unitReturn);

        if (!isFinished() && message.starts_with("unocommandresult:") &&
            message.find("\".uno:Save\"") != std::string_view::npos)
        {
            TST_LOG("Save result to a client " << ++_clientSaveResults << ": [" << message
                                               << ']');
            passWhenDone();
        }

        return false;
    }

    bool filterSessionInput(Session* session, const char* buffer, std::size_t length,
                            std::unique_ptr<std::vector<char>>& replace) override
    {
        WopiSaveTest::filterSessionInput(session, buffer, length, replace);

        // The last request has reached the server while the Kit still holds the first save.
        const std::string_view message(buffer, length);
        bool lastRequest = false;
        switch (_duringSave)
        {
            case DuringSave::EditAndSave:
            case DuringSave::EditAndSwitchToViewing:
            case DuringSave::MoveAndSwitchToViewing:
                // The Kit holds the later save until the last save replaces the running one.
                break;
            case DuringSave::TwoViewsEditAndSave:
                // The edit of the second view comes after the first save request.
                if (message.starts_with("save ") && _saveRequests == 1)
                {
                    typeCharacter('b', 1);
                    WSD_CMD_BY_CONNECTION_INDEX(
                        1, "save dontTerminateEdit=0 dontSaveIfUnmodified=0");
                }
                break;
            case DuringSave::SaveTwice:
                lastRequest = message.starts_with("save ") && _saveRequests == 3;
                break;
            case DuringSave::OtherViewSaves:
                lastRequest = message.starts_with("save ") && _saveRequests == 2;
                break;
            case DuringSave::EditSaveAndOtherViewTypes:
                // The second save goes to the Kit now, so the input of the second view reaches
                // the Kit after it.
                if (message.starts_with("save ") && _saveRequests == 2)
                {
                    typeCharacter('c', 1);
                    WSD_CMD_BY_CONNECTION_INDEX(1, "getchildid");
                }
                break;
        }

        if (lastRequest)
            releaseSaves();

        return false;
    }

    bool onFilterLOKitMessage(const std::shared_ptr<Message>& message) override
    {
        WopiSaveTest::onFilterLOKitMessage(message);

        // A save that a newer save replaces leaves saving in the background on. The save at
        // unload after the test runs in the foreground.
        if (!isFinished() && message->firstTokenMatches("unocommandresult:") &&
            message->contains("\".uno:Save\""))
        {
            LOK_ASSERT_MESSAGE("The save runs in the background",
                               message->contains("\"background\""));

            if (message->contains("\"replaced\""))
            {
                const int replacedResults = ++_replacedResults;
                TST_LOG("Replaced save result " << replacedResults);

                // The edit of the first view comes after the save of the second view.
                if (_duringSave == DuringSave::TwoViewsEditAndSave && replacedResults == 1)
                {
                    typeCharacter('c');
                    WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");
                }

                if (_duringSave != DuringSave::EditSaveAndOtherViewTypes &&
                    replacedResults == expectedReplacedResults())
                    releaseLaterSaves();
            }
        }

        // The Kit has handled the input of the second view while the second save still runs.
        if (_duringSave == DuringSave::EditSaveAndOtherViewTypes &&
            message->firstTokenMatches("getchildid:"))
        {
            TST_LOG("The Kit answered the second view during the save: ["
                    << message->firstLine() << ']');
            releaseLaterSaves();
        }

        return false;
    }

    bool onViewLoaded(const std::string& message) override
    {
        TST_LOG("onViewLoaded: [" << message << ']');
        if (_secondViewLoading.exchange(false))
            typeFirstEdit();

        return true;
    }

protected:
    void onLoaded() override
    {
        if (!_secondView)
        {
            typeFirstEdit();
            return;
        }

        _secondViewLoading = true;
        addWebSocket();
        WSD_CMD_BY_CONNECTION_INDEX(1, "load url=" + getWopiSrc());
    }

    void onFirstEdit() override
    {
        // The Kit holds the first save until the last request has reached the server.
        holdSaves();

        WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");
        switch (_duringSave)
        {
            case DuringSave::EditAndSave:
            case DuringSave::EditSaveAndOtherViewTypes:
                typeCharacter('b');
                WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");
                break;
            case DuringSave::SaveTwice:
                WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");
                WSD_CMD("save dontTerminateEdit=0 dontSaveIfUnmodified=0");
                break;
            case DuringSave::EditAndSwitchToViewing:
                typeCharacter('b');
                WSD_CMD("setviewreadonly value=true");
                break;
            case DuringSave::MoveAndSwitchToViewing:
                // The server takes a key as an edit, but the cursor move leaves the document as
                // Core saved it. The save of the switch writes only a modified document.
                WSD_CMD("key type=input char=0 key=1026");
                WSD_CMD("key type=up char=0 key=1026");
                WSD_CMD("setviewreadonly value=true");
                break;
            case DuringSave::OtherViewSaves:
                WSD_CMD_BY_CONNECTION_INDEX(1, "save dontTerminateEdit=0 dontSaveIfUnmodified=0");
                break;
            case DuringSave::TwoViewsEditAndSave:
                // The next edits and saves follow the progress of the saves.
                break;
        }
    }
};

UnitBase** unit_create_wsd_multi(void)
{
    return new UnitBase* [9]
    {
        new UnitWOPISaveDuringSave("UnitWOPISaveDuringSave", DuringSave::EditAndSave,
                                   /*secondView=*/false),
            new UnitWOPISaveDuringSave("UnitWOPISaveTwiceDuringSave", DuringSave::SaveTwice,
                                       /*secondView=*/false),
            new UnitWOPISaveDuringSave("UnitWOPISaveDuringSwitchToViewing",
                                       DuringSave::EditAndSwitchToViewing, /*secondView=*/true),
            new UnitWOPISaveDuringSave("UnitWOPISaveDuringSwitchToViewingAlone",
                                       DuringSave::EditAndSwitchToViewing, /*secondView=*/false),
            new UnitWOPISaveDuringSave("UnitWOPIInputDuringSecondSave",
                                       DuringSave::EditSaveAndOtherViewTypes, /*secondView=*/true),
            new UnitWOPISaveDuringSave("UnitWOPIMoveDuringSaveThenSwitchToViewing",
                                       DuringSave::MoveAndSwitchToViewing, /*secondView=*/true),
            new UnitWOPISaveDuringSave("UnitWOPITwoViewsSaveDuringSave",
                                       DuringSave::TwoViewsEditAndSave, /*secondView=*/true),
            new UnitWOPISaveDuringSave("UnitWOPIOtherViewSavesDuringSave",
                                       DuringSave::OtherViewSaves, /*secondView=*/true),
            nullptr
    };
}

UnitBase* unit_create_kit(void) { return new UnitKitHoldSave(); }

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
