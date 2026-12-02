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
	How fast the connection to the engine is now: how long a change takes from leaving here to
	the engine's answer for it, the way there, the engine's work and the way back. It is measured
	on the numbered changes of this view, so it follows ordinary editing and needs no messages of
	its own.

	The round trip now is the middle one of the last few measured, so one late answer does not
	count for much. Only answered changes count: the engine answers some changes without their
	number, as one that changes nothing, and their wait says nothing about the connection.
*/
class ConnectionSpeed {
	/// how many round trips measured last the middle one is taken of
	private static readonly kept: number = 5;
	/// how long the time a change went out is kept for its answer, in milliseconds
	private static readonly forgotAfter: number = 30000;

	/// the time each numbered change went out, by its number, the oldest first
	private static sent: Map<number, number> = new Map();
	/// the round trips measured last, the oldest first
	private static measured: number[] = [];

	/// The numbered change went out at that time, in milliseconds.
	public static changeSent(
		sequence: number,
		at: number = performance.now(),
	): void {
		ConnectionSpeed.sent.set(sequence, at);
	}

	/// An answer came for every numbered change up to that number. Its round trip is the one
	/// of the newest change it answers, as the others waited for that one in the engine.
	public static changesAnswered(
		upTo: number,
		at: number = performance.now(),
	): void {
		let newest: number | undefined;
		for (const [sequence, sentAt] of ConnectionSpeed.sent) {
			if (sequence > upTo) continue;
			newest = sentAt;
			ConnectionSpeed.sent.delete(sequence);
		}
		if (newest === undefined) return;
		ConnectionSpeed.measured.push(at - newest);
		if (ConnectionSpeed.measured.length > ConnectionSpeed.kept)
			ConnectionSpeed.measured.shift();
	}

	/// The round trip now in milliseconds, or null before anything was measured.
	public static roundTrip(at: number = performance.now()): number | null {
		// a change the engine answers without its number is not waited for long
		for (const [sequence, sentAt] of ConnectionSpeed.sent)
			if (at - sentAt > ConnectionSpeed.forgotAfter)
				ConnectionSpeed.sent.delete(sequence);

		const sorted = [...ConnectionSpeed.measured].sort(
			(one, other) => one - other,
		);
		return sorted.length ? sorted[Math.floor(sorted.length / 2)] : null;
	}

	/// Whether the round trip now is longer than that many milliseconds. Before anything was
	/// measured the connection counts as fast enough.
	public static isSlowerThan(
		milliseconds: number,
		at: number = performance.now(),
	): boolean {
		const roundTrip = ConnectionSpeed.roundTrip(at);
		return roundTrip !== null && roundTrip > milliseconds;
	}

	/// Forgets what was measured, as for a new connection.
	public static forget(): void {
		ConnectionSpeed.sent.clear();
		ConnectionSpeed.measured = [];
	}
}
