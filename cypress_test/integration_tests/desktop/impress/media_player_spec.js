/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');

describe(['tagdesktop'], 'Player of a selected video or audio object', function() {

	beforeEach(function() {
		// Wide enough that the Insert tab shows the multimedia button outside the overflow menu.
		cy.viewport(1920, 1080);
		helper.setupAndLoadDocument('impress/image_operation.odp', false, false, undefined, 'vector=true');
		desktopHelper.switchUIToNotebookbar();
		cy.getFrameWindow().then(function(win) {
			this.win = win;
		}.bind(this));
	});

	it('The player fills the frame of the object', function() {
		// The page served to users has no inline style attributes allowed. The test page is served
		// without that policy, so the test puts it in place.
		cy.getFrameWindow().then(function(win) {
			var policy = win.document.createElement('meta');
			policy.httpEquiv = 'Content-Security-Policy';
			policy.content = 'style-src \'self\'';
			win.document.head.appendChild(policy);
		});

		cy.cGet('#Insert-tab-label').click();
		cy.cGet('#Insert-container .inline.insertmultimedia').click();
		cy.cGet('#insertmultimedia[type=file]').attachFile('/desktop/impress/video_to_insert.mp4');
		helper.processToIdle(this.win);

		cy.cGet('.media-player video').should(function($video) {
			var video = $video[0].getBoundingClientRect();
			var frame = $video[0].parentElement.getBoundingClientRect();
			expect(frame.width).to.be.greaterThan(0);
			expect(video.width).to.be.closeTo(frame.width, 1);
			expect(video.height).to.be.closeTo(frame.height, 1);
		});
	});
});
