/* -*- js-indent-level: 8 -*- */
/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');

// The room the horizontal ruler takes above the view of a vector slide. The slide holds one
// rectangle with a line of text.
describe(['tagdesktop'], 'Ruler spacer on a vector slide', function() {

	beforeEach(function() {
		cy.viewport(1920, 1080);
		var path = helper.setupDocument('impress/shape_text_click.fodp');
		helper.loadDocument(path, true, undefined, undefined, 'vector=true');
		cy.getFrameWindow().then(function(win) {
			this.win = win;
			// The usual load checks wait for tiles, which a vector view does not have.
			cy.wrap(null).should(function() {
				expect(win.app.impress.partList).to.have.length.greaterThan(0);
			});
			return helper.processToIdle(win);
		}.bind(this));
		desktopHelper.switchUIToNotebookbar();
		cy.cGet('#View-tab-label').click();
	});

	function section(win, name) {
		return win.app.sectionContainer.getSectionWithName(name);
	}

	// The top of the view of the slide on the canvas, in canvas pixels.
	function topOfTheView(win) {
		return section(win, win.app.CSections.Tiles.name).myTopLeft[1];
	}

	it('The view of the slide and the Edit Text button start under the ruler while it is shown.', function() {
		var win = this.win;

		cy.cGet('#showruler-input').should('not.be.checked');
		cy.wrap(null).should(function() {
			expect(section(win, win.app.CSections.RulerSpacer.name), 'the spacer').to.equal(null);
			expect(topOfTheView(win), 'the top of the view').to.equal(0);
		});

		cy.cGet('#showruler-input').check();
		cy.cGet('.cool-ruler').should('be.visible');
		cy.then(function() {
			return helper.processToIdle(win);
		});

		// The view starts where the room of the ruler ends.
		cy.wrap(null).should(function() {
			var spacer = section(win, win.app.CSections.RulerSpacer.name);
			expect(spacer, 'the spacer').to.not.equal(null);
			expect(spacer.size[1], 'the height of the spacer').to.be.greaterThan(0);
			expect(topOfTheView(win), 'the top of the view')
				.to.be.at.least(spacer.myTopLeft[1] + spacer.size[1]);
		});

		// The rectangle selected shows the Edit Text button under the ruler.
		helper.typeIntoDocument('{esc}');
		cy.realPress('Tab');
		cy.then(function() {
			return helper.processToIdle(win);
		});
		cy.cGet('.text-edit-section button').should('be.visible');
		cy.wrap(null).should(function() {
			var ruler = win.document.querySelector('.cool-ruler:not(.vruler)');
			var button = win.document.querySelector('.text-edit-section button');
			expect(button, 'the Edit Text button').to.not.equal(null);
			expect(button.getBoundingClientRect().top, 'the top of the button')
				.to.be.at.least(ruler.getBoundingClientRect().bottom);
		});

		// Without the ruler the view starts at the top of the canvas again. The selection
		// brought the tab of the shape forward, so the View tab is opened again.
		cy.cGet('#View-tab-label').click();
		cy.cGet('#showruler-input').should('be.visible').uncheck();
		cy.cGet('.cool-ruler').should('not.be.visible');
		cy.wrap(null).should(function() {
			expect(section(win, win.app.CSections.RulerSpacer.name), 'the spacer').to.equal(null);
			expect(topOfTheView(win), 'the top of the view').to.equal(0);
		});
	});
});
