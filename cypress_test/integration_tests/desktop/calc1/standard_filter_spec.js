/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');
var calcHelper = require('../../common/calc_helper');

// Loads the table in the user interface language lang, or in English when lang is undefined, and
// opens the Standard Filter dialog.
function openStandardFilter(context, lang) {
	helper.setupAndLoadDocument('calc/standard_filter.fods', false, false, lang);
	cy.getFrameWindow().then(function(win) {
		context.win = win;
	});
	cy.then(function() {
		context.win.app.map.sendUnoCommand('.uno:DataFilterStandardFilter');
	});
	cy.cGet('#StandardFilterDialog').should('be.visible');
}

// Drags the dialog by its title bar, by deltaX and deltaY pixels, with the pointer events that a
// mouse sends.
function dragDialog(win, deltaX, deltaY) {
	cy.cGet('#StandardFilterDialog').then(function(content) {
		var titlebar = content.closest('.jsdialog-window').find('.ui-dialog-titlebar');
		var rect = titlebar[0].getBoundingClientRect();
		var x = rect.left + 30;
		var y = rect.top + rect.height / 2;
		var send = function(target, type, clientX, clientY) {
			target.dispatchEvent(new win.PointerEvent(type, {
				bubbles: true, cancelable: true, pointerId: 1, pointerType: 'mouse',
				isPrimary: true, button: 0, buttons: type === 'pointerup' ? 0 : 1,
				clientX: clientX, clientY: clientY,
			}));
		};
		send(titlebar[0], 'pointerdown', x, y);
		for (var step = 1; step <= 10; step++)
			send(win, 'pointermove', x + deltaX * step / 10, y + deltaY * step / 10);
		send(win, 'pointerup', x + deltaX, y + deltaY);
	});
}

function getDialogPosition() {
	return cy.cGet('#StandardFilterDialog').then(function(content) {
		var rect = content.closest('.jsdialog-window')[0].getBoundingClientRect();
		return { left: rect.left, top: rect.top };
	});
}

function expectDialogAt(position) {
	cy.cGet('#StandardFilterDialog').should(function(content) {
		var rect = content.closest('.jsdialog-window')[0].getBoundingClientRect();
		expect(rect.left, 'left edge of the dialog').to.be.closeTo(position.left, 1);
		expect(rect.top, 'top edge of the dialog').to.be.closeTo(position.top, 1);
	});
}

// Moves the dialog to the left and to the top edge of the window, then adds and removes a condition,
// and checks that the dialog stays where the user dropped it.
function expectDialogStaysWhereMoved(win) {
	var centered;
	getDialogPosition().then(function(position) { centered = position; });

	// Past the top edge, so the dialog stops at the top of the window.
	dragDialog(win, -150, -2000);

	var moved;
	getDialogPosition().then(function(position) {
		moved = position;
		expect(moved.left, 'the dialog moved to the left').to.be.lessThan(centered.left - 100);
		expect(moved.top, 'the dialog moved up').to.be.lessThan(centered.top);
	});

	cy.cGet('#addcondition-button').should('not.be.disabled').click();
	helper.processToIdle(win);
	cy.cGet('#StandardFilterDialog #field2').should('exist');
	cy.then(function() { expectDialogAt(moved); });

	cy.cGet('#remove2-button').click();
	helper.processToIdle(win);
	cy.cGet('#StandardFilterDialog #field2').should('not.exist');
	cy.then(function() { expectDialogAt(moved); });
}

describe(['tagdesktop'], 'Standard Filter dialog conditions', function() {

	beforeEach(function() {
		openStandardFilter(this);
	});

	function addOrCondition(win, row) {
		cy.cGet('#addcondition-button').should('not.be.disabled').click();
		helper.processToIdle(win);
		cy.cGet('#connect' + row + '-input').should('be.visible').select('OR');
		helper.processToIdle(win);
		cy.cGet('#field' + row + '-input').should('not.be.disabled').select('n');
		helper.processToIdle(win);
	}

	it('starts with one condition, adds a second and removes it again', function() {
		cy.cGet('#StandardFilterDialog #field1').should('exist');
		cy.cGet('#StandardFilterDialog #field2').should('not.exist');

		cy.cGet('#addcondition-button').should('not.be.disabled').click();
		helper.processToIdle(this.win);

		// The new condition waits for its operator, and can be removed before that.
		cy.cGet('#field2-input').should('be.disabled');
		cy.cGet('#connect2-input').should('not.be.disabled');
		cy.cGet('#remove2-button').should('not.be.disabled');
		cy.cGet('#addcondition-button').should('be.disabled');

		// The columns of the second condition line up with those of the first.
		cy.cGet('#StandardFilterDialog #conditions').should(function(list) {
			['field', 'cond', 'val'].forEach(function(column) {
				var first = list[0].querySelector('#' + column + '1').getBoundingClientRect().left;
				var second = list[0].querySelector('#' + column + '2').getBoundingClientRect().left;
				expect(second, column + '2 starts under ' + column + '1').to.be.closeTo(first, 1);
			});
		});

		// Add Condition starts at the same edge as the operator above it.
		cy.cGet('#StandardFilterDialog #addcondition-button').should(function(button) {
			var operator = button[0].ownerDocument.getElementById('connect2');
			expect(button[0].getBoundingClientRect().left, 'Add Condition starts under the operator')
				.to.be.closeTo(operator.getBoundingClientRect().left, 1);
		});

		cy.cGet('#remove2-button').click();
		helper.processToIdle(this.win);

		cy.cGet('#StandardFilterDialog #field2').should('not.exist');
		cy.cGet('#addcondition-button').should('not.be.disabled');
	});

	it('stays where the user moved it when a condition is added or removed', function() {
		expectDialogStaysWhereMoved(this.win);
	});

	it('lets the user scroll to the fifth condition', function() {
		for (var row = 2; row <= 5; row++)
			addOrCondition(this.win, row);

		// Five conditions fit only in a tall window, and in a shorter one the list scrolls.
		cy.cGet('#StandardFilterDialog #scrollbar').should(function(list) {
			var fits = list[0].scrollHeight <= list[0].clientHeight;
			var style = list[0].ownerDocument.defaultView.getComputedStyle(list[0]);
			var scrolls = style.overflowY === 'auto';
			expect(fits || scrolls, 'the fifth condition is shown or can be scrolled to').to.be.true;
		});
	});

	function expectConditionInList(row) {
		cy.cGet('#StandardFilterDialog #scrollbar').should(function(list) {
			var listRect = list[0].getBoundingClientRect();
			var rowRect = list[0].querySelector('#connect' + row).getBoundingClientRect();
			expect(rowRect.top, 'condition ' + row + ' starts inside the list').to.be.at.least(listRect.top);
			expect(rowRect.bottom, 'condition ' + row + ' ends inside the list').to.be.at.most(listRect.bottom);
		});
	}

	it('shows each new condition inside the list', function() {
		for (var row = 2; row <= 8; row++) {
			cy.cGet('#addcondition-button').should('not.be.disabled').click();
			helper.processToIdle(this.win);
			expectConditionInList(row);
			cy.cGet('#connect' + row + '-input').select('OR');
			helper.processToIdle(this.win);
			cy.cGet('#field' + row + '-input').should('not.be.disabled').select('n');
			helper.processToIdle(this.win);
		}
	});

	it('shows five conditions whole in a tall window', function() {
		cy.viewport(1400, 1100);
		for (var row = 2; row <= 5; row++)
			addOrCondition(this.win, row);

		cy.cGet('#StandardFilterDialog #scrollbar').should(function(list) {
			expect(list[0].scrollHeight, 'the list has nothing to scroll').to.be.at.most(list[0].clientHeight);
		});
	});

	it('shows about five conditions and scrolls for the others', function() {
		for (var row = 2; row <= 7; row++)
			addOrCondition(this.win, row);

		cy.cGet('#StandardFilterDialog #field7').should('exist');
		cy.cGet('#StandardFilterDialog #scrollbar').should(function(list) {
			var firstRowTop = list[0].querySelector('#field1').getBoundingClientRect().top;
			var lastRowBottom = list[0].querySelector('#field7').getBoundingClientRect().bottom;
			expect(list[0].clientHeight, 'the list is shorter than its seven conditions')
				.to.be.lessThan(lastRowBottom - firstRowTop);
		});
		// The dialog buttons stay on screen under the list.
		cy.cGet('#StandardFilterDialog #ok-button').should(function(button) {
			var bottom = button[0].getBoundingClientRect().bottom;
			expect(bottom, 'the OK button is inside the window').to.be.at.most(button[0].ownerDocument.defaultView.innerHeight);
		});
	});
});

describe(['tagdesktop'], 'Standard Filter dialog in a right-to-left user interface', function() {

	beforeEach(function() {
		openStandardFilter(this, 'ar');
	});

	it('stays where the user moved it when a condition is added or removed', function() {
		var win = this.win;
		cy.then(function() {
			expect(win.document.documentElement.dir, 'direction of the user interface').to.equal('rtl');
		});
		expectDialogStaysWhereMoved(win);
	});
});

describe(['tagdesktop'], 'Standard Filter dialog on a long table', function() {

	beforeEach(function() {
		helper.setupAndLoadDocument('calc/standard_filter_long.fods');
		cy.getFrameWindow().then(function(win) {
			this.win = win;
		}.bind(this));
	});

	// The table is taller than the view. Opening the dialog selects the whole table, and the view
	// stays at the top of the sheet.
	function openDialogAtTopLeftCell(win) {
		helper.typeIntoInputField(helper.addressInputSelector, 'A1');
		calcHelper.assertAddressAfterIdle(win, 'A1');
		cy.getFrameWindow().should(function(frameWindow) {
			expect(frameWindow.app.activeDocument.activeLayout.viewedRectangle.pY1,
				'the view starts at the top of the sheet').to.equal(0);
		});

		cy.then(function() {
			win.app.map.sendUnoCommand('.uno:DataFilterStandardFilter');
		});
		cy.cGet('#StandardFilterDialog').should('be.visible');
		helper.processToIdle(win);

		cy.getFrameWindow().should(function(frameWindow) {
			expect(frameWindow.app.activeDocument.activeLayout.viewedRectangle.pY1,
				'the view is still at the top of the sheet').to.equal(0);
		});
	}

	it('opening the Standard Filter dialog keeps the view where it is', function() {
		openDialogAtTopLeftCell(this.win);

		// Keep the rows with 1, so the filtered table is still taller than the view.
		cy.cGet('#val1 input').type('{selectall}{backspace}1');
		helper.processToIdle(this.win);
		cy.cGet('#StandardFilterDialog #ok-button').should('not.be.disabled').click();
		cy.cGet('#StandardFilterDialog').should('not.exist');
		helper.processToIdle(this.win);
		cy.getFrameWindow().should(function(frameWindow) {
			var rows = frameWindow.app.map._docLayer.sheetGeometry.getRowsGeometry();
			expect(rows.getElementData(1).size, 'row 2 with 1 is shown').to.be.greaterThan(0);
			expect(rows.getElementData(2).size, 'row 3 with 2 is hidden').to.equal(0);
		});

		openDialogAtTopLeftCell(this.win);
	});
});
