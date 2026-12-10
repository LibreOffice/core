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

describe('The darkTheme URL parameter', function () {
	let page: DocumentPage;

	afterEach(function () {
		if (!page) return;
		const errors = page.errors;
		page.close();
		page = undefined;
		nodeassert.deepEqual(errors, [], 'the page reported no errors');
	});

	// The page as coolwsd fills it for an integrator with ui_defaults
	// UITheme=<uiTheme>;SavedUIState=false and for the smart_zoom default of coolwsd.xml.
	// SavedUIState=false lets the integrator default decide the theme.
	async function openWith(
		context: Mocha.Context,
		query: string,
		uiTheme: 'dark' | 'light',
	): Promise<void> {
		context.timeout(60000);
		page = await openDocumentPage(context, 'spreadsheet', undefined, {
			query,
			uiDefaults: { darkTheme: uiTheme === 'dark' ? 'true' : 'false' },
			placeholders: { SAVED_UI_STATE: 'false', SMART_ZOOM: 'true' },
		});
	}

	function theme(): string {
		return page.window.document.documentElement.getAttribute('data-theme');
	}

	function assertOtherDefaultsKept(): void {
		nodeassert.strictEqual(
			page.window.uiDefaults.smartZoom,
			'true',
			'the smart zoom default of coolwsd.xml is kept',
		);
	}

	it('darkTheme=true opens the dark theme and keeps the other UI defaults', async function () {
		await openWith(this, 'darkTheme=true', 'light');
		nodeassert.strictEqual(theme(), 'dark');
		assertOtherDefaultsKept();
	});

	it('darkTheme=false opens the light theme and keeps the other UI defaults', async function () {
		await openWith(this, 'darkTheme=false', 'dark');
		nodeassert.strictEqual(theme(), 'light');
		assertOtherDefaultsKept();
	});

	it('Any other darkTheme value leaves a light theme default as it is', async function () {
		await openWith(this, 'darkTheme=0', 'light');
		nodeassert.strictEqual(theme(), 'light');
		assertOtherDefaultsKept();
	});

	it('Any other darkTheme value leaves a dark theme default as it is', async function () {
		await openWith(this, 'darkTheme=0', 'dark');
		nodeassert.strictEqual(theme(), 'dark');
		assertOtherDefaultsKept();
	});
});
