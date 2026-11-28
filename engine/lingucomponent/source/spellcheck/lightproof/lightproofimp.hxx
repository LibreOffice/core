/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */
#pragma once

#include <com/sun/star/container/XNameAccess.hpp>
#include <com/sun/star/lang/Locale.hpp>
#include <com/sun/star/lang/XInitialization.hpp>
#include <com/sun/star/lang/XServiceDisplayName.hpp>
#include <com/sun/star/lang/XServiceInfo.hpp>
#include <com/sun/star/linguistic2/ProofreadingResult.hpp>
#include <com/sun/star/linguistic2/XLinguServiceEventBroadcaster.hpp>
#include <com/sun/star/linguistic2/XProofreader.hpp>
#include <com/sun/star/linguistic2/XNumberText.hpp>
#include <com/sun/star/linguistic2/XSpellChecker.hpp>
#include <com/sun/star/linguistic2/XSupportedLocales.hpp>
#include <com/sun/star/util/XChangesListener.hpp>
#include <cppuhelper/implbase.hxx>

#include <map>
#include <memory>
#include <set>
#include <utility>
#include <vector>

#include <unicode/regex.h>

#include "lprfile.hxx"
#include "lpvm.hxx"

namespace lightproof
{
// A rule with its ICU pattern built on first use, or by the preload for a rule without a filter
// word. The matcher holds the state of a search, so it is made on its first use, after the pattern.
struct CompiledRule
{
    std::unique_ptr<icu::RegexPattern> pPattern;
    std::unique_ptr<icu::RegexMatcher> pMatcher;
    // The pattern text, which is also the rule's identifier for ignoreRule().
    OUString aIdentifier;
    // Whether the pattern was compiled, which leaves pPattern empty when it does not compile.
    bool bCompiled = false;
};

// A loaded rule package, with the option values in force for it.
struct Package
{
    std::shared_ptr<const RuleFile> pFile;
    std::vector<bool> aOptions;
    std::vector<CompiledRule> aRules;
    // Matchers for the package's pattern constants, in constant-pool order.
    std::vector<std::unique_ptr<icu::RegexMatcher>> aConstantMatchers;
};

// XProofreader already derives from XSupportedLocales, so it must not be
// listed again here.
class Lightproof final
    : public cppu::WeakImplHelper<css::linguistic2::XProofreader,
                                  css::linguistic2::XLinguServiceEventBroadcaster,
                                  css::lang::XServiceDisplayName, css::lang::XInitialization,
                                  css::lang::XServiceInfo>,
      public Host
{
public:
    Lightproof();
    ~Lightproof() override;

    Lightproof(const Lightproof&) = delete;
    Lightproof& operator=(const Lightproof&) = delete;

    // XSupportedLocales
    cpo::uno::Sequence<css::lang::Locale> getLocales() override;
    bool hasLocale(const css::lang::Locale& rLocale) override;

    // XProofreader
    bool isSpellChecker() override;
    css::linguistic2::ProofreadingResult
    doProofreading(const OUString& aDocumentIdentifier, const OUString& aText,
                   const css::lang::Locale& aLocale, sal_Int32 nStartOfSentencePosition,
                   sal_Int32 nSuggestedBehindEndOfSentencePosition,
                   const cpo::uno::Sequence<css::beans::PropertyValue>& aProperties) override;
    void ignoreRule(const OUString& aRuleIdentifier, const css::lang::Locale& aLocale) override;
    void resetIgnoreRules() override;

    // XLinguServiceEventBroadcaster
    bool addLinguServiceEventListener(
        const cpo::uno::Reference<css::linguistic2::XLinguServiceEventListener>& xListener)
        override;
    bool removeLinguServiceEventListener(
        const cpo::uno::Reference<css::linguistic2::XLinguServiceEventListener>& xListener)
        override;

    // XServiceDisplayName
    OUString getServiceDisplayName(const css::lang::Locale& rLocale) override;

    // XInitialization: the single argument "preload" compiles the patterns of the rules without
    // a filter word, in every package of an allowed language.
    void initialize(const cpo::uno::Sequence<cpo::uno::Any>& rArguments) override;

    // Host
    bool spell(const css::lang::Locale& rLocale, const OUString& rWord) override;
    OUString morph(const css::lang::Locale& rLocale, const OUString& rWord,
                   const OUString& rPattern, bool bAll, bool bOnlyAffix) override;
    OUString measurement(const OUString& rNumber, const OUString& rFrom, const OUString& rTo,
                         const OUString& rSuffix, const OUString& rDecimal,
                         const OUString& rRemove, bool bLongForm) override;
    std::vector<OUString> stem(const css::lang::Locale& rLocale, const OUString& rWord) override;
    std::vector<OUString> generate(const css::lang::Locale& rLocale, const OUString& rWord,
                                   const OUString& rExample) override;
    OUString suggest(const css::lang::Locale& rLocale, const OUString& rWord) override;
    OUString numberText(const OUString& rNumber, const OUString& rLanguage) override;
    icu::RegexMatcher* getConstantMatcher(sal_uInt32 nConstantIndex) override;

    // XServiceInfo
    OUString getImplementationName() override;
    bool supportsService(const OUString& rServiceName) override;
    cpo::uno::Sequence<OUString> getSupportedServiceNames() override;

private:
    // Reads the DICT_LIGHTPROOF entries out of the linguistic configuration.
    // The rule files themselves are opened on demand.
    void discoverPackages();
    // The package serving a locale, loading it if this is its first use.
    Package* getPackage(const css::lang::Locale& rLocale);
    // Takes the package's option flags from the configuration, falling back
    // to the defaults the rule file carries for anything it does not answer.
    void loadOptions(Package& rPackage);
    // Rereads every loaded package's options.
    void reloadOptions();
    // Compiles the pattern of a rule, and leaves no pattern when it does not compile.
    static void compilePattern(const RuleFile& rFile, sal_uInt32 nRuleIndex,
                               CompiledRule& rCompiled);
    // Asks the documents to check again.
    void broadcastProofreadAgain();

    // The morphological analyses a word has already been asked about, kept
    // for the life of the checker the way the rules expect.
    const std::vector<OUString>& getAnalyses(const css::lang::Locale& rLocale,
                                             const OUString& rWord);
    icu::RegexMatcher* getMorphMatcher(const OUString& rPattern);
    // One SPELLML query, whose answer the caller splits.
    std::vector<OUString> query(const css::lang::Locale& rLocale, const OUString& rQuery);

    // The package whose rules are running, which owns the pattern constants
    // the expressions reach for.
    Package* m_pRunningPackage = nullptr;
    cpo::uno::Reference<css::linguistic2::XSpellChecker> m_xSpellChecker;
    bool m_bSpellCheckerTried = false;
    // The morphological analysis of a word is the answer for one language,
    // so the language it was asked for is part of the key.
    std::map<std::pair<OUString, OUString>, std::vector<OUString>> m_aAnalyses;
    std::map<std::pair<OUString, OUString>, std::vector<OUString>> m_aStems;
    std::map<std::pair<OUString, OUString>, OUString> m_aSuggestions;
    cpo::uno::Reference<css::linguistic2::XNumberText> m_xNumberText;
    bool m_bNumberTextTried = false;
    std::map<OUString, std::unique_ptr<icu::RegexMatcher>> m_aMorphMatchers;

    cpo::uno::Reference<css::container::XNameAccess> m_xConfigNode;
    cpo::uno::Reference<css::util::XChangesListener> m_xConfigListener;
    std::vector<cpo::uno::Reference<css::linguistic2::XLinguServiceEventListener>>
        m_aEventListeners;

    bool m_bDiscovered = false;
    // BCP 47 tag to rule file URL, from the configuration.
    std::map<OUString, OUString> m_aLocationByLocale;
    cpo::uno::Sequence<css::lang::Locale> m_aSupportedLocales;
    // Rule file URL to loaded package, so two locales sharing a package share
    // its compiled patterns.
    std::map<OUString, std::unique_ptr<Package>> m_aPackages;
    std::set<OUString> m_aIgnoredRules;

    friend class ConfigurationListener;
};
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
