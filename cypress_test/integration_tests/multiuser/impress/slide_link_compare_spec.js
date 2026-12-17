/* -*- js-indent-level: 8 -*- */
/* global describe it cy require beforeEach expect */

var helper = require('../../common/helper');
var slideLinkHelper = require('../../common/slide_link_helper');

describe(['tagmultiuser'], 'Compare linked slides while another user changes the document', function() {

	// The document and its source are those of the desktop spec of the same name: six slides,
	// slides 2 to 5 linked as one presentation to "Q3 deck.odp", which the server reads in a
	// later state. Slide 3 and slide 5 are marked as edited here, so both are conflicts.
	// The first user compares, and the second user changes the document meanwhile.
	var presentationId = '{30000000-0000-4000-8000-000000000001}';
	var sourceName = 'Q3 deck.odp';
	var win1, win2;

	beforeEach(function() {
		var sourcePath = slideLinkHelper.setupSource('impress/slide-link-compare-source.odp');
		helper.setupAndLoadDocument('impress/slide-link-compare.odp', true, false, undefined, 'vector=false');
		cy.getFrameWindow('#iframe1').then(function(win) { win1 = win; });
		cy.getFrameWindow('#iframe2').then(function(win) { win2 = win; });

		cy.cSetActiveFrame('#iframe2');
		waitForLinks('#iframe2');
		cy.cSetActiveFrame('#iframe1');
		slideLinkHelper.addSource(sourcePath, sourceName, '2026-11-23T09:00:00Z', '#iframe1');
		waitForLinks('#iframe1');
		cy.getFrameWindow('#iframe1').should(function(win) {
			var links = win.app.map.slideLinks;
			expect(links.isOutdated(presentationId), 'the link is outdated').to.equal(true);
			expect(links.isUpdatable(presentationId), 'the source can be read').to.equal(true);
		});

		// The first user starts the update and chooses to compare.
		cy.then(function() {
			return helper.processToIdle(win1);
		});
		slideLinkHelper.clickPresentationMenuItem('Update Presentation');
		cy.cGet('#modal-dialog-slidelink-conflict #response-compare-button').click();
		cy.cGet('#slide-link-compare').should('be.visible');
		cy.cGet('#slide-link-compare .slide-link-compare-rail-conflict').should('have.length', 2);
	});

	// The slide list and the link list arrive after the document is otherwise ready.
	function waitForLinks(frameSelector) {
		cy.getFrameWindow(frameSelector).should(function(win) {
			expect(win.app.impress.partList).to.have.length(6);
			expect(win.app.map.slideLinks.getPresentations()).to.have.length(1);
		});
		cy.cGet('.slide-presentation-header').should('have.length', 1);
	}

	// The rail entry of the conflict on the given slide. Each entry shows its slide number alone.
	function conflictOfSlide(slide) {
		return cy.cGet('#slide-link-compare .slide-link-compare-rail-conflict')
			.contains('button', new RegExp('^' + slide + '$'));
	}

	it('takes back the staged update of a slide the other user changes again', function() {
		// The first user stages an update of slide 3, and the mode goes on to slide 5.
		cy.cGet('#slide-link-compare .slide-link-compare-update').click();
		conflictOfSlide(3).should('have.attr', 'data-decision', 'update');
		conflictOfSlide(5).should('have.attr', 'aria-current', 'true');

		// The second user removes what slide 3 shows.
		cy.cSetActiveFrame('#iframe2');
		cy.then(function() {
			win2.app.map.setPart(2);
			return helper.processToIdle(win2);
		});
		cy.getFrameWindow('#iframe2').should(function(win) {
			expect(win.app.map._docLayer._selectedPart).to.equal(2);
		});
		// Going to the slide changed nothing, so the first user still has the update staged.
		cy.cSetActiveFrame('#iframe1');
		conflictOfSlide(3).should('have.attr', 'data-decision', 'update');
		cy.cSetActiveFrame('#iframe2');
		cy.then(function() {
			win2.app.map.sendUnoCommand('.uno:SelectAll');
			win2.app.map.sendUnoCommand('.uno:Delete');
			return helper.processToIdle(win2);
		});

		// The first user decided on content that is no longer there, so the decision is gone
		// and the mode says so. The slide is a conflict still.
		cy.cSetActiveFrame('#iframe1');
		conflictOfSlide(3).should('have.attr', 'data-decision', 'none');
		cy.cGet('#slide-link-compare .slide-link-compare-status')
			.should('contain.text', 'Slide 3 was changed again. Decide again.');
		cy.cGet('#slide-link-compare .slide-link-compare-rail-conflict').should('have.length', 2);
		cy.cGet('#slide-link-compare .slide-link-compare-apply')
			.should('have.attr', 'aria-disabled', 'true');
	});

	it('closes the mode when the other user takes the links off', function() {
		cy.cGet('#slide-link-compare .slide-link-compare-keep').click();
		conflictOfSlide(3).should('have.attr', 'data-decision', 'keep');

		// The second user unlinks the presentation with everything in it.
		cy.cSetActiveFrame('#iframe2');
		cy.then(function() {
			return helper.processToIdle(win2);
		});
		slideLinkHelper.clickPresentationMenuItem('Unlink Presentation & Contents');
		cy.getFrameWindow('#iframe2').should(function(win) {
			expect(win.app.map.slideLinks.hasLinks()).to.equal(false);
		});

		// No link is left to update, so the first user has nothing to compare. The mode
		// leaves, the page takes input again, and no slide was replaced.
		cy.cSetActiveFrame('#iframe1');
		cy.cGet('#slide-link-compare').should('not.exist');
		cy.cGet('#document-container').should(function(elements) {
			expect(elements[0].closest('[inert]')).to.equal(null);
		});
		cy.getFrameWindow('#iframe1').should(function(win) {
			expect(win.app.map.slideLinks.hasLinks()).to.equal(false);
			expect(win.app.impress.partList.map(function(part) { return part.name; }))
				.to.deep.equal(['Cover', 'Intro', 'OpenOne', 'OpenTwo', 'CloseOne', 'Last']);
		});
	});
});
