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

	it('the element with the caret stays, emptied, until Orca has handled the move', function () {
		helper.typeIntoDocument('{downarrow}{downarrow}');
		cy.then(function () {
			return helper.processToIdle(win);
		});

		// Orca, when the element with the caret goes away on Up, moves out of the editable
		let atFill = null;
		let observer;
		let old;
		cy.cGet('#clipboard-area ins').should('have.text', 'Another verse').then(function ($ins) {
			old = $ins[0];
			const paragraph = win.document.getElementById('readable-content');
			observer = new win.MutationObserver(function () {
				if (atFill === null && paragraph.textContent.includes('Keep fresh'))
					atFill = { kept: old.isConnected, text: old.textContent,
						last: paragraph.lastChild === old };
			});
			observer.observe(paragraph, { childList: true, subtree: true });
		});

		helper.typeIntoDocument('{uparrow}');
		cy.cGet('#clipboard-area').should('contain.text', 'Keep fresh and lazy then warm end.');
		cy.then(function () {
			observer.disconnect();
			expect(atFill, 'the old insertion as the new paragraph came')
				.to.deep.equal({ kept: true, text: '', last: true });
		});
		cy.wrap(null).should(function () {
			expect(old.isConnected, 'the old insertion gone a moment later, with no key')
				.to.equal(false);
		});
	});

	it('a line move leaves the editable\'s own children alone', function () {
		// Orca caches the editable's relations when its children change on their own
		const changed = [];
		let observer;
		cy.then(function () {
			const area = win.document.getElementById('clipboard-area');
			observer = new win.MutationObserver(function (records) {
				changed.push(records.length + ' at "' + area.textContent.slice(0, 20) + '"');
			});
			observer.observe(area, { childList: true });
		});
		helper.typeIntoDocument('{downarrow}');
		cy.cGet('#clipboard-area ins').should('have.text', 'Another verse');
		helper.typeIntoDocument('{uparrow}');
		cy.cGet('#clipboard-area').should('contain.text', 'Keep fresh and lazy then warm end.');
		// the insertion kept from "Another verse" goes too
		cy.cGet('#clipboard-area ins').should('have.length', 1);
		cy.then(function () {
			observer.disconnect();
			expect(changed, 'changes of the editable\'s children').to.be.empty;
		});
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

	it('Down fills the editable at once, also onto an insertion', function () {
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

		// Orca would read the line for the emptying, then again for the caret's move
		helper.typeIntoDocument('{downarrow}');
		cy.cGet('#clipboard-area').should('contain.text', 'Keep fresh');
		helper.typeIntoDocument('{downarrow}');
		cy.cGet('#clipboard-area ins').should('have.text', 'Another verse');
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
		cy.then(function () {
			observer.disconnect();
			expect(emptied, 'the editable emptied').to.equal(0);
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
		let atFill = null;
		let observer;
		cy.cGet('#clipboard-area ins').then(function ($insertion) {
			const paragraph = win.document.getElementById('readable-content');
			observer = new win.MutationObserver(function () {
				if (atFill === null && paragraph.querySelector(':scope > br')) {
					atFill = { kept: $insertion[0].isConnected,
						text: $insertion[0].textContent,
						last: paragraph.lastChild.contains($insertion[0]) };
				}
			});
			observer.observe(paragraph, { childList: true, subtree: true });
		});
		helper.typeIntoDocument('{downarrow}');
		cy.cGet('#clipboard-area').should(function ($area) {
			expect($area.text(), 'the empty paragraph').to.equal('');
			const line = $area.find('#readable-content > br');
			expect(line, 'the line in the paragraph\'s element').to.have.length(1);
			const selection = win.getSelection();
			expect(selection.focusNode, 'the caret in the paragraph\'s element')
				.to.equal(line[0].parentNode);
			expect(selection.focusOffset, 'before the line').to.equal(0);
		});
		cy.then(function () {
			observer.disconnect();
			expect(atFill, 'the insertion left, emptied, after the line as it came')
				.to.deep.equal({ kept: true, text: '', last: true });
		});

		// And Delete joins the next paragraph, as in any empty paragraph
		helper.typeIntoDocument('{del}');
		cy.cGet('#clipboard-area').should('have.text', 'Last paragraph');
	});
});
