/* global describe it cy require beforeEach expect */

var helper = require('../../common/helper');
var impressHelper = require('../../common/impress_helper');
var { getSlideShow, getSlideShowContent, getSlideShowCanvas } = require('../../common/impress_helper');

describe(['tagmultiuser'], 'Follow me slide show', function() {
    var win1, win2;

    beforeEach(function() {
            helper.withoutBrandTheme();
            helper.setupAndLoadDocument('impress/follow.odp',true, false, undefined, 'vector=false');

            cy.getFrameWindow('#iframe1').then((win) => { win1 = win; });
            cy.getFrameWindow('#iframe2').then((win) => { win2 = win; });
	    cy.viewport(2000, helper.maxScreenshotableViewportHeight);

            cy.cSetActiveFrame('#iframe1');
            cy.cGet('.notebookbar #Slideshow-tab-label').click();

            cy.cSetActiveFrame('#iframe2');
            cy.cGet('.notebookbar #Slideshow-tab-label').click();
        });

    it('Start Follow Me Slideshow', function () {
        cy.cSetActiveFrame('#iframe1');

        cy.cGet('.notebookbar #slide-presentation-follow').should('be.not.visible');
        cy.cGet('.notebookbar #slide-presentation-follow-me-input').should('be.visible');
        cy.cGet('.notebookbar #slide-presentation-follow-me-input').should('not.be.disabled');
        impressHelper.startPresentToAll();
        getSlideShow().should('be.visible');

        cy.cSetActiveFrame('#iframe2');
        getSlideShow().should('be.visible');
        impressHelper.clickSlideShowNav(win2, '#endshow');
        getSlideShow().should('not.exist');
        // Present to All stays in place, greyed out, while another user presents to all.
        cy.cGet('.notebookbar #slide-presentation-follow-me-input').should('be.visible');
        cy.cGet('.notebookbar #slide-presentation-follow-me-input').should('be.disabled');
        cy.cGet('.notebookbar #slide-presentation-follow').should('be.visible');
    });

    it('Fullscreen slideshow is followed when Present to All is ticked', function () {
        cy.cSetActiveFrame('#iframe1');
        cy.cGet('.notebookbar #slide-presentation-follow-me-input').check();
        cy.cGet('.notebookbar #slide-presentation-button').click();
        getSlideShow().should('be.visible');

        cy.cSetActiveFrame('#iframe2');
        getSlideShow().should('be.visible');
    });

    it('Slideshow stays local when Present to All is not ticked', function () {
        cy.cSetActiveFrame('#iframe1');
        cy.cGet('.notebookbar #slide-presentation-follow-me-input').should('not.be.checked');
        impressHelper.presentInWindow();
        getSlideShow().should('be.visible');
        // The first slide has been shown, so a broadcast would have reached the other viewer.
        impressHelper.waitForSlideShowIdle(win1);

        cy.cSetActiveFrame('#iframe2');
        cy.cGet('.notebookbar #slide-presentation-follow-me').should('be.visible');
        getSlideShow().should('not.exist');
    });

    it('Go to next effect', function () {
        cy.cSetActiveFrame('#iframe2');
        impressHelper.startPresentToAll();
        getSlideShow().should('be.visible');
        impressHelper.waitForSlideShowIdle(win2);
        getSlideShowContent().find('#slideshow-canvas').click();
        impressHelper.waitForSlideShowIdle(win2);

        cy.cSetActiveFrame('#iframe1');
        getSlideShow().should('be.visible');
        impressHelper.waitForSlideShowIdle(win1);
        getSlideShowCanvas().compareSnapshot('effect1', 0.05);
    });

    it('Go to previous effect and slide', function () {
        cy.cSetActiveFrame('#iframe2');
        impressHelper.startPresentToAll();
        getSlideShow().should('be.visible');
        impressHelper.waitForSlideShowIdle(win2);
        impressHelper.waitForSlideShowIdle(win1);

        //move to nextslide last effect
        for (let i = 0; i < 5; i++) {
            impressHelper.clickSlideShowNav(win2, '#next');
            impressHelper.waitForSlideShowIdle(win2);
            impressHelper.waitForSlideShowIdle(win1);
        }
        getSlideShowCanvas().compareSnapshot('slide2_effect3', 0.05);

        cy.cSetActiveFrame('#iframe1');
        getSlideShow().should('be.visible');
        impressHelper.waitForSlideShowIdle(win1);
        getSlideShowCanvas().compareSnapshot('slide2_effect3', 0.05);

        // go to previous effect
        cy.cSetActiveFrame('#iframe2');
        impressHelper.clickSlideShowNav(win2, '#previous');
        impressHelper.waitForSlideShowIdle(win2);
        impressHelper.waitForSlideShowIdle(win1);
        getSlideShowCanvas().compareSnapshot('slide2_effect2', 0.05);
        cy.cSetActiveFrame('#iframe1');
        impressHelper.waitForSlideShowIdle(win1);
        getSlideShowCanvas().compareSnapshot('slide2_effect2', 0.05);

        //go to previous effect
        cy.cSetActiveFrame('#iframe2');
        for (let i = 0; i < 3; i++) {
            impressHelper.clickSlideShowNav(win2, '#previous');
            impressHelper.waitForSlideShowIdle(win2);
            impressHelper.waitForSlideShowIdle(win1);
        }
        getSlideShowCanvas().compareSnapshot('effect1', 0.05);
        cy.cSetActiveFrame('#iframe1');
        impressHelper.waitForSlideShowIdle(win1);
        getSlideShowCanvas().compareSnapshot('effect1', 0.05);
    });

    it('Follow and unfollow', function () {
        cy.cSetActiveFrame('#iframe2');
        impressHelper.startPresentToAll();
        getSlideShow().should('be.visible');
        impressHelper.waitForSlideShowIdle(win2);
        impressHelper.waitForSlideShowIdle(win1);

        //move to nextslide last effect
        for (let i = 0; i < 4; i++) {
            impressHelper.clickSlideShowNav(win2, '#next');
            impressHelper.waitForSlideShowIdle(win2);
            impressHelper.waitForSlideShowIdle(win1);
        }
        getSlideShowCanvas().compareSnapshot('slide2_effect2', 0.05);

        cy.cSetActiveFrame('#iframe1');
        getSlideShow().should('be.visible');
        impressHelper.waitForSlideShowIdle(win1);
        getSlideShowCanvas().compareSnapshot('slide2_effect2', 0.05);

        //unfollow by going 1 slide backward
        for (let i = 0; i < 3; i++) {
            impressHelper.clickSlideShowNav(win1, '#previous');
            impressHelper.waitForSlideShowIdle(win1);
        }
        // higher tolerance due to difference in state of navigation buttons
        getSlideShowCanvas().compareSnapshot('effect1', 0.07);

        //start following again
        cy.cSetActiveFrame('#iframe1');
        impressHelper.waitForSlideShowIdle(win1);
        impressHelper.clickSlideShowNav(win1, '#follow');
        impressHelper.waitForSlideShowIdle(win1);
        getSlideShowCanvas().compareSnapshot('slide2_effect2', 0.07);

        cy.cSetActiveFrame('#iframe2');
        impressHelper.clickSlideShowNav(win2, '#next');
        impressHelper.waitForSlideShowIdle(win2);
        impressHelper.waitForSlideShowIdle(win1);
        getSlideShowCanvas().compareSnapshot('slide2_effect3', 0.07);
    });

    it('Rejoin', function () {
        cy.cSetActiveFrame('#iframe2');
        impressHelper.startPresentToAll();
        getSlideShow().should('be.visible');
        impressHelper.waitForSlideShowIdle(win2);
        impressHelper.waitForSlideShowIdle(win1);

        //move to nextslide last effect
        for (let i = 0; i < 4; i++) {
            impressHelper.clickSlideShowNav(win2, '#next');
            impressHelper.waitForSlideShowIdle(win2);
            impressHelper.waitForSlideShowIdle(win1);
        }
        getSlideShowCanvas().compareSnapshot('slide2_effect2', 0.05);

        cy.cSetActiveFrame('#iframe1');
        impressHelper.waitForSlideShowIdle(win1);
        impressHelper.clickSlideShowNav(win1, '#endshow');
        getSlideShow().should('not.exist');
        // Wait for the _windowCloseInterval cleanup to complete before clicking follow.
        helper.waitForTimers(win1, 'slideshowwindowclose');
        cy.cGet('.notebookbar #slide-presentation-follow').should('be.visible');
        cy.cGet('#slide-presentation-follow').click();
        getSlideShow().should('be.visible');
        impressHelper.waitForSlideShowIdle(win1);
        getSlideShowCanvas().compareSnapshot('slide2_effect2', 0.05);
    });

    it('Follower cannot advance when at leader position', function () {
        // Leader (iframe2) starts followme and advances 1 effect
        cy.cSetActiveFrame('#iframe2');
        impressHelper.startPresentToAll();
        getSlideShow().should('be.visible');
        impressHelper.waitForSlideShowIdle(win2);
        impressHelper.waitForSlideShowIdle(win1);
        impressHelper.clickSlideShowNav(win2, '#next');
        impressHelper.waitForSlideShowIdle(win2);
        impressHelper.waitForSlideShowIdle(win1);

        // Follower (iframe1) auto-follows to effect1
        cy.cSetActiveFrame('#iframe1');
        // getSlideShow().should('be.visible');
        impressHelper.waitForSlideShowIdle(win1);
        getSlideShowCanvas().compareSnapshot('effect1', 0.05);

        // Follower presses ArrowRight - blocked by canUserAdvanceEffect
        impressHelper.sendSlideShowKey(win1, 'ArrowRight');
        impressHelper.waitForSlideShowIdle(win1);
        // Still at effect1, not advanced to slide 2
        getSlideShowCanvas().compareSnapshot('effect1', 0.05);
    });

    it('Follower: skip to last reachable effect of leader slide', function () {
        // Leader (iframe2) starts followme and advances 4 clicks to slide2_effect2
        cy.cSetActiveFrame('#iframe2');
        impressHelper.startPresentToAll();
        getSlideShow().should('be.visible');
        impressHelper.waitForSlideShowIdle(win2);
        impressHelper.waitForSlideShowIdle(win1);
        for (let i = 0; i < 4; i++) {
            impressHelper.clickSlideShowNav(win2, '#next');
            impressHelper.waitForSlideShowIdle(win2);
            impressHelper.waitForSlideShowIdle(win1);
        }
        getSlideShowCanvas().compareSnapshot('slide2_effect2', 0.05);

        // Follower (iframe1) auto-follows to slide2_effect2
        cy.cSetActiveFrame('#iframe1');
        getSlideShow().should('be.visible');
        impressHelper.waitForSlideShowIdle(win1);

        // Follower goes backward 2 times on slide 2 to rewind effects
        impressHelper.clickSlideShowNav(win1, '#previous');
        impressHelper.waitForSlideShowIdle(win1);
        impressHelper.clickSlideShowNav(win1, '#previous');
        impressHelper.waitForSlideShowIdle(win1);

        // Follower presses PageDown a few times - should skip only to leader's 2 effects, not all 3
        impressHelper.sendSlideShowKey(win1, 'PageDown');
        impressHelper.waitForSlideShowIdle(win1);
        impressHelper.sendSlideShowKey(win1, 'PageDown');
        impressHelper.waitForSlideShowIdle(win1);
        impressHelper.sendSlideShowKey(win1, 'PageDown');
        impressHelper.waitForSlideShowIdle(win1);
        // Should be at slide2_effect2 (leader position), not slide2_effect3
        getSlideShowCanvas().compareSnapshot('slide2_effect2', 0.07);
    });

    it('Exit', function () {
        cy.cSetActiveFrame('#iframe2');
        impressHelper.startPresentToAll();
        getSlideShow().should('be.visible');
        impressHelper.waitForSlideShowIdle(win2);
        impressHelper.waitForSlideShowIdle(win1);
        impressHelper.clickSlideShowNav(win2, '#next');
        impressHelper.waitForSlideShowIdle(win2);
        impressHelper.waitForSlideShowIdle(win1);

        getSlideShowCanvas().compareSnapshot('effect1', 0.05);

        cy.cSetActiveFrame('#iframe1');
        impressHelper.waitForSlideShowIdle(win1);
        getSlideShowCanvas().compareSnapshot('effect1', 0.05);

        cy.cSetActiveFrame('#iframe2');
        impressHelper.clickSlideShowNav(win2, '#endshow');
        getSlideShow().should('not.exist');
        cy.cSetActiveFrame('#iframe1');
        getSlideShow().should('not.exist');
    });

    // The follower in #iframe2 leaves the slideshow that #iframe1 presents to all.
    function presentInFirstAndLeaveInSecond() {
        cy.cSetActiveFrame('#iframe1');
        impressHelper.startPresentToAll();
        getSlideShow().should('be.visible');

        cy.cSetActiveFrame('#iframe2');
        getSlideShow().should('be.visible');
        impressHelper.waitForSlideShowIdle(win2);
        // A follower in the slideshow is not told who presents.
        cy.cGet('#snackbar-container #label').should('not.exist');
        impressHelper.clickSlideShowNav(win2, '#endshow');
        getSlideShow().should('not.exist');
        helper.waitForTimers(win2, 'slideshowwindowclose');
    }

    // The snackbar in #iframe2 names the user of #iframe1 and shows that user's avatar.
    function assertPresentingSnackbar() {
        cy.cGet('#snackbar-container #label').should(function (label) {
            var presenterName = win2.app.map.getViewName(win1.app.map._docLayer._viewId);
            expect(label.text()).to.equal(presenterName + ' is presenting');
        });
        cy.cGet('#snackbar-container #snackbar-avatar').should('be.visible');
        cy.cGet('#snackbar-container #button').should('have.text', 'Follow Presentation');
    }

    it('A follower who leaves is told who presents, and can follow again', function () {
        presentInFirstAndLeaveInSecond();
        assertPresentingSnackbar();

        cy.cGet('#snackbar-container #button').click();
        getSlideShow().should('be.visible');
        cy.cGet('#snackbar-container #label').should('not.exist');
    });

    it('The snackbar about the presenter goes when the presentation ends', function () {
        presentInFirstAndLeaveInSecond();
        assertPresentingSnackbar();

        cy.cSetActiveFrame('#iframe1');
        impressHelper.waitForSlideShowIdle(win1);
        impressHelper.clickSlideShowNav(win1, '#endshow');
        getSlideShow().should('not.exist');

        cy.cSetActiveFrame('#iframe2');
        cy.cGet('#snackbar-container #label').should('not.exist');
        cy.cGet('.notebookbar #slide-presentation-follow').should('be.not.visible');
    });

    it('A closed snackbar about the presenter stays closed for that presentation', function () {
        presentInFirstAndLeaveInSecond();
        assertPresentingSnackbar();
        cy.cGet('#snackbar-container #snackbar-dismiss-button').click();
        cy.cGet('#snackbar-container #label').should('not.exist');

        // Follow again from the tab, and leave once more.
        cy.cGet('.notebookbar #slide-presentation-follow').click();
        getSlideShow().should('be.visible');
        impressHelper.waitForSlideShowIdle(win2);
        impressHelper.clickSlideShowNav(win2, '#endshow');
        getSlideShow().should('not.exist');
        helper.waitForTimers(win2, 'slideshowwindowclose');
        helper.waitForTimers(win2, 'presentingsnackbar');
        cy.cGet('#snackbar-container #label').should('not.exist');
    });
});
