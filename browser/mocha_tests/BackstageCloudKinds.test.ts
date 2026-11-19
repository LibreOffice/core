/* -*- js-indent-level: 8; fill-column: 100 -*- */
/*
 * Copyright the Collabora Online contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

describe('BackstageCloudKinds', function () {
	const globals = globalThis as any;

	function kinds(): string[] {
		return BackstageCloudKinds.list().map((entry) => entry.kind);
	}

	function images(element: HTMLElement): HTMLImageElement[] {
		return Array.from(element.querySelectorAll('img'));
	}

	const svgLogo = 'data:image/svg+xml;base64,PHN2Zy8+';
	const darkLogo = 'data:image/png;base64,iVBORw0KGgo=';
	let storage: MemoryStorage;
	let originalStorage: PropertyDescriptor;

	function cacheList(providers: object[]): void {
		storage.setItem(
			'coda.cloudProviderList',
			JSON.stringify({
				kind: 'cloudproviders',
				providers: providers,
			}),
		);
	}

	function provider(kind: string, extra?: object): object {
		return Object.assign(
			{ kind: kind, label: kind + ' label', logo: svgLogo },
			extra,
		);
	}

	before(function () {
		originalStorage = Object.getOwnPropertyDescriptor(globals, 'localStorage');
	});

	beforeEach(function () {
		delete globals.brandCloudProviders;
		(CloudProviderList as any).builtInList = null;
		BackstageCloudKinds.replaceProviderFiles([], []);
		storage = new MemoryStorage();
		Object.defineProperty(globals, 'localStorage', {
			value: storage,
			configurable: true,
			writable: true,
		});
	});

	after(function () {
		delete globals.brandCloudProviders;
		BackstageCloudKinds.replaceProviderFiles([], []);
		if (originalStorage)
			Object.defineProperty(globals, 'localStorage', originalStorage);
		else delete globals.localStorage;
	});

	it('offers only Other when no list was downloaded', function () {
		nodeassert.deepStrictEqual(kinds(), ['other']);
		nodeassert.strictEqual(BackstageCloudKinds.defaultKind(), 'other');
		nodeassert.strictEqual(BackstageCloudKinds.isBranded(), false);
	});

	it('knows the list once one is downloaded or a branding declares one', function () {
		nodeassert.strictEqual(BackstageCloudKinds.isListKnown(), false);

		cacheList([provider('nextcloud')]);
		nodeassert.strictEqual(BackstageCloudKinds.isListKnown(), true);

		storage.clear();
		globals.brandCloudProviders = [];
		nodeassert.strictEqual(BackstageCloudKinds.isListKnown(), true);
	});

	it('lists the downloaded providers, then Other', function () {
		cacheList([provider('nextcloud'), provider('seafile')]);
		nodeassert.deepStrictEqual(kinds(), ['nextcloud', 'seafile', 'other']);
		nodeassert.strictEqual(
			BackstageCloudKinds.label('seafile'),
			'seafile label',
		);

		const icon = BackstageCloudKinds.icon('seafile', 'x');
		nodeassert.strictEqual(icon.className, 'x backstage-cloud-icon has-logo');
		const logos = images(icon);
		nodeassert.strictEqual(logos.length, 1);
		nodeassert.strictEqual(logos[0].getAttribute('src'), svgLogo);
		nodeassert.strictEqual(logos[0].getAttribute('alt'), '');
	});

	it('draws a second logo for the dark theme', function () {
		cacheList([provider('owncloud', { logoDark: darkLogo })]);
		const logos = images(BackstageCloudKinds.icon('owncloud', 'x'));
		nodeassert.strictEqual(logos.length, 2);
		nodeassert.strictEqual(logos[1].getAttribute('src'), darkLogo);
		nodeassert.ok(logos[1].classList.contains('backstage-cloud-logo-dark'));
	});

	it('does not download a list when a branding declares one', async function () {
		globals.brandCloudProviders = [{ kind: 'acme' }];
		const originalFetch = globals.fetch;
		let calls = 0;
		globals.fetch = () => {
			calls++;
			return Promise.reject(new Error('unexpected'));
		};
		try {
			nodeassert.strictEqual(await BackstageCloudKinds.refreshList(), false);
		} finally {
			globals.fetch = originalFetch;
		}
		nodeassert.strictEqual(calls, 0);
	});

	it('draws a provider that is no longer listed with the generic icon', function () {
		const icon = BackstageCloudKinds.icon('gone', 'x');
		nodeassert.strictEqual(icon.className, 'x backstage-cloud-icon');
		nodeassert.strictEqual(images(icon).length, 0);
	});

	it('offers the branding list instead of the downloaded one', function () {
		globals.brandCloudProviders = [{ kind: 'acme' }];
		nodeassert.deepStrictEqual(kinds(), ['acme', 'other']);
		nodeassert.strictEqual(BackstageCloudKinds.isBranded(), true);

		const icon = BackstageCloudKinds.icon('acme', 'x');
		nodeassert.ok(icon.classList.contains('backstage-cloud-icon-acme'));
		nodeassert.ok(icon.classList.contains('backstage-cloud-brand-icon'));
		nodeassert.strictEqual(images(icon).length, 0);
	});

	function providerFileText(extra: object): string {
		return JSON.stringify({ kind: 'cloudproviders', ...extra });
	}

	function fileEntry(accountId: string, providers: object[]): object {
		return {
			account: accountId,
			text: providerFileText({ providers: providers }),
		};
	}

	function logosOf(element: HTMLElement): string[] {
		return images(element).map((image) => image.getAttribute('src'));
	}

	// The warnings that action logs.
	function warningsOf(action: () => void): string[] {
		const originalWarn = app.console.warn;
		const warnings: string[] = [];
		app.console.warn = (...args: any[]) => {
			warnings.push(args.join(' '));
		};
		try {
			action();
		} finally {
			app.console.warn = originalWarn;
		}
		return warnings;
	}

	it('adds the providers of a provider file after the downloaded list', function () {
		cacheList([provider('nextcloud')]);
		BackstageCloudKinds.replaceProviderFiles(
			[fileEntry('nextcloud-1', [provider('ourcloud')])],
			['nextcloud-1'],
		);
		nodeassert.deepStrictEqual(kinds(), ['nextcloud', 'ourcloud', 'other']);
	});

	it('keeps the listed provider when a provider file names the same kind', function () {
		cacheList([provider('nextcloud')]);
		BackstageCloudKinds.replaceProviderFiles(
			[
				fileEntry('nextcloud-1', [
					provider('nextcloud', { label: 'Imitation' }),
				]),
			],
			['nextcloud-1'],
		);
		nodeassert.deepStrictEqual(kinds(), ['nextcloud', 'other']);
		nodeassert.notStrictEqual(
			BackstageCloudKinds.label('nextcloud'),
			'Imitation',
		);
	});

	it('adds the providers of several files in the order of the accounts', function () {
		BackstageCloudKinds.replaceProviderFiles(
			[
				fileEntry('b-2', [
					provider('ourcloud', { label: 'Second' }),
					provider('y'),
				]),
				fileEntry('a-1', [
					provider('ourcloud', { label: 'First' }),
					provider('x'),
				]),
			],
			['a-1', 'b-2'],
		);
		nodeassert.deepStrictEqual(kinds(), ['ourcloud', 'x', 'y', 'other']);
		nodeassert.strictEqual(BackstageCloudKinds.label('ourcloud'), 'First');
	});

	it('leaves a branding list as it is', function () {
		globals.brandCloudProviders = [{ kind: 'acme', label: 'Acme' }];
		BackstageCloudKinds.replaceProviderFiles(
			[fileEntry('acme-1', [provider('ourcloud')])],
			['acme-1'],
		);
		nodeassert.deepStrictEqual(kinds(), ['acme', 'other']);
	});

	it('draws the server logo on the accounts of that server only', function () {
		cacheList([provider('nextcloud')]);
		BackstageCloudKinds.replaceProviderFiles(
			[
				{
					account: 'nextcloud-1',
					text: providerFileText({
						server: { logo: svgLogo, logoDark: darkLogo },
					}),
				},
			],
			['nextcloud-1', 'nextcloud-2'],
		);

		const serverIcon = BackstageCloudKinds.accountIcon(
			'nextcloud-1',
			'nextcloud',
			'tile',
		);
		nodeassert.deepStrictEqual(logosOf(serverIcon), [svgLogo, darkLogo]);
		for (const name of ['tile', 'backstage-cloud-icon', 'has-logo'])
			nodeassert.ok(serverIcon.classList.contains(name), name);
		nodeassert.ok(
			images(serverIcon)[1].classList.contains('backstage-cloud-logo-dark'),
		);

		nodeassert.deepStrictEqual(
			logosOf(
				BackstageCloudKinds.accountIcon('nextcloud-2', 'nextcloud', 'tile'),
			),
			logosOf(BackstageCloudKinds.icon('nextcloud', 'tile')),
		);
	});

	it('draws the server logo in the remove confirmation of an account of that server', function () {
		cacheList([provider('nextcloud')]);
		BackstageCloudKinds.replaceProviderFiles(
			[
				{
					account: 'nextcloud-1',
					text: providerFileText({ server: { logo: darkLogo } }),
				},
			],
			['nextcloud-1', 'nextcloud-2'],
		);
		const confirmationLogos = (accountId: string) =>
			logosOf(
				BackstageTemplates.removeConfirmDialog({
					accountId: accountId,
					typeName: 'Nextcloud',
					kind: 'nextcloud',
					userName: 'Ann',
					onCancel: () => {},
					onConfirm: () => {},
				}).querySelector('.backstage-modal-provider-row-icon'),
			);

		nodeassert.deepStrictEqual(confirmationLogos('nextcloud-1'), [darkLogo]);
		nodeassert.deepStrictEqual(confirmationLogos('nextcloud-2'), [svgLogo]);
	});

	it('draws the server logo in a branded build without the branding classes', function () {
		globals.brandCloudProviders = [{ kind: 'acme' }];
		BackstageCloudKinds.replaceProviderFiles(
			[
				{
					account: 'acme-1',
					text: providerFileText({ server: { logo: svgLogo } }),
				},
			],
			['acme-1'],
		);
		const icon = BackstageCloudKinds.accountIcon('acme-1', 'acme', 'tile');
		nodeassert.ok(icon.classList.contains('has-logo'));
		nodeassert.ok(!icon.classList.contains('backstage-cloud-brand-icon'));
	});

	it('ignores the file of an account that no longer exists', function () {
		BackstageCloudKinds.replaceProviderFiles(
			[
				{
					account: 'gone-1',
					text: providerFileText({
						server: { logo: svgLogo },
						providers: [provider('ourcloud')],
					}),
				},
			],
			[],
		);
		nodeassert.deepStrictEqual(kinds(), ['other']);
		nodeassert.strictEqual(
			images(BackstageCloudKinds.accountIcon('gone-1', 'other', 'tile')).length,
			0,
		);
	});

	it('ignores a reply that is not a list of files', function () {
		const warnings = warningsOf(() => {
			for (const reply of [
				undefined,
				'x',
				[null, { account: 'a-1' }, { account: 7, text: '' }],
			]) {
				BackstageCloudKinds.replaceProviderFiles(reply, ['a-1']);
				nodeassert.deepStrictEqual(kinds(), ['other']);
			}
		});
		nodeassert.deepStrictEqual(warnings, []);
	});

	it('logs one warning for a provider file that it cannot read', function () {
		const warnings = warningsOf(() => {
			BackstageCloudKinds.replaceProviderFiles(
				[
					{ account: 'a-1', text: '{' },
					fileEntry('b-2', [provider('ourcloud')]),
				],
				['a-1', 'b-2'],
			);
		});
		nodeassert.strictEqual(warnings.length, 1);
		nodeassert.ok(warnings[0].indexOf('account a-1') >= 0, warnings[0]);
		nodeassert.deepStrictEqual(kinds(), ['ourcloud', 'other']);
	});

	it('logs a warning when a provider file names a kind that the list already has', function () {
		cacheList([provider('nextcloud')]);
		const warnings = warningsOf(() => {
			BackstageCloudKinds.replaceProviderFiles(
				[
					fileEntry('nextcloud-1', [
						provider('nextcloud', { label: 'Imitation' }),
						provider('ourcloud'),
					]),
				],
				['nextcloud-1'],
			);
		});
		nodeassert.strictEqual(warnings.length, 1);
		nodeassert.ok(warnings[0].indexOf('account nextcloud-1') >= 0, warnings[0]);
		nodeassert.ok(warnings[0].indexOf('kind nextcloud') >= 0, warnings[0]);
	});

	it('logs no warning about a listed kind when a branding declares the list', function () {
		cacheList([provider('nextcloud')]);
		globals.brandCloudProviders = [{ kind: 'acme', label: 'Acme' }];
		const warnings = warningsOf(() => {
			BackstageCloudKinds.replaceProviderFiles(
				[
					fileEntry('nextcloud-1', [
						provider('nextcloud', { label: 'Imitation' }),
					]),
				],
				['nextcloud-1'],
			);
		});
		nodeassert.deepStrictEqual(warnings, []);
	});

	it('logs a warning when a second provider file changes an added provider', function () {
		const warnings = warningsOf(() => {
			BackstageCloudKinds.replaceProviderFiles(
				[
					fileEntry('a-1', [provider('ourcloud', { label: 'First' })]),
					fileEntry('b-2', [provider('ourcloud', { label: 'Second' })]),
				],
				['a-1', 'b-2'],
			);
		});
		nodeassert.strictEqual(warnings.length, 1);
		nodeassert.ok(warnings[0].indexOf('account b-2') >= 0, warnings[0]);
		nodeassert.ok(warnings[0].indexOf('kind ourcloud') >= 0, warnings[0]);
	});

	it('logs no warning when two accounts of one server add the same provider', function () {
		const warnings = warningsOf(() => {
			BackstageCloudKinds.replaceProviderFiles(
				[
					fileEntry('a-1', [provider('ourcloud')]),
					fileEntry('a-2', [provider('ourcloud')]),
				],
				['a-1', 'a-2'],
			);
		});
		nodeassert.deepStrictEqual(warnings, []);
		nodeassert.deepStrictEqual(kinds(), ['ourcloud', 'other']);
	});

	it('logs the warning when a downloaded list brings the kind of an added provider', async function () {
		const originalFetch = globals.fetch;
		globals.fetch = () =>
			Promise.resolve({
				ok: true,
				status: 200,
				text: () =>
					Promise.resolve(
						providerFileText({ providers: [provider('nextcloud')] }),
					),
			});
		const originalWarn = app.console.warn;
		const warnings: string[] = [];
		app.console.warn = (...args: any[]) => {
			warnings.push(args.join(' '));
		};
		try {
			BackstageCloudKinds.replaceProviderFiles(
				[
					fileEntry('nextcloud-1', [
						provider('nextcloud', { label: 'Imitation' }),
					]),
				],
				['nextcloud-1'],
			);
			nodeassert.deepStrictEqual(warnings, []);
			nodeassert.strictEqual(await BackstageCloudKinds.refreshList(), true);
		} finally {
			globals.fetch = originalFetch;
			app.console.warn = originalWarn;
		}
		nodeassert.strictEqual(warnings.length, 1);
		nodeassert.ok(warnings[0].indexOf('account nextcloud-1') >= 0, warnings[0]);
		nodeassert.ok(warnings[0].indexOf('kind nextcloud') >= 0, warnings[0]);
	});

	it('shows an account as Other when the file that added its kind is gone', function () {
		BackstageCloudKinds.replaceProviderFiles(
			[fileEntry('a-1', [provider('ourcloud')])],
			['a-1'],
		);
		nodeassert.strictEqual(
			BackstageCloudKinds.offeredKind('ourcloud'),
			'ourcloud',
		);
		BackstageCloudKinds.replaceProviderFiles([], []);
		nodeassert.strictEqual(
			BackstageCloudKinds.offeredKind('ourcloud'),
			'other',
		);
	});

	it('downloads the list when a provider file adds providers', async function () {
		const originalFetch = globals.fetch;
		let calls = 0;
		globals.fetch = () => {
			calls++;
			return Promise.reject(new Error('offline'));
		};
		const originalWarn = app.console.warn;
		app.console.warn = () => {};
		try {
			BackstageCloudKinds.replaceProviderFiles(
				[fileEntry('a-1', [provider('ourcloud')])],
				['a-1'],
			);
			await BackstageCloudKinds.refreshList();
			nodeassert.strictEqual(calls, 1);
		} finally {
			globals.fetch = originalFetch;
			app.console.warn = originalWarn;
		}
	});
});
