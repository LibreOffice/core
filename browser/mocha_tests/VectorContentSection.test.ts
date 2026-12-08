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

describe('VectorContentSection during a zoom animation', function () {
	let section: any;
	let frame: CanvasRecorder;
	// The slide the view shows during the frame.
	let pageInView: string;
	let savedInstance: any;
	let savedActiveDocument: any;
	let savedTwipsToPixels: number;
	let savedFileBasedView: boolean;
	let savedUpdate: any;

	beforeEach(function () {
		savedInstance = (RenderManager as any)._instance;
		savedActiveDocument = app.activeDocument;
		savedTwipsToPixels = app.twipsToPixels;
		savedFileBasedView = app.file.fileBasedView;
		savedUpdate = cool.VectorFormControlLayer.update;

		pageInView = 'p1';
		(RenderManager as any)._instance = { partIdAt: () => pageInView };
		// The form controls are elements of the page, which the tests do not have.
		cool.VectorFormControlLayer.update = function () {};
		app.file.fileBasedView = false;

		// The zoom frame is at half the scale of the last drawing, with the view 100 pixels
		// left of and 50 above the left and top of the document.
		app.twipsToPixels = 0.05;
		app.activeDocument = {
			activeModes: [0],
			activeLayout: { viewedRectangle: { pX1: -100, pY1: -50 } },
		} as any;

		frame = new CanvasRecorder(1000, 800);
		// The section is made without its constructor, so it adds no listeners, which need the
		// whole view. It holds the last drawing of p1 at a scale of 0.1, made with the view 200
		// pixels right of and 40 below the left and top of the document.
		section = Object.create(cool.VectorContentSection.prototype);
		section.containerObject = { isInZoomAnimation: () => true };
		section.context = frame;
		section._docLayer = { _selectedPart: 0 };
		section._offscreen = { width: 1000, height: 800 };
		section._offscreenPart = 'p1';
		section._offscreenScale = 0.1;
		section._offscreenViewX = 200;
		section._offscreenViewY = 40;
	});

	afterEach(function () {
		(RenderManager as any)._instance = savedInstance;
		app.activeDocument = savedActiveDocument;
		app.twipsToPixels = savedTwipsToPixels;
		app.file.fileBasedView = savedFileBasedView;
		cool.VectorFormControlLayer.update = savedUpdate;
	});

	it('shows the last drawing of the slide scaled to the frame', function () {
		section.onDraw();

		// A point of the document lands where the frame shows it, and the drawing shows at
		// half its size.
		const copy = frame.findCall('drawImage')!;
		nodeassert.strictEqual(copy.args[0], section._offscreen);
		nodeassert.deepStrictEqual(copy.args.slice(1), [200, 70, 500, 400]);
	});

	it('shows nothing while the view is on another slide', function () {
		pageInView = 'p2';
		section.onDraw();

		nodeassert.strictEqual(frame.callsOf('drawImage').length, 0);
	});

	it('shows nothing in the file based view', function () {
		app.file.fileBasedView = true;
		section.onDraw();

		nodeassert.strictEqual(frame.callsOf('drawImage').length, 0);
	});
});
