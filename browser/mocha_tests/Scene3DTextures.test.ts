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

describe('The texture coordinates of 3D objects as the engine makes them', function () {
	const gradient: cool.GradientAttribute = {
		style: 'linear',
		colorStops: [
			{ offset: 0, color: '#000000' },
			{ offset: 1, color: '#ffffff' },
		],
	};
	const textured = (
		primitive: Partial<cool.Primitive3D>,
		projectionX: number,
		projectionY: number,
	): cool.Primitive3D => ({
		type: 'cube',
		textureSize: [2000, 1000],
		fill: { color: '#3465a4', kind: 'gradient', gradient: gradient },
		surface: {
			normalsKind: 0,
			textureProjectionX: projectionX,
			textureProjectionY: projectionY,
		},
		...primitive,
	});

	// all texture coordinates of the faces, one list per polygon
	const texturesOf = (primitive: cool.Primitive3D): cool.TexturePoint[][] =>
		cool.Scene3D.litFacesOf(primitive).flatMap(
			(one: cool.LitFace3D) => one.textures ?? [],
		);

	const near = (a: number, b: number): boolean => Math.abs(a - b) < 1e-6;

	it('an object without a texture has no texture coordinates', function () {
		for (const one of cool.Scene3D.litFacesOf({
			type: 'cube',
			fill: { color: '#3465a4' },
		}))
			nodeassert.ok(!one.textures);
	});

	it('each side of a cube of its own kind holds the whole texture', function () {
		const sides = texturesOf(textured({}, 0, 0));
		nodeassert.strictEqual(sides.length, 6);
		for (const side of sides)
			nodeassert.deepStrictEqual(side, [
				{ x: 0, y: 0 },
				{ x: 2000, y: 0 },
				{ x: 2000, y: 1000 },
				{ x: 0, y: 1000 },
			]);
	});

	it('a parallel texture lies straight over the cube, from its top down', function () {
		const faces = cool.Scene3D.litFacesOf(textured({}, 1, 1));
		for (const one of faces)
			one.face.polygons[0].points.forEach((point: cool.Point3D, at: number) => {
				const texture = (one.textures as cool.TexturePoint[][])[0][at];
				nodeassert.ok(near(texture.x, point.x * 2000));
				nodeassert.ok(near(texture.y, (1 - point.y) * 1000));
			});
	});

	it('a texture wrapped round a sphere runs from the top pole to the bottom one', function () {
		const sphere = textured(
			{ type: 'sphere', horizontalSegments: 8, verticalSegments: 4 },
			2,
			2,
		);
		const faces = cool.Scene3D.litFacesOf(sphere);
		let top = Infinity;
		let bottom = -Infinity;
		for (const one of faces)
			one.face.polygons[0].points.forEach((point: cool.Point3D, at: number) => {
				const texture = (one.textures as cool.TexturePoint[][])[0][at];
				if (near(point.y, 1)) top = Math.min(top, texture.y);
				if (near(point.y, 0)) bottom = Math.max(bottom, texture.y);
				// a point on the equator lies half way down
				if (near(point.y, 0.5)) nodeassert.ok(near(texture.y, 500));
			});
		nodeassert.ok(near(top, 0));
		nodeassert.ok(near(bottom, 1000));
	});

	it('a pole of the sphere takes the way round from the points next to it', function () {
		const sphere = textured(
			{ type: 'sphere', horizontalSegments: 8, verticalSegments: 4 },
			2,
			2,
		);
		// the first face of the top ring: the pole twice, then two points of the ring
		const first = texturesOf(sphere)[0];
		nodeassert.ok(near(first[0].x, first[3].x));
		nodeassert.ok(near(first[1].x, first[2].x));
	});

	it('the sides of an extruded square wrap the texture round it twice', function () {
		const extrusion = textured(
			{
				type: 'extrude',
				outline: [
					{ closed: true, points: [0, 0, 0, 1000, 1000, 1000, 1000, 0] },
				],
				depth: 500,
				closeFront: true,
				closeBack: true,
			},
			0,
			0,
		);
		const faces = cool.Scene3D.litFacesOf(extrusion);
		const sides = faces.filter(
			(one: cool.LitFace3D) =>
				!one.face.polygons[0].points.every(
					(point: cool.Point3D) => point.z === one.face.polygons[0].points[0].z,
				),
		);
		nodeassert.strictEqual(sides.length, 4);
		const across = sides.flatMap((one: cool.LitFace3D) =>
			(one.textures as cool.TexturePoint[][])[0].map(
				(texture: cool.TexturePoint) => texture.x,
			),
		);
		// the engine measures the area of the outline twice as big as it is, so the square's
		// outline is 2.8 times as long as the root of it and takes the texture twice
		nodeassert.ok(near(Math.min(...across), 0));
		nodeassert.ok(near(Math.max(...across), 2 * 2000));
		const down = sides.flatMap((one: cool.LitFace3D) =>
			(one.textures as cool.TexturePoint[][])[0].map(
				(texture: cool.TexturePoint) => texture.y,
			),
		);
		nodeassert.ok(near(Math.min(...down), 0));
		nodeassert.ok(near(Math.max(...down), 1000));
	});

	it('a lid of an extrusion holds the texture straight over it', function () {
		const extrusion = textured(
			{
				type: 'extrude',
				outline: [
					{ closed: true, points: [0, 0, 0, 1000, 1000, 1000, 1000, 0] },
				],
				depth: 500,
				closeFront: true,
				closeBack: true,
			},
			0,
			0,
		);
		const lids = cool.Scene3D.litFacesOf(extrusion).filter(
			(one: cool.LitFace3D) =>
				one.face.polygons[0].points.every(
					(point: cool.Point3D) => point.z === one.face.polygons[0].points[0].z,
				),
		);
		nodeassert.strictEqual(lids.length, 2);
		for (const lid of lids) {
			const textures = (lid.textures as cool.TexturePoint[][])[0];
			nodeassert.deepStrictEqual(
				textures.map((texture: cool.TexturePoint) => texture.x).sort(),
				[0, 0, 2000, 2000],
			);
			nodeassert.deepStrictEqual(
				textures.map((texture: cool.TexturePoint) => texture.y).sort(),
				[0, 0, 1000, 1000],
			);
		}
	});
});
