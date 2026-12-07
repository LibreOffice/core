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

describe('The line of a connector built as the engine builds it', function () {
	// The run routed here and the engine's track differ in the last digits.
	const tolerance = 0.001;

	type Shape = { closed: boolean; points: cool.ObjectPathPoint[] }[];

	// a path as its polygons, a closed one without a last point on its first
	const shapeOf = (path: string): Shape =>
		cool.ConnectorLine.polygonsOf(path).map((polygon: cool.CurvePolygon2D) => {
			const points: cool.ObjectPathPoint[] = [];
			for (let at = 0; at < polygon.count(); ++at) {
				const point = polygon.point(at);
				const behind = polygon.previousControl(at);
				const ahead = polygon.nextControl(at);
				points.push({
					x: point.x,
					y: point.y,
					behindX: behind.x,
					behindY: behind.y,
					aheadX: ahead.x,
					aheadY: ahead.y,
				});
			}
			return { closed: polygon.closed, points: points };
		});

	const near = (ours: number, theirs: number, where: string): void =>
		nodeassert.ok(
			Math.abs(ours - theirs) <= tolerance,
			where + ': ' + ours + ' here, ' + theirs + ' from the engine',
		);

	const sameShape = (ours: string, theirs: string, where: string): void => {
		const mine = shapeOf(ours);
		const engine = shapeOf(theirs);
		nodeassert.equal(
			mine.length,
			engine.length,
			where + ': number of polygons',
		);
		mine.forEach((polygon, index) => {
			const other = engine[index];
			nodeassert.equal(polygon.closed, other.closed, where + ': closed');
			nodeassert.equal(
				polygon.points.length,
				other.points.length,
				where + ': number of points of ' + ours + ' and ' + theirs,
			);
			polygon.points.forEach((point, at) => {
				const otherPoint = other.points[at] as any;
				for (const key of ['x', 'y', 'behindX', 'behindY', 'aheadX', 'aheadY'])
					near(
						(point as any)[key],
						otherPoint[key],
						where + ' point ' + at + ' ' + key,
					);
			});
		});
	};

	const sameTree = (ours: any, theirs: any, where: string): void => {
		nodeassert.equal(ours.type, theirs.type, where + ': type');
		const here = where + ' > ' + ours.type;
		if (theirs.path !== undefined) sameShape(ours.path, theirs.path, here);
		if (theirs.color !== undefined)
			nodeassert.equal(ours.color, theirs.color, here);
		if (theirs.transparence !== undefined)
			near(ours.transparence, theirs.transparence, here + ' transparence');
		if (theirs.blur !== undefined) near(ours.blur, theirs.blur, here + ' blur');
		if (theirs.matrix)
			theirs.matrix.forEach((value: number, at: number) =>
				near(ours.matrix[at], value, here + ' matrix ' + at),
			);
		if (theirs.line) {
			nodeassert.equal(ours.line.color, theirs.line.color, here + ' color');
			near(ours.line.width, theirs.line.width, here + ' width');
			nodeassert.equal(
				ours.line.linejoin,
				theirs.line.linejoin,
				here + ' join',
			);
			nodeassert.equal(ours.line.linecap, theirs.line.linecap, here + ' cap');
		}
		if (theirs.stroke) {
			near(
				ours.stroke.fullDotDashLen,
				theirs.stroke.fullDotDashLen,
				here + ' dash length',
			);
			nodeassert.deepEqual(
				(ours.stroke.dotDashArray ?? []).map((one: number) => one.toFixed(6)),
				(theirs.stroke.dotDashArray ?? []).map((one: number) => one.toFixed(6)),
				here + ' dashes',
			);
		}
		const children = ours.children ?? [];
		const otherChildren = theirs.children ?? [];
		nodeassert.equal(
			children.length,
			otherChildren.length,
			here + ': children',
		);
		children.forEach((child: any, at: number) =>
			sameTree(child, otherChildren[at], here + '[' + at + ']'),
		);
	};

	// the connectors in the order the engine test adds them, since their ids change
	const checkConnector = (index: number): void => {
		const reference = loadVectorRenderingReference(
			'testConnectorSendsItsLineLook',
		);
		cool.LineLook.takeDefaults(reference.lineLookDefaults);
		const connector = reference.objects.filter((object: any) => object.routing)[
			index
		];
		const id = String(connector?.id);
		nodeassert.ok(connector?.line, 'connector ' + id + ' with a line');
		const run = ConnectorRouter.route(connector.routing, undefined, undefined);
		nodeassert.ok(run, 'the run of connector ' + id);

		const ours = cool.ConnectorLine.primitivesOf(
			run as cool.ObjectPathPoint[],
			connector.line,
			connector.shadow,
		);
		// below the wrapper the engine writes for the connector itself
		const theirs = connector.primitives[0].children;
		nodeassert.equal(ours.length, theirs.length, 'connector ' + id);
		ours.forEach((primitive: cool.Primitive, at: number) =>
			sameTree(primitive, theirs[at], 'connector ' + id),
		);
	};

	it('an arrow at the end of lines at right angles, cut back under it, with a see-through shadow', function () {
		checkConnector(0);
	});

	it('arrows that reach round the corners of a short run', function () {
		checkConnector(1);
	});

	it('circles centred on the ends of a curve, the curve cut back under them', function () {
		checkConnector(2);
	});

	it('a dashed see-through line with a notched arrow and a blurred, smaller shadow', function () {
		checkConnector(3);
	});

	it('lines meeting with no join become an area for each line, with round caps', function () {
		checkConnector(4);
	});
});
