/* global describe it cy beforeEach require expect */

var helper = require('../../common/helper');

// The second slide of the document has its own light blue fill on a master slide with a red
// background.
describe(['tagmultiuser'], 'Multiuser master slide background', function() {
	var win1, win2;

	beforeEach(function() {
		helper.setupAndLoadDocument('impress/master_background.fodp', true, false, undefined, 'vector=false');
		cy.getFrameWindow('#iframe1').then(function(win) { win1 = win; });
		cy.getFrameWindow('#iframe2').then(function(win) { win2 = win; });
	});

	function goToSlide(frame, win, nSlide) {
		cy.cSetActiveFrame(frame);
		cy.cGet('#preview-img-part-' + nSlide).click();
		helper.processToIdle(win);
		cy.wrap(null).should(function() {
			expect(win.app.map.getCurrentPartNumber()).to.equal(nSlide);
		});
	}

	it('Master Background set by one user shows in the sidebar of the other user', function() {
		goToSlide('#iframe1', win1, 1);
		goToSlide('#iframe2', win2, 1);
		cy.cGet('#displaymasterbackground-input').should('not.be.checked');
		cy.cGet('#fillattr').should('contain.text', 'Light Blue 2');

		cy.cSetActiveFrame('#iframe1');
		cy.cGet('#displaymasterbackground-input').should('not.be.checked');
		cy.cGet('#displaymasterbackground-input').click();
		helper.processToIdle(win1);
		cy.cGet('#displaymasterbackground-input').should('be.checked');

		cy.cSetActiveFrame('#iframe2');
		helper.processToIdle(win2);
		cy.cGet('#displaymasterbackground-input').should('be.checked');
		cy.cGet('#fillattr').should('contain.text', 'Red');
	});

	it('Master Background set by one user leaves the sidebar of a user on another slide as it was', function() {
		goToSlide('#iframe1', win1, 1);
		// The third slide uses the green master slide, so it looks different from the second
		// slide after the reset.
		goToSlide('#iframe2', win2, 2);
		cy.cGet('#displaymasterbackground-input').should('be.checked');
		cy.cGet('#fillstyle select option:selected').should('have.text', 'Color');
		cy.cGet('#fillattr').should('contain.text', 'Green');

		cy.cSetActiveFrame('#iframe1');
		cy.cGet('#displaymasterbackground-input').should('not.be.checked');
		cy.cGet('#displaymasterbackground-input').click();
		helper.processToIdle(win1);
		cy.cGet('#displaymasterbackground-input').should('be.checked');
		cy.cGet('#fillattr').should('contain.text', 'Red');

		// The second user still sees the third slide, which did not change.
		cy.cSetActiveFrame('#iframe2');
		helper.processToIdle(win2);
		cy.wrap(null).should(function() {
			expect(win2.app.map.getCurrentPartNumber()).to.equal(2);
		});
		cy.cGet('#displaymasterbackground-input').should('be.checked');
		cy.cGet('#fillstyle select option:selected').should('have.text', 'Color');
		cy.cGet('#fillattr').should('contain.text', 'Green');
	});
});
