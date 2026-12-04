/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

// Exclude this on Windows. The HostFilter::setAllowedExtRefPaths expects colon-separated paths
// and can't work with Windows-specific paths like "C:/foo", which would get split into "C" and
// "/foo". isFileUrlForbidden internally converts file URLs to absolute, so on Window can't work
// with Linux paths.
#ifndef _WIN32

#include <sal/config.h>

#include <optional>

#include <cppunit/TestAssert.h>
#include <cppunit/TestFixture.h>
#include <cppunit/extensions/HelperMacros.h>
#include <tools/hostfilter.hxx>

namespace
{
class TestHostFilter : public CppUnit::TestFixture
{
public:
    void testHostAllowlistStates();
    void testEmptyAllowlist();
    void testNonFileUrl();
    void testAllowedPath();
    void testSiblingDirectoryNotAllowed();
    void testParentDirectoryNotAllowed();
    void testMultiplePaths();
    void testEncodedFileUrl();
    void testParentDirectorySegments();
    void testHostRegexOnly();
    void testHostNetworks();
    void testHostNetworksOnly();
    void testHostNetworksInvalid();
    void testUrl();
    void testDocumentHost();
    void testScopeAllowsItsOrigin();
    void testScopeForbidsOtherUrls();
    void testScopeWithEmptyOrigin();
    void testNestedScopes();
    void testScopeEnds();
    void testScopeOriginForAnotherThread();
    void testReleasedScopesDoNotApply();
    void testScopeInsideReleaserApplies();
    void testScopeAllowsNewDocuments();

    CPPUNIT_TEST_SUITE(TestHostFilter);
    CPPUNIT_TEST(testHostAllowlistStates);
    CPPUNIT_TEST(testEmptyAllowlist);
    CPPUNIT_TEST(testNonFileUrl);
    CPPUNIT_TEST(testAllowedPath);
    CPPUNIT_TEST(testSiblingDirectoryNotAllowed);
    CPPUNIT_TEST(testParentDirectoryNotAllowed);
    CPPUNIT_TEST(testMultiplePaths);
    CPPUNIT_TEST(testEncodedFileUrl);
    CPPUNIT_TEST(testParentDirectorySegments);
    CPPUNIT_TEST(testHostRegexOnly);
    CPPUNIT_TEST(testHostNetworks);
    CPPUNIT_TEST(testHostNetworksOnly);
    CPPUNIT_TEST(testHostNetworksInvalid);
    CPPUNIT_TEST(testUrl);
    CPPUNIT_TEST(testDocumentHost);
    CPPUNIT_TEST(testScopeAllowsItsOrigin);
    CPPUNIT_TEST(testScopeForbidsOtherUrls);
    CPPUNIT_TEST(testScopeWithEmptyOrigin);
    CPPUNIT_TEST(testNestedScopes);
    CPPUNIT_TEST(testScopeEnds);
    CPPUNIT_TEST(testScopeOriginForAnotherThread);
    CPPUNIT_TEST(testReleasedScopesDoNotApply);
    CPPUNIT_TEST(testScopeInsideReleaserApplies);
    CPPUNIT_TEST(testScopeAllowsNewDocuments);
    CPPUNIT_TEST_SUITE_END();
};

void TestHostFilter::testHostAllowlistStates()
{
    // A null list means no allowlist was configured, so every host is allowed.
    HostFilter::setAllowedHosts(nullptr);
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"example.com"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"10.0.0.1"_ustr));

    // An empty list is an allowlist with no hosts, so every host is denied.
    HostFilter::setAllowedHosts("");
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"example.com"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"10.0.0.1"_ustr));

    // A real regex allows the hosts it matches and denies the rest.
    HostFilter::setAllowedHosts("example\\.com");
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"example.com"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"other.com"_ustr));

    // Clearing back to no allowlist restores allow-all for later tests.
    HostFilter::setAllowedHosts(nullptr);
}

void TestHostFilter::testEmptyAllowlist()
{
    // empty string means "block all file URLs"
    HostFilter::setAllowedExtRefPaths("");
    CPPUNIT_ASSERT(HostFilter::isFileUrlForbidden(u"file:///home/user/doc.ods"_ustr));
    CPPUNIT_ASSERT(HostFilter::isFileUrlForbidden(u"file:///tmp/doc.ods"_ustr));
    HostFilter::resetAllowedExtRefPaths();
}

void TestHostFilter::testNonFileUrl()
{
    HostFilter::setAllowedExtRefPaths("");
    // non-file URLs are not subject to the extref path allowlist
    CPPUNIT_ASSERT(!HostFilter::isFileUrlForbidden(u"http://example.com/doc.ods"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isFileUrlForbidden(u"https://example.com/doc.ods"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isFileUrlForbidden(u"ftp://example.com/doc.ods"_ustr));
    HostFilter::resetAllowedExtRefPaths();
}

void TestHostFilter::testAllowedPath()
{
    HostFilter::setAllowedExtRefPaths("/tmp/docs");
    // file inside allowed directory is permitted
    CPPUNIT_ASSERT(!HostFilter::isFileUrlForbidden(u"file:///tmp/docs/sheet.ods"_ustr));
    // file in a subdirectory is permitted
    CPPUNIT_ASSERT(!HostFilter::isFileUrlForbidden(u"file:///tmp/docs/sub/sheet.ods"_ustr));
    // file outside allowed directory is blocked
    CPPUNIT_ASSERT(HostFilter::isFileUrlForbidden(u"file:///home/user/doc.ods"_ustr));
    HostFilter::resetAllowedExtRefPaths();
}

void TestHostFilter::testSiblingDirectoryNotAllowed()
{
    // /tmp/user must not match /tmp/username
    HostFilter::setAllowedExtRefPaths("/tmp/user");
    CPPUNIT_ASSERT(!HostFilter::isFileUrlForbidden(u"file:///tmp/user/doc.ods"_ustr));
    CPPUNIT_ASSERT(HostFilter::isFileUrlForbidden(u"file:///tmp/username/doc.ods"_ustr));
    CPPUNIT_ASSERT(HostFilter::isFileUrlForbidden(u"file:///tmp/usera/doc.ods"_ustr));
    HostFilter::resetAllowedExtRefPaths();
}

void TestHostFilter::testParentDirectoryNotAllowed()
{
    HostFilter::setAllowedExtRefPaths("/tmp/docs");
    // parent directory is not allowed
    CPPUNIT_ASSERT(HostFilter::isFileUrlForbidden(u"file:///tmp/secret.ods"_ustr));
    // unrelated path is not allowed
    CPPUNIT_ASSERT(HostFilter::isFileUrlForbidden(u"file:///var/data/doc.ods"_ustr));
    HostFilter::resetAllowedExtRefPaths();
}

void TestHostFilter::testMultiplePaths()
{
    // colon-separated list of allowed paths
    HostFilter::setAllowedExtRefPaths("/tmp/a:/tmp/b");
    CPPUNIT_ASSERT(!HostFilter::isFileUrlForbidden(u"file:///tmp/a/doc.ods"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isFileUrlForbidden(u"file:///tmp/b/doc.ods"_ustr));
    CPPUNIT_ASSERT(HostFilter::isFileUrlForbidden(u"file:///tmp/c/doc.ods"_ustr));
    HostFilter::resetAllowedExtRefPaths();
}

void TestHostFilter::testEncodedFileUrl()
{
    HostFilter::setAllowedExtRefPaths("/tmp/my docs");
    // percent-encoded space in URL should match allowed path with space
    CPPUNIT_ASSERT(!HostFilter::isFileUrlForbidden(u"file:///tmp/my%20docs/sheet.ods"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isFileUrlForbidden(u"file:///tmp/my%20docs/sub/sheet.ods"_ustr));
    // encoded URL outside allowed path is still blocked
    CPPUNIT_ASSERT(HostFilter::isFileUrlForbidden(u"file:///tmp/other%20docs/sheet.ods"_ustr));
    HostFilter::resetAllowedExtRefPaths();
}

void TestHostFilter::testParentDirectorySegments()
{
    HostFilter::setAllowedExtRefPaths("/tmp/docs");
    // .. segments that escape the allowed directory should be blocked
    CPPUNIT_ASSERT(HostFilter::isFileUrlForbidden(u"file:///tmp/docs/../other/sheet.ods"_ustr));
    // .. segments that stay within the allowed directory are permitted
    CPPUNIT_ASSERT(!HostFilter::isFileUrlForbidden(u"file:///tmp/docs/sub/../sheet.ods"_ustr));
    HostFilter::resetAllowedExtRefPaths();
}

void TestHostFilter::testHostRegexOnly()
{
    // nothing configured: nothing is forbidden
    HostFilter::setAllowedHosts(nullptr);
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"evil.example"_ustr));

    HostFilter::setAllowedHosts("localhost\n10\\.[0-9]+\\.[0-9]+\\.[0-9]+");
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"localhost"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"10.1.2.3"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"::ffff:10.1.2.3"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"evil.example"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"localhost2"_ustr));

    // a single pre-joined regex works the same
    HostFilter::setAllowedHosts("localhost|example\\.com");
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"example.com"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"evil.example"_ustr));

    HostFilter::setAllowedHosts(nullptr);
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"evil.example"_ustr));
}

void TestHostFilter::testHostNetworks()
{
    HostFilter::setAllowedHosts(
        "localhost\nexample\\.com\n100.64.0.0/10\n172.16.0.0/12\nfd00::/8\n::1/128");

    // the regular expressions still apply
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"localhost"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"example.com"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"evil.example"_ustr));

    // IPv4 networks, in both spellings a dual-stack socket produces
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"100.64.0.1"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"100.127.255.254"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"::ffff:100.100.1.1"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"[::ffff:100.100.1.1]"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"100.128.0.1"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"100.63.255.255"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"172.16.0.1"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"172.31.255.255"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"172.32.0.1"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"10.1.2.3"_ustr));

    // IPv6 networks, with and without URL brackets
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"fd00::1"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"[fdab:cdef::1234]"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"FD00::ABCD"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"::1"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"[::1]"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"0:0:0:0:0:0:0:1"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"::2"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"fe80::1"_ustr));

    // things that only look like addresses
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"100.64.0.1.example"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"100.64.0"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"100.64.0.256"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"fd00:::1"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"fd00::1::2"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"fd00::12345"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"1:2:3:4:5:6:7:8:9"_ustr));

    HostFilter::setAllowedHosts(nullptr);
}

void TestHostFilter::testHostNetworksOnly()
{
    // networks without any regular expression still activate the filter
    HostFilter::setAllowedHosts("192.168.0.0/16");
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"192.168.7.7"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"::ffff:192.168.7.7"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"192.169.0.1"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"localhost"_ustr));

    // the verify-host exemption follows the same list
    HostFilter::setAllowedHostsExemptVerifyHost(true);
    CPPUNIT_ASSERT(HostFilter::isExemptVerifyHost(u"192.168.7.7"));
    CPPUNIT_ASSERT(!HostFilter::isExemptVerifyHost(u"192.169.0.1"));
    HostFilter::setAllowedHostsExemptVerifyHost(false);
    CPPUNIT_ASSERT(!HostFilter::isExemptVerifyHost(u"192.168.7.7"));

    HostFilter::setAllowedHosts(nullptr);
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"localhost"_ustr));
}

void TestHostFilter::testHostNetworksInvalid()
{
    // entries that are not valid CIDR are regular expressions; empty lines are skipped
    HostFilter::setAllowedHosts("\n10.0.0.0/33\n10.0.0.0\nexample.com/8\n10.0.0.0/8\n\nfd00::/129\n");
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"10.20.30.40"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"10.0.0.0"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"10.0.0.0/33"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"fd00::1"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"example.com"_ustr));

    HostFilter::setAllowedHosts(nullptr);
}

void TestHostFilter::testUrl()
{
    // nothing configured: only an exotic protocol is forbidden
    CPPUNIT_ASSERT(!HostFilter::isUrlForbidden(u"https://evil.example/doc.ods"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isUrlForbidden(u"file:///tmp/doc.ods"_ustr));
    CPPUNIT_ASSERT(HostFilter::isUrlForbidden(u"macro:///Standard.Module1.Main"_ustr));

    HostFilter::setAllowedHosts("localhost");
    CPPUNIT_ASSERT(!HostFilter::isUrlForbidden(u"https://localhost/doc.ods"_ustr));
    CPPUNIT_ASSERT(HostFilter::isUrlForbidden(u"https://evil.example/doc.ods"_ustr));
    HostFilter::setAllowedHosts(nullptr);

    HostFilter::setAllowedExtRefPaths("/tmp/docs");
    CPPUNIT_ASSERT(!HostFilter::isUrlForbidden(u"file:///tmp/docs/sheet.ods"_ustr));
    CPPUNIT_ASSERT(HostFilter::isUrlForbidden(u"file:///tmp/other/sheet.ods"_ustr));

    // with both lists set, the allowed paths decide file URLs and the allowed hosts the rest
    HostFilter::setAllowedHosts("localhost");
    CPPUNIT_ASSERT(!HostFilter::isUrlForbidden(u"file:///tmp/docs/sheet.ods"_ustr));
    CPPUNIT_ASSERT(HostFilter::isUrlForbidden(u"file:///tmp/other/sheet.ods"_ustr));
    CPPUNIT_ASSERT(HostFilter::isUrlForbidden(u"file://evil.example/tmp/docs/sheet.ods"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isUrlForbidden(u"https://localhost/doc.ods"_ustr));
    CPPUNIT_ASSERT(HostFilter::isUrlForbidden(u"https://evil.example/doc.ods"_ustr));
    HostFilter::setAllowedHosts(nullptr);
    HostFilter::resetAllowedExtRefPaths();
}

void TestHostFilter::testDocumentHost()
{
    // The host the document came from is allowed, along with the list.
    HostFilter::setAllowedHosts("data\\.example");
    HostFilter::setDocumentHost(u"wopi.example"_ustr);
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"wopi.example"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"WOPI.Example"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"data.example"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"other.example"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"wopi.example.other"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isUrlForbidden(u"https://wopi.example/image.png"_ustr));
    CPPUNIT_ASSERT(HostFilter::isUrlForbidden(u"https://other.example/image.png"_ustr));

    // An empty list allows only the host the document came from.
    HostFilter::setAllowedHosts("");
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"wopi.example"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"data.example"_ustr));

    // With no list, every host stays allowed.
    HostFilter::setAllowedHosts(nullptr);
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"other.example"_ustr));

    // An IPv6 document host is allowed in the bracketed form a URL gives it, and in any
    // spelling of the same address.
    HostFilter::setAllowedHosts("");
    HostFilter::setDocumentHost(u"fd00::5"_ustr);
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"[fd00::5]"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"[FD00:0::5]"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"[fd00::6]"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isUrlForbidden(u"https://[fd00::5]/image.png"_ustr));
    CPPUNIT_ASSERT(HostFilter::isUrlForbidden(u"https://[fd00::6]/image.png"_ustr));

    HostFilter::setDocumentHost(OUString());
    HostFilter::setAllowedHosts("");
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"wopi.example"_ustr));

    HostFilter::setAllowedHosts(nullptr);
}

void TestHostFilter::testScopeAllowsItsOrigin() {
    HostFilter::Scope const scope(u"https://cool.example:9980"_ustr);
    CPPUNIT_ASSERT(!HostFilter::isUrlForbidden(u"https://cool.example:9980/image.png"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isUrlForbidden(u"https://COOL.Example:9980/image.png"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isFileUrlForbidden(u"https://cool.example:9980/doc.ods"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isOutsideScope(u"https://cool.example:9980/doc.ods"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"cool.example"_ustr));
}

void TestHostFilter::testScopeForbidsOtherUrls() {
    HostFilter::Scope const scope(u"https://cool.example"_ustr);
    CPPUNIT_ASSERT(!HostFilter::isUrlForbidden(u"https://cool.example:443/image.png"_ustr));
    CPPUNIT_ASSERT(HostFilter::isUrlForbidden(u"https://cool.example:9980/image.png"_ustr));
    CPPUNIT_ASSERT(HostFilter::isUrlForbidden(u"http://cool.example/image.png"_ustr));
    CPPUNIT_ASSERT(HostFilter::isUrlForbidden(u"https://other.example/image.png"_ustr));
    CPPUNIT_ASSERT(HostFilter::isUrlForbidden(u"https://cool.example.other/image.png"_ustr));
    CPPUNIT_ASSERT(HostFilter::isUrlForbidden(u"ftp://cool.example/image.png"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"other.example"_ustr));
    CPPUNIT_ASSERT(HostFilter::isFileUrlForbidden(u"file:///tmp/doc.ods"_ustr));
    CPPUNIT_ASSERT(HostFilter::isFileUrlForbidden(u"/tmp/doc.ods"_ustr));
    CPPUNIT_ASSERT(HostFilter::isFileUrlForbidden(u"\\\\server\\share\\doc.ods"_ustr));
    CPPUNIT_ASSERT(HostFilter::isFileUrlForbidden(u"../doc.ods"_ustr));
    CPPUNIT_ASSERT(HostFilter::isFileUrlForbidden(u"doc.ods"_ustr));
    CPPUNIT_ASSERT(HostFilter::isUrlForbidden(u"/tmp/doc.ods"_ustr));
    CPPUNIT_ASSERT(HostFilter::isOutsideScope(u"smb://server/share/doc.ods"_ustr));
}

void TestHostFilter::testScopeWithEmptyOrigin() {
    HostFilter::Scope const scope(u""_ustr);
    CPPUNIT_ASSERT(HostFilter::isUrlForbidden(u"https://cool.example/image.png"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"cool.example"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u""_ustr));
}

void TestHostFilter::testNestedScopes() {
    HostFilter::Scope const outer(u"https://cool.example"_ustr);
    HostFilter::Scope const inner(u"https://other.example"_ustr);
    CPPUNIT_ASSERT(HostFilter::isUrlForbidden(u"https://cool.example/image.png"_ustr));
    CPPUNIT_ASSERT(HostFilter::isUrlForbidden(u"https://other.example/image.png"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"cool.example"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"other.example"_ustr));
}

void TestHostFilter::testScopeEnds() {
    {
        HostFilter::Scope const scope(u"https://cool.example"_ustr);
        CPPUNIT_ASSERT(HostFilter::isFileUrlForbidden(u"file:///tmp/doc.ods"_ustr));
    }
    CPPUNIT_ASSERT(!HostFilter::isOutsideScope(u"file:///tmp/doc.ods"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isFileUrlForbidden(u"file:///tmp/doc.ods"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isUrlForbidden(u"https://other.example/image.png"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isForbidden(u"other.example"_ustr));
}

void TestHostFilter::testScopeOriginForAnotherThread() {
    CPPUNIT_ASSERT(!HostFilter::getScopeOrigin());
    {
        HostFilter::Scope const scope(u"https://cool.example"_ustr);
        auto const origin = HostFilter::getScopeOrigin();
        CPPUNIT_ASSERT(origin);
        CPPUNIT_ASSERT_EQUAL(u"https://cool.example"_ustr, *origin);
    }
    {
        HostFilter::Scope const outer(u"https://cool.example"_ustr);
        HostFilter::Scope const inner(u"https://cool.example"_ustr);
        auto const origin = HostFilter::getScopeOrigin();
        CPPUNIT_ASSERT(origin);
        CPPUNIT_ASSERT_EQUAL(u"https://cool.example"_ustr, *origin);
    }
    {
        HostFilter::Scope const outer(u"https://cool.example"_ustr);
        HostFilter::Scope const inner(u"https://other.example"_ustr);
        auto const origin = HostFilter::getScopeOrigin();
        CPPUNIT_ASSERT(origin);
        CPPUNIT_ASSERT_EQUAL(OUString(), *origin);
    }
    CPPUNIT_ASSERT(!HostFilter::getScopeOrigin());
}

void TestHostFilter::testReleasedScopesDoNotApply() {
    HostFilter::Scope const scope(u"https://cool.example"_ustr);
    {
        HostFilter::ScopeReleaser const releaser;
        CPPUNIT_ASSERT(!HostFilter::getScopeOrigin());
        CPPUNIT_ASSERT(!HostFilter::isFileUrlForbidden(u"file:///tmp/doc.ods"_ustr));
        CPPUNIT_ASSERT(!HostFilter::isUrlForbidden(u"https://other.example/image.png"_ustr));
        CPPUNIT_ASSERT(!HostFilter::isForbidden(u"other.example"_ustr));
    }
    CPPUNIT_ASSERT(HostFilter::isFileUrlForbidden(u"file:///tmp/doc.ods"_ustr));
    CPPUNIT_ASSERT(HostFilter::isUrlForbidden(u"https://other.example/image.png"_ustr));
    CPPUNIT_ASSERT(HostFilter::isForbidden(u"other.example"_ustr));
}

void TestHostFilter::testScopeInsideReleaserApplies() {
    HostFilter::Scope const outer(u"https://cool.example"_ustr);
    HostFilter::ScopeReleaser const releaser;
    HostFilter::Scope const inner(u"https://other.example"_ustr);
    CPPUNIT_ASSERT(!HostFilter::isUrlForbidden(u"https://other.example/image.png"_ustr));
    CPPUNIT_ASSERT(HostFilter::isUrlForbidden(u"https://cool.example/image.png"_ustr));
    auto const origin = HostFilter::getScopeOrigin();
    CPPUNIT_ASSERT(origin);
    CPPUNIT_ASSERT_EQUAL(u"https://other.example"_ustr, *origin);
}

void TestHostFilter::testScopeAllowsNewDocuments() {
    HostFilter::Scope const scope(u"https://cool.example"_ustr);
    CPPUNIT_ASSERT(!HostFilter::isOutsideScope(u"private:factory/scalc"_ustr));
    CPPUNIT_ASSERT(!HostFilter::isFileUrlForbidden(u"private:factory/scalc"_ustr));
    CPPUNIT_ASSERT(HostFilter::isOutsideScope(u"private:stream"_ustr));
}

CPPUNIT_TEST_SUITE_REGISTRATION(TestHostFilter);
}

#endif

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
