/* -*- js-indent-level: 2 -*- */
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
	MSPointerEvent?: unknown; // IE
	opera?: unknown; // Opera browser
}

interface Navigator {
	pointerEnabled?: boolean; // Old browsers, removed from spec since as you can just check for PointerEvent
	userLanguage?: string; // IE
	browserLanguage?: string; // IE
	systemLanguage?: string; // IE
}

interface Screen {
	deviceXDPI?: number; // IE
	logicalXDPI?: number; // IE
}

class BrowserProperties {
	static initiateBrowserProperties(global: typeof window) {
		global.L = {};

		const ua = navigator.userAgent.toLowerCase();
		const uv = navigator.vendor.toLowerCase();
		const doc = document.documentElement;

		const cypressTest = ua.indexOf('cypress') !== -1;

		// Firefox has undefined navigator.clipboard.read and navigator.clipboard.write,
		// unsecure contexts (such as http + non-localhost) has the entire navigator.clipboard
		// undefined.
		const clipboardApiAvailable =
			navigator.clipboard !== undefined &&
			navigator.clipboard.write !== undefined &&
			navigator.clipboard.read !== undefined;

		const webkit = ua.indexOf('webkit') !== -1;
		const chrome = ua.indexOf('chrome') !== -1;
		const gecko =
			(ua.indexOf('gecko') !== -1 ||
				(cypressTest && 'MozUserFocus' in doc.style)) &&
			!webkit &&
			!global.opera;
		const safari =
			!chrome && (ua.indexOf('safari') !== -1 || uv.indexOf('apple') == 0);

		const win = navigator.platform.indexOf('Win') === 0;

		const mobile =
			typeof orientation !== 'undefined' || ua.indexOf('mobile') !== -1;
		const msPointer = !global.PointerEvent && global.MSPointerEvent;
		const pointer =
			(global.PointerEvent &&
				navigator.pointerEnabled &&
				navigator.maxTouchPoints) ||
			msPointer;

		const webkit3d =
			'WebKitCSSMatrix' in global && 'm11' in new global.WebKitCSSMatrix();
		const gecko3d = 'MozPerspective' in doc.style;

		var mac =
			navigator.appVersion.indexOf('Mac') != -1 ||
			navigator.userAgent.indexOf('Mac') != -1;
		var chromebook =
			global.ThisIsTheAndroidApp && global.COOLMessageHandler?.isChromeOS();

		var navigatorLang =
			navigator.languages && navigator.languages.length ?
				navigator.languages[0]
			:	navigator.language ||
				navigator.userLanguage ||
				navigator.browserLanguage ||
				navigator.systemLanguage;

		function getFirefoxVersion() {
			var version = '';

			var userAgent = navigator.userAgent.toLowerCase();
			if (userAgent.indexOf('firefox') !== -1) {
				var matches = userAgent.match(/firefox\/([0-9]+\.*[0-9]*)/);
				if (matches) {
					version = matches[1];
				}
			}
			return version;
		}

		window.L.Browser = {
			// @property edge: Boolean
			// `true` for the Edge web browser.
			edge: 'msLaunchUri' in navigator && !('documentMode' in document),

			// @property webkit: Boolean
			// `true` for webkit-based browsers like Chrome and Safari (including mobile versions).
			webkit: webkit,

			// @property gecko: Boolean
			// `true` for gecko-based browsers like Firefox.
			gecko: gecko,

			// @property geckoVersion: String
			// Firefox version: abc.d.
			geckoVersion: getFirefoxVersion(),

			// @property android: Boolean
			// `true` for any browser running on an Android platform.
			android: ua.indexOf('android') !== -1,

			// @property chrome: Boolean
			// `true` for the Chrome browser.
			chrome: chrome,

			// @property safari: Boolean
			// `true` for the Safari browser.
			safari: safari,

			// @property win: Boolean
			// `true` when the browser is running in a Windows platform
			win: win,

			// @property mac: Boolean
			// `true` when the browser is running in a Mac platform
			mac: mac,

			// @property any3d: Boolean
			// `true` for all browsers supporting CSS transforms.
			any3d: webkit3d || gecko3d,

			// @property mobile: Boolean
			// `true` for all browsers running in a mobile device.
			mobile: mobile,

			// @property mobileWebkit: Boolean
			// `true` for all webkit-based browsers in a mobile device.
			mobileWebkit: mobile && webkit,

			// @property cypressTest: Boolean
			// `true` when the browser run by cypress
			cypressTest: cypressTest,

			// @property clipboardApiAvailable: Boolean
			// `true` when permission-based clipboard api is available.
			clipboardApiAvailable: clipboardApiAvailable,

			// @property msPointer: Boolean
			// `true` for browsers implementing the Microsoft touch events model (notably IE10).
			msPointer: !!msPointer,

			// @property pointer: Boolean
			// `true` for all browsers supporting [pointer events](https://msdn.microsoft.com/en-us/library/dn433244%28v=vs.85%29.aspx).
			pointer: !!pointer,

			// @property retina: Boolean
			// `true` for browsers on a high-resolution "retina" screen.
			retina:
				(global.devicePixelRatio ||
					(global.screen.deviceXDPI ?? 0) /
						(global.screen.logicalXDPI ?? Infinity)) > 1,

			// @property lang: String
			// browser language locale
			lang: navigatorLang,
		};

		global.mode = {
			isChromebook: function () {
				return chromebook;
			},
			// This typically means a mobile phone. Has to match small screen size requirement.
			isSmallScreenDevice: function () {
				if (
					global.ThisIsTheWindowsApp ||
					global.ThisIsTheQtApp ||
					global.ThisIsTheMacOSApp
				)
					return false;

				if (global.mode.isChromebook()) return false;

				if (global.L.Browser.mobile && global.L.Browser.cypressTest) {
					return true;
				}

				return (
					global.L.Browser.mobile && (screen.width < 768 || screen.height < 768)
				);
			},
			// Mobile device with big screen size.
			isTablet: function () {
				if (
					global.ThisIsTheWindowsApp ||
					global.ThisIsTheQtApp ||
					global.ThisIsTheMacOSApp
				)
					return false;

				if (global.mode.isChromebook()) return false;

				return global.L.Browser.mobile && !global.mode.isSmallScreenDevice();
			},
			isCODesktop: function () {
				return !!(
					global.ThisIsTheMacOSApp ||
					global.ThisIsTheQtApp ||
					global.ThisIsTheWindowsApp
				);
			},
			// The apps whose engine drives the system clipboard through the
			// installed clipboard provider: copy advertises straight onto the
			// system clipboard and .uno:Paste reads it back in the engine, so
			// the browser moves no clipboard payload itself.
			hasEngineClipboardProvider: function () {
				return (
					global.ThisIsTheiOSApp ||
					global.ThisIsTheAndroidApp ||
					global.mode.isCODesktop()
				);
			},
			isDesktop: function () {
				if (
					global.ThisIsTheWindowsApp ||
					global.ThisIsTheQtApp ||
					global.ThisIsTheMacOSApp
				)
					return true;

				if (global.mode.isChromebook()) return true;

				return !global.L.Browser.mobile;
			},
			isInteractivePreview: function () {
				return global.coolPreview;
			},
			getDeviceFormFactor: function () {
				if (global.mode.isSmallScreenDevice()) return 'mobile';
				else if (global.mode.isTablet()) return 'tablet';
				else if (global.mode.isDesktop()) return 'desktop';
				else return null;
			},
		};
	}
}

interface Window {
	BrowserProperties: BrowserProperties;
}

window.BrowserProperties = BrowserProperties;
