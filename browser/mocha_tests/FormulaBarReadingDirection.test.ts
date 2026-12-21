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

describe('Reading direction of the formula bar text', function () {
	// The characters of one line of text, each 10 wide. order gives where each character of the
	// text stands on its row, counted from the left. rows gives the row of each character, all
	// on the first row when it is left out.
	const lay = (order: number[], rows?: number[]) =>
		order.map((place, column) => ({
			line: 0,
			column: column,
			isBreak: false,
			left: place * 10,
			right: place * 10 + 10,
			top: rows ? rows[column] * 20 : 0,
			bottom: rows ? rows[column] * 20 + 20 : 20,
		}));

	// Which characters read from right to left, for a layer that reads the given way.
	const directions = (
		characters: ReturnType<typeof lay>,
		layerReadsRightToLeft: boolean,
	) =>
		characters.map((character, index) =>
			_readsRightToLeft(
				character,
				characters[index - 1],
				characters[index + 1],
				layerReadsRightToLeft,
			),
		);

	// The characters of one line of text with the boxes that Chromium measured for them in the
	// font of the formula bar. edges gives the left and the right edge of each character, in
	// the order of the text.
	const measured = (edges: number[][]) =>
		edges.map((edge, column) => ({
			line: 0,
			column: column,
			isBreak: false,
			left: edge[0],
			right: edge[1],
			top: 2,
			bottom: 25,
		}));

	// One letter for each character, R for one that reads from right to left and L for one
	// that reads from left to right.
	const letters = (characters: ReturnType<typeof lay>) =>
		directions(characters, false)
			.map((rightToLeft) => (rightToLeft ? 'R' : 'L'))
			.join('');

	it('a Hebrew word reads from right to left', function () {
		// The four letters of "shalom".
		const word = measured([
			[29.6, 43.1],
			[20.7, 29.6],
			[15.9, 20.7],
			[4.0, 15.9],
		]);
		nodeassert.strictEqual(letters(word), 'RRRR');
	});

	it('an Arabic mark without a width reads as its letter does', function () {
		// Three letters of "bism", with a vowel mark after the first and after the second.
		// A mark is drawn over its letter and has a box of no width at the left edge of it.
		const word = measured([
			[30.8, 36.0],
			[30.8, 30.8],
			[14.7, 30.8],
			[14.7, 14.7],
			[4.0, 14.7],
		]);
		nodeassert.strictEqual(letters(word), 'RRRRR');
	});

	it('two marks without a width on one letter read as the text around them does', function () {
		// These edges are made for the test. A letter, two marks at the edge that the next
		// letter begins at, and that next letter.
		const leftToRight = measured([
			[4.0, 14.0],
			[14.0, 14.0],
			[14.0, 14.0],
			[14.0, 24.0],
		]);
		nodeassert.strictEqual(letters(leftToRight), 'LLLL');

		const rightToLeft = measured([
			[24.0, 34.0],
			[24.0, 24.0],
			[24.0, 24.0],
			[14.0, 24.0],
		]);
		nodeassert.strictEqual(letters(rightToLeft), 'RRRR');
	});

	it('Arabic letters that join into one shape read from right to left', function () {
		// Lam and alef twice, with a space between the two pairs.
		const words = measured([
			[33.4, 37.6],
			[26.5, 33.4],
			[15.1, 26.5],
			[10.9, 15.1],
			[4.0, 10.9],
		]);
		nodeassert.strictEqual(letters(words), 'RRRRR');
	});

	it('an Arabic word inside a formula keeps its direction', function () {
		// =A1&"marhaba", with the five letters of the word in Arabic between the quotes.
		const formula = measured([
			[4.0, 15.4],
			[15.4, 26.8],
			[26.8, 38.2],
			[38.2, 49.6],
			[49.6, 61.0],
			[91.1, 101.0],
			[84.3, 91.1],
			[73.1, 84.3],
			[66.6, 73.1],
			[61.0, 66.6],
			[101.0, 112.5],
		]);
		nodeassert.strictEqual(letters(formula), 'LLLLLRRRRRL');
	});

	it('text that runs to the right reads from left to right', function () {
		nodeassert.deepStrictEqual(directions(lay([0, 1, 2]), false), [
			false,
			false,
			false,
		]);
	});

	it('text that runs to the left reads from right to left', function () {
		nodeassert.deepStrictEqual(directions(lay([2, 1, 0]), true), [
			true,
			true,
			true,
		]);
	});

	it('a run inside text of the other direction keeps its own direction', function () {
		// "ab" and "cd" read from left to right, the two characters between them from right
		// to left, so the later of the two stands to the left of the earlier.
		nodeassert.deepStrictEqual(directions(lay([0, 1, 3, 2, 4, 5]), false), [
			false,
			false,
			true,
			true,
			false,
			false,
		]);
		// The same with two characters that read from left to right inside text that reads
		// from right to left.
		nodeassert.deepStrictEqual(directions(lay([5, 4, 2, 3, 1, 0]), true), [
			true,
			true,
			false,
			false,
			true,
			true,
		]);
	});

	it('a character alone on its row reads the way the layer does', function () {
		nodeassert.deepStrictEqual(directions(lay([0, 1, 0], [0, 0, 1]), true), [
			false,
			false,
			true,
		]);
		nodeassert.deepStrictEqual(directions(lay([0], [0]), false), [false]);
	});

	it('a wrapped row takes no direction from the row before it', function () {
		// The row wraps after two characters. The first character of the second row stands
		// below the first character of the text, at the right edge of nothing.
		nodeassert.deepStrictEqual(
			directions(lay([1, 0, 1, 0], [0, 0, 1, 1]), true),
			[true, true, true, true],
		);
	});
});
