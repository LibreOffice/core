/* global describe it cy beforeEach require */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');

describe(['tagdesktop'], 'Edit a QR code', function() {

	beforeEach(function() {
		helper.setupAndLoadDocument('writer/qr_code.fodt');
		desktopHelper.switchUIToNotebookbar();
		cy.getFrameWindow().then((win) => {
			this.win = win;
			return helper.processToIdle(win);
		});
	});

	// The middle of the QR code in CSS pixels from the top left corner of the document canvas.
	// The code is 4 cm wide and sits at the top left corner of the text area, 2 cm from the
	// page edges. The first page starts 284 twips into the document.
	function middleOfCode(win) {
		var twipsPerCentimetre = 1440 / 2.54;
		var x = 284 + 4 * twipsPerCentimetre;
		var y = 284 + 4 * twipsPerCentimetre;
		var visible = win.app.activeDocument.activeLayout.viewedRectangle;
		var scale = win.app.twipsToPixels / win.app.dpiScale;
		return {
			x: x * scale - visible.pX1 / win.app.dpiScale,
			y: y * scale - visible.pY1 / win.app.dpiScale,
		};
	}

	function selectCode(win) {
		cy.then(function() {
			var place = middleOfCode(win);
			cy.cGet('#document-canvas').click(place.x, place.y);
		});
		cy.cGet('#test-div-shapeHandlesSection').should('exist');
		helper.processToIdle(win);
	}

	function openEditDialog(win) {
		selectCode(win);
		desktopHelper.openQrCodeEditDialog();
	}

	it('The context menu edits the text of the QR code', function() {
		openEditDialog(this.win);
		cy.cGet('.ui-dialog[role="dialog"]:not(.snackbar) textarea')
			.should('have.value', 'https://www.collaboraonline.com/');

		cy.cGet('.ui-dialog[role="dialog"]:not(.snackbar) textarea')
			.type('{selectall}{backspace}https://www.collaboraonline.com/office/');
		helper.processToIdle(this.win);
		cy.cGet('.ui-dialog[role="dialog"]:not(.snackbar) #ok').click();
		cy.cGet('.ui-dialog[role="dialog"]:not(.snackbar)').should('not.exist');
		helper.processToIdle(this.win);

		helper.typeIntoDocument('{esc}');
		cy.cGet('#test-div-shapeHandlesSection').should('not.exist');

		openEditDialog(this.win);
		cy.cGet('.ui-dialog[role="dialog"]:not(.snackbar) textarea')
			.should('have.value', 'https://www.collaboraonline.com/office/');
	});

	it('The context menu names a barcode as a barcode', function() {
		openEditDialog(this.win);
		cy.cGet('#choose_type-input').select('Barcode');
		helper.processToIdle(this.win);
		cy.cGet('.ui-dialog[role="dialog"]:not(.snackbar) #ok').click();
		cy.cGet('.ui-dialog[role="dialog"]:not(.snackbar)').should('not.exist');
		helper.processToIdle(this.win);

		helper.typeIntoDocument('{esc}');
		cy.cGet('#test-div-shapeHandlesSection').should('not.exist');

		selectCode(this.win);
		helper.getShapeSVGCenter().then(function(center) {
			cy.cGet('#document-canvas').rightclick(center.x, center.y);
		});
		helper.getContextMenuItem('Edit Barcode...').should('be.visible');
		helper.getContextMenuItemList().should('not.contain.text', 'QR Code');
	});
});
