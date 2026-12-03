/* -*- js-indent-level: 8 -*- */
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
	/** One handle of an object that a reader cannot work out from what the object draws: the
	 * corner radius of a rectangle, kind 11, and the points a custom shape is shaped by, kind 22.
	 *
	 * The kind, with the polygon and the point it belongs to, is what names the handle wherever it
	 * is spoken about. The position is in twips.
	 */
	export interface ObjectHandle {
		kind: number;
		polygon?: number;
		point?: number;
		/// The number the object itself gives the handle, which tells apart the handles that
		/// are alike in every other way. Absent where the kind, the polygon and the point
		/// already name it.
		at?: number;
		x: number;
		y: number;
		/// How far the handle may be moved, for a point a custom shape is shaped by. Absent for a
		/// handle of another kind.
		rails?: ObjectHandleRails;
		/// True for a handle drawn larger than the others, so that it can still be taken hold of
		/// where a handle of the usual size lies over it: the help line ends of a measurement.
		larger?: boolean;
	}

	/** How far a point a custom shape is shaped by may be moved, given as the places the point
	 * itself would stand at, on the object's own square: 0 and 0 is its upper left corner and 1
	 * and 1 its lower right one.
	 *
	 * A handle moves across the shape, down it, both, or around a point of it. A place that is
	 * not given leaves that side open. The names say which end of the shape's own value a place
	 * comes from, not which side of the shape it lies on: a shape that counts the other way
	 * round puts the smallest one on the right.
	 */
	export interface ObjectHandleRails {
		/// A handle that runs on the object's two ways: whether it moves on each of them, and
		/// the places it is held between on each. A place that is not given leaves that side
		/// open, and an axis it does not move on keeps the place it had.
		movesAcross?: boolean;
		movesDown?: boolean;
		leastAcross?: ObjectPlace;
		mostAcross?: ObjectPlace;
		leastDown?: ObjectPlace;
		mostDown?: ObjectPlace;
		/// A handle that turns about a point: the point, the nearest and furthest it may come to
		/// it, and the two ends of the piece of the way round it may take.
		movesAround?: boolean;
		around?: ObjectPlace;
		nearest?: ObjectPlace;
		furthest?: ObjectPlace;
		from?: ObjectPlace;
		to?: ObjectPlace;
		/// Whether the handle keeps a length of its own when the object is made larger or
		/// smaller, rather than travelling with it.
		keepsItsLength?: boolean;
	}

	/// A place on the object's own square, where 0 and 0 is its upper left corner and 1 and 1 its
	/// lower right one.
	export interface ObjectPlace {
		x: number;
		y: number;
	}

	/** One point of a path, in twips, with the weights of the curve it lies on where they are
	 * in use: the one behind the point and the one ahead of it, named as a handle names them.
	 */
	export interface ObjectPathPoint {
		x: number;
		y: number;
		behindX?: number;
		behindY?: number;
		aheadX?: number;
		aheadY?: number;
		/// How the curve carries on through the point: 1 when the two weights lie on one line
		/// through it, 2 when they lie on one line and are the same length as well. Absent when
		/// the curve turns a corner there. It is worked out by the engine on the model's own
		/// numbers, which are finer than the twips here.
		continuity?: 1 | 2;
	}

	/**
	 * How one end of a connector holds on to its object, or where it lies when it holds on to
	 * none. A tied end has the number of the glue point it is tied to, or none while the
	 * connector picks the best point itself, and the flags say how that pick goes: whether the
	 * best of the four sides is searched for, and whether the pick landed on a side or on a
	 * corner. A free end has its place on the page instead, in twips.
	 */
	export interface ConnectorTie {
		point?: number;
		bestVertex?: boolean;
		autoVertex?: boolean;
		autoCorner?: boolean;
		x?: number;
		y?: number;
	}

	/**
	 * The numbers a connector's run is worked out from, in twips where they are lengths. The kind
	 * names the shape of the run: "ortho" for lines meeting at right angles, "three" for three
	 * straight lines, "one" for one straight line, "bezier" for a curve and "arc" for an arc. The
	 * curve follows the OOXML way of routing when the flag says so. The node distances are how
	 * far the run keeps away from the first object, across and down, then from the second. The
	 * line deltas are how far the user moved the lines of an orthogonal run from where the
	 * routing would put them, and the count says how many of the three are set. The run is laid
	 * out against the objects' snap rectangles when the flag says so, their bound rectangles
	 * otherwise.
	 */
	export interface ConnectorRouting {
		kind: 'ortho' | 'three' | 'one' | 'bezier' | 'arc';
		curveFollowsOOXML?: boolean;
		nodeDistances: number[];
		lineDeltaCount: number;
		lineDeltas: number[];
		againstSnapRectangles?: boolean;
		/// True for a run that was set from outside, by the file or by hand, and is kept as it
		/// is rather than laid out from the numbers here.
		trackUserDefined?: boolean;
		tieAtStart: ConnectorTie;
		tieAtEnd: ConnectorTie;
	}

	/** One point an object was given for a connector to tie itself to, where it lies on the
	 * object: 0 and 0 is its upper left corner and 1 and 1 its lower right one.
	 */
	export interface ObjectGluePoint {
		x: number;
		y: number;
		/// The number the point is known by on the object, which is how a connector tied to it
		/// names it.
		id?: number;
		/// True for a point the object holds as a distance of its own rather than as a share of
		/// its size: making the object larger leaves such a point where it is.
		keepsItsDistance?: boolean;
		/// True for a point a shape makes from its own geometry, which is laid out again with the
		/// shape whenever that changes, whatever the point says of its sides and its distance.
		fromTheShape?: boolean;
		/// The way a connector leaves the object at this point: one side of it, or the two that
		/// face each other. Absent where the point names none and the way is worked out from
		/// where the point lies. These six are all a point can hold: the model can hold any mix
		/// of the four sides, but no document can carry one, so a mix never arrives.
		wayOut?: 'left' | 'right' | 'top' | 'bottom' | 'horizontal' | 'vertical';
		/// The side the place of the point is measured from, across the object and down it.
		/// Absent where it is measured from the middle.
		fromAcross?: 'left' | 'right';
		fromDown?: 'top' | 'bottom';
	}

	/** One polygon of the path of an object, as the model holds it. The polygons and their
	 * points keep the model's order, which is the order that names a point when it is moved.
	 */
	export interface ObjectPathPolygon {
		closed?: boolean;
		points: ObjectPathPoint[];
	}

	/**
	 * One path an object travels along in a slide show. The points are in twips from the middle
	 * of what moves: the middle of the object's box, or of the box of the paragraph when one
	 * paragraph of its text moves alone. Every path starts from the place of the object on the
	 * slide, never from the end of another one.
	 */
	export interface ObjectMotionPath {
		/// The paragraph that moves alone, counted from 0. Absent when the whole object moves.
		paragraph?: number;
		path: ObjectPathPolygon[];
	}

	/** What shapes a measurement beyond its two points. The lengths are in the units of the
	 * model, which are the units across the measurement's square: its second side is one unit
	 * long, at a right angle down from the measured line.
	 */
	/** What lays out the tail of a caption from its end and its box, the box being the one of
	 * the caption's mapping. The lengths are in twips.
	 */
	export interface ObjectCaption {
		/// The kind of tail, 1 to 4: 1 a line bent once, 2 a straight line, 3 and 4 a line with
		/// a piece of its own length coming out of the box.
		type: number;
		/// How far from the box the tail begins.
		gap: number;
		/// Which sides the tail may leave the box at: 0 left or right, 1 top or bottom, 2
		/// whichever is nearest to the end.
		escapeDirection: number;
		/// Where along the side the tail leaves: in 1/10000 of the side, or as a length from the
		/// upper left corner where that is absent.
		escapeRelative?: number;
		escapeAbsolute?: number;
		/// How long the piece coming out of the box is, or half the way where fitted.
		fitLineLength?: boolean;
		lineLength?: number;
	}

	export interface ObjectMeasurement {
		/// How far the dimension line stands from the measured line.
		lineDistance: number;
		/// True where it stands below the measured line, the square's way down.
		below?: boolean;
		/// How far the help lines reach beyond the dimension line.
		overhang: number;
		/// How far from the measured line the help lines begin, before their own lengths.
		helpLineDistance: number;
		/// How much longer each help line is towards the measured line, at the first point and
		/// at the second.
		helpLineLength1: number;
		helpLineLength2: number;
		/// The value as the text writes it, the unit after it, how many places the value is
		/// written with, and the character between whole and part.
		value: string;
		unit: string;
		decimals: number;
		decimalSeparator: string;
		/// The arrows at the start and the end: how wide each is and how far it reaches along
		/// the line, nought where there is none. The width of the line.
		startArrowWidth: number;
		startArrowLength: number;
		endArrowWidth: number;
		endArrowLength: number;
		lineWidth: number;
		/// The size of the text as laid out, before any turn, and its distances to the four
		/// sides of its frame.
		textWidth: number;
		textHeight: number;
		textLeftDistance: number;
		textUpperDistance: number;
		textRightDistance: number;
		textLowerDistance: number;
		/// Where the text stands along the line: -1 before the first point, 0 between the two, 1
		/// beyond the second, 2 where the measurement decides. Across it: -1 on the side away
		/// from the measured line, 0 on the dimension line, 1 on the side towards it, 2 where the
		/// measurement decides.
		textAlong: number;
		textAcross: number;
		/// Whether the text is turned a right angle, and whether it turns itself upside down
		/// where it would otherwise be read upside down.
		textTurnedRightAngle?: boolean;
		textTurnsItself?: boolean;
	}

	/// The style of an object that its primitives are drawn from. Each
	/// value is present only where the object has that style.
	export interface SlideObjectProperties {
		/// The color of the object's fill and of its line, as #rrggbb,
		/// where the fill and the line are solid. Absent for any other
		/// style.
		fillColor?: string;
		lineColor?: string;
	}

	/// The kinds of entries a text document page has besides the page itself: the frames of its
	/// layout, the border lines a table draws over its cells, the border lines of a frame, the
	/// background of a frame, and drawing objects. A background comes in the paint order before
	/// the objects that lie behind the text, and before the frame it belongs to.
	export type TextPageEntryKind =
		| 'header'
		| 'footer'
		| 'body'
		| 'column'
		| 'section'
		| 'footnotecontainer'
		| 'footnote'
		| 'table'
		| 'tableborders'
		| 'borders'
		| 'background'
		| 'row'
		| 'cell'
		| 'textframe'
		| 'notextframe'
		| 'fly'
		| 'shape';

	/// One drawable object on a slide, carrying its primitive tree.
	/// What a 3D scene that sits in no other scene is seen through. Matrices are 4x4, sixteen
	/// values row by row.
	export interface Scene3DView {
		/// The mapping of the unit square the scene is seen on onto the page, in twips, in
		/// canvas order.
		placement: number[];
		/// The steps from the space of the scene to that unit square, taken in this order. The
		/// depth runs from 0 at the front to 1 at the back.
		transformation: number[];
		orientation: number[];
		projection: number[];
		deviceToView: number[];
		perspective: boolean;
		shadeMode: number;
		twoSidedLighting?: boolean;
		/// the slant of the plane a 3D shadow falls on, in radians: 0, where absent, for a plane
		/// that faces the camera, more for a plane tipped back about the horizontal axis
		shadowSlant?: number;
		ambientLight: string;
		lights: { color: string; direction: number[]; specular?: boolean }[];
	}

	/// One polygon of a 3D primitive: its points as x, y and z one after another, and where
	/// given its normals and texture coordinates the same way.
	export interface Primitive3DPolygon {
		closed: boolean;
		points: number[];
		normals?: number[];
		textureCoordinates?: number[];
	}

	/// The one 3D primitive of a 3D object, in its own space. "transform" maps the unit
	/// geometry of the kind into the space of the object: the unit cube from 0 to 1, the unit
	/// sphere from -1 to 1 brought into 0 to 1, or the points of a polyPolygon as they are.
	export interface Primitive3D {
		type: string;
		transform?: number[];
		/// In a scene that comes as a primitive: the mapping of the object's space into the
		/// space of the scene, from the 3D groups it sits in. Absent where it is the identity.
		toScene?: number[];
		horizontalSegments?: number;
		verticalSegments?: number;
		polygons?: Primitive3DPolygon[];
		outline?: { closed: boolean; points: number[] }[];
		depth?: number;
		rotation?: number;
		diagonal?: number;
		backScale?: number;
		characterMode?: boolean;
		closeFront?: boolean;
		closeBack?: boolean;
		/// whether the normals of an extrusion or a body of rotation run smooth over its sides and
		/// over its lids
		smoothNormals?: boolean;
		smoothLids?: boolean;
		/// the size the texture of the fill spans, in hundredths of a millimetre
		textureSize?: number[];
		/// the fill, with the texture over the object in the form the 2D primitives send it: one
		/// of a gradient, a hatch and a picture, and a transparence gradient over any of them
		fill?: {
			color: string;
			transparence?: number;
			kind?: string;
			gradient?: GradientAttribute;
			hatch?: HatchAttribute;
			fillGraphic?: FillGraphicAttribute;
			alphaGradient?: GradientAttribute;
		};
		/// the look of the line, what differs from the defaults (LineLook)
		line?: LineLookValues;
		/// the look of the shadow, absent where there is none
		shadow?: ShadowLookValues;
		/// how the light falls on the object and how a texture lies on it
		surface?: {
			normalsKind?: number;
			normalsInvert?: boolean;
			textureProjectionX?: number;
			textureProjectionY?: number;
			textureKind?: number;
			textureMode?: number;
			doubleSided?: boolean;
			shadow3D?: boolean;
			textureFilter?: boolean;
			reducedLineGeometry?: boolean;
			material?: {
				color: string;
				specular: string;
				emission: string;
				specularIntensity: number;
			};
		};
	}

	/// Where an entry that only the view shows lies among the objects of the page.
	/// "behindObjects": over the background and the master page, behind the objects.
	/// "inFrontOfObjects": in front of every object.
	export type ViewOnlyPlace = 'behindObjects' | 'inFrontOfObjects';

	export interface SlideObject {
		/// Stable identity of the object: the engine's SdrObject unique
		/// id, unchanged across edits to the same object.
		id?: number;
		/// The name the object carries, empty where it has none.
		name?: string;
		/// The style of the object. Absent on a group, whose members
		/// carry their own, and where no style of the object is solid.
		properties?: SlideObjectProperties;
		/// The aids that mark out a placeholder: a dashed boundary around
		/// the area it occupies and, on a master page, the name of the
		/// area. They are drawn apart from the object's own content.
		aids?: Primitive[];
		/// "page" for the entry that stands for the slide itself: it is
		/// drawn first and holds the background, the page fill and the
		/// master page content, and its box is the slide.
		/// "texteditoverlay" for an entry that carries the text of a
		/// running text edit: it is drawn last, over the object it runs
		/// on, which hides its own text while the edit runs. There is one
		/// per view that is editing, and two of them can name the same
		/// object. Absent for a drawing object of a slide. Every entry of
		/// a text document page names its kind.
		kind?: 'page' | 'texteditoverlay' | TextPageEntryKind;
		/// Which view's text edit an entry of kind "texteditoverlay"
		/// carries, so a reader can tell its own from another user's.
		viewId?: number;
		/// Id of the group the object sits in, 0 for an object directly
		/// on the slide and -1 on the entry of kind "page", which sits
		/// under nothing, so a walk up the parents ends there. A group's
		/// members follow it in the object list and draw its content, so
		/// a group with members has no primitives of its own.
		parent?: number;
		/// False on an entry of a text document page that printing leaves out: a frame or a
		/// shape that is not set to print, and everything inside it. Absent on every other
		/// entry.
		printed?: boolean;
		/// Id of the layer the object is on.
		layer?: number;
		/// True for a placeholder that holds no content of its own yet.
		emptyPlaceholder?: boolean;
		/// The "texteditoverlay" entry that an edit just begun on an empty placeholder has,
		/// with its box, its mapping and its primitives. Absent on every other entry.
		emptyEdit?: SlideObject;
		/// Whether the object is one of the page's layout, a placeholder, which deleting empties
		/// or switches off rather than takes away.
		placeholder?: boolean;
		/// On the entry of kind "page" of a slide: the id of the master part
		/// the slide draws under itself. Absent when the page carries its
		/// master content inline.
		masterPartId?: VectorPartGuid;
		/// On the entry of kind "page" of a slide: the ids of the layers of
		/// its master the slide does not show. Absent when it shows them all.
		masterHiddenLayers?: number[];
		/// On an object of a slide: it is the slide's own copy of a master
		/// placeholder, rendered for this slide.
		masterContent?: boolean;
		/// On a master object: it is a layout prototype, or an empty
		/// placeholder with neither fill nor line.
		hiddenBehindSlide?: boolean;
		/// On a master object: its content differs per slide. Each slide
		/// carries its own copy of it, under this object's id.
		slideDependent?: boolean;
		/// True while a text edit is running on the object. It shows none of
		/// its own text then, and the entry of kind "texteditoverlay"
		/// carries what has been typed.
		textEdit?: boolean;
		/// Rectangle the object paints, in twips: the primitives' range,
		/// so it takes in the line width and a shadow.
		x?: number;
		y?: number;
		width?: number;
		height?: number;
		/// Mapping of the unit square onto the object, in twips, as the
		/// six canvas matrix values [a, b, c, d, e, f].
		transform?: number[];
		/// The handles that shape the object, empty for an object that has none of them.
		handles?: ObjectHandle[];
		/// For the page entry, the surface the page holds behind its
		/// objects: the fill the page or its master page carries. Absent
		/// when nothing covers the document background there, and on
		/// every other entry.
		backdrop?: string;
		/// The share of the document background that shows through the
		/// page's backdrop, from 0 to 1. Absent for a fill that covers it
		/// fully.
		backdropTransparency?: number;
		/// The path the object is drawn from, as the model holds it. Absent for an object
		/// that has no path of its own.
		path?: ObjectPathPolygon[];
		/// The paths the object travels along in a slide show, in the order they play. Absent
		/// for an object that moves along none.
		motionPaths?: ObjectMotionPath[];
		/// What kind of object it is, as the drawing layer numbers the kinds: 2 a line, 24 a
		/// connector, 25 a caption, 29 a measurement, 33 a custom shape, 34 a video or a sound,
		/// 35 a table.
		objectKind?: number;
		/// The geometry type of a custom shape, such as "rect", "ellipse" or
		/// "ooxml-rightArrow". Absent for any other object.
		shapeType?: string;
		/// True where the object is a diagram, which is a set of shapes the office lays out from
		/// data it holds beside them.
		isDiagram?: boolean;
		/// The file name ending of the picture the object holds, absent where it holds none.
		graphicExtension?: string;
		/// True while the document is being signed and a certificate has been chosen. The
		/// document is read-only then, and the object may still be moved and resized.
		signing?: boolean;
		/** For a picture: the size the graphic has by its own resolution, and the four amounts
		 * cropped away from it, left, top, right and bottom, all in twips of that size. The
		 * object's box is the window onto what is left. Absent for anything but a picture that
		 * shows a graphic.
		 */
		graphicChecksum?: number;
		/// How the graphic is turned over as it is drawn: bit 0 across, bit 1 down. Absent
		/// where it is drawn as it is.
		graphicMirror?: number;
		graphicWidth?: number;
		graphicHeight?: number;
		cropLeft?: number;
		cropTop?: number;
		cropRight?: number;
		cropBottom?: number;
		/** What may not be done to the object. Absent means it may: most objects allow
		 * everything, so only the refusals travel. Whether it may be moved and whether it may be
		 * made larger or smaller are each held against being changed on their own. Whether it may
		 * be turned is something the object answers about itself, and a media object will not.
		 */
		cannotBeMoved?: boolean;
		cannotBeResized?: boolean;
		cannotBeTurned?: boolean;
		/// True where the object allows a resize in ratio only: a text frame turned off the right
		/// angles, a shape turned at all. A selection holding one keeps the ratio as a whole.
		cannotBeResizedFreely?: boolean;
		/// True where the object may not be turned over, a media object for one.
		cannotBeMirrored?: boolean;
		/// True where the object cannot hold a shear at all, a text frame for one.
		cannotBeSheared?: boolean;
		/// The changes of a drag after which the object looks different than its picture turned,
		/// scaled or sheared, so a drag of such a change is shown from copies the engine changes:
		/// a shadow, 3D, fat lines, text, a custom shape. Absent where it has none.
		engineGhostFor?: ('turn' | 'scale' | 'shear')[];
		/// True where the object may not be turned over across or down as a whole, a text frame or
		/// a caption for one.
		cannotBeFlipped?: boolean;
		/// True where the object cannot be changed into curves, a measurement for one, and where
		/// every edge of the object is a curve already.
		cannotBeChangedToCurves?: boolean;
		/// True where the object cannot be changed into polygons.
		cannotBeChangedToPolygons?: boolean;
		/// True where the object cannot be changed into its contour.
		cannotBeChangedToContour?: boolean;
		/// True where the object, or a member of it, cannot be made a path or a polygon, so it
		/// cannot be combined, merged, subtracted, intersected or connected with others.
		cannotBeCombined?: boolean;
		/// True where the object is a path of two or more polygons, or a group of such paths.
		canBeSplit?: boolean;
		/// True where the object can be broken into its lines, a path of three points or more.
		canBeBrokenIntoLines?: boolean;
		/// True where the object draws a picture of shapes that can be taken apart into them: a
		/// metafile, an SVG or an OLE object.
		breaksIntoShapes?: boolean;
		/// True where the object is a 3D object that can be broken into flat shapes.
		canBeBrokenIn3D?: boolean;
		/// True where the object is or holds a 3D object.
		holds3D?: boolean;
		/// True where the object is a picture held as a bitmap, and true where it is held as a
		/// metafile or as vector data; an OLE object is both.
		holdsBitmap?: boolean;
		holdsMetafile?: boolean;
		/// True where the object, selected on its own, is shaped by its own handles alone and has
		/// no frame of eight around it, a measurement for one.
		handlesOfItsOwnOnly?: boolean;
		/// On a 3D scene that sits in no other scene: what it is seen through.
		scene3D?: Scene3DView;
		/// On a 3D object or a scene inside a scene: the mapping of its own space into the
		/// space of the scene holding it.
		transform3D?: number[];
		/// On a 3D object inside a scene: what it is made of, its one 3D primitive.
		primitives3D?: Primitive3D[];
		/// What shapes a measurement beyond its two points. Absent for any other object.
		measurement?: ObjectMeasurement;
		/// What lays out the tail of a caption. Absent for any other object.
		caption?: ObjectCaption;
		/** What a part of a chart active in place allows, for a part the chart selects on its
		 * own: multiClick where a first click selects the part holding it and only the next one
		 * this part, as a data point in its series; draggable, resizable and rotatable as the
		 * chart allows. Absent for any object that is no such part.
		 */
		chartPart?: {
			multiClick?: boolean;
			draggable?: boolean;
			resizable?: boolean;
			rotatable?: boolean;
			/// A press on the part takes the part holding it, as the chart takes the diagram for
			/// a press on its wall.
			pressTakesHolder?: boolean;
			/// For a part dragged its own way, a pie segment out of its pie: the way a drag of the
			/// whole offset takes, across and down in twips, and the offset it stands at now, a
			/// share between 0 and 1.
			dragAlong?: number[];
			/// For a part that can be neither moved nor resized, the places the chart marks it
			/// with, the data points of a series or the single labels of its data labels, in
			/// twips. Absent where the chart marks the part by its frame.
			marks?: { x: number; y: number }[];
		};
		/** Where the chart's own keys go from a part of a chart active in place, by ids: next and
		 * previous are the parts of its level going round, inside the first part a level down,
		 * outside the part a level up; first marks the first part of the top level, where the
		 * chart starts. Absent for any object the keys do not go to, and a link absent where
		 * there is none.
		 */
		chartKeys?: {
			next?: number;
			previous?: number;
			inside?: number;
			outside?: number;
			first?: boolean;
			/// what the status bar says while the part is selected, as the chart words it
			text?: string;
		};
		gluePoints?: ObjectGluePoint[];
		/** The four glue points the object has at the middles of its sides - the upper, the
		 * right, the lower and the left one - where they lie on the object, as gluePoints are
		 * given. The object places them itself, turned and sheared with it on some objects, put
		 * out by half its line on others. Absent for a connector.
		 */
		sideGluePoints?: ObjectPlace[];
		/// True for a connector whose first end is tied to an object, and the same for its last
		/// end. Absent for anything that is not a connector, and for an end that is free.
		tiedAtStart?: boolean;
		tiedAtEnd?: boolean;
		/// The id of the object a tied end holds on to. Absent for a free end, and for anything
		/// that is not a connector.
		tiedToAtStart?: number;
		tiedToAtEnd?: number;
		/// The numbers a connector's run between its two ends is worked out from. Absent for
		/// anything that is not a connector.
		routing?: ConnectorRouting;
		/// The look of a connector's line with its arrows, what differs from the defaults
		/// (LineLook). Absent for a connector that draws no line, and for anything that is not
		/// a connector.
		line?: LineLookValues;
		/// The look of a connector's shadow. Absent for a connector that casts none, and for
		/// anything that is not a connector.
		shadow?: ShadowLookValues;
		/** The points someone added to the object for a connector to tie itself to, where they
		 * lie on the object: 0 and 0 is its upper left corner and 1 and 1 its lower right one, so
		 * a point follows the object wherever it goes and however it is turned. Absent for an
		 * object that was given none, and then the four middles of the sides of its box are what
		 * a connector can reach for.
		 *
		 * keepsItsDistance is true for a point the object holds as a distance of its own rather
		 * than as a share of its size: making the object larger leaves such a point where it is,
		 * so its place on the object changes.
		 */
		primitives?: Primitive[];
		/// Set on an entry that only the view shows, such as the grid of the page. The document
		/// does not hold it and the engine never sends it. It is drawn in the edit view and
		/// nowhere else, and it is not part of the order of the page. The value is where it lies
		/// among the objects. Absent on every object of the document.
		viewOnly?: ViewOnlyPlace;
	}

	/// The id of the "texteditoverlay" entry that carries the text edit of the view. It is
	/// below the id of every drawing object.
	export function textEditEntryId(viewId: number): number {
		return -2 - viewId;
	}
}
