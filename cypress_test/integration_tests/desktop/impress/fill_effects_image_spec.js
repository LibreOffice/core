/* global describe it cy beforeEach expect require */

var helper = require('../../common/helper');

describe(['tagdesktop'], 'Slide background image from a file', function() {
	beforeEach(function() {
		helper.setupAndLoadDocument('impress/help_dialog.odp', false, false, undefined, 'vector=false');

		cy.getFrameWindow().then((win) => {
			this.win = win;
		});
		cy.then(() => {
			return helper.processToIdle(this.win);
		});

		cy.then(() => {
			this.win.app.map.sendUnoCommand('.uno:PageSetup');
		});
		cy.cGet('button#RID_SVXPAGE_AREA.ui-tab').should('be.visible');
		cy.then(() => {
			return helper.processToIdle(this.win);
		});
		cy.cGet('button#RID_SVXPAGE_AREA.ui-tab').click();
		cy.cGet('button#RID_SVXPAGE_AREA.ui-tab').should('have.attr', 'aria-selected', 'true');
		cy.then(() => {
			return helper.processToIdle(this.win);
		});
		cy.cGet('#moreeffects-button').should('be.visible').click();
		cy.then(() => {
			return helper.processToIdle(this.win);
		});
		cy.cGet('button.ui-tab[aria-controls="bitmap"]').should('be.visible').click();
		cy.cGet('button.ui-tab[aria-controls="bitmap"]').should('have.attr', 'aria-selected', 'true');
		cy.then(() => {
			return helper.processToIdle(this.win);
		});
	});

	it('Add Image puts the selected file in the grid and selects it', function() {
		// No native file dialog can open under cypress; attachFile below stands in for it.
		cy.getFrameWindow().then(function(win) {
			win.document.getElementById('filepicker').click = function() {};
		});

		var countBefore = 0;
		cy.cGet('#image_iconview .ui-iconview-entry').should(function($entries) {
			countBefore = $entries.length;
			expect(countBefore).to.be.greaterThan(0);
		});

		cy.cGet('#BTN_IMPORT-button').should('have.text', 'Add Image').click();

		cy.cGet('#filepicker[type=file]').should('have.attr', 'accept').and('include', '.png');
		cy.cGet('#filepicker[type=file]').attachFile('/desktop/writer/image_to_insert.png');
		helper.processToIdle(this.win);

		cy.cGet('#NameDialog #name_entry-input').should('have.value', 'image_to_insert');
		cy.cGet('#NameDialog #ok-button').click();
		cy.cGet('#NameDialog').should('not.exist');
		helper.processToIdle(this.win);

		cy.cGet('#image_iconview .ui-iconview-entry').should(function($entries) {
			expect($entries.length).to.equal(countBefore + 1);
			expect($entries.last()).to.have.class('selected');
		});
	});
});
