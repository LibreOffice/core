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
	initializer: InitializerBase;
}

function getInitializerClass() {
	const appType = (
		document.getElementById('init-app-type') as HTMLInputElement | null
	)?.value;

	if (appType === 'browser') {
		return new BrowserInitializer();
	}

	const osType = (
		document.getElementById(
			'init-mobile-app-os-type',
		) as HTMLInputElement | null
	)?.value;

	switch (osType) {
		case 'IOS':
			return new IOSAppInitializer();
		case 'MACOS':
			return new MacOSAppInitializer();
		case 'WINDOWS':
			return new WindowsAppInitializer();
		case 'ANDROID':
			return new AndroidAppInitializer();
		case 'EMSCRIPTEN':
			return new EMSCRIPTENAppInitializer();
		case 'QT':
			return new QtAppInitializer();
		default:
			throw new Error(
				`browserproperties.ts: Unknown osType ${osType} with appType ${appType}`,
			);
	}
}

window.initializer = getInitializerClass();
