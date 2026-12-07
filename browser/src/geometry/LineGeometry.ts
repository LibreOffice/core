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
	/// The geometry of fat lines and their ends, as basegfx's b2dlinegeometry builds it.
	export namespace LineGeometry {
		/// the circle segments per quarter, as in basegfx
		const stepsPerQuarter = 3;

		/// a half circle of radius one from (1, 0) through (0, 1) to (-1, 0), in curves
		function halfUnitCircle(): CurvePolygon2D {
			const kappa = (4 / 3) * Math.tan(Math.PI / 2 / stepsPerQuarter / 4);
			const rotate = FloatTools.scaleRotateMove(
				1,
				1,
				Math.PI / 2 / stepsPerQuarter,
				0,
				0,
			);
			let point = new Point(1, 0);
			let forward = new Point(1, kappa);
			let backward = new Point(1, -kappa);
			const circle = new CurvePolygon2D();
			circle.append(point);
			for (let at = 0; at < stepsPerQuarter * 2; ++at) {
				point = rotate.apply(point.x, point.y);
				backward = rotate.apply(backward.x, backward.y);
				circle.appendBezierSegment(forward, backward, point);
				forward = rotate.apply(forward.x, forward.y);
			}
			return circle;
		}

		/// a whole circle in curves, starting at the point right of the center
		function circle(center: Point, radius: number): CurvePolygon2D {
			const kappa = (4 / 3) * Math.tan(Math.PI / 2 / stepsPerQuarter / 4);
			const rotate = FloatTools.scaleRotateMove(
				1,
				1,
				Math.PI / 2 / stepsPerQuarter,
				0,
				0,
			);
			let point = new Point(1, 0);
			let forward = new Point(1, kappa);
			let backward = new Point(1, -kappa);
			const result = new CurvePolygon2D();
			result.append(point);
			for (let at = 0; at < stepsPerQuarter * 4; ++at) {
				point = rotate.apply(point.x, point.y);
				backward = rotate.apply(backward.x, backward.y);
				result.appendBezierSegment(forward, backward, point);
				forward = rotate.apply(forward.x, forward.y);
			}
			result.closed = true;
			result.removeDoublePoints();
			result.transform(new Matrix2D(radius, 0, 0, radius, center.x, center.y));
			return result;
		}

		/// Whether the point lies inside the edge, not on its ends, and the share along it there.
		function pointOnEdge(
			point: Point,
			start: Point,
			delta: Point,
		): number | undefined {
			const inside = (value: number): boolean =>
				FloatTools.more(value, 0) && FloatTools.less(value, 1);
			const zeroX = FloatTools.equalZero(delta.x);
			const zeroY = FloatTools.equalZero(delta.y);
			if (zeroX && zeroY) return undefined;
			if (zeroX) {
				if (!FloatTools.equal(point.x, start.x)) return undefined;
				const value = (point.y - start.y) / delta.y;
				return inside(value) ? value : undefined;
			}
			if (zeroY) {
				if (!FloatTools.equal(point.y, start.y)) return undefined;
				const value = (point.x - start.x) / delta.x;
				return inside(value) ? value : undefined;
			}
			const alongX = (point.x - start.x) / delta.x;
			const alongY = (point.y - start.y) / delta.y;
			if (!FloatTools.equal(alongX, alongY)) return undefined;
			const value = (alongX + alongY) / 2;
			return inside(value) ? value : undefined;
		}

		/*
			Where two edges, each a start and a delta, meet, as basegfx's findCut does with all
			its tests on: shared ends first, then an end on the other edge, then a crossing
			inside both. The share along the first edge, or undefined where they do not meet.
		*/
		function findCut(
			start1: Point,
			delta1: Point,
			start2: Point,
			delta2: Point,
		): number | undefined {
			const same = (a: Point, b: Point): boolean =>
				FloatTools.equal(a.x, b.x) && FloatTools.equal(a.y, b.y);
			const end1 = new Point(start1.x + delta1.x, start1.y + delta1.y);
			const end2 = new Point(start2.x + delta2.x, start2.y + delta2.y);
			if (same(start1, start2)) return 0;
			if (same(end1, end2)) return 1;
			if (same(start1, end2)) return 0;
			if (same(start2, end1)) return 1;

			// an end of one on the other: the share along the first one where it is found there
			if (pointOnEdge(start1, start2, delta2) !== undefined) return 0;
			const start2OnFirst = pointOnEdge(start2, start1, delta1);
			if (start2OnFirst !== undefined) return start2OnFirst;
			if (pointOnEdge(end1, start2, delta2) !== undefined) return 0;
			const end2OnFirst = pointOnEdge(end2, start1, delta1);
			if (end2OnFirst !== undefined) return end2OnFirst;

			const across = delta1.x * delta2.y - delta1.y * delta2.x;
			if (FloatTools.equalZero(across)) return undefined;
			const cut1 =
				(delta2.y * (start2.x - start1.x) + delta2.x * (start1.y - start2.y)) /
				across;
			if (
				!FloatTools.more(cut1, 0) ||
				!FloatTools.less(cut1, 1) ||
				(FloatTools.equalZero(delta2.x) && FloatTools.equalZero(delta2.y))
			)
				return undefined;
			const cut2 =
				Math.abs(delta2.x) > Math.abs(delta2.y) ?
					(start1.x + cut1 * delta1.x - start2.x) / delta2.x
				:	(start1.y + cut1 * delta1.y - start2.y) / delta2.y;
			return FloatTools.more(cut2, 0) && FloatTools.less(cut2, 1) ?
					cut1
				:	undefined;
		}

		const plus = (a: Point, b: Point): Point => new Point(a.x + b.x, a.y + b.y);
		const minus = (a: Point, b: Point): Point =>
			new Point(a.x - b.x, a.y - b.y);
		const times = (a: Point, factor: number): Point =>
			new Point(a.x * factor, a.y * factor);
		const perpendicular = (a: Point): Point => new Point(-a.y, a.x);

		/*
			The area one edge of a line covers at that half width, with a round or square cap at
			either end where asked for. A curve gets its outline moved out to both sides, as
			curves again; where the moved ends of one side cross, that side is cut there.
		*/
		export function areaOfEdge(
			edge: CubicBezier,
			halfWidth: number,
			startRound: boolean,
			endRound: boolean,
			startSquare: boolean,
			endSquare: boolean,
		): CurvePolygon2D {
			const area = new CurvePolygon2D();
			if (edge.isBezier()) {
				const edgeLength = FloatTools.lengthOf(
					edge.end.x - edge.start.x,
					edge.end.y - edge.start.y,
				);
				const edgeLengthIsZero = FloatTools.equalZero(edgeLength);
				const tangentA = edge.tangent(0);
				const tangentB = edge.tangent(1);
				const normalA = FloatTools.normalized(tangentA.x, tangentA.y);
				const normalB = FloatTools.normalized(tangentB.x, tangentB.y);
				const perpendicularA = perpendicular(normalA);
				const perpendicularB = perpendicular(normalB);

				const perpendStartA = times(perpendicularA, -halfWidth);
				const perpendEndA = times(perpendicularB, -halfWidth);
				const cutA = findCut(edge.start, perpendStartA, edge.end, perpendEndA);
				const perpendStartB = times(perpendicularA, halfWidth);
				const perpendEndB = times(perpendicularB, halfWidth);
				const cutB = findCut(edge.end, perpendEndB, edge.start, perpendStartB);

				const moved = (
					start: Point,
					end: Point,
					controlNext: Point,
					controlPrevious: Point,
				): void => {
					const scale =
						edgeLengthIsZero ? 1 : (
							FloatTools.lengthOf(end.x - start.x, end.y - start.y) / edgeLength
						);
					area.append(start);
					area.appendBezierSegment(
						plus(start, times(controlNext, scale)),
						plus(end, times(controlPrevious, scale)),
						end,
					);
				};

				if (startRound) {
					const cap = halfUnitCircle();
					cap.transform(
						FloatTools.scaleRotateMove(
							halfWidth,
							halfWidth,
							Math.atan2(normalA.y, normalA.x) + Math.PI / 2,
							edge.start.x,
							edge.start.y,
						),
					);
					area.appendPolygon(cap);
				} else if (startSquare) {
					const start = minus(edge.start, times(normalA, halfWidth));
					if (cutB !== undefined) area.append(plus(edge.start, perpendStartB));
					area.append(plus(start, perpendStartB));
					area.append(plus(start, perpendStartA));
					if (cutA !== undefined) area.append(plus(edge.start, perpendStartA));
				} else area.append(edge.start);

				if (cutA !== undefined)
					area.append(plus(edge.start, times(perpendStartA, cutA)));
				else
					moved(
						plus(edge.start, perpendStartA),
						plus(edge.end, perpendEndA),
						minus(edge.controlA, edge.start),
						minus(edge.controlB, edge.end),
					);

				if (endRound) {
					const cap = halfUnitCircle();
					cap.transform(
						FloatTools.scaleRotateMove(
							halfWidth,
							halfWidth,
							Math.atan2(normalB.y, normalB.x) - Math.PI / 2,
							edge.end.x,
							edge.end.y,
						),
					);
					area.appendPolygon(cap);
				} else if (endSquare) {
					const end = plus(edge.end, times(normalB, halfWidth));
					if (cutA !== undefined) area.append(plus(edge.end, perpendEndA));
					area.append(plus(end, perpendEndA));
					area.append(plus(end, perpendEndB));
					if (cutB !== undefined) area.append(plus(edge.end, perpendEndB));
				} else area.append(edge.end);

				if (cutB !== undefined)
					area.append(plus(edge.end, times(perpendEndB, cutB)));
				else
					moved(
						plus(edge.end, perpendEndB),
						plus(edge.start, perpendStartB),
						minus(edge.controlB, edge.end),
						minus(edge.controlA, edge.start),
					);

				area.closed = true;
				if (startRound || endRound) area.removeDoublePoints();
				// A curve so tight that a side is cut and that has caps on both ends crosses
				// itself. The engine makes that one outline; it is left as it is here, as it is
				// only a single edge with a cap on both ends and a turn of more than a right
				// angle, which the splitting at the extremes before makes about impossible.
				return area;
			}

			const tangent = FloatTools.withLength(
				edge.end.x - edge.start.x,
				edge.end.y - edge.start.y,
				halfWidth,
			);
			const angle = Math.atan2(tangent.y, tangent.x);
			const across = perpendicular(tangent);
			if (startRound) {
				const cap = halfUnitCircle();
				cap.transform(
					FloatTools.scaleRotateMove(
						halfWidth,
						halfWidth,
						angle + Math.PI / 2,
						edge.start.x,
						edge.start.y,
					),
				);
				area.appendPolygon(cap);
			} else if (startSquare) {
				const start = minus(edge.start, tangent);
				area.append(plus(start, across));
				area.append(minus(start, across));
			} else {
				area.append(plus(edge.start, across));
				// the point in between is kept, as the engine keeps it
				area.append(edge.start);
				area.append(minus(edge.start, across));
			}

			if (endRound) {
				const cap = halfUnitCircle();
				cap.transform(
					FloatTools.scaleRotateMove(
						halfWidth,
						halfWidth,
						angle - Math.PI / 2,
						edge.end.x,
						edge.end.y,
					),
				);
				area.appendPolygon(cap);
			} else if (endSquare) {
				const end = plus(edge.end, tangent);
				area.append(minus(end, across));
				area.append(plus(end, across));
			} else {
				area.append(minus(edge.end, across));
				area.append(edge.end);
				area.append(plus(edge.end, across));
			}
			area.closed = true;
			return area;
		}

		/*
			The area a line of that half width covers where its edges meet with no join: each
			edge an area of its own, the curves first split until they are simple, and a cap on
			the two ends of an open line where the cap is not butt. A single point gives a circle.
		*/
		export function areaWithoutJoins(
			line: CurvePolygon2D,
			halfWidth: number,
			cap: 'butt' | 'round' | 'square',
		): CurvePolygon2D[] {
			const maximumAngle = (12.5 * Math.PI) / 180;
			const maximumShare = 0.4;
			const candidate = line.clone();
			candidate.removeDoublePoints();
			const simple = candidate.subdivideToSimple(
				Math.cos(maximumAngle) * Math.cos(maximumAngle),
				maximumShare * maximumShare,
			);
			const count = simple.count();
			if (!count) return [line.clone()];

			const edgeCount = simple.edgeCount();
			if (!edgeCount) return [circle(simple.point(0), halfWidth)];

			const withCap = !simple.closed && cap !== 'butt';
			const areas: CurvePolygon2D[] = [];
			for (let at = 0; at < edgeCount; ++at) {
				const first = at === 0;
				const last = at + 1 === edgeCount;
				areas.push(
					areaOfEdge(
						simple.edge(at),
						halfWidth,
						withCap && first && cap === 'round',
						withCap && last && cap === 'round',
						withCap && first && cap === 'square',
						withCap && last && cap === 'square',
					),
				);
			}
			return areas;
		}

		/*
			Puts a line start or end, made ready at the origin as the engine sends it, on the
			start or the end of the line: turned along the way from the point that lies the
			consumed length into the line to the end, and moved to that end.
		*/
		export function placeLineStartEnd(
			atOrigin: CurvePolygon2D[],
			line: CurvePolygon2D,
			atStart: boolean,
			consumed: number,
			lineLength: number,
		): CurvePolygon2D[] {
			if (line.count() <= 1) return [];
			const head = line.point(atStart ? 0 : line.count() - 1);
			const tail = line.positionAbsolute(
				atStart ? consumed : lineLength - consumed,
				lineLength,
			);
			const rotation =
				Math.atan2(head.y - tail.y, head.x - tail.x) + Math.PI / 2;
			const placement = FloatTools.scaleRotateMove(
				1,
				1,
				rotation,
				head.x,
				head.y,
			);
			return atOrigin.map((polygon: CurvePolygon2D) => {
				const placed = polygon.clone();
				placed.transform(placement);
				return placed;
			});
		}
	}
}
