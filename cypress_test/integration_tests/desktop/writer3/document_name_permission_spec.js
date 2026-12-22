/* global describe it cy before beforeEach require */

var helper = require('../../common/helper');

// The WOPI data next to this spec's document describes a host that allows
// neither Save As (UserCanNotWriteRelative) nor rename (SupportsRename), so
// there is no way for the user to give the document another name.
describe(['tagdesktop'], 'Document name editability', { testIsolation: false }, function() {

	before(function() {
		helper.setupAndLoadDocument('writer/document_name_permission.fodt',
			/* isMultiUser */ false, /* copy the .wopi.json next to it */ true, undefined, 'vector=false');
	});

	function documentNameInput() {
		return cy.cGet('#document-name-input');
	}

	// An automatic save runs in the background save process, which reports its
	// start and its end with these two frames.
	function backgroundSave() {
		cy.getFrameWindow().then(function(win) {
			win.app.socket._onMessage({ textMsg: 'progress: { "id":"start", "type":"bg" }' });
		});

		cy.cGet('#document-name-input-progress-bar').should('be.visible');

		cy.getFrameWindow().then(function(win) {
			win.app.socket._onMessage({ textMsg: 'progress: { "id":"finish", "type":"bg" }' });
		});

		cy.cGet('#document-name-input-progress-bar').should('not.be.visible');
	}

	it('the name is read-only when the host allows neither Save As nor rename', function() {
		documentNameInput().should('be.disabled').should('not.have.class', 'editable');
	});

	it('the name is still read-only once a background save has finished', function() {
		helper.typeIntoDocument('a few words');

		backgroundSave();

		documentNameInput().should('be.disabled').should('not.have.class', 'editable');
	});

	it('the name is still read-only once the loading animation has ended', function() {
		cy.getFrameWindow().then(function(win) {
			win.app.map.uiManager.documentNameInput.showLoadingAnimation();
		});

		cy.cGet('#document-name-input-loading-bar').should('be.visible');

		cy.getFrameWindow().then(function(win) {
			win.app.map.uiManager.documentNameInput.hideLoadingAnimation();
		});

		cy.cGet('#document-name-input-loading-bar').should('not.be.visible');

		documentNameInput().should('be.disabled').should('not.have.class', 'editable');
	});

	it('a host that allows Save As gets an editable name back after a background save', function() {
		cy.getFrameWindow().then(function(win) {
			win.app.map['wopi'].UserCanNotWriteRelative = false;
			win.app.map.uiManager.documentNameInput.restoreDocumentNameInput();
		});

		documentNameInput().should('not.be.disabled').should('have.class', 'editable');

		backgroundSave();

		documentNameInput().should('not.be.disabled').should('have.class', 'editable');

		cy.getFrameWindow().then(function(win) {
			win.app.map['wopi'].UserCanNotWriteRelative = true;
			win.app.map.uiManager.documentNameInput.restoreDocumentNameInput();
		});
	});

	describe('a host that allows rename but not Save As', function() {
		before(function() {
			cy.getFrameWindow().then(function(win) {
				win.app.map['wopi'].SupportsRename = true;
				win.app.map['wopi'].UserCanRename = true;
				win.app.map.uiManager.documentNameInput.restoreDocumentNameInput();
			});
		});

		beforeEach(function() {
			// Record what the name field puts on the wire.
			cy.getFrameWindow().then(function(win) {
				win.__sent = [];
				if (win.__recording) return;
				win.__recording = true;
				var send = win.app.socket.sendMessage.bind(win.app.socket);
				win.app.socket.sendMessage = function(msg) {
					win.__sent.push(msg);
					return send.apply(null, arguments);
				};
			});
		});

		function renameRequests() {
			return cy.getFrameWindow().then(function(win) {
				return win.__sent.filter(function(msg) {
					return msg.startsWith('renamefile') || msg.startsWith('saveas');
				});
			});
		}

		it('the name is editable', function() {
			documentNameInput().should('not.be.disabled').should('have.class', 'editable');
		});

		it('a name with another extension is refused instead of being sent', function() {
			documentNameInput().clear();
			documentNameInput().type('renamed.odt{enter}');

			cy.cGet('#modal-dialog-document-format-change').should('exist');
			cy.cGet('#modal-dialog-document-format-change')
				.should('contain.text', 'extension of its name cannot change');

			renameRequests().should('deep.equal', []);

			cy.cGet('#document-format-change-response').click();
			cy.cGet('#modal-dialog-document-format-change').should('not.exist');
		});

		it('a name with the same extension is sent as a rename', function() {
			cy.getFrameWindow().then(function(win) {
				// Leave the document where it is: only the request matters here.
				win.app.map.renameFile = function(name) {
					win.__sent.push('renamefile filename=' + name);
				};
			});

			documentNameInput().clear();
			documentNameInput().type('renamed.fodt{enter}');

			cy.cGet('#modal-dialog-document-format-change').should('not.exist');
			renameRequests().should('deep.equal', ['renamefile filename=renamed']);
		});
	});
});
