/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sfx2/bindings.hxx>
#include <sfx2/viewsh.hxx>
#include <sfx2/dispatch.hxx>
#include <sfx2/notebookbar/SfxNotebookBar.hxx>
#include <sfx2/kit/helper.hxx>
#include <vcl/svapp.hxx>
#include <vcl/syswin.hxx>
#include <sfx2/viewfrm.hxx>
#include <sfx2/weldutils.hxx>
#include <comphelper/processfactory.hxx>
#include <comphelper/kit.hxx>
#include <com/sun/star/frame/UnknownModuleException.hpp>
#include <com/sun/star/frame/XLayoutManager.hpp>
#include <com/sun/star/frame/XModuleManager.hpp>
#include <com/sun/star/frame/ModuleManager.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <vcl/weldutils.hxx>
#include <com/sun/star/beans/PropertyValue.hpp>
#include <com/sun/star/lang/XComponent.hpp>
#include <com/sun/star/lang/XMultiComponentFactory.hpp>
#include <comphelper/diagnose_ex.hxx>
#include <algorithm>
#include <memory>
#include <set>
#include <vector>
#include <unordered_map>
#include <vcl/WeldedTabbedNotebookbar.hxx>

using namespace sfx2;
using namespace ::cpo;
using namespace ::cpo::uno;
using namespace css::ui;
using namespace css;

constexpr OUString MENUBAR_STR = u"private:resource/menubar/menubar"_ustr;

bool SfxNotebookBar::m_bLock = false;

namespace
{

/** View specific notebook bar data */
struct NotebookBarViewData
{
    std::unique_ptr<WeldedTabbedNotebookbar> m_pWeldedWrapper;
    VclPtr<NotebookBar> m_pNotebookBar;
    std::unique_ptr<ToolbarUnoDispatcher> m_pToolbarUnoDispatcher;
    std::vector<std::unique_ptr<ToolbarUnoDispatcher>> m_aExtraToolbarUnoDispatchers;
    std::vector<cpo::uno::Reference<css::lang::XComponent>> m_aExtraPanelControllers;

    ~NotebookBarViewData()
    {
        releaseExtraPanels();

        if (m_pNotebookBar)
            m_pNotebookBar.disposeAndClear();
    }

    void releaseExtraPanels()
    {
        for (const auto& rController : m_aExtraPanelControllers)
            rController->dispose();
        m_aExtraPanelControllers.clear();
        m_aExtraToolbarUnoDispatchers.clear();
    }
};

/** The ids of the views whose notebookbar creation is posted to the main loop and has not run
    yet. */
std::vector<int> g_aViewsWithCreationPending;

/** Creates the UNO component which drives the non-toolbar widgets of a welded
    notebookbar panel, handing it the builder of that panel's .ui. */
cpo::uno::Reference<css::lang::XComponent>
CreateExtraPanelController(const OUString& rServiceName,
                           const cpo::uno::Reference<css::frame::XFrame>& rFrame,
                           SfxBindings& rBindings, weld::Toolbar& rToolbar,
                           weld::Builder& rBuilder)
{
    cpo::uno::Reference<css::awt::XWindow> xWidget(
        new weld::TransportAsXWindow(&rToolbar, &rBuilder));

    css::beans::PropertyValue aFrame;
    aFrame.Name = u"Frame"_ustr;
    aFrame.Value <<= rFrame;
    css::beans::PropertyValue aParent;
    aParent.Name = u"ParentWindow"_ustr;
    aParent.Value <<= xWidget;
    css::beans::PropertyValue aBindings;
    aBindings.Name = u"SfxBindings"_ustr;
    aBindings.Value <<= reinterpret_cast<sal_uInt64>(&rBindings);

    const cpo::uno::Sequence<cpo::uno::Any> aArguments{ cpo::uno::Any(aFrame),
                                                        cpo::uno::Any(aParent),
                                                        cpo::uno::Any(aBindings) };

    try
    {
        const cpo::uno::Reference<cpo::uno::XComponentContext>& xContext
            = comphelper::getProcessComponentContext();
        return cpo::uno::Reference<css::lang::XComponent>(
            xContext->getServiceManager()->createInstanceWithArgumentsAndContext(
                rServiceName, aArguments, xContext),
            cpo::uno::UNO_QUERY);
    }
    catch (const cpo::uno::Exception&)
    {
        TOOLS_WARN_EXCEPTION("sfx.appl", "cannot create " << rServiceName);
    }

    return nullptr;
}

/** Notebookbar instance manager is a singleton that is used for track the
 *  per-view instances of view specific data contained in NotebookBarViewData
 *  class.
 **/
class NotebookBarViewManager final
{
private:
    // map contains a view data instance for a view (SfxViewShell pointer)
    std::unordered_map<const SfxViewShell*, std::unique_ptr<NotebookBarViewData>> m_pViewDataList;

    // private constructor to prevent any other instantiation outside of get() method
    NotebookBarViewManager() = default;

    // prevent class copying
    NotebookBarViewManager(const NotebookBarViewManager&) = delete;
    NotebookBarViewManager& operator=(const NotebookBarViewManager&) = delete;

public:
    // Singleton get method - creates an instance on first get() call
    static NotebookBarViewManager& get()
    {
        static NotebookBarViewManager gNotebookBarManager;
        return gNotebookBarManager;
    }

    NotebookBarViewData& getViewData(const SfxViewShell* pViewShell)
    {
        auto aFound = m_pViewDataList.find(pViewShell);
        if (aFound != m_pViewDataList.end()) // found
            return *aFound->second;

        // Create new view data instance
        NotebookBarViewData* pViewData = new NotebookBarViewData;
        m_pViewDataList.emplace(pViewShell, std::unique_ptr<NotebookBarViewData>(pViewData));
        return *pViewData;
    }

    void removeViewData(const SfxViewShell* pViewShell)
    {
        m_pViewDataList.erase(pViewShell);
    }
};

/// The views whose notebookbar shows the Math elements.
std::set<ViewShellId>& MathElementsHosts()
{
    static std::set<ViewShellId> aHosts;
    return aHosts;
}

} // end anonymous namespace

static Reference<frame::XLayoutManager> lcl_getLayoutManager( const Reference<frame::XFrame>& xFrame )
{
    cpo::uno::Reference<css::frame::XLayoutManager> xLayoutManager;

    if (xFrame.is())
    {
        Reference<css::beans::XPropertySet> xPropSet(xFrame, UNO_QUERY);

        if (xPropSet.is())
        {
            Any aValue = xPropSet->getPropertyValue(u"LayoutManager"_ustr);
            aValue >>= xLayoutManager;
        }
    }

    return xLayoutManager;
}

void SfxNotebookBar::RemoveCurrentKitWrapper()
{
    const SfxViewShell* pViewShell = SfxViewShell::Current();
    auto& rViewData = NotebookBarViewManager::get().getViewData(pViewShell);

    if (rViewData.m_pNotebookBar)
    {
        // Calls STATIC_LINK SfxNotebookBar -> VclDisposeHdl
        // which clears the whole InstanceManager
        rViewData.m_pNotebookBar.disposeAndClear();
    }
}

void SfxNotebookBar::CloseMethod(SfxBindings& rBindings)
{
    SfxFrame& rFrame = rBindings.GetDispatcher_Impl()->GetFrame()->GetFrame();
    CloseMethod(rFrame.GetSystemWindow());
}

void SfxNotebookBar::CloseMethod(SystemWindow* /*pSysWindow*/)
{
    if (comphelper::COKit::isActive())
        RemoveCurrentKitWrapper();
}

bool SfxNotebookBar::IsActive(bool /*bConsiderSingleToolbar*/)
{
    return comphelper::COKit::isActive();
}

bool SfxNotebookBar::HostsMathElements(const SfxViewShell* pViewShell)
{
    return pViewShell && MathElementsHosts().count(pViewShell->GetViewShellId());
}

void SfxNotebookBar::SetHostsMathElements(ViewShellId nViewId, bool bHosts)
{
    if (nViewId == ViewShellId(-1))
        return;

    if (bHosts)
        MathElementsHosts().insert(nViewId);
    else
        MathElementsHosts().erase(nViewId);
}

void SfxNotebookBar::ExecMethod(SfxBindings& rBindings)
{
    StateMethod(rBindings);
}

bool SfxNotebookBar::StateMethod(SfxBindings& rBindings)
{
    SfxFrame& rFrame = rBindings.GetDispatcher_Impl()->GetFrame()->GetFrame();
    return StateMethod(rFrame.GetSystemWindow(), rFrame.GetFrameInterface());
}

bool SfxNotebookBar::StateMethod(SystemWindow* /*pSysWindow*/,
                                 const Reference<css::frame::XFrame>& /*xFrame*/)
{
    SfxViewShell* pViewShell = SfxViewShell::Current();
    if (!pViewShell)
        return false;
    return CreateForView(*pViewShell);
}

bool SfxNotebookBar::CreateForView(SfxViewShell& rViewShell)
{
    if (!comphelper::COKit::isActive())
        return false;

    auto& rViewData = NotebookBarViewManager::get().getViewData(&rViewShell);
    if (rViewData.m_pWeldedWrapper)
        return true;

    // A desktop or tablet client shows the notebookbar. A phone client shows the mobile wizard
    // instead, and a view without a known form factor belongs to no client.
    if (!rViewShell.isKitDesktop() && !rViewShell.isKitTablet())
        return false;

    SfxViewFrame& rViewFrame = rViewShell.GetViewFrame();
    SystemWindow* pSysWindow = rViewFrame.GetWindow().GetSystemWindow();
    if (!pSysWindow)
        return false;

    const Reference<frame::XFrame>& xFrame = rViewFrame.GetFrame().GetFrameInterface();
    if (!xFrame.is())
        return false;

    const cpo::uno::Reference<cpo::uno::XComponentContext>& xContext = comphelper::getProcessComponentContext();
    const Reference<frame::XModuleManager> xModuleManager  = frame::ModuleManager::create( xContext );
    OUString aModuleName = xModuleManager->identify( xFrame );
    vcl::EnumContext::Application eApp = vcl::EnumContext::GetApplicationEnum( aModuleName );

    OUString sUIDir;
    switch (eApp)
    {
        case vcl::EnumContext::Application::Writer:
            sUIDir = u"modules/swriter/ui/"_ustr;
            break;
        case vcl::EnumContext::Application::Calc:
            sUIDir = u"modules/scalc/ui/"_ustr;
            break;
        case vcl::EnumContext::Application::Impress:
            sUIDir = u"modules/simpress/ui/"_ustr;
            break;
        case vcl::EnumContext::Application::Draw:
            sUIDir = u"modules/sdraw/ui/"_ustr;
            break;
        default:
            return false;
    }

    // update the current COKit language and locale for the dialog tunneling
    comphelper::COKit::setLanguageTag(rViewShell.GetKitLanguageTag());
    comphelper::COKit::setLocale(rViewShell.GetKitLocale());

    OUString aBuf = sUIDir + "notebookbar_online.ui";
    VclPtr<NotebookBar> pNotebookBar = VclPtr<NotebookBar>::Create(pSysWindow, aBuf);
    rViewData.m_pNotebookBar = pNotebookBar;

    sal_uInt64 nWindowId = reinterpret_cast<sal_uInt64>(&rViewShell);

    std::vector<WeldedTabbedNotebookbar::ExtraPanel> aExtraPanels{
        { u"svx/ui/notebookbarshapeline.ui"_ustr, u"LineWeldedToolbar"_ustr,
          u"com.sun.star.svx.NotebookbarLineController"_ustr },
        { u"svx/ui/notebookbarpictureline.ui"_ustr, u"PictureLineWeldedToolbar"_ustr,
          OUString() },
    };

    // Only the Writer notebookbar has a Formula tab to carry Math elements
    if (eApp == vcl::EnumContext::Application::Writer)
        aExtraPanels.push_back({ u"modules/smath/ui/notebookbarelements_math.ui"_ustr,
                                 u"MathElementsWeldedToolbar"_ustr,
                                 u"com.sun.star.starmath.NotebookbarElementsController"_ustr });

    rViewData.m_pWeldedWrapper.reset(
            new WeldedTabbedNotebookbar(pNotebookBar->GetMainContainer(),
                                        pNotebookBar->GetUIFilePath(),
                                        xFrame, nWindowId, aExtraPanels));
    pNotebookBar->SetDisposeCallback(LINK(nullptr, SfxNotebookBar, VclDisposeHdl), &rViewShell);

    rViewData.m_pToolbarUnoDispatcher.reset(
        new ToolbarUnoDispatcher(rViewData.m_pWeldedWrapper->getWeldedToolbar(),
                                 rViewData.m_pWeldedWrapper->getBuilder(), xFrame));

    // Wire a UNO dispatcher for each present welded sub-toolbar
    for (auto& rExtra : rViewData.m_pWeldedWrapper->getExtraPanels())
    {
        if (!rExtra.m_xToolbar || !rExtra.m_xBuilder)
            continue;

        rViewData.m_aExtraToolbarUnoDispatchers.push_back(
            std::make_unique<ToolbarUnoDispatcher>(*rExtra.m_xToolbar,
                                                   *rExtra.m_xBuilder, xFrame));

        if (rExtra.m_aControllerService.isEmpty())
            continue;

        if (cpo::uno::Reference<css::lang::XComponent> xController
            = CreateExtraPanelController(rExtra.m_aControllerService, xFrame,
                                         rViewFrame.GetBindings(),
                                         *rExtra.m_xToolbar, *rExtra.m_xBuilder))
            rViewData.m_aExtraPanelControllers.push_back(std::move(xController));
    }

    return true;
}

void SfxNotebookBar::CreateForViewWhenIdle(SfxViewShell& rViewShell)
{
    if (!comphelper::COKit::isActive())
        return;

    // The same checks that decide whether the view gets one at all, so that nothing is posted
    // for a phone view or for a view that has its notebookbar already.
    if (!rViewShell.isKitDesktop() && !rViewShell.isKitTablet())
        return;

    const int nViewId = rViewShell.GetViewShellId().get();
    if (std::find(g_aViewsWithCreationPending.begin(), g_aViewsWithCreationPending.end(), nViewId)
        != g_aViewsWithCreationPending.end())
        return;

    if (NotebookBarViewManager::get().getViewData(&rViewShell).m_pWeldedWrapper)
        return;

    g_aViewsWithCreationPending.push_back(nViewId);

    // The view is named by its id rather than by pointer, because it can go away before the
    // event runs.
    Application::PostUserEvent(LINK(nullptr, SfxNotebookBar, CreateForViewHdl),
                               reinterpret_cast<void*>(static_cast<sal_IntPtr>(nViewId)));
}

IMPL_STATIC_LINK(SfxNotebookBar, CreateForViewHdl, void*, pData, void)
{
    const int nViewId = static_cast<int>(reinterpret_cast<sal_IntPtr>(pData));
    std::erase(g_aViewsWithCreationPending, nViewId);

    SfxViewShell* pViewShell = KitHelper::getViewOfId(nViewId);
    if (!pViewShell)
        return;

    // The item windows of the notebookbar, such as the font name box and the styles preview,
    // register their widgets under the view that is current while they are made. This runs
    // from the main loop, where the current view is the one of the last message handled, so
    // the view is made current for its build, and the view that was current comes back after.
    const SfxViewShell* pCurrentViewShell = SfxViewShell::Current();
    const int nCurrentViewId = pCurrentViewShell ? pCurrentViewShell->GetViewShellId().get() : -1;
    KitHelper::setView(nViewId);
    CreateForView(*pViewShell);
    if (nCurrentViewId >= 0 && nCurrentViewId != nViewId && KitHelper::getViewOfId(nCurrentViewId))
        KitHelper::setView(nCurrentViewId);
}

void SfxNotebookBar::ShowMenubar(bool bShow)
{
    if (m_bLock)
        return;

    m_bLock = true;

    Reference<frame::XFrame> xFrame;
    vcl::EnumContext::Application eCurrentApp = vcl::EnumContext::Application::NONE;
    const uno::Reference< cpo::uno::XComponentContext >& xContext = comphelper::getProcessComponentContext();
    const Reference<frame::XModuleManager> xModuleManager = frame::ModuleManager::create( xContext );

    if (SfxViewFrame* pViewFrm = SfxViewFrame::Current())
    {
        xFrame = pViewFrm->GetFrame().GetFrameInterface();
        eCurrentApp = vcl::EnumContext::GetApplicationEnum( xModuleManager->identify( xFrame ) );
    }

    SfxViewFrame* pViewFrame = SfxViewFrame::GetFirst();
    while( pViewFrame )
    {
        xFrame = pViewFrame->GetFrame().GetFrameInterface();
        if ( xFrame.is() )
        {
            vcl::EnumContext::Application eApp =
                    vcl::EnumContext::GetApplicationEnum( xModuleManager->identify( xFrame ) );

            if ( eApp == eCurrentApp )
            {
                const Reference<frame::XLayoutManager> xLayoutManager =
                                                        lcl_getLayoutManager( xFrame );

                if (xLayoutManager.is())
                {
                    if (xLayoutManager->getElement(MENUBAR_STR).is())
                    {
                        if (xLayoutManager->isElementVisible(MENUBAR_STR) && !bShow)
                            xLayoutManager->hideElement(MENUBAR_STR);
                        else if(!xLayoutManager->isElementVisible(MENUBAR_STR) && bShow)
                            xLayoutManager->showElement(MENUBAR_STR);
                    }
                }
            }
        }

        pViewFrame = SfxViewFrame::GetNext( *pViewFrame );
    }
    m_bLock = false;
}

void SfxNotebookBar::ToggleMenubar()
{
    SfxViewFrame* pViewFrm = SfxViewFrame::Current();
    if (!pViewFrm)
        return;

    const Reference<frame::XFrame>& xFrame = pViewFrm->GetFrame().GetFrameInterface();
    if (!xFrame.is())
        return;

    const Reference<frame::XLayoutManager> xLayoutManager =
                                            lcl_getLayoutManager(xFrame);

    if (xLayoutManager.is() && xLayoutManager->getElement(MENUBAR_STR).is())
    {
        if (xLayoutManager->isElementVisible(MENUBAR_STR))
            SfxNotebookBar::ShowMenubar(false);
        else
            SfxNotebookBar::ShowMenubar(true);
    }
}

IMPL_STATIC_LINK(SfxNotebookBar, VclDisposeHdl, const SfxViewShell*, pViewShell, void)
{
    NotebookBarViewManager::get().removeViewData(pViewShell);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
