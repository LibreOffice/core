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

#include "clickableimage.hxx"
#include <formnavigation.hxx>

#include <com/sun/star/beans/PropertyChangeEvent.hpp>
#include <com/sun/star/beans/XPropertyChangeListener.hpp>
#include <com/sun/star/awt/XMouseListener.hpp>


namespace frm
{

class OImageButtonModel
        :public OClickableImageBaseModel
{
public:
    OImageButtonModel(
        const css::uno::Reference< css::uno::XComponentContext>& _rxFactory
    );
    OImageButtonModel(
        const OImageButtonModel* _pOriginal,
        const css::uno::Reference< css::uno::XComponentContext>& _rxFactory
    );
    virtual ~OImageButtonModel() override;

// css::lang::XServiceInfo
    OUString SAL_CALL getImplementationName() override
    { return u"com.sun.star.form.OImageButtonModel"_ustr; }

    virtual css::uno::Sequence<OUString> SAL_CALL getSupportedServiceNames() override;

// css::io::XPersistObject
    virtual OUString SAL_CALL getServiceName() override;
    virtual void SAL_CALL write(const css::uno::Reference< css::io::XObjectOutputStream>& _rxOutStream) override;
    virtual void SAL_CALL read(const css::uno::Reference< css::io::XObjectInputStream>& _rxInStream) override;

    // OControlModel's property handling
    virtual void describeFixedProperties(
        css::uno::Sequence< css::beans::Property >& /* [out] */ _rProps
    ) const override;

protected:
    virtual css::uno::Reference< css::util::XCloneable > SAL_CALL createClone(  ) override;
};

typedef ::cppu::ImplHelper2< css::awt::XMouseListener,
                             css::beans::XPropertyChangeListener > OImageButtonControl_BASE;
class OImageButtonControl : public OClickableImageBaseControl,
                            public OImageButtonControl_BASE,
                            public OFormNavigationHelper
{
    sal_Int16 m_nTargetUrlFeatureId;
    bool m_bEnabledByPropertyValue;
protected:
    // UNO Binding
    virtual css::uno::Sequence< css::uno::Type> _getTypes() override;
    // OFormNavigationHelper
    virtual void getSupportedFeatures(std::vector< sal_Int16 >& _rFeatureIds) override;
    virtual void featureStateChanged(sal_Int16 _nFeatureId, bool _bEnabled) override;
    virtual void allFeatureStatesChanged() override;
    virtual bool isEnabled(sal_Int16 _nFeatureId) const override;

    // XDispatchProviderInterception
    virtual void SAL_CALL registerDispatchProviderInterceptor(const css::uno::Reference< css::frame::XDispatchProviderInterceptor >& _rxInterceptor) override;
    virtual void SAL_CALL releaseDispatchProviderInterceptor(const css::uno::Reference< css::frame::XDispatchProviderInterceptor >& _rxInterceptor) override;

    // OClickableImageBaseControl
    virtual void actionPerformed_Impl(bool _bNotifyListener, const css::awt::MouseEvent& _rEvt) override;

public:
    explicit OImageButtonControl(const css::uno::Reference< css::uno::XComponentContext>& _rxFactory);

    // XServiceInfo
    OUString SAL_CALL getImplementationName() override
    { return u"com.sun.star.form.OImageButtonControl"_ustr; }

    virtual css::uno::Sequence<OUString> SAL_CALL getSupportedServiceNames() override;

    // UNO Binding
    DECLARE_UNO3_AGG_DEFAULTS(OImageButtonControl, OClickableImageBaseControl)
    virtual css::uno::Any SAL_CALL queryAggregation(const css::uno::Type& _rType) override;
    // XControl
    virtual sal_Bool SAL_CALL setModel(const css::uno::Reference< css::awt::XControlModel >& _rxModel) override;
    virtual void SAL_CALL setDesignMode(sal_Bool bOn) override;

    // XPropertyChangeListener
    virtual void SAL_CALL propertyChange(const css::beans::PropertyChangeEvent& _rEvent) override;

    // OComponentHelper
    virtual void SAL_CALL disposing() override;

    // XEventListener
    virtual void SAL_CALL disposing(const css::lang::EventObject& _rSource) override
    {
        OControl::disposing(_rSource);
        OFormNavigationHelper::disposing(_rSource);
    }

    // XMouseListener
    virtual void SAL_CALL mousePressed(const css::awt::MouseEvent& e) override;
    virtual void SAL_CALL mouseReleased(const css::awt::MouseEvent& e) override;
    virtual void SAL_CALL mouseEntered(const css::awt::MouseEvent& e) override;
    virtual void SAL_CALL mouseExited(const css::awt::MouseEvent& e) override;

    // prevent method hiding
    using OClickableImageBaseControl::disposing;

private:
    void modelFeatureUrlPotentiallyChanged();
    sal_Int16 getModelUrlFeatureId() const;
    void startOrStopModelPropertyListening(bool _bStart);
};


}   // namespace frm


/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
