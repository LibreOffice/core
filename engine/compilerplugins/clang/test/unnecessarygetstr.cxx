/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#include <sal/config.h>

#include <ostream>
#include <sstream>
#include <string_view>
#include <string>

#include <rtl/strbuf.hxx>
#include <rtl/string.hxx>
#include <rtl/ustrbuf.hxx>
#include <rtl/ustring.hxx>
#include <sal/log.hxx>

namespace test2
{
// call to param that takes string_view
void f2(bool, std::string_view);
void f2(bool, std::u16string_view);
struct Foo2
{
    void f2(bool, std::string_view);
    void f2(bool, std::u16string_view);
};
void testOString(Foo2& foo)
{
    OString s;
    // expected-error@+1 {{unnecessary call to 'getStr' when passing to string_view constructor [loplugin:unnecessarygetstr]}}
    f2(true, s.getStr());
    // expected-error@+1 {{unnecessary call to 'getStr' when passing to string_view constructor [loplugin:unnecessarygetstr]}}
    foo.f2(true, s.getStr());
    // expected-error@+1 {{unnecessary call to 'getStr' when passing to string_view constructor [loplugin:unnecessarygetstr]}}
    foo.f2(true, OString::boolean(true).getStr());
    // expected-error@+1 {{unnecessary call to 'getStr' when passing to string_view constructor [loplugin:unnecessarygetstr]}}
    foo.f2(true, OString::number(12).getStr());
}
void testOUString(Foo2& foo)
{
    OUString s;
    // expected-error@+1 {{unnecessary call to 'getStr' when passing to string_view constructor [loplugin:unnecessarygetstr]}}
    f2(true, s.getStr());
    // expected-error@+1 {{unnecessary call to 'getStr' when passing to string_view constructor [loplugin:unnecessarygetstr]}}
    foo.f2(true, s.getStr());
    // expected-error@+1 {{unnecessary call to 'getStr' when passing to string_view constructor [loplugin:unnecessarygetstr]}}
    foo.f2(true, OUString::boolean(true).getStr());
    // expected-error@+1 {{unnecessary call to 'getStr' when passing to string_view constructor [loplugin:unnecessarygetstr]}}
    foo.f2(true, OUString::number(12).getStr());
}
}

namespace test3
{
// call to param that takes string_view
void f2(bool, std::string_view);
struct Foo2
{
    void f2(bool, std::string_view);
};
void test3(Foo2& foo)
{
    std::string s;
    // expected-error@+1 {{unnecessary call to 'c_str' when passing to string_view constructor [loplugin:unnecessarygetstr]}}
    f2(true, s.c_str());
    // expected-error@+1 {{unnecessary call to 'c_str' when passing to string_view constructor [loplugin:unnecessarygetstr]}}
    foo.f2(true, s.c_str());
}
}

namespace test4
{
void test()
{
    std::string s;
    // expected-error@+1 {{unnecessary call to 'c_str' when passing to OUString::createFromAscii [loplugin:unnecessarygetstr]}}
    OUString::createFromAscii(s.c_str());
}
}

namespace test5
{
void test(std::string v, OString o)
{
    // expected-error@+1 {{unnecessary call to 'c_str' when passing to string_view constructor [loplugin:unnecessarygetstr]}}
    std::string_view s1(v.c_str());
    // expected-error@+1 {{unnecessary call to 'getStr' when passing to string constructor [loplugin:unnecessarygetstr]}}
    [[maybe_unused]] std::string s2(o.getStr());
}
}

namespace test6 {

void test(OString o, OStringBuffer b, std::string v) {
    // expected-error@+1 {{unnecessary call to 'getStr' when passing to string constructor [loplugin:unnecessarygetstr]}}
    [[maybe_unused]] std::string s1(o.getStr(), o.getLength());
    // no warning expected:
    [[maybe_unused]] std::string s2(o.getStr(), 1);
    // expected-error@+1 {{unnecessary call to 'c_str' when passing to string constructor [loplugin:unnecessarygetstr]}}
    [[maybe_unused]] std::string s3(v.c_str(), v.size());
    // expected-error@+1 {{unnecessary call to 'getStr' when passing to string_view constructor [loplugin:unnecessarygetstr]}}
    [[maybe_unused]] std::string_view s4(o.getStr(), o.getLength());
    // no warning expected:
    [[maybe_unused]] std::string_view s5(o.getStr(), o.getLength() + 1);
    // expected-error@+1 {{unnecessary call to 'getStr' when passing to OString constructor [loplugin:unnecessarygetstr]}}
    [[maybe_unused]] OString s6(b.getStr());
    // expected-error@+1 {{unnecessary call to 'getStr' when passing to OString constructor [loplugin:unnecessarygetstr]}}
    [[maybe_unused]] OString s7(b.getStr(), b.getLength());
    // no warning expected:
    [[maybe_unused]] OString s8(b.getStr(), 1);
}

void test(OUString o, OUStringBuffer b, std::u16string v) {
    // expected-error@+1 {{unnecessary call to 'getStr' when passing to string constructor [loplugin:unnecessarygetstr]}}
    [[maybe_unused]] std::u16string s1(o.getStr(), o.getLength());
    // no warning expected:
    [[maybe_unused]] std::u16string s2(o.getStr(), 1);
    // expected-error@+1 {{unnecessary call to 'c_str' when passing to string constructor [loplugin:unnecessarygetstr]}}
    [[maybe_unused]] std::u16string s3(v.c_str(), v.size());
    // expected-error@+1 {{unnecessary call to 'getStr' when passing to string_view constructor [loplugin:unnecessarygetstr]}}
    [[maybe_unused]] std::u16string_view s4(o.getStr(), o.getLength());
    // no warning expected:
    [[maybe_unused]] std::u16string_view s5(o.getStr(), o.getLength() + 1);
    // expected-error@+1 {{unnecessary call to 'getStr' when passing to OUString constructor [loplugin:unnecessarygetstr]}}
    [[maybe_unused]] OUString s6(b.getStr());
    // expected-error@+1 {{unnecessary call to 'getStr' when passing to OUString constructor [loplugin:unnecessarygetstr]}}
    [[maybe_unused]] OUString s7(b.getStr(), b.getLength());
    // no warning expected:
    [[maybe_unused]] OUString s8(b.getStr(), 1);
}

struct S {
    OString o1;
    OString o2;
    void test() const {
        // expected-error@+1 {{unnecessary call to 'getStr' when passing to string_view constructor [loplugin:unnecessarygetstr]}}
        [[maybe_unused]] std::string_view s1(o1.getStr(), o1.getLength());
        // no warning expected
        [[maybe_unused]] std::string_view s2(o1.getStr(), o2.getLength());
    }
};

}

// no warning expected
namespace test7
{
void test(const OString& v) { std::stringstream aStream(v.getStr()); }
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
