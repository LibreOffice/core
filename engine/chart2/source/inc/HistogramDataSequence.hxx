/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include "ModifyListenerHelper.hxx"

#include <osl/mutex.hxx>
#include <rtl/ref.hxx>
#include <rtl/ustring.hxx>

#include <comphelper/broadcasthelper.hxx>
#include <comphelper/compbase.hxx>
#include <comphelper/proparrhlp.hxx>
#include <comphelper/propertycontainer.hxx>
#include <comphelper/uno3.hxx>

#include <com/sun/star/chart2/data/XDataSequence.hpp>
#include <com/sun/star/chart2/data/XNumericalDataSequence.hpp>
#include <com/sun/star/chart2/data/XTextualDataSequence.hpp>
#include <com/sun/star/lang/XServiceInfo.hpp>
#include <cpo/uno/Any.h>
#include <cpo/uno/Sequence.h>
#include <com/sun/star/util/XCloneable.hpp>
#include <com/sun/star/util/XModifyBroadcaster.hpp>
#include <com/sun/star/util/XModifyListener.hpp>

namespace chart
{
class ModifyEventForwarder;

typedef ::comphelper::WeakComponentImplHelper<
    css::chart2::data::XDataSequence, css::chart2::data::XNumericalDataSequence,
    css::chart2::data::XTextualDataSequence, css::util::XCloneable, css::util::XModifyBroadcaster,
    css::lang::XServiceInfo, css::util::XModifyListener>
    HistogramDataSequence_Base;

/** Lazy XDataSequence that yields either bin labels or bin frequencies derived
    from a raw data source. Recomputes when the source changes. */
class HistogramDataSequence final
    : public HistogramDataSequence_Base,
      public ::comphelper::OMutexAndBroadcastHelper,
      public ::comphelper::OPropertyContainer,
      public ::comphelper::OPropertyArrayUsageHelper<HistogramDataSequence>
{
public:
    using ::comphelper::WeakComponentImplHelperBase::disposing;
    explicit HistogramDataSequence(
        const cpo::uno::Reference<css::chart2::data::XDataSequence>& xRawData, bool bIsCategory,
        sal_Int32 nFrequencyType = 0, double fBinWidth = 0.0, sal_Int32 nBinCount = 0,
        bool bUseUnderflowBin = false, double fUnderflowBinValue = 0.0,
        bool bUseOverflowBin = false, double fOverflowBinValue = 0.0);
    virtual ~HistogramDataSequence() override;

    void setBinningParameters(sal_Int32 nFrequencyType, double fBinWidth, sal_Int32 nBinCount,
                              bool bUseUnderflowBin, double fUnderflowBinValue,
                              bool bUseOverflowBin, double fOverflowBinValue);

    static void sortDecreasing(); // static for now to make the compiler happy

    /// declare XServiceInfo methods
    virtual OUString getImplementationName() override;
    virtual bool supportsService(const OUString& ServiceName) override;
    virtual cpo::uno::Sequence<OUString> getSupportedServiceNames() override;

    /// declare XInterface methods
    DECLARE_XINTERFACE()

    /// merge XTypeProvider implementations
    DECLARE_XTYPEPROVIDER()

    /// declare property methods
    /// @see css::beans::XPropertySet
    virtual cpo::uno::Reference<css::beans::XPropertySetInfo> getPropertySetInfo() override;
    virtual ::cppu::IPropertyArrayHelper& getInfoHelper() override;
    virtual ::cppu::IPropertyArrayHelper* createArrayHelper() const override;
    virtual void setPropertyValue( const ::rtl::OUString& aPropertyName, const ::cpo::uno::Any& aValue ) override;
    virtual ::cpo::uno::Any getPropertyValue( const ::rtl::OUString& PropertyName ) override;
    virtual void addPropertyChangeListener( const ::rtl::OUString& aPropertyName, const ::cpo::uno::Reference< ::css::beans::XPropertyChangeListener >& xListener ) override;
    virtual void removePropertyChangeListener( const ::rtl::OUString& aPropertyName, const ::cpo::uno::Reference< ::css::beans::XPropertyChangeListener >& aListener ) override;
    virtual void addVetoableChangeListener( const ::rtl::OUString& PropertyName, const ::cpo::uno::Reference< ::css::beans::XVetoableChangeListener >& aListener ) override;
    virtual void removeVetoableChangeListener( const ::rtl::OUString& PropertyName, const ::cpo::uno::Reference< ::css::beans::XVetoableChangeListener >& aListener ) override;

    // XDataSequence
    cpo::uno::Sequence<cpo::uno::Any> getData() override;
    OUString getSourceRangeRepresentation() override;
    cpo::uno::Sequence<OUString>
    generateLabel(css::chart2::data::LabelOrigin nLabelOrigin) override;
    sal_Int32 getNumberFormatKeyByIndex(sal_Int32 nIndex) override;

    // XNumericalDataSequence
    /// @see css::chart::data::XNumericalDataSequence
    virtual cpo::uno::Sequence<double> getNumericalData() override;

    // XTextualDataSequence
    /// @see css::chart::data::XTextualDataSequence
    virtual cpo::uno::Sequence<OUString> getTextualData() override;

    // XCloneable
    /// @see css::util::XCloneable
    virtual cpo::uno::Reference<css::util::XCloneable> createClone() override;

    // XModifyListener
    /// @see css::util::XModifyListener
    virtual void
    addModifyListener(const cpo::uno::Reference<css::util::XModifyListener>& aListener) override;
    virtual void
    removeModifyListener(const cpo::uno::Reference<css::util::XModifyListener>& aListener) override;
    virtual void modified(const css::lang::EventObject& aEvent) override;
    virtual void disposing(const css::lang::EventObject& Source) override;

private:
    void ensureCalculated();

    rtl::Reference<ModifyEventForwarder> m_xModifyEventForwarder;
    OUString m_sRole;
    cpo::uno::Sequence<OUString> mxLabels;
    cpo::uno::Sequence<cpo::uno::Any> mxValues;
    cpo::uno::Reference<css::chart2::data::XDataSequence> m_xRawData;
    const bool m_bIsCategory;
    bool m_bIsDirty;

    // Binning parameters captured at construction (from the owning HistogramChartType).
    sal_Int32 m_nFrequencyType;
    double m_fBinWidth;
    sal_Int32 m_nBinCount;
    bool m_bUseUnderflowBin;
    double m_fUnderflowBinValue;
    bool m_bUseOverflowBin;
    double m_fOverflowBinValue;
};

} // namespace chart

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
