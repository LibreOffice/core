# -*- tab-width: 4; indent-tabs-mode: nil; py-indent-offset: 4 -*-
#
# This file is part of the Collabora Office project.
#
# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at http://mozilla.org/MPL/2.0/.
#
from uitest.framework import UITestCase
from uitest.uihelper.common import get_state_as_dict, get_url_for_data_file, select_by_text
from uitest.uihelper.seclabel import POLICY, check_undo_and_redo, provisioned_policy


def make_policy(name, group_sizes):
    """A SPIF policy with one classification and a category group per size, named "Group 1"
    onwards, each with that many categories."""
    tags = []
    for group, size in enumerate(group_sizes, start=1):
        categories = "".join(
            '<spif:tagCategory name="G{0}C{1}" lacv="{1}" obsolete="false" />'.format(group, category)
            for category in range(1, size + 1))
        tags.append('<spif:securityCategoryTag name="Group {0}" tagType="enumerated" '
                    'enumType="permissive" singleSelection="false">{1}'
                    '</spif:securityCategoryTag>'.format(group, categories))

    return ('<?xml version="1.0" encoding="utf-8"?>'
            '<spif:SPIF xmlns:spif="http://www.xmlspif.org/spif" schemaVersion="1.0" version="1">'
            '<spif:securityPolicyId name="{0}" id="1.2.3.4" />'
            '<spif:securityClassifications>'
            '<spif:securityClassification name="OFFICIAL" lacv="1" hierarchy="1" obsolete="false" />'
            '</spif:securityClassifications>'
            '<spif:securityCategoryTagSets>'
            '<spif:securityCategoryTagSet name="Tags" id="1.2.3.4.0">{1}</spif:securityCategoryTagSet>'
            '</spif:securityCategoryTagSets>'
            '</spif:SPIF>').format(name, "".join(tags))


class securityLabelDialog(UITestCase):

    def open_dialog_and_read_error(self, policy, name):
        """Opens the dialog on an OOXML document with only the given policy provisioned, checks
        that the policy with the given name is the active one, chooses its classification, and
        returns whether the error about what the dialog cannot show is visible, and its text."""
        with provisioned_policy(self.xContext, policy):
            with self.ui_test.load_file(get_url_for_data_file("date_picker.docx")):
                with self.ui_test.execute_dialog_through_command(
                        ".uno:SecurityLabel", close_button="cancel") as xDialog:
                    self.assertEqual(
                        name, get_state_as_dict(xDialog.getChild("policy"))["SelectEntryText"])
                    select_by_text(xDialog.getChild("classification"), "OFFICIAL")
                    state = get_state_as_dict(xDialog.getChild("seclabeloverflow"))
                    return state["Visible"] == "true", state["Text"]

    def test_policy_that_fits_shows_no_error(self):
        visible, _ = self.open_dialog_and_read_error(
            make_policy("Small Policy", [2, 3]), "Small Policy")
        self.assertFalse(visible)

    def test_policy_too_big_names_what_is_not_shown(self):
        # Eleven groups, one more than the dialog has room for, and a first group with two
        # categories more than a group can show.
        visible, text = self.open_dialog_and_read_error(
            make_policy("Big Policy", [302] + [1] * 10), "Big Policy")
        self.assertTrue(visible)
        self.assertEqual(
            "Policy 'Big Policy' has 11 category groups, but this dialog can show only 10. "
            "Not shown: 'Group 11'.\n"
            "Category group 'Group 1' has 302 categories, but this dialog can show only 300. "
            "The other 2 are not shown.", text)

    def test_classification_change_keeps_ticked_categories(self):
        # The dialog is shown, so its checkboxes have mnemonics in their labels, which the
        # rebuild for another classification must not take for the category names. A second
        # category, which is not ticked, must stay so.
        category = '<spif:tagCategory name="G1C1" lacv="1" obsolete="false" />'
        policy = POLICY.replace(
            category, category + '<spif:tagCategory name="G1C2" lacv="2" obsolete="false" />')
        self.assertNotEqual(POLICY, policy)
        with provisioned_policy(self.xContext, policy):
            with self.ui_test.load_file(get_url_for_data_file("date_picker.docx")):
                with self.ui_test.execute_dialog_through_command(
                        ".uno:SecurityLabel", close_button="cancel") as xDialog:
                    select_by_text(xDialog.getChild("classification"), "OFFICIAL")
                    xTicked = xDialog.getChild("g0c0")
                    xUnticked = xDialog.getChild("g0c1")
                    xTicked.executeAction("CLICK", tuple())
                    self.assertEqual("true", get_state_as_dict(xTicked)["Selected"])
                    self.assertEqual("false", get_state_as_dict(xUnticked)["Selected"])
                    select_by_text(xDialog.getChild("classification"), "SECRET")
                    self.assertEqual("true", get_state_as_dict(xTicked)["Selected"])
                    self.assertEqual("false", get_state_as_dict(xUnticked)["Selected"])

    def test_reopened_label_ticks_only_its_own_categories(self):
        # Both groups have a category named C1. A label with C1 of the first group must not
        # tick C1 of the second when the dialog opens again.
        tag = ('<spif:securityCategoryTag name="Group {0}" tagType="enumerated" '
               'enumType="permissive" singleSelection="false">'
               '<spif:tagCategory name="C1" lacv="1" obsolete="false" />'
               '</spif:securityCategoryTag>')
        policy = POLICY.replace(
            tag.format(1).replace('name="C1"', 'name="G1C1"'), tag.format(1) + tag.format(2))
        self.assertNotEqual(POLICY, policy)
        with provisioned_policy(self.xContext, policy):
            with self.ui_test.load_file(get_url_for_data_file("date_picker.docx")):
                with self.ui_test.execute_dialog_through_command(
                        ".uno:SecurityLabel", close_button="ok") as xDialog:
                    select_by_text(xDialog.getChild("classification"), "OFFICIAL")
                    xDialog.getChild("g0c0").executeAction("CLICK", tuple())
                with self.ui_test.execute_dialog_through_command(
                        ".uno:SecurityLabel", close_button="cancel") as xDialog:
                    xFirst = xDialog.getChild("g0c0")
                    xSecond = xDialog.getChild("g1c0")
                    self.assertEqual("true", get_state_as_dict(xFirst)["Selected"])
                    self.assertEqual("false", get_state_as_dict(xSecond)["Selected"])

    def test_undo_and_redo_of_label_changes(self):
        def header_text(document):
            styles = document.StyleFamilies.PageStyles
            return "\n".join(
                styles.getByName(name).HeaderText.String for name in styles.ElementNames
                if styles.getByName(name).isInUse() and styles.getByName(name).HeaderIsOn)

        with provisioned_policy(self.xContext):
            with self.ui_test.load_file(get_url_for_data_file("date_picker.docx")) as document:
                # The page styles have a header and a footer before the first label. The undo of
                # a label that switched a header on deletes that header and clears redo.
                styles = document.StyleFamilies.PageStyles
                for name in styles.ElementNames:
                    if styles.getByName(name).isInUse():
                        styles.getByName(name).HeaderIsOn = True
                        styles.getByName(name).FooterIsOn = True
                check_undo_and_redo(self, document, lambda: header_text(document))

# vim: set shiftwidth=4 softtabstop=4 expandtab:
