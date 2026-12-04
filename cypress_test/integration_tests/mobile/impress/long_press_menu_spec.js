/* -*- js-indent-level: 8 -*- */
/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');
var mobileHelper = require('../../common/mobile_helper');

// The menu of an object opened by a long press on a vector slide. The slide has one rectangle, from
// 2 cm to 11 cm across and from 4 cm to 10 cm down.
describe(['tagmobile'], 'Menu of an object opened by a long press on a vector slide', function() {

	beforeEach(function() {
		var path = helper.setupDocument('impress/long_press_menu.fodp');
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

	it('The menu shows once the finger is lifted, and the object stays selected.', function() {
		var win = this.win;
		var finger;

		// A finger goes down on the lower part of the rectangle, and stays there longer than a
		// long press takes.
		cy.then(function() {
			finger = inTheWindow(win, 3685, 5386);
			cy.cGet('#document-canvas').trigger('touchstart', {
				touches: [finger], changedTouches: [finger], force: true,
			});
		});
		cy.then(function() {
			cy.wait(win.app.LOUtil.longPressTime + 200);
		});
		cy.then(function() {
			return helper.processToIdle(win);
		});

		// The engine answered with the menu of the rectangle, and the wizard waits for the finger.
		cy.wrap(null).should(function() {
			expect(selectedObject(win), 'selected object').to.not.be.undefined;
		});
		cy.cGet('#mobile-wizard').should('not.be.visible');

		cy.then(function() {
			cy.cGet('#document-canvas').trigger('touchend', {
				touches: [], changedTouches: [finger], force: true,
			});
		});
		cy.then(function() {
			return helper.processToIdle(win);
		});

		// The wizard shows the menu of the rectangle, which has Flip, and the rectangle stays
		// selected. The menu of the slide has no Flip.
		cy.cGet('#mobile-wizard-content').should('be.visible')
			.and('contain.text', 'Flip');
		cy.wrap(null).should(function() {
			expect(selectedObject(win), 'selected object').to.not.be.undefined;
		});
	});
});
