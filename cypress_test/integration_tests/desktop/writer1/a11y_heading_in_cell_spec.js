/* global describe expect it cy before require Cypress */

const helper = require('../../common/helper');
const a11yHelper = require('../../common/a11y_helper');

describe(['tagdesktop'], 'Writer heading in a table cell', { testIsolation: false }, function () {
	let win;

	function move(keys) {
		helper.typeIntoDocument(keys);
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
	}

	function described() {
		return a11yHelper.getAXNodes().then(function (nodes) {
			return nodes.filter(function (node) {
				return !node.ignored && node.description;
			}).map(function (node) { return node.description; }).join(' | ');
		});
	}

	const REGIONS = ['#a11y-headings-above a', '#a11y-context-before > span', '#a11y-context-after > span',
		'#a11y-headings-below a'];

	function headingsInReadingOrder() {
		cy.wrap(null).should(function () {
			const headings = win.app.map._textInput._headings || [];
			const names = headings.map(function (heading) { return heading.text; });
			const expected = headings.filter(function (heading) { return heading.side !== 'caret'; })
				.map(function (heading) { return heading.text; });
			const order = [];
			REGIONS.forEach(function (selector) {
				win.document.querySelectorAll(selector).forEach(function (item) {
					if (names.indexOf(item.textContent) !== -1)
						order.push(item.textContent);
				});
			});
			expect(order.join(' | '), 'the headings a reader moves through, in document order')
				.to.equal(expected.join(' | '));
		});
	}

	before(function () {
		helper.setupAndLoadDocument('writer/heading_in_cell.fodt', false, false, undefined, 'vector=false');

		cy.getFrameWindow().then(function (frameWindow) {
			win = frameWindow;
		});

		cy.then(function () {
			win.app.map.setAccessibilityState(true);
			return a11yHelper.processToIdleWithA11yContext(win);
		});
	});

	it('a heading in a cell has its level, and the cell is announced for its second', function () {
		// The cell announcement lasts a second, which a slow run spends before it can read the tree.
		const toldOnEntering = [];
		// the cell's own message gives the level, so it is set before the paragraph is filled
		let levelAtFill = null;
		let observer;
		cy.then(function () {
			const area = win.document.getElementById('clipboard-area');
			observer = new win.MutationObserver(function () {
				if (levelAtFill === null && area.textContent.indexOf('Heading in a cell') !== -1) {
					const heading = area.querySelector('#readable-content > [role="heading"]');
					levelAtFill = heading ? heading.getAttribute('aria-level') : 'none';
				}
			});
			observer.observe(area, { childList: true, subtree: true, characterData: true });
		});
		// timed as it is written: an observer's callback waits for the rest of the message batch
		cy.then(function () {
			const textInput = win.app.map._textInput;
			const setDescription = textInput._setDescription;
			textInput._setDescription = function (text) {
				toldOnEntering.push({ text: text || '', time: win.performance.now() });
				return setDescription.apply(this, arguments);
			};
		});
		move('{ctrl}{home}{downarrow}');
		cy.cGet('#readable-content').should('have.text', 'Heading in a cell');
		cy.then(function () {
			observer.disconnect();
			expect(levelAtFill, 'the level as the cell is filled').to.equal('2');
		});

		cy.then(function () {
			// Queued after the table announcement's own one second timer, so it runs after it.
			return new Cypress.Promise(function (resolve) { win.setTimeout(resolve, 1000); });
		});
		cy.then(function () {
			delete win.app.map._textInput._setDescription;
			const texts = toldOnEntering.map(function (entry) { return entry.text; }).join(' / ');
			const cell = toldOnEntering.find(function (entry) {
				return entry.text.indexOf('Row 1') !== -1;
			});
			expect(!!cell, 'what the reader is told on entering the cell: ' + texts).to.equal(true);
			const replaced = toldOnEntering.filter(function (entry) {
				return entry.time > cell.time && entry.time - cell.time < 900 && entry.text.indexOf('Row 1') === -1;
			});
			expect(replaced.length, 'the cell announced for its second, not replaced: ' + texts).to.equal(0);
		});
		cy.then(described).then(function (text) {
			expect(text, 'what the reader is told once the cell is announced')
				.to.not.contain('Row 1');
		});
	});

	it('the heading being edited in a cell is read once, in document order', function () {
		headingsInReadingOrder();
	});

	it('the next cell keeps the paragraph\'s element, the heading emptied a moment', function () {
		let paragraph;
		let heading;
		let atFill = null;
		let observer;
		cy.then(function () {
			paragraph = win.document.getElementById('readable-content');
			heading = paragraph.querySelector('[role="heading"]');
			observer = new win.MutationObserver(function () {
				if (atFill === null && paragraph.textContent.indexOf('Plain cell') === 0) {
					atFill = { same: win.document.getElementById('readable-content') === paragraph,
						kept: heading.isConnected, text: heading.textContent,
						last: paragraph.lastChild === heading };
				}
			});
			observer.observe(paragraph, { childList: true, subtree: true, characterData: true });
		});
		move('{end}{rightarrow}');
		cy.cGet('#readable-content').should('have.text', 'Plain cell');
		cy.then(function () {
			observer.disconnect();
			// Orca reads nothing of the cell when the object holding its caret goes
			expect(atFill, 'the paragraph\'s element and the heading left, as the cell came')
				.to.deep.equal({ same: true, kept: true, text: '', last: true });
		});
		cy.cGet('#clipboard-area [role="heading"]').should('not.exist');
	});

	it('from the next cell the headings are read once, in document order', function () {
		headingsInReadingOrder();
	});

	it('from above the table the heading in a cell is read before the one after it', function () {
		move('{ctrl}{home}{ctrl}{home}{ctrl}{home}');
		cy.cGet('#readable-content').should('have.text', 'Top of the document.');
		headingsInReadingOrder();
	});

	it('a heading style applied in a cell is announced', function () {
		move('{ctrl}{home}{downarrow}{end}{rightarrow}');
		cy.cGet('#readable-content').should('have.text', 'Plain cell');
		// what the live region is given, which empties itself a few seconds later
		const announced = [];
		cy.then(function () {
			const textInput = win.app.map._textInput;
			const announce = textInput._announce;
			textInput._announce = function (message) {
				announced.push(message);
				return announce.apply(this, arguments);
			};
			win.app.map.sendUnoCommand('.uno:StyleApply', {
				Style: { type: 'string', value: 'Heading 1' },
				FamilyName: { type: 'string', value: 'ParagraphStyles' },
			});
			return a11yHelper.processToIdleWithA11yContext(win);
		});
		cy.then(function () {
			delete win.app.map._textInput._announce;
			expect(announced, 'what the live region is given').to.deep.equal(['Heading level 1']);
		});
	});
});
