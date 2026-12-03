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

describe('text prediction spelling marks', function () {
	// Each character is 100 wide, and a mark lies 20 under the baseline of its line.
	const BELOW = 20;

	// A mark under the characters from start to end of a line at the baseline.
	function mark(start: number, end: number, baseline: number): any {
		return {
			type: 'wrongSpell',
			color: '#ff0000',
			fontHeight: 360,
			startX: start * 100,
			startY: baseline + BELOW,
			endX: end * 100,
			endY: baseline + BELOW,
		};
	}

	// The text of a paragraph and its marks, each the start and the end of the characters it is
	// under.
	interface MarkedParagraph {
		text: string;
		marks: number[][];
	}

	// The line of the text of the paragraph at the index, with its marks.
	function lineOf(paragraph: MarkedParagraph, index: number): any[] {
		const options = { width: 2000, lineHeight: 400, align: 'left' };
		const run = {
			...predictionTest.wrapRun(paragraph.text, 0, index * 400, options),
			paragraph: index,
			verticalAnchor: 'top',
		};
		const marks = paragraph.marks.map(([start, end]) =>
			mark(start, end, index * 400),
		);
		return [run, ...marks];
	}

	// A box anchored at the top with one paragraph node for each text, one line each, 400
	// apart, in an area 2000 wide.
	function markedBox(paragraphs: MarkedParagraph[]): any {
		return predictionTest.paragraphsPart(paragraphs.map(lineOf));
	}

	// Applies the change at the logical caret in the box.
	function change(
		data: cool.VectorPrimitivesData,
		logical: cool.LogicalCaret,
		predicted: cool.PredictedChange,
	): void {
		nodeassert.ok(predictionTest.applyAt(data, logical, predicted));
	}

	// Each mark of the box as the characters it is under, by its x, and its baseline.
	function marksOf(data: cool.VectorPrimitivesData): number[][] {
		const marks: number[][] = [];
		const walk = (primitives: any[] | undefined): void => {
			for (const primitive of primitives ?? []) {
				if (primitive.type === 'wrongSpell') {
					nodeassert.strictEqual(primitive.endY, primitive.startY);
					marks.push([
						primitive.startX / 100,
						primitive.endX / 100,
						primitive.startY - BELOW,
					]);
				}
				walk(primitive.children);
			}
		};
		walk(predictionTest.objectAt(data, 0).primitives);
		return marks.sort((a, b) => a[2] - b[2] || a[0] - b[0]);
	}

	it('moves the marks after a typed character along with their words', function () {
		const data = markedBox([{ text: 'abc def', marks: [[4, 7]] }]);
		change(data, { paragraph: 0, index: 0 }, { text: ' ' });
		nodeassert.deepStrictEqual(marksOf(data), [[5, 8, 0]]);
	});

	it('drops the mark of the word that a character is typed into', function () {
		const data = markedBox([
			{
				text: 'abc def',
				marks: [
					[0, 3],
					[4, 7],
				],
			},
		]);
		change(data, { paragraph: 0, index: 1 }, { text: 'x' });
		nodeassert.deepStrictEqual(marksOf(data), [[5, 8, 0]]);
	});

	it('drops the mark of a word that a typed letter makes longer', function () {
		const data = markedBox([{ text: 'abc def', marks: [[0, 3]] }]);
		change(data, { paragraph: 0, index: 3 }, { text: 'x' });
		nodeassert.deepStrictEqual(marksOf(data), []);
	});

	it('keeps the mark of a word that a space is typed after', function () {
		const data = markedBox([
			{
				text: 'abc def',
				marks: [
					[0, 3],
					[4, 7],
				],
			},
		]);
		change(data, { paragraph: 0, index: 3 }, { text: ' ' });
		nodeassert.deepStrictEqual(marksOf(data), [
			[0, 3, 0],
			[5, 8, 0],
		]);
	});

	// Punctuation of any script ends a word, here a closing guillemet.
	it('keeps the mark of a word that a closing quotation mark is typed after', function () {
		const data = markedBox([{ text: 'abc def', marks: [[0, 3]] }]);
		change(data, { paragraph: 0, index: 3 }, { text: '\u00bb' });
		nodeassert.deepStrictEqual(marksOf(data), [[0, 3, 0]]);
	});

	it('moves the marks back with their words when a character is deleted', function () {
		const data = markedBox([
			{
				text: 'abc  def',
				marks: [
					[0, 3],
					[5, 8],
				],
			},
		]);
		change(
			data,
			{ paragraph: 0, index: 4 },
			{ deleteBefore: 1, deleteAfter: 0 },
		);
		nodeassert.deepStrictEqual(marksOf(data), [
			[0, 3, 0],
			[4, 7, 0],
		]);
	});

	it('moves the mark of a word that Enter moves to the next paragraph', function () {
		const data = markedBox([
			{
				text: 'abc def',
				marks: [
					[0, 3],
					[4, 7],
				],
			},
		]);
		change(data, { paragraph: 0, index: 4 }, { paragraphBreak: true });
		nodeassert.deepStrictEqual(marksOf(data), [
			[0, 3, 0],
			[0, 3, 400],
		]);
	});

	it('drops the marks of the words that Backspace joins', function () {
		const data = markedBox([
			{ text: 'abc', marks: [[0, 3]] },
			{
				text: 'def ghi',
				marks: [
					[0, 3],
					[4, 7],
				],
			},
		]);
		change(
			data,
			{ paragraph: 1, index: 0 },
			{ deleteBefore: 1, deleteAfter: 0 },
		);
		// "ghi" is in the first paragraph now, after "abcdef ".
		nodeassert.deepStrictEqual(marksOf(data), [[7, 10, 0]]);
	});

	it('leaves the marks of the other paragraphs where they are', function () {
		const data = markedBox([
			{ text: 'abc', marks: [[0, 3]] },
			{ text: 'def', marks: [] },
			{ text: 'ghi', marks: [[0, 3]] },
		]);
		change(data, { paragraph: 1, index: 3 }, { text: ' ' });
		nodeassert.deepStrictEqual(marksOf(data), [
			[0, 3, 0],
			[0, 3, 800],
		]);
	});
});
