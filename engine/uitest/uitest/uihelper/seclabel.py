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

"""Helpers for tests that change the security label of a document through its dialog."""

import os
from contextlib import contextmanager

import uno

from uitest.uihelper.common import select_by_text

# Two classifications and one category that no label needs, so a label needs only its
# classification.
POLICY = ('<?xml version="1.0" encoding="utf-8"?>'
          '<spif:SPIF xmlns:spif="http://www.xmlspif.org/spif" schemaVersion="1.0" version="1">'
          '<spif:securityPolicyId name="Undo Policy" id="1.2.3.5" />'
          '<spif:securityClassifications>'
          '<spif:securityClassification name="OFFICIAL" lacv="1" hierarchy="1" obsolete="false" />'
          '<spif:securityClassification name="SECRET" lacv="2" hierarchy="2" obsolete="false" />'
          '</spif:securityClassifications>'
          '<spif:securityCategoryTagSets>'
          '<spif:securityCategoryTagSet name="Tags" id="1.2.3.5.0">'
          '<spif:securityCategoryTag name="Group 1" tagType="enumerated" enumType="permissive" '
          'singleSelection="false">'
          '<spif:tagCategory name="G1C1" lacv="1" obsolete="false" />'
          '</spif:securityCategoryTag>'
          '</spif:securityCategoryTagSet>'
          '</spif:securityCategoryTagSets>'
          '</spif:SPIF>')


@contextmanager
def provisioned_policy(xContext, policy=POLICY):
    """Provisions policy in the user profile, where the dialog loads policies from, for the
    duration of the with block."""
    substitution = xContext.ServiceManager.createInstanceWithContext(
        "com.sun.star.util.PathSubstitution", xContext)
    directory = os.path.join(
        uno.fileUrlToSystemPath(substitution.substituteVariables("$(user)", True)), "spif")
    os.makedirs(directory, exist_ok=True)
    path = os.path.join(directory, "policy.xml")
    with open(path, "w", encoding="utf-8") as policy_file:
        policy_file.write(policy)
    try:
        yield
    finally:
        os.remove(path)


def label_part_count(document):
    """The number of customXml parts in the InteropGrabBag of document."""
    for prop in document.InteropGrabBag:
        if prop.Name == "OOXCustomXml":
            return len(prop.Value)
    return 0


def check_undo_and_redo(test, document, read_marking):
    """Applies, changes and removes a label through the dialog, with the policy POLICY
    provisioned, and checks after each change, its undo and its redo that the marking which
    read_marking returns and the customXml part of the label follow."""

    def state():
        return read_marking(), label_part_count(document)

    def change(classification):
        if classification:
            with test.ui_test.execute_dialog_through_command(
                    ".uno:SecurityLabel", close_button="ok") as dialog:
                select_by_text(dialog.getChild("classification"), classification)
        else:
            with test.ui_test.execute_dialog_through_command(
                    ".uno:SecurityLabel", close_button="remove"):
                pass
        return state()

    def undo_and_redo(before, after):
        test.xUITest.executeCommand(".uno:Undo")
        test.assertEqual(before, state())
        test.xUITest.executeCommand(".uno:Redo")
        test.assertEqual(after, state())

    unlabelled = state()
    official = change("OFFICIAL")
    test.assertIn("OFFICIAL", official[0])
    test.assertEqual(unlabelled[1] + 1, official[1])
    undo_and_redo(unlabelled, official)

    secret = change("SECRET")
    test.assertIn("SECRET", secret[0])
    test.assertNotIn("OFFICIAL", secret[0])
    test.assertEqual(official[1], secret[1])
    undo_and_redo(official, secret)

    removed = change(None)
    test.assertNotIn("SECRET", removed[0])
    test.assertEqual(unlabelled[1], removed[1])
    undo_and_redo(secret, removed)

# vim: set shiftwidth=4 softtabstop=4 expandtab:
