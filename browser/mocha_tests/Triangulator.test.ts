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

describe('Cutting polygons into triangles', function () {
	type Spot = { x: number; y: number };
	const square = (x: number, y: number, size: number): Spot[] => [
		{ x: x, y: y },
		{ x: x + size, y: y },
		{ x: x + size, y: y + size },
		{ x: x, y: y + size },
	];

	// the area the triangles cover, every one counted once; the points added where edges cross
	// come after the points given
	const covered = (
		polygons: Spot[][],
		triangles: number[],
		crossings: cool.TriangulatorCrossing[] = [],
	): number => {
		const points = polygons.flat();
		const given = points.slice();
		for (const crossing of crossings) {
			const from = given[crossing.first];
			const to = given[crossing.second];
			points.push({
				x: from.x + (to.x - from.x) * crossing.along,
				y: from.y + (to.y - from.y) * crossing.along,
			});
		}
		let area = 0;
		for (let at = 0; at < triangles.length; at += 3) {
			const [a, b, c] = [
				points[triangles[at]],
				points[triangles[at + 1]],
				points[triangles[at + 2]],
			];
			area +=
				Math.abs((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x)) / 2;
		}
		return area;
	};

	it('a convex polygon becomes a fan of triangles', function () {
		const polygons = [square(0, 0, 10)];
		const triangles = cool.Triangulator.triangulate(polygons);
		nodeassert.strictEqual(triangles.length, 6);
		nodeassert.strictEqual(covered(polygons, triangles), 100);
	});

	it('a polygon inside another one is left out as a hole', function () {
		const polygons = [square(0, 0, 10), square(3, 3, 4)];
		const triangles = cool.Triangulator.triangulate(polygons);
		nodeassert.strictEqual(covered(polygons, triangles), 100 - 16);
	});

	it('what two overlapping polygons both cover is left out', function () {
		// two 10 by 10 squares, the second moved by 2 down and right, as an outline and its
		// shadow: they share an 8 by 8 square
		const polygons = [square(0, 0, 10), square(2, 2, 10)];
		const crossings: cool.TriangulatorCrossing[] = [];
		const triangles = cool.Triangulator.triangulate(polygons, crossings);
		nodeassert.strictEqual(crossings.length, 2);
		nodeassert.strictEqual(
			covered(polygons, triangles, crossings),
			200 - 2 * 64,
		);
	});

	it('a concave polygon is covered without its notch', function () {
		// an L: a 10 by 10 square without its upper right quarter
		const polygons = [
			[
				{ x: 0, y: 0 },
				{ x: 5, y: 0 },
				{ x: 5, y: 5 },
				{ x: 10, y: 5 },
				{ x: 10, y: 10 },
				{ x: 0, y: 10 },
			],
		];
		const triangles = cool.Triangulator.triangulate(polygons);
		nodeassert.strictEqual(covered(polygons, triangles), 75);
	});
});
