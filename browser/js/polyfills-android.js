/* -*- js-indent-level: 8; fill-column: 100 -*- */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

/* global cssHasPseudo */

// The Android app runs in the system WebView, which devices without Google services never
// update. Fill in what the browser code uses and such a WebView may lack. Each polyfill is
// installed only where the feature is missing, so up-to-date WebViews are not affected.
(function () {
	// structuredClone() is new in Chromium 98. The browser code clones plain data with it:
	// JSON-like objects, arrays and numbers. Objects of classes become plain objects, as with
	// the real one.
	if (typeof window.structuredClone !== 'function') {
		const dataCloneError = function () {
			return new DOMException(
				'The object could not be cloned.',
				'DataCloneError',
			);
		};

		const cloneValue = function (value, seen) {
			if (typeof value === 'function' || typeof value === 'symbol')
				throw dataCloneError();
			if (value === null || typeof value !== 'object') return value;
			if (value instanceof Node) throw dataCloneError();
			if (seen.has(value)) return seen.get(value);

			let copy;
			if (value instanceof Date) copy = new Date(value.getTime());
			else if (value instanceof RegExp)
				copy = new RegExp(value.source, value.flags);
			else if (value instanceof ArrayBuffer) copy = value.slice(0);
			else if (value instanceof DataView)
				copy = new DataView(
					value.buffer.slice(0),
					value.byteOffset,
					value.byteLength,
				);
			else if (ArrayBuffer.isView(value)) copy = value.slice();
			else if (value instanceof Map) {
				copy = new Map();
				seen.set(value, copy);
				value.forEach(function (item, key) {
					copy.set(cloneValue(key, seen), cloneValue(item, seen));
				});
			} else if (value instanceof Set) {
				copy = new Set();
				seen.set(value, copy);
				value.forEach(function (item) {
					copy.add(cloneValue(item, seen));
				});
			} else if (Array.isArray(value)) {
				copy = new Array(value.length);
				seen.set(value, copy);
				for (let i = 0; i < value.length; i++)
					copy[i] = cloneValue(value[i], seen);
			} else {
				copy = {};
				seen.set(value, copy);
				for (const key of Object.keys(value))
					copy[key] = cloneValue(value[key], seen);
			}
			seen.set(value, copy);
			return copy;
		};

		window.structuredClone = function (value) {
			return cloneValue(value, new Map());
		};
	}

	// roundRect() of canvas paths is new in Chromium 99. The browser code passes one radius.
	const roundRect = function (x, y, width, height, radii) {
		let radius = Array.isArray(radii) ? radii[0] : radii;
		if (radius !== null && typeof radius === 'object') radius = radius.x;
		if (width < 0) {
			x += width;
			width = -width;
		}
		if (height < 0) {
			y += height;
			height = -height;
		}
		radius = Math.max(0, Math.min(Number(radius) || 0, width / 2, height / 2));

		this.moveTo(x + radius, y);
		this.arcTo(x + width, y, x + width, y + height, radius);
		this.arcTo(x + width, y + height, x, y + height, radius);
		this.arcTo(x, y + height, x, y, radius);
		this.arcTo(x, y, x + width, y, radius);
		this.closePath();
	};
	const pathClasses = [
		window.CanvasRenderingContext2D,
		window.OffscreenCanvasRenderingContext2D,
		window.Path2D,
	];
	for (const pathClass of pathClasses) {
		if (pathClass && typeof pathClass.prototype.roundRect !== 'function')
			pathClass.prototype.roundRect = roundRect;
	}

	// :has() is new in Chromium 105. The build adds a twin with attribute selectors to each
	// :has() rule, and cssHasPseudo() of css-has-pseudo keeps those attributes up to date, once
	// the stylesheets are loaded. Its script also makes querySelector() and friends understand
	// :has(), but it replaces them even where :has() works, so load it only where it is missing.
	let hasSupported = false;
	try {
		hasSupported = CSS.supports('selector(:has(*))');
	} catch (e) {
		hasSupported = false;
	}
	if (!hasSupported) {
		// cssHasPseudo() reads the rules of the stylesheets, which a page from file:// may not.
		// It may read those it loads with CORS from the cool: scheme of the app, which serves
		// the stylesheets next to the page and the images they use. So load each stylesheet
		// from there and drop its link once the copy is in place.
		const reloadStylesheet = function (link) {
			return new Promise(function (resolve) {
				const href = link.getAttribute('href');
				if (!href || /^([a-z][a-z0-9+.-]*:|\/)/i.test(href)) {
					resolve();
					return;
				}
				const copy = document.createElement('link');
				copy.rel = 'stylesheet';
				copy.crossOrigin = 'anonymous';
				if (link.media) copy.media = link.media;
				copy.onload = function () {
					link.remove();
					resolve();
				};
				copy.onerror = function () {
					copy.remove();
					resolve();
				};
				copy.href = 'cool:/cool/asset/' + href;
				link.parentNode.insertBefore(copy, link);
			});
		};
		const start = function () {
			const links = document.querySelectorAll('link[rel="stylesheet"]');
			Promise.all(Array.prototype.map.call(links, reloadStylesheet)).then(
				function () {
					// Attributes in :has() rules that it does not observe by default
					cssHasPseudo(document, {
						observedAttributes: [
							'aria-level',
							'aria-pressed',
							'data-doctype',
							'data-theme',
							'role',
						],
					});
				},
			);
		};
		const script = document.createElement('script');
		// browser/Makefile.am ships it next to the page in the Android app
		script.src = 'node_modules/css-has-pseudo/dist/browser-global.js';
		script.onload = function () {
			if (document.readyState === 'complete') start();
			else window.addEventListener('load', start);
		};
		document.head.appendChild(script);
	}
})();
