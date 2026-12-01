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

	/// What the faces or the lines of one 3D object are drawn with: their corners and how they
	/// look.
	interface Scene3DBatch {
		primitive: Primitive3D;
		/// per corner the place and the normal, both in the space of the camera
		vertices: number[];
		/// lines, two corners each, rather than triangles
		lines: boolean;
	}

	/// The tubes of the fat lines of one 3D object: per piece of a line its start, its end and
	/// the radius of the tube, seven numbers, all in the space of the camera.
	interface Scene3DTubes {
		primitive: Primitive3D;
		pieces: Float32Array;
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
		/// draws the tubes of fat lines
		private static tubeProgram: WebGLProgram | null = null;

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
		/// how far a hairline comes forward, in the depth WebGL keeps, which runs from -1 to 1
		private static readonly hairlineForward = 1e-3;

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
			const lines = Scene3D.linesInTheView(data, sceneId);
			const eyeToView = Scene3D.eyeToView(data, sceneId);
			if (!lines || !eyeToView) return null;
			const canvas = Scene3DPainter.paint(
				scene,
				faces,
				lines,
				eyeToView,
				part,
				width,
				height,
			);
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
			const program = Scene3DPainter.compile(
				gl,
				Scene3DPainter.vertexShader,
				Scene3DPainter.fragmentShader,
			);
			const tubeProgram = Scene3DPainter.compile(
				gl,
				Scene3DPainter.tubeVertexShader,
				Scene3DPainter.tubeFragmentShader,
			);
			if (!program || !tubeProgram) return null;
			Scene3DPainter.program = program;
			Scene3DPainter.tubeProgram = tubeProgram;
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
uniform mat4 eyeToClip;
// how far the corners come towards the eye, in the depth WebGL keeps
uniform float towardsTheEye;
in vec3 position;
in vec3 normal;
out vec3 eyeNormal;
out vec3 lit;
void main() {
	eyeNormal = normal;
	lit = shadeMode == ${ShadeMode.Phong} ? vec3(0.0) : solveColorModel(normal);
	gl_Position = eyeToClip * vec4(position, 1.0);
	gl_Position.z -= towardsTheEye * gl_Position.w;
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

		/*
			A fat line, as a tube round each of its pieces: the box round the piece is drawn, and
			each pixel of it casts the ray of the camera against the capsule of the piece - a
			cylinder of the line's width ending in half spheres - to find where it meets it, at
			which depth and with which normal; the half spheres of two pieces meeting round off
			their join. It is round at any size, where the engine builds the tube of six sides
			and its joins from polygons (PolygonTubePrimitive3D).
		*/
		private static readonly tubeVertexShader = `#version 300 es
precision highp float;
precision highp int;
uniform mat4 eyeToClip;
// a corner of the box round the piece: -1 or 1 along the piece, across it and up from it
in vec3 corner;
in vec3 start;
in vec3 end;
in float radius;
out vec3 eyePosition;
flat out vec3 pieceStart;
flat out vec3 pieceEnd;
flat out float pieceRadius;
void main() {
	// three directions at right angles, the first along the piece
	vec3 along = normalize(end - start);
	vec3 helper = abs(along.x) < 0.9 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0);
	vec3 across = normalize(cross(along, helper));
	vec3 up = cross(along, across);
	// the box reaches beyond the tube, so the pixels on its border lie inside the box
	float reach = radius * 1.5;
	eyePosition = (corner.x < 0.0 ? start : end)
		+ reach * (corner.x * along + corner.y * across + corner.z * up);
	pieceStart = start;
	pieceEnd = end;
	pieceRadius = radius;
	gl_Position = eyeToClip * vec4(eyePosition, 1.0);
}`;

		private static readonly tubeFragmentShader = `#version 300 es
precision highp float;
precision highp int;
${Scene3DPainter.lightModel}
uniform mat4 eyeToClip;
uniform bool perspective;
// the solid tubes first, then the fringe of their borders
uniform bool fringe;
in vec3 eyePosition;
flat in vec3 pieceStart;
flat in vec3 pieceEnd;
flat in float pieceRadius;
out vec4 result;

// where the ray from origin along direction first meets the sphere round centre, -1 where it misses
float meetSphere(vec3 origin, vec3 direction, vec3 centre) {
	vec3 fromCentre = origin - centre;
	float b = dot(direction, fromCentre);
	float h = b * b - dot(fromCentre, fromCentre) + pieceRadius * pieceRadius;
	return h >= 0.0 ? -b - sqrt(h) : -1.0;
}

// where the ray from origin along direction first meets the capsule, -1 where it misses
float meetCapsule(vec3 origin, vec3 direction) {
	vec3 axis = pieceEnd - pieceStart;
	vec3 fromStart = origin - pieceStart;
	float axisAxis = dot(axis, axis);
	float axisDirection = dot(axis, direction);
	float axisFrom = dot(axis, fromStart);
	float a = axisAxis - axisDirection * axisDirection;
	if (a <= 1e-9 * axisAxis) {
		// the ray runs along the piece: it meets one of the ends first
		float first = meetSphere(origin, direction, pieceStart);
		float second = meetSphere(origin, direction, pieceEnd);
		if (first < 0.0) return second;
		if (second < 0.0) return first;
		return min(first, second);
	}
	float b = axisAxis * dot(direction, fromStart) - axisFrom * axisDirection;
	float c = axisAxis * dot(fromStart, fromStart) - axisFrom * axisFrom
		- pieceRadius * pieceRadius * axisAxis;
	float h = b * b - a * c;
	if (h < 0.0) return -1.0;
	float t = (-b - sqrt(h)) / a;
	float along = axisFrom + t * axisDirection;
	if (along > 0.0 && along < axisAxis) return t;
	return meetSphere(origin, direction, along <= 0.0 ? pieceStart : pieceEnd);
}

// the point of the piece nearest to the ray, and the point of the ray nearest to that
void nearest(vec3 origin, vec3 direction, out vec3 onThePiece, out vec3 onTheRay) {
	vec3 axis = pieceEnd - pieceStart;
	vec3 fromOrigin = pieceStart - origin;
	float axisAxis = dot(axis, axis);
	float axisDirection = dot(axis, direction);
	float axisFrom = dot(axis, fromOrigin);
	float directionFrom = dot(direction, fromOrigin);
	float below = axisAxis - axisDirection * axisDirection;
	float share = below > 1e-9 * axisAxis ?
		(axisDirection * directionFrom - axisFrom) / below : 0.0;
	share = clamp(share, 0.0, 1.0);
	onThePiece = pieceStart + share * axis;
	onTheRay = origin + dot(onThePiece - origin, direction) * direction;
}

void main() {
	vec3 origin = perspective ? vec3(0.0) : vec3(eyePosition.xy, 0.0);
	vec3 direction = perspective ? normalize(eyePosition) : vec3(0.0, 0.0, -1.0);

	// how much of the pixel the tube covers, from how far the ray passes the piece measured
	// against how much that distance changes from one pixel to the next
	vec3 onThePiece;
	vec3 onTheRay;
	nearest(origin, direction, onThePiece, onTheRay);
	float distance = length(onTheRay - onThePiece);
	float perPixel = max(fwidth(distance), 1e-6);
	float covered = clamp((pieceRadius - distance) / perPixel + 0.5, 0.0, 1.0);
	if (fringe ? covered <= 0.0 || covered >= 1.0 : covered < 1.0) discard;

	// a pixel on the border is shaded as the tube looks just inside it: its ray moves towards
	// the piece until it passes at most nine tenths of the radius from it
	vec3 inwards = onThePiece - onTheRay;
	float move = max(distance - 0.9 * pieceRadius, 0.0);
	vec3 shifted = distance > 0.0 ? origin + inwards * (move / distance) : origin;
	float t = meetCapsule(shifted, direction);
	if (t < 0.0) discard;
	vec3 hit = shifted + t * direction;
	vec3 axis = pieceEnd - pieceStart;
	float share = clamp(dot(hit - pieceStart, axis) / dot(axis, axis), 0.0, 1.0);
	vec3 normal = hit - (pieceStart + share * axis);
	vec4 clip = eyeToClip * vec4(hit, 1.0);
	gl_FragDepth = clip.z / clip.w * 0.5 + 0.5;
	vec3 color = solveColorModel(normal);
	result = fringe ? vec4(color * covered, covered) : vec4(color, 1.0);
}`;

		private static compile(
			gl: WebGL2RenderingContext,
			vertexSource: string,
			fragmentSource: string,
		): WebGLProgram | null {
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
			const vertex = shader(gl.VERTEX_SHADER, vertexSource);
			const fragment = shader(gl.FRAGMENT_SHADER, fragmentSource);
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
			faces: Scene3DFace[],
			scene: Scene3DView,
		): Scene3DBatch[] {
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
					const eyePoints = face.inTheEye.polygons.flatMap(
						(polygon: Polygon3D) => polygon.points,
					);
					for (const index of Triangulator.triangulate(
						face.seen.polygons.map((polygon: Polygon3D) => polygon.points),
					)) {
						const point = eyePoints[index];
						const normal = (
							(perPoint && normals[index]) ||
							face.planeNormal
						).times(mirror);
						vertices.push(
							point.x,
							point.y,
							point.z,
							normal.x,
							normal.y,
							normal.z,
						);
					}
				}
				batches.push({
					primitive: primitive,
					vertices: vertices,
					lines: false,
				});
			});
			return batches;
		}

		/// The lines of the objects as WebGL draws them, two corners per piece, in the space of
		/// the camera. A line is drawn thin in its colour, unlit, as the engine draws a hairline.
		private static lineBatchesOf(lines: Scene3DLines[]): Scene3DBatch[] {
			const hairlines = lines.filter((one: Scene3DLines) => one.radius <= 0);
			return hairlines.map((one: Scene3DLines) => {
				const vertices: number[] = [];
				for (const line of one.inTheEye) {
					const points = line.points;
					const pieces = line.closed ? points.length : points.length - 1;
					if (points.length < 2) continue;
					for (let at = 0; at < pieces; ++at)
						for (const point of [points[at], points[(at + 1) % points.length]])
							vertices.push(point.x, point.y, point.z, 0, 0, 0);
				}
				return { primitive: one.primitive, vertices: vertices, lines: true };
			});
		}

		/// The pieces of the fat lines, each drawn as a box round its capsule: the piece and its
		/// radius beyond it at both ends.
		private static tubesOf(lines: Scene3DLines[]): Scene3DTubes[] {
			const fat = lines.filter((one: Scene3DLines) => one.radius > 0);
			return fat.map((one: Scene3DLines) => {
				const count = one.inTheEye.reduce(
					(sum: number, line: Polygon3D) => sum + line.points.length,
					0,
				);
				const pieces = new Float32Array(count * 7);
				let at = 0;
				for (const line of one.inTheEye) {
					const points = line.points;
					const last = line.closed ? points.length : points.length - 1;
					for (let index = 0; index < last; ++index) {
						const start = points[index];
						const end = points[(index + 1) % points.length];
						if (start.x === end.x && start.y === end.y && start.z === end.z)
							continue;
						pieces.set(
							[start.x, start.y, start.z, end.x, end.y, end.z, one.radius],
							at,
						);
						at += 7;
					}
				}
				return { primitive: one.primitive, pieces: pieces.subarray(0, at) };
			});
		}

		/// The corners of a box as the tube program takes them, -1 or 1 along a piece, across it
		/// and up from it, two triangles for each of the six sides.
		private static readonly boxCorners = (() => {
			const sides = [
				[0, 1, 3, 2],
				[4, 6, 7, 5],
				[0, 4, 5, 1],
				[2, 3, 7, 6],
				[0, 2, 6, 4],
				[1, 5, 7, 3],
			];
			const corners: number[] = [];
			for (const side of sides)
				for (const index of [0, 1, 2, 0, 2, 3])
					corners.push(
						side[index] & 4 ? 1 : -1,
						side[index] & 2 ? 1 : -1,
						side[index] & 1 ? 1 : -1,
					);
			return new Float32Array(corners);
		})();

		/*
			The way from the space of the camera to the clip space of WebGL for the part of the
			scene drawn: the scene's own way onto its unit square, then that part of the square
			onto the picture and the depth the objects span onto the range WebGL keeps. As one
			matrix it leaves the division by depth to WebGL, which then interpolates everything
			along a face as the camera sees it.
		*/
		private static eyeToClip(
			eyeToView: Matrix3D,
			part: Scene3DPart,
			nearest: number,
			farthest: number,
		): Float32Array {
			const width = part.right - part.left;
			const height = part.bottom - part.top;
			const span = farthest - nearest || 1;
			const ontoThePicture = Matrix3D.fromArray([
				2 / width,
				0,
				0,
				(-2 * part.left) / width - 1,
				0,
				-2 / height,
				0,
				1 + (2 * part.top) / height,
				0,
				0,
				1.8 / span,
				(-1.8 * nearest) / span - 0.9,
				0,
				0,
				0,
				1,
			]) as Matrix3D;
			const rows = eyeToView.then(ontoThePicture).toArray();
			// WebGL takes the matrix column by column
			const columns = new Float32Array(16);
			for (let row = 0; row < 4; ++row)
				for (let column = 0; column < 4; ++column)
					columns[column * 4 + row] = rows[row * 4 + column];
			return columns;
		}

		/// Draws the faces of that part of the scene into a picture of that size, null where WebGL
		/// fails.
		private static paint(
			scene: Scene3DView,
			faces: Scene3DFace[],
			lines: Scene3DLines[],
			eyeToView: Matrix3D,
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
			// the depth runs over what the faces and the lines span in the view, with the
			// tubes round the fat lines
			const tubes = Scene3DPainter.tubesOf(lines);
			let nearest = Infinity;
			let farthest = -Infinity;
			const seen = (point: Point3D): void => {
				nearest = Math.min(nearest, point.z);
				farthest = Math.max(farthest, point.z);
			};
			for (const face of faces)
				for (const polygon of face.seen.polygons) polygon.points.forEach(seen);
			for (const one of lines)
				for (const line of one.seen) line.points.forEach(seen);
			// a tube reaches its radius towards and away from the eye beyond its piece
			for (const one of tubes)
				for (let at = 0; at < one.pieces.length; at += 7) {
					const radius = one.pieces[at + 6];
					for (const end of [at, at + 3])
						for (const towards of [-radius, radius])
							seen(
								eyeToView.apply(
									new Point3D(
										one.pieces[end],
										one.pieces[end + 1],
										one.pieces[end + 2] + towards,
									),
								),
							);
				}
			const eyeToClip = Scene3DPainter.eyeToClip(
				eyeToView,
				part,
				nearest,
				farthest,
			);

			// the scene's light, the same for all its objects
			const lights = scene.lights.slice(0, Scene3DPainter.maximumLights);
			const useLit = (
				used: WebGLProgram,
			): ((name: string) => WebGLUniformLocation | null) => {
				gl.useProgram(used);
				const uniform = (name: string): WebGLUniformLocation | null =>
					gl.getUniformLocation(used, name);
				gl.uniformMatrix4fv(uniform('eyeToClip'), false, eyeToClip);
				gl.uniform3fv(
					uniform('ambient'),
					Scene3DPainter.rgb(scene.ambientLight),
				);
				gl.uniform1i(uniform('lightCount'), lights.length);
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
				return uniform;
			};
			const useMaterial = (
				uniform: (name: string) => WebGLUniformLocation | null,
				primitive: Primitive3D,
				color: string | undefined,
				shadeMode: number,
			): void => {
				const material = primitive.surface?.material;
				gl.uniform1i(uniform('shadeMode'), shadeMode);
				gl.uniform3fv(uniform('materialColor'), Scene3DPainter.rgb(color));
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
			};
			// the corners of all batches, given back after the drawing
			const buffers: (WebGLBuffer | null)[] = [];
			const upload = (data: Float32Array): WebGLBuffer | null => {
				const buffer = gl.createBuffer();
				gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
				gl.bufferData(gl.ARRAY_BUFFER, data, gl.STREAM_DRAW);
				buffers.push(buffer);
				return buffer;
			};
			// points the attributes at the buffer, per corner or per instance, and tells how
			// many corners or instances it holds
			const point = (
				used: WebGLProgram,
				buffer: WebGLBuffer | null,
				attributes: [string, number][],
				perInstance: boolean,
			): number => {
				gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
				const stride = attributes.reduce(
					(sum: number, attribute: [string, number]) => sum + attribute[1],
					0,
				);
				let offset = 0;
				for (const [name, size] of attributes) {
					const location = gl.getAttribLocation(used, name);
					if (location >= 0) {
						gl.enableVertexAttribArray(location);
						gl.vertexAttribPointer(
							location,
							size,
							gl.FLOAT,
							false,
							stride * 4,
							offset * 4,
						);
						gl.vertexAttribDivisor(location, perInstance ? 1 : 0);
					}
					offset += size;
				}
				return (
					gl.getBufferParameter(gl.ARRAY_BUFFER, gl.BUFFER_SIZE) / 4 / stride
				);
			};
			const feed = (
				used: WebGLProgram,
				vertices: number[],
				attributes: [string, number][],
			): number =>
				point(used, upload(new Float32Array(vertices)), attributes, false);
			const disableAttributes = (used: WebGLProgram): void => {
				const count = gl.getProgramParameter(used, gl.ACTIVE_ATTRIBUTES);
				for (let at = 0; at < count; ++at) {
					const name = gl.getActiveAttrib(used, at)?.name;
					if (!name) continue;
					const location = gl.getAttribLocation(used, name);
					gl.vertexAttribDivisor(location, 0);
					gl.disableVertexAttribArray(location);
				}
			};

			let uniform = useLit(program);
			const batches = Scene3DPainter.batchesOf(faces, scene).concat(
				Scene3DPainter.lineBatchesOf(lines),
			);
			for (const batch of batches) {
				if (!batch.vertices.length) continue;
				// a hairline takes its own colour unlit, as the draft shade mode gives a colour
				useMaterial(
					uniform,
					batch.primitive,
					batch.lines ?
						batch.primitive.line?.color
					:	(batch.primitive.surface?.material?.color ??
							batch.primitive.fill?.color),
					batch.lines ? ShadeMode.Draft : scene.shadeMode,
				);
				// a hairline lies on the edges of faces, it comes a little forward to be seen
				gl.uniform1f(
					uniform('towardsTheEye'),
					batch.lines ? Scene3DPainter.hairlineForward : 0,
				);
				const count = feed(program, batch.vertices, [
					['position', 3],
					['normal', 3],
				]);
				gl.drawArrays(batch.lines ? gl.LINES : gl.TRIANGLES, 0, count);
			}
			disableAttributes(program);

			// a tube is lit with the line's colour as its material, as the engine lights it
			const tubeProgram = Scene3DPainter.tubeProgram;
			if (tubeProgram && tubes.length) {
				uniform = useLit(tubeProgram);
				gl.uniform1i(uniform('perspective'), scene.perspective ? 1 : 0);
				// one box of corners for all pieces, each piece an instance of it
				const corners = point(
					tubeProgram,
					upload(Scene3DPainter.boxCorners),
					[['corner', 3]],
					false,
				);
				const pieceBuffers = tubes.map((one: Scene3DTubes) =>
					upload(one.pieces),
				);
				/*
					Two passes: the tubes solid where they cover a whole pixel, then the fringe of
					their borders laid over what lies behind it, so a border is smooth over the
					empty space and over the tubes and faces behind.
				*/
				for (const fringe of [false, true]) {
					gl.uniform1i(uniform('fringe'), fringe ? 1 : 0);
					if (fringe) {
						gl.enable(gl.BLEND);
						gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
						gl.depthMask(false);
					}
					for (const [index, one] of tubes.entries()) {
						if (!one.pieces.length) continue;
						useMaterial(
							uniform,
							one.primitive,
							one.primitive.line?.color,
							scene.shadeMode,
						);
						const instances = point(
							tubeProgram,
							pieceBuffers[index],
							[
								['start', 3],
								['end', 3],
								['radius', 1],
							],
							true,
						);
						gl.drawArraysInstanced(gl.TRIANGLES, 0, corners, instances);
					}
				}
				disableAttributes(tubeProgram);
				gl.disable(gl.BLEND);
				gl.depthMask(true);
			}
			for (const buffer of buffers) gl.deleteBuffer(buffer);

			const picture = document.createElement('canvas');
			picture.width = width;
			picture.height = height;
			picture.getContext('2d')?.drawImage(canvas, 0, 0);
			return picture;
		}
	}
}
