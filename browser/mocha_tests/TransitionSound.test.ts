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

describe('TransitionSound', function () {
	// A player that records what was done with it.
	class FakePlayer {
		public loop = false;
		public playing = false;
		constructor(public readonly url: string) {}
		play(): Promise<void> {
			this.playing = true;
			return Promise.resolve();
		}
		pause(): void {
			this.playing = false;
		}
	}

	let players: FakePlayer[];
	let sound: TransitionSound;

	function slide(extra: Partial<SlideInfo>): SlideInfo {
		return extra as SlideInfo;
	}

	beforeEach(function () {
		players = [];
		sound = new TransitionSound((url: string) => {
			const player = new FakePlayer(url);
			players.push(player);
			return player as unknown as HTMLAudioElement;
		});
	});

	it('the sound of a slide plays when the slide shows', function () {
		sound.showSlide(slide({ transitionSound: { url: 'a.wav', loop: false } }));

		nodeassert.strictEqual(players.length, 1);
		nodeassert.strictEqual(players[0].url, 'a.wav');
		nodeassert.strictEqual(players[0].playing, true);
		nodeassert.strictEqual(players[0].loop, false);
	});

	it('the sound plays on over a slide without a sound', function () {
		sound.showSlide(slide({ transitionSound: { url: 'a.wav', loop: true } }));
		sound.showSlide(slide({}));

		nodeassert.strictEqual(players.length, 1);
		nodeassert.strictEqual(players[0].playing, true);
		nodeassert.strictEqual(players[0].loop, true);
	});

	it('the sound of the next slide takes over', function () {
		sound.showSlide(slide({ transitionSound: { url: 'a.wav', loop: true } }));
		sound.showSlide(slide({ transitionSound: { url: 'b.wav', loop: false } }));

		nodeassert.strictEqual(players.length, 2);
		nodeassert.strictEqual(players[0].playing, false);
		nodeassert.strictEqual(players[1].url, 'b.wav');
		nodeassert.strictEqual(players[1].playing, true);
	});

	it('a slide that stops the sound ends it', function () {
		sound.showSlide(slide({ transitionSound: { url: 'a.wav', loop: true } }));
		sound.showSlide(slide({ stopSound: true }));

		nodeassert.strictEqual(players[0].playing, false);
	});

	it('the sound ends with the presentation', function () {
		sound.showSlide(slide({ transitionSound: { url: 'a.wav', loop: true } }));
		sound.stop();

		nodeassert.strictEqual(players[0].playing, false);
	});
});
