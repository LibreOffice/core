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
	// The map events the status listens for, by name, so a test can fire one.
	let listeners: Map<string, (e: any) => void>;
	// What the status sent to the server.
	let sent: string[];
	// The layouting tasks that wait to run.
	let tasks: Map<number, () => void>;
	let editable: boolean;
	let container: HTMLElement;
	let tree: HTMLElement;
	let chapters: LinkedChapters;
	let savedEvents: any;
	let savedSocket: any;
	let savedStatus: any;
	let savedLayouting: any;
	let savedLeaflet: any;
	// The elements the tooltip was asked to show for, and how often it was asked to hide.
	let tooltipShown: HTMLElement[];
	let tooltipHidden: number;

	// The icons of a row of a section and of a row of the text of the master document.
	const sectionIcon = 'swressc20235img';
	const textIcon = 'ressx03251img';

	const chapter = (state: string, extra: any = {}): LinkedFileStatus =>
		Object.assign(
			{
				id: 'chapters/intro.odt',
				state: state,
				sourceModifiedTime: '2026-11-01T08:00:00Z',
				lastModifiedTime: '2026-11-01T08:00:00.000000Z',
				persistentLink: 'reference-1',
				sections: ['Intro'],
			},
			extra,
		);

	// A row of the tree of the Master View, with its icon and its name in cells of their own.
	function addRow(name: string, iconClass: string): HTMLElement {
		const row = document.createElement('div');
		row.className = 'ui-treeview-entry';
		const iconCell = document.createElement('div');
		iconCell.className = 'ui-treeview-cell';
		const icon = document.createElement('img');
		icon.className = iconClass;
		iconCell.appendChild(icon);
		const textCell = document.createElement('div');
		textCell.className = 'ui-treeview-cell';
		const nameCell = document.createElement('span');
		nameCell.className = 'ui-treeview-cell-text';
		const text = document.createElement('span');
		text.className = 'ui-treeview-cell-text-content';
		text.textContent = name;
		nameCell.appendChild(text);
		textCell.appendChild(nameCell);
		for (const cell of [iconCell, textCell]) {
			const column = document.createElement('div');
			column.appendChild(cell);
			row.appendChild(column);
		}
		tree.appendChild(row);
		return row;
	}

	function runLayoutingTasks(): void {
		const waiting = Array.from(tasks.values());
		tasks.clear();
		waiting.forEach((task) => task());
	}

	// The server tells how the files are.
	function told(files: LinkedFileStatus[]): void {
		app.linkedFileStatus = files;
		const listener = listeners.get('remotelinks');
		nodeassert.ok(listener, 'nothing listens for remotelinks');
		listener({ files: files });
		runLayoutingTasks();
	}

	function statusOf(row: HTMLElement): HTMLElement | null {
		return row.querySelector('.linked-chapter-status');
	}

	function badgeOf(row: HTMLElement): string {
		const badge = row.querySelector('.slide-import-source-badge');
		return badge ? badge.getAttribute('aria-label') : '';
	}

	// The cell of the name of a row, which is as wide as the panel lets it be, and its text as
	// wide as it is.
	function nameCellOf(
		row: HTMLElement,
		width: number,
		textWidth: number,
	): HTMLElement {
		const cell = row.querySelector('.ui-treeview-cell-text') as HTMLElement;
		Object.defineProperty(cell, 'clientWidth', { value: width });
		Object.defineProperty(cell, 'scrollWidth', { value: textWidth });
		return cell;
	}

	// The pointer moves from the element from onto the element to.
	function hover(from: Element | null, to: Element): void {
		if (from)
			from.dispatchEvent(
				new (window as any).MouseEvent('mouseout', {
					bubbles: true,
					relatedTarget: to,
				}),
			);
		to.dispatchEvent(
			new (window as any).MouseEvent('mouseover', {
				bubbles: true,
				relatedTarget: from,
			}),
		);
	}

	function click(row: HTMLElement, selector: string): void {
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
		tasks = new Map();
		editable = true;
		tooltipShown = [];
		tooltipHidden = 0;
		container = document.createElement('div');
		tree = document.createElement('div');
		tree.id = 'globaltree';
		container.appendChild(tree);
		document.body.appendChild(container);

		savedEvents = app.events;
		savedSocket = app.socket;
		savedStatus = app.linkedFileStatus;
		savedLayouting = app.layoutingService;
		savedLeaflet = (window as any).L;
		app.linkedFileStatus = [];
		(app as any).events = { on: () => {}, fire: () => {} };
		(app as any).socket = {
			sendMessage: (message: string) => sent.push(message),
		};
		let lastTask = 0;
		(app as any).layoutingService = {
			appendLayoutingTask: (task: () => void) => {
				tasks.set(++lastTask, task);
				return lastTask;
			},
			cancelLayoutingTask: (id: number) => tasks.delete(id),
		};
		(window as any).L = Object.assign({}, savedLeaflet, {
			control: { attachTooltipEventListener: () => {} },
		});
		const map: any = {
			on: function (name: string, callback: any, context: any) {
				listeners.set(name, callback.bind(context));
			},
			isEditMode: () => editable,
			isText: () => true,
			tooltip: {
				beginShow: (element: HTMLElement) => tooltipShown.push(element),
				beginHide: () => ++tooltipHidden,
			},
		};
		chapters = new LinkedChapters(map, container);
	});

	afterEach(function () {
		container.remove();
		app.events = savedEvents;
		app.socket = savedSocket;
		app.linkedFileStatus = savedStatus;
		app.layoutingService = savedLayouting;
		(window as any).L = savedLeaflet;
	});

	it('puts nothing on the rows until the server tells how the files are', function () {
		const row = addRow('Intro', sectionIcon);
		runLayoutingTasks();
		nodeassert.equal(statusOf(row), null);
		told([]);
		nodeassert.equal(statusOf(row), null);
	});

	it('badges the row of each chapter the way a source of linked slides is badged', function () {
		const upToDate = addRow('Intro', sectionIcon);
		const changed = addRow('Changed', sectionIcon);
		const missing = addRow('Gone', sectionIcon);
		const unchecked = addRow('Old', sectionIcon);
		const unknown = addRow('Unknown', sectionIcon);
		told([
			chapter('available'),
			chapter('available', {
				id: 'changed.odt',
				lastModifiedTime: '2026-11-30T10:00:00Z',
				sections: ['Changed'],
			}),
			chapter('missing', { id: 'gone.odt', sections: ['Gone'] }),
			chapter('notchecked', { id: 'old.odt', sections: ['Old'] }),
			chapter('available', {
				id: 'unknown.odt',
				sourceModifiedTime: '',
				sections: ['Unknown'],
			}),
		]);
		nodeassert.equal(badgeOf(upToDate), 'Up to date');
		nodeassert.equal(upToDate.querySelector('.linked-chapter-update'), null);
		// A file that changed has the Update button in place of its badge, saying why.
		nodeassert.equal(badgeOf(changed), '');
		nodeassert.equal(
			changed
				.querySelector('.linked-chapter-update')
				.getAttribute('aria-description'),
			'The file changed. Update the chapter.',
		);
		nodeassert.equal(badgeOf(missing), 'Missing');
		// A missing file cannot be read anew.
		nodeassert.equal(missing.querySelector('.linked-chapter-update'), null);
		nodeassert.equal(badgeOf(unchecked), 'Not checked');
		// Without the time the document read it, nothing says it is up to date.
		nodeassert.equal(badgeOf(unknown), 'Linked');
	});

	it('puts the status only on the rows of sections', function () {
		// The text of the master document can start with the name of a section.
		const text = addRow('Intro', textIcon);
		const section = addRow('Intro', sectionIcon);
		told([chapter('available')]);
		nodeassert.equal(statusOf(text), null);
		nodeassert.ok(statusOf(section));
	});

	it('reads a chapter anew from its row', function () {
		const row = addRow('Intro', sectionIcon);
		told([chapter('notchecked')]);
		click(row, '.linked-chapter-update');
		nodeassert.deepEqual(sent, ['linkedfile refresh id=chapters%2Fintro.odt']);
	});

	it('asks the storage again each time the Master View is shown', function () {
		told([chapter('available')]);
		chapters.onShown();
		chapters.onShown();
		nodeassert.deepEqual(sent, ['linkedfile check', 'linkedfile check']);
	});

	it('links a moved chapter to where its file is now', function () {
		const row = addRow('Intro', sectionIcon);
		told([chapter('moved', { newPath: 'archive/intro 2.odt' })]);
		nodeassert.equal(
			row.querySelector('.linked-chapter-update').getAttribute('data-cooltip'),
			'The file moved to archive/intro 2.odt. Read it there.',
		);
		click(row, '.linked-chapter-relink');
		nodeassert.deepEqual(sent, [
			'linkedfile relink id=chapters%2Fintro.odt path=archive%2Fintro%202.odt',
		]);
	});

	it('shows the whole name of a row that is cut in a tooltip', function () {
		const name = 'A chapter with a name that is longer than the panel is wide';
		const row = addRow(name, sectionIcon);
		const cell = nameCellOf(row, 120, 300);
		hover(null, cell.querySelector('.ui-treeview-cell-text-content'));
		nodeassert.deepEqual(tooltipShown, [cell]);
		nodeassert.equal(cell.dataset.cooltip, name);

		// The tooltip goes once the pointer leaves the name.
		hover(cell.querySelector('.ui-treeview-cell-text-content'), tree);
		nodeassert.equal(tooltipHidden, 1);
	});

	it('shows no tooltip for a name that fits', function () {
		const row = addRow('Intro', sectionIcon);
		const cell = nameCellOf(row, 120, 40);
		hover(null, cell.querySelector('.ui-treeview-cell-text-content'));
		nodeassert.deepEqual(tooltipShown, []);
	});

	it('offers nothing to a view that cannot change the document', function () {
		editable = false;
		const row = addRow('Intro', sectionIcon);
		told([chapter('available')]);
		chapters.onShown();
		nodeassert.equal(statusOf(row), null);
		nodeassert.deepEqual(sent, []);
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
