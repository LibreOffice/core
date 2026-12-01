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

describe('TextPageVectorSection kept pixels', function () {
	// A page of 3000 by 6000 twips, which is 300 by 600 pixels at the scale of the tests.
	const rectangle = [0, 0, 3000, 6000];
	const scale = 0.1;
	// The margin the section keeps around a page, in pixels.
	const margin = 16;

	let section: any;
	let view: CanvasRecorder;
	// The contexts the pages were drawn into from their primitives, in order, and which
	// entries each draw took, undefined for all of them.
	let drawnInto: any[];
	let drawnEntries: any[];
	// How often each entry was changed in place, and the resource loads of every page.
	let edits: Map<any, number>;
	let resourceLoads: string;
	let savedSectionContainer: any;

	// A page with one entry that draws, whose box is given in twips of the page.
	function pageWithEntry(
		partId: string,
		x: number,
		y: number,
		width: number,
		height: number,
	): any {
		return {
			partId,
			mode: 0,
			version: 1,
			coordinates: 'entry',
			slideWidth: rectangle[2],
			slideHeight: rectangle[3],
			objects: new Map([
				[1, { id: 1, x, y, width, height, primitives: [{ type: 'group' }] }],
			]),
			order: [1],
		};
	}

	// A page whose entry lies well inside it.
	function page(partId: string): any {
		return pageWithEntry(partId, 100, 100, 1000, 1000);
	}

	// The section is made without its constructor, so it has no change listener. This does
	// what that listener would: answered is the ids of the objects an engine answer
	// replaced, an empty list for a local change, or nothing when anything may have changed.
	function announce(answered?: number[]): void {
		++section._changes;
		if (answered === undefined) ++section._changesOfAll;
	}

	function draw(
		data: any,
		origin: number[] = [0, 0],
		inView: string[] = [data.partId],
		atScale: number = scale,
	): boolean {
		return section._drawKeptPage(
			data.partId,
			data,
			origin,
			rectangle,
			atScale,
			new Set(inView),
		);
	}

	beforeEach(function () {
		ScratchCanvasStub.install();
		// Without a section container the paper has its default color.
		savedSectionContainer = app.sectionContainer;
		app.sectionContainer = undefined as any;

		drawnInto = [];
		drawnEntries = [];
		edits = new Map();
		resourceLoads = '0.0';
		view = new CanvasRecorder(1000, 800);
		// The section is made without its constructor, so it adds no listeners, which need the
		// whole view.
		section = Object.create(cool.TextPageVectorSection.prototype);
		section._kept = new Map();
		section._changesOfAll = 0;
		section._changes = 0;
		section.size = [1000, 800];
		section.context = view;
		section._manager = {
			renderTextPage: (context: any, _data: any, drawsEntry: any) => {
				drawnInto.push(context);
				drawnEntries.push(drawsEntry);
			},
			entryEdits: (entry: any) => edits.get(entry) ?? 0,
			resourceLoadsFor: () => resourceLoads,
		};
	});

	afterEach(function () {
		app.sectionContainer = savedSectionContainer;
		ScratchCanvasStub.uninstall();
	});

	it('copies the pixels of a page that did not change', function () {
		const data = page('p1');
		nodeassert.strictEqual(draw(data), true);
		nodeassert.strictEqual(draw(data), true);

		// The page was drawn from its primitives once, onto a canvas of its own.
		nodeassert.strictEqual(drawnInto.length, 1);
		nodeassert.strictEqual(ScratchCanvasStub.created.length, 1);
		nodeassert.strictEqual(drawnInto[0], ScratchCanvasStub.recorder(0));
		// Each redraw copied that canvas into the view.
		nodeassert.strictEqual(view.callsOf('drawImage').length, 2);
	});

	it('puts the page on the same part of a pixel as a direct draw', function () {
		const data = page('p1');
		draw(data, [10.5, 20.25]);

		// The canvas holds the page and a margin on each side.
		const canvas = ScratchCanvasStub.recorder(0);
		nodeassert.strictEqual(canvas.canvas.width, 333);
		nodeassert.strictEqual(canvas.canvas.height, 633);
		// The page starts in the canvas after the margin, at the fraction of a pixel it has in
		// the view.
		nodeassert.deepStrictEqual(canvas.findCall('translate')!.args, [
			margin + 0.5,
			margin + 0.25,
		]);
		nodeassert.deepStrictEqual(canvas.findCall('scale')!.args, [scale, scale]);
		// The canvas is copied to whole pixels, the margin to the left of and above the page.
		const copy = view.findCall('drawImage')!;
		nodeassert.deepStrictEqual(copy.args.slice(1), [10 - margin, 20 - margin]);
	});

	it('draws the page anew when what its pixels depend on changed', function () {
		const data = page('p1');
		draw(data);
		nodeassert.strictEqual(drawnInto.length, 1);

		// A change was announced that may have changed anything, such as a font that loaded.
		++section._changesOfAll;
		draw(data);
		nodeassert.strictEqual(drawnInto.length, 2);

		// The page arrived anew.
		const changed = page('p1');
		draw(changed);
		nodeassert.strictEqual(drawnInto.length, 3);

		// The zoom changed.
		draw(changed, [0, 0], ['p1'], 0.2);
		nodeassert.strictEqual(drawnInto.length, 4);

		// The page moved by a part of a pixel.
		draw(changed, [0.5, 0], ['p1'], 0.2);
		nodeassert.strictEqual(drawnInto.length, 5);

		// The page moved by whole pixels, which copies the same pixels elsewhere.
		draw(changed, [3.5, 7], ['p1'], 0.2);
		nodeassert.strictEqual(drawnInto.length, 5);
	});

	it('keeps no pixels of a page with an entry that reaches past its edge', function () {
		// The entry starts 200 twips left of the page, which is 20 pixels and more than half the
		// margin.
		const data = pageWithEntry('p1', -200, 100, 1000, 1000);
		nodeassert.strictEqual(draw(data), false);

		// Nothing was drawn, so that the page is drawn whole from its primitives.
		nodeassert.strictEqual(ScratchCanvasStub.created.length, 0);
		nodeassert.strictEqual(drawnInto.length, 0);
		nodeassert.strictEqual(view.callsOf('drawImage').length, 0);

		// The same holds past the right and the bottom edge.
		nodeassert.strictEqual(
			draw(pageWithEntry('p2', 2500, 100, 700, 1000)),
			false,
		);
		nodeassert.strictEqual(
			draw(pageWithEntry('p3', 100, 5500, 1000, 700)),
			false,
		);
	});

	it('keeps the pixels of a page with an entry just past its edge', function () {
		// The entry starts 50 twips left of the page, which is 5 pixels and inside the margin.
		const data = pageWithEntry('p1', -50, 100, 1000, 1000);
		nodeassert.strictEqual(draw(data), true);
		nodeassert.strictEqual(drawnInto.length, 1);
	});

	it('keeps no pixels of a page with an entry that has no box', function () {
		const data = page('p1');
		data.objects.get(1).width = undefined;
		nodeassert.strictEqual(draw(data), false);
		nodeassert.strictEqual(ScratchCanvasStub.created.length, 0);
	});

	it('keeps no pixels of a page larger than its budget', function () {
		// The budget is three times the pixels of the section.
		section.size = [100, 100];
		nodeassert.strictEqual(draw(page('p1')), false);
		nodeassert.strictEqual(ScratchCanvasStub.created.length, 0);
		nodeassert.strictEqual(drawnInto.length, 0);
	});

	it('gives up the pixels of a page out of view to make room', function () {
		// A kept page takes 332 by 632 pixels. The budget of 450000 pixels holds two of them.
		section.size = [500, 300];
		nodeassert.strictEqual(draw(page('p1')), true);
		nodeassert.strictEqual(draw(page('p2')), true);

		// The third page comes into view with the second, and the first is out of view.
		nodeassert.strictEqual(draw(page('p3'), [0, 0], ['p2', 'p3']), true);
		nodeassert.deepStrictEqual(Array.from(section._kept.keys()).sort(), [
			'p2',
			'p3',
		]);

		// With all three in view the third finds no room and keeps no pixels.
		section._kept.clear();
		draw(page('p1'), [0, 0], ['p1', 'p2', 'p3']);
		draw(page('p2'), [0, 0], ['p1', 'p2', 'p3']);
		nodeassert.strictEqual(draw(page('p3'), [0, 0], ['p1', 'p2', 'p3']), false);
	});

	describe('a page whose entries changed', function () {
		// Two entries, the first above the second, as two paragraphs.
		function twoEntries(): any {
			const data = pageWithEntry('p1', 100, 100, 1000, 1000);
			data.objects.set(2, {
				id: 2,
				x: 100,
				y: 3000,
				width: 1000,
				height: 500,
				primitives: [{ type: 'group' }],
			});
			data.order = [1, 2];
			return data;
		}

		// The rectangles the kept canvas was clipped to, as [x, y, width, height] in its pixels.
		function clippedTo(): number[][] {
			return ScratchCanvasStub.recorder(0)
				.callsOf('rect')
				.map((call: any) => call.args);
		}

		it('draws again only where a replaced entry drew and draws now', function () {
			const data = twoEntries();
			draw(data);
			nodeassert.strictEqual(drawnInto.length, 1);

			// An answer of the engine moved the second entry 200 twips down.
			data.objects.set(2, { ...data.objects.get(2), y: 3200 });
			announce([2]);
			nodeassert.strictEqual(draw(data), true);

			// The second entry alone was drawn again on the kept canvas, clipped to one
			// rectangle around where it drew and where it draws, half the margin around.
			nodeassert.strictEqual(ScratchCanvasStub.created.length, 1);
			nodeassert.strictEqual(drawnInto.length, 2);
			nodeassert.strictEqual(drawnInto[1], ScratchCanvasStub.recorder(0));
			const drawsEntry = drawnEntries[1];
			nodeassert.strictEqual(drawsEntry(data.objects.get(1)), false);
			nodeassert.strictEqual(drawsEntry(data.objects.get(2)), true);
			nodeassert.deepStrictEqual(clippedTo(), [[18, 308, 116, 86]]);
			nodeassert.strictEqual(view.callsOf('drawImage').length, 2);
		});

		it('grows to take in a shape it reaches, but not text', function () {
			const data = twoEntries();
			// A shape over the bottom of the second entry and below it, and text right above
			// the second entry.
			data.objects.set(3, {
				id: 3,
				x: 500,
				y: 3400,
				width: 500,
				height: 1000,
				primitives: [{ type: 'polygonHairline' }],
			});
			data.objects.set(4, {
				id: 4,
				x: 100,
				y: 2500,
				width: 1000,
				height: 480,
				primitives: [{ type: 'textSimplePortion' }],
			});
			data.order = [1, 2, 3, 4];
			draw(data);

			data.objects.set(2, { ...data.objects.get(2) });
			announce([2]);
			draw(data);
			// Down to the bottom of the shape, 4400 twips; the text above is cut.
			nodeassert.deepStrictEqual(clippedTo(), [[18, 308, 116, 156]]);
			const drawsEntry = drawnEntries[1];
			nodeassert.strictEqual(drawsEntry(data.objects.get(3)), true);
			nodeassert.strictEqual(drawsEntry(data.objects.get(4)), true);
			nodeassert.strictEqual(drawsEntry(data.objects.get(1)), false);
		});

		it('copies the pixels when no entry changed', function () {
			const data = twoEntries();
			draw(data);
			draw(data);
			nodeassert.strictEqual(drawnInto.length, 1);
		});

		it('compares the entries only after a change was announced', function () {
			const data = twoEntries();
			draw(data);
			// The redraws that other sections ask for copy the pixels without comparing.
			data.objects.set(2, { ...data.objects.get(2), y: 3200 });
			draw(data);
			nodeassert.strictEqual(drawnInto.length, 1);
			announce([2]);
			draw(data);
			nodeassert.strictEqual(drawnInto.length, 2);
		});

		it('draws the page whole when entries changed places', function () {
			const data = twoEntries();
			draw(data);
			data.order = [2, 1];
			announce([2]);
			draw(data);
			nodeassert.strictEqual(drawnInto.length, 2);
			nodeassert.strictEqual(drawnEntries[1], undefined);
		});

		it('draws again where an entry changed in place, with its typed text', function () {
			const data = twoEntries();
			// A line of text 700 twips below the top of the entry, beyond its box of 500.
			data.objects.get(2).primitives = [
				{
					type: 'textSimplePortion',
					matrix: [1, 0, 0, 1, 0, 700],
					advances: [100, 100],
					lineAscent: 200,
					lineHeight: 300,
				},
			];
			draw(data);

			// Typing predicted here changed the entry in place.
			edits.set(data.objects.get(2), 1);
			announce([]);
			draw(data);
			nodeassert.strictEqual(drawnInto.length, 2);
			// Where the entry draws now, which takes in the line down to 3800 twips.
			nodeassert.deepStrictEqual(clippedTo(), [[18, 308, 116, 96]]);
		});

		it('draws the page whole when typed text is rotated', function () {
			const data = twoEntries();
			data.objects.get(2).primitives = [
				{
					type: 'textSimplePortion',
					matrix: [0, 1, -1, 0, 0, 700],
					advances: [100],
					lineAscent: 200,
					lineHeight: 300,
				},
			];
			draw(data);
			edits.set(data.objects.get(2), 1);
			announce([]);
			draw(data);
			nodeassert.strictEqual(drawnInto.length, 2);
			nodeassert.strictEqual(drawnEntries[1], undefined);
		});

		it('draws the page whole when an image or font it names loaded', function () {
			const data = twoEntries();
			draw(data);
			resourceLoads = '0.1';
			draw(data);
			nodeassert.strictEqual(drawnInto.length, 2);
			nodeassert.strictEqual(drawnEntries[1], undefined);
		});
	});

	it('keeps the pixels of the wanted pages only', function () {
		draw(page('p1'));
		draw(page('p2'));
		section._keepPixelsOf(new Set(['p2']));
		nodeassert.deepStrictEqual(Array.from(section._kept.keys()), ['p2']);
	});
});
