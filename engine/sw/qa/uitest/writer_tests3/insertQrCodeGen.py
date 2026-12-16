# -*- tab-width: 4; indent-tabs-mode: nil; py-indent-offset: 4 -*-
#
# This file is part of the Collabora Office project.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#

import os
from uitest.framework import UITestCase
from uitest.uihelper.common import type_text, select_by_text
from com.sun.star.awt import Size

class insertQrCode(UITestCase):

    def test_insert_qr_code(self):
        if os.getenv('ENABLE_ZXING') == 'TRUE':

            with self.ui_test.create_doc_in_start_center("writer") as document:

                with self.ui_test.execute_dialog_through_command(".uno:InsertQrCode") as xDialog:

                    # Get elements in the Dialog Box
                    xURL = xDialog.getChild("edit_text")
                    xECC_Low = xDialog.getChild("button_low") #How radio button input is written in text.
                    xBorder = xDialog.getChild("edit_margin")

                    type_text(xURL, "www.libreoffice.org") #set the QR code
                    xECC_Low.executeAction("CLICK", tuple())
                    xBorder.executeAction("UP", tuple())
                    xBorder.executeAction("DOWN", tuple())

                # check the QR code in the document
                element = document.DrawPage[0]
                self.assertEqual(element.BarCodeProperties.Payload, "www.libreoffice.org")
                self.assertEqual(element.BarCodeProperties.ErrorCorrection, 1)
                self.assertEqual(element.BarCodeProperties.Border, 1)

    def test_barcode_that_becomes_qr_code_becomes_square(self):
        if os.getenv('ENABLE_ZXING') == 'TRUE':

            with self.ui_test.create_doc_in_start_center("writer") as document:

                with self.ui_test.execute_dialog_through_command(".uno:InsertQrCode") as xDialog:
                    type_text(xDialog.getChild("edit_text"), "www.collaboraonline.com")
                    select_by_text(xDialog.getChild("choose_type"), "Barcode")

                element = document.DrawPage[0]
                self.assertEqual(element.BarCodeProperties.Type, 1)
                element.Size = Size(6000, 2000)
                document.CurrentController.select(element)

                with self.ui_test.execute_dialog_through_command(".uno:EditQrCode") as xDialog:
                    select_by_text(xDialog.getChild("choose_type"), "QR Code")

                self.assertEqual(element.BarCodeProperties.Type, 0)
                self.assertEqual(element.Size.Width, 2000)
                self.assertEqual(element.Size.Height, 2000)

# vim: set shiftwidth=4 softtabstop=4 expandtab:
