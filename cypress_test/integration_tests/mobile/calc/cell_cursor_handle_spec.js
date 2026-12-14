/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');
var calcHelper = require('../../common/calc_helper');
var mobileHelper = require('../../common/mobile_helper');

describe(['tagmobile'], 'The handle under the text cursor in a cell being edited.', function() {
	var formulaText = '#sc_input_window.formulabar .ui-custom-textarea-text-layer';
	var cursorHandle = '.cursor-handler';
	var text = 'some words';

	beforeEach(function() {
		helper.setupAndLoadDocument('calc/formulabar.ods', false, false, undefined, 'vector=false');
		mobileHelper.enableEditingMobile();
		cy.getFrameWindow().then((win) => {
			this.win = win;
		});
	});

	function center($element) {
		var rectangle = $element[0].getBoundingClientRect();
		return [rectangle.left + rectangle.width / 2, rectangle.top + rectangle.height / 2];
	}

	function cursorX(win) {
		return win.app.file.textCursor.rectangle.pX1;
	}

	it('Dragging the handle below the cell moves the cursor and keeps the cell edit', function() {
		var win = this.win;
		var cursorBefore;
		var target;

		calcHelper.clickOnFirstCell();
		helper.typeIntoDocument(text + '{enter}');
		calcHelper.dblClickOnFirstCell();
		cy.cGet(formulaText).should('have.text', text);

		// Moves are dropped while the click timer is pending.
		helper.waitForTimers(win, 'clicktimer');
		helper.processToIdle(win);

		cy.cGet(cursorHandle).should('be.visible').then(function($handle) {
			expect(win.app.isEditingCell()).to.be.true;
			cursorBefore = cursorX(win);

			// To the left along the text, and far below the row of the cell.
			var handle = center($handle);
			target = [handle[0] - 30, handle[1] + 150];

			cy.cGet('body').realMouseDown({ x: handle[0], y: handle[1] });
			cy.cGet('body').realMouseMove(handle[0] - 10, handle[1]);
			cy.cGet('body').realMouseMove(target[0], target[1]);
		});

		// Before the mouse up, the cursor is already further left in the text.
		cy.then(function() {
			return cy.wrap(null).should(function() {
				expect(win.app.sectionContainer.isDraggingSomething()).to.be.true;
				expect(cursorX(win)).to.be.lessThan(cursorBefore);
			});
		});

		cy.then(function() {
			cy.cGet('body').realMouseUp({ x: target[0], y: target[1] });
		});

		helper.processToIdle(win);
		calcHelper.assertAddressAfterIdle(win, 'A1');
		cy.cGet(formulaText).should('have.text', text);
		cy.cGet(cursorHandle).should('be.visible');
		cy.then(function() {
			return cy.wrap(null).should(function() {
				expect(win.app.isEditingCell()).to.be.true;
				expect(cursorX(win)).to.be.lessThan(cursorBefore);
			});
		});
	});
});
