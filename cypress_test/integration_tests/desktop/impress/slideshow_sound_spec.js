/* global describe it cy require beforeEach expect */

var helper = require('../../common/helper');
var impressHelper = require('../../common/impress_helper');
var desktopHelper = require('../../common/desktop_helper');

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

describe(['tagdesktop', 'tagnextcloud', 'tagproxy'], 'Slide transition sound in the sidebar', function() {
	beforeEach(function() {
		helper.setupAndLoadDocument('impress/transition_sound.pptx');
		desktopHelper.switchUIToCompact();
		cy.getFrameWindow().then((win) => {
			this.win = win;
			helper.processToIdle(win);
		});
		desktopHelper.hideSidebarImpress();
		cy.cGet('#menu-view').click();
		cy.cGet('#menu-transitiondeck').click();
		cy.cGet('#transitions-panel').should('be.visible');
	});

	it('The sound inside the document can be chosen for a slide, with its loop', function() {
		// The first slide has no transition sound. The list offers the sound of the second slide,
		// and no sound from a file, which needs a file dialog.
		cy.cGet('#sound_list-input option').should(($options) => {
			expect($options.toArray().map((option) => option.textContent))
				.to.deep.equal(['No sound', 'Stop previous sound', 'audio2']);
		});
		cy.cGet('#sound_list-input option:selected').should('have.text', 'No sound');
		cy.cGet('#loop_sound-input').should('be.disabled');

		cy.cGet('#preview-img-part-1').click();
		cy.cGet('#sound_list-input option:selected').should('have.text', 'audio2');
		cy.cGet('#loop_sound-input').should('not.be.disabled').and('not.be.checked');
		cy.cGet('#loop_sound-input').check();
		helper.processToIdle(this.win);

		cy.cGet('#preview-img-part-0').click();
		cy.cGet('#sound_list-input').select('audio2');
		helper.processToIdle(this.win);

		// Both slides keep what was set.
		cy.cGet('#preview-img-part-1').click();
		cy.cGet('#sound_list-input option:selected').should('have.text', 'audio2');
		cy.cGet('#loop_sound-input').should('be.checked');
		cy.cGet('#preview-img-part-0').click();
		cy.cGet('#sound_list-input option:selected').should('have.text', 'audio2');
		cy.cGet('#loop_sound-input').should('not.be.checked');
	});
});
