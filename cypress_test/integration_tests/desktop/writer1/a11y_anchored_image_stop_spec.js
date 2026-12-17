/* global describe expect it cy before require */

const helper = require('../../common/helper');

// Firefox gets caret stops; each run forces them on or off
[false, true].forEach(function (stops) {
	const title = 'Writer images after no text' + (stops ? ', with caret stops' : '');
	describe(['tagdesktop'], title, { testIsolation: false }, function () {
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

		// right before the image, outside any link; in a text with caret stops or after a text
		function expectCaretBefore(name, afterText) {
			cy.cGet('#clipboard-area').should(function ($area) {
				if (!stops)
					expect($area.find('.caret-stop').length, 'the caret stops').to.equal(0);
				const caret = win.getSelection().getRangeAt(0);
				const node = caret.startContainer;
				const isText = node.nodeType === win.Node.TEXT_NODE;
				if (stops || afterText) {
					expect(isText, 'the caret in a text').to.equal(true);
					expect(caret.startOffset, 'the caret offset in its node').to.equal(node.length);
					expect(node.parentElement.classList.contains('caret-stop'), 'the caret in a stop')
						.to.equal(stops && !afterText);
				}
				const element = isText ? node.parentElement : node;
				expect(element.closest('a'), 'the link around the caret').to.equal(null);
				let next = node.childNodes[caret.startOffset];
				if (isText && caret.startOffset === node.length)
					next = node.nextSibling || node.parentNode.nextSibling;
				expect(next && next.getAttribute('aria-label'), 'the image after the caret')
					.to.equal(name);
			});
		}

		// with caret stops, a move by line goes past the images, outside any stop
		function expectCaretAtLineStart() {
			expectCaret(0, stops ? 1 : 0);
			if (!stops) {
				expectCaretBefore('A green square');
				return;
			}
			cy.cGet('#clipboard-area').should(function () {
				const caret = win.getSelection().getRangeAt(0);
				const node = caret.startContainer;
				const element = node.nodeType === win.Node.TEXT_NODE ? node.parentElement : node;
				expect(element.closest('.caret-stop'), 'the stop around the caret').to.equal(null);
			});
			expectNoExtraCharacter();
		}

		// with caret stops, Left from the line's text start steps into the stop before its image
		function stepIntoTheStop() {
			if (!stops)
				return;
			cy.realPress('ArrowLeft');
			processToIdle();
			expectCaret(0, 0);
			expectCaretBefore('A green square');
		}

		function expectText(text) {
			cy.cGet('#clipboard-area').should(function () {
				expect(win.app.map._textInput.getPlainTextContent(), 'the editable text')
					.to.equal(text);
			});
		}

		// no character of the editable stays behind, for the document has none
		function expectNoExtraCharacter() {
			cy.cGet('#clipboard-area').should(function ($area) {
				expect($area.text(), 'the editable').not.to.contain('​'); // ZERO WIDTH SPACE
			});
		}

		before(function () {
			helper.setupAndLoadDocument('writer/a11y_anchored_image_stop.fodt', false, false,
				undefined, 'vector=false');

			cy.getFrameWindow().then(function (frameWindow) {
				win = frameWindow;
			});

			cy.then(function () {
				win.app.map.setAccessibilityState(true);
				win.app.map._textInput._usesCaretStops = function () {
					return stops;
				};
				return helper.processToIdle(win);
			});

			// a modifier stays down for the rest of a typing
			helper.typeIntoDocument('{ctrl}{home}');
			helper.typeIntoDocument('{downarrow}');
			processToIdle();
		});

		// a stop's character would be read on its own, before the line
		it('a line starting with an image puts the caret at its start', function () {
			expectText('Beside a square.');
			expectCaretAtLineStart();
		});

		// a reader reads the image after the caret, not the line
		it('Home on that line puts the caret before the image', function () {
			helper.typeIntoDocument('{end}');
			processToIdle();
			helper.typeIntoDocument('{home}');
			processToIdle();
			expectCaret(0, 0);
			expectCaretBefore('A green square');
		});

		it('Up onto that line puts the caret at its start', function () {
			helper.typeIntoDocument('{downarrow}');
			processToIdle();
			expectText('See this here.');
			helper.typeIntoDocument('{uparrow}');
			processToIdle();
			expectText('Beside a square.');
			expectCaretAtLineStart();
		});

		it('a word move to the start of that line puts the caret before the image', function () {
			helper.typeIntoDocument('{ctrl}{rightarrow}');
			processToIdle();
			expectCaret(7, 0);
			helper.typeIntoDocument('{ctrl}{leftarrow}');
			processToIdle();
			expectCaret(0, 0);
			expectCaretBefore('A green square');
		});

		it('Right steps over that image, and Left back before it', function () {
			cy.realPress('ArrowRight');
			processToIdle();
			expectCaret(0, 1);
			expectNoExtraCharacter();

			cy.realPress('ArrowLeft');
			processToIdle();
			expectCaret(0, 0);
			expectCaretBefore('A green square');
			expectText('Beside a square.');
		});

		it('Left from there goes to the end of the paragraph before', function () {
			cy.realPress('ArrowLeft');
			processToIdle();
			expectText('First paragraph');
			expectCaret(15, 0);
			expectNoExtraCharacter();
		});

		it('Right from there puts the caret before the image', function () {
			cy.realPress('ArrowRight');
			processToIdle();
			expectText('Beside a square.');
			expectCaret(0, 0);
			expectCaretBefore('A green square');

			cy.realPress('ArrowLeft');
			processToIdle();
			expectText('First paragraph');
			expectCaret(15, 0);
		});

		it('after formatted text the caret is at the end of that text', function () {
			helper.typeIntoDocument('{downarrow}{downarrow}{home}');
			processToIdle();
			for (let i = 0; i < 8; ++i)
				cy.realPress('ArrowRight');
			processToIdle();
			expectText('See this here.');
			expectCaret(8, 0);
			expectCaretBefore('A blue square', true);
		});

		it('after a hyperlink the caret is outside it, and Left goes into it', function () {
			helper.typeIntoDocument('{downarrow}{home}');
			processToIdle();
			for (let i = 0; i < 9; ++i)
				cy.realPress('ArrowRight');
			processToIdle();
			expectText('Read more now.');
			expectCaret(9, 0);
			expectCaretBefore('An orange square');

			cy.realPress('ArrowLeft');
			processToIdle();
			expectCaret(8, 0);
			expectNoExtraCharacter();
		});

		it('after an image as a character the caret is before the next one', function () {
			helper.typeIntoDocument('{downarrow}{home}');
			processToIdle();
			for (let i = 0; i < 5; ++i)
				cy.realPress('ArrowRight');
			processToIdle();
			expectCaret(5, 0);
			expectCaretBefore('A red square');

			cy.realPress('ArrowRight');
			processToIdle();
			expectCaret(5, 1);
		});

		it('Backspace there deletes the character before the images', function () {
			helper.typeIntoDocument('{uparrow}');
			processToIdle();
			expectText('Read more now.');
			helper.typeIntoDocument('{home}');
			processToIdle();
			expectCaret(0, 0);
			for (let i = 0; i < 9; ++i)
				cy.realPress('ArrowRight');
			processToIdle();
			expectCaret(9, 0);
			expectCaretBefore('An orange square');

			cy.realPress('Backspace');
			processToIdle();
			expectText('Read mor now.');
			// the image moves with the caret, still after it
			expectCaret(8, 0);
			expectCaretBefore('An orange square');
			cy.cGet('#clipboard-area [role="img"]')
				.should('have.attr', 'aria-label', 'An orange square');
		});

		it('Down leaves the caret where it is until the next line comes', function () {
			helper.typeIntoDocument('{ctrl}{home}');
			helper.typeIntoDocument('{downarrow}');
			processToIdle();
			expectCaretAtLineStart();
			stepIntoTheStop();
			processToIdle();

			// a reader reads the line at each caret move; no move may come before the next line
			const linesAtMoves = [];
			const noteLine = function () {
				linesAtMoves.push(win.app.map._textInput.getPlainTextContent());
			};
			cy.then(function () {
				win.document.addEventListener('selectionchange', noteLine);
			});
			cy.realPress('ArrowDown');
			processToIdle();
			expectText('See this here.');
			cy.cGet('#clipboard-area').should(function () {
				expect(linesAtMoves, 'the lines at the caret moves').to.include('See this here.');
			});
			cy.then(function () {
				win.document.removeEventListener('selectionchange', noteLine);
				expect(linesAtMoves, 'the lines at the caret moves')
					.not.to.include('Beside a square.');
			});
			expectNoExtraCharacter();
		});

		it('text typed there goes after the image', function () {
			helper.typeIntoDocument('{ctrl}{home}');
			helper.typeIntoDocument('{downarrow}');
			processToIdle();
			expectCaretAtLineStart();
			stepIntoTheStop();

			helper.typeIntoDocument('x');
			processToIdle();
			expectText('xBeside a square.');
			expectCaret(1, 0);
			expectNoExtraCharacter();
			cy.cGet('#clipboard-area').should(function () {
				expect(win.app.map._textInput._getAnchoredImagesAt(0), 'the image before the text')
					.to.have.length(1);
			});
		});
	});
});
