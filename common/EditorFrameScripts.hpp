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

#include <string>

// The scripts that CODA runs in the editor frame, the iframe into which the integrator posts its
// form for coolwsd's editor page:
namespace EditorFrameScripts {

// The fragment of an editor frame that shows the server's own editor, and the reasons why CODA does
// not load a document from a server itself (the server's client_document_loading.enable is off, the
// server is too old for CODA, or CODA is too old for the server):
inline std::string const serverEditorFragment = "coda-server";
inline std::string const disabledReason = "disabled";
inline std::string const unsupportedReason = "unsupported";
inline std::string const outdatedReason = "outdated";

// The reason why the frame shows the server's own editor after CODA's page in it switched its
// document to the server (for collaborative editing, or as the integrator allows no local copy):
inline std::string const switchReason = "switch";

inline bool isServerEditorReason(std::string const & reason) {
    return reason == disabledReason || reason == unsupportedReason || reason == outdatedReason
        || reason == switchReason;
}

// Replaces coolwsd's page in the editor frame with an empty document before it is parsed, unless
// the frame shows the server's own editor:
inline std::string const emptyCoolPageScript = R"JS(
if (window !== window.top && location.pathname.endsWith('/cool.html')
    && location.hash !== '#)JS" + serverEditorFragment + R"JS(') {
    document.open();
    document.close();
}
)JS";

// Adds the class qt-app to the body of the server's own editor in the editor frame. With that
// class the page shows a cell pointer that Qt WebEngine 6.11 can draw.
inline std::string const serverEditorQtClassScript = R"JS(
if (window !== window.top && location.pathname.endsWith('/cool.html')
    && location.hash === '#)JS" + serverEditorFragment + R"JS(') {
    document.addEventListener('DOMContentLoaded', () => document.body.classList.add('qt-app'));
}
)JS";

// A JS function of the address of coolwsd's editor page, whose promise gives the reason why the
// server does not allow client document loading, or else null (also when the server cannot be
// asked, which leaves the outcome to the connection to its /cool/collab):
inline std::string const clientDocumentLoadingRefusalScript = R"JS(
(editorUrl) => {
    // A coolwsd that does not say whether it allows client document loading is older than that
    // setting (so its administrator cannot switch client document loading off, even where it has
    // /cool/collab):
    const editorPath = new URL(editorUrl).pathname;
    const root = editorPath.slice(0, Math.max(editorPath.indexOf('/browser/'), 0));
    return fetch(root + '/hosting/capabilities', { signal: AbortSignal.timeout(10000) })
        .then((response) => {
            if (!response.ok) {
                throw new Error('/hosting/capabilities returned ' + response.status);
            }
            return response.json();
        })
        .then((capabilities) => {
            if (capabilities?.hasClientDocumentLoadingSupport === true) {
                return null;
            } else if (capabilities?.hasClientDocumentLoadingSupport === false) {
                return ')JS" + disabledReason + R"JS(';
            } else {
                return ')JS" + unsupportedReason + R"JS(';
            }
        }, () => null);
}
)JS";

// Posts the integrator's form into the editor frame again, for the server's editor. It
// returns false and posts nothing when the frame is not on editorOrigin.
inline std::string const serverEditorFormScript = R"JS(
(editorUrl, editorOrigin, formBody) => {
    // Native code passes editorOrigin, as a page in the frame can
    // replace URL but cannot replace location.origin.
    if (location.origin !== editorOrigin)
        return false;

    const url = new URL(editorUrl);
    url.hash = ')JS" + serverEditorFragment + R"JS(';
    const fields = new URLSearchParams(formBody);
    const pageToken = decodeURIComponent(window._codaRemoteInfo?.accessToken ?? '');

    // The page keeps the token that the integrator renewed, so the form posts that one.
    if (pageToken && pageToken !== fields.get('access_token')) {
        fields.set('access_token', pageToken);
        fields.set('access_token_ttl', app.map.options.docParams.access_token_ttl);
    }

    const form = document.createElement('form');
    form.method = 'POST';
    form.action = url.href;
    for (const [name, value] of fields) {
        const input = document.createElement('input');
        input.type = 'hidden';
        input.name = name;
        input.value = value;
        form.append(input);
    }
    document.body.append(form);
    form.submit();
    return true;
}
)JS";

}

/* vim:set shiftwidth=4 softtabstop=4 expandtab: */
