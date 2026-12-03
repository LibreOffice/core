/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');

describe(['tagdesktop'], 'Manage Changes list', function () {

	beforeEach(function () {
		helper.setupAndLoadDocument('calc/empty-selections.ods', false, false, undefined, 'vector=false');
		cy.getFrameWindow().then(function (win) {
			this.win = win;
		}.bind(this));
	});

	function recordTenChanges(win) {
		cy.getFrameWindow().then(function (frameWindow) {
			frameWindow.app.map.sendUnoCommand('.uno:TraceChangeMode');
		});
		helper.processToIdle(win);
		helper.waitForMapState('.uno:TraceChangeMode', 'true');

		helper.typeIntoInputField(helper.addressInputSelector, 'A1');
		var text = '';
		for (var i = 1; i <= 10; i++)
			text += 'v' + i + '{enter}';
		helper.typeIntoDocument(text);
		helper.processToIdle(win);
	}

	function openManageChanges(win) {
		cy.getFrameWindow().then(function (frameWindow) {
			frameWindow.app.map.sendUnoCommand('.uno:AcceptChanges');
		});
		cy.cGet('#calcchanges').should('exist');
		helper.processToIdle(win);
	}

	it('a long comment ends inside the list and its tooltip has the whole text', function () {
		helper.typeIntoInputField(helper.addressInputSelector, 'A1');
		helper.typeIntoDocument('This was rather long original cell content that is changed{enter}');
		helper.processToIdle(this.win);
		cy.getFrameWindow().then(function (frameWindow) {
			frameWindow.app.map.sendUnoCommand('.uno:TraceChangeMode');
		});
		helper.processToIdle(this.win);
		helper.waitForMapState('.uno:TraceChangeMode', 'true');
		helper.typeIntoInputField(helper.addressInputSelector, 'A1');
		helper.typeIntoDocument('This is the new and also quite long cell content of A1{enter}');
		helper.processToIdle(this.win);
		openManageChanges(this.win);

		// The old and the new value are both cut short, so both show.
		var comment = '(Cell A1 changed from \'This was rather long\u2026\' ' +
			'to \'This is the new and \u2026\')';
		cy.cGet('#calcchanges > .ui-treeview-entry > div:last-child .ui-treeview-cell-text-content')
			.should('have.text', comment)
			.should(function (cell) {
				var listRight = cell[0].closest('#calcchanges').getBoundingClientRect().right;
				expect(cell[0].getBoundingClientRect().right).to.be.at.most(listRight);
				expect(cell[0].scrollWidth).to.be.above(cell[0].clientWidth);
				expect(cell[0].dataset.cooltip).to.equal(comment);
			});
	});

	function addLongValueTwice(win) {
		cy.getFrameWindow().then(function (frameWindow) {
			frameWindow.app.map.sendUnoCommand('.uno:TraceChangeMode');
		});
		helper.processToIdle(win);
		helper.waitForMapState('.uno:TraceChangeMode', 'true');
		var longValue = 'A rather long cell value that is typed in twice. '.repeat(4);
		helper.typeIntoInputField(helper.addressInputSelector, 'A1');
		helper.typeIntoDocument('First ' + longValue + '{enter}');
		helper.processToIdle(win);
		helper.typeIntoInputField(helper.addressInputSelector, 'A1');
		helper.typeIntoDocument('Second ' + longValue + '{enter}');
		helper.processToIdle(win);
	}

	function expandFirstRow(win) {
		cy.cGet('#calcchanges_0 .ui-treeview-expander').click();
		cy.cGet('#calcchanges_0').should('have.attr', 'aria-expanded', 'true');
		cy.cGet('#calcchanges .ui-treeview-expanded-content .ui-treeview-cell-text-content')
			.should('exist');
		helper.processToIdle(win);
	}

	it('an expanded row in a narrow window keeps its comments inside the list', function () {
		cy.viewport(800, 600);
		addLongValueTwice(this.win);
		openManageChanges(this.win);
		expandFirstRow(this.win);

		cy.cGet('#calcchanges').should(function (list) {
			var listRight = list[0].getBoundingClientRect().right;
			var headings = list[0].querySelector(':scope > .ui-treeview-headers');
			expect(headings.lastElementChild.getBoundingClientRect().right).to.be.at.most(listRight);
			var comments = list[0].querySelectorAll(
				'.ui-treeview-expanded-content .ui-treeview-entry > div:last-child');
			expect(comments.length).to.be.above(0);
			for (var i = 0; i < comments.length; i++)
				expect(comments[i].getBoundingClientRect().right).to.be.at.most(listRight);
		});
	});

	it('a long value in an expanded row keeps the dialog inside the window', function () {
		addLongValueTwice(this.win);
		openManageChanges(this.win);
		expandFirstRow(this.win);

		cy.cGet('#calcchanges').should(function (list) {
			var windowWidth = list[0].ownerDocument.defaultView.innerWidth;
			var dialog = list[0].closest('.ui-dialog');
			expect(list[0].getBoundingClientRect().right).to.be.at.most(windowWidth);
			expect(dialog.getBoundingClientRect().width).to.be.at.most(windowWidth);
			var cells = list[0].querySelectorAll(
				'.ui-treeview-expanded-content .ui-treeview-cell-text-content');
			var listRight = list[0].getBoundingClientRect().right;
			for (var i = 0; i < cells.length; i++)
				expect(cells[i].getBoundingClientRect().right).to.be.at.most(listRight);
			var oldValue = list[0].querySelector('#calcchanges-cell-2-0 .ui-treeview-cell-text-content');
			expect(oldValue.textContent).to.contain('First A rather long');
			expect(oldValue.scrollWidth).to.be.above(oldValue.clientWidth);
			var date = list[0].querySelector('#calcchanges-cell-2-3').getBoundingClientRect();
			var comment = list[0].querySelector('#calcchanges-cell-2-4').getBoundingClientRect();
			expect(comment.left).to.be.at.least(date.right);
		});
	});

	it('the list shows the rows the dialog asks for, under their headings', function () {
		recordTenChanges(this.win);
		openManageChanges(this.win);
		cy.cGet('#calcchanges > .ui-treeview-entry').should('have.length', 10);

		// The dialog asks for eight rows, so eight changes are visible without scrolling.
		cy.cGet('#calcchanges').should(function (list) {
			var listRect = list[0].getBoundingClientRect();
			var whole = Array.from(list[0].querySelectorAll(':scope > .ui-treeview-entry'))
				.filter(function (row) {
					var rowRect = row.getBoundingClientRect();
					return rowRect.top >= listRect.top && rowRect.bottom <= listRect.bottom + 1;
				});
			expect(whole.length).to.be.at.least(8);
		});

		// Each heading starts where the cells of its column start.
		cy.cGet('#calcchanges').should(function (list) {
			var headings = list[0].querySelector(':scope > .ui-treeview-headers').children;
			var cells = list[0].querySelector(':scope > .ui-treeview-entry').children;
			expect(headings.length).to.equal(cells.length);
			for (var i = 0; i < headings.length; i++) {
				var headingLeft = headings[i].getBoundingClientRect().left;
				var cellLeft = cells[i].getBoundingClientRect().left;
				expect(Math.abs(headingLeft - cellLeft), 'column ' + i).to.be.below(2);
			}
		});
	});
});
