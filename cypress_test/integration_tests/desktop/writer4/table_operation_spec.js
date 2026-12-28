/* global describe it cy Cypress require expect */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');
var mode = Cypress.env('USER_INTERFACE');

describe(['tagdesktop', 'tagnextcloud', 'tagproxy'], 'Table operations', { testIsolation: false }, function() {

	// The Table tab of the notebookbar holds ten groups. In the 1000px wide
	// window Cypress opens by default the overflow manager has to fold every
	// one of them, which puts the row and column sizing buttons the tests
	// below click into the hidden overflow container. A normal desktop width
	// keeps them on the tab itself.
	desktopHelper.shareDocumentAcrossTests('writer/table_operation.odt', {
		notebookbar: true,
		caretToDocumentStart: true,
		viewport: [1280, 800],
		setup: function() {
			desktopHelper.selectZoomLevel('70', false);
		},
	});

	function selectFullTable() {
		helper.moveCursor('down');

		helper.typeIntoDocument('{ctrl}{a}');

		helper.copy();
		cy.cGet('#copy-paste-container table').should('exist');
	}

	it('Insert row before.', function() {
		helper.setDummyClipboardForCopy();
		cy.cGet('#insert .unoInsertRowsBefore').click();
		cy.cGet('.table-row-resize-marker').should('have.length', 4);

		selectFullTable();

		// Check rows / columns
		cy.cGet('#copy-paste-container tr')
			.should(function(rows) {
				expect(rows).to.have.lengthOf(4);
				expect(rows[0].textContent).to.not.have.string('text');
				expect(rows[1].textContent).to.have.string('text');
			});
		cy.cGet('#copy-paste-container td').should('have.length', 8);
	});

	it('Insert row after.', function() {
		helper.setDummyClipboardForCopy();
		cy.cGet('#insert .unoInsertRowsAfter').click();
		cy.cGet('.table-row-resize-marker').should('have.length', 4);

		selectFullTable();

		// Check rows / columns
		cy.cGet('#copy-paste-container tr')
			.should(function(rows) {
				expect(rows).to.have.lengthOf(4);
				expect(rows[0].textContent).to.have.string('text');
				expect(rows[1].textContent).to.not.have.string('text');
			});
		cy.cGet('#copy-paste-container td').should('have.length', 8);
	});

	it('Insert column before.', function() {
		helper.setDummyClipboardForCopy();

		cy.cGet('#insert .unoInsertColumnsBefore').click();

		cy.cGet('.table-column-resize-marker').should('have.length', 4);

		selectFullTable();

		// Check rows / columns
		cy.cGet('#copy-paste-container tr').should('have.length', 3);
		cy.cGet('#copy-paste-container td')
			.should(function(columns) {
				expect(columns).to.have.lengthOf(9);
				expect(columns[0].textContent).to.not.have.string('text');
				expect(columns[1].textContent).to.have.string('text');
			});

	});

	it('Insert column after.', function() {
		helper.setDummyClipboardForCopy();
		cy.cGet('#insert .unoInsertColumnsAfter').click();

		cy.cGet('.table-column-resize-marker').should('have.length', 4);

		selectFullTable();

		// Check rows / columns
		cy.cGet('#copy-paste-container tr').should('have.length', 3);
		cy.cGet('#copy-paste-container td')
			.should(function(columns) {
				expect(columns).to.have.lengthOf(9);
				expect(columns[0].textContent).to.have.string('text');
				expect(columns[1].textContent).to.not.have.string('text');
			});
	});

	it('Delete row.', function() {
		helper.setDummyClipboardForCopy();
		cy.cGet('#delete .unoDeleteRows').click();

		cy.cGet('.table-row-resize-marker').should('have.length', 2);

		selectFullTable();

		// Check rows / columns
		cy.cGet('#copy-paste-container tr')
			.should(function(rows) {
				expect(rows).to.have.lengthOf(2);
				expect(rows[0].textContent).to.not.have.string('text');
				expect(rows[1].textContent).to.not.have.string('text');
			});
		cy.cGet('#copy-paste-container td').should('have.length', 4);
	});

	it('Delete column.', function() {
		// Insert column first
		cy.cGet('#insert .unoInsertColumnsBefore').click();

		cy.cGet('.table-column-resize-marker').should('have.length', 4);

		// Then delete it
		cy.cGet('#delete .unoDeleteColumns').click();
		cy.cGet('.table-column-resize-marker').should('have.length', 3);
	});

	it('Delete table.', function() {
		cy.cGet('#delete .unoDeleteTable').click();

		cy.cGet('.leaflet-marker-icon.table-column-resize-marker').should('not.exist');
	});

	it('Merge cells.', function() {
		helper.setDummyClipboardForCopy();
		// Select 2x2 part of the table.
		helper.moveCursor('down', 'shift');
		helper.moveCursor('right', 'shift');

		// We use cursor position as the indicator of layout change.
		helper.getCursorPos('top', 'origCursorPos');

		// Cursor was in the second row originally.
		// With merging two rows, the cursor is moved into the first row.
		cy.get('@origCursorPos')
			.then(function(origCursorPos) {

				cy.cGet('#split_merge .unoMergeCells').should('not.have.attr', 'disabled');
				cy.cGet('#split_merge .unoMergeCells').click();

				cy.cGet('.blinking-cursor')
					.should(function(cursor) {
						expect(cursor.offset().top).to.be.lessThan(origCursorPos);
					});
			});

		selectFullTable();

		// Check rows / columns
		cy.cGet('#copy-paste-container tr').should('have.length', 2);
		cy.cGet('#copy-paste-container td').should('have.length', 3);
	});

	//Fixme: bug in notebookbar cannot change the rowheight when the table already exist in document
	it('Change row height.', function() {
		if (mode === 'classic') {
			cy.cGet('#rowheight .spinfield').should('have.value', '0.00\u2033');
			cy.getFrameWindow().then(function(win) {
				helper.processToIdle(win);
			});
			cy.cGet('#rowheight .spinfield').type('{selectall}{backspace}1.4{enter}');
			cy.cGet('#rowheight .spinfield').should('have.value', '1.40\u2033');
			selectFullTable();
			// Check row height
			cy.cGet('#copy-paste-container td').should('have.attr', 'height', '134');
		}
	});

	//Fixme: bug in notebookbar cannot change the columnheight when the table already exist in document
	it('Change column width.', function() {
		if (mode === 'classic') {
			cy.getFrameWindow().then(function(win) {
				helper.processToIdle(win);
			});
			cy.cGet('#columnwidth .spinfield').type('{selectall}{backspace}1.6{enter}');
			cy.cGet('#columnwidth .spinfield').should('have.value', '1.60\u2033');
			selectFullTable();
			// Check column width
			cy.cGet('#copy-paste-container td').should('have.attr', 'width', '23%');
		}
	});

	function prepareForTableSizeTests(parentClass) {
		// temporary work-around for a notebookbar bug.
		// https://github.com/CollaboraOnline/online/issues/15981
		// note: this should be removed once GH#15981 is fixed
		if (parentClass === '.notebookbar') {
			for (let i = 0; i < 3; ++i)
				helper.moveCursor('down');
			for (let i = 0; i < 3; ++i)
				helper.moveCursor('up');
		}

		helper.setDummyClipboardForCopy();
		// Select full table (3x2)
		helper.moveCursor('down', 'shift');
		helper.moveCursor('down', 'shift');
		helper.moveCursor('right', 'shift');
	}

	function minimalRowHeightTest(parentClass) {
		prepareForTableSizeTests(parentClass);
		cy.cGet(parentClass + ' #rowsizing .unoSetOptimalRowHeight').should('not.have.attr','disabled');
		cy.cGet(parentClass + ' #rowsizing .unoSetOptimalRowHeight').click();
		cy.cGet(parentClass + ' #rowsizing .unoSetMinimalRowHeight').should('not.have.attr','disabled');
		cy.cGet(parentClass + ' #rowsizing .unoSetMinimalRowHeight').click();

		selectFullTable();

		// Check new row height
		cy.cGet('#copy-paste-container td').should('not.have.attr', 'height');
	}

	function optimalRowHeightTest(parentClass) {
		prepareForTableSizeTests(parentClass);
		cy.cGet(parentClass + ' #rowsizing .unoSetOptimalRowHeight').should('not.have.attr','disabled');
		cy.cGet(parentClass + ' #rowsizing .unoSetOptimalRowHeight').click();
		selectFullTable();

		// Check new row height
		cy.cGet('#copy-paste-container td')
			.should(function(items) {
				expect(items).to.have.lengthOf(6);
				for (var i = 0; i < items.length; i++) {
					if (i == 0 || i == 2 || i == 4)
						expect(items[i]).have.attr('height', '18');
					else
						expect(items[i]).not.have.attr('height');
				}
			});
	}

	function distributeRowsTest(parentClass) {
		prepareForTableSizeTests(parentClass);
		cy.cGet(parentClass + ' #rowsizing .unoDistributeRows').should('not.have.attr','disabled');
		cy.cGet(parentClass + ' #rowsizing .unoDistributeRows').click();

		selectFullTable();

		// Check new row height
		cy.cGet('#copy-paste-container td')
			.should(function(items) {
				expect(items).have.lengthOf(6);
				for (var i = 0; i < items.length; i++) {
					if (i == 0 || i == 2 || i == 4)
						expect(items[i]).have.attr('height', '18');
					else
						expect(items[i]).not.have.attr('height');
				}
			});
	}

	function minimalColumnWidthTest(parentClass) {
		prepareForTableSizeTests(parentClass);
		cy.cGet(parentClass + ' #columnsizing .unoSetMinimalColumnWidth').should('not.have.attr','disabled');
		cy.cGet(parentClass + ' #columnsizing .unoSetMinimalColumnWidth').click();

		selectFullTable();

		cy.cGet('#copy-paste-container td').should('have.attr', 'width', '25');
	}

	function optimalColumnWidthTest(parentClass) {
		prepareForTableSizeTests(parentClass);
		cy.cGet(parentClass + ' #columnsizing .unoSetOptimalColumnWidth').should('not.have.attr','disabled');
		cy.cGet(parentClass + ' #columnsizing .unoSetOptimalColumnWidth').click();

		selectFullTable();

		cy.cGet('#copy-paste-container td:nth-of-type(1n)').should('have.attr', 'width', '90%');
		cy.cGet('#copy-paste-container td:nth-of-type(2n)').should('have.attr', 'width', '10%');
	}

	function distributeColumnsTest(parentClass) {
		prepareForTableSizeTests(parentClass);
		cy.cGet(parentClass + ' #columnsizing .unoDistributeColumns').should('not.have.attr','disabled');
		cy.cGet(parentClass + ' #columnsizing .unoDistributeColumns').click();

		selectFullTable();

		cy.cGet('#copy-paste-container td').should('have.attr', 'width', '50%');
	}

	it('Sidebar: Set minimal row height.', function() {
		minimalRowHeightTest('.sidebar');
	});

	it('Sidebar: Set optimal row height.', function() {
		optimalRowHeightTest('.sidebar');
	});

	it('Sidebar: Distribute rows.', function() {
		distributeRowsTest('.sidebar');
	});

	it('Sidebar: Set minimal column width.', function() {
		minimalColumnWidthTest('.sidebar');
	});

	it('Sidebar: Set optimal column width.', function() {
		optimalColumnWidthTest('.sidebar');
	});

	it('Sidebar: Distribute columns.', function() {
		distributeColumnsTest('.sidebar');
	});

	it('Notebookbar: Set minimal row height.', function() {
		minimalRowHeightTest('.notebookbar');
	});

	it('Notebookbar: Set optimal row height.', function() {
		optimalRowHeightTest('.notebookbar');
	});

	it('Notebookbar: Distribute rows.', function() {
		distributeRowsTest('.notebookbar');
	});

	it('Notebookbar: Set minimal column width.', function() {
		minimalColumnWidthTest('.notebookbar');
	});

	it('Notebookbar: Set optimal column width.', function() {
		optimalColumnWidthTest('.notebookbar');
	});

	it('Notebookbar: Distribute columns.', function() {
		distributeColumnsTest('.notebookbar');
	});

	it('Split Cells', function() {
		helper.setDummyClipboardForCopy();
		helper.typeIntoDocument('{downarrow}');

		helper.typeIntoDocument('{ctrl}{a}');
		helper.copy();

		cy.cGet('#copy-paste-container colgroup').find('col').should('have.length.greaterThan', 0);
		cy.cGet('#copy-paste-container tbody').find('tr').should('have.length.greaterThan', 0);
		helper.typeIntoDocument('{leftarrow}');
		cy.cGet('.sidebar .unoSplitCell:not(.menubutton)').click();
		cy.cGet('.lokdialog.ui-dialog-content.ui-widget-content').should('exist');
		cy.cGet('.lokdialog.ui-dialog-content.ui-widget-content').click();
		cy.cGet('#ok.ui-pushbutton-wrapper.jsdialog').should('exist').click();

		helper.typeIntoDocument('{ctrl}{a}');
		helper.copy();

		cy.cGet('#copy-paste-container colgroup').find('col').should('have.length.greaterThan', 0);
		cy.cGet('#copy-paste-container tbody').find('tr').should('have.length.greaterThan', 0);
	});
});

describe(['tagdesktop'], 'Table select markers', function() {
	var win;

	function settle() {
		cy.then(function() {
			return helper.processToIdle(win);
		});
	}

	function selectionShouldBeEmpty() {
		cy.getFrameWindow().should(function(w) {
			expect(w.eval('TextSelections.getStartRectangle()'), 'text selection').to.equal(null);
		});
	}

	// The column markers stand above the table in a band of fixed height on the screen, over
	// the line above the table, while the cursor is in the table.
	it('A click on the line above the table under a column marker reaches the text', function() {
		cy.viewport(1600, 900);
		helper.setupAndLoadDocument('writer/context_leave_table.fodt', false, false, undefined, 'vector=false');
		cy.getFrameWindow().then(function(w) {
			win = w;
		});

		helper.typeIntoDocument('{ctrl}{home}{downarrow}');
		settle();
		helper.getBlinkingCursorPosition('lineAbove');

		helper.typeIntoDocument('{downarrow}');
		cy.cGet('.table-select-marker--column').should('have.length', 2);
		settle();
		helper.getBlinkingCursorPosition('inCell');

		// A quarter of the way along the first column, away from the icon in its middle.
		cy.cGet('.table-select-marker--column').first().then(function($marker) {
			var rect = $marker[0].getBoundingClientRect();
			cy.get('@lineAbove').then(function(lineAbove) {
				cy.cGet('body').realClick({ x: rect.left + rect.width / 4, y: lineAbove.y });
			});
		});
		settle();

		helper.getBlinkingCursorPosition('afterClick');
		cy.get('@inCell').then(function(inCell) {
			cy.get('@lineAbove').then(function(lineAbove) {
				cy.get('@afterClick').then(function(afterClick) {
					expect(afterClick.y, 'cursor on the line above').to.be.closeTo(lineAbove.y, 3);
					expect(afterClick.y, 'cursor left the cell').to.be.lessThan(inCell.y);
				});
			});
		});
		selectionShouldBeEmpty();
		cy.cGet('.table-select-marker--column').should('not.exist');

		// The icon in the middle of a column marker still selects the column.
		helper.typeIntoDocument('{downarrow}');
		cy.cGet('.table-select-marker--column').should('have.length', 2);
		settle();
		cy.cGet('.table-select-marker--column').first().then(function($marker) {
			var rect = $marker[0].getBoundingClientRect();
			cy.cGet('body').realClick({ x: rect.left + rect.width / 2, y: rect.top + rect.height / 2 });
		});
		settle();

		// The selection of the column ends in its last cell.
		helper.getBlinkingCursorPosition('afterIconClick');
		cy.get('@inCell').then(function(inCell) {
			cy.get('@afterIconClick').then(function(afterIconClick) {
				expect(afterIconClick.y, 'cursor in the last row').to.be.greaterThan(inCell.y + 5);
			});
		});
	});
});
