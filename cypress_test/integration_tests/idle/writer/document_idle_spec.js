/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');

// The server unloads a document nobody has used for a long time: it sends "close: idle" and
// closes the socket. These tests cover a tab that is in the background while that happens, so
// no animation frames run in it, and the user who then comes back and types.
describe(['tagdesktop'], 'Coming back to a document the server unloaded', function() {
	beforeEach(function() {
		helper.setupAndLoadDocument('writer/annotation.odt');
		cy.getFrameWindow().then(function(win) {
			this.win = win;
		}.bind(this));
	});

	// A background tab, or one behind a locked screen, runs no animation frames.
	function holdAnimationFrames(win) {
		win.heldFrames = [];
		win.realRequestAnimationFrame = win.requestAnimationFrame;
		win.requestAnimationFrame = function(callback) {
			win.heldFrames.push(callback);
			return win.heldFrames.length;
		};
	}

	function releaseAnimationFrames(win) {
		win.requestAnimationFrame = win.realRequestAnimationFrame;
		var frames = win.heldFrames;
		win.heldFrames = [];
		frames.forEach(function(callback) { callback(win.performance.now()); });
	}

	// What the browser hands the client when the server unloads the document: the "close: idle"
	// message, then the close of the socket. The message is processed after a short delay, so it
	// reaches the client before or after the close, depending on when the close arrives.
	function serverUnloadsDocument(win, messageFirst) {
		var socket = win.app.socket;
		socket.close();
		if (messageFirst) {
			socket._onMessage({ textMsg: 'close: idle' });
			socket._onSocketClose({ code: 1000, wasClean: true, reason: '' });
		} else {
			socket._slurpMessage({ data: 'close: idle' });
			socket._onSocketClose({ code: 1000, wasClean: true, reason: '' });
		}
	}

	// The idle handler dims the view first, then the server unloads the document.
	function goIdleInTheBackground(win, messageFirst) {
		holdAnimationFrames(win);

		cy.getFrameWindow().should(function(frameWin) {
			expect(frameWin.app.idleHandler._active, 'dimmed for inactivity').to.be.false;
		});

		cy.then(function() {
			serverUnloadsDocument(win, messageFirst);
		});

		cy.getFrameWindow().should(function(frameWin) {
			expect(frameWin.app.idleHandler._documentIdle, 'document unloaded').to.be.true;
			expect(frameWin.app.socket._reconnecting, 'reconnect attempted').to.be.true;
		});

		cy.then(function() {
			releaseAnimationFrames(win);
		});
		helper.waitUntilLayoutingIsIdle(win);

		cy.getFrameWindow().should(function(frameWin) {
			expect(frameWin.app.idleHandler._documentIdle, 'still unloaded').to.be.true;
			expect(frameWin.app.socket.connected(), 'still disconnected').to.be.false;
		});
	}

	function assertDocumentResumed() {
		cy.getFrameWindow().should(function(win) {
			expect(win.app.idleHandler._documentIdle, 'document idle').to.be.false;
			expect(win.app.idleHandler._active, 'user active').to.be.true;
			expect(win.app.socket.connected(), 'socket connected').to.be.true;
			expect(win.app.map._docLoaded, 'document loaded').to.be.true;
		});
		cy.cGet('#modal-dialog-inactive_user_message').should('not.exist');
		cy.cGet('#modal-dialog-inactive_user_message-overlay').should('not.exist');
	}

	it('Typing brings the document back after the idle message and then the close', function() {
		goIdleInTheBackground(this.win, true);

		helper.typeIntoDocument('x');

		assertDocumentResumed();
	});

	it('Typing brings the document back after the close and then the idle message', function() {
		goIdleInTheBackground(this.win, false);

		helper.typeIntoDocument('x');

		assertDocumentResumed();
	});
});
