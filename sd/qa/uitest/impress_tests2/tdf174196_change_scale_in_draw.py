# -*- tab-width: 4; indent-tabs-mode: nil; py-indent-offset: 4 -*-
#
# This file is part of the LibreOffice project.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#

from uitest.framework import UITestCase
from uitest.uihelper.common import get_state_as_dict
from libreoffice.uno.propertyvalue import mkPropertyValues
from uitest.uihelper.common import select_by_text

defaultValue = "1:1"

class tdf174196_change_scale_in_draw(UITestCase):

    def change_scale(self, oldValue, newValue):
        with self.ui_test.execute_dialog_through_command(".uno:OptionsTreeDialog") as xDialog:

            xPages = xDialog.getChild("pages")
            xDrawEntry = xPages.getChild('3')
            xDrawEntry.executeAction("EXPAND", tuple())
            xGeneralEntry = xDrawEntry.getChild('0')
            xGeneralEntry.executeAction("SELECT", tuple())

            xScale = xDialog.getChild("scaleBox")
            self.assertEqual(oldValue, get_state_as_dict(xScale)['Text'])

            if newValue == defaultValue:
                # Use select_by_text, otherwise, when typing 1:1 it's autocompleted to 1:100
                select_by_text(xScale, newValue)
            else:
                xScale.executeAction("TYPE", mkPropertyValues({"KEYCODE":"CTRL+A"}))
                xScale.executeAction("TYPE", mkPropertyValues({"KEYCODE":"BACKSPACE"}))
                xScale.executeAction("TYPE", mkPropertyValues({"TEXT": newValue}))

            self.assertEqual(newValue, get_state_as_dict(xScale)['Text'])

    def test_tdf174196(self):
        with self.ui_test.create_doc_in_start_center("draw"):
            newValue = "1:185"
            try:
                # Without the fix in place, this test would have failed with
                # AssertionError: '1:185' != '1081081:200000000'
                self.change_scale(defaultValue, newValue);
            finally:
                self.change_scale(newValue, defaultValue)


# vim: set shiftwidth=4 softtabstop=4 expandtab:
