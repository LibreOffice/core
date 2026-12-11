/* global describe it cy beforeEach expect require */

var helper = require('../../common/helper');
var calcHelper = require('../../common/calc_helper');
var desktopHelper = require('../../common/desktop_helper');

function toggleAutofilter() {
	//enable/disable autofilter
	cy.cGet('#menu-data').click();
	cy.cGet('body').contains('#menu-data li', 'AutoFilter').click();
}

function openAutoFilterAtCursor() {
	cy.getFrameWindow().then(function(win) {
		win.app.socket.sendMessage('uno .uno:DataSelect');
	});
	cy.cGet('.autofilter .vertical').should('be.visible');
}

describe(['tagdesktop', 'tagnextcloud', 'tagproxy'], 'AutoFilter Complex', function() {

	beforeEach(function() {
		helper.setupAndLoadDocument('calc/autofilter-complex.ods', false, false, undefined, 'vector=false');
		desktopHelper.switchUIToCompact();

		// make deterministic jump, so in retry we have similar scrollbar values
		helper.typeIntoInputField(helper.addressInputSelector, 'A1');

		helper.typeIntoInputField(helper.addressInputSelector, 'U126');
		cy.cGet('#map').focus();

		desktopHelper.assertScrollbarPosition('vertical', 230, 270);
		desktopHelper.assertScrollbarPosition('horizontal', 260, 290);
	});

	it('Check checkbox status in the date tree', function() {
		helper.typeIntoInputField(helper.addressInputSelector, 'P100');

		// The cell cursor still shows U126 until the jump is processed, and its corner
		// is on the scrollbar, so a click there would scroll the view instead.
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});

		cy.cGet('#test-div-OwnCellCursor').then((div) => {
			const rect = div[0].getBoundingClientRect();
			const x = rect.right - 5;
			const y = rect.bottom - 10;
			cy.cGet('body').click(x, y);
		});

		cy.cGet('.autofilter .vertical').should('be.visible');
		cy.cGet('#toggle_all-input').should('not.be.checked');

		cy.cGet('.autofilter .ui-treeview-expander-column').eq(0).click(); // open 2022
		cy.cGet('.autofilter .ui-treeview-expander-column').eq(1).click(); // open January

		cy.cGet('#toggle_all-input').should('not.be.checked');
		cy.cGet('.autofilter input[type="checkbox"]').eq(4).should('not.be.checked');
	});
});


describe(['tagdesktop', 'tagnextcloud', 'tagproxy'], 'AutoFilter', function() {

	beforeEach(function() {
		helper.setupAndLoadDocument('calc/autofilter.ods', false, false, undefined, 'vector=false');
		desktopHelper.switchUIToCompact();
		toggleAutofilter();
		helper.setDummyClipboardForCopy();
		calcHelper.assertSheetContents(['Cypress Test', 'Status', 'Test 1', 'Pass', 'Test 2', 'Fail', 'Test 3', 'Pass', 'Test 4', '', 'Test 5', 'Fail'], true);
	});

	it.skip('Enable/Disable autofilter', function() {
		//filter by pass
		calcHelper.openAutoFilterMenu(true);
		cy.cGet('.autofilter .vertical').should('be.visible');
		cy.cGet('.autofilter  .ui-treeview-entry-checkbox').eq(0).uncheck();
		cy.cGet('.autofilter  .ui-treeview-entry-checkbox').eq(1).uncheck();
		cy.cGet('.autofilter .ui-button-box-right #ok').click();
		// Wait for autofilter dialog to close
		cy.cGet('div.autofilter').should('not.exist');

		calcHelper.assertSheetContents(['Cypress Test', 'Status', 'Test 1', 'Pass', 'Test 3', 'Pass']);

		// Disable autofilter
		// First toggle fails when whole sheet is selected, as it is after assertSheetContents
		toggleAutofilter();
		toggleAutofilter();

		calcHelper.assertSheetContents(['Cypress Test', 'Status', 'Test 1', 'Pass', 'Test 2', 'Fail', 'Test 3', 'Pass', 'Test 4', '', 'Test 5', 'Fail']);
	});

	it('Sort by ascending/descending', function() {
		calcHelper.openAutoFilterMenu();

		//sort by descending order
		cy.cGet('.autofilter').contains('.ui-treeview-entry', 'Sort Descending').click();
		// Wait for autofilter dialog to close
		cy.cGet('div.autofilter').should('not.exist');

		calcHelper.assertSheetContents(['Cypress Test', 'Status', 'Test 5', 'Fail', 'Test 4', '', 'Test 3', 'Pass', 'Test 2', 'Fail', 'Test 1', 'Pass'], true);

		//sort by ascending order
		calcHelper.openAutoFilterMenu();
		cy.cGet('.autofilter').contains('.ui-treeview-entry', 'Sort Ascending').click();
		// Wait for autofilter dialog to close
		cy.cGet('div.autofilter').should('not.exist');

		calcHelper.assertSheetContents(['Cypress Test', 'Status', 'Test 1', 'Pass', 'Test 2', 'Fail', 'Test 3', 'Pass', 'Test 4', '', 'Test 5', 'Fail'], true);
	});

	it('Filter empty/non-empty cells', function() {
		//empty
		calcHelper.openAutoFilterMenu(true);
		cy.cGet('#check_list_box :nth-child(1 of .ui-treeview-entry) > div > input').click();
		cy.cGet('#ok').click();
		// Wait for autofilter dialog to close
		cy.cGet('div.autofilter').should('not.exist');

		calcHelper.assertSheetContents(['Cypress Test', 'Status', 'Test 1', 'Pass', 'Test 2', 'Fail', 'Test 3', 'Pass', 'Test 5', 'Fail'], true);
	});

	it('Close autofilter popup by click outside', function() {
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});

		calcHelper.openAutoFilterMenu();

		cy.cGet('.autofilter .vertical').should('be.visible');
		cy.cGet('div.jsdialog-overlay').should('be.visible');
		cy.cGet('div.jsdialog-overlay').click();

		// Wait for autofilter dialog to close
		cy.cGet('div.autofilter').should('not.exist');
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});

		calcHelper.dblClickOnFirstCell();
		// Position of the double click determines the cursor position. So press home button in order to go to start of the cell.
		helper.typeIntoDocument('{home}');
		// Type new content to verify that cell is in edit mode
		helper.typeIntoDocument('New content{enter}');

		calcHelper.assertSheetContents(['New contentCypress Test', 'Status', 'Test 1', 'Pass', 'Test 2', 'Fail', 'Test 3', 'Pass', 'Test 4', '', 'Test 5', 'Fail'], true);
	});

	// check if filter by color applied or not
	it('Filter by color', function() {
		// apply background color to some cells
		calcHelper.selectCellsInRange('A2:A2');
		cy.cGet('#sidebar-dock-wrapper .unoBackgroundColor .arrowbackground').click();
		desktopHelper.selectColorFromPalette('3FAF46');

		calcHelper.openAutoFilterMenu();

		//Click on `Filter by Color`
		cy.cGet('.autofilter').contains('.ui-treeview-entry', 'Filter by Color').click();

		// Find the table element with ID "background"
		cy.cGet('#background')
		.find('input') // Find all input elements inside the table
		.each(($input) => { // Iterate through each input element
			// Assert that each input is of type radio
			cy.wrap($input).should('have.attr', 'type', 'radio');
		});

		// Find the table element with ID "background"
		cy.cGet('#background')
		.find('img') // Find all input elements inside the table
		.first() // Select the first input element
		.click(); // Click on the first input element

		calcHelper.assertSheetContents(['Cypress Test', 'Status', 'Test 1', 'Pass'], true);
	});

	it('Filter by color focuses the color in use', function() {
		calcHelper.selectCellsInRange('A3:A3');
		desktopHelper.getCompactIconArrow('Color').click();
		desktopHelper.selectColorFromPalette('FF0000');

		calcHelper.openAutoFilterMenu();
		cy.cGet('.autofilter').contains('.ui-treeview-entry', 'Filter by Color').click();
		cy.cGet('#textcolor .ui-treeview-entry').not(':contains("Automatic")').click();
		calcHelper.assertSheetContents(['Cypress Test', 'Status', 'Test 2', 'Fail'], true);

		calcHelper.openAutoFilterMenu();
		cy.cGet('.autofilter').contains('.ui-treeview-entry', 'Filter by Color').click();

		cy.cGet('#textcolor .ui-treeview-entry.selected').should('have.focus').and('not.contain.text', 'Automatic');
		cy.cGet('#background .ui-treeview-entry.selected').should('not.exist');
	});

	it('Disable already filtered', function () {
		// Filter row with ['Test 4', ''] on the first column
		calcHelper.openAutoFilterMenu();
		cy.cGet('#check_list_box :nth-child(4 of .ui-treeview-entry) > div > input').click();
		cy.cGet('#ok').click();
		// Wait for autofilter dialog to close
		cy.cGet('div.autofilter').should('not.exist');

		// Open autofilter menu on the second column
		calcHelper.openAutoFilterMenu(true);
		// Check that '(empty)' option is disabled
		cy.cGet('#check_list_box :nth-child(3 of .ui-treeview-entry) > div').should('contain.text', '(empty)');
		cy.cGet('#check_list_box :nth-child(3 of .ui-treeview-entry) > div > input').should('be.disabled');

	});

	it('A row of the check list holds its checkbox and its text on one line', function () {
		calcHelper.openAutoFilterMenu();
		cy.cGet('#check_list_box .ui-treeview-entry').should(function(rows) {
			expect(rows.length).to.be.greaterThan(0);
			const height = rows[0].getBoundingClientRect().height;
			expect(height).to.be.greaterThan(0);
			rows.each(function(index, row) {
				const rowBox = row.getBoundingClientRect();
				const checkbox = row.querySelector('input').getBoundingClientRect();
				const text = row.querySelector('label').getBoundingClientRect();
				expect(rowBox.height, 'height of row ' + index).to.equal(height);
				expect(checkbox.top, 'checkbox top in row ' + index).to.be.at.least(rowBox.top);
				expect(checkbox.bottom, 'checkbox bottom in row ' + index).to.be.at.most(rowBox.bottom);
				expect(text.left, 'text after the checkbox in row ' + index).to.be.at.least(checkbox.right);
				expect(text.top, 'text top in row ' + index).to.be.at.least(rowBox.top);
				expect(text.bottom, 'text bottom in row ' + index).to.be.at.most(rowBox.bottom);
			});
		});
	});
});


describe(['tagdesktop', 'tagnextcloud', 'tagproxy'], 'AutoFilter Scroll Position', function() {

	beforeEach(function() {
		helper.setupAndLoadDocument('calc/autofilter-complex.ods', false, false, undefined, 'vector=false');
		desktopHelper.switchUIToCompact();

		cy.getFrameWindow().then(function(win) {
			calcHelper.enterCellAddressAndConfirm(win, 'A1');
			calcHelper.enterCellAddressAndConfirm(win, 'P100');
		});
		cy.cGet('#map').focus();

		desktopHelper.assertScrollbarPosition('vertical', 180, 280);
	});

	it('View does not jump to top after applying filter', function() {
		openAutoFilterAtCursor();

		cy.cGet('#toggle_all-input').uncheck();
		cy.cGet('#ok').click();
		cy.cGet('div.autofilter').should('not.exist');

		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});

		desktopHelper.assertScrollbarPosition('vertical', 180, 400);
	});

	it('View does not jump to top after clearing filter', function() {
		openAutoFilterAtCursor();

		cy.cGet('#toggle_all-input').uncheck();
		cy.cGet('#ok').click();
		cy.cGet('div.autofilter').should('not.exist');

		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});

		openAutoFilterAtCursor();

		cy.cGet('#toggle_all-input').check();
		cy.cGet('#ok').click();
		cy.cGet('div.autofilter').should('not.exist');

		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});

		desktopHelper.assertScrollbarPosition('vertical', 180, 400);
	});

	it('View stays put when filtering after a plain scroll', function() {
		// Scroll the view with the scrollbar rather than navigating by cell
		// address. A plain scroll does not refresh the cached sheet geometry
		// view range, so the anchor row has to be taken from the live scroll
		// position. The view stays anchored to that live top row after the
		// filter is applied, instead of jumping up to an earlier row.
		var topBeforeScroll;
		cy.getFrameWindow().then(function(win) {
			topBeforeScroll = win.app.activeDocument.activeLayout.viewedRectangle.pY1;
			desktopHelper.scrollViewDown(win);
			helper.processToIdle(win);
		});

		// The plain scroll moved the live view top further down the sheet.
		cy.getFrameWindow().then(function(win) {
			expect(win.app.activeDocument.activeLayout.viewedRectangle.pY1).to.be.greaterThan(topBeforeScroll);
		});

		var positionBeforeFilter;
		cy.cGet('#test-div-vertical-scrollbar').should(function($item) {
			positionBeforeFilter = parseInt($item.text());
		});

		openAutoFilterAtCursor();

		cy.cGet('#toggle_all-input').uncheck();
		cy.cGet('#ok').click();
		cy.cGet('div.autofilter').should('not.exist');

		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});

		// The top row stays anchored, so the position barely moves and never
		// drops back toward the earlier, stale row.
		cy.cGet('#test-div-vertical-scrollbar').should(function($item) {
			var positionAfterFilter = parseInt($item.text());
			expect(positionAfterFilter).to.be.within(
				positionBeforeFilter - 150,
				positionBeforeFilter + 150);
		});
	});
});

describe(['tagdesktop', 'tagnextcloud', 'tagproxy'], 'AutoFilter Search', function() {

	beforeEach(function() {
		// The column holds the numbers 1 to 30, which is more values than the
		// popup shows at once, so the search field is the way to reach one.
		helper.setupAndLoadDocument('calc/autofilter-search.fods', false, false, undefined, 'vector=false');
		desktopHelper.switchUIToCompact();
		toggleAutofilter();
		helper.setDummyClipboardForCopy();

		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});
	});

	it('Typed search text filters the sheet on OK', function() {
		openAutoFilterAtCursor();
		cy.cGet('#check_list_box .ui-treeview-search-input').should('not.exist');

		cy.cGet('#search_edit-input').should('be.visible').then(function(field) {
			cy.cGet('#check_list_box').then(function(list) {
				expect(field[0].getBoundingClientRect().right)
					.to.be.closeTo(list[0].getBoundingClientRect().right, 1);
			});
		});

		cy.cGet('#search_edit-input').type('5');

		cy.cGet('#check_list_box .ui-treeview-entry').should('have.length', 3);

		cy.cGet('#ok').click();
		cy.cGet('div.autofilter').should('not.exist');

		calcHelper.assertSheetContents(['Value', '5', '15', '25'], true);
	});

	it('OK right after typing applies the search', function() {
		openAutoFilterAtCursor();

		cy.cGet('#search_edit-input').type('5');
		cy.cGet('#ok').click();
		cy.cGet('div.autofilter').should('not.exist');

		calcHelper.assertSheetContents(['Value', '5', '15', '25'], true);
	});

	it('Enter in the search field applies the search', function() {
		openAutoFilterAtCursor();

		cy.cGet('#search_edit-input').type('5{enter}');
		cy.cGet('div.autofilter').should('not.exist');

		calcHelper.assertSheetContents(['Value', '5', '15', '25'], true);
	});
});

describe(['tagdesktop', 'tagnextcloud', 'tagproxy'], 'AutoFilter Long List', function() {

	beforeEach(function() {
		// The column holds the numbers 2 to 2501, and the check list of its AutoFilter
		// button gets only some of those rows at a time.
		helper.setupAndLoadDocument('calc/autofilter-long.fods', false, false, undefined, 'vector=false');
		desktopHelper.switchUIToCompact();

		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});
		openAutoFilterAtCursor();
		cy.cGet('#check_list_box .ui-treeview-entry').should('have.length', 500);
	});

	it('Rows show at the place the list is scrolled to', function() {
		cy.cGet('#check_list_box').then(function(list) {
			list[0].scrollTop = list[0].scrollHeight / 2;
		});

		// Row 1250 is the first one in view at the middle of 2500 rows.
		cy.cGet('body').contains('#check_list_box .ui-treeview-entry', '1252').should('be.visible');
		cy.cGet('#check_list_box').should(function(list) {
			expect(list[0].scrollTop).to.be.closeTo(list[0].scrollHeight / 2, 1);
		});
	});

	it('Typing in the list goes to a row that was not loaded', function() {
		cy.cGet('#check_list_box .ui-treeview-entry').first().focus();
		cy.cGet('#check_list_box .ui-treeview-entry').first().type('1777');

		cy.cGet('#check_list_box .ui-treeview-entry.selected').should('have.text', '1777')
			.and('have.focus').and('be.visible');
	});
});
