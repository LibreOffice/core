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
