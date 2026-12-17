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
from libreoffice.uno.propertyvalue import mkPropertyValues


# Bug 171781 - a shape inside a chart could not be deleted while the sidebar was open
class tdf171781_delete_object_chart_area(UITestCase):
    def test_tdf171781_delete_object_chart_area(self):
        with self.ui_test.load_file(get_url_for_data_file("bug171781_delete_object_chart_area.ods")) as calc_doc:
            gridwin = self.xUITest.getTopFocusWindow().getChild("grid_window")

            # checking number of embedded objects from this file
            xChartPage = calc_doc.getSheets().getByIndex(0).getCharts().getByIndex(0) \
                .getEmbeddedObject().getDrawPage()

            # we have 2 objects: the chart and the shape
            self.assertEqual(xChartPage.getCount(), 2)

            # enter chart edit mode
            gridwin.executeAction("SELECT", mkPropertyValues({"OBJECT": "Object 1"}))
            gridwin.executeAction("ACTIVATE", tuple())
            xChartMain = self.xUITest.getTopFocusWindow().getChild("chart_window")

            # TAB until the shape inside the chart is selected, then delete it
            xChartMain.executeAction("TYPE", mkPropertyValues({"KEYCODE": "TAB"}))
            xChartMain.executeAction("TYPE", mkPropertyValues({"KEYCODE": "TAB"}))
            xChartMain.executeAction("TYPE", mkPropertyValues({"KEYCODE": "TAB"}))
            xChartMain.executeAction("TYPE", mkPropertyValues({"KEYCODE": "DELETE"}))

            # now we have just the chart, the shape was removed
            self.assertEqual(1, xChartPage.getCount())

            # leave chart edit mode
            xChartMain.executeAction("TYPE", mkPropertyValues({"KEYCODE": "ESC"}))

# vim: set shiftwidth=4 softtabstop=4 expandtab: