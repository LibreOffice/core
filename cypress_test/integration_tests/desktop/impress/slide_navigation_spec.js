/* -*- js-indent-level: 8 -*- */
/* global describe it cy require beforeEach expect Cypress */

var helper = require('../../common/helper');

describe(['tagdesktop', 'tagnextcloud', 'tagproxy'], 'Slide Navigation', function() {

    beforeEach(function() {
        helper.setupAndLoadDocument('impress/slide_navigation.odp', false, false, undefined, 'vector=false');
        cy.getFrameWindow().then(function(win) {
            this.win = win;
        }.bind(this));
    });

    // Holds back the setpart messages that confirm a slide switch, as a slow connection would,
    // so the confirmations arrive only after the user has moved on to another slide.
    function holdSlideConfirmations(win) {
        var docLayer = win.app.map._docLayer;
        var onSetPartMsg = docLayer._onSetPartMsg;
        win.heldConfirmations = [];
        docLayer._onSetPartMsg = function() {
            if (win.heldConfirmations)
                win.heldConfirmations.push(arguments);
            else
                onSetPartMsg.apply(this, arguments);
            if (win.recordCurrentSlide)
                win.recordCurrentSlide();
        };
    }

    // Delivers the held confirmations in the order they came, and records in win.slidesShown
    // each slide the sorter marks as the current one from then on. The check runs after each
    // confirmation, and at the end of each script run that changes the sorter, because all the
    // held messages are handled in one run.
    function releaseSlideConfirmations(win) {
        var docLayer = win.app.map._docLayer;
        var preview = docLayer._preview;
        win.slidesShown = [];
        win.recordCurrentSlide = function() {
            for (var i = 0; i < preview._previewTiles.length; i++) {
                if (!preview._previewTiles[i].classList.contains('preview-img-currentpart'))
                    continue;
                var shown = win.slidesShown;
                if (shown[shown.length - 1] !== i)
                    shown.push(i);
                return;
            }
        };
        new win.MutationObserver(win.recordCurrentSlide).observe(
            win.document.getElementById('slide-sorter'),
            { attributes: true, attributeFilter: ['class'], subtree: true });
        win.recordCurrentSlide();
        var held = win.heldConfirmations;
        win.heldConfirmations = null;
        for (var i = 0; i < held.length; i++)
            docLayer._onSetPartMsg(held[i][0]);
    }

    // Presses the key on the slide that has the focus, and waits until the server has handled
    // the switch, so the server sends a confirmation for each key.
    function pressKeyOnSlide(win, key, fromSlide, toSlide) {
        cy.cGet('#preview-img-part-' + fromSlide).type(key);
        helper.assertFocus('id', 'preview-img-part-' + toSlide);
        helper.processToIdle(win);
    }

    it('Arrow navigation', function() {
        cy.cGet('#preview-img-part-0').click();

        cy.cGet('#preview-img-part-0').type('{downarrow}');
        helper.assertFocus('id', 'preview-img-part-1');

        cy.cGet('#preview-img-part-1').type('{downarrow}');
        helper.assertFocus('id', 'preview-img-part-2');
        cy.cGet('#preview-img-part-2').should('have.class', 'preview-img-currentpart');

        cy.cGet('#preview-img-part-2').type('{uparrow}');
        helper.assertFocus('id', 'preview-img-part-1');

        cy.cGet('#preview-img-part-1').type('{uparrow}');
        helper.assertFocus('id', 'preview-img-part-0');
        cy.cGet('#preview-img-part-0').should('have.class', 'preview-img-currentpart');
    });

    // Waits until the layouting queue has run every task it holds, checking once per frame.
    function waitForLayoutingFrame(win) {
        return new Cypress.Promise(function(resolve) {
            function check() {
                if (win.app.layoutingService.hasTasksPending())
                    win.requestAnimationFrame(check);
                else
                    resolve();
            }
            win.requestAnimationFrame(check);
        });
    }

    // Presses Down on the focused slide the given number of times, with Shift held when
    // withShift is true, one press per frame or two, as a held key repeats. After each press
    // the sorter gets to finish the layout work that the press queued. Then the slide that
    // slideToShow returns is recorded in win.shownSlides with whether the sorter shows it whole,
    // and with the messages the press sent to the server.
    function holdDownOnSlides(win, presses, withShift, slideToShow) {
        var sorter = win.document.getElementById('slide-sorter');
        var socket = win.app.socket;
        var sendMessage = socket.sendMessage;
        var sent = [];
        socket.sendMessage = function(message) {
            sent.push(String(message));
            return sendMessage.apply(this, arguments);
        };
        win.shownSlides = [];
        var pressed = 0;
        function pressOnce() {
            if (pressed === presses) {
                socket.sendMessage = sendMessage;
                return Cypress.Promise.resolve();
            }
            pressed++;
            sent = [];
            win.document.activeElement.dispatchEvent(
                new win.KeyboardEvent('keydown', { key: 'ArrowDown', keyCode: 40, which: 40,
                    shiftKey: withShift, bubbles: true }));
            return waitForLayoutingFrame(win).then(function() {
                var slide = slideToShow(win);
                var slideRect = slide.getBoundingClientRect();
                var sorterRect = sorter.getBoundingClientRect();
                win.shownSlides.push({
                    id: slide.id,
                    inView: slideRect.top >= sorterRect.top - 1 &&
                        slideRect.bottom <= sorterRect.bottom + 1,
                    sent: sent
                });
                return pressOnce();
            });
        }
        return pressOnce();
    }

    // The preview of the last selected slide.
    function lastSelectedSlide(win) {
        var partList = win.app.impress.partList;
        for (var i = partList.length - 1; i >= 0; i--) {
            if (partList[i].selected)
                return win.document.getElementById('preview-img-part-' + i);
        }
        return null;
    }

    // Checks that the slides recorded in win.shownSlides are the slides 1 to 13 in turn, and
    // that the sorter showed each of them whole.
    function assertSlidesShownInTurn(win) {
        var expectedIds = [];
        for (var i = 1; i <= 13; i++)
            expectedIds.push('preview-img-part-' + i);
        var shownIds = win.shownSlides.map(function(slide) { return slide.id; });
        var hiddenIds = win.shownSlides
            .filter(function(slide) { return !slide.inView; })
            .map(function(slide) { return slide.id; });
        expect(shownIds).to.deep.equal(expectedIds);
        expect(hiddenIds, 'slides out of view').to.deep.equal([]);
    }

    // The last slide starts out below the visible part of the sorter, so the sorter has to
    // scroll to show it.
    function assertLastSlideBelowView() {
        cy.getFrameWindow().should(function(win) {
            var sorter = win.document.getElementById('slide-sorter');
            var last = win.document.getElementById('preview-img-part-13');
            expect(last.getBoundingClientRect().top)
                .to.be.greaterThan(sorter.getBoundingClientRect().bottom);
        });
    }

    it('Holding Down keeps the focused slide in view', function() {
        cy.cGet('#preview-img-part-0').click();
        helper.processToIdle(this.win);
        helper.assertFocus('id', 'preview-img-part-0');

        assertLastSlideBelowView();

        cy.getFrameWindow().then(function(win) {
            return holdDownOnSlides(win, 13, false, function() {
                return win.document.activeElement;
            });
        });

        // Each press moved the focus on by one slide, and the sorter showed that slide whole
        // before the next press came.
        cy.getFrameWindow().then(function(win) {
            assertSlidesShownInTurn(win);
        });

        helper.processToIdle(this.win);
        helper.assertFocus('id', 'preview-img-part-13');
        cy.cGet('#preview-img-part-13').should('have.class', 'preview-img-currentpart');
    });

    it('Holding Shift+Down grows the selection by one slide per press and keeps its end in view',
        function() {
        cy.cGet('#preview-img-part-0').click();
        helper.processToIdle(this.win);
        helper.assertFocus('id', 'preview-img-part-0');
        assertLastSlideBelowView();

        cy.getFrameWindow().then(function(win) {
            return holdDownOnSlides(win, 13, true, lastSelectedSlide);
        });

        // Each press added the next slide to the selection, and the sorter showed it whole
        // before the next press came.
        cy.getFrameWindow().then(function(win) {
            assertSlidesShownInTurn(win);
        });

        // Each press sent the server the one slide that joined the selection and nothing else,
        // however many slides the selection already held.
        cy.getFrameWindow().then(function(win) {
            var sentPerPress = win.shownSlides.map(function(slide) {
                return slide.sent.filter(function(message) {
                    return message.startsWith('selectclientpart') ||
                        message.startsWith('setclientpart');
                });
            });
            sentPerPress.forEach(function(messages, press) {
                expect(messages, 'messages of press ' + (press + 1)).to.have.length(1);
                expect(messages[0]).to.match(/^selectclientpart part=\S+ how=1$/);
            });
        });

        // Every slide is selected, and the first slide is still the current one with the focus.
        helper.processToIdle(this.win);
        cy.getFrameWindow().should(function(win) {
            var selected = win.app.impress.partList.map(function(part) {
                return !!part.selected;
            });
            expect(selected).to.not.include(false);
            expect(win.app.map._docLayer._selectedPart).to.equal(0);
        });
        helper.assertFocus('id', 'preview-img-part-0');
    });

    // Checks after idle that exactly the given slides are selected and that the first slide is
    // the current one.
    function assertSelectedSlides(win, expected) {
        helper.processToIdle(win);
        cy.getFrameWindow().should(function(win) {
            var selected = [];
            win.app.impress.partList.forEach(function(part, index) {
                if (part.selected)
                    selected.push(index);
            });
            expect(selected).to.deep.equal(expected);
            expect(win.app.map._docLayer._selectedPart).to.equal(0);
        });
    }

    it('Shift-click selects the slides from the current one to the clicked one', function() {
        cy.cGet('#preview-img-part-0').click();
        assertSelectedSlides(this.win, [0]);

        cy.cGet('#preview-img-part-3').click({ shiftKey: true });
        assertSelectedSlides(this.win, [0, 1, 2, 3]);

        // A shift-click inside the range shrinks it to the clicked slide.
        cy.cGet('#preview-img-part-1').click({ shiftKey: true });
        assertSelectedSlides(this.win, [0, 1]);
    });

    it('Arrow navigation on a slow connection stays on the last slide reached', function() {
        cy.cGet('#preview-img-part-0').click();
        helper.processToIdle(this.win);
        helper.assertFocus('id', 'preview-img-part-0');

        cy.getFrameWindow().then(function(win) {
            holdSlideConfirmations(win);
        });
        pressKeyOnSlide(this.win, '{downarrow}', 0, 1);
        pressKeyOnSlide(this.win, '{downarrow}', 1, 2);
        pressKeyOnSlide(this.win, '{downarrow}', 2, 3);
        cy.getFrameWindow().its('heldConfirmations').should('have.length', 3);

        cy.getFrameWindow().then(function(win) {
            releaseSlideConfirmations(win);
        });
        helper.processToIdle(this.win);

        cy.cGet('#preview-img-part-3').should('have.class', 'preview-img-currentpart');
        // The late confirmations of slides 1 and 2 do not show those slides again.
        cy.getFrameWindow().its('slidesShown').should('deep.equal', [3]);
    });

    it('Arrow navigation back and forth on a slow connection stays on the last slide reached',
        function() {
        cy.cGet('#preview-img-part-0').click();
        helper.processToIdle(this.win);
        helper.assertFocus('id', 'preview-img-part-0');

        cy.getFrameWindow().then(function(win) {
            holdSlideConfirmations(win);
        });
        // Slide 1 is picked twice before the server confirms either pick.
        pressKeyOnSlide(this.win, '{downarrow}', 0, 1);
        pressKeyOnSlide(this.win, '{uparrow}', 1, 0);
        pressKeyOnSlide(this.win, '{downarrow}', 0, 1);
        cy.getFrameWindow().its('heldConfirmations').should('have.length', 3);

        cy.getFrameWindow().then(function(win) {
            releaseSlideConfirmations(win);
        });
        helper.processToIdle(this.win);

        cy.cGet('#preview-img-part-1').should('have.class', 'preview-img-currentpart');
        // The late confirmation of slide 0 does not show that slide again.
        cy.getFrameWindow().its('slidesShown').should('deep.equal', [1]);
    });
});
