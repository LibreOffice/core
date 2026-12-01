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

describe('LinkStatus', function () {
	it('reads a time to the millisecond, whatever the precision it is given in', function () {
		nodeassert.equal(
			LinkStatus.parseTime('2026-11-30T10:00:00Z'),
			Date.UTC(2026, 10, 30, 10, 0, 0),
		);
		nodeassert.equal(
			LinkStatus.parseTime('2026-11-30T10:00:00.123456Z'),
			Date.UTC(2026, 10, 30, 10, 0, 0, 123),
		);
		nodeassert.equal(
			LinkStatus.parseTime('2026-11-30T12:00:00+02:00'),
			Date.UTC(2026, 10, 30, 10, 0, 0),
		);
		nodeassert.ok(isNaN(LinkStatus.parseTime('yesterday')));
		nodeassert.ok(isNaN(LinkStatus.parseTime('')));
	});

	it('tells the same moment given in two precisions from another moment', function () {
		nodeassert.ok(
			LinkStatus.sameTime(
				'2026-11-30T10:00:00.000000Z',
				'2026-11-30T10:00:00Z',
			),
		);
		nodeassert.ok(
			!LinkStatus.sameTime('2026-11-30T10:00:00Z', '2026-11-30T10:00:01Z'),
		);
		// A time given to the second only is compared to the second.
		nodeassert.ok(
			LinkStatus.sameTime('2026-11-30T10:00:00.123Z', '2026-11-30T10:00:00Z'),
		);
		nodeassert.ok(
			!LinkStatus.sameTime('2026-11-30T10:00:01.123Z', '2026-11-30T10:00:00Z'),
		);
		// A zone may be written without a colon.
		nodeassert.ok(
			LinkStatus.sameTime('2026-11-30T11:00:00+0100', '2026-11-30T10:00:00Z'),
		);
		// Times it cannot read are the same only when they are equal.
		nodeassert.ok(LinkStatus.sameTime('version 3', 'version 3'));
		nodeassert.ok(!LinkStatus.sameTime('version 3', 'version 4'));
	});

	it('calls a file outdated only when both times are known and differ', function () {
		nodeassert.ok(
			LinkStatus.isOutdated(
				'2026-11-01T08:00:00Z',
				'2026-11-30T10:00:00.000000Z',
			),
		);
		nodeassert.ok(
			!LinkStatus.isOutdated(
				'2026-11-30T10:00:00Z',
				'2026-11-30T10:00:00.000Z',
			),
		);
		nodeassert.ok(!LinkStatus.isOutdated('', '2026-11-30T10:00:00Z'));
		nodeassert.ok(!LinkStatus.isOutdated('2026-11-30T10:00:00Z', ''));
	});

	it('gives a red badge to a file that cannot be read, and none to any other', function () {
		nodeassert.deepEqual(LinkStatus.problemBadge('missing'), {
			kind: 'missing',
			label: 'Missing',
		});
		nodeassert.deepEqual(LinkStatus.problemBadge('noaccess'), {
			kind: 'missing',
			label: 'No access',
		});
		nodeassert.deepEqual(LinkStatus.problemBadge('failed'), {
			kind: 'missing',
			label: 'Could not open',
		});
		nodeassert.equal(LinkStatus.problemBadge('connected'), null);
		nodeassert.ok(!LinkStatus.isReadable('missing'));
		nodeassert.ok(LinkStatus.isReadable('connected'));
	});
});

describe('LinkedChapters', function () {
	// The map events the list listens for, by name, so a test can fire one.
	let listeners: Map<string, (e: any) => void>;
	// What the list sent to the server.
	let sent: string[];
	let editable: boolean;
	let container: HTMLElement;
	let savedEvents: any;
	let savedSocket: any;
	let savedStatus: any;

	const chapter = (state: string, extra: any = {}): LinkedFileStatus =>
		Object.assign(
			{
				id: 'chapters/intro.odt',
				state: state,
				sourceModifiedTime: '2026-11-01T08:00:00Z',
				lastModifiedTime: '2026-11-01T08:00:00.000000Z',
				persistentLink: 'reference-1',
			},
			extra,
		);

	// The server tells how the files are.
	function told(files: LinkedFileStatus[]): void {
		app.linkedFileStatus = files;
		const listener = listeners.get('remotelinks');
		nodeassert.ok(listener, 'nothing listens for remotelinks');
		listener({ files: files });
	}

	function rows(): HTMLElement[] {
		return Array.from(container.querySelectorAll('li.linked-chapter'));
	}

	function badgeOf(row: HTMLElement): string {
		const badge = row.querySelector('.slide-import-source-badge');
		return badge ? badge.textContent : '';
	}

	function click(row: HTMLElement | Element, selector: string): void {
		const button = row.querySelector(selector) as HTMLButtonElement;
		nodeassert.ok(button, 'no ' + selector);
		button.click();
	}

	// The JSX runtime tells a node from a text child by its class, which the
	// jsdom window has and the Node global does not.
	before(function () {
		if (typeof (globalThis as any).Node === 'undefined')
			(globalThis as any).Node = (window as any).Node;
	});

	beforeEach(function () {
		listeners = new Map();
		sent = [];
		editable = true;
		container = document.createElement('div');
		document.body.appendChild(container);

		savedEvents = app.events;
		savedSocket = app.socket;
		savedStatus = app.linkedFileStatus;
		app.linkedFileStatus = [];
		(app as any).events = { on: () => {}, fire: () => {} };
		(app as any).socket = {
			sendMessage: (message: string) => sent.push(message),
		};
		const map: any = {
			on: function (name: string, callback: any, context: any) {
				listeners.set(name, callback.bind(context));
			},
			isEditMode: () => editable,
			isText: () => true,
		};
		new LinkedChapters(map, container);
	});

	afterEach(function () {
		container.remove();
		app.events = savedEvents;
		app.socket = savedSocket;
		app.linkedFileStatus = savedStatus;
	});

	it('shows nothing until the server tells how the files are', function () {
		nodeassert.equal(container.querySelector('#linked-chapters'), null);
		told([]);
		nodeassert.equal(container.querySelector('#linked-chapters'), null);
	});

	it('badges each file the way a source of linked slides is badged', function () {
		told([
			chapter('available'),
			chapter('available', {
				id: 'outdated.odt',
				lastModifiedTime: '2026-11-30T10:00:00Z',
			}),
			chapter('missing', { id: 'gone.odt' }),
			chapter('notchecked', { id: 'old.odt' }),
			chapter('available', { id: 'unknown.odt', sourceModifiedTime: '' }),
		]);
		const found = rows();
		nodeassert.equal(found.length, 5);
		nodeassert.equal(
			found[0].querySelector('.slide-import-source-name').textContent,
			'intro.odt',
		);
		nodeassert.equal(badgeOf(found[0]), 'Up to date');
		nodeassert.equal(badgeOf(found[1]), 'Changed');
		nodeassert.equal(badgeOf(found[2]), 'Missing');
		nodeassert.equal(badgeOf(found[3]), 'Not checked');
		// Without the time the document read it, nothing says it is up to date.
		nodeassert.equal(badgeOf(found[4]), 'Linked');
		// A missing file cannot be read anew.
		nodeassert.equal(found[2].querySelector('.linked-chapter-update'), null);
	});

	it('reads a chapter or every one anew, and asks the storage again', function () {
		told([chapter('available')]);
		click(rows()[0], '.linked-chapter-update');
		click(container, '.linked-chapters-update-all');
		click(container, '.linked-chapters-check');
		nodeassert.deepEqual(sent, [
			'linkedfile refresh id=chapters%2Fintro.odt',
			'linkedfile refresh',
			'linkedfile check',
		]);
	});

	it('links a moved chapter to where its file is now', function () {
		told([chapter('moved', { newPath: 'archive/intro 2.odt' })]);
		const row = rows()[0];
		nodeassert.equal(badgeOf(row), 'Moved');
		// The row shows where the file is now, before the user reads it.
		nodeassert.equal(
			row.querySelector('.linked-chapter-new-path').textContent,
			'Now: archive/intro 2.odt',
		);
		nodeassert.equal(
			row.querySelector('.linked-chapter-update').getAttribute('data-cooltip'),
			'Read the file at archive/intro 2.odt',
		);
		click(row, '.linked-chapter-relink');
		nodeassert.deepEqual(sent, [
			'linkedfile relink id=chapters%2Fintro.odt path=archive%2Fintro%202.odt',
		]);
	});

	it('offers nothing to a view that cannot change the document', function () {
		editable = false;
		told([chapter('available')]);
		nodeassert.equal(container.querySelector('#linked-chapters'), null);
	});
});

describe('LinkUpdate', function () {
	let sent: string[];
	let called: string[];
	let savedSocket: any;
	let savedStatus: any;
	let text: boolean;
	let map: any;

	beforeEach(function () {
		sent = [];
		called = [];
		text = false;
		savedSocket = app.socket;
		savedStatus = app.linkedFileStatus;
		(app as any).socket = {
			sendMessage: (message: string) => sent.push(message),
		};
		app.linkedFileStatus = [];
		map = {
			isText: () => text,
			isEditMode: () => true,
			slideLinks: {
				update: (id: string) => called.push('update ' + id),
				updateSource: (source: string) => called.push('source ' + source),
				updateAll: () => called.push('all'),
			},
		};
	});

	afterEach(function () {
		app.socket = savedSocket;
		app.linkedFileStatus = savedStatus;
	});

	it('reads linked slides anew from their source', function () {
		LinkUpdate.update(map, { kind: 'slides', id: 'link-1' });
		LinkUpdate.update(map, { kind: 'source', source: 'Sales deck.odp' });
		LinkUpdate.updateAll(map);
		nodeassert.deepEqual(called, [
			'update link-1',
			'source Sales deck.odp',
			'all',
		]);
		nodeassert.deepEqual(sent, []);
	});

	it('reads the chapters of a text document anew from their files', function () {
		text = true;
		// A document the server told of no files has nothing to read anew.
		LinkUpdate.updateAll(map);
		nodeassert.deepEqual(sent, []);
		app.linkedFileStatus = [
			{
				id: 'chapters/intro.odt',
				state: 'available',
				sourceModifiedTime: '',
				lastModifiedTime: '',
				persistentLink: '',
			},
		];
		LinkUpdate.update(map, { kind: 'chapter', id: 'chapters/intro.odt' });
		LinkUpdate.updateAll(map);
		LinkUpdate.checkFiles();
		nodeassert.deepEqual(sent, [
			'linkedfile refresh id=chapters%2Fintro.odt',
			'linkedfile refresh',
			'linkedfile check',
		]);
		nodeassert.deepEqual(called, []);
	});
});

describe('LinkSourceRow', function () {
	before(function () {
		if (typeof (globalThis as any).Node === 'undefined')
			(globalThis as any).Node = (window as any).Node;
	});

	it('puts the name and the badge on a button when the row does something', function () {
		let clicks = 0;
		const row = buildLinkSourceRow({
			name: 'Sales deck.odp',
			badge: { kind: 'outdated', label: '2 changed' },
			details: ['12 slides'],
			mainButton: { 'aria-expanded': 'false', onClick: () => ++clicks },
			trailing: [false],
		});
		const main = row.querySelector('.slide-import-source-main') as HTMLElement;
		nodeassert.equal(main.tagName, 'BUTTON');
		nodeassert.equal(main.getAttribute('aria-expanded'), 'false');
		nodeassert.equal(
			row.querySelector('.slide-import-source-name').textContent,
			'Sales deck.odp',
		);
		const badge = row.querySelector('.slide-import-source-badge');
		nodeassert.ok(badge.classList.contains('outdated'));
		nodeassert.equal(badge.textContent, '2 changed');
		main.click();
		nodeassert.equal(clicks, 1);
	});

	it('keeps the name and the badge off a button otherwise, with the actions after them', function () {
		const action = document.createElement('button');
		action.className = 'linked-chapter-update';
		const row = buildLinkSourceRow({
			name: 'intro.odt',
			title: 'chapters/intro.odt',
			badge: { kind: 'linked', label: 'Up to date' },
			trailing: [action],
		});
		const main = row.querySelector('.slide-import-source-main') as HTMLElement;
		nodeassert.equal(main.tagName, 'SPAN');
		nodeassert.equal(
			row.querySelector('.slide-import-source-name').getAttribute('title'),
			'chapters/intro.odt',
		);
		nodeassert.equal(row.lastElementChild, action);
	});
});
