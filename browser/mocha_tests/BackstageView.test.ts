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

describe('Backstage view', function () {
	const blankCards = [
		'blank-writer',
		'blank-calc',
		'blank-impress',
		'blank-draw',
	];

	let page: DocumentPage;
	let view: any;
	// What the page told the app without waiting for an answer.
	let messages: string[];
	// The templates of the user that the app lists.
	let userTemplates: object[];
	let originalCall: unknown;
	let originalMessage: unknown;
	let originalCloseButton: unknown;

	before(async function () {
		this.timeout(60000);
		page = await openDocumentPage(this, 'text');
		originalCall = page.window.postMobileCall;
		originalMessage = page.window.postMobileMessage;
		originalCloseButton = page.window.L.Params.closeButtonEnabled;
	});

	after(function () {
		if (!page) return;
		page.window.postMobileCall = originalCall;
		page.window.postMobileMessage = originalMessage;
		page.close();
	});

	beforeEach(function () {
		messages = [];
		userTemplates = [];
		page.window.postMobileCall = (message: string) =>
			Promise.resolve(
				message === 'GETUSERTEMPLATES' ? userTemplates : undefined,
			);
		page.window.postMobileMessage = (message: string) => {
			messages.push(message);
		};
		page.window.prefs.remove('templateFavorites');
	});

	afterEach(function () {
		if (view) {
			view.destroy();
			view = null;
		}
		page.window.L.Params.closeButtonEnabled = originalCloseButton;
		page.window.prefs.remove('templateFavorites');
		nodeassert.deepEqual(page.errors, []);
	});

	// Builds the backstage view and shows it on Home. withUserTemplates stands in for the Qt app,
	// the only app that keeps templates of the user.
	async function showBackstage(withUserTemplates = false): Promise<void> {
		page.window.features.backstage = page.window.Platform.ALL;
		page.window.features.backstageHome = page.window.Platform.ALL;
		page.window.features.backstageNew = page.window.Platform.ALL;
		page.window.features.backstageOpen = page.window.Platform.ALL;
		page.window.features.backstageSaveAs = page.window.Platform.ALL;
		page.window.features.backstageSign = page.window.Platform.ALL;
		page.window.features.backstageQuit = page.window.Platform.ALL;
		page.window.features.backstageOptions = page.window.Platform.ALL;
		page.window.features.backstageOptionsNative = 0;
		view = new page.window.L.Control.BackstageView(page.map);
		if (withUserTemplates) view.hasUserTemplates = () => true;
		view.show();
		await page.waitFor(
			() => query('.backstage-home-templates-row'),
			'the Home view',
		);
	}

	function query(selector: string): any {
		return view.container.querySelector(selector);
	}

	function queryAll(selector: string): any[] {
		return Array.from(view.container.querySelectorAll(selector));
	}

	function ids(selector: string): string[] {
		return queryAll(selector).map((element) => element.id);
	}

	function click(selector: string): void {
		const element = query(selector);
		nodeassert.ok(element, selector + ' exists');
		element.click();
	}

	function clickChip(label: string, scope = ''): void {
		const chip = queryAll(scope + ' .template-type-button').find(
			(button) => button.textContent === label,
		);
		nodeassert.ok(chip, 'the chip ' + label + ' exists');
		chip.click();
	}

	function search(selector: string, text: string): void {
		const input = query(selector) as HTMLInputElement;
		input.focus();
		input.value = text;
		input.dispatchEvent(new page.window.Event('input', { bubbles: true }));
	}

	function isHidden(): boolean {
		return view.container.classList.contains('hidden');
	}

	function snackbarText(): string | undefined {
		return query('.backstage-snackbar')?.textContent;
	}

	async function showNewView(): Promise<void> {
		click('#backstage-new');
		await page.waitFor(
			() => query('.backstage-template-sections .backstage-template-card'),
			'the templates of the New view',
		);
	}

	function firstTemplateId(): string {
		return query('.backstage-template-sections .backstage-template-card').id;
	}

	function favoriteStar(cardId: string): HTMLElement {
		return query('#' + cardId + ' .backstage-template-favorite');
	}

	it('shows the header, the sidebar with its tabs and the content, with Home active', async function () {
		const originalName = page.window.brandProductName;
		page.window.brandProductName = 'Example Office';
		try {
			await showBackstage();
		} finally {
			page.window.brandProductName = originalName;
		}

		nodeassert.strictEqual(isHidden(), false);
		nodeassert.ok(query('.backstage-header').checkVisibility());
		nodeassert.strictEqual(
			query('.backstage-header-title').textContent,
			'Example Office',
		);
		nodeassert.ok(query('.backstage-sidebar').checkVisibility());
		nodeassert.ok(query('.backstage-content').checkVisibility());
		for (const tab of ['home', 'new', 'open', 'info', 'export', 'about'])
			nodeassert.ok(query('#backstage-' + tab), 'the tab ' + tab + ' exists');
		nodeassert.deepStrictEqual(ids('.backstage-sidebar-item.active'), [
			'backstage-home',
		]);
	});

	it('shows the view of the tab that is clicked, and only that view', async function () {
		await showBackstage();

		click('#backstage-new');
		nodeassert.deepStrictEqual(ids('.backstage-sidebar-item.active'), [
			'backstage-new',
		]);
		nodeassert.ok(query('.backstage-template-explorer'));

		click('#backstage-info');
		nodeassert.deepStrictEqual(ids('.backstage-sidebar-item.active'), [
			'backstage-info',
		]);
		nodeassert.ok(query('.backstage-info-properties').checkVisibility());
		nodeassert.ok(query('.backstage-properties-list').checkVisibility());
		nodeassert.ok(queryAll('.backstage-property-item').length >= 1);

		click('#backstage-export');
		nodeassert.deepStrictEqual(ids('.backstage-sidebar-item.active'), [
			'backstage-export',
		]);
		nodeassert.strictEqual(query('.backstage-info-properties'), null);
		nodeassert.strictEqual(query('.backstage-template-explorer'), null);

		click('#backstage-home');
		nodeassert.deepStrictEqual(ids('.backstage-sidebar-item.active'), [
			'backstage-home',
		]);
	});

	it('says that no template matches a search, and lists them again when the search is cleared', async function () {
		await showBackstage();
		await showNewView();

		search('.template-search-input', 'zzz_no_such_template_xyz');
		nodeassert.match(
			query('.template-grid-empty').textContent,
			/No templates match your search/,
		);

		search('.template-search-input', '');
		nodeassert.strictEqual(query('.template-grid-empty'), null);
	});

	it('offers four blank documents on Home', async function () {
		await showBackstage();

		nodeassert.deepStrictEqual(
			ids('.backstage-home-templates-row .backstage-template-card'),
			blankCards,
		);
	});

	it('filters the templates by type with the chips, and keeps the blank documents', async function () {
		await showBackstage();
		await showNewView();

		nodeassert.strictEqual(
			query('.template-type-button.active').textContent,
			'All',
		);

		clickChip('Presentation');
		nodeassert.strictEqual(
			query('.template-type-button.active').textContent,
			'Presentation',
		);
		const presentations = ids(
			'.backstage-template-sections .backstage-template-card',
		);
		nodeassert.ok(presentations.length > 0);
		for (const id of presentations)
			nodeassert.match(id, /^(impress-|introdoc-impress$)/);
		nodeassert.strictEqual(
			queryAll('.template-blank-row .backstage-template-card').length,
			4,
		);

		// No built-in template is a drawing.
		clickChip('Drawing');
		nodeassert.match(
			query('.template-grid-empty').textContent,
			/No templates of this type/,
		);

		clickChip('All');
		nodeassert.strictEqual(query('.template-grid-empty'), null);
	});

	it('marks a template as a favorite with its star, and keeps the backstage open', async function () {
		await showBackstage();
		await showNewView();
		const id = firstTemplateId();

		nodeassert.strictEqual(
			favoriteStar(id).getAttribute('aria-pressed'),
			'false',
		);
		favoriteStar(id).click();

		nodeassert.strictEqual(snackbarText(), 'Template added to favorites');
		nodeassert.strictEqual(isHidden(), false);
		nodeassert.ok(query('#' + id).classList.contains('is-favorite'));
		nodeassert.strictEqual(
			favoriteStar(id).getAttribute('aria-pressed'),
			'true',
		);
		nodeassert.deepStrictEqual(
			JSON.parse(page.window.prefs.get('templateFavorites')),
			[id],
		);
		nodeassert.deepStrictEqual(messages, []);

		favoriteStar(id).click();
		nodeassert.strictEqual(snackbarText(), 'Template removed from favorites');
		nodeassert.ok(!query('#' + id).classList.contains('is-favorite'));
		nodeassert.strictEqual(
			favoriteStar(id).getAttribute('aria-pressed'),
			'false',
		);
	});

	it('shows the favorite templates first on Home, where the star removes them', async function () {
		await showBackstage();
		await showNewView();
		const id = firstTemplateId();
		favoriteStar(id).click();

		click('#backstage-home');
		nodeassert.deepStrictEqual(
			ids('.backstage-home-templates-row .backstage-template-card'),
			[id, ...blankCards],
		);
		nodeassert.strictEqual(
			queryAll('.backstage-home-templates-row .backstage-template-favorite')
				.length,
			1,
		);

		nodeassert.strictEqual(
			favoriteStar(id).getAttribute('aria-pressed'),
			'true',
		);
		favoriteStar(id).click();
		nodeassert.strictEqual(snackbarText(), 'Template removed from favorites');
		nodeassert.strictEqual(query('#' + id), null);
		nodeassert.deepStrictEqual(
			ids('.backstage-home-templates-row .backstage-template-card'),
			blankCards,
		);
	});

	it('shows the favorite templates before the blank documents on New', async function () {
		await showBackstage();
		await showNewView();
		nodeassert.strictEqual(
			query('.template-blank-row .backstage-template-favorite'),
			null,
		);
		const id = firstTemplateId();
		favoriteStar(id).click();
		nodeassert.ok(query('#' + id).classList.contains('is-favorite'));

		nodeassert.deepStrictEqual(
			ids('.template-blank-row .backstage-template-card'),
			['favorite-' + id, ...blankCards],
		);

		// The star in the start row removes the favorite from both cards.
		nodeassert.strictEqual(
			favoriteStar('favorite-' + id).getAttribute('aria-pressed'),
			'true',
		);
		favoriteStar('favorite-' + id).click();
		nodeassert.strictEqual(snackbarText(), 'Template removed from favorites');
		nodeassert.strictEqual(query('#favorite-' + id), null);
		nodeassert.ok(!query('#' + id).classList.contains('is-favorite'));
		nodeassert.deepStrictEqual(
			ids('.template-blank-row .backstage-template-card'),
			blankCards,
		);
	});

	it('shows no My templates section outside the Qt app', async function () {
		await showBackstage();
		await showNewView();

		const titles = queryAll('.backstage-template-section-title').map(
			(title) => title.textContent,
		);
		nodeassert.ok(titles.includes('Built-in templates'));
		nodeassert.strictEqual(query('.backstage-my-templates-grid'), null);
	});

	it('lists the templates of the user, and filters and manages them', async function () {
		userTemplates = [
			{
				id: 'A1',
				name: 'Invoice',
				type: 'calc',
				path: '/templates/A1/Invoice.ots',
				size: 2048,
			},
			{
				id: 'B2',
				name: 'Letter',
				type: 'writer',
				path: '/templates/B2/Letter.ott',
				size: 1024,
			},
		];
		await showBackstage(true);
		click('#backstage-new');
		await page.waitFor(
			() => query('.backstage-my-templates-grid'),
			'the My templates grid',
		);

		nodeassert.deepStrictEqual(
			ids('.backstage-my-templates-grid .backstage-template-card'),
			['', 'user-template-A1', 'user-template-B2'],
		);
		nodeassert.match(
			query('.backstage-add-template-card').textContent,
			/Add template/,
		);

		// The chips filter the templates of the user too, but the Add template card stays.
		clickChip('Text');
		nodeassert.strictEqual(query('#user-template-A1'), null);
		nodeassert.ok(query('.backstage-add-template-card'));
		clickChip('All');
		nodeassert.ok(query('#user-template-A1'));

		click('.backstage-manage-templates-button');
		await page.waitFor(
			() => query('#backstage-user-template-A1'),
			'the Manage templates view',
		);
		nodeassert.deepStrictEqual(ids('.backstage-sidebar-item.active'), [
			'backstage-new',
		]);
		nodeassert.strictEqual(
			query('#backstage-user-template-A1 .backstage-manage-templates-name')
				.textContent,
			'Invoice',
		);
		nodeassert.strictEqual(
			query('#backstage-user-template-A1 .backstage-template-type-tag')
				.textContent,
			'Spreadsheet',
		);

		// The search and the chips filter the list, and the search keeps the focus.
		const manageSearch = '.backstage-manage-templates .template-search-input';
		search(manageSearch, 'inv');
		nodeassert.ok(query('#backstage-user-template-A1'));
		nodeassert.strictEqual(query('#backstage-user-template-B2'), null);
		nodeassert.strictEqual(
			page.window.document.activeElement,
			query(manageSearch),
		);
		search(manageSearch, '');
		clickChip('Text', '.backstage-manage-templates');
		nodeassert.strictEqual(query('#backstage-user-template-A1'), null);
		nodeassert.ok(query('#backstage-user-template-B2'));
		clickChip('Drawing', '.backstage-manage-templates');
		nodeassert.strictEqual(
			query('.backstage-manage-templates .template-grid-empty').textContent,
			'No templates of this type.',
		);
		clickChip('All', '.backstage-manage-templates');
		nodeassert.strictEqual(
			queryAll('.backstage-manage-templates-row').length,
			2,
		);

		click('#backstage-user-template-A1 .backstage-remove-template-button');
		nodeassert.match(
			query('.backstage-modal-subtitle').textContent,
			/"Invoice" will be removed/,
		);
		const cancel = queryAll('.backstage-modal .button').find(
			(button) => button.textContent === 'Cancel',
		);
		cancel.click();
		nodeassert.strictEqual(query('.backstage-modal-overlay'), null);

		click('.backstage-manage-templates-back');
		await page.waitFor(
			() => query('.backstage-my-templates-grid'),
			'the My templates grid',
		);
	});

	it('creates a new document from a template of the user, named after the template', async function () {
		userTemplates = [
			{
				id: 'B2',
				name: 'Monthly Letter',
				type: 'writer',
				path: '/templates/B2/Monthly Letter.dotx',
				size: 1024,
			},
		];
		await showBackstage(true);
		click('#backstage-new');
		await page.waitFor(
			() => query('#user-template-B2'),
			'the template of the user',
		);

		click('#user-template-B2');
		nodeassert.deepStrictEqual(messages, [
			'newdoc type=writer template=%2Ftemplates%2FB2%2FMonthly%20Letter.dotx basename=Monthly%20Letter',
		]);
	});

	it('shows an empty Manage templates view when the user has added no template', async function () {
		await showBackstage(true);
		click('#backstage-new');
		await page.waitFor(
			() => query('.backstage-manage-templates-button'),
			'the Manage templates button',
		);

		click('.backstage-manage-templates-button');
		await page.waitFor(
			() => query('.backstage-manage-templates-empty-title'),
			'the empty Manage templates view',
		);
		nodeassert.strictEqual(
			query('.backstage-manage-templates-empty-title').textContent,
			'No templates yet',
		);
		nodeassert.strictEqual(
			query('.backstage-manage-templates .template-search-input'),
			null,
		);
		nodeassert.match(
			query('.backstage-manage-add-template-button').textContent,
			/Add template/,
		);
	});

	it('closes with the back button of the sidebar', async function () {
		await showBackstage();

		click('.backstage-sidebar-back');
		nodeassert.strictEqual(isHidden(), true);
	});

	it('hides, shows and toggles through its methods', async function () {
		await showBackstage();

		view.hide();
		nodeassert.strictEqual(isHidden(), true);
		view.toggle();
		nodeassert.strictEqual(isHidden(), false);
		view.toggle();
		nodeassert.strictEqual(isHidden(), true);
	});

	it('closes with the close button of the header when closing the document is enabled', async function () {
		page.window.L.Params.closeButtonEnabled = true;
		await showBackstage();

		click('.backstage-header-close');
		nodeassert.strictEqual(isHidden(), true);
	});

	it('has no close button in the header when closing the document is disabled', async function () {
		page.window.L.Params.closeButtonEnabled = false;
		await showBackstage();

		nodeassert.strictEqual(query('.backstage-header-close'), null);
		// The back button of the sidebar still returns to the document.
		nodeassert.ok(query('.backstage-sidebar-back').checkVisibility());
	});
});
