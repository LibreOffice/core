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

describe('Dashed lines as the drawing layer dashes them', function () {
	const near = (a: number, b: number): boolean => Math.abs(a - b) < 1e-9;

	it('a straight line takes dashes from its start, the last one cut where it ends', function () {
		const line = new cool.Polygon2D(
			[new cool.Point(0, 0), new cool.Point(10, 0)],
			false,
		);
		const dashes: cool.Polygon2D[] = [];
		line.applyLineDashing([3, 1], 0, (dash: cool.Polygon2D) =>
			dashes.push(dash),
		);
		nodeassert.deepStrictEqual(
			dashes.map((dash: cool.Polygon2D) => dash.points.map((point) => point.x)),
			[
				[0, 3],
				[4, 7],
				[8, 10],
			],
		);
		for (const dash of dashes) nodeassert.strictEqual(dash.closed, false);
	});

	it('the gaps go to their own callback where one is given', function () {
		const line = new cool.Polygon2D(
			[new cool.Point(0, 0), new cool.Point(10, 0)],
			false,
		);
		const gaps: cool.Polygon2D[] = [];
		line.applyLineDashing(
			[3, 1],
			0,
			() => {},
			(gap: cool.Polygon2D) => gaps.push(gap),
		);
		nodeassert.deepStrictEqual(
			gaps.map((gap: cool.Polygon2D) => gap.points.map((point) => point.x)),
			[
				[3, 4],
				[7, 8],
			],
		);
	});

	it('a dash that runs over a corner keeps the corner', function () {
		const line = new cool.Polygon3D(
			[
				new cool.Point3D(0, 0, 0),
				new cool.Point3D(2, 0, 0),
				new cool.Point3D(2, 2, 0),
			],
			false,
		);
		const dashes: cool.Polygon3D[] = [];
		line.applyLineDashing([3, 1], 0, (dash: cool.Polygon3D) =>
			dashes.push(dash),
		);
		nodeassert.strictEqual(dashes.length, 1);
		const points = dashes[0].points;
		nodeassert.strictEqual(points.length, 3);
		nodeassert.ok(near(points[1].x, 2) && near(points[1].y, 0));
		nodeassert.ok(near(points[2].x, 2) && near(points[2].y, 1));
	});

	it('a closed polygon is dashed over its closing edge as well', function () {
		const square = new cool.Polygon3D(
			[
				new cool.Point3D(0, 0, 0),
				new cool.Point3D(1, 0, 0),
				new cool.Point3D(1, 1, 0),
				new cool.Point3D(0, 1, 0),
			],
			true,
		);
		let length = 0;
		square.applyLineDashing([0.5, 0.5], 0, (dash: cool.Polygon3D) => {
			for (let at = 1; at < dash.points.length; ++at)
				length += dash.points[at].minus(dash.points[at - 1]).length();
		});
		// half of the four sides is dashed
		nodeassert.ok(near(length, 2));
	});

	it('a line names only what differs from the defaults of its answer', function () {
		cool.LineLook.takeDefaults({
			color: '#3465a4',
			width: 0,
			linejoin: 'round',
			linecap: 'butt',
		});
		const look = new cool.LineLook({ width: 85, linecap: 'round' });
		nodeassert.strictEqual(look.color, '#3465a4');
		nodeassert.strictEqual(look.width, 85);
		nodeassert.strictEqual(look.join, 'round');
		nodeassert.strictEqual(look.cap, 'round');
		nodeassert.strictEqual(look.isDashed(), false);
		const dashed = new cool.LineLook({
			stroke: { fullDotDashLen: 4, dotDashArray: [3, 1] },
		});
		nodeassert.strictEqual(dashed.isDashed(), true);
		nodeassert.strictEqual(dashed.dashesLength, 4);
	});
});
