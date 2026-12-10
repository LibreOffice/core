/* -*- js-indent-level: 8 -*- */
/* global describe it cy beforeEach afterEach require expect */

var helper = require('../../common/helper');

// The popup to choose the mode of a turn handle on a vector slide: two 3D scenes and a shape.
describe(['tagdesktop'], 'The popup to choose the mode of a handle', function() {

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
		this.win.prefs.remove('vectorOtherModeDelay');
		this.win.eval('Turn3DInteraction').pairInUse = 0;
	});

	function geometry(win) {
		return win.app.sectionContainer.getSectionWithName(win.app.CSections.RenderGeometry.name)
			.constructor;
	}

	function selection(win) {
		return win.eval('GraphicSelection').selectionSection;
	}

	// the first top level object of that kind, the largest where there are several
	function firstOfKind(win, test) {
		var found = [];
		geometry(win).currentPart().objects.forEach(function(object) {
			if (object.id && object.parent === 0 && test(object.objectKind))
				found.push(object);
		});
		found.sort(function(one, other) { return other.width - one.width; });
		return found[0];
	}

	function select(win, test, handleName) {
		cy.wrap(null).should(function() {
			expect(firstOfKind(win, test), 'the object').to.not.equal(undefined);
		});
		cy.then(function() {
			win.eval('GraphicSelection').selectObjects([firstOfKind(win, test).id]);
		});
		cy.wrap(null).should(function() {
			var names = selection(win).handles().map(function(handle) { return handle.name; });
			expect(names, 'the handles').to.include(handleName);
		});
	}

	function selectTheScene(win) {
		select(win, function(kind) { return kind === 202; }, 'turn3d');
	}

	function selectTheShape(win) {
		select(win, function(kind) { return kind !== 202; }, 'rotate');
	}

	function keyboardOn(win, name) {
		cy.then(function() {
			win.document.getElementById('clipboard-area').focus();
			selection(win).travel.goTo(name);
			expect(selection(win).travel.whichIsActive()).to.equal(name);
		});
	}

	// where that handle is drawn, in CSS pixels of the page
	function placeOf(win, name) {
		var handle = selection(win).handles().find(function(one) { return one.name === name; });
		var drawnAt = win.eval('HandleLook').drawnAt(handle);
		var canvas = win.document.getElementById('document-canvas').getBoundingClientRect();
		return {
			x: canvas.left + drawnAt.vX / win.app.dpiScale,
			y: canvas.top + drawnAt.vY / win.app.dpiScale,
		};
	}

	function pairInUse(win) {
		return win.eval('Turn3DInteraction').pairInUse;
	}

	it('Return on the 3D handle shows a button for each pair, and the keys choose one.', function() {
		var win = this.win;
		selectTheScene(win);
		keyboardOn(win, 'turn3d');
		cy.realPress('Enter');

		cy.cGet('.mode-chooser .mode-chooser-button').should('have.length', 3);
		cy.cGet('.mode-chooser-button.current').should('have.attr', 'aria-label', 'Turn about Y and X');
		// the pair stays until one is chosen
		cy.then(function() {
			expect(pairInUse(win)).to.equal(0);
		});

		cy.realPress('ArrowRight');
		cy.realPress('Enter');
		cy.cGet('.mode-chooser').should('not.exist');
		cy.then(function() {
			expect(pairInUse(win), 'the next pair').to.equal(1);
		});
	});

	it('Esc closes the popup with the mode as it was.', function() {
		var win = this.win;
		selectTheScene(win);
		keyboardOn(win, 'turn3d');
		cy.realPress('Enter');
		cy.cGet('.mode-chooser').should('exist');

		cy.realPress('ArrowRight');
		cy.realPress('Escape');
		cy.cGet('.mode-chooser').should('not.exist');
		cy.then(function() {
			expect(pairInUse(win)).to.equal(0);
		});
	});

	it('Space on the handle goes on to the next mode without the popup.', function() {
		var win = this.win;
		selectTheScene(win);
		keyboardOn(win, 'turn3d');
		cy.realPress('Space');
		cy.then(function() {
			expect(pairInUse(win)).to.equal(1);
		});
		cy.cGet('.mode-chooser').should('not.exist');
	});

	it('The mouse resting on the turn handle of a shape brings up turning and shearing to click.', function() {
		var win = this.win;
		cy.then(function() {
			win.prefs.set('vectorOtherModeDelay', '0');
		});
		selectTheShape(win);
		cy.then(function() {
			var at = placeOf(win, 'rotate');
			cy.cGet('body').realMouseMove(at.x - 30, at.y);
			cy.cGet('body').realMouseMove(at.x, at.y);
		});

		cy.cGet('.mode-chooser .mode-chooser-button').should('have.length', 2);
		cy.cGet('.mode-chooser-button.current').should('have.attr', 'aria-label', 'Turn');
		// each button shows the handle's symbol in its mode
		cy.then(function() {
			win.document.querySelectorAll('.mode-chooser-symbol').forEach(function(symbol) {
				var pixels = symbol.getContext('2d')
					.getImageData(0, 0, symbol.width, symbol.height).data;
				var painted = 0;
				for (var at = 3; at < pixels.length; at += 4)
					if (pixels[at] > 0)
						++painted;
				expect(painted, 'the symbol painted').to.be.above(20);
			});
		});
		// the button of the mode in use comes up under the mouse
		cy.then(function() {
			var at = placeOf(win, 'rotate');
			var box = win.document.querySelector('.mode-chooser-button.current')
				.getBoundingClientRect();
			expect(Math.abs((box.left + box.right) / 2 - at.x), 'across').to.be.below(2);
			expect(Math.abs((box.top + box.bottom) / 2 - at.y), 'down').to.be.below(2);
		});

		cy.cGet('.mode-chooser-button[aria-label="Shear"]').click();
		cy.cGet('.mode-chooser').should('not.exist');
		cy.then(function() {
			expect(selection(win).handleMode()).to.equal('shear');
		});
	});

	it('The mouse going away from the popup closes it.', function() {
		var win = this.win;
		cy.then(function() {
			win.prefs.set('vectorOtherModeDelay', '0');
		});
		selectTheShape(win);
		cy.then(function() {
			var at = placeOf(win, 'rotate');
			cy.cGet('body').realMouseMove(at.x - 30, at.y);
			cy.cGet('body').realMouseMove(at.x, at.y);
		});
		cy.cGet('.mode-chooser').should('exist');

		cy.then(function() {
			var at = placeOf(win, 'rotate');
			cy.cGet('body').realMouseMove(at.x + 300, at.y);
		});
		cy.cGet('.mode-chooser').should('not.exist');
		cy.then(function() {
			expect(selection(win).handleMode()).to.equal('turn');
		});
	});

	it('A press held on the handle brings the popup up, and letting go on a mode chooses it.', function() {
		var win = this.win;
		selectTheShape(win);
		cy.then(function() {
			var at = placeOf(win, 'rotate');
			cy.cGet('body').realMouseMove(at.x, at.y);
			cy.cGet('body').realMouseDown({ x: at.x, y: at.y });
		});
		cy.cGet('.mode-chooser .mode-chooser-button').should('have.length', 2);
		// nothing turned while the press was held
		cy.then(function() {
			expect(selection(win).handleMode()).to.equal('turn');
		});

		cy.then(function() {
			var box = win.document.querySelector('.mode-chooser-button[aria-label="Shear"]')
				.getBoundingClientRect();
			var x = (box.left + box.right) / 2;
			var y = (box.top + box.bottom) / 2;
			cy.cGet('body').realMouseMove(x, y);
			cy.cGet('body').realMouseUp({ x: x, y: y });
		});
		cy.cGet('.mode-chooser').should('not.exist');
		cy.then(function() {
			expect(selection(win).handleMode()).to.equal('shear');
		});
	});

	it('The popup goes with the selection it came up for.', function() {
		var win = this.win;
		selectTheScene(win);
		keyboardOn(win, 'turn3d');
		cy.realPress('Enter');
		cy.cGet('.mode-chooser').should('exist');

		cy.then(function() {
			win.eval('GraphicSelection').selectObjects([]);
		});
		cy.cGet('.mode-chooser').should('not.exist');
	});
});
