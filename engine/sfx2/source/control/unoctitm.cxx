/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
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

#include <algorithm>
#include <config_java.h>

#include <tools/debug.hxx>
#include <svl/eitem.hxx>
#include <svl/intitem.hxx>
#include <svl/itempool.hxx>
#include <svl/itemset.hxx>
#include <svl/stritem.hxx>
#include <svl/visitem.hxx>
#include <tools/urlobj.hxx>
#include <com/sun/star/awt/FontDescriptor.hpp>
#include <com/sun/star/awt/Point.hpp>
#include <com/sun/star/awt/Size.hpp>
#include <com/sun/star/frame/XFrame.hpp>
#include <com/sun/star/frame/status/FontHeight.hpp>
#include <com/sun/star/frame/status/ItemStatus.hpp>
#include <com/sun/star/frame/status/ItemState.hpp>
#include <com/sun/star/frame/status/Template.hpp>
#include <com/sun/star/frame/DispatchResultState.hpp>
#include <com/sun/star/frame/status/Visibility.hpp>
#include <comphelper/processfactory.hxx>
#include <utility>
#include <vcl/fieldvalues.hxx>
#include <vcl/svapp.hxx>
#include <vcl/uitest/logger.hxx>
#include <boost/property_tree/json_parser.hpp>
#include <tools/json_writer.hxx>

#include <sfx2/app.hxx>
#include <unoctitm.hxx>
#include <sfx2/module.hxx>
#include <sfx2/viewfrm.hxx>
#include <sfx2/frame.hxx>
#include <sfx2/ctrlitem.hxx>
#include <sfx2/sfxuno.hxx>
#include <com/sun/star/util/URLTransformer.hpp>
#include <sfx2/bindings.hxx>
#include <sfx2/msgpool.hxx>
#include <sfx2/dispatch.hxx>
#include <sfx2/sfxsids.hrc>
#include <sfx2/request.hxx>
#include <sfx2/msg.hxx>
#include <sfx2/viewsh.hxx>
#include <slotserv.hxx>
#include <rtl/ustring.hxx>
#include <sfx2/kit/helper.hxx>
#include <sfx2/kit/unocommandlist.hxx>

#include <memory>
#include <string_view>

#include <sal/log.hxx>
#include <COKit/COKit.hxx>
#include <comphelper/kit.hxx>
#include <sfx2/kit/componenthelpers.hxx>
#include <comphelper/sequenceashashmap.hxx>
#include <comphelper/servicehelper.hxx>

#include <vcl/threadex.hxx>

#include <frozen/bits/defines.h>
#include <frozen/bits/elsa_std.h>
#include <frozen/unordered_map.h>

using namespace ::com::sun::star;
using namespace ::cpo::uno;
using namespace cpo::uno;
using namespace ::com::sun::star::util;

namespace {

enum URLTypeId
{
    URLType_BOOL,
    URLType_BYTE,
    URLType_SHORT,
    URLType_LONG,
    URLType_HYPER,
    URLType_STRING,
    URLType_FLOAT,
    URLType_DOUBLE,
    URLType_COUNT
};

}

const char* const URLTypeNames[URLType_COUNT] =
{
    "bool",
    "byte",
    "short",
    "long",
    "hyper",
    "string",
    "float",
    "double"
};

static void InterceptKitStateChangeEvent( sal_uInt16 nSID, SfxViewFrame* pViewFrame, const css::frame::FeatureStateEvent& aEvent, const SfxPoolItem* pState );

void SfxStatusDispatcher::ReleaseAll()
{
    css::lang::EventObject aObject;
    aObject.Source = getXWeak();
    std::unique_lock aGuard(maMutex);
    maListeners.disposeAndClear( aGuard, aObject );
}

void SfxStatusDispatcher::sendStatusChanged(const OUString& rURL, const css::frame::FeatureStateEvent& rEvent)
{
    std::unique_lock aGuard(maMutex);
    ::comphelper::OInterfaceContainerHelper4<css::frame::XStatusListener>* pContnr = maListeners.getContainer(aGuard, rURL);
    if (!pContnr)
        return;
    pContnr->forEach(aGuard,
        [&rEvent](const cpo::uno::Reference<css::frame::XStatusListener>& xListener)
        {
            xListener->statusChanged(rEvent);
        }
    );
}

void SfxStatusDispatcher::dispatch( const css::util::URL&, const cpo::uno::Sequence< css::beans::PropertyValue >& )
{
}

void SfxStatusDispatcher::dispatchWithNotification(
    const css::util::URL&,
    const cpo::uno::Sequence< css::beans::PropertyValue >&,
    const cpo::uno::Reference< css::frame::XDispatchResultListener >& )
{
}

SfxStatusDispatcher::SfxStatusDispatcher()
{
}

void SfxStatusDispatcher::addStatusListener(const cpo::uno::Reference< css::frame::XStatusListener > & aListener, const css::util::URL& aURL)
{
    {
        std::unique_lock aGuard(maMutex);
        maListeners.addInterface( aGuard, aURL.Complete, aListener );
    }
    if ( aURL.Complete == ".uno:LifeTime" )
    {
        css::frame::FeatureStateEvent aEvent;
        aEvent.FeatureURL = aURL;
        aEvent.Source = static_cast<css::frame::XDispatch*>(this);
        aEvent.IsEnabled = true;
        aEvent.Requery = false;
        aListener->statusChanged( aEvent );
    }
}

void SfxStatusDispatcher::removeStatusListener( const cpo::uno::Reference< css::frame::XStatusListener > & aListener, const css::util::URL& aURL )
{
    std::unique_lock aGuard(maMutex);
    maListeners.removeInterface( aGuard, aURL.Complete, aListener );
}


SfxOfficeDispatch::SfxOfficeDispatch( SfxBindings& rBindings, SfxDispatcher* pDispat, const SfxSlot* pSlot, const css::util::URL& rURL )
    : pImpl( new SfxDispatchController_Impl( this, &rBindings, pDispat, pSlot, rURL ))
{
    // pImpl is an adapter that shows a css::frame::XDispatch-Interface to the outside and uses a SfxControllerItem to monitor a state

}

SfxOfficeDispatch::SfxOfficeDispatch( SfxDispatcher* pDispat, const SfxSlot* pSlot, const css::util::URL& rURL )
    : pImpl( new SfxDispatchController_Impl( this, nullptr, pDispat, pSlot, rURL ))
{
    // pImpl is an adapter that shows a css::frame::XDispatch-Interface to the outside and uses a SfxControllerItem to monitor a state
}

SfxOfficeDispatch::~SfxOfficeDispatch()
{
    if ( pImpl )
    {
        // when dispatch object is released, destroy its connection to this object and destroy it
        pImpl->UnBindController();

        // Ensure that SfxDispatchController_Impl is deleted while the solar mutex is locked, since
        // that derives from SfxListener.
        SolarMutexGuard aGuard;
        pImpl.reset();
    }
}

void SfxOfficeDispatch::dispatch( const css::util::URL& aURL, const cpo::uno::Sequence< css::beans::PropertyValue >& aArgs )
{
    // ControllerItem is the Impl class
    if ( pImpl )
    {
        comphelper::SequenceAsHashMap aDescriptor(aArgs);
        bool bOnMainThread = aDescriptor.getUnpackedValueOrDefault(u"OnMainThread"_ustr, false);
        if (bOnMainThread)
        {
            // Make sure that we own the solar mutex, otherwise later
            // vcl::SolarThreadExecutor::execute() will release the solar mutex, even if it's owned by
            // another thread, leading to an std::abort() at the end.
            SolarMutexGuard aGuard;
            vcl::solarthread::syncExecute([this, &aURL, &aArgs]() {
                pImpl->dispatch(aURL, aArgs,
                                cpo::uno::Reference<css::frame::XDispatchResultListener>());
            });
        }
        else
        {
            pImpl->dispatch(aURL, aArgs,
                            cpo::uno::Reference<css::frame::XDispatchResultListener>());
        }
    }
}

void SfxOfficeDispatch::dispatchWithNotification( const css::util::URL& aURL,
        const cpo::uno::Sequence< css::beans::PropertyValue >& aArgs,
        const cpo::uno::Reference< css::frame::XDispatchResultListener >& rListener )
{
    // ControllerItem is the Impl class
    if ( pImpl )
    {
        pImpl->dispatch( aURL, aArgs, rListener );
    }
}

void SfxOfficeDispatch::addStatusListener(const cpo::uno::Reference< css::frame::XStatusListener > & aListener, const css::util::URL& aURL)
{
    {
        std::unique_lock aGuard(maMutex);
        maListeners.addInterface( aGuard, aURL.Complete, aListener );
    }
    if ( pImpl )
    {
        // ControllerItem is the Impl class
        pImpl->addStatusListener( aListener, aURL );
    }
}

SfxDispatcher* SfxOfficeDispatch::GetDispatcher_Impl()
{
    return pImpl->GetDispatcher();
}

sal_uInt16 SfxOfficeDispatch::GetId() const
{
    return pImpl ? pImpl->GetId() : 0;
}

void SfxOfficeDispatch::SetFrame(const cpo::uno::Reference< css::frame::XFrame >& xFrame)
{
    if ( pImpl )
        pImpl->SetFrame( xFrame );
}

void SfxOfficeDispatch::SetMasterUnoCommand( bool bSet )
{
    if ( pImpl )
        pImpl->setMasterSlaveCommand( bSet );
}

// Determine if URL contains a master/slave command which must be handled a little bit different
bool SfxOfficeDispatch::IsMasterUnoCommand( const css::util::URL& aURL )
{
    return aURL.Protocol == ".uno:" && ( aURL.Path.indexOf( '.' ) > 0 );
}

OUString SfxOfficeDispatch::GetMasterUnoCommand( const css::util::URL& aURL )
{
    OUString aMasterCommand;
    if ( IsMasterUnoCommand( aURL ))
    {
        sal_Int32 nIndex = aURL.Path.indexOf( '.' );
        if ( nIndex > 0 )
            aMasterCommand = aURL.Path.copy( 0, nIndex );
    }

    return aMasterCommand;
}

SfxDispatchController_Impl::SfxDispatchController_Impl(
    SfxOfficeDispatch*                 pDisp,
    SfxBindings*                       pBind,
    SfxDispatcher*                     pDispat,
    const SfxSlot*                     pSlot,
    css::util::URL               aURL )
    : aDispatchURL(std::move( aURL ))
    , pDispatcher( pDispat )
    , pBindings( pBind )
    , pLastState( nullptr )
    , pDispatch( pDisp )
    , bMasterSlave( false )
    , bVisible( true )
{
    sal_uInt16 nSlot = pSlot->GetSlotId();
    SetId( nSlot );
    if ( pBindings )
    {
        // Bind immediately to enable the cache to recycle dispatches when asked for the same command
        pBindings->ENTERREGISTRATIONS();
        BindInternal_Impl( nSlot, pBindings );
        pBindings->LEAVEREGISTRATIONS();
    }
    assert(pDispatcher);
    assert(SfxApplication::Get()->GetAppDispatcher_Impl() == pDispatcher
        || pDispatcher->GetFrame() != nullptr);
    if (pDispatcher->GetFrame())
    {
        StartListening(*pDispatcher->GetFrame());
    }
    else
    {
        StartListening(*SfxApplication::Get());
    }
}

void SfxDispatchController_Impl::Notify(SfxBroadcaster& rBC, SfxHint const& rHint)
{
    if (rHint.GetId() == SfxHintId::Dying)
    {   // both pBindings and pDispatcher are dead if SfxViewFrame is dead
        pBindings = nullptr;
        pDispatcher = nullptr;
        EndListening(rBC);
    }
}

SfxDispatchController_Impl::~SfxDispatchController_Impl()
{
    if ( pLastState && !IsInvalidItem( pLastState ) )
        delete pLastState;

    if ( pDispatch )
    {
        // disconnect
        pDispatch->pImpl = nullptr;

        // force all listeners to release the dispatch object
        pDispatch->ReleaseAll();
    }
}

void SfxDispatchController_Impl::SetFrame(const cpo::uno::Reference< css::frame::XFrame >& _xFrame)
{
    xFrame = _xFrame;
}

void SfxDispatchController_Impl::setMasterSlaveCommand( bool bSet )
{
    bMasterSlave = bSet;
}

void SfxDispatchController_Impl::UnBindController()
{
    pDispatch = nullptr;
    if ( IsBound() )
    {
        GetBindings().ENTERREGISTRATIONS();
        SfxControllerItem::UnBind();
        GetBindings().LEAVEREGISTRATIONS();
    }
}

namespace
{
bool isCallerOnlyArgument(std::u16string_view rName)
{
    return rName == u"Referer" || rName == u"MacroExecutionMode" || rName == u"UpdateDocMode"
           || rName == u"DocumentBaseURL" || rName == u"SalvagedFile";
}
}

void SfxDispatchController_Impl::addParametersToArgs( const css::util::URL& aURL, cpo::uno::Sequence< css::beans::PropertyValue >& rArgs )
{
    // Extract the parameter from the URL and put them into the property value sequence
    sal_Int32 nQueryIndex = aURL.Complete.indexOf( '?' );
    if ( nQueryIndex <= 0 )
        return;

    OUString aParamString( aURL.Complete.copy( nQueryIndex+1 ));
    sal_Int32 nIndex = 0;
    do
    {
        OUString aToken = aParamString.getToken( 0, '&', nIndex );

        sal_Int32 nParmIndex = 0;
        OUString aParamType;
        OUString aParamName = aToken.getToken( 0, '=', nParmIndex );
        OUString aValue     = aToken.getToken( 0, '=', nParmIndex );

        if ( !aParamName.isEmpty() )
        {
            nParmIndex = 0;
            aToken = aParamName;
            aParamName = aToken.getToken( 0, ':', nParmIndex );
            aParamType = aToken.getToken( 0, ':', nParmIndex );
        }

        if (isCallerOnlyArgument(aParamName))
            continue;

        sal_Int32 nLen = rArgs.getLength();
        rArgs.realloc( nLen+1 );
        auto pArgs = rArgs.getArray();
        pArgs[nLen].Name = aParamName;

        if ( aParamType.isEmpty() )
        {
            // Default: LONG
            pArgs[nLen].Value <<= aValue.toInt32();
        }
        else if ( aParamType.equalsAsciiL( URLTypeNames[URLType_BOOL], 4 ))
        {
            // bool support
            pArgs[nLen].Value <<= aValue.toBoolean();
        }
        else if ( aParamType.equalsAsciiL( URLTypeNames[URLType_BYTE], 4 ))
        {
            // sal_uInt8 support
            pArgs[nLen].Value <<= sal_Int8( aValue.toInt32() );
        }
        else if ( aParamType.equalsAsciiL( URLTypeNames[URLType_LONG], 4 ))
        {
            // LONG support
            pArgs[nLen].Value <<= aValue.toInt32();
        }
        else if ( aParamType.equalsAsciiL( URLTypeNames[URLType_SHORT], 5 ))
        {
            // SHORT support
            pArgs[nLen].Value <<= sal_Int16( aValue.toInt32() );
        }
        else if ( aParamType.equalsAsciiL( URLTypeNames[URLType_HYPER], 5 ))
        {
            // HYPER support
            pArgs[nLen].Value <<= aValue.toInt64();
        }
        else if ( aParamType.equalsAsciiL( URLTypeNames[URLType_FLOAT], 5 ))
        {
            // FLOAT support
            pArgs[nLen].Value <<= aValue.toFloat();
        }
        else if ( aParamType.equalsAsciiL( URLTypeNames[URLType_STRING], 6 ))
        {
            // STRING support
            pArgs[nLen].Value <<= INetURLObject::decode( aValue, INetURLObject::DecodeMechanism::WithCharset );
        }
        else if ( aParamType.equalsAsciiL( URLTypeNames[URLType_DOUBLE], 6))
        {
            // DOUBLE support
            pArgs[nLen].Value <<= aValue.toDouble();
        }
    }
    while ( nIndex >= 0 );
}

MapUnit SfxDispatchController_Impl::GetCoreMetric( SfxItemPool const & rPool, sal_uInt16 nSlotId )
{
    sal_uInt16 nWhich = rPool.GetWhichIDFromSlotID( nSlotId );
    return rPool.GetMetric( nWhich );
}

OUString SfxDispatchController_Impl::getSlaveCommand( const css::util::URL& rURL )
{
    OUString   aSlaveCommand;
    sal_Int32       nIndex = rURL.Path.indexOf( '.' );
    if (( nIndex > 0 ) && ( nIndex < rURL.Path.getLength() ))
        aSlaveCommand = rURL.Path.copy( nIndex+1 );
    return aSlaveCommand;
}

namespace {

OUString parseArguments(std::u16string_view rAction,
                              const cpo::uno::Sequence<css::beans::PropertyValue>& rArgs)
{
    OUStringBuffer aBuffer(rAction);

    if (rArgs.hasElements())
    {
        aBuffer.append(" {");
        for (const css::beans::PropertyValue& rProp : rArgs)
        {
            OUString aTypeName = rProp.Value.getValueTypeName();

            if (aTypeName == "long" || aTypeName == "short")
            {
                sal_Int32 nValue = 0;
                rProp.Value >>= nValue;
                aBuffer.append("\"" + rProp.Name + "\": " + OUString::number(nValue) + ", ");
            }
            else if (aTypeName == "unsigned long")
            {
                sal_uInt32 nValue = 0;
                rProp.Value >>= nValue;
                aBuffer.append("\"" + rProp.Name + "\": " + OUString::number(nValue) + ", ");
            }
            else if (aTypeName == "boolean")
            {
                bool bValue = false;
                rProp.Value >>= bValue;
                aBuffer.append("\"" + rProp.Name + "\": ");
                if (bValue)
                    aBuffer.append("True, ");
                else
                    aBuffer.append("False, ");
            }
        }
        aBuffer.append("}");
    }

    return aBuffer.makeStringAndClear();
}

void collectUIInformation(const util::URL& rURL, const cpo::uno::Sequence< css::beans::PropertyValue >& rArgs)
{
    static const char* pFile = std::getenv("LO_COLLECT_UIINFO");
    if (!pFile)
        return;

    UITestLogger::getInstance().log(parseArguments(Concat2View("Send UNO Command (\"" + rURL.Complete + "\") "), rArgs));
}

}

void SfxDispatchController_Impl::dispatch( const css::util::URL& aURL,
        const cpo::uno::Sequence< css::beans::PropertyValue >& aArgs,
        const cpo::uno::Reference< css::frame::XDispatchResultListener >& rListener )
{
    collectUIInformation(aURL, aArgs);

    SolarMutexGuard aGuard;

    if (comphelper::COKit::isActive())
    {
        // The reported command is the listed entry that blocks this one.
        const SfxViewShell* pViewShell = SfxViewShell::Current();
        const OUString aBlockedCommand
            = pViewShell ? pViewShell->getBlockedCommand(aURL.Complete) : OUString();
        if (!aBlockedCommand.isEmpty())
        {
            tools::JsonWriter aTree;
            aTree.put("code", "");
            aTree.put("kind", "BlockedCommand");
            aTree.put("cmd", aBlockedCommand);
            aTree.put("message", "Blocked feature");
            aTree.put("viewID", pViewShell->GetViewShellId().get());

            pViewShell->viewCallback(COKitCallbackType::COMMAND_BLOCKED, aTree.finishAndGetAsOString());
            return;
        }
    }

    if (!pDispatch || aURL.Protocol != ".uno:" || aURL.Path != aDispatchURL.Path)
        return;

    if ( !pDispatcher && pBindings )
        pDispatcher = GetBindings().GetDispatcher_Impl();

    cpo::uno::Sequence< css::beans::PropertyValue > lNewArgs;
    sal_Int32 nCount = aArgs.getLength();

    // Support for URL based arguments
    INetURLObject aURLObj( aURL.Complete );
    if ( aURLObj.HasParam() )
        addParametersToArgs( aURL, lNewArgs );

    // Try to find call mode and frame name inside given arguments...
    SfxCallMode nCall = SfxCallMode::SLOT;
    sal_Int32   nMarkArg = -1;

    // Filter arguments which shouldn't be part of the sequence property value
    sal_uInt16  nModifier(0);
    std::vector< css::beans::PropertyValue > aAddArgs;
    for( sal_Int32 n=0; n<nCount; n++ )
    {
        const css::beans::PropertyValue& rProp = aArgs[n];
        if( rProp.Name == "SynchronMode" )
        {
            bool    bTemp;
            if( rProp.Value >>= bTemp )
                nCall = bTemp ? SfxCallMode::SYNCHRON : SfxCallMode::ASYNCHRON;
        }
        else if( rProp.Name == "Bookmark" )
        {
            nMarkArg = n;
            aAddArgs.push_back( aArgs[n] );
        }
        else if( rProp.Name == "KeyModifier" )
            rProp.Value >>= nModifier;
        else
            aAddArgs.push_back( aArgs[n] );
    }

    // Add needed arguments to sequence property value
    sal_uInt32 nAddArgs = aAddArgs.size();
    if ( nAddArgs > 0 )
    {
        sal_uInt32 nIndex( lNewArgs.getLength() );

        lNewArgs.realloc( nIndex + nAddArgs );
        std::copy(aAddArgs.begin(), aAddArgs.end(), std::next(lNewArgs.getArray(), nIndex));
    }

    // Overwrite possible detected synchron argument, if real listener exists (currently no other way)
    if ( rListener.is() )
        nCall = SfxCallMode::SYNCHRON;

    if( GetId() == SID_JUMPTOMARK && nMarkArg == - 1 )
    {
        // we offer dispatches for SID_JUMPTOMARK if the URL points to a bookmark inside the document
        // so we must retrieve this as an argument from the parsed URL
        lNewArgs.realloc( lNewArgs.getLength()+1 );
        auto& el = lNewArgs.getArray()[lNewArgs.getLength()-1];
        el.Name = u"Bookmark"_ustr;
        el.Value <<= aURL.Mark;
    }

    cpo::uno::Reference< css::frame::XFrame > xFrameRef(xFrame.get(), cpo::uno::UNO_QUERY);
    if (! xFrameRef.is() && pDispatcher)
    {
        SfxViewFrame* pViewFrame = pDispatcher->GetFrame();
        if (pViewFrame)
            xFrameRef = pViewFrame->GetFrame().GetFrameInterface();
    }

    bool bSuccess = false;
    SfxPoolItemHolder aItem;
    MapUnit eMapUnit( MapUnit::Map100thMM );

    // Extra scope so that aInternalSet is destroyed before
    // rListener->dispatchFinished potentially calls
    // framework::Desktop::terminate -> SfxApplication::Deinitialize ->
    // ~CntItemPool:
    if (pDispatcher)
    {
        SfxAllItemSet aInternalSet( SfxGetpApp()->GetPool() );
        if (xFrameRef.is()) // an empty set is no problem ... but an empty frame reference can be a problem !
            aInternalSet.Put( SfxUnoFrameItem( SID_FILLFRAME, xFrameRef ) );

        SfxShell* pShell( nullptr );
        // #i102619# Retrieve metric from shell before execution - the shell could be destroyed after execution
        if ( pDispatcher->GetBindings() )
        {
            if ( !pDispatcher->IsLocked() )
            {
                const SfxSlot *pSlot = nullptr;
                if ( pDispatcher->GetShellAndSlot_Impl( GetId(), &pShell, &pSlot, false, false ) )
                {
                    if ( bMasterSlave )
                    {
                        // Extract slave command and add argument to the args list. Master slot MUST
                        // have an argument that has the same name as the master slot and type is SfxStringItem.
                        sal_Int32 nIndex = lNewArgs.getLength();
                        lNewArgs.realloc( nIndex+1 );
                        auto plNewArgs = lNewArgs.getArray();
                        plNewArgs[nIndex].Name   = pSlot->aUnoName;
                        plNewArgs[nIndex].Value  <<= SfxDispatchController_Impl::getSlaveCommand( aDispatchURL );
                    }

                    eMapUnit = GetCoreMetric( pShell->GetPool(), GetId() );
                    std::optional<SfxAllItemSet> xSet(pShell->GetPool());
                    TransformParameters(GetId(), lNewArgs, *xSet, pSlot);
                    if (xSet->Count())
                    {
                        // execute with arguments - call directly
                        aItem = pDispatcher->Execute(GetId(), nCall, &*xSet, &aInternalSet, nModifier);
                        if (aItem)
                        {
                            if (const SfxBoolItem* pBoolItem = dynamic_cast<const SfxBoolItem*>(aItem.getItem()))
                                bSuccess = pBoolItem->GetValue();
                            else if ( !IsDisabledItem(aItem.getItem()) )
                                bSuccess = true;  // all other types are true
                        }
                        // else bSuccess = false look to line 664 it is false
                    }
                    else
                    {
                        // Be sure to delete this before we send a dispatch
                        // request, which will destroy the current shell.
                        xSet.reset();

                        // execute using bindings, enables support for toggle/enum etc.
                        SfxRequest aReq( GetId(), nCall, pShell->GetPool() );
                        aReq.SetModifier( nModifier );
                        aReq.SetInternalArgs_Impl(aInternalSet);
                        pDispatcher->GetBindings()->Execute_Impl( aReq, pSlot, pShell );
                        aItem = aReq.GetReturnValue();
                        bSuccess = aReq.IsDone() || aItem;
                    }
                }
                else
                    SAL_INFO("sfx.control", "MacroPlayer: Unknown slot dispatched!");
            }
        }
        else
        {
            eMapUnit = GetCoreMetric( SfxGetpApp()->GetPool(), GetId() );
            // AppDispatcher
            SfxAllItemSet aSet( SfxGetpApp()->GetPool() );
            TransformParameters( GetId(), lNewArgs, aSet );

            if ( aSet.Count() )
                aItem = pDispatcher->Execute(GetId(), nCall, &aSet, &aInternalSet, nModifier);
            else
                // SfxRequests take empty sets as argument sets, GetArgs() returning non-zero!
                aItem = pDispatcher->Execute(GetId(), nCall, nullptr, &aInternalSet, nModifier);

            // no bindings, no invalidate ( usually done in SfxDispatcher::Call_Impl()! )
            if (SfxApplication* pApp = SfxApplication::Get())
            {
                SfxDispatcher* pAppDispat = pApp->GetAppDispatcher_Impl();
                if ( pAppDispat )
                {
                    SfxPoolItemHolder aResult;
                    SfxItemState eState(pDispatcher->QueryState(GetId(), aResult));
                    StateChangedAtToolBoxControl(GetId(), eState, aResult.getItem());
                }
            }

            bSuccess = aItem.is();
        }
    }

    if ( !rListener.is() )
        return;

    css::frame::DispatchResultEvent aEvent;
    if ( bSuccess )
        aEvent.State = css::frame::DispatchResultState::SUCCESS;
    else
        aEvent.State = css::frame::DispatchResultState::FAILURE;

    aEvent.Source = static_cast<css::frame::XDispatch*>(pDispatch);
    if ( bSuccess && aItem && !IsDisabledItem(aItem.getItem()) )
    {
        sal_uInt16 nSubId( 0 );
        if ( eMapUnit == MapUnit::MapTwip )
            nSubId |= CONVERT_TWIPS;
        aItem.getItem()->QueryValue( aEvent.Result, static_cast<sal_uInt8>(nSubId) );
    }

    rListener->dispatchFinished( aEvent );
}

SfxDispatcher* SfxDispatchController_Impl::GetDispatcher()
{
    if ( !pDispatcher && pBindings )
        pDispatcher = GetBindings().GetDispatcher_Impl();
    return pDispatcher;
}

void SfxDispatchController_Impl::addStatusListener(const cpo::uno::Reference< css::frame::XStatusListener > & aListener, const css::util::URL& aURL)
{
    SolarMutexGuard aGuard;
    if ( !pDispatch )
        return;

    // Use alternative QueryState call to have a valid UNO representation of the state.
    cpo::uno::Any aState;
    if ( !pDispatcher && pBindings )
        pDispatcher = GetBindings().GetDispatcher_Impl();
    SfxItemState eState = pDispatcher ? pDispatcher->QueryState( GetId(), aState ) : SfxItemState::INVALID;

    if ( eState == SfxItemState::INVALID )
    {
        // Use special uno struct to transport don't care state
        css::frame::status::ItemStatus aItemStatus;
        aItemStatus.State = css::frame::status::ItemState::DONT_CARE;
        aState <<= aItemStatus;
    }

    css::frame::FeatureStateEvent  aEvent;
    aEvent.FeatureURL = aURL;
    aEvent.Source     = static_cast<css::frame::XDispatch*>(pDispatch);
    aEvent.Requery    = false;
    if ( bVisible )
    {
        aEvent.IsEnabled  = eState != SfxItemState::DISABLED;
        aEvent.State      = std::move(aState);
    }
    else
    {
        css::frame::status::Visibility aVisibilityStatus;
        aVisibilityStatus.bVisible = false;

        // MBA: we might decide to *not* disable "invisible" slots, but this would be
        // a change that needs to adjust at least the testtool
        aEvent.IsEnabled           = false;
        aEvent.State               <<= aVisibilityStatus;
    }

    aListener->statusChanged( aEvent );
}

void SfxDispatchController_Impl::sendStatusChanged(const OUString& rURL, const css::frame::FeatureStateEvent& rEvent)
{
    pDispatch->sendStatusChanged(rURL, rEvent);
}

namespace
{
/// Whether a spreadsheet active in place in the view of the frame gives the state of the command
/// to the client: the commands go to the spreadsheet while it is active, except the ones of the
/// document as a whole.
bool stateGivenByInPlaceSpreadsheet(SfxViewFrame& rViewFrame, std::u16string_view rCommand)
{
    if (!comphelper::COKit::isActive() || !KitCalcHelper::AnyInPlaceView()
        || rCommand == u"ModifiedStatus" || rCommand == u"Save")
        return false;
    const SfxViewShell* pViewShell = rViewFrame.GetViewShell();
    return pViewShell && pViewShell->GetIPClient()
           && KitCalcHelper(pViewShell).GetCalcViewShell() != nullptr;
}
}

bool SfxDispatchController_Impl::IsStateGivenByInPlace() const
{
    return pDispatcher && pDispatcher->GetFrame()
           && stateGivenByInPlaceSpreadsheet(*pDispatcher->GetFrame(), aDispatchURL.Path);
}

void SfxDispatchController_Impl::StateChanged( sal_uInt16 nSID, SfxItemState eState, const SfxPoolItem* pState, SfxSlotServer const * pSlotServ )
{
    if ( !pDispatch )
        return;

    // Bindings instance notifies controller about a state change, listeners must be notified also
    // Don't cache visibility state changes as they are volatile. We need our real state to send it
    // to our controllers after visibility is set to true.
    bool bNotify = true;
    if ( pState && !IsInvalidItem( pState ) )
    {
        if ( auto pVisibilityItem = dynamic_cast< const SfxVisibilityItem *>( pState ) )
            bVisible = pVisibilityItem->GetValue();
        else
        {
            if (pLastState && !IsInvalidItem(pLastState))
            {
                bNotify = typeid(*pState) != typeid(*pLastState) || *pState != *pLastState;
                delete pLastState;
            }
            pLastState = !IsInvalidItem(pState) ? pState->Clone() : pState;
            bVisible = true;
        }
    }
    else
    {
        if ( pLastState && !IsInvalidItem( pLastState ) )
            delete pLastState;
        pLastState = pState;
    }

    if (mbResendKitState)
    {
        mbResendKitState = false;
        bNotify = true;
    }

    if (!bNotify)
        return;

    cpo::uno::Any aState;
    if ( ( eState >= SfxItemState::DEFAULT ) && pState && !IsInvalidItem( pState ) && !IsDisabledItem(pState) )
    {
        // Retrieve metric from pool to have correct sub ID when calling QueryValue
        sal_uInt16     nSubId( 0 );
        MapUnit eMapUnit( MapUnit::Map100thMM );

        // retrieve the core metric
        // it's enough to check the objectshell, the only shell that does not use the pool of the document
        // is SfxViewFrame, but it hasn't any metric parameters
        // TODO/LATER: what about the FormShell? Does it use any metric data?! Perhaps it should use the Pool of the document!
        if ( pSlotServ && pDispatcher )
        {
            if (SfxShell* pShell = pDispatcher->GetShell( pSlotServ->GetShellLevel() ))
                eMapUnit = GetCoreMetric( pShell->GetPool(), nSID );
        }

        if ( eMapUnit == MapUnit::MapTwip )
            nSubId |= CONVERT_TWIPS;

        pState->QueryValue( aState, static_cast<sal_uInt8>(nSubId) );
    }
    else if ( eState == SfxItemState::INVALID )
    {
        // Use special uno struct to transport don't care state
        css::frame::status::ItemStatus aItemStatus;
        aItemStatus.State = css::frame::status::ItemState::DONT_CARE;
        aState <<= aItemStatus;
    }

    css::frame::FeatureStateEvent aEvent;
    aEvent.FeatureURL = aDispatchURL;
    aEvent.Source = static_cast<css::frame::XDispatch*>(pDispatch);
    aEvent.IsEnabled = eState != SfxItemState::DISABLED;
    aEvent.Requery = false;
    aEvent.State = std::move(aState);

    // The view keeps following the states that a spreadsheet active in place gives, but does not
    // send them; it sends all its states again once the spreadsheet is left.
    if (pDispatcher && pDispatcher->GetFrame() && !IsStateGivenByInPlace())
    {
        InterceptKitStateChangeEvent(nSID, pDispatcher->GetFrame(), aEvent, pState);
    }

    const std::vector<OUString> aContainedTypes = pDispatch->getContainedTypes();
    for (const OUString& rName: aContainedTypes)
    {
        if (rName == aDispatchURL.Main || rName == aDispatchURL.Complete)
            sendStatusChanged(rName, aEvent);
    }
}

void SfxDispatchController_Impl::StateChangedAtToolBoxControl( sal_uInt16 nSID, SfxItemState eState, const SfxPoolItem* pState )
{
    StateChanged( nSID, eState, pState, nullptr );
}

namespace
{
using PayloadGetter_t = OString (*)(sal_uInt16, SfxViewFrame*, const css::frame::FeatureStateEvent&,
                                   const SfxPoolItem*);

OString IsActivePayload(sal_uInt16, SfxViewFrame*, const css::frame::FeatureStateEvent& aEvent,
                        const SfxPoolItem*)
{
    bool bTemp = false;
    aEvent.State >>= bTemp;
    return aEvent.FeatureURL.Complete.toUtf8() + "=" + OString::boolean(bTemp);
}

// Like IsActivePayload, but sends "disabled" for a disabled command. An enabled command whose
// state is not a boolean reads as not active.
OString IsActiveOrDisabledPayload(sal_uInt16 nSID, SfxViewFrame* pViewFrame,
                                  const css::frame::FeatureStateEvent& aEvent,
                                  const SfxPoolItem* pState)
{
    if (!aEvent.IsEnabled)
        return aEvent.FeatureURL.Complete.toUtf8() + "=disabled";
    return IsActivePayload(nSID, pViewFrame, aEvent, pState);
}

OString FontNamePayload(sal_uInt16, SfxViewFrame*, const css::frame::FeatureStateEvent& aEvent,
                        const SfxPoolItem*)
{
    css::awt::FontDescriptor aFontDesc;
    aEvent.State >>= aFontDesc;
    return aEvent.FeatureURL.Complete.toUtf8() + "=" + aFontDesc.Name.toUtf8();
}

OString FontHeightPayload(sal_uInt16, SfxViewFrame*, const css::frame::FeatureStateEvent& aEvent,
                          const SfxPoolItem*)
{
    css::frame::status::FontHeight aFontHeight;
    aEvent.State >>= aFontHeight;
    return aEvent.FeatureURL.Complete.toUtf8() + "=" + OString::number(aFontHeight.Height);
}

OString StyleApplyPayload(sal_uInt16, SfxViewFrame*, const css::frame::FeatureStateEvent& aEvent,
                          const SfxPoolItem*)
{
    css::frame::status::Template aTemplate;
    aEvent.State >>= aTemplate;
    return aEvent.FeatureURL.Complete.toUtf8() + "=" + aTemplate.StyleName.toUtf8();
}

OString ColorPayload(sal_uInt16, SfxViewFrame*, const css::frame::FeatureStateEvent& aEvent,
                     const SfxPoolItem*)
{
    sal_Int32 nColor = -1;
    aEvent.State >>= nColor;
    return aEvent.FeatureURL.Complete.toUtf8() + "=" + OString::number(nColor);
}

OString UndoRedoPayload(sal_uInt16, SfxViewFrame*, const css::frame::FeatureStateEvent& aEvent,
                        const SfxPoolItem* pState)
{
    if (aEvent.IsEnabled)
        if (auto pUndoConflict = dynamic_cast<const SfxUInt32Item*>(pState);
            !pUndoConflict || pUndoConflict->GetValue() == 0)
            return aEvent.FeatureURL.Complete.toUtf8() + "=enabled";
    return aEvent.FeatureURL.Complete.toUtf8() + "=disabled";
}

OString EnabledPayload(sal_uInt16, SfxViewFrame*, const css::frame::FeatureStateEvent& aEvent,
                       const SfxPoolItem*)
{
    return aEvent.FeatureURL.Complete.toUtf8()
           + (aEvent.IsEnabled ? std::string_view("=enabled") : std::string_view("=disabled"));
}

OString ParaDirectionPayload(sal_uInt16, SfxViewFrame*, const css::frame::FeatureStateEvent& aEvent,
                             const SfxPoolItem*)
{
    tools::JsonWriter aTree;
    bool bTemp = false;
    aEvent.State >>= bTemp;
    aTree.put("commandName", aEvent.FeatureURL.Complete);
    aTree.put("disabled", !aEvent.IsEnabled);
    aTree.put("state", bTemp ? std::string_view("true") : std::string_view("false"));
    return aTree.finishAndGetAsOString();
}

OString Int32Payload(sal_uInt16, SfxViewFrame*, const css::frame::FeatureStateEvent& aEvent,
                     const SfxPoolItem*)
{
    OStringBuffer aBuffer(aEvent.FeatureURL.Complete.toUtf8() + "=");
    if (sal_Int32 aInt32; aEvent.IsEnabled && (aEvent.State >>= aInt32))
        aBuffer.append(aInt32);
    return aBuffer.makeStringAndClear();
}

// Like Int32Payload, but sends "disabled" - an empty value reads as "no value".
OString Int32OrDisabledPayload(sal_uInt16, SfxViewFrame*,
                               const css::frame::FeatureStateEvent& aEvent, const SfxPoolItem*)
{
    OStringBuffer aBuffer(aEvent.FeatureURL.Complete.toUtf8() + "=");
    if (sal_Int32 aInt32; aEvent.IsEnabled && (aEvent.State >>= aInt32))
        aBuffer.append(aInt32);
    else
        aBuffer.append("disabled");
    return aBuffer.makeStringAndClear();
}

OString TransformPayload(sal_uInt16 nSID, SfxViewFrame* pViewFrame,
                         const css::frame::FeatureStateEvent& aEvent, const SfxPoolItem*)
{
    if (aEvent.IsEnabled && pViewFrame->GetViewShell()->isKitMobilePhone())
    {
        boost::property_tree::ptree aTree;
        boost::property_tree::ptree aState;

        aTree.put("commandName", aEvent.FeatureURL.Complete);
        pViewFrame->GetBindings().QueryControlState(nSID, aState);
        aTree.add_child("state", aState);

        std::stringstream aStream;
        boost::property_tree::write_json(aStream, aTree);
        return OString(aStream.str());
    }
    return aEvent.FeatureURL.Complete.toUtf8() + "="; // Should an empty string be returned?
}

OString StringPayload(sal_uInt16, SfxViewFrame*, const css::frame::FeatureStateEvent& aEvent,
                      const SfxPoolItem*)
{
    OStringBuffer aBuffer(aEvent.FeatureURL.Complete.toUtf8() + "=");
    if (OUString aString; aEvent.IsEnabled && (aEvent.State >>= aString))
        aBuffer.append(aString.toUtf8());
    return aBuffer.makeStringAndClear();
}

// Like StringPayload, but sends "disabled" for a disabled command.
OString StringOrDisabledPayload(sal_uInt16 nSID, SfxViewFrame* pViewFrame,
                                const css::frame::FeatureStateEvent& aEvent,
                                const SfxPoolItem* pState)
{
    if (!aEvent.IsEnabled)
        return aEvent.FeatureURL.Complete.toUtf8() + "=disabled";
    return StringPayload(nSID, pViewFrame, aEvent, pState);
}

OString RowColSelCountPayload(sal_uInt16, SfxViewFrame*,
                              const css::frame::FeatureStateEvent& aEvent, const SfxPoolItem*)
{
    OUString aString;
    if (aEvent.IsEnabled)
        aEvent.State >>= aString;
    tools::JsonWriter aTree;
    aTree.put("commandName", aEvent.FeatureURL.Complete);
    aTree.put("locale", comphelper::COKit::getLocale().getBcp47());
    aTree.put("state", aString);
    return aTree.finishAndGetAsOString();
}

OString StateTableCellPayload(sal_uInt16, SfxViewFrame*,
                              const css::frame::FeatureStateEvent& aEvent,
                              const SfxPoolItem* pState)
{
    OStringBuffer aBuffer(aEvent.FeatureURL.Complete.toUtf8() + "=");
    if (aEvent.IsEnabled)
        if (const SfxStringItem* pSvxStatusItem = dynamic_cast<const SfxStringItem*>(pState))
            aBuffer.append(pSvxStatusItem->GetValue().toUtf8());
    return aBuffer.makeStringAndClear();
}

OString BooleanPayload(sal_uInt16, SfxViewFrame*, const css::frame::FeatureStateEvent& aEvent,
                       const SfxPoolItem*)
{
    OStringBuffer aBuffer(aEvent.FeatureURL.Complete.toUtf8() + "=");
    if (bool aBool; aEvent.IsEnabled && (aEvent.State >>= aBool))
        aBuffer.append(aBool);
    return aBuffer.makeStringAndClear();
}

OString ColorOrDisabledPayload(sal_uInt16, SfxViewFrame*,
                               const css::frame::FeatureStateEvent& aEvent, const SfxPoolItem*)
{
    if (!aEvent.IsEnabled)
        return aEvent.FeatureURL.Complete.toUtf8() + "=disabled";

    sal_Int32 nColor = -1;
    aEvent.State >>= nColor;
    return aEvent.FeatureURL.Complete.toUtf8() + "=" + OString::number(nColor);
}

OString BooleanOrDisabledPayload(sal_uInt16, SfxViewFrame*,
                                 const css::frame::FeatureStateEvent& aEvent, const SfxPoolItem*)
{
    OStringBuffer aBuffer(aEvent.FeatureURL.Complete.toUtf8() + "=");
    if (bool aBool; aEvent.IsEnabled && (aEvent.State >>= aBool))
        aBuffer.append(aBool);
    else
        aBuffer.append("disabled");
    return aBuffer.makeStringAndClear();
}

OString PointPayload(sal_uInt16, SfxViewFrame*, const css::frame::FeatureStateEvent& aEvent,
                     const SfxPoolItem*)
{
    OStringBuffer aBuffer(aEvent.FeatureURL.Complete.toUtf8() + "=");
    if (css::awt::Point aPoint; aEvent.IsEnabled && (aEvent.State >>= aPoint))
        aBuffer.append(OString::number(aPoint.X) + " / " + OString::number(aPoint.Y));
    return aBuffer.makeStringAndClear();
}

OString SizePayload(sal_uInt16, SfxViewFrame*, const css::frame::FeatureStateEvent& aEvent,
                    const SfxPoolItem*)
{
    OStringBuffer aBuffer(aEvent.FeatureURL.Complete.toUtf8() + "=");
    if (css::awt::Size aSize; aEvent.IsEnabled && (aEvent.State >>= aSize))
    {
        FieldUnit eUnit = SfxModule::GetCurrentFieldUnit();
        // Format a dimension in mm100 as a string with 2 decimal places.
        auto formatDim = [eUnit](sal_Int32 nVal) -> OString {
            // Multiply by 100 so the result has 2 implicit decimal places.
            sal_Int64 nConv = vcl::ConvertValue(static_cast<sal_Int64>(nVal) * 100,
                                               0, 0, FieldUnit::MM_100TH, eUnit);
            sal_Int64 nInt = nConv / 100;
            sal_Int64 nFrac = nConv % 100;
            return OString::number(nInt) + "."
                   + (nFrac < 10 ? "0"_ostr : OString()) + OString::number(nFrac);
        };
        OString aUnit = eUnit == FieldUnit::INCH ? "\""_ostr : " cm"_ostr;
        aBuffer.append(formatDim(aSize.Width) + aUnit + " x " + formatDim(aSize.Height) + aUnit);
    }
    return aBuffer.makeStringAndClear();
}

OString StringOrStrSeqPayload(sal_uInt16, SfxViewFrame*,
                              const css::frame::FeatureStateEvent& aEvent, const SfxPoolItem*)
{
    OStringBuffer aBuffer(aEvent.FeatureURL.Complete.toUtf8() + "=");
    if (aEvent.IsEnabled)
    {
        if (OUString sValue; aEvent.State >>= sValue)
            aBuffer.append(sValue.toUtf8());
        else if (cpo::uno::Sequence<OUString> aSeq; aEvent.State >>= aSeq)
            aBuffer.append(aSeq[0].toUtf8());
    }
    return aBuffer.makeStringAndClear();
}

OString StrSeqPayload(sal_uInt16, SfxViewFrame*, const css::frame::FeatureStateEvent& aEvent,
                      const SfxPoolItem*)
{
    OString json;
    if (aEvent.IsEnabled)
    {
        if (cpo::uno::Sequence<OUString> aSeq; aEvent.State >>= aSeq)
        {
            tools::JsonWriter aTree;
            for (const auto& s : aSeq)
                aTree.put(s, u"true");
            json = aTree.finishAndGetAsOString();
        }
    }
    return aEvent.FeatureURL.Complete.toUtf8() + "=" + json;
}

OString TableSizePayload(sal_uInt16, SfxViewFrame*, const css::frame::FeatureStateEvent& aEvent,
                         const SfxPoolItem*)
{
    OStringBuffer aBuffer(aEvent.FeatureURL.Complete.toUtf8() + "=");
    if (sal_Int32 nValue; aEvent.State >>= nValue)
        aBuffer.append(o3tl::convert<double>(nValue, o3tl::Length::twip, o3tl::Length::in));
    return aBuffer.makeStringAndClear();
}

OString TableStylePayload(sal_uInt16, SfxViewFrame*, const css::frame::FeatureStateEvent& aEvent,
                         const SfxPoolItem*)
{
    tools::JsonWriter aTree;
    aTree.put("commandName", aEvent.FeatureURL.Complete);
    aTree.put("enabled", !!aEvent.IsEnabled); // use boolean

    cpo::uno::Sequence<css::beans::PropertyValue> aSeq;
    if (aEvent.IsEnabled && (aEvent.State >>= aSeq))
    {
        auto aState = aTree.startNode("state");
        for (const auto& rProp : aSeq)
        {
            OString sName = rProp.Name.toUtf8();
            if (bool bVal; rProp.Value >>= bVal)
                aTree.put(sName, bVal);
            else if (OUString sVal; rProp.Value >>= sVal)
                aTree.put(sName, sVal);
        }
    }
    return aTree.finishAndGetAsOString();
}

constexpr auto enumToPayload = frozen::make_unordered_map<PayloadType, PayloadGetter_t>({
    { PayloadType::None, nullptr },
    { PayloadType::IsActivePayload, IsActivePayload },
    { PayloadType::IsActiveOrDisabledPayload, IsActiveOrDisabledPayload },
    { PayloadType::FontNamePayload, FontNamePayload },
    { PayloadType::FontHeightPayload, FontHeightPayload },
    { PayloadType::StyleApplyPayload, StyleApplyPayload },
    { PayloadType::ColorPayload, ColorPayload },
    { PayloadType::UndoRedoPayload, UndoRedoPayload },
    { PayloadType::EnabledPayload, EnabledPayload },
    { PayloadType::ParaDirectionPayload, ParaDirectionPayload },
    { PayloadType::Int32Payload, Int32Payload },
    { PayloadType::Int32OrDisabledPayload, Int32OrDisabledPayload },
    { PayloadType::TransformPayload, TransformPayload },
    { PayloadType::StringPayload, StringPayload },
    { PayloadType::StringOrDisabledPayload, StringOrDisabledPayload },
    { PayloadType::RowColSelCountPayload, RowColSelCountPayload },
    { PayloadType::StateTableCellPayload, StateTableCellPayload },
    { PayloadType::BooleanPayload, BooleanPayload },
    { PayloadType::BooleanOrDisabledPayload, BooleanOrDisabledPayload },
    { PayloadType::ColorOrDisabledPayload, ColorOrDisabledPayload },
    { PayloadType::PointPayload, PointPayload },
    { PayloadType::SizePayload, SizePayload },
    { PayloadType::StringOrStrSeqPayload, StringOrStrSeqPayload },
    { PayloadType::StrSeqPayload, StrSeqPayload },
    { PayloadType::TableSizePayload, TableSizePayload },
    { PayloadType::TableStylePayload, TableStylePayload },
});
}

const std::map<std::u16string_view, KitUnoCommand>& GetKitUnoCommandList()
{
    static std::map<std::u16string_view, KitUnoCommand> aUnoCommandList = {
        { u"Bold", { PayloadType::IsActivePayload, true } },
        { u"CenterPara", { PayloadType::IsActivePayload, true } },

        { u"CharBackgroundExt", { PayloadType::IsActivePayload, true } },
        { u"ControlCodes", { PayloadType::IsActivePayload, true } },
        { u"RedlineRenderMode", { PayloadType::IsActivePayload, true } },
        { u"DefaultBullet", { PayloadType::IsActivePayload, true } },
        { u"DefaultNumbering", { PayloadType::IsActivePayload, true } },
        { u"SetOutline", { PayloadType::IsActivePayload, true } },
        { u"Italic", { PayloadType::IsActivePayload, true } },
        { u"JustifyPara", { PayloadType::IsActivePayload, true } },
        { u"LeftPara", { PayloadType::IsActivePayload, true } },
        { u"OutlineFont", { PayloadType::IsActivePayload, true } },
        { u"RightPara", { PayloadType::IsActivePayload, true } },
        { u"Shadowed", { PayloadType::IsActivePayload, true } },
        { u"SpellOnline", { PayloadType::IsActivePayload, true } },
        { u"ShowBoundaries", { PayloadType::IsActivePayload, true } },
        { u"OnlineAutoFormat", { PayloadType::IsActivePayload, true } },
        { u"SubScript", { PayloadType::IsActivePayload, true } },
        { u"SuperScript", { PayloadType::IsActivePayload, true } },
        { u"Strikeout", { PayloadType::IsActivePayload, true } },
        { u"Underline", { PayloadType::IsActivePayload, true } },
        { u"ModifiedStatus", { PayloadType::IsActivePayload, true } },
        { u"TrackChanges", { PayloadType::IsActivePayload, true } },
        { u"TrackChangesInThisView", { PayloadType::IsActivePayload, true } },
        { u"TrackChangesInAllViews", { PayloadType::IsActivePayload, true } },
        { u"ShowTrackedChanges", { PayloadType::IsActivePayload, true } },
        { u"AlignLeft", { PayloadType::IsActivePayload, true } },
        { u"AlignHorizontalCenter", { PayloadType::IsActivePayload, true } },
        { u"AlignRight", { PayloadType::IsActivePayload, true } },
        { u"DocumentRepair", { PayloadType::IsActivePayload, true } },
        { u"FlipHorizontal", { PayloadType::IsActiveOrDisabledPayload, true } },
        { u"FlipVertical", { PayloadType::IsActiveOrDisabledPayload, true } },
        { u"ObjectAlignLeft", { PayloadType::IsActiveOrDisabledPayload, true } },
        { u"ObjectAlignRight", { PayloadType::IsActiveOrDisabledPayload, true } },
        { u"AlignCenter", { PayloadType::IsActiveOrDisabledPayload, true } },
        { u"AlignUp", { PayloadType::IsActiveOrDisabledPayload, true } },
        { u"AlignMiddle", { PayloadType::IsActiveOrDisabledPayload, true } },
        { u"AlignDown", { PayloadType::IsActiveOrDisabledPayload, true } },
        { u"TraceChangeMode", { PayloadType::IsActivePayload, true } },
        { u"FormatPaintbrush", { PayloadType::IsActivePayload, true } },
        { u"FreezePanes", { PayloadType::IsActivePayload, true } },
        { u"Sidebar", { PayloadType::IsActivePayload, true } },
        { u"Navigator", { PayloadType::IsActivePayload, true } },
        { u"SpacePara1", { PayloadType::IsActivePayload, true } },
        { u"SpacePara15", { PayloadType::IsActivePayload, true } },
        { u"SpacePara2", { PayloadType::IsActivePayload, true } },
        { u"DataFilterAutoFilter", { PayloadType::IsActivePayload, true } },
        { u"CellProtection", { PayloadType::IsActivePayload, true } },
        { u"NormalMultiPaneGUI", { PayloadType::IsActivePayload, false } },
        { u"NotesMode", { PayloadType::IsActivePayload, false } },
        { u"SlideMasterPage", { PayloadType::IsActivePayload, false } },

        { u"CharFontName", { PayloadType::FontNamePayload, true } },

        { u"FontHeight", { PayloadType::FontHeightPayload, true } },

        { u"StyleApply", { PayloadType::StyleApplyPayload, true } },

        { u"BackColor", { PayloadType::ColorPayload, false } },
        { u"BackgroundColor", { PayloadType::ColorPayload, true } },
        { u"TableCellBackgroundColor", { PayloadType::ColorPayload, true } },
        { u"CharBackColor", { PayloadType::ColorPayload, true } },
        { u"Color", { PayloadType::ColorPayload, true } },
        { u"FontColor", { PayloadType::ColorPayload, true } },
        { u"FrameLineColor", { PayloadType::ColorPayload, true } },
        { u"FillColor", { PayloadType::ColorOrDisabledPayload, true } },
        { u"Extrusion3DColor", { PayloadType::ColorOrDisabledPayload, true } },

        { u"Undo", { PayloadType::UndoRedoPayload, true } },
        { u"Redo", { PayloadType::UndoRedoPayload, true } },

        { u"Cut", { PayloadType::EnabledPayload, true } },
        { u"Copy", { PayloadType::EnabledPayload, true } },
        { u"CopySlide", { PayloadType::EnabledPayload, true } },
        { u"Paste", { PayloadType::EnabledPayload, true } },
        { u"SelectAll", { PayloadType::EnabledPayload, true } },
        { u"InsertAnnotation", { PayloadType::EnabledPayload, true } },
        { u"DeleteAnnotation", { PayloadType::EnabledPayload, true } },
        { u"ResolveAnnotation", { PayloadType::EnabledPayload, false } },
        { u"ResolveAnnotationThread", { PayloadType::EnabledPayload, false } },
        { u"PromoteComment", { PayloadType::EnabledPayload, true } },
        { u"InsertRowsBefore", { PayloadType::EnabledPayload, true } },
        { u"InsertRowsAfter", { PayloadType::EnabledPayload, true } },
        { u"InsertColumnsBefore", { PayloadType::EnabledPayload, true } },
        { u"InsertColumnsAfter", { PayloadType::EnabledPayload, true } },
        { u"NameGroup", { PayloadType::EnabledPayload, true } },
        { u"ObjectTitleDescription", { PayloadType::EnabledPayload, true } },
        { u"MergeCells", { PayloadType::EnabledPayload, true } },
        { u"InsertObjectChart", { PayloadType::EnabledPayload, true } },
        { u"InsertSection", { PayloadType::EnabledPayload, true } },
        { u"InsertPagebreak", { PayloadType::EnabledPayload, true } },
        { u"InsertColumnBreak", { PayloadType::EnabledPayload, true } },
        { u"HyperlinkDialog", { PayloadType::EnabledPayload, true } },
        { u"InsertSymbol", { PayloadType::EnabledPayload, true } },
        { u"InsertPage", { PayloadType::EnabledPayload, true } },
        { u"DeletePage", { PayloadType::EnabledPayload, true } },
        { u"DuplicatePage", { PayloadType::EnabledPayload, true } },
        { u"InsertVideoBackground", { PayloadType::EnabledPayload, true } },
        { u"RemoveVideoBackground", { PayloadType::StringOrDisabledPayload, true } },
        { u"DeleteRows", { PayloadType::EnabledPayload, true } },
        { u"DeleteColumns", { PayloadType::EnabledPayload, true } },
        { u"DeleteCell", { PayloadType::EnabledPayload, true } },
        { u"DistributeRows", { PayloadType::EnabledPayload, true } },
        { u"DistributeColumns", { PayloadType::EnabledPayload, true } },
        { u"SetMinimalRowHeight", { PayloadType::EnabledPayload, true } },
        { u"SetOptimalRowHeight", { PayloadType::EnabledPayload, true } },
        { u"SetMinimalColumnWidth", { PayloadType::EnabledPayload, true } },
        { u"SetOptimalColumnWidth", { PayloadType::EnabledPayload, true } },
        { u"DeleteTable", { PayloadType::EnabledPayload, true } },
        { u"SelectTable", { PayloadType::EnabledPayload, true } },
        { u"EntireRow", { PayloadType::EnabledPayload, true } },
        { u"EntireColumn", { PayloadType::EnabledPayload, true } },
        { u"EntireCell", { PayloadType::EnabledPayload, true } },
        { u"SortAscending", { PayloadType::EnabledPayload, true } },
        { u"SortDescending", { PayloadType::EnabledPayload, true } },
        { u"AcceptAllTrackedChanges", { PayloadType::EnabledPayload, true } },
        { u"RejectAllTrackedChanges", { PayloadType::EnabledPayload, true } },
        { u"AcceptTrackedChange", { PayloadType::EnabledPayload, true } },
        { u"RejectTrackedChange", { PayloadType::EnabledPayload, true } },
        { u"ReinstateTrackedChange", { PayloadType::EnabledPayload, true } },
        { u"AcceptTrackedChangeToNext", { PayloadType::EnabledPayload, true } },
        { u"RejectTrackedChangeToNext", { PayloadType::EnabledPayload, true } },
        { u"NextTrackedChange", { PayloadType::EnabledPayload, true } },
        { u"PreviousTrackedChange", { PayloadType::EnabledPayload, true } },
        { u"FormatGroup", { PayloadType::EnabledPayload, true } },
        { u"FormatUngroup", { PayloadType::EnabledPayload, true } },
        { u"ObjectBackOne", { PayloadType::EnabledPayload, true } },
        { u"SendToBack", { PayloadType::EnabledPayload, true } },
        { u"ObjectForwardOne", { PayloadType::EnabledPayload, true } },
        { u"BringToFront", { PayloadType::EnabledPayload, true } },
        { u"WrapRight", { PayloadType::EnabledPayload, true } },
        { u"WrapThrough", { PayloadType::EnabledPayload, true } },
        { u"WrapLeft", { PayloadType::EnabledPayload, true } },
        { u"WrapIdeal", { PayloadType::EnabledPayload, true } },
        { u"WrapOn", { PayloadType::EnabledPayload, true } },
        { u"WrapOff", { PayloadType::EnabledPayload, true } },
        { u"UpdateCurIndex", { PayloadType::EnabledPayload, true } },
        { u"InsertCaptionDialog", { PayloadType::EnabledPayload, true } },
        { u"SplitTable", { PayloadType::EnabledPayload, true } },
        { u"SplitCell", { PayloadType::EnabledPayload, true } },
        { u"DeleteNote", { PayloadType::EnabledPayload, true } },
        { u"AcceptChanges", { PayloadType::EnabledPayload, true } },
        { u"CommentChange", { PayloadType::EnabledPayload, true } },
        { u"SetDefault", { PayloadType::EnabledPayload, true } },
        { u"ParaspaceIncrease", { PayloadType::EnabledPayload, true } },
        { u"ParaspaceDecrease", { PayloadType::EnabledPayload, true } },
        { u"TableDialog", { PayloadType::EnabledPayload, true } },
        { u"FormatCellDialog", { PayloadType::EnabledPayload, true } },
        { u"FontDialog", { PayloadType::EnabledPayload, true } },
        { u"ParagraphDialog", { PayloadType::EnabledPayload, true } },
        { u"OutlineBullet", { PayloadType::EnabledPayload, true } },
        { u"InsertIndexesEntry", { PayloadType::EnabledPayload, true } },
        { u"TransformDialog", { PayloadType::EnabledPayload, true } },
        { u"EditRegion", { PayloadType::EnabledPayload, true } },
        { u"ThesaurusDialog", { PayloadType::EnabledPayload, true } },
        { u"Translate", { PayloadType::EnabledPayload, true } },
        { u"NewGlobalDoc", { PayloadType::EnabledPayload, true } },
        { u"OutlineRight", { PayloadType::EnabledPayload, false } },
        { u"OutlineLeft", { PayloadType::EnabledPayload, false } },
        { u"OutlineDown", { PayloadType::EnabledPayload, false } },
        { u"OutlineUp", { PayloadType::EnabledPayload, false } },
        { u"FormatArea", { PayloadType::EnabledPayload, true } },
        { u"FormatLine", { PayloadType::EnabledPayload, true } },
        { u"FormatColumns", { PayloadType::EnabledPayload, true } },
        { u"Watermark", { PayloadType::EnabledPayload, true } },
        { u"InsertBreak", { PayloadType::EnabledPayload, true } },
        { u"InsertEndnote", { PayloadType::EnabledPayload, true } },
        { u"InsertFootnote", { PayloadType::EnabledPayload, true } },
        { u"InsertReferenceField", { PayloadType::EnabledPayload, true } },
        { u"InsertBookmark", { PayloadType::EnabledPayload, true } },
        { u"InsertAuthoritiesEntry", { PayloadType::EnabledPayload, true } },
        { u"InsertMultiIndex", { PayloadType::EnabledPayload, true } },
        { u"InsertField", { PayloadType::EnabledPayload, true } },
        { u"PageNumberWizard", { PayloadType::EnabledPayload, true } },
        { u"InsertPageNumberField", { PayloadType::EnabledPayload, true } },
        { u"InsertPageCountField", { PayloadType::EnabledPayload, true } },
        { u"InsertDateField", { PayloadType::EnabledPayload, true } },
        { u"InsertTitleField", { PayloadType::EnabledPayload, true } },
        { u"InsertFieldCtrl", { PayloadType::EnabledPayload, true } },
        { u"CharmapControl", { PayloadType::EnabledPayload, true } },
        { u"EnterGroup", { PayloadType::EnabledPayload, true } },
        { u"LeaveGroup", { PayloadType::EnabledPayload, true } },
        { u"Combine", { PayloadType::EnabledPayload, true } },
        { u"Merge", { PayloadType::EnabledPayload, true } },
        { u"Dismantle", { PayloadType::EnabledPayload, true } },
        { u"Substract", { PayloadType::EnabledPayload, true } },
        { u"DistributeSelection", { PayloadType::EnabledPayload, true } },
        { u"Intersect", { PayloadType::EnabledPayload, true } },
        { u"ResetAttributes", { PayloadType::EnabledPayload, true } },
        { u"IncrementIndent", { PayloadType::EnabledPayload, true } },
        { u"DecrementIndent", { PayloadType::EnabledPayload, true } },
        { u"EditHeaderAndFooter", { PayloadType::EnabledPayload, true } },
        { u"InsertCalcTable", { PayloadType::EnabledPayload, true } },
        { u"RemoveCalcTable", { PayloadType::EnabledPayload, true } },
        { u"ResizeCalcTable", { PayloadType::EnabledPayload, true } },
        { u"RenameCalcTable", { PayloadType::EnabledPayload, true } },
        { u"ConvertCalcTableToRange", { PayloadType::EnabledPayload, true } },
        { u"NewTableStyle", { PayloadType::EnabledPayload, true } },
        { u"ClearTableStyle", { PayloadType::EnabledPayload, true } },
        { u"SummarizeWithPivot", { PayloadType::EnabledPayload, true } },
        { u"RemoveDuplicates", { PayloadType::EnabledPayload, true } },
        { u"HandleDuplicateRecords", { PayloadType::EnabledPayload, true } },
        { u"InsertSparkline", { PayloadType::EnabledPayload, true } },
        { u"DeleteSparkline", { PayloadType::EnabledPayload, true } },
        { u"DeleteSparklineGroup", { PayloadType::EnabledPayload, true } },
        { u"EditSparklineGroup", { PayloadType::EnabledPayload, true } },
        { u"EditSparkline", { PayloadType::EnabledPayload, true } },
        { u"GroupSparklines", { PayloadType::EnabledPayload, true } },
        { u"UngroupSparklines", { PayloadType::EnabledPayload, true } },
        { u"FormatSparklineMenu", { PayloadType::EnabledPayload, true } },
        { u"ConditionalFormatMenu", { PayloadType::EnabledPayload, true } },
        { u"DataDataPilotRun", { PayloadType::EnabledPayload, true } },
        { u"CalculatedFieldRun", { PayloadType::EnabledPayload, true } },
        { u"RecalcPivotTable", { PayloadType::EnabledPayload, true } },
        { u"DeletePivotTable", { PayloadType::EnabledPayload, true } },
        { u"NumberFormatDecDecimals", { PayloadType::EnabledPayload, true } },
        { u"NumberFormatIncDecimals", { PayloadType::EnabledPayload, true } },
        { u"Protect", { PayloadType::EnabledPayload, true } },
        { u"UnsetCellsReadOnly", { PayloadType::EnabledPayload, true } },
        { u"ContentControlProperties", { PayloadType::EnabledPayload, true } },
        { u"DeleteContentControl", { PayloadType::EnabledPayload, true } },
        { u"InsertCheckboxContentControl", { PayloadType::EnabledPayload, true } },
        { u"InsertContentControl", { PayloadType::EnabledPayload, true } },
        { u"InsertDateContentControl", { PayloadType::EnabledPayload, true } },
        { u"InsertDropdownContentControl", { PayloadType::EnabledPayload, true } },
        { u"InsertPlainTextContentControl", { PayloadType::EnabledPayload, true } },
        { u"InsertPictureContentControl", { PayloadType::EnabledPayload, true } },
        { u"ChangeBezier", { PayloadType::EnabledPayload, true } },
        { u"ConvertToEditableShape", { PayloadType::EnabledPayload, true } },
        { u"ChangePolygon", { PayloadType::EnabledPayload, true } },
        { u"convert_to_contour", { PayloadType::EnabledPayload, true } },
        { u"DistributeHorzCenter", { PayloadType::EnabledPayload, true } },
        { u"DistributeHorzDistance", { PayloadType::EnabledPayload, true } },
        { u"DistributeHorzLeft", { PayloadType::EnabledPayload, true } },
        { u"DistributeHorzRight", { PayloadType::EnabledPayload, true } },
        { u"DistributeVertBottom", { PayloadType::EnabledPayload, true } },
        { u"DistributeVertCenter", { PayloadType::EnabledPayload, true } },
        { u"DistributeVertDistance", { PayloadType::EnabledPayload, true } },
        { u"DistributeVertTop", { PayloadType::EnabledPayload, true } },
        { u"AnimationEffects", { PayloadType::EnabledPayload, true } },
        { u"ExecuteAnimationEffect", { PayloadType::EnabledPayload, true } },
        { u"PasteSlide", { PayloadType::EnabledPayload, true } },
        { u"LineStyle", { PayloadType::EnabledPayload, true } },
        { u"GraphicFilterToolbox", { PayloadType::EnabledPayload, true } },

        { u"ParaLeftToRight", { PayloadType::ParaDirectionPayload, true } },
        { u"ParaRightToLeft", { PayloadType::ParaDirectionPayload, true } },

        { u"AssignLayout", { PayloadType::Int32Payload, true } },
        { u"GrafContrast", { PayloadType::Int32OrDisabledPayload, true } },
        { u"GrafLuminance", { PayloadType::Int32OrDisabledPayload, true } },
        { u"GrafMode", { PayloadType::Int32OrDisabledPayload, true } },
        { u"GrafTransparence", { PayloadType::Int32OrDisabledPayload, true } },
        { u"StatusSelectionMode", { PayloadType::Int32Payload, true } },
        { u"Signature", { PayloadType::Int32Payload, false } },
        { u"SelectionMode", { PayloadType::Int32Payload, true } },
        { u"StatusBarFunc", { PayloadType::Int32Payload, true } },
        { u"CalcPageSize", { PayloadType::Int32Payload, true } },

        { u"TransformPosX", { PayloadType::TransformPayload, true } },
        { u"TransformPosY", { PayloadType::TransformPayload, true } },
        { u"TransformWidth", { PayloadType::TransformPayload, true } },
        { u"TransformHeight", { PayloadType::TransformPayload, true } },

        { u"StatusDocPos", { PayloadType::StringPayload, true } },
        { u"StatusPageStyle", { PayloadType::StringPayload, true } },
        { u"StateWordCount", { PayloadType::StringPayload, true } },
        { u"PageStyleName", { PayloadType::StringPayload, false } },
        { u"PageStatus", { PayloadType::StringPayload, true } },
        { u"LayoutStatus", { PayloadType::StringPayload, true } },
        { u"Scale", { PayloadType::StringPayload, true } },
        { u"Context", { PayloadType::StringPayload, true } },
        { u"CalcPageMargin", { PayloadType::StringPayload, true } },

        { u"RowColSelCount", { PayloadType::RowColSelCountPayload, true } },

        { u"StateTableCell", { PayloadType::StateTableCellPayload, true } },

        { u"InsertMode", { PayloadType::BooleanPayload, true } },
        { u"WrapText", { PayloadType::BooleanPayload, true } },
        { u"NumberFormatCurrency", { PayloadType::BooleanPayload, true } },
        { u"NumberFormatPercent", { PayloadType::BooleanPayload, true } },
        { u"NumberFormatDecimal", { PayloadType::BooleanPayload, true } },
        { u"NumberFormatDate", { PayloadType::BooleanPayload, true } },
        { u"ShowResolvedAnnotations", { PayloadType::BooleanPayload, true } },
        { u"SwitchControlDesignMode", { PayloadType::BooleanPayload, true } },
        { u"OpenReadOnly", { PayloadType::BooleanOrDisabledPayload, true } },
        { u"AutoControlFocus", { PayloadType::BooleanOrDisabledPayload, true } },
        { u"Pushbutton", { PayloadType::EnabledPayload, true } },
        { u"Imagebutton", { PayloadType::EnabledPayload, true } },
        { u"CheckBox", { PayloadType::EnabledPayload, true } },
        { u"RadioButton", { PayloadType::EnabledPayload, true } },
        { u"Label", { PayloadType::EnabledPayload, true } },
        { u"GroupBox", { PayloadType::EnabledPayload, true } },
        { u"Edit", { PayloadType::EnabledPayload, true } },
        { u"FormattedField", { PayloadType::EnabledPayload, true } },
        { u"NumericField", { PayloadType::EnabledPayload, true } },
        { u"CurrencyField", { PayloadType::EnabledPayload, true } },
        { u"DateField", { PayloadType::EnabledPayload, true } },
        { u"TimeField", { PayloadType::EnabledPayload, true } },
        { u"PatternField", { PayloadType::EnabledPayload, true } },
        { u"ListBox", { PayloadType::EnabledPayload, true } },
        { u"ComboBox", { PayloadType::EnabledPayload, true } },
        { u"FileControl", { PayloadType::EnabledPayload, true } },
        { u"ImageControl", { PayloadType::EnabledPayload, true } },
        { u"SpinButton", { PayloadType::EnabledPayload, true } },
        { u"ScrollBar", { PayloadType::EnabledPayload, true } },
        { u"ControlProperties", { PayloadType::EnabledPayload, true } },
        { u"FormProperties", { PayloadType::EnabledPayload, true } },
        { u"TabDialog", { PayloadType::EnabledPayload, true } },

        { u"ToggleMergeCells", { PayloadType::BooleanOrDisabledPayload, true } },
        { u"SheetRightToLeft", { PayloadType::BooleanOrDisabledPayload, true } },
        { u"ToggleSheetGrid", { PayloadType::BooleanOrDisabledPayload, true } },
        { u"ToggleFormula", { PayloadType::BooleanOrDisabledPayload, true } },
        { u"TogglePrintGrid", { PayloadType::BooleanOrDisabledPayload, true } },
        { u"EditDoc", { PayloadType::BooleanOrDisabledPayload, true } },
        { u"ToggleLegend", { PayloadType::BooleanOrDisabledPayload, false } },
        { u"ToggleGridHorizontal", { PayloadType::BooleanOrDisabledPayload, false } },
        { u"ToggleGridVertical", { PayloadType::BooleanOrDisabledPayload, false } },

        { u"Position", { PayloadType::PointPayload, false } },
        { u"FreezePanesColumn", { PayloadType::PointPayload, true } },
        { u"FreezePanesRow", { PayloadType::PointPayload, true } },

        { u"Size", { PayloadType::SizePayload, true } },

        { u"LanguageStatus", { PayloadType::StringOrStrSeqPayload, true } },
        { u"StatePageNumber", { PayloadType::StringOrStrSeqPayload, true } },

        { u"InsertPageHeader", { PayloadType::StrSeqPayload, true } },
        { u"InsertPageFooter", { PayloadType::StrSeqPayload, true } },

        { u"TableColumWidth", { PayloadType::TableSizePayload, false } },
        { u"TableRowHeight", { PayloadType::TableSizePayload, false } },

        { u"DatabaseSettings", { PayloadType::TableStylePayload, true } },
        { u"TableTotalRow", { PayloadType::BooleanOrDisabledPayload, true } },
        { u"TableStyles", { PayloadType::StringPayload, true } },
        { u"SetDefaultTableStyle", { PayloadType::StringPayload, true } },

        { u"TableStyle", { PayloadType::StringPayload, true } },
        { u"TableStyleSettings", { PayloadType::StringPayload, true } },
        { u"TableStyleList", { PayloadType::StringPayload, true } },

        { u"BorderInner", { PayloadType::None, true } },
        { u"BorderOuter", { PayloadType::None, true } },
        { u"ChangeTheme", { PayloadType::None, true } },
        { u"DeleteSlide", { PayloadType::None, true } },
        { u"DuplicateSlide", { PayloadType::None, true } },
        { u"EditStyle", { PayloadType::None, true } },
        { u"InsertSlide", { PayloadType::None, true } },
        { u"JumpToMark", { PayloadType::None, true } },
        { u"MoveKeepInsertMode", { PayloadType::None, true } },
        { u"Orientation", { PayloadType::None, true } },
        { u"InsertThreadedComment", { PayloadType::EnabledPayload, true } },
        { u"ReplyComment", { PayloadType::None, true } },
        { u"ResolveComment", { PayloadType::None, true } },
        { u"ResolveCommentThread", { PayloadType::None, true } },
        { u"RunMacro", { PayloadType::None, true } },
    };
    return aUnoCommandList;
}

void InitializeKitStatusUpdates(SfxViewFrame& rViewFrame)
{
    SfxSlotPool& rSlotPool = SfxSlotPool::GetSlotPool(&rViewFrame);
    Reference<XURLTransformer> xParser(
        URLTransformer::create(comphelper::getProcessComponentContext()));
    util::URL aCommandURL;
    for (const auto& rUnoCommand : GetKitUnoCommandList())
    {
        if (!rUnoCommand.second.initializeForStatusUpdates)
            continue;
        aCommandURL.Complete = u".uno:"_ustr + rUnoCommand.first;
        xParser->parseStrict(aCommandURL);
        // a command that the document does not have, as Calc has no .uno:DefaultBullet, has no
        // slot
        if (const SfxSlot* pSlot = rSlotPool.GetUnoSlot(aCommandURL.Path))
            rViewFrame.GetBindings().GetDispatch(pSlot, aCommandURL, false);
    }
}

static void InterceptKitStateChangeEvent(sal_uInt16 nSID, SfxViewFrame* pViewFrame, const css::frame::FeatureStateEvent& aEvent, const SfxPoolItem* pState)
{
    const SfxViewShell* pViewShell = pViewFrame->GetViewShell();
    if (!comphelper::COKit::isActive() || !pViewShell)
        return;

    // A view that draws from the objects gives the state of these itself, from where its
    // selection stands.
    static constexpr std::u16string_view aGivenByTheView[] = {
        u"EnterGroup",             u"LeaveGroup",             u"FormatUngroup",
        u"FormatGroup",            u"ObjectAlignLeft",        u"AlignCenter",
        u"ObjectAlignRight",       u"AlignUp",                u"AlignMiddle",
        u"AlignDown",              u"ObjectAlign",            u"BringToFront",
        u"ObjectForwardOne",       u"ObjectBackOne",          u"SendToBack",
        u"TransformDialog",        u"NameGroup",              u"ObjectTitleDescription",
        u"DistributeHorzLeft",     u"DistributeHorzCenter",   u"DistributeHorzDistance",
        u"DistributeHorzRight",    u"DistributeVertTop",      u"DistributeVertCenter",
        u"DistributeVertDistance", u"DistributeVertBottom",   u"DistributeSelection",
        u"FlipHorizontal",         u"FlipVertical",           u"ChangeBezier",
        u"ConvertToEditableShape", u"FormatArea",             u"FormatLine"
    };
    if (pViewShell->drawsFromObjects()
        && std::find(std::begin(aGivenByTheView), std::end(aGivenByTheView),
                     aEvent.FeatureURL.Path)
               != std::end(aGivenByTheView))
        return;

    const std::map<std::u16string_view, KitUnoCommand>& rUnoCommandList = GetKitUnoCommandList();
    auto handler = rUnoCommandList.find(aEvent.FeatureURL.Path);
    if (handler == rUnoCommandList.end())
    {
        // Try to send JSON state version
        KitHelper::sendUnoStatus(pViewShell, pState);

        return;
    }

    auto payloadIter = enumToPayload.find(handler->second.payloadType);
    PayloadGetter_t pFunct = payloadIter != enumToPayload.end() ? payloadIter->second : nullptr;
    if (pFunct != nullptr)
        pViewShell->viewCallback(COKitCallbackType::STATE_CHANGED,
                                               pFunct(nSID, pViewFrame, aEvent, pState));
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
