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

#include <com/sun/star/i18n/XExtendedTransliteration.hpp>
#include <cppuhelper/implbase.hxx>
#include <com/sun/star/lang/XServiceInfo.hpp>
#include <rtl/ref.hxx>
#include <sal/types.h>
#include <i18npool/i18npooldllapi.h>
#include <boost/container/small_vector.hpp>

namespace com::sun::star::i18n { class XLocaleData; }
namespace cpo::uno { class XComponentContext; }

namespace i18npool {

class transliteration_commonclass;

class I18NPOOL_DLLPUBLIC TransliterationImpl final : public cppu::WeakImplHelper
<
    css::i18n::XExtendedTransliteration,
    css::lang::XServiceInfo
>
{
public:
    // Constructors
    TransliterationImpl(const cpo::uno::Reference < cpo::uno::XComponentContext >& xContext);
    // Destructor
    virtual ~TransliterationImpl() override;

    TransliterationImpl& operator=(TransliterationImpl const &) = delete; //MSVC workaround
    TransliterationImpl( TransliterationImpl const&) = delete; //MSVC workaround
  
    // Methods
    virtual OUString getName(  ) override ;
    virtual sal_Int16 getType(  ) override ;

    virtual void loadModule( css::i18n::TransliterationModules modName, const css::lang::Locale& rLocale ) override ;
    virtual void loadModuleNew( const cpo::uno::Sequence< css::i18n::TransliterationModulesNew >& modName,
        const css::lang::Locale& rLocale ) override ;
    virtual void loadModuleByImplName( const OUString& implName,
        const css::lang::Locale& rLocale ) override;
    virtual void loadModulesByImplNames(const cpo::uno::Sequence< OUString >& modNamelist,
        const css::lang::Locale& rLocale) override;

    virtual cpo::uno::Sequence< OUString > getAvailableModules(
        const css::lang::Locale& rLocale, sal_Int16 sType ) override;

    virtual OUString transliterate( const OUString& inStr, sal_Int32 startPos, sal_Int32 nCount,
        cpo::uno::Sequence< sal_Int32 >& offset  ) override ;

    virtual OUString folding( const OUString& inStr, sal_Int32 startPos, sal_Int32 nCount,
        cpo::uno::Sequence< sal_Int32 >& offset ) override;

    // Methods in XExtendedTransliteration
    virtual OUString transliterateString2String( const OUString& inStr, sal_Int32 startPos, sal_Int32 nCount ) override ;
    virtual OUString transliterateChar2String( sal_Unicode inChar ) override ;
    virtual sal_Unicode transliterateChar2Char( sal_Unicode inChar ) override ;

    virtual bool equals( const OUString& str1, sal_Int32 pos1, sal_Int32 nCount1,
        sal_Int32& nMatch1, const OUString& str2, sal_Int32 pos2, sal_Int32 nCount2, sal_Int32& nMatch2 ) override;
    virtual cpo::uno::Sequence< OUString > transliterateRange( const OUString& str1,
        const OUString& str2 ) override ;

    virtual sal_Int32 compareSubstring( const OUString& s1, sal_Int32 off1, sal_Int32 len1,
        const OUString& s2, sal_Int32 off2, sal_Int32 len2) override;

    virtual sal_Int32 compareString( const OUString& s1, const OUString& s2) override;

    //XServiceInfo
    virtual OUString getImplementationName() override;
    virtual bool supportsService(const OUString& ServiceName) override;
    virtual cpo::uno::Sequence< OUString > getSupportedServiceNames() override;

    OUString transliterate( const OUString& inStr, sal_Int32 startPos, sal_Int32 nCount,
        boost::container::small_vector< sal_Int32, 64 >& offset );

private:
#define maxCascade 27
    rtl::Reference< transliteration_commonclass > bodyCascade[maxCascade];
    sal_Int16 numCascade;
    bool caseignoreOnly;
    cpo::uno::Reference< cpo::uno::XComponentContext > mxContext;
    cpo::uno::Reference< css::i18n::XLocaleData > mxLocaledata;
    rtl::Reference< transliteration_commonclass > caseignore;

    /// @throws cpo::uno::RuntimeException
    bool loadModuleByName( std::u16string_view implName,
        rtl::Reference<transliteration_commonclass> & body, const css::lang::Locale& rLocale);

    void clear();

    /// @throws cpo::uno::RuntimeException
    void loadBody( OUString const &implName,
        rtl::Reference< transliteration_commonclass >& body );

    /// @throws cpo::uno::RuntimeException
    cpo::uno::Sequence< OUString > getRange(
        const cpo::uno::Sequence< OUString > &inStrs,
        sal_Int32 length, const sal_Int16 _nCascade);
};

}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
