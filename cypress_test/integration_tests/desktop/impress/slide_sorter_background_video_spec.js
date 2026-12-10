/* -*- js-indent-level: 8 -*- */
/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');

// The document has twelve white slides on one master slide, more than the slide sorter shows at
// once. None has a background of its own, so each shows the background video of the master slide.
describe(['tagdesktop'], 'Slide sorter after a background video change', function() {
	var lastSlide = 11;

	beforeEach(function() {
		helper.setupAndLoadDocument('impress/background_video.fodp', false, false, undefined, 'vector=false');
		cy.getFrameWindow().then(function(win) {
			this.win = win;
		}.bind(this));
	});

	function previewOf(win, slide) {
		return win.app.map._docLayer._preview._previewTiles[slide];
	}

	// Scrolls the sorter until the preview of the slide is in view, and waits for its image.
	function showPreview(win, slide) {
		cy.cGet('#preview-img-part-' + slide).scrollIntoView();
		cy.wrap(null).should(function() {
			var preview = previewOf(win, slide);
			expect(preview.fetched).to.equal(true);
			expect(preview.placeholderName).to.equal(null);
		});
	}

	// Waits until the previews of the changed slides are asked for again, which happens a moment
	// after the last change arrives, and until each request is either answered or left out because
	// its slide is not in view.
	function waitForPreviewRequests(win) {
		cy.wrap(null).should(function() {
			expect(win.app.map._docLayer._previewInvalidations.length).to.equal(0);
			expect(win.app.map._previewQueue.length).to.equal(0);
			expect(win.app.map._previewRequestsOnFly).to.equal(0);
		});
	}

	it('A slide out of view shows the new background once scrolled into view', function() {
		var win = this.win;
		var oldLastImage;
		var oldFirstImage;

		showPreview(win, lastSlide);
		cy.then(function() {
			oldLastImage = previewOf(win, lastSlide).src;
		});

		showPreview(win, 0);
		cy.wrap(null).should(function() {
			expect(win.app.map._docLayer._preview._isPreviewVisible(lastSlide)).to.equal(false);
		});
		cy.then(function() {
			oldFirstImage = previewOf(win, 0).src;
		});

		cy.cGet('#videobackground[type=file]').attachFile('/desktop/impress/video_to_insert.mp4');
		helper.processToIdle(win);

		// The slide in view gets its new image first, and the slide out of view gets none yet.
		cy.wrap(null).should(function() {
			expect(previewOf(win, 0).src).to.not.equal(oldFirstImage);
		});
		waitForPreviewRequests(win);

		cy.cGet('#preview-img-part-' + lastSlide).scrollIntoView();
		cy.wrap(null).should(function() {
			expect(previewOf(win, lastSlide).src).to.not.equal(oldLastImage);
		});
	});
});
