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

/// One mode a handle can be in: a name for it, the words that tell it, and its symbol.
interface HandleMode {
	id: string;
	text: string;
	/// draws the symbol of the handle in this mode, as the handle draws itself
	draw(
		context: CanvasRenderingContext2D,
		at: cool.SimplePoint,
		grown: number,
	): void;
}

/// The modes one handle can be in, in the order a click goes through them, and the one in use.
interface HandleModes {
	entries(): HandleMode[];
	/// the place of the mode in use among the entries
	current(): number;
	choose(index: number): void;
}

/// Switches a handle between its modes.
class ModeChooser {
	/// goes on to the next mode, after the last to the first; one mode alone stays
	public static next(modes: HandleModes): void {
		const count = modes.entries().length;
		if (count < 2) return;
		modes.choose((modes.current() + 1) % count);
		app.sectionContainer?.requestReDraw();
	}
}
