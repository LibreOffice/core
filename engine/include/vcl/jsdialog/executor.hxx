/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <vcl/dllapi.h>
#include <vcl/uitest/uiobject.hxx>
#include <vcl/weld.hxx>
#include <unordered_map>

class KitTrigger
{
public:
    static void trigger_changed(weld::TextView& rView) { rView.signal_changed(); }

    static void trigger_focus_in(weld::Widget& rWidget) { rWidget.signal_focus_in(); }

    static void trigger_focus_out(weld::Widget& rWidget) { rWidget.signal_focus_out(); }

    static void trigger_changed(weld::Entry& rEdit) { rEdit.signal_changed(); }

    static void trigger_activated(weld::Entry& rEdit) { rEdit.signal_activated(); }

    static void trigger_changed(weld::ComboBox& rComboBox) { rComboBox.signal_changed(); }

    static bool trigger_entry_activate(weld::ComboBox& rComboBox)
    {
        return rComboBox.m_aEntryActivateHdl.Call(rComboBox);
    }

    static void trigger_changed(weld::TreeView& rTreeView) { rTreeView.signal_selection_changed(); }

    static void trigger_editing_done(weld::TreeView& rTreeView,
                                     const weld::TreeView::iter_string& rIterText)
    {
        rTreeView.signal_editing_done(rIterText);
    }

    static void trigger_changed(weld::IconView& rIconView) { rIconView.signal_selection_changed(); }

    static void trigger_top_row_scrolled(weld::IconView& rIconView, int nLastPos)
    {
        rIconView.signal_top_row_scrolled(nLastPos);
    }

    static void trigger_scrollv(weld::ScrolledWindow& rScrolledWindow)
    {
        rScrolledWindow.signal_vadjustment_value_changed();
    }

    static void trigger_scrollh(weld::ScrolledWindow& rScrolledWindow)
    {
        rScrolledWindow.signal_hadjustment_value_changed();
    }

    static void trigger_toggled(weld::Toggleable& rButton) { rButton.signal_toggled(); }

    static void trigger_row_activated(weld::TreeView& rTreeView)
    {
        rTreeView.signal_row_activated();
    }

    static void trigger_popup_menu(weld::TreeView& rTreeView, const CommandEvent& rCommand)
    {
        rTreeView.signal_popup_menu(rCommand);
    }

    static void trigger_column_clicked(weld::TreeView& rTreeView, int nColumn)
    {
        rTreeView.signal_column_clicked(nColumn);
    }

    static void trigger_header_name_changed(weld::TreeView& rTreeView, int nColumn,
                                            const OUString& rName)
    {
        rTreeView.signal_header_name_changed(nColumn, rName);
    }

    static void trigger_activated(weld::Menu& rMenu, const OUString& rIdent)
    {
        rMenu.signal_activate(rIdent);
    }

    static void trigger_item_activated(weld::IconView& rIconView)
    {
        rIconView.signal_item_activated();
    }

    static void trigger_clicked(weld::Toolbar& rToolbar, const OUString& rIdent)
    {
        rToolbar.signal_clicked(rIdent);
    }

    static void trigger_clicked(weld::Button& rButton) { rButton.signal_clicked(); }

    static void trigger_click(weld::DrawingArea& rDrawingArea, const Point& rPos)
    {
        rDrawingArea.click(rPos);
    }

    static void trigger_dblclick(weld::DrawingArea& rDrawingArea, const Point& rPos)
    {
        rDrawingArea.dblclick(rPos);
    }

    static void trigger_mouse_up(weld::DrawingArea& rDrawingArea, const Point& rPos)
    {
        rDrawingArea.mouse_up(rPos);
    }

    static void trigger_mouse_down(weld::DrawingArea& rDrawingArea, const Point& rPos)
    {
        rDrawingArea.mouse_down(rPos);
    }

    static void trigger_mouse_move(weld::DrawingArea& rDrawingArea, const Point& rPos)
    {
        rDrawingArea.mouse_move(rPos);
    }

    static void trigger_mouse_press(weld::IconView& rIconView, const MouseEvent& rEvent)
    {
        rIconView.signal_mouse_press(rEvent);
    }

    static void trigger_selected(weld::MenuButton& rButton, const OUString& rIdent)
    {
        rButton.signal_selected(rIdent);
    }

    static void trigger_selected(weld::Calendar& rCalendar) { rCalendar.signal_selected(); }

    static void trigger_activated(weld::Calendar& rCalendar) { rCalendar.signal_activated(); }

    static void trigger_value_changed(weld::SpinButton& rSpinButton)
    {
        rSpinButton.signal_value_changed();
    }

    static void trigger_value_changed(weld::FormattedSpinButton& rSpinButton)
    {
        rSpinButton.signal_value_changed();
    }

    static void trigger_value_changed(weld::Scale& rScale) { rScale.signal_value_changed(); }

    static void trigger_closed(weld::Popover& rPopover) { rPopover.popdown(); }

    /// returns true when the widget's owner handled the key
    static bool trigger_key_press(const weld::Widget& rWidget, const KeyEvent& rEvent)
    {
        return rWidget.m_aKeyPressHdl.Call(rEvent);
    }

    static void trigger_key_release(const weld::Widget& rWidget, const KeyEvent& rEvent)
    {
        rWidget.m_aKeyReleaseHdl.Call(rEvent);
    }

    static void command(const weld::DrawingArea& rArea, const CommandEvent& rCmd)
    {
        rArea.m_aCommandHdl.Call(rCmd);
    }

    static void enter_page(const weld::Notebook& rNotebook, const OUString& rPage)
    {
        rNotebook.m_aEnterPageHdl.Call(rPage);
    }

    static void leave_page(const weld::Notebook& rNotebook, const OUString& rPage)
    {
        rNotebook.m_aLeavePageHdl.Call(rPage);
    }

    static bool activate_link(weld::LinkButton& rLinkButton)
    {
        return rLinkButton.signal_activate_link();
    }
};

namespace jsdialog
{
// type used to store key-value pairs to put in the generated messages
typedef std::unordered_map<OString, OUString> ActionDataMap;

VCL_DLLPUBLIC void SendNavigatorForView(const sal_uInt64 nShellId);
VCL_DLLPUBLIC void SendSidebarForView(const sal_uInt64 nShellId);
VCL_DLLPUBLIC void SendQuickFindForView(const sal_uInt64 nShellId);

/// execute action on a widget
VCL_DLLPUBLIC bool ExecuteAction(const OUString& nWindowId, const OUString& rWidget,
                                 const StringMap& rData);
/// send full update message to the client
VCL_DLLPUBLIC void SendFullUpdate(const OUString& nWindowId, const OUString& rWidget);
/// send full update for the dialog that contains the given widget
VCL_DLLPUBLIC void SendFullUpdate(weld::Widget& rWidget);
/// send action message to the client
VCL_DLLPUBLIC void SendAction(const OUString& nWindowId, const OUString& rWidget,
                              std::unique_ptr<ActionDataMap> pData);
/// send action to a custom (JSDialog) tree view, resolving the window itself
VCL_DLLPUBLIC void SendAction(weld::TreeView& rTreeView,
                              std::unique_ptr<ActionDataMap> pData);
VCL_DLLPUBLIC StringMap jsonToStringMap(const char* pJSON);
/// Drops the messages that every dialog, bar and panel has queued and not yet sent. A message
/// queued afterwards is sent as usual. The SolarMutex must be held.
VCL_DLLPUBLIC void DiscardQueuedMessages();
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
