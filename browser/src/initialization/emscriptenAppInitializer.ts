/*
 * Copyright the Collabora Online contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

type c_str = unknown;

declare class Module {
	static _handle_cool_message: (message: c_str) => void;
	static stringToNewUTF8: (str: string) => c_str;
}

class EMSCRIPTENAppInitializer extends AppInitializerBase {
	constructor() {
		super();

		window.ThisIsTheEmscriptenApp = true;
		window.postMobileMessage = function (msg: string) {
			Module._handle_cool_message(Module.stringToNewUTF8(msg));
		};
		window.postMobileCall = window.postMobileMessage;
		window.postMobileError = function (msg) {
			console.log('COOL Error: ' + msg);
		};
		window.postMobileDebug = function (msg) {
			console.log('COOL Debug: ' + msg);
		};

		window.userInterfaceMode = 'notebookbar';

		// Default to viewing-only mode unless the integrator says otherwise:
		if (window.coolParams.get('startreadonly') === '') {
			window.coolParams.set('startreadonly', 'true');
		}
	}
}
