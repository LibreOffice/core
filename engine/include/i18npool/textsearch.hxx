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

#include "i18npooldllapi.h"
#include <cppuhelper/implbase.hxx>
#include <com/sun/star/util/XTextSearch2.hpp>
#include <com/sun/star/lang/XServiceInfo.hpp>
#include <rtl/ref.hxx>
#include <unicode/uversion.h>
#include <boost/container/small_vector.hpp>

#include <unordered_map>
#include <memory>
#include <mutex>
#include <optional>

namespace com::sun::star::i18n { class XBreakIterator; }
namespace cpo::uno { class XComponentContext; }
namespace i18npool { class CharacterClassification; }
namespace i18npool { class TransliterationImpl; }
namespace U_ICU_NAMESPACE { class RegexMatcher; }

class WLevDistance;
typedef ::std::unordered_map< sal_Unicode, sal_Int32 > TextSearchJumpTable;

namespace i18npool
{

class I18NPOOL_DLLPUBLIC TextSearch final : public cppu::WeakImplHelper
<
    css::util::XTextSearch2,
    css::lang::XServiceInfo
>
{
    std::mutex m_aMutex;
    cpo::uno::Reference < cpo::uno::XComponentContext > m_xContext;

    css::util::SearchOptions2 aSrchPara;
    OUString sSrchStr;
    OUString sSrchStr2;

    mutable rtl::Reference< i18npool::CharacterClassification > xCharClass;

    rtl::Reference< i18npool::TransliterationImpl > xTranslit;
    rtl::Reference< i18npool::TransliterationImpl > xTranslit2;

    // define a function pointer for the different search methods
    typedef void
        (TextSearch::*FnSrch)( std::unique_lock<std::mutex>& rGuard, const OUString& searchStr,
                                sal_Int32 startPos, sal_Int32 endPos,
                                sal_Int32& rSubRegExpressions,
                                boost::container::small_vector<sal_Int32, 4>& rStartOffset,
                                boost::container::small_vector<sal_Int32, 4>& rEndOffset );

    FnSrch fnForward;
    FnSrch fnBackward;

    // to fix UX regression, U+0027 matches also U+2019 in non-regex search
    bool bSearchApostrophe;

    // Members and methods for the normal (Boyer-Moore) search
    std::optional<TextSearchJumpTable> pJumpTable;
    std::optional<TextSearchJumpTable> pJumpTable2;
    bool bIsForwardTab;
    bool bUsePrimarySrchStr;
    void MakeForwardTab();
    void MakeForwardTab2();
    void MakeBackwardTab();
    void MakeBackwardTab2();
    sal_Int32 GetDiff( const sal_Unicode ) const;
    /// @throws cpo::uno::RuntimeException
    void NSrchFrwrd( std::unique_lock<std::mutex>& rGuard, const OUString& searchStr,
                                sal_Int32 startPos, sal_Int32 endPos,
                                sal_Int32& rSubRegExpressions,
                                boost::container::small_vector<sal_Int32, 4>& rStartOffset,
                                boost::container::small_vector<sal_Int32, 4>& rEndOffset );
    /// @throws cpo::uno::RuntimeException
    void NSrchBkwrd( std::unique_lock<std::mutex>& rGuard, const OUString& searchStr,
                                sal_Int32 startPos, sal_Int32 endPos,
                                sal_Int32& rSubRegExpressions,
                                boost::container::small_vector<sal_Int32, 4>& rStartOffset,
                                boost::container::small_vector<sal_Int32, 4>& rEndOffset );

    // Members and methods for the regular expression search
    std::unique_ptr<U_ICU_NAMESPACE::RegexMatcher> pRegexMatcher;
    /// @throws cpo::uno::RuntimeException
    void RESrchFrwrd( std::unique_lock<std::mutex>& rGuard, const OUString& searchStr,
                                sal_Int32 startPos, sal_Int32 endPos,
                                sal_Int32& rSubRegExpressions,
                                boost::container::small_vector<sal_Int32, 4>& rStartOffset,
                                boost::container::small_vector<sal_Int32, 4>& rEndOffset );
    /// @throws cpo::uno::RuntimeException
    void RESrchBkwrd( std::unique_lock<std::mutex>& rGuard, const OUString& searchStr,
                                sal_Int32 startPos, sal_Int32 endPos,
                                sal_Int32& rSubRegExpressions,
                                boost::container::small_vector<sal_Int32, 4>& rStartOffset,
                                boost::container::small_vector<sal_Int32, 4>& rEndOffset );
    void RESrchPrepare( const css::util::SearchOptions2&);

    // Members and methods for the "Weight Levenshtein-Distance" search
    int nLimit;
    std::unique_ptr<WLevDistance> pWLD;
    cpo::uno::Reference < css::i18n::XBreakIterator > xBreak;
    /// @throws cpo::uno::RuntimeException
    void ApproxSrchFrwrd( std::unique_lock<std::mutex>& rGuard, const OUString& searchStr,
                                sal_Int32 startPos, sal_Int32 endPos,
                                sal_Int32& rSubRegExpressions,
                                boost::container::small_vector<sal_Int32, 4>& rStartOffset,
                                boost::container::small_vector<sal_Int32, 4>& rEndOffset );
    /// @throws cpo::uno::RuntimeException
    void ApproxSrchBkwrd( std::unique_lock<std::mutex>& rGuard, const OUString& searchStr,
                                sal_Int32 startPos, sal_Int32 endPos,
                                sal_Int32& rSubRegExpressions,
                                boost::container::small_vector<sal_Int32, 4>& rStartOffset,
                                boost::container::small_vector<sal_Int32, 4>& rEndOffset );

    // Members and methods for the wildcard search
    OUString    maWildcardReversePattern;
    OUString    maWildcardReversePattern2;
    sal_uInt32  mcWildcardEscapeChar;
    bool        mbWildcardAllowSubstring;
    /// @throws cpo::uno::RuntimeException
    void WildcardSrchFrwrd( std::unique_lock<std::mutex>& rGuard, const OUString& searchStr,
                                sal_Int32 startPos, sal_Int32 endPos,
                                sal_Int32& rSubRegExpressions,
                                boost::container::small_vector<sal_Int32, 4>& rStartOffset,
                                boost::container::small_vector<sal_Int32, 4>& rEndOffset );
    /// @throws cpo::uno::RuntimeException
    void WildcardSrchBkwrd( std::unique_lock<std::mutex>& rGuard, const OUString& searchStr,
                                sal_Int32 startPos, sal_Int32 endPos,
                                sal_Int32& rSubRegExpressions,
                                boost::container::small_vector<sal_Int32, 4>& rStartOffset,
                                boost::container::small_vector<sal_Int32, 4>& rEndOffset );

    bool IsDelimiter( const OUString& rStr, sal_Int32 nPos ) const;

public:
    explicit TextSearch(
        const cpo::uno::Reference < cpo::uno::XComponentContext >& rxContext );

    virtual ~TextSearch() override;

    // XTextSearch
    virtual void
        setOptions( const css::util::SearchOptions& options ) override;
    virtual css::util::SearchResult
        searchForward( const OUString& searchStr,
                        sal_Int32 startPos, sal_Int32 endPos ) override;
    virtual css::util::SearchResult
        searchBackward( const OUString& searchStr,
                        sal_Int32 startPos, sal_Int32 endPos ) override;

    // XTextSearch2
    virtual void
        setOptions2( const css::util::SearchOptions2& options ) override;

    //XServiceInfo
    virtual OUString getImplementationName() override;
    virtual bool supportsService(const OUString& ServiceName) override;
    virtual cpo::uno::Sequence< OUString > getSupportedServiceNames() override;

    void searchForward2( const OUString& searchStr, sal_Int32 startPos, sal_Int32 endPos,
                        sal_Int32& rSubRegExpressions,
                        boost::container::small_vector<sal_Int32, 4>& rStartOffset,
                        boost::container::small_vector<sal_Int32, 4>& rEndOffset);
    void searchBackward2( const OUString& searchStr, sal_Int32 startPos, sal_Int32 endPos,
                        sal_Int32& rSubRegExpressions,
                        boost::container::small_vector<sal_Int32, 4>& rStartOffset,
                        boost::container::small_vector<sal_Int32, 4>& rEndOffset);
};

} // namespace i18npool

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
