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
		phoneView(): boolean;
		isSmallScreenDevice(): boolean;
		tabletView(): boolean;
		isTablet(): boolean;
		isCODesktop(): boolean;
		hasEngineClipboardProvider(): boolean;
		desktopView(): boolean;
		isDesktop(): boolean;
		isInteractivePreview(): boolean;
		getDeviceFormFactor(): string;
	};
}

window.mode = {
	isChromebook: function () {
		return window.detect(Platform.APP_CHROMEOS);
	},
	phoneView: function () {
		if (!window.detect(window.features.phoneView)) return false;

		return (
			window.L.Browser.cypressTest || screen.width < 768 || screen.height < 768
		);
		// TODO: what happens if the screen size changes at runtime? This could happen,
		// for example, by plugging an external monitor into a smaller device or by using
		// a different size option on a Chromebook window. Ideally we would switch nicely,
		// but I'm pretty sure we don't
	},
	get isSmallScreenDevice() {
		return this.phoneView;
	}, // TODO: Remove this alias - it was added to assist in a rename only
	get tabletView() {
		return () => {
			if (!window.detect(window.features.tabletView)) return false;

			return !this.phoneView();
		};
	},
	get isTablet() {
		return this.tabletView;
	}, // TODO: Remove this alias - it was added to assist in a rename only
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
	get desktopView() {
		return () => {
			return !this.phoneView() && !this.tabletView();
		};
	},
	get isDesktop() {
		return this.desktopView;
	}, // TODO: Remove this alias - it was added to assist in a rename only
	isInteractivePreview: function () {
		return window.coolPreview;
	},
	get getDeviceFormFactor() {
		return () => {
			if (this.phoneView()) return 'mobile';
			else if (this.isTablet()) return 'tablet';
			else return 'desktop';
		};
	},
} satisfies Window['mode'];
