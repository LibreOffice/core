# -*- tab-width: 4; indent-tabs-mode: nil; py-indent-offset: 4 -*-
#
# This file is part of the Collabora Office project.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.

from uitest.framework import UITestCase
from uitest.uihelper.common import get_state_as_dict, select_by_text, select_pos


class tdf174962(UITestCase):
    def test_table_background_image_options_width(self):
        with self.ui_test.create_doc_in_start_center("writer"):
            with self.ui_test.execute_dialog_through_command(".uno:InsertTable"):
                pass

            with self.ui_test.execute_dialog_through_command(".uno:TableDialog") as dialog:
                select_pos(dialog.getChild("tabcontrol"), "4")
                # Collabora opens bitmap options from the Background tab's Fill Effects dialog.
                dialog.getChild("moreeffects").executeAction("CLICK", tuple())
                bitmap_dialog = self.xUITest.getTopFocusWindow()
                select_by_text(bitmap_dialog.getChild("imagestyle"), "Custom position/size")

                image_list_width = int(
                    get_state_as_dict(
                        bitmap_dialog.getChild("image_iconview")
                    )["Size"].split("x", 1)[0]
                )
                options_width = int(
                    get_state_as_dict(bitmap_dialog.getChild("frame1"))["Size"].split("x", 1)[0]
                )
                style_width = int(
                    get_state_as_dict(bitmap_dialog.getChild("imagestyle"))["Size"].split("x", 1)[0]
                )
                self.assertGreaterEqual(
                    style_width,
                    260,
                    "custom-position selector must fit the localized option label",
                )
                self.assertGreater(
                    options_width,
                    image_list_width,
                    "bitmap presets must not take more width than their options",
                )
                bitmap_dialog.getChild("cancel").executeAction("CLICK", tuple())


# vim: set shiftwidth=4 softtabstop=4 expandtab:
