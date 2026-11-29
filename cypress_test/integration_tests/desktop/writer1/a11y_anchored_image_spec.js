/* global describe expect it cy before require */

const helper = require('../../common/helper');
const a11yHelper = require('../../common/a11y_helper');

describe(['tagdesktop'], 'Writer images anchored to the text, for the reader', { testIsolation: false }, function () {
	let win;

	function processToIdle() {
		cy.then(function () {
			return helper.processToIdle(win);
		});
	}

	// how many anchored images stand before the caret, at its offset
	function expectCaret(offset, imagesBefore) {
		cy.cGet('#clipboard-area').should(function () {
			const input = win.app.map._textInput;
			expect(input._getSelectionStart(), 'the caret offset').to.equal(offset);
			const caret = win.getSelection().getRangeAt(0);
			const before = input._getAnchoredImagesAt(offset).filter(function (image) {
				return caret.comparePoint(image, 0) < 0;
			});
			expect(before.length, 'the images before the caret').to.equal(imagesBefore);
		});
	}

	// at the end of the text before an image, where the browser reports the caret move
	function expectCaretInText(textBefore) {
		cy.cGet('#clipboard-area').should(function () {
			const caret = win.getSelection().getRangeAt(0);
			expect(caret.startContainer.nodeType, 'the caret node').to.equal(win.Node.TEXT_NODE);
			expect(caret.startContainer.data.slice(0, caret.startOffset), 'the text before the caret')
				.to.equal(textBefore);
		});
	}

	before(function () {
		helper.setupAndLoadDocument('writer/a11y_anchored_image.fodt', false, false, undefined,
			'vector=false');

		cy.getFrameWindow().then(function (frameWindow) {
			win = frameWindow;
		});

		cy.then(function () {
			win.app.map.setAccessibilityState(true);
			return helper.processToIdle(win);
		});

		// a modifier stays down for the rest of a typing
		helper.typeIntoDocument('{ctrl}{home}');
		helper.typeIntoDocument('{downarrow}');
		processToIdle();
	});

	it('an image anchored to a character is read at its anchor, taking no character', function () {
		cy.cGet('#clipboard-area [role="img"]').should(function ($images) {
			expect($images, 'the images').to.have.length(1);
			expect($images.attr('aria-label'), 'the name').to.equal('A blue square');
			expect($images.attr('aria-description'), 'the description')
				.to.equal('A small square filled with blue');
			expect($images.text(), 'its text').to.equal('');
			// a reader takes an image lacking a height or a width to be off the line
			const box = $images[0].getBoundingClientRect();
			expect(box.height, 'its height').to.be.above(0);
			expect(box.width, 'its width').to.be.above(0);
		});
		cy.then(function () {
			const input = win.app.map._textInput;
			expect(input.getPlainTextContent(), 'the editable text').to.equal('Tied here.');
			expect(input._getAnchoredImagesAt(5), 'the image at its anchor').to.have.length(1);
			return a11yHelper.getAXNodesWithin('#clipboard-area').then(function (nodes) {
				const images = nodes.filter(function (node) {
					return !node.ignored && (node.role === 'image' || node.role === 'img');
				});
				expect(images.map(function (node) { return node.name; }), 'the images read')
					.to.deep.equal(['A blue square']);
			});
		});
	});

	it('Right steps over the image, then on into the text', function () {
		helper.typeIntoDocument('{home}');
		processToIdle();
		for (let i = 0; i < 5; ++i)
			cy.realPress('ArrowRight');
		processToIdle();
		expectCaret(5, 0);
		expectCaretInText('Tied ');

		cy.realPress('ArrowRight');
		processToIdle();
		// the document caret stayed: nothing moved it on past the image
		expectCaret(5, 1);

		cy.realPress('ArrowRight');
		processToIdle();
		expectCaret(6, 0);
	});

	it('Left steps back into the text after the image, then over the image', function () {
		cy.realPress('ArrowLeft');
		processToIdle();
		expectCaret(5, 1);

		cy.realPress('ArrowLeft');
		processToIdle();
		expectCaret(5, 0);
		expectCaretInText('Tied ');

		cy.realPress('ArrowLeft');
		processToIdle();
		expectCaret(4, 0);
	});

	it('an image anchored to a paragraph is read at its start, before the caret', function () {
		helper.typeIntoDocument('{downarrow}{home}');
		processToIdle();
		cy.cGet('#clipboard-area [role="img"]').should('have.attr', 'aria-label', 'A green square');
		cy.cGet('#clipboard-area').should(function () {
			expect(win.app.map._textInput.getPlainTextContent(), 'the editable text')
				.to.equal('Beside a square.');
		});
		expectCaret(0, 0);
	});

	it('Left from the next paragraph puts the caret after an image ending a paragraph', function () {
		helper.typeIntoDocument('{downarrow}{downarrow}{home}');
		processToIdle();
		cy.realPress('ArrowLeft');
		processToIdle();
		cy.cGet('#clipboard-area [role="img"]').should('have.attr', 'aria-label', 'A yellow square');
		expectCaret(18, 1);

		cy.realPress('ArrowLeft');
		processToIdle();
		expectCaret(18, 0);

		cy.realPress('ArrowLeft');
		processToIdle();
		expectCaret(17, 0);
	});

	it('Backspace after an image anchored to a character deletes the character before it', function () {
		helper.typeIntoDocument('{ctrl}{home}');
		helper.typeIntoDocument('{downarrow}{home}');
		processToIdle();
		for (let i = 0; i < 6; ++i)
			cy.realPress('ArrowRight');
		processToIdle();
		expectCaret(5, 1);

		cy.realPress('Backspace');
		processToIdle();
		cy.cGet('#clipboard-area').should(function () {
			expect(win.app.map._textInput.getPlainTextContent(), 'the editable text')
				.to.equal('Tiedhere.');
		});
		cy.cGet('#clipboard-area [role="img"]').should('have.attr', 'aria-label', 'A blue square');
	});

	it('Delete before an image anchored to a character deletes the character after it', function () {
		helper.typeIntoDocument('{home}');
		processToIdle();
		for (let i = 0; i < 4; ++i)
			cy.realPress('ArrowRight');
		processToIdle();
		expectCaret(4, 0);

		cy.realPress('Delete');
		processToIdle();
		cy.cGet('#clipboard-area').should(function () {
			expect(win.app.map._textInput.getPlainTextContent(), 'the editable text')
				.to.equal('Tiedere.');
		});
		cy.cGet('#clipboard-area [role="img"]').should('have.attr', 'aria-label', 'A blue square');
	});

	it('Backspace after an image anchored to a paragraph joins it to the one before', function () {
		helper.typeIntoDocument('{downarrow}{home}');
		processToIdle();
		cy.realPress('ArrowRight');
		processToIdle();
		expectCaret(0, 1);

		cy.realPress('Backspace');
		processToIdle();
		cy.cGet('#clipboard-area').should(function () {
			expect(win.app.map._textInput.getPlainTextContent(), 'the editable text')
				.to.equal('Tiedere.Beside a square.');
		});
	});

	it('Left from a numbered paragraph puts the caret after an image ending the one before', function () {
		helper.typeIntoDocument('{ctrl}{end}');
		helper.typeIntoDocument('{home}');
		processToIdle();
		cy.cGet('#clipboard-area').should(function () {
			expect(win.app.map._textInput.getPlainTextContent(), 'the editable text')
				.to.equal('1. One');
		});
		// the first Left goes before the number
		cy.realPress('ArrowLeft');
		processToIdle();
		expectCaret(0, 0);

		cy.realPress('ArrowLeft');
		processToIdle();
		cy.cGet('#clipboard-area [role="img"]').should('have.attr', 'aria-label', 'A red square');
		expectCaret(18, 1);
	});
});
