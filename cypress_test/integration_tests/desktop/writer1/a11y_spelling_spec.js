/* global describe expect it cy before afterEach require */

const helper = require('../../common/helper');
const a11yHelper = require('../../common/a11y_helper');

describe(['tagdesktop'], 'Writer spelling errors reach the reader', { testIsolation: false }, function () {
	let win;
	let wasWindows;

	before(function () {
		helper.setupAndLoadDocument('writer/spelling_context.fodt', false, false, undefined, 'vector=false');

		cy.getFrameWindow().then(function (frameWindow) {
			win = frameWindow;
		});

		cy.then(function () {
			win.app.map.setAccessibilityState(true);
			return helper.processToIdle(win);
		});

		helper.typeIntoDocument('{ctrl}{home}');
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
	});

	afterEach(function () {
		if (!win)
			return;
		delete win.app.map._textInput.onAccessibilityCaretChanged;
		if (wasWindows !== undefined)
			win.L.Browser.win = wasWindows;
		wasWindows = undefined;
	});

	// Chrome keeps aria-invalid on a span out of the CDP tree; IA2 and AT-SPI get it as a text attribute
	function errorRanges(selector) {
		return a11yHelper.getAXNodesWithin(selector).then(function (nodes) {
			const texts = nodes.filter(function (node) { return node.role === 'StaticText'; })
				.map(function (node) { return node.name; });
			return Array.from(win.document.querySelectorAll(selector + ' [aria-invalid]'))
				.filter(function (span) { return texts.includes(span.textContent); })
				.map(function (span) { return span.getAttribute('aria-invalid') + ': ' + span.textContent; });
		});
	}

	function waitForErrorRanges(selector, check) {
		let last = [];
		return cy.waitUntil(function () {
			return errorRanges(selector).then(function (ranges) {
				last = ranges;
				return check(ranges);
			});
		}, { timeout: 10000, interval: 250, errorMsg: function () {
			return 'error ranges in ' + selector + ': [' + last.join(', ') + ']';
		} });
	}

	it('a misspelled word at the caret is a spelling error', function () {
		waitForErrorRanges('#clipboard-area', function (ranges) {
			return ranges.includes('spelling: Wrongg');
		}).then(function () {
			return errorRanges('#clipboard-area');
		}).then(function (ranges) {
			expect(ranges, 'only the misspelled word').to.deep.equal(['spelling: Wrongg']);
		});
	});

	it('a misspelled word in the paragraph after the caret is a spelling error', function () {
		waitForErrorRanges('#a11y-context-after', function (ranges) {
			return ranges.includes('spelling: secnd');
		});
	});

	it('a misspelled word in another item of the list is a spelling error', function () {
		helper.typeIntoDocument('{ctrl}{home}{downarrow}{downarrow}');
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});

		cy.cGet('#readable-content').should('contain.text', 'First item');
		waitForErrorRanges('#a11y-context-list-after', function (ranges) {
			return ranges.includes('spelling: Secondd');
		});
	});

	it('a misspelled word in another cell of the table is a spelling error', function () {
		helper.typeIntoDocument('{ctrl}{home}{downarrow}{downarrow}{downarrow}{downarrow}');
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});

		cy.cGet('#readable-content').should('contain.text', 'First cell');
		waitForErrorRanges('#a11y-context-table', function (ranges) {
			return ranges.includes('spelling: Secondd');
		});
	});

	it('a corrected word is no longer an error', function () {
		helper.typeIntoDocument('{ctrl}{home}');
		helper.typeIntoDocument('{rightarrow}{rightarrow}{rightarrow}{rightarrow}{rightarrow}{del}');
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});

		cy.cGet('#readable-content').should('contain.text', 'Wrong is the first word here.');
		waitForErrorRanges('#clipboard-area', function (ranges) {
			return ranges.length === 0;
		});
	});

	it('on Windows a key typed after leaving a line that starts with an error deletes nothing', function () {
		helper.typeIntoDocument('{ctrl}{home}{downarrow}{downarrow}{downarrow}');
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
		cy.cGet('#readable-content').should('contain.text', 'Secondd item');
		helper.typeIntoDocument('{rightarrow}');
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
		cy.then(function () {
			wasWindows = win.L.Browser.win;
			win.L.Browser.win = true;
		});
		helper.typeIntoDocument('{uparrow}');
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
		cy.cGet('#readable-content').should('contain.text', 'First item');
		cy.then(function () {
			expect(win.app.map._textInput._keptElements, 'the line left kept until the next key').to.not.equal(null);
		});
		helper.typeIntoDocument('Z');
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
		cy.cGet('#readable-content').should('contain.text', 'FZirst item');
		helper.typeIntoDocument('{ctrl}z');
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
		cy.cGet('#readable-content').should('contain.text', 'First item').and('not.contain.text', 'FZirst');
	});

	it('a word corrected before the caret reports arrive is corrected in core', function () {
		helper.typeIntoDocument('{ctrl}{home}{downarrow}{downarrow}{downarrow}');
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
		cy.cGet('#readable-content').should('contain.text', 'Secondd item');
		cy.then(function () {
			const textInput = win.app.map._textInput;
			const caretChanged = textInput.onAccessibilityCaretChanged;
			// the caret reports arrive late
			textInput.onAccessibilityCaretChanged = function (...args) {
				setTimeout(caretChanged.bind(this, ...args), 1000);
			};
		});

		helper.typeIntoDocument('{rightarrow}{rightarrow}{rightarrow}{rightarrow}{rightarrow}{rightarrow}{del}');
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});

		cy.cGet('#readable-content').should('contain.text', 'Second item');
	});
});
