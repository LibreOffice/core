/* -*- js-indent-level: 8 -*- */
/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');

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

	it('The button in the place of Ungroup breaks the chart into shapes.', function() {
		var win = this.win;
		selectTheChart(win);
		cy.then(function() {
			win.eval('GraphicSelection').pressTheGroupButton(theChart(win).id, 'ungroup');
		});
		cy.wrap(null).should(function() {
			expect(theChart(win), 'the chart').to.equal(undefined);
			expect(onThePage(win).length, 'what it broke into').to.be.above(0);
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
