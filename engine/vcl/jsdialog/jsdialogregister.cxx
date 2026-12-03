/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <jsdialog/jsdialogregister.hxx>
#include <jsdialog/jsdialogbuilder.hxx>
#include <vcl/window.hxx>

JSInstanceBuilder::JSDialogRegister JSInstanceBuilder::m_aWidgetRegister;

OUString JSInstanceBuilder::getMapIdFromWindowId() const
{
    if (m_sTypeOfJSON == "sidebar" || m_sTypeOfJSON == "notebookbar"
        || m_sTypeOfJSON == "formulabar" || m_sTypeOfJSON == "addressinputfield"
        || m_sTypeOfJSON == "navigator" || m_sTypeOfJSON == "quickfind"
        || m_sTypeOfJSON == "notespanel")
    {
        return OUString::number(m_nWindowId) + m_sTypeOfJSON;
    }
    else if (m_sTypeOfJSON == "menu" && m_aParentDialog && m_aParentDialog->GetKitNotifier())
    {
        // A menu has no window id, so its key is the notifier of the view that opened it.
        return OUString::number(reinterpret_cast<sal_uInt64>(m_aParentDialog->GetKitNotifier()))
               + m_sTypeOfJSON;
    }
    else
        return OUString::number(m_nWindowId);
}

void JSInstanceBuilder::InsertWindowToMap(const OUString& nWindowId)
{
    auto aWidgetMap = JSInstanceBuilder::Widgets().Find(nWindowId);
    if (!aWidgetMap)
        JSInstanceBuilder::Widgets().Remember(nWindowId, std::make_shared<WidgetMap>());
}

void JSInstanceBuilder::RememberWidget(OUString sId, weld::Widget* pWidget)
{
    // do not use the same id for two widgets inside one builder
    static std::atomic<unsigned long long int> nNotRepeatIndex = 0;
    auto aWindowIt = JSInstanceBuilder::Widgets().Find(getMapIdFromWindowId());
    if (aWindowIt)
    {
        auto aWidgetIt = aWindowIt->Find(sId);
        if (aWidgetIt)
        {
            unsigned long long int nIndex = nNotRepeatIndex++;
            // found duplicated it -> add some number to the id and apply to the widget
            sId += OUString::number(nIndex);
            SalInstanceWidget* pSalWidget = dynamic_cast<SalInstanceWidget*>(pWidget);
            assert(pSalWidget && "can only be a SalInstanceWidget");
            vcl::Window* pVclWidget = pSalWidget->getWidget();
            pVclWidget->set_id(pVclWidget->get_id() + OUString::number(nIndex));
        }
    }

    JSInstanceBuilder::RememberWidget(getMapIdFromWindowId(), sId, pWidget);
    m_aRememberedWidgets.push_back(sId);
}

void JSInstanceBuilder::RememberWidget(const OUString& nWindowId, const OUString& id,
                                       weld::Widget* pWidget)
{
    auto aWindowMap = JSInstanceBuilder::Widgets().Find(nWindowId);
    if (aWindowMap)
    {
        aWindowMap->Forget(id);
        aWindowMap->Remember(id, pWidget);
    }
}

void JSInstanceBuilder::renameWidget(const OUString& rOldName, const OUString& rNewName)
{
    auto aWindowMap = JSInstanceBuilder::Widgets().Find(getMapIdFromWindowId());
    if (aWindowMap)
    {
        weld::Widget* pWidget = aWindowMap->Find(rOldName);
        if (pWidget)
        {
            aWindowMap->Forget(rOldName);
            aWindowMap->Remember(rNewName, pWidget);
        }
    }

    for (auto& sId : m_aRememberedWidgets)
    {
        if (sId == rOldName)
        {
            sId = rNewName;
            break;
        }
    }
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
