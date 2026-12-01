/* -*- js-indent-level: 8 -*- */
/* global describe it cy require */

const desktopHelper = require('../../common/desktop_helper');

describe(['tagdesktop', 'tagnextcloud', 'tagproxy'], 'Master document', { testIsolation: false }, function() {

	desktopHelper.shareDocumentAcrossTests('writer/master_document.odm', {
		notebookbar: true,
		viewport: [1920, 1080],
	});

	it('offers the formats a master document can be saved in', function() {
		cy.cGet('#File-tab-label').click();
		cy.cGet('#File-container .unodownloadas button').click();

		// its own format comes with the formats that hold the content of its linked sections
		cy.cGet('.downloadas-odm-submenu-icon').should('exist');
		cy.cGet('.downloadas-odt-submenu-icon').should('exist');
		cy.cGet('.downloadas-docx-submenu-icon').should('exist');
		cy.cGet('.downloadas-doc-submenu-icon').should('exist');
		cy.cGet('.downloadas-rtf-submenu-icon').should('exist');
		cy.cGet('.exportepub-submenu-icon').should('exist');
		cy.cGet('.downloadas-md-submenu-icon').should('exist');
		cy.cGet('body').type('{esc}');
	});

	it('lists the parts of a master document on a tab of the Navigator', function() {
		// a master document opens with the Navigator
		cy.cGet('#tab-master').should('be.visible');

		// the headings are on the Outline tab, the parts of the document on the Master View tab
		cy.cGet('#tab-navigator').click();
		cy.cGet('#NavigatorPanel #contenttree').should('be.visible');
		cy.cGet('#NavigatorPanel #globaltree').should('not.be.visible');

		cy.cGet('#tab-master').click();
		cy.cGet('#NavigatorPanel #contenttree').should('not.be.visible');
		cy.cGet('#NavigatorPanel #globaltree').should('be.visible');
		cy.cGet('#NavigatorPanel #globaltree').should('contain.text', 'Present');

		// the Update menu of its toolbar opens in the browser, and a choice closes it
		cy.cGet('#NavigatorPanel #global #update .arrowbackground').click();
		cy.cGet('#__MENU___updateall').should('be.visible');
		cy.cGet('#__MENU___updateall').click();
		cy.cGet('#__MENU___updateall').should('not.exist');

		// the update finds the file of a part missing, and the list shows it as a broken link
		cy.cGet('#NavigatorPanel #globaltree .ui-treeview-entry.ui-treeview-entry-textcolor')
			.should('contain.text', 'Missing');

		// so it opens again
		cy.cGet('#NavigatorPanel #global #update .arrowbackground').click();
		cy.cGet('#__MENU___updateall').should('be.visible');
		cy.cGet('body').type('{esc}');
	});

	it('shows how the files of the chapters are on the storage', function() {
		// a storage that answers for the files tells the view how each one is
		cy.getFrameWindow().then(function(win) {
			// the commands for the files stay here, as this server has no storage to ask
			const send = win.app.socket.sendMessage.bind(win.app.socket);
			cy.stub(win.app.socket, 'sendMessage').callsFake(function(message) {
				if (typeof message !== 'string' || !message.startsWith('linkedfile '))
					send.apply(null, arguments);
			}).as('sent');
			win.app.socket._onMessage({ textMsg: 'remotelinks: ' + JSON.stringify({ documents: [], files: [
				{ id: 'present.odt', state: 'available', sourceModifiedTime: '2026-11-01T08:00:00Z',
				  lastModifiedTime: '2026-11-30T10:00:00.000000Z', persistentLink: 'reference-1' },
				{ id: 'missing.odt', state: 'moved', sourceModifiedTime: '', lastModifiedTime: '',
				  persistentLink: 'reference-2', newPath: 'chapters/missing.odt' },
			] }) });
		});

		// the list is under the chapters of the Master View tab only
		cy.cGet('#tab-navigator').click();
		cy.cGet('#linked-chapters').should('not.be.visible');
		cy.cGet('#tab-master').click();
		cy.cGet('#linked-chapters').should('be.visible');

		// a chapter that changed on the storage can be read anew
		cy.cGet('#linked-chapters li[data-id="present.odt"] .slide-import-source-badge.outdated')
			.should('contain.text', 'Changed');
		cy.cGet('#linked-chapters li[data-id="present.odt"] .linked-chapter-update').click();
		cy.get('@sent').should('have.been.calledWith', 'linkedfile refresh id=present.odt');

		// a chapter whose file moved can be linked to where it is now
		cy.cGet('#linked-chapters li[data-id="missing.odt"] .slide-import-source-badge')
			.should('contain.text', 'Moved');
		cy.cGet('#linked-chapters li[data-id="missing.odt"] .linked-chapter-relink').click();
		cy.get('@sent').should('have.been.calledWith',
			'linkedfile relink id=missing.odt path=chapters%2Fmissing.odt');

		cy.cGet('#linked-chapters .linked-chapters-check').click();
		cy.get('@sent').should('have.been.calledWith', 'linkedfile check');
	});
});
