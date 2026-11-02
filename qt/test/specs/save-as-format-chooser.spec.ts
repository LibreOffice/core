/*
 * Copyright the Collabora Online contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

import {
	copyFileSync,
	existsSync,
	readFileSync,
	statSync,
	symlinkSync,
} from 'fs';
import { join } from 'path';
import {
	cancelSave,
	clickFormatCard,
	fillAndAccept,
	fillAndAcceptSave,
	openFixture,
	waitForFormatCards,
	waitForSaveDialogName,
} from '../lib/file-dialog.js';

// Save As in the Qt app starts on a backstage view with one card per
// format. The card opens the native Save dialog with one filter and a
// name in the chosen extension. The file is written in the chosen format
// under the name the dialog confirms; a name in another extension the engine
// knows is refused, as is the open file's own name in another format.

function docsDir(): string {
	return process.env.CODA_TEST_DOCUMENTS_DIR!;
}

// A copy of the Writer fixture under its own name: opening a document that
// another spec left open activates its tab instead of opening a new view.
const SOURCE_NAME = 'save-as-source.odt';
// A template opens as a new document on a temporary working copy, and its
// first save is a Save As.
const TEMPLATE_NAME = 'save-as-template.ott';

async function clickMessageBoxButton(name: string): Promise<void> {
	const button = await browser.native.$(
		`//*[@accessibility-id="QApplication.QMessageBox.qt_msgbox_buttonbox.QPushButton" and @name="${name}"]`,
	);
	await button.waitForExist({ timeout: 10000 });
	await button.click();
	await button.waitForExist({ timeout: 10000, reverse: true });
}

async function messageBoxText(): Promise<string> {
	const label = await browser.native.$(
		'//*[@accessibility-id="QApplication.QMessageBox.qt_msgbox_label"]',
	);
	await label.waitForExist({ timeout: 10000 });
	return label.getText();
}

// A DOCX is a zip that holds word/document.xml; an ODT zip holds no such
// entry.
function isDocx(filePath: string): boolean {
	const bytes = readFileSync(filePath);
	return (
		bytes[0] === 0x50 &&
		bytes[1] === 0x4b &&
		bytes.includes('word/document.xml')
	);
}

// The engine reports the format on every load, also in the read-only view
// an existing file opens in.
async function waitForDocumentFormat(format: string): Promise<void> {
	await browser.webEngine.waitUntil(
		async () =>
			browser.webEngine.execute(
				(wanted) => app.map.documentFormat === wanted,
				format,
			),
		{
			timeout: 20000,
			timeoutMsg: `the document did not report the format ${format}`,
		},
	);
}

async function showFormatCards(): Promise<string[]> {
	await browser.webEngine.execute(() => {
		app.map.backstageView!.show('saveas');
	});
	return waitForFormatCards(browser.webEngine);
}

async function hideFormatCards(): Promise<void> {
	await browser.webEngine.execute(() => {
		app.map.backstageView!.hide();
	});
}

async function isModified(): Promise<boolean> {
	return browser.webEngine.execute(() => app.file.modified === true);
}

async function makeModified(): Promise<void> {
	await browser.webEngine.execute(() => {
		app.map.sendUnoCommand('.uno:InsertText', {
			Text: { type: 'string', value: 'edited' },
		});
	});
	await browser.webEngine.waitUntil(isModified, {
		timeout: 15000,
		interval: 250,
		timeoutMsg: 'the edit did not mark the document modified',
	});
}

// The save button and the status bar show a save that runs.
async function savingShown(): Promise<boolean> {
	return browser.webEngine.execute(
		() =>
			document.querySelector('.unotoolbutton.saving') !== null ||
			document.body.innerText.includes('Saving...'),
	);
}

async function saveDialogFilter(): Promise<string> {
	const combo = await browser.native.$(
		'//*[@accessibility-id="QApplication.QFileDialog.fileTypeCombo"]',
	);
	await combo.waitForExist({ timeout: 10000 });
	return combo.getText();
}

async function formatCardsShown(): Promise<boolean> {
	return browser.webEngine.execute(
		() =>
			(document.querySelector('.backstage-format-card') as HTMLElement | null)
				?.offsetParent != null,
	);
}

async function cancelSaveDialog(): Promise<void> {
	await cancelSave(browser.native, 'the Save dialog did not open');
}

// The saveas reply rebinds the same WebView to the new file: options.doc, a
// URL, changes and the document loads again.
async function waitForRebind(fileName: string): Promise<void> {
	await browser.webEngine.waitUntil(
		async () =>
			browser.webEngine.execute(
				(name) =>
					decodeURIComponent(app.map.options.doc).endsWith('/' + name) &&
					app.map._docLoaded === true,
				fileName,
			),
		{
			timeout: 45000,
			interval: 300,
			timeoutMsg: `the document did not rebind to ${fileName}`,
		},
	);
}

async function boundDocument(): Promise<string> {
	return browser.webEngine.execute(() => app.map.options.doc);
}

// The cases build on one another and run in order (one app instance, one
// WebDriver session, maxInstances: 1).
describe('Save As through the backstage format chooser', () => {
	before(async function () {
		// The format chooser view and the one-filter dialog are the Qt app's.
		if (process.env.CODA_PLATFORM !== 'qt') {
			this.skip();
		}
		copyFileSync(join(docsDir(), 'simple.odt'), join(docsDir(), SOURCE_NAME));
		await openFixture(browser.webEngine, browser.native, SOURCE_NAME);
	});

	it('lists the Writer formats', async () => {
		// ODT is first in the menu order too; the reload case below is the
		// one that proves the current format comes first.
		await waitForDocumentFormat('odt');
		expect(await showFormatCards()).toEqual(['ODT', 'RTF', 'DOCX', 'DOC']);
	});

	it('writes DOCX bytes under the confirmed name', async () => {
		await showFormatCards();
		const proposed = await clickFormatCard(
			browser.webEngine,
			browser.native,
			'DOCX',
		);
		expect(proposed).toBe('save-as-source.docx');

		const target = join(docsDir(), 'x.docx');
		await fillAndAcceptSave(browser.native, target);
		await waitForRebind('x.docx');
		expect(isDocx(target)).toBe(true);
	});

	it('puts the new format first after the reload', async () => {
		await waitForDocumentFormat('docx');
		expect(await showFormatCards()).toEqual(['DOCX', 'ODT', 'RTF', 'DOC']);
		await hideFormatCards();
	});

	it('keeps the current format first after a mode switch', async () => {
		// The cards are built in the same task as the switch, before any
		// reply to a format request the switch could send.
		for (const mode of ['classic', 'notebookbar']) {
			await browser.webEngine.execute((wanted) => {
				app.map.fire('changeuimode', { mode: wanted });
				app.map.backstageView!.show('saveas');
			}, mode);
			expect(
				await browser.webEngine.execute(() =>
					app.map.uiManager.getCurrentMode(),
				),
			).toBe(mode);
			expect(await waitForFormatCards(browser.webEngine)).toEqual([
				'DOCX',
				'ODT',
				'RTF',
				'DOC',
			]);
			await hideFormatCards();
		}
	});

	it('opens the dialog at once while the format is unknown', async () => {
		// A format request that gets no answer leaves no dead card.
		await browser.webEngine.execute(() => {
			const send = app.socket.sendMessage;
			(window as any).saveAsTestSend = send;
			app.socket.sendMessage = function (msg: string) {
				if (!msg.includes('.uno:DocumentFormat')) send.call(app.socket, msg);
			};
			app.map.documentFormat = undefined;
		});
		try {
			await showFormatCards();
			expect(
				await clickFormatCard(browser.webEngine, browser.native, 'DOCX'),
			).toBe('x.docx');
			await cancelSaveDialog();
		} finally {
			await browser.webEngine.execute(() => {
				app.socket.sendMessage = (window as any).saveAsTestSend;
				app.socket.sendMessage('commandvalues command=.uno:DocumentFormat');
			});
		}
		await waitForDocumentFormat('docx');
	});

	it('opens one dialog for a double click on a card', async () => {
		// The reload after the first Save As starts the onboarding tour, whose
		// overlay takes real pointer input.
		await browser.webEngine.execute(() => {
			for (const id of Object.keys(app.map.jsdialog.dialogs))
				app.map.jsdialog.close(id, true);
		});
		await showFormatCards();
		// A hidden view keeps its cards, so take the shown one.
		let card: WebdriverIO.Element | undefined;
		for (const candidate of await browser.webEngine.$$(
			'//*[@class="backstage-format-card"][*[@class="format-icon" and text()="DOCX"]]',
		)) {
			if (await candidate.isDisplayed()) card = candidate;
		}
		await card!.scrollIntoView();
		// The format is unknown, as before the engine replies to a load.
		await browser.webEngine.execute(() => {
			app.map.documentFormat = undefined;
		});
		await card!.doubleClick();
		expect(await waitForSaveDialogName(browser.native)).toBe('x.docx');
		await cancelSaveDialog();

		const nameEdit = await browser.native.$(
			'//*[@accessibility-id="QApplication.QFileDialog.fileNameEdit"]',
		);
		await browser.native.pause(3000);
		expect(await nameEdit.isExisting()).toBe(false);

		await browser.webEngine.execute(() => {
			app.socket.sendMessage('commandvalues command=.uno:DocumentFormat');
		});
		await waitForDocumentFormat('docx');
	});

	it('keeps a name without an extension', async () => {
		// The portal picker of the flatpak binds the typed name and has no
		// suffix step, and the widget dialog behaves the same.
		await showFormatCards();
		await clickFormatCard(browser.webEngine, browser.native, 'DOCX');
		const target = join(docsDir(), 'y');
		await fillAndAcceptSave(browser.native, target);
		await waitForRebind('y');
		expect(existsSync(target)).toBe(true);
		expect(existsSync(target + '.docx')).toBe(false);
		expect(isDocx(target)).toBe(true);
	});

	it('opens the chooser for Ctrl+Shift+S', async () => {
		// The shortcut sends .uno:SaveAs without a format, as the menus do,
		// instead of the core's own Save As.
		await browser.webEngine.keys(['Control', 'Shift', 's']);
		await waitForFormatCards(browser.webEngine);
		await hideFormatCards();
	});

	it('opens the dialog of a format entry in the Save As menu', async () => {
		// The notebookbar and classic menu entries dispatch saveas-<format>.
		await waitForDocumentFormat('docx');
		await browser.webEngine.execute(() => {
			setTimeout(() => app.dispatcher.dispatch('saveas-odt'), 100);
		});
		expect(await waitForSaveDialogName(browser.native)).toBe('y.odt');
		expect(await saveDialogFilter()).toBe('ODF text document (.odt)');
		await cancelSaveDialog();
		expect(await formatCardsShown()).toBe(false);
	});

	it('keeps one Save dialog for a second Save As', async () => {
		await browser.webEngine.execute(() => {
			setTimeout(() => app.dispatcher.dispatch('saveas-odt'), 100);
		});
		expect(await waitForSaveDialogName(browser.native)).toBe('y.odt');

		// A format entry and a plain Save As while the dialog is open.
		await browser.webEngine.execute(() => {
			setTimeout(() => {
				app.dispatcher.dispatch('saveas-docx');
				window.postMobileMessage('uno .uno:SaveAs');
			}, 100);
		});
		await browser.native.pause(3000);
		const nameEdits = await browser.native.$$(
			'//*[@accessibility-id="QApplication.QFileDialog.fileNameEdit"]',
		);
		expect(nameEdits.length).toBe(1);
		expect(await saveDialogFilter()).toBe('ODF text document (.odt)');
		expect(await formatCardsShown()).toBe(false);
		await cancelSaveDialog();

		// The closed dialog is forgotten: the next Save As opens a new one.
		await browser.webEngine.execute(() => {
			setTimeout(() => app.dispatcher.dispatch('saveas-docx'), 100);
		});
		expect(await waitForSaveDialogName(browser.native)).toBe('y.docx');
		await cancelSaveDialog();
	});

	it('opens the chooser for the plain Save As entry', async () => {
		expect(
			await browser.webEngine.execute(() => app.map.uiManager.getCurrentMode()),
		).toBe('notebookbar');
		await browser.webEngine.execute(() => {
			app.dispatcher.dispatch('saveas');
		});
		await waitForFormatCards(browser.webEngine);
		await hideFormatCards();
	});

	it('refuses the open file name while the format is unknown', async () => {
		// Without a format the bridge can't tell a save in place from a
		// saveas onto the open document.
		const target = join(docsDir(), 'y');
		const before = statSync(target).mtimeMs;
		await showFormatCards();
		await browser.webEngine.execute(() => {
			app.map.documentFormat = undefined;
		});
		try {
			await clickFormatCard(browser.webEngine, browser.native, 'DOCX');
			await fillAndAccept(browser.native, '/' + target);
			await clickMessageBoxButton('Yes');
			expect(await messageBoxText()).toBe(
				'The document is open under this name. Choose another name.',
			);
			await clickMessageBoxButton('OK');
		} finally {
			await browser.webEngine.execute(() => {
				app.socket.sendMessage('commandvalues command=.uno:DocumentFormat');
			});
		}
		await waitForDocumentFormat('docx');

		await browser.native.pause(2000);
		expect(statSync(target).mtimeMs).toBe(before);
		expect(await boundDocument()).toMatch(/\/y$/);
	});

	it('saves the open file name in its own format in place', async () => {
		// The same file in the same format is a plain save, not a saveas
		// onto the open document.
		await waitForDocumentFormat('docx');
		const target = join(docsDir(), 'y');
		const before = statSync(target).mtimeMs;
		await showFormatCards();
		await clickFormatCard(browser.webEngine, browser.native, 'DOCX');
		await fillAndAccept(browser.native, '/' + target);
		await clickMessageBoxButton('Yes');

		await browser.webEngine.waitUntil(
			async () => statSync(target).mtimeMs > before,
			{ timeout: 20000, timeoutMsg: 'the save did not write the file' },
		);
		expect(isDocx(target)).toBe(true);
		expect(await boundDocument()).toMatch(/\/y$/);
	});

	it('refuses the open file name in another format', async () => {
		await showFormatCards();
		await clickFormatCard(browser.webEngine, browser.native, 'ODT');
		const target = join(docsDir(), 'y');
		await fillAndAccept(browser.native, '/' + target);

		// The dialog asks before replacing an existing file, then the bridge
		// refuses the name.
		const before = statSync(target).mtimeMs;
		await clickMessageBoxButton('Yes');
		expect(await messageBoxText()).toBe(
			'The document is open under this name. To save it as ' +
				'ODF text document (.odt), choose another name.',
		);
		await clickMessageBoxButton('OK');

		await browser.native.pause(2000);
		expect(statSync(target).mtimeMs).toBe(before);
		expect(isDocx(target)).toBe(true);
		expect(await boundDocument()).toMatch(/\/y$/);
	});

	it('refuses a link to the open file in another format', async () => {
		// Another name for the open file is the open file: the bridge compares
		// the resolved paths, not the typed ones.
		const link = join(docsDir(), 'y-link');
		symlinkSync(join(docsDir(), 'y'), link);

		await showFormatCards();
		await clickFormatCard(browser.webEngine, browser.native, 'ODT');
		await fillAndAccept(browser.native, '/' + link);
		await clickMessageBoxButton('Yes');
		await clickMessageBoxButton('OK');

		expect(isDocx(link)).toBe(true);
		expect(await boundDocument()).toMatch(/\/y$/);
	});

	it('refuses a name in another format extension', async () => {
		// DOCX bytes under x.odt would need the package repair prompt to open
		// again, which the kit cannot show.
		await showFormatCards();
		await clickFormatCard(browser.webEngine, browser.native, 'DOCX');
		const target = join(docsDir(), 'w.odt');
		await fillAndAcceptSave(browser.native, target);
		await clickMessageBoxButton('OK');

		expect(existsSync(target)).toBe(false);
		expect(await boundDocument()).toMatch(/\/y$/);
	});

	it('refuses a name in an extension the engine knows', async () => {
		// Plain text is no card, but DOCX bytes under w.txt would open as
		// text. The engine lists every extension it has a filter for.
		await showFormatCards();
		await clickFormatCard(browser.webEngine, browser.native, 'DOCX');
		const target = join(docsDir(), 'w.txt');
		await fillAndAcceptSave(browser.native, target);
		await clickMessageBoxButton('OK');

		expect(existsSync(target)).toBe(false);
		expect(await boundDocument()).toMatch(/\/y$/);
	});

	it('keeps a dot that names no format', async () => {
		await showFormatCards();
		await clickFormatCard(browser.webEngine, browser.native, 'DOCX');
		const target = join(docsDir(), 'v.final');
		await fillAndAcceptSave(browser.native, target);
		await waitForRebind('v.final');
		expect(isDocx(target)).toBe(true);
	});

	it('keeps a hash in the name', async () => {
		// The saveas URL is built from the path, so the hash starts no
		// fragment and the file gets the whole name.
		await showFormatCards();
		await clickFormatCard(browser.webEngine, browser.native, 'DOCX');
		const name = 'u #1.docx';
		const target = join(docsDir(), name);
		await fillAndAcceptSave(browser.native, target);
		await waitForRebind(name);
		expect(isDocx(target)).toBe(true);
	});

	it('turns the first save of a template-born document into a Save As', async () => {
		copyFileSync(join(docsDir(), 'simple.odt'), join(docsDir(), TEMPLATE_NAME));
		await openFixture(browser.webEngine, browser.native, TEMPLATE_NAME);
		await makeModified();

		await browser.webEngine.keys(['Control', 's']);
		// The template's format, ott, is no card, so the menu order stays.
		expect(await waitForFormatCards(browser.webEngine)).toEqual([
			'ODT',
			'RTF',
			'DOCX',
			'DOC',
		]);
		expect(await savingShown()).toBe(false);

		// Cancel leaves the document as it was, and the next save asks again.
		await clickFormatCard(browser.webEngine, browser.native, 'DOCX');
		await cancelSaveDialog();
		await hideFormatCards();
		expect(await isModified()).toBe(true);
		expect(await savingShown()).toBe(false);

		await browser.webEngine.keys(['Control', 's']);
		await waitForFormatCards(browser.webEngine);
		const proposed = await clickFormatCard(
			browser.webEngine,
			browser.native,
			'DOCX',
		);
		expect(proposed).toBe('save-as-template.docx');

		const target = join(docsDir(), 'z.docx');
		await fillAndAcceptSave(browser.native, target);
		await waitForRebind('z.docx');
		expect(isDocx(target)).toBe(true);
	});
});
