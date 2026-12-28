/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <jsdialog/jsdialogbuilder.hxx>
#include <comphelper/scopeguard.hxx>
#include <sal/log.hxx>
#include <iconview.hxx>
#include <customwidget.hxx>
#include <vcl/dialoghelper.hxx>
#include <vcl/menu.hxx>
#include <vcl/settings.hxx>
#include <vcl/svapp.hxx>
#include <vcl/toolbox.hxx>
#include <vcl/toolkit/button.hxx>
#include <vcl/toolkit/combobox.hxx>
#include <vcl/toolkit/dialog.hxx>
#include <vcl/toolkit/treelistentry.hxx>
#include <vcl/toolkit/vclmedit.hxx>
#include <vcl/weldutils.hxx>
#include <verticaltabctrl.hxx>
#include <messagedialog.hxx>
#include <tools/json_writer.hxx>
#include <unotools/charclass.hxx>
#include <memory>
#include <vcl/jsdialog/executor.hxx>
#include <cppuhelper/supportsservice.hxx>

#include <svdata.hxx>
#include <window.h>
#include <wizdlg.hxx>
#include <jsdialog/enabled.hxx>

namespace
{
void response_help(vcl::Window* pWindow)
{
    ::Dialog* pDialog = dynamic_cast<::Dialog*>(pWindow);
    if (!pDialog)
        return;

    vcl::Window* pButtonWindow = pDialog->get_widget_for_response(RET_HELP);
    ::Button* pButton = dynamic_cast<::Button*>(pButtonWindow);
    if (!pButton)
    {
        // Is it a wizard dialog?
        vcl::RoadmapWizard* pWizard = dynamic_cast<vcl::RoadmapWizard*>(pWindow);
        if (!pWizard || !pWizard->m_pHelp)
            return;
        pWizard->m_pHelp->Click();
        return;
    }

    pButton->Click();
}
}

namespace
{
vcl::Window* extract_sal_widget(weld::Widget* pParent)
{
    SalInstanceWidget* pInstanceWidget = dynamic_cast<SalInstanceWidget*>(pParent);
    return pInstanceWidget ? pInstanceWidget->getWidget() : nullptr;
}
}

// Drag and drop

namespace
{
class JSDropTargetDropContext
    : public cppu::WeakImplHelper<css::datatransfer::dnd::XDropTargetDropContext>
{
public:
    JSDropTargetDropContext() {}

    // XDropTargetDropContext
    virtual void acceptDrop(sal_Int8 /*dragOperation*/) override {}

    virtual void rejectDrop() override {}

    virtual void dropComplete(bool /*bSuccess*/) override {}
};
}

static JSTreeView* g_DragSource;

JSDropTarget::JSDropTarget() {}

void JSDropTarget::initialize(const cpo::uno::Sequence<cpo::uno::Any>& /*rArgs*/) {}

void JSDropTarget::addDropTargetListener(
    const cpo::uno::Reference<css::datatransfer::dnd::XDropTargetListener>& xListener)
{
    std::unique_lock aGuard(m_aMutex);

    m_aListeners.push_back(xListener);
}

void JSDropTarget::removeDropTargetListener(
    const cpo::uno::Reference<css::datatransfer::dnd::XDropTargetListener>& xListener)
{
    std::unique_lock aGuard(m_aMutex);

    std::erase(m_aListeners, xListener);
}

bool JSDropTarget::isActive() { return false; }

void JSDropTarget::setActive(bool /*active*/) {}

sal_Int8 JSDropTarget::getDefaultActions() { return 0; }

void JSDropTarget::setDefaultActions(sal_Int8 /*actions*/) {}

OUString JSDropTarget::getImplementationName()
{
    return u"com.sun.star.datatransfer.dnd.JSDropTarget"_ustr;
}

bool JSDropTarget::supportsService(OUString const& ServiceName)
{
    return cppu::supportsService(this, ServiceName);
}

cpo::uno::Sequence<OUString> JSDropTarget::getSupportedServiceNames()
{
    cpo::uno::Sequence<OUString> aRet{ u"com.sun.star.datatransfer.dnd.JSDropTarget"_ustr };
    return aRet;
}

void JSDropTarget::fire_drop(const css::datatransfer::dnd::DropTargetDropEvent& dtde)
{
    std::unique_lock aGuard(m_aMutex);
    std::vector<cpo::uno::Reference<css::datatransfer::dnd::XDropTargetListener>> aListeners(
        m_aListeners);
    aGuard.unlock();

    for (auto const& listener : aListeners)
    {
        listener->drop(dtde);
    }
}

void JSDropTarget::fire_dragEnter(const css::datatransfer::dnd::DropTargetDragEnterEvent& dtde)
{
    std::unique_lock aGuard(m_aMutex);
    std::vector<cpo::uno::Reference<css::datatransfer::dnd::XDropTargetListener>> aListeners(
        m_aListeners);
    aGuard.unlock();

    for (auto const& listener : aListeners)
    {
        listener->dragEnter(dtde);
    }
}

void JSInstanceBuilder::initializeDialogSender()
{
    m_sTypeOfJSON = u"dialog"_ustr;

    // fragment builders (those that never call weld_dialog) must not send close
    // for the parent dialog - weld_dialog will set m_bCanClose back to true
    m_bCanClose = false;

    vcl::Window* pRoot = m_xBuilder->get_widget_root();

    if (pRoot && pRoot->GetParent())
    {
        m_aParentDialog = pRoot->GetParent()->GetParentWithKitNotifier();
        if (m_aParentDialog)
            m_nWindowId = m_aParentDialog->GetKitWindowId();
        InsertWindowToMap(getMapIdFromWindowId());
    }

    initializeSender(GetNotifierWindow(), GetContentWindow(), GetTypeOfJSON());
}

void JSInstanceBuilder::initializePopupSender()
{
    // when it is a popup we initialize sender in weld_popover
    m_sTypeOfJSON = u"popup"_ustr;
}

void JSInstanceBuilder::initializeSidebarSender(sal_uInt64 nKitWindowId,
                                                const std::u16string_view& rUIFile,
                                                const std::u16string_view& sTypeOfJSON)
{
    m_sTypeOfJSON = sTypeOfJSON;
    m_nWindowId = nKitWindowId;

    vcl::Window* pRoot = m_xBuilder->get_widget_root();

    m_aParentDialog = pRoot->GetParentWithKitNotifier();

    bool bIsDockingWindow = jsdialog::isBuilderEnabledForNavigator(rUIFile)
                            || jsdialog::isBuilderEnabledForQuickFind(rUIFile);

    // builder for Panel, PanelLayout, and DockingWindow
    // get SidebarDockingWindow, or SwNavigatorWin as m_aContentWindow
    //    A11YCheckLevel : 12 levels up from pRoot
    //      PanelLayout  : 9 levels up from pRoot
    //      Panel        : 7 levels up from pRoot
    //      DockingWindow: 3 levels up from pRoot
    unsigned nLevelsUp = 100; // limit
    if (bIsDockingWindow)
        nLevelsUp = 3;

    if (nLevelsUp > 0)
    {
        m_aContentWindow = pRoot;
        for (unsigned i = 0; i < nLevelsUp && m_aContentWindow; i++)
        {
            if (!bIsDockingWindow && m_aContentWindow->get_id() == "Deck")
                nLevelsUp = i + 3;

            // Useful to check if any panel doesn't appear
            // SAL _ DEBUG ("SIDEBAR CONTENT LOOK UP FROM: " << m_aContentWindow->get_id());
            m_aContentWindow = m_aContentWindow->GetParent();
        }
    }

    InsertWindowToMap(getMapIdFromWindowId());

    initializeSender(GetNotifierWindow(), GetContentWindow(), GetTypeOfJSON());
}

void JSInstanceBuilder::initializeNotebookbarSender(sal_uInt64 nKitWindowId)
{
    m_sTypeOfJSON = u"notebookbar"_ustr;

    vcl::Window* pRoot = m_xBuilder->get_widget_root();
    if (pRoot && pRoot->GetParent())
    {
        m_aParentDialog = pRoot->GetParent()->GetParentWithKitNotifier();
        if (m_aParentDialog)
            m_nWindowId = m_aParentDialog->GetKitWindowId();
        if (!m_nWindowId && nKitWindowId)
        {
            m_nWindowId = nKitWindowId;
            m_bIsNotebookbar = true;
        }
        InsertWindowToMap(getMapIdFromWindowId());
    }

    initializeSender(GetNotifierWindow(), GetContentWindow(), GetTypeOfJSON());
}

void JSInstanceBuilder::initializeFormulabarSender(sal_uInt64 nKitWindowId,
                                                   const std::u16string_view& sTypeOfJSON,
                                                   vcl::Window* pVclParent)
{
    m_sTypeOfJSON = sTypeOfJSON;
    m_nWindowId = nKitWindowId;

    vcl::Window* pRoot = m_xBuilder->get_widget_root();
    m_aContentWindow = pVclParent;
    if (pRoot && pRoot->GetParent())
    {
        m_aParentDialog = pRoot->GetParent()->GetParentWithKitNotifier();
        InsertWindowToMap(getMapIdFromWindowId());
    }

    initializeSender(GetNotifierWindow(), GetContentWindow(), GetTypeOfJSON());
}

void JSInstanceBuilder::initializeMenuSender(weld::Widget* pParent)
{
    m_sTypeOfJSON = u"menu"_ustr;
    // The client keeps each popup under its id. The menus have an id of their own, so they open
    // next to the dialog they belong to.
    m_nWindowId = vcl::NewKitWindowId();
    // The menu closes as a popup, under its own id.
    m_bCanClose = false;
    m_aParentDialog = extract_sal_widget(pParent)->GetParentWithKitNotifier();
    initializeSender(GetNotifierWindow(), GetContentWindow(), GetTypeOfJSON());
}

JSInstanceBuilder::JSInstanceBuilder(weld::Widget* pParent, vcl::Window* pVclParent,
                                     std::u16string_view rUIRoot, const OUString& rUIFile,
                                     JSInstanceBuilder::Type eBuilderType, sal_uInt64 nKitWindowId,
                                     const std::u16string_view& sTypeOfJSON,
                                     const cpo::uno::Reference<css::frame::XFrame>& rFrame)
    : SalInstanceBuilder(pVclParent ? pVclParent : extract_sal_widget(pParent), rUIRoot, rUIFile,
                         rFrame)
    , m_nWindowId(0)
    , m_aParentDialog(nullptr)
    , m_aContentWindow(nullptr)
    , m_sTypeOfJSON(u"unknown"_ustr)
    , m_bHasTopLevelDialog(false)
    , m_bIsNotebookbar(false)
    , m_bSentInitialUpdate(false)
    , m_bIsNestedBuilder(false)
    , m_aWindowToRelease(nullptr)
{
    switch (eBuilderType)
    {
        case JSInstanceBuilder::Type::Dialog:
            initializeDialogSender();
            break;

        case JSInstanceBuilder::Type::Popup:
            initializePopupSender();
            break;

        case JSInstanceBuilder::Type::Sidebar:
            initializeSidebarSender(nKitWindowId, rUIFile, sTypeOfJSON);
            break;

        case JSInstanceBuilder::Type::Notebookbar:
            initializeNotebookbarSender(nKitWindowId);
            break;

        case JSInstanceBuilder::Type::Formulabar:
            initializeFormulabarSender(nKitWindowId, sTypeOfJSON, pVclParent);
            break;

        case JSInstanceBuilder::Type::Menu:
            initializeMenuSender(pParent);
            break;

        default:
            assert(false);
    };
}

std::unique_ptr<JSInstanceBuilder> JSInstanceBuilder::CreateDialogBuilder(weld::Widget* pParent,
                                                                          const OUString& rUIRoot,
                                                                          const OUString& rUIFile)
{
    return std::make_unique<JSInstanceBuilder>(pParent, nullptr, rUIRoot, rUIFile,
                                               JSInstanceBuilder::Type::Dialog);
}

std::unique_ptr<JSInstanceBuilder> JSInstanceBuilder::CreateNotebookbarBuilder(
    vcl::Window* pParent, const OUString& rUIRoot, const OUString& rUIFile,
    const cpo::uno::Reference<css::frame::XFrame>& rFrame, sal_uInt64 nWindowId)
{
    return std::make_unique<JSInstanceBuilder>(nullptr, pParent, rUIRoot, rUIFile,
                                               JSInstanceBuilder::Type::Notebookbar, nWindowId, u"",
                                               rFrame);
}

std::unique_ptr<JSInstanceBuilder> JSInstanceBuilder::CreateSidebarBuilder(weld::Widget* pParent,
                                                                           const OUString& rUIRoot,
                                                                           const OUString& rUIFile,
                                                                           const OUString& jsonType,
                                                                           sal_uInt64 nKitWindowId)
{
    return std::make_unique<JSInstanceBuilder>(pParent, nullptr, rUIRoot, rUIFile,
                                               JSInstanceBuilder::Type::Sidebar, nKitWindowId,
                                               jsonType);
}

std::unique_ptr<JSInstanceBuilder> JSInstanceBuilder::CreatePopupBuilder(weld::Widget* pParent,
                                                                         const OUString& rUIRoot,
                                                                         const OUString& rUIFile)
{
    return std::make_unique<JSInstanceBuilder>(pParent, nullptr, rUIRoot, rUIFile,
                                               JSInstanceBuilder::Type::Popup);
}

std::unique_ptr<JSInstanceBuilder> JSInstanceBuilder::CreateMenuBuilder(weld::Widget* pParent,
                                                                        const OUString& rUIRoot,
                                                                        const OUString& rUIFile)
{
    return std::make_unique<JSInstanceBuilder>(pParent, nullptr, rUIRoot, rUIFile,
                                               JSInstanceBuilder::Type::Menu);
}

std::unique_ptr<JSInstanceBuilder>
JSInstanceBuilder::CreateFormulabarBuilder(vcl::Window* pParent, const OUString& rUIRoot,
                                           const OUString& rUIFile, sal_uInt64 nKitWindowId)
{
    return std::make_unique<JSInstanceBuilder>(nullptr, pParent, rUIRoot, rUIFile,
                                               JSInstanceBuilder::Type::Formulabar, nKitWindowId,
                                               u"formulabar");
}

std::unique_ptr<JSInstanceBuilder>
JSInstanceBuilder::CreateAddressInputBuilder(vcl::Window* pParent, const OUString& rUIRoot,
                                             const OUString& rUIFile, sal_uInt64 nKitWindowId)
{
    return std::make_unique<JSInstanceBuilder>(nullptr, pParent, rUIRoot, rUIFile,
                                               JSInstanceBuilder::Type::Formulabar, nKitWindowId,
                                               u"addressinputfield");
}

std::unique_ptr<JSInstanceBuilder>
JSInstanceBuilder::CreateNotesPanelBuilder(vcl::Window* pParent, const OUString& rUIRoot,
                                           const OUString& rUIFile, sal_uInt64 nKitWindowId)
{
    return std::make_unique<JSInstanceBuilder>(nullptr, pParent, rUIRoot, rUIFile,
                                               JSInstanceBuilder::Type::Formulabar, nKitWindowId,
                                               u"notespanel");
}

JSInstanceBuilder::~JSInstanceBuilder()
{
    // tab page closed -> refresh parent window
    if (m_bIsNestedBuilder && m_sTypeOfJSON == "dialog")
    {
        jsdialog::SendFullUpdate(OUString::number(m_nWindowId), u"__DIALOG__"_ustr);
    }

    if (m_sTypeOfJSON == "popup" || m_sTypeOfJSON == "menu")
        sendClosePopup(m_nWindowId);

    if (m_aWindowToRelease)
    {
        m_aWindowToRelease->ReleaseKitNotifier();
        m_aWindowToRelease.reset();
    }

    if (m_nWindowId && (m_bHasTopLevelDialog || m_bIsNotebookbar))
    {
        JSInstanceBuilder::Widgets().Forget(getMapIdFromWindowId());
    }
    else
    {
        auto aWindowMap = JSInstanceBuilder::Widgets().Find(getMapIdFromWindowId());
        if (aWindowMap)
        {
            std::for_each(m_aRememberedWidgets.begin(), m_aRememberedWidgets.end(),
                          [&aWindowMap](const OUString& sId) { aWindowMap->Forget(sId); });
        }
    }

    JSInstanceBuilder::Popups().Forget(OUString::number(m_nWindowId));
}

const OUString& JSInstanceBuilder::GetTypeOfJSON() const { return m_sTypeOfJSON; }

VclPtr<vcl::Window>& JSInstanceBuilder::GetContentWindow()
{
    if (m_aContentWindow)
        return m_aContentWindow;
    else
        return m_bHasTopLevelDialog ? m_aOwnedToplevel : m_aParentDialog;
}

VclPtr<vcl::Window>& JSInstanceBuilder::GetNotifierWindow()
{
    return m_bHasTopLevelDialog ? m_aOwnedToplevel : m_aParentDialog;
}

std::unique_ptr<weld::Dialog> JSInstanceBuilder::weld_dialog(const OUString& id)
{
    std::unique_ptr<weld::Dialog> pRet;
    ::Dialog* pDialog = m_xBuilder->get<::Dialog>(id);

    if (pDialog)
    {
        if (!pDialog->GetKitNotifier())
            pDialog->SetKitNotifier(GetpApp());

        m_nWindowId = pDialog->GetKitWindowId();
        pDialog->SetKitTunnelingState(false);

        InsertWindowToMap(getMapIdFromWindowId());

        assert(!m_aOwnedToplevel && "only one toplevel per .ui allowed");
        m_aOwnedToplevel.reset(pDialog);
        m_xBuilder->drop_ownership(pDialog);
        m_bHasTopLevelDialog = true;
        m_bCanClose = true;

        pRet.reset(new JSDialog(this, pDialog, this, false));

        RememberWidget(u"__DIALOG__"_ustr, pRet.get());

        initializeSender(GetNotifierWindow(), GetContentWindow(), GetTypeOfJSON());
        m_bSentInitialUpdate = true;
    }

    return pRet;
}

std::unique_ptr<weld::Assistant> JSInstanceBuilder::weld_assistant(const OUString& id)
{
    vcl::RoadmapWizard* pDialog = m_xBuilder->get<vcl::RoadmapWizard>(id);
    std::unique_ptr<JSAssistant> pRet(pDialog ? new JSAssistant(this, pDialog, this, false)
                                              : nullptr);
    if (pDialog)
    {
        m_nWindowId = pDialog->GetKitWindowId();
        pDialog->SetKitTunnelingState(false);

        InsertWindowToMap(getMapIdFromWindowId());

        assert(!m_aOwnedToplevel && "only one toplevel per .ui allowed");
        m_aOwnedToplevel.reset(pDialog);
        m_xBuilder->drop_ownership(pDialog);
        m_bHasTopLevelDialog = true;
        m_bCanClose = true;

        pRet.reset(new JSAssistant(this, pDialog, this, false));

        RememberWidget(u"__DIALOG__"_ustr, pRet.get());

        initializeSender(GetNotifierWindow(), GetContentWindow(), GetTypeOfJSON());
        m_bSentInitialUpdate = true;
    }

    return pRet;
}

std::unique_ptr<weld::MessageDialog> JSInstanceBuilder::weld_message_dialog(const OUString& id)
{
    std::unique_ptr<weld::MessageDialog> pRet;
    ::MessageDialog* pMessageDialog = m_xBuilder->get<::MessageDialog>(id);

    if (pMessageDialog)
    {
        m_nWindowId = pMessageDialog->GetKitWindowId();
        pMessageDialog->SetKitTunnelingState(false);

        InsertWindowToMap(getMapIdFromWindowId());

        assert(!m_aOwnedToplevel && "only one toplevel per .ui allowed");
        m_aOwnedToplevel.reset(pMessageDialog);
        m_xBuilder->drop_ownership(pMessageDialog);
        m_bHasTopLevelDialog = true;
        m_bCanClose = true;

        initializeSender(GetNotifierWindow(), GetContentWindow(), GetTypeOfJSON());
        m_bSentInitialUpdate = true;
    }

    pRet.reset(pMessageDialog ? new JSMessageDialog(this, pMessageDialog, this, false) : nullptr);

    if (pRet)
        RememberWidget(u"__DIALOG__"_ustr, pRet.get());

    return pRet;
}

std::unique_ptr<weld::Container> JSInstanceBuilder::weld_container(const OUString& id)
{
    vcl::Window* pContainer = m_xBuilder->get<vcl::Window>(id);
    auto pWeldWidget
        = pContainer ? std::make_unique<JSContainer>(this, pContainer, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    if (!m_bSentInitialUpdate && pContainer)
    {
        m_bSentInitialUpdate = true;

        // use parent builder to send update - avoid multiple calls from many builders
        vcl::Window* pParent = pContainer->GetParent();
        OUString sId = OUString::number(m_nWindowId);
        auto aWidgetMap = Widgets().Find(sId);
        while (pParent && aWidgetMap && !aWidgetMap->Find(pParent->get_id()))
        {
            pParent = pParent->GetParent();
        }

        if (pParent)
            jsdialog::SendFullUpdate(sId, pParent->get_id());

        // nested builders should not close the parent dialog on destroy
        m_bCanClose = false;
        // Navigator is currently just a panellayout but we treat it as its own dialog in online
        if (id == u"NavigatorPanel")
            m_bCanClose = true;
        m_bIsNestedBuilder = true;
    }

    return pWeldWidget;
}

std::unique_ptr<weld::ScrolledWindow>
JSInstanceBuilder::weld_scrolled_window(const OUString& id, bool bUserManagedScrolling)
{
    VclScrolledWindow* pScrolledWindow = m_xBuilder->get<VclScrolledWindow>(id);
    auto pWeldWidget = pScrolledWindow
                           ? std::make_unique<JSScrolledWindow>(this, pScrolledWindow, this, false,
                                                                bUserManagedScrolling)
                           : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::Label> JSInstanceBuilder::weld_label(const OUString& id)
{
    Control* pLabel = m_xBuilder->get<Control>(id);
    auto pWeldWidget = pLabel ? std::make_unique<JSLabel>(this, pLabel, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::Button> JSInstanceBuilder::weld_button(const OUString& id)
{
    ::Button* pButton = m_xBuilder->get<::Button>(id);
    auto pWeldWidget = pButton ? std::make_unique<JSButton>(this, pButton, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::LinkButton> JSInstanceBuilder::weld_link_button(const OUString& id)
{
    ::FixedHyperlink* pButton = m_xBuilder->get<::FixedHyperlink>(id);
    auto pWeldWidget
        = pButton ? std::make_unique<JSLinkButton>(this, pButton, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::ToggleButton> JSInstanceBuilder::weld_toggle_button(const OUString& id)
{
    ::PushButton* pButton = m_xBuilder->get<::PushButton>(id);
    auto pWeldWidget
        = pButton ? std::make_unique<JSToggleButton>(this, pButton, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::Entry> JSInstanceBuilder::weld_entry(const OUString& id)
{
    Edit* pEntry = m_xBuilder->get<Edit>(id);
    auto pWeldWidget = pEntry ? std::make_unique<JSEntry>(this, pEntry, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::ComboBox> JSInstanceBuilder::weld_combo_box(const OUString& id)
{
    vcl::Window* pWidget = m_xBuilder->get<vcl::Window>(id);
    ::ComboBox* pComboBox = dynamic_cast<::ComboBox*>(pWidget);
    std::unique_ptr<weld::ComboBox> pWeldWidget;

    if (pComboBox)
    {
        pWeldWidget = std::make_unique<JSComboBox>(this, pComboBox, this, false);
    }
    else
    {
        ListBox* pListBox = dynamic_cast<ListBox*>(pWidget);
        pWeldWidget = pListBox ? std::make_unique<JSListBox>(this, pListBox, this, false) : nullptr;
    }

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::Notebook> JSInstanceBuilder::weld_notebook(const OUString& id)
{
    std::unique_ptr<weld::Notebook> pWeldWidget;
    vcl::Window* pNotebook = m_xBuilder->get(id);

    if (pNotebook && pNotebook->GetType() == WindowType::TABCONTROL)
        pWeldWidget
            = std::make_unique<JSNotebook>(this, static_cast<TabControl*>(pNotebook), this, false);
    else if (pNotebook && pNotebook->GetType() == WindowType::VERTICALTABCONTROL)
        pWeldWidget = std::make_unique<JSVerticalNotebook>(
            this, static_cast<VerticalTabControl*>(pNotebook), this, false);

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::SpinButton> JSInstanceBuilder::weld_spin_button(const OUString& id)
{
    FormattedField* pSpinButton = m_xBuilder->get<FormattedField>(id);
    auto pWeldWidget
        = pSpinButton ? std::make_unique<JSSpinButton>(this, pSpinButton, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::FormattedSpinButton>
JSInstanceBuilder::weld_formatted_spin_button(const OUString& id)
{
    FormattedField* pSpinButton = m_xBuilder->get<FormattedField>(id);
    auto pWeldWidget = pSpinButton
                           ? std::make_unique<JSFormattedSpinButton>(this, pSpinButton, this, false)
                           : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::CheckButton> JSInstanceBuilder::weld_check_button(const OUString& id)
{
    CheckBox* pCheckButton = m_xBuilder->get<CheckBox>(id);
    auto pWeldWidget
        = pCheckButton ? std::make_unique<JSCheckButton>(this, pCheckButton, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::DrawingArea>
JSInstanceBuilder::weld_drawing_area(const OUString& id,
                                     const rtl::Reference<comphelper::OAccessible>& rA11yImpl,
                                     FactoryFunction pUITestFactoryFunction, void* pUserData)
{
    VclDrawingArea* pArea = m_xBuilder->get<VclDrawingArea>(id);
    auto pWeldWidget = pArea ? std::make_unique<JSDrawingArea>(this, pArea, this, rA11yImpl,
                                                               pUITestFactoryFunction, pUserData)
                             : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::Toolbar> JSInstanceBuilder::weld_toolbar(const OUString& id)
{
    ToolBox* pToolBox = m_xBuilder->get<ToolBox>(id);
    auto pWeldWidget
        = pToolBox ? std::make_unique<JSToolbar>(this, pToolBox, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::TextView> JSInstanceBuilder::weld_text_view(const OUString& id)
{
    VclMultiLineEdit* pTextView = m_xBuilder->get<VclMultiLineEdit>(id);
    auto pWeldWidget
        = pTextView ? std::make_unique<JSTextView>(this, pTextView, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::TreeView> JSInstanceBuilder::weld_tree_view(const OUString& id)
{
    SvTabListBox* pTreeView = m_xBuilder->get<SvTabListBox>(id);
    auto pWeldWidget
        = pTreeView ? std::make_unique<JSTreeView>(this, pTreeView, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::Expander> JSInstanceBuilder::weld_expander(const OUString& id)
{
    VclExpander* pExpander = m_xBuilder->get<VclExpander>(id);
    auto pWeldWidget
        = pExpander ? std::make_unique<JSExpander>(this, pExpander, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::IconView> JSInstanceBuilder::weld_icon_view(const OUString& id)
{
    ::IconView* pIconView = m_xBuilder->get<::IconView>(id);
    auto pWeldWidget
        = pIconView ? std::make_unique<JSIconView>(this, pIconView, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::RadioButton> JSInstanceBuilder::weld_radio_button(const OUString& id)
{
    ::RadioButton* pRadioButton = m_xBuilder->get<::RadioButton>(id);
    auto pWeldWidget
        = pRadioButton ? std::make_unique<JSRadioButton>(this, pRadioButton, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::Frame> JSInstanceBuilder::weld_frame(const OUString& id)
{
    ::VclFrame* pFrame = m_xBuilder->get<::VclFrame>(id);
    auto pWeldWidget = pFrame ? std::make_unique<JSFrame>(this, pFrame, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::Grid> JSInstanceBuilder::weld_grid(const OUString& id)
{
    ::VclGrid* pGrid = m_xBuilder->get<::VclGrid>(id);
    auto pWeldWidget = pGrid ? std::make_unique<JSGrid>(this, pGrid, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::MenuButton> JSInstanceBuilder::weld_menu_button(const OUString& id)
{
    ::MenuButton* pMenuButton = m_xBuilder->get<::MenuButton>(id);
    auto pWeldWidget
        = pMenuButton ? std::make_unique<JSMenuButton>(this, pMenuButton, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::Menu> JSInstanceBuilder::weld_menu(const OUString& id)
{
    PopupMenu* pPopupMenu = m_xBuilder->get_menu(id);

    JSMenu* pMenu = pPopupMenu ? new JSMenu(this, pPopupMenu, this, false) : nullptr;

    std::unique_ptr<weld::Menu> pWeldWidget(pMenu);

    if (pWeldWidget)
    {
        pMenu->set_map_id(getMapIdFromWindowId());
        if (m_sTypeOfJSON == "menu")
        {
            pMenu->set_window_id(m_nWindowId);
            pMenu->set_parent_window(m_aParentDialog);
        }
        JSInstanceBuilder::Menus().Remember(getMapIdFromWindowId(), pWeldWidget.get());
    }

    return pWeldWidget;
}

std::unique_ptr<weld::Popover> JSInstanceBuilder::weld_popover(const OUString& id)
{
    DockingWindow* pDockingWindow = m_xBuilder->get<DockingWindow>(id);
    JSPopover* pPopover
        = pDockingWindow ? new JSPopover(this, pDockingWindow, this, false) : nullptr;
    std::unique_ptr<weld::Popover> pWeldWidget(pPopover);
    if (pDockingWindow)
    {
        assert(!m_aOwnedToplevel && "only one toplevel per .ui allowed");
        m_aOwnedToplevel.reset(pDockingWindow);
        m_xBuilder->drop_ownership(pDockingWindow);

        if (VclPtr<vcl::Window> pWin = pDockingWindow->GetParentWithKitNotifier())
        {
            vcl::Window* pPopupRoot = pDockingWindow->GetChild(0);
            pPopupRoot->SetKitNotifier(pWin->GetKitNotifier());
            m_aParentDialog = pPopupRoot;
            m_aWindowToRelease = pPopupRoot;
            m_nWindowId = m_aParentDialog->GetKitWindowId();

            pPopover->set_window_id(m_nWindowId);
            JSInstanceBuilder::Popups().Remember(OUString::number(m_nWindowId), pDockingWindow);

            InsertWindowToMap(getMapIdFromWindowId());
            initializeSender(GetNotifierWindow(), GetContentWindow(), GetTypeOfJSON());
        }
    }

    if (pWeldWidget)
        RememberWidget(u"__POPOVER__"_ustr, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::Box> JSInstanceBuilder::weld_box(const OUString& id)
{
    VclBox* pContainer = m_xBuilder->get<VclBox>(id);
    auto pWeldWidget
        = pContainer ? std::make_unique<JSBox>(this, pContainer, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::CustomWidget> JSInstanceBuilder::weld_custom_widget(const OUString& id)
{
    VclCustomWidget* pWidget = m_xBuilder->get<VclCustomWidget>(id);
    auto pWeldWidget
        = pWidget ? std::make_unique<JSCustomWidget>(this, pWidget, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::Widget> JSInstanceBuilder::weld_widget(const OUString& id)
{
    vcl::Window* pWidget = m_xBuilder->get(id);
    assert(!dynamic_cast<VclGrid*>(pWidget)
           && "a grid needs weld_container or weld_grid, not weld_widget");
    assert(!dynamic_cast<VclFrame*>(pWidget) && "a frame needs weld_frame, not weld_widget");
    auto pWeldWidget
        = pWidget ? std::make_unique<JSWidgetInstance>(this, pWidget, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::Image> JSInstanceBuilder::weld_image(const OUString& id)
{
    FixedImage* pImage = m_xBuilder->get<FixedImage>(id);

    auto pWeldWidget = pImage ? std::make_unique<JSImage>(this, pImage, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::ProgressBar> JSInstanceBuilder::weld_progress_bar(const OUString& id)
{
    ::ProgressBar* pProgressBar = m_xBuilder->get<::ProgressBar>(id);

    auto pWeldWidget
        = pProgressBar ? std::make_unique<JSProgressBar>(this, pProgressBar, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::Scale> JSInstanceBuilder::weld_scale(const OUString& id)
{
    ::Slider* pSlider = m_xBuilder->get<::Slider>(id);
    auto pWeldWidget = pSlider ? std::make_unique<JSScale>(this, pSlider, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::LevelBar> JSInstanceBuilder::weld_level_bar(const OUString& id)
{
    ::ProgressBar* pLevelBar = m_xBuilder->get<::ProgressBar>(id);

    auto pWeldWidget
        = pLevelBar ? std::make_unique<JSLevelBar>(this, pLevelBar, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::Calendar> JSInstanceBuilder::weld_calendar(const OUString& id)
{
    ::Calendar* pCalendar = m_xBuilder->get<::Calendar>(id);

    auto pWeldWidget
        = pCalendar ? std::make_unique<JSCalendar>(this, pCalendar, this, false) : nullptr;

    if (pWeldWidget)
        RememberWidget(id, pWeldWidget.get());

    return pWeldWidget;
}

std::unique_ptr<weld::MessageDialog> JSInstanceBuilder::CreateMessageDialog(weld::Widget* pParent,
                                                            VclMessageType eMessageType,
                                                            VclButtonsType eButtonType,
                                                            const OUString& rPrimaryMessage,
                                                            const vcl::ICOKitNotifier* pNotifier)
{
    SalInstanceWidget* pParentInstance = dynamic_cast<SalInstanceWidget*>(pParent);
    SystemWindow* pParentWidget = pParentInstance ? pParentInstance->getSystemWindow() : nullptr;
    VclPtrInstance<::MessageDialog> xMessageDialog(pParentWidget, rPrimaryMessage, eMessageType,
                                                   eButtonType);

    // SetKitNotifier() asserts that xMessageDialog has no KitNotifier already.
    auto* pExistingNotifier = xMessageDialog->GetKitNotifier();
    if (pNotifier)
    {
        if (!pExistingNotifier)
            xMessageDialog->SetKitNotifier(pNotifier);
        else if (pExistingNotifier != pNotifier)
            SAL_WARN("vcl", "A different notifier already exists for the MessageDialog");
    }

    pNotifier = xMessageDialog->GetKitNotifier();
    if (pNotifier)
    {
        OUString sWindowId = OUString::number(xMessageDialog->GetKitWindowId());
        InsertWindowToMap(sWindowId);
        xMessageDialog->SetKitTunnelingState(false);

        return std::make_unique<JSMessageDialog>(xMessageDialog, nullptr, true);
    }
    else
        SAL_WARN("vcl", "No notifier in JSInstanceBuilder::CreateMessageDialog");

    return std::make_unique<JSMessageDialog>(xMessageDialog, nullptr, true);
}

namespace
{
/// Whether both dialogs come from the same .ui file and belong to the same window. Each view has a
/// window of its own, and so has each dialog that opens other dialogs. The help id starts with the
/// path of the .ui file. A dialog that shows a single tab page has the help id of that page.
bool isSameDialog(const ::Dialog& rDialog, const ::Dialog& rOther)
{
    return !rDialog.GetHelpId().isEmpty() && rDialog.GetHelpId() == rOther.GetHelpId()
           && rDialog.get_id() == rOther.get_id() && rDialog.GetParent()
           && rDialog.GetParent() == rOther.GetParent();
}

/// Cancels a dialog as when the user closes it in the client, and first the dialogs opened from it.
void cancelDialog(void* pInstance, void*)
{
    VclPtr<::Dialog> pDialog = static_cast<::Dialog*>(pInstance);
    // A dialog that waits for the answer of a message box has to stay until it has that.
    if (vcl::IsBlockedBySyncDialog(pDialog))
        return;

    std::vector<VclPtr<::Dialog>> aDialogs;
    for (const VclPtr<::Dialog>& pOpen : ImplGetSVData()->mpWinData->mpExecuteDialogs)
        if (pDialog->IsWindowOrChild(pOpen, true))
            aDialogs.push_back(pOpen);

    const StringMap aClose{ { u"type"_ustr, u"dialog"_ustr }, { u"cmd"_ustr, u"close"_ustr } };
    for (auto it = aDialogs.rbegin(); it != aDialogs.rend(); ++it)
    {
        if (!(*it)->isDisposed())
            jsdialog::ExecuteAction(OUString::number((*it)->GetKitWindowId()), u"__DIALOG__"_ustr,
                                    aClose);
    }
}

/// Cancels the dialog that is open already and is the same as rNewDialog, with the dialogs opened
/// from it. COKit has no real modality, so the user can go on in the document while a dialog is
/// open, and open the dialog again for another place there. The end handler of the older dialog runs
/// after the caller has returned, as when the user cancels the dialog.
void cancelSameOpenDialog(const ::Dialog& rNewDialog)
{
    for (const VclPtr<::Dialog>& pOpen : ImplGetSVData()->mpWinData->mpExecuteDialogs)
    {
        if (pOpen != &rNewDialog && !pOpen->isDisposed() && pOpen->IsInExecute()
            && isSameDialog(*pOpen, rNewDialog))
            pOpen->PostUserEvent(LINK_NONMEMBER(pOpen.get(), cancelDialog));
    }
}
}

JSDialog::JSDialog(JSDialogSender* pSender, ::Dialog* pDialog, SalInstanceBuilder* pBuilder,
                   bool bTakeOwnership)
    : JSWidget<SalInstanceDialog, ::Dialog>(pSender, pDialog, pBuilder, bTakeOwnership)
{
}

void JSDialog::collapse(weld::Widget& rEdit, weld::Widget* pButton)
{
    SalInstanceDialog::collapse(rEdit, pButton);
    sendFullUpdate();
}

void JSDialog::undo_collapse()
{
    SalInstanceDialog::undo_collapse();
    sendFullUpdate();
}

void JSDialog::response(int response)
{
    if (response == RET_HELP)
    {
        response_help(m_xWidget.get());
        return;
    }

    sendClose();
    SalInstanceDialog::response(response);
}

void JSAssistant::response(int response)
{
    if (response == RET_HELP)
    {
        response_help(m_xWidget.get());
        return;
    }

    sendClose();
    SalInstanceAssistant::response(response);
}

int JSDialog::run()
{
    sendFullUpdate(true);
    int ret = SalInstanceDialog::run();
    return ret;
}

bool JSDialog::runAsync(std::shared_ptr<weld::DialogController> const& rxOwner,
                        const std::function<void(sal_Int32)>& rEndDialogFn)
{
    bool ret = SalInstanceDialog::runAsync(rxOwner, rEndDialogFn);
    if (ret)
        cancelSameOpenDialog(*m_xDialog);
    sendFullUpdate();
    return ret;
}

bool JSDialog::runAsync(std::shared_ptr<Dialog> const& rxSelf,
                        const std::function<void(sal_Int32)>& func)
{
    bool ret = SalInstanceDialog::runAsync(rxSelf, func);
    if (ret)
        cancelSameOpenDialog(*m_xDialog);
    sendFullUpdate();
    return ret;
}

int JSAssistant::run()
{
    sendFullUpdate(true);
    int ret = SalInstanceDialog::run();
    return ret;
}

bool JSAssistant::runAsync(std::shared_ptr<weld::DialogController> const& rxOwner,
                           const std::function<void(sal_Int32)>& rEndDialogFn)
{
    bool ret = SalInstanceDialog::runAsync(rxOwner, rEndDialogFn);
    if (ret)
        cancelSameOpenDialog(*m_xDialog);
    sendFullUpdate();
    return ret;
}

bool JSAssistant::runAsync(std::shared_ptr<Dialog> const& rxSelf,
                           const std::function<void(sal_Int32)>& func)
{
    bool ret = SalInstanceDialog::runAsync(rxSelf, func);
    if (ret)
        cancelSameOpenDialog(*m_xDialog);
    sendFullUpdate();
    return ret;
}

std::unique_ptr<weld::Button> JSDialog::weld_button_for_response(int nResponse)
{
    std::unique_ptr<weld::Button> xWeldWidget;
    if (PushButton* pButton
        = dynamic_cast<::PushButton*>(m_xDialog->get_widget_for_response(nResponse)))
    {
        xWeldWidget = std::make_unique<JSButton>(m_pSender, pButton, nullptr, false);

        auto pParentDialog = m_xDialog->GetParentWithKitNotifier();
        if (pParentDialog)
            JSInstanceBuilder::RememberWidget(OUString::number(pParentDialog->GetKitWindowId()),
                                              pButton->get_id(), xWeldWidget.get());
    }

    return xWeldWidget;
}

std::unique_ptr<weld::Button> JSAssistant::weld_button_for_response(int nResponse)
{
    ::PushButton* pButton = nullptr;
    std::unique_ptr<JSButton> xWeldWidget;
    if (nResponse == RET_YES)
        pButton = m_xWizard->m_pNextPage;
    else if (nResponse == RET_NO)
        pButton = m_xWizard->m_pPrevPage;
    else if (nResponse == RET_OK)
        pButton = m_xWizard->m_pFinish;
    else if (nResponse == RET_CANCEL)
        pButton = m_xWizard->m_pCancel;
    else if (nResponse == RET_HELP)
        pButton = m_xWizard->m_pHelp;

    if (pButton)
    {
        xWeldWidget = std::make_unique<JSButton>(m_pSender, pButton, nullptr, false);

        auto pParentDialog = m_xWizard->GetParentWithKitNotifier();
        if (pParentDialog)
            JSInstanceBuilder::RememberWidget(OUString::number(pParentDialog->GetKitWindowId()),
                                              pButton->get_id(), xWeldWidget.get());
    }

    return xWeldWidget;
}

JSAssistant::JSAssistant(JSDialogSender* pSender, vcl::RoadmapWizard* pDialog,
                         SalInstanceBuilder* pBuilder, bool bTakeOwnership)
    : JSWidget<SalInstanceAssistant, vcl::RoadmapWizard>(pSender, pDialog, pBuilder, bTakeOwnership)
{
}

void JSAssistant::do_set_current_page(int nPage)
{
    SalInstanceAssistant::do_set_current_page(nPage);
    sendFullUpdate();
}

void JSAssistant::do_set_current_page(const OUString& rIdent)
{
    SalInstanceAssistant::do_set_current_page(rIdent);
    sendFullUpdate();
}

JSContainer::JSContainer(JSDialogSender* pSender, vcl::Window* pContainer,
                         SalInstanceBuilder* pBuilder, bool bTakeOwnership)
    : JSWidget<SalInstanceContainer, vcl::Window>(pSender, pContainer, pBuilder, bTakeOwnership)
{
}

void JSContainer::move(weld::Widget* pWidget, weld::Container* pNewParent)
{
    SalInstanceContainer::move(pWidget, pNewParent);
    sendFullUpdate();
}

JSScrolledWindow::JSScrolledWindow(JSDialogSender* pSender, ::VclScrolledWindow* pContainer,
                                   SalInstanceBuilder* pBuilder, bool bTakeOwnership,
                                   bool bUserManagedScrolling)
    : JSWidget<SalInstanceScrolledWindow, ::VclScrolledWindow>(
          pSender, pContainer, pBuilder, bTakeOwnership, bUserManagedScrolling)
{
}

void JSScrolledWindow::vadjustment_configure(int value, int upper, int step_increment,
                                             int page_increment, int page_size)
{
    SalInstanceScrolledWindow::vadjustment_configure(value, upper, step_increment, page_increment,
                                                     page_size);
    sendUpdate();
}

void JSScrolledWindow::vadjustment_set_value(int value)
{
    SalInstanceScrolledWindow::vadjustment_set_value(value);
    sendUpdate();
}

void JSScrolledWindow::vadjustment_set_value_no_notification(int value)
{
    SalInstanceScrolledWindow::vadjustment_set_value(value);
}

void JSScrolledWindow::vadjustment_set_page_size(int size)
{
    SalInstanceScrolledWindow::vadjustment_set_page_size(size);
    sendUpdate();
}

void JSScrolledWindow::set_vpolicy(VclPolicyType eVPolicy)
{
    SalInstanceScrolledWindow::set_vpolicy(eVPolicy);
    sendUpdate();
}

void JSScrolledWindow::hadjustment_configure(int value, int upper, int step_increment,
                                             int page_increment, int page_size)
{
    SalInstanceScrolledWindow::hadjustment_configure(value, upper, step_increment, page_increment,
                                                     page_size);
    sendUpdate();
}

void JSScrolledWindow::hadjustment_set_value(int value)
{
    SalInstanceScrolledWindow::hadjustment_set_value(value);
    sendUpdate();
}

void JSScrolledWindow::hadjustment_set_value_no_notification(int value)
{
    SalInstanceScrolledWindow::hadjustment_set_value(value);
}

void JSScrolledWindow::hadjustment_set_page_size(int size)
{
    SalInstanceScrolledWindow::hadjustment_set_page_size(size);
    sendUpdate();
}

void JSScrolledWindow::set_hpolicy(VclPolicyType eVPolicy)
{
    SalInstanceScrolledWindow::set_hpolicy(eVPolicy);
    sendUpdate();
}

JSLabel::JSLabel(JSDialogSender* pSender, Control* pLabel, SalInstanceBuilder* pBuilder,
                 bool bTakeOwnership)
    : JSWidget<SalInstanceLabel, Control>(pSender, pLabel, pBuilder, bTakeOwnership)
{
}

void JSLabel::set_label(const OUString& rText)
{
    SalInstanceLabel::set_label(rText);
    sendUpdate();
};

JSButton::JSButton(JSDialogSender* pSender, ::Button* pButton, SalInstanceBuilder* pBuilder,
                   bool bTakeOwnership)
    : JSWidget<SalInstanceButton, ::Button>(pSender, pButton, pBuilder, bTakeOwnership)
{
}

void JSButton::set_label(const OUString& rText)
{
    OUString aPreviousLabel = get_label();
    SalInstanceButton::set_label(rText);
    if (aPreviousLabel != rText)
        sendUpdate();
}

void JSButton::set_from_icon_name(const OUString& rIconName)
{
    SalInstanceButton::set_from_icon_name(rIconName);
    if (!m_sIconName || *m_sIconName != rIconName)
    {
        m_sIconName = rIconName;
        sendUpdate();
    }
}

void JSButton::set_image(VirtualDevice* pDevice)
{
    SalInstanceButton::set_image(pDevice);
    sendUpdate();
}

JSLinkButton::JSLinkButton(JSDialogSender* pSender, ::FixedHyperlink* pButton,
                           SalInstanceBuilder* pBuilder, bool bTakeOwnership)
    : JSWidget<SalInstanceLinkButton, ::FixedHyperlink>(pSender, pButton, pBuilder, bTakeOwnership)
{
}

JSToggleButton::JSToggleButton(JSDialogSender* pSender, ::PushButton* pButton,
                               SalInstanceBuilder* pBuilder, bool bTakeOwnership)
    : JSWidget<SalInstanceToggleButton, ::PushButton>(pSender, pButton, pBuilder, bTakeOwnership)
{
}

void JSToggleButton::do_set_active(bool active)
{
    SalInstanceToggleButton::do_set_active(active);
    sendUpdate();
}

JSEntry::JSEntry(JSDialogSender* pSender, ::Edit* pEntry, SalInstanceBuilder* pBuilder,
                 bool bTakeOwnership)
    : JSWidget<SalInstanceEntry, ::Edit>(pSender, pEntry, pBuilder, bTakeOwnership)
{
}

void JSEntry::do_set_text(const OUString& rText)
{
    SalInstanceEntry::do_set_text(rText);
    sendUpdate();
}

void JSEntry::set_text_without_notify(const OUString& rText)
{
    disable_notify_events();
    SalInstanceEntry::do_set_text(rText);
    enable_notify_events();
}

void JSEntry::replace_selection(const OUString& rText)
{
    SalInstanceEntry::replace_selection(rText);
    sendUpdate();
}

void JSEntry::set_width_chars(int nChars)
{
    SalInstanceEntry::set_width_chars(nChars);
    sendUpdate();
}

void JSEntry::set_visibility(bool bVisible)
{
    SalInstanceEntry::set_visibility(bVisible);
    sendUpdate();
}

JSListBox::JSListBox(JSDialogSender* pSender, ::ListBox* pListBox, SalInstanceBuilder* pBuilder,
                     bool bTakeOwnership)
    : JSWidget<SalInstanceComboBoxWithoutEdit, ::ListBox>(pSender, pListBox, pBuilder,
                                                          bTakeOwnership)
{
}

void JSListBox::insert(int pos, const OUString& rStr, const OUString* pId,
                       const OUString* pIconName, VirtualDevice* pImageSurface)
{
    SalInstanceComboBoxWithoutEdit::insert(pos, rStr, pId, pIconName, pImageSurface);
    sendUpdate();
}

void JSListBox::remove(int pos)
{
    SalInstanceComboBoxWithoutEdit::remove(pos);
    sendUpdate();
}

void JSListBox::do_set_active(int pos)
{
    SalInstanceComboBoxWithoutEdit::do_set_active(pos);
    sendUpdate();
}

void JSListBox::do_set_active_id(const OUString& rStr)
{
    sal_uInt16 nPos = find_id(rStr);
    set_active(nPos);
}

JSComboBox::JSComboBox(JSDialogSender* pSender, ::ComboBox* pComboBox, SalInstanceBuilder* pBuilder,
                       bool bTakeOwnership)
    : JSWidget<SalInstanceComboBoxWithEdit, ::ComboBox>(pSender, pComboBox, pBuilder,
                                                        bTakeOwnership)
{
}

void JSComboBox::insert(int pos, const OUString& rStr, const OUString* pId,
                        const OUString* pIconName, VirtualDevice* pImageSurface)
{
    SalInstanceComboBoxWithEdit::insert(pos, rStr, pId, pIconName, pImageSurface);
    sendUpdate();
}

void JSComboBox::remove(int pos)
{
    SalInstanceComboBoxWithEdit::remove(pos);
    sendUpdate();
}

void JSComboBox::set_entry_text_without_notify(const OUString& rText)
{
    SalInstanceComboBoxWithEdit::set_entry_text(rText);
}

void JSComboBox::set_entry_text(const OUString& rText)
{
    SalInstanceComboBoxWithEdit::set_entry_text(rText);

    std::unique_ptr<jsdialog::ActionDataMap> pMap = std::make_unique<jsdialog::ActionDataMap>();
    (*pMap)[ACTION_TYPE ""_ostr] = u"setText"_ustr;
    (*pMap)["text"_ostr] = rText;
    sendAction(std::move(pMap));
}

void JSComboBox::do_set_active(int pos)
{
    if (pos == get_active())
        return;

    SalInstanceComboBoxWithEdit::do_set_active(pos);

    std::unique_ptr<jsdialog::ActionDataMap> pMap = std::make_unique<jsdialog::ActionDataMap>();
    (*pMap)[ACTION_TYPE ""_ostr] = u"select"_ustr;
    (*pMap)["position"_ostr] = OUString::number(pos);
    sendAction(std::move(pMap));
}

void JSComboBox::do_set_active_id(const OUString& rStr)
{
    sal_uInt16 nPos = find_id(rStr);
    do_set_active(nPos);
}

bool JSComboBox::changed_by_direct_pick() const { return m_bChangedByDirectPick; }

void JSComboBox::notifyChangedByDirectPick()
{
    m_bChangedByDirectPick = true;
    comphelper::ScopeGuard aGuard([this] { m_bChangedByDirectPick = false; });
    signal_changed();
}

void JSComboBox::render_entry(int pos, int dpiscale)
{
    if (pos < 0 || pos >= get_count())
    {
        // The entries can change while a render request is in flight, for example when the
        // widget is built again and is not filled yet. Send the current state of the widget.
        sendUpdate(true);
        return;
    }

    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITH_ALPHA);
    pDevice->SetDPIX(96.0 * dpiscale / 100);
    pDevice->SetDPIY(96.0 * dpiscale / 100);

    Size aRenderSize = signal_custom_get_size(*pDevice);
    pDevice->SetOutputSize(aRenderSize);

    signal_custom_render(*pDevice, tools::Rectangle(Point(0, 0), aRenderSize), false, get_id(pos));

    Bitmap aImage = pDevice->GetBitmap(Point(0, 0), aRenderSize);

    std::unique_ptr<jsdialog::ActionDataMap> pMap = std::make_unique<jsdialog::ActionDataMap>();
    if (OnDemandRenderingHandler::imageToActionData(aImage, pos, *pMap))
        sendAction(std::move(pMap));
}

JSNotebook::JSNotebook(JSDialogSender* pSender, ::TabControl* pControl,
                       SalInstanceBuilder* pBuilder, bool bTakeOwnership)
    : JSWidget<SalInstanceNotebook, ::TabControl>(pSender, pControl, pBuilder, bTakeOwnership)
{
}

void JSNotebook::remove_page(const OUString& rIdent)
{
    SalInstanceNotebook::remove_page(rIdent);
    sendFullUpdate();
}

void JSNotebook::insert_page(const OUString& rIdent, const OUString& rLabel, int nPos,
                             const OUString* pIconName)
{
    SalInstanceNotebook::insert_page(rIdent, rLabel, nPos, pIconName);
    sendFullUpdate();
}

JSVerticalNotebook::JSVerticalNotebook(JSDialogSender* pSender, ::VerticalTabControl* pControl,
                                       SalInstanceBuilder* pBuilder, bool bTakeOwnership)
    : JSWidget<SalInstanceVerticalNotebook, ::VerticalTabControl>(pSender, pControl, pBuilder,
                                                                  bTakeOwnership)
{
}

void JSVerticalNotebook::remove_page(const OUString& rIdent)
{
    SalInstanceVerticalNotebook::remove_page(rIdent);
    sendFullUpdate();
}

void JSVerticalNotebook::insert_page(const OUString& rIdent, const OUString& rLabel, int nPos,
                                     const OUString* pIconName)
{
    SalInstanceVerticalNotebook::insert_page(rIdent, rLabel, nPos, pIconName);
    sendFullUpdate();
}

JSSpinButton::JSSpinButton(JSDialogSender* pSender, ::FormattedField* pSpin,
                           SalInstanceBuilder* pBuilder, bool bTakeOwnership)
    : JSWidget<SalInstanceSpinButton, ::FormattedField>(pSender, pSpin, pBuilder, bTakeOwnership)
    , m_xFormattedField(pSpin)
{
    // a spin button without a unit says so, so the client formats its number itself instead of
    // guessing a unit from the text; weld::MetricSpinButton then sets its own unit
    m_xFormattedField->SetValueUnit(FieldUnit::NONE);
}

// The value of a text the field shows, without changing the value the field holds
std::optional<double> JSSpinButton::parseValue(const OUString& rText)
{
    double fValue = 0;
    switch (parse_text(rText, &fValue))
    {
        case TRISTATE_TRUE:
            return fValue;
        case TRISTATE_FALSE:
            return {};
        case TRISTATE_INDET:
            break;
    }
    return m_rFormatter.ParseText(rText);
}

// The value goes as a number in the neutral locale, and as an empty text for a field without
// a value, so the client formats it in its own locale
void JSSpinButton::sendValue(std::optional<double> oValue)
{
    std::unique_ptr<jsdialog::ActionDataMap> pMap = std::make_unique<jsdialog::ActionDataMap>();
    (*pMap)[ACTION_TYPE ""_ostr] = u"setValue"_ustr;
    (*pMap)["value"_ostr] = oValue ? OUString::number(*oValue) : OUString();
    sendAction(std::move(pMap));
}

void JSSpinButton::do_set_text(const OUString& rText)
{
    SalInstanceSpinButton::do_set_text(rText);

    // an empty text is a field without a value, and a text of a number, like the formatter
    // gives, is a value too; only other text goes as it is
    if (rText.isEmpty())
    {
        sendValue({});
        return;
    }

    if (std::optional<double> oValue = parseValue(rText))
    {
        sendValue(oValue);
        return;
    }

    std::unique_ptr<jsdialog::ActionDataMap> pMap = std::make_unique<jsdialog::ActionDataMap>();
    (*pMap)[ACTION_TYPE ""_ostr] = u"setText"_ustr;
    (*pMap)["text"_ostr] = rText;
    sendAction(std::move(pMap));
}

void JSSpinButton::set_floating_point_value(double fValue)
{
    SalInstanceSpinButton::set_floating_point_value(fValue);
    sendValue(m_rFormatter.GetValue());
}

void JSSpinButton::set_floating_point_range(double fMin, double fMax)
{
    SalInstanceSpinButton::set_floating_point_range(fMin, fMax);
    sendUpdate();
}

void JSSpinButton::set_digits(unsigned int digits)
{
    const bool bChanged = digits != get_digits();
    SalInstanceSpinButton::set_digits(digits);
    if (bChanged)
        sendUpdate();
}

// The unit and the decimal places reach the client with the next update of the field, also for
// a field the client built from its own description, as in the notebookbar
void JSSpinButton::set_value_unit(FieldUnit eUnit)
{
    if (m_xFormattedField->GetValueUnit() == eUnit)
        return;

    m_xFormattedField->SetValueUnit(eUnit);
    sendUpdate();
}

JSFormattedSpinButton::JSFormattedSpinButton(JSDialogSender* pSender, ::FormattedField* pSpin,
                                             SalInstanceBuilder* pBuilder, bool bTakeOwnership)
    : JSWidget<SalInstanceFormattedSpinButton, ::FormattedField>(pSender, pSpin, pBuilder,
                                                                 bTakeOwnership)
    , m_pFmtSpin(pSpin)
{
}

void JSFormattedSpinButton::do_set_text(const OUString& rText)
{
    if (!m_pFmtSpin)
        return;

    disable_notify_events();
    // A time formatter passes its formatted text, such as 14:05:30. The field shows that text as it
    // is, and the formatter parses it back into a time.
    if (dynamic_cast<weld::TimeFormatter*>(&m_pFmtSpin->GetFormatter()))
        SalInstanceFormattedSpinButton::do_set_text(rText);
    else
        m_pFmtSpin->SetValueFromString(rText);
    enable_notify_events();

    sendUpdate();
}

void JSFormattedSpinButton::set_text_without_notify(const OUString& rText)
{
    disable_notify_events();
    SalInstanceFormattedSpinButton::do_set_text(rText);
    enable_notify_events();
}

JSMessageDialog::JSMessageDialog(JSDialogSender* pSender, ::MessageDialog* pDialog,
                                 SalInstanceBuilder* pBuilder, bool bTakeOwnership)
    : JSWidget<SalInstanceMessageDialog, ::MessageDialog>(pSender, pDialog, pBuilder,
                                                          bTakeOwnership)
{
}

JSMessageDialog::JSMessageDialog(::MessageDialog* pDialog, SalInstanceBuilder* pBuilder,
                                 bool bTakeOwnership)
    : JSWidget<SalInstanceMessageDialog, ::MessageDialog>(nullptr, pDialog, pBuilder,
                                                          bTakeOwnership)
    , m_pOwnedSender(new JSDialogSender(pDialog, pDialog, u"dialog"_ustr))
{
    m_pSender = m_pOwnedSender.get();

    if (pBuilder)
        return;

    m_sWindowId = OUString::number(m_xMessageDialog->GetKitWindowId());

    if (::OKButton* pOKBtn
        = dynamic_cast<::OKButton*>(m_xMessageDialog->get_widget_for_response(RET_OK)))
    {
        m_pOK.reset(new JSButton(m_pSender, pOKBtn, nullptr, false));
        JSInstanceBuilder::RememberWidget(m_sWindowId, pOKBtn->get_id(), m_pOK.get());
        m_pOK->connect_clicked(LINK(this, JSMessageDialog, OKHdl));
    }

    if (::CancelButton* pCancelBtn
        = dynamic_cast<::CancelButton*>(m_xMessageDialog->get_widget_for_response(RET_CANCEL)))
    {
        m_pCancel.reset(new JSButton(m_pSender, pCancelBtn, nullptr, false));
        JSInstanceBuilder::RememberWidget(m_sWindowId, pCancelBtn->get_id(), m_pCancel.get());
        m_pCancel->connect_clicked(LINK(this, JSMessageDialog, CancelHdl));
    }
}

JSMessageDialog::~JSMessageDialog()
{
    if (!m_pBuilder)
    {
        // For Message Dialogs created from Application::CreateMessageDialog
        // (where there is no builder to take care of this for us) explicitly
        // remove this window id on tear down
        JSInstanceBuilder::Widgets().Forget(m_sWindowId);
    }
}

void JSMessageDialog::RememberMessageDialog()
{
    static constexpr OUString sWidgetName = u"__DIALOG__"_ustr;
    OUString sWindowId = OUString::number(m_xMessageDialog->GetKitWindowId());
    auto aWidgetMap = JSInstanceBuilder::Widgets().Find(sWindowId);
    if (aWidgetMap && aWidgetMap->Find(sWidgetName))
        return;

    JSInstanceBuilder::InsertWindowToMap(sWindowId);
    JSInstanceBuilder::RememberWidget(sWindowId, sWidgetName, this);
}

int JSMessageDialog::run()
{
    if (GetKitNotifier())
    {
        RememberMessageDialog();
        sendFullUpdate();
    }

    int bRet = SalInstanceMessageDialog::run();
    return bRet;
}

bool JSMessageDialog::runAsync(std::shared_ptr<weld::DialogController> const& rxOwner,
                               const std::function<void(sal_Int32)>& rEndDialogFn)
{
    bool bRet = SalInstanceMessageDialog::runAsync(rxOwner, rEndDialogFn);

    RememberMessageDialog();
    sendFullUpdate();

    return bRet;
}

bool JSMessageDialog::runAsync(std::shared_ptr<Dialog> const& rxSelf,
                               const std::function<void(sal_Int32)>& rEndDialogFn)
{
    bool bRet = SalInstanceMessageDialog::runAsync(rxSelf, rEndDialogFn);

    RememberMessageDialog();
    sendFullUpdate();

    return bRet;
}

IMPL_LINK_NOARG(JSMessageDialog, OKHdl, weld::Button&, void) { response(RET_OK); }

IMPL_LINK_NOARG(JSMessageDialog, CancelHdl, weld::Button&, void) { response(RET_CANCEL); }

void JSMessageDialog::set_primary_text(const OUString& rText)
{
    SalInstanceMessageDialog::set_primary_text(rText);
    sendFullUpdate();
}

void JSMessageDialog::set_secondary_text(const OUString& rText)
{
    SalInstanceMessageDialog::set_secondary_text(rText);
    sendFullUpdate();
}

void JSMessageDialog::response(int response)
{
    if (response == RET_HELP)
    {
        response_help(m_xWidget.get());
        return;
    }

    sendClose();
    SalInstanceMessageDialog::response(response);
}

JSCheckButton::JSCheckButton(JSDialogSender* pSender, ::CheckBox* pCheckBox,
                             SalInstanceBuilder* pBuilder, bool bTakeOwnership)
    : JSWidget<SalInstanceCheckButton, ::CheckBox>(pSender, pCheckBox, pBuilder, bTakeOwnership)
{
}

void JSCheckButton::do_set_state(TriState eState)
{
    SalInstanceCheckButton::do_set_state(eState);
    sendUpdate();
}

void JSCheckButton::set_label(const OUString& rText)
{
    SalInstanceCheckButton::set_label(rText);
    sendUpdate();
}

JSDrawingArea::JSDrawingArea(JSDialogSender* pSender, VclDrawingArea* pDrawingArea,
                             SalInstanceBuilder* pBuilder,
                             const rtl::Reference<comphelper::OAccessible>& rAlly,
                             FactoryFunction pUITestFactoryFunction, void* pUserData)
    : JSWidget<SalInstanceDrawingArea, VclDrawingArea>(pSender, pDrawingArea, pBuilder, rAlly,
                                                       std::move(pUITestFactoryFunction), pUserData,
                                                       false)
{
}

void JSDrawingArea::sendRedraw()
{
    if (!m_nFreezeCounter && m_pSender)
        m_pSender->sendRedraw(m_xWidget);
}

void JSDrawingArea::queue_draw()
{
    SalInstanceDrawingArea::queue_draw();
    sendRedraw();
}

void JSDrawingArea::queue_draw_area(int x, int y, int width, int height)
{
    SalInstanceDrawingArea::queue_draw_area(x, y, width, height);
    sendRedraw();
}

void JSDrawingArea::connect_size_allocate(const Link<const Size&, void>& rLink)
{
    m_aOwnerSizeAllocateHdl = rLink;
    SalInstanceDrawingArea::connect_size_allocate(LINK(this, JSDrawingArea, SizeAllocateHdl));
}

IMPL_LINK(JSDrawingArea, SizeAllocateHdl, const Size&, rSize, void)
{
    m_aOwnerSizeAllocateHdl.Call(rSize);
    // a desktop toolkit paints an area again at its new size, so the client gets it again too
    sendRedraw();
}

JSToolbar::JSToolbar(JSDialogSender* pSender, ::ToolBox* pToolbox, SalInstanceBuilder* pBuilder,
                     bool bTakeOwnership)
    : JSWidget<SalInstanceToolbar, ::ToolBox>(pSender, pToolbox, pBuilder, bTakeOwnership)
{
}

void JSToolbar::set_item_active(const OUString& rIdent, bool bActive)
{
    bool bWasActive = get_item_active(rIdent);
    SalInstanceToolbar::set_item_active(rIdent, bActive);

    if (bWasActive != bActive)
        sendUpdate();
}

void JSToolbar::set_item_menu(const OUString& rIdent, weld::Menu* pMenu)
{
    SalInstanceToolbar::set_item_menu(rIdent, pMenu);
    if (pMenu)
        m_aItemMenus[rIdent] = pMenu;
    else
        m_aItemMenus.erase(rIdent);
}

void JSToolbar::set_menu_item_active(const OUString& rIdent, bool bActive)
{
    // A menu does not open here, where it would wait for a choice, but in the browser, which
    // reports the choice to the menu later.
    std::map<OUString, weld::Menu*>::const_iterator it = m_aItemMenus.find(rIdent);
    if (it != m_aItemMenus.end())
    {
        if (bActive)
        {
            ToolBoxItemId nItemId = m_xToolBox->GetItemId(rIdent);
            // the item counts as active while its owner prepares the menu
            m_sStartShowIdent = m_xToolBox->GetItemCommand(nItemId);
            signal_toggle_menu(m_sStartShowIdent);
            m_sStartShowIdent.clear();
            it->second->popup_at_rect(this, m_xToolBox->GetItemRect(nItemId));
        }
        return;
    }

    bool bWasActive = get_menu_item_active(rIdent);
    SalInstanceToolbar::set_menu_item_active(rIdent, bActive);

    ToolBoxItemId nItemId = m_xToolBox->GetItemId(rIdent);
    VclPtr<vcl::Window> pFloat = m_aFloats[nItemId];

    if (!pFloat)
        return;

    // Find the popup root: the widget with a KitNotifier set by weld_popover().
    // For direct WeldToolbarPopup: pFloat->GetChild(0) has the notifier.
    // For ToolbarPopupContainer: the moved-in content at GetChild(0)->GetChild(0)
    // has it, because weld_popover() set the notifier on the WeldToolbarPopup's
    // DockingWindow child, and that widget was then moved into the container.
    vcl::Window* pPopupRoot = pFloat->GetChild(0);
    if (pPopupRoot && !pPopupRoot->GetKitNotifier() && pPopupRoot->GetChild(0))
        pPopupRoot = pPopupRoot->GetChild(0);

    if (pPopupRoot)
    {
        if (bActive)
        {
            JSInstanceBuilder::Popups().Remember(OUString::number(pPopupRoot->GetKitWindowId()),
                                                 pFloat);
            sendPopup(pPopupRoot, m_xToolBox->get_id(), rIdent);
        }
        else if (bWasActive)
        {
            JSInstanceBuilder::Popups().Forget(OUString::number(pPopupRoot->GetKitWindowId()));
            sendClosePopup(pPopupRoot->GetKitWindowId());
        }
    }
}

void JSToolbar::set_item_sensitive(const OUString& rIdent, bool bSensitive)
{
    bool bWasSensitive = get_item_sensitive(rIdent);
    SalInstanceToolbar::set_item_sensitive(rIdent, bSensitive);
    if (bWasSensitive != bSensitive)
        sendUpdate();
}

void JSToolbar::set_item_icon_name(const OUString& rIdent, const OUString& rIconName)
{
    SalInstanceToolbar::set_item_icon_name(rIdent, rIconName);
    sendUpdate();
}

void JSToolbar::set_item_image(const OUString& rIdent,
                               const cpo::uno::Reference<css::graphic::XGraphic>& rImage)
{
    SalInstanceToolbar::set_item_image(rIdent, rImage);
    if (rIdent == u".uno:ChartColorPalette"_ustr)
    {
        sendUpdate();
    }
}

JSTextView::JSTextView(JSDialogSender* pSender, ::VclMultiLineEdit* pTextView,
                       SalInstanceBuilder* pBuilder, bool bTakeOwnership)
    : JSWidget<SalInstanceTextView, ::VclMultiLineEdit>(pSender, pTextView, pBuilder,
                                                        bTakeOwnership)
{
}

void JSTextView::do_set_text(const OUString& rText)
{
    SalInstanceTextView::do_set_text(rText);
    sendUpdate();
}

void JSTextView::set_text_without_notify(const OUString& rText)
{
    disable_notify_events();
    SalInstanceTextView::do_set_text(rText);
    enable_notify_events();
}

void JSTextView::do_replace_selection(const OUString& rText)
{
    SalInstanceTextView::do_replace_selection(rText);
    sendUpdate();
}

JSTreeView::JSTreeView(JSDialogSender* pSender, ::SvTabListBox* pTreeView,
                       SalInstanceBuilder* pBuilder, bool bTakeOwnership)
    : JSWidget<SalInstanceTreeView, ::SvTabListBox>(pSender, pTreeView, pBuilder, bTakeOwnership)
{
}

void JSTreeView::set_toggle(int pos, TriState eState, int col)
{
    SvTreeListEntry* pEntry = m_xTreeView->GetEntry(nullptr, 0);

    while (pEntry && pos--)
        pEntry = m_xTreeView->Next(pEntry);

    if (pEntry)
    {
        SalInstanceTreeView::set_toggle(pEntry, eState, col);
        signal_toggled(iter_col(SalInstanceTreeIter(pEntry), col));

        sendUpdate();
    }
}

void JSTreeView::set_toggle(const weld::TreeIter& rIter, TriState bOn, int col)
{
    SalInstanceTreeView::set_toggle(rIter, bOn, col);
    sendUpdate();
}

void JSTreeView::set_sensitive(int pos, bool bSensitive, int col)
{
    SvTreeListEntry* pEntry = m_xTreeView->GetEntry(nullptr, 0);

    while (pEntry && pos--)
        pEntry = m_xTreeView->Next(pEntry);

    if (pEntry)
    {
        SalInstanceTreeView::set_sensitive(pEntry, bSensitive, col);
        sendUpdate();
    }
}

void JSTreeView::set_sensitive(const weld::TreeIter& rIter, bool bSensitive, int col)
{
    SalInstanceTreeView::set_sensitive(rIter, bSensitive, col);
    sendUpdate();
}

void JSTreeView::do_select(int pos)
{
    assert(m_xTreeView->IsUpdateMode() && "don't select when frozen");
    int nOrigPos = pos;
    if (pos == -1 || (pos == 0 && n_children() == 0))
        m_xTreeView->SelectAll(false);
    else
    {
        SvTreeListEntry* pEntry = m_xTreeView->GetEntry(nullptr, 0);

        while (pEntry && pos--)
            pEntry = m_xTreeView->Next(pEntry);

        if (pEntry)
        {
            m_xTreeView->Select(pEntry, true);
            m_xTreeView->MakeVisible(pEntry);
        }
    }

    std::unique_ptr<jsdialog::ActionDataMap> pMap = std::make_unique<jsdialog::ActionDataMap>();
    (*pMap)[ACTION_TYPE ""_ostr] = u"select"_ustr;
    (*pMap)["position"_ostr] = OUString::number(nOrigPos);
    sendAction(std::move(pMap));
}

void JSTreeView::do_select(const weld::TreeIter& rIter)
{
    SalInstanceTreeView::do_select(rIter);

    std::unique_ptr<jsdialog::ActionDataMap> pMap = std::make_unique<jsdialog::ActionDataMap>();
    const SalInstanceTreeIter& rVclIter = static_cast<const SalInstanceTreeIter&>(rIter);
    (*pMap)[ACTION_TYPE ""_ostr] = u"select"_ustr;
    (*pMap)["position"_ostr] = OUString::number(m_xTreeView->GetEntryPos(rVclIter.iter));
    sendAction(std::move(pMap));
}

weld::TreeView* JSTreeView::get_drag_source() const { return g_DragSource; }

void JSTreeView::drag_start() { g_DragSource = this; }

void JSTreeView::drag_end()
{
    css::datatransfer::dnd::XDropTarget* xDropTarget = m_xDropTarget.get();
    if (xDropTarget)
    {
        css::datatransfer::dnd::DropTargetDropEvent aEvent;
        aEvent.Source = xDropTarget;
        aEvent.Context = new JSDropTargetDropContext();
        // dummy values
        aEvent.LocationX = 50;
        aEvent.LocationY = 50;
        aEvent.DropAction = css::datatransfer::dnd::DNDConstants::ACTION_DEFAULT;
        aEvent.SourceActions = css::datatransfer::dnd::DNDConstants::ACTION_DEFAULT;

        m_xDropTarget->fire_drop(aEvent);

        sendUpdate();
        if (g_DragSource)
            g_DragSource->sendUpdate();
    }

    g_DragSource = nullptr;
}

void JSTreeView::do_insert(const weld::TreeIter* pParent, int pos, const OUString* pStr,
                           const OUString* pId, const OUString* pIconName,
                           VirtualDevice* pImageSurface, bool bChildrenOnDemand,
                           weld::TreeIter* pRet)
{
    SalInstanceTreeView::do_insert(pParent, pos, pStr, pId, pIconName, pImageSurface,
                                   bChildrenOnDemand, pRet);

    sendUpdate();
}

void JSTreeView::set_text(int row, const OUString& rText, int col)
{
    SalInstanceTreeView::set_text(row, rText, col);
    sendUpdate();
}

void JSTreeView::set_text(const weld::TreeIter& rIter, const OUString& rStr, int col)
{
    SalInstanceTreeView::set_text(rIter, rStr, col);
    sendUpdate();
}

void JSTreeView::set_font_color(int pos, const Color& rColor)
{
    SalInstanceTreeView::set_font_color(pos, rColor);
    sendUpdate();
}

void JSTreeView::set_font_color(const weld::TreeIter& rIter, const Color& rColor)
{
    SalInstanceTreeView::set_font_color(rIter, rColor);
    sendUpdate();
}

void JSTreeView::do_remove(int pos)
{
    SalInstanceTreeView::do_remove(pos);
    sendUpdate();
}

void JSTreeView::do_remove(const weld::TreeIter& rIter)
{
    SalInstanceTreeView::do_remove(rIter);
    sendUpdate();
}

void JSTreeView::do_clear()
{
    SalInstanceTreeView::do_clear();
    sendUpdate();
}

void JSTreeView::set_rows_in_parts(bool bInParts) { m_xTreeView->SetRowsInParts(bInParts); }

void JSTreeView::show_rows_around(sal_uInt32 nRow)
{
    m_xTreeView->SetMiddlePartRow(nRow);
    sendUpdate();
}

bool JSTreeView::select_row_containing(sal_uInt32 nStart, const OUString& rText)
{
    const CharClass aCharClass(Application::GetSettings().GetLanguageTag());
    const OUString aText = aCharClass.lowercase(rText);
    const sal_uInt32 nRows = n_children();
    bool bFound = false;
    for (sal_uInt32 i = 0; i < nRows && !bFound; ++i)
    {
        const sal_uInt32 nRow = (nStart + i) % nRows;
        if (aCharClass.lowercase(get_text(nRow)).indexOf(aText) == -1)
            continue;
        // The update below carries the selection, in place of an action for each step.
        m_xTreeView->SelectAll(false);
        SalInstanceTreeView::do_select(nRow);
        SalInstanceTreeView::do_set_cursor(nRow);
        m_xTreeView->SetMiddlePartRow(nRow);
        bFound = true;
    }
    sendUpdate();
    return bFound;
}

void JSTreeView::sendUpdate(bool bForce)
{
    // The client puts the rows of a redraw into the list it has, which keeps its scroll position.
    if (m_xTreeView->IsDumpedInParts() && !bForce)
    {
        if (!m_nFreezeCounter && m_pSender)
            m_pSender->sendRedraw(m_xWidget);
        return;
    }
    JSWidget::sendUpdate(bForce);
}

void JSTreeView::set_cursor_without_notify(const weld::TreeIter& rIter)
{
    SalInstanceTreeView::do_set_cursor(rIter);
}

void JSTreeView::do_set_cursor(const weld::TreeIter& rIter)
{
    SalInstanceTreeView::do_set_cursor(rIter);
    sendUpdate();
}

void JSTreeView::do_set_cursor(int pos)
{
    SalInstanceTreeView::do_set_cursor(pos);
    sendUpdate();
}

void JSTreeView::expand_row(const weld::TreeIter& rIter)
{
    bool bNotify = false;
    const SalInstanceTreeIter& rVclIter = static_cast<const SalInstanceTreeIter&>(rIter);
    if (!m_xTreeView->IsExpanded(rVclIter.iter))
        bNotify = true;

    SalInstanceTreeView::expand_row(rIter);

    if (bNotify)
        sendUpdate();
}

void JSTreeView::collapse_row(const weld::TreeIter& rIter)
{
    bool bNotify = false;
    const SalInstanceTreeIter& rVclIter = static_cast<const SalInstanceTreeIter&>(rIter);
    if (m_xTreeView->IsExpanded(rVclIter.iter))
        bNotify = true;

    SalInstanceTreeView::collapse_row(rIter);

    if (bNotify)
        sendUpdate();
}

void JSTreeView::set_sort_order(bool bAscending)
{
    SalInstanceTreeView::set_sort_order(bAscending);
    sendUpdate();
}

void JSTreeView::set_sort_indicator(TriState eState, int col)
{
    SalInstanceTreeView::set_sort_indicator(eState, col);
    sendUpdate();
}

void JSTreeView::set_sort_column(int col)
{
    SalInstanceTreeView::set_sort_column(col);
    sendUpdate();
}

void JSTreeView::set_column_header_color(int nColumn, const Color& rColor)
{
    SalInstanceTreeView::set_column_header_color(nColumn, rColor);
    sendUpdate();
}

void JSTreeView::set_column_header_name(int nColumn, const OUString& rName)
{
    SalInstanceTreeView::set_column_header_name(nColumn, rName);
    sendUpdate();
}

void JSTreeView::clear_column_header_names()
{
    SalInstanceTreeView::clear_column_header_names();
    sendUpdate();
}

void JSTreeView::render_entry(int pos, int dpiscale)
{
    ScopedVclPtrInstance<VirtualDevice> pDevice(DeviceFormat::WITHOUT_ALPHA);
    pDevice->SetDPIX(96.0 * dpiscale / 100);
    pDevice->SetDPIY(96.0 * dpiscale / 100);

    SvTreeListEntry* pEntry = m_xTreeView->GetEntryAtAbsPos(pos);
    if (!pEntry)
    {
        // See JSIconView::render_entry: a stale position from a list rebuilt while this
        // request was in flight should not be dropped silently, or the client is left
        // waiting for an image that will never arrive.
        sendUpdate(true);
        return;
    }

    const OUString* pId = static_cast<const OUString*>(pEntry->GetUserData());
    Size aRenderSize = signal_custom_get_size(*pDevice, pId ? *pId : OUString());
    pDevice->SetOutputSize(aRenderSize);
    m_xTreeView->MakeVisible(pEntry);
    if (pId)
        signal_custom_render(*pDevice, tools::Rectangle(Point(0, 0), aRenderSize), false, *pId);

    Bitmap aImage = pDevice->GetBitmap(Point(0, 0), aRenderSize);

    std::unique_ptr<jsdialog::ActionDataMap> pMap = std::make_unique<jsdialog::ActionDataMap>();
    if (OnDemandRenderingHandler::imageToActionData(aImage, pos, *pMap))
        sendAction(std::move(pMap));
}

JSExpander::JSExpander(JSDialogSender* pSender, ::VclExpander* pExpander,
                       SalInstanceBuilder* pBuilder, bool bTakeOwnership)
    : JSWidget<SalInstanceExpander, ::VclExpander>(pSender, pExpander, pBuilder, bTakeOwnership)
{
}

void JSExpander::set_expanded(bool bExpand)
{
    SalInstanceExpander::set_expanded(bExpand);
    sendUpdate();
}

JSIconView::JSIconView(JSDialogSender* pSender, ::IconView* pIconView, SalInstanceBuilder* pBuilder,
                       bool bTakeOwnership)
    : JSWidget<SalInstanceIconView, ::IconView>(pSender, pIconView, pBuilder, bTakeOwnership)
{
}

void JSIconView::do_insert(int pos, const OUString* pStr, const OUString* pId,
                           const OUString* pIconName, weld::TreeIter* pRet)
{
    SalInstanceIconView::do_insert(pos, pStr, pId, pIconName, pRet);
    sendUpdate();
}

void JSIconView::do_insert(int pos, const OUString* pStr, const OUString* pId, const Bitmap* pIcon,
                           weld::TreeIter* pRet)
{
    SalInstanceIconView::do_insert(pos, pStr, pId, pIcon, pRet);
    sendUpdate();
}

void JSIconView::insert_separator(int pos, const OUString* pId)
{
    SalInstanceIconView::insert_separator(pos, pId);
    sendUpdate();
}

void JSIconView::do_remove(int pos)
{
    SalInstanceIconView::do_remove(pos);
    sendUpdate();
}

void JSIconView::set_image(int pos, VirtualDevice& rIcon)
{
    SalInstanceIconView::set_image(pos, rIcon);
    sendUpdate();
}

void JSIconView::set_text(int pos, const OUString& rText)
{
    SalInstanceIconView::set_text(pos, rText);
    sendUpdate();
}

void JSIconView::do_clear()
{
    SalInstanceIconView::do_clear();
    sendUpdate();
}

void JSIconView::do_select(int pos)
{
    SalInstanceIconView::do_select(pos);

    std::unique_ptr<jsdialog::ActionDataMap> pMap = std::make_unique<jsdialog::ActionDataMap>();
    (*pMap)[ACTION_TYPE ""_ostr] = u"select"_ustr;
    (*pMap)["position"_ostr] = OUString::number(pos);
    sendAction(std::move(pMap));
}

void JSIconView::do_unselect(int pos)
{
    SalInstanceIconView::do_unselect(pos);
    sendUpdate();
}

void JSIconView::render_entry(int pos, int dpiscale)
{
    OUString sImage = m_xIconView->renderEntry(pos, dpiscale);
    if (sImage.isEmpty())
    {
        // The entry list can be rebuilt concurrently with a render request that is still
        // in flight (for example a notebookbar style gallery reacting to a style sheet
        // change), so the requested position may no longer resolve to an entry by the time
        // this runs. Resend the current state instead of dropping the request, so the
        // client rebuilds its placeholders and asks again for whatever is there now.
        sendUpdate(true);
        return;
    }

    std::unique_ptr<jsdialog::ActionDataMap> pMap = std::make_unique<jsdialog::ActionDataMap>();
    (*pMap)[ACTION_TYPE ""_ostr] = u"rendered_entry"_ustr;
    (*pMap)["pos"_ostr] = OUString::number(pos);
    (*pMap)["image"_ostr] = sImage;
    sendAction(std::move(pMap));
}

JSRadioButton::JSRadioButton(JSDialogSender* pSender, ::RadioButton* pRadioButton,
                             SalInstanceBuilder* pBuilder, bool bTakeOwnership)
    : JSWidget<SalInstanceRadioButton, ::RadioButton>(pSender, pRadioButton, pBuilder,
                                                      bTakeOwnership)
{
}

void JSRadioButton::do_set_active(bool active)
{
    SalInstanceRadioButton::do_set_active(active);
    sendUpdate();
}

JSFrame::JSFrame(JSDialogSender* pSender, ::VclFrame* pFrame, SalInstanceBuilder* pBuilder,
                 bool bTakeOwnership)
    : JSWidget<SalInstanceFrame, ::VclFrame>(pSender, pFrame, pBuilder, bTakeOwnership)
{
}

JSGrid::JSGrid(JSDialogSender* pSender, ::VclGrid* pGrid, SalInstanceBuilder* pBuilder,
               bool bTakeOwnership)
    : JSWidget<SalInstanceGrid, ::VclGrid>(pSender, pGrid, pBuilder, bTakeOwnership)
{
}

void JSGrid::set_child_left_attach(weld::Widget& rWidget, int nAttach)
{
    SalInstanceGrid::set_child_left_attach(rWidget, nAttach);
    sendUpdate();
}

void JSGrid::set_child_top_attach(weld::Widget& rWidget, int nAttach)
{
    SalInstanceGrid::set_child_top_attach(rWidget, nAttach);
    sendUpdate();
}

void JSGrid::set_child_column_span(weld::Widget& rWidget, int nCols)
{
    SalInstanceGrid::set_child_column_span(rWidget, nCols);
    sendUpdate();
}

JSMenuButton::JSMenuButton(JSDialogSender* pSender, ::MenuButton* pMenuButton,
                           SalInstanceBuilder* pBuilder, bool bTakeOwnership)
    : JSWidget<SalInstanceMenuButton, ::MenuButton>(pSender, pMenuButton, pBuilder, bTakeOwnership)
{
}

void JSMenuButton::set_label(const OUString& rText)
{
    OUString aPreviousLabel = get_label();
    SalInstanceMenuButton::set_label(rText);
    if (aPreviousLabel != rText)
        sendUpdate();
}

void JSMenuButton::set_image(VirtualDevice* pDevice)
{
    SalInstanceMenuButton::set_image(pDevice);
    sendUpdate();
}

void JSMenuButton::set_image(const cpo::uno::Reference<css::graphic::XGraphic>& rImage)
{
    SalInstanceMenuButton::set_image(rImage);
    sendUpdate();
}

void JSMenuButton::do_set_active(bool bActive)
{
    SalInstanceMenuButton::do_set_active(bActive);

    VclPtr<vcl::Window> pPopup = m_xMenuButton->GetPopover();
    if (pPopup)
    {
        if (bActive)
            sendPopup(pPopup->GetChild(0), m_xMenuButton->get_id(), m_xMenuButton->get_id());
        else
            sendClosePopup(pPopup->GetChild(0)->GetKitWindowId());
    }
}

JSMenu::JSMenu(JSDialogSender* pSender, PopupMenu* pPopupMenu, SalInstanceBuilder* /*pBuilder*/,
               bool bTakeOwnership)
    : SalInstanceMenu(pPopupMenu, bTakeOwnership)
    , m_pPopupMenu(pPopupMenu)
    , m_pSender(pSender)
{
}

JSMenu::~JSMenu()
{
    if (!m_sMapId.isEmpty() && JSInstanceBuilder::Menus().Find(m_sMapId) == this)
        JSInstanceBuilder::Menus().Forget(m_sMapId);
}

OUString JSMenu::popup_at_rect(weld::Widget* pParent, const tools::Rectangle& rRect,
                               weld::Placement /*ePlace*/)
{
    // Do not block with SalInstanceMenu::popup_at_rect(pParent, rRect, ePlace);
    OUString sCancelId;
    if (weld::IconView* pIconView = dynamic_cast<weld::IconView*>(pParent); pIconView)
    {
        sCancelId = pIconView->get_selected_text();
        if (sCancelId.isEmpty())
            SAL_WARN("vcl", "No entry detected in JSMenu::popup_at_rect");
    }
    else if (weld::TreeView* pTree = dynamic_cast<weld::TreeView*>(pParent); pTree)
    {
        // we find position based on parent widget id and row text inside TreeView for context menu
        std::unique_ptr<weld::TreeIter> itEntry(pTree->make_iterator());
        if (pTree->get_dest_row_at_pos(rRect.Center(), itEntry.get(), false, false))
            sCancelId = pTree->get_text(*itEntry);
        else
            SAL_WARN("vcl", "No entry detected in JSMenu::popup_at_rect");
    }

    // A builder can have several menus, the choice goes to the one shown.
    if (!m_sMapId.isEmpty())
        JSInstanceBuilder::Menus().Remember(m_sMapId, this);

    m_pSender->sendMenu(m_pPopupMenu, pParent ? pParent->get_buildable_name() : u""_ustr, sCancelId,
                        m_nWindowId);

    // Don't return any action - simulate canceled menu
    return u""_ustr;
}

JSPopover::JSPopover(JSDialogSender* pSender, DockingWindow* pDockingWindow,
                     SalInstanceBuilder* pBuilder, bool bTakeOwnership)
    : JSWidget<SalInstancePopover, DockingWindow>(pSender, pDockingWindow, pBuilder, bTakeOwnership)
    , mnWindowId(0)
{
}

void JSPopover::popup_at_rect(weld::Widget* pParent, const tools::Rectangle& rRect,
                              weld::Placement ePlace)
{
    SalInstancePopover::popup_at_rect(pParent, rRect, ePlace);
    sendPopup(getWidget()->GetChild(0), u"_POPOVER_"_ustr, u"_POPOVER_"_ustr);
}

void JSPopover::popdown()
{
    VclPtr<vcl::Window> pPopup = JSInstanceBuilder::Popups().Find(OUString::number(mnWindowId));

    if (pPopup)
    {
        sendClosePopup(mnWindowId);
        vcl::Window::GetDockingManager()->EndPopupMode(pPopup);
    }

    if (getWidget() && getWidget()->GetChild(0))
        sendClosePopup(getWidget()->GetChild(0)->GetKitWindowId());

    SalInstancePopover::popdown();
}

JSBox::JSBox(JSDialogSender* pSender, VclBox* pBox, SalInstanceBuilder* pBuilder,
             bool bTakeOwnership)
    : JSWidget<SalInstanceBox, VclBox>(pSender, pBox, pBuilder, bTakeOwnership)
{
}

void JSBox::reorder_child(weld::Widget* pWidget, int nNewPosition)
{
    SalInstanceBox::reorder_child(pWidget, nNewPosition);
    sendFullUpdate();
}

JSCustomWidget::JSCustomWidget(JSDialogSender* pSender, VclCustomWidget* pWidget,
                               SalInstanceBuilder* pBuilder, bool bTakeOwnership)
    : JSWidget<SalInstanceCustomWidget, VclCustomWidget>(pSender, pWidget, pBuilder, bTakeOwnership)
{
}

void JSCustomWidget::send_update() { sendUpdate(); }

void JSCustomWidget::send_update_action()
{
    std::unique_ptr<jsdialog::ActionDataMap> pData = std::make_unique<jsdialog::ActionDataMap>();
    // The edit engine widget is the only client-rendered widget that patches itself in place, so
    // the action type is fixed here. A second such widget would need this made per-widget.
    (*pData)[ACTION_TYPE ""_ostr] = u"updateeditengine"_ustr;
    sendAction(std::move(pData));
}

JSImage::JSImage(JSDialogSender* pSender, FixedImage* pImage, SalInstanceBuilder* pBuilder,
                 bool bTakeOwnership)
    : JSWidget<SalInstanceImage, FixedImage>(pSender, pImage, pBuilder, bTakeOwnership)
{
}

void JSImage::set_image(VirtualDevice* pDevice)
{
    SalInstanceImage::set_image(pDevice);
    sendUpdate();
}

void JSImage::set_image(const cpo::uno::Reference<css::graphic::XGraphic>& rImage)
{
    SalInstanceImage::set_image(rImage);
    sendUpdate();
}

void JSImage::set_from_icon_name(const OUString& rIconName)
{
    SalInstanceImage::set_from_icon_name(rIconName);
    sendUpdate();
}

JSProgressBar::JSProgressBar(JSDialogSender* pSender, ::ProgressBar* pProgressBar,
                             SalInstanceBuilder* pBuilder, bool bTakeOwnership)
    : JSWidget<SalInstanceProgressBar, ::ProgressBar>(pSender, pProgressBar, pBuilder,
                                                      bTakeOwnership)
{
}

void JSProgressBar::set_percentage(int nValue)
{
    SalInstanceProgressBar::set_percentage(nValue);
    sendUpdate();
}

void JSProgressBar::set_text(const OUString& rText)
{
    SalInstanceProgressBar::set_text(rText);
    sendUpdate();
}

JSLevelBar::JSLevelBar(JSDialogSender* pSender, ::ProgressBar* pProgressBar,
                       SalInstanceBuilder* pBuilder, bool bTakeOwnership)
    : JSWidget<SalInstanceLevelBar, ::ProgressBar>(pSender, pProgressBar, pBuilder, bTakeOwnership)
{
}

void JSLevelBar::set_percentage(double fPercentage)
{
    SalInstanceLevelBar::set_percentage(fPercentage);
    sendUpdate();
}

JSScale::JSScale(JSDialogSender* pSender, ::Slider* pSlider, SalInstanceBuilder* pBuilder,
                 bool bTakeOwnership)
    : JSWidget<SalInstanceScale, ::Slider>(pSender, pSlider, pBuilder, bTakeOwnership)
{
}

void JSScale::set_value(int nValue)
{
    SalInstanceScale::set_value(nValue);
    sendUpdate();
}

// the value comes from the client, which already shows it
void JSScale::set_value_without_update(int nValue) { SalInstanceScale::set_value(nValue); }

void JSScale::set_range(int nMin, int nMax)
{
    SalInstanceScale::set_range(nMin, nMax);
    sendUpdate();
}

void JSScale::set_increments(int nStep, int nPage)
{
    SalInstanceScale::set_increments(nStep, nPage);
    sendUpdate();
}

JSCalendar::JSCalendar(JSDialogSender* pSender, ::Calendar* pCalendar, SalInstanceBuilder* pBuilder,
                       bool bTakeOwnership)
    : JSWidget<SalInstanceCalendar, ::Calendar>(pSender, pCalendar, pBuilder, bTakeOwnership)
{
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
