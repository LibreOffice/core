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

/*
	A drag that runs on copies of the objects, which the engine holds for this view from the
	begin to the end of the drag. During the drag the usual setters go out, and the engine
	applies them to the copies and leaves the objects, their undo and the other views alone; the
	copies come back as entries of the objects, which are drawn as the drag's ghost and never
	taken into the part.

	The mouse never waits for the engine: one change is on its way at a time, at least 50 ms
	after the one before, and the newest change waits for that and takes the place of an older
	waiting one, so a slow engine makes the ghost come later, not the drag slower, and a fast one
	is not asked at every move of the mouse. Each drag has a generation of its own, which its
	answers repeat, so an answer to an earlier drag is told apart.
*/
class CloneInteraction {
	/// the generation of the newest drag
	private static generations: number = 0;

	/// the drag that runs, or the one that ended and is drawn until the engine answers for its
	/// objects
	private static shown: CloneInteraction | null = null;

	/// whether the answers of the engine are listened to, which is once
	private static following: boolean = false;

	/// how long the copies of an ended drag stay drawn at most, as an engine that refuses the
	/// change answers nothing for the objects
	private static readonly lingering: number = 3000;

	/// the owner of the pictures the copies draw: those of the copies drawn and of the newest
	/// answer, one drag at a time
	private static readonly owner: string = 'interaction';

	/// the least time between two changes sent, in milliseconds, so a fast engine is not asked
	/// at every move of the mouse
	private static readonly gap: number = 50;

	/*
		The pictures of the 3D scenes in the copies come smaller than they are drawn, by steps of
		a square root of two of their sides: by two steps at first, half the sides, which a
		quarter of the pixels draws and sends four times as fast. An answer slower than slow
		makes them a step smaller, one faster than fast a step sharper, up to the size they are
		drawn at. The step stays from one drag to the next.
	*/
	private static sceneReduction: number = 2;
	private static readonly mostSceneReduction: number = 4;
	private static readonly slow: number = 200;
	private static readonly fast: number = 80;

	/// whether one of the objects is a 3D scene, holds one or lies in one
	private readonly withScenes: boolean;

	private readonly generation: number;
	private readonly objectIds: number[];
	private readonly redraw: () => void;
	private ended: boolean = false;
	/// whether an answer took longer than the setting allows, which ends asking for this drag
	private givenUp: boolean = false;

	/// when the change on its way was sent, or 0 when none is
	private sentAt: number = 0;
	/// when the last change was sent, or 0 before the first
	private lastSent: number = 0;
	/// the last change sent, which a mouse that rests sends again
	private lastMessage: string | null = null;
	/// the newest change that waits for the one on its way or for the gap, or null
	private waiting: string | null = null;
	/// the timer that sends the waiting change once the gap is over
	private gapTimer: ReturnType<typeof setTimeout> | null = null;

	/// the copies as the engine answered them last, by object id
	private copies: Map<number, cool.SlideObject> = new Map();
	/// the flat outlines of the copies that are custom shapes, by object id
	private outlines: Map<number, cool.ObjectPathPolygon[]> = new Map();

	/*
		For a drag that changes the objects by a mapping: the change of the newest step, of the
		change waiting and of the change on its way, and of the copies drawn the mapping one of
		them has and the one its object had at the start. The copies are drawn mapped from their
		own mapping onto the one the newest step gives, so they follow the mouse and only their
		look comes later.
	*/
	private newest: cool.Matrix2D | null = null;
	private waitingFor: cool.Matrix2D | null = null;
	private sentFor: cool.Matrix2D | null = null;
	private answered: CopyMapping | null = null;

	/// the newest answer while it waits for its pictures, and the timer that looks again
	private incoming: Incoming | null = null;
	private pictureTimer: ReturnType<typeof setTimeout> | null = null;

	private constructor(objectIds: number[], redraw: () => void) {
		this.generation = ++CloneInteraction.generations;
		this.objectIds = objectIds;
		this.redraw = redraw;
		this.withScenes = CloneInteraction.touchesScenes(objectIds);
	}

	/// Whether one of the objects is a 3D scene, holds one or lies in one.
	private static touchesScenes(objectIds: number[]): boolean {
		const data = RenderGeometrySection.currentPart();
		if (!data) return false;
		if (
			objectIds.some(
				(objectId) => cool.Scene3D.sceneOf(data, objectId) !== undefined,
			)
		)
			return true;
		for (const [sceneId, object] of data.objects)
			if (
				object.scene3D &&
				objectIds.some((objectId) =>
					cool.Scene3D.liesIn(data, sceneId, objectId),
				)
			)
				return true;
		return false;
	}

	/// Takes the time an answer took into the step of the scene pictures.
	private static tookForScenes(milliseconds: number): void {
		if (milliseconds > CloneInteraction.slow)
			CloneInteraction.sceneReduction = Math.min(
				CloneInteraction.mostSceneReduction,
				CloneInteraction.sceneReduction + 1,
			);
		else if (milliseconds < CloneInteraction.fast)
			CloneInteraction.sceneReduction = Math.max(
				0,
				CloneInteraction.sceneReduction - 1,
			);
	}

	/// The longest round trip in milliseconds a drag runs on copies with where nothing else is
	/// set.
	public static readonly usualLimit: number = 500;

	/// The longest round trip in milliseconds a drag runs on copies with: the setting
	/// vectorEngineGhosts, usualLimit by default, so a connection slower than a usual one goes
	/// without them; 0 switches the copies off.
	public static limit(): number {
		if (CloneInteraction.limitSet !== null) return CloneInteraction.limitSet;
		const value =
			window.prefs?.getNumber(
				'vectorEngineGhosts',
				CloneInteraction.usualLimit,
			) ?? CloneInteraction.usualLimit;
		return value >= 0 ? value : CloneInteraction.usualLimit;
	}

	/// The longest round trip set for this session in the debug panel, in milliseconds, which
	/// takes the place of the setting; null while none was set.
	private static limitSet: number | null = null;

	public static setLimit(milliseconds: number): void {
		CloneInteraction.limitSet = Math.max(0, milliseconds);
	}

	/// Whether drags go without copies of the engine: they are switched off, or the connection
	/// is slower now than the setting allows, measured or held back by the debug panel.
	public static tooSlow(): boolean {
		const debug = app.map?._debug;
		const heldBack = debug?.messageDelayOn ? 2 * debug.messageDelayMs : 0;
		return (
			!CloneInteraction.enabled() ||
			heldBack > CloneInteraction.limit() ||
			ConnectionSpeed.isSlowerThan(CloneInteraction.limit())
		);
	}

	/// Whether drags run on copies in the engine. Off, a drag shows only what the client draws
	/// of it.
	public static enabled(): boolean {
		return CloneInteraction.limit() > 0;
	}

	/// Begins a drag on copies of those objects; one that was shown before goes.
	public static begin(
		objectIds: number[],
		redraw: () => void,
	): CloneInteraction {
		CloneInteraction.follow();
		const running = new CloneInteraction(objectIds, redraw);
		CloneInteraction.shown = running;
		app.socket.sendMessage(
			'commandvalues command=.uno:BeginInteraction?Ids=' +
				objectIds.join(',') +
				'&Generation=' +
				String(running.generation),
		);
		return running;
	}

	/*
		Follows a drag that changes the objects by a mapping, a turn, a scale or a shear: where one
		of the objects the change names looks different after it than its picture turned or
		stretched, the drag runs on copies, begun at the first step, and each step sends the
		mappings the objects would get. Answers the drag on copies, or null where none runs.
	*/
	public static followTheMapping(
		running: CloneInteraction | null,
		objectIds: number[],
		matrix: cool.Matrix2D | null,
		what: 'turn' | 'scale' | 'shear',
		redraw: () => void,
	): CloneInteraction | null {
		if (!matrix || !CloneInteraction.enabled()) return running;
		if (!SelectionSection.withinReason(objectIds, matrix)) return running;

		const reached = SelectionSection.mappingsFor(objectIds, matrix);
		const message = SelectionSection.mappingsMessage(reached, what);
		if (!message) return running;

		if (!running) {
			const named = Array.from(reached.keys());
			const wanted = named.some((objectId: number) =>
				RenderGeometrySection.objectOf(objectId)?.engineGhostFor?.includes(
					what,
				),
			);
			if (
				!wanted ||
				CloneInteraction.drawnIn3DHere(named) ||
				CloneInteraction.tooSlow()
			)
				return null;
			running = CloneInteraction.begin(named, redraw);
		}
		running.change(message, matrix);
		return running;
	}

	/// Whether one of the objects is a 3D scene, or lies in one, that WebGL draws here. The ghost
	/// of such a drag is drawn here whole, so it needs no copies.
	public static drawnIn3DHere(objectIds: number[]): boolean {
		if (!cool.Scene3DPainter.isOn()) return false;
		const data = RenderGeometrySection.currentPart();
		return (
			!!data &&
			objectIds.some((objectId: number) => {
				const sceneId = cool.Scene3D.sceneOf(data, objectId);
				return sceneId !== undefined && cool.Scene3D.takes(data, sceneId);
			})
		);
	}

	/// The drag whose copies are drawn now, running or ended and not answered yet, or null.
	public static drawn(): CloneInteraction | null {
		return CloneInteraction.shown;
	}

	/// Sends the change for the newest state of the drag, or keeps it until the one on its way
	/// is answered.
	public change(message: string, matrix: cool.Matrix2D | null = null): void {
		if (this.ended || this.givenUp) return;
		this.newest = matrix;
		if (message === (this.waiting ?? this.lastMessage)) return;
		this.waiting = message;
		this.waitingFor = matrix;
		if (!this.sentAt) {
			this.sendAfterTheGap();
			return;
		}
		// copies that come later than that would lag too far behind the mouse
		if (Date.now() - this.sentAt > CloneInteraction.limit()) this.giveUp();
	}

	/// Sends the waiting change now, or once the gap since the last one is over.
	private sendAfterTheGap(): void {
		if (this.waiting === null || this.gapTimer) return;
		// the first change of a drag goes at once
		const rest =
			this.lastMessage === null ?
				0
			:	this.lastSent + CloneInteraction.gap - Date.now();
		if (rest <= 0) {
			this.send(this.waiting);
			return;
		}
		this.gapTimer = setTimeout(() => {
			this.gapTimer = null;
			if (!this.ended && !this.givenUp && !this.sentAt) this.sendAfterTheGap();
		}, rest);
	}

	/// Whether answers came too late for this drag, which then goes on without copies.
	public hasGivenUp(): boolean {
		return this.givenUp;
	}

	/// The drag goes on as the client draws it, without copies.
	private giveUp(): void {
		this.givenUp = true;
		this.waiting = null;
		this.copies = new Map();
		this.outlines = new Map();
		// an answer still loading its pictures is dropped too, else it comes back once loaded
		this.incoming = null;
		if (CloneInteraction.shown === this)
			RenderManager.releaseResourcesOf(CloneInteraction.owner);
		this.redraw();
	}

	private send(message: string): void {
		this.waiting = null;
		this.sentFor = this.waitingFor;
		this.sentAt = Date.now();
		this.lastSent = this.sentAt;
		this.lastMessage = message;
		ChangeOutbox.sendPast(message);
		app.socket.sendMessage(
			'commandvalues command=.uno:InteractionGhost?Generation=' +
				String(this.generation) +
				'&PixelsPerTwip=' +
				String(
					app.twipsToPixels *
						Math.pow(Math.SQRT1_2, CloneInteraction.sceneReduction),
				),
		);
	}

	/*
		Ends the drag: the engine drops the copies, and the change sent after this goes to the
		objects. The copies stay drawn until the engine answers for one of the objects, so the
		ghost does not jump back to the objects as they were.
	*/
	public end(): void {
		if (this.ended) return;
		this.ended = true;
		this.waiting = null;
		app.socket.sendMessage(
			'commandvalues command=.uno:EndInteraction?Generation=' +
				String(this.generation),
		);
		if (!this.copies.size) this.forget();
		// an engine that refuses the change answers nothing for the objects
		else setTimeout(() => this.forget(), CloneInteraction.lingering);
	}

	/// Ends the drag and draws its copies no more, as an Escape does.
	public cancel(): void {
		this.end();
		this.forget();
	}

	/// Draws the copies no more once the pictures their objects are drawn by now have loaded,
	/// a 3D scene's new picture among them, so the objects show at once in their place.
	private forgetOnceDrawn(): void {
		if (CloneInteraction.shown !== this) return;
		const loading = this.objectIds.some((objectId: number) => {
			const picture = Turn3DInteraction.pictureOf(objectId);
			return (
				picture !== 0 && RenderManager.imageFor(picture)?.complete !== true
			);
		});
		// the lingering time of the end forgets them in any case
		if (loading) setTimeout(() => this.forgetOnceDrawn(), 50);
		else this.forget();
	}

	private forget(): void {
		if (CloneInteraction.shown !== this) return;
		CloneInteraction.shown = null;
		RenderManager.releaseResourcesOf(CloneInteraction.owner);
		this.redraw();
	}

	/// The ids of the objects the copies stand for.
	public ids(): number[] {
		return this.objectIds.filter((objectId: number) =>
			this.copies.has(objectId),
		);
	}

	/// The part's content with the copies in the place of their objects, to draw them from.
	public withTheCopies(
		data: cool.VectorPrimitivesData,
	): cool.VectorPrimitivesData {
		const objects = new Map(data.objects);
		for (const [objectId, copy] of this.copies) objects.set(objectId, copy);
		return { ...data, objects: objects };
	}

	/// What the drag did since the state the copies were answered for, to draw them with.
	public sinceTheAnswer(): cool.Matrix2D {
		const back = this.answered?.copy.invert();
		return back && this.answered && this.newest ?
				back.then(this.answered.start.then(this.newest))
			:	cool.Matrix2D.IDENTITY;
	}

	/// The flat outlines of the copies that are custom shapes, where the drag has them now, or
	/// null where there are none.
	public outline(): cool.ObjectPathPolygon[] | null {
		const since = this.sinceTheAnswer();
		const polygons = Array.from(this.outlines.values())
			.flat()
			.map((polygon: cool.ObjectPathPolygon) => ({
				...polygon,
				points: polygon.points.map((point: cool.ObjectPathPoint) => {
					const moved = since.apply(point.x, point.y);
					const behind =
						point.behindX !== undefined && point.behindY !== undefined ?
							since.apply(point.behindX, point.behindY)
						:	null;
					const ahead =
						point.aheadX !== undefined && point.aheadY !== undefined ?
							since.apply(point.aheadX, point.aheadY)
						:	null;
					return {
						...point,
						x: moved.x,
						y: moved.y,
						...(behind ? { behindX: behind.x, behindY: behind.y } : {}),
						...(ahead ? { aheadX: ahead.x, aheadY: ahead.y } : {}),
					};
				}),
			}));
		return polygons.length ? polygons : null;
	}

	private static follow(): void {
		if (CloneInteraction.following) return;
		CloneInteraction.following = true;
		app.map.on('commandvalues', (event: any) => {
			if (event.commandName !== '.uno:InteractionGhost') return;
			CloneInteraction.shown?.takeTheAnswer(event.commandValues);
		});
		// the copies of an ended drag go once the engine answers for one of their objects
		RenderManager.onVectorChanged((answered?: number[]) => {
			const shown = CloneInteraction.shown;
			if (!shown?.ended) return;
			if (
				!answered ||
				answered.some((objectId: number) => shown.objectIds.includes(objectId))
			)
				shown.forgetOnceDrawn();
		});
	}

	private takeTheAnswer(values: any): void {
		if (
			!values ||
			values.generation !== this.generation ||
			values.interaction !== true
		)
			return;
		if (this.givenUp) return;
		if (Date.now() - this.sentAt > CloneInteraction.limit()) {
			this.giveUp();
			return;
		}

		const copies: cool.SlideObject[] =
			Array.isArray(values.objects) ? values.objects : [];
		const incoming: Incoming = {
			copies: new Map(),
			outlines: new Map(),
			mapping: CloneInteraction.mappingOf(copies, this.sentFor),
		};
		for (const copy of copies)
			if (copy.id !== undefined && this.objectIds.includes(copy.id))
				incoming.copies.set(copy.id, copy);
		// copies of a drag by a mapping are drawn only with the mapping they show
		const usable = this.sentFor === null || incoming.mapping !== null;
		// the pictures of the copies drawn stay until the answer that takes their place is drawn
		RenderManager.useOnlyResourcesOf(CloneInteraction.owner, [
			...this.copies.values(),
			...copies,
		]);
		for (const one of Array.isArray(values.outlines) ? values.outlines : [])
			if (one && this.objectIds.includes(one.id) && Array.isArray(one.outline))
				incoming.outlines.set(one.id, one.outline);
		if (usable) {
			this.incoming = incoming;
			this.takeWhatCanBeDrawn();
		}

		if (this.withScenes)
			CloneInteraction.tookForScenes(Date.now() - this.sentAt);
		this.sentAt = 0;
		if (!this.ended) this.sendAfterTheGap();
		this.redraw();
	}

	/*
		The mapping one of the copies has, which comes with its picture, and the one its object had
		at the start: an answer can come before the engine took the change sent just before it, so
		the copies are mapped from what they show, never from what was sent. Null where no copy
		tells it, and for a drag that changes no mapping.
	*/
	private static mappingOf(
		copies: cool.SlideObject[],
		sent: cool.Matrix2D | null,
	): CopyMapping | null {
		if (!sent) return null;
		for (const copy of copies) {
			const start =
				copy.id !== undefined ?
					RenderGeometrySection.transformOf(copy.id)
				:	null;
			const mapping = cool.Matrix2D.fromArray(copy.transform);
			if (start && mapping && mapping.invert())
				return { copy: mapping, start: start };
		}
		return null;
	}

	/*
		An answer takes the place of the copies drawn once every picture it draws has arrived, a
		3D picture for one: until then the copies drawn before stay, or the objects as the client
		draws them, which looks better than nothing at all.
	*/
	private takeWhatCanBeDrawn(): void {
		const incoming = this.incoming;
		if (!incoming) return;

		const checksums = new Set<number>();
		new cool.VectorResourceWalker(checksums, new Set()).walkObjects(
			Array.from(incoming.copies.values()),
		);
		const ready = Array.from(checksums).every((checksum: number) => {
			const image = RenderManager.imageFor(checksum);
			return !!image && image.complete && image.naturalWidth > 0;
		});
		if (!ready) {
			if (!this.pictureTimer)
				this.pictureTimer = setTimeout(() => {
					this.pictureTimer = null;
					if (this.incoming !== incoming) return;
					this.takeWhatCanBeDrawn();
					this.redraw();
				}, CloneInteraction.gap);
			return;
		}

		this.copies = incoming.copies;
		this.outlines = incoming.outlines;
		this.answered = incoming.mapping;
		this.incoming = null;
		RenderManager.useOnlyResourcesOf(
			CloneInteraction.owner,
			Array.from(this.copies.values()),
		);
	}
}

/// An answer of the engine that waits for its pictures before it is drawn.
interface Incoming {
	copies: Map<number, cool.SlideObject>;
	outlines: Map<number, cool.ObjectPathPolygon[]>;
	mapping: CopyMapping | null;
}

/// The mapping a copy has, and the one its object had when the drag began.
interface CopyMapping {
	copy: cool.Matrix2D;
	start: cool.Matrix2D;
}
