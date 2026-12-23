/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * This file incorporates work covered by the following license notice:
 *
 *   Licensed to the Apache Software Foundation (ASF) under one or more
 *   contributor license agreements. See the NOTICE file distributed
 *   with this work for additional information regarding copyright
 *   ownership. The ASF licenses this file to you under the Apache
 *   License, Version 2.0 (the "License"); you may not use this file
 *   except in compliance with the License. You may obtain a copy of
 *   the License at http://www.apache.org/licenses/LICENSE-2.0 .
 */

#include <config_features.h>

#include <boost/property_tree/json_parser.hpp>

#include <rtl/character.hxx>
#include <sal/log.hxx>
#include <svl/stritem.hxx>
#include <svl/eitem.hxx>
#include <svl/whiter.hxx>
#include <optional>
#include <utility>
#include <vcl/svapp.hxx>
#include <vcl/toolbox.hxx>
#include <vcl/weld.hxx>
#include <svl/intitem.hxx>
#include <svtools/colorcfg.hxx>
#include <svtools/langhelp.hxx>
#include <com/sun/star/awt/XPopupMenu.hpp>
#include <com/sun/star/frame/XLayoutManager.hpp>
#include <com/sun/star/frame/ModuleManager.hpp>
#include <com/sun/star/io/IOException.hpp>
#include <com/sun/star/beans/XPropertySet.hpp>
#include <com/sun/star/embed/EmbedStates.hpp>
#include <com/sun/star/embed/EmbedMisc.hpp>
#include <com/sun/star/embed/XEmbeddedObject.hpp>
#include <com/sun/star/container/XContainerQuery.hpp>
#include <com/sun/star/frame/XStorable.hpp>
#include <com/sun/star/frame/XModel.hpp>
#include <com/sun/star/datatransfer/clipboard/XClipboard.hpp>
#include <com/sun/star/lang/XMultiServiceFactory.hpp>
#include <com/sun/star/datatransfer/clipboard/XClipboardListener.hpp>
#include <com/sun/star/datatransfer/clipboard/XClipboardNotifier.hpp>
#include <com/sun/star/drawing/XShapes.hpp>
#include <cpo/view/XRenderable.hpp>
#include <cpo/uno/Reference.hxx>
#include <com/sun/star/lang/IndexOutOfBoundsException.hpp>
#include <com/sun/star/lang/DisposedException.hpp>
#include <com/sun/star/accessibility/XAccessibleContext.hpp>
#include <com/sun/star/accessibility/XAccessibleEventBroadcaster.hpp>
#include <com/sun/star/accessibility/XAccessibleSelection.hpp>
#include <com/sun/star/accessibility/AccessibleEventId.hpp>
#include <com/sun/star/accessibility/AccessibleStateType.hpp>
#include <com/sun/star/accessibility/AccessibleRole.hpp>
#include <com/sun/star/accessibility/XAccessibleHyperlink.hpp>
#include <com/sun/star/accessibility/XAccessibleHypertext.hpp>
#include <com/sun/star/accessibility/XAccessibleText.hpp>
#include <com/sun/star/accessibility/XAccessibleTextMarkup.hpp>
#include <com/sun/star/text/TextMarkupType.hpp>
#include <com/sun/star/accessibility/XAccessibleComponent.hpp>
#include <com/sun/star/accessibility/XAccessibleExtendedAttributes.hpp>
#include <com/sun/star/accessibility/AccessibleRelationType.hpp>
#include <com/sun/star/accessibility/XAccessibleRelationSet.hpp>
#include <com/sun/star/accessibility/XAccessibleTable.hpp>
#include <cppuhelper/implbase.hxx>
#include <com/sun/star/ui/XAcceleratorConfiguration.hpp>

#include <cppuhelper/weakref.hxx>

#include <com/sun/star/accessibility/XAccessibleTextAttributes.hpp>
#include <com/sun/star/accessibility/XAccessibleTextMarkup.hpp>
#include <com/sun/star/accessibility/AccessibleTextType.hpp>
#include <com/sun/star/awt/FontSlant.hpp>
#include <com/sun/star/awt/FontStrikeout.hpp>
#include <com/sun/star/awt/FontUnderline.hpp>
#include <com/sun/star/awt/FontWeight.hpp>
#include <com/sun/star/i18n/ScriptType.hpp>
#include <com/sun/star/text/TextMarkupType.hpp>
#include <com/sun/star/util/DateTime.hpp>

#include <comphelper/OAccessible.hxx>
#include <comphelper/diagnose_ex.hxx>
#include <editeng/unoprnms.hxx>
#include <tools/debug.hxx>
#include <tools/fract.hxx>
#include <tools/urlobj.hxx>
#include <unotools/datetime.hxx>
#include <unotools/tempfile.hxx>
#include <svtools/soerr.hxx>
#include <tools/svborder.hxx>

#include <framework/actiontriggerhelper.hxx>
#include <comphelper/kit.hxx>
#include <comphelper/processfactory.hxx>
#include <comphelper/propertyvalue.hxx>
#include <comphelper/sequenceashashmap.hxx>
#include <i18nutil/scriptclass.hxx>
#include <o3tl/string_view.hxx>
#include <toolkit/helper/vclunohelper.hxx>
#include <vcl/settings.hxx>
#include <vcl/commandinfoprovider.hxx>
#include <COKit/COKit.hxx>

#include <officecfg/Setup.hxx>
#include <sfx2/app.hxx>
#include <sfx2/flatpak.hxx>
#include <sfx2/viewsh.hxx>
#include "viewimp.hxx"
#include <sfx2/sfxresid.hxx>
#include <sfx2/request.hxx>
#include <sfx2/printer.hxx>
#include <sfx2/docfile.hxx>
#include <sfx2/dispatch.hxx>
#include <sfx2/strings.hrc>
#include <sfx2/sfxbasecontroller.hxx>
#include <mailmodelapi.hxx>
#include <bluthsndapi.hxx>
#include <sfx2/viewfrm.hxx>
#include <sfx2/event.hxx>
#include <sfx2/ipclient.hxx>
#include <sfx2/sfxsids.hrc>
#include <sfx2/objface.hxx>
#include <sfx2/kit/componenthelpers.hxx>
#include <sfx2/kit/helper.hxx>
#include <sfx2/kit/callback.hxx>
#include <openuriexternally.hxx>
#include <iostream>
#include <algorithm>
#include <vector>
#include <list>
#include <libxml/xmlwriter.h>
#include <toolkit/awt/vclxmenu.hxx>
#include <unotools/calendarwrapper.hxx>
#include <unordered_map>
#include <unordered_set>

#define ShellClass_SfxViewShell
#include <sfxslots.hxx>

using namespace ::com::sun::star;
using namespace ::cpo;
using namespace ::cpo::uno;
using namespace ::com::sun::star::frame;
using namespace ::com::sun::star::beans;
using namespace ::cppu;

class SfxClipboardChangeListener : public ::cppu::WeakImplHelper<
    datatransfer::clipboard::XClipboardListener >
{
public:
    SfxClipboardChangeListener( SfxViewShell* pView, uno::Reference< datatransfer::clipboard::XClipboardNotifier > xClpbrdNtfr );

    // XEventListener
    virtual void disposing( const lang::EventObject& rEventObject ) override;

    // XClipboardListener
    virtual void changedContents( const datatransfer::clipboard::ClipboardEvent& rEventObject ) override;

    void DisconnectViewShell() { m_pViewShell = nullptr; }
    void ChangedContents();

    enum AsyncExecuteCmd
    {
        ASYNCEXECUTE_CMD_DISPOSING,
        ASYNCEXECUTE_CMD_CHANGEDCONTENTS
    };

    struct AsyncExecuteInfo
    {
        AsyncExecuteInfo( AsyncExecuteCmd eCmd, SfxClipboardChangeListener* pListener ) :
            m_eCmd( eCmd ), m_xListener( pListener ) {}

        AsyncExecuteCmd m_eCmd;
        rtl::Reference<SfxClipboardChangeListener> m_xListener;
    };

private:
    SfxViewShell* m_pViewShell;
    uno::Reference< datatransfer::clipboard::XClipboardNotifier > m_xClpbrdNtfr;
    uno::Reference< lang::XComponent > m_xCtrl;

    DECL_STATIC_LINK( SfxClipboardChangeListener, AsyncExecuteHdl_Impl, void*, void );
};

SfxClipboardChangeListener::SfxClipboardChangeListener( SfxViewShell* pView, uno::Reference< datatransfer::clipboard::XClipboardNotifier > xClpbrdNtfr )
  : m_pViewShell( nullptr ), m_xClpbrdNtfr(std::move( xClpbrdNtfr )), m_xCtrl(pView->GetController())
{
    if ( m_xCtrl.is() )
    {
        m_xCtrl->addEventListener( uno::Reference < lang::XEventListener > ( static_cast < lang::XEventListener* >( this ) ) );
        m_pViewShell = pView;
    }
    if ( m_xClpbrdNtfr.is() )
    {
        m_xClpbrdNtfr->addClipboardListener( uno::Reference< datatransfer::clipboard::XClipboardListener >(
            static_cast< datatransfer::clipboard::XClipboardListener* >( this )));
    }
}

void SfxClipboardChangeListener::ChangedContents()
{
    const SolarMutexGuard aGuard;
    if (!m_pViewShell)
        return;

    SfxBindings& rBind = m_pViewShell->GetViewFrame().GetBindings();
    rBind.Invalidate(SID_PASTE);
    rBind.Invalidate(SID_PASTE_SPECIAL);
    rBind.Invalidate(SID_CLIPBOARD_FORMAT_ITEMS);

    if (comphelper::COKit::isActive())
    {
        // In the future we might send the payload as well.
        KitHelper::notifyAllViews(COKitCallbackType::CLIPBOARD_CHANGED, ""_ostr);
    }
}

IMPL_STATIC_LINK( SfxClipboardChangeListener, AsyncExecuteHdl_Impl, void*, p, void )
{
    AsyncExecuteInfo* pAsyncExecuteInfo = static_cast<AsyncExecuteInfo*>(p);
    if ( pAsyncExecuteInfo )
    {
        if ( pAsyncExecuteInfo->m_xListener.is() )
        {
            if ( pAsyncExecuteInfo->m_eCmd == ASYNCEXECUTE_CMD_DISPOSING )
                pAsyncExecuteInfo->m_xListener->DisconnectViewShell();
            else if ( pAsyncExecuteInfo->m_eCmd == ASYNCEXECUTE_CMD_CHANGEDCONTENTS )
                pAsyncExecuteInfo->m_xListener->ChangedContents();
        }
    }
    delete pAsyncExecuteInfo;
}

void SfxClipboardChangeListener::disposing( const lang::EventObject& /*rEventObject*/ )
{
    // Either clipboard or ViewShell is going to be destroyed -> no interest in listening anymore
    uno::Reference< lang::XComponent > xCtrl( m_xCtrl );
    uno::Reference< datatransfer::clipboard::XClipboardNotifier > xNotify( m_xClpbrdNtfr );

    uno::Reference< datatransfer::clipboard::XClipboardListener > xThis( static_cast< datatransfer::clipboard::XClipboardListener* >( this ));
    if ( xCtrl.is() )
        xCtrl->removeEventListener( uno::Reference < lang::XEventListener > ( static_cast < lang::XEventListener* >( this )));
    if ( xNotify.is() )
        xNotify->removeClipboardListener( xThis );

    // Make asynchronous call to avoid locking SolarMutex which is the
    // root for many deadlocks, especially in conjunction with the "Windows"
    // based single thread apartment clipboard code!
    AsyncExecuteInfo* pInfo = new AsyncExecuteInfo( ASYNCEXECUTE_CMD_DISPOSING, this );
    if (!Application::PostUserEvent( LINK( nullptr, SfxClipboardChangeListener, AsyncExecuteHdl_Impl ), pInfo ))
        delete pInfo;
}

void SfxClipboardChangeListener::changedContents( const datatransfer::clipboard::ClipboardEvent& )
{
    // Make asynchronous call to avoid locking SolarMutex which is the
    // root for many deadlocks, especially in conjunction with the "Windows"
    // based single thread apartment clipboard code!
    AsyncExecuteInfo* pInfo = new AsyncExecuteInfo( ASYNCEXECUTE_CMD_CHANGEDCONTENTS, this );
    if (!Application::PostUserEvent( LINK( nullptr, SfxClipboardChangeListener, AsyncExecuteHdl_Impl ), pInfo ))
        delete pInfo;
}

namespace
{
struct TableSizeType
{
    sal_Int32 nRowCount;
    sal_Int32 nColCount;
};

// The table held by a Writer frame that only exists for a floating table
uno::Reference<accessibility::XAccessibleContext>
getFloatingTable(const uno::Reference<accessibility::XAccessibleContext>& xContext)
{
    if (xContext->getAccessibleRole() != accessibility::AccessibleRole::TEXT_FRAME
        || xContext->getAccessibleChildCount() < 1)
        return {};
    const auto xAttributes = xContext.query<accessibility::XAccessibleExtendedAttributes>();
    if (!xAttributes.is() || xAttributes->getExtendedAttributes().indexOf("floating-table:true") < 0)
        return {};
    const uno::Reference<accessibility::XAccessible> xChild = xContext->getAccessibleChild(0);
    uno::Reference<accessibility::XAccessibleContext> xTable
        = xChild.is() ? xChild->getAccessibleContext() : nullptr;
    if (!xTable.is() || xTable->getAccessibleRole() != accessibility::AccessibleRole::TABLE)
        return {};
    return xTable;
}

OUString getSelectionName(const uno::Reference<accessibility::XAccessibleContext>& xContext)
{
    // a floating table is presented as the table, not as the frame holding it
    if (const auto xTable = getFloatingTable(xContext))
        return getSelectionName(xTable);
    OUString sName = xContext->getAccessibleName().trim();
    if (sName == "GraphicObjectShape")
        return u"Graphic"_ustr;
    return sName;
}
}

typedef std::list<uno::Reference<accessibility::XAccessibleTable>> XAccessibleTableList;

namespace
{
constexpr
bool isText(sal_Int16 nRole)
{
    return nRole == accessibility::AccessibleRole::DOCUMENT_TEXT;
}

bool isShape(const uno::Reference<accessibility::XAccessible>& xAccessible)
{
    if (!xAccessible.is())
        return false;
    const uno::Reference<accessibility::XAccessibleContext> xContext
        = xAccessible->getAccessibleContext();
    return xContext.is() && xContext->getAccessibleRole() == accessibility::AccessibleRole::SHAPE;
}

constexpr
bool isSpreadsheet(sal_Int16 nRole)
{
    return nRole == accessibility::AccessibleRole::DOCUMENT_SPREADSHEET;
}

constexpr
bool isPresentation(sal_Int16 nRole)
{
    return nRole == accessibility::AccessibleRole::DOCUMENT_PRESENTATION;
}

constexpr
bool isDocument(sal_Int16 nRole)
{
    return isText(nRole) || isSpreadsheet(nRole) || isPresentation(nRole);
}

bool hasState(const accessibility::AccessibleEventObject& aEvent, ::sal_Int64 nState)
{
    bool res = false;
    uno::Reference< accessibility::XAccessibleContext > xContext(aEvent.Source, uno::UNO_QUERY);
    if (xContext.is())
    {
        ::sal_Int64 nStateSet = xContext->getAccessibleStateSet();
        res = (nStateSet & nState) != 0;
    }
    return res;
}

bool isFocused(const accessibility::AccessibleEventObject& aEvent)
{
    return hasState(aEvent, accessibility::AccessibleStateType::FOCUSED);
}

uno::Reference<accessibility::XAccessibleContext>
getParentContext(const uno::Reference<accessibility::XAccessibleContext>& xContext)
{
    uno::Reference<accessibility::XAccessibleContext> xParentContext;
    uno::Reference<accessibility::XAccessible> xParent = xContext->getAccessibleParent();
    if (xParent.is())
        xParentContext = uno::Reference<accessibility::XAccessibleContext>(xParent, uno::UNO_QUERY);
    return xParentContext;
}

OUString selectionEventTypeToString(sal_Int16 nEventId)
{
    using namespace accessibility;
    switch(nEventId)
    {
        case AccessibleEventId::SELECTION_CHANGED:
            return u"create"_ustr;
        case AccessibleEventId::SELECTION_CHANGED_ADD:
            return u"add"_ustr;
        case AccessibleEventId::SELECTION_CHANGED_REMOVE:
            return u"remove"_ustr;
        default:
            return u""_ustr;
    }
}

bool selectionHasToBeNotified(const uno::Reference<accessibility::XAccessibleContext>& xContext,
                              sal_Int16 nDocumentType)
{
    sal_Int16 nRole = xContext->getAccessibleRole();
    return
        nRole == accessibility::AccessibleRole::GRAPHIC ||
        nRole == accessibility::AccessibleRole::EMBEDDED_OBJECT ||
        nRole == accessibility::AccessibleRole::SHAPE ||
        nRole == accessibility::AccessibleRole::TEXT_FRAME ||
        (nRole == accessibility::AccessibleRole::TABLE && isPresentation(nDocumentType));
}

// Whether text whose parent has the role nRole is edited inside a selected object, which the user
// enters first: a shape, or the cell of a table on a slide.
bool hasToBeActiveForEditing(sal_Int16 nRole, sal_Int16 nDocumentType)
{
    return nRole == accessibility::AccessibleRole::SHAPE
           || (nRole == accessibility::AccessibleRole::TABLE_CELL && isPresentation(nDocumentType));
}

sal_Int16 getParentRole(const uno::Reference<accessibility::XAccessibleContext>& xContext)
{
    sal_Int16 nRole = 0;
    if (xContext.is())
    {
        uno::Reference<accessibility::XAccessibleContext> xParentContext = getParentContext(xContext);
        if (xParentContext.is())
            nRole = xParentContext->getAccessibleRole();
    }
    return nRole;
}

sal_Int64 getAccessibleSiblingCount(const Reference<accessibility::XAccessibleContext>& xContext)
{
    if (!xContext.is())
        return -1;

    sal_Int64 nChildCount = 0;
    Reference<accessibility::XAccessible> xParent = xContext->getAccessibleParent();
    if (xParent.is())
    {
        Reference<accessibility::XAccessibleContext> xParentContext = xParent->getAccessibleContext();
        if (xParentContext.is())
        {
            nChildCount = xParentContext->getAccessibleChildCount();
        }
    }
    return nChildCount - 1;
}

uno::Reference<accessibility::XAccessibleTable>
firstTablePiece(const uno::Reference<accessibility::XAccessibleTable>& xTable);

// Put in rAncestorList all ancestors of xTable up to xAncestorTable or
// up to the first not-a-table ancestor if xAncestorTable is not an ancestor.
// xTable is included in the list, xAncestorTable is not included.
// The list is ordered from the ancient ancestor to xTable.
// Return true if xAncestorTable is an ancestor of xTable.
// A table split across pages is named by its first page's piece.
bool getAncestorList(XAccessibleTableList& rAncestorList,
                     const uno::Reference<accessibility::XAccessibleTable>& xTable,
                     const uno::Reference<accessibility::XAccessibleTable>& xAncestorTable = uno::Reference<accessibility::XAccessibleTable>())
{
    uno::Reference<accessibility::XAccessibleTable> xCurrentTable = xTable;
    while (xCurrentTable.is() && firstTablePiece(xCurrentTable) != xAncestorTable)
    {
        rAncestorList.push_front(firstTablePiece(xCurrentTable));

        uno::Reference<accessibility::XAccessibleContext> xContext(xCurrentTable, uno::UNO_QUERY);
        xCurrentTable.clear();
        if (xContext.is())
        {
            uno::Reference<accessibility::XAccessible> xParent;
            try
            {
                xParent = xContext->getAccessibleParent();
            }
            // a deleted table has no parent left
            catch (const lang::DisposedException&)
            {
            }
            uno::Reference<accessibility::XAccessibleContext> xParentContext(xParent, uno::UNO_QUERY);
            if (xParentContext.is()
                    && xParentContext->getAccessibleRole() == accessibility::AccessibleRole::TABLE_CELL)
            {
                uno::Reference<accessibility::XAccessible> xCellParent = xParentContext->getAccessibleParent();
                if (xCellParent.is())
                {
                    xCurrentTable = uno::Reference<accessibility::XAccessibleTable>(xCellParent, uno::UNO_QUERY);
                }
            }
        }
    }

    return xCurrentTable.is() && firstTablePiece(xCurrentTable) == xAncestorTable;
}

void lookForParentTable(const uno::Reference<accessibility::XAccessibleContext>& xContext,
                        uno::Reference<accessibility::XAccessibleTable>& xTable,
                        sal_Int64& nChildIndex)
{
    using namespace accessibility;
    uno::Reference<XAccessibleContext> xParentContext = getParentContext(xContext);
    if (xParentContext.is() && xParentContext->getAccessibleRole() == AccessibleRole::TABLE_CELL)
    {
        uno::Reference<XAccessible> xCellParent = xParentContext->getAccessibleParent();
        if (xCellParent.is())
        {
            xTable = uno::Reference<XAccessibleTable>(xCellParent, uno::UNO_QUERY);
            if (xTable.is())
            {
                nChildIndex = xParentContext->getAccessibleIndexInParent();
            }
        }
    }
}

OUString truncateText(std::u16string_view sText, sal_Int32 nNewLength)
{
    // truncate test to given length
    std::u16string_view sNewText = sText.substr(0, nNewLength);
    // try to truncate at a word
    size_t nLastPos = sNewText.rfind(u" ");
    if (nLastPos != 0 && nLastPos != std::u16string_view::npos)
        sNewText = sNewText.substr(0, nLastPos);
    return OUString(sNewText);
}

std::string stateSetToString(::sal_Int64 stateSet)
{
    static const std::string states[35] = {
            "ACTIVE", "ARMED", "BUSY", "CHECKED", "DEFUNC",
            "EDITABLE", "ENABLED", "EXPANDABLE", "EXPANDED", "FOCUSABLE",
            "FOCUSED", "HORIZONTAL", "ICONIFIED", "INDETERMINATE", "MANAGES_DESCENDANTS",
            "MODAL", "MULTI_LINE", "MULTI_SELECTABLE", "OPAQUE", "PRESSED",
            "RESIZABLE", "SELECTABLE", "SELECTED", "SENSITIVE", "SHOWING",
            "SINGLE_LINE", "STALE", "TRANSIENT", "VERTICAL", "VISIBLE",
            "MOVEABLE", "DEFAULT", "OFFSCREEN", "COLLAPSE", "CHECKABLE"
    };

    if (stateSet == 0)
        return "INVALID";
    ::sal_Int64 state = 1;
    std::string s;
    for (int i = 0; i < 35; ++i)
    {
        if (stateSet & state)
        {
            s += states[i];
            s += "|";
        }
        state <<= 1;
    }
    return s;
}

void aboutView(std::string msg,  const void* pInstance, const SfxViewShell* pViewShell)
{
    if (!pViewShell)
        return;

    SAL_INFO("kit.a11y", ">>> " << msg << ": instance: " << pInstance
            << ", VIED ID: " <<  pViewShell->GetViewShellId().get() << " <<<");
}

void aboutEvent(std::string msg, const accessibility::AccessibleEventObject& aEvent)
{
    try
    {
        uno::Reference< accessibility::XAccessible > xSource(aEvent.Source, uno::UNO_QUERY);
        if (xSource.is())
        {
            uno::Reference< accessibility::XAccessibleContext > xContext =
                    xSource->getAccessibleContext();

            if (xContext.is())
            {
                SAL_INFO("kit.a11y", msg << ": event id: " << aEvent.EventId
                        << "\n  xSource: " << xSource.get()
                        << "\n  role: " << xContext->getAccessibleRole()
                        << "\n  name: " << xContext->getAccessibleName()
                        << "\n  index in parent: " << xContext->getAccessibleIndexInParent()
                        << "\n  state set: " << stateSetToString(xContext->getAccessibleStateSet())
                        << "\n  parent: " << xContext->getAccessibleParent().get()
                        << "\n  child count: " << xContext->getAccessibleChildCount());
            }
            else
            {
                SAL_INFO("kit.a11y", msg << ": event id: " << aEvent.EventId
                                         << ", no accessible context!");
            }
        }
        else
        {
            SAL_INFO("kit.a11y", msg << ": event id: " << aEvent.EventId
                                     << ", no accessible source!");
        }
        uno::Reference< accessibility::XAccessible > xOldValue;
        aEvent.OldValue >>= xOldValue;
        if (xOldValue.is())
        {
            uno::Reference< accessibility::XAccessibleContext > xContext =
                    xOldValue->getAccessibleContext();

            if (xContext.is())
            {
                SAL_INFO("kit.a11y", msg << ": "
                           "\n  xOldValue: " << xOldValue.get()
                        << "\n  role: " << xContext->getAccessibleRole()
                        << "\n  name: " << xContext->getAccessibleName()
                        << "\n  index in parent: " << xContext->getAccessibleIndexInParent()
                        << "\n  state set: " << stateSetToString(xContext->getAccessibleStateSet())
                        << "\n  parent: " << xContext->getAccessibleParent().get()
                        << "\n  child count: " << xContext->getAccessibleChildCount());
            }
        }
        uno::Reference< accessibility::XAccessible > xNewValue;
        aEvent.NewValue >>= xNewValue;
        if (xNewValue.is())
        {
            uno::Reference< accessibility::XAccessibleContext > xContext =
                    xNewValue->getAccessibleContext();

            if (xContext.is())
            {
                SAL_INFO("kit.a11y", msg << ": "
                           "\n  xNewValue: " << xNewValue.get()
                        << "\n  role: " << xContext->getAccessibleRole()
                        << "\n  name: " << xContext->getAccessibleName()
                        << "\n  index in parent: " << xContext->getAccessibleIndexInParent()
                        << "\n  state set: " << stateSetToString(xContext->getAccessibleStateSet())
                        << "\n  parent: " << xContext->getAccessibleParent().get()
                        << "\n  child count: " << xContext->getAccessibleChildCount());
            }
        }
    }
    catch( const lang::IndexOutOfBoundsException& /*e*/ )
    {
        KIT_WARN("kit.a11y", "Focused object has invalid index in parent");
    }
}

uno::Reference<accessibility::XAccessibleContext>
flowNeighbour(const uno::Reference<accessibility::XAccessibleContext>& xContext,
              accessibility::AccessibleRelationType eType)
{
    uno::Reference<accessibility::XAccessibleRelationSet> xRelations
        = xContext->getAccessibleRelationSet();
    if (!xRelations.is())
        return {};
    const accessibility::AccessibleRelation aRelation = xRelations->getRelationByType(eType);
    if (!aRelation.TargetSet.hasElements() || !aRelation.TargetSet[0].is())
        return {};
    return aRelation.TargetSet[0]->getAccessibleContext();
}

enum class WindowSide
{
    Above,
    Inside,
    Below,
    NotLaidOut,
    Unknown
};

// getLocationOnScreen, unlike getBounds, puts a table cell's paragraphs on the parent's scale.
WindowSide windowSide(const uno::Reference<accessibility::XAccessibleContext>& xContext,
                      const css::awt::Point& rParentOnScreen, sal_Int32 nTop, sal_Int32 nBottom)
{
    uno::Reference<accessibility::XAccessibleComponent> xComponent(xContext, uno::UNO_QUERY);
    if (!xComponent.is())
        return WindowSide::Unknown;
    const sal_Int32 nY = xComponent->getLocationOnScreen().Y - rParentOnScreen.Y;
    const sal_Int32 nHeight = xComponent->getSize().Height;
    // Writer leaves a paragraph it has not laid out yet at the origin, with no height.
    if (nY <= 0 && nHeight <= 1)
        return WindowSide::NotLaidOut;
    if (nY + nHeight < nTop)
        return WindowSide::Above;
    if (nY > nBottom)
        return WindowSide::Below;
    return WindowSide::Inside;
}

// Writer gives a heading or a block quote paragraph its own role.
bool isParagraphRole(sal_Int16 nRole)
{
    return nRole == accessibility::AccessibleRole::PARAGRAPH
           || nRole == accessibility::AccessibleRole::HEADING
           || nRole == accessibility::AccessibleRole::BLOCK_QUOTE;
}

// A paragraph in a table cell is read in the flow of the text the table is in.
uno::Reference<accessibility::XAccessible>
textRoot(const uno::Reference<accessibility::XAccessibleContext>& xContext)
{
    uno::Reference<accessibility::XAccessible> xParent = xContext->getAccessibleParent();
    while (xParent.is())
    {
        uno::Reference<accessibility::XAccessibleContext> xParentContext
            = xParent->getAccessibleContext();
        if (!xParentContext.is())
            break;
        const sal_Int16 nRole = xParentContext->getAccessibleRole();
        if (nRole != accessibility::AccessibleRole::TABLE_CELL
            && nRole != accessibility::AccessibleRole::TABLE)
            break;
        xParent = xParentContext->getAccessibleParent();
    }
    return xParent;
}

bool isSiblingParagraph(const uno::Reference<accessibility::XAccessibleContext>& xContext,
                        const uno::Reference<accessibility::XAccessible>& xParent)
{
    return isParagraphRole(xContext->getAccessibleRole()) && textRoot(xContext) == xParent;
}

// Writer gives each page's piece of a paragraph or a table split across pages its own accessible.
bool continuesPreviousPiece(const uno::Reference<accessibility::XAccessibleContext>& xContext)
{
    uno::Reference<accessibility::XAccessibleExtendedAttributes> xAttributes(xContext,
                                                                             uno::UNO_QUERY);
    return xAttributes.is()
           && xAttributes->getExtendedAttributes().indexOf(u"continued-from-previous-page:true;")
                  >= 0;
}

// Writer reports a heading as "level:N;", following the ARIA level object attribute.
sal_Int32 getHeadingLevel(const uno::Reference<css::accessibility::XAccessibleText>& xAccText)
{
    uno::Reference<accessibility::XAccessibleContext> xContext(xAccText, uno::UNO_QUERY);
    if (!xContext.is() || xContext->getAccessibleRole() != accessibility::AccessibleRole::HEADING)
        return 0;

    uno::Reference<accessibility::XAccessibleExtendedAttributes> xAttributes(xAccText,
                                                                             uno::UNO_QUERY);
    if (!xAttributes.is())
        return 0;

    OUString sLevel;
    if (!xAttributes->getExtendedAttributes().startsWith(u"level:", &sLevel))
        return 0;
    return std::max<sal_Int32>(0, sLevel.toInt32());
}

// the area as the client of the Kit reads it, empty for the body text
std::string_view getAreaName(SfxParagraphArea eArea)
{
    switch (eArea)
    {
        case SfxParagraphArea::Header:
            return "header";
        case SfxParagraphArea::Footer:
            return "footer";
        case SfxParagraphArea::Footnote:
            return "footnote";
        case SfxParagraphArea::Endnote:
            return "endnote";
        case SfxParagraphArea::Body:
            break;
    }
    return {};
}

struct ParagraphLink
{
    sal_Int32 nStart;
    sal_Int32 nEnd;
    OUString aURL;

    bool operator==(const ParagraphLink&) const = default;
};

std::vector<ParagraphLink>
collectLinks(const uno::Reference<css::accessibility::XAccessibleText>& xAccText)
{
    const auto xHypertext = xAccText.query<accessibility::XAccessibleHypertext>();
    if (!xHypertext.is())
        return {};

    std::vector<ParagraphLink> aLinks;
    const sal_Int32 nCount = xHypertext->getHyperLinkCount();
    for (sal_Int32 i = 0; i < nCount; ++i)
    {
        uno::Reference<accessibility::XAccessibleHyperlink> xLink = xHypertext->getHyperLink(i);
        if (!xLink.is())
            continue;
        OUString aURL;
        xLink->getAccessibleActionObject(0) >>= aURL;
        if (aURL.isEmpty()) // editeng provides no URL
            continue;
        aLinks.push_back(
            { .nStart = xLink->getStartIndex(), .nEnd = xLink->getEndIndex(), .aURL = aURL });
    }
    return aLinks;
}

boost::property_tree::ptree makeLinksTree(const std::vector<ParagraphLink>& rLinks)
{
    boost::property_tree::ptree aLinks;
    for (const ParagraphLink& rLink : rLinks)
    {
        boost::property_tree::ptree aLink;
        aLink.put("start", rLink.nStart);
        aLink.put("end", rLink.nEnd);
        aLink.put("url", rLink.aURL.toUtf8().getStr());
        aLinks.push_back(std::make_pair("", aLink));
    }
    return aLinks;
}

// A run of formatted text, by its range in the accessible text of the paragraph
struct ParagraphFormat
{
    sal_Int32 nStart = 0;
    sal_Int32 nEnd = 0;
    bool bBold = false;
    bool bItalic = false;
    bool bUnderline = false;
    bool bStrikethrough = false;
    sal_Int8 nEscapement = 0; // 1 for superscript, -1 for subscript

    bool sameFormat(const ParagraphFormat& rOther) const
    {
        return bBold == rOther.bBold && bItalic == rOther.bItalic && bUnderline == rOther.bUnderline
               && bStrikethrough == rOther.bStrikethrough && nEscapement == rOther.nEscapement;
    }
    bool operator==(const ParagraphFormat&) const = default;
};

// The attribute values behind a ParagraphFormat; the weight and the posture are kept per script,
// Latin, Asian and complex
struct FormatAttributes
{
    float aWeight[3]
        = { awt::FontWeight::NORMAL, awt::FontWeight::NORMAL, awt::FontWeight::NORMAL };
    awt::FontSlant aPosture[3] = { awt::FontSlant_NONE, awt::FontSlant_NONE, awt::FontSlant_NONE };
    sal_Int16 nUnderline = awt::FontUnderline::NONE;
    sal_Int16 nStrikeout = awt::FontStrikeout::NONE;
    sal_Int16 nEscapement = 0;

    // a value that is missing keeps the one before
    void apply(const uno::Sequence<beans::PropertyValue>& rValues)
    {
        for (const beans::PropertyValue& rValue : rValues)
        {
            if (rValue.Name == "CharWeight")
                rValue.Value >>= aWeight[0];
            else if (rValue.Name == "CharWeightAsian")
                rValue.Value >>= aWeight[1];
            else if (rValue.Name == "CharWeightComplex")
                rValue.Value >>= aWeight[2];
            else if (rValue.Name == "CharPosture")
                rValue.Value >>= aPosture[0];
            else if (rValue.Name == "CharPostureAsian")
                rValue.Value >>= aPosture[1];
            else if (rValue.Name == "CharPostureComplex")
                rValue.Value >>= aPosture[2];
            else if (rValue.Name == "CharUnderline")
                rValue.Value >>= nUnderline;
            else if (rValue.Name == "CharStrikeout")
                rValue.Value >>= nStrikeout;
            else if (rValue.Name == "CharEscapement")
                rValue.Value >>= nEscapement;
        }
    }
};

// 0 for Latin, 1 for Asian, 2 for complex text: the script of the first character that has one;
// Writer splits a run where the script changes, editeng does not
int runScript(const OUString& rText, int nFallback)
{
    for (sal_Int32 i = 0; i < rText.getLength();)
    {
        switch (i18nutil::GetScriptClass(rText.iterateCodePoints(&i)))
        {
            case i18n::ScriptType::ASIAN:
                return 1;
            case i18n::ScriptType::COMPLEX:
                return 2;
            case i18n::ScriptType::LATIN:
                return 0;
        }
    }
    // digits or spaces alone take the script before them, as in the layout
    return nFallback;
}

// The runs of a paragraph in bold, italic, underline, strikethrough, superscript or subscript, as
// displayed: from the attributes of the paragraph too, e.g. of a heading
std::vector<ParagraphFormat>
collectFormats(const uno::Reference<css::accessibility::XAccessibleText>& xAccText)
{
    const auto xAttributes = xAccText.query<accessibility::XAccessibleTextAttributes>();
    const sal_Int32 nLength = xAccText->getCharacterCount();
    if (!xAttributes.is() || nLength <= 0)
        return {};
    static const uno::Sequence<OUString> aNames{
        u"CharWeight"_ustr,    u"CharWeightAsian"_ustr,  u"CharWeightComplex"_ustr,
        u"CharPosture"_ustr,   u"CharPostureAsian"_ustr, u"CharPostureComplex"_ustr,
        u"CharUnderline"_ustr, u"CharStrikeout"_ustr,    u"CharEscapement"_ustr
    };
    // not getCharacterAttributes(), which in Writer gives a run without attributes of its own the
    // look of a tracked change at the cursor
    FormatAttributes aDefaults;
    aDefaults.apply(xAttributes->getDefaultAttributes(aNames));
    std::vector<ParagraphFormat> aFormats;
    sal_Int32 nPos = 0;
    int nScript = 0;
    while (nPos < nLength)
    {
        const accessibility::TextSegment aSegment
            = xAccText->getTextAtIndex(nPos, accessibility::AccessibleTextType::ATTRIBUTE_RUN);
        // at least one character, as a segment can be missing (-1) or end before nPos
        const sal_Int32 nEnd = std::max(aSegment.SegmentEnd, nPos + 1);
        FormatAttributes aAttributes = aDefaults;
        aAttributes.apply(xAttributes->getRunAttributes(nPos, aNames));
        nScript = runScript(aSegment.SegmentText, nScript);
        const awt::FontSlant ePosture = aAttributes.aPosture[nScript];
        const ParagraphFormat aFormat{
            .nStart = nPos,
            .nEnd = nEnd,
            .bBold = aAttributes.aWeight[nScript] >= awt::FontWeight::SEMIBOLD,
            .bItalic = ePosture != awt::FontSlant_NONE && ePosture != awt::FontSlant_DONTKNOW,
            .bUnderline = aAttributes.nUnderline != awt::FontUnderline::NONE
                          && aAttributes.nUnderline != awt::FontUnderline::DONTKNOW,
            .bStrikethrough = aAttributes.nStrikeout != awt::FontStrikeout::NONE
                              && aAttributes.nStrikeout != awt::FontStrikeout::DONTKNOW,
            .nEscapement = static_cast<sal_Int8>(
                aAttributes.nEscapement > 0 ? 1 : aAttributes.nEscapement < 0 ? -1 : 0)
        };
        nPos = nEnd;
        if (!aFormat.bBold && !aFormat.bItalic && !aFormat.bUnderline && !aFormat.bStrikethrough
            && !aFormat.nEscapement)
            continue;
        // a run is also split by a line end, and by attributes not sent, such as the font
        if (!aFormats.empty() && aFormats.back().nEnd == aFormat.nStart
            && aFormats.back().sameFormat(aFormat))
            aFormats.back().nEnd = aFormat.nEnd;
        else
            aFormats.push_back(aFormat);
    }
    return aFormats;
}

boost::property_tree::ptree makeFormatsTree(const std::vector<ParagraphFormat>& rFormats)
{
    boost::property_tree::ptree aFormats;
    for (const ParagraphFormat& rFormat : rFormats)
    {
        boost::property_tree::ptree aFormat;
        aFormat.put("start", rFormat.nStart);
        aFormat.put("end", rFormat.nEnd);
        if (rFormat.bBold)
            aFormat.put("bold", true);
        if (rFormat.bItalic)
            aFormat.put("italic", true);
        if (rFormat.bUnderline)
            aFormat.put("underline", true);
        if (rFormat.bStrikethrough)
            aFormat.put("strikethrough", true);
        if (rFormat.nEscapement)
            aFormat.put("escapement", rFormat.nEscapement > 0 ? "super" : "sub");
        aFormats.push_back(std::make_pair("", aFormat));
    }
    return aFormats;
}

// A tracked change, by its range in the accessible text of the paragraph
struct ParagraphChange
{
    sal_Int32 nStart = 0;
    sal_Int32 nEnd = 0;
    sal_Int32 nType = 0; // a text::TextMarkupType::TRACK_CHANGE_*
    OUString aAuthor;
    OUString aDateTime; // ISO 8601

    bool operator==(const ParagraphChange&) const = default;
};

// whole seconds, always with the time of day, which a browser reads as a local time
OUString formatChangeTime(util::DateTime aDateTime)
{
    aDateTime.NanoSeconds = 0;
    return utl::toISO8601(aDateTime, /*bAlwaysTime=*/true);
}

// The insertions, deletions and attribute changes recorded in a paragraph, in text order, with
// their authors and times where the attributes of their runs specify them
std::vector<ParagraphChange>
collectChanges(const uno::Reference<css::accessibility::XAccessibleText>& xAccText)
{
    const auto xMarkup = xAccText.query<accessibility::XAccessibleTextMarkup>();
    const sal_Int32 nLength = xAccText->getCharacterCount();
    if (!xMarkup.is() || nLength <= 0)
        return {};
    const auto xAttributes = xAccText.query<accessibility::XAccessibleTextAttributes>();
    static const uno::Sequence<OUString> aOriginNames{ u"RedlineAuthor"_ustr,
                                                       u"RedlineDateTime"_ustr };
    std::vector<ParagraphChange> aChanges;
    for (const sal_Int32 nType : { text::TextMarkupType::TRACK_CHANGE_INSERTION,
                                   text::TextMarkupType::TRACK_CHANGE_DELETION,
                                   text::TextMarkupType::TRACK_CHANGE_FORMATCHANGE })
    {
        const sal_Int32 nCount = xMarkup->getTextMarkupCount(nType);
        for (sal_Int32 i = 0; i < nCount; ++i)
        {
            const accessibility::TextSegment aSegment = xMarkup->getTextMarkup(i, nType);
            const sal_Int32 nStart = std::max(aSegment.SegmentStart, sal_Int32(0));
            const sal_Int32 nEnd = std::min(aSegment.SegmentEnd, nLength);
            if (nStart >= nEnd)
                continue;
            OUString aAuthor, aDateTime;
            for (const beans::PropertyValue& rValue :
                 xAttributes.is() ? xAttributes->getRunAttributes(nStart, aOriginNames)
                                  : uno::Sequence<beans::PropertyValue>())
            {
                util::DateTime aTime;
                if (rValue.Name == "RedlineAuthor")
                    rValue.Value >>= aAuthor;
                else if (rValue.Name == "RedlineDateTime" && (rValue.Value >>= aTime))
                    aDateTime = formatChangeTime(aTime);
            }
            aChanges.push_back({ .nStart = nStart,
                                 .nEnd = nEnd,
                                 .nType = nType,
                                 .aAuthor = std::move(aAuthor),
                                 .aDateTime = std::move(aDateTime) });
        }
    }
    std::ranges::stable_sort(aChanges, {}, &ParagraphChange::nStart);
    return aChanges;
}

boost::property_tree::ptree makeChangesTree(const std::vector<ParagraphChange>& rChanges)
{
    boost::property_tree::ptree aChanges;
    for (const ParagraphChange& rChange : rChanges)
    {
        boost::property_tree::ptree aChange;
        aChange.put("start", rChange.nStart);
        aChange.put("end", rChange.nEnd);
        switch (rChange.nType)
        {
            case text::TextMarkupType::TRACK_CHANGE_INSERTION:
                aChange.put("type", "insertion");
                break;
            case text::TextMarkupType::TRACK_CHANGE_DELETION:
                aChange.put("type", "deletion");
                break;
            default:
                aChange.put("type", "attributes");
                break;
        }
        if (!rChange.aAuthor.isEmpty())
            aChange.put("author",
                        OUStringToOString(rChange.aAuthor, RTL_TEXTENCODING_UTF8).getStr());
        if (!rChange.aDateTime.isEmpty())
            aChange.put("dateTime", rChange.aDateTime.toUtf8().getStr());
        aChanges.push_back(std::make_pair("", aChange));
    }
    return aChanges;
}

// An image, a shape, an embedded object or a text frame anchored as a character, by its position
// in the paragraph text
struct ParagraphImage
{
    sal_Int32 nPosition;
    OUString aName;
    OUString aDescription;
    std::string_view aKind; // empty for an image
    OUString aShapeType; // e.g. "Rectangle", for a shape
    bool bAnchored = false; // to the paragraph or to a character, not as a character
    OUString aObjectName{}; // which .uno:JumpToMark selects it by

    bool operator==(const ParagraphImage&) const = default;
};

// The type of a shape, from the extended attributes of its accessible object; Writer's object
// names are "Shape 1" and the like, so the accessible name of a shape holds no type
OUString getShapeType(const uno::Reference<accessibility::XAccessibleContext>& xContext)
{
    if (xContext->getAccessibleRole() != accessibility::AccessibleRole::SHAPE)
        return {};
    const auto xAttributes = xContext.query<accessibility::XAccessibleExtendedAttributes>();
    const OUString aAttributes = xAttributes.is() ? xAttributes->getExtendedAttributes() : OUString();
    for (sal_Int32 nIndex = 0; nIndex >= 0;)
    {
        const std::u16string_view aAttribute = o3tl::getToken(aAttributes, 0, u';', nIndex);
        if (std::u16string_view aType; o3tl::starts_with(aAttribute, u"style:", &aType))
            return OUString(o3tl::trim(aType));
    }
    return {};
}

std::string_view getImageKind(const uno::Reference<accessibility::XAccessibleContext>& xContext)
{
    switch (xContext->getAccessibleRole())
    {
        case accessibility::AccessibleRole::SHAPE:
            return "shape";
        case accessibility::AccessibleRole::TEXT_FRAME:
            return "frame";
        case accessibility::AccessibleRole::EMBEDDED_OBJECT:
            break;
        default:
            return {};
    }
    const auto xAttributes = xContext.query<accessibility::XAccessibleExtendedAttributes>();
    const OUString aAttributes = xAttributes.is() ? xAttributes->getExtendedAttributes() : OUString();
    for (sal_Int32 nIndex = 0; nIndex >= 0;)
    {
        const std::u16string_view aAttribute = o3tl::getToken(aAttributes, 0, u';', nIndex);
        if (aAttribute == u"kind:formula")
            return "formula";
        if (aAttribute == u"kind:chart")
            return "chart";
    }
    return "object";
}

// How far two rectangles overlap horizontally, if they overlap at all.
sal_Int32 overlapWidth(const css::awt::Rectangle& rA, const css::awt::Rectangle& rB)
{
    if (rA.Y >= rB.Y + rB.Height || rB.Y >= rA.Y + rA.Height)
        return 0;
    return std::min(rA.X + rA.Width, rB.X + rB.Width) - std::max(rA.X, rB.X);
}

// An image, a shape, an embedded object or a text frame anchored as a character is a child of the
// paragraph, and U+FFFC (OBJECT REPLACEMENT CHARACTER) in its text.
std::vector<ParagraphImage>
collectImages(const uno::Reference<css::accessibility::XAccessibleText>& xAccText,
              const SfxViewShell* pViewShell = nullptr)
{
    const OUString aText = xAccText->getText();
    if (aText.indexOf(u'\xfffc') < 0)
        return {};
    const auto xContext = xAccText.query<accessibility::XAccessibleContext>();
    if (!xContext.is())
        return {};

    std::vector<uno::Reference<accessibility::XAccessibleContext>> aGraphics;
    const sal_Int64 nChildren = xContext->getAccessibleChildCount();
    for (sal_Int64 i = 0; i < nChildren; ++i)
    {
        const uno::Reference<accessibility::XAccessible> xChild = xContext->getAccessibleChild(i);
        if (!xChild.is())
            continue;
        uno::Reference<accessibility::XAccessibleContext> xChildContext
            = xChild->getAccessibleContext();
        if (!xChildContext.is())
            continue;
        // the name and description of an embedded object are its frame's; it is not loaded
        if (const sal_Int16 nRole = xChildContext->getAccessibleRole();
            nRole == accessibility::AccessibleRole::GRAPHIC
            || nRole == accessibility::AccessibleRole::SHAPE
            || nRole == accessibility::AccessibleRole::EMBEDDED_OBJECT
            || nRole == accessibility::AccessibleRole::TEXT_FRAME)
            aGraphics.push_back(std::move(xChildContext));
    }
    // each getCharacterBounds() is a layout query, and fields and comments are U+FFFC too
    if (aGraphics.empty())
        return {};

    std::vector<std::pair<sal_Int32, css::awt::Rectangle>> aCharacters;
    for (sal_Int32 nPos = aText.indexOf(u'\xfffc'); nPos >= 0;
         nPos = aText.indexOf(u'\xfffc', nPos + 1))
        aCharacters.emplace_back(nPos, xAccText->getCharacterBounds(nPos));

    std::vector<ParagraphImage> aResult;
    for (const auto& xGraphic : aGraphics)
    {
        const auto xComponent = xGraphic.query<accessibility::XAccessibleComponent>();
        if (!xComponent.is())
            continue;

        // a comment or an empty field is U+FFFC too, and may touch the image
        const css::awt::Rectangle aBounds = xComponent->getBounds();
        sal_Int32 nPosition = -1;
        sal_Int32 nWidth = 0;
        for (const auto & [ nPos, aCharacter ] : aCharacters)
        {
            if (const sal_Int32 n = overlapWidth(aCharacter, aBounds); n > nWidth)
            {
                nPosition = nPos;
                nWidth = n;
            }
        }
        if (nPosition >= 0)
            aResult.push_back({ .nPosition = nPosition,
                                .aName = xGraphic->getAccessibleName(),
                                .aDescription = xGraphic->getAccessibleDescription(),
                                .aKind = getImageKind(xGraphic),
                                .aShapeType = getShapeType(xGraphic),
                                .aObjectName = pViewShell ? pViewShell->getKitObjectName(xGraphic)
                                                          : OUString() });
    }
    std::ranges::stable_sort(aResult, {}, &ParagraphImage::nPosition);
    return aResult;
}

// The images anchored as characters, and those anchored to the paragraph or to its characters
std::vector<ParagraphImage>
collectAllImages(const SfxViewShell* pViewShell,
                 const uno::Reference<css::accessibility::XAccessibleText>& xAccText)
{
    std::vector<ParagraphImage> aResult = collectImages(xAccText, pViewShell);
    if (!pViewShell)
        return aResult;
    for (const SfxParagraphObject& rObject : pViewShell->getKitParagraphAnchoredObjects(xAccText))
    {
        if (!rObject.xContext.is())
            continue;
        aResult.push_back({ .nPosition = rObject.nPosition,
                            .aName = rObject.xContext->getAccessibleName(),
                            .aDescription = rObject.xContext->getAccessibleDescription(),
                            .aKind = getImageKind(rObject.xContext),
                            .aShapeType = getShapeType(rObject.xContext),
                            .bAnchored = true,
                            .aObjectName = rObject.aObjectName });
    }
    // an image anchored as a character comes first, for an older client taking the first image at
    // a U+FFFC
    std::ranges::stable_sort(aResult, {}, &ParagraphImage::nPosition);
    return aResult;
}

// U+FFFC replaced by its object's name, dropped where no object matches
OUString getTextWithObjectNames(const uno::Reference<css::accessibility::XAccessibleText>& xAccText)
{
    const OUString aText = xAccText->getText();
    if (aText.indexOf(u'\xfffc') < 0)
        return aText;

    const std::vector<ParagraphImage> aImages = collectImages(xAccText);
    OUStringBuffer aResult(aText.getLength());
    bool bAfterName = false; // space deferred past a dropped U+FFFC
    for (sal_Int32 nPos = 0; nPos < aText.getLength(); ++nPos)
    {
        if (aText[nPos] != u'\xfffc')
        {
            if (std::exchange(bAfterName, false) && !rtl::isAsciiWhiteSpace(aText[nPos]))
                aResult.append(' ');
            aResult.append(aText[nPos]);
            continue;
        }
        const auto it = std::ranges::find(aImages, nPos, &ParagraphImage::nPosition);
        if (it == aImages.end())
            continue;
        if (!aResult.isEmpty() && !rtl::isAsciiWhiteSpace(aResult[aResult.getLength() - 1]))
            aResult.append(' ');
        aResult.append(it->aName);
        bAfterName = true;
    }
    return aResult.makeStringAndClear();
}

boost::property_tree::ptree makeCommentsTree(const std::vector<SfxParagraphComment>& rComments)
{
    boost::property_tree::ptree aComments;
    for (const SfxParagraphComment& rComment : rComments)
    {
        boost::property_tree::ptree aComment;
        aComment.put("start", rComment.nStart);
        aComment.put("end", rComment.nEnd);
        aComment.put("id", rComment.nId);
        aComment.put("author", rComment.aAuthor.toUtf8().getStr());
        aComment.put("text", rComment.aText.toUtf8().getStr());
        aComments.push_back(std::make_pair("", aComment));
    }
    return aComments;
}

boost::property_tree::ptree makeContentControlTree(const SfxContentControl& rControl)
{
    boost::property_tree::ptree aControl;
    aControl.put("type", rControl.aType.toUtf8().getStr());
    if (!rControl.aAlias.isEmpty())
        aControl.put("alias", rControl.aAlias.toUtf8().getStr());
    if (rControl.aType == "checkbox")
        aControl.put("checked", rControl.bChecked);
    if (rControl.bPlaceholder)
        aControl.put("placeholder", true);
    return aControl;
}

boost::property_tree::ptree
makeContentControlsTree(const std::vector<SfxParagraphContentControl>& rControls)
{
    boost::property_tree::ptree aControls;
    for (const SfxParagraphContentControl& rControl : rControls)
    {
        boost::property_tree::ptree aControl = makeContentControlTree(rControl);
        aControl.put("start", rControl.nStart);
        aControl.put("end", rControl.nEnd);
        aControls.push_back(std::make_pair("", aControl));
    }
    return aControls;
}

boost::property_tree::ptree makeImagesTree(const std::vector<ParagraphImage>& rImages)
{
    boost::property_tree::ptree aImages;
    for (const ParagraphImage& rImage : rImages)
    {
        boost::property_tree::ptree aImage;
        aImage.put("position", rImage.nPosition);
        aImage.put("name", rImage.aName.toUtf8().getStr());
        aImage.put("description", rImage.aDescription.toUtf8().getStr());
        if (!rImage.aKind.empty())
            aImage.put("kind", std::string(rImage.aKind));
        if (!rImage.aShapeType.isEmpty())
            aImage.put("shapeType", rImage.aShapeType.toUtf8().getStr());
        if (rImage.bAnchored)
            aImage.put("anchored", true);
        if (!rImage.aObjectName.isEmpty())
            aImage.put("objectName",
                       OUStringToOString(rImage.aObjectName, RTL_TEXTENCODING_UTF8).getStr());
        aImages.push_back(std::make_pair("", aImage));
    }
    return aImages;
}

// A deleted paragraph outlives its frame, and Writer reads its markup through
// the frame without checking.
bool isDefunct(const uno::Reference<css::accessibility::XAccessibleText>& xAccText)
{
    uno::Reference<accessibility::XAccessibleContext> xContext(xAccText, uno::UNO_QUERY);
    if (!xContext.is())
        return true;
    try
    {
        return (xContext->getAccessibleStateSet() & accessibility::AccessibleStateType::DEFUNC)
               != 0;
    }
    catch (const lang::DisposedException&)
    {
        return true;
    }
}

struct ParagraphError
{
    sal_Int32 nStart;
    sal_Int32 nEnd;
    bool bGrammar;

    bool operator==(const ParagraphError&) const = default;
};

// Only Writer paragraphs answer XAccessibleTextMarkup.
std::vector<ParagraphError>
collectErrors(const uno::Reference<css::accessibility::XAccessibleText>& xAccText)
{
    const auto xMarkup = xAccText.query<accessibility::XAccessibleTextMarkup>();
    if (!xMarkup.is() || isDefunct(xAccText))
        return {};

    std::vector<ParagraphError> aErrors;
    for (const sal_Int32 nType :
         { text::TextMarkupType::SPELLCHECK, text::TextMarkupType::PROOFREADING })
    {
        const sal_Int32 nCount = xMarkup->getTextMarkupCount(nType);
        for (sal_Int32 i = 0; i < nCount; ++i)
        {
            const accessibility::TextSegment aSegment = xMarkup->getTextMarkup(i, nType);
            if (aSegment.SegmentEnd > aSegment.SegmentStart)
                aErrors.push_back({ .nStart = aSegment.SegmentStart,
                                    .nEnd = aSegment.SegmentEnd,
                                    .bGrammar = nType == text::TextMarkupType::PROOFREADING });
        }
    }
    std::ranges::stable_sort(aErrors, {}, &ParagraphError::nStart);
    return aErrors;
}

boost::property_tree::ptree makeErrorsTree(const std::vector<ParagraphError>& rErrors)
{
    boost::property_tree::ptree aErrors;
    for (const ParagraphError& rError : rErrors)
    {
        boost::property_tree::ptree aError;
        aError.put("start", rError.nStart);
        aError.put("end", rError.nEnd);
        aError.put("kind", rError.bGrammar ? "grammar" : "spelling");
        aErrors.push_back(std::make_pair("", aError));
    }
    return aErrors;
}

struct ContextParagraph
{
    uno::Reference<accessibility::XAccessibleContext> xContext;
    OUString aText;
    tools::Rectangle aTwips;
    sal_Int32 nLevel = 0;
    std::vector<ParagraphLink> aLinks;
    std::vector<ParagraphFormat> aFormats;
    std::vector<ParagraphChange> aChanges;
    std::vector<ParagraphImage> aImages;
    std::vector<SfxParagraphComment> aComments;
    std::vector<SfxParagraphContentControl> aContentControls;
    std::vector<ParagraphError> aErrors;
};

tools::Rectangle paragraphTwips(const uno::Reference<accessibility::XAccessibleContext>& xContext,
                                const css::awt::Point& rParentOnScreen)
{
    uno::Reference<accessibility::XAccessibleComponent> xComponent(xContext, uno::UNO_QUERY);
    if (!xComponent.is())
        return tools::Rectangle();
    const css::awt::Point aOnScreen = xComponent->getLocationOnScreen();
    const css::awt::Size aSize = xComponent->getSize();
    return o3tl::convert(tools::Rectangle(Point(aOnScreen.X - rParentOnScreen.X,
                                                aOnScreen.Y - rParentOnScreen.Y),
                                          Size(aSize.Width, aSize.Height)),
                         o3tl::Length::px, o3tl::Length::twip);
}

ContextParagraph contextParagraph(const SfxViewShell* pViewShell,
                                  const uno::Reference<accessibility::XAccessibleContext>& xContext,
                                  const css::awt::Point& rParentOnScreen)
{
    ContextParagraph aParagraph;
    aParagraph.xContext = xContext;
    uno::Reference<accessibility::XAccessibleText> xText(xContext, uno::UNO_QUERY);
    if (xText.is())
    {
        aParagraph.aText = xText->getText();
        aParagraph.nLevel = getHeadingLevel(xText);
        aParagraph.aLinks = collectLinks(xText);
        aParagraph.aFormats = collectFormats(xText);
        aParagraph.aChanges = collectChanges(xText);
        aParagraph.aImages = collectAllImages(pViewShell, xText);
        aParagraph.aErrors = collectErrors(xText);
        if (pViewShell)
        {
            aParagraph.aComments = pViewShell->getKitParagraphComments(xText);
            aParagraph.aContentControls = pViewShell->getKitParagraphContentControls(xText);
        }
    }
    aParagraph.aTwips = paragraphTwips(xContext, rParentOnScreen);
    return aParagraph;
}

void appendPiece(ContextParagraph& rParagraph, ContextParagraph&& rPiece)
{
    const sal_Int32 nShift = rParagraph.aText.getLength();
    for (ParagraphLink& rLink : rPiece.aLinks)
    {
        rLink.nStart += nShift;
        rLink.nEnd += nShift;
        rParagraph.aLinks.push_back(std::move(rLink));
    }
    for (ParagraphChange& rChange : rPiece.aChanges)
    {
        rChange.nStart += nShift;
        rChange.nEnd += nShift;
        rParagraph.aChanges.push_back(rChange);
    }
    for (ParagraphImage& rImage : rPiece.aImages)
    {
        rImage.nPosition += nShift;
        rParagraph.aImages.push_back(std::move(rImage));
    }
    for (SfxParagraphComment& rComment : rPiece.aComments)
    {
        rComment.nStart += nShift;
        rComment.nEnd += nShift;
        rParagraph.aComments.push_back(std::move(rComment));
    }
    for (ParagraphError& rError : rPiece.aErrors)
    {
        rError.nStart += nShift;
        rError.nEnd += nShift;
        rParagraph.aErrors.push_back(rError);
    }
    rParagraph.aText += rPiece.aText;
    rParagraph.aTwips.Union(rPiece.aTwips);
}

bool isSkipped(const uno::Reference<accessibility::XAccessibleContext>& xContext,
               const std::vector<uno::Reference<accessibility::XAccessibleContext>>& rSkip)
{
    return std::ranges::find(rSkip, xContext) != rSkip.end();
}

enum class InTable
{
    No,
    Passed,
    Ends
};

// The cells of a skipped table are walked past; any other table ends the paragraphs around the
// caret. A paragraph of a cell covered by a merged one has the table for its parent.
InTable tableAround(const uno::Reference<accessibility::XAccessibleContext>& xContext,
                    const std::vector<uno::Reference<accessibility::XAccessibleContext>>& rSkip)
{
    InTable eIn = InTable::No;
    for (uno::Reference<accessibility::XAccessibleContext> xAncestor = getParentContext(xContext);
         xAncestor.is(); xAncestor = getParentContext(xAncestor))
    {
        const sal_Int16 nRole = xAncestor->getAccessibleRole();
        if (nRole != accessibility::AccessibleRole::TABLE_CELL
            && nRole != accessibility::AccessibleRole::TABLE)
            break;
        if (isSkipped(xAncestor, rSkip))
            return InTable::Passed;
        eIn = InTable::Ends;
    }
    return eIn;
}

// Returns true when the walk stops before a paragraph that is not laid out yet.
bool walkParagraphFlow(const SfxViewShell* pViewShell,
                       const uno::Reference<accessibility::XAccessibleContext>& xStart,
                       bool bBackward, const uno::Reference<accessibility::XAccessible>& xParent,
                       const css::awt::Point& rParentOnScreen,
                       const css::awt::Point& rOriginOnScreen, bool bByArea, sal_Int32 nTop,
                       sal_Int32 nBottom, sal_Int32 nRadius,
                       const std::vector<uno::Reference<accessibility::XAccessibleContext>>& rSkip,
                       std::vector<ContextParagraph>& rOut)
{
    const accessibility::AccessibleRelationType eType
        = bBackward ? accessibility::AccessibleRelationType_CONTENT_FLOWS_FROM
                    : accessibility::AccessibleRelationType_CONTENT_FLOWS_TO;
    uno::Reference<accessibility::XAccessibleContext> xPrevious = xStart;
    bool bAdjacent = !rOut.empty();
    bool bNotLaidOut = false;
    uno::Reference<accessibility::XAccessibleContext> xContext = flowNeighbour(xStart, eType);
    for (; xContext.is(); xPrevious = xContext, xContext = flowNeighbour(xContext, eType))
    {
        const InTable eTable = tableAround(xContext, rSkip);
        if (eTable == InTable::Ends)
            break;
        // a paragraph that is not laid out has no text yet, so the window ends before it
        const uno::Reference<accessibility::XAccessibleText> xText(xContext, uno::UNO_QUERY);
        if (pViewShell && !pViewShell->isKitParagraphLaidOut(xText))
        {
            bNotLaidOut = true;
            break;
        }
        // a paragraph split across pages is given whole, even past the window
        if (bAdjacent && continuesPreviousPiece(bBackward ? xPrevious : xContext))
        {
            ContextParagraph aPiece = contextParagraph(pViewShell, xContext, rOriginOnScreen);
            if (bBackward)
            {
                appendPiece(aPiece, std::move(rOut.back()));
                rOut.back() = std::move(aPiece);
            }
            else
                appendPiece(rOut.back(), std::move(aPiece));
            continue;
        }
        bAdjacent = false;
        if (bByArea)
        {
            const WindowSide eSide = windowSide(xContext, rParentOnScreen, nTop, nBottom);
            if (eSide == WindowSide::NotLaidOut)
            {
                bNotLaidOut = true;
                break;
            }
            if (eSide == (bBackward ? WindowSide::Above : WindowSide::Below))
                break;
            if (eSide != WindowSide::Inside)
                continue;
        }
        else if (static_cast<sal_Int32>(rOut.size()) >= nRadius)
            break;
        if (eTable == InTable::No && isSiblingParagraph(xContext, xParent)
            && !isSkipped(xContext, rSkip))
        {
            rOut.push_back(contextParagraph(pViewShell, xContext, rOriginOnScreen));
            bAdjacent = true;
        }
    }
    if (bBackward)
        std::reverse(rOut.begin(), rOut.end());
    return bNotLaidOut;
}

// rectangles in document coordinates
css::awt::Point getTextDocumentOnScreen(const uno::Reference<accessibility::XAccessible>& xParent,
                                        const css::awt::Point& rFallback)
{
    uno::Reference<accessibility::XAccessible> xAncestor = xParent;
    while (xAncestor.is())
    {
        uno::Reference<accessibility::XAccessibleContext> xContext
            = xAncestor->getAccessibleContext();
        if (!xContext.is())
            break;
        if (xContext->getAccessibleRole() == accessibility::AccessibleRole::DOCUMENT_TEXT)
        {
            const auto xComponent = xContext.query<accessibility::XAccessibleComponent>();
            return xComponent.is() ? xComponent->getLocationOnScreen() : rFallback;
        }
        xAncestor = xContext->getAccessibleParent();
    }
    return rFallback;
}

uno::Reference<accessibility::XAccessibleContext>
paragraphInWindow(const uno::Reference<accessibility::XAccessible>& xParent, sal_Int32 nX,
                  sal_Int32 nTop, sal_Int32 nBottom)
{
    uno::Reference<accessibility::XAccessibleComponent> xParentComponent(
        xParent->getAccessibleContext(), uno::UNO_QUERY);
    if (!xParentComponent.is())
        return {};

    constexpr sal_Int32 nProbes = 16;
    const sal_Int32 nStep = std::max<sal_Int32>(1, (nBottom - nTop) / nProbes);
    for (sal_Int32 nY = std::max<sal_Int32>(0, nTop); nY <= nBottom; nY += nStep)
    {
        uno::Reference<accessibility::XAccessibleComponent> xComponent = xParentComponent;
        css::awt::Point aPoint(nX, nY);
        for (int nDepth = 0; nDepth < 4 && xComponent.is(); ++nDepth)
        {
            uno::Reference<accessibility::XAccessible> xHit
                = xComponent->getAccessibleAtPoint(aPoint);
            if (!xHit.is())
                break;
            uno::Reference<accessibility::XAccessibleContext> xHitContext
                = xHit->getAccessibleContext();
            if (!xHitContext.is())
                break;
            if (isParagraphRole(xHitContext->getAccessibleRole()))
                return xHitContext;
            xComponent.set(xHitContext, uno::UNO_QUERY);
            if (!xComponent.is())
                break;
            const css::awt::Point aOrigin = xComponent->getLocation();
            aPoint.X -= aOrigin.X;
            aPoint.Y -= aOrigin.Y;
        }
    }
    return {};
}

struct WindowArea
{
    uno::Reference<accessibility::XAccessible> xParent;
    css::awt::Point aParentOnScreen;
    css::awt::Point aOriginOnScreen;
    bool bByArea = false;
    tools::Rectangle aVisiblePx;
    sal_Int32 nShift = 0;
    sal_Int32 nTop = 0;
    sal_Int32 nBottom = 0;
};

bool getWindowArea(const uno::Reference<accessibility::XAccessibleContext>& xContext,
                   const tools::Rectangle& rVisibleTwips, WindowArea& rArea)
{
    rArea.xParent = textRoot(xContext);
    if (!rArea.xParent.is())
        return false;

    uno::Reference<accessibility::XAccessibleComponent> xParentComponent(
        rArea.xParent->getAccessibleContext(), uno::UNO_QUERY);
    uno::Reference<accessibility::XAccessibleComponent> xComponent(xContext, uno::UNO_QUERY);

    rArea.aParentOnScreen
        = xParentComponent.is() ? xParentComponent->getLocationOnScreen() : css::awt::Point();
    rArea.aOriginOnScreen = getTextDocumentOnScreen(rArea.xParent, rArea.aParentOnScreen);
    rArea.bByArea = !rVisibleTwips.IsEmpty() && xParentComponent.is() && xComponent.is();
    if (!rArea.bByArea)
        return true;

    rArea.aVisiblePx = o3tl::convert(rVisibleTwips, o3tl::Length::twip, o3tl::Length::px);
    const sal_Int32 nMargin = rArea.aVisiblePx.GetHeight();
    // in the coordinates of the parent, e.g. a table cell
    rArea.nShift = rArea.aParentOnScreen.Y - rArea.aOriginOnScreen.Y;
    rArea.nTop = rArea.aVisiblePx.Top() - nMargin - rArea.nShift;
    rArea.nBottom = rArea.aVisiblePx.Bottom() + nMargin - rArea.nShift;
    return true;
}

// Returns true when the window stops before a paragraph that is not laid out yet.
bool collectParagraphWindow(
    const SfxViewShell* pViewShell,
    const uno::Reference<css::accessibility::XAccessibleText>& xAccText, sal_Int32 nRadius,
    const tools::Rectangle& rVisibleTwips,
    const std::vector<uno::Reference<accessibility::XAccessibleContext>>& rSkip,
    std::vector<ContextParagraph>& rBefore, std::vector<ContextParagraph>& rAfter)
{
    rBefore.clear();
    rAfter.clear();

    uno::Reference<accessibility::XAccessibleContext> xContext(xAccText, uno::UNO_QUERY);
    WindowArea aArea;
    if (!xContext.is() || !getWindowArea(xContext, rVisibleTwips, aArea))
        return false;

    const uno::Reference<accessibility::XAccessible>& xParent = aArea.xParent;
    const css::awt::Point& aParentOnScreen = aArea.aParentOnScreen;
    const css::awt::Point& aOriginOnScreen = aArea.aOriginOnScreen;
    if (!aArea.bByArea)
    {
        const bool bBeforeNotLaidOut
            = walkParagraphFlow(pViewShell, xContext, true, xParent, aParentOnScreen,
                                aOriginOnScreen, false, 0, 0, nRadius, rSkip, rBefore);
        const bool bAfterNotLaidOut
            = walkParagraphFlow(pViewShell, xContext, false, xParent, aParentOnScreen,
                                aOriginOnScreen, false, 0, 0, nRadius, rSkip, rAfter);
        return bBeforeNotLaidOut || bAfterNotLaidOut;
    }

    const tools::Rectangle& aVisiblePx = aArea.aVisiblePx;
    const sal_Int32 nShift = aArea.nShift;
    const sal_Int32 nTop = aArea.nTop;
    const sal_Int32 nBottom = aArea.nBottom;

    const WindowSide eCaretSide = windowSide(xContext, aParentOnScreen, nTop, nBottom);
    if (eCaretSide != WindowSide::Above && eCaretSide != WindowSide::Below)
    {
        const bool bBeforeNotLaidOut
            = walkParagraphFlow(pViewShell, xContext, true, xParent, aParentOnScreen,
                                aOriginOnScreen, true, nTop, nBottom, 0, rSkip, rBefore);
        const bool bAfterNotLaidOut
            = walkParagraphFlow(pViewShell, xContext, false, xParent, aParentOnScreen,
                                aOriginOnScreen, true, nTop, nBottom, 0, rSkip, rAfter);
        return bBeforeNotLaidOut || bAfterNotLaidOut;
    }

    uno::Reference<accessibility::XAccessibleComponent> xComponent(xContext, uno::UNO_QUERY);
    const css::awt::Rectangle aCaretBounds = xComponent->getBounds();
    uno::Reference<accessibility::XAccessibleContext> xAnchor
        = paragraphInWindow(xParent, aCaretBounds.X + aCaretBounds.Width / 2,
                            aVisiblePx.Top() - nShift, aVisiblePx.Bottom() - nShift);
    if (!xAnchor.is())
    {
        return walkParagraphFlow(pViewShell, xContext, eCaretSide == WindowSide::Below, xParent,
                                 aParentOnScreen, aOriginOnScreen, true, nTop, nBottom, 0, rSkip,
                                 eCaretSide == WindowSide::Below ? rBefore : rAfter);
    }

    std::vector<ContextParagraph>& rOut = eCaretSide == WindowSide::Below ? rBefore : rAfter;
    const bool bBeforeNotLaidOut
        = walkParagraphFlow(pViewShell, xAnchor, true, xParent, aParentOnScreen, aOriginOnScreen,
                            true, nTop, nBottom, 0, rSkip, rOut);
    std::vector<ContextParagraph> aFollowing;
    const bool bAnchorGiven = tableAround(xAnchor, rSkip) == InTable::No
                              && isSiblingParagraph(xAnchor, xParent) && !isSkipped(xAnchor, rSkip);
    if (bAnchorGiven)
        aFollowing.push_back(contextParagraph(pViewShell, xAnchor, aOriginOnScreen));
    const bool bAfterNotLaidOut
        = walkParagraphFlow(pViewShell, xAnchor, false, xParent, aParentOnScreen, aOriginOnScreen,
                            true, nTop, nBottom, 0, rSkip, aFollowing);
    if (bAnchorGiven && !rOut.empty() && continuesPreviousPiece(xAnchor))
    {
        appendPiece(rOut.back(), std::move(aFollowing.front()));
        aFollowing.erase(aFollowing.begin());
    }
    rOut.insert(rOut.end(), aFollowing.begin(), aFollowing.end());
    return bBeforeNotLaidOut || bAfterNotLaidOut;
}

// A caret cell that changed size moves only what follows its table, so walk again from there.
// rNotLaidOut becomes true when that walk stops before a paragraph that is not laid out yet.
bool refreshParagraphsAfter(
    const SfxViewShell* pViewShell,
    const uno::Reference<css::accessibility::XAccessibleText>& xAccText, sal_Int32 nRadius,
    const tools::Rectangle& rVisibleTwips,
    const uno::Reference<accessibility::XAccessibleContext>& xLastPiece,
    const std::vector<uno::Reference<accessibility::XAccessibleContext>>& rSkip,
    std::vector<ContextParagraph>& rAfter, bool& rNotLaidOut)
{
    uno::Reference<accessibility::XAccessibleContext> xContext(xAccText, uno::UNO_QUERY);
    WindowArea aArea;
    if (!xContext.is() || !getWindowArea(xContext, rVisibleTwips, aArea))
        return false;
    if (aArea.bByArea)
    {
        const WindowSide eCaretSide
            = windowSide(xContext, aArea.aParentOnScreen, aArea.nTop, aArea.nBottom);
        if (eCaretSide == WindowSide::Above || eCaretSide == WindowSide::Below)
            return false;
    }
    uno::Reference<accessibility::XAccessibleContext> xStart;
    try
    {
        if (rAfter.empty())
        {
            if (!aArea.bByArea)
                return true;
            // what follows a nested table comes after the table holding it
            uno::Reference<accessibility::XAccessible> xPieceParent
                = xLastPiece.is() ? xLastPiece->getAccessibleParent() : nullptr;
            if (!xPieceParent.is()
                || xPieceParent->getAccessibleContext() != aArea.xParent->getAccessibleContext())
                return false;
            // a cell that shrank can bring the end of the table, and what follows it, into the window
            uno::Reference<accessibility::XAccessibleComponent> xPiece(xLastPiece, uno::UNO_QUERY);
            return xPiece.is()
                   && xPiece->getLocationOnScreen().Y - aArea.aParentOnScreen.Y
                              + xPiece->getSize().Height
                          > aArea.nBottom;
        }
        xStart = flowNeighbour(rAfter.front().xContext,
                               accessibility::AccessibleRelationType_CONTENT_FLOWS_FROM);
    }
    catch (const lang::DisposedException&)
    {
        return false;
    }
    if (!xStart.is())
        return false;

    rAfter.clear();
    rNotLaidOut = walkParagraphFlow(pViewShell, xStart, false, aArea.xParent, aArea.aParentOnScreen,
                                    aArea.aOriginOnScreen, aArea.bByArea, aArea.nTop, aArea.nBottom,
                                    nRadius, rSkip, rAfter);
    return true;
}

// Writer reports a level only for a paragraph that carries a bullet or a number.
sal_Int16 getListLevel(const uno::Reference<css::accessibility::XAccessibleText>& xAccText)
{
    // an outline heading is no list item
    const auto xContext = xAccText.query<accessibility::XAccessibleContext>();
    if (!xContext.is() || xContext->getAccessibleRole() == accessibility::AccessibleRole::HEADING)
        return -1;

    sal_Int16 nLevel = -1;
    try
    {
        const cpo::uno::Sequence<css::beans::PropertyValue> aAttributes
            = xAccText->getCharacterAttributes(0, { UNO_NAME_NUMBERING_LEVEL });
        for (const auto& rAttribute : aAttributes)
        {
            if (rAttribute.Name == UNO_NAME_NUMBERING_LEVEL)
                rAttribute.Value >>= nLevel;
        }
    }
    catch (const lang::IndexOutOfBoundsException&)
    {
        return -1;
    }
    return nLevel;
}

struct ListItemText
{
    sal_Int16 nLevel;
    OUString sText;
    tools::Rectangle aTwips;
    std::vector<ParagraphError> aErrors;
    std::vector<SfxParagraphComment> aComments;
};

struct ListWindow
{
    std::vector<ListItemText> aItems;
    std::vector<uno::Reference<accessibility::XAccessibleContext>> aParagraphs;
    size_t nCaretItem = 0;
};

// The run of list paragraphs around the caret's one, in the flow of the text it is in.
void collectListWindow(const SfxViewShell* pViewShell,
                       const uno::Reference<css::accessibility::XAccessibleText>& xAccText,
                       sal_Int32 nRadius, ListWindow& rList)
{
    rList = ListWindow();

    uno::Reference<accessibility::XAccessibleContext> xContext(xAccText, uno::UNO_QUERY);
    if (!xContext.is())
        return;

    const sal_Int16 nCaretLevel = getListLevel(xAccText);
    if (nCaretLevel < 0)
        return;

    uno::Reference<accessibility::XAccessible> xParent = textRoot(xContext);
    if (!xParent.is())
        return;

    uno::Reference<accessibility::XAccessibleComponent> xParentComponent(
        xParent->getAccessibleContext(), uno::UNO_QUERY);
    const css::awt::Point aOriginOnScreen = getTextDocumentOnScreen(
        xParent,
        xParentComponent.is() ? xParentComponent->getLocationOnScreen() : css::awt::Point());

    auto item = [pViewShell,
                 &aOriginOnScreen](sal_Int16 nLevel,
                                   const uno::Reference<accessibility::XAccessibleContext>& xItem,
                                   const uno::Reference<accessibility::XAccessibleText>& xText) {
        return ListItemText{ nLevel, xText->getText(), paragraphTwips(xItem, aOriginOnScreen),
                             collectErrors(xText),
                             pViewShell ? pViewShell->getKitParagraphComments(xText)
                                        : std::vector<SfxParagraphComment>() };
    };

    auto walk = [&xContext, &xParent, &item, nRadius](accessibility::AccessibleRelationType eType,
                                                      ListWindow& rOut) {
        for (uno::Reference<accessibility::XAccessibleContext> xNext
             = flowNeighbour(xContext, eType);
             xNext.is() && static_cast<sal_Int32>(rOut.aItems.size()) < nRadius;
             xNext = flowNeighbour(xNext, eType))
        {
            if (!isSiblingParagraph(xNext, xParent))
                break;
            uno::Reference<accessibility::XAccessibleText> xText(xNext, uno::UNO_QUERY);
            const sal_Int16 nLevel = getListLevel(xText);
            if (nLevel < 0)
                break;
            rOut.aItems.push_back(item(nLevel, xNext, xText));
            rOut.aParagraphs.push_back(xNext);
        }
    };

    ListWindow aBefore;
    walk(accessibility::AccessibleRelationType_CONTENT_FLOWS_FROM, aBefore);
    rList.aItems.assign(std::make_move_iterator(aBefore.aItems.rbegin()),
                        std::make_move_iterator(aBefore.aItems.rend()));
    rList.aParagraphs.assign(aBefore.aParagraphs.rbegin(), aBefore.aParagraphs.rend());

    rList.nCaretItem = rList.aItems.size();
    rList.aItems.push_back(item(nCaretLevel, xContext, xAccText));
    rList.aParagraphs.push_back(xContext);

    ListWindow aAfter;
    walk(accessibility::AccessibleRelationType_CONTENT_FLOWS_TO, aAfter);
    std::move(aAfter.aItems.begin(), aAfter.aItems.end(), std::back_inserter(rList.aItems));
    rList.aParagraphs.insert(rList.aParagraphs.end(), aAfter.aParagraphs.begin(),
                             aAfter.aParagraphs.end());
}

struct CellMarks
{
    std::vector<ParagraphError> aErrors;
    std::vector<SfxParagraphComment> aComments;
};

struct TableCellText
{
    sal_Int32 nCol;
    sal_Int32 nRowSpan;
    sal_Int32 nColSpan;
    OUString sText;
    tools::Rectangle aTwips;
    uno::Reference<accessibility::XAccessible> xCell;
    std::vector<uno::Reference<accessibility::XAccessibleContext>> aParagraphs;
    // the rest of the cell on the next page, when its row is split across the page break
    uno::Reference<accessibility::XAccessible> xRestCell;
    tools::Rectangle aRestTwips;
    CellMarks aMarks;
};

struct TableRowText
{
    sal_Int32 nRow;
    std::vector<TableCellText> aCells;
};

struct TableWindow
{
    sal_Int32 nRowCount = 0;
    sal_Int32 nColCount = 0;
    std::vector<TableRowText> aRows;
    std::vector<uno::Reference<accessibility::XAccessibleContext>> aPieces;
    uno::Reference<accessibility::XAccessible> xCaretCell;
};

void appendMarks(CellMarks& rMarks, const CellMarks& rMore, sal_Int32 nShift)
{
    for (const ParagraphError& rError : rMore.aErrors)
        rMarks.aErrors.push_back({ .nStart = rError.nStart + nShift,
                                   .nEnd = rError.nEnd + nShift,
                                   .bGrammar = rError.bGrammar });
    for (const SfxParagraphComment& rComment : rMore.aComments)
    {
        SfxParagraphComment aComment(rComment);
        aComment.nStart += nShift;
        aComment.nEnd += nShift;
        rMarks.aComments.push_back(std::move(aComment));
    }
}

// A table in the cell is given as its cells' text, one cell per line.
OUString getCellText(const SfxViewShell* pViewShell,
                     const uno::Reference<accessibility::XAccessible>& xCell,
                     std::vector<uno::Reference<accessibility::XAccessibleContext>>& rParagraphs,
                     CellMarks& rMarks)
{
    uno::Reference<accessibility::XAccessibleContext> xCellContext
        = xCell.is() ? xCell->getAccessibleContext() : nullptr;
    if (!xCellContext.is())
        return OUString();

    OUStringBuffer aText;
    const sal_Int64 nCount = xCellContext->getAccessibleChildCount();
    for (sal_Int64 i = 0; i < nCount; ++i)
    {
        uno::Reference<accessibility::XAccessible> xChild = xCellContext->getAccessibleChild(i);
        uno::Reference<accessibility::XAccessibleContext> xChildContext
            = xChild.is() ? xChild->getAccessibleContext() : nullptr;
        if (!xChildContext.is())
            continue;

        OUString sChildText;
        CellMarks aChildMarks;
        const sal_Int16 nRole = xChildContext->getAccessibleRole();
        if (nRole == accessibility::AccessibleRole::TABLE)
        {
            OUStringBuffer aNested;
            const sal_Int64 nCells = xChildContext->getAccessibleChildCount();
            for (sal_Int64 nCell = 0; nCell < nCells; ++nCell)
            {
                CellMarks aCellMarks;
                const OUString sCell = getCellText(
                    pViewShell, xChildContext->getAccessibleChild(nCell), rParagraphs, aCellMarks);
                if (sCell.isEmpty())
                    continue;
                if (!aNested.isEmpty())
                    aNested.append('\n');
                appendMarks(aChildMarks, aCellMarks, aNested.getLength());
                aNested.append(sCell);
            }
            sChildText = aNested.makeStringAndClear();
        }
        else if (isParagraphRole(nRole))
        {
            uno::Reference<accessibility::XAccessibleText> xChildText(xChild, uno::UNO_QUERY);
            if (!xChildText.is())
                continue;
            sChildText = xChildText->getText();
            aChildMarks.aErrors = collectErrors(xChildText);
            if (pViewShell)
                aChildMarks.aComments = pViewShell->getKitParagraphComments(xChildText);
            rParagraphs.push_back(xChildContext);
        }
        else
            continue;

        if (!aText.isEmpty())
            aText.append('\n');
        appendMarks(rMarks, aChildMarks, aText.getLength());
        aText.append(sChildText);
    }
    return aText.makeStringAndClear();
}

OUString getSplitCellText(
    const SfxViewShell* pViewShell, const uno::Reference<accessibility::XAccessible>& xCell,
    const uno::Reference<accessibility::XAccessible>& xRestCell,
    std::vector<uno::Reference<accessibility::XAccessibleContext>>& rParagraphs, CellMarks& rMarks)
{
    OUString sText = getCellText(pViewShell, xCell, rParagraphs, rMarks);
    CellMarks aRestMarks;
    const OUString sRest
        = xRestCell.is() ? getCellText(pViewShell, xRestCell, rParagraphs, aRestMarks) : OUString();
    if (sRest.isEmpty())
        return sText;
    if (sText.isEmpty())
    {
        rMarks = std::move(aRestMarks);
        return sRest;
    }
    appendMarks(rMarks, aRestMarks, sText.getLength() + 1);
    return sText + "\n" + sRest;
}

tools::Rectangle cellTwips(const uno::Reference<accessibility::XAccessible>& xCell,
                           const css::awt::Point& rOriginOnScreen)
{
    return paragraphTwips(xCell.is() ? xCell->getAccessibleContext() : nullptr, rOriginOnScreen);
}

sal_Int32 repeatedHeadingRows(const uno::Reference<accessibility::XAccessibleTable>& xPiece)
{
    uno::Reference<accessibility::XAccessibleExtendedAttributes> xAttributes(xPiece,
                                                                             uno::UNO_QUERY);
    if (!xAttributes.is())
        return 0;
    const OUString sAttributes = xAttributes->getExtendedAttributes();
    static constexpr std::u16string_view sKey = u"repeated-heading-rows:";
    const sal_Int32 nAt = sAttributes.indexOf(sKey);
    return nAt < 0 ? 0 : o3tl::toInt32(sAttributes.subView(nAt + sKey.size()));
}

bool continuesRow(const uno::Reference<accessibility::XAccessibleTable>& xPiece)
{
    uno::Reference<accessibility::XAccessibleExtendedAttributes> xAttributes(xPiece,
                                                                             uno::UNO_QUERY);
    return xAttributes.is()
           && xAttributes->getExtendedAttributes().indexOf(u"continued-row:true;") >= 0;
}

struct TablePiece
{
    uno::Reference<accessibility::XAccessibleTable> xTable;
    sal_Int32 nRepeated; // heading rows the piece repeats from the page before
    sal_Int32 nFirstRow; // row of the whole table that the piece's first own row is
    sal_Int32 nContinued; // 1 when that row is the rest of the page before's last row
};

// The pages' pieces of the table xTable belongs to, in order, and which one xTable is.
std::vector<TablePiece>
getTablePieces(const uno::Reference<accessibility::XAccessibleTable>& xTable, size_t& rCaretPiece)
{
    uno::Reference<accessibility::XAccessibleContext> xTableContext(xTable, uno::UNO_QUERY);
    uno::Reference<accessibility::XAccessible> xParent
        = xTableContext.is() ? xTableContext->getAccessibleParent() : nullptr;
    uno::Reference<accessibility::XAccessibleContext> xParentContext
        = xParent.is() ? xParent->getAccessibleContext() : nullptr;
    rCaretPiece = 0;
    if (!xParentContext.is())
        return { { xTable, 0, 0, 0 } };

    auto tableAt = [&xParentContext](sal_Int64 i) {
        uno::Reference<accessibility::XAccessible> xChild = xParentContext->getAccessibleChild(i);
        return uno::Reference<accessibility::XAccessibleTable>(xChild, uno::UNO_QUERY);
    };
    auto continues = [](const uno::Reference<accessibility::XAccessibleTable>& xPiece) {
        return continuesPreviousPiece(
            uno::Reference<accessibility::XAccessibleContext>(xPiece, uno::UNO_QUERY));
    };
    // Between two pieces Writer lists footnotes, footer, header and floating objects in layer order.
    auto isBetweenPieces = [&xParentContext](sal_Int64 i) {
        uno::Reference<accessibility::XAccessible> xChild = xParentContext->getAccessibleChild(i);
        uno::Reference<accessibility::XAccessibleContext> xChildContext
            = xChild.is() ? xChild->getAccessibleContext() : nullptr;
        if (!xChildContext.is())
            return false;
        const sal_Int16 nRole = xChildContext->getAccessibleRole();
        return nRole != accessibility::AccessibleRole::TABLE
               && nRole != accessibility::AccessibleRole::PARAGRAPH
               && nRole != accessibility::AccessibleRole::HEADING
               && nRole != accessibility::AccessibleRole::BLOCK_QUOTE;
    };

    const sal_Int64 nIndex = xTableContext->getAccessibleIndexInParent();
    const sal_Int64 nCount = xParentContext->getAccessibleChildCount();
    sal_Int64 nFirst = nIndex;
    while (nFirst > 0 && continues(tableAt(nFirst)))
    {
        sal_Int64 nPrevious = nFirst - 1;
        while (nPrevious >= 0 && isBetweenPieces(nPrevious))
            --nPrevious;
        if (nPrevious < 0 || !tableAt(nPrevious).is())
            break;
        nFirst = nPrevious;
    }

    std::vector<TablePiece> aPieces;
    sal_Int32 nRow = 0;
    for (sal_Int64 i = nFirst; i < nCount; ++i)
    {
        if (i > nFirst && isBetweenPieces(i))
            continue;
        uno::Reference<accessibility::XAccessibleTable> xPiece = i == nIndex ? xTable : tableAt(i);
        if (!xPiece.is() || (i > nFirst && !continues(xPiece)))
            break;
        const sal_Int32 nRepeated = i > nFirst ? repeatedHeadingRows(xPiece) : 0;
        const sal_Int32 nContinued = i > nFirst && continuesRow(xPiece) ? 1 : 0;
        if (i == nIndex)
            rCaretPiece = aPieces.size();
        aPieces.push_back({ xPiece, nRepeated, nRow - nContinued, nContinued });
        nRow += xPiece->getAccessibleRowCount() - nRepeated - nContinued;
    }
    return aPieces;
}

uno::Reference<accessibility::XAccessibleTable>
firstTablePiece(const uno::Reference<accessibility::XAccessibleTable>& xTable)
{
    size_t nCaretPiece = 0;
    try
    {
        return getTablePieces(xTable, nCaretPiece).front().xTable;
    }
    // a deleted table is a piece of nothing
    catch (const lang::DisposedException&)
    {
        return xTable;
    }
}

sal_Int32 wholeTableRowCount(const uno::Reference<accessibility::XAccessibleTable>& xTable)
{
    size_t nCaretPiece = 0;
    const std::vector<TablePiece> aPieces = getTablePieces(xTable, nCaretPiece);
    const TablePiece& rLast = aPieces.back();
    return rLast.nFirstRow + rLast.xTable->getAccessibleRowCount() - rLast.nRepeated;
}

sal_Int32 wholeTableRow(const uno::Reference<accessibility::XAccessibleTable>& xTable,
                        sal_Int32 nRow)
{
    size_t nCaretPiece = 0;
    const std::vector<TablePiece> aPieces = getTablePieces(xTable, nCaretPiece);
    return aPieces[nCaretPiece].nFirstRow + nRow - aPieces[nCaretPiece].nRepeated;
}

// The rows around the caret's row of the innermost table holding the paragraph.
void collectTableWindow(const SfxViewShell* pViewShell,
                        const uno::Reference<css::accessibility::XAccessibleText>& xAccText,
                        sal_Int32 nRadius, TableWindow& rTable)
{
    rTable = TableWindow();

    uno::Reference<accessibility::XAccessibleContext> xContext(xAccText, uno::UNO_QUERY);
    if (!xContext.is())
        return;

    uno::Reference<accessibility::XAccessibleTable> xTable;
    sal_Int64 nChildIndex = 0;
    lookForParentTable(xContext, xTable, nChildIndex);
    if (!xTable.is())
        return;

    uno::Reference<accessibility::XAccessible> xParent = textRoot(xContext);
    uno::Reference<accessibility::XAccessibleComponent> xParentComponent(
        xParent.is() ? xParent->getAccessibleContext() : nullptr, uno::UNO_QUERY);
    const css::awt::Point aOriginOnScreen = getTextDocumentOnScreen(
        xParent,
        xParentComponent.is() ? xParentComponent->getLocationOnScreen() : css::awt::Point());

    try
    {
        size_t nCaretPiece = 0;
        const std::vector<TablePiece> aPieces = getTablePieces(xTable, nCaretPiece);
        for (const TablePiece& rPiece : aPieces)
            rTable.aPieces.emplace_back(rPiece.xTable, uno::UNO_QUERY);
        const TablePiece& rLastPiece = aPieces.back();
        rTable.nRowCount = rLastPiece.nFirstRow + rLastPiece.xTable->getAccessibleRowCount()
                           - rLastPiece.nRepeated;
        rTable.nColCount = xTable->getAccessibleColumnCount();
        const TablePiece& rCaretPiece = aPieces[nCaretPiece];
        const sal_Int32 nCaretRow
            = rCaretPiece.nFirstRow + xTable->getAccessibleRow(nChildIndex) - rCaretPiece.nRepeated;
        const sal_Int32 nFirst = std::max<sal_Int32>(0, nCaretRow - nRadius);
        const sal_Int32 nLast = std::min<sal_Int32>(rTable.nRowCount - 1, nCaretRow + nRadius);

        size_t nPiece = 0;
        for (sal_Int32 nRow = nFirst; nRow <= nLast; ++nRow)
        {
            while (nPiece + 1 < aPieces.size()
                   && aPieces[nPiece + 1].nFirstRow + aPieces[nPiece + 1].nContinued <= nRow)
                ++nPiece;
            const uno::Reference<accessibility::XAccessibleTable>& xPiece = aPieces[nPiece].xTable;
            const sal_Int32 nPieceRow
                = nRow - aPieces[nPiece].nFirstRow + aPieces[nPiece].nRepeated;
            // a row split across the page break is given once, with the text of both parts
            const TablePiece* pRest = nPiece + 1 < aPieces.size() && aPieces[nPiece + 1].nContinued
                                              && aPieces[nPiece + 1].nFirstRow == nRow
                                          ? &aPieces[nPiece + 1]
                                          : nullptr;

            TableRowText aRow{ nRow, {} };
            for (sal_Int32 nCol = 0; nCol < xPiece->getAccessibleColumnCount(); ++nCol)
            {
                const sal_Int64 nIndex = xPiece->getAccessibleIndex(nPieceRow, nCol);
                // a merged cell is listed once, at its top left position
                if (xPiece->getAccessibleRow(nIndex) != nPieceRow
                    || xPiece->getAccessibleColumn(nIndex) != nCol)
                    continue;
                const uno::Reference<accessibility::XAccessible> xCell
                    = xPiece->getAccessibleCellAt(nPieceRow, nCol);
                const uno::Reference<accessibility::XAccessible> xRestCell
                    = pRest && nCol < pRest->xTable->getAccessibleColumnCount()
                          ? pRest->xTable->getAccessibleCellAt(pRest->nRepeated, nCol)
                          : nullptr;
                std::vector<uno::Reference<accessibility::XAccessibleContext>> aCellParagraphs;
                CellMarks aCellMarks;
                OUString sText
                    = getSplitCellText(pViewShell, xCell, xRestCell, aCellParagraphs, aCellMarks);
                aRow.aCells.push_back(
                    { nCol, xPiece->getAccessibleRowExtentAt(nPieceRow, nCol),
                      xPiece->getAccessibleColumnExtentAt(nPieceRow, nCol), std::move(sText),
                      cellTwips(xCell, aOriginOnScreen), xCell, std::move(aCellParagraphs),
                      xRestCell, cellTwips(xRestCell, aOriginOnScreen), std::move(aCellMarks) });
            }
            rTable.aRows.push_back(std::move(aRow));
        }
        rTable.xCaretCell = xContext->getAccessibleParent();
    }
    catch (const lang::IndexOutOfBoundsException&)
    {
        rTable = TableWindow();
    }
}

// Typing in the cell collected last changes only that cell, unless it grew or gained a paragraph.
bool refreshCaretCell(const SfxViewShell* pViewShell,
                      const uno::Reference<css::accessibility::XAccessibleText>& xAccText,
                      TableWindow& rTable)
{
    uno::Reference<accessibility::XAccessibleContext> xContext(xAccText, uno::UNO_QUERY);
    if (!xContext.is() || !rTable.xCaretCell.is()
        || xContext->getAccessibleParent() != rTable.xCaretCell)
        return false;

    for (TableRowText& rRow : rTable.aRows)
    {
        for (TableCellText& rCell : rRow.aCells)
        {
            if (rCell.xCell != rTable.xCaretCell && rCell.xRestCell != rTable.xCaretCell)
                continue;

            uno::Reference<accessibility::XAccessible> xParent = textRoot(xContext);
            uno::Reference<accessibility::XAccessibleComponent> xParentComponent(
                xParent.is() ? xParent->getAccessibleContext() : nullptr, uno::UNO_QUERY);
            const css::awt::Point aOriginOnScreen = getTextDocumentOnScreen(
                xParent, xParentComponent.is() ? xParentComponent->getLocationOnScreen()
                                               : css::awt::Point());
            if (cellTwips(rCell.xCell, aOriginOnScreen) != rCell.aTwips
                || cellTwips(rCell.xRestCell, aOriginOnScreen) != rCell.aRestTwips)
                return false;

            std::vector<uno::Reference<accessibility::XAccessibleContext>> aParagraphs;
            CellMarks aMarks;
            OUString sText
                = getSplitCellText(pViewShell, rCell.xCell, rCell.xRestCell, aParagraphs, aMarks);
            if (aParagraphs != rCell.aParagraphs)
                return false;
            rCell.sText = std::move(sText);
            rCell.aMarks = std::move(aMarks);
            return true;
        }
    }
    return false;
}

sal_Int32 getListPrefixSize(const uno::Reference<css::accessibility::XAccessibleText>& xAccText)
{
    if (!xAccText.is())
        return 0;

    OUString sText = xAccText->getText();
    sal_Int32 nLength = sText.getLength();
    if (nLength <= 0)
        return 0;

    cpo::uno::Sequence< css::beans::PropertyValue > aRunAttributeList;
    cpo::uno::Sequence<OUString> aRequestedAttributes
        = { UNO_NAME_NUMBERING_LEVEL, UNO_NAME_NUMBERING, u"NumberingPrefix"_ustr };
    aRunAttributeList = xAccText->getCharacterAttributes(0, aRequestedAttributes);

    sal_Int16 nLevel = -1;
    bool bIsCounted = false;
    for (const auto& attribute: aRunAttributeList)
    {
        if (attribute.Name.isEmpty())
            continue;
        if (attribute.Name == UNO_NAME_NUMBERING_LEVEL)
           attribute.Value >>= nLevel;
        else if (attribute.Name == UNO_NAME_NUMBERING)
           attribute.Value >>= bIsCounted;
        else if (attribute.Name == "NumberingPrefix")
            return 0; // the label is not in the text
    }
    if (nLevel < 0 || !bIsCounted)
        return 0;

    css::accessibility::TextSegment aTextSegment =
        xAccText->getTextAtIndex(0, css::accessibility::AccessibleTextType::ATTRIBUTE_RUN);

    SAL_INFO("kit.a11y", "getListPrefixSize: prefix: " << aTextSegment.SegmentText << ", level: " << nLevel);

    return aTextSegment.SegmentEnd;
}

void aboutTextFormatting(std::string msg, const uno::Reference<css::accessibility::XAccessibleText>& xAccText)
{
    if (!xAccText.is())
        return;

    OUString sText = xAccText->getText();
    sal_Int32 nLength = sText.getLength();
    if (nLength <= 0)
        return;

    cpo::uno::Reference<css::accessibility::XAccessibleTextAttributes>
        xAccTextAttr(xAccText, uno::UNO_QUERY);
    cpo::uno::Sequence< OUString > aRequestedAttributes;

    sal_Int32 nPos = 0;
    while (nPos < nLength)
    {
        css::accessibility::TextSegment aTextSegment =
                xAccText->getTextAtIndex(nPos, css::accessibility::AccessibleTextType::ATTRIBUTE_RUN);
        SAL_INFO("kit.a11y", msg << ": "
                "text segment: '" << aTextSegment.SegmentText
                << "', start: " << aTextSegment.SegmentStart
                << ", end: " << aTextSegment.SegmentEnd);

        cpo::uno::Sequence< css::beans::PropertyValue > aRunAttributeList;
        if (xAccTextAttr.is())
        {
            aRunAttributeList = xAccTextAttr->getRunAttributes(nPos, aRequestedAttributes);
        }
        else
        {
            aRunAttributeList = xAccText->getCharacterAttributes(nPos, aRequestedAttributes);
        }

        sal_Int32 nSize = aRunAttributeList.getLength();
        SAL_INFO("kit.a11y",
                 msg << ": attribute list size: " << nSize);
        if (nSize)
        {
            OUString sValue;
            OUString sAttributes = u"{ "_ustr;
            for (const auto& attribute: aRunAttributeList)
            {
                if (attribute.Name.isEmpty())
                    continue;

                if (attribute.Name == "CharHeight" || attribute.Name == "CharWeight")
                {
                    float fValue = 0;
                    attribute.Value >>= fValue;
                    sValue = OUString::number(fValue);
                }
                else if (attribute.Name == "CharPosture")
                {
                    awt::FontSlant nValue = awt::FontSlant_NONE;
                    attribute.Value >>= nValue;
                    sValue = OUString::number(static_cast<unsigned int>(nValue));
                }
                else if (attribute.Name == "CharUnderline")
                {
                    sal_Int16 nValue = 0;
                    attribute.Value >>= nValue;
                    sValue = OUString::number(nValue);
                }
                else if (attribute.Name == "CharFontName")
                {
                    attribute.Value >>= sValue;
                }
                else if (attribute.Name == "Rsid")
                {
                    sal_uInt32 nValue = 0;
                    attribute.Value >>= nValue;
                    sValue = OUString::number(nValue);
                }
                else if (attribute.Name == UNO_NAME_NUMBERING_LEVEL)
                {
                    sal_Int16 nValue(-1);
                    attribute.Value >>= nValue;
                    sValue = OUString::number(nValue);
                }
                else if (attribute.Name == UNO_NAME_NUMBERING)
                {
                    bool bValue(false);
                    attribute.Value >>= bValue;
                    sValue = OUString::boolean(bValue);
                }
                else if (attribute.Name == UNO_NAME_NUMBERING_RULES)
                {
                    attribute.Value >>= sValue;
                }

                if (!sValue.isEmpty())
                {
                    if (sAttributes != "{ ")
                        sAttributes += ", ";
                    sAttributes += attribute.Name + ": " + sValue;
                    sValue = u""_ustr;
                }
            }
            sAttributes += " }";
            SAL_INFO("kit.a11y",
                     msg << ": " << sAttributes);
        }
        nPos = aTextSegment.SegmentEnd + 1;
    }
}

void aboutParagraph(const std::string& msg, const OUString& rsParagraphContent, sal_Int32 nCaretPosition,
                    sal_Int32 nSelectionStart, sal_Int32 nSelectionEnd, sal_Int32 nListPrefixLength,
                    bool force = false)
{
    SAL_INFO("kit.a11y", msg << ": "
            "\n text content: \"" << rsParagraphContent << "\""
            "\n caret pos: " << nCaretPosition
            << "\n selection: start: " << nSelectionStart << ", end: " << nSelectionEnd
            << "\n list prefix length: " << nListPrefixLength
            << "\n force: " << force
            );
}

void aboutParagraph(const std::string& msg, const uno::Reference<css::accessibility::XAccessibleText>& xAccText,
                    bool force = false)
{
    if (!xAccText.is())
        return;

    OUString sText = xAccText->getText();
    sal_Int32 nCaretPosition = xAccText->getCaretPosition();
    sal_Int32 nSelectionStart = xAccText->getSelectionStart();
    sal_Int32 nSelectionEnd = xAccText->getSelectionEnd();
    sal_Int32 nListPrefixLength = getListPrefixSize(xAccText);
    aboutParagraph(msg, sText, nCaretPosition, nSelectionStart, nSelectionEnd, nListPrefixLength, force);
}

void aboutFocusedCellChanged(sal_Int32 nOutCount, const std::vector<TableSizeType>& aInList,
                             sal_Int32 nRow, sal_Int32 nCol, sal_Int32 nRowSpan, sal_Int32 nColSpan)
{
    std::stringstream inListStream;
    inListStream << "[ ";
    for (const auto& rTableSize: aInList)
    {
        inListStream << "{ rowCount: " << rTableSize.nRowCount << " colCount: " << rTableSize.nColCount << " } ";
    }
    inListStream << "]";

    SAL_INFO("kit.a11y", "KitDocumentFocusListener::notifyFocusedCellChanged: "
            "\n outCount: " << nOutCount
            << "\n inList: " << inListStream.str()
            << "\n row: " << nRow
            << "\n column: " << nCol
            << "\n rowSpan: " << nRowSpan
            << "\n colSpan: " << nColSpan
            );
}
} // anonymous namespace

class KitDocumentFocusListener :
    public ::cppu::WeakImplHelper< accessibility::XAccessibleEventListener >
{
    static constexpr sal_Int64 MAX_ATTACHABLE_CHILDREN = 100;
    static constexpr sal_Int32 PARAGRAPH_WINDOW = 10;
    static constexpr sal_Int32 LIST_ITEM_WINDOW = 25;
    static constexpr sal_Int32 TABLE_ROW_WINDOW = 25;

    const SfxViewShell* m_pViewShell;
    sal_Int16 m_nDocumentType;
    std::unordered_set<uno::Reference<cpo::uno::XInterface>> m_aRefList;
    OUString m_sFocusedParagraph;
    sal_Int32 m_nCaretPosition;
    sal_Int32 m_nSelectionStart;
    sal_Int32 m_nSelectionEnd;
    sal_Int32 m_nListPrefixLength;
    sal_Int32 m_nHeadingLevel;
    SfxParagraphArea m_eArea;
    std::vector<ParagraphLink> m_aFocusedLinks;
    std::vector<ParagraphFormat> m_aFocusedFormats;
    std::vector<ParagraphChange> m_aFocusedChanges;
    std::vector<ParagraphImage> m_aFocusedImages;
    std::vector<SfxParagraphComment> m_aFocusedComments;
    std::vector<SfxParagraphContentControl> m_aFocusedContentControls;
    std::vector<ParagraphError> m_aFocusedErrors;
    mutable std::vector<ContextParagraph> m_aParagraphsBefore;
    mutable std::vector<ContextParagraph> m_aParagraphsAfter;
    mutable ListWindow m_aList;
    mutable TableWindow m_aTable;
    mutable tools::Rectangle m_aContextVisibleArea;
    // the paragraphs around the caret stop before a paragraph that is not laid out yet
    mutable bool m_bWindowEndsBeforeNotLaidOut = false;
    uno::Reference<accessibility::XAccessibleText> m_xFocusedText;
    // a new number for each paragraph the caret goes to, see updateParagraphInfo
    sal_Int32 m_nParagraphId = 0;
    uno::Reference<accessibility::XAccessibleTable> m_xLastTable;
    OUString m_sSelectedText;
    bool m_bIsEditingCell;
    // used for text content of a shape
    bool m_bIsEditingInSelection;
    OUString m_sSelectedCellAddress;
    uno::Reference<accessibility::XAccessible> m_xSelectedObject;
    // a Writer frame reported as selected, whose deselection Writer does not report
    std::optional<OUString> m_oSelectedFrameName;
    // only compared with a NAME_CHANGED source
    cpo::uno::WeakReference<accessibility::XAccessible> m_xSelectedFrame;

public:
    explicit KitDocumentFocusListener(const SfxViewShell* pViewShell);

    /// @throws lang::IndexOutOfBoundsException
    /// @throws uno::RuntimeException
    void attachRecursive(
        const uno::Reference< accessibility::XAccessible >& xAccessible
    );

    /// @throws lang::IndexOutOfBoundsException
    /// @throws uno::RuntimeException
    void attachRecursive(
        const uno::Reference< accessibility::XAccessible >& xAccessible,
        const uno::Reference< accessibility::XAccessibleContext >& xContext
    );

    /// @throws lang::IndexOutOfBoundsException
    /// @throws uno::RuntimeException
    void attachRecursive(
        const uno::Reference< accessibility::XAccessible >& xAccessible,
        const uno::Reference< accessibility::XAccessibleContext >& xContext,
        const sal_Int64 nStateSet
    );

    /// The number of children of xContext to attach to and to detach from, counted from the first
    /// child: every cell of a table on a slide, and at most MAX_ATTACHABLE_CHILDREN children of
    /// anything else.
    /// @throws uno::RuntimeException
    sal_Int64 getAttachableChildCount(
        const uno::Reference<accessibility::XAccessibleContext>& xContext) const;

    /// Attaches to each attachable child of xContext and to what is below it.
    /// @throws lang::IndexOutOfBoundsException
    /// @throws uno::RuntimeException
    void attachChildren(const uno::Reference<accessibility::XAccessibleContext>& xContext);

    // Writer sends no CHILD event when the caret enters a paragraph whose accessible object
    // already exists, e.g. one kept alive by the accessible object of a shape in it.
    void attachContextParagraphs();
    // bAfterLayout walks the paragraphs again even when the caret cell and the visible area are
    // as they were
    void collectAndAttachContextWindow(
        const uno::Reference<css::accessibility::XAccessibleText>& xAccText,
        bool bAfterLayout = false);

    /// @throws lang::IndexOutOfBoundsException
    /// @throws uno::RuntimeException
    void detachRecursive(const uno::Reference<accessibility::XAccessible>& xAccessible);

    /// @throws lang::IndexOutOfBoundsException
    /// @throws uno::RuntimeException
    void detachRecursive(const uno::Reference<accessibility::XAccessibleContext>& xContext);

    /// @throws lang::IndexOutOfBoundsException
    /// @throws uno::RuntimeException
    void detachRecursive(const uno::Reference<accessibility::XAccessibleContext>& xContext,
                         const sal_Int64 nStateSet);

    /// also from the objects a walk of the tree misses
    void detachAll();

    bool isAttached(const uno::Reference<accessibility::XAccessible>& xAccessible) const;

    /// @throws lang::IndexOutOfBoundsException
    /// @throws uno::RuntimeException
    static uno::Reference< accessibility::XAccessible > getAccessible(const lang::EventObject& aEvent );

    // XEventListener
    virtual void disposing( const lang::EventObject& Source ) override;

    // XAccessibleEventListener
    virtual void notifyEvent( const accessibility::AccessibleEventObject& aEvent ) override;

    void notifyEditingInSelectionState(bool bParagraph = true);
    void notifyFocusedParagraphChanged(bool force = false);
    void notifyCaretChanged();
    void notifyTextSelectionChanged();
    void notifyFocusedCellChanged(sal_Int32 nOutCount, const std::vector<TableSizeType>& aInList, sal_Int32 nRow, sal_Int32 nCol, sal_Int32 nRowSpan, sal_Int32 nColSpan);
    void notifySelectionChanged(const uno::Reference<accessibility::XAccessible>& xAccObj, const OUString& sAction);
    void notifySelectionChanged(bool bIsCell, const OUString& sAction, const OUString& sName,
                                const OUString& sTextContent,
                                const std::optional<SfxContentControl>& oContentControl = {});

    std::string getFocusedParagraph();
    tools::Rectangle visibleArea() const;
    void collectContextWindow(const uno::Reference<css::accessibility::XAccessibleText>& xAccText,
                              bool bAfterLayout = false) const;
    // Writer has laid out the whole document, so paragraphs that were not laid out are now
    void layoutFinished();
    int getCaretPosition() const;
    bool setCaretInTableCell(sal_Int32 nRow, sal_Int32 nCol, bool bEnd);

private:
    void paragraphPropertiesToTree(boost::property_tree::ptree& aPayloadTree, bool force = false) const;
    void paragraphPropertiesToJson(std::string& aPayload, bool force = false) const;
    bool updateParagraphInfo(const uno::Reference<css::accessibility::XAccessibleText>& xAccText,
                             bool force, const std::string& msg = "");
    void updateAndNotifyParagraph(const uno::Reference<css::accessibility::XAccessibleText>& xAccText,
                                  bool force, const std::string& msg = "");
    void resetParagraphInfo();
    void onFocusedParagraphInWriterTable(const uno::Reference<accessibility::XAccessibleTable>& xTable,
                                         sal_Int64 nChildIndex,
                                         const uno::Reference<accessibility::XAccessibleText>& xAccText);
    uno::Reference< accessibility::XAccessible >
    getSelectedObject(const accessibility::AccessibleEventObject& aEvent) const;
    void onShapeSelectionChanged(const Reference<accessibility::XAccessible>& xSelectedObject,
                                 const OUString& sAction);
};

KitDocumentFocusListener::KitDocumentFocusListener(const SfxViewShell* pViewShell)
    : m_pViewShell(pViewShell)
    , m_nDocumentType(0)
    , m_nCaretPosition(0)
    , m_nSelectionStart(0)
    , m_nSelectionEnd(0)
    , m_nListPrefixLength(0)
    , m_nHeadingLevel(0)
    , m_eArea(SfxParagraphArea::Body)
    , m_bIsEditingCell(false)
    , m_bIsEditingInSelection(false)
{
}

void KitDocumentFocusListener::paragraphPropertiesToTree(boost::property_tree::ptree& aPayloadTree, bool force) const
{
    bool bLeftToRight = m_nCaretPosition == m_nSelectionEnd;
    aPayloadTree.put("content", m_sFocusedParagraph.toUtf8().getStr());
    aPayloadTree.put("paragraphId", m_nParagraphId);
    aPayloadTree.put("position", m_nCaretPosition);
    aPayloadTree.put("start", bLeftToRight ? m_nSelectionStart : m_nSelectionEnd);
    aPayloadTree.put("end", bLeftToRight ? m_nSelectionEnd : m_nSelectionStart);
    if (m_nListPrefixLength > 0)
        aPayloadTree.put("listPrefixLength", m_nListPrefixLength);
    if (m_nHeadingLevel > 0)
        aPayloadTree.put("headingLevel", m_nHeadingLevel);
    if (m_eArea != SfxParagraphArea::Body)
        aPayloadTree.put("area", std::string(getAreaName(m_eArea)));
    if (!m_aFocusedLinks.empty())
        aPayloadTree.add_child("links", makeLinksTree(m_aFocusedLinks));
    if (!m_aFocusedFormats.empty())
        aPayloadTree.add_child("formats", makeFormatsTree(m_aFocusedFormats));
    if (!m_aFocusedChanges.empty())
        aPayloadTree.add_child("changes", makeChangesTree(m_aFocusedChanges));
    if (!m_aFocusedImages.empty())
        aPayloadTree.add_child("images", makeImagesTree(m_aFocusedImages));
    if (!m_aFocusedComments.empty())
        aPayloadTree.add_child("comments", makeCommentsTree(m_aFocusedComments));
    if (!m_aFocusedContentControls.empty())
        aPayloadTree.add_child("contentControls",
                               makeContentControlsTree(m_aFocusedContentControls));
    if (!m_aFocusedErrors.empty())
        aPayloadTree.add_child("errors", makeErrorsTree(m_aFocusedErrors));
    if (!m_aParagraphsBefore.empty() || !m_aParagraphsAfter.empty())
    {
        auto toArray = [](const std::vector<ContextParagraph>& rParagraphs, auto aValue) {
            boost::property_tree::ptree aArray;
            for (const ContextParagraph& rParagraph : rParagraphs)
            {
                boost::property_tree::ptree aNode;
                aNode.put("", aValue(rParagraph));
                aArray.push_back(std::make_pair("", aNode));
            }
            return aArray;
        };
        auto aText = [](const ContextParagraph& r) { return std::string(r.aText.toUtf8()); };
        auto aRect = [](const ContextParagraph& r) { return std::string(r.aTwips.toString()); };
        auto aLevel = [](const ContextParagraph& r) { return r.nLevel; };
        aPayloadTree.add_child("before", toArray(m_aParagraphsBefore, aText));
        aPayloadTree.add_child("after", toArray(m_aParagraphsAfter, aText));
        aPayloadTree.add_child("beforeRects", toArray(m_aParagraphsBefore, aRect));
        aPayloadTree.add_child("afterRects", toArray(m_aParagraphsAfter, aRect));
        auto isHeading = [](const ContextParagraph& r) { return r.nLevel > 0; };
        if (std::any_of(m_aParagraphsBefore.begin(), m_aParagraphsBefore.end(), isHeading)
            || std::any_of(m_aParagraphsAfter.begin(), m_aParagraphsAfter.end(), isHeading))
        {
            aPayloadTree.add_child("beforeLevels", toArray(m_aParagraphsBefore, aLevel));
            aPayloadTree.add_child("afterLevels", toArray(m_aParagraphsAfter, aLevel));
        }
        // left out where no paragraph has such elements
        auto addElements = [&](const char* pName, const std::vector<ContextParagraph>& rParagraphs,
                               auto pElements, auto makeTree) {
            auto hasNone
                = [pElements](const ContextParagraph& r) { return (r.*pElements).empty(); };
            if (std::all_of(rParagraphs.begin(), rParagraphs.end(), hasNone))
                return;
            boost::property_tree::ptree aArray;
            for (const ContextParagraph& rParagraph : rParagraphs)
                aArray.push_back(std::make_pair("", makeTree(rParagraph.*pElements)));
            aPayloadTree.add_child(pName, aArray);
        };
        addElements("beforeLinks", m_aParagraphsBefore, &ContextParagraph::aLinks, makeLinksTree);
        addElements("afterLinks", m_aParagraphsAfter, &ContextParagraph::aLinks, makeLinksTree);
        addElements("beforeFormats", m_aParagraphsBefore, &ContextParagraph::aFormats,
                    makeFormatsTree);
        addElements("afterFormats", m_aParagraphsAfter, &ContextParagraph::aFormats,
                    makeFormatsTree);
        addElements("beforeChanges", m_aParagraphsBefore, &ContextParagraph::aChanges,
                    makeChangesTree);
        addElements("afterChanges", m_aParagraphsAfter, &ContextParagraph::aChanges,
                    makeChangesTree);
        addElements("beforeImages", m_aParagraphsBefore, &ContextParagraph::aImages,
                    makeImagesTree);
        addElements("afterImages", m_aParagraphsAfter, &ContextParagraph::aImages, makeImagesTree);
        addElements("beforeComments", m_aParagraphsBefore, &ContextParagraph::aComments,
                    makeCommentsTree);
        addElements("afterComments", m_aParagraphsAfter, &ContextParagraph::aComments,
                    makeCommentsTree);
        addElements("beforeContentControls", m_aParagraphsBefore,
                    &ContextParagraph::aContentControls, makeContentControlsTree);
        addElements("afterContentControls", m_aParagraphsAfter, &ContextParagraph::aContentControls,
                    makeContentControlsTree);
        addElements("beforeErrors", m_aParagraphsBefore, &ContextParagraph::aErrors,
                    makeErrorsTree);
        addElements("afterErrors", m_aParagraphsAfter, &ContextParagraph::aErrors, makeErrorsTree);
    }
    if (!m_aList.aItems.empty())
    {
        boost::property_tree::ptree aItems;
        for (const ListItemText& rItem : m_aList.aItems)
        {
            boost::property_tree::ptree aNode;
            aNode.put("level", rItem.nLevel);
            aNode.put("text", rItem.sText.toUtf8().getStr());
            aNode.put("rect", rItem.aTwips.toString());
            if (!rItem.aErrors.empty())
                aNode.add_child("errors", makeErrorsTree(rItem.aErrors));
            if (!rItem.aComments.empty())
                aNode.add_child("comments", makeCommentsTree(rItem.aComments));
            aItems.push_back(std::make_pair("", aNode));
        }
        boost::property_tree::ptree aList;
        aList.add_child("items", aItems);
        aList.put("caretItem", m_aList.nCaretItem);
        aPayloadTree.add_child("list", aList);
    }
    if (!m_aTable.aRows.empty())
    {
        boost::property_tree::ptree aRows;
        for (const TableRowText& rRow : m_aTable.aRows)
        {
            boost::property_tree::ptree aCells;
            for (const TableCellText& rCell : rRow.aCells)
            {
                boost::property_tree::ptree aCell;
                aCell.put("col", rCell.nCol);
                aCell.put("text", rCell.sText.toUtf8().getStr());
                if (!rCell.aMarks.aErrors.empty())
                    aCell.add_child("errors", makeErrorsTree(rCell.aMarks.aErrors));
                if (!rCell.aMarks.aComments.empty())
                    aCell.add_child("comments", makeCommentsTree(rCell.aMarks.aComments));
                if (rCell.nRowSpan > 1)
                    aCell.put("rowSpan", rCell.nRowSpan);
                if (rCell.nColSpan > 1)
                    aCell.put("colSpan", rCell.nColSpan);
                aCells.push_back(std::make_pair("", aCell));
            }
            boost::property_tree::ptree aRow;
            aRow.put("row", rRow.nRow);
            aRow.add_child("cells", aCells);
            aRows.push_back(std::make_pair("", aRow));
        }
        boost::property_tree::ptree aTable;
        aTable.put("rowCount", m_aTable.nRowCount);
        aTable.put("colCount", m_aTable.nColCount);
        aTable.add_child("rows", aRows);
        aPayloadTree.add_child("table", aTable);
    }
    if (force)
        aPayloadTree.put("force", 1);
}

void KitDocumentFocusListener::paragraphPropertiesToJson(std::string& aPayload, bool force) const
{
    boost::property_tree::ptree aPayloadTree;
    paragraphPropertiesToTree(aPayloadTree, force);
    std::stringstream aStream;
    boost::property_tree::write_json(aStream, aPayloadTree, false);
    aPayload = aStream.str();
}

tools::Rectangle KitDocumentFocusListener::visibleArea() const
{
    return m_pViewShell ? m_pViewShell->getKitVisibleArea() : tools::Rectangle();
}

void KitDocumentFocusListener::collectContextWindow(
    const uno::Reference<css::accessibility::XAccessibleText>& xAccText, bool bAfterLayout) const
{
    m_aList = ListWindow();
    bool bCaretCellRefreshed = false;
    bool bCaretCellResized = false;
    if (!isText(m_nDocumentType))
        m_aTable = TableWindow();
    else
    {
        const uno::Reference<accessibility::XAccessible> xLastCaretCell = m_aTable.xCaretCell;
        bCaretCellRefreshed = refreshCaretCell(m_pViewShell, xAccText, m_aTable);
        if (!bCaretCellRefreshed)
        {
            collectTableWindow(m_pViewShell, xAccText, TABLE_ROW_WINDOW, m_aTable);
            bCaretCellResized = xLastCaretCell.is() && m_aTable.xCaretCell == xLastCaretCell;
        }
        if (m_aTable.aRows.empty())
            collectListWindow(m_pViewShell, xAccText, LIST_ITEM_WINDOW, m_aList);
    }
    const tools::Rectangle aVisibleArea = visibleArea();
    const bool bSameArea = aVisibleArea == m_aContextVisibleArea;
    m_aContextVisibleArea = aVisibleArea;
    if (bCaretCellRefreshed && bSameArea && !bAfterLayout)
        return;
    std::vector<uno::Reference<accessibility::XAccessibleContext>> aSkip = m_aList.aParagraphs;
    aSkip.insert(aSkip.end(), m_aTable.aPieces.begin(), m_aTable.aPieces.end());
    // a table nested in a cell has the caret in the outer table too
    const uno::Reference<accessibility::XAccessibleContext> xCaret(xAccText, uno::UNO_QUERY);
    for (uno::Reference<accessibility::XAccessibleContext> xAncestor
         = xCaret.is() ? getParentContext(xCaret) : nullptr;
         xAncestor.is(); xAncestor = getParentContext(xAncestor))
    {
        if (xAncestor->getAccessibleRole() == accessibility::AccessibleRole::TABLE)
            aSkip.push_back(xAncestor);
    }
    bool bAfterNotLaidOut = false;
    if (bCaretCellResized && bSameArea && !bAfterLayout
        && refreshParagraphsAfter(m_pViewShell, xAccText, PARAGRAPH_WINDOW, aVisibleArea,
                                  m_aTable.aPieces.back(), aSkip, m_aParagraphsAfter,
                                  bAfterNotLaidOut))
    {
        // the paragraphs before the table are as they were
        m_bWindowEndsBeforeNotLaidOut = m_bWindowEndsBeforeNotLaidOut || bAfterNotLaidOut;
        return;
    }
    m_bWindowEndsBeforeNotLaidOut
        = collectParagraphWindow(m_pViewShell, xAccText, PARAGRAPH_WINDOW, aVisibleArea, aSkip,
                                 m_aParagraphsBefore, m_aParagraphsAfter);
}

std::string KitDocumentFocusListener::getFocusedParagraph()
{
    aboutView("KitDocumentFocusListener::getFocusedParagraph", this, m_pViewShell);
    aboutParagraph("KitDocumentFocusListener::getFocusedParagraph",
                   m_sFocusedParagraph, m_nCaretPosition,
                   m_nSelectionStart, m_nSelectionEnd, m_nListPrefixLength);

    if (m_xFocusedText.is() && isDefunct(m_xFocusedText))
    {
        m_aParagraphsBefore.clear();
        m_aParagraphsAfter.clear();
        m_aList = ListWindow();
        m_aTable = TableWindow();
    }
    else if (m_xFocusedText.is())
    {
        collectContextWindow(m_xFocusedText);
        attachContextParagraphs();
    }

    std::string aPayload;
    paragraphPropertiesToJson(aPayload);
    return aPayload;
}

void KitDocumentFocusListener::layoutFinished()
{
    if (!m_bWindowEndsBeforeNotLaidOut || !m_xFocusedText.is() || isDefunct(m_xFocusedText))
        return;
    try
    {
        // the caret may have left the text, e.g. for a selected image
        if (m_xFocusedText->getCaretPosition() < 0)
            return;
        std::string aOldPayload;
        paragraphPropertiesToJson(aOldPayload);
        collectAndAttachContextWindow(m_xFocusedText, /*bAfterLayout=*/true);
        boost::property_tree::ptree aPayloadTree;
        paragraphPropertiesToTree(aPayloadTree);
        std::stringstream aStream;
        boost::property_tree::write_json(aStream, aPayloadTree, false);
        if (aStream.str() == aOldPayload || !m_pViewShell)
            return;
        // the paragraph and the caret are as sent before, only the paragraphs around them differ
        aPayloadTree.put("contextOnly", 1);
        aStream.str({});
        boost::property_tree::write_json(aStream, aPayloadTree, false);
        m_pViewShell->viewCallback(COKitCallbackType::A11Y_FOCUS_CHANGED, OString(aStream.str()));
    }
    catch (const uno::Exception&)
    {
        KIT_WARN("kit.a11y", "KitDocumentFocusListener::layoutFinished: exception caught");
    }
}

int KitDocumentFocusListener::getCaretPosition() const
{
    aboutView("KitDocumentFocusListener::getCaretPosition", this, m_pViewShell);
    SAL_INFO("kit.a11y", "KitDocumentFocusListener::getCaretPosition: " << m_nCaretPosition);
    return m_nCaretPosition;
}

bool KitDocumentFocusListener::setCaretInTableCell(sal_Int32 nRow, sal_Int32 nCol, bool bEnd)
{
    aboutView("KitDocumentFocusListener::setCaretInTableCell", this, m_pViewShell);
    for (const TableRowText& rRow : m_aTable.aRows)
    {
        if (rRow.nRow != nRow)
            continue;
        for (const TableCellText& rCell : rRow.aCells)
        {
            if (rCell.nCol != nCol || rCell.aParagraphs.empty())
                continue;
            uno::Reference<accessibility::XAccessibleText> xText(
                bEnd ? rCell.aParagraphs.back() : rCell.aParagraphs.front(), uno::UNO_QUERY);
            if (isDefunct(xText))
                return false;
            try
            {
                return xText->setCaretPosition(bEnd ? xText->getCharacterCount() : 0);
            }
            catch (const lang::IndexOutOfBoundsException&)
            {
                return false;
            }
        }
    }
    return false;
}

// notifyEditingInSelectionState
// Used for notifying when editing becomes active/disabled for a shape
// bParagraph: should we append currently focused paragraph ?
// The problem is that the initially focused paragraph could not be the one user has clicked on,
// when there are more than a single paragraph.
// So in some case sending the focused paragraph could be misleading.
void KitDocumentFocusListener::notifyEditingInSelectionState(bool bParagraph)
{
    aboutView("KitDocumentFocusListener::notifyEditingInSelectionState", this, m_pViewShell);

    boost::property_tree::ptree aPayloadTree;
    bool bIsCell = !m_sSelectedCellAddress.isEmpty();
    aPayloadTree.put("cell", bIsCell ? 1 : 0);
    if (bIsCell)
    {
        aPayloadTree.put("enabled", m_bIsEditingCell ? 1 : 0);
        if (m_bIsEditingCell)
        {
            aPayloadTree.put("selection", m_sSelectedCellAddress);
            if (bParagraph)
                aPayloadTree.put("paragraph", m_sFocusedParagraph);
        }
    }
    else
    {
        aPayloadTree.put("enabled", m_bIsEditingInSelection ? 1 : 0);
        if (m_bIsEditingInSelection && m_xSelectedObject.is())
        {
            uno::Reference<accessibility::XAccessibleContext> xContext = m_xSelectedObject->getAccessibleContext();
            if (xContext.is())
            {
                OUString sSelectionDescr = xContext->getAccessibleName();
                sSelectionDescr = sSelectionDescr.trim();
                aPayloadTree.put("selection", sSelectionDescr);
                if (bParagraph)
                    aPayloadTree.put("paragraph", m_sFocusedParagraph);
            }
        }
    }

    std::stringstream aStream;
    boost::property_tree::write_json(aStream, aPayloadTree, false);
    std::string aPayload = aStream.str();
    if (m_pViewShell)
    {
        SAL_INFO("kit.a11y", "KitDocumentFocusListener::notifyEditingInSelectionState: payload: \n" << aPayload);
        m_pViewShell->viewCallback(COKitCallbackType::A11Y_EDITING_IN_SELECTION_STATE, OString(aPayload));
    }
}

/// notifyFocusedParagraphChanged
//
//  Notify content, caret position and text selection start/end for the focused paragraph
//  in current view.
//  For focused we don't mean to be necessarily the currently focused accessibility node.
//  It's enough that the caret is present in the paragraph (position != -1).
//  In fact each view has its own accessibility node per each text paragraph.
//  Anyway there can be only one focused accessibility node at time.
//  So when text changes are performed in one view, both accessibility nodes emit
//  a text changed event, anyway only the accessibility node belonging to the view
//  where the text change has occurred is the focused one.
//
//  force: when true update the clipboard content even if client is composing.
//
//  Usually when editing on the client involves composing the clipboard area updating
//  is skipped until the composition is over.
//  On the contrary the composition would be aborted, making dictation not possible.
//  Anyway when the text change has been performed by another view we are in due
//  to update the clipboard content even if the user is in the middle of a composition.
void KitDocumentFocusListener::notifyFocusedParagraphChanged(bool force)
{
    aboutView("KitDocumentFocusListener::notifyFocusedParagraphChanged", this, m_pViewShell);
    std::string aPayload;
    paragraphPropertiesToJson(aPayload, force);
    if (m_pViewShell)
    {
        aboutParagraph("KitDocumentFocusListener::notifyFocusedParagraphChanged",
                       m_sFocusedParagraph, m_nCaretPosition,
                       m_nSelectionStart, m_nSelectionEnd, m_nListPrefixLength, force);

        m_pViewShell->viewCallback(COKitCallbackType::A11Y_FOCUS_CHANGED, OString(aPayload));
    }
}

void KitDocumentFocusListener::notifyCaretChanged()
{
    aboutView("KitDocumentFocusListener::notifyCaretChanged", this, m_pViewShell);
    boost::property_tree::ptree aPayloadTree;
    aPayloadTree.put("position", m_nCaretPosition);
    std::stringstream aStream;
    boost::property_tree::write_json(aStream, aPayloadTree, false);
    std::string aPayload = aStream.str();
    if (m_pViewShell)
    {
        SAL_INFO("kit.a11y", "KitDocumentFocusListener::notifyCaretChanged: " << m_nCaretPosition);
        m_pViewShell->viewCallback(COKitCallbackType::A11Y_CARET_CHANGED, OString(aPayload));
    }
}

void KitDocumentFocusListener::notifyTextSelectionChanged()
{
    aboutView("KitDocumentFocusListener::notifyTextSelectionChanged", this, m_pViewShell);
    bool bLeftToRight = m_nCaretPosition == m_nSelectionEnd;
    boost::property_tree::ptree aPayloadTree;
    aPayloadTree.put("start", bLeftToRight ? m_nSelectionStart : m_nSelectionEnd);
    aPayloadTree.put("end", bLeftToRight ? m_nSelectionEnd : m_nSelectionStart);
    std::stringstream aStream;
    boost::property_tree::write_json(aStream, aPayloadTree, false);
    std::string aPayload = aStream.str();
    if (m_pViewShell)
    {
        SAL_INFO("kit.a11y",  "KitDocumentFocusListener::notifyTextSelectionChanged: "
                "start: " << m_nSelectionStart << ", end: " << m_nSelectionEnd);
        m_pViewShell->viewCallback(COKitCallbackType::A11Y_TEXT_SELECTION_CHANGED, OString(aPayload));
    }
}

void KitDocumentFocusListener::notifyFocusedCellChanged(
        sal_Int32 nOutCount, const std::vector<TableSizeType>& aInList,
        sal_Int32 nRow, sal_Int32 nCol, sal_Int32 nRowSpan, sal_Int32 nColSpan)
{
    aboutView("KitDocumentFocusListener::notifyTablePositionChanged", this, m_pViewShell);
    boost::property_tree::ptree aPayloadTree;
    if (nOutCount > 0)
    {
        aPayloadTree.put("outCount", nOutCount);
    }
    if (!aInList.empty())
    {
        boost::property_tree::ptree aInListNode;
        for (const auto& rTableSize: aInList)
        {
            boost::property_tree::ptree aTableSizeNode;
            aTableSizeNode.put("rowCount", rTableSize.nRowCount);
            aTableSizeNode.put("colCount", rTableSize.nColCount);

            aInListNode.push_back(std::make_pair(std::string(), aTableSizeNode));
        }
        aPayloadTree.add_child("inList", aInListNode);
    }

    aPayloadTree.put("row", nRow);
    aPayloadTree.put("col", nCol);

    if (nRowSpan > 1)
    {
        aPayloadTree.put("rowSpan", nRowSpan);
    }
    if (nColSpan > 1)
    {
        aPayloadTree.put("colSpan", nColSpan);
    }

    boost::property_tree::ptree aContentNode;
    paragraphPropertiesToTree(aContentNode);
    aPayloadTree.add_child("paragraph", aContentNode);

    std::stringstream aStream;
    boost::property_tree::write_json(aStream, aPayloadTree, false);
    std::string aPayload = aStream.str();
    if (m_pViewShell)
    {
        aboutFocusedCellChanged(nOutCount, aInList, nRow, nCol, nRowSpan, nColSpan);
        aboutParagraph("KitDocumentFocusListener::notifyFocusedCellChanged: paragraph: ",
                       m_sFocusedParagraph, m_nCaretPosition, m_nSelectionStart, m_nSelectionEnd,
                       m_nListPrefixLength, false);

        m_pViewShell->viewCallback(COKitCallbackType::A11Y_FOCUSED_CELL_CHANGED, OString(aPayload));
    }
}

void KitDocumentFocusListener::notifySelectionChanged(const uno::Reference<accessibility::XAccessible>& xAccObj,
                                                      const OUString& sAction)
{
    using namespace accessibility;
    if (!xAccObj.is())
        return;

    aboutView("KitDocumentFocusListener::notifySelectionChanged", this, m_pViewShell);
    uno::Reference<XAccessibleContext> xContext = xAccObj->getAccessibleContext();
    if (xContext.is())
    {
        OUString sName = getSelectionName(xContext);
        // a table on a slide is selected itself, a floating table through its frame
        const uno::Reference<XAccessibleContext> xTable
            = xContext->getAccessibleRole() == AccessibleRole::TABLE
                      && isPresentation(m_nDocumentType)
                  ? xContext
                  : getFloatingTable(xContext);

        // check for text content and send it with some limitations:
        // no more than 10 paragraphs, no more than 1000 chars
        bool bIsCell = xContext->getAccessibleRole() == AccessibleRole::TABLE_CELL;
        OUString sTextContent;
        std::optional<SfxContentControl> oContentControl;
        if (sAction == "create" || sAction == "add")
        {
            if (m_pViewShell)
                oContentControl = m_pViewShell->getKitObjectContentControl(xContext);
            const sal_Int64 nMaxJoinedParagraphs = 10;
            // a sentence or so of a text frame, which may hold any amount of text
            const sal_Int32 nMaxTextContentLength
                = xContext->getAccessibleRole() == AccessibleRole::TEXT_FRAME ? 100 : 1000;
            if (bIsCell)
            {
                uno::Reference<XAccessibleText> xAccText(xAccObj, uno::UNO_QUERY);
                if (xAccText.is())
                {
                    sTextContent = getTextWithObjectNames(xAccText);
                    sal_Int32 nTextLength = sTextContent.getLength();
                    if (nTextLength > nMaxTextContentLength)
                    {
                        sTextContent = truncateText(sTextContent, nMaxTextContentLength);
                    }
                }
            }
            else
            {
                // the paragraphs of a table are in its cells
                std::vector<uno::Reference<XAccessibleContext>> aTextParents;
                if (xTable.is())
                {
                    const sal_Int64 nCells
                        = std::min(xTable->getAccessibleChildCount(), nMaxJoinedParagraphs);
                    for (sal_Int64 i = 0; i < nCells; ++i)
                    {
                        if (const uno::Reference<XAccessible> xCell = xTable->getAccessibleChild(i))
                            aTextParents.push_back(xCell->getAccessibleContext());
                    }
                }
                else
                    aTextParents.push_back(xContext);
                sal_Int32 nTotalTextLength = 0;
                bool bFull = false;
                for (const auto& xParent : aTextParents)
                {
                    if (bFull)
                        break;
                    if (!xParent.is())
                        continue;
                    sal_Int64 nChildCount = xParent->getAccessibleChildCount();
                    if (nChildCount > nMaxJoinedParagraphs)
                        nChildCount = nMaxJoinedParagraphs;
                    for (sal_Int64 i = 0; i < nChildCount; ++i)
                    {
                        uno::Reference<XAccessible> xChild = xParent->getAccessibleChild(i);
                        uno::Reference<XAccessibleText> xAccText(xChild, uno::UNO_QUERY);
                        if (!xAccText.is())
                            continue;
                        OUString sText = getTextWithObjectNames(xAccText);
                        sal_Int32 nTextLength = sText.getLength();
                        if (nTextLength < 1)
                            continue;
                        if (nTotalTextLength + nTextLength < nMaxTextContentLength)
                        {
                            nTotalTextLength += nTextLength;
                            sTextContent += sText + " \n";
                        }
                        else
                        {
                            // truncate paragraph
                            sal_Int32 nNewLength = nMaxTextContentLength - nTotalTextLength;
                            sTextContent += truncateText(sText, nNewLength);
                            bFull = true;
                            break;
                        }
                    }
                }
            }
        }

        notifySelectionChanged(bIsCell, sAction, sName, sTextContent, oContentControl);
    }
}

void KitDocumentFocusListener::notifySelectionChanged(
    bool bIsCell, const OUString& sAction, const OUString& sName, const OUString& sTextContent,
    const std::optional<SfxContentControl>& oContentControl)
{
    boost::property_tree::ptree aPayloadTree;
    aPayloadTree.put("cell", bIsCell ? 1 : 0);
    aPayloadTree.put("action", sAction);
    aPayloadTree.put("name", sName);
    if (!sTextContent.isEmpty())
        aPayloadTree.put("text", sTextContent);
    if (oContentControl)
        aPayloadTree.add_child("contentControl", makeContentControlTree(*oContentControl));
    std::stringstream aStream;
    boost::property_tree::write_json(aStream, aPayloadTree, false);
    std::string aPayload = aStream.str();
    if (m_pViewShell)
    {
        SAL_INFO("kit.a11y", "KitDocumentFocusListener::notifySelectionChanged: "
                             "action: "
                                 << sAction << ", name: " << sName);
        m_pViewShell->viewCallback(COKitCallbackType::A11Y_SELECTION_CHANGED, OString(aPayload));
    }
}

void KitDocumentFocusListener::attachContextParagraphs()
{
    // a selection reported while attaching resets the paragraphs
    std::vector<uno::Reference<accessibility::XAccessible>> aParagraphs;
    for (const auto* pParagraphs : { &m_aParagraphsBefore, &m_aParagraphsAfter })
    {
        for (const ContextParagraph& rParagraph : *pParagraphs)
        {
            if (auto xAccessible = rParagraph.xContext.query<accessibility::XAccessible>())
                aParagraphs.push_back(std::move(xAccessible));
        }
    }
    for (const auto& xAccessible : aParagraphs)
        attachRecursive(xAccessible);
}

void KitDocumentFocusListener::collectAndAttachContextWindow(
    const uno::Reference<css::accessibility::XAccessibleText>& xAccText, bool bAfterLayout)
{
    collectContextWindow(xAccText, bAfterLayout);
    // a selection reported while attaching resets the list
    const auto aListParagraphs = m_aList.aParagraphs;
    // Writer announces no new child for a paragraph the context walk created first.
    for (const auto& xItem : aListParagraphs)
        attachRecursive(uno::Reference<accessibility::XAccessible>(xItem, uno::UNO_QUERY), xItem,
                        xItem->getAccessibleStateSet());
    attachContextParagraphs();
}

void KitDocumentFocusListener::disposing( const lang::EventObject& aEvent )
{
    // Unref the object here, but do not remove as listener since the object
    // might no longer be in a state that safely allows this.
    // m_aRefList holds the broadcaster, at another address than the source.
    if (const auto xBroadcaster = aEvent.Source.query<accessibility::XAccessibleEventBroadcaster>())
        m_aRefList.erase(xBroadcaster);

}

bool KitDocumentFocusListener::updateParagraphInfo(const uno::Reference<css::accessibility::XAccessibleText>& xAccText,
                                                   bool force, const std::string& msg)
{
    if (!xAccText.is())
        return false;
    // the shape types are in the language of this view, also on a change from another view
    SfxKitLanguageGuard aLanguageGuard(m_pViewShell);

    bool bNotify = false;
    // If caret is present inside the paragraph (pos != -1), it means that paragraph has focus in the current view.
    sal_Int32 nCaretPosition = xAccText->getCaretPosition();
    if (nCaretPosition >= 0)
    {
        OUString sText = xAccText->getText();
        m_nCaretPosition = nCaretPosition;
        m_nSelectionStart = xAccText->getSelectionStart();
        m_nSelectionEnd = xAccText->getSelectionEnd();
        m_nListPrefixLength = getListPrefixSize(xAccText);
        const sal_Int32 nHeadingLevel = getHeadingLevel(xAccText);
        const SfxParagraphArea eArea
            = m_pViewShell ? m_pViewShell->getKitParagraphArea(xAccText) : SfxParagraphArea::Body;

        // Inside a text shape when there is no selection, selection-start and selection-end are
        // set to current caret position instead of -1. Moreover, inside a text shape pressing
        // delete or backspace with an empty selection really deletes text and not only the empty
        // selection as it occurs in a text paragraph in Writer.
        // So whenever selection-start == selection-end, and we are inside a shape we need
        // to set these parameters to -1 in order to have the client to handle delete and
        // backspace properly.
        if (m_nSelectionStart == m_nSelectionEnd && m_nSelectionStart != -1)
        {
            uno::Reference<accessibility::XAccessibleContext> xContext(xAccText, uno::UNO_QUERY);
            sal_Int16 nParentRole = getParentRole(xContext);
            if (nParentRole == accessibility::AccessibleRole::SHAPE ||
                nParentRole == accessibility::AccessibleRole::TEXT_FRAME) // spreadsheet cell editing
                m_nSelectionStart = m_nSelectionEnd = -1;
        }

        // a move to an empty heading and a heading style applied to an empty paragraph are
        // otherwise alike
        const bool bAnotherParagraph = m_xFocusedText != xAccText;
        if (bAnotherParagraph)
            ++m_nParagraphId;
        // the caret's paragraph, even when it equals the previous one
        m_xFocusedText = xAccText;

        // In case only caret position or text selection are different we can rely on specific events.
        std::vector<ParagraphLink> aLinks = collectLinks(xAccText);
        std::vector<ParagraphFormat> aFormats = collectFormats(xAccText);
        std::vector<ParagraphChange> aChanges = collectChanges(xAccText);
        std::vector<ParagraphImage> aImages = collectAllImages(m_pViewShell, xAccText);
        std::vector<SfxParagraphComment> aComments
            = m_pViewShell ? m_pViewShell->getKitParagraphComments(xAccText)
                           : std::vector<SfxParagraphComment>();
        std::vector<SfxParagraphContentControl> aContentControls
            = m_pViewShell ? m_pViewShell->getKitParagraphContentControls(xAccText)
                           : std::vector<SfxParagraphContentControl>();
        std::vector<ParagraphError> aErrors = collectErrors(xAccText);
        if (bAnotherParagraph || m_sFocusedParagraph != sText || m_nHeadingLevel != nHeadingLevel
            || m_eArea != eArea || m_aFocusedLinks != aLinks || m_aFocusedImages != aImages
            || m_aFocusedComments != aComments || m_aFocusedContentControls != aContentControls
            || m_aFocusedFormats != aFormats || m_aFocusedChanges != aChanges
            || m_aFocusedErrors != aErrors)
        {
            m_sFocusedParagraph = sText;
            m_nHeadingLevel = nHeadingLevel;
            m_eArea = eArea;
            m_aFocusedLinks = std::move(aLinks);
            m_aFocusedFormats = std::move(aFormats);
            m_aFocusedChanges = std::move(aChanges);
            m_aFocusedImages = std::move(aImages);
            m_aFocusedComments = std::move(aComments);
            m_aFocusedContentControls = std::move(aContentControls);
            m_aFocusedErrors = std::move(aErrors);
            collectAndAttachContextWindow(xAccText);
            bNotify = true;
        }
    }
    else
    {
        SAL_WARN("kit.a11y",
                 "KitDocumentFocusListener::updateParagraphInfo: skipped since no caret is present");
    }

    std::string header = "KitDocumentFocusListener::updateParagraphInfo";
    if (msg.size())
        header += ": " + msg;
    aboutParagraph(header, xAccText, force);
    return bNotify;

}

void KitDocumentFocusListener::updateAndNotifyParagraph(
        const uno::Reference<css::accessibility::XAccessibleText>& xAccText,
        bool force, const std::string& msg)
{
    if (updateParagraphInfo(xAccText, force, msg))
        notifyFocusedParagraphChanged(force);
}

void KitDocumentFocusListener::resetParagraphInfo()
{
    m_sFocusedParagraph = u""_ustr;
    m_nCaretPosition = 0;
    m_nSelectionStart = -1;
    m_nSelectionEnd = -1;
    m_nListPrefixLength = 0;
    m_nHeadingLevel = 0;
    m_eArea = SfxParagraphArea::Body;
    m_aFocusedLinks.clear();
    m_aFocusedFormats.clear();
    m_aFocusedChanges.clear();
    m_aFocusedImages.clear();
    m_aFocusedComments.clear();
    m_aFocusedContentControls.clear();
    m_aFocusedErrors.clear();
    m_aParagraphsBefore.clear();
    m_aParagraphsAfter.clear();
    m_aList = ListWindow();
    m_aTable = TableWindow();
    m_xFocusedText.clear();
}

// For a presentation document when an accessible event of type SELECTION_CHANGED_XXX occurs
// the selected (or unselected) object is put in NewValue, instead for a text document
// the selected object is put in Source, except for a selected frame or shape.
// The following function helps to retrieve the selected object independently on where it has been put.
uno::Reference< accessibility::XAccessible >
KitDocumentFocusListener::getSelectedObject(const accessibility::AccessibleEventObject& aEvent) const
{
    uno::Reference< accessibility::XAccessible > xSelectedObject;
    if (isText(m_nDocumentType))
    {
        // Writer reports a selected frame on its parent, with the frame as the new value, and a
        // shape joining or leaving the selection on the document view, with the shape there
        uno::Reference<accessibility::XAccessible> xNewValue;
        aEvent.NewValue >>= xNewValue;
        if (aEvent.EventId == accessibility::AccessibleEventId::SELECTION_CHANGED
            || isShape(xNewValue))
            xSelectedObject = xNewValue;
        if (!xSelectedObject.is())
            xSelectedObject = aEvent.Source.query<accessibility::XAccessible>();
    }
    else
    {
        aEvent.NewValue >>= xSelectedObject;
    }
    return xSelectedObject;
}

void KitDocumentFocusListener::onShapeSelectionChanged(
    const uno::Reference<accessibility::XAccessible>& xSelectedObject,
    const OUString& sAction)
{
    // when a shape is selected or unselected we could need to notify that text content editing
    // is no more active, that allows on the client side to prevent default input.
    resetParagraphInfo();
    if (m_bIsEditingInSelection)
    {
        m_bIsEditingInSelection = false;
        notifyEditingInSelectionState();
    }
    // a frame being deleted has no children any more, so its floating table is not found then
    if (const uno::Reference<accessibility::XAccessible> xFrame = m_xSelectedFrame;
        sAction == "delete" && m_oSelectedFrameName && xFrame && xFrame == xSelectedObject)
        notifySelectionChanged(false, sAction, *m_oSelectedFrameName, {});
    else
        notifySelectionChanged(xSelectedObject, sAction);
    if (isText(m_nDocumentType))
    {
        uno::Reference<accessibility::XAccessibleContext> xContext;
        if (sAction == "create" && xSelectedObject.is())
            xContext = xSelectedObject->getAccessibleContext();
        // notifySelectionChanged() reports nothing without a context either
        if (xContext.is())
        {
            m_oSelectedFrameName = getSelectionName(xContext);
            m_xSelectedFrame = xSelectedObject;
        }
        else
        {
            m_oSelectedFrameName.reset();
            m_xSelectedFrame.clear();
        }
    }
}

void KitDocumentFocusListener::onFocusedParagraphInWriterTable(
    const uno::Reference<accessibility::XAccessibleTable>& xTable,
    sal_Int64 nChildIndex,
    const uno::Reference<accessibility::XAccessibleText>& xAccText
)
{
    std::vector<TableSizeType> aInList;
    sal_Int32 nOutCount = 0;

    if (m_xLastTable.is())
    {
        if (firstTablePiece(xTable) != m_xLastTable)
        {
            // do we get in one or more nested tables ?
            // check if xTable is a descendant of m_xLastTable
            XAccessibleTableList newTableAncestorList;
            bool isLastAncestorOfNew = getAncestorList(newTableAncestorList, xTable, m_xLastTable);
            bool isNewAncestorOfLast = false;
            if (!isLastAncestorOfNew)
            {
                // do we get out of one or more nested tables ?
                // check if m_xLastTable is a descendant of xTable
                XAccessibleTableList lastTableAncestorList;
                isNewAncestorOfLast
                    = getAncestorList(lastTableAncestorList, m_xLastTable, firstTablePiece(xTable));
                // we have to notify "out of table" for all  m_xLastTable ancestors up to xTable
                // or the first not-a-table ancestor
                nOutCount = lastTableAncestorList.size();
            }
            if (isLastAncestorOfNew || !isNewAncestorOfLast)
            {
                // we have to notify row/col count for all xTable ancestors starting from the ancestor
                // which is a child of m_xLastTable (isLastAncestorOfNew) or the first not-a-table ancestor
                for (const auto& ancestor: newTableAncestorList)
                {
                    TableSizeType aTableSize{ wholeTableRowCount(ancestor),
                                              ancestor->getAccessibleColumnCount() };
                    aInList.push_back(aTableSize);
                }
            }
        }
    }
    else
    {
        // cursor was not inside any table and gets inside one or more tables
        // we have to notify row/col count for all xTable ancestors starting from first not-a-table ancestor
        XAccessibleTableList newTableAncestorList;
        getAncestorList(newTableAncestorList, xTable);
        for (const auto& ancestor: newTableAncestorList)
        {
            TableSizeType aTableSize{ wholeTableRowCount(ancestor),
                                      ancestor->getAccessibleColumnCount() };
            aInList.push_back(aTableSize);
        }
    }

    // we have to notify current row/col of xTable and related row/col span
    sal_Int32 nRow = xTable->getAccessibleRow(nChildIndex);
    sal_Int32 nCol = xTable->getAccessibleColumn(nChildIndex);
    sal_Int32 nRowSpan = xTable->getAccessibleRowExtentAt(nRow, nCol);
    sal_Int32 nColSpan = xTable->getAccessibleColumnExtentAt(nRow, nCol);
    nRow = wholeTableRow(xTable, nRow);

    m_xLastTable = firstTablePiece(xTable);
    if (!updateParagraphInfo(xAccText, false, "STATE_CHANGED: FOCUSED"))
        collectAndAttachContextWindow(xAccText);
    // a piece fetched from its parent comes with no CHILD event, so nothing attached to it yet
    for (const auto& xPiece : m_aTable.aPieces)
        if (uno::Reference<accessibility::XAccessible> xPieceAccessible{ xPiece, uno::UNO_QUERY })
            attachRecursive(xPieceAccessible);
    notifyFocusedCellChanged(nOutCount, aInList, nRow, nCol, nRowSpan, nColSpan);
}

void KitDocumentFocusListener::notifyEvent(const accessibility::AccessibleEventObject& aEvent)
{
    using namespace accessibility;
    aboutView("KitDocumentFocusListener::notifyEvent", this, m_pViewShell);

    try
    {
        aboutEvent("KitDocumentFocusListener::notifyEvent", aEvent);

        switch (aEvent.EventId)
        {
            case AccessibleEventId::STATE_CHANGED:
            {
                // logging
                sal_Int64 nState = accessibility::AccessibleStateType::INVALID;
                aEvent.NewValue >>= nState;
                sal_Int64 nOldState = accessibility::AccessibleStateType::INVALID;
                aEvent.OldValue >>= nOldState;
                SAL_INFO("kit.a11y", "KitDocumentFocusListener::notifyEvent: STATE_CHANGED: "
                                        " New State: " << stateSetToString(nState)
                                     << ", Old State: " << stateSetToString(nOldState));

                // check validity
                uno::Reference< XAccessible > xAccessibleObject = getAccessible(aEvent);
                if (!xAccessibleObject.is())
                    return;
                uno::Reference<XAccessibleContext> xContext(aEvent.Source, uno::UNO_QUERY);
                if (!xContext)
                    return;

                sal_Int16 nRole = xContext->getAccessibleRole();

                if (isParagraphRole(nRole))
                {
                    uno::Reference<XAccessibleText> xAccText(xAccessibleObject, uno::UNO_QUERY);
                    if (!xAccText.is())
                        return;

                    switch (nState)
                    {
                        case AccessibleStateType::ACTIVE:
                        {
                            if (!m_bIsEditingInSelection
                                && hasToBeActiveForEditing(getParentRole(xContext),
                                                           m_nDocumentType))
                            {
                                m_bIsEditingInSelection = true;
                            }
                            break;
                        }
                        case AccessibleStateType::FOCUSED:
                        {
                            if (m_bIsEditingInSelection && m_xSelectedObject.is())
                            {
                                updateParagraphInfo(xAccText, true, "STATE_CHANGED: FOCUSED");
                                notifyEditingInSelectionState(getAccessibleSiblingCount(xContext) == 0);
                                notifyFocusedParagraphChanged(true);
                                // we clear selected object so when editing is over but shape is
                                // still selected, the selection event is notified the same to the client
                                m_xSelectedObject.clear();
                                return;
                            }
                            if (isText(m_nDocumentType))
                            {
                                if (m_oSelectedFrameName)
                                {
                                    // the caret is back in the text; the frame may be gone
                                    notifySelectionChanged(false, u"remove"_ustr,
                                                           *std::exchange(m_oSelectedFrameName, {}),
                                                           {});
                                    m_xSelectedFrame.clear();
                                    m_xSelectedObject.clear();
                                }
                                // check if we are inside a table: in case notify table and current cell info
                                bool isInsideTable = false;
                                uno::Reference<XAccessibleTable> xTable;
                                sal_Int64 nChildIndex = 0;
                                lookForParentTable(xContext, xTable, nChildIndex);
                                if (xTable.is())
                                {
                                    onFocusedParagraphInWriterTable(xTable, nChildIndex, xAccText);
                                    isInsideTable = true;
                                }
                                // paragraph is not inside any table
                                if (!isInsideTable)
                                {
                                    if (m_xLastTable.is())
                                    {
                                        // we get out one or more tables
                                        // we have to notify "out of table" for all m_xLastTable ancestors
                                        // up to the first not-a-table ancestor
                                        XAccessibleTableList lastTableAncestorList;
                                        getAncestorList(lastTableAncestorList, m_xLastTable);
                                        sal_Int32 nOutCount = lastTableAncestorList.size();
                                        // no more inside a table
                                        m_xLastTable.clear();
                                        // notify
                                        std::vector<TableSizeType> aInList;
                                        if (!updateParagraphInfo(xAccText, false,
                                                                 "STATE_CHANGED: FOCUSED"))
                                            collectAndAttachContextWindow(xAccText);
                                        notifyFocusedCellChanged(nOutCount, aInList, -1, -1, 1, 1);
                                    }
                                    else
                                    {
                                        updateAndNotifyParagraph(xAccText, false, "STATE_CHANGED: FOCUSED");
                                    }
                                }
                            }
                            else if (isSpreadsheet(m_nDocumentType))
                            {
                                if (m_bIsEditingCell)
                                {
                                    if (!hasState(aEvent, AccessibleStateType::ACTIVE))
                                    {
                                        SAL_WARN("kit.a11y",
                                                 "KitDocumentFocusListener::notifyEvent: FOCUSED: "
                                                 "cell not ACTIVE for editing yet");
                                        return;
                                    }
                                    else if (m_xSelectedObject.is())
                                    {
                                        updateParagraphInfo(xAccText, true, "STATE_CHANGED: ACTIVE");
                                        notifyEditingInSelectionState(getAccessibleSiblingCount(xContext) == 0);
                                        notifyFocusedParagraphChanged(true);
                                        m_xSelectedObject.clear();
                                        return;
                                    }

                                    updateAndNotifyParagraph(xAccText, false, "STATE_CHANGED: FOCUSED");
                                }
                            }
                            else if (isPresentation(m_nDocumentType))
                            {
                                // the cell that the edit moves to is reported even when its text
                                // equals the text of the last one
                                if (m_bIsEditingInSelection && m_xFocusedText != xAccText
                                    && getParentRole(xContext) == AccessibleRole::TABLE_CELL)
                                {
                                    updateParagraphInfo(xAccText, true, "STATE_CHANGED: FOCUSED");
                                    notifyFocusedParagraphChanged(true);
                                }
                                else
                                    updateAndNotifyParagraph(xAccText, false,
                                                             "STATE_CHANGED: FOCUSED");
                            }
                            aboutTextFormatting("KitDocumentFocusListener::notifyEvent: STATE_CHANGED: FOCUSED", xAccText);

                            break;
                        }
                        default:
                            break;
                    }
                }
                break;
            }
            case AccessibleEventId::CARET_CHANGED:
            {
                sal_Int32 nNewPos = -1;
                aEvent.NewValue >>= nNewPos;
                sal_Int32 nOldPos = -1;
                aEvent.OldValue >>= nOldPos;

                if (nNewPos >= 0)
                {
                    SAL_INFO("kit.a11y", "KitDocumentFocusListener::notifyEvent: CARET_CHANGED: "
                                         "new pos: " << nNewPos << ", nOldPos: " << nOldPos);

                    uno::Reference<XAccessibleText> xAccText(getAccessible(aEvent), uno::UNO_QUERY);
                    if (xAccText.is())
                    {
                        m_nCaretPosition = nNewPos;
                        // Let's say we are in the following case: 'Hello wor|ld',
                        // where '|' is the cursor position for the current view.
                        // Suppose that in another view it's typed <enter> soon before 'world'.
                        // Now the new paragraph content and caret position is: 'wor|ld'.
                        // Anyway no new paragraph focused event is emitted for current view.
                        // Only a new caret position event is emitted.
                        // So we could need to notify a new focused paragraph changed message.
                        if (!isFocused(aEvent))
                        {
                            if (updateParagraphInfo(xAccText, false, "CARET_CHANGED"))
                                notifyFocusedParagraphChanged(true);
                        }
                        else
                        {
                            notifyCaretChanged();
                        }
                        aboutParagraph("KitDocumentFocusListener::notifyEvent: CARET_CHANGED", xAccText);
                    }
                }
                break;
            }
            case AccessibleEventId::TEXT_CHANGED:
            {
                TextSegment aDeletedText;
                TextSegment aInsertedText;

                if (aEvent.OldValue >>= aDeletedText)
                {
                    SAL_INFO("kit.a11y", "KitDocumentFocusListener::notifyEvent: TEXT_CHANGED: "
                                             "deleted text: >" << aDeletedText.SegmentText << "<");
                }
                if (aEvent.NewValue >>= aInsertedText)
                {
                    SAL_INFO("kit.a11y", "KitDocumentFocusListener::notifyEvent: TEXT_CHANGED: "
                                             "inserted text: >" << aInsertedText.SegmentText << "<");
                }
                uno::Reference<XAccessibleText> xAccText(getAccessible(aEvent), uno::UNO_QUERY);

                // When the change has been performed in another view we need to force
                // paragraph content updating on the client, even if current editing involves composing.
                // We make a guess that if the paragraph accessibility node is not focused,
                // it means that the text change has been performed in another view.
                updateAndNotifyParagraph(xAccText, !isFocused(aEvent), "TEXT_CHANGED");

                break;
            }
            case AccessibleEventId::NAME_CHANGED:
            {
                // e.g. a title set in the Alt Text dialog; the deselection uses the new name
                if (uno::Reference<XAccessible> xFrame = m_xSelectedFrame;
                    xFrame && aEvent.Source == xFrame)
                    m_oSelectedFrameName = getSelectionName(xFrame->getAccessibleContext());
                break;
            }
            case AccessibleEventId::ROLE_CHANGED:
            {
                // Writer raises this when a paragraph style makes a heading or a block quote, or
                // undoes one.
                uno::Reference<XAccessibleText> xAccText(getAccessible(aEvent), uno::UNO_QUERY);
                updateAndNotifyParagraph(xAccText, false, "ROLE_CHANGED");

                break;
            }
            case AccessibleEventId::TEXT_ATTRIBUTE_CHANGED:
            {
                // Writer raises this when a heading moves to another level, and when the spell
                // or grammar checker marks a word.
                uno::Reference<XAccessibleText> xAccText(getAccessible(aEvent), uno::UNO_QUERY);
                updateAndNotifyParagraph(xAccText, false, "TEXT_ATTRIBUTE_CHANGED");

                break;
            }
            case AccessibleEventId::VISIBLE_DATA_CHANGED:
            {
                // e.g. a link's URL, which leaves the text as is
                const auto xAccText = getAccessible(aEvent).query<XAccessibleText>();
                if (xAccText.is() && xAccText == m_xFocusedText)
                    updateAndNotifyParagraph(xAccText, false, "VISIBLE_DATA_CHANGED");
                break;
            }
            case AccessibleEventId::TEXT_SELECTION_CHANGED:
            {
                if (!isFocused(aEvent))
                {
                    SAL_WARN("kit.a11y",
                             "KitDocumentFocusListener::notifyEvent: TEXT_SELECTION_CHANGED: "
                             "skip non focused paragraph");
                    return;
                }

                uno::Reference<XAccessibleText> xAccText(getAccessible(aEvent), uno::UNO_QUERY);
                if (xAccText.is())
                {
                    // We send a message to client also when start/end are -1, in this way the client knows
                    // if a text selection object exists or not. That's needed because of the odd behavior
                    // occurring when <backspace>/<delete> are hit and a text selection is empty,
                    // but it still exists.
                    // Such keys delete the empty selection instead of the previous/next char.
                    updateParagraphInfo(xAccText, false, "TEXT_SELECTION_CHANGED");

                    m_sSelectedText = xAccText->getSelectedText();
                    SAL_INFO("kit.a11y",
                             "KitDocumentFocusListener::notifyEvent: TEXT_SELECTION_CHANGED: selected text: >"
                              << m_sSelectedText << "<");

                    // Calc: when editing a formula send the update content
                    if (m_bIsEditingCell)
                    {
                        OUString sText = xAccText->getText();
                        if (!m_sSelectedCellAddress.isEmpty() &&
                            !m_sSelectedText.isEmpty() && sText.startsWith("="))
                        {
                            notifyFocusedParagraphChanged();
                        }
                    }
                    notifyTextSelectionChanged();
                }
                break;
            }
            case AccessibleEventId::SELECTION_CHANGED:
            case AccessibleEventId::SELECTION_CHANGED_ADD:
            case AccessibleEventId::SELECTION_CHANGED_REMOVE:
            {
                uno::Reference< XAccessible > xSelectedObject = getSelectedObject(aEvent);
                if (!xSelectedObject.is())
                    return;
                // a Writer shape only, whose selection has no SELECTION_CHANGED
                if (aEvent.EventId == AccessibleEventId::SELECTION_CHANGED_ADD
                    && !(isText(m_nDocumentType) && isShape(xSelectedObject)))
                    return;
                uno::Reference< XAccessibleContext > xContext = xSelectedObject->getAccessibleContext();
                if (!xContext.is())
                    return;
                // a Writer paragraph holding the selection, not the object selected
                if (isText(m_nDocumentType) && isParagraphRole(xContext->getAccessibleRole()))
                    return;

                if (aEvent.EventId == AccessibleEventId::SELECTION_CHANGED_REMOVE)
                    m_xSelectedObject.clear();
                else if (m_xSelectedObject.is() && m_xSelectedObject == xSelectedObject)
                        return; // selecting the same object; note: on editing selected object is cleared
                else
                    m_xSelectedObject = xSelectedObject;
                SAL_INFO("kit.a11y", "KitDocumentFocusListener::notifyEvent: SELECTION_CHANGED: "
                                         "m_xSelectedObject.is(): " << m_xSelectedObject.is());

                OUString sAction = selectionEventTypeToString(aEvent.EventId);
                sal_Int16 nRole = xContext->getAccessibleRole();
                switch(nRole)
                {
                    case AccessibleRole::GRAPHIC:
                    case AccessibleRole::EMBEDDED_OBJECT:
                    case AccessibleRole::SHAPE:
                    case AccessibleRole::TEXT_FRAME:
                    {
                        onShapeSelectionChanged(xSelectedObject, sAction);
                        break;
                    }
                    case AccessibleRole::TABLE:
                    {
                        if (isPresentation(m_nDocumentType))
                            onShapeSelectionChanged(xSelectedObject, sAction);
                        break;
                    }
                    case AccessibleRole::TABLE_CELL:
                    {
                        notifySelectionChanged(xSelectedObject, sAction);

                        if (aEvent.EventId == AccessibleEventId::SELECTION_CHANGED)
                        {
                            m_sSelectedCellAddress = xContext->getAccessibleName();
                            if (m_bIsEditingCell && !m_sSelectedCellAddress.isEmpty())
                            {
                                // Check cell address: "$Sheet1.A10".
                                // On cell editing SELECTION_CHANGED is not emitted when selection is expanded.
                                // So selection can't be a cell range.
                                sal_Int32 nDotIndex = m_sSelectedText.indexOf('.');
                                OUString sCellAddress = m_sSelectedText.copy(nDotIndex + 1);
                                SAL_INFO("kit.a11y", "KitDocumentFocusListener::notifyEvent: SELECTION_CHANGED: "
                                                         "cell address: >" << sCellAddress << "<");
                                if (m_sSelectedCellAddress == sCellAddress)
                                {
                                    notifyFocusedParagraphChanged();
                                    notifyTextSelectionChanged();
                                }
                            }
                        }
                        break;
                    }
                    default:
                        break;
                }
                break;
            }
            case AccessibleEventId::CHILD:
            {
                uno::Reference< accessibility::XAccessible > xChild;
                if( (aEvent.OldValue >>= xChild) && xChild.is() )
                {
                    // a selected shape under the document view is not attached, so detaching it
                    // reports nothing
                    if (xChild == m_xSelectedObject && !isAttached(xChild))
                    {
                        m_xSelectedObject.clear();
                        onShapeSelectionChanged(xChild, u"delete"_ustr);
                    }
                    detachRecursive(xChild);
                }

                if( (aEvent.NewValue >>= xChild) && xChild.is() )
                    attachRecursive(xChild);

                break;
            }
            case AccessibleEventId::INVALIDATE_ALL_CHILDREN:
            {
                // New children, such as the cells of an inserted row, come with no CHILD event of
                // their own, so attach to them here.
                const uno::Reference<XAccessibleContext> xContext(aEvent.Source, uno::UNO_QUERY);
                if (xContext.is() && !isDocument(xContext->getAccessibleRole())
                    && !(xContext->getAccessibleStateSet()
                         & AccessibleStateType::MANAGES_DESCENDANTS))
                    attachChildren(xContext);
                break;
            }
            default:
                break;
        }
    }
    catch( const lang::IndexOutOfBoundsException& )
    {
        KIT_WARN("kit.a11y",
                 "KitDocumentFocusListener::notifyEvent:Focused object has invalid index in parent");
    }
}

uno::Reference< accessibility::XAccessible > KitDocumentFocusListener::getAccessible(const lang::EventObject& aEvent )
{
    uno::Reference< accessibility::XAccessible > xAccessible(aEvent.Source, uno::UNO_QUERY);

    if( xAccessible.is() )
        return xAccessible;

    SAL_WARN("kit.a11y",
             "KitDocumentFocusListener::getAccessible: Event source doesn't implement XAccessible.");

    uno::Reference< accessibility::XAccessibleContext > xContext(aEvent.Source, uno::UNO_QUERY);

    if( xContext.is() )
    {
        uno::Reference< accessibility::XAccessible > xParent( xContext->getAccessibleParent() );
        if( xParent.is() )
        {
            uno::Reference< accessibility::XAccessibleContext > xParentContext( xParent->getAccessibleContext() );
            if( xParentContext.is() )
            {
                return xParentContext->getAccessibleChild( xContext->getAccessibleIndexInParent() );
            }
        }
    }

    KIT_WARN("kit.a11y",
             "KitDocumentFocusListener::getAccessible: Can't get any accessible object from event source.");

    return uno::Reference< accessibility::XAccessible >();
}

void KitDocumentFocusListener::attachRecursive(
    const uno::Reference< accessibility::XAccessible >& xAccessible
)
{
    KIT_INFO("kit.a11y", "KitDocumentFocusListener::attachRecursive(1): xAccessible: " << xAccessible.get());

    uno::Reference< accessibility::XAccessibleContext > xContext =
        xAccessible->getAccessibleContext();

    if( xContext.is() )
        attachRecursive(xAccessible, xContext);
}

void KitDocumentFocusListener::attachRecursive(
    const uno::Reference< accessibility::XAccessible >& xAccessible,
    const uno::Reference< accessibility::XAccessibleContext >& xContext
)
{
    try
    {
        KIT_INFO("kit.a11y", "KitDocumentFocusListener::attachRecursive(2): xAccessible: "
                                 << xAccessible.get() << ", role: " << xContext->getAccessibleRole()
                                 << ", name: " << xContext->getAccessibleName()
                                 << ", parent: " << xContext->getAccessibleParent().get()
                                 << ", child count: " << xContext->getAccessibleChildCount());

        sal_Int64 nStateSet = xContext->getAccessibleStateSet();

        // a shape in a Writer paragraph may be named "Cell..." too
        if (!m_bIsEditingCell && !isText(m_nDocumentType))
        {
            ::rtl::OUString sName = xContext->getAccessibleName();
            m_bIsEditingCell = sName.startsWith("Cell");
        }

        attachRecursive(xAccessible, xContext, nStateSet);
    }
    catch (const cpo::uno::Exception& e)
    {
        KIT_WARN("kit.a11y", "KitDocumentFocusListener::attachRecursive(2): raised exception: " << e.Message);
    }
}

void KitDocumentFocusListener::attachRecursive(
    const uno::Reference< accessibility::XAccessible >& xAccessible,
    const uno::Reference< accessibility::XAccessibleContext >& xContext,
    const sal_Int64 nStateSet
)
{
    aboutView("KitDocumentFocusListener::attachRecursive (3)", this, m_pViewShell);
    SAL_INFO("kit.a11y", "KitDocumentFocusListener::attachRecursive(3) #1: this: " << this
            << ", xAccessible: " << xAccessible.get()
            << ", role: " << xContext->getAccessibleRole()
            << ", name: " << xContext->getAccessibleName()
            << ", index in parent: " << xContext->getAccessibleIndexInParent()
            << ", state: " << stateSetToString(nStateSet)
            << ", parent: " << xContext->getAccessibleParent().get()
            << ", child count: " << xContext->getAccessibleChildCount());

    uno::Reference< accessibility::XAccessibleEventBroadcaster > xBroadcaster(xContext, uno::UNO_QUERY);

    if (!xBroadcaster.is())
        return;
    SAL_INFO("kit.a11y", "KitDocumentFocusListener::attachRecursive(3) #2: xBroadcaster.is()");
    // If not already done, add the broadcaster to the list and attach as listener.
    const uno::Reference< cpo::uno::XInterface >& xInterface = xBroadcaster;
    if( m_aRefList.insert(xInterface).second )
    {
        SAL_INFO("kit.a11y", "KitDocumentFocusListener::attachRecursive(3) #3: m_aRefList.insert(xInterface).second");
        xBroadcaster->addAccessibleEventListener(static_cast< accessibility::XAccessibleEventListener *>(this));

        if (isDocument(xContext->getAccessibleRole()))
        {
            m_nDocumentType = xContext->getAccessibleRole();
        }

        if (!(nStateSet & accessibility::AccessibleStateType::MANAGES_DESCENDANTS))
        {
            if ((nStateSet & accessibility::AccessibleStateType::SELECTED) &&
                selectionHasToBeNotified(xContext, m_nDocumentType))
            {
                uno::Reference< accessibility::XAccessible > xAccObj(xContext, uno::UNO_QUERY);
                onShapeSelectionChanged(xAccObj, u"create"_ustr);
            }

            attachChildren(xContext);
        }
        else
        {
            // Usually, when the document is loaded, a CARET_CHANGED accessibility event is automatically emitted
            // for the first paragraph. That allows to notify the paragraph content to the client, even if no input
            // event occurred yet. However, when switching to a11y enabled in the client and in Cypress tests
            // no accessibility event is automatically emitted until some input event occurs.
            // So we use the following workaround to notify the content of the focused paragraph,
            // without waiting for an input event.
            // Here we update the paragraph info related to the focused paragraph,
            // later when afterCallbackRegistered is executed we notify the paragraph content.
            sal_Int64 nChildCount = xContext->getAccessibleChildCount();
            if (nChildCount > 0 && nChildCount < 10)
            {
                for (sal_Int64 n = 0; n < nChildCount; ++n)
                {
                    uno::Reference< accessibility::XAccessible > xChild(xContext->getAccessibleChild(n));
                    if (xChild.is())
                    {
                        uno::Reference<css::accessibility::XAccessibleText> xAccText(xChild, uno::UNO_QUERY);
                        if (xAccText.is())
                        {
                            sal_Int32 nPos = xAccText->getCaretPosition();
                            if (nPos >= 0)
                            {
                                attachRecursive(xChild);
                                updateParagraphInfo(xAccText, false, "KitDocumentFocusListener::attachRecursive(3)");
                                break;
                            }
                        }
                    }
                }
            }
        }
    }
}

// The text edit can go into any cell of a table on a slide, and only the paragraph of that cell
// reports it, so every cell is attached.
sal_Int64 KitDocumentFocusListener::getAttachableChildCount(
    const uno::Reference<accessibility::XAccessibleContext>& xContext) const
{
    const sal_Int64 nCount = xContext->getAccessibleChildCount();
    if (xContext->getAccessibleRole() == accessibility::AccessibleRole::TABLE
        && isPresentation(m_nDocumentType))
        return nCount;
    return std::min(nCount, MAX_ATTACHABLE_CHILDREN);
}

void KitDocumentFocusListener::attachChildren(
    const uno::Reference<accessibility::XAccessibleContext>& xContext)
{
    const sal_Int64 nmax = getAttachableChildCount(xContext);

    for( sal_Int64 n = 0; n < nmax; n++ )
    {
        uno::Reference< accessibility::XAccessible > xChild( xContext->getAccessibleChild( n ) );

        if( xChild.is() )
            attachRecursive(xChild);
    }
}

bool KitDocumentFocusListener::isAttached(
    const uno::Reference<accessibility::XAccessible>& xAccessible) const
{
    const uno::Reference<accessibility::XAccessibleContext> xContext
        = xAccessible->getAccessibleContext();
    return xContext.is()
           && m_aRefList.contains(xContext.query<accessibility::XAccessibleEventBroadcaster>());
}

void KitDocumentFocusListener::detachRecursive(
    const uno::Reference<accessibility::XAccessible>& xAccessible)
{
    uno::Reference< accessibility::XAccessibleContext > xContext =
        xAccessible->getAccessibleContext();

    if( xContext.is() )
        detachRecursive(xContext);
}

void KitDocumentFocusListener::detachRecursive(
    const uno::Reference<accessibility::XAccessibleContext>& xContext)
{
    aboutView("KitDocumentFocusListener::detachRecursive (2)", this, m_pViewShell);
    sal_Int64 nStateSet = xContext->getAccessibleStateSet();

    SAL_INFO("kit.a11y", "KitDocumentFocusListener::detachRecursive(2): this: " << this
            << ", name: " << xContext->getAccessibleName()
            << ", parent: " << xContext->getAccessibleParent().get()
            << ", child count: " << xContext->getAccessibleChildCount());

    if (m_bIsEditingCell)
    {
        ::rtl::OUString sName = xContext->getAccessibleName();
        m_bIsEditingCell = !sName.startsWith("Cell");
        if (!m_bIsEditingCell)
        {
            m_sFocusedParagraph = u""_ustr;
            m_nCaretPosition = 0;
            notifyFocusedParagraphChanged();
        }
    }

    detachRecursive(xContext, nStateSet);
}

void KitDocumentFocusListener::detachRecursive(
    const uno::Reference<accessibility::XAccessibleContext>& xContext, const sal_Int64 nStateSet)
{
    uno::Reference< accessibility::XAccessibleEventBroadcaster > xBroadcaster(xContext, uno::UNO_QUERY);

    if (xBroadcaster.is() && 0 < m_aRefList.erase(xBroadcaster))
    {
        xBroadcaster->removeAccessibleEventListener(static_cast< accessibility::XAccessibleEventListener *>(this));

        if ((nStateSet & accessibility::AccessibleStateType::SELECTED) &&
            selectionHasToBeNotified(xContext, m_nDocumentType))
        {
            uno::Reference< accessibility::XAccessible > xAccObj(xContext, uno::UNO_QUERY);
            onShapeSelectionChanged(xAccObj, u"delete"_ustr);
        }

        if (!(nStateSet & accessibility::AccessibleStateType::MANAGES_DESCENDANTS))
        {
            const sal_Int64 nmax = getAttachableChildCount(xContext);
            for (sal_Int64 n = 0; n < nmax; n++)
            {
                uno::Reference< accessibility::XAccessible > xChild(xContext->getAccessibleChild(n));

                if (xChild.is())
                    detachRecursive(xChild);
            }
        }
    }
}

void KitDocumentFocusListener::detachAll()
{
    for (const auto& xInterface : std::exchange(m_aRefList, {}))
    {
        if (const auto xBroadcaster
            = xInterface.query<accessibility::XAccessibleEventBroadcaster>())
            xBroadcaster->removeAccessibleEventListener(this);
    }
    // nothing reports their end while detached
    m_bIsEditingInSelection = false;
    m_bIsEditingCell = false;
    m_oSelectedFrameName.reset();
    m_xSelectedFrame.clear();
}

sal_uInt32 SfxViewShell_Impl::m_nLastViewShellId = 0;

SfxViewShell_Impl::SfxViewShell_Impl(SfxViewShellFlags const nFlags, ViewShellDocId nDocId)
:   m_bHasPrintOptions(nFlags & SfxViewShellFlags::HAS_PRINTOPTIONS)
,   m_nFamily(0xFFFF)   // undefined, default set by TemplateDialog
,   m_pCOKitViewCallback(nullptr)
,   m_bTiledSearching(false)
,   m_aKitLayoutFinishedIdle("sfx2 SfxViewShell_Impl m_aKitLayoutFinishedIdle")
,   m_nViewShellId(SfxViewShell_Impl::m_nLastViewShellId++)
,   m_nDocId(nDocId)
{
}

SfxViewShell_Impl::~SfxViewShell_Impl()
{
}

std::vector< SfxInPlaceClient* >& SfxViewShell_Impl::GetIPClients_Impl()
{
    return maIPClients;
}

SFX_IMPL_SUPERCLASS_INTERFACE(SfxViewShell,SfxShell)

void SfxViewShell::InitInterface_Impl()
{
}


/** search for a filter name dependent on type and module
 */
static OUString impl_retrieveFilterNameFromTypeAndModule(
    const cpo::uno::Reference< css::container::XContainerQuery >& rContainerQuery,
    const OUString& rType,
    const OUString& rModuleIdentifier,
    const sal_Int32 nFlags )
{
    // Retrieve filter from type
    cpo::uno::Sequence< css::beans::NamedValue > aQuery {
        { u"Type"_ustr, cpo::uno::Any( rType ) },
        { u"DocumentService"_ustr, cpo::uno::Any( rModuleIdentifier ) }
    };

    cpo::uno::Reference< css::container::XEnumeration > xEnumeration =
        rContainerQuery->createSubSetEnumerationByProperties( aQuery );

    OUString aFoundFilterName;
    while ( xEnumeration->hasMoreElements() )
    {
        ::comphelper::SequenceAsHashMap aFilterPropsHM( xEnumeration->nextElement() );
        sal_Int32 nFilterFlags = aFilterPropsHM.getUnpackedValueOrDefault(
            u"Flags"_ustr,
            sal_Int32( 0 ) );

        if ( nFilterFlags & nFlags )
        {
            aFoundFilterName = aFilterPropsHM.getUnpackedValueOrDefault(u"Name"_ustr, OUString());
            break;
        }
    }

    return aFoundFilterName;
}

namespace {

/** search for an internal typename, which map to the current app module
    and map also to a "family" of file formats as e.g. PDF/MS Doc/OOo Doc.
 */
enum ETypeFamily
{
    E_MS_DOC,
    E_OOO_DOC
};

}

static OUString impl_searchFormatTypeForApp(const cpo::uno::Reference< css::frame::XFrame >& xFrame     ,
                                                  ETypeFamily                                eTypeFamily)
{
    try
    {
        const cpo::uno::Reference< cpo::uno::XComponentContext >&  xContext      (::comphelper::getProcessComponentContext());
        cpo::uno::Reference< css::frame::XModuleManager2 >  xModuleManager(css::frame::ModuleManager::create(xContext));

        OUString sModule = xModuleManager->identify(xFrame);
        OUString sType   ;

        switch(eTypeFamily)
        {
            case E_MS_DOC:
            {
                if ( sModule == "com.sun.star.text.TextDocument" )
                    sType = u"writer_MS_Word_2007"_ustr;
                else
                if ( sModule == "com.sun.star.sheet.SpreadsheetDocument" )
                    sType = u"MS Excel 2007 XML"_ustr;
                else
                if ( sModule == "com.sun.star.presentation.PresentationDocument" )
                    sType = u"MS PowerPoint 2007 XML"_ustr;
            }
            break;

            case E_OOO_DOC:
            {
                if ( sModule == "com.sun.star.text.TextDocument" )
                    sType = u"writer8"_ustr;
                else
                if ( sModule == "com.sun.star.sheet.SpreadsheetDocument" )
                    sType = u"calc8"_ustr;
                else
                if ( sModule == "com.sun.star.drawing.DrawingDocument" )
                    sType = u"draw8"_ustr;
                else
                if ( sModule == "com.sun.star.presentation.PresentationDocument" )
                    sType = u"impress8"_ustr;
            }
            break;
        }

        return sType;
    }
    catch (const cpo::uno::RuntimeException&)
    {
        throw;
    }
    catch (const cpo::uno::Exception&)
    {
    }

    return OUString();
}

void SfxViewShell::NewIPClient_Impl( SfxInPlaceClient *pIPClient )
{
    pImpl->GetIPClients_Impl().push_back(pIPClient);
}

void SfxViewShell::IPClientGone_Impl( SfxInPlaceClient const *pIPClient )
{
    std::vector< SfxInPlaceClient* >& pClients = pImpl->GetIPClients_Impl();

    auto it = std::find(pClients.begin(), pClients.end(), pIPClient);
    if (it != pClients.end())
        pClients.erase( it );
}


void SfxViewShell::ExecMisc_Impl( SfxRequest &rReq )
{
    const sal_uInt16 nId = rReq.GetSlot();
    switch( nId )
    {
        case SID_STYLE_FAMILY :
        {
            const SfxUInt16Item* pItem = rReq.GetArg<SfxUInt16Item>(nId);
            if (pItem)
            {
                pImpl->m_nFamily = pItem->GetValue();
            }
            break;
        }
        case SID_ACTIVATE_STYLE_APPLY:
        {
            uno::Reference< frame::XFrame > xFrame =
                GetViewFrame().GetFrame().GetFrameInterface();

            Reference< beans::XPropertySet > xPropSet( xFrame, UNO_QUERY );
            Reference< frame::XLayoutManager > xLayoutManager;
            if ( xPropSet.is() )
            {
                try
                {
                    Any aValue = xPropSet->getPropertyValue(u"LayoutManager"_ustr);
                    aValue >>= xLayoutManager;
                    if ( xLayoutManager.is() )
                    {
                        uno::Reference< ui::XUIElement > xElement = xLayoutManager->getElement( u"private:resource/toolbar/textobjectbar"_ustr );
                        if(!xElement.is())
                        {
                            xElement = xLayoutManager->getElement( u"private:resource/toolbar/frameobjectbar"_ustr );
                        }
                        if(!xElement.is())
                        {
                            xElement = xLayoutManager->getElement( u"private:resource/toolbar/oleobjectbar"_ustr );
                        }
                        if(xElement.is())
                        {
                            uno::Reference< awt::XWindow > xWin( xElement->getRealInterface(), uno::UNO_QUERY_THROW );
                            VclPtr<vcl::Window> pWin = VCLUnoHelper::GetWindow( xWin );
                            ToolBox* pTextToolbox = dynamic_cast< ToolBox* >( pWin.get() );
                            if( pTextToolbox )
                            {
                                ToolBox::ImplToolItems::size_type nItemCount = pTextToolbox->GetItemCount();
                                for( ToolBox::ImplToolItems::size_type nItem = 0; nItem < nItemCount; ++nItem )
                                {
                                    ToolBoxItemId nItemId = pTextToolbox->GetItemId( nItem );
                                    const OUString aCommand = pTextToolbox->GetItemCommand( nItemId );
                                    if (aCommand == ".uno:StyleApply")
                                    {
                                        vcl::Window* pItemWin = pTextToolbox->GetItemWindow( nItemId );
                                        if( pItemWin )
                                            pItemWin->GrabFocus();
                                        break;
                                    }
                                }
                            }
                        }
                    }
                }
                catch (const cpo::uno::Exception&)
                {
                }
            }
            rReq.Done();
        }
        break;

        case SID_MAIL_SENDDOCASMS:
        case SID_MAIL_SENDDOCASOOO:
        case SID_MAIL_SENDDOCASPDF:
        case SID_MAIL_SENDDOC:
        case SID_MAIL_SENDDOCASFORMAT:
        {
            SfxObjectShell* pDoc = GetObjectShell();
            if (!pDoc)
                break;
            pDoc->QueryHiddenInformation(HiddenWarningFact::WhenSaving);
            SfxMailModel  aModel;
            OUString aDocType;

            const SfxStringItem* pMailRecipient = rReq.GetArg<SfxStringItem>(SID_MAIL_RECIPIENT);
            if ( pMailRecipient )
            {
                OUString aRecipient( pMailRecipient->GetValue() );
                OUString aMailToStr(u"mailto:"_ustr);

                if ( aRecipient.startsWith( aMailToStr ) )
                    aRecipient = aRecipient.copy( aMailToStr.getLength() );
                aModel.AddToAddress( aRecipient );
            }
            const SfxStringItem* pMailDocType = rReq.GetArg(SID_TYPE_NAME);
            if ( pMailDocType )
                aDocType = pMailDocType->GetValue();

            uno::Reference < frame::XFrame > xFrame( rFrame.GetFrame().GetFrameInterface() );
            SfxMailModel::SendMailResult eResult = SfxMailModel::SEND_MAIL_ERROR;

            if ( nId == SID_MAIL_SENDDOC )
                eResult = aModel.SaveAndSend( xFrame, OUString() );
            else if ( nId == SID_MAIL_SENDDOCASPDF )
                eResult = aModel.SaveAndSend( xFrame, u"pdf_Portable_Document_Format"_ustr);
            else if ( nId == SID_MAIL_SENDDOCASMS )
            {
                aDocType = impl_searchFormatTypeForApp(xFrame, E_MS_DOC);
                if (!aDocType.isEmpty())
                    eResult = aModel.SaveAndSend( xFrame, aDocType );
            }
            else if ( nId == SID_MAIL_SENDDOCASOOO )
            {
                aDocType = impl_searchFormatTypeForApp(xFrame, E_OOO_DOC);
                if (!aDocType.isEmpty())
                    eResult = aModel.SaveAndSend( xFrame, aDocType );
            }

            if ( eResult == SfxMailModel::SEND_MAIL_ERROR )
            {
                weld::Window* pWin = SfxGetpApp()->GetTopWindow();
                std::unique_ptr<weld::MessageDialog> xBox(Application::CreateMessageDialog(pWin,
                                                                         VclMessageType::Info, VclButtonsType::Ok,
                                                                         SfxResId(STR_ERROR_SEND_MAIL)));
                xBox->run();
            }
            else
                rReq.Done();
        }
        break;

        case SID_BLUETOOTH_SENDDOC:
        {
            SfxBluetoothModel aModel;
            SfxObjectShell* pDoc = GetObjectShell();
            if (!pDoc)
                break;
            pDoc->QueryHiddenInformation(HiddenWarningFact::WhenSaving);
            uno::Reference < frame::XFrame > xFrame( rFrame.GetFrame().GetFrameInterface() );
            SfxMailModel::SendMailResult eResult = aModel.SaveAndSend( xFrame );
            if( eResult == SfxMailModel::SEND_MAIL_ERROR )
            {
                weld::Window* pWin = SfxGetpApp()->GetTopWindow();
                std::unique_ptr<weld::MessageDialog> xBox(Application::CreateMessageDialog(pWin,
                                                                         VclMessageType::Info, VclButtonsType::Ok,
                                                                         SfxResId(STR_BLUETOOTH_SEND_ERROR)));
                xBox->run();
            }
            else
                rReq.Done();
        }
        break;

        // - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
        case SID_WEBHTML:
        {
            cpo::uno::Reference< lang::XMultiServiceFactory > xSMGR(::comphelper::getProcessServiceFactory(), cpo::uno::UNO_SET_THROW);
            cpo::uno::Reference< cpo::uno::XComponentContext > xContext(::comphelper::getProcessComponentContext(), cpo::uno::UNO_SET_THROW);
            cpo::uno::Reference< css::frame::XFrame >         xFrame( rFrame.GetFrame().GetFrameInterface() );
            cpo::uno::Reference< css::frame::XModel >         xModel;

            cpo::uno::Reference< css::frame::XModuleManager2 > xModuleManager( css::frame::ModuleManager::create(xContext) );

            OUString aModule;
            try
            {
                aModule = xModuleManager->identify( xFrame );
            }
            catch (const cpo::uno::RuntimeException&)
            {
                throw;
            }
            catch (const cpo::uno::Exception&)
            {
            }

            if ( xFrame.is() )
            {
                cpo::uno::Reference< css::frame::XController > xController = xFrame->getController();
                if ( xController.is() )
                    xModel = xController->getModel();
            }

            // We need at least a valid module name and model reference
            cpo::uno::Reference< css::frame::XStorable > xStorable( xModel, cpo::uno::UNO_QUERY );
            if ( xModel.is() && xStorable.is() )
            {
                OUString aFilterName;
                OUString aTypeName( u"generic_HTML"_ustr );
                OUString aFileName;

                OUString aLocation = xStorable->getLocation();
                INetURLObject aFileObj( aLocation );

                bool bPrivateProtocol = ( aFileObj.GetProtocol() == INetProtocol::PrivSoffice );
                bool bHasLocation = !aLocation.isEmpty() && !bPrivateProtocol;

                cpo::uno::Reference< css::container::XContainerQuery > xContainerQuery(
                    xSMGR->createInstance( u"com.sun.star.document.FilterFactory"_ustr ),
                    cpo::uno::UNO_QUERY_THROW );

                // Retrieve filter from type

                sal_Int32 nFilterFlags = 0x00000002; // export
                aFilterName = impl_retrieveFilterNameFromTypeAndModule( xContainerQuery, aTypeName, aModule, nFilterFlags );
                if ( aFilterName.isEmpty() )
                {
                    // Draw/Impress uses a different type. 2nd chance try to use alternative type name
                    aFilterName = impl_retrieveFilterNameFromTypeAndModule(
                        xContainerQuery, u"graphic_HTML"_ustr, aModule, nFilterFlags );
                }

                // No filter found => error
                // No type and no location => error
                if ( aFilterName.isEmpty() ||  aTypeName.isEmpty())
                {
                    rReq.Done();
                    return;
                }

                // Use provided save file name. If empty determine file name
                if ( !bHasLocation )
                {
                    // Create a default file name with the correct extension
                    aFileName = u"webpreview"_ustr;
                }
                else
                {
                    // Determine file name from model
                    INetURLObject aFObj( xStorable->getLocation() );
                    aFileName = aFObj.getName( INetURLObject::LAST_SEGMENT, true, INetURLObject::DecodeMechanism::NONE );
                }

                OSL_ASSERT( !aFilterName.isEmpty() );
                OSL_ASSERT( !aFileName.isEmpty() );

                // Creates a temporary directory to store our predefined file into it (for the
                // flatpak case, create it in XDG_CACHE_HOME instead of /tmp for technical reasons,
                // so that it can be accessed by the browser running outside the sandbox):
                OUString * parent = nullptr;
                if (flatpak::isFlatpak() && !flatpak::createTemporaryHtmlDirectory(&parent))
                {
                    SAL_WARN("sfx.view", "cannot create Flatpak html temp dir");
                }

                INetURLObject aFilePathObj( ::utl::CreateTempURL(parent, true) );
                aFilePathObj.insertName( aFileName );
                aFilePathObj.setExtension( u"htm" );

                OUString aFileURL = aFilePathObj.GetMainURL( INetURLObject::DecodeMechanism::NONE );

                cpo::uno::Sequence< css::beans::PropertyValue > aArgs{
                    comphelper::makePropertyValue(u"FilterName"_ustr, aFilterName)
                };

                // Store document in the html format
                try
                {
                    xStorable->storeToURL( aFileURL, aArgs );
                }
                catch (const io::IOException&)
                {
                    rReq.Done();
                    return;
                }

                sfx2::openUriExternally(aFileURL);
                rReq.Done(true);
                break;
            }
            else
            {
                rReq.Done();
                return;
            }
        }
    }
}


void SfxViewShell::GetState_Impl( SfxItemSet &rSet )
{

    SfxWhichIter aIter( rSet );
    SfxObjectShell *pSh = GetViewFrame().GetObjectShell();
    for ( sal_uInt16 nSID = aIter.FirstWhich(); nSID; nSID = aIter.NextWhich() )
    {
        switch ( nSID )
        {

            case SID_BLUETOOTH_SENDDOC:
            case SID_MAIL_SENDDOC:
            case SID_MAIL_SENDDOCASFORMAT:
            case SID_MAIL_SENDDOCASMS:
            case SID_MAIL_SENDDOCASOOO:
            case SID_MAIL_SENDDOCASPDF:
            {
#if HAVE_FEATURE_MACOSX_SANDBOX
                rSet.DisableItem(nSID);
#endif
                if (pSh && pSh->isExportLocked())
                    rSet.DisableItem(nSID);
                break;
            }
            case SID_WEBHTML:
            {
                if (pSh && pSh->isExportLocked())
                    rSet.DisableItem(nSID);
                break;
            }
            // Printer functions
            case SID_PRINTDOC:
            case SID_PRINTDOCDIRECT:
            case SID_SETUPPRINTER:
            case SID_PRINTER_NAME:
            {
                if (Application::GetSettings().GetMiscSettings().GetDisablePrinting()
                    || (pSh && pSh->isPrintLocked()))
                {
                    rSet.DisableItem(nSID);
                    break;
                }

                SfxPrinter *pPrinter = GetPrinter();

                if ( SID_PRINTDOCDIRECT == nSID )
                {
                    OUString aPrinterName;
                    if ( pPrinter != nullptr )
                        aPrinterName = pPrinter->GetName();
                    else
                    {
                        // tdf#109149 don't poll the Default Printer Name on every query.
                        // We are queried on every change, so on every
                        // keystroke, and we are only using this to fill in the
                        // printername inside the label of "Print Directly (printer-name)"
                        // On Printer::GetDefaultPrinterName() is implemented with
                        // GetDefaultPrinter so don't call this excessively. 5 mins
                        // seems a reasonable refresh time.
                        std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
                        std::chrono::minutes five_mins(5);
                        if (now > pImpl->m_nDefaultPrinterNameFetchTime + five_mins)
                        {
                            pImpl->m_sDefaultPrinterName = Printer::GetDefaultPrinterName();
                            pImpl->m_nDefaultPrinterNameFetchTime = now;
                        }
                        aPrinterName = pImpl->m_sDefaultPrinterName;
                    }
                    if ( !aPrinterName.isEmpty() )
                    {
                        uno::Reference < frame::XFrame > xFrame( rFrame.GetFrame().GetFrameInterface() );

                        auto aProperties = vcl::CommandInfoProvider::GetCommandProperties(u".uno:PrintDefault"_ustr,
                            vcl::CommandInfoProvider::GetModuleIdentifier(xFrame));
                        OUString val = vcl::CommandInfoProvider::GetLabelForCommand(aProperties) +
                                        " (" + aPrinterName + ")";

                        rSet.Put( SfxStringItem( SID_PRINTDOCDIRECT, val ) );
                    }
                }
                break;
            }
            case SID_STYLE_FAMILY :
            {
                rSet.Put( SfxUInt16Item( SID_STYLE_FAMILY, pImpl->m_nFamily ) );
                break;
            }
        }
    }
}

void SfxViewShell::SetZoomFactor( double fZoomX, double fZoomY )
{
    DBG_ASSERT( GetWindow(), "no window" );
    MapMode aMap( GetWindow()->GetMapMode() );
    aMap.SetScaleX( fZoomX );
    aMap.SetScaleY( fZoomY );
    GetWindow()->SetMapMode( aMap );
}

ErrCode SfxViewShell::DoVerb(sal_Int32 /*nVerb*/)

/*  [Description]

    Virtual Method used to perform a Verb on a selected Object.
    Since this Object is only known by the derived classes, they must override
    DoVerb.
*/

{
    return ERRCODE_SO_NOVERBS;
}

void SfxViewShell::OutplaceActivated( bool bActive )
{
    if ( !bActive )
    {
        if (SfxViewFrame* pFrame = GetFrame())
            pFrame->GetFrame().Appear();
    }
}

void SfxViewShell::UIActivating( SfxInPlaceClient* /*pClient*/ )
{
    uno::Reference < frame::XFrame > xOwnFrame( rFrame.GetFrame().GetFrameInterface() );
    uno::Reference < frame::XFramesSupplier > xParentFrame = xOwnFrame->getCreator();
    if ( xParentFrame.is() )
        xParentFrame->setActiveFrame( xOwnFrame );

    rFrame.GetBindings().HidePopups();
    rFrame.GetDispatcher()->Update_Impl( true );
}

void SfxViewShell::UIDeactivated( SfxInPlaceClient* /*pClient*/ )
{
    if ( !rFrame.GetFrame().IsClosing_Impl() || SfxViewFrame::Current() != &rFrame )
        rFrame.GetDispatcher()->Update_Impl( true );
    rFrame.GetBindings().HidePopups(false);

    rFrame.GetBindings().InvalidateAll(true);
}

SfxInPlaceClient* SfxViewShell::FindIPClient
(
    const uno::Reference < embed::XEmbeddedObject >& xObj,
    vcl::Window*             pObjParentWin
)   const
{
    std::vector< SfxInPlaceClient* >& rClients = pImpl->GetIPClients_Impl();
    if ( rClients.empty() )
        return nullptr;

    if( !pObjParentWin )
        pObjParentWin = GetWindow();
    for (SfxInPlaceClient* pIPClient : rClients)
    {
        if ( pIPClient->GetObject() == xObj && pIPClient->GetEditWin() == pObjParentWin )
            return pIPClient;
    }

    return nullptr;
}


SfxInPlaceClient* SfxViewShell::GetIPClient() const
{
    return GetUIActiveClient();
}


SfxInPlaceClient* SfxViewShell::GetUIActiveIPClient_Impl() const
{
    // this method is needed as long as SFX still manages the border space for ChildWindows (see SfxFrame::Resize)
    std::vector< SfxInPlaceClient* >& rClients = pImpl->GetIPClients_Impl();
    if ( rClients.empty() )
        return nullptr;

    for (SfxInPlaceClient* pIPClient : rClients)
    {
        if ( pIPClient->IsUIActive() )
            return pIPClient;
    }

    return nullptr;
}

SfxInPlaceClient* SfxViewShell::GetUIActiveClient() const
{
    std::vector< SfxInPlaceClient* >& rClients = pImpl->GetIPClients_Impl();
    if ( rClients.empty() )
        return nullptr;

    const bool bIsTiledRendering = comphelper::COKit::isActive();

    for (SfxInPlaceClient* pIPClient : rClients)
    {
        if ( pIPClient->IsObjectUIActive() || ( bIsTiledRendering && pIPClient->IsObjectInPlaceActive() ) )
            return pIPClient;
    }

    return nullptr;
}


void SfxViewShell::Activate( bool bMDI )
{
    if ( bMDI )
    {
        SfxObjectShell *pSh = GetViewFrame().GetObjectShell();
        if (const auto xModel = pSh->GetModel())
        {
            try
            {
                xModel->setCurrentController(GetController());
            }
            catch (const cpo::uno::Exception&)
            {
                TOOLS_WARN_EXCEPTION("sfx.view", "SfxViewShell::Activate: failed to set current controller");
            }
        }

        SetCurrentDocument();
    }
}


void SfxViewShell::Deactivate(bool /*bMDI*/)
{
}


void SfxViewShell::Move()

/*  [Description]

    This virtual Method is called when the window displayed in the
    SfxViewShell gets a StarView-Move() notification.

    This base implementation does not have to be called.     .

    [Note]

    This Method can be used to cancel a selection, in order to catch the
    mouse movement which is due to moving a window.

    For now the notification does not work In-Place.
*/

{
}


void SfxViewShell::OuterResizePixel
(
    const Point&    /*rToolOffset*/,// Upper left corner Tools in Frame-Window
    const Size&     /*rSize*/       // All available sizes.
)

/*  [Description]

    Override this Method to be able to react to the size-change of
    the View. Thus the View is defined as the Edit window and also the
    attached Tools are defined (for example the ruler).

    The Edit window must not be changed either in size or position.

    The Vis-Area of SfxObjectShell, its scale and position can be changed
    here. The main use is to change the size of the Vis-Area.

    If the Border is changed due to the new calculation then this has to be set
    by <SfxViewShell::SetBorderPixel(const SvBorder&)>. The Positioning of Tools
    is only allowed after the calling of 'SetBorderPixel'.

    [Example]

    void AppViewSh::OuterViewResizePixel( const Point &rOfs, const Size &rSz )
    {
        // Calculate Tool position and size externally, do not set!
        // (due to the following Border calculation)
        Point aHLinPos...; Size aHLinSz...;
        ...

        // Calculate and Set a Border of Tools which matches rSize.
        SvBorder aBorder...
        SetBorderPixel( aBorder ); // Allow Positioning from here on.

        // Arrange Tools
        pHLin->SetPosSizePixel( aHLinPos, aHLinSz );
        ...
    }

    [Cross-reference]

        <SfxViewShell::InnerResizePixel(const Point&,const Size& rSize)>
*/

{
    SetBorderPixel( SvBorder() );
}


void SfxViewShell::InnerResizePixel
(
    const Point&    /*rToolOffset*/,// Upper left corner Tools in Frame-Window
    const Size&     /*rSize*/,      // All available sizes.
    bool
)

/*  [Description]

    Override this Method to be able to react to the size-change of
    the Edit window.

    The Edit window must not be changed either in size or position.
    Neither the Vis-Area of SfxObjectShell nor its scale or position are
    allowed to be changed

    If the Border is changed due to the new calculation then is has to be set
    by <SfxViewShell::SetBorderPixel(const SvBorder&)>.
    The Positioning of Tools is only allowed after the calling of
    'SetBorderPixel'.


    [Note]

    void AppViewSh::InnerViewResizePixel( const Point &rOfs, const Size &rSz )
    {
        // Calculate Tool position and size internally, do not set!
        // (due to the following Border calculation)
        Point aHLinPos...; Size aHLinSz...;
        ...

        // Calculate and Set a Border of Tools which matches rSize.
        SvBorder aBorder...
        SetBorderPixel( aBorder ); // Allow Positioning from here on.

        // Arrange Tools
        pHLin->SetPosSizePixel( aHLinPos, aHLinSz );
        ...
    }

    [Cross-reference]

        <SfxViewShell::OuterResizePixel(const Point&,const Size& rSize)>
*/

{
    SetBorderPixel( SvBorder() );
}

void SfxViewShell::InvalidateBorder()
{
    GetViewFrame().InvalidateBorderImpl( this );
    if (pImpl->m_pController.is())
    {
        pImpl->m_pController->BorderWidthsChanged_Impl();
    }
}

void SfxViewShell::SetBorderPixel( const SvBorder &rBorder )
{
    GetViewFrame().SetBorderPixelImpl( this, rBorder );

    // notify related controller that border size is changed
    if (pImpl->m_pController.is())
    {
        pImpl->m_pController->BorderWidthsChanged_Impl();
    }
}

const SvBorder& SfxViewShell::GetBorderPixel() const
{
    return GetViewFrame().GetBorderPixelImpl();
}

void SfxViewShell::SetWindow
(
    vcl::Window*     pViewPort   // For example Null pointer in the Destructor.
)

/*  [Description]

    With this method the SfxViewShell is set in the data window. This is
    needed for the in-place container and for restoring the proper focus.

    Even in-place-active the conversion of the ViewPort Windows is forbidden.
*/

{
    if( pWindow == pViewPort )
        return;

    // Disconnect existing IP-Clients if possible
    DisconnectAllClients();

    // Switch View-Port
    bool bHadFocus = pWindow && pWindow->HasChildPathFocus( true );
    pWindow = pViewPort;

    if( pWindow )
    {
        // Disable automatic GUI mirroring (right-to-left) for document windows
        pWindow->EnableRTL( false );
    }

    if ( bHadFocus && pWindow )
        pWindow->GrabFocus();
    //TODO/CLEANUP
    //Do we still need this Method?!
    //SfxGetpApp()->GrabFocus( pWindow );
}

SfxViewShell::SfxViewShell
(
    SfxViewFrame&     rViewFrame,     /*  <SfxViewFrame>, which will be
                                          displayed in this View */
    SfxViewShellFlags nFlags          /*  See <SfxViewShell-Flags> */
)

:   SfxShell(this)
,   pImpl( new SfxViewShell_Impl(nFlags, comphelper::COKit::getDocId()) )
,   rFrame(rViewFrame)
,   pWindow(nullptr)
,   bNoNewWindow( nFlags & SfxViewShellFlags::NO_NEWWINDOW )
,   mbPrinterSettingsModified(false)
,   maKitLanguageTag(LANGUAGE_NONE)
,   maKitLocale(LANGUAGE_NONE)
,   maKitDeviceFormFactor(KitDeviceFormFactor::UNKNOWN)
,   mbLOKAccessibilityEnabled(false)
,   maKitFocusRingColor(COL_AUTO)
,   mbLOKColorPreviewEnabled(false)
{
    SetMargin( rViewFrame.GetMargin_Impl() );

    SetPool( &rViewFrame.GetObjectShell()->GetPool() );
    StartListening(*rViewFrame.GetObjectShell());
    pImpl->m_aKitLayoutFinishedIdle.SetInvokeHandler(
        LINK(this, SfxViewShell, KitLayoutFinishedHdl));

    // Insert into list
    std::vector<SfxViewShell*> &rViewArr = SfxGetpApp()->GetViewShells_Impl();
    rViewArr.push_back(this);

    if (comphelper::COKit::isActive())
    {
        maKitLanguageTag = KitHelper::getDefaultLanguage();
        maKitLocale = KitHelper::getDefaultLanguage();
        maKitLocale.makeFallback();

        const auto [isTimezoneSet, aTimezone] = KitHelper::getDefaultTimezone();
        maKitIsTimezoneSet = isTimezoneSet;
        maKitTimezone = aTimezone;

        maKitDeviceFormFactor = KitHelper::getDeviceFormFactor();

        vcl::Window* pFrameWin = rViewFrame.GetWindow().GetFrameWindow();
        if (pFrameWin && !pFrameWin->GetKitNotifier())
            pFrameWin->SetKitNotifier(this, true);
    }
}

SfxViewShell::~SfxViewShell()
{
    // Remove from list
    const SfxViewShell *pThis = this;
    std::vector<SfxViewShell*> &rViewArr = SfxGetpApp()->GetViewShells_Impl();
    auto it = std::find( rViewArr.begin(), rViewArr.end(), pThis );
    rViewArr.erase( it );

    if ( pImpl->xClipboardListener.is() )
    {
        pImpl->xClipboardListener->DisconnectViewShell();
        pImpl->xClipboardListener = nullptr;
    }

    if (pImpl->m_pController.is())
    {
        pImpl->m_pController->ReleaseShell_Impl();
        pImpl->m_pController.clear();
    }

    vcl::Window* pFrameWin = GetViewFrame().GetWindow().GetFrameWindow();
    if (pFrameWin && pFrameWin->GetKitNotifier() == this)
        pFrameWin->ReleaseKitNotifier();
}

std::string SfxViewShell::getA11yFocusedParagraph()
{
    // a request sent before screen reading was turned off must attach nothing
    if (!GetKitAccessibilityState())
        return {};
    KitDocumentFocusListener& rDocFocusListener = GetKitDocumentFocusListener();
    return rDocFocusListener.getFocusedParagraph();
}

int SfxViewShell::getA11yCaretPosition() const
{
    const KitDocumentFocusListener& rDocFocusListener = GetKitDocumentFocusListener();
    return rDocFocusListener.getCaretPosition();
}

bool SfxViewShell::setA11yCaretInTableCell(sal_Int32 nRow, sal_Int32 nCol, bool bEnd)
{
    return GetKitDocumentFocusListener().setCaretInTableCell(nRow, nCol, bEnd);
}

void SfxViewShell::SetSigningCertificate(const svl::crypto::CertificateOrName& rCertificate)
{
    pImpl->m_aSigningCertificate = rCertificate;
}

const svl::crypto::CertificateOrName & SfxViewShell::GetSigningCertificate() const
{
    return pImpl->m_aSigningCertificate;
}

namespace
{
uno::Reference<beans::XPropertySet>
GetSelectedShapeOfView(const uno::Reference<frame::XController>& xController)
{
    uno::Reference<view::XSelectionSupplier> xSelectionSupplier(xController, uno::UNO_QUERY);
    if (!xSelectionSupplier)
    {
        return {};
    }
    uno::Reference<drawing::XShapes> xShapes(xSelectionSupplier->getSelection(), uno::UNO_QUERY);
    if (!xShapes.is() || xShapes->getCount() != 1)
    {
        return {};
    }

    return xShapes->getShapeByIndex(0);
}
}

void SfxViewShell::SetSignPDFCertificate(const svl::crypto::CertificateOrName& rCertificateOrName)
{
    uno::Reference<beans::XPropertySet> xShape = GetSelectedShapeOfView(GetController());
    if (!xShape.is() || !xShape->getPropertySetInfo()->hasPropertyByName(u"InteropGrabBag"_ustr))
    {
        return;
    }

    comphelper::SequenceAsHashMap aMap(xShape->getPropertyValue(u"InteropGrabBag"_ustr));

    auto it = aMap.find(u"SignatureCertificate"_ustr);
    if (rCertificateOrName.Is())
    {
        if (rCertificateOrName.m_xCertificate.is())
        {
            aMap[u"SignatureCertificate"_ustr] <<= rCertificateOrName.m_xCertificate;
        }
        else
        {
            aMap[u"SignatureCertificate"_ustr] <<= rCertificateOrName.m_aName;
        }
    }
    else if (it != aMap.end())
    {
        aMap.erase(it);
    }
    xShape->setPropertyValue(u"InteropGrabBag"_ustr, cpo::uno::Any(aMap.getAsConstPropertyValueList()));
    if (!rCertificateOrName.Is())
    {
        // The shape's property is now reset, so the doc model is no longer modified.
        GetObjectShell()->SetModified(false);
    }
}

svl::crypto::CertificateOrName SfxViewShell::GetSignPDFCertificate() const
{
    uno::Reference<beans::XPropertySet> xShape = GetSelectedShapeOfView(GetController());
    if (!xShape.is() || !xShape->getPropertySetInfo()->hasPropertyByName(u"InteropGrabBag"_ustr))
    {
        return {};
    }

    comphelper::SequenceAsHashMap aMap(xShape->getPropertyValue(u"InteropGrabBag"_ustr));
    auto it = aMap.find(u"SignatureCertificate"_ustr);
    if (it == aMap.end())
    {
        return {};
    }

    svl::crypto::CertificateOrName aCertificateOrName;
    if (it->second.has<uno::Reference<security::XCertificate>>())
    {
        it->second >>= aCertificateOrName.m_xCertificate;
    }
    else
    {
        it->second >>= aCertificateOrName.m_aName;
    }
    return aCertificateOrName;
}

bool SfxViewShell::PrepareClose
(
    bool bUI     // TRUE: Allow Dialog and so on, FALSE: silent-mode
)
{
    if (GetViewFrame().GetWindow().GetKitNotifier() == this)
        GetViewFrame().GetWindow().ReleaseKitNotifier();

    SfxPrinter *pPrinter = GetPrinter();
    if ( pPrinter && pPrinter->IsPrinting() )
    {
        if ( bUI )
        {
            std::unique_ptr<weld::MessageDialog> xBox(Application::CreateMessageDialog(GetViewFrame().GetFrameWeld(),
                                                                     VclMessageType::Info, VclButtonsType::Ok,
                                                                     SfxResId(STR_CANT_CLOSE)));
            xBox->run();
        }

        return false;
    }

    if( GetViewFrame().IsInModalMode() )
        return false;

    if( bUI && GetViewFrame().GetDispatcher()->IsLocked() )
        return false;

    return true;
}

SfxViewShell* SfxViewShell::Current()
{
    SfxViewFrame *pCurrent = SfxViewFrame::Current();
    return pCurrent ? pCurrent->GetViewShell() : nullptr;
}

bool SfxViewShell::IsCurrentKitViewReadOnly()
{
    if (!comphelper::COKit::isActive())
        return false;
    SfxViewShell* pCurrent = Current();
    return pCurrent && pCurrent->IsKitReadOnlyView();
}

bool SfxViewShell::IsCurrentKitMobilePhone()
{
    if (!comphelper::COKit::isActive())
        return false;
    SfxViewShell* pCurrent = Current();
    return pCurrent && pCurrent->isKitMobilePhone();
}

SfxViewShell* SfxViewShell::Get( const Reference< XController>& i_rController )
{
    if ( !i_rController.is() )
        return nullptr;

    for (   SfxViewShell* pViewShell = SfxViewShell::GetFirst( false );
            pViewShell;
            pViewShell = SfxViewShell::GetNext( *pViewShell, false )
        )
    {
        if ( pViewShell->GetController() == i_rController )
            return pViewShell;
    }
    return nullptr;
}

SdrView* SfxViewShell::GetDrawView() const

/*  [Description]

    This virtual Method has to be overloaded by the sub classes, to be able
    make the Property-Editor available.

    The default implementation does always return zero.
*/

{
    return nullptr;
}


OUString SfxViewShell::GetSelectionText
(
    bool /*bCompleteWords*/, /*  FALSE (default)
                                Only the actual selected text is returned.

                                TRUE
                                The selected text is expanded so that only
                                whole words are returned. As word separators
                                these are used: white spaces and punctuation
                                ".,;" and single and double quotes.
                            */
    bool /*bOnlyASample*/ /* used by some dialogs to avoid constructing monster strings e.g. in calc */
)

/*  [Description]

    Override this Method to return a text that
    is included in the current selection. This is for example used when
    sending emails.

    When called with "CompleteWords == TRUE", it is for example sufficient
    with having the Cursor positioned somewhere within a URL in-order
    to have the entire URL returned.
*/

{
    return OUString();
}


bool SfxViewShell::HasSelection( bool ) const

/*  [Description]

    With this virtual Method can a for example a Dialog be queried, to
    check if something is selected in the current view. If the Parameter
    is <BOOL> TRUE then it is checked whether some text is selected.
*/

{
    return false;
}

void SfxViewShell::AddSubShell( SfxShell& rShell )
{
    pImpl->aArr.push_back(&rShell);
    SfxDispatcher *pDisp = rFrame.GetDispatcher();
    if ( pDisp->IsActive(*this) )
    {
        pDisp->Push(rShell);
        pDisp->Flush();
    }
}

void SfxViewShell::RemoveSubShell( SfxShell* pShell )
{
    SfxDispatcher *pDisp = rFrame.GetDispatcher();
    if ( !pShell )
    {
        size_t nCount = pImpl->aArr.size();
        if ( pDisp->IsActive(*this) )
        {
            for(size_t n = nCount; n > 0; --n)
                pDisp->Pop(*pImpl->aArr[n - 1]);
            pDisp->Flush();
        }
        pImpl->aArr.clear();
    }
    else
    {
        SfxShellArr_Impl::iterator i = std::find(pImpl->aArr.begin(), pImpl->aArr.end(), pShell);
        if(i != pImpl->aArr.end())
        {
            pImpl->aArr.erase(i);
            if(pDisp->IsActive(*this))
            {
                pDisp->RemoveShell_Impl(*pShell);
                pDisp->Flush();
            }
        }
    }
}

SfxShell* SfxViewShell::GetSubShell( sal_uInt16 nNo )
{
    sal_uInt16 nCount = pImpl->aArr.size();
    if(nNo < nCount)
        return pImpl->aArr[nCount - nNo - 1];
    return nullptr;
}

void SfxViewShell::PushSubShells_Impl( bool bPush )
{
    SfxDispatcher *pDisp = rFrame.GetDispatcher();
    if ( bPush )
    {
        for (auto const& elem : pImpl->aArr)
            pDisp->Push(*elem);
    }
    else if(!pImpl->aArr.empty())
    {
        SfxShell& rPopUntil = *pImpl->aArr[0];
        if ( pDisp->GetShellLevel( rPopUntil ) != USHRT_MAX )
            pDisp->Pop( rPopUntil, SfxDispatcherPopFlags::POP_UNTIL );
    }

    pDisp->Flush();
}


void SfxViewShell::WriteUserData( OUString&, bool )
{
}


void SfxViewShell::ReadUserData(const OUString&, bool )
{
}

void SfxViewShell::ReadUserDataSequence ( const cpo::uno::Sequence < beans::PropertyValue >& )
{
}

void SfxViewShell::WriteUserDataSequence ( cpo::uno::Sequence < beans::PropertyValue >& )
{
}


// returns the first shell of spec. type viewing the specified doc.
SfxViewShell* SfxViewShell::GetFirst
(
    bool          bOnlyVisible,
    const std::function< bool ( const SfxViewShell& ) >& isViewShell
)
{
    // search for a SfxViewShell of the specified type
    std::vector<SfxViewShell*> &rShells = SfxGetpApp()->GetViewShells_Impl();
    for (SfxViewShell* pShell : rShells)
    {
        if ( pShell )
        {
            // This code used to check that the frame exists in the other list,
            // because of https://bz.apache.org/ooo/show_bug.cgi?id=62084, with the explanation:
            // sometimes dangling SfxViewShells exist that point to a dead SfxViewFrame
            // these ViewShells shouldn't be accessible anymore
            // a destroyed ViewFrame is not in the ViewFrame array anymore, so checking this array helps
            // That doesn't seem to be needed anymore, but keep an assert, just in case.
            assert(std::find(SfxGetpApp()->GetViewFrames_Impl().begin(), SfxGetpApp()->GetViewFrames_Impl().end(),
                &pShell->GetViewFrame()) != SfxGetpApp()->GetViewFrames_Impl().end());
            if ( ( !bOnlyVisible || pShell->GetViewFrame().IsVisible() ) && (!isViewShell || isViewShell(*pShell)))
                return pShell;
        }
    }

    return nullptr;
}

// returns the next shell of spec. type viewing the specified doc.
SfxViewShell* SfxViewShell::GetNext
(
    const SfxViewShell& rPrev,
    bool                bOnlyVisible,
    const std::function<bool ( const SfxViewShell& )>& isViewShell
)
{
    std::vector<SfxViewShell*> &rShells = SfxGetpApp()->GetViewShells_Impl();
    size_t nPos;
    for ( nPos = 0; nPos < rShells.size(); ++nPos )
        if ( rShells[nPos] == &rPrev )
            break;

    for ( ++nPos; nPos < rShells.size(); ++nPos )
    {
        SfxViewShell *pShell = rShells[nPos];
        if ( pShell )
        {
            assert(std::find(SfxGetpApp()->GetViewFrames_Impl().begin(), SfxGetpApp()->GetViewFrames_Impl().end(),
                &pShell->GetViewFrame()) != SfxGetpApp()->GetViewFrames_Impl().end());
            if ( ( !bOnlyVisible || pShell->GetViewFrame().IsVisible() ) && (!isViewShell || isViewShell(*pShell)) )
                return pShell;
        }
    }

    return nullptr;
}

IMPL_LINK_NOARG(SfxViewShell, KitLayoutFinishedHdl, Timer*, void)
{
    if (!IsDying() && mbLOKAccessibilityEnabled && mpKitDocumentFocusListener)
        mpKitDocumentFocusListener->layoutFinished();
}

void SfxViewShell::Notify( SfxBroadcaster& rBC,
                            const SfxHint& rHint )
{
    // The layout of the whole document is valid, and its accessibility events follow.
    if (rHint.GetId() == SfxHintId::ThisIsAnSfxEventHint
        && static_cast<const SfxEventHint&>(rHint).GetEventId()
               == SfxEventHintId::SwEventLayoutFinished)
    {
        if (mbLOKAccessibilityEnabled && mpKitDocumentFocusListener)
            pImpl->m_aKitLayoutFinishedIdle.Start();
        return;
    }

    if (rHint.GetId() != SfxHintId::ThisIsAnSfxEventHint ||
        static_cast<const SfxEventHint&>(rHint).GetEventId() != SfxEventHintId::LoadFinished)
    {
        return;
    }

    if ( !GetController().is() )
        return;

    // avoid access to dangling ViewShells
    auto &rFrames = SfxGetpApp()->GetViewFrames_Impl();
    for (SfxViewFrame* frame : rFrames)
    {
        if ( frame == &GetViewFrame() && &rBC == GetObjectShell() )
        {
            SfxItemSet& rSet = GetObjectShell()->GetMedium()->GetItemSet();
            const SfxUnoAnyItem* pItem = rSet.GetItem(SID_VIEW_DATA, false);
            if ( pItem )
            {
                pImpl->m_pController->restoreViewData( pItem->GetValue() );
                rSet.ClearItem( SID_VIEW_DATA );
            }
            break;
        }
    }
}

bool SfxViewShell::ExecKey_Impl(const KeyEvent& aKey)
{
    bool setModuleConfig = false; // In case kit is active, we will re-set the module config class.
    if (!pImpl->m_xAccExec)
    {
        pImpl->m_xAccExec = ::svt::AcceleratorExecute::createAcceleratorHelper();
        pImpl->m_xAccExec->init(::comphelper::getProcessComponentContext(),
            rFrame.GetFrame().GetFrameInterface());
        setModuleConfig = true;
    }

    if (comphelper::COKit::isActive())
    {
        // Get the module name.
        const cpo::uno::Reference< cpo::uno::XComponentContext >&  xContext      (::comphelper::getProcessComponentContext());
        cpo::uno::Reference< css::frame::XModuleManager2 >  xModuleManager(css::frame::ModuleManager::create(xContext));
        OUString sModule = xModuleManager->identify(rFrame.GetFrame().GetFrameInterface());

        // Get the language name.
        OUString viewLang = GetKitLanguageTag().getBcp47();

        // Merge them & have a key.
        OUString key = sModule + viewLang;

        // Check it in configurations map. Create a configuration manager if there isn't one for the key.
        std::unordered_map<OUString, cpo::uno::Reference<css::ui::XAcceleratorConfiguration>>& acceleratorConfs = SfxApplication::Get()->GetAcceleratorConfs_Impl();
        if (acceleratorConfs.find(key) == acceleratorConfs.end())
        {
            // Create a new configuration manager for the module.

            OUString actualLang = officecfg::Setup::L10N::ooLocale::get();

            std::shared_ptr<comphelper::ConfigurationChanges> batch(comphelper::ConfigurationChanges::create());
            officecfg::Setup::L10N::ooLocale::set(viewLang, batch);
            batch->commit();

            // We have set the language. Time to create the config manager.
            acceleratorConfs[key] = svt::AcceleratorExecute::kit_createNewAcceleratorConfiguration(::comphelper::getProcessComponentContext(), sModule);

            std::shared_ptr<comphelper::ConfigurationChanges> batch2(comphelper::ConfigurationChanges::create());
            officecfg::Setup::L10N::ooLocale::set(actualLang, batch2);
            batch2->commit();
        }

        if (setModuleConfig)
            pImpl->m_xAccExec->kit_setModuleConfig(acceleratorConfs[key]);
    }

    return pImpl->m_xAccExec->execute(aKey.GetKeyCode());
}

void SfxViewShell::setCOKitViewCallback(CoKitCallbackInterface* pCallback)
{
    pImpl->m_pCOKitViewCallback = pCallback;

    afterCallbackRegistered();

    if (!pImpl->m_pCOKitViewCallback)
        return;

    // Ask other views to tell us about their cursors.
    SfxViewShell* pViewShell = SfxViewShell::GetFirst();
    while (pViewShell)
    {
        if (pViewShell->GetDocId() == GetDocId())
            pViewShell->NotifyCursor(this);
        pViewShell = SfxViewShell::GetNext(*pViewShell);
    }
}

CoKitCallbackInterface* SfxViewShell::getCOKitViewCallback() const
{
    return pImpl->m_pCOKitViewCallback;
}

void SfxViewShell::dumpCOKitViewState(rtl::OStringBuffer &rState)
{
    rState.append("\n    SfxViewShell: ");
    rState.append(OString::number(reinterpret_cast<sal_uInt64>(this), 16));
    rState.append("\n\tDocId:\t");
    auto nDocId = static_cast<int>(GetDocId());
    rState.append(static_cast<sal_Int32>(nDocId));
    rState.append("\n\tViewId:\t");
    rState.append(static_cast<sal_Int32>(GetViewShellId()));
    rState.append("\n\tPart:\t");
    rState.append(static_cast<sal_Int32>(getPart()));
    rState.append("\n\tLang:\t");
    rState.append(OUStringToOString(GetKitLanguageTag().getBcp47(), RTL_TEXTENCODING_UTF8));
    rState.append("\n\tA11y:\t");
    rState.append(GetKitAccessibilityState() ? "enabled" : "disabled");
    rState.append("\n\tLocalCellCursor:\t");
    rState.append(isKitLocalCellCursor() ? "on" : "off");
    rState.append("\n\tKitLayoutFinishedIdle:\t");
    rState.append(pImpl->m_aKitLayoutFinishedIdle.IsActive() ? "active" : "inactive");
    rState.append("\n\tUnwantedCallbacks:");
    for (size_t nKind = 0; nKind < pImpl->m_aUnwantedCallbacks.size(); ++nKind)
    {
        if (!pImpl->m_aUnwantedCallbacks.test(nKind))
            continue;
        rState.append(' ');
        if (const char* pName = kitCallbackTypeToString(COKitCallbackType(nKind)))
            rState.append(pName);
        else
            rState.append(sal_Int32(nKind));
    }

    if (pImpl->m_pCOKitViewCallback)
        pImpl->m_pCOKitViewCallback->dumpState(rState);
}

static bool ignoreCOKitViewCallback(COKitCallbackType eType, const SfxViewShell_Impl* pImpl)
{
    if (!comphelper::COKit::isActive())
        return true;

    // A client that works out this kind of payload for itself is not sent it.
    if (pImpl->m_aUnwantedCallbacks.test(size_t(eType)))
        return true;

    if (comphelper::COKit::isTiledPaintingOf(pImpl->m_nDocId))
    {
        switch (eType)
        {
        case COKitCallbackType::JSDIALOG:
        case COKitCallbackType::VIEW_RENDER_STATE:
        case COKitCallbackType::FORM_FIELD_BUTTON:
        case COKitCallbackType::TEXT_SELECTION:
        case COKitCallbackType::COMMENT:
        case COKitCallbackType::DOCUMENT_SIZE_CHANGED:
        case COKitCallbackType::VECTOR_PART_IDS:
            break;
        default:
            // Reject e.g. invalidate during paint.
            return true;
        }
    }

    if (pImpl->m_bTiledSearching)
    {
        switch (eType)
        {
        case COKitCallbackType::TEXT_SELECTION:
        case COKitCallbackType::TEXT_VIEW_SELECTION:
        case COKitCallbackType::TEXT_SELECTION_START:
        case COKitCallbackType::TEXT_SELECTION_END:
        case COKitCallbackType::GRAPHIC_SELECTION:
        case COKitCallbackType::GRAPHIC_VIEW_SELECTION:
            return true;

        default:
            break;
        }
    }

    return false;
}

void SfxViewShell::viewInvalidateTilesCallback(const tools::Rectangle* pRect, int nPart, int nMode) const
{
    if (ignoreCOKitViewCallback(COKitCallbackType::INVALIDATE_TILES, pImpl.get()))
        return;
    if (pImpl->m_pCOKitViewCallback)
        pImpl->m_pCOKitViewCallback->viewInvalidateTilesCallback(pRect, nPart, nMode);
    else
        SAL_INFO(
            "sfx.view",
            "SfxViewShell::viewInvalidateTilesCallback no callback set!");
}

void SfxViewShell::viewVectorPartChanged(const OString& rPartId, int nMode) const
{
    if (pImpl->m_pCOKitViewCallback)
        pImpl->m_pCOKitViewCallback->viewVectorPartChanged(rPartId, nMode);
    else
        SAL_INFO(
            "sfx.view",
            "SfxViewShell::viewVectorPartChanged no callback set!");
}

void SfxViewShell::viewCallbackWithViewId(COKitCallbackType eType, const OString& pPayload, int nViewId) const
{
    if (ignoreCOKitViewCallback(eType, pImpl.get()))
        return;
    if (pImpl->m_pCOKitViewCallback)
        pImpl->m_pCOKitViewCallback->viewCallbackWithViewId(eType, pPayload, nViewId);
    else
        SAL_INFO(
            "sfx.view",
            "SfxViewShell::viewCallbackWithViewId no callback set! Dropped payload of type "
            << kitCallbackTypeToString(eType) << ": [" << pPayload << ']');
}

bool SfxViewShell::hasKitClient() const { return pImpl->m_pCOKitViewCallback != nullptr; }

ViewShellDocId SfxViewShell::getKitDocId() const { return GetDocId(); }

void SfxViewShell::setCallbackWanted(COKitCallbackType eType, bool bWanted)
{
    pImpl->m_aUnwantedCallbacks.set(size_t(eType), !bWanted);
}

void SfxViewShell::setDrawsFromObjects(bool bDrawsFromObjects)
{
    pImpl->m_bDrawsFromObjects = bDrawsFromObjects;
}

bool SfxViewShell::drawsFromObjects() const { return pImpl->m_bDrawsFromObjects; }

void SfxViewShell::setKitLocalCellCursor(bool bLocal) { pImpl->m_bKitLocalCellCursor = bLocal; }

bool SfxViewShell::isKitLocalCellCursor() const { return pImpl->m_bKitLocalCellCursor; }

bool SfxViewShell::acceptsViewCallback(COKitCallbackType eType) const
{
    return !ignoreCOKitViewCallback(eType, pImpl.get()) && pImpl->m_pCOKitViewCallback != nullptr;
}

void SfxViewShell::viewCallback(COKitCallbackType eType, const OString& pPayload) const
{
    if (ignoreCOKitViewCallback(eType, pImpl.get()))
        return;
    if (pImpl->m_pCOKitViewCallback)
        pImpl->m_pCOKitViewCallback->viewCallback(eType, pPayload);
    else
        SAL_INFO(
            "sfx.view",
            "SfxViewShell::viewCallback no callback set! Dropped payload of type "
            << kitCallbackTypeToString(eType) << ": [" << pPayload << ']');
}

void SfxViewShell::sendHyperlinkClicked(const OUString& rURL, const OString& rPayload) const
{
    if (INetURLObject(rURL).IsExoticProtocol())
    {
        SAL_WARN("sfx.view", "SfxViewShell::sendHyperlinkClicked ignoring: " << rURL);
        return;
    }
    viewCallback(COKitCallbackType::HYPERLINK_CLICKED, rPayload);
}

void SfxViewShell::sendHyperlinkClicked(const OUString& rURL) const
{
    sendHyperlinkClicked(rURL, rURL.toUtf8());
}

void SfxViewShell::viewUpdatedCallback(COKitCallbackType eType) const
{
    if (ignoreCOKitViewCallback(eType, pImpl.get()))
        return;
    if (pImpl->m_pCOKitViewCallback)
        pImpl->m_pCOKitViewCallback->viewUpdatedCallback(eType);
    else
        SAL_INFO(
            "sfx.view",
            "SfxViewShell::viewUpdatedCallback no callback set! Dropped payload of type "
            << kitCallbackTypeToString(eType));
}

void SfxViewShell::viewUpdatedCallbackPerViewId(COKitCallbackType eType, int nViewId, int nSourceViewId) const
{
    if (ignoreCOKitViewCallback(eType, pImpl.get()))
        return;
    if (pImpl->m_pCOKitViewCallback)
        pImpl->m_pCOKitViewCallback->viewUpdatedCallbackPerViewId(eType, nViewId, nSourceViewId);
    else
        SAL_INFO(
            "sfx.view",
            "SfxViewShell::viewUpdatedCallbackPerViewId no callback set! Dropped payload of type "
            << kitCallbackTypeToString(eType));
}

void SfxViewShell::viewAddPendingInvalidateTiles()
{
    if (pImpl->m_pCOKitViewCallback)
        pImpl->m_pCOKitViewCallback->viewAddPendingInvalidateTiles();
    else
        SAL_INFO(
            "sfx.view",
            "SfxViewShell::viewAddPendingInvalidateTiles no callback set!");
}

void SfxViewShell::afterCallbackRegistered()
{
    KIT_INFO("sfx.view", "SfxViewShell::afterCallbackRegistered invoked");

    // SfxObjectShell::ModifyChanged broadcasts ModifiedStatus to all views, but only
    // when the modified flag actually changes. A view that registers after the document
    // was already modified missed that broadcast, so tell this view it is modified now.
    // A view that joins an unmodified document already starts unmodified, so it needs no
    // notification and we leave that state alone.
    if (SfxObjectShell* pObjShell = GetObjectShell(); pObjShell && pObjShell->IsModified())
        viewCallback(COKitCallbackType::STATE_CHANGED, KitHelper::makeModifiedStatusPayload(true));

    if (GetKitAccessibilityState())
    {
        KitDocumentFocusListener& rDocFocusListener = GetKitDocumentFocusListener();
        rDocFocusListener.notifyFocusedParagraphChanged();
    }
}

void SfxViewShell::flushPendingKitInvalidateTiles()
{
    // SfxViewShell itself does not delay any tile invalidations.
}

std::optional<OString> SfxViewShell::getKitPayload(COKitCallbackType eType, int /*nViewId*/) const
{
    // SfxViewShell itself currently doesn't handle any updated-payload types.
    SAL_WARN("sfx.view", "SfxViewShell::getKitPayload unhandled type " << kitCallbackTypeToString(eType));
    abort();
}

vcl::Window* SfxViewShell::GetEditWindowForActiveOLEObj() const
{
    vcl::Window* pEditWin = nullptr;
    SfxInPlaceClient* pIPClient = GetIPClient();
    if (pIPClient)
    {
        pEditWin = pIPClient->GetEditWin();
    }
    return pEditWin;
}

tools::Rectangle SfxViewShell::GetActiveOLEObjBoundingBox() const
{
    if (!GetIPClient())
        return tools::Rectangle();
    return KitChartHelper(const_cast<SfxViewShell*>(this)).GetChartBoundingBox();
}

::Color SfxViewShell::GetColorConfigColor(svtools::ColorConfigEntry eEntry) const
{
    SAL_WARN("sfx.view", "SfxViewShell::GetColorConfigColor not overridden!");
    svtools::ColorConfig aColorConfig;
    return aColorConfig.GetColorValue(eEntry).nColor;
}

void SfxViewShell::SetKitLanguageTag(const OUString& rBcp47LanguageTag)
{
    LanguageTag aTag(rBcp47LanguageTag, true);

    cpo::uno::Sequence<OUString> inst(officecfg::Setup::Office::InstalledLocales::get()->getElementNames());
    LanguageTag aFallbackTag = LanguageTag(getInstalledLocaleForSystemUILanguage(inst, /* bRequestInstallIfMissing */ false, rBcp47LanguageTag), true).makeFallback();

    // If we want de-CH, and the de localisation is available, we don't want to use de-DE as then
    // the magic in Translate::get() won't turn ess-zet into double s.
    if (rBcp47LanguageTag == "de-CH")
        maKitLanguageTag = std::move(aTag);
    else
        maKitLanguageTag = std::move(aFallbackTag);
}

KitDocumentFocusListener& SfxViewShell::GetKitDocumentFocusListener()
{
    if (mpKitDocumentFocusListener)
        return *mpKitDocumentFocusListener;

    mpKitDocumentFocusListener = new KitDocumentFocusListener(this);
    return *mpKitDocumentFocusListener;
}

const KitDocumentFocusListener& SfxViewShell::GetKitDocumentFocusListener() const
{
    return const_cast<SfxViewShell*>(this)->GetKitDocumentFocusListener();
}

void SfxViewShell::SetKitAccessibilityState(bool bEnabled)
{
    if (bEnabled == mbLOKAccessibilityEnabled)
        return;
    mbLOKAccessibilityEnabled = bEnabled;

    KitDocumentFocusListener& rDocumentFocusListener = GetKitDocumentFocusListener();

    if (!pWindow)
        return;

    uno::Reference< accessibility::XAccessible > xAccessible =
        pWindow->GetAccessible();

    if (!xAccessible.is())
        return;

    if (mbLOKAccessibilityEnabled)
    {
        try
        {
            rDocumentFocusListener.attachRecursive(xAccessible);
        }
        catch (const cpo::uno::Exception&)
        {
            KIT_WARN("kit.a11y",
                     "Exception caught processing KitDocumentFocusListener::attachRecursive");
        }
    }
    else
    {
        try
        {
            rDocumentFocusListener.detachAll();
        }
        catch (const cpo::uno::Exception&)
        {
            KIT_WARN("kit.a11y",
                     "Exception caught processing KitDocumentFocusListener::detachAll");
        }
    }
}

void SfxViewShell::SetKitColorPreviewState(bool bEnabled)
{
    mbLOKColorPreviewEnabled = bEnabled;
}

void SfxViewShell::SetKitLocale(const OUString& rBcp47LanguageTag)
{
    maKitLocale = LanguageTag(rBcp47LanguageTag, true).makeFallback();
    if (this == Current())
    {
        // update the current COKit language and locale for the dialog tunneling
        comphelper::COKit::setLanguageTag(GetKitLanguageTag());
        comphelper::COKit::setLocale(GetKitLocale());
    }
    mpCalendar = std::make_unique<CalendarWrapper>(::comphelper::getProcessComponentContext());
    mpCalendar->loadDefaultCalendar(GetKitLocale().getLocale());
}

CalendarWrapper& SfxViewShell::GetKitCalendar()
{
    if (!mpCalendar)
    {
        mpCalendar = std::make_unique<CalendarWrapper>(::comphelper::getProcessComponentContext());
        mpCalendar->loadDefaultCalendar( GetKitLocale().getLocale() );
    }

    return *mpCalendar;
}

void SfxViewShell::NotifyCursor(SfxViewShell* /*pViewShell*/) const
{
}

void SfxViewShell::setTiledSearching(bool bTiledSearching)
{
    pImpl->m_bTiledSearching = bTiledSearching;
}

int SfxViewShell::getPart() const
{
    return 0;
}

OString SfxViewShell::getPartId() const
{
    return OString::number(getPart());
}

int SfxViewShell::getEditMode() const
{
    return 0;
}

ViewShellId SfxViewShell::GetViewShellId() const
{
    return pImpl->m_nViewShellId;
}

ViewShellDocId SfxViewShell::GetDocId() const
{
    assert(pImpl->m_nDocId >= ViewShellDocId(0) && "m_nDocId should have been initialized, but it is invalid.");
    return pImpl->m_nDocId;
}

void SfxViewShell::notifyInvalidation(tools::Rectangle const* pRect) const
{
    KitHelper::notifyInvalidation(this, pRect);
}

void SfxViewShell::notifyCursorInvalidation(tools::Rectangle const* pRect, bool bControlEvent, int windowID) const
{
    KitHelper::notifyCursorInvalidation(this, pRect, bControlEvent, windowID);
}

void SfxViewShell::NotifyOtherViews(COKitCallbackType eType, const OString& rKey, const OString& rPayload)
{
    KitHelper::notifyOtherViews(this, eType, rKey, rPayload);
}

void SfxViewShell::NotifyOtherView(OutlinerViewShell* pOther, COKitCallbackType eType, const OString& rKey, const OString& rPayload)
{
    auto pOtherShell = dynamic_cast<SfxViewShell*>(pOther);
    if (!pOtherShell)
        return;

    KitHelper::notifyOtherView(*this, pOtherShell, eType, rKey, rPayload);
}

void SfxViewShell::dumpAsXml(xmlTextWriterPtr pWriter) const
{
    (void)xmlTextWriterStartElement(pWriter, BAD_CAST("SfxViewShell"));
    (void)xmlTextWriterWriteFormatAttribute(pWriter, BAD_CAST("ptr"), "%p", this);
    (void)xmlTextWriterWriteAttribute(pWriter, BAD_CAST("id"), BAD_CAST(OString::number(static_cast<sal_Int32>(GetViewShellId())).getStr()));
    (void)xmlTextWriterEndElement(pWriter);
}

bool SfxViewShell::KeyInput( const KeyEvent &rKeyEvent )

/*  [Description]

    This Method executes the KeyEvent 'rKeyEvent' of the Keys (Accelerator)
    configured either direct or indirect (for example by the Application)
    in the SfxViewShell.

    [Return value]

    bool                    TRUE
                            The Key (Accelerator) is configured and the
                            associated Handler was called

                            FALSE
                            The Key (Accelerator) is not configured and
                            subsequently no Handler was called

    [Cross-reference]

    <SfxApplication::KeyInput(const KeyEvent&)>
*/
{
    return ExecKey_Impl(rKeyEvent);
}

bool SfxViewShell::GlobalKeyInput_Impl( const KeyEvent &rKeyEvent )
{
    return ExecKey_Impl(rKeyEvent);
}


void SfxViewShell::ShowCursor( bool /*bOn*/ )

/*  [Description]

    Subclasses must override this Method so that SFx can switch the
    Cursor on and off, for example while a <SfxProgress> is running.
*/

{
}


void SfxViewShell::ResetAllClients_Impl( SfxInPlaceClient const *pIP )
{

    std::vector< SfxInPlaceClient* >& rClients = pImpl->GetIPClients_Impl();
    if ( rClients.empty() )
        return;

    for (SfxInPlaceClient* pIPClient : rClients)
    {
        if( pIPClient != pIP )
            pIPClient->ResetObject();
    }
}


void SfxViewShell::DisconnectAllClients()
{
    std::vector< SfxInPlaceClient* >& rClients = pImpl->GetIPClients_Impl();
    if ( rClients.empty() )
        return;

    for ( size_t n = 0; n < rClients.size(); )
        // clients will remove themselves from the list
        delete rClients.at( n );
}


void SfxViewShell::QueryObjAreaPixel( tools::Rectangle& ) const
{
}


void SfxViewShell::VisAreaChanged()
{
    std::vector< SfxInPlaceClient* >& rClients = pImpl->GetIPClients_Impl();
    if ( rClients.empty() )
        return;

    for (SfxInPlaceClient* pIPClient : rClients)
    {
        if ( pIPClient->IsObjectInPlaceActive() )
            // client is active, notify client that the VisArea might have changed
            pIPClient->VisAreaChanged();
    }
}


void SfxViewShell::CheckIPClient_Impl(
        SfxInPlaceClient const *const pIPClient, const tools::Rectangle& rVisArea)
{
    if ( GetObjectShell()->IsInClose() )
        return;

    bool bAlwaysActive =
        ( ( pIPClient->GetObjectMiscStatus() & embed::EmbedMisc::EMBED_ACTIVATEIMMEDIATELY ) != 0 );
    bool bActiveWhenVisible =
        ( pIPClient->GetObjectMiscStatus() & embed::EmbedMisc::MS_EMBED_ACTIVATEWHENVISIBLE ) != 0;

    // this method is called when a client is created
    if (pIPClient->IsObjectInPlaceActive())
        return;

    // object in client is currently not active
    // check if the object wants to be activated always or when it becomes at least partially visible
    // TODO/LATER: maybe we should use the scaled area instead of the ObjArea?!
    if (bAlwaysActive || (bActiveWhenVisible && rVisArea.Overlaps(pIPClient->GetObjArea())))
    {
        try
        {
            pIPClient->GetObject()->changeState( embed::EmbedStates::INPLACE_ACTIVE );
        }
        catch (const cpo::uno::Exception&)
        {
            TOOLS_WARN_EXCEPTION("sfx.view", "SfxViewShell::CheckIPClient_Impl");
        }
    }
}

SfxObjectShell* SfxViewShell::GetObjectShell()
{
    return rFrame.GetObjectShell();
}

Reference< XModel > SfxViewShell::GetCurrentDocument() const
{
    Reference< XModel > xDocument;

    const SfxObjectShell* pDocShell( const_cast< SfxViewShell* >( this )->GetObjectShell() );
    OSL_ENSURE( pDocShell, "SfxViewFrame::GetCurrentDocument: no DocShell!?" );
    if ( pDocShell )
        xDocument = pDocShell->GetModel();
    return xDocument;
}


void SfxViewShell::SetCurrentDocument() const
{
    uno::Reference< frame::XModel > xDocument( GetCurrentDocument() );
    if ( xDocument.is() )
        SfxObjectShell::SetCurrentComponent( xDocument );
}


const Size& SfxViewShell::GetMargin() const
{
    return pImpl->aMargin;
}


void SfxViewShell::SetMargin( const Size& rSize )
{
    // the default margin was verified using www.apple.com !!
    Size aMargin = rSize;
    if ( aMargin.Width() == -1 )
        aMargin.setWidth( DEFAULT_MARGIN_WIDTH );
    if ( aMargin.Height() == -1 )
        aMargin.setHeight( DEFAULT_MARGIN_HEIGHT );

    if ( aMargin != pImpl->aMargin )
    {
        pImpl->aMargin = aMargin;
        MarginChanged();
    }
}

void SfxViewShell::MarginChanged()
{
}

void SfxViewShell::JumpToMark( const OUString& rMark )
{
    SfxStringItem aMarkItem( SID_JUMPTOMARK, rMark );
    GetViewFrame().GetDispatcher()->ExecuteList(
        SID_JUMPTOMARK,
        SfxCallMode::SYNCHRON,
        { &aMarkItem });
}

void SfxViewShell::SetController( SfxBaseController* pController )
{
    pImpl->m_pController = pController;

    // there should be no old listener, but if there is one, it should be disconnected
    if (  pImpl->xClipboardListener.is() )
        pImpl->xClipboardListener->DisconnectViewShell();

    pImpl->xClipboardListener = new SfxClipboardChangeListener( this, GetClipboardNotifier() );
}

Reference < XController > SfxViewShell::GetController() const
{
    return pImpl->m_pController;
}

SfxBaseController* SfxViewShell::GetBaseController_Impl() const
{
    return pImpl->m_pController.get();
}

void SfxViewShell::AddContextMenuInterceptor_Impl( const uno::Reference< ui::XContextMenuInterceptor >& xInterceptor )
{
    std::unique_lock g(pImpl->aMutex);
    pImpl->aInterceptorContainer.addInterface( g, xInterceptor );
}

void SfxViewShell::RemoveContextMenuInterceptor_Impl( const uno::Reference< ui::XContextMenuInterceptor >& xInterceptor )
{
    std::unique_lock g(pImpl->aMutex);
    pImpl->aInterceptorContainer.removeInterface( g, xInterceptor );
}

bool SfxViewShell::TryContextMenuInterception(const rtl::Reference<VCLXPopupMenu>& rIn,
                                              const OUString& rMenuIdentifier,
                                              rtl::Reference<VCLXPopupMenu>& rOut,
                                              ui::ContextMenuExecuteEvent aEvent)
{
    rOut.clear();
    bool bModified = false;

    // create container from menu
    aEvent.ActionTriggerContainer = ::framework::ActionTriggerHelper::CreateActionTriggerContainerFromMenu(
        rIn, &rMenuIdentifier);

    // get selection from controller
    aEvent.Selection.set( GetController(), uno::UNO_QUERY );

    // call interceptors
    std::unique_lock g(pImpl->aMutex);
    std::vector<uno::Reference< ui::XContextMenuInterceptor>> aInterceptors =
        pImpl->aInterceptorContainer.getElements(g);
    g.unlock();
    for (const auto & rListener : aInterceptors )
    {
        try
        {
            ui::ContextMenuInterceptorAction eAction;
            {
                SolarMutexReleaser rel;
                eAction = rListener->notifyContextMenuExecute( aEvent );
            }
            switch ( eAction )
            {
                case ui::ContextMenuInterceptorAction_CANCELLED :
                    // interceptor does not want execution
                    return false;
                case ui::ContextMenuInterceptorAction_EXECUTE_MODIFIED :
                    // interceptor wants his modified menu to be executed
                    bModified = true;
                    break;
                case ui::ContextMenuInterceptorAction_CONTINUE_MODIFIED :
                    // interceptor has modified menu, but allows for calling other interceptors
                    bModified = true;
                    continue;
                case ui::ContextMenuInterceptorAction_IGNORED :
                    // interceptor is indifferent
                    continue;
                default:
                    OSL_FAIL("Wrong return value of ContextMenuInterceptor!");
                    continue;
            }
        }
        catch (...)
        {
            g.lock();
            pImpl->aInterceptorContainer.removeInterface(g, rListener);
            g.unlock();
        }

        break;
    }

    if (bModified)
    {
        // container was modified, create a new menu out of it
        rOut = new VCLXPopupMenu();
        ::framework::ActionTriggerHelper::CreateMenuFromActionTriggerContainer(rOut, aEvent.ActionTriggerContainer);
    }

    return true;
}

bool SfxViewShell::TryContextMenuInterception(const rtl::Reference<VCLXPopupMenu>& rPopupMenu,
                                              const OUString& rMenuIdentifier, css::ui::ContextMenuExecuteEvent aEvent)
{
    bool bModified = false;

    // create container from menu
    aEvent.ActionTriggerContainer = ::framework::ActionTriggerHelper::CreateActionTriggerContainerFromMenu(
        rPopupMenu, &rMenuIdentifier);

    // get selection from controller
    aEvent.Selection = cpo::uno::Reference< cpo::view::XSelectionSupplier >( GetController(), cpo::uno::UNO_QUERY );

    // call interceptors
    std::unique_lock g(pImpl->aMutex);
    std::vector<uno::Reference< ui::XContextMenuInterceptor>> aInterceptors =
        pImpl->aInterceptorContainer.getElements(g);
    g.unlock();
    for (const auto & rListener : aInterceptors )
    {
        try
        {
            css::ui::ContextMenuInterceptorAction eAction;
            {
                SolarMutexReleaser rel;
                eAction = rListener->notifyContextMenuExecute( aEvent );
            }
            switch ( eAction )
            {
                case css::ui::ContextMenuInterceptorAction_CANCELLED:
                    // interceptor does not want execution
                    return false;
                case css::ui::ContextMenuInterceptorAction_EXECUTE_MODIFIED:
                    // interceptor wants his modified menu to be executed
                    bModified = true;
                    break;
                case css::ui::ContextMenuInterceptorAction_CONTINUE_MODIFIED:
                    // interceptor has modified menu, but allows for calling other interceptors
                    bModified = true;
                    continue;
                case css::ui::ContextMenuInterceptorAction_IGNORED:
                    // interceptor is indifferent
                    continue;
                default:
                    SAL_WARN( "sfx.view", "Wrong return value of ContextMenuInterceptor!" );
                    continue;
            }
        }
        catch (...)
        {
            g.lock();
            pImpl->aInterceptorContainer.removeInterface(g, rListener);
            g.unlock();
        }

        break;
    }

    if ( bModified )
    {
        rPopupMenu->clear();
        ::framework::ActionTriggerHelper::CreateMenuFromActionTriggerContainer(rPopupMenu, aEvent.ActionTriggerContainer);
    }

    return true;
}

bool SfxViewShell::Escape()
{
    return GetViewFrame().GetBindings().Execute(SID_TERMINATE_INPLACEACTIVATION).is();
}

Reference< view::XRenderable > SfxViewShell::GetRenderable()
{
    Reference< view::XRenderable >xRender;
    SfxObjectShell* pObj = GetObjectShell();
    if( pObj )
    {
        Reference< frame::XModel > xModel( pObj->GetModel() );
        if( xModel.is() )
            xRender.set( xModel, UNO_QUERY );
    }
    return xRender;
}

void SfxViewShell::notifyWindow(vcl::KitWindowId nDialogId, const OUString& rAction, const std::vector<vcl::KitPayloadItem>& rPayload) const
{
    KitHelper::notifyWindow(this, nDialogId, rAction, rPayload);
}

OString SfxViewShell::dumpNotifyState() const
{
    return OString("sfxviewsh: " +
                   OString::number(reinterpret_cast<sal_uInt64>(this), 16) +
                   " doc: " + OString::number(static_cast<sal_Int32>(static_cast<int>(GetDocId()))) +
                   " view: " +
                   OString::number(static_cast<sal_Int32>(GetViewShellId())));
}

uno::Reference< datatransfer::clipboard::XClipboardNotifier > SfxViewShell::GetClipboardNotifier() const
{
    uno::Reference< datatransfer::clipboard::XClipboardNotifier > xClipboardNotifier;
    xClipboardNotifier.set(GetViewFrame().GetWindow().GetClipboard(), uno::UNO_QUERY);
    return xClipboardNotifier;
}

void SfxViewShell::AddRemoveClipboardListener( const uno::Reference < datatransfer::clipboard::XClipboardListener >& rClp, bool bAdd )
{
    try
    {
        uno::Reference< datatransfer::clipboard::XClipboard > xClipboard(GetViewFrame().GetWindow().GetClipboard());
        if( xClipboard.is() )
        {
            uno::Reference< datatransfer::clipboard::XClipboardNotifier > xClpbrdNtfr( xClipboard, uno::UNO_QUERY );
            if( xClpbrdNtfr.is() )
            {
                if( bAdd )
                    xClpbrdNtfr->addClipboardListener( rClp );
                else
                    xClpbrdNtfr->removeClipboardListener( rClp );
            }
        }
    }
    catch (const cpo::uno::Exception&)
    {
    }
}

weld::Window* SfxViewShell::GetFrameWeld() const
{
    return pWindow ? pWindow->GetFrameWeld() : nullptr;
}

void SfxViewShell::setBlockedCommandList(const char* blockedCommandList)
{
    if(!mvLOKBlockedCommandList.empty())
        return;

    OUString BlockedListString(blockedCommandList, strlen(blockedCommandList), RTL_TEXTENCODING_UTF8);
    OUString command = BlockedListString.getToken(0, ' ');
    for (size_t i = 1; !command.isEmpty(); i++)
    {
        mvLOKBlockedCommandList.emplace(command);
        command = BlockedListString.getToken(i, ' ');
    }
}

void SfxViewShell::TakeKitViewSettings(const SfxViewShell& rViewShell)
{
    SetKitLanguageTag(rViewShell.GetKitLanguageTag().getBcp47());
    SetKitLocale(rViewShell.GetKitLocale().getBcp47());
    const std::pair<bool, OUString> aTimezone = rViewShell.GetKitTimezone();
    SetKitTimezone(aTimezone.first, aTimezone.second);
    SetKitReadOnlyView(rViewShell.IsKitReadOnlyView());
    SetAllowChangeComments(rViewShell.IsAllowChangeComments());
    SetAllowManageRedlines(rViewShell.IsAllowManageRedlines());
    mvLOKBlockedCommandList = rViewShell.mvLOKBlockedCommandList;
}

// The dispatcher finds a command by its name in any letter case.
static bool containsIgnoreAsciiCase(const std::unordered_set<OUString>& rList,
                                    std::u16string_view aCommand)
{
    return std::any_of(rList.begin(), rList.end(),
                       [aCommand](const OUString& rEntry)
                       { return rEntry.equalsIgnoreAsciiCase(aCommand); });
}

bool SfxViewShell::isBlockedCommand(const OUString & command) const
{
    return !getBlockedCommand(command).isEmpty();
}

OUString SfxViewShell::getBlockedCommand(const OUString& rCommand) const
{
    if (mvLOKBlockedCommandList.empty())
        return OUString();

    const sal_Int32 nArguments = rCommand.indexOf('?');
    if (nArguments >= 0)
    {
        const OUString aName = rCommand.copy(0, nArguments);
        if (containsIgnoreAsciiCase(mvLOKBlockedCommandList, aName))
            return aName;
    }
    if (containsIgnoreAsciiCase(mvLOKBlockedCommandList, rCommand))
        return rCommand;
    return OUString();
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
