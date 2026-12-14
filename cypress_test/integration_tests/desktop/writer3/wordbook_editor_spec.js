/* global describe it cy beforeEach require Cypress expect */

const helper = require('../../common/helper');
const ceHelper = require('../../common/contenteditable_helper');
const desktopHelper = require('../../common/desktop_helper');

describe(['tagdesktop'], 'Editing the custom dictionaries.', function() {

	// The dev WOPI server keeps a preset store only for a test that asks for one with
	// an explicit userid. Where it files an upload away mirrors userPresetDir() in
	// test/TestWopiFileServer.hpp.
	const userId = 'wordbook-editor';
	const userQuery = 'userid=' + userId;
	const userStore = Cypress.env('PRESETS_ROOT') + '/user/u-' + userId;
	const storedWordbook = userStore + '/travel.dic';

	function settingsBody() {
		return cy.cframe()
			.find('.iframe-settings-modal')
			.its('0.contentDocument').should('exist')
			.its('body').should('not.be.empty')
			.then(cy.wrap);
	}

	function openDictionaries() {
		cy.getFrameWindow().then(function(win) {
			win.app.map.settings.showSettingsDialog('wordbook');
		});
		cy.cGet('.iframe-settings-wrap').should('be.visible');
		// The section is built after the dialog has fetched the user's settings from the host.
		settingsBody().find('#newWordbookButton', { timeout: 30000 }).should('exist');
		settingsBody().find('#newWordbookButton').scrollIntoView().should('be.visible');
	}

	beforeEach(function() {
		cy.task('removeUserPresets', { userId: userId });
		helper.setupAndLoadDocument('writer/presets.odt', false, false,
			undefined, userQuery + '&vector=false');
		cy.cGet('div.clipboard').as('clipboard');
	});

	it('A new dictionary is stored empty and opens in the editor.', function() {
		openDictionaries();
		settingsBody().find('#newWordbookButton').click();
		settingsBody().find('.modal input.input-field__input').type('travel{enter}');

		settingsBody().find('.modal h2').should('have.text', 'travel.dic (Edit)');
		cy.readFile(storedWordbook).should('eq', 'OOoUserDict1\nlang: <none>\ntype: positive\n---');
	});

	it('Imported words are added once each, and saved with the dictionary.', function() {
		openDictionaries();
		settingsBody().find('#newWordbookButton').click();
		settingsBody().find('.modal input.input-field__input').type('travel{enter}');
		settingsBody().find('.modal h2').should('have.text', 'travel.dic (Edit)');

		// The file input is hidden by design: the Import Words button opens its file picker,
		// which a test cannot drive.
		settingsBody().find('.modal input[type=file]').selectFile({
			contents: Cypress.Buffer.from('Zzquixotry\nZzplorkvane\nZzquixotry\n'),
			fileName: 'words.txt',
		}, { force: true });

		settingsBody().find('.wordbook-import-status').should('have.text', 'Words added: 2');
		settingsBody().find('.modal .dic-button-container .button-primary').click();
		cy.readFile(storedWordbook).should('contain', 'Zzquixotry').and('contain', 'Zzplorkvane');
	});

	it('A hyphenation file is refused, and the dictionary keeps its words.', function() {
		openDictionaries();
		settingsBody().find('#newWordbookButton').click();
		settingsBody().find('.modal input.input-field__input').type('travel{enter}');
		settingsBody().find('.modal h2').should('have.text', 'travel.dic (Edit)');

		// A hyphenation file is a .dic file too, and it starts with its character set.
		settingsBody().find('.modal input[type=file]').selectFile({
			contents: Cypress.Buffer.from('UTF-8\nLEFTHYPHENMIN 2\na1\n.ab3c\n'),
			fileName: 'hyph_xx.dic',
		}, { force: true });

		settingsBody().contains('.modal p', 'is not a user dictionary').should('be.visible');
		settingsBody().contains('.modal button', 'OK').click();
		settingsBody().find('.wordbook-import-status').should('have.text', '');
		settingsBody().find('.modal .dic-button-container .button-primary').click();
		cy.readFile(storedWordbook).should('eq', 'OOoUserDict1\nlang: <none>\ntype: positive\n---');
	});

	it('A dictionary is listed under its title and language.', function() {
		cy.writeFile(userStore + '/travel.dic',
			'OOoUserDict1\nlang: de-DE\ntype: positive\ntitle: Reisen und Orte\n---\nZzquixotry\n');
		openDictionaries();

		settingsBody().contains('#wordbookList .list-item-content__name', 'Reisen und Orte [German (Germany)]')
			.should('have.attr', 'title', 'travel.dic');
	});

	it('A built-in dictionary switched off stays off in the saved settings.', function() {
		openDictionaries();
		settingsBody().contains('.builtin-wordbooks .checkbox-radio-switch', 'technical [All]')
			.find('input').should('be.checked').click({ force: true });
		cy.cGet('#iframe-settings-save').click();

		// The test server gives every user the shared configuser.xcu, which the dialog saves into
		// the user's own store.
		cy.readFile(userStore + '/configuser.xcu')
			.should('contain', '<prop oor:name="ActiveDictionaries" oor:op="fuse"><value>')
			.and('contain', '<it>en-US.dic</it>')
			.and('not.contain', 'technical.dic');
	});

	it('A built-in dictionary shows its words, and the view cannot change them.', function() {
		openDictionaries();
		settingsBody().contains('.builtin-wordbook-row', 'technical [All]').find('.view-icon').click();

		settingsBody().find('.modal h2').should('have.text', 'technical [All]');
		settingsBody().find('.modal #dicWordList').should('contain.text', 'Accenture');
		settingsBody().find('.modal #languageSelect').should('be.disabled');
		settingsBody().find('.modal .wordbook-add-button').should('not.exist');
		settingsBody().find('.modal .wordbook-import-button').should('not.exist');
		settingsBody().find('.modal #dicWordList .delete-icon').should('not.exist');
		settingsBody().find('.modal .button-primary').should('not.exist');
	});

	it('After a delete, the focus is on the dictionary that took its place.', function() {
		const emptyDictionary = 'OOoUserDict1\nlang: <none>\ntype: positive\n---\n';
		cy.writeFile(userStore + '/alpha.dic', emptyDictionary);
		cy.writeFile(userStore + '/beta.dic', emptyDictionary);
		openDictionaries();
		let deletedIndex = -1;
		settingsBody().contains('#wordbookList .list-item-content__name', 'alpha [All]')
			.closest('li').invoke('index').then(function(index) {
				deletedIndex = index;
			});
		settingsBody().contains('#wordbookList .list-item-content__name', 'alpha [All]')
			.closest('li').find('.delete-icon').click();

		settingsBody().find('#wordbookList').should('not.contain.text', 'alpha [All]');
		settingsBody().should(function(body) {
			const doc = (body[0] || body).ownerDocument;
			const focused = doc.activeElement;
			const items = Array.from(doc.querySelectorAll('#wordbookList li'));
			expect(focused.classList.contains('delete-icon')).to.equal(true);
			expect(items.indexOf(focused.closest('li'))).to.equal(Math.min(deletedIndex, items.length - 1));
		});
	});

	it('The menu of a misspelled word opens the dictionaries in Options.', function() {
		ceHelper.type('zzquixotry');
		// The menu offers the dictionaries once the spelling check has flagged the word.
		cy.getFrameWindow().then(function(win) {
			return helper.processToIdle(win);
		});
		cy.cGet('.cursor-overlay .blinking-cursor').then(function(cursor) {
			const rect = cursor[0].getBoundingClientRect();
			cy.cGet('body').rightclick(rect.left - 20, rect.top + 5);
		});

		cy.cGet('#jsd-context-menu-dropdown-overlay .ui-combobox-entry')
			.contains('span', 'Edit Dictionaries...')
			.click();

		cy.cGet('.iframe-settings-wrap').should('be.visible');
		// As above, the section waits for the user's settings.
		settingsBody().find('#wordbook', { timeout: 30000 }).should('exist');
	});

	it('More Options of the Spellcheck group in the Review tab opens the dictionaries in Options.', function() {
		desktopHelper.switchUIToNotebookbar();
		desktopHelper.selectNotebookbarTab('Review');
		// A folded group shows its More Options button only in the popup of the group.
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
			cy.then(function() {
				const more = win.document.querySelector('#review-Spellcheck-more-button');
				if (!more || !more.checkVisibility())
					desktopHelper.openOverflowGroup('overflow-button-review-Spellcheck');
			});
		});
		cy.cGet('#review-Spellcheck-more-button').filter(':visible').click();

		cy.cGet('.iframe-settings-wrap').should('be.visible');
		settingsBody().find('#wordbook', { timeout: 30000 }).should('exist');
	});
});
