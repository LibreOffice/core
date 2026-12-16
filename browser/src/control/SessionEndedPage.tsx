/* -*- js-indent-level: 8; fill-column: 100 -*- */

/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

/*
 * The page that covers the editor permanently when the session ended and the user can do nothing
 * about it.
 */

namespace SessionEndedPage {
  export function show(reason: string): void {
    SignInPage.hide();
    SignInPage.setDocumentInert(true);

    const page: HTMLElement = (
      <div class="sign-in-page session-ended-page" role="alert" tabindex="-1">
        <div class="sign-in-page-card">
          <img
            class="sign-in-page-icon"
            src={app.LOUtil.getImageURL('lc_protect.svg')}
            alt=""
          />
          <h1 class="sign-in-page-title">{reason}</h1>
        </div>
      </div>
    );
    document.body.appendChild(page);
    page.focus();
  }
}
