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

interface Window {
	HelpFile?: string;
	coolLogging?: string;
}

class AppInitializerBase extends InitializerBase {
	constructor() {
		super();

		window.ThisIsAnApp = true;
		window.HelpFile = (
			document.getElementById('init-help-file') as HTMLInputElement
		).value;

		// Related to issue #5841: the mobile apps set the base text direction via the "dir" parameter
		document.dir = window.coolParams.get('dir');

		// stash this so we can use it for presenter console despite
		// AppInitializer redirection of general 'open' use
		window.origOpen = window.open;
		// eslint-disable-next-line
		window.open = function (url, _windowName, _windowFeatures) {
			window.postMobileMessage(
				'HYPERLINK ' + url,
			); /* don't call the 'normal' window.open on mobile at all */
			return null;
		};

		const element = document.getElementById('initial-variables')!;

		// An app is named only at build time (APP_NAME, see --with-app-name),
		// so the About dialog agrees with the native UI. This replaces the name
		// branding.js defines.
		window.brandProductName = element.dataset.mobileAppName;
		window.vendor = element.dataset.vendor!;
		window.copyrightYear = element.dataset.copyrightYear!;

		window.coolLogging = 'true';
		window.outOfFocusTimeoutSecs = 1000000;
		window.idleTimeoutSecs = 1000000;

		window.canvasSlideshowEnabled = true;
		window.remoteLinksEnabled = false;
		window.enableAccessibility = true;
		window.enableExperimentalFeatures =
			element.dataset.enableExperimentalFeatures === 'true';

		// A remote page starts read-only like an existing local document, unless the app's settings
		// for the page say otherwise (its address is the integrator's, which does not ask for that):
		if (
			window.codaRemotePage &&
			window.coolParams.get('startreadonly') === ''
		) {
			window.coolParams.set('startreadonly', 'true');
		}
	}
}
