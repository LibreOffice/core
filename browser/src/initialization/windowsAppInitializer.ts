/*
 * Copyright the Collabora Online contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

interface Window {
	chrome: {
		webview: {
			postMessage: (message: string) => void;
			addEventListener: <K extends keyof WindowEventMap>(
				type: K,
				callback: (event: WindowEventMap[K]) => void,
			) => void;
		};
	};
}

class WindowsAppInitializer extends AppInitializerBase {
	constructor() {
		super();

		window.ThisIsTheWindowsApp = true;
		// No server to switch translation on: the user sets a provider up
		// in the Options dialog, and the engine keeps the command disabled
		// until one is.
		window.translationEnabled = true;
		window.postMobileMessage = function (msg: string) {
			window.chrome.webview.postMessage('MSG ' + msg);
		};

		// Here, and elsewhere, things would be nicer if we just used JSON for all our
		// messages, instead of plain text with a home-grown syntax of mostly "command
		// parameter1=value..."  but also some cases of "command JSON".

		// The name "postMobileCall" is a bit misleading as this isn't just "posting" a
		// message like the other postMobileFoo() functions, but to be used when a return
		// value is expected. In other platforms, the postMobileMessage() can be used for
		// that, too, but not on Windows. The WebView2 has no built-in request/reply
		// correlation, so we tag each call with an id and match the native reply to it.
		window.postMobileCall = (() => {
			let nextId = 1;
			const pending = new Map();

			// The native side replies with PostWebMessageAsJson({id, reply}); the
			// value arrives here already parsed (not eval'd from injected JS source),
			// so reply is a real JS value (string or object) exactly as the caller
			// expects, and Windows paths in the payload can't corrupt anything.
			window.chrome.webview.addEventListener(
				'message',
				(event: MessageEvent) => {
					const data = event.data;
					if (!data || typeof data.id !== 'number' || !pending.has(data.id))
						return;
					const resolveFunc = pending.get(data.id);
					pending.delete(data.id);
					resolveFunc(data.reply);
				},
			);

			return function call(msg: string) {
				return new Promise((resolveFunc) => {
					const id = nextId++;
					pending.set(id, resolveFunc);
					window.chrome.webview.postMessage('CALL ' + id + ' ' + msg);
				});
			};
		})();

		// A file dragged in from the desktop is handled by the app, which needs the path
		// of the file, something the web side never gets to see. Report the arriving
		// drag, and the app takes the drop from there. Reporting it again as the drag
		// moves on costs nothing and covers the case of the first event being missed.
		const reportFileDrag = (event: DragEvent) => {
			if (
				event.dataTransfer &&
				Array.prototype.includes.call(event.dataTransfer.types, 'Files')
			)
				window.postMobileMessage('FILEDRAGENTER');
		};
		window.addEventListener('dragenter', reportFileDrag, true);
		window.addEventListener('dragover', reportFileDrag, true);

		// The native side also posts messages of its own, rather than replies to a
		// postMobileCall(). Those carry a command name instead of a call id. A file
		// dragged from the desktop onto the document arrives this way: the app decides
		// from the file name whether the file opens as a document of its own or goes
		// into the current document, and only the second kind gets posted here.
		window.chrome.webview.addEventListener('message', (event) => {
			const data = event.data;
			if (!data || data.command !== 'insertdroppedfile') return;
			const docLayer = window.app.map ? window.app.map._docLayer : null;
			if (docLayer)
				docLayer.insertDroppedFile(
					data.name,
					data.mimetype,
					data.data,
					data.x,
					data.y,
				);
		});

		// FIXME: No registration of separate handlers in Windows WebView2, so just log
		// errors and debug messages? Maybe instead send a JSON object with separate name
		// and body? But then we would have to parse that JSON object from the string in C#
		// anyway.
		window.postMobileError = function (msg) {
			window.chrome.webview.postMessage('ERR ' + msg);
		};
		window.postMobileDebug = function (msg) {
			window.chrome.webview.postMessage('DBG ' + msg);
		};

		window.userInterfaceMode = window.coolParams.get('userinterfacemode');

		if (window.codaRemotePage) {
			// The integrator around a remote page sends Host_PostmessageReady, as to a browser.
			this._boundPostMessageHandler = this.postMessageHandler.bind(this);
			window.addEventListener('message', this._boundPostMessageHandler, false);
			// CODA-W can show the server's own editor in the frame instead, for one of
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
