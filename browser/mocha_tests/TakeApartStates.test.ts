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

describe('Commands that take objects apart or put them together', function () {
	const rectangle = { id: 1, objectKind: 3 } as cool.SlideObject;
	const twoSquares = {
		id: 2,
		objectKind: 11,
		canBeSplit: true,
		canBeBrokenIntoLines: true,
	} as cool.SlideObject;
	const bitmap = {
		id: 3,
		objectKind: 22,
		holdsBitmap: true,
	} as cool.SlideObject;
	const slidePicture = {
		id: 4,
		objectKind: 18,
		cannotBeCombined: true,
	} as cool.SlideObject;
	const line = { id: 5, objectKind: 2 } as cool.SlideObject;

	it('two shapes can be combined, one cannot', function () {
		nodeassert.strictEqual(
			TakeApartStates.of([rectangle, twoSquares], false)['.uno:Combine'],
			true,
		);
		nodeassert.strictEqual(
			TakeApartStates.of([rectangle], false)['.uno:Combine'],
			false,
		);
	});

	it('one object that cannot be made a path keeps the others from being merged', function () {
		const states = TakeApartStates.of([rectangle, slidePicture], false);
		nodeassert.strictEqual(states['.uno:Merge'], false);
		nodeassert.strictEqual(states['.uno:Connect'], false);
	});

	it('a path of two polygons can be split and broken', function () {
		const states = TakeApartStates.of([twoSquares], false);
		nodeassert.strictEqual(states['.uno:Dismantle'], true);
		nodeassert.strictEqual(states['.uno:Break'], true);
		nodeassert.strictEqual(
			TakeApartStates.of([rectangle], false)['.uno:Break'],
			false,
		);
	});

	it('a bitmap converts to a metafile and to polygons, but not to a bitmap', function () {
		const states = TakeApartStates.of([bitmap], false);
		nodeassert.strictEqual(states['.uno:ConvertIntoMetaFile'], true);
		nodeassert.strictEqual(states['.uno:ConvertIntoBitmap'], false);
		nodeassert.strictEqual(states['.uno:ChangePolygon'], true);
	});

	it('a line next to a bitmap offers both pictures', function () {
		const states = TakeApartStates.of([bitmap, line], false);
		nodeassert.strictEqual(states['.uno:ConvertIntoBitmap'], true);
		nodeassert.strictEqual(states['.uno:ConvertIntoMetaFile'], true);
	});

	it('nothing held in 3D goes into 3D again, and order is not reversed inside a scene', function () {
		const scene = { id: 6, objectKind: 202, holds3D: true } as cool.SlideObject;
		nodeassert.strictEqual(
			TakeApartStates.of([scene], false)['.uno:ConvertInto3D'],
			false,
		);
		nodeassert.strictEqual(
			TakeApartStates.of([rectangle], false)['.uno:ConvertInto3D'],
			true,
		);
		nodeassert.strictEqual(
			TakeApartStates.of([rectangle, line], true)['.uno:ReverseOrder'],
			false,
		);
		nodeassert.strictEqual(
			TakeApartStates.of([rectangle, line], false)['.uno:ReverseOrder'],
			true,
		);
	});
});
