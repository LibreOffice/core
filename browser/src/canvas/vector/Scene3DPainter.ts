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

namespace cool {
	/// A picture of a scene drawn here, with what it was drawn for.
	interface Scene3DPictures {
		/// what the scene looked like when they were drawn
		key: string;
		/// a picture per size, "width x height", the one used last at the end
		bySize: Map<string, HTMLCanvasElement>;
	}

	/*
		Draws a 3D scene in the client with WebGL 2, from the 3D objects the engine sent, in place
		of the picture the engine rendered: each face triangulated as it is seen, a depth buffer,
		and the light of the scene on it. One WebGL context serves all scenes; each scene is drawn
		at its size in pixels into a picture laid onto the page where the scene stands. A few sizes
		of a scene are kept, since the main view and the previews of the slides draw it at their
		own, until the scene changes.
	*/
	export class Scene3DPainter {
		/// Whether scenes are drawn here; a switch of the debug panel while this is young.
		private static drawsHere: boolean = false;

		/// Counts the switches, so a drawing of the page that left the scenes to the engine is
		/// made again.
		private static switches: number = 0;

		private static gl: WebGL2RenderingContext | null | undefined;
		private static program: WebGLProgram | null = null;
		private static readonly pictures = new Map<number, Scene3DPictures>();

		/// How many sizes of one scene are kept: the main view, the slide panel and others draw
		/// the same scene at their own sizes.
		private static readonly sizesKept = 4;

		static isOn(): boolean {
			return Scene3DPainter.drawsHere && Scene3DPainter.context() !== null;
		}

		static setOn(on: boolean): void {
			if (on === Scene3DPainter.drawsHere) return;
			Scene3DPainter.drawsHere = on;
			++Scene3DPainter.switches;
			Scene3DPainter.pictures.clear();
		}

		static version(): number {
			return Scene3DPainter.switches;
		}

		/*
			Lays the picture of the scene onto the page: the scene's unit square goes where its
			placement puts it, from the page in twips as the context had it when the object holding
			the scene began to draw. The placement is on the page already, also for a scene of a
			chart active in place, whose drawing runs inside the mapping onto the chart's window.
			Answers whether it could, so the engine's picture is drawn where it could not.
		*/
		static drawInto(
			context: CanvasRenderingContext2D,
			data: VectorPrimitivesData,
			sceneId: number,
			onThePage: DOMMatrix,
		): boolean {
			const placement = Matrix2D.fromArray(
				data.objects.get(sceneId)?.scene3D?.placement,
			);
			if (!placement) return false;

			// the size of the unit square on the device, in pixels
			const onTheDevice = onThePage;
			const length = (x: number, y: number): number =>
				Math.hypot(
					onTheDevice.a * x + onTheDevice.c * y,
					onTheDevice.b * x + onTheDevice.d * y,
				);
			const width = Math.min(
				4096,
				Math.max(1, Math.round(length(placement.a, placement.b))),
			);
			const height = Math.min(
				4096,
				Math.max(1, Math.round(length(placement.c, placement.d))),
			);

			const picture = Scene3DPainter.pictureOf(data, sceneId, width, height);
			if (!picture) return false;

			context.save();
			context.setTransform(onThePage);
			context.transform(
				placement.a,
				placement.b,
				placement.c,
				placement.d,
				placement.e,
				placement.f,
			);
			context.drawImage(picture, 0, 0, 1, 1);
			context.restore();
			return true;
		}

		/// The picture of the scene at that size, drawn anew where the scene changed.
		private static pictureOf(
			data: VectorPrimitivesData,
			sceneId: number,
			width: number,
			height: number,
		): HTMLCanvasElement | null {
			const scene = data.objects.get(sceneId)?.scene3D;
			if (!scene) return null;
			const key = JSON.stringify([
				scene,
				Scene3D.objectsOf(data, sceneId).map((objectId: number) => {
					const object = data.objects.get(objectId);
					return [object?.transform3D, object?.primitives3D];
				}),
			]);
			// a scene that changed has all its sizes drawn anew
			let kept = Scene3DPainter.pictures.get(sceneId);
			if (kept?.key !== key) {
				kept = { key: key, bySize: new Map() };
				Scene3DPainter.pictures.set(sceneId, kept);
			}

			const size = width + 'x' + height;
			const ready = kept.bySize.get(size);
			if (ready) {
				// the one used last goes to the end, so the one used least is the first
				kept.bySize.delete(size);
				kept.bySize.set(size, ready);
				return ready;
			}

			const faces = Scene3D.facesInTheView(data, sceneId);
			if (!faces) return null;
			const picture = Scene3DPainter.paint(scene, faces, width, height);
			if (!picture) return null;
			kept.bySize.set(size, picture);
			if (kept.bySize.size > Scene3DPainter.sizesKept)
				kept.bySize.delete(kept.bySize.keys().next().value as string);
			return picture;
		}

		/// The WebGL 2 context all scenes are drawn with, null where there is none.
		private static context(): WebGL2RenderingContext | null {
			if (Scene3DPainter.gl !== undefined) return Scene3DPainter.gl;
			Scene3DPainter.gl = null;
			if (typeof OffscreenCanvas === 'undefined') return null;
			const gl = new OffscreenCanvas(1, 1).getContext('webgl2', {
				antialias: true,
				premultipliedAlpha: true,
			}) as WebGL2RenderingContext | null;
			if (!gl) return null;
			const program = Scene3DPainter.compile(gl);
			if (!program) return null;
			Scene3DPainter.program = program;
			Scene3DPainter.gl = gl;
			return gl;
		}

		private static readonly vertexShader = `#version 300 es
in vec3 position;
in vec3 color;
out vec3 lit;
void main() {
	lit = color;
	gl_Position = vec4(position, 1.0);
}`;

		private static readonly fragmentShader = `#version 300 es
precision highp float;
in vec3 lit;
out vec4 result;
void main() {
	result = vec4(lit, 1.0);
}`;

		private static compile(gl: WebGL2RenderingContext): WebGLProgram | null {
			const shader = (kind: number, source: string): WebGLShader | null => {
				const made = gl.createShader(kind);
				if (!made) return null;
				gl.shaderSource(made, source);
				gl.compileShader(made);
				if (!gl.getShaderParameter(made, gl.COMPILE_STATUS)) {
					window.app.console.warn(
						'Scene3DPainter: ' + gl.getShaderInfoLog(made),
					);
					return null;
				}
				return made;
			};
			const vertex = shader(gl.VERTEX_SHADER, Scene3DPainter.vertexShader);
			const fragment = shader(
				gl.FRAGMENT_SHADER,
				Scene3DPainter.fragmentShader,
			);
			const program = gl.createProgram();
			if (!vertex || !fragment || !program) return null;
			gl.attachShader(program, vertex);
			gl.attachShader(program, fragment);
			gl.linkProgram(program);
			return gl.getProgramParameter(program, gl.LINK_STATUS) ? program : null;
		}

		/// A colour of the document, "#rrggbb", as red, green and blue from 0 to 1.
		private static rgb(color: string | undefined): number[] {
			const value = parseInt((color ?? '#000000').slice(1), 16);
			return [
				((value >> 16) & 255) / 255,
				((value >> 8) & 255) / 255,
				(value & 255) / 255,
			];
		}

		/*
			The colour of a face in the light of the scene, as the engine works it out for flat
			shading in its simplest form for now: the ambient light, and per light as much of its
			colour as the face turns towards it, on the colour of the fill.
		*/
		private static lit(
			scene: Scene3DView,
			fill: number[],
			normal: Point3D,
		): number[] {
			const light = Scene3DPainter.rgb(scene.ambientLight);
			for (const one of scene.lights) {
				const direction = new Point3D(
					one.direction[0],
					one.direction[1],
					one.direction[2],
				);
				const length = direction.length();
				if (!length) continue;
				const facing = normal.dot(direction) / length;
				if (facing <= 0) continue;
				const color = Scene3DPainter.rgb(one.color);
				for (let part = 0; part < 3; ++part)
					light[part] += color[part] * facing;
			}
			return fill.map((value: number, part: number) =>
				Math.min(1, value * light[part]),
			);
		}

		/// Draws the faces into a picture of that size, null where WebGL fails.
		private static paint(
			scene: Scene3DView,
			faces: Scene3DFace[],
			width: number,
			height: number,
		): HTMLCanvasElement | null {
			const gl = Scene3DPainter.context();
			const program = Scene3DPainter.program;
			if (!gl || !program) return null;

			// the depth runs over what the faces span, laid into the range WebGL keeps
			let nearest = Infinity;
			let farthest = -Infinity;
			for (const face of faces)
				for (const polygon of face.seen.polygons)
					for (const point of polygon.points) {
						nearest = Math.min(nearest, point.z);
						farthest = Math.max(farthest, point.z);
					}
			const span = farthest - nearest || 1;

			const vertices: number[] = [];
			for (const face of faces) {
				const fill = face.primitive.fill;
				if (!fill) continue;

				// Every face is drawn and the depth buffer hides what lies behind, so the way a
				// face runs round says nothing here: its normal is turned towards the camera,
				// which sits at the origin of its space, and the face is lit from that side.
				const outer = face.inTheEye.polygons[0];
				let normal = outer.normal();
				const length = normal.length();
				if (!length || !outer.points.length) continue;
				normal = normal.times(1 / length);
				if (normal.dot(outer.points[0]) > 0) normal = normal.times(-1);
				const color = Scene3DPainter.lit(
					scene,
					Scene3DPainter.rgb(fill.color),
					normal,
				);

				const points = face.seen.polygons.flatMap(
					(polygon: Polygon3D) => polygon.points,
				);
				const triangles = Triangulator.triangulate(
					face.seen.polygons.map((polygon: Polygon3D) => polygon.points),
				);
				for (const index of triangles) {
					const point = points[index];
					vertices.push(
						point.x * 2 - 1,
						1 - point.y * 2,
						((point.z - nearest) / span) * 1.8 - 0.9,
						color[0],
						color[1],
						color[2],
					);
				}
			}

			const canvas = gl.canvas as OffscreenCanvas;
			canvas.width = width;
			canvas.height = height;
			gl.viewport(0, 0, width, height);
			gl.clearColor(0, 0, 0, 0);
			gl.clearDepth(1);
			gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
			gl.enable(gl.DEPTH_TEST);
			gl.depthFunc(gl.LESS);
			gl.useProgram(program);

			const buffer = gl.createBuffer();
			gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
			gl.bufferData(
				gl.ARRAY_BUFFER,
				new Float32Array(vertices),
				gl.STREAM_DRAW,
			);
			const stride = 6 * 4;
			const position = gl.getAttribLocation(program, 'position');
			const color = gl.getAttribLocation(program, 'color');
			gl.enableVertexAttribArray(position);
			gl.vertexAttribPointer(position, 3, gl.FLOAT, false, stride, 0);
			gl.enableVertexAttribArray(color);
			gl.vertexAttribPointer(color, 3, gl.FLOAT, false, stride, 3 * 4);
			gl.drawArrays(gl.TRIANGLES, 0, vertices.length / 6);
			gl.deleteBuffer(buffer);

			const picture = document.createElement('canvas');
			picture.width = width;
			picture.height = height;
			picture.getContext('2d')?.drawImage(canvas, 0, 0);
			return picture;
		}
	}
}
