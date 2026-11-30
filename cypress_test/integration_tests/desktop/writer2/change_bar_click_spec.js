/* global describe it cy beforeEach require */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');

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

	function expectChangeInPanel() {
		cy.cGet('#sidebar-dock-wrapper #writerchanges').should('be.visible');
		cy.cGet('#sidebar-dock-wrapper #writerchanges [aria-selected="true"]')
			.should('have.length', 1);
		helper.textSelectionShouldExist();
		cy.cGet('#AcceptRejectChangesDialog').should('not.exist');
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

		// When clicking the change bar:
		clickChangeBar(this.win);

		// Then the sidebar opens with the Manage Changes panel, which selects the change:
		expectChangeInPanel();
	});
});
