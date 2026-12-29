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

describe('Backstage provider files', function () {
	const logo = 'data:image/png;base64,iVBORw0KGgo=';
	const account = {
		id: 'nextcloud-1',
		kind: 'nextcloud',
		name: 'Work',
		url: 'https://cloud.example.com',
	};
	const getFilesCall = 'GETACCOUNTCLOUDPROVIDERS';
	const clearFilesCall = 'CLEARACCOUNTPRESETS account=' + account.id;

	let page: DocumentPage;
	let view: any;
	// What the page asked the app, and what it told the app without waiting for an answer.
	let calls: string[];
	let messages: string[];
	// The answer of the app to a call, by the first word of the call. Any other call gets an
	// empty list.
	let answers: Record<string, () => unknown>;
	let originalCall: unknown;
	let originalMessage: unknown;
	let originalDebug: unknown;

	before(async function () {
		this.timeout(60000);
		page = await openDocumentPage(this, 'text');
		originalCall = page.window.postMobileCall;
		originalMessage = page.window.postMobileMessage;
		originalDebug = page.window.postMobileDebug;
	});

	after(function () {
		if (!page) return;
		page.window.postMobileCall = originalCall;
		page.window.postMobileMessage = originalMessage;
		page.window.postMobileDebug = originalDebug;
		page.close();
	});

	beforeEach(function () {
		calls = [];
		messages = [];
		answers = {};
		page.window.ThisIsTheQtApp = true;
		page.window.codaRemotePage = false;
		page.window.postMobileCall = (message: string) => {
			calls.push(message);
			const answer = answers[message.split(' ')[0]];
			return Promise.resolve(answer ? answer() : []);
		};
		page.window.postMobileMessage = (message: string) => {
			messages.push(message);
		};
		// In the app the page hands each socket message to the log of the app.
		page.window.postMobileDebug = () => {};
		page.window.localStorage.clear();
		page.window.localStorage.setItem(
			'coda.cloudProviders',
			JSON.stringify([account]),
		);
	});

	afterEach(function () {
		if (view) {
			view.hide();
			page.window.document.removeEventListener('keydown', view.boundOnKeyDown);
			page.window.document.removeEventListener(
				'keydown',
				view.boundOnCloseKeyDown,
				true,
			);
			view.container.remove();
			view = null;
		}
		page.window.ThisIsTheQtApp = false;
		page.window.localStorage.clear();
		nodeassert.deepEqual(page.errors, []);
	});

	function createBackstage(): void {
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
	}

	// The reply of the app when the server of the account shares the given provider file.
	function replyWithFile(file: object): object[] {
		return [
			{
				account: account.id,
				text: JSON.stringify({ kind: 'cloudproviders', ...file }),
			},
		];
	}

	function timesAsked(call: string): number {
		return calls.filter((sent) => sent === call).length;
	}

	function activeTab(): string {
		return Array.from(
			view.container.querySelectorAll('.backstage-sidebar-item.active'),
		)
			.map((tab: any) => tab.id)
			.join(' ');
	}

	function accountTile(): HTMLElement | null {
		return view.container.querySelector(
			'.backstage-open-tile.is-cloud-provider',
		);
	}

	function logosIn(element: Element): string[] {
		return Array.from(element.querySelectorAll('img')).map((image) =>
			image.getAttribute('src'),
		);
	}

	// The logos that the tile of the account draws.
	function tileLogos(): string[] {
		const tile = accountTile();
		return tile ? logosIn(tile) : [];
	}

	// The logos of each kind that the Add new account dialog offers.
	function offeredLogos(): Map<string, string[]> {
		view.container.querySelector('.backstage-open-add-cloud-button').click();
		const options: Element[] = Array.from(
			view.container.querySelectorAll('.backstage-modal-dropdown-option'),
		);
		view.container.querySelector('.backstage-modal-cancel').click();
		return new Map(
			options.map((option) => [
				option.getAttribute('data-value'),
				logosIn(option),
			]),
		);
	}

	async function showOpenView(): Promise<void> {
		view.show();
		await page.waitFor(() => activeTab() === 'backstage-home', 'the Home view');
		view.container.querySelector('#backstage-open').click();
		await page.waitFor(() => accountTile(), 'the tile of the account');
	}

	// Opens the Edit account dialog of the account and returns its form.
	function editAccount(): HTMLFormElement {
		(
			accountTile().querySelector('.backstage-open-tile-edit') as HTMLElement
		).click();
		return view.container.querySelector('.backstage-modal-form');
	}

	function saveAccount(form: HTMLFormElement, url: string, name: string): void {
		const inputs = form.querySelectorAll('input.backstage-modal-input');
		(inputs[0] as HTMLInputElement).value = url;
		(inputs[1] as HTMLInputElement).value = name;
		(form.querySelector('button[type="submit"]') as HTMLElement).click();
	}

	function clearCalls(): string[] {
		return calls.filter((sent) => sent.startsWith('CLEARACCOUNTPRESETS'));
	}

	async function editDialogClosed(): Promise<void> {
		await page.waitFor(
			() => !view.container.querySelector('.backstage-modal-form'),
			'the Edit account dialog to close',
		);
	}

	// A promise that the test resolves when it chooses.
	function pendingAnswer(): { promise: Promise<unknown>; arrive: () => void } {
		let arrive: () => void;
		const promise = new Promise((resolve) => {
			arrive = () => resolve([]);
		});
		return { promise, arrive };
	}

	function nextTask(): Promise<void> {
		return new Promise((resolve) => setTimeout(resolve, 0));
	}

	it('asks the app for the provider files each time the backstage opens', function () {
		createBackstage();
		const askedBefore = timesAsked(getFilesCall);
		view.show();
		nodeassert.strictEqual(timesAsked(getFilesCall), askedBefore + 1);
		view.hide();
		view.show();
		nodeassert.strictEqual(timesAsked(getFilesCall), askedBefore + 2);
	});

	it('draws the server logo on the tile of the account', async function () {
		answers[getFilesCall] = () => replyWithFile({ server: { logo: logo } });
		createBackstage();
		await showOpenView();
		await page.waitFor(() => tileLogos().includes(logo), 'the server logo');
		nodeassert.deepStrictEqual(tileLogos(), [logo]);
	});

	it('shows a file that arrived since the backstage opened when the Open view opens', async function () {
		createBackstage();
		view.show();
		await page.waitFor(() => activeTab() === 'backstage-home', 'the Home view');
		answers[getFilesCall] = () => replyWithFile({ server: { logo: logo } });
		view.container.querySelector('#backstage-open').click();
		await page.waitFor(() => tileLogos().includes(logo), 'the server logo');
		nodeassert.deepStrictEqual(tileLogos(), [logo]);
	});

	it('shows a file that arrived while the Open view is shown when the app says the files changed', async function () {
		createBackstage();
		await showOpenView();
		await nextTask();
		answers[getFilesCall] = () => replyWithFile({ server: { logo: logo } });
		view.onProviderFilesChanged();
		await page.waitFor(() => tileLogos().includes(logo), 'the server logo');
		nodeassert.deepStrictEqual(tileLogos(), [logo]);
	});

	it('leaves the files alone when the app says the files changed on another view', async function () {
		createBackstage();
		view.show();
		await page.waitFor(() => activeTab() === 'backstage-home', 'the Home view');
		const askedBefore = timesAsked(getFilesCall);
		view.onProviderFilesChanged();
		await nextTask();
		nodeassert.strictEqual(timesAsked(getFilesCall), askedBefore);
		nodeassert.strictEqual(activeTab(), 'backstage-home');
	});

	it('draws the icon of the kind when the app cannot read the files', async function () {
		answers[getFilesCall] = () => Promise.reject(new Error('no answer'));
		createBackstage();
		await showOpenView();
		await nextTask();
		nodeassert.deepStrictEqual(tileLogos(), offeredLogos().get(account.kind));
	});

	it('shows Home when the backstage opens again after it was left on Open', async function () {
		createBackstage();
		await showOpenView();
		view.hide();

		const files = pendingAnswer();
		const templates = pendingAnswer();
		answers[getFilesCall] = () => files.promise;
		answers['GETUSERTEMPLATES'] = () => templates.promise;
		view.show();
		files.arrive();
		await nextTask();
		templates.arrive();
		await page.waitFor(() => activeTab() === 'backstage-home', 'the Home view');
	});

	it('forgets the files of an account when its address changes', async function () {
		answers[getFilesCall] = () => replyWithFile({ server: { logo: logo } });
		createBackstage();
		await showOpenView();
		await page.waitFor(() => tileLogos().includes(logo), 'the server logo');

		saveAccount(editAccount(), 'https://other.example.com', account.name);
		await editDialogClosed();
		nodeassert.deepStrictEqual(clearCalls(), [clearFilesCall]);
		nodeassert.notDeepStrictEqual(tileLogos(), [logo]);
	});

	it('keeps the address and the files of an account that still has open documents', async function () {
		answers[getFilesCall] = () => replyWithFile({ server: { logo: logo } });
		answers['CLEARACCOUNTPRESETS'] = () => 'refused';
		createBackstage();
		await showOpenView();
		await page.waitFor(() => tileLogos().includes(logo), 'the server logo');

		saveAccount(editAccount(), 'https://other.example.com', account.name);
		await page.waitFor(
			() => !!view.container.querySelector('#backstage-account-in-use-title'),
			'the Account in use message',
		);
		nodeassert.ok(view.container.querySelector('.backstage-modal-form'));
		nodeassert.deepStrictEqual(
			JSON.parse(page.window.localStorage.getItem('coda.cloudProviders')),
			[account],
		);
		nodeassert.deepStrictEqual(tileLogos(), [logo]);
	});

	it('keeps the files of an account when only its name changes', async function () {
		answers[getFilesCall] = () => replyWithFile({ server: { logo: logo } });
		createBackstage();
		await showOpenView();
		await page.waitFor(() => tileLogos().includes(logo), 'the server logo');

		saveAccount(editAccount(), account.url, 'Office');
		await editDialogClosed();
		nodeassert.deepStrictEqual(clearCalls(), []);
		nodeassert.deepStrictEqual(tileLogos(), [logo]);
	});

	it('stops offering the providers of an account that the user removes', async function () {
		answers[getFilesCall] = () =>
			replyWithFile({
				providers: [{ kind: 'ourcloud', label: 'Our cloud', logo: logo }],
			});
		answers['removecloudaccount'] = () => 'removed';
		createBackstage();
		await showOpenView();
		await page.waitFor(
			() => offeredLogos().has('ourcloud'),
			'the provider that the file adds',
		);

		const form = editAccount();
		(form.querySelector('.button-danger-outline') as HTMLElement).click();
		const confirm = view.container.querySelectorAll('.button-danger');
		(confirm[confirm.length - 1] as HTMLElement).click();
		await page.waitFor(() => !accountTile(), 'the tile to leave');
		const offered = Array.from(offeredLogos().keys());
		nodeassert.ok(!offered.includes('ourcloud'), offered.join());
	});

	it('does not ask for the files in a browser', async function () {
		page.window.ThisIsTheQtApp = false;
		createBackstage();
		view.show();
		view.container.querySelector('#backstage-open').click();
		await page.waitFor(() => accountTile(), 'the tile of the account');
		saveAccount(editAccount(), 'https://other.example.com', account.name);
		await editDialogClosed();
		nodeassert.strictEqual(timesAsked(getFilesCall), 0);
		nodeassert.deepStrictEqual(clearCalls(), []);
	});

	it('offers only what the editor frame of an account window may do', async function () {
		page.window.codaRemotePage = true;
		createBackstage();
		for (const tab of ['home', 'new'] as const) {
			view.show(tab);
			nodeassert.strictEqual(activeTab(), 'backstage-open');
			view.hide();
		}
		nodeassert.strictEqual(
			view.container.querySelector('#backstage-home'),
			null,
		);
		nodeassert.strictEqual(
			view.container.querySelector('#backstage-new'),
			null,
		);
		nodeassert.strictEqual(accountTile(), null);
		nodeassert.strictEqual(
			view.container.querySelector('.backstage-open-add-cloud-button'),
			null,
		);
		nodeassert.deepStrictEqual(calls, []);
	});
});
