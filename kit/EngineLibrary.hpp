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

/// Starts to load the engine library in a thread of its own. The engine then initialises sooner
/// when the first document opens. Calls after the first do nothing. Only CODA-Q, CODA-M and
/// CODA-W have this function.
void preloadEngineLibrary();

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
