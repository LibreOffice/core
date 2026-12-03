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

describe('A drag in the light preview of the 3D effects', function () {
	// the light preview as the engine sends it, with the light selected, the lamp's outlines
	// left out; the cube is the frame round the object
	const sceneFromTheEngine = (): cool.ScenePrimitive =>
		JSON.parse(
			JSON.stringify({
				type: 'drawinglayer:30',
				scene3D: {
					lights: [
						{
							color: '#cccccc',
							direction: [
								'0.57735026918963',
								'0.57735026918963',
								'0.57735026918963',
							],
							specular: 'true',
						},
					],
				},
				primitives3D: [
					{
						type: 'sphere',
						fill: { color: '#729fcf' },
						toScene: [
							'0.707106781186548',
							'-0.241844762647975',
							'0.664463024388675',
							'0',
							'0',
							'0.939692620785908',
							'0.342020143325669',
							'0',
							'-0.707106781186548',
							'-0.241844762647975',
							'0.664463024388675',
							'0',
							'0',
							'0',
							'0',
							'1',
						],
					},
					{ type: 'cube' },
					{ type: 'polyPolygon' },
					{
						type: 'polyPolygon',
						toScene: [
							'0.707106781186548',
							'0',
							'-0.707106781186548',
							'0',
							'0',
							'1',
							'0',
							'0',
							'0.707106781186548',
							'0',
							'0.707106781186548',
							'0',
							'0',
							'0',
							'0',
							'1',
						],
					},
					{
						type: 'sphere',
						fill: { color: '#cccccc' },
						toScene: [
							'1',
							'0',
							'0',
							'2598.07621135332',
							'0',
							'1',
							'0',
							'2598.07621135332',
							'0',
							'0',
							'1',
							'2598.07621135332',
							'0',
							'0',
							'0',
							'1',
						],
					},
				],
			}),
		);

	const state = (
		selectedLight: string,
		geometrySelected: string,
	): cool.LightControlState => ({
		selectedLight: selectedLight,
		geometrySelected: geometrySelected,
		rotation: [
			String((-20 * Math.PI) / 180),
			String((45 * Math.PI) / 180),
			'0',
		],
		lampRadius: '4500',
		startDistance: '50',
		lights: [
			{
				number: '0',
				direction: ['0.57735026918963', '0.57735026918963', '0.57735026918963'],
			},
		],
	});

	const near = (
		actual: (number | string)[] | undefined,
		expected: (number | string)[],
	) => {
		nodeassert.ok(actual, 'a mapping is there');
		nodeassert.strictEqual(actual!.length, expected.length);
		actual!.forEach((value, index) =>
			nodeassert.ok(
				Math.abs(Number(value) - Number(expected[index])) < 1e-6,
				'value ' + index + ': ' + value + ' and ' + expected[index],
			),
		);
	};

	it('changes nothing until the mouse went far enough', function () {
		const drag = cool.LightPreview3D.begin(
			sceneFromTheEngine(),
			state('0', 'false'),
		);
		nodeassert.ok(drag);
		nodeassert.strictEqual(drag!.sceneAfter(5, 5), null);
		nodeassert.strictEqual(drag!.hasStarted(), false);
	});

	it('is no drag where nothing is selected', function () {
		nodeassert.strictEqual(
			cool.LightPreview3D.begin(sceneFromTheEngine(), state('-1', 'false')),
			null,
		);
	});

	it('moves the light, its sphere and the lamp as the engine places them', function () {
		const engine = sceneFromTheEngine();
		const drag = cool.LightPreview3D.begin(engine, state('0', 'false'));
		nodeassert.ok(drag!.sceneAfter(30, 0));
		// back where it began, the light stands where the engine has it
		const back = drag!.sceneAfter(0, 0)!;
		near(
			back.scene3D!.lights[0].direction,
			engine.scene3D!.lights[0].direction,
		);
		near(back.primitives3D![4].toScene, engine.primitives3D![4].toScene!);
		near(back.primitives3D![3].toScene, engine.primitives3D![3].toScene!);
	});

	it('moves the light up by a degree a pixel the mouse goes up', function () {
		const drag = cool.LightPreview3D.begin(
			sceneFromTheEngine(),
			state('0', 'false'),
		);
		const moved = drag!.sceneAfter(0, -10)!;
		const direction = moved.scene3D!.lights[0].direction.map(Number);
		const up =
			(Math.atan2(direction[1], Math.hypot(direction[0], direction[2])) * 180) /
			Math.PI;
		const upBefore = (Math.atan2(1, Math.SQRT2) * 180) / Math.PI;
		nodeassert.ok(
			Math.abs(up - (upBefore + 10)) < 1e-6,
			'up by ' + (up - upBefore),
		);
		// the sphere goes along, as far out as before
		const toScene = moved.primitives3D![4].toScene!.map(Number);
		near(
			[toScene[3], toScene[7], toScene[11]],
			direction.map((value) => value * 4500),
		);
	});

	it('turns the object as the engine does, and keeps the light where it is', function () {
		const engine = sceneFromTheEngine();
		const drag = cool.LightPreview3D.begin(engine, state('-1', 'true'));
		nodeassert.ok(drag!.sceneAfter(0, 30));
		const back = drag!.sceneAfter(0, 0)!;
		near(back.primitives3D![0].toScene, engine.primitives3D![0].toScene!);
		near(
			back.scene3D!.lights[0].direction,
			engine.scene3D!.lights[0].direction,
		);
	});

	it('turns the object no further than straight up', function () {
		const drag = cool.LightPreview3D.begin(
			sceneFromTheEngine(),
			state('-1', 'true'),
		);
		const turned = drag!.sceneAfter(0, -500)!;
		near(
			turned.primitives3D![0].toScene,
			cool.Matrix3D.turnAboutX(Math.PI / 2)
				.then(cool.Matrix3D.turnAboutY((45 * Math.PI) / 180))
				.toArray(),
		);
	});

	it('turns the object also where it comes after the frame and the lamp', function () {
		// switching between ball and cube puts the new object at the end
		const engine = sceneFromTheEngine();
		engine.primitives3D!.push(engine.primitives3D!.shift()!);
		const drag = cool.LightPreview3D.begin(engine, state('-1', 'true'));
		const turned = drag!.sceneAfter(0, -500)!;
		near(
			turned.primitives3D![4].toScene,
			cool.Matrix3D.turnAboutX(Math.PI / 2)
				.then(cool.Matrix3D.turnAboutY((45 * Math.PI) / 180))
				.toArray(),
		);
		nodeassert.strictEqual(turned.primitives3D![0].toScene, undefined);
	});

	it('puts the light where the sliders say, to a hundredth of a degree', function () {
		const engine = sceneFromTheEngine();
		const drag = cool.LightPreview3D.begin(engine, state('0', 'false'));
		const sliders = cool.LightPreview3D.slidersOf(drag!.position());
		const moved = drag!.sceneAt(cool.LightPreview3D.positionOf(sliders));
		const direction = moved.scene3D!.lights[0].direction.map(Number);
		const was = engine.scene3D!.lights[0].direction.map(Number);
		const apart =
			(Math.acos(
				Math.min(
					1,
					direction.reduce((sum, value, index) => sum + value * was[index], 0),
				),
			) *
				180) /
			Math.PI;
		nodeassert.ok(apart < 0.02, 'apart by ' + apart + ' degrees');
	});

	it('gives the sliders the values the engine gives them after a drag', function () {
		const drag = cool.LightPreview3D.begin(
			sceneFromTheEngine(),
			state('-1', 'true'),
		);
		drag!.sceneAfter(30, -10);
		const sliders = cool.LightPreview3D.slidersOf(drag!.position());
		nodeassert.strictEqual(Math.abs(sliders.horizontal - 7500) <= 1, true);
		nodeassert.strictEqual(
			Math.abs(sliders.vertical - 18000 + 8000) <= 1,
			true,
		);
	});
});
