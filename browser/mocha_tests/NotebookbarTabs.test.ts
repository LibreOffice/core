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

describe('Notebookbar tabs', function () {
	let saved: any;
	let map: any;

	beforeEach(function () {
		saved = {
			isSlideImportSupported: app.impress.isSlideImportSupported,
			params: window.L.Params,
			showAINotebookbar: window.showAINotebookbar,
			tableStyles: app.tableStyles,
			makeHttpUrl: (window as any).makeHttpUrl,
			isAIAssistantAvailable: app.LOUtil.isAIAssistantAvailable,
		};
		window.L.Params = {};
		(window as any).makeHttpUrl = (path: string) => 'http://localhost' + path;
		app.impress.isSlideImportSupported = () => false;
		map = {
			wopi: { _supportsRename: () => true },
			isAIConfigured: false,
			isReadOnlyMode: () => false,
			on: () => undefined,
			stateChangeHandler: { getItemValue: (): string => undefined },
			getDocType: () => 'text',
			// a document without forms, so no design mode switch
			offersFormControlDesignMode: () => false,
			// The debug tools, switched off. The layouting service of the page can
			// still run its frame hooks while a test runs.
			_debug: {
				debugOn: false,
				enterRAF: () => undefined,
				exitRAF: () => undefined,
			},
			zotero: null,
			slideLinks: { hasLinks: () => false },
			uiManager: {
				getCurrentMode: () => 'notebookbar',
				isCommandVisible: () => true,
				isButtonVisible: () => true,
				isButtonEnabled: () => true,
				isTabVisible: () => true,
				shouldSelectAIAssistantTab:
					UIManager.prototype.shouldSelectAIAssistantTab,
				// The choices of the Present From and View dropdowns of the Slide Show tab.
				getPresentFrom: () => PresentFrom.Beginning,
				getPresentView: () => PresentView.FullScreen,
			},
		};
		map.uiManager.map = map;
		app.map = map;
		app.tableStyles = new TableStylesService();
	});

	afterEach(function () {
		app.impress.isSlideImportSupported = saved.isSlideImportSupported;
		window.L.Params = saved.params;
		window.showAINotebookbar = saved.showAINotebookbar;
		app.tableStyles = saved.tableStyles;
		(window as any).makeHttpUrl = saved.makeHttpUrl;
		app.LOUtil.isAIAssistantAvailable = saved.isAIAssistantAvailable;
	});

	// The notebookbar of the given kind, for a document of the given type and file name.
	function notebookbar(kind: string, docType: string, fileName: string): any {
		map.getDocType = () => docType;
		map.wopi.BaseFileName = fileName;
		const nb = new (window.L.Control as any)[kind]();
		nb.map = map;
		nb._map = map;
		return nb;
	}

	function writer(): any {
		return notebookbar('NotebookbarWriter', 'text', 'help_dialog.odt');
	}

	function impress(): any {
		return notebookbar('NotebookbarImpress', 'presentation', 'help_dialog.odp');
	}

	// Every node of a notebookbar JSON tree.
	function allNodes(tree: any): any[] {
		const found: any[] = [];
		(function walk(node: any) {
			if (Array.isArray(node)) {
				node.forEach(walk);
				return;
			}
			if (!node || typeof node !== 'object') return;
			found.push(node);
			if (node.children) walk(node.children);
		})(tree);
		return found;
	}

	it('Impress has a Transition tab that offers Apply to All Slides', function () {
		const nb = impress();

		const tab = nb
			.getTabs()
			.find((entry: any) => entry && entry.id === 'Transition-tab-label');
		nodeassert.ok(tab);
		nodeassert.strictEqual(tab.text, 'Transition');

		const page = allNodes(nb.getFullJSON()).find(
			(node) => node.type === 'tabpage' && node.name === 'Transition',
		);
		nodeassert.ok(page);

		// The tab page is built as the notebookbar builds it.
		const dialogMap = setUpDialogPage();
		const container = document.createElement('div');
		document.body.appendChild(container);
		try {
			const builder = window.L.control.notebookbarBuilder({
				windowId: WindowId.Notebookbar,
				mobileWizard: {},
				map: dialogMap,
				cssClass: 'notebookbar',
				suffix: 'notebookbar',
				callback: () => {},
			});
			builder.build(container, page.children);
			drainLayout();
			nodeassert.ok(container.querySelector('#apply_to_all button'));
		} finally {
			container.remove();
			closeAllDialogs();
		}
	});

	// The node with the given id in the Slide Show tab of the Impress notebookbar.
	function slideshowNode(nb: any, id: string): any {
		const page = allNodes(nb.getFullJSON()).find(
			(node) => node.type === 'tabpage' && node.name === 'Slideshow',
		);
		nodeassert.ok(page);
		return allNodes(page.children).find((node) => node.id === id);
	}

	it('the Slide Show dropdowns show the stored Present From and View choices', function () {
		const nb = impress();
		nodeassert.deepStrictEqual(
			slideshowNode(nb, 'slide-present-from').selectedEntries,
			['0'],
		);
		nodeassert.deepStrictEqual(
			slideshowNode(nb, 'slide-view').selectedEntries,
			['0'],
		);

		nodeassert.strictEqual(slideshowNode(nb, 'slide-view').text, 'Full Screen');

		map.uiManager.getPresentFrom = () => PresentFrom.CurrentSlide;
		map.uiManager.getPresentView = () => PresentView.Window;
		nodeassert.deepStrictEqual(
			slideshowNode(nb, 'slide-present-from').selectedEntries,
			['1'],
		);
		nodeassert.deepStrictEqual(
			slideshowNode(nb, 'slide-view').selectedEntries,
			['1'],
		);
		nodeassert.strictEqual(slideshowNode(nb, 'slide-view').text, 'Window');
	});

	// Records the Present From and View values the Slide Show tab stores, and the text each
	// update of its model gives a combobox. Each getter gives back the value stored last.
	function recordSlideshowChoices(): { stored: string[]; shown: string[] } {
		const stored: string[] = [];
		const shown: string[] = [];
		let presentFrom = PresentFrom.Beginning;
		let presentView = PresentView.FullScreen;
		map.uiManager.setPresentFrom = (value: PresentFrom) => {
			presentFrom = value;
			stored.push('present from: ' + value);
		};
		map.uiManager.setPresentView = (value: PresentView) => {
			presentView = value;
			stored.push('present view: ' + value);
		};
		map.uiManager.getPresentFrom = () => presentFrom;
		map.uiManager.getPresentView = () => presentView;
		map.fire = (name: string, event: any) => {
			if (name === 'jsdialogupdate') {
				const control = event.data.control;
				shown.push(control.id + ': ' + control.text);
			}
		};
		return { stored, shown };
	}

	it('choosing an entry in a Slide Show dropdown stores it, and the tab shows it again when rebuilt', function () {
		const nb = impress();
		const { stored, shown } = recordSlideshowChoices();
		const choose = (id: string, data: string) =>
			nb.onCallback('combobox', 'selected', { id }, data, null);

		choose('slide-present-from', '1;Current Slide');
		choose('slide-view', '1;Window');
		choose('slide-view', '0;Full Screen');

		nodeassert.deepStrictEqual(stored, [
			'present from: currentslide',
			'present view: window',
			'present view: fullscreen',
		]);
		nodeassert.deepStrictEqual(shown, [
			'slide-present-from: Current Slide',
			'slide-view: Window',
			'slide-view: Full Screen',
		]);
	});

	it('text typed into a Slide Show dropdown changes nothing', function () {
		const nb = impress();
		const { stored, shown } = recordSlideshowChoices();

		nb.onCallback(
			'combobox',
			'change',
			{ id: 'slide-view' },
			'Elsewhere',
			null,
		);
		nb.onCallback(
			'combobox',
			'activate',
			{ id: 'slide-view' },
			'Elsewhere',
			null,
		);

		nodeassert.deepStrictEqual(stored, []);
		nodeassert.deepStrictEqual(shown, []);
	});

	it('a disabled button of the Slide Show tab stays greyed out when the tab is built', function () {
		const nb = impress();
		nodeassert.notStrictEqual(
			slideshowNode(nb, 'slide-presentation-follow-me').enabled,
			false,
		);

		map.uiManager.isButtonEnabled = (id: string) =>
			id !== 'slide-presentation-follow-me';
		nodeassert.strictEqual(
			slideshowNode(nb, 'slide-presentation-follow-me').enabled,
			false,
		);
		nodeassert.notStrictEqual(
			slideshowNode(nb, 'slide-presentation').enabled,
			false,
		);
	});

	it('the notebookbar opens on the AI Assistant tab only once AI is configured', function () {
		// The tab is offered to an unconfigured user as the way in to the setup dialog, so
		// it is offered either way here and only the choice of the first tab is checked.
		app.LOUtil.isAIAssistantAvailable = () => true;
		window.showAINotebookbar = true;
		const nb = writer();

		map.isAIConfigured = false;
		nodeassert.strictEqual(nb.getInitialTabId(), 'Home-tab-label');

		map.isAIConfigured = true;
		nodeassert.strictEqual(nb.getInitialTabId(), 'AIAssistant-tab-label');

		window.showAINotebookbar = false;
		nodeassert.strictEqual(nb.getInitialTabId(), 'Home-tab-label');
	});
});
