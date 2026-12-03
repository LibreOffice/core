/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');
var calcHelper = require('../../common/calc_helper');

// Get the dynamic array that the client finds at the cell cursor: its range as
// [startCol, startRow, endCol, endRow] and whether it is blocked, or null when the
// cursor is in no array. The section draws the border from the same lookup.
function arrayAtCursor(win) {
	var section = win.app.sectionContainer.getSectionWithName(win.app.CSections.CellRangeMarker.name);
	var dynamicArray = section.getDynamicArrayAtCursor(0);
	if (!dynamicArray)
		return null;

	var range = dynamicArray.range;
	return {
		range: [range.min.x, range.min.y, range.max.x, range.max.y],
		blocked: dynamicArray.blocked,
	};
}

// The document has an array in A1:A3, and one in D1 that needs D1:D3 but is blocked by D2.
var expandedArray = { range: [0, 0, 0, 2], blocked: false };
var blockedArray = { range: [3, 0, 3, 2], blocked: true };

describe(['tagdesktop'], 'Calc dynamic array border.', function() {

	beforeEach(function() {
		helper.setupAndLoadDocument('calc/dynamic-array.fods', false, false, undefined, 'vector=false');
	});

	it('finds the array on each of its cells, and none outside', function() {
		['A1', 'A2', 'A3'].forEach(function(cell) {
			calcHelper.selectCellsInRange(cell);
			cy.getFrameWindow().should(function(win) {
				expect(arrayAtCursor(win), 'array at ' + cell).to.deep.equal(expandedArray);
			});
		});

		['B2', 'A4'].forEach(function(cell) {
			calcHelper.selectCellsInRange(cell);
			cy.getFrameWindow().should(function(win) {
				expect(arrayAtCursor(win), 'array at ' + cell).to.equal(null);
			});
		});
	});

	it('finds a blocked array on its origin only', function() {
		calcHelper.selectCellsInRange('D1');
		cy.getFrameWindow().should(function(win) {
			expect(arrayAtCursor(win), 'array at D1').to.deep.equal(blockedArray);
		});

		calcHelper.selectCellsInRange('D2');
		cy.getFrameWindow().should(function(win) {
			expect(arrayAtCursor(win), 'array at D2').to.equal(null);
		});
	});
});

describe(['tagdesktop'], 'Calc dynamic array border with the local cell cursor.', function() {

	beforeEach(function() {
		// Turn on the local cell cursor, which is off by default.
		helper.setupAndLoadDocument('calc/dynamic-array.fods', false, false, undefined, 'localcellcursor=true&vector=false');
		cy.getFrameWindow().then(function(win) {
			this.win = win;
			helper.processToIdle(win);
		}.bind(this));
	});

	it('follows a cursor move that the client makes locally', function() {
		calcHelper.enterCellAddressAndConfirm(this.win, 'B2');
		cy.getFrameWindow().should(function(win) {
			expect(arrayAtCursor(win), 'array at B2').to.equal(null);
		});

		// Move into the array, then out of it at the bottom.
		helper.typeIntoDocument('{leftArrow}');
		cy.getFrameWindow().should(function(win) {
			expect(arrayAtCursor(win), 'array at A2').to.deep.equal(expandedArray);
		});

		helper.typeIntoDocument('{downArrow}{downArrow}');
		cy.getFrameWindow().should(function(win) {
			expect(arrayAtCursor(win), 'array at A4').to.equal(null);
		});
	});
});
