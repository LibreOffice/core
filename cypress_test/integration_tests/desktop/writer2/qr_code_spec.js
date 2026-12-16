/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');

describe(['tagdesktop'], 'Edit a QR code', function() {

	beforeEach(function() {
		helper.setupAndLoadDocument('writer/qr_code.fodt');
		desktopHelper.switchUIToNotebookbar();
		// The sidebar shows only in a window this large.
		cy.viewport(1920, 1080);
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

	// The size of the selection in twips, as the engine reports it.
	function selectionSize(win) {
		var rectangle = win.eval('GraphicSelection.rectangle');
		return { width: rectangle.width, height: rectangle.height };
	}

	function expectSquare(size) {
		expect(Math.abs(size.width - size.height), 'width minus height').to.be.at.most(1);
	}

	it('The sidebar keeps a QR code square', function() {
		selectCode(this.win);
		cy.cGet('#ratio input').should('be.checked').and('be.disabled');

		// The panel starts closed for a drawing object.
		cy.cGet('.ui-expander-label').contains('Position and Size')
			.scrollIntoView().should('be.visible').click();
		cy.cGet('#selectwidth input').should('be.visible');
		helper.processToIdle(this.win);

		var before;
		cy.then(() => { before = selectionSize(this.win); });
		cy.cGet('#selectwidth input').type('{selectAll}{backspace}6{enter}');
		helper.processToIdle(this.win);

		cy.wrap(null).should(() => {
			var after = selectionSize(this.win);
			expect(after.width, 'width').to.be.greaterThan(before.width);
			expectSquare(after);
		});
	});

	it('The Position and Size dialog neither stretches nor slants a QR code', function() {
		selectCode(this.win);
		helper.getShapeSVGCenter().then(function(center) {
			cy.cGet('#document-canvas').rightclick(center.x, center.y);
		});
		helper.getContextMenuItem('Position and Size...').click();
		cy.cGet('.ui-dialog[role="dialog"]:not(.snackbar) #ratio-input')
			.should('be.checked').and('be.disabled');

		cy.cGet('.ui-dialog[role="dialog"]:not(.snackbar)')
			.contains('[role="tab"]', 'Slant').click();
		cy.cGet('.ui-dialog[role="dialog"]:not(.snackbar) #MTR_FLD_ANGLE-input')
			.should('be.disabled');
	});

	it('Dragging a side of a QR code keeps it square', function() {
		selectCode(this.win);

		var before;
		cy.then(() => { before = selectionSize(this.win); });
		// The handles count from 0 at the upper left corner, so 4 is in the middle of the right
		// side.
		cy.cGet('#test-div-shape-handle-4').then(($handle) => {
			var rect = $handle[0].getBoundingClientRect();
			var startX = rect.left + rect.width / 2;
			var startY = rect.top + rect.height / 2;

			cy.cGet('body').realMouseDown({ x: startX, y: startY });
			cy.cGet('body').realMouseMove(startX + 100, startY);
			cy.cGet('body').realMouseUp({ x: startX + 100, y: startY });
		});
		helper.processToIdle(this.win);

		cy.wrap(null).should(() => {
			var after = selectionSize(this.win);
			expect(after.width, 'width').to.be.greaterThan(before.width);
			expectSquare(after);
		});
	});
});
