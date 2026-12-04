/*
 * Copyright the Collabora Online contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

interface Bridge {
	useServerEditor?: (reason: string) => void;
}

interface Window {
	postMobileError: (message: string) => void;
}

class MacOSAppInitializer extends AppInitializerBase {
	constructor() {
		super();

		window.ThisIsTheMacOSApp = true;
		// No server to switch translation on: the user sets a provider up
		// in the Options dialog, and the engine keeps the command disabled
		// until one is.
		window.translationEnabled = true;
		window.postMobileMessage = function (msg: string) {
			return window.webkit.messageHandlers.lok.postMessage(msg);
		};
		window.postMobileCall = window.postMobileMessage;
		window.postMobileError = function (msg) {
			return window.webkit.messageHandlers.error.postMessage(msg);
		};
		window.postMobileDebug = function (msg) {
			return window.webkit.messageHandlers.debug.postMessage(msg);
		};

		window.userInterfaceMode = window.coolParams.get('userinterfacemode');

		if (window.codaRemotePage) {
			// The integrator around a remote page sends Host_PostmessageReady, as to a browser.
			this._boundPostMessageHandler = this.postMessageHandler.bind(this);
			window.addEventListener('message', this._boundPostMessageHandler, false);
			// CODA-M can show the server's own editor in the frame instead, for one of
			// the reasons in common/EditorFrameScripts.hpp (also after the switch to the
			// server, which mutes window.postMobileCall):
			const call = window.postMobileCall;
			const send = (kind: string, msg: string) => call(kind + ' ' + msg);
			this.setUpRemoteBridge(send, {
				useServerEditor: (reason) => {
					send('serverEditor', reason);
				},
			});
		}
	}
}
