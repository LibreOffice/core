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

class tdf86272(UITestCase):

    def test_tdf86272_macro_security_reset(self):
        with self.ui_test.execute_dialog_through_command(
                ".uno:OptionsTreeDialog", close_button="cancel") as xDialog:
            # Select Security settings
            xGeneralEntry = xDialog.getChild("pages").getChild("0")
            xGeneralEntry.executeAction("EXPAND", tuple())
            xGeneralEntry.getChild("6").executeAction("SELECT", tuple())

            # Open Macro Security settings
            with self.ui_test.execute_blocking_action(
                    xDialog.getChild("macro").executeAction, args=("CLICK", tuple()),
                    close_button="cancel") as xMacroDialog:
                # Check initial state of the reset button
                xHigh = xMacroDialog.getChild("high")
                xReset = xMacroDialog.getChild("reset")

                # Without the fix in place, this test would have failed with
                # AssertionError: 'false' != 'true'
                # i.e. the reset button was always enabled and closed the dialog
                self.assertEqual("false", get_state_as_dict(xReset)["Enabled"])

                # Change the default macro security level from High to Medium
                xMacroDialog.getChild("med").executeAction("CLICK", tuple())
                self.assertEqual("false", get_state_as_dict(xHigh)["Checked"])
                self.assertEqual("true", get_state_as_dict(xReset)["Enabled"])

                # Reset restores the initial macro security level
                xReset.executeAction("CLICK", tuple())
                self.assertEqual("true", get_state_as_dict(xHigh)["Checked"])
                self.assertEqual("false", get_state_as_dict(xReset)["Enabled"])

# vim: set shiftwidth=4 softtabstop=4 expandtab:
