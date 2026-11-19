/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

// The app keeps the cloud provider file of each cloud account on disk. It
// gives the stored text to its own pages, and it removes the stored files of
// an account when a page asks and no window of the account is open.

import { existsSync, mkdirSync, rmSync, writeFileSync } from 'fs';
import { dirname, join } from 'path';
import * as draft from '../lib/draft.js';

const accountId = 'nextcloud-1';
const fileName = 'providers.json';
const providerFileText =
	'{"kind":"cloudproviders","server":{"logo":"data:image/png;base64,iVBORw0KGgo="}}';

function accountFolder(): string {
	return join(
		dirname(process.env.CODA_TEST_RECENTS_FILE!),
		'accounts',
		accountId,
	);
}

function presetsFolder(): string {
	return join(accountFolder(), 'presets');
}

// What the app answers about the account of this test.
async function storedProviderFiles(): Promise<unknown[]> {
	const reply = await browser.webEngine.execute(() =>
		(window as any).postMobileCall('GETACCOUNTCLOUDPROVIDERS'),
	);
	return (reply as any[]).filter((entry) => entry.account === accountId);
}

describe('Provider files of cloud accounts', () => {
	before(async () => {
		// The window of the Start page has a tab strip page too, and the
		// session can begin there.
		await draft.switchToAnyDocumentPage(browser.webEngine);
		await browser.webEngine.waitForCondition(
			() => (window as any).bridgeReady === true,
			{ timeout: 15000, timeoutMsg: 'The page cannot call the app' },
		);
	});

	beforeEach(() => {
		// The store keeps each file in a folder of the same name.
		const folder = join(presetsFolder(), 'shared', 'cloudproviders', fileName);
		mkdirSync(folder, { recursive: true });
		writeFileSync(join(folder, fileName), providerFileText);
	});

	after(() => {
		rmSync(accountFolder(), { recursive: true, force: true });
	});

	it('gives a page the stored provider file of an account', async () => {
		expect(await storedProviderFiles()).toEqual([
			{ account: accountId, text: providerFileText },
		]);
	});

	it('removes the stored files of an account with no open window when a page asks', async () => {
		const answer = await browser.webEngine.execute(
			(id: string) =>
				(window as any).postMobileCall('CLEARACCOUNTPRESETS account=' + id),
			accountId,
		);
		expect(answer).not.toEqual('refused');
		await browser.webEngine.waitUntil(
			async () => !existsSync(presetsFolder()),
			{
				timeout: 10000,
				timeoutMsg: 'the stored files of the account are still on disk',
			},
		);
		expect(await storedProviderFiles()).toEqual([]);
	});
});
