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

describe('The caret color on a slide drawn from tiles', function () {
	const white = [255, 255, 255, 255];
	const black = [0, 0, 0, 255];
	const navy = [16, 32, 64, 255];
	const nothing = [0, 0, 0, 0];

	// The caret color for that many samples of each color.
	function colorOn(...parts: [number, number[]][]): string | undefined {
		const samples = parts.flatMap(([count, color]) =>
			new Array(count).fill(color).flat(),
		);
		return (BitmapTileManager as any).colorThatShowsOn(
			new Uint8ClampedArray(samples),
		);
	}

	it('is black on a white slide, next to black text', function () {
		nodeassert.strictEqual(colorOn([90, black], [166, white]), '#000000');
	});

	it('is white on a dark shape, next to white text', function () {
		nodeassert.strictEqual(colorOn([90, white], [166, navy]), '#FFFFFF');
	});

	it('is not known where most of the tiles are missing', function () {
		nodeassert.strictEqual(colorOn([100, white], [156, nothing]), undefined);
	});
});
