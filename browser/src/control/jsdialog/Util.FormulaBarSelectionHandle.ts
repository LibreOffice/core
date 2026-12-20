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
 * Util.FormulaBarSelectionHandle - a selection handle for the calc formulabar
 * Contrast with TextSelectionHandle section
 */

// A place between two characters of the text in the formula bar.
interface FormulaBarPlace {
	line: number;
	column: number;
}

// The text of the formula bar, for a handle that selects in it.
interface FormulaBarText {
	// The place nearest to [x, y] in client coordinates, null when there is no text.
	nearestPlace(point: number[]): FormulaBarPlace | null;

	lineHeight(): number;

	// Asks the engine for the selection from anchor to cursor.
	select(anchor: FormulaBarPlace, cursor: FormulaBarPlace): void;
}

// One drag of a handle, from the finger that goes down to the finger that is lifted. The other end
// of the selection stays where it was when the drag began.
class FormulaBarHandleDrag {
	// Where the finger is now, as [x, y] in client coordinates.
	public finger: number[];

	// anchor is the end of the selection that stays in place. finger is where the finger went down
	// and place is where the handle stands in the text, both as [x, y] in client coordinates.
	constructor(
		readonly touchId: number,
		readonly anchor: FormulaBarPlace,
		readonly halfLine: number,
		finger: number[],
		place: number[],
	) {
		this.finger = finger;
		this.grabOffset = [finger[0] - place[0], finger[1] - place[1]];
	}

	// How far the finger was from the place in the text when it went down, as [x, y].
	private readonly grabOffset: number[];

	// The place that the dragged end went to last, null before the first one.
	private lastPlace: string | null = null;

	// The point in the text for a finger at [x, y].
	public textPoint(finger: number[]): number[] {
		return [finger[0] - this.grabOffset[0], finger[1] - this.grabOffset[1]];
	}

	public isAt(place: FormulaBarPlace): boolean {
		return this.lastPlace === place.line + ',' + place.column;
	}

	public goTo(place: FormulaBarPlace) {
		this.lastPlace = place.line + ',' + place.column;
	}
}

type FormulaBarSelectionHandleSide = 'start' | 'end';
class FormulaBarSelectionHandle {
	// How long a finger that rests above or below the formula bar waits before it selects the
	// next row.
	private static readonly repeatDelay = 100;

	readonly width: number = 30;
	private visible: boolean = false;
	// The side of its place that the handle hangs on, which also chooses its image.
	private side: FormulaBarSelectionHandleSide;

	private element: HTMLDivElement;
	private wrapper: HTMLDivElement;

	private text: FormulaBarText;

	// The drag of the handle, null when no finger holds it.
	private drag: FormulaBarHandleDrag | null = null;

	private moveTask: TaskId | null = null;
	private repeatTimer: ReturnType<typeof setTimeout> | null = null;

	// The other end of the selection, as it was drawn last.
	otherEnd: FormulaBarPlace = { line: 0, column: 0 };

	// The handle of the other end. A handle takes a finger only while this one has none.
	otherHandle: FormulaBarSelectionHandle | null = null;

	/**
	 * @param selectionLayer The layer that the formulabar's custom selections are placed in - we'll display relative to this element
	 * @param side The side of the formula bar that this handle is on
	 * @param text The text that a drag of the handle selects in
	 */
	constructor(
		wrapper: HTMLDivElement,
		handleLayer: HTMLDivElement,
		side: FormulaBarSelectionHandleSide,
		text: FormulaBarText,
	) {
		this.side = side;
		this.text = text;
		this.element = window.L.DomUtil.create(
			'div',
			`formulabar-selection-handle-${side}`,
			handleLayer,
		);
		// The handle shows once it has a place at an end of a selection.
		this.element.style.visibility = 'hidden';
		this.wrapper = wrapper;
		this.wrapper.addEventListener('scroll', () => this.requestVisible());

		// A touch keeps its events on the element it began on, so the drag goes on when the
		// finger leaves the handle and when the handle moves to another place in the text.
		this.element.addEventListener(
			'touchstart',
			(event) => this.onTouchStart(event),
			{ passive: false },
		);
		this.element.addEventListener('touchmove', (event) =>
			this.onTouchMove(event),
		);
		this.element.addEventListener('touchend', (event) =>
			this.onTouchEnd(event),
		);
		this.element.addEventListener('touchcancel', (event) =>
			this.onTouchEnd(event),
		);
	}

	// A finger that rests above or below the formula bar scrolls the bar by one line toward it
	// after repeatDelay, and selects up to the row that came into view. direction is -1 for a
	// finger above the bar and 1 for a finger below it.
	private repeat(direction: number) {
		if (this.repeatTimer !== null) return;

		this.repeatTimer = app.timerRegistry.setTimeout(
			'formulabarhandledrag',
			() => {
				this.repeatTimer = null;
				if (!this.drag) return;

				// The bar is read before it is scrolled, and the selection moves in the next
				// frame, when the layout of the scrolled bar is done.
				const wrapper = this.wrapper;
				const scrolledTo = wrapper.scrollTop;
				const end =
					direction < 0 ? 0 : wrapper.scrollHeight - wrapper.clientHeight;
				if (Math.abs(end - scrolledTo) < 1) return;

				wrapper.scrollTop = scrolledTo + direction * 2 * this.drag.halfLine;
				this.requestMove();
			},
			FormulaBarSelectionHandle.repeatDelay,
		);
	}

	private stopRepeat() {
		if (this.repeatTimer !== null) {
			app.timerRegistry.clearTimeout(this.repeatTimer);
			this.repeatTimer = null;
		}
	}

	setSide(side: FormulaBarSelectionHandleSide) {
		if (side === this.side) return;

		this.element.classList.remove(`formulabar-selection-handle-${this.side}`);
		this.element.classList.add(`formulabar-selection-handle-${side}`);
		this.side = side;
	}

	setPosition(point: cool.SimplePoint) {
		let offsetX = 0;
		if (this.side === 'start') {
			offsetX = -this.width;
		}

		const lPoint = new cool.Point(point.x + offsetX, point.y);
		// The handle layer is placed relative to the scrolled text, so the handle takes plain
		// left and top values.
		window.L.DomUtil.setPosition(this.element, lPoint, true);
	}

	isDragging(): boolean {
		return this.drag !== null;
	}

	private onTouchStart(event: TouchEvent) {
		// Claim the touch. The browser then delivers touchmove from the first pixel
		// (even inside the tap slop) and synthesizes no mouse events on release, so a
		// short drag still moves the handle and the selection it made survives the
		// finger lifting off the text.
		event.preventDefault();
		event.stopPropagation();

		if (this.drag || (this.otherHandle && this.otherHandle.isDragging()))
			return;

		const touch = event.changedTouches[0];

		// The handle hangs below the place it stands on, which is the middle of a line of text.
		const box = this.element.getBoundingClientRect();
		const halfLine = this.text.lineHeight() / 2;
		const textSide = this.side === 'start' ? this.width : 0;
		this.drag = new FormulaBarHandleDrag(
			touch.identifier,
			this.otherEnd,
			halfLine,
			[touch.clientX, touch.clientY],
			[box.left + textSide, box.top - halfLine],
		);
	}

	private onTouchMove(event: TouchEvent) {
		const drag = this.drag;
		const touch = Array.from(event.touches).find(
			(candidate) => drag !== null && candidate.identifier === drag.touchId,
		);
		if (!drag || !touch) return;

		drag.finger = [touch.clientX, touch.clientY];

		this.requestMove();
	}

	// One move of the selection per frame, to where the finger is then.
	private requestMove() {
		if (this.moveTask === null) {
			this.moveTask = app.layoutingService.appendLayoutingTask(() => {
				this.moveTask = null;
				this.moveSelection();
			});
		}
	}

	private onTouchEnd(event: TouchEvent) {
		const drag = this.drag;
		const ended = Array.from(event.changedTouches).some(
			(candidate) => drag !== null && candidate.identifier === drag.touchId,
		);
		if (!ended) return;

		// A move that still waits for its frame is done now, so the selection ends where the
		// finger was lifted.
		if (this.moveTask !== null) {
			app.layoutingService.cancelLayoutingTask(this.moveTask);
			this.moveTask = null;
			this.moveSelection();
		}

		this.stopRepeat();
		this.drag = null;
	}

	// Selects up to the place in the text that is nearest to the finger. A finger above or below
	// the formula bar reaches the first or the last row that the bar shows, and the bar scrolls
	// toward it line by line. The selection is drawn when the engine answers.
	private moveSelection() {
		const drag = this.drag;
		if (!drag) return;

		const bar = this.wrapper.getBoundingClientRect();
		const point = drag.textPoint(drag.finger);
		const firstRow = bar.top + drag.halfLine;
		const lastRow = Math.max(bar.bottom - drag.halfLine, firstRow);
		let direction = 0;
		let reachedY = point[1];
		if (point[1] < bar.top) {
			direction = -1;
			reachedY = firstRow;
		} else if (point[1] > bar.bottom) {
			direction = 1;
			reachedY = lastRow;
		}

		if (direction === 0) this.stopRepeat();
		else this.repeat(direction);

		const place = this.text.nearestPlace([point[0], reachedY]);
		if (place && !drag.isAt(place)) {
			drag.goTo(place);
			this.text.select(drag.anchor, place);
		}
	}

	/**
	 * This is 'requestVisible' rather than 'setVisible' because it doesn't provide a guarentee that or when the element
	 * will become visible
	 *
	 * It, for example, *will not* become visible if the touchscreen is not being used, if the document is read-only or
	 * if the formula bar does not have the focus
	 *
	 * If the 'visible' parameter is not specified, this will recalculate visibility based on the most recent provided
	 * visibility and the current state of the world (e.g. for if this scrolls into view). Most of the time you won't need
	 * to do this manually
	 *
	 * @param visible Whether the handle should be visible. Leave undefined to recalculate visibility based on the previously specified value
	 */
	requestVisible(visible?: boolean) {
		if (visible !== undefined) {
			this.visible = visible;
		}

		app.layoutingService.appendLayoutingTask(() => {
			if (
				!this.visible ||
				!window.touch.currentlyUsingTouchscreen() ||
				!app.map.calcInputBarHasFocus()
			) {
				this.element.style.visibility = 'hidden';
				return;
			}

			const wrapperRect = this.wrapper.getBoundingClientRect();
			const elementRect = this.element.getBoundingClientRect();
			// The handle top sits on the bottom of the line it marks. Handles are hidden if the
			// middle of that line is outside of the formula bar.
			const lineMiddle = elementRect.top - this.text.lineHeight() / 2;
			if (wrapperRect.top > lineMiddle || wrapperRect.bottom < lineMiddle) {
				this.element.style.visibility = 'hidden';
				return;
			}

			this.element.style.visibility = 'visible';
		});
	}
}
