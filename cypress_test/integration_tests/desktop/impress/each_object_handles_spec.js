/* -*- js-indent-level: 8 -*- */
/* global describe it cy beforeEach afterEach require expect */

var helper = require('../../common/helper');

// The handles of each of several selected shapes on a vector slide. The slide holds a large and a
// small rectangle, apart from each other and both upright.
describe(['tagdesktop'], 'The handles of each of several selected shapes', function() {

	beforeEach(function() {
		cy.viewport(1920, 1080);
		var path = helper.setupDocument('impress/shape_alignment_guides.fodp');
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

	afterEach(function() {
		this.win.prefs.remove('vectorMultiSelection');
	});

	// The section that keeps the geometry of the objects the client holds.
	function geometry(win) {
		return win.app.sectionContainer.getSectionWithName(
			win.app.CSections.RenderGeometry.name).constructor;
	}

	// The two rectangles of the slide, the large one first.
	function theShapes(win) {
		var found = [];
		geometry(win).currentPart().objects.forEach(function(object) {
			if (object.id && object.transform)
				found.push(object);
		});
		var area = function(t) { return Math.abs(t[0] * t[3] - t[1] * t[2]); };
		return found.sort(function(one, other) {
			return area(other.transform) - area(one.transform);
		});
	}

	// The middle of the object and the angle its across side stands at, in twips and radians.
	function standOf(object) {
		var t = object.transform;
		return {
			x: t[4] + 0.5 * t[0] + 0.5 * t[2],
			y: t[5] + 0.5 * t[1] + 0.5 * t[3],
			angle: Math.atan2(t[1], t[0]),
		};
	}

	// The handles the selection shows now.
	function shownHandles(win) {
		var section = win.app.sectionContainer.sections.find(function(one) {
			return one.name.indexOf('selected-object') === 0;
		});
		return section ? section.handles() : [];
	}

	function handleAt(win, name) {
		var handle = shownHandles(win).find(function(one) {
			return one.name === name;
		});
		return handle && handle.point;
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

	// Drags from that place on the page to that other one, in twips, in steps. While the button
	// is still held, whileHeld is checked, where it is given.
	// With shift set, Shift is held all the way.
	function dragFromTo(win, from, to, whileHeld, shift) {
		var keys = shift ? { shiftKey: true } : {};
		cy.then(function() {
			var start = onCanvas(win, from.x, from.y);
			var drawing = cy.cGet('#document-canvas').trigger('mousedown', start.x, start.y,
				Object.assign({ button: 0, buttons: 1 }, keys));
			for (var step = 1; step <= 10; ++step) {
				var place = onCanvas(win, from.x + step / 10 * (to.x - from.x),
					from.y + step / 10 * (to.y - from.y));
				drawing = drawing.trigger('mousemove', place.x, place.y,
					Object.assign({ button: 0, buttons: 1 }, keys));
			}
		});
		if (whileHeld)
			cy.wrap(null).should(whileHeld);
		cy.then(function() {
			var end = onCanvas(win, to.x, to.y);
			cy.cGet('#document-canvas').trigger('mouseup', end.x, end.y,
				Object.assign({ button: 0, buttons: 0 }, keys));
		});
		cy.then(function() {
			return helper.processToIdle(win);
		});
	}

	// Selects both rectangles with that setting, by way of the large one alone, so the handles
	// are made anew for the setting.
	function selectBoth(win, setting) {
		cy.then(function() {
			if (setting)
				win.prefs.set('vectorMultiSelection', setting);
			var shapes = theShapes(win);
			expect(shapes, 'the rectangles').to.have.length(2);
			win.eval('GraphicSelection').selectObjects([shapes[0].id]);
		});
		cy.wrap(null).should(function() {
			expect(handleAt(win, 'rotate'), 'one shape selected').to.not.equal(undefined);
		});
		cy.then(function() {
			var shapes = theShapes(win);
			win.eval('GraphicSelection').selectObjects([shapes[0].id, shapes[1].id]);
		});
	}

	it('Both settings show the handles of the frame and those of each shape.', function() {
		var win = this.win;
		selectBoth(win);

		cy.wrap(null).should(function() {
			var shapes = theShapes(win);
			expect(handleAt(win, 'rotate'), 'the frame turns').to.not.equal(undefined);
			expect(handleAt(win, '1.0.0'), 'the frame scales').to.not.equal(undefined);
			shapes.forEach(function(shape) {
				expect(handleAt(win, 'each.' + shape.id + '.turning'), 'each shape turns')
					.to.not.equal(undefined);
				expect(handleAt(win, 'each.' + shape.id + '.8.0.0'), 'each shape scales')
					.to.not.equal(undefined);
			});
		});
	});

	it('The frame setting shows the frame alone, the each setting the shapes alone.', function() {
		var win = this.win;
		selectBoth(win, 'frame');

		cy.wrap(null).should(function() {
			expect(handleAt(win, 'rotate'), 'the frame turns').to.not.equal(undefined);
			var own = shownHandles(win).filter(function(one) {
				return one.name.indexOf('each.') === 0;
			});
			expect(own, 'handles of each shape').to.have.length(0);
		});

		selectBoth(win, 'each');

		cy.wrap(null).should(function() {
			var shapes = theShapes(win);
			expect(handleAt(win, 'rotate'), 'the frame turns').to.equal(undefined);
			expect(handleAt(win, '1.0.0'), 'the frame scales').to.equal(undefined);
			expect(handleAt(win, 'each.' + shapes[1].id + '.turning'), 'each shape turns')
				.to.not.equal(undefined);
		});
	});

	it('Turning one shape turns each by the same angle about its own middle.', function() {
		var win = this.win;
		var before;
		selectBoth(win);

		cy.wrap(null).should(function() {
			var shapes = theShapes(win);
			expect(handleAt(win, 'each.' + shapes[1].id + '.turning'), 'the handle')
				.to.not.equal(undefined);
		});

		// the handle above the small shape goes a quarter round its middle, with the clock
		cy.then(function() {
			var shapes = theShapes(win);
			before = shapes.map(standOf);
			var middle = before[1];
			var from = handleAt(win, 'each.' + shapes[1].id + '.turning');
			var to = { x: middle.x - (from.y - middle.y), y: middle.y + (from.x - middle.x) };
			// the frame round both is out of the way while one shape is turned
			dragFromTo(win, from, to, function() {
				expect(handleAt(win, 'rotate'), 'the frame turns').to.equal(undefined);
				expect(handleAt(win, '1.0.0'), 'the frame scales').to.equal(undefined);
			});
		});

		cy.wrap(null).should(function() {
			var shapes = theShapes(win);
			shapes.forEach(function(shape, index) {
				expect(geometry(win).awaitsAnAnswer(shape.id), 'a change waiting').to.equal(false);
				var now = standOf(shape);
				var turned = now.angle - before[index].angle;
				expect(Math.cos(turned), 'a quarter turn').to.be.closeTo(0, 0.02);
				expect(Math.sin(turned), 'with the clock').to.be.closeTo(1, 0.02);
				expect(now.x, 'the middle stays across').to.be.closeTo(before[index].x, 20);
				expect(now.y, 'the middle stays down').to.be.closeTo(before[index].y, 20);
			});
		});
	});

	// The width, the height and the upper left corner of an upright object, in twips.
	function boxOf(object) {
		var t = object.transform;
		return { width: t[0], height: t[3], left: t[4], top: t[5] };
	}

	it('Pulling a side of one shape makes each wider by the same length.', function() {
		var win = this.win;
		var before;
		selectBoth(win);

		cy.wrap(null).should(function() {
			var shapes = theShapes(win);
			expect(handleAt(win, 'each.' + shapes[1].id + '.5.0.0'), 'the handle')
				.to.not.equal(undefined);
		});

		// the right side of the small shape goes 1000 twips to the right
		cy.then(function() {
			var shapes = theShapes(win);
			before = shapes.map(boxOf);
			var from = handleAt(win, 'each.' + shapes[1].id + '.5.0.0');
			dragFromTo(win, from, { x: from.x + 1000, y: from.y }, function() {
				expect(handleAt(win, '5.0.0'), 'the frame scales').to.equal(undefined);
			});
		});

		cy.wrap(null).should(function() {
			var shapes = theShapes(win);
			shapes.forEach(function(shape, index) {
				expect(geometry(win).awaitsAnAnswer(shape.id), 'a change waiting').to.equal(false);
				var now = boxOf(shape);
				expect(now.width - before[index].width, 'wider').to.be.closeTo(1000, 20);
				expect(now.height, 'as high').to.be.closeTo(before[index].height, 20);
				expect(now.left, 'the left side stays').to.be.closeTo(before[index].left, 20);
			});
		});
	});

	it('With Shift, each keeps its own ratio and grows by the same width.', function() {
		var win = this.win;
		var before;
		selectBoth(win);

		cy.wrap(null).should(function() {
			var shapes = theShapes(win);
			expect(handleAt(win, 'each.' + shapes[1].id + '.8.0.0'), 'the handle')
				.to.not.equal(undefined);
		});

		// the lower right corner of the small shape goes 900 twips to the right
		cy.then(function() {
			var shapes = theShapes(win);
			before = shapes.map(boxOf);
			var from = handleAt(win, 'each.' + shapes[1].id + '.8.0.0');
			dragFromTo(win, from, { x: from.x + 900, y: from.y }, null, true);
		});

		cy.wrap(null).should(function() {
			var shapes = theShapes(win);
			shapes.forEach(function(shape, index) {
				expect(geometry(win).awaitsAnAnswer(shape.id), 'a change waiting').to.equal(false);
				var now = boxOf(shape);
				var was = before[index];
				expect(now.width - was.width, 'wider').to.be.closeTo(900, 20);
				expect(now.height / now.width, 'its own ratio')
					.to.be.closeTo(was.height / was.width, 0.01);
				expect(now.left, 'the left side stays').to.be.closeTo(was.left, 20);
				expect(now.top, 'the upper side stays').to.be.closeTo(was.top, 20);
			});
		});
	});

	// The slant of an object: how far the axis down from its upper side leans from straight
	// down, in radians.
	function slantOf(object) {
		var t = object.transform;
		return Math.atan2(-t[2], t[3]);
	}

	it('A click on the handle above one shape shears, and each takes the same slant.', function() {
		var win = this.win;
		var before;
		selectBoth(win);

		cy.wrap(null).should(function() {
			var shapes = theShapes(win);
			expect(handleAt(win, 'each.' + shapes[1].id + '.turning'), 'the handle')
				.to.not.equal(undefined);
		});

		// a click on the handle above the small shape switches to shearing
		cy.then(function() {
			var shapes = theShapes(win);
			var at = handleAt(win, 'each.' + shapes[1].id + '.turning');
			var place = onCanvas(win, at.x, at.y);
			cy.cGet('#document-canvas')
				.trigger('mousedown', place.x, place.y, { button: 0, buttons: 1 })
				.trigger('mouseup', place.x, place.y, { button: 0, buttons: 0 });
		});

		cy.wrap(null).should(function() {
			var section = win.app.sectionContainer.sections.find(function(one) {
				return one.name.indexOf('selected-object') === 0;
			});
			expect(section.handleMode(), 'the mode').to.equal('shear');
		});

		// the handle goes a little round the middle of the small shape, with the clock
		cy.then(function() {
			var shapes = theShapes(win);
			before = shapes.map(function(shape) {
				return { stand: standOf(shape), slant: slantOf(shape) };
			});
			var middle = before[1].stand;
			var from = handleAt(win, 'each.' + shapes[1].id + '.turning');
			var angle = 20 * Math.PI / 180;
			var dx = from.x - middle.x;
			var dy = from.y - middle.y;
			var to = {
				x: middle.x + dx * Math.cos(angle) - dy * Math.sin(angle),
				y: middle.y + dx * Math.sin(angle) + dy * Math.cos(angle),
			};
			dragFromTo(win, from, to);
		});

		cy.wrap(null).should(function() {
			var shapes = theShapes(win);
			var slants = shapes.map(slantOf);
			expect(Math.abs(slants[1] - before[1].slant), 'slanted')
				.to.be.closeTo(20 * Math.PI / 180, 0.02);
			shapes.forEach(function(shape, index) {
				expect(geometry(win).awaitsAnAnswer(shape.id), 'a change waiting').to.equal(false);
				expect(slants[index] - before[index].slant, 'the same slant')
					.to.be.closeTo(slants[1] - before[1].slant, 0.01);
				var now = standOf(shape);
				expect(now.angle, 'the upper side stays').to.be.closeTo(before[index].stand.angle,
					0.01);
				expect(now.x, 'the middle stays across').to.be.closeTo(before[index].stand.x, 20);
				expect(now.y, 'the middle stays down').to.be.closeTo(before[index].stand.y, 20);
			});
		});
	});

	// Puts the keyboard on the handle of that name and presses that key.
	function pressOn(win, name, key) {
		cy.wrap(null).should(function() {
			expect(handleAt(win, name), 'the handle').to.not.equal(undefined);
		});
		cy.then(function() {
			win.document.getElementById('clipboard-area').focus();
			var section = win.app.sectionContainer.sections.find(function(one) {
				return one.name.indexOf('selected-object') === 0;
			});
			section.travel.goTo(name);
			expect(section.travel.whichIsActive(), 'the keyboard on the handle').to.equal(name);
		});
		if (!key)
			return;
		cy.realPress(key);
		cy.then(function() {
			return helper.processToIdle(win);
		});
	}

	it('Keys on the handles of one shape change each the same way.', function() {
		var win = this.win;
		var before;
		selectBoth(win);

		// a step to the right on the right side of the small shape
		cy.then(function() {
			before = theShapes(win).map(boxOf);
			pressOn(win, 'each.' + theShapes(win)[1].id + '.5.0.0', 'ArrowRight');
		});

		cy.wrap(null).should(function() {
			var shapes = theShapes(win);
			var wider = boxOf(shapes[1]).width - before[1].width;
			expect(wider, 'wider').to.be.above(10);
			shapes.forEach(function(shape, index) {
				expect(geometry(win).awaitsAnAnswer(shape.id), 'a change waiting').to.equal(false);
				var now = boxOf(shape);
				expect(now.width - before[index].width, 'as much wider').to.be.closeTo(wider, 5);
				expect(now.height, 'as high').to.be.closeTo(before[index].height, 5);
			});
		});

		// a step on the handle above it turns each by the same small angle
		cy.then(function() {
			before = theShapes(win).map(standOf);
			pressOn(win, 'each.' + theShapes(win)[1].id + '.turning', 'ArrowRight');
		});

		cy.wrap(null).should(function() {
			var shapes = theShapes(win);
			var turned = standOf(shapes[1]).angle - before[1].angle;
			expect(Math.abs(turned), 'turned').to.be.closeTo(Math.PI / 180, 0.002);
			shapes.forEach(function(shape, index) {
				expect(geometry(win).awaitsAnAnswer(shape.id), 'a change waiting').to.equal(false);
				var now = standOf(shape);
				expect(now.angle - before[index].angle, 'as far').to.be.closeTo(turned, 0.002);
				expect(now.x, 'the middle stays across').to.be.closeTo(before[index].x, 20);
				expect(now.y, 'the middle stays down').to.be.closeTo(before[index].y, 20);
			});
		});

		// Return on it switches to shearing
		cy.then(function() {
			pressOn(win, 'each.' + theShapes(win)[1].id + '.turning', 'Enter');
		});

		cy.wrap(null).should(function() {
			var section = win.app.sectionContainer.sections.find(function(one) {
				return one.name.indexOf('selected-object') === 0;
			});
			expect(section.handleMode(), 'the mode').to.equal('shear');
		});
	});

	it('Keys that take a side past the other one mirror the shape and go on.', function() {
		var win = this.win;
		var small;
		var was;
		var steps;
		selectBoth(win);

		// the right side of the small shape, which is stepped to the left past its left side; a
		// small step first, so the large ones go past the side rather than onto it
		cy.then(function() {
			small = theShapes(win)[1];
			was = boxOf(small);
			steps = Math.ceil((was.width - 57) / 567) + 2;
			pressOn(win, 'each.' + small.id + '.5.0.0', 'ArrowLeft');
		});
		cy.then(function() {
			for (var step = 0; step < steps; ++step) {
				cy.realPress(['Shift', 'ArrowLeft']);
				cy.then(function() {
					return helper.processToIdle(win);
				});
			}
		});

		// it lies to the left of where its left side stood, as wide as the steps went past it,
		// and the keyboard is on the handle at its far left
		cy.wrap(null).should(function() {
			var now = theShapes(win).find(function(one) { return one.id === small.id; });
			var ends = [now.transform[4], now.transform[4] + now.transform[0]];
			expect(Math.max.apply(null, ends), 'the side that stays').to.be.closeTo(was.left, 15);
			expect(Math.min.apply(null, ends), 'the side the keys took')
				.to.be.closeTo(was.left + was.width - 57 - steps * 567, 15);

			var section = win.app.sectionContainer.sections.find(function(one) {
				return one.name.indexOf('selected-object') === 0;
			});
			var own = section.handles().filter(function(handle) {
				return handle.of === small.id && handle.name.indexOf('turning') < 0;
			});
			var active = section.travel.activeHandle();
			expect(active && active.of, 'the keyboard on the shape').to.equal(small.id);
			own.forEach(function(handle) {
				expect(active.point.x, 'the far left').to.be.at.most(handle.point.x + 1);
			});
		});
	});

	it('Keys go on past a side that a step put exactly onto the other one.', function() {
		var win = this.win;
		var small;
		var was;
		selectBoth(win);

		// the small shape is three large steps wide, so the third one leaves it without width
		cy.then(function() {
			small = theShapes(win)[1];
			was = boxOf(small);
			expect(was.width, 'three large steps wide').to.be.closeTo(3 * 567, 1);
			pressOn(win, 'each.' + small.id + '.5.0.0', null);
		});
		for (var step = 0; step < 5; ++step) {
			cy.realPress(['Shift', 'ArrowLeft']);
			cy.then(function() {
				return helper.processToIdle(win);
			});
		}

		// two more steps go on past the left side, with the keyboard on the handle at the far left
		cy.wrap(null).should(function() {
			var now = theShapes(win).find(function(one) { return one.id === small.id; });
			var ends = [now.transform[4], now.transform[4] + now.transform[0]];
			expect(Math.max.apply(null, ends), 'the side that stays').to.be.closeTo(was.left, 15);
			expect(Math.min.apply(null, ends), 'the side the keys took')
				.to.be.closeTo(was.left - 2 * 567, 25);

			var section = win.app.sectionContainer.sections.find(function(one) {
				return one.name.indexOf('selected-object') === 0;
			});
			var active = section.travel.activeHandle();
			expect(active && active.of, 'the keyboard on the shape').to.equal(small.id);
			section.handles().filter(function(handle) {
				return handle.of === small.id && handle.name.indexOf('turning') < 0;
			}).forEach(function(handle) {
				expect(active.point.x, 'the far left').to.be.at.most(handle.point.x + 1);
			});
		});
	});

	// which handles the selection shows now: each shape's own ones, those of the frame round
	// both, or both kinds
	function groupsShown(win) {
		var own = shownHandles(win).some(function(handle) {
			return handle.name.indexOf('each.') === 0;
		});
		var common = handleAt(win, '1.0.0') !== undefined;
		return [own ? 'each' : '', common ? 'framing' : ''].filter(Boolean).join(',');
	}

	// the list in the debug panel that chooses the handles of several selected objects
	function theChoice() {
		return cy.cGet('label').contains('span', 'Multiselection').parent().find('select');
	}

	it('The debug panel chooses between common handles, own handles and both.', function() {
		var win = this.win;
		// the panel goes first, as opening it ends the selection
		cy.then(function() {
			win.app.map._debug.toggle();
		});
		selectBoth(win);
		theChoice().should('have.value', 'both');
		cy.wrap(null).should(function() {
			expect(groupsShown(win), 'both kinds at first').to.equal('each,framing');
		});

		theChoice().select('frame');
		cy.wrap(null).should(function() {
			expect(win.prefs.get('vectorMultiSelection')).to.equal('frame');
			expect(groupsShown(win), 'the common handles alone').to.equal('framing');
		});

		theChoice().select('each');
		cy.wrap(null).should(function() {
			expect(win.prefs.get('vectorMultiSelection')).to.equal('each');
			expect(groupsShown(win), 'the own handles alone').to.equal('each');
		});

		theChoice().select('both');
		cy.wrap(null).should(function() {
			expect(win.prefs.get('vectorMultiSelection')).to.equal('both');
			expect(groupsShown(win), 'both kinds again').to.equal('each,framing');
		});
		cy.then(function() {
			win.app.map._debug.toggle();
		});
	});
});
