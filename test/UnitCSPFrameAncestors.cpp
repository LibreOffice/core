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

#include <config.h>

#include <StringVector.hpp>
#include <Unit.hpp>
#include <common/Uri.hpp>
#include <common/Util.hpp>
#include <helpers.hpp>
#include <lokassert.hpp>
#include <net/HttpRequest.hpp>

#include <Poco/URI.h>
#include <Poco/Util/LayeredConfiguration.h>

#include <set>
#include <string>

/// Verifies that a frame-ancestors list in net.content_security_policy is widened, not obeyed
/// verbatim: coolwsd's own host and the integrator's host are allowed to frame both the document
/// page and the integrator settings page. Without the widening, pinning frame-ancestors to one
/// integrator blocks the settings iframe of every other one.
class UnitCSPFrameAncestors : public UnitWSD
{
    static constexpr const char* kPinnedAncestor = "https://pinned.example";
    static constexpr const char* kIntegratorHost = "integrator.example.org";

public:
    UnitCSPFrameAncestors()
        : UnitWSD("UnitCSPFrameAncestors")
    {
    }

    void configure(Poco::Util::LayeredConfiguration& config) override
    {
        UnitWSD::configure(config);
        config.setString("net.content_security_policy",
                         std::string("frame-ancestors ") + kPinnedAncestor);
    }

    void invokeWSDTest() override
    {
        testDocumentPage();
        testDocumentPageWithWopiHost();
        testDocumentPageIsRefusedForMalformedWopiHost();
        testRelayOriginIsTakenFromTheConfiguredList();
        testSettingsPageWithoutIntegrator();
        testSettingsPageWithIntegrator();
        testSettingsPageWithMalformedIntegrator();

        exitTest(TestResult::Ok);
    }

private:
    /// The host coolwsd is reached on, as it appears in a frame-ancestors source.
    std::string coolwsdAncestor() const
    {
        return Poco::URI(helpers::getTestServerURI()).getHost() + ":*";
    }

    /// The sources of a directive in the CSP of a response, or the empty string when the response
    /// carries no such directive.
    std::string getDirective(const std::shared_ptr<const http::Response>& response,
                             const std::string& name) const
    {
        const std::string csp = response->header().get("Content-Security-Policy", std::string());
        TST_LOG("CSP: " << csp);

        StringVector directives = StringVector::tokenize(csp, ';');
        for (std::size_t i = 0; i < directives.size(); ++i)
        {
            const std::string directive = Util::trimmed(directives[i]);
            if (directive.starts_with(name + ' '))
                return Util::trimmed(directive.substr(name.size()));
        }

        return std::string();
    }

    /// The frame-ancestors sources of a response, or the empty string when the response carries
    /// no such directive.
    std::string getFrameAncestors(const std::shared_ptr<const http::Response>& response) const
    {
        return getDirective(response, "frame-ancestors");
    }

    /// The configured frame ancestors reach the policy both through the
    /// net.content_security_policy merge and through the widened list, and must still be listed
    /// only once.
    void assertSourcesListedOnce(const std::string& sources, const std::string& what)
    {
        std::set<std::string> seen;
        const StringVector tokens = StringVector::tokenize(sources, ' ');
        for (std::size_t i = 0; i < tokens.size(); ++i)
        {
            if (tokens[i].empty())
                continue;

            LOK_ASSERT_MESSAGE("Expected [" + tokens[i] + "] to be listed once in " + what +
                                   ", which was [" + sources + ']',
                               seen.insert(tokens[i]).second);
        }
    }

    void assertHasAncestor(const std::string& frameAncestors, const std::string& expected,
                           const std::string& what)
    {
        LOK_ASSERT_MESSAGE("Expected [" + expected + "] among the frame ancestors of " + what +
                               ", which were [" + frameAncestors + ']',
                           frameAncestors.find(expected) != std::string::npos);
    }

    /// The settings page the integrator embeds in an iframe. The integrator POSTs a form, and
    /// wopi_setting_base_url is where it names its own host.
    std::shared_ptr<const http::Response> getSettingsPage(const std::string& settingBaseUrl)
    {
        http::Request request("/browser/dist/adminIntegratorSettings.html",
                              http::Request::VERB_POST);
        if (!settingBaseUrl.empty())
        {
            request.setBody("wopi_setting_base_url=" + Uri::encode(settingBaseUrl),
                            "application/x-www-form-urlencoded");
        }

        const std::shared_ptr<http::Session> session =
            http::Session::create(helpers::getTestServerURI());
        const std::shared_ptr<const http::Response> response =
            session->syncRequest(request, http::Session::getDefaultTimeout());
        LOK_ASSERT_EQUAL(http::StatusCode::OK, response->statusLine().statusCode());
        return response;
    }

    /// The document page has always widened the configured list; this guards that it still does.
    void testDocumentPage()
    {
        const std::shared_ptr<const http::Response> response =
            http::get(helpers::getTestServerURI(), "/browser/dist/cool.html");
        LOK_ASSERT_EQUAL(http::StatusCode::OK, response->statusLine().statusCode());

        const std::string frameAncestors = getFrameAncestors(response);
        assertHasAncestor(frameAncestors, kPinnedAncestor, "cool.html");
        assertHasAncestor(frameAncestors, coolwsdAncestor(), "cool.html");
        assertSourcesListedOnce(frameAncestors, "the frame-ancestors of cool.html");
        assertSourcesListedOnce(getDirective(response, "img-src"), "the img-src of cool.html");
        assertSourcesListedOnce(getDirective(response, "frame-src"), "the frame-src of cool.html");
    }

    /// The host of the WOPISrc the document is loaded from is allowed to frame the document page.
    void testDocumentPageWithWopiHost()
    {
        const std::shared_ptr<const http::Response> response = http::get(
            helpers::getTestServerURI(),
            "/browser/dist/cool.html?WOPISrc=" + Uri::encode("https://wopi.example/wopi/files/1"));
        LOK_ASSERT_EQUAL(http::StatusCode::OK, response->statusLine().statusCode());

        const std::string frameAncestors = getFrameAncestors(response);
        assertHasAncestor(frameAncestors, "wopi.example:*", "cool.html");
        assertSourcesListedOnce(frameAncestors, "the frame-ancestors of cool.html");
    }

    /// The document page is refused when the host of the WOPISrc the document is loaded from
    /// holds a space.
    void testDocumentPageIsRefusedForMalformedWopiHost()
    {
        const std::shared_ptr<const http::Response> response =
            http::get(helpers::getTestServerURI(),
                      "/browser/dist/cool.html?WOPISrc=" +
                          Uri::encode("https://wopi%20host.example/wopi/files/1"));
        LOK_ASSERT_EQUAL(http::StatusCode::BadRequest, response->statusLine().statusCode());
    }

    /// The document page, requested the way a relay requests it: the form carries the origin of
    /// the page that would sit between the document page and the WOPI host.
    std::string getDocumentPageWithRelayOrigin(const std::string& relayOrigin)
    {
        http::Request request("/browser/dist/cool.html", http::Request::VERB_POST);
        request.setBody("relay_origin=" + Uri::encode(relayOrigin),
                        "application/x-www-form-urlencoded");

        const std::shared_ptr<http::Session> session =
            http::Session::create(helpers::getTestServerURI());
        const std::shared_ptr<const http::Response> response =
            session->syncRequest(request, http::Session::getDefaultTimeout());
        LOK_ASSERT_EQUAL(http::StatusCode::OK, response->statusLine().statusCode());

        constexpr std::string_view attribute = "data-relay-origin = \"";
        const std::string& body = response->getBody();
        const std::size_t start = body.find(attribute);
        LOK_ASSERT_MESSAGE("The document page must carry a data-relay-origin attribute",
                           start != std::string::npos);

        const std::size_t valueStart = start + attribute.size();
        const std::size_t end = body.find('"', valueStart);
        LOK_ASSERT_MESSAGE("The data-relay-origin attribute must be closed",
                           end != std::string::npos);
        return body.substr(valueStart, end - valueStart);
    }

    /// Only an origin the administrator listed in frame-ancestors is handed to the page as the
    /// relay, whatever origin the form asks for.
    void testRelayOriginIsTakenFromTheConfiguredList()
    {
        LOK_ASSERT_EQUAL_STR(kPinnedAncestor, getDocumentPageWithRelayOrigin(kPinnedAncestor));

        LOK_ASSERT_EQUAL_STR("", getDocumentPageWithRelayOrigin("https://elsewhere.example"));
        LOK_ASSERT_EQUAL_STR("", getDocumentPageWithRelayOrigin("pinned.example"));
        LOK_ASSERT_EQUAL_STR("", getDocumentPageWithRelayOrigin(std::string()));
    }

    /// The regression: the settings page used to emit the configured list verbatim, so an
    /// integrator running on coolwsd's own host could not frame it.
    void testSettingsPageWithoutIntegrator()
    {
        const std::string frameAncestors = getFrameAncestors(getSettingsPage(std::string()));
        assertHasAncestor(frameAncestors, kPinnedAncestor, "the settings page");
        assertHasAncestor(frameAncestors, coolwsdAncestor(), "the settings page");
        assertSourcesListedOnce(frameAncestors, "the frame-ancestors of the settings page");
    }

    /// An integrator on a host of its own is allowed to frame its settings page too.
    void testSettingsPageWithIntegrator()
    {
        const std::string frameAncestors = getFrameAncestors(getSettingsPage(
            std::string("https://") + kIntegratorHost + "/apps/richdocuments/wopi/settings"));
        assertHasAncestor(frameAncestors, kPinnedAncestor, "the settings page");
        assertHasAncestor(frameAncestors, coolwsdAncestor(), "the settings page");
        assertHasAncestor(frameAncestors, std::string(kIntegratorHost) + ":*",
                          "the settings page");
        assertSourcesListedOnce(frameAncestors, "the frame-ancestors of the settings page");
    }

    /// A wopi_setting_base_url that is no URL at all contributes no ancestor, and does not stop
    /// the page from being served with the ancestors that are known good.
    void testSettingsPageWithMalformedIntegrator()
    {
        const std::string frameAncestors = getFrameAncestors(getSettingsPage(":::not a url"));
        assertHasAncestor(frameAncestors, kPinnedAncestor, "the settings page");
        assertHasAncestor(frameAncestors, coolwsdAncestor(), "the settings page");
        LOK_ASSERT_MESSAGE("A malformed wopi_setting_base_url must not reach frame-ancestors, "
                           "which were [" +
                               frameAncestors + ']',
                           frameAncestors.find("not a url") == std::string::npos);
    }
};

UnitBase* unit_create_wsd(void) { return new UnitCSPFrameAncestors(); }

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
