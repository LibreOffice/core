/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');
var calcHelper = require('../../common/calc_helper');
var mobileHelper = require('../../common/mobile_helper');

describe(['tagmobile', 'tagnextcloud'], 'Formula bar tests.', function() {

	beforeEach(function() {
		helper.setupAndLoadDocument('calc/formulabar.ods', false, false, undefined, 'vector=false');

		mobileHelper.enableEditingMobile();
	});

	it('Select a cell by address', function() {
		// Select first cell by clicking on it
		calcHelper.clickOnFirstCell();

		// Select a different cell using address input.
		helper.typeIntoInputField(helper.addressInputSelector, 'B2');

		helper.typeIntoInputField(helper.addressInputSelector, 'A1');

		cy.cGet('#test-div-cell_selection_handle_start').should('exist');
	});

	it('Select a cell range by address', function() {
		// Select first cell by clicking on it.
		calcHelper.clickOnFirstCell();

		// Select a cell range using address input.
		helper.typeIntoInputField(helper.addressInputSelector, 'B2:B3');

		cy.cGet('#test-div-cell_selection_handle_start').should('exist');
	});

	it('Reference text takes the colour of its mark on the sheet', function() {
		var formulaText = '#sc_input_window.formulabar .ui-custom-textarea-text-layer';
		var blue = 'rgb(0, 0, 255)';

		calcHelper.clickOnFirstCell();
		helper.typeIntoInputField(helper.addressInputSelector, 'A2');
		calcHelper.typeIntoFormulabar('=SUM(B2:B4){enter}');

		helper.typeIntoInputField(helper.addressInputSelector, 'A2');
		cy.cGet(formulaText).should('have.text', '=SUM(B2:B4)');
		cy.cGet(formulaText).click();
		cy.cGet('#sc_input_window.formulabar').should('have.class', 'focused');

		// "B2:B4" is characters 5 to 9.
		cy.cGet(formulaText + ' span').should(function(spans) {
			expect(spans.eq(5).css('color')).to.equal(blue);
			expect(spans.eq(9).css('color')).to.equal(blue);
			expect(spans.eq(4).css('color')).to.not.equal(blue);
			expect(spans.eq(10).css('color')).to.not.equal(blue);
		});

		// A new reference gets its own colour.
		helper.typeIntoDocument('{end}+C1');
		cy.cGet(formulaText).should('have.text', '=SUM(B2:B4)+C1');
		cy.cGet(formulaText + ' span').should(function(spans) {
			var plain = spans.eq(0).css('color');
			expect(spans.eq(5).css('color')).to.equal(blue);
			expect(spans.eq(11).css('color')).to.equal(plain);
			expect(spans.eq(12).css('color')).to.not.equal(plain);
			expect(spans.eq(12).css('color')).to.not.equal(blue);
			expect(spans.eq(13).css('color')).to.equal(spans.eq(12).css('color'));
		});
	});

	it.skip('Check input field content', function() {
		// First cell has some long content
		calcHelper.clickOnFirstCell();

		calcHelper.typeIntoFormulabar('{ctrl}a');
		helper.expectTextForClipboard('long line long line long line');

		// A2 cell is empty
		helper.typeIntoInputField(helper.addressInputSelector, 'A2');

		cy.cGet('[id="test-div-auto fill marker"]').should('exist');

		calcHelper.typeIntoFormulabar('{end}');

		cy.cGet('#formulabar .lokdialog-cursor')
			.should(function(cursor) {
				expect(cursor.offset().left).to.be.equal(93);
			});
	});

	it.skip('Edit cell via formula bar', function() {
		// First cell has some long content
		calcHelper.clickOnFirstCell();

		calcHelper.selectEntireSheet();

		cy.cGet('#copy-paste-container table td:nth-of-type(1)')
			.should('have.text', 'long line long line long line');

		// Change first cell content via formula bar
		calcHelper.clickOnFirstCell();

		calcHelper.typeIntoFormulabar('{end}xxxxxxx{enter}');

		calcHelper.selectEntireSheet();

		cy.cGet('#copy-paste-container table td:nth-of-type(1)')
			.should('have.text', 'long line long line long linexxxxxxx');
	});

	it.skip('Accept formula bar change', function() {
		// First cell has some long content
		calcHelper.clickOnFirstCell();

		calcHelper.selectEntireSheet();

		cy.cGet('#copy-paste-container table td:nth-of-type(1)')
			.should('have.text', 'long line long line long line');

		// Change first cell content via formula bar
		calcHelper.clickOnFirstCell();

		calcHelper.clickFormulaBar();
		helper.assertCursorAndFocus();

		helper.moveCursor('end', undefined, true, '#formulabar .lokdialog-cursor');

		calcHelper.typeIntoFormulabar('{backspace}{backspace}{backspace}');

		cy.cGet('#toolbar-up #acceptformula')
			.click();

		calcHelper.selectEntireSheet();

		cy.cGet('#copy-paste-container table td:nth-of-type(1)')
			.should('have.text', 'long line long line long l');
	});

	it.skip('Reject formula bar change', function() {
		// First cell has some long content
		calcHelper.clickOnFirstCell();

		calcHelper.selectEntireSheet();

		cy.cGet('#copy-paste-container table td:nth-of-type(1)')
			.should('have.text', 'long line long line long line');

		// Change first cell content via formula bar
		calcHelper.clickOnFirstCell();

		calcHelper.typeIntoFormulabar('{end}{backspace}{backspace}{backspace}');

		cy.cGet('#toolbar-up #cancelformula')
			.click();

		cy.wait(2000);

		calcHelper.selectEntireSheet();

		cy.cGet('#copy-paste-container table td:nth-of-type(1)')
			.should('have.text', 'long line long line long line');
	});

	it.skip('Switch oneline-multiline mode of input bar', function() {
		// Get the initial height of the input field.
		var inputOriginalHeight = 0;
		cy.cGet('#formulabar')
			.should(function(inputbar) {
				inputOriginalHeight = inputbar.height();
				expect(inputOriginalHeight).to.not.equal(0);
			});

		// Switch to multiline mode.
		var arrowPos = [255, 10];
		cy.cGet('#formulabar')
			.click(arrowPos[0], arrowPos[1]);

		cy.cGet('#formulabar')
			.should(function(inputbar) {
				expect(inputbar.height()).to.be.greaterThan(inputOriginalHeight);
			});

		cy.cGet('#formulabar')
			.should(function(inputbar) {
				expect(inputbar.height()).to.be.equal(111);
			});

		// Switch back to one-line mode.
		cy.cGet('#formulabar')
			.click(arrowPos[0], arrowPos[1]);

		cy.cGet('#formulabar')
			.should(function(inputbar) {
				expect(inputbar.height()).to.be.equal(inputOriginalHeight);
			});
	});

	it.skip('Check formula help', function() {
		cy.cGet('.unoFunctionDialog').click();
		cy.cGet('#mobile-wizard-content').should('be.visible');
		cy.cGet('body').contains('.ui-header.level-0.mobile-wizard', 'Logical').click();

		cy.cGet('body').contains('.func-entry', 'AND').find('.func-info-icon').click();

		cy.cGet('#mobile-wizard-title').should('be.visible').should('have.text', 'AND');
		cy.cGet('.ui-content.level-1.mobile-wizard[title=\'AND\'] .func-info-sig').should('be.visible')
			.should('contain.text', 'AND( Logical value 1, Logical value 2, ...');

		cy.cGet('.ui-content.level-1.mobile-wizard[title=\'AND\'] .func-info-desc')
			.should('be.visible')
			.should('have.text', 'Returns TRUE if all arguments are TRUE.');
	});

	it.skip('Add formula to cell', function() {
		calcHelper.clickOnFirstCell();

		cy.cGet('.unoFunctionDialog').click();
		cy.cGet('#mobile-wizard-content').should('be.visible');

		// Select average
		cy.cGet('body').contains('.ui-header.level-0.mobile-wizard', 'Statistical').click();

		cy.cGet('body').contains('.ui-content.level-0.mobile-wizard[title=\'Statistical\'] .func-entry', 'AVERAGE')
			.find('.ui-header-left')
			.click();

		cy.cGet('#mobile-wizard-content').should('not.be.visible');
		cy.cGet('#formulabar .lokdialog-cursor').should('be.visible');

		// Add a range
		calcHelper.typeIntoFormulabar('B2:B4');
		cy.cGet('#acceptformula').click();

		// Close mobile wizard with formulas.
		mobileHelper.closeMobileWizardWithBackButton();

		cy.cGet('#mobile-wizard-content').should('not.be.visible');
		calcHelper.selectEntireSheet();
		cy.cGet('#copy-paste-container table td:nth-of-type(1)').should('have.text', '5');
	});
});

describe(['tagmobile'], 'Formula bar context menu tests.', function() {
	var textLayerSelector = '#sc_input_window .ui-custom-textarea-text-layer';
	var selectionSelector = '#sc_input_window .ui-custom-textarea-cursor-layer span.selection';
	var wrapperSelector = '#sc_input_window .ui-custom-textarea-overflow-wrapper';
	var cellText = 'long line long line long line';

	beforeEach(function() {
		helper.setupAndLoadDocument('calc/formulabar.ods', false, false, undefined, 'vector=false');

		mobileHelper.enableEditingMobile();

		cy.getFrameWindow().then((win) => {
			this.win = win;
		});

		calcHelper.clickOnFirstCell();
	});

	// Dispatch the touch sequence of a long press on the formula bar. Chrome
	// fires contextmenu itself part way through the press, pass false to leave
	// it out and let the widget's own long press timer trigger instead.
	function longPressOnFormulabar(win, withContextMenu = true) {
		cy.cGet(textLayerSelector).then(function(textLayer) {
			var element = textLayer[0];
			var rectangle = element.getBoundingClientRect();
			var posX = rectangle.left + 20;
			var posY = rectangle.top + rectangle.height / 2;

			var touch = new win.Touch({
				identifier: 1,
				target: element,
				clientX: posX,
				clientY: posY,
				pageX: posX,
				pageY: posY,
			});

			element.dispatchEvent(new win.TouchEvent('touchstart', {
				bubbles: true,
				cancelable: true,
				touches: [touch],
				targetTouches: [touch],
				changedTouches: [touch],
			}));

			if (withContextMenu) {
				element.dispatchEvent(new win.MouseEvent('contextmenu', {
					bubbles: true,
					cancelable: true,
					clientX: posX,
					clientY: posY,
				}));
			} else {
				// A touchend would cancel the timer, so outwait it first.
				cy.wait(win.app.LOUtil.longPressTime + 50);
			}

			cy.then(function() {
				element.dispatchEvent(new win.TouchEvent('touchend', {
					bubbles: true,
					cancelable: true,
					touches: [],
					targetTouches: [],
					changedTouches: [touch],
				}));
			});
		});
	}

	// A right click or the context menu key arrives without any touch events.
	function contextMenuOnFormulabar(win) {
		cy.cGet(textLayerSelector).then(function(textLayer) {
			var element = textLayer[0];
			var rectangle = element.getBoundingClientRect();

			element.dispatchEvent(new win.MouseEvent('contextmenu', {
				bubbles: true,
				cancelable: true,
				clientX: rectangle.left + 20,
				clientY: rectangle.top + rectangle.height / 2,
			}));
		});
	}

	function assertContextMenu() {
		cy.cGet('#mobile-wizard-content').should('be.visible');
		cy.cGet('body').contains('#mobile-wizard-content .ui-header', 'Cut').should('be.visible');
		cy.cGet('body').contains('#mobile-wizard-content .ui-header', 'Copy').should('be.visible');
		cy.cGet('body').contains('#mobile-wizard-content .ui-header', 'Paste').should('be.visible');
	}

	// The selection is drawn from what core reports back, so this also asserts
	// that core knows about the selection - not just the browser.
	function assertWholeFormulaSelected(win) {
		cy.then(function() {
			return helper.processToIdle(win);
		});
		cy.cGet(selectionSelector)
			.should('have.length', 1)
			.should('have.text', cellText)
			.should('be.visible');

		// The bar is one line high and the text wraps to a second line, so each handle shows
		// only while its own line is scrolled into view.
		cy.cGet(wrapperSelector).scrollTo('top');
		cy.cGet('#sc_input_window .formulabar-selection-handle-start').should('be.visible');
		cy.cGet(wrapperSelector).scrollTo('bottom');
		cy.cGet('#sc_input_window .formulabar-selection-handle-end').should('be.visible');
	}

	it('Long press selects the formula and opens the context menu', function() {
		longPressOnFormulabar(this.win);

		assertContextMenu();
		assertWholeFormulaSelected(this.win);
	});

	// Dispatch one touch event of a finger at a point to a selection handle. The cypress browser
	// has no touch support, so the event is made by hand.
	function touchHandle(win, handle, type, x, y) {
		var touch = new win.Touch({
			identifier: 1,
			target: handle,
			clientX: x,
			clientY: y,
			pageX: x,
			pageY: y,
		});
		var lifted = type === 'touchend' || type === 'touchcancel';

		handle.dispatchEvent(new win.TouchEvent(type, {
			bubbles: true,
			cancelable: true,
			touches: lifted ? [] : [touch],
			targetTouches: lifted ? [] : [touch],
			changedTouches: [touch],
		}));
	}

	it('A dragged selection handle moves the selection while the finger is down', function() {
		var win = this.win;
		var endHandleSelector = '#sc_input_window .formulabar-selection-handle-end';

		longPressOnFormulabar(win);
		assertContextMenu();
		// This leaves the bar scrolled to its last row, with the end handle in view.
		assertWholeFormulaSelected(win);

		cy.cGet(endHandleSelector).then(function(handles) {
			var handle = handles[0];
			var box = handle.getBoundingClientRect();
			var fingerX = box.left + box.width / 2;
			var fingerY = box.top + box.height / 2;

			var characters = Array.from(
				handle.ownerDocument.querySelectorAll(textLayerSelector + ' span'));
			var last = characters[characters.length - 1].getBoundingClientRect();
			var onLastRow = characters.filter(function(character) {
				return Math.abs(character.getBoundingClientRect().top - last.top) < 1;
			});
			// The drag below goes back two characters on the last row.
			expect(onLastRow.length).to.be.greaterThan(2);

			touchHandle(win, handle, 'touchstart', fingerX, fingerY);
			touchHandle(win, handle, 'touchmove', fingerX - last.width, fingerY);

			// The finger is still down.
			cy.cGet(selectionSelector).should('have.text', cellText.slice(0, -1));

			// A finger far below the formula bar stays on the last row, which the bar shows.
			cy.then(function() {
				touchHandle(win, handle, 'touchmove', fingerX - 2 * last.width, fingerY + 300);
			});
			cy.cGet(selectionSelector).should('have.text', cellText.slice(0, -2));

			cy.then(function() {
				touchHandle(win, handle, 'touchend', fingerX - 2 * last.width, fingerY + 300);
				return helper.processToIdle(win);
			});
			cy.cGet(selectionSelector).should('have.text', cellText.slice(0, -2));
		});
	});

	// The boxes of the characters of the formula, and how many of them stand on the last row.
	function measureText(handle) {
		var characters = handle.ownerDocument.querySelectorAll(textLayerSelector + ' span');
		var boxes = Array.from(characters).map(function(character) {
			return character.getBoundingClientRect();
		});
		var last = boxes[boxes.length - 1];

		return {
			first: boxes[0],
			last: last,
			onLastRow: boxes.filter(function(box) {
				return Math.abs(box.top - last.top) < 1;
			}).length,
		};
	}

	it('A cancelled touch ends the drag of a selection handle', function() {
		var win = this.win;

		longPressOnFormulabar(win);
		assertContextMenu();
		assertWholeFormulaSelected(win);

		cy.cGet('#sc_input_window .formulabar-selection-handle-end').then(function(handles) {
			var handle = handles[0];
			var box = handle.getBoundingClientRect();
			var fingerX = box.left + box.width / 2;
			var fingerY = box.top + box.height / 2;
			var text = measureText(handle);
			expect(text.onLastRow).to.be.greaterThan(2);

			touchHandle(win, handle, 'touchstart', fingerX, fingerY);
			touchHandle(win, handle, 'touchmove', fingerX - text.last.width, fingerY);
			cy.cGet(selectionSelector).should('have.text', cellText.slice(0, -1));

			// The selection stays as it is when the finger moves on after the cancel.
			cy.then(function() {
				touchHandle(win, handle, 'touchcancel', fingerX - text.last.width, fingerY);
				touchHandle(win, handle, 'touchmove', fingerX - 2 * text.last.width, fingerY);
				return helper.processToIdle(win);
			});
			cy.cGet(selectionSelector).should('have.text', cellText.slice(0, -1));
		});
	});

	it('A finger above the formula bar drags the selection row by row', function() {
		var win = this.win;

		// A narrow formula bar wraps the text into more rows than it shows.
		cy.cGet(wrapperSelector).then(function(wrapper) {
			wrapper[0].style.maxWidth = '60px';
		});

		longPressOnFormulabar(win);
		assertContextMenu();
		// This leaves the bar scrolled to its last row, so the first rows are out of view.
		assertWholeFormulaSelected(win);

		cy.cGet('#sc_input_window .formulabar-selection-handle-end').then(function(handles) {
			var handle = handles[0];
			var page = handle.ownerDocument;
			var box = handle.getBoundingClientRect();
			var fingerX = box.left + box.width / 2;
			var fingerY = box.top + box.height / 2;

			var tops = Array.from(page.querySelectorAll(textLayerSelector + ' span'))
				.map(function(character) {
					return Math.round(character.getBoundingClientRect().top);
				});
			var onFirstRow = tops.filter(function(top) { return top === tops[0]; }).length;
			var wrapper = page.querySelector(wrapperSelector);
			var lineHeight = parseFloat(win.getComputedStyle(handle).lineHeight);
			var rows = new Set(tops).size;
			// The row above the rows in view is not the first row of the text.
			expect(rows).to.be.greaterThan(Math.ceil(wrapper.clientHeight / lineHeight) + 1);
			var scrolledTo = wrapper.scrollTop;
			expect(scrolledTo).to.be.greaterThan(0);

			// Every length that the selection has during the drag.
			var lengths = [];
			var cursorLayer = page.querySelector(
				'#sc_input_window .ui-custom-textarea-cursor-layer');
			var observer = new win.MutationObserver(function() {
				var length = 0;
				cursorLayer.querySelectorAll('span.selection').forEach(function(selection) {
					length += selection.textContent.length;
				});
				lengths.push(length);
			});
			observer.observe(cursorLayer, { childList: true });

			touchHandle(win, handle, 'touchstart', fingerX, fingerY);
			touchHandle(win, handle, 'touchmove', fingerX, fingerY - 300);

			// The finger rests, and the selection comes to end on the first row, which the bar
			// then shows.
			cy.cGet(selectionSelector).should(function(selection) {
				expect(selection.text().length).to.be.within(1, onFirstRow);
				expect(cellText.startsWith(selection.text())).to.be.true;
			});
			cy.cGet(wrapperSelector).should(function(wrapper) {
				expect(wrapper[0].scrollTop).to.be.lessThan(scrolledTo);
			});

			// On its way the selection ended on a row between the last and the first.
			cy.then(function() {
				observer.disconnect();
				expect(lengths.some(function(length) {
					return length > onFirstRow && length < cellText.length;
				})).to.be.true;

				touchHandle(win, handle, 'touchend', fingerX, fingerY - 300);
			});
		});
	});

	it('A selection handle dragged past the other end stays under the finger', function() {
		var win = this.win;
		var startHandleSelector = '#sc_input_window .formulabar-selection-handle-start';
		var endHandleSelector = '#sc_input_window .formulabar-selection-handle-end';

		longPressOnFormulabar(win);
		assertContextMenu();
		assertWholeFormulaSelected(win);

		// Take the last two characters out of the selection, so the start has a place to pass
		// the end to.
		cy.cGet(endHandleSelector).then(function(handles) {
			var handle = handles[0];
			var box = handle.getBoundingClientRect();
			var fingerX = box.left + box.width / 2;
			var fingerY = box.top + box.height / 2;
			var text = measureText(handle);
			expect(text.onLastRow).to.be.greaterThan(2);

			touchHandle(win, handle, 'touchstart', fingerX, fingerY);
			touchHandle(win, handle, 'touchmove', fingerX - 2 * text.last.width, fingerY);
			cy.cGet(selectionSelector).should('have.text', cellText.slice(0, -2));
			cy.then(function() {
				touchHandle(win, handle, 'touchend', fingerX - 2 * text.last.width, fingerY);
				return helper.processToIdle(win);
			});
		});

		cy.cGet(startHandleSelector).then(function(handles) {
			var handle = handles[0];
			var box = handle.getBoundingClientRect();
			var fingerX = box.left + box.width / 2;
			var fingerY = box.top + box.height / 2;
			var text = measureText(handle);

			// The finger goes as far as it is from the start of the text to its end.
			var toEndX = fingerX + text.last.right - text.first.left;
			var toEndY = fingerY + text.last.top - text.first.top;

			touchHandle(win, handle, 'touchstart', fingerX, fingerY);
			touchHandle(win, handle, 'touchmove', toEndX, toEndY);

			// The end that stayed is now the start of the selection.
			cy.cGet(selectionSelector).should('have.text', cellText.slice(-2));

			// The dragged handle stands at the end of the text, as the end handle.
			cy.wrap(null).should(function() {
				var end = measureText(handle).last;
				expect(handle.className).to.contain('formulabar-selection-handle-end');
				expect(handle.getBoundingClientRect().left).to.be.closeTo(end.right, 2);
			});

			cy.then(function() {
				touchHandle(win, handle, 'touchend', toEndX, toEndY);
				return helper.processToIdle(win);
			});
			cy.cGet(selectionSelector).should('have.text', cellText.slice(-2));
		});
	});

	it('Selection handles stand at the ends of text that reads from right to left', function() {
		var win = this.win;
		var layers = '#sc_input_window .ui-custom-textarea-text-layer, ' +
			'#sc_input_window .ui-custom-textarea-cursor-layer';

		// The text of the cell is laid out from right to left, as Hebrew or Arabic text is.
		cy.cGet(layers).then(function(elements) {
			elements.each(function(index, layer) {
				layer.style.direction = 'rtl';
				layer.style.unicodeBidi = 'bidi-override';
			});
		});

		longPressOnFormulabar(win);
		assertContextMenu();
		cy.then(function() {
			return helper.processToIdle(win);
		});
		cy.cGet(selectionSelector).should('have.text', cellText);
		cy.cGet(wrapperSelector).scrollTo('bottom');

		// The end of the selection is at the left edge of the last character, and its handle
		// hangs to the left of that edge.
		cy.cGet('#sc_input_window .formulabar-selection-handle-start').should('be.visible')
			.then(function(handles) {
				var handle = handles[0];
				var box = handle.getBoundingClientRect();
				var fingerX = box.left + box.width / 2;
				var fingerY = box.top + box.height / 2;
				var text = measureText(handle);
				expect(text.onLastRow).to.be.greaterThan(2);
				expect(box.right).to.be.closeTo(text.last.left, 2);

				// A finger that goes to the right goes back in the text.
				touchHandle(win, handle, 'touchstart', fingerX, fingerY);
				touchHandle(win, handle, 'touchmove', fingerX + text.last.width, fingerY);
				cy.cGet(selectionSelector).should('have.text', cellText.slice(0, -1));

				cy.then(function() {
					touchHandle(win, handle, 'touchend', fingerX + text.last.width, fingerY);
					return helper.processToIdle(win);
				});
				cy.cGet(selectionSelector).should('have.text', cellText.slice(0, -1));
			});
	});

	it('A dragged handle follows a right to left word inside left to right text', function() {
		var win = this.win;
		// Three Hebrew letters between two words in Latin letters.
		var mixedText = 'abc \u05D0\u05D1\u05D2 def';

		helper.typeIntoInputField(helper.addressInputSelector, 'D1');
		calcHelper.typeIntoFormulabar(mixedText + '{enter}');
		helper.typeIntoInputField(helper.addressInputSelector, 'D1');
		cy.cGet(textLayerSelector).should('have.text', mixedText);

		longPressOnFormulabar(win);
		assertContextMenu();
		cy.then(function() {
			return helper.processToIdle(win);
		});
		cy.cGet(selectionSelector).should('have.text', mixedText);

		cy.cGet('#sc_input_window .formulabar-selection-handle-end').should('be.visible')
			.then(function(handles) {
				var handle = handles[0];
				var box = handle.getBoundingClientRect();
				var fingerX = box.left + box.width / 2;
				var fingerY = box.top + box.height / 2;
				var boxes = Array.from(
					handle.ownerDocument.querySelectorAll(textLayerSelector + ' span'))
					.map(function(character) {
						return character.getBoundingClientRect();
					});
				var last = boxes[boxes.length - 1];
				// The third Hebrew letter stands to the left of the first one.
				expect(boxes[6].left).to.be.lessThan(boxes[4].left);

				// The finger goes to the edge between the second and the third Hebrew letter,
				// which is the place after the second one.
				var toEdge = boxes[6].right - last.right;
				touchHandle(win, handle, 'touchstart', fingerX, fingerY);
				touchHandle(win, handle, 'touchmove', fingerX + toEdge, fingerY);
				cy.cGet(selectionSelector).should('have.text', mixedText.slice(0, 6));

				// The handle stands at the left edge of the second Hebrew letter and hangs to
				// the left of it.
				cy.wrap(null).should(function() {
					expect(handle.className).to.contain('formulabar-selection-handle-start');
					expect(handle.getBoundingClientRect().right).to.be.closeTo(boxes[5].left, 2);
				});

				cy.then(function() {
					touchHandle(win, handle, 'touchend', fingerX + toEdge, fingerY);
					return helper.processToIdle(win);
				});
				cy.cGet(selectionSelector).should('have.text', mixedText.slice(0, 6));
			});
	});

	it('Copy and Paste from the formula bar', function() {
		helper.setDummyClipboardForCopy();

		longPressOnFormulabar(this.win);

		assertContextMenu();
		assertWholeFormulaSelected(this.win);

		cy.then(() => {
			cy.stub(this.win.app.idleHandler, '_deactivate');
		});

		cy.cGet('body').contains('#mobile-wizard-content .menu-entry-with-icon', 'Copy').click();

		// Pasting into the empty cell below shows what the copy really captured.
		helper.typeIntoInputField(helper.addressInputSelector, 'A2');
		cy.then(() => {
			this.win.app.socket.sendMessage('uno .uno:Paste');
		});

		calcHelper.assertSheetContents(
			[cellText, '', cellText, '1', '', '4', '', '10'], true);
	});

	it('Cut empties the formula bar', function() {
		helper.setDummyClipboardForCopy('text/plain');

		longPressOnFormulabar(this.win);

		assertContextMenu();
		assertWholeFormulaSelected(this.win);

		cy.cGet('body').contains('#mobile-wizard-content .menu-entry-with-icon', 'Cut').click();

		cy.cGet(textLayerSelector).should('have.text', '');
	});

	it('Selection handles follow the selection in a formula bar that is built again', function() {
		var win = this.win;

		// An update message for the field makes the formula bar build it again.
		cy.then(function() {
			win.app.map.fire('jsdialogupdate', {
				data: {
					jsontype: 'formulabar',
					control: { id: 'sc_input_window', type: 'formulabaredit', text: cellText },
				},
			});
		});
		cy.cGet(textLayerSelector).should('have.text', cellText);

		longPressOnFormulabar(win);
		assertContextMenu();
		assertWholeFormulaSelected(win);
	});

	it('Long press works without a native contextmenu event', function() {
		longPressOnFormulabar(this.win, false);

		assertContextMenu();
		assertWholeFormulaSelected(this.win);
	});

	it('Long press works when the formula bar already has the cursor', function() {
		cy.cGet(textLayerSelector).click();
		cy.then(() => {
			return helper.processToIdle(this.win);
		});

		longPressOnFormulabar(this.win);

		assertContextMenu();
		assertWholeFormulaSelected(this.win);
	});

	it('Repeated context menu requests keep opening the menu', function() {
		contextMenuOnFormulabar(this.win);
		assertContextMenu();

		cy.then(() => {
			this.win.app.map.fire('closemobilewizard');
		});
		cy.cGet('#mobile-wizard-content').should('not.be.visible');

		contextMenuOnFormulabar(this.win);
		assertContextMenu();
	});
});

describe(['tagmobile', 'tagnextcloud'], 'The view while a formula is edited.', function() {
	var formulaText = '#sc_input_window.formulabar .ui-custom-textarea-text-layer';

	beforeEach(function() {
		helper.setupAndLoadDocument('calc/formulabar.ods', false, false, undefined, 'vector=false');
		mobileHelper.enableEditingMobile();
		cy.getFrameWindow().then((win) => {
			this.win = win;
		});

		// '=2*' opens no function list, so the edit stays in the cell.
		calcHelper.clickOnFirstCell();
		helper.typeIntoInputField(helper.addressInputSelector, 'A2');
		helper.typeIntoDocument('=2*');
		cy.cGet(formulaText).should('have.text', '=2*');

		cy.then(() => {
			this.win.app.map.focus(true);
		});
	});

	// A one finger pan. The cypress browser has no touch support, so the events go straight
	// to the section container.
	function touchPan(win, fromX, fromY, toX, toY) {
		var canvas = win.document.getElementById('document-canvas');
		var container = win.app.sectionContainer;

		function touchEvent(type, x, y, ended) {
			var touch = new win.Touch({identifier: 1, target: canvas, clientX: x, clientY: y});
			return new win.TouchEvent(type, {
				touches: ended ? [] : [touch],
				targetTouches: ended ? [] : [touch],
				changedTouches: [touch],
				bubbles: true,
				cancelable: true,
			});
		}

		cy.then(function() {
			container.onTouchStart(touchEvent('touchstart', fromX, fromY));
			// A touch shorter than 200ms is a swipe that flings the view on, so date the start back.
			win.app.sectionContainer.getSectionWithName(win.app.CSections.MouseControl.name)
				.touchstart = Date.now() - 1000;
		});
		cy.then(function() {
			container.onTouchMove(touchEvent('touchmove', (fromX + toX) / 2, (fromY + toY) / 2));
			container.onTouchMove(touchEvent('touchmove', toX, toY));
			container.onTouchEnd(touchEvent('touchend', toX, toY, true));
			helper.processToIdle(win);
		});
	}

	it('The keyboard stays up through a pan', function() {
		var win = this.win;
		var viewTop;
		var closings;

		cy.then(function() {
			expect(win.app.map.canAcceptKeyboardInput()).to.be.true;
			closings = mobileHelper.watchKeyboardClosing(win);
			viewTop = win.app.activeDocument.activeLayout.viewedRectangle.pY1;
			var canvas = win.document.getElementById('document-canvas').getBoundingClientRect();
			var x = canvas.left + canvas.width * 0.7;
			touchPan(win, x, canvas.top + canvas.height * 0.7, x, canvas.top + canvas.height * 0.3);
		});

		cy.then(function() {
			expect(win.app.activeDocument.activeLayout.viewedRectangle.pY1).to.be.greaterThan(viewTop);
			expect(closings.count).to.equal(0);
			expect(win.app.map.canAcceptKeyboardInput()).to.be.true;
		});
		cy.cGet(formulaText).should('have.text', '=2*');
	});

	it('The view stays where it was scrolled when the keyboard relayouts', function() {
		var win = this.win;
		var viewTop;

		cy.then(function() {
			win.app.sectionContainer.getSectionWithName(win.app.CSections.Scroll.name)
				.scrollVerticalWithOffset(400 * win.app.dpiScale);
			helper.processToIdle(win);
		});
		cy.then(function() {
			var geometry = win.app.map._docLayer.sheetGeometry;
			var cellA2 = geometry.getCellSimpleRectangle(0, 1);
			viewTop = win.app.activeDocument.activeLayout.viewedRectangle.pY1;
			expect(viewTop).to.be.greaterThan(cellA2.pY2);
		});
		mobileHelper.relayoutForKeyboard(win, function() {
			cy.then(function() {
				helper.processToIdle(win);
				var view = win.app.activeDocument.activeLayout.viewedRectangle;
				expect(view.pY1).to.equal(viewTop);
			});
			cy.cGet(formulaText).should('have.text', '=2*');
		});
	});
});
