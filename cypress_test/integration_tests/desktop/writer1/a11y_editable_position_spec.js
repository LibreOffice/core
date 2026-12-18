/* global describe expect it cy before require */

const helper = require('../../common/helper');

describe(['tagdesktop'], 'Writer editable for the reader', { testIsolation: false }, function () {
	let win;

	before(function () {
		helper.setupAndLoadDocument('writer/a11y_editable_position.fodt', false, false, undefined, 'vector=false');

		cy.getFrameWindow().then(function (frameWindow) {
			win = frameWindow;
		});

		cy.then(function () {
			win.app.map.setAccessibilityState(true);
			return helper.processToIdle(win);
		});

		helper.typeIntoDocument('{ctrl}{home}');
		// into the second paragraph, after its line break
		helper.typeIntoDocument('{downarrow}' + '{rightarrow}'.repeat(10));
		cy.then(function () {
			return helper.processToIdle(win);
		});
	});

	it('the caret of the editable is at the caret of the document', function () {
		cy.cGet('.cursor-overlay .blinking-cursor').should('be.visible');
		cy.cGet('#clipboard-area').should(function ($area) {
			const doc = $area[0].ownerDocument;
			const caret = doc.querySelector('.cursor-overlay .blinking-cursor')
				.getBoundingClientRect();
			const selection = doc.getSelection();
			expect(selection.rangeCount, 'the editable has a caret').to.equal(1);
			const editableCaret = selection.getRangeAt(0).getBoundingClientRect();
			expect(editableCaret.top - $area[0].getBoundingClientRect().top,
				'the editable caret below its first line').to.be.above(5);
			// Cypress moves the editable 10px off the caret
			expect(editableCaret.bottom, 'the editable caret bottom')
				.to.be.within(caret.bottom - 1, caret.bottom + 11);
			expect(editableCaret.left, 'the editable caret left')
				.to.be.within(caret.left - 1, caret.left + 11);
		});
	});

	it('the caret of the editable is as high as the one of the document', function () {
		cy.cGet('#clipboard-area').should(function ($area) {
			const area = $area[0];
			const doc = area.ownerDocument;
			const caret = doc.querySelector('.cursor-overlay .blinking-cursor')
				.getBoundingClientRect();
			const editableCaret = doc.getSelection().getRangeAt(0).getBoundingClientRect();
			expect(editableCaret.height, 'the editable caret height')
				.to.be.within(caret.height - 1, caret.height + 1);
			// a changed font size is a text attribute change, which a reader announces
			expect(win.getComputedStyle(area).fontSize, 'the editable font size')
				.to.equal(win.getComputedStyle(area.parentNode).fontSize);
		});
	});

	it('the paragraph after the caret starts below the text of the editable', function () {
		helper.typeIntoDocument('{ctrl}{home}');
		cy.then(function () {
			return helper.processToIdle(win);
		});
		cy.cGet('#a11y-context-after > span').first().should(function ($span) {
			const doc = $span[0].ownerDocument;
			const range = doc.createRange();
			range.selectNodeContents(doc.getElementById('clipboard-area'));
			expect($span[0].getBoundingClientRect().top, 'the paragraph top')
				.to.be.at.least(range.getBoundingClientRect().bottom - 1);
		});
	});

	it('a paragraph further down is where the caret goes there', function () {
		let paragraphTop;
		helper.typeIntoDocument('{ctrl}{home}');
		cy.then(function () {
			return helper.processToIdle(win);
		});
		cy.cGet('#a11y-context-after > span').eq(1).should(function ($span) {
			expect($span.text(), 'the second paragraph after the caret')
				.to.match(/^Third paragraph/);
			paragraphTop = $span[0].getBoundingClientRect().top;
		});

		helper.typeIntoDocument('{ctrl}{end}');
		cy.cGet('.cursor-overlay .blinking-cursor').should(function ($caret) {
			expect($caret[0].getBoundingClientRect().top, 'the caret top in that paragraph')
				.to.be.within(paragraphTop - 2, paragraphTop + 2);
		});
	});

	it('the editable takes no mouse events by default', function () {
		cy.then(function () {
			return helper.processToIdle(win);
		});
		cy.cGet('#clipboard-area').should('not.have.class', 'hit-testable');
		cy.cGet('#clipboard-area').then(function ($area) {
			const area = $area[0];
			const box = area.getBoundingClientRect();
			// the middle of the editable's 1px box
			const x = box.left + box.width / 2;
			const y = box.top + box.height / 2;
			expect(area.contains(area.ownerDocument.elementFromPoint(x, y)),
				'the editable under its pixel').to.equal(false);
			const mouseControl = win.app.sectionContainer.getSectionWithName('mouse-control');
			cy.spy(mouseControl, 'onMouseLeave').as('onMouseLeave');
			cy.cGet('body').realMouseMove(x + 30, y + 30);
			cy.cGet('body').realMouseMove(x, y);
			cy.get('@onMouseLeave').should('not.have.been.called');
			cy.cGet('body').realMouseMove(x + 30, y + 30);
		});
	});

	it('forced, the editable takes the mouse on its 1px box only', function () {
		cy.then(function () {
			win.L.A11yTextInput.forceHitTestable(true);
		});
		cy.cGet('#clipboard-area').should('have.class', 'hit-testable');
		cy.cGet('#clipboard-area').then(function ($area) {
			const area = $area[0];
			const doc = area.ownerDocument;
			const box = area.getBoundingClientRect();
			const x = box.left + box.width / 2;
			const y = box.top + box.height / 2;
			expect(area.contains(doc.elementFromPoint(x, y)), 'the editable under its pixel')
				.to.equal(true);
			expect(box.width, 'the box width on screen').to.be.within(0.9, 1.1);
			expect(box.height, 'the box height on screen').to.be.within(0.9, 1.1);
			const range = doc.createRange();
			range.selectNodeContents(area);
			const overText = Array.from(range.getClientRects()).some(function (line) {
				return x + 10 >= line.left && x + 10 < line.right
					&& y + 5 >= line.top && y + 5 < line.bottom;
			});
			expect(overText, 'the text running past the box beside the pixel').to.equal(true);
			expect(area.contains(doc.elementFromPoint(x + 10, y + 5)),
				'the editable beside its pixel').to.equal(false);
			const mouseControl = win.app.sectionContainer.getSectionWithName('mouse-control');
			cy.spy(mouseControl, 'onMouseLeave').as('onMouseLeave');
			cy.cGet('body').realMouseMove(x + 30, y + 30);
			cy.cGet('body').realMouseMove(x + 10, y + 5);
			cy.get('@onMouseLeave').should('not.have.been.called');
			// the pixel itself takes the mouse from the document
			cy.cGet('body').realMouseMove(x, y);
			cy.get('@onMouseLeave').should('have.been.called');
			cy.cGet('body').realMouseMove(x + 30, y + 30);
		});

		// the debugging box would cover the document
		cy.then(function () {
			win.app.map._textInput.debug(true);
		});
		cy.cGet('#clipboard-area').should('not.have.class', 'hit-testable');
		cy.then(function () {
			win.app.map._textInput.debug(false);
		});
		cy.cGet('#clipboard-area').should('have.class', 'hit-testable');
		cy.cGet('#clipboard-area').should(function ($area) {
			const area = $area[0];
			expect(win.getComputedStyle(area).borderTopWidth, 'the debugging border')
				.to.equal('0px');
			const box = area.getBoundingClientRect();
			expect(area.contains(area.ownerDocument.elementFromPoint(box.left + box.width / 2,
				box.top + box.height / 2)), 'the editable under its pixel').to.equal(true);
		});

		// the editable made anew
		cy.then(function () {
			win.app.map.setAccessibilityState(false);
			win.app.map.setAccessibilityState(true);
			return helper.processToIdle(win);
		});
		cy.cGet('#clipboard-area').should('have.class', 'hit-testable');

		cy.then(function () {
			win.L.A11yTextInput.forceHitTestable(false);
		});
		cy.cGet('#clipboard-area').should('not.have.class', 'hit-testable');
	});

	it('in Firefox on Linux, the editable is hit-testable unforced', function () {
		const browser = win.L.Browser;
		const flags = ['gecko', 'win', 'mac', 'android'];
		const saved = {};
		const update = function () {
			win.app.map._textInput._updateHitTestable();
		};
		cy.then(function () {
			win.L.A11yTextInput.forceHitTestable(false); // whatever the test before left
			for (const flag of flags)
				saved[flag] = browser[flag];
			browser.gecko = true;
			browser.win = browser.mac = browser.android = false;
			update();
		});
		cy.cGet('#clipboard-area').should('have.class', 'hit-testable');
		cy.then(function () {
			browser.win = true;
			update();
		});
		cy.cGet('#clipboard-area').should('not.have.class', 'hit-testable');
		cy.then(function () {
			for (const flag of flags)
				browser[flag] = saved[flag];
			update();
		});
		cy.cGet('#clipboard-area').should('not.have.class', 'hit-testable');
	});
});
