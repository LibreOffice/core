/* global describe it cy beforeEach expect require */

var helper = require('../../common/helper');

// The server administrator sets view_mode.allow_switching in coolwsd.xml, and an integrator sets
// the ViewModeSwitching key in ui_defaults for one document. debug.html turns the query parameter
// of the same name into that key.
describe(['tagdesktop'], 'View mode switching turned off', function() {

	beforeEach(function() {
		helper.setupAndLoadDocument('writer/writer-edit.fodt', false, false, undefined,
			'ViewModeSwitching=false&vector=false');
		cy.getFrameWindow().then(function(win) {
			this.win = win;
		}.bind(this));
	});

	it('the mode the document opened in is named, with no menu to change it', function() {
		cy.cGet('#viewModeLabel').should('be.visible').should('have.text', 'Editing');
		cy.cGet('#viewModeDropdownButton-button').should('not.be.visible');
	});

	it('the shortcut that starts editing leaves a viewing document in viewing mode', function() {
		cy.getFrameWindow().then(function(win) {
			win.app.map.setPermission('readonly');
		});

		cy.cGet('#viewModeLabel').should('be.visible').should('have.text', 'Viewing');
		helper.processToIdle(this.win);

		cy.cGet('body').type('{ctrl}{shift}e');
		helper.processToIdle(this.win);

		cy.cGet('#viewModeLabel').should('have.text', 'Viewing');
		cy.getFrameWindow().should(function(win) {
			expect(win.app.map.isEditMode()).to.equal(false);
		});
	});
});
