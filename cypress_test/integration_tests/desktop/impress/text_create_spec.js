/* -*- js-indent-level: 8 -*- */
/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');

// Making a text box or a shape on a vector slide and typing into it at once, on a slow
// connection. The slide has a rectangle and a polygon, and the lower part of it is empty.
describe(['tagdesktop'], 'Typing into a text box or a shape made on a vector slide', function() {

	// How long each message takes on its way, in milliseconds: a round trip takes twice that,
	// longer than the checks of what shows before the answer wait.
	var delay = 2000;

	beforeEach(function() {
		cy.viewport(1920, 1080);
		var path = helper.setupDocument('impress/path_points.fodp');
		helper.loadDocument(path, true, undefined, undefined, 'vector=true');
		cy.getFrameWindow().then(function(win) {
			this.win = win;
			// The usual load checks wait for tiles, which a vector view does not have.
			cy.wrap(null).should(function() {
				expect(win.app.impress.partList).to.have.length.greaterThan(0);
			});
			return helper.processToIdle(win);
		}.bind(this));
	});

	function geometry(win) {
		return win.app.sectionContainer.getSectionWithName(
			win.app.CSections.RenderGeometry.name).constructor;
	}

	// Converts a place on the page in twips to CSS pixels on the document canvas.
	function onCanvas(win, x, y) {
		var visible = win.app.activeDocument.activeLayout.viewedRectangle;
		var scale = win.app.twipsToPixels / win.app.dpiScale;
		return {
			x: x * scale - visible.pX1 / win.app.dpiScale,
			y: y * scale - visible.pY1 / win.app.dpiScale,
		};
	}

	// Drags with the left button on the document canvas from one place on the page to another,
	// in twips, in ten steps.
	function dragOnCanvas(win, fromX, fromY, toX, toY) {
		cy.then(function() {
			var from = onCanvas(win, fromX, fromY);
			var to = onCanvas(win, toX, toY);
			var drawing = cy.cGet('#document-canvas').trigger('mousedown', from.x, from.y,
				{ button: 0, buttons: 1 });
			for (var step = 1; step <= 10; ++step)
				drawing = drawing.trigger('mousemove', from.x + step / 10 * (to.x - from.x),
					from.y + step / 10 * (to.y - from.y), { button: 0, buttons: 1 });
			drawing.trigger('mouseup', to.x, to.y, { button: 0, buttons: 0 });
		});
	}

	// Clicks with the left button on the document canvas at a place on the page, in twips, as a
	// mouse does: the press, the release, and the click that the browser fires after them.
	function clickOnCanvas(win, x, y) {
		cy.then(function() {
			var at = onCanvas(win, x, y);
			cy.cGet('#document-canvas').click(at.x, at.y);
		});
	}

	// The text in the entry of this view's edit, or null while it edits no text.
	function editedText(win) {
		var data = geometry(win).currentPart();
		var viewId = win.app.map._docLayer._viewId;
		var text = null;
		var collect = function(primitives) {
			(primitives || []).forEach(function(primitive) {
				if (primitive.type === 'textSimplePortion')
					text += primitive.text;
				collect(primitive.children);
			});
		};
		data.objects.forEach(function(object) {
			if (object.kind === 'texteditoverlay' && object.viewId === viewId) {
				text = '';
				collect(object.primitives);
			}
		});
		return text;
	}

	function selected(win) {
		return win.eval('GraphicSelection').selectedObjectIDs;
	}

	// The mode for a text box is on, and the engine told how a new text looks.
	function startTheTextMode(win) {
		cy.then(function() {
			win.eval('ClassicCreateContext.start(ClassicCreateContext.text)');
		});
		cy.wrap(null).should(function() {
			var look = win.eval('ClassicTextCreateContext.look()');
			expect(look && look.edit && look.grows, 'the look of a text').to.be.ok;
		});
	}

	// Presses a key in the document, as the keyboard does.
	function pressKey(win, key, keyCode) {
		cy.then(function() {
			var target = win.document.querySelector('div.clipboard');
			['keydown', 'keyup'].forEach(function(type) {
				target.dispatchEvent(new win.KeyboardEvent(type, { key: key, code: key,
					keyCode: keyCode, bubbles: true, cancelable: true }));
			});
		});
	}

	// How far the middle of the text typed in this view's edit lies from the middle of the box
	// of that object, across, in twips: the text runs from its start to the caret after it.
	function offTheMiddle(win, objectId) {
		var data = geometry(win).currentPart();
		var edit = data.objects.get(-2 - win.app.map._docLayer._viewId);
		var start = null;
		var find = function(primitives) {
			(primitives || []).forEach(function(primitive) {
				if (primitive.type === 'textSimplePortion' && start === null)
					start = primitive.matrix[4];
				find(primitive.children);
			});
		};
		find(edit.primitives);
		var box = geometry(win).boxOf(objectId);
		var end = win.app.file.textCursor.rectangle.x1;
		return Math.abs((start + end) / 2 - (box.minX + box.maxX) / 2);
	}

	// The messages both ways take the delay from now on.
	function slowDown(win) {
		cy.then(function() {
			win.app.socket.enableMessageDelay(delay);
		});
	}

	// The text typed shows in a text taken as made here, with the caret in it, before the engine
	// can have answered; once the answers come in, the engine made the text under the same id,
	// with that text in it.
	function typeAndCheck(win, width) {
		var made;
		cy.wrap(null, { timeout: delay }).should(function() {
			expect(selected(win), 'the text made').to.have.length(1);
			var box = geometry(win).boxOf(selected(win)[0]);
			expect(box.width, 'the width of the text').to.be.within(width[0], width[1]);
			expect(win.app.file.textCursor.visible, 'the caret').to.equal(true);
			expect(editedText(win), 'the text of the edit').to.equal('');
			made = selected(win)[0];
		});
		helper.typeIntoDocument('Hi');
		cy.wrap(null, { timeout: delay }).should(function() {
			expect(editedText(win), 'the text typed').to.equal('Hi');
		});

		cy.then(function() {
			win.app.socket.disableMessageDelay();
			return helper.processToIdle(win);
		});
		cy.wrap(null).should(function() {
			var edit = geometry(win).currentPart().objects.get(-2 - win.app.map._docLayer._viewId);
			expect(edit && edit.parent, 'the text the engine edits').to.equal(made);
			expect(editedText(win), 'the text the engine has').to.equal('Hi');
		});
	}

	it('A text dragged out is edited at once, and what is typed shows before the engine answers.', function() {
		var win = this.win;
		startTheTextMode(win);
		slowDown(win);

		// from 3 cm to 8 cm across at 11 cm down, in the empty part of the slide: a flat drag
		// sets the width of the text
		dragOnCanvas(win, 1701, 6236, 4535, 6236);

		// the drag snaps, so the width is near the one dragged
		typeAndCheck(win, [2400, 3300]);
	});

	it('Typing on a shape dragged out edits it at once, and what is typed shows before the engine answers.', function() {
		var win = this.win;
		cy.then(function() {
			win.eval('ClassicCreateContext.start("BasicShapes.rectangle")');
		});
		cy.wrap(null).should(function() {
			var look = win.eval('ClassicShapeCreateContext.knownLook("BasicShapes.rectangle")');
			expect(look && look.edit, 'the look of the rectangle').to.be.ok;
		});
		slowDown(win);

		// from 3 cm by 11 cm to 8 cm by 12 cm, in the empty part of the slide
		var made;
		dragOnCanvas(win, 1701, 6236, 4535, 6803);
		cy.wrap(null, { timeout: delay }).should(function() {
			expect(selected(win), 'the shape made').to.have.length(1);
			expect(win.app.file.textCursor.visible, 'the caret').to.equal(false);
			made = selected(win)[0];
		});

		helper.typeIntoDocument('Hi');
		cy.wrap(null, { timeout: delay }).should(function() {
			expect(win.app.file.textCursor.visible, 'the caret').to.equal(true);
			expect(editedText(win), 'the text typed').to.equal('Hi');
			var edit = geometry(win).currentPart().objects.get(-2 - win.app.map._docLayer._viewId);
			expect(edit.parent, 'the shape edited').to.equal(made);
			// the text is centred in the shape, as the engine centres it
			expect(offTheMiddle(win, made), 'the text off the middle of the shape').to.be.below(30);
		});

		cy.then(function() {
			win.app.socket.disableMessageDelay();
			return helper.processToIdle(win);
		});
		cy.wrap(null).should(function() {
			var edit = geometry(win).currentPart().objects.get(-2 - win.app.map._docLayer._viewId);
			expect(edit && edit.parent, 'the shape the engine edits').to.equal(made);
			expect(editedText(win), 'the text the engine has').to.equal('Hi');
		});
	});

	it('A shape whose look is not known yet is selected at once and moves before the engine answers.', function() {
		var win = this.win;
		// the look is asked for when the mode starts, and the delay keeps it away until after
		// the drag
		slowDown(win);
		cy.then(function() {
			win.eval('ClassicCreateContext.start("BasicShapes.ellipse")');
		});

		var made;
		var madeAt;
		dragOnCanvas(win, 1701, 6236, 4535, 6803);
		cy.wrap(null, { timeout: delay }).should(function() {
			expect(selected(win), 'the shape made').to.have.length(1);
			made = selected(win)[0];
			madeAt = geometry(win).boxOf(made);
		});

		for (var press = 0; press < 5; ++press)
			pressKey(win, 'ArrowRight', 39);
		cy.wrap(null, { timeout: delay }).should(function() {
			expect(geometry(win).boxOf(made).minX - madeAt.minX, 'the move').to.be.above(100);
		});
		helper.typeIntoDocument('Hi');

		// once the engine answered, the shape stands where it was moved, with what was typed
		cy.then(function() {
			win.app.socket.disableMessageDelay();
			return helper.processToIdle(win);
		});
		cy.wrap(null).should(function() {
			expect(geometry(win).boxOf(made).minX - madeAt.minX, 'the move').to.be.above(100);
			var edit = geometry(win).currentPart().objects.get(-2 - win.app.map._docLayer._viewId);
			expect(edit && edit.parent, 'the shape the engine edits').to.equal(made);
			expect(editedText(win), 'the text the engine has').to.equal('Hi');
		});
	});

	it('Typing on a shape moved since it was dragged out edits it where it is now.', function() {
		var win = this.win;
		cy.then(function() {
			win.eval('ClassicCreateContext.start("BasicShapes.rectangle")');
		});
		cy.wrap(null).should(function() {
			var look = win.eval('ClassicShapeCreateContext.knownLook("BasicShapes.rectangle")');
			expect(look && look.edit, 'the look of the rectangle').to.be.ok;
		});
		slowDown(win);

		var made;
		var madeAt;
		dragOnCanvas(win, 1701, 6236, 4535, 6803);
		cy.wrap(null, { timeout: delay }).should(function() {
			expect(selected(win), 'the shape made').to.have.length(1);
			made = selected(win)[0];
			madeAt = geometry(win).boxOf(made);
		});

		// the arrow keys move the shape before the engine answers
		for (var press = 0; press < 5; ++press)
			pressKey(win, 'ArrowRight', 39);
		cy.wrap(null, { timeout: delay }).should(function() {
			expect(geometry(win).boxOf(made).minX - madeAt.minX, 'the move').to.be.above(100);
		});

		helper.typeIntoDocument('Hi');
		cy.wrap(null, { timeout: delay }).should(function() {
			expect(editedText(win), 'the text typed').to.equal('Hi');
			// the text is centred in the shape, where it stands now
			expect(offTheMiddle(win, made), 'the text off the middle of the shape').to.be.below(30);
		});
	});

	it('A text clicked is edited at once, and what is typed shows before the engine answers.', function() {
		var win = this.win;
		startTheTextMode(win);
		slowDown(win);

		clickOnCanvas(win, 1701, 6236);

		// a clicked text starts narrow and grows with what is typed
		typeAndCheck(win, [1, 1000]);
	});

	// Turns the mode for a text box on, makes a text with the gesture in make and types into it,
	// then checks that the engine has the text with what was typed.
	function keptByTheEngine(win, make) {
		var manager;
		var entryId;
		cy.then(function() {
			manager = win.eval('RenderManager').ensureInstance();
			entryId = -2 - win.app.map._docLayer._viewId;
		});
		startTheTextMode(win);
		make();

		var made;
		cy.wrap(null).should(function() {
			expect(selected(win), 'the text made').to.have.length(1);
			expect(win.app.file.textCursor.visible, 'the caret').to.equal(true);
			made = selected(win)[0];
		});
		helper.typeIntoDocument('Hi');
		cy.wrap(null).should(function() {
			expect(editedText(win), 'the text typed').to.equal('Hi');
		});

		// The client shows the new text and its edit before the engine reports them, and drops
		// them where no report comes within its wait. Once neither is waiting any more, the
		// part is asked for whole, so what is checked is the engine's copy of the slide.
		cy.then(function() {
			return helper.processToIdle(win);
		});
		cy.wrap(null).should(function() {
			expect(win.eval('RenderManager').editAwaitsTheEngine(), 'the edit waits for the engine')
				.to.equal(false);
			expect(manager._isProvisional(made), 'the text waits for the engine').to.equal(false);
			expect(manager._isProvisional(entryId), 'the edit is the client\'s own').to.equal(false);
		});
		var before;
		cy.then(function() {
			before = geometry(win).currentPart();
			manager._askHeldPartsAgain();
		});
		cy.wrap(null).should(function() {
			expect(geometry(win).currentPart() !== before, 'the slide from the engine').to.equal(true);
		});

		cy.wrap(null).should(function() {
			var data = geometry(win).currentPart();
			expect(data.objects.has(made), 'the text made is on the slide').to.equal(true);
			var edit = data.objects.get(entryId);
			expect(edit && edit.parent, 'the text the engine edits').to.equal(made);
			expect(editedText(win), 'the text the engine has').to.equal('Hi');
		});
	}

	it('A text clicked keeps what is typed in it once the engine has answered.', function() {
		var win = this.win;
		keptByTheEngine(win, function() {
			clickOnCanvas(win, 1701, 6236);
		});
	});

	it('A text clicked on an object is made on top of it, and keeps what is typed in it.', function() {
		var win = this.win;
		// at 4 cm across and 6 cm down, inside the rectangle
		var under;
		cy.then(function() {
			under = geometry(win).objectIdAt(2268, 3402);
			expect(under, 'the rectangle under the click').to.not.equal(undefined);
		});
		keptByTheEngine(win, function() {
			clickOnCanvas(win, 2268, 3402);
		});
		cy.wrap(null).should(function() {
			expect(selected(win)[0], 'the text made').to.not.equal(under);
			expect(geometry(win).currentPart().objects.has(under), 'the rectangle').to.equal(true);
		});
	});

	it('A text dragged out keeps what is typed in it once the engine has answered.', function() {
		var win = this.win;
		// from 3 cm to 8 cm across at 11 cm down, in the empty part of the slide
		keptByTheEngine(win, function() {
			dragOnCanvas(win, 1701, 6236, 4535, 6236);
		});
	});
});
