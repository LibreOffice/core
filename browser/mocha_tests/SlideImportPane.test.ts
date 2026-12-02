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

describe('SlideImportPane', function () {
	let listeners: Map<string, (e: any) => void>;
	let sent: string[];
	let saved: any;

	function deliver(name: string, message: any): void {
		const listener = listeners.get(name);
		nodeassert.ok(listener, 'nothing listens for ' + name);
		listener(message);
	}

	// The source answers with the slides it holds, named by their part identifiers.
	function info(parts: string[], source: string = 'Deck.odp'): void {
		deliver('remotedoccommandresult', {
			source: source,
			textMsg:
				'presentationinfo: ' +
				JSON.stringify({
					docWidth: 28000,
					docHeight: 15750,
					slides: parts.map((p) => ({ part: p, name: p, guid: 'g' + p })),
				}),
		});
	}

	function link(time: string, name: string = 'Deck.odp'): any {
		return {
			name: name,
			persistentLink: name,
			state: 'connected',
			access: 'granted',
			lastModifiedTime: time,
		};
	}

	function command(source: string, inner: string): string {
		return (
			'remotedoccommand source=' + encodeURIComponent(source) + ' ' + inner
		);
	}

	const askInfo = command('Deck.odp', 'getpresentationinfo');

	// The server announces that Deck.odp was saved.
	function saveDeck(others: any[] = []): void {
		(app as any).remoteLinks = [link('2026-11-11T10:05:00Z')].concat(others);
		deliver('remotelinks', {});
	}

	// What the pane asks the source to write out when the reader inserts the picked slides.
	function insertPicked(pane: any): string[] {
		sent = [];
		pane.session.insertSelected();
		pane.onExportWanted();
		return sent.filter((m) => m.indexOf('exportslides') >= 0);
	}

	// An open pane that shows the slides pA, pB and pC of Deck.odp.
	function openPane(): any {
		const map: any = {
			on: (name: string, cb: any, ctx: any) =>
				listeners.set(name, cb.bind(ctx)),
			fire: () => {},
			getDocType: () => 'presentation',
			isEditMode: () => true,
			isPresentationOrDrawing: () => true,
			getNumberOfParts: () => 1,
			wopi: { BaseFileName: 'Host.odp' },
		};
		const pane: any = new SlideImportPane(map);
		pane.render = () => {};

		pane.open();
		nodeassert.ok(sent.indexOf(askInfo) >= 0, 'the source was asked');
		info(['pA', 'pB', 'pC']);
		return pane;
	}

	beforeEach(function () {
		listeners = new Map();
		sent = [];
		saved = {
			socket: app.socket,
			events: app.events,
			remoteLinks: (app as any).remoteLinks,
			document: (globalThis as any).document,
			mode: (globalThis as any).mode,
		};
		const element: any = {
			classList: { add: () => {}, remove: () => {}, toggle: () => {} },
			replaceChildren: () => {},
			querySelector: () => null,
		};
		(globalThis as any).document = { getElementById: () => element };
		(globalThis as any).mode = { isSmallScreenDevice: () => false };
		(app as any).socket = {
			sendMessage: (m: string) => sent.push(m),
			pngDataUrl: () => 'data:',
		};
		(app as any).events = { on: () => {}, fire: () => {} };
		(app as any).remoteLinks = [link('2026-11-11T10:00:00Z')];
	});

	afterEach(function () {
		(app as any).socket = saved.socket;
		(app as any).events = saved.events;
		(app as any).remoteLinks = saved.remoteLinks;
		(globalThis as any).document = saved.document;
		(globalThis as any).mode = saved.mode;
	});

	it('inserts the slide that was picked after the source is saved', function () {
		const pane = openPane();

		// The reader picks the second slide, pB.
		pane.session.setSelection([1]);

		// The source is saved with a new slide in front of the others.
		sent = [];
		saveDeck();
		// The source answers only when it is asked.
		if (sent.indexOf(askInfo) >= 0) info(['pNew', 'pA', 'pB', 'pC']);

		nodeassert.deepEqual(insertPicked(pane), [
			command('Deck.odp', 'exportslides slides=pB'),
		]);
	});

	it('inserts the slide that was picked after the source answers with a new list', function () {
		const pane = openPane();
		pane.session.setSelection([1]);

		// The source answers a question the pane did not ask, with a new slide in front.
		info(['pNew', 'pA', 'pB', 'pC']);

		nodeassert.deepEqual(insertPicked(pane), [
			command('Deck.odp', 'exportslides slides=pB'),
		]);
	});

	it('leaves out a picked slide that the saved source no longer holds', function () {
		const pane = openPane();
		pane.session.setSelection([0, 1]);

		saveDeck();
		info(['pNew', 'pB']);

		nodeassert.deepEqual(insertPicked(pane), [
			command('Deck.odp', 'exportslides slides=pB'),
		]);
	});

	it('keeps the picks of a source the reader moved away from on their slides', function () {
		const other = link('2026-11-11T10:00:00Z', 'Other.odp');
		(app as any).remoteLinks = [link('2026-11-11T10:00:00Z'), other];
		const pane = openPane();
		pane.session.setSelection([1]);

		// The reader opens the other source, which holds the selection from then on.
		pane.toggleSource(pane.findSource('Other.odp'));
		info(['pX', 'pY'], 'Other.odp');
		pane.session.setSelection([0]);

		saveDeck([other]);
		info(['pNew', 'pA', 'pB', 'pC']);

		// The other source still inserts its own pick.
		nodeassert.deepEqual(insertPicked(pane), [
			command('Other.odp', 'exportslides slides=pX'),
		]);
		pane.session.exportFailed();

		// Back in the saved source, the pick is on the slide it was made on.
		pane.activate(pane.findSource('Deck.odp'));
		nodeassert.deepEqual(insertPicked(pane), [
			command('Deck.odp', 'exportslides slides=pB'),
		]);
	});

	it('asks for each thumbnail once when the saved source answers twice', function () {
		openPane();

		// A document with linked slides asks the saved source for its slides too, so two
		// answers arrive one after the other, before any thumbnail does.
		sent = [];
		saveDeck();
		info(['pNew', 'pA', 'pB', 'pC']);
		info(['pNew', 'pA', 'pB', 'pC']);

		const tiles = sent.filter((m) => m.indexOf(' tile ') >= 0);
		nodeassert.equal(tiles.length, 4);
	});

	it('asks for new thumbnails when the saved source holds the same slides', function () {
		openPane();

		// The source is saved with the same slides, one of them edited.
		sent = [];
		saveDeck();
		info(['pA', 'pB', 'pC']);
		info(['pA', 'pB', 'pC']);

		const tiles = sent.filter((m) => m.indexOf(' tile ') >= 0);
		nodeassert.equal(tiles.length, 3);
	});

	describe('more menu of a source', function () {
		let menu: { entries: any[]; callback: any };
		let savedOpen: any;
		let savedClose: any;

		beforeEach(function () {
			menu = null;
			savedOpen = JSDialog.OpenDropdown;
			savedClose = JSDialog.CloseAllDropdowns;
			(JSDialog as any).OpenDropdown = (
				id: string,
				anchor: any,
				entries: any[],
				callback: any,
			) => {
				menu = { entries: entries, callback: callback };
			};
			(JSDialog as any).CloseAllDropdowns = () => {};
		});

		afterEach(function () {
			(JSDialog as any).OpenDropdown = savedOpen;
			(JSDialog as any).CloseAllDropdowns = savedClose;
		});

		// The texts of the entries the reader sees on opening the menu of a source.
		function menuTexts(pane: any, name: string = 'Deck.odp'): string[] {
			pane.openSourceMenu({ currentTarget: {} }, pane.findSource(name));
			return menu.entries.map((entry) => entry.text);
		}

		// The reader opens the menu of a source and chooses the entry with the given text.
		function choose(pane: any, text: string, name: string = 'Deck.odp'): void {
			menuTexts(pane, name);
			const entry = menu.entries.find((e) => e.text === text);
			nodeassert.ok(entry, 'the menu has no entry ' + text);
			menu.callback(null, 'selected', null, null, entry);
		}

		it('offers only select all while no slide is selected', function () {
			const pane = openPane();

			const texts = menuTexts(pane);
			nodeassert.ok(texts.indexOf('Select all slides') >= 0);
			nodeassert.ok(texts.indexOf('Deselect all slides') < 0);
		});

		it('offers both select all and deselect all while some slides are selected', function () {
			const pane = openPane();
			pane.session.setSelection([0, 1]);

			const texts = menuTexts(pane);
			nodeassert.ok(texts.indexOf('Select all slides') >= 0);
			nodeassert.ok(texts.indexOf('Deselect all slides') >= 0);
		});

		it('offers only deselect all once all slides are selected', function () {
			const pane = openPane();
			choose(pane, 'Select all slides');

			const texts = menuTexts(pane);
			nodeassert.ok(texts.indexOf('Deselect all slides') >= 0);
			nodeassert.ok(texts.indexOf('Select all slides') < 0);
		});

		it('clears a partial selection on deselect all', function () {
			const pane = openPane();
			pane.session.setSelection([1]);

			choose(pane, 'Deselect all slides');

			nodeassert.equal(pane.session.selection.size, 0);
			nodeassert.ok(menuTexts(pane).indexOf('Deselect all slides') < 0);
		});

		it('clears every selected slide on deselect all', function () {
			const pane = openPane();
			choose(pane, 'Select all slides');

			choose(pane, 'Deselect all slides');

			nodeassert.equal(pane.session.selection.size, 0);
			nodeassert.ok(menuTexts(pane).indexOf('Select all slides') >= 0);
		});

		it('offers to select all again after one slide is unticked', function () {
			const pane = openPane();
			choose(pane, 'Select all slides');

			pane.toggleSlide(1);

			nodeassert.ok(menuTexts(pane).indexOf('Select all slides') >= 0);
		});

		it('deselects all of another source and keeps the selection the insert reads', function () {
			const other = link('2026-11-11T10:00:00Z', 'Other.odp');
			(app as any).remoteLinks = [link('2026-11-11T10:00:00Z'), other];
			const pane = openPane();
			choose(pane, 'Select all slides');

			// The reader moves on to the other source and selects a slide there.
			pane.toggleSource(pane.findSource('Other.odp'));
			info(['pX', 'pY'], 'Other.odp');
			pane.activate(pane.findSource('Other.odp'));
			pane.session.setSelection([0]);

			choose(pane, 'Deselect all slides');

			// The other source keeps its slide and the insert, and Deck.odp has nothing kept.
			nodeassert.ok(pane.isActive(pane.findSource('Other.odp')));
			nodeassert.deepEqual(Array.from(pane.session.selection), [0]);
			nodeassert.ok(menuTexts(pane).indexOf('Select all slides') >= 0);
			nodeassert.deepEqual(insertPicked(pane), [
				command('Other.odp', 'exportslides slides=pX'),
			]);
		});
	});

	it('inserts the picked slide while the saved source has not answered yet', function () {
		const pane = openPane();
		pane.session.setSelection([1]);

		saveDeck();

		nodeassert.deepEqual(insertPicked(pane), [
			command('Deck.odp', 'exportslides slides=pB'),
		]);
	});

	// The reader clicks the slide at index in a source's list. A target in the keys names the
	// element the click lands on.
	function click(
		pane: any,
		index: number,
		keys: any = {},
		source: string = 'Deck.odp',
	): void {
		const event = Object.assign(
			{ shiftKey: false, ctrlKey: false, metaKey: false, target: null },
			keys,
		);
		pane.onSlideClick(event, pane.findSource(source), index);
	}

	function selected(pane: any): number[] {
		return Array.from(pane.session.selection as Set<number>).sort(
			(a, b) => a - b,
		);
	}

	// A click target inside the slide's corner checkbox.
	const checkbox = {
		closest: (selector: string) =>
			selector === '.slide-import-checkbox' ? {} : null,
	};

	it('adds a clicked slide and keeps the slides selected before', function () {
		const pane = openPane();
		click(pane, 0);
		click(pane, 2);
		nodeassert.deepEqual(selected(pane), [0, 2]);
	});

	it('takes only a clicked selected slide out of the selection', function () {
		const pane = openPane();
		pane.session.setSelection([0, 1, 2]);
		click(pane, 1);
		nodeassert.deepEqual(selected(pane), [0, 2]);
	});

	it('leaves the second slide selected after clicking the first, the second, then the first', function () {
		const pane = openPane();
		click(pane, 0);
		click(pane, 1);
		click(pane, 0);
		nodeassert.deepEqual(selected(pane), [1]);
	});

	it('selects the same slides for a click on the thumbnail and on its checkbox', function () {
		const pane = openPane();
		click(pane, 0, { target: checkbox });
		click(pane, 1);
		nodeassert.deepEqual(selected(pane), [0, 1]);

		// The checkbox selected the slide, and the thumbnail takes it out again.
		click(pane, 0);
		click(pane, 1, { target: checkbox });
		nodeassert.deepEqual(selected(pane), []);
	});

	it('toggles a slide on a ctrl or cmd click the same as on a plain click', function () {
		const pane = openPane();
		pane.session.setSelection([0]);
		click(pane, 1, { ctrlKey: true });
		click(pane, 2, { metaKey: true });
		nodeassert.deepEqual(selected(pane), [0, 1, 2]);
		click(pane, 0, { ctrlKey: true });
		nodeassert.deepEqual(selected(pane), [1, 2]);
	});

	it('selects the range from the last clicked slide on a shift click', function () {
		const pane = openPane();
		click(pane, 0);
		click(pane, 1);
		click(pane, 2, { shiftKey: true });
		nodeassert.deepEqual(selected(pane), [1, 2]);
	});

	it('takes the focused slide out again on Space after a click selected it', function () {
		const pane = openPane();
		click(pane, 1);
		pane.onListKeyDown(
			{ key: ' ', preventDefault: () => {} },
			pane.findSource('Deck.odp'),
		);
		nodeassert.deepEqual(selected(pane), []);
	});

	it('selects only the clicked slide of a source the reader comes back to', function () {
		const other = link('2026-11-11T10:00:00Z', 'Other.odp');
		(app as any).remoteLinks = [link('2026-11-11T10:00:00Z'), other];
		const pane = openPane();
		pane.session.setSelection([0, 1]);

		pane.toggleSource(pane.findSource('Other.odp'));
		info(['pX', 'pY'], 'Other.odp');
		click(pane, 0, {}, 'Other.odp');
		click(pane, 1, {}, 'Other.odp');
		nodeassert.deepEqual(selected(pane), [0, 1]);

		click(pane, 2);
		nodeassert.deepEqual(selected(pane), [2]);
	});
});
