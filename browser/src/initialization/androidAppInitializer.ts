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

class AndroidAppInitializer extends AppInitializerBase {
	constructor() {
		super();

		window.ThisIsTheAndroidApp = true;
		window.postMobileMessage = function (msg: string) {
			window.COOLMessageHandler!.postMobileMessage(msg);
		};
		window.postMobileCall = window.postMobileMessage;
		window.postMobileError = function (msg) {
			window.COOLMessageHandler!.postMobileError(msg);
		};
		window.postMobileDebug = function (msg) {
			window.COOLMessageHandler!.postMobileDebug(msg);
		};

		window.userInterfaceMode = window.coolParams.get('userinterfacemode');
	}
}
