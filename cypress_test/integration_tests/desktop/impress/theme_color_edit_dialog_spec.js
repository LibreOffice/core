/* global describe it cy beforeEach expect require */

const helper = require('../../common/helper');

function checkNamedByLabelAndValue(win, value) {
	cy.cGet('#buttonAccent1').should(function(buttons) {
		const button = buttons[0];
		const ids = button.getAttribute('aria-labelledby').split(' ');
		expect(ids).to.have.length(2);
		expect(ids[0]).to.equal('labelAccent1');

		const valueSpan = win.document.getElementById(ids[1]);
		expect(valueSpan, 'value span').to.not.equal(null);
		expect(button.contains(valueSpan), 'value span is inside the button').to.equal(true);
		expect(valueSpan.textContent).to.equal(value);
	});
}

describe(['tagdesktop'], 'Theme Color edit dialog.', function() {

	beforeEach(function() {
		helper.setupAndLoadDocument('impress/apply_paragraph_props_text.odp');
	});

	it('A color button is named by its label and its current value.', function() {
		cy.getFrameWindow().then(function(win) {
			cy.then(function() {
				win.app.map.sendUnoCommand('.uno:AddTheme');
			});
			cy.cGet('.ui-dialog[role="dialog"]').should('have.length', 1);
			cy.then(function() {
				return helper.processToIdle(win);
			});

			checkNamedByLabelAndValue(win, 'Black');

			cy.cGet('#buttonAccent1').click();
			cy.cGet('#colorwindow_iv_colors .ui-iconview-entry img[alt="Red"]').click();
			cy.cGet('#colorwindow_iv_colors').should('not.exist');
			cy.then(function() {
				return helper.processToIdle(win);
			});

			cy.cGet('#buttonAccent1').should('have.text', 'Red');
			checkNamedByLabelAndValue(win, 'Red');
		});
	});
});
