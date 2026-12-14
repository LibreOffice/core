/* global describe expect it cy beforeEach require */

const helper = require('../../common/helper');
const a11yHelper = require('../../common/a11y_helper');

// A dialog can give the first focus to its default button. The button then
// keeps the fill that marks it as the default, and the focus adds one ring
// around it that stands out from the dialog.
describe(['tagdesktop'], 'Focused default button of a dialog', function () {
	const modalId = 'default-button-focus';
	const buttonId = modalId + '-response-button';
	let win;

	beforeEach(function () {
		helper.setupAndLoadDocument('writer/focus.odt', false, false, undefined, 'vector=false');
		cy.getFrameWindow().then(function (frameWindow) { win = frameWindow; });
	});

	function openModal() {
		cy.then(function () {
			win.app.map.uiManager.showInfoModal(modalId, 'Title', 'Message', null, 'OK',
				null, false, buttonId);
		});
		cy.cGet('#' + buttonId).should('have.class', 'button-primary');
		cy.then(function () { return helper.processToIdle(win); });
	}

	function assertFocusedLook(theme) {
		cy.cGet('#' + buttonId).should(function ($button) {
			const button = $button[0];
			const style = win.getComputedStyle(button);
			const where = theme + ': ';

			expect(win.document.activeElement, where + 'the default button has the focus')
				.to.equal(button);
			expect(button.matches(':focus-visible'), where + 'the focus is visible').to.be.true;

			expect(style.backgroundColor, where + 'the fill is opaque')
				.to.match(/^rgb\(/);
			expect(style.backgroundColor, where + 'the fill has the colour of the border')
				.to.equal(style.borderTopColor);

			// The width and colour of the ring come from the theme, which a branding can
			// change, so any solid ring that stands out 3:1 counts.
			expect(style.outlineStyle, where + 'one solid ring').to.equal('solid');
			expect(parseFloat(style.outlineWidth), where + 'the ring has a width')
				.to.be.at.least(1);

			const seat = a11yHelper.effectiveBackground(win, button.parentElement);
			expect(a11yHelper.contrastRatio(style.outlineColor, seat),
				where + style.outlineColor + ' on ' + seat).to.be.at.least(3);
		});
	}

	it('keeps its fill and gets one ring', function () {
		openModal();
		assertFocusedLook('light');
	});

	it('keeps its fill and gets one ring in dark mode', function () {
		cy.then(function () { win.app.map.uiManager.toggleDarkMode(); });
		cy.cframe().find('html').should('have.attr', 'data-theme', 'dark');
		cy.then(function () { return helper.processToIdle(win); });

		openModal();
		assertFocusedLook('dark');
	});
});
