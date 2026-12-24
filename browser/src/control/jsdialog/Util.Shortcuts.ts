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

/*
 * Shortcuts for the classic toolbar & the Notebookbar.
 *
 * UNO command shortcuts are generated from core's Accelerators.xcu by
 * scripts/unoshortcuts.py, and the build puts them into the page as JSON.
 */

declare var JSDialog: any;

// Non-UNO IDs that share a shortcut with a UNO (or findbar protocol)
// command.  Routing them through the locale-aware shortcut table keeps
// tooltips in sync with what the user actually has to press.
const UNO_ALIASES: Record<string, string> = {
	save: '.uno:Save',
	print: '.uno:Print',
	insertcomment: '.uno:InsertAnnotation',
	hyperlinkdialog: '.uno:HyperlinkDialog',
	inserthyperlink: '.uno:HyperlinkDialog',
	search: 'vnd.sun.star.findbar:FocusToFindbar',
	'home-search': 'vnd.sun.star.findbar:FocusToFindbar',
};

// Non-UNO IDs with explicit shortcuts not from Accelerators.xcu.
const EXPLICIT_ALIASES: Record<string, string> = {
	'keyboard-shortcuts': 'Ctrl+Shift+?',
	// The browser always binds Ctrl+F to open the find bar globally,
	// regardless of locale (locale-specific additional bindings are extra).
	// Do not use vnd.sun.star.findbar:FocusToFindbar here: its XCU entry
	// reflects the desktop shortcut, which differs from the browser binding
	// in some locales (e.g. German desktop uses Shift+Alt+F).
	find: 'Ctrl+F',
	switchtoedit: 'Ctrl+Shift+E',
};

// A shortcut by its command, such as 'Ctrl+B' by '.uno:Bold'. An empty string
// means that the command has no shortcut there.
type CommandShortcuts = Record<string, string>;

interface EngineShortcuts {
	/** en-US, where the document types agree. */
	common: CommandShortcuts;
	/** By document type, where en-US differs from common. */
	docTypes: Record<string, CommandShortcuts>;
	/** By language and document type, where the language differs from en-US. */
	languages: Record<string, Record<string, CommandShortcuts>>;
	/** By language, the translated names of Ctrl, Shift and Alt. */
	modifiers: Record<string, Record<string, string>>;
}

class ShortcutsUtil {
	public readonly engine: EngineShortcuts = JSON.parse(
		document.getElementById('init-uno-shortcuts')?.textContent ?? '',
	);

	// One map per document type, built the first time that type asks.
	private shortcutMaps: Map<string, Map<string, string>> = new Map();

	/** The document type the shortcuts are being asked about. */
	private docType(): string {
		const map = (window as any).app ? (window as any).app.map : null;
		return map && map._docLayer ? map._docLayer._docType : '';
	}

	private buildMap(docType: string): Map<string, string> {
		const shortcutMap = new Map<string, string>();

		// A later layer overrides the earlier ones.
		const layers = [
			this.engine.common,
			this.engine.docTypes[docType] || {},
			Util.getLanguageEntry(this.engine.languages)?.[docType] || {},
		];
		for (const layer of layers) {
			for (const [command, shortcut] of Object.entries(layer)) {
				shortcutMap.set(command, shortcut);
			}
		}

		// Aliases: non-UNO IDs that resolve to a UNO command's shortcut.
		for (const [alias, unoCmd] of Object.entries(UNO_ALIASES)) {
			const shortcut = shortcutMap.get(unoCmd);
			if (shortcut) {
				shortcutMap.set(alias, shortcut);
			}
		}

		// Explicit aliases not derived from the XCU.
		for (const [alias, shortcut] of Object.entries(EXPLICIT_ALIASES)) {
			shortcutMap.set(alias, shortcut);
		}

		return shortcutMap;
	}

	private map(): Map<string, string> {
		const docType = this.docType();
		let shortcutMap = this.shortcutMaps.get(docType);
		if (!shortcutMap) {
			shortcutMap = this.buildMap(docType);
			this.shortcutMaps.set(docType, shortcutMap);
		}
		return shortcutMap;
	}

	public hasShortcut(command: string): boolean {
		return !!this.map().get(command);
	}

	/**
	 * The shortcut of a UNO command in the document type and UI language at
	 * hand, as the engine writes it, such as 'Ctrl+Shift+F5'. Undefined if the
	 * command has none there.
	 */
	public getEngineShortcut(command: string): string | undefined {
		return this.map().get(command) || undefined;
	}

	/**
	 * Returns the text with appended shortcut for a given text and UNO Command.
	 * @param {string} text - The text to localize.
	 * @param {string} shortcut - The shortcut to localize.
	 * @returns {string} - The localized text with the shortcut.
	 */
	public localizeModifiers(text: string): string {
		const replacements = Util.getLanguageEntry(this.engine.modifiers);
		if (replacements) {
			for (const [eng, loc] of Object.entries(replacements)) {
				text = text.replace(eng, loc);
			}
		}
		return text;
	}

	public getTooltipLabel(text: string, command: string): string {
		const shortcut = this.getShortcutText(command);
		if (!shortcut) return text;

		return _(text).replace('~', '') + ' (' + shortcut + ')';
	}

	public getMenuLabel(text: string, command: string): string {
		const shortcut = this.getShortcutText(command);
		if (!shortcut) return text;

		return (
			_(text).replace('~', '') +
			' <span class="shortcut">' +
			shortcut +
			'</span>'
		);
	}

	/** Split "Bold (Ctrl+B)" into label and shortcut; null for "Font Color (Black)". */
	public splitTooltip(
		text: string,
	): { label: string; shortcut: string } | null {
		const found = /^(.*\S)\s*\(([^()]+)\)$/.exec(text);
		if (!found) return null;
		const modifiers = (
			'Ctrl+Shift+Alt+⌘+⌥+' + this.localizeModifiers('Ctrl+Shift+Alt')
		).split('+');
		const first = found[2].split('+')[0];
		const isShortcut =
			first === found[2] ? /^F\d+$/.test(first) : modifiers.includes(first);
		return isShortcut ? { label: found[1], shortcut: found[2] } : null;
	}

	/** One kbd element for all keys of a shortcut such as "Ctrl+B". */
	public createKeyCap(shortcut: string): HTMLElement {
		const macNames: Record<string, string> = {
			'⌘': _('Command'),
			'⌥': _('Option'),
		};
		const cap = document.createElement('kbd');
		// A "+" at the very end is the key itself, as in "Ctrl++".
		for (const key of shortcut.split(/\+(?=.)/)) {
			if (cap.hasChildNodes())
				window.L.DomUtil.create('span', 'kbd--plus', cap).textContent = '+';
			if (macNames[key]) {
				const symbol = window.L.DomUtil.create('span', '', cap);
				symbol.setAttribute('role', 'img');
				symbol.setAttribute('aria-label', macNames[key]);
				symbol.textContent = key;
			} else cap.append(key);
		}
		return cap;
	}

	/** Merge the help page's per-key kbd elements into one cap per shortcut. */
	public groupKeys(container: Element): void {
		// eslint-disable-next-line no-restricted-syntax -- help page markup that we ship
		container.innerHTML = container.innerHTML.replace(
			/<\/kbd><span class="kbd--plus"[^>]*>\+<\/span><kbd>/g,
			'+',
		);
		for (const key of Array.from(container.querySelectorAll('kbd')))
			key.replaceWith(this.createKeyCap(key.textContent || ''));
	}

	/**
	 * Return the locale-aware shortcut display string for a UNO command,
	 * or undefined if none is registered. On Mac, "Ctrl"/"Alt" are replaced
	 * with the corresponding Mac symbols.
	 */
	public getShortcutText(command: string): string | undefined {
		const shortcut = this.map().get(command);
		if (!shortcut) return undefined;
		return app.util.replaceCtrlAltInMac(this.localizeModifiers(shortcut));
	}
}

JSDialog.ShortcutsUtil = new ShortcutsUtil();
