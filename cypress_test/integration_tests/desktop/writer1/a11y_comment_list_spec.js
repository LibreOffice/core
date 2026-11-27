/* global describe expect it cy before require */

const helper = require('../../common/helper');
const a11yHelper = require('../../common/a11y_helper');

describe(['tagdesktop'], 'Writer comments of the whole document for the reader', { testIsolation: false }, function () {
	let win;

	function move(keys) {
		helper.typeIntoDocument(keys);
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
	}

	function panelComments() {
		const section = win.app.sectionContainer.getSectionWithName(win.app.CSections.CommentList.name);
		return section.sectionProperties.commentList.map(function (comment) {
			const data = comment.sectionProperties.data;
			return { id: data.id, author: data.author, anchorPos: data.anchorPos,
				text: comment.sectionProperties.contentText.textContent };
		});
	}

	function linkName(comment) {
		return win._('Comment by {0}: {1}').replace('{0}', function () { return comment.author; })
			.replace('{1}', function () { return comment.text; });
	}

	// null while a refill is pending, as only the refill removes a region left empty
	function linkNames(region) {
		return cy.then(function () {
			if (win.app.map._textInput._commentRegionsTimer)
				return null;
			if (!win.document.querySelector(region))
				return [];
			return a11yHelper.getAXNodesWithin(region).then(function (nodes) {
				return nodes.filter(function (node) {
					return !node.ignored && node.role === 'link';
				}).map(function (node) {
					return node.name;
				});
			});
		});
	}

	function allLinkNames() {
		let names = null;
		return cy.waitUntil(function () {
			return linkNames('#a11y-comments-above').then(function (above) {
				return linkNames('#a11y-comments-below').then(function (below) {
					names = above && below ? above.concat(below) : null;
					return names !== null;
				});
			});
		}, { timeout: 10000, interval: 200, errorMsg: 'the comment links with no refill pending' }).then(function () {
			return names;
		});
	}

	function givenIds() {
		return Array.from(win.document.querySelectorAll('[data-comment-id], [data-comment-anchor]'), function (mark) {
			return mark.dataset.commentId || mark.dataset.commentAnchor;
		});
	}

	function expectList() {
		cy.waitUntil(function () {
			return linkNames('#a11y-comments-above').then(function (above) {
				return linkNames('#a11y-comments-below').then(function (below) {
					if (!above || !below)
						return false;
					const caretY = win.app.file.textCursor.rectangle.y1;
					const away = panelComments().filter(function (comment) {
						return !givenIds().includes(String(comment.id));
					});
					let split = away.findIndex(function (comment) { return comment.anchorPos[1] >= caretY; });
					if (split < 0)
						split = away.length;
					const wantAbove = away.slice(0, split).map(linkName);
					const wantBelow = away.slice(split).map(linkName);
					return JSON.stringify([above, below]) === JSON.stringify([wantAbove, wantBelow]);
				});
			});
		}, { timeout: 10000, interval: 500, errorMsg: 'the comments away from the caret, as links on their side of it' });
	}

	function editableHasFocus() {
		cy.then(function () {
			expect(win.document.activeElement, 'the focus is back on the editable')
				.to.equal(win.document.getElementById('clipboard-area'));
		});
	}

	function expectCaretOnAnchor(comment) {
		cy.waitUntil(function () {
			const input = win.app.map._textInput;
			return win.document.querySelector('#clipboard-area [data-comment-anchor="' + comment.id + '"]') !== null
				&& input._lastCursorPosition === input.getPlainTextContent().indexOf('￼');
		}, { timeout: 10000, interval: 200, errorMsg: 'the caret on the anchor of the comment by ' + comment.author });
	}

	before(function () {
		helper.setupAndLoadDocument('writer/comment_list.fodt', false, false, undefined, 'vector=false');

		cy.getFrameWindow().then(function (frameWindow) {
			win = frameWindow;
		});

		cy.then(function () {
			win.app.map.setAccessibilityState(true);
			return a11yHelper.processToIdleWithA11yContext(win);
		});

		move('{ctrl}{home}' + '{downarrow}'.repeat(9));
		cy.cGet('#readable-content').should('contain.text', 'The middle');
	});

	it('the comments away from the caret are links on their side of it, in document order', function () {
		cy.then(function () {
			expect(panelComments().length, 'comments in the document').to.be.greaterThan(2);
			panelComments().forEach(function (comment) {
				expect(comment.text, 'the text the panel shows for the comment by ' + comment.author).to.not.equal('');
			});
			const editing = givenIds();
			expect(editing.length, 'a comment in the paragraph being edited').to.be.greaterThan(0);
			const caretY = win.app.file.textCursor.rectangle.y1;
			const away = panelComments().filter(function (comment) {
				return !editing.includes(String(comment.id));
			});
			expect(away.some(function (comment) { return comment.anchorPos[1] < caretY; }),
				'a comment away from the caret above it').to.equal(true);
			expect(away.some(function (comment) { return comment.anchorPos[1] >= caretY; }),
				'a comment away from the caret below it').to.equal(true);
		});
		expectList();
	});

	it('a comment the reader already meets is not in the list', function () {
		allLinkNames().then(function (listed) {
			const given = panelComments().filter(function (comment) {
				return givenIds().includes(String(comment.id));
			});
			expect(given.length, 'comments given around the caret').to.be.greaterThan(0);
			given.forEach(function (comment) {
				expect(listed, 'the comment by ' + comment.author + ' given around the caret')
					.to.not.include(linkName(comment));
			});
		});
	});

	it('activating a comment of the list moves the caret to its anchor', function () {
		let target;
		cy.cGet('#a11y-comments-above a').first().then(function (link) {
			target = panelComments().find(function (comment) {
				return String(comment.id) === link[0].dataset.commentLink;
			});
			link[0].click();
		});
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
		cy.then(function () {
			expectCaretOnAnchor(target);
		});
		editableHasFocus();
		expectList();
	});

	it('a comment activated from the keyboard moves the caret to its anchor', function () {
		let target;
		cy.cGet('#a11y-comments-below a').last().then(function (link) {
			target = panelComments().find(function (comment) {
				return String(comment.id) === link[0].dataset.commentLink;
			});
			link[0].focus();
		});
		cy.realPress('Enter');
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
		cy.then(function () {
			expectCaretOnAnchor(target);
		});
		editableHasFocus();
		expectList();
	});

	it('a comment still being written is not in the list', function () {
		let before;
		allLinkNames().then(function (names) {
			before = names;
		});
		cy.cGet('#Insert-tab-label').then(function ($tab) {
			if (!$tab.hasClass('selected'))
				cy.wrap($tab).click();
		});
		cy.cGet('#Insert .unoInsertAnnotation').click();
		cy.cGet('#annotation-modify-textarea-new').should('exist').type('A draft');
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
		cy.waitUntil(function () {
			const section = win.app.sectionContainer.getSectionWithName(win.app.CSections.CommentList.name);
			return section.sectionProperties.commentList.some(function (comment) {
				return comment.sectionProperties.data.id === 'new';
			});
		}, { timeout: 10000, interval: 200, errorMsg: 'the draft in the comment panel' });
		allLinkNames().then(function (names) {
			expect(names, 'the links with a draft open').to.deep.equal(before);
		});
		cy.cGet('#annotation-cancel-new').click();
		cy.cGet('#annotation-modify-textarea-new').should('not.exist');
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
	});
});
