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

/**
 * Type for the toolbar button configuration.
 */

interface ToolbarButton {
	type: string;
	uno: string;
	id: string;
	img: string;
	hint: string;
	postmessage: boolean;
	command?: string; // Optional because it's added later
	w2icon?: string; // Optional because it's added later
	text?: string; // Optional because it's added later
}

type UIMode = 'classic' | 'notebookbar';

// Presentation options for Impress
enum PresentFrom {
	Beginning = 'beginning',
	CurrentSlide = 'currentslide',
}

enum PresentView {
	FullScreen = 'fullscreen',
	Window = 'window',
}

// 'standard' shows group names, and 'one-row' shows each tab as one row of small buttons.
type NotebookbarLayout = 'standard' | 'one-row';

interface UIModeCommand {
	force?: boolean;
	mode: UIMode;
}

// Type of the 'statusindicator' event payload.
interface StatusIndicatorEvent {
	statusType: string;
}

/**
 * UIManager class – initializes UI elements (toolbars, menubar, ruler, etc.) and controls their visibility.
 */
class UIManager extends window.L.Control {
	mobileWizard: any = null;
	documentNameInput: any = null;
	blockedUI: any = false;
	busyPopupTimer: ReturnType<typeof setTimeout> | null = null;
	busyPopupShownAt: number | null = null;
	busyPopupFadeTimer: ReturnType<typeof setTimeout> | null = null;
	customButtons: any[] = []; // added by WOPI InsertButton
	hiddenButtons: { [key: string]: boolean } = {};
	// The ids of the notebookbar buttons that are disabled, each mapped to true.
	disabledButtons: { [key: string]: boolean } = {};
	hiddenCommands: { [key: string]: boolean } = {};
	// Hidden Notebookbar tabs.
	hiddenTabs: { [key: string]: boolean } = {};
	permissionViewMode?: PermissionViewMode;
	// The load and the AI configuration reply race to reach
	// initializeAIAssistant(); these let the later one act, once.
	private documentReadyForAI = false;
	private aiInitialStateApplied = false;
	// Guards the one-time reconciliation of an integrator-forced theme with
	// the server-stored user setting (see reconcileIntegratorThemeOverride).
	private integratorThemeReconciled = false;
	// The theme and the document background the engine was last given: the
	// values the load message carried, then whatever a later change sent it.
	// Undefined until the load message of the session is composed.
	private themeSentToCore: boolean | undefined = undefined;
	private notesPanelOpenedOnLoad: boolean = false;
	private backgroundSentToCore: boolean | undefined = undefined;
	// Live OS light/dark tracking in the browser (see the constructor and
	// followSystemDarkMode); null on native apps, which own dark mode.
	private colorSchemeQuery: MediaQueryList | null = null;
	private readonly HOME_TAB_ID = 'Home-tab-label';
	/// The layouting task that changes the notebookbar for an object active in place, while it
	/// waits to run. Null when none waits.
	private inPlaceNotebookbarTask: TaskId | null = null;
	/// The notebookbars of the kinds of document that can be active in place in the document, by
	/// document type, made the first time one of them is active.
	private inPlaceNotebookbars: Map<string, NotebookbarBase> = new Map();
	/// The notebookbar of the document and the tab it had selected, while the notebookbar of the
	/// kind of document active in place, docType, shows instead. Null while the notebookbar of the
	/// document shows.
	private documentNotebookbar: {
		notebookbar: NotebookbarBase;
		selectedTab: string;
		docType: string;
	} | null = null;

	/**
	 * Called when the UIManager control is added to the map.
	 * Initializes UI elements, clones original templates, and sets up event listeners.
	 * @param map - The Leaflet map instance.
	 * @returns A dummy container HTMLElement.
	 */
	onAdd(map: any) {
		this.map = map;
		this.notebookbar = null;
		if (!window.mode.isInteractivePreview()) {
			// Every time the UI mode changes from 'classic' to 'notebookbar'
			// the two below elements will be destroyed.
			// Here we save the original state of the elements, as provided
			// by server, in order to apply to them the same initialization
			// code when activating the 'classic' mode as if the elements are
			// initialized for the first time since the start of the application.
			// It is important to use the same initial structure provided by server
			// in order to keep a single place (server) of initial properties setting.
			this.map.toolbarUpTemplate = $('#toolbar-up')[0].cloneNode(true);
			this.map.mainMenuTemplate = $('#main-menu')[0].cloneNode(true);

			map.on('infobar', this.showInfoBar, this);
			map.on('legacyunoapinotice', this.showLegacyUnoApiSnackbarOnce, this);
			map.on('docloaded', this._onDocLoadedForLegacyUnoApiSnackbar, this);
			app.events.on('updatepermission', this.onUpdatePermission.bind(this));

			if (window.mode.phoneView()) {
				window.addEventListener('popstate', this.onGoBack.bind(this));

				// provide entries in the history we can catch to close the app
				history.pushState({context: 'app-started'}, 'app-started');
				history.pushState({context: 'app-started'}, 'app-started');
			}

			map.on('blockUI', this.blockUI, this);
			map.on('unblockUI', this.unblockUI, this);

			$('#toolbar-wrapper').on('click', (event) => {
				const target = event.target as HTMLElement;
				if (target.parentElement?.id === 'toolbar-up') // checks if clicked on empty part of the toolbar on tabbed view
					this.map.fire('editorgotfocus');
			});

		$('.main-nav').on('click', (event) => {
			const target = event.target as HTMLElement;
			if (target.parentElement?.nodeName === 'NAV' || // checks if clicked on an container of an element
				target.nodeName === 'NAV' || // checks if clicked on navigation bar itself
				target.parentElement?.id === 'document-titlebar') { // checks if clicked on the document titlebar container
				this.map.fire('editorgotfocus');}
		});
		const mainNav = document.querySelector('.main-nav') as HTMLElement;
		mainNav.setAttribute('aria-label', _('Main'));
		mainNav.addEventListener('wheel', function(e: WheelEvent) {
			const el = this as HTMLElement;

			// Allow default scroll for Shift + scroll or if not horizontally scrollable
			if (e.shiftKey || el.scrollWidth <= el.clientWidth) return;

			// Scroll horizontally
			this.scrollLeft += e.deltaY;

			// Prevent vertical scroll only within this element
			e.preventDefault();
		}, { passive: false });
		} else {
			$('.main-nav').hide();
		}
		this.map.on('updateviewslist', this.onUpdateViews, this);

		this.map['stateChangeHandler'].setItemValue('toggledarktheme', 'false');
		this.map['stateChangeHandler'].setItemValue('invertbackground', 'false');
		this.showNotebookbarLayoutState();
		this.map['stateChangeHandler'].setItemValue('showannotations', 'true');
		this.map['stateChangeHandler'].setItemValue('presenterconsole', 'false');
		this.map['stateChangeHandler'].setItemValue('presenttoall', 'false');
		this.map['stateChangeHandler'].setItemValue('multipageview', 'false');

		// View Changes menu: default to Hidden, sync with core state.
		this.map['stateChangeHandler'].setItemValue('viewchanges-hidden', 'true');
		this.map['stateChangeHandler'].setItemValue('viewchanges-inline', 'false');
		this.map['stateChangeHandler'].setItemValue('viewchanges-sidebyside', 'false');
		this.map['stateChangeHandler'].setItemValue('viewchanges-changesandoriginal', 'false');
		this.map['stateChangeHandler'].setItemValue('viewchanges', 'false');
		this.map.on('commandstatechanged', (e: any) => {
			if (e.commandName === '.uno:ShowTrackedChanges') {
				const isSideBySide =
					app.activeDocument?.activeLayout?.type === 'ViewLayoutCompareChanges';
				if (isSideBySide) return; // side-by-side mode manages its own state

				const isInline = e.state === 'true';
				this.map['stateChangeHandler'].setItemValue('viewchanges-inline', isInline ? 'true' : 'false');
				this.map['stateChangeHandler'].setItemValue('viewchanges-hidden', isInline ? 'false' : 'true');
				this.map['stateChangeHandler'].setItemValue('viewchanges', isInline ? 'true' : 'false');
			}
		});
		window.addEventListener('browsersettingchanged', () => {
			this.initDarkModeFromSettings();
		});
		// Cross-window live update: desktop windows share one profile, so a dark
		// mode change in another window fires a 'storage' event here. Drop the
		// cached value and re-apply from the (updated) localStorage. This is only
		// wanted on the desktop, where every window is the same user. In a browser
		// two tabs share localStorage but are independent views (often different
		// collaborating users), so syncing here would flip the other user's theme.
		if (window.mode.isCODesktop()) {
			window.addEventListener('storage', (e) => {
				if (e.key !== 'darkTheme') return;
				delete (window.prefs as any)._localStorageCache['darkTheme'];
				this.initDarkModeFromSettings();
				if (!window.starterScreen)
					this.refreshUIAfterThemeChange();
			});
		}
		// In the browser, follow the OS light/dark setting live while the user
		// has made no explicit choice. The native desktop app (CODA) owns dark
		// mode itself (through preferences.json); the mobile and WASM builds opt
		// out here for now.
		if (window.matchMedia && !window.mode.isCODesktop() && !window.ThisIsAnApp) {
			this.colorSchemeQuery = window.matchMedia('(prefers-color-scheme: dark)');
			this.colorSchemeQuery.addEventListener('change', () => {
				this.followSystemDarkMode();
			});
		}
	}

	/**
	 * Re-applies the OS light/dark setting after the desktop theme changed.
	 *
	 * A theme the user (or integrator) chose explicitly wins and is left alone.
	 * Otherwise the new OS mode is applied without persisting, so the pref stays
	 * "unset" and keeps tracking the OS. On a loaded document this goes through
	 * applyDarkMode so the canvas and core follow too (as a manual toggle does);
	 * on the starter screen there is no document, canvas or socket yet, so just
	 * restyle its UI through the normal init path.
	 */
	followSystemDarkMode(): void {
		if (window.prefs.hasExplicitDarkModePref())
			return;
		if (window.starterScreen) {
			delete (window.prefs as any)._localStorageCache['darkTheme'];
			this.initDarkModeFromSettings();
			return;
		}
		this.applyDarkMode(window.prefs.prefersDarkOS(), false);
	}

	// UI initialization

	/**
	 * Shows a tooltip attached to an element and auto-hides it after a timeout.
	 */
	showTimedTooltip(element: HTMLElement, text: string, timeMs: number): void {
		if (!element || !this.map.tooltip)
			return;

		this.map.tooltip.show(element, text);
		clearTimeout(this.map._timedTooltipTimeout);
		this.map._timedTooltipTimeout = setTimeout(() => {
			if (this.map.tooltip && this.map.tooltip._current === element) {
				this.map.tooltip.hide();
			}
		}, timeMs);
	}

	/**
	 * Shows a timed tooltip on an element and optionally plays the attention animation.
	 */
	showAttention(element: HTMLElement, text: string, animate: boolean, timeMs: number = 3000): void {
		this.showTimedTooltip(element, text, timeMs);

		if (animate && !element.classList.contains('attention')) {
			element.classList.add('attention');
			element.addEventListener('animationend', function () {
				element.classList.remove('attention');
			}, { once: true });
		}
	}

	/**
	 * Shows a timed tooltip on the view mode button and optionally plays the attention animation.
	 */
	showViewModeAttention(): void {
		// The tooltip tells the user to press the shortcut that starts editing, which is off here.
		if (!isModeSwitchingAllowed()) return;

		const permissionMode = this.permissionViewMode;
		const viewModeBtn = permissionMode && (permissionMode.viewModeDropdown || permissionMode.viewModeContainer);
		if (viewModeBtn) {
			const message = _('You are currently in View mode, press {0} to edit')
				.replace('{0}', JSDialog.ShortcutsUtil.getShortcutText('switchtoedit'));
			this.showAttention(viewModeBtn, message, true, 5000);
		}
	}

	/**
	 * Returns the current UI mode ("notebookbar" or "classic").
	 */
	getCurrentMode(): UIMode {
		// no notebookbar on mobile
		if (window.mode.phoneView())
			return 'classic';

		return this.shouldUseNotebookbarMode() ? 'notebookbar' : 'classic';
	}

	/**
	 * Returns if the highlight of column/row is enabled.
	 */
	getHighlightMode(): boolean {
		return window.prefs.getBoolean('ColumnRowHighlightEnabled', false);
	}

	/**
	 * Changes status of the highlight of column/row is enabled.
	 */
	setHighlightMode(newState: boolean): void {
		window.prefs.set('ColumnRowHighlightEnabled', newState);
		const highlightState = newState? 'true' : 'false';
		this.map['stateChangeHandler'].setItemValue('columnrowhighlight', highlightState);
		this._map.fire('commandstatechanged', {commandName : 'columnrowhighlight', state : highlightState});
	}

	/**
	 * Determines whether to use notebookbar mode based on user preferences.
	 */
	shouldUseNotebookbarMode(): boolean {
		const forceCompact = window.prefs.get('compactMode', null); // getBoolean() does not accept null as the default value
		// all other cases should default to notebookbar
		const shouldUseClassic = (window.userInterfaceMode === 'classic' && forceCompact == null) || forceCompact === 'true';
		return !shouldUseClassic;
	}

	// Dark mode toggle

	/**
	 * Switches the UI to light mode.
	 */
	loadLightMode(): void {
		document.documentElement.setAttribute('data-theme','light');
		this._map.fire('commandstatechanged', {commandName : 'toggledarktheme', state : 'false'});
		this.map.fire('darkmodechanged');
		this.reportThemeToIOSApp(false);
	}

	/**
	 * Switches the UI to dark mode.
	 */
	loadDarkMode(): void {
		document.documentElement.setAttribute('data-theme','dark');
		this._map.fire('commandstatechanged', {commandName : 'toggledarktheme', state : 'true'});
		this.map.fire('darkmodechanged');
		this.reportThemeToIOSApp(true);
	}

	/**
	 * Tells the iOS app which theme the web UI is now rendering.
	 */
	reportThemeToIOSApp(dark: boolean): void {
		if (window.ThisIsTheiOSApp)
			window.postMobileMessage('SETDARKMODE ' + dark);
	}

	/**
	 * Adjusts the canvas color after a mode change.
	 */
	setCanvasColorAfterModeChange(): void {
		if (app.sectionContainer) {
			app.sectionContainer.setBackgroundColorMode(false);

			if (this.map.getDocType() == 'spreadsheet') {
				app.sectionContainer.setClearColor(window.getComputedStyle(document.documentElement).getPropertyValue('--color-background-document'));
			} else {
				app.sectionContainer.setClearColor(window.getComputedStyle(document.documentElement).getPropertyValue('--color-canvas'));
			}

			//change back to it's default value after setting canvas color
			app.sectionContainer.setBackgroundColorMode(true);
		}
	}

	/**
	 * Sets the document background based on the activation flag.
	 */
	setDarkBackground(activate: boolean): void {
		var cmd = { 'NewTheme': { 'type': 'string', 'value': '' } };
		activate ? cmd.NewTheme.value = 'Dark' : cmd.NewTheme.value = 'Light';
		app.socket.sendMessage('uno .uno:InvertBackground ' + JSON.stringify(cmd));
		this.backgroundSentToCore = activate;
		this.initDarkBackgroundUI(activate);
	}

	/**
	 * Records the theme and the document background the load message carries, so
	 * that a later answer which differs from them can be sent to the engine.
	 */
	rememberThemeSentWithLoad(darkTheme: boolean, darkBackground: boolean): void {
		this.themeSentToCore = darkTheme;
		this.backgroundSentToCore = darkBackground;
	}

	/**
	 * Initializes UI changes related to the dark background.
	 */
	initDarkBackgroundUI(activate: boolean): void {
		document.documentElement.setAttribute('data-bg-theme', activate ? 'dark' : 'light');
		if (activate) {
			this._map.fire('commandstatechanged', {commandName : 'invertbackground', state : 'false'});
		}
		else {
			this._map.fire('commandstatechanged', {commandName : 'invertbackground', state : 'true'});
		}
		this.setCanvasColorAfterModeChange();

		// The grid line colour is a CSS variable that also depends on
		// data-bg-theme, so it needs to be re-read here too.
		if (app.sectionContainer && this.map.getDocType() === 'spreadsheet') {
			const calcGridSection = app.sectionContainer.getSectionWithName(app.CSections.CalcGrid.name);
			if (calcGridSection)
				calcGridSection.resetStrokeStyle();
		}
	}

	/**
	 * Applies background inversion (with an option to skip core changes).
	 */
	applyInvert(skipCore: boolean = false): void {
		// get the initial mode
		var backgroundDark = this.isBackgroundDark();

		if (skipCore) {
			this.initDarkBackgroundUI(backgroundDark);
		} else {
			this.setDarkBackground(backgroundDark);
		}
	}

	/**
	 * Returns whether the document background should be dark.
	 */
	isBackgroundDark(): boolean {
		// get the initial mode If document background is inverted or not
		var inDarkTheme = window.prefs.getBoolean('darkTheme');
		var darkBackgroundPrefName = 'darkBackgroundForTheme.' + (inDarkTheme ? 'dark' : 'light');
		var backgroundDark = window.prefs.getBoolean(darkBackgroundPrefName, inDarkTheme);
		return backgroundDark;
	}

	/**
	 * Toggles the background inversion setting.
	 */
	toggleInvert(): void {
		// get the initial mode
		var inDarkTheme = window.prefs.getBoolean('darkTheme');
		var darkBackgroundPrefName = 'darkBackgroundForTheme.' + (inDarkTheme ? 'dark' : 'light');
		var backgroundDark = window.prefs.getBoolean(darkBackgroundPrefName, inDarkTheme);

		// swap them by invoking the appropriate load function and saving the state
		if (backgroundDark) {
			window.prefs.set(darkBackgroundPrefName, false);
			this.setDarkBackground(false);
		}
		else {
			window.prefs.set(darkBackgroundPrefName, true);
			this.setDarkBackground(true);
		}
	}

	/**
	 * Toggles the overall dark mode setting and refreshes related UI components.
	 */
	toggleDarkMode(): void {
		const inDarkTheme = window.prefs.getBoolean('darkTheme');
		this.applyDarkMode(!inDarkTheme, true);
	}

	/**
	 * Applies the given dark or light mode to the UI, the core document and the
	 * canvas, then refreshes the related UI components.
	 *
	 * When persist is true the choice becomes the saved preference: it is
	 * written to storage and, on the desktop, handed to the native app which
	 * owns dark mode and mirrors it to the other open windows. When persist is
	 * false the rendering changes for this window only - the saved preference
	 * keeps its value and the other windows keep their theme. A presentation
	 * switches to light while it runs and passes false, so showing the slides
	 * neither overwrites the saved choice nor flips the other windows.
	 */
	applyDarkMode(dark: boolean, persist: boolean): void {
		if (persist) {
			window.prefs.set('darkTheme', dark);
		} else {
			// Keep prefs.get('darkTheme') returning the mode the rendering
			// helpers below need, without writing the shared storage that a
			// storage event would carry to the other windows.
			(window.prefs as any)._localStorageCache['darkTheme'] = dark ? 'true' : 'false';
		}

		if (dark)
			this.loadDarkMode();
		else
			this.loadLightMode();

		// The engine has no document to apply the theme to until the load
		// finishes, and a command that arrives earlier is answered with an error,
		// so the push waits for the document and the interface follows at once.
		const hasDocument = this.map._docLoaded;
		if (hasDocument)
			this.activateDarkModeInCore(dark);
		else
			this.map.on('docloaded', this.pushThemeOnDocumentLoad, this);

		// On the desktop the native app owns the saved dark-mode setting
		// (persists it and broadcasts it to the other windows).
		if (persist && window.mode.isCODesktop())
			window.postMobileMessage('SETDARKMODE ' + dark);

		this.applyInvert(!hasDocument);
		this.setCanvasColorAfterModeChange();
		this.refreshUIAfterThemeChange();
	}

	/**
	 * Reloads the icons and theme-dependent components after a mode change.
	 *
	 * The menubar and toolbar icons are images chosen per theme, so they have
	 * to be reloaded to match the new mode; CSS variables alone do not change
	 * them. A spreadsheet also needs its grid lines redrawn in the new colour.
	 */
	refreshUIAfterThemeChange(): void {
		// The interactive preview has no menubar or toolbar to repaint.
		if (!window.mode.isInteractivePreview() && !window.mode.phoneView())
			this.refreshAfterThemeChange();

		// Both app.sectionContainer and app.map._docLayer are absent when a theme
		// is applied very early (the integrator-override reconciliation runs while
		// the document is still loading, before the canvas sections exist). Test
		// the container first so its presence also shields the _docLayer access;
		// the grid section is built later with the already-set theme anyway, so
		// there is nothing to reset here yet.
		if (app.sectionContainer && app.map._docLayer._docType === 'spreadsheet') {
			const calcGridSection = app.sectionContainer.getSectionWithName(app.CSections.CalcGrid.name);
			if (calcGridSection)
				calcGridSection.resetStrokeStyle();
		}

		this.map.fire('themechanged');
	}

	/**
	 * Reconciles an integrator-forced UI theme with the server-stored user theme.
	 *
	 * An integrator can force a theme through ui_defaults (UITheme) together with
	 * SavedUIState=false. SavedUIState=false means "ignore the saved user state,
	 * use the integrator default", so the client honours the integrator theme in
	 * prefs.get(). But the core engine keeps applying the server-stored user
	 * theme through overrideDocOption, which is unaware of SavedUIState. The
	 * document content is then drawn in one theme while the canvas background
	 * uses the other; in Calc this leaves text on default-background cells
	 * unreadable, and it does not fix itself.
	 *
	 * Rather than teach core about SavedUIState, keep a single source of truth:
	 * since SavedUIState=false forbids the saved value from winning anyway, make
	 * the saved value match the integrator default. Persist it exactly as a user
	 * theme toggle would - applyDarkMode stores it on the server (so core's
	 * overrideDocOption now agrees) and pushes it to core live. The rest of the
	 * normal flow then continues unchanged.
	 *
	 * Returns true when it reconciled (and therefore already applied the theme).
	 */
	reconcileIntegratorThemeOverride(): boolean {
		if (this.integratorThemeReconciled || window.savedUIState)
			return false;

		const prefs = window.prefs as any;
		const integratorTheme = prefs._getUIDefault('darkTheme');
		if (integratorTheme === undefined)
			return false;

		// Only act on a genuine divergence. With no stored value the engine
		// already receives the integrator theme through the document load
		// command, so there is nothing to reconcile.
		const storedTheme = prefs._userBrowserSetting['darkTheme'];
		if (
			storedTheme === undefined ||
			storedTheme === '' ||
			storedTheme === integratorTheme
		)
			return false;

		this.integratorThemeReconciled = true;
		this.applyDarkMode(integratorTheme === 'true', true);
		return true;
	}

	/**
	 * Initializes dark mode based on user settings.
	 */
	initDarkModeFromSettings(): void {
		// If the integrator forces a theme that the server-stored user setting
		// contradicts, reconcile them first. When that happens applyDarkMode has
		// already applied the theme to the UI and the core engine, so there is
		// nothing left to do here.
		if (this.reconcileIntegratorThemeOverride())
			return;

		// With no explicit choice, follow the OS light/dark setting instead of
		// defaulting to light, so the document opens matching the desktop.
		// seedDarkModeDefault caches the OS value (without persisting) so every
		// getBoolean('darkTheme') caller agrees and the pref keeps tracking later
		// OS changes.
		var inDarkTheme = window.prefs.seedDarkModeDefault();

		if (inDarkTheme) {
			this.loadDarkMode();
		} else {
			this.loadLightMode();
		}

		// The starter screen has no document, canvas or socket yet, so there is
		// nothing to hand the engine.
		if (window.starterScreen) {
			this.applyInvert(true);
			return;
		}

		// In a browser the load message is composed before this object exists, so
		// the values it carried are left on the window.
		if (window.themeSentWithLoad) {
			if (this.themeSentToCore === undefined)
				this.themeSentToCore = window.themeSentWithLoad.theme;
			if (this.backgroundSentToCore === undefined)
				this.backgroundSentToCore = window.themeSentWithLoad.background;
		}

		// The engine has no document to apply either of these to until the load
		// finishes, and one that arrives earlier is answered with an error.
		if (!this.map._docLoaded) {
			this.map.on('docloaded', this.pushThemeOnDocumentLoad, this);
			this.applyInvert(true);
			return;
		}

		this.pushThemeToCore(inDarkTheme);
	}

	/**
	 * The theme is resolved at the moment this runs, because the settings can be
	 * answered again while the document is still loading.
	 */
	pushThemeOnDocumentLoad(e: { status: boolean }): void {
		if (!e.status) return;

		this.map.off('docloaded', this.pushThemeOnDocumentLoad, this);
		this.pushThemeToCore(window.prefs.seedDarkModeDefault());
	}

	/**
	 * Hands the engine the theme and the document background, each of them only
	 * when it differs from what the engine was last given.
	 */
	pushThemeToCore(inDarkTheme: boolean): void {
		// On the desktop the load-time render option doesn't reliably override the
		// engine's persisted theme, so apply it to the engine here too.
		//
		// In the browser the engine holds the theme the load message carried, which
		// the browser worked out from what it had at that moment. The server-stored
		// user settings arrive after that and win here, so this answer can be a
		// different one, and nothing else would ever correct the engine: it would
		// keep painting the document for a theme nobody is looking at, and put
		// white automatic text on a light background or a dark page under a light
		// window. Hand it the answer whenever the two differ.
		const pushTheme =
			window.mode.isCODesktop() || inDarkTheme !== this.themeSentToCore;
		if (pushTheme) this.activateDarkModeInCore(inDarkTheme);

		const pushBackground =
			window.mode.isCODesktop() ||
			this.isBackgroundDark() !== this.backgroundSentToCore;
		this.applyInvert(!pushBackground);
	}

	/**
	 * Informs the core system about the dark mode change.
	 */
	activateDarkModeInCore(activate: boolean): void {
		var cmd = { 'NewTheme': { 'type': 'string', 'value': '' } };
		activate ? cmd.NewTheme.value = 'Dark' : cmd.NewTheme.value = 'Light';
		app.socket.sendMessage('uno .uno:ChangeTheme ' + JSON.stringify(cmd));
		this.themeSentToCore = activate;
	}

	/**
	 * Shows a modal dialog asking to rename document.
	 */
	renameDocument(): void {
		// todo: does this need _('rename document)
		var docNameInput = this.documentNameInput;
		var fileName = this.map['wopi'].BaseFileName ? this.map['wopi'].BaseFileName : '';
		this.showInputModal('rename-modal', _('Rename Document'), _('Enter new name'), fileName, _('Rename'),
			(newName: string) => {
				docNameInput.documentNameConfirm(newName);
		});
	}

	/**
	 * Toggles WASM mode (if applicable).
	 */
	toggleWasm(): void {
		if (window.ThisIsTheEmscriptenApp) {
			//TODO: Should use the "external" socket.
			// app.socket.sendMessage('switch_request online');
		} else {
			app.socket.sendMessage('switch_request offline');
		}

		// Wait for Coolwsd to initiate the switch.
	}

	/**
	 * Setup menubar and the top toolbar.
	 */
	initializeMenubarAndTopToolbar(): void {
		if (window.mode.isInteractivePreview()) {
			return;
		}
		const enableNotebookbar = this.shouldUseNotebookbarMode();
		const phoneView = window.mode.phoneView();
		if (phoneView || !enableNotebookbar) {
			var menubar = new Menubar();
			this.map.menubar = menubar;
			this.map.addControl(menubar);
		}

		if (!phoneView && !enableNotebookbar)
			this.map.topToolbar = JSDialog.TopToolbar(this.map);

		this.permissionViewMode = new PermissionViewMode(this.map);
		this.permissionViewMode.init();

		app.UI.compactViewAccessibility.initialize();
	}

	/**
	 * Initializes basic UI components.
	 */
	initializeBasicUI(): void {
		app.console.debug('UIManager: initialize basic UI');

		// The UI mode comes from the settings and not from the document, so the header gets the
		// layout of its mode already while the document loads.
		if (!window.mode.isInteractivePreview())
			document.body.setAttribute('data-userInterfaceMode', this.getCurrentMode());

		this.initializeMenubarAndTopToolbar();

		// A presentation holds linked slides on every device.
		this.map.slideLinks = new SlideLinks(this.map);

		if (window.mode.phoneView()) {
			$('#toolbar-mobile-back').on('click', () => {
				this.enterReadonlyOrClose();
			});
		}

		if (!window.mode.phoneView() && !window.mode.isInteractivePreview()) {
			this.map.statusBar = JSDialog.StatusBar(this.map);

			this.map.sidebar = JSDialog.Sidebar(this.map);

			this.map.navigator = JSDialog.NavigatorPanel(this.map);

			this.map.slideImportPane = new SlideImportPane(this.map);
			this.map.slideLinkToolbar = new SlideLinkToolbar(this.map);

			this.map.paneExpander = new PaneExpander(this.map);
			this.map.paneSplitter = new PaneSplitter(this.map);

			this.map.formulaautocomplete = new FormulaAutoCompletePopup(this.map);
			this.map.formulausage = new FormulaUsagePopup(this.map);
			this.map.autofillpreviewtooltip = new AutoFillPreviewTooltip(this.map);
		}

		this.map.jsdialog = window.L.control.jsDialog();
		this.map.addControl(this.map.jsdialog);

		window.setupToolbar(this.map);

		if (!window.mode.isCODesktop() && !window.mode.isInteractivePreview()) {
			this.documentNameInput = window.L.control.documentNameInput();
			this.map.addControl(this.documentNameInput);
		}
		this.map.addControl(window.L.control.alertDialog());
		if (window.mode.phoneView()) {
			this.mobileWizard = window.L.control.mobileWizard();
			this.map.addControl(this.mobileWizard);
		}
		this.map.addControl(window.L.control.languageDialog());
		this.map.dialog = window.L.control.lokDialog();
		this.map.addControl(this.map.dialog);
		this.map.addControl(new ContextMenuControl());
		if (!window.mode.isInteractivePreview()) {
			this.map.userList = window.L.control.userList();
			this.map.addControl(this.map.userList);
			this.map.aboutDialog = JSDialog.aboutDialog(this.map);
		}

		if (window.L.Map.versionBar && window.allowUpdateNotification)
			this.map.addControl(window.L.Map.versionBar);

		const busyPopupOpenDelayMs = 700;
		const busyPopupMinimumMs = 500;

		var sendBusyPopup = (label: string) => {
			var json = {
				id: 'busypopup',
				jsontype: 'dialog',
				type: 'modalpopup',
				children: [
					{
						id: 'busycontainer',
						type: 'container',
						vertical: 'true',
						children: [
							{id: 'busyspinner', type: 'spinnerimg'},
							{id: 'busylabel', type: 'fixedtext', text: label}
						]
					}
				]
			};
			if (app.socket) {
				var builderCallback = function() { /* Do nothing. */ };
				app.socket._onMessage({textMsg: 'jsdialog: ' + JSON.stringify(json), callback: builderCallback});
				if (this.busyPopupShownAt === null)
					this.busyPopupShownAt = performance.now();
			}
		};

		var openBusyPopup = (label: string) => {
			this.busyPopupTimer = app.timerRegistry.setTimeout('busypopup-open', () => {
				this.busyPopupTimer = null;
				sendBusyPopup(label);
			}, busyPopupOpenDelayMs);
		};

		var sendBusyPopupFadeout = () => {
			this.busyPopupShownAt = null;
			var json = {
				id: 'busypopup',
				jsontype: 'dialog',
				type: 'modalpopup',
				action: 'fadeout'
			};
			if (app.socket)
				app.socket._onMessage({textMsg: 'jsdialog: ' + JSON.stringify(json)});
		};

		var cancelBusyPopupTimers = () => {
			if (this.busyPopupTimer !== null) {
				app.timerRegistry.clearTimeout(this.busyPopupTimer);
				this.busyPopupTimer = null;
			}
			if (this.busyPopupFadeTimer !== null) {
				app.timerRegistry.clearTimeout(this.busyPopupFadeTimer);
				this.busyPopupFadeTimer = null;
			}
		};

		var fadeoutBusyPopup = () => {
			cancelBusyPopupTimers();

			const shownMs = this.busyPopupShownAt === null ? busyPopupMinimumMs : performance.now() - this.busyPopupShownAt;
			if (shownMs >= busyPopupMinimumMs) {
				sendBusyPopupFadeout();
				return;
			}

			this.busyPopupFadeTimer = app.timerRegistry.setTimeout('busypopup-minimum', () => {
				this.busyPopupFadeTimer = null;
				sendBusyPopupFadeout();
			}, busyPopupMinimumMs - shownMs);
		};

		this.map.on('showbusy', (e: any) => {
			if (this.busyPopupShownAt !== null) {
				cancelBusyPopupTimers();
				sendBusyPopup(e.label);
				return;
			}
			fadeoutBusyPopup();
			openBusyPopup(e.label);
		});

		this.map.on('hidebusy', (e: any) => {
			fadeoutBusyPopup();
		});

		app.serverConnectionService.onBasicUI();
	}


	/// True while the busy popup is on screen or waiting for its delay to pass.
	isBusyPopupShownOrPending(): boolean {
		return this.busyPopupShownAt !== null || this.busyPopupTimer !== null;
	}

	initializeNonInteractiveUI() {
		app.console.debug('UIManager: initialize non-interactive basic UI');

		this.map.jsdialog = window.L.control.jsDialog();
		this.map.addControl(this.map.jsdialog);
		this.map.dialog = window.L.control.lokDialog();
		this.map.addControl(this.map.dialog);

		app.serverConnectionService.onBasicUI();
	}

	initializeBackstageView(): void {
		if (!window.detect(window.features.backstage))
			return;

		if (!this.map.jsdialog) {
			this.map.jsdialog = window.L.control.jsDialog();
			this.map.addControl(this.map.jsdialog);
		}

		if (!this.map.backstageView) {
			this.map.backstageView = new window.L.Control.BackstageView(this.map);
			console.log('UIManager: BackstageView created for starter mode');
		}

		console.log('UIManager: Showing BackstageView for starter mode');

		this.initDarkModeFromSettings();

		// Use requestAnimationFrame to ensure DOM is ready
		window.requestAnimationFrame(() => {
			if (this.map.backstageView) {
				this.map.backstageView.show();
			}
		});
	}

	/**
	 * Initializes specialized UI components based on the document type.
	 * @param docType - Document type (e.g. 'spreadsheet', 'presentation', 'text').
	 */
	initializeSpecializedUI(docType: string): void {
		app.console.debug('UIManager: initialize specialized UI for: ' + docType);
		if (window.mode.isInteractivePreview()) {
			this.disableComments();
			// The preview drops the menubar and the toolbars, but the document
			// canvas still needs the theme: data-bg-theme selects
			// --color-background-document, which is the background of every Calc
			// cell that has no fill of its own. Without it the canvas is cleared
			// with whatever colour was used last, so the sheet flickers between
			// grey and black and its text becomes unreadable.
			this.initDarkModeFromSettings();
			return;
		}

		const startWelcomePresentation = window.coolParams.get('welcome');

		// Return early when we are loading welcome slideshow
		if (startWelcomePresentation) {
			this.map.once('docloaded', () => {
				app.dispatcher.dispatch('presentinwindow');
			});
			this.map.slideShowPresenter = new SlideShow.SlideShowPresenter(
				this.map,
				window.enableAccessibility,
			);
			return;
		}

		var desktopView = window.mode.desktopView();
		var currentMode = this.getCurrentMode();
		var enableNotebookbar = currentMode === 'notebookbar' && !app.isReadOnly();
		var hasShare = this.map.wopi.EnableShare;

		document.body.setAttribute('data-userInterfaceMode', currentMode);
		document.body.setAttribute('data-docType', docType);

		if (hasShare)
			document.body.setAttribute('data-integratorSidebar', 'true');

		if (window.mode.phoneView()) {
			$('#mobile-edit-button').css('display', 'flex');
			this.map.mobileBottomBar = JSDialog.MobileBottomBar(this.map);
			this.map.mobileTopBar = JSDialog.MobileTopBar(this.map);
			this.map.mobileSearchBar = JSDialog.MobileSearchBar(this.map);
		} else {
			this.createNotebookbarControl(docType, enableNotebookbar);
			// makeSpaceForNotebookbar call in onUpdatePermission
		}

		if (window.detect(window.features.backstage)) {
			if (!this.map.backstageView) {
				this.map.backstageView = new window.L.Control.BackstageView(this.map);
				console.log('UIManager: BackstageView created and attached to map');
			} else {
				console.log('UIManager: BackstageView already exists');
			}
		} else {
			console.log('UIManager: Not a CODA app, skipping backstage view initialization');
		}

		if (!window.prefs.getBoolean(`${docType}.ShowToolbar`, true)) {
			this.collapseNotebookbar();
		}

		this.initDarkModeFromSettings();

		if (docType === 'presentation') {
			this.reportToggleState(
				'presenterconsole',
				this.shouldShowPresenterConsole(),
			);
			this.reportToggleState('presenttoall', this.shouldPresentToAll());
			this.map.notesPanel = JSDialog.NotesPanel(this.map);
			JSDialog.MessageRouter.flushPending('notespanel');
		}

		if (docType === 'spreadsheet') {
			this.sheetsBar = JSDialog.SheetsBar(this.map, desktopView || window.mode.tabletView());

			const formulabarRow = document.getElementById('formulabar-row');
			const spreadsheetToolbar = document.getElementById('spreadsheet-toolbar');
			spreadsheetToolbar?.classList?.remove('hidden');
			if (window.mode.phoneView() && formulabarRow && spreadsheetToolbar) {
				document.body.insertBefore(formulabarRow, spreadsheetToolbar);
				this.setMobileFormulaBarVisible(true);
			} else {
				formulabarRow?.classList?.remove('hidden');
			}
			this.map.formulabar = JSDialog.FormulaBar(this.map);
			JSDialog.MessageRouter.flushPending('formulabar');
			this.map.addressInputField = JSDialog.AddressInputField(this.map);
			JSDialog.MessageRouter.flushPending('addressinputfield');
			this.map.calcNotifications = new CalcNotifications(this.map);
			$('#toolbar-wrapper').addClass('spreadsheet');

			// remove unused elements
			window.L.DomUtil.remove(window.L.DomUtil.get('presentation-controls-wrapper'));
			const selectBackground = document.getElementById('selectbackground');
			if (selectBackground != null)
				selectBackground.parentNode?.removeChild(selectBackground);

			const highlightState = this.getHighlightMode()? 'true' : 'false';
			this.map['stateChangeHandler'].setItemValue('columnrowhighlight', highlightState);
			this._map.fire('commandstatechanged', {commandName : 'columnrowhighlight', state : highlightState});
		}

		if (this.map.isPresentationOrDrawing()) {
			// remove unused elements
			window.L.DomUtil.remove(window.L.DomUtil.get('spreadsheet-toolbar'));
			// Phones show the slide list alone. Elsewhere the slide toolbar sits under it.
			$('#presentation-controls-wrapper').css('display',
				window.mode.phoneView() ? 'block' : 'flex');
			this.initializeRuler();
			this.map.slideShowPresenter = new SlideShow.SlideShowPresenter(this.map, window.enableAccessibility);
			this.map.presenterConsole = new SlideShow.PresenterConsole(this.map, this.map.slideShowPresenter);
		}

		if (docType === 'text') {
			// remove unused elements
			window.L.DomUtil.remove(window.L.DomUtil.get('spreadsheet-toolbar'));
			window.L.DomUtil.remove(window.L.DomUtil.get('presentation-controls-wrapper'));
			const selectBackground = document.getElementById('selectbackground');
			if (selectBackground != null)
				selectBackground.parentNode?.removeChild(selectBackground);

			this.initializeRuler();
			this.initializeFormattingMarks();

			var showResolved = this.getBooleanDocTypePref('ShowResolved', true);
			if (showResolved === false)
				this.map.sendUnoCommand('.uno:ShowResolvedAnnotations');
			this.map.mention = new Mention(this.map);

			if (!window.mode.phoneView()) {
				// setup quickfind panel
				this.map.quickFindPanel = JSDialog.QuickFindPanel(this.map);
				this.map.addControl(this.map.quickFindPanel);
			}

			if (this.getStartCompareChanges()) {
				// Don't switch to the comparechanges view yet, first wait for the
				// initializationcomplete event, which fires after
				// app.activeDocument.fileSize is set, otherwise the tile manager
				// would discard valid tiles.
				const enterCompareChanges = (
					e: StatusIndicatorEvent,
				) => {
					if (e.statusType !== 'initializationcomplete') {
						return;
					}
					app.dispatcher.dispatch('viewchanges-sidebyside');
					this.map.off('statusindicator', enterCompareChanges);
				};
				this.map.on('statusindicator', enterCompareChanges);
			}
		}

		if (this.map.isPresentationOrDrawing() && (desktopView || window.mode.tabletView())) {
			JSDialog.PresentationBar(this.map);
			this.map.sidebarFromNotebookbar = JSDialog.SidebarFromNotebookbarPanel(this.map);
			this.map.cleanupSidebar = JSDialog.CleanupSidebar(this.map);
		}
		if (window.mode.tabletView() || window.mode.desktopView()) {
			this.map.navigator.initializeNavigator(docType);
		}

		if (docType !== 'spreadsheet') this.initializeComments();

		this.map.on('changeuimode', this.onChangeUIMode, this);
		const applyBrowserSetting = () => {
			this.onChangeUIMode({ mode: this.getCurrentMode(), force: true });
		};
		const applyBrowserSettingOnceLoaded = (e: { status: boolean }) => {
			if (!e.status) {
				return;
			}
			this.map.off('docloaded', applyBrowserSettingOnceLoaded);
			applyBrowserSetting();
		};
		window.addEventListener('browsersettingchanged', () => {
			// Settings that a connection gets before its document is loaded (as a reconnect does)
			// apply once it is loaded, as the UI then sends its commands to the engine:
			if (this.map._docLoaded) {
				applyBrowserSetting();
			} else {
				this.map.off('docloaded', applyBrowserSettingOnceLoaded);
				this.map.on('docloaded', applyBrowserSettingOnceLoaded);
			}
		});
		this.map.on('backstagehide', () => {
			setTimeout(() => {
				// Backstage toggled #document-container visibility; recalc the
				// layout via the resize handler (onResize resizes the canvas and
				// rebuilds the viewed rectangle).
				app.events.fire('resize', {});
				const docLayer = this.map._docLayer;
				if (docLayer && docLayer._docType === 'spreadsheet') {
					docLayer._resetClientVisArea();
					docLayer._requestNewTiles();
				}
			}, 0);
		});

		this.refreshTheme();

		var startFolloMePresntationGet = this.map.isPresentationOrDrawing();
		var presentationLeaderIdGet = this.map.isPresentationOrDrawing() && window.coolParams.get('presentationLeaderId');
		var startPresentationGet = this.map.isPresentationOrDrawing() && window.coolParams.get('startPresentation');
		if (this.map.wopi.PresentationLeader)
		{
			presentationLeaderIdGet = this.map.wopi.PresentationLeader;
		}
		// check for "presentation" dispatch event only after document gets fully loaded
		// in case if the leader is defined we have to wait a little longer to get the viewer info
		const startPresentation = () => {
			if (startPresentationGet === 'true' || startPresentationGet === '1') {
				app.dispatcher.dispatch('presentation');
			}
			else if (startFolloMePresntationGet) {
				const dispatchFollowPresentation = () => {
					app.dispatcher.dispatch('followpresentation');
					this.map.off('slideshowfollowon', dispatchFollowPresentation);
				}

				if (presentationLeaderIdGet !== ''){
					// we can start presentation and wait for the leader
					var myViewId = this.map._docLayer._viewId;
					if (!myViewId)
						return;
					var myViewData = this.map._viewInfo[myViewId];
					if (myViewData.userid === presentationLeaderIdGet) {
						app.dispatcher.dispatch('followmepresentation');
					}
					else {
						app.dispatcher.dispatch('followpresentation');
					}
				}
				else {
					// have to wait until we get all the leader slide details
					// if we start the follow me presentation directly then
					// it will start from beginning and not where the leader is
					// This also help with if the follow me presentation is not running
					this.map.on('slideshowfollowon', dispatchFollowPresentation);
				}
			}

			// docloaded event is fired multiple times, unfortunately
            // but presentation should start only once
			this.map.off('updateviewslist', startPresentation);
			this.map.off('docloaded', startPresentation);
		};
		if (presentationLeaderIdGet !== '')
			this.map.on('updateviewslist', startPresentation);
		else
			this.map.on('docloaded', startPresentation);
		this.map.contextToolbar = new ContextToolbar(this.map);
		app.onboardingTour = new OnboardingTourController();

		this.map.once('docloaded', () => {
			this.showAccessibilityStatementNotice();
		});

		app.serverConnectionService.onSpecializedUI(docType);
	}

	/**
	 * Tells the reader of a small screen that this view is not fully
	 * accessible, and offers the accessibility statement of the deployment.
	 * The statement URL comes from --with-accessibility-statement-url. It is
	 * empty unless the deployment sets one, and then there is nothing to say.
	 */
	showAccessibilityStatementNotice(): void {
		if (!window.mode.phoneView()) return;

		const url = window.accessibilityStatementUrl;
		if (!url) return;

		AccessibilityNotice.show(url);
	}

	/**
	 * Initializes the heavy components which require core side to work.
	 * Scheduled to be executed after we do first tiles requests to not
	 * block the document content rendering on a load.
	 * @returns True when the engine was asked to show the sidebar.
	 */
	initializeLateComponents(): boolean {
		app.console.debug('UIManager: late components init');
		const sidebarRequested = this.initializeSidebar();
		this.initializeNavigator();
		this.initializeNotesPanel();
		this.initializeQuickFindInCore();
		return sidebarRequested;
	}

	// Brings the open document in line with the stored view preferences of its document type.
	applyViewPreferences(lateComponentsRestored: boolean = false): void {
		const docType = this.map.getDocType();

		if (docType !== 'spreadsheet') {
			const state = this.map['stateChangeHandler'].getItemValue('showannotations');
			const shown = state === 'true' || state === true;
			const show = this.getBooleanDocTypePref('ShowAnnotations', true);
			if (show !== shown) this.map.showComments(show);
		}

		if (this.map.statusBar) {
			const show = this.getBooleanDocTypePref('ShowStatusbar', true);
			if (show !== this.isStatusBarVisible()) {
				if (show) this.showStatusBar();
				else this.hideStatusBar();
			}
		}

		// The ruler exists once initializeRuler has run, on desktop and tablet in
		// edit mode.
		if (app.UI.horizontalRuler) {
			const show = this.getBooleanDocTypePref('ShowRuler', window.mode.isCODesktop());
			if (show !== this.isRulerVisible()) {
				if (show) this.showRuler();
				else this.hideRuler();
			}
		}

		if (docType === 'text')
			this.sendToggleCommandFor('.uno:ControlCodes', this.getBooleanDocTypePref('ShowFormattingMarks', false));
		this.sendToggleCommandFor('.uno:SpellOnline', this.getBooleanDocTypePref('spellOnline', docType !== 'spreadsheet'));

		if (lateComponentsRestored) return;
		if (!window.mode.desktopView() || window.mode.isInteractivePreview()) return;

		if (this.map.navigator) {
			const show = this.isNavigatorPreferred();
			if (this.map.isPresentationOrDrawing()) {
				// The panel holds the slide list beside the navigator, so the
				// preference opens and closes the whole panel.
				if (show !== this.map.navigator.isNavigationPanelVisible()) {
					if (show) this.map.navigator.showOnSavedTab();
					else this.map.navigator.closePanel();
				}
			} else if (show !== !!app.showNavigator) {
				// The argument sets the panel to the wanted state, even if app.showNavigator is stale.
				this.map.sendUnoCommand('.uno:Navigator?Navigator:bool=' + show);
			}
		}

		if (this.map.sidebar) {
			const show = this.getBooleanDocTypePref('ShowSidebar', true);
			if (!show) {
				if (this.map.sidebar.isVisible()) app.socket.sendMessage('uno .uno:SidebarHide');
			} else {
				const deck = this.preferredSidebarDeck();
				// The deck command shows the sidebar first when it is closed, and
				// switches the deck when another one is open.
				if (!this.map.sidebar.isVisible() || this.map.sidebar.deckState.activeDeckId !== deck)
					this.map.sendUnoCommand(this.map.sidebar.commandForDeck(deck));
			}
		}
	}

	reportToggleState(name: string, on: boolean): void {
		const state = on ? 'true' : 'false';
		this.map['stateChangeHandler'].setItemValue(name, state);
		this.map.fire('commandstatechanged', {commandName : name, state : state});
	}

	private sendToggleCommandFor(command: string, wanted: boolean): void {
		const state = this.map['stateChangeHandler'].getItemValue(command);
		if (state !== 'true' && state !== 'false') return;
		if ((state === 'true') !== wanted) this.map.sendUnoCommand(command);
	}

	/**
	 * The decks besides the properties deck that can be restored, as
	 * preference name and command, in order of preference.
	 */
	private restorableSidebarDecks(): [string, string][] {
		return this.map.getDocType() === 'presentation'
			? [['SdCustomAnimationDeck', '.uno:CustomAnimation'],
				['SdMasterPagesDeck', '.uno:MasterSlidesPanel']]
			: [['StyleListDeck', '.uno:SidebarDeck.StyleListDeck'],
				['A11yCheckDeck', '.uno:SidebarDeck.A11yCheckDeck']];
	}

	/**
	 * The sidebar deck the stored preferences ask for, in the order a document
	 * restores them as it opens; the properties deck when none is asked for.
	 */
	private preferredSidebarDeck(): string {
		const found = this.restorableSidebarDecks().find(([pref]) =>
			this.getBooleanDocTypePref(pref, false));
		return found ? found[0] : 'PropertyDeck';
	}

	/**
	 * Reopens the navigator panel on start when the saved state asks for it.
	 * The navigator is the panel on the left of the document and is separate
	 * from the sidebar on the right, so its restore does not depend on
	 * whether the sidebar is shown.
	 */
	initializeNavigator(): void {
		if (!window.mode.desktopView()) return;

		// A presentation or drawing opens the panel on its slide list as the
		// document layer starts, and the navigator in it is opened on request.
		if (this.map.isPresentationOrDrawing()) return;

		// The panel starts closed, so open it only when the saved state wants
		// the navigator open. The argument opens it, and leaves an open panel
		// open when this runs again for the same view.
		if (this.isNavigatorPreferred())
			app.socket.sendMessage('uno .uno:Navigator?Navigator:bool=true');
	}

	initializeNotesPanel(): void {
		if (this.notesPanelOpenedOnLoad) return;
		if (!this.canOpenNotesPanelOnLoad()) return;

		this.notesPanelOpenedOnLoad = true;
		if (this.getBooleanDocTypePref('ShowNotesPanel', true))
			this.map.notesPanel.setOpen(true);
	}

	/// The notes pane opens on load on a desktop, in edit mode, while the view shows slides
	/// rather than the handout page.
	private canOpenNotesPanelOnLoad(): boolean {
		if (!this.map.notesPanel || !window.mode.desktopView()) return false;
		return this.map.isEditMode() && !(app.impress && app.impress.notesMode);
	}

	/**
	 * Whether the stored preferences have the engine open the sidebar as the
	 * document loads, on the properties deck or on a deck saved as open.
	 */
	private sidebarOpensOnLoad(): boolean {
		if (!window.mode.desktopView() || window.mode.isInteractivePreview()) return false;
		if (app.file.disableSidebar || this.map.isReadOnlyMode()) return false;
		if (!this.getBooleanDocTypePref('ShowSidebar', true)) return false;

		return this.getBooleanDocTypePref('PropertyDeck', true)
			|| !!this.storedSidebarDeckCommand();
	}

	/**
	 * The command of the deck that the stored preferences of the document type
	 * reopen as the document loads, besides the properties deck. Empty when
	 * they name no such deck.
	 */
	private storedSidebarDeckCommand(): string {
		const decks = this.restorableSidebarDecks();
		// The slide transition deck is only restored as the document loads.
		if (this.map.getDocType() === 'presentation')
			decks.unshift(['SdSlideTransitionDeck', '.uno:SlideChangeWindow']);
		const found = decks.find(([pref]) => this.getBooleanDocTypePref(pref, false));
		return found ? found[1] : '';
	}

	/**
	 * Opens the sidebar and the notes pane of a presentation empty, at their
	 * final size, when the stored preferences will have the engine fill them.
	 * The canvas then takes its final size before the first slide is drawn,
	 * and the engine content arrives later into panes that already have it.
	 */
	reservePanesForLoad(): void {
		if (this.map.getDocType() !== 'presentation') return;

		const reserveSidebar = !!this.map.sidebar && this.sidebarOpensOnLoad();
		const reserveNotes = this.canOpenNotesPanelOnLoad()
			&& this.getBooleanDocTypePref('ShowNotesPanel', true);
		if (!reserveSidebar && !reserveNotes) return;

		app.layoutingService.appendLayoutingTask(() => {
			if (reserveSidebar && !this.map.sidebar.isVisible())
				this.map.sidebar.showSidebar();
			if (reserveNotes) this.map.notesPanel.reserveSpace();
		});
	}

	/**
	 * Whether the stored preference of the document type wants the navigator
	 * panel open. A presentation or drawing keeps its slide list in that panel,
	 * so there the panel is open unless the user turned it off.
	 */
	isNavigatorPreferred(): boolean {
		return this.getBooleanDocTypePref('ShowNavigator', this.map.isPresentationOrDrawing());
	}

	/**
	 * Initializes the sidebar based on saved state and preferences.
	 * @returns True when the engine was asked to show the sidebar.
	 */
	initializeSidebar(): boolean {
		this.documentReadyForAI = true;
		let sidebarRequested = false;

		// Hide the sidebar on start if saved state or UIDefault is set.
		if (window.mode.desktopView() && !window.mode.isInteractivePreview()) {
			var showSidebar = this.getBooleanDocTypePref('ShowSidebar', true);
			const requestSidebar = () => {
				app.socket.sendMessage('uno .uno:SidebarShow');
				sidebarRequested = true;
			};

			if (showSidebar && this.getBooleanDocTypePref('PropertyDeck', true)) {
				requestSidebar();
				this.map.sidebar.setAsInitialized();
			}

			const deckCommand = showSidebar ? this.storedSidebarDeckCommand() : '';
			if (deckCommand) {
				requestSidebar();
				app.socket.sendMessage('uno ' + deckCommand);
				this.map.sidebar.setupTargetDeck(deckCommand);
			}

			if (showSidebar)
				this.map.sidebar.setAsInitialized();
			else
				app.socket.sendMessage('uno .uno:SidebarHide');
		}
		else if (window.mode.isChromebook() || window.mode.phoneView() || window.mode.tabletView()) {
			// HACK - currently the sidebar shows when loaded,
			// with the exception of mobile phones & tablets - but
			// there, it does not show only because they start
			// with read/only mode which hits an early exit in
			// _launchSidebar() in Control.LokDialog.js
			// So for the moment, let's just hide it on
			// Chromebooks early
			app.socket.sendMessage('uno .uno:SidebarHide');
		}

		this.initializeAIAssistant();
		return sidebarRequested;
	}

	/**
	 * coolwsd.xml's ai.show_ai_sidebar answers for the instance, the
	 * integrator's TextAISidebar ui_default for one user's document.
	 * Read directly, as prefs.get() would also consult browsersetting.json
	 * and localStorage, and this is deliberately never stored.
	 */
	shouldShowAISidebar(): boolean {
		const prefs = window.prefs as any;
		const uiDefault = prefs._getUIDefault(
			this.map.getDocType() + '.ShowAISidebar',
		);

		return uiDefault !== undefined ? uiDefault === 'true' : window.showAISidebar;
	}

	/**
	 * Whether the notebookbar opens on the AI Assistant tab:
	 * ai.show_ai_notebookbar for the instance, the TextAINotebookbar
	 * ui_default for one document. Read directly, as above.
	 */
	shouldSelectAIAssistantTab(): boolean {
		const prefs = window.prefs as any;
		const uiDefault = prefs._getUIDefault(
			this.map.getDocType() + '.ShowAINotebookbar',
		);

		return uiDefault !== undefined
			? uiDefault === 'true'
			: window.showAINotebookbar;
	}

	/// A click on the already-selected tab of an expanded notebookbar
	/// collapses it, so click only when it switches or re-expands.
	selectAIAssistantTab(): void {
		const tab = document.getElementById('AIAssistant-tab-label');
		if (!tab || !this.isTabVisible('AIAssistant')) return;
		if (!tab.classList.contains('selected') || this.isNotebookbarCollapsed())
			tab.click();
	}

	/// Opens the AI Assistant on load where it was asked for. Called from
	/// both the document load and the AI configuration reply, in either order.
	initializeAIAssistant(): void {
		if (this.aiInitialStateApplied || !this.documentReadyForAI) return;
		if (!this.map.isAIConfigured) return;
		// Every way into the AI Assistant is a notebookbar button, so it is a
		// desktop feature and there is nothing to open elsewhere.
		if (!window.mode.desktopView()) return;

		this.aiInitialStateApplied = true;
		this.notebookbar?.impl?.refreshIfChanged();

		if (!this.shouldShowAISidebar() || app.LOUtil.isAIAssistantTurnedOff())
			return;

		const sidebar = JSDialog.getAIChatSidebar();
		if (sidebar.isVisible()) return;

		// The two dock side by side, so the sidebar gives up the edge. Hiding
		// the engine's deck is not enough on its own: CanvasTileLayer shows
		// the wrapper client-side, which would be left behind empty.
		// closeSidebar records ShowSidebar=false on the way, so put the stored
		// value back rather than rewrite the user's own preference.
		app.socket.sendMessage('uno .uno:SidebarHide');
		if (this.map.sidebar) {
			const stored = this.getBooleanDocTypePref('ShowSidebar', true);
			this.map.sidebar.closeSidebar();
			this.setDocTypePref('ShowSidebar', stored);
		}

		sidebar.show();
	}

	/// Turns the AI Assistant off or on for this user. While it is off, the AI Assistant tab
	/// holds only the button that turns it on again, and the AI Assistant is closed.
	setAIAssistantTurnedOff(turnedOff: boolean): void {
		window.prefs.set(
			app.LOUtil.aiAssistantTurnedOffPreference,
			turnedOff ? 'true' : 'false',
		);
		// The setting goes to the server at once, so the next document the user opens has it
		// already.
		window.prefs.sendPendingBrowserSettingsUpdate();
		this.notebookbar?.impl?.refreshIfChanged();
		if (turnedOff) {
			// Turning the AI Assistant off also stops the request in progress.
			const sidebar = JSDialog.AIChatSidebar;
			if (sidebar) {
				if (sidebar.isRequestInProgress()) sidebar.stopRequest();
				if (sidebar.isVisible()) sidebar.hide();
			}
			this.showAIAssistantTurnedOff();
		}
		this.map.focus();
	}

	/// Tells the user that the AI Assistant is turned off, and where to turn it on again.
	showAIAssistantTurnedOff(): void {
		this.showSnackbar(
			_('The AI Assistant is turned off.') +
				' ' +
				_('You can turn it on again in the AI Assistant tab.'),
		);
	}

	/// True when the page shows the notebookbar and the notebookbar has the AI Assistant tab.
	isAIAssistantTabOffered(): boolean {
		return (
			this.getCurrentMode() === 'notebookbar' &&
			this.isTabVisible('AIAssistant') &&
			app.LOUtil.isAIAssistantAvailable(this.map)
		);
	}

	/**
	 * Initializes the ruler component.
	 */
	initializeRuler(): void {
		if ((window.mode.tabletView() || window.mode.desktopView()) && !app.isReadOnly()) {
			var defaultShowRuler = window.mode.isCODesktop();
			var showRuler = this.getBooleanDocTypePref('ShowRuler', defaultShowRuler);
			var interactiveRuler = this.map.isEditMode();
			// Call the static method from the Ruler class
			app.definitions.ruler.initializeRuler(this.map, {
				interactive: interactiveRuler,
				showruler: showRuler
			});

			this.reportToggleState('showruler', showRuler);
		}
	}

	/**
	 * Disable comments for good.
	 */
	disableComments(): void {
		this.map['stateChangeHandler'].setItemValue('showannotations', 'false');
		this._map.fire('commandstatechanged', {commandName : 'showannotations', state : 'false'});
	}

	initializeComments(): void {
		// Record the saved on or off state before comments are imported. The
		// comment list reads this value as it imports and shows or hides itself
		// accordingly, so there is no comment section to act on here yet.
		const showComments = this.getBooleanDocTypePref('ShowAnnotations', true);
		const state = showComments ? 'true' : 'false';
		this.map['stateChangeHandler'].setItemValue('showannotations', state);
		this._map.fire('commandstatechanged', {commandName : 'showannotations', state : state});
	}

	initializeFormattingMarks(): void {
		// Formatting marks are toggled with .uno:ControlCodes, and core reports
		// the on or off result through that command's state. Capture the saved
		// preference now, before any state arrives, so the value to restore is
		// not lost when the state events start updating the preference.
		const wantMarks = this.getBooleanDocTypePref('ShowFormattingMarks', false);
		let initialStateSeen = false;

		this.map.on('commandstatechanged', (e: any) => {
			if (e.commandName !== '.uno:ControlCodes') return;
			const isOn = e.state === 'true';

			// The load applies the saved preference, so the first state normally
			// already matches it and no toggle is needed. It can still disagree
			// when the preference was not yet available as the load was sent, as
			// the CODA apps fetch it over the bridge; correct that here with a
			// single toggle and let the resulting change be persisted below.
			if (!initialStateSeen) {
				initialStateSeen = true;
				if (isOn !== wantMarks) {
					this.map.sendUnoCommand('.uno:ControlCodes');
					return;
				}
			}

			this.setDocTypePref('ShowFormattingMarks', isOn);
		});
	}

	/**
	 * Removes classic UI components.
	 */
	removeClassicUI(): void {
		if (this.map.menubar)
		{
			this.map.removeControl(this.map.menubar);
			this.map.menubar = null;
		}
		if (this.map.topToolbar)
		{
			this.map.topToolbar.onRemove();
			this.map.topToolbar = null;
		}
	}

	/**
	 * Adds classic UI components.
	 */
	addClassicUI(): void {
		this.map.menubar = new Menubar();
		this.map.addControl(this.map.menubar);
		this.map.topToolbar = JSDialog.TopToolbar(this.map);

		//update the toolbar according to CheckFileInfo
		this.map.topToolbar.onWopiProps(this.map.wopi);

		this.map.menubar._onDocLayerInit();
		this.map.topToolbar.onDocLayerInit();
		this.map.sendInitUNOCommands();
		this.map._docLayer._resetClientVisArea();
		this.map._docLayer._requestNewTiles();

		this.map.topToolbar.updateControlsState();

		if (this._menubarShouldBeHidden)
			this.hideMenubar();

		app.UI.compactViewAccessibility.initialize();
	}

	/**
	 * Creates and adds a notebookbar control based on document type.
	 * @param docType - Document type (e.g. 'spreadsheet', 'presentation', etc.)
	 */
	createNotebookbarControl(docType: string, showUI: boolean): void {
		this.notebookbar = this.makeNotebookbar(docType);
		JSDialog.MessageRouter.flushPending('notebookbar');
		if (showUI)
			this.showNotebookbarControl();
	}

	/**
	 * Makes the notebookbar of a document type, which is not shown yet.
	 * @param docType - Document type (e.g. 'spreadsheet', 'presentation', etc.)
	 */
	private makeNotebookbar(docType: string): NotebookbarBase {
		let notebookbar;
		if (docType === 'spreadsheet') {
			notebookbar = window.L.control.notebookbarCalc();
		} else if (docType === 'presentation') {
			notebookbar = window.L.control.notebookbarImpress();
		} else if (docType === 'drawing') {
			notebookbar = window.L.control.notebookbarDraw();
		} else {
			notebookbar = window.L.control.notebookbarWriter();
		}
		return JSDialog.NotebookbarBase(this.map, notebookbar);
	}

	/**
	 * Shows the notebookbar of the kind of document that is active in place in the document, as
	 * the notebookbar of a spreadsheet for a spreadsheet in a text document, or the notebookbar
	 * of the document again. An object of the kind of the document keeps the notebookbar of the
	 * document. The notebookbar changes in a layouting task, and the last request wins.
	 * @param docType - Document type of the object active in place, null when none is.
	 */
	showInPlaceNotebookbar(docType: string | null): void {
		if (this.inPlaceNotebookbarTask !== null)
			app.layoutingService.cancelLayoutingTask(this.inPlaceNotebookbarTask);
		this.inPlaceNotebookbarTask = app.layoutingService.appendLayoutingTask(() => {
			this.inPlaceNotebookbarTask = null;
			this.swapInPlaceNotebookbar(docType);
		});
	}

	/**
	 * Puts the notebookbar of the kind of document active in place in the place of the
	 * notebookbar of the document, or the notebookbar of the document back. The notebookbar on
	 * the screen stays collapsed when it was.
	 * @param docType - Document type of the object active in place, null when none is.
	 */
	private swapInPlaceNotebookbar(docType: string | null): void {
		if (docType === this.map.getDocType())
			docType = null;
		const shownType = this.documentNotebookbar ? this.documentNotebookbar.docType : null;
		if (docType === shownType || !this.notebookbar || window.mode.phoneView())
			return;

		const shown = this.isNotebookbarShown();
		const collapsed = shown && this.isNotebookbarCollapsed();
		let selectedTab = shown ? this.selectedNotebookbarTab() : this.HOME_TAB_ID;
		if (shown)
			this.removeNotebookbarUI();

		if (this.documentNotebookbar) {
			this.notebookbar = this.documentNotebookbar.notebookbar;
			selectedTab = this.documentNotebookbar.selectedTab;
			this.documentNotebookbar = null;
		}
		if (docType) {
			this.documentNotebookbar = {
				notebookbar: this.notebookbar,
				selectedTab: selectedTab,
				docType: docType,
			};
			this.notebookbar = this.inPlaceNotebookbarOf(docType);
			selectedTab = this.HOME_TAB_ID;
		}

		if (shown) {
			this.showNotebookbarUI(selectedTab);
			if (collapsed)
				this.collapseNotebookbar();
		}
	}

	getNotebookbarLayout(): NotebookbarLayout {
		// The read has no default, so a layout kept only in the browser is found when the server's
		// settings lack it. The fallback to standard comes after the read.
		const layout = window.prefs.get('notebookbarLayout');
		return layout === 'one-row' ? 'one-row' : 'standard';
	}

	/**
	 * Switches the notebookbar layout and keeps it for the next documents.
	 */
	setNotebookbarLayout(layout: NotebookbarLayout): void {
		const oldLayout = this.getNotebookbarLayout();
		window.prefs.set('notebookbarLayout', layout);
		this.showNotebookbarLayoutState();
		if (layout === oldLayout) return;

		if (this.isNotebookbarShown()) this.showNotebookbarLayoutClass();
		// The one-row layout builds the tabs from other items.
		this.refreshNotebookbarLayouts();
	}

	showNotebookbarLayoutClass(): void {
		document
			.getElementById('toolbar-wrapper')
			?.classList.toggle(
				'notebookbar-layout-one-row',
				this.getNotebookbarLayout() === 'one-row',
			);
	}

	/**
	 * Checks the menu entry of the current toolbar layout: a layout of the notebookbar, or the
	 * compact toolbar.
	 */
	private showNotebookbarLayoutState(): void {
		const layout =
			this.getCurrentMode() === 'classic' ? 'compact' : this.getNotebookbarLayout();
		for (const name of ['standard', 'one-row', 'compact']) {
			const command = 'notebookbar-layout-' + name;
			const state = name === layout ? 'true' : 'false';
			this.map['stateChangeHandler'].setItemValue(command, state);
			this.map.fire('commandstatechanged', {
				commandName: command,
				state: state,
			});
		}
	}

	/**
	 * Builds every notebookbar again from its tab definitions, the one on the screen and the ones
	 * that wait for an object active in place to come or go.
	 */
	refreshNotebookbarLayouts(): void {
		const notebookbars: NotebookbarBase[] = [];
		if (this.notebookbar)
			notebookbars.push(this.notebookbar);
		if (this.documentNotebookbar)
			notebookbars.push(this.documentNotebookbar.notebookbar);
		this.inPlaceNotebookbars.forEach((notebookbar) => {
			if (notebookbars.indexOf(notebookbar) < 0)
				notebookbars.push(notebookbar);
		});
		notebookbars.forEach((notebookbar) => notebookbar.impl?.refresh());
	}

	/**
	 * Gives the notebookbar the color of a document type, or the color of the document again. The
	 * color follows the data-docType attribute of the nearest element that has one.
	 * @param docType - Document type whose color the notebookbar shows, null for the document's.
	 */
	private showDocTypeColor(docType: string | null): void {
		document.querySelectorAll('.main-nav, #toolbar-wrapper').forEach((element) => {
			if (docType)
				element.setAttribute('data-docType', docType);
			else
				element.removeAttribute('data-docType');
		});
	}

	/**
	 * The notebookbar of a kind of document active in place, made the first time one is.
	 * @param docType - Document type of the object active in place.
	 */
	private inPlaceNotebookbarOf(docType: string): NotebookbarBase {
		let notebookbar = this.inPlaceNotebookbars.get(docType);
		if (!notebookbar) {
			notebookbar = this.makeNotebookbar(docType);
			// the widget updates of the engine are for the notebookbar of the document
			notebookbar.ignoreCoreUpdates();
			this.inPlaceNotebookbars.set(docType, notebookbar);
		}
		return notebookbar;
	}

	/**
	 * Whether the notebookbar is on the screen, in the notebookbar mode.
	 */
	private isNotebookbarShown(): boolean {
		return !!this.notebookbar?.impl?.container;
	}

	/**
	 * The id of the tab of the notebookbar that is selected, the Home tab when none is.
	 */
	private selectedNotebookbarTab(): string {
		return $('.ui-tab.notebookbar[aria-selected="true"]').attr('id') || this.HOME_TAB_ID;
	}

	showNotebookbarControl(): void {
		this.notebookbar.onAdd();
		this.showDocTypeColor(this.documentNotebookbar ? this.documentNotebookbar.docType : null);
		this.map.fire('a11ystatechanged');
		app.UI.notebookbarAccessibility.initialize();
	}

	/**
	 * Refreshes UI components after a theme change.
	 */
	refreshAfterThemeChange(): void {
		if (this.getCurrentMode() === 'classic' || this.map.isReadOnlyMode()) {
			this.refreshMenubar();
			this.refreshToolbar();
		}
		// jsdialog components like notebookbar or sidebar
		// doesn't require reload to change icons
	}

	/**
	 * Refreshes the notebookbar. WARNING: if we got core updates for JSDialog widgets, they will be lost.
	 */
	refreshNotebookbar(): void {
			const selectedTab = this.selectedNotebookbarTab();
			this.removeNotebookbarUI();
			this.showNotebookbarUI(selectedTab);
	}

	/**
	 * Shows the notebookbar that is not on the screen, on the tab of the id.
	 * @param selectedTab - The id of the tab to select.
	 */
	private showNotebookbarUI(selectedTab: string): void {
			this.showNotebookbarControl();
			if (this._map._permission === 'edit') {
				$('.main-nav').removeClass('readonly');
			}
			$('#' + selectedTab).click();
			this.makeSpaceForNotebookbar();
			this.notebookbar.impl._showNotebookbar = true;
			this.notebookbar.showTabs();
			$('#map').addClass('notebookbar-opened');
			this.insertCustomButtons();
			this.map.sendInitNotebookbarCommands();
			if (this.map.getDocType() === 'presentation')
				this.map.fire('toggleslidehide');
	}

	/**
	 * Refreshes the menubar.
	 */
	refreshMenubar(): void {
		if (this.map.menubar)
			this.map.menubar._onRefresh();
	}

	/**
	 * Placeholder method for refreshing the toolbar.
	 */
	refreshToolbar(): void {
		// TODO
	}

	/**
	 * Adds notebookbar UI components.
	 */
	addNotebookbarUI(): void {
		this.refreshNotebookbar();
		this.map._docLayer._resetClientVisArea();
		this.map._docLayer._requestNewTiles();
		var menubarWasHidden = this.isMenubarHidden();
		this.showMenubar();
		this._menubarShouldBeHidden = menubarWasHidden;
	}

	/**
	 * Removes notebookbar UI components.
	 */
	removeNotebookbarUI(): void {
		this.notebookbar.onRemove();
		this.showDocTypeColor(null);
		$('#map').removeClass('notebookbar-opened');
	}

	/**
	 * Handles UI mode changes.
	 * @param uiMode - Object containing the new UI mode and additional flags.
	 */
	onChangeUIMode(uiMode: UIModeCommand): void {
		if (window.mode.phoneView())
			return;

		var currentMode = this.getCurrentMode();

		if (uiMode.mode === currentMode && !uiMode.force)
			return;

		if (uiMode.mode !== 'classic' && uiMode.mode !== 'notebookbar')
			return;

		document.body.setAttribute('data-userInterfaceMode', uiMode.mode);

		this.map.fire('postMessage', {msgId: 'Action_ChangeUIMode_Resp', args: {Mode: uiMode.mode}});

		window.userInterfaceMode = uiMode.mode;

		switch (uiMode.mode) {
		case 'classic':
			this.removeNotebookbarUI();
			this.addClassicUI();
			break;

		case 'notebookbar':
			// The classic UI stays in viewing mode (the notebookbar comes once the
			// user switches to editing):
			if (this.map.isReadOnlyMode()) {
				break;
			}
			this.removeClassicUI();
			this.addNotebookbarUI();
			break;
		}

		window.prefs.set('compactMode', uiMode.mode === 'classic');
		this.showNotebookbarLayoutState();
		this.permissionViewMode?.updateShareButton();
		this.initializeLateComponents();
		this.notebookbar?.impl?.reportFormulaTabShown?.();
		this.insertCustomButtons();

		// this code ensures that elements in the notebookbar have their "selected" status
		// displayed correctly
		this.map.fire('rulerchanged');
		this.map.fire('statusbarchanged');

		if (typeof window.initializedUI === 'function')
			window.initializedUI();
		this.map.fire('darkmodechanged');
		this.map.fire('rulerchanged');
		this.map.fire('statusbarchanged');
		this.map.fire('a11ystatechanged');

		// be sure we hide old scrollable markers
		JSDialog.RefreshScrollables();

		// Recalculate overflow layout after all DOM modifications.
		// RefreshScrollables dispatches a resize event, but the
		// OverflowManager skips resize events when the window size
		// is unchanged. Fire refreshoverflows explicitly with layouting service
		// so the browser has time to lay out the new DOM before overflow is measured.
		app.layoutingService.appendLayoutingTask(() => {
			this.map.fire('refreshoverflows', { force: true });
		});
	}

	// UI modification

	/**
	 * Inserts a button into the classic toolbar.
	 * @param button - Button configuration object.
	 */
	insertButtonToClassicToolbar(button: any): void {
		if (this.map.isEditMode()) {
			// Position: Either specified by the caller, or defaulting to first position (before save)
			var insertBefore = button.insertBefore || 'save';

			var newButton: ToolbarButton[] = [
				{
					type: 'button',
					uno: button.unoCommand,
					id: button.id,
					img: button.id,
					hint: _(button.hint.replaceAll('"', '&quot;')), /* "Try" to localize ! */
					/* Notify the host back when button is clicked (only when unoCommand is not set) */
					postmessage: !Object.prototype.hasOwnProperty.call(button, 'unoCommand')
				}
			];

			// TODO: other
			var topToolbar = window.app.map.topToolbar;
			if (topToolbar && !topToolbar.hasItem(button.id)) {
				// translate to JSDialog JSON
				newButton[0].command = newButton[0].uno;
				newButton[0].type = 'toolitem';
				newButton[0].w2icon = newButton[0].img;
				newButton[0].text = newButton[0].hint;
				topToolbar.insertItem(insertBefore, newButton);

				// updated css rules to show custom button images
				this.setCssRulesForCustomButtons();
			}
		}

		if (this.map.isReadOnlyMode()) {
			// Just add a menu entry for it
			this.map.fire('addmenu', {id: button.id, label: button.hint});
		}
	}

	setCssRulesForCustomButtons(): void {
		for (var button of this.customButtons) {
			const item = document.querySelector(".w2ui-icon." + encodeURIComponent(button.id)) as HTMLElement | null;
			var imgUrl = button.imgurl;
			if (item) {
				if(button.imgurl === undefined || button.imgurl === "") {
					var iconName = app.LOUtil.getIconNameOfCommand(button.unoCommand);
					imgUrl = app.LOUtil.getImageURL(iconName);
				}
				item.style.background = 'url("' + encodeURI(imgUrl) + '")';
				item.style.backgroundRepeat = 'no-repeat';
				item.style.backgroundPosition = 'center';
			}
		}
	}

	/**
	 * Registers a new custom button.
	 *
	 * Called by the WOPI API to register new custom button
	 * @param button - Button configuration object.
	 */
	insertButton(button: any): void {
		for (var i in this.customButtons) {
			var item = this.customButtons[i];
			if (item.id === button.id)
				return;
		}

		this.customButtons.push(button);
		this.insertCustomButton(button);
	}

	/**
	 * Inserts a custom button into the current UI.
	 * @param button - Button configuration object.
	 */
	insertCustomButton(button: any): void {
		if (button.tablet === false && window.mode.tabletView())
			return;

		if (this.getCurrentMode() === 'classic')
			this.insertButtonToClassicToolbar(button);

		// we always  create notebookbar component, it should get the button in advance
		// in case of mode switch done by user later
		if (this.notebookbar)
			this.notebookbar.insertButtonToShortcuts(button);
		else
			app.console.error('UIManager: no notebookbar yet to insert button: ' + JSON.stringify(button));
	}

	/**
	 * Inserts all custom buttons into the current UI.
	 */
	insertCustomButtons(): void {
		for (var i in this.customButtons)
			this.insertCustomButton(this.customButtons[i]);
	}

	/**
	 * Shows or hides a button in the classic toolbar.
	 * @param buttonId - The button’s ID.
	 * @param show - Flag to show (true) or hide (false).
	 */
	showButtonInClassicToolbar(buttonId: string, show: boolean): boolean {
		// TODO: other
		const toolbars: any[] = [];
		let found = false;

		toolbars.forEach((toolbar) => {
			if (toolbar && toolbar.get(buttonId)) {
				found = true;
				toolbar.showItem(buttonId, show);
			}
		});
		if (!window.app.map.topToolbar)
			return found;
		const topToolbarHas = window.app.map.topToolbar.hasItem(buttonId);
		found = found || topToolbarHas;
		if (topToolbarHas)
			window.app.map.topToolbar.showItem(buttonId, show);

		return found;
	}

	/**
	 * Shows or hides a button in the current UI.
	 * @param buttonId - The button’s ID.
	 * @param show - Flag to show (true) or hide (false).
	 */
	showButton(buttonId: string, show: boolean): void {
		var found = false;

		if (show)
			delete this.hiddenButtons[buttonId];
		else
			this.hiddenButtons[buttonId] = true;

		if (this.getCurrentMode() === 'classic')
			found = this.showButtonInClassicToolbar(buttonId, show);

		if (this.notebookbar) {
			if (this.getCurrentMode() === 'notebookbar') this.notebookbar.reloadShortcutsBar();
			found = show ? this.notebookbar.showItem(buttonId) : this.notebookbar.hideItem(buttonId);
		}

		if (!found)
			window.app.console.error('UIManager: Button with id "' + buttonId + '" not found.');

		// When toggledarktheme is hidden, also hide the adjacent separator
		// to prevent two separators from being displayed in a row.
		if (buttonId === 'toggledarktheme')
			this.showButton('view-invertbackground-break', show);
	}

	/**
	 * Returns whether a button is currently visible.
	 * @param buttonId - The button’s ID.
	 */
	isButtonVisible(buttonId: string): boolean {
		return !(buttonId in this.hiddenButtons);
	}

	/**
	 * Enables a button in the notebookbar, or disables it so that it stays in place, greyed out.
	 * @param buttonId - The button's ID.
	 * @param enable - Flag to enable (true) or disable (false).
	 */
	enableButton(buttonId: string, enable: boolean): void {
		if (enable) delete this.disabledButtons[buttonId];
		else this.disabledButtons[buttonId] = true;

		if (this.notebookbar) this.notebookbar.enableItem(buttonId, enable);
	}

	/**
	 * Returns whether a button is currently enabled.
	 * @param buttonId - The button's ID.
	 */
	isButtonEnabled(buttonId: string): boolean {
		return !(buttonId in this.disabledButtons);
	}

	// Commands

	/**
	 * Shows or hides a command in the menubar.
	 * @param command - Command identifier.
	 * @param show - Flag to show (true) or hide (false).
	 */
	showCommandInMenubar(command: string, show: boolean): boolean {
		var menubar = this._map.menubar;
		if (show) {
			return menubar.showUnoItem(command);
		} else {
			return menubar.hideUnoItem(command);
		}
	}

	/**
	 * Shows or hides a command in the classic toolbar.
	 * @param command - Command identifier.
	 * @param show - Flag to show (true) or hide (false).
	 */
	showCommandInClassicToolbar(command: string, show: boolean): boolean {
		// TODO: other
		const toolbars: any[] = [];
		var found = false;

		toolbars.forEach((toolbar) => {
			if (!toolbar)
				return;
			toolbar.items.forEach((item: any) => {
				var commands = this.map._extractCommand(item);
				if (commands.indexOf(command) != -1) {
					found = true;
					if (show) {
						toolbar.showItem(item.id, true);
					} else {
						toolbar.showItem(item.id, false);
					}
				}
			});
		});

		return found;
	}

	/**
	 * Shows or hides a command in the current UI.
	 * @param command - Command identifier.
	 * @param show - Flag to show (true) or hide (false).
	 */
	showCommand(command: string, show: boolean): void {
		if (show)
			delete this.hiddenCommands[command];
		else
			this.hiddenCommands[command] = true;

		var found = false;

		// The standalone edit affordance on the comment dialog is keyed to
		// .uno:EditAnnotation. Toggle it for any comments already on screen;
		// createMenu also consults isCommandVisible for ones built later.
		// Done before the toolbar/menubar/notebookbar branches so a failure
		// in one of them cannot skip the comment-dialog update.
		if (command === '.uno:EditAnnotation') {
			document.querySelectorAll<HTMLElement>('.cool-annotation-menu-edit')
				.forEach(el => { el.classList.toggle('hidden-by-command', !show); });
			found = true;
		}

		if (this.getCurrentMode() === 'classic') {
			if (this.showCommandInClassicToolbar(command, show)) {
				found = true;
			}
			if (this.showCommandInMenubar(command, show)) {
				found = true;
			}
		}

		if (this.notebookbar) {
			if (this.getCurrentMode() === 'notebookbar') {
				this.notebookbar.reloadShortcutsBar();
			}
			if (this.notebookbar.showNotebookbarCommand(command, show)) {
				found = true;
			}
		}

		if (!found)
			window.app.console.error('UIManager: Item with command "' + command + '" not found.');
	}

	/**
	 * Returns whether a command is visible.
	 * @param command - Command identifier.
	 */
	isCommandVisible(command: string): boolean {
		return !(command in this.hiddenCommands);
	}

	// Menubar

	/**
	 * Shows the menubar.
	 */
	showMenubar(): void {
		this._menubarShouldBeHidden = false;
		this._menubarHiddenByUser = false;
		if (!this.isMenubarHidden())
			return;
		$('.main-nav').show();
		if (window.L.Params.closeButtonEnabled && !window.mode.tabletView()) {
			$('#closebuttonwrapper').show();
			$('#closebuttonwrapperseparator').show();
		}
		const obj = document.getElementById('fold-button');
		if (obj != null)
			obj.style.transform = 'rotate(0deg)';

		$('#fold').prop('title', _('Hide Menu'));

		if (this._notebookbarShouldBeCollapsed)
			this.collapseNotebookbar();

		if (this.map.topToolbar)
			this.map.topToolbar.updateDocumentMenu();
	}

	/**
	 * Hides the menubar.
	 */
	hideMenubar(byUser: boolean = false): void {
		this._menubarShouldBeHidden = true;
		this._menubarHiddenByUser = byUser;
		if (this.isMenubarHidden() || this.shouldUseNotebookbarMode())
			return;
		if (byUser && this.map.isReadOnlyMode())
			return;

		var notebookbarWasCollapsed = this.isNotebookbarCollapsed();
		this.extendNotebookbar();  // The notebookbar has the button to show the menu bar, so having it hidden at the same time softlocks you
		this._notebookbarShouldBeCollapsed = notebookbarWasCollapsed;

		$('.main-nav').hide();
		if (window.L.Params.closeButtonEnabled) {
			$('#closebuttonwrapper').hide();
			$('#closebuttonwrapperseparator').hide();
		}
		const obj = document.getElementById('fold-button');
		if (obj != null)
			obj.style.transform = 'rotate(180deg)';

		$('#fold').prop('title', _('Show Menu'));

		if (this.map.topToolbar)
			this.map.topToolbar.updateDocumentMenu();
	}

	/**
	 * Returns whether the menubar is hidden.
	 */
	isMenubarHidden(): boolean {
		return $('.main-nav').css('display') === 'none';
	}

	/**
	 * Toggles the menubar’s visibility.
	 */
	toggleMenubar(): void {
		if (this.isMenubarHidden())
			this.showMenubar();
		else
			this.hideMenubar(true);
	}

	// Ruler

	/**
	 * Shows the rulers.
	 */
	showRuler(): void {
		// Only Impress and Draw have an engine-side ruler to switch on.
		const docType = this._map.getDocType();
		if (docType === 'presentation' || docType === 'drawing')
			this._map.sendUnoCommand('.uno:ShowRuler');

		if (app.UI.horizontalRuler) app.UI.horizontalRuler.show();
		if (app.UI.verticalRuler) app.UI.verticalRuler.show();

		$('#document-container').addClass('hasruler');
		this.setDocTypePref('ShowRuler', true);
		this.reportToggleState('showruler', true);
		this.map.fire('rulerchanged');

		if (app.sectionContainer
			&& cool.RulerSpacerSection.isFor(app.map?._docLayer?._docType)
			&& !app.sectionContainer.getSectionWithName(app.CSections.RulerSpacer.name)) {
			app.sectionContainer.addSection(new cool.RulerSpacerSection());
		}
	}

	/**
	 * Hides the rulers.
	 */
	hideRuler(): void {
		if (app.UI.horizontalRuler) app.UI.horizontalRuler.hide();
		if (app.UI.verticalRuler) app.UI.verticalRuler.hide();

		$('#document-container').removeClass('hasruler');
		this.setDocTypePref('ShowRuler', false);
		this.reportToggleState('showruler', false);

		if (app.sectionContainer
			&& app.sectionContainer.getSectionWithName(app.CSections.RulerSpacer.name)) {
			app.sectionContainer.removeSection(app.CSections.RulerSpacer.name);
		}
	}

	/**
	 * Toggles the ruler’s visibility.
	 */
	toggleRuler(): void {
		if (this.isRulerVisible())
			this.hideRuler();
		else
			this.showRuler();
	}

	/**
	 * Returns whether the ruler is visible.
	 */
	isRulerVisible(): boolean {
		return $('.cool-ruler').is(':visible');
	}

	/*
	 * Shows the StyleListDeck (sidebar).
	 * If 'visible' already, then does nothing as this
	 * is called from 'stylesview' dropdown and buttons
	 * in a dropdown aren't toggle buttons.
	 */
	showStyleListDeck(): void {
		const styleListDeck = document.querySelector('#StyleListDeck');
		JSDialog.CloseAllDropdowns();
		if (styleListDeck && (styleListDeck as any).checkVisibility())
			return;
		this._map.sendUnoCommand('.uno:SidebarDeck.StyleListDeck');
	}

	/**
	 * Returns whether the document is in fullscreen mode.
	 */
	isFullscreen(): boolean {
		if (!document.fullscreenElement &&
			!document.mozFullscreenElement &&
			!document.msFullscreenElement &&
			!document.webkitFullscreenElement)
			return false;
		else
			return true;
	}

	// QuickFindPanel

	initializeQuickFindInCore(): void {
		if (!this.map.quickFindPanel) return;

		// Open the QuickFindPanel in core. The argument opens it, and leaves an
		// open panel open when this runs again for the same view.
		app.socket.sendMessage('uno .uno:QuickFind?QuickFind:bool=true');
	}

	/**
	 * Returns whether the notebookbar is currently shown.
	 */
	hasNotebookbarShown(): boolean {
		return $('#map').hasClass('notebookbar-opened');
	}

	/**
	 * Adjusts layout to make space for the notebookbar.
	 */
	makeSpaceForNotebookbar(): void {
		if (this.hasNotebookbarShown())
			return;

		$('#map').addClass('notebookbar-opened');
	}

	/**
	 * Collapses the notebookbar.
	 */
	collapseNotebookbar(): void {
		this._notebookbarShouldBeCollapsed = true;

		if (this.isNotebookbarCollapsed() || this.isMenubarHidden())
			return;

		$('#toolbar-row').css('display', 'none');

		$('#document-container').addClass('tabs-collapsed');
	}

	/**
	 * Extends (uncollapses) the notebookbar.
	 */
	extendNotebookbar(): void {
		this._notebookbarShouldBeCollapsed = false;

		if (!this.isNotebookbarCollapsed())
			return;

		$('#toolbar-row').css('display', '');

		$('#document-container').removeClass('tabs-collapsed');
	}

	showNotebookTab(id: string, show: boolean): void {
		if (show) {
			delete this.hiddenTabs[id];
		} else {
			this.hiddenTabs[id] = true;
		}
		if (this.notebookbar) {
			this.notebookbar.refreshContextTabsVisibility();
		}
	}

	/**
	 * Is the notebookbar's tab visible?
	 */
	isTabVisible(name: string): boolean {
		return !(name in this.hiddenTabs);
	}

	/**
	 * Returns whether the notebookbar is collapsed.
	 */
	isNotebookbarCollapsed(): boolean {
		return $('#document-container').hasClass('tabs-collapsed');
	}

	// UI Defaults functions

	/**
	 * Shows the status bar.
	 */
	showStatusBar(): void {
		$('#document-container').css('bottom', this.documentBottom);
		this.map.statusBar.show();
		this.setDocTypePref('ShowStatusbar', true);
		this.reportToggleState('showstatusbar', true);
		this.map.fire('statusbarchanged');
	}

	showNavigator(): void {
		this.map?.navigator?.requestShow();
	}

	/**
	 * Hides the status bar.
	 * @param firstStart - Optional flag indicating if this is the initial call.
	 */
	hideStatusBar(firstStart?: boolean): void {
		if (!firstStart && !this.isStatusBarVisible())
			return;

		this.documentBottom = $('#document-container').css('bottom');
		$('#document-container').css('bottom', '0px');
		this.map.statusBar.hide();
		if (!firstStart)
			this.setDocTypePref('ShowStatusbar', false);
		this.reportToggleState('showstatusbar', false);
		this.map.fire('statusbarchanged');
	}

	/**
	 * Toggles the status bar’s visibility.
	 */
	toggleStatusBar(): void {
		if (this.isStatusBarVisible())
			this.hideStatusBar();
		else
			this.showStatusBar();
	}

	/**
	 * Focuses the search functionality.
	 */
	focusSearch(): void {
		const isTextDoc = this.map.isText();
		if (isTextDoc && !app.showNavigator) {
			this.map.navigator.preFocusQuickFind();
			this.showNavigator();
		}
		else if(!isTextDoc){
			app.socket.sendMessage('uno .uno:SearchDialog');
		}
		this.map.fire('focussearch');
	}

	isNotebookbarInitialized() {
		// `.notebookbar-scroll-wrapper.initialized`.
		const wrapper = document.querySelector('.notebookbar-scroll-wrapper') as HTMLElement | null;
		return !!wrapper && wrapper.classList.contains('initialized');
	}

	/**
	 * Returns whether the status bar is visible.
	 */
	isStatusBarVisible(): boolean {
		return document.getElementById('toolbar-down')?.style?.display !== 'none';
	}

	setMobileFormulaBarVisible(visible: boolean): void {
		const formulabarRow = document.getElementById('formulabar-row');
		if (!formulabarRow || formulabarRow.parentElement !== document.body)
			return;
		formulabarRow.classList.toggle('hidden', !visible);
	}

	/**
	 * Returns whether the multi-page view layout is active.
	 */
	isMultiPageView(): boolean {
		return app.activeDocument?.activeLayout?.type === 'ViewLayoutMultiPage';
	}

	// Event handlers

	/**
	 * Event handler for updating document permission.
	 * @param e - The event object containing permission details.
	 */
	onUpdatePermission(e: any): void {
		if (window.mode.phoneView()) {
			if (e.detail.perm === 'edit') {
				history.pushState({context: 'app-started'}, 'edit-mode');
				$('#toolbar-down').show();
			}
			else {
				history.pushState({context: 'app-started'}, 'readonly-mode');
				$('#toolbar-down').hide();
			}
		}

		var enableNotebookbar = this.shouldUseNotebookbarMode();
		if (enableNotebookbar && !window.mode.phoneView()) {
			if (e.detail.perm === 'edit') {
				this.removeClassicUI();
				// Avoid re-refreshing the notebookbar if it is already initialized.
				// `addNotebookbarUI()` triggers a full refresh (remove + re-add), which temporarily
				if (!this.isNotebookbarInitialized()) {
					this.makeSpaceForNotebookbar();
					this.addNotebookbarUI();
				} else {
					// Still refresh command values when switching back to edit.
					this.map.sendInitNotebookbarCommands();
				}
			} else if (e.detail.perm === 'readonly') {
				if (this.map.sidebar && this.map.sidebar.isVisible()) {
					this.map.sidebar.closeSidebar();
					app.socket.sendMessage('uno .uno:SidebarHide');
				}
				this.removeNotebookbarUI();
				this.addClassicUI();
			} else {
				app.socket.sendMessage('uno .uno:SidebarHide');
			}
		}

		if (this._menubarHiddenByUser && this.getCurrentMode() === 'classic')
			this.updateMenubarForPermission(e.detail.perm === 'edit');

		if (e.detail.perm === 'edit') this.initializeNotesPanel();
	}

	updateMenubarForPermission(canEdit: boolean): void {
		if (!canEdit) {
			this.showMenubar();
			this._menubarShouldBeHidden = true;
			this._menubarHiddenByUser = true;
			return;
		}

		const focusWasInHeader = !!document.activeElement?.closest('.main-nav');
		this.hideMenubar(true);
		if (focusWasInHeader) {
			app.layoutingService.appendLayoutingTask(() => {
				document.getElementById('documentmenu-button')?.focus();
			});
		}
	}


	refreshTheme(): void {
		if (typeof window.initializedUI === 'function') {
			window.initializedUI();
		}
	}

	/**
	 * Updates the view information.
	 */
	onUpdateViews(): void {
		if (!this.map._docLayer || typeof this.map._docLayer._viewId === 'undefined')
			return;

		var myViewId = this.map._docLayer._viewId;
		var myViewData = this.map._viewInfo[myViewId];
		if (!myViewData) {
			console.error('Not found view data for viewId: "' + myViewId + '"');
			return;
		}

		var userPrivateInfo = myViewData.userprivateinfo;
		if (window.documentSigningEnabled) {
			if (userPrivateInfo && this.getCurrentMode() === 'notebookbar') {
				const show = userPrivateInfo.SignatureCert && userPrivateInfo.SignatureKey;
				// Show or hide the signature button on the notebookbar depending on if we
				// have a signing cert/key specified.
				this.showButton('signature', show);
			}
			const serverPrivateInfo = myViewData.serverprivateinfo;
			if (serverPrivateInfo) {
				const baseUrl = serverPrivateInfo.ESignatureBaseUrl;
				const clientId = serverPrivateInfo.ESignatureClientId;
				if (baseUrl !== undefined && !this.map.eSignature) {
					this.map.eSignature = new cool.ESignature(baseUrl, clientId);
				}
			}
		}
	}

	/**
	 * Enters read-only mode or closes the app.
	 */
	enterReadonlyOrClose(): void {
		if (this.map.isEditMode()) {
			this.map.setPermission('readonly');
			var toolbar = app.map.topToolbar;
			if (toolbar) {
				toolbar.selectItem('closemobile', false);
				toolbar.selectItem('close', false);
			}
		} else {
			app.dispatcher.dispatch('closeapp');
		}
	}

	/**
	 * Handles mobile back navigation.
	 * @param popStateEvent - The popstate event.
	 */
	onGoBack(popStateEvent: any): void {
		if (popStateEvent.state && popStateEvent.state.context) {
			if (popStateEvent.state.context === 'mobile-wizard' && this.mobileWizard) {
				if (this.mobileWizard.isOpen()) {
					this.mobileWizard.goLevelUp(true);
				} else {
					this.enterReadonlyOrClose();
				}
			} else if (popStateEvent.state.context === 'app-started') {
				this.enterReadonlyOrClose();
			}
		}
	}

	// Blocking UI

	/**
	 * Returns whether the UI is blocked.
	 */
	isUIBlocked(): boolean {
		return this.blockedUI;
	}

	/**
	 * Blocks the UI and displays a busy popup.
	 * @param event - Event containing an optional message.
	 */
	blockUI(event: any): void {
		this.blockedUI = true;
		this.map.fire('showbusy', {label: event ? event.message : null});

		const canvas = document.getElementById('document-canvas');
		if (canvas) canvas.style.pointerEvents = 'none'; // To remove the need for checking isUIBlocked.
	}

	/**
	 * Unblocks the UI and hides the busy popup.
	 */
	unblockUI(): void {
		this.blockedUI = false;
		this.map.fire('hidebusy');

		const canvas = document.getElementById('document-canvas');
		if (canvas) canvas.style.pointerEvents = '';
	}

	// Document area tooltip

	/**
	 * Sets the tooltip text for an element.
	 * @param element - The target element.
	 * @param text - Tooltip text.
	 */
	private _setTooltipText(element: any, text: string): void {
		var dummyNode = window.L.DomUtil.create('div');
		dummyNode.innerText = text;
		element.tooltip('option', 'content', dummyNode.innerHTML);
	}

	/**
	 * Shows general tooltips in the document area
	 * @param tooltipInfo - contains rectangle (position in twips) and text properties.
	 */
	showDocumentTooltip(tooltipInfo: any): void {
		// A redline tooltip (has redlineType) must not appear while tracked
		// changes are hidden in this view. Core reports the hover regardless of
		// the client-side show/hide state. Side-by-side compare mode always
		// shows redline tooltips and manages its own state.
		if (tooltipInfo.redlineType) {
			const isSideBySide =
				app.activeDocument?.activeLayout?.type === 'ViewLayoutCompareChanges';
			if (
				!isSideBySide &&
				this.map['stateChangeHandler'].getItemValue('.uno:ShowTrackedChanges') !== 'true'
			)
				return;
		}

		var split = tooltipInfo.rectangle.split(',');

		// Go via SimplePoint(), which is aware of the active layout.
		const point = new cool.SimplePoint(+split[0], +split[1]);

		const layout = app.activeDocument?.activeLayout;
		if (layout && layout.type === 'ViewLayoutCompareChanges') {
			// Map from document to canvas coordinates using the last used tile mode.
			const compareLayout = layout as ViewLayoutCompareChanges;
			point.mode = compareLayout.lastTileMode;
		}

		const pt = { x: Math.round(point.vX / app.dpiScale), y: Math.round(point.vY / app.dpiScale) };

		var elem = $('.leaflet-layer');

		elem.tooltip();
		elem.tooltip('enable');
		this._setTooltipText(elem, tooltipInfo.text);
		elem.tooltip('option', 'items', elem[0]);
		elem.tooltip('option', 'position', { my: 'left bottom-50%',  at: 'left+' + pt.x + ' top+' + pt.y, collision: 'fit fit' });
		elem.tooltip('open');

		if (
			tooltipInfo.anchorRectangles &&
			tooltipInfo.redlineType &&
			app.activeDocument?.activeLayout?.type === 'ViewLayoutCompareChanges'
		) {
			// Tooltip for a redline when comparing side by side: create the sections.
			const pair = (app.activeDocument.activeLayout as ViewLayoutCompareChanges).pair;
			const sides = [
				{ name: app.CSections.TooltipAnchorLeft.name, mode: pair.left },
				{ name: app.CSections.TooltipAnchorRight.name, mode: pair.right },
			];
			for (const side of sides) {
				if (!app.sectionContainer.doesSectionExist(side.name)) {
					app.sectionContainer.addSection(new cool.TooltipAnchorSection(side.name, side.mode));
				}
				const section = app.sectionContainer.getSectionWithName(side.name) as cool.TooltipAnchorSection;
				// The section outlives the layout, and a later layout can show another pair.
				section.sectionProperties.mode = side.mode;
				section.drawAnchorRectangles(tooltipInfo.anchorRectangles, tooltipInfo.redlineType);
			}
		}

		const hideTooltip = function() {
			elem.tooltip('close');
			elem.tooltip('disable');

			// Tooltip for a redline when comparing side by side: delete the sections.
			const sideNames = [app.CSections.TooltipAnchorLeft.name, app.CSections.TooltipAnchorRight.name];
			for (const name of sideNames) {
				if (app.sectionContainer.doesSectionExist(name)) {
					const section = app.sectionContainer.getSectionWithName(name) as cool.TooltipAnchorSection;
					section.hideAnchorRectangles();
				}
			}
			document.removeEventListener('mousemove', hideTooltip);
			document.removeEventListener('wheel', hideTooltip);
			document.removeEventListener('keydown', hideTooltipOnKey, { capture: true } as any);
		};

		const hideTooltipOnKey = function(e: KeyboardEvent) {
			if (e.key === 'PageUp' || e.key === 'PageDown') {
				hideTooltip();
			}
		};

		document.addEventListener('mousemove', hideTooltip);
		document.addEventListener('wheel', hideTooltip);
		document.addEventListener('keydown', hideTooltipOnKey, { capture: true });
	}

	// Snack bar

	/**
	 * Closes the snackbar.
	 */
	closeSnackbar(): void {
		JSDialog.SnackbarController.closeSnackbar();
	}

	/**
	 * Closes the snackbar with the given label, or takes it out of the queue.
	 * A snackbar with another label stays.
	 * @param label - Message text of the snackbar.
	 */
	closeSnackbarWithLabel(label: string): void {
		JSDialog.SnackbarController.closeSnackbarWithLabel(label);
	}

	/**
	 * Whether a snackbar with the given label shows, or waits to show.
	 * @param label - Message text of the snackbar.
	 */
	hasSnackbar(label: string): boolean {
		return JSDialog.SnackbarController.hasSnackbar(label);
	}

	/**
	 * Displays a snackbar notification.
	 * @param label - Message text.
	 * @param action - Action text.
	 * @param callback - Callback to execute on action.
	 * @param timeout - Duration before auto-dismiss.
	 * @param hasProgress - Whether to show a progress bar.
	 * @param withDismiss - Whether a dismiss button is included.
	 * @param infinite - If true, shows an indeterminate progress bar.
	 * @param focusAction - Whether the action button takes the keyboard focus when it appears.
	 * @param onDismiss - Callback to execute when the user closes it with the dismiss button.
	 * @param avatarViewId - The view whose user's avatar shows before the label. No avatar when
	 *     undefined.
	 */
	showSnackbar(
		label: string,
		action?: string | null,
		callback?: any,
		timeout?: number,
		hasProgress?: boolean,
		withDismiss?: boolean,
		focusAction: boolean = true,
		onDismiss?: () => void,
		avatarViewId?: number,
	): void {
		JSDialog.SnackbarController.showSnackbar(label, action, callback, timeout, hasProgress, withDismiss,
			undefined, focusAction, onDismiss, avatarViewId);
	}

	/**
	 * Displays a snackbar with a progress bar.
	 */
	showProgressBar(
		message: string,
		buttonText: string,
		callback: any,
		timeout?: number,
		withDismiss?: boolean,
		infinite?: boolean,
	): void {
		JSDialog.SnackbarController.showSnackbar(message, buttonText, callback, timeout ? timeout : -1, true, withDismiss, infinite);
	}

	/**
	 * Updates the progress value on the snackbar.
	 * @param value - Progress value (0–100).
	 * @param infinite - If true, shows an indeterminate progress bar.
	 */
	setSnackbarProgress(value: number, infinite?: boolean): void {
		JSDialog.SnackbarController.setSnackbarProgress(value, infinite);
	}

	private _legacyUnoApiSnackbarShown = false;
	private _legacyUnoApiSnackbarPending = false;
	private _legacyUnoApiDocLoaded = false;

	showLegacyUnoApiSnackbarOnce(): void {
		if (window.hideLegacyScriptWarning) return;
		if (this._legacyUnoApiSnackbarShown) return;
		if (!this._legacyUnoApiDocLoaded) {
			this._legacyUnoApiSnackbarPending = true;
			return;
		}
		this._legacyUnoApiSnackbarShown = true;
		this.showSnackbar(
			_(
				'An embedded script uses the legacy com.sun.star UNO API, which may be removed in future releases.',
			),
			null,
			null,
			-1,
			false,
			true,
		);
	}

	private _onDocLoadedForLegacyUnoApiSnackbar(e: { status?: boolean }): void {
		if (!e || !e.status) return;
		this._legacyUnoApiDocLoaded = true;
		if (this._legacyUnoApiSnackbarPending) {
			this._legacyUnoApiSnackbarPending = false;
			this.showLegacyUnoApiSnackbarOnce();
		}
	}

	// Modals

	/**
	 * Displays a modal dialog.
	 * @param json - JSON configuration for the dialog.
	 * @param callbacks - Array of callback configurations.
	 * @param cancelButtonId - Optional ID for the cancel button.
	 */
	showModal(json: any, callbacks: any[], cancelButtonId?: string): void {
		var builderCallback = (objectType: any, eventType: any, object: any, data: any) => {
			window.app.console.debug("modal action: '" + objectType + "' id:'" + object.id + "' event: '" + eventType + "' state: '" + data + "'");

			// default close methods
			callbacks.push({id: (cancelButtonId ? cancelButtonId: 'response-cancel'), func: () => { this.closeModal(json.id); }});
			callbacks.push({id: '__POPOVER__', func: () => { this.closeModal(json.id); }});

			for (var i in callbacks) {
				var callback = callbacks[i];
				if (object.id === callback.id && (!callback.type || eventType === callback.type)) {
					callback.func(objectType, eventType, object, data);
				}
			}
		};

		if (json.popupParent && typeof json.popupParent === 'object') {
			// An element cannot be written into the text of a message, so a popup anchored to one
			// goes to the dialog router directly, with the element in its data.
			JSDialog.MessageRouter.processMessage(json, builderCallback);
			return;
		}

		app.socket._onMessage({textMsg: 'jsdialog: ' + JSON.stringify(json), callback: builderCallback});
	}

	/**
	 * Closes a modal dialog.
	 * @param dialogId - The ID of the dialog to close.
	 * @param focusHandled - True when the caller moves the focus itself, so the focus does not
	 * go back to where it was before the dialog opened.
	 */
	closeModal(dialogId: string, focusHandled?: boolean): void {
		var closeMessage = { id: dialogId, jsontype: 'dialog', type: 'modalpopup', action: 'close', focusHandled: focusHandled === true };
		app.socket._onMessage({ textMsg: 'jsdialog: ' + JSON.stringify(closeMessage) });
	}

	/**
	 * Closes all open dialogs.
	 */
	closeAll(): void {
		if (this.map.jsdialog)
			this.map.jsdialog.closeAll();
		else
			this.mobileWizard._closeWizard();
	}

	/**
	 * Returns whether any dialog is currently open.
	 */
	isAnyDialogOpen(): boolean {
		if (this.map.jsdialog)
			return this.map.jsdialog.hasDialogOpened();
		else if (this.mobileWizard)
			return this.mobileWizard.isOpen();
		else
			return false;
	}

	/**
	 * Returns whether any context menu is currently open.
	 */
	isAnyContextMenuOpened(): boolean {
		const jqContextMenu = document.querySelector(
			'.context-menu-root:not([style*="display: none"])',
		);

		const jsdContextMenu = document.querySelector(
			'#jsd-context-menu-dropdown-overlay:not([style*="display: none"])',
		);

		return (
			(jqContextMenu !== null) ||
			(jsdContextMenu !== null) ||
			this.map.jsdialog.hasDropdownOpened()
		);
	}

	// TODO: remove and use JSDialog.generateModalId directly
	generateModalId(givenId: string): string {
		return JSDialog.generateModalId(givenId);
	}

	/**
	 * Constructs JSON for a modal dialog.
	 * @param id - Base ID.
	 * @param title - Dialog title. No titlebar if missing.
	 * @param cancellable - Whether the dialog is cancellable.
	 * @param widgets - Array of widget configurations.
	 * @param focusId - Optional focus element ID.
	 * @param clickToDismiss - Optional flag for click-to-dismiss behavior.
	 */
	_modalDialogJSON(
		id: string,
		title: string | undefined,
		cancellable: boolean,
		widgets: any[],
		focusId?: string,
		clickToDismiss?: boolean,
	): any {
		var dialogId = this.generateModalId(id);
		return {
			id: dialogId,
			dialogid: id,
			type: 'modalpopup',
			title: title,
			hasClose: title !== undefined,
			hasOverlay: true,
			cancellable: cancellable,
			jsontype: 'dialog',
			'init_focus_id': focusId,
			clickToDismiss: clickToDismiss,
			children: [
				{
					id: 'info-modal-container',
					type: 'container',
					vertical: true,
					children: widgets,
				},
			]
		};
	}

	/// DEPRECATED: use JSDialog.showInfoModalWithOptions instead
	/// shows simple info modal (message + ok button)
	/// When called with just an id (one argument), the popup will be click dismissable.
	/// id - id of a dialog
	/// title - title of a dialog
	/// message1 - 1st line of message
	/// message2 - 2nd line of message
	/// buttonText - text inside button
	/// callback - callback on button press
	/// withCancel - specifies if needs cancel button also
	showInfoModal(
		id: string,
		title: string | undefined,
		message1: string,
		message2: string | null,
		buttonText: string,
		callback: any = null,
		withCancel: boolean = false,
		focusId?: string,
	): void {
		var dialogId = this.generateModalId(id);
		var responseButtonId = id + '-response';
		var cancelButtonId = id + '-cancel';
		// If called with only id, then we want clickToDismiss.
		var clickToDismiss = arguments.length < 2;

		var json = this._modalDialogJSON(id, title, true, [
			{
				id: 'info-modal-tile-m',
				type: 'fixedtext',
				text: title,
				hidden: !window.mode.phoneView()
			},
			{
				id: 'info-modal-label1',
				type: 'fixedtext',
				text: message1
			},
			{
				id: 'info-modal-label2',
				type: 'fixedtext',
				text: message2
			},
			{
				id: '',
				type: 'buttonbox',
				text: '',
				enabled: true,
				children: [
					withCancel ? {
						id: cancelButtonId,
						type: 'pushbutton',
						text: _('Cancel')
					} : { type: 'container' },
					{
						id: responseButtonId,
						type: 'pushbutton',
						text: buttonText,
						'has_default': true,
						hidden: buttonText ? false: true // Hide if no text is given. So we can use one modal type for various purposes.
					}
				],
				vertical: false,
				layoutstyle: 'end'
			},
		], focusId, clickToDismiss);

		this.showModal(json, [
			{id: responseButtonId, func: () => {
				var dontClose = false;
				if (typeof callback === 'function')
					dontClose = callback();
				if (!dontClose)
					this.closeModal(dialogId);
			}}
		], cancelButtonId);
		// the message, read with the title when the dialog opens; queued after the task
		// that attaches the dialog, and before the one that focuses it
		app.layoutingService.appendLayoutingTask(() => {
			const form = document.getElementById(dialogId)?.querySelector('form');
			const messages = form ? Array.from(form.querySelectorAll('[id^="info-modal-label"]'))
				.filter((label) => label.textContent?.trim()) : [];
			// another open info box can have the same ids
			messages.forEach((label) => {
				if (document.getElementById(label.id) !== label)
					label.id = label.id + '-' + dialogId;
			});
			if (form && messages.length)
				form.setAttribute('aria-describedby', messages.map((label) => label.id).join(' '));
		});
		if (!buttonText && !withCancel) {
			// if no buttons better to set tabIndex to negative so the element is not reachable via sequential keyboard navigation but can be focused programmatically
			const dialogElement = document.getElementById(dialogId);
			if (dialogElement != null) {
				dialogElement.tabIndex = -1;
				// We hid the OK button, we need to set focus manually on the popup.
				dialogElement.focus();
				dialogElement.className += ' focus-hidden';
			}
		}
	}

	/**
	 * Displays a modal dialog with a progress bar.
	 */
	showProgressBarDialog(
		id: string,
		title: string,
		message: string,
		buttonText: string,
		callback: any,
		value?: number,
		cancelCallback?: any,
		infinite: boolean = false,
	): void {
		var dialogId = this.generateModalId(id);
		var responseButtonId = id + '-response';
		var cancelButtonId = id + '-cancel';

		var json = this._modalDialogJSON(id, title, true, [
			{
				id: 'info-modal-tile-m',
				type: 'fixedtext',
				text: title,
				hidden: !window.mode.phoneView()
			},
			{
				id: 'info-modal-label1',
				type: 'fixedtext',
				text: message
			},
			{
				id: dialogId + '-progressbar',
				type: 'progressbar',
				value: (value !== undefined && value !== null ? value: 0),
				maxValue: 100,
				infinite: infinite
			},
			{
				id: '',
				type: 'buttonbox',
				text: '',
				enabled: true,
				children: [
					{
						id: cancelButtonId,
						type: 'pushbutton',
						text: _('Cancel')
					},
					{
						id: responseButtonId,
						type: 'pushbutton',
						text: buttonText,
						'has_default': true,
						hidden: buttonText ? false: true // Hide if no text is given. So we can use one modal type for various purposes.
					}
				],
				vertical: false,
				layoutstyle: 'end'
			},
		], buttonText ? responseButtonId : cancelButtonId);

		this.showModal(json, [
			{id: responseButtonId, func: () => {
				var dontClose = false;
				if (typeof callback === 'function')
					dontClose = callback();
				if (!dontClose)
					this.closeModal(dialogId);
			}},
			{id: cancelButtonId, func: () => {
				if (typeof cancelCallback === 'function')
					cancelCallback();
			}}
		], cancelButtonId);
	}

	/**
	 * Updates the progress value in a progress dialog.
	 * @param value - Progress value (0–100).
	 * @param infinite - If true, shows an indeterminate progress bar.
	 */
	setDialogProgress(id: string, value: number, infinite: boolean): void {
		if (!app.socket)
			return;

		var dialogId = this.generateModalId(id);

		var json = {
			id: dialogId,
			jsontype: 'dialog',
			type: 'modalpopup',
			action: 'update',
			control: {
				id: dialogId + '-progressbar',
				type: 'progressbar',
				value: value,
				maxValue: 100,
				infinite: infinite
			}
		};

		app.socket._onMessage({textMsg: 'jsdialog: ' + JSON.stringify(json)});
	}

	/// buttonObjectList: [{id: button's id, text: button's text, ..other properties if needed}, ...]
	/// callbackList: [{id: button's id, func_: function}, ...]
	/// focusId: id of the button that gets the first focus
	showModalWithCustomButtons(
		id: string,
		title: string,
		message: string,
		cancellable: boolean,
		buttonObjectList: any[],
		callbackList: any[],
		errorDetail?: string,
		focusId?: string,
	): void {
		var dialogId = this.generateModalId(id);

		for (var i = 0; i < buttonObjectList.length; i++)
			buttonObjectList[i].type = 'pushbutton';

		var children: any[] = [
			{
				id: 'info-modal-tile-m',
				type: 'fixedtext',
				text: title,
				hidden: !window.mode.phoneView()
			},
			{
				id: 'info-modal-label1',
				type: 'fixedtext',
				text: message
			},
		];

		if (errorDetail)
			children.push(this._technicalDetailsExpander(errorDetail));

		children.push({
			id: '',
			type: 'buttonbox',
			text: '',
			enabled: true,
			children: buttonObjectList,
			vertical: false,
			layoutstyle: 'end'
		});

		var json = this._modalDialogJSON(id, title, !!cancellable, children, focusId);

		buttonObjectList.forEach((button) => {
			callbackList.forEach((callback) => {
				if (button.id === callback.id) {
					if (typeof callback.func_ === 'function') {
						callback.func = () => {
							callback.func_();
							this.closeModal(dialogId);
						};
					}
					else
						callback.func = () => { this.closeModal(dialogId); };
				}
			});
		});

		this.showModal(json, callbackList);
	}

	/// shows simple input modal (message + input + (cancel + ok) button)
	/// id - id of a dialog
	/// title - title of a dialog
	/// message - message
	/// defaultValue - default value of an input
	/// buttonText - text inside OK button
	/// callback - callback on button press
	/// passwordInput - the input hides the typed characters
	/// cancelCallback - runs when the dialog is dismissed
	showInputModal(
		id: string,
		title: string,
		message: string,
		defaultValue: string,
		buttonText: string,
		callback: (input: string) => void,
		passwordInput?: boolean,
		cancelCallback?: () => void,
	): void {
		var dialogId = this.generateModalId(id);
		var json = this._modalDialogJSON(id, title, !window.mode.desktopView(), [
			{
				id: 'info-modal-label1',
				type: 'fixedtext',
				text: message,
				labelFor: 'input-modal',
			},
			{
				id: 'input-modal',
				type: 'edit',
				password: !!passwordInput,
				text: defaultValue,
				labelledBy: 'info-modal-label1'
			},
			{
				id: '',
				type: 'buttonbox',
				text: '',
				enabled: true,
				children: [
					{
						id: 'response-cancel',
						type: 'pushbutton',
						text: _('Cancel'),
					},
					{
						id: 'response-ok',
						type: 'pushbutton',
						text: buttonText,
						'has_default': true,
					}
				],
				vertical: false,
				layoutstyle: 'end'
			},
		], 'input-modal-input');

		var callbacks: any[] = [
			{id: 'response-ok', func: () => {
				if (typeof callback === 'function') {
					var input = document.getElementById('input-modal-input') as HTMLInputElement;
					callback(input.value);
				}
				this.closeModal(dialogId);
			}}
		];

		if (typeof cancelCallback === 'function') {
			callbacks.push({id: 'response-cancel', func: cancelCallback});
			callbacks.push({id: '__POPOVER__', func: cancelCallback});
		}

		this.showModal(json, callbacks);
	}

	/**
	 * Shows a modal that asks for a new password, entered twice.
	 * The callback runs with the password once both entries hold the same value.
	 * If they differ, pressing the button shows a warning and the dialog stays open.
	 * @param id - Base ID for the dialog.
	 * @param title - Dialog title.
	 * @param message - Label shown above the first password field.
	 * @param buttonText - Text inside the confirmation button.
	 * @param callback - Function called with the password.
	 */
	showPasswordConfirmModal(
		id: string,
		title: string,
		message: string,
		buttonText: string,
		callback: (password: string) => void,
	): void {
		const dialogId = this.generateModalId(id);
		const json = this._modalDialogJSON(id, title, !window.mode.desktopView(), [
			{
				id: 'info-modal-label1',
				type: 'fixedtext',
				text: message,
				labelFor: 'password-modal',
			},
			{
				id: 'password-modal',
				type: 'edit',
				password: true,
				text: '',
				labelledBy: 'info-modal-label1'
			},
			{
				id: 'info-modal-label2',
				type: 'fixedtext',
				text: _('Confirm password'),
				labelFor: 'password-confirm',
			},
			{
				id: 'password-confirm',
				type: 'edit',
				password: true,
				text: '',
				labelledBy: 'info-modal-label2'
			},
			{
				id: 'info-modal-label-mismatch',
				type: 'fixedtext',
				text: '',
				allyRole: 'alert',
			},
			{
				id: '',
				type: 'buttonbox',
				text: '',
				enabled: true,
				children: [
					{
						id: 'response-cancel',
						type: 'pushbutton',
						text: _('Cancel'),
					},
					{
						id: 'response-ok',
						type: 'pushbutton',
						text: buttonText,
						'has_default': true,
					}
				],
				vertical: false,
				layoutstyle: 'end'
			},
		], 'password-modal-input');

		this.showModal(json, [
			{id: 'response-ok', func: () => {
				const password = document.getElementById('password-modal-input') as HTMLInputElement;
				const confirmation = document.getElementById('password-confirm-input') as HTMLInputElement;
				if (password.value !== confirmation.value) {
					const warning = document.getElementById('info-modal-label-mismatch');
					if (warning)
						warning.textContent = _('The confirmation does not match the password');
					return;
				}
				if (typeof callback === 'function')
					callback(password.value);
				this.closeModal(dialogId);
			}}
		]);
	}

	/// Shows an info bar at the bottom right of the view.
	/// This is called by map.fire('infobar', {data}).
	showInfoBar(e: any): void {
		var message = e.msg;
		var link = e.action;
		var linkText = e.actionLabel;

		var id = 'infobar' + Math.round(Math.random() * 10);
		var dialogId = this.generateModalId(id);
		var json = this._modalDialogJSON(id, ' ', !window.mode.desktopView(), [
			{
				id: dialogId + '-text',
				type: 'fixedtext',
				text: message
			},
			{
				id: '',
				type: 'buttonbox',
				text: '',
				enabled: true,
				children: [
					{
						id: dialogId + '-response',
						type: 'pushbutton',
						text: _(linkText),
						'has_default': true,
					}
				],
				vertical: false,
				layoutstyle: 'end'
			},
		]);

		this.showModal(json,
		[{
			id : dialogId + '-response',
			func : () => {
				if (!link || !linkText)
					return;
				window.open(window.sanitizeUrl(link), '_blank', 'noopener');
			}
		}]);

		if (!window.mode.phoneView()) {
			const dialogElement = document.getElementById(dialogId);
			if (dialogElement != null) {
				dialogElement.style.marginRight = '0';
				dialogElement.style.marginBottom = '0';
			}
		}
	}

	/**
	 * Displays a yes/no confirmation modal dialog.
	 */
	showYesNoButton(
		id: string,
		title: string,
		message: string,
		yesButtonText: string,
		noButtonText: string,
		yesFunction: () => void,
		noFunction: () => void,
		cancellable: boolean,
	): void {
		var dialogId = this.generateModalId(id);

		var json = this._modalDialogJSON(id, title, cancellable, [
			{
				id:  dialogId + '-title',
				type: 'fixedtext',
				text: title,
				hidden: !window.mode.phoneView()
			},
			{
				id: dialogId + '-label',
				type: 'fixedtext',
				text: message
			},
			{
				id: '',
				type: 'buttonbox',
				text: '',
				enabled: true,
				children: [
					noButtonText ? {
						id: dialogId + '-nobutton',
						type: 'pushbutton',
						text: noButtonText
					} : { type: 'container' },
					{
						id: dialogId + '-yesbutton',
						type: 'pushbutton',
						text: yesButtonText,
					}
				],
				vertical: false,
				layoutstyle: 'end'
			},
		]);

		this.showModal(json,
		[
			{
				id: dialogId + '-nobutton',
				func: () => {
					if (typeof noFunction === 'function')
						noFunction();
					this.closeModal(dialogId);
				}
			},
			{
				id: dialogId + '-yesbutton',
				func: () => {
					if (typeof yesFunction === 'function')
						yesFunction();
					this.closeModal(dialogId);
				}
			}
		]);
	}

	/// shows simple confirm modal (message + (cancel + ok) button)
	/// id - id of a dialog
	/// title - title of a dialog
	/// message - message
	/// buttonText - text inside OK button
	/// callback - callback on button press
	/// cancelCallback - callback on the cancel button, which closes the dialog either way
	showConfirmModal(
		id: string,
		title: string,
		message: string,
		buttonText: string,
		callback: () => void,
		hideCancelButton?: boolean,
		cancelCallback?: () => void,
	): void {
		var dialogId = this.generateModalId(id);
		var json = this._modalDialogJSON(id, title, !window.mode.desktopView(), [
			{
				id: 'info-modal-label1',
				type: 'fixedtext',
				text: message
			},
			{
				id: '',
				type: 'buttonbox',
				text: '',
				enabled: true,
				children: [
					{
						id: 'response-cancel',
						type: 'pushbutton',
						text: _('Cancel'),
						hidden: hideCancelButton === true ? true: false
					},
					{
						id: 'response-ok',
						type: 'pushbutton',
						text: buttonText,
						'has_default': true,
					}
				],
				vertical: false,
				layoutstyle: 'end'
			},
		]);

		const callbacks: any[] = [
			{id: 'response-ok', func: () => {
				if (typeof callback === 'function') {
					callback();
				}
				this.closeModal(dialogId);
			}}
		];
		if (typeof cancelCallback === 'function')
			callbacks.push({id: 'response-cancel', func: cancelCallback});
		this.showModal(json, callbacks);
	}

	/// shows an error modal (message + optional "Technical details")
	/// message - user facing error message
	/// errorDetail - optional technical detail shown in a collapsed expander
	/// buttonText - text inside the dismiss button
	/// callback - callback on dismiss
	showErrorModal(
		message: string,
		errorDetail?: string,
		buttonText: string = _('Close'),
		callback?: () => void,
	): void {
		const id = 'cool_alert';
		var dialogId = this.generateModalId(id);
		var children: any[] = [
			{
				id: 'info-modal-label1',
				type: 'fixedtext',
				text: message
			},
		];
		if (errorDetail) {
			children.push(this._technicalDetailsExpander(errorDetail));
		}
		const buttonChildren: any[] = [];
		if (errorDetail) {
			buttonChildren.push({
				id: 'copy-error-details',
				type: 'pushbutton',
				text: '',
				image: 'lc_copy.svg',
				aria: { label: _('Copy error details') },
			});
		}
		buttonChildren.push({
			id: 'response-ok',
			type: 'pushbutton',
			text: buttonText,
			'has_default': true,
		});
		children.push({
			id: '',
			type: 'buttonbox',
			text: '',
			enabled: true,
			children: buttonChildren,
			vertical: false,
			layoutstyle: 'end'
		});
		var json = this._modalDialogJSON(id, '', !window.mode.desktopView(), children, 'response-ok');

		const responses: any[] = [
			{id: 'response-ok', func: () => {
				if (typeof callback === 'function') {
					callback();
				}
				this.closeModal(dialogId);
			}}
		];
		if (errorDetail) {
			responses.push({id: 'copy-error-details', func: () => {
				this._copyErrorDetailsToClipboard(message, errorDetail);
			}});
		}
		this.showModal(json, responses);
	}

	/// Builds a collapsed "Show technical details" expander holding the
	/// un-translated technical detail text. Shared by the error popups.
	private _technicalDetailsExpander(errorDetail: string): any {
		return {
			id: 'technical-details-expander',
			type: 'expander',
			expanded: false,
			children: [
				{
					id: 'technical-details-label',
					type: 'fixedtext',
					text: _('Show technical details'),
				},
				{
					id: 'technical-details-text',
					type: 'multilineedit',
					text: errorDetail,
					readonly: true,
					rows: 5,
				},
			],
		};
	}

	private _copyErrorDetailsToClipboard(message: string, technicalDetails: string): void {
		const text = message + '\n' + _('Technical Details:') + '\n' + technicalDetails;
		const timeout = 1000;

		const onSuccess = () => {
			this.showSnackbar(_('Error details copied to clipboard'), null, null, timeout);
			const img = document.querySelector('#copy-error-details img') as HTMLImageElement;
			if (img) {
				app.LOUtil.setImage(img, 'lc_clipboard-check.svg', this.map);
				setTimeout(() => app.LOUtil.setImage(img, 'lc_copy.svg', this.map), timeout);
			}
		};

		const onFailure = (err: unknown) => {
			window.console.error('Error copying text to clipboard:', err);
			this.showSnackbar(_('Failed to copy error details'), null, null, timeout);
		};

		if (window.mode.isCODesktop()) {
			window.postMobileMessage('TEXTCLIPBOARD ' + text);
			onSuccess();
		} else if (navigator.clipboard && window.isSecureContext) {
			navigator.clipboard.writeText(text).then(onSuccess, onFailure);
		} else {
			const ta = document.createElement('textarea');
			ta.style.position = 'absolute';
			ta.style.opacity = '0';
			ta.value = text;
			document.body.appendChild(ta);
			ta.select();
			try {
				if (document.execCommand('copy')) onSuccess();
				else onFailure('execCommand returned false');
			} catch (err) {
				onFailure(err);
			} finally {
				document.body.removeChild(ta);
			}
		}
	}

	// Helper functions

	/**
	 * Moves a jQuery element vertically by a specified difference.
	 * @param obj - The jQuery element.
	 * @param diff - The vertical pixel difference.
	 */
	moveObjectVertically(obj: JQuery, diff: number): void {
		if (obj) {
			var prevTop = obj.css('top');
			if (prevTop) {
				prevTop = parseInt(prevTop.slice(0, -2)) + diff + 'px';
			}
			else {
				prevTop = diff + 'px';
			}
			obj.css({ top: prevTop });
			}
		}

	/**
	 * Sets a document type–specific preference.
	 * @param name - Preference name.
	 * @param value - Preference value.
	 */
	setDocTypePref(name: string, value: any): any {
		const docType = this.map.getDocType();
		return window.prefs.set(`${docType}.${name}`, value);
	}

	/**
	 * Sets several document type–specific preference items at once.
	 */
	setDocTypeMultiplePrefs(prefs: { [key: string]: string }) {
		const docType = this.map.getDocType();

		const deckPrefs: Record<string, string> = {};
		for (const [key, value] of Object.entries(prefs)) {
			deckPrefs[`${docType}.${key}`] = value
		}
		window.prefs.setMultiple(deckPrefs);
	}

	/**
	 * Retrieves a preference for the current document type.
	 * @param name - Preference name.
	 * @param defaultValue - Default value if not set.
	 */
	getDocTypePref(name: string, defaultValue?: any): any {
		const docType = this.map.getDocType();
		return window.prefs.get(`${docType}.${name}`, defaultValue);
	}

	/**
	 * Retrieves a boolean preference for the current document type.
	 * @param name - Preference name.
	 * @param defaultValue - Default value if not set.
	 */
	getBooleanDocTypePref(name: string, defaultValue: boolean = false): boolean {
		const docType = this.map.getDocType();
		return window.prefs.getBoolean(`${docType}.${name}`, defaultValue);
	}

	/**
	 * Whether the start-presentation buttons open the presenter console.
	 * Defaults on for the CODA desktop app and off for browser-based online.
	 */
	shouldShowPresenterConsole(): boolean {
		return this.getBooleanDocTypePref(
			'ShowPresenterConsole',
			window.mode.isCODesktop(),
		);
	}

	togglePresenterConsole(): void {
		const isOn = !this.shouldShowPresenterConsole();
		window.prefs.set(this.map.getDocType() + '.ShowPresenterConsole', isOn);
		this.reportToggleState('presenterconsole', isOn);
	}

	shouldPresentToAll(): boolean {
		return this.getBooleanDocTypePref('PresentToAll', false);
	}

	togglePresentToAll(): void {
		const isOn = !this.shouldPresentToAll();
		window.prefs.set(this.map.getDocType() + '.PresentToAll', isOn);
		this.reportToggleState('presenttoall', isOn);
	}

	/**
	 * Retrieves a preference for the current document type that holds one of the values of an enum.
	 * @param name - Preference name.
	 * @param choices - The enum whose values the preference may hold.
	 * @param defaultValue - The value when the preference is not set, or holds another value.
	 */
	getChoiceDocTypePref<T extends string>(
		name: string,
		choices: { [key: string]: T },
		defaultValue: T,
	): T {
		const stored = window.prefs.get(`${this.map.getDocType()}.${name}`);
		const values = Object.keys(choices).map((key) => choices[key]);
		return values.indexOf(stored) >= 0 ? stored : defaultValue;
	}

	/**
	 * The slide where the Present button of the Slide Show tab starts the slideshow. Defaults to
	 * the first slide.
	 */
	getPresentFrom(): PresentFrom {
		return this.getChoiceDocTypePref(
			'PresentFrom',
			PresentFrom,
			PresentFrom.Beginning,
		);
	}

	setPresentFrom(value: PresentFrom): void {
		window.prefs.set(this.map.getDocType() + '.PresentFrom', value);
	}

	/**
	 * Where the Present button of the Slide Show tab plays the slideshow. Defaults to full screen.
	 */
	getPresentView(): PresentView {
		return this.getChoiceDocTypePref(
			'PresentView',
			PresentView,
			PresentView.FullScreen,
		);
	}

	setPresentView(value: PresentView): void {
		window.prefs.set(this.map.getDocType() + '.PresentView', value);
	}

	getStartCompareChanges(): boolean {
		const compareChangesOption = window.coolParams.get('comparechanges');
		return compareChangesOption === 'true' || compareChangesOption === '1';
	}
}
