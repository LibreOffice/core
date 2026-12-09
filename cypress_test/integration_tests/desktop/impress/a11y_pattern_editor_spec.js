/* global describe before it cy require */

var helper = require('../../common/helper');

describe(['tagdesktop'], 'Impress Pattern Editor accessibility', function () {
	before(function () {
		helper.setupAndLoadDocument('impress/help_dialog.odp');
	});

	it('moves active pixel with arrow keys and toggles with space', function () {
		cy.getFrameWindow().then(function (win) {
			win.app.map.sendUnoCommand('.uno:PageSetup');
		});

		cy.cGet('.jsdialog-container').should('be.visible');
		cy.cGet('.jsdialog-container .ui-tab').contains('Background').click();
		cy.cGet('.jsdialog-container button').contains(/Custom pattern|Pattern/).click();

		cy.cGet('#CTL_PIXEL-img').should('have.attr', 'role', 'application');
		cy.cGet('#CTL_PIXEL-img [role="checkbox"]').should('have.length', 64);
		cy.cGet('#CTL_PIXEL-img').should('have.attr', 'aria-activedescendant', 'CTL_PIXEL-pixel-0');
		cy.cGet('#patternpresetlist .ui-iconview-entry img').should('exist');
		cy.getFrameWindow().then(function (win) {
			helper.waitUntilLayoutingIsIdle(win);
		});

		cy.cGet('#CTL_PIXEL-img').focus();
		cy.cGet('#CTL_PIXEL-img').should('be.focused');
		cy.realPress('ArrowRight');
		cy.cGet('#CTL_PIXEL-img').should('have.attr', 'aria-activedescendant', 'CTL_PIXEL-pixel-1');
		cy.realPress('ArrowDown');
		cy.cGet('#CTL_PIXEL-img').should('have.attr', 'aria-activedescendant', 'CTL_PIXEL-pixel-9');

		cy.cGet('#CTL_PIXEL-pixel-9').invoke('attr', 'aria-checked').then(function (before) {
			var expected = before === 'true' ? 'false' : 'true';
			cy.realPress('Space');
			cy.cGet('#CTL_PIXEL-pixel-9').should('have.attr', 'aria-checked', expected);
		});

		cy.cGet('#patternpresetlist .ui-iconview-entry.selected').should('not.exist');
		cy.cGet('#CTL_PIXEL-img').closest('.jsdialog-container').find('#ok-button').click();
		cy.cGet('#CTL_PIXEL-img').should('not.exist');
		cy.cGet('#patternstyle').should('contain.text', 'Custom pattern');
	});
});
