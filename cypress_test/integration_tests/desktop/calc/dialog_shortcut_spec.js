/* global describe it beforeEach cy require */

const helper = require('../../common/helper');
const dialogShortcut = require('../../common/dialog_shortcut');

describe(['tagdesktop'], 'Calc dialog shortcuts', function () {
	beforeEach(function () {
		helper.setupAndLoadDocument('calc/focus.ods');
		cy.getFrameWindow().then((win) => {
			this.win = win;
			return helper.processToIdle(win);
		});
	});

	it('Ctrl+- opens Delete Cells only once', function () {
		dialogShortcut.testShortcutOpensOneDialog(this.win, ['Control', '-'], 'Delete Cells');
	});
});
