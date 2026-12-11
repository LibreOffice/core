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

	function loadDocument() {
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
	}

	before(loadDocument);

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

	describe('the menu of the text', function () {
		// the tests above edited the text
		before(loadDocument);

		it('at an image anchored to a character offers to select that image', function () {
			helper.typeIntoDocument('{home}');
			processToIdle();
			for (let i = 0; i < 5; ++i)
				cy.realPress('ArrowRight');
			processToIdle();
			expectCaret(5, 0);

			cy.realPress(['Shift', 'F10']);
			// the submenu of the objects comes first, then the menu of the text
			cy.cGet('[id^="jsd-context-menu-entry-"][role="option"]').should(function ($entries) {
				expect($entries.eq(0).text(), 'the first entry').to.equal('Select Object');
				expect($entries.eq(1).text(), 'the next entry').to.contain('Paste');
			});
			cy.cGet('#jsd-context-menu-entry-0').should('have.focus')
				.and('have.attr', 'aria-haspopup', 'true');
			let textMenuLeft;
			cy.cGet('#canvas-context-menupos').then(function ($pos) {
				textMenuLeft = parseFloat($pos[0].style.left);
			});
			cy.realPress('ArrowRight');
			cy.cGet('[id^="jsd-context-menu-0-entry-"][role="option"]').should(function ($objects) {
				expect($objects.length, 'the objects at the caret').to.equal(1);
				expect($objects.eq(0).text(), 'the object').to.equal('A blue square');
			});
			cy.cGet('[id^="jsd-context-menu-0-entry-"]').first().should('have.focus');

			// the entry selects the image and closes the menu
			cy.realPress('Enter');
			cy.cGet('#a11y-jump-status').should('have.text', 'A blue square selected. ');
			cy.cGet('[id^="jsd-context-menu-entry-"]').should('not.exist');

			// the engine gives the menu of the image once it is in the context of the image
			cy.cGet('#clipboard-area').should(function () {
				expect(win.app.map.context.context, 'the context').to.equal('Graphic');
			});
			cy.realPress(['Shift', 'F10']);
			cy.cGet('[id^="jsd-context-menu-entry-"][role="option"]').should(function ($entries) {
				const texts = $entries.toArray().map(function (entry) {
					return entry.textContent;
				});
				expect(texts, 'the menu of the image').to.include.members(['Anchor', 'Wrap']);
			});
			// it opens at the image, drawn far to the right of the caret
			cy.cGet('#canvas-context-menupos').should(function ($pos) {
				expect(parseFloat($pos[0].style.left) - textMenuLeft, 'right of the menu of the text')
					.to.be.above(100);
			});

			cy.realPress('Escape');
			cy.realPress('Escape');
			cy.cGet('#clipboard-area').should(function () {
				expect(win.app.map._textInput._hasAnySelection, 'a selection held').to.equal(false);
			});
			// the caret of the document is back where the menu was opened
			processToIdle();
			helper.typeIntoDocument('x');
			processToIdle();
			cy.cGet('#clipboard-area').should(function () {
				expect(win.app.map._textInput.getPlainTextContent(), 'the editable text')
					.to.equal('Tied xhere.');
			});
		});

		it('at two images anchored to one character lists both and selects the second', function () {
			helper.typeIntoDocument('{ctrl}{home}');
			helper.typeIntoDocument('{downarrow}'.repeat(5) + '{home}');
			processToIdle();
			for (let i = 0; i < 4; ++i)
				cy.realPress('ArrowRight');
			processToIdle();
			cy.cGet('#clipboard-area').should(function () {
				expect(win.app.map._textInput.getPlainTextContent(), 'the editable text')
					.to.equal('Two here.');
			});
			expectCaret(4, 0);

			cy.realPress(['Shift', 'F10']);
			cy.cGet('#jsd-context-menu-entry-0').should('have.focus')
				.and('have.text', 'Select Object');
			cy.realPress('ArrowRight');
			cy.cGet('[id^="jsd-context-menu-0-entry-"][role="option"]').should(function ($objects) {
				const texts = $objects.toArray().map(function (entry) {
					return entry.textContent;
				});
				expect(texts, 'the objects at the caret')
					.to.deep.equal(['A purple square', 'An orange square']);
			});
			cy.cGet('#jsd-context-menu-0-entry-0').should('have.focus');
			cy.realPress('ArrowDown');
			cy.cGet('#jsd-context-menu-0-entry-1').should('have.focus');
			cy.realPress('Enter');
			cy.cGet('#a11y-jump-status').should('have.text', 'An orange square selected. ');
			cy.cGet('[id^="jsd-context-menu-entry-"]').should('not.exist');
			// Escape deselects only in the context of the image
			cy.cGet('#clipboard-area').should(function () {
				expect(win.app.map.context.context, 'the context').to.equal('Graphic');
			});

			cy.realPress('Escape');
			cy.cGet('#clipboard-area').should(function () {
				expect(win.app.map._textInput._hasAnySelection, 'a selection held').to.equal(false);
			});
			processToIdle();
			helper.typeIntoDocument('x');
			processToIdle();
			cy.cGet('#clipboard-area').should(function () {
				expect(win.app.map._textInput.getPlainTextContent(), 'the editable text')
					.to.equal('Two xhere.');
			});
		});

		// the entries of the submenu, opened from the menu of the text
		function expectObjectsInMenu(expected) {
			cy.realPress(['Shift', 'F10']);
			cy.cGet('#jsd-context-menu-entry-0').should('have.focus')
				.and('have.text', 'Select Object');
			cy.realPress('ArrowRight');
			cy.cGet('[id^="jsd-context-menu-0-entry-"][role="option"]').should(function ($objects) {
				const texts = $objects.toArray().map(function (entry) {
					return entry.textContent;
				});
				expect(texts, 'the objects at the caret').to.deep.equal(expected);
			});
			cy.cGet('#jsd-context-menu-0-entry-0').should('have.focus');
		}

		function expectText(text) {
			cy.cGet('#clipboard-area').should(function () {
				expect(win.app.map._textInput.getPlainTextContent(), 'the editable text')
					.to.equal(text);
			});
		}

		it('on either side of an image anchored as a character offers to select it', function () {
			helper.typeIntoDocument('{ctrl}{home}');
			helper.typeIntoDocument('{downarrow}'.repeat(6) + '{home}');
			processToIdle();
			for (let i = 0; i < 9; ++i)
				cy.realPress('ArrowRight');
			processToIdle();
			expectText('Pictured \ufffc and \ufffc here.');
			expectCaret(9, 0);

			// before the image, which a reader reads at the caret
			expectObjectsInMenu(['A violet square']);
			cy.realPress('Escape');
			cy.realPress('Escape');
			cy.cGet('[id^="jsd-context-menu-entry-"]').should('not.exist');

			cy.realPress('ArrowRight');
			processToIdle();
			expectCaret(10, 0);
			expectObjectsInMenu(['A violet square']);
			cy.realPress('Enter');
			cy.cGet('#a11y-jump-status').should('have.text', 'A violet square selected. ');
			cy.cGet('[id^="jsd-context-menu-entry-"]').should('not.exist');
			cy.cGet('#clipboard-area').should(function () {
				expect(win.app.map.context.context, 'the context').to.equal('Graphic');
			});

			// as after Shift+F4, the caret goes before the image
			cy.realPress('Escape');
			cy.cGet('#clipboard-area').should(function () {
				expect(win.app.map._textInput._hasAnySelection, 'a selection held').to.equal(false);
			});
			processToIdle();
			helper.typeIntoDocument('x');
			processToIdle();
			expectText('Pictured x\ufffc and \ufffc here.');
		});

		it('after a text frame anchored as a character offers to select it', function () {
			helper.typeIntoDocument('{end}');
			processToIdle();
			for (let i = 0; i < 6; ++i)
				cy.realPress('ArrowLeft');
			processToIdle();
			expectCaret(17, 0);

			expectObjectsInMenu(['Side note']);
			cy.realPress('Enter');
			// a line break follows each paragraph of the frame's text
			cy.cGet('#a11y-jump-status')
				.should('contain.text', 'Side note selected. Has text: Inside the frame.');
			cy.cGet('[id^="jsd-context-menu-entry-"]').should('not.exist');

			// as after Shift+F4, the caret goes after the frame, spaced from the text by its style
			cy.realPress('Escape');
			cy.cGet('#a11y-jump-status').should('have.text', 'Side note unselected');
			cy.cGet('#clipboard-area').should(function () {
				expect(win.app.map._textInput._hasAnySelection, 'a selection held').to.equal(false);
			});
			processToIdle();
			expectCaret(17, 0);
			helper.typeIntoDocument('y');
			processToIdle();
			expectText('Pictured x\ufffc and \ufffcy here.');
		});

		it('between two images anchored as characters lists the next one first', function () {
			helper.typeIntoDocument('{downarrow}{home}');
			processToIdle();
			for (let i = 0; i < 14; ++i)
				cy.realPress('ArrowRight');
			processToIdle();
			expectText('Side by side \ufffc\ufffc here.');
			expectCaret(14, 0);

			// the image after the caret is the one a reader reads there
			expectObjectsInMenu(['A teal square', 'A grey square']);
			cy.realPress('Escape');
			cy.realPress('Escape');
			cy.cGet('[id^="jsd-context-menu-entry-"]').should('not.exist');
		});

		it('between two images anchored to one character lists the next one first', function () {
			helper.typeIntoDocument('{downarrow}{home}');
			processToIdle();
			for (let i = 0; i < 5; ++i)
				cy.realPress('ArrowRight');
			processToIdle();
			expectText('Pair here.');
			expectCaret(5, 0);
			expectObjectsInMenu(['A navy square', 'A pink square']);
			cy.realPress('Escape');
			cy.realPress('Escape');
			cy.cGet('[id^="jsd-context-menu-entry-"]').should('not.exist');

			// the caret stops between them, and a reader reads the second one
			cy.realPress('ArrowRight');
			processToIdle();
			expectCaret(5, 1);
			expectObjectsInMenu(['A pink square', 'A navy square']);
			cy.realPress('Escape');
			cy.realPress('Escape');
			cy.cGet('[id^="jsd-context-menu-entry-"]').should('not.exist');
		});
	});
});
