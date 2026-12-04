/* global describe it cy before expect require Cypress */

const helper = require('../../common/helper');

describe(['tagdesktop'], 'Animation Options button under forced colours', { testIsolation: false }, function () {
	let win;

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
		// publishIconURL switches --icon-url to the dark line-work mask once the probe loads.
		cy.cGet('#more_properties-button img').should(function ($img) {
			expect($img[0].style.getPropertyValue('--icon-url')).to.contain('dark/lc_configuredialog.svg');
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

	function assertOptionsIconColor(expectedColor) {
		const icon = win.document.querySelector('#more_properties-button img');
		expect(icon, 'more_properties-button has an icon').to.not.be.null;
		expect(icon.classList.contains('icon-maskable'), 'more_properties icon is maskable').to.be.true;
		expect(icon.style.getPropertyValue('--icon-url'), 'more_properties icon uses dark line-work SVG mask').to.contain('dark/lc_configuredialog.svg');

		const style = win.getComputedStyle(icon);
		const mask = style.maskImage || style.webkitMaskImage;
		expect(mask, 'more_properties icon is drawn as a mask').to.not.equal('none');
		expect(style.backgroundColor, 'more_properties icon uses ' + expectedColor).to.equal(systemColor(expectedColor));
		expect(style.opacity, 'more_properties icon stays full opacity').to.equal('1');
		expect(style.filter, 'more_properties icon is not dimmed by grayscale').to.equal('none');

		const box = icon.getBoundingClientRect();
		expect(box.width, 'more_properties icon keeps its width').to.be.greaterThan(0);
		expect(box.width, 'more_properties icon does not stretch horizontally').to.be.at.most(24);
		expect(box.height, 'more_properties icon keeps its height').to.be.greaterThan(0);
		expect(box.height, 'more_properties icon does not stretch vertically').to.be.at.most(24);
	}

	it('disabled Options button paints its icon in GrayText instead of dimmed grey', function () {
		cy.then(function () {
			const button = win.document.getElementById('more_properties-button');
			expect(button.disabled, 'more_properties-button is disabled').to.be.true;
			assertOptionsIconColor('GrayText');
		});
	});

	it('enabled Options button paints its icon in ButtonText', function () {
		cy.cGet('#custom_animation_list_1').click();
		cy.cGet('#more_properties-button').should('not.be.disabled');

		cy.then(function () {
			assertOptionsIconColor('ButtonText');
		});
	});
});
