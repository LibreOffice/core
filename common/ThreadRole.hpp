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

// Clang's thread safety analysis, with being on a given thread as the capability. State marked
// OWNED_BY a ThreadRole may only be used where that role is held: in a function marked
// REQUIRES_THREAD, or after a call to a function marked ASSERTS_THREAD.
// NO_THREAD_CHECK marks a function that reads such state from another thread on purpose.
#if defined(__clang__)
#pragma clang diagnostic error "-Wthread-safety-analysis"
#define THREAD_ROLE __attribute__((capability("role")))
#define OWNED_BY(x) __attribute__((guarded_by(x)))
#define REQUIRES_THREAD(x) __attribute__((requires_capability(x)))
#define ASSERTS_THREAD(x) __attribute__((assert_capability(x)))
#define NO_THREAD_CHECK __attribute__((no_thread_safety_analysis))
#else
#define THREAD_ROLE
#define OWNED_BY(x)
#define REQUIRES_THREAD(x)
#define ASSERTS_THREAD(x)
#define NO_THREAD_CHECK
#endif

class THREAD_ROLE ThreadRole
{
};

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
