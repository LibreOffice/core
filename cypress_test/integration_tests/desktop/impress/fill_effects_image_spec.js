/* global describe it cy beforeEach expect require */

var helper = require('../../common/helper');

describe(['tagdesktop'], 'Slide background image from a file', function() {
	beforeEach(function() {
		helper.setupAndLoadDocument('impress/help_dialog.odp', false, false, undefined, 'vector=false');

		cy.getFrameWindow().then((win) => {
			this.win = win;
		});
		cy.then(() => {
			return helper.processToIdle(this.win);
		});

		cy.then(() => {
			this.win.app.map.sendUnoCommand('.uno:PageSetup');
		});
		cy.cGet('button#RID_SVXPAGE_AREA.ui-tab').should('be.visible');
		cy.then(() => {
			return helper.processToIdle(this.win);
		});
		cy.cGet('button#RID_SVXPAGE_AREA.ui-tab').click();
		cy.cGet('button#RID_SVXPAGE_AREA.ui-tab').should('have.attr', 'aria-selected', 'true');
		cy.then(() => {
			return helper.processToIdle(this.win);
		});
		cy.cGet('#moreeffects-button').should('be.visible').click();
		cy.then(() => {
			return helper.processToIdle(this.win);
		});
		cy.cGet('button.ui-tab[aria-controls="bitmap"]').should('be.visible').click();
		cy.cGet('button.ui-tab[aria-controls="bitmap"]').should('have.attr', 'aria-selected', 'true');
		cy.then(() => {
			return helper.processToIdle(this.win);
		});
	});

	function addImage(win, name) {
		// No native file dialog can open under cypress; attachFile below stands in for it.
		cy.then(function() {
			win.document.getElementById('filepicker').click = function() {};
		});
		cy.cGet('#BTN_IMPORT-button').should('have.text', 'Add Image').click();

		cy.cGet('#filepicker[type=file]').should('have.attr', 'accept').and('include', '.png');
		cy.cGet('#filepicker[type=file]').attachFile('/desktop/writer/image_to_insert.png');
		helper.processToIdle(win);

		cy.cGet('#NameDialog #name_entry-input').should('have.value', 'image_to_insert');
		if (name)
			cy.cGet('#NameDialog #name_entry-input').type('{selectall}{backspace}' + name);
		cy.cGet('#NameDialog #ok-button').click();
		cy.cGet('#NameDialog').should('not.exist');
		helper.processToIdle(win);
	}

	it('Add Image puts the selected file in the grid and selects it', function() {
		var countBefore = 0;
		cy.cGet('#image_iconview .ui-iconview-entry').should(function($entries) {
			countBefore = $entries.length;
			expect(countBefore).to.be.greaterThan(0);
		});

		addImage(this.win);

		cy.cGet('#image_iconview .ui-iconview-entry').should(function($entries) {
			expect($entries.length).to.equal(countBefore + 1);
			expect($entries.last()).to.have.class('selected');
		});
	});

	it('The right-click menu renames and deletes an image', function() {
		addImage(this.win);
		var countWithImage = 0;
		cy.cGet('#image_iconview .ui-iconview-entry').should(function($entries) {
			countWithImage = $entries.length;
		});

		cy.cGet('#image_iconview .ui-iconview-entry').last().rightclick();
		cy.cGet('#__MENU___rename img.ui-treeview-icon')
			.should('have.attr', 'src')
			.and('contain', 'lc_rename.svg');
		cy.cGet('#__MENU__ img.ui-treeview-icon').should(function($icons) {
			expect($icons).to.have.length(2);
			expect($icons[0].getBoundingClientRect().width).to.equal($icons[1].getBoundingClientRect().width);
			expect($icons[0].getBoundingClientRect().height).to.equal($icons[1].getBoundingClientRect().height);
			// The box of an icon of the document's context menu, with its border.
			expect($icons[0].getBoundingClientRect().width).to.equal(30);
			expect($icons[0].getBoundingClientRect().height).to.equal(26);
		});
		cy.cGet('#__MENU___delete img.ui-treeview-icon')
			.should('have.attr', 'src')
			.and('contain', 'lc_delete.svg');
		cy.cGet('#__MENU___rename').should('be.visible').and('not.have.class', 'disabled').click();
		cy.cGet('#NameDialog #name_entry-input').should('have.value', 'image_to_insert');
		// The name field is as wide as the dialog row that holds it.
		cy.cGet('#NameDialog #name_entry-input').should(function($input) {
			var rowWidth = $input.closest('#box1')[0].getBoundingClientRect().width;
			expect($input[0].getBoundingClientRect().width).to.be.closeTo(rowWidth, 1);
		});
		cy.cGet('#NameDialog #name_entry-input').type('{selectall}{backspace}renamed_image');
		cy.cGet('#NameDialog #ok-button').click();
		cy.cGet('#NameDialog').should('not.exist');
		helper.processToIdle(this.win);
		cy.cGet('#image_iconview .ui-iconview-entry').last()
			.find('[data-cooltip="renamed_image"]').should('exist');

		cy.cGet('#image_iconview .ui-iconview-entry').last().rightclick();
		cy.cGet('#__MENU___delete').should('be.visible').click();
		cy.cGet('#AskDelBitmapDialog #yes-button').click();
		helper.processToIdle(this.win);
		cy.cGet('#image_iconview .ui-iconview-entry').should(function($entries) {
			expect($entries.length).to.equal(countWithImage - 1);
		});

	});

	it('After a delete the image the dialog opened with is selected', function() {
		var openedWith = '';
		cy.cGet('#image_iconview .ui-iconview-entry.selected [data-cooltip]').should(function($image) {
			openedWith = $image.attr('data-cooltip');
			expect(openedWith).to.not.be.empty;
		});
		addImage(this.win, 'first_image');
		addImage(this.win, 'second_image');

		cy.cGet('#image_iconview .ui-iconview-entry').eq(-2)
			.find('[data-cooltip="first_image"]').should('exist');
		cy.cGet('#image_iconview .ui-iconview-entry').eq(-2).rightclick();
		cy.cGet('#__MENU___delete').should('be.visible').click();
		cy.cGet('#AskDelBitmapDialog #yes-button').click();
		helper.processToIdle(this.win);
		cy.cGet('#image_iconview [data-cooltip="first_image"]').should('not.exist');
		cy.cGet('#image_iconview .ui-iconview-entry.selected [data-cooltip]').should(function($image) {
			expect($image.attr('data-cooltip')).to.equal(openedWith);
		});
	});

	it('A name that is already in the grid is refused and asked for again', function() {
		addImage(this.win, 'first_image');
		addImage(this.win, 'second_image');

		cy.cGet('#image_iconview .ui-iconview-entry').last().rightclick();
		cy.cGet('#__MENU___rename').should('be.visible').click();
		cy.cGet('#NameDialog #name_entry-input').type('{selectall}{backspace}first_image');
		cy.cGet('#NameDialog #ok-button').should('be.enabled').click();
		cy.cGet('#DuplicateNameDialog #ok-button').should('be.visible').click();
		cy.cGet('#DuplicateNameDialog').should('not.exist');
		helper.processToIdle(this.win);

		// The name dialog comes back with the refused name.
		cy.cGet('#NameDialog #name_entry-input').should('have.value', 'first_image');
		cy.cGet('#NameDialog #name_entry-input').type('{selectall}{backspace}third_image');
		cy.cGet('#NameDialog #ok-button').should('be.enabled').click();
		cy.cGet('#NameDialog').should('not.exist');
		helper.processToIdle(this.win);
		cy.cGet('#image_iconview .ui-iconview-entry').last()
			.find('[data-cooltip="third_image"]').should('exist');
	});

	it('The arrow keys move in the right-click menu and Enter chooses', function() {
		addImage(this.win);
		cy.cGet('#image_iconview .ui-iconview-entry').last().rightclick();
		cy.cGet('#__MENU___rename').should('be.visible').and('have.focus');

		cy.cGet('#__MENU___rename').type('{downarrow}');
		cy.cGet('#__MENU___delete').should('have.focus');
		helper.processToIdle(this.win);
		cy.cGet('#AskDelBitmapDialog').should('not.exist');
		cy.cGet('#__MENU__').should('be.visible');

		cy.cGet('#__MENU___delete').type('{enter}');
		cy.cGet('#AskDelBitmapDialog #no-button').should('be.visible').click();
		cy.cGet('#AskDelBitmapDialog').should('not.exist');
	});

	it('The preview of the main dialog names the image by its new name after a rename', function() {
		addImage(this.win, 'first_image');
		cy.cGet('#FillEffectsDialog #ok-button').click();
		cy.cGet('#FillEffectsDialog').should('not.exist');
		cy.cGet('#previewcaption').should('have.text', 'Image: first_image');

		cy.cGet('#moreeffects-button').click();
		cy.cGet('button.ui-tab[aria-controls="bitmap"]').should('be.visible').click();
		helper.processToIdle(this.win);
		cy.cGet('#image_iconview .ui-iconview-entry').last().rightclick();
		cy.cGet('#__MENU___rename').should('be.visible').click();
		cy.cGet('#NameDialog #name_entry-input').type('{selectall}{backspace}second_image');
		cy.cGet('#NameDialog #ok-button').should('be.enabled').click();
		cy.cGet('#NameDialog').should('not.exist');
		helper.processToIdle(this.win);

		cy.cGet('#FillEffectsDialog #cancel-button').click();
		cy.cGet('#FillEffectsDialog').should('not.exist');
		cy.cGet('#previewcaption').should('have.text', 'Image: second_image');
	});

	it('The images that come with the program cannot be renamed or deleted', function() {
		cy.cGet('#image_iconview .ui-iconview-entry').first().rightclick();
		cy.cGet('#__MENU___rename').should('be.visible').and('have.class', 'disabled')
			.and('have.attr', 'aria-disabled', 'true');
		cy.cGet('#__MENU___delete').should('be.visible').and('have.class', 'disabled')
			.and('have.attr', 'aria-disabled', 'true');
	});

	it('The right-click menu closes when its dialog closes', function() {
		addImage(this.win);
		cy.cGet('#image_iconview .ui-iconview-entry').last().rightclick();
		cy.cGet('#__MENU___delete').should('be.visible');
		// The menu covers the dialog, so the test presses the Cancel button of the dialog directly.
		cy.cGet('#image_iconview').then(function($view) {
			$view[0].closest('.jsdialog-window').querySelector('#cancel-button').click();
		});
		cy.cGet('#image_iconview').should('not.exist');
		cy.cGet('#__MENU__').should('not.exist');
	});
});
