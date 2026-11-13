/* global describe expect it cy before require */

const helper = require('../../common/helper');
const a11yHelper = require('../../common/a11y_helper');

// A disabled control has to look dimmer than the text of an enabled one, in
// the dark theme as much as in the light one. The controls are built with the
// classes the jsdialog builder gives them, so the check reads the rules the
// stylesheets apply to them.
describe(['tagdesktop'], 'Disabled controls', { testIsolation: false }, function () {
	let win;
	let fixture;

	before(function () {
		helper.setupAndLoadDocument('calc/cell_cursor.ods');

		cy.getFrameWindow().then(function (frameWindow) {
			win = frameWindow;

			fixture = win.document.createElement('div');
			fixture.className = 'jsdialog';
			fixture.style.backgroundColor = 'var(--color-main-background)';
			fixture.innerHTML =
				'<input type="checkbox" id="disabled-check" disabled>' +
				'<label for="disabled-check">Check box</label>' +
				'<input type="radio" id="disabled-radio" disabled>' +
				'<label for="disabled-radio">Radio button</label>' +
				'<button class="ui-pushbutton jsdialog" disabled>Button</button>' +
				'<div class="ui-treeview-entry disabled">Tree row</div>';
			win.document.body.appendChild(fixture);
		});
	});

	function assertDimmerThanText(theme) {
		const text = win.getComputedStyle(win.document.documentElement)
			.getPropertyValue('--color-main-text').trim();
		const probe = win.document.createElement('span');
		probe.style.color = text;
		fixture.appendChild(probe);
		const enabled = a11yHelper.relativeLuminance(
			a11yHelper.renderedTextColor(win, probe));
		const background = a11yHelper.relativeLuminance(
			a11yHelper.effectiveBackground(win, fixture));
		probe.remove();

		fixture.querySelectorAll('label, button, .ui-treeview-entry').forEach(function (control) {
			const colour = a11yHelper.renderedTextColor(win, control);
			const disabled = a11yHelper.relativeLuminance(colour);

			// Dimmer means closer to the background than the enabled text is.
			expect(Math.abs(disabled - background),
				theme + ': ' + control.textContent + ', ' + colour)
				.to.be.lessThan(Math.abs(enabled - background));
		});
	}

	it('are dimmer than enabled text in the light theme', function () {
		cy.cframe().find('html').should('not.have.attr', 'data-theme', 'dark');
		cy.then(function () { assertDimmerThanText('light'); });
	});

	it('and in the dark theme', function () {
		cy.then(function () { win.app.map.uiManager.toggleDarkMode(); });
		cy.cframe().find('html').should('have.attr', 'data-theme', 'dark');
		cy.then(function () { return helper.processToIdle(win); });

		cy.then(function () { assertDimmerThanText('dark'); });
	});
});
