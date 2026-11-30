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
	Splits text into words and grapheme clusters with Intl.Segmenter, in the language of the
	browser, so a language written without spaces gets its words too. A segmenter is expensive
	to build and cheap to keep, so one of each granularity is made once and held.
*/
namespace cool {
	/// The part of Intl.Segmenter this file hands out, typed here for older type libraries.
	export interface Segment {
		index: number;
		segment: string;
		/// With word granularity, true for a word and false for whitespace or punctuation.
		isWordLike?: boolean;
	}

	export interface Segmenter {
		segment(
			text: string,
		): Iterable<Segment> & { containing(index: number): Segment | undefined };
	}

	const segmenters = new Map<string, Segmenter>();

	export function segmenter(granularity: 'grapheme' | 'word'): Segmenter {
		let found = segmenters.get(granularity);
		if (!found) {
			found = new (Intl as any).Segmenter(undefined, {
				granularity,
			}) as Segmenter;
			segmenters.set(granularity, found);
		}
		return found;
	}
}
