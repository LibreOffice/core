/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');

// The tiles and the drawing from objects each lay the media out in a view of their own.
['true', 'false'].forEach(function(vector) {
	describe(['tagdesktop'], 'Audio object, vector=' + vector, function() {

		beforeEach(function() {
			// Wide enough that the Insert tab shows the multimedia button outside the overflow menu.
			cy.viewport(1920, 1080);
			helper.setupAndLoadDocument('impress/image_operation.odp', false, false, undefined, 'vector=' + vector);
			desktopHelper.switchUIToNotebookbar();
			cy.getFrameWindow().then(function(win) {
				this.win = win;
			}.bind(this));
		});

		it('Audio goes in with the shape of audio controls', function() {
			cy.cGet('#Insert-tab-label').click();
			cy.cGet('#Insert-container .inline.insertmultimedia').click();
			// The upload plugin reads a file of a type it does not know as text, so the encoding
			// is given.
			cy.cGet('#insertmultimedia[type=file]')
				.attachFile({ filePath: '/desktop/impress/audio.webm', encoding: 'binary' });
			helper.processToIdle(this.win);

			cy.getFrameWindow().should(function(win) {
				var rectangle = win.eval('GraphicSelection').rectangle;
				expect(rectangle, 'selection').to.not.equal(null);
				expect(rectangle.cWidth / rectangle.cHeight).to.be.closeTo(300 / 54, 0.1);
			});
		});
	});
});
