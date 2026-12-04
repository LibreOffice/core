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
	postMobileError: (message: string) => void;
}

class IOSAppInitializer extends AppInitializerBase {
	constructor() {
		super();

		window.ThisIsTheiOSApp = true;
		window.postMobileMessage = function (msg: string) {
			window.webkit.messageHandlers.lok.postMessage(msg);
		};
		window.postMobileCall = window.postMobileMessage;
		window.postMobileError = function (msg: string) {
			window.webkit.messageHandlers.error.postMessage(msg);
		};
		window.postMobileDebug = function (msg: string) {
			window.webkit.messageHandlers.debug.postMessage(msg);
		};

		window.userInterfaceMode = window.coolParams.get('userinterfacemode');

		this.brandingUriPrefix = 'Branding/' + this.brandingUriPrefix;
	}
}
