/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * This file is part of the Collabora Office project.
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */
#pragma once

#include <sal/config.h>

#include <basegfx/numeric/ftools.hxx>
#include <sal/types.h>
#include <o3tl/strong_int.hxx>
#include <o3tl/unit_conversion.hxx>
#include <cstdlib>
#include <numeric>

template <int N> struct FractionTag;
// 1/Nth fraction of a degree
template <typename I, int N> using Degree = o3tl::strong_int<I, FractionTag<N>>;

/** tenths of a Degree, normally rotation */
typedef Degree<sal_Int16, 10> Degree10;

/** custom literal */
constexpr Degree10 operator""_deg10(unsigned long long n) { return Degree10{ n }; }

/** hundredths of a Degree, normally rotation */
typedef Degree<sal_Int32, 100> Degree100;

// Android has trouble calling the correct overload of std::abs
#ifdef ANDROID
inline Degree100 abs(Degree100 x) { return Degree100(std::abs(static_cast<int>(x.get()))); }
#else
inline Degree100 abs(Degree100 x) { return Degree100(std::abs(x.get())); }
#endif

/** custom literal */
constexpr Degree100 operator""_deg100(unsigned long long n) { return Degree100{ n }; }

/** 60000ths of a Degree */
typedef Degree<sal_Int32, 60000> Degree60000;

/** custom literal */
constexpr Degree60000 operator""_deg60000(unsigned long long n) { return Degree60000{ n }; }

/** conversion functions */

template <class To, typename IofFrom, int NofFrom> inline To to(Degree<IofFrom, NofFrom> x)
{
    constexpr int NofTo = []<typename I, int N>(Degree<I, N>) { return N; }(To{ 0 });
    constexpr sal_Int64 m = NofTo / std::gcd(NofTo, NofFrom);
    constexpr sal_Int64 d = NofFrom / std::gcd(NofTo, NofFrom);
    return To{ o3tl::convert(x.get(), m, d) };
}

template <typename I, int N> double toRadians(Degree<I, N> x)
{
    return basegfx::deg2rad<N>(x.get());
}
template <typename I, int N> double toDegrees(Degree<I, N> x)
{
    return x.get() / static_cast<double>(N);
}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
