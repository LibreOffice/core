/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sal/config.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include <boost/property_tree/json_parser.hpp>
#include <boost/property_tree/ptree.hpp>

#include <com/sun/star/beans/PropertyValue.hpp>
#include <com/sun/star/container/XNameAccess.hpp>
#include <com/sun/star/lang/Locale.hpp>
#include <com/sun/star/lang/XServiceInfo.hpp>
#include <com/sun/star/linguistic2/LinguServiceEvent.hpp>
#include <com/sun/star/linguistic2/LinguServiceEventFlags.hpp>
#include <com/sun/star/linguistic2/LinguServiceManager.hpp>
#include <com/sun/star/linguistic2/ProofreadingIterator.hpp>
#include <com/sun/star/linguistic2/ProofreadingResult.hpp>
#include <com/sun/star/linguistic2/SingleProofreadingError.hpp>
#include <com/sun/star/linguistic2/XLinguServiceEventListener.hpp>
#include <com/sun/star/linguistic2/XLinguServiceManager2.hpp>
#include <com/sun/star/linguistic2/XProofreader.hpp>
#include <com/sun/star/text/TextMarkupType.hpp>
#include <comphelper/configurationhelper.hxx>
#include <comphelper/processfactory.hxx>
#include <comphelper/sequence.hxx>
#include <config_features.h>
#include <cppuhelper/implbase.hxx>
#include <cppuhelper/supportsservice.hxx>
#include <cppuhelper/weak.hxx>
#include <cpo/uno/Exception.hpp>
#include <cpo/uno/Reference.hxx>
#include <cpo/uno/Sequence.hxx>
#include <cpo/uno/XInterface.hpp>
#include <i18nlangtag/languagetag.hxx>
#include <linguistic/misc.hxx>
#include <rtl/string.hxx>
#include <rtl/ustring.hxx>
#include <sal/log.hxx>
#include <sfx2/objsh.hxx>
#include <tools/hostfilter.hxx>
#include <tools/json_writer.hxx>
#include <vcl/svapp.hxx>

#if HAVE_FEATURE_QUICKJS
#include <jsuno/jsuno.hxx>
#include <prelude.hxx>
#endif

#include "kitproofreader.hxx"

namespace {

constexpr OUString implementationName = u"cpo.desktop.ExtensionProofreader"_ustr;

#if HAVE_FEATURE_QUICKJS
// The limits of each call of a check function (so that one that does not return, or that takes all
// memory, does not stop the proofreading of all documents):
constexpr auto checkTimeLimit = std::chrono::seconds(10);
constexpr std::size_t checkMemoryLimit = 256 * 1024 * 1024;
#endif

struct Checker {
    std::string extensionId;
    OUString check;
    // The BCP 47 language tags (each of which also covers that language with any region, script or
    // variant):
    std::vector<OUString> languages;
    std::string script;
    std::string source;
    int line;
};

std::mutex checkersMutex;
std::vector<std::shared_ptr<Checker const>> checkers;
std::set<OUString> ignoredRules;

bool covers(OUString const & language, css::lang::Locale const & locale) {
    LanguageTag const tag(locale);
    if (tag.getBcp47() == language) {
        return true;
    }
    auto const fallbacks = tag.getFallbackStrings(false);
    return std::find(fallbacks.begin(), fallbacks.end(), language) != fallbacks.end();
}

bool covers(Checker const & checker, css::lang::Locale const & locale) {
    return std::any_of(
        checker.languages.begin(), checker.languages.end(),
        [&locale](auto const & language) { return covers(language, locale); });
}

std::vector<std::shared_ptr<Checker const>> checkersFor(css::lang::Locale const & locale) {
    std::vector<std::shared_ptr<Checker const>> found;
    std::scoped_lock const lock(checkersMutex);
    for (auto const & checker: checkers) {
        if (covers(*checker, locale)) {
            found.push_back(checker);
        }
    }
    return found;
}

#if HAVE_FEATURE_QUICKJS

// A finding is an object with members "start" and "length" (in UTF-16 code units of the checked
// text), "message", and optional "rule" and "suggestions" (an array of strings):
void appendFindings(
    std::vector<css::linguistic2::SingleProofreadingError> & errors, std::string const & json,
    sal_Int32 textLength)
{
    if (json.empty()) {
        return;
    }
    boost::property_tree::ptree tree;
    std::istringstream stream(json);
    boost::property_tree::read_json(stream, tree);
    // The findings are kept only once all of them are read (so that a malformed one drops the whole
    // result):
    std::vector<css::linguistic2::SingleProofreadingError> found;
    for (auto const & [key, finding]: tree) {
        css::linguistic2::SingleProofreadingError error;
        error.nErrorStart = finding.get<sal_Int32>("start");
        error.nErrorLength = finding.get<sal_Int32>("length");
        if (error.nErrorStart < 0 || error.nErrorLength <= 0
            || error.nErrorLength > textLength - error.nErrorStart)
        {
            SAL_WARN("desktop.lib", "dropping a finding outside the checked text");
            continue;
        }
        error.nErrorType = css::text::TextMarkupType::PROOFREADING;
        error.aShortComment
            = OStringToOUString(finding.get<std::string>("message", ""), RTL_TEXTENCODING_UTF8);
        error.aFullComment = error.aShortComment;
        error.aRuleIdentifier
            = OStringToOUString(finding.get<std::string>("rule", ""), RTL_TEXTENCODING_UTF8);
        if (auto const suggestions = finding.get_child_optional("suggestions")) {
            std::vector<OUString> list;
            for (auto const & [index, suggestion]: *suggestions) {
                list.push_back(OStringToOUString(suggestion.data(), RTL_TEXTENCODING_UTF8));
            }
            error.aSuggestions = comphelper::containerToSequence(list);
        }
        if (error.aShortComment.isEmpty() && !error.aSuggestions.hasElements()) {
            SAL_WARN("desktop.lib", "dropping a finding without a message and suggestions");
            continue;
        }
        found.push_back(error);
    }
    errors.insert(errors.end(), found.begin(), found.end());
}

#endif

class ExtensionProofreader:
    public cppu::WeakImplHelper<css::linguistic2::XProofreader, css::lang::XServiceInfo>
{
public:
    cpo::uno::Sequence<css::lang::Locale> getLocales() override {
        std::vector<css::lang::Locale> locales;
        std::scoped_lock const lock(checkersMutex);
        for (auto const & checker: checkers) {
            for (auto const & language: checker->languages) {
                auto const locale = LanguageTag::convertToLocale(language, false);
                if (std::find(locales.begin(), locales.end(), locale) == locales.end()) {
                    locales.push_back(locale);
                }
            }
        }
        return comphelper::containerToSequence(locales);
    }

    bool hasLocale(css::lang::Locale const & locale) override {
        return !checkersFor(locale).empty();
    }

    bool isSpellChecker() override { return false; }

    css::linguistic2::ProofreadingResult doProofreading(
        OUString const & documentIdentifier, OUString const & text,
        css::lang::Locale const & locale, sal_Int32 startOfSentencePosition,
        sal_Int32 suggestedBehindEndOfSentencePosition,
        cpo::uno::Sequence<css::beans::PropertyValue> const & properties) override
    {
        css::linguistic2::ProofreadingResult result;
        result.aDocumentIdentifier = documentIdentifier;
        result.aText = text;
        result.aLocale = locale;
        result.nStartOfSentencePosition = startOfSentencePosition;
        result.nBehindEndOfSentencePosition = suggestedBehindEndOfSentencePosition;
        result.nStartOfNextSentencePosition = suggestedBehindEndOfSentencePosition;
        result.xProofreader = this;
        // The check functions get the whole paragraph at once (so the first call answers for all
        // of it, and the later ones return nothing):
        if (text.isEmpty() || startOfSentencePosition != 0) {
            return result;
        }
        result.nBehindEndOfSentencePosition = text.getLength();
        result.nStartOfNextSentencePosition = text.getLength();
        cpo::uno::Reference<cpo::uno::XInterface> document;
        for (auto const & property: properties) {
            if (property.Name == "Document") {
                property.Value >>= document;
            }
        }
        std::optional<OUString> origin;
        {
            // The document's shell is used under the SolarMutex (as the main thread can close the
            // document meanwhile):
            SolarMutexGuard guard;
            auto const shell = SfxObjectShell::GetShellFromComponent(document);
            if (shell == nullptr) {
                SAL_WARN("desktop.lib", "cannot proofread a paragraph of an unknown document");
                return result;
            }
            auto const scope = shell->CreateRemoteDocumentScope();
            origin = HostFilter::getScopeOrigin();
        }
#if HAVE_FEATURE_QUICKJS
        // The check functions run in the HostFilter scope of the checked document (whichever
        // document's onStartup registered them):
        std::optional<HostFilter::Scope> scope;
        if (origin) {
            scope.emplace(*origin);
        }
        std::vector<css::linguistic2::SingleProofreadingError> errors;
        for (auto const & checker: checkersFor(locale)) {
            OString const arguments = "[" + tools::JsonWriter::quote(checker->check) + ",["
                + tools::JsonWriter::quote(text) + ","
                + tools::JsonWriter::quote(LanguageTag::convertToBcp47(locale, false)) + "]]";
            try {
                auto const value = jsuno::execute(
                    prelude, checker->script, checker->source, checker->line,
                    std::string_view(arguments.getStr(), arguments.getLength() + 1),
                    [](std::string_view level, std::string_view message) {
                        SAL_INFO("desktop.lib", "proofreader console." << level << ": " << message);
                    },
                    {}, checkTimeLimit, checkMemoryLimit);
                appendFindings(errors, value.json, text.getLength());
            } catch (jsuno::Exception const & e) {
                SAL_WARN(
                    "desktop.lib",
                    "proofreader of extension " << checker->extensionId << " failed: " << e.name
                    << ": " << e.message);
            } catch (boost::property_tree::ptree_error const & e) {
                SAL_WARN(
                    "desktop.lib",
                    "proofreader of extension " << checker->extensionId
                    << " returned bad findings: " << e.what());
            } catch (cpo::uno::Exception const & e) {
                SAL_WARN(
                    "desktop.lib",
                    "proofreader of extension " << checker->extensionId << " failed: "
                    << e.Message);
            }
        }
        {
            std::scoped_lock const lock(checkersMutex);
            std::erase_if(errors, [](auto const & error) {
                return ignoredRules.contains(error.aRuleIdentifier);
            });
        }
        result.aErrors = comphelper::containerToSequence(errors);
#endif
        return result;
    }

    void ignoreRule(OUString const & ruleIdentifier, css::lang::Locale const &) override {
        if (!ruleIdentifier.isEmpty()) {
            std::scoped_lock const lock(checkersMutex);
            ignoredRules.insert(ruleIdentifier);
        }
    }

    void resetIgnoreRules() override {
        std::scoped_lock const lock(checkersMutex);
        ignoredRules.clear();
    }

    OUString getImplementationName() override { return implementationName; }

    bool supportsService(OUString const & serviceName) override {
        return cppu::supportsService(this, serviceName);
    }

    cpo::uno::Sequence<OUString> getSupportedServiceNames() override {
        return { SN_GRAMMARCHECKER };
    }
};

}

void desktop::proofreader::registerProofreader(
    std::string_view extensionId, std::string_view options, std::string_view script,
    std::string_view source, int line)
{
    auto checker = std::make_shared<Checker>();
    checker->extensionId = extensionId;
    checker->script = script;
    checker->source = source;
    checker->line = line;
    try {
        boost::property_tree::ptree tree;
        std::istringstream stream{std::string(options)};
        boost::property_tree::read_json(stream, tree);
        checker->check = OStringToOUString(tree.get<std::string>("check"), RTL_TEXTENCODING_UTF8);
        for (auto const & [index, language]: tree.get_child("languages")) {
            checker->languages.push_back(
                LanguageTag(OStringToOUString(language.data(), RTL_TEXTENCODING_UTF8)).getBcp47());
        }
    } catch (boost::property_tree::ptree_error const & e) {
        SAL_WARN(
            "desktop.lib",
            "extension " << extensionId << " registered a proofreader with bad options: "
            << e.what());
        return;
    }
    {
        std::scoped_lock const lock(checkersMutex);
        std::erase_if(checkers, [extensionId](auto const & other) {
            return other->extensionId == extensionId;
        });
        checkers.push_back(checker);
    }
    // Put the proofreader first among the configured grammar checkers of each of its languages, and
    // of each configured locale that the languages cover (as the proofreading iterator takes the
    // first of them that has the language, from the configuration of the locale itself before that
    // of a more general one):
    try {
        auto const context = comphelper::getProcessComponentContext();
        auto const manager = css::linguistic2::LinguServiceManager::create(context);
        std::vector<css::lang::Locale> locales;
        for (auto const & language: checker->languages) {
            locales.push_back(LanguageTag::convertToLocale(language, false));
        }
        cpo::uno::Reference<css::container::XNameAccess> const configuredLocales(
            comphelper::ConfigurationHelper::openConfig(
                context, u"org.openoffice.Office.Linguistic/ServiceManager/GrammarCheckerList"_ustr,
                comphelper::EConfigurationModes::ReadOnly),
            cpo::uno::UNO_QUERY_THROW);
        for (auto const & name: configuredLocales->getElementNames()) {
            auto const locale = LanguageTag::convertToLocale(name, false);
            if (std::find(locales.begin(), locales.end(), locale) == locales.end()
                && covers(*checker, locale))
            {
                locales.push_back(locale);
            }
        }
        bool changed = false;
        for (auto const & locale: locales) {
            auto configured = manager->getConfiguredServices(SN_GRAMMARCHECKER, locale);
            if (configured.hasElements() && configured[0] == implementationName) {
                continue;
            }
            // A locale without a list of its own starts from the list that it falls back to (so
            // that it keeps the grammar checkers that it had):
            for (auto const & fallback: LanguageTag(locale).getFallbackStrings(false)) {
                if (configured.hasElements()) {
                    break;
                }
                configured = manager->getConfiguredServices(
                    SN_GRAMMARCHECKER, LanguageTag::convertToLocale(fallback, false));
            }
            std::vector<OUString> services{ implementationName };
            for (auto const & service: configured) {
                if (service != implementationName) {
                    services.push_back(service);
                }
            }
            manager->setConfiguredServices(
                SN_GRAMMARCHECKER, locale, comphelper::containerToSequence(services));
            changed = true;
        }
        // A proofreader that was first already (in the order that an earlier run saved) may have
        // declined the paragraphs checked before it was registered, so the proofreading iterator
        // has to choose again and have the documents checked again (as setConfiguredServices does
        // for a changed order):
        if (!changed) {
            cpo::uno::Reference<css::linguistic2::XLinguServiceEventListener> const iterator(
                css::linguistic2::ProofreadingIterator::create(context),
                cpo::uno::UNO_QUERY_THROW);
            iterator->processLinguServiceEvent(css::linguistic2::LinguServiceEvent(
                {}, css::linguistic2::LinguServiceEventFlags::PROOFREAD_AGAIN));
        }
    } catch (cpo::uno::Exception const & e) {
        SAL_WARN("desktop.lib", "cannot configure the proofreader: " << e.Message);
    }
}

extern "C" SAL_DLLPUBLIC_EXPORT cpo::uno::XInterface *
desktop_ExtensionProofreader_get_implementation(
    cpo::uno::XComponentContext *, cpo::uno::Sequence<cpo::uno::Any> const &)
{
    return cppu::acquire(new ExtensionProofreader);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
