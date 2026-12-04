/* global cy require expect Cypress */

var helper = require('./helper');

// Assert that Impress is *not* in Text Edit Mode.
function assertNotInTextEditMode() {
	cy.log('>> assertNotInTextEditMode - start');

	// In edit mode, we should have the blinking cursor.
	cy.cGet('.leaflet-cursor.blinking-cursor').should('not.exist');
	cy.cGet('.leaflet-cursor-container').should('not.exist');
	helper.assertNoKeyboardInput();

	cy.log('<< assertNotInTextEditMode - end');
}

// Assert that Impress is in Text Edit Mode.
function assertInTextEditMode() {
	cy.log('>> assertInTextEditMode - start');

	// In edit mode, we should have the edit container.
	cy.cGet('#doc-clipboard-container').should('exist');
	cy.cGet('#document-container svg g').should('exist');
	helper.assertCursorAndFocus();

	cy.log('<< assertInTextEditMode - end');
}

// Enter some text and confirm we get it back.
function typeTextAndVerify(text, expected, copy) {
	cy.log('>> typeTextAndVerify - start');

	if (!expected)
		expected = text;

	assertInTextEditMode();

	// Type some text.
	helper.typeIntoDocument(text);

	// Still in edit mode.
	assertInTextEditMode();

	helper.selectAllText();
	if (copy === true) {
		helper.copy();
	}

	helper.expectTextForClipboard(expected);

	cy.log('<< typeTextAndVerify - end');
}

// Make sure we have the right number of slides in the document.
// We use the number of slide previews as indicators.
// Parameters:
// slides - number of expected slides
function assertSlidePreviewCountAfterIdle(win, slides) {
	cy.log('>> assertSlidePreviewCountAfterIdle - start');

	helper.processToIdle(win);
	// +1 to account for #first-drop-site which also has the .preview-frame class
	cy.cGet('#slide-sorter .preview-frame')
		.should('have.length', slides + 1);

	cy.log('<< assertSlidePreviewCountAfterIdle - end');
}

// Trigger mouse click on center of the screen
// Does no checking as to what is or isn't found there
function clickCenterOfSlide(modifiers) {
	cy.cGet('#document-container')
		.then(function(items) {
			expect(items).to.have.length(1);
			var XPos = (items[0].getBoundingClientRect().left + items[0].getBoundingClientRect().right) / 2;
			var YPos = (items[0].getBoundingClientRect().top + items[0].getBoundingClientRect().bottom) / 2;
			cy.cGet('body').click(XPos, YPos, modifiers);
		});
}

// Select a text shape at the center of the slide / view.
// This method triggers mouse click in the center to achive
// a shape selection. It fails, if there is no shape there.
function selectTextShapeInTheCenter() {
	cy.log('>> selectTextShapeInTheCenter - start');

	// Click on the center of the slide to select the text shape there
	clickCenterOfSlide( { } );

	cy.cGet('#test-div-shape-handle-rotation').should('exist');
	cy.cGet('#document-container svg g.Page g').should('exist');

	cy.log('<< selectTextShapeInTheCenter - end');
}

function selectTableInTheCenter(win) {
	cy.log('>> selectTableInTheCenter - start');

	// The client sends the first click of a group straight away and holds
	// any further click back for 250 ms, then sends the group as one double
	// or triple click. Both clicks below land on the same spot, so wait for
	// that timer between them. Each click then reaches core on its own, and
	// it does so while this helper is still running.

	// First click selects the table as a shape.
	clickCenterOfSlide();
	helper.waitForTimers(win, 'clicktimer');
	helper.processToIdle(win);

	// Second click enters the table and places the cursor in a cell.
	clickCenterOfSlide();
	helper.waitForTimers(win, 'clicktimer');
	helper.processToIdle(win);

	cy.cGet('.leaflet-cursor-container').should('be.visible');
	cy.cGet('.table-row-resize-marker').should($el => { expect(Cypress.dom.isDetached($el)).to.eq(false); }).should('be.visible');
	cy.cGet('#document-container svg g.Page g').should('exist');

	cy.log('<< selectTableInTheCenter - end');
}

// Remove existing shape selection by clicking outside of the shape.
function removeShapeSelection() {
	cy.log('>> removeShapeSelection - start');

	// Remove selection with clicking on the top-left corner of the slide
	cy.cGet('.leaflet-canvas-container canvas')
		.then(function(items) {
			var XPos = items[0].getBoundingClientRect().left + 10;
			var YPos = items[0].getBoundingClientRect().top + 10;
			cy.cGet('body').click(XPos, YPos);
		});

	// A click within 250 ms of this one is sent as a double click, wherever it lands.
	//
	// The click triggers MouseControl.onClick which calls focus(false),
	// blurring the textarea on mobile. Re-focus depends on INCOMING
	// invalidatecursor from core. processToIdle ensures that message
	// has been received before we send the Esc keys.
	cy.getFrameWindow().then(function(win) {
		helper.waitForTimers(win, 'clicktimer');
		helper.processToIdle(win);
	});

	helper.typeIntoDocument('{esc}');

	cy.getFrameWindow().then(function(win) {
		helper.processToIdle(win);
	});

	helper.typeIntoDocument('{esc}');

	cy.getFrameWindow().then(function(win) {
		helper.processToIdle(win);
	});

	cy.cGet('#document-container')
		.should(function(overlay) {
			expect(overlay.children('svg').length).to.equal(0);
		});

	cy.cGet('#test-div-shapeHandlesSection').should('not.exist');

	cy.log('<< removeShapeSelection - end');
}


// We use an SVG representation of the Impress shapes
// to check it's content, it's shape, etc. We can use
// this method to trigger the update of the SVG representation
// so we can be sure that it's in an updated state.
function triggerNewSVGForShapeInTheCenter() {
	cy.log('>> triggerNewSVGForShapeInTheCenter - start');

	removeShapeSelection();

	// Select text shape again which will retrigger a new SVG from core
	selectTextShapeInTheCenter();

	cy.log('<< triggerNewSVGForShapeInTheCenter - end');
}

// Select the text inside a preselected shape. So we assume
// we have already a shape selected. We try to select the
// text of this shape by double clicking into it, until the
// cursor becomes visible and the text is selected
function selectTextOfShape() {
	cy.log('>> selectTextOfShape - start');

	dblclickOnSelectedShape();

	// The double-click's clicks are held back by the click timer, so let them reach core before the
	// ctrl+a.
	cy.getFrameWindow().then(function(win) {
		helper.waitForTimers(win, 'clicktimer');
		helper.processToIdle(win);
	});

	helper.typeIntoDocument('{ctrl}a');

	cy.getFrameWindow().then(function(win) {
		helper.processToIdle(win);
	});

	helper.textSelectionShouldExist();

	cy.log('<< selectTextOfShape - end');
}

// Step into text editing of the preselected shape. So we assume
// we have already a shape selected. We try to make the document
// to switch text editing mode by double clicking into the shape.
function dblclickOnSelectedShape() {
	cy.log('>> dblclickOnSelectedShape - start');

	helper.getShapeSVGCenter().then(function(pos) {
		cy.cGet('#document-canvas').dblclick(pos.x, pos.y, { force: true });
	});

	// check if any of text input markers exist
	cy.cGet('.leaflet-cursor-container, .text-selection-handle-start, .leaflet-cursor.blinking-cursor')
		.should('exist');

	cy.log('<< dblclickOnSelectedShape - end');
}

//add multiple slides
function addSlide(numberOfSlides) {
	cy.log('>> addSlide - start');

	cy.cGet('.preview-frame').then(function (result) {
		var origSlides = result.length;
		for (let i = 0; i < numberOfSlides; i++) {
			cy.cGet('#presentation-toolbar #insertpage')
				.should('not.have.class', 'disabled')
				.click();
		}
		cy.cGet('.preview-frame')
			.should('have.length',origSlides+numberOfSlides);
	});

	cy.log('<< addSlide - end');
}

// Click the empty part of the slide sorter, 20 px below the last slide.
function clickEmptyAreaOfSlideSorter() {
	cy.log('>> clickEmptyAreaOfSlideSorter - start');

	cy.cGet('#slide-sorter .preview-frame').last().then(function (frames) {
		cy.cGet('#slide-sorter').then(function (sorter) {
			var sorterRect = sorter[0].getBoundingClientRect();
			var frameRect = frames[0].getBoundingClientRect();
			expect(frameRect.bottom + 20, 'empty space below the last slide').to.be.below(sorterRect.bottom);
			cy.cGet('#slide-sorter').click(sorterRect.width / 2, frameRect.bottom - sorterRect.top + 20);
		});
	});

	cy.log('<< clickEmptyAreaOfSlideSorter - end');
}

//change multiple slides
function changeSlide(changeNum,direction) {
	cy.log('>> changeSlide - start');

	var slideButton;
	if (direction === 'next') {
		slideButton = cy.cGet('#nextpage-button');
	} else if (direction === 'previous') {
		slideButton = cy.cGet('#prevpage-button');
	}
	if (slideButton) {
		for (var n = 0; n < changeNum; n++) {
			slideButton.click();
		}
	}

	cy.log('<< changeSlide - end');
}

function getSlideShow() {
	return cy.cGet('#slideshow-cypress-iframe');
}

function getSlideShowContent() {
	return getSlideShow().its('0.contentDocument');
}

// The presenter re-centres the canvas shortly after the slideshow opens, and
// a screenshot taken while the canvas moves comes out shifted. Wait for the
// canvas rectangle to hold still before handing the canvas to the caller.
function getSlideShowCanvas() {
	let lastRect = null;
	cy.waitUntil(() => {
		return getSlideShowContent().find('#slideshow-canvas').then(($c) => {
			const r = $c[0].getBoundingClientRect();
			const rect = [r.x, r.y, r.width, r.height].join(',');
			const stable = lastRect === rect;
			lastRect = rect;
			return stable;
		});
	}, { interval: 100, errorMsg: 'slideshow canvas never settled' });
	return getSlideShowContent().find('#slideshow-canvas');
}

// Wait for the slideshow to have loaded a slide and for any
// animations/transitions to finish.
// While the navigator fetches a slide, currentSlideIndex still holds the
// previous slide's index and no 'slideshowupdate' timer runs, so
// isSlideLoading is the only signal that a click sent now would land
// mid-load.
function waitForSlideShowIdle(win) {
	cy.waitUntil(() => {
		var presenter = win.app && win.app.map && win.app.map.slideShowPresenter;
		if (!presenter || !presenter._slideShowNavigator)
			return false;
		if (presenter._slideShowNavigator.isSlideLoading)
			return false;
		return presenter._slideShowNavigator.currentSlideIndex !== undefined;
	}, { interval: 50 });
	helper.waitForTimers(win, 'slideshowupdate');
}

// Dispatch a keydown event on the exact document node where the
// SlideShowNavigator keydown handler is registered. We go through
// the presenter's _slideShowWindowProxy to get the same object
// reference that addEventListener was called on.
// The optional modifiers object takes the KeyboardEvent flags, such as { altKey: true }.
function sendSlideShowKey(win, keyCode, modifiers) {
	cy.then(function() {
		var presenter = win.app.map.slideShowPresenter;
		var proxyWin = presenter._slideShowWindowProxy.contentWindow;
		var doc = proxyWin.document;
		doc.dispatchEvent(new proxyWin.KeyboardEvent('keydown', Object.assign({
			code: keyCode,
			key: keyCode,
			bubbles: true,
			cancelable: true,
		}, modifiers)));
	});
}

// Click a slideshow-nav-container button. The nav container auto-hides after
// 3s of inactivity via _showSlideControls' setTimeout. Under heavy CI load the
// gap between cypress steps can be more than that and cypress's own retry
// doesn't know about the auto-hide timer.
// So re-call _showSlideControls each iteration and click as soon as the button
// is visible.
function clickSlideShowNav(win, buttonSelector) {
	var presenter = win.app && win.app.map && win.app.map.slideShowPresenter;
	cy.waitUntil(function () {
		if (presenter && presenter._showSlideControls)
			presenter._showSlideControls();
		return getSlideShowContent()
			.find('.slideshow-nav-container ' + buttonSelector)
			.then(function ($el) {
				if (!Cypress.dom.isVisible($el)) return false;
				return cy.wrap($el).click().then(function () { return true; });
			});
	}, { interval: 500,
		errorMsg: 'slideshow nav button "' + buttonSelector + '" never reachable' });
}

// Starts the slideshow inside the document window with the Present button of the Slide Show tab.
function presentInWindow() {
	cy.cGet('.notebookbar #slide-view select').select('Window');
	cy.cGet('.notebookbar #slide-view select option:selected').should('have.text', 'Window');
	cy.cGet('.notebookbar #slide-presentation-button').click();
}

function startPresentToAll() {
	cy.cGet('.notebookbar #slide-presentation-follow-me-input').check();
	cy.cGet('.notebookbar #slide-presentation-follow-me-input').should('be.checked');
	presentInWindow();
}

// The slide frame at the given position in the slide pane. The frame ids
// stay with a slide when it moves, so frames are looked up by position.
function slideFrameAt(win, index) {
	return win.app.map._docLayer._preview._previewTiles[index].parentNode;
}

// Dispatch a drag event of the given type on the target, at the given
// client coordinates, with an empty data transfer.
function fireDragEvent(win, target, type, x, y) {
	target.dispatchEvent(new win.DragEvent(type, {
		bubbles: true,
		cancelable: true,
		clientX: x,
		clientY: y,
		dataTransfer: new win.DataTransfer(),
	}));
}

module.exports.assertNotInTextEditMode = assertNotInTextEditMode;
module.exports.assertInTextEditMode = assertInTextEditMode;
module.exports.typeTextAndVerify = typeTextAndVerify;
module.exports.assertSlidePreviewCountAfterIdle = assertSlidePreviewCountAfterIdle;
module.exports.clickCenterOfSlide = clickCenterOfSlide;
module.exports.selectTextShapeInTheCenter = selectTextShapeInTheCenter;
module.exports.triggerNewSVGForShapeInTheCenter = triggerNewSVGForShapeInTheCenter;
module.exports.removeShapeSelection = removeShapeSelection;
module.exports.selectTextOfShape = selectTextOfShape;
module.exports.dblclickOnSelectedShape = dblclickOnSelectedShape;
module.exports.addSlide = addSlide;
module.exports.clickEmptyAreaOfSlideSorter = clickEmptyAreaOfSlideSorter;
module.exports.changeSlide = changeSlide;
module.exports.selectTableInTheCenter = selectTableInTheCenter;
module.exports.getSlideShow = getSlideShow;
module.exports.getSlideShowContent = getSlideShowContent;
module.exports.getSlideShowCanvas = getSlideShowCanvas;
module.exports.waitForSlideShowIdle = waitForSlideShowIdle;
module.exports.sendSlideShowKey = sendSlideShowKey;
module.exports.clickSlideShowNav = clickSlideShowNav;
module.exports.presentInWindow = presentInWindow;
module.exports.startPresentToAll = startPresentToAll;
module.exports.slideFrameAt = slideFrameAt;
module.exports.fireDragEvent = fireDragEvent;
