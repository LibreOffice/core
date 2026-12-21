/* global describe it cy beforeEach require Cypress expect */

var helper = require('../../common/helper');
const desktopHelper = require('../../common/desktop_helper');
const redlineHelper = require('../../common/redline_helper');

describe(['tagdesktop', 'tagnextcloud'], 'Track Changes', function () {

	beforeEach(function () {
		cy.viewport(1400, 600);
		helper.setupAndLoadDocument('writer/track_changes.odt', false, false, undefined, 'vector=false');
		cy.getFrameWindow().then((win) => {
			this.win = win;
		});
		desktopHelper.switchUIToCompact();
		cy.cGet('#toolbar-up [id^="sidebar"] button:visible').click();
		desktopHelper.selectZoomLevel('50', false);
	});

	// The overflow dropdown overlay sometimes lingers after clicking a
	// toolitem inside it (e.g. #insertannotation from the folded "other"
	// group). Dismiss it if present so subsequent clicks on the overflow
	// arrow or menubar are not intercepted.
	function dismissOverflowOverlayIfPresent() {
		cy.cGet('body').then(($body) => {
			const overlay = $body.find('.jsdialog-overlay');
			if (overlay.length) {
				cy.wrap(overlay).click({ force: true });
			}
		});
	}

	it('Accept All', function () {
		helper.typeIntoDocument('Hello World');
		helper.processToIdle(this.win);
		for (var n = 0; n < 2; n++) {
			desktopHelper.openOverflowGroup('overflow-button-other-toptoolbar');
			cy.cGet('#insertannotation').click();
			cy.cGet('#annotation-modify-textarea-new').type('some text' + n, { force: true });
			cy.cGet('#annotation-save-new').click({force: true});
			dismissOverflowOverlayIfPresent();
			helper.processToIdle(this.win);
		}
		redlineHelper.enableRecord(this.win);

		desktopHelper.openOverflowGroup('overflow-button-other-toptoolbar');
		cy.cGet('#insertannotation').click();
		cy.cGet('#annotation-modify-textarea-new').type('some text2', { force: true });
		cy.cGet('#annotation-save-new').click({force: true});
		dismissOverflowOverlayIfPresent();
		helper.processToIdle(this.win);
		helper.typeIntoDocument('{home}');
		cy.cGet('div.cool-annotation').should('have.length', 3);

		cy.cGet('#comment-container-2').should('contain','some text1');
		cy.cGet('#comment-container-2 .cool-annotation-menubar .cool-annotation-menu').click();
		cy.cGet('body').contains('.ui-combobox-entry.jsdialog.ui-grid-cell', 'Remove').click();
		cy.cGet('#comment-container-2').should('have.class','tracked-deleted-comment-show');
		cy.cGet('#comment-container-2').should('contain','some text1');
		cy.cGet('div.cool-annotation').should('have.length', 3);

		redlineHelper.confirmChange(this.win, 'Accept All');
		cy.cGet('#comment-container-1').should('contain','some text0');
		cy.cGet('#comment-container-2').should('not.exist');
		cy.cGet('#comment-container-3').should('contain','some text2');
		cy.cGet('div.cool-annotation').should('have.length', 2);

		helper.clearAllText();
		helper.selectAllText();
		helper.processToIdle(this.win);
		redlineHelper.confirmChange(this.win, 'Accept All');
		helper.typeIntoDocument('{ctrl}a');
		helper.textSelectionShouldNotExist();
	});

	it('Reject All', function () {
		helper.setDummyClipboardForCopy();
		helper.typeIntoDocument('Hello World');
		helper.processToIdle(this.win);
		for (var n = 0; n < 2; n++) {
			desktopHelper.openOverflowGroup('overflow-button-other-toptoolbar');
			cy.cGet('#insertannotation').click();
			cy.cGet('#annotation-modify-textarea-new').type('some text' + n, { force: true });
			cy.cGet('#annotation-save-new').click({force: true});
			dismissOverflowOverlayIfPresent();
			helper.processToIdle(this.win);
		}
		redlineHelper.enableRecord(this.win);

		desktopHelper.openOverflowGroup('overflow-button-other-toptoolbar');
		cy.cGet('#insertannotation').click();
		cy.cGet('#annotation-modify-textarea-new').type('some text2', { force: true });
		cy.cGet('#annotation-save-new').click({force: true});
		dismissOverflowOverlayIfPresent();
		helper.processToIdle(this.win);
		helper.typeIntoDocument('{home}');
		cy.cGet('div.cool-annotation').should('have.length', 3);

		cy.cGet('#comment-container-2').should('contain','some text1');
		cy.cGet('#comment-container-2 .cool-annotation-menubar .cool-annotation-menu').click();
		cy.cGet('body').contains('.ui-combobox-entry.jsdialog.ui-grid-cell', 'Remove').click();
		cy.cGet('#comment-container-2').should('have.class','tracked-deleted-comment-show');
		cy.cGet('#comment-container-2').should('contain','some text1');
		cy.cGet('div.cool-annotation').should('have.length', 3);

		redlineHelper.confirmChange(this.win, 'Reject All');
		cy.cGet('#comment-container-1').should('contain','some text0');
		cy.cGet('#comment-container-2').should('contain','some text1');
		cy.cGet('#comment-container-2').should('not.have.class','tracked-deleted-comment-show');
		cy.cGet('#comment-container-3').should('not.exist');
		cy.cGet('div.cool-annotation').should('have.length', 2);

		helper.clearAllText();
		helper.selectAllText();
		helper.processToIdle(this.win);
		redlineHelper.confirmChange(this.win, 'Reject All');
		cy.cGet('#document-container').click();
		helper.selectAllText();
		helper.processToIdle(this.win);
		helper.copy();
		helper.expectTextForClipboard('Hello World');
	});

	it('Compare documents', function () {
		// Given an ~empty (new) document:
		desktopHelper.switchUIToNotebookbar();
		cy.cGet('#Review-tab-label').click();

		// When comparing it with an old document that has some content:
		// Without the accompanying fix in place, this test would have failed with:
		// - Timed out retrying after 10000ms: Expected to find element: #Review-container .unoCompareDocuments, but never found it.
		// i.e. the notebookbar didn't have a doc compare button.
		cy.cGet('#Review-container .unoCompareDocuments').filter(':visible').click();
		cy.cGet('#comparedocuments[type=file]').attachFile({ filePath: 'desktop/writer/track_changes_old.odt', encoding: 'binary' });

		// Then make sure the Manage Changes panel in the sidebar finds a deletion, and no dialog
		// opens:
		cy.cGet('#sidebar-dock-wrapper #writerchanges img.swresredline_deletedimg').should('be.visible');
		cy.cGet('#AcceptRejectChangesDialog').should('not.exist');
		// And the finished compare shows Changes and Original:
		cy.cGet('#compare-changes-right-title').should('have.text', 'track_changes_old.odt: Initial Version');
		helper.processToIdle(this.win);

		// And when entering doc compare mode:
		desktopHelper.openOverflowGroup('overflow-button-review-tracking');
		cy.cGet('#compare-tracked-change-button').filter(':visible').click();
		cy.cGet('#compare-tracked-change-entry-1').click();

		// Then the left label should show the old document name:
		cy.cGet('#compare-changes-left-title').should(function($el) {
			expect($el.text()).to.match(/^track_changes_old\.odt/);
		});
	});

	it('Compare documents opens the changes next to the original', function () {
		// Given a document:
		desktopHelper.switchUIToNotebookbar();
		cy.cGet('#Review-tab-label').click();

		// When comparing it with an old version:
		cy.cGet('#comparedocuments[type=file]').attachFile({ filePath: 'desktop/writer/track_changes_old.odt', encoding: 'binary' });

		// Then Changes and Original shows the document with the changes next to the old version:
		cy.cGet('#compare-changes-left-title').should(function($el) {
			expect($el.text()).to.match(/: Changes$/);
		});
		cy.cGet('#compare-changes-right-title').should('have.text', 'track_changes_old.odt: Initial Version');
		cy.getFrameWindow().should(function(win) {
			expect(win.app.activeDocument.activeModes, 'render modes of the two sides').to.deep.equal([0, 1]);
		});

		// And each title says who last edited that version:
		cy.cGet('#compare-changes-left-subtitle').should(function($el) {
			expect($el.text()).to.match(/^Last edited by /);
		});
		cy.cGet('#compare-changes-right-subtitle').should(function($el) {
			expect($el.text()).to.match(/^Last edited by /);
		});
	});

	it('Compare remote documents', function () {
		// Given a document:
		desktopHelper.switchUIToNotebookbar();
		// Switch to the 'Review' tab.
		cy.cGet('#Review-tab-label').click();

		// When getting an Action_CompareDocuments message with a filename:
		cy.getFrameWindow().then(function(win) {
			const message = {
				'MessageId': 'Action_CompareDocuments',
				'Values': {
					'url': 'https://www.example.com/dummy',
					'filename': 'remote_old.odt',
				}
			};
			win.postMessage(JSON.stringify(message), '*');
		});

		// Then the finished compare shows Changes and Original, with the old document name on the
		// right:
		cy.cGet('#compare-changes-right-title').should('have.text', 'remote_old.odt: Initial Version');
		helper.processToIdle(this.win);

		// And the doc compare mode left label should show the old document name:
		// Click on 'Tracking' -> 'View Changes'.
		cy.cGet('#review-tracking').click();
		// If this is visible or not is not interesting, we want to assert the resulting
		// title.
		cy.cGet('#compare-tracked-change-button').click({force: true});
		cy.cGet('#compare-tracked-change-entry-1').click();
		cy.cGet('#compare-changes-left-title').should(function($el) {
			expect($el.text()).to.match(/^remote_old\.odt/);
		});
	});

	it('View Changes mode has tiles for both modes', function () {
		// Given a document with tracked changes:
		desktopHelper.switchUIToNotebookbar();
		// No labels by default:
		cy.cGet('.compare-changes-labels').should('have.css', 'display', 'none');

		cy.cGet('#Review-tab-label').click();

		// When entering doc compare mode via View Changes:
		desktopHelper.openOverflowGroup('overflow-button-review-tracking');
		cy.cGet('#compare-tracked-change-button').filter(':visible').click();
		cy.cGet('#compare-tracked-change-entry-1').click();

		// Then tiles should exist for both mode=1 (LeftSide) and mode=2 (RightSide)
		// with content:
		cy.getFrameWindow().then(function(win) {
			cy.wrap(null).should(function() {
				const tiles = win.RenderManager.getTiles();
				let hasMode1 = false;
				let hasMode2 = false;
				tiles.forEach(function(tile) {
					if (tile.coords.mode === 1 && tile.hasContent() && tile.distanceFromView < Number.MAX_SAFE_INTEGER) {
						hasMode1 = true;
					}
					if (tile.coords.mode === 2 && tile.hasContent() && tile.distanceFromView < Number.MAX_SAFE_INTEGER) {
						hasMode2 = true;
					}
				});
				// Without the accompanying fix in place, this test would have failed with:
				// Timed out retrying after 10000ms: mode=1 (LeftSide) tiles with content and valid distance: expected false to be true
				// i.e. left side tiles were missing.
				expect(hasMode1, 'mode=1 (LeftSide) tiles with content and valid distance').to.be.true;
				expect(hasMode2, 'mode=2 (RightSide) tiles with content and valid distance').to.be.true;
			});
		});
		// Labels should be visible:
		cy.cGet('.compare-changes-labels').should('not.have.css', 'display', 'none');
	});

	it('Tooltip position in compare changes mode', function () {
		// Given a document in compare changes mode:
		desktopHelper.switchUIToNotebookbar();
		cy.cGet('#Review-tab-label').click();
		desktopHelper.openOverflowGroup('overflow-button-review-tracking');
		cy.cGet('#compare-tracked-change-button').filter(':visible').click();
		cy.cGet('#compare-tracked-change-entry-1').click();
		cy.cGet('.compare-changes-labels').should('not.have.css', 'display', 'none');

		// When faking a tooltip message for a tracked change on the right side:
		cy.getFrameWindow().then(function(win) {
			win.app.map.uiManager.showDocumentTooltip({
				type: 'generaltooltip',
				text: 'Inserted: LocalUser#0 - 02/11/2026 11:44:56',
				rectangle: '5785, 2293, 1240, 275',
			});
		});

		// Then the tooltip should appear on the right half of the viewport:
		// Without the accompanying fix in place, this test would have failed, the
		// tooltip x position was too small (on the left side, outside the right page).
		// The viewport size is 1400, so the mid point is 700, the good position is 988, the
		// bad one is 671.
		cy.cGet('.ui-tooltip').should(function($el) {
			const left = parseFloat($el.css('left'));
			const viewportMidpoint = Cypress.config('viewportWidth') / 2;
			expect(left, 'tooltip left position').to.be.greaterThan(viewportMidpoint);
		});
	});

	it('Tooltip anchor rectangles in compare changes mode', function () {
		// Given a document in compare changes mode:
		desktopHelper.switchUIToNotebookbar();
		cy.cGet('#Review-tab-label').click();
		desktopHelper.openOverflowGroup('overflow-button-review-tracking');
		cy.cGet('#compare-tracked-change-button').filter(':visible').click();
		cy.cGet('#compare-tracked-change-entry-1').click();
		cy.cGet('.compare-changes-labels').should('not.have.css', 'display', 'none');

		// When faking a tooltip message with anchor rectangles for a deletion:
		cy.getFrameWindow().then(function(win) {
			win.app.map.uiManager.showDocumentTooltip({
				type: 'generaltooltip',
				text: 'Deleted: LocalUser#0 - 02/19/2026 14:54:27',
				rectangle: '1418, 1701, 9971, 529',
				redlineType: 'Delete',
				anchorRectangles: ['1418, 1966, 2390, 264', '2159, 1701, 9231, 264'],
			});
		});

		// Then we should have two tooltip anchor sections, one on each side:
		const viewportMidpoint = Cypress.config('viewportWidth') / 2;
		cy.cGet('[id="test-div-tooltip anchor left"]').should(function(elements) {
			const left = parseFloat(elements[0].style.left);
			// left section position: expected 153 to be below 500
			expect(left, 'left section position').to.be.lessThan(viewportMidpoint);
		});
		cy.cGet('[id="test-div-tooltip anchor right"]').should(function(elements) {
			const left = parseFloat(elements[0].style.left);
			// right section position: expected 786 to be above 500
			expect(left, 'right section position').to.be.greaterThan(viewportMidpoint);
		});
	});

	it('Context toolbar position in compare changes mode', function () {
		// Given a document in compare changes mode with some text:
		desktopHelper.switchUIToNotebookbar();
		helper.typeIntoDocument('x');
		cy.cGet('#Review-tab-label').click();
		desktopHelper.openOverflowGroup('overflow-button-review-tracking');
		cy.cGet('#compare-tracked-change-button').filter(':visible').click();
		cy.cGet('#compare-tracked-change-entry-1').click();
		cy.cGet('.compare-changes-labels').should('not.have.css', 'display', 'none');

		// Closing the View Changes sub-menu leaves the outer overflow dropdown
		// overlay in place at this viewport width, which would swallows the first
		// of the upcoming click from dblclick. Better to Dismiss it before double-clicking.
		dismissOverflowOverlayIfPresent();

		// When double-clicking at the cursor position on the right side to create a selection:
		helper.getBlinkingCursorPosition('cursorPos');
		helper.clickAt('cursorPos', true);

		// Then the context toolbar should appear on the right half of the viewport:
		// Without the accompanying fix in place, this test would have failed, the
		// context toolbar x position was too small (on the left side, outside the right page).
		cy.cGet('#context-toolbar').should('not.have.class', 'hidden').should(function(elements) {
			const left = parseFloat(elements[0].style.left);
			const viewportMidpoint = Cypress.config('viewportWidth') / 2;
			// Context toolbar x position: 716 to be above 500; was 66.
			expect(left, 'context toolbar left position').to.be.greaterThan(viewportMidpoint);
		});
	});

	it('Zoom out updates visible area in compare changes mode', function () {
		// Given a document in compare changes mode:
		desktopHelper.switchUIToNotebookbar();
		cy.cGet('#Review-tab-label').click();
		desktopHelper.openOverflowGroup('overflow-button-review-tracking');
		cy.cGet('#compare-tracked-change-button').filter(':visible').click();
		cy.cGet('#compare-tracked-change-entry-1').click();
		cy.cGet('.compare-changes-labels').should('not.have.css', 'display', 'none');

		// When zooming out:
		let initialWidth = 0;
		cy.getFrameWindow().then(function(win) {
			cy.wrap(null).should(function() {
				initialWidth = win.app.activeDocument.activeLayout.viewedRectangle.width;
				expect(initialWidth, 'initial viewedRectangle.width').to.be.greaterThan(0);
			});
		});
		desktopHelper.zoomOut();

		// Then the visible area width (in twips) should increase, since each pixel now covers
		// more twips at a smaller zoom level:
		cy.getFrameWindow().then(function(win) {
			cy.wrap(null).should(function() {
				let newWidth = win.app.activeDocument.activeLayout.viewedRectangle.width;
				// Without the accompanying fix in place, this test would have failed, the
				// visible area was not updated on zoom change: 14689 didn't
				// increase to 17627
				expect(newWidth, 'viewedRectangle.width after zoom out').to.be.greaterThan(initialWidth);
			});
		});
	});

	it('Comment scrolls with document in compare changes mode', function () {
		// Given a document with a comment in compare changes mode:
		desktopHelper.switchUIToNotebookbar();
		cy.cGet('#Insert-tab-label').click();
		cy.cGet('#Insert .unoInsertAnnotation').click();
		cy.cGet('#annotation-modify-textarea-new').should('exist');
		cy.cGet('#annotation-modify-textarea-new').type('some text');
		cy.cGet('#annotation-save-new').click();
		cy.cGet('.cool-annotation-content-wrapper').should('exist');
		cy.cGet('#Review-tab-label').click();
		desktopHelper.openOverflowGroup('overflow-button-review-tracking');
		cy.cGet('#compare-tracked-change-button').filter(':visible').click();
		cy.cGet('#compare-tracked-change-entry-1').click();
		cy.cGet('.compare-changes-labels').should('not.have.css', 'display', 'none');

		// When scrolling down:
		let initialTop;
		cy.cGet('#comment-container-1').then(function($el) {
			initialTop = $el.position().top;
		});
		cy.getFrameWindow().then(function(win) {
			win.app.sectionContainer.getSectionWithName('scroll').scrollVerticalWithOffset(100);
		});

		// Then the comment should move up:
		// Without the accompanying fix in place, this test would have failed with:
		// - comment top after scroll: expected 207 to be below 207
		// while it reduced to 189 with the fix.
		cy.cGet('#comment-container-1').should(function($el) {
			expect($el.position().top, 'comment top after scroll').to.be.lessThan(initialTop);
		});

		// Also verify the comment is to the right of the "new" page (right half),
		// not between the two pages:
		cy.getFrameWindow().then(function(win) {
			// Compute the right edge of the right-side page in view coordinates.
			var layout = win.app.activeDocument.activeLayout;
			var rightEdgePoint = new win.cool.SimplePoint(win.app.activeDocument.fileSize.pX, 0);
			rightEdgePoint.mode = 2; // TileMode.RightSide
			var rightPageEdge = layout.documentToViewX(rightEdgePoint) / win.app.dpiScale;
			cy.cGet('#comment-container-1').should(function($el) {
				// Without the accompanying fix in place, this test would have failed with:
				// - comment left position: expected 593 to be above 747
				// i.e. the comment left is 1247.125 with the fix.
				expect($el.position().left, 'comment left position').to.be.greaterThan(rightPageEdge);
			});
		});
	});

	it.skip('Comment Undo-Redo', function () {
		for (var n = 0; n < 2; n++) {
			desktopHelper.openOverflowGroup('overflow-button-other-toptoolbar');
			cy.cGet('#insertannotation').click();
			cy.cGet('#annotation-modify-textarea-new').type('some text' + n);
			cy.cGet('#annotation-save-new').click();
			// Wait for animation
			cy.wait(500);
		}
		redlineHelper.enableRecord(this.win);

		desktopHelper.openOverflowGroup('overflow-button-other-toptoolbar');
		cy.cGet('#insertannotation').click();
		cy.cGet('#annotation-modify-textarea-new').type('some text2');
		cy.cGet('#annotation-save-new').click();
		cy.wait(500);
		helper.typeIntoDocument('{home}');
		cy.cGet('div.cool-annotation').should('have.length', 3);

		// simple undo
		cy.cGet('#undo').click();
		cy.cGet('#comment-container-3').should('not.exist');
		cy.cGet('div.cool-annotation').should('have.length', 2);

		// simple redo
		cy.wait(500);
		cy.cGet('#redo').click();
		cy.cGet('#map').focus();
		helper.typeIntoDocument('{home}');
		cy.cGet('#comment-container-3').should('contain','some text2');
		cy.cGet('div.cool-annotation').should('have.length', 3);

		// undo removed comment
		cy.cGet('#comment-container-2').should('contain','some text1');
		cy.cGet('#comment-container-2 .cool-annotation-menubar .cool-annotation-menu').click();
		cy.cGet('body').contains('.ui-combobox-entry.jsdialog.ui-grid-cell', 'Remove').click();
		cy.cGet('#comment-container-2').should('have.class','tracked-deleted-comment-show');
		cy.cGet('div.cool-annotation').should('have.length', 3);
		cy.cGet('#undo').click();

		cy.cGet('#comment-container-2').should('contain','some text1');
		cy.cGet('#comment-container-2').should('not.have.class','tracked-deleted-comment-show');
		cy.cGet('div.cool-annotation').should('have.length', 3);

		// redo
		cy.cGet('#redo').click();
		cy.wait(500);

		cy.cGet('#comment-container-2').should('contain','some text1');
		cy.cGet('#comment-container-2').should('have.class','tracked-deleted-comment-show');
		cy.cGet('div.cool-annotation').should('have.length', 3);

	});

	it('Compare documents shows a formatting change', function () {
		// Given a document with some text:
		helper.typeIntoDocument('Hello world');
		helper.processToIdle(this.win);

		// When comparing it with an old version where the same text has a bold word:
		cy.cGet('#comparedocuments[type=file]').attachFile({ filePath: 'desktop/writer/track_changes_format_old.odt', encoding: 'binary' });

		// Then the Manage Changes panel in the sidebar lists one formatting change and no text
		// change:
		cy.cGet('#sidebar-dock-wrapper #writerchanges img.swresredline_formattedimg').should('have.length', 1);
		cy.cGet('#sidebar-dock-wrapper #writerchanges img.swresredline_insertedimg').should('not.exist');
		cy.cGet('#sidebar-dock-wrapper #writerchanges img.swresredline_deletedimg').should('not.exist');
	});
});

describe(['tagdesktop'], 'Restricted user tracked changes dialog button state', function() {
	function openManageChangesDialog() {
		desktopHelper.switchUIToNotebookbar();
		cy.getFrameWindow().then(function(win) {
			win.app.map.sendUnoCommand('.uno:AcceptTrackedChanges');
		});
		cy.cGet('#AcceptRejectChangesDialog').should('be.visible');
		cy.getFrameWindow().then((win) => helper.processToIdle(win));
		cy.cGet('#writerchanges .ui-treeview-entry').should('have.length.at.least', 1);
		cy.cGet('#writerchanges .ui-treeview-entry').first().click();
		cy.getFrameWindow().then((win) => helper.processToIdle(win));
	}

	it('Accept and reject buttons are disabled for restricted user', function() {
		helper.setupAndLoadDocument('writer/manage_tracking_changes.odt',
			/* isMultiUser */ false, /* copyCertificates copies .wopi.json */ true, undefined, 'vector=false');
		openManageChangesDialog();

		// When loading writer/manage_tracking_changes.odt.wopi.json, which
		// has IsUserRestricted=true and Test_RestrictedCommandList containing
		// the accept/reject UNO commands, all four buttons must be disabled
		cy.cGet('#accept-button').should('have.attr', 'disabled');
		cy.cGet('#reject-button').should('have.attr', 'disabled');
		cy.cGet('#acceptall-button').should('have.attr', 'disabled');
		cy.cGet('#rejectall-button').should('have.attr', 'disabled');
	});

	it('Accept and reject buttons are enabled for unrestricted user', function() {
		helper.setupAndLoadDocument('writer/manage_tracking_changes.odt',
			/* isMultiUser */ false, /* copyCertificates copies .wopi.json */ false, undefined, 'vector=false');
		openManageChangesDialog();

		// Without the .wopi.json the user is not restricted,
		// so all four buttons must be enabled
		cy.cGet('#accept-button').should('not.have.attr', 'disabled');
		cy.cGet('#reject-button').should('not.have.attr', 'disabled');
		cy.cGet('#acceptall-button').should('not.have.attr', 'disabled');
		cy.cGet('#rejectall-button').should('not.have.attr', 'disabled');
	});
});

describe(['tagdesktop'], 'Restricted user review mode and record menu', function() {
	// Each review_mode_restricted* and record_menu_restricted* document has a .wopi.json that
	// makes the user restricted, with a Test_RestrictedCommandList naming the recording commands
	// it blocks. Without the .wopi.json the same document opens for an unrestricted user.
	function loadDocument(fileName, restricted) {
		cy.viewport(2048, 1080);
		helper.setupAndLoadDocument('writer/' + fileName,
			/* isMultiUser */ false, /* copyCertificates copies .wopi.json */ restricted, undefined, 'vector=false');
		desktopHelper.switchUIToNotebookbar();
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});
	}

	function assertOpenMenuEntries(expected) {
		desktopHelper.getOpenMenuEntries().should(function($entries) {
			var texts = $entries.toArray().map(function(entry) {
				return entry.textContent.trim();
			});
			expect(texts).to.deep.equal(expected);
		});
	}

	function openModeMenu(currentMode) {
		cy.cGet('#viewModeDropdownButton-button').should('have.text', currentMode);
		cy.cGet('#viewModeDropdownButton-button').click();
	}

	function openRecordMenu() {
		desktopHelper.selectNotebookbarTab('Review');
		desktopHelper.getNbIconArrow('TrackChanges', 'Review').click();
	}

	it('Review Mode is not offered to a restricted user', function() {
		loadDocument('review_mode_restricted.odt', true);
		desktopHelper.selectNotebookbarTab('Review');
		cy.cGet('#Review-container.notebookbar #review-accept-tracked-changes:visible').should('exist');
		desktopHelper.getNbItem('TrackChanges', 'Review').should('not.exist');
		openModeMenu('Editing');
		assertOpenMenuEntries(['Viewing Mode', 'Editing Mode']);
	});

	it('Review Mode is offered to an unrestricted user', function() {
		loadDocument('review_mode_restricted.odt', false);
		openModeMenu('Editing');
		assertOpenMenuEntries(['Viewing Mode', 'Editing Mode', 'Review Mode']);
	});

	it('A restricted user in a recording document cannot leave review mode for editing', function() {
		loadDocument('review_mode_restricted_recording.odt', true);
		cy.getFrameWindow().then(function(win) {
			cy.spy(win.app.socket, 'sendMessage').as('sendMessage');
		});
		openModeMenu('Reviewing');
		assertOpenMenuEntries(['Viewing Mode', 'Review Mode']);

		// Viewing mode needs no change to recording, so the restricted user still reaches it
		// without sending the command that stops recording.
		cy.cGet('body').contains('.modalpopup [role="option"]', 'Viewing Mode').click();
		cy.cGet('#viewModeDropdownButton-button').should('have.text', 'Viewing');
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});
		cy.get('@sendMessage').should(function(sendMessage) {
			var stops = sendMessage.getCalls().filter(function(call) {
				return String(call.args[0]).indexOf('.uno:TrackChanges?TrackChanges:bool=false') >= 0;
			});
			expect(stops).to.have.length(0);
		});
	});

	it('An unrestricted user in a recording document can leave review mode for editing', function() {
		loadDocument('review_mode_restricted_recording.odt', false);
		openModeMenu('Reviewing');
		assertOpenMenuEntries(['Viewing Mode', 'Editing Mode', 'Review Mode']);
		cy.cGet('body').contains('.modalpopup [role="option"]', 'Editing Mode').click();
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});
		cy.cGet('#viewModeDropdownButton-button').should('have.text', 'Editing');
		helper.waitForMapState('.uno:TrackChanges', 'false');
	});

	it('The record menu leaves out an entry that is blocked for a restricted user', function() {
		loadDocument('record_menu_restricted.odt', true);
		openRecordMenu();
		assertOpenMenuEntries(['Off', 'All users']);
	});

	it('The record menu shows every entry to an unrestricted user', function() {
		loadDocument('record_menu_restricted.odt', false);
		openRecordMenu();
		assertOpenMenuEntries(['Off', 'This user', 'All users']);
	});
});

describe(['tagdesktop'], 'Manage Changes sidebar panel', function() {
	beforeEach(function() {
		cy.viewport(1600, 900);
		helper.setupAndLoadDocument('writer/manage_tracking_changes.odt', false, false, undefined, 'vector=false');
		desktopHelper.switchUIToNotebookbar();
	});

	it('Manage in the Review tab shows the panel in the sidebar, and hides it again', function() {
		// Clicks Manage, which a folded Tracking group shows only in its popup.
		function clickManage() {
			cy.getFrameWindow().then(function(win) {
				helper.processToIdle(win);
				cy.then(function() {
					var manage = win.document.querySelector('#review-accept-tracked-changes');
					if (!manage || !manage.checkVisibility())
						desktopHelper.openOverflowGroup('overflow-button-review-tracking');
				});
			});
			cy.cGet('#review-accept-tracked-changes').filter(':visible').click();
		}

		// When clicking Manage in the Review tab:
		desktopHelper.selectNotebookbarTab('Review');
		clickManage();

		// Then the list of changes is in the sidebar, and no dialog opens with it:
		cy.cGet('#sidebar-dock-wrapper #writerchanges .ui-treeview-entry').should('have.length.greaterThan', 3);
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});
		cy.getFrameWindow().should(function(win) {
			expect(win.app.map.jsdialog.hasDialogOpened(), 'a dialog is open').to.be.false;
		});

		// When clicking Manage again:
		clickManage();

		// Then the sidebar with the panel is hidden:
		cy.cGet('#sidebar-dock-wrapper').should('not.be.visible');
	});

	it('Manage in the Edit menu shows the panel in the sidebar', function() {
		// When choosing Edit > Track Changes > Manage in the compact view:
		desktopHelper.switchUIToCompact();
		cy.cGet('#menu-editmenu').click();
		cy.cGet('#menu-changesmenu').click();
		cy.cGet('#menu-managetrackedchanges').click();

		// Then the list of changes is in the sidebar, and no dialog opens with it:
		cy.cGet('#sidebar-dock-wrapper #writerchanges .ui-treeview-entry').should('have.length.greaterThan', 3);
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});
		cy.cGet('#AcceptRejectChangesDialog').should('not.exist');
	});

	it('The panel opens in the sidebar, selects a change and accepts all changes', function() {
		// When opening the Manage Changes deck:
		cy.getFrameWindow().then(function(win) {
			win.app.map.sendUnoCommand('.uno:SidebarDeck.SwManageChangesDeck');
		});

		// Then the list of changes is in the sidebar, and no dialog opens with it:
		cy.cGet('#sidebar-dock-wrapper #writerchanges .ui-treeview-entry').should('have.length.greaterThan', 3);
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});
		cy.getFrameWindow().should(function(win) {
			expect(win.app.map.jsdialog.hasDialogOpened(), 'a dialog is open').to.be.false;
		});

		// When clicking a change in the list while nothing is selected in the document:
		helper.typeIntoDocument('{ctrl}{end}');
		cy.getFrameWindow().should(function(win) {
			expect(win.TextSelections.isActive(), 'text selection').to.be.false;
		});
		cy.cGet('#sidebar-dock-wrapper #writerchanges .ui-treeview-entry').filter(':visible').eq(1).click();

		// Then the document selects that change:
		cy.getFrameWindow().should(function(win) {
			expect(win.TextSelections.isActive(), 'text selection').to.be.true;
		});

		// When accepting all changes from the panel:
		cy.cGet('#sidebar-dock-wrapper #acceptall').click();

		// Then no change is left in the list:
		cy.cGet('#sidebar-dock-wrapper #writerchanges .ui-treeview-entry').should('have.length', 0);
	});

	it('The Filter tab of the panel opens', function() {
		// When opening the Manage Changes deck:
		cy.getFrameWindow().then(function(win) {
			win.app.map.sendUnoCommand('.uno:SidebarDeck.SwManageChangesDeck');
		});
		cy.cGet('#sidebar-dock-wrapper #writerchanges .ui-treeview-entry').should('have.length.greaterThan', 3);

		// And opening the Filter tab:
		cy.cGet('#sidebar-dock-wrapper #tabcontrol-2').click();

		// Then the filter page shows in place of the list:
		cy.cGet('#sidebar-dock-wrapper #filter').should('be.visible');
		cy.cGet('#sidebar-dock-wrapper #RedlineFilterPage #datecond').should('be.visible');
		cy.cGet('#sidebar-dock-wrapper #view').should('not.be.visible');
	});

	it('The panel stays inside the sidebar', function() {
		function expectPanelInsideSidebar(win) {
			var dock = win.document.getElementById('sidebar-dock-wrapper');
			var panel = dock.querySelector('#tabcontrol');
			expect(dock.scrollLeft, 'sideways scroll of the sidebar').to.equal(0);
			expect(panel.getBoundingClientRect().right, 'right edge of the panel')
				.to.be.at.most(dock.getBoundingClientRect().right);
		}

		// When opening the Manage Changes deck:
		cy.getFrameWindow().then(function(win) {
			win.app.map.sendUnoCommand('.uno:SidebarDeck.SwManageChangesDeck');
		});
		cy.cGet('#sidebar-dock-wrapper #writerchanges .ui-treeview-entry').should('have.length.greaterThan', 3);
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});

		// Then the whole panel is inside the sidebar:
		cy.getFrameWindow().should(expectPanelInsideSidebar);

		// When clicking a change in the list:
		cy.cGet('#sidebar-dock-wrapper #writerchanges .ui-treeview-entry').filter(':visible').eq(1).click();
		cy.cGet('#sidebar-dock-wrapper #writerchanges .ui-treeview-entry.selected').should('exist');

		// Then the sidebar stays where it was:
		cy.getFrameWindow().should(expectPanelInsideSidebar);
	});

	function expectSelectedRow(id) {
		cy.cGet('#sidebar-dock-wrapper #writerchanges .ui-treeview-entry.selected').should('have.length', 1)
			.and('have.id', id);
	}

	function clickOnFirstChangeSelectsIt() {
		// Note where the cursor is drawn inside the first change, which starts the document.
		helper.typeIntoDocument('{ctrl}{home}{rightarrow}');
		helper.getBlinkingCursorPosition('inFirstChange');

		// Select the second change, which is in a table, in the list. Then move the cursor with the
		// keyboard, which leaves the list as it is, to the start of the table and up out of it.
		cy.cGet('#sidebar-dock-wrapper #writerchanges .ui-treeview-entry').filter(':visible').eq(1).click();
		expectSelectedRow('writerchanges_1');
		helper.typeIntoDocument('{ctrl}{home}{ctrl}{home}{uparrow}');
		cy.getFrameWindow().should(function(win) {
			expect(win.app.map.context.context, 'context of the cursor').to.not.equal('Table');
		});
		expectSelectedRow('writerchanges_1');

		// When clicking on the first change in the document:
		helper.clickAt('inFirstChange');

		// Then the list selects the first change:
		expectSelectedRow('writerchanges_0');
	}

	it('A click on a change in the document selects it in the list', function() {
		cy.getFrameWindow().then(function(win) {
			win.app.map.sendUnoCommand('.uno:SidebarDeck.SwManageChangesDeck');
		});
		cy.cGet('#sidebar-dock-wrapper #writerchanges .ui-treeview-entry').should('have.length.greaterThan', 3);

		// In the normal view:
		clickOnFirstChangeSelectsIt();

		// And in Changes and Original:
		cy.getFrameWindow().then(function(win) {
			win.app.dispatcher.dispatch('viewchanges-changesandoriginal');
		});
		cy.getFrameWindow().should(function(win) {
			expect(win.app.activeDocument.activeLayout.type, 'layout').to.equal('ViewLayoutCompareChanges');
		});
		clickOnFirstChangeSelectsIt();
	});

	it('Next Change and Previous Change select the change in the list', function() {
		cy.getFrameWindow().then(function(win) {
			win.app.map.sendUnoCommand('.uno:SidebarDeck.SwManageChangesDeck');
		});
		cy.cGet('#sidebar-dock-wrapper #writerchanges .ui-treeview-entry').should('have.length.greaterThan', 3);

		// Given the second change, which is in a table, selected in the list and the cursor at the
		// start of the document, moved there with the keyboard out of the table:
		cy.cGet('#sidebar-dock-wrapper #writerchanges .ui-treeview-entry').filter(':visible').eq(1).click();
		expectSelectedRow('writerchanges_1');
		helper.typeIntoDocument('{ctrl}{home}{ctrl}{home}{uparrow}{ctrl}{home}');
		expectSelectedRow('writerchanges_1');

		// When going to the next change, the first one:
		cy.getFrameWindow().then(function(win) {
			win.app.map.sendUnoCommand('.uno:NextTrackedChange');
		});

		// Then the list selects the first change:
		expectSelectedRow('writerchanges_0');

		// When going to the next change and back again:
		cy.getFrameWindow().then(function(win) {
			win.app.map.sendUnoCommand('.uno:NextTrackedChange');
		});
		cy.cGet('#sidebar-dock-wrapper #writerchanges_0.selected').should('not.exist');
		cy.getFrameWindow().then(function(win) {
			win.app.map.sendUnoCommand('.uno:PreviousTrackedChange');
		});

		// Then the list selects the first change again:
		expectSelectedRow('writerchanges_0');
	});

	function clickOnChangeBarOfFirstChangeSelectsIt() {
		// Select the second change, which is in a table, in the list. Then move the cursor with the
		// keyboard, out of the table, to the start of the document, which is in the first change.
		cy.cGet('#sidebar-dock-wrapper #writerchanges .ui-treeview-entry').filter(':visible').eq(1).click();
		expectSelectedRow('writerchanges_1');
		helper.typeIntoDocument('{ctrl}{home}{ctrl}{home}{uparrow}{ctrl}{home}');
		cy.getFrameWindow().should(function(win) {
			expect(win.app.map.context.context, 'context of the cursor').to.not.equal('Table');
		});
		expectSelectedRow('writerchanges_1');
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});

		// When clicking the change bar of the first change, a quarter of a centimetre left of the
		// text:
		var CHANGE_BAR_DISTANCE_TWIPS = 567 / 4;
		cy.getFrameWindow().then(function(win) {
			var cursor = win.app.file.textCursor.rectangle;
			var layout = win.app.activeDocument.activeLayout;
			var changeBar = new win.cool.SimplePoint(cursor.x1 - CHANGE_BAR_DISTANCE_TWIPS,
				cursor.y1 + cursor.height / 2);
			var x = layout.documentToViewX(changeBar) / win.app.dpiScale;
			var y = layout.documentToViewY(changeBar) / win.app.dpiScale;
			cy.cGet('#document-canvas').click(x, y);
		});

		// Then the list in the sidebar selects the first change, and no dialog opens with it:
		expectSelectedRow('writerchanges_0');
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});
		cy.cGet('.jsdialog-window #writerchanges').should('not.exist');
	}

	it('A click on a change bar selects the change in the list of the sidebar', function() {
		cy.getFrameWindow().then(function(win) {
			win.app.map.sendUnoCommand('.uno:SidebarDeck.SwManageChangesDeck');
		});
		cy.cGet('#sidebar-dock-wrapper #writerchanges .ui-treeview-entry').should('have.length.greaterThan', 3);

		// In the normal view:
		clickOnChangeBarOfFirstChangeSelectsIt();

		// And in Changes and Original, where the change bar is on the side with the changes:
		cy.getFrameWindow().then(function(win) {
			win.app.dispatcher.dispatch('viewchanges-changesandoriginal');
		});
		cy.getFrameWindow().should(function(win) {
			expect(win.app.activeDocument.activeLayout.type, 'layout').to.equal('ViewLayoutCompareChanges');
		});
		clickOnChangeBarOfFirstChangeSelectsIt();
	});
});
