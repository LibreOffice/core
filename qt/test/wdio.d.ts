/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

// Multiremote browser shape exposed by WDIO in every spec file.
declare const browser: {
	webEngine: WebdriverIO.Browser & {
		waitForCondition(
			predicate: () => boolean,
			opts?: {
				timeout?: number;
				interval?: number;
				timeoutMsg?: string;
			},
		): Promise<boolean>;
	};
	native: WebdriverIO.Browser;
};

// Globals available inside browser.execute() callbacks (browser-side).
interface Window {
	postMobileMessage(msg: string): void;
	// True when jsdialogs in the Qt shell render as their own native
	// windows; the application leaves it unset.
	enablePopoutDialogs?: boolean;
	// True once a .uno:CopySlide command has reported completion through
	// the map's 'commandresult' event; false while one is in flight.
	__slideCopyResultSeen?: boolean;
	// The preferences of the user, by key, such as "text.onboardingTourSeen".
	prefs: {
		set(key: string, value: string): void;
	};
}
declare const app: {
	map: {
		_docLoaded: boolean;
		// The document URL the page is bound to; a Save As rebinds it.
		options: { doc: string };
		// The loaded filter's default extension, from .uno:DocumentFormat.
		documentFormat?: string;
		getDocType(): string;
		on(
			event: string,
			handler: (e: { commandName: string }) => void,
		): void;
		off(
			event: string,
			handler: (e: { commandName: string }) => void,
		): void;
		fire(event: string, data?: unknown): void;
		// part is the part index, how is 0 deselect / 1 select / 2 toggle.
		selectPart(part: number, how: number, external: boolean): void;
		setPart(part: number): void;
		deselectAll(): void;
		isEditMode(): boolean;
		settings: {
			// Opens the Options dialog in an iframe.iframe-settings-modal.
			showSettingsDialog(target?: string): Promise<void>;
		};
		_enterEditMode(permission: string): void;
		sendUnoCommand(command: string, json?: unknown, force?: boolean): void;
		// Save the document. dontTerminateEdit keeps an in-progress cell edit;
		// dontSaveIfUnmodified skips the save when there are no edits.
		save(dontTerminateEdit: boolean, dontSaveIfUnmodified: boolean): void;
		_clip: {
			clearSelection(): void;
			setTextSelectionType(selectionType: string): void;
			_execCopyCutPaste(operation: string, cmd?: string): void;
		};
		_docLayer: {
			// Authoritative slide count, set from the server's partscount.
			_parts: number;
			_preview: {
				_pasteSlide(nPos?: number): Promise<void>;
			};
		};
		uiManager: {
			getCurrentMode(): string;
		};
		backstageView?: {
			show(tab?: 'home' | 'new' | 'saveas'): void;
			hide(): void;
			toggle(): void;
		};
		jsdialog: {
			dialogs: { [id: string]: unknown };
			close(id: string, sendCloseEvent: boolean, focusHandled?: boolean): boolean;
		};
	};
	impress: {
		getSelectedSlidesCount(): number;
	};
	dispatcher: {
		dispatch(action: string): void;
	};
	activeDocument?: {
		activeLayout?: {
			type: string;
			documentRectangles?: Array<unknown>;
			viewedRectangle?: { pWidth: number; pHeight: number };
		};
	};
	layoutingService: {
		hasTasksPending(): boolean;
		cancelFrame(): void;
		// Runs the oldest queued task; false when the queue is empty.
		runTheTopTask(): boolean;
		triggerDrainCallbacks(): void;
	};
	file: {
		// True while the document has edits the engine has not saved. Set from
		// the engine's .uno:ModifiedStatus notification.
		modified: boolean;
	};
	socket: {
		// Send one message of the protocol to the document.
		sendMessage(message: string): void;
	};
};
