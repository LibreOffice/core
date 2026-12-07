/* global describe it cy require expect Cypress */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');

describe(['tagdesktop', 'tagnextcloud', 'tagproxy'], 'Compare Changes view.', function() {

	function loadDocument(fileName) {
		cy.viewport(1400, 600);
		helper.setupAndLoadDocument('writer/' + fileName, false, false, undefined, 'vector=false');
		desktopHelper.switchUIToNotebookbar();
		cy.cGet('#Review-tab-label').click();
	}

	// Open the popup of the folded Tracking group unless it is open already. A choice in its View
	// Changes menu leaves that popup open.
	function showTrackingButtons() {
		desktopHelper.getWidgetButton('overflow-button-review-tracking').filter(':visible')
			.then(function(button) {
				if (button.attr('aria-expanded') !== 'true')
					cy.wrap(button).click();
			});
	}

	function enterCompareChangesMode() {
		showTrackingButtons();
		cy.cGet('#compare-tracked-change-button').filter(':visible').click();
		cy.cGet('#compare-tracked-change-entry-1').click();
		cy.cGet('.compare-changes-labels').should('not.have.css', 'display', 'none');
	}

	// Click the original side of Changes and Original, which gives the keyboard to that side.
	function clickOriginalSide() {
		cy.getFrameWindow().then(function(win) {
			var layout = win.app.activeDocument.activeLayout;
			var point = new win.cool.SimplePoint(2018, 1518);
			point.mode = layout.pair.right;
			cy.cGet('#document-canvas').click(
				layout.documentToViewX(point) / win.app.dpiScale,
				layout.documentToViewY(point) / win.app.dpiScale);
			helper.waitForTimers(win, 'clicktimer');
		});
		cy.cGet('#compare-changes-right-label').should('have.focus');
	}

	it('Comment does not overlap with page or sidebar.', function() {
		// Given a document with a comment, sidebar is visible:
		loadDocument('track_changes_comment.docx');
		cy.cGet('#sidebar-dock-wrapper').should('be.visible');

		// When changing to doc compare mode:
		enterCompareChangesMode();
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});
		cy.cGet('#comment-container-1').should('exist');

		// Then make sure that we have the pages, then the comment, then the sidebar, with
		// no overlaps:
		cy.getFrameWindow().then(function(win) {
			var layout = win.app.activeDocument.activeLayout;
			var rightEdgePoint = new win.cool.SimplePoint(win.app.activeDocument.fileSize.pX, 0);
			rightEdgePoint.mode = 2; // TileMode.RightSide
			var rightPageEdge = layout.documentToViewX(rightEdgePoint) / win.app.dpiScale;

			cy.cGet('#comment-container-1').should(function($el) {
				expect($el.position().left, 'comment left vs right page edge').to.be.at.least(rightPageEdge);
			});
		});
		cy.cGet('#sidebar-dock-wrapper').then(function($sidebar) {
			var sidebarLeft = $sidebar[0].getBoundingClientRect().left;

			cy.cGet('#comment-container-1').should(function($el) {
				var commentRight = $el[0].getBoundingClientRect().right;
				// Without the accompanying fix in place, this test would have failed with:
				// - comment right vs sidebar left: expected 1290 to be at most 1071
				// while normally it's around 1015.
				expect(commentRight, 'comment right vs sidebar left').to.be.at.most(sidebarLeft);
			});
		});
	});

	// Regression test for: compare changes view: fix "scroll by pressing scrollbar" feature.
	// Bug: In CompareChanges view, viewedRectangle.pY1 can be negative (due to
	// yStart offset) even when scrolling is possible, so the scrollbar click was
	// blocked. The fix uses canScrollVertical/canScrollHorizontal instead.
	it('Scrollbar vertical scroll works in compare changes mode.', function() {
		loadDocument('track_changes.odt');
		enterCompareChangesMode();

		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});

		// Record initial viewY.
		var initialViewY;
		cy.getFrameWindow().then(function(win) {
			var layout = win.app.activeDocument.activeLayout;
			expect(layout.type).to.equal('ViewLayoutCompareChanges');
			initialViewY = layout.scrollProperties.viewY;
		});

		// Scroll down using the scroll section offset API (simulates scrollbar drag).
		cy.getFrameWindow().then(function(win) {
			win.app.sectionContainer.getSectionWithName('scroll').scrollVerticalWithOffset(200);
		});

		// viewY should increase even though viewedRectangle.pY1 might be negative.
		cy.getFrameWindow().then(function(win) {
			cy.wrap(null).should(function() {
				var layout = win.app.activeDocument.activeLayout;
				expect(layout.scrollProperties.viewY, 'viewY after vertical scroll').to.be.greaterThan(initialViewY);
			});
		});
	});

	// Verify that canScrollVertical returns true in compare changes mode
	// even when viewedRectangle.pY1 is negative (due to yStart offset).
	it('canScrollVertical is true in compare changes mode.', function() {
		loadDocument('track_changes.odt');
		enterCompareChangesMode();

		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});

		cy.getFrameWindow().then(function(win) {
			var layout = win.app.activeDocument.activeLayout;
			var documentAnchor = win.app.sectionContainer.getSectionWithName(win.app.CSections.Tiles.name);

			// canScrollVertical should be true (the document is taller than the viewport).
			expect(layout.canScrollVertical(documentAnchor), 'canScrollVertical').to.be.true;
		});
	});

	// Regression test for: comparechanges view: fix onresize and vertical scroll.
	// Bug: When the browser window was resized, the compare changes layout was not
	// refreshed, so the two side-by-side views were not repositioned correctly.
	// The fix adds a resize handler that updates halfWidth and refreshes the view.
	it('Resize updates compare changes layout.', function() {
		loadDocument('track_changes.odt');
		enterCompareChangesMode();

		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});

		// Ensure sidebar is closed so we start from a known state.
		cy.cGet('#sidebar-dock-wrapper').then(function($el) {
			if (Cypress.dom.isVisible($el[0])) {
				desktopHelper.sidebarToggle();
				cy.cGet('#sidebar-dock-wrapper').should('not.be.visible');
			}
		});

		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});

		// Record halfWidth with sidebar closed (full canvas width).
		cy.getFrameWindow().then(function(win) {
			var layout = win.app.activeDocument.activeLayout;
			expect(layout.halfWidth, 'initial halfWidth').to.be.greaterThan(0);
			cy.wrap(layout.halfWidth).as('initialHalfWidth');
		});

		// Open sidebar to reduce canvas width, which fires the resize event.
		desktopHelper.sidebarToggle();
		cy.cGet('#sidebar-dock-wrapper').should('be.visible');

		// After sidebar opens, halfWidth should decrease since the
		// document anchor section is narrower.
		cy.get('@initialHalfWidth').then(function(initialHalfWidth) {
			cy.getFrameWindow().then(function(win) {
				cy.wrap(null, {timeout: 10000}).should(function() {
					var newHalfWidth = win.app.activeDocument.activeLayout.halfWidth;
					expect(newHalfWidth, 'halfWidth after sidebar toggle').to.not.equal(initialHalfWidth);
				});
			});
		});
	});

	// Verify that viewSize covers both left and right document pages.
	// Bug: viewSize.pX was calculated using halfWidth instead of full canvas width,
	// so the horizontal extent did not account for both pages.
	it('View size covers both pages in compare changes mode.', function() {
		loadDocument('track_changes.odt');
		enterCompareChangesMode();

		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});

		cy.getFrameWindow().then(function(win) {
			var layout = win.app.activeDocument.activeLayout;
			var documentAnchor = win.app.sectionContainer.getSectionWithName(win.app.CSections.Tiles.name);

			// viewSize.pX should be at least as wide as the canvas (both pages fit).
			expect(layout.viewSize.pX, 'viewSize.pX').to.be.at.least(documentAnchor.size[0]);
		});
	});

	// Regression test for: compare changes view: tile rendering issue.
	// Bug: The visible area rectangle (viewedRectangle) was too narrow, so tiles
	// for the left page were not requested. The fix widens it to cover the full
	// document width so that both left-side and right-side tiles are rendered.
	it('Visible area covers full document width for tile rendering.', function() {
		loadDocument('track_changes.odt');
		enterCompareChangesMode();

		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});

		// The viewedRectangle should be wide enough to cover the full document.
		cy.getFrameWindow().then(function(win) {
			cy.wrap(null).should(function() {
				var layout = win.app.activeDocument.activeLayout;
				var docWidth = win.app.activeDocument.fileSize.pX;

				// viewedRectangle width must cover the full document width (both pages
				// need tiles from the same X range). The fix added margin, so the
				// rectangle width should be >= document width.
				expect(layout.viewedRectangle.width, 'viewedRectangle covers document width').to.be.at.least(docWidth);
			});
		});
	});

	// Verify both tile modes (LeftSide and RightSide) have content after the
	// tile rendering fix. This complements the existing "View Changes mode has
	// tiles for both modes" test by checking specifically after the visible area fix.
	it('Both left and right side tiles have content after visible area fix.', function() {
		loadDocument('track_changes.odt');
		enterCompareChangesMode();

		// Wait for tiles to be rendered.
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});

		cy.getFrameWindow().then(function(win) {
			cy.wrap(null).should(function() {
				var tiles = win.RenderManager.getTiles();
				var hasMode1 = false;
				var hasMode2 = false;
				tiles.forEach(function(tile) {
					if (tile.coords.mode === 1 && tile.hasContent() && tile.distanceFromView < Number.MAX_SAFE_INTEGER) {
						hasMode1 = true;
					}
					if (tile.coords.mode === 2 && tile.hasContent() && tile.distanceFromView < Number.MAX_SAFE_INTEGER) {
						hasMode2 = true;
					}
				});
				expect(hasMode1, 'mode=1 (LeftSide) tiles with content').to.be.true;
				expect(hasMode2, 'mode=2 (RightSide) tiles with content').to.be.true;
			});
		});
	});

	it('The pages stay on screen when the zoom fits again after a change of the toolbar.', function() {
		// Given compare mode at 200%, scrolled down to the end of the document:
		loadDocument('track_changes.odt');
		enterCompareChangesMode();
		desktopHelper.selectZoomLevel('200');
		cy.getFrameWindow().then(function(win) {
			win.app.sectionContainer.getSectionWithName('scroll').scrollVerticalWithOffset(100000);
			helper.processToIdle(win);
		});

		// When the compact toolbar takes the place of the tabbed one, so the view fits its zoom
		// to the new size:
		var zoomAt200;
		cy.getFrameWindow().then(function(win) {
			zoomAt200 = win.app.map.getZoom();
		});
		desktopHelper.switchUIToCompact();
		cy.getFrameWindow().should(function(win) {
			expect(win.app.map.getZoom(), 'zoom').to.be.lessThan(zoomAt200);
		});

		// Then the view stays inside the document and the pages are drawn:
		cy.getFrameWindow().then(function(win) {
			cy.wrap(null).should(function() {
				var layout = win.app.activeDocument.activeLayout;
				var frameHeight = win.app.sectionContainer.getSectionWithName(win.app.CSections.Tiles.name).size[1];
				// Without the accompanying fix in place, this test would have failed with:
				// scroll position: expected 1840 to be at most 172
				expect(layout.scrollProperties.viewY, 'scroll position').to.be.at.most(layout.viewSize.pY - frameHeight);
				var drawnTiles = 0;
				win.RenderManager.getTiles().forEach(function(tile) {
					if (tile.distanceFromView === 0 && tile.hasContent())
						drawnTiles++;
				});
				expect(drawnTiles, 'drawn tiles in view').to.be.greaterThan(0);
			});
		});
	});

	it('Comment does not overlap when sidebar is enabled in compare mode.', function() {
		// Given a document with a comment, sidebar hidden, in doc compare mode:
		loadDocument('track_changes_comment.docx');
		desktopHelper.sidebarToggle();
		cy.cGet('#sidebar-dock-wrapper').should('not.be.visible');
		enterCompareChangesMode();
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});
		cy.cGet('#comment-container-1').should('exist');

		// And then turning the sidebar on:
		desktopHelper.sidebarToggle();
		cy.cGet('#sidebar-dock-wrapper').should('be.visible');
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});

		// Then make sure that pages, comment and sidebar don't overlap:
		cy.getFrameWindow().then(function(win) {
			var layout = win.app.activeDocument.activeLayout;
			var rightEdgePoint = new win.cool.SimplePoint(win.app.activeDocument.fileSize.pX, 0);
			rightEdgePoint.mode = 2; // TileMode.RightSide
			var rightPageEdge = layout.documentToViewX(rightEdgePoint) / win.app.dpiScale;

			cy.cGet('#comment-container-1').should(function($el) {
				expect($el.position().left, 'comment left vs right page edge').to.be.at.least(rightPageEdge);
			});
		});
		cy.cGet('#sidebar-dock-wrapper').then(function($sidebar) {
			var sidebarLeft = $sidebar[0].getBoundingClientRect().left;

			cy.cGet('#comment-container-1').should(function($el) {
				var commentRight = $el[0].getBoundingClientRect().right;
				// Without the accompanying fix in place, this test would have failed with:
				// comment right vs sidebar left: expected 1335 to be at most 1174.8583984375
				expect(commentRight, 'comment right vs sidebar left').to.be.at.most(sidebarLeft);
			});
		});
	});

	it('Changes and Original shows the marked document next to the original.', function() {
		loadDocument('track_changes.odt');

		// When choosing Changes and Original from the View Changes menu:
		showTrackingButtons();
		cy.cGet('#compare-tracked-change-button').filter(':visible').click();
		cy.cGet('body').contains('[id^="compare-tracked-change-entry-"]', 'Changes and Original').click();
		cy.cGet('.compare-changes-labels').should('not.have.css', 'display', 'none');
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});

		// Then the left side shows every change marked and the right side the original:
		cy.cGet('#compare-changes-left-title').should('have.text', 'Changes');
		cy.cGet('#compare-changes-right-title').should('have.text', 'Initial Version');
		cy.getFrameWindow().should(function(win) {
			expect(win.app.activeDocument.activeModes, 'render modes of the two sides').to.deep.equal([0, 1]);
		});
		cy.getFrameWindow().should(function(win) {
			var hasMarkedTile = false;
			var hasOriginalTile = false;
			win.RenderManager.getTiles().forEach(function(tile) {
				if (!tile.hasContent() || tile.distanceFromView === Number.MAX_SAFE_INTEGER)
					return;
				if (tile.coords.mode === 0)
					hasMarkedTile = true;
				if (tile.coords.mode === 1)
					hasOriginalTile = true;
			});
			expect(hasMarkedTile, 'tiles with every change marked').to.be.true;
			expect(hasOriginalTile, 'tiles of the original').to.be.true;
		});

		// And the sides stay as they are when the document status arrives again, as the status
		// reports the same side-by-side mode for every pair:
		cy.getFrameWindow().then(function(win) {
			win.app.socket.sendMessage('status');
			helper.processToIdle(win);
		});
		cy.getFrameWindow().should(function(win) {
			expect(win.app.activeDocument.activeModes, 'render modes after a status').to.deep.equal([0, 1]);
		});

		// When switching to Side by Side, the original and the current document are shown:
		showTrackingButtons();
		cy.cGet('#compare-tracked-change-button').filter(':visible').click();
		cy.cGet('body').contains('[id^="compare-tracked-change-entry-"]', 'Side by Side').click();
		cy.cGet('#compare-changes-left-title').should('have.text', 'Initial Version');
		cy.cGet('#compare-changes-right-title').should('have.text', 'Current Version');
		cy.getFrameWindow().should(function(win) {
			expect(win.app.activeDocument.activeModes, 'render modes of the two sides').to.deep.equal([1, 2]);
		});
	});

	it('Changes and Original shows the changes marked after Hidden.', function() {
		loadDocument('manage_tracking_changes.odt');

		function chooseView(name) {
			showTrackingButtons();
			cy.cGet('#compare-tracked-change-button').filter(':visible').click();
			cy.cGet('body').contains('[id^="compare-tracked-change-entry-"]', name).click();
		}

		function marksShown(win) {
			return win.app.map['stateChangeHandler'].getItemValue('.uno:ShowTrackedChanges');
		}

		// Given Hidden, which turns the marks of the changes off:
		chooseView('Hidden');
		cy.getFrameWindow().should(function(win) {
			expect(marksShown(win), 'marks shown').to.equal('false');
		});

		// When choosing Changes and Original:
		chooseView('Changes and Original');
		cy.cGet('.compare-changes-labels').should('not.have.css', 'display', 'none');

		// Then the marks are shown again, so the left side shows every change marked:
		cy.getFrameWindow().should(function(win) {
			expect(win.app.activeDocument.activeModes, 'render modes of the two sides').to.deep.equal([0, 1]);
			expect(marksShown(win), 'marks shown').to.equal('true');
		});
	});
	it('Side by Side shows the marks of changes before their state is known.', function() {
		loadDocument('manage_tracking_changes.odt');
		// Given a view that has not heard the state of the marks of changes yet, as when the view
		// opens with the document:
		var sent = [];
		cy.getFrameWindow().then(function(win) {
			delete win.app.map['stateChangeHandler']._items['.uno:ShowTrackedChanges'];
			var sendMessage = win.app.socket.sendMessage.bind(win.app.socket);
			cy.stub(win.app.socket, 'sendMessage').callsFake(function(message) {
				if (String(message).indexOf('.uno:ShowTrackedChanges') !== -1)
					sent.push(String(message));
				return sendMessage.apply(null, arguments);
			});
		});
		// When choosing Side by Side:
		cy.getFrameWindow().then(function(win) {
			win.app.dispatcher.dispatch('viewchanges-sidebyside');
		});
		// Then the view asks for the marks to be shown, and does not toggle them blind:
		cy.wrap(sent).should(function(messages) {
			expect(messages, 'commands about the marks').to.have.length(1);
			expect(messages[0], 'command').to.contain('"value":true');
		});
	});

	it('An edit in Side by Side reaches the cached tiles of Changes and Original.', function() {
		function chooseView(name) {
			showTrackingButtons();
			cy.cGet('#compare-tracked-change-button').filter(':visible').click();
			cy.cGet('body').contains('[id^="compare-tracked-change-entry-"]', name).click();
		}

		function scrollBy(offset) {
			cy.getFrameWindow().then(function(win) {
				win.app.sectionContainer.getSectionWithName('scroll').scrollVerticalWithOffset(offset);
				helper.processToIdle(win);
			});
		}

		function tileKey(tile) {
			return [tile.coords.x, tile.coords.y, tile.coords.z, tile.coords.part, tile.coords.mode].join(',');
		}

		// Given a document of a few pages, shown as Changes and Original after a scroll down and
		// back, so the tiles of the lower part of both sides are cached off screen:
		loadDocument('track_changes.odt');
		helper.typeIntoDocument('Line{enter}'.repeat(60) + '{ctrl}{home}');
		chooseView('Changes and Original');
		cy.cGet('#compare-changes-left-title').should('have.text', 'Changes');
		scrollBy(1500);
		scrollBy(-1500);
		var cachedWireIds = {};
		cy.getFrameWindow().should(function(win) {
			var zoom = win.app.map.getZoom();
			win.RenderManager.getTiles().forEach(function(tile) {
				if ((tile.coords.mode === 0 || tile.coords.mode === 1) && tile.coords.z === zoom &&
					tile.distanceFromView !== 0 && tile.hasContent() && !tile.needsFetch())
					cachedWireIds[tileKey(tile)] = tile.wireId;
			});
			expect(Object.keys(cachedWireIds).length, 'cached tiles off screen').to.be.greaterThan(0);
		});

		// When switching to Side by Side and starting a new line at the top, which moves every
		// line below it:
		chooseView('Side by Side');
		cy.cGet('#compare-changes-left-title').should('have.text', 'Initial Version');
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});
		helper.typeIntoDocument('{enter}');
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});

		// Then, back in Changes and Original further down, the side with the changes is drawn
		// again wherever the original is: the engine reports one changed area for every render
		// mode, and the original is in both views, so its tiles follow the edit in any case.
		chooseView('Changes and Original');
		cy.cGet('#compare-changes-left-title').should('have.text', 'Changes');
		scrollBy(1500);
		cy.getFrameWindow().should(function(win) {
			var tiles = {};
			win.RenderManager.getTiles().forEach(function(tile) {
				tiles[tileKey(tile)] = tile;
			});
			var redrawn = 0;
			Object.keys(cachedWireIds).forEach(function(key) {
				var original = tiles[key];
				if (!original || original.coords.mode !== 1 || original.distanceFromView !== 0)
					return;
				if (original.wireId <= cachedWireIds[key])
					return;
				var markedKey = key.replace(/,1$/, ',0');
				var marked = tiles[markedKey];
				if (!marked || !(markedKey in cachedWireIds))
					return;
				expect(marked.wireId, 'tile ' + markedKey + ' drawn again').to.be.greaterThan(cachedWireIds[markedKey]);
				redrawn++;
			});
			expect(redrawn, 'tiles on screen drawn again on the original').to.be.greaterThan(0);
		});
	});

	it('The compact menu offers the views of the tracked changes.', function() {
		cy.viewport(1400, 600);
		helper.setupAndLoadDocument('writer/track_changes.odt', false, false, undefined, 'vector=false');
		desktopHelper.switchUIToCompact();

		function chooseView(entryId) {
			cy.cGet('#menu-editmenu').click();
			cy.cGet('#menu-changesmenu').click();
			cy.cGet('#menu-viewchangesmenu').click();
			cy.cGet('#menu-' + entryId).click();
			cy.getFrameWindow().then(function(win) {
				helper.processToIdle(win);
			});
		}

		// When choosing Changes and Original from Edit > Track Changes > View Changes:
		chooseView('viewchanges-changesandoriginal');

		// Then the marked document is shown next to the original:
		cy.cGet('#compare-changes-left-title').should('have.text', 'Changes');
		cy.cGet('#compare-changes-right-title').should('have.text', 'Initial Version');
		cy.getFrameWindow().should(function(win) {
			expect(win.app.activeDocument.activeModes, 'render modes of the two sides').to.deep.equal([0, 1]);
		});

		// And the menu marks that view as the current one:
		cy.cGet('#menu-editmenu').click();
		cy.cGet('#menu-changesmenu').click();
		cy.cGet('#menu-viewchangesmenu').click();
		cy.cGet('#menu-viewchanges-changesandoriginal > a').should('have.class', 'lo-menu-item-checked');
		cy.cGet('#menu-viewchanges-sidebyside > a').should('not.have.class', 'lo-menu-item-checked');
		cy.cGet('body').type('{esc}');
		cy.cGet('#menu-viewchangesmenu').should('not.be.visible');

		// When choosing Inline, the normal view is back:
		chooseView('viewchanges-inline');
		cy.getFrameWindow().should(function(win) {
			expect(win.app.activeDocument.activeLayout.type, 'layout').to.equal('ViewLayoutWriter');
			expect(win.app.activeDocument.activeModes, 'render modes').to.deep.equal([0]);
		});
	});

	it('Both sides of Changes and Original scroll together.', function() {
		// Given a document of several pages, shown as Changes and Original:
		loadDocument('track_changes.odt');
		for (var page = 1; page <= 4; page++) {
			helper.typeIntoDocument('Page ' + page + '{ctrl}{enter}');
		}
		cy.getFrameWindow().should(function(win) {
			expect(win.app.file.writer.pageRectangleList.length, 'pages').to.be.at.least(4);
		});
		showTrackingButtons();
		cy.cGet('#compare-tracked-change-button').filter(':visible').click();
		cy.cGet('body').contains('[id^="compare-tracked-change-entry-"]', 'Changes and Original').click();
		cy.cGet('#compare-changes-left-title').should('have.text', 'Changes');

		// When scrolling down:
		cy.getFrameWindow().then(function(win) {
			win.app.sectionContainer.getSectionWithName('scroll').scrollVerticalWithOffset(1500);
			helper.processToIdle(win);
		});

		// Then both sides show the same part of the document: the tiles in view sit at the same
		// positions on the side with the changes and on the original, and all of them are drawn.
		cy.getFrameWindow().should(function(win) {
			expect(win.app.activeDocument.activeLayout.scrollProperties.viewY, 'scroll offset').to.be.greaterThan(0);
			var positions = { 0: [], 1: [] };
			var drawn = true;
			win.RenderManager.getTiles().forEach(function(tile) {
				var coords = tile.coords;
				if (tile.distanceFromView === Number.MAX_SAFE_INTEGER || coords.z !== win.app.map.getZoom())
					return;
				if (coords.mode !== 0 && coords.mode !== 1)
					return;
				positions[coords.mode].push(coords.x + ',' + coords.y);
				drawn = drawn && tile.hasContent();
			});
			expect(positions[0].length, 'tiles in view on the side with the changes').to.be.greaterThan(0);
			expect(positions[0].sort(), 'tile positions on both sides').to.deep.equal(positions[1].sort());
			expect(drawn, 'every tile in view is drawn').to.be.true;
		});
	});

	it('The original side of Changes and Original ignores the mouse.', function() {
		// The canvas position, in CSS pixels, of the first line of the document on one side.
		function firstLineOn(win, side) {
			var layout = win.app.activeDocument.activeLayout;
			var point = new win.cool.SimplePoint(2018, 1518);
			point.mode = side === 'original' ? layout.pair.right : layout.pair.left;
			return {
				x: layout.documentToViewX(point) / win.app.dpiScale,
				y: layout.documentToViewY(point) / win.app.dpiScale,
			};
		}

		// Given Changes and Original, with the cursor at the end of the document:
		loadDocument('manage_tracking_changes.odt');
		helper.typeIntoDocument('{ctrl}{end}');
		showTrackingButtons();
		cy.cGet('#compare-tracked-change-button').filter(':visible').click();
		cy.cGet('body').contains('[id^="compare-tracked-change-entry-"]', 'Changes and Original').click();
		cy.cGet('#compare-changes-left-title').should('have.text', 'Changes');
		var cursorAtEnd;
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
			cursorAtEnd = win.app.file.textCursor.rectangle.y1;
		});

		// When clicking, double-clicking and right-clicking the first line on the original side:
		cy.getFrameWindow().then(function(win) {
			var position = firstLineOn(win, 'original');
			cy.cGet('#document-canvas').click(position.x, position.y);
			helper.waitForTimers(win, 'clicktimer');
			cy.cGet('#document-canvas').dblclick(position.x, position.y);
			helper.waitForTimers(win, 'clicktimer');
			cy.cGet('#document-canvas').rightclick(position.x, position.y);
			helper.processToIdle(win);
		});

		// Then the cursor stays where it was, nothing is selected and no context menu opens:
		cy.getFrameWindow().should(function(win) {
			expect(win.app.file.textCursor.rectangle.y1, 'cursor line').to.equal(cursorAtEnd);
			expect(win.TextSelections.isActive(), 'text selection').to.be.false;
		});
		cy.cGet('#jsd-context-menu-dropdown-overlay').should('not.exist');

		// While a click on the same line on the side with the changes moves the cursor there:
		cy.getFrameWindow().then(function(win) {
			var position = firstLineOn(win, 'changes');
			cy.cGet('#document-canvas').click(position.x, position.y);
		});
		cy.getFrameWindow().should(function(win) {
			expect(win.app.file.textCursor.rectangle.y1, 'cursor line').to.be.lessThan(cursorAtEnd);
		});
	});

	it('The labels of Changes and Original are in view when the view opens.', function() {
		// Given a window wide enough that the view opens on the first page at a larger zoom:
		cy.viewport(1600, 900);
		helper.setupAndLoadDocument('writer/track_changes.odt', false, false, undefined, 'vector=false');
		desktopHelper.switchUIToNotebookbar();
		cy.cGet('#Review-tab-label').click();

		// When opening Changes and Original:
		showTrackingButtons();
		cy.cGet('#compare-tracked-change-button').filter(':visible').click();
		cy.cGet('body').contains('[id^="compare-tracked-change-entry-"]', 'Changes and Original').click();
		cy.cGet('#compare-changes-left-title').should('have.text', 'Changes');
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});

		// Then both labels sit inside the document area, below the toolbar:
		cy.cGet('#document-canvas').then(function($canvas) {
			var canvasTop = $canvas[0].getBoundingClientRect().top;
			cy.cGet('#compare-changes-left-label').should(function($label) {
				expect($label[0].getBoundingClientRect().top, 'left label top').to.be.at.least(canvasTop);
			});
			cy.cGet('#compare-changes-right-label').should(function($label) {
				expect($label[0].getBoundingClientRect().top, 'right label top').to.be.at.least(canvasTop);
			});
		});
	});

	it('The close button of a side leaves for the normal view closest to the other side.', function() {
		loadDocument('track_changes.odt');

		function openView(name) {
			showTrackingButtons();
			cy.cGet('#compare-tracked-change-button').filter(':visible').click();
			cy.cGet('body').contains('[id^="compare-tracked-change-entry-"]', name).click();
			cy.cGet('.compare-changes-labels').should('not.have.css', 'display', 'none');
			cy.getFrameWindow().then(function(win) {
				helper.processToIdle(win);
			});
		}

		function expectNormalView(viewName) {
			cy.cGet('.compare-changes-labels').should('have.css', 'display', 'none');
			cy.getFrameWindow().should(function(win) {
				expect(win.app.activeDocument.activeLayout.type, 'layout').to.equal('ViewLayoutWriter');
				expect(win.app.activeDocument.activeModes, 'render modes').to.deep.equal([0]);
				var handler = win.app.map['stateChangeHandler'];
				expect(handler.getItemValue('viewchanges-' + viewName), viewName).to.equal('true');
				// The keyboard goes back to the document, so typing edits it right away.
				expect(win.app.map.hasFocus(), 'document has the keyboard').to.be.true;
			});
			cy.getFrameWindow().then(function(win) {
				helper.processToIdle(win);
			});
		}

		// When closing the original next to the changes, the changes stay, marked inline:
		openView('Changes and Original');
		cy.cGet('#compare-changes-right-title').should('have.text', 'Initial Version');
		cy.cGet('#compare-changes-right-close').should('have.attr', 'aria-label', 'Close').click();
		expectNormalView('inline');

		// When closing the initial version next to the current one, the current one stays, without
		// markup:
		openView('Side by Side');
		cy.cGet('#compare-changes-left-title').should('have.text', 'Initial Version');
		cy.cGet('#compare-changes-left-close').click();
		expectNormalView('hidden');

		// When closing the current version, the normal view shows the changes inline, as it cannot
		// show the initial version alone:
		openView('Side by Side');
		cy.cGet('#compare-changes-right-title').should('have.text', 'Current Version');
		cy.cGet('#compare-changes-right-close').click();
		expectNormalView('inline');
	});

	it('Typing after a click on the original side of Changes and Original edits nothing.', function() {
		// Given Changes and Original, with the cursor at the end of the document:
		loadDocument('manage_tracking_changes.odt');
		helper.typeIntoDocument('{ctrl}{end}');
		showTrackingButtons();
		cy.cGet('#compare-tracked-change-button').filter(':visible').click();
		cy.cGet('body').contains('[id^="compare-tracked-change-entry-"]', 'Changes and Original').click();
		cy.cGet('#compare-changes-left-title').should('have.text', 'Changes');
		var cursorAtEnd;
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
			var rectangle = win.app.file.textCursor.rectangle;
			cursorAtEnd = {x1: rectangle.x1, y1: rectangle.y1};
		});

		function boldState(win) {
			return win.app.map['stateChangeHandler'].getItemValue('.uno:Bold');
		}

		// When clicking the original side, typing and pressing Ctrl+B:
		clickOriginalSide();
		var boldBefore;
		cy.getFrameWindow().then(function(win) {
			boldBefore = boldState(win);
		});
		cy.cGet('#compare-changes-right-label').type('xyz{enter}{ctrl}b');
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});

		// Then the document stays as it is, with the cursor where it was:
		cy.getFrameWindow().should(function(win) {
			var cursor = win.app.file.textCursor.rectangle;
			expect(cursor.x1, 'cursor x').to.equal(cursorAtEnd.x1);
			expect(cursor.y1, 'cursor y').to.equal(cursorAtEnd.y1);
			expect(boldState(win), 'bold').to.equal(boldBefore);
		});

		// When pressing Escape, the keyboard goes back to the side with the changes, and typing
		// edits the document there:
		cy.cGet('#compare-changes-right-label').type('{esc}');
		cy.getFrameWindow().should(function(win) {
			expect(win.app.map.hasFocus(), 'document has the keyboard').to.be.true;
		});
		helper.typeIntoDocument('xyz{ctrl}b');
		cy.getFrameWindow().should(function(win) {
			expect(win.app.file.textCursor.rectangle.x1, 'cursor x').to.be.greaterThan(cursorAtEnd.x1);
			expect(boldState(win), 'bold').to.not.equal(boldBefore);
		});

		// When the original side has the keyboard, its close button is reached with Tab and
		// pressed with Enter, which leaves for the normal view with the changes inline, and the
		// keyboard goes back to the document:
		clickOriginalSide();
		cy.realPress('Tab');
		cy.cGet('#compare-changes-right-close').should('have.focus');
		cy.realPress('Enter');
		cy.getFrameWindow().should(function(win) {
			expect(win.app.activeDocument.activeLayout.type, 'layout').to.equal('ViewLayoutWriter');
			expect(win.app.map.hasFocus(), 'document has the keyboard').to.be.true;
		});
	});

	it('Copy on the original side of Changes and Original copies the selection.', function() {
		// Given Changes and Original with the text selected, and the keyboard on the original side:
		loadDocument('manage_tracking_changes.odt');
		helper.setDummyClipboardForCopy('text/plain');
		helper.selectAllText();
		showTrackingButtons();
		cy.cGet('#compare-tracked-change-button').filter(':visible').click();
		cy.cGet('body').contains('[id^="compare-tracked-change-entry-"]', 'Changes and Original').click();
		cy.cGet('#compare-changes-left-title').should('have.text', 'Changes');
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});
		clickOriginalSide();

		// When pressing Ctrl+C:
		cy.realPress(['Control', 'c']);

		// Then the selection is on the clipboard:
		cy.cGet('#copy-plain-container').should('contain.text', 'Managing changes for all users');
	});
});
