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

describe('SlideLinkCompare', function () {
	// The map events the mode listens for, by name, so a test can fire one.
	let listeners: Map<string, (e: any) => void>;
	// What the mode sent to the server and asked the document to draw.
	let sent: string[];
	let previews: any[];
	// The tasks the mode queued to bring the page in step.
	let tasks: (() => void)[];
	// What the links listen for.
	let linksChanged: () => void;
	// The source slides the sources have listed, by identifier.
	let sourceSlides: Map<string, any>;
	// How often the mode was left.
	let left: number;
	// The decisions the mode handed over, once for each Apply.
	let applied: Map<string, string>[];
	// The questions the mode asked, by the arguments of the dialog.
	let questions: any[][];
	let closedModals: string[];
	// The sources the mode asked to be connected, and whether one can be.
	let connected: string[];
	let connectable: boolean;
	// Whether the source has still to list its slides.
	let awaited: boolean;
	// The time each source was last changed, for the sources that report one.
	let sourceTimes: Map<string, string>;
	let mapFocused: number;
	let compare: SlideLinkCompare;
	let area: HTMLElement;
	// The bar above the document area, and the document in the area.
	let bar: HTMLElement;
	let container: HTMLElement;
	let saved: any;

	// The slides of this presentation, in order.
	const parts = ['p1', 'p2', 'p3', 'p4', 'p5', 'p6', 'p7'];

	function conflict(
		part: string,
		state: string = 'changed',
		source: string = 'Sales deck.odp',
	): any {
		return {
			source: source,
			part: part,
			sourceId: 'g-' + part,
			state: state,
		};
	}

	// Runs the tasks the mode queued, as the next frame would.
	function frame(): void {
		while (tasks.length > 0) tasks.shift()();
	}

	function open(conflicts: any[]): void {
		compare.open(
			conflicts,
			() => left++,
			(decisions) => applied.push(decisions),
		);
		frame();
	}

	function mode(): HTMLElement | null {
		return document.getElementById('slide-link-compare');
	}

	function find(selector: string): HTMLElement {
		const found = mode().querySelector(selector) as HTMLElement;
		nodeassert.ok(found, 'the mode holds no ' + selector);
		return found;
	}

	function press(name: string): void {
		find('.slide-link-compare-' + name).click();
		frame();
	}

	function key(target: HTMLElement, name: string): void {
		target.dispatchEvent(
			new (window as any).KeyboardEvent('keydown', {
				key: name,
				bubbles: true,
				cancelable: true,
			}),
		);
		frame();
	}

	function status(): string {
		return find('.slide-link-compare-status').textContent;
	}

	// The entries of the rail that stand for a conflict.
	function railConflicts(): HTMLElement[] {
		return Array.from(
			mode().querySelectorAll('.slide-link-compare-rail-conflict'),
		) as HTMLElement[];
	}

	function currentSlide(): string {
		return find('.slide-link-compare-rail-conflict[aria-current]').textContent;
	}

	// The picture or the note on show for one of the two slides.
	function slide(side: string): { picture: string; alt: string; note: string } {
		const image = find(
			'.slide-link-compare-slide.' + side + ' img',
		) as HTMLImageElement;
		const note = find(
			'.slide-link-compare-slide.' + side + ' .slide-link-compare-note',
		);
		return {
			picture: image.hidden ? '' : image.getAttribute('src'),
			alt: image.alt,
			note: note.hidden ? '' : note.textContent,
		};
	}

	// The source answers a request for a picture.
	function sourceDrew(id: number, source: string = 'Sales deck.odp'): void {
		listeners.get('remotedoccommandresult')({
			source: source,
			textMsg: 'tile: nviewid=0 part=x width=800 height=450 id=' + id,
			imgBytes: new Uint8Array([0x89, 0x50, 0x4e, 0x47]),
			imgIndex: 0,
		});
		frame();
	}

	// The number of the request for a picture that a command carries.
	function requestOf(command: string): number {
		return parseInt(/ id=(\d+)$/.exec(command)[1], 10);
	}

	before(function () {
		if (typeof (globalThis as any).Node === 'undefined')
			(globalThis as any).Node = (window as any).Node;
		if (typeof (globalThis as any).HTMLElement === 'undefined')
			(globalThis as any).HTMLElement = (window as any).HTMLElement;
		if (typeof (globalThis as any).Element === 'undefined')
			(globalThis as any).Element = (window as any).Element;
	});

	beforeEach(function () {
		listeners = new Map();
		sent = [];
		previews = [];
		tasks = [];
		left = 0;
		applied = [];
		questions = [];
		closedModals = [];
		mapFocused = 0;
		connected = [];
		connectable = true;
		awaited = false;
		sourceTimes = new Map();
		sourceSlides = new Map();
		for (const part of parts)
			sourceSlides.set('g-' + part, {
				part: 's-' + part,
				width: 28000,
				height: 15750,
			});

		// The page: the bar above the document area, and the area with the
		// document in it.
		bar = h('nav', { class: 'main-nav' }, h('button', null, 'File'));
		document.body.appendChild(bar);
		container = h('div', { id: 'document-container' });
		area = h('div', { id: 'main-document-content' }, container);
		document.body.appendChild(area);

		const map: any = {
			on: function (name: string, callback: any, context: any) {
				listeners.set(name, callback.bind(context));
			},
			getPreview: (...args: any[]) => previews.push(args),
			focus: () => mapFocused++,
			uiManager: {
				showModalWithCustomButtons: (...args: any[]) => questions.push(args),
				generateModalId: (id: string) => 'modal-dialog-' + id,
				closeModal: (id: string) => closedModals.push(id),
			},
		};
		const links: any = {
			getSourceName: (source: string) => source,
			sourceSlideOf: (source: string, sourceId: string) =>
				sourceSlides.get(sourceId) || null,
			sourceTimeOf: (source: string) => sourceTimes.get(source) || null,
			awaitsSourceSlides: () => awaited,
			connectSource: (source: string) => {
				connected.push(source);
				return connectable;
			},
		};

		saved = {
			socket: app.socket,
			events: app.events,
			impress: (app as any).impress,
			layoutingService: (app as any).layoutingService,
			dpiScale: (app as any).dpiScale,
		};
		(app as any).socket = {
			sendMessage: (message: string) => sent.push(message),
			// The page allows an image from a data address, and from no blob.
			pngDataUrl: (bytes: Uint8Array) =>
				'data:image/png;base64,' + Buffer.from(bytes).toString('base64'),
		};
		(app as any).events = {
			on: (name: string, callback: () => void) => {
				if (name === 'slidelink:changed') linksChanged = callback;
			},
			fire: () => {},
		};
		(app as any).impress = {
			partList: parts.map((part) => ({ part: part })),
		};
		(app as any).layoutingService = {
			appendLayoutingTask: (task: () => void) => tasks.push(task),
		};
		(app as any).dpiScale = 1;

		compare = new SlideLinkCompare(map, links as SlideLinks);
	});

	afterEach(function () {
		compare.close();
		frame();
		area.remove();
		bar.remove();
		(app as any).socket = saved.socket;
		(app as any).events = saved.events;
		(app as any).impress = saved.impress;
		(app as any).layoutingService = saved.layoutingService;
		(app as any).dpiScale = saved.dpiScale;
	});

	it('covers the document area as a named dialog and takes the page out of reach', function () {
		open([conflict('p2'), conflict('p5')]);

		const found = mode();
		nodeassert.ok(found);
		nodeassert.equal(found.parentElement, area);
		nodeassert.equal(found.getAttribute('role'), 'dialog');
		nodeassert.equal(found.getAttribute('aria-modal'), 'true');
		nodeassert.equal(
			document.getElementById(found.getAttribute('aria-labelledby'))
				.textContent,
			'Compare presentations',
		);
		nodeassert.equal((container as any).inert, true);
		nodeassert.equal((bar as any).inert, true);
		nodeassert.equal((found as any).inert, undefined);
	});

	it('opens for no conflict that this view can show', function () {
		open([conflict('unknown')]);
		nodeassert.equal(mode(), null);
		nodeassert.equal(compare.isOpen(), false);
		nodeassert.equal(SlideLinkCompare.canShow([conflict('unknown')]), false);
		nodeassert.equal(SlideLinkCompare.canShow([conflict('p3')]), true);
	});

	it('lists every slide in the rail and offers the slides with a conflict', function () {
		// The conflicts come in no order, and the rail has them in slide order.
		open([conflict('p5'), conflict('p2', 'gone')]);

		const rail = find('.slide-link-compare-rail ol');
		nodeassert.equal(rail.children.length, 7);
		nodeassert.equal(rail.textContent, '1234567');
		nodeassert.deepEqual(
			railConflicts().map((entry) => entry.getAttribute('aria-label')),
			[
				'Slide 2, no longer in the source, not decided',
				'Slide 5, changed here, not decided',
			],
		);
		nodeassert.deepEqual(
			railConflicts().map((entry) => entry.tagName),
			['BUTTON', 'BUTTON'],
		);
	});

	it('starts on the first conflict with the focus on its rail entry', function () {
		open([conflict('p2'), conflict('p5')]);

		nodeassert.equal(currentSlide(), '2');
		nodeassert.equal(document.activeElement, railConflicts()[0]);
		// One rail entry is a tab stop, the one on show.
		nodeassert.deepEqual(
			railConflicts().map((entry) => entry.tabIndex),
			[0, -1],
		);
		nodeassert.equal(
			find('.slide-link-compare-position').textContent,
			'Change 1 of 2',
		);
		nodeassert.equal(status(), 'Slide 2 of 7. 0 decided, 2 left.');
		nodeassert.equal(
			find('.slide-link-compare-status').getAttribute('role'),
			'status',
		);
	});

	it('asks the document and the source for the two slides', function () {
		open([conflict('p2'), conflict('p5')]);

		// The slide of this presentation, by its index.
		nodeassert.equal(previews.length, 1);
		nodeassert.equal(previews[0][1], 1);
		// It is asked for whether or not the slide sorter has the slide in view.
		nodeassert.deepEqual(previews[0][4], { autoUpdate: false, always: true });
		// The source slide, by the part it is in the source.
		nodeassert.equal(sent.length, 1);
		nodeassert.ok(
			sent[0].startsWith(
				'remotedoccommand source=' +
					encodeURIComponent('Sales deck.odp') +
					' tile nviewid=0 part=s-p2 mode=0 width=800 height=450 ' +
					'tileposx=0 tileposy=0 tilewidth=28000 tileheight=15750 id=',
			),
		);
		nodeassert.equal(slide('source').note, 'Loading the source slide...');
		nodeassert.equal(slide('deck').note, 'Loading the slide...');

		sourceDrew(requestOf(sent[0]));
		nodeassert.equal(slide('source').picture, 'data:image/png;base64,iVBORw==');
		nodeassert.equal(slide('source').alt, 'Slide 2 as the source holds it now');
		nodeassert.equal(slide('source').note, '');

		listeners.get('tilepreview')({
			id: previews[0][0],
			part: 'p2',
			tile: { src: 'data:image/png;base64,deck' },
		});
		frame();
		nodeassert.equal(slide('deck').picture, 'data:image/png;base64,deck');
		nodeassert.equal(slide('deck').alt, 'Slide 2 of this presentation');
	});

	it('takes only the picture it last asked for', function () {
		open([conflict('p2'), conflict('p5')]);
		const first = requestOf(sent[0]);
		press('next');
		const second = requestOf(sent[1]);
		nodeassert.notEqual(first, second);

		// The answer for the slide left behind, a thumbnail of the import
		// pane, an answer of another source, and a preview of another slide.
		sourceDrew(first);
		sourceDrew(3);
		sourceDrew(second, 'Support deck.odp');
		listeners.get('tilepreview')({
			id: previews[1][0],
			part: 'p2',
			tile: { src: 'data:stale' },
		});
		listeners.get('tilepreview')({
			id: 4,
			part: 'p5',
			tile: { src: 'data:sorter' },
		});
		frame();
		nodeassert.equal(slide('source').picture, '');
		nodeassert.equal(slide('deck').picture, '');

		sourceDrew(second);
		nodeassert.equal(slide('source').picture, 'data:image/png;base64,iVBORw==');
	});

	it('says so when the source slide has no picture, and asks once the source lists it', function () {
		const listed = sourceSlides.get('g-p2');
		sourceSlides.delete('g-p2');
		open([conflict('p2')]);

		nodeassert.deepEqual(sent, []);
		nodeassert.equal(
			slide('source').note,
			'The picture of the source slide is not available.',
		);

		sourceSlides.set('g-p2', listed);
		linksChanged();
		frame();
		nodeassert.equal(sent.length, 1);
		nodeassert.equal(slide('source').note, 'Loading the source slide...');

		// A further change of the links asks for nothing more.
		linksChanged();
		nodeassert.equal(sent.length, 1);
	});

	it('asks once more for a source picture that does not draw, then says that none is available', function () {
		open([conflict('p2')]);
		const image = find('.slide-link-compare-slide.source img');
		const broken = () => {
			image.dispatchEvent(new (window as any).Event('error'));
			frame();
		};

		sourceDrew(requestOf(sent[0]));
		nodeassert.notEqual(slide('source').picture, '');

		// The browser cannot draw the picture, so it is asked for a second time.
		broken();
		nodeassert.equal(sent.length, 2);
		nodeassert.equal(slide('source').picture, '');
		nodeassert.equal(slide('source').note, 'Loading the source slide...');

		// The second one does not draw either, and the wait ends.
		sourceDrew(requestOf(sent[1]));
		broken();
		nodeassert.equal(sent.length, 2);
		nodeassert.equal(
			slide('source').note,
			'The picture of the source slide is not available.',
		);
	});

	it('says that the source slide is loading while the source has still to list its slides', function () {
		const listed = sourceSlides.get('g-p2');
		sourceSlides.delete('g-p2');
		awaited = true;
		open([conflict('p2')]);

		nodeassert.deepEqual(sent, []);
		nodeassert.equal(slide('source').note, 'Loading the source slide...');

		// The list is in, and the picture is asked for.
		awaited = false;
		sourceSlides.set('g-p2', listed);
		linksChanged();
		frame();
		nodeassert.equal(sent.length, 1);
		nodeassert.equal(slide('source').note, 'Loading the source slide...');
	});

	it('shows a slide the source no longer holds with a note and offers to remove it', function () {
		open([conflict('p2', 'gone'), conflict('p5')]);

		nodeassert.deepEqual(sent, []);
		nodeassert.equal(
			slide('source').note,
			'Sales deck.odp no longer holds this slide. An update removes it from this presentation.',
		);
		nodeassert.equal(find('.slide-link-compare-update').textContent, 'Remove');

		press('update');
		nodeassert.equal(compare.getDecisions().get('p2'), 'update');
		nodeassert.equal(
			railConflicts()[0].getAttribute('aria-label'),
			'Slide 2, will be removed',
		);
		nodeassert.equal(
			status(),
			'Slide 2 will be removed. Slide 5 of 7. 1 decided, 1 left.',
		);
		// The next slide has a source slide, so it is updated.
		nodeassert.equal(find('.slide-link-compare-update').textContent, 'Update');
	});

	it('stages an update and goes on to the next slide with no decision', function () {
		open([conflict('p2'), conflict('p5'), conflict('p6')]);

		press('update');
		nodeassert.equal(currentSlide(), '5');
		nodeassert.equal(
			status(),
			'Slide 2 will be updated from the source. Slide 5 of 7. 1 decided, 2 left.',
		);
		nodeassert.equal(railConflicts()[0].dataset.decision, 'update');
		nodeassert.equal(railConflicts()[1].dataset.decision, 'none');
		// The document was asked for pictures and for nothing else.
		nodeassert.ok(sent.every((message) => message.indexOf(' tile ') > 0));
	});

	it('stages a kept slide and shows the decision when the slide is on show again', function () {
		open([conflict('p2'), conflict('p5')]);

		press('keep');
		nodeassert.equal(compare.getDecisions().get('p2'), 'keep');
		nodeassert.equal(
			railConflicts()[0].getAttribute('aria-label'),
			'Slide 2, will be kept',
		);
		nodeassert.equal(currentSlide(), '5');
		nodeassert.equal(
			find('.slide-link-compare-keep').getAttribute('aria-pressed'),
			'false',
		);

		press('previous');
		nodeassert.equal(
			find('.slide-link-compare-keep').getAttribute('aria-pressed'),
			'true',
		);
		nodeassert.equal(
			find('.slide-link-compare-update').getAttribute('aria-pressed'),
			'false',
		);
	});

	it('stays on the last slide decided when every slide has a decision', function () {
		open([conflict('p2'), conflict('p5')]);

		press('keep');
		press('update');
		nodeassert.equal(currentSlide(), '5');
		nodeassert.equal(
			status(),
			'Slide 5 will be updated from the source. Slide 5 of 7. 2 decided, 0 left.',
		);
	});

	it('marks the slides with no decision as updated with Update all', function () {
		open([conflict('p2'), conflict('p5'), conflict('p6', 'gone')]);
		press('keep');

		press('update-all');
		nodeassert.deepEqual(Array.from(compare.getDecisions().values()), [
			'keep',
			'update',
			'update',
		]);
		nodeassert.equal(
			status(),
			'2 more slides will be updated. Slide 5 of 7. 3 decided, 0 left.',
		);

		press('update-all');
		nodeassert.ok(status().startsWith('Every slide has a decision already.'));
	});

	it('steps between the conflicts and stops at both ends', function () {
		open([conflict('p2'), conflict('p5')]);
		const previous = find('.slide-link-compare-previous') as HTMLButtonElement;
		const next = find('.slide-link-compare-next') as HTMLButtonElement;

		nodeassert.equal(previous.disabled, true);
		nodeassert.equal(next.disabled, false);

		press('next');
		nodeassert.equal(currentSlide(), '5');
		nodeassert.equal(previous.disabled, false);
		nodeassert.equal(next.disabled, true);
		nodeassert.equal(
			find('.slide-link-compare-position').textContent,
			'Change 2 of 2',
		);
	});

	it('moves the focus to the slide on show when Next or Previous reaches an end', function () {
		open([conflict('p2'), conflict('p5')]);
		const previous = find('.slide-link-compare-previous') as HTMLButtonElement;
		const next = find('.slide-link-compare-next') as HTMLButtonElement;

		// Next can no longer be pressed on the last conflict, so the focus goes
		// to the rail entry of that conflict and the keys still reach the mode.
		next.focus();
		press('next');
		nodeassert.equal(next.disabled, true);
		nodeassert.equal(document.activeElement, railConflicts()[1]);

		previous.focus();
		press('previous');
		nodeassert.equal(previous.disabled, true);
		nodeassert.equal(document.activeElement, railConflicts()[0]);
	});

	it('writes the status line only when its text changes', function () {
		open([conflict('p2'), conflict('p5')]);
		const status = find('.slide-link-compare-status');
		const text = status.firstChild;

		// A draw that changes nothing the line says leaves its text node alone,
		// so a screen reader has nothing new to read. A slide with no conflict
		// changed, which draws the mode again.
		const waiting = tasks.length;
		listeners.get('invalidatepart')({ part: 'p7' });
		nodeassert.equal(tasks.length, waiting + 1);
		frame();
		nodeassert.equal(status.firstChild, text);

		press('next');
		nodeassert.notEqual(status.firstChild, text);
	});

	it('shows the slide of a rail entry that is clicked', function () {
		open([conflict('p2'), conflict('p5'), conflict('p6')]);
		railConflicts()[2].click();
		frame();
		nodeassert.equal(currentSlide(), '6');
		nodeassert.equal(previews[previews.length - 1][1], 5);
	});

	it('moves through the rail with the arrow keys and takes the focus along', function () {
		open([conflict('p2'), conflict('p5'), conflict('p6')]);

		key(railConflicts()[0], 'ArrowDown');
		nodeassert.equal(currentSlide(), '5');
		nodeassert.equal(document.activeElement, railConflicts()[1]);

		key(railConflicts()[1], 'End');
		nodeassert.equal(document.activeElement, railConflicts()[2]);

		key(railConflicts()[2], 'ArrowDown');
		nodeassert.equal(currentSlide(), '6');

		key(railConflicts()[2], 'Home');
		nodeassert.equal(document.activeElement, railConflicts()[0]);
	});

	it('steps with Page Down from a button and leaves the focus on it', function () {
		open([conflict('p2'), conflict('p5')]);
		const keep = find('.slide-link-compare-keep');
		keep.focus();

		key(keep, 'PageDown');
		nodeassert.equal(currentSlide(), '5');
		nodeassert.equal(document.activeElement, keep);

		key(keep, 'PageUp');
		nodeassert.equal(currentSlide(), '2');
	});

	it('lets no key reach the page under it', function () {
		open([conflict('p2')]);
		let reached = 0;
		const count = () => reached++;
		document.body.addEventListener('keydown', count);
		key(find('.slide-link-compare-keep'), 'a');
		document.body.removeEventListener('keydown', count);
		nodeassert.equal(reached, 0);
	});

	it('offers Apply only once every slide has a decision, and says how many are left', function () {
		open([conflict('p2'), conflict('p5')]);
		const apply = find('.slide-link-compare-apply');

		nodeassert.equal(apply.getAttribute('aria-disabled'), 'true');
		nodeassert.equal(
			document.getElementById(apply.getAttribute('aria-describedby'))
				.textContent,
			'Apply is available once every change has a decision.',
		);

		press('keep');
		press('apply');
		nodeassert.deepEqual(applied, []);
		nodeassert.equal(compare.isOpen(), true);
		nodeassert.equal(
			status(),
			'1 change has no decision yet. Decide it before you apply. ' +
				'Slide 5 of 7. 1 decided, 1 left.',
		);

		press('update');
		nodeassert.equal(apply.getAttribute('aria-disabled'), 'false');
		nodeassert.equal(apply.hasAttribute('aria-describedby'), false);
	});

	it('hands the decisions over when Apply is pressed, and stays open', function () {
		open([conflict('p2'), conflict('p5', 'gone')]);
		press('keep');
		press('update');

		press('apply');
		nodeassert.equal(applied.length, 1);
		nodeassert.deepEqual(Array.from(applied[0]), [
			['p2', 'keep'],
			['p5', 'update'],
		]);
		nodeassert.equal(compare.isOpen(), true);
		nodeassert.equal(left, 0);
		// Nothing is sent by the mode itself.
		nodeassert.ok(sent.every((message) => message.indexOf(' tile ') > 0));
	});

	it('offers only Exit while it waits, and says what it waits for', function () {
		open([conflict('p2'), conflict('p5')]);
		press('keep');
		find('.slide-link-compare-update').focus();

		compare.setBusy('Updating the slides of Sales deck.odp...');
		frame();
		nodeassert.equal(status(), 'Updating the slides of Sales deck.odp...');
		nodeassert.equal(
			find('.slide-link-compare-slides').getAttribute('aria-busy'),
			'true',
		);
		const exit = find('.slide-link-compare-exit');
		const buttons = Array.from(
			mode().querySelectorAll('button'),
		) as HTMLButtonElement[];
		nodeassert.ok(
			buttons.every((button) => button.disabled === (button !== exit)),
		);
		// The focus stays in the mode, on the one button that can be pressed.
		nodeassert.equal(document.activeElement, exit);

		// The other keys and commands of the mode do nothing.
		key(exit, 'PageUp');
		compare.decide('update');
		compare.apply();
		frame();
		nodeassert.equal(compare.isOpen(), true);
		nodeassert.deepEqual(applied, []);
		nodeassert.deepEqual(Array.from(compare.getDecisions().values()), [
			'keep',
			'',
		]);

		compare.setBusy('');
		frame();
		nodeassert.equal(
			find('.slide-link-compare-slides').getAttribute('aria-busy'),
			'false',
		);
		nodeassert.equal(
			(find('.slide-link-compare-keep') as HTMLButtonElement).disabled,
			false,
		);
		nodeassert.equal(
			document.activeElement,
			find('.slide-link-compare-rail-conflict[aria-current]'),
		);
		nodeassert.equal(
			status(),
			'Slide 2 will be kept as it is here. Slide 5 of 7. 1 decided, 1 left.',
		);
	});

	it('is left at once while it waits, with no question', function () {
		open([conflict('p2'), conflict('p5')]);
		press('keep');
		compare.setBusy('Checking the slides again...');
		frame();

		key(find('.slide-link-compare-exit'), 'Escape');
		nodeassert.deepEqual(questions, []);
		nodeassert.equal(mode(), null);
		nodeassert.equal(left, 1);
	});

	it('calls back once it is out of the page and the focus is back in the document', function () {
		const order: string[] = [];
		compare.afterClose(() => order.push('not open'));
		nodeassert.deepEqual(order, ['not open']);

		open([conflict('p2')]);
		compare.close();
		compare.afterClose(() => order.push('closed, focus ' + mapFocused));
		nodeassert.deepEqual(order, ['not open']);
		frame();
		nodeassert.deepEqual(order, ['not open', 'closed, focus 1']);
	});

	it('leaves with Exit at once when no decision is staged, and gives the page back', function () {
		open([conflict('p2'), conflict('p5')]);

		press('exit');
		nodeassert.deepEqual(questions, []);
		nodeassert.equal(mode(), null);
		nodeassert.equal(left, 1);
		nodeassert.equal(compare.isOpen(), false);
		nodeassert.equal(compare.getDecisions().size, 0);
		nodeassert.equal((container as any).inert, false);
		nodeassert.equal((bar as any).inert, false);
		nodeassert.equal(mapFocused, 1);
		nodeassert.ok(sent.every((message) => message.indexOf(' tile ') > 0));
	});

	// The button of the last question the mode asked is pressed.
	function answer(id: string): void {
		const asked = questions[questions.length - 1];
		asked[5].find((callback: any) => callback.id === id).func_();
		frame();
	}

	it('asks before it drops staged decisions, with Stay on the focus', function () {
		open([conflict('p2'), conflict('p5')]);
		press('keep');
		press('update');

		press('exit');
		nodeassert.equal(questions.length, 1);
		const asked = questions[0];
		nodeassert.equal(asked[1], 'Leave without applying?');
		nodeassert.equal(
			asked[2],
			'The decisions for 2 slides will be dropped, and no slide is updated.',
		);
		nodeassert.deepEqual(
			asked[4].map((button: any) => button.text),
			['Stay', 'Leave'],
		);
		nodeassert.equal(asked[7], 'response-cancel');
		nodeassert.equal(compare.isOpen(), true);

		// Stay keeps the mode and the decisions, and the focus is back in it.
		answer('response-cancel');
		nodeassert.equal(compare.isOpen(), true);
		nodeassert.equal(left, 0);
		nodeassert.equal(
			status(),
			'Slide 5 will be updated from the source. Slide 5 of 7. 2 decided, 0 left.',
		);
		nodeassert.equal(
			document.activeElement,
			find('.slide-link-compare-rail-conflict[aria-current]'),
		);

		// Escape asks the same, and Leave drops the decisions.
		key(railConflicts()[0], 'Escape');
		nodeassert.equal(questions.length, 2);
		answer('response-ok');
		nodeassert.equal(mode(), null);
		nodeassert.equal(left, 1);

		// Opened again, the mode starts with no decision.
		open([conflict('p2'), conflict('p5')]);
		nodeassert.equal(status(), 'Slide 2 of 7. 0 decided, 2 left.');
	});

	it('takes its question about leaving along when it is closed from outside', function () {
		open([conflict('p2'), conflict('p5')]);
		press('keep');
		press('exit');
		nodeassert.equal(questions.length, 1);

		compare.close();
		frame();
		nodeassert.deepEqual(closedModals, [
			'modal-dialog-slidelink-compare-leave',
		]);

		// A question that was answered is closed by its answer alone.
		open([conflict('p2'), conflict('p5')]);
		press('keep');
		press('exit');
		answer('response-cancel');
		compare.close();
		frame();
		nodeassert.equal(closedModals.length, 1);
	});

	it('names one slide in the question for one decision', function () {
		open([conflict('p2'), conflict('p5')]);
		press('keep');
		press('exit');
		nodeassert.equal(
			questions[0][2],
			'The decision for 1 slide will be dropped, and no slide is updated.',
		);
	});

	it('closes without a word to the one who opened it when it is closed from outside', function () {
		open([conflict('p2')]);
		press('keep');
		compare.close();
		frame();
		nodeassert.equal(mode(), null);
		nodeassert.equal(left, 0);
		nodeassert.deepEqual(questions, []);
		nodeassert.equal((container as any).inert, false);
	});

	it('follows slides that move, and keeps the decisions and the slide on show', function () {
		open([conflict('p2'), conflict('p5')]);
		press('keep');
		nodeassert.equal(currentSlide(), '5');
		railConflicts()[1].focus();

		// A slide is added at the front, so every slide is one further on.
		(app as any).impress.partList = ['new', ...parts].map((part) => ({
			part: part,
		}));
		nodeassert.equal(
			compare.setConflicts([conflict('p2'), conflict('p5')], ''),
			true,
		);
		frame();

		const rail = find('.slide-link-compare-rail ol');
		nodeassert.equal(rail.textContent, '12345678');
		nodeassert.deepEqual(
			railConflicts().map((entry) => entry.textContent),
			['3', '6'],
		);
		nodeassert.equal(currentSlide(), '6');
		nodeassert.equal(status(), 'Slide 6 of 8. 1 decided, 1 left.');
		nodeassert.equal(railConflicts()[0].dataset.decision, 'keep');
		// The focus was in the rail and is in the rail that was built anew.
		nodeassert.equal(document.activeElement, railConflicts()[1]);
		// The same slide is on show, so no picture is asked for again.
		nodeassert.equal(previews.length, 2);
	});

	it('drops a conflict that is gone and says so', function () {
		open([conflict('p2'), conflict('p5'), conflict('p6')]);
		press('keep');
		nodeassert.equal(currentSlide(), '5');

		// The slide on show is no conflict any more.
		nodeassert.equal(
			compare.setConflicts([conflict('p2'), conflict('p6')], ''),
			true,
		);
		frame();
		nodeassert.deepEqual(
			railConflicts().map((entry) => entry.textContent),
			['2', '6'],
		);
		nodeassert.equal(currentSlide(), '6');
		nodeassert.equal(
			status(),
			'1 change is no longer there to compare. Slide 6 of 7. 1 decided, 1 left.',
		);
		// The slide now on show has its pictures asked for.
		nodeassert.equal(previews[previews.length - 1][1], 5);
	});

	it('shows a new conflict with no decision and says what it is told', function () {
		open([conflict('p2')]);
		press('keep');

		nodeassert.equal(
			compare.setConflicts(
				[conflict('p2'), conflict('p4')],
				'The slides changed while you compared.',
			),
			true,
		);
		frame();
		nodeassert.deepEqual(Array.from(compare.getDecisions()), [
			['p2', 'keep'],
			['p4', ''],
		]);
		nodeassert.equal(
			status(),
			'The slides changed while you compared. Slide 2 of 7. 1 decided, 1 left.',
		);
		nodeassert.equal(
			find('.slide-link-compare-apply').getAttribute('aria-disabled'),
			'true',
		);
	});

	it('takes back the decision of a slide whose source slide is gone now', function () {
		open([conflict('p2')]);
		press('update');
		compare.setConflicts([conflict('p2', 'gone')], '');
		frame();
		nodeassert.deepEqual(Array.from(compare.getDecisions()), [['p2', '']]);
		nodeassert.equal(find('.slide-link-compare-update').textContent, 'Remove');
	});

	it('stays as it is when it is given no conflict it can show', function () {
		open([conflict('p2')]);
		press('keep');
		nodeassert.equal(compare.setConflicts([conflict('unknown')], ''), false);
		nodeassert.equal(compare.setConflicts([], ''), false);
		frame();
		nodeassert.equal(compare.isOpen(), true);
		nodeassert.deepEqual(Array.from(compare.getDecisions()), [['p2', 'keep']]);
	});

	it('takes back a staged update of a slide that changed again, and draws it again', function () {
		open([conflict('p2'), conflict('p5')]);
		press('update');
		press('keep');
		press('previous');
		const asked = previews.length;

		// The second slide changed: it was to be kept, so nothing is taken back.
		listeners.get('invalidatepart')({ part: 'p5' });
		frame();
		nodeassert.deepEqual(Array.from(compare.getDecisions().values()), [
			'update',
			'keep',
		]);
		nodeassert.equal(previews.length, asked);

		// The slide on show changed, and it was to be updated.
		listeners.get('invalidatepart')({ part: 'p2' });
		frame();
		nodeassert.deepEqual(Array.from(compare.getDecisions().values()), [
			'',
			'keep',
		]);
		nodeassert.equal(
			status(),
			'Slide 2 was changed again. Decide again. Slide 2 of 7. 1 decided, 1 left.',
		);
		nodeassert.equal(previews.length, asked + 1);
		nodeassert.equal(previews[asked][1], 1);
		nodeassert.equal(
			find('.slide-link-compare-apply').getAttribute('aria-disabled'),
			'true',
		);
	});

	it('takes back a staged update of a slide that changed while the conflicts were read again', function () {
		open([conflict('p2'), conflict('p5')]);
		press('update');
		press('update');

		compare.setBusy('Checking the slides again...');
		listeners.get('invalidatepart')({ part: 'p5' });
		frame();
		// Nothing changes while the mode waits, and the one who waits can ask.
		nodeassert.deepEqual(Array.from(compare.getDecisions().values()), [
			'update',
			'update',
		]);
		nodeassert.equal(compare.updateChangedWhileBusy(), true);

		compare.setBusy('');
		frame();
		nodeassert.deepEqual(Array.from(compare.getDecisions().values()), [
			'update',
			'',
		]);
		nodeassert.ok(
			status().startsWith('Slide 5 was changed again. Decide again.'),
		);
		nodeassert.equal(compare.updateChangedWhileBusy(), false);
	});

	it('keeps the staged updates of slides that change while the document is updated', function () {
		open([conflict('p2'), conflict('p5')]);
		press('update');
		press('update');

		compare.setBusy('Updating the slides of Sales deck.odp...', true);
		listeners.get('invalidatepart')({ part: 'p5' });
		listeners.get('invalidatepart')({ part: '' });
		nodeassert.equal(compare.updateChangedWhileBusy(), false);
		compare.setBusy('');
		frame();
		nodeassert.deepEqual(Array.from(compare.getDecisions().values()), [
			'update',
			'update',
		]);
	});

	it('takes back every staged update when every slide changed', function () {
		open([conflict('p2'), conflict('p5')]);
		press('update');
		press('update');
		listeners.get('invalidatepart')({ part: '' });
		frame();
		nodeassert.deepEqual(Array.from(compare.getDecisions().values()), ['', '']);
	});

	it('says how long ago the source was changed when the storage reports it', function () {
		open([conflict('p2')]);
		const changed = find('.slide-link-compare-changed') as HTMLTimeElement;
		nodeassert.equal(changed.hidden, true);
		nodeassert.equal(changed.textContent, '');
		compare.close();
		frame();

		const time = new Date(Date.now() - 2 * 86400 * 1000 - 5000).toISOString();
		sourceTimes.set('Sales deck.odp', time);
		open([conflict('p2')]);
		const shown = find('.slide-link-compare-changed') as HTMLTimeElement;
		nodeassert.equal(shown.hidden, false);
		nodeassert.equal(shown.textContent, 'changed 2 days ago');
		nodeassert.equal(shown.getAttribute('datetime'), time);
		nodeassert.equal(
			find('.slide-link-compare-slide.source .slide-link-compare-caption')
				.textContent,
			'Source: Sales deck.odp',
		);
	});

	it('shows no time for a text that is no time', function () {
		sourceTimes.set('Sales deck.odp', 'yesterday or so');
		open([conflict('p2')]);
		nodeassert.equal(find('.slide-link-compare-changed').hidden, true);
	});

	it('names its state for the eye only', function () {
		open([conflict('p2')]);
		const badge = find('.slide-link-compare-badge');
		nodeassert.equal(badge.textContent.trim(), 'Comparing');
		nodeassert.equal(badge.getAttribute('aria-hidden'), 'true');
	});

	it('leaves with Escape', function () {
		open([conflict('p2')]);
		key(railConflicts()[0], 'Escape');
		nodeassert.equal(mode(), null);
		nodeassert.equal(left, 1);
	});

	it('leaves alone a part of the page that was out of reach before', function () {
		(container as any).inert = true;
		open([conflict('p2')]);
		press('exit');
		nodeassert.equal((container as any).inert, true);
	});

	it('draws a source slide that the source sends as vector content', async function () {
		const savedFzstd = (window as any).fzstd;
		const savedDraw = VectorThumbnail.draw;
		const drawn: any[] = [];
		(window as any).fzstd = { decompress: (bytes: Uint8Array) => bytes };
		VectorThumbnail.draw = (thumbnail: any, width: number, height: number) => {
			drawn.push([thumbnail.type, width, height]);
			return Promise.resolve({
				toDataURL: () => 'data:image/png;base64,vector',
			} as any);
		};
		try {
			open([conflict('p2')]);
			listeners.get('remotedoccommandresult')({
				source: 'Sales deck.odp',
				textMsg: 'zstdvectorthumbnail: part=0 id=' + requestOf(sent[0]),
				imgBytes: new TextEncoder().encode('{"type":"vectorthumbnail"}'),
				imgIndex: 0,
			});
			await Promise.resolve();
			frame();
			nodeassert.deepEqual(drawn, [['vectorthumbnail', 800, 450]]);
			nodeassert.equal(slide('source').picture, 'data:image/png;base64,vector');
		} finally {
			(window as any).fzstd = savedFzstd;
			VectorThumbnail.draw = savedDraw;
		}
	});

	it('drops vector content that is drawn after a slide with no source slide came on show', async function () {
		const savedFzstd = (window as any).fzstd;
		const savedDraw = VectorThumbnail.draw;
		(window as any).fzstd = { decompress: (bytes: Uint8Array) => bytes };
		VectorThumbnail.draw = () =>
			Promise.resolve({
				toDataURL: () => 'data:image/png;base64,vector',
			} as any);
		try {
			open([conflict('p2'), conflict('p5', 'gone')]);
			listeners.get('remotedoccommandresult')({
				source: 'Sales deck.odp',
				textMsg: 'zstdvectorthumbnail: part=0 id=' + requestOf(sent[0]),
				imgBytes: new TextEncoder().encode('{"type":"vectorthumbnail"}'),
				imgIndex: 0,
			});
			// The user goes on before the picture is drawn. The slide now on
			// show asks its source for nothing.
			press('next');
			nodeassert.equal(sent.length, 1);
			await Promise.resolve();
			frame();
			nodeassert.equal(slide('source').picture, '');
			nodeassert.ok(
				slide('source').note.includes('no longer holds this slide'),
			);
		} finally {
			(window as any).fzstd = savedFzstd;
			VectorThumbnail.draw = savedDraw;
		}
	});

	it('stops waiting when the source answers with an error, and asks again when the source is back', function () {
		open([conflict('p2')]);
		listeners.get('remotedoccommandresult')({
			source: 'Sales deck.odp',
			textMsg: 'error: cmd=tile kind=failed',
		});
		frame();
		nodeassert.equal(
			slide('source').note,
			'The picture of the source slide is not available.',
		);

		linksChanged();
		frame();
		nodeassert.equal(sent.length, 2);
		nodeassert.equal(slide('source').note, 'Loading the source slide...');

		// The source goes away while its picture is awaited, and comes back.
		const listed = sourceSlides.get('g-p2');
		sourceSlides.delete('g-p2');
		linksChanged();
		frame();
		nodeassert.equal(
			slide('source').note,
			'The picture of the source slide is not available.',
		);
		sourceSlides.set('g-p2', listed);
		linksChanged();
		nodeassert.equal(sent.length, 3);
	});

	it('says whether it opened', function () {
		nodeassert.equal(
			compare.open([conflict('unknown')], () => left++),
			false,
		);
		nodeassert.equal(
			compare.open([conflict('p2')], () => left++),
			true,
		);
		nodeassert.equal(
			compare.open([conflict('p5')], () => left++),
			false,
		);
		frame();
		nodeassert.equal(currentSlide(), '2');
	});

	it('leaves at once on a page with no document area', function () {
		area.remove();
		open([conflict('p2')]);
		nodeassert.equal(compare.isOpen(), false);
		nodeassert.equal(left, 1);
		document.body.appendChild(area);
	});

	it('builds its rail anew when it is opened again before the page caught up', function () {
		open([conflict('p2'), conflict('p5'), conflict('p6')]);
		compare.exit();
		compare.open([conflict('p3')], () => left++);
		frame();
		nodeassert.deepEqual(
			railConflicts().map((entry) => entry.textContent),
			['3'],
		);
		nodeassert.equal((container as any).inert, true);
	});

	it('keeps the focus inside when a slide is pressed, so Escape still leaves', function () {
		open([conflict('p2')]);
		const pressed = new (window as any).MouseEvent('mousedown', {
			bubbles: true,
			cancelable: true,
		});
		find('.slide-link-compare-slide.deck').dispatchEvent(pressed);
		nodeassert.equal(pressed.defaultPrevented, true);
		nodeassert.equal(mode().getAttribute('tabindex'), '-1');

		const onButton = new (window as any).MouseEvent('mousedown', {
			bubbles: true,
			cancelable: true,
		});
		find('.slide-link-compare-keep').dispatchEvent(onButton);
		nodeassert.equal(onButton.defaultPrevented, false);
	});

	it('shows the name of a source as text', function () {
		const name = '<img src=x onerror=alert(1)>.odp';
		open([conflict('p2', 'gone', name)]);

		nodeassert.equal(find('.slide-link-compare-source').textContent, name);
		nodeassert.equal(
			find('.slide-link-compare-slide.source .slide-link-compare-caption')
				.textContent,
			'Source: ' + name,
		);
		nodeassert.ok(slide('source').note.startsWith(name));
		// The two slides are the only pictures.
		nodeassert.equal(mode().querySelectorAll('img').length, 2);
	});

	it('names the source of the slide on show when the conflicts come from two', function () {
		open([conflict('p2'), conflict('p5', 'changed', 'Support deck.odp')]);
		nodeassert.equal(
			find('.slide-link-compare-source').textContent,
			'Sales deck.odp',
		);

		press('next');
		nodeassert.equal(
			find('.slide-link-compare-source').textContent,
			'Support deck.odp',
		);
		nodeassert.ok(
			sent[1].startsWith(
				'remotedoccommand source=' + encodeURIComponent('Support deck.odp'),
			),
		);
	});

	it('asks a source that lists no slide to connect, once until it has listed them', function () {
		const listed = sourceSlides.get('g-p2');
		sourceSlides.delete('g-p2');
		open([conflict('p2'), conflict('p5')]);
		nodeassert.deepEqual(connected, ['Sales deck.odp']);

		// The link list changes while the source is on its way.
		linksChanged();
		linksChanged();
		nodeassert.deepEqual(connected, ['Sales deck.odp']);

		// The source has listed its slides, and went away again later.
		sourceSlides.set('g-p2', listed);
		linksChanged();
		frame();
		nodeassert.equal(sent.length, 1);
		sourceSlides.delete('g-p5');
		press('next');
		nodeassert.deepEqual(connected, ['Sales deck.odp', 'Sales deck.odp']);
	});

	it('goes on asking a source that cannot be connected now', function () {
		sourceSlides.delete('g-p2');
		connectable = false;
		open([conflict('p2')]);
		linksChanged();
		nodeassert.equal(connected.length, 2);
		nodeassert.equal(
			slide('source').note,
			'The picture of the source slide is not available.',
		);
	});

	// The source answers with vector content that is drawn as the given
	// function says.
	async function vectorAnswer(
		draw: () => Promise<any>,
		content: string = '{"type":"vectorthumbnail"}',
	): Promise<void> {
		const savedFzstd = (window as any).fzstd;
		const savedDraw = VectorThumbnail.draw;
		(window as any).fzstd = { decompress: (bytes: Uint8Array) => bytes };
		VectorThumbnail.draw = draw;
		try {
			listeners.get('remotedoccommandresult')({
				source: 'Sales deck.odp',
				textMsg: 'zstdvectorthumbnail: part=0 id=' + requestOf(sent[0]),
				imgBytes: new TextEncoder().encode(content),
				imgIndex: 0,
			});
			await Promise.resolve();
			await Promise.resolve();
			frame();
		} finally {
			(window as any).fzstd = savedFzstd;
			VectorThumbnail.draw = savedDraw;
		}
	}

	it('stops waiting for vector content that cannot be drawn, and asks again later', async function () {
		open([conflict('p2')]);
		await vectorAnswer(() => Promise.reject(new Error('no canvas')));
		nodeassert.equal(
			slide('source').note,
			'The picture of the source slide is not available.',
		);

		// A change of the links asks for the picture again.
		linksChanged();
		frame();
		nodeassert.equal(sent.length, 2);
		nodeassert.equal(slide('source').note, 'Loading the source slide...');
	});

	it('stops waiting for vector content that draws nothing or does not read', async function () {
		open([conflict('p2')]);
		await vectorAnswer(() => Promise.resolve(null));
		nodeassert.equal(
			slide('source').note,
			'The picture of the source slide is not available.',
		);
		compare.close();
		frame();

		sent = [];
		open([conflict('p2')]);
		await vectorAnswer(() => Promise.resolve(null), 'no JSON');
		nodeassert.equal(
			slide('source').note,
			'The picture of the source slide is not available.',
		);
	});
});
