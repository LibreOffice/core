/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');
var findHelper = require('../../common/find_helper');

describe(['tagdesktop', 'tagnextcloud', 'tagproxy'], 'Replace Dialog Tests', { testIsolation: false }, function() {

    // A search starts from the caret, and the tests below read which instance
    // it lands on, so each one starts from the top of the document.
    desktopHelper.shareDocumentAcrossTests('writer/find_replace.odt', {
        caretToDocumentStart: true,
    });

    beforeEach(function() {
        cy.getFrameWindow().then(function(win) {
            this.win = win;
        });
    });

    it('Ctrl H should open search dialog with replace tab active', function() {
        helper.typeIntoDocument('{ctrl}h');
        findHelper.waitForFindReplaceDialog(this.win);

        // Verify that the replace tab is active
        cy.cGet('#replace_tab_btn').should('have.class', 'checked');
        // Verify that the replace input field is visible
        cy.cGet('#FindReplaceDialog.jsdialog input#replaceterm-input-dialog').should('be.visible');
        // Verify that the focus is on find input field
        cy.cGet('#FindReplaceDialog.jsdialog input#searchterm-input-dialog').should('be.focused');
    });

    it('Replace button should open search dialog with replace tab active', function() {
        cy.viewport(1920,1080);
        // Click the Replace button from the notebookbar
        cy.cGet('#Home-container [id^="home-search-dialog"] button:visible').click();
        findHelper.waitForFindReplaceDialog(this.win);

        // Verify that the replace tab is active
        cy.cGet('#replace_tab_btn').should('have.class', 'checked');
        // Verify that the replace input field is visible
        cy.cGet('#FindReplaceDialog.jsdialog input#replaceterm-input-dialog').should('be.visible');
        // Verify that the focus is on find input field
        cy.cGet('#FindReplaceDialog.jsdialog input#searchterm-input-dialog').should('be.focused');
    });

    it('Enter key in search field triggers search', function() {
        helper.setDummyClipboardForCopy();
        helper.typeIntoDocument('{ctrl}h');
        findHelper.waitForFindReplaceDialog(this.win);

        // Core keeps the search term for the session, so a reopened dialog can
        // arrive with the term of an earlier search in the field.
        cy.cGet('#searchterm-input-dialog').type('{selectall}{backspace}test').realPress('Enter');
        // The selection handles are in the page even without a selection, so wait for the
        // search itself before copying what it selected.
        helper.processToIdle(this.win);

        // Verify text was found and selected
        helper.textSelectionShouldExist();
        helper.copy();
        helper.expectTextForClipboard('test');
    });

    it('Shift plus Enter in search field triggers backward search', function() {
        helper.setDummyClipboardForCopy();
        helper.typeIntoDocument('{ctrl}h');
        findHelper.waitForFindReplaceDialog(this.win);

        // Go to first instance - Not Bold text
        cy.cGet('#searchterm-input-dialog').type('{selectall}{backspace}test');
        cy.realPress('Enter');
        helper.processToIdle(this.win);
        helper.textSelectionShouldExist();
        cy.cGet('#copy-paste-container p b').should('not.exist');

        // Search forward again to get to second instance - Bold text
        cy.cGet('#searchterm-input-dialog').focus();
        cy.realPress('Enter');
        helper.processToIdle(this.win);
        helper.copy();
        cy.cGet('#copy-paste-container p b').should('exist'); 

        // Now search backward with Shift+Enter - Not Bold text
        cy.cGet('#searchterm-input-dialog').focus();
        cy.realPress('Enter', {shiftKey: true});
        helper.processToIdle(this.win);
        helper.copy();
        cy.cGet('#copy-paste-container p b').should('not.exist');
    });

    it('Enter key in replace field triggers replace', function() {
        helper.setDummyClipboardForCopy();

        //First make sure that we do not have 'replaced' text in current document
        helper.selectAllText();
        helper.copy();
        cy.cGet('#copy-paste-container').should('not.contain.text', 'replaced');

        // Collapse the selection, so a replace is possible.
        helper.typeIntoDocument('{ctrl}{home}');

        helper.typeIntoDocument('{ctrl}h');
        findHelper.waitForFindReplaceDialog(this.win);

        // Search for text first
        cy.cGet('#searchterm-input-dialog').type('{selectall}{backspace}test').realPress('Enter');
        helper.textSelectionShouldExist();

        // Type replacement and press Enter
        cy.cGet('#replaceterm-input-dialog').type('{selectall}{backspace}replaced').realPress('Enter');

        // The replace triggers a jsdialog update and when the browser-side
        // processes the update the dialog gets rebuilt, and
        // .ui-dialog-titlebar-close temporarily disappears, so wait for the
        // replace operation round-trip and dialog rebuild to complete before
        // closing the dialog.
        helper.processToIdle(this.win);

        findHelper.closeFindDialog();

        // Select all text to verify replacement happened
        helper.selectAllText();
        helper.copy();

        // The clipboard should contain "replaced" somewhere
        cy.cGet('#copy-paste-container').should('contain.text', 'replaced');
    });

    it('Enter key on checkbox toggles it', function() {

        helper.typeIntoDocument('{ctrl}h');
        findHelper.waitForFindReplaceDialog(this.win);

        // Get initial state
        cy.cGet('#matchcase-input').should('not.be.checked');

        // Focus and press Enter
        cy.cGet('#matchcase-input').focus();
        cy.realPress('Enter');

        // Verify it's now checked
        cy.cGet('#matchcase-input').should('be.checked');

        // Press Enter again
        cy.realPress('Enter');

        // Verify it's unchecked
        cy.cGet('#matchcase-input').should('not.be.checked');
    });

    it('Find Next stays in place when the search reaches the end of the document', function() {
        helper.typeIntoDocument('{ctrl}h');
        findHelper.waitForFindReplaceDialog(this.win);

        // The document has one instance of the word, so the first Find Next selects it without a
        // message.
        findHelper.typeIntoSearchField('functionality');
        findHelper.findNext(this.win);
        helper.textSelectionShouldExist();
        cy.cGet('#FindReplaceDialog #searchlabel').should('not.be.visible');

        cy.cGet('#search-button').then(function(button) {
            const top = button[0].getBoundingClientRect().top;

            // The second Find Next wraps around the document and shows a message about it.
            findHelper.findNext(this.win);
            cy.cGet('#FindReplaceDialog #searchlabel').should('be.visible').and('not.be.empty');

            cy.cGet('#search-button').should(function(button) {
                expect(button[0].getBoundingClientRect().top).to.equal(top);
            });
        }.bind(this));
    });

    it('Typing a capital does not complete to a lowercase earlier search', function() {
        helper.typeIntoDocument('{ctrl}h');
        findHelper.waitForFindReplaceDialog(this.win);
        cy.cGet('#searchterm-input-dialog').type('{selectall}{backspace}test').realPress('Enter');
        helper.processToIdle(this.win);
        findHelper.closeFindDialog();

        // The reopened dialog offers the earlier search as a completion.
        helper.typeIntoDocument('{ctrl}h');
        findHelper.waitForFindReplaceDialog(this.win);
        cy.cGet('#searchterm-input-dialog').type('{selectall}{backspace}T');
        cy.cGet('#searchterm-input-dialog').should('have.prop', 'value', 'T');

        cy.cGet('#searchterm-input-dialog').type('{selectall}{backspace}t');
        cy.cGet('#searchterm-input-dialog')
            .should('have.prop', 'value', 'test')
            .should('have.prop', 'selectionStart', 1)
            .should('have.prop', 'selectionEnd', 4);
    });
});
