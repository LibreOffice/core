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
		/// The primitives of the line along the run, in twips like the run, with the shadow
		/// where one is given; none for a run of no points.
		export function primitivesOf(
			run: ObjectPathPoint[],
			values: LineLookValues,
			shadowValues?: ShadowLookValues,
		): Primitive[] {
			return build(run, values, shadowValues).primitives;
		}

		/// The primitives as primitivesOf gives them, and a range in twips that holds what they
		/// draw, shadow included; no range for a run of no points.
		export function build(
			run: ObjectPathPoint[],
			values: LineLookValues,
			shadowValues?: ShadowLookValues,
		): { primitives: Primitive[]; bounds?: number[] } {
			if (!run.length) return { primitives: [] };
			const look = new LineLook(values);
			let line = CurvePolygon2D.fromRun(run);
			let primitive: Primitive;
			// what the line covers, a bit more where a miter reaches out at a sharp corner
			let range = line.range();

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
					for (const polygon of arrow) {
						const covered = polygon.range();
						if (range && covered) range = range.union(covered);
					}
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

			if (range) range = range.expand(look.width * 5, look.width * 5);
			const bounds = range?.toArray();

			if (look.transparence > 0)
				primitive = {
					type: UnifiedTransparencePrimitive.type,
					transparence: look.transparence,
					bounds: bounds,
					children: [primitive],
				} as UnifiedTransparencePrimitive;
			if (!shadowValues)
				return {
					primitives: [{ type: GroupPrimitive.type, children: [primitive] }],
					bounds: bounds,
				};

			// The size of a shadow is taken from the object's matrix, which is the identity for a
			// connector, so a hundredth of a millimetre in twips.
			const unit = 1440 / 2540;
			const shadow = new ShadowLook(shadowValues);
			const matrix = shadow.matrixFor(unit, unit, 0, 0);
			const shadowRange = range
				?.transform(matrix)
				.expand(shadow.blur, shadow.blur);
			let shadowPrimitive: Primitive = {
				type: ShadowPrimitive.type,
				color: shadow.color,
				blur: shadow.blur,
				matrix: [matrix.a, matrix.b, matrix.c, matrix.d, matrix.e, matrix.f],
				bounds: shadowRange?.toArray(),
				children: [primitive],
			} as ShadowPrimitive;
			if (shadow.transparence > 0)
				shadowPrimitive = {
					type: UnifiedTransparencePrimitive.type,
					transparence: shadow.transparence,
					bounds: (shadowPrimitive as ShadowPrimitive).bounds,
					children: [shadowPrimitive],
				} as UnifiedTransparencePrimitive;
			return {
				primitives: [
					{
						type: GroupPrimitive.type,
						children: [
							shadowPrimitive,
							{ type: GroupPrimitive.type, children: [primitive] },
						],
					},
				],
				bounds:
					range && shadowRange ? range.union(shadowRange).toArray() : bounds,
			};
		}

		/// The primitives as primitivesOf gives them, drawn see-through as a whole with that
		/// transparence, from 0 for none to 1 for all, so their parts do not show through each
		/// other.
		export function seeThroughOf(
			run: ObjectPathPoint[],
			values: LineLookValues,
			shadowValues: ShadowLookValues | undefined,
			transparence: number,
		): Primitive[] {
			const built = build(run, values, shadowValues);
			if (transparence <= 0) return built.primitives;
			return [
				{
					type: UnifiedTransparencePrimitive.type,
					transparence: transparence,
					bounds: built.bounds as [number, number, number, number] | undefined,
					children: built.primitives,
				} as UnifiedTransparencePrimitive,
			];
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
