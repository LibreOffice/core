/* global describe it cy require beforeEach expect */

const helper = require('../../common/helper');
const desktopHelper = require('../../common/desktop_helper');

describe(['tagdesktop'], 'Special Characters search', { testIsolation: false }, function () {
	let win;

	desktopHelper.shareDocumentAcrossTests('writer/navigator.odt');

	beforeEach(function () {
		cy.getFrameWindow().then(function (w) {
			win = w;
		});
	});

	function dialogSize() {
		return cy.cGet('#SpecialCharactersDialog').then(function ($dialog) {
			const rect = $dialog[0].getBoundingClientRect();
			return { width: Math.round(rect.width), height: Math.round(rect.height) };
		});
	}

	it('The dialog keeps its size while the user searches for a character', function () {
		cy.then(function () {
			win.app.map.sendUnoCommand('.uno:InsertSymbol');
		});
		cy.cGet('#SpecialCharactersDialog #showcharset .ui-iconview-entry').should('exist');
		cy.then(function () {
			return helper.processToIdle(win);
		});

		let sizeBefore;
		dialogSize().then(function (size) {
			sizeBefore = size;
		});

		// Fewer characters have euro in their name than a row of the grid holds.
		cy.cGet('#SpecialCharactersDialog #search-input').type('euro');
		cy.cGet('#SpecialCharactersDialog #searchcharset .ui-iconview-entry').should('exist');
		cy.then(function () {
			return helper.processToIdle(win);
		});

		dialogSize().then(function (size) {
			expect(size, 'the size of the dialog with the search results').to.deep.equal(sizeBefore);
		});

		cy.cGet('#SpecialCharactersDialog #search-input').clear();
		cy.cGet('#SpecialCharactersDialog #showcharset').should('be.visible');
		cy.then(function () {
			return helper.processToIdle(win);
		});

		dialogSize().then(function (size) {
			expect(size, 'the size of the dialog after the search').to.deep.equal(sizeBefore);
		});
	});
});
