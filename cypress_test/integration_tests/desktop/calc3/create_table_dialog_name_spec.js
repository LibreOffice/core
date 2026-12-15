/* global describe it cy beforeEach require */

// The Name field of the Create Table dialog: the name it suggests, how the suggestion follows
// the range, and the names it refuses. The document has the plain database ranges Sales over
// A1:B4, My Range over G1:H4, and Pair over J1:K2, a named range Budget, and more data in D1:E4.

var helper = require('../../common/helper');
var calcHelper = require('../../common/calc_helper');

describe(['tagdesktop'], 'Calc Create Table dialog, the Name field.', function() {
	beforeEach(function() {
		helper.setupAndLoadDocument('calc/database-range.fods');
		cy.getFrameWindow().then((win) => {
			this.win = win;
		});
	});

	function openDialog(win, range) {
		calcHelper.selectCellsInRange(range);
		cy.then(function() {
			win.app.socket.sendMessage('uno .uno:InsertCalcTable');
		});
		cy.cGet('#tablerangedialog').should('be.visible');
	}

	function nameInput() {
		return cy.cGet('#tablerangedialog #name-input');
	}

	function confirm() {
		cy.cGet('#tablerangedialog #ok').click();
	}

	// The Name Box finds a database range by its name. An unknown name would define a
	// new named range at the cursor instead, so the cursor starts away from the range.
	function assertRangeHasName(win, name, area) {
		calcHelper.selectCellsInRange('G10');
		calcHelper.assertAddressAfterIdle(win, 'G10');
		calcHelper.selectCellsInRange(name);
		calcHelper.assertAddressAfterIdle(win, area);
	}

	it('suggests the next free TableN', function() {
		openDialog(this.win, 'D1:E4');
		nameInput().should('have.value', 'Table1');
		confirm();
		cy.cGet('#tablerangedialog').should('not.exist');

		openDialog(this.win, 'D6:E8');
		nameInput().should('have.value', 'Table2');
	});

	it('over a database range suggests its name, and a typed name renames the range', function() {
		openDialog(this.win, 'A1:B4');
		nameInput().should('have.value', 'Sales');
		nameInput().type('{selectall}Revenue');
		confirm();
		cy.cGet('#tablerangedialog').should('not.exist');

		assertRangeHasName(this.win, 'Revenue', 'A1:B4');
	});

	it('the suggestion follows the range until a name is typed', function() {
		openDialog(this.win, 'D1:E4');
		nameInput().should('have.value', 'Table1');
		cy.cGet('#tablerangedialog #assign-input').type('{selectall}A1:B4');
		nameInput().should('have.value', 'Sales');

		nameInput().type('{selectall}Mine');
		cy.cGet('#tablerangedialog #assign-input').type('{selectall}D1:E4');
		cy.then(() => {
			helper.processToIdle(this.win);
		});
		nameInput().should('have.value', 'Mine');
	});

	it('refuses a name that is a cell reference and stays open', function() {
		openDialog(this.win, 'D1:E4');
		nameInput().type('{selectall}A1');
		confirm();
		cy.cGet('body').contains('Reference to a cell').should('be.visible');
		cy.cGet('#tablerangedialog').should('exist');
	});

	it('refuses the name of another table and stays open', function() {
		openDialog(this.win, 'D1:E4');
		confirm();
		cy.cGet('#tablerangedialog').should('not.exist');

		openDialog(this.win, 'D6:E8');
		nameInput().type('{selectall}Table1');
		confirm();
		cy.cGet('body').contains('A Table with this name already exists.').should('be.visible');
		cy.cGet('#tablerangedialog').should('exist');
	});

	it('a selected header row keeps the name of the database range below it', function() {
		// A table has at least two rows, so the single row grows to the area of Pair.
		openDialog(this.win, 'J1:K1');
		nameInput().should('have.value', 'Pair');
		confirm();
		cy.cGet('#tablerangedialog').should('not.exist');

		assertRangeHasName(this.win, 'Pair', 'J1:K2');
	});

	it('accepts the suggested name of a database range that has a space in it', function() {
		openDialog(this.win, 'G1:H4');
		nameInput().should('have.value', 'My Range');
		confirm();
		cy.cGet('#tablerangedialog').should('not.exist');
	});

	it('refuses the name of a named range and stays open', function() {
		openDialog(this.win, 'D1:E4');
		nameInput().type('{selectall}budget');
		confirm();
		cy.cGet('body').contains('This name already exists.').should('be.visible');
		cy.cGet('#tablerangedialog').should('exist');
	});

	it('the suggested TableN passes over a named range of that name', function() {
		// An unknown name in the Name Box defines a named range at the cursor.
		calcHelper.selectCellsInRange('G10');
		calcHelper.assertAddressAfterIdle(this.win, 'G10');
		calcHelper.selectCellsInRange('Table1');
		cy.then(() => {
			helper.processToIdle(this.win);
		});

		openDialog(this.win, 'D1:E4');
		nameInput().should('have.value', 'Table2');
	});
});
