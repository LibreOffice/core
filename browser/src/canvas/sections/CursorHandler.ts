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

// This is used for showing mobile cursor handler. User can grab and move this section's HTML object to move the text cursor.

class CursorHandler extends HTMLObjectSection {
	public static objectWidth = 30; // cursor-handler CSS width and height.
	public static objectHeight = 44;

	constructor() {
		super(
			app.CSections.CursorHandler.name,
			CursorHandler.objectWidth,
			CursorHandler.objectHeight,
			new cool.SimplePoint(0, 0),
			'cursor-handler',
			false,
		);
	}

	private drag = new TextHandleDrag();

	// Moves the text cursor to the place in the text that is as far from the finger as the
	// cursor was when the drag began. The engine reports where the cursor is, and the handle is
	// then placed under it.
	private dragTo(point: cool.SimplePoint) {
		const finger = [this.position[0] + point.pX, this.position[1] + point.pY];

		this.drag.moveTo('reset', finger, () => {
			const cursor = app.file.textCursor.rectangle;
			Util.ensureValue(cursor);
			return [
				finger[0] - cursor.pX1,
				finger[1] - (cursor.pY1 + cursor.pY2) / 2,
			];
		});
	}

	onMouseMove(
		point: cool.SimplePoint,
		dragDistance: Array<number>,
		e: MouseEvent,
	): void {
		if (
			this.containerObject.isDraggingSomething() &&
			this.containerObject.targetSection === this.name
		) {
			this.stopPropagating();
			e.stopPropagation();

			this.dragTo(point);
			this.drag.scrollAtEdge(this, point);
		}
	}

	onMouseUp(point: cool.SimplePoint, e: MouseEvent): void {
		if (!this.drag.isUnderWay()) return;

		this.stopPropagating();
		e.stopPropagation();

		this.dragTo(point);
		this.drag.end();
	}

	onDragCancel(): void {
		this.drag.end();
	}

	// Place the handle directly below the text cursor.
	public moveUnderCaret(): void {
		Util.ensureValue(app.file.textCursor.rectangle);
		this.setPosition(
			app.file.textCursor.rectangle.pX1,
			app.file.textCursor.rectangle.pY2,
		);
	}

	setOpacity(value: number) {
		this.getHTMLObject().style.opacity = value;
	}
}
