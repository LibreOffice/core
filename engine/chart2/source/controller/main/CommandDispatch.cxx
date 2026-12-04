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

#include <sal/config.h>

#include <CommandDispatch.hxx>
#include <com/sun/star/frame/DispatchResultEvent.hpp>
#include <com/sun/star/frame/DispatchResultState.hpp>
#include <com/sun/star/frame/XDispatchResultListener.hpp>
#include <com/sun/star/util/URLTransformer.hpp>
#include <comphelper/kit.hxx>
#include <COKit/COKit.hxx>
#include <sfx2/kit/unocommandlist.hxx>
#include <sfx2/viewsh.hxx>

using namespace ::com::sun::star;

using ::cpo::uno::Reference;
using ::cpo::uno::Sequence;

namespace chart
{

namespace
{

// The state message for one command, such as ".uno:ToggleLegend=true". The part after "=" is:
// - "disabled" when the command cannot be used now.
// - "true" or "false" for an on/off command in the COKit command list.
// - "enabled" for any other command.
OString getKitStatePayload(const OUString& rURL, std::u16string_view aCommand,
                           const cpo::uno::Any& rState, bool bEnabled)
{
    OString aPayload = rURL.toUtf8() + "=";
    if (!bEnabled)
        return aPayload + "disabled";

    const std::map<std::u16string_view, KitUnoCommand>& rCommands = GetKitUnoCommandList();
    auto it = rCommands.find(aCommand);
    bool bState = false;
    if (it != rCommands.end() && it->second.payloadType == PayloadType::BooleanOrDisabledPayload
        && (rState >>= bState))
        return aPayload + OString::boolean(bState);

    return aPayload + "enabled";
}

}

CommandDispatch::CommandDispatch(
    const Reference< cpo::uno::XComponentContext > & xContext ) :
        m_xContext( xContext )
{
}

CommandDispatch::~CommandDispatch()
{}

void CommandDispatch::initialize()
{}

// ____ WeakComponentImplHelperBase ____
/// is called when this is disposed
void CommandDispatch::disposing(std::unique_lock<std::mutex>& rGuard)
{
    Reference< cpo::uno::XInterface > xEventSource(static_cast< cppu::OWeakObject* >( this ));
    for( auto& rElement : m_aListeners )
        rElement.second.disposeAndClear( rGuard, xEventSource );
    m_aListeners.clear();
}

// ____ XDispatch ____
void CommandDispatch::dispatch( const util::URL& /* URL */, const Sequence< beans::PropertyValue >& /* Arguments */ )
{}

// ____ XNotifyingDispatch ____
void CommandDispatch::dispatchWithNotification(
    const util::URL& URL, const Sequence< beans::PropertyValue >& Arguments,
    const Reference< frame::XDispatchResultListener >& Listener )
{
    // the chart runs its commands to their end within dispatch
    dispatch( URL, Arguments );
    if( Listener.is() )
        Listener->dispatchFinished( frame::DispatchResultEvent(
            static_cast< frame::XDispatch* >( this ), frame::DispatchResultState::SUCCESS, cpo::uno::Any() ) );
}

void CommandDispatch::addStatusListener( const Reference< frame::XStatusListener >& Control, const util::URL& URL )
{
    {
        std::unique_lock g(m_aMutex);
        tListenerMap::iterator aIt( m_aListeners.find( URL.Complete ));
        if( aIt == m_aListeners.end())
        {
            aIt = m_aListeners.emplace(
                        std::piecewise_construct,
                        std::forward_as_tuple(URL.Complete),
                        std::forward_as_tuple()).first;
        }
        assert( aIt != m_aListeners.end());

        aIt->second.addInterface( g, Control );
    }
    fireStatusEvent( URL.Complete, Control );
}

void CommandDispatch::removeStatusListener( const Reference< frame::XStatusListener >& Control, const util::URL& URL )
{
    std::unique_lock g(m_aMutex);
    tListenerMap::iterator aIt( m_aListeners.find( URL.Complete ));
    if( aIt != m_aListeners.end())
        (*aIt).second.removeInterface( g, Control );
}

// ____ XModifyListener ____
void CommandDispatch::modified( const lang::EventObject& /* aEvent */ )
{
    fireAllStatusEvents( nullptr );
}

// ____ XEventListener (base of XModifyListener) ____
void CommandDispatch::disposing( const lang::EventObject& /* Source */ )
{}

void CommandDispatch::fireAllStatusEvents(
    const cpo::uno::Reference< css::frame::XStatusListener > & xSingleListener )
{
    fireStatusEvent( OUString(), xSingleListener );
}

void CommandDispatch::fireStatusEventForURL(
    const OUString & rURL,
    const cpo::uno::Any & rState,
    bool bEnabled,
    const Reference< frame::XStatusListener > & xSingleListener /* = 0 */)
{
    // prepare event to send
    util::URL aURL;
    aURL.Complete = rURL;
    if( !m_xURLTransformer.is())
    {
        m_xURLTransformer.set( util::URLTransformer::create(m_xContext) );
    }
    m_xURLTransformer->parseStrict( aURL );

    frame::FeatureStateEvent aEventToSend(
        static_cast< cppu::OWeakObject* >( this ), // Source
        aURL,                                      // FeatureURL
        OUString(),                                // FeatureDescriptor
        bEnabled,                                  // IsEnabled
        false,                                     // Requery
        rState                                     // State
        );

    // send event either to single listener or all registered ones
    if( xSingleListener.is())
        xSingleListener->statusChanged( aEventToSend );
    else
    {
        tListenerMap::iterator aIt( m_aListeners.find( aURL.Complete ));
        if( aIt != m_aListeners.end())
        {
            std::unique_lock g(m_aMutex);
            aIt->second.notifyEach(g, &css::frame::XStatusListener::statusChanged, aEventToSend);
        }
    }

    // Notify COKit clients about chart command state changes.
    // The chart controller's dispatcher is not part of the SfxDispatcher chain,
    // so state changes would otherwise not reach the COKit callback layer.
    if( !xSingleListener.is() && comphelper::COKit::isActive())
    {
        if( SfxViewShell* pViewShell = SfxViewShell::Current())
            pViewShell->viewCallback(COKitCallbackType::STATE_CHANGED,
                                     getKitStatePayload(rURL, aURL.Path, rState, bEnabled));
    }
}

} //  namespace chart

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
