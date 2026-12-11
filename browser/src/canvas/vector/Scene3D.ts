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
	/// One planar face of a 3D primitive, in the space of the primitive: its polygons, the outer
	/// one first, then the holes. Answers whether the walk goes on.
	export type Face3DSink = (face: PolyPolygon3D) => boolean;

	/// A 3D object of a scene with the mapping of its primitive's space into the view, where x
	/// and y run over the unit square the scene is seen on and z is the depth.
	interface Scene3DMember {
		id: number;
		primitive: Primitive3D;
		toView: Matrix3D;
		toScene: Matrix3D;
		/// into the space of the scene seen, before that scene's own transformation
		toRoot: Matrix3D;
	}

	/// A 3D object of a scene that is seen, with the way from the space of its primitive into
	/// the space of the scene's camera, where the lights of the scene are given.
	export interface Scene3DObjectInTheEye {
		id: number;
		primitive: Primitive3D;
		toTheEye: Matrix3D;
	}

	/// The lines of a 3D object in the space of its primitive, dashed as the engine dashes them.
	export interface Scene3DOwnLines {
		lines: Polygon3D[];
		/// the radius of the tube of a fat line in the space of the primitive, 0 for a hairline
		radius: number;
		/// how the lines look: their join, their cap and the rest
		look: LineLook;
	}

	/// A face of a 3D object with the normal at each of its points, as the engine's decomposition
	/// makes them: per polygon of the face one per point, or null where the object has none, and
	/// then lit by the plane of the face.
	export interface LitFace3D {
		face: PolyPolygon3D;
		normals: Point3D[][] | null;
		/// where each point lies in the texture of the object, per polygon, in the space of the
		/// texture size; null or left out where the object has no texture
		textures?: TexturePoint[][] | null;
	}

	/// Where a point of a face lies in the texture of its object.
	export interface TexturePoint {
		x: number;
		y: number;
	}

	/// A polygon of a slice with a normal at each point, copied as the engine copies its
	/// polygons, by value.
	interface NormalPolygon {
		points: Point3D[];
		closed: boolean;
		normals: Point3D[];
		textures: TexturePoint[];
	}
	type NormalPolyPolygon = NormalPolygon[];

	/// The box a set of 3D points fills, along the axes.
	class Box3D {
		minX = Infinity;
		minY = Infinity;
		minZ = Infinity;
		maxX = -Infinity;
		maxY = -Infinity;
		maxZ = -Infinity;

		add(point: Point3D): void {
			this.minX = Math.min(this.minX, point.x);
			this.minY = Math.min(this.minY, point.y);
			this.minZ = Math.min(this.minZ, point.z);
			this.maxX = Math.max(this.maxX, point.x);
			this.maxY = Math.max(this.maxY, point.y);
			this.maxZ = Math.max(this.maxZ, point.z);
		}

		isEmpty(): boolean {
			return this.minX > this.maxX;
		}

		middle(): Point3D {
			return new Point3D(
				(this.minX + this.maxX) / 2,
				(this.minY + this.maxY) / 2,
				(this.minZ + this.maxZ) / 2,
			);
		}

		/// The box of the eight corners after the transform, as the drawing layer transforms a
		/// 3D range.
		transformed(transform: Matrix3D): Box3D {
			const box = new Box3D();
			for (const x of [this.minX, this.maxX])
				for (const y of [this.minY, this.maxY])
					for (const z of [this.minZ, this.maxZ])
						box.add(transform.apply(new Point3D(x, y, z)));
			return box;
		}
	}

	/// The outline of an extrusion or a body of rotation placed in 3D: a lid that closes the
	/// front or the back, or one of the regular slices between them.
	interface Slice3D {
		kind: 'front' | 'regular' | 'back';
		outline: PolyPolygon3D;
	}

	/*
		A 3D scene as the client works it out from its 3D objects: the faces of each kind, the hit
		of a point on the page as the engine finds it, and the outline that follows the shape. The
		faces are made on the fly and handed out one by one, nothing of them is kept.
	*/
	export class Scene3D {
		static readonly sceneKind = 202;
		/// twips per hundredth of a millimetre, the unit of the space of a scene
		static readonly twipsPerUnit = 1440 / 2540;

		// the kinds whose faces we make here, the others leave the scene to its picture
		private static readonly kindsMade = [
			'cube',
			'sphere',
			'polyPolygon',
			'extrude',
			'lathe',
		];

		// neighbouring faces that turn by more than this, in degrees, meet in an edge one sees
		private static readonly creaseAngle = 30;

		// the outline worked out last, with the placement of its scene then: an answer to a change
		// may keep the version of the records but bring the scene anew
		private static outlineKept: {
			key: string;
			placement: number[] | undefined;
			outline: Path2D | undefined;
		} | null = null;

		/// Whether we work that scene out from its 3D objects: it is seen through a camera of its
		/// own and holds 3D objects of the kinds made here only.
		static takes(data: VectorPrimitivesData, sceneId: number): boolean {
			const scene = data.objects.get(sceneId);
			if (!scene || scene.objectKind !== Scene3D.sceneKind || !scene.scene3D)
				return false;

			const members = Scene3D.membersOf(data, sceneId);
			return (
				members !== null &&
				members.length > 0 &&
				members.every((member: Scene3DMember) =>
					Scene3D.kindsMade.includes(member.primitive.type),
				)
			);
		}

		/// The 3D object of the scene a point on the page, in twips, hits first, the one in front,
		/// with its depth. Nothing where the point meets none of them.
		static hitAt(
			data: VectorPrimitivesData,
			sceneId: number,
			x: number,
			y: number,
		): { id: number; depth: number } | undefined {
			return Scene3D.hitsAt(data, sceneId, x, y)[0];
		}

		/*
			Every 3D object of the scene a point on the page, in twips, hits, each once with the
			depth of its nearest face there, from the front to the back. The depth runs from 0 at
			the front of the view to 1 at its back. Empty where the point meets none of them.
		*/
		static hitsAt(
			data: VectorPrimitivesData,
			sceneId: number,
			x: number,
			y: number,
		): { id: number; depth: number }[] {
			const toPage = Matrix2D.fromArray(
				data.objects.get(sceneId)?.scene3D?.placement,
			);
			const fromPage = toPage?.invert();
			if (!toPage || !fromPage) return [];

			// as the engine does: outside the unit square of the scene nothing is hit
			const onTheScene = fromPage.apply(x, y);
			if (
				onTheScene.x < 0 ||
				onTheScene.x > 1 ||
				onTheScene.y < 0 ||
				onTheScene.y > 1
			)
				return [];

			const hits: { id: number; depth: number }[] = [];
			for (const member of Scene3D.membersOf(data, sceneId) ?? []) {
				const depth = Scene3D.depthOfTheHit(member, toPage, onTheScene, x, y);
				if (depth !== undefined) hits.push({ id: member.id, depth: depth });
			}
			return hits.sort((one, other) => one.depth - other.depth);
		}

		/*
			What shows the shape of a 3D scene, or of one 3D object or scene inside one, on the
			page in twips: for each 3D object the lines that read best for its kind, none hidden
			by what lies in front of it, joined into lines where they run on.
		*/
		static outlineOf(
			data: VectorPrimitivesData,
			objectId: number,
		): Path2D | undefined {
			const key = data.partId + ':' + objectId + ':' + data.version;
			const sceneId = Scene3D.sceneOf(data, objectId);
			const placedAt =
				sceneId === undefined ? undefined : (
					data.objects.get(sceneId)?.scene3D?.placement
				);
			const kept = Scene3D.outlineKept;
			if (kept?.key === key && kept.placement === placedAt) return kept.outline;

			const placement = Matrix2D.fromArray(placedAt);
			let outline: Path2D | undefined;
			if (sceneId !== undefined && placement) {
				outline = new Path2D();
				for (const member of Scene3D.membersOf(data, sceneId) ?? [])
					if (
						Scene3D.liesIn(data, member.id, objectId) &&
						Scene3D.isSeen(member)
					)
						for (const line of Scene3D.linesOfTheShape(member, placement))
							line.addTo(outline);
			}

			Scene3D.outlineKept = {
				key: key,
				placement: placedAt,
				outline: outline,
			};
			return outline;
		}

		/*
			The shadows the 3D objects of the scene throw, on the page in twips, as the engine
			throws them for the 2D shadow of a scene (ScenePrimitive2D::getShadow2D with its
			Shadow3DExtractingProcessor), so they stand in for it: the fills and the lines of each
			object that has a shadow, seen through the view of the scene. A 3D shadow goes along
			the first light onto a plane behind all the scene holds instead, tipped back by the
			scene's shadow slant, and there is none where that light does not reach the plane from
			the front. Each object's shadow is moved by its offset and drawn in its color, blur and
			transparence. The tube of a fat line throws the shadow of round ends at each point, or
			of a cut through the tube at an open end with flat caps.
		*/
		static shadowsOf(data: VectorPrimitivesData, sceneId: number): Primitive[] {
			const view = data.objects.get(sceneId)?.scene3D;
			const members = Scene3D.membersOf(data, sceneId);
			const transformation = Matrix3D.fromArray(view?.transformation);
			const orientation = Matrix3D.fromArray(view?.orientation);
			const eyeToView = Scene3D.eyeToView(data, sceneId);
			const placement = Matrix2D.fromArray(view?.placement);
			if (
				!view ||
				!members ||
				!transformation ||
				!orientation ||
				!eyeToView ||
				!placement
			)
				return [];
			const throwing = members.filter(
				(member: Scene3DMember) => !!member.primitive.shadow,
			);
			if (!throwing.length) return [];

			// the plane the 3D shadows fall on, in the space of the camera
			const direction = view.lights[0]?.direction;
			let light = new Point3D(0, 0, 0);
			if (direction) {
				light = new Point3D(direction[0], direction[1], direction[2]);
				if (light.length() > 0) light = light.times(1 / light.length());
			}
			const slant = view.shadowSlant ?? 0;
			const planeNormal = new Point3D(0, Math.sin(slant), Math.cos(slant));
			const lightOnPlane = light.dot(planeNormal);
			let planePoint: Point3D | null = null;
			if (lightOnPlane > 1e-9) {
				const content = Scene3D.contentOf(members).transformed(
					transformation.then(orientation),
				);
				planePoint = new Point3D(
					planeNormal.x < 0 ? content.minX : content.maxX,
					planeNormal.y > 0 ? content.minY : content.maxY,
					content.minZ - (content.maxZ - content.minZ) / 8,
				);
			}
			const onThePage = (eye: Point3D): Point => {
				const seen = eyeToView.apply(eye);
				return placement.apply(seen.x, seen.y);
			};

			const shadows: Primitive[] = [];
			for (const member of throwing) {
				const primitive = member.primitive;
				const thrownIn3D = !!primitive.surface?.shadow3D;
				if (thrownIn3D && !planePoint) continue;
				const toEye = member.toScene.then(orientation);
				const thrown = (eye: Point3D): Point => {
					if (!thrownIn3D || !planePoint) return onThePage(eye);
					const cut = planePoint.minus(eye).dot(planeNormal) / lightOnPlane;
					return onThePage(eye.plus(light.times(cut)));
				};
				// the way a point is thrown, in the space of the camera: towards the viewer, or
				// along the light
				const along = (eye: Point3D): Point3D =>
					thrownIn3D ? light
					: view.perspective ? eye
					: new Point3D(0, 0, 1);

				let path = '';
				const hairlines: Primitive[] = [];
				const covered: Point[] = [];
				// each area one way round, so that areas laid over each other fill as one
				const addArea = (polygons: Point[][]): void => {
					const turnsBack = Scene3D.signedArea(polygons[0]) < 0;
					for (const points of polygons) {
						const ordered = turnsBack ? points.slice().reverse() : points;
						path += Scene3D.svgPathOf(ordered, true);
						for (const point of ordered) covered.push(point);
					}
				};

				if (primitive.fill)
					Scene3D.forEachFace(primitive, (face: PolyPolygon3D) => {
						const polygons = face.polygons
							.map((polygon: Polygon3D) =>
								polygon.points.map((point: Point3D) =>
									thrown(toEye.apply(point)),
								),
							)
							.filter((points: Point[]) => points.length > 2);
						if (polygons.length) addArea(polygons);
						return true;
					});

				const own = Scene3D.ownLines(primitive);
				if (own) {
					const radius = own.radius * Scene3D.scaleOf(toEye);
					for (const line of own.lines) {
						const points = line.points.map((point: Point3D) =>
							toEye.apply(point),
						);
						if (radius <= 0) {
							const onPage = points.map(thrown);
							for (const point of onPage) covered.push(point);
							hairlines.push({
								type: PolygonHairlinePrimitive.type,
								color: '#000000',
								path: Scene3D.svgPathOf(onPage, line.closed),
							} as PolygonHairlinePrimitive);
							continue;
						}
						const count = points.length;
						const segments = line.closed ? count : count - 1;
						for (let at = 0; at < segments; ++at) {
							const from = points[at];
							const to = points[(at + 1) % count];
							const axis = to.minus(from);
							if (axis.length() === 0) continue;
							const flatAt = (end: number): boolean =>
								!line.closed &&
								own.look.cap === 'butt' &&
								(end === 0 || end === count - 1);
							const ring = (center: Point3D, end: number): Point3D[] =>
								Scene3D.ringAround(
									center,
									flatAt(end) ? axis : along(center),
									radius,
								);
							const hull = Scene3D.convexHull(
								ring(from, at)
									.concat(ring(to, (at + 1) % count))
									.map(thrown),
							);
							if (hull.length > 2) addArea([hull]);
						}
					}
				}
				if (!path && !hairlines.length) continue;

				const look = new ShadowLook(primitive.shadow as ShadowLookValues);
				const matrix = Matrix2D.IDENTITY.translate(look.offsetX, look.offsetY);
				const range = Range2D.fromPoints(covered);
				const bounds = range
					.transform(matrix)
					.expand(look.blur, look.blur)
					.toArray() as [number, number, number, number];
				const children: Primitive[] = [];
				if (path)
					children.push({
						type: PolyPolygonColorPrimitive.type,
						color: '#000000',
						path: path,
						fillRule: 'nonzero',
						bounds: range.toArray() as [number, number, number, number],
					} as PolyPolygonColorPrimitive);
				let shadow: Primitive = {
					type: ShadowPrimitive.type,
					color: look.color,
					blur: look.blur,
					matrix: [matrix.a, matrix.b, matrix.c, matrix.d, matrix.e, matrix.f],
					bounds: bounds,
					children: children.concat(hairlines),
				} as ShadowPrimitive;
				if (look.transparence > 0)
					shadow = {
						type: UnifiedTransparencePrimitive.type,
						transparence: look.transparence,
						bounds: bounds,
						children: [shadow],
					} as UnifiedTransparencePrimitive;
				shadows.push(shadow);
			}
			return shadows;
		}

		/// The points of a circle of that radius around the center, at right angles to the
		/// direction.
		private static ringAround(
			center: Point3D,
			direction: Point3D,
			radius: number,
		): Point3D[] {
			const length = direction.length();
			const normal =
				length > 0 ? direction.times(1 / length) : new Point3D(0, 0, 1);
			const other =
				Math.abs(normal.x) < 0.9 ? new Point3D(1, 0, 0) : new Point3D(0, 1, 0);
			let first = normal.cross(other);
			first = first.times(1 / first.length());
			const second = normal.cross(first);
			const points: Point3D[] = [];
			const steps = 16;
			for (let step = 0; step < steps; ++step) {
				const angle = (2 * Math.PI * step) / steps;
				points.push(
					center
						.plus(first.times(radius * Math.cos(angle)))
						.plus(second.times(radius * Math.sin(angle))),
				);
			}
			return points;
		}

		/// The smallest convex polygon around the points, running the way that gives it a
		/// positive signedArea.
		private static convexHull(points: Point[]): Point[] {
			const sorted = points
				.slice()
				.sort((one: Point, other: Point) => one.x - other.x || one.y - other.y);
			if (sorted.length < 3) return sorted;
			const turn = (a: Point, b: Point, c: Point): number =>
				(b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
			const lower: Point[] = [];
			for (const point of sorted) {
				while (
					lower.length >= 2 &&
					turn(lower[lower.length - 2], lower[lower.length - 1], point) <= 0
				)
					lower.pop();
				lower.push(point);
			}
			const upper: Point[] = [];
			for (let at = sorted.length - 1; at >= 0; --at) {
				const point = sorted[at];
				while (
					upper.length >= 2 &&
					turn(upper[upper.length - 2], upper[upper.length - 1], point) <= 0
				)
					upper.pop();
				upper.push(point);
			}
			lower.pop();
			upper.pop();
			return lower.concat(upper);
		}

		/// Twice the area of the polygon, with its sign telling which way round it runs.
		private static signedArea(points: Point[]): number {
			let area = 0;
			for (let at = 0; at < points.length; ++at) {
				const one = points[at];
				const next = points[(at + 1) % points.length];
				area += one.x * next.y - next.x * one.y;
			}
			return area;
		}

		private static svgPathOf(points: Point[], closed: boolean): string {
			if (!points.length) return '';
			let path = 'M' + points[0].x + ' ' + points[0].y;
			for (let at = 1; at < points.length; ++at)
				path += 'L' + points[at].x + ' ' + points[at].y;
			return closed ? path + 'Z' : path;
		}

		/// What the scene holds, in its own space before its own transformation: the faces, and
		/// the lines with the tubes of fat lines around them, as the engine's range of a line is
		/// that of its tubes.
		private static contentOf(members: Scene3DMember[]): Box3D {
			const content = new Box3D();
			for (const member of members) {
				Scene3D.forEachFace(member.primitive, (face: PolyPolygon3D) => {
					for (const polygon of face.polygons)
						for (const point of polygon.points)
							content.add(member.toRoot.apply(point));
					return true;
				});
				const own = Scene3D.ownLines(member.primitive);
				if (!own) continue;
				const radius = own.radius * Scene3D.scaleOf(member.toRoot);
				for (const line of own.lines)
					for (const point of line.points) {
						const at = member.toRoot.apply(point);
						content.add(
							new Point3D(at.x - radius, at.y - radius, at.z - radius),
						);
						content.add(
							new Point3D(at.x + radius, at.y + radius, at.z + radius),
						);
					}
			}
			return content;
		}

		/*
			The view of a scene that sits in no other once the 3D transforms in turned took the
			place of those the scene and its 3D objects have, as the engine works it out after
			each change: what the scene holds then, seen through its view as it was, gives its
			new size on the page, and the projection is fitted again to what it holds. Nothing
			where the scene holds nothing made here.
		*/
		static viewAfter(
			data: VectorPrimitivesData,
			sceneId: number,
			turned: Map<number, Matrix3D>,
		): Scene3DView | null {
			const view = data.objects.get(sceneId)?.scene3D;
			const members = Scene3D.membersOf(data, sceneId, turned);
			const transformation =
				turned.get(sceneId) ?? Matrix3D.fromArray(view?.transformation);
			const orientation = Matrix3D.fromArray(view?.orientation);
			const projection = Matrix3D.fromArray(view?.projection);
			const deviceToView = Matrix3D.fromArray(view?.deviceToView);
			const placement = Matrix2D.fromArray(view?.placement);
			if (
				!view ||
				!members ||
				!transformation ||
				!orientation ||
				!projection ||
				!deviceToView ||
				!placement
			)
				return null;

			const content = Scene3D.contentOf(members);
			if (content.isEmpty()) return null;

			/*
				The new size on the page: what it holds through the view as it was, with the
				scene's own transformation as it is now, onto the unit square and from there onto
				the page. The engine rounds the rectangle outwards to whole hundredths of a
				millimetre, the unit the page is held in.
			*/
			const seen = content.transformed(
				transformation.then(orientation).then(projection).then(deviceToView),
			);
			const twipsPerUnit = Scene3D.twipsPerUnit;
			const from = placement.apply(seen.minX, seen.minY);
			const to = placement.apply(seen.maxX, seen.maxY);
			const left = Math.floor(Math.min(from.x, to.x) / twipsPerUnit);
			const top = Math.floor(Math.min(from.y, to.y) / twipsPerUnit);
			const right = Math.ceil(Math.max(from.x, to.x) / twipsPerUnit);
			const bottom = Math.ceil(Math.max(from.y, to.y) / twipsPerUnit);

			// the projection fitted to what the scene holds, seen from the camera
			const worldToCamera = transformation.then(orientation);
			const camera = content.transformed(worldToCamera);
			const near = -camera.maxZ;
			const far = -camera.minZ;
			const fit = view.perspective ? Matrix3D.frustum : Matrix3D.ortho;
			const device = content.transformed(
				worldToCamera.then(fit(-1, 1, -1, 1, near, far)),
			);

			return {
				...view,
				placement: [
					(right - left) * twipsPerUnit,
					0,
					0,
					(bottom - top) * twipsPerUnit,
					left * twipsPerUnit,
					top * twipsPerUnit,
				],
				transformation: transformation.toArray(),
				projection: fit(
					device.minX,
					device.maxX,
					device.minY,
					device.maxY,
					near,
					far,
				).toArray(),
			};
		}

		/// The 3D transform of an object of a scene as the records hold it: the scene's own
		/// transformation for a scene that sits in no other, the object's 3D mapping otherwise.
		static transformOf(
			data: VectorPrimitivesData,
			objectId: number,
		): Matrix3D | null {
			const object = data.objects.get(objectId);
			return object?.scene3D ?
					Matrix3D.fromArray(object.scene3D.transformation)
				:	Matrix3D.fromArray(object?.transform3D);
		}

		/// The transforms of the scenes an object of a scene lies in, from the one holding it out
		/// to the scene that sits in no other, that one's own transformation included. The
		/// identity for a scene that sits in no other.
		static outerTransformOf(
			data: VectorPrimitivesData,
			objectId: number,
		): Matrix3D {
			let outer = Matrix3D.IDENTITY;
			const object = data.objects.get(objectId);
			if (object?.scene3D) return outer;
			let at = object?.parent ? data.objects.get(object.parent) : undefined;
			for (let guard = 0; at && guard < 100; ++guard) {
				outer = outer.then(
					(at.id !== undefined && Scene3D.transformOf(data, at.id)) ||
						Matrix3D.IDENTITY,
				);
				if (at.scene3D) break;
				at = at.parent ? data.objects.get(at.parent) : undefined;
			}
			return outer;
		}

		/// The middle of the box of what an object of a scene holds, in its own space, before its
		/// own transform. Nothing where it holds nothing made here.
		static middleInItsOwnSpace(
			data: VectorPrimitivesData,
			objectId: number,
		): Point3D | null {
			const box = Scene3D.boxInItsOwnSpace(data, objectId);
			if (!box) return null;
			return new Point3D(
				(box.minX + box.maxX) / 2,
				(box.minY + box.maxY) / 2,
				(box.minZ + box.maxZ) / 2,
			);
		}

		/// The box of what an object of a scene holds, in its own space, before its own
		/// transform. Nothing where it holds nothing made here.
		private static boxInItsOwnSpace(
			data: VectorPrimitivesData,
			objectId: number,
		): Box3D | null {
			const box = new Box3D();
			for (const id of data.order) {
				const object = data.objects.get(id);
				const primitive = object?.primitives3D?.[0];
				if (!object || !primitive || !Scene3D.liesIn(data, id, objectId))
					continue;

				let toOwnSpace =
					Matrix3D.fromArray(primitive.transform) ?? Matrix3D.IDENTITY;
				for (
					let at: SlideObject | undefined = object, guard = 0;
					at && at.id !== objectId && guard < 100;
					at = at.parent ? data.objects.get(at.parent) : undefined, ++guard
				)
					toOwnSpace = toOwnSpace.then(
						Matrix3D.fromArray(at.transform3D) ?? Matrix3D.IDENTITY,
					);

				Scene3D.forEachFace(primitive, (face: PolyPolygon3D) => {
					for (const polygon of face.polygons)
						for (const point of polygon.points)
							box.add(toOwnSpace.apply(point));
					return true;
				});
			}
			return box.isEmpty() ? null : box;
		}

		/*
			The angle a scene that sits in no other leans at on the page, as the canvas counts
			angles: the turn of what it shows about the axis towards the viewer, through the
			middle of what it holds, that stands its own upright axis straight up on the page,
			with the view fitted again to what it holds as the engine fits it. Where that axis
			points at the viewer, it is the turn that lays its own axis across level. Nothing for
			any other object.
		*/
		static leanOnThePage(
			data: VectorPrimitivesData,
			objectId: number,
		): number | null {
			const scene = data.objects.get(objectId);
			const parent =
				scene?.parent !== undefined ?
					data.objects.get(scene.parent)
				:	undefined;
			if (!scene?.scene3D || parent?.scene3D) return null;

			let known = Scene3D.leans.get(data);
			if (!known) {
				known = new Map();
				Scene3D.leans.set(data, known);
			}
			const kept = known.get(objectId);
			if (kept && kept.view === scene.scene3D) return kept.lean;

			const lean = Scene3D.workOutTheLean(data, objectId, scene.scene3D);
			known.set(objectId, { view: scene.scene3D, lean: lean });
			return lean;
		}

		/// the leans worked out for the scenes of each version of the records, with the view
		/// each was worked out for
		private static leans = new WeakMap<
			VectorPrimitivesData,
			Map<number, { view: Scene3DView; lean: number | null }>
		>();

		private static workOutTheLean(
			data: VectorPrimitivesData,
			sceneId: number,
			view: Scene3DView,
		): number | null {
			const transformation = Matrix3D.fromArray(view.transformation);
			const box = Scene3D.boxInItsOwnSpace(data, sceneId);
			if (!transformation || !box) return null;

			const middle = new Point3D(
				(box.minX + box.maxX) / 2,
				(box.minY + box.maxY) / 2,
				(box.minZ + box.maxZ) / 2,
			);
			const reach =
				Math.max(
					box.maxX - box.minX,
					box.maxY - box.minY,
					box.maxZ - box.minZ,
				) / 100;
			if (!reach) return null;

			// the angle the upright axis shows at through that view, a short way along each axis
			// from the middle, so a perspective bends it little
			const seenThrough = (seen: Scene3DView | null): number | null => {
				const turned = Matrix3D.fromArray(seen?.transformation);
				const orientation = Matrix3D.fromArray(seen?.orientation);
				const projection = Matrix3D.fromArray(seen?.projection);
				const toTheSquare = Matrix3D.fromArray(seen?.deviceToView);
				const placement = Matrix2D.fromArray(seen?.placement);
				if (
					!turned ||
					!orientation ||
					!projection ||
					!toTheSquare ||
					!placement
				)
					return null;

				const toThePage = turned
					.then(orientation)
					.then(projection)
					.then(toTheSquare);
				const onThePage = (point: Point3D): Point => {
					const there = toThePage.apply(point);
					const at = placement.apply(there.x, there.y);
					return new Point(at.x, at.y);
				};
				const from = onThePage(middle);
				const up = onThePage(middle.plus(new Point3D(0, reach, 0))).subtract(
					from,
				);
				const across = onThePage(
					middle.plus(new Point3D(reach, 0, 0)),
				).subtract(from);
				if (up.length() > across.length() / 20) return Math.atan2(up.x, -up.y);
				return across.length() ? Math.atan2(across.y, across.x) : null;
			};

			const shown = seenThrough(view);
			if (shown === null) return null;

			/*
				In a perspective, or with the camera not looking along that axis, a turn about it
				does not turn the picture by just as much, so the turn that stands it upright is
				searched for, starting at the angle it shows at. The engine takes angles in
				hundredths of a degree, so a turn far finer than that is close enough.
			*/
			const centre = transformation.apply(middle);
			const afterATurnBy = (angle: number): number | null =>
				seenThrough(
					Scene3D.viewAfter(
						data,
						sceneId,
						new Map([
							[
								sceneId,
								transformation
									.then(Matrix3D.translation(-centre.x, -centre.y, -centre.z))
									.then(Matrix3D.turnAboutZ(angle))
									.then(Matrix3D.translation(centre.x, centre.y, centre.z)),
							],
						]),
					),
				);
			let before: { angle: number; shows: number } = { angle: 0, shows: shown };
			let now = { angle: shown, shows: afterATurnBy(shown) };
			for (let step = 0; step < 12; ++step) {
				if (now.shows === null) return shown;
				if (Math.abs(now.shows) < 1e-9 || now.shows === before.shows) break;
				const next =
					now.angle -
					(now.shows * (now.angle - before.angle)) / (now.shows - before.shows);
				before = { angle: now.angle, shows: now.shows };
				now = { angle: next, shows: afterATurnBy(next) };
			}
			return now.shows !== null && Math.abs(now.shows) < 1e-6 ?
					now.angle
				:	shown;
		}

		/*
			The lines that show the objects of a scene as they look once the 3D transforms in
			turned took the place of their own, on the page in twips, and their frame then: the
			scene's new rectangle where the scene itself is one of them, else the box of the
			lines. Nothing where the scene holds nothing made here.
		*/
		static outlineAfter(
			data: VectorPrimitivesData,
			sceneId: number,
			turned: Map<number, Matrix3D>,
			objectIds: number[],
		): { lines: Polygon2D[]; frame: Range2D } | null {
			const view = Scene3D.viewAfter(data, sceneId, turned);
			const scene = data.objects.get(sceneId);
			const placement = Matrix2D.fromArray(view?.placement);
			if (!view || !scene || !placement) return null;

			const objects = new Map(data.objects);
			objects.set(sceneId, { ...scene, scene3D: view });
			const after = { ...data, objects: objects };

			const lines: Polygon2D[] = [];
			for (const member of Scene3D.membersOf(after, sceneId, turned) ?? [])
				if (
					objectIds.some((id: number) =>
						Scene3D.liesIn(after, member.id, id),
					) &&
					Scene3D.isSeen(member)
				)
					lines.push(...Scene3D.linesOfTheShape(member, placement));
			if (!lines.length) return null;

			const frame =
				objectIds.includes(sceneId) ?
					Range2D.fromPoints([placement.apply(0, 0), placement.apply(1, 1)])
				:	Range2D.fromPoints(lines.flatMap((line: Polygon2D) => line.points));
			return { lines: lines, frame: frame };
		}

		/// The 3D objects of the scene, those of the scenes inside it included, in the order the
		/// page draws them, from the back to the front.
		static objectsOf(data: VectorPrimitivesData, sceneId: number): number[] {
			return (Scene3D.membersOf(data, sceneId) ?? []).map(
				(member: Scene3DMember) => member.id,
			);
		}

		/// The faces of a 3D scene, or of one 3D object or scene inside one, as one sees them on
		/// the page, in twips, each by its outer polygon. Nothing for an object that is no part
		/// of a scene the client works out from its 3D objects.
		static facesOnThePage(
			data: VectorPrimitivesData,
			objectId: number,
		): Polygon2D[] | undefined {
			const sceneId = Scene3D.sceneOf(data, objectId);
			if (sceneId === undefined || !Scene3D.takes(data, sceneId))
				return undefined;
			const placement = Matrix2D.fromArray(
				data.objects.get(sceneId)?.scene3D?.placement,
			);
			if (!placement) return undefined;

			const faces: Polygon2D[] = [];
			for (const member of Scene3D.membersOf(data, sceneId) ?? []) {
				if (!Scene3D.liesIn(data, member.id, objectId)) continue;
				Scene3D.forEachFace(member.primitive, (face: PolyPolygon3D) => {
					faces.push(
						face.polygons[0]
							.transformed(member.toView)
							.flattened()
							.transformed(placement),
					);
					return true;
				});
			}
			return faces;
		}

		/// The 3D objects of a scene that are seen, from the back of the order to the front, each
		/// with its way into the space of the camera. Null where the scene has no camera.
		static objectsInTheEye(
			data: VectorPrimitivesData,
			sceneId: number,
		): Scene3DObjectInTheEye[] | null {
			const members = Scene3D.membersOf(data, sceneId);
			const orientation = Matrix3D.fromArray(
				data.objects.get(sceneId)?.scene3D?.orientation,
			);
			if (!members || !orientation) return null;
			return members.filter(Scene3D.isSeen).map((member: Scene3DMember) => ({
				id: member.id,
				primitive: member.primitive,
				toTheEye: member.toScene.then(orientation),
			}));
		}

		/*
			The faces of a 3D primitive with their normals, made as the engine's decompositions
			make them (sdrcubeprimitive3d, sdrsphereprimitive3d, sdrpolypolygonprimitive3d,
			sdrextrudeprimitive3d, sdrlatheprimitive3d and extractPlanesFromSlice): the normals
			kind of the object says whether there are normals of its own, normals from the middle
			(sphere) or none (flat), and they are turned round where the object asks.
		*/
		static litFacesOf(primitive: Primitive3D): LitFace3D[] {
			const kind = primitive.surface?.normalsKind ?? 0;
			const specific = kind === 0;
			const sphere = kind === 2;
			let faces: LitFace3D[] = [];

			const textured = Scene3D.hasTexture(primitive);
			if (primitive.type === 'extrude' || primitive.type === 'lathe') {
				const lathe = primitive.type === 'lathe';
				const ownTextures =
					textured &&
					((primitive.surface?.textureProjectionX ?? 0) === 0 ||
						(primitive.surface?.textureProjectionY ?? 0) === 0);
				faces = Scene3D.planesFromSlices(
					lathe ?
						Scene3D.latheSlices(primitive)
					:	Scene3D.extrudeSlices(primitive),
					specific,
					primitive.smoothNormals === true,
					primitive.smoothLids === true,
					lathe && Scene3D.turnsAllRound(primitive),
					lathe ? 0.85 : 0.5,
					0.6,
					ownTextures,
					lathe ?
						Scene3D.latheTextureTransform
					:	Scene3D.extrudeTextureTransform(primitive),
					Scene3D.bevelSlices(primitive),
				);
			} else {
				Scene3D.forEachFace(primitive, (face: PolyPolygon3D) => {
					faces.push({ face: face, normals: null });
					return true;
				});
				if (primitive.type === 'polyPolygon' && specific)
					faces = faces.map((one: LitFace3D) => ({
						...one,
						normals: Scene3D.givenNormals(primitive),
					}));
			}

			// a cube and a sphere have normals from their middle unless they are flat
			const fromTheMiddle =
				sphere ||
				(specific &&
					(primitive.type === 'cube' || primitive.type === 'sphere'));
			if (fromTheMiddle) {
				const box = new Box3D();
				for (const one of faces)
					for (const polygon of one.face.polygons)
						for (const point of polygon.points) box.add(point);
				const middle = box.middle();
				faces = faces.map((one: LitFace3D) => ({
					...one,
					normals: one.face.polygons.map((polygon: Polygon3D) =>
						polygon.points.map((point: Point3D) =>
							Scene3D.unit(point.minus(middle)),
						),
					),
				}));
			} else if (kind === 1)
				faces = faces.map((one: LitFace3D) => ({ ...one, normals: null }));

			if (primitive.surface?.normalsInvert)
				faces = faces.map((one: LitFace3D) => ({
					...one,
					normals:
						one.normals?.map((normals: Point3D[]) =>
							normals.map((normal: Point3D) => normal.times(-1)),
						) ?? null,
				}));
			return textured ? Scene3D.withTextures(primitive, faces) : faces;
		}

		/// How many slices make the quarter round of a bevel, as the engine counts them: more the
		/// wider the bevel is, one up to a diagonal of 1/16.
		private static bevelSlices(primitive: Primitive3D): number {
			const diagonal = primitive.diagonal ?? 0;
			return Math.min(8, Math.max(1, Math.ceil(diagonal * 16)));
		}

		/// Whether the fill of the object lays a texture over it: a gradient, a hatch, a picture
		/// or a transparence gradient.
		static hasTexture(primitive: Primitive3D): boolean {
			const fill = primitive.fill;
			return !!(
				fill?.gradient ||
				fill?.hatch ||
				fill?.fillGraphic ||
				fill?.alphaGradient
			);
		}

		/// fTools::equalZero of basegfx
		private static nearZero(value: number): boolean {
			return Math.abs(value) <= 1e-9;
		}

		/// rtl_math_approxEqual, which fTools::equal uses
		private static nearlyEqual(a: number, b: number): boolean {
			if (a === b) return true;
			if (a === 0 || b === 0) return false;
			const difference = Math.abs(a - b);
			const epsilon = Math.pow(2, -48);
			return (
				difference < Math.abs(a) * epsilon && difference < Math.abs(b) * epsilon
			);
		}

		private static boxOf(polygons: { points: Point3D[] }[]): Box3D {
			const box = new Box3D();
			for (const polygon of polygons)
				for (const point of polygon.points) box.add(point);
			return box;
		}

		/// applyDefaultTextureCoordinatesParallel of basegfx for one polygon: the texture laid
		/// straight over the box, x along its width and y down its height.
		private static parallelTextures(
			points: Point3D[],
			textures: TexturePoint[],
			box: Box3D,
			changeX: boolean,
			changeY: boolean,
		): TexturePoint[] {
			const width = box.maxX - box.minX;
			const height = box.maxY - box.minY;
			const widthSet = !Scene3D.nearZero(width);
			const heightSet = !Scene3D.nearZero(height);
			return points.map((point: Point3D, at: number) => {
				const given = textures[at] ?? { x: 0, y: 0 };
				let x = given.x;
				let y = given.y;
				if (changeX) x = widthSet ? (point.x - box.minX) / width : 0;
				if (changeY) y = heightSet ? 1 - (point.y - box.minY) / height : 1;
				return { x: x, y: y };
			});
		}

		/*
			applyDefaultTextureCoordinatesSphere of basegfx for one polygon: the texture wrapped
			round the middle, x the way round and y from the top down. A point at a pole has no
			way round; it takes it from the points next to it.
		*/
		private static sphereTextures(
			points: Point3D[],
			textures: TexturePoint[],
			middle: Point3D,
			changeX: boolean,
			changeY: boolean,
		): TexturePoint[] {
			const count = points.length;
			const result = points.map(
				(_point: Point3D, at: number) => textures[at] ?? { x: 0, y: 0 },
			);
			let polarPoints = false;
			// the way round of the polygon's own middle decides on which side of the seam
			// its points go
			const planeMiddle = Scene3D.boxOf([{ points: points }])
				.middle()
				.minus(middle);
			const middleX =
				1 -
				(Math.atan2(planeMiddle.z, planeMiddle.x) + Math.PI) / (2 * Math.PI);

			for (let at = 0; at < count; ++at) {
				const vector = points[at].minus(middle);
				const xzLength = Math.hypot(vector.x, vector.z);
				const y = 1 - (Math.atan2(vector.y, xzLength) + Math.PI / 2) / Math.PI;
				const texture = { x: result[at].x, y: result[at].y };
				if (Scene3D.nearZero(y)) {
					if (changeY) {
						texture.y = 0;
						if (changeX) polarPoints = true;
					}
				} else if (Scene3D.nearlyEqual(y, 1)) {
					if (changeY) {
						texture.y = 1;
						if (changeX) polarPoints = true;
					}
				} else {
					let x =
						1 - (Math.atan2(vector.z, vector.x) + Math.PI) / (2 * Math.PI);
					if (x > middleX + 0.5) x -= 1;
					else if (x < middleX - 0.5) x += 1;
					if (changeX) texture.x = x;
					if (changeY) texture.y = y;
				}
				result[at] = texture;
			}

			if (polarPoints) {
				const isPole = (texture: TexturePoint): boolean =>
					Scene3D.nearZero(texture.y) || Scene3D.nearlyEqual(texture.y, 1);
				for (let at = 0; at < count; ++at) {
					const texture = result[at];
					if (!isPole(texture)) continue;
					const previous = result[at ? at - 1 : count - 1];
					const next = result[(at + 1) % count];
					let x = previous.x;
					if (!isPole(previous) && !isPole(next)) x = (previous.x + next.x) / 2;
					else if (!isPole(next)) x = next.x;
					result[at] = { x: x, y: texture.y };
				}
			}
			return result;
		}

		/*
			The texture coordinates of the faces as the engine's decompositions make them: a cube
			and a sphere from their projection modes, the cube's object specific ones on the four
			corners of each side, the sphere's object specific ones wrapped round as the old
			sphere was; an extrusion, a body of rotation and a polygon object keep the object
			specific ones they have and take parallel or wrapped ones over their whole box
			(applyTextureTo3DGeometry). At the end all go into the space of the texture size.
		*/
		private static withTextures(
			primitive: Primitive3D,
			faces: LitFace3D[],
		): LitFace3D[] {
			const modeX = primitive.surface?.textureProjectionX ?? 0;
			const modeY = primitive.surface?.textureProjectionY ?? 0;
			const parallelX = modeX === 1;
			const parallelY = modeY === 1;
			const sphereX = !parallelX && modeX === 2;
			const sphereY = !parallelY && modeY === 2;
			const specificX = modeX === 0;
			const specificY = modeY === 0;

			let textured: LitFace3D[] = faces.map(
				(one: LitFace3D, index: number) => ({
					...one,
					textures:
						one.textures ??
						one.face.polygons.map(
							(polygon: Polygon3D, at: number) =>
								Scene3D.givenTextures(primitive, index, at) ??
								polygon.points.map(() => ({ x: 0, y: 0 })),
						),
				}),
			);
			const allPolygons = textured.flatMap(
				(one: LitFace3D) => one.face.polygons,
			);
			const box = Scene3D.boxOf(allPolygons);
			const project = (
				changeX: boolean,
				changeY: boolean,
				sphere: boolean,
				pointsOf: (points: Point3D[]) => Point3D[],
				center: Point3D,
			): void => {
				if (!changeX && !changeY) return;
				textured = textured.map((one: LitFace3D) => ({
					...one,
					textures: one.face.polygons.map((polygon: Polygon3D, at: number) => {
						const given = one.textures?.[at] ?? [];
						return sphere ?
								Scene3D.sphereTextures(
									pointsOf(polygon.points),
									given,
									center,
									changeX,
									changeY,
								)
							:	Scene3D.parallelTextures(
									polygon.points,
									given,
									box,
									changeX,
									changeY,
								);
					}),
				}));
			};
			const asThey = (points: Point3D[]): Point3D[] => points;

			project(parallelX, parallelY, false, asThey, box.middle());
			if (primitive.type === 'sphere') {
				if (sphereX || specificX || sphereY || specificY) {
					// the object specific ones of the old sphere began at another meridian
					const segments = primitive.horizontalSegments ?? 0;
					const angle =
						specificX && segments ?
							(2 * Math.PI * (Math.floor(segments / 2) - 1)) / segments
						:	0;
					const cos = Math.cos(angle);
					const sin = Math.sin(angle);
					const turned = (points: Point3D[]): Point3D[] =>
						points.map(
							(point: Point3D) =>
								new Point3D(
									cos * point.x + sin * point.z,
									point.y,
									-sin * point.x + cos * point.z,
								),
						);
					const turnedBox = Scene3D.boxOf(
						allPolygons.map((polygon: Polygon3D) => ({
							points: turned(polygon.points),
						})),
					);
					project(
						sphereX || specificX,
						sphereY || specificY,
						true,
						turned,
						turnedBox.middle(),
					);
				}
			} else {
				project(sphereX, sphereY, true, asThey, box.middle());
				if (primitive.type === 'cube' && (specificX || specificY))
					textured = textured.map((one: LitFace3D) => ({
						...one,
						textures:
							one.textures?.map((textures: TexturePoint[]) =>
								textures.length < 4 ?
									textures
								:	textures.map((texture: TexturePoint, at: number) =>
										at >= 4 ? texture : (
											{
												x:
													specificX ?
														at === 1 || at === 2 ?
															1
														:	0
													:	texture.x,
												y:
													specificY ?
														at === 2 || at === 3 ?
															1
														:	0
													:	texture.y,
											}
										),
									),
							) ?? null,
					}));
			}

			const size = primitive.textureSize ?? [1, 1];
			return textured.map((one: LitFace3D) => ({
				...one,
				textures:
					one.textures?.map((textures: TexturePoint[]) =>
						textures.map((texture: TexturePoint) => ({
							x: texture.x * size[0],
							y: texture.y * size[1],
						})),
					) ?? null,
			}));
		}

		/// The texture coordinates a polygon object carries for that polygon of its one face,
		/// null where it carries none.
		private static givenTextures(
			primitive: Primitive3D,
			face: number,
			polygon: number,
		): TexturePoint[] | null {
			if (primitive.type !== 'polyPolygon' || face !== 0) return null;
			const flat = primitive.polygons?.[polygon]?.textureCoordinates;
			if (!flat) return null;
			const textures: TexturePoint[] = [];
			for (let at = 0; at + 1 < flat.length; at += 2)
				textures.push({ x: flat[at], y: flat[at + 1] });
			return textures;
		}

		/// The way the object specific texture of a body of rotation is laid: the way round
		/// across, the outline down.
		private static latheTextureTransform(texture: TexturePoint): TexturePoint {
			return { x: texture.y, y: 1 - texture.x };
		}

		/// The way the object specific texture of an extrusion is laid: turned upside down and
		/// repeated round the outline as often as the outline is long against its size.
		private static extrudeTextureTransform(
			primitive: Primitive3D,
		): (texture: TexturePoint) => TexturePoint {
			const first = primitive.outline?.[0];
			const points: { x: number; y: number }[] = [];
			for (let at = 0; first && at + 1 < first.points.length; at += 2)
				points.push({ x: first.points[at], y: first.points[at + 1] });
			let length = 0;
			let area = 0;
			const count = points.length;
			if (count) {
				const edges = first?.closed ? count : count - 1;
				for (let at = 0; at < edges; ++at) {
					const next = points[(at + 1) % count];
					length += Math.hypot(next.x - points[at].x, next.y - points[at].y);
				}
			}
			// the area as basegfx's getSignedArea gives it, the sum not halved
			if (count > 2) {
				for (let at = 0; at < count; ++at) {
					const previous = points[at ? at - 1 : count - 1];
					area += previous.x * points[at].y - previous.y * points[at].x;
				}
				if (Scene3D.nearZero(area) || Scene3D.nearZero(area * area)) area = 0;
			}
			const root = Math.sqrt(Math.abs(area));
			let across = Scene3D.nearZero(root) ? 1 : length / root;
			across = Math.trunc(across - 0.5);
			if (across < 1) across = 1;
			return (texture: TexturePoint): TexturePoint => ({
				x: (1 - texture.x) * across,
				y: 1 - texture.y,
			});
		}

		/// The normals a polygon object carries, null where it carries none for a polygon.
		private static givenNormals(primitive: Primitive3D): Point3D[][] | null {
			const polygons = primitive.polygons ?? [];
			if (
				!polygons.every(
					(polygon: Primitive3DPolygon) => polygon.normals?.length,
				)
			)
				return null;
			return polygons.map((polygon: Primitive3DPolygon) => {
				const normals = polygon.normals as number[];
				const list: Point3D[] = [];
				for (let at = 0; at + 2 < normals.length; at += 3)
					list.push(new Point3D(normals[at], normals[at + 1], normals[at + 2]));
				return list;
			});
		}

		/// The vector at length one, or as it is where it has no length.
		private static unit(vector: Point3D): Point3D {
			const length = vector.length();
			return length ? vector.times(1 / length) : vector;
		}

		/// The normal of a polygon as basegfx works it out (B3DPolygon::getNormal): the turn at
		/// its point lowest in x, then y, then z, which lies on its hull; zero where it has none.
		static planeNormal(points: Point3D[]): Point3D {
			const count = points.length;
			if (count < 3) return new Point3D(0, 0, 0);
			let smallest = 0;
			for (let at = 1; at < count; ++at) {
				const one = points[at];
				const low = points[smallest];
				if (
					one.x < low.x ||
					(one.x === low.x && one.y < low.y) ||
					(one.x === low.x && one.y === low.y && one.z < low.z)
				)
					smallest = at;
			}
			const low = points[smallest];
			const same = (one: Point3D): boolean =>
				Math.abs(one.x - low.x) <= 1e-9 &&
				Math.abs(one.y - low.y) <= 1e-9 &&
				Math.abs(one.z - low.z) <= 1e-9;
			let next: Point3D | null = null;
			for (
				let at = (smallest + 1) % count;
				at !== smallest;
				at = (at + 1) % count
			)
				if (!same(points[at])) {
					next = points[at];
					break;
				}
			let previous: Point3D | null = null;
			for (
				let at = (smallest + count - 1) % count;
				at !== smallest;
				at = (at + count - 1) % count
			)
				if (!same(points[at])) {
					previous = points[at];
					break;
				}
			if (!next || !previous) return new Point3D(0, 0, 0);
			return Scene3D.unit(previous.minus(low).cross(next.minus(low)));
		}

		private static normalPolyPolygon(
			outline: PolyPolygon3D,
		): NormalPolyPolygon {
			return outline.polygons.map((polygon: Polygon3D) => ({
				points: polygon.points.slice(),
				closed: polygon.closed,
				normals: polygon.points.map(() => new Point3D(0, 0, 0)),
				textures: polygon.points.map(() => ({ x: 0, y: 0 })),
			}));
		}

		private static copied(polygons: NormalPolyPolygon): NormalPolyPolygon {
			return polygons.map((polygon: NormalPolygon) => ({
				points: polygon.points,
				closed: polygon.closed,
				normals: polygon.normals.slice(),
				textures: polygon.textures.slice(),
			}));
		}

		/// Whether the points of the two are the same, as the engine compares polygons.
		private static samePoints(
			a: NormalPolyPolygon,
			b: NormalPolyPolygon,
		): boolean {
			if (a.length !== b.length) return false;
			return a.every((polygon: NormalPolygon, at: number) => {
				const other = b[at].points;
				return (
					polygon.points.length === other.length &&
					polygon.points.every(
						(point: Point3D, index: number) =>
							Math.abs(point.x - other[index].x) <= 1e-9 &&
							Math.abs(point.y - other[index].y) <= 1e-9 &&
							Math.abs(point.z - other[index].z) <= 1e-9,
					)
				);
			});
		}

		/// impSetNormal: that normal at every point.
		private static setNormal(
			polygons: NormalPolyPolygon,
			normal: Point3D,
		): void {
			for (const polygon of polygons)
				polygon.normals = polygon.points.map(() => normal);
		}

		/// impCreateInBetweenNormals: the normal at each point of two slices facing each other,
		/// smoothed between the edges to the left and to the right, set at both.
		private static inBetweenNormals(
			a: NormalPolyPolygon,
			b: NormalPolyPolygon,
		): void {
			const polygons = Math.min(a.length, b.length);
			for (let at = 0; at < polygons; ++at) {
				const subA = a[at];
				const subB = b[at];
				const count = Math.min(subA.points.length, subB.points.length);
				if (!count) continue;
				let previousA = subA.points[count - 1];
				let currentA = subA.points[0];
				for (let index = 0; index < count; ++index) {
					const next = (index + 1) % count;
					const nextA = subA.points[next];
					let depth = Scene3D.unit(subB.points[index].minus(currentA));
					if (depth.length() === 0)
						depth = Scene3D.unit(subB.points[next].minus(nextA));
					const firstOfAnOpen = !subA.closed && index === 0;
					const left = Scene3D.unit(
						firstOfAnOpen ? currentA.minus(nextA) : previousA.minus(currentA),
					);
					const normalLeft = Scene3D.unit(depth.cross(left));
					const lastOfAnOpen = !subA.closed && index + 1 === count;
					const right = Scene3D.unit(
						lastOfAnOpen ? currentA.minus(previousA) : nextA.minus(currentA),
					);
					const normalRight = Scene3D.unit(right.cross(depth));
					const normal = Scene3D.unit(normalLeft.plus(normalRight));
					subA.normals[index] = normal;
					subB.normals[index] = normal;
					previousA = currentA;
					currentA = nextA;
				}
			}
		}

		/// impMixNormals: the normals of a mixed with those of b, a weighing as given.
		private static mixNormals(
			a: NormalPolyPolygon,
			b: NormalPolyPolygon,
			weightA: number,
		): void {
			const polygons = Math.min(a.length, b.length);
			for (let at = 0; at < polygons; ++at) {
				const count = Math.min(a[at].points.length, b[at].points.length);
				for (let index = 0; index < count; ++index)
					a[at].normals[index] = Scene3D.unit(
						a[at].normals[index]
							.times(weightA)
							.plus(b[at].normals[index].times(1 - weightA)),
					);
			}
		}

		/// impAddInBetweenFill: the four cornered faces between two slices, with the normals of
		/// their corners and their texture coordinates: across by the way along the slice's
		/// polygon, down from textureStart at a to textureStop at b.
		private static inBetweenFill(
			target: LitFace3D[],
			a: NormalPolyPolygon,
			b: NormalPolyPolygon,
			textureStart: number,
			textureStop: number,
			withNormals: boolean,
			withTextures: boolean,
		): void {
			const lengthOf = (polygon: NormalPolygon): number => {
				const count = polygon.points.length;
				if (count < 2) return 0;
				const edges = polygon.closed ? count : count - 1;
				let length = 0;
				for (let at = 0; at < edges; ++at)
					length += polygon.points[(at + 1) % count]
						.minus(polygon.points[at])
						.length();
				return length;
			};
			const polygons = Math.min(a.length, b.length);
			for (let at = 0; at < polygons; ++at) {
				const subA = a[at];
				const subB = b[at];
				const count = Math.min(subA.points.length, subB.points.length);
				if (!count) continue;
				const edges = subA.closed ? count : count - 1;
				const lengthA = lengthOf(subA);
				const lengthB = lengthOf(subB);
				const perLengthA = Scene3D.nearZero(lengthA) ? 1 : 1 / lengthA;
				const perLengthB = Scene3D.nearZero(lengthB) ? 1 : 1 / lengthB;
				let wayA = 0;
				let wayB = 0;
				for (let edge = 0; edge < edges; ++edge) {
					const next = (edge + 1) % count;
					const startA = wayA * perLengthA;
					wayA += subA.points[next].minus(subA.points[edge]).length();
					const endA = wayA * perLengthA;
					const startB = wayB * perLengthB;
					wayB += subB.points[next].minus(subB.points[edge]).length();
					const endB = wayB * perLengthB;
					target.push({
						face: new PolyPolygon3D([
							new Polygon3D([
								subA.points[edge],
								subB.points[edge],
								subB.points[next],
								subA.points[next],
							]),
						]),
						normals:
							withNormals ?
								[
									[
										subA.normals[edge],
										subB.normals[edge],
										subB.normals[next],
										subA.normals[next],
									],
								]
							:	null,
						textures:
							withTextures ?
								[
									[
										{ x: startA, y: textureStart },
										{ x: startB, y: textureStop },
										{ x: endB, y: textureStop },
										{ x: endA, y: textureStart },
									],
								]
							:	null,
					});
				}
			}
		}

		/*
			The faces of a bevel between a side and a lid, the side's points being those of the body
			and the lid's those of the lid. With slices, the bevel is a quarter round: the slices
			lie on it from the side to the lid, round the corner the side and the lid's plane would
			make. A point of the side and its point of the lid span their own quarter, so the rings
			of points join from one face to the next, whatever the bevel is wide at each corner. A
			normal turns from the side's to the lid's by the angle on the quarter, and the texture
			runs from the side's to the lid's. Without slices it is the one flat strip.
		*/
		private static bevelFill(
			target: LitFace3D[],
			side: NormalPolyPolygon,
			lid: NormalPolyPolygon,
			textureSide: number,
			textureLid: number,
			sideFirst: boolean,
			slices: number,
			withNormals: boolean,
			withTextures: boolean,
		): void {
			const fill = (
				from: NormalPolyPolygon,
				to: NormalPolyPolygon,
				textureFrom: number,
				textureTo: number,
			): void =>
				sideFirst ?
					Scene3D.inBetweenFill(
						target,
						from,
						to,
						textureFrom,
						textureTo,
						withNormals,
						withTextures,
					)
				:	Scene3D.inBetweenFill(
						target,
						to,
						from,
						textureTo,
						textureFrom,
						withNormals,
						withTextures,
					);
			if (slices < 2) {
				fill(side, lid, textureSide, textureLid);
				return;
			}
			// every ring, the side and the lid included, lies on the quarter rounds with their
			// normals, so the light runs on from the side over the round into the lid
			const rings: NormalPolyPolygon[] = [];
			for (let slice = 0; slice <= slices; ++slice) {
				const share = slice / slices;
				const angle = (share * Math.PI) / 2;
				rings.push(
					side.map((sidePolygon: NormalPolygon, at: number) => {
						const lidPolygon = lid[at];
						// the lid's plane, facing from the side towards the lid
						let up = Scene3D.planeNormal(lidPolygon?.points ?? []);
						const count = Math.min(
							sidePolygon.points.length,
							lidPolygon?.points.length ?? 0,
						);
						const points: Point3D[] = [];
						const normals: Point3D[] = [];
						for (let index = 0; index < count; ++index) {
							const onTheSide = sidePolygon.points[index];
							const onTheLid = lidPolygon.points[index];
							let height = onTheLid.minus(onTheSide).dot(up);
							if (height < 0) {
								up = up.times(-1);
								height = -height;
							}
							// from the corner over the side in the lid's plane to the lid
							const corner = onTheSide.plus(up.times(height));
							const inwards = onTheLid.minus(corner);
							const width = inwards.length();
							if (height > 1e-12 && width > 1e-12) {
								points.push(
									onTheSide
										.plus(inwards.times(1 - Math.cos(angle)))
										.plus(up.times(height * Math.sin(angle))),
								);
								// across the quarter round, out of it
								normals.push(
									Scene3D.unit(
										inwards
											.times((-height * Math.cos(angle)) / width)
											.plus(up.times(width * Math.sin(angle))),
									),
								);
							} else {
								points.push(onTheSide.towards(onTheLid, share));
								normals.push(
									Scene3D.turned(
										sidePolygon.normals[index],
										lidPolygon.normals[index],
										share,
									),
								);
							}
						}
						return {
							points: points,
							closed: sidePolygon.closed,
							normals: normals,
							textures: points.map(() => ({ x: 0, y: 0 })),
						};
					}),
				);
			}
			for (let slice = 0; slice < slices; ++slice)
				fill(
					rings[slice],
					rings[slice + 1],
					textureSide + ((textureLid - textureSide) * slice) / slices,
					textureSide + ((textureLid - textureSide) * (slice + 1)) / slices,
				);
		}

		/// One normal turned towards another by that share of the angle between them.
		private static turned(from: Point3D, to: Point3D, share: number): Point3D {
			const angle = Math.acos(Math.max(-1, Math.min(1, from.dot(to))));
			if (angle < 1e-6 || Math.PI - angle < 1e-6)
				return Scene3D.unit(from.towards(to, share));
			return Scene3D.unit(
				from
					.times(Math.sin((1 - share) * angle))
					.plus(to.times(Math.sin(share * angle))),
			);
		}

		/// A lid as a face, turned round where asked as basegfx flips a polygon: the first point
		/// stays first.
		private static lidFace(
			polygons: NormalPolyPolygon,
			flip: boolean,
			withNormals: boolean,
			withTextures: boolean = false,
		): LitFace3D {
			const turned = <T>(list: T[]): T[] =>
				flip && list.length > 1 ? [list[0], ...list.slice(1).reverse()] : list;
			return {
				face: new PolyPolygon3D(
					polygons.map(
						(polygon: NormalPolygon) =>
							new Polygon3D(turned(polygon.points), polygon.closed),
					),
				),
				normals:
					withNormals ?
						polygons.map((polygon: NormalPolygon) => turned(polygon.normals))
					:	null,
				textures:
					withTextures ?
						polygons.map((polygon: NormalPolygon) => turned(polygon.textures))
					:	null,
			};
		}

		/// A lid with the texture laid straight over that box, as the engine lays it.
		private static lidTextures(polygons: NormalPolyPolygon, box: Box3D): void {
			for (const polygon of polygons)
				polygon.textures = Scene3D.parallelTextures(
					polygon.points,
					polygon.textures,
					box,
					true,
					true,
				);
		}

		/// extractPlanesFromSlice of the engine, for the faces, their normals and, where asked,
		/// their object specific texture coordinates.
		private static planesFromSlices(
			slices: Slice3D[],
			createNormals: boolean,
			smoothNormals: boolean,
			smoothLids: boolean,
			closed: boolean,
			smoothNormalsMix: number,
			smoothLidsMix: number,
			createTextures: boolean = false,
			textureTransform: (texture: TexturePoint) => TexturePoint = (
				texture: TexturePoint,
			) => texture,
			bevelSlices: number = 0,
		): LitFace3D[] {
			const fill: LitFace3D[] = [];
			const edgeRounding: LitFace3D[] = [];
			const count = slices.length;
			if (!count) return fill;
			const loops = closed ? count : count - 1;
			const of = (at: number): NormalPolyPolygon =>
				Scene3D.normalPolyPolygon(slices[at].outline);

			// the texture runs down the body by the way from the middle of one slice to the
			// next; a lid takes it straight over the box of the first or the last slice
			let perHeight = 1;
			const heights: number[] = [];
			const rangeFront = Scene3D.boxOf(slices[0].outline.polygons);
			let rangeBack = Scene3D.boxOf(slices[count - 1].outline.polygons);
			if (createTextures) {
				if (rangeBack.maxZ - rangeBack.minZ > rangeBack.maxX - rangeBack.minX) {
					// the last slice is turned so its depth is bigger than its width: the
					// texture runs across its depth
					const swapped = new Box3D();
					swapped.minX = rangeBack.minZ;
					swapped.maxX = rangeBack.maxZ;
					swapped.minY = rangeBack.minY;
					swapped.maxY = rangeBack.maxY;
					swapped.minZ = rangeBack.minX;
					swapped.maxZ = rangeBack.maxX;
					rangeBack = swapped;
				}
				let middle = rangeFront.middle();
				for (let at = 0; at < loops; ++at) {
					const nextMiddle = Scene3D.boxOf(
						slices[(at + 1) % count].outline.polygons,
					).middle();
					heights.push(nextMiddle.minus(middle).length());
					middle = nextMiddle;
				}
				const height = heights.reduce(
					(sum: number, one: number) => sum + one,
					0,
				);
				if (!Scene3D.nearZero(height)) perHeight = 1 / height;
			}

			if (!loops) {
				const front = of(0);
				if (createTextures) Scene3D.lidTextures(front, rangeFront);
				if (createNormals)
					Scene3D.setNormal(
						front,
						front.length ?
							Scene3D.planeNormal(front[0].points).times(-1)
						:	new Point3D(0, 0, -1),
					);
				fill.push(Scene3D.lidFace(front, true, createNormals, createTextures));
				return fill;
			}

			let heightAt = 0;
			for (let at = 0; at < loops; ++at) {
				const sliceA = slices[at];
				const sliceB = slices[(at + 1) % count];
				if (sliceA.kind !== 'regular' || sliceB.kind !== 'regular') {
					if (createTextures) heightAt += heights[at];
					continue;
				}
				let polA = of(at);
				let polB = of((at + 1) % count);
				if (createNormals) Scene3D.inBetweenNormals(polB, polA);

				{
					const indexPrevious = (at + count - 1) % count;
					let previous = of(indexPrevious);
					let polAA = of(at);
					if (slices[indexPrevious].kind === 'front') {
						const front = of(indexPrevious);
						const slant = !Scene3D.samePoints(polAA, previous);
						if (createTextures) Scene3D.lidTextures(front, rangeFront);
						if (createNormals) {
							Scene3D.setNormal(
								front,
								front.length ?
									Scene3D.planeNormal(front[0].points).times(-1)
								:	new Point3D(0, 0, -1),
							);
							if (slant && bevelSlices > 1) {
								// the edge is round, so the side and the lid keep their own
								// normals and the slices turn from one to the other
								polAA = Scene3D.copied(polA);
								previous = Scene3D.copied(front);
							} else if (slant) {
								Scene3D.inBetweenNormals(polAA, previous);
								if (smoothNormals)
									Scene3D.mixNormals(polA, polAA, smoothNormalsMix);
								polAA = Scene3D.copied(polA);
								if (smoothLids)
									Scene3D.mixNormals(front, previous, smoothLidsMix);
								previous = Scene3D.copied(front);
							} else {
								if (smoothNormals)
									Scene3D.mixNormals(polA, front, smoothNormalsMix);
								if (smoothLids) {
									Scene3D.mixNormals(front, polA, smoothLidsMix);
									polA = Scene3D.copied(front);
								}
							}
						}
						if (slant)
							Scene3D.bevelFill(
								edgeRounding,
								polAA,
								previous,
								createTextures ? heightAt * perHeight : 0,
								createTextures ?
									(heightAt - heights[(at + loops - 1) % loops]) * perHeight
								:	0,
								true,
								bevelSlices,
								createNormals,
								createTextures,
							);
						fill.push(
							Scene3D.lidFace(front, true, createNormals, createTextures),
						);
					} else if (
						createNormals &&
						smoothNormals &&
						indexPrevious !== at + 1
					) {
						Scene3D.inBetweenNormals(polAA, previous);
						Scene3D.mixNormals(polA, polAA, 0.5);
					}
				}

				{
					const indexNext = (at + 2) % count;
					let next = of(indexNext);
					let polBB = of((at + 1) % count);
					if (slices[indexNext].kind === 'back') {
						const back = of(indexNext);
						const slant = !Scene3D.samePoints(polBB, next);
						if (createTextures) Scene3D.lidTextures(back, rangeBack);
						if (createNormals) {
							Scene3D.setNormal(
								back,
								back.length ?
									Scene3D.planeNormal(back[0].points)
								:	new Point3D(0, 0, 1),
							);
							if (slant && bevelSlices > 1) {
								// the edge is round, so the side and the lid keep their own
								// normals and the slices turn from one to the other
								polBB = Scene3D.copied(polB);
								next = Scene3D.copied(back);
							} else if (slant) {
								Scene3D.inBetweenNormals(next, polBB);
								if (smoothNormals)
									Scene3D.mixNormals(polB, polBB, smoothNormalsMix);
								polBB = Scene3D.copied(polB);
								if (smoothLids) Scene3D.mixNormals(back, next, smoothLidsMix);
								next = Scene3D.copied(back);
							} else {
								if (smoothNormals)
									Scene3D.mixNormals(polB, back, smoothNormalsMix);
								if (smoothLids) {
									Scene3D.mixNormals(back, polB, smoothLidsMix);
									polB = Scene3D.copied(back);
								}
							}
						}
						if (slant)
							Scene3D.bevelFill(
								edgeRounding,
								polBB,
								next,
								createTextures ? (heightAt + heights[at]) * perHeight : 0,
								createTextures ?
									(heightAt + heights[at] + heights[(at + 1) % loops]) *
										perHeight
								:	0,
								false,
								bevelSlices,
								createNormals,
								createTextures,
							);
						fill.push(
							Scene3D.lidFace(back, false, createNormals, createTextures),
						);
					} else if (createNormals && smoothNormals && indexNext !== at) {
						Scene3D.inBetweenNormals(next, polBB);
						Scene3D.mixNormals(polB, polBB, 0.5);
					}
				}

				Scene3D.inBetweenFill(
					edgeRounding,
					polB,
					polA,
					createTextures ? (heightAt + heights[at]) * perHeight : 0,
					createTextures ? heightAt * perHeight : 0,
					createNormals,
					createTextures,
				);
				if (createTextures) heightAt += heights[at];
			}

			// the faces between the slices take the texture as the object lays it
			if (createTextures)
				for (const one of edgeRounding)
					one.textures =
						one.textures?.map((textures: TexturePoint[]) =>
							textures.map(textureTransform),
						) ?? null;
			return fill.concat(edgeRounding);
		}

		/*
			The lines of a 3D object that has a line, in the space of its primitive. The width and
			the dashes are in twips; the engine lays both on the line after the primitive's own
			transform made it its size, and they grow with the transforms after that, so the radius
			here is the one that transform makes the width. Null for an object without a line.
		*/
		static ownLines(primitive: Primitive3D): Scene3DOwnLines | null {
			if (!primitive.line) return null;
			const look = new LineLook(primitive.line);
			let lines = Scene3D.linesOf(primitive);
			const width = look.width / Scene3D.twipsPerUnit;
			const ownTransform =
				Matrix3D.fromArray(primitive.transform) ?? Matrix3D.IDENTITY;
			const ownScale = Scene3D.scaleOf(ownTransform) || 1;
			const back = ownTransform.invert();
			if (look.isDashed() && back)
				lines = lines.flatMap((line: Polygon3D) => {
					const dashes: Polygon3D[] = [];
					line.transformed(ownTransform).applyLineDashing(
						look.dashes.map((length: number) => length / Scene3D.twipsPerUnit),
						look.dashesLength / Scene3D.twipsPerUnit,
						(dash: Polygon3D) => dashes.push(dash.transformed(back)),
					);
					return dashes;
				});
			return { lines: lines, radius: width / 2 / ownScale, look: look };
		}

		/// How much a transform makes a length grow, over all directions: the cube root of the
		/// change of a volume.
		static scaleOf(transform: Matrix3D): number {
			const at = (row: number, column: number): number =>
				transform.get(row, column);
			const volume =
				at(0, 0) * (at(1, 1) * at(2, 2) - at(1, 2) * at(2, 1)) -
				at(0, 1) * (at(1, 0) * at(2, 2) - at(1, 2) * at(2, 0)) +
				at(0, 2) * (at(1, 0) * at(2, 1) - at(1, 1) * at(2, 0));
			return Math.cbrt(Math.abs(volume));
		}

		/// The way from the space of the scene's camera onto the unit square the scene is seen
		/// on, with the depth: its projection and its step to the square. Null where it has none.
		static eyeToView(
			data: VectorPrimitivesData,
			sceneId: number,
		): Matrix3D | null {
			const view = data.objects.get(sceneId)?.scene3D;
			const projection = Matrix3D.fromArray(view?.projection);
			const toTheSquare = Matrix3D.fromArray(view?.deviceToView);
			return projection && toTheSquare ? projection.then(toTheSquare) : null;
		}

		/*
			The lines of a 3D primitive as the engine's decompositions make them: the twelve edges
			of a cube, the inner rings and the meridians of a sphere, the polygons of a polygon
			object, and for an extrusion or a body of rotation the line along each point through
			the slices (extractHorizontalLinesFromSlice) and the outline of each slice
			(extractVerticalLinesFromSlice). The reduced lines of a chart come later; until then a
			chart's object shows all of them.
		*/
		static linesOf(primitive: Primitive3D): Polygon3D[] {
			if (primitive.type === 'cube') {
				const at = (x: number, y: number, z: number) => new Point3D(x, y, z);
				return [
					new Polygon3D(
						[at(0, 0, 1), at(0, 1, 1), at(1, 1, 1), at(1, 0, 1)],
						true,
					),
					new Polygon3D(
						[at(0, 0, 0), at(0, 1, 0), at(1, 1, 0), at(1, 0, 0)],
						true,
					),
					new Polygon3D([at(0, 0, 0), at(0, 0, 1)], false),
					new Polygon3D([at(0, 1, 0), at(0, 1, 1)], false),
					new Polygon3D([at(1, 1, 0), at(1, 1, 1)], false),
					new Polygon3D([at(1, 0, 0), at(1, 0, 1)], false),
				];
			}
			if (primitive.type === 'sphere') {
				const around = Scene3D.segmentsOf(
					primitive.horizontalSegments,
					2 * Math.PI,
				);
				const down = Scene3D.segmentsOf(primitive.verticalSegments, Math.PI);
				const lines: Polygon3D[] = [];
				for (let ring = 1; ring < down; ++ring) {
					const points: Point3D[] = [];
					for (let piece = 0; piece < around; ++piece)
						points.push(Scene3D.onTheSphere(piece, around, ring, down));
					lines.push(new Polygon3D(points, true));
				}
				for (let piece = 0; piece < around; ++piece) {
					const points: Point3D[] = [];
					for (let ring = 0; ring <= down; ++ring)
						points.push(Scene3D.onTheSphere(piece, around, ring, down));
					lines.push(new Polygon3D(points, false));
				}
				return lines;
			}
			if (primitive.type === 'polyPolygon')
				return (primitive.polygons ?? []).map((polygon: Primitive3DPolygon) =>
					Polygon3D.fromFlat(polygon.points, polygon.closed),
				);
			if (primitive.type === 'extrude' || primitive.type === 'lathe') {
				const lathe = primitive.type === 'lathe';
				const slices =
					lathe ?
						Scene3D.latheSlices(primitive)
					:	Scene3D.extrudeSlices(primitive);
				const closeAlong = lathe && Scene3D.turnsAllRound(primitive);
				const lines: Polygon3D[] = [];
				const first = slices[0]?.outline.polygons ?? [];
				first.forEach((polygon: Polygon3D, at: number) => {
					for (let point = 0; point < polygon.points.length; ++point) {
						const along: Point3D[] = [];
						for (const slice of slices) {
							if (slice.outline.polygons.length !== first.length) continue;
							const same = slice.outline.polygons[at];
							if (same.points.length === polygon.points.length)
								along.push(same.points[point]);
						}
						lines.push(new Polygon3D(along, closeAlong));
					}
				});
				for (const slice of slices) lines.push(...slice.outline.polygons);
				return lines;
			}
			return [];
		}

		/// The 3D scene, sitting in no other scene, that object is or lies in. Nothing for an
		/// object that is no part of a 3D scene.
		static sceneOf(
			data: VectorPrimitivesData,
			objectId: number,
		): number | undefined {
			for (
				let at: number | undefined = objectId, guard = 0;
				at !== undefined && guard < 100;
				at = data.objects.get(at)?.parent, ++guard
			)
				if (data.objects.get(at)?.scene3D) return at;
			return undefined;
		}

		/// Whether the 3D object is seen at all: one drawn with neither a fill nor a line is not,
		/// and has no lines to show.
		private static isSeen(member: Scene3DMember): boolean {
			return !!(member.primitive.fill || member.primitive.line);
		}

		/// Whether the object is that one or lies inside it, at any depth.
		static liesIn(
			data: VectorPrimitivesData,
			objectId: number,
			holderId: number,
		): boolean {
			for (
				let at: number | undefined = objectId, guard = 0;
				at !== undefined && guard < 100;
				at = data.objects.get(at)?.parent, ++guard
			)
				if (at === holderId) return true;
			return false;
		}

		/// Hands out the faces of a primitive of a kind made here, in the space of the primitive,
		/// as the engine makes them. Nothing for any other kind.
		static forEachFace(primitive: Primitive3D, sink: Face3DSink): void {
			if (primitive.type === 'cube') Scene3D.cubeFaces(sink);
			else if (primitive.type === 'sphere')
				Scene3D.sphereFaces(primitive, sink);
			else if (primitive.type === 'polyPolygon')
				Scene3D.polyPolygonFace(primitive, sink);
			else if (primitive.type === 'extrude')
				Scene3D.facesOfTheSlices(Scene3D.extrudeSlices(primitive), false, sink);
			else if (primitive.type === 'lathe')
				Scene3D.facesOfTheSlices(
					Scene3D.latheSlices(primitive),
					Scene3D.turnsAllRound(primitive),
					sink,
				);
		}

		/// The 3D objects inside the scene, those of the scenes inside it included, each with the
		/// way of its primitive into the view. Null where the scene has no camera.
		/// The 3D objects of the scene with their mappings, the 3D transforms in turned taking the
		/// place of those the objects and the scene have.
		private static membersOf(
			data: VectorPrimitivesData,
			sceneId: number,
			turned?: Map<number, Matrix3D>,
		): Scene3DMember[] | null {
			const view = data.objects.get(sceneId)?.scene3D;
			if (!view) return null;
			const sceneTransformation =
				turned?.get(sceneId) ?? Matrix3D.fromArray(view.transformation);
			if (!sceneTransformation) return null;

			// the engine's view: the scene's own transformation, the camera, the projection and
			// the step to the unit square, in that order
			const sceneSteps = [view.orientation, view.projection, view.deviceToView];
			let sceneToView = sceneTransformation;
			for (const step of sceneSteps) {
				const next = Matrix3D.fromArray(step);
				if (!sceneToView || !next) return null;
				sceneToView = sceneToView.then(next);
			}
			if (!sceneToView) return null;

			const members: Scene3DMember[] = [];
			for (const id of data.order) {
				const object = data.objects.get(id);
				const primitive = object?.primitives3D?.[0];
				if (!object || !primitive) continue;

				// from the object up through the scenes in between to the one seen
				let toScene =
					Matrix3D.fromArray(primitive.transform) ?? Matrix3D.IDENTITY;
				let at: SlideObject | undefined = object;
				let guard = 0;
				while (at && at.id !== sceneId && guard++ < 100) {
					toScene = toScene.then(
						(at.id !== undefined && turned?.get(at.id)) ||
							Matrix3D.fromArray(at.transform3D) ||
							Matrix3D.IDENTITY,
					);
					at = at.parent ? data.objects.get(at.parent) : undefined;
				}
				if (!at) continue;

				members.push({
					id: id,
					primitive: primitive,
					toView: toScene.then(sceneToView),
					toScene: toScene.then(sceneTransformation),
					toRoot: toScene,
				});
			}
			return members;
		}

		/*
			The depth of the nearest face of the object at a point on the page, in twips, nothing
			where the point meets none. Each face is laid onto the page as one sees it and asked
			as a fill is; a plane stays a plane in the view, so the depth at the point is the one
			of the face's plane there.
		*/
		private static depthOfTheHit(
			member: Scene3DMember,
			toPage: Matrix2D,
			onTheScene: Point,
			x: number,
			y: number,
		): number | undefined {
			let nearest: number | undefined;
			Scene3D.forEachFace(member.primitive, (face: PolyPolygon3D) => {
				const seen = face.transformed(member.toView);
				const onThePage = seen.flattened().transformed(toPage);

				const box = onThePage.polygons[0].range();
				if (x < box.minX || x > box.maxX || y < box.minY || y > box.maxY)
					return true;
				if (!onThePage.isInside(x, y)) return true;

				// a face seen on its edge has no depth of its own at a point
				const normal = seen.polygons[0].normal();
				if (Math.abs(normal.z) < 1e-12) return true;
				const corner = seen.polygons[0].points[0];
				const depth =
					corner.z -
					(normal.x * (onTheScene.x - corner.x) +
						normal.y * (onTheScene.y - corner.y)) /
						normal.z;
				if (nearest === undefined || depth < nearest) nearest = depth;
				return true;
			});
			return nearest;
		}

		/*
			The lines that show the shape of one 3D object, on the page in twips, in the way that
			reads best for its kind: a body of rotation by its profile at each eighth of the turn
			and the ends of it, a sphere by a few of its rings and meridians, and any other kind
			by its silhouette and the edges where its faces meet at an angle.
		*/
		private static linesOfTheShape(
			member: Scene3DMember,
			placement: Matrix2D,
		): Polygon2D[] {
			const onThePage = (line: Polygon3D): Polygon2D =>
				line.transformed(member.toView).flattened().transformed(placement);
			if (member.primitive.type === 'lathe')
				return Scene3D.linesOfALathe(member.primitive).map(onThePage);
			if (member.primitive.type === 'sphere')
				return Scene3D.linesOfASphere(member.primitive).map(onThePage);
			return Scene3D.edgesOf(member).map(onThePage);
		}

		/*
			The lines of a body of rotation: a profile for each eighth of a full turn, as the
			engine draws the slices; where the profile is open, the rings its two ends turn,
			unless an end stays on the axis; the rings its outermost points turn, so a closed
			profile, as a torus has, shows how it goes round; and where it does not go all
			round, the outlines of its lids.
		*/
		private static linesOfALathe(primitive: Primitive3D): Polygon3D[] {
			const slices = Scene3D.latheSlices(primitive);
			const regular = slices.filter(
				(slice: Slice3D) => slice.kind === 'regular',
			);
			const lines: Polygon3D[] = [];
			for (const slice of slices)
				if (slice.kind !== 'regular') lines.push(...slice.outline.polygons);

			// a profile for each eighth of a full turn, spread evenly over the turn; one that
			// does not go all round keeps its first and its last
			const allRound = Scene3D.turnsAllRound(primitive);
			const eighths = Math.max(
				1,
				Math.round(Math.abs(primitive.rotation ?? 0) / (Math.PI / 4)),
			);
			if (allRound) {
				const profiles = Math.min(regular.length, eighths);
				for (let profile = 0; profile < profiles; ++profile)
					lines.push(
						...regular[
							Math.round((profile * regular.length) / profiles) % regular.length
						].outline.polygons,
					);
			} else if (regular.length) {
				const steps = Math.min(regular.length - 1, eighths);
				for (let profile = 0; profile <= steps; ++profile)
					lines.push(
						...regular[
							steps ? Math.round((profile * (regular.length - 1)) / steps) : 0
						].outline.polygons,
					);
			}

			const profiles = regular.length ? regular[0].outline.polygons : [];
			profiles.forEach((profile: Polygon3D, polygon: number) => {
				if (profile.closed) return;
				for (const end of [0, profile.points.length - 1]) {
					const ring = new Polygon3D(
						regular.map(
							(slice: Slice3D) => slice.outline.polygons[polygon].points[end],
						),
						allRound,
					);
					if (ring.longestEdge() > 1e-9) lines.push(ring);
				}
			});

			// the top and the bottom of each profile, and its points farthest from and nearest to
			// the axis, at most six of them in all
			const ringsAt: { polygon: number; point: number }[] = [];
			profiles.forEach((profile: Polygon3D, polygon: number) => {
				const points = profile.points;
				if (!points.length) return;
				const radius = (point: Point3D): number => Math.hypot(point.x, point.z);
				const best = (
					better: (one: Point3D, other: Point3D) => boolean,
				): number =>
					points.reduce(
						(found: number, point: Point3D, at: number) =>
							better(point, points[found]) ? at : found,
						0,
					);
				for (const point of [
					best((one: Point3D, other: Point3D) => one.y < other.y),
					best((one: Point3D, other: Point3D) => one.y > other.y),
					best((one: Point3D, other: Point3D) => radius(one) > radius(other)),
					best((one: Point3D, other: Point3D) => radius(one) < radius(other)),
				]) {
					// the ends of an open profile have their rings already
					if (!profile.closed && (point === 0 || point === points.length - 1))
						continue;
					if (
						!ringsAt.some(
							(at: { polygon: number; point: number }) =>
								at.polygon === polygon && at.point === point,
						)
					)
						ringsAt.push({ polygon: polygon, point: point });
				}
			});
			for (const at of ringsAt.slice(0, 6)) {
				const ring = new Polygon3D(
					regular.map(
						(slice: Slice3D) =>
							slice.outline.polygons[at.polygon].points[at.point],
					),
					allRound,
				);
				if (ring.longestEdge() > 1e-9) lines.push(ring);
			}
			return lines;
		}

		/// The lines of a sphere: at most eight of its meridians and the rings between at most six
		/// bands, through the points of its own faces, so they lie on what the engine draws.
		private static linesOfASphere(primitive: Primitive3D): Polygon3D[] {
			const around = Scene3D.segmentsOf(
				primitive.horizontalSegments,
				2 * Math.PI,
			);
			const down = Scene3D.segmentsOf(primitive.verticalSegments, Math.PI);
			const meridians = Math.min(around, 8);
			const bands = Math.min(down, 6);

			const lines: Polygon3D[] = [];
			for (let meridian = 0; meridian < meridians; ++meridian) {
				const piece = Math.round((meridian * around) / meridians);
				const points: Point3D[] = [];
				for (let ring = 0; ring <= down; ++ring)
					points.push(Scene3D.onTheSphere(piece, around, ring, down));
				lines.push(new Polygon3D(points, false));
			}
			for (let band = 1; band < bands; ++band) {
				const ring = Math.round((band * down) / bands);
				const points: Point3D[] = [];
				for (let piece = 0; piece < around; ++piece)
					points.push(Scene3D.onTheSphere(piece, around, ring, down));
				lines.push(new Polygon3D(points, true));
			}
			return lines;
		}

		/*
			The silhouette of one 3D object and the edges where its faces meet at an angle, in
			the space of its primitive: the edges where a face turned towards us meets one turned
			away, and those where neighbouring faces turn by more than the crease angle. An edge
			that only one face has, as on a single polygon, is taken too. Each edge is taken once,
			none is hidden by what lies in front of it, and they come joined into chains.
		*/
		private static edgesOf(member: Scene3DMember): Polygon3D[] {
			// the same corner of two faces is one point, so each edge is found once
			const pointIds = new Map<string, number>();
			const points: Point3D[] = [];
			const idOf = (point: Point3D): number => {
				const key =
					point.x.toFixed(9) +
					',' +
					point.y.toFixed(9) +
					',' +
					point.z.toFixed(9);
				let id = pointIds.get(key);
				if (id === undefined) {
					id = points.length;
					points.push(point);
					pointIds.set(key, id);
				}
				return id;
			};

			const faces: { area: number; depth: number; normal: Point3D }[] = [];
			const edges = new Map<
				number,
				{ from: number; to: number; faces: number[] }
			>();
			const pointLimit = 1 << 20;
			Scene3D.forEachFace(member.primitive, (face: PolyPolygon3D) => {
				// a face whose corners all lie on one line has no area and no edges to show
				const inTheScene = face.polygons[0].transformed(member.toScene);
				if (inTheScene.isFlat()) return true;

				// the turn of the face as we see it; which way is towards us is found below
				const seen = face.polygons[0].transformed(member.toView);
				faces.push({
					area: seen.normal().z,
					depth:
						seen.points.reduce((sum: number, one: Point3D) => sum + one.z, 0) /
						seen.points.length,
					normal: inTheScene.normal(),
				});

				const index = faces.length - 1;
				for (const polygon of face.polygons) {
					const ids = polygon.points.map(idOf);
					for (let at = 0; at < ids.length; ++at) {
						const from = ids[at];
						const to = ids[(at + 1) % ids.length];
						if (from === to) continue;
						const key = Math.min(from, to) * pointLimit + Math.max(from, to);
						const edge = edges.get(key);
						if (edge) edge.faces.push(index);
						else edges.set(key, { from: from, to: to, faces: [index] });
					}
				}
				return true;
			});
			if (!faces.length) return [];

			// the nearest face is surely turned towards us, the faces turned like it are too
			const nearest = faces.reduce((one, other) =>
				other.depth < one.depth ? other : one,
			);
			const towardsUs = (face: number): boolean =>
				faces[face].area * nearest.area > 0;
			const creaseCosine = Math.cos((Scene3D.creaseAngle * Math.PI) / 180);

			const drawn: [number, number][] = [];
			for (const edge of edges.values()) {
				let shown = edge.faces.length === 1;
				if (edge.faces.length >= 2) {
					const [one, other] = edge.faces;
					const a = faces[one].normal;
					const b = faces[other].normal;
					const lengths = a.length() * b.length();
					shown =
						towardsUs(one) !== towardsUs(other) ||
						(lengths > 0 && a.dot(b) / lengths < creaseCosine);
				}
				if (shown) drawn.push([edge.from, edge.to]);
			}

			return Scene3D.chainsOf(drawn, (point: number) => points[point]).map(
				(chain: Point3D[]) => {
					const closed =
						chain.length > 3 && chain[0] === chain[chain.length - 1];
					return new Polygon3D(closed ? chain.slice(0, -1) : chain, closed);
				},
			);
		}

		/*
			The edges joined into chains of edges that meet end to end, so a dashed line runs on
			evenly along a curve made of many short edges. At a point where several edges meet,
			a chain goes on along the one that goes on the straightest. A chain that comes back to
			where it started ends on its first point again. Each edge is given by its two points.
		*/
		private static chainsOf(
			edges: [number, number][],
			pointOf: (point: number) => Point3D,
		): Point3D[][] {
			const edgesAt = new Map<number, number[]>();
			edges.forEach(([from, to], index: number) => {
				for (const point of [from, to]) {
					const there = edgesAt.get(point);
					if (there) there.push(index);
					else edgesAt.set(point, [index]);
				}
			});
			const used = edges.map(() => false);
			const otherEnd = (index: number, point: number): number =>
				edges[index][0] === point ? edges[index][1] : edges[index][0];

			// of the edges not taken yet at a point, the one that goes on the straightest from the
			// way the chain came
			const nextAt = (point: number, from: number): number | undefined => {
				const here = pointOf(point);
				const came = here.minus(pointOf(from));
				let best: number | undefined;
				let straightest = -Infinity;
				for (const index of edgesAt.get(point) ?? []) {
					if (used[index]) continue;
					const goes = pointOf(otherEnd(index, point)).minus(here);
					const lengths = came.length() * goes.length() || 1;
					const straight = came.dot(goes) / lengths;
					if (straight > straightest) {
						straightest = straight;
						best = index;
					}
				}
				return best;
			};

			const chains: Point3D[][] = [];
			edges.forEach(([from, to], first: number) => {
				if (used[first]) return;
				used[first] = true;

				// on from the end, then back from the start, as long as edges meet there
				const ahead = [from, to];
				for (
					let index = nextAt(to, from);
					index !== undefined;
					index = nextAt(ahead[ahead.length - 1], ahead[ahead.length - 2])
				) {
					used[index] = true;
					ahead.push(otherEnd(index, ahead[ahead.length - 1]));
				}
				const behind = [to, from];
				for (
					let index = nextAt(from, to);
					index !== undefined;
					index = nextAt(behind[behind.length - 1], behind[behind.length - 2])
				) {
					used[index] = true;
					behind.push(otherEnd(index, behind[behind.length - 1]));
				}
				chains.push(behind.slice(2).reverse().concat(ahead).map(pointOf));
			});
			return chains;
		}

		/// The six faces of the unit cube, from 0 to 1, each turned as the engine makes it.
		private static cubeFaces(sink: Face3DSink): void {
			const corner = (x: number, y: number, z: number) => new Point3D(x, y, z);
			const a = corner(0, 0, 0);
			const b = corner(0, 1, 0);
			const c = corner(1, 1, 0);
			const d = corner(1, 0, 0);
			const e = corner(0, 0, 1);
			const f = corner(0, 1, 1);
			const g = corner(1, 1, 1);
			const h = corner(1, 0, 1);
			const faces = [
				[d, a, e, h],
				[b, a, d, c],
				[e, a, b, f],
				[c, g, f, b],
				[h, g, c, d],
				[f, g, h, e],
			];
			for (const face of faces)
				if (!sink(new PolyPolygon3D([new Polygon3D(face)]))) return;
		}

		/// The faces of the sphere, ring by ring from the top, each a four cornered piece, the
		/// unit sphere brought from -1 to 1 into 0 to 1, as the engine makes them.
		private static sphereFaces(primitive: Primitive3D, sink: Face3DSink): void {
			const around = Scene3D.segmentsOf(
				primitive.horizontalSegments,
				2 * Math.PI,
			);
			const down = Scene3D.segmentsOf(primitive.verticalSegments, Math.PI);
			for (let ring = 0; ring < down; ++ring)
				for (let piece = 0; piece < around; ++piece) {
					const face = new Polygon3D([
						Scene3D.onTheSphere(piece, around, ring, down),
						Scene3D.onTheSphere(piece + 1, around, ring, down),
						Scene3D.onTheSphere(piece + 1, around, ring + 1, down),
						Scene3D.onTheSphere(piece, around, ring + 1, down),
					]);
					if (!sink(new PolyPolygon3D([face]))) return;
				}
		}

		/// How many segments a sphere has over that span: as given, or one for each fifteen
		/// degrees where none is given, between 1 and 512, as the engine takes them.
		private static segmentsOf(given: number | undefined, span: number): number {
			return Math.min(
				512,
				Math.max(1, given ? given : Math.round(span / (Math.PI / 12))),
			);
		}

		/// The point of the unit sphere, brought from -1 to 1 into 0 to 1, at that piece of the
		/// way round and that ring of the way down from the top.
		private static onTheSphere(
			piece: number,
			around: number,
			ring: number,
			down: number,
		): Point3D {
			const horizontal = (2 * Math.PI * piece) / around;
			const vertical = Math.PI / 2 - (Math.PI * ring) / down;
			const cosVertical = Math.cos(vertical);
			return new Point3D(
				(cosVertical * Math.cos(horizontal) + 1) / 2,
				(Math.sin(vertical) + 1) / 2,
				(-cosVertical * Math.sin(horizontal) + 1) / 2,
			);
		}

		/// The one face of a polygon object: all its polygons together, as the engine fills them.
		private static polyPolygonFace(
			primitive: Primitive3D,
			sink: Face3DSink,
		): void {
			const face = new PolyPolygon3D(
				(primitive.polygons ?? []).map((polygon: Primitive3DPolygon) =>
					Polygon3D.fromFlat(polygon.points, polygon.closed),
				),
			);
			if (face.polygons.length && face.polygons[0].points.length >= 3)
				sink(face);
		}

		/*
			The faces of an extrusion or a body of rotation, from its slices as the engine makes
			them: between each two regular slices a four cornered face for every edge of the
			outline, a lid with its holes where a slice closes an end, the front one turned
			round, and the faces of the bevel between a lid and the slice next to it. A body
			turned all round goes on from its last slice to its first.
		*/
		private static facesOfTheSlices(
			slices: Slice3D[],
			allRound: boolean,
			sink: Face3DSink,
		): void {
			const count = slices.length;
			if (!count) return;

			const pairs = allRound ? count : count - 1;
			if (!pairs) {
				sink(slices[0].outline.reversed());
				return;
			}

			for (let at = 0; at < pairs; ++at) {
				const one = slices[at];
				const other = slices[(at + 1) % count];
				if (one.kind !== 'regular' || other.kind !== 'regular') continue;

				const before = slices[(at + count - 1) % count];
				if (before.kind === 'front') {
					if (
						!one.outline.equals(before.outline, 1e-9) &&
						!Scene3D.sides(one, before, sink)
					)
						return;
					if (!sink(before.outline.reversed())) return;
				}

				const after = slices[(at + 2) % count];
				if (after.kind === 'back') {
					if (
						!other.outline.equals(after.outline, 1e-9) &&
						!Scene3D.sides(after, other, sink)
					)
						return;
					if (!sink(after.outline)) return;
				}

				if (!Scene3D.sides(other, one, sink)) return;
			}
		}

		/// The four cornered faces between two slices, one for each edge of their polygons.
		/// Answers whether the walk goes on.
		private static sides(
			one: Slice3D,
			other: Slice3D,
			sink: Face3DSink,
		): boolean {
			const polygons = Math.min(
				one.outline.polygons.length,
				other.outline.polygons.length,
			);
			for (let polygon = 0; polygon < polygons; ++polygon) {
				const a = one.outline.polygons[polygon];
				const b = other.outline.polygons[polygon];
				const points = Math.min(a.points.length, b.points.length);
				if (!points) continue;
				const edges = a.closed ? points : points - 1;
				for (let edge = 0; edge < edges; ++edge) {
					const next = (edge + 1) % points;
					const face = new Polygon3D([
						a.points[edge],
						b.points[edge],
						b.points[next],
						a.points[next],
					]);
					if (!sink(new PolyPolygon3D([face]))) return false;
				}
			}
			return true;
		}

		/// The slices of an extrusion: the outline at the front and at the back of its depth,
		/// and a lid at each end that is closed.
		private static extrudeSlices(primitive: Primitive3D): Slice3D[] {
			const source = Scene3D.outlineOf2D(primitive);
			const depth = primitive.depth ?? 0;
			if (Math.abs(depth) < 1e-12)
				return [Scene3D.slice(source, Matrix3D.IDENTITY, 'regular')];

			const diagonal = primitive.diagonal ?? 0;
			const characters = primitive.characterMode === true;
			let front = source;
			let back = source;
			let frontDepth = depth;
			let backDepth = 0;
			const backScale = Scene3D.backScaleOf(primitive);
			if (backScale !== 1) front = front.scaledOnTheCenter(backScale);

			const slices: Slice3D[] = [];
			if (primitive.closeFront) {
				const offset = depth * diagonal * 0.5;
				frontDepth = depth - offset;
				const lid = Scene3D.withTheBevel(front, offset, characters);
				front = lid.body;
				slices.push(
					Scene3D.slice(lid.lid, Matrix3D.translation(0, 0, depth), 'front'),
				);
			}

			let backLid: PolyPolygon2D | undefined;
			if (primitive.closeBack) {
				const offset = depth * diagonal * 0.5;
				backDepth = offset;
				const lid = Scene3D.withTheBevel(back, offset, characters);
				back = lid.body;
				backLid = lid.lid;
			}

			slices.push(
				Scene3D.slice(front, Matrix3D.translation(0, 0, frontDepth), 'regular'),
			);
			slices.push(
				Scene3D.slice(back, Matrix3D.translation(0, 0, backDepth), 'regular'),
			);
			if (backLid)
				slices.push(Scene3D.slice(backLid, Matrix3D.IDENTITY, 'back'));
			return slices;
		}

		/// The slices of a body of rotation: the outline turned about the y axis in its steps,
		/// and a lid at each end that is closed, where it does not go all round.
		private static latheSlices(primitive: Primitive3D): Slice3D[] {
			const source = Scene3D.outlineOf2D(primitive);
			const rotation = primitive.rotation ?? 0;
			const steps = primitive.horizontalSegments ?? 0;
			if (Math.abs(rotation) < 1e-12 || !steps)
				return [Scene3D.slice(source, Matrix3D.IDENTITY, 'regular')];

			const backScale = Scene3D.backScaleOf(primitive);
			const allRound = Scene3D.turnsAllRound(primitive);
			const closeFront = primitive.closeFront === true && !allRound;
			const closeBack = primitive.closeBack === true && !allRound;
			const diagonal = primitive.diagonal ?? 0;
			const characters = primitive.characterMode === true;
			let front = source;
			let back = source;
			if (backScale !== 1) back = back.scaledOnTheCenter(backScale);

			const slices: Slice3D[] = [];
			let backLid: Slice3D | undefined;
			if (closeFront || closeBack) {
				// the bevel is a twelfth of the way the middle of the outline goes round
				const box = front.range();
				const offset = (((box.maxX + box.minX) * rotation) / 2 / 12) * diagonal;
				if (closeFront) {
					const lid = Scene3D.withTheBevel(front, offset, characters);
					front = lid.body;
					slices.push(
						Scene3D.slice(lid.lid, Matrix3D.translation(0, 0, offset), 'front'),
					);
				}
				if (closeBack) {
					const lid = Scene3D.withTheBevel(back, offset, characters);
					back = lid.body;
					backLid = Scene3D.slice(
						lid.lid,
						Matrix3D.translation(0, 0, -offset).then(
							Matrix3D.turnAboutY(rotation),
						),
						'back',
					);
				}
			}

			if (!allRound)
				slices.push(Scene3D.slice(front, Matrix3D.IDENTITY, 'regular'));
			for (let step = 1; step <= steps; ++step) {
				const share = step / steps;
				slices.push(
					Scene3D.slice(
						backScale !== 1 ? front.interpolated(back, share) : front,
						Matrix3D.turnAboutY(rotation * share),
						'regular',
					),
				);
			}
			if (backLid) slices.push(backLid);
			return slices;
		}

		/// Whether the body of rotation goes all round with no back scale, so its last slice
		/// meets its first.
		private static turnsAllRound(primitive: Primitive3D): boolean {
			return (
				Scene3D.backScaleOf(primitive) === 1 &&
				!!primitive.horizontalSegments &&
				Math.abs((primitive.rotation ?? 0) - 2 * Math.PI) < 1e-9
			);
		}

		/// The scale of the back against the front, one where they are alike; a scale of
		/// nothing is a very small one, as the engine takes it.
		private static backScaleOf(primitive: Primitive3D): number {
			const scale = primitive.backScale ?? 1;
			if (Math.abs(scale - 1) < 1e-9) return 1;
			return Math.abs(scale) < 1e-12 ? 0.000001 : scale;
		}

		/// The 2D outline an extrusion or a body of rotation is made from, as the engine prepared
		/// it.
		private static outlineOf2D(primitive: Primitive3D): PolyPolygon2D {
			return new PolyPolygon2D(
				(primitive.outline ?? []).map((polygon) =>
					Polygon2D.fromFlat(polygon.points, polygon.closed),
				),
			);
		}

		private static slice(
			outline: PolyPolygon2D,
			place: Matrix3D,
			kind: 'front' | 'regular' | 'back',
		): Slice3D {
			return { kind: kind, outline: outline.inSpace(place) };
		}

		/*
			The lid of an end with a bevel of that width, and the outline the body goes on with
			there. As the engine does it, the lid is the outline grown inwards; with letters the
			outline grows outwards instead and both are scaled back to its old size, so a thin
			letter does not cross itself.
		*/
		private static withTheBevel(
			outline: PolyPolygon2D,
			width: number,
			characters: boolean,
		): { body: PolyPolygon2D; lid: PolyPolygon2D } {
			if (width <= 0 || Math.abs(width) < 1e-12)
				return { body: outline, lid: outline };
			if (!characters)
				return { body: outline, lid: outline.grownInNormalDirection(-width) };

			const box = outline.range();
			const grown = outline.grownInNormalDirection(width);
			const grownBox = grown.range();
			const scaleX =
				Math.abs(grownBox.width) < 1e-12 ? 1 : box.width / grownBox.width;
			const scaleY =
				Math.abs(grownBox.height) < 1e-12 ? 1 : box.height / grownBox.height;
			const back = Matrix2D.IDENTITY.translate(-grownBox.minX, -grownBox.minY)
				.scale(scaleX, scaleY)
				.translate(box.minX, box.minY);
			return { body: grown.transformed(back), lid: outline.transformed(back) };
		}
	}
}
