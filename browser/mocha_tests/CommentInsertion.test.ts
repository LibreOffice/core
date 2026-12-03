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

describe('Inserting a comment in a text document', function () {
	let page: DocumentPage;

	before(async function () {
		this.timeout(60000);
		page = await openDocumentPage(this, 'text');
		page.serverSays('perm: edit');
		await page.waitFor(() => page.map.isEditMode(), 'edit mode');
	});

	after(function () {
		page?.close();
	});

	afterEach(function () {
		for (const comment of newComments())
			comment.sectionProperties.commentListSection.cancel(comment);
		nodeassert.deepEqual(page.errors, [], 'the page reported no errors');
	});

	function commentList(): any {
		const app = page.window.app;
		return app.sectionContainer.getSectionWithName(
			app.CSections.CommentList.name,
		);
	}

	// The unsaved comments in the list.
	function newComments(): any[] {
		return commentList().sectionProperties.commentList.filter(
			(comment: any) => comment.sectionProperties.data.id === 'new',
		);
	}

	async function editorOpen() {
		await page.waitFor(
			() => newComments().length && newComments()[0].isModifying(),
			'the editor of the new comment',
		);
	}

	it('a second insert before the editor opens leaves one new comment in edit', async function () {
		page.map.insertComment();
		page.map.insertComment();
		await editorOpen();

		const comments = newComments();
		nodeassert.equal(comments.length, 1, 'one new comment');
		nodeassert.ok(
			comments[0].sectionProperties.container,
			'the new comment has a card',
		);
	});

	it('a new comment can be inserted after the previous one is cancelled', async function () {
		page.map.insertComment();
		await editorOpen();
		const first = newComments()[0];
		first.sectionProperties.commentListSection.cancel(first);
		nodeassert.equal(newComments().length, 0, 'the cancelled comment is gone');

		page.map.insertComment();
		await editorOpen();

		const comments = newComments();
		nodeassert.equal(comments.length, 1, 'one new comment');
		nodeassert.notStrictEqual(comments[0], first, 'a fresh comment');
	});
});
