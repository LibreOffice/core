// @ts-strict-ignore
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

/* global app _ */

declare var JSDialog: any;

/*
	app.dispatcher.dispatch() will be used to call some actions so we can share the code
	This is mostly used by keyboard shortcuts etc, which need a base (for simplicity) to call actions.
*/

class Dispatcher {
	private actionsMap: any = {};
	// The action that shows again the deck that the sidebar shortcut hid, or null.
	private deckToShowAgain: string | null = null;
	private forgetsDeckToShowAgain = false;

	// The document's dispatcher, or a global one before the document has loaded.
	public static current(): Dispatcher {
		return app.dispatcher ? app.dispatcher : new Dispatcher('global');
	}

	private addGeneralCommands() {
		// Page the view by one screenful. Used by PageUp/PageDown in read-only
		// mode, where the keys must scroll the view rather than move the
		// (hidden) cursor in core.
		this.actionsMap['scrollpageup'] = function () {
			app.map.fire('scrollby', {
				x: 0,
				y: -app.activeDocument.activeLayout.viewedRectangle.pHeight,
			});
		};

		this.actionsMap['scrollpagedown'] = function () {
			app.map.fire('scrollby', {
				x: 0,
				y: app.activeDocument.activeLayout.viewedRectangle.pHeight,
			});
		};

		this.actionsMap['save'] = function (source?: string) {
			// Save only when not read-only.
			if (!app.map.isReadOnlyMode() && !app.map['wopi'].HideSaveOption) {
				app.map.fire('postMessage', {
					msgId: 'UI_Save',
					args: { source: source || 'toolbar' },
				});
				if (!app.map._disableDefaultAction['UI_Save']) {
					app.map.save(
						false /* An explicit save should terminate cell edit */,
						false /* An explicit save should save it again */,
					);
				}
			}
		};

		this.actionsMap['closeapp'] = () => {
			const postUICloseToIntegrator = () => {
				app.map.fire('postMessage', {
					msgId: 'UI_Close',
					args: { EverModified: app.map._everModified },
				});
			};

			if (window.ThisIsAnApp && !window.ThisIsTheEmscriptenApp) {
				if ((window as any).codaRemotePage) {
					app.map._saveAndClose(() => {
						(window as any).collab.leave();
						postUICloseToIntegrator();
						window.postMobileMessage('BYE'); // Native code closes the local copy on BYE
						if (!app.map._disableDefaultAction['UI_Close']) app.map.remove();
					});
					return;
				}
				window.postMobileMessage('BYE');
			} else {
				if (app.map) app.map.acceptPendingCellEdit();

				window.prefs.sendPendingBrowserSettingsUpdate();
				app.map.fire('postMessage', {
					msgId: 'close',
					args: { EverModified: app.map._everModified, Deprecated: true },
				});
				postUICloseToIntegrator();
			}
			if (!app.map._disableDefaultAction['UI_Close']) app.map.remove();
		};

		this.actionsMap['onboardingtour'] = () => {
			if (app.onboardingTour) app.onboardingTour.start();
		};

		this.actionsMap['userlist'] = () => {
			if (app.map.userList) app.map.userList.openDropdown();
		};

		this.actionsMap['print'] = function () {
			app.map.print();
		};
		this.actionsMap['print-notespages'] = function () {
			// To Export only notes with slides both should be true (ExportNotesPages, ExportOnlyNotesPages).
			// As ExportOnlyNotesPages is kind of child condition to ExportNotesPages.
			const options = {
				ExportNotesPages: {
					type: 'boolean',
					value: true,
				},
				ExportOnlyNotesPages: {
					type: 'boolean',
					value: true,
				},
			};
			const optionsString = JSON.stringify(options);
			app.map.print(optionsString);
		};
		this.actionsMap['repair'] = function () {
			app.socket.sendMessage('commandvalues command=.uno:DocumentRepair');
		};

		this.actionsMap['remotelink'] = function () {
			app.map.fire('postMessage', { msgId: 'UI_PickLink' });
		};
		this.actionsMap['remoteaicontent'] = function () {
			app.map.fire('postMessage', { msgId: 'UI_InsertAIContent' });
		};
		// TODO: deduplicate
		this.actionsMap['hyperlinkdialog'] = function () {
			app.map.sendUnoCommand('.uno:HyperlinkDialog');
		};
		this.actionsMap['inserthyperlink'] = () => {
			app.map.sendUnoCommand('.uno:HyperlinkDialog');
		};
		this.actionsMap['rev-history'] = function () {
			app.map.openRevisionHistory();
		};
		this.actionsMap['shareas'] = function () {
			app.map.openShare();
		};

		this.actionsMap['savecomments'] = function () {
			if (app.isCommentEditingAllowed()) {
				app.map.fire('postMessage', { msgId: 'UI_Save' });
				if (!app.map._disableDefaultAction['UI_Save']) {
					app.map.save(false, false);
				}
			}
		};

		this.actionsMap['insertmultimedia'] = function () {
			app.LOUtil.openFilePicker('insertmultimedia');
		};
		this.actionsMap['recordcamera'] = function () {
			MediaRecording.start('camera');
		};
		this.actionsMap['recordaudio'] = function () {
			MediaRecording.start('audio');
		};
		this.actionsMap['remotemultimedia'] = function () {
			app.map.fire('postMessage', {
				msgId: 'UI_InsertFile',
				args: {
					callback: 'Action_InsertMultimedia',
					mimeTypeFilter: app.LOUtil.mediaMimeFilter,
				},
			});
		};

		this.actionsMap['localcomparedocuments'] = function () {
			app.LOUtil.openFilePicker('comparedocuments');
		};
		this.actionsMap['remotecomparedocuments'] = function () {
			app.map.fire('postMessage', {
				msgId: 'UI_InsertFile',
				args: {
					callback: 'Action_CompareDocuments',
					mimeTypeFilter: app.LOUtil.documentMimeFilter,
				},
			});
		};

		this.actionsMap['switchtoedit'] = function () {
			if (app.isReadOnly() && !app.map['wopi']?.UserCanWrite) return;
			app.map.uiManager.permissionViewMode?.handleModeSelection('edit');
		};

		this.actionsMap['closetablet'] = function () {
			app.map.uiManager.enterReadonlyOrClose();
		};

		this.actionsMap['toggledarktheme'] = function () {
			app.map.uiManager.toggleDarkMode();
		};
		this.actionsMap['invertbackground'] = function () {
			app.map.uiManager.toggleInvert();
		};
		this.actionsMap['home-search'] = function () {
			app.map.uiManager.focusSearch();
		};
		this.actionsMap['backstage-new'] = function () {
			if (app.map.backstageView) {
				app.map.backstageView.show('new');
			}
		};
		this.actionsMap['renamedocument'] = function () {
			app.map.uiManager.renameDocument();
		};
		this.actionsMap['togglewasm'] = function () {
			app.map.uiManager.toggleWasm();
		};

		this.actionsMap['languagemenu'] = function () {
			app.map.fire('morelanguages');
		};
		this.actionsMap['morelanguages-selection'] = function () {
			app.map.fire('morelanguages', { applyto: 'selection' });
		};
		this.actionsMap['morelanguages-paragraph'] = function () {
			app.map.fire('morelanguages', { applyto: 'paragraph' });
		};
		this.actionsMap['morelanguages-all'] = function () {
			app.map.fire('morelanguages', { applyto: 'all' });
		};
		this.actionsMap['localgraphic'] = function () {
			app.LOUtil.openFilePicker('insertgraphic');
		};
		this.actionsMap['remotegraphic'] = this.actionsMap['insertremotegraphic'] =
			function () {
				app.map.fire('postMessage', { msgId: 'UI_InsertGraphic' });
			};
		this.actionsMap['importslides'] = function () {
			const pane = app.map.slideImportPane;
			if (pane) pane.open();
		};
		this.actionsMap['closeimportslides'] = function () {
			if (app.map.slideImportPane) app.map.slideImportPane.close();
		};
		this.actionsMap['updateslidelinks'] = function () {
			LinkUpdate.updateAll(app.map);
		};
		// These act on the slide on show, or on the section that holds it.
		this.actionsMap['updatelinkedslide'] = function () {
			const links = app.map.slideLinks;
			if (links)
				LinkUpdate.update(app.map, { kind: 'slides', id: links.currentPart() });
		};
		this.actionsMap['updatelinkedsection'] = function () {
			const links = app.map.slideLinks;
			if (!links) return;
			const section = links
				.linksOf(links.currentPart())
				.find((link: SlideLink) => link.unit === 'section');
			if (section)
				LinkUpdate.update(app.map, { kind: 'slides', id: section.id });
		};
		this.actionsMap['updatelinkedpresentation'] = function () {
			const links = app.map.slideLinks;
			if (!links) return;
			const presentation = links
				.linksOf(links.currentPart())
				.find((link: SlideLink) => link.unit === 'presentation');
			if (presentation)
				LinkUpdate.update(app.map, { kind: 'slides', id: presentation.id });
		};
		this.actionsMap['unlinkslide'] = function () {
			const links = app.map.slideLinks;
			if (links) links.breakLink(links.currentPart());
		};

		this.actionsMap['showhelp'] = function () {
			app.map.showHelp('online-help-content');
		};

		this.actionsMap['focustonotebookbar'] = function () {
			const tabsContainer = document.getElementsByClassName(
				'notebookbar-tabs-container',
			)[0].children[0];
			let elementToFocus: HTMLButtonElement;
			if (tabsContainer) {
				for (let i = 0; i < tabsContainer.children.length; i++) {
					if (tabsContainer.children[i].classList.contains('selected')) {
						elementToFocus = tabsContainer.children[i] as HTMLButtonElement;
						break;
					}
				}
			}
			if (!elementToFocus)
				elementToFocus = document.getElementById(
					'Home-tab-label',
				) as HTMLButtonElement;

			elementToFocus.focus();
		};

		// F6 steps forward and Shift+F6 back through the on-screen regions.
		this.actionsMap['focusnextregion'] = () => {
			this.focusRegion(1);
		};
		this.actionsMap['focuspreviousregion'] = () => {
			this.focusRegion(-1);
		};

		this.actionsMap['saveas'] = function () {
			if (app.map && app.map.uiManager.getCurrentMode() === 'notebookbar') {
				app.map.openSaveAs(); // Opens save as dialog if integrator supports it.
			}
		};

		this.actionsMap['insertcomment'] = function () {
			app.map.insertComment();
		};

		this.actionsMap['insertthreadedcomment'] = function () {
			app.map.insertThreadedComment();
		};

		this.actionsMap['showcommentsnavigator'] = function (data?: any) {
			if (
				!document
					.getElementById('navigation-sidebar')
					.classList.contains('visible')
			)
				app.map.sendUnoCommand('.uno:Navigator?Navigator:bool=true');
			app.map.sendUnoCommand(
				'.uno:NavigatorSelectComment?CommentId:short=' +
					(data ? (data as number) : 0),
			);
		};

		this.actionsMap['zoomin'] = () => {
			app.zoomControl.zoomTo(
				app.zoomControl.getTargetZoom() + 1,
				undefined,
				true,
			);
		};
		this.actionsMap['zoomout'] = () => {
			app.zoomControl.zoomTo(
				app.zoomControl.getTargetZoom() - 1,
				undefined,
				true,
			);
		};
		this.actionsMap['zoomreset'] = () => {
			if (app.activeDocument && app.activeDocument.activeLayout)
				app.activeDocument.activeLayout.resetViewZoomLevel();
		};
		this.actionsMap['fitwidthzoom'] = () => {
			if (OverviewNavigation.fitNearestPreview(OverviewNavigation.fitFillRatio))
				return;
			if (app.activeDocument.activeLayout)
				app.activeDocument.activeLayout.adjustViewZoomLevel();
		};

		this.actionsMap['zoomSettings'] = () => {
			(app.map as any).settings.showSettingsDialog('zoom-behaviour');
		};

		this.actionsMap['dictionarysettings'] = () => {
			(app.map as any).settings.showSettingsDialog('wordbook');
		};

		this.actionsMap['searchprev'] = () => {
			app.searchService.searchPrevious();
		};
		this.actionsMap['searchnext'] = () => {
			app.searchService.searchNext();
		};
		this.actionsMap['cancelsearch'] = () => {
			app.map.cancelSearch();
		};
		this.actionsMap['showsearchbar'] = () => {
			$('#toolbar-down').hide();
			$('#showsearchbar').removeClass('over');
			$('#toolbar-search').show();
			if (!app.isReadOnly() && app.map.isReadOnlyMode())
				$('#mobile-edit-button').hide();
			window.L.DomUtil.get('search-input').focus();
		};
		this.actionsMap['hidesearchbar'] = () => {
			$('#toolbar-search').hide();
			app.map.fire('searchend');
			app.map._onGotFocus();
			if (app.map.isEditMode()) $('#toolbar-down').show();
			/** show edit button if only we are able to edit but in readonly mode */
			if (!app.isReadOnly() && app.map.isReadOnlyMode())
				$('#mobile-edit-button').css('display', 'flex');
		};

		this.actionsMap['prev'] = () => {
			if (app.map._docLayer._docType === 'text') app.map.goToPage('prev');
			else app.map.setPart('prev');
		};
		this.actionsMap['next'] = () => {
			if (app.map._docLayer._docType === 'text') app.map.goToPage('next');
			else app.map.setPart('next');
		};

		this.actionsMap['inserttextbox'] = () => {
			// in a view that draws from objects the text box is dragged out or clicked where it goes
			if (ClassicCreateContext.canCreate(ClassicCreateContext.text))
				ClassicCreateContext.start(ClassicCreateContext.text);
			else app.map.sendUnoCommand('.uno:Text?CreateDirectly:bool=true');
		};
		this.actionsMap['insertannotation'] = () => {
			app.map.insertComment();
		};

		this.actionsMap['fold'] = () => {
			app.map.uiManager.toggleMenubar();
		};

		this.actionsMap['close'] = this.actionsMap['closemobile'] = () => {
			app.map.uiManager.enterReadonlyOrClose();
		};

		this.actionsMap['serveraudit'] = () => {
			app.map.serverAuditDialog.open();
		};

		this.actionsMap['togglea11ystate'] = () => {
			if (app.map._lockAccessibilityOn) {
				return;
			}
			var prevAccessibilityState =
				window.prefs.getBoolean('accessibilityState');
			app.map.setAccessibilityState(!prevAccessibilityState);
		};

		this.actionsMap['notebookbar-layout-standard'] = () => {
			app.map.uiManager.setNotebookbarLayout('standard');
		};
		this.actionsMap['notebookbar-layout-one-row'] = () => {
			app.map.uiManager.setNotebookbarLayout('one-row');
		};
		this.actionsMap['notebookbar-layout-compact'] = () => {
			app.map.uiManager.onChangeUIMode({ mode: 'classic', force: true });
		};

		this.actionsMap['toggleuimode'] = () => {
			if (app.map.uiManager.shouldUseNotebookbarMode()) {
				app.map.uiManager.onChangeUIMode({ mode: 'classic', force: true });
			} else {
				app.map.uiManager.onChangeUIMode({ mode: 'notebookbar', force: true });
			}
		};

		this.actionsMap['showruler'] = () => {
			app.map.uiManager.toggleRuler();
		};

		this.actionsMap['togglenavigator'] = () => {
			app.map.navigator?.toggleFromShortcut();
		};

		// The sidebar shortcut hides the deck that fills the dock, and shows it again. A deck of the
		// engine shows again on the deck that the engine showed last. The Transitions, Animations,
		// and Cleanup decks are built here, and each of them opens and closes with its own action,
		// which shows it again until another deck fills the dock.
		this.actionsMap['togglesidebar'] = () => {
			const sidebar = app.map.sidebar;
			if (!sidebar) return;
			const clientDeck = this.clientDeckInDock();
			if (sidebar.isVisible()) {
				this.deckToShowAgain = null;
				app.socket.sendMessage('uno .uno:SidebarHide');
			} else if (clientDeck) {
				this.dispatch(clientDeck);
				this.rememberDeckToShowAgain(clientDeck);
			} else if (this.deckToShowAgain) {
				const deck = this.deckToShowAgain;
				this.deckToShowAgain = null;
				this.dispatch(deck);
			} else {
				sidebar.noteShowRequest();
				app.socket.sendMessage('uno .uno:SidebarShow');
			}
		};

		this.actionsMap['showstylelistdeck'] = () => {
			app.map.uiManager.showStyleListDeck();
		};

		this.actionsMap['showstatusbar'] = () => {
			app.map.uiManager.toggleStatusBar();
		};

		this.actionsMap['collapsenotebookbar'] = () => {
			app.map.uiManager.collapseNotebookbar();
		};

		this.actionsMap['showmenubar'] = () => {
			app.map.uiManager.showMenubar();
			this.focusTopBar();
		};

		this.actionsMap['validatedialogsa11y'] = () => {
			if (window.app.a11yValidator) {
				window.app.a11yValidator.validateAllOpenDialogs();
			} else {
				console.warn('A11yValidator not available');
			}
		};

		this.actionsMap['validatesidebara11y'] = () => {
			if (window.app.a11yValidator) {
				window.app.a11yValidator.validateSidebar();
			} else {
				console.warn('A11yValidator not available');
			}
		};

		this.actionsMap['validatenotebookbara11y'] = () => {
			if (window.app.a11yValidator) {
				window.app.a11yValidator.validateNotebookbar();
			} else {
				console.warn('A11yValidator not available');
			}
		};
	}

	// Move keyboard focus into the the notebookbar (or the menubar when
	// the classic interface is in use). Returns false when there is
	// nothing to focus.
	// The action of the deck built in the client that fills the sidebar dock, or null.
	private clientDeckInDock(): string | null {
		const panels = app.map.sidebarFromNotebookbar;
		if (panels?.isShowingDeck(NotebookbarBasedSidebarId.Transitions))
			return 'transitiondeck';
		if (panels?.isShowingDeck(NotebookbarBasedSidebarId.Animations))
			return 'animationdeck';
		if (app.map.cleanupSidebar?.isShown()) return 'cleanupdeck';
		return null;
	}

	// Notes the action that shows a deck again, which holds until another deck fills the dock.
	private rememberDeckToShowAgain(deck: string) {
		this.deckToShowAgain = deck;
		if (this.forgetsDeckToShowAgain) return;
		this.forgetsDeckToShowAgain = true;
		app.map.on('dockcontent', (e: { jsontype: string | null }) => {
			if (e.jsontype) this.deckToShowAgain = null;
		});
	}

	private focusTopBar(): boolean {
		if (app.map.uiManager.getCurrentMode() === 'notebookbar') {
			this.actionsMap['focustonotebookbar']();
			return true;
		}
		const firstMenu = document.querySelector<HTMLElement>(
			'#main-menu > li > a[tabindex="0"]',
		);
		if (!firstMenu) return false;
		firstMenu.focus();
		return true;
	}

	// The focusable areas of the application, in the order F6 walks through
	// them.
	//
	// focus returns true when it actually moved keyboard focus into the
	// area, so focusRegion can skip to the next area instead of swallowing
	// the key press.
	//
	// An area defines blur only when it leaves sticky focus state behind that
	// has to be cleared as focus moves away from it.
	getFocusRegions(): Array<{
		name: string;
		available: () => boolean;
		hasFocus: () => boolean;
		focus: () => boolean;
		blur?: () => void;
	}> {
		const contains = (element: HTMLElement | null) =>
			!!element && element.contains(document.activeElement);
		const isVisible = (element: HTMLElement | null) =>
			!!element && element.offsetParent !== null;
		const docType = app.map._docLayer ? app.map._docLayer._docType : '';
		const preview = () =>
			app.map._docLayer && (app.map._docLayer as any)._preview;

		const focusFirstIn = (element: HTMLElement | null) => {
			const focusables = element && JSDialog.GetFocusableElements(element);
			if (!focusables || !focusables.length) return false;
			focusables[0].focus();
			return true;
		};

		const topBar = {
			name: 'topBar',
			available: () => true,
			hasFocus: () =>
				contains(document.querySelector('.notebookbar-tabs-container')) ||
				contains(document.getElementById('main-menu')),
			focus: () => this.focusTopBar(),
		};

		const topToolbar = {
			name: 'topToolbar',
			available: () => {
				if (app.map.uiManager.getCurrentMode() === 'notebookbar') return false;
				const bar = document.getElementById('toolbar-up');
				if (!isVisible(bar)) return false;
				const focusables = JSDialog.GetFocusableElements(bar);
				return !!focusables && focusables.length > 0;
			},
			hasFocus: () => contains(document.getElementById('toolbar-up')),
			focus: () => focusFirstIn(document.getElementById('toolbar-up')),
		};

		const formulaBarRow = () => document.getElementById('formulabar-row');

		const formulaBarWidgets = () => {
			const row = formulaBarRow();
			if (!row) return [];
			return Array.from(
				row.querySelectorAll<HTMLElement>(
					'input:not([disabled]), button:not([disabled]), [tabindex="0"]',
				),
			).filter((element) => element.offsetParent !== null);
		};

		const formulaBar = {
			name: 'formulaBar',
			available: () =>
				!app.isReadOnly() &&
				isVisible(document.getElementById('sc_input_window')),
			hasFocus: () =>
				app.map.calcInputBarHasFocus() && !contains(formulaBarRow()),
			focus: () => !!(app.map.formulabar && app.map.formulabar.focus()),
			blur: () => {
				if (app.map.formulabar) app.map.onFormulaBarBlur();
			},
		};

		const formulaBarToolbar = {
			name: 'formulaBarToolbar',
			available: () => formulaBarWidgets().length > 0,
			hasFocus: () => contains(formulaBarRow()),
			focus: () => {
				const widgets = formulaBarWidgets();
				if (!widgets.length) return false;
				widgets[0].focus();
				return true;
			},
		};

		// The docked panel on the left is a single container that shows one
		// tab at a time. For presentation and drawing that tab is the slide
		// sorter, for every doc type it can be the navigator tree. One region
		// covers the container and focuses whichever tab is currently showing.
		const slideSorterShowing = () =>
			app.map.isPresentationOrDrawing() &&
			isVisible(document.getElementById('slide-sorter'));

		const navigationSidebar = {
			name: 'navigationSidebar',
			available: () =>
				slideSorterShowing() ||
				(!!app.map.navigator && app.map.navigator.isNavigationPanelVisible()),
			hasFocus: () => contains(document.getElementById('navigation-sidebar')),
			focus: () => {
				if (slideSorterShowing()) {
					if (!preview()) return false;
					preview().focusCurrentSlide();
					preview().partsFocused = true;
					return true;
				}
				if (!app.map.navigator) return false;
				app.map.navigator.focusNavigationItem();
				// focusNavigationItem picks the tree row itself, so report
				// back whether focus actually moved into the panel.
				return contains(document.getElementById('navigation-sidebar'));
			},
			blur: () => {
				if (preview()) preview().partsFocused = false;
			},
		};

		const documentArea = {
			name: 'documentArea',
			available: () => true,
			hasFocus: () => app.map.hasFocus() && !app.map.calcInputBarHasFocus(),
			focus: () => {
				app.map.focus();
				return true;
			},
		};

		// shown over the document while the caret is in a link
		const linkPopUp = {
			name: 'linkPopUp',
			available: () => URLPopUpSection.isOpen(),
			hasFocus: () =>
				URLPopUpSection.isOpen() &&
				contains(URLPopUpSection.getCurrent().getHTMLObject()),
			focus: () => focusFirstIn(URLPopUpSection.getCurrent().getHTMLObject()),
		};

		const commentList = () =>
			app.sectionContainer &&
			(app.sectionContainer.getSectionWithName(
				app.CSections.CommentList.name,
			) as cool.CommentSection);

		const comments = {
			name: 'comments',
			available: () =>
				!!commentList() && commentList().getNavigableComments().length > 0,
			hasFocus: () =>
				!!document.activeElement &&
				!!document.activeElement.closest('.cool-annotation'),
			focus: () => !!commentList() && commentList().focusCommentRegion(),
		};

		const sidebar = {
			name: 'sidebar',
			available: () => !!app.map.sidebar && app.map.sidebar.isVisible(),
			hasFocus: () => !!app.map.sidebar && contains(app.map.sidebar.wrapper),
			focus: () => focusFirstIn(app.map.sidebar.wrapper),
		};

		const statusBar = {
			name: 'statusBar',
			available: () => {
				const bar = document.getElementById('toolbar-down');
				if (!isVisible(bar)) return false;
				const focusables = JSDialog.GetFocusableElements(bar);
				return !!focusables && focusables.length > 0;
			},
			hasFocus: () => contains(document.getElementById('toolbar-down')),
			focus: () => focusFirstIn(document.getElementById('toolbar-down')),
		};

		const sheetTabs = {
			name: 'sheetTabs',
			available: () =>
				isVisible(document.getElementById('spreadsheet-toolbar')),
			hasFocus: () => {
				const active = document.activeElement;
				return !!active && active.classList.contains('spreadsheet-tab');
			},
			focus: () => {
				const tab =
					document.querySelector<HTMLElement>('.spreadsheet-tab-selected') ||
					document.querySelector<HTMLElement>('.spreadsheet-tab');
				if (!tab) return false;
				tab.focus();
				return true;
			},
		};

		const regions = [topBar];
		regions.push(topToolbar);
		if (docType === 'spreadsheet') {
			regions.push(formulaBar);
			regions.push(formulaBarToolbar);
		}
		regions.push(navigationSidebar);
		regions.push(documentArea);
		regions.push(linkPopUp);
		if (docType !== 'spreadsheet') regions.push(comments);
		regions.push(sidebar);
		if (docType === 'spreadsheet') regions.push(sheetTabs);
		regions.push(statusBar);
		return regions;
	}

	private focusRegion(direction: number) {
		const regions = this.getFocusRegions().filter((region) =>
			region.available(),
		);
		if (!regions.length) return;

		const wrap = (index: number) =>
			((index % regions.length) + regions.length) % regions.length;
		const current = regions.findIndex((region) => region.hasFocus());

		// The first region to try is the neighbour in the requested direction.
		// When nothing is focused yet, start at the near end of the ring.
		let start;
		if (current !== -1) start = wrap(current + direction);
		else start = direction > 0 ? 0 : regions.length - 1;

		// Walk the ring from there, skipping any region that declines
		// focus, until one takes it. Clear that region's sticky focus
		// state only when there is another region to move to (so a
		// ring that has only one region is left unchanged).
		let blurred = false;
		for (let step = 0; step < regions.length; step++) {
			const index = wrap(start + direction * step);
			if (index === current) break;
			if (!blurred && current !== -1 && regions[current].blur) {
				regions[current].blur();
				blurred = true;
			}
			if (regions[index].focus()) return;
		}
	}

	// Sending an unconfigured user to the Options dialog only helps where
	// that dialog exists. Where it does not, AI has to come from the server
	// configuration, so say who can turn it on rather than opening a dialog
	// that has nothing to offer.
	private static openAISetup() {
		if (!app.LOUtil.canOpenSettings()) {
			app.map.uiManager.showSnackbar(
				_('AI is not configured, contact your administrator'),
			);
			return;
		}
		(app.map as any).settings.showSettingsDialog('ai-section');
	}

	private addAICommands() {
		// None of these can answer without a provider, so an unconfigured user
		// gets the setup path instead of a sidebar that cannot reply. The first
		// use of the AI Assistant shows the first use notice, and the action
		// runs once the user continues.
		const requireAI = (run: (sidebar: any) => void) => {
			return function () {
				if (app.LOUtil.isAIAssistantTurnedOff()) {
					app.map.uiManager.showAIAssistantTurnedOff();
					return;
				}
				if (!app.map.isAIConfigured) {
					Dispatcher.openAISetup();
					return;
				}
				const runAction = () => run(JSDialog.getAIChatSidebar());
				const notice = JSDialog.AIFirstUseNotice;
				if (notice.isDue()) notice.ask(runAction);
				else runAction();
			};
		};

		const showAIChat = requireAI((sidebar) => sidebar.show());
		this.actionsMap['aichat'] = function () {
			// Closing the AI Assistant needs no notice.
			if (JSDialog.AIChatSidebar?.isVisible()) JSDialog.AIChatSidebar.hide();
			else showAIChat();
		};

		this.actionsMap['helpfixformulaerror'] = requireAI((sidebar) => {
			if (!sidebar.isVisible()) sidebar.show();
			sidebar.diagnoseFormulaError();
		});

		for (const action of JSDialog.AIAssistantTab?.getQuickActions() ?? []) {
			if (!action.prompt) continue;
			this.actionsMap['aichatquick-' + action.id] = requireAI((sidebar) =>
				sidebar.runOnSelection(action.prompt),
			);
		}

		this.actionsMap['aichatcreateslides'] = requireAI((sidebar) =>
			sidebar.createSlides(),
		);

		this.actionsMap['aichatgenerateimage'] = requireAI((sidebar) =>
			sidebar.generateImage(),
		);

		this.actionsMap['aichatspeakernotes'] = requireAI((sidebar) =>
			sidebar.generateSpeakerNotes(),
		);

		this.actionsMap['aichatcreateformula'] = requireAI((sidebar) =>
			sidebar.createFormula(),
		);

		this.actionsMap['aichatcleanupdata'] = requireAI((sidebar) =>
			sidebar.sanityCheckData(),
		);

		this.actionsMap['aiassistantoff'] = function () {
			app.map.uiManager.setAIAssistantTurnedOff(true);
		};

		this.actionsMap['aiassistanton'] = function () {
			app.map.uiManager.setAIAssistantTurnedOff(false);
		};
	}

	private addExportCommands() {
		this.actionsMap['createmasterdocument'] = function () {
			app.map.sendUnoCommand('.uno:NewGlobalDoc');
		};

		this.actionsMap['exportpdf'] = function () {
			app.map.sendUnoCommand('.uno:ExportToPDF', {
				SynchronMode: {
					type: 'boolean',
					value: false,
				},
			});
		};

		this.actionsMap['exportdirectpdf'] = function () {
			app.map.sendUnoCommand('.uno:ExportDirectToPDF', {
				SynchronMode: {
					type: 'boolean',
					value: false,
				},
			});
		};

		this.actionsMap['exportepub'] = function () {
			app.map.sendUnoCommand('.uno:ExportToEPUB', {
				SynchronMode: {
					type: 'boolean',
					value: false,
				},
			});
		};
	}

	private addCalcCommands() {
		this.actionsMap['sheettabmenu'] = function () {
			if (app.map.tabsControl)
				app.map.tabsControl.openContextMenuForFocusedTab();
		};

		this.actionsMap['rowcolumnheadermenu'] = function () {
			const map: any = app.map;
			let sectionName: string = null;
			if (map.wholeColumnSelected)
				sectionName = app.CSections.ColumnHeader.name;
			else if (map.wholeRowSelected) sectionName = app.CSections.RowHeader.name;

			if (!sectionName) return;

			const section: any = app.sectionContainer.getSectionWithName(sectionName);
			if (section && section.openContextMenuForCurrentSelection)
				section.openContextMenuForCurrentSelection();
		};

		// Save the cell edit. On a small screen the edit is saved with an Enter key
		// press, so the cell cursor also moves on to the next cell.
		this.actionsMap['acceptformula'] = function () {
			if (!window.mode.phoneView()) {
				app.dispatcher.acceptFormulaInPlace();
				return;
			}

			app.map.focus();
			app.map._docLayer.postKeyboardEvent(
				'input',
				app.map.keyboard.keyCodes.enter,
				app.map.keyboard._toUNOKeyCode(app.map.keyboard.keyCodes.enter),
			);

			app.map.onFormulaBarBlur();
			app.map.formulabarBlur();
			app.map.formulabarSetDirty();
		};

		this.actionsMap['cancelformula'] = function () {
			app.map.sendUnoCommand('.uno:Cancel');
			app.map.onFormulaBarBlur();
			app.map.formulabarBlur();
			app.map.formulabarSetDirty();
		};

		this.actionsMap['startformula'] = function () {
			app.map.sendUnoCommand('.uno:StartFormula');
			app.map.onFormulaBarFocus();
			app.map.formulabarFocus();
			app.map.formulabarSetDirty();
		};

		this.actionsMap['functiondialog'] = function () {
			if (window.mode.phoneView() && app.map._functionWizardData) {
				app.map._docLayer._closeMobileWizard();
				app.map._docLayer._openMobileWizard(app.map._functionWizardData);
				app.map.formulabarSetDirty();
			} else {
				app.map.sendUnoCommand('.uno:FunctionDialog');
			}
		};

		this.actionsMap['print-active-sheet'] = function () {
			const currentSheet = app.map._docLayer._selectedPart + 1;
			const options = {
				ExportFormFields: {
					type: 'boolean',
					value: false,
				},
				ExportNotes: {
					type: 'boolean',
					value: false,
				},
				SheetRange: {
					type: 'string',
					value: currentSheet + '-' + currentSheet,
				},
			};
			const optionsString = JSON.stringify(options);
			app.map.print(optionsString);
		};

		this.actionsMap['print-all-sheets'] = function () {
			app.map.print();
		};
		this.actionsMap['togglerelative'] = function () {
			app.map.sendUnoCommand('.uno:ToggleRelative');
		};
		this.actionsMap['focusonaddressinput'] = function () {
			document.getElementById('#addressInput input').focus();
		};

		// sheets toolbar
		this.actionsMap['insertsheet'] = function () {
			// The tab strip's DOM only catches up with the true sheet count once
			// the engine's status round-trip for a previous insert comes back, so
			// a burst of clicks would all read the same stale count. The part
			// count the map already tracks is incremented synchronously on every
			// insertPage() call, so it stays correct across a rapid burst.
			var nPos = app.map.getNumberOfParts();
			app.map.insertPage(nPos);
			app.map.insertPage.scrollToEnd = true;
		};
		this.actionsMap['firstrecord'] = function () {
			$('#spreadsheet-tab-scroll').scrollLeft(0);
		};
		this.actionsMap['nextrecord'] = function () {
			// TODO: We should get visible tab's width instead of 60px
			$('#spreadsheet-tab-scroll').scrollLeft(
				$('#spreadsheet-tab-scroll').scrollLeft() + 60,
			);
		};
		this.actionsMap['prevrecord'] = function () {
			$('#spreadsheet-tab-scroll').scrollLeft(
				$('#spreadsheet-tab-scroll').scrollLeft() - 30,
			);
		};
		this.actionsMap['lastrecord'] = function () {
			// Set a very high value, so that scroll is set to the maximum possible value internally.
			// https://developer.mozilla.org/en-US/docs/Web/API/Element/scrollLeft
			window.L.DomUtil.get('spreadsheet-tab-scroll').scrollLeft = 100000;
		};
		this.actionsMap['columnrowhighlight'] = function () {
			var newState = !app.map.uiManager.getHighlightMode();
			app.map.uiManager.setHighlightMode(newState);

			if (newState) FocusCellSection.showFocusCellSection();
			else FocusCellSection.hideFocusCellSection();

			app.sectionContainer.requestReDraw();
		};

		this.actionsMap['defaultborderstyle'] = () => {
			app.map.sendUnoCommand(
				window.getBorderStyleUNOCommand(0, 0, 1, 0, 0, 0, 0),
			);
		};
	}

	private updatePresentationLeader(isWelcomePresentation: boolean) {
		const presenter = app.map.slideShowPresenter;
		if (!presenter || presenter._checkAlreadyPresenting()) return;
		presenter.setLeader(
			app.map.uiManager.shouldPresentToAll() &&
				!isWelcomePresentation &&
				!presenter.isFollower(),
		);
	}

	private isWelcomePresentation(): boolean {
		return window.coolParams.get('welcome') === 'true';
	}

	// Starts the slideshow at startSlideNumber, full screen or inside the document window. The
	// Presenter View toggle decides whether the presenter console opens too. The welcome slideshow
	// always plays plain.
	private startPresentation(
		startSlideNumber: number,
		inWindow: boolean,
		isWelcomePresentation: boolean,
	) {
		if (!window.canvasSlideshowEnabled) {
			app.map.fire(inWindow ? 'presentinwindow' : 'fullscreen', {
				startSlideNumber,
				isWelcomePresentation,
			});
			return;
		}

		this.updatePresentationLeader(isWelcomePresentation);
		if (
			!isWelcomePresentation &&
			app.map.uiManager.shouldShowPresenterConsole()
		)
			app.map.fire('newpresentinconsole', {
				startSlideNumber,
				inDocumentWindow: inWindow,
			});
		else if (inWindow)
			app.map.fire('newpresentinwindow', {
				startSlideNumber,
				isWelcomePresentation,
			});
		else app.map.fire('newfullscreen', { startSlideNumber });
	}

	private addImpressAndDrawCommands() {
		this.actionsMap['presentation'] = this.actionsMap[
			'fullscreen-presentation'
		] = () => {
			this.startPresentation(0, false, this.isWelcomePresentation());
		};

		// The slideshow starts at data.startSlideNumber when given, otherwise at the current slide.
		this.actionsMap['presentation-currentslide'] = (data?: any) => {
			const startSlideNumber =
				data && data.startSlideNumber !== undefined ?
					data.startSlideNumber
				:	app.map.getCurrentPartNumber();
			this.startPresentation(startSlideNumber, false, false);
		};

		this.actionsMap['presentinwindow'] = this.actionsMap['present-in-window'] =
			() => {
				this.startPresentation(0, true, this.isWelcomePresentation());
			};

		// The slideshow starts where the Present From and View choices of the Slide Show tab say.
		this.actionsMap['slideshow-present'] = () => {
			const uiManager = app.map.uiManager;
			const startSlideNumber =
				uiManager.getPresentFrom() === PresentFrom.CurrentSlide ?
					app.map.getCurrentPartNumber()
				:	0;
			this.startPresentation(
				startSlideNumber,
				uiManager.getPresentView() === PresentView.Window,
				this.isWelcomePresentation(),
			);
		};

		this.actionsMap['followmepresentation'] = this.actionsMap[
			'presentation-follow-me'
		] = () => {
			app.map.slideShowPresenter.setLeader(true);
			app.map.fire('newpresentinwindow');
		};

		this.actionsMap['followpresentation'] = this.actionsMap[
			'presentation-follow'
		] = () => {
			app.map.slideShowPresenter.setLeader(false);
			app.map.slideShowPresenter.setFollower(true);
			app.map.slideShowPresenter.setFollowing(true);
			app.map.fire('newfollowmepresentation');
		};

		this.actionsMap['presenterconsole'] = () => {
			if (window.canvasSlideshowEnabled)
				app.map.uiManager.togglePresenterConsole();
		};

		this.actionsMap['presenttoall'] = () => {
			app.map.uiManager.togglePresentToAll();
		};

		this.actionsMap['fullscreen-drawing'] = () => {
			app.util.toggleFullScreen();
		};

		this.actionsMap['fitslidetoview'] = (data?: any) => {
			const part =
				data && typeof data.part === 'number' && data.part >= 1 ?
					data.part
				:	-1;
			if (part >= 1)
				OverviewNavigation.centerPreviewOnViewport(
					part,
					OverviewNavigation.fitFillRatio,
				);
			else
				OverviewNavigation.fitNearestPreview(OverviewNavigation.fitFillRatio);
		};

		this.actionsMap['deletepage'] = function () {
			if (app.map._docLayer.isMasterView?.()) return;

			const count = app.impress.getSelectedSlidesCount();
			const sectionName = app.impress.getSelectedSectionName();
			if (!sectionName && count <= 1) {
				app.map.deletePage();
				return;
			}

			let title: string;
			let msg: string;
			if (app.map.getDocType() === 'presentation') {
				if (sectionName) {
					title = _('Delete section');
					msg = _n(
						'Delete section "%1" and its %n slide?',
						'Delete section "%1" and its %n slides?',
						count,
					).replace('%1', sectionName);
				} else {
					title = _('Delete slides');
					msg = _n('Delete %n slide?', 'Delete %n slides?', count);
				}
			} else {
				/* drawing */
				title = _('Delete pages');
				msg = _n('Delete %n page?', 'Delete %n pages?', count);
			}
			const fromSlideSorter = app.map.keyboard._slideSorterFocused();
			app.map.uiManager.showInfoModal(
				'deleteslide-modal',
				title,
				msg,
				'',
				_('Delete'),
				function () {
					app.map.deletePage();
					if (!fromSlideSorter) return false;

					// The dialog puts its focus back in a layouting task, so this task runs after it.
					const uiManager = app.map.uiManager;
					uiManager.closeModal(uiManager.generateModalId('deleteslide-modal'));
					app.layoutingService.appendLayoutingTask(() => {
						app.map._docLayer._preview.focusCurrentSlide();
					});
					return true;
				},
				true,
				'deleteslide-modal-response',
			);
		};

		this.actionsMap['previouspart'] = function () {
			// In file based view all parts are in one endless scroll; in the
			// part based view (e.g. Viewing mode entered from an edit
			// session) scrolling within the single visible part is a no-op,
			// so switch the part instead.
			if (app.file.fileBasedView)
				app.map._docLayer._preview._scrollViewByDirection('prev');
			else app.map.setPart('prev');
		};

		this.actionsMap['nextpart'] = function () {
			if (app.file.fileBasedView)
				app.map._docLayer._preview._scrollViewByDirection('next');
			else app.map.setPart('next');
		};

		this.actionsMap['selectallslides'] = function () {
			app.map._docLayer._preview._selectAllParts();
		};

		this.actionsMap['lastpart'] = function () {
			if (app && app.file.fileBasedView === true) {
				const partToSelect = app.map._docLayer._parts - 1;
				app.map._docLayer._preview._scrollViewToPartPosition(partToSelect);
			}
		};

		this.actionsMap['firstpart'] = function () {
			if (app && app.file.fileBasedView === true) {
				const partToSelect = 0;
				app.map._docLayer._preview._scrollViewToPartPosition(partToSelect);
			}
		};

		this.actionsMap['hideslide'] = function () {
			app.map.hideSlide();
		};
		this.actionsMap['showslide'] = function () {
			app.map.showSlide();
		};
		this.actionsMap['duplicatepage'] = function () {
			app.map.duplicatePage();
		};
		this.actionsMap['insertpage'] = function () {
			app.map.insertPage();
		};

		this.actionsMap['leftpara'] = function () {
			app.map.sendUnoCommand(
				window.getUNOCommand({
					textCommand: '.uno:LeftPara',
					objectCommand: '.uno:ObjectAlignLeft',
				}),
			);
		};
		this.actionsMap['centerpara'] = function () {
			app.map.sendUnoCommand(
				window.getUNOCommand({
					textCommand: '.uno:CenterPara',
					objectCommand: '.uno:AlignCenter',
				}),
			);
		};
		this.actionsMap['rightpara'] = function () {
			app.map.sendUnoCommand(
				window.getUNOCommand({
					textCommand: '.uno:RightPara',
					objectCommand: '.uno:ObjectAlignRight',
				}),
			);
		};

		this.actionsMap['selectbackground'] = function () {
			app.LOUtil.openFilePicker('selectbackground');
		};

		this.actionsMap['videobackground'] = function () {
			VideoBackgroundDialog.show();
		};

		this.actionsMap['notesmode'] = function () {
			if (app.impress.notesMode)
				app.map.sendUnoCommand('.uno:NormalMultiPaneGUI');
			else app.map.sendUnoCommand('.uno:NotesMode');
		};

		// The three notes views are mutually exclusive. Picking one turns the
		// others off, and "Hidden" turns both off.

		// The status bar button switches the bottom panel on and off, so
		// switching it on leaves the handout page.
		this.actionsMap['notespanel'] = () => {
			if (app.map.notesPanel.isVisible()) this.actionsMap['notespanelhidden']();
			else this.actionsMap['notespanelbottom']();
		};

		// Show the Overview slide, which the engine creates when there is none, or
		// delete it when it is already shown.
		this.actionsMap['overview'] = function () {
			if (app.impress.hasOverviewPage && app.map._docLayer._selectedPart === 0)
				app.map.sendUnoCommand('.uno:DeleteCanvasSlide');
			else app.map.sendUnoCommand('.uno:InsertCanvasSlide');
		};

		this.actionsMap['notespanelbottom'] = function () {
			const openPanel = function () {
				app.map.notesPanel.setOpen(true);
			};

			if (!app.impress.notesMode) {
				openPanel();
				return;
			}

			// The engine takes its time to leave the handout page, and it moves
			// through other pages on the way. A panel opened before the normal
			// view is up is dropped, or fills itself from one of those pages,
			// so wait for the state that says the normal view is there.
			const onStateChange = function (e: any) {
				if (e.commandName !== '.uno:NormalMultiPaneGUI' || e.state !== 'true')
					return;
				app.map.off('commandstatechanged', onStateChange);
				openPanel();
			};
			app.map.on('commandstatechanged', onStateChange);
			app.map.sendUnoCommand('.uno:NormalMultiPaneGUI');
		};

		this.actionsMap['notespanelhandout'] = function () {
			app.map.notesPanel.setOpen(false);
			if (!app.impress.notesMode) app.map.sendUnoCommand('.uno:NotesMode');
		};

		this.actionsMap['notespanelhidden'] = function () {
			app.map.notesPanel.setOpen(false);
			if (app.impress.notesMode)
				app.map.sendUnoCommand('.uno:NormalMultiPaneGUI');
		};

		// Switches the points to tie a connector to on, or off again, for all selections at once.
		this.actionsMap[SelectionSection.tiePointsCommand] = () => {
			GraphicSelection.selectionSection?.switchTheTiePoints();
		};

		// Shows the points of the path of the selected object for editing, or hides them again.
		this.actionsMap[SelectionSection.pathPointsCommand] = () => {
			GraphicSelection.selectionSection?.switchThePathPoints();
		};

		// Insert Points switches adding points to the path on and off, as in the office. The
		// points are shown first if they are hidden.
		this.actionsMap[SelectionSection.addPathPointCommand] = () => {
			const section = GraphicSelection.selectionSection;
			if (section?.isAddingAPathPoint()) {
				SelectionSection.stopAddingAPoint();
				return;
			}
			if (section && !section.pathPointsAreShown())
				section.switchThePathPoints();
			section?.startAddingAPathPoint();
		};

		// Eliminate Points switches on and off whether a drag that leaves a point on the line
		// between its neighbours takes it away, as in the office.
		this.actionsMap['eliminatepathpoints'] = () => {
			PathEditing.eliminatesPoints = !PathEditing.eliminatesPoints;
			app.map.fire('commandstatechanged', {
				commandName: 'eliminatepathpoints',
				state: PathEditing.eliminatesPoints ? 'true' : 'false',
			});
		};

		// Closes the path of the selected object, or opens it again.
		this.actionsMap[GraphicSelection.closedPathCommand] = () => {
			GraphicSelection.selectionSection?.pathGroup()?.switchClosed();
		};

		// Turns every curved edge of the selected path that runs straight into a line.
		this.actionsMap[GraphicSelection.simplifyCurvesCommand] = () => {
			GraphicSelection.selectionSection?.pathGroup()?.simplify(false);
		};

		// Does the same, and also deletes the points that lie on a straight line between their
		// neighbours.
		this.actionsMap[GraphicSelection.simplifyAllCommand] = () => {
			GraphicSelection.selectionSection?.pathGroup()?.simplify(true);
		};

		this.actionsMap['animationdeck'] = () => {
			app.map.sidebarFromNotebookbar.toggleAnimationsSidebar();
		};

		this.actionsMap['transitiondeck'] = () => {
			app.map.sidebarFromNotebookbar.toggleTransitionsSidebar();
		};

		this.actionsMap['cleanupdeck'] = () => {
			app.map.cleanupSidebar.toggle();
		};
	}

	private addZoteroCommands() {
		this.actionsMap['zoteroaddeditcitation'] = function () {
			app.map.zotero.handleItemList();
		};
		this.actionsMap['zoterosetdocprefs'] = function () {
			app.map.zotero.handleStyleList();
		};
		this.actionsMap['zoteroaddeditbibliography'] = function () {
			app.map.zotero.insertBibliography();
		};
		this.actionsMap['zoteroaddnote'] = function () {
			app.map.zotero.handleInsertNote();
		};
		this.actionsMap['zoterorefresh'] = function () {
			app.map.zotero.refreshCitationsAndBib();
		};
		this.actionsMap['zoterounlink'] = function () {
			app.map.zotero.unlinkCitations();
		};
	}

	private addWriterCommands() {
		this.actionsMap['.uno:ShowResolvedAnnotations'] = function () {
			const items = app.map['stateChangeHandler'];
			let val = items.getItemValue('.uno:ShowResolvedAnnotations');
			val = val === 'true' || val === true;
			app.map.showResolvedComments(!val);
		};

		this.actionsMap['showannotations'] = function () {
			const items = app.map['stateChangeHandler'];
			let val = items.getItemValue('showannotations');
			val = val === 'true' || val === true;
			app.map.showComments(!val);
		};

		this.actionsMap['.uno:AcceptAllTrackedChanges'] = function () {
			app.map.sendUnoCommand('.uno:AcceptAllTrackedChanges');
			app.socket.sendMessage('commandvalues command=.uno:ViewAnnotations');
		};

		this.actionsMap['.uno:RejectAllTrackedChanges'] = function () {
			app.map.sendUnoCommand('.uno:RejectAllTrackedChanges');
			const commentSection = app.sectionContainer.getSectionWithName(
				app.CSections.CommentList.name,
			);
			commentSection.rejectAllTrackedCommentChanges();
		};

		this.actionsMap['toggletracking'] = () => {
			const TrackChangesCurrentState =
				app.map['stateChangeHandler'].getItemValue('.uno:TrackChanges');
			if (
				TrackChangesCurrentState === 'true' ||
				TrackChangesCurrentState === true
			)
				app.map.sendUnoCommand('.uno:TrackChanges?TrackChanges:bool=false');
			else app.map.sendUnoCommand('.uno:TrackChangesInAllViews');
		};

		this.actionsMap['acceptTrackedChangeToNext'] = function () {
			app.map.sendUnoCommand('.uno:AcceptTrackedChangeToNext');
		};

		this.actionsMap['rejectTrackedChangeToNext'] = function () {
			app.map.sendUnoCommand('.uno:RejectTrackedChangeToNext');
		};

		this.actionsMap['multipageview'] = function () {
			if (app.activeDocument && app.activeDocument.activeLayout) {
				let commandState = false;
				if (app.activeDocument.activeLayout.type === 'ViewLayoutMultiPage') {
					app.activeDocument.activeLayout = new ViewLayoutWriter();
					// A fresh normal-view layout starts with an empty scrollable
					// size. Seed it from the document size.
					app.activeDocument.activeLayout.viewSize =
						app.activeDocument.fileSize.clone();
					app.map._docLayer._updateScrollLimits();
					app.activeDocument.activeLayout.adjustViewZoomLevel();
				} else {
					app.activeDocument.activeLayout = new ViewLayoutMultiPage();
					commandState = true;
				}

				// The new layout starts with no notion of where the document
				// section sits on the canvas, so mouse clicks land one anchor's
				// worth of pixels away from where the user clicked until the
				// next section reflow catches up. Seed it from the current
				// anchor right away.
				app.activeDocument.activeLayout.documentAnchorPosition =
					app.sectionContainer.getDocumentAnchor();

				app.map.fire('commandstatechanged', {
					commandName: 'multipageview',
					state: commandState ? 'true' : 'false',
				});
				app.activeDocument.activeLayout.sendClientVisibleArea();
				app.sectionContainer.requestReDraw();

				// Remember the choice per user per document so the next open
				// restores it. updateviewmode persists through the WOPI host;
				// the native app builds have no WOPI host and no handler for
				// it, so the bridge rejects it as an unknown command.
				if (!window.ThisIsAnApp)
					app.socket.sendMessage(
						'updateviewmode mode=' + (commandState ? 'multipage' : 'normal'),
					);
			}
		};

		// View Changes menu: radio-style actions (Inline / Side by Side / Changes and
		// Original / Hidden). Each action activates its mode and deactivates the others.

		const updateViewChangesState = function (mode: string) {
			const states: Record<string, boolean> = {
				'viewchanges-inline': mode === 'inline',
				'viewchanges-sidebyside': mode === 'sidebyside',
				'viewchanges-changesandoriginal': mode === 'changesandoriginal',
				'viewchanges-hidden': mode === 'hidden',
				viewchanges: mode !== 'hidden',
			};

			for (const key in states) {
				const val = states[key] ? 'true' : 'false';
				app.map['stateChangeHandler'].setItemValue(key, val);
				app.map.fire('commandstatechanged', {
					commandName: key,
					state: val,
				});
			}
		};

		const switchToWriterLayout = function () {
			if (
				app.activeDocument?.activeLayout?.type === 'ViewLayoutCompareChanges'
			) {
				// Leaving side-by-side: bring the core render mode back to
				// standard. Otherwise the next status message still reports the
				// side-by-side mode and overwrites the mode set below.
				app.socket.sendMessage('uno .uno:RedlineRenderMode');
				app.activeDocument.activeLayout = new ViewLayoutWriter();
				// The normal view renders tiles in the standard mode. Set it
				// before requesting tiles so the switch does not keep asking for
				// the side-by-side redline modes.
				app.activeDocument.activeModes = [0];
				RenderManager.redraw();
				app.map._docLayer._fitWidthZoom(null, null, true);
				app.activeDocument.activeLayout.sendClientVisibleArea();
				app.sectionContainer.requestReDraw();
			}
		};

		// Turns the marks of tracked changes on or off. Hidden turns them off, and every other view
		// of the changes shows them. The command carries the wanted value, so it is right also
		// before the state of the marks has arrived, as when the view opens with the document.
		const showTrackedChanges = function (show: boolean) {
			const state = app.map['stateChangeHandler'].getItemValue(
				'.uno:ShowTrackedChanges',
			);
			if (state === String(show)) return;
			app.map.sendUnoCommand('.uno:ShowTrackedChanges', {
				ShowTrackedChanges: { type: 'boolean', value: show },
			});
		};

		// Writer lists the tracked changes in the Manage Changes deck of the sidebar. A document in
		// read-only mode lists them in the Manage Changes dialog.
		this.actionsMap['managetrackedchanges'] = function () {
			if (app.map.isReadOnlyMode())
				app.map.sendUnoCommand('.uno:AcceptTrackedChanges');
			else app.map.sendUnoCommand('.uno:SidebarDeck.SwManageChangesDeck');
		};

		this.actionsMap['viewchanges-inline'] = function () {
			if (!app.activeDocument?.activeLayout) return;

			switchToWriterLayout();
			showTrackedChanges(true);
			updateViewChangesState('inline');
		};

		const switchToSideBySide = function (pair: CompareChangesPair) {
			Util.ensureValue(app.activeDocument);
			const layout = app.activeDocument.activeLayout;

			showTrackedChanges(true);

			if (layout.type === 'ViewLayoutCompareChanges') {
				// Already side by side: the core render mode is the side-by-side
				// one for every pair, so only the layout changes.
				if ((layout as ViewLayoutCompareChanges).pair === pair) return;
			} else {
				// Entering side-by-side: switch the core render mode to show the
				// changes side by side.
				app.socket.sendMessage('uno .uno:RedlineRenderMode');
			}

			app.activeDocument.activeLayout = new ViewLayoutCompareChanges(pair);

			// The side-by-side view renders tiles in the redline modes of its two
			// sides. Set them before the layout requests tiles so they are not
			// treated as belonging to an inactive mode and discarded.
			app.activeDocument.activeModes = [pair.left, pair.right];
		};

		this.actionsMap['viewchanges-sidebyside'] = function () {
			if (!app.activeDocument?.activeLayout) return;

			switchToSideBySide(CompareOriginalAndCurrent);
			updateViewChangesState('sidebyside');
		};

		this.actionsMap['viewchanges-changesandoriginal'] = function () {
			if (!app.activeDocument?.activeLayout) return;

			switchToSideBySide(CompareChangesAndOriginal);
			updateViewChangesState('changesandoriginal');
		};

		this.actionsMap['viewchanges-hidden'] = function () {
			if (!app.activeDocument?.activeLayout) return;

			switchToWriterLayout();
			showTrackedChanges(false);
			updateViewChangesState('hidden');
		};
	}

	private addMobileCommands() {
		const configuration = window as any;
		// switching: another wizard takes the closed one's place
		const closeWizard = (flag: string, item: string, switching: boolean) => {
			configuration[flag] = false;
			app.map.fire('closemobilewizard', { switching });
			app.map.mobileTopBar.selectItem(item, false);
		};
		const closeCommentWizard = (switching: boolean) => {
			app.sectionContainer
				.getSectionWithName(app.CSections.CommentList.name)
				.removeHighlighters();
			closeWizard('commentWizard', 'comment_wizard', switching);
		};
		this.actionsMap['comment_wizard'] = function () {
			if (configuration.commentWizard) {
				closeCommentWizard(false);
			} else {
				if (configuration.insertionMobileWizard)
					closeWizard('insertionMobileWizard', 'insertion_mobile_wizard', true);
				else if (configuration.mobileWizard)
					closeWizard('mobileWizard', 'mobile_wizard', true);
				configuration.commentWizard = true;
				var menuData = app.map._docLayer.getCommentWizardStructure();
				app.map.fire('mobilewizard', { data: menuData });
				app.map.mobileTopBar.selectItem('comment_wizard', true);
			}
		};
		this.actionsMap['mobile_wizard'] = () => {
			if (configuration.mobileWizard) {
				closeWizard('mobileWizard', 'mobile_wizard', false);
			} else {
				if (configuration.insertionMobileWizard)
					closeWizard('insertionMobileWizard', 'insertion_mobile_wizard', true);
				else if (configuration.commentWizard) closeCommentWizard(true);
				configuration.mobileWizard = true;
				app.map.sendUnoCommand('.uno:SidebarShow');
				app.map.fire('showwizardsidebar');
				app.map.mobileTopBar.selectItem('mobile_wizard', true);
			}
		};
		this.actionsMap['insertion_mobile_wizard'] = () => {
			if (configuration.insertionMobileWizard) {
				closeWizard('insertionMobileWizard', 'insertion_mobile_wizard', false);
			} else {
				if (configuration.mobileWizard)
					closeWizard('mobileWizard', 'mobile_wizard', true);
				else if (configuration.commentWizard) closeCommentWizard(true);
				configuration.insertionMobileWizard = true;
				const menuData = app.map.menubar.generateInsertMenuStructure();
				app.map.fire('mobilewizard', { data: menuData });
				app.map.mobileTopBar.selectItem('insertion_mobile_wizard', true);
			}
		};

		this.actionsMap['fontcolor'] = () => {
			app.map.fire('mobilewizard', {
				data: window.getColorPickerData('Font Color'),
			});
		};
		this.actionsMap['backcolor'] = () => {
			app.map.fire('mobilewizard', {
				data: window.getColorPickerData('Highlight Color'),
			});
		};
		// TODO: leftover from mobile bottom bar
		// if (id === 'fontcolor' && typeof e.color !== 'undefined') {
		// 	onColorPick(id, e.color, e.themeData);
		// }
		// else if (id === 'backcolor' && typeof e.color !== 'undefined') {
		// 	onColorPick(id, e.color, e.themeData);
		// }
		// else if (id === 'backgroundcolor' && typeof e.color !== 'undefined') {
		// 	onColorPick(id, e.color, e.themeData);
		// }
	}

	/// optional docType specifies which commands should we load
	constructor(docType: string = undefined) {
		if (window.mode.isInteractivePreview()) {
			return;
		}
		docType = docType ? docType : app.map._docLayer._docType;

		this.addGeneralCommands();
		this.addExportCommands();
		this.addAICommands();

		if (docType === 'text') {
			this.addWriterCommands();
			this.addZoteroCommands();
		} else if (docType === 'spreadsheet') {
			this.addCalcCommands();
		} else if (['presentation', 'drawing'].includes(docType)) {
			this.addImpressAndDrawCommands();
		}

		if (window.mode.phoneView()) this.addMobileCommands();
	}

	// Save the cell edit and leave the cell cursor on the same cell.
	public acceptFormulaInPlace() {
		app.map.sendUnoCommand('.uno:AcceptFormula');

		app.map.onFormulaBarBlur();
		app.map.formulabarBlur();
		app.map.formulabarSetDirty();
	}

	public dispatch(action: string, data?: any) {
		// an action ends a mode one was put into, as creating a shape by a drag
		Interaction.leaveMode();

		// Don't allow to execute new actions while a dialog that blocks is visible.
		// It prevents launching multiple instances of the same dialog.
		// Exception: validatedialogsa11y needs to run when dialogs are open.
		if (
			action !== 'validatedialogsa11y' &&
			(app.map.dialog.hasOpenedDialog() ||
				(app.map.jsdialog && app.map.jsdialog.hasBlockingDialogOpened()))
		) {
			app.map.dialog.blinkOpenDialog();
			console.debug('Cannot dispatch: ' + action + ' when dialog is opened.');
			return;
		}

		if (action.indexOf('saveas-') === 0) {
			const format = action.substring('saveas-'.length);
			app.map.openSaveAs(format);
			return;
		} else if (action.indexOf('downloadas-') === 0) {
			const format = action.substring('downloadas-'.length);
			let fileName = app.map['wopi'].BaseFileName;
			fileName = fileName.substr(0, fileName.lastIndexOf('.'));
			fileName = fileName === '' ? 'document' : fileName;
			app.map.downloadAs(fileName + '.' + format, format);
			return;
		}

		if (action.indexOf('exportas-') === 0) {
			const format = action.substring('exportas-'.length);
			app.map.openSaveAs(format);
			return;
		}

		if (action.startsWith('extension-toggle-')) {
			const id = action.substring('extension-toggle-'.length);
			const ext = app.map._extensions && app.map._extensions[id];
			if (ext) ext.toggle();
			return;
		}

		if (action.startsWith('ext:')) {
			// Split on the first remaining colon only, so a commandId that itself
			// contains a colon doesn't get truncated the way action.split(':') would:
			const rest = action.slice('ext:'.length);
			const sep = rest.indexOf(':');
			const extId = sep < 0 ? rest : rest.slice(0, sep);
			const commandId = sep < 0 ? '' : rest.slice(sep + 1);
			const ext = app.map._extensions && app.map._extensions[extId];
			if (!ext) {
				console.warn(
					'extension ' +
						extId +
						': not found; cannot dispatch command ' +
						commandId,
				);
				return;
			}
			ext.invokeCommand(commandId);
			return;
		}

		if (action === 'paste-merged') {
			app.map._clip._pasteMergedRequested = true;
			app.map._clip.filterExecCopyPaste('.uno:Paste');
			return;
		}

		if (
			action === '.uno:Copy' ||
			action === '.uno:Cut' ||
			action === '.uno:Paste' ||
			action === '.uno:PasteSpecial' ||
			action === 'copy-markdown'
		) {
			app.map._clip.filterExecCopyPaste(action);
			return;
		}

		if (action === 'copy') {
			// Split-button main-click case.
			app.map._clip.filterExecCopyPaste('.uno:Copy');
			return;
		}

		if (action === '.uno:DeletePage') {
			this.actionsMap['deletepage']();
			return;
		}

		if (this.actionsMap[action] !== undefined) {
			this.actionsMap[action](data);
			return;
		}

		if (window.ThisIsTheWindowsApp && action.startsWith('new-')) {
			window.postMobileMessage(action);
			return;
		}

		// Generic fallback for bare .uno:* commands with no JS-side handler.
		// Forwards to core via sendUnoCommand — typically a fire-and-forget
		// toggle (the slot reads current state and flips). Optional args go
		// through `data` if the caller supplied any.
		if (action.startsWith('.uno:')) {
			app.map.sendUnoCommand(action, data);
			return;
		}

		if (window.mode.isInteractivePreview()) {
			// No need to alert anyone here.
			return;
		}
		console.error('unknown dispatch: "' + action + '"');
	}
}

app.definitions['dispatcher'] = Dispatcher;
