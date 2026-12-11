/* -*- js-indent-level: 8 -*- */
/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');

function geometry(win) {
	return win.app.sectionContainer.getSectionWithName(
		win.app.CSections.RenderGeometry.name).constructor;
}

function onThePage(win) {
	var found = [];
	geometry(win).currentPart().objects.forEach(function(object) {
		if (object.id && !object.parent)
			found.push(object);
	});
	return found;
}

// An embedded object on a vector slide, a chart, shown and entered as a group is.
describe(['tagdesktop'], 'An embedded object as a group on a vector slide', function() {

	beforeEach(function() {
		cy.viewport(1920, 1080);
		var path = helper.setupDocument('impress/chart_3d.fodp');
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

	function theChart(win) {
		return onThePage(win).find(function(object) { return object.objectKind === 23; });
	}

	// the buttons beside the bands, and whether each is pale
	function buttons(win) {
		var found = {};
		win.eval('GraphicSelection').groupButtons.forEach(function(button) {
			found[button.role] = button.getHTMLObject().classList.contains('group-button-off');
		});
		return found;
	}

	function selectTheChart(win) {
		cy.wrap(null).should(function() {
			expect(theChart(win), 'the chart').to.not.equal(undefined);
		});
		cy.then(function() {
			win.eval('GraphicSelection').selectObjects([theChart(win).id]);
		});
		cy.wrap(null).should(function() {
			expect(JSON.stringify(buttons(win)), 'the buttons and whether each is pale')
				.to.equal(JSON.stringify({ enter: false, leave: true, group: true, ungroup: false }));
		});
	}

	function buttonOf(win, role) {
		var found;
		win.eval('GraphicSelection').groupButtons.forEach(function(button) {
			if (button.role === role)
				found = button;
		});
		return found;
	}

	it('A selected chart has the band and the column of a group, and Enter activates it.', function() {
		var win = this.win;
		selectTheChart(win);
		cy.then(function() {
			expect(buttonOf(win, 'ungroup').getHTMLObject().getAttribute('data-cooltip'),
				'Ungroup breaks it').to.contain('Break');
		});

		cy.then(function() {
			win.eval('GraphicSelection').pressTheGroupButton(theChart(win).id, 'enter');
		});
		cy.wrap(null).should(function() {
			expect(win.eval('GraphicSelection').inPlaceActive, 'the chart active').to.equal(true);
		});
	});

	it('The button in the place of Ungroup breaks the chart into one group of its shapes.', function() {
		var win = this.win;
		var before;
		selectTheChart(win);
		cy.then(function() {
			before = onThePage(win).length;
			win.eval('GraphicSelection').pressTheGroupButton(theChart(win).id, 'ungroup');
		});
		cy.wrap(null).should(function() {
			expect(theChart(win), 'the chart').to.equal(undefined);
			// the chart's place is taken by one group, which is selected
			expect(onThePage(win).length, 'one object in the place of the chart').to.equal(before);
			var selected = win.eval('GraphicSelection').selectedObjectIDs;
			expect(selected.length, 'one selected').to.equal(1);
			// a group, holding the shapes of the chart
			var members = 0;
			geometry(win).currentPart().objects.forEach(function(object) {
				if (object.parent === selected[0]) ++members;
			});
			expect(members, 'the shapes of the chart').to.be.above(1);
			// the chart's 3D groups are gone, its scene stays
			var scenes = 0;
			geometry(win).currentPart().objects.forEach(function(object) {
				if (object.objectKind === 202) ++scenes;
			});
			expect(scenes, 'one 3D scene and no 3D groups').to.equal(1);
		});
	});

	it('Break on an active chart leaves it and breaks it.', function() {
		var win = this.win;
		var chart;
		selectTheChart(win);
		cy.then(function() {
			chart = theChart(win).id;
			win.eval('GraphicSelection').pressTheGroupButton(chart, 'enter');
		});
		cy.wrap(null).should(function() {
			expect(win.eval('GraphicSelection').inPlaceActive, 'the chart active').to.equal(true);
		});

		cy.then(function() {
			win.eval('GraphicSelection').pressTheGroupButton(chart, 'ungroup');
		});
		cy.wrap(null).should(function() {
			expect(win.eval('GraphicSelection').inPlaceActive, 'the chart left').to.equal(false);
			expect(theChart(win), 'the chart').to.equal(undefined);
			var selected = win.eval('GraphicSelection').selectedObjectIDs;
			expect(selected.length, 'what it broke into, selected').to.equal(1);
		});
	});

	it('An active chart keeps the band and the column, and Leave leaves it with the chart selected.', function() {
		var win = this.win;
		var chart;
		selectTheChart(win);
		cy.then(function() {
			chart = theChart(win).id;
			win.eval('GraphicSelection').pressTheGroupButton(chart, 'enter');
		});
		cy.wrap(null).should(function() {
			var selection = win.eval('GraphicSelection');
			expect(selection.inPlaceActive, 'the chart active').to.equal(true);
			expect(selection.selectionSection && selection.selectionSection.name, 'its band')
				.to.equal('active-object-' + chart);
			expect(JSON.stringify(buttons(win)), 'Leave and Break on')
				.to.equal(JSON.stringify({ enter: true, leave: false, group: true, ungroup: false }));
			// what lies around it is shown as around an entered group, with no cover over it
			expect(win.app.map._docLayer._oleCSelections.empty(), 'no cover').to.equal(true);
		});

		cy.then(function() {
			win.eval('GraphicSelection').pressTheGroupButton(chart, 'leave');
		});
		cy.wrap(null).should(function() {
			var selection = win.eval('GraphicSelection');
			expect(selection.inPlaceActive, 'the chart left').to.equal(false);
			expect(selection.selectedObjectIDs, 'the chart selected').to.deep.equal([chart]);
			expect(JSON.stringify(buttons(win)), 'the column of the selected chart')
				.to.equal(JSON.stringify({ enter: false, leave: true, group: true, ungroup: false }));
		});
	});
});

// The pieces of a formula's picture, which is what a formula breaks into.
describe(['tagdesktop'], 'An embedded formula broken on a vector slide', function() {

	beforeEach(function() {
		cy.viewport(1920, 1080);
		var path = helper.setupDocument('impress/embedded_formula.fodp');
		helper.loadDocument(path, true, undefined, undefined, 'vector=true');
		cy.getFrameWindow().then(function(win) {
			this.win = win;
			cy.wrap(null).should(function() {
				expect(win.app.impress.partList).to.have.length.greaterThan(0);
			});
			return helper.processToIdle(win);
		}.bind(this));
	});

	it('Break gives one group of the pieces of the formula, selected.', function() {
		var win = this.win;
		var formula;
		cy.wrap(null).should(function() {
			formula = onThePage(win).find(function(object) { return object.objectKind === 23; });
			expect(formula, 'the formula').to.not.equal(undefined);
		});
		cy.then(function() {
			win.eval('GraphicSelection').selectObjects([formula.id]);
			win.eval('GraphicSelection').pressTheGroupButton(formula.id, 'ungroup');
		});
		cy.wrap(null).should(function() {
			var page = onThePage(win);
			expect(page.length, 'one object in the place of the formula').to.equal(1);
			expect(page[0].objectKind, 'no formula').to.not.equal(23);
			expect(win.eval('GraphicSelection').selectedObjectIDs, 'it is selected')
				.to.deep.equal([page[0].id]);
			var members = 0;
			geometry(win).currentPart().objects.forEach(function(object) {
				if (object.parent === page[0].id) ++members;
			});
			expect(members, 'the pieces of the formula').to.be.above(1);
		});
	});
});

// A drawing and a presentation embedded on a slide, each of a page with a rectangle, an ellipse,
// a group of two rectangles and a text.
[
	{ kind: 'drawing', file: 'impress/embedded_draw.fodp' },
	{ kind: 'presentation', file: 'impress/embedded_impress.odp' },
].forEach(function(embedded) {
	describe(['tagdesktop'], 'An embedded ' + embedded.kind + ' broken on a vector slide', function() {

		beforeEach(function() {
			cy.viewport(1920, 1080);
			var path = helper.setupDocument(embedded.file);
			helper.loadDocument(path, true, undefined, undefined, 'vector=true');
			cy.getFrameWindow().then(function(win) {
				this.win = win;
				cy.wrap(null).should(function() {
					expect(win.app.impress.partList).to.have.length.greaterThan(0);
				});
				return helper.processToIdle(win);
			}.bind(this));
		});

		it('Break gives one group of the shapes of its page, selected.', function() {
			var win = this.win;
			var object;
			cy.wrap(null).should(function() {
				object = onThePage(win).find(function(one) { return one.objectKind === 23; });
				expect(object, 'the embedded ' + embedded.kind).to.not.equal(undefined);
			});
			cy.then(function() {
				win.eval('GraphicSelection').selectObjects([object.id]);
				win.eval('GraphicSelection').pressTheGroupButton(object.id, 'ungroup');
			});
			cy.wrap(null).should(function() {
				var page = onThePage(win);
				expect(page.length, 'one object in its place').to.equal(1);
				expect(page[0].objectKind, 'no embedded object').to.not.equal(23);
				expect(win.eval('GraphicSelection').selectedObjectIDs, 'it is selected')
					.to.deep.equal([page[0].id]);
				var membersOf = function(id) {
					var found = [];
					geometry(win).currentPart().objects.forEach(function(one) {
						if (one.parent === id) found.push(one);
					});
					return found;
				};
				// the four shapes of the page, where its picture would give many pieces
				var members = membersOf(page[0].id);
				expect(members.length, 'the shapes of the page').to.equal(4);
				var groups = members.filter(function(one) { return membersOf(one.id).length === 2; });
				expect(groups.length, 'the group of two in it').to.equal(1);
			});
		});
	});
});
