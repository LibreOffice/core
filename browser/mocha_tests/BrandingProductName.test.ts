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

// coolwsd gives the page the product name and URL of user_interface.brandProductName and
// brandProductURL in coolwsd.xml, and global.js sets them before the branding script of the
// theme runs. Each theme script gives its own name and URL only when none is set yet.

describe('the product name of a branding theme', function () {
	const fs = require('fs');
	const path = require('path');
	const jsdom = require('jsdom');

	const themes: { [script: string]: [string, string] } = {
		'CODE/branding.js': [
			'Collabora Office Development Edition (CODE)',
			'https://www.collaboraoffice.com/code/',
		],
		'collabora-online-brand/branding.js': [
			'Collabora Office',
			'https://www.collaboraoffice.com/',
		],
		'nextcloud/branding.js': [
			'Nextcloud Office',
			'https://nextcloud.com/office',
		],
	};

	// The product name and URL after the theme script ran in a fresh page, which setPage first
	// prepares as global.js would.
	function runTheme(
		script: string,
		setPage: (pageWindow: any) => void,
	): [string, string] {
		const file = path.join(__dirname, '..', '..', 'branding', 'themes', script);
		const pageWindow = new jsdom.JSDOM('', { runScripts: 'outside-only' })
			.window;
		setPage(pageWindow);
		pageWindow.eval(fs.readFileSync(file, 'utf8'));
		const result: [string, string] = [
			pageWindow.brandProductName,
			pageWindow.brandProductURL,
		];
		pageWindow.close();
		return result;
	}

	for (const script of Object.keys(themes)) {
		it(script + ' keeps the name and the URL from coolwsd.xml', function () {
			const result = runTheme(script, (pageWindow) => {
				pageWindow.brandProductName = 'Example Office';
				pageWindow.brandProductURL = 'https://office.example.org/';
			});
			nodeassert.deepStrictEqual(result, [
				'Example Office',
				'https://office.example.org/',
			]);
		});

		it(
			script + ' gives its own name and URL when coolwsd.xml sets none',
			function () {
				nodeassert.deepStrictEqual(
					runTheme(script, () => {}),
					themes[script],
				);
			},
		);
	}
});
