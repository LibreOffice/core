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
	/// A point of a polygon to triangulate: where it is, and its number among all the points.
	interface TriangulatorPoint {
		x: number;
		y: number;
		index: number;
	}

	/// An edge, always running down, or to the right where it lies flat.
	class TriangulatorEdge {
		public start: TriangulatorPoint;
		public end: TriangulatorPoint;
		public readonly angle: number;
		public next: TriangulatorEdge | null = null;

		constructor(from: TriangulatorPoint, to: TriangulatorPoint) {
			const swap =
				Triangulator.same(from.y, to.y) ? from.x > to.x : from.y > to.y;
			this.start = swap ? to : from;
			this.end = swap ? from : to;
			this.angle = Math.atan2(
				this.end.y - this.start.y,
				this.end.x - this.start.x,
			);
		}

		/// Sorted by the start from the top, then from the left, then the ones leaving a
		/// start from left to right.
		public before(other: TriangulatorEdge): boolean {
			if (Triangulator.same(this.start.y, other.start.y)) {
				if (Triangulator.same(this.start.x, other.start.x))
					return this.angle > other.angle;
				return this.start.x < other.start.x;
			}
			return this.start.y < other.start.y;
		}

		public equals(other: TriangulatorEdge): boolean {
			return (
				Triangulator.samePoint(this.start, other.start) &&
				Triangulator.samePoint(this.end, other.end)
			);
		}
	}

	/// A point added where two edges cross: on the edge from the point numbered first to the
	/// one numbered second, at that part of its length.
	export interface TriangulatorCrossing {
		first: number;
		second: number;
		along: number;
	}

	/*
		Cuts a set of polygons into triangles, filled as the drawing engine fills them: a polygon
		inside another one is a hole, and where polygons overlap, what two of them cover is left
		out, as with the even-odd rule. It is the sweep the engine's basegfx triangulator does: the
		edges sorted from the top, the two leaving the topmost point make a triangle with the
		edge that closes it, unless a point lies inside, which splits it. A point is added only
		where two edges cross, numbered after the points given; every other corner of a triangle
		is a point given, named by its number.
	*/
	export class Triangulator {
		private list: TriangulatorEdge | null = null;
		private readonly triangles: number[] = [];

		/// The triangles of the polygons, three numbers of points each, the points counted
		/// through all polygons one after the other. The points added where edges cross go into
		/// crossings, the first of them numbered right after the points given.
		static triangulate(
			polygons: { x: number; y: number }[][],
			crossings: TriangulatorCrossing[] = [],
		): number[] {
			let points: TriangulatorPoint[][] = [];
			let index = 0;
			for (const polygon of polygons)
				points.push(
					polygon.map((point: { x: number; y: number }) => ({
						x: point.x,
						y: point.y,
						index: index++,
					})),
				);

			// a single convex polygon is a fan from its first point
			if (points.length === 1 && Triangulator.isConvex(points[0]))
				return Triangulator.fan(points[0]);

			points = Triangulator.splitWhereTheyCross(points, index, crossings);
			return new Triangulator(points).triangles;
		}

		/*
			The polygons with a point put in on both edges wherever two edges cross inside of
			them, one point shared by the two, numbered from the given number on. The sweep
			takes edges that meet only at their ends.
		*/
		private static splitWhereTheyCross(
			polygons: TriangulatorPoint[][],
			firstIndex: number,
			crossings: TriangulatorCrossing[],
		): TriangulatorPoint[][] {
			type Edge = {
				from: TriangulatorPoint;
				to: TriangulatorPoint;
				on: { along: number; point: TriangulatorPoint }[];
			};
			const edges: Edge[][] = polygons.map((polygon: TriangulatorPoint[]) =>
				polygon.map((point: TriangulatorPoint, at: number) => ({
					from: point,
					to: polygon[(at + 1) % polygon.length],
					on: [],
				})),
			);
			const all = edges.flat();
			let index = firstIndex;
			for (let one = 0; one < all.length; ++one)
				for (let other = one + 1; other < all.length; ++other) {
					const a = all[one];
					const b = all[other];
					const ax = a.to.x - a.from.x;
					const ay = a.to.y - a.from.y;
					const bx = b.to.x - b.from.x;
					const by = b.to.y - b.from.y;
					const across = ax * by - ay * bx;
					if (Math.abs(across) < 1e-12) continue;
					const dx = b.from.x - a.from.x;
					const dy = b.from.y - a.from.y;
					const alongA = (dx * by - dy * bx) / across;
					const alongB = (dx * ay - dy * ax) / across;
					// only a crossing inside both edges, not where they meet at an end
					const inside = (along: number): boolean =>
						along > 1e-9 && along < 1 - 1e-9;
					if (!inside(alongA) || !inside(alongB)) continue;
					const point = {
						x: a.from.x + alongA * ax,
						y: a.from.y + alongA * ay,
						index: index++,
					};
					a.on.push({ along: alongA, point: point });
					b.on.push({ along: alongB, point: point });
					crossings.push({
						first: a.from.index,
						second: a.to.index,
						along: alongA,
					});
				}
			if (index === firstIndex) return polygons;

			return edges.map((polygon: Edge[]) =>
				polygon.flatMap((edge: Edge) => [
					edge.from,
					...edge.on.sort((p, q) => p.along - q.along).map((on) => on.point),
				]),
			);
		}

		static same(a: number, b: number): boolean {
			return Math.abs(a - b) <= 1e-9 * Math.max(1, Math.abs(a), Math.abs(b));
		}

		static samePoint(a: TriangulatorPoint, b: TriangulatorPoint): boolean {
			return Triangulator.same(a.x, b.x) && Triangulator.same(a.y, b.y);
		}

		private static cross(
			a: TriangulatorPoint,
			b: TriangulatorPoint,
			c: TriangulatorPoint,
		): number {
			return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
		}

		private static isConvex(polygon: TriangulatorPoint[]): boolean {
			const count = polygon.length;
			if (count < 3) return false;
			let sign = 0;
			for (let at = 0; at < count; ++at) {
				const turn = Triangulator.cross(
					polygon[at],
					polygon[(at + 1) % count],
					polygon[(at + 2) % count],
				);
				if (Math.abs(turn) < 1e-12) continue;
				if (sign === 0) sign = Math.sign(turn);
				else if (Math.sign(turn) !== sign) return false;
			}
			return sign !== 0;
		}

		private static fan(polygon: TriangulatorPoint[]): number[] {
			const triangles: number[] = [];
			for (let at = 1; at + 1 < polygon.length; ++at)
				triangles.push(
					polygon[0].index,
					polygon[at].index,
					polygon[at + 1].index,
				);
			return triangles;
		}

		private constructor(polygons: TriangulatorPoint[][]) {
			const edges: TriangulatorEdge[] = [];
			for (const polygon of polygons) {
				if (polygon.length < 3) continue;
				let previous = polygon[polygon.length - 1];
				for (const point of polygon) {
					if (!Triangulator.samePoint(previous, point))
						edges.push(new TriangulatorEdge(previous, point));
					previous = point;
				}
			}
			edges.sort((a: TriangulatorEdge, b: TriangulatorEdge) =>
				a.before(b) ? -1
				: b.before(a) ? 1
				: 0,
			);
			for (let at = edges.length - 1; at >= 0; --at) {
				edges[at].next = this.list;
				this.list = edges[at];
			}

			this.sweep();
		}

		private sweep(): void {
			while (this.list) {
				const edgeA = this.list;
				const edgeB = edgeA.next;
				if (!edgeB || !Triangulator.samePoint(edgeB.start, edgeA.start)) {
					// only one edge leaves this point
					this.list = edgeA.next;
					continue;
				}

				if (Triangulator.samePoint(edgeA.end, edgeB.end)) {
					// the two edges are one, a triangle without area
					this.list = edgeB.next;
					continue;
				}

				if (
					Math.abs(Triangulator.cross(edgeA.start, edgeA.end, edgeB.end)) <
					1e-12
				) {
					// the two run along one line: no triangle, only the closing edge
					this.list = edgeB.next;
					this.closingEdge(edgeA.end, edgeB.end);
					continue;
				}

				if (this.noPointInside(edgeA, edgeB)) {
					this.list = edgeB.next;
					this.triangles.push(
						edgeA.start.index,
						edgeB.end.index,
						edgeA.end.index,
					);
					this.closingEdge(edgeA.end, edgeB.end);
				}
			}
		}

		/// Whether no other point lies in the triangle of the two edges; one that does splits
		/// the triangle by two edges to it, and the sweep goes on from there.
		private noPointInside(
			edgeA: TriangulatorEdge,
			edgeB: TriangulatorEdge,
		): boolean {
			const maxY = Math.max(edgeA.start.y, edgeA.end.y, edgeB.end.y);
			const minX = Math.min(edgeA.start.x, edgeA.end.x, edgeB.end.x);
			const maxX = Math.max(edgeA.start.x, edgeA.end.x, edgeB.end.x);
			const minY = Math.min(edgeA.start.y, edgeA.end.y, edgeB.end.y);
			const inBox = (point: TriangulatorPoint): boolean =>
				point.x >= minX &&
				point.x <= maxX &&
				point.y >= minY &&
				point.y <= maxY;

			for (const ofTheEnd of [false, true])
				for (
					let test: TriangulatorEdge | null = edgeB.next;
					test;
					test = test.next
				) {
					// the edges are sorted, none further down can reach the triangle
					if (maxY < test.start.y) break;
					const point = ofTheEnd ? test.end : test.start;
					if (Triangulator.samePoint(point, edgeA.start)) continue;
					if (inBox(point) && !this.keeps(edgeA, edgeB, point)) return false;
				}
			return true;
		}

		/// Whether the triangle can stay as it is for that point: true where the point lies
		/// outside or is a corner of it; false where it lies inside, after splitting it there.
		private keeps(
			edgeA: TriangulatorEdge,
			edgeB: TriangulatorEdge,
			point: TriangulatorPoint,
		): boolean {
			if (!Triangulator.isInTriangle(edgeA.start, edgeA.end, edgeB.end, point))
				return true;
			if (
				Triangulator.samePoint(point, edgeA.end) ||
				Triangulator.samePoint(point, edgeB.end)
			)
				return true;

			const toThePoint = new TriangulatorEdge(edgeA.start, point);
			const again = new TriangulatorEdge(edgeA.start, point);
			toThePoint.next = again;
			again.next = edgeA.next;
			edgeA.next = toThePoint;
			return false;
		}

		/// Whether the point lies in the triangle or on its border.
		private static isInTriangle(
			a: TriangulatorPoint,
			b: TriangulatorPoint,
			c: TriangulatorPoint,
			point: TriangulatorPoint,
		): boolean {
			const ab = Triangulator.cross(a, b, point);
			const bc = Triangulator.cross(b, c, point);
			const ca = Triangulator.cross(c, a, point);
			return (ab >= 0 && bc >= 0 && ca >= 0) || (ab <= 0 && bc <= 0 && ca <= 0);
		}

		/// The edge that closes a triangle: taken out where it is there already, else put in
		/// its place in the sorted list.
		private closingEdge(from: TriangulatorPoint, to: TriangulatorPoint): void {
			const closing = new TriangulatorEdge(from, to);
			let current = this.list;
			let previous: TriangulatorEdge | null = null;
			while (
				current &&
				current.start.y <= closing.start.y &&
				!current.equals(closing)
			) {
				previous = current;
				current = current.next;
			}

			if (current && current.equals(closing)) {
				if (previous) previous.next = current.next;
				else this.list = current.next;
				return;
			}

			current = this.list;
			previous = null;
			while (current && current.before(closing)) {
				previous = current;
				current = current.next;
			}
			if (previous) {
				closing.next = previous.next;
				previous.next = closing;
			} else {
				closing.next = this.list;
				this.list = closing;
			}
		}
	}
}
