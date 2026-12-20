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

['text', 'spreadsheet', 'presentation'].forEach(function (docType) {
	describe(
		'The layout of the notebookbar of a ' + docType + ' document',
		function () {
			let page: DocumentPage;

			before(async function () {
				this.timeout(60000);
				page = await openDocumentPage(this, docType);
				page.serverSays('perm: edit');
				await page.waitFor(() => page.map.isEditMode(), 'edit mode');
				page.skipNotebookbarKeyboardHintsScan();
				// The page has no server address, and says so in a dialog. Actions
				// do not run while a dialog is open.
				page.map.jsdialog.closeAll();
				await page.waitFor(
					() => !page.map.jsdialog.hasDialogOpened(),
					'no dialog to be open',
				);
				await page.waitFor(() => page.window.app.dispatcher, 'the dispatcher');
				nodeassert.deepEqual(
					page.errors.splice(0),
					[],
					'the page loads without errors',
				);
			});

			after(function () {
				page?.close();
			});

			afterEach(function () {
				choose('standard');
				nodeassert.deepEqual(
					page.errors.splice(0),
					[],
					'the page reported no errors',
				);
			});

			// Chooses a layout as its entry in the Toolbar Layout menu does.
			function choose(layout: string): void {
				page.window.app.dispatcher.dispatch('notebookbar-layout-' + layout);
			}

			// Every item of the tabs the notebookbar is built from.
			function builtItems(): any[] {
				return allNodes(
					page.map.uiManager.notebookbar.impl.model.getSnapshot(),
				);
			}

			function isBig(item: any): boolean {
				return item.type === 'bigtoolitem' || item.type === 'bigcustomtoolitem';
			}

			function isStacked(item: any): boolean {
				return item.vertical === true || item.vertical === 'true';
			}

			function isMenuButton(item: any): boolean {
				return item.type === 'menubutton' || item.type === 'exportmenubutton';
			}

			function hasOneRowClass(): boolean {
				return page.window.document
					.getElementById('toolbar-wrapper')
					.classList.contains('notebookbar-layout-one-row');
			}

			it('the Toolbar Layout button stands after the part of the bar that scrolls', function () {
				nodeassert.ok(
					page.window.document.querySelector(
						'.notebookbar-scroll-wrapper + .notebookbar-layout-section #notebookbar-layout',
					),
				);
			});

			it('the Toolbar Layout button shows only its arrow, and is one stop for the keyboard', function () {
				const container =
					page.window.document.getElementById('notebookbar-layout');
				nodeassert.strictEqual(container.querySelector('img'), null);
				nodeassert.strictEqual(container.querySelector('.unolabel'), null);

				const button = container.querySelector('.unobutton');
				nodeassert.strictEqual(
					button.getAttribute('aria-label'),
					'Toolbar Layout',
				);
				nodeassert.strictEqual(button.getAttribute('aria-haspopup'), 'true');
				const arrow = container.querySelector('.arrowbackground');
				nodeassert.strictEqual(arrow.tagName, 'DIV');
				nodeassert.strictEqual(arrow.getAttribute('aria-hidden'), 'true');
			});

			it('One Row checks its menu entry and is kept for the next documents', function () {
				choose('one-row');

				const state = page.map.stateChangeHandler;
				nodeassert.strictEqual(
					state.getItemValue('notebookbar-layout-one-row'),
					'true',
				);
				nodeassert.strictEqual(
					state.getItemValue('notebookbar-layout-standard'),
					'false',
				);
				nodeassert.strictEqual(
					page.window.prefs.get('notebookbarLayout'),
					'one-row',
				);
			});

			it('One Row builds every tab from small buttons side by side, and menu buttons and folded groups show only their icon', function () {
				const standardItems = builtItems();
				nodeassert.ok(
					standardItems.some(isBig),
					'the standard layout has big buttons',
				);
				nodeassert.ok(
					standardItems.some(isStacked),
					'the standard layout has stacked items',
				);
				nodeassert.ok(!hasOneRowClass());

				choose('one-row');

				const items = builtItems();
				nodeassert.deepStrictEqual(items.filter(isBig), []);
				nodeassert.deepStrictEqual(items.filter(isStacked), []);
				nodeassert.deepStrictEqual(
					items.filter((item) => isMenuButton(item) && item.noLabel !== true),
					[],
				);
				nodeassert.deepStrictEqual(
					items.filter(
						(item) =>
							item.type === 'overflowgroup' && item.foldedNoLabel !== true,
					),
					[],
				);
				nodeassert.ok(hasOneRowClass());
			});

			it('One Row shows the name of a group in the tooltip of its button for more options', async function () {
				choose('one-row');

				const document = page.window.document;
				const more = document.querySelector('.ui-overflow-group-more');
				const groupName = more
					.closest('.ui-overflow-group')
					.querySelector('.ui-overflow-group-label')
					.textContent.trim();
				nodeassert.ok(groupName, 'the group has a name');

				more.dispatchEvent(new page.window.MouseEvent('mouseenter'));
				const tooltip = document.getElementById('cooltip');
				await page.waitFor(
					() => tooltip.style.visibility === 'visible',
					'the tooltip',
				);
				nodeassert.strictEqual(
					tooltip.textContent,
					'More Options for ' + groupName,
				);

				more.dispatchEvent(new page.window.MouseEvent('mouseleave'));
			});

			it('Standard brings the big buttons and the stacked items back', function () {
				choose('one-row');
				choose('standard');

				const items = builtItems();
				nodeassert.ok(items.some(isBig));
				nodeassert.ok(items.some(isStacked));
				nodeassert.ok(!hasOneRowClass());
				nodeassert.strictEqual(
					page.map.stateChangeHandler.getItemValue(
						'notebookbar-layout-standard',
					),
					'true',
				);
			});

			it('the standard layout is used when the stored layout is not one the notebookbar has', function () {
				page.window.prefs.set('notebookbarLayout', 'three-rows');
				nodeassert.strictEqual(
					page.map.uiManager.getNotebookbarLayout(),
					'standard',
				);
			});

			// Once the server sends its settings, the page reads preferences from them
			// for the rest of the suite, so this test comes last.
			it('a layout kept in the browser stays when the server sends settings without one', async function () {
				choose('one-row');
				page.serverSays('browsersetting: {}');
				await page.waitFor(
					() => page.window.prefs.useBrowserSetting,
					'the settings of the server',
				);

				nodeassert.strictEqual(
					page.map.uiManager.getNotebookbarLayout(),
					'one-row',
				);
			});
		},
	);
});
