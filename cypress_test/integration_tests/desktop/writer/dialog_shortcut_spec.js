/* global describe it beforeEach cy require */

const helper = require('../../common/helper');
const dialogShortcut = require('../../common/dialog_shortcut');

describe(['tagdesktop'], 'Writer dialog shortcuts', function () {
	beforeEach(function () {
		helper.setupAndLoadDocument('writer/sidebar.odt');
		cy.getFrameWindow().then((win) => {
			this.win = win;
			return helper.processToIdle(win);
		});
	});

	it('Ctrl+G opens Go to Page only once', function () {
		dialogShortcut.testShortcutOpensOneDialog(this.win, ['Control', 'g'], 'Go to Page');
	});
});
