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

describe('VideoPosterManager', function () {
	// The messages of the map the class listens for, by name, so a test can
	// hand it one as the map would.
	let listeners: Map<string, (e: any) => void>;
	// The posters the class handed to the uploader: the id of each video.
	let posted: number[];
	// The videos the class asked a frame of, by url.
	let captured: string[];
	// The labels of the snackbars the user was shown.
	let snackbars: string[];
	let editable: boolean;
	let manager: VideoPosterManager;
	let map: any;

	function deliver(name: string, message: any): void {
		const listener = listeners.get(name);
		nodeassert.ok(listener, 'nothing listens for ' + name);
		listener(message);
	}

	function video(id: number, hasPoster: boolean, mimeType?: string): any {
		return {
			id: id,
			url: 'media/' + String(id),
			hasPoster: hasPoster,
			mimeType: mimeType,
			loop: false,
			mute: false,
			x: 0,
			y: 0,
			width: 1000,
			height: 1000,
		};
	}

	function info(videos: any[], masterVideos: any[] = []): any {
		return { slides: [{ videos: videos, masterVideos: masterVideos }] };
	}

	beforeEach(function () {
		listeners = new Map();
		posted = [];
		captured = [];
		snackbars = [];
		editable = true;

		map = {
			on: function (name: string, callback: any, context: any) {
				listeners.set(name, callback.bind(context));
			},
			fire: function (name: string, args: any) {
				if (name === 'videoposter') posted.push(args.id);
			},
			isEditMode: () => editable,
			getDocType: () => 'presentation',
			uiManager: {
				showSnackbar: (label: string) => snackbars.push(label),
			},
		};

		manager = new VideoPosterManager(map);
		// The frame comes back at once, as a small blob, and the url is noted.
		manager.captureFrame = (url: string) => {
			captured.push(url);
			return Promise.resolve(new Blob(['frame'], { type: 'image/jpeg' }));
		};
	});

	// The captures end on the next turn of the event loop.
	function settled(): Promise<void> {
		return new Promise((resolve) => setTimeout(resolve, 0));
	}

	it('takes the poster time one second in, or at the middle of a short video', function () {
		nodeassert.strictEqual(VideoPosterManager.posterTime(5), 1);
		nodeassert.strictEqual(VideoPosterManager.posterTime(2), 1);
		nodeassert.strictEqual(VideoPosterManager.posterTime(1.5), 0.75);
		nodeassert.strictEqual(VideoPosterManager.posterTime(NaN), 0.5);
		nodeassert.strictEqual(VideoPosterManager.posterTime(Infinity), 0.5);
		nodeassert.strictEqual(VideoPosterManager.posterTime(0), 0.5);
	});

	it('lays the poster out at the shape of the box, with the frame whole in the middle', function () {
		// A wide box around a 4:3 frame: bars at the sides, the frame as tall as the poster.
		let layout = VideoPosterManager.posterLayout(640, 480, 1600, 900);
		nodeassert.deepStrictEqual([layout.width, layout.height], [853, 480]);
		nodeassert.deepStrictEqual(layout.frame, {
			x: 106,
			y: 0,
			width: 640,
			height: 480,
		});

		// A tall box around the same frame: bars above and below, the frame as wide as the
		// poster.
		layout = VideoPosterManager.posterLayout(640, 480, 900, 1600);
		nodeassert.deepStrictEqual([layout.width, layout.height], [640, 1138]);
		nodeassert.deepStrictEqual(layout.frame, {
			x: 0,
			y: 329,
			width: 640,
			height: 480,
		});

		// A box of the frame's own shape, or none, gives no bars.
		layout = VideoPosterManager.posterLayout(640, 480, 2000, 1500);
		nodeassert.deepStrictEqual(layout.frame, {
			x: 0,
			y: 0,
			width: 640,
			height: 480,
		});
		layout = VideoPosterManager.posterLayout(640, 480, 0, 0);
		nodeassert.deepStrictEqual([layout.width, layout.height], [640, 480]);
		nodeassert.deepStrictEqual(layout.frame, {
			x: 0,
			y: 0,
			width: 640,
			height: 480,
		});
	});

	it('keeps the poster within the largest side, bars included', function () {
		// A large frame alone is scaled down to the largest side.
		let layout = VideoPosterManager.posterLayout(3840, 2160, 3840, 2160);
		nodeassert.deepStrictEqual([layout.width, layout.height], [1280, 720]);
		nodeassert.deepStrictEqual(layout.frame, {
			x: 0,
			y: 0,
			width: 1280,
			height: 720,
		});

		// A box much wider than a frame that fits by itself: the bars make the poster too
		// wide, so the whole poster, frame included, is scaled down.
		layout = VideoPosterManager.posterLayout(1000, 1000, 4000, 1000);
		nodeassert.deepStrictEqual([layout.width, layout.height], [1280, 320]);
		nodeassert.deepStrictEqual(layout.frame, {
			x: 480,
			y: 0,
			width: 320,
			height: 320,
		});
	});

	it('asks for the frame at the shape of the box the video has on the slide', async function () {
		const boxes: { width: number; height: number }[] = [];
		manager.captureFrame = (
			url: string,
			box: { width: number; height: number },
		) => {
			boxes.push(box);
			return Promise.resolve(new Blob(['frame'], { type: 'image/jpeg' }));
		};
		const wide = video(1, false);
		wide.width = 3000;
		wide.height = 1000;
		deliver('presentationinfo', info([wide]));
		manager.generate(1);
		await settled();
		nodeassert.deepStrictEqual(boxes, [{ width: 3000, height: 1000 }]);
	});

	// The answer the engine gives the view that inserted a video.
	function inserted(id: number, command: string = '.uno:InsertAVMedia'): any {
		return {
			commandName: command,
			success: true,
			result: { type: 'string', value: String(id) },
		};
	}

	it('gives the videos of the opened file no image on its own', async function () {
		deliver('presentationinfo', info([video(1, false)], [video(2, false)]));
		deliver('presentationinfo', info([video(1, false)], [video(2, false)]));
		await settled();
		nodeassert.deepStrictEqual(captured, []);
		nodeassert.deepStrictEqual(posted, []);
	});

	it('gives no image to a video another view inserted', async function () {
		deliver('presentationinfo', info([video(1, false)]));
		deliver('presentationinfo', info([video(1, false), video(3, false)]));
		await settled();
		nodeassert.deepStrictEqual(captured, []);
	});

	it('gives the video this view inserted its image, listed before the answer', async function () {
		deliver('presentationinfo', info([video(1, false), video(3, false)]));
		deliver('commandresult', inserted(3));
		await settled();
		nodeassert.deepStrictEqual(captured, ['media/3']);
		nodeassert.deepStrictEqual(posted, [3]);
	});

	it('gives the video this view inserted its image, listed after the answer', async function () {
		deliver('presentationinfo', info([video(1, false)]));
		deliver('commandresult', inserted(3));
		await settled();
		nodeassert.deepStrictEqual(captured, []);
		deliver('presentationinfo', info([video(1, false), video(3, false)]));
		await settled();
		nodeassert.deepStrictEqual(captured, ['media/3']);
		nodeassert.deepStrictEqual(posted, [3]);
	});

	it('gives the background video this view inserted its image', async function () {
		deliver('presentationinfo', info([video(1, false)]));
		deliver('commandresult', inserted(4, '.uno:InsertVideoBackground'));
		deliver('presentationinfo', info([video(1, false)], [video(4, false)]));
		await settled();
		nodeassert.deepStrictEqual(captured, ['media/4']);
		nodeassert.deepStrictEqual(posted, [4]);
	});

	it('takes an inserted video once, whatever the presentation info sent later', async function () {
		deliver('commandresult', inserted(5));
		deliver('presentationinfo', info([video(5, false)]));
		await settled();
		deliver('presentationinfo', info([video(5, false)]));
		await settled();
		nodeassert.deepStrictEqual(captured, ['media/5']);
	});

	it('gives no image for the answer of another command or an insert that failed', async function () {
		deliver('presentationinfo', info([video(1, false)]));
		deliver('commandresult', inserted(1, '.uno:InsertGraphic'));
		deliver('commandresult', {
			commandName: '.uno:InsertAVMedia',
			success: false,
		});
		await settled();
		nodeassert.deepStrictEqual(captured, []);
	});

	it('says nothing when the inserted media gives no frame', async function () {
		manager.captureFrame = () => Promise.resolve(null);
		deliver('presentationinfo', info([video(8, false)]));
		deliver('commandresult', inserted(8));
		await settled();
		nodeassert.deepStrictEqual(posted, []);
		nodeassert.deepStrictEqual(snackbars, []);
	});

	it('gives the video the user asks for its image, slide and master videos alike', async function () {
		deliver('presentationinfo', info([video(1, false)], [video(2, false)]));
		manager.generate(2);
		await settled();
		nodeassert.deepStrictEqual(captured, ['media/2']);
		nodeassert.deepStrictEqual(posted, [2]);

		manager.generate(1);
		await settled();
		nodeassert.deepStrictEqual(posted, [2, 1]);
	});

	it('offers an image only for a video that has none', function () {
		deliver('presentationinfo', info([video(1, false), video(2, true)]));
		nodeassert.strictEqual(manager.canGenerate(1), true);
		nodeassert.strictEqual(manager.canGenerate(2), false);
		nodeassert.strictEqual(manager.canGenerate(3), false);
		nodeassert.strictEqual(manager.canGenerate(NaN), false);
	});

	it('offers no image while the view may not edit', async function () {
		editable = false;
		deliver('presentationinfo', info([video(1, false)]));
		nodeassert.strictEqual(manager.canGenerate(1), false);
		manager.generate(1);
		await settled();
		nodeassert.deepStrictEqual(captured, []);
	});

	it('offers no image for a video this browser cannot play', function () {
		const savedCanPlay = VideoPosterManager.canPlay;
		(VideoPosterManager as any).canPlay = (mimeType: string) =>
			mimeType !== 'video/ogg';
		try {
			deliver(
				'presentationinfo',
				info([video(1, false, 'video/ogg'), video(2, false, 'video/webm')]),
			);
			nodeassert.strictEqual(manager.canGenerate(1), false);
			nodeassert.strictEqual(manager.canGenerate(2), true);
		} finally {
			(VideoPosterManager as any).canPlay = savedCanPlay;
		}
	});

	it('takes a video asked for again while it is captured once', async function () {
		deliver('presentationinfo', info([video(1, false)]));
		manager.generate(1);
		manager.generate(1);
		await settled();
		nodeassert.deepStrictEqual(captured, ['media/1']);
		nodeassert.deepStrictEqual(posted, [1]);
	});

	it('drops a frame when another view gave the video a poster meanwhile', async function () {
		let finish: (blob: Blob | null) => void = () => undefined;
		manager.captureFrame = () =>
			new Promise<Blob | null>((resolve) => {
				finish = resolve;
			});
		deliver('presentationinfo', info([video(1, false)]));
		manager.generate(1);
		deliver('presentationinfo', info([video(1, true)]));
		finish(new Blob(['frame'], { type: 'image/jpeg' }));
		await settled();
		nodeassert.deepStrictEqual(posted, []);
		nodeassert.deepStrictEqual(snackbars, []);
	});

	it('tells the user when no frame could be taken from the video', async function () {
		manager.captureFrame = () => Promise.resolve(null);
		deliver('presentationinfo', info([video(1, false)]));
		manager.generate(1);
		await settled();
		nodeassert.deepStrictEqual(posted, []);
		nodeassert.deepStrictEqual(snackbars, [
			'The preview image could not be made from this video.',
		]);
	});
});
