/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the LibreOffice project.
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

#include "accessiblewrapper.hxx"

#include <comphelper/accessiblerelationsethelper.hxx>

#include <com/sun/star/accessibility/AccessibleEventId.hpp>
#include <com/sun/star/accessibility/AccessibleStateType.hpp>

using namespace ::comphelper;
using namespace ::com::sun::star::accessibility;
using namespace ::com::sun::star::uno;
using namespace ::com::sun::star::lang;


namespace accessibility
{
OWrappedAccessibleChildrenManager::OWrappedAccessibleChildrenManager()
    : m_bTransientChildren(true)
{
}


OWrappedAccessibleChildrenManager::~OWrappedAccessibleChildrenManager( )
{
}


void OWrappedAccessibleChildrenManager::setTransientChildren( bool _bSet )
{
    m_bTransientChildren = _bSet;
}

void OWrappedAccessibleChildrenManager::setOwningAccessible(
    const rtl::Reference<comphelper::OAccessible>& rpAcc)
{
    OSL_ENSURE( !m_aOwningAccessible.get().is(), "OWrappedAccessibleChildrenManager::setOwningAccessible: to be called only once!" );
    m_aOwningAccessible = unotools::WeakReference<comphelper::OAccessible>(rpAcc);
}


void OWrappedAccessibleChildrenManager::removeFromCache( const Reference< XAccessible >& _rxKey )
{
    AccessibleMap::iterator aRemovedPos = m_aChildrenMap.find( _rxKey );
    if ( m_aChildrenMap.end() != aRemovedPos )
    {   // it was cached
        // remove ourself as event listener
        Reference< XComponent > xComp( aRemovedPos->first, UNO_QUERY );
        if( xComp.is() )
            xComp->removeEventListener( this );
        // and remove the entry from the map
        m_aChildrenMap.erase( aRemovedPos );
    }
}


void OWrappedAccessibleChildrenManager::invalidateAll( )
{
    // remove as event listener from the map elements
    for( const auto& rChild : m_aChildrenMap )
    {
        Reference< XComponent > xComp( rChild.first, UNO_QUERY );
        if( xComp.is() )
            xComp->removeEventListener( this );
    }
    // clear the map
    m_aChildrenMap.clear();
}

rtl::Reference<OAccessibleWrapper> OWrappedAccessibleChildrenManager::getAccessibleWrapperFor(
    const rtl::Reference<comphelper::OAccessible>& rpKey)
{
    if (!rpKey.is())
        return {};

    // do we have this child in the cache?
    AccessibleMap::const_iterator aPos = m_aChildrenMap.find(rpKey);
    if ( m_aChildrenMap.end() != aPos )
        return aPos->second;

    // not found in the cache, and allowed to create
    // -> new wrapper
    rtl::Reference<OAccessibleWrapper> xValue
        = new OAccessibleWrapper(rpKey, m_aOwningAccessible.get());

    // see if we do cache children
    if ( !m_bTransientChildren )
    {
        m_aChildrenMap.emplace(rpKey, xValue);

        // listen for disposals of inner children - this may happen when the inner context
        // is the owner for the inner children (it will dispose these children, and of course
        // not our wrapper for these children)
        rpKey->addEventListener(this);
    }

    return xValue;
}


void OWrappedAccessibleChildrenManager::dispose()
{
    // dispose our children
    for( const auto& rChild : m_aChildrenMap )
    {
        Reference< XComponent > xComp( rChild.first, UNO_QUERY );
        if( xComp.is() )
            xComp->removeEventListener( this );

        if( rChild.second.is() )
            rChild.second->dispose();
    }

    // clear our children
    m_aChildrenMap.clear();
}


void OWrappedAccessibleChildrenManager::implTranslateChildEventValue( const Any& _rInValue, Any& _rOutValue )
{
    _rOutValue.clear();
    Reference< XAccessible > xChild;
    if ( _rInValue >>= xChild )
    {
        rtl::Reference<comphelper::OAccessible> pChild(
            dynamic_cast<comphelper::OAccessible*>(xChild.get()));
        assert(pChild.is() && "Accessible is not an OAccessible subclass)");

        _rOutValue <<= css::uno::Reference<css::accessibility::XAccessible>(
            getAccessibleWrapperFor(pChild));
    }
}


void OWrappedAccessibleChildrenManager::translateAccessibleEvent( const AccessibleEventObject& _rEvent, AccessibleEventObject& _rTranslatedEvent )
{
    // just in case we can't translate some of the values:
    _rTranslatedEvent.NewValue = _rEvent.NewValue;
    _rTranslatedEvent.OldValue = _rEvent.OldValue;

    switch ( _rEvent.EventId )
    {
        case AccessibleEventId::CHILD:
        case AccessibleEventId::ACTIVE_DESCENDANT_CHANGED:
        case AccessibleEventId::CONTROLLED_BY_RELATION_CHANGED:
        case AccessibleEventId::CONTROLLER_FOR_RELATION_CHANGED:
        case AccessibleEventId::LABEL_FOR_RELATION_CHANGED:
        case AccessibleEventId::LABELED_BY_RELATION_CHANGED:
        case AccessibleEventId::CONTENT_FLOWS_FROM_RELATION_CHANGED:
        case AccessibleEventId::CONTENT_FLOWS_TO_RELATION_CHANGED:
            // these are events where both the old and the new value contain child references
            implTranslateChildEventValue( _rEvent.OldValue, _rTranslatedEvent.OldValue );
            implTranslateChildEventValue( _rEvent.NewValue, _rTranslatedEvent.NewValue );
            break;

        case AccessibleEventId::NAME_CHANGED:
        case AccessibleEventId::DESCRIPTION_CHANGED:
        case AccessibleEventId::ACTION_CHANGED:
        case AccessibleEventId::STATE_CHANGED:
        case AccessibleEventId::BOUNDRECT_CHANGED:
        case AccessibleEventId::INVALIDATE_ALL_CHILDREN:
        case AccessibleEventId::SELECTION_CHANGED:
        case AccessibleEventId::VISIBLE_DATA_CHANGED:
        case AccessibleEventId::VALUE_CHANGED:
        case AccessibleEventId::MEMBER_OF_RELATION_CHANGED:
        case AccessibleEventId::CARET_CHANGED:
        case AccessibleEventId::TEXT_CHANGED:
        case AccessibleEventId::HYPERTEXT_CHANGED:
        case AccessibleEventId::TABLE_CAPTION_CHANGED:
        case AccessibleEventId::TABLE_COLUMN_DESCRIPTION_CHANGED:
        case AccessibleEventId::TABLE_COLUMN_HEADER_CHANGED:
        case AccessibleEventId::TABLE_MODEL_CHANGED:
        case AccessibleEventId::TABLE_ROW_DESCRIPTION_CHANGED:
        case AccessibleEventId::TABLE_ROW_HEADER_CHANGED:
        case AccessibleEventId::TABLE_SUMMARY_CHANGED:
        // these Ids are also missed: SUB_WINDOW_OF_RELATION_CHANGED & TEXT_ATTRIBUTE_CHANGED
        case AccessibleEventId::TEXT_SELECTION_CHANGED:
            // nothing to translate
            break;

        default:
            OSL_FAIL( "OWrappedAccessibleChildrenManager::translateAccessibleEvent: unknown (or unexpected) event id!" );
            break;
    }
}


void OWrappedAccessibleChildrenManager::handleChildNotification( const AccessibleEventObject& _rEvent )
{
    if ( AccessibleEventId::INVALIDATE_ALL_CHILDREN == _rEvent.EventId )
    {   // clear our child map
        invalidateAll( );
    }
    else if ( AccessibleEventId::CHILD == _rEvent.EventId )
    {
        // check if the removed or replaced element is cached
        Reference< XAccessible > xRemoved;
        if ( _rEvent.OldValue >>= xRemoved )
            removeFromCache( xRemoved );
    }
}


void SAL_CALL OWrappedAccessibleChildrenManager::disposing( const EventObject& _rSource )
{
    // this should come from one of the inner XAccessible's of our children
    Reference< XAccessible > xSource( _rSource.Source, UNO_QUERY );
    AccessibleMap::iterator aDisposedPos = m_aChildrenMap.find( xSource );
#if OSL_DEBUG_LEVEL > 0
    if ( m_aChildrenMap.end() == aDisposedPos )
        OSL_FAIL( "OWrappedAccessibleChildrenManager::disposing: where did this come from?" );
#endif
    if ( m_aChildrenMap.end() != aDisposedPos )
    {
        m_aChildrenMap.erase( aDisposedPos );
    }
}

OAccessibleWrapper::OAccessibleWrapper(
    const rtl::Reference<comphelper::OAccessible>& rpInnerAccessible,
    const rtl::Reference<comphelper::OAccessible>& rpParentAccessible)
    : m_pParentAccessible(rpParentAccessible)
    , m_pInnerAccessible(rpInnerAccessible)
    // initialize the mapper for our children
    , m_xChildMapper(new OWrappedAccessibleChildrenManager)
    , m_nNotifierClient(0)
{
    assert(m_pInnerAccessible.is());

    // determine if we're allowed to cache children
    sal_Int64 aStates = m_pInnerAccessible->getAccessibleStateSet();
    m_xChildMapper->setTransientChildren(aStates & AccessibleStateType::MANAGES_DESCENDANTS);

    osl_atomic_increment(&m_refCount);
    {
        m_xChildMapper->setOwningAccessible(this);

        // add as event listener to the inner accessible, because we want to be notified of disposals
        m_pInnerAccessible->addEventListener(this);

        // add as accessible event listener to the inner accessible, because we want to multiplex the AccessibleEvents
        m_pInnerAccessible->addAccessibleEventListener(this);
    }
    osl_atomic_decrement(&m_refCount);
}


OAccessibleWrapper::~OAccessibleWrapper( )
{
    if (!rBHelper.bDisposed)
    {
        acquire();  // to prevent duplicate dtor calls
        dispose();
    }
}

Any OAccessibleWrapper::queryInterface( const Type& _rType )
{
    // #111089# instead of the inner XAccessible the proxy XAccessible must be returned
    Any aReturn = ImplInheritanceHelper::queryInterface(_rType);
    if ( !aReturn.hasValue() )
        aReturn = m_pInnerAccessible->queryInterface(_rType);

    return aReturn;
}

css::awt::Rectangle OAccessibleWrapper::implGetBounds() { return m_pInnerAccessible->getBounds(); }

void SAL_CALL OAccessibleWrapper::notifyEvent(const AccessibleEventObject& _rEvent)
{
#if OSL_DEBUG_LEVEL > 0
    if ( AccessibleEventId::STATE_CHANGED == _rEvent.EventId )
    {
        bool bChildTransienceChanged = false;
        sal_Int64 nChangeState = 0;
        if ( _rEvent.OldValue >>= nChangeState )
            bChildTransienceChanged = bChildTransienceChanged || AccessibleStateType::MANAGES_DESCENDANTS == nChangeState;
        if ( _rEvent.NewValue >>= nChangeState )
            bChildTransienceChanged = bChildTransienceChanged || AccessibleStateType::MANAGES_DESCENDANTS == nChangeState;
        OSL_ENSURE( !bChildTransienceChanged, "OAccessibleWrapper::notifyEvent: MANAGES_DESCENDANTS is not expected to change during runtime!" );
            // if this asserts, then we would need to update our m_bTransientChildren flag here,
            // as well as (potentially) our child cache
    }
#endif
    AccessibleEventObject aTranslatedEvent( _rEvent );

    {
        ::osl::MutexGuard aGuard(rBHelper.rMutex);

        // translate the event
        queryInterface( cppu::UnoType<XInterface>::get() ) >>= aTranslatedEvent.Source;
        m_xChildMapper->translateAccessibleEvent( _rEvent, aTranslatedEvent );

        // see if any of these notifications affect our child manager
        m_xChildMapper->handleChildNotification( _rEvent );

        if (aTranslatedEvent.NewValue == Reference<XAccessible>(m_pInnerAccessible))
            aTranslatedEvent.NewValue <<= aTranslatedEvent.Source;
        if (aTranslatedEvent.OldValue == Reference<XAccessible>(m_pInnerAccessible))
            aTranslatedEvent.OldValue <<= aTranslatedEvent.Source;
    }

    notifyTranslatedEvent( aTranslatedEvent );
}

void SAL_CALL OAccessibleWrapper::dispose()
{
    ::osl::MutexGuard aGuard(rBHelper.rMutex);

    // stop multiplexing events
    m_pInnerAccessible->removeAccessibleEventListener(this);

    // dispose the child cache/map
    m_xChildMapper->dispose();

    // dispose our inner accessible
    // before we do this, remove ourself as listener - else in disposing( EventObject ), we
    // would dispose ourself a second time
    m_pInnerAccessible->removeEventListener(this);
    m_pInnerAccessible->dispose();

    ImplInheritanceHelper::dispose();
}

sal_Int64 SAL_CALL OAccessibleWrapper::getAccessibleChildCount()
{
    return m_pInnerAccessible->getAccessibleChildCount();
}

rtl::Reference<comphelper::OAccessible> OAccessibleWrapper::GetAccessibleChild(sal_Int64 i)
{
    // get the child of the wrapped component
    rtl::Reference<comphelper::OAccessible> pInnerChild = m_pInnerAccessible->GetAccessibleChild(i);
    return m_xChildMapper->getAccessibleWrapperFor(pInnerChild);
}

rtl::Reference<comphelper::OAccessible> OAccessibleWrapper::GetAccessibleParent()
{
    return m_pParentAccessible;
}

sal_Int64 SAL_CALL OAccessibleWrapper::getAccessibleIndexInParent()
{
    return m_pInnerAccessible->getAccessibleIndexInParent();
}

sal_Int16 SAL_CALL OAccessibleWrapper::getAccessibleRole()
{
    return m_pInnerAccessible->getAccessibleRole();
}

OUString SAL_CALL OAccessibleWrapper::getAccessibleDescription()
{
    return m_pInnerAccessible->getAccessibleDescription();
}

OUString SAL_CALL OAccessibleWrapper::getAccessibleName()
{
    return m_pInnerAccessible->getAccessibleName();
}

rtl::Reference<AccessibleRelationSetHelper> OAccessibleWrapper::GetAccessibleRelationSet()
{
    return m_pInnerAccessible->GetAccessibleRelationSet();
        // TODO: if this relation set would contain relations to siblings, we would normally need
        // to wrap them, too...
}

sal_Int64 SAL_CALL OAccessibleWrapper::getAccessibleStateSet()
{
    return m_pInnerAccessible->getAccessibleStateSet();
}

Locale SAL_CALL OAccessibleWrapper::getLocale() { return m_pInnerAccessible->getLocale(); }

rtl::Reference<comphelper::OAccessible>
OAccessibleWrapper::GetAccessibleAtPoint(const css::awt::Point& rPoint)
{
    rtl::Reference<comphelper::OAccessible> pAccAtPoint
        = m_pInnerAccessible->GetAccessibleAtPoint(rPoint);
    if (pAccAtPoint.is())
        return m_xChildMapper->getAccessibleWrapperFor(pAccAtPoint);

    return {};
}

css::awt::Point SAL_CALL OAccessibleWrapper::getLocationOnScreen()
{
    return m_pInnerAccessible->getLocationOnScreen();
}

void SAL_CALL OAccessibleWrapper::grabFocus() { m_pInnerAccessible->grabFocus(); }

sal_Int32 SAL_CALL OAccessibleWrapper::getForeground()
{
    return m_pInnerAccessible->getForeground();
}

sal_Int32 SAL_CALL OAccessibleWrapper::getBackground()
{
    return m_pInnerAccessible->getBackground();
}

void OAccessibleWrapper::notifyTranslatedEvent(const AccessibleEventObject& _rEvent)
{
    if ( m_nNotifierClient )
        AccessibleEventNotifier::addEvent( m_nNotifierClient, _rEvent );
}

void SAL_CALL OAccessibleWrapper::addAccessibleEventListener(
    const Reference<XAccessibleEventListener>& _rxListener)
{
    ::osl::MutexGuard aGuard( m_aMutex );
    if ( !m_nNotifierClient )
        m_nNotifierClient = AccessibleEventNotifier::registerClient( );
    AccessibleEventNotifier::addEventListener( m_nNotifierClient, _rxListener );
}

void SAL_CALL OAccessibleWrapper::removeAccessibleEventListener(
    const Reference<XAccessibleEventListener>& _rxListener)
{
    ::osl::MutexGuard aGuard( m_aMutex );
    if ( m_nNotifierClient )
    {
        if ( 0 == AccessibleEventNotifier::removeEventListener( m_nNotifierClient, _rxListener ) )
        {
            AccessibleEventNotifier::TClientId nId( m_nNotifierClient );
            m_nNotifierClient = 0;
            AccessibleEventNotifier::revokeClient( nId );
        }
    }
}

void OAccessibleWrapper::implDisposing(const css::lang::EventObject* pEvent)
{
    AccessibleEventNotifier::TClientId nClientId( 0 );

    // --- <mutex lock> -----------------------------------------
    {
        ::osl::MutexGuard aGuard( m_aMutex );

        // prepare notifying our AccessibleListeners
        if ( m_nNotifierClient )
        {
            nClientId = m_nNotifierClient;
            m_nNotifierClient = 0;
        }
    }
    // --- </mutex lock> -----------------------------------------

    if (pEvent && pEvent->Source == Reference<XInterface>(m_pInnerAccessible->getXWeak()))
    {
        // it's our inner context which is dying -> dispose ourself if necessary
        if (!rBHelper.bDisposed && !rBHelper.bInDispose)
            dispose();
    }

    // notify the disposal
    if ( nClientId )
        AccessibleEventNotifier::revokeClientNotifyDisposing( nClientId, *this );
}

void SAL_CALL OAccessibleWrapper::disposing() { implDisposing(nullptr); }

void SAL_CALL OAccessibleWrapper::disposing(const css::lang::EventObject& rEvent)
{
    assert(rEvent.Source == Reference<XInterface>(m_pInnerAccessible->getXWeak())
           && "OAccessibleWrapper::disposing called with event source that's not the "
              "wrapped a11y context");

    implDisposing(&rEvent);
}
}   // namespace accessibility


/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
