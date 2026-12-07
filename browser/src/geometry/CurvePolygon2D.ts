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
	/*
		A polygon in 2D whose edges may be curves, as the drawing layer's B2DPolygon: each point
		has a control vector to the curve before it and one to the curve after it, both zero on
		a straight edge. Unlike Polygon2D it is built up and changed in place, the way the
		engine's code builds its polygons, so a port of that code reads like the original.
	*/
	export class CurvePolygon2D {
		private readonly points: Point[] = [];
		/// the vector from each point to its control point towards the point before
		private readonly previousVectors: Point[] = [];
		/// the vector from each point to its control point towards the point after
		private readonly nextVectors: Point[] = [];
		closed = false;

		/// From the points of a run, a curve where a point has its weights.
		static fromRun(
			run: ObjectPathPoint[],
			closed: boolean = false,
		): CurvePolygon2D {
			const polygon = new CurvePolygon2D();
			for (const point of run) {
				const at = polygon.count();
				polygon.append(new Point(point.x, point.y));
				if (point.behindX !== undefined && point.behindY !== undefined)
					polygon.setPreviousControl(
						at,
						new Point(point.behindX, point.behindY),
					);
				if (point.aheadX !== undefined && point.aheadY !== undefined)
					polygon.setNextControl(at, new Point(point.aheadX, point.aheadY));
			}
			polygon.closed = closed;
			return polygon;
		}

		count(): number {
			return this.points.length;
		}

		point(index: number): Point {
			return this.points[index];
		}

		previousControl(index: number): Point {
			const point = this.points[index];
			const vector = this.previousVectors[index];
			return new Point(point.x + vector.x, point.y + vector.y);
		}

		nextControl(index: number): Point {
			const point = this.points[index];
			const vector = this.nextVectors[index];
			return new Point(point.x + vector.x, point.y + vector.y);
		}

		setPreviousControl(index: number, control: Point): void {
			const point = this.points[index];
			this.previousVectors[index] = new Point(
				control.x - point.x,
				control.y - point.y,
			);
		}

		setNextControl(index: number, control: Point): void {
			const point = this.points[index];
			this.nextVectors[index] = new Point(
				control.x - point.x,
				control.y - point.y,
			);
		}

		controlsUsed(): boolean {
			const used = (vector: Point): boolean =>
				!FloatTools.isZeroVector(vector.x, vector.y);
			return this.previousVectors.some(used) || this.nextVectors.some(used);
		}

		append(point: Point): void {
			this.points.push(new Point(point.x, point.y));
			this.previousVectors.push(new Point(0, 0));
			this.nextVectors.push(new Point(0, 0));
		}

		/// Adds a curve from the last point to the given one.
		appendBezierSegment(
			nextControl: Point,
			previousControl: Point,
			point: Point,
		): void {
			const count = this.count();
			if (count) this.setNextControl(count - 1, nextControl);
			this.append(point);
			this.setPreviousControl(count, previousControl);
		}

		/// Adds the points of the other polygon with their control vectors.
		appendPolygon(other: CurvePolygon2D): void {
			for (let at = 0; at < other.count(); ++at) {
				this.points.push(new Point(other.points[at].x, other.points[at].y));
				this.previousVectors.push(other.previousVectors[at]);
				this.nextVectors.push(other.nextVectors[at]);
			}
		}

		clone(): CurvePolygon2D {
			const copy = new CurvePolygon2D();
			copy.appendPolygon(this);
			copy.closed = this.closed;
			return copy;
		}

		/// The edge from that point to the next one.
		edge(index: number): CubicBezier {
			const next = (index + 1) % this.count();
			return new CubicBezier(
				this.point(index),
				this.nextControl(index),
				this.previousControl(next),
				this.point(next),
			);
		}

		/// A range that holds the polygon: the one of its points and control points, which holds
		/// the curves as well. Null for a polygon of no points.
		range(): Range2D | null {
			if (!this.count()) return null;
			const all: Point[] = [];
			for (let at = 0; at < this.count(); ++at)
				all.push(
					this.point(at),
					this.previousControl(at),
					this.nextControl(at),
				);
			return Range2D.fromPoints(all);
		}

		edgeCount(): number {
			const count = this.count();
			return this.closed ? count : Math.max(count - 1, 0);
		}

		transform(mapping: Matrix2D): void {
			for (let at = 0; at < this.count(); ++at) {
				const previous = this.previousControl(at);
				const next = this.nextControl(at);
				const point = this.points[at];
				this.points[at] = mapping.apply(point.x, point.y);
				this.setPreviousControl(at, mapping.apply(previous.x, previous.y));
				this.setNextControl(at, mapping.apply(next.x, next.y));
			}
		}

		/// Removes a point that lies on the one after it, where no curve runs between them, and
		/// on a closed polygon a last point on the first one.
		removeDoublePoints(): void {
			const same = (a: Point, b: Point): boolean => a.x === b.x && a.y === b.y;
			const zero = (vector: Point): boolean =>
				FloatTools.isZeroVector(vector.x, vector.y);
			const remove = (index: number): void => {
				this.points.splice(index, 1);
				this.previousVectors.splice(index, 1);
				this.nextVectors.splice(index, 1);
			};
			if (this.closed)
				while (this.count() > 1) {
					const last = this.count() - 1;
					if (
						!same(this.points[0], this.points[last]) ||
						!zero(this.nextVectors[last]) ||
						!zero(this.previousVectors[0])
					)
						break;
					if (!zero(this.previousVectors[last]))
						this.previousVectors[0] = this.previousVectors[last];
					remove(last);
				}
			let index = 0;
			while (this.count() > 1 && index <= this.count() - 2) {
				if (
					same(this.points[index], this.points[index + 1]) &&
					zero(this.nextVectors[index]) &&
					zero(this.previousVectors[index + 1])
				) {
					if (!zero(this.previousVectors[index]))
						this.previousVectors[index + 1] = this.previousVectors[index];
					remove(index);
				} else ++index;
			}
		}

		edgeLength(index: number): number {
			if (!this.count()) return 0;
			if (this.controlsUsed()) return this.edge(index).length();
			const point = this.point(index);
			const next = this.point((index + 1) % this.count());
			return FloatTools.lengthOf(next.x - point.x, next.y - point.y);
		}

		length(): number {
			let length = 0;
			for (let at = 0; at < this.edgeCount(); ++at)
				length += this.edgeLength(at);
			return length;
		}

		/// The point that far along the polygon, at its ends where it is outside of an open one.
		positionAbsolute(distance: number, length: number): Point {
			const count = this.count();
			if (count === 1) return this.point(0);
			if (!count) return new Point(0, 0);

			const edgeCount = this.edgeCount();
			let index = 0;
			let indexDone = false;
			if (distance < 0) {
				if (this.closed) {
					if (length !== 0)
						distance += (Math.trunc(-distance / length) + 1) * length;
				} else {
					distance = 0;
					indexDone = true;
				}
			} else if (FloatTools.moreOrEqual(distance, length)) {
				if (this.closed) {
					if (length !== 0) distance -= Math.trunc(distance / length) * length;
				} else {
					distance = 0;
					index = edgeCount;
					indexDone = true;
				}
			}

			let edgeLength = this.edgeLength(index);
			while (!indexDone)
				if (
					index + 1 < edgeCount &&
					FloatTools.moreOrEqual(distance, edgeLength)
				) {
					distance -= edgeLength;
					edgeLength = this.edgeLength(++index);
				} else indexDone = true;

			let found = this.point(index);
			if (FloatTools.equalZero(distance)) return found;
			const next = this.point((index + 1) % count);
			if (FloatTools.moreOrEqual(distance, edgeLength)) return next;
			if (this.controlsUsed()) {
				const curve = this.edge(index);
				if (curve.isBezier())
					return curve.interpolatePoint(
						new CubicBezierHelper(curve).distanceToRelative(distance),
					);
			}
			if (edgeLength !== 0)
				found = FloatTools.between(found, next, distance / edgeLength);
			return found;
		}

		/// The part of the polygon from one length along it to another.
		snippetAbsolute(from: number, to: number, length: number): CurvePolygon2D {
			const count = this.count();
			if (!count) return this.clone();
			if (from < 0) from = 0;
			if (FloatTools.more(to, length)) to = length;
			if (FloatTools.more(from, to)) from = to = (from + to) / 2;
			if (FloatTools.equalZero(from) && FloatTools.equal(to, length))
				return this.clone();

			const result = new CurvePolygon2D();
			const edgeCount = this.edgeCount();
			const used = this.controlsUsed();
			let positionOfStart = 0;
			let startDone = false;
			let endDone = false;
			for (let at = 0; !(startDone && endDone) && at < edgeCount; ++at) {
				const edgeLength = this.edgeLength(at);
				const next = (at + 1) % count;
				if (!startDone) {
					if (FloatTools.equalZero(from)) {
						result.append(this.point(at));
						if (used)
							result.setNextControl(result.count() - 1, this.nextControl(at));
						startDone = true;
					} else if (
						FloatTools.moreOrEqual(from, positionOfStart) &&
						FloatTools.less(from, positionOfStart + edgeLength)
					) {
						if (FloatTools.equalZero(edgeLength)) {
							result.append(this.point(at));
							if (used)
								result.setNextControl(result.count() - 1, this.nextControl(at));
						} else {
							let done = false;
							if (used) {
								const curve = this.edge(at);
								if (curve.isBezier()) {
									const share = new CubicBezierHelper(curve).distanceToRelative(
										from - positionOfStart,
									);
									const right = curve.split(share)[1];
									result.append(right.start);
									result.setNextControl(result.count() - 1, right.controlA);
									done = true;
								}
							}
							if (!done && edgeLength !== 0)
								result.append(
									FloatTools.between(
										this.point(at),
										this.point(next),
										(from - positionOfStart) / edgeLength,
									),
								);
						}
						startDone = true;
						if (FloatTools.equal(from, to)) endDone = true;
					}
				}

				if (
					!endDone &&
					FloatTools.moreOrEqual(to, positionOfStart) &&
					FloatTools.less(to, positionOfStart + edgeLength)
				) {
					if (FloatTools.equalZero(edgeLength)) {
						result.append(this.point(next));
						if (used)
							result.setPreviousControl(
								result.count() - 1,
								this.previousControl(next),
							);
					} else {
						let done = false;
						if (used) {
							const curve = this.edge(at);
							if (curve.isBezier()) {
								const share = new CubicBezierHelper(curve).distanceToRelative(
									to - positionOfStart,
								);
								const left = curve.split(share)[0];
								result.append(left.end);
								result.setPreviousControl(result.count() - 1, left.controlB);
								done = true;
							}
						}
						if (!done && edgeLength !== 0)
							result.append(
								FloatTools.between(
									this.point(at),
									this.point(next),
									(to - positionOfStart) / edgeLength,
								),
							);
					}
					endDone = true;
				}

				if (!endDone) {
					if (startDone) {
						result.append(this.point(next));
						if (used) {
							result.setPreviousControl(
								result.count() - 1,
								this.previousControl(next),
							);
							result.setNextControl(result.count() - 1, this.nextControl(next));
						}
					}
					positionOfStart += edgeLength;
				}
			}
			return result;
		}

		/// The same polygon with every curve that is about straight made a straight edge.
		simplifyCurveSegments(): CurvePolygon2D {
			if (!this.count() || !this.controlsUsed()) return this.clone();
			const result = new CurvePolygon2D();
			result.append(this.point(0));
			for (let at = 0; at < this.edgeCount(); ++at) {
				const curve = this.edge(at);
				curve.testAndSolveTrivialBezier();
				if (curve.isBezier())
					result.appendBezierSegment(curve.controlA, curve.controlB, curve.end);
				else result.append(curve.end);
			}
			if (this.closed) result.closeWithGeometryChange();
			return result;
		}

		/// Closes a polygon whose last point lies on its first, taking the control vector the
		/// last point has towards the one before it.
		private closeWithGeometryChange(): void {
			if (this.closed) return;
			this.closed = true;
			const last = this.count() - 1;
			if (last > 0 && this.points[0].equals(this.points[last])) {
				if (this.controlsUsed())
					this.previousVectors[0] = this.previousVectors[last];
				this.points.pop();
				this.previousVectors.pop();
				this.nextVectors.pop();
			}
		}

		/*
			The same polygon with each curve split where it is furthest in x or y, and then
			in halves until each part is simple: its control vectors point into the edge, turn
			less than the angle whose cosine squared is given, and are shorter than the given
			share of the edge (squared as well).
		*/
		subdivideToSimple(
			maximumCosineSquared: number,
			maximumShareSquared: number,
		): CurvePolygon2D {
			if (!this.count() || !this.controlsUsed()) return this.clone();
			const result = new CurvePolygon2D();
			result.append(this.point(0));
			const addSimple = (curve: CubicBezier, depth: number): void => {
				if (
					!depth ||
					CurvePolygon2D.isSimpleEdge(
						curve,
						maximumCosineSquared,
						maximumShareSquared,
					)
				)
					result.appendBezierSegment(curve.controlA, curve.controlB, curve.end);
				else {
					const [left, right] = curve.split(0.5);
					addSimple(left, depth - 1);
					addSimple(right, depth - 1);
				}
			};
			let start = this.point(0);
			for (let at = 0; at < this.edgeCount(); ++at) {
				const next = (at + 1) % this.count();
				let curve = new CubicBezier(
					start,
					this.nextControl(at),
					this.previousControl(next),
					this.point(next),
				);
				curve.testAndSolveTrivialBezier();
				if (!curve.isBezier()) result.append(curve.end);
				else {
					const extremes = curve.extremumPositions().sort((a, b) => a - b);
					for (let index = 0; index < extremes.length;) {
						const splitAt = extremes[index++];
						const [left, right] = curve.split(splitAt);
						curve = right;
						left.testAndSolveTrivialBezier();
						if (left.isBezier()) addSimple(left, 6);
						else result.append(left.end);
						// the positions still to come, on what is left of the curve
						for (let later = index; later < extremes.length; ++later)
							extremes[later] = (extremes[later] - splitAt) / (1 - splitAt);
					}
					if (extremes.length) curve.testAndSolveTrivialBezier();
					if (curve.isBezier()) addSimple(curve, 6);
					else result.append(curve.end);
				}
				start = curve.end;
			}
			result.closed = this.closed;
			result.removeDoublePoints();
			return result;
		}

		private static isSimpleEdge(
			curve: CubicBezier,
			maximumCosineSquared: number,
			maximumShareSquared: number,
		): boolean {
			const edgeX = curve.end.x - curve.start.x;
			const edgeY = curve.end.y - curve.start.y;
			// a loop back to its start
			if (FloatTools.isZeroVector(edgeX, edgeY)) return false;
			const edgeSquared = edgeX * edgeX + edgeY * edgeY;
			const compareLength = edgeSquared * maximumShareSquared;
			for (const share of [0, 1]) {
				const tangent = curve.tangent(share);
				const scalar = edgeX * tangent.x + edgeY * tangent.y;
				if (scalar <= 0) return false;
				const tangentSquared = tangent.x * tangent.x + tangent.y * tangent.y;
				if (FloatTools.moreOrEqual(tangentSquared, compareLength)) return false;
				if (
					FloatTools.lessOrEqual(
						scalar * scalar,
						tangentSquared * edgeSquared * maximumCosineSquared,
					)
				)
					return false;
			}
			return true;
		}

		/*
			Lays the dashes of a pattern along the polygon from its start, as basegfx's
			applyLineDashing does on curves too: each dash goes to onDash as an open polygon of its
			own, the corners and curves it runs over kept. The lengths are made longer where the
			polygon would give more than 131070 pieces.
		*/
		applyLineDashing(
			pattern: number[],
			patternLength: number,
			onDash: (dash: CurvePolygon2D) => void,
		): void {
			const count = this.count();
			if (patternLength <= 0)
				patternLength = pattern.reduce((sum, one) => sum + one, 0);
			if (patternLength <= 0 || !count) {
				onDash(this.clone());
				return;
			}
			const allowed = (65535 * 2 * patternLength) / pattern.length;
			const wholeLength = this.length();
			const factor = wholeLength > allowed ? wholeLength / allowed : 1;
			const steps = pattern.map((one) => one * factor);

			// a dash is never closed, so none is joined to another one
			const handOut = (dash: CurvePolygon2D): void => onDash(dash);

			let snippet = new CurvePolygon2D();
			let index = 0;
			let isLine = true;
			let moving = steps[0];
			let start = this.point(0);
			for (let at = 0; at < this.edgeCount(); ++at) {
				let last = 0;
				const next = (at + 1) % count;
				const curve = new CubicBezier(
					start,
					this.nextControl(at),
					this.previousControl(next),
					this.point(next),
				);
				curve.testAndSolveTrivialBezier();
				if (curve.isBezier()) {
					const helper = new CubicBezierHelper(curve);
					const edgeLength = helper.length();
					if (!FloatTools.equalZero(edgeLength)) {
						while (FloatTools.less(moving, edgeLength)) {
							if (isLine) {
								const part = curve.snippet(
									helper.distanceToRelative(last),
									helper.distanceToRelative(moving),
								);
								if (!snippet.count()) snippet.append(part.start);
								snippet.appendBezierSegment(
									part.controlA,
									part.controlB,
									part.end,
								);
								handOut(snippet);
								snippet = new CurvePolygon2D();
							}
							last = moving;
							moving += steps[++index % steps.length];
							isLine = !isLine;
						}
						if (isLine) {
							const right = curve.split(helper.distanceToRelative(last))[1];
							if (!snippet.count()) snippet.append(right.start);
							snippet.appendBezierSegment(
								right.controlA,
								right.controlB,
								right.end,
							);
						}
						moving -= edgeLength;
					}
				} else {
					const edgeLength = curve.edgeLength();
					if (!FloatTools.equalZero(edgeLength)) {
						while (FloatTools.less(moving, edgeLength)) {
							if (isLine) {
								if (!snippet.count())
									snippet.append(
										FloatTools.between(
											curve.start,
											curve.end,
											last / edgeLength,
										),
									);
								snippet.append(
									FloatTools.between(
										curve.start,
										curve.end,
										moving / edgeLength,
									),
								);
								handOut(snippet);
								snippet = new CurvePolygon2D();
							}
							last = moving;
							moving += steps[++index % steps.length];
							isLine = !isLine;
						}
						if (isLine) {
							if (!snippet.count())
								snippet.append(
									FloatTools.between(curve.start, curve.end, last / edgeLength),
								);
							snippet.append(curve.end);
						}
						moving -= edgeLength;
					}
				}
				start = curve.end;
			}
			if (snippet.count() && isLine) handOut(snippet);
		}

		/// The polygon as SVG path data, in absolute coordinates.
		toSvgPath(): string {
			const count = this.count();
			if (!count) return '';
			const at = (point: Point): string => point.x + ' ' + point.y;
			let path = 'M' + at(this.point(0));
			for (let index = 0; index < this.edgeCount(); ++index) {
				const next = (index + 1) % count;
				const curve = this.edge(index);
				if (curve.isBezier())
					path +=
						'C' +
						at(curve.controlA) +
						' ' +
						at(curve.controlB) +
						' ' +
						at(this.point(next));
				else if (next !== 0 || !this.closed) path += 'L' + at(this.point(next));
			}
			if (this.closed) path += 'Z';
			return path;
		}
	}
}
