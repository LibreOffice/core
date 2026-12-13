// @ts-strict-ignore
/* global Proxy _ */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
*/

class TextSelectionHandle extends HTMLObjectSection {
	_showSection: boolean = true; // Store the internal show/hide section through forced non-touchscreen hides...

	constructor (sectionName: string, objectWidth: number, objectHeight: number, documentPosition: cool.SimplePoint,  extraClass: string = "", showSection: boolean = false) {
		super(sectionName, objectWidth, objectHeight, documentPosition, extraClass, showSection);
	}

	private drag = new TextHandleDrag();

	// True for the handle that moves the cursor of the text selection, false for the handle that
	// moves its anchor.
	movesCursor(): boolean {
		return this.name === 'selection_end_handle';
	}

	showAsStart(atStart: boolean) {
		const classes = this.getHTMLObject().classList;
		classes.toggle('text-selection-handle-start', atStart);
		classes.toggle('text-selection-handle-end', !atStart);
	}

	// Sends the place in the text for the finger to the engine, which reports the new ends of the
	// selection.
	private dragTo(point: cool.SimplePoint) {
		const finger = [this.position[0] + point.pX, this.position[1] + point.pY];
		const type = this.movesCursor() ? 'end' : 'start';

		this.drag.moveTo(type, finger, () => {
			const textPosition = TextSelections.startHandleDrag(this) ?? this.position;
			return [finger[0] - textPosition[0], finger[1] - textPosition[1]];
		}, (x) => TextSelections.mirrorForRTL(x));
	}

	private endDrag() {
		this.drag.end();
		TextSelections.endHandleDrag();
	}

	onDrag(point: cool.SimplePoint) {
		const candidateX = Math.round((this.myTopLeft[0] + point.pX) / app.dpiScale);
		const candidateY = Math.round((this.myTopLeft[1] + point.pY) / app.dpiScale);

		this.dragTo(point);

		// The scroll stays within the text being edited, where its area is known.
		app.map.fire('handleautoscroll', {pos: { x: candidateX, y: candidateY }, map: app.map, limit: app.getTextEditArea()});
	}

	setShowSection(show: boolean) {
		this._showSection = show;

		if (!window.touch.currentlyUsingTouchscreen()) {
			super.setShowSection(false);
		} else {
			super.setShowSection(this._showSection);
		}
	}

	setOpacity(value: number) {
		this.getHTMLObject().style.opacity = value;
	}

	onDragEnd(point: cool.SimplePoint) {
		this.dragTo(point);
		this.endDrag();
	}

	onDragCancel(): void {
		this.endDrag();
	}

	onMouseMove(point: cool.SimplePoint, dragDistance: number[], e: MouseEvent): void {
		e.stopPropagation();
		if (this.containerObject.isDraggingSomething()) {
			this.stopPropagating();
			this.onDrag(point);
		}
	}

	onDocumentObjectVisibilityChange(): void {
		if (this.showSection && this.isVisible)
			this.sectionProperties.objectDiv.style.display = '';
		else
			this.sectionProperties.objectDiv.style.display = 'none';
	}

	onClick(point: cool.SimplePoint, e: MouseEvent): void {
		e.stopPropagation();
		this.stopPropagating();
	}

	onMouseDown(point: cool.SimplePoint, e: MouseEvent): void {
		e.stopPropagation();
		this.stopPropagating();
	}

	onMouseUp(point: cool.SimplePoint, e: MouseEvent): void {
		e.stopPropagation();
		if (this.containerObject.isDraggingSomething()) {
			this.stopPropagating();
			this.onDragEnd(point);
		}
	}
}
