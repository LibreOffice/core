/* global describe it cy beforeEach require */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');

function expectChangeInPanel() {
	cy.cGet('#sidebar-dock-wrapper #writerchanges').should('be.visible');
	cy.cGet('#sidebar-dock-wrapper #writerchanges [aria-selected="true"]')
		.should('have.length', 1);
	helper.textSelectionShouldExist();
	cy.cGet('#AcceptRejectChangesDialog').should('not.exist');
}

describe(['tagdesktop'], 'Change bar click', function () {

	beforeEach(function () {
		helper.setupAndLoadDocument('writer/track_changes.odt');
		cy.getFrameWindow().then(function (win) {
			this.win = win;
		}.bind(this));
	});

	// Types a paragraph while changes are recorded, so it has a change bar in the left margin, and
	// puts the cursor at the start of that paragraph.
	function typeTrackedParagraph(win) {
		cy.getFrameWindow().then(function (win) {
			win.app.map.sendUnoCommand('.uno:TrackChanges');
		});
		helper.waitForMapState('.uno:TrackChanges', 'true');
		helper.typeIntoDocument('Hello World');
		helper.typeIntoDocument('{home}');
		helper.processToIdle(win);
		cy.getFrameWindow().its('app.file.textCursor.rectangle.x1').should('be.greaterThan', 0);
	}

	// Clicks the change bar of the paragraph with the cursor, a quarter of a centimetre left of
	// the text.
	function clickChangeBar(win) {
		var CHANGE_BAR_DISTANCE_TWIPS = 567 / 4;
		cy.getFrameWindow().then(function (win) {
			var cursor = win.app.file.textCursor.rectangle;
			var layout = win.app.activeDocument.activeLayout;
			var changeBar = new win.cool.SimplePoint(cursor.x1 - CHANGE_BAR_DISTANCE_TWIPS,
				cursor.y1 + cursor.height / 2);
			var x = layout.documentToViewX(changeBar) / win.app.dpiScale;
			var y = layout.documentToViewY(changeBar) / win.app.dpiScale;
			cy.cGet('#document-canvas').click(x, y);
		});
		helper.processToIdle(win);
	}

	it('Clicking a change bar shows the change in the Manage Changes panel', function () {
		// Given a paragraph with a change bar, and the cursor at the start of that paragraph:
		typeTrackedParagraph(this.win);

		// When clicking the change bar:
		clickChangeBar(this.win);

		// Then the change is selected in the document and in the list of the Manage Changes panel
		// in the sidebar, and no dialog opens:
		expectChangeInPanel();
	});

	it('Clicking a change bar opens the sidebar that the user closed', function () {
		// Given a paragraph with a change bar, the cursor at the start of that paragraph, and the
		// sidebar closed with its own button:
		typeTrackedParagraph(this.win);
		desktopHelper.ensureSidebarHidden();
		helper.processToIdle(this.win);

		// When clicking the change bar:
		clickChangeBar(this.win);

		// Then the sidebar opens with the Manage Changes panel, which selects the change:
		expectChangeInPanel();
	});
});

describe(['tagdesktop'], 'Change bar click near a table', function () {

	beforeEach(function () {
		cy.viewport(1600, 900);
		helper.setupAndLoadDocument('writer/manage_tracking_changes.odt', false, false, undefined, 'vector=false');
		cy.getFrameWindow().then(function (win) {
			this.win = win;
		}.bind(this));
	});

	it('The change bar of the line above a table takes a click while the cursor is in the table', function () {
		// Given the first change on the line right above a table, and the cursor in the table, so the
		// resize marker of the left table border stands over the change bar of that line:
		var changeBar;
		helper.typeIntoDocument('{ctrl}{home}');
		helper.processToIdle(this.win);
		cy.getFrameWindow().then(function (win) {
			var cursor = win.app.file.textCursor.rectangle;
			var CHANGE_BAR_DISTANCE_TWIPS = 567 / 4;
			changeBar = new win.cool.SimplePoint(cursor.x1 - CHANGE_BAR_DISTANCE_TWIPS,
				cursor.y1 + cursor.height / 2);
		});
		// The document ends with an empty paragraph below the table.
		helper.typeIntoDocument('{ctrl}{end}{uparrow}');
		helper.processToIdle(this.win);
		cy.cGet('.table-column-resize-marker').should('exist');

		// When clicking that change bar:
		cy.getFrameWindow().then(function (win) {
			var layout = win.app.activeDocument.activeLayout;
			cy.cGet('#document-canvas').click(layout.documentToViewX(changeBar) / win.app.dpiScale,
				layout.documentToViewY(changeBar) / win.app.dpiScale);
		});
		helper.processToIdle(this.win);

		// Then the change on that line is selected, and the cursor has left the table, which takes
		// the resize markers away:
		helper.textSelectionShouldExist();
		cy.cGet('.table-column-resize-marker').should('not.exist');
	});

	it('The change bar of a table row takes a click while the cursor is in the table', function () {
		// Given the cursor in the table of four rows, so the row selection marker of the third row,
		// which has a change, stands over the change bar of that row, and the sidebar closed:
		desktopHelper.ensureSidebarHidden();
		helper.typeIntoDocument('{ctrl}{end}{uparrow}');
		helper.processToIdle(this.win);
		cy.cGet('.table-select-marker--row').should('exist');

		// When clicking the change bar of the third row:
		cy.getFrameWindow().then(function (win) {
			const CHANGE_BAR_DISTANCE_TWIPS = 567 / 4;
			const tableMiddleware = win.app.activeDocument.tableMiddleware;
			// The entries are the borders between rows, so the third row lies between the second and
			// the third entry.
			const columns = tableMiddleware.currentTableData.columns;
			const rows = tableMiddleware.currentTableData.rows;
			const changeBar = new win.cool.SimplePoint(
				columns.tableOffset + columns.left - CHANGE_BAR_DISTANCE_TWIPS,
				rows.tableOffset + (rows.entries[1].position + rows.entries[2].position) / 2);
			const layout = win.app.activeDocument.activeLayout;
			cy.cGet('#document-canvas').click(layout.documentToViewX(changeBar) / win.app.dpiScale,
				layout.documentToViewY(changeBar) / win.app.dpiScale);
		});
		helper.processToIdle(this.win);

		// Then the sidebar opens with the Manage Changes panel, which selects the change:
		expectChangeInPanel();
	});
});
