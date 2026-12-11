/* -*- Mode: C++; tab-width: 4; indent-tabs-mode: nil; c-basic-offset: 4; fill-column: 100 -*- */
/*
 * Copyright the Collabora Online contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

#pragma once

#include <chrono>
#include <memory>
#include <string_view>

class StreamSocket;

/// The sign-in of a user through the file plugin, in a window of the user's browser.
namespace FilePluginSignIn
{
/// The address, below the service root, that the identity provider sends a sign-in window back
/// to.
constexpr std::string_view CallbackPath = "/cool/signin/callback";

/// How long a session waits for its user to sign in, or zero for no limit.
std::chrono::seconds getWaitLimit();

/// Answers the sign-in window that the identity provider sent back to CallbackPath, with a page
/// that hands the answer to the document that opened the window.
void handleCallback(const std::shared_ptr<StreamSocket>& socket);
} // namespace FilePluginSignIn

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
