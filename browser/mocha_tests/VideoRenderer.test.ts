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

describe('VideoRenderer', function () {
	const mediaInfo: any = {
		id: 7,
		url: 'https://example.invalid/media',
		x: 0,
		y: 0,
		width: 100,
		height: 50,
		loop: false,
		mute: false,
	};

	// The media element as it is while playing: its picture is the given size, or none for audio.
	function playingMedia(renderer: AnimatedContentRenderer, width: number) {
		const element = (renderer as any).info.videoElement;
		Object.defineProperty(element, 'videoWidth', { value: width });
		Object.defineProperty(element, 'videoHeight', { value: width / 2 });
		Object.defineProperty(element, 'currentTime', { value: 1 });
		Object.defineProperty(element, 'readyState', { value: 4 });
	}

	function drawIn2d(pictureWidth: number): CanvasRecorder {
		const recorder = new CanvasRecorder(200, 100);
		const context: any = {
			isDisposed: () => false,
			get2dGl: () => recorder,
			get2dOffscreen: () => null,
		};
		const renderer = new VideoRenderer2d('media', context, null as any);
		renderer.prepare(mediaInfo, 200, 100);
		playingMedia(renderer, pictureWidth);
		renderer.render();
		return recorder;
	}

	it('playing audio leaves the slide image of it in place', function () {
		const recorder = drawIn2d(0);

		nodeassert.strictEqual(recorder.findCall('drawImage'), undefined);
	});

	it('playing video draws its picture over the slide image of it', function () {
		const recorder = drawIn2d(320);

		nodeassert.ok(recorder.findCall('drawImage'));
	});

	it('playing audio gives no frame to draw with WebGL', function () {
		const renderer = new VideoRendererGl('media', {} as any, null as any);
		const info = new VideoRenderInfo();
		info.setup('media', null as any, mediaInfo);
		(renderer as any).info = info;
		playingMedia(renderer, 0);

		nodeassert.strictEqual(renderer.currentFrame(), null);
	});
});
