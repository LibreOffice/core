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

describe('Renaming the document', function () {
	let savedWopiSrc: any;
	let savedCollab: any;
	let loadingBarShown: boolean;
	let names: string[];
	let posted: any[];
	let map: any;
	let socket: any;

	beforeEach(function () {
		savedWopiSrc = (window as any).wopiSrc;
		savedCollab = (window as any).collab;
		(window as any).collab = { isLocalEdit: () => false };
		loadingBarShown = false;
		names = [];
		posted = [];
		map = {
			options: { doc: 'http://host/files/1', wopiSrc: 'http://host/files/1' },
			fire: (name: string, args: any) => {
				if (name === 'postMessage') posted.push(args);
			},
			hideBusy: () => {},
			uiManager: {
				documentNameInput: {
					showLoadingAnimation: () => {
						loadingBarShown = true;
					},
				},
			},
			wopi: {
				BaseFileName: 'old name.odt',
				onRenameFile: (name: string) => names.push(name),
			},
		};
		socket = new Socket(map);
	});

	afterEach(function () {
		(window as any).wopiSrc = savedWopiSrc;
		(window as any).collab = savedCollab;
	});

	function receive(message: string): void {
		socket._renameOrSaveAsCallback(message, socket.parseServerCmd(message));
	}

	function checkUserAndHostAreTold(): void {
		nodeassert.strictEqual(loadingBarShown, true);
		nodeassert.deepStrictEqual(names, ['new name.odt']);
		nodeassert.deepStrictEqual(posted, [
			{ msgId: 'File_Rename', args: { NewName: 'new%20name' } },
		]);
	}

	it('shows the loading bar and tells the host when the host answers with a name only', function () {
		receive('renamefile: filename=new%20name url=');

		checkUserAndHostAreTold();
		nodeassert.strictEqual(map.options.doc, 'http://host/files/1');
		nodeassert.strictEqual(map.options.wopiSrc, 'http://host/files/1');
	});

	it('also moves to the new address when the host answers with a name and a Url', function () {
		receive('renamefile: filename=new%20name url=http://host/files/2');

		checkUserAndHostAreTold();
		nodeassert.strictEqual(map.options.doc, 'http://host/files/2');
		nodeassert.strictEqual(map.options.wopiSrc, 'http://host/files/2');
	});

	it('keeps the extension of the document in a new name that has another dot', function () {
		receive('renamefile: filename=report%20v1.2 url=');

		nodeassert.deepStrictEqual(names, ['report v1.2.odt']);
	});

	it('takes a new name that already has the extension as it is', function () {
		receive('renamefile: filename=new%20name.odt url=');

		nodeassert.deepStrictEqual(names, ['new name.odt']);
	});

	it('takes the new name as it is when the document has no extension', function () {
		map.wopi.BaseFileName = 'README';
		receive('renamefile: filename=NOTES url=');

		nodeassert.deepStrictEqual(names, ['NOTES']);
	});

	it('shows the loading bar and announces no name when the host answers without one', function () {
		receive('renamefile: filename= url=');

		nodeassert.strictEqual(loadingBarShown, true);
		nodeassert.deepStrictEqual(names, []);
		nodeassert.deepStrictEqual(posted, []);
	});
});
