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

	/// the least time between two changes sent, in milliseconds, so a fast engine is not asked
	/// at every move of the mouse
	private static readonly gap: number = 50;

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

	private constructor(objectIds: number[], redraw: () => void) {
		this.generation = ++CloneInteraction.generations;
		this.objectIds = objectIds;
		this.redraw = redraw;
	}

	/// The longest round trip in milliseconds a drag runs on copies with: the setting
	/// vectorEngineGhosts, 1000 by default, so only a very slow connection goes without them;
	/// 0 switches the copies off.
	private static limit(): number {
		const value = window.prefs?.getNumber('vectorEngineGhosts', 1000) ?? 1000;
		return value >= 0 ? value : 1000;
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

	/// The drag whose copies are drawn now, running or ended and not answered yet, or null.
	public static drawn(): CloneInteraction | null {
		return CloneInteraction.shown;
	}

	/// Sends the change for the newest state of the drag, or keeps it until the one on its way
	/// is answered.
	public change(message: string): void {
		if (this.ended || this.givenUp) return;
		if (message === (this.waiting ?? this.lastMessage)) return;
		this.waiting = message;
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

	/// The drag goes on as the client draws it, without copies.
	private giveUp(): void {
		this.givenUp = true;
		this.waiting = null;
		this.copies = new Map();
		this.outlines = new Map();
		this.redraw();
	}

	private send(message: string): void {
		this.waiting = null;
		this.sentAt = Date.now();
		this.lastSent = this.sentAt;
		this.lastMessage = message;
		app.socket.sendMessage(message);
		app.socket.sendMessage(
			'commandvalues command=.uno:InteractionGhost?Generation=' +
				String(this.generation),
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

	private forget(): void {
		if (CloneInteraction.shown !== this) return;
		CloneInteraction.shown = null;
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

	/// The flat outlines of the copies that are custom shapes, or null where there are none.
	public outline(): cool.ObjectPathPolygon[] | null {
		const polygons = Array.from(this.outlines.values()).flat();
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
				shown.forget();
		});
	}

	private takeTheAnswer(values: any): void {
		if (values?.generation !== this.generation || values.interaction !== true)
			return;
		if (this.givenUp) return;
		if (Date.now() - this.sentAt > CloneInteraction.limit()) {
			this.giveUp();
			return;
		}

		const copies: cool.SlideObject[] =
			Array.isArray(values.objects) ? values.objects : [];
		this.copies = new Map();
		for (const copy of copies)
			if (copy.id !== undefined && this.objectIds.includes(copy.id))
				this.copies.set(copy.id, copy);
		RenderManager.useResourcesOf('interaction', copies);

		this.outlines = new Map();
		for (const one of Array.isArray(values.outlines) ? values.outlines : [])
			if (this.objectIds.includes(one?.id) && Array.isArray(one.outline))
				this.outlines.set(one.id, one.outline);

		this.sentAt = 0;
		if (!this.ended) this.sendAfterTheGap();
		this.redraw();
	}
}
