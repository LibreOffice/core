/* -*- js-indent-level: 8 -*- */
/* global describe it cy require expect */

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

	it('shows the whole name of a part that is cut in a tooltip', function() {
		const longName = 'Present, a chapter whose name is much longer than the Navigator is wide';
		// a test run has tooltips only when asked for, as with the tooltips=true parameter
		cy.getFrameWindow().then(function(win) {
			win.app.map.tooltip = win.L.control.tooltip();
		});
		cy.cGet('#tab-master').click();
		cy.cGet('#NavigatorPanel #globaltree .ui-treeview-cell-text-content')
			.contains(/^Present$/)
			.as('name', { type: 'static' })
			.invoke('text', longName);

		// the name ends in an ellipsis, and the tooltip shows all of it
		cy.get('@name').closest('.ui-treeview-cell-text').trigger('mouseover');
		cy.cGet('#cooltip').should('be.visible').and('have.text', longName);
		cy.get('@name').closest('.ui-treeview-cell-text').trigger('mouseout');
		cy.cGet('#cooltip').should('not.be.visible');
		cy.get('@name').invoke('text', 'Present');
		cy.getFrameWindow().then(function(win) {
			delete win.app.map.tooltip;
		});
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
				  lastModifiedTime: '2026-11-30T10:00:00.000000Z', persistentLink: 'reference-1',
				  sections: ['Present'] },
				{ id: 'missing.odt', state: 'moved', sourceModifiedTime: '', lastModifiedTime: '',
				  persistentLink: 'reference-2', newPath: 'chapters/missing.odt',
				  sections: ['Missing'] },
				// a section named like the row of the text of the master document
				{ id: 'named-like-text.odt', state: 'available', sourceModifiedTime: '',
				  lastModifiedTime: '', persistentLink: 'reference-3', sections: ['Master'] },
			] }) });
		});

		// showing the Master View asks the storage how the files are, each time, also when the
		// answer to the last question changed nothing
		cy.cGet('#tab-navigator').click();
		cy.cGet('#tab-master').click();
		cy.get('@sent').should('have.been.calledWith', 'linkedfile check');
		cy.cGet('#tab-navigator').click();
		cy.cGet('#tab-master').click();
		cy.get('@sent').should(function(sent) {
			const checks = sent.getCalls().filter(function(call) {
				return call.args[0] === 'linkedfile check';
			});
			expect(checks.length).to.be.at.least(2);
		});

		// only the rows of sections show how a file is, not the row of the text
		cy.cGet('#globaltree .linked-chapter-status[data-id="present.odt"]').should('exist');
		cy.cGet('#globaltree .linked-chapter-status[data-id="named-like-text.odt"]').should('not.exist');

		// the row of a chapter whose file changed offers to read it anew, and says why
		cy.cGet('#globaltree .linked-chapter-status[data-id="present.odt"] .linked-chapter-update')
			.should('have.attr', 'data-cooltip', 'The file changed. Update the chapter.')
			.click();
		cy.get('@sent').should('have.been.calledWith', 'linkedfile refresh id=present.odt');

		// the row of a chapter whose file moved says where to, and can link it to where the file
		// is now
		cy.cGet('#globaltree .linked-chapter-status[data-id="missing.odt"] .linked-chapter-update')
			.should('have.attr', 'aria-description', 'The file moved to chapters/missing.odt. Read it there.');
		cy.cGet('#globaltree .linked-chapter-status[data-id="missing.odt"] .linked-chapter-relink').click();
		cy.get('@sent').should('have.been.calledWith',
			'linkedfile relink id=missing.odt path=chapters%2Fmissing.odt');

		// a chapter that is up to date says so on its row, and offers no update
		cy.getFrameWindow().then(function(win) {
			win.app.socket._onMessage({ textMsg: 'remotelinks: ' + JSON.stringify({ documents: [], files: [
				{ id: 'present.odt', state: 'available', sourceModifiedTime: '2026-11-30T10:00:00Z',
				  lastModifiedTime: '2026-11-30T10:00:00.000000Z', persistentLink: 'reference-1',
				  sections: ['Present'] },
			] }) });
		});
		cy.cGet('#globaltree .linked-chapter-status[data-id="present.odt"] .slide-import-source-badge.linked')
			.should('have.attr', 'aria-label', 'Up to date');
		cy.cGet('#globaltree .linked-chapter-status[data-id="present.odt"] .linked-chapter-update')
			.should('not.exist');
		cy.cGet('#globaltree .linked-chapter-status[data-id="missing.odt"]').should('not.exist');
	});
});
