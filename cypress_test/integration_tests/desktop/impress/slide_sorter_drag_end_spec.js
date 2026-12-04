/* -*- js-indent-level: 8 -*- */
/* global describe it cy require expect beforeEach */

var helper = require('../../common/helper');
var impressHelper = require('../../common/impress_helper');

// Some browsers end a slide drag without a dragend event, for example when
// the drag fails to start. The slide pane still shows every slide and stops
// treating the pointer as a drag.
describe(['tagdesktop'], 'Slide pane drag without a dragend event.', function() {

	beforeEach(function() {
		helper.setupAndLoadDocument('impress/slide_navigation.odp');
		cy.getFrameWindow().then(function(win) {
			this.win = win;
		}.bind(this));
		cy.getFrameWindow().should(function(win) {
			expect(win.app.impress.partList).to.have.length(14);
		});
	});

	function preview(win) {
		return win.app.map._docLayer._preview;
	}

	// Starts a drag of the slide at the given position and waits until its
	// frame has closed in the slide pane.
	function startDrag(win, index) {
		cy.then(function() {
			impressHelper.fireDragEvent(win, impressHelper.slideFrameAt(win, index), 'dragstart',
				0, 0);
		});
		cy.getFrameWindow().should(function(win) {
			var frame = impressHelper.slideFrameAt(win, index);
			expect(frame.getBoundingClientRect().height).to.equal(0);
		});
	}

	// Dispatches a pointer move with no mouse button held.
	function fireMoveWithoutButton(win) {
		win.document.body.dispatchEvent(new win.PointerEvent('pointermove', {
			bubbles: true,
			buttons: 0,
		}));
	}

	function expectSlideShown(win, index) {
		var frame = impressHelper.slideFrameAt(win, index);
		expect(frame.style.height).to.equal('');
		expect(frame.style.display).to.equal('');
		expect(frame.getBoundingClientRect().height).to.be.greaterThan(0);
	}

	it('shows the slide again when the mouse button is released', function() {
		startDrag(this.win, 2);

		cy.then(function() {
			this.win.document.body.dispatchEvent(new this.win.PointerEvent('pointerup', {
				bubbles: true,
				buttons: 0,
			}));
		}.bind(this));

		cy.getFrameWindow().should(function(win) {
			expect(preview(win)._dragState).to.equal(null);
			expect(win.document.getElementById('slide-sorter').classList
				.contains('dragging-slide')).to.equal(false);
			expectSlideShown(win, 2);
		});

		// A dragover that the browser still sends opens no gap and does not
		// scroll the slide pane.
		var scrollTop;
		cy.then(function() {
			var sorter = this.win.document.getElementById('slide-sorter');
			scrollTop = sorter.scrollTop;
			var rect = sorter.getBoundingClientRect();
			impressHelper.fireDragEvent(this.win, sorter, 'dragover', rect.left + rect.width / 2,
				rect.bottom - 2);
		}.bind(this));
		helper.processToIdle(this.win);
		cy.getFrameWindow().should(function(win) {
			expect(preview(win)._dragState).to.equal(null);
			expect(win.document.getElementById('slide-sorter').scrollTop).to.equal(scrollTop);
		});
	});

	it('keeps the drag open for a pointer move as the drag begins', function() {
		startDrag(this.win, 2);

		// A browser can send a move with no button held as its drag takes over.
		cy.then(function() {
			fireMoveWithoutButton(this.win);
		}.bind(this));
		helper.processToIdle(this.win);

		cy.getFrameWindow().should(function(win) {
			expect(preview(win)._dragState.draggedParts).to.deep.equal([2]);
		});
	});

	it('keeps the drag open for a pointer move right after a drag event', function() {
		startDrag(this.win, 2);

		// The move comes right after a drag event, so the drag is still going on.
		cy.then(function() {
			impressHelper.fireDragEvent(this.win, impressHelper.slideFrameAt(this.win, 2), 'drag',
				0, 0);
			fireMoveWithoutButton(this.win);
		}.bind(this));
		helper.processToIdle(this.win);

		cy.getFrameWindow().should(function(win) {
			expect(preview(win)._dragState.draggedParts).to.deep.equal([2]);
		});
	});

	it('shows the slide again for a pointer move once the drag events have stopped', function() {
		startDrag(this.win, 2);

		cy.then(function() {
			impressHelper.fireDragEvent(this.win, impressHelper.slideFrameAt(this.win, 2), 'drag',
				0, 0);
		}.bind(this));

		// No further drag event comes, so a move with no button held ends the
		// drag once enough time has passed since the last drag event.
		var win = this.win;
		helper.retryUntil(function() {
			fireMoveWithoutButton(win);
		}, function() {
			return preview(win)._dragState === null;
		});

		cy.getFrameWindow().should(function(win) {
			expectSlideShown(win, 2);
		});
	});

	it('shows the slide of an unfinished drag again when a new drag starts', function() {
		startDrag(this.win, 2);
		startDrag(this.win, 4);

		cy.getFrameWindow().should(function(win) {
			expect(preview(win)._dragState.draggedParts).to.deep.equal([4]);
			expectSlideShown(win, 2);
		});
	});
});
