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

// The drag of a handle that hangs below a place in the text: the text cursor, or one end of the
// text selection. The place in the text follows the finger at the distance it had from the finger
// when the drag began, and each new place is sent to the engine as a "selecttext" message.

class TextHandleDrag {
	// How far the finger was from the place in the text when the drag began, as [x, y] in core
	// pixels. It is null when no drag is under way.
	private grabOffset: number[] | null = null;

	// The last position sent to the engine during the drag, null when there is none.
	private lastPostedPosition: string | null = null;

	public isUnderWay(): boolean {
		return this.grabOffset !== null;
	}

	// Sends the place in the text for a finger at [x, y], in core pixels. The first call of a
	// drag takes the distance from the finger to the place in the text from offsetAtGrab. The x
	// of the place goes through toDocumentX on its way to the engine. A place that was just sent
	// is sent only once.
	public moveTo(
		type: string,
		finger: number[],
		offsetAtGrab: () => number[],
		toDocumentX: (x: number) => number = (x) => x,
	) {
		if (!this.grabOffset) this.grabOffset = offsetAtGrab();

		const x = Math.round(
			toDocumentX(finger[0] - this.grabOffset[0]) * app.pixelsToTwips,
		);
		const y = Math.round((finger[1] - this.grabOffset[1]) * app.pixelsToTwips);

		const posted = x + ',' + y;
		if (posted === this.lastPostedPosition) return;

		this.lastPostedPosition = posted;
		app.map._docLayer._postSelectTextEvent(type, x, y);
	}

	// Scrolls the view while the finger, at point within the handle, is near an edge of the view.
	// The scroll stays within the text being edited, where its area is known.
	public scrollAtEdge(handle: CanvasSectionObject, point: cool.SimplePoint) {
		app.map.fire('handleautoscroll', {
			pos: {
				x: Math.round((handle.myTopLeft[0] + point.pX) / app.dpiScale),
				y: Math.round((handle.myTopLeft[1] + point.pY) / app.dpiScale),
			},
			map: app.map,
			limit: app.getTextEditArea(),
		});
	}

	// Ends the drag and the autoscroll that it started.
	public end() {
		app.map.fire('scrollvelocity', { vx: 0, vy: 0 });
		this.grabOffset = null;
		this.lastPostedPosition = null;
	}
}
