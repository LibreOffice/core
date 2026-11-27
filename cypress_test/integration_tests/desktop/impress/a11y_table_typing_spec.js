/* global describe it cy beforeEach expect require */

var helper = require('../../common/helper');
var impressHelper = require('../../common/impress_helper');

// With screen reading on, the document drops the characters typed on a slide
// until core says that text editing started. a11ykeyfilter=true keeps that
// filter on under Cypress, so the test types the way a user does.
describe(['tagdesktop'], 'Typing in a table with screen reading on', function() {

	beforeEach(function() {
		cy.viewport(1920, 1080);
		helper.setupAndLoadDocument('impress/table_operation.odp', false, false, undefined,
			'a11ykeyfilter=true&vector=false');

		cy.getFrameWindow().then(function(win) {
			this.win = win;
		}.bind(this));

		cy.then(function() {
			this.win.app.map.setAccessibilityState(true);
			return helper.processToIdle(this.win);
		}.bind(this));

		cy.getFrameWindow().should(function(win) {
			expect(win.app.map._textInput.hasAccessibilitySupport(),
				'the screen reading text input is in use').to.equal(true);
		});
	});

	it('text typed into a table cell lands in the cell', function() {
		impressHelper.selectTableInTheCenter(this.win);

		helper.typeIntoDocument('Hello');
		helper.processToIdle(this.win);

		// The readable content holds the paragraph of the cell as core sends it back,
		// which is what a screen reader reads.
		cy.cGet('#readable-content').should(function($span) {
			expect($span.text(), 'the paragraph of the cell').to.contain('Hello');
		});
	});
});
