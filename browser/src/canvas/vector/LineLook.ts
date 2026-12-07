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

namespace cool {
	/*
		A line start or end, an arrow mostly, as the engine sends it: the polygons ready to be
		placed, scaled and docked at the origin and pointing up to negative y, and how much of the
		line it overlaps. Lengths are in twips.
	*/
	export interface LineStartEndValues {
		/// SVG path data
		path: string;
		width: number;
		consumed: number;
	}

	/// How a line looks as the engine sends it: only what differs from the defaults, which every
	/// full answer carries as "lineLookDefaults". Lengths are in twips.
	export interface LineLookValues {
		color?: string;
		width?: number;
		/// 0 opaque to 1 clear
		transparence?: number;
		linejoin?: 'none' | 'bevel' | 'miter' | 'round';
		linecap?: 'butt' | 'round' | 'square';
		/// the dashes and the gaps between them, one after the other; none for a whole line
		stroke?: { fullDotDashLen?: number; dotDashArray?: number[] };
		/// the arrows on the two ends of an open line, absent where there is none
		lineStart?: LineStartEndValues;
		lineEnd?: LineStartEndValues;
	}

	/*
		The look of a line with every value set: what the line names, the rest from the defaults
		of the drawing layer's item pool as the engine sent them last. The defaults are the same
		for every document, so the ones of any answer hold for all.
	*/
	export class LineLook {
		private static defaults: LineLookValues = {
			color: '#000000',
			width: 0,
			transparence: 0,
			linejoin: 'round',
			linecap: 'butt',
		};

		readonly color: string;
		readonly width: number;
		readonly transparence: number;
		readonly join: 'none' | 'bevel' | 'miter' | 'round';
		readonly cap: 'butt' | 'round' | 'square';
		/// lengths of dash, gap, dash, gap and so on; empty for a whole line
		readonly dashes: number[];
		/// the length of one round of the dashes
		readonly dashesLength: number;

		/// Takes the defaults an answer carries.
		static takeDefaults(values: LineLookValues | undefined): void {
			if (values) LineLook.defaults = { ...LineLook.defaults, ...values };
		}

		constructor(values: LineLookValues) {
			const all: LineLookValues = { ...LineLook.defaults, ...values };
			this.color = all.color ?? '#000000';
			this.width = all.width ?? 0;
			this.transparence = all.transparence ?? 0;
			this.join = all.linejoin ?? 'round';
			this.cap = all.linecap ?? 'butt';
			this.dashes = all.stroke?.dotDashArray ?? [];
			const sum = this.dashes.reduce(
				(total: number, one: number) => total + one,
				0,
			);
			const full = all.stroke?.fullDotDashLen ?? 0;
			this.dashesLength = full > 0 ? full : sum;
		}

		isDashed(): boolean {
			return this.dashes.length > 0 && this.dashesLength > 0;
		}
	}
}
