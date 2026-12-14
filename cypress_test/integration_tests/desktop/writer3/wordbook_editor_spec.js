/* global describe it cy beforeEach require Cypress */

const helper = require('../../common/helper');

describe(['tagdesktop'], 'Editing the custom dictionaries.', function() {

	// The dev WOPI server keeps a preset store only for a test that asks for one with
	// an explicit userid. Where it files an upload away mirrors userPresetDir() in
	// test/TestWopiFileServer.hpp.
	const userId = 'wordbook-editor';
	const userQuery = 'userid=' + userId;
	const storedWordbook = Cypress.env('PRESETS_ROOT') + '/user/u-' + userId + '/travel.dic';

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
});
