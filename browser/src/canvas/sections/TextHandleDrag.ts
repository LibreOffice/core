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

// The drag of a handle that moves a place in the text, such as one end of the text selection.
// Each new place is sent to the engine as a "selecttext" message.

class TextHandleDrag {
	// The last position sent to the engine during the drag, null when there is none.
	private lastPostedPosition: string | null = null;

	// Sends the place [x, y] in the text, in core pixels. The x of the place goes through
	// toDocumentX on its way to the engine. A place that was just sent is sent only once.
	public moveTo(
		type: string,
		place: number[],
		toDocumentX: (x: number) => number = (x) => x,
	) {
		const x = Math.round(toDocumentX(place[0]) * app.pixelsToTwips);
		const y = Math.round(place[1] * app.pixelsToTwips);

		const posted = x + ',' + y;
		if (posted === this.lastPostedPosition) return;

		this.lastPostedPosition = posted;
		app.map._docLayer._postSelectTextEvent(type, x, y);
	}

	// Ends the drag and the autoscroll that it started.
	public end() {
		app.map.fire('scrollvelocity', { vx: 0, vy: 0 });
		this.lastPostedPosition = null;
	}
}
