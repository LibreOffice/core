/* -*- js-indent-level: 8 -*- */
/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');
var impressHelper = require('../../common/impress_helper');

// The slide has one group with an entrance effect that plays when the slide starts. The group holds a red rectangle on the slide and
// an ellipse of the largest size a shape can have, far outside the slide, so the rectangle of the
// group reaches far outside the slide too.
describe(['tagdesktop'], 'Slideshow of a group that reaches far outside the slide', function() {
	var win;

	beforeEach(function() {
		helper.setupAndLoadDocument('impress/slideshow_offslide_shape.fodp', false, false, undefined,
			'vector=false');
		cy.getFrameWindow().then(function(w) {
			win = w;
		});
		cy.cGet('.notebookbar #Slideshow-tab-label').click();
		cy.cGet('.notebookbar #slide-presentation-button').click();
		cy.then(function() {
			impressHelper.waitForSlideShowIdle(win);
		});
	});

	it('Shows the group when its entrance effect plays', function() {
		cy.wrap(null).should(function() {
			var presenter = win.app.map.slideShowPresenter;
			expect(presenter._slideShowNavigator.currentSlideIndex).to.equal(0);
			var metaSlide = presenter._metaPresentation.getMetaSlideByIndex(0);
			var elements = Array.from(metaSlide.animationsHandler.getAnimatedElementMap().values());
			expect(elements, 'animated elements').to.have.length(1);

			var group = elements[0];
			expect(group.isValid(), 'the group has content').to.be.true;
			expect(group.getVisibility(), 'the group is visible').to.be.true;

			// The image of the group covers the slide and at most one slide size around it.
			expect(group.aBaseElement, 'the image of the group').to.exist;
			expect(group.aBaseElement.width).to.be.within(1, 3 * group.canvasWidth + 2);
			expect(group.aBaseElement.height).to.be.within(1, 3 * group.canvasHeight + 2);
		});
	});
});
