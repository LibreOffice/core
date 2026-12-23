/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <jsdialog/jsdialogsender.hxx>
#include <COKit/COKitTypes.hxx>
#include <comphelper/diagnose_ex.hxx>
#include <tools/debug.hxx>
#include <tools/json_writer.hxx>
#include <customwidget.hxx>
#include <o3tl/string_view.hxx>
#include <vcl/dockwin.hxx>
#include <vcl/toolkit/dialog.hxx>

#include <unordered_set>
#include <vector>

namespace
{
/// Every JSDialogNotifyIdle that exists. The set is allocated once and never freed, so an idle
/// destroyed during exit still finds it.
struct LiveNotifyIdles
{
    std::mutex maMutex;
    std::unordered_set<JSDialogNotifyIdle*> maIdles;
};

LiveNotifyIdles& GetLiveNotifyIdles()
{
    static LiveNotifyIdles* pLiveNotifyIdles = new LiveNotifyIdles;
    return *pLiveNotifyIdles;
}
}

JSDialogNotifyIdle::JSDialogNotifyIdle(VclPtr<vcl::Window> aNotifierWindow,
                                       VclPtr<vcl::Window> aContentWindow,
                                       const OUString& sTypeOfJSON)
    : Idle("JSDialog notify")
    , m_aNotifierWindow(std::move(aNotifierWindow))
    , m_aContentWindow(std::move(aContentWindow))
    , m_sTypeOfJSON(sTypeOfJSON)
    , m_bForce(false)
{
    SetPriority(TaskPriority::POST_PAINT);

    LiveNotifyIdles& rLiveNotifyIdles = GetLiveNotifyIdles();
    std::scoped_lock aGuard(rLiveNotifyIdles.maMutex);
    rLiveNotifyIdles.maIdles.insert(this);
}

JSDialogNotifyIdle::~JSDialogNotifyIdle()
{
    LiveNotifyIdles& rLiveNotifyIdles = GetLiveNotifyIdles();
    std::scoped_lock aGuard(rLiveNotifyIdles.maMutex);
    rLiveNotifyIdles.maIdles.erase(this);
}

void JSDialogNotifyIdle::forceUpdate() { m_bForce = true; }

void JSDialogNotifyIdle::send(const OString& sMsg)
{
    if (!m_aNotifierWindow)
    {
        return;
    }

    // An empty message has nothing to send, and a forced send stays pending for the next one.
    if (sMsg.isEmpty())
        return;

    const vcl::ICOKitNotifier* pNotifier = m_aNotifierWindow->GetKitNotifier();
    if (!pNotifier || !pNotifier->acceptsViewCallback(COKitCallbackType::JSDIALOG))
        return;

    if (m_bForce || sMsg != m_LastNotificationMessage)
    {
        m_bForce = false;
        m_LastNotificationMessage = sMsg;
        pNotifier->viewCallback(COKitCallbackType::JSDIALOG, m_LastNotificationMessage);
    }
}

template <class VclType>
void JSDialogNotifyIdle::sendMessage(const jsdialog::MessageType eType,
                                     const VclPtr<VclType>& pTarget,
                                     std::unique_ptr<jsdialog::ActionDataMap> pData)
{
    std::scoped_lock aGuard(m_aQueueMutex);

    JSDialogMessageInfo aMessage(eType, pTarget, std::move(pData));

    const vcl::Window* pDumpedWindow = nullptr;
    if (eType == jsdialog::MessageType::FullUpdate)
        pDumpedWindow = m_aContentWindow.get();
    else if (eType == jsdialog::MessageType::Popup)
        pDumpedWindow = aMessage.m_pWindow.get();

    // we want only the latest update of same type
    auto it = m_aMessageQueue.begin();
    const VclReferenceBase* pRawTarget = static_cast<VclReferenceBase*>(pTarget);

    while (it != m_aMessageQueue.end())
    {
        const VclReferenceBase* pRawWindow = static_cast<VclReferenceBase*>(it->m_pWindow.get());
        const VclReferenceBase* pRawMenu = it->m_pMenu.get();

        if (it->m_eType == eType && (pRawWindow == pRawTarget || pRawMenu == pRawTarget))
        {
            // actions should be always sent, eg. rendering of custom entries in combobox
            if (eType == jsdialog::MessageType::Action)
            {
                it++;
                continue;
            }
            it = m_aMessageQueue.erase(it);
        }
        else if (pDumpedWindow && isCarriedByDumpOf(*it, *pDumpedWindow))
            it = m_aMessageQueue.erase(it);
        else
            it++;
    }

    m_aMessageQueue.push_back(aMessage);
}

// A message that dumps rWindow carries the state of a widget update or a redraw of a widget
// inside that window, too.
bool JSDialogNotifyIdle::isCarriedByDumpOf(const JSDialogMessageInfo& rMessage,
                                           const vcl::Window& rWindow)
{
    if (rMessage.m_eType != jsdialog::MessageType::WidgetUpdate
        && rMessage.m_eType != jsdialog::MessageType::Redraw)
        return false;

    if (!rMessage.m_pWindow || rMessage.m_pWindow->isDisposed() || rWindow.isDisposed())
        return false;

    return rWindow.IsWindowOrChild(rMessage.m_pWindow);
}

void JSDialogNotifyIdle::takeCarriedByDumpOf(const vcl::Window& rWindow,
                                             std::deque<JSDialogMessageInfo>& rTaken)
{
    std::scoped_lock aGuard(m_aQueueMutex);

    auto it = m_aMessageQueue.begin();
    while (it != m_aMessageQueue.end())
    {
        // A full update queued here dumps rWindow too.
        if (it->m_eType == jsdialog::MessageType::FullUpdate || isCarriedByDumpOf(*it, rWindow))
        {
            rTaken.push_back(*it);
            it = m_aMessageQueue.erase(it);
        }
        else
            it++;
    }
}

void JSDialogNotifyIdle::dropUpdatesCarriedByFullUpdate()
{
    DBG_TESTSOLARMUTEX();

    // The full update of a dialog dumps its content window. Every builder of the dialog has a
    // notify idle with the same content window.
    if (m_sTypeOfJSON != "dialog" || !m_aContentWindow || m_aContentWindow->isDisposed())
        return;

    // As in jsdialog::DiscardQueuedMessages, the idles are listed with the set locked, and the
    // dropped messages are released once all are taken.
    std::vector<JSDialogNotifyIdle*> aIdles;
    {
        LiveNotifyIdles& rLiveNotifyIdles = GetLiveNotifyIdles();
        std::scoped_lock aGuard(rLiveNotifyIdles.maMutex);
        aIdles.assign(rLiveNotifyIdles.maIdles.begin(), rLiveNotifyIdles.maIdles.end());
    }

    std::deque<JSDialogMessageInfo> aDropped;
    for (JSDialogNotifyIdle* pIdle : aIdles)
    {
        if (pIdle != this && pIdle->m_sTypeOfJSON == m_sTypeOfJSON
            && pIdle->m_aContentWindow == m_aContentWindow)
            pIdle->takeCarriedByDumpOf(*m_aContentWindow, aDropped);
    }

    // The full update now carries the state of the dropped messages, so it is sent even when it
    // equals the last message sent.
    if (!aDropped.empty())
        m_LastNotificationMessage.clear();
}

OString JSDialogNotifyIdle::generateFullUpdate() const
{
    if (!m_aContentWindow || m_aContentWindow->isDisposed() || !m_aNotifierWindow)
        return OString();

    tools::JsonWriter aJsonWriter;

    m_aContentWindow->DumpAsPropertyTree(aJsonWriter);
    if (m_aNotifierWindow)
        aJsonWriter.put("id", m_aNotifierWindow->GetKitWindowId());
    aJsonWriter.put("jsontype", m_sTypeOfJSON);

    // A modal dialog names the dialog it was opened from, which takes no input meanwhile.
    Dialog* pDialog = dynamic_cast<Dialog*>(m_aNotifierWindow.get());
    if (pDialog && pDialog->GetType() != WindowType::MODELESSDIALOG && pDialog->GetParent())
    {
        VclPtr<vcl::Window> pParent = pDialog->GetParent()->GetParentWithKitNotifier();
        if (dynamic_cast<Dialog*>(pParent.get()) && pParent != m_aNotifierWindow)
            aJsonWriter.put("parentId", pParent->GetKitWindowId());
    }

    return aJsonWriter.finishAndGetAsOString();
}

OString JSDialogNotifyIdle::generateWidgetUpdate(const VclPtr<vcl::Window>& pWindow) const
{
    if (!pWindow || !m_aNotifierWindow)
        return OString();

    tools::JsonWriter aJsonWriter;

    aJsonWriter.put("jsontype", m_sTypeOfJSON);
    aJsonWriter.put("action", "update");
    if (m_aNotifierWindow)
        aJsonWriter.put("id", m_aNotifierWindow->GetKitWindowId());
    {
        auto aEntries = aJsonWriter.startNode("control");
        pWindow->DumpAsPropertyTree(aJsonWriter);
    }

    return aJsonWriter.finishAndGetAsOString();
}

// An action whose data carries the whole widget under "control", the same content an update has.
OString JSDialogNotifyIdle::generateRedrawMessage(const VclPtr<vcl::Window>& pWindow) const
{
    if (!pWindow || !m_aNotifierWindow)
        return OString();

    tools::JsonWriter aJsonWriter;

    aJsonWriter.put("jsontype", m_sTypeOfJSON);
    aJsonWriter.put("action", "action");
    aJsonWriter.put("id", m_aNotifierWindow->GetKitWindowId());
    {
        auto aDataNode = aJsonWriter.startNode("data");
        aJsonWriter.put("control_id", pWindow->get_id());
        aJsonWriter.put(ACTION_TYPE, "redraw");
        auto aControlNode = aJsonWriter.startNode("control");
        pWindow->DumpAsPropertyTree(aJsonWriter);
    }

    return aJsonWriter.finishAndGetAsOString();
}

OString JSDialogNotifyIdle::generateCloseMessage() const
{
    tools::JsonWriter aJsonWriter;
    if (m_aNotifierWindow)
        aJsonWriter.put("id", m_aNotifierWindow->GetKitWindowId());
    aJsonWriter.put("jsontype", m_sTypeOfJSON);
    aJsonWriter.put("action", "close");

    return aJsonWriter.finishAndGetAsOString();
}

OString
JSDialogNotifyIdle::generateActionMessage(const VclPtr<vcl::Window>& pWindow,
                                          std::unique_ptr<jsdialog::ActionDataMap> pData) const
{
    tools::JsonWriter aJsonWriter;

    aJsonWriter.put("jsontype", m_sTypeOfJSON);
    aJsonWriter.put("action", "action");
    if (m_aNotifierWindow)
        aJsonWriter.put("id", m_aNotifierWindow->GetKitWindowId());

    {
        auto aDataNode = aJsonWriter.startNode("data");
        aJsonWriter.put("control_id", pWindow->get_id());

        for (auto it = pData->begin(); it != pData->end(); it++)
            aJsonWriter.put(it->first, it->second);

        // A client-rendered widget puts its whole model straight into the data node next to
        // control_id and action_type, so the client reads the update in one parse.
        if (auto* pCustomWidget = dynamic_cast<VclCustomWidget*>(pWindow.get()))
            pCustomWidget->DumpCustomData(aJsonWriter);
    }

    return aJsonWriter.finishAndGetAsOString();
}

OString JSDialogNotifyIdle::generatePopupMessage(const VclPtr<vcl::Window>& pWindow,
                                                 const OUString& sParentId,
                                                 const OUString& sCloseId) const
{
    if (!pWindow || !m_aNotifierWindow)
        return OString();

    if (!pWindow->GetParentWithKitNotifier())
        return OString();

    tools::JsonWriter aJsonWriter;

    {
        auto aChildren = aJsonWriter.startArray("children");
        {
            auto aStruct = aJsonWriter.startStruct();
            pWindow->DumpAsPropertyTree(aJsonWriter);
        }
    }

    // try to get the position eg. for the autofilter
    {
        vcl::Window* pVclWindow = pWindow.get();
        DockingWindow* pDockingWindow = dynamic_cast<DockingWindow*>(pVclWindow);
        while (pVclWindow && !pDockingWindow)
        {
            pVclWindow = pVclWindow->GetParent();
            pDockingWindow = dynamic_cast<DockingWindow*>(pVclWindow);
        }

        if (pDockingWindow)
        {
            Point aPos = pDockingWindow->GetFloatingPos();
            aJsonWriter.put("posx", aPos.getX());
            aJsonWriter.put("posy", aPos.getY());
            if (!pDockingWindow->IsVisible())
                aJsonWriter.put("visible", "false");
        }
    }

    aJsonWriter.put("jsontype", "dialog");
    aJsonWriter.put("type", "modalpopup");
    aJsonWriter.put("cancellable", true);
    aJsonWriter.put("popupParent", sParentId);
    aJsonWriter.put("clickToClose", sCloseId);
    aJsonWriter.put("id", pWindow->GetParentWithKitNotifier()->GetKitWindowId());

    return aJsonWriter.finishAndGetAsOString();
}

OString JSDialogNotifyIdle::generateClosePopupMessage(const OUString& sWindowId) const
{
    if (!m_aNotifierWindow)
        return OString();

    tools::JsonWriter aJsonWriter;

    aJsonWriter.put("jsontype", "dialog");
    aJsonWriter.put("type", "modalpopup");
    aJsonWriter.put("action", "close");
    aJsonWriter.put("id", sWindowId);

    return aJsonWriter.finishAndGetAsOString();
}

OString JSDialogNotifyIdle::generateMenuMessage(const VclPtr<PopupMenu>& pMenu,
                                                const OUString& sParentId,
                                                const OUString& sCloseId,
                                                std::u16string_view sMenuId) const
{
    if (!pMenu || !m_aNotifierWindow)
        return OString();

    tools::JsonWriter aJsonWriter;

    {
        auto aChildren = aJsonWriter.startArray("children");
        {
            auto aStruct = aJsonWriter.startStruct();
            pMenu->DumpAsPropertyTree(aJsonWriter);
        }
    }

    aJsonWriter.put("jsontype", "dialog");
    aJsonWriter.put("type", "dropdown");
    aJsonWriter.put("cancellable", true);
    aJsonWriter.put("popupParent", sParentId);
    aJsonWriter.put("clickToClose", sCloseId);
    // A menu with the id 0 goes under the window id of the dialog or panel.
    const vcl::KitWindowId nMenuId = o3tl::toUInt32(sMenuId);
    aJsonWriter.put("id", nMenuId ? nMenuId : m_aNotifierWindow->GetKitWindowId());

    return aJsonWriter.finishAndGetAsOString();
}

void JSDialogNotifyIdle::Invoke()
{
    std::deque<JSDialogMessageInfo> aMessageQueue;
    {
        std::scoped_lock aGuard(m_aQueueMutex);

        std::swap(aMessageQueue, m_aMessageQueue);
    }

    for (auto& rMessage : aMessageQueue)
    {
        jsdialog::MessageType eType = rMessage.m_eType;

        if (m_sTypeOfJSON == "formulabar" && eType != jsdialog::MessageType::Action)
            continue;

        // The message keeps its widget alive, but the widget can be disposed before this idle
        // runs, e.g. when its dialog closes in the meantime. Then there is nothing left to send
        // about it, and dumping it would read its implementation, which is gone.
        if ((rMessage.m_pWindow && rMessage.m_pWindow->isDisposed())
            || (rMessage.m_pMenu && rMessage.m_pMenu->isDisposed()))
            continue;

        try
        {
            switch (eType)
            {
                case jsdialog::MessageType::FullUpdate:
                    send(generateFullUpdate());
                    break;

                case jsdialog::MessageType::WidgetUpdate:
                    send(generateWidgetUpdate(rMessage.m_pWindow));
                    break;

                case jsdialog::MessageType::Redraw:
                    send(generateRedrawMessage(rMessage.m_pWindow));
                    break;

                case jsdialog::MessageType::Close:
                    send(generateCloseMessage());
                    break;

                case jsdialog::MessageType::Action:
                    send(generateActionMessage(rMessage.m_pWindow, std::move(rMessage.m_pData)));
                    break;

                case jsdialog::MessageType::Popup:
                    send(generatePopupMessage(rMessage.m_pWindow,
                                              (*rMessage.m_pData)[PARENT_ID ""_ostr],
                                              (*rMessage.m_pData)[CLOSE_ID ""_ostr]));
                    break;

                case jsdialog::MessageType::PopupClose:
                    send(generateClosePopupMessage((*rMessage.m_pData)[WINDOW_ID ""_ostr]));
                    break;

                case jsdialog::MessageType::Menu:
                {
                    send(generateMenuMessage(rMessage.m_pMenu,
                                             (*rMessage.m_pData)[PARENT_ID ""_ostr],
                                             (*rMessage.m_pData)[CLOSE_ID ""_ostr],
                                             (*rMessage.m_pData)[WINDOW_ID ""_ostr]));
                    break;
                }
            }
        }
        catch (const cpo::uno::Exception&)
        {
            TOOLS_WARN_EXCEPTION("vcl", "JSDialogNotifyIdle::Invoke");
        }
    }
}

void JSDialogNotifyIdle::clearQueue() { m_aMessageQueue.clear(); }

std::deque<JSDialogMessageInfo> JSDialogNotifyIdle::takeQueued()
{
    std::deque<JSDialogMessageInfo> aMessageQueue;
    {
        std::scoped_lock aGuard(m_aQueueMutex);
        std::swap(aMessageQueue, m_aMessageQueue);
    }
    m_bForce = false;
    Stop();
    return aMessageQueue;
}

namespace jsdialog
{
void DiscardQueuedMessages()
{
    DBG_TESTSOLARMUTEX();

    // The idles are listed with the set locked, and their messages are taken after it is
    // unlocked, so this holds one lock at a time. An idle is destroyed only with the SolarMutex
    // held, so the listed idles stay alive meanwhile.
    std::vector<JSDialogNotifyIdle*> aIdles;
    {
        LiveNotifyIdles& rLiveNotifyIdles = GetLiveNotifyIdles();
        std::scoped_lock aGuard(rLiveNotifyIdles.maMutex);
        aIdles.assign(rLiveNotifyIdles.maIdles.begin(), rLiveNotifyIdles.maIdles.end());
    }

    // A dropped message can hold the last reference to its window, and releasing it can destroy
    // a builder with its notify idles. So the messages are released once all are taken.
    std::vector<std::deque<JSDialogMessageInfo>> aDropped;
    aDropped.reserve(aIdles.size());
    for (JSDialogNotifyIdle* pIdle : aIdles)
        aDropped.push_back(pIdle->takeQueued());
}
}

void JSDialogSender::ImplDestroy()
{
    sendClose();

    if (mpIdleNotify)
        mpIdleNotify->Stop();
}

JSDialogSender::~JSDialogSender() { suppress_fun_call_w_exception(ImplDestroy()); }

void JSDialogSender::renameWidget(const OUString& /*rOldName*/, const OUString& /*rNewName*/)
{
    assert(false && "renameWidget not implemented for this sender");
}

void JSDialogSender::sendFullUpdate(bool bForce)
{
    if (!mpIdleNotify)
    {
        assert(false);
        return;
    }

    if (bForce)
        mpIdleNotify->forceUpdate();

    mpIdleNotify->sendMessage(jsdialog::MessageType::FullUpdate, VclPtr<vcl::Window>(nullptr));
    mpIdleNotify->dropUpdatesCarriedByFullUpdate();
    mpIdleNotify->Start();
}

void JSDialogSender::sendClose()
{
    if (!mpIdleNotify || !m_bCanClose)
        return;

    mpIdleNotify->clearQueue();
    mpIdleNotify->sendMessage(jsdialog::MessageType::Close, VclPtr<vcl::Window>(nullptr));
    flush();
}

void JSDialogSender::sendUpdate(const VclPtr<vcl::Window>& pWindow, bool bForce)
{
    if (!mpIdleNotify)
        return;

    if (bForce)
        mpIdleNotify->forceUpdate();

    mpIdleNotify->sendMessage(jsdialog::MessageType::WidgetUpdate, pWindow);
    mpIdleNotify->Start();
}

void JSDialogSender::sendRedraw(const VclPtr<vcl::Window>& pWindow)
{
    if (!mpIdleNotify)
        return;

    mpIdleNotify->sendMessage(jsdialog::MessageType::Redraw, pWindow);
    mpIdleNotify->Start();
}

void JSDialogSender::sendAction(const VclPtr<vcl::Window>& pWindow,
                                std::unique_ptr<jsdialog::ActionDataMap> pData)
{
    if (!mpIdleNotify)
        return;

    mpIdleNotify->sendMessage(jsdialog::MessageType::Action, pWindow, std::move(pData));
    mpIdleNotify->Start();
}

void JSDialogSender::sendPopup(const VclPtr<vcl::Window>& pWindow, const OUString& sParentId,
                               const OUString& sCloseId)
{
    if (!mpIdleNotify)
        return;

    std::unique_ptr<jsdialog::ActionDataMap> pData = std::make_unique<jsdialog::ActionDataMap>();
    (*pData)[PARENT_ID ""_ostr] = sParentId;
    (*pData)[CLOSE_ID ""_ostr] = sCloseId;
    mpIdleNotify->sendMessage(jsdialog::MessageType::Popup, pWindow, std::move(pData));
    mpIdleNotify->Start();
}

void JSDialogSender::sendClosePopup(vcl::KitWindowId nWindowId)
{
    if (!mpIdleNotify)
        return;

    std::unique_ptr<jsdialog::ActionDataMap> pData = std::make_unique<jsdialog::ActionDataMap>();
    (*pData)[WINDOW_ID ""_ostr] = OUString::number(nWindowId);
    mpIdleNotify->sendMessage(jsdialog::MessageType::PopupClose, VclPtr<vcl::Window>(nullptr),
                              std::move(pData));
    flush();
}

void JSDialogSender::sendMenu(const VclPtr<PopupMenu>& pMenu, const OUString& sParentId,
                              const OUString& sCloseId, vcl::KitWindowId nMenuId)
{
    if (!mpIdleNotify)
        return;

    std::unique_ptr<jsdialog::ActionDataMap> pData = std::make_unique<jsdialog::ActionDataMap>();
    (*pData)[PARENT_ID ""_ostr] = sParentId;
    (*pData)[CLOSE_ID ""_ostr] = sCloseId;
    (*pData)[WINDOW_ID ""_ostr] = OUString::number(nMenuId);

    mpIdleNotify->sendMessage(jsdialog::MessageType::Menu, pMenu, std::move(pData));
    mpIdleNotify->Start();
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
