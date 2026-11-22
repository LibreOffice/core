# -*- tab-width: 4; indent-tabs-mode: nil; py-indent-offset: 4 -*-
#
# This file is part of the LibreOffice project.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#

from uitest.framework import UITestCase
from libreoffice.uno.propertyvalue import mkPropertyValues
from uitest.uihelper.common import get_state_as_dict, get_url_for_data_file

class tdf174585(UITestCase):

    def test_tdf174585(self):
        with self.ui_test.load_file(get_url_for_data_file('tdf174585.odt')):
            xWriterDoc = self.xUITest.getTopFocusWindow()
            xWriterEdit = xWriterDoc.getChild("writer_edit")

            self.xUITest.executeCommand(".uno:Sidebar")
            xWriterEdit.executeAction("SIDEBAR", mkPropertyValues({"PANEL": "SwNavigatorPanel"}))

            # Given a document with 218 TOX base indexes:

            # Test the number of base TOXs
            xNavigatorPanel = self.ui_test.wait_until_child_is_available('NavigatorPanel')
            xContentTree = xNavigatorPanel.getChild("contenttree")
            xIndexes = xContentTree.getChild('9')
            # Previous to the patch expanding the Indexes resulted in a crash
            xIndexes.executeAction("EXPAND", tuple())
            self.assertEqual(get_state_as_dict(xIndexes)["Children"], "218")

            # Test the number of TOX marks listed for some TOXs
            # Previous to the patch the number of marks listed for each TOX would be 121
            xIndexesTox1 = xIndexes.getChild('0')
            xIndexesTox1.executeAction("EXPAND", tuple())
            self.assertEqual(get_state_as_dict(xIndexesTox1)["Children"], "1")
            self.assertEqual('Consonantia1', get_state_as_dict(xIndexesTox1.getChild('0'))['Text'])

            xIndexesTox75 = xIndexes.getChild('74')
            xIndexesTox75.executeAction("EXPAND", tuple())
            self.assertEqual(get_state_as_dict(xIndexesTox75)["Children"], "3")
            self.assertEqual('Consonantia41', get_state_as_dict(xIndexesTox75.getChild('0'))['Text'])
            self.assertEqual('Consonantia42', get_state_as_dict(xIndexesTox75.getChild('1'))['Text'])
            self.assertEqual('Consonantia43', get_state_as_dict(xIndexesTox75.getChild('2'))['Text'])

            xIndexesTox100 = xIndexes.getChild('99')
            xIndexesTox100.executeAction("EXPAND", tuple())
            self.assertEqual(get_state_as_dict(xIndexesTox100)["Children"], "0")

            xIndexesTox125 = xIndexes.getChild('124')
            xIndexesTox125.executeAction("EXPAND", tuple())
            self.assertEqual(get_state_as_dict(xIndexesTox125)["Children"], "2")
            self.assertEqual('Consonantia70', get_state_as_dict(xIndexesTox125.getChild('0'))['Text'])
            self.assertEqual('Consonantia71', get_state_as_dict(xIndexesTox125.getChild('1'))['Text'])

            xIndexesTox150 = xIndexes.getChild('149')
            xIndexesTox150.executeAction("EXPAND", tuple())
            self.assertEqual(get_state_as_dict(xIndexesTox150)["Children"], "1")
            self.assertEqual('Consonantia85', get_state_as_dict(xIndexesTox150.getChild('0'))['Text'])

            # Test Navigator tracking of TOX marks
            xWriterEdit.executeAction("SELECT", mkPropertyValues({"START_POS": "36", "END_POS": "36"}))
            self.ui_test.wait_until_property_is_updated(xContentTree, "SelectEntryText", "Consonantia1")
            self.assertEqual(get_state_as_dict(xContentTree)["SelectEntryText"], "Consonantia1")

            self.xUITest.executeCommand(".uno:GoToNextPara")
            self.xUITest.executeCommand(".uno:GoToNextPara")

            xWriterEdit.executeAction("SELECT", mkPropertyValues({"START_POS": "89", "END_POS": "89"}))
            self.ui_test.wait_until_property_is_updated(xContentTree, "SelectEntryText", "Consonantia2")
            self.assertEqual(get_state_as_dict(xContentTree)["SelectEntryText"], "Consonantia2")

            self.xUITest.executeCommand(".uno:GoToNextPara")
            self.xUITest.executeCommand(".uno:GoToNextPara")

            xWriterEdit.executeAction("SELECT", mkPropertyValues({"START_POS": "231", "END_POS": "231"}))
            self.ui_test.wait_until_property_is_updated(xContentTree, "SelectEntryText", "Consonantia3")
            self.assertEqual(get_state_as_dict(xContentTree)["SelectEntryText"], "Consonantia3")

            self.xUITest.executeCommand(".uno:GotoEndOfDoc")
            self.xUITest.executeCommand(".uno:GoToPrevPara")
            self.xUITest.executeCommand(".uno:GoToPrevPara")
            self.xUITest.executeCommand(".uno:GoToPrevPara")

            xWriterEdit.executeAction("SELECT", mkPropertyValues({"START_POS": "235", "END_POS": "235"}))
            self.ui_test.wait_until_property_is_updated(xContentTree, "SelectEntryText", "Consonantia121")
            self.assertEqual(get_state_as_dict(xContentTree)["SelectEntryText"], "Consonantia121")

            self.xUITest.executeCommand('.uno:Sidebar')

# vim: set shiftwidth=4 softtabstop=4 expandtab:
