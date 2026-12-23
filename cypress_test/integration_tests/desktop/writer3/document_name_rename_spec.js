/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');

// A document name is one name, not a path. A host is free to take the name it is
// given literally, so a slash in it moves the document into a folder of that name
// instead of renaming it: the name field has to turn it down before it is sent.
describe(['tagdesktop'], 'Document rename', function() {

	beforeEach(function() {
		helper.setupAndLoadDocument('writer/document_name_rename.odt',
			/* isMultiUser */ false, /* copy the .wopi.json next to it */ true, undefined, 'vector=false');

		// Record what the name field puts on the wire.
		cy.getFrameWindow().then(function(win) {
			win.__sent = [];
			var send = win.app.socket.sendMessage.bind(win.app.socket);
			win.app.socket.sendMessage = function(msg) {
				win.__sent.push(msg);
				return send.apply(null, arguments);
			};
		});
	});

	function renameTo(name) {
		cy.cGet('#document-name-input').should('have.class', 'editable');
		cy.cGet('#document-name-input').clear();
		cy.cGet('#document-name-input').type(name + '{enter}');
	}

	it('a name with a slash is refused instead of being sent', function() {
		renameTo('Suivi test 20/05/2025');

		cy.cGet('#modal-dialog-invalid-document-name').should('exist');

		cy.getFrameWindow().then(function(win) {
			var sent = win.__sent.filter(function(msg) {
				return msg.startsWith('renamefile') || msg.startsWith('saveas');
			});
			expect(sent, 'rename requests').to.deep.equal([]);
		});
	});

	it('a name with a backslash is refused as well', function() {
		renameTo('Suivi test 20\\05\\2025');

		cy.cGet('#modal-dialog-invalid-document-name').should('exist');

		cy.getFrameWindow().then(function(win) {
			var sent = win.__sent.filter(function(msg) {
				return msg.startsWith('renamefile') || msg.startsWith('saveas');
			});
			expect(sent, 'rename requests').to.deep.equal([]);
		});
	});

	it('a name of just a dot is refused too', function() {
		renameTo('.');

		cy.cGet('#modal-dialog-invalid-document-name').should('exist');

		cy.getFrameWindow().then(function(win) {
			var sent = win.__sent.filter(function(msg) {
				return msg.startsWith('renamefile') || msg.startsWith('saveas');
			});
			expect(sent, 'rename requests').to.deep.equal([]);
		});
	});

	// The name field is not the only way a rename request reaches the server. A
	// request the server turns down is reported in the words the reader needs,
	// not as the command and the error kind the message carried.
	it('a rename the server refuses is reported in plain words', function() {
		cy.getFrameWindow().then(function(win) {
			win.app.map.renameFile('.');
		});

		cy.cGet('#modal-dialog-cool_alert').should('exist');
		cy.cGet('#modal-dialog-cool_alert')
			.should('contain.text', 'Please enter a valid document name.');
	});

	it('an ordinary name is still sent as a rename', function() {
		renameTo('Suivi test 20-05-2025');

		cy.cGet('#modal-dialog-invalid-document-name').should('not.exist');

		cy.getFrameWindow().then(function(win) {
			var sent = win.__sent.filter(function(msg) {
				return msg.startsWith('renamefile');
			});
			expect(sent.length, 'rename requests').to.equal(1);
		});
	});

	// A host may answer RenameFile with the new name only, so the server sends an empty url.
	function receiveRenameWithoutUrl() {
		cy.getFrameWindow().then(function(win) {
			win.app.socket._onMessage({ textMsg: 'renamefile: filename=renamed.odt url=' });
		});
		cy.cGet('#document-name-input-loading-bar').should('be.visible');
	}

	it('the loading bar shows until the renamed document has loaded again', function() {
		receiveRenameWithoutUrl();

		cy.getFrameWindow().then(function(win) {
			var bar = win.document.getElementById('document-name-input-loading-bar');
			var input = win.document.getElementById('document-name-input');
			win.__duringLoad = [];
			// The document properties arrive after the wait before the reload, and before the
			// document has loaded.
			win.app.map.once('wopiprops', function() {
				win.setTimeout(function() {
					win.__duringLoad.push({ bar: bar.style.display, disabled: input.disabled });
				}, 0);
			});
			win.app.socket._onMessage({ textMsg: 'close: reloadafterrename' });
		});

		cy.cGet('#document-name-input-loading-bar').should('not.be.visible');
		cy.cGet('#document-name-input').should('have.class', 'editable');
		cy.getFrameWindow().then(function(win) {
			expect(win.__duringLoad).to.deep.equal([{ bar: 'block', disabled: true }]);
		});
	});

	it('the loading bar stays when a report does not end the load', function() {
		receiveRenameWithoutUrl();

		cy.getFrameWindow().then(function(win) {
			win.app.map.fire('warn', { url: 'https://example.com', map: win.app.map, cmd: 'openlink' });
			win.app.map.fire('error', { cmd: 'load', kind: 'docunloading' });
		});

		cy.cGet('#document-name-input-loading-bar').should('be.visible');
	});

	it('the loading bar stops when the user cancels the password dialog', function() {
		receiveRenameWithoutUrl();

		cy.getFrameWindow().then(function(win) {
			win.app.socket._askForDocumentPassword('to-view', 'Document requires password to view.');
		});
		cy.cGet('#document-name-input-loading-bar').should('be.visible');
		cy.cGet('#modal-dialog-password-popup').should('exist');
		cy.cGet('#modal-dialog-password-popup #response-cancel').click();

		cy.cGet('#document-name-input-loading-bar').should('not.be.visible');
		cy.cGet('#document-name-input').should('have.class', 'editable');
	});

	it('the loading bar stops when the server ends the load without a message', function() {
		receiveRenameWithoutUrl();

		cy.getFrameWindow().then(function(win) {
			win.app.socket._onMessage({ textMsg: 'error: cmd=internal kind=load' });
		});

		cy.cGet('#document-name-input-loading-bar').should('not.be.visible');
	});

	it('the loading bar stops when an error is reported', function() {
		receiveRenameWithoutUrl();

		cy.getFrameWindow().then(function(win) {
			win.app.map.fire('error', { msg: 'The document could not be loaded' });
		});

		cy.cGet('#document-name-input-loading-bar').should('not.be.visible');
	});
});
