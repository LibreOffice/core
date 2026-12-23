/* global describe expect it cy before require */

const helper = require('../../common/helper');
const a11yHelper = require('../../common/a11y_helper');

describe(['tagdesktop'], 'Writer list given to the reader', { testIsolation: false }, function () {
	let win;

	const FRUIT = ['Apples', 'Citrus', 'Lemons', 'Oranges', 'Pears'];
	const NESTED = ['Lemons', 'Oranges'];
	const STEPS = ['First step', 'Second step'];

	function move(keys) {
		helper.typeIntoDocument(keys);
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
	}

	function editing(text) {
		cy.cGet('#readable-content').should('contain.text', text);
	}

	// queryAXTree is in document order: an item's text is the static text up to the next item.
	function readItemsWithin(selector) {
		return a11yHelper.getAXNodesWithin(selector).then(function (nodes) {
			const items = [];
			nodes.forEach(function (node) {
				if (node.ignored)
					return;
				if (node.role === 'listitem')
					items.push({ level: node.properties.level, text: '' });
				else if (node.role === 'StaticText' && items.length)
					items[items.length - 1].text += node.name;
			});
			return items;
		});
	}

	// the items before the one being edited, and then the items after it
	function listItems() {
		return readItemsWithin('#a11y-context-list').then(function (before) {
			return readItemsWithin('#a11y-context-list-after').then(function (after) {
				return before.concat(after);
			});
		});
	}

	function holding(items, text) {
		return items.find(function (item) {
			return item.text.indexOf(text) !== -1;
		});
	}

	function regionText(id) {
		return cy.cGet('#' + id).invoke('text');
	}

	before(function () {
		helper.setupAndLoadDocument('writer/list_context.fodt', false, false, undefined, 'vector=false');

		cy.getFrameWindow().then(function (frameWindow) {
			win = frameWindow;
		});

		cy.then(function () {
			win.app.map.setAccessibilityState(true);
			return a11yHelper.processToIdleWithA11yContext(win);
		});

		move('{ctrl}{home}');
		editing('Paragraph above.');
	});

	it('outside a list the reader is given none', function () {
		cy.cGet('#a11y-context-list').should('be.empty');
		cy.cGet('#a11y-context-list-after').should('be.empty');
	});

	it('the list being edited reaches the reader', function () {
		move('{downarrow}');
		editing('Apples');
		cy.cGet('#a11y-context-list-after').should('contain.text', 'Pears');

		cy.then(function () {
			return listItems().then(function (items) {
				expect(items, 'an item for each other entry').to.have.length(FRUIT.length - 1);
				FRUIT.slice(1).forEach(function (text) {
					expect(holding(items, text), 'an item holding ' + text).to.not.equal(undefined);
				});
				expect(holding(items, 'Apples'), 'an item of Apples').to.equal(undefined);
				expect(holding(items, 'First step'), 'an item of the next list').to.equal(undefined);
			});
		});

		cy.then(function () {
			return a11yHelper.getAXNodesWithin('#a11y-context-list-after').then(function (nodes) {
				const markers = nodes.filter(function (node) {
					return !node.ignored && node.role === 'ListMarker';
				});
				expect(markers, 'a marker beside the bullet each entry starts with').to.have.length(0);
			});
		});
	});

	it('a nested entry is one level deeper', function () {
		cy.then(function () {
			return listItems().then(function (items) {
				const top = holding(items, 'Citrus').level;
				NESTED.forEach(function (text) {
					expect(holding(items, text).level, 'the level of ' + text).to.equal(top + 1);
				});
				expect(holding(items, 'Pears').level, 'the level of Pears').to.equal(top);
			});
		});
	});

	// Readers move by item in the order of the page.
	it('the entries before the edited one precede the editable, the rest follow it', function () {
		move('{downarrow}{downarrow}');
		editing('Lemons');

		regionText('a11y-context-list').then(function (text) {
			expect(text, 'the entries before').to.contain('Apples');
			expect(text, 'the entries before').to.contain('Citrus');
			expect(text, 'the entries before').to.not.contain('Oranges');
		});
		regionText('a11y-context-list-after').then(function (text) {
			expect(text, 'the entries after').to.contain('Oranges');
			expect(text, 'the entries after').to.contain('Pears');
			expect(text, 'the entries after').to.not.contain('Citrus');
		});
		cy.then(function () {
			const before = win.document.getElementById('a11y-context-list');
			const editable = win.document.getElementById('clipboard-area');
			const after = win.document.getElementById('a11y-context-list-after');
			const following = win.Node.DOCUMENT_POSITION_FOLLOWING;
			expect(before.compareDocumentPosition(editable) & following,
				'the editable past the entries before').to.not.equal(0);
			expect(editable.compareDocumentPosition(after) & following,
				'the entries after past the editable').to.not.equal(0);
			expect(win.document.querySelectorAll('#a11y-context-list ul:empty').length,
				'a nested list with no entry').to.equal(0);
		});

		// entries are as deep and counted with their siblings on both sides of the editable
		cy.then(function () {
			return listItems().then(function (items) {
				const top = holding(items, 'Citrus').level;
				expect(holding(items, 'Oranges').level, 'the level of Oranges').to.equal(top + 1);
				expect(holding(items, 'Pears').level, 'the level of Pears').to.equal(top);
			});
		});
		cy.then(function () {
			const describePosition = function (text) {
				const item = entry(text);
				return item.getAttribute('aria-posinset') + ' of '
					+ item.getAttribute('aria-setsize') + ', level '
					+ item.getAttribute('aria-level');
			};
			expect(describePosition('Citrus'), 'Citrus').to.equal('2 of 3, level 1');
			expect(describePosition('Oranges'), 'Oranges').to.equal('2 of 2, level 2');
			expect(describePosition('Pears'), 'Pears').to.equal('3 of 3, level 1');
		});

		move('{ctrl}{home}{downarrow}');
		editing('Apples');
	});

	it('a list that the split leaves with no entry is left out', function () {
		// Oranges is the last entry of the nested list, Pears the last of the whole list
		move('{downarrow}{downarrow}{downarrow}');
		editing('Oranges');
		cy.cGet('#a11y-context-list-after').should('contain.text', 'Pears');
		cy.then(function () {
			const selector = '#a11y-context-list ul:empty, #a11y-context-list-after ul:empty';
			expect(win.document.querySelectorAll(selector).length, 'a nested list with no entry')
				.to.equal(0);
		});

		move('{downarrow}');
		editing('Pears');
		cy.cGet('#a11y-context-list').should('contain.text', 'Oranges');
		cy.cGet('#a11y-context-list-after').should('be.empty');

		move('{ctrl}{home}{downarrow}');
		editing('Apples');
	});

	function onWindows(windows) {
		cy.then(function () {
			win.L.Browser.win = windows;
		});
		move('{downarrow}{uparrow}');
		editing('Apples');
	}

	function entry(text) {
		const items = win.document.querySelectorAll(
			'#a11y-context-list li, #a11y-context-list-after li');
		return Array.from(items).find(function (item) {
			return item.firstChild.textContent.indexOf(text) !== -1;
		});
	}

	function backInTheEditable(text) {
		cy.then(function () {
			expect(win.app.map._textInput.getPlainTextContent(), 'the editable holds the entry').to.contain(text);
			return a11yHelper.getFocusedAXNode().then(function (node) {
				expect(node, 'something holds the focus').to.not.equal(null);
				expect(node.properties.editable, 'the focus is back in the editable').to.not.equal(undefined);
			});
		});
	}

	// Readers on Windows focus the object under their cursor on leaving browse mode.
	it('an entry can take the focus only on Windows', function () {
		let platform;
		cy.then(function () {
			platform = win.L.Browser.win;
		});

		[false, true].forEach(function (windows) {
			onWindows(windows);
			cy.then(function () {
				const after = '#a11y-context-list-after';
				return a11yHelper.getAXNodesWithin(after).then(function (nodes) {
					const entries = nodes.filter(function (node) {
						return !node.ignored && node.role === 'listitem';
					});
					expect(entries, 'the entries after Apples').to.have.length(FRUIT.length - 1);
					entries.forEach(function (node, index) {
						expect(node.properties.focusable === true, 'entry ' + index + ' focusable, on Windows: ' + windows)
							.to.equal(windows);
					});
				});
			});
		});

		cy.then(function () {
			win.L.Browser.win = platform;
		});
	});

	it('focusing an entry puts the caret on it', function () {
		let platform;
		cy.then(function () {
			platform = win.L.Browser.win;
		});
		onWindows(true);

		cy.then(function () {
			entry('Lemons').focus();
		});
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
		editing('Lemons');
		backInTheEditable('Lemons');

		cy.then(function () {
			win.L.Browser.win = platform;
		});
		move('{ctrl}{home}{downarrow}');
		editing('Apples');
	});

	// Orca enters focus mode with the focus on the page and the selection where it was reading.
	[
		{ caret: 'Apples', from: 'Lemons', key: 'ArrowDown', keyCode: 40, to: 'Oranges' },
		{ caret: 'Apples', from: 'Lemons', key: 'ArrowUp', keyCode: 38, to: 'Citrus' },
		{ caret: 'Apples', from: 'Pears', key: 'ArrowDown', keyCode: 40, to: 'Paragraph between.' },
		{ caret: 'Apples', from: 'Citrus', key: 'ArrowUp', keyCode: 38, to: 'Apples' },
		{ caret: 'Lemons', from: 'Citrus', key: 'ArrowDown', keyCode: 40, to: 'Lemons' },
		{ caret: 'Lemons', from: 'Oranges', key: 'ArrowUp', keyCode: 38, to: 'Lemons' },
		{ caret: 'Lemons', from: 'Apples', key: 'ArrowUp', keyCode: 38, to: 'Paragraph above.' },
	].forEach(function (step) {
		it('with the caret on ' + step.caret + ', a key reaching the page from ' + step.from
			+ ' puts it on ' + step.to, function () {
			if (step.caret === 'Lemons') {
				move('{downarrow}{downarrow}');
				editing('Lemons');
			}
			cy.then(function () {
				const element = entry(step.from);
				win.document.activeElement.blur();
				win.getSelection().collapse(element.firstChild, 3);
				expect(win.document.activeElement, 'the focus is on the page').to.equal(win.document.body);
				win.document.body.dispatchEvent(new win.KeyboardEvent('keydown',
					{ key: step.key, code: step.key, keyCode: step.keyCode, bubbles: true, cancelable: true }));
			});
			cy.then(function () {
				return a11yHelper.processToIdleWithA11yContext(win);
			});
			editing(step.to);
			backInTheEditable(step.to);

			move('{ctrl}{home}{downarrow}');
			editing('Apples');
		});
	});

	it('the entries are given once, in the list and not around it', function () {
		move('{downarrow}{downarrow}{downarrow}');
		editing('Oranges');

		regionText('a11y-context-before').then(function (text) {
			expect(text, 'the paragraphs before').to.contain('Paragraph above.');
			FRUIT.forEach(function (entry) {
				expect(text, 'the paragraphs before').to.not.contain(entry);
			});
		});
		regionText('a11y-context-after').then(function (text) {
			expect(text, 'the paragraphs after').to.contain('Paragraph between.');
			expect(text, 'the paragraphs after').to.contain(STEPS[0]);
			FRUIT.forEach(function (entry) {
				expect(text, 'the paragraphs after').to.not.contain(entry);
			});
		});

		cy.then(function () {
			const text = win.app.map._textInput.getPlainTextContent();
			expect(text, 'the editable holds the entry being edited').to.contain('Oranges');
			expect(text, 'the editable is free of the other entries').to.not.contain('Pears');
		});
	});

	it('another list is given on its own', function () {
		move('{downarrow}{downarrow}{downarrow}');
		editing(STEPS[0]);
		cy.cGet('#a11y-context-list-after').should('contain.text', STEPS[1]);
		cy.cGet('#a11y-context-list').should('be.empty');

		cy.then(function () {
			return listItems().then(function (items) {
				expect(items, 'the other entries').to.have.length(STEPS.length - 1);
			});
		});
	});

	it('leaving the list takes it away from the reader', function () {
		move('{downarrow}{downarrow}');
		editing('Paragraph below.');
		cy.cGet('#a11y-context-list').should('be.empty');
		cy.cGet('#a11y-context-list-after').should('be.empty');
		cy.cGet('#a11y-context-before').should('contain.text', STEPS[1]);
	});
});
