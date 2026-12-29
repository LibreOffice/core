/* -*- js-indent-level: 8 -*- */
/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');

// A click on a selected shape with text on a vector slide. The slide holds one rectangle with a
// line of text.
describe(['tagdesktop'], 'A click on a shape with text on a vector slide', function() {

	beforeEach(function() {
		cy.viewport(1920, 1080);
		var path = helper.setupDocument('impress/shape_text_click.fodp');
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

	// The section that draws the handles of the selected object, or undefined when not exactly
	// one object is selected.
	function selectionSection(win) {
		return win.app.sectionContainer.sections.find(function(section) {
			return section.name.indexOf('selected-object-') === 0;
		});
	}

	// The id of the selected object, or undefined when none is selected.
	function selectedObject(win) {
		var section = selectionSection(win);
		return section ? section.selectedObjects()[0] : undefined;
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

	// Clicks at a place on the page, in twips. It first waits for the previous click to expire,
	// so the two are not taken as a double click.
	function clickAt(win, x, y) {
		cy.then(function() {
			return helper.waitForTimers(win, 'clicktimer');
		});
		cy.then(function() {
			var place = onCanvas(win, x, y);
			cy.cGet('#document-canvas').click(place.x, place.y);
		});
		cy.then(function() {
			return helper.processToIdle(win);
		});
	}

	// Selects an object with Tab, so the test does not depend on where a click lands. The
	// rectangle comes first and the polygon second.
	function selectByTab(win, count) {
		helper.typeIntoDocument('{esc}');
		var previous;
		for (var step = 0; step < count; ++step) {
			cy.then(function() {
				previous = selectedObject(win);
			});
			cy.realPress('Tab');
			cy.then(function() {
				return helper.processToIdle(win);
			});
			cy.wrap(null).should(function() {
				var now = selectedObject(win);
				expect(now, 'selected object').to.not.be.undefined;
				expect(now, 'selected object').to.not.equal(previous);
			});
		}
	}

	// A click that switches a mode waits as long as a click for the engine does, so the second
	// click of a double click can take it back.
	function waitForTheClick(win) {
		cy.then(function() {
			return helper.waitForTimers(win, 'selectionClick');
		});
		cy.then(function() {
			return helper.processToIdle(win);
		});
	}

	// The state is sent only when it changes, so it is not set while the glue points were never
	// shown.
	function noGluePointsShown(win) {
		cy.wrap(null).should(function() {
			expect(win.app.map['stateChangeHandler'].getItemValue('showgluepoints'), 'glue points')
				.to.not.equal('true');
		});
	}

	function geometry(win) {
		return win.app.sectionContainer.getSectionWithName(
			win.app.CSections.RenderGeometry.name).constructor;
	}

	/*
		A place on the selected shape where the hit test finds its text, or finds the shape beside
		its text: the first one of a grid over its box, away from the edges and their handles.
		Where the text lies is the shape's own layout, so it is asked for rather than assumed.
	*/
	function placeWhere(win, onTheText) {
		var box = geometry(win).boxOf(selectedObject(win));
		for (var down = 0.15; down < 0.9; down += 0.05) {
			for (var across = 0.15; across < 0.9; across += 0.05) {
				var x = box.minX + across * (box.maxX - box.minX);
				var y = box.minY + down * (box.maxY - box.minY);
				if ((geometry(win).pointerAt(x, y) === 'text') === onTheText)
					return { x: x, y: y };
			}
		}
		return null;
	}

	it('On a shape with text a click beside the text shows no glue points, the text edits as before.', function() {
		var win = this.win;
		selectByTab(win, 1);

		var clickWhere = function(onTheText) {
			cy.then(function() {
				var place = placeWhere(win, onTheText);
				expect(place, onTheText ? 'a place on the text' : 'a place beside it').to.not.equal(null);
				clickAt(win, place.x, place.y);
			});
			waitForTheClick(win);
		};

		// the click goes on to the shape as a plain click, and the engine starts its text edit there
		clickWhere(false);
		cy.wrap(null).should(function() {
			expect(selectionSection(win).tiePointsAreShown(), 'glue points shown').to.equal(false);
			expect(win.app.file.textCursor.visible, 'the text edited').to.equal(true);
		});
		noGluePointsShown(win);
		helper.typeIntoDocument('{esc}');
		cy.wrap(null).should(function() {
			expect(win.app.file.textCursor.visible, 'the text left').to.equal(false);
			expect(selectedObject(win), 'the shape still selected').to.not.equal(undefined);
		});

		// on the text the click edits the text
		clickWhere(true);
		cy.wrap(null).should(function() {
			expect(win.app.file.textCursor.visible, 'the text edited').to.equal(true);
		});
		noGluePointsShown(win);

		// Enter, F2 and a letter typed start the text edit of the selected shape as well
		[function() { helper.typeIntoDocument('{enter}'); }, function() { cy.realPress('F2'); }].forEach(function(press, which) {
			var key = which === 0 ? 'Enter' : 'F2';
			helper.typeIntoDocument('{esc}');
			cy.wrap(null).should(function() {
				expect(win.app.file.textCursor.visible, 'the text left').to.equal(false);
				expect(selectedObject(win), 'the shape still selected').to.not.equal(undefined);
			});
			press();
			cy.wrap(null).should(function() {
				expect(win.app.file.textCursor.visible, 'the text edited by ' + key).to.equal(true);
			});
		});
		helper.typeIntoDocument('{esc}');
		cy.wrap(null).should(function() {
			expect(win.app.file.textCursor.visible, 'the text left').to.equal(false);
		});
		helper.typeIntoDocument('x');
		cy.wrap(null).should(function() {
			expect(win.app.file.textCursor.visible, 'the text edited by typing').to.equal(true);
		});
	});

	it('A click on the text of a selected shape edits the text at once, before the engine answers.', function() {
		var win = this.win;
		// How long each message takes on its way, in milliseconds: a round trip takes twice that,
		// longer than the check of what shows before the answer waits.
		var delay = 2000;
		selectByTab(win, 1);

		var shape;
		var place;
		cy.then(function() {
			shape = selectedObject(win);
			place = placeWhere(win, true);
			expect(place, 'a place on the text').to.not.equal(null);
		});
		cy.then(function() {
			return helper.waitForTimers(win, 'clicktimer');
		});
		cy.then(function() {
			win.app.socket.enableMessageDelay(delay);
			var at = onCanvas(win, place.x, place.y);
			cy.cGet('#document-canvas').click(at.x, at.y);
		});

		// the edit shows once the click is no longer waited on as the first of a double click
		var editedShape = function() {
			var edit = geometry(win).currentPart().objects.get(-2 - win.app.map._docLayer._viewId);
			return edit ? edit.parent : undefined;
		};
		cy.wrap(null, { timeout: delay }).should(function() {
			expect(win.app.file.textCursor.visible, 'the caret').to.equal(true);
			expect(editedShape(), 'the shape edited').to.equal(shape);
		});

		// once the engine has answered, it edits the same shape
		cy.then(function() {
			win.app.socket.disableMessageDelay();
			return helper.processToIdle(win);
		});
		cy.wrap(null).should(function() {
			expect(win.app.file.textCursor.visible, 'the caret').to.equal(true);
			expect(editedShape(), 'the shape the engine edits').to.equal(shape);
		});
	});
});
