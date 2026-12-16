/* global describe expect it cy before afterEach require */

const helper = require('../../common/helper');
const a11yHelper = require('../../common/a11y_helper');

describe(['tagdesktop'], 'Empty paragraphs for the reader', { testIsolation: false }, function () {
	let win;
	let wasWindows;

	afterEach(function () {
		if (wasWindows !== undefined)
			win.L.Browser.win = wasWindows;
		wasWindows = undefined;
	});

	function press(keys) {
		helper.typeIntoDocument(keys);
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
	}

	function expectEditing(text) {
		cy.cGet('#readable-content').should('have.text', text);
	}

	function getParagraphElement() {
		return win.document.getElementById('readable-content');
	}

	// the role of the element holding the caret, the reader's caret object
	function getCaretRole() {
		const node = win.getSelection().focusNode;
		const element = node && node.nodeType === win.Node.TEXT_NODE ? node.parentNode : node;
		return element === win.document.getElementById('clipboard-area') ? 'editable'
			: element.getAttribute('role');
	}

	function expectEmptyLine(role, when) {
		cy.cGet('#readable-content').should('have.text', '').then(function ($paragraph) {
			expect($paragraph.find('br'), 'a line ' + when).to.have.length(1);
			expect(getCaretRole(), 'the caret ' + when).to.equal(role);
		});
	}

	function expectHeading(level) {
		cy.cGet('#readable-content > [role="heading"]').should('have.attr', 'aria-level', level);
	}

	function expectAnnounced(action, expected) {
		const announced = [];
		cy.then(function () {
			const textInput = win.app.map._textInput;
			const announce = textInput._announce;
			textInput._announce = function (message) {
				announced.push(message);
				return announce.apply(this, arguments);
			};
		});
		action();
		cy.then(function () {
			delete win.app.map._textInput._announce;
			expect(announced, 'what the live region is given').to.deep.equal(expected);
		});
	}

	// the elements of the editable taken out of it while action runs
	function collectRemoved(elements, action) {
		const removed = [];
		let observer;
		cy.then(function () {
			observer = new win.MutationObserver(function (records) {
				records.forEach(function (record) {
					record.removedNodes.forEach(function (node) {
						if (elements().includes(node))
							removed.push(node.getAttribute('role'));
					});
				});
			});
			observer.observe(win.document.getElementById('clipboard-area'),
				{ childList: true, subtree: true });
		});
		action();
		return cy.then(function () {
			observer.disconnect();
			return removed;
		});
	}

	before(function () {
		helper.setupAndLoadDocument('writer/a11y_empty_paragraph.fodt', false, false, undefined,
			'vector=false');

		cy.getFrameWindow().then(function (frameWindow) {
			win = frameWindow;
		});

		cy.then(function () {
			win.app.map.setAccessibilityState(true);
			return a11yHelper.processToIdleWithA11yContext(win);
		});
	});

	it('an empty heading is a heading of its level, with the caret in it', function () {
		press('{ctrl}{home}');
		press('{downarrow}');
		expectEditing('Apple before.');
		let paragraph;
		cy.then(function () {
			paragraph = getParagraphElement();
		});
		// the reader itself reads the level of a heading the caret moves to
		expectAnnounced(function () { press('{downarrow}'); }, []);
		expectHeading('2');
		expectEmptyLine('heading', 'in the empty heading');
		cy.then(function () {
			expect(getParagraphElement(), 'the same paragraph element').to.equal(paragraph);
		});
	});

	it('a line move out of an empty heading leaves it a moment, emptied', function () {
		let paragraph;
		let heading;
		let atFill = null;
		let observer;
		cy.then(function () {
			paragraph = getParagraphElement();
			heading = paragraph.querySelector('[role="heading"]');
			observer = new win.MutationObserver(function () {
				if (atFill === null && paragraph.textContent === 'Pear after.') {
					atFill = { same: getParagraphElement() === paragraph, kept: heading.isConnected,
						lines: heading.childNodes.length, last: paragraph.lastChild === heading };
				}
			});
			observer.observe(paragraph, { childList: true, subtree: true, characterData: true });
		});
		press('{downarrow}');
		expectEditing('Pear after.');
		cy.then(function () {
			observer.disconnect();
			// Orca reads no line when the object holding its caret goes before it handles the move
			expect(atFill, 'the paragraph\'s element and the heading left, as the next line came')
				.to.deep.equal({ same: true, kept: true, lines: 0, last: true });
		});
		cy.cGet('#clipboard-area [role="heading"]').should('not.exist');
	});

	it('a line move into or out of an empty paragraph keeps the paragraph\'s element', function () {
		let paragraph;
		cy.then(function () {
			paragraph = getParagraphElement();
		});
		press('{downarrow}');
		expectEmptyLine('paragraph', 'in the empty paragraph');
		expectAnnounced(function () { press('{downarrow}'); }, []);
		expectHeading('3');
		expectEmptyLine('heading', 'in the empty heading after it');
		press('{uparrow}');
		expectEmptyLine('paragraph', 'back in the empty paragraph');
		cy.then(function () {
			expect(getParagraphElement(), 'the same element').to.equal(paragraph);
		});
	});

	it('a heading style on an empty paragraph: announced, its element a heading', function () {
		function applyStyle(style) {
			cy.then(function () {
				win.app.map.sendUnoCommand('.uno:StyleApply', {
					Style: { type: 'string', value: style },
					FamilyName: { type: 'string', value: 'ParagraphStyles' },
				});
				return a11yHelper.processToIdleWithA11yContext(win);
			});
		}

		let paragraph;
		cy.then(function () {
			paragraph = getParagraphElement();
		});
		// the caret doesn't move, so the level is announced
		expectAnnounced(function () { applyStyle('Heading 2'); }, ['Heading level 2']);
		expectHeading('2');
		expectEmptyLine('heading', 'in the new heading');
		expectAnnounced(function () { applyStyle('Standard'); }, []);
		cy.cGet('#readable-content > [role="heading"]').should('not.exist');
		expectEmptyLine('paragraph', 'back in a paragraph');
		cy.then(function () {
			expect(getParagraphElement(), 'the same element').to.equal(paragraph);
		});
	});

	it('typing in an empty paragraph keeps its element', function () {
		let paragraph;
		cy.then(function () {
			paragraph = getParagraphElement();
		});
		collectRemoved(function () { return [paragraph]; }, function () {
			press('x');
			expectEditing('x');
		}).then(function (removed) {
			expect(removed, 'the paragraph\'s element taken out of the editable').to.be.empty;
			expect(getParagraphElement(), 'the same element').to.equal(paragraph);
		});
		press('{backspace}');
		expectEmptyLine('paragraph', 'after Backspace');
	});

	it('typing in an empty heading keeps the heading\'s element', function () {
		press('{rightarrow}');
		expectHeading('3');
		expectEmptyLine('heading', 'in the empty heading');
		let paragraph;
		let heading;
		cy.then(function () {
			paragraph = getParagraphElement();
			heading = paragraph.querySelector('[role="heading"]');
		});
		collectRemoved(function () { return [paragraph, heading]; }, function () {
			press('y');
			expectEditing('y');
		}).then(function (removed) {
			// Firefox gives a reinserted element a new accessible object
			expect(removed, 'the elements taken out of the editable').to.be.empty;
			expect(paragraph.querySelector('[role="heading"]'), 'the same heading')
				.to.equal(heading);
		});
		press('{backspace}');
		expectEmptyLine('heading', 'after Backspace');
	});

	it('a cell move out of an empty cell keeps the paragraph\'s element', function () {
		press('{downarrow}');
		expectEditing('Plum last.');
		press('{downarrow}');
		expectEmptyLine('paragraph', 'in the empty cell');
		let paragraph;
		cy.then(function () {
			paragraph = getParagraphElement();
		});
		press('{rightarrow}');
		expectEditing('Cherry');
		cy.then(function () {
			// Orca in Firefox reads nothing of the cell when its caret's object goes
			expect(getParagraphElement(), 'the same element in the next cell').to.equal(paragraph);
		});
	});

	it('an empty paragraph with an image anchored to it gets no line', function () {
		// out of the table: Ctrl+Home in a cell goes to the start of the table
		press('{downarrow}');
		expectEditing('Grape tail.');
		press('{ctrl}{home}');
		cy.cGet('#readable-content [data-anchored]').should('have.length', 1);
		cy.cGet('#readable-content br').should('not.exist');
		// at the start of the document, Backspace takes only the spacer
		press('{backspace}');
		cy.cGet('#readable-content').then(function ($paragraph) {
			expect($paragraph.find('[data-anchored]'), 'the image').to.have.length(1);
			expect($paragraph.find('br'), 'a line').to.have.length(0);
		});
	});

	it('a move to a heading with the text of the line left announces nothing', function () {
		press('{ctrl}{end}');
		expectEditing('Peach');
		press('{uparrow}');
		press('{uparrow}');
		press('{uparrow}');
		expectEditing('Twin');
		cy.cGet('#readable-content > [role="heading"]').should('not.exist');
		// the reader itself reads the level of a heading the caret moves to
		expectAnnounced(function () { press('{downarrow}'); }, []);
		expectHeading('2');
	});

	it('a move to a line equal to the one left keeps the link with the caret', function () {
		press('{downarrow}');
		expectEditing('Peach');
		cy.cGet('#a11y-context-after').should('contain.text', 'Peach');
		press('{end}');
		let paragraph;
		let link;
		let atFill = null;
		let observer;
		cy.then(function () {
			paragraph = getParagraphElement();
			link = paragraph.querySelector('a');
			expect(link.contains(win.getSelection().focusNode), 'the caret in the link')
				.to.equal(true);
			observer = new win.MutationObserver(function () {
				if (atFill === null && paragraph.firstChild !== link) {
					atFill = { kept: link.isConnected, text: link.textContent,
						last: paragraph.lastChild === link };
				}
			});
			observer.observe(paragraph, { childList: true, subtree: true, characterData: true });
		});
		press('{downarrow}');
		cy.then(function () {
			observer.disconnect();
			// Orca reads no line when the object holding its caret goes before it handles the move
			expect(atFill, 'the link left, emptied, after the next line as it came')
				.to.deep.equal({ kept: true, text: '', last: true });
		});
		// the context follows the move: no line comes after the last one
		cy.cGet('#a11y-context-after').should('not.contain.text', 'Peach');
	});

	it('on Windows a move to a line shown as it is leaves the line alone', function () {
		// once the link left in the move before has gone
		cy.cGet('#readable-content > a').should('have.length', 1);
		cy.then(function () {
			wasWindows = win.L.Browser.win;
			win.L.Browser.win = true;
		});
		press('{uparrow}');
		press('{uparrow}');
		expectHeading('2');
		// the heading left stays, emptied, to the next key
		press('{downarrow}');
		cy.cGet('#readable-content [role="none"]').should('exist');
		let paragraph;
		let link;
		cy.then(function () {
			paragraph = getParagraphElement();
			link = paragraph.querySelector('a');
		});
		// a move that empties the element holding NVDA's caret can make it read "blank" in Firefox
		collectRemoved(function () { return [link]; }, function () {
			press('{downarrow}');
			cy.cGet('#a11y-context-after').should('not.contain.text', 'Peach');
		}).then(function (removed) {
			expect(removed, 'the link taken out of the editable').to.be.empty;
			expect(win.document.activeElement, 'the editable focused')
				.to.equal(win.document.getElementById('clipboard-area'));
			expect(paragraph.querySelector('a'), 'the same link').to.equal(link);
			expect(link.contains(win.getSelection().focusNode), 'the caret in it').to.equal(true);
			expect(paragraph.childNodes.length, 'nothing left beside it').to.equal(1);
		});
	});
});
