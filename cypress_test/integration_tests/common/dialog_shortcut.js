/* global cy expect require module */

const helper = require('./helper');

const dialogSelector = '.jsdialog-window .ui-dialog-title';

// Presses a shortcut that opens a dialog, goes back to the document, and presses it again. Each time
// a new dialog has to open, with the focus in it, and to be the only one. A dialog that was closed
// opens again.
// win: the frame window
// keys: the shortcut, as cy.realPress takes it
// title: the title of the dialog
function testShortcutOpensOneDialog(win, keys, title) {
	let previousId = null;
	const press = function () {
		helper.assertFocus('className', 'clipboard');
		cy.realPress(keys);
		cy.then(() => helper.processToIdle(win));
		cy.cGet(dialogSelector).should('have.length', 1).and('have.text', title);
		cy.cGet('.jsdialog-window').should(function ($dialog) {
			expect($dialog[0].id, 'the id of the dialog').to.not.equal(previousId);
			expect($dialog[0].contains($dialog[0].ownerDocument.activeElement), 'focus in the dialog')
				.to.equal(true);
		}).then(function ($dialog) {
			previousId = $dialog[0].id;
		});
	};

	press();

	for (let i = 0; i < 3; i++) {
		cy.then(() => { win.app.map.focus(); });
		press();
	}

	helper.realPressInDialog('Escape');
	cy.cGet('.jsdialog-window').should('not.exist');
	cy.then(() => helper.processToIdle(win));

	cy.then(() => { win.app.map.focus(); });
	press();
}

module.exports.testShortcutOpensOneDialog = testShortcutOpensOneDialog;
