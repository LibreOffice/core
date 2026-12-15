/* global describe it cy require */

var helper = require('../../common/helper');
var calcHelper = require('../../common/calc_helper');

describe(['tagdesktop'], 'Opening an .xls file holding HTML', function () {
	it('opens without a dialog and reads numbers in the document language', function () {
		helper.setupAndLoadDocument('calc/text_import_html.xls', false, false, 'de-DE', 'vector=false');

		cy.cGet('form.jsdialog-container.lokdialog_container').should('not.exist');

		cy.getFrameWindow().then(function (win) {
			calcHelper.enterCellAddressAndConfirm(win, 'B1');
		});
		helper.setDummyClipboardForCopy();
		helper.copy();
		// A number shows as 1234,56 in German. Read as text, it would keep the
		// thousands separator.
		cy.cGet('#copy-paste-container table td').should('have.text', '1234,56');
	});
});
