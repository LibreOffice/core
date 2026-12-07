/* -*- js-indent-level: 8 -*- */
/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');
var calcHelper = require('../../common/calc_helper');
var desktopHelper = require('../../common/desktop_helper');

// A spreadsheet drawn from vector primitives: the engine serves the cells as primitives in
// blocks, the browser places and draws them, and no tile is asked for or kept.
describe(['tagdesktop'], 'Spreadsheet drawn from vector primitives', function() {
	var win;
	// The text messages sent to the server since the last reset, oldest first.
	var sent;
	var formulaText = '#sc_input_window .ui-custom-textarea-text-layer';

	beforeEach(function() {
		var path = helper.setupDocument('calc/cell_edit.fods');
		helper.loadDocument(path, true, undefined, undefined, 'vector=true');
		// The commands below are queued once the window is known, as a helper given the
		// window from the hook body would take it before it is fetched, or take the window
		// of an earlier attempt.
		cy.getFrameWindow().then(function(w) {
			win = w;
			// The stock load checks wait for tiles that a vector view lacks: the view is
			// loaded once it holds the blocks of the sheet.
			cy.wrap(null).should(function() {
				var manager = w.app.calc.vectorManager;
				expect(manager, 'the vector manager').to.exist;
				var sheet = manager.getSheet(0);
				expect(sheet, 'the sheet held').to.exist;
				expect(sheet.blocks.size).to.be.greaterThan(0);
			});
			helper.processToIdle(w);
			cy.then(function() {
				sent = [];
				var socket = w.app.socket;
				var doSend = socket._doSend;
				socket._doSend = function(message) {
					if (typeof message === 'string')
						sent.push(message);
					return doSend.apply(this, arguments);
				};
			});
			// The fixture opens at its stored cursor, far from the start of the sheet.
			calcHelper.selectCellsInRange('A1');
			calcHelper.assertAddressAfterIdle(w, 'A1');
		});
	});

	function tileRequests() {
		return sent.filter(function(message) {
			return message.indexOf('tilecombine') === 0;
		});
	}

	function manager() {
		return win.app.calc.vectorManager;
	}

	function sheet() {
		return manager().getSheet(0);
	}

	// The blocks around the view at A1 that wait to be asked for again, or that are still placed
	// by a shift. The blocks held from where the document opened are far from the view, so a
	// change names them stale, and they are asked for when the view comes near them.
	function staleAroundView() {
		return ['0:0', '0:1', '1:0', '1:1'].filter(function(key) {
			var block = sheet().blocks.get(key);
			return !block || sheet().staleBlocks.has(key)
				|| manager().blockShifts(sheet(), block).length > 0;
		});
	}

	// The tiles the browser holds. A vector view drops them all.
	function tilesHeld() {
		return win.app.tile.count();
	}

	it('asks for no tiles and holds none', function() {
		cy.then(function() { sent.length = 0; });
		helper.typeIntoDocument('{pagedown}');
		helper.processToIdle(win);
		helper.typeIntoDocument('{pageup}');
		helper.processToIdle(win);
		cy.wrap(null).should(function() {
			expect(tileRequests()).to.deep.equal([]);
			expect(tilesHeld()).to.equal(0);
			expect(sheet().blocks.size).to.be.greaterThan(0);
		});
	});

	it('moves the cell cursor locally', function() {
		// A vector view starts in the local mode with no parameter of its own.
		cy.then(function() {
			expect(win.app.map._debug.localCellCursorOn).to.equal(true);
			sent.length = 0;
		});

		// Move to B1; the client should report the move to the engine.
		helper.typeIntoDocument('{rightArrow}');
		helper.waitForTimers(win, 'localcellcursorrest');
		calcHelper.assertAddressAfterIdle(win, 'B1');
		cy.wrap(null).should(function() {
			var moves = sent.filter(function(message) {
				return message.indexOf('setcellcursor') === 0;
			});
			expect(moves.length).to.equal(1);
			expect(moves[0]).to.match(/^setcellcursor part=0 col=1 row=0 sequence=\d+$/);
		});
	});

	it('completes a typed text from its column and keeps it after the second character', function() {
		// Every keystroke shows at once in the browser and is answered by the engine. A text
		// completed from the column keeps the same text after the second character, which the
		// engine must still answer, or the browser keeps showing only what it typed.
		calcHelper.selectCellsInRange('E1');
		calcHelper.assertAddressAfterIdle(win, 'E1');
		helper.typeIntoDocument('Teszt asztal v{enter}');
		calcHelper.assertAddressAfterIdle(win, 'E2');
		helper.typeIntoDocument('{downArrow}');
		calcHelper.assertAddressAfterIdle(win, 'E3');

		helper.typeIntoDocument('T');
		helper.processToIdle(win);
		cy.cGet(formulaText).should('have.text', 'Teszt asztal v');

		helper.typeIntoDocument('e');
		helper.processToIdle(win);
		cy.cGet(formulaText).should('have.text', 'Teszt asztal v');
		cy.wrap(null).should(function() {
			// The engine answered the keystrokes, so nothing typed waits to be shown.
			expect(manager()._typing.isTyping()).to.be.false;
		});
		helper.typeIntoDocument('{esc}');
		helper.processToIdle(win);
	});

	it('shows a column at its new width from the pushed content', function() {
		cy.then(function() {
			sent.length = 0;
			win.app.map.sendUnoCommand('.uno:ColumnWidth', {
				ColumnWidth: { type: 'unsigned short', value: 3000 },
				Column: { type: 'long', value: 1 },
			});
		});
		helper.processToIdle(win);
		cy.wrap(null).should(function() {
			// The command takes hundredths of a millimetre: 30 mm is 1701 twips.
			var columns = win.app.map._docLayer.sheetGeometry.getColumnsGeometry();
			expect(columns.getElementDataAny(0, 'printtwips').size).to.equal(1701);
			// The blocks around the view came built, and none waits to be asked for.
			expect(staleAroundView()).to.deep.equal([]);
			expect(tileRequests()).to.deep.equal([]);
		});
	});

	it('shows inserted rows from the pushed content', function() {
		calcHelper.selectCellsInRange('E1');
		calcHelper.assertAddressAfterIdle(win, 'E1');
		helper.typeIntoDocument('Moved{enter}');
		calcHelper.assertAddressAfterIdle(win, 'E2');
		calcHelper.selectCellsInRange('A1');
		calcHelper.assertAddressAfterIdle(win, 'A1');
		cy.then(function() {
			sent.length = 0;
			win.app.map.sendUnoCommand('.uno:InsertRowsBefore');
		});
		helper.processToIdle(win);
		cy.wrap(null).should(function() {
			// The blocks around the view came rebuilt, so none is placed by a shift.
			expect(staleAroundView()).to.deep.equal([]);
			expect(tileRequests()).to.deep.equal([]);
		});
		calcHelper.selectCellsInRange('E2');
		calcHelper.assertAddressAfterIdle(win, 'E2');
		cy.cGet(formulaText).should('have.text', 'Moved');
	});

	// The middle of the cell under the fill handle and the size of a cell, in client pixels, for a
	// real mouse drag. The handle sits on the bottom right corner of the cell cursor.
	function cursorCellBox(callback) {
		cy.cGet('[id="test-div-auto fill marker"]').then(function($handle) {
			var handle = $handle[0].getBoundingClientRect();
			var width = win.app.calc.cellCursor.rectangle.pWidth / win.app.dpiScale;
			var height = win.app.calc.cellCursor.rectangle.pHeight / win.app.dpiScale;
			callback({
				handleX: handle.left + handle.width / 2,
				handleY: handle.top + handle.height / 2,
				centerX: handle.left + handle.width / 2 - width / 2,
				centerY: handle.top + handle.height / 2 - height / 2,
				width: width,
				height: height,
			});
		});
	}

	// The texts of the cells, read through a copy, which comes from the engine.
	function assertCellTexts(range, expected) {
		helper.setDummyClipboardForCopy();
		calcHelper.selectCellsInRange(range);
		helper.copy();
		calcHelper.assertDataClipboardTable(expected);
	}

	it('selects the cells a drag goes over', function() {
		// A press on a cell is not on a drawing object, but the drag belongs to the engine,
		// which selects the cells, rather than to a selection frame for objects.
		calcHelper.clickOnFirstCell();
		cy.cGet('[id="test-div-auto fill marker"]').should('exist');
		// The click arms a timer during which moves are dropped.
		helper.waitForTimers(win, 'clicktimer');
		helper.processToIdle(win);

		cursorCellBox(function(box) {
			var endX = box.centerX + Math.round(box.width * 2);
			var endY = box.centerY + Math.round(box.height * 2);
			cy.cGet('body').realMouseDown({ x: box.centerX, y: box.centerY });
			cy.cGet('body').realMouseMove(endX, endY);
			cy.cGet('body').realMouseUp({ x: endX, y: endY });
		});
		helper.processToIdle(win);

		calcHelper.assertAddressAfterIdle(win, 'A1:C3');
	});

	it('fills the cells the fill handle is dragged over', function() {
		calcHelper.selectCellsInRange('E1');
		calcHelper.assertAddressAfterIdle(win, 'E1');
		helper.typeIntoDocument('1{enter}');
		calcHelper.assertAddressAfterIdle(win, 'E2');
		calcHelper.selectCellsInRange('E1');
		calcHelper.assertAddressAfterIdle(win, 'E1');
		cy.cGet('[id="test-div-auto fill marker"]').should('exist');
		helper.waitForTimers(win, 'clicktimer');
		helper.processToIdle(win);

		cursorCellBox(function(box) {
			var endY = box.handleY + Math.round(box.height * 2);
			cy.cGet('body').realMouseDown({ x: box.handleX, y: box.handleY });
			cy.cGet('body').realMouseMove(box.handleX, endY);
			cy.cGet('body').realMouseUp({ x: box.handleX, y: endY });
		});
		helper.processToIdle(win);
		// The engine offers to copy the cells or fill a series once the drag ends.
		cy.cGet('#jsd-context-menu-dropdown-overlay').click();
		cy.cGet('#jsd-context-menu-dropdown-overlay').should('not.exist');

		assertCellTexts('E1:E3', ['1', '2', '3']);
	});

	it('puts the cell cursor on a cell clicked far down the sheet', function() {
		// Go to B1000 - far enough away from the top-left corner.
		calcHelper.selectCellsInRange('B1000');
		calcHelper.assertAddressAfterIdle(win, 'B1000');

		// Click the cell one column right and two rows up.  The cursor is
		// on the last row in view, so the rows below it are out of reach.
		cursorCellBox(function(box) {
			var x = box.centerX + box.width;
			var y = box.centerY - box.height * 2;
			cy.cGet('body').realClick({ x: x, y: y });
		});
		helper.waitForTimers(win, 'clicktimer');

		// Without the correct zoom factor this cell address may be off.
		calcHelper.assertAddressAfterIdle(win, 'C998');
	});

	it('zooms from the content it holds', function() {
		cy.then(function() { sent.length = 0; });
		desktopHelper.zoomIn();
		helper.processToIdle(win);
		helper.waitForCanvasAnimation(win);
		cy.wrap(null).should(function() {
			expect(manager()).to.exist;
			expect(sheet().blocks.size).to.be.greaterThan(0);
			expect(tileRequests()).to.deep.equal([]);
			expect(tilesHeld()).to.equal(0);
		});
	});
});
