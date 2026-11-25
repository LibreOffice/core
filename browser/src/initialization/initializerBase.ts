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

interface Bridge {
	cool: (msg: string, callback?: (response?: string) => void) => void;
	error: (msg: string) => void;
	debug: (msg: string) => void;
	getRemoteInfo: (callback: (remoteInfo: string) => void) => void;
	writeRemoteDocFile: (
		name: string,
		base64: string,
		callback: (response?: string) => void,
	) => void;
	readLocalDocBytes: (callback: (bytes: string) => void) => void;
	getAllPrefs: (callback: (prefs: string) => void) => void;
	setPref: (key: string, value: string) => void;
	saveCompleted: () => void;
	getBundledFile: (path: string, callback: (response: string) => void) => void;
	applyAccountPresetList: (
		list: string,
		group: string,
		entriesJson: string,
		callback: (response: string) => void,
	) => void;
	storeAccountPresetPart: (
		list: string,
		group: string,
		uri: string,
		offset: number,
		base64: string,
		callback: (response: string) => void,
	) => void;
	finishAccountPresetFile: (
		list: string,
		group: string,
		uri: string,
		stamp: string,
		callback: (response: string) => void,
	) => void;
}

interface Window {
	welcomeUrl: string;
	feedbackUrl: string;
	buyProductUrl: string;

	host: string;
	serviceRoot: string;
	hexifyUrl: boolean;
	versionPath: string;
	accessToken: string;

	codaRemotePage?: {
		accessToken: string;
		accessTokenTtl: string;
		settings: Record<string, string>;
		messageUrl: string;
	};

	noAuthHeader: string | undefined;
	accessHeader: string | undefined;

	postMessageOriginExt: string;
	coolwsdVersion: string;

	autoShowFeedback: boolean;
	useIntegrationTheme: boolean;

	frameAncestors: string;
	relayOrigin: string;

	uiDefaults: { [property: string]: Window['uiDefaults'] | string };
	useStatusbarSaveIndicator: boolean;
	checkFileInfoOverride:
		| Record<string, unknown>
		| string /* I'm not sure string is actually intentional ... it's certainly what happens in browserInitializer.ts but maybe it's meant to JSON.parse() or something? */;

	wasmEnabled: boolean;
	indirectionUrl: string;

	brandProductName?: string;
	brandProductURL: string;

	bridge?: Bridge;
	bridgeReady: boolean;
}

class InitializerBase {
	uriPrefix: string;
	brandingUriPrefix: string;

	_boundPostMessageHandler?: (e: MessageEvent) => void;

	constructor() {
		this.uriPrefix = (
			document.getElementById('init-uri-prefix') as HTMLInputElement
		).value;
		this.brandingUriPrefix = this.uriPrefix;

		window.welcomeUrl =
			document.getElementById('init-welcome-url') ?
				(document.getElementById('init-welcome-url') as HTMLInputElement).value
			:	'';
		window.feedbackUrl =
			document.getElementById('init-feedback-url') ?
				(document.getElementById('init-feedback-url') as HTMLInputElement).value
			:	'';
		window.accessibilityStatementUrl =
			document.getElementById('init-accessibility-statement-url') ?
				(
					document.getElementById(
						'init-accessibility-statement-url',
					) as HTMLInputElement
				).value
			:	'';
		window.buyProductUrl =
			document.getElementById('init-buy-product-url') ?
				(document.getElementById('init-buy-product-url') as HTMLInputElement)
					.value
			:	'';
		let initCSSVars =
			document.getElementById('init-css-vars') ?
				(document.getElementById('init-css-vars') as HTMLInputElement).value
			:	'';

		if (initCSSVars) {
			initCSSVars = atob(initCSSVars);
			const sheet = new CSSStyleSheet();
			if (typeof sheet.replace === 'function') {
				sheet.replace(initCSSVars);
				document.adoptedStyleSheets.push(sheet);
			} // else jsdom
		}

		const element = (window.L.initial =
			document.getElementById('initial-variables')!);
		window.L.initial._stubMessage = function () {
			/* stub */
		};

		window.host = '';
		window.serviceRoot = '';
		window.hexifyUrl = false;
		window.versionPath = '';
		window.accessToken = element.dataset.accessToken!; // TODO: I'm pretty sure this non-null assertion does not hold on `window.features.app`
		window.accessTokenTTL = element.dataset.accessTokenTtl || '0';
		// CODA's page takes the token and its lifetime from the integrator's form.
		if (window.codaRemotePage) {
			window.accessToken = window.codaRemotePage.accessToken;
			window.accessTokenTTL = window.codaRemotePage.accessTokenTtl || '0';
		}
		window.noAuthHeader = element.dataset.noAuthHeader;
		window.accessHeader = element.dataset.accessHeader;
		window.postMessageOriginExt = '';
		window.coolwsdVersion = '';
		window.enableWelcomeMessage = false;
		window.autoShowWelcome = false;
		window.enableOnboardingTour = true;
		window.autoShowFeedback = true;
		window.allowUpdateNotification = false;
		window.useIntegrationTheme = false;
		window.enableMacrosExecution = false;
		window.hideLegacyScriptWarning = false;
		window.enableAccessibility = false;
		window.protocolDebug = false;
		window.enableDebug = false;
		window.frameAncestors = '';
		window.relayOrigin = '';
		window.socketProxy = false;
		window.uiDefaults = {};
		window.useStatusbarSaveIndicator = false;
		window.checkFileInfoOverride = {};
		window.translationEnabled = false;
		// Match COOL's ai.ethical_rating_message default (true).
		window.aiEthicalRatingMessage = true;
		// Match COOL's ai.first_use_notice default (true).
		window.aiFirstUseNotice = true;
		// Match COOL's ai.show_ai_sidebar default (false).
		window.showAISidebar = false;
		// Match COOL's ai.show_ai_notebookbar default (false).
		window.showAINotebookbar = false;
		// Match COOL's zotero.enable default (true). On the desktop the plugin
		// is still gated on a user-provided API key (and !phoneView)
		// so this only surfaces the feature where it makes sense.
		window.zoteroEnabled = true;
		// Match COOL's document_signing.enable default (true). Without this the
		// Sign UI (Backstage entry, notebookbar File-tab button) stays hidden.
		window.documentSigningEnabled = true;
		window.savedUIState = true;
		window.viewModeSwitching = true;
		window.extraExportFormats = [];
		window.wasmEnabled = false;
		window.indirectionUrl = '';
		window.canvasSlideshowEnabled = false;
		window.remoteLinksEnabled = false;
		window.wopiSettingBaseUrl = element.dataset.wopiSettingBaseUrl!; // TODO: I'm pretty sure this non-null assertion does not hold on `window.features.app | window.features.emscripten`
		window.enableExperimentalFeatures =
			element.dataset.enableExperimentalFeatures === 'true';

		window.coolPreview = element.dataset.coolPreview === 'true';

		window.tileSize = 256;

		window.ThisIsAnApp = false;
		Object.defineProperty(window, 'ThisIsAMobileApp', {
			get() {
				return window.ThisIsAnApp;
			},
			configurable: false,
		}); // TODO: remove this alias. It's there temporarily to allow small amounts of drift during a rename

		window.ThisIsTheiOSApp = false;
		window.ThisIsTheAndroidApp = false;
		window.ThisIsTheEmscriptenApp = false;
		window.ThisIsTheQtApp = false;

		window.bundlejsLoaded = false;
		window.fullyLoadedAndReady = false;
		window.addEventListener(
			'load',
			function () {
				window.fullyLoadedAndReady = true;

				const contentKeeper = document.getElementById('content-keeper')!;
				while (contentKeeper.children.length > 0)
					document.body.insertBefore(
						contentKeeper.children[contentKeeper.children.length - 1],
						document.body.firstChild,
					);

				document.getElementById('content-keeper')!.remove();
			},
			false,
		);
		const productName =
			document.getElementById('init-product-branding-name') ?
				(
					document.getElementById(
						'init-product-branding-name',
					) as HTMLInputElement
				).value
			:	'';
		if (typeof productName === 'string' && productName.length) {
			window.brandProductName = productName;
		}
		const productURL = (
			document.getElementById('init-product-branding-url') as HTMLInputElement
		).value;
		if (typeof productURL === 'string' && productURL.length) {
			// TODO: is this ever not a string?
			window.brandProductURL = productURL;
		}
		const logoURL =
			document.getElementById('init-logo-url') ?
				(document.getElementById('init-logo-url') as HTMLInputElement).value
			:	'';
		if (typeof logoURL === 'string' && logoURL.length) {
			window.logoURL = logoURL;
		}

		this.initiateCoolParams();
	}

	initiateCoolParams() {
		const gls = window.location.search;

		const coolParams = {
			p: new URLSearchParams(gls.slice(gls.lastIndexOf('?') + 1)),

			/* We need to return an empty string instead of `null` */
			get get() {
				return (name: string): string => {
					const value = this.p.get(name);
					if (name === 'lang' && value === null) {
						return (
							(window.navigator.languages && window.navigator.languages[0]) ||
							window.navigator.language ||
							''
						);
					}
					return value === null ? '' : value;
				};
			},
			get set(): URLSearchParams['set'] {
				return (name, value) => {
					return this.p.set(name, value);
				};
			},
		};

		window.coolParams = coolParams;

		// The remote document's editor frame has the integrator's address, without CODA's settings.
		if (window.codaRemotePage) {
			for (const [name, value] of Object.entries(
				window.codaRemotePage.settings || {},
			))
				coolParams.set(name, value);
		}

		// Returns true if the simulateError param matches the check
		window.simulateError = function (name) {
			return coolParams.get('simulateError') === name;
		};

		// Starter Screen: Show BackstageView without document when app launches
		window.starterScreen = coolParams.get('starterMode') === 'true';
	}

	loadCSSFiles() {
		// Dynamically load the appropriate *-mobile.css, *-tablet.css or *-desktop.css
		const link = document.createElement('link');
		link.setAttribute('rel', 'stylesheet');
		link.setAttribute('type', 'text/css');

		const brandingLink = document.createElement('link');
		brandingLink.setAttribute('rel', 'stylesheet');
		brandingLink.setAttribute('type', 'text/css');

		const theme_name = (
			document.getElementById('init-branding-name') as HTMLInputElement
		).value;
		let theme_prefix = '';

		if (window.useIntegrationTheme && theme_name !== '')
			theme_prefix = theme_name + '/';

		if (window.mode.phoneView()) {
			link.setAttribute('href', this.uriPrefix + 'device-mobile.css');
			brandingLink.setAttribute(
				'href',
				this.brandingUriPrefix + theme_prefix + 'branding-mobile.css',
			);
		} else if (window.mode.tabletView()) {
			link.setAttribute('href', this.uriPrefix + 'device-tablet.css');
			brandingLink.setAttribute(
				'href',
				this.brandingUriPrefix + theme_prefix + 'branding-tablet.css',
			);
		} else {
			link.setAttribute('href', this.uriPrefix + 'device-desktop.css');
			brandingLink.setAttribute(
				'href',
				this.brandingUriPrefix + theme_prefix + 'branding-desktop.css',
			);
		}

		if (window.codaRemotePage) {
			const paths = [
				link.getAttribute('href')!,
				brandingLink.getAttribute('href')!,
			];
			this.adoptBundledStyleSheets(paths);
			return;
		}

		const otherStylesheets = document.querySelectorAll(
			'link[rel="stylesheet"]',
		);
		const lastOtherStylesheet = otherStylesheets[otherStylesheets.length - 1];

		lastOtherStylesheet
			.insertAdjacentElement('afterend', link)! // TODO: this assertion holds iff we successfully inserted the element
			.insertAdjacentElement('afterend', brandingLink);
	}

	// The sheets go after the other style sheets, in order, as the <link> elements do.
	adoptBundledStyleSheets(paths: string[]) {
		const requests = paths.map(
			(path) =>
				new Promise<string>((resolve) => {
					window.bridge!.getBundledFile(path, resolve);
				}),
		);

		Promise.all(requests).then((cssTexts) => {
			const sheets = cssTexts
				.filter((css) => css)
				.map((css) => {
					const sheet = new CSSStyleSheet();
					sheet.replaceSync(css);
					return sheet;
				});

			document.adoptedStyleSheets = [...document.adoptedStyleSheets, ...sheets];
		});
	}

	initializeViewMode() {
		const darkTheme = window.coolParams.get('darkTheme');
		if (window.mode.isCODesktop()) {
			// The desktop app passes the saved (or system) dark-mode choice here.
			// prefs isn't constructed yet at this point in init, so write
			// localStorage directly - prefs reads it from there once it is set up.
			if (darkTheme === 'true' || darkTheme === 'false') {
				try {
					window.localStorage.setItem('darkTheme', darkTheme);
				} catch (e) {
					/* localStorage may be unavailable */
				}
			}
		} else if (darkTheme === 'true' || darkTheme === 'false') {
			// The parameter sets the darkTheme default alone. The other defaults from the
			// integrator and from coolwsd.xml stay as they are.
			window.uiDefaults['darkTheme'] = darkTheme;
		}
	}

	afterInitialization() {
		this.initializeViewMode();
		this.loadCSSFiles();
	}

	postMessageHandler(e: MessageEvent) {
		if (!(e && e.data)) return;

		try {
			var msg = JSON.parse(e.data);
		} catch (err) {
			return;
		}

		if (msg.MessageId === 'Host_PostmessageReady') {
			window.WOPIPostmessageReady = true;
			window.removeEventListener(
				'message',
				this._boundPostMessageHandler!,
				false,
			);
			console.log('Received Host_PostmessageReady.');
		}
	}

	// send(kind, msg) sends one message to native code and returns a promise of its reply.
	// appMethods are the further methods of the bridge that only some apps' native code has.
	setUpRemoteBridge(
		send: (request: string, args: string) => Promise<string>,
		appMethods: Partial<Bridge>,
	) {
		// main.js and the prefs call the Bridge's methods by name, on the object the web channel
		// gives CODA's own window. Here each method sends its arguments as a JSON array, in a
		// message of the method's kind, and calls back with native code's reply.
		const call = (
			method: string,
			args: any[],
			callback?: (response: string) => void,
		) => {
			const sent = send(method, JSON.stringify(args));
			if (callback) sent.then(callback, () => callback(''));
		};

		// The frame has the remote document's values itself, so this needs no native code.
		const remoteInfo = JSON.stringify({
			wopiSrc: new URLSearchParams(location.search).get('WOPISrc'),
			accessToken: window.codaRemotePage!.accessToken,
			coolServer: location.origin,
			coolPath: location.pathname,
		});

		window.bridge = {
			cool: (msg, callback) => send('cool', msg).then(callback),
			error: (msg) => {
				send('error', msg);
			},
			debug: (msg) => {
				send('debug', msg);
			},
			getRemoteInfo: (callback) => callback(remoteInfo),
			writeRemoteDocFile: (name, base64, callback) =>
				call('writeRemoteDocFile', [name, base64], callback),
			readLocalDocBytes: (callback) => call('readLocalDocBytes', [], callback),
			getAllPrefs: (callback) => call('getAllPrefs', [], callback),
			setPref: (key, value) => call('setPref', [key, value]),
			saveCompleted: () => call('saveCompleted', []),
			getBundledFile: (path, callback) =>
				call('getBundledFile', [path], callback),
			applyAccountPresetList: (list, group, entriesJson, callback) =>
				call('applyAccountPresetList', [list, group, entriesJson], callback),
			storeAccountPresetPart: (list, group, uri, offset, base64, callback) =>
				call(
					'storeAccountPresetPart',
					[list, group, uri, offset, base64],
					callback,
				),
			finishAccountPresetFile: (list, group, uri, stamp, callback) =>
				call('finishAccountPresetFile', [list, group, uri, stamp], callback),
		} satisfies Bridge;
		Object.assign(window.bridge, appMethods);

		window.bridge.getAllPrefs((prefsJson) => {
			try {
				for (const [key, value] of Object.entries(
					JSON.parse(prefsJson || '{}'),
				))
					window.prefs._localStorageCache[key] = String(value);
			} catch (error) {
				console.warn('getAllPrefs parse failed: ' + error);
			}
			console.log('getAllPrefs parse ended, _bridgeReady');
		});

		window.bridgeReady = true;
		window.dispatchEvent(new Event('bridgeready'));
	}
}
