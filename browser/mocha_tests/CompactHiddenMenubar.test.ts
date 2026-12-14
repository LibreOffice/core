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

describe('Compact view: the document button and a hidden menu bar', function () {
	let page: DocumentPage;

	beforeEach(async function () {
		this.timeout(60000);
		page = await openDocumentPage(this, 'text');
		page.skipNotebookbarKeyboardHintsScan();
		page.serverSays('perm: edit');
		await page.waitFor(() => page.map.isEditMode(), 'edit mode');
		// The page has no server address, and says so in a dialog. Actions do not run while a
		// dialog is open.
		page.map.uiManager.closeModal(
			page.window.JSDialog.generateModalId('empty-host-url-modal'),
		);
		// The user switches from the notebookbar to the compact view.
		page.window.app.dispatcher.dispatch('toggleuimode');
		await page.waitFor(() => documentButton(), 'the compact toolbar');
		runLayoutingTasks();
	});

	afterEach(function () {
		if (!page) return;
		const errors = page.errors;
		page.close();
		nodeassert.deepEqual(errors, [], 'the page reported no errors');
	});

	function element(selector: string): any {
		return page.window.document.querySelector(selector);
	}

	function documentButton(): any {
		return element('#toolbar-up .documentmenu');
	}

	function menubarShown(): boolean {
		return element('.main-nav').checkVisibility();
	}

	// A toolbar shows and hides its items in layouting tasks.
	function runLayoutingTasks(): void {
		const layoutingService = page.window.app.layoutingService;
		while (layoutingService.hasTasksPending()) layoutingService.runTheTopTask();
	}

	// A key press goes to the focused element, as keydown and then keyup.
	function press(key: string): void {
		const target = page.window.document.activeElement;
		for (const type of ['keydown', 'keyup'])
			target.dispatchEvent(
				new page.window.KeyboardEvent(type, {
					key,
					bubbles: true,
					cancelable: true,
				}),
			);
		runLayoutingTasks();
	}

	function focused(): any {
		return page.window.document.activeElement;
	}

	function openDocumentMenu(): void {
		documentButton().querySelector('button').click();
		runLayoutingTasks();
		nodeassert.ok(
			element('#documentmenu-dropdown'),
			'the document menu is open',
		);
	}

	function entry(filterText: string): any {
		return element(
			'#documentmenu-entries [data-filter-text="' + filterText + '"]',
		);
	}

	// The texts of the File menu as the menu bar defines it, without separators. The copy is an
	// array of this window, so a deep compare with an array built here can match it.
	function fileMenuTexts(): string[] {
		return Array.from(
			page.map.menubar
				.getFileMenuEntries()
				.filter((entry: any) => entry.type !== 'separator')
				.map((entry: any) => entry.text),
		);
	}

	// Alt alone shows the keyboard hints, then M F picks the File menu. Only the File menu that
	// is shown gets the hint MF.
	function pressAltMF(): void {
		const accessibility = page.window.app.UI.compactViewAccessibility;
		accessibility.onDocumentKeyDown({ key: 'Alt' });
		accessibility.onDocumentKeyUp({ key: 'Alt' });
		nodeassert.ok(
			page.window.document.body.classList.contains('activate-info-boxes'),
		);
		const hints = Array.from(
			page.window.document.querySelectorAll('.accessibility-info-box'),
		).map((box: any) => box.textContent);
		nodeassert.equal(hints.filter((hint) => hint === 'MF').length, 1);
		press('m');
		press('f');
	}

	function hideMenubarFromViewMenu(): void {
		page.map.menubar.executeMenuAction('togglemenubar');
		runLayoutingTasks();
		nodeassert.equal(menubarShown(), false, 'the menu bar is hidden');
	}

	it('shows no document button while the menu bar is shown', function () {
		nodeassert.equal(menubarShown(), true);
		nodeassert.equal(documentButton().checkVisibility(), false);
		nodeassert.equal(element('#documentmenubreak').checkVisibility(), false);
	});

	it('shows the document button first in the toolbar once the menu bar is hidden', function () {
		hideMenubarFromViewMenu();

		nodeassert.equal(documentButton().checkVisibility(), true);
		nodeassert.ok(documentButton().classList.contains('writer-icon-img'));
		nodeassert.equal(element('#documentmenubreak').checkVisibility(), true);
		const firstShown = Array.from(
			element('#overflow-manager-toptoolbar').children,
		).find((item: any) => item.checkVisibility()) as any;
		nodeassert.ok(firstShown.classList.contains('documentmenu'));
	});

	it('shows no document button when the integrator hid it', function () {
		page.map.uiManager.showButton('documentmenu', false);
		hideMenubarFromViewMenu();

		nodeassert.equal(documentButton().checkVisibility(), false);
	});

	it('shows a menu bar hidden by the user in read-only and hides it again in edit', async function () {
		hideMenubarFromViewMenu();

		page.map.setPermission('readonly');
		await page.waitFor(() => !page.map.isEditMode(), 'read-only mode');
		runLayoutingTasks();
		nodeassert.equal(menubarShown(), true);

		page.map.setPermission('edit');
		await page.waitFor(() => page.map.isEditMode(), 'edit mode');
		runLayoutingTasks();
		nodeassert.equal(menubarShown(), false);
		nodeassert.equal(documentButton().checkVisibility(), true);
	});

	it('keeps a menu bar hidden by the integrator hidden in read-only', async function () {
		page.map.uiManager.hideMenubar();
		runLayoutingTasks();
		nodeassert.equal(menubarShown(), false);

		page.map.setPermission('readonly');
		await page.waitFor(() => !page.map.isEditMode(), 'read-only mode');
		runLayoutingTasks();
		nodeassert.equal(menubarShown(), false);
	});

	it('offers Show Menu Bar when the integrator hid the menu bar', async function () {
		page.map.uiManager.hideMenubar();
		runLayoutingTasks();

		documentButton().querySelector('button').click();
		const showMenubar = await page.waitFor(
			() => element('#documentmenu-entries [data-filter-text="show menu bar"]'),
			'the Show Menu Bar entry',
		);
		showMenubar.click();
		runLayoutingTasks();
		nodeassert.equal(menubarShown(), true);
	});

	it('brings the menu bar back from Show Menu Bar and moves focus to File', function () {
		hideMenubarFromViewMenu();

		openDocumentMenu();
		entry('show menu bar').click();
		runLayoutingTasks();

		nodeassert.equal(menubarShown(), true);
		nodeassert.equal(documentButton().checkVisibility(), false);
		nodeassert.equal(element('#documentmenubreak').checkVisibility(), false);
		nodeassert.equal(focused(), element('#menu-file > a'));
	});

	it('moves focus from the Editing switch to the document button when the header hides', async function () {
		hideMenubarFromViewMenu();
		page.map.setPermission('readonly');
		await page.waitFor(() => !page.map.isEditMode(), 'read-only mode');
		runLayoutingTasks();

		element('#viewModeDropdownButton-button').focus();
		nodeassert.equal(focused(), element('#viewModeDropdownButton-button'));
		page.map.setPermission('edit');
		await page.waitFor(() => page.map.isEditMode(), 'edit mode');
		runLayoutingTasks();

		nodeassert.equal(focused(), documentButton().querySelector('button'));
	});

	it('lists the same File entries as the menu bar', function () {
		const shown = Array.from(
			page.window.document.querySelectorAll(
				'#menu-file > ul > li > a:not(.separator)',
			),
		)
			.filter((link: any) => link.checkVisibility())
			.map((link: any) => link.firstChild.textContent.trim());
		nodeassert.ok(shown.length > 3);
		nodeassert.deepEqual(shown, fileMenuTexts());
	});

	it('opens a menu with Show Menu Bar and the File entries', function () {
		hideMenubarFromViewMenu();
		const button = documentButton().querySelector('button');
		nodeassert.equal(button.getAttribute('aria-haspopup'), 'true');
		nodeassert.equal(button.getAttribute('aria-label'), 'File');

		openDocumentMenu();
		nodeassert.equal(button.getAttribute('aria-expanded'), 'true');
		const options = Array.from(
			page.window.document.querySelectorAll(
				'#documentmenu-entries > [role="option"]',
			),
		) as any[];
		nodeassert.equal(
			options[0].getAttribute('data-filter-text'),
			'show menu bar',
		);
		nodeassert.equal(options[0].nextElementSibling.tagName, 'HR');
		nodeassert.deepEqual(
			options.slice(1).map((option) => option.textContent.trim()),
			fileMenuTexts(),
		);
	});

	it('runs a File entry from the menu', async function () {
		// The server gives the address of the settings, and only then the File menu has Options.
		page.window.wopiSettingBaseUrl = 'http://localhost:9980/settings';
		// The engine answers these lists during the load, before the user can open Options.
		const app = page.window.app;
		app.sentenceCheckingPackages = [];
		app.remoteGrammarCheckers = [];
		app.translationProviders = [];
		hideMenubarFromViewMenu();

		openDocumentMenu();
		entry('options').click();
		runLayoutingTasks();

		nodeassert.equal(element('#documentmenu-dropdown'), null);
		// The dialog shows itself once the settings page in its iframe has loaded, which the page
		// here does not load.
		await page.waitFor(
			() => element('.iframe-settings-wrap'),
			'the Options dialog',
		);
	});

	it('shows the file name above the menu entries', function () {
		// The file name comes from the storage, which the played load does not have.
		page.map.wopi.BaseFileName = 'top_toolbar.odt';
		hideMenubarFromViewMenu();
		openDocumentMenu();

		nodeassert.equal(
			element('#documentmenu-header').textContent,
			'top_toolbar.odt',
		);
		const entries = element('#documentmenu-entries');
		nodeassert.equal(entries.getAttribute('aria-label'), 'File');
		nodeassert.equal(
			entries.getAttribute('aria-describedby'),
			'documentmenu-header',
		);

		nodeassert.equal(focused(), entry('show menu bar'));
		press('ArrowUp');
		nodeassert.notEqual(focused(), element('#documentmenu-header'));
		nodeassert.equal(focused().getAttribute('role'), 'option');
		nodeassert.ok(entries.contains(focused()));
	});

	it('opens the document menu with Alt M F while the menu bar is hidden', function () {
		hideMenubarFromViewMenu();

		pressAltMF();

		nodeassert.ok(
			element('#documentmenu-dropdown'),
			'the document menu is open',
		);
		nodeassert.equal(focused(), entry('show menu bar'));
	});
});
