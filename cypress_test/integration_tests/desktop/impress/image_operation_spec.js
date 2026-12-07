/* global describe it require cy beforeEach expect */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');
var { triggerNewSVGForShapeInTheCenter } = require('../../common/impress_helper');

describe(['tagdesktop'], 'Image Operation Tests', function() {

	beforeEach(function() {
		helper.setupAndLoadDocument('impress/image_operation.odp', false, false, undefined, 'vector=false');
		desktopHelper.switchUIToNotebookbar();
		cy.viewport(1920,1080);

		cy.getFrameWindow().then((win) => {
			helper.processToIdle(win);
			this.win = win;
		});
	});

	it('Insert/Delete image',function() {
		helper.processToIdle(this.win);
		desktopHelper.insertImage();

		//make sure that image is in focus
		cy.cGet('#document-container svg g')
			.should('exist');

		desktopHelper.deleteImage();
	});

	it('Insert an image whose file name has a space', function () {
		helper.processToIdle(this.win);
		cy.cGet('#document-container svg g').should('not.exist');

		cy.getFrameWindow().then(function (win) {
			cy.spy(win.app.socket, 'sendMessage').as('sendMessage');
		});

		desktopHelper.selectNotebookbarTab('Insert');
		desktopHelper.getNbItem('InsertGraphic', 'Insert').should('not.have.attr', 'disabled');
		desktopHelper.getNbIcon('InsertGraphic', 'Insert').click();
		cy.cGet('#insertgraphic[type=file]').attachFile({
			filePath: 'desktop/writer/image_to_insert.png',
			fileName: 'image to insert.png',
			encoding: 'binary',
		});

		// The insert command is one name and one type, so the space stays inside the name.
		cy.get('@sendMessage').should('have.been.calledWithMatch',
			/^insertfile name=\S*image%20to%20insert\.png type=graphic$/);
		helper.processToIdle(this.win);

		cy.cGet('#document-container svg g').should('exist');
	});

	it("Insert multimedia", function () {
		helper.processToIdle(this.win);
		desktopHelper.insertVideo();

		// The video foreignObject lives inside a nested <svg> wrapper.
		// Verify the wrapper has explicit dimensions so it does not
		// fall back to the SVG default 300x150 and clip the video.
		cy.cGet('#document-container svg svg').should('have.attr', 'width');
		cy.cGet('#document-container svg svg').should('have.attr', 'height');
		cy.cGet('#document-container svg svg foreignObject').then(function ($fo) {
			var foWidth = $fo.attr('width');
			var foHeight = $fo.attr('height');
			cy.cGet('#document-container svg svg').should('have.attr', 'width', foWidth);
			cy.cGet('#document-container svg svg').should('have.attr', 'height', foHeight);
		});

		// The view can fetch the video it shows.
		cy.cGet('#document-container svg svg foreignObject video source')
			.invoke('attr', 'src')
			.then(function (src) {
				cy.request(src).its('status').should('eq', 200);
			});
	});

	// Replaces the browser's camera and microphone with a painted canvas and a test tone.
	function fakeCaptureDevices(win) {
		const paintedStream = function (color) {
			const canvas = win.document.createElement('canvas');
			canvas.width = 320;
			canvas.height = 240;
			const context = canvas.getContext('2d');
			win.setInterval(function () {
				context.fillStyle = color;
				context.fillRect(0, 0, canvas.width, canvas.height);
			}, 50);
			return canvas.captureStream(20);
		};

		const audioContext = new win.AudioContext();
		const tone = function () {
			const oscillator = audioContext.createOscillator();
			const destination = audioContext.createMediaStreamDestination();
			oscillator.connect(destination);
			oscillator.start();
			return destination.stream.getAudioTracks()[0];
		};

		cy.stub(win.navigator.mediaDevices, 'getUserMedia').callsFake(function (constraints) {
			const stream = new win.MediaStream();
			if (constraints.video)
				stream.addTrack(paintedStream('#00ff00').getVideoTracks()[0]);
			if (constraints.audio)
				stream.addTrack(tone());
			return Promise.resolve(stream);
		});
	}

	function clickRecordEntry(label) {
		cy.cGet('#Insert-tab-label').click();
		cy.cGet('#Insert-container .insertmultimedia .arrowbackground').click();
		cy.cGet('body').contains('.ui-combobox-entry', label).click();
	}

	// Starts the recording entry named label and lets it record for a second.
	function startRecordingFromMenu(label) {
		clickRecordEntry(label);
		cy.cGet('.media-recording-panel').should('be.visible');
		cy.cGet('.media-recording-time').should('have.text', '0:01');
	}

	// Records for a second with the recording entry named label and inserts the result.
	function recordFromMenu(label) {
		startRecordingFromMenu(label);
		cy.cGet('.media-recording-panel').contains('button', 'Stop and Insert').click();
		cy.cGet('.media-recording-panel').should('not.exist');
	}

	it('Record audio into the slide', function () {
		helper.processToIdle(this.win);

		cy.getFrameWindow().then(function (win) {
			fakeCaptureDevices(win);
			cy.spy(win.app.socket, 'sendMessage').as('sendMessage');
		});

		recordFromMenu('Record Audio...');

		cy.get('@sendMessage').should('have.been.calledWithMatch',
			/^insertfile name=\S*Recording\S*\.webm type=multimedia/);
		cy.cGet('#document-container svg foreignObject video').should('exist');
	});

	it('Record the camera into the slide', function () {
		helper.processToIdle(this.win);

		cy.getFrameWindow().then(function (win) {
			fakeCaptureDevices(win);
			cy.spy(win.app.socket, 'sendMessage').as('sendMessage');
		});

		recordFromMenu('Record Camera...');

		cy.get('@sendMessage').should('have.been.calledWithMatch',
			/^insertfile name=\S*Recording\S*\.webm type=multimedia/);
		cy.cGet('#document-container svg foreignObject video').should('exist');
	});

	it('The recording panel says what it records and when it is paused', function () {
		helper.processToIdle(this.win);

		cy.getFrameWindow().then(function (win) {
			fakeCaptureDevices(win);
		});

		startRecordingFromMenu('Record Camera...');
		cy.cGet('.media-recording-state').should('have.text', 'Recording video');
		cy.cGet('.media-recording-dot').should('be.visible');

		cy.cGet('.media-recording-panel').contains('button', 'Pause').click();
		cy.cGet('.media-recording-state').should('have.text', 'Paused');
		cy.cGet('.media-recording-dot').should('not.be.visible');

		cy.cGet('.media-recording-panel').contains('button', 'Resume').click();
		cy.cGet('.media-recording-state').should('have.text', 'Recording video');
		cy.cGet('.media-recording-dot').should('be.visible');

		cy.cGet('.media-recording-panel').contains('button', 'Discard').click();
		cy.cGet('.media-recording-panel').should('not.exist');
	});

	it('The recording panel says when it records audio', function () {
		helper.processToIdle(this.win);

		cy.getFrameWindow().then(function (win) {
			fakeCaptureDevices(win);
		});

		startRecordingFromMenu('Record Audio...');
		cy.cGet('.media-recording-state').should('have.text', 'Recording audio');

		cy.cGet('.media-recording-panel').contains('button', 'Discard').click();
		cy.cGet('.media-recording-panel').should('not.exist');
	});

	it('Stopping twice inserts the whole recording', function () {
		helper.processToIdle(this.win);

		cy.getFrameWindow().then(function (win) {
			fakeCaptureDevices(win);
			cy.spy(win.app.map, 'fire').as('mapFire');
		});

		startRecordingFromMenu('Record Audio...');
		// The recording hands over its data every second, so by now the first part, which holds
		// the file header, has arrived.
		cy.cGet('.media-recording-time').should('have.text', '0:02');

		// A double click, or a device with two tracks going away, asks to stop twice in a row.
		cy.cGet('.media-recording-panel').contains('button', 'Stop and Insert').then(function ($button) {
			$button[0].click();
			$button[0].click();
		});
		cy.cGet('.media-recording-panel').should('not.exist');

		cy.get('@mapFire').should('have.been.calledWith', 'insertmultimedia');
		cy.get('@mapFire').then(function (fire) {
			const call = fire.getCalls().find(function (c) { return c.args[0] === 'insertmultimedia'; });
			return call.args[1].file.slice(0, 4).arrayBuffer();
		}).then(function (buffer) {
			// A whole WebM file starts with its EBML header.
			expect(Array.from(new Uint8Array(buffer))).to.deep.equal([0x1a, 0x45, 0xdf, 0xa3]);
		});
	});

	it('Discarding a recording gives the focus back to the document', function () {
		helper.processToIdle(this.win);

		cy.getFrameWindow().then(function (win) {
			fakeCaptureDevices(win);
		});

		startRecordingFromMenu('Record Audio...');
		cy.cGet('.media-recording-panel').contains('button', 'Discard').click();
		cy.cGet('.media-recording-panel').should('not.exist');
		helper.assertFocus('className', 'clipboard');
	});

	it('A recording that fails to upload can be saved', function () {
		helper.processToIdle(this.win);

		cy.intercept({ method: 'POST', url: /\/insertfile/ }, { statusCode: 413 });
		cy.getFrameWindow().then(function (win) {
			fakeCaptureDevices(win);
			cy.stub(win.HTMLAnchorElement.prototype, 'click').as('linkClick');
		});

		recordFromMenu('Record Audio...');

		cy.cGet('#modal-dialog-media-recording-not-inserted')
			.should('be.visible')
			.and('contain.text', 'Save the recording to this computer');
		cy.cGet('#modal-dialog-media-recording-not-inserted #response-ok')
			.should('have.text', 'Save Recording')
			.click();
		cy.get('@linkClick').should('have.been.calledOnce');
		cy.get('@linkClick').its('firstCall.thisValue.download').should('match', /^Recording .*\.webm$/);
	});

	it('Recording with blocked microphone access says so', function () {
		helper.processToIdle(this.win);

		cy.getFrameWindow().then(function (win) {
			cy.stub(win.navigator.mediaDevices, 'getUserMedia')
				.rejects(new win.DOMException('Permission denied', 'NotAllowedError'));
		});

		clickRecordEntry('Record Audio...');

		cy.cGet('.media-recording-panel').should('not.exist');
		cy.cGet('#modal-dialog-cool_alert').should('contain.text', 'Access to the microphone is blocked');
	});

	it('Insert an animated GIF as multimedia', function () {
		// An image picked through Insert Local Multimedia goes into the slide
		// as a picture, so an animated GIF shows and keeps its animation.
		helper.processToIdle(this.win);

		cy.getFrameWindow().then(function (win) {
			cy.spy(win.app.socket, 'sendMessage').as('sendMessage');
		});

		cy.cGet('#Insert-tab-label').click();
		cy.cGet('#Insert-container .inline.insertmultimedia').click();
		cy.cGet('#insertmultimedia[type=file]').attachFile(
			'/desktop/impress/animated_to_insert.gif'
		);

		cy.get('@sendMessage').should('have.been.calledWithMatch',
			/^insertfile name=\S+ type=graphic$/);
		helper.processToIdle(this.win);

		cy.cGet('#document-container svg g').should('exist');
		cy.cGet('#document-container svg foreignObject video').should('not.exist');
	});

	it('Animated GIF overlays stay off the master view', function () {
		var win = this.win;
		helper.processToIdle(win);

		cy.cGet('#Insert-tab-label').click();
		cy.cGet('#Insert-container .inline.insertmultimedia').click();
		cy.cGet('#insertmultimedia[type=file]').attachFile(
			'/desktop/impress/animated_to_insert.gif'
		);

		// The animated image plays as an overlay section over the slide.
		cy.cGet('[id^="test-div-AnimatedGif-"]').should('exist');

		// The master view shows the master page under the same part number,
		// which carries no animated image of its own.
		cy.then(function () {
			win.app.map.sendUnoCommand('.uno:SlideMasterPage');
		});
		cy.cGet('[id^="test-div-AnimatedGif-"]').should('not.exist');

		// Back in the normal view nothing is selected, so the image stands
		// still until it is selected again.
		cy.then(function () {
			win.app.map.sendUnoCommand('.uno:CloseMasterView');
		});
		helper.processToIdle(win);
		cy.cGet('[id^="test-div-AnimatedGif-"]').should('not.exist');
		cy.then(function () {
			win.app.map.sendUnoCommand('.uno:SelectAll');
		});
		cy.cGet('[id^="test-div-AnimatedGif-"]').should('exist');
	});

	it('Animated GIF plays only while it is selected', function () {
		var win = this.win;
		helper.processToIdle(win);

		cy.cGet('#Insert-tab-label').click();
		cy.cGet('#Insert-container .inline.insertmultimedia').click();
		cy.cGet('#insertmultimedia[type=file]').attachFile(
			'/desktop/impress/animated_to_insert.gif'
		);

		// The inserted image is selected, so it plays as an overlay section.
		cy.cGet('[id^="test-div-AnimatedGif-"]').should('exist');

		// Once deselected the tiles show its first frame and the overlay goes.
		helper.typeIntoDocument('{esc}');
		cy.cGet('[id^="test-div-AnimatedGif-"]').should('not.exist');

		cy.then(function () {
			win.app.map.sendUnoCommand('.uno:SelectAll');
		});
		cy.cGet('[id^="test-div-AnimatedGif-"]').should('exist');
	});

	it('Inserted video gets a poster image from the browser', function () {
		// The engine cannot play a video, so the browser takes a frame of the
		// inserted video and uploads it, and the engine keeps it as the preview
		// and tells every view that the video has one.
		helper.processToIdle(this.win);

		cy.getFrameWindow().then(function (win) {
			cy.spy(win.app.socket, 'sendMessage').as('sendMessage');
			const manager = win.app.map._docLayer._videoPosterManager;
			// The first capture waits a few seconds after load; the test does not.
			manager._started = true;
			// The fixture video holds no frame a browser can decode, so a drawn
			// image stands in for the captured frame.
			manager.captureFrame = function () {
				const canvas = win.document.createElement('canvas');
				canvas.width = 32;
				canvas.height = 32;
				const context = canvas.getContext('2d');
				context.fillStyle = '#3366cc';
				context.fillRect(0, 0, 32, 32);
				return new Promise(function (resolve) {
					canvas.toBlob(resolve, 'image/jpeg', 0.85);
				});
			};
		});

		desktopHelper.insertVideo();

		cy.get('@sendMessage', { timeout: 30000 }).should('have.been.calledWithMatch',
			/^videoposter name=\S+ id=\d+$/);

		cy.getFrameWindow().then(function (win) {
			cy.wrap(win.app.map._docLayer._videoPosterManager)
				.its('_presentationInfo.slides.0.videos.0.hasPoster', { timeout: 30000 })
				.should('eq', true);
		});
	});

	it('Insert multimedia from WOPI URL shows progress feedback', function () {
		// Inserting a remote video shows a busy popup while the kit
		// downloads it, and the popup is cleared once the insert finishes.
		helper.processToIdle(this.win);

		cy.getFrameWindow().then(function (win) {
			cy.stub(win.app.socket, 'sendMessage').as('insertMessage');
			// Skip the getchildid round-trip so _sendURL runs synchronously.
			win.app.map.fileInserter._childId = 'cypress-child';
			win.app.map.insertURL('http://example.invalid/video.mp4', 'multimediaurl');
		});

		cy.get('@insertMessage').should('have.been.calledWithMatch', 'type=multimediaurl');

		const BUSY_POPUP_DELAY_MS = 1500;
		cy.cGet('#busypopup', { timeout: BUSY_POPUP_DELAY_MS }).should('exist');

		// The kit reports the insert finished.
		cy.getFrameWindow().then(function (win) {
			win.app.socket._onMessage({
				textMsg: 'unocommandresult: {"commandName":".uno:InsertAVMedia","success":"true"}',
			});
		});

		cy.cGet('#busypopup').should('not.exist');
	});

	it.skip('Crop Image', function () {
		desktopHelper.insertImage();
		helper.assertImageSize(438, 111);

		cy.cGet('#Crop').should('be.visible');
		cy.cGet('#Crop').click();

		cy.cGet('#test-div-shape-handle-3').then(($handle) => {
			const rect = $handle[0].getBoundingClientRect();
			const startX = rect.left + rect.width / 2;
			const startY = rect.top + rect.height / 2;
			const moveX = 20;

			cy.cGet('body').realMouseDown({ x: startX, y: startY });
			cy.cGet('body').realMouseMove(startX + moveX, startY);
			cy.cGet('body').realMouseUp();
		});

		cy.cGet('#canvas-container > svg').should('exist');
		cy.cGet('#test-div-shape-handle-3').should('exist');
		helper.assertImageSize(418, 111);
	});


	it('Resize image when keep ratio option enabled and disabled', function() {
		cy.cGet('#optionstoolboxdown .unoModifyPage button').click();	
		cy.cGet('#sidebar-panel').should('not.be.visible');
		
		desktopHelper.insertImage();
		//when Keep ratio is unchecked
		helper.assertImageSize(438, 111);
		cy.viewport(1000,660);

		cy.cGet('#optionstoolboxdown .unoModifyPage button').click();
		cy.cGet('#sidebar-panel').should('be.visible');

		cy.cGet('#sidebar-dock-wrapper').should('be.visible');
		helper.processToIdle(this.win);

		cy.cGet('.ui-expander-label').contains('Position and Size')
			.scrollIntoView().should('be.visible').click();

		cy.cGet('#selectwidth input').type('{selectAll}{backspace}10{enter}');

		cy.cGet('#selectheight input').type('{selectAll}{backspace}4{enter}');

		triggerNewSVGForShapeInTheCenter();

		helper.assertImageSize(322, 129);

		//Keep ratio checked
		cy.cGet('#sidebar-dock-wrapper').should('be.visible');
		helper.processToIdle(this.win);

		cy.cGet('.ui-expander-label').contains('Position and Size')
			.scrollIntoView().should('be.visible').click();

		cy.cGet('#ratio input').check();

		cy.cGet('#selectheight input').type('{selectAll}{backspace}5{enter}');

		triggerNewSVGForShapeInTheCenter();

		helper.assertImageSize(402, 161);
	});
});
