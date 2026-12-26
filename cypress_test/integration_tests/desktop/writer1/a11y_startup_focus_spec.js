/* global describe expect it cy before afterEach require Cypress */

const helper = require('../../common/helper');
const a11yHelper = require('../../common/a11y_helper');

describe(['taga11yenabled'], 'The focus at start-up', { testIsolation: false }, function () {
	const FIRST = 'Paragraph above.';
	let win;

	function getEditable() {
		return win.document.getElementById('clipboard-area');
	}

	// a new editable, as at start-up, has no paragraph yet
	function replaceEditable() {
		const map = win.app.map;
		map.removeLayer(map._textInput);
		map.createTextInput(true);
		map._textInput.showCursor();
	}

	function getOverlay() {
		return win.app.map._progressBar._container;
	}

	// settles after the page's microtasks queued so far; the next cy.then would run before them
	function waitForMicrotasks() {
		return new Cypress.Promise(function (resolve) {
			win.queueMicrotask(resolve);
		});
	}

	// the loading overlay, focused, as during the load
	function startLoading() {
		cy.then(function () {
			win.document.activeElement.blur();
			win.app.map._progressBar.delayedStart(win.app.map, 'Loading', false);
		});
		cy.wrap(null).should(function () {
			expect(win.document.activeElement, 'the focus').to.equal(getOverlay());
		});
	}

	before(function () {
		helper.setupAndLoadDocument('writer/list_context.fodt');

		cy.getFrameWindow().then(function (frameWindow) {
			win = frameWindow;
		});

		cy.then(function () {
			win.app.map.setAccessibilityState(true);
			return a11yHelper.processToIdleWithA11yContext(win);
		});
	});

	// what a failed test may leave behind
	afterEach(function () {
		delete win.app.map._docLayer._onMessage;
		win.app.map._docLoaded = true;
		win.prefs.set('accessibilityState', true);
		win.app.map._progressBar.end();
	});

	it('the loading overlay takes the focus and keeps it once hidden', function () {
		let overlay;
		let container;
		let refocused = 0;
		function pressOn(key, keyCode, ctrlKey) {
			const ev = new win.KeyboardEvent('keydown', { key: key, code: key, keyCode: keyCode,
				ctrlKey: ctrlKey, bubbles: true, cancelable: true });
			container.dispatchEvent(ev);
			return ev;
		}
		cy.then(function () {
			overlay = win.app.map._progressBar;
			container = overlay._container;
			win.document.activeElement.blur();
			overlay.delayedStart(win.app.map, 'Loading', false);
			expect(container.getAttribute('role'), 'its role').to.equal('progressbar');
			const label = win.document.getElementById(container.getAttribute('aria-labelledby'));
			expect(label.textContent, 'its name').to.equal('Loading');
			// Map.initialize starts the overlay before main.js sets up the map
			expect(win.document.activeElement, 'the focus during the call').to.not.equal(container);
			return waitForMicrotasks();
		});
		cy.then(function () {
			// before the load event, which follows main.js's microtasks
			expect(win.document.activeElement, 'the focus, microtasks later').to.equal(container);
			const post = cy.spy(win.app.map._docLayer, 'postKeyboardEvent');
			pressOn('Tab', 9, false);
			expect(pressOn('r', 82, true).defaultPrevented, 'Ctrl+R, no reload').to.equal(true);
			expect(post, 'a key sent to the document').to.not.have.been.called;
			post.restore();

			// the load ends before the document takes the focus
			overlay.end();
			expect(container.isConnected, 'still there').to.equal(true);
			expect(container.style.opacity, 'hidden').to.equal('0');
			expect(win.document.activeElement, 'the focus after the load').to.equal(container);

			// another status during the load
			container.addEventListener('focus', function () {
				refocused++;
			});
			overlay.delayedStart(win.app.map, 'Loading again', false);
			expect(container.style.opacity, 'shown again').to.equal('');
			overlay.end();
		});
		// the document has loaded: the focus moves to it
		cy.cGet('#clipboard-area').should('have.focus');
		cy.wrap(null).should(function () {
			expect(container.isConnected, 'removed once the focus has gone').to.equal(false);
		});
		cy.then(function () {
			expect(refocused, 'focused again').to.equal(0);
		});
	});

	it('the loading overlay takes no focus given to another element meanwhile', function () {
		let tab;
		cy.then(function () {
			win.document.activeElement.blur();
			win.app.map._progressBar.delayedStart(win.app.map, 'Loading', false);
			tab = win.document.getElementById('Home-tab-label');
			tab.focus();
			return waitForMicrotasks();
		});
		cy.then(function () {
			expect(win.document.activeElement, 'the focus').to.equal(tab);
			win.app.map._progressBar.end();
			expect(getOverlay().isConnected, 'the overlay, removed').to.equal(false);
			win.app.map.focus();
		});
		cy.cGet('#clipboard-area').should('have.focus');
	});

	it('before the load, the loading overlay keeps the focus', function () {
		cy.then(function () {
			win.app.map._docLoaded = false;
		});
		startLoading();
		cy.then(function () {
			win.app.map._progressBar.end();
		});
		cy.wait(300); // a few polls of the overlay
		cy.then(function () {
			expect(win.document.activeElement, 'the focus').to.equal(getOverlay());
			win.app.map._docLoaded = true;
		});
		cy.cGet('#clipboard-area').should('have.focus');
	});

	it('while a dialog is open, the loading overlay keeps the focus', function () {
		let dialogOpen;
		cy.then(function () {
			dialogOpen = cy.stub(win.app.map.uiManager, 'isAnyDialogOpen').returns(true);
		});
		startLoading();
		cy.then(function () {
			win.app.map._progressBar.end();
		});
		cy.wait(300); // a few polls of the overlay
		cy.then(function () {
			expect(win.document.activeElement, 'the focus').to.equal(getOverlay());
			dialogOpen.restore();
		});
		cy.cGet('#clipboard-area').should('have.focus');
	});

	it('in view mode, the focus moves from the loading overlay to the map', function () {
		let editMode;
		cy.then(function () {
			editMode = cy.stub(win.app.map, 'isEditMode').returns(false);
		});
		startLoading();
		cy.then(function () {
			win.app.map._progressBar.end();
		});
		cy.cGet('#map').should('have.focus');
		cy.then(function () {
			editMode.restore();
			win.app.map.focus();
		});
		cy.cGet('#clipboard-area').should('have.focus');
	});

	it('the loading overlay takes no focus from another element', function () {
		cy.then(function () {
			win.app.map.focus();
		});
		cy.cGet('#clipboard-area').should('have.focus');
		cy.then(function () {
			win.app.map._progressBar.delayedStart(win.app.map, 'Loading', false);
			expect(getOverlay().isConnected, 'shown at once').to.equal(false);
			return waitForMicrotasks();
		});
		cy.then(function () {
			expect(win.document.activeElement, 'the focus').to.equal(getEditable());
			win.app.map._progressBar.end();
		});
	});

	it('without screen reading the loading overlay takes no focus', function () {
		cy.then(function () {
			win.document.activeElement.blur();
			win.prefs.set('accessibilityState', false);
			win.app.map._progressBar.delayedStart(win.app.map, 'Loading', false);
			expect(getOverlay().isConnected, 'shown at once').to.equal(false);
			return waitForMicrotasks();
		});
		cy.then(function () {
			expect(win.document.activeElement, 'the focus').to.equal(win.document.body);
			win.app.map._progressBar.end();
			win.prefs.set('accessibilityState', true);
			win.app.map.focus();
		});
		cy.cGet('#clipboard-area').should('have.focus');
	});

	it('a focus from the loading overlay waits for the caret\'s paragraph', function () {
		let atFocus;
		helper.typeIntoDocument('{ctrl}{home}');
		helper.typeIntoDocument('{end}');
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
		startLoading();
		cy.then(function () {
			win.app.map._progressBar.end();
			replaceEditable();
			getEditable().addEventListener('focus', function () {
				atFocus = getEditable().textContent;
			}, { once: true });
			win.app.map.focus();
			expect(win.document.activeElement, 'the focus, held').to.equal(getOverlay());
		});
		cy.cGet('#clipboard-area').should('have.focus');
		cy.wrap(null).should(function () {
			expect(getOverlay().isConnected, 'the overlay, removed').to.equal(false);
		});
		cy.then(function () {
			expect(atFocus, 'the line at the focus').to.contain(FIRST);
			expect(win.app.map._textInput._getSelectionStart(), 'the caret').to.equal(FIRST.length);
		});
	});

	it('with no element focused, a focus waits for the caret\'s paragraph', function () {
		let atFocus;
		cy.then(function () {
			replaceEditable();
			getEditable().addEventListener('focus', function () {
				atFocus = getEditable().textContent;
			}, { once: true });
			win.document.activeElement.blur();
			win.app.map.focus();
			expect(win.document.activeElement, 'the focus, held').to.not.equal(getEditable());
		});
		cy.cGet('#clipboard-area').should('have.focus');
		cy.then(function () {
			expect(atFocus, 'the line at the focus').to.contain(FIRST);
		});
	});

	it('a held focus is given after 2 s without a paragraph report', function () {
		let atFocus;
		cy.then(function () {
			a11yHelper.delayMessages(win, ['a11yfocusedparagraph:', 'a11yfocuschanged:'], 3000);
			replaceEditable();
			getEditable().addEventListener('focus', function () {
				atFocus = getEditable().textContent;
			}, { once: true });
			win.document.activeElement.blur();
			win.app.map.focus();
		});
		cy.cGet('#clipboard-area').should('have.focus');
		cy.then(function () {
			expect(atFocus, 'the line at the focus, before its report').to.not.contain(FIRST);
			expect(win.app.map._textInput._holdsFirstFocus, 'holding').to.equal(false);
			a11yHelper.waitForDelayedMessages(win);
		});
		cy.then(function () {
			delete win.app.map._docLayer._onMessage;
		});
		cy.cGet('#readable-content').should('contain.text', FIRST);
	});

	it('a focus from another element is given at once', function () {
		cy.then(function () {
			replaceEditable();
			win.document.getElementById('Home-tab-label').focus();
			win.app.map.focus();
			expect(win.document.activeElement, 'the focus').to.equal(getEditable());
		});
	});

	it('with an on-screen keyboard, a focus is given at once', function () {
		cy.then(function () {
			replaceEditable();
			win.document.activeElement.blur();
			const keyboard = cy.stub(win.keyboard, 'guessOnscreenKeyboard').returns(true);
			win.app.map.focus();
			keyboard.restore();
			expect(win.document.activeElement, 'the focus').to.equal(getEditable());
		});
	});

	it('in view mode, a focus is given at once', function () {
		cy.then(function () {
			replaceEditable();
			win.document.activeElement.blur();
			const editMode = cy.stub(win.app.map, 'isEditMode').returns(false);
			win.app.map.focus();
			editMode.restore();
			const map = win.document.getElementById('map');
			expect(win.document.activeElement, 'the focus').to.equal(map);
			win.app.map.focus();
		});
		cy.cGet('#clipboard-area').should('have.focus');
	});

	it('a held focus is not given once another element has the focus', function () {
		let tab;
		cy.then(function () {
			replaceEditable();
			win.document.activeElement.blur();
			win.app.map.focus();
			tab = win.document.getElementById('Home-tab-label');
			tab.focus();
		});
		cy.wrap(null).should(function () {
			expect(win.app.map._textInput._holdsFirstFocus, 'holding').to.equal(false);
		});
		cy.then(function () {
			expect(win.document.activeElement, 'the focus').to.equal(tab);
			win.app.map.focus();
		});
		cy.cGet('#clipboard-area').should('have.focus');
	});

	// last: the caret moves to the next paragraph
	it('the report of a caret move gives a held focus', function () {
		let atFocus;
		cy.then(function () {
			a11yHelper.delayMessages(win, ['a11yfocusedparagraph:'], 3000);
			replaceEditable();
			getEditable().addEventListener('focus', function () {
				atFocus = getEditable().textContent;
			}, { once: true });
			win.document.activeElement.blur();
			win.app.map.focus();
			win.app.map.sendUnoCommand('.uno:GoDown');
		});
		// before the delayed answer, and before the 2 s release
		cy.cGet('#clipboard-area', { timeout: 1500 }).should('have.focus');
		cy.then(function () {
			expect(atFocus, 'the line at the focus').to.contain('Apples');
			a11yHelper.waitForDelayedMessages(win);
		});
	});
});
