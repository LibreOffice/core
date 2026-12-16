/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');

// The freeze row stays where the user put it when an autofilter hides that row and the user
// switches to another sheet and back. Rows 7 to 12 of Sheet1 are hidden by the autofilter in the
// test document, and the freeze sits at row 7.
describe(['tagdesktop'], 'Calc: freeze panes on rows hidden by an autofilter', function() {

	beforeEach(function() {
		helper.setupAndLoadDocument('calc/freeze-panes-filter.fods', false, false, undefined, 'vector=false');
		cy.getFrameWindow().then(function(win) {
			this.win = win;
		}.bind(this));
	});

	it('keeps the freeze row over a sheet switch', function() {
		var win = this.win;

		// The autofilter hides the row the freeze goes on.
		cy.wrap(win).should(function(w) {
			var rows = w.app.map._docLayer.sheetGeometry.getRowsGeometry();
			expect(rows.getElementData(6).size, 'height of row 7').to.eq(0);
		});

		cy.then(function() {
			win.app.map.sendUnoCommand('.uno:FreezePanesRow',
				{ Index: { type: 'int32', value: 6 } });
			return helper.processToIdle(win);
		});
		cy.wrap(win).should(function(w) {
			expect(w.app.map._docLayer._splitPanesContext._splitCell.y, 'freeze row').to.eq(6);
		});

		cy.cGet('#spreadsheet-tab1').click();
		cy.wrap(win).its('app.map._docLayer._selectedPart').should('eq', 1);
		cy.cGet('#spreadsheet-tab0').click();
		cy.wrap(win).its('app.map._docLayer._selectedPart').should('eq', 0);

		// A wrong freeze row, if the client sends one, goes out while it shows Sheet1 again. The
		// second idle round trip lets core take it and report it back before the assertion.
		cy.then(function() {
			return helper.processToIdle(win);
		});
		cy.then(function() {
			return helper.processToIdle(win);
		});

		cy.wrap(win).should(function(w) {
			expect(w.app.map._docLayer._splitPanesContext._splitCell.y, 'freeze row').to.eq(6);
		});
	});
});
