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
/*
 * JSDialog.NavigatorPanel
 */

/* global app */
class NavigatorPanel extends SidebarBase {
	navigationPanel: HTMLElement;
	floatingNavIcon: HTMLElement;
	presentationControlsWrapper: HTMLElement;
	navigatorDockWrapper: HTMLElement;
	// How the files of the chapters of a master document are, see LinkedChapters.
	linkedChapters: LinkedChapters | null = null;
	quickFindWrapper: HTMLElement;
	closeNavButton: HTMLElement;
	expandButton: HTMLElement;

	highlightTerm: string;
	focusQuickFind: boolean;
	dirtyWidth: boolean = true;
	currentWidth: number = 0;
	// Set when the document editor regains focus after a search, so the next
	// Enter on the search field re-runs the search instead of stepping through
	// possibly stale results.
	searchResultsStale: boolean = false;
	// The tab that the panel selects when the navigator opens next, or null for the usual tab.
	tabOnNavigatorOpen: string | null = null;
	// Whether the navigator takes the focus when the engine opens it.
	focusOnNavigatorOpen = true;

	constructor(map: any) {
		super(map, SidebarType.Navigator);
	}

	onAdd(map: ReturnType<typeof window.L.map>) {
		super.onAdd(map);
		this.dirtyWidth = true;
		this.map.on('navigator', this.onNavigator, this);
		this.map.on('doclayerinit', this.onDocLayerInit, this);
		this.map.on('focussearch', this.focusSearch, this);
		this.map.on('editorgotfocus', this.markSearchResultsStale, this);
		this.navigationPanel = document.getElementById(`navigation-sidebar`);
		this.navigationPanel.setAttribute('aria-label', _('Navigator'));
		this.navigationPanel.setAttribute('tabindex', '-1');

		this.floatingNavIcon = document.getElementById(`navigator-floating-icon`);
		this.presentationControlsWrapper = this.navigationPanel.querySelector(
			'#presentation-controls-wrapper',
		);
		this.navigatorDockWrapper = this.navigationPanel.querySelector(
			'#navigator-dock-wrapper',
		);
		this.quickFindWrapper = this.navigationPanel.querySelector(
			'#quickfind-dock-wrapper',
		);
		this.map.on('zoomend', this.updateFloatingButtonVisibility, this);
	}

	onRemove() {
		super.onRemove();
		this.map.off('navigator');
		this.map.off('zoomend');
		this.map.off('doclayerinit');
		this.map.off('editorgotfocus', this.markSearchResultsStale, this);
		this.dirtyWidth = true;
	}

	markSearchResultsStale() {
		this.searchResultsStale = true;
	}

	onDocLayerInit() {
		const allowedDocTypes = ['presentation', 'drawing'];
		// for presentation show slide sorter navigation panel unless the user turned it off
		if (
			allowedDocTypes.includes(app.map.getDocType()) &&
			!window.mode.phoneView() &&
			this.map.uiManager.isNavigatorPreferred()
		) {
			this.showOnSavedTab();
		}
	}

	initializeNavigator(docType: string) {
		app.layoutingService.appendLayoutingTask(() => {
			this.initializeImpl(docType);
		});
	}

	initializeImpl(docType: string) {
		// Create navigation container
		const navContainer = window.L.DomUtil.create(
			'div',
			'navigation-options-container',
		);
		navContainer.id = 'navigation-options-wrapper';

		// For calc we do not need to add floating icon
		if (docType !== 'spreadsheet') {
			// Create floating navigation button
			this.createFloatingNavigatorBtn();

			// Insert floatingNavIcon right after navigatorPanel
			this.navigationPanel.insertAdjacentElement(
				'afterend',
				this.floatingNavIcon,
			);
		}

		// Create header section
		var navHeader = window.L.DomUtil.create(
			'div',
			'navigation-header',
			navContainer,
		);

		var navTitle = window.L.DomUtil.create('h2', 'navigation-title', navHeader);
		navTitle.textContent = _('Navigation');

		// The slide list of a presentation or drawing can be maximized into a
		// grid that covers the document area; other document types have no
		// grid view, so the toggle is offered only there.
		if (this.map.isPresentationOrDrawing()) {
			this.createExpandButton(navHeader);
		}

		// Create wrapper for search
		const navSearchWrapper = window.L.DomUtil.create(
			'div',
			'navigation-search-wrapper',
		);

		// Create a wrapper div
		const closeNavWrapper = window.L.DomUtil.create(
			'div',
			'close-navigation-wrapper',
			navHeader,
		);

		// Create the close button inside the div
		this.closeNavButton = window.L.DomUtil.create(
			'button',
			'close-navigation-button',
			closeNavWrapper,
		);
		const closeNavigationText = _('Close Navigation');
		this.closeNavButton.setAttribute('aria-label', closeNavigationText);
		this.closeNavButton.setAttribute('data-cooltip', closeNavigationText);
		window.L.control.attachTooltipEventListener(this.closeNavButton, this.map);
		this.closeNavButton.setAttribute('tabindex', '0');

		const clickFunction = function () {
			this.closePanel();
			app.map.focus();
		}.bind(this);

		this.closeNavButton.addEventListener('click', clickFunction);

		this.navigationPanel.addEventListener(
			'keydown',
			function (e: KeyboardEvent) {
				if (e.code === 'Escape') {
					const contextMenu = app.map.uiManager.isAnyContextMenuOpened();
					if (contextMenu) {
						// Do not close navigator if any context menu is open
						return;
					}
					clickFunction();
					e.preventDefault();
					e.stopPropagation();
				}
			},
		);

		const contentDivs = [];

		// build tabs if we are in an environment that supports them
		// e.g. in writer we have navigator and quickfind tabs
		// in impress/draw we have navigator and slide sorter tabs
		if (this.map.isPresentationOrDrawing() || this.map.isText()) {
			var navigationTabs = [];

			var navOptions = window.L.DomUtil.create(
				'div',
				'navigation-tabs',
				navContainer,
			);
			navOptions.id = 'navigation-options';
			navOptions.setAttribute('role', 'tablist');

			if (this.map.isPresentationOrDrawing()) {
				// Create Slide Sorter tab
				var slideSorterTab = window.L.DomUtil.create(
					'button',
					'tab',
					navOptions,
				);
				slideSorterTab.id = 'tab-slide-sorter';
				slideSorterTab.textContent = _('Slides');

				if (this.presentationControlsWrapper) {
					slideSorterTab.setAttribute(
						'aria-controls',
						'presentation-controls-wrapper',
					);

					this.presentationControlsWrapper.setAttribute('role', 'tabpanel');
					this.presentationControlsWrapper.setAttribute(
						'aria-labelledby',
						'tab-slide-sorter',
					);
					contentDivs.push(this.presentationControlsWrapper);
				}
				navigationTabs.push(slideSorterTab);
			}

			// Create Navigator tab
			var navigatorTab = window.L.DomUtil.create('button', 'tab', navOptions);
			navigatorTab.id = 'tab-navigator';
			navigatorTab.textContent = _('Outline');
			if (this.navigatorDockWrapper) {
				navigatorTab.setAttribute('aria-controls', 'navigator-dock-wrapper');

				this.navigatorDockWrapper.setAttribute('role', 'tabpanel');
				this.navigatorDockWrapper.setAttribute(
					'aria-labelledby',
					'tab-navigator',
				);
				contentDivs.push(this.navigatorDockWrapper);
			}
			navigationTabs.push(navigatorTab);

			// A master document lists its chapters, which are files of their own,
			// next to the headings. Both trees are in the same navigator, the tab
			// chooses which one shows.
			if (this.map.isText() && app.LOUtil.isMasterDocument()) {
				const masterTab = window.L.DomUtil.create('button', 'tab', navOptions);
				masterTab.id = 'tab-master';
				masterTab.textContent = _('Master View');
				if (this.navigatorDockWrapper) {
					masterTab.setAttribute('aria-controls', 'navigator-dock-wrapper');
					// The rows of the chapters show how their files are on the storage.
					if (!this.linkedChapters)
						this.linkedChapters = new LinkedChapters(
							this.map,
							this.navigatorDockWrapper,
						);
				}
				navigationTabs.push(masterTab);
			}

			if (this.map.isText()) {
				// Create Quick Find tab
				var quickFindTab = window.L.DomUtil.create('button', 'tab', navOptions);
				quickFindTab.id = 'tab-quick-find';
				quickFindTab.textContent = _('Results');

				if (this.quickFindWrapper) {
					quickFindTab.setAttribute('aria-controls', 'quickfind-dock-wrapper');

					this.quickFindWrapper.setAttribute('role', 'tabpanel');
					this.quickFindWrapper.setAttribute(
						'aria-labelledby',
						'tab-quick-find',
					);
					contentDivs.push(this.quickFindWrapper);
				}
				navigationTabs.push(quickFindTab);
			}

			if (navigationTabs.length > 0) {
				// Set up ARIA attributes for tabs
				navigationTabs.forEach((tab, index) => {
					tab.setAttribute('role', 'tab');
					// Only first tab initially selected
					if (index === 0) {
						tab.setAttribute('aria-selected', 'true');
						tab.classList.add('selected');
					} else {
						tab.setAttribute('aria-selected', 'false');
						tab.setAttribute('tabindex', '-1');
					}
				});

				// Tab Click Event Listener
				navigationTabs.forEach((tab) => {
					tab.addEventListener(
						'click',
						function () {
							this.switchNavigationTab(tab.id);
						}.bind(this),
					);
				});

				// Initialize keyboard navigation
				JSDialog.KeyboardTabNavigation(navigationTabs, contentDivs);
			}
		}

		if (this.navigationPanel) {
			// Insert navigation container as the first child & navHeader as next-child of navigator-panel
			this.navigationPanel.prepend(navContainer);
			if (this.map.isText()) {
				this.navigationPanel.prepend(navSearchWrapper);
				this.createSearchBar(navSearchWrapper);
			}
			this.navigationPanel.prepend(navHeader);
		}

		this.dirtyWidth = true;
	}

	// The grid toggle in the navigation header. Pressing it maximizes the
	// open slide panels into grids over the document area, and pressing it
	// again returns to the side-by-side layout.
	createExpandButton(navHeader: HTMLElement) {
		const button = window.L.DomUtil.create(
			'button',
			'navigation-expand-button',
			navHeader,
		);
		this.expandButton = button;
		const expanded =
			this.map.paneExpander && this.map.paneExpander.getMode() === 'expanded';
		button.setAttribute('tabindex', '0');
		window.L.control.attachTooltipEventListener(button, this.map);

		const img = window.L.DomUtil.create('img', '', button);
		img.alt = '';
		app.LOUtil.preventDrag(img);
		PaneExpander.setToggleState(button, expanded);

		button.addEventListener('click', () => {
			if (this.map.paneExpander) this.map.paneExpander.toggle();
		});
	}

	createFloatingNavigatorBtn() {
		// Get or create the main wrapper div
		this.floatingNavIcon.className =
			'notebookbar unoNavigator unospan-view-navigator unotoolbutton visible';
		this.floatingNavIcon.setAttribute('tabindex', '-1');
		const navigatorText = _('Navigator');
		this.floatingNavIcon.setAttribute('data-cooltip', navigatorText);
		window.L.control.attachTooltipEventListener(this.floatingNavIcon, this.map);

		// Create the button wrapper (square container)
		const buttonWrapper = document.createElement('div');
		buttonWrapper.className = 'navigator-btn-wrapper'; // Class for styling

		// Create the button
		const button = document.createElement('button');
		button.className = 'ui-content unobutton';
		button.id = 'floating-navigator';
		button.accessKey = 'ZN';
		button.setAttribute('aria-label', navigatorText);

		// Create the image inside the button
		const img = document.createElement('img');
		img.alt = ''; // empty alt for accessibility
		app.LOUtil.preventDrag(img);
		app.LOUtil.setImage(img, 'lc_navigator.svg', this.map);

		// Append elements
		button.appendChild(img);
		buttonWrapper.appendChild(button);
		this.floatingNavIcon.appendChild(buttonWrapper);

		// Click event
		this.floatingNavIcon.addEventListener(
			'click',
			function () {
				if (app.map.isPresentationOrDrawing()) {
					this.showSlideSorter(true);
				} else {
					this.showNavigationPanel(true);
					app.map.sendUnoCommand('.uno:Navigator?Navigator:bool=true');
					this.focusSearch();
				}
			}.bind(this),
		);
	}

	onNavigator(data: { data: JSDialogJSON }) {
		const navigatorData = data.data;
		let windowId = 0;
		try {
			windowId = parseInt(navigatorData.id);
		} catch (e) {
			app.console.warn('Navigator: cannot convert id to number');
		}

		this.builder.setWindowId(windowId);
		const focusWasInNavigator = this.navigationPanel.contains(
			document.activeElement,
		);
		this.container.replaceChildren();

		if (navigatorData.action === 'close') {
			this.tabOnNavigatorOpen = null;
			this.focusOnNavigatorOpen = true;
			this.closeSidebar();
			// The keyboard focus in the navigator goes back to the document, so typing and the
			// shortcuts work again once the navigator is gone.
			if (focusWasInNavigator) app.map.focus();
		} else if (navigatorData.children) {
			// Whether the navigator was already open before this message, so
			// focus is only moved into it on the closed-to-open transition and
			// not pulled off the document each time it merely rebuilds.
			const wasShown = app.showNavigator;

			if (navigatorData.children.length) {
				this.onResize();
			}

			this.markNavigatorTreeView(navigatorData);

			this.builder.build(this.container, [navigatorData], false);
			if (this.linkedChapters) this.linkedChapters.refresh();

			// There is case where user can directly click navigator from notebookbar view option
			// in that case we first show the navigation panel and then switch to tab view
			this.showNavigationPanel(false);
			this.navigatorDockWrapper.style.display = '';
			app.showNavigator = true;
			if (this.tabOnNavigatorOpen) {
				this.switchNavigationTab(this.tabOnNavigatorOpen);
				this.tabOnNavigatorOpen = null;
			} else if (
				app.map.isPresentationOrDrawing() &&
				!this.isNavigationPanelVisible()
			) {
				this.switchNavigationTab('tab-slide-sorter');
			} else {
				this.switchNavigationTab('tab-navigator');
			}
			if (this.focusQuickFind) {
				this.switchNavigationTab('tab-quick-find');
				this.focusSearch();
				this.focusQuickFind = false;
			} else if (!wasShown && this.focusOnNavigatorOpen) {
				this.focusNavigatorOnShow();
			}
			this.focusOnNavigatorOpen = true;
		} else {
			this.closeSidebar();
		}

		this.dirtyWidth = true;
	}

	onJSUpdate(e: { data: UpdateData }) {
		// Only restore focus to a tree row if focus was actually inside the
		// content tree. Checking the whole panel would also match the search
		// box, stealing focus from it after the first typed character.
		const treeHadFocus =
			this.container && this.container.contains(document.activeElement);
		if (this.highlightTerm && this.highlightTerm.trim().length > 0) {
			(e.data.control as TreeWidgetJSON).highlightTerm = this.highlightTerm;
		}
		const retval = super.onJSUpdate(e);
		// An update of the tree of the master document replaces its rows, which had the status.
		if (
			this.linkedChapters &&
			e.data.control &&
			e.data.control.id === 'globaltree'
		)
			this.linkedChapters.refresh();
		if (treeHadFocus) {
			this.focusNavigationItem();
		}
		return retval;
	}

	closeSidebar() {
		this.closeNavigation();
		app.showNavigator = false;
		super.closeSidebar();
	}

	// Function to handle tab click
	switchNavigationTab(tabId: string) {
		// The maximized grid is a view of the slide list, so it lives on the
		// slides tab: leaving that tab returns the panel to the side-by-side
		// layout, and the grid toggle shows only while that tab is selected.
		if (tabId !== 'tab-slide-sorter') {
			if (this.map.paneExpander) this.map.paneExpander.reset();
			// The panel of a linked presentation is a view of the slide list as
			// well, and it closes with the tab. The focus stays where it is, as
			// the slide list is about to hide.
			app.map._docLayer?._preview?.closeLinkPanel(true);
		}
		if (this.expandButton)
			this.expandButton.classList.toggle(
				'hidden',
				tabId !== 'tab-slide-sorter',
			);

		// Remove 'selected' class from all tabs
		this.navigationPanel
			.querySelectorAll('.navigation-tabs .tab')
			.forEach((t) => {
				t.classList.remove('selected');
				t.setAttribute('aria-selected', 'false');
				t.setAttribute('tabindex', '-1');
			});

		// Add 'selected' class to the clicked tab
		// In Calc we don't have tabs so far
		const tab = this.navigationPanel.querySelector('#' + tabId);
		if (tab) {
			tab.classList.add('selected');
			tab.setAttribute('aria-selected', 'true');
			tab.removeAttribute('tabindex');
		}

		// A presentation or drawing opens the panel on this tab on the next load.
		if (
			this.map.isPresentationOrDrawing() &&
			['tab-slide-sorter', 'tab-navigator', 'tab-master'].includes(tabId) &&
			tabId !== this.savedTab()
		)
			this.map.uiManager.setDocTypePref('NavigationTab', tabId);

		// Toggle visibility based on tabId
		if (tabId === 'tab-slide-sorter') {
			// todo: must be a better way to handle this
			this.presentationControlsWrapper.style.display = 'flex';
			this.navigatorDockWrapper.style.display = 'none';
			this.quickFindWrapper.style.display = 'none';
		} else if (tabId === 'tab-navigator' || tabId === 'tab-master') {
			if (!app.showNavigator)
				app.map.sendUnoCommand('.uno:Navigator?Navigator:bool=true');
			this.presentationControlsWrapper.style.display = 'none';
			this.navigatorDockWrapper.style.display = 'block';
			this.navigatorDockWrapper.classList.toggle(
				'master-view',
				tabId === 'tab-master',
			);
			if (tabId === 'tab-master' && this.linkedChapters)
				this.linkedChapters.onShown();
			this.quickFindWrapper.style.display = 'none';
		} else if (tabId === 'tab-quick-find') {
			if (!app.showQuickFind)
				app.map.sendUnoCommand('.uno:QuickFind?QuickFind:bool=true'); // todo add showQuickFind to other areas of app
			this.presentationControlsWrapper.style.display = 'none';
			this.navigatorDockWrapper.style.display = 'none';
			this.quickFindWrapper.style.display = 'block';
		}
	}

	updateFloatingButtonVisibility() {
		// While the panes are maximized they cover the document, so the button shows at
		// any zoom.
		const documentCovered =
			this.map.paneExpander && this.map.paneExpander.getMode() === 'expanded';
		// Handle special case for impress as the view there is landscape so better to hide Floating Nav ICON on lower zoom compare to other app
		if (
			!documentCovered &&
			(this.map.getZoom() > 14 ||
				(this.map.getZoom() >= 13 && this.map.getDocType() === 'presentation'))
		) {
			this.floatingNavIcon.classList.remove('visible');
		} else if (!this.navigationPanel.classList.contains('visible')) {
			this.floatingNavIcon.classList.add('visible');
		}
	}

	getCurrentWidth() {
		if (this.dirtyWidth) {
			// Consider navigations sidebar width to place marker at correct position
			const presentationControlsWrapper: HTMLDivElement =
				document.querySelector('#navigation-sidebar');
			let presentationControlsWrapperWidth: number = 0;

			if (presentationControlsWrapper)
				presentationControlsWrapperWidth =
					presentationControlsWrapper.getBoundingClientRect().width;

			this.currentWidth = presentationControlsWrapperWidth;
			this.dirtyWidth = false;
		}

		return this.currentWidth;
	}

	requestShow() {
		app.socket.sendMessage('uno .uno:Navigator?Navigator:bool=true');
	}

	showNavigationPanel(setFocus: boolean) {
		app.layoutingService.appendLayoutingTask(() => {
			this.navigationPanel.classList.add('visible');
			this.floatingNavIcon.classList.remove('visible');
			// this will update the indentation marks for elements like ruler
			app.map.fire('fixruleroffset');

			if (setFocus) this.navigationPanel.focus();
		});
	}

	focusNavigationItem() {
		// When the navigator contains a slide sorter focus the current
		// slide, rather than a tree row that does not exist for
		// presentations.
		if (
			app.map.isPresentationOrDrawing() &&
			this.presentationControlsWrapper &&
			// the wrapper's inline display is 'none' while its tab is hidden;
			// shown it is 'block' as the strip or 'flex' as the maximized grid
			this.presentationControlsWrapper.style.display !== 'none'
		) {
			app.map._docLayer._preview?.focusCurrentSlide();
			return;
		}
		const focusRow = this.navigationPanel.querySelector<HTMLElement>(
			'.ui-treeview-tree [tabindex="0"]',
		);
		focusRow?.focus();
	}

	// Move keyboard focus into the navigator tree when the user opens it, the
	// same way the sidebar focuses its first control on open. Deferred past the
	// open animation so it does not shift the page, and skipped while a dialog
	// is open so it does not steal focus from it.
	focusNavigatorOnShow() {
		app.timerRegistry.setTimeout(
			'navigatorstealfocus',
			() => {
				app.layoutingService.appendLayoutingTask(() => {
					if (
						this.map.dialog.hasOpenedDialog() ||
						(this.map.jsdialog && this.map.jsdialog.hasDialogOpened())
					)
						return;
					// Focus may already have moved into the navigator before this
					// deferred task runs (for example the user clicked the search
					// box). Leave it where it is rather than yanking it to the tree.
					if (this.navigationPanel.contains(document.activeElement)) return;
					this.focusNavigationItem();
				});
			},
			250,
		);
	}

	isNavigationPanelVisible(): boolean {
		return this.navigationPanel.classList.contains('visible');
	}

	// The navigator shortcut hides the panel as its close button does, and shows it again on the
	// tab that it showed then, as that tab stays selected meanwhile. The panel takes the focus when
	// it shows, and the document gets it back when the panel hides with the focus in it.
	toggleFromShortcut() {
		if (this.isNavigationPanelVisible()) {
			const focusInPanel = this.navigationPanel.contains(
				document.activeElement,
			);
			this.closePanel();
			if (focusInPanel) app.map.focus();
			return;
		}

		const selected = this.navigationPanel.querySelector(
			'.navigation-tabs .tab.selected',
		);
		const tab = selected ? selected.id : 'tab-navigator';
		if (tab === 'tab-slide-sorter') {
			this.showSlideSorter(false);
		} else if (
			(tab === 'tab-navigator' || tab === 'tab-master') &&
			!app.showNavigator
		) {
			// The navigator takes the focus when the engine has opened it.
			this.tabOnNavigatorOpen = tab;
			app.map.sendUnoCommand('.uno:Navigator?Navigator:bool=true');
			return;
		} else {
			this.showNavigationPanel(false);
			this.switchNavigationTab(tab);
		}
		this.focusNavigatorOnShow();
	}

	// Opens the panel on the slide list of a presentation or drawing. The panel
	// then stays open on the next load of this document type.
	showSlideSorter(setFocus: boolean) {
		this.showNavigationPanel(setFocus);
		this.switchNavigationTab('tab-slide-sorter');
		this.map.uiManager.setDocTypePref('ShowNavigator', true);
		if (setFocus)
			app.layoutingService.appendLayoutingTask(() => {
				this.focusNavigationItem();
			});
	}

	// The tab that the panel of a presentation or drawing shows when it opens on a load. The
	// preference is read without a default, so that a value kept only in this browser counts too.
	savedTab(): string {
		return (
			this.map.uiManager.getDocTypePref('NavigationTab') || 'tab-slide-sorter'
		);
	}

	// Opens the panel of a presentation or drawing on the tab that it showed last in this document
	// type, and leaves the focus where it is.
	showOnSavedTab() {
		const tab = this.savedTab();
		this.showNavigationPanel(false);
		if (
			(tab === 'tab-navigator' || tab === 'tab-master') &&
			!app.showNavigator
		) {
			this.tabOnNavigatorOpen = tab;
			this.focusOnNavigatorOpen = false;
			app.map.sendUnoCommand('.uno:Navigator?Navigator:bool=true');
		} else {
			this.switchNavigationTab(tab);
		}
	}

	// Closes the panel with the navigator in it. The panel then stays closed on
	// the next load of this document type.
	closePanel() {
		this.closeNavigation();
		if (app.showNavigator)
			app.map.sendUnoCommand('.uno:Navigator?Navigator:bool=false');
		this.map.uiManager.setDocTypePref('ShowNavigator', false);
	}

	closeNavigation() {
		if (this.map.paneExpander)
			this.map.paneExpander.onPanelClosing('navigation-sidebar');
		app.layoutingService.appendLayoutingTask(() => {
			this.navigationPanel.classList.remove('visible');
			this.floatingNavIcon.classList.add('visible');
			this.updateFloatingButtonVisibility(); // on close panel we should check if we can display nav icon or not based on zoom level
		});
	}

	preFocusQuickFind() {
		this.focusQuickFind = true;
	}

	focusSearch() {
		const searchInput = document.getElementById(
			'navigator-search-input',
		) as HTMLInputElement;
		if (!searchInput) return;

		app.layoutingService.appendLayoutingTask(() => {
			searchInput.select();
			searchInput.focus();
		});
	}

	createSearchBar(wrapper: HTMLElement) {
		const findReplaceText = _('Find and Replace');

		const data = {
			id: '',
			type: 'container',
			children: [
				{
					id: 'navigator-search',
					type: 'edit',
					placeholder: _('Search...'),
					text: '',
				} as EditWidgetJSON,
				{
					id: '',
					type: 'toolbox',
					text: '',
					children: [
						{
							id: 'navigator-search-button',
							type: 'menubutton',
							text: '',
							icon: 'lc_recsearch.svg',
							noLabel: true,
							aria: { label: _('Search') },
							applyCallback: () => {
								this.useSearchCallback(
									'pushbutton',
									'activate',
									{ id: 'navigator-search-button' },
									this.builder,
								);
							},
							menu: [
								{
									type: 'action',
									id: 'navigator-find-replace',
									text: findReplaceText,
								} as MenuDefinition,
							],
						} as MenuButtonWidgetJSON,
					],
				},
			],
		} as WidgetJSON;

		this.builder.build(wrapper, [data], false);
	}

	useDefaultCallback(
		objectType: string,
		eventType: string,
		object: any,
		data: any,
		builder: JSBuilder,
	) {
		super.callback(objectType, eventType, object, data, builder);
	}

	getSearchTerm(): string | null {
		const searchInput = document.getElementById(
			'navigator-search-input',
		) as HTMLInputElement;

		if (searchInput) return searchInput.value;
		else return null;
	}

	useSearchCallback(
		objectType: string,
		eventType: string,
		object: any,
		builder: JSBuilder,
	) {
		// Switch to "Results tab" first.
		if (eventType === 'activate') {
			const resultsTab = this.navigationPanel.querySelector(
				'#tab-quick-find:not(.selected)',
			) as HTMLElement;
			if (resultsTab) resultsTab.click();
		}

		const nextButton = this.navigationPanel.querySelector(
			'#findnext button',
		) as HTMLElement;
		const nextButtonVisible =
			nextButton && (nextButton as any).checkVisibility();
		const searchTerm = this.getSearchTerm();

		// Search input doesn't exist, nothing to do below.
		if (searchTerm === null) return;

		// Field cleared: forget the stored term and remove the Outline
		// highlighting. Without this the yellow highlight stays and is
		// re-applied on the next navigator update via onJSUpdate (which
		// reuses highlightTerm).
		if (searchTerm.trim() === '') {
			this.highlightTerm = '';
			const treeContainer = document.getElementById('contenttree') as any;
			if (treeContainer) treeContainer.highlightEntries('');
			return;
		}

		// The core drops its results on every change, so pass on only a real one: keys that
		// leave the text alone, like the arrows, still send a change, and moving in the field
		// should keep the results. After a real change, say the results are gone now, rather
		// than waiting for the core's update to hide the next button, so the next search starts
		// anew even if that update has not arrived yet.
		if (eventType === 'change') {
			if (searchTerm === this.highlightTerm) return;
			this.highlightTerm = searchTerm;
			this.searchResultsStale = true;
			super.callback(
				objectType,
				eventType,
				{ id: 'Find' },
				searchTerm,
				builder,
			);
			return;
		}

		const termChanged = searchTerm !== this.highlightTerm;
		this.highlightTerm = searchTerm;
		const newSearch =
			termChanged || !nextButtonVisible || this.searchResultsStale;
		this.searchResultsStale = false;

		if (newSearch) {
			if (object.id === 'navigator-search-button')
				super.callback('edit', 'activate', { id: 'Find' }, searchTerm, builder);
			else
				super.callback(
					objectType,
					eventType,
					{ id: 'Find' },
					searchTerm,
					builder,
				);
		} else if (nextButton) nextButton.click();

		// Update outline highlighting
		// Note: only update on 'activate' or button pressed events to be consistent with results tab
		if (eventType === 'activate') {
			var treeContainer = document.getElementById('contenttree') as any;
			if (treeContainer) treeContainer.highlightEntries(searchTerm);
		}
	}

	useFindReplaceCallback(_builder: JSBuilder) {
		const searchTerm = this.getSearchTerm();
		if (searchTerm && searchTerm.trim() !== '') {
			// The FindReplaceDialog modification callback reads this and injects
			// the term into the search field after the dialog DOM is built.
			window.JSDialog.pendingFindReplaceSearchTerm = searchTerm;
		}
		app.map.sendUnoCommand('.uno:SearchDialog');
	}

	override callback(
		objectType: string,
		eventType: string,
		object: any,
		data: any,
		builder: JSBuilder,
	): void {
		if (
			objectType === 'menubutton' &&
			eventType === 'select' &&
			data === 'navigator-find-replace'
		) {
			this.useFindReplaceCallback(builder);
		} else if (
			!['navigator-search-button', 'navigator-search'].includes(object.id)
		) {
			this.useDefaultCallback(objectType, eventType, object, data, builder);
		} else {
			this.useSearchCallback(objectType, eventType, object, builder);
		}
	}
}

JSDialog.NavigatorPanel = function (map: any) {
	return new NavigatorPanel(map);
};
