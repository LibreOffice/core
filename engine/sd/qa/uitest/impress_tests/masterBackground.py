# -*- tab-width: 4; indent-tabs-mode: nil; py-indent-offset: 4 -*-
#
# Copyright the Collabora Office contributors.
#
# SPDX-License-Identifier: MPL-2.0
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#

from uitest.framework import UITestCase
from uitest.uihelper.common import get_state_as_dict, select_by_text, select_pos
from libreoffice.uno.propertyvalue import mkPropertyValues
from uitest.uihelper.area import select_palette_color
from com.sun.star.awt import Gradient, Point, Size
from com.sun.star.awt.GradientStyle import LINEAR
from com.sun.star.drawing.FillStyle import GRADIENT, SOLID
from org.libreoffice.unotest import systemPathToFileUrl
from tempfile import TemporaryDirectory
import os.path

# Light Blue 2 of the Standard palette.
SLIDE_COLOR = 0x729FCF
MASTER_COLOR = 0xFF0000
MASTER_CAPTION = "Color: #FF0000"

USES_MASTER_HELP = ("This slide uses the master slide background. "
                    "Changes you make here are applied to this slide.")
OWN_BACKGROUND_HELP = ("This slide has its own background. Select Use Master Slide Background "
                       "to use the master slide background instead.")
NO_BACKGROUND_HELP = ("This slide shows no background. Select Use Master Slide Background to "
                      "show the master slide background.")

class MasterBackground(UITestCase):

    def close_template_dialog(self):
        xTemplateDlg = self.xUITest.getTopFocusWindow()
        self.ui_test.close_dialog_through_button(xTemplateDlg.getChild("close"))

    def open_background_tab(self, xDialog):
        select_pos(xDialog.getChild("tabcontrol"), "1")

    def click_box(self, xDialog):
        xDialog.getChild("masterbackground").executeAction("CLICK", tuple())

    def is_checked(self, xDialog):
        return get_state_as_dict(xDialog.getChild("masterbackground"))["Selected"] == "true"

    def is_offered(self, xDialog):
        xBox = xDialog.getChild("masterbackground")
        return get_state_as_dict(xBox)["ReallyVisible"] == "true"

    def help_text(self, xDialog):
        return get_state_as_dict(xDialog.getChild("masterbackgroundhelp"))["Text"]

    def preview_caption(self, xDialog):
        return get_state_as_dict(xDialog.getChild("previewcaption"))["Text"]

    def select_list_entry(self, xDialog, sEntry):
        select_by_text(xDialog.getChild("paletteselector"), sEntry)

    def set_master_background(self, bUse):
        self.xUITest.executeCommandWithParameters(
            ".uno:DisplayMasterBackground", mkPropertyValues({"DisplayMasterBackground": bUse}))

    def give_master_a_color(self, document):
        xBackground = document.createInstance("com.sun.star.drawing.Background")
        xBackground.FillStyle = SOLID
        xBackground.FillColor = MASTER_COLOR
        document.MasterPages[0].Background = xBackground

    def give_slide_a_color(self, document, xSlide):
        xBackground = document.createInstance("com.sun.star.drawing.Background")
        xBackground.FillStyle = SOLID
        xBackground.FillColor = SLIDE_COLOR
        xSlide.Background = xBackground

    def red_to_yellow_background(self, document):
        aGradient = Gradient()
        aGradient.Style = LINEAR
        aGradient.StartColor = 0xFF0000
        aGradient.EndColor = 0xFFFF00
        aGradient.StartIntensity = 100
        aGradient.EndIntensity = 100
        xBackground = document.createInstance("com.sun.star.drawing.Background")
        xBackground.FillStyle = GRADIENT
        xBackground.FillGradient = aGradient
        return xBackground

    def test_box_is_checked_while_the_slide_shows_the_master_background(self):
        with self.ui_test.create_doc_in_start_center("impress") as document:
            self.close_template_dialog()
            self.give_master_a_color(document)

            with self.ui_test.execute_dialog_through_command(".uno:PageSetup") as xDialog:
                self.open_background_tab(xDialog)
                self.assertTrue(self.is_offered(xDialog))
                self.assertTrue(self.is_checked(xDialog))
                self.assertEqual(USES_MASTER_HELP, self.help_text(xDialog))
                # The preview names the fill of the master slide.
                self.assertEqual(MASTER_CAPTION, self.preview_caption(xDialog))

    def test_slide_with_its_own_fill_opens_with_the_box_cleared(self):
        with self.ui_test.create_doc_in_start_center("impress") as document:
            self.close_template_dialog()
            self.give_slide_a_color(document, document.DrawPages[0])

            with self.ui_test.execute_dialog_through_command(".uno:PageSetup") as xDialog:
                self.open_background_tab(xDialog)
                self.assertFalse(self.is_checked(xDialog))
                self.assertEqual(OWN_BACKGROUND_HELP, self.help_text(xDialog))

    def test_slide_without_a_background_opens_with_the_box_cleared(self):
        with self.ui_test.create_doc_in_start_center("impress") as document:
            self.close_template_dialog()
            document.DrawPages[0].IsBackgroundVisible = False

            with self.ui_test.execute_dialog_through_command(".uno:PageSetup") as xDialog:
                self.open_background_tab(xDialog)
                self.assertFalse(self.is_checked(xDialog))
                self.assertEqual(NO_BACKGROUND_HELP, self.help_text(xDialog))
                self.assertEqual("None", self.preview_caption(xDialog))

    def test_checking_the_box_resets_the_slide_to_the_master_background(self):
        with self.ui_test.create_doc_in_start_center("impress") as document:
            self.close_template_dialog()
            self.give_master_a_color(document)
            xSlide = document.DrawPages[0]
            self.give_slide_a_color(document, xSlide)

            with self.ui_test.execute_dialog_through_command(".uno:PageSetup") as xDialog:
                self.open_background_tab(xDialog)
                self.click_box(xDialog)
                self.assertTrue(self.is_checked(xDialog))
                self.assertEqual(USES_MASTER_HELP, self.help_text(xDialog))
                self.assertEqual(MASTER_CAPTION, self.preview_caption(xDialog))

            self.assertTrue(xSlide.IsBackgroundVisible)
            self.assertIsNone(xSlide.Background)

    def test_clearing_the_box_again_brings_back_the_fill(self):
        with self.ui_test.create_doc_in_start_center("impress") as document:
            self.close_template_dialog()
            xSlide = document.DrawPages[0]
            self.give_slide_a_color(document, xSlide)

            with self.ui_test.execute_dialog_through_command(".uno:PageSetup") as xDialog:
                self.open_background_tab(xDialog)
                self.click_box(xDialog)
                self.click_box(xDialog)
                self.assertFalse(self.is_checked(xDialog))
                self.assertEqual(OWN_BACKGROUND_HELP, self.help_text(xDialog))

            self.assertTrue(xSlide.IsBackgroundVisible)
            self.assertEqual(SOLID, xSlide.Background.FillStyle)
            self.assertEqual(SLIDE_COLOR, xSlide.Background.FillColor)

    def test_clearing_the_box_leaves_the_slide_without_a_background(self):
        with self.ui_test.create_doc_in_start_center("impress") as document:
            self.close_template_dialog()

            with self.ui_test.execute_dialog_through_command(".uno:PageSetup") as xDialog:
                self.open_background_tab(xDialog)
                self.click_box(xDialog)
                self.assertFalse(self.is_checked(xDialog))
                self.assertEqual(NO_BACKGROUND_HELP, self.help_text(xDialog))

            self.assertFalse(document.DrawPages[0].IsBackgroundVisible)

    def test_selecting_a_color_clears_the_box(self):
        with self.ui_test.create_doc_in_start_center("impress") as document:
            self.close_template_dialog()

            with self.ui_test.execute_dialog_through_command(".uno:PageSetup") as xDialog:
                self.open_background_tab(xDialog)
                select_palette_color(xDialog, "Standard", "56")
                self.assertFalse(self.is_checked(xDialog))
                self.assertEqual(OWN_BACKGROUND_HELP, self.help_text(xDialog))

            # The master slide background stays turned on, so every version shows the color.
            xSlide = document.DrawPages[0]
            self.assertTrue(xSlide.IsBackgroundVisible)
            self.assertEqual(SLIDE_COLOR, xSlide.Background.FillColor)

    def test_color_on_a_slide_without_a_background_turns_the_master_background_on(self):
        with self.ui_test.create_doc_in_start_center("impress") as document:
            self.close_template_dialog()
            xSlide = document.DrawPages[0]
            xSlide.IsBackgroundVisible = False

            with self.ui_test.execute_dialog_through_command(".uno:PageSetup") as xDialog:
                self.open_background_tab(xDialog)
                select_palette_color(xDialog, "Standard", "56")
                self.assertFalse(self.is_checked(xDialog))

            self.assertTrue(xSlide.IsBackgroundVisible)
            self.assertEqual(SLIDE_COLOR, xSlide.Background.FillColor)

            self.xUITest.executeCommand(".uno:Undo")
            self.assertFalse(xSlide.IsBackgroundVisible)
            self.assertIsNone(xSlide.Background)

            self.xUITest.executeCommand(".uno:Redo")
            self.assertTrue(xSlide.IsBackgroundVisible)
            self.assertEqual(SLIDE_COLOR, xSlide.Background.FillColor)

    def test_undo_restores_the_fill_and_the_master_background_together(self):
        with self.ui_test.create_doc_in_start_center("impress") as document:
            self.close_template_dialog()
            xSlide = document.DrawPages[0]
            self.give_slide_a_color(document, xSlide)
            xSlide.IsBackgroundVisible = False

            with self.ui_test.execute_dialog_through_command(".uno:PageSetup") as xDialog:
                self.open_background_tab(xDialog)
                self.click_box(xDialog)

            self.assertTrue(xSlide.IsBackgroundVisible)
            self.assertIsNone(xSlide.Background)

            self.xUITest.executeCommand(".uno:Undo")
            self.assertFalse(xSlide.IsBackgroundVisible)
            self.assertEqual(SLIDE_COLOR, xSlide.Background.FillColor)

    def test_box_keeps_its_state_across_a_tab_switch(self):
        with self.ui_test.create_doc_in_start_center("impress") as document:
            self.close_template_dialog()

            with self.ui_test.execute_dialog_through_command(".uno:PageSetup") as xDialog:
                xTabs = xDialog.getChild("tabcontrol")
                select_pos(xTabs, "1")
                self.click_box(xDialog)
                select_pos(xTabs, "0")
                select_pos(xTabs, "1")
                self.assertFalse(self.is_checked(xDialog))
                self.assertEqual(NO_BACKGROUND_HELP, self.help_text(xDialog))

            self.assertFalse(document.DrawPages[0].IsBackgroundVisible)

    def test_cancel_keeps_the_slide_as_it_was(self):
        with self.ui_test.create_doc_in_start_center("impress") as document:
            self.close_template_dialog()
            xSlide = document.DrawPages[0]
            self.give_slide_a_color(document, xSlide)

            with self.ui_test.execute_dialog_through_command(".uno:PageSetup",
                                                             close_button="cancel") as xDialog:
                self.open_background_tab(xDialog)
                self.click_box(xDialog)

            self.assertEqual(SLIDE_COLOR, xSlide.Background.FillColor)

    def test_sidebar_master_background_resets_a_slide_with_its_own_fill(self):
        with self.ui_test.create_doc_in_start_center("impress") as document:
            self.close_template_dialog()
            xSlide = document.DrawPages[0]
            self.give_slide_a_color(document, xSlide)

            # The same command as Master Background in the sidebar.
            self.xUITest.executeCommand(".uno:DisplayMasterBackground")
            self.assertTrue(xSlide.IsBackgroundVisible)
            self.assertIsNone(xSlide.Background)

            self.xUITest.executeCommand(".uno:Undo")
            self.assertTrue(xSlide.IsBackgroundVisible)
            self.assertEqual(SLIDE_COLOR, xSlide.Background.FillColor)

    def test_sidebar_master_background_turns_off_on_a_slide_that_shows_it(self):
        with self.ui_test.create_doc_in_start_center("impress") as document:
            self.close_template_dialog()
            xSlide = document.DrawPages[0]

            self.xUITest.executeCommand(".uno:DisplayMasterBackground")
            self.assertFalse(xSlide.IsBackgroundVisible)

            self.xUITest.executeCommand(".uno:DisplayMasterBackground")
            self.assertTrue(xSlide.IsBackgroundVisible)

    def test_none_leaves_the_slide_without_a_background(self):
        with self.ui_test.create_doc_in_start_center("impress") as document:
            self.close_template_dialog()
            xSlide = document.DrawPages[0]
            self.give_slide_a_color(document, xSlide)

            with self.ui_test.execute_dialog_through_command(".uno:PageSetup") as xDialog:
                self.open_background_tab(xDialog)
                self.select_list_entry(xDialog, "None")
                self.assertFalse(self.is_checked(xDialog))
                self.assertEqual(NO_BACKGROUND_HELP, self.help_text(xDialog))

            self.assertFalse(xSlide.IsBackgroundVisible)
            self.assertIsNone(xSlide.Background)

    def test_sidebar_none_leaves_the_slide_without_a_background(self):
        with self.ui_test.create_doc_in_start_center("impress") as document:
            self.close_template_dialog()
            xSlide = document.DrawPages[0]
            self.give_slide_a_color(document, xSlide)

            # None in the Background list of the sidebar.
            self.set_master_background(False)
            self.assertFalse(xSlide.IsBackgroundVisible)
            self.assertIsNone(xSlide.Background)

            # Master Background checked in the sidebar.
            self.set_master_background(True)
            self.assertTrue(xSlide.IsBackgroundVisible)
            self.assertIsNone(xSlide.Background)

            self.xUITest.executeCommand(".uno:Undo")
            self.xUITest.executeCommand(".uno:Undo")
            self.assertTrue(xSlide.IsBackgroundVisible)
            self.assertEqual(SLIDE_COLOR, xSlide.Background.FillColor)

    def test_area_dialog_of_a_shape_offers_no_master_background(self):
        with self.ui_test.create_doc_in_start_center("impress") as document:
            self.close_template_dialog()
            xShape = document.createInstance("com.sun.star.drawing.RectangleShape")
            document.DrawPages[0].add(xShape)
            xShape.setPosition(Point(1000, 1000))
            xShape.setSize(Size(3000, 3000))
            document.CurrentController.select(xShape)

            with self.ui_test.execute_dialog_through_command(".uno:FormatArea") as xDialog:
                self.assertFalse(self.is_offered(xDialog))

    def test_master_view_offers_no_master_background(self):
        with self.ui_test.create_doc_in_start_center("impress"):
            self.close_template_dialog()
            self.xUITest.executeCommand(".uno:SlideMasterPage")

            with self.ui_test.execute_dialog_through_command(".uno:PageSetup") as xDialog:
                self.open_background_tab(xDialog)
                self.assertFalse(self.is_offered(xDialog))

            self.xUITest.executeCommand(".uno:CloseMasterView")

    def test_drawing_offers_no_master_background(self):
        with self.ui_test.create_doc_in_start_center("draw"):
            with self.ui_test.execute_dialog_through_command(".uno:PageSetup") as xDialog:
                self.open_background_tab(xDialog)
                self.assertFalse(self.is_offered(xDialog))

    def test_preview_names_the_gradient_of_the_master_slide(self):
        with self.ui_test.create_doc_in_start_center("impress") as document:
            self.close_template_dialog()
            document.MasterPages[0].Background = self.red_to_yellow_background(document)

            with self.ui_test.execute_dialog_through_command(".uno:PageSetup") as xDialog:
                self.open_background_tab(xDialog)
                self.assertTrue(self.is_checked(xDialog))
                self.assertTrue(self.preview_caption(xDialog).startswith("Gradient"))

            # OK without a change leaves the slide on the master slide background.
            self.assertIsNone(document.DrawPages[0].Background)

    def test_clearing_the_box_again_brings_back_a_gradient(self):
        with self.ui_test.create_doc_in_start_center("impress") as document:
            self.close_template_dialog()
            xSlide = document.DrawPages[0]
            xSlide.Background = self.red_to_yellow_background(document)

            with self.ui_test.execute_dialog_through_command(".uno:PageSetup") as xDialog:
                self.open_background_tab(xDialog)
                self.assertFalse(self.is_checked(xDialog))
                self.click_box(xDialog)
                self.assertTrue(self.is_checked(xDialog))
                self.click_box(xDialog)
                self.assertFalse(self.is_checked(xDialog))
                self.assertTrue(self.preview_caption(xDialog).startswith("Gradient"))

            self.assertEqual(GRADIENT, xSlide.Background.FillStyle)
            self.assertEqual(0xFF0000, xSlide.Background.FillGradient.StartColor)
            self.assertEqual(0xFFFF00, xSlide.Background.FillGradient.EndColor)

    def test_reset_after_none_keeps_the_master_background(self):
        with self.ui_test.create_doc_in_start_center("impress") as document:
            self.close_template_dialog()
            self.give_master_a_color(document)

            with self.ui_test.execute_dialog_through_command(".uno:PageSetup") as xDialog:
                xTabs = xDialog.getChild("tabcontrol")
                select_pos(xTabs, "1")
                self.select_list_entry(xDialog, "None")
                select_pos(xTabs, "0")
                select_pos(xTabs, "1")
                xDialog.getChild("reset").executeAction("CLICK", tuple())
                self.assertTrue(self.is_checked(xDialog))

            self.assertTrue(document.DrawPages[0].IsBackgroundVisible)

    def test_command_in_the_master_view_keeps_the_fill_of_the_slide(self):
        with self.ui_test.create_doc_in_start_center("impress") as document:
            self.close_template_dialog()
            xSlide = document.DrawPages[0]
            self.give_slide_a_color(document, xSlide)

            self.xUITest.executeCommand(".uno:SlideMasterPage")
            self.xUITest.executeCommand(".uno:DisplayMasterBackground")
            self.xUITest.executeCommand(".uno:CloseMasterView")

            self.assertEqual(SLIDE_COLOR, xSlide.Background.FillColor)

    def test_slide_without_a_background_stays_so_in_a_saved_presentation(self):
        with TemporaryDirectory() as tempdir:
            sUrl = systemPathToFileUrl(os.path.join(tempdir, "masterBackground-tmp.odp"))
            with self.ui_test.create_doc_in_start_center("impress") as document:
                self.close_template_dialog()
                self.give_master_a_color(document)
                self.give_slide_a_color(document, document.DrawPages[0])
                self.set_master_background(False)
                document.storeToURL(sUrl, mkPropertyValues({"FilterName": "impress8"}))

            with self.ui_test.load_file(sUrl) as document:
                xSlide = document.DrawPages[0]
                self.assertFalse(xSlide.IsBackgroundVisible)
                self.assertIsNone(xSlide.Background)
                with self.ui_test.execute_dialog_through_command(".uno:PageSetup") as xDialog:
                    self.open_background_tab(xDialog)
                    self.assertFalse(self.is_checked(xDialog))
                    self.assertEqual(NO_BACKGROUND_HELP, self.help_text(xDialog))

    def test_own_fill_with_the_master_background_off_survives_open_and_save(self):
        # Older versions wrote such slides. Opening the dialog and OK must leave them as they are.
        with TemporaryDirectory() as tempdir:
            sUrl = systemPathToFileUrl(os.path.join(tempdir, "masterBackground-tmp.odp"))
            with self.ui_test.create_doc_in_start_center("impress") as document:
                self.close_template_dialog()
                xSlide = document.DrawPages[0]
                self.give_slide_a_color(document, xSlide)
                xSlide.IsBackgroundVisible = False
                document.storeToURL(sUrl, mkPropertyValues({"FilterName": "impress8"}))

            with self.ui_test.load_file(sUrl) as document:
                xSlide = document.DrawPages[0]
                with self.ui_test.execute_dialog_through_command(".uno:PageSetup") as xDialog:
                    self.open_background_tab(xDialog)
                    self.assertFalse(self.is_checked(xDialog))
                    self.assertEqual(OWN_BACKGROUND_HELP, self.help_text(xDialog))
                self.assertFalse(xSlide.IsBackgroundVisible)
                self.assertEqual(SLIDE_COLOR, xSlide.Background.FillColor)

# vim: set shiftwidth=4 softtabstop=4 expandtab:
