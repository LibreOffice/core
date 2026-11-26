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

describe('The Background Video dialog', function () {
	const realSanitizeUrl = window.sanitizeUrl;
	const realOpenFilePicker = app.LOUtil.openFilePicker;
	const realGetURL = app.LOUtil.getURL;
	const realFetch = (globalThis as any).fetch;
	let unoCommands: string[];
	let insertedFiles: string[];
	let filePickers: string[];

	// Opens the dialog for a master slide whose background video has the given state: the file
	// name of the video, or "disabled" when there is none.
	function openWithVideoState(videoState: string): void {
		const map = setUpDialogPage();
		const modalMethods = [
			'generateModalId',
			'_modalDialogJSON',
			'showModal',
			'closeModal',
		];
		for (const name of modalMethods)
			map.uiManager[name] = (UIManager.prototype as any)[name].bind(
				map.uiManager,
			);
		map.stateChangeHandler = {
			getItemValue: (command: string) =>
				command === '.uno:RemoveVideoBackground' ? videoState : undefined,
		};
		unoCommands = [];
		map.sendUnoCommand = (command: string) => unoCommands.push(command);
		insertedFiles = [];
		map.on('videobackground', (event: any) =>
			insertedFiles.push(event.file.name),
		);

		VideoBackgroundDialog.show();
		drainLayout();
	}

	function dialog(): HTMLElement | null {
		return document.getElementById(
			JSDialog.generateModalId('VideoBackgroundDialog'),
		);
	}

	function card(value: string): HTMLInputElement {
		return document.getElementById(
			'VideoBackgroundDialog-samples-' + value,
		) as HTMLInputElement;
	}

	function checkedCards(): string[] {
		const inputs = Array.from(
			dialog().querySelectorAll('.ui-cardview input:checked'),
		) as HTMLInputElement[];
		return inputs.map((input) => input.value);
	}

	function pressButton(name: string): void {
		const button = dialog().querySelector(
			'#VideoBackgroundDialog-' + name + ' button',
		) as HTMLButtonElement;
		button.click();
		drainLayout();
	}

	// The sample is read from the server before it is sent to the document.
	async function settleInsert(): Promise<void> {
		for (let i = 0; i < 10; i++) await Promise.resolve();
	}

	before(function () {
		window.sanitizeUrl = (url: string) => url;
	});

	after(function () {
		window.sanitizeUrl = realSanitizeUrl;
	});

	beforeEach(function () {
		filePickers = [];
		app.LOUtil.openFilePicker = (kind: string) => filePickers.push(kind);
		app.LOUtil.getURL = (path: string) => '/browser/dist/' + path;
		(globalThis as any).fetch = async (url: string) => {
			return {
				ok: true,
				status: 200,
				url: url,
				blob: async () => new Blob(['video']),
			};
		};
	});

	afterEach(function () {
		closeAllDialogs();
		app.LOUtil.openFilePicker = realOpenFilePicker;
		app.LOUtil.getURL = realGetURL;
		(globalThis as any).fetch = realFetch;
	});

	it('opens with the background the master slide has selected', function () {
		openWithVideoState('clouds-dusk.mp4');
		nodeassert.deepStrictEqual(checkedCards(), ['clouds-dusk']);
	});

	it('removes the video when the user applies None', function () {
		openWithVideoState('clouds-day.mp4');
		card('none').click();
		pressButton('apply');
		nodeassert.strictEqual(dialog(), null);
		nodeassert.deepStrictEqual(unoCommands, ['.uno:RemoveVideoBackground']);
	});

	it('inserts the sample the user applies', async function () {
		openWithVideoState('disabled');
		card('bokeh').click();
		pressButton('apply');
		await settleInsert();
		nodeassert.strictEqual(dialog(), null);
		nodeassert.deepStrictEqual(unoCommands, []);
		nodeassert.deepStrictEqual(insertedFiles, ['bokeh.mp4']);
	});

	it('inserts the sample the user double clicks', async function () {
		openWithVideoState('disabled');
		card('clouds-day').click();
		card('clouds-day')
			.closest('label')
			.dispatchEvent(new window.MouseEvent('dblclick', { bubbles: true }));
		drainLayout();
		await settleInsert();
		nodeassert.strictEqual(dialog(), null);
		nodeassert.deepStrictEqual(insertedFiles, ['clouds-day.mp4']);
	});

	it('inserts the selected sample on Enter', async function () {
		openWithVideoState('disabled');
		card('clouds-dusk').click();
		card('clouds-dusk').dispatchEvent(
			new window.KeyboardEvent('keydown', { key: 'Enter', cancelable: true }),
		);
		drainLayout();
		await settleInsert();
		nodeassert.strictEqual(dialog(), null);
		nodeassert.deepStrictEqual(insertedFiles, ['clouds-dusk.mp4']);
	});

	it('closes without a change when the user applies the background it already has', async function () {
		openWithVideoState('bokeh.mp4');
		pressButton('apply');
		await settleInsert();
		nodeassert.strictEqual(dialog(), null);
		nodeassert.deepStrictEqual(unoCommands, []);
		nodeassert.deepStrictEqual(insertedFiles, []);
	});

	it('keeps a video the user added when the user presses Enter after opening', async function () {
		openWithVideoState('holiday.mp4');
		const apply = dialog().querySelector('#VideoBackgroundDialog-apply button');
		nodeassert.strictEqual(document.activeElement, apply);
		card('none').dispatchEvent(
			new window.KeyboardEvent('keydown', { key: 'Enter', cancelable: true }),
		);
		drainLayout();
		await settleInsert();
		nodeassert.deepStrictEqual(unoCommands, []);
		nodeassert.deepStrictEqual(insertedFiles, []);
	});

	it('changes nothing when the user selects a card and then cancels', async function () {
		openWithVideoState('clouds-day.mp4');
		card('none').click();
		pressButton('cancel');
		await settleInsert();
		nodeassert.strictEqual(dialog(), null);
		nodeassert.deepStrictEqual(unoCommands, []);
		nodeassert.deepStrictEqual(insertedFiles, []);
	});

	it('opens the file picker for a video the user adds', function () {
		openWithVideoState('disabled');
		pressButton('own');
		nodeassert.strictEqual(dialog(), null);
		nodeassert.deepStrictEqual(filePickers, ['videobackground']);
		nodeassert.deepStrictEqual(unoCommands, []);
	});
});
