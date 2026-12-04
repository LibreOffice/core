/* global describe it cy before expect require Cypress */

const helper = require('../../common/helper');

describe(['tagdesktop'], 'Animation sidebar icons under forced colours', { testIsolation: false }, function () {
	let win;
	const buttonIds = ['add_effect-button', 'remove_effect-button', 'move_up-button', 'move_down-button'];

	before(function () {
		cy.viewport(1920, 1080);
		helper.setupAndLoadDocument('impress/motion_path_edit.fodp', false, false, undefined, 'vector=false');

		cy.getFrameWindow().then(function (frameWindow) {
			win = frameWindow;
			win.app.map.sendUnoCommand('.uno:SidebarDeck.SdCustomAnimationDeck');
		});

		cy.cGet('#SdCustomAnimationDeck').should('be.visible');
		cy.cGet('#custom_animation_list .ui-treeview-entry').should('have.length', 3);
		cy.then(function () {
			return helper.processToIdle(win);
		});

		cy.then(function () {
			return Cypress.automation('remote:debugger:protocol', {
				command: 'Emulation.setEmulatedMedia',
				params: { features: [{ name: 'forced-colors', value: 'active' }] }
			});
		});
		cy.then(function () {
			expect(win.matchMedia('(forced-colors: active)').matches).to.be.true;
		});
	});

	function systemColor(name) {
		const probe = win.document.createElement('span');
		probe.style.color = name;
		win.document.body.appendChild(probe);
		const value = win.getComputedStyle(probe).color;
		probe.remove();
		return value;
	}

	function assertMaskedIconColor(buttonId, expectedColor) {
		const icon = win.document.querySelector('#' + buttonId + ' img');
		expect(icon, buttonId + ' has an icon').to.not.be.null;
		expect(icon.classList.contains('icon-maskable'), buttonId + ' icon is maskable').to.be.true;
		expect(icon.style.getPropertyValue('--icon-url'), buttonId + ' published its SVG URL').to.contain('.svg');

		const style = win.getComputedStyle(icon);
		const mask = style.maskImage || style.webkitMaskImage;
		expect(mask, buttonId + ' icon is drawn as a mask').to.not.equal('none');
		expect(style.backgroundColor, buttonId + ' icon uses ' + expectedColor).to.equal(systemColor(expectedColor));
		expect(style.opacity, buttonId + ' icon stays full opacity').to.equal('1');

		const box = icon.getBoundingClientRect();
		expect(box.width, buttonId + ' icon keeps its width').to.be.greaterThan(0);
		expect(box.width, buttonId + ' icon does not stretch horizontally').to.be.at.most(24);
		expect(box.height, buttonId + ' icon keeps its height').to.be.greaterThan(0);
		expect(box.height, buttonId + ' icon does not stretch vertically').to.be.at.most(24);
	}

	it('disabled animation buttons paint their icons in GrayText instead of black', function () {
		cy.then(function () {
			buttonIds.forEach(function (id) {
				const button = win.document.getElementById(id);
				expect(button.disabled, id + ' is disabled').to.be.true;
				assertMaskedIconColor(id, 'GrayText');
			});
		});
	});

	it('enabled animation buttons paint their icons in ButtonText', function () {
		cy.cGet('#custom_animation_list_1').click();
		cy.cGet('#remove_effect-button').should('not.be.disabled');
		cy.cGet('#move_up-button').should('not.be.disabled');
		cy.cGet('#move_down-button').should('not.be.disabled');

		cy.then(function () {
			['remove_effect-button', 'move_up-button', 'move_down-button'].forEach(function (id) {
				assertMaskedIconColor(id, 'ButtonText');
			});
		});
	});

	it('notebookbar masked icons keep their 24px size instead of shrinking to 16px', function () {
		cy.then(function () {
			const visibleNotebookbarIcons = Array.from(
				win.document.querySelectorAll('.ui-tabs-content .unotoolbutton.has-label:not(.has-colorpicker) .unobutton > img.icon-maskable')
			).filter(function (icon) {
				const rect = icon.getBoundingClientRect();
				return rect.width > 0 && rect.height > 0;
			});
			expect(visibleNotebookbarIcons.length, 'notebookbar has visible maskable icons').to.be.greaterThan(0);

			visibleNotebookbarIcons.forEach(function (icon, i) {
				const box = icon.getBoundingClientRect();
				expect(box.width, 'notebookbar icon ' + i + ' is not shrunk to 16px').to.be.greaterThan(16);
				expect(box.height, 'notebookbar icon ' + i + ' keeps its height').to.be.greaterThan(16);
			});
		});
	});
});
