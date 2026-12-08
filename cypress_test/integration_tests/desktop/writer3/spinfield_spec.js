/* global describe it cy require beforeEach expect */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');

describe(['tagdesktop'], 'Spinfield unit and button tests', function () {
	var win;

	beforeEach(function () {
		helper.setupAndLoadDocument('writer/help_dialog.odt', false, false, undefined, 'vector=false');
		cy.getFrameWindow().then(function (w) {
			win = w;
		});
	});

	function getUnit(val, decimal) {
		var pattern = new RegExp('[\\d\\-\\' + decimal + ']', 'g');
		return val.replace(pattern, '').trim();
	}

	function openDialogAndSwitchToBorder() {
		// The Character dialog has more than four tabs, so its tabs render as a
		// vertical rail and the dialog is taller than the default test height.
		// Give it enough room to show without an inner scrollbar, so the border
		// spacing fields stay in view after switching to the Border tab.
		cy.viewport(2000, 800);

		cy.then(function () {
			win.app.map.sendUnoCommand('.uno:FontDialog');
		});

		cy.cGet('.ui-dialog[role="dialog"]').should('have.length', 1);
		cy.then(function () {
			return helper.processToIdle(win);
		});

		cy.cGet('button#borders.ui-tab').click();

		cy.then(function () {
			return helper.processToIdle(win);
		});

		cy.cGet('#leftmf-input').should('be.visible');
	}

	function parseLocaleNumber(val, decimal) {
		if (decimal !== '.')
			val = val.replace(decimal, '.');
		return parseFloat(val);
	}

	function testUnitPersistence(decimal, expectedUnit) {
		openDialogAndSwitchToBorder();

		// Unit is correct and persists after clicking up button
		cy.cGet('#leftmf-input').invoke('val').then(function (initialVal) {
			var initialUnit = getUnit(initialVal, decimal);
			expect(initialUnit).to.equal(expectedUnit);

			cy.cGet('#leftmf .spinfieldbutton-up').click();

			cy.cGet('#leftmf-input').should('be.visible');
			cy.cGet('#leftmf-input').should(function ($el) {
				expect(getUnit($el.val(), decimal)).to.equal(expectedUnit);
			});
		});

		// Unit persists after arrow key change
		cy.cGet('#leftmf-input').invoke('val').then(function () {
			cy.cGet('#leftmf-input').focus();
			cy.cGet('#leftmf-input').type('{uparrow}');

			cy.cGet('#leftmf-input').should('be.visible');
			cy.cGet('#leftmf-input').should(function ($el) {
				expect(getUnit($el.val(), decimal)).to.equal(expectedUnit);
			});
		});

		// The arrow key above sends the new value to core, and core answers with the
		// formatted value. Wait for that round trip to settle, so the answer does not
		// land in the field on top of the text typed below.
		cy.then(function () {
			return helper.processToIdle(win);
		});

		// Typing a value with the locale's decimal separator is accepted
		cy.cGet('#leftmf-input').focus();
		cy.cGet('#leftmf-input').clear();
		cy.cGet('#leftmf-input').type('0' + decimal + '5');
		cy.cGet('#leftmf-input').should(function ($el) {
			expect(parseLocaleNumber($el.val(), decimal)).to.equal(0.5);
		});
	}

	it('Unit persists after button click and arrow key', function () {
		testUnitPersistence('.', '\u2033');
	});

	it('Unit persists with German locale', function () {
		helper.setupAndLoadDocument('writer/help_dialog.odt', false, false, 'de-DE', 'vector=false');
		cy.getFrameWindow().then(function (w) {
			win = w;
		});

		testUnitPersistence(',', 'cm');
	});

	it('Kerning spinfield is labelled by Custom Value label', function () {
		desktopHelper.switchUIToNotebookbar();
		cy.cGet('#sidebar-dock-wrapper').should('be.visible');

		// Click the dropdown arrow on the Spacing toolbar button
		// in the sidebar to open the TextCharacterSpacingControl popover
		cy.cGet('#sidebar-dock-wrapper .unoSpacing .arrowbackground').click();

		cy.cGet('.jsdialog-window.modalpopup').should('exist');
		cy.then(function () {
			return helper.processToIdle(win);
		});

		// The kerning spinfield should be labeled by a <label> element
		// with text "Custom Value", not have a stale aria-label
		// containing the current numeric value.
		cy.cGet('label[for="kerning-input"]').should('exist')
			.should('contain.text', 'Custom Value');
		cy.cGet('#kerning-input').should('not.have.attr', 'aria-label');

		// Change the value and verify the label still says "Custom Value"
		// and no aria-label with the old value reappears.
		cy.cGet('#kerning-input').clear().type('1.5');
		cy.cGet('#kerning-input').should('not.have.attr', 'aria-label');
		cy.cGet('label[for="kerning-input"]').should('contain.text', 'Custom Value');
	});

	it('Buttons enabled after re-enabling spinfield in columns dialog', function () {
		cy.then(function () {
			win.app.map.sendUnoCommand('.uno:FormatColumns');
		});

		cy.cGet('.ui-dialog[role="dialog"]').should('have.length', 1);
		cy.then(function () {
			return helper.processToIdle(win);
		});

		// Set columns to 2
		cy.cGet('#colsnf-input').should('be.visible');
		cy.cGet('#colsnf .spinfieldbutton-up').click();
		cy.then(function () {
			return helper.processToIdle(win);
		});

		// Select a separator line style via the menubutton popup
		cy.cGet('#linestylelb').should('be.visible');
		cy.cGet('#linestylelb').click();
		cy.then(function () {
			return helper.processToIdle(win);
		});

		cy.cGet('#iconview_lines .ui-iconview-entry').first().click();
		cy.then(function () {
			return helper.processToIdle(win);
		});

		// The line width spinfield and its buttons should be enabled
		cy.cGet('#linewidthmf-input').should('be.visible');
		cy.cGet('#linewidthmf-input').should('not.have.attr', 'disabled');
		cy.cGet('#linewidthmf .spinfieldbutton-up').should('not.have.attr', 'disabled');
		cy.cGet('#linewidthmf .spinfieldbutton-down').should('not.have.attr', 'disabled');

		cy.cGet('#linewidthmf-input').invoke('val').then(function (initialVal) {
			var initialNum = parseFloat(initialVal);

			cy.cGet('#linewidthmf .spinfieldbutton-up').click();

			cy.cGet('#linewidthmf-input').should(function ($el) {
				var newNum = parseFloat($el.val());
				expect(newNum).to.be.greaterThan(initialNum);
			});
		});
	});
});
