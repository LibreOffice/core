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

/// Starts the thread that loads the engine library, initialises the engine, and then runs the
/// engine's run loop. The engine initialises only once serverStarted() has been called. Calls after
/// the first do nothing. Only CODA-Q, CODA-M and CODA-W have this function.
void startEngine();

/// Records that the server has set the environment variables that the engine reads as it
/// initialises. Only CODA-Q, CODA-M and CODA-W have this function.
void serverStarted();

/// The values of a command whose answer is the same for every document, as the JSON that the
/// engine gives for it in a document, or an empty string when the engine has none. Starts the
/// engine if it has not started yet, and waits until it has initialised and answered. Only CODA-Q,
/// CODA-M and CODA-W have this function.
std::string getGlobalCommandValues(const std::string& command);

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
