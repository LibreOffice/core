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

describe('Collaboration notices in a document window', function () {
	let page: DocumentPage;

	before(async function () {
		this.timeout(60000);
		page = await openDocumentPage(this, 'text');
		// The user may edit, and has changed the document.
		page.serverSays('perm: edit');
		page.serverSays('statechanged: .uno:ModifiedStatus=true');
		await page.waitFor(() => page.map.isEditMode(), 'edit mode');
	});

	after(function () {
		page?.close();
	});

	afterEach(async function () {
		page.map.uiManager.closeAll();
		await page.waitFor(
			() => !page.window.document.getElementById('collab-choice-title'),
			'the notice to close',
		);
		nodeassert.deepEqual(page.errors, [], 'the page reported no errors');
	});

	// The notice on screen: its title, and the heading of each choice.
	async function noticeShown() {
		const document = page.window.document;
		await page.waitFor(
			() =>
				document.querySelector('[id$="-card"][data-coda-collab-card-wired]'),
			'the notice with its choices',
		);
		return {
			title: document.getElementById('collab-choice-title').textContent,
			choices: Array.from(
				document.querySelectorAll('[id$="-card-heading"]'),
			).map((heading: any) => heading.textContent),
		};
	}

	it('someone opening the document being edited is named, with a choice of how to go on', async function () {
		page.map._onCollabUserJoined('Robin');

		const notice = await noticeShown();
		nodeassert.equal(notice.title, 'Robin opened this document');
		nodeassert.deepEqual(notice.choices, [
			'Edit locally',
			'Collaborative editing',
		]);
	});

	it('choosing to edit together saves the local changes', async function () {
		page.map._onCollabUserJoined('Robin');
		await noticeShown();
		const sentBefore = page.sent.length;

		page.window.document.getElementById('start-collaborative-card').click();

		const saves = page.sent
			.slice(sentBefore)
			.filter((message) => message.startsWith('save '));
		nodeassert.equal(saves.length, 1);
	});

	it('someone whose view loads the document again is not named a second time', async function () {
		const forgetTimers: any[] = [];
		const pageSetTimeout = page.window.setTimeout;
		page.window.setTimeout = (callback: any, delay?: number) => {
			if (delay !== 30000)
				return pageSetTimeout.call(page.window, callback, delay);
			forgetTimers.push(callback);
			return 0;
		};
		try {
			page.window.collab.users = [{ id: 'kim' }];
			page.map._onCollabUserJoined('Kim', undefined, 'kim');
			nodeassert.equal(page.map.uiManager.isAnyDialogOpen(), true);
			const notice = await noticeShown();
			nodeassert.equal(notice.title, 'Kim opened this document');
			page.map.uiManager.closeAll();
			await page.waitFor(
				() => !page.window.document.getElementById('collab-choice-title'),
				'the first notice to close',
			);

			page.window.collab.users = [];
			page.map._onCollabUserLeft('kim');
			page.window.collab.users = [{ id: 'kim' }];
			page.map._onCollabUserJoined('Kim', undefined, 'kim');
			nodeassert.equal(forgetTimers.length, 1);
			forgetTimers[0]();
			page.map._onCollabUserJoined('Kim', undefined, 'kim');

			nodeassert.equal(page.map.uiManager.isAnyDialogOpen(), false);
		} finally {
			page.window.setTimeout = pageSetTimeout;
			page.window.collab.users = [];
		}
	});

	it('someone who comes back long after leaving is named again', async function () {
		const forgetTimers: any[] = [];
		const pageSetTimeout = page.window.setTimeout;
		page.window.setTimeout = (callback: any, delay?: number) => {
			if (delay !== 30000)
				return pageSetTimeout.call(page.window, callback, delay);
			forgetTimers.push(callback);
			return 0;
		};
		try {
			page.window.collab.users = [{ id: 'lee' }];
			page.map._onCollabUserJoined('Lee', undefined, 'lee');
			await noticeShown();
			page.map.uiManager.closeAll();
			await page.waitFor(
				() => !page.window.document.getElementById('collab-choice-title'),
				'the first notice to close',
			);

			page.window.collab.users = [];
			page.map._onCollabUserLeft('lee');
			nodeassert.equal(forgetTimers.length, 1);
			forgetTimers[0]();
			page.window.collab.users = [{ id: 'lee' }];
			page.map._onCollabUserJoined('Lee', undefined, 'lee');

			const notice = await noticeShown();
			nodeassert.equal(notice.title, 'Lee opened this document');
		} finally {
			page.window.setTimeout = pageSetTimeout;
			page.window.collab.users = [];
		}
	});

	it('someone starting to edit while this window edits is named the same way', async function () {
		page.map._onOtherUserEditingStarted('Robin');

		const notice = await noticeShown();
		nodeassert.equal(notice.title, 'Robin started editing');
		nodeassert.deepEqual(notice.choices, [
			'Edit locally',
			'Collaborative editing',
		]);
	});
});
