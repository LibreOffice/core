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
 * GlidePace gives the duration of a glide to a new place, from the typing speed. After a pause a
 * glide takes the usual glide time. While keys go down quickly, as in fast typing or key repeat,
 * a glide takes half the time between the keys, so a glide ends before the next key comes. A
 * glide never takes less than two frames, so it is still seen as a glide.
 *
 * The pace comes from the keys that go down. One key can move the caret twice within a few
 * milliseconds: to the predicted place and then to the place the engine reports.
 */
class GlidePace {
	// A key this long after the one before it, in milliseconds, comes after a pause.
	private static readonly pauseTime: number = 500;

	// The part of the time between keys that a glide takes.
	private static readonly partOfGap: number = 0.5;

	// The shortest glide, in milliseconds: two frames at 60 frames a second.
	private static readonly shortestGlide: number = 30;

	// The time the last key went down, in the time of performance.now(), or null before the
	// first key.
	private static lastKey: number | null = null;

	// The average time between the last keys, in milliseconds, or null when the last key came
	// after a pause. Each new time between keys counts for half, so the pace follows a change
	// in the typing speed within a few keys.
	private static averageGap: number | null = null;

	// Whether the keys of the page are followed, which they are once.
	private static followingTheKeys: boolean = false;

	// Takes in a key that went down at the time, in the time of performance.now().
	public static keyWentDown(time: number): void {
		const gap =
			GlidePace.lastKey === null ? Infinity : time - GlidePace.lastKey;
		GlidePace.lastKey = time;
		if (gap > GlidePace.pauseTime) GlidePace.averageGap = null;
		else
			GlidePace.averageGap =
				GlidePace.averageGap === null ? gap : (GlidePace.averageGap + gap) / 2;
	}

	// The duration of a glide that starts at the time, in the time of performance.now(), in
	// milliseconds.
	public static durationAt(now: number): number {
		GlidePace.followTheKeys();
		const average = GlidePace.averageGap;
		const last = GlidePace.lastKey;
		if (average === null || last === null || now - last > GlidePace.pauseTime)
			return Cursor.glideTime;
		const paced = Math.max(
			GlidePace.shortestGlide,
			average * GlidePace.partOfGap,
		);
		return Math.min(Cursor.glideTime, paced);
	}

	// Modifier keys go down once for a whole chord and repeat on their own while held, so they
	// say nothing about the typing speed.
	private static followTheKeys(): void {
		if (GlidePace.followingTheKeys || typeof window === 'undefined') return;
		GlidePace.followingTheKeys = true;
		const modifiers = ['Shift', 'Control', 'Alt', 'Meta', 'AltGraph'];
		window.addEventListener(
			'keydown',
			(event: KeyboardEvent) => {
				if (modifiers.indexOf(event.key) === -1)
					GlidePace.keyWentDown(performance.now());
			},
			true,
		);
	}
}
