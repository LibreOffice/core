/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');

describe(['tagdesktop'], 'Compact view: the document button brings back a hidden menu bar', function() {

	beforeEach(function() {
		cy.viewport(1280, 800);
		helper.setupAndLoadDocument('writer/top_toolbar.odt', false, false, undefined, 'vector=false');
		desktopHelper.switchUIToCompact();
		cy.cGet('#toolbar-up').should('be.visible');
		cy.getFrameWindow().then(function(win) {
			this.win = win;
		});
	});

	function hideMenubarFromViewMenu(win) {
		cy.cGet('#menu-view').click();
		cy.cGet('#menu-togglemenubar').click();
		helper.processToIdle(win);
		cy.cGet('.main-nav').should('not.be.visible');
	}

	it('keeps the document button out of the overflow at a narrow width', function() {
		hideMenubarFromViewMenu(this.win);
		cy.viewport(640, 800);
		helper.processToIdle(this.win);

		cy.cGet('#toolbar-up .documentmenu').should('be.visible');
		cy.cGet('.hidden-overflow-container .documentmenu').should('not.exist');
	});

	it('brings the menu bar back with Enter, Enter and moves focus to File', function() {
		hideMenubarFromViewMenu(this.win);

		cy.cGet('#toolbar-up .documentmenu button').focus();
		cy.cGet('#toolbar-up .documentmenu button').should('have.focus');
		cy.realPress('Enter');
		cy.cGet('#documentmenu-entries [data-filter-text="show menu bar"]').should('have.focus');
		cy.realPress('Enter');
		helper.processToIdle(this.win);

		cy.cGet('.main-nav').should('be.visible');
		cy.cGet('#menu-file > a').should('have.focus');
	});

	it('keeps the menu at 240px and cuts a long file name in the middle', function() {
		var longName = 'Quarterly report for the Collabora Online product team with the full list of open items and decisions from 2026.odt';
		hideMenubarFromViewMenu(this.win);
		cy.cGet('#toolbar-up .documentmenu').click();
		cy.cGet('#documentmenu-content').invoke('outerWidth').should('be.gte', 240);
		cy.cGet('#documentmenu-dropdown').invoke('outerWidth').as('shortNameWidth');
		cy.realPress('Escape');
		cy.cGet('#documentmenu-dropdown').should('not.exist');

		cy.getFrameWindow().then(function(win) {
			win.app.map.wopi.BreadcrumbDocName = longName;
			win.app.map.topToolbar.updateDocumentFileMenu();
		});
		cy.cGet('#toolbar-up .documentmenu').click();
		cy.get('@shortNameWidth').then(function(shortNameWidth) {
			cy.cGet('#documentmenu-dropdown').invoke('outerWidth').should('equal', shortNameWidth);
		});

		cy.cGet('#documentmenu-header').should('have.attr', 'data-cooltip', longName);
		cy.cGet('#documentmenu-header-end').should('have.text', 'from 2026.odt');
		cy.cGet('#documentmenu-header-end').should(function($end) {
			expect($end[0].scrollWidth).to.be.at.most($end[0].clientWidth);
		});
		cy.cGet('#documentmenu-header-start').should(function($start) {
			expect($start[0].scrollWidth).to.be.greaterThan($start[0].clientWidth);
		});
	});

	it('limits the menu height to the window height minus 38px', function() {
		hideMenubarFromViewMenu(this.win);
		cy.cGet('#toolbar-up .documentmenu').click();

		cy.getFrameWindow().should(function(win) {
			var dropdown = win.document.getElementById('documentmenu-dropdown');
			expect(parseFloat(win.getComputedStyle(dropdown).maxHeight)).to.equal(win.innerHeight - 38);
			expect(win.getComputedStyle(win.document.getElementById('documentmenu-entries')).maxHeight).to.equal('none');
		});
	});

	function pressAltMF() {
		cy.getFrameWindow().then(function(win) {
			win.app.UI.compactViewAccessibility.onDocumentKeyDown({ key: 'Alt' });
			win.app.UI.compactViewAccessibility.onDocumentKeyUp({ key: 'Alt' });
		});
		cy.cGet('body').should('have.class', 'activate-info-boxes');
		cy.realPress('m');
		cy.realPress('f');
	}

	it('opens File in the menu bar with Alt M F after the menu bar came back', function() {
		hideMenubarFromViewMenu(this.win);
		pressAltMF();
		cy.cGet('#documentmenu-entries [data-filter-text="show menu bar"]').click();
		helper.processToIdle(this.win);
		cy.cGet('.main-nav').should('be.visible');

		pressAltMF();

		cy.cGet('#menu-file > ul').should('be.visible');
		cy.cGet('#documentmenu-dropdown').should('not.exist');
	});
});
