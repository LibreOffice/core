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
	A mark beyond the handle that turns or shears the selection: a triangle at an angle the handle
	can be taken to, pointing to the middle, which the handle snaps to while the mouse is on it.
	It stands at nought and gives no turn or no slant in one movement.
*/
interface AngleMark {
	/// The angle the handle snaps to while the mouse is on the mark, as the interaction counts
	/// it.
	angle: number;
	/// The three corners of the triangle, in twips: its tip first, the one nearest the middle.
	corners: cool.Point[];
	/// What is written in it.
	label: string;
}

/// A change of the objects that went out to the engine.
interface SentChange {
	/// The change laid over the objects as they are drawn now.
	change: cool.Matrix2D;
	/// The ticket of the message that carries the change, or null where that message was not
	/// numbered.
	ticket: cool.InputTicket | null;
}

/*
	One thing a person does to a selection between taking hold of it and letting go: scaling it
	by a handle, turning it, moving it, moving a point of a path. It begins when it is made,
	follows the mouse while it moves, and either finishes, which tells the engine what it did,
	or is called off, which tells it nothing.

	While it runs it says two things about itself: the transformation it stands for, which draws
	the objects as they would look, and where the handles stand, which draws them along with it.
	Both are worked out in the client, so nothing is asked of the engine until the end.
*/
/// The 3D objects of one scene an interaction changes, and the 3D transforms it gives the scene
/// and its objects so far.
interface Changed3D {
	data: cool.VectorPrimitivesData;
	sceneId: number;
	objectIds: number[];
	transforms: Map<number, cool.Matrix3D>;
}

/*
	What a drag does to the objects on the page: one change all of them share, or a change for
	each selected object of its own, which the objects inside it take along, as the members of a
	group do. A change is a mapping laid over the one the object is drawn by.
*/
class ObjectChange {
	private readonly forAll: cool.Matrix2D | null;
	private readonly forEach: Map<number, cool.Matrix2D> | null;

	private constructor(
		forAll: cool.Matrix2D | null,
		forEach: Map<number, cool.Matrix2D> | null,
	) {
		this.forAll = forAll;
		this.forEach = forEach;
	}

	/// the change all objects share
	public static sharedBy(matrix: cool.Matrix2D): ObjectChange {
		return new ObjectChange(matrix, null);
	}

	/// a change for each of those objects, by object id
	public static ownFor(changes: Map<number, cool.Matrix2D>): ObjectChange {
		return new ObjectChange(null, changes);
	}

	/// the change of that kind, or the one that matrix is for all
	public static from(change: cool.Matrix2D | ObjectChange): ObjectChange {
		return change instanceof ObjectChange ? change : (
				ObjectChange.sharedBy(change)
			);
	}

	/// the change all objects share, or null where each has its own
	public shared(): cool.Matrix2D | null {
		return this.forAll;
	}

	/// the change of that object: its own, or that of the object it lies in which has one;
	/// null for an object no change reaches
	public of(objectId: number): cool.Matrix2D | null {
		if (this.forAll) return this.forAll;
		for (
			let at: number | undefined = objectId, guard = 0;
			at !== undefined && guard < 100;
			at = RenderGeometrySection.parentOf(at), ++guard
		) {
			const own = this.forEach?.get(at);
			if (own) return own;
		}
		return null;
	}
}

abstract class SelectionInteraction {
	/// The copies the engine holds while the drag runs, where the drag shows the objects from
	/// them; null where it shows them by itself.
	protected clones: CloneInteraction | null = null;

	/// What is selected: it knows the objects, their handles and the middle of them.
	protected selection: SelectionSection;

	constructor(selection: SelectionSection) {
		this.selection = selection;
	}

	/*
		The vector from the place the press landed on to the place of the handle it took hold of,
		in twips. A drag puts what the handle names where the mouse is, so a press a little beside
		the middle of a handle would move it by that much on the very first step. Adding the
		vector back gives the place the handle itself stands at, so a drag sets off from there and
		follows the mouse from there on. It is the same from the first step to the last and
		carries no sign to be turned over, so a mirror, a kept ratio and the snap all need to know
		nothing of it.
	*/
	private fromThePressToTheHandle: cool.Point = new cool.Point(0, 0);

	/// Takes in where inside its handle the press landed.
	public tookHoldAt(press: cool.SimplePoint, handle: SelectionHandle): void {
		this.fromThePressToTheHandle = new cool.Point(
			handle.point.x - press.x,
			handle.point.y - press.y,
		);
	}

	/// The place the handle is led to for a mouse at that point, in twips.
	protected led(to: cool.SimplePoint): cool.SimplePoint {
		return new cool.SimplePoint(
			to.x + this.fromThePressToTheHandle.x,
			to.y + this.fromThePressToTheHandle.y,
		);
	}

	/// Follows the mouse to that point in the document.
	public abstract move(to: cool.SimplePoint, event?: MouseEvent): void;

	/// Ends it where the mouse is, and hands the engine what it did.
	public abstract finish(to: cool.SimplePoint, event?: MouseEvent): void;

	/// Whether copies the engine changed for it are there to be drawn.
	public showsCopies(): boolean {
		return !!this.clones && this.clones.ids().length > 0;
	}

	/// Whether it goes without copies of the engine: they are switched off, or came too late for
	/// it.
	public goesWithoutCopies(): boolean {
		return (
			!CloneInteraction.enabled() || (!!this.clones && this.clones.hasGivenUp())
		);
	}

	/// Ends it with nothing done, so the selection stands as it stood.
	public cancel(): void {
		this.clones?.cancel();
	}

	/*
		The transformation it stands for now, laid over the objects as they are drawn. Nothing while
		it stands for none, and then the objects are drawn where they are.
	*/
	public transformation(): cool.Matrix2D | null {
		return null;
	}

	/*
		The transformation the objects are drawn through while it runs, as a picture of what it
		would do. The same as the transformation it stands for, unless what it does is not a
		change of the objects' drawing - a crop moves the window, not the picture - and then
		nothing, so that the objects are drawn as they are.
	*/
	public ghostTransformation(): cool.Matrix2D | null {
		return this.transformation();
	}

	/// Those handles through a change of each object: the handles of each object go with their
	/// own object, those of the selection as a whole stay.
	protected static handlesOfEachObject(
		known: SelectionHandle[],
		change: ObjectChange | null,
	): SelectionHandle[] {
		if (!change) return known;

		return ObjectHandles.facedAwayFromTheirOwnPlaces(
			known.map((handle: SelectionHandle) => {
				const matrix =
					handle.of !== undefined ? change.of(handle.of) : undefined;
				return matrix ?
						{
							...handle,
							point: matrix.apply(handle.point.x, handle.point.y).round(),
						}
					:	handle;
			}),
		);
	}

	/// The change the objects are drawn through while it runs: the ghost transformation for all
	/// of them, unless each object is changed in its own way.
	public ghostChange(): ObjectChange | null {
		const matrix = this.ghostTransformation();
		return matrix ? ObjectChange.sharedBy(matrix) : null;
	}

	/// The ticket of the message that carries the ghost transformation to the engine. Null
	/// before the finish, where the finish sent no such message, and where the message was not
	/// numbered. An interaction with no ghost transformation has none.
	protected sentWith: cool.InputTicket | null = null;

	public ticketOfTheChange(): cool.InputTicket | null {
		return this.sentWith;
	}

	/// Whether it crops rather than scales: the window onto a picture moves, the picture stays.
	public isACrop(): boolean {
		return false;
	}

	/// Where the handles stand while it runs, from where they stand when nothing runs.
	public handles(known: SelectionHandle[]): SelectionHandle[] {
		return known;
	}

	/*
		Whether the view scrolls on by itself while the mouse stands near its edge. Carrying the
		objects does: the mouse leads them and the page has to come along. A drag that is led by
		a handle does not, because the handle follows the mouse on the page, and a page that
		moves under a mouse standing still would run away with it.
	*/
	public scrollsWithTheMouse(): boolean {
		return false;
	}

	/// The handle it has hold of, for the ones that are led by a handle. Nothing for the others.
	public handleHeld(): SelectionHandle | null {
		return null;
	}

	/// The point it is being led by, in twips, which the view keeps in sight. Nothing where it
	/// is led by no single point.
	public leadingPoint(): cool.SimplePoint | null {
		return null;
	}

	/*
		The path the objects would be drawn along, where what the interaction does is not a
		transformation of them and so cannot be shown by drawing them through one. It is drawn
		as a thin line while the interaction runs. Nothing where there is nothing to show that
		way.
	*/
	public outline(): cool.ObjectPathPolygon[] | null {
		return null;
	}

	/*
		The 3D objects of a scene it changes in 3D, with the 3D transforms they have so far: what
		a client that draws 3D itself shows of them while it runs. Nothing for an interaction
		that changes nothing in 3D, or before it changed anything.
	*/
	public changedIn3D(): Changed3D | null {
		return null;
	}

	/// The same for an interaction that may change several scenes at once, one for each scene.
	public changesIn3D(): Changed3D[] {
		const one = this.changedIn3D();
		return one ? [one] : [];
	}

	/// Whether it takes a key of its own while it runs, which then does what it does there and
	/// goes no further. No key for most of them.
	public takesTheKey(_event: KeyboardEvent): boolean {
		return false;
	}

	/// The marks drawn while the interaction runs. None for most of them.
	public marks(): AngleMark[] {
		return [];
	}

	/// What is written beside the mouse while the interaction runs, such as the angle a turn has
	/// reached. Nothing for most of them.
	public reading(): string | null {
		return null;
	}

	/// An angle in radians as it is written, in whole degrees.
	protected static degreesOf(angle: number): string {
		return String(Math.round((angle * 180) / Math.PI)) + '\u00B0';
	}

	/// An angle brought into the turn from minus half a turn to half a turn, in radians.
	protected static normalAngle(angle: number): number {
		const full = Math.PI * 2;
		const inside = (((angle + Math.PI) % full) + full) % full;
		return inside - Math.PI;
	}

	/// The angle of the first mark the mouse is on, or the angle given where it is on none.
	protected static heldToTheMarks(
		angle: number,
		marks: AngleMark[],
		mouse: cool.SimplePoint,
	): number {
		for (const mark of marks)
			if (SelectionInteraction.inside(mark.corners, mouse)) return mark.angle;
		return angle;
	}

	/// Whether the point, in twips, lies on that mark.
	public static isOnTheMark(mark: AngleMark, point: cool.SimplePoint): boolean {
		return SelectionInteraction.inside(mark.corners, point);
	}

	/// Whether the point lies inside the triangle with those corners.
	private static inside(
		corners: cool.Point[],
		point: cool.SimplePoint,
	): boolean {
		const sides = corners.map((corner: cool.Point, at: number) => {
			const next = corners[(at + 1) % corners.length];
			return (
				(next.x - corner.x) * (point.y - corner.y) -
				(next.y - corner.y) * (point.x - corner.x)
			);
		});
		return sides.every((side) => side >= 0) || sides.every((side) => side <= 0);
	}

	/*
		The mark for that angle, at that angle from the middle: twice the size of a handle, with its
		tip as far beyond the circle the handle runs on as the handle stands beyond the selection,
		and what it stands for written inside it. The radius is the handle's distance from the
		middle, in twips.
	*/
	protected static markAt(
		middle: cool.SimplePoint,
		radius: number,
		at: number,
		angle: number,
		label: string,
	): AngleMark {
		const twips = app.pixelsToTwips;
		const size = 2 * ShapeHandlesSection.handleSize() * twips;
		const beyond = radius + TurningHandle.distance * app.dpiScale * twips;

		const out = new cool.Point(Math.cos(at), Math.sin(at));
		const across = new cool.Point(-out.y, out.x);
		const tip = new cool.Point(
			middle.x + out.x * beyond,
			middle.y + out.y * beyond,
		);
		const base = tip.add(out.multiplyBy(size));

		return {
			angle: angle,
			corners: [
				tip,
				base.add(across.multiplyBy(size * 0.5)),
				base.subtract(across.multiplyBy(size * 0.5)),
			],
			label: label,
		};
	}
}
