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

namespace cool {
	/// What a drag in the light preview of the 3D effects starts from, as the engine sends it with
	/// the scene: the number of the selected light, -1 for none; whether the object is selected
	/// instead; the turn of the object about x, y and z in radians; how far the lights stand from
	/// the middle; the squared distance in pixels a drag goes before it changes anything; and the
	/// lights that are on, in the order the scene has them, each with its number and direction.
	/// The values may come as text.
	export interface LightControlState {
		selectedLight: number | string;
		geometrySelected: boolean | string;
		rotation: (number | string)[];
		lampRadius: number | string;
		startDistance: number | string;
		lights: { number: number | string; direction: (number | string)[] }[];
	}

	/// Where the selected light or the object stands, in degrees as the engine counts them: for a
	/// light, round the vertical from 0 to 360 and up from -90 to 90; for the object, its turn
	/// about y and about x.
	export interface LightPosition {
		horizontal: number;
		vertical: number;
	}

	/// a scene with its 3D scene and its 3D primitives there
	type PreviewScene = ScenePrimitive & {
		scene3D: NonNullable<ScenePrimitive['scene3D']>;
		primitives3D: NonNullable<ScenePrimitive['primitives3D']>;
	};

	/*
		A drag in the light preview of the 3D effects, drawn here: it moves the selected light or
		turns the object by the pixels the mouse went, as the engine does it, so the engine comes
		to the same state when it is given the press, the last move and the release. It also puts
		them where the two sliders of the light preview say.
	*/
	export class LightPreview3D {
		/// whether the drag went far enough to change anything
		private started: boolean = false;
		private readonly start: LightPosition;
		private now: LightPosition;

		private constructor(
			private readonly scene: PreviewScene,
			private readonly state: LightControlState,
			// the index of the dragged light among the lights that are on, -1 for the object
			private readonly light: number,
			// where the moved primitives are among the 3D primitives, -1 for none: the light's
			// sphere, the lamp's shaft and the object
			private readonly sphere: number,
			private readonly shaft: number,
			private readonly object: number,
		) {
			this.start = this.startPosition();
			this.now = this.start;
		}

		/// The drag that starts now in a preview with that scene and state, or null where a press
		/// there does not drag: nothing is selected, or the scene is not as the state says.
		static begin(
			scene: ScenePrimitive | undefined,
			state: LightControlState | undefined,
		): LightPreview3D | null {
			const primitives = scene?.primitives3D;
			if (!scene?.scene3D || !primitives?.length || !state?.lights) return null;
			const checked: PreviewScene = {
				...scene,
				scene3D: scene.scene3D,
				primitives3D: primitives,
			};
			if (LightPreview3D.isTrue(state.geometrySelected)) {
				// the object stands in the middle and has a fill; the frame round it has none, and
				// the lights' spheres stand out where the lamp reaches
				const object = primitives.findIndex(
					(primitive) =>
						(primitive.type === 'sphere' || primitive.type === 'cube') &&
						!!primitive.fill &&
						LightPreview3D.standsAt(primitive.toScene, [0, 0, 0]),
				);
				if (object < 0) return null;
				return new LightPreview3D(checked, state, -1, -1, -1, object);
			}

			const selected = Number(state.selectedLight);
			const light = state.lights.findIndex(
				(one) => Number(one.number) === selected,
			);
			if (light < 0 || scene.scene3D.lights.length !== state.lights.length)
				return null;
			// the light's sphere stands in its direction, as far out as the lamp reaches
			const at = LightPreview3D.lampAt(
				LightPreview3D.directionOf(state.lights[light].direction),
				Number(state.lampRadius),
			);
			const sphere = primitives.findIndex(
				(primitive) =>
					primitive.type === 'sphere' &&
					LightPreview3D.standsAt(primitive.toScene, at),
			);
			// the lamp's foot comes first, then its shaft
			const lamp = primitives
				.map((primitive, index) =>
					primitive.type === 'polyPolygon' ? index : -1,
				)
				.filter((index) => index >= 0);
			if (sphere < 0 || lamp.length !== 2) return null;
			return new LightPreview3D(checked, state, light, sphere, lamp[1], -1);
		}

		/// The scene as a drag by dx and dy pixels leaves it, null while it changes nothing yet: a
		/// degree a pixel, right round the vertical and up, no further than straight up or down.
		sceneAfter(dx: number, dy: number): ScenePrimitive | null {
			if (
				!this.started &&
				dx * dx + dy * dy <= Number(this.state.startDistance)
			)
				return null;
			this.started = true;
			const horizontal = (((this.start.horizontal + dx) % 360) + 360) % 360;
			const vertical = Math.min(90, Math.max(-90, this.start.vertical - dy));
			return this.sceneAt({ horizontal: horizontal, vertical: vertical });
		}

		/// The scene with the selected light or the object at that position.
		sceneAt(position: LightPosition): ScenePrimitive {
			this.now = position;
			return this.light < 0 ? this.turned() : this.lightMoved();
		}

		/// Whether the drag went far enough to change anything.
		hasStarted(): boolean {
			return this.started;
		}

		/// Where the selected light or the object stands now.
		position(): LightPosition {
			return this.now;
		}

		/// The values of the horizontal and the vertical slider for a position, as the engine
		/// sets them: hundredths of a degree, the vertical one counted down from straight up.
		static slidersOf(position: LightPosition): LightPosition {
			return {
				horizontal: Math.trunc(position.horizontal * 100),
				vertical: 18000 - Math.trunc((position.vertical + 90) * 100),
			};
		}

		/// The position the values of the two sliders stand for.
		static positionOf(sliders: LightPosition): LightPosition {
			return {
				horizontal: sliders.horizontal / 100,
				vertical: (18000 - sliders.vertical - 9000) / 100,
			};
		}

		private startPosition(): LightPosition {
			const degrees = 180 / Math.PI;
			if (this.light < 0) {
				const [x, y] = this.state.rotation.map(Number);
				return { horizontal: y * degrees, vertical: x * degrees };
			}
			const was = LightPreview3D.directionOf(
				this.state.lights[this.light].direction,
			);
			return {
				horizontal: (Math.atan2(-was[0], -was[2]) + Math.PI) * degrees,
				vertical: Math.atan2(was[1], Math.hypot(was[0], was[2])) * degrees,
			};
		}

		/// the object turned about y by the horizontal and about x by the vertical position
		private turned(): ScenePrimitive {
			const z = Number(this.state.rotation[2]);
			const turn = Matrix3D.turnAboutX((this.now.vertical * Math.PI) / 180)
				.then(Matrix3D.turnAboutY((this.now.horizontal * Math.PI) / 180))
				.then(Matrix3D.turnAboutZ(z));
			const primitives = this.scene.primitives3D.slice();
			primitives[this.object] = {
				...primitives[this.object],
				toScene: turn.toArray(),
			};
			return { ...this.scene, primitives3D: primitives };
		}

		/// the light moved to the position, with its sphere and the lamp's shaft
		private lightMoved(): ScenePrimitive {
			const turn = (this.now.horizontal * Math.PI) / 180 - Math.PI;
			const rise = (this.now.vertical * Math.PI) / 180;
			const direction = LightPreview3D.normalized([
				Math.cos(rise) * -Math.sin(turn),
				Math.sin(rise),
				Math.cos(rise) * -Math.cos(turn),
			]);

			const lights = this.scene.scene3D.lights.slice();
			lights[this.light] = { ...lights[this.light], direction: direction };
			const primitives = this.scene.primitives3D.slice();
			const at = LightPreview3D.lampAt(
				direction,
				Number(this.state.lampRadius),
			);
			primitives[this.sphere] = {
				...primitives[this.sphere],
				toScene: Matrix3D.translation(at[0], at[1], at[2]).toArray(),
			};
			// the shaft turns round the vertical to face the light
			const facing =
				Math.abs(direction[0]) < 1e-9 && Math.abs(direction[2]) < 1e-9 ?
					0
				:	Math.atan2(-direction[2], direction[0]);
			primitives[this.shaft] = {
				...primitives[this.shaft],
				toScene: Matrix3D.turnAboutY(facing).toArray(),
			};
			return {
				...this.scene,
				scene3D: { ...this.scene.scene3D, lights: lights },
				primitives3D: primitives,
			};
		}

		private static isTrue(value: boolean | string): boolean {
			return value === true || value === 'true';
		}

		private static directionOf(values: (number | string)[]): number[] {
			return LightPreview3D.normalized(values.map(Number));
		}

		private static normalized(vector: number[]): number[] {
			const length = Math.hypot(vector[0], vector[1], vector[2]);
			return length > 0 ? vector.map((value) => value / length) : vector;
		}

		private static lampAt(direction: number[], radius: number): number[] {
			return direction.map((value) => value * radius);
		}

		/// whether a mapping into the scene moves the middle to that point, as far as a unit
		private static standsAt(
			toScene: (number | string)[] | undefined,
			at: number[],
		): boolean {
			const values = (toScene ?? [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0]).map(
				Number,
			);
			return (
				Math.abs(values[3] - at[0]) < 1 &&
				Math.abs(values[7] - at[1]) < 1 &&
				Math.abs(values[11] - at[2]) < 1
			);
		}
	}
}
