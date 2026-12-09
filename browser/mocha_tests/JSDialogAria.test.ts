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

describe('JSDialog aria attributes', function () {
	describe('the description of a widget', function () {
		const purpose = 'Lets a screen reader follow the cursor';

		it('is written when there is one to write', function () {
			const button = document.createElement('button');
			JSDialog.AddAriaDescription(button, { aria: { description: purpose } });
			nodeassert.strictEqual(button.getAttribute('aria-description'), purpose);
		});

		it('is left out when it is blank or missing', function () {
			const button = document.createElement('button');
			JSDialog.AddAriaDescription(button, { aria: { description: '   ' } });
			nodeassert.strictEqual(button.getAttribute('aria-description'), null);

			JSDialog.AddAriaDescription(button, {});
			nodeassert.strictEqual(button.getAttribute('aria-description'), null);
		});
	});

	describe('a greyed-out toolbar item', function () {
		const realLayoutingService = app.layoutingService;

		before(function () {
			app.layoutingService = new LayoutingService();
		});

		after(function () {
			app.layoutingService = realLayoutingService;
		});

		// The item mirrors its disabled attribute from a mutation observer, which runs after
		// the current task, and then from a layouting task.
		async function settle(): Promise<void> {
			await Promise.resolve();
			while (app.layoutingService.hasTasksPending())
				app.layoutingService.runTheTopTask();
		}

		function toolItem(): { item: HTMLElement; button: HTMLElement } {
			const item = document.createElement('div');
			item.className = 'unotoolbutton';
			const button = document.createElement('button');
			item.appendChild(button);
			JSDialog.SynchronizeDisabledState(item, [button]);
			return { item, button };
		}

		it('says it is greyed out when the state arrives', async function () {
			const { item, button } = toolItem();
			item.setAttribute('disabled', '');
			await settle();
			nodeassert.strictEqual(button.getAttribute('aria-disabled'), 'true');
			nodeassert.ok(button.hasAttribute('disabled'));
		});

		it('built by the notebookbar builder says it is greyed out when the state arrives', async function () {
			const map = setUpDialogPage();
			const container = document.createElement('div');
			document.body.appendChild(container);
			try {
				const builder = window.L.control.notebookbarBuilder({
					windowId: WindowId.Notebookbar,
					mobileWizard: {},
					map: map,
					cssClass: 'notebookbar',
					suffix: 'notebookbar',
					callback: () => {},
				});
				builder.build(container, [
					{
						id: 'toolbox',
						type: 'toolbox',
						children: [
							{
								id: 'bold',
								type: 'toolitem',
								text: 'Bold',
								command: '.uno:Bold',
							},
						],
					},
				]);
				drainLayout();
				const item = container.querySelector('.unotoolbutton');
				const button = item.querySelector('button');
				nodeassert.strictEqual(button.getAttribute('aria-disabled'), null);

				item.setAttribute('disabled', '');
				await settle();

				nodeassert.strictEqual(button.getAttribute('aria-disabled'), 'true');
				nodeassert.ok(button.hasAttribute('disabled'));
			} finally {
				container.remove();
				closeAllDialogs();
			}
		});

		it('stops saying so when it is enabled again', async function () {
			const { item, button } = toolItem();
			item.setAttribute('disabled', '');
			await settle();
			item.removeAttribute('disabled');
			await settle();
			nodeassert.strictEqual(button.getAttribute('aria-disabled'), null);
			nodeassert.ok(!button.hasAttribute('disabled'));
		});
	});

	describe('Pattern Editor drawingarea', function () {
		it('exposes pixel checkboxes and updates aria-activedescendant and aria-checked in place', function () {
			const map = setUpDialogPage();
			const container = document.createElement('div');
			container.id = 'CTL_PIXEL';
			document.body.appendChild(container);
			try {
				const builder = window.L.control.jsDialogBuilder({
					windowId: 1,
					mobileWizard: {},
					map: map,
					cssClass: 'jsdialog',
					callback: () => {},
				});
				const pixels = new Array(64).fill(0);
				pixels[0] = 1;
				const data: any = {
					id: 'CTL_PIXEL',
					type: 'drawingarea',
					image: 'data:image/png;base64,AAAA',
					imagewidth: 100,
					imageheight: 100,
					canFocus: true,
					enabled: true,
					focusedPixel: 0,
					pixelLines: 8,
					pixels: pixels,
					aria: {
						label: 'Pattern Editor',
						description: 'Draw the pattern in the 8 x 8 pixel board.',
					},
				};
				JSDialog.drawingArea(container, data, builder);

				const wrapper = container.querySelector(
					'#CTL_PIXEL-img',
				) as HTMLElement;
				nodeassert.ok(wrapper);
				nodeassert.strictEqual(wrapper.getAttribute('role'), 'application');
				nodeassert.strictEqual(
					wrapper.getAttribute('aria-label'),
					'Pattern Editor',
				);
				nodeassert.strictEqual(
					wrapper.getAttribute('aria-activedescendant'),
					'CTL_PIXEL-pixel-0',
				);

				const checkboxes = wrapper.querySelectorAll('[role="checkbox"]');
				nodeassert.strictEqual(checkboxes.length, 64);
				nodeassert.strictEqual(checkboxes[0].textContent, '(0,0)');
				nodeassert.strictEqual(
					checkboxes[0].getAttribute('aria-checked'),
					'true',
				);
				nodeassert.strictEqual(checkboxes[9].textContent, '(1,1)');
				nodeassert.strictEqual(
					checkboxes[9].getAttribute('aria-checked'),
					'false',
				);

				const updatedPixels = pixels.slice();
				updatedPixels[9] = 1;
				const drawingArea = container.firstElementChild as any;
				const updated = drawingArea.onRedraw({
					...data,
					image: 'data:image/png;base64,BBBB',
					focusedPixel: 9,
					pixels: updatedPixels,
				});
				nodeassert.strictEqual(updated, true);
				nodeassert.strictEqual(
					container.querySelector('#CTL_PIXEL-img'),
					wrapper,
				);
				nodeassert.strictEqual(
					wrapper.getAttribute('aria-activedescendant'),
					'CTL_PIXEL-pixel-9',
				);
				nodeassert.strictEqual(
					checkboxes[9].getAttribute('aria-checked'),
					'true',
				);
			} finally {
				container.remove();
				closeAllDialogs();
			}
		});
	});
});
