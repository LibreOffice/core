/* global describe it cy before require */

const helper = require('../../common/helper');
const desktopHelper = require('../../common/desktop_helper');

describe(['tagdesktop'], 'Sidebar accelerator info boxes', function () {
	let win;
	const sidebarJSON = [];

	before(function () {
		cy.viewport(1920, 1024);
		helper.setupAndLoadDocument('impress/sidebar.odp', false, false, undefined, 'vector=false');
		desktopHelper.switchUIToNotebookbar();

		cy.getFrameWindow().then(function (frameWindow) {
			win = frameWindow;
			win.app.map.on('sidebar', function (e) {
				sidebarJSON.push(e.data);
			});
		});

		// Reopen the deck so core describes the panel again, this time with a listener.
		cy.then(function () {
			win.app.map.sendUnoCommand('.uno:SidebarDeck.PropertyDeck');
			return helper.processToIdle(win);
		});

		cy.then(function () {
			win.app.map.sendUnoCommand('.uno:SidebarDeck.PropertyDeck');
			return helper.processToIdle(win);
		});


		cy.wrap(null, { timeout: 20000 }).should(function () {
			const combinations = win.app.UI.notebookbarAccessibility.definitions
				.sidebarCombinations[win.app.map.getDocType()] || {};
			const sidebar = win.document.getElementById('sidebar-dock-wrapper');

			// A deck shows part of what the module can carry.
			const present = Object.keys(combinations).filter(function (id) {
				return sidebar && sidebar.querySelector('[id="' + id + '"]');
			});
			if (present.length === 0)
				throw new Error('no widget of the map is in the sidebar yet');
		});

		cy.wrap(null, { timeout: 20000 }).should(function () {
			if (!win.app.UI.notebookbarAccessibility.initialized)
				throw new Error('accessibility not initialized yet');
		});

		cy.then(function () {
			return helper.processToIdle(win);
		});

		// The requested deck moves the focus to its first widget after a timer, and a focus change
		// removes the info boxes. So Alt comes after that move.
		cy.then(function () {
			return helper.waitForTimers(win, 'sidebarstealfocus');
		});

		cy.then(function () {
			return helper.waitUntilLayoutingIsIdle(win);
		});

		cy.then(function () {
			const a11y = win.app.UI.notebookbarAccessibility;
			a11y.mayShowAcceleratorInfoBoxes = true;
			a11y.onDocumentKeyUp({ keyCode: 18 });
		});
	});

	it('Slide panel widgets show a clash free accelerator combination', function () {
		const definitions = win.app.UI.notebookbarAccessibility.definitions;
		const combinations = definitions.sidebarCombinations[win.app.map.getDocType()] || {};

		cy.wrap(Object.keys(combinations)).should('not.be.empty');

		cy.then(function () {
			const owners = [];
			function findOwners(node, panel) {
				if (!node) return;
				const owner = node.type === 'panel' ? node : panel;
				if (owner && node.type === 'listbox' && combinations[node.id + '-input'] !== undefined)
					owners.push(owner);
				(node.children || []).forEach(function (child) { findOwners(child, owner); });
			}
			sidebarJSON.forEach(function (payload) { findOwners(payload, null); });

			const listboxes = [];
			function collect(node) {
				if (!node) return;
				if (node.type === 'listbox') listboxes.push(node.id + '-input');
				(node.children || []).forEach(collect);
			}
			owners.forEach(collect);

			return listboxes.filter(function (id, at) { return listboxes.indexOf(id) === at; });
		}).should('not.be.empty').each(function (id) {
			cy.cGet('#sidebar-dock-wrapper #' + id).then(function ($widget) {
				if (!$widget.is(':visible')) {
					cy.wrap($widget).should('not.have.attr', 'accesskey');
					return;
				}

				cy.wrap(combinations).should('have.property', id);
				cy.wrap($widget).should('have.attr', 'accesskey', combinations[id]);
			});
		});

		cy.then(function () {
			const shown = Array.from(
				win.document.querySelectorAll('.accessibility-info-box')
			).map(function (box) { return box.textContent; });

			const sidebar = win.document.getElementById('sidebar-dock-wrapper');
			const onScreen = Object.keys(combinations)
				.filter(function (id) { return sidebar.querySelector('[id="' + id + '"]'); })
				.map(function (id) { return combinations[id]; });

			cy.wrap(shown).should('include.members', onScreen);

			const defs = definitions.getDefinitions();
			const seen = {};
			const clashes = [];

			Object.keys(defs).forEach(function (id) {
				const combination = defs[id].combination;
				if (!combination) return;
				if (seen[combination]) clashes.push(combination + ': ' + seen[combination] + ' vs ' + id);
				else seen[combination] = id;
			});

			cy.wrap(clashes).should('be.empty');
		});
	});
});
