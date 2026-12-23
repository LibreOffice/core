/* global describe expect it cy before require */

const helper = require('../../common/helper');
const a11yHelper = require('../../common/a11y_helper');

describe(['tagdesktop'], 'Writer comments in the list and table being edited', { testIsolation: false }, function () {
	let win;

	function detailsText(mark) {
		const ids = (mark.getAttribute('aria-details') || '').split(' ').filter(Boolean);
		expect(ids, 'the targets').to.have.length(1);
		const target = win.document.getElementById(ids[0]);
		expect(target, 'the target').to.not.equal(null);
		expect(target.getAttribute('role'), 'the role of the target').to.equal('comment');
		return target.innerText.replace(/\s+/g, ' ').trim();
	}

	function expectComment(selector, lineSelector, details) {
		cy.cGet(selector + ' [role="mark"]').should(function ($marks) {
			expect($marks, 'the marks').to.have.length(1);
			expect($marks.attr('aria-roledescription'), 'the role read').to.equal('Comment');
			expect(detailsText($marks[0]), 'the details').to.equal(details);
		});
		cy.waitUntil(function () {
			return a11yHelper.getAXNodesWithin(selector).then(function (nodes) {
				return nodes.filter(function (node) {
					return !node.ignored && node.role === 'mark';
				}).length === 1;
			});
		});
		a11yHelper.getAXNodesWithin(selector).then(function (nodes) {
			const anchors = nodes.filter(function (node) {
				return !node.ignored && node.role === 'StaticText' && (node.name || '').includes('\ufffc');
			});
			expect(anchors.length, 'texts read as an embedded object').to.equal(0);
		});
		cy.cGet(selector + ' [role="mark"]').invoke('attr', 'aria-details').then(function (id) {
			return a11yHelper.getAXNodesWithin('#' + id);
		}).then(function (nodes) {
			const names = nodes.filter(function (node) {
				return !node.ignored && node.role === 'comment';
			}).map(function (node) {
				return node.name;
			});
			expect(names, 'the name a reader gives of the details').to.deep.equal([details]);
		});
		const line = selector + ' ' + lineSelector + ':has([role="mark"])';
		a11yHelper.getAXNodesWithin(line).then(function (nodes) {
			const ids = nodes[0].properties.details || [];
			if (!win.L.Browser.win) {
				expect(ids, 'the details of the line, which Orca would announce twice').to.have.length(0);
				return;
			}
			expect(ids, 'the details of the line, which NVDA+D reads away from the mark').to.have.length(1);
			cy.cGet('#' + ids[0]).should(function ($target) {
				expect($target.attr('role'), 'the role of the target').to.equal('comment');
				expect($target[0].innerText.replace(/\s+/g, ' ').trim(), 'the details of the line').to.equal(details);
				expect($target.attr('aria-labelledby'), 'a name Orca would read again').to.equal(undefined);
			});
		});
	}

	function moveTo(keys, text) {
		helper.typeIntoDocument('{ctrl}{home}' + keys);
		cy.then(function () {
			return a11yHelper.processToIdleWithA11yContext(win);
		});
		cy.cGet('#readable-content').should('contain.text', text);
	}

	before(function () {
		helper.setupAndLoadDocument('writer/comment_context.fodt');

		cy.getFrameWindow().then(function (frameWindow) {
			win = frameWindow;
		});

		cy.then(function () {
			win.app.map.setAccessibilityState(true);
			return helper.processToIdle(win);
		});
	});

	function onPlatforms(test) {
		[false, true].forEach(function (onWindows) {
			let platform;
			cy.then(function () {
				platform = win.L.Browser.win;
				win.L.Browser.win = onWindows;
			});
			test();
			cy.then(function () {
				win.L.Browser.win = platform;
			});
		});
	}

	it('a comment in a paragraph around the caret is marked with its details', function () {
		onPlatforms(function () {
			moveTo('{downarrow}', 'First item');
			expectComment('#a11y-context-before', '>', 'Dave About the first paragraph.');
		});
	});

	it('a comment in another item of the list is marked with its details', function () {
		onPlatforms(function () {
			moveTo('{downarrow}', 'First item');
			expectComment('#a11y-context-list-after', 'li', 'Alice About the second item.');
		});
	});

	it('a comment in another cell of the table is marked with its details', function () {
		onPlatforms(function () {
			moveTo('{downarrow}{downarrow}{downarrow}', 'First cell');
			expectComment('#a11y-context-table', 'td', 'Bob About the second cell.');
		});
	});
});
