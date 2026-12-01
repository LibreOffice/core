/* global describe it require cy beforeEach expect */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');

describe(['tagdesktop'], 'Preview images for the videos of a file', function() {

	beforeEach(function() {
		helper.setupAndLoadDocument('impress/video_without_poster.odp');
		desktopHelper.switchUIToNotebookbar();
		cy.getFrameWindow().then(function(win) {
			this.win = win;
		}.bind(this));
	});

	function videoOf(win) {
		return win.app.map._docLayer._videoPosterManager._presentationInfo.slides[0].videos[0];
	}

	// Converts a place on the page in twips to CSS pixels on the document canvas.
	function onCanvas(win, x, y) {
		var visible = win.app.activeDocument.activeLayout.viewedRectangle;
		var scale = win.app.twipsToPixels / win.app.dpiScale;
		return {
			x: x * scale - visible.pX1 / win.app.dpiScale,
			y: y * scale - visible.pY1 / win.app.dpiScale,
		};
	}

	// Opens the context menu at the middle of the video, which selects it.
	function openVideoContextMenu(win) {
		var video = videoOf(win);
		var place = onCanvas(win, video.x + video.width / 2, video.y + video.height / 2);
		cy.cGet('#document-canvas').rightclick(place.x, place.y);
		helper.getContextMenuItem('Position and Size').should('be.visible');
	}

	it('A video gets its preview image only from its context menu', function() {
		var win = this.win;

		// The video of the file keeps the placeholder, and the document stays as it was loaded.
		cy.wrap(null).should(function() {
			expect(videoOf(win).hasPoster).to.eq(false);
		});
		helper.waitForMapState('.uno:ModifiedStatus', 'false');

		cy.then(function() {
			// The fixture video holds no frame a browser can decode, so a drawn image stands in
			// for the captured frame.
			win.app.map._docLayer._videoPosterManager.captureFrame = function() {
				var canvas = win.document.createElement('canvas');
				canvas.width = 32;
				canvas.height = 32;
				var context = canvas.getContext('2d');
				context.fillStyle = '#3366cc';
				context.fillRect(0, 0, 32, 32);
				return new Promise(function(resolve) {
					canvas.toBlob(resolve, 'image/jpeg', 0.85);
				});
			};
			openVideoContextMenu(win);
		});
		helper.getContextMenuItem('Generate Preview Image').click();

		cy.wrap(null).should(function() {
			expect(videoOf(win).hasPoster).to.eq(true);
		});
		// The image is a change to the file, so the document has to be saved.
		helper.waitForMapState('.uno:ModifiedStatus', 'true');

		// The video has its image now, so its context menu no longer offers one.
		helper.typeIntoDocument('{esc}');
		cy.then(function() {
			openVideoContextMenu(win);
		});
		helper.getContextMenuItemList().should('not.contain.text', 'Generate Preview Image');
	});
});
