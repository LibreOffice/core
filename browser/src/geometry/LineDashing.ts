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
	/// What dashing needs of the points of a polygon: the length between two and a point on the
	/// way from one to the other.
	export interface DashingPoints<P> {
		lengthOf(from: P, to: P): number;
		between(from: P, to: P, share: number): P;
	}

	/*
		Lays the dashes of a dash pattern along a polygon from its start, as basegfx's
		applyLineDashing does: the lengths of dash, gap, dash and so on, one round of them
		patternLength long (their sum where it is 0). Each dash goes to onDash as the points of an
		open polygon of its own, each gap to onGap where it is given, the corners they run over
		kept. A polygon so long that it would give more than allowedPieces pieces takes the
		pattern longer so it does not.
	*/
	export function applyLineDashing<P>(
		points: P[],
		closed: boolean,
		pattern: number[],
		patternLength: number,
		allowedPieces: number,
		ways: DashingPoints<P>,
		onDash: (dash: P[]) => void,
		onGap?: (gap: P[]) => void,
	): void {
		const count = points.length;
		let length = patternLength;
		if (length <= 0)
			length = pattern.reduce((sum: number, one: number) => sum + one, 0);
		if (length <= 0 || !count || !pattern.length) {
			onDash(points);
			onGap?.(points);
			return;
		}

		const edges = closed ? count : count - 1;
		let wholeLength = 0;
		for (let at = 0; at < edges; ++at)
			wholeLength += ways.lengthOf(points[at], points[(at + 1) % count]);
		const allowed = (allowedPieces * length) / pattern.length;
		const factor = wholeLength > allowed ? wholeLength / allowed : 1;
		const steps = pattern.map((one: number) => one * factor);
		// fTools::less of basegfx: less and not about equal
		const less = (a: number, b: number): boolean =>
			a < b &&
			!(Math.abs(a - b) <= 1e-9 * Math.max(1, Math.abs(a), Math.abs(b)));
		const handOut = (piece: P[], isLine: boolean): void => {
			if (isLine) onDash(piece);
			else onGap?.(piece);
		};
		const wanted = (isLine: boolean): boolean => isLine || onGap !== undefined;

		let snippet: P[] = [];
		let index = 0;
		let isLine = true;
		let moving = steps[0];
		let current = points[0];
		for (let at = 0; at < edges; ++at) {
			const next = points[(at + 1) % count];
			const edgeLength = ways.lengthOf(current, next);
			if (Math.abs(edgeLength) > 1e-9) {
				let last = 0;
				while (less(moving, edgeLength)) {
					if (wanted(isLine)) {
						if (!snippet.length)
							snippet.push(ways.between(current, next, last / edgeLength));
						snippet.push(ways.between(current, next, moving / edgeLength));
						handOut(snippet, isLine);
						snippet = [];
					}
					last = moving;
					moving += steps[++index % steps.length];
					isLine = !isLine;
				}
				if (wanted(isLine)) {
					if (!snippet.length)
						snippet.push(ways.between(current, next, last / edgeLength));
					snippet.push(next);
				}
				moving -= edgeLength;
			}
			current = next;
		}
		if (snippet.length) handOut(snippet, isLine);
	}
}
