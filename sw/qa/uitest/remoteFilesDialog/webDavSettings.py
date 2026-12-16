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
from uitest.uihelper.common import get_state_as_dict
from uitest.uihelper.common import select_by_text
import platform

class WebDavSettings(UITestCase):

    def test_enterSecureUrl(self):

        with self.ui_test.create_doc_in_start_center("writer"):

            with self.ui_test.execute_dialog_through_command(".uno:OpenRemote", close_button="cancel") as xRemoteFilesDialog:
                xManageServiceMenu = xRemoteFilesDialog.getChild("add_service_btn")

                with self.ui_test.execute_blocking_action(
                        xManageServiceMenu.executeAction,
                        args=('OPENFROMLIST', mkPropertyValues({"POS": "0"})),
                        close_button="cancel") as xAddServiceDialog:

                    # Select WebDAV service type
                    xServiceType = xAddServiceDialog.getChild("type")
                    select_by_text(xServiceType, "WebDAV")

                    # Enter a secure Nextcloud WebDAV URL
                    xUrlEntry = xAddServiceDialog.getChild("url")
                    xUrlEntry.executeAction("TYPE", mkPropertyValues({"TEXT" : "https://nextcloud.example.com/remote.php/dav/files/username/"}))

                    # After full URL is entered, other fields should be filled automatically
                    xHostEntry = xAddServiceDialog.getChild("host")
                    self.assertEqual("nextcloud.example.com", get_state_as_dict(xHostEntry)["Text"])

                    xPortEntry = xAddServiceDialog.getChild("port")
                    self.assertEqual("443", get_state_as_dict(xPortEntry)["Text"])

                    xSecureCheckBox = xAddServiceDialog.getChild("webdavs")
                    self.assertEqual("true", get_state_as_dict(xSecureCheckBox)["Selected"])

                    xNameEntry = xAddServiceDialog.getChild("name")
                    self.assertEqual("nextcloud.example.com", get_state_as_dict(xNameEntry)["Text"])

                    xPathEntry = xAddServiceDialog.getChild("path")
                    self.assertEqual("/remote.php/dav/files/username/", get_state_as_dict(xPathEntry)["Text"])

    def test_enterInsecureUrl(self):

        with self.ui_test.create_doc_in_start_center("writer"):

            with self.ui_test.execute_dialog_through_command(".uno:OpenRemote", close_button="cancel") as xRemoteFilesDialog:
                xManageServiceMenu = xRemoteFilesDialog.getChild("add_service_btn")

                with self.ui_test.execute_blocking_action(
                        xManageServiceMenu.executeAction,
                        args=('OPENFROMLIST', mkPropertyValues({"POS": "0"})),
                        close_button="cancel") as xAddServiceDialog:

                    # Select WebDAV service type
                    xServiceType = xAddServiceDialog.getChild("type")
                    select_by_text(xServiceType, "WebDAV")

                    # Enter an insecure Nextcloud WebDAV URL with an explicit port number
                    xUrlEntry = xAddServiceDialog.getChild("url")
                    xUrlEntry.executeAction("TYPE", mkPropertyValues({"TEXT" : "http://localhost:80/remote.php/dav/files/username/"}))

                    # After full URL is entered, other fields should be filled automatically
                    xHostEntry = xAddServiceDialog.getChild("host")
                    self.assertEqual("localhost", get_state_as_dict(xHostEntry)["Text"])

                    xPortEntry = xAddServiceDialog.getChild("port")
                    self.assertEqual("80", get_state_as_dict(xPortEntry)["Text"])

                    xSecureCheckBox = xAddServiceDialog.getChild("webdavs")
                    self.assertEqual("false", get_state_as_dict(xSecureCheckBox)["Selected"])

                    xNameEntry = xAddServiceDialog.getChild("name")
                    self.assertEqual("localhost", get_state_as_dict(xNameEntry)["Text"])

                    xPathEntry = xAddServiceDialog.getChild("path")
                    self.assertEqual("/remote.php/dav/files/username/", get_state_as_dict(xPathEntry)["Text"])

    def test_urlBlockVisibility(self):

        with self.ui_test.create_doc_in_start_center("writer"):

            with self.ui_test.execute_dialog_through_command(".uno:OpenRemote", close_button="cancel") as xRemoteFilesDialog:
                xManageServiceMenu = xRemoteFilesDialog.getChild("add_service_btn")

                with self.ui_test.execute_blocking_action(
                        xManageServiceMenu.executeAction,
                        args=('OPENFROMLIST', mkPropertyValues({"POS": "0"})),
                        close_button="cancel") as xAddServiceDialog:

                    xUrlGrid = xAddServiceDialog.getChild("UrlGrid")
                    xUrlSeparator = xAddServiceDialog.getChild("urlSeparator")

                    # Hidden by default
                    self.assertEqual("false", get_state_as_dict(xUrlGrid)["Visible"])
                    self.assertEqual("false", get_state_as_dict(xUrlSeparator)["Visible"])

                    xServiceType = xAddServiceDialog.getChild("type")
                    select_by_text(xServiceType, "WebDAV")

                    # Visible for WebDAV service type
                    self.assertEqual("true", get_state_as_dict(xUrlGrid)["Visible"])
                    self.assertEqual("true", get_state_as_dict(xUrlSeparator)["Visible"])

                    select_by_text(xServiceType, "SSH")

                    # Hidden for other service types (e.g. SSH)
                    self.assertEqual("false", get_state_as_dict(xUrlGrid)["Visible"])
                    self.assertEqual("false", get_state_as_dict(xUrlSeparator)["Visible"])

    def test_buildUrlFromFields(self):

        with self.ui_test.create_doc_in_start_center("writer"):

            with self.ui_test.execute_dialog_through_command(".uno:OpenRemote", close_button="cancel") as xRemoteFilesDialog:
                xManageServiceMenu = xRemoteFilesDialog.getChild("add_service_btn")

                with self.ui_test.execute_blocking_action(
                        xManageServiceMenu.executeAction,
                        args=('OPENFROMLIST', mkPropertyValues({"POS": "0"})),
                        close_button="cancel") as xAddServiceDialog:

                    xServiceType = xAddServiceDialog.getChild("type")
                    select_by_text(xServiceType, "WebDAV")
                    xUrlEntry = xAddServiceDialog.getChild("url")

                    xHostEntry = xAddServiceDialog.getChild("host")
                    xHostEntry.executeAction("TYPE", mkPropertyValues({"TEXT" : "nextcloud.example.com"}))
                    self.assertEqual("http://nextcloud.example.com/", get_state_as_dict(xUrlEntry)["Text"])

                    xSecureCheckBox = xAddServiceDialog.getChild("webdavs")
                    xSecureCheckBox.executeAction("CLICK", tuple())
                    self.assertEqual("https://nextcloud.example.com/", get_state_as_dict(xUrlEntry)["Text"])

                    xPortEntry = xAddServiceDialog.getChild("port")
                    xPortEntry.executeAction("VALUE", mkPropertyValues({"VALUE" : '100'}))
                    xPortEntry.executeAction("UP", tuple())
                    self.assertEqual("https://nextcloud.example.com:101/", get_state_as_dict(xUrlEntry)["Text"])

                    xPathEntry = xAddServiceDialog.getChild("path")
                    xPathEntry.executeAction("TYPE", mkPropertyValues({"TEXT" : "/remote.php/dav/files/username/"}))
                    self.assertEqual("https://nextcloud.example.com:101/remote.php/dav/files/username/", get_state_as_dict(xUrlEntry)["Text"])

    def test_modifyUrlComponents(self):

        with self.ui_test.create_doc_in_start_center("writer"):

            with self.ui_test.execute_dialog_through_command(".uno:OpenRemote", close_button="cancel") as xRemoteFilesDialog:
                xManageServiceMenu = xRemoteFilesDialog.getChild("add_service_btn")

                with self.ui_test.execute_blocking_action(
                        xManageServiceMenu.executeAction,
                        args=('OPENFROMLIST', mkPropertyValues({"POS": "0"})),
                        close_button="cancel") as xAddServiceDialog:

                    xServiceType = xAddServiceDialog.getChild("type")
                    select_by_text(xServiceType, "WebDAV")

                    # First enter a full URL
                    xUrlEntry = xAddServiceDialog.getChild("url")
                    xUrlEntry.executeAction("TYPE", mkPropertyValues({"TEXT" : "https://nextcloud.example.com:440/remote.php/dav/files/username/"}))
                    self.assertEqual("https://nextcloud.example.com:440/remote.php/dav/files/username/", get_state_as_dict(xUrlEntry)["Text"])

                    # Then change secondary fields and check whether the URL field is updated
                    xHostEntry = xAddServiceDialog.getChild("host")
                    xHostEntry.executeAction("TYPE", mkPropertyValues({"KEYCODE":"CTRL+A"}))
                    xHostEntry.executeAction("TYPE", mkPropertyValues({"TEXT" : "localhost"}))
                    self.assertEqual("https://localhost:440/remote.php/dav/files/username/", get_state_as_dict(xUrlEntry)["Text"])

                    xSecureCheckBox = xAddServiceDialog.getChild("webdavs")
                    self.assertEqual("true", get_state_as_dict(xSecureCheckBox)["Selected"])
                    xSecureCheckBox.executeAction("CLICK", tuple())
                    self.assertEqual("http://localhost:440/remote.php/dav/files/username/", get_state_as_dict(xUrlEntry)["Text"])

                    xPortEntry = xAddServiceDialog.getChild("port")
                    self.assertEqual("440", get_state_as_dict(xPortEntry)["Text"])
                    xPortEntry.executeAction("UP", tuple())
                    self.assertEqual("http://localhost:441/remote.php/dav/files/username/", get_state_as_dict(xUrlEntry)["Text"])

                    xPathEntry = xAddServiceDialog.getChild("path")
                    self.assertEqual("/remote.php/dav/files/username/", get_state_as_dict(xPathEntry)["Text"])
                    xPathEntry.executeAction("TYPE", mkPropertyValues({"KEYCODE":"CTRL+A"}))
                    xPathEntry.executeAction("TYPE", mkPropertyValues({"TEXT" : "/some/other/path/otherusername/"}))
                    self.assertEqual("http://localhost:441/some/other/path/otherusername/", get_state_as_dict(xUrlEntry)["Text"])


    def test_typeURLContinuously(self):

        with self.ui_test.create_doc_in_start_center("writer"):

            with self.ui_test.execute_dialog_through_command(".uno:OpenRemote", close_button="cancel") as xRemoteFilesDialog:
                xManageServiceMenu = xRemoteFilesDialog.getChild("add_service_btn")

                with self.ui_test.execute_blocking_action(
                        xManageServiceMenu.executeAction,
                        args=('OPENFROMLIST', mkPropertyValues({"POS": "0"})),
                        close_button="cancel") as xAddServiceDialog:

                    # Select WebDAV service type
                    xServiceType = xAddServiceDialog.getChild("type")
                    select_by_text(xServiceType, "WebDAV")

                    # Start typing: not a valid URL at this point
                    xUrlEntry = xAddServiceDialog.getChild("url")
                    self.assertEqual("", get_state_as_dict(xUrlEntry)["Text"])
                    xUrlEntry.executeAction("TYPE", mkPropertyValues({"TEXT" : "https:/"}))

                    # Invalid URL means that the fields are set to their default values
                    xHostEntry = xAddServiceDialog.getChild("host")
                    self.assertEqual("", get_state_as_dict(xHostEntry)["Text"])

                    xPortEntry = xAddServiceDialog.getChild("port")
                    self.assertEqual("80", get_state_as_dict(xPortEntry)["Text"])

                    xSecureCheckBox = xAddServiceDialog.getChild("webdavs")
                    self.assertEqual("false", get_state_as_dict(xSecureCheckBox)["Selected"])

                    xNameEntry = xAddServiceDialog.getChild("name")
                    self.assertEqual("WebDAV", get_state_as_dict(xNameEntry)["Text"])

                    xPathEntry = xAddServiceDialog.getChild("path")
                    self.assertEqual("", get_state_as_dict(xPathEntry)["Text"])

                    # Continue typing: we have a valid URL at this point
                    xUrlEntry.executeAction("TYPE", mkPropertyValues({"TEXT" : "/n"}))
                    self.assertEqual("n", get_state_as_dict(xHostEntry)["Text"])
                    self.assertEqual("443", get_state_as_dict(xPortEntry)["Text"])
                    self.assertEqual("true", get_state_as_dict(xSecureCheckBox)["Selected"])
                    self.assertEqual("n", get_state_as_dict(xNameEntry)["Text"])
                    self.assertEqual("/", get_state_as_dict(xPathEntry)["Text"])

                    # Continue typing: we have an explicitly defined port
                    xUrlEntry.executeAction("TYPE", mkPropertyValues({"TEXT" : "extcloud.example.com:440"}))
                    self.assertEqual("nextcloud.example.com", get_state_as_dict(xHostEntry)["Text"])
                    self.assertEqual("440", get_state_as_dict(xPortEntry)["Text"])
                    self.assertEqual("true", get_state_as_dict(xSecureCheckBox)["Selected"])
                    self.assertEqual("nextcloud.example.com", get_state_as_dict(xNameEntry)["Text"])
                    self.assertEqual("/", get_state_as_dict(xPathEntry)["Text"])

                    # Continue typing: we have the beginning of the root path
                    xUrlEntry.executeAction("TYPE", mkPropertyValues({"TEXT" : "/remote.php/dav/f"}))
                    self.assertEqual("nextcloud.example.com", get_state_as_dict(xHostEntry)["Text"])
                    self.assertEqual("440", get_state_as_dict(xPortEntry)["Text"])
                    self.assertEqual("true", get_state_as_dict(xSecureCheckBox)["Selected"])
                    self.assertEqual("nextcloud.example.com", get_state_as_dict(xNameEntry)["Text"])
                    self.assertEqual("/remote.php/dav/f", get_state_as_dict(xPathEntry)["Text"])

                    # Finish entering the URL
                    xUrlEntry.executeAction("TYPE", mkPropertyValues({"TEXT" : "iles/username/"}))
                    self.assertEqual("nextcloud.example.com", get_state_as_dict(xHostEntry)["Text"])
                    self.assertEqual("440", get_state_as_dict(xPortEntry)["Text"])
                    self.assertEqual("true", get_state_as_dict(xSecureCheckBox)["Selected"])
                    self.assertEqual("nextcloud.example.com", get_state_as_dict(xNameEntry)["Text"])
                    self.assertEqual("/remote.php/dav/files/username/", get_state_as_dict(xPathEntry)["Text"])

    def test_enterSpecialURLs(self):

        with self.ui_test.create_doc_in_start_center("writer"):

            with self.ui_test.execute_dialog_through_command(".uno:OpenRemote", close_button="cancel") as xRemoteFilesDialog:
                xManageServiceMenu = xRemoteFilesDialog.getChild("add_service_btn")

                with self.ui_test.execute_blocking_action(
                        xManageServiceMenu.executeAction,
                        args=('OPENFROMLIST', mkPropertyValues({"POS": "0"})),
                        close_button="cancel") as xAddServiceDialog:

                    # Select WebDAV service type
                    xServiceType = xAddServiceDialog.getChild("type")
                    select_by_text(xServiceType, "WebDAV")

                    # We'll need to check the fields
                    xUrlEntry = xAddServiceDialog.getChild("url")
                    xHostEntry = xAddServiceDialog.getChild("host")
                    xPortEntry = xAddServiceDialog.getChild("port")
                    xSecureCheckBox = xAddServiceDialog.getChild("webdavs")
                    xNameEntry = xAddServiceDialog.getChild("name")
                    xPathEntry = xAddServiceDialog.getChild("path")

                    # Legacy Nextcloud path
                    xUrlEntry.executeAction("TYPE", mkPropertyValues({"KEYCODE":"CTRL+A"}))
                    xUrlEntry.executeAction("TYPE", mkPropertyValues({"TEXT" : "https://nextcloud.example.com/remote.php/webdav/"}))

                    self.assertEqual("nextcloud.example.com", get_state_as_dict(xHostEntry)["Text"])
                    self.assertEqual("443", get_state_as_dict(xPortEntry)["Text"])
                    self.assertEqual("true", get_state_as_dict(xSecureCheckBox)["Selected"])
                    self.assertEqual("nextcloud.example.com", get_state_as_dict(xNameEntry)["Text"])
                    self.assertEqual("/remote.php/webdav/", get_state_as_dict(xPathEntry)["Text"])

                    # Explicit default port
                    xUrlEntry.executeAction("TYPE", mkPropertyValues({"KEYCODE":"CTRL+A"}))
                    xUrlEntry.executeAction("TYPE", mkPropertyValues({"TEXT" : "https://nextcloud.example.com:443/remote.php/dav/files/username/"}))

                    self.assertEqual("nextcloud.example.com", get_state_as_dict(xHostEntry)["Text"])
                    self.assertEqual("443", get_state_as_dict(xPortEntry)["Text"])
                    self.assertEqual("true", get_state_as_dict(xSecureCheckBox)["Selected"])
                    self.assertEqual("nextcloud.example.com", get_state_as_dict(xNameEntry)["Text"])
                    self.assertEqual("/remote.php/dav/files/username/", get_state_as_dict(xPathEntry)["Text"])

                    # IP address as host
                    xUrlEntry.executeAction("TYPE", mkPropertyValues({"KEYCODE":"CTRL+A"}))
                    xUrlEntry.executeAction("TYPE", mkPropertyValues({"TEXT" : "https://10.0.0.5/remote.php/dav/files/username/"}))

                    self.assertEqual("10.0.0.5", get_state_as_dict(xHostEntry)["Text"])
                    self.assertEqual("443", get_state_as_dict(xPortEntry)["Text"])
                    self.assertEqual("true", get_state_as_dict(xSecureCheckBox)["Selected"])
                    self.assertEqual("10.0.0.5", get_state_as_dict(xNameEntry)["Text"])
                    self.assertEqual("/remote.php/dav/files/username/", get_state_as_dict(xPathEntry)["Text"])

                    # Uppercase letters in the URL scheme
                    xUrlEntry.executeAction("TYPE", mkPropertyValues({"KEYCODE":"CTRL+A"}))
                    xUrlEntry.executeAction("TYPE", mkPropertyValues({"TEXT" : "HTTPS://nextcloud.example.com/remote.php/dav/files/username/"}))

                    self.assertEqual("nextcloud.example.com", get_state_as_dict(xHostEntry)["Text"])
                    self.assertEqual("443", get_state_as_dict(xPortEntry)["Text"])
                    self.assertEqual("true", get_state_as_dict(xSecureCheckBox)["Selected"])
                    self.assertEqual("nextcloud.example.com", get_state_as_dict(xNameEntry)["Text"])
                    self.assertEqual("/remote.php/dav/files/username/", get_state_as_dict(xPathEntry)["Text"])

    def test_enterInvalidUrl(self):

        with self.ui_test.create_doc_in_start_center("writer"):

            with self.ui_test.execute_dialog_through_command(".uno:OpenRemote", close_button="cancel") as xRemoteFilesDialog:
                xManageServiceMenu = xRemoteFilesDialog.getChild("add_service_btn")

                with self.ui_test.execute_blocking_action(
                        xManageServiceMenu.executeAction,
                        args=('OPENFROMLIST', mkPropertyValues({"POS": "0"})),
                        close_button="cancel") as xAddServiceDialog:

                    # Select WebDAV service type
                    xServiceType = xAddServiceDialog.getChild("type")
                    select_by_text(xServiceType, "WebDAV")

                    # OK button is disabled by default because no valid data has been entered yet
                    xOkButton = xAddServiceDialog.getChild("ok")
                    self.assertEqual("false", get_state_as_dict(xOkButton)["Enabled"])

                    # Enter a valid URL first -> OK button becomes active
                    xUrlEntry = xAddServiceDialog.getChild("url")
                    xUrlEntry.executeAction("TYPE", mkPropertyValues({"TEXT" : "https://nextcloud.example.com/remote.php/dav/files/username/"}))
                    self.assertEqual("true", get_state_as_dict(xOkButton)["Enabled"])

                    # Enter an invalid (unsupported) WebDAV URL
                    xUrlEntry = xAddServiceDialog.getChild("url")
                    xUrlEntry.executeAction("TYPE", mkPropertyValues({"KEYCODE":"CTRL+A"}))
                    xUrlEntry.executeAction("TYPE", mkPropertyValues({"TEXT" : "webdavs://nextcloud.example.com/remote.php/dav/files/username/"}))

                    # Invalid URL means that the fields are set to their default values
                    xHostEntry = xAddServiceDialog.getChild("host")
                    self.assertEqual("", get_state_as_dict(xHostEntry)["Text"])

                    xPortEntry = xAddServiceDialog.getChild("port")
                    self.assertEqual("80", get_state_as_dict(xPortEntry)["Text"])

                    xSecureCheckBox = xAddServiceDialog.getChild("webdavs")
                    self.assertEqual("false", get_state_as_dict(xSecureCheckBox)["Selected"])

                    xNameEntry = xAddServiceDialog.getChild("name")
                    self.assertEqual("WebDAV", get_state_as_dict(xNameEntry)["Text"])

                    xPathEntry = xAddServiceDialog.getChild("path")
                    self.assertEqual("", get_state_as_dict(xPathEntry)["Text"])

                    # OK button is disabled again
                    self.assertEqual("false", get_state_as_dict(xOkButton)["Enabled"])

    # tdf#145197: Remote open/save services always show unnecessary "share" field (only on Windows)
    def test_shareEntryVisibility(self):

            with self.ui_test.execute_dialog_through_command(".uno:OpenRemote", close_button="cancel") as xRemoteFilesDialog:
                xManageServiceMenu = xRemoteFilesDialog.getChild("add_service_btn")

                with self.ui_test.execute_blocking_action(
                        xManageServiceMenu.executeAction,
                        args=('OPENFROMLIST', mkPropertyValues({"POS": "0"})),
                        close_button="cancel") as xAddServiceDialog:

                    # Hidden by default
                    xShareEntry = xAddServiceDialog.getChild("share")
                    self.assertEqual("false", get_state_as_dict(xShareEntry)["Visible"])

                    xShareLabel = xAddServiceDialog.getChild("shareLabel")
                    self.assertEqual("false", get_state_as_dict(xShareLabel)["Visible"])

                    # Visible for Windows Share service type
                    xServiceType = xAddServiceDialog.getChild("type")
                    if platform.system() != "Windows": # Windows Share service type is not available on Windows
                        select_by_text(xServiceType, "Windows Share")

                        self.assertEqual("true", get_state_as_dict(xShareEntry)["Visible"])
                        self.assertEqual("true", get_state_as_dict(xShareLabel)["Visible"])

                    # Hidden for WebDAV service type
                    select_by_text(xServiceType, "WebDAV")

                    self.assertEqual("false", get_state_as_dict(xShareEntry)["Visible"])
                    self.assertEqual("false", get_state_as_dict(xShareLabel)["Visible"])


# vim: set shiftwidth=4 softtabstop=4 expandtab:
