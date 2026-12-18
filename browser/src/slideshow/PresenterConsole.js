/* -*- js-indent-level: 8 -*- */

/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

/*
 * PresenterConsole
 */

/* global app SlideShow _ _n LOUtil DOMPurify */

class PresenterConsole {
	constructor(map, presenter) {
		this._map = map;
		this._presenter = presenter;
		this._active = false;
		this._navigateSkipTransition = false;
		this._map.on('presentationinfo', this._onPresentationInfo, this);
		this._map.on('newpresentinconsole', this._onPresentInConsole, this);
	}

	_generateHtml() {
		this.labels = {
			currentSlide: _('Current Slide'),
			nextSlide: _('Next Slide'),
			previous: _('Previous'),
			next: _('Next'),
			skip: _('Disable Animations'),
			notes: _('Notes'),
			slides: _('Slides'),
			exchange: _('Exchange'),
			pause: _('Pause'),
			restart: _('Restart'),
			resume: _('Resume'),
			presentToAll: _('Present to all'),
			exit: _('Exit'),
			goBack: _('Go Back'),
			zoomIn: _('Zoom In'),
			zoomOut: _('Zoom Out'),
			currentSlidePreview: _('Preview of the current slide'),
			nextSlidePreview: _('Preview of the next slide'),
		};
		return `
			<!DOCTYPE html>
			<html lang="en">
			<head>
				<meta charset="UTF-8">
				<meta name="viewport" content="width=device-width, initial-scale=1">
			</head>
			<body>
                                <header>
                                </header>
                                <main id="main-content">
								  <div id="toolbar">
									<button type="button" id="close-slides" data-cooltip="${this.labels.goBack}" aria-label="${this.labels.goBack}">
										<img src="${LOUtil.getImageURL('presenterscreen-ArrowBack.svg')}">
									</button>
                                  </div>
                                  <div id="presentation-content">
                                    <div id="first-presentation">
										<div id="timer-container">
											<div id="timer"></div>
											<div id="today"></div>
										</div>
										<div id="timer-controls">
											<button type="button" id="pause" data-cooltip="${this.labels.pause}" aria-label="${this.labels.pause}">
												<img src="${LOUtil.getImageURL('presenterscreen-ButtonPauseTimerNormal.svg')}">
											</button>
											<button type="button" id="restart" data-cooltip="${this.labels.restart}" aria-label="${this.labels.restart}">
												<img src="${LOUtil.getImageURL('presenterscreen-ButtonRestartTimerNormal.svg')}">
											</button>
											<button type="button" id="presentToAll" data-cooltip="${this.labels.presentToAll}" aria-label="${this.labels.presentToAll}">
												<img src="${LOUtil.getImageURL('presenterscreen-ButtonFollowMeNormal.svg')}">
												<span>${this.labels.presentToAll}</span>
											</button>
											<button type="button" id="exit" data-cooltip="${this.labels.exit}" aria-label="${this.labels.exit}">
												<img src="${LOUtil.getImageURL('presenterscreen-ButtonExitPresenterNormal.svg')}">
											</button>
										</div>
                                        <div id='current-slide-container'>
                                            <canvas id="current-presentation" role="img" aria-label="${this.labels.currentSlidePreview}"></canvas>
											<div id="slideshow-control-container">
											<div id="navigation-container">
												<button type="button" id="prev" data-cooltip="${this.labels.previous}" aria-label="${this.labels.previous}">
													<img src="${LOUtil.getImageURL('presenterscreen-ButtonSlidePreviousSelected.svg')}">
												</button>
												<div id="title-current">${this.labels.currentSlide}</div>
												<button type="button" id="next" data-cooltip="${this.labels.next}" aria-label="${this.labels.next}">
													<img src="${LOUtil.getImageURL('presenterscreen-ButtonEffectNextSelected.svg')}">
												</button>
											</div>
											<div id="action-buttons-container">
												<button type="button" id="skip" data-cooltip="${this.labels.skip}" aria-label="${this.labels.skip}">
													<img src="${LOUtil.getImageURL('slideshow-transition.svg')}">
												</button>
												<button type="button" id="notes" data-cooltip="${this.labels.notes}" aria-label="${this.labels.notes}">
													<img src="${LOUtil.getImageURL('presenterscreen-ButtonNotesNormal.svg')}">
												</button>
												<button type="button" id="slides" data-cooltip="${this.labels.slides}" aria-label="${this.labels.slides}">
													<img src="${LOUtil.getImageURL('presenterscreen-ButtonSlideSorterNormal.svg')}">
												</button>
												<button type="button" id="exchange" data-cooltip="${this.labels.exchange}" aria-label="${this.labels.exchange}">
													<img src="${LOUtil.getImageURL('presenterscreen-ButtonSwitchMonitorNormal.svg')}">
												</button>
											</div>
										</div>
                                        </div>
									</div>
									<div id="notes-separator"></div>
                                     <div id="second-presentation">
                                         <div id="title-next">${this.labels.nextSlide}</div>
                                         <div id='next-slide-container'>
                                            <img id="next-presentation" alt="${this.labels.nextSlidePreview}"></img>
                                         </div>
                                    </div>
                                  </div>
                                </main>
                                <footer>
                                </footer>
			</body>
			</html>
			`;
	}

	// Each slide has a preview id of its own, so a preview that is drawn again later, for example
	// once one of its images arrives, still names its slide. The ids start above the ones that the
	// slide sorter of the document uses, which are the slide indexes.
	_previewId(slideIndex) {
		return 2000 + slideIndex;
	}

	_getSlidesCount() {
		return this._presenter._getSlidesCount();
	}

	_getRepeatDuration() {
		return this._presenter._getRepeatDuration();
	}

	_isSlideHidden(slideNumber) {
		return this._presenter.isSlideHidden(slideNumber);
	}

	_getNextVisibleSlide(slideNumber) {
		return this._presenter.getNextVisibleSlide(slideNumber);
	}

	_getVisibleIndex(slideNumber) {
		return this._presenter.getVisibleIndex(slideNumber);
	}

	_onPresentationInfo() {
		if (!this._proxyPresenter) {
			return;
		}

		this._map.on('newslideshowframe', this._onNextFrame, this);
		this._map.on('transitionstart', this._onTransitionStart, this);
		this._map.on('transitionend', this._onTransitionEnd, this);
		this._map.on('tilepreview', this._onTilePreview, this);
		this._boundOnWindowClose = this._onWindowClose.bind(this);
		this._map.on('presentinwindowclose', this._boundOnWindowClose, this);

		// safe check for current-presentation element
		const currentPresentationCanvas =
			this._proxyPresenter.document.querySelector('#current-presentation');
		if (!currentPresentationCanvas) return;
		this._computeCanvas(currentPresentationCanvas);

		currentPresentationCanvas.addEventListener(
			'click',
			this._onPresenterCanvasClick.bind(this),
		);
		this._timer = this._proxyPresenter.setInterval(
			window.L.bind(this._onTimer, this),
			1000,
		);
		this._ticks = 0;
		this._pause = false;

		this._visibleSlidesCount = this._presenter.getVisibleSlidesCount();
		this._previews = new Array(this._getSlidesCount());

		this._disableButton(this._prevButton); // On start by default we should disable the prev button

		if (this._slides) {
			let img;
			let elem = this._slides.querySelector('#slides-preview');
			for (let index = 0; index < this._getSlidesCount(); index++) {
				if (this._isSlideHidden(index)) continue;
				img = this._proxyPresenter.document.createElement('img');
				img.id = `preview-slide-${index}`;
				img.src = document.querySelector('meta[name="previewImg"]').content;
				img.alt = _('Preview Slide {1}').replace('{1}', index + 1);
				img.style.marginLeft = '10px';
				img.style.marginRight = '10px';
				img.style.marginTop = '10px';
				img.style.marginBottom = '10px';
				img.style.border = '3px solid transparent';
				img.style.padding = '1px';
				img.style.borderRadius = '3px';
				img.width = 100;
				img.height = 100;
				img._index = index;
				img.tabIndex = 0;
				elem.append(img);
			}
		}
	}

	_onPresenterCanvasClick(event) {
		const canvas = event.target;
		const rect = canvas.getBoundingClientRect();
		const relativeX = (event.clientX - rect.left) / canvas.clientWidth;
		const relativeY = (event.clientY - rect.top) / canvas.clientHeight;

		this._map.fire('presentercanvasclick', {
			relativeX: relativeX,
			relativeY: relativeY,
			originalEvent: event,
		});
	}

	_onImpressModeChanged(e) {
		if (this._waitForExitingNotesMode && e.mode === 0) {
			this._waitForExitingNotesMode = false;
			this._map.off('impressmodechanged', this._onImpressModeChanged, this);
			setTimeout(this._onPresentInConsole.bind(this), 500);
		}
	}

	_openPresenterWindow() {
		const windowopen =
			window.mode.isCODesktop() && window.origOpen ?
				window.origOpen
			:	window.open;
		// The fragment names the window's role to the shell. Read in
		// qt/WebView.cpp claimChildWindow and macos ViewController.swift
		// webView(_:createWebViewWith:). Keep these in sync.
		return windowopen(
			'about:blank#coda-console',
			'_blank',
			'toolbar=0,scrollbars=0,location=0,statusbar=0,menubar=0,resizable=1,popup=true',
		);
	}

	_onPresentInConsole(e) {
		// Remember the start slide and the window choice across the notes-mode
		// exit, which re-enters this handler with no event.
		if (e) {
			this._startSlide = e.startSlideNumber;
			this._inDocumentWindow = !!e.inDocumentWindow;
		}
		if (app.impress.notesMode) {
			app.console.debug(
				'PresenterConsole._onPresentInConsole: notes mode is enabled, exiting',
			);
			// exit notes view mode and wait for status update notification
			// so we're sure that impress mode is changed
			// finally skip next partsupdate event,
			// since it's only due to the mode change
			this._presenter._skipNextSlideShowInfoChangedMsg = true;
			this._waitForExitingNotesMode = true;
			this._map.on('impressmodechanged', this._onImpressModeChanged, this);
			app.map.sendUnoCommand('.uno:NormalMultiPaneGUI');
			return;
		}

		this._active = true;
		this._map.fire('newpresentinwindow', {
			startSlideNumber: this._startSlide,
		});
		if (!this._presenter._slideShowWindowProxy) {
			this._active = false;
			return;
		}

		this._proxyPresenter = this._openPresenterWindow();
		if (!this._proxyPresenter) {
			this._active = false;
			this._presenter._notifyBlockedPresenting();
			return;
		}

		this._proxyPresenter.document.open();
		// eslint-disable-next-line no-restricted-syntax -- fixed markup, with translated labels and icon URLs
		this._proxyPresenter.document.write(this._generateHtml());
		this._proxyPresenter.document.close();
		this._proxyPresenter.document.title =
			_('Presenter View') + ': ' + document.title;

		this._currentSlideCanvas = this._proxyPresenter.document.querySelector(
			'#current-presentation',
		);
		this._slideMirror = this._createSlideMirror(this._currentSlideCanvas);
		this._mirroredFrames = 0;
		if (this._slideMirror) {
			this._presenter.slideMirrors.add(this._slideMirror);
		} else {
			// A canvas keeps the first context made on it, and a mirror that failed after it made
			// its WebGL context leaves that one on the canvas. A fresh canvas in its place takes
			// the image context.
			const canvas = this._currentSlideCanvas.cloneNode(false);
			this._currentSlideCanvas.replaceWith(canvas);
			this._currentSlideCanvas = canvas;
			this._currentSlideContext = canvas.getContext('bitmaprenderer');
		}

		this._boundOnResize = this._onResize.bind(this);
		this._proxyPresenter.addEventListener('resize', this._boundOnResize);

		if (this._presenter._slideShowWindowProxy) {
			this._presenter._slideShowWindowProxy.addEventListener(
				'unload',
				this._boundOnWindowClose,
			);
			window.addEventListener('beforeunload', this._boundOnWindowClose);
		}
		this._proxyPresenter.addEventListener(
			'unload',
			window.L.bind(this._onConsoleClose, this),
		);
		this._boundOnKeyDown = this._onKeyDown.bind(this);
		this._proxyPresenter.addEventListener('keydown', this._boundOnKeyDown);

		// Declare some basic elements that we will use often in next function calls
		this._prevButton = this._proxyPresenter.document.querySelector('#prev');
		this._nextButton = this._proxyPresenter.document.querySelector('#next');

		this._proxyPresenter.document.body.style.margin = '0';
		this._proxyPresenter.document.body.style.padding = '0';
		this._proxyPresenter.document.body.style.overflowX = 'hidden';

		this._proxyPresenter.document.body.style.display = 'flex';
		this._proxyPresenter.document.body.style.flexDirection = 'column';
		this._proxyPresenter.document.body.style.height = '100vh';
		this._proxyPresenter.document.body.style.minWidth = '100vw';

		let elem;
		let mainContentContainer =
			this._proxyPresenter.document.querySelector('#main-content');
		let slideShowBGColor = window
			.getComputedStyle(document.documentElement)
			.getPropertyValue('--color-background-slideshow');
		this.slideShowColor = window
			.getComputedStyle(document.documentElement)
			.getPropertyValue('--color-slideshow');
		let slideShowFontFamily = window
			.getComputedStyle(document.documentElement)
			.getPropertyValue('--cool-font');
		this.slideSelectionColor = window
			.getComputedStyle(document.documentElement)
			.getPropertyValue('--orange1-txt-primary-color');
		this.PresenterConsoleBtnHoverColor = window
			.getComputedStyle(document.documentElement)
			.getPropertyValue('--color-presenter-console-btn-hover');
		this.PresenterConsoleBtnRadius = window
			.getComputedStyle(document.documentElement)
			.getPropertyValue('--border-radius');

		mainContentContainer.style.backgroundColor = slideShowBGColor;
		mainContentContainer.style.color = this.slideShowColor;
		mainContentContainer.style.fontFamily = slideShowFontFamily;
		mainContentContainer.style.display = 'flex';
		mainContentContainer.style.flexDirection = 'column';
		mainContentContainer.style.minWidth = '100vw';
		// This container fills the body, so it and the toolbar above it together stay one
		// viewport tall.
		mainContentContainer.style.flex = '1';
		mainContentContainer.style.minHeight = '0';

		// Disable text selection
		mainContentContainer.style.userSelect = 'none'; //Firefox, Chrome etc.

		this._proxyPresenter.document.body.style.backgroundColor = slideShowBGColor;

		elem = this._proxyPresenter.document.querySelector('#presentation-content');
		elem.style.display = 'flex';
		elem.style.gap = '3vw';
		elem.style.marginBottom = '10px';
		// The row takes the height under the toolbar and holds its columns on one line.
		elem.style.flex = '1';
		elem.style.minHeight = '0';

		this._first = elem = this._proxyPresenter.document.querySelector(
			'#first-presentation',
		);
		elem.style.display = 'flex';
		elem.style.flexDirection = 'column';
		elem.style.flex = '1';
		// consistent gap between label and presentation preview
		elem.style.gap = '1vh';
		elem.style.marginTop = '4vh';
		elem.style.marginLeft = '2vw';

		// Apply common button style to every button in Current slide division
		let currentSlideActionButtons = this._first.querySelectorAll('button');
		currentSlideActionButtons.forEach((button) => {
			button.style.display = 'flex';
			button.style.flexDirection = 'column';
			button.style.alignItems = 'center';
			button.style.backgroundColor = 'transparent';
			button.style.color = this.slideShowColor;
			button.style.border = 'none';
			button.style.borderRadius = this.PresenterConsoleBtnRadius;
		});

		elem = this._proxyPresenter.document.querySelector('#title-current');
		elem.style.display = 'flex';
		elem.style.flexDirection = 'column';
		elem.style.justifyContent = 'center';
		elem.style.alignItems = 'center';
		elem.style.backgroundColor = 'transparent';
		elem.style.color = this.slideShowColor;
		elem.style.fontSize = '22px';
		// keep the slide counter on a single line; the row below wraps instead
		elem.style.whiteSpace = 'nowrap';

		elem = this._proxyPresenter.document.querySelector(
			'#current-slide-container',
		);
		// The slide canvas is a block, so the height it is given is all the room it takes.
		// The control row then sits right under the slide.
		this._currentSlideCanvas.style.display = 'block';
		// this will handle the responsiveness on resize for current-presentation window
		elem.style.width = '56vw';
		// This box takes the height left in the column under the timer and its buttons. The
		// slide and the control row below it then fit on screen at any window size.
		elem.style.flex = '1';
		elem.style.minHeight = '0';

		// slideshow-control-container
		let slideshowControlContainer = this._proxyPresenter.document.querySelector(
			'#slideshow-control-container',
		);
		slideshowControlContainer.style.display = 'flex';
		slideshowControlContainer.style.flexWrap = 'wrap';
		slideshowControlContainer.style.gap = '2vw';
		slideshowControlContainer.style.alignItems = 'center';
		slideshowControlContainer.style.marginTop = '1vh';

		// Select the parent container by its ID
		let navigationContainer = this._proxyPresenter.document.getElementById(
			'navigation-container',
		);

		// Add the necessary styles to make elements appear in a row
		navigationContainer.style.display = 'flex';
		navigationContainer.style.width = 'max-content';
		navigationContainer.style.alignItems = 'center';
		navigationContainer.style.gap = '0.5vw'; // Adjust gap as needed

		// Select all button elements inside #navigation-container
		let navigationButtons = this._proxyPresenter.document.querySelectorAll(
			'#navigation-container button',
		);

		// Apply additional style for navigation button
		navigationButtons.forEach((button) => {
			button.style.border = 'none';
			button.style.justifyContent = 'center';
		});

		// slideshow-control-container
		let actionBtnContainer = this._proxyPresenter.document.querySelector(
			'#action-buttons-container',
		);
		actionBtnContainer.style.display = 'flex';
		actionBtnContainer.style.gap = '1vw';

		this._first.addEventListener(
			'click',
			window.L.bind(this._onToolbarClick, this),
		);

		let notesSeparator =
			this._proxyPresenter.document.querySelector('#notes-separator');
		notesSeparator.style.backgroundColor = 'transparent';
		notesSeparator.style.color = 'transparent';
		notesSeparator.style.border = '1px solid';
		notesSeparator.style.margin = '2vh 0vw';
		notesSeparator.style.alignSelf = 'stretch';

		this._second = elem = this._proxyPresenter.document.querySelector(
			'#second-presentation',
		);
		elem.style.display = 'flex';
		elem.style.flexDirection = 'column';
		elem.style.flex = '1';
		// consistent gap between label and presentation preview
		elem.style.gap = '1vh';
		elem.style.marginTop = '4vh';

		elem = this._proxyPresenter.document.querySelector('#title-next');
		elem.style.display = 'flex';
		elem.style.flexDirection = 'column';
		elem.style.backgroundColor = 'transparent';
		elem.style.color = this.slideShowColor;
		elem.style.height = '35px';
		elem.style.fontSize = '22px';
		elem.style.justifyContent = 'center';

		let nextSlideContainer = this._proxyPresenter.document.querySelector(
			'#next-slide-container',
		);
		nextSlideContainer.style.width = '25vw';
		// This box takes the height left in the column under its label.
		nextSlideContainer.style.flex = '1';
		nextSlideContainer.style.minHeight = '0';
		nextSlideContainer.style.display = 'flex';
		nextSlideContainer.style.flexDirection = 'column';
		nextSlideContainer.style.gap = '2vw';

		elem = this._proxyPresenter.document.querySelector('#next-presentation');
		elem.addEventListener('click', window.L.bind(this._onClickPreview, this));

		this._notes = this._proxyPresenter.document.createElement('div');
		this._notes.style.height = '45vh';
		this._notes.style.width = '25vw';
		this._notes.style.paddingTop = '10px';
		this._notes.style.borderTop = '2px solid transparent';
		// The smallest font size the notes are fitted at. Notes that leave room in the pane
		// are fitted larger.
		this._notesBaseFontSize = 24;
		this._notesFittedFontSize = this._notesBaseFontSize;
		// The pixels the zoom buttons add to the fitted size, or take away when negative.
		this._notesZoom = 0;
		this._hasNotes = false;
		this._notes.style.fontSize = `${this._notesBaseFontSize}px`;
		this._notes.style.overflowX = 'hidden';
		// Notes longer than the pane scroll inside it.
		this._notes.style.overflowY = 'auto';

		elem = this._proxyPresenter.document.createElement('div');
		elem.id = 'notes';
		elem.className = 'notes-content';
		elem.style.height = '100%';
		elem.style.width = '100%';
		elem.style.userSelect = 'text'; // Enables text selection

		this._notes.appendChild(elem);

		// Append the container div to the notes section
		nextSlideContainer.appendChild(this._createTextScalerContainer());

		this._slides = this._proxyPresenter.document.createElement('div');
		this._slides.style.height = '100%';
		this._slides.style.width = '100%';
		this._slides.style.display = 'flex';
		this._slides.style.flexDirection = 'column';
		this._slides.style.gap = '2vh';

		elem = this._proxyPresenter.document.createElement('div');
		elem.id = 'slides-preview';
		elem.style.overflow = 'auto';
		elem.style.flex = '1';
		elem.style.minHeight = '0';
		elem.style.width = '100%';
		elem.style.display = 'flex';
		elem.style.flexWrap = 'wrap';
		elem.style.justifyContent = 'center';
		elem.style.columnGap = '5vw';

		this._slides.appendChild(elem);
		this._slides.addEventListener(
			'click',
			window.L.bind(this._onClickSlides, this),
		);
		this._slides.addEventListener(
			'keydown',
			function (event) {
				if (event.code !== 'Enter') return;
				this._onClickSlides(event);
			}.bind(this),
		);

		elem = this._proxyPresenter.document.querySelector('#toolbar');
		elem.style.display = 'flex';
		elem.style.alignItems = 'center';
		elem.style.backgroundColor = slideShowBGColor;
		elem.style.overflow = 'hidden';
		elem.style.width = '100%';
		elem.style.gap = '1vw';
		elem.style.margin = '1vh 0vw';
		elem.style.height = '6vh';
		elem.addEventListener('click', window.L.bind(this._onToolbarClick, this));

		let list =
			this._proxyPresenter.document.querySelectorAll('#toolbar button');
		for (elem = 0; elem < list.length; elem++) {
			list[elem].style.display = 'flex';
			list[elem].style.flexDirection = 'column';
			list[elem].style.justifyContent = 'center';
			list[elem].style.alignItems = 'center';
			list[elem].style.backgroundColor = 'transparent';
			list[elem].style.color = this.slideShowColor;
			list[elem].style.padding = '10px';
			list[elem].style.height = '6vh';
			list[elem].style.border = 'none';
		}

		// By default we will hide the Back button to jump from Slides view to Normal view
		let closeSlideButton =
			this._proxyPresenter.document.querySelector('#close-slides');
		closeSlideButton.style.display = 'none';
		closeSlideButton.style.marginLeft = '10px';

		elem = this._proxyPresenter.document.querySelector('#timer-container');
		elem.style.display = 'flex';
		elem.style.alignItems = 'center';
		elem.style.justifyContent = 'space-between';
		elem.style.width = '100%';
		elem.style.minWidth = 'max-content';
		elem.style.marginBottom = '1vh';

		elem = this._proxyPresenter.document.querySelector('#timer');
		// Scale with the window width like the rest of the console, so the timer
		// and the clock keep their gap at any size instead of running together in
		// a small window. The browser recomputes the viewport unit on resize.
		elem.style.fontSize = 'clamp(24px, 5vw, 80px)';
		elem.style.fontWeight = '600';
		elem.style.whiteSpace = 'nowrap';
		elem.style.color = window
			.getComputedStyle(document.documentElement)
			.getPropertyValue('--color-text-light');

		let timeControlElem =
			this._proxyPresenter.document.querySelector('#timer-controls');
		timeControlElem.style.display = 'flex';
		timeControlElem.style.alignItems = 'center';
		timeControlElem.style.gap = '1vw';
		timeControlElem.style.marginBottom = '1vh';

		timeControlElem.addEventListener(
			'click',
			window.L.bind(this._onToolbarClick, this),
		);

		let presentToAllBtn =
			this._proxyPresenter.document.querySelector('#presentToAll');
		presentToAllBtn.style.flexDirection = 'row';
		presentToAllBtn.style.alignItems = 'center';
		presentToAllBtn.style.gap = '8px';
		presentToAllBtn.style.padding = '6px 14px';
		presentToAllBtn.style.border = '1px solid currentColor';
		presentToAllBtn.style.borderRadius = this.PresenterConsoleBtnRadius;
		presentToAllBtn.style.marginLeft = 'auto';
		presentToAllBtn.style.cursor = 'pointer';
		presentToAllBtn.style.whiteSpace = 'nowrap';
		presentToAllBtn.style.fontSize = '16px';

		// Style buttons in slideshow control container
		const buttons = timeControlElem.querySelectorAll('button');
		buttons.forEach(
			function (button) {
				button.style.display = 'flex';
				button.style.flexDirection = 'column';
				button.style.alignItems = 'center';
				button.style.justifyContent = 'center';
				button.style.backgroundColor = 'transparent';
				button.style.borderColor = 'none';

				const img = button.querySelector('img');
				if (img) {
					img.style.width = '48px';
					img.style.height = '48px';
				}
			}.bind(this),
		);

		// Keep Exit at the far end of the row, away from pause and restart, so it
		// is not next to the other controls where it could be hit by accident
		// while presenting.
		this._proxyPresenter.document.querySelector('#exit').style.marginLeft =
			'auto';

		if (window.ThisIsAnApp) {
			presentToAllBtn.style.display = 'none';
		}

		// By default hide the exchange monitors button
		if (!window.mode.isCODesktop()) {
			let exchangeMonitorsButton =
				this._proxyPresenter.document.querySelector('#exchange');
			exchangeMonitorsButton.style.display = 'none';
		}

		elem = this._proxyPresenter.document.querySelector('#today');
		elem.style.textAlign = 'right';
		elem.style.fontSize = 'clamp(24px, 5vw, 80px)';
		elem.style.fontWeight = '600';
		elem.style.whiteSpace = 'nowrap';
		elem.style.marginLeft = 'auto';
		elem.style.paddingLeft = '0.5em';
		elem.style.color = window
			.getComputedStyle(document.documentElement)
			.getPropertyValue('--color-text-light');

		this._ticks = 0;
		this._onTimer();

		// initialize tooltip division
		this.tooltip = this._proxyPresenter.document.createElement('div');
		this.tooltip.style.position = 'absolute';
		this.tooltip.style.backgroundColor = '#262626';
		this.tooltip.style.color = '#e8e8e8';
		this.tooltip.style.padding = '7px 9px';
		this.tooltip.style.borderRadius = '6px';
		this.tooltip.style.fontSize = '14px';
		this.tooltip.style.fontFamily = slideShowFontFamily;
		this.tooltip.style.whiteSpace = 'nowrap';
		this.tooltip.style.pointerEvents = 'none';
		this.tooltip.style.zIndex = '2147483647';
		this.tooltip.style.boxShadow = 'rgba(77, 77, 77, 0.5) 0px 0px 4px 0px';
		this.tooltip.style.display = 'none'; // Initially hidden

		mainContentContainer.append(this.tooltip);

		this._tooltip = window.L.control.tooltip({
			window: this._proxyPresenter,
			container: this.tooltip,
		});

		let allPresenterConsoleButtons =
			this._proxyPresenter.document.querySelectorAll('button');
		this._attachTooltips(allPresenterConsoleButtons);

		// enable notes by default on start of present console
		this._onShowNotes();
		// simulate resize to Firefox
		this._onResize();

		this._proxyPresenter.addEventListener('load', () => {
			// The size above was measured before the window had laid out at its
			// real size, so measure again now that it has.
			this._onResize();
			const pauseButton = this._proxyPresenter.document.querySelector('#pause');
			if (pauseButton) {
				pauseButton.focus();
			}
		});
	}

	// Show the tooltip
	_showTooltip(button, text) {
		// Show the tooltip
		this.tooltip.style.display = 'block';

		// Set the tooltip text
		this.tooltip.textContent = text;

		// Get the button's position and tooltip dimensions
		const rect = button.getBoundingClientRect();
		const tooltipRect = this.tooltip.getBoundingClientRect();

		// Calculate initial position
		let left = rect.left + this._proxyPresenter.scrollX;
		let top = rect.bottom + this._proxyPresenter.scrollY + 5;

		// Adjust if tooltip goes off the right edge of the screen
		if (left + tooltipRect.width > this._proxyPresenter.innerWidth) {
			left = this._proxyPresenter.innerWidth - tooltipRect.width - 10; // Add some padding
		}

		// Adjust if tooltip goes off the left edge of the screen
		if (left < 0) {
			left = 10; // Add some padding
		}

		// Adjust if tooltip goes off the bottom edge of the screen
		if (top + tooltipRect.height > this._proxyPresenter.innerHeight) {
			top = rect.top + this._proxyPresenter.scrollY - tooltipRect.height - 5; // Position above the button
		}

		// Adjust if tooltip goes off the top edge of the screen
		if (top < 0) {
			top = rect.bottom + this._proxyPresenter.scrollY + 5; // Revert to below the button
		}

		// Apply the adjusted position
		this.tooltip.style.left = `${left}px`;
		this.tooltip.style.top = `${top}px`;
	}

	// Hide the tooltip
	_hideTooltip() {
		this.tooltip.style.display = 'none';
	}

	// A minimal hyperlink dialog
	showExternalLinkDialog(url) {
		if (!this._proxyPresenter) return;

		const doc = this._proxyPresenter.document;
		const canvas = doc && doc.querySelector('#current-presentation');
		if (!doc || !doc.body || !canvas) return;

		const isLinkValid = window.sanitizeUrl(url) !== 'about:blank';

		// Transparent backdrop, invisible (keeps the slide fully visible)
		const overlay = doc.createElement('div');
		overlay.style.position = 'fixed';
		overlay.style.inset = '0';
		overlay.style.zIndex = '2147483647';

		const msgId = 'presenter-external-link-msg';

		const fontFamily = window
			.getComputedStyle(document.documentElement)
			.getPropertyValue('--cool-font');

		const minimalDlg = doc.createElement('div');
		minimalDlg.setAttribute('role', 'dialog');
		minimalDlg.setAttribute('aria-modal', 'true');
		minimalDlg.setAttribute('aria-labelledby', msgId);
		minimalDlg.tabIndex = -1;
		minimalDlg.style.outline = 'none';

		// Center the dialog over the slide preview.
		const rect = canvas.getBoundingClientRect();
		minimalDlg.style.position = 'absolute';
		minimalDlg.style.left = rect.left + rect.width / 2 + 'px';
		minimalDlg.style.top = rect.top + rect.height / 2 + 'px';
		minimalDlg.style.transform = 'translate(-50%, -50%)';
		minimalDlg.style.display = 'flex';
		minimalDlg.style.alignItems = 'center';
		minimalDlg.style.gap = '14px';
		minimalDlg.style.maxWidth = '80%';
		minimalDlg.style.padding = '16px 24px';
		minimalDlg.style.backgroundColor = '#262626';
		minimalDlg.style.color = '#e8e8e8';
		minimalDlg.style.borderRadius = '8px';
		minimalDlg.style.fontSize = '16px';
		minimalDlg.style.fontFamily = fontFamily;
		minimalDlg.style.boxShadow = 'rgba(0, 0, 0, 0.5) 0px 2px 8px 0px';

		const message = doc.createElement('span');
		message.id = msgId;
		message.textContent =
			isLinkValid ?
				_('You are leaving the presentation.')
			:	_('The link is not valid.');
		minimalDlg.appendChild(message);

		if (isLinkValid) {
			const action = doc.createElement('button');
			action.textContent = _('Open link');
			action.style.border = 'none';
			action.style.background = 'transparent';
			action.style.color = '#e88d3a';
			action.style.fontSize = '16px';
			action.style.fontFamily = 'inherit';
			action.style.cursor = 'pointer';
			action.style.whiteSpace = 'nowrap';
			action.addEventListener(
				'click',
				function () {
					let target = url;
					if ('processCoolUrl' in window) {
						target = window.processCoolUrl({ url: target, type: 'doc' });
					}
					window.open(target, '_blank', 'noopener');
					this._hideExternalLinkDialog();
				}.bind(this),
			);
			minimalDlg.appendChild(action);
		}

		overlay.appendChild(minimalDlg);

		// Clicking the backdrop (outside the dialog) cancels, like a modal.
		overlay.addEventListener(
			'click',
			function (e) {
				if (e.target === overlay) this._hideExternalLinkDialog();
			}.bind(this),
		);

		// Trap 'Tab' within the dialog, cancel on Escape.
		this._externalLinkKeyHandler = function (e) {
			if (e.key === 'Escape') {
				this._hideExternalLinkDialog();
			} else if (e.key === 'Tab') {
				e.preventDefault();
				const button = minimalDlg.querySelector('button');
				if (button) button.focus();
			}
			e.stopPropagation();
		}.bind(this);
		overlay.addEventListener('keydown', this._externalLinkKeyHandler);

		doc.body.appendChild(overlay);
		this._externalLinkDialog = overlay;
		minimalDlg.focus();
	}

	_hideExternalLinkDialog() {
		if (this._externalLinkDialog) {
			this._externalLinkDialog.remove();
			this._externalLinkDialog = null;
		}
		this._externalLinkKeyHandler = null;
	}

	// Attach tooltips to buttons
	_attachTooltips(buttons) {
		buttons.forEach(
			function (button) {
				button.addEventListener(
					'mouseenter',
					function () {
						// Add hover effect for enabled button only
						if (!button.disable)
							button.style.backgroundColor = this.PresenterConsoleBtnHoverColor;

						button.style.borderRadius = this.PresenterConsoleBtnRadius;
						const tooltipText = button.getAttribute('data-cooltip') || 'Button'; // Default text if no attribute
						this._showTooltip(button, tooltipText);
					}.bind(this),
				);

				const hideTooltip = this._hideTooltip.bind(this);
				button.addEventListener(
					'mouseleave',
					function () {
						// Remove hover effect
						if (!button.disable) button.style.backgroundColor = 'transparent';

						// Hide tooltip
						this._hideTooltip();
					}.bind(this),
				);
				// for slides view change element on screen to show all the slides in that case tooltip should be hidden
				if (button.getAttribute('data-cooltip') === this.labels.slides)
					button.addEventListener('click', hideTooltip);
			}.bind(this),
		);
	}

	// Changes the shown size of the notes by the increment. The zoom is kept as the
	// difference from the fitted size, so the following slides are shown that much larger or
	// smaller than they fit.
	_adjustFontSize(increment) {
		const shownSize = parseFloat(this._notes.style.fontSize);
		this._notesZoom = shownSize + increment - this._notesFittedFontSize;
		this._fitNotesFontSize();
	}

	_notesOverflow() {
		return (
			this._notes.scrollHeight > this._notes.clientHeight ||
			this._notes.scrollWidth > this._notes.clientWidth
		);
	}

	// Shows the notes at the largest font size that fits the pane, so a few short lines are
	// easy to read from a distance. The fitted size is at least the base size and at most
	// 48px. Notes that do not fit at the base size keep it and scroll. The "No Notes"
	// placeholder is fitted at the base size. The zoom is added to the fitted size, and the
	// shown size stays between 12px and 64px. The scroll position stays where it was.
	_fitNotesFontSize() {
		const MAX_FITTED_FONT_SIZE = 48;
		const MIN_FONT_SIZE = 12;
		const MAX_FONT_SIZE = 64;

		if (!this._notes) return;

		let low = this._notesBaseFontSize;
		let high = low;
		// A pane with no height is hidden, and the size it would fit at is unknown.
		if (this._notes.clientHeight > 0 && this._hasNotes)
			high = MAX_FITTED_FONT_SIZE;

		// The sizes tried while measuring can fit the pane and reset the scroll position.
		const scrollTop = this._notes.scrollTop;

		// Halve the range of sizes until the largest one that fits is left. The scroll bar is
		// off while measuring, so the text wraps in the same width at every size.
		this._notes.style.overflowY = 'hidden';
		while (low < high) {
			const middle = Math.ceil((low + high) / 2);
			this._notes.style.fontSize = `${middle}px`;
			if (this._notesOverflow()) high = middle - 1;
			else low = middle;
		}
		this._notesFittedFontSize = low;
		const size = Math.min(
			Math.max(low + this._notesZoom, MIN_FONT_SIZE),
			MAX_FONT_SIZE,
		);
		this._notes.style.fontSize = `${size}px`;
		this._notes.style.overflowY = 'auto';
		this._notes.scrollTop = scrollTop;

		const zoomIn = this._proxyPresenter.document.querySelector('#increase');
		const zoomOut = this._proxyPresenter.document.querySelector('#decrease');
		if (zoomIn && zoomOut) {
			if (size < MAX_FONT_SIZE) this._enableButton(zoomIn);
			else this._disableButton(zoomIn);
			if (size > MIN_FONT_SIZE) this._enableButton(zoomOut);
			else this._disableButton(zoomOut);
		}
	}

	_createTextScalerContainer() {
		// Create the main container div
		let fontChangeContainer =
			this._proxyPresenter.document.createElement('div');
		fontChangeContainer.id = 'textScaler';
		fontChangeContainer.style.display = 'none';

		// Create the plus button
		let plusButton = this._proxyPresenter.document.createElement('button');
		plusButton.id = 'increase';
		plusButton.setAttribute('data-cooltip', this.labels.zoomIn); // Set the tooltip text

		// Create the image for the plus button
		let plusImage = this._proxyPresenter.document.createElement('img');
		plusImage.src = LOUtil.getImageURL('presenterscreen-ButtonPlusNormal.svg');
		plusImage.alt = this.labels.zoomIn; // Names the button for a screen reader
		// Add the image inside the plus button
		plusButton.appendChild(plusImage);

		// Create the minus button
		let minusButton = this._proxyPresenter.document.createElement('button');
		minusButton.id = 'decrease';
		minusButton.setAttribute('data-cooltip', this.labels.zoomOut); // Set the tooltip text
		// Create the image for the minus button
		let minusImage = this._proxyPresenter.document.createElement('img');
		minusImage.src = LOUtil.getImageURL(
			'presenterscreen-ButtonMinusNormal.svg',
		);
		minusImage.alt = this.labels.zoomOut; // Names the button for a screen reader

		// Add the image inside the minus button
		minusButton.appendChild(minusImage);

		// Add buttons to the container div
		fontChangeContainer.appendChild(plusButton);
		fontChangeContainer.appendChild(minusButton);

		// common button settings
		let fontScalerButtons = fontChangeContainer.querySelectorAll('button');
		fontScalerButtons.forEach(
			function (button) {
				button.style.display = 'flex';
				button.style.flexDirection = 'column';
				button.style.alignItems = 'center';
				button.style.backgroundColor = 'transparent';
				button.style.border = 'none';
				button.style.margin = '0 5px'; // Add some spacing between buttons
			}.bind(this),
		);

		// font change button action listener
		fontChangeContainer.addEventListener(
			'click',
			window.L.bind(this._onToolbarClick, this),
		);

		return fontChangeContainer;
	}

	_pauseButton() {
		// Update the image source
		let pauseBtn = this._proxyPresenter.document.querySelector('#pause');
		let imgElem = this._proxyPresenter.document.querySelector('#pause>img');
		if (this._pause) {
			imgElem.src = 'images/presenterscreen-ButtonResumeTimerNormal.svg';
			pauseBtn.setAttribute('data-cooltip', this.labels.resume); // Set the tooltip text
			pauseBtn.setAttribute('aria-label', this.labels.resume);
		} else {
			imgElem.src = 'images/presenterscreen-ButtonPauseTimerNormal.svg';
			pauseBtn.setAttribute('data-cooltip', this.labels.pause); // Set the tooltip text
			pauseBtn.setAttribute('aria-label', this.labels.pause);
		}

		// Kind of special case, on restart we will nor show tooltip on play/pause button
		if (!this._timerReset) {
			this._showTooltip(pauseBtn, pauseBtn.getAttribute('data-cooltip'));
			return;
		}
		this._timerReset = false;
	}

	_onKeyDown(e) {
		this._presenter.getNavigator().onKeyDown(e);
	}

	_onClickPreview(e) {
		this._presenter.getNavigator().onClick(e);
	}

	_onToolbarClick(e) {
		let target = e.target;
		if (!target) {
			return;
		}

		if (target.localName !== 'button') {
			target = target.parentElement;
		}

		if (target.localName !== 'button') {
			return;
		}

		const isLastSlide = this._currentIndex + 1 == this._visibleSlidesCount;
		switch (target.id) {
			case 'prev': {
				this._presenter.getNavigator().rewindEffect();
				break;
			}
			case 'next': {
				if (this._navigateSkipTransition) {
					this._presenter.getNavigator().skipEffect();
				} else {
					this._presenter.getNavigator().dispatchEffect();
				}
				// if repeat after sec is set then do not close on last slide
				if (isLastSlide && !this._presenter._presentationInfo.isEndless) {
					this._onWindowClose();
					break;
				}
				break;
			}
			case 'pause':
				this._pause = !this._pause;
				this._pauseButton();
				break;
			case 'restart':
				this._pause = false;
				this._ticks = 0;
				this._drawClock();
				this._timerReset = true;
				this._pauseButton();
				this._proxyPresenter.clearInterval(this._timer);
				this._timer = this._proxyPresenter.setInterval(
					window.L.bind(this._onTimer, this),
					1000,
				);
				break;
			case 'presentToAll':
				this._onPresentToAll();
				break;
			case 'help':
				// TODO. add help.collaboraonline.com
				window.open('https://collaboraonline.com', '_blank', 'noopener');
				break;
			case 'skip':
				this._onSkipTransitions();
				break;
			case 'notes':
				if (this._proxyPresenter.document.contains(this._notes)) {
					this._onHideNotes();
				} else {
					this._onShowNotes();
				}
				break;
			case 'slides':
				this._onShowSlides();
				break;
			case 'exchange':
				this._exchangeMonitors();
				break;
			case 'close-slides':
				this._onHideSlides();
				break;
			case 'exit':
				// Closing the console window runs the unload handler, which ends
				// the presentation and closes the slideshow window too.
				this._proxyPresenter.close();
				break;
			case 'increase':
				this._adjustFontSize(2);
				break;
			case 'decrease':
				this._adjustFontSize(-2);
				break;
		}

		e.stopPropagation();
	}

	_resizePreviews(width, height) {
		let preview;
		let previews = this._slides.querySelector('#slides-preview');
		let size = this._map.getPreview(this._previewId(0), 0, width, height, {
			fetchThumbnail: false,
			autoUpdate: false,
		});

		for (let index = 0; index < this._visibleSlidesCount; index++) {
			preview = previews.children.item(index);
			if (
				preview.width !== size.width ||
				preview.height !== size.height ||
				width !== size.width ||
				height !== size.height
			) {
				this._map.getPreview(
					this._previewId(preview._index),
					preview._index,
					size.width,
					size.height,
					{
						autoUpdate: false,
						slideshow: true,
					},
				);
			}
		}
	}

	_onSkipTransitions() {
		this._navigateSkipTransition = !this._navigateSkipTransition;

		let elem = this._proxyPresenter.document.querySelector('#skip');
		this.toggleButtonState(elem, this._navigateSkipTransition);
		const slideshowAnimToggleText =
			this._navigateSkipTransition ?
				_('Enable Animations')
			:	_('Disable Animations');
		elem.setAttribute('aria-label', slideshowAnimToggleText);
		elem.setAttribute('data-cooltip', slideshowAnimToggleText);
	}

	_onShowSlides() {
		let elem = this._proxyPresenter.document.querySelector('#slides');
		this.toggleButtonState(elem, true);

		// Show Back button to go into previous page (Current slides page)
		let closeSlideButton =
			this._proxyPresenter.document.querySelector('#close-slides');
		closeSlideButton.style.display = 'block';

		elem = this._proxyPresenter.document.querySelector('#next-presentation');
		let rect = elem.getBoundingClientRect();
		let notesSeparator =
			this._proxyPresenter.document.querySelector('#notes-separator');
		notesSeparator.style.display = 'none';
		this._first.style.display = 'none';
		this._second.style.display = 'none';

		elem = this._proxyPresenter.document.querySelector('#presentation-content');
		elem.appendChild(this._slides);

		if (this._selectedImg) {
			this._selectedImg.scrollIntoView();
		}

		this._proxyPresenter.setTimeout(
			window.L.bind(this._resizePreviews, this, rect.width, rect.height),
			0,
		);
	}

	_onHideSlides() {
		let elem = this._proxyPresenter.document.querySelector(
			'#presentation-content',
		);

		this._slides.remove();
		let notesSeparator =
			this._proxyPresenter.document.querySelector('#notes-separator');
		notesSeparator.style.display = 'block';

		this._first.style.display = 'flex';
		this._second.style.display = 'flex';

		elem = this._proxyPresenter.document.querySelector('#slides');
		this.toggleButtonState(elem, false);

		// Hide back button on normal view
		let closeSlideButton =
			this._proxyPresenter.document.querySelector('#close-slides');
		closeSlideButton.style.display = 'none';

		this._onResize();
	}

	_exchangeMonitors() {
		window.postMobileMessage('EXCHANGEMONITORS');
	}

	_selectImg(img) {
		if (this._selectedImg) {
			this._selectedImg.style.border = '3px solid transparent';
			this._selectedImg = null;
		}

		if (img) {
			this._selectedImg = img;
			this._selectedImg.style.border =
				'3px solid rgb(' + this.slideSelectionColor + ')';
		}
	}

	_onClickSlides(e) {
		if (e.target && e.target.localName === 'img') {
			this._selectImg(e.target);

			if (this._selectedImg && this._proxyPresenter) {
				this._proxyPresenter.requestAnimationFrame(
					function (navigator, index) {
						navigator.displaySlide(index, true);
					}.bind(
						null,
						this._presenter.getNavigator(),
						this._selectedImg._index,
					),
				);
			}
		}

		e.stopPropagation();
	}

	_onShowNotes() {
		let elem = this._proxyPresenter.document.querySelector('#notes');
		this.toggleButtonState(elem, true);

		let container = this._proxyPresenter.document.querySelector(
			'#next-slide-container',
		);
		this._notes.style.borderTopColor = this.slideShowColor;

		let notesSeparator =
			this._proxyPresenter.document.querySelector('#notes-separator');
		notesSeparator.style.color = this.slideShowColor;

		// show font scaler container on show notes
		let textScaler = this._proxyPresenter.document.querySelector('#textScaler');
		textScaler.style.display = 'flex';

		// Insert _notes before textScaler
		container.insertBefore(this._notes, textScaler);
		this._fitNotesFontSize();
	}

	_onHideNotes(e) {
		let notesSeparator =
			this._proxyPresenter.document.querySelector('#notes-separator');
		notesSeparator.style.color = 'transparent';

		// hide font scaler container on hide notes
		let textScaler = this._proxyPresenter.document.querySelector('#textScaler');
		textScaler.style.display = 'none';
		this._notes.style.borderTopColor = 'transparent';

		this._notes.remove();

		let elem = this._proxyPresenter.document.querySelector('#notes');
		this.toggleButtonState(elem, false);

		if (e) {
			e.stopPropagation();
		}
	}

	_onPresentToAll() {
		app.map.slideShowPresenter.setLeader(true);
		app.map.slideShowPresenter._presentToAllInProgress = true;
		app.map.fire('newpresentinwindow');
	}

	_disableButton(elem) {
		elem.disabled = true;
		elem.style.opacity = '0.5';
	}

	_enableButton(elem) {
		elem.disabled = false;
		elem.style.opacity = '1';
	}

	toggleButtonState(elem, toggleOn) {
		if (toggleOn) {
			// Apply the 'selected' styles on show notes to display toggle effect on button
			elem.style.filter = 'brightness(1.4)';
			elem.style.backgroundColor = 'black';
			elem.disable = true;
		} else {
			elem.style.filter = '';
			elem.style.backgroundColor = 'transparent';
			elem.disable = false;
		}
	}

	_onTimer() {
		if (!this._proxyPresenter) {
			return;
		}

		if (!this._pause) {
			++this._ticks;
		}

		this._proxyPresenter.requestAnimationFrame(this._drawClock.bind(this));
	}

	_drawClock() {
		if (!this._proxyPresenter || !this._proxyPresenter.document) {
			return;
		}

		let sec, min, hour, elem;
		if (!this._pause) {
			sec = this._ticks % 60;
			min = Math.floor(this._ticks / 60);
			hour = Math.floor(min / 60);
			min = min % 60;

			elem = this._proxyPresenter.document.querySelector('#timer');
			if (elem) {
				elem.innerText =
					String(hour).padStart(2, '0') +
					':' +
					String(min).padStart(2, '0') +
					':' +
					String(sec).padStart(2, '0');
			}
		}

		let dateTime = new Date();
		elem = this._proxyPresenter.document.querySelector('#today');
		if (elem) {
			elem.innerText = dateTime.toLocaleTimeString(String.Locale, {
				hour: '2-digit',
				minute: '2-digit',
				second: '2-digit',
			});
		}

		let next =
			this._proxyPresenter.document.querySelector('#next-presentation');
		if (
			this._ticks % 2 === 0 &&
			typeof this._lastIndex !== 'undefined' &&
			next
		) {
			const nextIndex = this._getNextVisibleSlide(this._lastIndex);
			this._proxyPresenter.setTimeout(
				window.L.bind(this._fetchPreview, this, nextIndex, next),
				0,
			);
		}
	}

	_fetchPreview(index, elem) {
		if (index >= this._getSlidesCount()) {
			return;
		}

		let rect = elem.getBoundingClientRect();
		if (rect.width === 0 && rect.height === 0) {
			return;
		}

		let preview = this._previews[index];
		if (preview) {
			this._lastIndex = index;
			return;
		}

		let size = this._map.getPreview(
			this._previewId(0),
			0,
			rect.width,
			rect.height,
			{
				fetchThumbnail: false,
				autoUpdate: false,
			},
		);

		this._map.getPreview(
			this._previewId(index),
			index,
			size.width,
			size.height,
			{
				autoUpdate: false,
				slideshow: true,
			},
		);
	}

	_onWindowClose() {
		if (this._proxyPresenter && !this._proxyPresenter.closed)
			this._proxyPresenter.close();

		this._active = false;
		app.map.slideShowPresenter._presentToAllInProgress = false;
		window.removeEventListener('beforeunload', this._boundOnWindowClose);

		this._presenter.endPresentation(true);
	}

	_onConsoleClose() {
		if (this._presenter._slideShowWindowProxy) {
			this._presenter.endPresentation(true);
		}

		this._proxyPresenter.removeEventListener('resize', this._boundOnResize);
		this._proxyPresenter.removeEventListener('keydown', this._boundOnKeyDown);
		this._proxyPresenter.clearInterval(this._timer);
		if (this._tooltip) this._tooltip.disable();
		this._proxyPresenter.close();
		this._active = false;
		app.map.slideShowPresenter._presentToAllInProgress = false;

		if (this._slideMirror) {
			this._presenter.slideMirrors.delete(this._slideMirror);
			this._slideMirror.dispose();
			delete this._slideMirror;
		}

		delete this._proxyPresenter;
		delete this._currentIndex;
		delete this._lastIndex;
		delete this._previews;

		this._map.off('newslideshowframe', this._onNextFrame, this);
		this._map.off('transitionstart', this._onTransitionStart, this);
		this._map.off('transitionend', this._onTransitionEnd, this);
		this._map.off('tilepreview', this._onTilePreview, this);
	}

	// A slide preview shares its container with the control row, and beside the next slide with
	// the notes pane. Those keep their own height, so the preview gets what is left.
	_heightLeftForPreview(container, preview) {
		const rowGap =
			parseFloat(this._proxyPresenter.getComputedStyle(container).rowGap) || 0;
		let height = container.getBoundingClientRect().height;
		let shownCount = 0;
		for (const sibling of container.children) {
			const style = this._proxyPresenter.getComputedStyle(sibling);
			if (style.display === 'none') {
				continue;
			}
			++shownCount;
			if (sibling === preview) {
				continue;
			}
			height -=
				sibling.getBoundingClientRect().height +
				parseFloat(style.marginTop) +
				parseFloat(style.marginBottom);
		}
		height -= rowGap * Math.max(shownCount - 1, 0);
		return Math.max(height, 0);
	}

	_resizeSlideView(viewContainerId, slideViewId) {
		let container = this._proxyPresenter.document.querySelector(
			'#' + viewContainerId,
		);
		if (!container) {
			return;
		}
		let slideView = this._proxyPresenter.document.querySelector(
			'#' + slideViewId,
		);
		let rect = container.getBoundingClientRect();
		let size = this._map.getPreview(
			this._previewId(0),
			0,
			rect.width,
			this._heightLeftForPreview(container, slideView),
			{
				fetchThumbnail: false,
				autoUpdate: false,
			},
		);
		if (slideView) {
			slideView.style.width = size.width + 'px';
			slideView.style.height = size.height + 'px';
		}
	}

	_onResize() {
		if (!this._proxyPresenter) {
			return;
		}

		this._proxyPresenter.clearTimeout(this._resizeTimeout);
		this._resizeSlideView('current-slide-container', 'current-presentation');
		this._resizeSlideView('next-slide-container', 'next-presentation');

		// timeControlContainer should also maintain it's width based on current-slide-container width, better for responsive view
		let timeControlContainer =
			this._proxyPresenter.document.querySelector('#timer-container');
		if (timeControlContainer) {
			timeControlContainer.style.width = this._currentSlideCanvas.style.width;
		}

		this._fitNotesFontSize();

		this._resizeTimeout = this._proxyPresenter.setTimeout(
			function () {
				let previews =
					this._proxyPresenter.document.querySelector('#slides-preview');
				if (previews && typeof this._currentIndex !== 'undefined') {
					let preview = this._proxyPresenter.document.querySelector(
						`#preview-slide-${this._currentIndex}`,
					);
					// 80vh
					let height = this._proxyPresenter.innerHeight * 0.8;
					// 25vw
					let width = this._proxyPresenter.innerWidth * 0.25;
					if (
						preview.width >= this._proxyPresenter.innerWidth ||
						preview.height >= this._proxyPresenter.innerHeight ||
						preview.width < width
					) {
						this._resizePreviews(width, height);
					}
				}
			}.bind(this),
			800,
		);
	}

	_onTransitionStart(e) {
		if (!this._proxyPresenter) {
			return;
		}

		this._currentIndex = e.slide;
		const isFirstSlide = this._currentIndex == 0;
		let elem = this._proxyPresenter.document.querySelector('#title-current');
		if (elem) {
			elem.innerText = _('Slide {0} of {1}')
				.replace('{0}', this._getVisibleIndex(e.slide) + 1)
				.replace('{1}', this._visibleSlidesCount);
		}
		if (isFirstSlide) this._disableButton(this._prevButton);
		else this._enableButton(this._prevButton);

		elem = this._proxyPresenter.document.querySelector('#next-presentation');
		if (elem) {
			const nextIndex = this._getNextVisibleSlide(this._currentIndex);
			this._fetchPreview(nextIndex, elem);
		}
	}

	// Reduces a notes fragment to the structural markup the console renders: paragraphs, line
	// breaks, lists and character formatting. Every attribute except the list type and every
	// other element is dropped, so the console keeps control of the fonts and the colours of the
	// notes pane. The text of a dropped element stays. Returns an empty string when there is
	// nothing to render.
	_sanitizeNotes(html) {
		if (!html || !DOMPurify.isSupported) return '';

		return DOMPurify.sanitize(html, {
			ALLOWED_TAGS: [
				'p',
				'br',
				'div',
				'span',
				'ul',
				'ol',
				'li',
				'b',
				'strong',
				'i',
				'em',
				'u',
				's',
				'strike',
				'sub',
				'sup',
			],
			// The type of an ol carries the roman or alphabetic numbering of a list.
			ALLOWED_ATTR: ['type'],
			ALLOW_DATA_ATTR: false,
			ALLOW_ARIA_ATTR: false,
		});
	}

	// The notes pane is narrow, so paragraphs and lists sit closer together than the browser
	// default. The text starts at the top of the pane and the pane ends with the last line.
	// The console window has the content security policy of the editor, which blocks style
	// elements, so the spacing is set on each element.
	_setNotesSpacing(content) {
		for (const block of content.querySelectorAll('p, ul, ol'))
			block.style.margin = '0 0 0.4em 0';
		for (const list of content.querySelectorAll('ul, ol'))
			list.style.paddingInlineStart = '1.2em';
		if (content.lastElementChild)
			content.lastElementChild.style.marginBottom = '0';
	}

	_onTransitionEnd(e) {
		if (!this._proxyPresenter) {
			return;
		}

		this._currentIndex = e.slide;

		if (this._notes) {
			let notes = this._presenter.getNotes(e.slide);
			let notesContentElem = this._notes.querySelector('#notes');
			notesContentElem.innerText = _('No Notes');
			this._hasNotes =
				!!notes && notes.toLowerCase() !== 'click to add notes'.toLowerCase();
			if (this._hasNotes) {
				const notesHtml = this._sanitizeNotes(
					this._presenter.getNotesHtml(e.slide),
				);
				// eslint-disable-next-line no-restricted-syntax -- sanitized notes markup
				if (notesHtml) notesContentElem.innerHTML = notesHtml;
				else notesContentElem.innerText = notes;
				this._setNotesSpacing(notesContentElem);
			}
			// Each slide shows its notes from the start.
			this._notes.scrollTop = 0;
			this._fitNotesFontSize();
		}

		let img = this._slides.querySelector(
			`#preview-slide-${this._currentIndex}`,
		);
		if (img) {
			this._selectImg(img);
		}

		let next =
			this._proxyPresenter.document.querySelector('#next-presentation');
		this.drawNext(next);
	}

	drawNext(elem) {
		if (!this._proxyPresenter) {
			return;
		}

		if (!elem) {
			return;
		}

		if (this._currentIndex === undefined) {
			return;
		}

		let rect = elem.getBoundingClientRect();
		if (rect.width === 0 && rect.height === 0) {
			this._proxyPresenter.requestAnimationFrame(
				this.drawNext.bind(this, elem),
			);
			return;
		}

		let size = this._map.getPreview(
			this._previewId(0),
			0,
			rect.width,
			rect.height,
			{
				fetchThumbnail: false,
				autoUpdate: false,
			},
		);

		const nextSlideIndex = this._getNextVisibleSlide(this._currentIndex);
		if (nextSlideIndex >= this._getSlidesCount()) {
			this.drawEnd(size, this._getRepeatDuration()).then(function (blob) {
				var reader = new FileReader();
				reader.onload = function (e) {
					elem.src = e.target.result;
				};
				reader.readAsDataURL(blob);
			});
			return;
		}

		let preview = this._previews[nextSlideIndex];
		if (!preview) {
			elem.src = document.querySelector('meta[name="previewImg"]').content;
		} else {
			elem.src = preview;
		}

		if (!preview || rect.width !== size.width || rect.height !== size.height) {
			this._map.getPreview(
				this._previewId(nextSlideIndex),
				nextSlideIndex,
				size.width,
				size.height,
				{
					autoUpdate: false,
					slideshow: true,
				},
			);
			elem.style.width = size.width + 'px';
			elem.style.height = size.height + 'px';
		}
	}

	drawEnd(size, repeat) {
		const width = size.width;
		const height = size.height;
		const offscreen = new OffscreenCanvas(width, height);
		const ctx = offscreen.getContext('2d');

		ctx.fillStyle = 'black';
		ctx.fillRect(0, 0, width, height);

		ctx.fillStyle = 'white';
		ctx.font = '20px sans-serif';
		ctx.textAlign = 'center';
		ctx.textBaseline = 'middle';

		if (repeat > 0) {
			ctx.fillText(
				_n('Repeat in %n second', 'Repeat in %n seconds', repeat),
				width / 2,
				height / 2,
				Math.max(0, width - 20),
			);
		} else {
			ctx.fillText(
				_('Click to exit presentation...'),
				width / 2,
				height / 2,
				Math.max(0, width - 20),
			);
		}

		return offscreen.convertToBlob({ type: 'image/png' });
	}

	// The current slide takes its frames from a context of its own when the canvas has WebGL2.
	_createSlideMirror(canvas) {
		try {
			return new SlideShow.SlideMirror(canvas);
		} catch (error) {
			app.console.debug(
				'PresenterConsole: the current slide shows images of the frames: ' +
					error,
			);
			return null;
		}
	}

	_onNextFrame(e) {
		if (e.mirrored) {
			++this._mirroredFrames;
			return;
		}

		const bitmap = e.frame;
		if (!bitmap) {
			return;
		}

		// We need to resize the frame to the current slide canvas size explicitly.
		// In fact, in Firefox transferFromImageBitmap does not resize it
		// automatically to the set canvas size as it occurs in Chrome.
		// According to Firefox version we can have 2 different behavior:
		// on older versions (like 115) the frame is cropped wrt. the canvas size
		// on newer versions (like 121) the canvas is automatically resized to
		// frame size, the latter case can lead to worse performance.
		const mirroredFrames = this._mirroredFrames;
		createImageBitmap(bitmap, {
			resizeWidth: this._currentSlideCanvas.width,
			resizeHeight: this._currentSlideCanvas.height,
		}).then(
			function (image) {
				if (!this._proxyPresenter) {
					image.close();
					return;
				}
				if (!this._slideMirror) {
					this._proxyPresenter.requestAnimationFrame(
						function (context, image) {
							context.transferFromImageBitmap(image);
						}.bind(null, this._currentSlideContext, image),
					);
					return;
				}
				this._proxyPresenter.requestAnimationFrame(
					function (mirror, image) {
						// A frame that the mirror drew after the image was taken is newer.
						if (mirroredFrames === this._mirroredFrames)
							mirror.drawImage(image);
						image.close();
					}.bind(this, this._slideMirror, image),
				);
			}.bind(this),
		);
	}

	_onTilePreview(e) {
		if (!this._proxyPresenter) {
			return;
		}

		if (this._currentIndex === undefined) {
			return;
		}

		// A preview rendered on the server names its id as a string, one rendered from vector
		// primitives keeps the number it was asked with.
		if (Number(e.id) !== this._previewId(e.partIndex)) {
			return;
		}

		const nextSlideIndex = this._getNextVisibleSlide(this._currentIndex);
		if (nextSlideIndex === e.partIndex) {
			let next =
				this._proxyPresenter.document.querySelector('#next-presentation');
			if (next) {
				next.src = e.tile.src;
			}
		}

		this._previews[e.partIndex] = e.tile.src;
		this._lastIndex = e.partIndex;

		let img = this._slides.querySelector(`#preview-slide-${e.partIndex}`);
		if (img) {
			img.src = e.tile.src;
			img.width = e.width;
			img.height = e.height;
		}
	}

	_computeCanvas(canvas) {
		let rect = canvas.getBoundingClientRect();
		let size = this._presenter._slideCompositor.computeLayerResolution(
			rect.width,
			rect.height,
		);
		size = this._presenter._slideCompositor.computeLayerSize(size[0], size[1]);
		canvas.width = size[0];
		canvas.height = size[1];
	}
}

SlideShow.PresenterConsole = PresenterConsole;
