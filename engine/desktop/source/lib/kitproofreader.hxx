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

#include <sal/config.h>

#include <string_view>

namespace desktop::proofreader {

// Make the extension's remote function that options names the proofreader of the languages that
// options lists (with options the JSON text of an object with the BCP 47 language tags in its array
// member "languages" and the function's name in its member "check", and with script, which has a
// terminating NUL, and source and line as for jsuno::execute):
void registerProofreader(
    std::string_view extensionId, std::string_view options, std::string_view script,
    std::string_view source, int line);

}

/* vim:set shiftwidth=4 softtabstop=4 expandtab cinoptions=b1,g0,N-s cinkeys+=0=break: */
