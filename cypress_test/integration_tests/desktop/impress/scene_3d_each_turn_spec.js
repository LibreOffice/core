/* -*- js-indent-level: 8 -*- */
/* global describe it cy beforeEach require expect */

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
});
