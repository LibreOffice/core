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

describe('Dispatcher: starting a slideshow', function () {
	let saved: any;
	// The events the map fired, each with its name and its data.
	let fired: Array<{ name: string; data: any }>;
	// The choices of the Slide Show tab and the Presenter View toggle.
	let presentFrom: PresentFrom;
	let presentView: PresentView;
	let presenterConsole: boolean;

	// Enough of app.map for the slideshow actions. The document shows slide 3. There is no
	// slideshow presenter, so nobody becomes the leader.
	function newDispatcher(): Dispatcher {
		(window.mode as any) = {
			isSmallScreenDevice: () => false,
			isInteractivePreview: () => false,
		};
		app.map = {
			dialog: { hasOpenedDialog: () => false, blinkOpenDialog: () => {} },
			getDocType: () => 'presentation',
			getCurrentPartNumber: () => 3,
			fire: (name: string, data: any) => fired.push({ name, data }),
			uiManager: {
				getPresentFrom: () => presentFrom,
				getPresentView: () => presentView,
				shouldShowPresenterConsole: () => presenterConsole,
			},
		} as any;
		return new Dispatcher('presentation');
	}

	beforeEach(function () {
		saved = {
			mode: window.mode,
			map: app.map,
			coolParams: window.coolParams,
			canvasSlideshowEnabled: window.canvasSlideshowEnabled,
		};
		window.coolParams = { get: () => '' } as any;
		window.canvasSlideshowEnabled = true;
		fired = [];
		presentFrom = PresentFrom.Beginning;
		presentView = PresentView.FullScreen;
		presenterConsole = false;
	});

	afterEach(function () {
		(window.mode as any) = saved.mode;
		app.map = saved.map;
		window.coolParams = saved.coolParams;
		window.canvasSlideshowEnabled = saved.canvasSlideshowEnabled;
	});

	it('Present starts full screen at the first slide by default', function () {
		newDispatcher().dispatch('slideshow-present');

		nodeassert.deepStrictEqual(fired, [
			{ name: 'newfullscreen', data: { startSlideNumber: 0 } },
		]);
	});

	it('Present starts in the window at the current slide when the tab says so', function () {
		presentFrom = PresentFrom.CurrentSlide;
		presentView = PresentView.Window;

		newDispatcher().dispatch('slideshow-present');

		nodeassert.deepStrictEqual(fired, [
			{
				name: 'newpresentinwindow',
				data: { startSlideNumber: 3, isWelcomePresentation: false },
			},
		]);
	});

	it('Present opens the presenter console with the chosen slide and place', function () {
		presentFrom = PresentFrom.CurrentSlide;
		presentView = PresentView.Window;
		presenterConsole = true;

		newDispatcher().dispatch('slideshow-present');

		nodeassert.deepStrictEqual(fired, [
			{
				name: 'newpresentinconsole',
				data: { startSlideNumber: 3, inDocumentWindow: true },
			},
		]);
	});

	it('From Beginning and From Current Slide ignore the choices of the tab', function () {
		presentFrom = PresentFrom.CurrentSlide;
		presentView = PresentView.Window;
		const dispatcher = newDispatcher();

		dispatcher.dispatch('presentation');
		dispatcher.dispatch('presentation-currentslide');

		nodeassert.deepStrictEqual(fired, [
			{ name: 'newfullscreen', data: { startSlideNumber: 0 } },
			{ name: 'newfullscreen', data: { startSlideNumber: 3 } },
		]);
	});
});
