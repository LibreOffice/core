# -*- tab-width: 4; indent-tabs-mode: nil; py-indent-offset: 4 -*-
#
# This file is part of the LibreOffice project.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#

from uitest.framework import UITestCase
from uitest.uihelper.common import get_url_for_data_file

class tdf148154(UITestCase):

    def test_tdf148154_reorder_conditional_formats(self):
        with self.ui_test.load_file(get_url_for_data_file("tdf105544.ods")) as document:
            xCondFormats = document.Sheets[0].ConditionalFormats
            self.assertEqual("Sheet1.A3:B100", xCondFormats.ConditionalFormats[0].Range.RangeAddressesAsString)
            self.assertEqual("Sheet1.C3:BA100", xCondFormats.ConditionalFormats[1].Range.RangeAddressesAsString)

            with self.ui_test.execute_dialog_through_command(".uno:ConditionalFormatManagerDialog", close_button="ok") as xCondFormatMgr:
                # Move the first (selected) conditional format one position down
                xCondFormatMgr.getChild("down").executeAction("CLICK", tuple())

            # Without the fix in place, the order of the conditional formats would not have changed
            self.assertEqual("Sheet1.C3:BA100", xCondFormats.ConditionalFormats[0].Range.RangeAddressesAsString)
            self.assertEqual("Sheet1.A3:B100", xCondFormats.ConditionalFormats[1].Range.RangeAddressesAsString)

# vim: set shiftwidth=4 softtabstop=4 expandtab:
