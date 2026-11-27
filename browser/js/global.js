/* -*- js-indent-level: 8; fill-column: 100 -*- */

/* global Module ArrayBuffer Uint8Array _ */

/*
	For extending window.app object, please see "docstate.ts" file.
	Below definition is only for the properties that this (global.js) file needs at initialization.
*/
window.app = {
	socket: null,
	console: {}
};

// Snap any html or body scroll back to 0 immediately, because Chromium can silently scroll them to
// bring the caret in the hidden #clipboard-area contenteditable into view (an invisible scroll,
// since body has overflow:hidden, that still shifts the visible UI up by the chrome-height delta
// when focus arrives during a chrome rebuild like the readonly-to-edit transition), and
// {preventScroll: true} on .focus() is not enough because Chromium's selection-into-view path runs
// independently of focus(). WebKit scrolls the page the same way to reveal a focused element or
// frame, in both directions, so both axes are pinned:
window.addEventListener('scroll', function() {
	if (document.documentElement.scrollTop !== 0)
		document.documentElement.scrollTop = 0;
	if (document.body && document.body.scrollTop !== 0)
		document.body.scrollTop = 0;
	if (document.documentElement.scrollLeft !== 0)
		document.documentElement.scrollLeft = 0;
	if (document.body && document.body.scrollLeft !== 0)
		document.body.scrollLeft = 0;
}, true);

// For typings (including the global object), please see browser/src/global.d.ts

// This function may look unused, but it's needed in Android to send data through the fake websocket. Please
// don't remove it without first grepping for 'Base64ToArrayBuffer' in the C++ code
// eslint-disable-next-line
var Base64ToArrayBuffer = function(base64Str) {
	var binStr = atob(base64Str);
	var ab = new ArrayBuffer(binStr.length);
	var bv = new Uint8Array(ab);
	for (var i = 0, l = binStr.length; i < l; i++) {
		bv[i] = binStr.charCodeAt(i);
	}
	return ab;
};

const base64ToBytes = Uint8Array.fromBase64
	? (base64Str) => Uint8Array.fromBase64(base64Str)
	: (base64Str) => Uint8Array.from(atob(base64Str), c => c.codePointAt(0));

// Written and named as a sort of analog to plain atob ... except this one supports non-ascii
// Nothing is perfect so this also mangles binary - don't decode tiles with it
// This function may look unused, but it's needed in mobile to send data through the fake websocket. Please
// don't remove it without first grepping for 'Base64ToArrayBuffer' in the C++ code
// eslint-disable-next-line
var b64d = function(base64Str) {
	return new TextDecoder().decode(base64ToBytes(base64Str));
}

// Put these into a class to separate them better.
class BrowserProperties {
	static initiateBrowserProperties(global) {
		global.L = {};

		let ua = navigator.userAgent.toLowerCase();
		let uv = navigator.vendor.toLowerCase();
		let doc = document.documentElement;

		let cypressTest = ua.indexOf('cypress') !== -1;

		// Firefox has undefined navigator.clipboard.read and navigator.clipboard.write,
		// unsecure contexts (such as http + non-localhost) has the entire navigator.clipboard
		// undefined.
		let clipboardApiAvailable = navigator.clipboard !== undefined && navigator.clipboard.write !== undefined && navigator.clipboard.read !== undefined;

		let webkit    = ua.indexOf('webkit') !== -1;
		let chrome    = ua.indexOf('chrome') !== -1;
		let gecko     = (ua.indexOf('gecko') !== -1 || (cypressTest && 'MozUserFocus' in doc.style)) && !webkit && !global.opera;
		let safari    = !chrome && (ua.indexOf('safari') !== -1 || uv.indexOf('apple') == 0);

		let win = navigator.platform.indexOf('Win') === 0;

		let mobile = typeof orientation !== 'undefined' || ua.indexOf('mobile') !== -1;
		let msPointer = !global.PointerEvent && global.MSPointerEvent;
		let pointer = (global.PointerEvent && navigator.pointerEnabled && navigator.maxTouchPoints) || msPointer;

		let webkit3d = ('WebKitCSSMatrix' in global) && ('m11' in new global.WebKitCSSMatrix());
		let gecko3d = 'MozPerspective' in doc.style;

		var mac = navigator.appVersion.indexOf('Mac') != -1 || navigator.userAgent.indexOf('Mac') != -1;
		var chromebook = global.ThisIsTheAndroidApp && global.COOLMessageHandler.isChromeOS();

		var navigatorLang = navigator.languages && navigator.languages.length ? navigator.languages[0] :
		(navigator.language || navigator.userLanguage || navigator.browserLanguage || navigator.systemLanguage);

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
			any3d: !global.L_DISABLE_3D && (webkit3d || gecko3d),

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
			retina: (global.devicePixelRatio || (global.screen.deviceXDPI / global.screen.logicalXDPI)) > 1,

			// @property lang: String
			// browser language locale
			lang: navigatorLang
		};

		global.mode = {
			isChromebook: function() {
				return chromebook;
			},
			// This typically means a mobile phone. Has to match small screen size requirement.
			isSmallScreenDevice: function() {
				if (global.ThisIsTheWindowsApp || global.ThisIsTheQtApp || global.ThisIsTheMacOSApp)
					return false;

				if (global.mode.isChromebook())
					return false;

				if (global.L.Browser.mobile && global.L.Browser.cypressTest) {
					return true;
				}

				return global.L.Browser.mobile && (screen.width < 768 || screen.height < 768);
			},
			// Mobile device with big screen size.
			isTablet: function() {
				if (global.ThisIsTheWindowsApp || global.ThisIsTheQtApp || global.ThisIsTheMacOSApp)
					return false;

				if (global.mode.isChromebook())
					return false;

				return global.L.Browser.mobile && !global.mode.isSmallScreenDevice();
			},
			isCODesktop: function() {
				return !!(global.ThisIsTheMacOSApp || global.ThisIsTheQtApp || global.ThisIsTheWindowsApp);
			},
			// The apps whose engine drives the system clipboard through the
			// installed clipboard provider: copy advertises straight onto the
			// system clipboard and .uno:Paste reads it back in the engine, so
			// the browser moves no clipboard payload itself.
			hasEngineClipboardProvider: function() {
				return global.ThisIsTheiOSApp || global.ThisIsTheAndroidApp || global.mode.isCODesktop();
			},
			isDesktop: function() {
				if (global.ThisIsTheWindowsApp || global.ThisIsTheQtApp	|| global.ThisIsTheMacOSApp)
					return true;

				if (global.mode.isChromebook())
					return true;

				return !global.L.Browser.mobile;
			},
			isInteractivePreview: function() {
				return global.coolPreview;
			},
			getDeviceFormFactor: function() {
				if (global.mode.isSmallScreenDevice())
					return 'mobile';
				else if (global.mode.isTablet())
					return 'tablet';
				else if (global.mode.isDesktop())
					return 'desktop';
				else
					return null;
			}
		};
	}
}

class InitializerBase {
	constructor() {
		BrowserProperties.initiateBrowserProperties(window);

		this.uriPrefix = document.getElementById('init-uri-prefix').value;
		this.brandingUriPrefix = this.uriPrefix;

		window.welcomeUrl = document.getElementById("init-welcome-url") ? document.getElementById("init-welcome-url").value: "";
		window.feedbackUrl = document.getElementById("init-feedback-url") ? document.getElementById("init-feedback-url").value: "";
		window.accessibilityStatementUrl = document.getElementById("init-accessibility-statement-url") ? document.getElementById("init-accessibility-statement-url").value: "";
		window.buyProductUrl = document.getElementById("init-buy-product-url") ? document.getElementById("init-buy-product-url").value: "";
		let initCSSVars = document.getElementById("init-css-vars") ? document.getElementById("init-css-vars").value: "";

		if (initCSSVars) {
			initCSSVars = atob(initCSSVars);
			const sheet = new CSSStyleSheet();
			if (typeof sheet.replace === 'function')
			{
				sheet.replace(initCSSVars);
				document.adoptedStyleSheets.push(sheet);
			} // else jsdom
		}

		const element = window.L.initial = document.getElementById("initial-variables");
		window.L.initial._stubMessage = function () {};

		window.host = "";
		window.serviceRoot = "";
		window.hexifyUrl = false;
		window.versionPath = "";
		window.accessToken = element.dataset.accessToken;
		window.accessTokenTTL = element.dataset.accessTokenTtl || '0';
		// CODA's page takes the token and its lifetime from the integrator's form.
		if (window.codaRemotePage) {
			window.accessToken = window.codaRemotePage.accessToken;
			window.accessTokenTTL = window.codaRemotePage.accessTokenTtl || '0';
		}
		window.noAuthHeader = element.dataset.noAuthHeader;
		window.accessHeader = element.dataset.accessHeader;
		window.postMessageOriginExt = "";
		window.coolwsdVersion = "";
		window.enableWelcomeMessage = false;
		window.autoShowWelcome = false;
		window.autoShowFeedback = true;
		window.allowUpdateNotification = false;
		window.useIntegrationTheme = false;
		window.enableMacrosExecution = false;
		window.hideLegacyScriptWarning = false;
		window.enableAccessibility = false;
		window.protocolDebug = false;
		window.enableDebug = false;
		window.frameAncestors = "";
		window.relayOrigin = "";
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
		// is still gated on a user-provided API key (and !isSmallScreenDevice)
		// so this only surfaces the feature where it makes sense.
		window.zoteroEnabled = true;
		// Match COOL's document_signing.enable default (true). Without this the
		// Sign UI (Backstage entry, notebookbar File-tab button) stays hidden.
		window.documentSigningEnabled = true;
		window.savedUIState = true;
		window.extraExportFormats = [];
		window.wasmEnabled = false;
		window.indirectionUrl = "";
		window.canvasSlideshowEnabled = false;
		window.remoteLinksEnabled = false;
		window.wopiSettingBaseUrl = element.dataset.wopiSettingBaseUrl;
		window.enableExperimentalFeatures = element.dataset.enableExperimentalFeatures === 'true';

		window.coolPreview = element.dataset.coolPreview === 'true';

		window.tileSize = 256;

		window.ThisIsAnApp = false;
		Object.defineProperty(window, "ThisIsAMobileApp", {
			get() {
				return window.ThisIsAnApp;
			},
			configurable: false
		}); // TODO: remove this alias. It's there temporarily to allow small amounts of drift during a rename

		window.ThisIsTheiOSApp = false;
		window.ThisIsTheAndroidApp = false;
		window.ThisIsTheEmscriptenApp = false;
		window.ThisIsTheQtApp = false;

		window.bundlejsLoaded = false;
		window.fullyLoadedAndReady = false;
		window.addEventListener('load', function() {
			window.fullyLoadedAndReady = true;

			const contentKeeper = document.getElementById('content-keeper');
			while (contentKeeper.children.length > 0)
				document.body.insertBefore(contentKeeper.children[contentKeeper.children.length - 1], document.body.firstChild);

			document.getElementById('content-keeper').remove();
		}, false);
		let productName = document.getElementById("init-product-branding-name") ? document.getElementById("init-product-branding-name").value : "";
		if (typeof productName === 'string' && productName.length) {
			window.brandProductName = productName;
		}
		let productURL = document.getElementById("init-product-branding-url").value;
		if (typeof productURL === 'string' && productURL.length) {
			window.brandProductURL = productURL;
		}
		let logoURL = document.getElementById("init-logo-url") ? document.getElementById("init-logo-url").value : "";
		if (typeof logoURL === 'string' && logoURL.length) {
			window.logoURL= logoURL;
		}

		this.initiateCoolParams();
	}

	initiateCoolParams() {
		const gls = window.location.search;

		const coolParams = { p: new URLSearchParams(gls.slice(gls.lastIndexOf('?') + 1)) };

		/* We need to return an empty string instead of `null` */
		coolParams.get = function(name) {
			const value = this.p.get(name);
			if (name === 'lang' && value === null) {
				return (navigator.languages && navigator.languages[0]) || navigator.language || '';
			}
			return value === null ? '' : value;
		}.bind(coolParams);

		coolParams.set = function(name, value) {
			this.p.set(name, value);
		}.bind(coolParams);

		window.coolParams = coolParams;

		// The remote document's editor frame has the integrator's address, without CODA's settings.
		if (window.codaRemotePage) {
			for (const [name, value] of Object.entries(window.codaRemotePage.settings || {}))
				coolParams.set(name, value);
		}

		// Returns true if the simulateError param matches the check
		window.simulateError = function(name) {
			return coolParams.get('simulateError') === name;
		};

		// Starter Screen: Show BackstageView without document when app launches
		window.starterScreen = coolParams.get('starterMode') === 'true';
	}

	loadCSSFiles() {
		// Dynamically load the appropriate *-mobile.css, *-tablet.css or *-desktop.css
		const link = document.createElement('link');
		link.setAttribute("rel", "stylesheet");
		link.setAttribute("type", "text/css");

		const brandingLink = document.createElement('link');
		brandingLink.setAttribute("rel", "stylesheet");
		brandingLink.setAttribute("type", "text/css");

		const theme_name = document.getElementById('init-branding-name').value;
		let theme_prefix = '';

		if(window.useIntegrationTheme && theme_name !== '')
			theme_prefix = theme_name + '/';

		if (window.mode.isSmallScreenDevice()) {
			link.setAttribute("href", this.uriPrefix + 'device-mobile.css');
			brandingLink.setAttribute("href", this.brandingUriPrefix + theme_prefix + 'branding-mobile.css');
		} else if (window.mode.isTablet()) {
			link.setAttribute("href", this.uriPrefix + 'device-tablet.css');
			brandingLink.setAttribute("href", this.brandingUriPrefix + theme_prefix + 'branding-tablet.css');
		} else {
			link.setAttribute("href", this.uriPrefix + 'device-desktop.css');
			brandingLink.setAttribute("href", this.brandingUriPrefix + theme_prefix + 'branding-desktop.css');
		}

		if (window.codaRemotePage) {
			const paths = [link.getAttribute('href'), brandingLink.getAttribute('href')];
			this.adoptBundledStyleSheets(paths);
			return;
		}

		const otherStylesheets = document.querySelectorAll('link[rel="stylesheet"]');
		const lastOtherStylesheet = otherStylesheets[otherStylesheets.length - 1];

		lastOtherStylesheet
			.insertAdjacentElement('afterend', link)
			.insertAdjacentElement('afterend', brandingLink);
	}

	// The sheets go after the other style sheets, in order, as the <link> elements do.
	adoptBundledStyleSheets(paths) {
		const requests = paths.map((path) => new Promise((resolve) => {
			window.bridge.getBundledFile(path, resolve);
		}));

		Promise.all(requests).then((cssTexts) => {
			const sheets = cssTexts.filter((css) => css).map((css) => {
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
				try { window.localStorage.setItem('darkTheme', darkTheme); }
				catch (e) { /* localStorage may be unavailable */ }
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

	postMessageHandler(e) {
		if (!(e && e.data))
			return;

		try {
			var msg = JSON.parse(e.data);
		} catch (err) {
			return;
		}

		if (msg.MessageId === 'Host_PostmessageReady') {
			window.WOPIPostmessageReady = true;
			window.removeEventListener('message', this._boundPostMessageHandler, false);
			console.log('Received Host_PostmessageReady.');
		}
	}

	// send(kind, msg) sends one message to native code and returns a promise of its reply.
	// appMethods are the further methods of the bridge that only some apps' native code has.
	setUpRemoteBridge(send, appMethods) {
		// main.js and the prefs call the Bridge's methods by name, on the object the web channel
		// gives CODA's own window. Here each method sends its arguments as a JSON array, in a
		// message of the method's kind, and calls back with native code's reply.
		const call = (method, args, callback) => {
			const sent = send(method, JSON.stringify(args));
			if (callback)
				sent.then(callback, () => callback(''));
		};

		// The frame has the remote document's values itself, so this needs no native code.
		const remoteInfo = JSON.stringify({
			wopiSrc: new URLSearchParams(location.search).get('WOPISrc'),
			accessToken: window.codaRemotePage.accessToken,
			coolServer: location.origin,
			coolPath: location.pathname,
		});

		window.bridge = {
			cool: (msg, callback) => send('cool', msg).then(callback),
			error: (msg) => { send('error', msg); },
			debug: (msg) => { send('debug', msg); },
			getRemoteInfo: (callback) => callback(remoteInfo),
			writeRemoteDocFile: (name, base64, callback) =>
				call('writeRemoteDocFile', [name, base64], callback),
			readLocalDocBytes: (callback) => call('readLocalDocBytes', [], callback),
			getAllPrefs: (callback) => call('getAllPrefs', [], callback),
			setPref: (key, value) => call('setPref', [key, value]),
			saveCompleted: () => call('saveCompleted', []),
			getBundledFile: (path, callback) => call('getBundledFile', [path], callback),
			applyAccountPresetList: (list, group, entriesJson, callback) =>
				call('applyAccountPresetList', [list, group, entriesJson], callback),
			storeAccountPresetPart: (list, group, uri, offset, base64, callback) =>
				call('storeAccountPresetPart', [list, group, uri, offset, base64], callback),
			finishAccountPresetFile: (list, group, uri, stamp, callback) =>
				call('finishAccountPresetFile', [list, group, uri, stamp], callback),
		};
		Object.assign(window.bridge, appMethods);

		window.bridge.getAllPrefs((prefsJson) => {
			try {
				for (const [key, value] of Object.entries(JSON.parse(prefsJson || '{}')))
					window.prefs._localStorageCache[key] = value;
			} catch (error) {
				console.warn('getAllPrefs parse failed: ' + error);
			}
			window.prefs._bridgeReady = true;
		});

		window.bridgeReady = true;
		window.dispatchEvent(new Event('bridgeready'));
	}
}

class BrowserInitializer extends InitializerBase {
	constructor() {
		super();

		window.WOPIpostMessageReady = false;

		// Start listening for Host_PostmessageReady message and save the result for future
		this._boundPostMessageHandler = this.postMessageHandler.bind(this);
		window.addEventListener('message', this._boundPostMessageHandler, false);

		const element = document.getElementById("initial-variables");

		window.host = element.dataset.host;
		window.serviceRoot = element.dataset.serviceRoot;
		window.hexifyUrl = element.dataset.hexifyUrl.toLowerCase().trim() === "true";
		window.versionPath = element.dataset.versionPath;

		window.postMessageOriginExt = element.dataset.postMessageOriginExt;
		window.coolLogging = element.dataset.coolLogging;
		window.coolwsdVersion = element.dataset.coolwsdVersion;
		window.enableWelcomeMessage = element.dataset.enableWelcomeMessage.toLowerCase().trim() === "true";
		window.autoShowWelcome = element.dataset.autoShowWelcome.toLowerCase().trim() === "true";
		window.autoShowFeedback = element.dataset.autoShowFeedback.toLowerCase().trim() === "true";
		window.allowUpdateNotification = element.dataset.allowUpdateNotification.toLowerCase().trim() === "true";
		window.userInterfaceMode = element.dataset.userInterfaceMode;
		window.useIntegrationTheme = element.dataset.useIntegrationTheme.toLowerCase().trim() === "true";
		window.useStatusbarSaveIndicator = element.dataset.statusbarSaveIndicator.toLowerCase().trim() === "true";
		window.enableMacrosExecution = element.dataset.enableMacrosExecution.toLowerCase().trim() === "true";
		window.hideLegacyScriptWarning = element.dataset.hideLegacyScriptWarning.toLowerCase().trim() === "true";
		window.enableAccessibility = element.dataset.enableAccessibility.toLowerCase().trim() === "true";
		window.outOfFocusTimeoutSecs = parseInt(element.dataset.outOfFocusTimeoutSecs);
		window.idleTimeoutSecs = parseInt(element.dataset.idleTimeoutSecs);
		window.minSavedMessageTimeoutSecs = parseInt(element.dataset.minSavedMessageTimeoutSecs);
		window.protocolDebug = element.dataset.protocolDebug.toLowerCase().trim() === "true";
		window.enableDebug = element.dataset.enableDebug.toLowerCase().trim() === "true";
		window.frameAncestors = decodeURIComponent(element.dataset.frameAncestors);
		// The origin of the page that relays messages between this page and the
		// WOPI host. Empty when the WOPI host embeds this page directly.
		window.relayOrigin = element.dataset.relayOrigin || "";
		window.socketProxy = element.dataset.socketProxy.toLowerCase().trim() === "true";
		window.uiDefaults = JSON.parse(atob(element.dataset.uiDefaults));
		// The server administrator can choose the opening zoom for every text
		// document. Both attributes are empty when coolwsd.xml chooses neither,
		// which leaves the choice with each user.
		if (element.dataset.smartZoom)
			window.uiDefaults['smartZoom'] = element.dataset.smartZoom;
		if (element.dataset.defaultZoom)
			window.uiDefaults['defaultZoom'] = element.dataset.defaultZoom;
		window.checkFileInfoOverride = element.dataset.checkFileInfoOverride;
		window.translationEnabled = element.dataset.translationEnabled.toLowerCase().trim() === "true";
		window.aiEthicalRatingMessage = element.dataset.aiEthicalRatingMessage.toLowerCase().trim() === "true";
		// An empty value leaves the notice on.
		window.aiFirstUseNotice = element.dataset.aiFirstUseNotice.toLowerCase().trim() !== "false";
		window.showAISidebar = element.dataset.showAiSidebar.toLowerCase().trim() === "true";
		window.showAINotebookbar = element.dataset.showAiNotebookbar.toLowerCase().trim() === "true";
		window.zoteroEnabled = element.dataset.zoteroEnabled.toLowerCase().trim() === "true";
		window.documentSigningEnabled = element.dataset.documentSigningEnabled.toLowerCase().trim() === "true";
		window.savedUIState = element.dataset.savedUiState.toLowerCase().trim() === "true";
		window.extraExportFormats = Array.from(element.dataset.extraExportFormats.split(" "));
		window.wasmEnabled = element.dataset.wasmEnabled.toLowerCase().trim() === "true";
		window.indirectionUrl = element.dataset.indirectionUrl;
		window.canvasSlideshowEnabled = element.dataset.canvasSlideshowEnabled.toLowerCase().trim() === "true";
		window.remoteLinksEnabled = element.dataset.remoteLinksEnabled.toLowerCase().trim() === "true";
		window.wopiSettingBaseUrl = element.dataset.wopiSettingBaseUrl;
		// The value is percent-encoded server-side (see FileServer.cpp) before
		// being embedded in the data attribute, so decode it back for display.
		try {
			window.wopiHostId = decodeURIComponent(element.dataset.wopiHostId);
		} catch (e) {
			window.wopiHostId = element.dataset.wopiHostId;
		}
		window.vendor = element.dataset.vendor;
		window.copyrightYear = element.dataset.copyrightYear;
	}
}

class AppInitializer extends InitializerBase {
	constructor() {
		super();

		window.ThisIsAnApp = true;
		window.HelpFile = document.getElementById("init-help-file").value;

		// Related to issue #5841: the mobile apps set the base text direction via the "dir" parameter
		document.dir = window.coolParams.get('dir');

		// stash this so we can use it for presenter console despite
		// AppInitializer redirection of general 'open' use
		window.origOpen = window.open;
		// eslint-disable-next-line
		window.open = function (url, windowName, windowFeatures) {
		  window.postMobileMessage('HYPERLINK ' + url); /* don't call the 'normal' window.open on mobile at all */
		};

		const element = document.getElementById("initial-variables");

		// An app is named only at build time (APP_NAME, see --with-app-name),
		// so the About dialog agrees with the native UI. This replaces the name
		// branding.js defines.
		window.MobileAppName = element.dataset.mobileAppName;
		window.brandProductName = window.MobileAppName;
		window.vendor = element.dataset.vendor;
		window.copyrightYear = element.dataset.copyrightYear;

		window.coolLogging = "true";
		window.outOfFocusTimeoutSecs = 1000000;
		window.idleTimeoutSecs = 1000000;

		window.canvasSlideshowEnabled = true;
		window.remoteLinksEnabled = false;
		window.enableAccessibility = true;
		window.enableExperimentalFeatures = element.dataset.enableExperimentalFeatures === 'true';

		// A remote page starts read-only like an existing local document, unless the app's settings
		// for the page say otherwise (its address is the integrator's, which does not ask for that):
		if (window.codaRemotePage && window.coolParams.get('startreadonly') === '') {
			window.coolParams.set('startreadonly', 'true');
		}
	}
}

class IOSAppInitializer extends AppInitializer {
	constructor() {
		super();

		window.ThisIsTheiOSApp = true;
		window.postMobileMessage = function(msg) { window.webkit.messageHandlers.lok.postMessage(msg); };
		window.postMobileCall    = window.postMobileMessage;
		window.postMobileError   = function(msg) { window.webkit.messageHandlers.error.postMessage(msg); };
		window.postMobileDebug   = function(msg) { window.webkit.messageHandlers.debug.postMessage(msg); };

		window.userInterfaceMode = window.coolParams.get('userinterfacemode');

		this.brandingUriPrefix = "Branding/" + this.brandingUriPrefix;
	}
}

class MacOSAppInitializer extends AppInitializer {
	constructor() {
		super();

		window.ThisIsTheMacOSApp = true;
		// No server to switch translation on: the user sets a provider up
		// in the Options dialog, and the engine keeps the command disabled
		// until one is.
		window.translationEnabled = true;
		window.postMobileMessage = function(msg) { return window.webkit.messageHandlers.lok.postMessage(msg); };
		window.postMobileCall    = window.postMobileMessage;
		window.postMobileError   = function(msg) { return window.webkit.messageHandlers.error.postMessage(msg); };
		window.postMobileDebug   = function(msg) { return window.webkit.messageHandlers.debug.postMessage(msg); };

		window.userInterfaceMode = window.coolParams.get('userinterfacemode');

		if (window.codaRemotePage) {
			// The integrator around a remote page sends Host_PostmessageReady, as to a browser.
			this._boundPostMessageHandler = this.postMessageHandler.bind(this);
			window.addEventListener('message', this._boundPostMessageHandler, false);
			// CODA-M can show the server's own editor in the frame instead, for one of
			// the reasons in common/EditorFrameScripts.hpp (also after the switch to the
			// server, which mutes window.postMobileCall):
			const call = window.postMobileCall;
			const send = (kind, msg) => call(kind + ' ' + msg);
			this.setUpRemoteBridge(send, {
				useServerEditor: (reason) => { send('serverEditor', reason); },
			});
		}
	}
}

class WindowsAppInitializer extends AppInitializer {
	constructor() {
		super();

		window.ThisIsTheWindowsApp = true;
		// No server to switch translation on: the user sets a provider up
		// in the Options dialog, and the engine keeps the command disabled
		// until one is.
		window.translationEnabled = true;
		window.postMobileMessage = function(msg) { window.chrome.webview.postMessage('MSG ' + msg); };

		// Here, and elsewhere, things would be nicer if we just used JSON for all our
		// messages, instead of plain text with a home-grown syntax of mostly "command
		// parameter1=value..."  but also some cases of "command JSON".

		// The name "postMobileCall" is a bit misleading as this isn't just "posting" a
		// message like the other postMobileFoo() functions, but to be used when a return
		// value is expected. In other platforms, the postMobileMessage() can be used for
		// that, too, but not on Windows. The WebView2 has no built-in request/reply
		// correlation, so we tag each call with an id and match the native reply to it.
		window.postMobileCall = (() => {
			let nextId = 1;
			const pending = new Map();

			// The native side replies with PostWebMessageAsJson({id, reply}); the
			// value arrives here already parsed (not eval'd from injected JS source),
			// so reply is a real JS value (string or object) exactly as the caller
			// expects, and Windows paths in the payload can't corrupt anything.
			window.chrome.webview.addEventListener('message', (event) => {
				const data = event.data;
				if (!data || typeof data.id !== 'number' || !pending.has(data.id))
					return;
				const resolveFunc = pending.get(data.id);
				pending.delete(data.id);
				resolveFunc(data.reply);
			});

			return function call(msg) {
				return new Promise((resolveFunc) => {
					const id = nextId++;
					pending.set(id, resolveFunc);
					window.chrome.webview.postMessage("CALL " + id + " " + msg);
				});
			};
		})();

		// A file dragged in from the desktop is handled by the app, which needs the path
		// of the file, something the web side never gets to see. Report the arriving
		// drag, and the app takes the drop from there. Reporting it again as the drag
		// moves on costs nothing and covers the case of the first event being missed.
		const reportFileDrag = (event) => {
			if (event.dataTransfer &&
			    Array.prototype.includes.call(event.dataTransfer.types, 'Files'))
				window.postMobileMessage('FILEDRAGENTER');
		};
		window.addEventListener('dragenter', reportFileDrag, true);
		window.addEventListener('dragover', reportFileDrag, true);

		// The native side also posts messages of its own, rather than replies to a
		// postMobileCall(). Those carry a command name instead of a call id. A file
		// dragged from the desktop onto the document arrives this way: the app decides
		// from the file name whether the file opens as a document of its own or goes
		// into the current document, and only the second kind gets posted here.
		window.chrome.webview.addEventListener('message', (event) => {
			const data = event.data;
			if (!data || data.command !== 'insertdroppedfile')
				return;
			const docLayer = window.app.map ? window.app.map._docLayer : null;
			if (docLayer)
				docLayer.insertDroppedFile(data.name, data.mimetype, data.data, data.x, data.y);
		});

		// FIXME: No registration of separate handlers in Windows WebView2, so just log
		// errors and debug messages? Maybe instead send a JSON object with separate name
		// and body? But then we would have to parse that JSON object from the string in C#
		// anyway.
		window.postMobileError   = function(msg) { window.chrome.webview.postMessage('ERR ' + msg); };
		window.postMobileDebug   = function(msg) { window.chrome.webview.postMessage('DBG ' + msg); };

		window.userInterfaceMode = window.coolParams.get('userinterfacemode');

		if (window.codaRemotePage) {
			// The integrator around a remote page sends Host_PostmessageReady, as to a browser.
			this._boundPostMessageHandler = this.postMessageHandler.bind(this);
			window.addEventListener('message', this._boundPostMessageHandler, false);
			// CODA-W can show the server's own editor in the frame instead, for one of
			// the reasons in common/EditorFrameScripts.hpp (also after the switch to the
			// server, which mutes window.postMobileCall):
			const call = window.postMobileCall;
			const send = (kind, msg) => call(kind + ' ' + msg);
			this.setUpRemoteBridge(send, {
				useServerEditor: (reason) => { send('serverEditor', reason); },
			});
		}
	}
}

class AndroidAppInitializer extends AppInitializer {
	constructor() {
		super();

		window.ThisIsTheAndroidApp = true;
		window.postMobileMessage = function(msg) { window.COOLMessageHandler.postMobileMessage(msg); };
		window.postMobileCall    = window.postMobileMessage;
		window.postMobileError   = function(msg) { window.COOLMessageHandler.postMobileError(msg); };
		window.postMobileDebug   = function(msg) { window.COOLMessageHandler.postMobileDebug(msg); };

		window.userInterfaceMode = window.coolParams.get('userinterfacemode');
	}
}

class EMSCRIPTENAppInitializer extends AppInitializer {
	constructor() {
		super();

		window.ThisIsTheEmscriptenApp = true;
		window.postMobileMessage = function(msg) { Module._handle_cool_message(Module.stringToNewUTF8(msg)); };
		window.postMobileCall    = window.postMobileMessage;
		window.postMobileError   = function(msg) { console.log('COOL Error: ' + msg); };
		window.postMobileDebug   = function(msg) { console.log('COOL Debug: ' + msg); };

		window.userInterfaceMode = 'notebookbar';

		// Default to viewing-only mode unless the integrator says otherwise:
		if (window.coolParams.get('startreadonly') === '') {
			window.coolParams.set('startreadonly', 'true');
		}
	}
}

class QtAppInitializer extends AppInitializer {
	constructor() {
		super();
		window.ThisIsTheQtApp = true;
		// No server to switch translation on: the user sets a provider up
		// in the Options dialog, and the engine keeps the command disabled
		// until one is.
		window.translationEnabled = true;

		if (window.codaRemotePage) {
			// The integrator around a remote page sends Host_PostmessageReady, as to a browser.
			this._boundPostMessageHandler = this.postMessageHandler.bind(this);
			window.addEventListener('message', this._boundPostMessageHandler, false);
			this.sendOverCoolLocal(window.codaRemotePage.messageUrl);
			return;
		}

		const messageQueue = [];

		// Define safe stub functions that queue messages, as QWebChannel doesn't initialize immediately.
		window.postMobileMessage = (msg) => messageQueue.push({ type: 'cool', msg });
		window.postMobileCall    = window.postMobileMessage;
		window.postMobileError   = (msg) => messageQueue.push({ type: 'error', msg });
		window.postMobileDebug   = (msg) => messageQueue.push({ type: 'debug', msg });
		window.userInterfaceMode = window.coolParams.get('userinterfacemode');

		// Initialize QWebChannel and replace stubs when bridge is ready
		// eslint-disable-next-line no-undef
		new QWebChannel(qt.webChannelTransport, (channel) => {
			const bridge = channel.objects.bridge;
			window.bridge = bridge;

			// Replace stubs with real implementations
			window.postMobileMessage = (msg) => window.bridge.cool(msg);
			window.postMobileCall    = window.postMobileMessage;
			window.postMobileError   = (msg) => window.bridge.error(msg);
			window.postMobileDebug   = (msg) => window.bridge.debug(msg);

			// Flush queued messages
			for (const { type, msg } of messageQueue) {
				if (typeof bridge[type] === 'function') {
					bridge[type](msg);
				}
			}
			messageQueue.length = 0;

			// Pull the full persistent pref set from the native side
			// in one shot and prime the pref cache.  The
			// bridge-backed store is origin-independent.  After
			// this lands, every prefs.get() hits the cache and
			// stays synchronous.
			bridge.getAllPrefs((jsonStr) => {
				try {
					const obj = JSON.parse(jsonStr || '{}');
					for (const [key, value] of Object.entries(obj)) {
						window.prefs._localStorageCache[key] = value;
					}
				} catch (e) {
					console.warn('getAllPrefs parse failed: ' + e);
				}
				window.prefs._bridgeReady = true;
			});

			window.bridgeReady = true;
			window.dispatchEvent(new Event('bridgeready'));
			if (bridge.debug) {
				bridge.debug("Qt bridge initialized");
			}
		});
	}

	// A remote page sits in an integrator's editor frame, which has no web channel. Each message
	// goes in the URL of a GET to coollocal://message, as Qt WebEngine cannot read a request body
	// safely. A message waits for the reply to the one before, so native code takes them in
	// order. postMobileCall returns the reply.
	sendOverCoolLocal(messageUrl) {
		// Chromium takes a URL of up to 2 MiB. A UTF-16 unit encodes to at most 9 characters, so
		// a part of 128 Ki units stays under 1.2 MB, and a longer message goes in parts.
		const maxPartUnits = 128 * 1024;
		const get = (kind, text) => {
			return fetch(messageUrl + '&kind=' + kind + '&message=' + encodeURIComponent(text));
		};

		// encodeURIComponent refuses half a surrogate pair, so a part never ends inside one.
		const splitIntoParts = (msg) => {
			const parts = [];
			let start = 0;
			while (msg.length - start > maxPartUnits) {
				const lastCode = msg.charCodeAt(start + maxPartUnits - 1);
				const endsInPair = lastCode >= 0xd800 && lastCode <= 0xdbff;
				const end = start + maxPartUnits - (endsInPair ? 1 : 0);
				parts.push(msg.slice(start, end));
				start = end;
			}

			parts.push(msg.slice(start));
			return parts;
		};

		let previous = Promise.resolve();
		const send = (kind, msg) => {
			const sent = previous.then(async () => {
				const parts = splitIntoParts(msg);
				const last = parts.pop();
				// The parts go one after another, so native code joins them in order. A wait is
				// short: native code answers each part at once, with an empty reply.
				for (const part of parts) {
					// eslint-disable-next-line no-await-in-loop -- each part waits for the one before
					await get('part', part);
				}

				const response = await get(kind, last);
				return response.text();
			});
			previous = sent.catch(() => {});
			return sent;
		};

		window.postMobileMessage = (msg) => { send('cool', msg); };
		window.postMobileCall    = (msg) => send('cool', msg);
		window.postMobileError   = (msg) => { send('error', msg); };
		window.postMobileDebug   = (msg) => { send('debug', msg); };
		window.userInterfaceMode = window.coolParams.get('userinterfacemode');

		// CODA-Q can show the server's own editor in the frame instead, for one of the
		// reasons in common/EditorFrameScripts.hpp:
		this.setUpRemoteBridge(send, {
			useServerEditor: (reason) => { send('serverEditor', reason); },
		});
	}
}

function getInitializerClass() {
	window.appType = document.getElementById("init-app-type").value;

	if (window.appType === "browser") {
		return new BrowserInitializer();
	}
	else if (window.appType === "mobile") {
		let osType = document.getElementById("init-mobile-app-os-type");

		if (osType) {
			osType = osType.value;

			if (osType === "IOS")
				return new IOSAppInitializer();
			else if (osType === "MACOS")
				return new MacOSAppInitializer();
			else if (osType === "WINDOWS")
				return new WindowsAppInitializer();
			else if (osType === "ANDROID")
				return new AndroidAppInitializer();
			else if (osType === "EMSCRIPTEN")
				return new EMSCRIPTENAppInitializer();
			else if (osType === "QT")
				return new QtAppInitializer();
		}
	}
}

function showWelcomeSVG() {
	const loaderDiv = document.createElement('div');
	loaderDiv.id = 'welcome-loader';
	loaderDiv.style.cssText = `
        position: fixed;
        top: 0;
        left: 0;
        width: 100vw;
        height: 100vh;
        background-color: #faf8fc;
        z-index: 9999999999;
        opacity: 1;
        transition: opacity 0.8s ease-out;
    `;

	const img = document.createElement('img');
	img.src = 'welcome/welcome.svg';
	img.alt = 'Welcome';
	img.style.cssText = `
        width: 100%;
        height: 100%;
        object-fit: fill;
    `;

	loaderDiv.appendChild(img);
	document.body.insertBefore(loaderDiv, document.body.firstChild);
}

(function (global) {
	const initializer = getInitializerClass();
	initializer.afterInitialization();

	// True when global.socket is an open WebSocket, IndirectSocket or
	// ProxySocket, so a message can be passed straight to its send().
	global.isRawSocketOpen = function () {
		return !!global.socket &&
			(global.socket instanceof WebSocket ||
			 global.socket instanceof global.IndirectSocket ||
			 global.socket instanceof global.ProxySocket) &&
			global.socket.readyState === 1;
	};

	global.logServer = function (log) {
		if (global.ThisIsAnApp) {
			global.postMobileError(log);
		} else if (global.isRawSocketOpen()) {
			global.socket.send(log);
		} else if (global.socket && global.L && global.app.definitions.Socket &&
			   (global.socket instanceof global.app.definitions.Socket) && global.socket.connected()) {
			global.socket.sendMessage(log);
		} else {
			fetch(global.location.pathname.match(/.*\//) + 'browser-logging', {
				method: 'POST',
				headers: { 'Content-Type' : 'application/json' },
				body: global.coolLogging + ' ' + log
			});
		}
	};

	// enable later toggling
	global.setLogging = function(doLogging)
	{
		var loggingMethods = ['error', 'warn', 'info', 'debug', 'trace', 'log', 'assert', 'time', 'timeEnd', 'group', 'groupEnd'];
		if (!doLogging) {
			var noop = function() {};

			for (var i = 0; i < loggingMethods.length; i++) {
				global.app.console[loggingMethods[i]] = noop;
			}
		} else {
			for (var i = 0; i < loggingMethods.length; i++) {
				if (!Object.prototype.hasOwnProperty.call(global.console, loggingMethods[i])) {
					continue;
				}
				(function(method) {
					global.app.console[method] = function logWithCool() {
						var args = Array.prototype.slice.call(arguments);
						if (method === 'error') {
							var log = 'jserror ';
							for (var arg = 0; arg < arguments.length; arg++) {
								if (typeof arguments[arg] === 'string')
									log += arguments[arg] + '\n';
							}
							global.logServer(log);
						}

						// Can use optional chaining if we increase the ecma version
						if (global.L && global.L.Map && global.L.Map.THIS &&
								global.L.Map.THIS._debug && global.L.Map.THIS._debug.logTrace === true) {
							console.groupCollapsed("Trace");
							console.trace();
							console.groupEnd();
						}

						return global.console[method].apply(console, args);
					};
				}(loggingMethods[i]));
			}

			global.onerror = function (msg, src, row, col, err) {
				var data = {
					userAgent: navigator.userAgent.toLowerCase(),
					vendor: navigator.vendor.toLowerCase(),
					message: msg,
					source: src,
					line: row,
					column: col
				};
				var desc = err ? err.message || '(no message)': '(no err)', stack = err ? err.stack || '(no stack)': '(no err)';
				var log = 'jserror ' + JSON.stringify(data, null, 2) + '\n' + desc + '\n' + stack + '\n';
				global.logServer(log);

				if (L.Browser.cypressTest && window.parent !== window && err !== null) {
					console.log("Sending global error to Cypress...:", err);
					window.parent.postMessage(err);
				}

				return false;
			};
		}
	};

	global.setLogging(global.coolLogging != '');

	function parseBool(val) {
		if (typeof val !== 'string') return false;
		switch (val.toLowerCase().trim()) {
		case '1':
		case 'true':
		case 'yes':
		case 'on':
			return true;
		case '0':
		case 'false':
		case 'no':
		case 'off':
			return false;
		default:
			return false;
		}
	}

	global.L.Params = {
		/// Shows close button if non-zero value provided
		closeButtonEnabled: parseBool(global.coolParams.get('closebutton')),

		/// Shows revision history file menu option
		revHistoryEnabled: parseBool(global.coolParams.get('revisionhistory')),
	};

	global.prefs = {
		// The CODA apps seed their native preference set into the page before any
		// script runs, so it is already here when the load message is composed -
		// the bridge that would otherwise carry it is not up that early. Priming
		// the cache gives the seed the precedence the bridge's own getAllPrefs()
		// has, as get() reads the cache first.
		_localStorageCache: (function() {
			// TODO: change this to new Map() when JS version allows
			if (!global.codaPrefs || typeof global.codaPrefs !== 'object')
				return {};
			return Object.assign({}, global.codaPrefs);
		})(),
		_userBrowserSetting: {},
		_settingUpdateJSON: {},
		_pendingSettingUpdate: undefined,
		useBrowserSetting: false,
		canPersist: (function() {
			var str = 'localstorage_test';
			try {
				global.localStorage.setItem(str, str);
				global.localStorage.removeItem(str);
				return true;
			} catch (e) {
				return false;
			}
		})(),

		// Multi-user debugging runs several users in one browser, which shares a
		// single localStorage per origin. A fresh user who has no saved settings
		// yet (no darkTheme in their browsersetting.json) falls through get() to
		// localStorage and would pick up another user's value. Namespace the
		// localStorage keys per debug user so they stay isolated. userid 1 (and
		// cypress, which sends no userid) keeps bare keys, matching the seed and
		// the access-token convention.
		_lsKey: function(key) {
			if (window.enableDebug) {
				const uid = global.coolParams.get('userid');
				if (uid)
					return key + '__u' + uid;
			}
			return key;
		},

		_initializeBrowserSetting: function (msg) {
			let settingJSON = JSON.parse(msg.substring('browsersetting:'.length + 1));;

			if (typeof settingJSON === 'undefined')
				return;

			const processObject = (object, parentKey = '') => {
				Object.keys(object).forEach((key) => {
					const fullKey = parentKey ? `${parentKey}.${key}` : key;
					const value = object[key];

					if (typeof value === 'object' && !Array.isArray(value) && value !== null) {
						processObject(value, fullKey);
					} else if (Array.isArray(value)) {
						global.prefs._userBrowserSetting[fullKey] = JSON.stringify(value);
					} else {
						global.prefs._userBrowserSetting[fullKey] =
							typeof value === 'boolean' ? (value ? "true" : "false") : value;
					}
				});
			};

			processObject(settingJSON);

			if (global.mode.isCODesktop()) {
				// Dark mode is native-owned (preferences.json) on the desktop, so
				// don't let browsersetting.json shadow it - browser settings take
				// priority over localStorage in prefs.get().
				delete global.prefs._userBrowserSetting['darkTheme'];
			}

			global.prefs._localStorageCache = {};
			// On the desktop apps the Interface Settings dialog is gone and the
			// browsersetting action=update protocol message is #if !MOBILEAPP in
			// WSD, so leaving useBrowserSetting=true would let stale synced
			// values shadow per-toggle changes the View menu writes to
			// localStorage. Keep localStorage authoritative here.
			if (!global.ThisIsAnApp)
				global.prefs.useBrowserSetting = true;

			global.seedCypressAccessibilityState();
			if (this._initialized) {
				window.dispatchEvent(new Event("browsersettingchanged"));
			}
			this._initialized = true;
		},

		_renameLocalStoragePref: function(oldName, newName) {
			if (!global.prefs.canPersist) {
				return;
			}

			const oldValue = global.localStorage.getItem(global.prefs._lsKey(oldName));
			const newValue = global.localStorage.getItem(global.prefs._lsKey(newName));

			if (oldValue === null || newValue !== null) {
				return;
			}

			// we do not remove the old value, both for downgrades and in case we split an old global preference to a per-app one
			global.localStorage.setItem(global.prefs._lsKey(newName), oldValue);
		},

		/// Similar to using window.uiDefaults directly, but this can handle dotted keys like "presentation.ShowSidebar" and does not allow partially referencing a value (like just "presentation")
		_getUIDefault: function(key, defaultValue = undefined) {
			const parts = key.split('.');
			let result = global.uiDefaults;

			for (const part of parts) {
				if (!Object.prototype.hasOwnProperty.call(result, part)) {
					return defaultValue;
				}

				if (typeof result === 'string') {
					return defaultValue;
				}

				result = result[part];
			}

			if (typeof result !== 'string') {
				return defaultValue;
			}

			return result;
		},

		get: function(key, defaultValue = undefined) {
			if (global.prefs._localStorageCache[key] !== undefined) {
				return global.prefs._localStorageCache[key];
			}

			const uiDefault = global.prefs._getUIDefault(key);
			if (
				!global.savedUIState &&
				uiDefault !== undefined
			) {
				global.prefs._localStorageCache[key] = uiDefault;
				return uiDefault;
			}

			if (global.prefs.useBrowserSetting) {
				let val = defaultValue;
				if (Object.prototype.hasOwnProperty.call(global.prefs._userBrowserSetting, key))
					val = global.prefs._userBrowserSetting[key];

				if(val !== undefined && val !== '') {
					global.prefs._localStorageCache[key] = val;
					return val;
				}
			}

			if (global.prefs.canPersist) {
				const localStorageItem = global.localStorage.getItem(global.prefs._lsKey(key));

				if (localStorageItem) {
					global.prefs._localStorageCache[key] = localStorageItem;
					return localStorageItem;
				}
			}

			if (uiDefault !== undefined) {
				global.prefs._localStorageCache[key] = uiDefault;
				return uiDefault;
			}

			global.prefs._localStorageCache[key] = defaultValue;
			return defaultValue;
		},

		sendPendingBrowserSettingsUpdate: function() {
			global.prefs._sendBrowserSettingsUpdate(true);
		},

		// Hands the pending changes to the server, which keeps its own copy of the
		// settings file. With upload set, the server writes the file out again
		// afterwards; without it, the file already holds these values and the
		// server only refreshes its copy.
		_sendBrowserSettingsUpdate: function(upload) {
			const isEmpty = (obj) => Object.keys(obj).length === 0;
			// Ensure the socket is open before sending. Because it resets the _settingsUpdatedJSON.
			const canSend = global.socket && global.socket.readyState === 1;
			if (canSend && !isEmpty(global.prefs._settingUpdateJSON)) {
				const uploadToken = upload ? '' : 'upload=false ';
				// Every preference is text here, and the settings file holds them as text too.
				global.socket.send('browsersetting action=update ' + uploadToken + 'json=' + JSON.stringify(global.prefs._settingUpdateJSON));
				global.prefs._settingUpdateJSON = {};
			}
			clearTimeout(global.prefs._pendingSettingUpdate);
			global.prefs._pendingSettingUpdate = undefined;
		},

		recordStoredBrowserSettings: function (settings) {
			if (!global.prefs.useBrowserSetting)
				return;

			// Data is already sent to WOPI. Don't re-send it if there isn't any news.
			const upload = Object.keys(global.prefs._settingUpdateJSON).length > 0;
			for (const [key, value] of Object.entries(settings)) {
				global.prefs._userBrowserSetting[key] = value;
				global.prefs._settingUpdateJSON[key] = value;
				// The cached value is replaced right away, so a read of the key
				// returns the value the dialog saved. An empty value is no choice:
				// its key leaves the cache and the local storage, and a read then
				// falls through to the defaults, as it does for an empty stored value.
				if (value === '') {
					delete global.prefs._localStorageCache[key];
					if (global.prefs.canPersist)
						global.localStorage.removeItem(global.prefs._lsKey(key));
				} else
					global.prefs._localStorageCache[key] = value;
			}
			global.prefs._sendBrowserSettingsUpdate(upload);
		},

		// Debounce before pushing a browsersetting update to the server, so a
		// burst of changes is sent as one request. Cypress tests cannot afford
		// the production delay, so shorten it when running under Cypress.
		_settingUpdateDebounceMs: function() {
			return L.Browser.cypressTest ? 100 : 5000;
		},

		// set multiple preference together and when browsersetting is enabled send
		// update only once
		setMultiple: function (prefsObject) {
			const browserSettingEnabled = global.prefs.useBrowserSetting;
			const bridgeAvailable = window.bridge && typeof window.bridge.setPref === 'function';
			for (const [key, value] of Object.entries(prefsObject)) {
				if (browserSettingEnabled) {
					const oldValue = global.prefs._userBrowserSetting[key];
					global.prefs._userBrowserSetting[key] = value;
					if (oldValue !== value)
						global.prefs._settingUpdateJSON[key] = value;
				}
				if (global.prefs.canPersist) {
					global.localStorage.setItem(global.prefs._lsKey(key), value);
				}
				if (bridgeAvailable) {
					window.bridge.setPref(key, value);
				}
				global.prefs._localStorageCache[key] = value;
			}

			const isEmpty = (obj) => Object.keys(obj).length === 0;
			if (browserSettingEnabled && !isEmpty(global.prefs._settingUpdateJSON) && global.isRawSocketOpen()) {
				clearTimeout(global.prefs._pendingSettingUpdate);
				global.prefs._pendingSettingUpdate = setTimeout(L.bind(this.sendPendingBrowserSettingsUpdate, this), this._settingUpdateDebounceMs());
			}
		},

		set: function(key, value) {
			value = String(value); // NOT "new String(...)". We cannot use .toString here because value could be null/undefined
			if (global.prefs.useBrowserSetting) {
				const oldValue = global.prefs._userBrowserSetting[key];
				global.prefs._userBrowserSetting[key] = value;
				if (global.isRawSocketOpen() && oldValue !== value) {
					global.prefs._settingUpdateJSON[key] = value;
					clearTimeout(global.prefs._pendingSettingUpdate);
					global.prefs._pendingSettingUpdate = setTimeout(L.bind(this.sendPendingBrowserSettingsUpdate, this), this._settingUpdateDebounceMs());
				}
			}
			if (global.prefs.canPersist) {
				global.localStorage.setItem(global.prefs._lsKey(key), value);
			}
			if (window.bridge && typeof window.bridge.setPref === 'function') {
				window.bridge.setPref(key, value);
			}
			global.prefs._localStorageCache[key] = value;
		},

		remove: function(key) {
			if (global.prefs.useBrowserSetting) {
				delete global.prefs._userBrowserSetting[key];
			}
			if (global.prefs.canPersist) {
				global.localStorage.removeItem(global.prefs._lsKey(key));
			}
			delete global.prefs._localStorageCache[key];
		},

		getBoolean: function(key, defaultValue = false) {
			const value = global.prefs.get(key, '').toLowerCase();

			if (value === 'false') {
				return false;
			}

			if (value === 'true') {
				return true;
			}

			return defaultValue;
		},

		getNumber: function(key, defaultValue = NaN) {
			const value = global.prefs.get(key, '').toLowerCase();

			const parsedValue = parseFloat(value);

			if (isNaN(parsedValue)) {
				return defaultValue;
			}

			return parsedValue;
		},

		// Whether the OS is currently set to a dark colour scheme.
		prefersDarkOS: function() {
			return !!(global.matchMedia && global.matchMedia('(prefers-color-scheme: dark)').matches);
		},

		// Whether the user or integrator has chosen a theme explicitly, as
		// opposed to leaving it at the "follow the OS" default. Checks the same
		// stored sources get() honours, but not the runtime cache (which we seed
		// with the OS value below).
		hasExplicitDarkModePref: function() {
			const storedTheme = global.prefs._userBrowserSetting['darkTheme'];
			return global.prefs._getUIDefault('darkTheme') !== undefined ||
				(storedTheme !== undefined && storedTheme !== '') ||
				(global.prefs.canPersist &&
					global.localStorage.getItem(global.prefs._lsKey('darkTheme')) !== null);
		},

		// In the browser, dark mode follows the OS light/dark setting until the
		// user (or integrator) chooses a theme explicitly. When no explicit value
		// is stored yet, seed the runtime cache from the OS so every
		// getBoolean('darkTheme') reader agrees - including the initial 'load'
		// message that tells core how to render the document. The value is cached
		// only, never persisted, so the pref stays "unset" and keeps tracking
		// later OS changes. The native desktop app (CODA) owns dark mode itself;
		// the mobile and WASM builds opt out here for now. Returns the resolved
		// boolean.
		seedDarkModeDefault: function() {
			const nativeApp = global.mode.isCODesktop() || global.ThisIsAnApp;
			if (!nativeApp &&
				global.prefs._localStorageCache['darkTheme'] === undefined &&
				!global.prefs.hasExplicitDarkModePref()) {
				global.prefs._localStorageCache['darkTheme'] = global.prefs.prefersDarkOS() ? 'true' : 'false';
			}
			return global.prefs.getBoolean('darkTheme');
		},

		// The automatic spell checking choice is kept per document type, because a
		// spreadsheet of codes and abbreviations wants a different default from a
		// text document. The document type is not known yet when the 'load' message
		// goes out, so name every choice that was made and let the kit pick the one
		// that applies. Returns an empty string when nothing was ever chosen, which
		// leaves each document type to its own default in core.
		spellOnlineForLoad: function() {
			const parts = [];
			for (const docType of ['text', 'spreadsheet', 'presentation', 'drawing']) {
				const value = global.prefs.get(docType + '.spellOnline');
				if (value)
					parts.push(docType + ':' + value);
			}
			return parts.join(',');
		},
	};

	// Under cypress, set the accessibilityState preference to the server-level
	// enableAccessibility, so each test starts from the same state whatever an earlier test
	// left in localStorage. Outside cypress it does nothing.
	global.seedCypressAccessibilityState = function () {
		if (!L.Browser.cypressTest)
			return;

		var isCalcTest =
			global.docURL.includes('data/desktop/calc/') ||
			global.docURL.includes('data/mobile/calc/') ||
			global.docURL.includes('data/idle/calc/') ||
			global.docURL.includes('data/multiuser/calc/');

		// FIXME: a11y doesn't work in calc under cypress
		if (isCalcTest)
			global.enableAccessibility = false;

		global.prefs.set('accessibilityState', global.enableAccessibility);
	};

	global.getAccessibilityState = function () {
		return global.prefs.getBoolean('accessibilityState');
	};

	// Renamed in 24.04.4.1
	const prefDocTypes = ['text', 'spreadsheet', 'presentation', 'drawing'];
	for (const docType of prefDocTypes) {
		global.prefs._renameLocalStoragePref(`UIDefaults_${docType}_darkTheme`, 'darkTheme');
	}

	const oldDocTypePrefs = [
		"A11yCheckDeck",
		"NavigatorDeck",
		"PropertyDeck",
		"SdCustomAnimationDeck",
		"SdMasterPagesDeck",
		"SdSlideTransitionDeck",
		"ShowResolved",
		"ShowRuler",
		"ShowSidebar",
		"ShowStatusbar",
		"ShowToolbar",
	];
	for (const pref of oldDocTypePrefs) {
		for (const docType of prefDocTypes) {
			global.prefs._renameLocalStoragePref(`UIDefaults_${docType}_${pref}`, `${docType}.${pref}`);
		}
	}
	// End 24.04.4.1 renames

	// The automatic spell checking choice became one per document type. A value
	// stored before that was whatever the user last chose in any application, so
	// it still stands for the document types that shared its default. Calc is
	// left out: it now starts with spell checking off, which is the whole point
	// of the split.
	for (const docType of ['text', 'presentation', 'drawing']) {
		global.prefs._renameLocalStoragePref('spellOnline', `${docType}.spellOnline`);
	}

	global.keyboard = {
		onscreenKeyboardHint: global.uiDefaults['onscreenKeyboardHint'],
		// True while a physical keyboard is attached. Only the Android app reports this, everywhere
		// else it stays false.
		hardwareKeyboardAttached: global.ThisIsTheAndroidApp
			&& global.COOLMessageHandler.hasHardwareKeyboard(),
		// If there's an onscreen keyboard, we don't want to trigger it with innocuous actions like panning around a spreadsheet
		// on the other hand, if there is a hardware keyboard we want to do things like focusing contenteditables so that typing is
		// recognized without tapping again. This is an impossible problem, because browsers do not give us enough information
		// Instead, let's just guess
		guessOnscreenKeyboard: function() {
			if (global.ThisIsTheWindowsApp || global.ThisIsTheQtApp || global.ThisIsTheMacOSApp)
				return false;
			if (global.keyboard.onscreenKeyboardHint != undefined) return global.keyboard.onscreenKeyboardHint;
			if (global.keyboard.hardwareKeyboardAttached) return false;
			return (global.ThisIsAnApp && !global.ThisIsTheEmscriptenApp) || global.mode.isSmallScreenDevice() || global.mode.isTablet();
			// It's better to guess that more devices will have an onscreen keyboard than reality,
			// because calc becomes borderline unusable if you miss a device that pops up an onscreen keyboard which covers
			// a sizeable portion of the screen
		},
		// alternatively, maybe someone else (e.g. an integrator) knows more about the situation than we do. In this case, let's
		// let them override our default
		hintOnscreenKeyboard: function(hint) {
			global.keyboard.onscreenKeyboardHint = hint;
			if (hint !== undefined)
				global.keyboard.applyOnscreenKeyboardMode();
		},
		// Record that a physical keyboard was attached or detached, and follow it with the Calc
		// behaviour that goes with the new state.
		setHardwareKeyboardAttached: function(attached) {
			if (global.keyboard.hardwareKeyboardAttached === attached)
				return;

			global.keyboard.hardwareKeyboardAttached = attached;
			global.keyboard.applyOnscreenKeyboardMode();
		},
		// With a physical keyboard Enter and Tab leave insert mode, the way they do on a desktop.
		applyOnscreenKeyboardMode: function() {
			const map = global.L && global.L.Map ? global.L.Map.THIS : undefined;
			if (!global.app || !map || !map._docLayer || !map._docLayer.isCalc())
				return;

			const command = {
				Enable: {
					type: 'boolean',
					value: global.keyboard.guessOnscreenKeyboard()
				}
			};
			map.sendUnoCommand('.uno:MoveKeepInsertMode', command);
		},
	};

	global.memo = {
		_lastId: 0,

		/// This does pretty much the same as L.stamp. We can't use L.stamp because it's not yet in-scope by the first time we want to call global.memo.decorator
		/// If you are able to use L.stamp instead, you probably should
		_getId: function(obj) {
			if (obj === null || obj === undefined) {
				return '' + obj;
			}
			if (!('_coolMemoId' in obj)) {
				obj['_coolMemoId'] = ++global.memo._lastId;
			}
			return obj._coolMemoId;
		},

		_decoratorMemo: {},

		/// A decorator factory, which takes a decorator and prevents it from creating new instances when wrapping the same function
		/// This is particularly useful for functions that take events, say, as .on and .off won't work properly if you don't provide the same function instance
		decorator: function(decorator, context) {
			var decoratorId = global.memo._getId(decorator);
			var contextId = global.memo._getId(context);

			return function(f) {
				var functionId = global.memo._getId(f);

				if (global.memo._decoratorMemo[decoratorId + ' ' + contextId + ' ' + functionId] === undefined) {
					global.memo._decoratorMemo[decoratorId + ' ' + contextId + ' ' + functionId] = decorator.apply(this, arguments);

					if (context !== null && context !== undefined) {
						global.memo._decoratorMemo[decoratorId + ' ' + contextId + ' ' + functionId] = global.memo._decoratorMemo[decoratorId + ' ' + contextId + ' ' + functionId].bind(context);
					}
				}

				return global.memo._decoratorMemo[decoratorId + ' ' + contextId + ' ' + functionId];
			};
		},

		_bindMemo: {},

		/// A decorator, which takes a function and binds it to an object
		/// Similar to L.bind, but when given the same function and context we will return the previously bound function
		bind: function(f, context) {
			var functionId = global.memo._getId(f);
			var contextId = global.memo._getId(context);
			if (global.memo._bindMemo[functionId + ' ' + contextId] === undefined) {
				global.memo._bindMemo[functionId + ' ' + contextId] = f.bind(context);
			}
			return global.memo._bindMemo[functionId + ' ' + contextId];
		}
	};

	global.touch = {
		/// a touchscreen event handler, supports both DOM and hammer.js events
		isTouchEvent: function(e) {
			if (e.originalEvent) {
				e = e.originalEvent;
			}

			if (L.Browser.cypressTest && global.L.Browser.mobile) {
				return true; // As cypress tests on mobile tend to use "click" events instead of touches... we cheat to get them recognized as touch events
			}

			if (e.pointerType) {
				return e.pointerType === 'touch' || e.pointerType === 'kinect';
			}

			if (e.isMouseEvent !== undefined) {
				return !e.isMouseEvent;
			}

			if (e.guessEmulatedFromTouch) {
				return true;
			}

			return !(e instanceof MouseEvent);
		},

		/// a decorator that only runs the function if the event is a touch event
		touchOnly: global.memo.decorator(function(f) {
			return function(e) {
				if (!global.touch.isTouchEvent(e)) return;
				return f.apply(this, arguments);
			};
		}),

		/// a decorator that only runs the function if the event is not a touch event
		mouseOnly: global.memo.decorator(function(f) {
			return function(e) {
				if (global.touch.isTouchEvent(e)) return;
				return f.apply(this, arguments);
			};
		}),

		/// detect if the primary pointing device is of limited accuracy (generally a touchscreen)
		/// you shouldn't use this for determining the behavior of an event (use isTouchEvent instead), but this may
		///   be useful for determining what UI to show (e.g. the draggable teardrops under the cursor)
		hasPrimaryTouchscreen: function() {
			return global.matchMedia('(pointer: coarse)').matches;
		},
		/// detect any pointing device is of limited accuracy (generally a touchscreen)
		/// you shouldn't use this for determining the behavior of an event (use isTouchEvent instead), but this may
		///   be useful for determining what UI to show (e.g. the draggable teardrops under the cursor)
		hasAnyTouchscreen: function() {
			return global.matchMedia('(any-pointer: coarse)').matches;
		},

		/// a tristate (boolean | null) determining whether the last event was a touch event
		/// may be useful to supplement hasAnyTouchscreen or hasPrimaryTouchscreen for, for example, determining UI or
		///   hitboxes after a tap in a place where you can't sensibly figure out whether the direct trigger was a
		///   touchscreen. Examples might be click events that are roundtripped through core
		/// is null when no touch or click events have yet occurred, true when the last touch or click event was from a
		///   touchscreen, and false when the last touch or click event was from a mouse
		/// is updated with active listeners during the capture phase of the <html> element, so should be done before
		///   most other event processing takes place
		lastEventWasTouch: null,

		/// a timestamp to indicate when lastEventWasTouch was last set
		/// internally used to determine if hover (mouseover/out/enter/leave) events are likely from a mouse or from a
		/// touch event
		lastEventTime: null,

		/// detect if the last event was a touch event, or if no events have yet occurred whether we have a touchscreen
		///   available to us. Should be able to replace uses of hasAnyTouchscreen for uses where we are OK with the
		///   result being less stable
		currentlyUsingTouchscreen: function() {
			if (global.touch.lastEventWasTouch !== null) {
				return global.touch.lastEventWasTouch;
			}

			return global.touch.hasAnyTouchscreen();
		},
	};

	const registerTapOrClick = (e) => {
		registerGuessEmulatedFromTouch(e);
		global.touch.lastEventWasTouch = global.touch.isTouchEvent(e);
		global.touch.lastEventTime = Date.now();
	};
	const registerGuessEmulatedFromTouch = (e) => {
		// on some touchscreens (e.g. iPads) these MouseEvents are emulated for the movement caused by touch events,
		// leading to tooltips erroneously triggering ... these are all movement events so don't necessarily need a click,
		// but for touch events they will happen around other touch events so we can still tell what they are
		e.guessEmulatedFromTouch = global.touch.lastEventWasTouch && Date.now() - global.touch.lastEventTime < 50;
	};
	document.addEventListener('touchstart', registerTapOrClick, { capture: true });
	document.addEventListener('touchend', registerTapOrClick, { capture: true });
	document.addEventListener('mousedown', registerTapOrClick, { capture: true });
	document.addEventListener('mouseup', registerTapOrClick, { capture: true });
	document.addEventListener('pointerdown', registerTapOrClick, { capture: true });
	document.addEventListener('pointerup', registerTapOrClick, { capture: true });
	document.addEventListener('mouseenter', registerGuessEmulatedFromTouch, { capture: true });
	document.addEventListener('mouseleave', registerGuessEmulatedFromTouch, { capture: true });
	document.addEventListener('mouseover', registerGuessEmulatedFromTouch, { capture: true });
	document.addEventListener('mouseout', registerGuessEmulatedFromTouch, { capture: true });

	global.deviceFormFactor = global.mode.getDeviceFormFactor();

	if (global.ThisIsTheiOSApp) {
		global.addEventListener('keydown', function(e) {
			if (e.metaKey) {
				e.preventDefault();
			}
			if (global.MagicKeyDownHandler)
				global.MagicKeyDownHandler(e);
		});
		global.addEventListener('keyup', function(e) {
			if (e.metaKey) {
				e.preventDefault();
			}
			if (global.MagicKeyUpHandler)
				global.MagicKeyUpHandler(e);
		});
	}

	document.addEventListener('contextmenu', function(e) {
		if (e.preventDefault) {
			e.preventDefault();
		} else {
			e.returnValue = false;
		}
	}, false);

	// The colour as "#rrggbb", or the empty string when it cannot be read.
	global.getFocusRingColor = function () {
		const probe = document.createElement('div');
		probe.style.outlineColor = '-webkit-focus-ring-color';
		document.documentElement.appendChild(probe);
		const computed = global.getComputedStyle(probe).outlineColor;
		probe.remove();

		const parts = computed.match(/\d+/g);
		if (!parts || parts.length < 3)
			return '';
		return '#' + parts.slice(0, 3).map(function (part) {
			return parseInt(part, 10).toString(16).padStart(2, '0');
		}).join('');
	};

	global.fakeWebSocketCounter = 0;
	global.FakeWebSocket = function () {
		this.binaryType = 'arraybuffer';
		this.bufferedAmount = 0;
		this.extensions = '';
		this.protocol = '';
		this.readyState = 1;
		this.id = global.fakeWebSocketCounter++;
		this.onclose = function() {
		};
		this.onerror = function() {
		};
		this.onmessage = function() {
		};
		this.onopen = function() {
		};
		this.close = function() {
		};
	};
	global.FakeWebSocket.prototype.send = function(data) {
		global.postMobileMessage(data);
	};

	global.proxySocketCounter = 0;
	global.ProxySocket = function (uri) {
		var that = this;
		this.uri = uri;
		this.binaryType = 'arraybuffer';
		this.bufferedAmount = 0;
		this.extensions = '';
		this.unloading = false;
		this.protocol = '';
		this.connected = true;
		this.readyState = 0; // connecting
		this.sessionId = 'open';
		this.id = global.proxySocketCounter++;
		this.msgInflight = 0;
		this.openInflight = 0;
		this.inSerial = 1; // monotonic serial of the last processed received message
		this.outSerial = 1; // monotonic serial of the next message to send.
		this.minPollMs = 25; // Anything less than ~25 ms can overwhelm the HTTP server.
		this.maxPollMs = 500; // We can probably go as much as 1-2 seconds without ill-effect.
		this.curPollMs = this.minPollMs; // The current poll period.
		this.minIdlePollsToThrottle = 3; // This many 'no data' responses and we throttle.
		this.throttleFactor = 1.15; // How rapidly to throttle. 15% takes 4s to go from 25 to 500ms.
		this.lastDataTimestamp = performance.now(); // The last time we got any data.
		this.serialQueue = new Map();
		this.onclose = function() {
		};
		this.onerror = function() {
		};
		this.onmessage = function() {
		};

		this.decoder = new TextDecoder();
		this.doSlice = function(bytes,start,end) { return bytes.slice(start,end); };

		this.decode = function(bytes,start,end) {
			return this.decoder.decode(this.doSlice(bytes, start,end));
		};
		this.processBufferedMessages = function (expectedSerial) {
			while (this.serialQueue.has(expectedSerial)) {
				let bufferedMessage = this.serialQueue.get(expectedSerial);
				this.inSerial = bufferedMessage.serial;

				try {
					this.onmessage({ data: bufferedMessage.data });
				} catch (e) {
					global.app.console.error(e);
					global.app.console.warn(`Failed processing a ProxySocket message (due to ${e}), ignoring`);
					// It's better to ignore any failures rather than to lose the rest of the messages in this packet
				}

				this.serialQueue.delete(expectedSerial);
				expectedSerial++;
			}
		},
		this.parseIncomingArray = function(arr) {
			// global.app.console.debug('proxy: parse incoming array of length ' + arr.length);
			for (var i = 0; i < arr.length; ++i)
			{
				var left = arr.length - i;
				if (left < 4)
				{
					//global.app.console.debug('no data left');
					break;
				}
				var type = String.fromCharCode(arr[i+0]);
				if (type != 'T' && type != 'B')
				{
					global.app.console.debug('wrong data type: ' + type);
					break;
				}
				i++;

				// Serial
				if (arr[i] !== 48 && arr[i+1] !== 120) // '0x'
				{
					global.app.console.debug('missing hex preamble');
					break;
				}
				i += 2;
				var numStr = '';
				var start = i;
				while (arr[i] != 10) // '\n'
					i++;
				numStr = this.decode(arr, start, i);
				var serial = parseInt(numStr, 16);

				i++; // skip \n

				// Size:
				if (arr[i] !== 48 && arr[i+1] !== 120) // '0x'
				{
					global.app.console.debug('missing hex preamble');
					break;
				}
				i += 2;
				start = i;
				while (arr[i] != 10) // '\n'
					i++;
				numStr = this.decode(arr, start, i);
				var size = parseInt(numStr, 16);

				i++; // skip \n

				var data;
				if (type == 'T')
					data = this.decode(arr, i, i + size);
				else
					data = this.doSlice(arr, i, i + size);

				this.serialQueue.set(serial, {
					'data': data,
					'serial': serial
				});
				this.processBufferedMessages(serial);

				i += size; // skip trailing '\n' in loop-increment
			}
		};
		// Strings and Blobs: a binary message, e.g. a pasted image, must not be turned into text.
		this.sendQueue = [];
		this._signalErrorClose = function() {
			clearInterval(this.pollInterval);
			clearTimeout(this.delaySession);
			this.pollInterval = undefined;
			this.delaySession = undefined;

			if (that.readyState < 3)
			{
				this.onerror();
				this.onclose({ code: 1006, wasClean: false, reason: 'proxy error' });
			}
			this.sessionId = 'open';
			this.inSerial = 0;
			this.outSerial = 0;
			this.msgInflight = 0;
			this.openInflight = 0;
			this.readyState = 3; // CLOSED
		};
		// For those who think that long-running sockets are a
		// better way to wait: you're so right. However, each
		// consumes a scarce server worker thread while it waits,
		// so ... back in the real world:
		this._setPollInterval = function(intervalMs) {
			clearInterval(this.pollInterval);
			if (this.readyState === 1)
				this.pollInterval = setInterval(this.doSend, intervalMs);
		},
		this.doSend = function () {
			if (that.sessionId === 'open')
			{
				if (that.readyState === 3)
					global.app.console.debug('Error: sending on closed socket');
				return;
			}

			if (that.msgInflight >= 4) // something went badly wrong.
			{
				// We shouldn't get here because we throttle sending when we
				// have something in flight, but if the server hangs, we
				// will do up to 3 retries before we end up here and yield.
				if (that.curPollMs < that.maxPollMs)
				{
					that.curPollMs = Math.min(that.maxPollMs, that.curPollMs * that.throttleFactor) | 0;
					global.app.console.debug('High latency connection - too much in-flight, throttling to ' + that.curPollMs + ' ms.');
					that._setPollInterval(that.curPollMs);
				}
				else if (performance.now() - that.lastDataTimestamp > 30 * 1000)
				{
					global.app.console.debug('Close connection after no response for 30secs');
					that._signalErrorClose();
				}
				else
					global.app.console.debug('High latency connection - too much in-flight, pausing.');
				return;
			}

			// Maximize the timeout, instead of stopping altogethr,
			// so we don't hang when the following request takes
			// too long, hangs, throws, etc. we can recover.
			that._setPollInterval(that.maxPollMs);

			//global.app.console.debug('send msg - ' + that.msgInflight + ' on session ' +
			//	      that.sessionId + '  queue: "' + that.sendQueue + '"');
			var req = new XMLHttpRequest();
			const url = that.getEndPoint('write');
			req.open('POST', url);
			req.responseType = 'arraybuffer';
			req.addEventListener('load', function() {
				if (this.status == 200)
				{
					var data = new Uint8Array(this.response);
					if (data.length)
					{
						// We have some data back from WSD.
						// Another user might be editing and we want
						// to see their changes in real time.
						that.curPollMs = that.minPollMs; // Drain fast.
						that._setPollInterval(that.curPollMs);
						that.lastDataTimestamp = performance.now();

						that.parseIncomingArray(data);
						return;
					}
				}
				else
				{
					global.app.console.debug('proxy: error on incoming response ' + this.status);
					that._signalErrorClose();
				}

				if (that.curPollMs < that.maxPollMs) // If we aren't throttled, see if we should.
				{
					// Has it been long enough since we got any data?
					var timeSinceLastDataMs = (performance.now() - that.lastDataTimestamp) | 0;
					if (timeSinceLastDataMs >= that.minIdlePollsToThrottle * that.curPollMs)
					{
						// Throttle.
						that.curPollMs = Math.min(that.maxPollMs, that.curPollMs * that.throttleFactor) | 0;
						//global.app.console.debug('No data for ' + timeSinceLastDataMs + ' ms -- throttling to ' + that.curPollMs + ' ms.');
					}
				}

				that._setPollInterval(that.curPollMs);
			});
			req.addEventListener('loadend', function() {
				that.msgInflight--;
			});
			const toSend = that.sendQueue;
			that.sendQueue = [];
			that.msgInflight++;
			// terminate all messages with an end-marker
			toSend.push('.');
			req.send(new Blob(toSend, { type: 'text/plain;charset=UTF-8' }));
		};
		this.getSessionId = function() {
			if (this.openInflight > 0)
			{
				global.app.console.debug('Waiting for session open');
				return;
			}

			if (this.delaySession)
				return;

			// avoid attempting to re-connect too quickly
			if (global.lastCreatedProxySocket)
			{
				var msSince = performance.now() - global.lastCreatedProxySocket;
				if (msSince < 250) {
					var delay = 250 - msSince;
					global.app.console.debug('Wait to re-try session creation for ' + delay + 'ms');
					this.curPollMs = delay; // ms
					this.delaySession = setTimeout(function() {
						that.delaySession = undefined;
						that.getSessionId();
					}, delay);
					return;
				}
			}
			global.lastCreatedProxySocket = performance.now();

			var req = new XMLHttpRequest();
			const endPoint = that.getEndPoint('open');

			req.open('POST', endPoint);
			req.responseType = 'text';
			req.addEventListener('load', function() {
				global.app.console.debug('got session: ' + this.responseText);
				if (this.status !== 200 || !this.responseText ||
				    this.responseText.indexOf('\n') >= 0) // multi-line error
				{
					global.app.console.debug('Error: failed to fetch session id! error: ' + this.status);
					that._signalErrorClose();
				}
				else // we connected - lets get going ...
				{
					that.sessionId = this.responseText;
					that.readyState = 1;
					that.onopen();
					that._setPollInterval(that.curPollMs);
				}
			});
			req.addEventListener('loadend', function() {
				global.app.console.debug('Open completed state: ' + that.readyState);
				that.openInflight--;
			});
			req.send('');
			this.openInflight++;
		};
		this.send = function(msg) {
			var hadData = this.sendQueue.length > 0;
			// A Blob takes the other binary types as parts too, only their size is read differently.
			const size = typeof msg === 'string' ? new TextEncoder().encode(msg).length
				: msg instanceof Blob ? msg.size : msg.byteLength;
			this.sendQueue.push(
				'B0x' + this.outSerial.toString(16) + '\n' +
				'0x' + size.toString(16) + '\n', msg, '\n');
			this.outSerial++;

			// Send ASAP, if we have throttled.
			if (that.curPollMs > that.minPollMs || !hadData)
			{
				// Unless we are backed up.
				if (that.msgInflight <= 3)
				{
					//global.app.console.debug('Have data to send, lowering poll interval.');
					that.curPollMs = that.minPollMs;
					that._setPollInterval(that.curPollMs);
				}
			}
		};
		this.sendCloseMsg = function(beacon) {
			const url = that.getEndPoint('close');

			if (!beacon)
			{
				var req = new XMLHttpRequest();
				req.open('POST', url);
				req.send('');
			}
			else
				navigator.sendBeacon(url, '');
		};
		this.close = function() {
			var oldState = this.readyState;
			global.app.console.debug('proxy: close socket');
			this.readyState = 3;
			this.onclose({ code: 1000, wasClean: true, reason: 'proxy closed' });
			clearInterval(this.pollInterval);
			clearTimeout(this.delaySession);
			this.pollInterval = undefined;
			if (oldState === 1) // was open
				this.sendCloseMsg(this.unloading);
			this.sessionId = 'open';
		};
		this.setUnloading = function() {
			this.unloading = true;
		};
		this.getEndPoint = function(command) {
			var base = this.uri;
			return base + '/' + this.sessionId + '/' + command + '/' + this.outSerial;
		};
		global.app.console.debug('proxy: new socket ' + this.id + ' ' + this.uri);

		// queue fetch of session id.
		this.getSessionId();
	};

	class MobileSocket extends global.ProxySocket {
		constructor(url) {
			super("cool:/cool/mobilesocket" + url);

			delete this.send;
			delete this._setPollInterval;
			delete this.close;
			delete this._signalErrorClose;
			// HACK: We need this to complete the override because ProxySocket messed up the prototype chain... eventually I want to convert it to a Real Class which will fix it
		}

		send(data) {
			global.postMobileMessage(data);
		}

		close() {} // We don't support re-opening the mobile socket, so let's make sure we don't close it...
		_setPollInterval() {} // This is a no-op on mobile since as we will be calling from the native part to notify when we get a message
		_signalErrorClose() {} // The socket stays open when a request fails or is late, and the next request fetches the messages that still wait in the native part
	}

	global.iterateCSSImages = function(visitor) {
		var visitUrls = function(rules, visitor, base) {
			if (!rules)
				return;

			for (var r = 0; r < rules.length; ++r) {
				// check subset of rules like @media or @import
				if (rules[r] && rules[r].type != 1) {
					visitUrls(rules[r].cssRules || rules[r].rules, visitor, base);
					continue;
				}
				if (!rules[r] || !rules[r].style)
					continue;
				var img = rules[r].style.backgroundImage;
				if (img === '' || img === undefined)
					continue;

				if (img.startsWith('url("images/'))
				{
					visitor(rules[r].style, img,
						img.replace('url("images/', base + '/images/'));
				}
				if (img.startsWith('url("remote/'))
				{
					visitor(rules[r].style, img,
						img.replace('url("remote/', base + '/remote/'));
				}
			}
		};
		var sheets = document.styleSheets;
		for (var i = 0; i < sheets.length; ++i) {
			var relBases;
			try {
				relBases = sheets[i].href.split('/');
			} catch (err) {
				global.app.console.log('Missing href from CSS number ' + i);
				continue;
			}
			relBases.pop(); // bin last - css name.
			var base = 'url("' + relBases.join('/');

			var rules;
			try {
				rules = sheets[i].cssRules || sheets[i].rules;
			} catch (err) {
				global.app.console.log('Missing CSS from ' + sheets[i].href);
				continue;
			}
			visitUrls(rules, visitor, base);
		}
	};

	if (global.socketProxy)
	{
		// re-write relative URLs in CSS - somewhat grim.
		global.addEventListener('load', function() {
			global.iterateCSSImages(
				function(style, img, fullUrl)
				{
					style.backgroundImage = fullUrl;
				});
		} , false);
	}

	// Route-token request timings. The controller answers 202 while it is scaling or migrating,
	// and the request is repeated until it answers or the limit below is reached.
	const routeTokenTimeoutMs = 30000;
	const routeTokenRetryIntervalMs = 3000;
	const routeTokenRetryLimitMs = 300000;

	// indirect socket to wrap the asyncness around fetching the routetoken from indirection url endpoint
	global.IndirectSocket = function(uri) {
		var that = this;
		this.uri = uri;
		this.binaryType = '';
		this.unloading = false;
		this.readyState = 0; // connecting
		this.innerSocket = undefined;
		this.tokenRequest = undefined;
		this.retryTimer = undefined;
		this.retryDeadline = undefined;

		this.onclose = function() {};
		this.onerror = function () {};
		this.onmessage = function () {};
		this.onopen = function () {};

		// Drops the request for a route and any repeat of it that is still scheduled.
		this.stopRouteTokenRequest = function () {
			if (that.retryTimer !== undefined) {
				clearTimeout(that.retryTimer);
				that.retryTimer = undefined;
			}
			if (that.tokenRequest !== undefined) {
				const request = that.tokenRequest;
				that.tokenRequest = undefined;
				request.abort();
			}
		};

		this.close = function(code, reason) {
			this.stopRouteTokenRequest();
			if (this.innerSocket)
				this.innerSocket.close(code, reason);
			else
				this.readyState = 3;
		};

		this.send = function(msg) {
			if (this.innerSocket)
				this.innerSocket.send(msg);
			else
				global.app.console.warn(
					'Indirection url: no route yet, dropping ' + msg);
		};

		this.setUnloading = function() {
			this.unloading = true;
			this.stopRouteTokenRequest();
		};

		this.sendPostMsg = function(errorCode) {
			var errorMsg;
			if (errorCode === 0) {
				errorMsg = _('The system is currently adjusting resources. Please wait a moment while we retry your request...');
			} else if (errorCode === 1) {
				errorMsg = _('The document is being migrated to a new server. Retrying shortly...');
			} else {
				errorMsg = _('Failed to get RouteToken from controller');
			}
			var msg = {
				'MessageId': 'Action_Load_Resp',
				'SendTime': Date.now(),
				'Values': {
					success: false,
					errorMsg: errorMsg,
					errorType: 'clusterscaling'
				}
			};
			global.parent.postMessage(JSON.stringify(msg), '*');
		};

		// Tells the outer socket the route could not be had, so that it runs the reconnect
		// ladder it runs for any other close.
		this.routeFailed = function (reason) {
			that.stopRouteTokenRequest();
			if (that.readyState === 3)
				return;

			global.app.console.error('Indirection url: ' + reason);
			that.readyState = 3;
			that.sendPostMsg(-1);
			that.onerror();
			that.onclose({ code: 1006, wasClean: false, reason: reason });
		};

		this.connectToRoute = function (response) {
			const uriWithRouteToken = response ? response.uri : undefined;
			if (typeof uriWithRouteToken !== 'string' || uriWithRouteToken === '') {
				that.routeFailed('the controller answered without a uri');
				return;
			}

			let params;
			try {
				params = (new URL(uriWithRouteToken)).searchParams;
			} catch (error) {
				that.routeFailed('the controller answered with the unusable uri '
					+ uriWithRouteToken);
				return;
			}

			global.expectedServerId = response.serverId;
			global.routeToken = params.get('RouteToken');
			global.app.console.log('updated routeToken: ' + global.routeToken);

			const socket = new WebSocket(uriWithRouteToken);
			that.innerSocket = socket;
			socket.binaryType = that.binaryType;
			socket.onerror = function () {
				that.readyState = socket.readyState;
				that.onerror();
			};
			socket.onclose = function (e) {
				that.readyState = 3;
				that.onclose(e);
				socket.onerror = function () { };
				socket.onclose = function () { };
				socket.onmessage = function () { };
			};
			socket.onopen = function () {
				that.readyState = 1;
				that.onopen();
			};
			socket.onmessage = function (e) {
				that.readyState = socket.readyState;
				that.onmessage(e);
			};
		};

		// The controller is busy. Tell the integrator once, then ask again until the limit.
		this.retryRouteTokenRequest = function (requestUri, response) {
			if (that.unloading || that.readyState === 3)
				return;

			if (that.retryDeadline === undefined) {
				that.retryDeadline = Date.now() + routeTokenRetryLimitMs;
				if (!(window.app && window.app.socket && window.app.socket._reconnecting))
					that.sendPostMsg(response ? response.errorCode : -1);
			}

			if (Date.now() >= that.retryDeadline) {
				that.routeFailed('the controller stayed busy, giving up');
				return;
			}

			that.retryTimer = setTimeout(function () {
				that.retryTimer = undefined;
				global.app.console.warn('Requesting again for routeToken');
				that.sendRouteTokenRequest(requestUri);
			}, routeTokenRetryIntervalMs);
		};

		this.sendRouteTokenRequest = function (requestUri) {
			var http = new XMLHttpRequest();
			that.tokenRequest = http;
			http.open('GET', requestUri, true);
			http.responseType = 'json';
			http.timeout = routeTokenTimeoutMs;
			http.addEventListener('error', function () {
				that.tokenRequest = undefined;
				that.routeFailed('the request to the controller failed');
			});
			http.addEventListener('timeout', function () {
				that.tokenRequest = undefined;
				that.routeFailed('the request to the controller timed out after '
					+ routeTokenTimeoutMs + 'ms');
			});
			http.addEventListener('load', function () {
				that.tokenRequest = undefined;
				if (this.status === 200) {
					that.connectToRoute(http.response);
				} else if (this.status === 202) {
					that.retryRouteTokenRequest(requestUri, http.response);
				} else {
					that.routeFailed('the controller answered ' + this.status);
				}
			});
			http.send();
		};

		const requestUri = global.indirectionUrl + '?Uri=' + encodeURIComponent(that.uri);
		this.sendRouteTokenRequest(requestUri);
	};

	global.createWebSocket = function(uri) {
		if ('processCoolUrl' in global) {
			uri = global.processCoolUrl({ url: uri, type: 'ws' });
		}

		if (global.ThisIsAnApp) {
			return new MobileSocket(uri);
		} else if (global.socketProxy) {
			return new global.ProxySocket(uri);
		} else if (global.indirectionUrl != '' && !global.migrating) {
			global.indirectSocket = true;
			return new global.IndirectSocket(uri);
		} else {
			return new WebSocket(uri);
		}
	};

	// Save the original method to call it when not in "mobile app"  mode
	const originalStringToLocaleString = String.prototype.toLocaleString;

	String.prototype.toLocaleString = function () {
		// `this` is the string being localized
		const string = this.valueOf();

		if (global.ThisIsAnApp) {
			if (global.LOCALIZATIONS && Object.prototype.hasOwnProperty.call(global.LOCALIZATIONS, string)) {
				let result = global.LOCALIZATIONS[string];
				if (global.LANG === 'de-CH') {
					result = result.replace(/ß/g, 'ss');
				}
				return result;
			} else {
				return string;
			}
		} else {
			// fallback to original
			return originalStringToLocaleString.call(this);
		}
	};

	// In the mobile app we have a separate localization dictionary for help strings
	String.prototype.toLocaleHelpString = function () {
		// `this` is the string being localized
		const string = this.valueOf();

		if (global.ThisIsAnApp) {
			if (global.LOCALIZATIONS_HELP && Object.prototype.hasOwnProperty.call(global.LOCALIZATIONS_HELP, string)) {
				let result = global.LOCALIZATIONS_HELP[string];
				if (global.LANG === 'de-CH') {
					result = result.replace(/ß/g, 'ss');
				}
				return result;
			} else {
				// try also the normal localization dictionary (global.LOCALIZATIONS) if not present in the help one
				return string.toLocaleString();
			}
		} else {
			// In the browser the help strings live in the same dictionary as the
			// ui ones; l10n.js installs its lookup on String.prototype, and it is
			// loaded after this file, so resolve it at call time instead of using
			// the original method saved above (which is the native, no-op one).
			return String.prototype.toLocaleString.call(this);
		}
	};

	global._ = function (string) {
		return string.toLocaleString();
	};

	// Marks a string for extraction into the pot and returns it untranslated.
	// For tables that are built before the localization table is loaded, such
	// as the template manifests; the reader translates each entry with _()
	// when it uses it.
	global.N_ = function (string) {
		return string;
	};

	// Some global variables are defined in cool.html, among them:
	// global.host: the host URL, with ws(s):// protocol
	// global.serviceRoot: an optional root path on the server, typically blank.

	// Setup global.webserver: the host URL, with http(s):// protocol (used to fetch files).
	if (global.webserver === undefined) {
		var protocol = global.location.protocol === 'file:' ? 'https:' : global.location.protocol;
		global.webserver = global.host.replace(/^(ws|wss):/i, protocol);
		global.webserver = global.webserver.replace(/\/*$/, ''); // Remove trailing slash.
	}

	// The latest token from the server's 'reconnecttoken:' message. Empty until the first one
	// arrives.
	global.reconnectToken = '';

	var docParams = '', wopiParams;
	var filePath = global.coolParams.get('file_path');
	global.wopiSrc = global.coolParams.get('WOPISrc');
	if (global.wopiSrc != '') {
		global.docURL = decodeURIComponent(global.wopiSrc);
		if (global.accessToken !== '') {
			wopiParams = { 'access_token': global.accessToken, 'access_token_ttl': global.accessTokenTTL, 'no_auth_header': global.noAuthHeader };
		}
		else if (global.accessHeader !== '') {
			wopiParams = { 'access_header': global.accessHeader };
		}

		if (wopiParams) {
			docParams = Object.keys(wopiParams).map(function(key) {
				return encodeURIComponent(key) + '=' + encodeURIComponent(wopiParams[key]);
			}).join('&');
		}
	} else {
		global.docURL = filePath;
	}

	// Form a valid WS URL to the host with the given path.
	global.makeWsUrl = function (path) {
		if (!global.ThisIsAnApp) {
			global.app.console.assert(global.host.startsWith('ws'), 'host is not ws: ' + global.host);
		}
		return global.host + global.serviceRoot + path;
	};

	// Form a URI from the docUrl and wopiSrc and encodes.
	// The docUrlParams, suffix, and wopiSrc are optionally hexified.
	global.routeToken = '';
	global.makeDocAndWopiSrcUrl = function (root, docUrlParams, suffix, wopiSrcParam) {
		var wopiSrc = '';
		if (global.wopiSrc != '') {
			wopiSrc = '?WOPISrc=' + encodeURIComponent(global.wopiSrc);
			if (global.routeToken != '')
				wopiSrc += '&RouteToken=' + global.routeToken;
			wopiSrc += '&compat=';
			if (wopiSrcParam && wopiSrcParam.length > 0)
				wopiSrc += '&' + wopiSrcParam;
		}
		else if (wopiSrcParam && wopiSrcParam.length > 0) {
			wopiSrc = '?' + wopiSrcParam;
		}

		suffix = suffix || '/ws';
		var encodedDocUrl = encodeURIComponent(docUrlParams) + suffix + wopiSrc;
		if (global.hexifyUrl)
			encodedDocUrl = global.hexEncode(encodedDocUrl);
		return root + encodedDocUrl + '/ws';
	};

	// Form a valid new Cool WebSocket URL from its components.
	// ws://localhost:9980/cool/ws?WOPISrc=<encoded-document-URI>[&<docParams>]
	global.makeWopiCoolWsUrl = function (root, docParams) {
		var query = '';
		if (global.wopiSrc != '') {
			query = '?WOPISrc=' + encodeURIComponent(global.wopiSrc);

			if (global.routeToken != '')
				query += '&RouteToken=' + global.routeToken;
		}

		if (docParams)
			query += (query ? '&' : '?') + docParams;

		// Empty compat slot, kept last so the slow-proxy ProxySocket can suffix
		// /<sessionId>/<command>/<serial> onto it (see ProxySocket.getEndPoint).
		query += (query ? '&' : '?') + 'compat=';

		return root + '/ws' + query;
	};

	// Form a valid WS URL to the host with the given path and
	// encode the document URL and params.
	global.makeWsUrlWopiSrc = function (path, docUrlParams, suffix, wopiSrcParam) {
		var websocketURI = global.makeWsUrl(path);
		return global.makeDocAndWopiSrcUrl(websocketURI, docUrlParams, suffix, wopiSrcParam);
	};

	// Form a valid HTTP URL to the host with the given path.
	global.makeHttpUrl = function (path) {
		global.app.console.assert(global.webserver.startsWith('http'), 'webserver is not http: ' + global.webserver);
		return global.webserver + global.serviceRoot + path;
	};

	// Form a valid HTTP URL to the host with the given path and
	// encode the document URL and params.
	global.makeHttpUrlWopiSrc = function (path, docUrlParams, suffix, wopiSrcParam) {
		var httpURI = global.makeHttpUrl(path);
		return global.makeDocAndWopiSrcUrl(httpURI, docUrlParams, suffix, wopiSrcParam);
	};

	global.makeClientVisibleArea = function() {
		// An approximation till we don't yet have CanvasTileLayer, which would properly use
		// map.getPixelBounds() and pixelsToTwips().
		const width = window.innerWidth * 15;
		const height = window.innerHeight * 15;
		return '0;0;' + width + ';' + height;
	};

	// A document starts out drawn from vector primitives when its parameter 'vector' says so.
	// Without the parameter, the experimental features draw presentations from vector
	// primitives and every other type from tiles.
	global.startsDrawnFromVectors = function (docType) {
		const vectorParameter = global.coolParams.get('vector');
		if (vectorParameter !== '') return vectorParameter === 'true';
		return !!global.enableExperimentalFeatures && docType === 'presentation';
	};

	// Encode a string to hex.
	global.hexEncode = function (string) {
		var bytes = new TextEncoder().encode(string);
		var hex = '0x';
		for (var i = 0; i < bytes.length; ++i) {
			hex += bytes[i].toString(16);
		}
		return hex;
	};

	// Decode hexified string back to plain text.
	global.hexDecode = function (hex) {
		if (hex.startsWith('0x'))
			hex = hex.substr(2);
		var bytes = new Uint8Array(hex.length / 2);
		for (var i = 0; i < bytes.length; i++) {
			bytes[i] = parseInt(hex.substr(i * 2, 2), 16);
		}
		return new TextDecoder().decode(bytes);
	};


	// Create a WebSocket to the server
	// FIXME The Android and iOS apps use the new approach, other apps should follow
	if (global.ThisIsAnApp && !global.ThisIsTheAndroidApp && !global.ThisIsTheiOSApp) {
		// FIXME Remove FakeWebSocket when the mobile apps are updated to use the new approach
		global.socket = new global.FakeWebSocket();
		global.TheFakeWebSocket = global.socket;
	} else {
		if (global.wopiSrc) {
			var websocketURI = global.makeWopiCoolWsUrl(global.makeWsUrl('/cool'), docParams);
		} else {
			// The URL may already contain a query (e.g., 'http://server.tld/foo/wopi/files/bar?desktop=baz') - then just append more params
			var docParamsPart = docParams ? (global.docURL.includes('?') ? '&' : '?') + docParams : '';
			var websocketURI = global.makeWsUrlWopiSrc('/cool/', global.docURL + docParamsPart);
		}
		try {
			global.socket = global.createWebSocket(websocketURI);
		} catch (err) {
			global.app.console.log(err);
		}
	}

	var isRandomUser = global.coolParams.get('randomUser');
	if (isRandomUser) {
		// List of languages supported in core
		var randomUserLangs = [
			'ar', 'bg', 'ca', 'cs', 'da', 'de', 'el', 'en-US',
			'en-GB', 'eo', 'es', 'eu', 'fi', 'fr', 'gl', 'he',
			'hr', 'hu', 'id', 'is', 'it', 'ja', 'ko', 'lo',
			'nb', 'nl', 'oc', 'pl', 'pt', 'pt-BR', 'sq', 'ru',
			'sk', 'sl', 'sv', 'tr', 'uk', 'vi', 'zh-CN', 'zh-TW'];
		var randomUserLang = randomUserLangs[Math.floor(Math.random() * randomUserLangs.length)];
		window.app.console.log('Randomize Settings: Set language to: ',randomUserLang);
		global.coolParams.set('lang', randomUserLang);
		global.coolParams.set('debug',true);
	}

	var lang = global.coolParams.get('lang');
	if (lang) {
		// Workaround for broken integrations vs. LOKit language fallback
		if (lang === 'en-us')
			lang = 'en-US';
		if (lang === 'en-gb')
			lang = 'en-GB';
		if (lang === 'pt-br')
			lang = 'pt-BR';
		if (lang === 'zh-cn')
			lang = 'zh-CN';
		if (lang === 'zh-tw')
			lang = 'zh-TW';
		global.langParam = encodeURIComponent(lang);
		}
	else
		global.langParam = 'en-US';
	global.langParamLocale = new Intl.Locale(global.langParam);
	global.queueMsg = [];
	if (global.ThisIsTheEmscriptenApp)
		// Temporary hack
		global.LANG = 'en-US';
	else if (global.ThisIsAnApp)
		global.LANG = lang;
	if (global.socket && global.socket.readyState !== 3) {
		global.socket.onopen = function () {
			// Note there are two socket "onopen" handlers, this one and the other in browser/src/core/Socket.js.
			// See the notes there for explanation.
			if (global.socket.readyState === 1) {
				var ProtocolVersionNumber = '0.1';
				var timestamp = encodeURIComponent(global.coolParams.get('timestamp'));
				var msg = 'load url=' + encodeURIComponent(global.docURL);

				var now0 = Date.now();
				var now1 = performance.now();
				var now2 = Date.now();
				global.socket.send('coolclient ' + ProtocolVersionNumber + ' ' + ((now0 + now2) / 2) + ' ' + now1);

				global.seedCypressAccessibilityState();
				msg += ' accessibilityState=' + global.getAccessibilityState();

				if (global.ThisIsAnApp) {
					msg += ' lang=' + global.LANG;
				} else {

					if (timestamp) {
						msg += ' timestamp=' + timestamp;
					}
					if (lang) {
						msg += ' lang=' + lang;
					}
				}

				if (global.deviceFormFactor) {
					msg += ' deviceFormFactor=' + global.deviceFormFactor;
				}
				var spellOnline = window.prefs.spellOnlineForLoad();
				if (spellOnline) {
					msg += ' spellOnline=' + spellOnline;
				}

				// Formatting marks are a Writer-only setting, so the doc type the
				// preference is stored under is known without waiting for the document.
				const formattingMarks = window.prefs.get('text.ShowFormattingMarks');
				if (formattingMarks) {
					msg += ' formattingMarks=' + formattingMarks;
				}

				const darkTheme = window.prefs.seedDarkModeDefault();
				msg += ' darkTheme=' + darkTheme;

				const darkBackground = window.prefs.getBoolean('darkBackgroundForTheme.' + (darkTheme ? 'dark' : 'light'), darkTheme);
				msg += ' darkBackground=' + darkBackground;

				// The interface is not built yet, so leave the two values the engine
				// is being given here for it to pick up.
				global.themeSentWithLoad = { theme: darkTheme, background: darkBackground };

				const focusRingColor = global.getFocusRingColor();
				if (focusRingColor) {
					msg += ' focusRingColor=' + focusRingColor;
				}

				msg += ' timezone=' + Intl.DateTimeFormat().resolvedOptions().timeZone;
				msg += ' clientvisiblearea=' + window.makeClientVisibleArea();

				// The type of the document is not known yet, so the answer is the
				// one for a presentation.
				if (global.startsDrawnFromVectors('presentation')) {
					msg += ' vectorRendering=true';
				}

				if (global.coolParams.get('welcome') === 'true') {
					msg += ' batch=true';
					showWelcomeSVG();
				}

				global.socket.send(msg);
			}
		};

		global.socket.onerror = function (event) {
			global.app.console.log(event);
		};

		global.socket.onclose = function (event) {
			global.app.console.log(event);
		};

		global.socket.onmessage = function (event) {
			if (event.data.startsWith('browsersetting:')) {
				try {
					global.prefs._initializeBrowserSetting(event.data);
				} catch (e) {
					global.app.console.error('Failed to initialize browser settings: ', e.message)
				}
			}
			if (typeof global.socket._onMessage === 'function') {
				global.socket._emptyQueue();
				global.socket._onMessage(event);
			} else {
				global.queueMsg.push(event.data);
			}
		};

		global.socket.binaryType = 'arraybuffer';

		// A remote page in an integrator's editor frame has WOPISrc in its address, so docURL is
		// set, but it has no local file yet either: main.js fires HULLO once it has one.
		const hasLocalFile = global.docURL && !window.codaRemotePage;
		if (global.ThisIsAnApp && !global.ThisIsTheEmscriptenApp && !window.starterScreen && hasLocalFile) {
			// This corresponds to the initial GET request when creating a WebSocket
			// connection and tells the app's code that it is OK to start invoking
			// TheFakeWebSocket's onmessage handler. The app code that handles this
			// special message knows the document to be edited anyway, and can send it
			// on as necessary to the Online code.
			// docURL gate: for CODA remote docs we don't yet have a local file
			// path here - the bootstrap in main.js fetches the doc via
			// /cool/collab, asks the bridge's writeRemoteDocFile slot to
			// materialise it, and only then fires HULLO + this.socket.onopen()
			// itself.
			global.postMobileMessage('HULLO');
			// A FakeWebSocket is immediately open.
			this.socket.onopen();
		}
	}

	// The state and functions of the /cool/collab/ws WebSocket.
	global.collab = {};

	// Whether the server accepted the sign-in on collab.ws and that socket has not closed
	// since.
	global.collab.signedIn = false;

	// The requests of this page that have no answer yet, by requestId, in the order sent.
	global.collab.pendingRequests = new Map();

	// Send a request that has a requestId. The request stays in collab.pendingRequests until
	// its answer arrives. It goes to the server now when the socket is signed in.
	global.collab.sendRequest = function(message) {
		global.collab.pendingRequests.set(message.requestId, message);
		if (global.collab.signedIn)
			global.collab.sendMessage(message);
	};

	// Send the requests that have no answer yet, in the order they were first sent. The server
	// keeps no request of a connection that closed.
	global.collab.resendRequests = function() {
		global.collab.pendingRequests.forEach(function(message) {
			global.collab.sendMessage(message);
		});
	};

	// Fetch file using the /cool/collab/ws WebSocket endpoint.
	// Returns a Promise that resolves to the download URL.
	// Used by WASM and CODA builds to download documents via the
	// collab endpoint.  @coolServer is the http(s):// origin of the
	// cool server, followed by its service root, when the page itself
	// lives elsewhere (CODA loads
	// cool.html from a local origin or file://); pass empty/null for
	// COWASM (where the page is hosted on the cool server, so the
	// /cool/collab/ws WS resolves correctly against the page origin).
	// When set, the resolved fetch_url and upload_url responses are
	// also rebased onto this origin if the server returns them as
	// site-absolute paths (e.g. "/cool/collab/fetch?token=...").
	global.collab.fetchFile = function(wopiSrc, accessToken, coolServer) {
		return global.collab.connect(wopiSrc, accessToken, coolServer).then(function(fileInfo) {
			return new Promise(function(resolve, reject) {

				const listener = function(msg) {
					if (msg.type === 'fetch_url' && msg.requestId === 'wasm-init') {
						clearTimeout(timeoutId);
						global.collab.removeNotificationListener(listener);
						if (msg.url) {
							var url = msg.url;
							// CollabSocketHandler returns site-absolute
							// URLs (e.g. /cool/collab/fetch?token=...).
							// When cool.html is hosted on a different
							// origin than the cool server, rebase onto
							// collab.coolServer so fetch() hits the
							// right host.
							if (url.startsWith('/') && global.collab.coolServer)
								url = global.collab.coolServer + url;
							global.app.console.log('Collab fetch URL: ' + url);
							// The version in storage that the uploads of this page replace:
							global.collab.lastModifiedTime = msg.lastModifiedTime;
							resolve({url: url, filename: msg.filename, fileInfo: fileInfo});
						} else {
							global.collab.ws.close();
							reject(new Error('Collab fetch response missing URL'));
						}
					} else if (msg.type === 'fetch_error') {
						clearTimeout(timeoutId);
						global.collab.removeNotificationListener(listener);
						global.collab.ws.close();
						const error = new Error('Collab fetch error: ' + (msg.error || 'Unknown error'));
						error.cleanExport = msg.cleanExport;
						reject(error);
					}
				};

				const onTimeout = function() {
					global.collab.removeNotificationListener(listener);
					global.collab.pendingRequests.delete('wasm-init');
					if (global.collab.ws)
						global.collab.ws.close();
					reject(new Error('Collab fetch timeout'));
				};

				const timeoutId = setTimeout(onTimeout, 30000);
				global.collab.addNotificationListener(listener);

				// Request file contents
				global.collab.sendRequest({
					type: 'fetch',
					stream: 'contents',
					requestId: 'wasm-init'
				});
			});
		});
	};

	// Ask for one fetch stream on the open /cool/collab/ws WebSocket. request is the fetch
	// message without its type and its requestId. Returns a Promise that resolves to the
	// download URL. The WebSocket stays open.
	global.collab.streamRequestCount = 0;
	global.collab.fetchStream = function(request) {
		return new Promise(function(resolve, reject) {
			if (!global.collab.ws || global.collab.ws.readyState !== WebSocket.OPEN) {
				reject(new Error('Collab connection is not open'));
				return;
			}

			const requestId = 'stream-' + (++global.collab.streamRequestCount);
			const listener = function(msg) {
				if (msg.requestId !== requestId ||
				    (msg.type !== 'fetch_url' && msg.type !== 'fetch_error'))
					return;

				clearTimeout(timeoutId);
				global.collab.removeNotificationListener(listener);
				if (msg.type === 'fetch_url' && msg.url) {
					let url = msg.url;
					if (url.startsWith('/') && global.collab.coolServer)
						url = global.collab.coolServer + url;
					resolve(url);
				} else {
					reject(new Error('Collab fetch error: ' + (msg.error || 'Unknown error')));
				}
			};

			const timeoutId = setTimeout(function() {
				global.collab.removeNotificationListener(listener);
				global.collab.pendingRequests.delete(requestId);
				reject(new Error('Collab fetch timeout'));
			}, 30000);
			global.collab.addNotificationListener(listener);

			global.collab.sendRequest(Object.assign(
				{}, request, { type: 'fetch', requestId: requestId }));
		});
	};

	// The /cool/collab protocol number that this client speaks (see wsd/protocol.txt):
	global.collab.protocol = 1;

	// Open the /cool/collab/ws WebSocket and sign in with accessToken.
	// The arguments are as for collab.fetchFile above.
	// It resolves with the file properties that coolwsd sends with authenticated.
	global.collab.connect = function(wopiSrc, accessToken, coolServer) {
		global.collab.signedIn = false;
		// Stash for collab.uploadFile so it can rebase upload_url
		// against the same cool server (whose paths start below its service root, which
		// COWASM's page, served by that server, has in global.serviceRoot).  Cleared on
		// socket close.
		global.collab.coolServer = coolServer || global.serviceRoot || '';
		const protocol = '&protocol=' + global.collab.protocol;
		return new Promise(function(resolve, reject) {
			var wsUrl;
			if (coolServer) {
				wsUrl = coolServer.replace(/^https?:/, function(s) {
					return s === 'https:' ? 'wss:' : 'ws:';
				}) + '/cool/collab/ws?WOPISrc=' + encodeURIComponent(wopiSrc)
					+ protocol;
			} else {
				var wsProtocol = global.location.protocol === 'https:' ? 'wss:' : 'ws:';
				wsUrl = wsProtocol + '//' + global.location.host +
					global.serviceRoot + '/cool/collab/ws?WOPISrc='
					+ encodeURIComponent(wopiSrc) + protocol;
			}

			global.app.console.log('Connecting to collab endpoint: ' + wsUrl);

			try {
				global.collab.ws = new WebSocket(wsUrl);
			} catch (err) {
				reject(new Error('Failed to create WebSocket: ' + err.message));
				return;
			}

			var timeoutId = setTimeout(function() {
				if (global.collab.ws.readyState !== WebSocket.CLOSED) {
					global.collab.ws.close();
				}
				reject(new Error('Collab fetch timeout'));
			}, 30000); // 30 second timeout

			global.collab.ws.onopen = function() {
				global.app.console.log('Collab WebSocket connected, sending access_token');
				global.collab.ws.send('access_token ' + accessToken);
			};

			global.collab.ws.onmessage = function(event) {
				var data = event.data;
				global.app.console.log('Collab message received: ' + data.substring(0, 100));

				try {
					var msg = JSON.parse(data);

					if (msg.type === 'authenticated') {
						clearTimeout(timeoutId);

						// A server that speaks another protocol than this
						// client is the older one (a newer server speaks
						// this client's protocol):
						if (msg.protocol !== global.collab.protocol) {
							global.collab.ws.close();
							const error = new Error(
								'Collab error: the server speaks protocol ' + msg.protocol);
							error.tooOld = 'server';
							reject(error);
							return;
						}

						global.collab.signedIn = true;
						// Switch to notification handler for ongoing messages
						global.collab.ws.onmessage = global.collab.notificationHandler;
						global.collab.ws.onerror = function() {
							global.app.console.log('Collab notification WebSocket error');
						};
						const ws = global.collab.ws;
						ws.onclose = function() {
							global.app.console.log('Collab notification WebSocket closed');
							// Only the current socket can drop.
							if (global.collab.ws === ws)
								collabDropped();
						};
						resolve(msg.fileInfo);
					} else if (msg.type === 'error') {
						clearTimeout(timeoutId);
						global.collab.ws.close();
						reject(new Error('Collab error: ' + (msg.message || msg.error || 'Unknown error')));
					} else {
						// Dispatch other messages (user_list, user_joined,
						// user_left, editing_started) through the
						// notification handler even before sign-in
						// finishes, so they are not lost.
						global.collab.notificationHandler(event);
					}
				} catch (e) {
					// Not JSON, might be a text message
					if (data.startsWith('error:')) {
						clearTimeout(timeoutId);
						global.collab.ws.close();
						const error = new Error('Collab error: ' + data);
						// The server refuses a client whose protocol is
						// too old for it (perhaps with further fields
						// after the kind):
						const refusal =
							'error: cmd=collab kind=badprotocolversion';
						if (data === refusal
							|| data.startsWith(refusal + ' ')) {
							error.tooOld = 'client';
						}
						reject(error);
					}
				}
			};

			global.collab.ws.onerror = function() {
				clearTimeout(timeoutId);
				reject(new Error('Collab WebSocket error'));
			};

			global.collab.ws.onclose = function() {
				clearTimeout(timeoutId);
				reject(new Error('Collab WebSocket closed before authentication'));
			};
		});
	};

	// The signed-in connection is gone, without a leave by the page.
	function collabDropped() {
		global.collab.ws = null;
		global.collab.signedIn = false;
		global.collab.coolServer = '';
		if (global.collab.onDisconnect)
			global.collab.onDisconnect();
	}

	// No close reaches the page when its network goes away or its computer sleeps, so the page
	// closes the signed-in socket itself, without a bye. A sign-in that runs ends by itself.
	global.collab.dropSilentConnection = function() {
		if (!global.collab.signedIn)
			return;

		const ws = global.collab.ws;
		collabDropped();
		try { ws.close(); }
		catch (e) { /* already closed */ }
	};

	// The time of the last sleep check, from Date.now.
	global.collab.lastSleepCheck = Date.now();

	// A computer that sleeps runs no timer, so a gap of over 90 s between two checks means that
	// it slept. Returns whether it slept since the previous check.
	global.collab.sleptSinceLastCheck = function() {
		const now = Date.now();
		const slept = now - global.collab.lastSleepCheck > 90 * 1000;
		global.collab.lastSleepCheck = now;
		return slept;
	};

	// The close of the server can be lost while the computer sleeps, so after a sleep a page
	// that reconnects closes its connection, which starts the reconnect. The time of the check
	// updates on every page, so a page that gets its remote document later starts from a recent
	// check.
	global.collab.checkForSleep = function() {
		if (global.collab.sleptSinceLastCheck() && global._codaRemoteInfo)
			global.collab.dropSilentConnection();
	};

	// Upload a file using the /cool/collab/ws WebSocket endpoint (token-based).
	// Used by WASM builds for saving documents back to the WOPI host.
	//
	// Reuses the existing main collab socket (global.collab.ws) rather than
	// opening a transient one.  A short-lived socket gets added to the
	// broker's handler list on connect and removed on close, producing
	// spurious user_joined/user_left notifications that confuse peers.
	global.collab.uploadFile = function(fileBytes, force) {
		return new Promise(function(resolve, reject) {
			var ws = global.collab.ws;
			if (!ws || ws.readyState !== WebSocket.OPEN) {
				reject(new Error('Collab WebSocket not open'));
				return;
			}

			var listener;
			var timeoutId = setTimeout(function() {
				global.collab.removeNotificationListener(listener);
				global.collab.pendingRequests.delete('wasm-save');
				reject(new Error('Collab upload timeout'));
			}, 30000);

			listener = function(msg) {
				if (msg.requestId !== 'wasm-save')
					return;

				if (msg.type === 'upload_url') {
					clearTimeout(timeoutId);
					global.collab.removeNotificationListener(listener);
					if (!msg.url) {
						reject(new Error('Collab upload response missing URL'));
						return;
					}
					var url = msg.url;
					// Site-absolute upload_url from CollabSocketHandler;
					// rebase if cool.html lives on a different origin
					// than the cool server (CODA case).  See the parallel
					// rebase for fetch_url in collab.fetchFile above.
					if (url.startsWith('/') && global.collab.coolServer)
						url = global.collab.coolServer + url;
					global.app.console.log('Collab upload URL: ' + url);
					fetch(url, {
						method: 'POST',
						body: fileBytes,
						headers: { 'Content-Type': 'application/octet-stream' }
					}).then(function(response) {
						if (response.ok) return response.text();
						const error = new Error('Upload failed with status '
							+ response.status);
						error.status = response.status;
						throw error;
					}).then((text) => {
						// WOPI does not require a body in the response to a PutFile.
						let result = null;
						try {
							result = JSON.parse(text);
						} catch (e) {
							global.app.console.log('Collab upload: the response is not JSON');
						}

						global.collab.lastModifiedTime = result && result.LastModifiedTime;
						return result;
					}).then(resolve).catch(reject);
				} else if (msg.type === 'upload_error') {
					clearTimeout(timeoutId);
					global.collab.removeNotificationListener(listener);
					reject(new Error('Collab upload error: '
						+ (msg.error || 'Unknown error')));
				}
			};
			global.collab.addNotificationListener(listener);

			// Storage refuses this upload (409) if the file in storage is no longer the version that
			// the client has, and takes it unchecked when forced (by Overwrite, or for a host that
			// gives no versions):
			const lastModifiedTime = force ? undefined : global.collab.lastModifiedTime;
			global.collab.sendRequest({
				type: 'upload',
				stream: 'contents',
				requestId: 'wasm-save',
				lastModifiedTime: lastModifiedTime,
				force: lastModifiedTime ? undefined : true
			});
		});
	};

	// A new access token from the integrator replaces the one of the connection, for the uploads
	// that follow (once the server has checked it) and for a reconnect:
	global.collab.renewAccessToken = (token) => {
		// The page keeps the token URI-encoded, as it has the first one:
		const encoded = encodeURIComponent(token);
		if (window._codaRemoteInfo) {
			window._codaRemoteInfo.accessToken = encoded;
		}
		if (global.ThisIsTheEmscriptenApp) {
			window.accessToken = encoded;
		}

		const ws = global.collab.ws;
		if (ws && ws.readyState === WebSocket.OPEN) {
			ws.send(JSON.stringify({type: 'access_token', token: encoded}));
		}
	};

	// Track other collab users known via the collab WebSocket.
	// Each entry: {id: string, name: string, connection: string}
	global.collab.users = [];

	// Handler for ongoing collab WebSocket notifications.
	// Dispatches to registered callbacks.
	global.collab.notificationCallbacks = [];
	global.collab.notificationHandler = function(event) {
		var data = event.data;
		try {
			var msg = JSON.parse(data);
		} catch (e) {
			return;
		}

		// Rebase the avatar URL the cool server's CollabBroker
		// emits (CollabBroker.cpp's appendUserJson rewrites WOPI
		// avatar URLs to a server-hosted /cool/collab/avatar?...
		// proxy, but as a site-absolute path).  Works as-is when
		// cool.html is hosted on the cool server itself (COWASM),
		// but for CODA (page on file://) the relative URL would
		// resolve against the page's origin and 404, so prepend
		// collab.coolServer when set.  Applies to every
		// user-bearing message shape the broker emits.
		var rebaseAvatar = function(user) {
			if (user && typeof user.avatar === 'string'
				&& user.avatar.startsWith('/')
				&& global.collab.coolServer) {
				user.avatar = global.collab.coolServer + user.avatar;
			}
		};
		if (msg.user) {
			rebaseAvatar(msg.user);
		}
		if (Array.isArray(msg.users)) {
			for (var u = 0; u < msg.users.length; u++)
				rebaseAvatar(msg.users[u]);
		}

		if (msg.type === 'fetch_url' || msg.type === 'fetch_error'
			|| msg.type === 'upload_url' || msg.type === 'upload_error') {
			global.collab.pendingRequests.delete(msg.requestId);
		}

		if (msg.type === 'user_list' && Array.isArray(msg.users)) {
			global.collab.users = msg.users;
			global.collab.editingActive = !!msg.editingActive;
		} else if (msg.type === 'user_joined' && msg.user) {
			global.collab.users.push(msg.user);
		} else if (msg.type === 'user_left' && msg.user) {
			global.collab.users = global.collab.users.filter(function(u) {
				return u.connection !== msg.user.connection;
			});
		} else if (msg.type === 'editing_started') {
			global.collab.editingActive = true;
		} else if (msg.type === 'editing_stopped') {
			global.collab.editingActive = false;
		}

		for (var i = 0; i < global.collab.notificationCallbacks.length; i++) {
			global.collab.notificationCallbacks[i](msg);
		}
	};

	// Register a callback for collab notifications.
	global.collab.addNotificationListener = function(callback) {
		global.collab.notificationCallbacks.push(callback);
	};

	global.collab.removeNotificationListener = function(callback) {
		global.collab.notificationCallbacks =
			global.collab.notificationCallbacks.filter(
				function(c) { return c !== callback; });
	};

	// Send a message on the collab WebSocket (if open).
	global.collab.sendMessage = function(msg) {
		if (global.collab.ws && global.collab.ws.readyState === WebSocket.OPEN) {
			global.collab.ws.send(typeof msg === 'string' ? msg : JSON.stringify(msg));
		}
	};

	// Send bye on the collab WS and close it. The broker then reclaims itself
	// at once, rather than waiting out its grace period for a reconnect.
	global.collab.leave = function() {
		global.collab.left = true;
		global.collab.signedIn = false;
		global.collab.pendingRequests.clear();
		if (!global.collab.ws)
			return;

		if (global.collab.ws.readyState === WebSocket.OPEN) {
			try { global.collab.ws.send('{"type":"bye"}'); }
			catch (e) { /* already closed */ }
		}
		try { global.collab.ws.close(); }
		catch (e) { /* already closed */ }
		global.collab.ws = null;
	};

	function detachFromNativeApp() {
		// From here on the page acts as a plain browser client.
		window.postMobileMessage = function() {};
		window.postMobileCall = function() {};
		window.ThisIsAnApp = false;
		window.ThisIsTheEmscriptenApp = false;
		window.ThisIsTheQtApp = false;
	}

	function dropFakeSocket() {
		// CODA-only: drop the bridge's FakeWebSocket so
		// app.socket.connect below can take over cleanly with the
		// real one.  Skipped in COWASM because wasm/wasmapp.cpp's
		// send2JS keeps pushing tile/status messages via
		// MAIN_THREAD_EM_ASM(globalThis.TheFakeWebSocket.onmessage(...))
		// for a brief window after the swap; nulling it out from JS
		// would land those calls on null and a stale error: message
		// caught in flight could fire AlertDialog's
		// "server encountered..." popup.  Leaving the COWASM
		// FakeWebSocket alive is harmless: app.socket.connect detaches
		// the old onerror/onclose handlers, and there's no real
		// underlying socket to leak.
		if (window.bridge && window.TheFakeWebSocket) {
			try { window.TheFakeWebSocket.close(); }
			catch (e) { /* already closed */ }
			window.TheFakeWebSocket = null;
		}
	}

	// The /cool/ws address of a CODA page, which also points the page at the COOL server.
	function codaServerSocketUrl(ri) {
		// CODA: target ri.coolServer with access_token as a
		// top-level URL parameter (rather than encoded inside
		// the WOPISrc value), because the cool-server's WOPI-
		// token cross-origin upgrade bypass keys on
		// RequestDetails::getParamByName, which only sees top-
		// level params.  Overwrite map.options.doc, which was
		// the local temp-file path during local-edit mode, with
		// the integrator's WOPI URL.
		global.app.map.options.doc = ri.wopiSrc;
		global.app.map.options.docParams = {
			access_token: ri.accessToken,
			access_token_ttl: '0',
			permission: 'edit',
		};
		global.app.map.options.wopi = true;
		global.app.map.options.wopiSrc = ri.wopiSrc;
		window.wopiSrc = ri.wopiSrc;

		var coolWsScheme = ri.coolServer.startsWith('https:')
			? 'wss:' : 'ws:';
		var coolHost = ri.coolServer.replace(/^https?:/, '');

		var wsURI = coolWsScheme + coolHost + '/cool/ws?WOPISrc='
			+ encodeURIComponent(ri.wopiSrc)
			+ '&access_token='
			+ encodeURIComponent(ri.accessToken)
			+ '&access_token_ttl=0&permission=edit&compat=/ws';

		// Repoint global.host (and the derived global.webserver) at the COOL server
		// so subsequent Socket.ts reconnects via getWebSocketBaseURI build their
		// URLs there. Until then, global.host names the page's file:// address.
		global.host = coolWsScheme + coolHost;
		global.webserver = ri.coolServer.replace(/\/*$/, ''); // Remove trailing slash.

		// Static asset URLs, icons included, carry the server's version hash between
		// /browser/ and the asset path, and the server only maps such a path onto its dist
		// directory when that segment is present.
		var versionMatch = (ri.coolPath || '').match(/\/browser\/([0-9a-f]+)\//);
		global.versionPath = versionMatch ? versionMatch[1] : 'dist';

		return wsURI;
	}

	// The /cool/ws address of a COWASM page, which also adds the token to the document's parameters.
	function wasmServerSocketUrl() {
		// COWASM: cool.html is hosted on the cool server, so a
		// same-origin upgrade against location.host is fine.
		// Embed access_token inside the WOPISrc value (the
		// historical form; same-origin doesn't trigger the
		// cross-origin bypass that would require top-level
		// params instead).
		if (window.accessToken) {
			global.app.map.options.docParams['access_token'] =
				window.accessToken;
			global.app.map.options.docParams['access_token_ttl'] =
				window.accessTokenTTL || '0';
		}

		global.app.map.options.docParams['permission'] = 'edit';

		var loc = window.location;
		var pageWsScheme = loc.protocol === 'https:'
			? 'wss://' : 'ws://';

		var docUrl = global.app.map.options.doc;
		var sep = docUrl.includes('?') ? '&' : '?';
		var paramStr = Object.keys(global.app.map.options.docParams)
			.map(function(k) {
				return encodeURIComponent(k) + '='
					+ encodeURIComponent(
						global.app.map.options.docParams[k]);
			}).join('&');

		return pageWsScheme + loc.host + '/cool/ws?WOPISrc='
			+ encodeURIComponent(docUrl + sep + paramStr)
			+ '&compat=/ws';
	}

	// Switch from local (WASM or LOKit-via-Bridge) editing to traditional
	// server-based collaborative editing without reloading cool.html (except in an editor frame
	// whose app shows the server's own editor instead):
	// tear down the local-edit plumbing, then point app.socket at a real
	// /cool/ws on the cool server.  Covers both COWASM (page hosted on
	// the cool server itself) and CODA (page hosted on file://, with the
	// per-document WOPI params published on window._codaRemoteInfo by the
	// platform-specific bootstrap in main.js; currently the QtApp
	// branch).
	global.switchToServerMode = function() {
		// CODA-only: clear save tracking on the native side before we
		// mute postMobileMessage below.  saveCompleted() is a direct
		// QWebChannel-slot-style call (or each platform's equivalent),
		// so it survives the mute regardless, but keep it adjacent to
		// the rest of the bridge-side teardown.  Otherwise the
		// deferred-close path can hang on _saveInFlight=true forever
		// if a save-and-switch fired SAVESTARTED first.
		if (window.bridge && window.bridge.saveCompleted)
			window.bridge.saveCompleted();

		global.collab.leave();
		global.collab.switchedToServer = true;

		// CODA-only: ask the bridge to drop its FakeSocket-to-in-
		// process-kit pipe.  postMobileMessage must still be live at
		// this point; muted below.  In COWASM postMobileMessage routes
		// to the Emscripten module which has no handler for this
		// message, so guarding on window.bridge avoids the no-op
		// round-trip.
		if (window.bridge)
			window.postMobileMessage('switchToServerMode');

		detachFromNativeApp();
		dropFakeSocket();

		// An editor frame shows the server's own editor for the document, where the app can
		// do that (as CODA's page and /cool/ws can come from different versions):
		if (window.bridge && window.bridge.useServerEditor) {
			window.bridge.useServerEditor('switch');
			return;
		}

		// Build the /cool/ws URL.  Two flavours depending on whether
		// cool.html itself lives on the cool server (COWASM) or on a
		// different origin (CODA: file://).  _codaRemoteInfo, set by
		// main.js's CODA bootstrap from the bridge's getRemoteInfo
		// slot (currently the QtApp branch via Bridge::getRemoteInfo),
		// is the CODA signal.
		var ri = window._codaRemoteInfo;
		var wsURI = ri ? codaServerSocketUrl(ri) : wasmServerSocketUrl();

		global.app.console.log('Switching to server mode: ' + wsURI);
		var ws = new WebSocket(wsURI);
		global.app.socket.connect(ws);
	};

	function handleViewportChange() {
		const visualViewport = window.visualViewport;

		// --viewport-bottom-inset is the height of the part of the layout viewport that
		// lies below the visual viewport (the area covered by the on-screen keyboard).
		const bottomInset = Math.max(0,
			document.documentElement.clientHeight
			- visualViewport.offsetTop - visualViewport.height);

		window.scroll(0, 0);
		document.body.style.height = visualViewport.height + 'px';
		document.documentElement.style.setProperty(
			'--viewport-bottom-inset', bottomInset + 'px');
	}

	if (window.visualViewport !== undefined) {
		window.visualViewport.addEventListener('scroll', handleViewportChange);
		window.visualViewport.addEventListener('resize', handleViewportChange);
	}
}(window));
