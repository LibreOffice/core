/* global describe expect it cy before require */

const helper = require('../../common/helper');

describe(['tagdesktop'], 'Writer comment anchors where an image is anchored, for the reader',
	{ testIsolation: false }, function () {
	let win;

	function processToIdle() {
		cy.then(function () {
			return helper.processToIdle(win);
		});
	}

	// the anchor of the comment is an element of its own, right after the image
	function expectImageThenAnchor(imageName) {
		cy.cGet('#clipboard-area').should(function ($area) {
			const $anchors = $area.find('[data-comment-anchor]');
			expect($anchors, 'the comment anchors').to.have.length(1);
			expect($area.find('[data-anchored="true"]'), 'the anchored images').to.have.length(1);
			const before = $anchors[0].previousElementSibling;
			expect(before && before.dataset.anchored, 'an anchored image before the anchor')
				.to.equal('true');
			expect(before.getAttribute('aria-label'), 'the image').to.equal(imageName);
		});
	}

	before(function () {
		helper.setupAndLoadDocument('writer/a11y_anchored_image_comment.fodt', false, false,
			undefined, 'vector=false');

		cy.getFrameWindow().then(function (frameWindow) {
			win = frameWindow;
		});

		cy.then(function () {
			win.app.map.setAccessibilityState(true);
			return helper.processToIdle(win);
		});

		helper.typeIntoDocument('{ctrl}{home}');
		processToIdle();
	});

	it('a range ending where an image is anchored keeps its anchor', function () {
		expectImageThenAnchor('A blue square');
	});

	// images anchored where a comment starts
	it('a point comment where an image is anchored keeps its anchor', function () {
		helper.typeIntoDocument('{downarrow}');
		processToIdle();
		expectImageThenAnchor('A green square');
	});

	it('a comment starting a paragraph an image is anchored to keeps its anchor', function () {
		helper.typeIntoDocument('{downarrow}');
		processToIdle();
		expectImageThenAnchor('An orange square');
	});

	it('around the caret, no anchor reads as an object and every image stays', function () {
		helper.typeIntoDocument('{downarrow}');
		processToIdle();
		cy.cGet('#a11y-context-before').should(function ($before) {
			const text = $before.text();
			expect(text, 'the paragraphs before').to.contain('words');
			expect(text, 'the paragraphs before').to.contain('Beside');
			expect(text.includes('\ufffc'), 'an object character').to.equal(false);
			expect($before.find('[data-anchored="true"]'), 'the anchored images').to.have.length(3);
		});
	});
});
