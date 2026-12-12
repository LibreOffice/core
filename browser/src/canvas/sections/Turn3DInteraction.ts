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

/// One object a turn in 3D turns, with the transforms its turn is worked out through.
interface TurnedIn3D {
	id: number;
	/// its own 3D transform before the turn
	before: cool.Matrix3D;
	/// the transforms of the scenes it lies in, and their inverse
	outer: cool.Matrix3D;
	outerInverse: cool.Matrix3D;
}

/*
	A turn in 3D of a scene that sits in no other, or of the 3D objects selected inside an entered
	one, by a drag of the handle in the middle, as the office turns them: a drag across the whole
	width of what is selected turns by a quarter about one axis, one down its whole height by a
	quarter about the other. They turn about the place the handle stands at, at the depth of the
	middle of the objects, in the space the camera looks from, so the turn looks the same however
	the scene is turned already.

	The angles count from where the drag began, as a 3D object has no angle from upright of its
	own. Ctrl, Shift and Alt snap each of them to the steps they snap a turn to; Space switches
	the pair of axes, as a click on the handle does. While it runs the lines of the objects are
	drawn turned, through the view the engine will give the scene. At the end the engine is told
	the new 3D transforms, which it applies as one step.
*/
class Turn3DInteraction extends SelectionInteraction {
	/// The pairs of axes a drag turns about: the first by a drag across, the second by a drag
	/// down. Space goes on to the next pair, which stays in use for the next turn.
	public static readonly pairs: ('x' | 'y' | 'z')[][] = [
		['y', 'x'],
		['z', 'x'],
		['y', 'z'],
	];
	public static pairInUse: number = 0;

	private readonly data: cool.VectorPrimitivesData;
	private readonly sceneId: number;
	private readonly objectIds: number[];
	private readonly start: cool.SimplePoint;
	// the size of what is selected on the page, in twips, which a quarter turn is dragged across
	private readonly width: number;
	private readonly height: number;
	private readonly turnedOnes: TurnedIn3D[];
	private readonly orientation: cool.Matrix3D;
	private readonly orientationInverse: cool.Matrix3D;
	// the point the turn goes about, in the space the camera looks from
	private readonly middle: cool.Point3D;

	// the angles reached, in degrees, snapped where a key asks for it, and the part of them the
	// objects are turned by already
	private angles: number[] = [0, 0];
	private applied: number[] = [0, 0];
	// the 3D transforms the objects have now, as turned so far
	private turned = new Map<number, cool.Matrix3D>();
	private ghost: { lines: cool.Polygon2D[]; frame: cool.Range2D } | null = null;

	private constructor(
		selection: SelectionSection,
		data: cool.VectorPrimitivesData,
		sceneId: number,
		objectIds: number[],
		start: cool.SimplePoint,
		box: cool.Range2D,
		turnedOnes: TurnedIn3D[],
		orientation: cool.Matrix3D,
		orientationInverse: cool.Matrix3D,
		middle: cool.Point3D,
	) {
		super(selection);
		this.data = data;
		this.sceneId = sceneId;
		this.objectIds = objectIds;
		this.start = start;
		this.width = Math.max(box.width, 1);
		this.height = Math.max(box.height, 1);
		this.turnedOnes = turnedOnes;
		this.orientation = orientation;
		this.orientationInverse = orientationInverse;
		this.middle = middle;
		for (const one of turnedOnes) this.turned.set(one.id, one.before);
	}

	/*
		What a turn in 3D of that selection turns: the scene where one scene that sits in no other
		is selected, or the selected 3D objects where they all lie in one entered scene. Each of
		them in a scene the client works out from its 3D objects, and none held in place. Nothing
		for any other selection.
	*/
	public static turnsIn(
		objectIds: number[],
	): { sceneId: number; objectIds: number[] } | null {
		const data = RenderGeometrySection.currentPart();
		if (!data || !objectIds.length) return null;
		// the 3D of an active chart is the chart's own, its parts go by the chart rules
		if (GraphicSelection.inPlaceActive) return null;

		const sceneId = cool.Scene3D.sceneOf(data, objectIds[0]);
		if (sceneId === undefined || !cool.Scene3D.takes(data, sceneId))
			return null;

		// a scene held in place is not turned either; the 3D objects inside a scene never move
		// on the page, so the engine alone knows whether one of them is held
		const wholeScene = objectIds.length === 1 && objectIds[0] === sceneId;
		if (wholeScene) {
			if (data.objects.get(sceneId)?.cannotBeMoved) return null;
			return { sceneId: sceneId, objectIds: objectIds };
		}
		for (const objectId of objectIds)
			if (
				objectId === sceneId ||
				cool.Scene3D.sceneOf(data, objectId) !== sceneId
			)
				return null;
		return { sceneId: sceneId, objectIds: objectIds };
	}

	/// The box of those objects on the page, in twips. A scene that sits in no other takes the
	/// unit square it is seen on, so its shadow is not part of it; the others take the box
	/// their records give.
	public static boxOf(objectIds: number[]): cool.Range2D | null {
		const corners: cool.Point[] = [];
		for (const objectId of objectIds) {
			const object = RenderGeometrySection.objectOf(objectId);
			const placement =
				object?.scene3D && cool.Matrix2D.fromArray(object.scene3D.placement);
			if (placement) {
				for (const [x, y] of [
					[0, 0],
					[1, 0],
					[0, 1],
					[1, 1],
				])
					corners.push(placement.apply(x, y));
				continue;
			}
			const x = object?.x;
			const y = object?.y;
			if (x === undefined || y === undefined) continue;
			corners.push(new cool.Point(x, y));
			corners.push(
				new cool.Point(x + (object?.width ?? 0), y + (object?.height ?? 0)),
			);
		}
		return corners.length ? cool.Range2D.fromPoints(corners) : null;
	}

	/// The turn the handle at the middle of that selection begins, or nothing where the selection
	/// turns in 3D no more.
	public static begin(
		selection: SelectionSection,
		handle: SelectionHandle,
	): Turn3DInteraction | null {
		return Turn3DInteraction.prepare(
			selection,
			new cool.SimplePoint(handle.point.x, handle.point.y),
		);
	}

	/// A turn of those objects, or of the selection where none are given, about that point on
	/// the page, in twips, or nothing where they turn in 3D no more.
	public static prepare(
		selection: SelectionSection,
		at: cool.SimplePoint,
		objectIds: number[] = selection.selectedObjects(),
	): Turn3DInteraction | null {
		const data = RenderGeometrySection.currentPart();
		const what = Turn3DInteraction.turnsIn(objectIds);
		const box = what && Turn3DInteraction.boxOf(what.objectIds);
		const view = what && data?.objects.get(what.sceneId)?.scene3D;
		if (!data || !what || !box || !view) return null;

		const orientation = cool.Matrix3D.fromArray(view.orientation);
		const orientationInverse = orientation?.invert();
		const placement = cool.Matrix2D.fromArray(view.placement);
		const toTheSquare = placement?.invert();
		const projection = cool.Matrix3D.fromArray(view.projection);
		const deviceToView = cool.Matrix3D.fromArray(view.deviceToView);
		if (
			!orientation ||
			!orientationInverse ||
			!toTheSquare ||
			!projection ||
			!deviceToView
		)
			return null;
		const fromTheSquare = projection.then(deviceToView).invert();
		if (!fromTheSquare) return null;

		const turnedOnes: TurnedIn3D[] = [];
		let depths = 0;
		for (const objectId of what.objectIds) {
			const before = cool.Scene3D.transformOf(data, objectId);
			const outer = cool.Scene3D.outerTransformOf(data, objectId);
			const outerInverse = outer.invert();
			const middleOfIt = cool.Scene3D.middleInItsOwnSpace(data, objectId);
			if (!before || !outerInverse || !middleOfIt) return null;

			turnedOnes.push({
				id: objectId,
				before: before,
				outer: outer,
				outerInverse: outerInverse,
			});
			depths += before.then(outer).then(orientation).apply(middleOfIt).z;
		}

		// the place of the handle, from the page back onto the scene's unit square and from
		// there into the space the camera looks from, at the depth of the objects' middles
		const onTheSquare = toTheSquare.apply(at.x, at.y);
		const there = fromTheSquare.apply(
			new cool.Point3D(onTheSquare.x, onTheSquare.y, 0),
		);
		const middle = new cool.Point3D(
			there.x,
			there.y,
			depths / turnedOnes.length,
		);

		return new Turn3DInteraction(
			selection,
			data,
			what.sceneId,
			what.objectIds,
			at,
			box,
			turnedOnes,
			orientation,
			orientationInverse,
			middle,
		);
	}

	private static turnAbout(
		axis: 'x' | 'y' | 'z',
		degrees: number,
	): cool.Matrix3D {
		const angle = (degrees * Math.PI) / 180;
		if (axis === 'x') return cool.Matrix3D.turnAboutX(angle);
		if (axis === 'y') return cool.Matrix3D.turnAboutY(angle);
		return cool.Matrix3D.turnAboutZ(angle);
	}

	public move(to: cool.SimplePoint, event?: MouseEvent): void {
		if (this.turnTo(this.anglesAt(to, event)))
			this.selection.containerObject?.requestReDraw();
	}

	/// The two angles in degrees a drag from where it began to that point reaches, snapped to
	/// the step a key asks for.
	public anglesAt(to: cool.SimplePoint, event?: MouseEvent): number[] {
		const step = EditSteps.turnSnap(event);
		const snapped = (degrees: number): number =>
			step ? Math.round(degrees / step) * step : degrees;
		return [
			snapped((90 * (to.x - this.start.x)) / this.width),
			snapped((90 * (to.y - this.start.y)) / this.height),
		];
	}

	/// Turns the objects to those two angles in degrees, counted from where the drag began.
	/// Answers whether that turned them on.
	public turnTo(angles: number[]): boolean {
		this.angles = angles;

		/*
			As the office turns: each move turns what is turned already by what it adds, about
			the axes as the camera sees them, so a drag goes on from where the objects stand and
			not from where they stood when it began.
		*/
		const added = [
			this.angles[0] - this.applied[0],
			this.angles[1] - this.applied[1],
		];
		if (added[0] === 0 && added[1] === 0 && this.ghost) return false;
		this.applied = this.angles;
		this.turnBy(added);
		return true;
	}

	/// Whether the engine's copies are left to the one who runs this turn, with others.
	public copiesElsewhere: boolean = false;

	/// Turns the objects on by those angles in degrees, about the axes of the pair in use, and
	/// works out the lines that show them so.
	private turnBy(added: number[]): void {
		const pair = Turn3DInteraction.pairs[Turn3DInteraction.pairInUse];
		const turn = Turn3DInteraction.turnAbout(pair[0], added[0]).then(
			Turn3DInteraction.turnAbout(pair[1], added[1]),
		);
		const aroundTheMiddle = cool.Matrix3D.translation(
			-this.middle.x,
			-this.middle.y,
			-this.middle.z,
		)
			.then(turn)
			.then(
				cool.Matrix3D.translation(this.middle.x, this.middle.y, this.middle.z),
			);

		// each object into the space the camera looks from, turned there, and back
		for (const one of this.turnedOnes)
			this.turned.set(
				one.id,
				(this.turned.get(one.id) ?? one.before)
					.then(one.outer)
					.then(this.orientation)
					.then(aroundTheMiddle)
					.then(this.orientationInverse)
					.then(one.outerInverse),
			);

		this.ghost = cool.Scene3D.outlineAfter(
			this.data,
			this.sceneId,
			this.turned,
			this.objectIds,
		);
		if (!this.copiesElsewhere)
			this.clones = Turn3DInteraction.followIn3D(
				this.clones,
				this.data,
				this.sceneId,
				this.turned,
				() => this.selection.redraw(),
			);
	}

	public finish(to: cool.SimplePoint, event?: MouseEvent): void {
		this.move(to, event);
		// the copy goes first, so the change handed over goes to the objects
		this.clones?.end();
		if (this.angles[0] === 0 && this.angles[1] === 0) return;
		// after a drag on the engine's copies the last copy stays until the new picture is there
		Turn3DInteraction.send(
			this.data,
			this.sceneId,
			this.turned,
			this.outline(),
			this.ghost?.frame ?? null,
			this.goesWithoutCopies(),
		);
	}

	/*
		The lines of a turn that went to the engine, kept until the scene shows its new picture:
		the engine answers with the scene's new size at once, and its picture follows once it is
		drawn and loaded, so the lines stand for it meanwhile, as they do while the drag runs.
		Kept no longer than keptFor in any case.
	*/
	private static sent: {
		lines: cool.ObjectPathPolygon[];
		// whether the lines stand for the scenes: not where the engine's copies did in the drag
		showsLines: boolean;
		// one for each scene, with the picture it had
		changes: Changed3D[];
		picturesWere: number[];
		since: number;
	} | null = null;
	private static readonly keptFor = 5000;

	/// The checksum of the picture the scene is drawn by, nought where it has none.
	public static pictureOf(sceneId: number): number {
		let found = 0;
		const walk = (list: cool.Primitive[] | undefined): void => {
			for (const primitive of list ?? []) {
				if (found) return;
				if (cool.GraphicResource.is(primitive)) found = primitive.checksum;
				else walk(primitive.children);
			}
		};
		walk(RenderGeometrySection.objectOf(sceneId)?.primitives);
		return found;
	}

	/// Tells the engine the new 3D transforms, one step to undo, and keeps the lines that show
	/// them until the scene's new picture is there.
	public static send(
		data: cool.VectorPrimitivesData,
		sceneId: number,
		transforms: Map<number, cool.Matrix3D>,
		lines: cool.ObjectPathPolygon[] | null,
		frame: cool.Range2D | null = null,
		showsLines: boolean = true,
	): void {
		Turn3DInteraction.sendSeveral(
			[
				{
					data: data,
					sceneId: sceneId,
					objectIds: Array.from(transforms.keys()),
					transforms: transforms,
				},
			],
			lines,
			frame,
			showsLines,
		);
	}

	/// Tells the engine the new 3D transforms of the objects of one scene or of several, one
	/// step to undo for all of them, and keeps the lines that show them until the new pictures
	/// are there.
	public static sendSeveral(
		changes: Changed3D[],
		lines: cool.ObjectPathPolygon[] | null,
		frame: cool.Range2D | null = null,
		showsLines: boolean = true,
	): void {
		const message = Turn3DInteraction.changeMessage(
			Turn3DInteraction.allOf(changes),
		);
		if (!message || !changes.length) return;

		// the steps of a held key go to a copy in the engine, where the client does not draw 3D
		if (
			Turn3DInteraction.byAKey &&
			Turn3DInteraction.stepOnTheCopy(changes, lines, frame, message)
		)
			return;

		Turn3DInteraction.keepTheLines(changes, lines, showsLines);
		Turn3DInteraction.listenForAnswers();
		Turn3DInteraction.keyLeft = Turn3DInteraction.leftAt(
			changes,
			Turn3DInteraction.byAKey,
			frame,
			ChangeOutbox.sendAChange(message),
		);
		// the page shows the step of a key as made, so it draws again
		if (Turn3DInteraction.byAKey) RenderManager.changedHere();
	}

	/// The 3D transforms of all those changes in one map, by object id.
	public static allOf(changes: Changed3D[]): Map<number, cool.Matrix3D> {
		const all = new Map<number, cool.Matrix3D>();
		for (const change of changes)
			for (const [objectId, transform] of change.transforms)
				all.set(objectId, transform);
		return all;
	}

	/// Where those changes leave the objects, for the next key to go on from.
	private static leftAt(
		changes: Changed3D[],
		byAKey: boolean,
		frame: cool.Range2D | null,
		ticket: cool.InputTicket | null = null,
	): NonNullable<typeof Turn3DInteraction.keyLeft> {
		const all = Turn3DInteraction.allOf(changes);
		return {
			objectIds: Turn3DInteraction.keyOf(Array.from(all.keys())),
			partId: changes[0].data.partId,
			version: changes[0].data.version,
			ticket: ticket,
			changes: changes,
			byAKey: byAKey,
			transforms: all,
			frame: frame,
		};
	}

	/// whether the answers of the engine are listened to, which is once
	private static listeningForAnswers: boolean = false;

	/// Forgets where the keys left the objects once an answer reflects the message that carries
	/// that change. A dropped cache, which names neither objects nor an input, ends it always.
	private static listenForAnswers(): void {
		if (Turn3DInteraction.listeningForAnswers) return;
		Turn3DInteraction.listeningForAnswers = true;
		RenderManager.onVectorChanged(
			(answered?: number[], inputSequence?: number) => {
				const left = Turn3DInteraction.keyLeft;
				if (!left) return;
				const reflected =
					left.ticket && inputSequence !== undefined ?
						left.ticket.appliedBy(inputSequence)
					:	answered === undefined;
				if (reflected) Turn3DInteraction.keyLeft = null;
			},
		);
	}

	/// The key of those objects, the same in any order.
	private static keyOf(objectIds: number[]): string {
		return objectIds
			.slice()
			.sort((a: number, b: number) => a - b)
			.join(',');
	}

	/// Keeps the lines of a turn that went to the engine until the scenes show their new
	/// pictures. A key step keeps them only where the client does not draw 3D, as the picture
	/// of a held key lags behind.
	private static keepTheLines(
		changes: Changed3D[],
		lines: cool.ObjectPathPolygon[] | null,
		showsLines: boolean,
	): void {
		if (
			!lines?.length ||
			(Turn3DInteraction.byAKey && cool.Scene3DPainter.isOn())
		)
			return;

		if (Turn3DInteraction.byAKey) Turn3DInteraction.followTheKeyUp();
		Turn3DInteraction.sent = {
			lines: lines,
			showsLines: showsLines,
			changes: changes,
			picturesWere: changes.map((change: Changed3D) =>
				Turn3DInteraction.pictureOf(change.sceneId),
			),
			since: performance.now(),
		};
		// the lines go once the time is up, also where nothing else draws again
		setTimeout(
			() => app.sectionContainer?.requestReDraw(),
			Turn3DInteraction.keptFor + 50,
		);
	}

	/// The message that gives the objects those 3D transforms, or null for none.
	public static changeMessage(
		transforms: Map<number, cool.Matrix3D>,
	): string | null {
		const named: string[] = [];
		for (const [objectId, transform] of transforms)
			named.push(
				String(objectId) + ',' + transform.toArray().map(String).join(','),
			);
		return named.length ?
				'setobjecttransform to=' + named.join(';') + ' as=turn3d'
			:	null;
	}

	/*
		Where the client does not draw 3D, a change in 3D runs on a copy of the outermost scene
		in the engine, whose pictures stand in for the lines once they come. Answers the drag on
		copies, or null where none runs.
	*/
	public static followIn3D(
		running: CloneInteraction | null,
		data: cool.VectorPrimitivesData,
		sceneId: number,
		transforms: Map<number, cool.Matrix3D>,
		redraw: () => void,
	): CloneInteraction | null {
		if (
			cool.Scene3DPainter.isOn() ||
			Turn3DInteraction.byAKey ||
			!CloneInteraction.enabled()
		)
			return running;
		const message = Turn3DInteraction.changeMessage(transforms);
		if (!message) return running;
		if (!running)
			running = CloneInteraction.begin(
				[Turn3DInteraction.outermostScene(data, sceneId)],
				redraw,
			);
		running.change(message);
		return running;
	}

	/// The scene that holds that one and lies in no other scene itself.
	public static outermostScene(
		data: cool.VectorPrimitivesData,
		sceneId: number,
	): number {
		let outermost = sceneId;
		for (
			let at = data.objects.get(sceneId)?.parent, guard = 0;
			at !== undefined && data.objects.get(at)?.scene3D && guard < 100;
			at = data.objects.get(at)?.parent, ++guard
		)
			outermost = at;
		return outermost;
	}

	/*
		The copy in the engine the steps of a held key change, and the last step, which goes to
		the objects as one change once the key is let go. The engine answers for the copy at once,
		while the changes of the objects wait until no key comes any more, so the copy follows a
		held key and the objects do not.
	*/
	private static keyCopy: {
		clones: CloneInteraction;
		// the key of the scenes it is a copy of
		scenes: string;
		last: {
			changes: Changed3D[];
			lines: cool.ObjectPathPolygon[] | null;
			frame: cool.Range2D | null;
		};
	} | null = null;

	/*
		Gives the step of a key to the engine's copy of the outermost scenes, begun at the first
		step. Answers whether it did: not where the client draws 3D, the copies are switched off,
		or the copy came too late, and then the step goes to the objects itself, with the steps
		before it, as the transforms are where the objects end up.
	*/
	private static stepOnTheCopy(
		changes: Changed3D[],
		lines: cool.ObjectPathPolygon[] | null,
		frame: cool.Range2D | null,
		message: string,
	): boolean {
		if (
			cool.Scene3DPainter.isOn() ||
			!CloneInteraction.enabled() ||
			Turn3DInteraction.keyCopyGaveUp
		)
			return false;

		let held = Turn3DInteraction.keyCopy;
		if (held && held.clones.hasGivenUp()) {
			// the rest of the steps until the key is let go go to the objects
			Turn3DInteraction.keyCopy = null;
			Turn3DInteraction.keyCopyGaveUp = true;
			held.clones.end();
			return false;
		}
		const scenes = Turn3DInteraction.keyOf(
			changes.map((change: Changed3D) => change.sceneId),
		);
		if (held && held.scenes !== scenes) {
			Turn3DInteraction.keyCopy = null;
			Turn3DInteraction.handOver(held);
			held = null;
		}
		if (!held) {
			const outermost = new Set<number>(
				changes.map((change: Changed3D) =>
					Turn3DInteraction.outermostScene(change.data, change.sceneId),
				),
			);
			held = {
				clones: CloneInteraction.begin(Array.from(outermost), () =>
					app.sectionContainer?.requestReDraw(),
				),
				scenes: scenes,
				last: { changes, lines, frame },
			};
			Turn3DInteraction.keyCopy = held;
			Turn3DInteraction.followTheKeyUp();
		}
		held.last = { changes, lines, frame };
		held.clones.change(message);
		// the next step goes on from here, as the records do not show it
		Turn3DInteraction.keyLeft = Turn3DInteraction.leftAt(changes, true, frame);
		return true;
	}

	/// whether the copy of the key held now came too late, until the key is let go
	private static keyCopyGaveUp: boolean = false;

	/// Ends the copy of a held key and gives its last step to the objects, as the end of a drag
	/// does; the copy stays until the engine has answered for them.
	private static handOver(
		held: NonNullable<typeof Turn3DInteraction.keyCopy>,
	): void {
		held.clones.end();
		const last = held.last;
		const byAKey = Turn3DInteraction.byAKey;
		Turn3DInteraction.byAKey = false;
		try {
			Turn3DInteraction.sendSeveral(
				last.changes,
				last.lines,
				last.frame,
				held.clones.hasGivenUp(),
			);
		} finally {
			Turn3DInteraction.byAKey = byAKey;
		}
	}

	/// whether a key does the change now: a step of a key shows when the engine answers, with no
	/// ghost and no copies before
	private static byAKey: boolean = false;

	/// Does what the key does as a step of a key.
	public static asAKeyStep<T>(does: () => T): T {
		Turn3DInteraction.byAKey = true;
		try {
			return does();
		} finally {
			Turn3DInteraction.byAKey = false;
		}
	}

	/// The lines of the last turn sent, while the scene does not show its new picture yet.
	public static linesWhileAnswered(): cool.ObjectPathPolygon[] | null {
		const sent = Turn3DInteraction.stillSent();
		return sent?.showsLines ? sent.lines : null;
	}

	/// The 3D changes of the last turn sent, one for each scene, while the scenes do not show
	/// their new pictures yet.
	public static changesWhileAnswered(): Changed3D[] {
		return Turn3DInteraction.stillSent()?.changes ?? [];
	}

	/// whether a key that changed the scene is still held down
	private static keyHeld: boolean = false;
	/// whether the release of keys is listened to, which is once
	private static followingTheKeys: boolean = false;

	/// While the key is held its lines stay, and once it is up they go as after a drag.
	private static followTheKeyUp(): void {
		Turn3DInteraction.keyHeld = true;
		if (Turn3DInteraction.followingTheKeys) return;
		Turn3DInteraction.followingTheKeys = true;
		const up = (): void => {
			Turn3DInteraction.keyCopyGaveUp = false;
			const held = Turn3DInteraction.keyCopy;
			if (held) {
				Turn3DInteraction.keyCopy = null;
				Turn3DInteraction.handOver(held);
			}
			if (!Turn3DInteraction.keyHeld) return;
			Turn3DInteraction.keyHeld = false;
			if (Turn3DInteraction.sent)
				Turn3DInteraction.sent.since = performance.now();
			app.sectionContainer?.requestReDraw();
		};
		document.addEventListener('keyup', up, true);
		window.addEventListener('blur', up);
	}

	/// Whether the records of the part shown now give the objects the 3D transforms of that
	/// change, as far as the numbers sent keep them.
	private static recordsHold(change: Changed3D): boolean {
		const data = RenderGeometrySection.currentPart();
		if (!data) return false;
		for (const [objectId, transform] of change.transforms) {
			const held = cool.Scene3D.transformOf(data, objectId)?.toArray();
			const sent = transform.toArray();
			if (
				!held ||
				held.some(
					(value: number, at: number) =>
						Math.abs(value - sent[at]) > 1e-6 * Math.max(1, Math.abs(sent[at])),
				)
			)
				return false;
		}
		return true;
	}

	private static stillSent(): typeof Turn3DInteraction.sent {
		const sent = Turn3DInteraction.sent;
		if (!sent) return null;
		if (Turn3DInteraction.keyHeld) return sent;

		// where the client draws 3D itself the engine makes no pictures, and the records that
		// hold the new 3D transforms are what is drawn
		const shown = sent.changes.every((change: Changed3D, at: number) => {
			if (cool.Scene3DPainter.isOn())
				return Turn3DInteraction.recordsHold(change);
			const now = Turn3DInteraction.pictureOf(change.sceneId);
			return (
				now !== 0 &&
				now !== sent.picturesWere[at] &&
				RenderManager.imageFor(now)?.complete === true
			);
		});
		if (shown || performance.now() - sent.since > Turn3DInteraction.keptFor) {
			Turn3DInteraction.sent = null;
			return null;
		}
		return sent;
	}

	/*
		Where the keys last left the objects they turned, while the engine has not answered, so a
		key that comes before the answer goes on from there rather than from the objects as the
		records still hold them. The answer is the one that reflects the message with the ticket.
		An answer to an earlier step only reflects that step, so the next key still goes on from
		here. Without a ticket, the answer is any newer version of the records. A whole part that
		arrives may have changed anything, so it ends this too.
	*/
	private static keyLeft: {
		objectIds: string;
		partId: cool.VectorPartGuid;
		// the version of the records the turn was worked out on
		version: number | string | undefined;
		// the ticket of the message that carries the change, or null where none does
		ticket: cool.InputTicket | null;
		// the change of each scene the objects lie in
		changes: Changed3D[];
		// whether a key made the change, which then shows as made until the engine answers
		byAKey: boolean;
		// the 3D transforms of all of them, by object id
		transforms: Map<number, cool.Matrix3D>;
		// their frame on the page then, where the change worked it out
		frame: cool.Range2D | null;
	} | null = null;

	/// Where the keys left those objects, while the records of that version do not show it yet:
	/// their 3D transforms and their frame on the page. Nothing once the engine has answered.
	public static whereTheKeysLeft(
		objectIds: number[],
		version: number | string | undefined,
	): {
		transforms: Map<number, cool.Matrix3D>;
		frame: cool.Range2D | null;
	} | null {
		const left = Turn3DInteraction.keyLeft;
		if (
			!left ||
			left.objectIds !== Turn3DInteraction.keyOf(objectIds) ||
			(!left.ticket && left.version !== version)
		)
			return null;
		return { transforms: new Map(left.transforms), frame: left.frame };
	}

	/// The change the last step of a key gave the objects of each scene, while the records of
	/// the part do not show it yet and the client draws 3D: the scenes are drawn with them, as a
	/// step of a key on a 2D shape shows at once. Nothing where there is no such step.
	public static keyStepIn(data: cool.VectorPrimitivesData): Changed3D[] {
		const left = Turn3DInteraction.keyLeft;
		if (
			!left ||
			!left.byAKey ||
			left.partId !== data.partId ||
			(!left.ticket && left.version !== data.version) ||
			!cool.Scene3DPainter.isOn()
		)
			return [];
		return left.changes;
	}

	/*
		An arrow key on the handle: Left and Right turn about the first axis of the pair in use,
		as a drag across does, Up and Down about the second, by one degree, or by the step Ctrl,
		Shift or Alt names. Each step goes on from where the objects stand.
	*/
	public static turnByKey(
		selection: SelectionSection,
		towards: cool.Point,
		event: KeyboardEvent,
	): void {
		Turn3DInteraction.asAKeyStep(() =>
			Turn3DInteraction.turnOneStep(selection, towards, event),
		);
	}

	private static turnOneStep(
		selection: SelectionSection,
		towards: cool.Point,
		event: KeyboardEvent,
	): void {
		const what = Turn3DInteraction.turnsIn(selection.selectedObjects());
		const box = what && Turn3DInteraction.boxOf(what.objectIds);
		if (!what || !box) return;
		const turn = Turn3DInteraction.prepare(
			selection,
			new cool.SimplePoint(
				(box.minX + box.maxX) / 2,
				(box.minY + box.maxY) / 2,
			),
		);
		if (!turn) return;

		const left = Turn3DInteraction.whereTheKeysLeft(
			what.objectIds,
			turn.data.version,
		);
		if (left) turn.turned = left.transforms;

		const step = EditSteps.turnSnap(event) ?? EditSteps.keyTurnStep();
		turn.turnBy([towards.x * step, towards.y * step]);
		Turn3DInteraction.send(
			turn.data,
			turn.sceneId,
			turn.turned,
			turn.outline(),
			turn.ghost?.frame ?? null,
		);
	}

	/*
		A 3D transform without its turn: each axis keeps its length, and a mirror its side, and
		the given middle, in the object's own space, stays where the transform puts it, as a turn
		goes about the middle. Without a middle the origin stays. Nothing where the transform has
		no turn to take away.
	*/
	public static withoutTheTurn(
		transform: cool.Matrix3D,
		middle: cool.Point3D | null = null,
	): cool.Matrix3D | null {
		const column = (at: number): number[] => [
			transform.get(0, at),
			transform.get(1, at),
			transform.get(2, at),
		];
		const [x, y, z] = [column(0), column(1), column(2)];
		const length = (axis: number[]): number =>
			Math.hypot(axis[0], axis[1], axis[2]);
		const mirrored =
			x[0] * (y[1] * z[2] - y[2] * z[1]) -
				y[0] * (x[1] * z[2] - x[2] * z[1]) +
				z[0] * (x[1] * y[2] - x[2] * y[1]) <
			0;
		const scale = [mirrored ? -length(x) : length(x), length(y), length(z)];

		let turned = false;
		for (let row = 0; row < 3; ++row)
			for (let at = 0; at < 3; ++at) {
				const upright = row === at ? scale[at] : 0;
				if (
					Math.abs(transform.get(row, at) - upright) >
					1e-9 * (1 + Math.abs(upright))
				)
					turned = true;
			}
		if (!turned) return null;

		const place = [
			transform.get(0, 3),
			transform.get(1, 3),
			transform.get(2, 3),
		];
		if (middle) {
			const stays = transform.apply(middle);
			place[0] = stays.x - scale[0] * middle.x;
			place[1] = stays.y - scale[1] * middle.y;
			place[2] = stays.z - scale[2] * middle.z;
		}

		return cool.Matrix3D.fromArray([
			scale[0],
			0,
			0,
			place[0],
			0,
			scale[1],
			0,
			place[1],
			0,
			0,
			scale[2],
			place[2],
			0,
			0,
			0,
			1,
		]);
	}

	/*
		The 0 key on a selected 3D scene, or on 3D objects selected inside an entered one: their
		turns in 3D are taken away, each keeping its size and its middle, as one step to undo, and the
		engine fits the scene to them as after a turn. Answers whether any of them was turned.
	*/
	public static uprightByKey(objectIds: number[]): boolean {
		return Turn3DInteraction.asAKeyStep(() =>
			Turn3DInteraction.uprightOneStep(objectIds),
		);
	}

	private static uprightOneStep(objectIds: number[]): boolean {
		const upright = Turn3DInteraction.uprightOf(objectIds);
		if (!upright) return false;
		Turn3DInteraction.sendSeveral(
			[upright.change],
			upright.lines,
			upright.frame,
		);
		return true;
	}

	/*
		The change that takes the turns in 3D away from those objects, where they turn in 3D, with
		the lines that show them so and their frame on the page. Nothing where none of them has a
		turn to take away.
	*/
	public static uprightOf(objectIds: number[]): {
		change: Changed3D;
		lines: cool.ObjectPathPolygon[];
		frame: cool.Range2D | null;
	} | null {
		const data = RenderGeometrySection.currentPart();
		const what = Turn3DInteraction.turnsIn(objectIds);
		if (!data || !what) return null;

		const uprights = new Map<number, cool.Matrix3D>();
		for (const objectId of what.objectIds) {
			const transform = cool.Scene3D.transformOf(data, objectId);
			const upright =
				transform &&
				Turn3DInteraction.withoutTheTurn(
					transform,
					cool.Scene3D.middleInItsOwnSpace(data, objectId),
				);
			if (upright) uprights.set(objectId, upright);
		}
		if (!uprights.size) return null;

		const ghost = cool.Scene3D.outlineAfter(
			data,
			what.sceneId,
			uprights,
			what.objectIds,
		);
		return {
			change: {
				data: data,
				sceneId: what.sceneId,
				objectIds: Array.from(uprights.keys()),
				transforms: uprights,
			},
			lines: ghost ? Turn3DInteraction.linesOf(ghost.lines) : [],
			frame: ghost?.frame ?? null,
		};
	}

	/// Space goes on to the next pair of axes, keeping the angles reached.
	public takesTheKey(event: KeyboardEvent): boolean {
		if (event.key !== ' ') return false;
		Turn3DInteraction.switchThePair();
		return true;
	}

	/// The modes of the handle that turns in 3D: one for each pair of axes a drag turns about.
	public static readonly modes: HandleModes = {
		entries: () =>
			Turn3DInteraction.pairs.map((pair: string[], index: number) => ({
				id: pair.join(''),
				text: _('Turn about %1 and %2')
					.replace('%1', pair[0].toUpperCase())
					.replace('%2', pair[1].toUpperCase()),
				draw: (context, at, grown) =>
					Turn3DHandle.drawShape(context, at, grown, index),
			})),
		current: () => Turn3DInteraction.pairInUse,
		choose: (index: number) => {
			Turn3DInteraction.pairInUse = index;
		},
	};

	public static switchThePair(): void {
		ModeChooser.next(Turn3DInteraction.modes);
	}

	/// The handles hide once a drag turns, as they stand where the objects were. A press that has
	/// not moved yet keeps them, so a click on the handle in the middle puts the keyboard there.
	public handles(known: SelectionHandle[]): SelectionHandle[] {
		return this.ghost ? [] : known;
	}

	public changedIn3D(): Changed3D | null {
		return this.ghost ?
				{
					data: this.data,
					sceneId: this.sceneId,
					objectIds: this.objectIds,
					transforms: this.turned,
				}
			:	null;
	}

	public outline(): cool.ObjectPathPolygon[] | null {
		return this.ghost ? Turn3DInteraction.linesOf(this.ghost.lines) : null;
	}

	/// The frame of the turned objects on the page, or nothing before they turned.
	public frameOfTheGhost(): cool.Range2D | null {
		return this.ghost?.frame ?? null;
	}

	/// The angles reached, in degrees.
	public anglesReached(): number[] {
		return this.angles;
	}

	/// The objects it turns.
	public objectsItTurns(): number[] {
		return this.objectIds;
	}

	/// Takes the 3D transforms its objects have in that map as where they stand now.
	public goOnFrom(transforms: Map<number, cool.Matrix3D>): void {
		for (const one of this.turnedOnes) {
			const there = transforms.get(one.id);
			if (there) this.turned.set(one.id, there);
		}
	}

	public static linesOf(lines: cool.Polygon2D[]): cool.ObjectPathPolygon[] {
		return lines.map((line: cool.Polygon2D) => ({
			closed: line.closed,
			points: line.points.map((point: cool.Point) => ({
				x: point.x,
				y: point.y,
			})),
		}));
	}

	/// The two angles reached, each named by its axis.
	public reading(): string {
		const pair = Turn3DInteraction.pairs[Turn3DInteraction.pairInUse];
		return this.angles
			.map(
				(degrees: number, at: number) =>
					pair[at].toUpperCase() + ' ' + String(Math.round(degrees)) + '\u00B0',
			)
			.join('  ');
	}
}

/*
	A turn in 3D of several scenes at once, or of several 3D objects of an entered scene, by the
	handle in the middle of one of them: the drag works out the angles from the size of that one,
	as it would turn it alone, and each of them is turned by the same angles about its own middle,
	about the pair of axes in use. At the end the engine is told all the new 3D transforms as one
	change, which it undoes as one step.
*/
class EachTurn3DInteraction extends SelectionInteraction {
	// one turn for each scene or 3D object, and the one whose handle was taken
	public readonly turns: Turn3DInteraction[];
	private readonly grabbed: Turn3DInteraction;

	private constructor(
		selection: SelectionSection,
		turns: Turn3DInteraction[],
		grabbed: Turn3DInteraction,
	) {
		super(selection);
		this.turns = turns;
		this.grabbed = grabbed;
	}

	/// The turn the handle of that object begins, with every other selected object that turns
	/// in 3D, or nothing where that one does not.
	public static begin(
		selection: SelectionSection,
		objectId: number,
	): EachTurn3DInteraction | null {
		const turns: Turn3DInteraction[] = [];
		let grabbed: Turn3DInteraction | null = null;
		for (const one of selection.selectedObjects()) {
			const box =
				Turn3DInteraction.turnsIn([one]) && Turn3DInteraction.boxOf([one]);
			const turn =
				box &&
				Turn3DInteraction.prepare(
					selection,
					new cool.SimplePoint(
						(box.minX + box.maxX) / 2,
						(box.minY + box.maxY) / 2,
					),
					[one],
				);
			if (!turn) continue;

			// the copies of all scenes run as one, here
			turn.copiesElsewhere = true;
			turns.push(turn);
			if (one === objectId) grabbed = turn;
		}
		return grabbed ?
				new EachTurn3DInteraction(selection, turns, grabbed)
			:	null;
	}

	/// Turns all of them to those angles in degrees. Answers whether that turned them on.
	private turnTo(angles: number[]): boolean {
		let turned = false;
		for (const turn of this.turns) turned = turn.turnTo(angles) || turned;
		return turned;
	}

	public move(to: cool.SimplePoint, event?: MouseEvent): void {
		if (!this.turnTo(this.grabbed.anglesAt(to, event))) return;
		this.followWithTheCopies();
		this.selection.containerObject?.requestReDraw();
	}

	/// Where the client does not draw 3D, the change runs on copies of the outermost scenes in
	/// the engine, all of them in one drag on copies.
	private followWithTheCopies(): void {
		if (cool.Scene3DPainter.isOn() || !CloneInteraction.enabled()) return;
		const changes = this.changesIn3D();
		const message = Turn3DInteraction.changeMessage(
			Turn3DInteraction.allOf(changes),
		);
		if (!message) return;
		if (!this.clones) {
			const outermost = new Set<number>(
				changes.map((change: Changed3D) =>
					Turn3DInteraction.outermostScene(change.data, change.sceneId),
				),
			);
			this.clones = CloneInteraction.begin(Array.from(outermost), () =>
				this.selection.redraw(),
			);
		}
		this.clones.change(message);
	}

	public finish(to: cool.SimplePoint, event?: MouseEvent): void {
		this.move(to, event);
		// the copy goes first, so the change handed over goes to the objects
		this.clones?.end();
		const angles = this.grabbed.anglesReached();
		if (angles[0] === 0 && angles[1] === 0) return;
		Turn3DInteraction.sendSeveral(
			this.changesIn3D(),
			this.outline(),
			this.frameOfTheGhosts(),
			this.goesWithoutCopies(),
		);
	}

	/// The frame of all turned objects on the page, or nothing before they turned.
	private frameOfTheGhosts(): cool.Range2D | null {
		let frame: cool.Range2D | null = null;
		for (const turn of this.turns) {
			const own = turn.frameOfTheGhost();
			if (own) frame = frame ? frame.union(own) : own;
		}
		return frame;
	}

	/*
		An arrow key on the handle of one of them turns all of them as a drag would, a step at a
		time: Left and Right about the first axis of the pair in use, Up and Down about the
		second, by one degree, or by the step Ctrl, Shift or Alt names.
	*/
	public static turnByKey(
		selection: SelectionSection,
		objectId: number,
		towards: cool.Point,
		event: KeyboardEvent,
	): void {
		Turn3DInteraction.asAKeyStep(() => {
			const turn = EachTurn3DInteraction.begin(selection, objectId);
			if (!turn) return;

			// a step that comes before the engine answered goes on from where the last one left
			const data = RenderGeometrySection.currentPart();
			const left = Turn3DInteraction.whereTheKeysLeft(
				turn.turns.flatMap((one: Turn3DInteraction) => one.objectsItTurns()),
				data?.version,
			);
			if (left) for (const one of turn.turns) one.goOnFrom(left.transforms);

			const step = EditSteps.turnSnap(event) ?? EditSteps.keyTurnStep();
			turn.turnTo([towards.x * step, towards.y * step]);
			Turn3DInteraction.sendSeveral(
				turn.changesIn3D(),
				turn.outline(),
				turn.frameOfTheGhosts(),
			);
		});
	}

	/// 0 on the handle of one of them takes the turns in 3D away from all of them, each keeping
	/// its size and place. Answers whether any had a turn to take away.
	public static uprightByKey(selection: SelectionSection): boolean {
		return Turn3DInteraction.asAKeyStep(() => {
			const changes: Changed3D[] = [];
			const lines: cool.ObjectPathPolygon[] = [];
			let frame: cool.Range2D | null = null;
			for (const objectId of selection.selectedObjects()) {
				const upright = Turn3DInteraction.uprightOf([objectId]);
				if (!upright) continue;
				const had = changes.find(
					(change: Changed3D) => change.sceneId === upright.change.sceneId,
				);
				if (had) {
					had.objectIds.push(...upright.change.objectIds);
					for (const [one, transform] of upright.change.transforms)
						had.transforms.set(one, transform);
				} else changes.push(upright.change);
				lines.push(...upright.lines);
				if (upright.frame)
					frame = frame ? frame.union(upright.frame) : upright.frame;
			}
			if (!changes.length) return false;
			Turn3DInteraction.sendSeveral(changes, lines, frame);
			return true;
		});
	}

	/// One change for each scene: 3D objects that lie in the same scene are told together.
	public changesIn3D(): Changed3D[] {
		const byScene = new Map<number, Changed3D>();
		for (const turn of this.turns) {
			const change = turn.changedIn3D();
			if (!change) continue;
			const had = byScene.get(change.sceneId);
			if (!had) {
				byScene.set(change.sceneId, {
					data: change.data,
					sceneId: change.sceneId,
					objectIds: [...change.objectIds],
					transforms: new Map(change.transforms),
				});
				continue;
			}
			had.objectIds.push(...change.objectIds);
			for (const [one, transform] of change.transforms)
				had.transforms.set(one, transform);
		}
		return Array.from(byScene.values());
	}

	public changedIn3D(): Changed3D | null {
		return this.changesIn3D()[0] ?? null;
	}

	public outline(): cool.ObjectPathPolygon[] | null {
		const lines = this.turns.flatMap(
			(turn: Turn3DInteraction) => turn.outline() ?? [],
		);
		return lines.length ? lines : null;
	}

	public handles(known: SelectionHandle[]): SelectionHandle[] {
		return this.grabbed.handles(known);
	}

	public takesTheKey(event: KeyboardEvent): boolean {
		return this.grabbed.takesTheKey(event);
	}

	public reading(): string {
		return this.grabbed.reading();
	}
}

/*
	A move in 3D of the 3D objects selected inside an entered scene, by a drag on them, as the
	office moves them: the way the mouse goes on the page is taken into the space the camera looks
	from, at the middle of the depth the scene is seen in, so the objects follow the mouse across
	the screen; with Alt the way down goes into the depth instead, away from the camera or towards
	it. While it runs the lines of the moved objects are drawn as the scene will look, and at the
	end the engine is told the new 3D transforms, as after a turn.
*/
class Move3DInteraction extends SelectionInteraction {
	private readonly data: cool.VectorPrimitivesData;
	private readonly sceneId: number;
	private readonly objectIds: number[];
	// from the page to the unit square the scene is seen on, and from there into the space the
	// camera looks from
	private readonly toTheSquare: cool.Matrix2D;
	private readonly fromTheSquare: cool.Matrix3D;
	private readonly orientationInverse: cool.Matrix3D;
	private readonly outerInverse: Map<number, cool.Matrix3D>;
	private last: cool.SimplePoint;
	private moved = new Map<number, cool.Matrix3D>();
	private ghost: { lines: cool.Polygon2D[]; frame: cool.Range2D } | null = null;

	private constructor(
		selection: SelectionSection,
		data: cool.VectorPrimitivesData,
		sceneId: number,
		objectIds: number[],
		toTheSquare: cool.Matrix2D,
		fromTheSquare: cool.Matrix3D,
		orientationInverse: cool.Matrix3D,
		outerInverse: Map<number, cool.Matrix3D>,
		start: cool.SimplePoint,
	) {
		super(selection);
		this.data = data;
		this.sceneId = sceneId;
		this.objectIds = objectIds;
		this.toTheSquare = toTheSquare;
		this.fromTheSquare = fromTheSquare;
		this.orientationInverse = orientationInverse;
		this.outerInverse = outerInverse;
		this.last = start;
	}

	/// Whether those objects move in 3D: they are 3D objects inside an entered scene.
	public static movesIn3D(objectIds: number[]): boolean {
		const what = Turn3DInteraction.turnsIn(objectIds);
		return !!what && !what.objectIds.includes(what.sceneId);
	}

	/// The move a press at that place on the selection begins, where it is 3D objects inside an
	/// entered scene; nothing for any other selection.
	public static begin(
		selection: SelectionSection,
		at: cool.SimplePoint,
	): Move3DInteraction | null {
		return Move3DInteraction.prepare(selection, at, null);
	}

	/*
		An arrow key: the objects go by that step on the page, in twips, as a drag by it would
		take them. A step that comes before the engine answered the last one goes on from where
		that one left the objects, as the records do not show it yet.
	*/
	public static moveByKey(selection: SelectionSection, by: cool.Point): void {
		const data = RenderGeometrySection.currentPart();
		const left =
			data ?
				Turn3DInteraction.whereTheKeysLeft(
					selection.selectedObjects(),
					data.version,
				)
			:	null;
		const move = Move3DInteraction.prepare(
			selection,
			new cool.SimplePoint(0, 0),
			left?.transforms ?? null,
		);
		if (!move) return;
		Turn3DInteraction.asAKeyStep(() =>
			move.finish(new cool.SimplePoint(by.x, by.y)),
		);
	}

	/// The move from that place, from the objects as the records hold them or, where left is
	/// given, with the transforms the keys left them.
	private static prepare(
		selection: SelectionSection,
		at: cool.SimplePoint,
		left: Map<number, cool.Matrix3D> | null,
	): Move3DInteraction | null {
		const data = RenderGeometrySection.currentPart();
		const what = Turn3DInteraction.turnsIn(selection.selectedObjects());
		if (!data || !what || what.objectIds.includes(what.sceneId)) return null;

		const view = data.objects.get(what.sceneId)?.scene3D;
		const toTheSquare = cool.Matrix2D.fromArray(view?.placement)?.invert();
		const projection = cool.Matrix3D.fromArray(view?.projection);
		const deviceToView = cool.Matrix3D.fromArray(view?.deviceToView);
		const orientationInverse = cool.Matrix3D.fromArray(
			view?.orientation,
		)?.invert();
		const fromTheSquare =
			projection && deviceToView ?
				projection.then(deviceToView).invert()
			:	null;
		if (!toTheSquare || !fromTheSquare || !orientationInverse) return null;

		const outerInverse = new Map<number, cool.Matrix3D>();
		for (const objectId of what.objectIds) {
			const inverse = cool.Scene3D.outerTransformOf(data, objectId).invert();
			if (!inverse) return null;
			outerInverse.set(objectId, inverse);
		}

		const move = new Move3DInteraction(
			selection,
			data,
			what.sceneId,
			what.objectIds,
			toTheSquare,
			fromTheSquare,
			orientationInverse,
			outerInverse,
			new cool.SimplePoint(at.x, at.y),
		);
		if (left) move.moved = new Map(left);
		return move;
	}

	/// A point of the page, or a way along it, in the space the camera looks from, at the middle
	/// of the depth.
	private intoTheEye(x: number, y: number): cool.Point3D {
		const onTheSquare = this.toTheSquare.apply(x, y);
		return this.fromTheSquare.apply(
			new cool.Point3D(onTheSquare.x, onTheSquare.y, 0.5),
		);
	}

	public move(to: cool.SimplePoint, event?: MouseEvent): void {
		/*
			As the office moves: the step since the last move, the place it goes to and the place
			it starts from, both taken into the eye, gives the way to go there; with Alt its
			second axis is the depth.
		*/
		let head = this.intoTheEye(to.x - this.last.x, to.y - this.last.y);
		let tail = this.intoTheEye(0, 0);
		this.last = new cool.SimplePoint(to.x, to.y);
		if (event?.altKey) {
			head = new cool.Point3D(head.x, head.z, head.y);
			tail = new cool.Point3D(tail.x, tail.z, tail.y);
		}

		for (const objectId of this.objectIds) {
			const toTheParent = this.orientationInverse.then(
				this.outerInverse.get(objectId) ?? cool.Matrix3D.IDENTITY,
			);
			const from = toTheParent.apply(tail);
			const there = toTheParent.apply(head);
			const now =
				this.moved.get(objectId) ??
				cool.Scene3D.transformOf(this.data, objectId);
			if (!now) continue;
			this.moved.set(
				objectId,
				now.then(
					cool.Matrix3D.translation(
						there.x - from.x,
						there.y - from.y,
						there.z - from.z,
					),
				),
			);
		}

		this.ghost = cool.Scene3D.outlineAfter(
			this.data,
			this.sceneId,
			this.moved,
			this.objectIds,
		);
		this.clones = Turn3DInteraction.followIn3D(
			this.clones,
			this.data,
			this.sceneId,
			this.moved,
			() => this.selection.redraw(),
		);
		this.selection.containerObject?.requestReDraw();
	}

	public finish(to: cool.SimplePoint, event?: MouseEvent): void {
		this.move(to, event);
		// the copy goes first, so the change handed over goes to the objects
		this.clones?.end();
		if (!this.ghost) return;
		// after a drag on the engine's copies the last copy stays until the new picture is there
		Turn3DInteraction.send(
			this.data,
			this.sceneId,
			this.moved,
			this.outline(),
			this.ghost?.frame ?? null,
			this.goesWithoutCopies(),
		);
	}

	/// The handles hide while the objects move, as they stand where the objects were.
	public handles(known: SelectionHandle[]): SelectionHandle[] {
		return this.ghost ? [] : known;
	}

	public changedIn3D(): Changed3D | null {
		return this.ghost ?
				{
					data: this.data,
					sceneId: this.sceneId,
					objectIds: this.objectIds,
					transforms: this.moved,
				}
			:	null;
	}

	public outline(): cool.ObjectPathPolygon[] | null {
		return this.ghost ?
				this.ghost.lines.map((line: cool.Polygon2D) => ({
					closed: line.closed,
					points: line.points.map((point: cool.Point) => ({
						x: point.x,
						y: point.y,
					})),
				}))
			:	null;
	}
}

/*
	A scale in 3D of the 3D objects selected inside an entered scene, by a drag of one of the eight,
	as the office scales them: the place the drag began, the mouse and the place that stays, the
	handle facing the one dragged, are taken into the space the camera looks from, and each
	object is scaled there about the place that stays, by how much farther from it the mouse is
	than the start was. A handle in the middle of a side scales along one axis only. Shift scales
	both axes alike, by the larger factor; Alt scales about the middle of the selection. The scale
	is worked out from the objects as they were at the press, every time.
*/
class Scale3DInteraction extends SelectionInteraction {
	private readonly data: cool.VectorPrimitivesData;
	private readonly sceneId: number;
	private readonly objectIds: number[];
	private readonly toTheSquare: cool.Matrix2D;
	private readonly fromTheSquare: cool.Matrix3D;
	private readonly orientation: cool.Matrix3D;
	private readonly orientationInverse: cool.Matrix3D;
	private readonly turnedOnes: (TurnedIn3D & { depth: number })[];
	private readonly box: cool.Range2D;
	// where the dragged handle sits on the box, from nought to one along each side
	private readonly place: cool.Point;
	public readonly start: cool.SimplePoint;
	private scaled = new Map<number, cool.Matrix3D>();
	private ghost: { lines: cool.Polygon2D[]; frame: cool.Range2D } | null = null;

	private constructor(
		selection: SelectionSection,
		data: cool.VectorPrimitivesData,
		sceneId: number,
		objectIds: number[],
		toTheSquare: cool.Matrix2D,
		fromTheSquare: cool.Matrix3D,
		orientation: cool.Matrix3D,
		orientationInverse: cool.Matrix3D,
		turnedOnes: (TurnedIn3D & { depth: number })[],
		box: cool.Range2D,
		place: cool.Point,
		start: cool.SimplePoint,
	) {
		super(selection);
		this.data = data;
		this.sceneId = sceneId;
		this.objectIds = objectIds;
		this.toTheSquare = toTheSquare;
		this.fromTheSquare = fromTheSquare;
		this.orientation = orientation;
		this.orientationInverse = orientationInverse;
		this.turnedOnes = turnedOnes;
		this.box = box;
		this.place = place;
		this.start = start;
	}

	/// The scale a press on one of the eight begins, where the selection is 3D objects inside an
	/// entered scene; nothing for any other selection.
	public static begin(
		selection: SelectionSection,
		handle: SelectionHandle,
	): Scale3DInteraction | null {
		return Scale3DInteraction.prepare(selection, handle, null);
	}

	/*
		An arrow key on one of the eight: the handle goes by the step the key gives, and the
		objects are scaled as a drag of it there would. A step that comes before the engine
		answered the last one goes on from where that one left the objects, their transforms and
		their frame, as the records do not show it yet.
	*/
	public static scaleByKey(
		selection: SelectionSection,
		handle: SelectionHandle,
		by: cool.Point,
	): void {
		const data = RenderGeometrySection.currentPart();
		const left =
			data ?
				Turn3DInteraction.whereTheKeysLeft(
					selection.selectedObjects(),
					data.version,
				)
			:	null;
		const scale = Scale3DInteraction.prepare(selection, handle, left);
		if (!scale) return;
		Turn3DInteraction.asAKeyStep(() =>
			scale.finish(
				new cool.SimplePoint(scale.start.x + by.x, scale.start.y + by.y),
			),
		);
	}

	/// The scale of one of the eight, from the objects as the records hold them or, where left
	/// is given, as the keys left them.
	private static prepare(
		selection: SelectionSection,
		handle: SelectionHandle,
		left: {
			transforms: Map<number, cool.Matrix3D>;
			frame: cool.Range2D | null;
		} | null,
	): Scale3DInteraction | null {
		const data = RenderGeometrySection.currentPart();
		const objectIds = selection.selectedObjects();
		if (!data || !Move3DInteraction.movesIn3D(objectIds)) return null;
		const what = Turn3DInteraction.turnsIn(objectIds);
		const recorded = Turn3DInteraction.boxOf(objectIds);
		const view = what && data.objects.get(what.sceneId)?.scene3D;
		if (!what || !recorded || !view) return null;

		// where the handle stands on the box, which is not always where its kind says: the
		// square of a 3D object can be drawn turned over
		const share = (at: number, from: number, size: number): number =>
			size > 0 ? Math.round(((at - from) / size) * 2) / 2 : 0.5;
		const place = new cool.Point(
			share(handle.point.x, recorded.minX, recorded.width),
			share(handle.point.y, recorded.minY, recorded.height),
		);
		// the box the objects stand in now, and the handle at its place there
		const box = left?.frame ?? recorded;
		const start = new cool.SimplePoint(
			box.minX + place.x * box.width,
			box.minY + place.y * box.height,
		);

		const toTheSquare = cool.Matrix2D.fromArray(view.placement)?.invert();
		const projection = cool.Matrix3D.fromArray(view.projection);
		const deviceToView = cool.Matrix3D.fromArray(view.deviceToView);
		const orientation = cool.Matrix3D.fromArray(view.orientation);
		const orientationInverse = orientation?.invert();
		const fromTheSquare =
			projection && deviceToView ?
				projection.then(deviceToView).invert()
			:	null;
		if (!toTheSquare || !fromTheSquare || !orientation || !orientationInverse)
			return null;

		const turnedOnes: (TurnedIn3D & { depth: number })[] = [];
		for (const objectId of what.objectIds) {
			const before =
				left?.transforms.get(objectId) ??
				cool.Scene3D.transformOf(data, objectId);
			const outer = cool.Scene3D.outerTransformOf(data, objectId);
			const outerInverse = outer.invert();
			const middle = cool.Scene3D.middleInItsOwnSpace(data, objectId);
			if (!before || !outerInverse || !middle || !projection || !deviceToView)
				return null;
			/*
				The depth on the screen the points of the drag are taken at: that of the object's
				middle as the camera sees it, so the place that stays lies on the object's edge as
				one sees it. The office takes the depth of the middle in the object's own space
				instead, which only matches for an object centred at nought.
			*/
			const seen = before
				.then(outer)
				.then(orientation)
				.then(projection)
				.then(deviceToView)
				.apply(middle);
			turnedOnes.push({
				id: objectId,
				before: before,
				outer: outer,
				outerInverse: outerInverse,
				depth: seen.z,
			});
		}

		return new Scale3DInteraction(
			selection,
			data,
			what.sceneId,
			what.objectIds,
			toTheSquare,
			fromTheSquare,
			orientation,
			orientationInverse,
			turnedOnes,
			box,
			place,
			// the drag starts at the handle itself, as the office's does
			start,
		);
	}

	public move(to: cool.SimplePoint, event?: MouseEvent): void {
		const fromTheMiddle = event?.altKey === true;
		const fixed =
			fromTheMiddle ?
				new cool.Point(
					(this.box.minX + this.box.maxX) / 2,
					(this.box.minY + this.box.maxY) / 2,
				)
			:	new cool.Point(
					this.box.minX + (1 - this.place.x) * this.box.width,
					this.box.minY + (1 - this.place.y) * this.box.height,
				);

		for (const one of this.turnedOnes) {
			const intoTheEye = (x: number, y: number): cool.Point3D => {
				const onTheSquare = this.toTheSquare.apply(x, y);
				return this.fromTheSquare.apply(
					new cool.Point3D(onTheSquare.x, onTheSquare.y, one.depth),
				);
			};
			const from = intoTheEye(this.start.x, this.start.y);
			const next = intoTheEye(to.x, to.y);
			const stays = intoTheEye(fixed.x, fixed.y);

			const factor = (was: number, now: number): number =>
				was !== 0 ? now / was : 1;
			// a handle in the middle of a side scales along its own axis only
			const acrossOnly = !fromTheMiddle && this.place.y === 0.5;
			const downOnly = !fromTheMiddle && this.place.x === 0.5;
			let x = downOnly ? 1 : factor(from.x - stays.x, next.x - stays.x);
			let y = acrossOnly ? 1 : factor(from.y - stays.y, next.y - stays.y);
			if (event?.shiftKey) {
				if (Math.abs(x) > Math.abs(y)) y = x;
				else x = y;
			}

			this.scaled.set(
				one.id,
				one.before
					.then(one.outer)
					.then(this.orientation)
					.then(cool.Matrix3D.translation(-stays.x, -stays.y, -stays.z))
					.then(cool.Matrix3D.scaling(x, y, 1))
					.then(cool.Matrix3D.translation(stays.x, stays.y, stays.z))
					.then(this.orientationInverse)
					.then(one.outerInverse),
			);
		}

		this.ghost = cool.Scene3D.outlineAfter(
			this.data,
			this.sceneId,
			this.scaled,
			this.objectIds,
		);
		this.clones = Turn3DInteraction.followIn3D(
			this.clones,
			this.data,
			this.sceneId,
			this.scaled,
			() => this.selection.redraw(),
		);
		this.selection.containerObject?.requestReDraw();
	}

	public finish(to: cool.SimplePoint, event?: MouseEvent): void {
		this.move(to, event);
		// the copy goes first, so the change handed over goes to the objects
		this.clones?.end();
		if (!this.ghost) return;
		// after a drag on the engine's copies the last copy stays until the new picture is there
		Turn3DInteraction.send(
			this.data,
			this.sceneId,
			this.scaled,
			this.outline(),
			this.ghost?.frame ?? null,
			this.goesWithoutCopies(),
		);
	}

	/// The handles hide while the objects are scaled, as they stand where the objects were.
	public handles(known: SelectionHandle[]): SelectionHandle[] {
		return this.ghost ? [] : known;
	}

	public changedIn3D(): Changed3D | null {
		return this.ghost ?
				{
					data: this.data,
					sceneId: this.sceneId,
					objectIds: this.objectIds,
					transforms: this.scaled,
				}
			:	null;
	}

	public outline(): cool.ObjectPathPolygon[] | null {
		return this.ghost ?
				this.ghost.lines.map((line: cool.Polygon2D) => ({
					closed: line.closed,
					points: line.points.map((point: cool.Point) => ({
						x: point.x,
						y: point.y,
					})),
				}))
			:	null;
	}
}
