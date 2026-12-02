/* -*- tab-width: 4 -*- */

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
	The sound of a slide transition. It starts when its slide shows, and it plays on over the
	slides that follow until it ends, another transition sound starts, a slide stops it or the
	presentation ends. A looping sound repeats until then.
*/
class TransitionSound {
	private player: HTMLAudioElement | null = null;

	constructor(
		private readonly createPlayer: (url: string) => HTMLAudioElement = (
			url: string,
		) => new Audio(url),
	) {}

	/// Starts or stops the sound the way the slide that now shows asks for.
	public showSlide(slideInfo: SlideInfo): void {
		if (slideInfo.stopSound) {
			this.stop();
			return;
		}

		const sound = slideInfo.transitionSound;
		if (!sound || !sound.url) return;

		this.stop();
		const player = this.createPlayer(sound.url);
		player.loop = !!sound.loop;
		this.player = player;
		const playing = player.play();
		if (playing)
			playing.catch((error: unknown) => {
				NAVDBG.print('TransitionSound.showSlide: ' + error);
			});
	}

	public stop(): void {
		if (!this.player) return;
		this.player.pause();
		this.player = null;
	}
}
