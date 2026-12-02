/* global describe it cy require beforeEach expect */

var helper = require('../../common/helper');
var impressHelper = require('../../common/impress_helper');

describe(['tagdesktop', 'tagnextcloud', 'tagproxy'], 'Slide transition sound', function() {
	beforeEach(function() {
		helper.setupAndLoadDocument('impress/transition_sound.pptx');
		cy.getFrameWindow().then((win) => {
			this.win = win;
		});
		cy.cGet('.notebookbar #Slideshow-tab-label').click();
		cy.cGet('.notebookbar #slide-presentation-button').click();
	});

	it('The sound of the second slide plays when the slide shows', function() {
		impressHelper.waitForSlideShowIdle(this.win);
		var played = [];
		cy.then(() => {
			cy.stub(this.win.HTMLMediaElement.prototype, 'play').callsFake(function() {
				played.push(this.src);
				return Promise.resolve();
			});
		});

		impressHelper.sendSlideShowKey(this.win, 'End');
		impressHelper.waitForSlideShowIdle(this.win);
		cy.wrap(this.win).its('app.map.slideShowPresenter._slideShowNavigator.currentSlideIndex')
			.should('equal', 1);

		// The sound is served from the document, so the browser can fetch it.
		cy.wrap(played).should((urls) => {
			expect(urls).to.have.length(1);
			expect(urls[0]).to.match(/\/cool\/media\?.*Tag=transitionsound/);
		}).then((urls) => {
			cy.request(urls[0]).its('headers.content-type').should('equal', 'audio/x-wav');
		});
	});
});
