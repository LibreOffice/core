/* global describe expect it cy before require */

const helper = require('../../common/helper');
const a11yHelper = require('../../common/a11y_helper');

// What a screen reader reads inside the canvas does not come from the DOM of
// the document: core sends a11yfocuschanged and the client puts the paragraph
// holding the caret into #readable-content.
describe(['tagdesktop'], 'Writer readable content', { testIsolation: false }, function () {
	let win;

	const FIRST = 'First paragraph for the reader';
	const SECOND = 'Second paragraph for the reader';

	// What the reader is handed, not what the DOM holds: the nodes of the
	// tree that carry the text and are not ignored.
	function announced(text) {
		return a11yHelper.getAXNodes().then(function (nodes) {
			return nodes.filter(function (node) {
				return !node.ignored && node.name &&
					node.name.indexOf(text) !== -1;
			});
		});
	}

	before(function () {
		helper.setupAndLoadDocument('writer/copy_paste.odt', false, false, undefined, 'vector=false');

		cy.getFrameWindow().then(function (frameWindow) {
			win = frameWindow;
		});

		// The user preference starts off and persists between runs, so turn it
		// on rather than depend on whatever the last run left behind. Core is
		// only told to send the a11y events once it is on.
		cy.then(function () {
			win.app.map.setAccessibilityState(true);
			return helper.processToIdle(win);
		});

		cy.then(function () {
			expect(win.prefs.getBoolean('accessibilityState'),
				'accessibility is on').to.equal(true);
			expect(typeof win.app.map._textInput.onAccessibilityFocusChanged,
				'the a11y text input is in use').to.equal('function');
		});
	});

	it('the readable content follows the caret between paragraphs', function () {
		helper.typeIntoDocument('{ctrl}{home}');
		helper.typeIntoDocument(FIRST + '{enter}' + SECOND + ' ');
		cy.then(function () {
			return helper.processToIdle(win);
		});

		// the caret sits in the second paragraph
		cy.then(function () {
			return announced(SECOND).then(function (nodes) {
				expect(nodes, 'the paragraph being edited').to.not.be.empty;
			});
		});

		// walking up moves it to the first
		helper.typeIntoDocument('{uparrow}');
		cy.then(function () {
			return helper.processToIdle(win);
		});

		cy.then(function () {
			return announced(FIRST).then(function (nodes) {
				expect(nodes, 'the paragraph above').to.not.be.empty;
			});
		});
		// The paragraphs around the view reach the tree as context, so what says
		// the readable content moved is that it no longer carries this one.
		cy.cGet('#readable-content').should(function ($span) {
			expect($span.text(), 'the readable content moved off it').to.not.contain(SECOND);
		});

		// and back down
		helper.typeIntoDocument('{downarrow}');
		cy.then(function () {
			return helper.processToIdle(win);
		});

		cy.then(function () {
			return announced(SECOND).then(function (nodes) {
				expect(nodes, 'the paragraph below').to.not.be.empty;
			});
		});
	});

	// as after the view changes; Orca leaves focus mode when the element it got the caret move
	// from goes away
	function checkAskedAgainKeepsCaretNode(text) {
		cy.cGet('#readable-content').should('have.text', text);
		let node;
		cy.then(function () {
			const textInput = win.app.map._textInput;
			expect(textInput.hasFocus(), 'the editable has the focus').to.equal(true);
			node = win.getSelection().anchorNode;
			expect(node.nodeType, 'a text node').to.equal(win.Node.TEXT_NODE);
			const paragraph = win.document.getElementById('readable-content');
			expect(paragraph.contains(node), 'in the paragraph').to.equal(true);
			textInput._requestFocusedParagraph();
		});
		cy.waitUntil(function () {
			return win.app.map._textInput._contextPending === 0;
		});
		cy.then(function () {
			// Without the fix, the paragraph was built anew.
			expect(win.getSelection().anchorNode === node, 'the same node').to.equal(true);
			expect(node.isConnected, 'still in the page').to.equal(true);
		});
	}

	it('the paragraph asked for again keeps the node holding the caret', function () {
		helper.typeIntoDocument('{uparrow}');
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
		checkAskedAgainKeepsCaretNode(FIRST);
	});

	it('so does a paragraph reached from an element starting the paragraph before', function () {
		// all of the first paragraph bold, the caret in its bold element
		helper.typeIntoDocument('{home}');
		helper.typeIntoDocument('{shift}{end}');
		helper.typeIntoDocument('{ctrl}b');
		helper.typeIntoDocument('{home}');
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
		cy.cGet('#readable-content .a11y-bold').should('have.text', FIRST);

		// Down keeps the bold element after the new paragraph, emptied, for a moment
		let bold;
		let atFill = null;
		let observer;
		cy.then(function () {
			bold = win.document.querySelector('#readable-content .a11y-bold');
			const paragraph = win.document.getElementById('readable-content');
			observer = new win.MutationObserver(function () {
				if (atFill === null && paragraph.textContent.indexOf(SECOND) === 0)
					atFill = { kept: bold.isConnected, text: bold.textContent,
						last: paragraph.lastChild === bold };
			});
			observer.observe(paragraph, { childList: true, subtree: true, characterData: true });
		});
		helper.typeIntoDocument('{downarrow}');
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
		// the document's own text follows what the first test typed
		const second = SECOND + ' text';
		cy.cGet('#readable-content').should('have.text', second);
		cy.then(function () {
			observer.disconnect();
			expect(atFill, 'the bold element as the new paragraph came')
				.to.deep.equal({ kept: true, text: '', last: true });
		});
		cy.wrap(null).should(function () {
			expect(bold.isConnected, 'the bold element gone a moment later').to.equal(false);
		});
		checkAskedAgainKeepsCaretNode(second);
	});
});
