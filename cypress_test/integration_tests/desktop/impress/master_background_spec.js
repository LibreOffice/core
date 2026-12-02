/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');

// The document has three slides. The first uses the red master slide background, the second has
// its own light blue fill on the same master slide, the third uses the green master slide
// background.
describe(['tagdesktop'], 'Master slide background in the slide sidebar', function() {

	beforeEach(function() {
		helper.setupAndLoadDocument('impress/master_background.fodp', false, false, undefined, 'vector=false');
		cy.getFrameWindow().then(function(win) {
			this.win = win;
		}.bind(this));
	});

	function goToSlide(win, nSlide) {
		cy.cGet('#preview-img-part-' + nSlide).click();
		helper.processToIdle(win);
		cy.wrap(null).should(function() {
			expect(win.app.map.getCurrentPartNumber()).to.equal(nSlide);
		});
	}

	function selectedBackground() {
		return cy.cGet('#fillstyle select option:selected');
	}

	function masterBackgroundBox() {
		return cy.cGet('#displaymasterbackground-input');
	}

	function undo(win) {
		cy.then(function() {
			win.app.map.sendUnoCommand('.uno:Undo');
		});
		helper.processToIdle(win);
	}

	it('A slide that uses the master slide background shows the master slide color', function() {
		goToSlide(this.win, 0);

		masterBackgroundBox().should('be.checked');
		selectedBackground().should('have.text', 'Color');
		cy.cGet('#fillattr').should('contain.text', 'Red');
	});

	it('Master Background resets a slide with its own fill to the master slide background', function() {
		goToSlide(this.win, 1);
		masterBackgroundBox().should('not.be.checked');
		cy.cGet('#fillattr').should('contain.text', 'Light Blue 2');

		masterBackgroundBox().click();
		helper.processToIdle(this.win);

		masterBackgroundBox().should('be.checked');
		cy.cGet('#fillattr').should('contain.text', 'Red');

		// One undo step brings back the own fill of the slide.
		undo(this.win);
		masterBackgroundBox().should('not.be.checked');
		cy.cGet('#fillattr').should('contain.text', 'Light Blue 2');
		desktopHelper.getUndoCount(this.win).should('equal', 0);
	});

	it('None leaves the slide without a background and Master Background brings it back', function() {
		goToSlide(this.win, 0);
		masterBackgroundBox().should('be.checked');

		cy.cGet('#fillstyle select').select('None');
		helper.processToIdle(this.win);

		masterBackgroundBox().should('not.be.checked');
		selectedBackground().should('have.text', 'None');

		masterBackgroundBox().click();
		helper.processToIdle(this.win);

		masterBackgroundBox().should('be.checked');
		selectedBackground().should('have.text', 'Color');
		cy.cGet('#fillattr').should('contain.text', 'Red');
	});

	it('Selecting another background gives the slide its own fill', function() {
		goToSlide(this.win, 0);
		masterBackgroundBox().should('be.checked');

		cy.cGet('#fillstyle select').select('Gradient');
		helper.processToIdle(this.win);

		masterBackgroundBox().should('not.be.checked');
		selectedBackground().should('have.text', 'Gradient');
	});

	it('Each slide shows the background of its own master slide', function() {
		goToSlide(this.win, 0);
		cy.cGet('#fillattr').should('contain.text', 'Red');

		goToSlide(this.win, 2);
		masterBackgroundBox().should('be.checked');
		selectedBackground().should('have.text', 'Color');
		cy.cGet('#fillattr').should('contain.text', 'Green');

		goToSlide(this.win, 0);
		cy.cGet('#fillattr').should('contain.text', 'Red');
	});

	it('Master Background is disabled in the master view', function() {
		cy.cGet('#masterslidebutton').click();
		helper.processToIdle(this.win);

		cy.cGet('#closemasterslide').should('be.visible');
		masterBackgroundBox().should('be.disabled');
	});
});
