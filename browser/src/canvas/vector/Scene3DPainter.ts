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

	/*
		The faces, the hairlines or the tube pieces of a 3D object on the GPU, in the space of its
		primitive, so they stay the same whatever moves or turns the object or its scene. Objects
		that look the same share them, and they are kept for as long as one of them is drawn.
	*/
	interface Scene3DKept {
		/// per corner the place, the normal and the place in the texture, with smooth shading
		/// then the whole face of four corners it belongs to; for tubes per piece its start, its
		/// end, its radius, and for each end 1 where it is cut flat, 0 where it is round. Null
		/// where there is nothing to draw.
		buffer: WebGLBuffer | null;
		/// how many corners, or pieces of tubes
		count: number;
		/// how many numbers each corner or piece takes
		size: number;
		/// whether these are the pieces of tubes
		tubes: boolean;
		/// the radius of the tubes in the space of the primitive, 0 for anything else
		radius: number;
		/// smallest x, y and z of the box all of it fills, then the largest
		box: number[];
		/// when it was drawn last, so what is not drawn any more goes
		usedAt: number;
		/// what its buffer takes on the GPU
		bytes: number;
	}

	/// A 3D object as one drawing of its scene draws it.
	interface Scene3DDrawn {
		object: Scene3DObjectInTheEye;
		/// the faces, the lines or the tubes
		kept: Scene3DKept;
		lines: boolean;
		seeThrough: boolean;
		/// the pixels of a picture it keeps: 0 all, 1 the fully opaque ones, 2 the others
		pictureCut: number;
		/// how far the middle of its faces lies from the eye, in the depth of the view
		depth: number;
	}

	/// What one drawing of a scene draws, and the depth it spans in the view.
	interface Scene3DDrawing {
		scene: Scene3DView;
		eyeToView: Matrix3D;
		nearest: number;
		farthest: number;
		/// the opaque faces and the lines first, then the faces one sees through from the
		/// farthest object to the nearest
		batches: Scene3DDrawn[];
		tubes: Scene3DDrawn[];
	}

	/// Geometry made for the GPU, before it goes there.
	interface Scene3DMade {
		values: Float32Array;
		/// how many numbers each corner or piece takes
		size: number;
		tubes: boolean;
		radius: number;
		box: number[];
	}

	/// The keys a primitive's faces and lines are kept under.
	interface Scene3DKeys {
		faces: string;
		lines: string;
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
		of the picture the engine rendered: each face triangulated in its own plane, a depth
		buffer, and the light of the scene on it as the engine works it out (SdrLightingAttribute::
		solveColorModel), per face, per corner or per pixel as the shade mode of the scene says.
		One WebGL context serves all scenes. The geometry of each 3D object is kept on the GPU in
		the space of its primitive; every drawing only gives each object its way into the eye and
		draws the part of the scene seen at its size, so a zoom, a turn of the scene or a move of
		one of its objects draws at once.
	*/
	export class Scene3DPainter {
		/// Whether scenes are drawn here; a switch of the debug panel while this is young.
		private static drawsHere: boolean = false;

		/// Counts the switches, so a drawing of the page that left the scenes to the engine is
		/// made again.
		private static switches: number = 0;
		/// the pages the scenes that come as primitives stand on, null for one we cannot draw
		private static primitivePages = new WeakMap<
			ScenePrimitive,
			VectorPrimitivesData | null
		>();
		private static primitivePagesMade: number = 0;
		/// the id of the scene on such a page, its 3D objects follow it
		private static readonly primitiveSceneId = 1;
		private static gl: WebGL2RenderingContext | null | undefined;
		private static program: WebGLProgram | null = null;
		/// draws the tubes of fat lines
		private static tubeProgram: WebGLProgram | null = null;
		/// the pictures of fills as WebGL textures, by their checksums
		private static readonly textures = new Map<number, WebGLTexture>();
		/// the images the client holds, by their checksums, for the scene being drawn
		private static imageFor: BitmapLookup | undefined;
		/// the geometry of the 3D objects on the GPU, by its key
		private static readonly kept = new Map<string, Scene3DKept>();
		private static readonly keysOf = new WeakMap<Primitive3D, Scene3DKeys>();
		/// the corners of the box drawn round each piece of a tube, on the GPU
		private static boxBuffer: WebGLBuffer | null = null;
		/// how long geometry not drawn stays on the GPU, in ms, and how much all of it may take
		/// there, what was drawn least recently going first beyond that
		private static readonly keptFor = 60000;
		private static readonly keptBytes = 64 * 1024 * 1024;

		/// The most lights a scene has, as many as the engine allows.
		private static readonly maximumLights = 8;
		/// numbers per piece of a tube: start, end, radius and whether each end is cut flat
		private static readonly pieceSize = 9;
		/// numbers per corner of a face or a line: place, normal and place in the texture
		private static readonly cornerSize = 8;
		/// numbers per corner of a face with smooth shading: as above, then 4 where the face has
		/// four corners, 0 where not, and the place and the normal of each of these four
		private static readonly wholeFaceCornerSize = 8 + 1 + 24;
		/// the numbers of a corner as the face program takes them
		private static readonly cornerAttributes: [string, number][] = [
			['position', 3],
			['normal', 3],
			['textureCoordinate', 2],
		];
		/// the numbers of the whole face of four corners that follow with smooth shading
		private static readonly wholeFaceAttributes: [string, number][] = [
			['faceCorners', 1],
			['faceCorner0', 3],
			['faceNormal0', 3],
			['faceCorner1', 3],
			['faceNormal1', 3],
			['faceCorner2', 3],
			['faceNormal2', 3],
			['faceCorner3', 3],
			['faceNormal3', 3],
		];
		/// the most colour stops of a gradient the shader takes
		private static readonly maximumStops = 16;
		/// how far a hairline comes forward, in the depth WebGL keeps, which runs from -1 to 1
		private static readonly hairlineForward = 1e-3;

		static isOn(): boolean {
			return Scene3DPainter.drawsHere && Scene3DPainter.context() !== null;
		}

		/// What is told that the scenes are switched to be drawn here or no longer, with the new
		/// state, while the old one still holds; where the context is lost, it is gone already.
		private static readonly beforeSwitchListeners = new Set<
			(on: boolean) => void
		>();

		static beforeSwitch(listener: (on: boolean) => void): void {
			Scene3DPainter.beforeSwitchListeners.add(listener);
		}

		static setOn(on: boolean): void {
			if (on === Scene3DPainter.drawsHere) return;
			for (const listener of Scene3DPainter.beforeSwitchListeners) listener(on);
			Scene3DPainter.drawsHere = on;
			++Scene3DPainter.switches;
			Scene3DPainter.forget(() => true);
		}

		/*
			The browser took the WebGL context away, as the GPU was reset or needed elsewhere:
			the scenes are no longer drawn here, as for a switch, but no last drawing can be
			made, the context is lost already. All we had on the GPU is gone with it.
		*/
		private static lostContext(event: Event): void {
			// so the browser gives the context back once it can
			event.preventDefault();
			if (Scene3DPainter.drawsHere)
				for (const listener of Scene3DPainter.beforeSwitchListeners)
					listener(false);
			++Scene3DPainter.switches;
			Scene3DPainter.dropGpuState();
			window.app.sectionContainer?.requestReDraw();
		}

		/// The browser gave the WebGL context back: we start again with a new one, and the
		/// scenes are drawn here again where they were before.
		private static restoredContext(): void {
			if (Scene3DPainter.drawsHere)
				for (const listener of Scene3DPainter.beforeSwitchListeners)
					listener(true);
			Scene3DPainter.dropGpuState();
			Scene3DPainter.gl = undefined;
			++Scene3DPainter.switches;
			window.app.sectionContainer?.requestReDraw();
		}

		/// Forgets all we keep on the GPU, without deleting it there.
		private static dropGpuState(): void {
			Scene3DPainter.kept.clear();
			Scene3DPainter.textures.clear();
			Scene3DPainter.boxBuffer = null;
		}

		static version(): number {
			return Scene3DPainter.switches;
		}

		/// Lets go of the geometry the test picks, and of its buffers on the GPU.
		private static forget(picks: (kept: Scene3DKept) => boolean): void {
			const gl = Scene3DPainter.gl;
			for (const [key, kept] of Scene3DPainter.kept) {
				if (!picks(kept)) continue;
				if (gl && kept.buffer) gl.deleteBuffer(kept.buffer);
				Scene3DPainter.kept.delete(key);
			}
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
			_inTheMainView: boolean,
			imageFor?: BitmapLookup,
			only?: number[],
		): boolean {
			Scene3DPainter.imageFor = imageFor;
			// a scene with an object of a kind not made here keeps the engine's picture
			if (!Scene3D.takes(data, sceneId)) return false;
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

			const drawing = Scene3DPainter.drawingOf(data, sceneId, only);
			if (!drawing) return false;
			const width = Math.min(
				4096,
				Math.max(1, Math.ceil((part.right - part.left) * across)),
			);
			const height = Math.min(
				4096,
				Math.max(1, Math.ceil((part.bottom - part.top) * down)),
			);
			const canvas = Scene3DPainter.paint(drawing, part, width, height);
			if (!canvas) return false;

			// the drawing stands in the top left corner of the canvas WebGL draws into
			context.save();
			context.setTransform(onTheDevice);
			context.imageSmoothingEnabled = true;
			context.imageSmoothingQuality = 'high';
			context.drawImage(
				canvas,
				0,
				0,
				width,
				height,
				part.left,
				part.top,
				part.right - part.left,
				part.bottom - part.top,
			);
			context.restore();
			return true;
		}

		/*
			Draws a scene that comes as a primitive inside the drawing of an object, as the
			extrusion of a custom shape or a chart has it, placed from where the context is now.
			We hold the scene as a page of its own, with the scene and its 3D objects as objects
			on it. Answers whether it could, so the engine's picture is drawn where it could not.
		*/
		static drawPrimitive(
			context: CanvasRenderingContext2D,
			scene: ScenePrimitive,
			imageFor?: BitmapLookup,
		): boolean {
			if (!Scene3DPainter.isOn()) return false;
			return Scene3DPainter.drawScenePrimitive(context, scene, imageFor);
		}

		/// Whether WebGL 2 is there to draw with, whether the scenes of the page are drawn here
		/// or not.
		static canDraw(): boolean {
			return Scene3DPainter.context() !== null;
		}

		/*
			Draws the scene of a control, as the previews of a dialog have it, placed from where
			the context is now. Controls are drawn here wherever WebGL 2 is there, as their scenes
			are small. Answers whether it could.
		*/
		static drawControlScene(
			context: CanvasRenderingContext2D,
			scene: ScenePrimitive,
		): boolean {
			return Scene3DPainter.drawScenePrimitive(context, scene);
		}

		private static drawScenePrimitive(
			context: CanvasRenderingContext2D,
			scene: ScenePrimitive,
			imageFor?: BitmapLookup,
		): boolean {
			const page = Scene3DPainter.pageOf(scene);
			return (
				page !== null &&
				Scene3DPainter.drawInto(
					context,
					page,
					Scene3DPainter.primitiveSceneId,
					context.getTransform(),
					false,
					imageFor,
				)
			);
		}

		/*
			Draws a scene a running drag changes in 3D, as it will look, all of it in one, so what
			changes lies in front of or behind the rest as it will: the part as withTheTransforms
			gives it. Placed from where the context is now, the page in twips. Answers whether it
			could.
		*/
		static drawTurned(
			context: CanvasRenderingContext2D,
			turnedData: VectorPrimitivesData,
			sceneId: number,
		): boolean {
			if (!Scene3DPainter.isOn()) return false;
			return Scene3DPainter.drawInto(
				context,
				turnedData,
				sceneId,
				context.getTransform(),
				true,
				Scene3DPainter.imageFor,
			);
		}

		/// The part with those 3D transforms given to the objects of the scene, and the view of the
		/// scene as they leave it, or null where the scene is not there.
		static withTheTransforms(
			data: VectorPrimitivesData,
			sceneId: number,
			turned: Map<number, Matrix3D>,
		): VectorPrimitivesData | null {
			const view = Scene3D.viewAfter(data, sceneId, turned);
			const scene = data.objects.get(sceneId);
			if (!view || !scene) return null;

			const objects = new Map(data.objects);
			for (const [id, transform] of turned) {
				const object = objects.get(id);
				if (object && id !== sceneId)
					objects.set(id, { ...object, transform3D: transform.toArray() });
			}
			objects.set(sceneId, { ...scene, scene3D: view });
			return { ...data, objects: objects };
		}

		/// The page a scene that comes as a primitive stands on, made once for each primitive.
		private static pageOf(scene: ScenePrimitive): VectorPrimitivesData | null {
			const kept = Scene3DPainter.primitivePages.get(scene);
			if (kept !== undefined) return kept;

			let page: VectorPrimitivesData | null = null;
			if (scene.scene3D && scene.primitives3D?.length) {
				const sceneId = Scene3DPainter.primitiveSceneId;
				const objects = new Map<number, SlideObject>();
				objects.set(sceneId, {
					id: sceneId,
					objectKind: Scene3D.sceneKind,
					scene3D: scene.scene3D,
				});
				// each 3D object right after the scene, carried into it by its groups
				scene.primitives3D.forEach((primitive: Primitive3D, index: number) => {
					const id = sceneId + 1 + index;
					objects.set(id, {
						id: id,
						parent: sceneId,
						transform3D: primitive.toScene,
						primitives3D: [primitive],
					});
				});
				page = {
					// a name of its own, so what is kept for a page keeps apart from the slides
					partId: 'scene primitive ' + ++Scene3DPainter.primitivePagesMade,
					mode: 0,
					version: 0,
					slideWidth: 0,
					slideHeight: 0,
					objects: objects,
					order: Array.from(objects.keys()),
				};
			}
			Scene3DPainter.primitivePages.set(scene, page);
			return page;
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
			What a drawing of the scene draws: each 3D object with its geometry, kept on the GPU
			where an object of that look was drawn before, else made now as the engine's
			decompositions make it, and the depth all of it spans in the view, from the boxes of
			the objects as they lie now. Geometry not drawn for a while is let go.
		*/
		private static drawingOf(
			data: VectorPrimitivesData,
			sceneId: number,
			only?: number[],
		): Scene3DDrawing | null {
			const scene = data.objects.get(sceneId)?.scene3D;
			const gl = Scene3DPainter.context();
			const objects = Scene3D.objectsInTheEye(data, sceneId)?.filter(
				(object: Scene3DObjectInTheEye) =>
					!only ||
					only.some((id: number) => Scene3D.liesIn(data, object.id, id)),
			);
			const eyeToView = Scene3D.eyeToView(data, sceneId);
			if (!scene || !gl || !objects || !eyeToView) return null;
			const now = performance.now();
			Scene3DPainter.forget(
				(one: Scene3DKept) => now - one.usedAt > Scene3DPainter.keptFor,
			);

			let nearest = Infinity;
			let farthest = -Infinity;
			// the depth in the view of a point in the eye
			const depthOf = (point: Point3D): number => eyeToView.apply(point).z;
			// the corners of the box in the eye, a tube reaching its radius towards and away
			// from the eye beyond them
			const span = (
				kept: Scene3DKept,
				toTheEye: Matrix3D,
				reach: number,
			): void => {
				const box = kept.box;
				for (let corner = 0; corner < 8; ++corner) {
					const inTheEye = toTheEye.apply(
						new Point3D(
							box[corner & 1 ? 3 : 0],
							box[corner & 2 ? 4 : 1],
							box[corner & 4 ? 5 : 2],
						),
					);
					for (const towards of reach ? [-reach, reach] : [0]) {
						const depth = depthOf(
							new Point3D(inTheEye.x, inTheEye.y, inTheEye.z + towards),
						);
						nearest = Math.min(nearest, depth);
						farthest = Math.max(farthest, depth);
					}
				}
			};

			const faces: Scene3DDrawn[] = [];
			const hairlines: Scene3DDrawn[] = [];
			const tubes: Scene3DDrawn[] = [];
			const flat = scene.shadeMode === ShadeMode.Flat;
			const smooth = scene.shadeMode === ShadeMode.Smooth;
			for (const object of objects) {
				const primitive = object.primitive;
				const keys = Scene3DPainter.keysFor(primitive);
				if (primitive.fill) {
					const kept = Scene3DPainter.keptUnder(
						gl,
						(flat ? 'flat faces '
						: smooth ? 'smooth faces '
						: 'faces ') + keys.faces,
						now,
						() => Scene3DPainter.facesOf(primitive, flat, smooth),
					);
					if (kept.buffer) {
						span(kept, object.toTheEye, 0);
						const box = kept.box;
						const drawn: Scene3DDrawn = {
							object: object,
							kept: kept,
							lines: false,
							seeThrough: Scene3DPainter.isSeeThrough(primitive),
							pictureCut: 0,
							depth: depthOf(
								object.toTheEye.apply(
									new Point3D(
										(box[0] + box[3]) / 2,
										(box[1] + box[4]) / 2,
										(box[2] + box[5]) / 2,
									),
								),
							),
						};
						/*
							a picture goes twice, as the engine's z-buffer takes it: its fully
							opaque pixels with the opaque faces, hiding what lies behind them,
							the others laid over with the faces one sees through
						*/
						if (!drawn.seeThrough && primitive.fill?.fillGraphic) {
							faces.push({ ...drawn, pictureCut: 1 });
							faces.push({ ...drawn, seeThrough: true, pictureCut: 2 });
						} else faces.push(drawn);
					}
				}
				if (primitive.line) {
					const kept = Scene3DPainter.keptUnder(
						gl,
						'lines ' + keys.lines,
						now,
						() => Scene3DPainter.linesOf(primitive),
					);
					if (kept.buffer) {
						const drawn: Scene3DDrawn = {
							object: object,
							kept: kept,
							lines: true,
							seeThrough: false,
							pictureCut: 0,
							depth: 0,
						};
						if (kept.tubes) {
							span(kept, object.toTheEye, Scene3DPainter.reachOf(drawn));
							tubes.push(drawn);
						} else {
							span(kept, object.toTheEye, 0);
							hairlines.push(drawn);
						}
					}
				}
			}
			Scene3DPainter.keepWithinLimit(now);

			/*
				The opaque faces and the lines first, then the faces one sees through, from the
				farthest object to the nearest, laid over what is there without hiding what comes
				after them, as the engine draws the transparent ones after the others.
			*/
			const seeThrough = faces
				.filter((drawn: Scene3DDrawn) => drawn.seeThrough)
				.sort((a: Scene3DDrawn, b: Scene3DDrawn) => b.depth - a.depth);
			return {
				scene: scene,
				eyeToView: eyeToView,
				nearest: nearest,
				farthest: farthest,
				batches: faces
					.filter((drawn: Scene3DDrawn) => !drawn.seeThrough)
					.concat(hairlines)
					.concat(seeThrough),
				tubes: tubes,
			};
		}

		/*
			The keys the faces and the lines of a primitive are kept under: all that makes them,
			and nothing that only says how they look or where they lie. Faces leave out the
			primitive's own transform and the line, and of the fill only whether it lays a
			texture over them; lines leave out the fill and how the light falls.
		*/
		private static keysFor(primitive: Primitive3D): Scene3DKeys {
			const known = Scene3DPainter.keysOf.get(primitive);
			if (known) return known;
			const keys = {
				faces: JSON.stringify({
					...primitive,
					transform: undefined,
					line: undefined,
					fill: Scene3D.hasTexture(primitive) ? 'texture' : 'colour',
				}),
				lines: JSON.stringify({
					...primitive,
					fill: undefined,
					surface: undefined,
					textureSize: undefined,
				}),
			};
			Scene3DPainter.keysOf.set(primitive, keys);
			return keys;
		}

		/// The geometry kept under that key, made and handed to the GPU now where none is.
		private static keptUnder(
			gl: WebGL2RenderingContext,
			key: string,
			now: number,
			make: () => Scene3DMade,
		): Scene3DKept {
			let kept = Scene3DPainter.kept.get(key);
			if (!kept) {
				const made = make();
				let buffer: WebGLBuffer | null = null;
				if (made.values.length) {
					buffer = gl.createBuffer();
					if (buffer) {
						gl.bindBuffer(gl.ARRAY_BUFFER, buffer);
						gl.bufferData(gl.ARRAY_BUFFER, made.values, gl.STATIC_DRAW);
					}
				}
				kept = {
					buffer: buffer,
					count: made.values.length / made.size,
					size: made.size,
					tubes: made.tubes,
					radius: made.radius,
					box: made.box,
					usedAt: now,
					bytes: buffer ? made.values.byteLength : 0,
				};
				Scene3DPainter.kept.set(key, kept);
			}
			kept.usedAt = now;
			return kept;
		}

		/// How far a tube reaches beyond its pieces in the space of the eye: its radius, grown as
		/// the way into the eye grows lengths.
		private static reachOf(drawn: Scene3DDrawn): number {
			return drawn.kept.radius * Scene3D.scaleOf(drawn.object.toTheEye);
		}

		/// Lets go of the geometry drawn least recently until all of it fits the limit, what the
		/// drawing of now uses staying.
		private static keepWithinLimit(now: number): void {
			let bytes = 0;
			for (const one of Scene3DPainter.kept.values()) bytes += one.bytes;
			if (bytes <= Scene3DPainter.keptBytes) return;
			const oldestFirst = [...Scene3DPainter.kept.values()]
				.filter((one: Scene3DKept) => one.usedAt !== now)
				.sort((a: Scene3DKept, b: Scene3DKept) => a.usedAt - b.usedAt);
			const going = new Set<Scene3DKept>();
			for (const one of oldestFirst) {
				if (bytes <= Scene3DPainter.keptBytes) break;
				going.add(one);
				bytes -= one.bytes;
			}
			Scene3DPainter.forget((one: Scene3DKept) => going.has(one));
		}

		/// The WebGL 2 context all scenes are drawn with, null where there is none or it is lost.
		private static context(): WebGL2RenderingContext | null {
			if (Scene3DPainter.gl !== undefined)
				return Scene3DPainter.gl?.isContextLost() ? null : Scene3DPainter.gl;
			Scene3DPainter.gl = null;
			if (typeof OffscreenCanvas === 'undefined') return null;
			const canvas = new OffscreenCanvas(1, 1);
			const gl = canvas.getContext('webgl2', {
				antialias: true,
				premultipliedAlpha: true,
			}) as WebGL2RenderingContext | null;
			if (!gl) return null;
			canvas.addEventListener('webglcontextlost', (event) => {
				if (Scene3DPainter.gl === gl) Scene3DPainter.lostContext(event);
			});
			canvas.addEventListener('webglcontextrestored', () => {
				if (Scene3DPainter.gl === gl) Scene3DPainter.restoredContext();
			});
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
// what lies over the faces: 0 nothing, 1 a gradient, 2 a hatch, 3 a picture
uniform int fillKind;
// whether the light falls on the colour of the texture, else the texture shows as it is
uniform bool modulate;
// whether a face seen from its back is lit on that side
uniform bool twoSidedLighting;

vec3 solveColorModel(vec3 normal, vec3 diffuse) {
	if (shadeMode == ${ShadeMode.Draft}) return diffuse;
	vec3 result = materialEmission + ambient * diffuse;
	if (length(normal) == 0.0) return clamp(result, 0.0, 1.0);
	vec3 eyeNormal = normalize(normal);
	for (int at = 0; at < ${Scene3DPainter.maximumLights}; ++at) {
		if (at >= lightCount) break;
		float facing = dot(lightDirection[at], eyeNormal);
		if (facing <= 0.0) continue;
		result += lightColor[at] * diffuse * facing;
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
uniform mat4 objectToEye;
uniform mat4 eyeToClip;
// how far the corners come towards the eye, in the depth WebGL keeps
uniform float towardsTheEye;
in vec3 position;
in vec3 normal;
in vec2 textureCoordinate;
// 4 where the corner carries the whole face it belongs to, its four corners and their normals
in float faceCorners;
in vec3 faceCorner0;
in vec3 faceNormal0;
in vec3 faceCorner1;
in vec3 faceNormal1;
in vec3 faceCorner2;
in vec3 faceNormal2;
in vec3 faceCorner3;
in vec3 faceNormal3;
out vec3 eyeNormal;
out vec3 lit;
// the light on the back of the face
out vec3 litBack;
out vec2 texturePoint;
// the same, taken inside the face on a pixel at its edge, so it stays on the texture there
centroid out vec2 texturePointInside;
// x, y and w of the place in the view, and 1 where the whole face comes with it
out vec4 viewPoint;
// x and y of the four corners of the whole face in the view, two in each
flat out vec4 wholeCorners[2];
// the light on the four corners, front and back, the red, green and blue of all four in turn
flat out vec4 wholeLit[3];
flat out vec4 wholeLitBack[3];

// the corner of the whole face in the view, and the light on it at front and back
vec2 wholeCorner(vec3 place, vec3 normal, vec3 diffuse, out vec3 front, out vec3 back) {
	vec3 seenNormal = mat3(objectToEye) * normal;
	front = solveColorModel(seenNormal, diffuse);
	back = twoSidedLighting ? solveColorModel(-seenNormal, diffuse) : front;
	vec4 clip = eyeToClip * objectToEye * vec4(place, 1.0);
	return clip.xy / clip.w;
}

void main() {
	// normals go into the eye as the engine takes them, by the mapping without its move
	eyeNormal = mat3(objectToEye) * normal;
	texturePoint = textureCoordinate;
	texturePointInside = textureCoordinate;
	// a texture the light falls on takes the light of white, which then tints it
	vec3 diffuse = fillKind != 0 && modulate && shadeMode != ${ShadeMode.Draft} ?
		vec3(1.0) : materialColor;
	bool perPixel = shadeMode == ${ShadeMode.Phong};
	lit = perPixel ? vec3(0.0) : solveColorModel(eyeNormal, diffuse);
	litBack = perPixel || !twoSidedLighting ? lit : solveColorModel(-eyeNormal, diffuse);
	gl_Position = eyeToClip * objectToEye * vec4(position, 1.0);
	bool whole = faceCorners > 3.5 && shadeMode == ${ShadeMode.Smooth};
	viewPoint = vec4(gl_Position.xyw, whole ? 1.0 : 0.0);
	if (whole) {
		vec3 front[4];
		vec3 back[4];
		vec2 c0 = wholeCorner(faceCorner0, faceNormal0, diffuse, front[0], back[0]);
		vec2 c1 = wholeCorner(faceCorner1, faceNormal1, diffuse, front[1], back[1]);
		vec2 c2 = wholeCorner(faceCorner2, faceNormal2, diffuse, front[2], back[2]);
		vec2 c3 = wholeCorner(faceCorner3, faceNormal3, diffuse, front[3], back[3]);
		wholeCorners[0] = vec4(c0, c1);
		wholeCorners[1] = vec4(c2, c3);
		for (int channel = 0; channel < 3; ++channel) {
			wholeLit[channel] = vec4(front[0][channel], front[1][channel], front[2][channel],
				front[3][channel]);
			wholeLitBack[channel] = vec4(back[0][channel], back[1][channel], back[2][channel],
				back[3][channel]);
		}
	} else {
		wholeCorners[0] = vec4(0.0);
		wholeCorners[1] = vec4(0.0);
		for (int channel = 0; channel < 3; ++channel) {
			wholeLit[channel] = vec4(0.0);
			wholeLitBack[channel] = vec4(0.0);
		}
	}
	gl_Position.z -= towardsTheEye * gl_Position.w;
}`;

		/// The uniforms of one gradient and the colour it gives a point of the texture.
		private static ramp(name: string): string {
			return `
uniform int ${name}Style;
uniform mat3 ${name}Back;
uniform float ${name}Aspect;
uniform int ${name}Steps;
uniform int ${name}StopCount;
uniform float ${name}Offsets[${Scene3DPainter.maximumStops}];
uniform vec3 ${name}Colors[${Scene3DPainter.maximumStops}];
vec3 ${name}ColorAt(vec2 point) {
	return rampColor(
		gradientPlace(${name}Style, ${name}Back, ${name}Aspect, point),
		${name}Steps, ${name}StopCount, ${name}Offsets, ${name}Colors);
}`;
		}

		/*
			The faces with what lies over them, as the engine's textures and its raster converter
			work it out (GeoTexSvxGradient*, GeoTexSvxMultiHatch, GeoTexSvxBitmapEx and
			ZBufferRasterConverter3D::decideColorAndOpacity): the texture gives the colour and
			how opaque it is, a transparence gradient or the fill's transparence then how
			opaque, and the light falls on the texture's colour where the texture modulates.
			Better than the engine where the GPU allows: a gradient without steps runs smooth,
			the lines of a hatch have smooth edges and go over into their mean tone where they
			lie closer than two pixels, and a picture is filtered as it gets smaller.
		*/
		private static readonly fragmentShader = `#version 300 es
precision highp float;
precision highp int;
${Scene3DPainter.lightModel}
in vec3 eyeNormal;
in vec3 lit;
in vec3 litBack;
in vec2 texturePoint;
centroid in vec2 texturePointInside;
in vec4 viewPoint;
flat in vec4 wholeCorners[2];
flat in vec4 wholeLit[3];
flat in vec4 wholeLitBack[3];
out vec4 result;

vec2 wholeCornerAt(int index) {
	vec4 two = wholeCorners[index / 2];
	return index % 2 == 0 ? two.xy : two.zw;
}

vec3 wholeLitAt(int index, bool fromTheBack) {
	return fromTheBack ?
		vec3(wholeLitBack[0][index], wholeLitBack[1][index], wholeLitBack[2][index])
		: vec3(wholeLit[0][index], wholeLit[1][index], wholeLit[2][index]);
}

/*
	The light at the pixel over the whole face of four corners, as the engine's raster converter
	(RasterConverter3D) fills it: along each edge the pixel's row crosses from the light of one
	corner to the next, and along the row from the edge on the left to the one on the right.
	Where the row meets no edge the light of the triangle stays.
*/
vec3 litOverTheWholeFace(vec3 litOfTheTriangle, bool fromTheBack) {
	vec2 here = viewPoint.xy / viewPoint.z;
	float left = 1e30;
	float right = -1e30;
	vec3 litLeft = litOfTheTriangle;
	vec3 litRight = litOfTheTriangle;
	for (int index = 0; index < 4; ++index) {
		vec2 from = wholeCornerAt(index);
		vec2 to = wholeCornerAt((index + 1) % 4);
		if (from.y == to.y || here.y < min(from.y, to.y) || here.y > max(from.y, to.y))
			continue;
		float share = (here.y - from.y) / (to.y - from.y);
		float x = mix(from.x, to.x, share);
		vec3 litThere = mix(wholeLitAt(index, fromTheBack),
			wholeLitAt((index + 1) % 4, fromTheBack), share);
		if (x < left) {
			left = x;
			litLeft = litThere;
		}
		if (x > right) {
			right = x;
			litRight = litThere;
		}
	}
	if (right < left) return litOfTheTriangle;
	if (right == left) return litLeft;
	return mix(litLeft, litRight, clamp((here.x - left) / (right - left), 0.0, 1.0));
}

// the place of the elliptical steps as VCL painted them: the ellipse round the area, then its
// sides moved in by the same amount each step, until the shorter side meets in the middle; the
// step t has the half axes 1 - t across and 1 - t / ratio along, and we look for the t of the
// step whose ellipse runs through the point, as getEllipticalGradientAlpha does
float ellipticalPlace(vec2 unit, float aspect) {
	if (aspect <= 0.0) return 1.0;
	bool wide = aspect > 1.0;
	float ratio = wide ? aspect : 1.0 / aspect;
	float along = abs(wide ? unit.x : unit.y);
	float across = abs(wide ? unit.y : unit.x);
	if (along * along + across * across >= 1.0) return 0.0;
	float rest = 1.0 - 1.0 / ratio;
	// u is the half axis across, 1 - t
	float u = max(across, ratio * (along - rest));
	// on the line the last step shrinks to
	if (u <= 0.0) return 1.0;
	if (across == 0.0) return 1.0 - u;
	// the sum only falls as u grows and bends upwards, so the steps climb to it from below
	for (int step = 0; step < 16; ++step) {
		float axis = rest + u / ratio;
		float alongPart = along * along / (axis * axis);
		float acrossPart = across * across / (u * u);
		float slope = -2.0 * alongPart / (axis * ratio) - 2.0 * acrossPart / u;
		float next = u - (alongPart + acrossPart - 1.0) / slope;
		if (next - u < 1e-6) {
			u = next;
			break;
		}
		u = next;
	}
	return 1.0 - min(u, 1.0);
}

// the place t along the colours of a gradient at that point, as basegfx's
// get*GradientAlpha give it
float gradientPlace(int style, mat3 back, float aspect, vec2 point) {
	vec2 unit = (back * vec3(point, 1.0)).xy;
	if (style == 0) return clamp(unit.y, 0.0, 1.0);
	if (style == 1) return min(abs(unit.y), 1.0);
	vec2 away = abs(unit);
	if (style <= 3) {
		if (away.x > 1.0 || away.y > 1.0) return 0.0;
		if (style == 2) return 1.0 - length(unit);
		return ellipticalPlace(unit, aspect);
	}
	if (away.x >= 1.0 || away.y >= 1.0) return 0.0;
	if (style == 5) {
		if (aspect > 1.0) away.x = (away.x - 1.0) * aspect + 1.0;
		else if (aspect > 0.0) away.y = (away.y - 1.0) / aspect + 1.0;
	}
	return 1.0 - max(away.x, away.y);
}

// the colour at t between the stops, in bands where steps are asked for, as
// BColorStops::getInterpolatedBColor gives it
vec3 rampColor(float t, int steps, int count,
		float offsets[${Scene3DPainter.maximumStops}],
		vec3 colors[${Scene3DPainter.maximumStops}]) {
	// how far t goes over one pixel, taken before any branch so it is known for all pixels
	float tPerPixel = fwidth(t);
	if (count <= 1 || t < offsets[0]) return colors[0];
	if (t > offsets[count - 1]) return colors[count - 1];
	for (int at = 0; at + 1 < ${Scene3DPainter.maximumStops}; ++at) {
		if (at + 1 >= count) break;
		if (t > offsets[at + 1]) continue;
		vec3 from = colors[at];
		vec3 to = colors[at + 1];
		float span = offsets[at + 1] - offsets[at];
		if (span <= 0.0) return to;
		float local = (t - offsets[at]) / span;
		if (steps > 0) {
			vec3 apart = abs(to - from);
			float most = floor(max(apart.r, max(apart.g, apart.b)) * 127.5 + 0.5);
			float bands = max(1.0, min(float(steps), most));
			if (bands > 1.0) {
				// the band each pixel shows, with the share of the next band where an edge
				// runs through the pixel, so the edges are smooth as the 2D bands
				float value = local * bands;
				float width = max(tPerPixel / span * bands, 1e-6);
				float band = floor(value + width * 0.5);
				band = max(0.0, band - 1.0 + clamp((value + width * 0.5 - band) / width, 0.0, 1.0));
				local = min(1.0, band / (bands - 1.0));
			}
		}
		return mix(from, to, local);
	}
	return colors[count - 1];
}
${Scene3DPainter.ramp('gradient')}
${Scene3DPainter.ramp('alpha')}
uniform bool hasAlphaGradient;
// one minus the transparence of the fill
uniform float fillOpacity;
// the pixels of a picture kept: 0 all, 1 the fully opaque ones, 2 the others
uniform int pictureCut;
// whether the colour goes grey, for a texture of the luminance kind
uniform bool luminance;

uniform int hatchSets;
uniform vec3 hatchRows[3];
uniform vec3 hatchColor;
uniform bool hatchBackground;

// how much of the pixel the lines of the hatch cover
float hatchCovered(vec2 point) {
	float uncovered = 1.0;
	for (int at = 0; at < 3; ++at) {
		if (at >= hatchSets) break;
		float value = dot(hatchRows[at], vec3(point, 1.0));
		float perPixel = max(fwidth(value), 1e-6);
		float line = clamp(1.0 - abs(value - round(value)) / perPixel, 0.0, 1.0);
		// lines closer than two pixels go over into the share of the pixels they cover, the lines
		// at least 3 pixels apart, as a 2D hatch keeps them (getMinimalDiscreteDistance)
		line = mix(line, min(perPixel, 1.0 / 3.0), smoothstep(0.25, 0.5, perPixel));
		uncovered *= 1.0 - line;
	}
	return 1.0 - uncovered;
}

uniform sampler2D picture;
// left, top, width and height of one image in the space of the texture
uniform vec4 pictureRange;
uniform bool pictureTiled;
uniform vec2 pictureOffset;

vec4 pictureAt(vec2 point, vec2 pointInside) {
	vec2 size = pictureRange.zw;
	vec2 inside = pointInside - pictureRange.xy;
	// the steps from pixel to pixel choose how fine to look: taken before the tiles wrap, and
	// from the point at the middle of the pixel, which runs even over the edges of the faces
	vec2 unwrapped = (point - pictureRange.xy) / size;
	// taken before any branch, as all four pixels of a quad must reach them for good values; a
	// pixel by the edge of a face leaves early further down
	vec2 stepX = dFdx(unwrapped);
	vec2 stepY = dFdy(unwrapped);
	if (pictureTiled) {
		if (pictureOffset.x != 0.0) {
			float row = floor((inside.y < 0.0 ? size.y - inside.y : inside.y) / size.y);
			if (mod(row, 2.0) == 1.0) inside.x += pictureOffset.x * size.x;
		} else if (pictureOffset.y != 0.0) {
			float column = floor((inside.x < 0.0 ? size.x - inside.x : inside.x) / size.x);
			if (mod(column, 2.0) == 1.0) inside.y += pictureOffset.y * size.y;
		}
		inside = mod(inside, size);
	} else {
		// a point on the border of the picture, a little outside by rounding, takes its edge
		vec2 slack = size * 1e-3;
		if (any(lessThan(inside, -slack)) || any(greaterThan(inside, size + slack)))
			return vec4(0.0);
		inside = clamp(inside, vec2(0.0), size);
	}
	return textureGrad(picture, inside / size, stepX, stepY);
}

void main() {
	vec3 color = materialColor;
	float opacity = 1.0;
	if (fillKind == 1) color = gradientColorAt(texturePoint);
	else if (fillKind == 2) {
		float covered = hatchCovered(texturePoint);
		if (hatchBackground) color = mix(materialColor, hatchColor, covered);
		else {
			color = hatchColor;
			opacity = covered;
		}
	} else if (fillKind == 3) {
		vec4 seen = pictureAt(texturePoint, texturePointInside);
		color = seen.rgb;
		opacity = seen.a;
	}
	if (hasAlphaGradient)
		opacity *= 1.0 - dot(alphaColorAt(texturePoint), vec3(77.0, 151.0, 28.0) / 256.0);
	opacity *= fillOpacity;
	if (opacity <= 0.0) discard;
	bool opaque = opacity >= 254.5 / 255.0;
	if ((pictureCut == 1 && !opaque) || (pictureCut == 2 && opaque)) discard;

	// a face seen from its back is lit from there where the scene lights both sides
	bool fromTheBack = twoSidedLighting && !gl_FrontFacing;
	vec3 normalSeen = fromTheBack ? -eyeNormal : eyeNormal;
	vec3 litSeen = fromTheBack ? litBack : lit;
	if (viewPoint.w > 0.5) litSeen = litOverTheWholeFace(litSeen, fromTheBack);
	vec3 shown;
	if (fillKind == 0)
		shown = shadeMode == ${ShadeMode.Phong} ? solveColorModel(normalSeen, materialColor) : litSeen;
	else if (!modulate) shown = color;
	else if (shadeMode == ${ShadeMode.Phong}) shown = solveColorModel(normalSeen, color);
	else shown = color * litSeen;
	if (luminance) shown = vec3(dot(shown, vec3(77.0, 151.0, 28.0) / 256.0));
	result = vec4(shown * opacity, opacity);
}`;

		/*
			A fat line, as a tube round each of its pieces: the box round the piece is drawn, and
			each pixel of it casts the ray of the camera against the capsule of the piece - a
			cylinder of the line's width ending in half spheres - to find where it meets it, at
			which depth and with which normal; the half spheres of two pieces meeting round off
			their join. It is round at any size, where the engine builds the tube of eight sides
			and its joins from polygons (PolygonTubePrimitive3D).
		*/
		private static readonly tubeVertexShader = `#version 300 es
precision highp float;
precision highp int;
uniform mat4 objectToEye;
uniform mat4 eyeToClip;
// how the way into the eye makes a length grow
uniform float radiusScale;
// a corner of the box round the piece: -1 or 1 along the piece, across it and up from it
in vec3 corner;
// the piece in the space of the primitive
in vec3 ownStart;
in vec3 ownEnd;
in float ownRadius;
// 1 where the end at the start or at the end is cut flat, 0 where it is round
in vec2 ends;
out vec3 eyePosition;
flat out vec3 pieceStart;
flat out vec3 pieceEnd;
flat out float pieceRadius;
flat out vec2 pieceEnds;
void main() {
	vec3 start = (objectToEye * vec4(ownStart, 1.0)).xyz;
	vec3 end = (objectToEye * vec4(ownEnd, 1.0)).xyz;
	float radius = ownRadius * radiusScale;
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
	pieceEnds = ends;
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
flat in vec2 pieceEnds;
out vec4 result;

// where the ray from origin along direction first meets the sphere round centre, -1 where it misses
float meetSphere(vec3 origin, vec3 direction, vec3 centre) {
	vec3 fromCentre = origin - centre;
	float b = dot(direction, fromCentre);
	float h = b * b - dot(fromCentre, fromCentre) + pieceRadius * pieceRadius;
	return h >= 0.0 ? -b - sqrt(h) : -1.0;
}

// where the ray first meets the disc round centre that faces along facing, -1 where it misses
float meetDisc(vec3 origin, vec3 direction, vec3 centre, vec3 facing) {
	float towards = dot(direction, facing);
	if (abs(towards) < 1e-9) return -1.0;
	float t = dot(centre - origin, facing) / towards;
	vec3 away = origin + t * direction - centre;
	return t >= 0.0 && dot(away, away) <= pieceRadius * pieceRadius ? t : -1.0;
}

float nearer(float a, float b) {
	if (a < 0.0) return b;
	if (b < 0.0) return a;
	return min(a, b);
}

/*
	Where the ray first meets the tube of the piece, -1 where it misses: its side, and each end as
	half a sphere where it is round or as a disc where it is cut flat. onAnEnd tells -1 for the
	disc at the start, 1 for the one at the end and 0 for the side and the spheres.
*/
float meetTube(vec3 origin, vec3 direction, out float onAnEnd) {
	vec3 axis = pieceEnd - pieceStart;
	vec3 axisUnit = normalize(axis);
	vec3 fromStart = origin - pieceStart;
	float axisAxis = dot(axis, axis);
	float axisDirection = dot(axis, direction);
	float axisFrom = dot(axis, fromStart);
	float a = axisAxis - axisDirection * axisDirection;
	float side = -1.0;
	if (a > 1e-9 * axisAxis) {
		float b = axisAxis * dot(direction, fromStart) - axisFrom * axisDirection;
		float c = axisAxis * dot(fromStart, fromStart) - axisFrom * axisFrom
			- pieceRadius * pieceRadius * axisAxis;
		float h = b * b - a * c;
		if (h >= 0.0) {
			float t = (-b - sqrt(h)) / a;
			float along = axisFrom + t * axisDirection;
			if (along > 0.0 && along < axisAxis) side = t;
		}
	}
	float atStart = pieceEnds.x > 0.5 ?
		meetDisc(origin, direction, pieceStart, -axisUnit)
		: meetSphere(origin, direction, pieceStart);
	float atEnd = pieceEnds.y > 0.5 ?
		meetDisc(origin, direction, pieceEnd, axisUnit)
		: meetSphere(origin, direction, pieceEnd);
	float t = nearer(side, nearer(atStart, atEnd));
	onAnEnd = 0.0;
	if (t >= 0.0 && t == atStart && pieceEnds.x > 0.5) onAnEnd = -1.0;
	else if (t >= 0.0 && t == atEnd && pieceEnds.y > 0.5) onAnEnd = 1.0;
	return t;
}

/*
	The point of the piece nearest to the ray, and the point of the ray nearest to that. Past an
	end cut flat the point goes on along the line of the piece, so the distance there is the one
	from that line; beyond says how far past such an end the point lies, negative inside.
*/
void nearest(vec3 origin, vec3 direction, out vec3 onThePiece, out vec3 onTheRay,
		out float beyond) {
	vec3 axis = pieceEnd - pieceStart;
	vec3 fromOrigin = pieceStart - origin;
	float axisAxis = dot(axis, axis);
	float axisDirection = dot(axis, direction);
	float axisFrom = dot(axis, fromOrigin);
	float directionFrom = dot(direction, fromOrigin);
	float below = axisAxis - axisDirection * axisDirection;
	float share = below > 1e-9 * axisAxis ?
		(axisDirection * directionFrom - axisFrom) / below : 0.0;
	float pieceLength = sqrt(axisAxis);
	beyond = -1e9;
	if (pieceEnds.x > 0.5) beyond = max(beyond, -share * pieceLength);
	if (pieceEnds.y > 0.5) beyond = max(beyond, (share - 1.0) * pieceLength);
	bool pastAFlatEnd = (share < 0.0 && pieceEnds.x > 0.5) || (share > 1.0 && pieceEnds.y > 0.5);
	if (!pastAFlatEnd) share = clamp(share, 0.0, 1.0);
	onThePiece = pieceStart + share * axis;
	onTheRay = origin + dot(onThePiece - origin, direction) * direction;
}

// where the ray meets the plane of the disc round centre facing along facing, and how far from
// centre that is; far where the ray runs along the plane or meets it behind the eye
float acrossDisc(vec3 origin, vec3 direction, vec3 centre, vec3 facing, out float t) {
	float towards = dot(direction, facing);
	t = abs(towards) < 1e-9 ? -1.0 : dot(centre - origin, facing) / towards;
	return t < 0.0 ? 1e9 : length(origin + t * direction - centre);
}

// how much of the pixel a disc of the piece's radius covers, from how far from its centre the
// ray meets its plane
float discCovered(float fromCentre) {
	return clamp((pieceRadius - fromCentre) / max(fwidth(fromCentre), 1e-6) + 0.5, 0.0, 1.0);
}

void main() {
	vec3 origin = perspective ? vec3(0.0) : vec3(eyePosition.xy, 0.0);
	vec3 direction = perspective ? normalize(eyePosition) : vec3(0.0, 0.0, -1.0);

	// how much of the pixel the tube covers, from how far the ray passes the piece measured
	// against how much that distance changes from one pixel to the next, and as much from how
	// far it passes beyond an end cut flat
	vec3 onThePiece;
	vec3 onTheRay;
	float beyond;
	nearest(origin, direction, onThePiece, onTheRay, beyond);
	float distance = length(onTheRay - onThePiece);
	float perPixel = max(fwidth(distance), 1e-6);
	float covered = clamp((pieceRadius - distance) / perPixel + 0.5, 0.0, 1.0);
	if (pieceEnds.x > 0.5 || pieceEnds.y > 0.5)
		covered *= clamp(-beyond / max(fwidth(beyond), 1e-6) + 0.5, 0.0, 1.0);

	// a ray meeting an end cut flat from aside passes the line of the piece nearest beyond
	// that end, so the discs of such ends add what they cover themselves
	vec3 axis = pieceEnd - pieceStart;
	vec3 axisUnit = normalize(axis);
	float tAtStart;
	float tAtEnd;
	float startCovered = pieceEnds.x > 0.5 ?
		discCovered(acrossDisc(origin, direction, pieceStart, -axisUnit, tAtStart)) : 0.0;
	float endCovered = pieceEnds.y > 0.5 ?
		discCovered(acrossDisc(origin, direction, pieceEnd, axisUnit, tAtEnd)) : 0.0;
	covered = max(covered, max(startCovered, endCovered));
	if (fringe ? covered <= 0.0 || covered >= 1.0 : covered < 1.0) discard;

	// a pixel on the border is shaded as the tube looks just inside it: its ray moves towards
	// the piece until it passes at most nine tenths of the radius from it; one on the border of
	// a disc only is shaded as the disc
	vec3 inwards = onThePiece - onTheRay;
	float move = max(distance - 0.9 * pieceRadius, 0.0);
	vec3 from = distance > 0.0 ? origin + inwards * (move / distance) : origin;
	float onAnEnd;
	float t = meetTube(from, direction, onAnEnd);
	if (t < 0.0) {
		from = origin;
		t = meetTube(from, direction, onAnEnd);
	}
	if (t < 0.0 && max(startCovered, endCovered) > 0.0) {
		from = origin;
		onAnEnd = startCovered >= endCovered ? -1.0 : 1.0;
		t = onAnEnd < 0.0 ? tAtStart : tAtEnd;
	}
	if (t < 0.0) discard;
	vec3 hit = from + t * direction;
	float share = clamp(dot(hit - pieceStart, axis) / dot(axis, axis), 0.0, 1.0);
	vec3 normal = onAnEnd != 0.0 ? onAnEnd * axis : hit - (pieceStart + share * axis);
	vec4 clip = eyeToClip * vec4(hit, 1.0);
	gl_FragDepth = clip.z / clip.w * 0.5 + 0.5;
	vec3 color = solveColorModel(normal, materialColor);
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

		/// The box of the points, as smallest x, y and z, then the largest.
		private static boxOf(points: Iterable<Point3D>): number[] {
			const box = [
				Infinity,
				Infinity,
				Infinity,
				-Infinity,
				-Infinity,
				-Infinity,
			];
			for (const point of points) {
				box[0] = Math.min(box[0], point.x);
				box[1] = Math.min(box[1], point.y);
				box[2] = Math.min(box[2], point.z);
				box[3] = Math.max(box[3], point.x);
				box[4] = Math.max(box[4], point.y);
				box[5] = Math.max(box[5], point.z);
			}
			return box;
		}

		/*
			The corners of the faces of a primitive as WebGL draws them, in the space of the
			primitive, with the normals the engine's decomposition gives them, or the normal of the
			face's plane with flat shading and for an object without normals. Each face is cut
			into triangles in its own plane, and each triangle runs round as the face does, so the
			GPU sees which side of it faces the eye, as the engine does by the plane of the face.
			With smooth shading each corner also carries the face it belongs to where that has
			four corners, so the colours run over the whole face as the engine's raster converter
			runs them, and not over each triangle on its own.
		*/
		private static facesOf(
			primitive: Primitive3D,
			flat: boolean,
			wholeFaces: boolean,
		): Scene3DMade {
			const vertices: number[] = [];
			const points: Point3D[] = [];
			for (const lit of Scene3D.litFacesOf(primitive)) {
				const plane = Scene3D.planeNormal(lit.face.polygons[0]?.points ?? []);
				if (!plane.length()) continue;
				const perPoint = flat ? null : lit.normals;
				const normals = (perPoint ?? []).flat();
				const textures = (lit.textures ?? []).flat();
				const facePoints = lit.face.polygons.flatMap(
					(polygon: Polygon3D) => polygon.points,
				);
				points.push(...facePoints);
				const whole: number[] = [];
				if (wholeFaces) {
					const four =
						lit.face.polygons.length === 1 && facePoints.length === 4;
					whole.push(four ? 4 : 0);
					for (let index = 0; index < 4; ++index) {
						const point = four ? facePoints[index] : plane;
						const normal = (four && perPoint && normals[index]) || plane;
						whole.push(point.x, point.y, point.z, normal.x, normal.y, normal.z);
					}
				}

				// the face laid flat by leaving out the axis its plane faces most
				const across = Math.abs(plane.x);
				const down = Math.abs(plane.y);
				const deep = Math.abs(plane.z);
				const laidFlat = (point: Point3D): { x: number; y: number } =>
					deep >= across && deep >= down ? { x: point.x, y: point.y }
					: down >= across ? { x: point.z, y: point.x }
					: { x: point.y, y: point.z };
				const crossings: TriangulatorCrossing[] = [];
				const triangles = Triangulator.triangulate(
					lit.face.polygons.map((polygon: Polygon3D) =>
						polygon.points.map(laidFlat),
					),
					crossings,
				);
				// a point where two edges of the face cross lies on the first of them, its
				// normal and its texture point taken along that edge too
				const facePlaces = facePoints.slice();
				for (const crossing of crossings) {
					const along = crossing.along;
					const from = crossing.first;
					const to = crossing.second;
					const index = facePlaces.length;
					facePlaces.push(facePoints[from].towards(facePoints[to], along));
					if (normals[from] && normals[to])
						normals[index] = normals[from]
							.towards(normals[to], along)
							.normalized();
					if (textures[from] && textures[to])
						textures[index] = {
							x: textures[from].x + (textures[to].x - textures[from].x) * along,
							y: textures[from].y + (textures[to].y - textures[from].y) * along,
						};
				}
				for (let at = 0; at + 2 < triangles.length; at += 3) {
					const first = triangles[at];
					let second = triangles[at + 1];
					let third = triangles[at + 2];
					// the normal of the plane turns from the corner before to the one after,
					// so a triangle running as the face does turns against it
					const a = facePlaces[first];
					const turn = facePlaces[second]
						.minus(a)
						.cross(facePlaces[third].minus(a));
					if (turn.x * plane.x + turn.y * plane.y + turn.z * plane.z > 0)
						[second, third] = [third, second];
					for (const index of [first, second, third]) {
						const point = facePlaces[index];
						const normal = (perPoint && normals[index]) || plane;
						const texture = textures[index] ?? { x: 0, y: 0 };
						vertices.push(
							point.x,
							point.y,
							point.z,
							normal.x,
							normal.y,
							normal.z,
							texture.x,
							texture.y,
							...whole,
						);
					}
				}
			}
			return {
				values: new Float32Array(vertices),
				size:
					wholeFaces ?
						Scene3DPainter.wholeFaceCornerSize
					:	Scene3DPainter.cornerSize,
				tubes: false,
				radius: 0,
				box: Scene3DPainter.boxOf(points),
			};
		}

		/*
			The lines of a primitive in the space of the primitive: a hairline as two corners per
			piece, drawn thin in its colour and unlit, as the engine draws one; a fat line as the
			pieces of its tubes, each drawn as a box round its capsule, the piece and its radius
			beyond it at both ends.
		*/
		private static linesOf(primitive: Primitive3D): Scene3DMade {
			const own = Scene3D.ownLines(primitive);
			const points: Point3D[] = [];
			if (!own)
				return {
					values: new Float32Array(0),
					size: Scene3DPainter.cornerSize,
					tubes: false,
					radius: 0,
					box: [],
				};
			if (own.radius <= 0) {
				const vertices: number[] = [];
				for (const line of own.lines) {
					const linePoints = line.points;
					const pieces =
						line.closed ? linePoints.length : linePoints.length - 1;
					if (linePoints.length < 2) continue;
					points.push(...linePoints);
					for (let at = 0; at < pieces; ++at)
						for (const point of [
							linePoints[at],
							linePoints[(at + 1) % linePoints.length],
						])
							vertices.push(point.x, point.y, point.z, 0, 0, 0, 0, 0);
				}
				return {
					values: new Float32Array(vertices),
					size: Scene3DPainter.cornerSize,
					tubes: false,
					radius: 0,
					box: Scene3DPainter.boxOf(points),
				};
			}

			const count = own.lines.reduce(
				(sum: number, line: Polygon3D) => sum + line.points.length,
				0,
			);
			const pieces = new Float32Array(count * Scene3DPainter.pieceSize);
			const radius = own.radius;
			// as PolygonTubePrimitive3D closes a tube: the open ends of a line by its cap, a
			// square one reaching the radius further, the ends where two pieces meet flat
			// without a join and round with one (round also standing for miter and bevel)
			const look = own.look;
			const capFlat = look.cap === 'round' ? 0 : 1;
			const joinFlat = look.join === 'none' ? 1 : 0;
			const square = look.cap === 'square';
			let at = 0;
			for (const line of own.lines) {
				const linePoints = line.points;
				const last = line.closed ? linePoints.length : linePoints.length - 1;
				for (let index = 0; index < last; ++index) {
					let start = linePoints[index];
					let end = linePoints[(index + 1) % linePoints.length];
					const axis = end.minus(start);
					const length = axis.length();
					if (!length) continue;
					const first = !line.closed && index === 0;
					const final = !line.closed && index + 1 === last;
					const along = axis.times(radius / length);
					if (first && square) start = start.minus(along);
					if (final && square) end = end.plus(along);
					points.push(start, end);
					pieces.set(
						[
							start.x,
							start.y,
							start.z,
							end.x,
							end.y,
							end.z,
							radius,
							first ? capFlat : joinFlat,
							final ? capFlat : joinFlat,
						],
						at,
					);
					at += Scene3DPainter.pieceSize;
				}
			}
			return {
				values: pieces.subarray(0, at),
				size: Scene3DPainter.pieceSize,
				tubes: true,
				radius: radius,
				box: Scene3DPainter.boxOf(points),
			};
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

		/// Whether one sees through the faces of the object: a transparent fill, a
		/// transparence gradient or a hatch without its background.
		private static isSeeThrough(primitive: Primitive3D): boolean {
			const fill = primitive.fill;
			return !!(
				(fill?.transparence ?? 0) > 0 ||
				fill?.alphaGradient ||
				(fill?.hatch && !fill.hatch.fillBackground)
			);
		}

		/// Sets what lies over the faces of the object for the shader: its gradient, hatch or
		/// picture, its transparence gradient or transparence and how the texture takes the
		/// light. Nothing for null, a line.
		private static useFill(
			gl: WebGL2RenderingContext,
			uniform: (name: string) => WebGLUniformLocation | null,
			primitive: Primitive3D | null,
		): void {
			const fill = primitive?.fill;
			const size = primitive?.textureSize ?? [1, 1];
			const surface = primitive?.surface;
			let kind = 0;
			const gradient =
				fill?.gradient ? Scene3DTexture.gradientOf(fill.gradient, size) : null;
			const putGradient = (name: string, look: Scene3DGradientLook): void => {
				const back = look.back;
				gl.uniform1i(uniform(name + 'Style'), look.style);
				gl.uniformMatrix3fv(uniform(name + 'Back'), false, [
					back.a,
					back.b,
					0,
					back.c,
					back.d,
					0,
					back.e,
					back.f,
					1,
				]);
				gl.uniform1f(uniform(name + 'Aspect'), look.aspect);
				gl.uniform1i(uniform(name + 'Steps'), look.steps);
				const count = Math.min(
					look.offsets.length,
					Scene3DPainter.maximumStops,
				);
				gl.uniform1i(uniform(name + 'StopCount'), count);
				gl.uniform1fv(uniform(name + 'Offsets'), look.offsets.slice(0, count));
				gl.uniform3fv(
					uniform(name + 'Colors'),
					look.colors.slice(0, count * 3),
				);
			};
			if (gradient) {
				kind = 1;
				putGradient('gradient', gradient);
			} else if (fill?.hatch) {
				kind = 2;
				const hatch = Scene3DTexture.hatchOf(fill.hatch, size);
				gl.uniform1i(uniform('hatchSets'), hatch.rows.length / 3);
				gl.uniform3fv(
					uniform('hatchRows'),
					hatch.rows.concat(new Array(9 - hatch.rows.length).fill(0)),
				);
				gl.uniform3fv(uniform('hatchColor'), hatch.color);
				gl.uniform1i(uniform('hatchBackground'), hatch.fillBackground ? 1 : 0);
			} else if (fill?.fillGraphic) {
				const look = Scene3DTexture.pictureOf(fill.fillGraphic, size);
				const texture = Scene3DPainter.pictureTexture(gl, look.checksum);
				if (texture) {
					kind = 3;
					gl.activeTexture(gl.TEXTURE0);
					gl.bindTexture(gl.TEXTURE_2D, texture);
					// a picture shown larger than it is gets smooth only where the object asks
					gl.texParameteri(
						gl.TEXTURE_2D,
						gl.TEXTURE_MAG_FILTER,
						surface?.textureFilter ? gl.LINEAR : gl.NEAREST,
					);
					gl.uniform1i(uniform('picture'), 0);
					gl.uniform4fv(uniform('pictureRange'), look.range);
					gl.uniform1i(uniform('pictureTiled'), look.tiled ? 1 : 0);
					gl.uniform2f(uniform('pictureOffset'), look.offsetX, look.offsetY);
				}
			}
			gl.uniform1i(uniform('fillKind'), kind);
			// TextureMode MODULATE is 1, TextureKind2 LUMINANCE is 0
			gl.uniform1i(uniform('modulate'), surface?.textureMode === 1 ? 1 : 0);
			gl.uniform1i(
				uniform('luminance'),
				kind !== 0 && surface?.textureKind === 0 ? 1 : 0,
			);

			const alpha =
				fill?.alphaGradient ?
					Scene3DTexture.gradientOf(fill.alphaGradient, size)
				:	null;
			gl.uniform1i(uniform('hasAlphaGradient'), alpha ? 1 : 0);
			if (alpha) putGradient('alpha', alpha);
			gl.uniform1f(uniform('fillOpacity'), 1 - (fill?.transparence ?? 0));
		}

		/*
			The WebGL texture of the picture with that checksum, made the first time from the
			image the client holds of it, with smaller copies of itself so a far face does not
			flicker. Null while the image has not come; the object shows its colour until then.
		*/
		private static pictureTexture(
			gl: WebGL2RenderingContext,
			checksum: number,
		): WebGLTexture | null {
			const made = Scene3DPainter.textures.get(checksum);
			if (made) return made;
			const image = Scene3DPainter.imageFor?.(checksum);
			if (!image || !image.complete || !image.naturalWidth) {
				return null;
			}
			const texture = gl.createTexture();
			if (!texture) return null;
			gl.bindTexture(gl.TEXTURE_2D, texture);
			gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, false);
			gl.texImage2D(
				gl.TEXTURE_2D,
				0,
				gl.RGBA,
				gl.RGBA,
				gl.UNSIGNED_BYTE,
				image,
			);
			gl.generateMipmap(gl.TEXTURE_2D);
			// a picture seen at a slant, as round a sphere, stays sharp along it
			const anisotropic = gl.getExtension('EXT_texture_filter_anisotropic');
			if (anisotropic)
				gl.texParameterf(
					gl.TEXTURE_2D,
					anisotropic.TEXTURE_MAX_ANISOTROPY_EXT,
					Math.min(
						8,
						gl.getParameter(anisotropic.MAX_TEXTURE_MAX_ANISOTROPY_EXT),
					),
				);
			gl.texParameteri(
				gl.TEXTURE_2D,
				gl.TEXTURE_MIN_FILTER,
				gl.LINEAR_MIPMAP_LINEAR,
			);
			gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
			gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
			Scene3DPainter.textures.set(checksum, texture);
			return texture;
		}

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
			return Scene3DPainter.columnsOf(eyeToView.then(ontoThePicture));
		}

		/// The matrix as WebGL takes it, column by column.
		private static columnsOf(matrix: Matrix3D): Float32Array {
			const rows = matrix.toArray();
			const columns = new Float32Array(16);
			for (let row = 0; row < 4; ++row)
				for (let column = 0; column < 4; ++column)
					columns[column * 4 + row] = rows[row * 4 + column];
			return columns;
		}

		/*
			Draws that part of the scene at that size into the top left corner of the
			canvas WebGL draws into, and hands that canvas back, null where WebGL fails. The canvas
			only grows, so a scene drawn at another size needs no new one.
		*/
		private static paint(
			drawing: Scene3DDrawing,
			part: Scene3DPart,
			width: number,
			height: number,
		): OffscreenCanvas | null {
			const gl = Scene3DPainter.context();
			const program = Scene3DPainter.program;
			if (!gl || !program) return null;
			const scene = drawing.scene;

			const canvas = gl.canvas as OffscreenCanvas;
			// a smooth copy of the corner onto the page takes in the pixels next to it, so a
			// border of them is cleared with it
			const border = 2;
			if (canvas.width < width + border) canvas.width = width + border;
			if (canvas.height < height + border) canvas.height = height + border;
			// WebGL counts from the bottom, the corner is the top left one of the canvas
			const bottom = canvas.height - height;
			gl.viewport(0, bottom, width, height);
			gl.enable(gl.SCISSOR_TEST);
			gl.scissor(0, bottom - border, width + border, height + border);
			gl.clearColor(0, 0, 0, 0);
			gl.clearDepth(1);
			gl.depthMask(true);
			gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
			gl.scissor(0, bottom, width, height);
			gl.enable(gl.DEPTH_TEST);
			gl.depthFunc(gl.LESS);
			const eyeToClip = Scene3DPainter.eyeToClip(
				drawing.eyeToView,
				part,
				drawing.nearest,
				drawing.farthest,
			);
			// a face runs round its corners the other way on the picture where it faces the eye
			gl.frontFace(gl.CW);
			gl.cullFace(gl.BACK);

			// the scene's light, the same for all its objects
			const lights = scene.lights.slice(0, Scene3DPainter.maximumLights);
			const useLit = (
				used: WebGLProgram,
			): ((name: string) => WebGLUniformLocation | null) => {
				gl.useProgram(used);
				const uniform = (name: string): WebGLUniformLocation | null =>
					gl.getUniformLocation(used, name);
				gl.uniformMatrix4fv(uniform('eyeToClip'), false, eyeToClip);
				gl.uniform1i(
					uniform('twoSidedLighting'),
					scene.twoSidedLighting ? 1 : 0,
				);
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
			// points the attributes at the buffer, per corner or per instance
			const point = (
				used: WebGLProgram,
				buffer: WebGLBuffer,
				attributes: [string, number][],
				perInstance: boolean,
			): void => {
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
			};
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
			for (const batch of drawing.batches) {
				const primitive = batch.object.primitive;
				const buffer = batch.kept.buffer;
				if (!buffer) continue;
				gl.uniformMatrix4fv(
					uniform('objectToEye'),
					false,
					Scene3DPainter.columnsOf(batch.object.toTheEye),
				);
				// a hairline takes its own colour unlit, as the draft shade mode gives a colour
				useMaterial(
					uniform,
					primitive,
					batch.lines ?
						new LineLook(primitive.line ?? {}).color
					:	(primitive.surface?.material?.color ?? primitive.fill?.color),
					batch.lines ? ShadeMode.Draft : scene.shadeMode,
				);
				Scene3DPainter.useFill(gl, uniform, batch.lines ? null : primitive);
				gl.uniform1i(uniform('pictureCut'), batch.pictureCut);
				// a face turned away from the eye is drawn where the object is seen from both
				// sides, as the engine leaves it out otherwise
				if (!batch.lines && !primitive.surface?.doubleSided)
					gl.enable(gl.CULL_FACE);
				else gl.disable(gl.CULL_FACE);
				if (batch.seeThrough) {
					gl.enable(gl.BLEND);
					gl.blendFunc(gl.ONE, gl.ONE_MINUS_SRC_ALPHA);
					gl.depthMask(false);
				}
				// a hairline lies on the edges of faces, it comes a little forward to be seen
				gl.uniform1f(
					uniform('towardsTheEye'),
					batch.lines ? Scene3DPainter.hairlineForward : 0,
				);
				const wholeFaces =
					batch.kept.size === Scene3DPainter.wholeFaceCornerSize;
				point(
					program,
					buffer,
					wholeFaces ?
						Scene3DPainter.cornerAttributes.concat(
							Scene3DPainter.wholeFaceAttributes,
						)
					:	Scene3DPainter.cornerAttributes,
					false,
				);
				if (!wholeFaces)
					for (const [name] of Scene3DPainter.wholeFaceAttributes) {
						const location = gl.getAttribLocation(program, name);
						if (location >= 0) gl.disableVertexAttribArray(location);
					}
				gl.drawArrays(
					batch.lines ? gl.LINES : gl.TRIANGLES,
					0,
					batch.kept.count,
				);
			}
			gl.disable(gl.CULL_FACE);
			gl.disable(gl.BLEND);
			gl.depthMask(true);
			disableAttributes(program);

			// a tube is lit with the line's colour as its material, as the engine lights it
			const tubeProgram = Scene3DPainter.tubeProgram;
			if (tubeProgram && drawing.tubes.length) {
				uniform = useLit(tubeProgram);
				gl.uniform1i(uniform('perspective'), scene.perspective ? 1 : 0);
				// one box of corners for all pieces, each piece an instance of it
				if (!Scene3DPainter.boxBuffer) {
					Scene3DPainter.boxBuffer = gl.createBuffer();
					gl.bindBuffer(gl.ARRAY_BUFFER, Scene3DPainter.boxBuffer);
					gl.bufferData(
						gl.ARRAY_BUFFER,
						Scene3DPainter.boxCorners,
						gl.STATIC_DRAW,
					);
				}
				const boxBuffer = Scene3DPainter.boxBuffer;
				const corners = Scene3DPainter.boxCorners.length / 3;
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
					for (const tube of drawing.tubes) {
						const primitive = tube.object.primitive;
						const buffer = tube.kept.buffer;
						if (!buffer) continue;
						gl.uniformMatrix4fv(
							uniform('objectToEye'),
							false,
							Scene3DPainter.columnsOf(tube.object.toTheEye),
						);
						gl.uniform1f(
							uniform('radiusScale'),
							Scene3D.scaleOf(tube.object.toTheEye),
						);
						useMaterial(
							uniform,
							primitive,
							new LineLook(primitive.line ?? {}).color,
							scene.shadeMode,
						);
						if (boxBuffer)
							point(tubeProgram, boxBuffer, [['corner', 3]], false);
						point(
							tubeProgram,
							buffer,
							[
								['ownStart', 3],
								['ownEnd', 3],
								['ownRadius', 1],
								['ends', 2],
							],
							true,
						);
						gl.drawArraysInstanced(gl.TRIANGLES, 0, corners, tube.kept.count);
					}
				}
				disableAttributes(tubeProgram);
				gl.disable(gl.BLEND);
				gl.depthMask(true);
			}
			gl.disable(gl.SCISSOR_TEST);
			return canvas;
		}
	}
}
