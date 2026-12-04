/* eslint-disable @typescript-eslint/no-non-null-assertion */
/*
 * Copyright the Collabora Online contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

type WebChannelTransport = unknown;

declare class QWebChannel {
	constructor(
		transport: WebChannelTransport,
		callback: (channel: { objects: Record<string, object> }) => void,
	);
}

interface Window {
	qt?: {
		webChannelTransport: WebChannelTransport;
	};
	postMobileMessageKeepAlive: (msg: string) => void;
}

class QtAppInitializer extends AppInitializerBase {
	constructor() {
		super();
		window.ThisIsTheQtApp = true;
		// No server to switch translation on: the user sets a provider up
		// in the Options dialog, and the engine keeps the command disabled
		// until one is.
		window.translationEnabled = true;

		if (window.codaRemotePage) {
			// The integrator around a remote page sends Host_PostmessageReady, as to a browser.
			this._boundPostMessageHandler = this.postMessageHandler.bind(this);
			window.addEventListener('message', this._boundPostMessageHandler, false);
			this.sendOverCoolLocal(window.codaRemotePage.messageUrl);
			return;
		}

		const messageQueue: { type: 'cool' | 'error' | 'debug'; msg: string }[] =
			[];

		// Define safe stub functions that queue messages, as QWebChannel doesn't initialize immediately.
		window.postMobileMessage = (msg: string) =>
			messageQueue.push({ type: 'cool', msg });
		window.postMobileCall = window.postMobileMessage;
		window.postMobileError = (msg) => messageQueue.push({ type: 'error', msg });
		window.postMobileDebug = (msg) => messageQueue.push({ type: 'debug', msg });
		window.userInterfaceMode = window.coolParams.get('userinterfacemode');

		// Initialize QWebChannel and replace stubs when bridge is ready
		// eslint-disable-next-line no-undef
		new QWebChannel(window.qt!.webChannelTransport, (channel) => {
			const bridge = channel.objects.bridge as Bridge;
			window.bridge = bridge;

			// Replace stubs with real implementations
			window.postMobileMessage = (msg: string) => window.bridge!.cool(msg);
			window.postMobileCall = window.postMobileMessage;
			window.postMobileError = (msg) => window.bridge!.error(msg);
			window.postMobileDebug = (msg) => window.bridge!.debug(msg);

			// Flush queued messages
			for (const { type, msg } of messageQueue) {
				if (typeof bridge[type] === 'function') {
					bridge[type](msg);
				}
			}
			messageQueue.length = 0;

			// Pull the full persistent pref set from the native side
			// in one shot and prime the pref cache.  The
			// bridge-backed store is origin-independent.  After
			// this lands, every prefs.get() hits the cache and
			// stays synchronous.
			bridge.getAllPrefs((jsonStr: string) => {
				try {
					const obj = JSON.parse(jsonStr || '{}');
					for (const [key, value] of Object.entries(obj)) {
						window.prefs._localStorageCache[key] = value as string; // TODO: if this type assertion doesn't hold, pref getters will do weird things
					}
				} catch (e) {
					console.warn('getAllPrefs parse failed: ' + e);
				}
				console.log('getAllPrefs parse ended, _bridgeReady');
			});

			window.bridgeReady = true;
			window.dispatchEvent(new Event('bridgeready'));
			if (bridge.debug) {
				bridge.debug('Qt bridge initialized');
			}
		});
	}

	// A remote page sits in an integrator's editor frame, which has no web channel. Each message
	// goes in the URL of a GET to coollocal://message, as Qt WebEngine cannot read a request body
	// safely. A message waits for the reply to the one before, so native code takes them in
	// order. postMobileCall returns the reply.
	sendOverCoolLocal(messageUrl: string) {
		// Chromium takes a URL of up to 2 MiB. A UTF-16 unit encodes to at most 9 characters, so
		// a part of 128 Ki units stays under 1.2 MB, and a longer message goes in parts.
		const maxPartUnits = 128 * 1024;
		const get = (kind: string, text: string, options?: RequestInit) => {
			return fetch(
				messageUrl + '&kind=' + kind + '&message=' + encodeURIComponent(text),
				options,
			);
		};

		// encodeURIComponent refuses half a surrogate pair, so a part never ends inside one.
		const splitIntoParts = (msg: string) => {
			const parts = [];
			let start = 0;
			while (msg.length - start > maxPartUnits) {
				const lastCode = msg.charCodeAt(start + maxPartUnits - 1);
				const endsInPair = lastCode >= 0xd800 && lastCode <= 0xdbff;
				const end = start + maxPartUnits - (endsInPair ? 1 : 0);
				parts.push(msg.slice(start, end));
				start = end;
			}

			parts.push(msg.slice(start));
			return parts;
		};

		let previous: Promise<string | void> = Promise.resolve();
		const send = (kind: string, msg: string) => {
			const sent = previous.then(async () => {
				const parts = splitIntoParts(msg);
				const last = parts.pop()!;
				// The parts go one after another, so native code joins them in order. A wait is
				// short: native code answers each part at once, with an empty reply.
				for (const part of parts) {
					// eslint-disable-next-line no-await-in-loop -- each part waits for the one before
					await get('part', part);
				}

				const response = await get(kind, last);
				return response.text();
			});
			previous = sent.catch(() => {
				/* no-op */
			});
			return sent;
		};

		window.postMobileMessage = (msg: string) => {
			send('cool', msg);
		};
		window.postMobileCall = (msg: string) => send('cool', msg);
		window.postMobileMessageKeepAlive = (msg: string) => {
			get('cool', msg, { keepalive: true });
		};
		window.postMobileError = (msg) => {
			send('error', msg);
		};
		window.postMobileDebug = (msg) => {
			send('debug', msg);
		};
		window.userInterfaceMode = window.coolParams.get('userinterfacemode');

		// CODA-Q can show the server's own editor in the frame instead, for one of the
		// reasons in common/EditorFrameScripts.hpp:
		this.setUpRemoteBridge(send, {
			useServerEditor: (reason) => {
				send('serverEditor', reason);
			},
		});
	}
}
