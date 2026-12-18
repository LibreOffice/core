/* global describe it cy beforeEach require */

var helper = require('../../common/helper');

// Ctrl with a function key goes to the document as that key. Some function keys report the same
// key code on keydown as the letters c, v, and x on a keypress in Safari, and are not copy, cut,
// or paste.
describe(['tagdesktop'], 'Ctrl with a function key', function() {

	beforeEach(function() {
		helper.setupAndLoadDocument('writer/sidebar.odt');
		cy.getFrameWindow().then(function(win) {
			this.win = win;
			return helper.processToIdle(win);
		}.bind(this));
	});

	// The key codes are those of the engine, with Ctrl as 8192.
	[
		{ keys: ['Control', 'F7'], engineKey: 8966 },
		{ keys: ['Control', 'F9'], engineKey: 8968 },
	].forEach(function(shortcut) {
		it(shortcut.keys.join('+') + ' goes to the document', function() {
			helper.assertFocus('className', 'clipboard');
			cy.spy(this.win.app.socket, 'sendMessage').as('sendMessage');

			cy.realPress(shortcut.keys);

			var sent = new RegExp('^key type=input char=0 key=' + shortcut.engineKey + '\\b');
			cy.get('@sendMessage').should('have.been.calledWithMatch', sent);
		});
	});
});
