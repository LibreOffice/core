/* global describe it cy beforeEach afterEach require expect */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');
var impressHelper = require('../../common/impress_helper');

describe(['tagdesktop'], 'Insert new slides with Ctrl+M', function () {

	beforeEach(function () {
		helper.setupAndLoadDocument('impress/comment_switching.odp', false, false, undefined, 'vector=false');
		cy.getFrameWindow().then(function (win) {
			this.win = win;
		}.bind(this));
	});

	afterEach(function () {
		cy.getFrameWindow().then(function (win) {
			if (win.app.map.backstageView)
				win.app.map.backstageView.hide();
		});
	});

	// Presses Ctrl+M three times. Each press adds one slide after the current one and makes the
	// new slide the current one, and the focus stays on the element given by focusCheck.
	function pressCtrlMThreeTimes(win, focusCheck) {
		cy.getFrameWindow().then(function (frameWindow) {
			cy.wrap(frameWindow.app.map._docLayer._parts).as('partsBefore');
		});

		cy.get('@partsBefore').then(function (partsBefore) {
			for (let press = 1; press <= 3; press++) {
				cy.realPress(['Control', 'm']);
				helper.processToIdle(win);
				cy.getFrameWindow().should(function (frameWindow) {
					expect(frameWindow.app.map._docLayer._parts, 'slide count after Ctrl+M number ' + press)
						.to.equal(partsBefore + press);
					expect(frameWindow.app.map._docLayer._selectedPart, 'the new slide is the current one')
						.to.equal(partsBefore + press - 1);
				});
				focusCheck();
			}
		});
	}

	it('every Ctrl+M in the document adds a slide and the document keeps the focus', function () {
		impressHelper.removeShapeSelection();
		helper.assertFocus('className', 'clipboard');

		pressCtrlMThreeTimes(this.win, function () {
			helper.assertFocus('className', 'clipboard');
		});
	});

	it('every Ctrl+M in the slide panel adds a slide and the new slide gets the focus', function () {
		cy.cGet('.preview-img-currentpart').click();
		cy.cGet('.preview-img-currentpart').should('have.focus');

		pressCtrlMThreeTimes(this.win, function () {
			cy.cGet('.preview-img-currentpart').should('have.focus');
		});
	});

	it('every Ctrl+M after a click on a sidebar panel header adds a slide and the header keeps the focus', function () {
		cy.cGet('#sidebar-panel .ui-expander-btn').first().click();
		cy.cGet('#sidebar-panel .ui-expander-btn').first().should('have.focus');

		pressCtrlMThreeTimes(this.win, function () {
			cy.cGet('#sidebar-panel .ui-expander-btn').first().should('have.focus');
		});
	});

	it('every Ctrl+M after a click on the empty part of the maximized slide sorter adds a slide', function () {
		cy.cGet('.navigation-expand-button').should('be.visible').click();
		cy.cGet('.navigation-expand-button').should('have.attr', 'aria-pressed', 'true');
		helper.processToIdle(this.win);

		impressHelper.clickEmptyAreaOfSlideSorter();
		cy.cGet('.preview-img-currentpart').should('have.focus');

		pressCtrlMThreeTimes(this.win, function () {
			cy.cGet('.preview-img-currentpart').should('have.focus');
		});
	});

	it('Ctrl+M with the backstage open adds no slide to the hidden document', function () {
		cy.getFrameWindow().then(function (win) {
			cy.wrap(win.app.map._docLayer._parts).as('partsBefore');
		});
		desktopHelper.openBackstage();
		cy.getFrameWindow().then(function (win) {
			cy.spy(win.app.socket, 'sendMessage').as('sentMessages');
		});

		cy.realPress(['Control', 'm']);
		helper.processToIdle(this.win);
		cy.get('@sentMessages').should(function (sentMessages) {
			var messages = sentMessages.getCalls().map(function (call) { return String(call.args[0]); });
			expect(messages.filter(function (message) { return message.includes('InsertPage'); }),
				'insert slide messages sent after Ctrl+M').to.be.empty;
		});
		cy.get('@partsBefore').then(function (partsBefore) {
			cy.getFrameWindow().should(function (win) {
				expect(win.app.map._docLayer._parts, 'slide count after Ctrl+M').to.equal(partsBefore);
			});
		});
	});
});
