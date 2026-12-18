// @ts-strict-ignore
/* -*- js-indent-level: 8 -*- */
/* global app */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

interface DOMObjectLike {
	[index: string]: any;
	children?: DOMObjectLike[];
}

interface RectangleLike {
	top: number;
	left: number;
	bottom: number;
	right: number;
}

interface IconNameMap {
	[key: string]: string;
}

// What a widget of the engine says of its image.
interface EngineImageData {
	icon?: string; // icon theme link name, resolved to one of our own SVGs
	iconpath?: string; // path of the icon in the icon theme of the engine
	image?: string | boolean; // base64 bitmap of an image drawn by the engine
}

interface ThemedIcon {
	element: WeakRef<HTMLImageElement | HTMLElement>;
	name: string;
	imageIsLayoutCritical?: boolean;
}

interface ThemedIconSet {
	icons: Set<ThemedIcon>;
	byElement: WeakMap<HTMLImageElement | HTMLElement, ThemedIcon>;
	// The number of theme changes this set has seen.
	themeChanges: number;
}

declare var DOMPurify: any;

// cool: URLs are used by mobile/derivative apps (iOS, Android, CODA-W,
// CODA-Q) for embedded media; DOMPurify's default allow-list rejects them.
// A media source URL is the only content that carries the scheme.
if (window.ThisIsAnApp && DOMPurify.isSupported) {
	DOMPurify.addHook('uponSanitizeAttribute', (_node: Node, data: any) => {
		if (data.attrName === 'src' && data.attrValue.startsWith('cool:')) {
			data.forceKeepAttr = true;
		}
	});
}

// LOUtil contains various LO related utility functions used
// throughout the code.

class LOUtil {
	// Based on core.git's colordata.hxx: COL_AUTHOR1_DARK...COL_AUTHOR9_DARK
	// consisting of arrays of RGB values
	// Maybe move the color logic to separate file when it becomes complex
	public static darkColors = [
		[145, 110, 0],
		[17, 106, 222],
		[7, 137, 7],
		[184, 50, 212],
		[220, 44, 72],
		[0, 127, 118],
		[109, 122, 37],
		[99, 115, 152],
		[193, 81, 0],
	];

	// This list is based on supported filters defined in core in
	// filter/Configuration_filter.mk
	public static graphicMimeFilter = [
		// bitmaps (well-defined)
		'image/bmp',
		'image/gif',
		'image/jpeg',
		'image/png',
		'image/webp',
		'image/tiff',

		// vector graphics (canonical MIME)
		'image/svg+xml',
		'image/x-emf',
		'image/x-wmf',

		// PDF as image
		'application/pdf',

		// extensions for everything else (or as fallback)
		// file pickers don't recognize them by MIME type
		// Windows file picker doesn't recognize vector images by MIME type
		'.svg',
		'.svgz',
		'.emf',
		'.emz',
		'.wmf',
		'.wmz',
		'.eps',
		'.dxf',
		'.pct',
		'.pcx',
		'.pcd',
		'.psd',
		'.tga',
		'.ras',
		'.svm',
		'.met',
		'.pbm',
		'.pgm',
		'.ppm',
		'.xbm',
		'.xpm',
	];

	public static mediaMimeFilter = [
		'video/mp2t',
		'video/mp4',
		'video/mpeg',
		'video/ogg',
		'video/quicktime',
		'video/webm',
		'video/x-matroska',
		'video/x-ms-wmv',
		'video/x-msvideo',
		'audio/aac',
		'audio/flac',
		'audio/mp4',
		'audio/mpeg',
		'audio/ogg',
		'audio/wav',
	];

	// Not spreadsheet, presentation or drawing.
	public static documentMimeFilter = [
		'application/vnd.oasis.opendocument.text',
		'application/vnd.openxmlformats-officedocument.wordprocessingml.document',
		'application/msword',
		'text/rtf',
	];

	// Presentation formats the slide import can open, covering the same
	// extensions the local file picker accepts (odp, otp, ppt, pptx, pptm,
	// potx, pps, ppsx).
	public static presentationMimeFilter = [
		'application/vnd.oasis.opendocument.presentation',
		'application/vnd.oasis.opendocument.presentation-template',
		'application/vnd.oasis.opendocument.presentation-flat-xml',
		'application/vnd.openxmlformats-officedocument.presentationml.presentation',
		'application/vnd.openxmlformats-officedocument.presentationml.slideshow',
		'application/vnd.openxmlformats-officedocument.presentationml.template',
		'application/vnd.ms-powerpoint',
		'application/vnd.ms-powerpoint.presentation.macroEnabled.12',
	];

	// The command behind each hidden file-input element.
	private static filePickerCommands: { [inputId: string]: string } = {
		insertgraphic: '.uno:InsertGraphic',
		insertmultimedia: '.uno:InsertAVMedia',
		selectbackground: '.uno:SelectBackground',
		videobackground: '.uno:InsertVideoBackground',
		comparedocuments: '.uno:CompareDocuments',
	};

	// Open the file picker for one of the hidden file-input elements. In the
	// desktop apps the bare command goes to the engine, which asks the app for
	// a file through the requestfilepicker callback and then runs the command
	// on the picked file directly. Everywhere else a click on the input element
	// opens the browser's picker, and the picked file is uploaded through an
	// insertfile message.
	public static openFilePicker(inputId: string): void {
		if (window.mode.isCODesktop()) {
			app.map.sendUnoCommand(LOUtil.filePickerCommands[inputId]);
			return;
		}

		const input = document.getElementById(inputId) as HTMLInputElement;
		if (input) input.click();
		else console.error('openFilePicker: no input element "' + inputId + '"');
	}

	// Time in milliseconds a touch has to stay down to count as a long press.
	public static readonly longPressTime = 550;

	// Taps this close together, in milliseconds and in CSS pixels, go together as one gesture.
	public static readonly tapsTogetherTime = 400;
	public static readonly tapsTogetherDistance = 30;

	// Whether the integration offers a file chooser of its own, which is the
	// way a file other than the open document can be picked at all. wopi is
	// the CheckFileInfo property set of the document.
	public static hostOffersFileChooser(wopi: any): boolean {
		return (
			!!wopi && !!(wopi.EnableInsertRemoteFile || wopi.EnableRemoteSlideImport)
		);
	}

	public static onRemoveHTMLElement(
		element: Element,
		onDetachCallback: () => void,
	) {
		const observer = new MutationObserver(function () {
			function isDetached(el: Element) {
				return !el.closest('html');
			}

			if (isDetached(element)) {
				onDetachCallback();
				observer.disconnect();
			}
		});

		observer.observe(document, {
			childList: true,
			subtree: true,
		});
	}

	public static startSpinner(
		spinnerCanvas: HTMLCanvasElement,
		spinnerSpeed: number,
	): NodeJS.Timer {
		spinnerCanvas.width = 50;
		spinnerCanvas.height = 50;

		const context = spinnerCanvas.getContext('2d');
		context.lineWidth = 8;
		context.strokeStyle = 'grey';
		const x = spinnerCanvas.width / 2;
		const y = spinnerCanvas.height / 2;
		const radius = y - context.lineWidth / 2;
		const spinnerInterval = setInterval(function () {
			context.clearRect(0, 0, x * 2, y * 2);
			// Move to center
			context.translate(x, y);
			context.rotate((spinnerSpeed * Math.PI) / 180);
			context.translate(-x, -y);
			context.beginPath();
			context.arc(x, y, radius, 0, Math.PI * 1.3);
			context.stroke();
		}, 30);

		return spinnerInterval;
	}

	public static getViewIdColor(viewId: number): number {
		const color = LOUtil.darkColors[(viewId + 1) % LOUtil.darkColors.length];
		return color[2] | (color[1] << 8) | (color[0] << 16);
	}

	public static rgbToHex(color: number) {
		return '#' + ('000000' + color.toString(16)).slice(-6);
	}

	public static stringToBounds(bounds: string): cool.Bounds {
		const numbers = bounds.match(/-?\d+/g);
		const topLeft = cool.Point.toPoint(
			parseInt(numbers[0]),
			parseInt(numbers[1]),
		);
		const bottomRight = topLeft.add(
			cool.Point.toPoint(parseInt(numbers[2]), parseInt(numbers[3])),
		);
		return cool.Bounds.toBounds(topLeft, bottomRight);
	}

	public static stringToRectangles(strRect: string): cool.Point[][] {
		const matches = strRect.match(/-?\d+/g);
		const rectangles: cool.Point[][] = [];
		if (matches !== null) {
			for (let itMatch = 0; itMatch < matches.length; itMatch += 4) {
				const topLeft = cool.Point.toPoint(
					parseInt(matches[itMatch]),
					parseInt(matches[itMatch + 1]),
				);
				const size = cool.Point.toPoint(
					parseInt(matches[itMatch + 2]),
					parseInt(matches[itMatch + 3]),
				);
				const topRight = topLeft.add(cool.Point.toPoint(size.x, 0));
				const bottomLeft = topLeft.add(cool.Point.toPoint(0, size.y));
				const bottomRight = topLeft.add(size);
				rectangles.push([bottomLeft, bottomRight, topLeft, topRight]);
			}
		}
		return rectangles;
	}

	// Locales whose icons live under another locale's directory because the
	// localized glyph is identical (e.g. Danish "Fed"/"Kursiv" share the F/K
	// drawn for German "Fett"/"Kursiv"). The key is the UI language code; the
	// value is the directory under images/ that actually holds the SVGs.
	private static localeIconAlias: Record<string, string> = {
		da: 'de',
	};

	// Map of locale → icon filenames that have locale-specific variants.
	private static localizedIcons: Record<string, string[]> = {
		ar: ['lc_chapternumberingdialog.svg', 'lc_linenumberingdialog.svg'],
		da: ['lc_bold.svg', 'lc_italic.svg'],
		de: [
			'lc_bold.svg',
			'lc_italic.svg',
			'lc_numberformatdecdecimals.svg',
			'lc_numberformatdecimal.svg',
			'lc_numberformatincdecimals.svg',
			'lc_numberformatthousands.svg',
		],
		es: [
			'lc_bold.svg',
			'lc_italic.svg',
			'lc_underline.svg',
			'lc_underlinedouble.svg',
		],
		fr: ['lc_bold.svg'],
		hu: ['lc_italic.svg', 'lc_underline.svg', 'lc_underlinedouble.svg'],
		it: ['lc_italic.svg'],
		km: [
			'lc_bold.svg',
			'lc_italic.svg',
			'lc_underline.svg',
			'lc_underlinedouble.svg',
		],
		ko: [
			'lc_bold.svg',
			'lc_charfontname.svg',
			'lc_color.svg',
			'lc_datasort.svg',
			'lc_editstyle.svg',
			'lc_fontdialog.svg',
			'lc_grow.svg',
			'lc_italic.svg',
			'lc_overline.svg',
			'lc_shadowed.svg',
			'lc_shrink.svg',
			'lc_sortascending.svg',
			'lc_sortdescending.svg',
			'lc_strikeout.svg',
			'lc_stylenewbyexample.svg',
			'lc_styleupdatebyexample.svg',
			'lc_text.svg',
			'lc_underline.svg',
			'lc_underlinedouble.svg',
			'lc_verticaltext.svg',
		],
		nl: ['lc_bold.svg', 'lc_underline.svg', 'lc_underlinedouble.svg'],
		pl: ['lc_underline.svg', 'lc_underlinedouble.svg'],
		ru: ['lc_bold.svg', 'lc_underline.svg', 'lc_underlinedouble.svg'],
		sl: ['lc_bold.svg', 'lc_italic.svg'],
		tr: ['lc_italic.svg'],
	};

	private static getUILanguageCode(): string {
		const lang = (String as any).locale || '';
		return lang.split('-')[0].split('_')[0].toLowerCase();
	}

	// Some items will only be present in dark mode so we will not check errors
	// for those in other mode.
	public static onlydarkModeItems: string[] = ['invertbackground'];

	// Common images used in all modes, so the default one will be used.
	public static commonItems: string[] = [
		'serverauditok',
		'serverauditerror',
		'compact_customanimation',
		'slideshow-exit',
		'slideshow-slideNext',
		'slideshow-slidePrevious',
	];

	// Helper function to strip '.svg' suffix and 'lc_' prefix.
	public static stripName(name: string): string {
		// Remove the '.svg' suffix.
		var strippedName = name.replace(/\.svg$/, '');

		// Remove the 'lc_' prefix if it exists.
		if (strippedName.startsWith('lc_')) {
			strippedName = strippedName.substring(3);
		}

		return strippedName;
	}

	public static isDarkModeItem(name: string): boolean {
		const strippedName = LOUtil.stripName(name);

		// Check if the stripped name is in the onlydarkModeItems array.
		return LOUtil.onlydarkModeItems.includes(strippedName);
	}

	public static isCommonForAllMode(name: string): boolean {
		const strippedName = LOUtil.stripName(name);

		// Check if the stripped name is in the commonItems array.
		return LOUtil.commonItems.includes(strippedName);
	}

	/// unwind things to get a good absolute URL.
	public static getURL(path: string): string {
		if (path === '') return '';
		const customWindow = window as any;

		// A remote page can carry the images in a map keyed by path, such as
		// "images/lc_save.svg": "data:image/svg+xml;base64,...".
		const images = customWindow.codaRemotePage?.images;
		if (images) {
			const relativePath = path.startsWith('/') ? path.substring(1) : path;
			if (images[relativePath]) return images[relativePath];
		}

		// The app serves CODA's files to a remote page from base,
		// such as "/coollocal/bundled/" on Windows, or "coollocal://bundled"
		// on Qt.
		const base = customWindow.codaRemotePage?.base;
		if (base) {
			const relativePath = path.startsWith('/') ? path.substring(1) : path;
			const baseUrl = new URL(base, location.href);
			return new URL(relativePath, baseUrl).href;
		}

		if (customWindow.host === '' && customWindow.serviceRoot === '') {
			// Mobile / desktop app: return a relative path so it resolves
			// against the page's file:// origin rather than the filesystem root.
			if (path.startsWith('/')) return path.substring(1);
			return path;
		}

		let url = customWindow.makeHttpUrl('/browser/' + customWindow.versionPath);
		if (path.substr(0, 1) !== '/') url += '/';

		url += path;
		return url;
	}

	// Forced colours cannot reach the colours inside an <img>, so an SVG icon
	// publishes a URL for the stylesheet to use as a mask. A light icon draws
	// its line work over a light fill and masks as a solid block, the dark one
	// is line work alone, so the dark one is the mask whenever it exists.
	public static publishIconURL(element: HTMLImageElement, url: string): void {
		if (!url || !url.endsWith('.svg')) return;
		const lightURL = LOUtil.lightIconURL(url);
		LOUtil.setIconMaskURL(element, lightURL);
		element.classList.add('icon-maskable');
		LOUtil.followForcedColors();

		if (!window.matchMedia?.('(forced-colors: active)').matches) return;
		const darkURL = LOUtil.darkIconURL(lightURL);
		const probe = new Image();
		probe.addEventListener('load', function () {
			if (element.style.getPropertyValue('--icon-url').includes(lightURL))
				LOUtil.setIconMaskURL(element, darkURL);
		});
		probe.src = darkURL;
	}

	private static lightIconURL(url: string): string {
		return url.replace(/(^|\/)images\/dark\//, '$1images/');
	}

	private static darkIconURL(lightURL: string): string {
		return lightURL.replace(/(^|\/)images\//, '$1images/dark/');
	}

	private static setIconMaskURL(element: HTMLImageElement, url: string): void {
		element.style.setProperty('--icon-url', 'url("' + url + '")');
	}

	private static clearIconMask(element: HTMLImageElement): void {
		element.classList.remove('icon-maskable');
		element.style.removeProperty('--icon-url');
	}

	private static followingForcedColors = false;

	// Forced colours can be switched on after the icons are published, so
	// every icon is published again then to pick up its dark mask.
	private static followForcedColors(): void {
		if (LOUtil.followingForcedColors || !window.matchMedia) return;
		LOUtil.followingForcedColors = true;
		window
			.matchMedia('(forced-colors: active)')
			.addEventListener('change', LOUtil.onForcedColorsChange);
	}

	private static onForcedColorsChange(event: MediaQueryListEvent): void {
		if (!event.matches) return;
		document
			.querySelectorAll<HTMLImageElement>('img.icon-maskable')
			.forEach(function (element) {
				LOUtil.publishIconURL(element, element.src);
			});
	}

	// The icons that follow the theme, for each map. Each set holds its elements through a WeakRef.
	private static themedIconSets = new WeakMap<any, ThemedIconSet>();

	// Takes the entry of an icon out of its set when the element is garbage collected.
	private static themedIconCleanup = new FinalizationRegistry(
		(entry: { icons: Set<ThemedIcon>; icon: ThemedIcon }) =>
			entry.icons.delete(entry.icon),
	);

	// The images that have the error fallback, with the latest layout-critical flag of each.
	private static imagesWithFallback = new WeakMap<HTMLImageElement, boolean>();

	// The bitmaps of the engine to show when the icon of ours of an image fails to load, with
	// what to name in the report. Without a bitmap, a source that is a path of the icon theme of
	// the engine has the icon of that theme asked for.
	private static engineBitmapFallbacks = new WeakMap<
		HTMLImageElement,
		{ bitmap?: string; source: string }
	>();

	// The icons of the theme of the engine by their path: the data URL of one that came, or the
	// images that wait for it. failed: the engine has no such icon.
	private static themeIcons = new Map<
		string,
		{ url?: string; failed?: boolean; waiting: HTMLImageElement[] }
	>();

	// The map that the answers with the icons of the theme are listened to on.
	private static themeIconMap: any = null;

	// The path of the icon of the theme that each image asked for last.
	private static themeIconWanted = new WeakMap<HTMLImageElement, string>();

	// Whether the engine can give the icon of its theme that a widget names by this path, such as
	// 'sd/cmd/transition-wipe.png'. An icon name of ours or a URL is not such a path.
	public static isThemeIconPath(source: string | undefined): boolean {
		return (
			!!source &&
			source.includes('/') &&
			!source.startsWith('data:') &&
			!source.includes(':/')
		);
	}

	// Show the icon of the theme of the engine with that path, where we have no icon of our own.
	// The engine sends its file, once per path.
	public static showThemeIcon(img: HTMLImageElement, iconPath: string): void {
		LOUtil.reportEngineIcon(iconPath);
		LOUtil.clearIconMask(img);
		// An icon that the engine does not have hides the image, or leaves its place.
		if (!LOUtil.imagesWithFallback.has(img)) LOUtil.checkIfImageExists(img);
		LOUtil.themeIconWanted.set(img, iconPath);
		const entry = LOUtil.themeIcons.get(iconPath);
		if (entry && entry.url) {
			img.src = entry.url;
			return;
		}
		if (entry && entry.failed) {
			img.dispatchEvent(new Event('error'));
			return;
		}
		if (entry) {
			entry.waiting.push(img);
			return;
		}
		if (!LOUtil.listenToThemeIcons()) {
			img.dispatchEvent(new Event('error'));
			return;
		}
		LOUtil.themeIcons.set(iconPath, { waiting: [img] });
		app.socket.sendMessage(
			'commandvalues command=.uno:ThemeIcon?path=' +
				encodeURIComponent(iconPath),
		);
	}

	// Whether the answers with the icons of the theme are listened to. The map gets one listener:
	// the first request adds it, and the later ones find the map they added it to.
	private static listenToThemeIcons(): boolean {
		if (!app.map) return false;
		if (LOUtil.themeIconMap === app.map) return true;
		LOUtil.themeIconMap = app.map;
		app.map.on('commandvalues', function (event: any) {
			if (event.commandName === '.uno:ThemeIcon')
				LOUtil.onThemeIcon(event.commandValues);
		});
		return true;
	}

	private static onThemeIcon(values: {
		path?: string;
		svg?: string;
		image?: string;
	}): void {
		if (!values || !values.path) return;
		const path = values.path;
		const entry = LOUtil.themeIcons.get(path);
		if (!entry) return;
		if (values.svg)
			entry.url =
				'data:image/svg+xml;charset=utf-8,' + encodeURIComponent(values.svg);
		else if (values.image && values.image.startsWith('data:image/png;base64,'))
			entry.url = values.image;
		else entry.failed = true;
		const waiting = entry.waiting;
		entry.waiting = [];
		waiting.forEach(function (img) {
			// An image that shows something else since it asked keeps that.
			if (LOUtil.themeIconWanted.get(img) !== path) {
				app.console.debug(
					'engine icon ' +
						path +
						' came for an image that shows another one now',
				);
				return;
			}
			if (entry.url) img.src = entry.url;
			else img.dispatchEvent(new Event('error'));
		});
	}

	// An icon of the engine on screen means that we lack an icon of our own: report it, so the
	// icon can be added.
	private static reportEngineIcon(source: string): void {
		app.console.warn('engine icon used for ' + source);
	}

	// A bitmap of the engine on screen means that we lack an icon of our own: report it, so
	// the icon can be added.
	private static reportEngineBitmap(source: string | undefined): void {
		app.console.warn('engine bitmap used for ' + (source || 'an unnamed icon'));
	}

	// Show a bitmap that the engine sent, where we have no icon of our own.
	// source: the icon name, path or widget id that the bitmap stands for.
	public static showEngineBitmap(
		img: HTMLImageElement,
		bitmap: string,
		source: string | undefined,
	): void {
		LOUtil.reportEngineBitmap(source);
		LOUtil.clearIconMask(img);
		img.src = bitmap;
	}

	// Whether a widget of the engine has an image to show: an icon of ours or of the theme of the
	// engine for the icon that it names, or a bitmap that it sent.
	public static hasEngineImage(data: EngineImageData): boolean {
		return (
			!!LOUtil.getIconNameOfEngineImage(data) ||
			typeof data.image === 'string' ||
			LOUtil.isThemeIconPath(data.iconpath)
		);
	}

	// Show the image of a widget of the engine. An icon of ours comes first, as it follows the
	// theme of the user and the browser keeps it. A bitmap that the engine sent is a picture that
	// code drew, which an icon path that comes along does not show. The icon of the theme of the
	// engine is for an icon of the theme that we have no icon of our own for.
	public static showEngineImage(
		img: HTMLImageElement,
		data: EngineImageData,
		map: any,
	): void {
		const iconName = LOUtil.getIconNameOfEngineImage(data);
		const bitmap = typeof data.image === 'string' ? data.image : undefined;
		// What a bitmap of the engine stands for, when it is an icon of its icon theme.
		const source = data.iconpath || data.icon;
		if (iconName) {
			LOUtil.setImage(img, iconName, map);
			LOUtil.setEngineBitmapFallback(img, bitmap, source);
		} else if (bitmap && source) {
			LOUtil.showEngineBitmap(img, bitmap, source);
		} else if (bitmap) {
			LOUtil.clearIconMask(img);
			img.src = bitmap;
		} else if (data.iconpath && LOUtil.isThemeIconPath(data.iconpath)) {
			LOUtil.showThemeIcon(img, data.iconpath);
		}
	}

	private static getIconNameOfEngineImage(data: EngineImageData): string {
		return (
			LOUtil.getIconNameOfIconPath(data.iconpath) ||
			LOUtil.getIconNameOfIcon(data.icon)
		);
	}

	// The size that an image of the engine takes: the one of the bitmap it sent, or of the icon of
	// its theme that it names, or null.
	public static getEngineImageSize(data: {
		image?: string;
		iconwidth?: number;
		iconheight?: number;
	}): { width: number; height: number } | null {
		const bitmapSize = LOUtil.getPngDataUriSize(data.image || '');
		if (bitmapSize) return bitmapSize;
		if (data.iconwidth && data.iconheight)
			return { width: data.iconwidth, height: data.iconheight };
		return null;
	}

	// The size of a PNG image in a base64 data URI, as its header says, or null.
	public static getPngDataUriSize(
		uri: string,
	): { width: number; height: number } | null {
		const prefix = 'data:image/png;base64,';
		if (!uri || !uri.startsWith(prefix)) return null;
		let header: string;
		try {
			// 32 base64 characters are the first 24 bytes: signature, IHDR length and type,
			// width and height.
			header = atob(uri.substring(prefix.length, prefix.length + 32));
		} catch (e) {
			return null;
		}
		if (header.length < 24 || header.substring(12, 16) !== 'IHDR') return null;
		const readUint32 = (offset: number) =>
			((header.charCodeAt(offset) << 24) |
				(header.charCodeAt(offset + 1) << 16) |
				(header.charCodeAt(offset + 2) << 8) |
				header.charCodeAt(offset + 3)) >>>
			0;
		return { width: readUint32(16), height: readUint32(20) };
	}

	// Show the bitmap that the engine sent, when the icon of ours that the image was given
	// with setImage fails to load, in the light theme as well as in the dark one. Without a
	// bitmap, the icon of the theme of the engine that source names as its path.
	// source: the icon name, path or widget id that the bitmap stands for.
	public static setEngineBitmapFallback(
		img: HTMLImageElement,
		bitmap: string | undefined,
		source: string | undefined,
	): void {
		if (!bitmap && !LOUtil.isThemeIconPath(source)) return;
		LOUtil.engineBitmapFallbacks.set(img, { bitmap, source: source || '' });
		if (!LOUtil.imagesWithFallback.has(img)) LOUtil.checkIfImageExists(img);
	}

	private static showIcon(
		element: HTMLImageElement | HTMLElement,
		name: string,
		imageIsLayoutCritical?: boolean,
	): void {
		const url = LOUtil.getImageURL(name);
		if (element instanceof HTMLImageElement) {
			element.src = url;
			LOUtil.publishIconURL(element, url);
			LOUtil.checkIfImageExists(element, imageIsLayoutCritical);
		} else {
			element.style.backgroundImage = 'url("' + url + '")';
		}
	}

	// The number of hidden icons that change theme in one task.
	private static readonly hiddenIconBatchSize = 20;

	// Visible icons change at once. The other icons change in batches, one task for each batch.
	private static refreshThemedIcons(iconSet: ThemedIconSet): void {
		const themeChange = ++iconSet.themeChanges;
		// All visibility checks come before the first icon change, so the style is computed once.
		const visibleIcons: Array<[HTMLElement, ThemedIcon]> = [];
		const hiddenIcons: ThemedIcon[] = [];
		for (const icon of iconSet.icons) {
			const element = icon.element.deref();
			if (!element) iconSet.icons.delete(icon);
			else if (element.checkVisibility()) visibleIcons.push([element, icon]);
			else hiddenIcons.push(icon);
		}
		for (const [element, icon] of visibleIcons)
			LOUtil.showIcon(element, icon.name, icon.imageIsLayoutCritical);

		let next = 0;
		const showHiddenIcons = () => {
			// A later theme change shows the hidden icons in its own batches, so this one stops.
			if (themeChange !== iconSet.themeChanges) return;
			const end = Math.min(
				next + LOUtil.hiddenIconBatchSize,
				hiddenIcons.length,
			);
			for (; next < end; next++) {
				const icon = hiddenIcons[next];
				const element = icon.element.deref();
				if (element)
					LOUtil.showIcon(element, icon.name, icon.imageIsLayoutCritical);
			}
			if (next < hiddenIcons.length) setTimeout(showHiddenIcons, 0);
		};
		if (hiddenIcons.length) setTimeout(showHiddenIcons, 0);
	}

	private static cancelDrag(event: DragEvent): void {
		event.preventDefault();
	}

	public static preventDrag(image: HTMLImageElement): void {
		image.draggable = false;
		image.addEventListener('dragstart', LOUtil.cancelDrag);
	}

	public static dragSelectionAsText(element: HTMLElement): void {
		element.addEventListener('dragstart', (event: DragEvent) => {
			const text = document.getSelection()?.toString();
			if (!event.dataTransfer || !text) return;
			event.dataTransfer.clearData();
			event.dataTransfer.setData('text/plain', text);
		});
	}

	// A drag of the selection carries the parts that match keepSelector, with
	// their formatting. The range of a selection also covers elements that are
	// not selectable.
	public static dragSelectionOnly(
		element: HTMLElement,
		keepSelector: string,
	): void {
		element.addEventListener('dragstart', (event: DragEvent) => {
			const selection = document.getSelection();
			const text = selection?.toString();
			if (!event.dataTransfer || !selection || !text) return;

			const holder = document.createElement('div');
			for (let i = 0; i < selection.rangeCount; i++)
				holder.appendChild(selection.getRangeAt(i).cloneContents());
			// A selection within one part has no matching element in the copy, so
			// all of the copy is kept.
			const kept = Array.from(holder.querySelectorAll(keepSelector));
			const html =
				kept.length ?
					kept.map((part) => '<p>' + part.innerHTML + '</p>').join('')
				:	holder.innerHTML;

			event.dataTransfer.clearData();
			event.dataTransfer.setData('text/plain', text);
			event.dataTransfer.setData('text/html', html);
		});
	}

	public static setImage(
		element: HTMLImageElement | HTMLElement,
		name: string,
		map: any,
		imageIsLayoutCritical?: boolean,
	): void {
		if (element instanceof HTMLImageElement)
			LOUtil.themeIconWanted.delete(element);
		LOUtil.showIcon(element, name, imageIsLayoutCritical);

		let iconSet = LOUtil.themedIconSets.get(map);
		if (!iconSet) {
			const newSet: ThemedIconSet = {
				icons: new Set(),
				byElement: new WeakMap(),
				themeChanges: 0,
			};
			map.on('themechanged', () => LOUtil.refreshThemedIcons(newSet));
			LOUtil.themedIconSets.set(map, newSet);
			iconSet = newSet;
		}

		const known = iconSet.byElement.get(element);
		if (known) {
			known.name = name;
			known.imageIsLayoutCritical = imageIsLayoutCritical;
			return;
		}
		const icon = { element: new WeakRef(element), name, imageIsLayoutCritical };
		iconSet.icons.add(icon);
		iconSet.byElement.set(element, icon);
		LOUtil.themedIconCleanup.register(element, { icons: iconSet.icons, icon });
	}

	public static setUserImage(
		img: HTMLImageElement,
		map: any,
		viewId: number,
	): void {
		// set avatar image if it exist in user extract info.
		const defaultImage = LOUtil.getImageURL('user.svg');
		const viewInfo = map._viewInfo[viewId];
		if (
			viewInfo !== undefined &&
			viewInfo.userextrainfo !== undefined &&
			viewInfo.userextrainfo.avatar !== undefined
		) {
			// set user avatar.
			img.src = viewInfo.userextrainfo.avatar;
			// Track if error event is already bound to this image.
			img.addEventListener(
				'error',
				function () {
					img.src = defaultImage;
					LOUtil.checkIfImageExists(img, true);
				},
				{ once: true },
			);
			return;
		}
		img.src = defaultImage;
		LOUtil.checkIfImageExists(img, true);
	}

	public static getImageURL(imgName: string) {
		let defaultImageURL = LOUtil.getURL('images/' + imgName);

		// Check if the image name is in the commonItems list and return the normal image path
		if (LOUtil.isCommonForAllMode(imgName)) {
			return defaultImageURL;
		}

		const lang = LOUtil.getUILanguageCode();
		const hasLocalized = lang && LOUtil.localizedIcons[lang]?.includes(imgName);
		const iconLang = LOUtil.localeIconAlias[lang] || lang;

		if (window.prefs.getBoolean('darkTheme')) {
			if (hasLocalized)
				return LOUtil.getURL('images/dark/' + iconLang + '/' + imgName);
			return LOUtil.getURL('images/dark/' + imgName);
		}

		if (hasLocalized)
			return LOUtil.getURL('images/' + iconLang + '/' + imgName);

		const dummyEmptyImg =
			'data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNkYAAAAAYAAjCB0C8AAAAASUVORK5CYII=';
		defaultImageURL =
			LOUtil.isDarkModeItem(imgName) ? dummyEmptyImg : defaultImageURL;
		return defaultImageURL;
	}

	public static getIconNameOfCommand(name: string, noCommad?: boolean) {
		if (!name) return '';

		var alreadyClean = noCommad;
		var cleanName = name;

		// An icon theme link name can arrive here in place of a command name:
		// the engine sends the .ui icon-name of its toolbar items as e.g.
		// 'lc_insertfooter.svg'. Reduce it to the bare name, so that the skip
		// rules and the alias table below see the same thing they would see
		// for a command. Only the lc_/sc_ prefix marks such a link name, our
		// own icon files (e.g. statusbarmenu.svg) must not be touched here.
		//
		// The engine builds the link name of a parameterized command from the
		// command itself, escaping only a few characters, so e.g.
		// '.uno:StyleApply?Style:string=Bad&FamilyName:string=CellStyles'
		// arrives as 'lc_styleapply%3fstyle%3astring%3dbad&familyname%3astring%3dcellstyles.svg'.
		// Undo that escaping and send the result through the same encoding
		// as the command, so both end at the one file we ship for it.
		if (name.startsWith('lc_') || name.startsWith('sc_')) {
			cleanName = LOUtil.stripName(name.substring(3));
			if (cleanName.indexOf('%') >= 0) {
				try {
					cleanName = decodeURIComponent(cleanName);
				} catch (e) {
					// not a valid escape sequence, keep the name as sent
				}
				alreadyClean = false;
			}
		}

		if (!alreadyClean || alreadyClean !== true) {
			var prefixLength = '.uno:'.length;
			if (cleanName.substr(0, prefixLength) == '.uno:')
				cleanName = cleanName.substr(prefixLength);
			cleanName = encodeURIComponent(cleanName).replace(/%/g, '');
			cleanName = cleanName.toLowerCase();
		}

		// Skip icon lookup for numeric-only IDs (JSDialog artifacts like 1, 5, 65535),
		// core sr*/sc* resource IDs (like sr20006, sc20177), and JSDialog submenu
		// placeholder IDs (submenu1, submenu2, ...). We ship no icon under those
		// names; the engine sends the path of the icon of its theme for them.
		if (
			/^\d+$/.test(cleanName) ||
			/^sr\d+$/.test(cleanName) ||
			/^sc\d+$/.test(cleanName) ||
			/^submenu\d+$/.test(cleanName)
		)
			return '';

		// Skip icon lookup for overflow button pseudo-commands
		if (cleanName.startsWith('overflow-button-')) return '';

		// Strip 'sc_' prefix from sidebar controller command names
		// (core's small-command icon prefix that doesn't apply to COOL)
		if (cleanName.startsWith('sc_')) cleanName = cleanName.substring(3);

		var iconURLAliases: IconNameMap = {
			// lc_closemobile.svg is generated when loading in NB mode then
			// switch to compact mode: 1st hidden element in the top toolbar
			closemobile: 'closedocmobile',
			'sidebardeck.shapesdeck': 'basicshapes',
			backstage: 'file',
			'file-saveas': 'saveas',
			savegraphic: 'saveas',
			videobackground: 'insertmultimedia',
			insertvideobackground: 'insertmultimedia',
			saveimagetowopi: 'saveasremote',
			'home-search': 'recsearch',
			searchdialog3finitialfocusreplace3abool3dtrue: 'searchreplace',
			autofill3fcopy3abool3dtrue: 'copy',
			autofill3fcopy3abool3dfalse: 'fillseries',
			'addmb-menu': 'ok',
			closetablet: 'view',
			defineprintarea: 'menuprintranges',
			deleteprintarea: 'delete',
			sheetrighttoleft: 'pararighttoleft',
			duplicatesheet: 'duplicatepage',
			alignleft: 'leftpara',
			alignright: 'rightpara',
			alignhorizontalcenter: 'centerpara',
			alignblock: 'justifypara',
			formatsparklinemenu: 'insertsparkline',
			formatungroup: 'ungroup',
			insertdatecontentcontrol: 'datefield',
			editheaderandfooter: 'headerandfooter',
			insertfooter: 'insertpagefooter',
			exportas: 'saveas',
			insertheaderfooter: 'headerandfooter',
			previoustrackedchange: 'prevrecord',
			fieldtransparency: 'linetransparency',
			lb_glow_transparency: 'linetransparency',
			settransparency: 'linetransparency',
			field_transparency: 'linetransparency',
			selectionlanugagedefault: 'updateall',
			connectortoolbox: 'connectorlines',
			conditionalformatdialog: 'conditionalformatmenu',
			groupoutlinemenu: 'group',
			paperwidth: 'pagewidth',
			charspacing: 'spacing',
			fontworkcharacterspacingfloater: 'spacing',
			tablesort: 'datasort',
			spellcheckignoreall: 'spelling',
			spellonline: 'autospellcheck-on',
			autoformatapply: 'autoformat',
			autoformatredlineapply: 'trackchanges',
			deleterowbreak: 'delbreakmenu',
			alignmentpropertypanel: 'alignvcenter',
			cellvertcenter: 'alignvcenter',
			charbackcolor: 'backcolor',
			insertrowsafter: 'insertrowsmenu',
			insertobjectchart: 'drawchart',
			textpropertypanel: 'sidebartextpanel',
			textbodyparastyle: 'parastyle',
			spacepara15: 'linespacing',
			orientationdegrees: 'rotation',
			clearoutline: 'delete',
			docsign: 'editdoc',
			editmenu: 'editdoc',
			drawtext: 'text',
			inserttextbox: 'text',
			accepttrackedchanges: 'acceptchanges',
			accepttrackedchange: 'acceptchanges',
			chartlinepanel: 'linestyle',
			linepropertypanel: 'linestyle',
			xlinestyle: 'linestyle',
			listspropertypanel: 'outlinebullet',
			shadowpropertypanel: 'shadowed',
			incrementlevel: 'outlineleft',
			menurowheight: 'rowheight',
			menumargins: 'pagemargin',
			menuorientation: 'orientation',
			pageorientation: 'orientation',
			pagemargins: 'pagemargin',
			menupagesizescalc: 'pagesize',
			menupagesizeswriter: 'pagesize',
			setoptimalrowheight: 'rowheight',
			cellverttop: 'aligntop',
			scalignmentpropertypanel: 'aligntop',
			hyperlinkdialog: 'inserthyperlink',
			remotelink: 'inserthyperlink',
			remoteaicontent: 'sdrespageobjs',
			openhyperlinkoncursor: 'inserthyperlink',
			pageformatdialog: 'pagedialog',
			backgroundcolor: 'fillcolor',
			settabbgcolor: 'fillcolor',
			cellappearancepropertypanel: 'fillcolor',
			formatarea: 'fillcolor',
			glowcolor: 'fillcolor',
			sccellappearancepropertypanel: 'fillcolor',
			insertcolumnsafter: 'insertcolumnsmenu',
			insertnonbreakingspace: 'formattingmark',
			insertcurrentdate: 'datefield',
			insertdatefieldfix: 'datefield',
			insertdatefield: 'datefield',
			setparagraphlanguagemenu: 'spelldialog',
			spellingandgrammardialog: 'spelldialog',
			styleapply3fstyle3astring3ddefault26familyname3astring3dcellstyles:
				'fontcolor',
			fontworkgalleryfloater: 'fontworkpropertypanel',
			insertfieldctrl: 'insertfield',
			pagenumberwizard: 'insertpagenumberfield',
			entirerow: 'fromrow',
			insertcheckboxcontentcontrol: 'checkbox',
			cellvertbottom: 'alignbottom',
			insertcurrenttime: 'inserttimefield',
			inserttimefieldfix: 'inserttimefield',
			cancelformula: 'cancel',
			resetattributes: 'setdefault',
			tabledialog: 'tablemenu',
			insertindexesentry: 'insertmultiindex',
			paperheight: 'pageheight',
			masterslidespanel: 'masterslide',
			slidemasterpage: 'masterslide',
			tabledeletemenu: 'deletetable',
			insertcalctable: 'inserttable',
			removecalctable: 'deletetable',
			tabletotalrow: 'autosum',
			renamecalctable: 'renametable',
			handleduplicaterecords: 'removeduplicates',
			summarizewithpivot: 'datadatapilotrun',
			calculatedfieldrun: 'functiondialog',
			databasesettings: 'tabledesign',
			tracechangemode: 'trackchanges',
			showchanges: 'showtrackedchanges',
			commentchange: 'editannotation',
			deleteallannotation: 'deleteallnotes',
			tableeditpanel: 'tabledesign',
			tableautofitmenu: 'columnwidth',
			menucolumnwidth: 'columnwidth',
			hyphenation: 'hyphenate',
			validatedialogsa11y: 'validation',
			validatesidebara11y: 'validation',
			objectbackone: 'behindobject',
			deleteannotation: 'deletenote',
			areapropertypanel: 'chartareapanel',
			'downloadas-png': 'insertgraphic',
			decrementlevel: 'outlineright',
			acceptformula: 'ok',
			insertannotation: 'shownote',
			// the engine's generic info icon, shown beside a grammar message
			info_16: 'about',
			insertcomment: 'shownote',
			objecttitledescription: 'shownote',
			namegroup: 'shownote',
			incrementindent: 'leftindent',
			outlineup: 'moveup',
			charttypepanel: 'diagramtype',
			arrangeframemenu: 'arrangemenu',
			bringtofront: 'arrangemenu',
			scnumberformatpropertypanel: 'numberformatincdecimals',
			graphicpropertypanel: 'graphicdialog',
			rotateflipmenu: 'rotateleft',
			outlinedown: 'movedown',
			nexttrackedchange: 'nextrecord',
			toggleorientation: 'orientation',
			configuredialog: 'sidebar',
			modifypage: 'sidebar',
			parapropertypanel: 'paragraphdialog',
			tablecellbackgroundcolor: 'fillcolor',
			zoteroArtwork: 'zoteroThesis',
			zoteroAudioRecording: 'zoteroThesis',
			zoteroBill: 'zoteroThesis',
			zoteroBlogPost: 'zoteroThesis',
			zoteroBookSection: 'zoteroBook',
			zoteroCase: 'zoteroThesis',
			zoteroConferencePaper: 'zoteroThesis',
			zoteroDictionaryEntry: 'zoteroThesis',
			zoteroDocument: 'zoteroThesis',
			zoteroEmail: 'zoteroThesis',
			zoteroEncyclopediaArticle: 'zoteroThesis',
			zoteroFilm: 'zoteroThesis',
			zoteroForumPost: 'zoteroThesis',
			zoteroHearing: 'zoteroThesis',
			zoteroInstantMessage: 'zoteroThesis',
			zoteroInterview: 'zoteroThesis',
			zoteroLetter: 'zoteroThesis',
			zoteroMagazineArticle: 'zoteroThesis',
			zoteroWebpage: 'zoteroThesis',
			zoteroaddeditcitation: 'insertauthoritiesentry',
			zoteroaddnote: 'addcitationnote',
			zoterorefresh: 'updateall',
			zoterounlink: 'unlinkcitation',
			zoteroaddeditbibliography: 'addeditbibliography',
			zoteroeditbibliography: 'addeditbibliography',
			zoterosetdocprefs: 'formproperties',
			'sidebardeck.propertydeck': 'sidebar',
			// Fix issue #6145 by adding aliases for the PDF and EPUB icons
			// The fix for issues #6103 and #6104 changes the name of these
			// icons so map the new names to the old names.
			'downloadas-pdf': 'exportpdf',
			'downloadas-direct-pdf': 'exportdirectpdf',
			'downloadas-epub': 'exportepub',
			languagestatusmenu: 'languagemenu',
			cancelsearch: 'cancel',
			printoptions: 'print',
			togglesheetgrid: 'show',
			toggleprintgrid: 'printgrid',
			exportdirectpdf: 'exportpdf',
			textcolumnspropertypanel: 'entirecolumn',
			'sidebardeck.stylelistdeck': 'editstyle',
			assignlayout3fwhatlayout3along3d20: 'layout00',
			assignlayout3fwhatlayout3along3d0: 'layout01',
			assignlayout3fwhatlayout3along3d1: 'layout02',
			assignlayout3fwhatlayout3along3d3: 'layout03',
			assignlayout3fwhatlayout3along3d19: 'layout04',
			assignlayout3fwhatlayout3along3d32: 'layout05',
			assignlayout3fwhatlayout3along3d15: 'layout06',
			assignlayout3fwhatlayout3along3d12: 'layout07',
			assignlayout3fwhatlayout3along3d16: 'layout08',
			assignlayout3fwhatlayout3along3d14: 'layout09',
			assignlayout3fwhatlayout3along3d18: 'layout10',
			assignlayout3fwhatlayout3along3d34: 'layout11',
			assignlayout3fwhatlayout3along3d27: 'layout12',
			assignlayout3fwhatlayout3along3d28: 'layout13',
			assignlayout3fwhatlayout3along3d29: 'layout02',
			assignlayout3fwhatlayout3along3d30: 'layout03',
			insertpage3fwhatlayout3along3d20: 'layout00',
			insertpage3fwhatlayout3along3d0: 'layout01',
			insertpage3fwhatlayout3along3d1: 'layout02',
			insertpage3fwhatlayout3along3d3: 'layout03',
			insertpage3fwhatlayout3along3d19: 'layout04',
			insertpage3fwhatlayout3along3d32: 'layout05',
			insertpage3fwhatlayout3along3d15: 'layout06',
			insertpage3fwhatlayout3along3d12: 'layout07',
			insertpage3fwhatlayout3along3d16: 'layout08',
			insertpage3fwhatlayout3along3d14: 'layout09',
			insertpage3fwhatlayout3along3d18: 'layout10',
			insertpage3fwhatlayout3along3d34: 'layout11',
			insertpage3fwhatlayout3along3d27: 'layout12',
			insertpage3fwhatlayout3along3d28: 'layout13',
			insertpage3fwhatlayout3along3d29: 'layout02',
			insertpage3fwhatlayout3along3d30: 'layout03',
			graphicfilterinvert: 'graphicfilterinvert',
			graphicfilterpopart: 'graphicfilterpopart',
			graphicfilterremovenoise: 'graphicfilterremovenoise',
			graphicfiltersharpen: 'graphicfiltersharpen',
			graphicfiltersobel: 'graphicfiltersobel',
			effects: 'pictureeffectsmenu',
			showmultiplepages: 'multipageview',
			showtwopages: 'multipageview',
			fitwidthzoom: 'pagewidth',
			open: 'formularesfapopen',
			'exportas-pdf': 'exportpdf',
			'exportas-epub': 'exportepub',
			'exportas-md': 'downloadas-md',
			'fullscreen-drawing': 'presentation',
			endnotedialog: 'footnotedialog',
			updateallindexes: 'insertmultiindex',
			formatframemenu: 'framedialog',
			// Navigator content type toolbars. The engine gives the buttons that
			// repeat across those toolbars a per content type suffix to keep the
			// item idents unique, so they arrive here as separate names.
			'objecttitledescription-frames': 'shownote',
			'objecttitledescription-images': 'shownote',
			'objecttitledescription-oleobjects': 'shownote',
			'objecttitledescription-drawingobjects': 'shownote',
			'framedialog-more': 'framedialog',
			editbookmark: 'insertbookmark',
			fielddialog: 'insertfield',
			updatefields3funlocksoftfixed3abool3d1: 'updateall',
			navelement: 'navigator',
			switchtoedit: 'edit',
			insertformula: 'functiondialog',
			charttheme: 'themedialog',
			chartgradientpalette: 'gradientlinear',
			converttoeditableshape: 'changebezier',
		};
		if (iconURLAliases[cleanName]) {
			cleanName = iconURLAliases[cleanName];
		}

		return 'lc_' + cleanName + '.svg';
	}

	// The icons of our own for the icons of the engine that toolbar items and
	// images name by path, as the engine sends it in 'iconpath'. Most of these
	// paths name the icon by a resource id, which says nothing about its
	// purpose, and some differ only in the folder of their module.
	private static readonly engineIconPaths: IconNameMap = {
		// Impress Layouts panel, the same pictures as the layout menus show
		'sd/res/layout_empty.png': 'layout00',
		'sd/res/layout_head03.png': 'layout01',
		'sd/res/layout_head02.png': 'layout02',
		'sd/res/layout_head02a.png': 'layout03',
		'sd/res/layout_head01.png': 'layout04',
		'sd/res/layout_textonly.png': 'layout05',
		'sd/res/layout_head03b.png': 'layout06',
		'sd/res/layout_head03c.png': 'layout07',
		'sd/res/layout_head03a.png': 'layout08',
		'sd/res/layout_head02b.png': 'layout09',
		'sd/res/layout_head04.png': 'layout10',
		'sd/res/layout_head06.png': 'layout11',
		'sd/res/layout_vertical02.png': 'layout12',
		'sd/res/layout_vertical01.png': 'layout13',
		// Writer Navigator, master document and headings toolbars
		'sw/res/sc20171.png': 'movedown',
		'sw/res/sc20174.png': 'moveup',
		'sw/res/sc20172.png': 'outlineleft',
		'sw/res/sc20173.png': 'outlineright',
		'sw/res/sc20245.png': 'editdoc',
		'sw/res/sc20246.png': 'updateall',
		'sw/res/sc20247.png': 'swressc20247',
		'sw/res/sc20248.png': 'save',
		'sw/res/sc20177.png': 'insertpagefooter',
		'sw/res/sc20179.png': 'insertpageheader',
		'sw/res/sc20182.png': 'anchormenu',
		'sw/res/sc20183.png': 'setreminder',
		'sw/res/sc20233.png': 'ok',
		'sw/res/sc20234.png': 'swressc20234',
		'sw/res/sc20244.png': 'swressc20234',
		'sw/res/sc20236.png': 'swressc20236',
		// Writer quick find
		'sw/res/sr20006.png': 'searchdialog',
		// Style families of the styles deck, and the inspector
		'sw/res/sf01.png': 'parastyle',
		'sw/res/sf02.png': 'charstyle',
		'sw/res/sf03.png': 'framestyle',
		'sw/res/sf04.png': 'pagestyle',
		'sw/res/sf05.png': 'liststyle',
		'sw/res/sf06.png': 'tablestyle',
		'sw/res/sr20012.png': 'fontdialog',
		'sc/res/sf01.png': 'tablestyle',
		'sc/res/sf02.png': 'pagestyle',
		'sd/res/sf01.png': 'basicshapes',
		'sd/res/sf02.png': 'presentation',
		'res/sc05554.png': 'formatpaintbrush',
		'res/sc05555.png': 'stylenewbyexample',
		'res/sc05556.png': 'styleupdatebyexample',
		// Spelling dialog
		'edit-paste': 'paste',
		'accessories-character-map': 'insertsymbol',
		// Calc Navigator
		'sc/res/na03.png': 'dataranges',
		'sc/res/na05.png': 'firstrecord',
		'sc/res/na06.png': 'lastrecord',
		'sc/res/na011.png': 'outlinebullet',
		'sc/res/na010.png': 'showdetail',
		'sc/res/na07.png': 'scenarios',
		'sc/res/na09.png': 'inserthyperlink',
		'sc/res/dropurl.png': 'inserthyperlink',
		'sc/res/droplink.png': 'dragmodelink',
		'sc/res/dropcopy.png': 'copy',
		// Impress Navigator
		'sd/res/nv03.png': 'firstrecord',
		'sd/res/nv04.png': 'prevrecord',
		'sd/res/nv05.png': 'nextrecord',
		'sd/res/nv06.png': 'lastrecord',
		'sd/res/nv08.png': 'copy',
		'sd/res/nv09.png': 'dragmodelink',
		'sd/res/nv010.png': 'inserthyperlink',
		'sd/res/graphic.png': 'basicshapes',
		// Calc sidebar, cell borders and their line style
		'sc/res/sidebar/CellBorder.png': 'setborderstyle',
		'sc/res/sidebar/CellBorderLineStyle_005.png': 'linestyle',
		'sc/res/sidebar/CellBorderLineStyle_110.png': 'linestyle',
		'sc/res/sidebar/CellBorderLineStyle_250.png': 'linestyle',
		'sc/res/sidebar/CellBorderLineStyle_260.png': 'linestyle',
		'sc/res/sidebar/CellBorderLineStyle_400.png': 'linestyle',
		'sc/res/sidebar/CellBorderLineStyle_450.png': 'linestyle',
		'sc/res/sidebar/CellBorderLineStyle_500.png': 'linestyle',
		'sc/res/sidebar/CellBorderLineStyle_505.png': 'linestyle',
		'sc/res/sidebar/CellBorderLineStyle_750.png': 'linestyle',
		'sc/res/sidebar/CellBorder_Empty_18x18.png': 'fr01',
		'sc/res/sidebar/CellBorder_Left_18x18.png': 'fr02',
		'sc/res/sidebar/CellBorder_Right_18x18.png': 'fr03',
		'sc/res/sidebar/CellBorder_LeftAndRight_18x18.png': 'fr04',
		'sc/res/sidebar/CellBorder_Top_18x18.png': 'fr05',
		'sc/res/sidebar/CellBorder_Bottom_18x18.png': 'fr06',
		'sc/res/sidebar/CellBorder_TopAndBottom_18x18.png': 'fr07',
		'sc/res/sidebar/CellBorder_FourBorders_18x18.png': 'fr08',
		'sc/res/sidebar/CellBorder_All_18x18.png': 'borderall',
		'sc/res/sidebar/CellBorder_CrissCross_18x18.png': 'bordercrisscross',
		'sc/res/sidebar/CellBorder_LeftDiagonal_18x18.png': 'borderdiagdown',
		'sc/res/sidebar/CellBorder_RightDiagonal_18x18.png': 'borderdiagup',
		// Area sidebar, gradient types
		'svx/res/symphony/linear.png': 'gradientlinear',
		'svx/res/symphony/axial.png': 'gradientaxial',
		'svx/res/symphony/radial.png': 'gradientradial',
		'svx/res/symphony/ellipsoid.png': 'gradientellipsoid',
		'svx/res/symphony/Quadratic.png': 'gradientquadratic',
		'svx/res/symphony/Square.png': 'gradientsquare',
		// Paragraph sidebar, the images beside the spacings and indents
		'svx/res/symphony/spacing1.png': 'aboveparaspacing',
		'svx/res/symphony/spacing2.png': 'belowparaspacing',
		'svx/res/symphony/Indent4.png': 'beforetextindent',
		'svx/res/symphony/Indent3.png': 'aftertextindent',
		'svx/res/symphony/Indent2.png': 'firstlineindent',
		// Writer Insert Break dialog, the picture of the break type
		'sw/res/linebreak_none.png': 'swreslinebreak_none',
		'sw/res/linebreak_left.png': 'swreslinebreak_left',
		'sw/res/linebreak_right.png': 'swreslinebreak_right',
		'sw/res/linebreak_full.png': 'swreslinebreak_full',
		'sw/res/colbreak.png': 'swrescolbreak',
		'sw/res/pagebreak.png': 'swrespagebreak',
		// Query dialog, and the warning of saving the active sheet only
		'res/query.png': 'resquery',
		'help/warning_large.png': 'warningbox.svg',
		// Spelling dialog
		'vcl/res/infobox.png': 'infobox.svg',
		// Keep ratio of the position and size, in the sidebar and in dialogs
		'res/locked.png': 'reslocked',
		'res/unlocked.png': 'resunlocked',
		// The buttons that shrink a dialog to select a range
		'formula/res/refinp1.png': 'refinp1.svg',
		'formula/res/refinp2.png': 'refinp2.svg',
		'chart2/res/selectrange.png': 'refinp1.svg',
		// Chart error bar indicators, in the error bar panel and dialog
		'chart2/res/errorbothverti_30.png': 'errorbothverti_30.svg',
		'chart2/res/errorup_30.png': 'errorup_30.svg',
		'chart2/res/errordown_30.png': 'errordown_30.svg',
		'chart2/res/errorbothhori_30.png': 'errorbothhori_30.svg',
		'chart2/res/errorleft_30.png': 'errorleft_30.svg',
		'chart2/res/errorright_30.png': 'errorright_30.svg',
		// Animation sidebar Options (more properties) button
		'sfx2/res/symphony/sidebar-property-small.png': 'configuredialog',
	};

	// Resolve the icon path of a toolbar item or an image that the engine sent us, e.g.
	// 'sw/res/sc20245.png', to an icon of ours. Empty when we have none for it. A name in the
	// table is that of a command icon, a file name ending in .svg is used as it is.
	public static getIconNameOfIconPath(iconPath: string | undefined): string {
		const name = iconPath ? LOUtil.engineIconPaths[iconPath] : undefined;
		if (!name) return '';
		return name.endsWith('.svg') ? name : 'lc_' + name + '.svg';
	}

	// Resolve an icon file name that the engine sent us, e.g. a toolbar item
	// whose .ui icon-name is 'cmd/sc_insertfooter.png' arrives here as
	// 'lc_insertfooter.svg'. Those are icon theme link names, so they have to
	// go through the same alias table as the uno commands to end up at an icon
	// we actually ship. Returns an empty string when there is nothing to
	// request, in which case the caller should use the base64 fallback the
	// engine sends alongside the icon name.
	public static getIconNameOfIcon(iconFileName: string | undefined): string {
		if (!iconFileName) return '';

		// Anything without the size prefix is one of our own icon files, it is
		// already the name we ship it under.
		if (!iconFileName.startsWith('lc_') && !iconFileName.startsWith('sc_'))
			return iconFileName;

		return LOUtil.getIconNameOfCommand(iconFileName, true);
	}

	public static checkIfImageExists(
		imageElement: HTMLImageElement,
		imageIsLayoutCritical?: boolean,
	): void {
		const hasFallback = LOUtil.imagesWithFallback.has(imageElement);
		LOUtil.imagesWithFallback.set(imageElement, !!imageIsLayoutCritical);
		if (hasFallback) return;

		imageElement.addEventListener('error', function (e: any) {
			if (e.loUtilProcessed) {
				return;
			}

			if (
				imageElement.src &&
				imageElement.src.includes('/images/branding/dark/')
			) {
				imageElement.src = imageElement.src.replace(
					'/images/branding/dark/',
					'/images/dark/',
				);
				e.loUtilProcessed = true;
				return;
			}
			if (
				imageElement.src &&
				(imageElement.src.includes('/images/dark/') ||
					imageElement.src.includes('/images/branding/'))
			) {
				const wasBranding = imageElement.src.includes('/images/branding/');
				imageElement.src = imageElement.src.replace(
					'/images/dark/',
					'/images/',
				);
				imageElement.src = imageElement.src.replace(
					'/images/branding/',
					'/images/',
				);
				if (wasBranding && imageElement.classList.contains('icon-maskable'))
					LOUtil.publishIconURL(imageElement, imageElement.src);
				e.loUtilProcessed = true;
				return;
			}

			// Neither theme has the icon: drop any mask published for the missing SVG
			// and show the bitmap of the engine, or the icon of its theme, unless that
			// is what failed.
			LOUtil.clearIconMask(imageElement);
			const engineBitmap = LOUtil.engineBitmapFallbacks.get(imageElement);
			if (
				engineBitmap &&
				engineBitmap.bitmap &&
				imageElement.src !== engineBitmap.bitmap
			) {
				LOUtil.reportEngineBitmap(engineBitmap.source);
				imageElement.src = engineBitmap.bitmap;
				imageElement.style.display = '';
				e.loUtilProcessed = true;
				return;
			}
			const themeIcon =
				engineBitmap && !engineBitmap.bitmap ?
					LOUtil.themeIcons.get(engineBitmap.source)
				:	undefined;
			if (
				engineBitmap &&
				!engineBitmap.bitmap &&
				LOUtil.isThemeIconPath(engineBitmap.source) &&
				!(themeIcon && themeIcon.failed) &&
				!(themeIcon && imageElement.src === themeIcon.url)
			) {
				imageElement.style.display = '';
				LOUtil.showThemeIcon(imageElement, engineBitmap.source);
				e.loUtilProcessed = true;
				return;
			}

			if (LOUtil.imagesWithFallback.get(imageElement)) {
				imageElement.src =
					'data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNkYAAAAAYAAjCB0C8AAAAASUVORK5CYII=';
				// We cannot set visibility: hidden because that would hide
				// other attributes of the image, e.g. its border.
				e.loUtilProcessed = true;
				return;
			}

			imageElement.style.display = 'none';
			e.loUtilProcessed = true;
		});
	}

	/// oldFileName = Example.odt, suffix = new
	/// returns: Example_new.odt
	public static generateNewFileName(
		oldFileName: string,
		suffix: string,
	): string {
		const idx = oldFileName.lastIndexOf('.');
		if (idx == -1) {
			return oldFileName + suffix;
		}
		return oldFileName.substring(0, idx) + suffix + oldFileName.substring(idx);
	}

	public static commandWithoutIcon: string[] = [
		'InsertPageHeader',
		'InsertPageFooter',
		'FLD_COL_NUMBER',
		'MTR_FLD_COL_SPACING',
		'rows',
		'cols',
		'None',
	];

	public static existsIconForCommand(
		command: string,
		docType: string,
	): boolean {
		const commandName =
			command.startsWith('.uno:') ? command.substring('.uno:'.length) : command;
		const res = !LOUtil.commandWithoutIcon.find(function (el: string) {
			return el.startsWith(commandName);
		});
		if (commandName.indexOf('?') !== -1) {
			if (
				commandName.indexOf('SpellCheckIgnore') !== -1 ||
				commandName.indexOf('SpellCheckIgnoreAll') !== -1
			)
				return true;

			if (
				(docType === 'spreadsheet' || docType === 'presentation') &&
				commandName.indexOf('LanguageStatus') !== -1
			)
				return true;

			if (
				commandName ===
					'LanguageStatus?Language:string=Current_LANGUAGE_NONE' ||
				commandName ===
					'LanguageStatus?Language:string=Current_RESET_LANGUAGES' ||
				commandName ===
					'LanguageStatus?Language:string=Paragraph_LANGUAGE_NONE' ||
				commandName ===
					'LanguageStatus?Language:string=Paragraph_RESET_LANGUAGES'
			)
				return true;

			return false;
		}
		return res;
	}

	/// Searching in JSON trees for data with a given field.
	public static findItemWithAttributeRecursive(
		node: DOMObjectLike,
		idName: string,
		idValue: any,
	): DOMObjectLike | null {
		let found: DOMObjectLike | null = null;
		if (node[idName] === idValue) return node;
		if (node.children) {
			for (var i = 0; !found && i < node.children.length; i++)
				found = LOUtil.findItemWithAttributeRecursive(
					node.children[i],
					idName,
					idValue,
				);
		}
		return found;
	}

	/// Searching in JSON trees for an identifier and return the index in parent.
	public static findIndexInParentByAttribute(
		node: DOMObjectLike,
		idName: string,
		idValue: any,
	): number {
		if (node.children) {
			for (var i = 0; i < node.children.length; i++)
				if (node.children[i][idName] === idValue) return i;
		}
		return -1;
	}

	public static _doRectanglesIntersect(
		rectangle1: number[],
		rectangle2: number[],
	): boolean {
		// Format: (x, y, w, h).
		// Don't use equality in comparison, that's not an intersection.
		if (
			Math.abs(
				rectangle1[0] +
					rectangle1[2] * 0.5 -
					(rectangle2[0] + rectangle2[2] * 0.5),
			) <
			0.5 * (rectangle1[2] + rectangle2[2])
		) {
			if (
				Math.abs(
					rectangle1[1] +
						rectangle1[3] * 0.5 -
						(rectangle2[1] + rectangle2[3] * 0.5),
				) <
				0.5 * (rectangle1[3] + rectangle2[3])
			)
				return true;
			else return false;
		} else return false;
	}

	// Returns the intersecting area of 2 rectangles. Rectangle format: (x, y, w, h). Return format is the same or null.
	public static _getIntersectionRectangle(
		rectangle1: number[],
		rectangle2: number[],
	): number[] | null {
		if (this._doRectanglesIntersect(rectangle1, rectangle2)) {
			var x = rectangle1[0] > rectangle2[0] ? rectangle1[0] : rectangle2[0];
			var y = rectangle1[1] > rectangle2[1] ? rectangle1[1] : rectangle2[1];
			var w =
				rectangle1[0] + rectangle1[2] < rectangle2[0] + rectangle2[2] ?
					rectangle1[0] + rectangle1[2] - x
				:	rectangle2[0] + rectangle2[2] - x;
			var h =
				rectangle1[1] + rectangle1[3] < rectangle2[1] + rectangle2[3] ?
					rectangle1[1] + rectangle1[3] - y
				:	rectangle2[1] + rectangle2[3] - y;

			return [x, y, w, h];
		} else return null;
	}

	public static getFileExtension(map: any): string {
		const filename: string = map['wopi'].BaseFileName;
		const idx = filename.lastIndexOf('.');
		if (idx == -1) {
			return '';
		}
		return filename.substring(idx + 1);
	}

	/// Whether the document is a master document, which links its chapters
	/// from other files. The engine says so in the status, whatever the name
	/// of the file is.
	public static isMasterDocument(): boolean {
		return !!app.file.masterDocument;
	}

	public static isFileODF(map: any): boolean {
		var ext = LOUtil.getFileExtension(map);
		return (
			ext === 'odt' ||
			ext === 'odm' ||
			ext === 'ods' ||
			ext === 'odp' ||
			ext === 'odg' ||
			ext === 'fodt' ||
			ext === 'fods' ||
			ext === 'fodp' ||
			ext === 'fodg'
		);
	}

	// The Options dialog needs somewhere to read and write the settings it
	// shows. The apps carry their own store, reached through the native
	// bridge; in the browser it takes an integration that hands us a settings
	// endpoint, and plenty of integrations do not implement one. The apps
	// have to be answered before wopiSettingBaseUrl is consulted: they load
	// cool.html off disk with its placeholders unsubstituted, so the value
	// there is the literal "%WOPI_SETTING_BASE_URL%" and means nothing.
	// Without a persistable preference store the settings handler is not even
	// installed on the map, so map.settings would be undefined.
	public static canOpenSettings(): boolean {
		if (!window.prefs.canPersist) return false;
		if (window.detect(window.features.backstageOptionsNative)) return false;
		if (window.ThisIsAnApp) return true;
		return !!window.wopiSettingBaseUrl;
	}

	// Offer the AI assistant only when the user can get an answer out of it:
	// either a provider is configured already - centrally in coolwsd.xml, or
	// in the user's own settings - or they can still reach the Options dialog
	// to configure one. A guest can do neither.
	public static isAIAssistantAvailable(map: any): boolean {
		const wopi = map['wopi'];
		if (wopi.IsAnonymousUser) return false;
		// isAIConfigured starts out as the WOPI value and follows every
		// settings change, so a provider the user just removed takes the
		// entry point with it on the next rebuild.
		if (map.isAIConfigured) return true;
		return !wopi.DisableAISettings && LOUtil.canOpenSettings();
	}

	// The user setting that is 'true' when the user has turned the AI Assistant off.
	public static readonly aiAssistantTurnedOffPreference = 'aichat.turnedOff';

	public static isAIAssistantTurnedOff(): boolean {
		return window.prefs.getBoolean(
			LOUtil.aiAssistantTurnedOffPreference,
			false,
		);
	}

	// True when a provider is configured and the user has not turned the AI Assistant off.
	public static isAIAssistantOn(map: any): boolean {
		return !!map.isAIConfigured && !LOUtil.isAIAssistantTurnedOff();
	}

	public static containsDOMRect(
		viewRect: RectangleLike,
		rect: RectangleLike,
	): boolean {
		return (
			rect.top >= viewRect.top &&
			rect.right <= viewRect.right &&
			rect.bottom <= viewRect.bottom &&
			rect.left >= viewRect.left
		);
	}

	public static Rectangle = cool.Rectangle;
	public static createRectangle = cool.createRectangle;

	public static sanitize(
		html: string,
		profile: 'html' | 'svg' = 'html',
	): string {
		if (DOMPurify.isSupported) {
			if (profile === 'svg') {
				return DOMPurify.sanitize(html, {
					// Enable both SVG and HTML profiles to support HTML content inside foreignObject
					USE_PROFILES: { svg: true, svgFilters: true, html: true },
					ADD_TAGS: ['foreignObject'],
					// Allow ODF namespaced attributes used by LibreOffice SVG export.
					// See: core/filter/source/svg/svgexport.cxx for the full list.
					ADD_ATTR: [
						'ooo:background-visibility',
						'ooo:date-time-field',
						'ooo:date-time-format',
						'ooo:date-time-visibility',
						'ooo:display-name',
						'ooo:footer-field',
						'ooo:footer-visibility',
						'ooo:has-custom-background',
						'ooo:has-transition',
						'ooo:header-field',
						'ooo:id-list',
						'ooo:master',
						'ooo:master-objects-visibility',
						'ooo:name',
						'ooo:number-of-slides',
						'ooo:numbering-type',
						'ooo:page-number-visibility',
						'ooo:page-numbering-type',
						'ooo:slide',
						'ooo:slide-duration',
						'ooo:start-slide-number',
						'ooo:text-adjust',
						'ooo:use-positioned-chars',
					],
					// Allow HTML content inside foreignObject (for embedded video)
					// See: https://github.com/cure53/DOMPurify/issues/1002
					HTML_INTEGRATION_POINTS: { foreignobject: true },
				});
			}
			return DOMPurify.sanitize(html, { USE_PROFILES: { [profile]: true } });
		}
		return '';
	}

	// Paste handler for contenteditable fields that only store plain text
	// (comments): drop the source formatting right away, otherwise the
	// pasted text looks formatted until the field is saved and its markup
	// is dropped. insertText keeps the undo stack and fires 'input', which
	// the mention handling relies on.
	public static onPastePlainText(ev: ClipboardEvent): void {
		if (!ev.clipboardData) return;

		ev.preventDefault();
		const text = ev.clipboardData.getData('text/plain');
		if (text) document.execCommand('insertText', false, text);
	}

	// Turns arbitrary text into an HTML-safe string with no markup at all, unlike
	// sanitize above, which still lets safe markup (bold, links, ...) through.
	// Uses the browser's own serializer rather than a hand-written substitution:
	// setting textContent escapes the text as a text node, and reading innerHTML
	// back out gives that same text as HTML source.
	public static escapeHtml(text: string): string {
		const div = document.createElement('div');
		div.textContent = text;
		return div.innerHTML;
	}

	// Mirror data-cooltip onto aria-label so the accessible name
	// matches the visible tooltip, even when branding overrides
	// data-cooltip after load (e.g. to "Collabora Office"). When
	// branding also sets an href, target="_blank" takes effect and
	// the link opens a new tab, so announce that to screen readers.
	public static syncDocumentLogoAriaLabel(docLogo: HTMLElement): void {
		const syncAriaLabel = () => {
			const cooltip = docLogo.getAttribute('data-cooltip');
			let label;
			if (cooltip) {
				label =
					docLogo.getAttribute('href') ?
						_('{0} website, opens in new tab').replace('{0}', cooltip)
					:	cooltip;
			} else {
				label = _('file type icon');
			}
			docLogo.setAttribute('aria-label', label);
		};
		syncAriaLabel();
		new MutationObserver(syncAriaLabel).observe(docLogo, {
			attributes: true,
			attributeFilter: ['data-cooltip', 'href'],
		});
	}

	/**!
	 * Turn the file type icon into a control that opens the templates
	 * of the running application, which the backstage view filters down
	 * to the type of the open document. The icon is an anchor without an
	 * href, which the browser neither focuses nor activates from the
	 * keyboard, so the role, the tab stop and the Enter and Space keys
	 * are all set up here.
	 */
	public static openTemplatesFromDocumentLogo(
		docLogo: HTMLElement,
		map: any,
	): void {
		docLogo.setAttribute('role', 'button');
		docLogo.setAttribute('tabindex', '0');

		const openTemplates = () => {
			if (map && map.backstageView) map.backstageView.show('new');
		};

		docLogo.addEventListener('click', openTemplates);
		docLogo.addEventListener('keydown', (event: KeyboardEvent) => {
			if (event.key !== 'Enter' && event.key !== ' ') return;
			event.preventDefault();
			openTemplates();
		});
	}

	public static getDocumentLogoClass(docType: string) {
		let iconClass: string;
		let iconTooltip: string;
		if (docType === 'text') {
			iconClass = 'writer-icon-img';
			iconTooltip = 'Writer';
		} else if (docType === 'spreadsheet') {
			iconClass = 'calc-icon-img';
			iconTooltip = 'Calc';
		} else if (docType === 'presentation') {
			iconClass = 'impress-icon-img';
			iconTooltip = 'Impress';
		} else if (docType === 'drawing') {
			iconClass = 'draw-icon-img';
			iconTooltip = 'Draw';
		}

		return [iconClass, iconTooltip];
	}
}

app.LOUtil = LOUtil;
