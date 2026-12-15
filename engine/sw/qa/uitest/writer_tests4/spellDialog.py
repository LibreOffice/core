# -*- tab-width: 4; indent-tabs-mode: nil; py-indent-offset: 4 -*-
#
# This file is part of the Collabora Office project.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#

import re
from uitest.framework import UITestCase
from uitest.uihelper.common import get_state_as_dict, get_url_for_data_file
from uitest.uihelper.common import type_text

from libreoffice.linguistic.linguservice import get_spellchecker
from libreoffice.uno.propertyvalue import mkPropertyValues
from com.sun.star.lang import Locale
from com.sun.star.linguistic2.DictionaryType import NEGATIVE

class SpellingAndGrammarDialog(UITestCase):

    def is_supported_locale(self, language, country):
        xSpellChecker = get_spellchecker(self.ui_test._xContext)
        locales = xSpellChecker.getLocales()
        for locale in locales:
            if language is not None:
                if locale.Language != language:
                    continue

            if country is not None:
                if locale.Country != country:
                    continue

            # we found the correct combination
            return True

    # Give an en_US word a fixed suggestion through a negative dictionary entry, for the duration of
    # the test (as Hunspell can run out of time before it finds any suggestions):
    def set_fixed_suggestion(self, word, suggestion):
        dictionaries = self.xContext.ServiceManager.createInstanceWithContext(
            'com.sun.star.linguistic2.DictionaryList', self.xContext)
        dictionary = dictionaries.createDictionary(
            'fixed suggestions', Locale('en', 'US', ''), NEGATIVE, '')
        dictionary.add(word, True, suggestion)
        dictionaries.addDictionary(dictionary)
        dictionary.setActive(True)
        self.addCleanup(dictionaries.removeDictionary, dictionary)

    TDF46852_INPUT = """\
dogg
dogg
catt dogg
frogg frogg
frogg catt dogg
dogg catt
frog, dogg, catt"""

    TDF46852_REGEX = """\
([a-z]+)
\\1
([a-z]+) \\1
([a-z]+) \\3
\\3 \\2 \\1
\\1 \\2
\\3, \\1, \\2"""

    def test_tdf46852(self):
        supported_locale = self.is_supported_locale("en", "US")
        if not supported_locale:
            self.skipTest("no dictionary support for en_US available")
        # This automates the steps described in the bug report tdf#46852

        # Step 1: Create a document with repetitious misspelled words
        with self.ui_test.create_doc_in_start_center("writer") as document:
            cursor = document.getCurrentController().getViewCursor()
            # Inserted text must be en_US, so make sure to set language in current location
            cursor.CharLocale = Locale("en", "US", "")
            input_text = self.TDF46852_INPUT.replace('\n', '\r') # \r = para break
            document.Text.insertString(cursor, input_text, False)

            # Step 2: Place cursor on 4th line after second "frogg"
            cursor.goUp(2, False)
            cursor.goLeft(1, False)

            # Step 3: Initiate spellchecking, and make sure "Check grammar" is
            # unchecked
            with self.ui_test.execute_modeless_dialog_through_command(".uno:SpellingAndGrammarDialog", close_button="") as xDialog:
                checkgrammar = xDialog.getChild('checkgrammar')
                if get_state_as_dict(checkgrammar)['Selected'] == 'true':
                    checkgrammar.executeAction('CLICK', ())
                self.assertEqual('false', get_state_as_dict(checkgrammar)['Selected'])

                # Step 4: Repetitively click on "Correct all" for each misspelling
                #         prompt until end of document is reached.
                changeall = xDialog.getChild('changeall')
                changeall.executeAction("CLICK", ())
                changeall.executeAction("CLICK", ())
                # The third time we click on changeall, the click action is going to
                # block while two message boxes are shown, so we need to do this third
                # click specially
                # Use empty close_button to open consecutive dialogs
                with self.ui_test.execute_blocking_action(
                        changeall.executeAction, args=('CLICK', ()), close_button="") as dialog:
                    # Step 5: Confirm to "Continue check at beginning of document"
                    xYesBtn = dialog.getChild("yes")

                    with self.ui_test.execute_blocking_action(
                            xYesBtn.executeAction, args=('CLICK', ())):
                        pass

            output_text = document.Text.getString().replace('\r\n', '\n')
            self.assertTrue(re.match(self.TDF46852_REGEX, output_text))

    def test_tdf136855(self):
        supported_locale = self.is_supported_locale("en", "US")
        if not supported_locale:
            self.skipTest("no dictionary support for en_US available")

        with self.ui_test.load_file(get_url_for_data_file("tdf136855.odt")) as writer_doc:

            with self.ui_test.execute_modeless_dialog_through_command(".uno:SpellingAndGrammarDialog", close_button="close") as xDialog:

                xChangeBtn = xDialog.getChild('change')
                for i in range(6):
                    # Without the fix in place, this test would have crashed here
                    xChangeBtn.executeAction("CLICK", ())

            output_text = writer_doc.Text.getString().replace('\n', '').replace('\r', '')
            self.assertTrue(output_text.startswith("xx xx xx xxxxxxxxxxix xxxxxxxxxxxxxxviii"))

    def test_undo_shorter_correction_then_ignore(self):
        supported_locale = self.is_supported_locale("en", "US")
        if not supported_locale:
            self.skipTest("no dictionary support for en_US available")

        self.set_fixed_suggestion('Thiss', 'This')

        with self.ui_test.create_doc_in_start_center("writer") as document:
            cursor = document.getCurrentController().getViewCursor()
            # Inserted text must be en_US, so make sure to set language in current location
            cursor.CharLocale = Locale("en", "US", "")
            document.Text.insertString(cursor, "Thiss verry here. Anothr one.", False)
            cursor.gotoStart(False)

            with self.ui_test.execute_modeless_dialog_through_command(".uno:SpellingAndGrammarDialog", close_button="close") as xDialog:
                checkgrammar = xDialog.getChild('checkgrammar')
                if get_state_as_dict(checkgrammar)['Selected'] == 'true':
                    checkgrammar.executeAction('CLICK', ())

                # Correct "Thiss" with a shorter suggestion, such as "This"
                suggestions = xDialog.getChild('suggestionslb')
                shorter = None
                for i in range(int(get_state_as_dict(suggestions)['Children'])):
                    entry = suggestions.getChild(str(i))
                    if len(get_state_as_dict(entry)['Text']) < len("Thiss"):
                        shorter = entry
                        break
                if shorter is None:
                    self.skipTest("no suggestion shorter than the misspelled word")
                shorter.executeAction("SELECT", ())
                xDialog.getChild('change').executeAction("CLICK", ())

                # Undo the correction, the first button over the sentence
                xDialog.getChild('toolbar').executeAction("CLICK", mkPropertyValues({"POS": "0"}))

                # Ignore "Thiss" and "verry", which finishes the first sentence
                ignore = xDialog.getChild('ignore')
                ignore.executeAction("CLICK", ())
                ignore.executeAction("CLICK", ())

            # Without the fix in place, this was "Thissss verry here."
            output_text = document.Text.getString()
            self.assertTrue(output_text.startswith("Thiss verry here."), output_text)

    def test_correct_after_undo(self):
        supported_locale = self.is_supported_locale("en", "US")
        if not supported_locale:
            self.skipTest("no dictionary support for en_US available")

        self.set_fixed_suggestion('Thiss', 'This')

        with self.ui_test.create_doc_in_start_center("writer") as document:
            cursor = document.getCurrentController().getViewCursor()
            # Inserted text must be en_US, so make sure to set language in current location
            cursor.CharLocale = Locale("en", "US", "")
            document.Text.insertString(cursor, "Thiss verry here. Anothr one.", False)
            cursor.gotoStart(False)

            with self.ui_test.execute_modeless_dialog_through_command(".uno:SpellingAndGrammarDialog", close_button="close") as xDialog:
                checkgrammar = xDialog.getChild('checkgrammar')
                if get_state_as_dict(checkgrammar)['Selected'] == 'true':
                    checkgrammar.executeAction('CLICK', ())

                # Correct "Thiss", then undo the correction
                change = xDialog.getChild('change')
                change.executeAction("CLICK", ())
                xDialog.getChild('toolbar').executeAction("CLICK", mkPropertyValues({"POS": "0"}))

                # The suggestions for "Thiss" are offered again, with one selected
                suggestions = xDialog.getChild('suggestionslb')
                state = get_state_as_dict(suggestions)
                # Without the fix in place, the list was disabled with nothing selected
                self.assertEqual('true', state['Enabled'])
                self.assertEqual('1', state['SelectionCount'])
                replacement = state['SelectEntryText']

                # Correct applies the selected suggestion, and ignoring "verry" finishes the
                # first sentence
                change.executeAction("CLICK", ())
                xDialog.getChild('ignore').executeAction("CLICK", ())

            # Without the fix in place, this was "Thiss verry here."
            output_text = document.Text.getString()
            self.assertTrue(output_text.startswith(replacement + " verry here."), output_text)

    def test_tdf66043(self):
        supported_locale = self.is_supported_locale("en", "US")
        if not supported_locale:
            self.skipTest("no dictionary support for en_US available")
        with self.ui_test.load_file(get_url_for_data_file("tdf66043.fodt")) as writer_doc:
            # Step 1: Initiate spellchecking, and make sure "Check grammar" is
            # unchecked
            with self.ui_test.execute_modeless_dialog_through_command(".uno:SpellingAndGrammarDialog", close_button="close") as xDialog:
                checkgrammar = xDialog.getChild('checkgrammar')
                if get_state_as_dict(checkgrammar)['Selected'] == 'true':
                    checkgrammar.executeAction('CLICK', ())
                self.assertEqual('false', get_state_as_dict(checkgrammar)['Selected'])

                # Step 2: Click on "Correct all" for each misspelling
                #         prompt until end of document is reached.
                changeall = xDialog.getChild('changeall')
                changeall.executeAction("CLICK", ())

            output_text = writer_doc.Text.getString().replace('\r\n', '\n')
            # This was "gooodgood baaad eeend" ("goood" is a deletion,
            # "good" is an insertion by fixing the first misspelling),
            # but now "goood" is not a misspelling because it is accepted
            # correctly without the redline containing a deleted "o"
            self.assertEqual(output_text, 'goood baaadbaaed eeend')

    def test_tdf65535(self):
        supported_locale = self.is_supported_locale("en", "US")
        if not supported_locale:
            self.skipTest("no dictionary support for en_US available")

        with self.ui_test.load_file(get_url_for_data_file("tdf65535.fodt")) as document:
            cursor = document.getCurrentController().getViewCursor()
            # Inserted text must be en_US, so make sure to set language in current location
            cursor.CharLocale = Locale("en", "US", "")

            xMainWindow = self.xUITest.getTopFocusWindow()
            xEdit = xMainWindow.getChild("writer_edit")

            # type a bad word after the word with comment
            cursor.goRight(5, False)
            type_text(xEdit, " baad")
            cursor.goLeft(10, False)

            # fix the first word using the spelling dialog
            with self.ui_test.execute_modeless_dialog_through_command(".uno:SpellingAndGrammarDialog", close_button="close") as xDialog:
                checkgrammar = xDialog.getChild('checkgrammar')
                if get_state_as_dict(checkgrammar)['Selected'] == 'true':
                    checkgrammar.executeAction('CLICK', ())
                self.assertEqual('false', get_state_as_dict(checkgrammar)['Selected'])

                change = xDialog.getChild('change')
                change.executeAction("CLICK", ())

            # FIXME: disabled for the sake of testing on lo-upsan build
            # output_text = document.Text.getString()
            # self.assertEqual(fixed_word, output_text)

            # check the original comment
            has_comment = False
            textfields = document.getTextFields()
            for textfield in textfields:
                if textfield.supportsService("com.sun.star.text.TextField.Annotation"):
                    has_comment = True

            # This was False (lost comment)
            self.assertEqual(True, has_comment)


# vim: set shiftwidth=4 softtabstop=4 expandtab:
