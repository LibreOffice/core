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
		The pictures of the 3D scenes in the copies come at the size they are drawn at, with a
		quality between 0 and 1: the part of a frame of frame milliseconds the line leaves to the
		engine, as its round trip goes off it. Below 1 the engine draws them faster and less good,
		as its own measure of the time says, so a fast line gets sharp ones and a slow line quick
		ones. A copy never asks the full quality, as the engine then takes all the time it needs.
	*/
	private static readonly frame: number = 150;
	private static readonly leastSceneQuality: number = 0.1;
	private static readonly mostSceneQuality: number = 0.95;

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
		change waiting and of the change on its way, and of the copies drawn the mapping each of
		them has and the one its object had at the start, by object id. The copies are drawn
		mapped from their own mapping onto the one the newest step gives, so they follow the
		mouse and only their look comes later.
	*/
	private newest: ObjectChange | null = null;
	private waitingFor: ObjectChange | null = null;
	private sentFor: ObjectChange | null = null;
	private answered: Map<number, CopyMapping> | null = null;

	/// the newest answer while it waits for its pictures, and the timer that looks again
	private incoming: Incoming | null = null;
	private pictureTimer: ReturnType<typeof setTimeout> | null = null;

	private constructor(objectIds: number[], redraw: () => void) {
		this.generation = ++CloneInteraction.generations;
		this.objectIds = objectIds;
		this.redraw = redraw;
	}

	/// The quality the pictures of 3D scenes in the copies are asked with, at the round trip of
	/// the line now.
	public static sceneQuality(): number {
		const line = ConnectionSpeed.roundTrip() ?? 0;
		return Math.min(
			CloneInteraction.mostSceneQuality,
			Math.max(
				CloneInteraction.leastSceneQuality,
				1 - line / CloneInteraction.frame,
			),
		);
	}

	/// The longest time in milliseconds a drag waits for an answer of the engine with its
	/// copies, where nothing else is set.
	public static readonly usualLimit: number = 500;

	/// The longest time in milliseconds a drag waits for an answer of the engine with its copies,
	/// before it goes on without them: the setting vectorEngineGhosts, usualLimit by default; 0
	/// switches the copies off.
	public static limit(): number {
		if (CloneInteraction.limitSet !== null) return CloneInteraction.limitSet;
		const value =
			window.prefs?.getNumber(
				'vectorEngineGhosts',
				CloneInteraction.usualLimit,
			) ?? CloneInteraction.usualLimit;
		return value >= 0 ? value : CloneInteraction.usualLimit;
	}

	/// The longest time set for this session in the debug panel, in milliseconds, which takes the
	/// place of the setting; null while none was set.
	private static limitSet: number | null = null;

	public static setLimit(milliseconds: number): void {
		CloneInteraction.limitSet = Math.max(0, milliseconds);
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
		matrix: cool.Matrix2D | ObjectChange | null,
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
			if (!wanted || CloneInteraction.drawnIn3DHere(named)) return null;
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
	public change(
		message: string,
		given: cool.Matrix2D | ObjectChange | null = null,
	): void {
		if (this.ended || this.givenUp) return;
		const change = given ? ObjectChange.from(given) : null;
		this.newest = change;
		if (message === (this.waiting ?? this.lastMessage)) return;
		this.waiting = message;
		this.waitingFor = change;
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
				String(app.twipsToPixels) +
				'&Quality=' +
				String(CloneInteraction.sceneQuality()),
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
		// a change still on its way brings a copy, which stands in until the objects are drawn
		const comes =
			!this.givenUp && (this.sentAt !== 0 || this.incoming !== null);
		if (!this.copies.size && !comes) this.forget();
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

	/// What the drag did since the state the copy of that object was answered for, to draw it
	/// with.
	public sinceTheAnswer(objectId: number): cool.Matrix2D {
		const answered = this.answered?.get(objectId);
		const newest = this.newest?.of(objectId);
		if (!answered || !newest) return cool.Matrix2D.IDENTITY;

		const target = answered.start.then(newest);
		const back = CloneInteraction.laidLike(answered.copy, target).invert();
		return back ? back.then(target) : cool.Matrix2D.IDENTITY;
	}

	/*
		The mapping of the copy with its square laid down the way the target lies, one of the
		eight ways a square can lie on the same place. The engine may answer a mirror with
		another of them, a turn by half and the mirror across the other axis, which covers the
		same place and shows the same picture.
	*/
	private static laidLike(
		copy: cool.Matrix2D,
		target: cool.Matrix2D,
	): cool.Matrix2D {
		const likeness = (one: number[], other: number[]): number => {
			const length =
				Math.hypot(one[0], one[1]) * Math.hypot(other[0], other[1]);
			return length ? (one[0] * other[0] + one[1] * other[1]) / length : 0;
		};

		let best = copy;
		let bestLikeness = Number.NEGATIVE_INFINITY;
		for (const crosses of [false, true])
			for (const acrossBack of [false, true])
				for (const downBack of [false, true]) {
					// where the corner 0, 0 and the ends of the two axes go on the square
					const place = (x: number, y: number): number[] => {
						const [u, v] = crosses ? [y, x] : [x, y];
						return [acrossBack ? 1 - u : u, downBack ? 1 - v : v];
					};
					const [e, f] = place(0, 0);
					const [ax, ay] = place(1, 0);
					const [dx, dy] = place(0, 1);
					const laid = new cool.Matrix2D(
						ax - e,
						ay - f,
						dx - e,
						dy - f,
						e,
						f,
					).then(copy);

					const alike =
						likeness([laid.a, laid.b], [target.a, target.b]) +
						likeness([laid.c, laid.d], [target.c, target.d]);
					if (alike > bestLikeness + 1e-9) {
						bestLikeness = alike;
						best = laid;
					}
				}
		return best;
	}

	/// The flat outlines of the copies that are custom shapes, where the drag has them now, or
	/// null where there are none.
	public outline(): cool.ObjectPathPolygon[] | null {
		const polygons = Array.from(this.outlines.entries())
			.flatMap(([objectId, polygons]) =>
				polygons.map((polygon: cool.ObjectPathPolygon) => ({
					polygon: polygon,
					since: this.sinceTheAnswer(objectId),
				})),
			)
			.map(({ polygon, since }) => ({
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
			// a picture that loaded may be the last one the newest answer waits for, which then
			// is drawn at once, before the engine answers again
			if (shown?.incoming) {
				shown.takeWhatCanBeDrawn();
				if (!shown.incoming) shown.redraw();
			}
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

		this.sentAt = 0;
		if (!this.ended) this.sendAfterTheGap();
		this.redraw();
	}

	/*
		The mapping each of the copies has, which comes with its picture, and the one its object
		had at the start, by object id: an answer can come before the engine took the change sent
		just before it, so the copies are mapped from what they show, never from what was sent.
		Null where no copy tells it, and for a drag that changes no mapping.
	*/
	private static mappingOf(
		copies: cool.SlideObject[],
		sent: ObjectChange | null,
	): Map<number, CopyMapping> | null {
		if (!sent) return null;
		const found = new Map<number, CopyMapping>();
		for (const copy of copies) {
			const start =
				copy.id !== undefined ?
					RenderGeometrySection.transformOf(copy.id)
				:	null;
			const mapping = cool.Matrix2D.fromArray(copy.transform);
			if (copy.id !== undefined && start && mapping && mapping.invert())
				found.set(copy.id, { copy: mapping, start: start });
		}
		return found.size ? found : null;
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
			// the look goes to the newest answer, whose pictures may not have come yet
			if (!this.pictureTimer)
				this.pictureTimer = setTimeout(() => {
					this.pictureTimer = null;
					if (!this.incoming) return;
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
	mapping: Map<number, CopyMapping> | null;
}

/// The mapping a copy has, and the one its object had when the drag began.
interface CopyMapping {
	copy: cool.Matrix2D;
	start: cool.Matrix2D;
}
