/* global describe it cy beforeEach require */

var helper = require('../../common/helper');
var impressHelper = require('../../common/impress_helper');
const desktopHelper = require('../../common/desktop_helper');

describe(['tagdesktop'], 'Impress outline format button', function() {

	beforeEach(function() {
		helper.setupAndLoadDocument('impress/apply_paragraph_props_text.odp', false, false, undefined, 'vector=false');
		desktopHelper.switchUIToCompact();

		cy.cGet('.close-navigation-button').click();
		cy.cGet('#navigator-sidebar').should('not.exist');
		cy.getFrameWindow().then((win) => {
			this.win = win;
		});
	});

	function selectText(win) {
		impressHelper.triggerNewSVGForShapeInTheCenter();
		impressHelper.selectTextOfShape();
		helper.processToIdle(win);
	}

	function pressTheOutlineButton() {
		desktopHelper.openOverflowGroup('overflow-button-other-toptoolbar');
		desktopHelper.getCompactIcon('SetOutline').click();
	}

	it('puts an outline on the text and takes it off again', function() {
		selectText(this.win);

		// The text starts with plain bullets, so the button is not pressed.
		helper.waitForMapState('.uno:SetOutline', 'false');

		pressTheOutlineButton();
		selectText(this.win);
		helper.waitForMapState('.uno:SetOutline', 'true');

		// The first preset numbers the level the text sits on, so the number button beside the
		// outline button is pressed too and the bullet button is not.
		helper.waitForMapState('.uno:DefaultNumbering', 'true');
		helper.waitForMapState('.uno:DefaultBullet', 'false');

		pressTheOutlineButton();
		selectText(this.win);
		helper.waitForMapState('.uno:SetOutline', 'false');

		// A third press puts the outline back on. The paragraphs keep their rule when the
		// outline comes off, so the button has to read the list they carry, not the rule.
		pressTheOutlineButton();
		selectText(this.win);
		helper.waitForMapState('.uno:SetOutline', 'true');
	});
});
