/* global describe it cy beforeEach require expect */

var calcHelper = require('../../common/calc_helper');
var helper = require('../../common/helper');

describe(['tagdesktop', 'tagnextcloud', 'tagproxy'], 'Chart wizard chart type page', function() {
	beforeEach(function() {
		helper.setupAndLoadDocument('calc/chart_wizard.ods');
		cy.getFrameWindow().then(function(win) {
			this.win = win;
		}.bind(this));
	});

	// Reads the image sources of the subtype previews once each preview has its image and the
	// sources pass the given check, which is retried until it passes.
	function readSubtypeImages(win, check) {
		helper.processToIdle(win);
		helper.waitForOnDemandRenders(win);
		var images = [];
		return cy.cGet('#subtype_iconview .ui-iconview-entry img').should(function($images) {
			images = $images.toArray().map(function(image) { return image.getAttribute('src'); });
			expect(images).to.have.length.greaterThan(0);
			images.forEach(function(source) {
				expect(source).to.match(/^data:image\/png/);
			});
			check(images);
		}).then(function() {
			return images;
		});
	}

	it('Subtype previews follow the chart type', function() {
		calcHelper.clickOnFirstCell();

		cy.getFrameWindow().then(function(win) {
			win.app.map.sendUnoCommand('.uno:InsertObjectChart');
		});
		cy.cGet('#subtype_iconview').should('be.visible');

		cy.cGet('#charttype .ui-treeview-entry.selected').should('contain.text', 'Column');
		readSubtypeImages(this.win, function() {}).then(function(columnImages) {
			cy.cGet('#charttype').contains('.ui-treeview-entry', 'Bar').click();
			cy.cGet('#charttype .ui-treeview-entry.selected').should('contain.text', 'Bar');

			// The bar subtypes have the same names as the column subtypes, and their
			// previews show bars instead of columns.
			readSubtypeImages(this.win, function(barImages) {
				expect(barImages).to.have.length(columnImages.length);
				barImages.forEach(function(source, index) {
					expect(source).to.not.equal(columnImages[index]);
				});
			});
		}.bind(this));
	});
});
