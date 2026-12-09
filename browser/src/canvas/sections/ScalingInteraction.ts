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

/*
	Scaling the selection by one of the eight handles that frame it. The shape it leads to is
	worked out from the shape it started with and where the mouse is, and everything it shows -
	the objects and every handle - goes through the one transformation that leads from the one
	shape to the other.
*/
class ScalingInteraction extends SelectionInteraction {
	/// The handle that was taken hold of.
	protected handle: SelectionHandle;

	/// The shape the selection had when it began: a middle, a width, a height and an angle.
	private shapeAtStart: any;

	/// The shape it would leave behind, null until the mouse has moved.
	private reached: any = null;

	/// Whether the drag keeps the shape of the object, which a held Shift asks for.
	protected keepsRatio: boolean = false;

	/// Where the drag has taken the handle, in twips, null until the mouse has moved.
	protected at: cool.SimplePoint | null = null;

	/*
		Whether the drag goes exactly where it is told. One led by the mouse lines up with other
		things on the page as it goes and keeps the shape of the object while Shift is held; a
		step from the keyboard does neither, it goes as far as the key says along the one axis
		the key names, and Shift is what makes the step a large one.
	*/
	protected exact: boolean = false;

	/// Whether the drag stops a hair short of the opposite side rather than crossing it and
	/// turning the object over. A crop does: a window cannot be turned inside out.
	protected keepsItsFacing: boolean = false;

	/*
		How far the handle stands inside the outer edge of what it scales, in core pixels, one
		number per axis. The other objects of the page are lined up with by their outer edges,
		outline and all, while a handle sits on the edge the outline is drawn round, so the edge
		this far out from the handle is what snaps.
	*/
	protected edgeToHandle: number[];

	constructor(
		selection: SelectionSection,
		handle: SelectionHandle,
		shapeAtStart: any,
	) {
		super(selection);

		this.handle = handle;
		this.shapeAtStart = shapeAtStart;
		this.edgeToHandle = ScalingInteraction.insideTheEdge(
			selection,
			handle,
			shapeAtStart,
		);
	}

	/*
		How far the handle stands inside the outer edge of the selection on each axis, in core
		pixels. A handle in the middle of a side has no edge of its own across that side, and a
		turned object has no outer edge that follows the handle, so those count nothing.
	*/
	private static insideTheEdge(
		selection: SelectionSection,
		handle: SelectionHandle,
		shapeAtStart: any,
	): number[] {
		if (!shapeAtStart || shapeAtStart.angleRadian) return [0, 0];

		const corner = selection.selectionCorner();
		const size = selection.selectionSize();
		const at = [
			handle.point.x * app.twipsToPixels,
			handle.point.y * app.twipsToPixels,
		];

		return [0, 1].map((axis: number) => {
			const near = at[axis] - corner[axis];
			const far = at[axis] - (corner[axis] + size[axis]);
			const reach = size[axis] / 4;

			if (Math.abs(near) <= Math.abs(far))
				return Math.abs(near) < reach ? near : 0;
			return Math.abs(far) < reach ? far : 0;
		});
	}

	/*
		The handles that keep a length of their own, laid out again on the object as the drag
		leaves it rather than carried along with it. The corner radius of a rectangle is such a
		handle: the radius stays the size it is while the object grows.
	*/
	private keptAsTheyAre(
		known: SelectionHandle[],
		mapped: SelectionHandle[],
	): SelectionHandle[] {
		const transform = this.onTheSquare();
		const matrix = this.transformation();
		if (!transform || !matrix) return mapped;

		const becomes = transform.then(matrix);

		return mapped.map((one: SelectionHandle, at: number) => {
			const place = ObjectHandles.keptAlongItsRail(
				one.rails,
				known[at]?.point ?? one.point,
				transform,
				becomes,
			);

			return place ? { ...one, point: place } : one;
		});
	}

	/*
		Whether the drag keeps the shape of the object for those keys: the rule a scale has,
		where a picture keeps its ratio unless Shift says otherwise. A crop asks the other way
		round, since it is not a change of the picture but of the window onto it.
	*/
	protected ratioKept(event: MouseEvent): boolean {
		return HandleScaling.keepsRatio(event, false);
	}

	/// Makes the drag one that goes exactly where it is told.
	public exactlyAsTold(): ScalingInteraction {
		this.exact = true;

		return this;
	}

	/*
		Whether the objects keep the way they face through this drag, which a crop does. Any
		object may be scaled past its other side, as in the office: one that may not be mirrored,
		as a text frame, is laid out the right way round again by the engine.
	*/
	private facingKept(): boolean {
		return this.keepsItsFacing;
	}

	/// The shape the mouse at that point leads to. Its width or its height counts backwards where
	/// the drag took a side past the one opposite it.
	private shapeFor(to: cool.SimplePoint): any {
		return HandleScaling.shapeAfterDrag(
			to.clone(),
			this.shapeAtStart,
			this.handle.kind,
			this.keepsRatio,
		);
	}

	/// The objects the drag works out its scale for: all that are selected.
	protected objectsItScales(): number[] {
		return this.selection.selectedObjects();
	}

	public move(to: cool.SimplePoint, event: MouseEvent): void {
		if (!ObjectHandles.canBeResized(this.objectsItScales())) return;
		if (!this.shapeAtStart) return;

		/*
			Whether the drag keeps the ratio. A selection with an object in it that allows no free
			resize, or that cannot shear and stands turned in the box, keeps it whatever the keys
			say. Any other goes by the keys. A key step has no Shift for this, so it keeps the
			ratio only where it must.
		*/
		const always = ObjectHandles.keepsTheRatioAlways(this.objectsItScales());
		this.keepsRatio = always || (!this.exact && this.ratioKept(event));

		// The drag leads the handle, so it goes to where the handle stands for this mouse point
		// and not to the mouse point itself.
		const led = this.led(to);

		this.at = led.clone();
		this.reached = this.shapeFor(led);

		if (!this.exact) {
			// What may snap to another object of the page is the outer edge at the handle being
			// dragged, taken where the drag has it now.
			const dragged = this.draggedHandle();
			if (dragged)
				this.selection.lookForASnap(dragged, event, this.edgeToHandle);

			// The snap is applied while the drag runs, so that what is drawn and where the
			// handles stand are the one thing, and letting go changes nothing again.
			this.applyTheSnap(led, event);
		}

		this.clones = CloneInteraction.followTheMapping(
			this.clones,
			this.selection.selectedObjects(),
			this.ghostChange(),
			'scale',
			() => this.selection.redraw(),
		);
		this.selection.redraw();
	}

	/*
		Applies the snap: the drag is moved from where the mouse is onto whatever it lined up with
		on the page. One way can snap while the other does not, so each is taken from the line
		where it found one and from the mouse where it did not. What lines up is the outer edge, so
		the handle stays as far inside the line as it stood inside that edge. A drag that keeps the
		shape of the object has only one number to give, so the handle is taken along the drag
		until that edge meets the line instead.
	*/
	private applyTheSnap(to: cool.SimplePoint, _event: MouseEvent): void {
		const snapped = this.selection.snappedTo();
		if (!snapped || (snapped[0] === null && snapped[1] === null)) return;

		if (this.keepsRatio) {
			// Where the dragged handle stands for a mouse point, in core pixels, with the drag
			// taken there.
			const handleAt = (point: cool.SimplePoint): number[] | null => {
				this.at = point.clone();
				this.reached = this.shapeFor(point);
				const dragged = this.draggedHandle();
				return dragged ?
						[
							dragged.point.x * app.twipsToPixels - this.edgeToHandle[0],
							dragged.point.y * app.twipsToPixels - this.edgeToHandle[1],
						]
					:	null;
			};
			handleAt(HandleScaling.ontoTheLine(handleAt, to, snapped));
			return;
		}

		const at = cool.SimplePoint.fromCorePixels([
			snapped[0] !== null ? snapped[0] + this.edgeToHandle[0] : to.pX,
			snapped[1] !== null ? snapped[1] + this.edgeToHandle[1] : to.pY,
		]);

		this.at = at.clone();
		this.reached = this.shapeFor(at);
	}

	/*
		The drag ends by handing the engine the change itself, which is the one the objects were
		drawn with while it ran. Naming the handle instead would leave the engine to work the
		change out again from where that handle was let go, and for a turned object the two do not
		meet: a scale along one side of a turned object shears it, and the way an object holds its
		shear is not the way it is drawn.
	*/
	public finish(to: cool.SimplePoint, event: MouseEvent): void {
		if (!this.shapeAtStart) return;

		// The snap has been applied all through the drag, so letting go only hands over what is
		// drawn.
		this.move(to, event);

		// the copies go first, so the change handed over goes to the objects
		this.clones?.end();

		const change = this.ghostChange();
		if (change)
			this.sentWith = SelectionSection.sendTransform(
				this.selection.selectedObjects(),
				change,
				'scale',
			);
	}

	/// The handle being dragged, where the drag has it now.
	private draggedHandle(): SelectionHandle | undefined {
		return this.handles(this.selection.knownHandles()).find(
			(one: SelectionHandle) => one.name === this.handle.name,
		);
	}

	public leadingPoint(): cool.SimplePoint | null {
		const dragged = this.draggedHandle();

		return dragged ?
				new cool.SimplePoint(dragged.point.x, dragged.point.y)
			:	null;
	}

	/*
		The mapping that takes a square onto what is being scaled: the object's own mapping where
		one object is selected, and the box that frames them where several are. A box that frames
		several objects stands upright, so its mapping only says where it is and how large it is.
	*/
	protected onTheSquare(): cool.Matrix2D | null {
		const square = this.selection.squareNow();
		if (square) return square;

		const objects = this.selection.selectedObjects();
		if (objects.length === 1)
			return RenderGeometrySection.transformOf(objects[0]);

		const handles = this.selection.knownHandles();
		const upperLeft = handles.find((one: SelectionHandle) => one.kind === '1');
		const lowerRight = handles.find((one: SelectionHandle) => one.kind === '8');
		if (!upperLeft || !lowerRight) return null;

		const width = lowerRight.point.x - upperLeft.point.x;
		const height = lowerRight.point.y - upperLeft.point.y;
		if (!width || !height) return null;

		return new cool.Matrix2D(
			width,
			0,
			0,
			height,
			upperLeft.point.x,
			upperLeft.point.y,
		);
	}

	/*
		What the drag does to a single object, worked out on the object's own square: the handle
		that was taken hold of is at a corner of that square and the one facing it stays where it
		is, so the drag says how much larger the object becomes along each of its own two axes.
		Turning, shearing and mirroring are all in the mapping already, so none of them has to be
		worked out again, and nothing passes through a whole twip or a whole pixel on the way,
		which is what let a shear collect over a run of key presses.
	*/
	private onTheSquareTransformation(
		transform: cool.Matrix2D,
	): cool.Matrix2D | null {
		const step = this.stepOnTheSquare(transform);
		return step ?
				ScalingInteraction.scaledOnTheSquare(
					transform,
					step.across,
					step.down,
					step.stays,
				)
			:	null;
	}

	/*
		How much larger the drag makes the object of that mapping along each of its own two axes,
		and the place on its square that stays where it is. Nothing before the mouse has moved.
	*/
	protected stepOnTheSquare(
		transform: cool.Matrix2D,
	): { across: number; down: number; stays: cool.Point } | null {
		const mine = ObjectHandles.placeOfKind(this.handle.kind);
		if (!mine || !this.at) return null;

		const back = transform.invert();
		if (!back) return null;

		const asked = back.apply(this.at.x, this.at.y);

		// The place that stays where it is, which is the one facing the handle across the middle
		// of the square.
		const stays = new cool.Point(1 - mine.x, 1 - mine.y);

		/*
			How much larger the object becomes along one of its own axes: how far the mouse is
			from the place that stays, against how far the handle was. A hair rather than nothing,
			so that what the object is given can be undone, and the way it faces is kept while the
			hair is taken. The size is how long the axis is on the page.
		*/
		const along = (
			handleAt: number,
			staysAt: number,
			askedAt: number,
			size: number,
		): number => {
			if (handleAt === 0.5) return 1;

			const reached = (askedAt - staysAt) / (handleAt - staysAt);
			const hair = size ? 10 / size : 0.001;

			// No one step scales an object a thousandfold. A step worked out on a stale state
			// that was a hair high could ask for it, and the engine cannot even work out what
			// to invalidate for a mapping like that.
			const most = 1000;

			if (this.facingKept()) return Math.min(Math.max(reached, hair), most);

			return (
				Math.sign(reached || 1) *
				Math.min(Math.max(Math.abs(reached), hair), most)
			);
		};

		let across = along(mine.x, stays.x, asked.x, transform.lengthOfXAxis());
		let down = along(mine.y, stays.y, asked.y, transform.lengthOfYAxis());

		// Keeping the shape of the object means the same step on both axes, which is the larger
		// of the two the drag asks for. Each of them keeps the way it faces.
		if (this.keepsRatio) {
			const both = Math.max(
				mine.x === 0.5 ? 0 : Math.abs(across),
				mine.y === 0.5 ? 0 : Math.abs(down),
			);
			across = Math.sign(across) * both;
			down = Math.sign(down) * both;
		}

		return { across: across, down: down, stays: stays };
	}

	/// The change of the page that scales the object of that mapping by that much along each of
	/// its own axes, about that place on its square.
	public static scaledOnTheSquare(
		transform: cool.Matrix2D,
		across: number,
		down: number,
		stays: cool.Point,
	): cool.Matrix2D | null {
		const back = transform.invert();
		if (!back) return null;

		// Back onto the square, scaled there about the place that stays, and onto the page again.
		const onTheSquare = cool.Matrix2D.IDENTITY.translate(-stays.x, -stays.y)
			.scale(across, down)
			.translate(stays.x, stays.y);

		return back.then(onTheSquare).then(transform);
	}

	public transformation(): cool.Matrix2D | null {
		const transform = this.onTheSquare();
		if (transform) return this.onTheSquareTransformation(transform);

		const from = this.shapeAtStart;
		const to = this.reached;
		if (!from || !to || !from.width || !from.height) return null;

		/*
			A drag that takes a side past the one opposite it says so in the change, as a length
			that counts backwards. What that comes to is the object's own business: one drawn
			along an outline of its own turns the outline over, a custom shape marks itself as
			facing the other way, and one drawn from a rectangle does what the office does with
			it, which is the same road this takes.
		*/
		const across = to.width / from.width;
		const down = to.height / from.height;

		// A hair rather than nothing, so that what the object is given can be undone, and the
		// way it faces is kept while the hair is taken.
		const least = app.twipsToPixels * 10;
		const wide =
			Math.sign(across || 1) * Math.max(Math.abs(across), least / from.width);
		const high =
			Math.sign(down || 1) * Math.max(Math.abs(down), least / from.height);

		// From the middle it started at, upright, scaled along its own two directions, turned
		// back and on to the middle it reached.
		return cool.Matrix2D.IDENTITY.translate(-from.center.x, -from.center.y)
			.rotateAround(0, 0, from.angleRadian)
			.scale(wide, high)
			.rotateAround(0, 0, -from.angleRadian)
			.translate(to.center.x, to.center.y);
	}

	/*
		Where the handles stand while the selection is scaled: every one of them through the
		transformation the drag stands for, which is the state the objects would be in when it
		ends. The eight that frame the selection land exactly where they belong, since they are
		the corners and the sides of that state, and the drawing of the objects goes through the
		very same transformation, so the two can never disagree. A handle that does not travel
		with the object that way is laid out afterwards by the rule of its own kind.
	*/
	public handles(known: SelectionHandle[]): SelectionHandle[] {
		const matrix = this.transformation();
		if (!matrix) return known;

		const mapped = known.map((handle: SelectionHandle) =>
			this.selection.keepsItsPlace(handle) ?
				handle
			:	{
					...handle,
					point: matrix.apply(handle.point.x, handle.point.y).round(),
				},
		);

		// A scale can turn the selection over, and the axes turn with it, so the way each of the
		// eight faces is worked out again from where they stand now.
		return ObjectHandles.facedAwayFromTheirPlaces(
			this.keptAsTheyAre(known, mapped),
		);
	}
}

/*
	Scaling each of several selected objects by the eight of one of them. The drag is worked out on
	the object whose handle was taken, as for that object alone, and every other object is given
	the same change of length along its own axes, on the same sides, its opposite side staying
	where it is. Where the ratio is kept, the length along the side that leads is the same for all
	and each object keeps its own ratio. An object that cannot be resized stays as it is.
*/
class EachScalingInteraction extends ScalingInteraction {
	/// the object whose handle was taken
	private grabbed: number;

	constructor(
		selection: SelectionSection,
		handle: SelectionHandle,
		shapeAtStart: any,
		grabbed: number,
	) {
		super(selection, handle, shapeAtStart);
		this.grabbed = grabbed;
		// the edge of the selection says nothing about the edge of this one object
		this.edgeToHandle = [0, 0];
	}

	protected objectsItScales(): number[] {
		return [this.grabbed];
	}

	protected onTheSquare(): cool.Matrix2D | null {
		return RenderGeometrySection.transformOf(this.grabbed);
	}

	/// No one change of the page says a scale of each object along its own axes.
	public transformation(): cool.Matrix2D | null {
		return null;
	}

	public ghostChange(): ObjectChange | null {
		const square = this.onTheSquare();
		const step = square ? this.stepOnTheSquare(square) : null;
		const mine = ObjectHandles.placeOfKind(this.handle.kind);
		if (!square || !step || !mine) return null;

		// the lengths the grabbed object gains along its own two axes, in twips
		const wider = (step.across - 1) * square.lengthOfXAxis();
		const higher = (step.down - 1) * square.lengthOfYAxis();
		// a side handle across leads with the width, one up or down with the height
		const leadsAcross = mine.x !== 0.5;

		const changes = new Map<number, cool.Matrix2D>();
		for (const objectId of this.selection.selectedObjects()) {
			if (!ObjectHandles.canBeResized([objectId])) continue;
			const mapping = RenderGeometrySection.transformOf(objectId);
			if (!mapping) continue;

			let across = step.across;
			let down = step.down;
			if (objectId !== this.grabbed) {
				const width = mapping.lengthOfXAxis();
				const height = mapping.lengthOfYAxis();
				if (!width || !height) continue;

				if (this.keepsRatio || ObjectHandles.keepsTheRatioAlways([objectId])) {
					across = leadsAcross ? 1 + wider / width : 1 + higher / height;
					down = across;
				} else {
					across = mine.x === 0.5 ? 1 : 1 + wider / width;
					down = mine.y === 0.5 ? 1 : 1 + higher / height;
				}

				// a hair rather than nothing, so that what the object is given can be undone
				across = EachScalingInteraction.atLeastAHair(across, width);
				down = EachScalingInteraction.atLeastAHair(down, height);
			}

			const change = ScalingInteraction.scaledOnTheSquare(
				mapping,
				across,
				down,
				step.stays,
			);
			if (change) changes.set(objectId, change);
		}
		return changes.size ? ObjectChange.ownFor(changes) : null;
	}

	/// the scale, or a hair of the length that keeps the way it faces where it comes near nought
	private static atLeastAHair(scale: number, length: number): number {
		const hair = 10 / length;
		return Math.abs(scale) < hair ? Math.sign(scale || 1) * hair : scale;
	}

	public handles(known: SelectionHandle[]): SelectionHandle[] {
		return SelectionInteraction.handlesOfEachObject(known, this.ghostChange());
	}
}
