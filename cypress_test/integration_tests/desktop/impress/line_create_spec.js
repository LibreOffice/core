/* -*- js-indent-level: 8 -*- */
/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');

// Drawing a line on a vector slide, from the Lines and Curves buttons of the Insert tab. The slide
// has a rectangle and a polygon, and the lower part of it is empty.
describe(['tagdesktop'], 'Line drawn from the Insert tab on a vector slide', function() {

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
		desktopHelper.switchUIToNotebookbar();
		desktopHelper.selectNotebookbarTab('Insert');
	});

	// The section that keeps the geometry of the objects the client holds.
	function geometry(win) {
		return win.app.sectionContainer.getSectionWithName(
			win.app.CSections.RenderGeometry.name).constructor;
	}

	// The id of the selected object, or undefined when not exactly one is selected.
	function selectedObject(win) {
		var section = win.app.sectionContainer.sections.find(function(section) {
			return section.name.indexOf('selected-object-') === 0;
		});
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

	// The mode one is in, or null. The classes of the page are names of its script, not
	// properties of its window, so the page itself is asked.
	function modeOn(win) {
		return win.eval('Interaction.modeOn()');
	}

	// Waits until the mode that draws the object is on, or off.
	function waitForTheMode(win, on) {
		cy.wrap(null).should(function() {
			expect(!!modeOn(win), 'the mode that draws the object').to.equal(on);
		});
	}

	// The box of the Lines or the Curves button in the Insert tab, by the command of the button,
	// which is shown pressed, and the button in it, which is clicked.
	function theItem(command) {
		return desktopHelper.getNbItem(command, 'Insert');
	}
	function theButton(command) {
		return desktopHelper.getNbIcon(command, 'Insert');
	}

	// Clicks at that place in twips on the page, without moving.
	function clickAt(win, x, y) {
		cy.then(function() {
			var place = onCanvas(win, x, y);
			// The click follows the release, as in a browser, and ends the press on the canvas.
			cy.cGet('#document-canvas')
				.trigger('mousedown', place.x, place.y, { button: 0, buttons: 1 })
				.trigger('mouseup', place.x, place.y, { button: 0, buttons: 0 })
				.trigger('click', place.x, place.y, { button: 0, buttons: 0 });
		});
		cy.then(function() {
			return helper.processToIdle(win);
		});
	}

	// Moves the mouse to that place in twips on the page with the button up.
	function moveTo(win, x, y) {
		cy.then(function() {
			var place = onCanvas(win, x, y);
			cy.cGet('#document-canvas')
				.trigger('mousemove', place.x, place.y, { button: 0, buttons: 0 });
		});
	}

	it('The Lines button shows pressed and the whole page shows the cross until the mode ends.',
		function() {
			var win = this.win;
			theButton('Line').click();
			waitForTheMode(win, true);
			theItem('Line').should('have.class', 'selected');

			// The pointer is the cross outside the document too, on the buttons of the tab.
			theButton('Bezier_Unfilled').should(function(button) {
				expect(win.getComputedStyle(button[0]).cursor, 'pointer over a button')
					.to.equal('crosshair');
			});

			helper.typeIntoDocument('{esc}');
			waitForTheMode(win, false);
			theItem('Line').should('not.have.class', 'selected');
			theButton('Bezier_Unfilled').should(function(button) {
				expect(win.getComputedStyle(button[0]).cursor, 'pointer over a button')
					.to.not.equal('crosshair');
			});
		});

	it('The Curves button shows pressed while a curve is to be drawn.', function() {
		var win = this.win;
		theButton('Bezier_Unfilled').click();
		waitForTheMode(win, true);
		theItem('Bezier_Unfilled').should('have.class', 'selected');
		theItem('Line').should('not.have.class', 'selected');

		helper.typeIntoDocument('{esc}');
		waitForTheMode(win, false);
		theItem('Bezier_Unfilled').should('not.have.class', 'selected');
	});

	it('A click sets the start of the line and the next click sets its end.', function() {
		var win = this.win;
		cy.wrap(null).should(function() {
			expect(geometry(win).heldByThePage(), 'objects of the slide').to.have.length(2);
		});

		theButton('Line').click();
		waitForTheMode(win, true);

		// The first click leaves the mode on, and the end follows the mouse.
		clickAt(win, 1701, 6237);
		waitForTheMode(win, true);
		moveTo(win, 3402, 7000);
		moveTo(win, 5103, 7938);

		clickAt(win, 5103, 7938);

		// The engine adds a line, the kind 2, from the first click to the second, and it is
		// selected. The mode is over, and the Lines button is no longer pressed. The tab of the
		// line is shown in place of the Insert tab, so the button is checked by the state of its
		// command.
		waitForTheMode(win, false);
		cy.wrap(null).should(function() {
			expect(win.app.map.stateChangeHandler.getItemValue('.uno:Line'), 'state of the Lines button')
				.to.equal('false');
			expect(geometry(win).heldByThePage(), 'objects of the slide').to.have.length(3);
			var objectId = selectedObject(win);
			expect(objectId, 'selected object').to.not.be.undefined;
			var object = geometry(win).objectOf(objectId);
			expect(object.objectKind, 'kind of the selected object').to.equal(2);
			var points = object.path[0].points;
			expect(points[0].x, 'start of the line').to.be.closeTo(1701, 60);
			expect(points[0].y, 'start of the line').to.be.closeTo(6237, 60);
			expect(points[points.length - 1].x, 'end of the line').to.be.closeTo(5103, 60);
			expect(points[points.length - 1].y, 'end of the line').to.be.closeTo(7938, 60);
		});
	});

	it('A drag draws no line: its press sets the start, and a click sets the end.', function() {
		var win = this.win;
		theButton('Line').click();
		waitForTheMode(win, true);

		cy.then(function() {
			var from = onCanvas(win, 1701, 6237);
			var to = onCanvas(win, 3402, 6237);
			cy.cGet('#document-canvas')
				.trigger('mousedown', from.x, from.y, { button: 0, buttons: 1 })
				.trigger('mousemove', to.x, to.y, { button: 0, buttons: 1 })
				.trigger('mouseup', to.x, to.y, { button: 0, buttons: 0 });
		});
		cy.then(function() {
			return helper.processToIdle(win);
		});
		waitForTheMode(win, true);
		cy.wrap(null).should(function() {
			expect(geometry(win).heldByThePage(), 'objects of the slide').to.have.length(2);
		});

		clickAt(win, 5103, 7938);

		waitForTheMode(win, false);
		cy.wrap(null).should(function() {
			expect(geometry(win).heldByThePage(), 'objects of the slide').to.have.length(3);
			var object = geometry(win).objectOf(selectedObject(win));
			var points = object.path[0].points;
			expect(points[0].x, 'start of the line').to.be.closeTo(1701, 60);
			expect(points[0].y, 'start of the line').to.be.closeTo(6237, 60);
		});
	});
});
