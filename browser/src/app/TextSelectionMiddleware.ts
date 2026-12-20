/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

class TextSelections {
	// Below 4 are used for text selection handles, which are visible where mouse pointer doesn't exist (search "pointer: fine" in css).
	private static start: TextSelectionHandle;
	private static end: TextSelectionHandle;
	private static startRectangle: cool.SimpleRectangle | null = null; // This is the rectangle sent from the core side.
	private static endRectangle: cool.SimpleRectangle | null = null; // This is the rectangle sent from the core side.

	// True when the cursor of the selection is at its start, false when it is at its end.
	private static cursorAtStart: boolean = false;

	private static active: boolean = false; // Is there a text selection or not.

	// True while the user drags one of the handles.
	private static handleDragged: boolean = false;

	public static initiate() {
		this.start = new TextSelectionHandle(
			'selection_start_handle',
			30,
			44,
			new cool.SimplePoint(0, 0),
			'text-selection-handle-start',
			false,
		);
		this.end = new TextSelectionHandle(
			'selection_end_handle',
			30,
			44,
			new cool.SimplePoint(0, 0),
			'text-selection-handle-end',
			false,
		);

		app.sectionContainer.addSection(this.start);
		app.sectionContainer.addSection(this.end);
	}

	public static deactivate() {
		if (!this.active) return;

		this.active = false;
		this.startRectangle = null;
		this.endRectangle = null;
		app.map.fire('textselectionchange', { active: this.active });
		this.refreshHandles();

		// Schedule a redraw if there's not any.
		app.sectionContainer.requestReDraw();
	}

	// Mirrors x in the view on a right-to-left sheet.
	public static mirrorForRTL(x: number): number {
		if (!app.map._docLayer.isCalcRTL()) return x;

		Util.ensureValue(app.activeDocument);
		const viewed = app.activeDocument.activeLayout.viewedRectangle;
		return viewed.pX2 - (x - viewed.pX1);
	}

	// The middle of the text line at one end of the selection, as [x, y] where handles are placed.
	private static textPosition(rectangle: cool.SimpleRectangle): number[] {
		return [
			this.mirrorForRTL(rectangle.pX1),
			(rectangle.pY1 + rectangle.pY2) / 2,
		];
	}

	private static handlePositions(
		startRectangle: cool.SimpleRectangle,
		endRectangle: cool.SimpleRectangle,
	) {
		return {
			start: {
				x: Math.round(
					this.mirrorForRTL(startRectangle.pX1) - 30 * app.dpiScale,
				),
				y: Math.round(startRectangle.pY2),
			},
			end: {
				x: Math.round(this.mirrorForRTL(endRectangle.pX1)),
				y: Math.round(endRectangle.pY2),
			},
		};
	}

	// True on a right-to-left sheet when the start of the selection is above its end, or on the
	// same line and to the left of it. Each handle then stands on the other end.
	private static handlesTradePlaces(
		startRectangle: cool.SimpleRectangle,
		endRectangle: cool.SimpleRectangle,
	): boolean {
		if (!app.map._docLayer.isCalcRTL()) return false;

		const { start, end } = this.handlePositions(startRectangle, endRectangle);
		return start.y < end.y || (start.y <= end.y && start.x < end.x);
	}

	private static standsOnStart(
		handle: TextSelectionHandle,
		tradePlaces: boolean,
	): boolean {
		return (handle === this.start) !== tradePlaces;
	}

	// The handle that moves the cursor takes the end that the engine marks as holding the cursor.
	private static assignHandles(tradePlaces: boolean) {
		const onStart = tradePlaces ? this.end : this.start;
		if (onStart.movesCursor() !== this.cursorAtStart)
			this.switchStartEndHandles();
	}

	// Returns the place in the text that the handle stands on, null when the selection has no ends.
	public static startHandleDrag(handle: TextSelectionHandle): number[] | null {
		this.handleDragged = true;

		if (this.startRectangle === null || this.endRectangle === null) return null;

		const tradePlaces = this.handlesTradePlaces(
			this.startRectangle,
			this.endRectangle,
		);

		return this.textPosition(
			this.standsOnStart(handle, tradePlaces) ?
				this.startRectangle
			:	this.endRectangle,
		);
	}

	public static endHandleDrag() {
		if (!this.handleDragged) return;

		this.handleDragged = false;
		this.refreshHandles();
	}

	public static activate() {
		if (this.active) return;

		this.active = true;
		app.map.fire('textselectionchange', { active: this.active });
		this.refreshHandles();
	}

	// Cell handles on a formula reference stand in for the text handles.
	private static handlesWanted(): boolean {
		return (
			this.active &&
			this.startRectangle !== null &&
			this.endRectangle !== null &&
			app.map._docLayer.getReferencesOnSheet().length === 0 &&
			!app.map.calcInputBarHasFocus()
		);
	}

	public static refreshHandles() {
		if (!this.start) return;

		// Both handles stay shown during a drag, also while the selection is empty.
		if (this.handleDragged) {
			this.updateMarkers();
			return;
		}

		const shown = this.handlesWanted();
		this.start.setShowSection(shown);
		this.end.setShowSection(shown);

		if (shown) this.updateMarkers();
		else app.sectionContainer.requestReDraw();
	}

	public static isActive(): boolean {
		return this.active;
	}

	public static showHandles() {
		if (this.start.isSectionShown()) this.start.setOpacity(1);

		if (this.end.isSectionShown()) this.end.setOpacity(1);
	}

	public static hideHandles() {
		if (this.start.isSectionShown()) this.start.setOpacity(0);

		if (this.end.isSectionShown()) this.end.setOpacity(0);
	}

	public static getStartRectangle(): cool.SimpleRectangle | null {
		return this.startRectangle ? this.startRectangle.clone() : null;
	}

	public static getEndRectangle(): cool.SimpleRectangle | null {
		return this.endRectangle ? this.endRectangle.clone() : null;
	}

	// holdsCursor: the cursor of the selection is on this end, the anchor is on the other end.
	public static setStartRectangle(
		rectangle: cool.SimpleRectangle | null,
		holdsCursor: boolean = false,
	) {
		this.startRectangle = rectangle;
		if (rectangle !== null) this.cursorAtStart = holdsCursor;
		this.updateMarkers();
	}

	public static setEndRectangle(
		rectangle: cool.SimpleRectangle | null,
		holdsCursor: boolean = false,
	) {
		this.endRectangle = rectangle;
		if (rectangle !== null) this.cursorAtStart = !holdsCursor;
		this.updateMarkers();
	}

	private static updateMarkers() {
		if (!this.isActive()) return;

		if (this.startRectangle === null || this.endRectangle === null) return;

		const positions = this.handlePositions(
			this.startRectangle,
			this.endRectangle,
		);

		const tradePlaces = this.handlesTradePlaces(
			this.startRectangle,
			this.endRectangle,
		);
		this.assignHandles(tradePlaces);

		for (const handle of [this.start, this.end]) {
			const position =
				this.standsOnStart(handle, tradePlaces) ?
					positions.start
				:	positions.end;
			handle.setPosition(position.x, position.y);
		}

		// Schedule a redraw if there's not any.
		app.sectionContainer.requestReDraw();
	}

	private static switchStartEndHandles() {
		const temp = this.start;
		this.start = this.end;
		this.end = temp;

		this.start.showAsStart(true);
		this.end.showAsStart(false);
	}

	public static dispose() {
		app.sectionContainer.removeSection(this.start.name);
		app.sectionContainer.removeSection(this.end.name);
	}
}

window.TextSelections = TextSelections;
