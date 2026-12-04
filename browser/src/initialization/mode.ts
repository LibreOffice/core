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
	mode: {
		isChromebook(): boolean;
		isSmallScreenDevice(): boolean;
		isTablet(): boolean;
		isCODesktop(): boolean;
		hasEngineClipboardProvider(): boolean;
		isDesktop(): boolean;
		isInteractivePreview(): boolean;
		getDeviceFormFactor(): string;
	};
}

window.mode = {
	isChromebook: function () {
		return window.detect(Platform.APP_CHROMEOS);
	},
	// This typically means a mobile phone. Has to match small screen size requirement.
	get isSmallScreenDevice() {
		return () => {
			if (
				window.detect(
					Platform.APP_WINDOWS | Platform.APP_LINUX | Platform.APP_MAC,
				)
			)
				return false;

			if (this.isChromebook()) return false;

			if (window.L.Browser.mobile && window.L.Browser.cypressTest) {
				return true;
			}

			return (
				window.L.Browser.mobile && (screen.width < 768 || screen.height < 768)
			);
		};
	},
	// Mobile device with big screen size.
	get isTablet() {
		return () => {
			if (
				window.detect(
					Platform.APP_WINDOWS | Platform.APP_LINUX | Platform.APP_MAC,
				)
			)
				return false;

			if (this.isChromebook()) return false;

			return window.L.Browser.mobile && !this.isSmallScreenDevice();
		};
	},
	isCODesktop: function () {
		return window.detect(
			Platform.APP_MAC | Platform.APP_LINUX | Platform.APP_WINDOWS,
		);
	},
	// The apps whose engine drives the system clipboard through the
	// installed clipboard provider: copy advertises straight onto the
	// system clipboard and .uno:Paste reads it back in the engine, so
	// the browser moves no clipboard payload itself.
	get hasEngineClipboardProvider() {
		return () => {
			return (
				window.detect(
					Platform.APP_IOS | Platform.APP_ANDROID | Platform.APP_CHROMEOS,
				) || this.isCODesktop()
			);
		};
	},
	isDesktop: function () {
		if (
			window.detect(
				Platform.APP_WINDOWS | Platform.APP_LINUX | Platform.APP_MAC,
			)
		)
			return true;

		if (this.isChromebook()) return true;

		return !window.L.Browser.mobile;
	},
	isInteractivePreview: function () {
		return window.coolPreview;
	},
	get getDeviceFormFactor() {
		return () => {
			if (this.isSmallScreenDevice()) return 'mobile';
			else if (this.isTablet()) return 'tablet';
			else if (this.isDesktop()) return 'desktop';
			else return null;
		};
	},
};
