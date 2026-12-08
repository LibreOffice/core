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

describe('ScenePictures', function () {
	const assert = require('assert');

	// a picture of 100 by 100 pixels drawn scale times as big, its corner at the device origin
	function zoomed(scale: number, x = 0, y = 0): cool.AffineMapping {
		return { a: 100 * scale, b: 0, c: 0, d: 100 * scale, e: x, f: y };
	}

	// that picture over 1500 by 1500 twips, so 100% zoom shows it at its pixels, on a device of
	// 800 by 600 pixels
	function drawn(scale: number): cool.SceneOnTheDevice {
		return {
			toDevice: zoomed(scale),
			deviceWidth: 800,
			deviceHeight: 600,
			fallbackWidth: 100,
			fallbackHeight: 100,
			twipsWidth: 1500,
			twipsHeight: 1500,
			pixelRatio: 1,
		};
	}

	function picturesSending(sent: string[]): cool.ScenePictures {
		return new cool.ScenePictures(
			(message) => sent.push(message),
			() => {},
		);
	}

	it('asks for nothing where the engine picture is sharp enough', function () {
		const sent: string[] = [];
		const pictures = picturesSending(sent);
		assert.deepStrictEqual(pictures.piecesFor(7, drawn(1)), []);
		assert.strictEqual(sent.length, 0);
	});

	it('asks for one whole picture while the scene fits into the pixels the engine draws', function () {
		const sent: string[] = [];
		const pictures = picturesSending(sent);
		pictures.piecesFor(7, drawn(3));
		assert.strictEqual(sent.length, 1);
		assert.ok(sent[0].includes('picture=7&width=362&height=362'));
		assert.ok(!sent[0].includes('left='));

		// the same zoom asks for nothing more while the picture is on its way
		pictures.piecesFor(7, drawn(3.2));
		assert.strictEqual(sent.length, 1);
	});

	it('asks deep in only for the tiles over what the device shows', function () {
		const sent: string[] = [];
		const pictures = picturesSending(sent);
		// 60 times as big: the scene is drawn 6000 pixels wide and asked for at 8192, 16 tiles
		// across; the device sees the top left 800 by 600 pixels, three tiles across and two down
		pictures.takeLimits({ mostZoom: 10000 });
		pictures.piecesFor(7, drawn(60));
		const tiles = sent.filter((message) => message.includes('left='));
		const wholes = sent.filter((message) => !message.includes('left='));
		assert.strictEqual(wholes.length, 1);
		assert.strictEqual(tiles.length, 3 * 2);
		assert.ok(tiles[0].includes('&left=0&top=0&'));
	});

	it('asks for a smaller picture where the view draws the scene much smaller', function () {
		const sent: string[] = [];
		picturesSending(sent).piecesFor(7, drawn(0.4));
		assert.strictEqual(sent.length, 1);
		assert.ok(sent[0].includes('width=45&height=45'));
	});

	it('gets no sharper beyond the zoom limit', function () {
		const atTheLimit: string[] = [];
		picturesSending(atTheLimit).piecesFor(7, drawn(4));
		const beyond: string[] = [];
		picturesSending(beyond).piecesFor(7, drawn(64));
		assert.deepStrictEqual(beyond, atTheLimit);
	});

	it('draws pictures no bigger than the pixels the engine gives', function () {
		const sent: string[] = [];
		const pictures = picturesSending(sent);
		pictures.takeLimits({ mostPixels: 40000, mostZoom: 10000 });
		pictures.piecesFor(7, drawn(3));
		assert.ok(sent[0].includes('width=181&height=181'));
		assert.ok(sent.slice(1).every((message) => message.includes('left=')));
	});

	// the time performance.now gives while a test runs on its own clock, in milliseconds
	let clock = 0;
	const savedNow = performance.now;
	beforeEach(function () {
		clock = 0;
		performance.now = () => clock;
	});
	afterEach(function () {
		performance.now = savedNow;
	});

	// the answer of the engine with a picture of the scene of key, width pixels square, drawn
	// in ms milliseconds, in a browser that reads and decodes its bytes at once; reduced where
	// the engine drew it below the full quality
	function answer(
		pictures: cool.ScenePictures,
		key: number,
		width: number,
		ms: number,
		reduced: boolean = false,
	): void {
		const global = globalThis as any;
		const saved = [global.FileReader, global.Image];
		global.FileReader = class {
			result = 'data:';
			onload: () => void = () => {};
			readAsDataURL(): void {
				this.onload();
			}
		};
		global.Image = class {
			naturalWidth = width;
			naturalHeight = width;
			onload: () => void = () => {};
			set src(_url: string) {
				this.onload();
			}
		};
		try {
			pictures.handle({
				checksum: 0,
				picture: key,
				width: width,
				height: width,
				bytes: new Uint8Array([1]),
				mime: 'image/png',
				ms: ms,
				reduced: reduced,
			});
		} finally {
			[global.FileReader, global.Image] = saved;
		}
	}

	it('asks for a smaller picture first where the sharp one would come slowly on the line', function () {
		const sent: string[] = [];
		const pictures = picturesSending(sent);
		// a small picture tells the round trip, which no smaller picture saves
		pictures.piecesFor(6, drawn(0.4));
		clock += 10;
		answer(pictures, 6, 45, 0);
		// a big one comes slowly, though the engine drew it fast
		pictures.piecesFor(7, drawn(3));
		clock += 400;
		answer(pictures, 7, 362, 20);

		// the next scene comes a step smaller, and sharp once that one is there
		sent.length = 0;
		pictures.piecesFor(8, drawn(3));
		assert.strictEqual(sent.length, 1);
		assert.ok(sent[0].includes('picture=8&width=256&height=256'));
		pictures.piecesFor(8, drawn(3));
		assert.strictEqual(sent.length, 1);
		answer(pictures, 8, 256, 200);
		pictures.piecesFor(8, drawn(3));
		assert.strictEqual(sent.length, 2);
		assert.ok(sent[1].includes('picture=8&width=362&height=362'));
	});

	it('lets the engine draw slowly without asking smaller pictures for it', function () {
		const sent: string[] = [];
		const pictures = picturesSending(sent);
		pictures.piecesFor(6, drawn(0.4));
		clock += 10;
		answer(pictures, 6, 45, 0);
		pictures.piecesFor(7, drawn(3));
		clock += 410;
		answer(pictures, 7, 362, 400);
		sent.length = 0;
		pictures.piecesFor(8, drawn(3));
		assert.strictEqual(sent.length, 1);
		assert.ok(sent[0].includes('picture=8&width=362&height=362'));
	});

	it('asks the pictures the view waits for below the full quality, whatever the line', function () {
		ConnectionSpeed.forget();
		try {
			ConnectionSpeed.changeSent(1, 0);
			ConnectionSpeed.changesAnswered(1, 2000);
			const sent: string[] = [];
			picturesSending(sent).piecesFor(7, drawn(3));
			assert.ok(sent[0].includes('&quality=0.95'));
		} finally {
			ConnectionSpeed.forget();
		}
	});

	it('asks again at the full quality for a picture the engine drew less good', function () {
		const sent: string[] = [];
		const pictures = picturesSending(sent);
		pictures.piecesFor(7, drawn(3));
		answer(pictures, 7, 256, 20, true);
		assert.strictEqual(sent.length, 2);
		assert.ok(sent[1].includes('picture=7&width=362&height=362'));
		assert.ok(!sent[1].includes('quality='));
		// it stands in meanwhile
		assert.strictEqual(pictures.piecesFor(7, drawn(3)).length, 1);
		assert.strictEqual(sent.length, 2);
	});

	it('asks for the sharp picture at once where pictures come fast', function () {
		const sent: string[] = [];
		const pictures = picturesSending(sent);
		pictures.piecesFor(7, drawn(3));
		answer(pictures, 7, 362, 20);
		sent.length = 0;
		pictures.piecesFor(8, drawn(3));
		assert.strictEqual(sent.length, 1);
		assert.ok(sent[0].includes('picture=8&width=362&height=362'));
	});

	// a scene held over 1500 by 1500 twips, with a first picture of 100 by 100 pixels
	function held(key: number): cool.HeldScene {
		return {
			key: key,
			twipsWidth: 1500,
			twipsHeight: 1500,
			pictureWidth: 100,
			pictureHeight: 100,
		};
	}

	it('fetches ahead one whole picture of a scene that has none yet', function () {
		const sent: string[] = [];
		const pictures = picturesSending(sent);
		// three times as big as 100%, where a CSS pixel is 15 twips
		const devicePerTwip = 3 / 15;
		assert.ok(pictures.fetchAhead([held(7), held(8)], devicePerTwip, 1));
		assert.strictEqual(sent.length, 1);
		assert.ok(sent[0].includes('picture=7&width=362&height=362'));
		assert.ok(!sent[0].includes('left='));
		// nothing waits for it, so it comes sharp
		assert.ok(!sent[0].includes('quality='));

		// the next one goes to the scene still without a picture
		assert.ok(pictures.fetchAhead([held(7), held(8)], devicePerTwip, 1));
		assert.ok(sent[1].includes('picture=8&'));
	});

	it('fetches ahead the pictures of every scene at once where asked to', function () {
		const sent: string[] = [];
		const pictures = picturesSending(sent);
		assert.ok(pictures.fetchAhead([held(7), held(8)], 3 / 15, 1, true));
		assert.strictEqual(sent.length, 2);
		assert.ok(sent[0].includes('picture=7&'));
		assert.ok(sent[1].includes('picture=8&'));
	});

	it('fetches no scene ahead again whose picture went to make room', function () {
		const sent: string[] = [];
		const pictures = picturesSending(sent);
		assert.ok(pictures.fetchAhead([held(7)], 3 / 15, 1));
		answer(pictures, 7, 362, 20);
		// a picture drawn in the view that takes the whole budget pushes the one of 7 out
		pictures.piecesFor(9, drawn(3));
		answer(pictures, 9, 4096, 20);
		sent.length = 0;
		assert.ok(!pictures.fetchAhead([held(7)], 3 / 15, 1));
		assert.strictEqual(sent.length, 0);
	});

	it('draws a picture the client drew itself and asks for none', function () {
		const sent: string[] = [];
		const pictures = picturesSending(sent);
		const whole = pictures.wholeFor(held(7), 3 / 15, 1);
		assert.ok(whole);
		assert.strictEqual(whole.width, 362);
		const drawing = {
			width: whole.width,
			height: whole.height,
		} as HTMLCanvasElement;
		pictures.keepDrawn(7, whole.name, drawing);
		const pieces = pictures.piecesFor(7, drawn(3));
		assert.strictEqual(pieces.length, 1);
		assert.strictEqual(pieces[0].image, drawing);
		assert.strictEqual(sent.length, 0);
	});

	it('fetches nothing ahead where the first picture is sharp enough', function () {
		const sent: string[] = [];
		assert.ok(!picturesSending(sent).fetchAhead([held(7)], 1 / 15, 1));
		assert.strictEqual(sent.length, 0);
	});

	it('fetches ahead only one whole picture where the view draws the scene in tiles', function () {
		const sent: string[] = [];
		const pictures = picturesSending(sent);
		pictures.takeLimits({ mostZoom: 10000 });
		assert.ok(pictures.fetchAhead([held(7)], 60 / 15, 1));
		assert.strictEqual(sent.length, 1);
		assert.ok(!sent[0].includes('left='));
	});

	it('finds the part of the scene the device shows', function () {
		assert.deepStrictEqual(
			cool.ScenePictures.visiblePart(zoomed(10, -250, -500), 500, 250),
			[0.25, 0.5, 0.75, 0.75],
		);
		assert.strictEqual(
			cool.ScenePictures.visiblePart(zoomed(10, 2000, 0), 500, 250),
			null,
		);
	});
});
