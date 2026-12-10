/* -*- js-indent-level: 8 -*- */
/* global describe it cy beforeEach afterEach require expect */

var helper = require('../../common/helper');

// Turning several 3D scenes at once on a vector slide: two scenes of different sizes, a cube in
// each, selected together.
describe(['tagdesktop'], 'A 3D turn of several scenes on a vector slide', function() {

	beforeEach(function() {
		cy.viewport(1920, 1080);
		var path = helper.setupDocument('impress/scene_3d_two.fodp');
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

	function geometry(win) {
		return win.app.sectionContainer.getSectionWithName(
			win.app.CSections.RenderGeometry.name).constructor;
	}

	// the two scenes, the larger one first
	function theScenes(win) {
		var found = [];
		geometry(win).currentPart().objects.forEach(function(object) {
			if (object.id && object.objectKind === 202 && object.parent === 0)
				found.push(object);
		});
		return found.sort(function(one, other) { return other.width - one.width; });
	}

	function onCanvas(win, x, y) {
		var visible = win.app.activeDocument.activeLayout.viewedRectangle;
		var scale = win.app.twipsToPixels / win.app.dpiScale;
		return {
			x: x * scale - visible.pX1 / win.app.dpiScale,
			y: y * scale - visible.pY1 / win.app.dpiScale,
		};
	}

	function selection(win) {
		return win.eval('GraphicSelection').selectionSection;
	}

	function handlesOfKind(win, kind) {
		var section = selection(win);
		return section ? section.handles().filter(function(handle) {
			return handle.kind === kind;
		}) : [];
	}

	// the turn part of a 3D transform, without where it moves to
	function turnOf(values) {
		return [0, 1, 2, 4, 5, 6, 8, 9, 10].map(function(at) { return values[at]; });
	}

	function isIdentity(values) {
		var identity = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1];
		return values.every(function(value, at) {
			return Math.abs(value - identity[at]) < 1e-9;
		});
	}

	function expectTheSameTurn(one, other) {
		turnOf(one).forEach(function(value, at) {
			expect(value, 'the same turn').to.be.closeTo(turnOf(other)[at], 1e-6);
		});
	}

	function selectBoth(win) {
		cy.wrap(null).should(function() {
			expect(theScenes(win), 'the scenes').to.have.length(2);
		});
		cy.then(function() {
			win.eval('GraphicSelection').selectObjects(theScenes(win).map(function(scene) {
				return scene.id;
			}));
		});
		cy.wrap(null).should(function() {
			expect(handlesOfKind(win, 'EachTurn3D'), 'a handle in each scene').to.have.length(2);
		});
	}

	it('Each selected scene has its own handle to turn in 3D, and the frame has none.', function() {
		var win = this.win;
		selectBoth(win);
		cy.then(function() {
			expect(handlesOfKind(win, 'turn3d'), 'the handle of the frame').to.have.length(0);
			var scenes = theScenes(win);
			handlesOfKind(win, 'EachTurn3D').forEach(function(handle) {
				var scene = scenes.find(function(one) { return one.id === handle.of; });
				expect(handle.point.x, 'in the middle').to.be.closeTo(scene.x + scene.width / 2, 30);
			});
		});
	});

	it('A drag of the handle of one scene turns both by the same angles, as one step to undo.', function() {
		var win = this.win;
		var handle;
		var width;
		selectBoth(win);

		// half the width of the larger scene across turns by an eighth about the upright axis
		cy.then(function() {
			var large = theScenes(win)[0];
			width = large.width;
			handle = handlesOfKind(win, 'EachTurn3D').find(function(one) {
				return one.of === large.id;
			});
			var from = onCanvas(win, handle.point.x, handle.point.y);
			var drag = cy.cGet('#document-canvas').trigger('mousedown', from.x, from.y,
				{ button: 0, buttons: 1 });
			for (var step = 1; step <= 10; ++step) {
				var place = onCanvas(win, handle.point.x + width / 2 * step / 10, handle.point.y);
				drag = drag.trigger('mousemove', place.x, place.y, { button: 0, buttons: 1 });
			}
		});
		cy.then(function() {
			var interaction = selection(win).interaction;
			expect(interaction.reading()).to.equal('Y 45°  X 0°');
			expect(interaction.changesIn3D(), 'a change for each scene').to.have.length(2);
		});
		cy.then(function() {
			var to = onCanvas(win, handle.point.x + width / 2, handle.point.y);
			cy.cGet('#document-canvas').trigger('mouseup', to.x, to.y, { button: 0, buttons: 0 });
		});

		cy.wrap(null).should(function() {
			var scenes = theScenes(win);
			expect(isIdentity(scenes[0].scene3D.transformation), 'the large one turned')
				.to.equal(false);
			expect(isIdentity(scenes[1].scene3D.transformation), 'the small one turned')
				.to.equal(false);
			expectTheSameTurn(scenes[0].scene3D.transformation, scenes[1].scene3D.transformation);
		});

		// one undo takes both back
		cy.then(function() {
			helper.typeIntoDocument('{ctrl}z');
		});
		cy.wrap(null).should(function() {
			theScenes(win).forEach(function(scene) {
				expect(isIdentity(scene.scene3D.transformation), 'undone').to.equal(true);
			});
		});
	});

	it('An arrow key on the handle of one scene turns both by a step.', function() {
		var win = this.win;
		selectBoth(win);
		cy.then(function() {
			var small = theScenes(win)[1];
			win.document.getElementById('clipboard-area').focus();
			selection(win).travel.goTo('each.' + small.id + '.turn3d');
			expect(selection(win).travel.whichIsActive()).to.equal('each.' + small.id + '.turn3d');
		});
		cy.realPress('ArrowRight');

		cy.wrap(null).should(function() {
			var scenes = theScenes(win);
			expect(isIdentity(scenes[0].scene3D.transformation), 'the large one turned')
				.to.equal(false);
			expect(isIdentity(scenes[1].scene3D.transformation), 'the small one turned')
				.to.equal(false);
			expectTheSameTurn(scenes[0].scene3D.transformation, scenes[1].scene3D.transformation);
			// one degree about the upright axis
			expect(scenes[0].scene3D.transformation[0]).to.be.closeTo(Math.cos(Math.PI / 180), 1e-6);
		});
	});

	// puts the keyboard on the handle of the small scene that turns in 3D
	function keyboardOnTheSmallScene(win) {
		cy.then(function() {
			var small = theScenes(win)[1];
			win.document.getElementById('clipboard-area').focus();
			selection(win).travel.goTo('each.' + small.id + '.turn3d');
			expect(selection(win).travel.whichIsActive()).to.equal('each.' + small.id + '.turn3d');
		});
	}

	it('Keys pressed before the engine answers each turn both scenes on by a step.', function() {
		var win = this.win;
		selectBoth(win);
		keyboardOnTheSmallScene(win);
		for (var step = 0; step < 5; ++step)
			cy.realPress('ArrowRight');

		cy.wrap(null).should(function() {
			var scenes = theScenes(win);
			expectTheSameTurn(scenes[0].scene3D.transformation, scenes[1].scene3D.transformation);
			expect(scenes[0].scene3D.transformation[0], 'five degrees about the upright axis')
				.to.be.closeTo(Math.cos(5 * Math.PI / 180), 1e-6);
		});
	});

	it('0 on the handle of one scene takes the turns of both away.', function() {
		var win = this.win;
		selectBoth(win);
		keyboardOnTheSmallScene(win);
		cy.realPress(['Shift', 'ArrowRight']);
		cy.wrap(null).should(function() {
			theScenes(win).forEach(function(scene) {
				expect(isIdentity(scene.scene3D.transformation), 'turned').to.equal(false);
			});
		});

		cy.realPress('0');
		cy.wrap(null).should(function() {
			theScenes(win).forEach(function(scene) {
				turnOf(scene.scene3D.transformation).forEach(function(value, at) {
					expect(value, 'upright').to.be.closeTo([1, 0, 0, 0, 1, 0, 0, 0, 1][at], 1e-6);
				});
			});
		});
	});

	it('0 with the keyboard on no handle takes the turns in 3D of both scenes away.', function() {
		var win = this.win;
		selectBoth(win);
		keyboardOnTheSmallScene(win);
		cy.realPress(['Shift', 'ArrowRight']);
		cy.wrap(null).should(function() {
			theScenes(win).forEach(function(scene) {
				expect(isIdentity(scene.scene3D.transformation), 'turned').to.equal(false);
			});
		});

		cy.then(function() {
			selection(win).travel.leave();
			expect(selection(win).travel.whichIsActive()).to.equal(null);
		});
		cy.realPress('0');
		cy.wrap(null).should(function() {
			theScenes(win).forEach(function(scene) {
				turnOf(scene.scene3D.transformation).forEach(function(value, at) {
					expect(value, 'upright').to.be.closeTo([1, 0, 0, 0, 1, 0, 0, 0, 1][at], 1e-6);
				});
			});
		});
	});

	// how the content of a scene leans on the page, in radians
	function leanOf(win, scene) {
		return win.eval('SelectionSection').leanOf(scene.id);
	}

	// how far two angles are apart, the shorter way round
	function apart(one, other) {
		return Math.abs(Math.atan2(Math.sin(one - other), Math.cos(one - other)));
	}

	it('A scene whose content leans has its turn handle leaning, and 0 on it stands the content upright.', function() {
		var win = this.win;
		var large;
		var tilted;
		cy.wrap(null).should(function() {
			expect(theScenes(win), 'the scenes').to.have.length(2);
		});
		cy.then(function() {
			large = theScenes(win)[0];
			win.eval('GraphicSelection').selectObjects([large.id]);
		});
		cy.wrap(null).should(function() {
			expect(handlesOfKind(win, 'turn3d').concat(handlesOfKind(win, 'EachTurn3D')),
				'the handle to turn in 3D').to.have.length.greaterThan(0);
		});

		// a turn about the axis towards the viewer leans the content, one about the axis across
		// tilts it, which is no lean
		cy.then(function() {
			var turn3D = win.eval('Turn3DInteraction');
			turn3D.pairInUse = turn3D.pairs.findIndex(function(pair) {
				return pair.join('') === 'zx';
			});
			var handle = handlesOfKind(win, 'turn3d').concat(handlesOfKind(win, 'EachTurn3D'))[0];
			win.document.getElementById('clipboard-area').focus();
			selection(win).travel.goTo(handle.name);
		});
		cy.realPress(['Shift', 'ArrowRight']);
		cy.wrap(null).should(function() {
			expect(apart(leanOf(win, theScenes(win)[0]), 0), 'leans').to.be.greaterThan(0.1);
		});
		cy.realPress(['Shift', 'ArrowUp']);
		cy.wrap(null).should(function() {
			expect(theScenes(win)[0].scene3D.transformation[10], 'tilted').to.be.lessThan(0.99);
		});

		cy.wrap(null).should(function() {
			var lean = leanOf(win, theScenes(win)[0]);
			var turning = handlesOfKind(win, win.eval('SelectionSection').turningKind);
			expect(turning, 'the turn handle').to.have.length(1);
			expect(apart(turning[0].turnedBy, lean), 'it leans with the content')
				.to.be.lessThan(0.01);
		});

		cy.then(function() {
			tilted = theScenes(win)[0].scene3D.transformation[10];
			selection(win).travel.goTo(
				handlesOfKind(win, win.eval('SelectionSection').turningKind)[0].name);
		});
		cy.realPress('0');
		cy.wrap(null).should(function() {
			var scene = theScenes(win)[0];
			expect(apart(leanOf(win, scene), 0), 'upright on the page').to.be.lessThan(0.002);
			expect(scene.scene3D.transformation[10], 'still tilted').to.be.closeTo(tilted, 0.02);
		});
	});

	// the turned rectangle below the scenes
	function theRectangle(win) {
		var found = null;
		geometry(win).currentPart().objects.forEach(function(object) {
			if (object.id && object.objectKind !== 202 && object.parent === 0 && !object.scene3D)
				found = object;
		});
		return found;
	}

	function turnOfTheRectangle(win) {
		var mapping = geometry(win).transformOf(theRectangle(win).id);
		return Math.atan2(mapping.b, mapping.a);
	}

	it('0 with the keyboard on no handle takes the 2D turns away where a 2D shape is selected too.', function() {
		var win = this.win;
		var tilted;
		cy.wrap(null).should(function() {
			expect(theScenes(win), 'the scenes').to.have.length(2);
			expect(theRectangle(win), 'the rectangle').to.not.equal(null);
			expect(apart(turnOfTheRectangle(win), 0), 'the rectangle is turned').to.be.greaterThan(0.1);
		});
		cy.then(function() {
			var large = theScenes(win)[0];
			win.eval('GraphicSelection').selectObjects([large.id, theRectangle(win).id]);
		});
		cy.wrap(null).should(function() {
			expect(handlesOfKind(win, 'EachTurn3D'), 'the scene\'s handle').to.have.length(1);
		});

		// the scene leans, about the axis towards the viewer, and tilts
		cy.then(function() {
			var turn3D = win.eval('Turn3DInteraction');
			turn3D.pairInUse = turn3D.pairs.findIndex(function(pair) {
				return pair.join('') === 'zx';
			});
			win.document.getElementById('clipboard-area').focus();
			selection(win).travel.goTo(handlesOfKind(win, 'EachTurn3D')[0].name);
		});
		cy.realPress(['Shift', 'ArrowRight']);
		cy.wrap(null).should(function() {
			expect(apart(leanOf(win, theScenes(win)[0]), 0), 'leans').to.be.greaterThan(0.1);
		});
		cy.realPress(['Shift', 'ArrowUp']);
		cy.wrap(null).should(function() {
			expect(theScenes(win)[0].scene3D.transformation[10], 'tilted').to.be.lessThan(0.99);
		});

		cy.then(function() {
			tilted = theScenes(win)[0].scene3D.transformation[10];
			selection(win).travel.leave();
		});
		cy.realPress('0');
		cy.wrap(null).should(function() {
			var scene = theScenes(win)[0];
			expect(apart(turnOfTheRectangle(win), 0), 'the rectangle upright').to.be.lessThan(0.001);
			expect(apart(leanOf(win, scene), 0), 'the scene upright on the page').to.be.lessThan(0.002);
			expect(scene.scene3D.transformation[10], 'still tilted').to.be.closeTo(tilted, 0.02);
		});
	});

	it('With the frame\'s handles alone each scene keeps its own handle to turn all in 3D.', function() {
		var win = this.win;
		cy.then(function() {
			win.prefs.set('vectorMultiSelection', 'frame');
		});
		selectBoth(win);
		cy.then(function() {
			expect(handlesOfKind(win, 'turn3d'), 'the handle of the frame').to.have.length(0);
			var own = selection(win).handles().filter(function(handle) {
				return handle.name.indexOf('each.') === 0;
			});
			expect(own.map(function(handle) { return handle.kind; }), 'only the 3D handles')
				.to.deep.equal(['EachTurn3D', 'EachTurn3D']);
		});

		keyboardOnTheSmallScene(win);
		cy.realPress('ArrowRight');
		cy.wrap(null).should(function() {
			var scenes = theScenes(win);
			expect(isIdentity(scenes[0].scene3D.transformation), 'the large one turned').to.equal(false);
			expectTheSameTurn(scenes[0].scene3D.transformation, scenes[1].scene3D.transformation);
		});
	});
});
