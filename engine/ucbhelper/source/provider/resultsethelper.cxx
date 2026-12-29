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


/* TODO
 - This implementation is far away from completion. It has no interface
   for changes notifications etc.
 */

#include <cpo/ucb/ListActionType.hpp>
#include <cpo/ucb/ListenerAlreadySetException.hpp>
#include <cpo/ucb/ServiceNotFoundException.hpp>
#include <cpo/ucb/WelcomeDynamicResultSetStruct.hpp>
#include <cpo/ucb/CachedDynamicResultSetStubFactory.hpp>
#include <cpo/ucb/XSourceInitialization.hpp>
#include <cppuhelper/supportsservice.hxx>
#include <ucbhelper/resultsethelper.hxx>
#include <utility>

#include <osl/diagnose.h>

using namespace com::sun::star;
using namespace ::cpo;


// ResultSetImplHelper Implementation.


namespace ucbhelper {


ResultSetImplHelper::ResultSetImplHelper(
    uno::Reference< cpo::uno::XComponentContext > xContext,
    cpo::ucb::OpenCommandArgument2 aCommand )
: m_bStatic( false ),
  m_bInitDone( false ),
  m_aCommand(std::move( aCommand )),
  m_xContext(std::move( xContext ))
{
}


// virtual
ResultSetImplHelper::~ResultSetImplHelper()
{
}


// XServiceInfo methods.

OUString ResultSetImplHelper::getImplementationName()
{
    return u"ResultSetImplHelper"_ustr;
}

bool ResultSetImplHelper::supportsService( const OUString& ServiceName )
{
    return cppu::supportsService( this, ServiceName );
}

cpo::uno::Sequence< OUString > ResultSetImplHelper::getSupportedServiceNames()
{
    return { DYNAMICRESULTSET_SERVICE_NAME };
}

// XComponent methods.


// virtual
void ResultSetImplHelper::dispose()
{
    std::unique_lock aGuard( m_aMutex );

    if ( m_aDisposeEventListeners.getLength(aGuard) )
    {
        lang::EventObject aEvt;
        aEvt.Source = static_cast< lang::XComponent * >( this );
        m_aDisposeEventListeners.disposeAndClear( aGuard, aEvt );
    }
}


// virtual
void ResultSetImplHelper::addEventListener(
        const uno::Reference< lang::XEventListener >& Listener )
{
    std::unique_lock aGuard( m_aMutex );

    m_aDisposeEventListeners.addInterface( aGuard, Listener );
}


// virtual
void ResultSetImplHelper::removeEventListener(
        const uno::Reference< lang::XEventListener >& Listener )
{
    std::unique_lock aGuard( m_aMutex );

    m_aDisposeEventListeners.removeInterface( aGuard, Listener );
}


// XDynamicResultSet methods.


// virtual
uno::Reference< sdbc::XResultSet >
ResultSetImplHelper::getStaticResultSet()
{
    std::unique_lock aGuard( m_aMutex );

    if ( m_xListener.is() )
        throw cpo::ucb::ListenerAlreadySetException();

    init( true );
    return m_xResultSet1;
}


// virtual
void ResultSetImplHelper::setListener(
        const uno::Reference< cpo::ucb::XDynamicResultSetListener >& Listener )
{
    std::unique_lock aGuard( m_aMutex );

    if ( m_bStatic || m_xListener.is() )
        throw cpo::ucb::ListenerAlreadySetException();

    m_xListener = Listener;


    // Create "welcome event" and send it to listener.


    // Note: We only have the implementation for a static result set at the
    //       moment (src590). The dynamic result sets passed to the listener
    //       are a fake. This implementation will never call "notify" at the
    //       listener to propagate any changes!!!

    init( false );

    cpo::uno::Any aInfo;
    aInfo <<= cpo::ucb::WelcomeDynamicResultSetStruct(
        m_xResultSet1 /* "old" */,
        m_xResultSet2 /* "new" */ );

    cpo::uno::Sequence< cpo::ucb::ListAction > aActions {
         cpo::ucb::ListAction(
            0, // Position; not used
            0, // Count; not used
            cpo::ucb::ListActionType::WELCOME,
            aInfo ) };
    aGuard.unlock();

    Listener->notify(
        cpo::ucb::ListEvent(
            getXWeak(), aActions ) );
}


// virtual
sal_Int16 ResultSetImplHelper::getCapabilities()
{
    // ! cpo::ucb::ContentResultSetCapability::SORTED
    return 0;
}


// virtual
void ResultSetImplHelper::connectToCache(
        const uno::Reference< cpo::ucb::XDynamicResultSet > & xCache )
{
    {
        std::unique_lock aGuard( m_aMutex );

        if ( m_xListener.is() )
            throw cpo::ucb::ListenerAlreadySetException();

        if ( m_bStatic )
            throw cpo::ucb::ListenerAlreadySetException();
    }

    uno::Reference< cpo::ucb::XSourceInitialization > xTarget( xCache, uno::UNO_QUERY );
    if ( xTarget.is() )
    {
        uno::Reference< cpo::ucb::XCachedDynamicResultSetStubFactory >  xStubFactory;
        try
        {
            xStubFactory
                = cpo::ucb::CachedDynamicResultSetStubFactory::create(
                      m_xContext );
        }
        catch ( cpo::uno::Exception const & )
        {
        }

        if ( xStubFactory.is() )
        {
            xStubFactory->connectToCache(
                                  this, xCache, m_aCommand.SortingInfo, nullptr );
            return;
        }
    }
    throw cpo::ucb::ServiceNotFoundException();
}


// Non-interface methods.


void ResultSetImplHelper::init( bool bStatic )
{
    if ( m_bInitDone )
        return;

    if ( bStatic )
    {
        // virtual... derived class fills m_xResultSet1
        initStatic();

        OSL_ENSURE( m_xResultSet1.is(),
                    "ResultSetImplHelper::init - No 1st result set!" );
        m_bStatic = true;
    }
    else
    {
        // virtual... derived class fills m_xResultSet1 and m_xResultSet2
        initDynamic();

        OSL_ENSURE( m_xResultSet1.is(),
                    "ResultSetImplHelper::init - No 1st result set!" );
        OSL_ENSURE( m_xResultSet2.is(),
                    "ResultSetImplHelper::init - No 2nd result set!" );
        m_bStatic = false;
    }
    m_bInitDone = true;
}

} // namespace ucbhelper

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
