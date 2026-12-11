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

#include <config.h>

#include "FilePluginSignIn.hpp"

#include <common/ConfigUtil.hpp>
#include <net/HttpRequest.hpp>
#include <net/Socket.hpp>
#include <wsd/FileServer.hpp>

namespace FilePluginSignIn
{
std::chrono::seconds getWaitLimit()
{
    return ConfigUtil::getConfigValue<std::chrono::seconds>(
        "storage.wopi.file_plugin.signin_timeout_secs", 600);
}

void handleCallback(const std::shared_ptr<StreamSocket>& socket)
{
    // The page gives the answer to the document that opened the window, when that document is
    // one of this server, and the document sends it on over its own connection. So a sign-in
    // ends only in the browser that it started in.
    static constexpr std::string_view Page =
        "<!doctype html>\n<html><head><meta charset=\"utf-8\"><title>Sign in</title><script>\n"
        "if (window.opener) {\n"
        "  window.opener.postMessage(\n"
        "    { MessageId: 'signin', Query: window.location.search.substring(1) },\n"
        "    window.location.origin);\n"
        "  window.close();\n"
        "}\n"
        "</script></head><body>"
        "<p>This window was not opened from the document. Sign in again from the document.</p>"
        "</body></html>\n";

    http::Response response(http::StatusCode::OK);
    FileServerRequestHandler::hstsHeaders(response);
    response.set("Cache-Control", "no-store");
    response.set("Referrer-Policy", "no-referrer");
    response.set("X-Content-Type-Options", "nosniff");
    response.set("Content-Security-Policy",
                 "default-src 'none'; script-src 'unsafe-inline'; frame-ancestors 'none'");
    response.setBody(std::string(Page), "text/html; charset=utf-8");
    socket->sendAndShutdown(response);
}
} // namespace FilePluginSignIn

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
