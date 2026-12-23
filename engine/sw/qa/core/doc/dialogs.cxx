/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <swtiledrenderingtest.hxx>

#include <algorithm>
#include <vector>

#include <sfx2/dispatch.hxx>
#include <sfx2/sfxsids.hrc>
#include <sfx2/viewfrm.hxx>
#include <svl/PasswordHelper.hxx>
#include <svl/eitem.hxx>
#include <svl/intitem.hxx>
#include <svl/stritem.hxx>
#include <vcl/jsdialog/executor.hxx>
#include <vcl/scheduler.hxx>
#include <vcl/svapp.hxx>
#include <vcl/window.hxx>

#include <IDocumentRedlineAccess.hxx>
#include <cmdid.h>
#include <docsh.hxx>
#include <swtestviewcallback.hxx>
#include <unotxdoc.hxx>
#include <view.hxx>
#include <wrtsh.hxx>

namespace
{
/// The Kit ids of the dialogs that are open.
std::vector<OUString> getOpenDialogIds()
{
    std::vector<OUString> aIds;
    for (vcl::Window* pWindow = Application::GetFirstTopLevelWindow(); pWindow;
         pWindow = Application::GetNextTopLevelWindow(pWindow))
    {
        vcl::Window* pDialog = pWindow->GetWindow(GetWindowType::Client);
        if (pDialog && pDialog->IsDialog())
            aIds.push_back(OUString::number(pDialog->GetKitWindowId()));
    }
    return aIds;
}

/// Cancels a dialog, the way the client does when the user closes it.
void cancelDialog(const OUString& rId)
{
    StringMap aClose{ { u"type"_ustr, u"dialog"_ustr }, { u"cmd"_ustr, u"close"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(rId, u"__DIALOG__"_ustr, aClose));
    Scheduler::ProcessEventsToIdle();
}

// The dialog of a style has a button that opens the same dialog for its parent style.
CPPUNIT_TEST_FIXTURE(SwTiledRenderingTest, testEditParentStyleKeepsStyleDialog)
{
    // Given the dialog of the Heading 1 style,
    createDoc();
    SwTestViewCallback aView;
    SfxStringItem aStyle(SID_STYLE_EDIT, u"Heading 1"_ustr);
    SfxUInt16Item aFamily(SID_STYLE_FAMILY, static_cast<sal_uInt16>(SfxStyleFamily::Para));
    getSwDocShell()->GetView()->GetViewFrame().GetDispatcher()->ExecuteList(
        SID_STYLE_EDIT, SfxCallMode::SYNCHRON, { &aStyle, &aFamily });
    Scheduler::ProcessEventsToIdle();
    std::vector<OUString> aIds = getOpenDialogIds();
    CPPUNIT_ASSERT_EQUAL(size_t(1), aIds.size());
    const OUString sFirstId = aIds[0];

    // when Edit Style is clicked next to the parent style,
    StringMap aClick{ { u"type"_ustr, u"pushbutton"_ustr }, { u"cmd"_ustr, u"click"_ustr } };
    CPPUNIT_ASSERT(jsdialog::ExecuteAction(sFirstId, u"editlinkstyle"_ustr, aClick));
    Scheduler::ProcessEventsToIdle();

    // then both dialogs are open. Without the fix in place, the new one cancelled the first one,
    // with the changes made there.
    aIds = getOpenDialogIds();
    CPPUNIT_ASSERT_EQUAL(size_t(2), aIds.size());
    auto it = std::find(aIds.begin(), aIds.end(), sFirstId);
    CPPUNIT_ASSERT(it != aIds.end());
    aIds.erase(it);

    // When the new one is cancelled, then the first one stays open.
    cancelDialog(aIds[0]);
    aIds = getOpenDialogIds();
    CPPUNIT_ASSERT_EQUAL(size_t(1), aIds.size());
    CPPUNIT_ASSERT_EQUAL(sFirstId, aIds[0]);
    cancelDialog(sFirstId);
    CPPUNIT_ASSERT(getOpenDialogIds().empty());
}
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
