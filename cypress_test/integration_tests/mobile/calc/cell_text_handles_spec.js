/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');
var calcHelper = require('../../common/calc_helper');
var mobileHelper = require('../../common/mobile_helper');

describe(['tagmobile'], 'Text selection handles in a cell being edited.', function() {
	var formulaText = '#sc_input_window.formulabar .ui-custom-textarea-text-layer';
	var endHandle = '.text-selection-handle-end';
	var longText = 'some words ' + 'and more words '.repeat(12) + 'to the end';
	// How far from the edge of the canvas a handle is held, inside the band that scrolls.
	var intoTheBand = 20;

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

	function canvasRectangle(win) {
		return win.document.getElementById('document-canvas').getBoundingClientRect();
	}

	function viewTopLeft(win) {
		var view = win.app.activeDocument.activeLayout.viewedRectangle;
		return [view.pX1, view.pY1];
	}

	// How far the text being edited goes past the right edge of the view, in core pixels.
	function textPastTheView(win) {
		var view = win.app.activeDocument.activeLayout.viewedRectangle;
		return win.app.getTextEditArea().pX2 - view.pX2;
	}

	// Select the first word of the line at partOfHeight of the first cell, which is being edited.
	function selectFirstWordInFirstCell(win, partOfHeight) {
		helper.waitForTimers(win, 'clicktimer');
		helper.processToIdle(win);

		// Double click on the first word, sent to the engine directly.
		cy.then(function() {
			var cell = win.app.map._docLayer.sheetGeometry.getCellSimpleRectangle(0, 0);
			var x = Math.round(cell.x1 + 200);
			var y = Math.round(cell.y1 + (cell.y2 - cell.y1) * partOfHeight);
			win.app.map._docLayer._postMouseEvent('buttondown', x, y, 2, 1, 0);
			win.app.map._docLayer._postMouseEvent('buttonup', x, y, 2, 1, 0);
		});
		helper.textSelectionShouldExist();
		cy.cGet(endHandle).should('be.visible');

		// Moves are dropped while the click timer is pending.
		helper.waitForTimers(win, 'clicktimer');
		helper.processToIdle(win);
	}

	// Edit the first cell with the given text and select its first word, so the handles show.
	function editFirstCellAndSelectFirstWord(win, text) {
		calcHelper.clickOnFirstCell();
		helper.typeIntoDocument(text + '{enter}');
		calcHelper.dblClickOnFirstCell();
		cy.cGet(formulaText).should('have.text', text);
		selectFirstWordInFirstCell(win, 1 / 2);
	}

	// Hold the end handle at the right edge of the view until the view shows the end of the
	// text. The drag gets viewBefore, the top left of the view before the press, and edge,
	// where the handle is held.
	function holdEndHandleAtTheRightEdge(win, drag) {
		cy.cGet(endHandle).then(function($handle) {
			expect(textPastTheView(win)).to.be.greaterThan(100);

			drag.viewBefore = viewTopLeft(win);
			var handle = center($handle);
			drag.edge = [canvasRectangle(win).right - intoTheBand, handle[1]];

			cy.cGet('body').realMouseDown({ x: handle[0], y: handle[1] });
		});

		helper.retryUntil(function() {
			cy.cGet('body').realMouseMove(drag.edge[0], drag.edge[1]);
		}, function() {
			return textPastTheView(win) <= 0;
		});
		helper.waitForTimers(win, 'autoscroll');
	}

	it('The sheet stays in place while a handle is held at the edge of the view', function() {
		var win = this.win;
		var viewBefore;
		var handleBefore;
		var edge;

		editFirstCellAndSelectFirstWord(win, 'some words');

		cy.cGet(endHandle).then(function($handle) {
			viewBefore = viewTopLeft(win);
			handleBefore = center($handle);
			edge = [handleBefore[0], canvasRectangle(win).bottom - intoTheBand];

			cy.cGet('body').realMouseDown({ x: handleBefore[0], y: handleBefore[1] });
			cy.cGet('body').realMouseMove(edge[0], edge[1]);
		});

		// The handle stays on the line of text while the finger is far below it.
		cy.cGet(endHandle).should(function($handle) {
			expect(center($handle)[1]).to.be.closeTo(handleBefore[1], 30);
			expect(edge[1]).to.be.greaterThan(handleBefore[1] + 100);
		});

		cy.then(function() {
			// The view only scrolls from the autoscroll timer.
			expect(win.app.timerRegistry.hasActive('autoscroll')).to.be.false;
			expect(viewTopLeft(win)).to.deep.equal(viewBefore);

			cy.cGet('body').realMouseUp({ x: edge[0], y: edge[1] });
		});
	});

	function selectionEnd(win) {
		var rectangle = win.TextSelections.getEndRectangle();
		return [rectangle.pX1, rectangle.pY1];
	}

	it('Dragging a handle along a line of text updates the selection on that line', function() {
		var win = this.win;
		var firstLine = 'some words on the first line';
		var secondLine = 'and more words on the second line';

		// A modifier stays pressed until the end of a type call, so the line break is typed alone.
		calcHelper.clickOnFirstCell();
		helper.typeIntoDocument(firstLine);
		helper.typeIntoDocument('{ctrl}{enter}');
		helper.typeIntoDocument(secondLine + '{enter}');
		// A quarter of the height of the cell is the middle of the first of its two lines.
		helper.typeIntoInputField(helper.addressInputSelector, 'A1');
		calcHelper.clickOnFirstCell(false, true, 'A1', 1 / 4);
		cy.cGet(formulaText).should('contain.text', firstLine);
		cy.cGet(formulaText).should('contain.text', secondLine);
		selectFirstWordInFirstCell(win, 1 / 4);

		var endBefore;
		var target;

		cy.cGet(endHandle).then(function($handle) {
			endBefore = selectionEnd(win);
			// The selection is on the first line.
			var cell = win.app.map._docLayer.sheetGeometry.getCellSimpleRectangle(0, 0);
			expect(endBefore[1]).to.be.lessThan((cell.pY1 + cell.pY2) / 2);
			// The middle of the handle is below the first line of the text.
			var handle = center($handle);
			target = [handle[0] + 40, handle[1]];

			cy.cGet('body').realMouseDown({ x: handle[0], y: handle[1] });
			cy.cGet('body').realMouseMove(handle[0] + 20, handle[1]);
			cy.cGet('body').realMouseMove(target[0], target[1]);
		});

		// Before the mouse up.
		cy.then(function() {
			return cy.wrap(null).should(function() {
				expect(win.app.sectionContainer.isDraggingSomething()).to.be.true;
				expect(selectionEnd(win)[0]).to.be.greaterThan(endBefore[0]);
				expect(selectionEnd(win)[1]).to.equal(endBefore[1]);
			});
		});

		cy.then(function() {
			cy.cGet('body').realMouseUp({ x: target[0], y: target[1] });
		});

		helper.processToIdle(win);
		helper.textSelectionShouldExist();
		cy.then(function() {
			expect(selectionEnd(win)[1]).to.equal(endBefore[1]);
		});
		cy.cGet(formulaText).should('contain.text', firstLine);
		cy.cGet(formulaText).should('contain.text', secondLine);
	});

	it('The sheet scrolls to the end of the edit area of a long text and stops there', function() {
		var win = this.win;
		var drag = {};

		editFirstCellAndSelectFirstWord(win, longText);
		holdEndHandleAtTheRightEdge(win, drag);

		cy.then(function() {
			// One core pixel of rounding at most.
			expect(textPastTheView(win)).to.be.within(-1, 0);
			expect(viewTopLeft(win)[1]).to.equal(drag.viewBefore[1]);

			cy.cGet('body').realMouseUp({ x: drag.edge[0], y: drag.edge[1] });
		});
	});

	it('The sheet scrolls back to the start of a long text', function() {
		var win = this.win;
		var drag = {};
		var leftEdge;

		editFirstCellAndSelectFirstWord(win, longText);
		holdEndHandleAtTheRightEdge(win, drag);

		cy.then(function() {
			leftEdge = [canvasRectangle(win).left + intoTheBand, drag.edge[1]];
		});

		helper.retryUntil(function() {
			cy.cGet('body').realMouseMove(leftEdge[0], leftEdge[1]);
		}, function() {
			return viewTopLeft(win)[0] === drag.viewBefore[0];
		});
		helper.waitForTimers(win, 'autoscroll');

		cy.then(function() {
			expect(viewTopLeft(win)).to.deep.equal(drag.viewBefore);

			cy.cGet('body').realMouseUp({ x: leftEdge[0], y: leftEdge[1] });
		});
	});

	it('The handles show in the cell or in the formula bar, where the text is edited', function() {
		var win = this.win;
		var formulaBarHandles = '#sc_input_window [class^="formulabar-selection-handle"]';

		editFirstCellAndSelectFirstWord(win, 'some words');
		cy.cGet(formulaBarHandles).should('have.length', 2).and('not.be.visible');

		// The focus moves and the selection stays.
		cy.then(function() {
			expect(win.app.map.formulabar.focus()).to.be.true;
		});
		cy.cGet(formulaBarHandles).should('be.visible');
		cy.cGet(endHandle).should('not.be.visible');

		cy.then(function() {
			win.app.map.onFormulaBarBlur();
		});
		cy.cGet(formulaBarHandles).should('not.be.visible');
		cy.cGet(endHandle).should('be.visible');

		// A tap moves the edit to the formula bar.
		cy.cGet(formulaText).click();
		cy.cGet('#sc_input_window.formulabar').should('have.class', 'focused');
		cy.then(function() {
			win.app.map.formulabar.selectText('0;4;0;0');
		});
		helper.processToIdle(win);

		cy.cGet(formulaBarHandles).should('have.length', 2).and('be.visible');
		cy.cGet(endHandle).should('not.be.visible');
	});
});
