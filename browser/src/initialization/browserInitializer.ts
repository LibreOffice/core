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
	minSavedMessageTimeoutSecs?: number;
}

class BrowserInitializer extends InitializerBase {
	constructor() {
		super();

		window.WOPIPostmessageReady = false;

		// Start listening for Host_PostmessageReady message and save the result for future
		this._boundPostMessageHandler = this.postMessageHandler.bind(this);
		window.addEventListener('message', this._boundPostMessageHandler, false);

		const element = document.getElementById('initial-variables')!;

		window.host = element.dataset.host!;
		window.serviceRoot = element.dataset.serviceRoot!;
		window.hexifyUrl =
			element.dataset.hexifyUrl!.toLowerCase().trim() === 'true';
		window.versionPath = element.dataset.versionPath!;

		window.postMessageOriginExt = element.dataset.postMessageOriginExt!;
		window.coolLogging = element.dataset.coolLogging;
		window.coolwsdVersion = element.dataset.coolwsdVersion!;
		window.enableWelcomeMessage =
			element.dataset.enableWelcomeMessage!.toLowerCase().trim() === 'true';
		window.autoShowWelcome =
			element.dataset.autoShowWelcome!.toLowerCase().trim() === 'true';
		window.enableOnboardingTour =
			element.dataset.enableOnboardingTour!.toLowerCase().trim() === 'true';
		window.autoShowFeedback =
			element.dataset.autoShowFeedback!.toLowerCase().trim() === 'true';
		window.allowUpdateNotification =
			element.dataset.allowUpdateNotification!.toLowerCase().trim() === 'true';
		window.userInterfaceMode = element.dataset.userInterfaceMode!;
		window.useIntegrationTheme =
			element.dataset.useIntegrationTheme!.toLowerCase().trim() === 'true';
		window.useStatusbarSaveIndicator =
			element.dataset.statusbarSaveIndicator!.toLowerCase().trim() === 'true';
		window.enableMacrosExecution =
			element.dataset.enableMacrosExecution!.toLowerCase().trim() === 'true';
		window.hideLegacyScriptWarning =
			element.dataset.hideLegacyScriptWarning!.toLowerCase().trim() === 'true';
		window.enableAccessibility =
			element.dataset.enableAccessibility!.toLowerCase().trim() === 'true';
		window.outOfFocusTimeoutSecs = parseInt(
			element.dataset.outOfFocusTimeoutSecs!,
		);
		window.idleTimeoutSecs = parseInt(element.dataset.idleTimeoutSecs!);
		window.minSavedMessageTimeoutSecs = parseInt(
			element.dataset.minSavedMessageTimeoutSecs!,
		);
		window.protocolDebug =
			element.dataset.protocolDebug!.toLowerCase().trim() === 'true';
		window.enableDebug =
			element.dataset.enableDebug!.toLowerCase().trim() === 'true';
		window.frameAncestors = decodeURIComponent(element.dataset.frameAncestors!);
		// The origin of the page that relays messages between this page and the
		// WOPI host. Empty when the WOPI host embeds this page directly.
		window.relayOrigin = element.dataset.relayOrigin || '';
		window.socketProxy =
			element.dataset.socketProxy!.toLowerCase().trim() === 'true';
		window.uiDefaults = JSON.parse(atob(element.dataset.uiDefaults!));
		// The server administrator can choose the opening zoom for every text
		// document. Both attributes are empty when coolwsd.xml chooses neither,
		// which leaves the choice with each user.
		if (element.dataset.smartZoom)
			window.uiDefaults['smartZoom'] = element.dataset.smartZoom;
		if (element.dataset.defaultZoom)
			window.uiDefaults['defaultZoom'] = element.dataset.defaultZoom;
		window.checkFileInfoOverride = element.dataset.checkFileInfoOverride!;
		window.translationEnabled =
			element.dataset.translationEnabled!.toLowerCase().trim() === 'true';
		window.aiEthicalRatingMessage =
			element.dataset.aiEthicalRatingMessage!.toLowerCase().trim() === 'true';
		// An empty value leaves the notice on.
		window.aiFirstUseNotice =
			element.dataset.aiFirstUseNotice!.toLowerCase().trim() !== 'false';
		window.showAISidebar =
			element.dataset.showAiSidebar!.toLowerCase().trim() === 'true';
		window.showAINotebookbar =
			element.dataset.showAiNotebookbar!.toLowerCase().trim() === 'true';
		window.zoteroEnabled =
			element.dataset.zoteroEnabled!.toLowerCase().trim() === 'true';
		window.documentSigningEnabled =
			element.dataset.documentSigningEnabled!.toLowerCase().trim() === 'true';
		window.savedUIState =
			element.dataset.savedUiState!.toLowerCase().trim() === 'true';
		window.viewModeSwitching =
			element.dataset.viewModeSwitching!.toLowerCase().trim() === 'true';
		window.extraExportFormats = Array.from(
			element.dataset.extraExportFormats!.split(' '),
		);
		window.wasmEnabled =
			element.dataset.wasmEnabled!.toLowerCase().trim() === 'true';
		window.indirectionUrl = element.dataset.indirectionUrl!;
		window.canvasSlideshowEnabled =
			element.dataset.canvasSlideshowEnabled!.toLowerCase().trim() === 'true';
		window.remoteLinksEnabled =
			element.dataset.remoteLinksEnabled!.toLowerCase().trim() === 'true';
		window.wopiSettingBaseUrl = element.dataset.wopiSettingBaseUrl!;
		// The value is percent-encoded server-side (see FileServer.cpp) before
		// being embedded in the data attribute, so decode it back for display.
		try {
			window.wopiHostId = decodeURIComponent(element.dataset.wopiHostId!);
		} catch (e) {
			window.wopiHostId = element.dataset.wopiHostId!;
		}
		window.vendor = element.dataset.vendor!;
		window.copyrightYear = element.dataset.copyrightYear!;
	}
}
