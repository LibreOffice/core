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

// A member function marked LIFETIME_BOUND returns a reference into the object it is called on,
// so clang warns when the result outlives a temporary object.
// Mark the accessors that return a reference on classes that are usually made as temporary objects
// by a helper that returns them by value, such as TileCombined::parse, because nothing at the call
// shows that the object is gone at the end of the statement.
#if defined(__clang__)
#define LIFETIME_BOUND [[clang::lifetimebound]]
#else
#define LIFETIME_BOUND
#endif

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
