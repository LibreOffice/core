/* global describe it cy beforeEach require expect Cypress */

var helper = require('../../common/helper');
var aichatHelper = require('../../common/aichat_helper');

// The answer of the model comes from a stub of the socket, as in the other AI chat specs. The
// image then goes to the server like a local image: an upload, then an insert command.
describe(['tagdesktop'], 'AI chat: insert a generated image', function() {

	beforeEach(function() {
		this.filePath = helper.setupAndLoadDocument(
			'writer/aichat_insert_image.fodt', false, false, undefined, 'vector=false');
		cy.fixture('desktop/writer/aichat_generated_image.jpg', 'base64').as('imageData');
		cy.getFrameWindow().then((win) => {
			this.win = win;
		});
	});

	// The number of insert commands the page has sent to the server.
	function insertCommandCount(win) {
		return win.app.socket.sendMessage.getCalls().filter(function(call) {
			return typeof call.args[0] === 'string' && call.args[0].startsWith('insertfile ');
		}).length;
	}

	// Asks for an image and clicks Insert under the answer, the message at answerIndex in the
	// conversation. Returns once the page has sent the insert command and the server is idle.
	function insertGeneratedImage(win, answerIndex) {
		var insertsBefore;
		cy.getFrameWindow().then(function(frameWindow) {
			insertsBefore = insertCommandCount(frameWindow);
		});
		aichatHelper.typeIntoAIInput('Draw a lighthouse');
		cy.cGet('#aichat-send-btn button').should('not.be.disabled');
		aichatHelper.clickSend();
		cy.cGet('#aichat-insert-img-' + answerIndex + '-button').click();
		cy.getFrameWindow().should(function(frameWindow) {
			expect(insertCommandCount(frameWindow)).to.equal(insertsBefore + 1);
		});
		helper.processToIdle(win);
	}

	it('inserting two generated images leaves both in the document', function() {
		aichatHelper.enableAIAndStubSocket(this.win, { imageData: this.imageData });
		aichatHelper.openAIChat();

		insertGeneratedImage(this.win, 1);
		// The first image is selected when the second one goes in.
		cy.cGet('#document-container svg g').should('exist');
		insertGeneratedImage(this.win, 3);

		aichatHelper.closeAIChat();
		cy.getFrameWindow().then(function(win) {
			win.app.map.sendUnoCommand('.uno:Navigator');
		});
		cy.cGet('#contenttree')
			.contains('.ui-treeview-cell-text-content', 'Images')
			.parents('.ui-treeview-entry')
			.find('.ui-treeview-expander')
			.click();
		cy.cGet('#contenttree .ui-treeview-cell-text-content')
			.filter(function() {
				return /^Image\d+$/.test(this.textContent);
			})
			.should('have.length', 2);
	});

	it('the saved document holds the image with the bytes the provider sent', function() {
		var imageData = this.imageData;
		aichatHelper.enableAIAndStubSocket(this.win, { imageData: imageData });
		aichatHelper.openAIChat();

		insertGeneratedImage(this.win, 1);
		cy.getFrameWindow().then(function(win) {
			win.app.map.save(false, false);
		});
		helper.waitUntilDocumentSaved();

		// A flat ODF file carries an image as base64 in office:binary-data.
		cy.readFile(Cypress.env('DATA_WORKDIR') + this.filePath).should(function(content) {
			var embedded = /<office:binary-data>([^<]*)<\/office:binary-data>/.exec(content);
			expect(embedded, 'an embedded image').to.not.equal(null);
			expect(embedded[1].replace(/\s/g, '')).to.equal(imageData);
		});
	});
});
