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

#pragma once

#include <config_options.h>
#include <sal/config.h>

#include <map>

#include <com/sun/star/accessibility/XAccessible.hpp>
#include <com/sun/star/accessibility/XAccessibleComponent.hpp>
#include <com/sun/star/accessibility/XAccessibleContext.hpp>
#include <com/sun/star/accessibility/XAccessibleEventBroadcaster.hpp>
#include <com/sun/star/accessibility/XAccessibleEventListener.hpp>
#include <cppuhelper/compbase.hxx>
#include <cppuhelper/implbase.hxx>
#include <cppuhelper/basemutex.hxx>
#include <comphelper/uno3.hxx>
#include <cppuhelper/interfacecontainer.h>
#include <comphelper/accessibleeventnotifier.hxx>
#include <rtl/ref.hxx>
#include <unotools/weakref.hxx>

namespace accessibility
{

//= OAccessibleWrapper

class OWrappedAccessibleChildrenManager;

using OAccessibleWrapper_Base = cppu::WeakComponentImplHelper<
    css::accessibility::XAccessible, css::accessibility::XAccessibleComponent,
    css::accessibility::XAccessibleContext, css::accessibility::XAccessibleEventBroadcaster,
    css::accessibility::XAccessibleEventListener>;

/** a class which wraps an XAccessible and its XAccessibleContext.
 *
    <p>The methods of the XAccessibleContext interface are implemented using the
       inner context (such as getAccessibleChild*).</p>

    <p>Children of the inner XAccessibleContext are wrapped, too.</p>

    <p>AccessibleEvents fired by the inner context are multiplexed, especially, any references to
    children in such events are translated. This means that even in such events, no un-wrapped object
    will ever leave this class - if the inner context notifies a child event, the child passed
    to the event is wrapped</p>
*/
class OAccessibleWrapper final : public cppu::BaseMutex, public OAccessibleWrapper_Base
{
private:
    css::uno::Reference< css::accessibility::XAccessible >
            m_xParentAccessible;

    /// the accessible we're wrapping (properly typed, in opposite to m_xInnerComponent)
    css::uno::Reference< css::accessibility::XAccessible >
            m_xInnerAccessible;
    /// XAccessibleContext interface of the accessible
    css::uno::Reference<css::accessibility::XAccessibleContext> m_xInnerContext;

    // XComponent interface of the inner accessible
    css::uno::Reference<css::lang::XComponent> m_xInnerComponent;

    // for mapping children from our inner context to our callers
    rtl::Reference<OWrappedAccessibleChildrenManager> m_xChildMapper;
    // for notifying AccessibleEvents
    ::comphelper::AccessibleEventNotifier::TClientId m_nNotifierClient;

public:
    /** ctor

        @param _rxInnerAccessible
            the object to wrap

        @param _rxParentAccessible
            The XAccessible which is our parent
    */
    OAccessibleWrapper(
        const css::uno::Reference< css::accessibility::XAccessible >& _rxInnerAccessible,
        const css::uno::Reference< css::accessibility::XAccessible >& _rxParentAccessible
    );
    virtual css::uno::Any SAL_CALL queryInterface(const css::uno::Type& aType) override;

    // XComponent
    virtual void SAL_CALL dispose() override;

    // XEventListener
    virtual void SAL_CALL disposing(const css::lang::EventObject& rEvent) override final;

    // WeakComponentImplHelper
    void SAL_CALL disposing() override final;

    // XAccessibleContext
    virtual sal_Int64 SAL_CALL getAccessibleChildCount(  ) override final;
    virtual css::uno::Reference< css::accessibility::XAccessible > SAL_CALL getAccessibleChild( sal_Int64 i ) override final;
    virtual css::uno::Reference< css::accessibility::XAccessible > SAL_CALL getAccessibleParent(  ) override final;
    virtual sal_Int64 SAL_CALL getAccessibleIndexInParent(  ) override;
    virtual sal_Int16 SAL_CALL getAccessibleRole(  ) override final;
    virtual OUString SAL_CALL getAccessibleDescription(  ) override final;
    virtual OUString SAL_CALL getAccessibleName(  ) override final;
    virtual css::uno::Reference< css::accessibility::XAccessibleRelationSet > SAL_CALL getAccessibleRelationSet(  ) override final;
    virtual sal_Int64 SAL_CALL getAccessibleStateSet(  ) override final;
    virtual css::lang::Locale SAL_CALL getLocale(  ) override final;

    // XAccessibleComponent
    virtual sal_Bool SAL_CALL containsPoint(const ::css::awt::Point& rPoint) override;
    virtual css::uno::Reference<css::accessibility::XAccessible>
        SAL_CALL getAccessibleAtPoint(const css::awt::Point& rPoint) override;
    virtual css::awt::Rectangle SAL_CALL getBounds() override;
    virtual css::awt::Point SAL_CALL getLocation() override;
    virtual css::awt::Point SAL_CALL getLocationOnScreen() override;
    virtual css::awt::Size SAL_CALL getSize() override;
    virtual void SAL_CALL grabFocus() override;
    virtual sal_Int32 SAL_CALL getForeground() override;
    virtual sal_Int32 SAL_CALL getBackground() override;

    // XAccessibleEventBroadcaster
    virtual void SAL_CALL addAccessibleEventListener( const css::uno::Reference< css::accessibility::XAccessibleEventListener >& xListener ) override final;
    virtual void SAL_CALL removeAccessibleEventListener( const css::uno::Reference< css::accessibility::XAccessibleEventListener >& xListener ) override final;

    // XAccessibleEventListener
    virtual void SAL_CALL
    notifyEvent(const css::accessibility::AccessibleEventObject& aEvent) override final;

protected:
    virtual css::uno::Reference<css::accessibility::XAccessibleContext>
        SAL_CALL getAccessibleContext() override final;

protected:
    virtual ~OAccessibleWrapper() override;

private:
    OAccessibleWrapper(const OAccessibleWrapper&) = delete;
    OAccessibleWrapper& operator=(const OAccessibleWrapper&) = delete;

    css::uno::Reference<css::accessibility::XAccessibleComponent> getAccessibleComponent() const;

    /** notify an accessible event which has been translated (if necessary) */
    void notifyTranslatedEvent(const css::accessibility::AccessibleEventObject& _rEvent);

    // helper method for both 'disposing' methods
    void implDisposing(const css::lang::EventObject* pEvent);
};

//= OWrappedAccessibleChildrenManager


typedef ::std::map  <   css::uno::Reference< css::accessibility::XAccessible >
                    ,   rtl::Reference<OAccessibleWrapper >
                    >   AccessibleMap;
                    // TODO: think about if we should hold these objects weak

typedef ::cppu::WeakImplHelper<   css::lang::XEventListener
                              >   OWrappedAccessibleChildrenManager_Base;
/** manages wrapping XAccessible's to XAccessible's
*/
class OWrappedAccessibleChildrenManager final : public OWrappedAccessibleChildrenManager_Base
{
    css::uno::WeakReference< css::accessibility::XAccessible >
                            m_aOwningAccessible;    // the XAccessible which belongs to the XAccessibleContext which we work for
    AccessibleMap           m_aChildrenMap;         // for caching children
    bool                    m_bTransientChildren;   // are we prohibited to cache our children?

public:
    /// ctor
    OWrappedAccessibleChildrenManager();

    /** specifies if the children are to be considered transient (i.e.: not cached)
        <p>to be called only once per lifetime</p>
    */
    void    setTransientChildren( bool _bSet );

    /** sets the XAccessible which belongs to the XAccessibleContext which we work for
        <p>to be called only once per lifetime</p>
    */
    void    setOwningAccessible( const css::uno::Reference< css::accessibility::XAccessible >& _rxAcc );

    /// retrieves a wrapper for the given accessible
    css::uno::Reference< css::accessibility::XAccessible >
            getAccessibleWrapperFor(
                const css::uno::Reference< css::accessibility::XAccessible >& _rxKey
            );

    /// erases the given key from the map (if it is present there)
    void    removeFromCache( const css::uno::Reference< css::accessibility::XAccessible >& _rxKey );

    /// invalidates (i.e. empties) the map
    void    invalidateAll( );

    /** disposes (i.e. clears) the manager

        <p>Note that the XAccessibleContext's of the mapped XAccessible objects are disposed, too.</p>
    */
    void    dispose();

    /** handles a notification as got from the parent of the children we're managing
        <p>This applies only to the notifications which have a direct impact on our map.</p>
    */
    void    handleChildNotification( const css::accessibility::AccessibleEventObject& _rEvent );

    /** translates events as got from the parent of the children we're managing
        <p>This applies only to the notifications which deal with child objects which we manage.</p>
    */
    void    translateAccessibleEvent(
        const   css::accessibility::AccessibleEventObject& _rEvent,
                css::accessibility::AccessibleEventObject& _rTranslatedEvent
    );

private:
    // XEventListener
    virtual void SAL_CALL disposing( const css::lang::EventObject& Source ) override;

    void    implTranslateChildEventValue( const css::uno::Any& _rInValue, css::uno::Any& _rOutValue );

    virtual ~OWrappedAccessibleChildrenManager( ) override;

    OWrappedAccessibleChildrenManager( const OWrappedAccessibleChildrenManager& ) = delete;
    OWrappedAccessibleChildrenManager& operator=( const OWrappedAccessibleChildrenManager& ) = delete;
};


}   // namespace accessibility

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
