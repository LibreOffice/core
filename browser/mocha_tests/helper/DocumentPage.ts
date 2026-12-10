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

/// The built page, dist/cool.html, loaded into its own jsdom window with all its scripts running
/// as a browser runs them. The server is a stand-in socket: what the page sends is recorded in
/// sent, and serverSays() delivers a message from the server.
interface DocumentPage {
	window: any;
	map: any;
	sent: string[];
	errors: string[];
	serverSays(message: string): void;
	waitFor<T>(test: () => T, what: string, timeoutMs?: number): Promise<T>;
	skipNotebookbarKeyboardHintsScan(): void;
	close(): void;
}

/// What a page load gets from the integrator and from coolwsd.xml. query is added to the page
/// URL, such as "darkTheme=true". uiDefaults is the object that wsd/FileServerUtil.cpp makes from
/// the ui_defaults of the integrator, and it is {} when not given. placeholders gives other
/// placeholders of cool.html by name, without the % signs, such as SAVED_UI_STATE. A placeholder
/// that is not given is empty.
interface DocumentPageOptions {
	query?: string;
	uiDefaults?: object;
	placeholders?: { [name: string]: string };
}

function documentPageDist(): string {
	const path = require('path');
	return process.env.COOL_DIST_DIR || path.join(__dirname, '..', '..', 'dist');
}

/// The page as wsd/FileServer.cpp fills it in, with the placeholders in options and the other
/// placeholders empty.
function documentPageHtml(dist: string, options: DocumentPageOptions): string {
	const fs = require('fs');
	const path = require('path');
	let html: string = fs.readFileSync(path.join(dist, 'cool.html'), 'utf8');
	html = html.replace(/%SERVICE_ROOT%/g, '').replace(/%VERSION%/g, 'dist');
	html = html.replace('<!--%CSS_VARIABLES%-->', '');
	html = html.replace(
		'%UI_DEFAULTS%',
		Buffer.from(JSON.stringify(options.uiDefaults || {})).toString('base64'),
	);
	for (const [name, value] of Object.entries(options.placeholders || {}))
		html = html.split('%' + name + '%').join(value);
	return html.replace(/%[A-Z_]+%/g, '');
}

const documentPagePrefix = '/browser/dist/';

function documentPageFile(dist: string, url: URL): string {
	const path = require('path');
	return path.join(
		dist,
		decodeURIComponent(url.pathname.slice(documentPagePrefix.length)),
	);
}

/// Serves the page's scripts from dist. Stylesheets are served empty.
function documentPageLoader(dist: string, errors: string[]): any {
	const fs = require('fs');
	const jsdom = require('jsdom');
	const loader = new jsdom.ResourceLoader();
	loader.fetch = (address: string) => {
		const url = new URL(address);
		if (
			!url.pathname.startsWith(documentPagePrefix) ||
			url.pathname.endsWith('.css')
		)
			return Promise.resolve(Buffer.from(''));
		try {
			return Promise.resolve(fs.readFileSync(documentPageFile(dist, url)));
		} catch (e) {
			errors.push('not in dist: ' + url.pathname);
			return Promise.resolve(Buffer.from(''));
		}
	};
	return loader;
}

/// The page's requests for files in dist are answered from dist, as the server would answer them.
/// Other requests go to the jsdom XMLHttpRequest.
function documentPageRequests(pageWindow: any, dist: string): void {
	const fs = require('fs');
	const NetworkRequest = pageWindow.XMLHttpRequest;
	pageWindow.XMLHttpRequest = function (this: any) {
		this.readyState = 0;
		this.status = 0;
		this.responseText = '';
		this.response = '';
		this.onreadystatechange = null;
		this.onload = null;
		this.network = null;
	};
	const request = pageWindow.XMLHttpRequest.prototype;
	request.open = function (method: string, address: string, async?: boolean) {
		const url = new URL(address, pageWindow.location.href);
		if (method === 'GET' && url.pathname.startsWith(documentPagePrefix)) {
			this.file = documentPageFile(dist, url);
			this.async = async !== false;
			this.readyState = 1;
			return;
		}
		this.network = new NetworkRequest();
		this.network.onreadystatechange = () => {
			for (const name of ['readyState', 'status', 'responseText', 'response'])
				this[name] = this.network[name];
			if (this.onreadystatechange) this.onreadystatechange();
			if (this.network.readyState === 4 && this.onload) this.onload();
		};
		this.network.open(method, address, async);
	};
	request.setRequestHeader = function (name: string, value: string) {
		if (this.network) this.network.setRequestHeader(name, value);
	};
	request.overrideMimeType = function () {};
	request.getResponseHeader = function (): null {
		return null;
	};
	request.abort = function () {
		if (this.network) this.network.abort();
	};
	request.send = function (body: any) {
		if (this.network) return this.network.send(body);
		const answer = () => {
			try {
				this.responseText = this.response = fs.readFileSync(this.file, 'utf8');
				this.status = 200;
			} catch (e) {
				this.status = 404;
			}
			this.readyState = 4;
			if (this.onreadystatechange) this.onreadystatechange();
			if (this.onload) this.onload();
		};
		if (this.async) pageWindow.setTimeout(answer, 0);
		else answer();
	};
}

/// A canvas draws nothing. Its 2D context takes every call and every setting.
function documentPageContext(pageWindow: any, canvas: any): any {
	const settings: any = {};
	return new Proxy(settings, {
		get(target, name) {
			if (name === 'canvas') return canvas;
			if (name in target) return target[name];
			if (typeof name === 'symbol') return undefined;
			if (name === 'measureText')
				return () => ({
					width: 0,
					actualBoundingBoxAscent: 0,
					actualBoundingBoxDescent: 0,
				});
			if (name === 'getImageData' || name === 'createImageData')
				return (x: number, y: number, width: number, height: number) => ({
					width: width || 0,
					height: height || 0,
					data: new Uint8ClampedArray(4 * (width || 0) * (height || 0)),
				});
			if (name === 'getTransform') return () => new pageWindow.DOMMatrix();
			if (name === 'getLineDash') return (): number[] => [];
			return () => ({ addColorStop() {} });
		},
		set(target, name, value) {
			target[name] = value;
			return true;
		},
	});
}

/// What jsdom does not have, each with the plainest behaviour a browser could show.
function documentPageGaps(pageWindow: any): void {
	pageWindow.matchMedia = () => ({
		matches: false,
		addEventListener() {},
		removeEventListener() {},
		addListener() {},
		removeListener() {},
	});
	pageWindow.ResizeObserver = function () {
		this.observe = function () {};
		this.unobserve = function () {};
		this.disconnect = function () {};
	};
	pageWindow.DOMRect = class {
		x: number;
		y: number;
		width: number;
		height: number;
		constructor(x = 0, y = 0, width = 0, height = 0) {
			this.x = x;
			this.y = y;
			this.width = width;
			this.height = height;
		}
		get left() {
			return Math.min(this.x, this.x + this.width);
		}
		get right() {
			return Math.max(this.x, this.x + this.width);
		}
		get top() {
			return Math.min(this.y, this.y + this.height);
		}
		get bottom() {
			return Math.max(this.y, this.y + this.height);
		}
	};
	pageWindow.CSS = {
		escape: (value: any) => String(value).replace(/[^a-zA-Z0-9_ -￿-]/g, '\\$&'),
		supports: () => false,
	};
	pageWindow.HTMLCanvasElement.prototype.getContext = function () {
		return documentPageContext(pageWindow, this);
	};
	// An element counts as shown unless it or a parent has display none. The page has no
	// stylesheets, so only inline styles and the class hidden, which jsdialogs.css sets to
	// display none, hide an element.
	const shown = (start: any) => {
		for (let element = start; element; element = element.parentElement)
			if (
				element.classList.contains('hidden') ||
				pageWindow.getComputedStyle(element).display === 'none'
			)
				return false;
		return true;
	};
	pageWindow.HTMLElement.prototype.checkVisibility = function () {
		return shown(this);
	};
	// A shown element has its parent as offset parent, and a hidden one has none.
	Object.defineProperty(pageWindow.HTMLElement.prototype, 'offsetParent', {
		get() {
			return shown(this) ? this.parentElement : null;
		},
		configurable: true,
	});
	// innerText is the text content, without the line breaks a browser adds from the layout.
	Object.defineProperty(pageWindow.HTMLElement.prototype, 'innerText', {
		get() {
			return this.textContent;
		},
		set(value: string) {
			this.textContent = value;
		},
		configurable: true,
	});
	// The role property is the role attribute.
	Object.defineProperty(pageWindow.Element.prototype, 'role', {
		get() {
			return this.getAttribute('role');
		},
		set(value: string) {
			if (value === null) this.removeAttribute('role');
			else this.setAttribute('role', value);
		},
		configurable: true,
	});
	pageWindow.HTMLElement.prototype.scrollIntoView = () => {};
	pageWindow.HTMLElement.prototype.scrollTo = () => {};
	// Nothing is laid out, so a range has an empty box, as an element does in jsdom.
	pageWindow.Range.prototype.getBoundingClientRect = function () {
		return {
			x: 0,
			y: 0,
			left: 0,
			top: 0,
			right: 0,
			bottom: 0,
			width: 0,
			height: 0,
		};
	};
}

/// The keyboard hints of the notebookbar are set up 3 s after it is shown, by a scan of the whole
/// notebookbar that takes about 10 s in jsdom and holds up the test running then. For a test that
/// does not use the hints, they count as set up already.
function documentPageSkipNotebookbarKeyboardHintsScan(pageWindow: any): void {
	pageWindow.app.UI.notebookbarAccessibility.initialized = true;
}

/// jsdom stops the page's timers on close, but requestAnimationFrame still works after it, so a
/// frame loop that starts then keeps node running for ever. On a closed page it does nothing.
function documentPageClose(pageWindow: any): void {
	pageWindow.requestAnimationFrame = (): number => 0;
	pageWindow.close();
}

function documentPageWait<T>(
	test: () => T,
	what: string,
	timeoutMs = 5000,
): Promise<T> {
	return new Promise((resolve, reject) => {
		const start = Date.now();
		const poll = () => {
			const value = test();
			if (value) return resolve(value);
			if (Date.now() - start > timeoutMs)
				return reject(new Error('timed out waiting for ' + what));
			setTimeout(poll, 10);
		};
		poll();
	});
}

/// The status of a loaded document with one page, sheet or slide, with the fields the kit sends
/// for that document type.
function documentPageStatus(docType: string): any {
	const status: any = {
		type: docType,
		partscount: 1,
		selectedpart: '0',
		width: 12240,
		height: 15840,
		viewid: 1,
		readonly: false,
		mode: 0,
		partHasComments: false,
	};
	if (docType === 'text') {
		status.pagerectangles = [[0, 0, 12240, 15840]];
	} else if (docType === 'spreadsheet') {
		status.lastcolumn = 0;
		status.lastrow = 0;
		status.parts = [
			{
				visible: 1,
				rtllayout: 0,
				protected: 0,
				selected: 1,
				name: 'Sheet1',
				hash: '0',
				lastcolumn: 0,
				lastrow: 0,
			},
		];
	} else {
		// A slide is named by its part identifier, both in selectedpart and in its own part
		// info.
		status.selectedpart = 'slide-1';
		status.parts = [
			{
				masterPageCount: 1,
				mode: 0,
				gridSnapEnabled: false,
				gridVisible: false,
				visible: 1,
				selected: 1,
				width: 12240,
				height: 15840,
				leftBorder: 0,
				rightBorder: 0,
				upperBorder: 0,
				lowerBorder: 0,
				name: 'Slide 1',
				realName: '',
				part: 'slide-1',
			},
		];
	}
	return status;
}

let saidDocumentPageIsNotForBrowser = false;

// The page of a mobile app build talks to its app instead of a server, so the test or hook of
// context goes pending for it:
function skipDocumentPageNotForBrowser(
	context: Mocha.Context,
	dist: string,
): void {
	const fs = require('fs');
	const path = require('path');
	const jsdom = require('jsdom');
	const html: string = fs.readFileSync(path.join(dist, 'cool.html'), 'utf8');
	const appType = new jsdom.JSDOM(html).window.document.getElementById(
		'init-app-type',
	);
	if (appType?.getAttribute('value') !== 'mobile') return;
	if (!saidDocumentPageIsNotForBrowser) {
		saidDocumentPageIsNotForBrowser = true;
		console.log(
			'\n' +
				path.join(dist, 'cool.html') +
				' is the page of a mobile app build, so the tests\nthat load it are pending.\n',
		);
	}
	context.skip();
}

/// Loads the page for a document of the given type, as getDocType() names it, and plays the
/// server's side of the load. Resolves once the map has its document layer. setupPage, when given,
/// gets the window of the page before its scripts run. options gives the URL query and the
/// settings that the integrator and coolwsd.xml give a page.
async function openDocumentPage(
	context: Mocha.Context,
	docType: string,
	setupPage?: (pageWindow: any) => void,
	options: DocumentPageOptions = {},
): Promise<DocumentPage> {
	const jsdom = require('jsdom');
	const dist = documentPageDist();
	skipDocumentPageNotForBrowser(context, dist);
	const errors: string[] = [];
	const sent: string[] = [];
	let socket: any = null;

	const virtualConsole = new jsdom.VirtualConsole();
	virtualConsole.on('jsdomError', (error: Error) => {
		// jsdom reports the browser features it lacks, such as navigation, as not implemented.
		if (/Not implemented/.test(error.message)) return;
		errors.push(error.message);
	});
	virtualConsole.on('error', (...args: any[]) => {
		errors.push(args.map(String).join(' '));
	});

	const dom = new jsdom.JSDOM(documentPageHtml(dist, options), {
		url:
			'http://localhost:9980/browser/dist/cool.html?file_path=/test/document&lang=en-US' +
			(options.query ? '&' + options.query : ''),
		runScripts: 'dangerously',
		resources: documentPageLoader(dist, errors),
		pretendToBeVisual: true,
		virtualConsole,
		beforeParse(pageWindow: any) {
			documentPageGaps(pageWindow);
			documentPageRequests(pageWindow, dist);
			pageWindow.WebSocket = function (this: any, url: string) {
				this.url = url;
				this.readyState = 0;
				this.send = (message: any) => {
					sent.push(typeof message === 'string' ? message : '<binary>');
				};
				this.close = () => {
					this.readyState = 3;
				};
				socket = this;
			};
			pageWindow.WebSocket.OPEN = 1;
			if (setupPage) setupPage(pageWindow);
		},
	});
	const pageWindow = dom.window;

	// A page that fails to load is closed, so its timers stop and the test run can end.
	try {
		await new Promise((resolve) =>
			pageWindow.addEventListener('load', resolve),
		);
		// The page reports an exception in a message handler through app.console.error.
		// Each such report goes into errors.
		pageWindow.app.console.error = (...args: any[]) => {
			errors.push(args.map(String).join(' '));
		};
		await documentPageWait(() => socket, 'the page to open its socket');

		const serverSays = (message: string) => socket.onmessage({ data: message });
		socket.readyState = 1;
		socket.onopen({});
		serverSays(
			'coolserver {"Version":"test","Hash":"0","Protocol":"0.1","Id":"test"}',
		);
		serverSays(
			'lokitversion {"ProductName":"test","ProductVersion":"0","ProductExtension":"","BuildId":"0"}',
		);
		serverSays('status: ' + JSON.stringify(documentPageStatus(docType)));
		serverSays(
			'viewinfo: [{"id":1,"userid":"test","username":"Test User","readonly":"0","parked":"false","color":0}]',
		);
		await documentPageWait(
			() => pageWindow.app.map._docLayer,
			'the document layer',
		);

		return {
			window: pageWindow,
			map: pageWindow.app.map,
			sent,
			errors,
			serverSays,
			waitFor: documentPageWait,
			skipNotebookbarKeyboardHintsScan: () =>
				documentPageSkipNotebookbarKeyboardHintsScan(pageWindow),
			close: () => documentPageClose(pageWindow),
		};
	} catch (error) {
		documentPageClose(pageWindow);
		if (errors.length)
			error.message += '\nThe page reported:\n' + errors.join('\n');
		throw error;
	}
}
