/* -*- js-indent-level: 8 -*- */
/* global describe it cy require beforeEach expect */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');

describe(['tagdesktop', 'tagnextcloud', 'tagproxy'], 'Slide sections', function() {

	function assertSectionHeaders(names) {
		cy.cGet('.slide-section-header .slide-section-name').should('have.length', names.length);
		for (var i = 0; i < names.length; i++) {
			cy.cGet('.slide-section-header .slide-section-name').eq(i).should('have.text', names[i]);
		}
	}

	function rightClickSectionHeader(index) {
		cy.cGet('.slide-section-header').eq(index).rightclick();
	}

	function clickContextMenuItem(text) {
		cy.cGet('[id$="-dropdown"]:visible')
			.contains('.ui-combobox-entry', text).click();
	}

	function renameSection(sectionIndex, newName) {
		rightClickSectionHeader(sectionIndex);
		clickContextMenuItem('Rename Section');
		cy.cGet('#input-modal input').clear().type(newName);
		cy.cGet('#response-ok').click();
	}

	// Watches the slide sorter and records in win.slidesShownDeselected each slide in
	// start..end that the sorter shows selected and later shows unselected again. The
	// check runs at the end of each script run that changes the sorter, so it sees what
	// the user sees, not the steps inside one run. It also runs after each status message,
	// because the socket can hand several messages to the page in one run, and whether
	// two messages share a run depends on timing.
	function watchSlidesShownDeselected(win, start, end) {
		var docLayer = win.app.map._docLayer;
		var preview = docLayer._preview;
		var shownSelected = {};
		win.slidesShownDeselected = [];
		var check = function() {
			for (var i = start; i <= end; i++) {
				var classList = preview._previewTiles[i].classList;
				if (classList.contains('preview-img-selectedpart') ||
					classList.contains('preview-img-currentpart'))
					shownSelected[i] = true;
				else if (shownSelected[i]) {
					shownSelected[i] = false;
					win.slidesShownDeselected.push(i);
				}
			}
		};
		check();
		var onStatusMsg = docLayer._onStatusMsg;
		docLayer._onStatusMsg = function() {
			onStatusMsg.apply(this, arguments);
			check();
		};
		new win.MutationObserver(check).observe(win.document.getElementById('slide-sorter'),
			{ attributes: true, attributeFilter: ['class'], subtree: true });
	}

	function waitForSectionsLoaded() {
		cy.window().should(function(win) {
			var s = win['0'].app.impress.sections;
			expect(s).to.have.length(3);
			expect(s.map(function(x) { return x.startIndex; }))
				.to.deep.equal([0, 4, 11]);
			expect(win['0'].app.impress.partList).to.have.length(13);
		});
	}

	function assertSlidesSelected(start, end) {
		cy.window().should(function(win) {
			var impress = win['0'].app.impress;
			for (var i = start; i <= end; i++)
				expect(impress.isSlideSelected(i), 'slide ' + i).to.be.true;
		});
	}

	describe('PPTX format', function() {

		beforeEach(function() {
			this.newFilePath = helper.setupAndLoadDocument('impress/slide-section-test.pptx', false, false, undefined, 'vector=false');
			desktopHelper.switchUIToNotebookbar();
			cy.getFrameWindow().then((win) => {
				this.win = win;
			});
		});

		it('Open PPTX file with sections', function() {
			helper.processToIdle(this.win);

			assertSectionHeaders(['Section-1', 'Section-2', 'Section-3']);
		});

		it('Add section in PPTX', function() {
			helper.processToIdle(this.win);

			// Right-click on the last slide which is not a section start
			cy.cGet('.preview-img').last().rightclick();
			clickContextMenuItem('Add Section');
			helper.processToIdle(this.win);

			// Verify new section added with default name
			assertSectionHeaders(['Section-1', 'Section-2', 'Section-3', 'Untitled Section']);

			// Reload and verify persistence
			helper.processToIdle(this.win);
			helper.reloadDocument(this.newFilePath, 'vector=false');

			assertSectionHeaders(['Section-1', 'Section-2', 'Section-3', 'Untitled Section']);
		});

		it('A screen reader hears the name and first slide of an added section', function() {
			var win = this.win;
			cy.then(function() {
				win.app.map.setAccessibilityState(true);
				return helper.processToIdle(win);
			});
			cy.cGet('#a11y-jump-status').should('have.text', '');

			cy.cGet('.preview-img').last().rightclick();
			clickContextMenuItem('Add Section');

			// The message leaves the status again after a few seconds, so it is read as soon
			// as it arrives, without waiting for idle first.
			cy.cGet('#a11y-jump-status')
				.should('have.text', 'Added section Untitled Section, starting at slide 13');
		});

		it('Rename section in PPTX', function() {
			helper.processToIdle(this.win);

			// Rename the first section
			renameSection(0, 'Renamed Section');
			helper.processToIdle(this.win);

			assertSectionHeaders(['Renamed Section', 'Section-2', 'Section-3']);

			// Reload and verify persistence
			helper.processToIdle(this.win);
			helper.reloadDocument(this.newFilePath, 'vector=false');

			assertSectionHeaders(['Renamed Section', 'Section-2', 'Section-3']);
		});

		it('Move section up in PPTX', function() {
			helper.processToIdle(this.win);

			// Move second section up
			rightClickSectionHeader(1);
			clickContextMenuItem('Move Section Up');
			helper.processToIdle(this.win);

			// Verify Section-2 is now first, Section-1 is second
			assertSectionHeaders(['Section-2', 'Section-1', 'Section-3']);

			// Reload and verify persistence
			helper.processToIdle(this.win);
			helper.reloadDocument(this.newFilePath, 'vector=false');

			assertSectionHeaders(['Section-2', 'Section-1', 'Section-3']);
		});

		it('Move section down in PPTX', function() {
			helper.processToIdle(this.win);

			// Move first section down
			rightClickSectionHeader(0);
			clickContextMenuItem('Move Section Down');
			helper.processToIdle(this.win);

			// Verify Section-2 is now first, Section-1 is second
			assertSectionHeaders(['Section-2', 'Section-1', 'Section-3']);

			// Reload and verify persistence
			helper.processToIdle(this.win);
			helper.reloadDocument(this.newFilePath, 'vector=false');

			assertSectionHeaders(['Section-2', 'Section-1', 'Section-3']);
		});

		it('Duplicate Section adds a copy of the section and its slides below it', function() {
			helper.processToIdle(this.win);
			waitForSectionsLoaded();

			// Section-1 holds four slides.
			rightClickSectionHeader(0);
			clickContextMenuItem('Duplicate Section');
			helper.processToIdle(this.win);

			assertSectionHeaders(['Section-1', 'Section-1', 'Section-2', 'Section-3']);
			cy.window().should(function(win) {
				var impress = win['0'].app.impress;
				expect(impress.sections.map(function(section) { return section.startIndex; }))
					.to.deep.equal([0, 4, 8, 15]);
				expect(impress.partList).to.have.length(17);
				// The first slide of the copy is shown.
				expect(win['0'].app.map.getCurrentPartNumber()).to.equal(4);
			});

			// The copy and the original share their name, so they collapse and expand together.
			[true, false].forEach(function(collapsed) {
				cy.cGet('.slide-section-header').eq(1).find('.slide-section-toggle').click();
				[0, 3, 4, 7].forEach(function(part) {
					cy.cGet('#preview-frame-part-' + part)
						.should((collapsed ? '' : 'not.') + 'have.class', 'section-collapsed');
				});
				cy.cGet('#preview-frame-part-8').should('not.have.class', 'section-collapsed');
			});

			// Once every section is collapsed, the menu offers only to expand them.
			helper.processToIdle(this.win);
			rightClickSectionHeader(0);
			clickContextMenuItem('Collapse All Sections');
			helper.processToIdle(this.win);
			rightClickSectionHeader(0);
			cy.cGet('[id$="-dropdown"]:visible').should('contain', 'Expand All Sections');
			cy.cGet('[id$="-dropdown"]:visible').should('not.contain', 'Collapse All Sections');
		});

		it('Section slide selection', function() {
			helper.processToIdle(this.win);

			// 3 sections: Section-1 (slides 1-4), Section-2 (5-11), Section-3 (12-13).
			assertSectionHeaders(['Section-1', 'Section-2', 'Section-3']);

			// Wait until that the has the expected shape before clicking.
			// The section header DOM can be present while the sections array is
			// still being filled in from the late-arriving .uno:SlideSections state.
			cy.window().should((win) => {
				var sections = win['0'].app.impress.sections;
				expect(sections).to.have.length(3);
				expect(sections[0].startIndex).to.equal(0);
				expect(sections[1].startIndex).to.equal(4);
				expect(sections[2].startIndex).to.equal(11);
				expect(win['0'].app.impress.partList).to.have.length(13);
			});

			// Click the body of Section-2's header (anywhere that isn't the toggle).
			cy.cGet('.slide-section-header').eq(1)
				.find('.slide-section-name').click();
			helper.processToIdle(this.win);

			// Use should() so the assertion block retries.
			cy.window().should((win) => {
				var impress = win['0'].app.impress;
				// Slides in Section-2 (indices 4-10) should be selected.
				for (var i = 4; i <= 10; i++)
					expect(impress.isSlideSelected(i)).to.be.true;

				// Slides outside Section-2 should not be selected.
				[0, 1, 2, 3, 11, 12].forEach(function (i) {
					expect(impress.isSlideSelected(i)).to.be.false;
				});
			});
		});

		// Selecting a section header selects all its slides. Pressing Delete
		// must ask first, naming the section and its slide count, and must not
		// remove anything until the user confirms.
		it('Delete key on a selected section asks before removing its slides', function() {
			helper.processToIdle(this.win);

			assertSectionHeaders(['Section-1', 'Section-2', 'Section-3']);
			cy.window().should(function(win) {
				expect(win['0'].app.impress.partList).to.have.length(13);
			});

			// Focus the slide sorter on slide 0, then select all of Section-1.
			cy.cGet('#preview-frame-part-0').click();
			cy.cGet('.slide-section-header').eq(0)
				.find('.slide-section-name').click();
			helper.processToIdle(this.win);
			cy.window().should(function(win) {
				var preview = win['0'].app.map._docLayer._preview;
				expect(preview.partsFocused).to.be.true;
				expect(win['0'].app.impress.getSelectedSlidesCount()).to.equal(4);
			});

			// Press Delete on the focused sorter.
			cy.cGet('#preview-frame-part-0')
				.trigger('keydown', { keyCode: 46, which: 46, key: 'Delete', code: 'Delete' });

			// The confirm names the section and its four slides. Nothing is gone.
			cy.cGet('[id^="info-modal-tile-m"]').should('have.text', 'Delete section');
			cy.cGet('#deleteslide-modal-response').should('have.text', 'Delete');
			cy.cGet('[id^="info-modal-label1"]').should('contain.text', 'Section-1');
			cy.cGet('[id^="info-modal-label1"]').should('contain.text', '4');
			cy.window().should(function(win) {
				expect(win['0'].app.impress.partList).to.have.length(13);
			});

			// Cancel keeps every slide.
			cy.cGet('#deleteslide-modal-cancel').click();
			helper.processToIdle(this.win);
			cy.window().should(function(win) {
				expect(win['0'].app.impress.partList).to.have.length(13);
			});

			// Press Delete again and confirm; Section-1's four slides go, 9 remain.
			cy.cGet('#preview-frame-part-0').click();
			cy.cGet('.slide-section-header').eq(0)
				.find('.slide-section-name').click();
			helper.processToIdle(this.win);
			cy.cGet('#preview-frame-part-0')
				.trigger('keydown', { keyCode: 46, which: 46, key: 'Delete', code: 'Delete' });
			cy.cGet('#deleteslide-modal-response').click();
			helper.processToIdle(this.win);
			cy.window().should(function(win) {
				expect(win['0'].app.impress.partList).to.have.length(9);
			});
		});

		it('Clicking a slide of a selected section shows that slide at once', function() {
			helper.processToIdle(this.win);

			assertSectionHeaders(['Section-1', 'Section-2', 'Section-3']);
			cy.window().should(function(win) {
				var sections = win['0'].app.impress.sections;
				expect(sections).to.have.length(3);
				expect(sections[1].startIndex).to.equal(4);
				expect(win['0'].app.impress.partList).to.have.length(13);
			});

			// Select Section-2 (slides 4-10). Its first slide becomes the current one.
			cy.cGet('.slide-section-header').eq(1)
				.find('.slide-section-name').click();
			helper.processToIdle(this.win);
			cy.window().should(function(win) {
				var impress = win['0'].app.impress;
				expect(impress.getSelectedSlidesCount()).to.equal(7);
				expect(win['0'].app.map._docLayer._selectedPart).to.equal(4);
			});

			// Record every slide the view shows from now on.
			var shownParts = [];
			cy.getFrameWindow().then(function(win) {
				win.app.map.on('updateparts', function() {
					shownParts.push(win.app.map._docLayer._selectedPart);
				});
			});

			cy.cGet('#preview-img-part-6').click();
			helper.processToIdle(this.win);

			cy.window().should(function(win) {
				var impress = win['0'].app.impress;
				expect(win['0'].app.map._docLayer._selectedPart).to.equal(6);
				expect(impress.getSelectedSlidesCount()).to.equal(1);
				expect(impress.isSlideSelected(6)).to.be.true;
			});

			// The view went from the section's first slide straight to the clicked
			// slide, and never back to the first slide on the way.
			cy.wrap(shownParts).should('have.length.greaterThan', 0);
			cy.wrap(shownParts).should('not.include', 4);
		});

		it('Clicking a section never shows its slides deselected', function() {
			helper.processToIdle(this.win);
			waitForSectionsLoaded();

			// Section-2 holds slides 4-10.
			cy.getFrameWindow().then(function(win) {
				watchSlidesShownDeselected(win, 4, 10);
			});
			cy.cGet('.slide-section-header').eq(1)
				.find('.slide-section-name').click();
			// The idle reply comes after the kit has handled every selection request, so any
			// message those requests cause has been recorded by now.
			helper.processToIdle(this.win);

			assertSlidesSelected(4, 10);
			cy.getFrameWindow().its('slidesShownDeselected').should('deep.equal', []);
		});

		it('Clicking a selected section keeps its slides selected', function() {
			helper.processToIdle(this.win);
			waitForSectionsLoaded();

			cy.cGet('.slide-section-header').eq(1)
				.find('.slide-section-name').click();
			helper.processToIdle(this.win);
			assertSlidesSelected(4, 10);

			cy.getFrameWindow().then(function(win) {
				watchSlidesShownDeselected(win, 4, 10);
			});
			helper.waitForTimers(this.win, 'clicktimer');
			cy.cGet('.slide-section-header').eq(1)
				.find('.slide-section-name').click();
			helper.processToIdle(this.win);

			assertSlidesSelected(4, 10);
			cy.getFrameWindow().its('slidesShownDeselected').should('deep.equal', []);
		});

		describe('Drop slide at a section boundary', function() {

			// Wait until app.impress.sections reflects [0, 4, 11] - the section
			// header DOM can render before the late-arriving SlideSections state
			// has populated app.impress.sections.
			function waitForInitialSections() {
				cy.window().should(function(win) {
					var s = win['0'].app.impress.sections;
					expect(s).to.have.length(3);
					expect(s.map(function(x) { return x.startIndex; }))
						.to.deep.equal([0, 4, 11]);
					expect(win['0'].app.impress.partList).to.have.length(13);
				});
			}

			// Starts a reorder drag on the given slide's frame; the dragstart
			// handler selects the slide and opens the drag state, so a slide
			// that is already part of a selection drags the whole selection.
			function beginSlideDrag(win, slideIndex) {
				var frame = win.document.getElementById(
					'preview-frame-part-' + slideIndex);
				frame.dispatchEvent(new win.DragEvent('dragstart', {
					bubbles: true,
					cancelable: true,
					dataTransfer: new win.DataTransfer(),
				}));
			}

			// Moves the drag pointer to a viewport point; the sorter places
			// the insertion gap from it.
			function dragOverAt(win, x, y) {
				var sorter = win.document.getElementById('slide-sorter');
				sorter.dispatchEvent(new win.DragEvent('dragover', {
					bubbles: true,
					cancelable: true,
					clientX: x,
					clientY: y,
					dataTransfer: new win.DataTransfer(),
				}));
			}

			// Drops on the given element. The drop bubbles to the sorter and
			// lands the dragged slides at the current insertion gap.
			function dropOn(win, target, x, y) {
				target.dispatchEvent(new win.DragEvent('drop', {
					bubbles: true,
					cancelable: true,
					clientX: x,
					clientY: y,
					dataTransfer: new win.DataTransfer(),
				}));
			}

			// Drags the given slide to just below the given section header's
			// middle and drops it there, so it lands as the section's first
			// slide.
			function dragSlideIntoSection(win, slideIndex, sectionIndex) {
				beginSlideDrag(win, slideIndex);
				var header = win.document.querySelectorAll(
					'.slide-section-header')[sectionIndex];
				var rect = header.getBoundingClientRect();
				var x = rect.left + rect.width / 2;
				var y = rect.bottom - 1;
				dragOverAt(win, x, y);
				dropOn(win, header, x, y);
			}

			it('Drop below the header lands as the section first slide', function() {
				helper.processToIdle(this.win);
				waitForInitialSections();

				// Stub sendMessage so we can inspect what the drop emits
				// without letting the message round-trip to the server.
				cy.window().then(function(win) {
					cy.stub(win['0'].app.socket, 'sendMessage').as('sendMessage');
				});

				// Grab slide 6 and hover just below the middle of Section-2's
				// header.
				cy.getFrameWindow().then(function(win) {
					beginSlideDrag(win, 6);
					var header = win.document.querySelectorAll(
						'.slide-section-header')[1];
					var rect = header.getBoundingClientRect();
					var x = rect.left + rect.width / 2;
					var y = rect.bottom - 1;
					dragOverAt(win, x, y);
					// The section's first slide moves down: the gap opens
					// between the header and the slide, showing the drop
					// lands as the section's first slide.
					var firstFrame = win.document.getElementById(
						'preview-frame-part-4');
					expect(firstFrame.style.marginTop, 'gap below the header')
						.to.not.equal('');
					expect(header.style.marginTop, 'header stays put')
						.to.equal('');
					// The header is not a drop target of its own: a drop on
					// it lands at the gap.
					dropOn(win, header, x, y);
				});

				// Section-2 starts at index 4 -> position = 3, intoSection = 1.
				cy.get('@sendMessage').should('have.been.calledWith',
					'moveselectedclientparts position=3 intoSection=1');
			});

			it('Drop above the header lands outside the section', function() {
				helper.processToIdle(this.win);
				waitForInitialSections();

				cy.window().then(function(win) {
					cy.stub(win['0'].app.socket, 'sendMessage').as('sendMessage');
				});

				// Grab slide 6 and hover just above the middle of Section-2's
				// header.
				cy.getFrameWindow().then(function(win) {
					beginSlideDrag(win, 6);
					var header = win.document.querySelectorAll(
						'.slide-section-header')[1];
					var rect = header.getBoundingClientRect();
					var x = rect.left + rect.width / 2;
					var y = rect.top + 1;
					dragOverAt(win, x, y);
					// The header itself moves down: the gap opens above it,
					// showing the drop lands outside the section.
					expect(header.style.marginTop, 'gap above the header')
						.to.not.equal('');
					dropOn(win, header, x, y);
				});

				// The same slide position, but without joining the section.
				cy.get('@sendMessage').should('have.been.calledWith',
					'moveselectedclientparts position=3');
			});

			// TODO: fix and re-enable
			it.skip('Drop anchors section to moved slide', function() {
				helper.processToIdle(this.win);
				waitForInitialSections();

				var slide0Hash;
				cy.window().then(function(win) {
					slide0Hash = win['0'].app.impress.partList[0].part;
				});

				// Select slide 0 only.
				cy.cGet('#preview-img-part-0').click();
				helper.processToIdle(this.win);
				cy.window().should(function(win) {
					expect(win['0'].app.impress.isSlideSelected(0)).to.be.true;
				});

				// Drag slide 0 into Section-2.
				cy.getFrameWindow().then(function(win) {
					dragSlideIntoSection(win, 0, 1);
				});
				helper.processToIdle(this.win);

				cy.window().should(function(win) {
					var impress = win['0'].app.impress;
					// Section-1 shrinks (loses slide 0), Section-2 anchors to the
					// moved slide, Section-3 stays put.
					expect(impress.sections.map(function(s) { return s.startIndex; }))
						.to.deep.equal([0, 3, 11]);
					expect(impress.partList[3].part).to.equal(slide0Hash);
				});
			});

			// TODO: fix and re-enable
			it.skip('Emptying a section removes it', function() {
				helper.processToIdle(this.win);
				waitForInitialSections();

				// Section-3 owns slides 11-12. Select both.
				cy.cGet('#preview-img-part-11').scrollIntoView().click();
				cy.cGet('#preview-img-part-12').scrollIntoView().click({ ctrlKey: true });
				helper.processToIdle(this.win);
				cy.window().should(function(win) {
					expect(win['0'].app.impress.isSlideSelected(11)).to.be.true;
					expect(win['0'].app.impress.isSlideSelected(12)).to.be.true;
				});

				// Drag the selection into Section-1.
				cy.getFrameWindow().then(function(win) {
					dragSlideIntoSection(win, 11, 0);
				});
				helper.processToIdle(this.win);

				cy.window().should(function(win) {
					var impress = win['0'].app.impress;
					// Section-3 is gone because all its slides moved out.
					expect(impress.sections).to.have.length(2);
					expect(impress.sections.map(function(s) { return s.name; }))
						.to.deep.equal(['Section-1', 'Section-2']);
				});
			});

			// TODO: fix and re-enable
			it.skip('Multi-slide drop anchors to first selected', function() {
				helper.processToIdle(this.win);
				waitForInitialSections();

				var slide0Hash;
				cy.window().then(function(win) {
					slide0Hash = win['0'].app.impress.partList[0].part;
				});

				// Select slides 0 and 1.
				cy.cGet('#preview-img-part-0').click();
				cy.cGet('#preview-img-part-1').click({ ctrlKey: true });
				helper.processToIdle(this.win);
				cy.window().should(function(win) {
					expect(win['0'].app.impress.isSlideSelected(0)).to.be.true;
					expect(win['0'].app.impress.isSlideSelected(1)).to.be.true;
				});

				// Drag the selection into Section-3 (startIndex 11 -> position 10).
				cy.getFrameWindow().then(function(win) {
					dragSlideIntoSection(win, 0, 2);
				});
				helper.processToIdle(this.win);

				cy.window().should(function(win) {
					var impress = win['0'].app.impress;
					// Section-3 anchors to the first moved slide; Section-1 and
					// Section-2 shift up to fill the gap left by the moved slides.
					expect(impress.sections.map(function(s) { return s.startIndex; }))
						.to.deep.equal([0, 2, 9]);
					expect(impress.partList[9].part).to.equal(slide0Hash);
				});
			});

			// TODO: fix and re-enable
			it.skip('Anchoring persists across reload', function() {
				helper.processToIdle(this.win);
				waitForInitialSections();

				// Drag slide 0 into Section-2.
				cy.cGet('#preview-img-part-0').click();
				helper.processToIdle(this.win);
				cy.getFrameWindow().then(function(win) {
					dragSlideIntoSection(win, 0, 1);
				});
				helper.processToIdle(this.win);

				cy.window().should(function(win) {
					expect(win['0'].app.impress.sections.map(function(s) { return s.startIndex; }))
						.to.deep.equal([0, 3, 11]);
				});

				helper.processToIdle(this.win);
				helper.reloadDocument(this.newFilePath, 'vector=false');
				cy.getFrameWindow().then((win) => {
					this.win = win;
				});
				helper.processToIdle(this.win);

				cy.window().should(function(win) {
					expect(win['0'].app.impress.sections.map(function(s) { return s.startIndex; }))
						.to.deep.equal([0, 3, 11]);
				});
			});

			describe('Move a whole section', function() {

				// Drops the drag in progress just above the header of the section with
				// the given name, or below the last slide when no name is given. The
				// dragged slides leave the sorter once the drag has started, so the
				// drop point is measured in a later step than the dragstart.
				function dropAboveSection(win, name) {
					helper.processToIdle(win);
					cy.then(function() {
						var sorter = win.document.getElementById('slide-sorter');
						var rect, y;
						if (name) {
							var headers = Array.from(
								win.document.querySelectorAll('.slide-section-header'));
							rect = headers.find(function(candidate) {
								return candidate.querySelector('.slide-section-name')
									.textContent === name;
							}).getBoundingClientRect();
							y = rect.top + 1;
						} else {
							var frames = sorter.querySelectorAll('.preview-frame');
							rect = frames[frames.length - 1].getBoundingClientRect();
							y = rect.bottom + 100;
						}
						var x = rect.left + rect.width / 2;
						dragOverAt(win, x, y);
						dropOn(win, sorter, x, y);
					});
					helper.processToIdle(win);
				}

				function dragSectionHeader(win, sectionIndex, aboveName) {
					cy.then(function() {
						win.document.querySelectorAll('.slide-section-header')[sectionIndex]
							.dispatchEvent(new win.DragEvent('dragstart', {
								bubbles: true,
								cancelable: true,
								dataTransfer: new win.DataTransfer(),
							}));
					});
					dropAboveSection(win, aboveName);
				}

				function assertSectionStarts(starts) {
					cy.window().should(function(win) {
						expect(win['0'].app.impress.sections.map(function(s) { return s.startIndex; }))
							.to.deep.equal(starts);
					});
				}

				it('A header dragged above the first section moves the section there', function() {
					helper.processToIdle(this.win);
					waitForInitialSections();

					dragSectionHeader(this.win, 2, 'Section-1');

					assertSectionHeaders(['Section-3', 'Section-1', 'Section-2']);
					assertSectionStarts([0, 2, 6]);
				});

				it('A header dragged below the last slide moves the section to the end', function() {
					helper.processToIdle(this.win);
					waitForInitialSections();

					dragSectionHeader(this.win, 0);

					assertSectionHeaders(['Section-2', 'Section-3', 'Section-1']);
					assertSectionStarts([0, 7, 9]);
				});

				it('A header dropped on its own place leaves the sections as they are', function() {
					helper.processToIdle(this.win);
					waitForInitialSections();

					dragSectionHeader(this.win, 1, 'Section-3');

					assertSectionHeaders(['Section-1', 'Section-2', 'Section-3']);
					assertSectionStarts([0, 4, 11]);
					// The header that left the sorter for the drag is back in it.
					cy.cGet('.slide-section-header').eq(1).should('not.have.css', 'display', 'none');
				});

				it('The selected slides of a whole section keep their section when dragged', function() {
					helper.processToIdle(this.win);
					waitForInitialSections();

					// A click on the header selects every slide of Section-3.
					cy.cGet('.slide-section-header').eq(2).click();
					assertSlidesSelected(11, 12);
					helper.processToIdle(this.win);

					var win = this.win;
					cy.then(function() {
						beginSlideDrag(win, 11);
					});
					dropAboveSection(win, 'Section-1');

					assertSectionHeaders(['Section-3', 'Section-1', 'Section-2']);
					assertSectionStarts([0, 2, 6]);
				});
			});
		});

		describe('Section anchors follow insert and delete', function() {
			function waitForInitialSections() {
				cy.window().should(function(win) {
					var s = win['0'].app.impress.sections;
					expect(s).to.have.length(3);
					expect(s.map(function(x) { return x.startIndex; }))
						.to.deep.equal([0, 4, 11]);
					expect(win['0'].app.impress.partList).to.have.length(13);
				});
			}

			// Reproduce the original bug: duplicating the last slide of a
			// section used to push the duplicate into the next section
			// because that section's startIndex did not shift. The new slide
			// must stay in the same section, and the following sections'
			// startIndex must move forward by one.
			it('Duplicating last slide of Section-1 keeps duplicate in Section-1', function() {
				helper.processToIdle(this.win);
				waitForInitialSections();

				// Slide 3 (preview index 3) is the last slide of Section-1.
				cy.cGet('#preview-img-part-3').scrollIntoView().rightclick();
				clickContextMenuItem('Duplicate Slide');
				helper.processToIdle(this.win);

				cy.window().should(function(win) {
					var impress = win['0'].app.impress;
					expect(impress.partList).to.have.length(14);
					// Section-1 grew by one slide; Section-2 / Section-3 shift up.
					expect(impress.sections.map(function(s) { return s.startIndex; }))
						.to.deep.equal([0, 5, 12]);
				});
			});

			// Deleting the only slide of a singleton section drops the
			// section entirely.
			// TODO: fix and re-enable
			it.skip('Deleting only slide of a singleton section drops the section', function() {
				helper.processToIdle(this.win);
				waitForInitialSections();

				// Insert a section starting at slide 5 so the original
				// Section-2 is reduced to a single slide (slide 4).
				cy.cGet('#preview-img-part-4').scrollIntoView().rightclick();
				clickContextMenuItem('Add Section');
				helper.processToIdle(this.win);
				cy.window().should(function(win) {
					expect(win['0'].app.impress.sections).to.have.length(4);
				});

				// Delete slide 4 (the only slide left in Section-2).
				cy.cGet('#preview-img-part-4').scrollIntoView().rightclick();
				clickContextMenuItem('Delete Slide');
				helper.processToIdle(this.win);

				cy.window().should(function(win) {
					var impress = win['0'].app.impress;
					expect(impress.partList).to.have.length(12);
					expect(impress.sections).to.have.length(3);
					expect(impress.sections.map(function(s) { return s.name; }))
						.to.deep.equal(['Section-1', 'Untitled Section', 'Section-3']);
				});

				// Reload to confirm the dropped section survives a PPTX
				// round-trip and the remaining sections persist correctly.
				helper.processToIdle(this.win);
				helper.reloadDocument(this.newFilePath, 'vector=false');
				cy.getFrameWindow().then((win) => {
					this.win = win;
				});
				helper.processToIdle(this.win);

				cy.window().should(function(win) {
					var impress = win['0'].app.impress;
					expect(impress.partList).to.have.length(12);
					expect(impress.sections).to.have.length(3);
					expect(impress.sections.map(function(s) { return s.name; }))
						.to.deep.equal(['Section-1', 'Untitled Section', 'Section-3']);
				});
			});
		});

		it('Collapse section hides its slides', function() {
			helper.processToIdle(this.win);

			// Starting layout (13 slides, 3 sections): Section-1 (1-4), Section-2 (5-11), Section-3 (12-13)
			assertSectionHeaders(['Section-1', 'Section-2', 'Section-3']);

			// Add a 4th section starting at slide 3
			cy.cGet('#preview-img-part-2').scrollIntoView().rightclick();
			clickContextMenuItem('Add Section');
			helper.processToIdle(this.win);
			// Now: Section-1 (1-2), Untitled Section (3-4), Section-2 (5-11), Section-3 (12-13)
			assertSectionHeaders(['Section-1', 'Untitled Section', 'Section-2', 'Section-3']);

			// Collapse the new Untitled Section (index 1)
			cy.cGet('.slide-section-header').eq(1).find('.slide-section-toggle').click();

			[2, 3].forEach(function (i) {
				cy.cGet('#preview-frame-part-' + i).should('have.class', 'section-collapsed');
			});

			// Collapse Section-3 (index 3)
			cy.cGet('.slide-section-header').eq(3).find('.slide-section-toggle').click();
			[2, 3, 11, 12].forEach(function (i) {
				cy.cGet('#preview-frame-part-' + i).should('have.class', 'section-collapsed');
			});

			// Add another section at slide 8 (index 7, inside Section-2). Slide 8 is
			// inside Section-2 which is visible.
			cy.cGet('#preview-img-part-7').scrollIntoView();
			cy.cGet('#preview-img-part-7').rightclick();
			clickContextMenuItem('Add Section');
			helper.processToIdle(this.win);
			// Layout: Section-1 (1-2), Untitled (3-4), Section-2 (5-7), Untitled (8-11), Section-3 (12-13)
			// The second Untitled Section auto-collapses because it shares the name
			// "Untitled Section" with the already-collapsed first one.

			// Check the .section-collapsed class on each slide's preview-frame
			// rather than visibility - off-screen slides also fail be.visible.
			// Visible: Section-1 (slides 1-2 = index 0,1), Section-2 (slides 5-7 = index 4,5,6)
			[0, 1, 4, 5, 6].forEach(function (i) {
				cy.cGet('#preview-frame-part-' + i).should('not.have.class', 'section-collapsed');
			});

			// Hidden: both Untitled Sections (indices 2,3,7,8,9,10) and Section-3 (indices 11,12)
			[2, 3, 7, 8, 9, 10, 11, 12].forEach(function (i) {
				cy.cGet('#preview-frame-part-' + i).should('have.class', 'section-collapsed');
			});
		});

		it('Expand All / Collapse All sections via context menu', function() {
			helper.processToIdle(this.win);

			// 3 sections, 13 slides. Section-1 (0-3), Section-2 (4-10), Section-3 (11-12).
			assertSectionHeaders(['Section-1', 'Section-2', 'Section-3']);

			// Collapse all sections from the first section's context menu.
			rightClickSectionHeader(0);
			clickContextMenuItem('Collapse All Sections');
			helper.processToIdle(this.win);

			// Every slide frame should now have the section-collapsed class.
			for (var i = 0; i < 13; i++) {
				cy.cGet('#preview-frame-part-' + i).should('have.class', 'section-collapsed');
			}

			// Now "Collapse All Sections" should no longer be offered.
			helper.processToIdle(this.win);
			rightClickSectionHeader(0);
			cy.cGet('[id$="-dropdown"]:visible').should('not.contain', 'Collapse All Sections');
			// Pick "Expand All Sections" to undo.
			clickContextMenuItem('Expand All Sections');
			helper.processToIdle(this.win);

			// No slide frame should carry the section-collapsed class.
			for (var j = 0; j < 13; j++) {
				cy.cGet('#preview-frame-part-' + j).should('not.have.class', 'section-collapsed');
			}

			// And the menu should once again offer Collapse All Sections, not Expand All.
			helper.processToIdle(this.win);
			rightClickSectionHeader(0);
			cy.cGet('[id$="-dropdown"]:visible').should('contain', 'Collapse All Sections');
			cy.cGet('[id$="-dropdown"]:visible').should('not.contain', 'Expand All Sections');
		});

		// Removing a section drops only the grouping, not the slides. When the
		// removed section was collapsed, its slides must not stay hidden.
		it('Removing a collapsed section keeps its slides visible', function() {
			helper.processToIdle(this.win);

			// Section-1 (0-3), Section-2 (4-10), Section-3 (11-12).
			assertSectionHeaders(['Section-1', 'Section-2', 'Section-3']);
			cy.window().should(function(win) {
				var s = win['0'].app.impress.sections;
				expect(s).to.have.length(3);
				expect(s[0].startIndex).to.equal(0);
				expect(s[1].startIndex).to.equal(4);
				expect(s[2].startIndex).to.equal(11);
				expect(win['0'].app.impress.partList).to.have.length(13);
			});

			// Collapse Section-1 and Section-2.
			cy.cGet('.slide-section-header').eq(0).find('.slide-section-toggle').click();
			cy.cGet('.slide-section-header').eq(1).find('.slide-section-toggle').click();
			for (var i = 0; i <= 10; i++) {
				cy.cGet('#preview-frame-part-' + i).should('have.class', 'section-collapsed');
			}

			// Remove the first, collapsed section. Match the entry exactly so it
			// does not also hit "Remove Section & Slides".
			rightClickSectionHeader(0);
			cy.cGet('[id$="-dropdown"]:visible')
				.contains('.ui-combobox-entry', /^Remove Section$/).click();
			helper.processToIdle(this.win);

			assertSectionHeaders(['Section-2', 'Section-3']);

			// Section-1's former slides belong to no section now and must reappear.
			[0, 1, 2, 3].forEach(function (i) {
				cy.cGet('#preview-frame-part-' + i).should('not.have.class', 'section-collapsed');
			});
			// Section-2 is still collapsed, so its slides stay hidden.
			[4, 5, 6, 7, 8, 9, 10].forEach(function (i) {
				cy.cGet('#preview-frame-part-' + i).should('have.class', 'section-collapsed');
			});
			// Section-3 was never collapsed.
			[11, 12].forEach(function (i) {
				cy.cGet('#preview-frame-part-' + i).should('not.have.class', 'section-collapsed');
			});
		});

		// Clicking a section header selects every slide in the section. Removing
		// that section keeps the slides but must drop the selection down to just
		// the current slide, not leave the removed section's slides selected.
		it('Removing a section clears its slide selection', function() {
			helper.processToIdle(this.win);

			// Section-1 (0-3), Section-2 (4-10), Section-3 (11-12).
			assertSectionHeaders(['Section-1', 'Section-2', 'Section-3']);
			cy.window().should(function(win) {
				var s = win['0'].app.impress.sections;
				expect(s).to.have.length(3);
				expect(s[0].startIndex).to.equal(0);
				expect(s[1].startIndex).to.equal(4);
				expect(s[2].startIndex).to.equal(11);
				expect(win['0'].app.impress.partList).to.have.length(13);
			});

			// Click Section-1's header body to select all of its slides (0-3).
			cy.cGet('.slide-section-header').eq(0)
				.find('.slide-section-name').click();
			helper.processToIdle(this.win);
			cy.window().should(function(win) {
				var impress = win['0'].app.impress;
				[0, 1, 2, 3].forEach(function (i) {
					expect(impress.isSlideSelected(i)).to.be.true;
				});
			});

			// Remove the first, selected section. Match the entry exactly so it
			// does not also hit "Remove Section & Slides".
			rightClickSectionHeader(0);
			cy.cGet('[id$="-dropdown"]:visible')
				.contains('.ui-combobox-entry', /^Remove Section$/).click();
			helper.processToIdle(this.win);

			assertSectionHeaders(['Section-2', 'Section-3']);

			// Only the current slide stays selected; the other former section
			// slides are deselected.
			cy.window().should(function(win) {
				var impress = win['0'].app.impress;
				expect(impress.getSelectedSlidesCount()).to.equal(1);
				expect(impress.isSlideSelected(0)).to.be.true;
				[1, 2, 3].forEach(function (i) {
					expect(impress.isSlideSelected(i)).to.be.false;
				});
			});
		});

		it('Remove Section and Slides via context menu in PPTX', function() {
			helper.processToIdle(this.win);

			// 3 sections, 13 slides: Section-1 (0-3, 4 slides), Section-2 (4-10, 7 slides), Section-3 (11-12, 2 slides).
			assertSectionHeaders(['Section-1', 'Section-2', 'Section-3']);

			// Wait until app.impress.sections and partList reflect the known layout.
			cy.window().should(function(win) {
				var s = win['0'].app.impress.sections;
				expect(s).to.have.length(3);
				expect(s[1].startIndex).to.equal(4);
				expect(s[1].slideCount).to.equal(7);
				expect(win['0'].app.impress.partList).to.have.length(13);
			});

			// Remove Section-2 (index 1) and its 7 slides.
			rightClickSectionHeader(1);
			clickContextMenuItem('Remove Section & Slides');
			cy.cGet('#remove-section-slides-modal-response').click();
			helper.processToIdle(this.win);

			// Section count drops from 3 to 2, slide count drops from 13 to 6.
			cy.window().should(function(win) {
				expect(win['0'].app.impress.sections).to.have.length(2);
				expect(win['0'].app.impress.partList).to.have.length(6);
			});
			assertSectionHeaders(['Section-1', 'Section-3']);

			// Reload and verify the deletion persisted.
			helper.processToIdle(this.win);
			helper.reloadDocument(this.newFilePath, 'vector=false');
			assertSectionHeaders(['Section-1', 'Section-3']);
		});
	});

	describe('ODP format', function() {

		beforeEach(function() {
			this.newFilePath = helper.setupAndLoadDocument('impress/slide-section-test.odp', false, false, undefined, 'vector=false');
			desktopHelper.switchUIToNotebookbar();
			cy.getFrameWindow().then((win) => {
				this.win = win;
			});
		});

		it('Open ODP file with sections', function() {
			helper.processToIdle(this.win);

			assertSectionHeaders(['Section-1', 'Section-2', 'Section-3']);
		});

		it('Add section in ODP', function() {
			helper.processToIdle(this.win);

			// Right-click on the last slide which is not a section start
			cy.cGet('.preview-img').last().rightclick();
			clickContextMenuItem('Add Section');
			helper.processToIdle(this.win);

			// Verify new section added with default name
			assertSectionHeaders(['Section-1', 'Section-2', 'Section-3', 'Untitled Section']);

			// Reload and verify persistence
			helper.processToIdle(this.win);
			helper.reloadDocument(this.newFilePath, 'vector=false');

			assertSectionHeaders(['Section-1', 'Section-2', 'Section-3', 'Untitled Section']);
		});

		it('Rename section in ODP', function() {
			helper.processToIdle(this.win);

			// Rename the first section
			renameSection(0, 'Renamed Section');
			helper.processToIdle(this.win);

			assertSectionHeaders(['Renamed Section', 'Section-2', 'Section-3']);

			// Reload and verify persistence
			helper.processToIdle(this.win);
			helper.reloadDocument(this.newFilePath, 'vector=false');

			assertSectionHeaders(['Renamed Section', 'Section-2', 'Section-3']);
		});

		it('Move section up in ODP', function() {
			helper.processToIdle(this.win);

			// Move second section up
			rightClickSectionHeader(1);
			clickContextMenuItem('Move Section Up');
			helper.processToIdle(this.win);

			// Verify Section-2 is now first, Section-1 is second
			assertSectionHeaders(['Section-2', 'Section-1', 'Section-3']);

			// Reload and verify persistence
			helper.processToIdle(this.win);
			helper.reloadDocument(this.newFilePath, 'vector=false');

			assertSectionHeaders(['Section-2', 'Section-1', 'Section-3']);
		});

		it('Move section down in ODP', function() {
			helper.processToIdle(this.win);

			// Move first section down
			rightClickSectionHeader(0);
			clickContextMenuItem('Move Section Down');
			helper.processToIdle(this.win);

			// Verify Section-2 is now first, Section-1 is second
			assertSectionHeaders(['Section-2', 'Section-1', 'Section-3']);

			// Reload and verify persistence
			helper.processToIdle(this.win);
			helper.reloadDocument(this.newFilePath, 'vector=false');

			assertSectionHeaders(['Section-2', 'Section-1', 'Section-3']);
		});

		it('Remove Section and Slides via context menu in ODP', function() {
			helper.processToIdle(this.win);

			// 3 sections, 13 slides: Section-1 (0-3, 4 slides), Section-2 (4-10, 7 slides), Section-3 (11-12, 2 slides).
			assertSectionHeaders(['Section-1', 'Section-2', 'Section-3']);

			// Wait until app.impress.sections and partList reflect the known layout.
			cy.window().should(function(win) {
				var s = win['0'].app.impress.sections;
				expect(s).to.have.length(3);
				expect(s[1].startIndex).to.equal(4);
				expect(s[1].slideCount).to.equal(7);
				expect(win['0'].app.impress.partList).to.have.length(13);
			});

			// Remove Section-2 (index 1) and its 7 slides.
			rightClickSectionHeader(1);
			clickContextMenuItem('Remove Section & Slides');
			cy.cGet('#remove-section-slides-modal-response').click();
			helper.processToIdle(this.win);

			// Section count drops from 3 to 2, slide count drops from 13 to 6.
			cy.window().should(function(win) {
				expect(win['0'].app.impress.sections).to.have.length(2);
				expect(win['0'].app.impress.partList).to.have.length(6);
			});
			assertSectionHeaders(['Section-1', 'Section-3']);

			// Reload and verify the deletion persisted.
			helper.processToIdle(this.win);
			helper.reloadDocument(this.newFilePath, 'vector=false');
			assertSectionHeaders(['Section-1', 'Section-3']);
		});
	});
});
