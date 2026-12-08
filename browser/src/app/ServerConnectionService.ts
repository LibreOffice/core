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

/*
 * This file contains service which will coordinate operations which
 * should happen on server connection changes.
 */

interface ViewSetting {
	zoteroAPIKey?: string;
	accessibilityState: boolean;
	signatureCertificate?: string;
	aiConfigured?: boolean;
	aiRequestTimeout?: string;
	aiModelName?: string;
	aiEthicalRating?: string;
	presentationViewMode?: string;
}

class ServerConnectionService {
	// True once sidebar initialization has finished.
	private sidebarSettled: boolean = false;
	// True once the side panes have been opened for the first load.
	private panesReserved: boolean = false;

	public constructor() {
		RenderManager.appendAfterVisualsReady(this.onVisualsReady.bind(this));
	}

	// below methods should be sorted in expected order of execution to help understand the init

	public onBasicUI() {
		app.console.debug('ServerConnectionService: onBasicUI');

		app.tableStyles = new TableStylesService();
		app.tableStyleGallery = new TableStyleGalleryService();
	}

	public onWopiProps(props: {
		AIConfigured: boolean;
		AIModelName: string;
		AIEthicalRating: string;
	}) {
		app.console.debug('ServerConnectionService: onWopiProps');

		if (!app.map) {
			app.console.error('ServerConnectionService: missing map reference');
			return;
		}

		this.setAIConfigured(!!props.AIConfigured);
		app.map.aiModelName = props.AIModelName || '';
		app.map.aiEthicalRating = props.AIEthicalRating || 'U';

		// Whether AI is configured decides whether the AI Assistant opens with
		// the document. This may land before or after the load, so both sides
		// call in and the later one acts.
		app.map.uiManager.initializeAIAssistant();
	}

	// The AI entry points depend on a configured provider, so the notebookbar
	// is rebuilt when that changes its layout.
	private setAIConfigured(configured: boolean) {
		// Undefined until the first reply lands, so compare as a boolean.
		if (!!app.map.isAIConfigured === configured) return;
		app.map.isAIConfigured = configured;
		// Until the document layer exists the notebookbar cannot tell its
		// document type, and would rebuild the tab empty; initializeAIAssistant()
		// does the rebuild once it can.
		if (app.map.getDocType())
			app.map.uiManager?.notebookbar?.impl?.refreshIfChanged();
	}

	public onViewSetting(viewSetting: ViewSetting) {
		app.console.debug('ServerConnectionService: onViewSetting');

		if (!app.map) {
			app.console.error('ServerConnectionService: missing map reference');
			return;
		}

		// Remember the view mode the user last used for this document. The
		// server keys a single mode per document, so the value is whichever the
		// document's type understands: ImpressTileLayer acts on notes/master,
		// WriterTileLayer on multipage. Each consumer ignores values it does
		// not recognise, so mirroring into both is harmless.
		app.impress.savedViewMode = viewSetting.presentationViewMode ?? null;
		app.writer.savedViewMode = viewSetting.presentationViewMode ?? null;

		this.setAIConfigured(!!viewSetting.aiConfigured);
		app.map.aiRequestTimeout =
			viewSetting.aiRequestTimeout ?
				Math.max(10, Number(viewSetting.aiRequestTimeout))
			:	300;
		app.map.aiModelName = viewSetting.aiModelName || '';
		app.map.aiEthicalRating = viewSetting.aiEthicalRating || 'U';

		app.map.uiManager.initializeAIAssistant();

		// The user just changed the AI provider from the settings dialog. Now
		// that isAIConfigured / aiModelName / aiEthicalRating reflect the new
		// state, give them the payoff.
		if (app.map._aiJustConfigured) {
			app.map._aiJustConfigured = false;
			if (app.LOUtil.isAIAssistantOn(app.map)) {
				// On the desktop apps the Options dialog opens over the
				// backstage, which covers the document. Close the backstage
				// first so the user lands back on the document and sees the
				// AI entry point and the AI sidebar.
				if (app.map.backstageView) app.map.backstageView.hide();
				const sidebar = JSDialog.getAIChatSidebar();
				if (!sidebar.isVisible()) {
					app.map.uiManager.selectAIAssistantTab();
					sidebar.show();
				}
			}
		}

		// The sidebar needs a configured provider to answer anything, so a
		// settings change that removed the provider closes a sidebar that is
		// still open. Any other change can swap the provider in use, e.g. a
		// Reset back to the server's, so an open sidebar shows the model name
		// and rating that now answer.
		if (JSDialog.AIChatSidebar?.isVisible()) {
			if (app.map.isAIConfigured)
				JSDialog.AIChatSidebar.refreshModelAndRating();
			else JSDialog.AIChatSidebar.hide();
		}

		let zoteroPlugin = app.map.zotero;
		const zoteroAPIKey = viewSetting.zoteroAPIKey;
		if (
			window.zoteroEnabled &&
			zoteroAPIKey &&
			!zoteroPlugin &&
			!window.mode.isSmallScreenDevice()
		) {
			app.console.debug('ServerConnectionService: initialize Zotero plugin');

			zoteroPlugin = window.L.control.zotero(app.map);
			zoteroPlugin.apiKey = zoteroAPIKey;

			app.map.zotero = zoteroPlugin;
			app.map.addControl(zoteroPlugin);

			zoteroPlugin.updateUserID();
		}
	}

	public onSpecializedUI(docType: string) {
		app.console.debug('ServerConnectionService: onSpecializedUI - ' + docType);
		app.map.fire('initializedui');
	}

	/// see _appLoadedConditions in Map.Wopi.js
	public onDocumentLoaded() {
		app.console.debug('ServerConnectionService: onDocumentLoaded');

		// This runs before the first tiles are requested, so the canvas takes the size left by
		// the side panes before the first slide is drawn. A reconnect loads again and keeps the
		// panes as the user left them.
		if (!this.panesReserved) {
			this.panesReserved = true;
			app.map.uiManager.reservePanesForLoad();
		}

		if (!app.map._extensions) {
			// Mark synchronously so a re-entry of onDocumentLoaded doesn't
			// kick off a second discovery; loadExtensions replaces this with
			// the real map once each manifest has resolved.
			app.map._extensions = {};
			window.L.loadExtensions(app.map, app.map.getDocType()).then(
				function (exts: { [id: string]: any }) {
					app.map._extensions = exts;
					// Nothing to add to the notebookbar tab or the menubar
					// submenu, the initial render's "no extensions" placeholder
					// is still correct, so skip the rebuild work:
					if (Object.keys(exts).length === 0) return;
					// Both the menubar's Extensions submenu and the
					// notebookbar's Extensions tab build from
					// app.map._extensions; refresh whichever is in use so the
					// just-discovered list shows up.
					if (app.map.menubar) app.map.menubar.refresh();
					// Every notebookbar is built again, also the one that waits for an
					// object active in place to come or go.
					if (app.map.uiManager) app.map.uiManager.refreshNotebookbarLayouts();
					if (app.map.contextToolbar) app.map.contextToolbar.refresh();
					// KeyboardShortcuts' class lives in a @ts-strict-ignore'd file, so
					// its methods are not visible to the strict compile of this file.
					(window.KeyboardShortcuts as any).applyExtensionKeybindings();
				},
			);
		}
	}

	public onVisualsReady() {
		app.console.debug('ServerConnectionService: onVisualsReady');

		// The welcome slideshow shows only the slides, with no notebookbar, sidebar or other
		// panels to set up.
		if (window.coolParams.get('welcome')) return;

		if (
			!window.mode.isSmallScreenDevice() &&
			!window.mode.isInteractivePreview()
		) {
			// show zotero items if needed
			const zoteroItems = [
				'zoteroaddeditbibliography',
				'zoterocontaineradd',
				'zoterocontainerrefresh',
				'zoteroSetDocPrefs',
				'references-zoterosetdocprefs-break',
			];
			const isWriter = app.map?._docLayer?.isWriter();
			if (isWriter && window.zoteroEnabled && app.map.zotero) {
				app.console.debug('ServerConnectionService: show UI for zotero');
				zoteroItems.forEach((id: string) =>
					app.map.uiManager.notebookbar.showItem(id),
				);
			} else {
				app.console.debug('ServerConnectionService: hide UI for zotero');
				zoteroItems.forEach((id: string) =>
					app.map.uiManager.notebookbar.hideItem(id),
				);
			}
		}

		// initialize notebookbar in core
		let sidebarRequested = false;
		if (!window.mode.isInteractivePreview()) {
			sidebarRequested = app.map.uiManager.initializeLateComponents();
		}
		JSDialog.RefreshScrollables();

		// With no sidebar requested, there is no sidebar message to wait for, so sidebar
		// initialization is finished here.
		if (!sidebarRequested) this.onSidebarSettled();
	}

	/// only called the first time the sidebar is shown
	public onShowSidebar() {
		app.console.debug('ServerConnectionService: onShowSidebar');
		app.map._docLayer.recalculateZoomOnResize();
	}

	/// called once, when sidebar initialization is finished: after the first sidebar message when
	/// the sidebar was requested, or straight after the late components otherwise
	public onSidebarSettled() {
		if (this.sidebarSettled) return;
		this.sidebarSettled = true;

		app.console.debug('ServerConnectionService: onSidebarSettled');

		if (app.onboardingTour) app.onboardingTour.onSidebarSettled();
	}

	public onNotebookbarInCoreInit() {
		app.console.debug('ServerConnectionService: onNotebookbarInCoreInit');
	}
}
