# -*- tab-width: 4; indent-tabs-mode: nil; py-indent-offset: 4 -*-
#
# This file is part of the LibreOffice project.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#
import re

from uitest.framework import UITestCase
from uitest.uihelper.common import get_state_as_dict, get_url_for_data_file
from uitest.uihelper.common import select_by_text
from uitest.uihelper.calc import enter_text_to_cell
from libreoffice.calc.document import get_cell_by_position, is_row_hidden
from libreoffice.uno.propertyvalue import mkPropertyValues

#Bug 113979 - Paste unformatted text does not ignore empty cells

class standardFilter(UITestCase):
    def test_standard_filter(self):
        with self.ui_test.load_file(get_url_for_data_file("standardFilter.ods")):
            xCalcDoc = self.xUITest.getTopFocusWindow()
            gridwin = xCalcDoc.getChild("grid_window")
            gridwin.executeAction("SELECT", mkPropertyValues({"RANGE": "A1:C8"}))

            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter") as xDialog:
                xfield1 = xDialog.getChild("field1")
                xval1 = xDialog.getChild("val1")

                select_by_text(xfield1, "a")
                xval1.executeAction("TYPE", mkPropertyValues({"TEXT":"1"}))
                xDialog.getChild("addcondition").executeAction("CLICK", tuple())
                xconnect2 = xDialog.getChild("connect2")
                xfield2 = xDialog.getChild("field2")
                xval2 = xDialog.getChild("val2")
                select_by_text(xconnect2, "OR")
                select_by_text(xfield2, "b")
                xval2.executeAction("TYPE", mkPropertyValues({"TEXT":"3"}))
            #3x down - should be on row 9
            gridwin.executeAction("SELECT", mkPropertyValues({"CELL": "A1"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DOWN"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DOWN"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DOWN"}))
            gridWinState = get_state_as_dict(gridwin)
            self.assertEqual(gridWinState["CurrentRow"], "8")
            #reopen filter and verify
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "UP"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "UP"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "UP"}))
            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter") as xDialog:
                xfield1 = xDialog.getChild("field1")
                xval1 = xDialog.getChild("val1")
                xconnect2 = xDialog.getChild("connect2")
                xfield2 = xDialog.getChild("field2")
                xval2 = xDialog.getChild("val2")

                self.assertEqual(get_state_as_dict(xfield1)["SelectEntryText"], "a")
                self.assertEqual(get_state_as_dict(xfield2)["SelectEntryText"], "b")
                self.assertEqual(get_state_as_dict(xconnect2)["SelectEntryText"], "OR")
                self.assertEqual(get_state_as_dict(xval1)["Text"], "1")
                self.assertEqual(get_state_as_dict(xval2)["Text"], "3")

    def test_standard_filter_copy_result(self):
        with self.ui_test.load_file(get_url_for_data_file("standardFilter.ods")) as calc_doc:
            xCalcDoc = self.xUITest.getTopFocusWindow()
            gridwin = xCalcDoc.getChild("grid_window")
            gridwin.executeAction("SELECT", mkPropertyValues({"RANGE": "A1:C8"}))

            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter") as xDialog:
                xfield1 = xDialog.getChild("field1")
                xval1 = xDialog.getChild("val1")
                xcopyresult = xDialog.getChild("copyresult")
                xedcopyarea = xDialog.getChild("edcopyarea")
                select_by_text(xfield1, "a")
                xval1.executeAction("TYPE", mkPropertyValues({"TEXT":"1"}))
                xDialog.getChild("addcondition").executeAction("CLICK", tuple())
                xconnect2 = xDialog.getChild("connect2")
                xfield2 = xDialog.getChild("field2")
                xval2 = xDialog.getChild("val2")
                select_by_text(xconnect2, "OR")
                select_by_text(xfield2, "b")
                xval2.executeAction("TYPE", mkPropertyValues({"TEXT":"3"}))
                xcopyresult.executeAction("CLICK", tuple())
                xedcopyarea.executeAction("TYPE", mkPropertyValues({"TEXT":"F1"}))
            #verify
            self.assertEqual(get_cell_by_position(calc_doc, 0, 5, 0).getString(), "a")
            self.assertEqual(get_cell_by_position(calc_doc, 0, 6, 0).getString(), "b")
            self.assertEqual(get_cell_by_position(calc_doc, 0, 7, 0).getString(), "c")
            self.assertEqual(get_cell_by_position(calc_doc, 0, 5, 1).getValue(), 1)
            self.assertEqual(get_cell_by_position(calc_doc, 0, 6, 1).getValue(), 2)
            self.assertEqual(get_cell_by_position(calc_doc, 0, 7, 1).getValue(), 3)
            self.assertEqual(get_cell_by_position(calc_doc, 0, 5, 2).getValue(), 2)
            self.assertEqual(get_cell_by_position(calc_doc, 0, 6, 2).getValue(), 3)
            self.assertEqual(get_cell_by_position(calc_doc, 0, 7, 2).getValue(), 4)

    def test_standard_filter_copy_result_next_sheet(self):
        with self.ui_test.load_file(get_url_for_data_file("standardFilter.ods")) as calc_doc:
            xCalcDoc = self.xUITest.getTopFocusWindow()
            gridwin = xCalcDoc.getChild("grid_window")
            gridwin.executeAction("SELECT", mkPropertyValues({"RANGE": "A1:C8"}))

            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter") as xDialog:
                xfield1 = xDialog.getChild("field1")
                xval1 = xDialog.getChild("val1")
                xcopyresult = xDialog.getChild("copyresult")
                xedcopyarea = xDialog.getChild("edcopyarea")
                select_by_text(xfield1, "a")
                xval1.executeAction("TYPE", mkPropertyValues({"TEXT":"1"}))
                xDialog.getChild("addcondition").executeAction("CLICK", tuple())
                xconnect2 = xDialog.getChild("connect2")
                xfield2 = xDialog.getChild("field2")
                xval2 = xDialog.getChild("val2")
                select_by_text(xconnect2, "OR")
                select_by_text(xfield2, "b")
                xval2.executeAction("TYPE", mkPropertyValues({"TEXT":"3"}))
                xcopyresult.executeAction("CLICK", tuple())
                xedcopyarea.executeAction("TYPE", mkPropertyValues({"TEXT":"$Sheet2.$F$1"}))
            #verify
            self.assertEqual(get_cell_by_position(calc_doc, 1, 5, 0).getString(), "a")
            self.assertEqual(get_cell_by_position(calc_doc, 1, 6, 0).getString(), "b")
            self.assertEqual(get_cell_by_position(calc_doc, 1, 7, 0).getString(), "c")
            self.assertEqual(get_cell_by_position(calc_doc, 1, 5, 1).getValue(), 1)
            self.assertEqual(get_cell_by_position(calc_doc, 1, 6, 1).getValue(), 2)
            self.assertEqual(get_cell_by_position(calc_doc, 1, 7, 1).getValue(), 3)
            self.assertEqual(get_cell_by_position(calc_doc, 1, 5, 2).getValue(), 2)
            self.assertEqual(get_cell_by_position(calc_doc, 1, 6, 2).getValue(), 3)
            self.assertEqual(get_cell_by_position(calc_doc, 1, 7, 2).getValue(), 4)

    def test_standard_filter_case_sensitive(self):
        with self.ui_test.create_doc_in_start_center("calc"):
            xCalcDoc = self.xUITest.getTopFocusWindow()
            gridwin = xCalcDoc.getChild("grid_window")

            enter_text_to_cell(gridwin, "A1", "first")
            enter_text_to_cell(gridwin, "B1", "second")
            enter_text_to_cell(gridwin, "A2", "a1")
            enter_text_to_cell(gridwin, "A3", "A1")
            enter_text_to_cell(gridwin, "A4", "A1")
            enter_text_to_cell(gridwin, "B2", "4")
            enter_text_to_cell(gridwin, "B3", "5")
            enter_text_to_cell(gridwin, "B4", "6")
            gridwin.executeAction("SELECT", mkPropertyValues({"RANGE": "A1:B4"}))
            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter") as xDialog:
                xfield1 = xDialog.getChild("field1")
                xval1 = xDialog.getChild("val1")
                xcase = xDialog.getChild("case")

                select_by_text(xfield1, "first")
                xval1.executeAction("TYPE", mkPropertyValues({"TEXT":"a1"}))
                xcase.executeAction("CLICK", tuple())
            #2x down - should be on row 5
            gridwin.executeAction("SELECT", mkPropertyValues({"CELL": "A1"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DOWN"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DOWN"}))
            gridWinState = get_state_as_dict(gridwin)
            self.assertEqual(gridWinState["CurrentRow"], "4")
            #reopen filter and verify
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "UP"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "UP"}))
            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter") as xDialog:
                xfield1 = xDialog.getChild("field1")
                xval1 = xDialog.getChild("val1")
                xcase = xDialog.getChild("case")

                self.assertEqual(get_state_as_dict(xfield1)["SelectEntryText"], "first")
                self.assertEqual(get_state_as_dict(xval1)["Text"], "a1")
                self.assertEqual(get_state_as_dict(xcase)["Selected"], "true")

    def test_standard_filter_regular_expression(self):
        with self.ui_test.create_doc_in_start_center("calc"):
            xCalcDoc = self.xUITest.getTopFocusWindow()
            gridwin = xCalcDoc.getChild("grid_window")

            enter_text_to_cell(gridwin, "A1", "first")
            enter_text_to_cell(gridwin, "B1", "second")
            enter_text_to_cell(gridwin, "A2", "aa")
            enter_text_to_cell(gridwin, "A3", "aaa")
            enter_text_to_cell(gridwin, "A4", "abbb")
            enter_text_to_cell(gridwin, "A5", "accc")
            enter_text_to_cell(gridwin, "A6", "a*")
            enter_text_to_cell(gridwin, "B2", "1")
            enter_text_to_cell(gridwin, "B3", "2")
            enter_text_to_cell(gridwin, "B4", "3")
            enter_text_to_cell(gridwin, "B5", "4")
            enter_text_to_cell(gridwin, "B6", "5")
            gridwin.executeAction("SELECT", mkPropertyValues({"RANGE": "A1:B6"}))
            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter") as xDialog:
                xfield1 = xDialog.getChild("field1")
                xval1 = xDialog.getChild("val1")
                xregexp = xDialog.getChild("regexp")

                select_by_text(xfield1, "first")
                xval1.executeAction("TYPE", mkPropertyValues({"TEXT":"a*"}))
                xregexp.executeAction("CLICK", tuple())
            #3x down - should be on row 7
            gridwin.executeAction("SELECT", mkPropertyValues({"CELL": "A1"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DOWN"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DOWN"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DOWN"}))
            gridWinState = get_state_as_dict(gridwin)
            self.assertEqual(gridWinState["CurrentRow"], "6")
            #reopen filter and verify
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "UP"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "UP"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "UP"}))
            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter") as xDialog:
                xfield1 = xDialog.getChild("field1")
                xval1 = xDialog.getChild("val1")
                xregexp = xDialog.getChild("regexp")

                self.assertEqual(get_state_as_dict(xfield1)["SelectEntryText"], "first")
                self.assertEqual(get_state_as_dict(xval1)["Text"], "a*")
                self.assertEqual(get_state_as_dict(xregexp)["Selected"], "true")

    def test_standard_filter_condition_contains(self):
        with self.ui_test.create_doc_in_start_center("calc"):
            xCalcDoc = self.xUITest.getTopFocusWindow()
            gridwin = xCalcDoc.getChild("grid_window")

            enter_text_to_cell(gridwin, "A1", "first")
            enter_text_to_cell(gridwin, "B1", "second")
            enter_text_to_cell(gridwin, "A2", "aa")
            enter_text_to_cell(gridwin, "A3", "aaa")
            enter_text_to_cell(gridwin, "A4", "abbb")
            enter_text_to_cell(gridwin, "A5", "accc")
            enter_text_to_cell(gridwin, "A6", "a*")
            enter_text_to_cell(gridwin, "B2", "1")
            enter_text_to_cell(gridwin, "B3", "2")
            enter_text_to_cell(gridwin, "B4", "3")
            enter_text_to_cell(gridwin, "B5", "4")
            enter_text_to_cell(gridwin, "B6", "5")
            gridwin.executeAction("SELECT", mkPropertyValues({"RANGE": "A1:B6"}))
            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter") as xDialog:
                xfield1 = xDialog.getChild("field1")
                xval1 = xDialog.getChild("val1")
                xregexp = xDialog.getChild("regexp")

                select_by_text(xfield1, "first")
                xval1.executeAction("TYPE", mkPropertyValues({"TEXT":"a*"}))
                xregexp.executeAction("CLICK", tuple())
            #3x down - should be on row 7
            gridwin.executeAction("SELECT", mkPropertyValues({"CELL": "A1"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DOWN"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DOWN"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DOWN"}))
            gridWinState = get_state_as_dict(gridwin)
            self.assertEqual(gridWinState["CurrentRow"], "6")
            #reopen filter and verify
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "UP"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "UP"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "UP"}))
            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter") as xDialog:
                xfield1 = xDialog.getChild("field1")
                xval1 = xDialog.getChild("val1")
                xregexp = xDialog.getChild("regexp")

                self.assertEqual(get_state_as_dict(xfield1)["SelectEntryText"], "first")
                self.assertEqual(get_state_as_dict(xval1)["Text"], "a*")
                self.assertEqual(get_state_as_dict(xregexp)["Selected"], "true")

        #from testcasespecification OOo
    def test_standard_filter_condition_contains2(self):
        with self.ui_test.create_doc_in_start_center("calc"):
            xCalcDoc = self.xUITest.getTopFocusWindow()
            gridwin = xCalcDoc.getChild("grid_window")

            enter_text_to_cell(gridwin, "A1", "A")
            enter_text_to_cell(gridwin, "B1", "B")
            enter_text_to_cell(gridwin, "C1", "C")
            enter_text_to_cell(gridwin, "D1", "D")
            enter_text_to_cell(gridwin, "A2", "economics")
            enter_text_to_cell(gridwin, "B2", "34")
            enter_text_to_cell(gridwin, "C2", "67")
            enter_text_to_cell(gridwin, "D2", "122")
            enter_text_to_cell(gridwin, "A3", "socioeconomic")
            enter_text_to_cell(gridwin, "B3", "45")
            enter_text_to_cell(gridwin, "C3", "77")
            enter_text_to_cell(gridwin, "D3", "333")
            enter_text_to_cell(gridwin, "A4", "sociology")
            enter_text_to_cell(gridwin, "B4", "78")
            enter_text_to_cell(gridwin, "C4", "89")
            enter_text_to_cell(gridwin, "D4", "56")
            enter_text_to_cell(gridwin, "A5", "humanities")
            enter_text_to_cell(gridwin, "B5", "45")
            enter_text_to_cell(gridwin, "C5", "67")
            enter_text_to_cell(gridwin, "D5", "89")
            #Select
            gridwin.executeAction("SELECT", mkPropertyValues({"RANGE": "A1:D5"}))
            #Choose DATA-FILTER-STANDARDFILTER
            #Choose field name "A"/ Choose condition "Contains"/Enter value "cio"/Press OK button
            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter") as xDialog:
                xfield1 = xDialog.getChild("field1")
                xval1 = xDialog.getChild("val1")
                xcond1 = xDialog.getChild("cond1")

                select_by_text(xfield1, "A")
                select_by_text(xcond1, "Contains")
                xval1.executeAction("TYPE", mkPropertyValues({"TEXT":"cio"}))

            #Verify that row 1,3, 4 are visible (2 and 5 are hidden)
            gridwin.executeAction("SELECT", mkPropertyValues({"CELL": "A1"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DOWN"}))
            gridWinState = get_state_as_dict(gridwin)
            self.assertEqual(gridWinState["CurrentRow"], "2")
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DOWN"}))
            gridWinState = get_state_as_dict(gridwin)
            self.assertEqual(gridWinState["CurrentRow"], "3")
            #reopen filter and verify
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "UP"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "UP"}))
            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter", close_button="cancel") as xDialog:
                xfield1 = xDialog.getChild("field1")
                xval1 = xDialog.getChild("val1")
                xcond1 = xDialog.getChild("cond1")
                self.assertEqual(get_state_as_dict(xfield1)["SelectEntryText"], "A")
                self.assertEqual(get_state_as_dict(xval1)["Text"], "cio")
                self.assertEqual(get_state_as_dict(xcond1)["SelectEntryText"], "Contains")

    def test_standard_filter_condition_does_not_contains(self):
        with self.ui_test.create_doc_in_start_center("calc"):
            xCalcDoc = self.xUITest.getTopFocusWindow()
            gridwin = xCalcDoc.getChild("grid_window")

            enter_text_to_cell(gridwin, "A1", "A")
            enter_text_to_cell(gridwin, "B1", "B")
            enter_text_to_cell(gridwin, "C1", "C")
            enter_text_to_cell(gridwin, "D1", "D")
            enter_text_to_cell(gridwin, "A2", "economics")
            enter_text_to_cell(gridwin, "B2", "34")
            enter_text_to_cell(gridwin, "C2", "67")
            enter_text_to_cell(gridwin, "D2", "122")
            enter_text_to_cell(gridwin, "A3", "socioeconomic")
            enter_text_to_cell(gridwin, "B3", "45")
            enter_text_to_cell(gridwin, "C3", "77")
            enter_text_to_cell(gridwin, "D3", "333")
            enter_text_to_cell(gridwin, "A4", "sociology")
            enter_text_to_cell(gridwin, "B4", "78")
            enter_text_to_cell(gridwin, "C4", "89")
            enter_text_to_cell(gridwin, "D4", "56")
            enter_text_to_cell(gridwin, "A5", "humanities")
            enter_text_to_cell(gridwin, "B5", "45")
            enter_text_to_cell(gridwin, "C5", "67")
            enter_text_to_cell(gridwin, "D5", "89")
            #Select
            gridwin.executeAction("SELECT", mkPropertyValues({"RANGE": "A1:D5"}))
            #Choose DATA-FILTER-STANDARDFILTER
            #Choose field name "A"/ Choose condition "Does not contain"/Enter value "cio"/Press OK button
            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter") as xDialog:
                xfield1 = xDialog.getChild("field1")
                xval1 = xDialog.getChild("val1")
                xcond1 = xDialog.getChild("cond1")

                select_by_text(xfield1, "A")
                select_by_text(xcond1, "Does not contain")
                xval1.executeAction("TYPE", mkPropertyValues({"TEXT":"cio"}))

            #Verify that row 1,2, 5 are visible (3 and 4 are hidden)
            gridwin.executeAction("SELECT", mkPropertyValues({"CELL": "A1"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DOWN"}))
            gridWinState = get_state_as_dict(gridwin)
            self.assertEqual(gridWinState["CurrentRow"], "1")
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DOWN"}))
            gridWinState = get_state_as_dict(gridwin)
            self.assertEqual(gridWinState["CurrentRow"], "4")
            #reopen filter and verify
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "UP"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "UP"}))
            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter", close_button="cancel") as xDialog:
                xfield1 = xDialog.getChild("field1")
                xval1 = xDialog.getChild("val1")
                xcond1 = xDialog.getChild("cond1")
                self.assertEqual(get_state_as_dict(xfield1)["SelectEntryText"], "A")
                self.assertEqual(get_state_as_dict(xval1)["Text"], "cio")
                self.assertEqual(get_state_as_dict(xcond1)["SelectEntryText"], "Does not contain")


    def test_standard_filter_condition_Begins_with(self):
        with self.ui_test.create_doc_in_start_center("calc"):
            xCalcDoc = self.xUITest.getTopFocusWindow()
            gridwin = xCalcDoc.getChild("grid_window")

            enter_text_to_cell(gridwin, "A1", "A")
            enter_text_to_cell(gridwin, "B1", "B")
            enter_text_to_cell(gridwin, "C1", "C")
            enter_text_to_cell(gridwin, "D1", "D")
            enter_text_to_cell(gridwin, "A2", "economics")
            enter_text_to_cell(gridwin, "B2", "34")
            enter_text_to_cell(gridwin, "C2", "67")
            enter_text_to_cell(gridwin, "D2", "122")
            enter_text_to_cell(gridwin, "A3", "socioeconomic")
            enter_text_to_cell(gridwin, "B3", "45")
            enter_text_to_cell(gridwin, "C3", "77")
            enter_text_to_cell(gridwin, "D3", "333")
            enter_text_to_cell(gridwin, "A4", "sociology")
            enter_text_to_cell(gridwin, "B4", "78")
            enter_text_to_cell(gridwin, "C4", "89")
            enter_text_to_cell(gridwin, "D4", "56")
            enter_text_to_cell(gridwin, "A5", "humanities")
            enter_text_to_cell(gridwin, "B5", "45")
            enter_text_to_cell(gridwin, "C5", "67")
            enter_text_to_cell(gridwin, "D5", "89")
            #Select
            gridwin.executeAction("SELECT", mkPropertyValues({"RANGE": "A1:D5"}))
            #Choose DATA-FILTER-STANDARDFILTER
            #Choose field name "A"/ Choose condition "Begins with"/Enter value "si"/Press OK button
            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter") as xDialog:
                xfield1 = xDialog.getChild("field1")
                xval1 = xDialog.getChild("val1")
                xcond1 = xDialog.getChild("cond1")

                select_by_text(xfield1, "A")
                select_by_text(xcond1, "Begins with")
                xval1.executeAction("TYPE", mkPropertyValues({"TEXT":"so"}))

            #Verify that row 1,3, 4 are visible (2 and 5 are hidden)
            gridwin.executeAction("SELECT", mkPropertyValues({"CELL": "A1"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DOWN"}))
            gridWinState = get_state_as_dict(gridwin)
            self.assertEqual(gridWinState["CurrentRow"], "2")
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DOWN"}))
            gridWinState = get_state_as_dict(gridwin)
            self.assertEqual(gridWinState["CurrentRow"], "3")
            #reopen filter and verify
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "UP"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "UP"}))
            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter", close_button="cancel") as xDialog:
                xfield1 = xDialog.getChild("field1")
                xval1 = xDialog.getChild("val1")
                xcond1 = xDialog.getChild("cond1")
                self.assertEqual(get_state_as_dict(xfield1)["SelectEntryText"], "A")
                self.assertEqual(get_state_as_dict(xval1)["Text"], "so")
                self.assertEqual(get_state_as_dict(xcond1)["SelectEntryText"], "Begins with")


    def test_standard_filter_condition_Does_not_begin_with(self):
        with self.ui_test.create_doc_in_start_center("calc"):
            xCalcDoc = self.xUITest.getTopFocusWindow()
            gridwin = xCalcDoc.getChild("grid_window")

            enter_text_to_cell(gridwin, "A1", "A")
            enter_text_to_cell(gridwin, "B1", "B")
            enter_text_to_cell(gridwin, "C1", "C")
            enter_text_to_cell(gridwin, "D1", "D")
            enter_text_to_cell(gridwin, "A2", "economics")
            enter_text_to_cell(gridwin, "B2", "34")
            enter_text_to_cell(gridwin, "C2", "67")
            enter_text_to_cell(gridwin, "D2", "122")
            enter_text_to_cell(gridwin, "A3", "socioeconomic")
            enter_text_to_cell(gridwin, "B3", "45")
            enter_text_to_cell(gridwin, "C3", "77")
            enter_text_to_cell(gridwin, "D3", "333")
            enter_text_to_cell(gridwin, "A4", "sociology")
            enter_text_to_cell(gridwin, "B4", "78")
            enter_text_to_cell(gridwin, "C4", "89")
            enter_text_to_cell(gridwin, "D4", "56")
            enter_text_to_cell(gridwin, "A5", "humanities")
            enter_text_to_cell(gridwin, "B5", "45")
            enter_text_to_cell(gridwin, "C5", "67")
            enter_text_to_cell(gridwin, "D5", "89")
            #Select
            gridwin.executeAction("SELECT", mkPropertyValues({"RANGE": "A1:D5"}))
            #Choose DATA-FILTER-STANDARDFILTER
            #Choose field name "A"/ Choose condition "Does not contain"/Enter value "cio"/Press OK button
            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter") as xDialog:
                xfield1 = xDialog.getChild("field1")
                xval1 = xDialog.getChild("val1")
                xcond1 = xDialog.getChild("cond1")

                select_by_text(xfield1, "A")
                select_by_text(xcond1, "Does not begin with")
                xval1.executeAction("TYPE", mkPropertyValues({"TEXT":"so"}))

            #Verify that row 1,2, 5 are visible (3 and 4 are hidden)
            gridwin.executeAction("SELECT", mkPropertyValues({"CELL": "A1"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DOWN"}))
            gridWinState = get_state_as_dict(gridwin)
            self.assertEqual(gridWinState["CurrentRow"], "1")
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DOWN"}))
            gridWinState = get_state_as_dict(gridwin)
            self.assertEqual(gridWinState["CurrentRow"], "4")
            #reopen filter and verify
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "UP"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "UP"}))
            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter", close_button="cancel") as xDialog:
                xfield1 = xDialog.getChild("field1")
                xval1 = xDialog.getChild("val1")
                xcond1 = xDialog.getChild("cond1")
                self.assertEqual(get_state_as_dict(xfield1)["SelectEntryText"], "A")
                self.assertEqual(get_state_as_dict(xval1)["Text"], "so")
                self.assertEqual(get_state_as_dict(xcond1)["SelectEntryText"], "Does not begin with")


    def test_standard_filter_condition_Ends_with(self):
        with self.ui_test.create_doc_in_start_center("calc"):
            xCalcDoc = self.xUITest.getTopFocusWindow()
            gridwin = xCalcDoc.getChild("grid_window")

            enter_text_to_cell(gridwin, "A1", "A")
            enter_text_to_cell(gridwin, "B1", "B")
            enter_text_to_cell(gridwin, "C1", "C")
            enter_text_to_cell(gridwin, "D1", "D")
            enter_text_to_cell(gridwin, "A2", "economics")
            enter_text_to_cell(gridwin, "B2", "34")
            enter_text_to_cell(gridwin, "C2", "67")
            enter_text_to_cell(gridwin, "D2", "122")
            enter_text_to_cell(gridwin, "A3", "socioeconomic")
            enter_text_to_cell(gridwin, "B3", "45")
            enter_text_to_cell(gridwin, "C3", "77")
            enter_text_to_cell(gridwin, "D3", "333")
            enter_text_to_cell(gridwin, "A4", "sociology")
            enter_text_to_cell(gridwin, "B4", "78")
            enter_text_to_cell(gridwin, "C4", "89")
            enter_text_to_cell(gridwin, "D4", "56")
            enter_text_to_cell(gridwin, "A5", "humanities")
            enter_text_to_cell(gridwin, "B5", "45")
            enter_text_to_cell(gridwin, "C5", "67")
            enter_text_to_cell(gridwin, "D5", "89")
            #Select
            gridwin.executeAction("SELECT", mkPropertyValues({"RANGE": "A1:D5"}))
            #Choose DATA-FILTER-STANDARDFILTER
            #Choose field name "A"/ Choose condition "Does not contain"/Enter value "cio"/Press OK button
            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter") as xDialog:
                xfield1 = xDialog.getChild("field1")
                xval1 = xDialog.getChild("val1")
                xcond1 = xDialog.getChild("cond1")

                select_by_text(xfield1, "A")
                select_by_text(xcond1, "Ends with")
                xval1.executeAction("TYPE", mkPropertyValues({"TEXT":"s"}))

            #Verify that row 1,2, 5 are visible (3 and 4 are hidden)
            gridwin.executeAction("SELECT", mkPropertyValues({"CELL": "A1"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DOWN"}))
            gridWinState = get_state_as_dict(gridwin)
            self.assertEqual(gridWinState["CurrentRow"], "1")
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DOWN"}))
            gridWinState = get_state_as_dict(gridwin)
            self.assertEqual(gridWinState["CurrentRow"], "4")
            #reopen filter and verify
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "UP"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "UP"}))
            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter", close_button="cancel") as xDialog:
                xfield1 = xDialog.getChild("field1")
                xval1 = xDialog.getChild("val1")
                xcond1 = xDialog.getChild("cond1")
                self.assertEqual(get_state_as_dict(xfield1)["SelectEntryText"], "A")
                self.assertEqual(get_state_as_dict(xval1)["Text"], "s")
                self.assertEqual(get_state_as_dict(xcond1)["SelectEntryText"], "Ends with")


    def test_standard_filter_condition_Does_not_end_with(self):
        with self.ui_test.create_doc_in_start_center("calc"):
            xCalcDoc = self.xUITest.getTopFocusWindow()
            gridwin = xCalcDoc.getChild("grid_window")

            enter_text_to_cell(gridwin, "A1", "A")
            enter_text_to_cell(gridwin, "B1", "B")
            enter_text_to_cell(gridwin, "C1", "C")
            enter_text_to_cell(gridwin, "D1", "D")
            enter_text_to_cell(gridwin, "A2", "economics")
            enter_text_to_cell(gridwin, "B2", "34")
            enter_text_to_cell(gridwin, "C2", "67")
            enter_text_to_cell(gridwin, "D2", "122")
            enter_text_to_cell(gridwin, "A3", "socioeconomic")
            enter_text_to_cell(gridwin, "B3", "45")
            enter_text_to_cell(gridwin, "C3", "77")
            enter_text_to_cell(gridwin, "D3", "333")
            enter_text_to_cell(gridwin, "A4", "sociology")
            enter_text_to_cell(gridwin, "B4", "78")
            enter_text_to_cell(gridwin, "C4", "89")
            enter_text_to_cell(gridwin, "D4", "56")
            enter_text_to_cell(gridwin, "A5", "humanities")
            enter_text_to_cell(gridwin, "B5", "45")
            enter_text_to_cell(gridwin, "C5", "67")
            enter_text_to_cell(gridwin, "D5", "89")
            #Select
            gridwin.executeAction("SELECT", mkPropertyValues({"RANGE": "A1:D5"}))
            #Choose DATA-FILTER-STANDARDFILTER
            #Choose field name "A"/ Choose condition "Begins with"/Enter value "si"/Press OK button
            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter") as xDialog:
                xfield1 = xDialog.getChild("field1")
                xval1 = xDialog.getChild("val1")
                xcond1 = xDialog.getChild("cond1")

                select_by_text(xfield1, "A")
                select_by_text(xcond1, "Does not end with")
                xval1.executeAction("TYPE", mkPropertyValues({"TEXT":"s"}))

            #Verify that row 1,3, 4 are visible (2 and 5 are hidden)
            gridwin.executeAction("SELECT", mkPropertyValues({"CELL": "A1"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DOWN"}))
            gridWinState = get_state_as_dict(gridwin)
            self.assertEqual(gridWinState["CurrentRow"], "2")
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DOWN"}))
            gridWinState = get_state_as_dict(gridwin)
            self.assertEqual(gridWinState["CurrentRow"], "3")
            #reopen filter and verify
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "UP"}))
            gridwin.executeAction("TYPE", mkPropertyValues({"KEYCODE": "UP"}))
            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter", close_button="cancel") as xDialog:
                xfield1 = xDialog.getChild("field1")
                xval1 = xDialog.getChild("val1")
                xcond1 = xDialog.getChild("cond1")
                self.assertEqual(get_state_as_dict(xfield1)["SelectEntryText"], "A")
                self.assertEqual(get_state_as_dict(xval1)["Text"], "s")
                self.assertEqual(get_state_as_dict(xcond1)["SelectEntryText"], "Does not end with")

    def _fill_numbers(self, gridwin, nCount):
        # A header "n" in A1 and the numbers 1 to nCount below it.
        enter_text_to_cell(gridwin, "A1", "n")
        for i in range(1, nCount + 1):
            enter_text_to_cell(gridwin, "A" + str(i + 1), str(i))
        gridwin.executeAction("SELECT", mkPropertyValues({"RANGE": "A1:A" + str(nCount + 1)}))

    def _add_or_condition(self, xDialog, nRow, sValue):
        xDialog.getChild("addcondition").executeAction("CLICK", tuple())
        select_by_text(xDialog.getChild("connect" + str(nRow)), "OR")
        select_by_text(xDialog.getChild("field" + str(nRow)), "n")
        xDialog.getChild("val" + str(nRow)).executeAction("TYPE", mkPropertyValues({"TEXT": sValue}))

    def test_standard_filter_starts_with_one_condition(self):
        with self.ui_test.create_doc_in_start_center("calc"):
            gridwin = self.xUITest.getTopFocusWindow().getChild("grid_window")
            self._fill_numbers(gridwin, 3)

            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter", close_button="cancel") as xDialog:
                xAdd = xDialog.getChild("addcondition")
                self.assertIn("field1", xDialog.getChildren())
                self.assertNotIn("field2", xDialog.getChildren())

                # A new condition can only follow a condition that has a field.
                self.assertEqual("true", get_state_as_dict(xAdd)["Enabled"])
                select_by_text(xDialog.getChild("field1"), "- none -")
                self.assertEqual("false", get_state_as_dict(xAdd)["Enabled"])
                select_by_text(xDialog.getChild("field1"), "n")
                self.assertEqual("true", get_state_as_dict(xAdd)["Enabled"])

                # The new condition waits for its operator, and the next one waits for a field.
                xAdd.executeAction("CLICK", tuple())
                self.assertIn("field2", xDialog.getChildren())
                self.assertEqual("", get_state_as_dict(xDialog.getChild("connect2"))["SelectEntryText"])
                self.assertEqual("false", get_state_as_dict(xDialog.getChild("field2"))["Enabled"])
                self.assertEqual("true", get_state_as_dict(xDialog.getChild("remove2"))["Enabled"])
                self.assertEqual("false", get_state_as_dict(xAdd)["Enabled"])

                # Removing the new condition leaves the first one as it was.
                xDialog.getChild("remove2").executeAction("CLICK", tuple())
                self.assertNotIn("field2", xDialog.getChildren())
                self.assertEqual("n", get_state_as_dict(xDialog.getChild("field1"))["SelectEntryText"])
                self.assertEqual("true", get_state_as_dict(xAdd)["Enabled"])

    def test_standard_filter_more_than_eight_conditions(self):
        with self.ui_test.create_doc_in_start_center("calc") as calc_doc:
            gridwin = self.xUITest.getTopFocusWindow().getChild("grid_window")
            self._fill_numbers(gridwin, 12)

            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter") as xDialog:
                select_by_text(xDialog.getChild("field1"), "n")
                xDialog.getChild("val1").executeAction("TYPE", mkPropertyValues({"TEXT": "1"}))
                for i in range(2, 11):
                    self._add_or_condition(xDialog, i, str(i))

            # The numbers 1 to 10 pass the filter, and 11 and 12 are hidden.
            for i in range(1, 11):
                self.assertFalse(is_row_hidden(calc_doc, i))
            self.assertTrue(is_row_hidden(calc_doc, 11))
            self.assertTrue(is_row_hidden(calc_doc, 12))

            # The dialog shows the ten conditions again.
            gridwin.executeAction("SELECT", mkPropertyValues({"CELL": "A1"}))
            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter", close_button="cancel") as xDialog:
                self.assertNotIn("field11", xDialog.getChildren())
                for i in range(1, 11):
                    self.assertEqual("n", get_state_as_dict(xDialog.getChild("field" + str(i)))["SelectEntryText"])
                    self.assertEqual(str(i), get_state_as_dict(xDialog.getChild("val" + str(i)))["Text"])
                for i in range(2, 11):
                    self.assertEqual("OR", get_state_as_dict(xDialog.getChild("connect" + str(i)))["SelectEntryText"])

    def test_standard_filter_remove_middle_condition(self):
        with self.ui_test.create_doc_in_start_center("calc") as calc_doc:
            gridwin = self.xUITest.getTopFocusWindow().getChild("grid_window")
            self._fill_numbers(gridwin, 4)

            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter") as xDialog:
                select_by_text(xDialog.getChild("field1"), "n")
                xDialog.getChild("val1").executeAction("TYPE", mkPropertyValues({"TEXT": "1"}))
                self._add_or_condition(xDialog, 2, "2")
                self._add_or_condition(xDialog, 3, "3")

                # The third condition moves up into the second row.
                xDialog.getChild("remove2").executeAction("CLICK", tuple())
                self.assertNotIn("field3", xDialog.getChildren())
                self.assertEqual("3", get_state_as_dict(xDialog.getChild("val2"))["Text"])
                self.assertEqual("OR", get_state_as_dict(xDialog.getChild("connect2"))["SelectEntryText"])

            self.assertFalse(is_row_hidden(calc_doc, 1))
            self.assertTrue(is_row_hidden(calc_doc, 2))
            self.assertFalse(is_row_hidden(calc_doc, 3))
            self.assertTrue(is_row_hidden(calc_doc, 4))

    def test_standard_filter_field_none_removes_condition(self):
        with self.ui_test.create_doc_in_start_center("calc") as calc_doc:
            gridwin = self.xUITest.getTopFocusWindow().getChild("grid_window")
            self._fill_numbers(gridwin, 8)

            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter") as xDialog:
                select_by_text(xDialog.getChild("field1"), "n")
                xDialog.getChild("val1").executeAction("TYPE", mkPropertyValues({"TEXT": "1"}))
                self._add_or_condition(xDialog, 2, "5")
                select_by_text(xDialog.getChild("cond2"), ">")

                # Without a field the second condition is removed, and its row stays empty.
                select_by_text(xDialog.getChild("field2"), "- none -")
                self.assertEqual("- none -", get_state_as_dict(xDialog.getChild("field2"))["SelectEntryText"])
                self.assertEqual("=", get_state_as_dict(xDialog.getChild("cond2"))["SelectEntryText"])
                self.assertEqual("", get_state_as_dict(xDialog.getChild("val2"))["Text"])

                # An operator and a field do not bring the old condition or value back.
                select_by_text(xDialog.getChild("connect2"), "OR")
                select_by_text(xDialog.getChild("field2"), "n")
                self.assertEqual("=", get_state_as_dict(xDialog.getChild("cond2"))["SelectEntryText"])
                self.assertEqual("", get_state_as_dict(xDialog.getChild("val2"))["Text"])

            # The second condition compares with the empty value, not with > 5.
            self.assertFalse(is_row_hidden(calc_doc, 1))
            for i in range(2, 9):
                self.assertTrue(is_row_hidden(calc_doc, i))

    def test_standard_filter_new_condition_is_in_view(self):
        with self.ui_test.create_doc_in_start_center("calc"):
            gridwin = self.xUITest.getTopFocusWindow().getChild("grid_window")
            self._fill_numbers(gridwin, 8)

            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter", close_button="cancel") as xDialog:
                def vertical_extent(xWidget):
                    aState = get_state_as_dict(xWidget)
                    nTop = int(re.findall(r"-?\d+", aState["AbsPosition"])[1])
                    nHeight = int(re.findall(r"\d+", aState["Size"])[1])
                    return nTop, nTop + nHeight

                select_by_text(xDialog.getChild("field1"), "n")
                xDialog.getChild("val1").executeAction("TYPE", mkPropertyValues({"TEXT": "1"}))

                # Each new condition shows in the list, also when the list has to scroll for it.
                for nRow in range(2, 9):
                    self._add_or_condition(xDialog, nRow, str(nRow))
                    nListTop, nListBottom = vertical_extent(xDialog.getChild("scrollbar"))
                    nRowTop, nRowBottom = vertical_extent(xDialog.getChild("connect" + str(nRow)))
                    self.assertGreaterEqual(nRowTop, nListTop)
                    self.assertLessEqual(nRowBottom, nListBottom)

    def test_standard_filter_new_condition_has_the_focus(self):
        with self.ui_test.create_doc_in_start_center("calc"):
            gridwin = self.xUITest.getTopFocusWindow().getChild("grid_window")
            self._fill_numbers(gridwin, 3)

            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter", close_button="cancel") as xDialog:
                select_by_text(xDialog.getChild("field1"), "n")
                xDialog.getChild("val1").executeAction("TYPE", mkPropertyValues({"TEXT": "1"}))

                # The operator is the first choice of the new condition, and it has the keyboard focus.
                xDialog.getChild("addcondition").executeAction("CLICK", tuple())
                self.assertEqual(get_state_as_dict(xDialog.getChild("connect2"))["HasFocus"], "true")

    def test_standard_filter_dialog_keeps_its_size_on_remove(self):
        with self.ui_test.create_doc_in_start_center("calc"):
            gridwin = self.xUITest.getTopFocusWindow().getChild("grid_window")
            self._fill_numbers(gridwin, 3)

            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter", close_button="cancel") as xDialog:
                def dialog_height():
                    xWindow = xDialog.getChild("StandardFilterDialog")
                    return int(re.findall(r"\d+", get_state_as_dict(xWindow)["Size"])[1])

                select_by_text(xDialog.getChild("field1"), "n")
                nHeightOneRow = dialog_height()

                # The dialog grows for a new condition and keeps that size when it goes again.
                self._add_or_condition(xDialog, 2, "2")
                nHeightTwoRows = dialog_height()
                self.assertGreater(nHeightTwoRows, nHeightOneRow)
                xDialog.getChild("remove2").executeAction("CLICK", tuple())
                self.assertEqual(nHeightTwoRows, dialog_height())

    def test_standard_filter_new_condition_starts_empty(self):
        with self.ui_test.create_doc_in_start_center("calc") as calc_doc:
            gridwin = self.xUITest.getTopFocusWindow().getChild("grid_window")
            self._fill_numbers(gridwin, 8)

            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter") as xDialog:
                select_by_text(xDialog.getChild("field1"), "n")
                xDialog.getChild("val1").executeAction("TYPE", mkPropertyValues({"TEXT": "1"}))
                self._add_or_condition(xDialog, 2, "2")
                self._add_or_condition(xDialog, 3, "5")
                select_by_text(xDialog.getChild("cond3"), ">")

                # Without a field the second condition is removed, and the third one moves up.
                select_by_text(xDialog.getChild("field2"), "- none -")
                self.assertEqual("n", get_state_as_dict(xDialog.getChild("field2"))["SelectEntryText"])
                self.assertEqual(">", get_state_as_dict(xDialog.getChild("cond2"))["SelectEntryText"])
                self.assertEqual("5", get_state_as_dict(xDialog.getChild("val2"))["Text"])
                self.assertEqual("- none -", get_state_as_dict(xDialog.getChild("field3"))["SelectEntryText"])
                xDialog.getChild("remove3").executeAction("CLICK", tuple())
                self.assertNotIn("field3", xDialog.getChildren())

                # A new third condition shows "=" and no value, and the filter uses the same.
                xDialog.getChild("addcondition").executeAction("CLICK", tuple())
                select_by_text(xDialog.getChild("connect3"), "OR")
                select_by_text(xDialog.getChild("field3"), "n")
                self.assertEqual("=", get_state_as_dict(xDialog.getChild("cond3"))["SelectEntryText"])
                self.assertEqual("", get_state_as_dict(xDialog.getChild("val3"))["Text"])

            # n = 1 or n > 5 or n is the empty value
            for i in (1, 6, 7, 8):
                self.assertFalse(is_row_hidden(calc_doc, i))
            for i in range(2, 6):
                self.assertTrue(is_row_hidden(calc_doc, i))

    def test_standard_filter_clear_resets_first_condition(self):
        with self.ui_test.create_doc_in_start_center("calc"):
            gridwin = self.xUITest.getTopFocusWindow().getChild("grid_window")
            self._fill_numbers(gridwin, 3)

            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter", close_button="cancel") as xDialog:
                xfield1 = xDialog.getChild("field1")
                xcond1 = xDialog.getChild("cond1")
                xval1 = xDialog.getChild("val1")
                select_by_text(xfield1, "n")
                xval1.executeAction("TYPE", mkPropertyValues({"TEXT": "Empty"}))
                self.assertEqual("false", get_state_as_dict(xcond1)["Enabled"])

                # Clear sets the whole first condition back, and its condition can be picked again.
                xDialog.getChild("clear").executeAction("CLICK", tuple())
                self.assertEqual("- none -", get_state_as_dict(xfield1)["SelectEntryText"])
                self.assertEqual("=", get_state_as_dict(xcond1)["SelectEntryText"])
                self.assertEqual("true", get_state_as_dict(xcond1)["Enabled"])
                self.assertEqual("", get_state_as_dict(xval1)["Text"])

    def test_standard_filter_operator_keeps_condition_for_empty(self):
        with self.ui_test.create_doc_in_start_center("calc"):
            gridwin = self.xUITest.getTopFocusWindow().getChild("grid_window")
            self._fill_numbers(gridwin, 3)

            with self.ui_test.execute_modeless_dialog_through_command(".uno:DataFilterStandardFilter", close_button="cancel") as xDialog:
                select_by_text(xDialog.getChild("field1"), "n")
                xDialog.getChild("val1").executeAction("TYPE", mkPropertyValues({"TEXT": "1"}))
                self._add_or_condition(xDialog, 2, "Empty")
                xcond2 = xDialog.getChild("cond2")
                self.assertEqual("false", get_state_as_dict(xcond2)["Enabled"])

                # The value Empty goes with "=" only, whatever the operator is.
                select_by_text(xDialog.getChild("connect2"), "AND")
                self.assertEqual("false", get_state_as_dict(xcond2)["Enabled"])

# vim: set shiftwidth=4 softtabstop=4 expandtab:
