/* -*- js-indent-level: 8 -*- */
/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');

// The column of buttons beside the band of a group on a vector slide: a group of three
// rectangles.
describe(['tagdesktop'], 'The buttons beside the band of a group', function() {

	beforeEach(function() {
		cy.viewport(1920, 1080);
		var path = helper.setupDocument('impress/group_three_shapes.fodp');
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

	// the objects the page holds at the top, and what that one holds, in their order
	function heldBy(win, parent) {
		var found = [];
		var data = geometry(win).currentPart();
		data.order.forEach(function(id) {
			var object = data.objects.get(id);
			if (object && object.id && object.parent === parent)
				found.push(object.id);
		});
		return found;
	}

	// the buttons beside the bands, by their role, and whether each is pale
	function buttons(win) {
		var found = {};
		win.eval('GraphicSelection').groupButtons.forEach(function(button) {
			found[button.role] = button.getHTMLObject().classList.contains('group-button-off');
		});
		return found;
	}

	it('Group stands in the column of a group always, and groups the objects selected in it.', function() {
		var win = this.win;
		var group;
		var shapes;
		cy.wrap(null).should(function() {
			expect(heldBy(win, 0), 'one group on the page').to.have.length(1);
			group = heldBy(win, 0)[0];
			shapes = heldBy(win, group);
			expect(shapes, 'the rectangles in it').to.have.length(3);
		});

		// the group selected itself has the same column, Group pale, as nothing in it is selected
		cy.then(function() {
			win.eval('GraphicSelection').selectObjects([group]);
		});
		cy.wrap(null).should(function() {
			expect(JSON.stringify(buttons(win)), 'the buttons and whether each is pale')
				.to.equal(JSON.stringify({ enter: false, leave: true, group: true, ungroup: false }));
		});

		// into the group, as its Enter button does
		cy.then(function() {
			win.eval('GraphicSelection').pressTheGroupButton(group, 'enter');
		});
		cy.wrap(null).should(function() {
			expect(win.eval('Interaction').placeOf(win.eval('GraphicSelection').selectionSection
				.selectedObjects()).kind).to.equal('group');
		});

		// one object in it: Group stands in the column, pale
		cy.then(function() {
			win.eval('GraphicSelection').selectObjects([shapes[0]]);
		});
		cy.wrap(null).should(function() {
			expect(JSON.stringify(buttons(win)), 'the buttons and whether each is pale')
				.to.equal(JSON.stringify({ enter: true, leave: false, group: true, ungroup: false }));
		});

		// all objects in it are a group already, Group stays pale
		cy.then(function() {
			win.eval('GraphicSelection').selectObjects(shapes);
		});
		cy.wrap(null).should(function() {
			expect(JSON.stringify(buttons(win)), 'the buttons and whether each is pale')
				.to.equal(JSON.stringify({ enter: true, leave: false, group: true, ungroup: false }));
		});

		// two objects in it: the same column, with Group to press
		cy.then(function() {
			win.eval('GraphicSelection').selectObjects([shapes[0], shapes[1]]);
		});
		cy.wrap(null).should(function() {
			expect(JSON.stringify(buttons(win)), 'the buttons and whether each is pale')
				.to.equal(JSON.stringify({ enter: true, leave: false, group: false, ungroup: false }));
		});

		cy.then(function() {
			win.eval('GraphicSelection').pressTheGroupButton(group, 'group');
		});
		cy.wrap(null).should(function() {
			var inside = heldBy(win, group);
			expect(inside, 'a new group and the third rectangle').to.have.length(2);
			var made = inside.filter(function(id) { return heldBy(win, id).length === 2; });
			expect(made, 'the new group holds the two').to.have.length(1);
		});
	});
});
