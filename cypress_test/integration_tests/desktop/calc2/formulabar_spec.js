/* -*- js-indent-level: 8 -*- */

/* global describe it cy require beforeEach */
var helper = require('../../common/helper');
var calcHelper = require('../../common/calc_helper');

var textLayer = '#sc_input_window .ui-custom-textarea-text-layer';
var selectionSpan = '#sc_input_window .ui-custom-textarea-cursor-layer .selection';

// Taps the character of the formula bar at an index of its first line, counting from zero. The
// layer holds one span per character. A touch screen gives a quick second tap no mouse event at
// all, so the tap here is touches alone.
function tapCharacter(win, index) {
	var layer = win.document.querySelector(textLayer);
	var rectangle = layer.children[index].getBoundingClientRect();
	var touch = new win.Touch({
		identifier: 1,
		target: layer,
		clientX: rectangle.left + rectangle.width / 2,
		clientY: rectangle.top + rectangle.height / 2,
	});

	layer.dispatchEvent(new win.TouchEvent('touchstart', {
		bubbles: true,
		cancelable: true,
		touches: [touch],
		targetTouches: [touch],
		changedTouches: [touch],
	}));
	layer.dispatchEvent(new win.TouchEvent('touchend', {
		bubbles: true,
		cancelable: true,
		touches: [],
		targetTouches: [],
		changedTouches: [touch],
	}));
}

function showInFormulabar(text) {
	cy.getFrameWindow().then(function(win) {
		calcHelper.enterCellAddressAndConfirm(win, 'A1');
	});
	helper.typeIntoDocument(text + '{enter}');
	cy.getFrameWindow().then(function(win) {
		calcHelper.enterCellAddressAndConfirm(win, 'A1');
	});
	cy.cGet(textLayer).should('have.text', text);
}

function waitForCore() {
	cy.getFrameWindow().then(function(win) {
		return helper.processToIdle(win);
	});
}

describe(['tagdesktop'], 'Formulabar in readonly mode', function() {

	beforeEach(function() {
		helper.withoutBrandTheme();
		helper.setupAndLoadDocument('calc/formulabar.ods', false, false, undefined, 'vector=false');
		cy.getFrameWindow().then((win) => {
			this.win = win;
		});
		cy.getFrameWindow().its('app').then(function(app) {
			app.map.setPermission('readonly');
		});
		cy.getFrameWindow().then(function(win) {
			return helper.processToIdle(win);
		});
	});

	it('Formula bar is visible', function() {
		cy.cGet('#formulabar').should('be.visible');
		cy.cGet('#toolbar-row').should('not.be.visible');
	});

	it('Edit buttons are disabled', function() {
		cy.cGet('.unoFunctionDialog.formulabar').should('have.attr', 'disabled');
		cy.cGet('#startformula').should('have.attr', 'disabled');
		cy.cGet('.AutoSumMenu').should('have.attr', 'disabled');
	});

	it('Clicking the input field does not clear its content', function() {
		var expectedText = '=SUM(Z101:Z104,AB101:AB104)';
		cy.cGet('#sc_input_window .ui-custom-textarea-cursor-layer')
			.should('have.text', expectedText);
		cy.cGet('#sc_input_window').click();
		cy.getFrameWindow().then(function(win) {
			return helper.processToIdle(win);
		});
		cy.cGet('#sc_input_window .ui-custom-textarea-cursor-layer')
			.should('have.text', expectedText);
	});
});

describe(['tagdesktop'], 'Formulabar tests', function() {

	beforeEach(function() {
		helper.withoutBrandTheme();
		helper.setupAndLoadDocument('calc/formulabar.ods', false, false, undefined, 'vector=false');
		cy.cGet('#pos_window-input-address').should('have.value', 'AB106');
	});

	it('Do not hide on notebookbar collapse', function() {
		cy.cGet('#Home-tab-label').click();
		cy.cGet('#sc_input_window.formulabar').should('be.visible');
	});

	it('Deleting a selection dragged out of the formula bar updates the cell', function() {
		cy.getFrameWindow().then(function(win) {
			calcHelper.enterCellAddressAndConfirm(win, 'A1');
		});
		helper.typeIntoDocument('ONE TWO THREE{enter}');
		cy.getFrameWindow().then(function(win) {
			calcHelper.enterCellAddressAndConfirm(win, 'A1');
		});

		cy.cGet(textLayer).should('have.text', 'ONE TWO THREE');

		// Press before the "T" of "TWO", drag left to select "ONE " and release the mouse
		// past the left edge of the text, outside the formula bar.
		cy.cGet(textLayer).trigger('mousedown');
		cy.cGet(textLayer).then(function(layer) {
			var edit = layer[0];
			edit.focus();
			edit.ownerDocument.getSelection().setBaseAndExtent(
				edit.childNodes[3].firstChild, 1, edit.childNodes[0].firstChild, 0);
		});
		cy.cGet('body').trigger('mouseup');

		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});
		cy.cGet('body').type('{backspace}{enter}');

		// Visit another cell and come back, so the formula bar shows the cell content as the
		// document holds it.
		cy.getFrameWindow().then(function(win) {
			calcHelper.enterCellAddressAndConfirm(win, 'A2');
			calcHelper.enterCellAddressAndConfirm(win, 'A1');
		});
		cy.cGet(textLayer).should('have.text', 'TWO THREE');
	});

	it('Deleting a selection while the mouse button is still held updates the cell', function() {
		cy.getFrameWindow().then(function(win) {
			calcHelper.enterCellAddressAndConfirm(win, 'A1');
		});
		helper.typeIntoDocument('ONE TWO THREE{enter}');
		cy.getFrameWindow().then(function(win) {
			calcHelper.enterCellAddressAndConfirm(win, 'A1');
		});

		cy.cGet(textLayer).should('have.text', 'ONE TWO THREE');

		// Press on the text and select "ONE " by dragging, with the button still held.
		cy.cGet(textLayer).trigger('mousedown');
		cy.cGet(textLayer).then(function(layer) {
			var edit = layer[0];
			edit.focus();
			edit.ownerDocument.getSelection().setBaseAndExtent(
				edit.childNodes[0].firstChild, 0, edit.childNodes[3].firstChild, 1);
		});

		// A real key press, so the browser applies it where the keyboard focus is.
		cy.realPress('Backspace');
		cy.cGet('body').trigger('mouseup');

		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});
		cy.cGet('body').type('{enter}');

		// Visit another cell and come back, so the formula bar shows the cell content as the
		// document holds it.
		cy.getFrameWindow().then(function(win) {
			calcHelper.enterCellAddressAndConfirm(win, 'A2');
			calcHelper.enterCellAddressAndConfirm(win, 'A1');
		});
		cy.cGet(textLayer).should('have.text', 'TWO THREE');
	});

	it('A double tap highlights the word under the finger', function() {
		showInFormulabar('ONE TWO THREE');

		cy.getFrameWindow().then(function(win) {
			tapCharacter(win, 5);
			tapCharacter(win, 5);
		});

		waitForCore();
		cy.cGet(selectionSpan).should('have.text', 'TWO');
	});

	it('A third tap highlights the whole line', function() {
		showInFormulabar('ONE TWO THREE');

		cy.getFrameWindow().then(function(win) {
			tapCharacter(win, 5);
			tapCharacter(win, 5);
			tapCharacter(win, 5);
		});

		waitForCore();
		cy.cGet(selectionSpan).should('have.text', 'ONE TWO THREE');
	});

	it('A double tap on a space highlights nothing', function() {
		showInFormulabar('ONE TWO THREE');

		// The space between "ONE" and "TWO".
		cy.getFrameWindow().then(function(win) {
			tapCharacter(win, 3);
			tapCharacter(win, 3);
		});

		waitForCore();
		cy.cGet(selectionSpan).should('not.exist');

		// Longer than tapsTogetherTime in LOUtil, so the taps below start a new count. There
		// is no state to wait on here, the field is counting wall clock time.
		cy.wait(500);

		// The same pair of taps on a word does highlight it, so the gesture was live for the
		// space as well.
		cy.getFrameWindow().then(function(win) {
			tapCharacter(win, 5);
			tapCharacter(win, 5);
		});

		waitForCore();
		cy.cGet(selectionSpan).should('have.text', 'TWO');
	});

	// FIXME: need to stabilize
	it.skip('Formula editing shows usage popup for a function', function() {
		// verify default cell selected
		cy.cGet('#sc_input_window.formulabar .ui-custom-textarea-cursor-layer')
			.should('have.text', '=SUM(Z101:Z104,AB101:AB104)');

		cy.cGet('#sc_input_window.formulabar').click().should('have.class', 'focused');

		// type arrow left to enter into function SUM
		cy.cGet('#clipboard-area').type('{leftArrow}');

		// we should see help for a SUM function
		cy.cGet('#formulausagePopup .jsdialog-container').should('be.visible');
		cy.cGet('#formulausagePopup .ui-treeview-cell-text-content')
			.contains('SUM(').should('exist');

		cy.wait(500);
		cy.cGet('#formulausagePopup .jsdialog-container').compareSnapshot('formulausage', 0.03);

		// we should be able to type into formulabar (popup is not interactive)
		cy.cGet('#sc_input_window.formulabar').should('have.class', 'focused');
		const additionalText = ',1000';
		cy.cGet('#clipboard-area').type(additionalText + '{enter}');

		// enter moves one cell down, go back
		cy.cGet('#pos_window-input-address').should('have.value', 'AB107');
		cy.cGet('#pos_window-input-address').type('{selectAll}AB106{enter}');
		cy.cGet('#pos_window-input-address').should('have.value', 'AB106');

		// verify modification
		cy.cGet('#sc_input_window.formulabar .ui-custom-textarea-cursor-layer')
			.should('have.text', '=SUM(Z101:Z104,AB101:AB104' + additionalText + ')');
	});
});
