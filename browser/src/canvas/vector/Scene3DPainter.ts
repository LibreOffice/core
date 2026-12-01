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
	/// A part of the scene's unit square, from its left and top to its right and bottom.
	interface Scene3DPart {
		left: number;
		top: number;
		right: number;
		bottom: number;
	}

	/// The picture of a part of a scene drawn here, with what the scene looked like and how many
	/// pixels a unit of the scene's square takes across and down.
	interface Scene3DPicture {
		key: string;
		picture: HTMLCanvasElement;
		part: Scene3DPart;
		across: number;
		down: number;
	}

	/// What the faces of one 3D object are drawn with: their corners and how they look.
	interface Scene3DBatch {
		primitive: Primitive3D;
		/// per corner the place (x, y, depth in the range WebGL keeps) and the normal in the eye
		vertices: number[];
	}

	/// How the light falls on the faces, the shade modes of the scene as the engine counts them.
	enum ShadeMode {
		Flat = 0,
		Phong = 1,
		Smooth = 2,
		Draft = 3,
	}

	/*
		Draws a 3D scene in the client with WebGL 2, from the 3D objects the engine sent, in place
		of the picture the engine rendered: each face triangulated as it is seen, a depth buffer,
		and the light of the scene on it as the engine works it out (SdrLightingAttribute::
		solveColorModel), per face, per corner or per pixel as the shade mode of the scene says.
		One WebGL context serves all scenes; the part of a scene seen is drawn at its size in
		pixels into a picture laid onto the page where that part stands.
	*/
	export class Scene3DPainter {
		/// Whether scenes are drawn here; a switch of the debug panel while this is young.
		private static drawsHere: boolean = false;

		/// Counts the switches, so a drawing of the page that left the scenes to the engine is
		/// made again.
		private static switches: number = 0;

		private static gl: WebGL2RenderingContext | null | undefined;
		private static program: WebGLProgram | null = null;

		/*
			The picture the main view drew last of each scene: only the part of the scene seen on
			the view, at the view's size, so a scene zoomed far in takes no more than the view. A
			preview of the slide takes it scaled down where it holds the whole scene, sharp enough;
			otherwise the preview draws its own and keeps nothing, as it keeps its own picture of
			the slide. It goes when the scene changes.
		*/
		private static readonly pictures = new Map<number, Scene3DPicture>();

		/// The most lights a scene has, as many as the engine allows.
		private static readonly maximumLights = 8;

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
			inTheMainView: boolean,
		): boolean {
			const placement = Matrix2D.fromArray(
				data.objects.get(sceneId)?.scene3D?.placement,
			);
			if (!placement) return false;

			// the scene's unit square on the device, in pixels
			const onTheDevice = onThePage.multiply(
				new DOMMatrix([
					placement.a,
					placement.b,
					placement.c,
					placement.d,
					placement.e,
					placement.f,
				]),
			);
			const across = Math.hypot(onTheDevice.a, onTheDevice.b);
			const down = Math.hypot(onTheDevice.c, onTheDevice.d);
			const part = Scene3DPainter.partSeen(context, onTheDevice);
			if (!part) return true;

			const picture = Scene3DPainter.pictureOf(
				data,
				sceneId,
				part,
				across,
				down,
				inTheMainView,
			);
			if (!picture) return false;

			context.save();
			context.setTransform(onTheDevice);
			// a larger picture shown smaller is scaled down smoothly
			context.imageSmoothingEnabled = true;
			context.imageSmoothingQuality = 'high';
			context.drawImage(
				picture.picture,
				picture.part.left,
				picture.part.top,
				picture.part.right - picture.part.left,
				picture.part.bottom - picture.part.top,
			);
			context.restore();
			return true;
		}

		/// The part of the scene's unit square that lies on the canvas, null where none does.
		private static partSeen(
			context: CanvasRenderingContext2D,
			onTheDevice: DOMMatrix,
		): Scene3DPart | null {
			const back = onTheDevice.inverse();
			const width = context.canvas.width;
			const height = context.canvas.height;
			let part: Scene3DPart = { left: 1, top: 1, right: 0, bottom: 0 };
			for (const [x, y] of [
				[0, 0],
				[width, 0],
				[0, height],
				[width, height],
			]) {
				const point = back.transformPoint(new DOMPoint(x, y));
				part = {
					left: Math.min(part.left, point.x),
					top: Math.min(part.top, point.y),
					right: Math.max(part.right, point.x),
					bottom: Math.max(part.bottom, point.y),
				};
			}
			part = {
				left: Math.max(0, part.left),
				top: Math.max(0, part.top),
				right: Math.min(1, part.right),
				bottom: Math.min(1, part.bottom),
			};
			return part.left < part.right && part.top < part.bottom ? part : null;
		}

		/*
			A picture of that part of the scene at that many pixels per unit of its square: the
			main view's kept one where it holds the part sharp enough, else one drawn now, which
			the main view keeps.
		*/
		private static pictureOf(
			data: VectorPrimitivesData,
			sceneId: number,
			part: Scene3DPart,
			across: number,
			down: number,
			inTheMainView: boolean,
		): Scene3DPicture | null {
			const scene = data.objects.get(sceneId)?.scene3D;
			if (!scene) return null;
			const key = JSON.stringify([
				scene,
				Scene3D.objectsOf(data, sceneId).map((objectId: number) => {
					const object = data.objects.get(objectId);
					return [object?.transform3D, object?.primitives3D];
				}),
			]);
			const kept = Scene3DPainter.pictures.get(sceneId);
			const near = 1e-9;
			if (
				kept?.key === key &&
				kept.part.left <= part.left + near &&
				kept.part.top <= part.top + near &&
				kept.part.right >= part.right - near &&
				kept.part.bottom >= part.bottom - near &&
				kept.across >= across * 0.99 &&
				kept.down >= down * 0.99 &&
				// the main view draws anew where it is zoomed out far, so its picture stays sharp
				(!inTheMainView || kept.across <= across * 1.5)
			)
				return kept;

			const faces = Scene3D.facesInTheView(data, sceneId);
			if (!faces) return null;
			const width = Math.min(
				4096,
				Math.max(1, Math.ceil((part.right - part.left) * across)),
			);
			const height = Math.min(
				4096,
				Math.max(1, Math.ceil((part.bottom - part.top) * down)),
			);
			const canvas = Scene3DPainter.paint(scene, faces, part, width, height);
			if (!canvas) return null;
			const picture: Scene3DPicture = {
				key: key,
				picture: canvas,
				part: part,
				across: width / (part.right - part.left),
				down: height / (part.bottom - part.top),
			};
			if (inTheMainView) Scene3DPainter.pictures.set(sceneId, picture);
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

		/*
			The light model of the engine (SdrLightingAttribute::solveColorModel) in one function,
			used per corner for flat and smooth shading and per pixel for phong: the emission, the
			ambient light on the colour, per light facing the normal its colour on the colour as
			much as the normal turns towards it, and for a light with specular the specular colour
			as much as the normal turns towards the middle of the light and the eye, to the power
			of the specular intensity. In the colour space of the engine for now; a better model
			takes the place of this function and the rest stays.
		*/
		private static readonly lightModel = `
uniform vec3 ambient;
uniform int lightCount;
uniform vec3 lightDirection[${Scene3DPainter.maximumLights}];
uniform vec3 lightColor[${Scene3DPainter.maximumLights}];
uniform bool lightSpecular[${Scene3DPainter.maximumLights}];
uniform vec3 materialColor;
uniform vec3 materialSpecular;
uniform vec3 materialEmission;
uniform float specularIntensity;
uniform int shadeMode;

vec3 solveColorModel(vec3 normal) {
	if (shadeMode == ${ShadeMode.Draft}) return materialColor;
	vec3 result = materialEmission + ambient * materialColor;
	if (length(normal) == 0.0) return clamp(result, 0.0, 1.0);
	vec3 eyeNormal = normalize(normal);
	for (int at = 0; at < ${Scene3DPainter.maximumLights}; ++at) {
		if (at >= lightCount) break;
		float facing = dot(lightDirection[at], eyeNormal);
		if (facing <= 0.0) continue;
		result += lightColor[at] * materialColor * facing;
		if (lightSpecular[at]) {
			vec3 halfway = normalize(lightDirection[at] + vec3(0.0, 0.0, 1.0));
			float shine = dot(halfway, eyeNormal);
			if (shine > 0.0) result += materialSpecular * pow(shine, specularIntensity);
		}
	}
	return clamp(result, 0.0, 1.0);
}`;

		private static readonly vertexShader = `#version 300 es
precision highp float;
precision highp int;
${Scene3DPainter.lightModel}
in vec3 position;
in vec3 normal;
out vec3 eyeNormal;
out vec3 lit;
void main() {
	eyeNormal = normal;
	lit = shadeMode == ${ShadeMode.Phong} ? vec3(0.0) : solveColorModel(normal);
	gl_Position = vec4(position, 1.0);
}`;

		private static readonly fragmentShader = `#version 300 es
precision highp float;
precision highp int;
${Scene3DPainter.lightModel}
in vec3 eyeNormal;
in vec3 lit;
out vec4 result;
void main() {
	result = vec4(shadeMode == ${ShadeMode.Phong} ? solveColorModel(eyeNormal) : lit, 1.0);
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
			if (gl.getProgramParameter(program, gl.LINK_STATUS)) return program;
			window.app.console.warn(
				'Scene3DPainter: ' + gl.getProgramInfoLog(program),
			);
			return null;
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
			The corners of the faces of the objects, grouped by object, as WebGL draws them, with
			the normals the engine's decomposition gives them, or the normal of the face's plane
			with flat shading and for an object without normals. A face whose plane turns away from
			the view is left out where the object is not seen from both sides, as the engine
			leaves it out; with two-sided lighting it is lit from the side seen.
		*/
		private static batchesOf(
			scene: Scene3DView,
			faces: Scene3DFace[],
			part: Scene3DPart,
		): Scene3DBatch[] {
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

			const byObject = new Map<Primitive3D, Scene3DFace[]>();
			for (const face of faces) {
				if (!face.primitive.fill) continue;
				const list = byObject.get(face.primitive);
				if (list) list.push(face);
				else byObject.set(face.primitive, [face]);
			}

			const batches: Scene3DBatch[] = [];
			byObject.forEach((objectFaces: Scene3DFace[], primitive: Primitive3D) => {
				const vertices: number[] = [];
				for (const face of objectFaces) {
					// the plane normal in the view, where the depth grows away from the eye
					const seenNormal = Scene3D.planeNormal(
						face.seen.polygons[0]?.points ?? [],
					);
					const away = seenNormal.z > 0;
					if (away && !primitive.surface?.doubleSided) continue;
					const mirror = away && scene.twoSidedLighting ? -1 : 1;

					const perPoint =
						scene.shadeMode === ShadeMode.Flat ? null : face.normals;
					const normals = (perPoint ?? []).flat();
					const points = face.seen.polygons.flatMap(
						(polygon: Polygon3D) => polygon.points,
					);
					for (const index of Triangulator.triangulate(
						face.seen.polygons.map((polygon: Polygon3D) => polygon.points),
					)) {
						const point = points[index];
						const normal = (
							(perPoint && normals[index]) ||
							face.planeNormal
						).times(mirror);
						vertices.push(
							((point.x - part.left) / (part.right - part.left)) * 2 - 1,
							1 - ((point.y - part.top) / (part.bottom - part.top)) * 2,
							((point.z - nearest) / span) * 1.8 - 0.9,
							normal.x,
							normal.y,
							normal.z,
						);
					}
				}
				batches.push({ primitive: primitive, vertices: vertices });
			});
			return batches;
		}

		/// Draws the faces of that part of the scene into a picture of that size, null where WebGL
		/// fails.
		private static paint(
			scene: Scene3DView,
			faces: Scene3DFace[],
			part: Scene3DPart,
			width: number,
			height: number,
		): HTMLCanvasElement | null {
			const gl = Scene3DPainter.context();
			const program = Scene3DPainter.program;
			if (!gl || !program) return null;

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

			// the scene's light, the same for all its objects
			const uniform = (name: string): WebGLUniformLocation | null =>
				gl.getUniformLocation(program, name);
			const lights = scene.lights.slice(0, Scene3DPainter.maximumLights);
			gl.uniform3fv(uniform('ambient'), Scene3DPainter.rgb(scene.ambientLight));
			gl.uniform1i(uniform('lightCount'), lights.length);
			gl.uniform1i(uniform('shadeMode'), scene.shadeMode);
			lights.forEach((light, at: number) => {
				const direction = new Point3D(
					light.direction[0],
					light.direction[1],
					light.direction[2],
				);
				const unit = direction.times(1 / (direction.length() || 1));
				gl.uniform3f(
					uniform('lightDirection[' + at + ']'),
					unit.x,
					unit.y,
					unit.z,
				);
				gl.uniform3fv(
					uniform('lightColor[' + at + ']'),
					Scene3DPainter.rgb(light.color),
				);
				gl.uniform1i(
					uniform('lightSpecular[' + at + ']'),
					light.specular ? 1 : 0,
				);
			});

			const position = gl.getAttribLocation(program, 'position');
			const normal = gl.getAttribLocation(program, 'normal');
			const stride = 6 * 4;
			for (const batch of Scene3DPainter.batchesOf(scene, faces, part)) {
				if (!batch.vertices.length) continue;
				const material = batch.primitive.surface?.material;
				gl.uniform3fv(
					uniform('materialColor'),
					Scene3DPainter.rgb(material?.color ?? batch.primitive.fill?.color),
				);
				gl.uniform3fv(
					uniform('materialSpecular'),
					Scene3DPainter.rgb(material?.specular),
				);
				gl.uniform3fv(
					uniform('materialEmission'),
					Scene3DPainter.rgb(material?.emission),
				);
				gl.uniform1f(
					uniform('specularIntensity'),
					material?.specularIntensity ?? 15,
				);

				const buffer = gl.createBuffer();
				gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
				gl.bufferData(
					gl.ARRAY_BUFFER,
					new Float32Array(batch.vertices),
					gl.STREAM_DRAW,
				);
				gl.enableVertexAttribArray(position);
				gl.vertexAttribPointer(position, 3, gl.FLOAT, false, stride, 0);
				gl.enableVertexAttribArray(normal);
				gl.vertexAttribPointer(normal, 3, gl.FLOAT, false, stride, 3 * 4);
				gl.drawArrays(gl.TRIANGLES, 0, batch.vertices.length / 6);
				gl.deleteBuffer(buffer);
			}

			const picture = document.createElement('canvas');
			picture.width = width;
			picture.height = height;
			picture.getContext('2d')?.drawImage(canvas, 0, 0);
			return picture;
		}
	}
}
