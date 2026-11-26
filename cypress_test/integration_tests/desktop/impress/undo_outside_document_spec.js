/* global describe it cy beforeEach afterEach require expect */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');
var impressHelper = require('../../common/impress_helper');

describe(['tagdesktop'], 'Undo with the focus outside the document', function () {

	beforeEach(function () {
		// Wide enough to show the font name box in the notebookbar.
		cy.viewport(1920, 1080);
		helper.setupAndLoadDocument('impress/comment_switching.odp', false, false, undefined, 'vector=false');
		desktopHelper.switchUIToNotebookbar();
		cy.getFrameWindow().then(function (win) {
			this.win = win;
		}.bind(this));

		// A new slide is the change to undo.
		impressHelper.removeShapeSelection();
		helper.assertFocus('className', 'clipboard');
		cy.getFrameWindow().then(function (win) {
			cy.wrap(win.app.map._docLayer._parts).as('partsBefore');
		});
		cy.realPress(['Control', 'm']);
		cy.get('@partsBefore').then(function (partsBefore) {
			cy.getFrameWindow().should(function (win) {
				expect(win.app.map._docLayer._parts, 'slide count after Ctrl+M').to.equal(partsBefore + 1);
			});
		});
		cy.then(function () {
			helper.processToIdle(this.win);
		}.bind(this));
	});

	afterEach(function () {
		cy.getFrameWindow().then(function (win) {
			if (win.app.map.backstageView)
				win.app.map.backstageView.hide();
		});
	});

	function pressCtrlZ(win) {
		cy.realPress(['Control', 'z']);
		helper.processToIdle(win);
	}

	function assertSlideCount(change) {
		cy.get('@partsBefore').then(function (partsBefore) {
			cy.getFrameWindow().should(function (win) {
				expect(win.app.map._docLayer._parts, 'slide count after Ctrl+Z').to.equal(partsBefore + change);
			});
		});
	}

	it('Ctrl+Z undoes the new slide after a click on the empty part of the slide pane', function () {
		impressHelper.clickEmptyAreaOfSlideSorter();
		cy.cGet('.preview-img-currentpart').should('have.focus');

		pressCtrlZ(this.win);
		assertSlideCount(0);
	});

	it('Ctrl+Z undoes the new slide after a click on a sidebar panel header', function () {
		cy.cGet('#sidebar-panel .ui-expander-btn').first().click();
		cy.cGet('#sidebar-panel .ui-expander-btn').first().should('have.focus');

		pressCtrlZ(this.win);
		assertSlideCount(0);
	});

	it('Ctrl+Z in a text field leaves the new slide in place', function () {
		cy.cGet('#fontnamecombobox-input-notebookbar').focus();
		cy.cGet('#fontnamecombobox-input-notebookbar').should('have.focus');
		cy.getFrameWindow().then(function (win) {
			cy.spy(win.app.socket, 'sendMessage').as('sentMessages');
		});

		pressCtrlZ(this.win);
		cy.get('@sentMessages').should(function (sentMessages) {
			var messages = sentMessages.getCalls().map(function (call) { return String(call.args[0]); });
			expect(messages, 'messages sent after Ctrl+Z').not.to.include('uno .uno:Undo');
		});
		assertSlideCount(1);
	});

	it('Ctrl+Z with the backstage open leaves the hidden document alone', function () {
		desktopHelper.openBackstage();
		cy.getFrameWindow().then(function (win) {
			cy.spy(win.app.socket, 'sendMessage').as('sentMessages');
		});

		pressCtrlZ(this.win);
		cy.get('@sentMessages').should(function (sentMessages) {
			var messages = sentMessages.getCalls().map(function (call) { return String(call.args[0]); });
			expect(messages, 'messages sent after Ctrl+Z').not.to.include('uno .uno:Undo');
		});
		assertSlideCount(1);
	});
});
