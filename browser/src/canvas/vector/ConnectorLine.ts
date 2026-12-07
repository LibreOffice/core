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
		The primitives the engine sends for the line of a connector, built here for a run routed
		here: the tree the engine writes below SdrConnectorPrimitive2D for the line, without
		the text and the shadow. A line with arrows is a polygonStrokeArrow, its line cut back
		under the arrows and each arrow a filled polygon; a line whose edges meet with no join
		is its filled areas, one for each edge; a see-through line is wrapped in its
		transparence.
	*/
	export namespace ConnectorLine {
		/// The primitives of the line along the run, in twips like the run; none for a run of
		/// no points.
		export function primitivesOf(
			run: ObjectPathPoint[],
			values: LineLookValues,
		): Primitive[] {
			if (!run.length) return [];
			const look = new LineLook(values);
			let line = CurvePolygon2D.fromRun(run);
			let primitive: Primitive;

			const start = values.lineStart;
			const end = values.lineEnd;
			if (!line.closed && (start || end)) {
				line.removeDoublePoints();
				const children: Primitive[] = [];
				const arrows: CurvePolygon2D[][] = [];
				if (line.count() > 1) {
					const length = line.length();
					let fromStart = 0;
					let fromEnd = 0;
					let startOverlap = 0;
					let endOverlap = 0;
					if (start) {
						arrows.push(
							LineGeometry.placeLineStartEnd(
								polygonsOf(start.path),
								line,
								true,
								start.consumed,
								length,
							),
						);
						fromStart = start.consumed;
						// some overlap, a compromise between straight and peaked arrows
						startOverlap = start.width / 15;
					}
					if (end) {
						arrows.push(
							LineGeometry.placeLineStartEnd(
								polygonsOf(end.path),
								line,
								false,
								end.consumed,
								length,
							),
						);
						fromEnd = end.consumed;
						endOverlap = end.width / 15;
					}
					if (fromStart !== 0 || fromEnd !== 0)
						line = line.snippetAbsolute(
							fromStart - startOverlap,
							length - fromEnd + endOverlap,
							length,
						);
				}
				children.push(strokeOf(line, look));
				for (const arrow of arrows)
					if (arrow.length)
						children.push({
							type: PolyPolygonColorPrimitive.type,
							color: look.color,
							path: arrow.map((polygon) => polygon.toSvgPath()).join(''),
						} as PolyPolygonColorPrimitive);
				primitive = {
					type: PolygonStrokeArrowPrimitive.type,
					children: [{ type: GroupPrimitive.type, children: children }],
				};
			} else primitive = strokeOf(line, look);

			if (look.transparence > 0)
				primitive = {
					type: UnifiedTransparencePrimitive.type,
					transparence: look.transparence,
					children: [primitive],
				} as UnifiedTransparencePrimitive;
			return [{ type: GroupPrimitive.type, children: [primitive] }];
		}

		/*
			The polygons of SVG path data. A closed one that comes back to its first point has
			that last point dropped; with relative path data the two differ in the last digits.
		*/
		export function polygonsOf(path: string): CurvePolygon2D[] {
			return SvgPathReader.read(path).map((read: ObjectPathPolygon) => {
				const points = read.points.slice();
				const first = points[0];
				const last = points[points.length - 1];
				if (
					read.closed &&
					points.length > 1 &&
					FloatTools.isZeroVector(last.x - first.x, last.y - first.y)
				) {
					const shift = (x?: number, y?: number) =>
						x === undefined || y === undefined ?
							{}
						:	{ behindX: x + first.x - last.x, behindY: y + first.y - last.y };
					points[points.length - 1] = {
						x: first.x,
						y: first.y,
						...shift(last.behindX, last.behindY),
					};
				}
				const polygon = CurvePolygon2D.fromRun(points, !!read.closed);
				polygon.removeDoublePoints();
				return polygon;
			});
		}

		/*
			The stroke of a line as the engine writes it: a polygonStroke, or the areas the line
			covers where its edges meet with no join, since a canvas has no such join. The areas
			are a group in a group, as the engine writes the decomposition of the stroke.
		*/
		function strokeOf(polygon: CurvePolygon2D, look: LineLook): Primitive {
			const line = polygon.simplifyCurveSegments();
			const count = line.count();
			const hasCorner = count > 2 || (line.closed && count > 1);
			if (
				look.join === 'none' &&
				!FloatTools.equalZero(look.width) &&
				hasCorner
			) {
				const pieces: CurvePolygon2D[] = [];
				if (look.isDashed())
					line.applyLineDashing(look.dashes, look.dashesLength, (dash) =>
						pieces.push(dash),
					);
				else pieces.push(line);
				const areas = pieces.flatMap((piece) =>
					LineGeometry.areaWithoutJoins(piece, look.width / 2, look.cap),
				);
				return {
					type: GroupPrimitive.type,
					children: [
						{
							type: GroupPrimitive.type,
							children: areas.map(
								(area) =>
									({
										type: PolyPolygonColorPrimitive.type,
										color: look.color,
										path: area.toSvgPath(),
									}) as PolyPolygonColorPrimitive,
							),
						},
					],
				};
			}

			const stroke: PolygonStrokePrimitive = {
				type: PolygonStrokePrimitive.type,
				path: line.toSvgPath(),
				line: {
					color: look.color,
					width: look.width,
					linejoin: look.join,
					linecap: look.cap,
				},
				stroke:
					look.dashes.length ?
						{ fullDotDashLen: look.dashesLength, dotDashArray: look.dashes }
					:	{ fullDotDashLen: look.dashesLength },
			};
			return stroke;
		}
	}
}
