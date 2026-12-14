/* global describe it cy require expect beforeEach */

var helper = require('../../common/helper');
var mobileHelper = require('../../common/mobile_helper');

describe(['tagmobile', 'tagproxy'], 'Zoom.', function() {

	beforeEach(function() {
		helper.setupAndLoadDocument('impress/focus.odp');
		mobileHelper.enableEditingMobile();
		cy.getFrameWindow().then((win) => {
			this.win = win;
		});
	});

	it('Reset zoom refits the slide to the window.', function() {
		var that = this;
		var fittedZoom;

		// The slide opens at a zoom fitted to the window. On a phone that
		// fit lies below the default level, so the two can be told apart.
		cy.wrap(null).should(function() {
			var map = that.win.app.map;
			expect(map._zoom).to.be.lessThan(map.options.zoom);
			fittedZoom = map._zoom;
		});

		cy.then(function() {
			that.win.app.dispatcher.dispatch('zoomin');
		});

		cy.wrap(null).should(function() {
			expect(that.win.app.map._zoom).to.be.greaterThan(fittedZoom);
		});

		// The reset returns to the zoom the slide opened at.
		cy.then(function() {
			that.win.app.dispatcher.dispatch('zoomreset');
		});

		cy.wrap(null).should(function() {
			expect(that.win.app.map._zoom).to.equal(fittedZoom);
		});
	});
});
