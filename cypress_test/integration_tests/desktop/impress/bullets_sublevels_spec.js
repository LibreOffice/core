/* global describe it cy beforeEach require */

var helper = require('../../common/helper');
var impressHelper = require('../../common/impress_helper');
const desktopHelper = require('../../common/desktop_helper');

describe(['tagdesktop'], 'Show sublevels in Bullets and Numbering', function() {

	beforeEach(function() {
		helper.setupAndLoadDocument('impress/apply_paragraph_props_text.odp', false, false, undefined, 'vector=false');
		desktopHelper.switchUIToCompact();

		cy.cGet('.close-navigation-button').click();
		cy.cGet('#navigator-sidebar').should('not.exist');
		cy.getFrameWindow().then((win) => {
			this.win = win;
		});
	});

	it('a second level is numbered 1.1 once it shows the level above it', function() {
		impressHelper.triggerNewSVGForShapeInTheCenter();
		impressHelper.selectTextOfShape();
		helper.processToIdle(this.win);

		helper.typeIntoDocument('One{enter}Two');
		helper.processToIdle(this.win);

		// Number both lines.
		helper.typeIntoDocument('{ctrl}a');
		helper.processToIdle(this.win);
		desktopHelper.openOverflowGroup('overflow-button-other-toptoolbar');
		desktopHelper.getCompactIcon('DefaultNumbering').click();
		helper.waitForMapState('.uno:DefaultNumbering', 'true');

		// Leave the cursor in the second line and move that line one level down.
		helper.typeIntoDocument('{rightarrow}');
		helper.processToIdle(this.win);
		cy.getFrameWindow().then(function(win) {
			win.app.map.sendUnoCommand('.uno:OutlineRight');
		});
		helper.processToIdle(this.win);

		cy.getFrameWindow().then(function(win) {
			win.app.map.sendUnoCommand('.uno:OutlineBullet');
		});
		cy.cGet('#BulletAndPosition').should('be.visible');

		// The dialog edits the level the list on the left is on, and the second line is on the
		// second level.
		cy.cGet('#levellb').contains('.ui-treeview-entry', '2').click();

		// One step up the field, from one level to two.
		cy.cGet('#sublevels-input').should('be.visible');
		cy.cGet('#sublevels .spinfieldbutton-up').click();
		cy.cGet('#sublevels-input').should('have.value', '2');

		cy.cGet('#BulletAndPosition #ok-button').click();
		cy.cGet('#BulletAndPosition').should('not.exist');
		helper.processToIdle(this.win);

		impressHelper.triggerNewSVGForShapeInTheCenter();
		cy.cGet('#document-container g.Page .SVGTextShape')
			.contains('tspan[ooo\\:numbering-type="number-style"]', '1.1');
	});
});
