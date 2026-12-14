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
 * L.Map.Settings.
 */

interface IFrameDialog {
	remove(): void;
	hasLoaded(): boolean;
	isFrameWindow(source: MessageEventSource | null): boolean;
	postMessage(message: any): void;
	show(): void;
}

// A question to the engine about one command: the promise that the dialog waits on, and the
// function that resolves it, which is null once the engine has answered.
interface EngineQuestion {
	promise: Promise<void>;
	resolve: (() => void) | null;
}

window.L.Map.mergeOptions({
	settings: true,
});

window.L.Map.Settings = window.L.Handler.extend({
	_iframeDialog: null as IFrameDialog | null,
	_url: '',
	// The questions to the engine, by command name.
	_questions: null as Map<string, EngineQuestion> | null,

	_getLocalSettingsUrl: function (): string {
		const settingsLocation: string = app.LOUtil.getURL(
			'adminIntegratorSettings.html',
		);
		return settingsLocation;
	},

	initialize: function (map: any): void {
		window.L.Handler.prototype.initialize.call(this, map);

		this._url = this._getLocalSettingsUrl();
		this._questions = new Map();
	},

	addHooks: function (): void {
		window.L.DomEvent.on(window, 'message', this.onMessage, this);
		this._map.on('commandvalues', this.onCommandValues, this);
		this._map.on('documentsettingsscope', this.sendSettingsScope, this);
		this._map.on('settingssaved', this.onSavedInAppWindow, this);
		// Asked for once the document is up, so the answer is in hand by the
		// time anyone opens the dialog.
		this._map.on('doclayerinit', this.askEngineForSettings, this);
		this._map.on('commandstatechanged', this.onCommandStateChanged, this);
	},

	removeHooks: function (): void {
		window.L.DomEvent.off(window, 'message', this.onMessage, this);
		this._map.off('commandvalues', this.onCommandValues, this);
		this._map.off('documentsettingsscope', this.sendSettingsScope, this);
		this._map.off('settingssaved', this.onSavedInAppWindow, this);
		this._map.off('doclayerinit', this.askEngineForSettings, this);
		this._map.off('commandstatechanged', this.onCommandStateChanged, this);
	},

	// The engine sends the Translate command's state anew once it has
	// applied a user's settings: what it says about the providers and the
	// checkers may have changed with it. Forget what it said, so the dialog
	// asks again when it next opens; an answer still on its way is kept.
	onCommandStateChanged: function (e: any): void {
		if (e.commandName !== '.uno:Translate') return;
		this.forgetEngineSettings();
	},

	forgetEngineSettings: function (): void {
		app.remoteGrammarCheckers = undefined;
		app.translationProviders = null;
		app.builtInDictionaries = undefined;
		for (const command of [
			'.uno:RemoteGrammarCheckers',
			'.uno:TranslationProviders',
			'.uno:BuiltInDictionaries',
		]) {
			const question = this._questions.get(command);
			if (question && !question.resolve) this._questions.delete(command);
		}
	},

	// Asks the engine for the values of a command whose answer is the same for
	// every document. They arrive in onCommandValues. A document asks over its
	// own connection. The start page has no document, so there the app asks
	// the engine, and the values come back as the reply to the call.
	_askEngine: function (command: string): void {
		if (!window.starterScreen) {
			app.socket.sendMessage('commandvalues command=' + command);
			return;
		}

		Promise.resolve(
			window.postMobileCall('GETGLOBALCOMMANDVALUES ' + command),
		).then((reply: any) => {
			let values = reply;
			if (typeof reply === 'string') {
				try {
					values = JSON.parse(reply);
				} catch {
					// An empty reply: the engine has no values. The caller's
					// timeout lets the dialog open without them.
					return;
				}
			}
			if (values && values.commandName === command)
				this.onCommandValues({
					commandName: values.commandName,
					commandValues: values.commandValues,
				});
		});
	},

	// Asks the engine for the three lists that the dialog shows.
	askEngineForSettings: function (): void {
		this.askEngineFor('.uno:SentenceCheckingPackages');
		this.askEngineFor('.uno:RemoteGrammarCheckers');
		this.askEngineFor('.uno:TranslationProviders');
	},

	// Resolves when the engine answers, so the dialog can wait for a late
	// reply rather than opening with an empty list. A command that was asked
	// for already gets the same promise.
	askEngineFor: function (command: string): Promise<void> {
		const asked = this._questions.get(command);
		if (asked) return asked.promise;

		let resolve!: () => void;
		const promise = new Promise<void>((r) => (resolve = r));
		const question: EngineQuestion = { promise, resolve };
		this._questions.set(command, question);
		this._askEngine(command);
		// The answer may never come. Give up rather than hold the dialog
		// shut.
		setTimeout(() => {
			// Answered, or asked again.
			if (this._questions.get(command) !== question || !question.resolve)
				return;
			this._questions.delete(command);
			resolve();
		}, 2000);
		return promise;
	},

	// Which sentence checking rule packages the engine has. A language with no
	// package installed gets no panel in the dialog. And how the remote
	// checkers and the translation providers are set up.
	onCommandValues: function (e: any): void {
		if (e.commandName === '.uno:SentenceCheckingPackages') {
			app.sentenceCheckingPackages =
				Array.isArray(e.commandValues) ? e.commandValues : [];
		} else if (e.commandName === '.uno:RemoteGrammarCheckers') {
			app.remoteGrammarCheckers =
				Array.isArray(e.commandValues) ? e.commandValues : [];
		} else if (e.commandName === '.uno:TranslationProviders') {
			app.translationProviders =
				e.commandValues && typeof e.commandValues === 'object' ?
					e.commandValues
				:	null;
		} else if (e.commandName === '.uno:BuiltInDictionaries') {
			app.builtInDictionaries =
				Array.isArray(e.commandValues) ? e.commandValues : [];
		}

		const question = this._questions.get(e.commandName);
		if (question && question.resolve) {
			question.resolve();
			question.resolve = null;
		}
	},

	removeIframe: function (): void {
		if (this._iframeDialog) this._iframeDialog.remove();
	},

	/**
	 * target: id of the element to scroll into the view when the dialog shows up
	 */
	showSettingsDialog: async function (target: string): Promise<void> {
		// Normally answered long before anyone opens this. An answer that
		// never came is asked for again here, rather than leaving the
		// sentence checker out of the dialog for the rest of the session.
		// The lists are asked for together, so the dialog waits at most one
		// timeout.
		const asked: Promise<void>[] = [];
		if (!app.sentenceCheckingPackages)
			asked.push(this.askEngineFor('.uno:SentenceCheckingPackages'));
		if (!app.remoteGrammarCheckers)
			asked.push(this.askEngineFor('.uno:RemoteGrammarCheckers'));
		if (!app.translationProviders)
			asked.push(this.askEngineFor('.uno:TranslationProviders'));
		if (!app.builtInDictionaries)
			asked.push(this.askEngineFor('.uno:BuiltInDictionaries'));
		await Promise.all(asked);

		// The page of an editor frame comes from the remote server. The Qt app and
		// the Windows app show the dialog in their own window for it.
		if (
			window.codaRemotePage &&
			(window.ThisIsTheQtApp || window.ThisIsTheWindowsApp)
		) {
			window.postMobileMessage('OPENSETTINGS' + (target ? ' ' + target : ''));
			return;
		}

		if (this._iframeDialog && this._iframeDialog.hasLoaded())
			this.removeIframe();

		// The dialog fills the Interface Settings in from the stored
		// browsersetting.json. Preference changes are batched before they are sent
		// there, so send what is still waiting and the dialog opens on the same
		// values the toolbar toggles show.
		window.prefs.sendPendingBrowserSettingsUpdate();

		const theme = window.prefs.getBoolean('darkTheme') ? 'dark' : 'light';

		const params: Array<Record<string, any>> = [
			{ ui_theme: theme },
			{ lang: window.langParam },
			{ mobile: window.mode.phoneView() },
			{ access_token: window.accessToken },
			{ access_token_ttl: window.accessTokenTTL },
			{ wopi_setting_base_url: window.wopiSettingBaseUrl },
			{ disable_ai_settings: this._map.wopi.DisableAISettings },
			{ show_left_nav: true },
			{ scroll_target: target },
			// Which sentence checking rule packages the engine has, so the
			// dialog offers a panel for each and none for the rest.
			{
				sentence_checking: JSON.stringify(app.sentenceCheckingPackages || []),
			},
			// The remote sentence checkers as the engine runs them, so the
			// dialog can show what is in force and which of it may be changed.
			{
				remote_checkers: JSON.stringify(app.remoteGrammarCheckers || []),
			},
			// The translation providers as the engine runs them, likewise.
			{
				translation_providers: JSON.stringify(app.translationProviders || null),
			},
			// Whether the document settings this document is running with are
			// this user's own, and whether a change made now would be felt
			// here at all, which is what the dialog explains.
			{ user_presets_applied: app.userPresetsApplied !== false },
			{ document_settings_live: app.documentSettingsLive !== false },
		];

		const options = {
			prefix: 'iframe-settings',
			modal: true,
			titlebar: _('Options'),
			modalButtons: [
				{
					id: 'iframe-settings-cancel',
					text: _('Cancel'),
					align: 'right',
				},
				{
					id: 'iframe-settings-save',
					text: _('Save'),
					align: 'right',
				},
			],
			dialogCssClass:
				'jsdialog-container ui-dialog lokdialog_container ui-widget-content',
			method: window.socketProxy ? 'post' : 'get',
		};

		this._iframeDialog = window.L.iframeDialog(
			this._url,
			params,
			null,
			options,
		);

		const cancelButton = document.getElementById('iframe-settings-cancel');
		const saveButton = document.getElementById('iframe-settings-save');

		window.L.DomEvent.on(
			cancelButton,
			'click',
			() => {
				this.removeIframe();
			},
			this,
		);

		window.L.DomEvent.on(
			saveButton,
			'click',
			() => {
				this._iframeDialog.postMessage({
					MessageId: 'settings-save-all',
				});
			},
			this,
		);
	},

	// People come and go while the dialog is open, and what a change here
	// would reach changes with them. Tell the dialog, so its note is about
	// the document as it is now.
	sendSettingsScope: function (): void {
		if (!this._iframeDialog || !this._iframeDialog.hasLoaded()) return;
		this._iframeDialog.postMessage({
			MessageId: 'settings-scope',
			user_presets_applied: app.userPresetsApplied !== false,
			document_settings_live: app.documentSettingsLive !== false,
		});
	},

	// The document types browsersetting.json groups the per-document view toggles
	// under.
	_docTypeSettingGroups: ['text', 'spreadsheet', 'presentation', 'drawing'],

	// Every setting, shared ones included, becomes this session's browser
	// settings and is handed to the server, which keeps a copy. The view toggles
	// of each document type are also kept as this browser's preferences, and
	// the open document takes on the ones of its own type at once. The layout,
	// the theme and screen reading are switched through the same calls their
	// own buttons make, so each is recorded the way the button records it. The
	// zoom and scrolling settings are read as a document opens and go on
	// applying at the next open. The layout goes first: switching it builds
	// the toolbars again and restores the sidebar from the preferences, and
	// the view toggles are then applied to the toolbars that are left.
	applyBrowserSettings: function (settings: Record<string, string>): void {
		// The record step below replaces the stored theme, so take the one in use now
		// while get() still returns it.
		const wasDark = window.prefs.getBoolean('darkTheme');
		window.prefs.recordStoredBrowserSettings(settings);

		const viewToggles: Record<string, string> = {};
		for (const [key, value] of Object.entries(settings)) {
			const group = key.substring(0, key.indexOf('.'));
			if (this._docTypeSettingGroups.includes(group))
				viewToggles[key] = String(value);
		}
		window.prefs.setMultiple(viewToggles);

		const uiManager = this._map.uiManager;
		let layoutSwitched = false;
		if (settings.compactMode !== undefined) {
			const mode = settings.compactMode === 'true' ? 'classic' : 'notebookbar';
			layoutSwitched = mode !== uiManager.getCurrentMode();
			if (layoutSwitched)
				uiManager.onChangeUIMode({ mode: mode, force: false });
		}
		if (settings.darkTheme === '') {
			// With no theme chosen, the system theme applies, and it can differ
			// from the theme the document showed before the save.
			const dark = window.prefs.seedDarkModeDefault();
			if (dark !== wasDark) uiManager.applyDarkMode(dark, false);
		} else if (settings.darkTheme !== undefined) {
			const dark = settings.darkTheme === 'true';
			if (dark !== wasDark) uiManager.applyDarkMode(dark, true);
		}
		// The lock goes first: locking turns screen reading on by itself, and
		// screen reading left locked stays on whatever the dialog saved.
		if (
			window.enableAccessibility &&
			settings.lockAccessibilityOn !== undefined
		)
			this._map.setAccessibilityLock(settings.lockAccessibilityOn === 'true');
		if (
			window.enableAccessibility &&
			settings.accessibilityState !== undefined &&
			!this._map._lockAccessibilityOn
		) {
			this._map.setAccessibilityState(settings.accessibilityState === 'true');
		}
		uiManager.applyViewPreferences(layoutSwitched);
	},

	onMessage: function (e: MessageEvent): void {
		// Only the settings dialog and this window itself send these:
		if (
			e.source !== window &&
			!(this._iframeDialog && this._iframeDialog.isFrameWindow(e.source))
		)
			return;
		if (typeof e.data !== 'string') return; // Some extensions may inject scripts resulting in load events that are not strings
		const data = JSON.parse(e.data);

		if (data.MessageId === 'settings-show') {
			this._iframeDialog.show();
		} else if (data.MessageId === 'settings-cancel') {
			this.removeIframe();
		} else if (data.MessageId === 'settings-ready') {
			// The words of the dictionaries are too long for the URL of the
			// dialog, so they come in a message of their own.
			this._iframeDialog.postMessage({
				MessageId: 'settings-builtin-dictionaries',
				dictionaries: app.builtInDictionaries || [],
			});
			this._iframeDialog.postMessage(data);
		} else if (data.MessageId === 'settings-save-complete') {
			this.removeIframe();
			// A document reads the document settings when it opens, so ask the
			// server to read them again. It does that only when this is the
			// one session on the document: with anyone else on it, the
			// settings in force are whoever opened it's and pulling them out
			// from under the others would be worse than waiting. The apps
			// apply the file as the shell writes it and have no such command.
			if (data.documentSettings && !window.ThisIsAnApp)
				app.socket.sendMessage('reloadconfig');
			// The remote checkers and the translation providers may have been
			// set up anew: what the engine said about them is stale. It is
			// asked again when the dialog next opens, and forgotten once more
			// when the engine reports the Translate command's state after it
			// has applied the settings.
			if (data.documentSettings) this.forgetEngineSettings();
			if (data.browserSettings) this.applyBrowserSettings(data.browserSettings);
			// updateviewsettings applies these to the session (e.g. AI credentials
			// so the AI assistant can authenticate). The apps persist settings
			// separately, through the native bridge.
			if (data.viewSettings) {
				app.socket.sendMessage(
					'updateviewsettings ' + JSON.stringify(data.viewSettings),
				);
			}
			// On the desktop app every provider request authenticates with the
			// API key, so a provider saved without one cannot answer and the
			// AI sidebar would only show failing requests. Point at the
			// missing key instead of opening the sidebar. Self-hosted
			// providers that accept keyless requests remain reachable through
			// a server, where the key stays optional.
			if (
				window.mode.isCODesktop() &&
				data.aiJustConfigured &&
				data.aiKeyMissing
			) {
				app.map.uiManager.showSnackbar(
					_('Settings saved. Add an API key to use the AI assistant.'),
				);
				app.map._aiJustConfigured = false;
				return;
			}
			app.map.uiManager.showSnackbar(_('Settings saved'));
			// Defer the View-tab / AI-sidebar payoff until isAIConfigured is
			// updated from the viewsetting: reply (see ServerConnectionService).
			app.map._aiJustConfigured = !!data.aiJustConfigured;
		}
	},

	// The app reports a save in its own Options window with this.
	// e.aiChange is 'aiconfigured', 'aikeymissing' or empty.
	onSavedInAppWindow: function (e: any): void {
		this.forgetEngineSettings();
		// A provider saved with no API key cannot answer in the desktop app.
		if (window.mode.isCODesktop() && e.aiChange === 'aikeymissing') {
			app.map.uiManager.showSnackbar(
				_('Settings saved. Add an API key to use the AI assistant.'),
			);
			app.map._aiJustConfigured = false;
			return;
		}
		app.map.uiManager.showSnackbar(_('Settings saved'));
		app.map._aiJustConfigured = e.aiChange !== '';
	},
});

if (window.prefs.canPersist) {
	window.L.Map.addInitHook('addHandler', 'settings', window.L.Map.Settings);
}
