/* global describe it cy beforeEach require */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');
var aichatHelper = require('../../common/aichat_helper');

// The notice that comes before the first use of the AI Assistant. Its text, its buttons and each
// way to close it are covered by browser/mocha_tests/AIFirstUseNotice.test.ts. This spec covers
// what needs a real browser: real clicks and keys, and where the focus goes.
describe(['tagdesktop'], 'AI Assistant: the notice before the first use', { testIsolation: false }, function() {

	desktopHelper.shareDocumentAcrossTests('writer/help_dialog.odt', { notebookbar: true });

	beforeEach(function() {
		cy.getFrameWindow().then((win) => {
			this.win = win;
			aichatHelper.resetAIChat(win);
		});
		cy.getFrameWindow().then((win) => {
			aichatHelper.enableAIBeforeFirstUse(win, {});
			win.prefs.remove('aichat.turnedOff');
			// The AI Assistant tab is built from the AI configuration, which the helper sets
			// without a message from the server, so the tab is built again here.
			win.app.map.uiManager.notebookbar.impl.refreshIfChanged();
			helper.waitUntilLayoutingIsIdle(win);
		});
		desktopHelper.selectNotebookbarTab('AIAssistant');
	});

	// The AI Assistant button of the tab, found by the command it runs. The command is not a uno
	// command, so the button has no model id.
	function aiAssistantButton() {
		return cy.cGet('#AIAssistant-container .aichat > button.unobutton:visible');
	}

	it('a click on the AI Assistant button shows the notice with the focus on Continue', function() {
		aiAssistantButton().click();

		cy.cGet('#ai-first-use-notice-continue-button').should('have.focus');
		cy.cGet('#aichat-dock-wrapper.visible').should('not.exist');

		cy.cGet('#ai-first-use-notice-cancel-button').click();
		cy.cGet('#ai-first-use-notice-continue-button').should('not.exist');
		cy.cGet('#aichat-dock-wrapper.visible').should('not.exist');
	});

	it('from the keyboard, Escape closes the notice and gives the focus back to the AI Assistant button', function() {
		aiAssistantButton().focus();
		aiAssistantButton().should('have.focus');
		cy.realPress('Enter');
		cy.cGet('#ai-first-use-notice-continue-button').should('have.focus');

		cy.realPress('Escape');

		cy.cGet('#ai-first-use-notice-continue-button').should('not.exist');
		aiAssistantButton().should('have.focus');
		cy.cGet('#aichat-dock-wrapper.visible').should('not.exist');
	});

	it('Enter on the notice opens the AI Assistant with the focus in its input', function() {
		aiAssistantButton().click();
		cy.cGet('#ai-first-use-notice-continue-button').should('have.focus');

		cy.realPress('Enter');

		cy.cGet('#ai-first-use-notice-continue-button').should('not.exist');
		cy.cGet('#aichat-dock-wrapper.visible').should('exist');
		cy.cGet('#aichat-input.ui-textarea').should('have.focus');
	});

	it('Turn Off AI Assistant is on screen at the end of the tab, and Turn On brings the tab back', function() {
		cy.cGet('#AIAssistant-container .aiassistantoff > button.unobutton').should('be.visible').click();
		cy.cGet('#AIAssistant-container .aichat').should('not.exist');

		cy.cGet('#AIAssistant-container .aiassistanton > button.unobutton').should('be.visible').click();
		cy.cGet('#AIAssistant-container .aiassistantoff > button.unobutton').should('be.visible');
		aiAssistantButton().should('exist');
	});
});
