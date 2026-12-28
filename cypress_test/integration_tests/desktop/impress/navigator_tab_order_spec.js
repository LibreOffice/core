/* global describe expect it cy beforeEach require */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');

// The menubar is entered on its first menu.
describe(['tagdesktop'], 'Navigator and menubar tab order', function () {
	let win;

	function load(document) {
		helper.setupAndLoadDocument(document, false, false, undefined, 'vector=false');
		desktopHelper.switchUIToCompact();
		cy.cGet('#slide-sorter .preview-img').should('be.visible');
		cy.getFrameWindow().then(function (frameWindow) {
			win = frameWindow;
		});
		cy.then(function () { return helper.processToIdle(win); });
	}

	function assertFocused(selector) {
		cy.cGet(selector).should(function ($element) {
			const active = win.document.activeElement;
			expect(active === $element[0], selector + ' has the focus, which is on ' +
				active.tagName + '#' + active.id).to.equal(true);
		});
	}

	describe('Impress', function () {
		beforeEach(function () {
			load('impress/slide_navigation.odp');
		});

		it('has no stop on the menubar itself', function () {
			const firstMenu = '#main-menu > li:first-child > a';
			cy.cGet('#main-menu').should('have.attr', 'role', 'menubar');
			cy.cGet(firstMenu).focus();
			assertFocused(firstMenu);

			cy.realPress(['Shift', 'Tab']);
			cy.cGet('#main-menu').should(function ($menubar) {
				expect($menubar[0].contains(win.document.activeElement),
					'the focus is in the menubar').to.equal(false);
			});
		});

		it('closes a menu on Escape after a click between its entries', function () {
			const editMenu = '#menu-editmenu > ul';
			cy.cGet('#menu-editmenu > a').realClick();
			cy.cGet(editMenu).should('be.visible').then(function ($menu) {
				const menu = $menu[0].getBoundingClientRect();
				const separator = $menu.find('> li > a.separator:visible')[0].getBoundingClientRect();
				// The margin above the separator line belongs to no entry.
				const x = menu.width / 2;
				const y = separator.top - menu.top - 2;
				const target = win.document.elementFromPoint(menu.left + x, menu.top + y);
				expect(target.closest('a'), 'the entry under the click').to.equal(null);
				cy.wrap($menu).realClick({ x: x, y: y });
			});
			cy.cGet(editMenu).should('be.visible');

			cy.realPress('Escape');
			cy.cGet(editMenu).should('not.be.visible');
		});
	});
});
