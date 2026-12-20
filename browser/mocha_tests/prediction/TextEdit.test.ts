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

describe('text prediction text edits', function () {
	const {
		measure,
		objectAt,
		makeSlide,
		runOf,
		makeFieldSlide,
		makeTwoRunSlide,
		runsOf,
		makeTwoObjectSlide,
		makeSharedWrapSlide,
		wrapRun,
		makeWrapSlide,
	} = predictionTest;

	it('appends a character typed at the trailing edge of a run', function () {
		const data = makeSlide('Hi');
		// "Hi" spans 1000..1200, and the caret is at its end.
		const { advance } = predictionTest.predictTextInsert(
			data,
			1200,
			1800,
			2050,
			'a',
			measure,
		);
		nodeassert.strictEqual(advance, 100);
		nodeassert.strictEqual(runOf(data).text, 'Hia');
		nodeassert.strictEqual(runOf(data).textLength, 3);
	});

	it('leaves newlines to the server', function () {
		const data = makeSlide('Hi');
		const { advance } = predictionTest.predictTextInsert(
			data,
			1200,
			1800,
			2050,
			'\n',
			measure,
		);
		nodeassert.strictEqual(advance, 0);
		nodeassert.strictEqual(runOf(data).text, 'Hi');
	});

	it('leaves tabs to the server', function () {
		// A tab advances to a tab stop the client does not know.
		const data = makeSlide('Hi');
		const { advance } = predictionTest.predictTextInsert(
			data,
			1200,
			1800,
			2050,
			'\t',
			measure,
		);
		nodeassert.strictEqual(advance, 0);
		nodeassert.strictEqual(runOf(data).text, 'Hi');
	});

	it('leaves text typed right to left to the server', function () {
		const data = makeSlide('Hi');
		const { advance } = predictionTest.predictTextInsert(
			data,
			1200,
			1800,
			2050,
			'\u05d0',
			measure,
		);
		nodeassert.strictEqual(advance, 0);
		nodeassert.strictEqual(runOf(data).text, 'Hi');
	});

	it('leaves typing in a paragraph written right to left to the server', function () {
		// The prediction places text from the left, and this paragraph runs from the right.
		const data = makeSlide('ab \u05d0\u05d1');
		const { advance } = predictionTest.predictTextInsert(
			data,
			1200,
			1800,
			2050,
			'c',
			measure,
		);
		nodeassert.strictEqual(advance, 0);
		nodeassert.strictEqual(runOf(data).text, 'ab \u05d0\u05d1');
	});

	it('leaves deletions in a paragraph written right to left to the server', function () {
		const data = makeSlide('ab \u05d0\u05d1');
		const result = predictionTest.predictTextDelete(
			data,
			1500,
			1800,
			2050,
			1,
			0,
			measure,
		);
		nodeassert.strictEqual(result.removed, 0);
		nodeassert.strictEqual(runOf(data).text, 'ab \u05d0\u05d1');
	});

	it('inserts in the middle of a run', function () {
		const data = makeSlide('Helo');
		// "Helo" spans 1000..1400. A caret at 1300 is between 'l' and 'o'.
		const { advance } = predictionTest.predictTextInsert(
			data,
			1300,
			1800,
			2050,
			'l',
			measure,
		);
		nodeassert.strictEqual(advance, 100);
		nodeassert.strictEqual(runOf(data).text, 'Hello');
		nodeassert.strictEqual(runOf(data).textLength, 5);
	});

	it('moves the caret back by the server width of the deleted character', function () {
		const data = makeSlide('abc');
		runOf(data).advances = [150, 100, 170];
		// Caret at the end (x = 1420). Backspace removes 'c', which is 170 wide by the
		// advances, not the stub's 100.
		const result = predictionTest.predictTextDelete(
			data,
			1420,
			1800,
			2050,
			1,
			0,
			measure,
		);
		nodeassert.strictEqual(result.removed, 1);
		nodeassert.strictEqual(result.caretShift, -170);
		nodeassert.strictEqual(runOf(data).text, 'ab');
	});

	it('keeps the widths of the remaining characters after a deletion', function () {
		const data = makeSlide('abc');
		runOf(data).advances = [150, 100, 170];
		// Backspace at x = 1250 removes 'b'. Its 100-twip entry drops out and the entry
		// after it stays as it is.
		const result = predictionTest.predictTextDelete(
			data,
			1250,
			1800,
			2050,
			1,
			0,
			measure,
		);
		nodeassert.strictEqual(result.removed, 1);
		nodeassert.strictEqual(runOf(data).text, 'ac');
		nodeassert.deepStrictEqual(runOf(data).advances, [150, 170]);
	});

	it('gives a typed character a width scaled to the server widths of the run', function () {
		const data = makeSlide('ab');
		// The server advances are half the stub's 100 per character, so the typed character
		// enters the advances at 50.
		runOf(data).advances = [50, 50];
		// Caret after 'a' (x = 1050).
		const { advance } = predictionTest.predictTextInsert(
			data,
			1050,
			1800,
			2050,
			'x',
			measure,
		);
		nodeassert.strictEqual(advance, 50);
		nodeassert.strictEqual(runOf(data).text, 'axb');
		nodeassert.deepStrictEqual(runOf(data).advances, [50, 50, 50]);
	});

	it('deletes a whole surrogate pair for one backspace', function () {
		// 'a' followed by a character of two UTF-16 units, three units in all.
		const data = makeSlide('a\u{1F600}');
		// Caret at the end (x = 1300). One backspace, counted in code points, removes both
		// units of the pair.
		const result = predictionTest.predictTextDelete(
			data,
			1300,
			1800,
			2050,
			1,
			0,
			measure,
		);
		nodeassert.strictEqual(result.removed, 2);
		nodeassert.strictEqual(runOf(data).text, 'a');
	});

	it('leaves text that measures to no width to the server', function () {
		const data = makeSlide('Hi');
		const zeroMeasure: cool.TextRunMeasure = () => 0;
		const { advance } = predictionTest.predictTextInsert(
			data,
			1000,
			1800,
			2050,
			'a',
			zeroMeasure,
		);
		nodeassert.strictEqual(advance, 0);
		nodeassert.strictEqual(runOf(data).text, 'Hi');
	});

	it('types at a paragraph index after a field', function () {
		// Index 13, the end of " today", maps through the runs that carry the paragraph
		// text. The field keeps its text and window.
		const data = makeFieldSlide();
		const { advance } = predictionTest.predictTextInsert(
			data,
			2300,
			1800,
			2050,
			'x',
			measure,
			{
				paragraph: 0,
				index: 13,
			},
		);
		nodeassert.strictEqual(advance, 100);
		const runs = runsOf(data);
		nodeassert.strictEqual(cool.visibleText(runs[0]), 'Visit ');
		nodeassert.strictEqual(runs[1].text, 'example.com');
		nodeassert.strictEqual(runs[1].textPosition, 0);
		nodeassert.strictEqual(cool.visibleText(runs[2]), ' todayx');
		nodeassert.strictEqual(runs[0].text, 'Visit \u0001 todayx');
	});

	it('shifts a field run along the line when typing before it', function () {
		// Typing at index 6, the end of "Visit ", grows that run and moves the field and "
		// today" right by the typed width. The field's window stays, and the run after it
		// still names the same characters.
		const data = makeFieldSlide();
		const { advance } = predictionTest.predictTextInsert(
			data,
			1600,
			1800,
			2050,
			'x',
			measure,
			{
				paragraph: 0,
				index: 6,
			},
		);
		nodeassert.strictEqual(advance, 100);
		const runs = runsOf(data);
		nodeassert.strictEqual(cool.visibleText(runs[0]), 'Visit x');
		nodeassert.strictEqual(runs[1].text, 'example.com');
		nodeassert.strictEqual(runs[1].matrix[4], 700);
		nodeassert.strictEqual(runs[2].textPosition, 8);
		nodeassert.strictEqual(runs[2].matrix[4], 1800);
		nodeassert.strictEqual(cool.visibleText(runs[2]), ' today');
	});

	it('keeps a field run untouched when editing next to it', function () {
		// An insert found by the caret pixels, at the end of "Visit ", edits the paragraph
		// text. The field run keeps its text and window.
		const data = makeFieldSlide();
		const { advance } = predictionTest.predictTextInsert(
			data,
			1600,
			1800,
			2050,
			'x',
			measure,
		);
		nodeassert.strictEqual(advance, 100);
		const runs = runsOf(data);
		nodeassert.strictEqual(cool.visibleText(runs[0]), 'Visit x');
		nodeassert.strictEqual(runs[1].text, 'example.com');
		nodeassert.strictEqual(runs[1].textPosition, 0);
		// The following text run's window shifts with the paragraph text.
		nodeassert.strictEqual(runs[2].textPosition, 8);
		nodeassert.strictEqual(cool.visibleText(runs[2]), ' today');
	});

	it('shifts the following run right when inserting to its left', function () {
		const data = makeTwoRunSlide('Hi', 'Yo');
		// Caret in the left run (x = 1100). "Yo", at translateX = 200, moves right by the
		// inserted character's width.
		const { advance } = predictionTest.predictTextInsert(
			data,
			1100,
			1800,
			2050,
			'a',
			measure,
		);
		nodeassert.strictEqual(advance, 100);
		nodeassert.strictEqual(runsOf(data)[0].text, 'Hai');
		nodeassert.strictEqual(runsOf(data)[1].matrix[4], 300);
	});

	it('types into the last run of a line with several runs', function () {
		const data = makeTwoRunSlide('Hi', 'Yo');
		// Caret inside the right run, with no run after it on the line.
		const { advance } = predictionTest.predictTextInsert(
			data,
			1300,
			1800,
			2050,
			'a',
			measure,
		);
		nodeassert.strictEqual(advance, 100);
		nodeassert.strictEqual(runsOf(data)[1].text, 'Yao');
	});

	it('removes the character before the caret on backspace', function () {
		const data = makeSlide('Hello');
		// Caret at the end (x = 1500). Backspace moves the caret left by one character's
		// width.
		const result = predictionTest.predictTextDelete(
			data,
			1500,
			1800,
			2050,
			1,
			0,
			measure,
		);
		nodeassert.strictEqual(result.removed, 1);
		nodeassert.strictEqual(result.caretShift, -100);
		nodeassert.strictEqual(runOf(data).text, 'Hell');
		nodeassert.strictEqual(runOf(data).textLength, 4);
	});

	it('removes the character after the caret on forward delete', function () {
		const data = makeSlide('Hello');
		// Caret before the second 'l' (x = 1200). Forward delete leaves the caret in place,
		// since nothing before it was removed.
		const result = predictionTest.predictTextDelete(
			data,
			1200,
			1800,
			2050,
			0,
			1,
			measure,
		);
		nodeassert.strictEqual(result.removed, 1);
		nodeassert.strictEqual(result.caretShift, 0);
		nodeassert.strictEqual(runOf(data).text, 'Helo');
	});

	it('defers a backspace at the start of a run to the server', function () {
		const data = makeSlide('Hello');
		// Caret at the run start (x = 1000): the deletion crosses the boundary.
		const result = predictionTest.predictTextDelete(
			data,
			1000,
			1800,
			2050,
			1,
			0,
			measure,
		);
		nodeassert.strictEqual(result.removed, 0);
		nodeassert.strictEqual(runOf(data).text, 'Hello');
	});

	it('shifts the following run left when deleting', function () {
		const data = makeTwoRunSlide('Hi', 'Yo');
		// Backspace inside the left run (caret x = 1100) removes 'H'. "Yo" moves left by
		// the removed width, from translateX = 200 to 100.
		const result = predictionTest.predictTextDelete(
			data,
			1100,
			1800,
			2050,
			1,
			0,
			measure,
		);
		nodeassert.strictEqual(result.removed, 1);
		nodeassert.strictEqual(runsOf(data)[0].text, 'i');
		nodeassert.strictEqual(runsOf(data)[1].matrix[4], 100);
	});

	it('does not shift runs that belong to another object', function () {
		const data = makeTwoObjectSlide();
		// The second box shares the line further right and stays in place.
		const { advance } = predictionTest.predictTextInsert(
			data,
			1100,
			1800,
			2050,
			'x',
			measure,
		);
		nodeassert.strictEqual(advance, 100);
		const objects = [objectAt(data, 0), objectAt(data, 1)];
		nodeassert.strictEqual(objects[0].primitives[0].children[0].text, 'AxB');
		nodeassert.strictEqual(objects[1].primitives[0].children[0].matrix[4], 0);
	});

	it('shifts the next run by the typed width under a scaled transform', function () {
		// 'x' is 100 local twips wide. The doubling transform makes that 200 slide twips,
		// and "Yo" moves from local x 200 to 300.
		const data = predictionTest.makeScaledSlide();
		const { advance } = predictionTest.predictTextInsert(
			data,
			1390,
			1800,
			2050,
			'x',
			measure,
		);
		nodeassert.strictEqual(advance, 200);
		const runs = predictionTest.runsOf(data);
		nodeassert.strictEqual(runs[0].text, 'Hix');
		nodeassert.strictEqual(runs[1].matrix[4], 300);
	});

	it('moves the caret back by the deleted width under a scaled transform', function () {
		// Backspace at the end of "Hi" removes 'i', 100 local twips and 200 slide twips.
		const data = predictionTest.makeScaledSlide();
		const result = predictionTest.predictTextDelete(
			data,
			1390,
			1800,
			2050,
			1,
			0,
			measure,
		);
		nodeassert.strictEqual(result.removed, 1);
		nodeassert.strictEqual(result.caretShift, -200);
		nodeassert.strictEqual(predictionTest.runsOf(data)[1].matrix[4], 100);
	});

	it('scales typed text by the letters of a run whose spaces are stretched', function () {
		// The server stretched the space of "a b" to 300. Its letters are 50 against the
		// browser's 100, so a typed 'x' is 50 wide.
		const data = makeSlide('a b');
		runOf(data).advances = [50, 300, 50];
		const { advance } = predictionTest.predictTextInsert(
			data,
			1400,
			1800,
			2050,
			'x',
			measure,
		);
		nodeassert.strictEqual(advance, 50);
	});

	it('removes characters from both runs when a forward delete crosses into the next run', function () {
		// "abc" and "def" are two runs on one line sharing the buffer. Deleting two
		// characters forward from offset 2 removes 'c' and 'd', so the second window
		// shrinks and moves.
		const data = makeSharedWrapSlide(
			'abcdef',
			[
				{ start: 0, length: 3, translateY: 0 },
				{ start: 3, length: 3, translateY: 0, weight: 7 },
			],
			2000,
		);
		const result = predictionTest.predictTextDelete(
			data,
			1200,
			1800,
			2050,
			0,
			2,
			measure,
			{
				paragraph: 0,
				index: 2,
			},
		);
		nodeassert.strictEqual(result.removed, 2);
		nodeassert.strictEqual(result.removedBefore, 0);
		const runs = runsOf(data);
		nodeassert.strictEqual(runs.map(cool.visibleText).join('|'), 'ab|ef');
		nodeassert.strictEqual(runs[0].text, 'abef');
		nodeassert.strictEqual(runs[1].textPosition, 2);
		nodeassert.strictEqual(runs[1].weight, 7);
		// The second run follows the first directly on the same line.
		nodeassert.strictEqual(runs[1].matrix[4], 200);
	});

	// One line of text in an 800 wide area of a box at (1000, 2000), placed by the alignment
	// as the server places it. Each character is 100 wide.
	function alignedLine(text: string, align: string): cool.VectorPrimitivesData {
		const width = text.length * 100;
		const left =
			align === 'center' ? (800 - width) / 2
			: align === 'right' ? 800 - width
			: 0;
		return makeWrapSlide([
			wrapRun(text, left, 0, { width: 800, lineHeight: 400, align }),
		]);
	}

	it('keeps a centered line centered when a character is typed at its end', function () {
		// "ab" spans local 300..500, so its end is at slide x 1500.
		const data = alignedLine('ab', 'center');
		const typed = predictionTest.predictTextInsert(
			data,
			1500,
			1800,
			2050,
			'x',
			measure,
		);
		const runs = runsOf(data);
		nodeassert.strictEqual(cool.visibleText(runs[0]), 'abx');
		nodeassert.strictEqual(runs[0].matrix[4], 250);
		// The caret follows the typed character by half its width, as the line grew to
		// both sides.
		nodeassert.strictEqual(typed.caretShift, 50);
	});

	it('keeps a centered line centered when a character is typed in its middle', function () {
		// "ab" and "cd" are two runs of one line, 400 wide in all, from local 200.
		const data = makeWrapSlide([
			{
				...wrapRun('abcd', 200, 0, {
					width: 800,
					lineHeight: 400,
					align: 'center',
				}),
				textLength: 2,
			},
			{
				...wrapRun('abcd', 400, 0, {
					width: 800,
					lineHeight: 400,
					align: 'center',
				}),
				textPosition: 2,
				textLength: 2,
				weight: 7,
			},
		]);
		predictionTest.predictTextInsert(data, 1400, 1800, 2050, 'x', measure);
		const runs = runsOf(data);
		// The line grows by 100 to both sides: "abx" from local 150, "cd" from 450.
		nodeassert.strictEqual(runs[0].matrix[4], 150);
		nodeassert.strictEqual(runs[1].matrix[4], 450);
	});

	it('keeps a centered line centered when a character is deleted', function () {
		const data = alignedLine('abc', 'center');
		const deleted = predictionTest.predictTextDelete(
			data,
			1550,
			1800,
			2050,
			1,
			0,
			measure,
		);
		const runs = runsOf(data);
		nodeassert.strictEqual(cool.visibleText(runs[0]), 'ab');
		nodeassert.strictEqual(runs[0].matrix[4], 300);
		nodeassert.strictEqual(deleted.caretShift, -50);
	});

	// "ab " on one centered line of an 800 wide area, placed by the width of "ab" alone, as the
	// server places a centered line that ends in spaces. "ab" spans local 300..500 and the
	// space ends at slide x 1600.
	function centeredWithTrailingSpace(): cool.VectorPrimitivesData {
		return makeWrapSlide([
			wrapRun('ab ', 300, 0, { width: 800, lineHeight: 400, align: 'center' }),
		]);
	}

	it('leaves a centered line in place when a space is typed at its end', function () {
		const data = alignedLine('ab', 'center');
		const typed = predictionTest.predictTextInsert(
			data,
			1500,
			1800,
			2050,
			' ',
			measure,
		);
		const runs = runsOf(data);
		nodeassert.strictEqual(cool.visibleText(runs[0]), 'ab ');
		nodeassert.strictEqual(runs[0].matrix[4], 300);
		// The caret moves past the whole space.
		nodeassert.strictEqual(typed.caretShift, 100);
	});

	it('centers a line with the spaces before a character typed after them', function () {
		const data = centeredWithTrailingSpace();
		const typed = predictionTest.predictTextInsert(
			data,
			1600,
			1800,
			2050,
			'x',
			measure,
		);
		const runs = runsOf(data);
		// "ab x" is 400 wide, so it starts at local 200, and its end stays at slide x 1600.
		nodeassert.strictEqual(cool.visibleText(runs[0]), 'ab x');
		nodeassert.strictEqual(runs[0].matrix[4], 200);
		nodeassert.strictEqual(typed.caretShift, 0);
	});

	it('leaves a centered line in place when the space at its end is deleted', function () {
		const data = centeredWithTrailingSpace();
		const deleted = predictionTest.predictTextDelete(
			data,
			1600,
			1800,
			2050,
			1,
			0,
			measure,
		);
		const runs = runsOf(data);
		nodeassert.strictEqual(cool.visibleText(runs[0]), 'ab');
		nodeassert.strictEqual(runs[0].matrix[4], 300);
		nodeassert.strictEqual(deleted.caretShift, -100);
	});

	// A box at (1000, 2000), anchored as given, with two paragraph nodes: "aaa bbb", which
	// fills the 700 wide area, and "ccc" below. Left-aligned unless another alignment is given.
	function anchoredBox(
		verticalAnchor: string,
		align = 'left',
	): cool.VectorPrimitivesData {
		const options = { width: 700, lineHeight: 400, align };
		const first = { ...wrapRun('aaa bbb', 0, 0, options), verticalAnchor };
		const second = {
			...wrapRun('ccc', 0, 400, options),
			paragraph: 1,
			verticalAnchor,
		};
		return predictionTest.paragraphsPart([[first], [second]]);
	}

	// Types the text at the end of "aaa bbb", which wraps it to a second line.
	function typeAtTheEndOfTheFirstParagraph(
		data: cool.VectorPrimitivesData,
		text: string,
	): void {
		nodeassert.ok(
			predictionTest.applyAt(data, { paragraph: 0, index: 7 }, { text }),
		);
	}

	// The paragraph nodes of the text in anchoredBox.
	function paragraphNodes(data: cool.VectorPrimitivesData): any[] {
		return objectAt(data, 0).primitives[0].children[0].children;
	}

	// How far the paragraph at the index was moved down in all, in the twips of the box.
	function paragraphMove(
		data: cool.VectorPrimitivesData,
		index: number,
	): number {
		let move = 0;
		let node = paragraphNodes(data)[index].children[0];
		while (node.type === 'transform') {
			move += node.matrix[5];
			node = node.children[0];
		}
		return move;
	}

	it('moves the text of a box anchored in the middle up by half the line a paragraph gains', function () {
		const data = anchoredBox('middle');
		typeAtTheEndOfTheFirstParagraph(data, 'x');
		// The first paragraph now takes two lines of 400, and the text stays centered in
		// the box, so the second paragraph moves down by the other half.
		nodeassert.strictEqual(paragraphMove(data, 0), -200);
		nodeassert.strictEqual(paragraphMove(data, 1), 200);
	});

	it('moves the paragraphs below down by the line a paragraph gains in a box anchored at the top', function () {
		const data = anchoredBox('top');
		typeAtTheEndOfTheFirstParagraph(data, 'x');
		nodeassert.strictEqual(paragraphMove(data, 0), 0);
		nodeassert.strictEqual(paragraphMove(data, 1), 400);
	});

	// A text box and the run of its empty line.
	interface EmptyLineBox {
		data: cool.VectorPrimitivesData;
		empty: any;
	}

	// A box anchored in the middle whose first paragraph is an empty line, 500 high with an
	// ascent of 400. With text the line is 400 high with an ascent of 300, and its caret starts
	// 100 above it. "ccc" is the second paragraph.
	function emptyLineBox(): EmptyLineBox {
		const data = anchoredBox('middle');
		const empty = paragraphNodes(data)[0].children[0].children[0];
		Object.assign(empty, {
			text: '',
			textLength: 0,
			lineHeight: 500,
			lineAscent: 400,
			lineHeightWithText: 400,
			lineAscentWithText: 300,
			caretTopWithText: -100,
			caretHeightWithText: 500,
		});
		return { data, empty };
	}

	it('gives an empty line the line it takes with text when a character is typed into it', function () {
		const { data, empty: typed } = emptyLineBox();
		nodeassert.ok(
			predictionTest.applyAt(data, { paragraph: 0, index: 0 }, { text: 'x' }),
		);

		nodeassert.strictEqual(typed.text, 'x');
		nodeassert.strictEqual(typed.lineHeight, 400);
		nodeassert.strictEqual(typed.lineAscent, 300);
		nodeassert.strictEqual(typed.caretTop, -100);
		nodeassert.strictEqual(typed.caretHeight, 500);
		nodeassert.strictEqual(typed.lineHeightWithText, undefined);
		// The baseline moves up with the smaller ascent.
		nodeassert.strictEqual(typed.matrix[5], -100);
		// The line is 100 shorter, and the text stays centered in the box, so the first
		// paragraph moves down by half of that and the second one up by the other half.
		nodeassert.strictEqual(paragraphMove(data, 0), 50);
		nodeassert.strictEqual(paragraphMove(data, 1), -50);
	});

	it('keeps a right-aligned line at its right edge when a character is typed or deleted', function () {
		const data = alignedLine('ab', 'right');
		const typed = predictionTest.predictTextInsert(
			data,
			1800,
			1800,
			2050,
			'x',
			measure,
		);
		nodeassert.strictEqual(runsOf(data)[0].matrix[4], 500);
		// The caret stays at the right edge, where the typed character ends.
		nodeassert.strictEqual(typed.caretShift, 0);
		const deleted = predictionTest.predictTextDelete(
			data,
			1800,
			1800,
			2050,
			1,
			0,
			measure,
		);
		nodeassert.strictEqual(runsOf(data)[0].matrix[4], 600);
		nodeassert.strictEqual(deleted.caretShift, 0);
	});
	// The text runs of the paragraph node at the index.
	function runsIn(data: cool.VectorPrimitivesData, index: number): any[] {
		return cool.TextRun.collect(paragraphNodes(data)[index].children).map(
			(run) => run.primitive,
		);
	}

	// Breaks the paragraph at the logical caret of the text in anchoredBox.
	function breakAt(
		data: cool.VectorPrimitivesData,
		logical: cool.LogicalCaret,
	): cool.AppliedChange | null {
		return predictionTest.applyAt(data, logical, { paragraphBreak: true });
	}

	// Puts a bullet in front of the text of the paragraph at the index of the text in
	// anchoredBox.
	function addBullet(data: cool.VectorPrimitivesData, index: number): void {
		const line = paragraphNodes(data)[index].children[0];
		line.children.unshift({
			type: 'textHierarchyBullet',
			children: [{ ...line.children[0], text: '*', textLength: 1 }],
		});
	}

	it('puts an empty paragraph below the line where Enter is pressed at the end of a paragraph', function () {
		const data = anchoredBox('top');
		const applied = breakAt(data, { paragraph: 1, index: 3 });
		nodeassert.ok(applied);
		nodeassert.deepStrictEqual(applied.caretAfter, {
			paragraph: 2,
			index: 0,
			atEnd: false,
		});

		nodeassert.strictEqual(paragraphNodes(data).length, 3);
		const [empty] = runsIn(data, 2);
		nodeassert.strictEqual(empty.paragraph, 2);
		nodeassert.strictEqual(cool.visibleText(empty), '');
		// "ccc" is on the line at 400, and the new paragraph on the line below it.
		nodeassert.deepStrictEqual(empty.matrix, [1, 0, 0, 1, 0, 800]);
	});

	it('moves the text after the caret to a new paragraph, and the paragraphs below down', function () {
		const data = anchoredBox('top');
		nodeassert.ok(breakAt(data, { paragraph: 0, index: 4 }));

		const [before] = runsIn(data, 0);
		nodeassert.strictEqual(cool.visibleText(before), 'aaa ');
		const [after] = runsIn(data, 1);
		nodeassert.strictEqual(after.text, 'bbb');
		nodeassert.strictEqual(after.paragraph, 1);
		nodeassert.deepStrictEqual(after.matrix, [1, 0, 0, 1, 0, 400]);
		// "ccc" is the third paragraph now, one line further down.
		const [moved] = runsIn(data, 2);
		nodeassert.strictEqual(moved.text, 'ccc');
		nodeassert.strictEqual(moved.paragraph, 2);
		nodeassert.strictEqual(paragraphMove(data, 2), 400);
	});

	it('puts the space that the engine names between the two halves of the only paragraph', function () {
		const options = { width: 700, lineHeight: 400, align: 'left' };
		const only = {
			...wrapRun('aaa bbb', 0, 0, options),
			verticalAnchor: 'top',
			paragraphBreakSpace: 150,
		};
		const data = predictionTest.paragraphsPart([[only]]);
		nodeassert.ok(breakAt(data, { paragraph: 0, index: 4 }));

		const [after] = runsIn(data, 1);
		nodeassert.strictEqual(after.text, 'bbb');
		// One line of 400 and the space of 150 lie above the new paragraph.
		nodeassert.deepStrictEqual(after.matrix, [1, 0, 0, 1, 0, 550]);
		// The new paragraph names the same space for a break in it.
		nodeassert.strictEqual(after.paragraphBreakSpace, 150);
	});

	it('moves the text of a box anchored in the middle up by half the new paragraph', function () {
		const data = anchoredBox('middle');
		nodeassert.ok(breakAt(data, { paragraph: 1, index: 3 }));
		for (const index of [0, 1, 2])
			nodeassert.strictEqual(paragraphMove(data, index), -200);
	});

	it('puts the caret of an empty centered paragraph in the middle of its line', function () {
		const data = anchoredBox('top', 'center');
		nodeassert.ok(breakAt(data, { paragraph: 1, index: 3 }));
		const [empty] = runsIn(data, 2);
		// "ccc" at 0..300 is centered, so the middle of the line is at 150.
		nodeassert.strictEqual(empty.matrix[4], 150);
	});

	it('leaves the bullet of a new paragraph to the engine', function () {
		const data = anchoredBox('top');
		addBullet(data, 1);
		nodeassert.ok(breakAt(data, { paragraph: 1, index: 3 }));
		const node = paragraphNodes(data)[2];
		nodeassert.strictEqual(
			JSON.stringify(node).includes('textHierarchyBullet'),
			false,
		);
		nodeassert.strictEqual(runsIn(data, 2).length, 1);
	});

	it('leaves Enter in an empty paragraph with a bullet to the engine', function () {
		const data = anchoredBox('top');
		Object.assign(runsIn(data, 1)[0], { text: '', textLength: 0 });
		addBullet(data, 1);
		nodeassert.strictEqual(breakAt(data, { paragraph: 1, index: 0 }), null);
		nodeassert.strictEqual(paragraphNodes(data).length, 2);
	});

	it('leaves Enter at the start of the text to the engine', function () {
		const data = anchoredBox('top');
		nodeassert.strictEqual(breakAt(data, { paragraph: 0, index: 0 }), null);
		nodeassert.strictEqual(paragraphNodes(data).length, 2);
	});

	it('leaves Enter in text without a vertical anchor to the engine', function () {
		const data = anchoredBox('top');
		for (const index of [0, 1]) delete runsIn(data, index)[0].verticalAnchor;
		nodeassert.strictEqual(breakAt(data, { paragraph: 1, index: 3 }), null);
	});

	// Deletes over the caret at the logical place of the text in anchoredBox: before it with
	// Backspace, after it with Delete.
	function deleteAt(
		data: cool.VectorPrimitivesData,
		logical: cool.LogicalCaret,
		key: 'backspace' | 'delete',
	): cool.AppliedChange | null {
		return predictionTest.applyAt(
			data,
			logical,
			key === 'backspace' ?
				{ deleteBefore: 1, deleteAfter: 0 }
			:	{ deleteBefore: 0, deleteAfter: 1 },
		);
	}

	// The text of each line of the paragraph node at the index, top to bottom.
	function linesIn(data: cool.VectorPrimitivesData, index: number): string[] {
		const lines = new Map<number, string>();
		for (const run of runsIn(data, index))
			lines.set(
				run.matrix[5],
				(lines.get(run.matrix[5]) ?? '') + cool.visibleText(run),
			);
		return [...lines.entries()]
			.sort((a, b) => a[0] - b[0])
			.map((line) => line[1]);
	}

	it('joins a paragraph to the one above on Backspace at its start', function () {
		const data = anchoredBox('top');
		const applied = deleteAt(data, { paragraph: 1, index: 0 }, 'backspace');
		nodeassert.ok(applied);
		nodeassert.deepStrictEqual(applied.caretAfter, {
			paragraph: 0,
			index: 7,
			atEnd: false,
		});

		nodeassert.strictEqual(paragraphNodes(data).length, 1);
		// "aaa bbbccc" is wider than the 700 of the area, so it wraps after "aaa", and the
		// second line is at 400.
		nodeassert.deepStrictEqual(linesIn(data, 0), ['aaa', 'bbbccc']);
		for (const run of runsIn(data, 0)) nodeassert.strictEqual(run.paragraph, 0);
		nodeassert.strictEqual(
			Math.max(...runsIn(data, 0).map((run) => run.matrix[5])),
			400,
		);
	});

	it('joins the next paragraph on Delete at the end of a paragraph', function () {
		const data = anchoredBox('top');
		const applied = deleteAt(data, { paragraph: 0, index: 7 }, 'delete');
		nodeassert.ok(applied);
		nodeassert.deepStrictEqual(applied.caretAfter, {
			paragraph: 0,
			index: 7,
			atEnd: false,
		});
		nodeassert.strictEqual(paragraphNodes(data).length, 1);
		nodeassert.deepStrictEqual(linesIn(data, 0), ['aaa', 'bbbccc']);
	});

	it('takes back the paragraph that Enter added on Backspace, and the text moves back', function () {
		const data = anchoredBox('middle');
		nodeassert.ok(breakAt(data, { paragraph: 1, index: 3 }));
		const applied = deleteAt(data, { paragraph: 2, index: 0 }, 'backspace');
		nodeassert.ok(applied);
		nodeassert.deepStrictEqual(applied.caretAfter, {
			paragraph: 1,
			index: 3,
			atEnd: false,
		});
		nodeassert.strictEqual(paragraphNodes(data).length, 2);
		nodeassert.deepStrictEqual(linesIn(data, 1), ['ccc']);
		// Enter moved the text up by half a line, and the join moves it down again.
		for (const index of [0, 1])
			nodeassert.strictEqual(paragraphMove(data, index), 0);
	});

	it('gives the later paragraphs the numbers before theirs when two paragraphs join', function () {
		const data = anchoredBox('top');
		nodeassert.ok(breakAt(data, { paragraph: 0, index: 4 }));
		nodeassert.ok(deleteAt(data, { paragraph: 1, index: 0 }, 'backspace'));
		nodeassert.strictEqual(paragraphNodes(data).length, 2);
		nodeassert.deepStrictEqual(linesIn(data, 0), ['aaa bbb']);
		const [moved] = runsIn(data, 1);
		nodeassert.strictEqual(moved.paragraph, 1);
		// Enter moved "ccc" down by a line, and the join moves it back up.
		nodeassert.strictEqual(paragraphMove(data, 1), 0);
	});

	it('leaves Backspace at the start of a paragraph with a bullet to the engine', function () {
		const data = anchoredBox('top');
		addBullet(data, 1);
		nodeassert.strictEqual(
			deleteAt(data, { paragraph: 1, index: 0 }, 'backspace'),
			null,
		);
		nodeassert.strictEqual(paragraphNodes(data).length, 2);
	});

	it('leaves the join of paragraphs with different line spacing to the engine', function () {
		const data = anchoredBox('top');
		runsIn(data, 1)[0].lineHeight = 500;
		nodeassert.strictEqual(
			deleteAt(data, { paragraph: 1, index: 0 }, 'backspace'),
			null,
		);
		nodeassert.strictEqual(paragraphNodes(data).length, 2);
	});
});
