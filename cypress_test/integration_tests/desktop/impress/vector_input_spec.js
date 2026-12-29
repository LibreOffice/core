/* -*- js-indent-level: 8 -*- */
/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');

// Mouse and key input on a vector slide that the client answers itself, so no mouse or key message
// goes to the engine for it. The slide is 28 cm by 15.75 cm and holds one rectangle with a line of
// text, 9 cm by 4 cm at 2 cm across and 4 cm down.
describe(['tagdesktop'], 'Input on a vector slide that the client answers itself', function() {
	var win;
	// The messages sent to the server, oldest first.
	var sent;

	beforeEach(function() {
		cy.viewport(1920, 1080);
		var path = helper.setupDocument('impress/shape_text_click.fodp');
		helper.loadDocument(path, true, undefined, undefined, 'vector=true');
		cy.getFrameWindow().then(function(w) {
			win = w;
			// The usual load checks wait for tiles, which a vector view does not have.
			cy.wrap(null).should(function() {
				expect(win.app.impress.partList).to.have.length.greaterThan(0);
			});
			return helper.processToIdle(win);
		});
		cy.then(function() {
			sent = [];
			var socket = win.app.socket;
			var doSend = socket._doSend;
			socket._doSend = function(message) {
				if (typeof message === 'string')
					sent.push(message);
				return doSend.apply(this, arguments);
			};
		});
	});

	function geometry() {
		return win.app.sectionContainer.getSectionWithName(
			win.app.CSections.RenderGeometry.name).constructor;
	}

	function selected() {
		return win.eval('GraphicSelection').selectedObjectIDs;
	}

	// Converts a place on the page in twips to CSS pixels on the document canvas.
	function onCanvas(x, y) {
		var visible = win.app.activeDocument.activeLayout.viewedRectangle;
		var scale = win.app.twipsToPixels / win.app.dpiScale;
		return {
			x: x * scale - visible.pX1 / win.app.dpiScale,
			y: y * scale - visible.pY1 / win.app.dpiScale,
		};
	}

	// The mouse and key messages among the ones sent.
	function mouseAndKeys() {
		return sent.filter(function(message) {
			return message.startsWith('mouse ') || message.startsWith('key ');
		});
	}

	// Checks that no mouse or key message went to the server since sent was emptied.
	function expectNoMouseOrKeySent() {
		cy.then(function() {
			expect(mouseAndKeys(), 'the mouse and key messages sent').to.deep.equal([]);
		});
	}

	it('Moving the mouse over the slide sends the engine no mouse message.', function() {
		// The mouse comes onto the canvas, and moves over the empty slide, over the rectangle, and
		// over its text. The canvas takes moves only from a mouse that came onto it.
		cy.then(function() {
			sent.length = 0;
			var first = onCanvas(10205, 6236);
			cy.cGet('#document-canvas').trigger('mouseenter', first.x, first.y);
			[[10205, 6236], [1701, 2835], [3685, 3402]].forEach(function(place) {
				var at = onCanvas(place[0], place[1]);
				cy.cGet('#document-canvas').trigger('mousemove', at.x, at.y,
					{ button: 0, buttons: 0 });
			});
		});
		// The engine hears of a mouse that stopped over the slide 100 ms later, so this waits
		// longer than that for a message that does not come.
		cy.wait(500);
		expectNoMouseOrKeySent();
	});

	it('Moving the selected rectangle with an arrow key sends the engine no key message.', function() {
		helper.typeIntoDocument('{esc}');
		cy.realPress('Tab');
		cy.then(function() {
			return helper.processToIdle(win);
		});
		var shape;
		var before;
		cy.wrap(null).should(function() {
			expect(selected(), 'the rectangle selected').to.have.length(1);
			shape = selected()[0];
			before = geometry().boxOf(shape);
		});

		cy.then(function() {
			sent.length = 0;
		});
		cy.realPress('ArrowRight');
		cy.then(function() {
			return helper.processToIdle(win);
		});
		cy.wrap(null).should(function() {
			expect(geometry().boxOf(shape).minX, 'the rectangle moved').to.be.above(before.minX);
		});
		expectNoMouseOrKeySent();
	});
});
