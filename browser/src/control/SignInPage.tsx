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
/* global _ */

/*
 * The page that covers the editor until the user signs in, to open a protected document or to
 * go on saving one. Its button opens the sign-in window, because a browser opens a window only
 * for a click.
 */

namespace SignInPage {
  let page: HTMLElement | null = null;
  let status: HTMLElement | null = null;
  let button: HTMLElement | null = null;
  let signInAddress = '';
  let signInWindow: Window | null = null;
  let signInAgain = false;
  let inertElements: HTMLElement[] = [];

  export function isShown(): boolean {
    return page !== null;
  }

  // Shows the page for a sign-in at address. retry says that the last sign-in did not succeed,
  // and again that the document is loaded.
  export function show(address: string, retry: boolean, again: boolean): void {
    hide();
    signInAddress = window.sanitizeUrl(address);
    signInAgain = again;
    if (again) setDocumentInert(true);

    status = (
      <p class="sign-in-page-status" role="status">
        {_('Signing in opens a new window.')}
      </p>
    );
    button = (
      <button
        class="button button-primary sign-in-page-button"
        type="button"
        onClick={openSignInWindow}
      >
        {_('Sign in')}
      </button>
    );
    page = (
      <div
        class={again ? 'sign-in-page sign-in-page-again' : 'sign-in-page'}
        role="dialog"
        aria-modal="true"
        aria-labelledby="sign-in-page-title"
        aria-describedby="sign-in-page-message"
        tabindex="-1"
      >
        <div class="sign-in-page-card">
          <img
            class="sign-in-page-icon"
            src={app.LOUtil.getImageURL('lc_protect.svg')}
            alt=""
          />
          <h1 id="sign-in-page-title" class="sign-in-page-title">
            {again ?
              _('Your sign-in has expired')
            : _('This document is protected')}
          </h1>
          <p id="sign-in-page-message" class="sign-in-page-message">
            {again ?
              _('Sign in again to save the document.')
            : _('Sign in to open it.')}
          </p>
          {retry ?
            <p class="sign-in-page-error" role="alert">
              {_('The sign-in did not succeed. Try again.')}
            </p>
          : null}
          {button}
          {status}
        </div>
      </div>
    );

    document.body.appendChild(page);
    page.focus();
    window.addEventListener('message', onAnswer);
  }

  export function hide(): void {
    if (!page) return;
    window.removeEventListener('message', onAnswer);
    signInWindow = null;
    page.remove();
    page = null;
    status = null;
    button = null;
    if (signInAgain) {
      signInAgain = false;
      setDocumentInert(false);
      app.map.focus();
    }
  }

  // Focus and typed keys stay out of the loaded document and its toolbars while the page
  // covers them.
  export function setDocumentInert(inert: boolean): void {
    if (inert) {
      for (const element of Array.from(document.body.children)) {
        if (element instanceof HTMLElement && !element.inert) {
          element.inert = true;
          inertElements.push(element);
        }
      }
      return;
    }

    for (const element of inertElements) element.inert = false;
    inertElements = [];
  }

  // The sign-in is a window of its own, because identity providers refuse to be shown in a frame.
  function openSignInWindow(): void {
    if (!status || !button) return;

    const width = Math.min(600, window.screen.width);
    const height = Math.min(700, window.screen.height);
    const left = window.screenX + (window.outerWidth - width) / 2;
    const top = window.screenY + (window.outerHeight - height) / 2;
    // Only the answer of the latest window is taken, so an earlier one closes.
    if (signInWindow) signInWindow.close();
    signInWindow = window.open(
      signInAddress,
      '_blank',
      'popup,width=' +
        width +
        ',height=' +
        height +
        ',left=' +
        left +
        ',top=' +
        top,
    );

    if (!signInWindow) {
      status.textContent = _(
        'The browser blocked the sign-in window. Allow pop-ups for this page and try again.',
      );
      return;
    }

    status.textContent = _('Complete the sign-in in the new window.');
    button.textContent = _('Open the sign-in window again');
  }

  // Sends on the answer of the sign-in, which the window that this page opened posts from a
  // page of this server.
  function onAnswer(e: MessageEvent): void {
    if (e.origin !== window.location.origin) return;
    if (!signInWindow || e.source !== signInWindow) return;
    if (!e.data || e.data.MessageId !== 'signin') return;

    // The server asks for a new sign-in when the answer is not one that it can use.
    const query = e.data.Query;
    const usable = typeof query === 'string' && /^\S+$/.test(query);
    // A client that went idle while the user signed in sends nothing until it is active.
    app.idleHandler.notifyActive();
    app.socket.sendMessage(usable ? 'signin ' + query : 'signin');
    if (status) status.textContent = _('Signing in...');
  }
}
