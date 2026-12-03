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

#pragma once

#include <string>
#include <string_view>
#include <typeinfo>
#include <utility>
#include <map>
#include <vector>

#include <Poco/URI.h>

/// Represents a URI/URL with helpers to manipulate it.
/// Intended to encapsulate, and then replace, Poco::URI.
class Uri
{
    /// Default reserved characters.
    static const std::string Reserved;

public:
    template <typename T>
    explicit Uri(T&& uri)
        : _uri(std::forward<T>(uri))
    {
    }

    /// Returns the URI as a string.
    const std::string& uri() const { return _uri; }

    /// URI-encode the given URI with the given reserved characters (that need encoding).
    static std::string encode(const std::string& uri, const std::string& reserved = Reserved);

    /// URI-encode and return the URI with the given reserved characters (that need encoding).
    std::string encoded(const std::string& reserved = Reserved) const
    {
        return encode(_uri, reserved);
    }

    /// URI-decode the given URI.
    static std::string decode(const std::string& uri);

    /// URI-decode and return the URI.
    std::string decoded() const { return decode(_uri); }

    /// Encode every '%' as '%25'. For mobile apps and CODA, also encode every '#' as '%23' and
    /// every '?' as '%3F' unconditionally. For local file paths '%' is always a literal character,
    /// not URI encoding, and '#' and '?' are also literal characters.
    /// Why such complexity? Because this is a mess.
    static std::string encodePercentHashQuestionmark(std::string_view path);

    /// Checks whether or not the given string is encoded.
    /// That is, a string that is identical when encoded will return false.
    /// Similarly, a string that is already encoded will return false.
    /// Optionally takes a string of reserved characters to escape while encoding.
    /// Return true if the URI needs encoding. Used for warning about unencoded URIs.
    static bool needsEncoding(const std::string& uri, const std::string& reserved = Reserved);

    /// Extract and return the filename (without extension) given a url or path.
    static std::string getFilenameFromURL(const std::string& url);

    /// Extract and return the filename (with extension) given a url or path,
    /// percent-decoded.
    static std::string getFilenameWithExtFromURL(const std::string& url);

    static bool hasReadonlyPermission(const std::string& url);

    /// The host of url without a leading "www.".
    static std::string siteHost(const std::string& url);

    /// The port of url, or -1 for the default port of its scheme, as an origin leaves it out.
    static int originPort(const std::string& url);

    /// The account address can redirect within its site: from http to https, or to and from www.
    static bool isWithinSite(const std::string& from, const std::string& to);

    /// Whether url is empty or an about: address, as in a window that a page opened empty.
    static bool isEmptyAddress(const std::string& url);

    /// Whether url starts with http:// or https://, in any case.
    static bool isWebAddress(std::string_view url);

    /// Whether url is a sign-in request for the account at accountOrigin: a SAMLRequest, or a
    /// redirect_uri (OpenID Connect) or service (CAS) on the account's site.
    static bool isSignInRequest(const std::string& url, const std::string& accountOrigin);

    /// The addresses that ask the account at accountOrigin for its sign-in provider, in the order
    /// to try them: WebFinger, then the OpenID Connect discovery document.
    static std::vector<std::string> signInProviderLookups(const std::string& accountOrigin);

    /// The https origin of the provider named in a reply from one of those addresses, or empty.
    static std::string signInProviderOrigin(const std::string& reply);

private:
    // The query parameters of a sign-in request. Each but the SAML one holds the return address.
    static constexpr std::string_view SamlRequestParameter = "SAMLRequest";
    static constexpr std::string_view OpenIdReturnParameter = "redirect_uri"; ///< And OAuth.
    static constexpr std::string_view CasReturnParameter = "service";

    // Where an account names its provider, from OpenID Connect Discovery 1.0, sections 2 and 4.
    static constexpr std::string_view WebFingerPath = "/.well-known/webfinger";
    static constexpr std::string_view IssuerRelation = "http://openid.net/specs/connect/1.0/issuer";
    static constexpr std::string_view DiscoveryPath = "/.well-known/openid-configuration";

    std::string _uri;
};

using AdditionalFilePocoUris = std::map<std::string, Poco::URI>;
using AdditionalFilePaths = std::map<std::string, std::string>;

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
