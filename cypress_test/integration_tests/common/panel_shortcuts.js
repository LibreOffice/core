/* global describe it cy beforeEach expect require Cypress module */

var helper = require('./helper');
var desktopHelper = require('./desktop_helper');

// The navigator and the sidebar take the keyboard focus when they open. Their shortcuts still
// work from there: pressed twice with nothing in between, a shortcut brings the panel back to
// where it was, and a panel that closes gives the focus back to the document.

// Press a shortcut with real key events, so that it goes to the element that has the focus, as a
// key the user presses does. Then wait until the panel it shows or hides has taken the focus, or
// given it back to the document.
function pressShortcut(win, keys) {
	cy.realPress(keys);
	helper.processToIdle(win);
	helper.waitForTimers(win, 'navigatorstealfocus');
	helper.waitForTimers(win, 'sidebarstealfocus');
	helper.waitUntilLayoutingIsIdle(win);
}

// An element that does not exist counts as hidden.
function assertShown(selector, shown) {
	cy.cGet().should(function(doc) {
		var element = doc.querySelector(selector);
		var visible = !!element && Cypress.dom.isVisible(element);
		expect(visible, selector + ' shown').to.equal(shown);
	});
}

function assertFocusInside(selector) {
	cy.cGet().should(function(doc) {
		var element = doc.querySelector(selector);
		expect(!!element && element.contains(doc.activeElement), 'focus inside ' + selector)
			.to.equal(true);
	});
}

function assertFocusInDocument() {
	helper.assertFocus('className', 'clipboard');
}

// What the navigation panel shows: 'hidden', or the id of the selected tab. A panel without tabs
// shows the navigator.
function panelView(doc) {
	var panel = doc.querySelector('#navigation-sidebar');
	if (!panel || !Cypress.dom.isVisible(panel))
		return 'hidden';
	var selected = panel.querySelector('.navigation-tabs .tab.selected');
	return selected ? selected.id : 'tab-navigator';
}

function assertPanelView(view) {
	cy.cGet().should(function(doc) {
		expect(panelView(doc), 'navigation panel view').to.equal(view);
	});
}

// Whether the navigation panel shows when this document type loads next.
function assertPanelPreferred(win, preferred) {
	cy.wrap(win).should(function(win) {
		expect(win.app.map.uiManager.isNavigatorPreferred(), 'navigation panel preferred')
			.to.equal(preferred);
	});
}

// Whether the sidebar dock shows the Transitions deck.
function assertTransitionsDeckShown(win, shown) {
	cy.wrap(win).should(function(win) {
		expect(win.app.map.sidebarFromNotebookbar.isShowingDeck('transitions'),
			'Transitions deck shown').to.equal(shown);
	});
}

// navigatorKeys: the shortcut of the navigator in this app, as cy.realPress takes it.
// options.slideTabs: whether the navigation panel has the Slides and Outline tabs.
// options.transitionsDeck: whether the app has the Transitions deck.
function describePanelShortcuts(app, documentPath, navigatorKeys, options) {
	var slideTabs = !!(options && options.slideTabs);
	var transitionsDeck = !!(options && options.transitionsDeck);

	describe(['tagdesktop'], app + ' panel shortcuts', function() {

		beforeEach(function() {
			helper.setupAndLoadDocument(documentPath, false, false, undefined, 'vector=false');
			cy.getFrameWindow().then(function(win) {
				this.win = win;
				return helper.processToIdle(win);
			}.bind(this));
		});

		// The panel is hidden in Writer and Calc, and shows the Slides tab in Impress and Draw.
		it(navigatorKeys.join('+') + ' shows and hides the navigation panel', function() {
			assertFocusInDocument();
			cy.cGet().then(function(doc) {
				cy.wrap(panelView(doc)).as('viewBefore');
			});

			cy.get('@viewBefore').then(function(viewBefore) {
				pressShortcut(this.win, navigatorKeys);
				if (viewBefore === 'hidden') {
					assertPanelView('tab-navigator');
					assertShown('#NavigatorPanel', true);
					assertFocusInside('#navigation-sidebar');
				} else {
					assertPanelView('hidden');
					assertFocusInDocument();
					if (slideTabs)
						assertPanelPreferred(this.win, false);
				}

				pressShortcut(this.win, navigatorKeys);
				assertPanelView(viewBefore);
				if (viewBefore === 'hidden') {
					assertFocusInDocument();
				} else {
					assertFocusInside('#navigation-sidebar');
					if (slideTabs)
						assertPanelPreferred(this.win, true);
				}
			}.bind(this));
		});

		if (slideTabs) {
			it(navigatorKeys.join('+') + ' on the Outline tab hides the panel and shows the Outline again', function() {
				cy.cGet('#tab-navigator').click();
				helper.processToIdle(this.win);
				helper.waitForTimers(this.win, 'navigatorstealfocus');
				helper.waitUntilLayoutingIsIdle(this.win);
				assertShown('#NavigatorPanel', true);
				assertPanelView('tab-navigator');

				pressShortcut(this.win, navigatorKeys);
				assertPanelView('hidden');
				assertFocusInDocument();

				pressShortcut(this.win, navigatorKeys);
				assertShown('#NavigatorPanel', true);
				assertPanelView('tab-navigator');
				assertFocusInside('#NavigatorPanel');
			});
		}

		it('Ctrl+F5 hides the sidebar and shows it again', function() {
			assertShown('#sidebar-dock-wrapper', true);
			assertFocusInDocument();

			pressShortcut(this.win, ['Control', 'F5']);
			assertShown('#sidebar-dock-wrapper', false);
			assertFocusInDocument();

			pressShortcut(this.win, ['Control', 'F5']);
			assertShown('#sidebar-dock-wrapper', true);
			assertFocusInside('#sidebar-dock-wrapper');

			// The sidebar has the focus now, and the same shortcut hides it from there.
			pressShortcut(this.win, ['Control', 'F5']);
			assertShown('#sidebar-dock-wrapper', false);
			assertFocusInDocument();
		});

		if (transitionsDeck) {
			it('Ctrl+F5 hides the Transitions deck and shows it again', function() {
				desktopHelper.switchUIToCompact();
				helper.processToIdle(this.win);
				cy.cGet('#menu-view').click();
				cy.cGet('#menu-transitiondeck').click();
				helper.processToIdle(this.win);
				helper.waitUntilLayoutingIsIdle(this.win);
				assertTransitionsDeckShown(this.win, true);

				pressShortcut(this.win, ['Control', 'F5']);
				assertShown('#sidebar-dock-wrapper', false);
				assertTransitionsDeckShown(this.win, false);
				assertFocusInDocument();

				pressShortcut(this.win, ['Control', 'F5']);
				assertTransitionsDeckShown(this.win, true);
			});
		}
	});
}

module.exports.describePanelShortcuts = describePanelShortcuts;
