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

/// A drawing context for hit tests, as Node has none. It answers from what a Path2DRecorder
/// holds: the corners of the path data it was made from, filled by the given rule, rectangles,
/// and paths added through a transform. A point on no stroke is the answer for every stroke.
/// Text measures 10 for each character, as on CanvasRecorder.
class HitTestContext {
	public font: string = '';
	public lineWidth: number = 1;
	public lineJoin: string = 'miter';
	public lineCap: string = 'butt';

	isPointInPath(
		path: any,
		x: number,
		y: number,
		rule: CanvasFillRule = 'nonzero',
	): boolean {
		if (path.path) {
			const winding = HitTestContext.windingAt(path.path, x, y);
			if (rule === 'evenodd' ? winding % 2 !== 0 : winding !== 0) return true;
		}
		return path.calls.some((call: any) => {
			if (call.method === 'rect') {
				const [left, top, width, height] = call.args;
				return x >= left && x <= left + width && y >= top && y <= top + height;
			}
			if (call.method === 'addPath') {
				const [inner, m] = call.args;
				const back = new cool.Matrix2D(m.a, m.b, m.c, m.d, m.e, m.f).invert();
				if (!back) return false;
				const at = back.apply(x, y);
				return this.isPointInPath(inner, at.x, at.y, rule);
			}
			return false;
		});
	}

	/// How often the outline of the path data winds around the point, counting the corners
	/// of each subpath only, as a ray to the right crosses its edges.
	private static windingAt(data: string, x: number, y: number): number {
		let winding = 0;
		for (const polygon of cool.SvgPathReader.read(data)) {
			const points = polygon.points;
			for (let index = 0; index < points.length; ++index) {
				const from = points[index];
				const to = points[(index + 1) % points.length];
				if (from.y <= y === to.y <= y) continue;
				const crossing =
					from.x + ((y - from.y) * (to.x - from.x)) / (to.y - from.y);
				if (crossing > x) winding += to.y > from.y ? 1 : -1;
			}
		}
		return winding;
	}

	isPointInStroke(): boolean {
		return false;
	}

	measureText(text: string): TextMetrics {
		return { width: text.length * 10 } as TextMetrics;
	}

	save(): void {}

	restore(): void {}
}
