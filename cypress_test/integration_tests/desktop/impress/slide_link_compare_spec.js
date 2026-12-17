/* -*- js-indent-level: 8 -*- */
/* global describe it cy require beforeEach expect */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');
var slideLinkHelper = require('../../common/slide_link_helper');

describe(['tagdesktop'], 'Compare linked slides with their source before an update', function() {

	// The document holds six slides. Slides 2 to 5 are a copy of the whole of "Q3 deck.odp",
	// linked to it as one presentation over three sections. The source the server reads under
	// that name is a later state of the deck: "Intro" and "OpenOne" hold revised text, "OpenTwo"
	// and "CloseOne" are gone, and a section "Wrap-up" of two slides is new. The link is outdated,
	// because the source reports another time than the link stores.
	//
	// In slide-link-compare.odp slide 3, "OpenOne", and slide 5, "CloseOne", are marked as
	// edited here. The links record no content hash, so the update reads slide 3 again, and the
	// source no longer holds a slide for slide 5. In slide-link-presentation.odp no slide is
	// marked.
	var presentationId = '{30000000-0000-4000-8000-000000000001}';
	var sourceName = 'Q3 deck.odp';
	var sourceTime = '2026-11-23T09:00:00Z';
	var slideNames = ['Cover', 'Intro', 'OpenOne', 'OpenTwo', 'CloseOne', 'Last'];

	function load(document) {
		var sourcePath = slideLinkHelper.setupSource('impress/slide-link-compare-source.odp');
		helper.setupAndLoadDocument(document, false, false, undefined, 'vector=false');
		desktopHelper.switchUIToNotebookbar();
		cy.getFrameWindow().then(function(win) {
			this.win = win;
		}.bind(this));
		slideLinkHelper.addSource(sourcePath, sourceName, sourceTime);
		// The link can be updated once the server has read the source for this view.
		cy.getFrameWindow().should(function(win) {
			var links = win.app.map.slideLinks;
			expect(links.getPresentations().map(function(link) { return link.id; }))
				.to.deep.equal([presentationId]);
			expect(links.isOutdated(presentationId), 'the link is outdated').to.equal(true);
			expect(links.isUpdatable(presentationId), 'the source can be read').to.equal(true);
			expect(namesOfSlides(win)).to.deep.equal(slideNames);
		});
		cy.cGet('.slide-presentation-header').should('have.length', 1);
	}

	function namesOfSlides(win) {
		return win.app.impress.partList.map(function(part) { return part.name; });
	}

	// Starts the update of the linked presentation from the menu of its header.
	function updatePresentation(win) {
		helper.processToIdle(win);
		slideLinkHelper.clickPresentationMenuItem('Update Presentation');
	}

	// The conflict warning, once the server has compared the edited slides with the source.
	function conflictWarning() {
		return cy.cGet('#modal-dialog-slidelink-conflict');
	}

	function openCompareMode(win) {
		updatePresentation(win);
		conflictWarning().find('#response-compare-button').click();
		cy.cGet('#slide-link-compare').should('be.visible');
		conflictWarning().should('not.exist');
	}

	// The document is as it was loaded: no slide was replaced and the link is still outdated.
	function assertNothingUpdated() {
		cy.getFrameWindow().should(function(win) {
			expect(namesOfSlides(win)).to.deep.equal(slideNames);
			expect(win.app.map.slideLinks.isOutdated(presentationId)).to.equal(true);
		});
	}

	// The linked slides were replaced by the slides the source holds now: its two new slides
	// stand in a section of their own, and the link is up to date.
	function assertUpdated(win) {
		expect(namesOfSlides(win).slice(3)).to.deep.equal(['WrapOne', 'WrapTwo', 'Last']);
		expect(win.app.impress.partList).to.have.length(6);
		expect(win.app.impress.sections.map(function(section) { return section.name; }))
			.to.deep.equal(['Q3 deck.odp', 'Kickoff', 'Wrap-up', 'Afterword']);
	}

	function status() {
		return cy.cGet('#slide-link-compare .slide-link-compare-status');
	}

	describe('with no slide edited here', function() {
		beforeEach(function() {
			load.call(this, 'impress/slide-link-presentation.odp');
		});

		it('asks a plain confirmation and then updates the slides', function() {
			updatePresentation(this.win);

			cy.cGet('#modal-dialog-slidelink-update').should('be.visible');
			cy.cGet('#modal-dialog-slidelink-update')
				.should('not.contain.text', 'will be lost');
			conflictWarning().should('not.exist');
			cy.cGet('#modal-dialog-slidelink-update #response-ok-button').click();

			// The four slides of the source stand where the four linked slides stood.
			cy.getFrameWindow().should(function(win) {
				assertUpdated(win);
				expect(win.app.map.slideLinks.isOutdated(presentationId)).to.equal(false);
			});
			cy.cGet('#slide-link-compare').should('not.exist');
		});
	});

	describe('with slides edited here', function() {
		beforeEach(function() {
			load.call(this, 'impress/slide-link-compare.odp');
		});

		it('warns of the changes an update would replace and leaves them on Cancel', function() {
			updatePresentation(this.win);

			conflictWarning().should('be.visible');
			conflictWarning().should('contain.text',
				'Slide 3 was changed in this presentation and differs from Q3 deck.odp.');
			conflictWarning().should('contain.text', 'Slide 5 was changed in this presentation');
			conflictWarning().find('#response-compare-button').should('be.visible');
			conflictWarning().find('#response-ok-button').should('be.visible');
			// Enter and Escape both leave the slides as they are.
			conflictWarning().find('#response-cancel-button').should('be.focused');

			conflictWarning().find('#response-cancel-button').click();
			conflictWarning().should('not.exist');
			helper.processToIdle(this.win);
			assertNothingUpdated();
			cy.cGet('#slide-link-compare').should('not.exist');
		});

		it('shows each changed slide beside its source slide and takes a decision for each', function() {
			openCompareMode(this.win);

			// The mode covers the document area, and the rest of the page takes no input.
			cy.cGet('#slide-link-compare').should('have.attr', 'aria-modal', 'true');
			['#document-container', '.main-nav', '#toolbar-down'].forEach(function(selector) {
				cy.cGet(selector).should(function(elements) {
					expect(elements[0].closest('[inert]'), selector + ' is inert').to.not.equal(null);
				});
			});
			cy.cGet('#slide-link-compare .slide-link-compare-badge').should('be.visible');

			// The rail has one entry per slide, and the two conflicts can be chosen.
			cy.cGet('#slide-link-compare .slide-link-compare-rail li').should('have.length', 6);
			cy.cGet('#slide-link-compare .slide-link-compare-rail-conflict').should('have.length', 2);
			cy.cGet('#slide-link-compare .slide-link-compare-rail-conflict[aria-current]')
				.should('have.text', '3').and('be.focused');
			cy.cGet('#slide-link-compare .slide-link-compare-source')
				.should('have.text', 'Q3 deck.odp');
			cy.cGet('#slide-link-compare .slide-link-compare-slide.source .slide-link-compare-caption')
				.should('have.text', 'Source: Q3 deck.odp');
			cy.cGet('#slide-link-compare .slide-link-compare-position')
				.should('have.text', 'Change 1 of 2');

			// Both pictures arrive: the slide as the source holds it and the slide of this deck.
			['source', 'deck'].forEach(function(side) {
				cy.cGet('#slide-link-compare .slide-link-compare-slide.' + side + ' img')
					.should('be.visible')
					.and(function(images) {
						expect(images[0].naturalWidth, side + ' picture').to.be.greaterThan(0);
					});
			});

			// Nothing is decided, so Apply is not available yet.
			cy.cGet('#slide-link-compare .slide-link-compare-apply')
				.should('have.attr', 'aria-disabled', 'true');

			// A decision is staged and the mode goes on to the next conflict.
			cy.cGet('#slide-link-compare .slide-link-compare-keep').click();
			cy.cGet('#slide-link-compare .slide-link-compare-rail-conflict[aria-current]')
				.should('have.text', '5');
			cy.cGet('#slide-link-compare .slide-link-compare-position')
				.should('have.text', 'Change 2 of 2');
			status().should('contain.text', '1 decided, 1 left.');

			// Page Up goes back to the first conflict, which shows its decision.
			cy.realPress('PageUp');
			cy.cGet('#slide-link-compare .slide-link-compare-rail-conflict[aria-current]')
				.should('have.text', '3');
			cy.cGet('#slide-link-compare .slide-link-compare-keep')
				.should('have.attr', 'aria-pressed', 'true');
			cy.cGet('#slide-link-compare .slide-link-compare-update')
				.should('have.attr', 'aria-pressed', 'false');

			// Update all decides what is left, and Apply becomes available.
			cy.cGet('#slide-link-compare .slide-link-compare-update-all').click();
			status().should('contain.text', '2 decided, 0 left.');
			cy.cGet('#slide-link-compare .slide-link-compare-apply')
				.should('have.attr', 'aria-disabled', 'false');

			// The document did not change while the decisions were staged.
			assertNothingUpdated();
		});

		it('applies the decisions in one update and reports what happened', function() {
			openCompareMode(this.win);

			cy.cGet('#slide-link-compare .slide-link-compare-keep').click();
			cy.cGet('#slide-link-compare .slide-link-compare-rail-conflict[aria-current]')
				.should('have.text', '5');
			cy.cGet('#slide-link-compare .slide-link-compare-update').click();
			cy.cGet('#slide-link-compare .slide-link-compare-apply')
				.should('have.attr', 'aria-disabled', 'false').click();

			// The mode leaves, and one dialog tells what the update did.
			cy.cGet('#slide-link-compare').should('not.exist');
			cy.cGet('#modal-dialog-slidelink-applied').should('be.visible');
			cy.cGet('#modal-dialog-slidelink-applied')
				.should('contain.text', '3 slides updated from Q3 deck.odp.')
				.and('contain.text', '1 slide was removed.')
				.and('contain.text', 'Slide 3 was kept as it is here.');

			// Slide 3 is the slide of this deck still, and the others come from the source.
			cy.getFrameWindow().should(function(win) {
				assertUpdated(win);
				var links = win.app.map.slideLinks;
				expect(links.isOutdated(presentationId)).to.equal(false);
				var kept = links.getLink(win.app.impress.partList[2].part);
				expect(kept && kept.edited, 'slide 3 is still marked as edited').to.equal(true);
			});
			// The page takes input again.
			cy.cGet('#document-container').should(function(elements) {
				expect(elements[0].closest('[inert]')).to.equal(null);
			});

			// The link of the kept slide records its source slide as read, so a second update
			// asks the plain question, and warns of nothing until the source changes the slide.
			cy.cGet('#modal-dialog-slidelink-applied #slidelink-applied-response-button').click();
			cy.cGet('#modal-dialog-slidelink-applied').should('not.exist');
			updatePresentation(this.win);
			cy.cGet('#modal-dialog-slidelink-update').should('be.visible');
			conflictWarning().should('not.exist');
			cy.cGet('#modal-dialog-slidelink-update #response-cancel-button').click();
			cy.cGet('#modal-dialog-slidelink-update').should('not.exist');
		});

		it('asks before it leaves with a staged decision, and leaves the slides as they are', function() {
			openCompareMode(this.win);

			cy.cGet('#slide-link-compare .slide-link-compare-keep').click();
			status().should('contain.text', '1 decided, 1 left.');

			cy.realPress('Escape');
			cy.cGet('#modal-dialog-slidelink-compare-leave').should('be.visible')
				.and('contain.text', 'Leave without applying?');
			cy.cGet('#modal-dialog-slidelink-compare-leave #response-cancel-button').should('be.focused');

			// Stay goes back to the mode with the decision in place.
			cy.cGet('#modal-dialog-slidelink-compare-leave #response-cancel-button').click();
			cy.cGet('#modal-dialog-slidelink-compare-leave').should('not.exist');
			cy.cGet('#slide-link-compare').should('be.visible');
			status().should('contain.text', '1 decided, 1 left.');
			cy.cGet('#slide-link-compare').should(function(mode) {
				expect(mode[0].contains(mode[0].ownerDocument.activeElement),
					'the focus is inside the mode').to.equal(true);
			});

			cy.cGet('#slide-link-compare .slide-link-compare-exit').click();
			cy.cGet('#modal-dialog-slidelink-compare-leave #response-ok-button').click();
			cy.cGet('#slide-link-compare').should('not.exist');
			helper.processToIdle(this.win);
			assertNothingUpdated();
		});

		it('offers to remove a slide the source no longer holds', function() {
			openCompareMode(this.win);

			cy.cGet('#slide-link-compare .slide-link-compare-rail-conflict').eq(1).click();
			cy.cGet('#slide-link-compare .slide-link-compare-rail-conflict[aria-current]')
				.should('have.text', '5')
				.and('have.attr', 'aria-label', 'Slide 5, no longer in the source, not decided');

			// The source side has a note in place of a picture, and the first decision removes.
			cy.cGet('#slide-link-compare .slide-link-compare-slide.source img').should('not.be.visible');
			cy.cGet('#slide-link-compare .slide-link-compare-slide.source .slide-link-compare-note')
				.should('be.visible').and('contain.text', 'no longer holds this slide');
			cy.cGet('#slide-link-compare .slide-link-compare-slide.deck img').should('be.visible');
			cy.cGet('#slide-link-compare .slide-link-compare-update').should('have.text', 'Remove');

			cy.cGet('#slide-link-compare .slide-link-compare-update').click();
			cy.cGet('#slide-link-compare .slide-link-compare-rail-conflict[aria-current]')
				.should('have.text', '3');
			cy.cGet('#slide-link-compare .slide-link-compare-update').should('have.text', 'Update').click();
			cy.cGet('#slide-link-compare .slide-link-compare-apply')
				.should('have.attr', 'aria-disabled', 'false').click();

			cy.cGet('#modal-dialog-slidelink-applied').should('be.visible')
				.and('contain.text', '4 slides updated from Q3 deck.odp.')
				.and('contain.text', '1 slide was removed.');
			cy.getFrameWindow().should(function(win) {
				assertUpdated(win);
				var third = win.app.map.slideLinks.getLink(win.app.impress.partList[2].part);
				expect(third && third.edited, 'slide 3 came from the source').to.equal(false);
			});
		});
	});
});
