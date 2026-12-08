/* -*- js-indent-level: 8 -*- */
/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');
var desktopHelper = require('../../common/desktop_helper');

// The points a connector ties itself to, on a slide drawn from vector primitives: showing them,
// adding one, choosing the way a connector leaves it and taking it away. The slide holds a
// rectangle, which has no points of its own, and an ellipse, whose points come from its geometry.
describe(['tagdesktop'], 'Glue points of a shape on a vector slide', function() {

	beforeEach(function() {
		// The Shape tab then shows the glue points button in the tab itself, not in an overflow
		// group.
		cy.viewport(1920, 1080);
		var path = helper.setupDocument('impress/glue_points.fodp');
		helper.loadDocument(path, true, undefined, undefined, 'vector=true');
		cy.getFrameWindow().then(function(win) {
			this.win = win;
			// The stock load checks wait for tiles that a vector view lacks.
			cy.wrap(null).should(function() {
				expect(win.app.impress.partList).to.have.length.greaterThan(0);
			});
			return helper.processToIdle(win);
		}.bind(this));
		desktopHelper.switchUIToNotebookbar();
	});

	// The section that draws the handles of the one selected object, or undefined while no
	// single object is selected.
	function selectionSection(win) {
		return win.app.sectionContainer.sections.find(function(section) {
			return section.name.indexOf('selected-object-') === 0;
		});
	}

	// The id of the selected object, or undefined while none is selected.
	function selectedObject(win) {
		var section = selectionSection(win);
		return section ? section.selectedObjects()[0] : undefined;
	}

	// What the render geometry holds about the selected object.
	function selectedGeometry(win) {
		var geometry = win.app.sectionContainer.getSectionWithName(
			win.app.CSections.RenderGeometry.name);
		return geometry.constructor.objectOf(selectedObject(win));
	}

	// The glue points of the selected object, as the engine last reported them.
	function gluePoints(win) {
		var object = selectedGeometry(win);
		return (object && object.gluePoints) || [];
	}

	// The CSS pixel position on the document canvas of a place on the selected object, 0 and 0
	// being its upper left corner and 1 and 1 its lower right one.
	function onCanvas(win, x, y) {
		var transform = win.cool.Matrix2D.fromArray(selectedGeometry(win).transform);
		var twips = transform.apply(x, y);
		var visible = win.app.activeDocument.activeLayout.viewedRectangle;
		var scale = win.app.twipsToPixels / win.app.dpiScale;
		return {
			x: twips.x * scale - visible.pX1 / win.app.dpiScale,
			y: twips.y * scale - visible.pY1 / win.app.dpiScale,
		};
	}

	// A press and a release at a place on the selected object. The click before it has run out
	// first, so the two are not taken as a double click.
	function clickOnTheObject(win, x, y) {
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

	// Tab walks the objects of the slide in their order, so the test does not depend on where a
	// click lands. The rectangle comes first and the ellipse second.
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

	/*
		Clicks the glue points button on the Shape tab, which shows the points of the selected
		object or hides them again. The button runs a command of the client, not a uno command, so
		it keeps the id it was declared with and carries no modelId.
	*/
	function clickGluePointsButton(win) {
		desktopHelper.selectNotebookbarTab('Shape');
		cy.cGet('#Shape-container #shape-gluepoints-button:visible').click();
		cy.then(function() {
			return helper.processToIdle(win);
		});
	}

	function showGluePoints(win) {
		clickGluePointsButton(win);
		helper.waitForMapState('showgluepoints', 'true');
	}

	// The one entry of the menu a right click opens while the points are shown, Add Point.
	var addPointEntry = '#tie-point-add-menu-entry-0';

	// A right click at a place on the selected object, and Add Point in the menu it opens. The
	// menu closes and the point is added at that place.
	function addAPointAt(win, x, y) {
		cy.then(function() {
			var place = onCanvas(win, x, y);
			cy.cGet('#document-canvas').rightclick(place.x, place.y);
		});
		desktopHelper.getOpenMenuEntries().should('have.length', 1);
		cy.cGet(addPointEntry).should('not.have.attr', 'disabled');
		cy.cGet(addPointEntry).click();
		cy.cGet(addPointEntry).should('not.exist');
		cy.then(function() {
			return helper.processToIdle(win);
		});
	}

	/*
		Opens the menu of the glue point at that place in the list of the selected object. Its
		entries are Left, Right, Up and Down at 1 to 4, Relative at 6, the Horizontal Alignment
		and Vertical Alignment submenus at 7 and 8, and Delete at 10.
	*/
	function openMenuOfPoint(win, at) {
		helper.waitForMapState('showgluepoints', 'true');
		cy.then(function() {
			var point = gluePoints(win)[at];
			clickOnTheObject(win, point.x, point.y);
		});
		// The menu of a point the shape makes holds a line of text in place of the entries.
		cy.cGet('#tie-point-menu-entry-1, #tie-point-menu-from-the-shape').should('be.visible');
	}

	// Chooses an entry of the menu of a point and waits until the engine has answered. The menu
	// stays open for another choice.
	function chooseInPointMenu(win, entry) {
		cy.cGet('#tie-point-menu-entry-' + entry).click();
		cy.then(function() {
			return helper.processToIdle(win);
		});
		cy.cGet('#tie-point-menu-entry-' + entry).should('be.visible');
	}

	// The Anchor entry of the menu of a point, and the None entry of its submenu.
	var anchorEntry = '#tie-point-menu-entry-6';
	var noAnchor = '#tie-point-menu-6-entry-0';

	// Opens the Anchor submenu of the menu of a point.
	function openTheAnchors() {
		cy.cGet(anchorEntry).click();
		cy.cGet(noAnchor).should('be.visible');
	}

	// Chooses None or a place of the grid in the Anchor submenu and waits until the engine has
	// answered. The menu and the submenu stay open for another choice.
	function chooseAnAnchor(win, selector) {
		cy.cGet(selector).click();
		cy.then(function() {
			return helper.processToIdle(win);
		});
		cy.cGet(noAnchor).should('be.visible');
	}

	// The one point of the selected object, once the engine reports it as the check expects.
	function expectThePoint(win, check) {
		cy.wrap(null).should(function() {
			var points = gluePoints(win);
			expect(points, 'glue points').to.have.length(1);
			check(points[0]);
		});
	}

	function expectWayOut(win, wayOut) {
		cy.wrap(null).should(function() {
			var points = gluePoints(win);
			expect(points, 'glue points').to.have.length(1);
			expect(points[0].wayOut, 'way out').to.equal(wayOut);
		});
	}

	it('A point is added from the right click menu, its menu changes it and Delete takes it away.', function() {
		var win = this.win;
		selectByTab(win, 1);
		cy.wrap(null).should(function() {
			expect(gluePoints(win), 'points of the rectangle').to.have.length(0);
		});

		// The button shows the points and hides them again.
		showGluePoints(win);
		clickGluePointsButton(win);
		helper.waitForMapState('showgluepoints', 'false');
		showGluePoints(win);

		// A right click opens a menu with Add Point only, and Add Point gives the object one
		// point where the right click landed.
		addAPointAt(win, 0.25, 0.25);
		cy.wrap(null).should(function() {
			var points = gluePoints(win);
			expect(points, 'points after Add Point').to.have.length(1);
			expect(points[0].x, 'across the object').to.be.closeTo(0.25, 0.01);
			expect(points[0].y, 'down the object').to.be.closeTo(0.25, 0.01);
			expect(points[0].fromTheShape, 'added by the user').to.not.equal(true);
			expect(points[0].wayOut, 'way out').to.be.undefined;
		});
		helper.waitForMapState('showgluepoints', 'true');

		// A press on the object adds nothing more, and the points stay shown, as only the button
		// switches them.
		clickOnTheObject(win, 0.75, 0.75);
		cy.then(function() {
			return helper.waitForTimers(win, 'selectionClick');
		});
		helper.waitForMapState('showgluepoints', 'true');
		cy.wrap(null).should(function() {
			expect(gluePoints(win), 'points after the press').to.have.length(1);
		});

		// The menu stays open, so the ways are chosen one after the other in it, and its marks
		// follow the point. Left, then Right beside it makes the pair that faces each other.
		openMenuOfPoint(win, 0);
		chooseInPointMenu(win, 1);
		expectWayOut(win, 'left');
		cy.cGet('#tie-point-menu-entry-1').should('have.class', 'checked');
		cy.cGet('#tie-point-menu-entry-2').should('not.have.class', 'checked');

		chooseInPointMenu(win, 2);
		expectWayOut(win, 'horizontal');
		cy.cGet('#tie-point-menu-entry-1').should('have.class', 'checked');
		cy.cGet('#tie-point-menu-entry-2').should('have.class', 'checked');

		// Up on a point that leaves left and right turns it to leave upwards only.
		chooseInPointMenu(win, 3);
		expectWayOut(win, 'top');
		cy.cGet('#tie-point-menu-entry-3').should('have.class', 'checked');

		// Up again takes the last way away, and the connector chooses its own way.
		chooseInPointMenu(win, 3);
		expectWayOut(win, undefined);
		cy.cGet('#tie-point-menu-entry-3').should('not.have.class', 'checked');

		// A new point keeps its share of the size, so its anchor is None. Anchored to the upper
		// left corner, the point keeps its distance from that corner and stays where it is.
		openTheAnchors();
		cy.cGet(noAnchor).should('have.class', 'checked');
		chooseAnAnchor(win, '#tie-point-menu-anchor-top-left');
		expectThePoint(win, function(point) {
			expect(point.keepsItsDistance, 'keeps its distance').to.equal(true);
			expect(point.fromAcross, 'measured across from').to.equal('left');
			expect(point.fromDown, 'measured down from').to.equal('top');
			expect(point.x, 'across the object').to.be.closeTo(0.25, 0.01);
			expect(point.y, 'down the object').to.be.closeTo(0.25, 0.01);
		});

		// The grid that stayed open shows the corner the point is anchored to. None makes the
		// point keep its share of the size again, measured from the middle, and it stays where
		// it is.
		cy.cGet(noAnchor).should('not.have.class', 'checked');
		cy.cGet('#tie-point-menu-anchor-top-left').should('have.class', 'selected');
		cy.cGet('#tie-point-menu-anchor-top-left > button').should('have.attr', 'aria-pressed', 'true');
		cy.cGet('#tie-point-menu-anchor-top-right > button').should('have.attr', 'aria-pressed', 'false');
		chooseAnAnchor(win, noAnchor);
		expectThePoint(win, function(point) {
			expect(point.keepsItsDistance, 'keeps its distance').to.not.equal(true);
			expect(point.fromAcross, 'measured across from').to.equal(undefined);
			expect(point.fromDown, 'measured down from').to.equal(undefined);
			expect(point.x, 'across the object').to.be.closeTo(0.25, 0.01);
			expect(point.y, 'down the object').to.be.closeTo(0.25, 0.01);
		});

		cy.cGet(noAnchor).should('have.class', 'checked');

		// A place of the grid is chosen with Enter as well.
		cy.cGet('#tie-point-menu-anchor-bottom-right').focus();
		cy.realPress('Enter');
		cy.then(function() {
			return helper.processToIdle(win);
		});
		expectThePoint(win, function(point) {
			expect(point.fromAcross, 'measured across from').to.equal('right');
			expect(point.fromDown, 'measured down from').to.equal('bottom');
		});
		cy.cGet('#tie-point-menu-anchor-bottom-right').should('have.class', 'selected');

		// Delete takes the point away and closes the menu.
		cy.cGet('#tie-point-menu-entry-8').click();
		cy.cGet('#tie-point-menu-entry-8').should('not.exist');
		cy.wrap(null).should(function() {
			expect(gluePoints(win), 'points after Delete').to.have.length(0);
		});

		// A click on a point puts the keyboard on it. Once its menu is closed, the Delete key
		// takes the point away and the rectangle stays.
		addAPointAt(win, 0.5, 0.5);
		cy.wrap(null).should(function() {
			expect(gluePoints(win), 'points after the second add').to.have.length(1);
		});
		openMenuOfPoint(win, 0);
		cy.realPress('Escape');
		cy.cGet('#tie-point-menu-entry-1').should('not.exist');
		helper.typeIntoDocument('{del}');
		cy.then(function() {
			return helper.processToIdle(win);
		});
		cy.wrap(null).should(function() {
			expect(selectedObject(win), 'the rectangle').to.not.be.undefined;
			expect(gluePoints(win), 'points after the Delete key').to.have.length(0);
		});
	});

	it('A point the shape makes from its geometry says it cannot be edited.', function() {
		var win = this.win;
		selectByTab(win, 2);
		showGluePoints(win);

		cy.wrap(null).should(function() {
			var points = gluePoints(win);
			expect(points, 'points of the ellipse').to.have.length(8);
			points.forEach(function(point, at) {
				expect(point.fromTheShape, 'point ' + at + ' from the shape').to.equal(true);
			});
		});

		openMenuOfPoint(win, 0);
		cy.cGet('#tie-point-menu-from-the-shape')
			.should('contain.text', 'Default connector entry points cannot be edited.');
		cy.cGet('[id^="tie-point-menu-entry-"]').should('not.exist');

		// A right click on a point does what a click does: the keyboard goes to the point and the
		// same menu opens, not the menu that adds a point. The keyboard starts on no handle, so
		// the test sees it arrive.
		cy.realPress('Escape');
		cy.cGet('#tie-point-menu-from-the-shape').should('not.exist');
		cy.then(function() {
			selectionSection(win).travel.leave();
			var point = gluePoints(win)[1];
			var place = onCanvas(win, point.x, point.y);
			cy.cGet('#document-canvas').rightclick(place.x, place.y);
		});
		cy.cGet('#tie-point-menu-from-the-shape').should('be.visible');
		cy.cGet(addPointEntry).should('not.exist');
		cy.wrap(null).should(function() {
			var active = selectionSection(win).travel.activeHandle();
			expect(active && active.name, 'the point the keyboard is on')
				.to.equal('GluePoint.' + gluePoints(win)[1].id);
		});
	});

	it('Once the button switches the points on, every object selected shows them until nothing is selected.', function() {
		var win = this.win;
		selectByTab(win, 1);
		showGluePoints(win);

		// Tab goes on from the rectangle to the ellipse, which shows its points too.
		var rectangle;
		cy.then(function() {
			rectangle = selectedObject(win);
		});
		cy.realPress('Tab');
		cy.then(function() {
			return helper.processToIdle(win);
		});
		cy.wrap(null).should(function() {
			expect(selectedObject(win), 'the ellipse selected').to.not.equal(rectangle);
			expect(selectionSection(win).tiePointsAreShown(), 'points of the ellipse shown')
				.to.equal(true);
		});
		helper.waitForMapState('showgluepoints', 'true');

		// Escape leaves the selection empty, which switches them off, and the rectangle selected
		// again shows none.
		selectByTab(win, 1);
		helper.waitForMapState('showgluepoints', 'false');
		cy.wrap(null).should(function() {
			expect(selectionSection(win).tiePointsAreShown(), 'points of the rectangle shown')
				.to.equal(false);
		});
	});
});
