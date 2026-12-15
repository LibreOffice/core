/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <jsdialog/jsdialogregister.hxx>
#include <jsdialog/jsdialogmessages.hxx>

#include <utility>
#include <vcl/weld.hxx>
#include <vcl/virdev.hxx>
#include <salvtables.hxx>
#include <vcl/toolkit/button.hxx>
#include <vcl/toolkit/fmtfield.hxx>
#include <vcl/toolkit/prgsbar.hxx>

#include <comphelper/compbase.hxx>

#include <list>
#include <mutex>

#define ACTION_TYPE "action_type"
#define PARENT_ID "parent_id"
#define WINDOW_ID "id"
#define CLOSE_ID "close_id"
#define MENU_PTR "menu_ptr"
#define NEW_ID "new_id"

class JSDialogSender
{
    std::unique_ptr<JSDialogNotifyIdle> mpIdleNotify;

    void ImplDestroy();

protected:
    bool m_bCanClose; // specifies if can send a close message

public:
    JSDialogSender()
        : m_bCanClose(true)
    {
    }
    JSDialogSender(const VclPtr<vcl::Window>& aNotifierWindow,
                   const VclPtr<vcl::Window>& aContentWindow, const OUString& sTypeOfJSON)
        : m_bCanClose(true)
    {
        initializeSender(aNotifierWindow, aContentWindow, sTypeOfJSON);
    }

    virtual ~JSDialogSender();

    void sendFullUpdate(bool bForce = false);
    void sendClose();
    void sendUpdate(const VclPtr<vcl::Window>& pWindow, bool bForce = false);
    void sendRedraw(const VclPtr<vcl::Window>& pWindow);
    void sendAction(const VclPtr<vcl::Window>& pWindow,
                    std::unique_ptr<jsdialog::ActionDataMap> pData);
    void sendPopup(const VclPtr<vcl::Window>& pWindow, const OUString& sParentId,
                   const OUString& sCloseId);
    void sendMenu(const VclPtr<PopupMenu>& pMenu, const OUString& sParentId,
                  const OUString& sCloseId, vcl::KitWindowId nMenuId);
    void sendClosePopup(vcl::KitWindowId nWindowId);
    virtual void renameWidget(const OUString& rOldName, const OUString& rNewName);
    void flush() { mpIdleNotify->Invoke(); }

protected:
    void initializeSender(const VclPtr<vcl::Window>& rNotifierWindow,
                          const VclPtr<vcl::Window>& rContentWindow, const OUString& rTypeOfJSON)
    {
        mpIdleNotify.reset(new JSDialogNotifyIdle(rNotifierWindow, rContentWindow, rTypeOfJSON));
    }
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
