/* global describe it cy beforeEach require expect */

const helper = require('../../common/helper');
const desktopHelper = require('../../common/desktop_helper');

describe(['tagdesktop'], 'Convert to curve', function() {

	beforeEach(function() {
		helper.setupAndLoadDocument('draw/to_curve.fodg', false, false, undefined, 'vector=false');
		desktopHelper.switchUIToNotebookbar();
		cy.viewport(1920, 1080);
	});

	function selectObject(position) {
		helper.typeIntoDocument('{esc}');
		for (let i = 0; i < position; i++)
			cy.realPress('Tab');
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});
		cy.getFrameWindow().its('app.definitions.graphicSelection.rectangle')
			.should('not.be.null');
	}

	function selectionKind() {
		return cy.getFrameWindow()
			.its('app.definitions.graphicSelection.extraInfo.typeString');
	}

	function selectionRectangle() {
		return cy.getFrameWindow()
			.its('app.definitions.graphicSelection.rectangle');
	}

	function drawnHandle() {
		return cy.cGet('#test-div-shape-handle-rotation');
	}

	function convertToCurve() {
		cy.getFrameWindow().then(function(win) {
			win.app.map.sendUnoCommand('.uno:ChangeBezier');
			helper.processToIdle(win);
		});
	}

	function openShapeTab() {
		cy.cGet('#Shape-tab-label').should('be.visible').then(function($tab) {
			if (!$tab.hasClass('selected'))
				cy.wrap($tab).click();
		});
		cy.cGet('#Shape-container').should('be.visible');
	}

	function clickConvertToPolygonButton() {
		const button = '#Shape-container .unoConvertToEditableShape';
		cy.cGet(button).should('not.have.attr', 'disabled');
		// The button holds the polygon command, its arrow opens the other conversions.
		cy.cGet(button + ' .unobutton').click();
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});
	}

	const convertMenu = '[id^="shape-convert-editable"].modalpopup';

	function openConvertMenu() {
		const button = '#Shape-container .unoConvertToEditableShape';
		cy.cGet(button).should('not.have.attr', 'disabled');
		cy.cGet(button + ' > .arrowbackground').click();
		cy.cGet(convertMenu).should('be.visible');
	}

	it('Keeps the shape selected after converting it to a curve', function() {
		selectObject(1);
		selectionKind().should('equal', 'rectangle');

		convertToCurve();

		selectionRectangle().should('not.be.null');
		selectionKind().should('equal', 'pathFill');
	});

	it('A converted line can still be selected afterwards', function() {
		selectObject(2);
		selectionKind().should('equal', 'line');

		convertToCurve();
		selectionKind().should('equal', 'pathLine');

		helper.typeIntoDocument('{esc}');
		selectionRectangle().should('be.null');

		selectObject(2);

		cy.getFrameWindow().then(function(win) {
			const selection = win.app.definitions.graphicSelection;
			expect(selection.extraInfo.typeString, 'kind').to.equal('pathLine');
			expect(selection.rectangle.cWidth, 'selection width').to.be.greaterThan(0);
			expect(selection.rectangle.cHeight, 'selection height').to.be.greaterThan(0);
		});
	});

	it('Keeps the drawn handles after the Shape tab button converts the shape', function() {
		selectObject(1);
		drawnHandle().should('exist');

		openShapeTab();
		clickConvertToPolygonButton();

		// The edges of a rectangle are straight, so it becomes a polygon with no curve.
		selectionKind().should('equal', 'polygon');
		drawnHandle().should('exist');

		helper.typeIntoDocument('{esc}');
		drawnHandle().should('not.exist');

		selectObject(1);
		drawnHandle().should('exist');
	});

	// Right-clicks the middle of the selected object.
	function rightClickTheSelection() {
		cy.getFrameWindow().then(function(win) {
			const center = win.app.definitions.graphicSelection.rectangle.pCenter;
			const visible = win.app.activeDocument.activeLayout.viewedRectangle;
			cy.cGet('#document-canvas').rightclick(
				(center[0] - visible.pX1) / win.app.dpiScale,
				(center[1] - visible.pY1) / win.app.dpiScale);
		});
		cy.cGet('#jsd-context-menu-dropdown-overlay').should('be.visible');
	}

	it('The Convert menu of the object starts with the conversion of the polygon button',
		function() {
			selectObject(1);
			selectionKind().should('equal', 'rectangle');

			rightClickTheSelection();
			cy.cGet('#jsd-context-menu-dropdown-overlay .ui-combobox-entry.ui-has-menu')
				.contains('span', 'Convert')
				.trigger('mouseenter');

			// The submenu names the conversions as the menu of the button does. The submenu
			// opens inside the overlay of the context menu, as a dropdown of its own.
			cy.cGet('#jsd-context-menu-dropdown-overlay [id^="jsd-context-menu-"][id$="-dropdown"]')
				.not('#jsd-context-menu-dropdown')
				.find('.ui-combobox-entry span')
				.should(function($entries) {
					const texts = $entries.toArray().map(function(entry) {
						return entry.textContent.trim();
					}).filter(function(text) {
						return text !== '';
					});
					expect(texts[0], 'first entry').to.equal('To Lines and Curves');
					expect(texts).to.include.members(
						['To Only Curves', 'To Only Lines', 'To Areas']);
				});
		});

	it('The arrow of the polygon button offers the other conversions', function() {
		selectObject(1);
		selectionKind().should('equal', 'rectangle');

		openShapeTab();
		openConvertMenu();

		cy.cGet(convertMenu + ' .ui-combobox-entry').should(function($entries) {
			const texts = $entries.toArray().map(function(entry) {
				return entry.textContent.trim();
			});
			expect(texts).to.deep.equal(
				['To Lines and Curves', 'To Only Curves', 'To Areas', 'To Only Lines']);
		});

		// The rectangle is no curve yet, so it may be changed to one.
		cy.cGet(convertMenu).contains('.ui-combobox-entry', 'To Only Curves')
			.should('not.have.class', 'disabled')
			.click();
		cy.getFrameWindow().then(function(win) {
			helper.processToIdle(win);
		});

		cy.cGet(convertMenu).should('not.exist');
		// The curve keeps its straight edges as curves, unlike the polygon of the button itself.
		selectionKind().should('equal', 'pathFill');
	});
});
