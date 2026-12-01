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

describe('The normals of 3D objects as the engine makes them', function () {
	const cube = (
		normalsKind: number,
		normalsInvert = false,
	): cool.Primitive3D => ({
		type: 'cube',
		fill: { color: '#3465a4' },
		surface: { normalsKind: normalsKind, normalsInvert: normalsInvert },
	});

	// the normal given at a point of the faces, by the first face holding it there
	const normalAt = (
		faces: cool.LitFace3D[],
		x: number,
		y: number,
		z: number,
	): cool.Point3D | null => {
		for (const one of faces) {
			if (!one.normals) continue;
			const polygons = one.face.polygons;
			for (let at = 0; at < polygons.length; ++at) {
				const points = polygons[at].points;
				for (let index = 0; index < points.length; ++index) {
					const point = points[index];
					if (point.x === x && point.y === y && point.z === z)
						return one.normals[at][index];
				}
			}
		}
		return null;
	};

	it('a cube of its own kind points its corners away from its middle', function () {
		const normal = normalAt(
			cool.Scene3D.litFacesOf(cube(0)),
			0,
			0,
			0,
		) as cool.Point3D;
		const third = -1 / Math.sqrt(3);
		nodeassert.ok(Math.abs(normal.x - third) < 1e-9);
		nodeassert.ok(Math.abs(normal.y - third) < 1e-9);
		nodeassert.ok(Math.abs(normal.z - third) < 1e-9);
	});

	it('a flat cube has no normals, it is lit by its planes', function () {
		for (const one of cool.Scene3D.litFacesOf(cube(1)))
			nodeassert.strictEqual(one.normals, null);
	});

	it('inverted normals point into the cube', function () {
		const normal = normalAt(
			cool.Scene3D.litFacesOf(cube(0, true)),
			1,
			1,
			1,
		) as cool.Point3D;
		const third = -1 / Math.sqrt(3);
		nodeassert.ok(Math.abs(normal.x - third) < 1e-9);
	});

	it('the plane normal of a face points out of the cube, as basegfx works it out', function () {
		for (const one of cool.Scene3D.litFacesOf(cube(1))) {
			const points = one.face.polygons[0].points;
			const normal = cool.Scene3D.planeNormal(points);
			const middle = points
				.reduce(
					(sum: cool.Point3D, point: cool.Point3D) => sum.plus(point),
					new cool.Point3D(0, 0, 0),
				)
				.times(1 / points.length);
			nodeassert.ok(
				normal.dot(middle.minus(new cool.Point3D(0.5, 0.5, 0.5))) > 0,
			);
		}
	});
});
