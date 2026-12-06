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

#include <limits>

#include <o3tl/float_int_conversion.hxx>
#include <sal/types.h>

static_assert(o3tl::saturating_cast<sal_Int32>(12.0) == 12);
static_assert(o3tl::saturating_cast<sal_Int32>(-12.0) == -12);
static_assert(o3tl::saturating_cast<sal_Int32>(1e10) == SAL_MAX_INT32);
static_assert(o3tl::saturating_cast<sal_Int32>(-1e10) == SAL_MIN_INT32);
static_assert(o3tl::saturating_cast<sal_Int32>(std::numeric_limits<double>::infinity())
              == SAL_MAX_INT32);

static_assert(o3tl::saturating_cast<sal_uInt32>(12.0) == 12);
static_assert(o3tl::saturating_cast<sal_uInt32>(1e10) == SAL_MAX_UINT32);
// A value between -1 and 0 truncates to 0, and anything lower is below the range
static_assert(o3tl::saturating_cast<sal_uInt32>(-0.5) == 0);
static_assert(o3tl::saturating_cast<sal_uInt32>(-12.0) == 0);
static_assert(o3tl::saturating_cast<sal_uInt16>(-1e10) == 0);
static_assert(o3tl::saturating_cast<sal_uInt32>(-std::numeric_limits<double>::infinity()) == 0);

// A NaN is below every range
static_assert(o3tl::saturating_cast<sal_Int32>(std::numeric_limits<double>::quiet_NaN())
              == SAL_MIN_INT32);
static_assert(o3tl::saturating_cast<sal_uInt32>(std::numeric_limits<double>::quiet_NaN()) == 0);

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
