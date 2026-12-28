/* -*- js-indent-level: 8 -*- */
/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');
var impressHelper = require('../../common/impress_helper');

// The second, third and fourth slide of the document enter with a morph: by object, by word and
// by character. A slideshow drawn from vector primitives draws each of them object by object.

// Load the document with the query.
function loadWith(query) {
	var path = helper.setupDocument('impress/MorphTransition.pptx');
	helper.loadDocument(path, true, undefined, undefined, query);
	helper.documentChecks(true);
	return cy.getFrameWindow().then(function(win) {
		// The slideshow takes WebGL2 only when it runs fast, and plays no transition on
		// the 2D canvas it falls back to. A test machine without a GPU has a software
		// WebGL2, which the slideshow takes here, so the morph plays there too.
		var getContext = win.HTMLCanvasElement.prototype.getContext;
		win.HTMLCanvasElement.prototype.getContext = function(type, attributes) {
			if (type === 'webgl2')
				attributes = Object.assign({}, attributes,
					{ failIfMajorPerformanceCaveat: false });
			return getContext.call(this, type, attributes);
		};
	});
}

function startSlideShow(win) {
	desktopHelper.selectNotebookbarTab('Slideshow');
	cy.cGet('.notebookbar #slide-presentation-button').click();
	cy.then(function() {
		impressHelper.waitForSlideShowIdle(win);
	});
	cy.wrap(null).should(function() {
		expect(win.app.map.slideShowPresenter._slideRenderer._context.is2dGl(),
			'the slideshow draws with WebGL2').to.be.false;
	});
}

// The morph into the next slide draws object by object.
function nextSlideMorphs(win, slide) {
	var morph;
	cy.then(function() {
		morph = cy.spy(win.app.map.slideShowPresenter._slideCompositor, 'drawMorphFrame');
		impressHelper.clickSlideShowNav(win, '#next');
		impressHelper.waitForSlideShowIdle(win);
	});
	cy.wrap(null).should(function() {
		expect(win.app.map.slideShowPresenter._slideShowNavigator.currentSlideIndex)
			.to.equal(slide);
		// A frame that could not be drawn object by object returns false.
		expect(morph, 'morph frames').to.have.returned(true);
	});
	cy.then(function() {
		morph.restore();
	});
}

// Turn the Vector switch of the debug panel on.
function switchToVector(win) {
	cy.then(function() {
		win.app.map._debug.toggle();
	});
	cy.cGet('#debug-panel label').filter(function(index, label) {
		return label.querySelector('span').textContent === 'Vector';
	}).find('input[type="checkbox"]').check();
	cy.wrap(null).should(function() {
		expect(win.RenderManager.drawsSlidesFromVectors(),
			'the slides are drawn from vector primitives').to.be.true;
	});
	cy.then(function() {
		return helper.processToIdle(win);
	});
}

describe(['tagdesktop'], 'Morph transition in a vector slideshow', function() {
	var win;

	beforeEach(function() {
		loadWith('vector=true').then(function(frameWindow) {
			win = frameWindow;
			// A vector view has no tiles, so it waits for the slides instead.
			cy.wrap(null).should(function() {
				expect(win.app.impress.partList).to.have.length.greaterThan(0);
			});
			return helper.processToIdle(win);
		});
		cy.then(function() {
			startSlideShow(win);
		});
	});

	it('Plays the morph between the slides', function() {
		[1, 2, 3].forEach(function(slide) {
			nextSlideMorphs(win, slide);
		});
	});
});

describe(['tagdesktop'], 'Morph transition after the debug panel switches to vector', function() {
	var win;

	beforeEach(function() {
		loadWith('vector=false').then(function(frameWindow) {
			win = frameWindow;
			return helper.processToIdle(win);
		});
	});

	it('Plays the morph in the slideshow after one drawn from tiles', function() {
		cy.then(function() {
			startSlideShow(win);
		});
		cy.then(function() {
			impressHelper.clickSlideShowNav(win, '#endshow');
		});
		impressHelper.getSlideShow().should('not.exist');
		cy.then(function() {
			return helper.waitForTimers(win, 'slideshowwindowclose');
		});

		switchToVector(win);

		cy.then(function() {
			startSlideShow(win);
		});
		nextSlideMorphs(win, 1);
	});

	it('Plays the morph in the first slideshow after the switch', function() {
		switchToVector(win);
		cy.then(function() {
			startSlideShow(win);
		});
		nextSlideMorphs(win, 1);
	});
});
