/* -*- js-indent-level: 8 -*- */
/* global describe it cy require expect */

const helper = require('../../common/helper');
const desktopHelper = require('../../common/desktop_helper');
const impressHelper = require('../../common/impress_helper');

describe(['tagdesktop'], 'Keys after a full screen slide show', function() {

	const presentButton = '.notebookbar #slide-presentation-button';

	function fullScreenShow(win, running) {
		cy.wrap(null).should(() => {
			expect(!!win.document.fullscreenElement, 'full screen').to.equal(running);
			expect(!!win.app.map.slideShowPresenter._slideShowCanvas, 'slide show').to.equal(running);
		});
	}

	it('Space presses the focused button', function() {
		helper.setupAndLoadDocument('impress/slideshow.odp', false, false, undefined, 'vector=false');
		desktopHelper.switchUIToNotebookbar();
		cy.getFrameWindow().then((win) => {
			cy.cGet('.notebookbar #Slideshow-tab-label').click();
			// Only a trusted click may enter full screen.
			cy.cGet(presentButton).realClick();
			impressHelper.waitForSlideShowIdle(win);
			fullScreenShow(win, true);

			cy.realPress('Escape');
			fullScreenShow(win, false);
			helper.processToIdle(win);

			cy.cGet(presentButton).focus();
			cy.cGet(presentButton).should('have.focus');
			cy.realPress('Space');
			fullScreenShow(win, true);
		});
	});
});
