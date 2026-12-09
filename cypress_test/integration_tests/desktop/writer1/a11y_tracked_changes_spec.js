/* global describe expect it cy before require */

const helper = require('../../common/helper');
const a11yHelper = require('../../common/a11y_helper');

describe(['tagdesktop'], 'Tracked changes for the reader', { testIsolation: false }, function () {
	let win;

	before(function () {
		helper.setupAndLoadDocument('writer/a11y_tracked_changes.fodt', false, false, undefined, 'vector=false');

		cy.getFrameWindow().then(function (frameWindow) {
			win = frameWindow;
		});

		cy.then(function () {
			win.app.map.setAccessibilityState(true);
			return helper.processToIdle(win);
		});

		// into the paragraph with the changes
		helper.typeIntoDocument('{ctrl}{home}');
		helper.typeIntoDocument('{downarrow}');
		cy.then(function () {
			return helper.processToIdle(win);
		});
	});

	it('an insertion, a deletion and an attribute change are marked as such', function () {
		cy.cGet('#clipboard-area').should(function ($area) {
			expect($area.text(), 'the paragraph text')
				.to.contain('Keep fresh and lazy then warm end.');
			expect($area.find('ins').text(), 'the insertion').to.equal('fresh');
			expect($area.find('del').text(), 'the deletion').to.equal('lazy ');
			const $format = $area.find('span[aria-description="Formatting changed"]');
			expect($format.text(), 'the attribute change').to.equal('warm');
			expect($format.attr('role'), 'its role').to.be.undefined;
		});
		// the accessibility tree follows the DOM later
		cy.waitUntil(function () {
			return a11yHelper.getAXNodesWithin('#clipboard-area').then(function (nodes) {
				const shown = nodes.filter(function (node) { return !node.ignored; });
				const roles = shown.map(function (node) { return node.role; });
				const descriptions = shown.map(function (node) { return node.description; });
				return roles.includes('insertion') && roles.includes('deletion')
					&& descriptions.includes('Formatting changed');
			});
		});
	});

	it('the paragraph after the caret has its changes marked too', function () {
		helper.typeIntoDocument('{uparrow}');
		cy.then(function () {
			return helper.processToIdle(win);
		});
		cy.cGet('#a11y-context-after').should(function ($after) {
			const $paragraphs = $after.children();
			expect($paragraphs.eq(0).find('ins').text(), 'the insertion').to.equal('fresh');
			expect($paragraphs.eq(0).find('del').text(), 'the deletion').to.equal('lazy ');
			expect($paragraphs.eq(1).find('ins').text(), 'the paragraph inserted whole')
				.to.equal('Another verse');
		});
	});

	it('the element with the caret stays until the next key', function () {
		helper.typeIntoDocument('{downarrow}{downarrow}');
		cy.then(function () {
			return helper.processToIdle(win);
		});

		// Orca, when the element with the caret goes away on Up, moves out of the editable
		const early = [];
		let removed = 0;
		let observer;
		let old;
		cy.cGet('#clipboard-area ins').should('have.text', 'Another verse').then(function ($ins) {
			old = $ins[0];
			const area = win.document.getElementById('clipboard-area');
			let shown = false;
			observer = new win.MutationObserver(function () {
				if (!shown && area.textContent.includes('Keep fresh')) {
					shown = true;
					if (!$ins[0].isConnected)
						early.push('removed before the new paragraph was shown');
				}
				if ($ins[0].isConnected || removed)
					return;
				++removed;
				const caret = win.getSelection().focusNode;
				if (!area.textContent.includes('Keep fresh and lazy then warm end.')
					|| !area.contains(caret))
					early.push(area.textContent);
			});
			observer.observe(area, { childList: true, subtree: true });
		});
		// the spacer stays last while it is kept
		let spacerObserver;
		cy.cGet('#clipboard-area').then(function ($area) {
			const area = $area[0];
			spacerObserver = new win.MutationObserver(function () {
				if (area.lastChild && area.lastChild.id !== 'post-space')
					early.push('after the post-space: ' + area.lastChild.nodeName);
			});
			spacerObserver.observe(area, { childList: true });
		});

		helper.typeIntoDocument('{uparrow}');
		cy.cGet('#clipboard-area').should('contain.text', 'Keep fresh and lazy then warm end.');
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
		cy.then(function () {
			// Without the fix, it was removed two frames after the new paragraph.
			expect(old.isConnected, 'the old insertion kept').to.equal(true);
			expect(old.textContent, 'the old insertion emptied').to.equal('');
		});
		helper.typeIntoDocument('{home}');
		cy.wrap(null).should(function () {
			expect(removed, 'the old insertion removed').to.be.greaterThan(0);
		});
		cy.then(function () {
			observer.disconnect();
			spacerObserver.disconnect();
			expect(early, 'removed before the caret was in the new paragraph').to.be.empty;
		});
	});

	it('a line move drops the kept element together with the paragraph it leaves', function () {
		// Orca caches the editable's relations when the kept element goes alone
		let textAtRemoval;
		let observer;
		const keepInsertion = function () {
			helper.typeIntoDocument('{uparrow}');
			cy.cGet('#clipboard-area').should('contain.text', 'Keep fresh and lazy then warm end.');
			cy.then(function () {
				return a11yHelper.processToIdleWithA11yContext(win);
			});
			cy.then(function () {
				const kept = win.app.map._textInput._keptElements;
				expect(kept, 'the insertion kept').to.be.an('array');
				const old = kept[kept.length - 1];
				const area = win.document.getElementById('clipboard-area');
				textAtRemoval = undefined;
				observer = new win.MutationObserver(function () {
					if (textAtRemoval === undefined && !old.isConnected)
						textAtRemoval = area.textContent;
				});
				observer.observe(area, { childList: true, subtree: true });
			});
		};
		const waitForRemoval = function () {
			cy.wrap(null).should(function () {
				expect(textAtRemoval, 'the text as the kept insertion went').to.be.a('string');
			});
			cy.then(function () {
				observer.disconnect();
			});
		};

		helper.typeIntoDocument('{downarrow}');
		cy.cGet('#clipboard-area ins').should('have.text', 'Another verse');
		keepInsertion();
		helper.typeIntoDocument('{downarrow}');
		cy.cGet('#clipboard-area ins').should('have.text', 'Another verse');
		waitForRemoval();
		cy.then(function () {
			// Without the fix, it went at the key, with the old paragraph still there.
			expect(textAtRemoval, 'the text as the kept insertion went').to.contain('Another verse')
				.and.not.contain('Keep fresh');
		});

		// the Ctrl of Ctrl+End comes as a key of its own
		keepInsertion();
		helper.typeIntoDocument('{ctrl}{end}');
		cy.cGet('#clipboard-area').should('contain.text', 'Last paragraph');
		waitForRemoval();
		cy.then(function () {
			// Without the fix, it went at the Ctrl key; here the editable is emptied for plain text
			// first, and it goes then.
			expect(textAtRemoval, 'the text as the kept insertion went')
				.to.not.contain('Keep fresh');
		});

		// back in the paragraph with the changes
		helper.typeIntoDocument('{ctrl}{home}');
		helper.typeIntoDocument('{downarrow}');
		cy.cGet('#clipboard-area').should('contain.text', 'Keep fresh and lazy then warm end.');
	});

	it('the type, the author and the time of a change are its details', function () {
		// back in the paragraph with the changes
		cy.cGet('#clipboard-area').should(function ($area) {
			const check = function (selector, start, author) {
				const id = $area.find(selector).attr('aria-details');
				expect(id, 'the details of ' + selector).to.match(/^a11y-change-/);
				const target = win.document.getElementById(id);
				expect(target, 'the target of ' + selector).to.exist;
				expect(target.textContent, 'the details of ' + selector)
					.to.match(new RegExp('^' + start + ', ' + author + ', .*2026'));
			};
			check('ins', 'Insertion', 'Ann');
			check('del', 'Deletion', 'Ben');
			check('span[aria-description="Formatting changed"]', 'Formatting changed', 'Ann');
		});
	});

	it('a move to the next or the previous change announces the change reached', function () {
		helper.typeIntoDocument('{ctrl}{home}');
		cy.then(function () {
			return helper.processToIdle(win);
		});
		const expectStatus = function (pattern) {
			cy.cGet('#a11y-jump-status').should(function ($status) {
				expect($status.text(), 'the status message').to.match(pattern);
			});
		};
		helper.typeIntoDocument('{ctrl}{alt}{shift}{pagedown}');
		expectStatus(/^Insertion, Ann, .*2026.*: fresh$/);
		helper.typeIntoDocument('{ctrl}{alt}{shift}{pagedown}');
		expectStatus(/^Deletion, Ben, .*2026.*: lazy $/);
		helper.typeIntoDocument('{ctrl}{alt}{shift}{pageup}');
		expectStatus(/^Insertion, Ann, .*2026.*: fresh$/);

		// the same change reached again
		cy.then(function () {
			win.document.getElementById('a11y-jump-status').textContent = '';
		});
		helper.typeIntoDocument('{home}');
		helper.typeIntoDocument('{ctrl}{alt}{shift}{pagedown}');
		expectStatus(/^Insertion, Ann, .*2026.*: fresh$/);

		// a change in the next paragraph
		helper.typeIntoDocument('{ctrl}{alt}{shift}{pagedown}');
		helper.typeIntoDocument('{ctrl}{alt}{shift}{pagedown}');
		expectStatus(/^Formatting changed, Ann, .*2026.*: warm$/);
		helper.typeIntoDocument('{ctrl}{alt}{shift}{pagedown}');
		expectStatus(/^Insertion, Ben, .*2026.*: Another verse$/);
	});

	it('Down onto a paragraph starting with an insertion fills the editable at once', function () {
		helper.typeIntoDocument('{ctrl}{home}');
		cy.cGet('#clipboard-area').should('have.text', 'First paragraph');
		let emptied = 0;
		let observer;
		cy.cGet('#clipboard-area').then(function ($area) {
			observer = new win.MutationObserver(function () {
				if ($area[0].textContent === '')
					++emptied;
			});
			observer.observe($area[0], { childList: true, subtree: true, characterData: true });
		});

		// a paragraph starting with plain text, emptied first for Orca to hear it whole
		helper.typeIntoDocument('{downarrow}');
		cy.cGet('#clipboard-area').should('contain.text', 'Keep fresh');
		cy.then(function () {
			expect(emptied, 'the editable emptied for plain text').to.be.greaterThan(0);
			emptied = 0;
		});

		// Orca would read the line for the emptying, then again for the caret in the insertion
		helper.typeIntoDocument('{downarrow}');
		cy.cGet('#clipboard-area ins').should('have.text', 'Another verse');
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
		cy.then(function () {
			observer.disconnect();
			// Without the fix, the editable was emptied first here too.
			expect(emptied, 'the editable emptied for the insertion').to.equal(0);
			const inside = win.document.querySelector('#clipboard-area ins')
				.contains(win.getSelection().focusNode);
			expect(inside, 'the caret in the insertion').to.equal(true);
		});
	});

	it('an empty paragraph reached by Down keeps a line for the caret', function () {
		helper.typeIntoDocument('{ctrl}{home}');
		helper.typeIntoDocument('{downarrow}{downarrow}');
		cy.cGet('#clipboard-area ins').should('have.text', 'Another verse');

		// Orca, with no line in the editable, leaves focus mode as the insertion goes away
		helper.typeIntoDocument('{downarrow}');
		cy.cGet('#clipboard-area').should(function ($area) {
			expect($area.text(), 'the empty paragraph').to.equal('');
			// Without the fix, there were only the two spacers.
			expect($area.children('br'), 'the line').to.have.length(1);
			const selection = win.getSelection();
			expect(selection.focusNode, 'the caret in the editable').to.equal($area[0]);
			expect(selection.focusOffset, 'before the line').to.equal(1);
		});

		// And Delete joins the next paragraph, as in any empty paragraph
		helper.typeIntoDocument('{del}');
		cy.cGet('#clipboard-area').should('have.text', 'Last paragraph');
	});
});
