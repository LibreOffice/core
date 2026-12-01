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

/// Whether the commands that take objects apart, put them together or convert them can be given
/// to the objects selected.
class TakeApartStates {
	/*
		The commands that take objects apart, put them together or convert them, as the office's
		view enables them from what each object tells of itself:
		- reverse order for two or more outside a 3D scene, consolidate text for two or more;
		- combine, merge, subtract, intersect, equalize and connect for two or more of which each
		  can be made a path or a polygon;
		- split where one is a path of several polygons; break where one can be broken into lines
		  or holds a picture of shapes, or where each is a 3D object that can be broken;
		- to polygon where one can be made a polygon, or for one bitmap picture; to contour where
		  one can be made a polygon or each can be made a contour; to 3D where none holds 3D and one
		  can be made a curve or a polygon or holds a picture of shapes;
		- to bitmap and to metafile for anything but pictures already held that way: lines,
		  connectors and arcs count as no picture, and with anything else among them both are
		  offered.
	*/
	public static of(
		objects: cool.SlideObject[],
		inAScene: boolean,
	): { [command: string]: boolean } {
		const states: { [command: string]: boolean } = {};
		const count = objects.length;
		const any = (test: (object: cool.SlideObject) => boolean): boolean =>
			objects.some(test);
		const each = (test: (object: cool.SlideObject) => boolean): boolean =>
			count >= 1 && objects.every(test);

		states['.uno:ReverseOrder'] = count >= 2 && !inAScene;
		states['.uno:TextCombine'] = count >= 2;
		const combine = count >= 2 && each((object) => !object.cannotBeCombined);
		for (const command of [
			'.uno:Combine',
			'.uno:Merge',
			'.uno:Substract',
			'.uno:Intersect',
			'.uno:EqualizeWidth',
			'.uno:EqualizeHeight',
			'.uno:Connect',
		])
			states[command] = combine;

		states['.uno:Dismantle'] = any((object) => !!object.canBeSplit);
		states['.uno:Break'] =
			any(
				(object) => !!object.canBeBrokenIntoLines || !!object.breaksIntoShapes,
			) || each((object) => !!object.canBeBrokenIn3D);

		const toPolygon = any((object) => !object.cannotBeChangedToPolygons);
		// the kind of a picture
		const pictureKind = 22;
		states['.uno:ChangePolygon'] =
			toPolygon ||
			(count === 1 &&
				objects[0].objectKind === pictureKind &&
				!!objects[0].holdsBitmap &&
				!objects[0].holdsMetafile);
		states['.uno:convert_to_contour'] =
			toPolygon || each((object) => !object.cannotBeChangedToContour);
		const to3D =
			count >= 1 &&
			!any((object) => !!object.holds3D) &&
			(toPolygon ||
				any((object) => !object.cannotBeChangedToCurves) ||
				any((object) => !!object.breaksIntoShapes));
		states['.uno:ConvertInto3D'] = to3D;
		states['.uno:ConvertInto3DLatheFast'] = to3D;

		// The kinds with no area count as no picture; pictures, OLE objects and tables are what
		// they hold; anything else offers both.
		const withNoArea = [2, 6, 9, 10, 12, 24];
		const heldAsTheyAre = [22, 23, 35];
		const kindOf = (object: cool.SlideObject): number => object.objectKind ?? 0;
		const other = any(
			(object) =>
				!withNoArea.includes(kindOf(object)) &&
				!heldAsTheyAre.includes(kindOf(object)),
		);
		const noPicture = any((object) => withNoArea.includes(kindOf(object)));
		const bitmap = any((object) => !!object.holdsBitmap);
		const metafile = any((object) => !!object.holdsMetafile);
		states['.uno:ConvertIntoBitmap'] =
			count >= 1 && (other || noPicture || metafile);
		states['.uno:ConvertIntoMetaFile'] =
			count >= 1 && (other || noPicture || bitmap);
		return states;
	}
}
