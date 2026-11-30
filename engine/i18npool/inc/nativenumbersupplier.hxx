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
#pragma once

#include <com/sun/star/i18n/XNativeNumberSupplier2.hpp>
#include <com/sun/star/i18n/NativeNumberXmlAttributes.hpp>
#include <cppuhelper/implbase.hxx>
#include <com/sun/star/lang/XServiceInfo.hpp>
#include <rtl/ref.hxx>
#include <boost/container/small_vector.hpp>

namespace i18npool { class CharacterClassification; }

namespace i18npool {

//      ----------------------------------------------------
//      class NativeNumberSupplierService
//      ----------------------------------------------------
class NativeNumberSupplierService final : public cppu::WeakImplHelper
<
        css::i18n::XNativeNumberSupplier2,
        css::lang::XServiceInfo
>
{
public:
        NativeNumberSupplierService();

        // Methods
        virtual OUString getNativeNumberString( const OUString& aNumberString,
                const css::lang::Locale& aLocale, sal_Int16 nNativeNumberMode ) override;

        virtual bool isValidNatNum( const css::lang::Locale& rLocale,
                sal_Int16 nNativeNumberMode ) override { return isValidNatNumImpl(rLocale, nNativeNumberMode); }

        virtual css::i18n::NativeNumberXmlAttributes convertToXmlAttributes(
                const css::lang::Locale& aLocale, sal_Int16 nNativeNumberMode ) override;

        virtual sal_Int16 convertFromXmlAttributes(
                const css::i18n::NativeNumberXmlAttributes& aAttr ) override;

        // XNativeNumberSupplier2
        virtual OUString getNativeNumberStringParams(
            const OUString& rNumberString, const css::lang::Locale& rLocale,
            sal_Int16 nNativeNumberMode, const OUString& rNativeNumberParams) override;

        //XServiceInfo
        virtual OUString getImplementationName() override;
        virtual bool supportsService(const OUString& ServiceName) override;
        virtual cpo::uno::Sequence< OUString > getSupportedServiceNames() override;

        // following methods are not for XNativeNumberSupplier, they are for calling from transliterations
        /// @throws cpo::uno::RuntimeException
        OUString getNativeNumberString(const OUString& rNumberString,
                                       const css::lang::Locale& rLocale,
                                       sal_Int16 nNativeNumberMode,
                                       boost::container::small_vector< sal_Int32, 64 >* pOffset,
                                       std::u16string_view rNativeNumberParams = std::u16string_view());
        /// @throws cpo::uno::RuntimeException
        static sal_Unicode getNativeNumberChar( const sal_Unicode inChar,
                const css::lang::Locale& aLocale, sal_Int16 nNativeNumberMode ) ;

private:
        static bool isValidNatNumImpl( const css::lang::Locale& aLocale,
                sal_Int16 nNativeNumberMode );
        css::lang::Locale aLocale;
        mutable rtl::Reference< i18npool::CharacterClassification > xCharClass;
};

}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
