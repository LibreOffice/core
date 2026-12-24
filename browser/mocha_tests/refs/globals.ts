/* -*- js-indent-level: 8 -*- */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

// In Node (mocha) there is no browser `window`. Many source files assign
// to `window.*` at top level (e.g. `window.app.a11yValidator = ...`).
// Aliasing `window` to `globalThis` makes those assignments land on the
// same object as bare `app`, `L`, etc., so the whole source tree can be
// loaded without a browser DOM.
(globalThis as any).window = globalThis;

// docstatefunctions.js calls `window.addEventListener('load', ...)` at
// module load time, before any test wires up jsdom. Provide a no-op so
// the call does not throw; tests that need real DOM events overwrite
// `global.window` later via initializeJSDOM.
(globalThis as any).addEventListener = () => {};

// gettext translation shim. In the browser `_` is provided by l10n.js
// (and `_` resolves to the identity on untranslated strings).
(globalThis as any)._ = (s: string) => s;

// gettext plural function. In the browser js/plural.js puts _n on the window,
// which is the global object there. Here the window is a jsdom one instead,
// so the global _n passes each call on to the one js/plural.js puts there.
(globalThis as any)._n = (singular: string, plural: string, count: number) =>
	(globalThis.window as any)._n(singular, plural, count);

// Leaflet's `L` namespace is a script-loaded global in the browser. Source
// files run mixin calls (L.Map.include, L.Handler.extend, ...) at module
// load time, so we need enough of a stub for those to be no-ops. extend()
// returns an empty class so `L.Foo.Settings = L.Handler.extend({...})`
// evaluates to a usable constructor.
const noopClass: any = function () {};
noopClass.extend = () => noopClass;
noopClass.include = () => {};
noopClass.mergeOptions = () => {};
noopClass.addInitHook = () => {};

(globalThis as any).L = {
	LOUtil: {},
	Map: noopClass,
	Handler: noopClass,
	Control: noopClass,
	Class: noopClass,
	Layer: noopClass,
	Evented: noopClass,
	control: {},
};

// DOMPurify is loaded via <script> tag in the browser; source files call
// DOMPurify.addHook(...) at module load time. Stub it so source
// concatenation doesn't blow up under Node.
(globalThis as any).DOMPurify = {
	addHook() {},
	sanitize(s: string) {
		return s;
	},
};

(globalThis as any).app = {
	CSections: { Scroll: { name: 'scroll' } },
	roundedDpiScale: 1,
	canvasSize: null,
	definitions: {},
	dpiScale: 1,
	twipsToPixels: 1 / 15,
	pixelsToTwips: 15,
	sectionContainer: {},
	socket: {},
	// Loader-time stubs: source files touch these at module-load time.
	// In the browser, js/global.js + setLogging(true) populate app.console
	// with real console wrappers (assert, error, warn, ...). app.events is
	// a DocEvents instance with on/off/fire/emit. Mirror just enough of
	// that so source concatenation doesn't blow up under Node.
	console: console,
	events: { on() {}, off() {}, fire() {}, emit() {} },
	// docstatefunctions.js attaches functions to app.calc / app.impress at
	// module-load time (e.g. `app.calc.isRTL = function () {...}`), so the
	// sub-objects must already exist. In the browser these are created in
	// docstate.ts; we mirror the bare structure here.
	//
	// docstate.ts reassigns `window.app` to a brand-new object, but that
	// only updates the jsdom window's property — `globalThis.app` keeps
	// pointing at this stub. The `load` event listener registered in
	// docstatefunctions.js runs in Node scope where bare `app` resolves to
	// `globalThis.app`, so the stub also needs `file`, `tile`, `map`, and
	// `following` populated well enough for the load callback and the
	// RAF helpers (app.enterRAF / app.exitRAF) not to throw.
	calc: {
		cellCursor: {
			address: null,
			visible: false,
			rectangle: null,
		},
	},
	impress: {},
	file: {
		textCursor: {
			visible: false,
			rectangle: null,
		},
	},
	tile: {
		size: null,
	},
	// `app.enterRAF`/`app.exitRAF` in docstatefunctions.js dereference
	// `app.map._debug` without a null check on `map`, and SheetGeometry
	// calls `app.map.fire(...)` after guarding only on `app.map`. Give
	// `map` no-op event methods so neither site throws when RAF fires
	// during tests. Tests that exercise map behavior (ViewLayout) still
	// overwrite `app.map` with a richer fixture.
	map: { fire() {}, on() {}, off() {}, emit() {}, _debug: null },
	following: {
		mode: 'none',
		viewId: -1,
	},
	// The ruler slots are read on every scroll. In the browser docstate.ts
	// creates them and HRuler / VRuler put themselves in; no ruler is built
	// in these tests, so both stay empty.
	UI: {
		language: {
			fromURL: null,
			fromBrowser: 'en-US',
			notebookbarAccessibility: null,
		},
		horizontalRuler: null,
		verticalRuler: null,
	},
};

function documentPageDist(): string {
	const path = require('path');
	return process.env.COOL_DIST_DIR || path.join(__dirname, '..', '..', 'dist');
}

globalThis.window = (function () {
	const jsdom = require('jsdom');
	const shortcuts = require('fs').readFileSync(
		require('path').join(documentPageDist(), 'src', 'unoshortcuts.json'),
		'utf8',
	);
	const dom = new jsdom.JSDOM(
		'<html><body><div id="document-container"></div>' +
			`<script type="application/json" id="init-uno-shortcuts">${shortcuts}</script>` +
			'</body></html>',
		{ pretendToBeVisual: true },
	);
	return dom.window;
})();

globalThis.document = globalThis.window.document;

// jsdom keeps these on its own window, and the bundled sources name them bare.
(globalThis as any).Element = (globalThis.window as any).Element;
(globalThis as any).HTMLElement = (globalThis.window as any).HTMLElement;
(globalThis as any).Node = (globalThis.window as any).Node;
// jsdom has no CSS object. CSS.escape puts a backslash before each character that is not
// allowed in an identifier, and writes a leading digit as a code point.
(globalThis as any).CSS = (globalThis.window as any).CSS || {
	escape: (value: string) =>
		String(value)
			.replace(/[^a-zA-Z0-9_\u00a0-\uffff-]/g, '\\$&')
			.replace(
				/^(-?)([0-9])/,
				(match, dash, digit) => dash + '\\3' + digit + ' ',
			),
};
(globalThis as any).DocumentFragment = (
	globalThis.window as any
).DocumentFragment;
(globalThis as any).MutationObserver = (
	globalThis.window as any
).MutationObserver;
// Node has its own Event, and jsdom only dispatches its own.
(globalThis as any).Event = (globalThis.window as any).Event;

// src/UNO/Key.js sets window.UNOKey, and the sources read it as a bare name.
Object.defineProperty(globalThis, 'UNOKey', {
	get: () => (globalThis.window as any).UNOKey,
});

(globalThis.window as any).app = (globalThis as any).app;

(globalThis as any).L = {
	Browser: {
		any3d: true,
		cypressTest: false,
		mac: false,
		win: false,
		lang: 'en',
	},
	LOUtil: {},
	Map: {
		// The objects passed to include, in the order they were passed.
		included: [] as any[],
		include(input: any) {
			(globalThis as any).L.Map.included.push(input);
		},
		mergeOptions(input: any) {},
		addInitHook(i1: any, i2: any, i3: any) {},
	},
	Handler: {
		extend(input: any) {},
	},

	Control: class _Control {},

	control: {},
};

globalThis.window.L = (globalThis as any).L;

// Feature flag detection, Mocha supports no features since as there's no way to know which ones should be supported...
// ...I considered supporting all features, but this creates weird situations where, say, we're considered to be on a Mac and a Linux device so get keyboard shortcuts broken
// ...we do still support Platform.ALL, since as this can be used to skip feature detection in some cases
(globalThis as any).detect = (a: any, _?: any) => !!a;
(globalThis.window as any).detect = (globalThis as any).detect;

// ...we also need to be able to access any window.features or window.Platform properties, but them all being `undefined` is fine
(globalThis as any).features = {};
(globalThis.window as any).features = {};
(globalThis as any).Platform = { ALL: 1 };
(globalThis.window as any).Platform = { ALL: 1 };

// Old-style Leaflet factory inheritance: `window.L.Control.Foo = window.L.Control.extend({...})`
// creates a subclass whose prototype is the given methods/properties object. The Handler stub
// above already has a (no-op) `extend`; Control's stub class doesn't, so give it a real minimal
// one - some source files (e.g. Control.Notebookbar.js) still use this pattern rather than an ES
// `class ... extends`. Deliberately minimal: no `options`/`statics`/`includes` merging, since
// nothing loaded into this test bundle so far uses those.
(globalThis as any).L.Control.extend = function (this: any, props: any) {
	const Parent = this;
	function Sub(this: any, ...args: any[]) {
		if (this.initialize) this.initialize.apply(this, args);
	}
	Sub.prototype = Object.create(Parent.prototype);
	Object.assign(Sub.prototype, props);
	Sub.prototype.constructor = Sub;
	(Sub as any).extend = Parent.extend;
	return Sub;
};

// Leaflet's Class.initialize stores the constructor options on the instance, over the defaults the
// prototype holds. JSDialog and the sidebars read their settings from there.
(globalThis as any).L.Control.prototype.initialize = function (
	this: any,
	options: any,
) {
	(globalThis as any).L.setOptions(this, options);
};

// jQuery is bound to the jsdom window, so it finds what the tests put in the page. The module
// binds itself when a document exists at load time, and returns a factory for a window otherwise.
const jqueryModule = require('jquery');
(globalThis as any).$ = (globalThis as any).jQuery =
	jqueryModule.fn ? jqueryModule : jqueryModule(globalThis.window);
(globalThis.window as any).$ = (globalThis.window as any).jQuery = (
	globalThis as any
).$;

// The browser builds window.mode in js/global.js. This one is a desktop browser.
(globalThis.window as any).mode = {
	isChromebook: () => false,
	desktopView: () => true,
	isMobile: () => false,
	tabletView: () => false,
	phoneView: () => false,
	isInteractivePreview: () => false,
	isCODesktop: () => false,
};

// The browser builds window.touch in js/global.js. Here every event comes from a mouse.
(globalThis.window as any).touch = {
	isTouchEvent: () => false,
	touchOnly: (handler: any) => () => {},
	mouseOnly: (handler: any) => handler,
	hasPrimaryTouchscreen: () => false,
	hasAnyTouchscreen: () => false,
};

// The preferences live in memory only. reset() empties them.
(globalThis.window as any).prefs = {
	_values: {} as { [key: string]: string },
	canPersist: false,
	get(key: string, defaultValue?: any) {
		return key in this._values ? this._values[key] : defaultValue;
	},
	set(key: string, value: any) {
		this._values[key] = String(value);
	},
	getBoolean(key: string, defaultValue = false) {
		const value = String(this.get(key, '')).toLowerCase();
		if (value === 'true') return true;
		if (value === 'false') return false;
		return defaultValue;
	},
	remove(key: string) {
		delete this._values[key];
	},
	_getUIDefault(key: string, defaultValue?: any) {
		return defaultValue;
	},
	reset() {
		this._values = {};
	},
};

// jsdom has no element scrolling and no innerText. innerText reads and writes the text content.
const jsdomElement = (globalThis.window as any).HTMLElement.prototype;
if (!jsdomElement.scrollTo) jsdomElement.scrollTo = function () {};
if (!('innerText' in jsdomElement))
	Object.defineProperty(jsdomElement, 'innerText', {
		get() {
			return this.textContent;
		},
		set(value: string) {
			this.textContent = value;
		},
		configurable: true,
	});

// jsdom has no checkVisibility. An element in the page counts as visible.
if (!jsdomElement.checkVisibility)
	jsdomElement.checkVisibility = function () {
		return this.isConnected;
	};

// jsdom has no layout, so scrolling an element into view does nothing.
if (!jsdomElement.scrollIntoView) jsdomElement.scrollIntoView = function () {};

// jsdom implements no DOMRect.
(globalThis as any).DOMRect = class _DOMRect {
	x = 0;
	y = 0;
	width = 0;
	height = 0;

	constructor(x = 0, y = 0, width = 0, height = 0) {
		this.x = x;
		this.y = y;
		this.width = width;
		this.height = height;
	}

	get left() {
		return this.x;
	}
	get top() {
		return this.y;
	}
	get right() {
		return this.x + this.width;
	}
	get bottom() {
		return this.y + this.height;
	}
};

globalThis._ = (input: string) => input;
(globalThis.ResizeObserver as any) = class _ResizeObserver {
	constructor(firer: () => void) {}
	observe(container: HTMLElement) {}
};
globalThis.JSDialog = {};

(globalThis as any).DOMPurify = require('dompurify');
(globalThis as any).glMatrix = require('gl-matrix');

String.locale = 'en';
globalThis._UNO = function (i1: string, i2: string) {
	return i2;
};
globalThis.SlideShow = {};
(globalThis.window as any).getBorderStyleUNOCommand = () => {};

var nodeassert = require('assert').strict;
var jsdom = require('jsdom');
