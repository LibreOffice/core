/* -*- js-indent-level: 8 -*- */
/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');
var mobileHelper = require('../../common/mobile_helper');

// The Edit Text button of the selected object on a vector slide, on a phone. The slide has a
// rectangle without text, from 2 cm to 11 cm across and from 4 cm to 10 cm down, and a group of
// two rectangles, from 14 cm to 19 cm and from 20 cm to 25 cm across, at the same height.
describe(['tagmobile'], 'Edit Text button of the selected object on a vector slide', function() {

	beforeEach(function() {
		var path = helper.setupDocument('impress/text_edit_button.fodp');
		helper.loadDocument(path, true, undefined, undefined, 'vector=true');
		cy.getFrameWindow().then(function(win) {
			this.win = win;
			// The usual load checks wait for tiles, which a vector view does not have.
			cy.wrap(null).should(function() {
				expect(win.app.impress.partList).to.have.length.greaterThan(0);
			});
			return helper.processToIdle(win);
		}.bind(this));
		mobileHelper.enableEditingMobile();
	});

	var editTextButton = '.text-edit-section button';

	// The id of the selected object, or undefined when not exactly one is selected.
	function selectedObject(win) {
		var section = win.app.sectionContainer.sections.find(function(section) {
			return section.name.indexOf('selected-object-') === 0;
		});
		return section ? section.selectedObjects()[0] : undefined;
	}

	// Converts a place on the page in twips to a place in the window, in CSS pixels.
	function inTheWindow(win, x, y) {
		var visible = win.app.activeDocument.activeLayout.viewedRectangle;
		var scale = win.app.twipsToPixels / win.app.dpiScale;
		var canvas = win.document.getElementById('document-canvas').getBoundingClientRect();
		return {
			clientX: canvas.left + x * scale - visible.pX1 / win.app.dpiScale,
			clientY: canvas.top + y * scale - visible.pY1 / win.app.dpiScale,
		};
	}

	/*
		A tap of a finger at a place on the page, in twips: the finger goes down and up, and the
		browser follows with a click, as a phone does. It first waits for the click before it to
		expire, so the two are not taken as a double click. The sections over the canvas let the
		touches through to it, so the events are sent to the canvas with force, as for a long
		press.
	*/
	function tapAt(win, x, y) {
		cy.then(function() {
			return helper.waitForTimers(win, 'clicktimer');
		});
		cy.then(function() {
			var finger = inTheWindow(win, x, y);
			cy.cGet('#document-canvas').trigger('touchstart', {
				touches: [finger], changedTouches: [finger], force: true,
			});
			cy.cGet('#document-canvas').trigger('touchend', {
				touches: [], changedTouches: [finger], force: true,
			});
			cy.cGet('#document-canvas').trigger('click', {
				clientX: finger.clientX, clientY: finger.clientY, force: true,
			});
		});
		cy.then(function() {
			return helper.processToIdle(win);
		});
	}

	it('A tap selects a shape, and its Edit Text button starts the text edit with the keyboard up.', function() {
		var win = this.win;

		cy.cGet(editTextButton).should('not.exist');
		tapAt(win, 3685, 3969);
		cy.wrap(null).should(function() {
			expect(selectedObject(win), 'selected object').to.not.be.undefined;
			expect(win.app.file.textCursor.visible, 'the text edited').to.equal(false);
		});
		helper.assertNoKeyboardInput();

		cy.cGet(editTextButton).should('be.visible').click();
		cy.then(function() {
			return helper.processToIdle(win);
		});

		// The rectangle has no text yet, and the text edit starts in it all the same.
		cy.wrap(null).should(function() {
			expect(win.app.file.textCursor.visible, 'the text edited').to.equal(true);
		});
		helper.assertHaveKeyboardInput();
		cy.cGet(editTextButton).should('not.exist');

		// Once the text edit ends, the button is there again for the shape still selected.
		helper.typeIntoDocument('{esc}');
		cy.wrap(null).should(function() {
			expect(win.app.file.textCursor.visible, 'the text edited').to.equal(false);
			expect(selectedObject(win), 'selected object').to.not.be.undefined;
		});
		cy.cGet(editTextButton).should('be.visible');
	});

	it('A group selected has no Edit Text button.', function() {
		var win = this.win;

		// A tap on a rectangle of the group selects the group.
		tapAt(win, 9354, 3969);
		cy.wrap(null).should(function() {
			var objectId = selectedObject(win);
			expect(objectId, 'selected object').to.not.be.undefined;
			var geometry = win.app.sectionContainer.getSectionWithName(
				win.app.CSections.RenderGeometry.name).constructor;
			expect(geometry.holdsObjects(objectId), 'the group selected').to.equal(true);
		});
		cy.cGet(editTextButton).should('not.exist');

		// The rectangle beside it shows the button, so its absence above was the group's.
		tapAt(win, 3685, 3969);
		cy.cGet(editTextButton).should('be.visible');
	});
});
