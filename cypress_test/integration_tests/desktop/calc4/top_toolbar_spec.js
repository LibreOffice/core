/* global describe it cy beforeEach afterEach require expect */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');
var calcHelper = require('../../common/calc_helper');

describe(['tagdesktop'], 'Top toolbar tests.', { testIsolation: false }, function() {

	desktopHelper.shareDocumentAcrossTests('calc/top_toolbar.ods', {
		setup: function() {
			desktopHelper.switchUIToCompact();
		},
	});

	beforeEach(function() {
		helper.typeIntoInputField(helper.addressInputSelector, 'A1');
		cy.getFrameWindow().then((win) => {
			this.win = win;
		});
	});

	afterEach(function() {
		// The palette chosen in the color picker is remembered, the color tests expect Standard.
		cy.getFrameWindow().then((win) => {
			win.prefs.set('colorPalette', 'StandardColors');
		});
	});

	it('Clone Formatting.', function() {
		helper.setDummyClipboardForCopy();
		helper.typeIntoDocument('{downarrow}');

		// Apply bold and try to clone it to the whole word.
		desktopHelper.getCompactIcon('Bold').click();
		desktopHelper.getCompactIcon('FormatPaintbrush').click();

		calcHelper.clickOnFirstCell(true,false);

		helper.typeIntoDocument('{shift}{downarrow}');
		helper.copy();

		cy.cGet('#copy-paste-container tbody td b').should('have.length.greaterThan', 0);
	});

	it('Clone Formatting persistent mode via double-click.', function() {
		// Move to A2 and apply bold.
		helper.typeIntoDocument('{downarrow}');
		desktopHelper.getCompactIcon('Bold').click();

		// Double-click FormatPaintbrush for persistent mode.
		desktopHelper.getCompactIcon('FormatPaintbrush').dblclick();

		cy.cGet('#document-canvas').should('have.class', 'bucket-cursor');

		// Apply formatting to A1.
		calcHelper.clickOnFirstCell(true, false);
		helper.processToIdle(this.win);

		// Bucket cursor should remain - this is persistent mode.
		cy.cGet('#document-canvas').should('have.class', 'bucket-cursor');

		// Press Escape to exit persistent mode.
		helper.typeIntoDocument('{esc}');
		cy.cGet('#document-canvas').should('not.have.class', 'bucket-cursor');
	});

	it('Print', function() {
		// A new window should be opened with the PDF.
		cy.getFrameWindow()
			.then(function(win) {
				cy.stub(win, 'open').as('windowOpen');
			});

		cy.cGet('#toolbar-up #printoptions .arrowbackground').click();
		cy.cGet('body').contains('.ui-combobox-entry', 'Active Sheet').click();

		cy.get('@windowOpen').should('be.called');

		cy.realPress('Escape');
		cy.cGet('body').contains('.ui-combobox-entry', 'Active Sheet').should('not.exist');
	});

	it('Enable text wrapping.', function() {
		cy.cGet(helper.addressInputSelector).should('have.prop', 'value', 'A1');
		// Get cursor position at end of line before wrap
		calcHelper.dblClickOnFirstCell();
		helper.moveCursor('end');
		helper.getCursorPos('left', 'currentTextEndPos');

		cy.get('@currentTextEndPos').should('be.greaterThan', 0);

		helper.initAliasToNegative('originalTextEndPos');
		cy.get('@currentTextEndPos').then(function(pos) {
			cy.wrap(pos).as('originalTextEndPos');
		});

		// Leave cell
		helper.typeIntoDocument('{enter}');
		// Wait for enter to work before clicking on first cell again
		cy.cGet(helper.addressInputSelector).should('have.prop', 'value', 'A2');
		helper.processToIdle(this.win);

		// Turn text wrap on
		calcHelper.clickOnFirstCell();
		desktopHelper.getCompactIcon('WrapText').click();

		// Leave cell
		helper.typeIntoDocument('{enter}');
		// Wait for enter to work before clicking on first cell again
		cy.cGet(helper.addressInputSelector).should('have.prop', 'value', 'A2');
		helper.processToIdle(this.win);

		// Get cursor position at end of line after wrap
		calcHelper.dblClickOnFirstCell();
		helper.moveCursor('end');
		helper.getCursorPos('left', 'currentTextEndPos');

		cy.get('@currentTextEndPos').then(function(currentTextEndPos) {
			cy.get('@originalTextEndPos').then(function(originalTextEndPos) {
				expect(currentTextEndPos).to.be.lessThan(originalTextEndPos);
			});
		});
	});

	it.skip('Merge cells', function() {

		// Select the full column
		calcHelper.selectFirstColumn();

		// Despite the selection is there, merge cells needs more time here.
		cy.wait(1000);

		desktopHelper.getCompactIcon('ToggleMergeCells').click();

		desktopHelper.checkDialogAndClose('Merge Cells');
	});

	it('Clear Direct formatting.', function() {
		helper.setDummyClipboardForCopy();
		desktopHelper.getCompactIcon('Bold').click();

		calcHelper.selectEntireSheet();
		helper.copy();

		cy.cGet('#copy-paste-container table td b').should('exist');
		desktopHelper.getCompactIcon('ResetAttributes').click();

		calcHelper.selectEntireSheet();
		helper.copy();

		cy.cGet('#copy-paste-container table td b').should('not.exist');
	});

	it('Apply font style.', function() {
		helper.setDummyClipboardForCopy();
		cy.cGet('#toolbar-up #fontnamecombobox .ui-combobox-button').click();
		desktopHelper.selectFromListbox('Alef');
		calcHelper.selectEntireSheet();
		helper.copy();
		cy.cGet('#copy-paste-container table td font').should('have.attr', 'face', 'Alef');
	});

	it('Combobox search field: Up Arrow from the first entry returns focus to it.', function() {
		cy.cGet('#toolbar-up #fontnamecombobox .ui-combobox-button').click();
		cy.getFrameWindow().then(function(win) { return helper.processToIdle(win); });
		cy.cGet('.ui-combobox-search-input').should('have.focus');
		cy.realPress('ArrowDown');
		cy.cGet('.ui-combobox-entry:not(.hidden)').first().should('have.focus');
		cy.realPress('ArrowUp');
		cy.cGet('.ui-combobox-search-input').should('have.focus');
		cy.realPress('Escape');
	});

	it('Apply font size.', function() {
		helper.setDummyClipboardForCopy();
		cy.cGet('#toolbar-up #fontsizecombobox .ui-combobox-button').click();
		desktopHelper.selectFromListbox('12');
		calcHelper.selectEntireSheet();
		helper.copy();
		cy.cGet('#copy-paste-container table td font').should('have.attr', 'size', '3');
	});

	it('Apply bold font.', function() {
		helper.setDummyClipboardForCopy();
		desktopHelper.getCompactIcon('Bold').click();
		calcHelper.selectEntireSheet();
		helper.copy();
		cy.cGet('#copy-paste-container table td b').should('exist');
	});

	it('Apply underline.', function() {
		helper.setDummyClipboardForCopy();
		desktopHelper.getCompactIcon('Underline').click();
		calcHelper.selectEntireSheet();
		helper.copy();
		cy.cGet('#copy-paste-container table td u').should('exist');
	});

	it('Apply italic.', function() {
		helper.setDummyClipboardForCopy();
		desktopHelper.getCompactIcon('Italic').click();
		calcHelper.selectEntireSheet();
		helper.copy();
		cy.cGet('#copy-paste-container table td i').should('exist');
	});

	it('Apply strikethrough.', function() {
		helper.setDummyClipboardForCopy();
		desktopHelper.getCompactIcon('Strikeout').click();
		calcHelper.selectEntireSheet();
		helper.copy();
		cy.cGet('#copy-paste-container table td s').should('exist');
	});

	it('Apply highlight color.', function() {
		helper.setDummyClipboardForCopy();
		desktopHelper.getCompactIconArrow('BackgroundColor').click();
		desktopHelper.selectColorFromPalette('3FAF46');
		calcHelper.selectEntireSheet();
		helper.copy();
		cy.cGet('#copy-paste-container table td').should('have.attr', 'bgcolor', '#3FAF46');
	});

	it('Apply font color.', function() {
		helper.setDummyClipboardForCopy();
		desktopHelper.getCompactIconArrow('Color').click();
		desktopHelper.selectColorFromPalette('FFB66C');
		calcHelper.selectEntireSheet();
		helper.copy();
		cy.cGet('#copy-paste-container table td font').should('have.attr', 'color', '#FFB66C');
	});

	it('Color palette marks the current color as checked.', function() {
		desktopHelper.getCompactIconArrow('Color').click();
		desktopHelper.selectColorFromPalette('3FAF46');
		desktopHelper.getCompactIconArrow('Color').click();
		cy.cGet('.ui-color-picker').should('be.visible');
		// A colour picked once also appears in the recent row, so this looks at
		// the entry in the palette itself.
		cy.cGet('.ui-color-picker-palette .ui-color-picker-entry[value="3FAF46"]').should('be.checked');
		cy.realPress('Escape');
	});

	it('Color palette offers the palettes installed in core.', function() {
		helper.setDummyClipboardForCopy();
		desktopHelper.getCompactIconArrow('Color').click();
		cy.cGet('.ui-color-picker').should('be.visible');
		// html.soc is installed in share/palette, so the picker lists it.
		cy.cGet('#color-palette-listbox option[value="palette-html"]').should('exist');
		cy.cGet('#color-palette-listbox option[value="palette-chart-palettes"]').should('not.exist');
		cy.cGet('#color-palette-listbox').select('palette-html');
		// "Snow" is only in the HTML palette, and its tooltip is the name from html.soc.
		cy.cGet('.ui-color-picker-palette .ui-color-picker-entry[value="FFFAFA"]')
			.should('have.attr', 'data-cooltip', 'Snow');
		desktopHelper.selectColorFromPalette('FFFAFA');
		calcHelper.selectEntireSheet();
		helper.copy();
		cy.cGet('#copy-paste-container table td font').should('have.attr', 'color', '#FFFAFA');
	});

	it('Font color indicator keeps the last applied color across cells.', function() {
		desktopHelper.getCompactIconArrow('Color').click();
		desktopHelper.selectColorFromPalette('FF0000');
		cy.cGet('#toolbar-up .unoColor .selected-color')
			.should('have.css', 'background-color', 'rgb(255, 0, 0)');
		helper.typeIntoInputField(helper.addressInputSelector, 'B1');
		helper.processToIdle(this.win);
		cy.cGet('#toolbar-up .unoColor .selected-color')
			.should('have.css', 'background-color', 'rgb(255, 0, 0)');
	});

	it('Add/Delete decimal places', function() {
		helper.setDummyClipboardForCopy();
		// Add decimal place
		desktopHelper.openOverflowGroup('overflow-button-other-toptoolbar');
		desktopHelper.getCompactIcon('NumberFormatIncDecimals').click();
		calcHelper.selectEntireSheet();
		helper.copy();

		var regex = new RegExp(';0;0.0$');
		cy.cGet('#copy-paste-container table td')
			.should('have.attr', 'sdnum')
			.should('match', regex);

		// Delete Decimal place
		calcHelper.clickOnFirstCell();

		desktopHelper.openOverflowGroup('overflow-button-other-toptoolbar');
		desktopHelper.getCompactIcon('NumberFormatDecDecimals').click();

		calcHelper.selectEntireSheet();
		helper.copy();
		regex = new RegExp(';0;0$');
		cy.cGet('#copy-paste-container table td')
			.should('have.attr', 'sdnum')
			.should('match', regex);
	});

	it('Format as currency.', function() {
		helper.setDummyClipboardForCopy();
		desktopHelper.openOverflowGroup('overflow-button-other-toptoolbar');
		desktopHelper.getCompactIcon('NumberFormatCurrency').click();

		calcHelper.selectEntireSheet();
		helper.copy();

		var regex = new RegExp(';0;\\[\\$\\$-409]#,##0.00;\\[RED]-\\[\\$\\$-409]#,##0.00$');
		cy.cGet('#copy-paste-container table td')
			.should('have.attr', 'sdnum')
			.should('match', regex);
	});

	it('Format as Percent.', function() {
		helper.setDummyClipboardForCopy();
		desktopHelper.openOverflowGroup('overflow-button-other-toptoolbar');
		desktopHelper.getCompactIcon('NumberFormatPercent').click();

		calcHelper.selectEntireSheet();
		helper.copy();

		var regex = new RegExp(';0;0.00%$');
		cy.cGet('#copy-paste-container table td')
			.should('have.attr', 'sdnum')
			.should('match', regex);
	});

	it('Apply left/right alignment', function() {
		helper.setDummyClipboardForCopy();
		// Set right alignment first
		cy.cGet('#textalign .arrowbackground').click();
		cy.cGet('body').contains('.ui-combobox-entry', 'Align Right').click();
		calcHelper.selectEntireSheet();
		helper.copy();
		cy.cGet('#copy-paste-container table td').should('have.attr', 'align', 'right');

		// Change alignment back
		calcHelper.clickOnFirstCell();

		cy.cGet('#textalign .arrowbackground').click();
		cy.cGet('body').contains('.ui-combobox-entry', 'Align Left').click();

		calcHelper.selectEntireSheet();
		helper.copy();
		cy.cGet('#copy-paste-container table td').should('have.attr', 'align', 'left');
	});

});

// Saving writes the formatting into the file on disk and the reload brings it
// back, so this test needs a document of its own.
describe(['tagdesktop'], 'Top toolbar save test.', function() {
	var newFilePath;

	beforeEach(function() {
		newFilePath = helper.setupAndLoadDocument('calc/top_toolbar.ods', false, false, undefined, 'vector=false');
		desktopHelper.switchUIToCompact();
		helper.typeIntoInputField(helper.addressInputSelector, 'A1');
	});

	it('Save.', function () {
		desktopHelper.getCompactIcon('Bold').click();
		cy.cGet('#save').click();
		helper.waitUntilDocumentSaved();

		helper.reloadDocument(newFilePath, 'vector=false');

		cy.cGet(helper.addressInputSelector)
		.should('exist');

		desktopHelper.switchUIToCompact();
		calcHelper.clickOnFirstCell();

		cy.cGet(helper.addressInputSelector)
			.should('exist');

		helper.setDummyClipboardForCopy();
		calcHelper.selectEntireSheet();
		helper.copy();
		cy.cGet('#copy-paste-container table td b').should('exist');
	});
});
