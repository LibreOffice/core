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
	/// The compares of fTools in basegfx, so a port of its geometry takes the same branches.
	export namespace FloatTools {
		/// the small value of fTools, a float in the engine
		export const smallValue = Math.fround(0.000000001);

		export function equalZero(value: number): boolean {
			return Math.abs(value) <= smallValue;
		}

		/// rtl_math_approxEqual: the same but for the last bits of the two numbers
		export function equal(a: number, b: number): boolean {
			if (a === b) return true;
			if (a === 0 || b === 0 || a < 0 !== b < 0) return false;
			const difference = Math.abs(a - b);
			if (!isFinite(difference)) return false;
			const smaller = Math.min(Math.abs(a), Math.abs(b));
			const byBits = smaller * Math.pow(2, -48);
			const byDigits = Math.pow(10, Math.floor(Math.log10(smaller))) * 5e-15;
			if (difference >= Math.max(byBits, byDigits)) return false;
			// two whole numbers that a double holds exactly are only equal when they are
			if (
				Number.isInteger(a) &&
				Number.isInteger(b) &&
				Math.abs(a) < Math.pow(2, 53) &&
				Math.abs(b) < Math.pow(2, 53)
			)
				return false;
			return true;
		}

		export function less(a: number, b: number): boolean {
			return a < b && !equal(a, b);
		}

		export function lessOrEqual(a: number, b: number): boolean {
			return a < b || equal(a, b);
		}

		export function more(a: number, b: number): boolean {
			return a > b && !equal(a, b);
		}

		export function moreOrEqual(a: number, b: number): boolean {
			return a > b || equal(a, b);
		}

		export function betweenOrEqualEither(
			value: number,
			low: number,
			high: number,
		): boolean {
			return (
				(value > low && value < high) || equal(value, low) || equal(value, high)
			);
		}

		/// the length of a vector as B2DVector gives it, the one part alone when the other is
		/// about zero
		export function lengthOf(x: number, y: number): number {
			if (equalZero(x)) return Math.abs(y);
			if (equalZero(y)) return Math.abs(x);
			return Math.hypot(x, y);
		}

		/// B2DTuple::equalZero: both parts about zero
		export function isZeroVector(x: number, y: number): boolean {
			return equalZero(x) && equalZero(y);
		}

		/// the point that share of the way from one to the other, as basegfx interpolates
		export function between(from: Point, to: Point, share: number): Point {
			if (from.x === to.x && from.y === to.y) return new Point(from.x, from.y);
			if (share <= 0) return new Point(from.x, from.y);
			if (share >= 1) return new Point(to.x, to.y);
			return new Point(
				(to.x - from.x) * share + from.x,
				(to.y - from.y) * share + from.y,
			);
		}

		/// The vector at that length, as B2DVector::setLength makes it: unchanged when it has
		/// no length.
		export function withLength(x: number, y: number, length: number): Point {
			const now = Math.hypot(x, y);
			if (equalZero(now)) return new Point(x, y);
			const factor = equal(1, now) ? length : length / now;
			return new Point(x * factor, y * factor);
		}

		/// The vector at length one, as B2DVector::normalize makes it: zero when it has no
		/// length.
		export function normalized(x: number, y: number): Point {
			const length = Math.hypot(x, y);
			if (equalZero(length)) return new Point(0, 0);
			if (equal(1, length)) return new Point(x, y);
			return new Point(x / length, y / length);
		}

		/// The sine and the cosine of an angle, exact for the multiples of a right angle.
		export function sinCos(angle: number): { sin: number; cos: number } {
			if (equalZero(angle % (Math.PI / 2))) {
				const quadrant =
					(4 + Math.round((2 / Math.PI) * (angle % (2 * Math.PI)))) % 4;
				return [
					{ sin: 0, cos: 1 },
					{ sin: 1, cos: 0 },
					{ sin: 0, cos: -1 },
					{ sin: -1, cos: 0 },
				][quadrant];
			}
			return { sin: Math.sin(angle), cos: Math.cos(angle) };
		}

		/// a rotation, scale and move as createScaleShearXRotateTranslateB2DHomMatrix makes it
		/// without shear
		export function scaleRotateMove(
			scaleX: number,
			scaleY: number,
			angle: number,
			moveX: number,
			moveY: number,
		): Matrix2D {
			const { sin, cos } =
				equalZero(angle) ? { sin: 0, cos: 1 } : sinCos(angle);
			return new Matrix2D(
				cos * scaleX,
				sin * scaleX,
				scaleY * -sin,
				scaleY * cos,
				moveX,
				moveY,
			);
		}
	}

	/*
		A curve of the third degree from a start to an end point, pulled by two control points,
		as the drawing layer's B2DCubicBezier: the same lengths, splits and tests, so what is
		built from it here matches what the engine builds. Where the control points lie on the
		start and the end point, it is a straight edge.
	*/
	export class CubicBezier {
		constructor(
			public start: Point,
			public controlA: Point,
			public controlB: Point,
			public end: Point,
		) {}

		clone(): CubicBezier {
			return new CubicBezier(
				this.start,
				this.controlA,
				this.controlB,
				this.end,
			);
		}

		static edge(start: Point, end: Point): CubicBezier {
			return new CubicBezier(start, start, end, end);
		}

		isBezier(): boolean {
			return (
				this.controlA.x !== this.start.x ||
				this.controlA.y !== this.start.y ||
				this.controlB.x !== this.end.x ||
				this.controlB.y !== this.end.y
			);
		}

		/// Makes it a straight edge where its control points lie on the edge, inside it.
		testAndSolveTrivialBezier(): void {
			if (!this.isBezier()) return;
			const edgeX = this.end.x - this.start.x;
			const edgeY = this.end.y - this.start.y;
			// a loop from a point back to it is never straight
			if (FloatTools.isZeroVector(edgeX, edgeY)) return;

			const aX = this.controlA.x - this.start.x;
			const aY = this.controlA.y - this.start.y;
			const bX = this.controlB.x - this.end.x;
			const bY = this.controlB.y - this.end.y;
			let aIsTrivial = FloatTools.isZeroVector(aX, aY);
			let bIsTrivial = FloatTools.isZeroVector(bX, bY);
			const inverseLength =
				aIsTrivial && bIsTrivial ? 1 : 1 / FloatTools.lengthOf(edgeX, edgeY);
			const scaleOf = (x: number, y: number): number =>
				Math.abs(edgeX) > Math.abs(edgeY) ? x / edgeX : y / edgeY;

			if (
				!aIsTrivial &&
				FloatTools.equalZero((aX * edgeY - aY * edgeX) * inverseLength) &&
				FloatTools.betweenOrEqualEither(scaleOf(aX, aY), 0, 1)
			)
				aIsTrivial = true;
			// the second control point points against the edge
			if (
				aIsTrivial &&
				!bIsTrivial &&
				FloatTools.equalZero((bX * edgeY - bY * edgeX) * inverseLength) &&
				FloatTools.betweenOrEqualEither(scaleOf(bX, bY), -1, 0)
			)
				bIsTrivial = true;

			if (aIsTrivial && bIsTrivial) {
				this.controlA = this.start;
				this.controlB = this.end;
			}
		}

		edgeLength(): number {
			return FloatTools.lengthOf(
				this.end.x - this.start.x,
				this.end.y - this.start.y,
			);
		}

		controlPolygonLength(): number {
			const aX = this.controlA.x - this.start.x;
			const aY = this.controlA.y - this.start.y;
			const bX = this.end.x - this.controlB.x;
			const bY = this.end.y - this.controlB.y;
			if (FloatTools.isZeroVector(aX, aY) && FloatTools.isZeroVector(bX, bY))
				return this.edgeLength();
			return (
				FloatTools.lengthOf(aX, aY) +
				FloatTools.lengthOf(bX, bY) +
				FloatTools.lengthOf(
					this.controlB.x - this.controlA.x,
					this.controlB.y - this.controlA.y,
				)
			);
		}

		/// The length, split in halves until the edge and the control polygon differ by less
		/// than the deviation, six times at most.
		length(deviation: number = 0.01): number {
			if (!this.isBezier()) return this.edgeLength();
			return CubicBezier.lengthOf(this, Math.max(deviation, 0.00000001), 6);
		}

		private static lengthOf(
			curve: CubicBezier,
			deviation: number,
			depth: number,
		): number {
			const edge = curve.edgeLength();
			const control = curve.controlPolygonLength();
			const current = FloatTools.equalZero(control) ? 0 : 1 - edge / control;
			if (!depth || FloatTools.lessOrEqual(current, deviation))
				return (edge + control) * 0.5;
			const [left, right] = curve.split(0.5);
			return (
				CubicBezier.lengthOf(left, deviation * 0.5, depth - 1) +
				CubicBezier.lengthOf(right, deviation * 0.5, depth - 1)
			);
		}

		/// The point at that share of the curve's own parameter.
		interpolatePoint(share: number): Point {
			const between = FloatTools.between;
			if (!this.isBezier()) return between(this.start, this.end, share);
			const s1L = between(this.start, this.controlA, share);
			const s1C = between(this.controlA, this.controlB, share);
			const s1R = between(this.controlB, this.end, share);
			return between(between(s1L, s1C, share), between(s1C, s1R, share), share);
		}

		/// The two parts before and after that share of the curve's own parameter.
		split(share: number): [CubicBezier, CubicBezier] {
			const between = FloatTools.between;
			if (!this.isBezier()) {
				const at = between(this.start, this.end, share);
				return [
					CubicBezier.edge(this.start, at),
					CubicBezier.edge(at, this.end),
				];
			}
			const s1L = between(this.start, this.controlA, share);
			const s1C = between(this.controlA, this.controlB, share);
			const s1R = between(this.controlB, this.end, share);
			const s2L = between(s1L, s1C, share);
			const s2R = between(s1C, s1R, share);
			const s3C = between(s2L, s2R, share);
			return [
				new CubicBezier(this.start, s1L, s2L, s3C),
				new CubicBezier(s3C, s2R, s1R, this.end),
			];
		}

		/// The part between those two shares of the curve's own parameter; a point in the middle
		/// of the two where they are the wrong way round.
		snippet(from: number, to: number): CubicBezier {
			from = Math.min(Math.max(from, 0), 1);
			to = Math.min(Math.max(to, 0), 1);
			if (to <= from) {
				const at = FloatTools.between(this.start, this.end, (from + to) * 0.5);
				return new CubicBezier(at, at, at, at);
			}
			if (!this.isBezier())
				return CubicBezier.edge(
					FloatTools.between(this.start, this.end, from),
					FloatTools.between(this.start, this.end, to),
				);
			const toIsOne = FloatTools.equal(to, 1);
			const fromIsZero = FloatTools.equalZero(from);
			let part = toIsOne ? this.clone() : this.split(to)[0];
			if (!toIsOne && !fromIsZero) from /= to;
			if (!fromIsZero) part = part.split(from)[1];
			return part;
		}

		/// The direction the curve leaves its start (share 0) or comes into its end (share 1),
		/// not normalized; a guess from the other points where a control point lies on its end.
		tangent(share: number): Point {
			const scaled = (from: Point, to: Point, factor: number): Point =>
				new Point((to.x - from.x) * factor, (to.y - from.y) * factor);
			const tried = (...vectors: (() => Point)[]): Point => {
				for (const vector of vectors) {
					const found = vector();
					if (!FloatTools.isZeroVector(found.x, found.y)) return found;
				}
				return scaled(this.start, this.end, 0.3);
			};
			if (share <= 0)
				return tried(
					() => scaled(this.start, this.controlA, 1),
					() => scaled(this.start, this.controlB, 0.3),
				);
			if (FloatTools.moreOrEqual(share, 1))
				return tried(
					() => scaled(this.controlB, this.end, 1),
					() => scaled(this.controlA, this.end, 0.3),
				);
			const right = this.split(share)[1];
			return scaled(right.start, right.controlA, 1);
		}

		/// The shares of the curve's own parameter where it is furthest in x or in y, inside
		/// the curve and not at its ends.
		extremumPositions(): number[] {
			const found: number[] = [];
			const check = (candidate: number): void => {
				if (candidate > 0 && !FloatTools.equalZero(candidate))
					if (candidate < 1 && !FloatTools.equalZero(candidate - 1))
						found.push(candidate);
			};
			const solve = (
				start: number,
				controlA: number,
				controlB: number,
				end: number,
			): void => {
				const controlDifference = controlA - controlB;
				let c = controlA - start;
				const b = c + controlDifference;
				const a = 3 * controlDifference + (end - start);
				if (FloatTools.equalZero(c)) c = 0;
				if (!FloatTools.equalZero(a)) {
					const discriminant = b * b - a * c;
					if (discriminant >= 0) {
						const root = Math.sqrt(discriminant);
						// both roots, the one without the subtraction that loses digits
						const q = b + (b >= 0 ? root : -root);
						check(q / a);
						if (!FloatTools.equalZero(root)) check(c / q);
					}
				} else if (!FloatTools.equalZero(b)) check(c / (2 * b));
			};
			solve(this.start.x, this.controlA.x, this.controlB.x, this.end.x);
			solve(this.start.y, this.controlA.y, this.controlB.y, this.end.y);
			return found;
		}
	}

	/*
		The lengths along a curve at ten evenly spaced shares of its own parameter, as
		B2DCubicBezierHelper keeps them, to find the share that lies at a length along it. A
		straight edge has its length alone.
	*/
	export class CubicBezierHelper {
		private readonly lengths: number[] = [];
		private readonly edgeCount: number;

		constructor(curve: CubicBezier, divisions: number = 9) {
			if (!curve.isBezier()) {
				this.lengths.push(curve.edgeLength());
				this.edgeCount = 1;
				return;
			}
			this.edgeCount = Math.min(Math.max(divisions, 1), 1000) + 1;
			let current = curve.start;
			let length = 0;
			for (let at = 1; ;) {
				const next = curve.interpolatePoint(at / this.edgeCount);
				length += FloatTools.lengthOf(next.x - current.x, next.y - current.y);
				this.lengths.push(length);
				if (++at < this.edgeCount) current = next;
				else {
					length += FloatTools.lengthOf(
						curve.end.x - next.x,
						curve.end.y - next.y,
					);
					this.lengths.push(length);
					break;
				}
			}
		}

		length(): number {
			return this.lengths[this.lengths.length - 1];
		}

		/// the share of the curve's own parameter at that length along it
		distanceToRelative(distance: number): number {
			if (distance <= 0) return 0;
			const whole = this.length();
			if (whole === 0 || FloatTools.moreOrEqual(distance, whole)) return 1;
			if (this.edgeCount === 1) return distance / whole;
			let index = 0;
			while (index < this.lengths.length && this.lengths[index] < distance)
				++index;
			const high = this.lengths[index];
			const low = index ? this.lengths[index - 1] : 0;
			return (index + (distance - low) / (high - low)) / this.edgeCount;
		}
	}
}
