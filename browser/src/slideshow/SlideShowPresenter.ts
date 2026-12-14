// @ts-strict-ignore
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
 * SlideShowPresenter is responsible for presenting the slide show and transitions
 */

declare var SlideShow: any;

interface VideoInfo {
	// The id of the video's shape, which an effect on the video names as its target.
	id: number;
	url: string;
	mimeType?: string;
	hasPoster?: boolean;
	loop: boolean;
	mute: boolean;
	x: number;
	y: number;
	width: number;
	height: number;
}

interface ClickRect {
	x: number;
	y: number;
	width: number;
	height: number;
}

function hitTest(bounds: ClickRect, x: number, y: number) {
	return (
		x >= bounds.x &&
		x <= bounds.x + bounds.width &&
		y >= bounds.y &&
		y <= bounds.y + bounds.height
	);
}

interface ClickAction {
	action:
		| 'bookmark'
		| 'document'
		| 'prevpage'
		| 'nextpage'
		| 'firstpage'
		| 'lastpage'
		| 'sound'
		| 'verb'
		| 'program'
		| 'macro'
		| 'stoppresentation';
	bookmark?: string;
	targetSlide?: string;
	document?: string;
	sound?: string;
	id?: string;
	verb?: string;
	program?: string;
	macro?: string;
}

interface Interaction {
	bounds: ClickRect;
	clickAction?: ClickAction;
}

interface Trigger {
	hash: string;
	bounds: DOMRect;
}

// A sound in the document, as a URL the browser can fetch.
interface TransitionSoundInfo {
	url: string;
	mimeType?: string;
	// Whether the sound repeats until another transition sound starts or a slide stops it.
	loop: boolean;
}

interface SlideInfo {
	hash: string;
	index: number;
	name: string;
	notes: string;
	// The same notes as an HTML fragment, with paragraphs, lists and character formatting.
	// Absent when the document engine does not supply it.
	notesHtml?: string;
	a11y?: string;
	empty: boolean;
	hidden?: boolean;
	masterPage: string;
	masterPageObjectsVisibility: boolean;
	videos: Array<VideoInfo>;
	masterVideos?: Array<VideoInfo>;
	gifs?: Array<GifInfo>;
	interactions: Array<Interaction>;
	transitionDuration: number;
	nextSlideDuration: number;
	transitionDirection: boolean;
	transitionType: string | undefined;
	transitionLabel: string | undefined;
	transitionSubtype: string | undefined;
	transitionFadeColor: string | undefined;
	// The sound that starts when the slide shows.
	transitionSound?: TransitionSoundInfo;
	// Whether the slide ends the transition sound that is playing.
	stopSound?: boolean;
	background: {
		isCustom: boolean;
		fillColor: string;
	};
	animations: any;
	triggers: Array<Trigger>;
	next: string;
	prev: string;
	indexInSlideShow?: number;
	// The slide's part identifier: the page's GUID in braced form.
	part: string;
	slideWidth: number;
	slideHeight: number;
}

interface PresentationInfo {
	slides: Array<SlideInfo>;
	docWidth: number;
	docHeight: number;
	isEndless: boolean;
	loopAndRepeatDuration: number | undefined;
}

class SlideShowPresenter {
	_map: any = null;
	_presentationInfo: PresentationInfo = null;
	_slideCompositor: SlideCompositor = null;
	_fullscreen: Element = null;
	_fullscreenResizeObserver: ResizeObserver = null;
	// True while the Android shell has been told that a slide show is on screen.
	private _androidSlideShowReported: boolean = false;
	_presenterContainer: HTMLDivElement = null;
	_slideShowCanvas: HTMLCanvasElement = null;
	// Set while the show has its own document, which map.tooltip cannot draw in.
	private _slideTooltip: { disable(): void } | null = null;
	private _slideTooltipContainer: HTMLDivElement | null = null;
	// On the web build this is the in-page iframe the slideshow renders into.
	// On the desktop app it is a real top-level window opened with
	// window.origOpen, so the original document window keeps its content.
	_slideShowWindowProxy: HTMLIFrameElement | Window = null;
	_slideShowInSeparateWindow: boolean = false;
	_windowCloseInterval: ReturnType<typeof setInterval> = null;
	_slideRenderer: SlideRenderer = null;
	// The canvases in other windows that show each frame of the slideshow.
	readonly slideMirrors = new Set<SlideMirror>();
	_canvasLoader: CanvasLoader | null = null;
	_progressBarContainer: HTMLDivElement | null = null;
	_slideNavContainer: HTMLDivElement | null = null;
	_enableA11y: boolean = false;
	_presentToAllInProgress: boolean = false;
	_isWelcomePresentation: boolean = false;
	private _pauseTimer: PauseTimerGl | PauseTimer2d;
	private _slideControlsTimer: ReturnType<typeof setTimeout> | null = null;
	private _slideShowHandler: SlideShowHandler;
	// The start of a show that waits for its release, and whether a start was held already.
	private _heldStart: (() => void) | null = null;
	private _startWasHeld: boolean = false;
	private _slideShowNavigator: SlideShowNavigator;
	public _metaPresentation: MetaPresentation;
	private _startSlide: number;
	private _startEffect: number;
	private _presentationInfoChanged: boolean = false;
	private _navigateSkipTransition: boolean = false;
	_skipNextSlideShowInfoChangedMsg: boolean = false;
	private _cypressSVGPresentationTest: boolean = false;
	private _onKeyDownHandler: (e: KeyboardEvent) => void;
	private _onImpressModeChanged: any = null;
	private _startingPresentation: boolean = false;
	private _hammer: HammerManager;
	private _wasInDarkMode: boolean = false;
	private _isLeader: boolean = false;
	// sometimes user may start presentation by themselves
	// which means they are not leader but they are not follower either
	private _isFollower: boolean = false;
	private _isFollowing: boolean = false;
	private _followBtn: HTMLElement | null = null;
	private _prevButton: HTMLImageElement | null = null;
	private _nextButton: HTMLImageElement | null = null;
	// The view of another user who presents to all, or null when nobody else does.
	private _presenterViewId: number | null = null;
	// True when the user closed the snackbar that says who presents, until that presentation
	// ends.
	private _presentingSnackbarDismissed: boolean = false;
	// The label of the snackbar that says who presents, while it shows or waits to show.
	private _presentingSnackbarLabel: string | null = null;
	// The timer that checks the snackbar that says who presents, or null when none waits.
	private _presentingSnackbarTimer: ReturnType<typeof setTimeout> | null = null;

	private showFollow(me: boolean) {
		this._map.uiManager.showButton('slide-presentation-follow', !me);
		this._map.uiManager.enableButton('slide-presentation-follow-me', me);
	}

	constructor(map: any, enableA11y: boolean) {
		this._cypressSVGPresentationTest =
			window.L.Browser.cypressTest || 'Cypress' in window;
		this._map = map;
		this._enableA11y = enableA11y;
		this._init();
		this.addHooks();
		this.showFollow(true);
	}

	addHooks() {
		this._map.on('presentationinfo', this.onSlideShowInfo, this);
		this._map.on('newfullscreen', this._onStart, this);
		this._map.on('newpresentinwindow', this._onStartInWindow, this);
		this._map.on('slideshowback', this._onAndroidBack, this);
		window.L.DomEvent.on(
			document,
			'fullscreenchange',
			this._onFullScreenChange,
			this,
		);
		this._map.on('updateparts', this.onUpdateParts, this);
		this._map.on(
			'handleslideshowprogressbar',
			this.handleSlideShowProgressBar,
			this,
		);
		this._map.on(
			'presentercanvasclick',
			this._handlePresenterCanvasClick,
			this,
		);

		// Follow me slide hooks
		this._map.on(
			'newfollowmepresentation dispatcheffect rewindeffect followvideo endpresentation displayslide effect skipalleffect slideshowfollowon',
			this.handleFollowMeEvents,
			this,
		);
		this._map.on('addview', this.schedulePresentingSnackbarUpdate, this);
		this._map.on('removeview', this._onRemoveView, this);
	}

	removeHooks() {
		this._map.off('presentationinfo', this.onSlideShowInfo, this);
		this._map.off('newfullscreen', this._onStart, this);
		this._map.off('newpresentinwindow', this._onStartInWindow, this);
		this._map.off('slideshowback', this._onAndroidBack, this);
		window.L.DomEvent.off(
			document,
			'fullscreenchange',
			this._onFullScreenChange,
			this,
		);
		this._map.off('updateparts', this.onUpdateParts, this);
		this._map.off(
			'handleslideshowprogressbar',
			this.handleSlideShowProgressBar,
			this,
		);
		this._map.off(
			'presentercanvasclick',
			this._handlePresenterCanvasClick,
			this,
		);

		// Follow me slide hooks
		this._map.off(
			'newfollowmepresentation dispatcheffect rewindeffect followvideo endpresentation displayslide effect skipalleffect slideshowfollowon',
			this.handleFollowMeEvents,
			this,
		);
		this._map.off('addview', this.schedulePresentingSnackbarUpdate, this);
		this._map.off('removeview', this._onRemoveView, this);
	}

	private _setPresenterViewId(info: any) {
		if (typeof info.viewId !== 'number' || info.viewId < 0) return;
		// We disable present to all if someone else has already started in the UI
		// so this is for the case that two people click present to all almost simeltaneously
		// before we have time to disable for the second user.
		if (info.viewId !== this._presenterViewId)
			this._presentingSnackbarDismissed = false;
		this._presenterViewId = info.viewId;
	}
	private _onRemoveView(e: { viewId: number }) {
		if (e.viewId !== this._presenterViewId) return;
		this._presenterViewId = null;
		this._presentingSnackbarDismissed = false;
		this.schedulePresentingSnackbarUpdate();
	}

	private schedulePresentingSnackbarUpdate() {
		if (this._presentingSnackbarTimer !== null) return;
		this._presentingSnackbarTimer = app.timerRegistry.setTimeout(
			'presentingsnackbar',
			() => {
				this._presentingSnackbarTimer = null;
				this.updatePresentingSnackbar();
			},
			0,
		);
	}

	// Show the follow presenter snackbar if non-presenters have closed the presentation and
	// not already dismissed this specific snackbar. Close otherwise.
	private updatePresentingSnackbar() {
		const uiManager = this._map.uiManager;
		const viewId = this._presenterViewId;
		const name = viewId !== null ? this._map.getViewName(viewId) : null;
		const label = name ? _('%1 is presenting').replace('%1', name) : null;
		const hasSlideShow =
			this._checkAlreadyPresenting() || this._startingPresentation;
		const show =
			label !== null &&
			!this._presentingSnackbarDismissed &&
			!this.isLeader() &&
			!hasSlideShow;

		const shownLabel = this._presentingSnackbarLabel;
		if (shownLabel !== null && (!show || shownLabel !== label)) {
			uiManager.closeSnackbarWithLabel(shownLabel);
			this._presentingSnackbarLabel = null;
		}
		if (!show || uiManager.hasSnackbar(label)) return;

		this._presentingSnackbarLabel = label;
		uiManager.showSnackbar(
			label,
			/* action */ _('Follow Presentation'),
			/* callback */ () => app.dispatcher.dispatch('followpresentation'),
			/* timeout, -1 keeps it until closed */ -1,
			/* hasProgress */ false,
			/* withDismiss */ true,
			/* focusAction */ false,
			/* onDismiss */ () => {
				this._presentingSnackbarDismissed = true;
			},
			/* avatarViewId */ viewId,
		);
	}

	handleFollowMeEvents(info: any) {
		this.setFollower(true);
		switch (info.type) {
			case 'newfollowmepresentation':
				this._setPresenterViewId(info);
				this.schedulePresentingSnackbarUpdate();
				this.showFollow(false);
				if (this._checkAlreadyPresenting()) break;
				this.setFollowing(true);
				this._onStartInWindow({
					startSlideNumber:
						this._slideShowNavigator.getLeaderSlide() === -1 ?
							0
						:	this._slideShowNavigator.getLeaderSlide(),
					startEffectNumber:
						this._slideShowNavigator.getLeaderEffect() === 0 ?
							undefined
						:	this._slideShowNavigator.getLeaderEffect(),
				});
				break;
			case 'dispatcheffect':
				if (this.isFollowing()) this._slideShowNavigator.dispatchEffect(false);
				break;
			case 'rewindeffect':
				if (this.isFollowing()) this._slideShowNavigator.rewindEffect();
				break;
			case 'followvideo':
				if (this.isFollowing()) this._slideShowNavigator.followVideo(info);
				break;
			case 'displayslide':
				this._slideShowNavigator.setLeaderSlide(info);
				this._slideShowNavigator.resetLeaderEffect();
				if (this.isFollowing()) {
					// Navigate to the leader's slide if we are idle. If
					// we are loading, the fetchAndRun callback's catch-up
					// will handle it once the load completes.
					this._slideShowNavigator.followLeaderDisplaySlide(info.currentSlide);
				}
				break;
			case 'effect':
				this._slideShowNavigator.setLeaderEffect(info);
				break;
			case 'skipalleffect':
				info.currentEffect = Number.POSITIVE_INFINITY;
				this._slideShowNavigator.setLeaderEffect(info);
				break;
			case 'endpresentation':
				this._presenterViewId = null;
				this._presentingSnackbarDismissed = false;
				this.schedulePresentingSnackbarUpdate();
				this.setLeader(false);
				this.setFollower(false);
				this._slideShowNavigator.resetLeaderEffect();
				this._slideShowNavigator.resetLeaderSlide();
				this.showFollow(true);
				if (!this.isFollowing()) return;
				this.setFollowing(false);
				this.endPresentation(true);

				break;
			case 'slideshowfollowon':
				this._setPresenterViewId(info);
				this.schedulePresentingSnackbarUpdate();
				this.showFollow(false);
				break;
		}

		this.updateControls();
	}

	private _handlePresenterCanvasClick(event: any) {
		const navigator = this._slideShowNavigator;
		if (!navigator) return;

		const currentSlideIndex = navigator.currentSlideIndex;
		if (currentSlideIndex === undefined) return;

		const slideInfo =
			this._metaPresentation.getSlideInfoByIndex(currentSlideIndex);
		if (!slideInfo) return;

		if (event.relativeX !== undefined && event.relativeY !== undefined) {
			const x = event.relativeX * this._metaPresentation.getDocWidth();
			const y = event.relativeY * this._metaPresentation.getDocHeight();

			// text/shape hyperlinks click interactions
			if (navigator.tryExecuteInteractionAt(x, y, true)) return;

			if (!slideInfo.videos || slideInfo.videos.length === 0) return;

			const clickedVideo = slideInfo.videos.find((videoInfo) =>
				this.isPointInVideoArea(videoInfo, x, y),
			);

			if (clickedVideo) {
				const videoRenderer = this.getVideoRenderer(
					slideInfo.hash,
					clickedVideo,
				);
				if (videoRenderer) {
					videoRenderer.handleUserClick();
					return;
				}
			}
		}
	}

	private isPointInVideoArea(bounds: VideoInfo, x: number, y: number): boolean {
		return (
			x >= bounds.x &&
			x <= bounds.x + bounds.width &&
			y >= bounds.y &&
			y <= bounds.y + bounds.height
		);
	}

	private _init() {
		this._slideShowHandler = new SlideShowHandler(this);
		this._slideShowNavigator = new SlideShowNavigator(this._slideShowHandler);
		// do not allow user interaction until we get presentation info
		this._slideShowNavigator.disable();
		this._slideShowHandler.setNavigator(this._slideShowNavigator);
		this._slideShowNavigator.setPresenter(this);
		this._onKeyDownHandler = this._slideShowNavigator.onKeyDown.bind(
			this._slideShowNavigator,
		);
	}

	private onUpdateParts() {
		if (this._checkAlreadyPresenting() && !this._startingPresentation)
			this.onSlideShowInfoChanged();
	}

	public getNavigator() {
		return this._slideShowNavigator;
	}

	public getSlideInfo(slideNumber: number): SlideInfo | null {
		return this._presentationInfo ?
				this._presentationInfo.slides[slideNumber]
			:	null;
	}

	_getSlidesCount() {
		return this._presentationInfo ? this._presentationInfo.slides.length : 0;
	}

	_getRepeatDuration() {
		return this._presentationInfo ?
				this._presentationInfo.loopAndRepeatDuration
			:	0;
	}

	public isSlideHidden(slideNumber: number) {
		const slideInfo = this.getSlideInfo(slideNumber);
		return slideInfo ? slideInfo.hidden : true;
	}

	public getVisibleSlidesCount() {
		let count = 0;
		const slideCount = this._getSlidesCount();
		for (let i = 0; i < slideCount; ++i) {
			if (this.isSlideHidden(i)) continue;
			++count;
		}
		return count;
	}

	public getNextVisibleSlide(slideNumber: number) {
		let next = slideNumber;
		while (next < this._getSlidesCount()) {
			++next;
			if (!this.isSlideHidden(next)) break;
		}
		return next;
	}

	public getVisibleIndex(slideNumber: number) {
		let index = slideNumber;
		for (let i = 0; i < slideNumber; ++i) {
			if (this.isSlideHidden(i)) --index;
		}
		return index;
	}

	public isFullscreen() {
		if (this._cypressSVGPresentationTest) return false;
		return !!this._fullscreen;
	}

	public getCanvas(): HTMLCanvasElement {
		return this._slideShowCanvas;
	}

	public getNotes(slide: number) {
		const info = this.getSlideInfo(slide);
		return info ? info.notes : null;
	}

	public getNotesHtml(slide: number): string | null {
		const info = this.getSlideInfo(slide);
		return info && info.notesHtml ? info.notesHtml : null;
	}

	public getVideoRenderer(
		slideHash: string,
		videoInfo: VideoInfo,
	): AnimatedContentRenderer {
		return this._slideCompositor.getVideoRenderer(slideHash, videoInfo);
	}

	_onFullScreenChange() {
		// A presentation is running full screen only while its own container is
		// the full screen element. The document also goes full screen for the
		// View menu's Full Screen entry, which the slide show takes no part in.
		const fullscreen =
			(
				this._presenterContainer &&
				document.fullscreenElement === this._presenterContainer
			) ?
				this._presenterContainer
			:	null;

		if (!fullscreen && !this._fullscreen) return;

		this._fullscreen = fullscreen;
		if (this._fullscreen) {
			// window.addEventListener('keydown', this._onCanvasKeyDown.bind(this));
			window.addEventListener('keydown', this._onKeyDownHandler, true);
			this.centerCanvas();
			// The window manager grows the window to the screen some time after
			// this event arrives, so fit the slide again every time the full
			// screen element settles on a size.
			this._fullscreenResizeObserver = new ResizeObserver(() =>
				this.centerCanvas(),
			);
			this._fullscreenResizeObserver.observe(this._fullscreen);
		} else {
			this._stopWatchingFullscreenSize();
			// we need to cleanup current/prev slide
			this._slideShowNavigator.quit();
		}
	}

	// Tells the Android shell whether a slide show is on screen.
	private _postAndroidSlideShow(active: boolean) {
		this._androidSlideShowReported = active;
		window.postMobileMessage('SLIDESHOW ' + (active ? 'on' : 'off'));
	}

	// Tells the Android shell whether a slide show is on screen, once per change.
	private _reportAndroidSlideShow(active: boolean) {
		if (!window.ThisIsTheAndroidApp) return;
		if (active === this._androidSlideShowReported) return;
		this._postAndroidSlideShow(active);
	}

	// The hardware back button on Android ends the slide show, like Escape.
	private _onAndroidBack() {
		if (!this._slideShowCanvas) {
			this._postAndroidSlideShow(false);
			return;
		}
		this._slideShowNavigator.quit();
	}

	private _stopWatchingFullscreenSize() {
		if (!this._fullscreenResizeObserver) return;
		this._fullscreenResizeObserver.disconnect();
		this._fullscreenResizeObserver = null;
	}

	_stopFullScreen() {
		this._reportAndroidSlideShow(false);
		if (!this._slideShowCanvas) return;

		this._stopWatchingFullscreenSize();
		this._slideShowNavigator.endBlankScreen();

		this.stopLoader();
		if (this._slideCompositor) this._slideCompositor.deleteResources();
		this._slideRenderer.deleteResources();

		window.removeEventListener('keydown', this._onKeyDownHandler, true);

		window.L.DomUtil.remove(this._slideShowCanvas);
		this._slideShowCanvas = null;
		this.schedulePresentingSnackbarUpdate();
		if (this._presenterContainer) {
			window.L.DomUtil.remove(this._presenterContainer);
			this._presenterContainer = null;
			// Only the Windows shell took the document window full screen and
			// needs to be told to restore it.
			if (window.mode.isCODesktop() && !this._shellOpensSlideshowWindow()) {
				app.socket.sendMessage('FULLSCREENPRESENTATION false');
			}
		}
		// #7102 on exit from fullscreen we don't get a 'focus' event
		// in Chrome so a later second attempt at launching a presentation
		// fails
		this._map.focus();
	}

	private centerCanvas() {
		if (!this._slideShowCanvas) return;

		let winWidth = 0;
		let winHeight = 0;
		if (this._slideShowWindowProxy) {
			if (this._slideShowInSeparateWindow) {
				winWidth = (this._slideShowWindowProxy as Window).innerWidth;
				winHeight = (this._slideShowWindowProxy as Window).innerHeight;
			} else {
				winWidth = (this._slideShowWindowProxy as HTMLIFrameElement)
					.clientWidth;
				winHeight = (this._slideShowWindowProxy as HTMLIFrameElement)
					.clientHeight;
			}
		} else if (this.isFullscreen()) {
			// The styles below are in CSS pixels, so measure the full screen
			// element itself. Browser zoom scales that box, and the screen
			// dimensions do not follow it.
			winWidth = this._fullscreen.clientWidth;
			winHeight = this._fullscreen.clientHeight;
		}

		if (!winWidth || !winHeight) return;

		const canvas = this._slideShowCanvas;
		const aspect = canvas.width / canvas.height;

		// Fit the slide into the window keeping its aspect ratio, then round
		// the displayed box to whole pixels and centre it on integer offsets.
		let displayWidth: number;
		let displayHeight: number;
		if (winWidth < winHeight * aspect) {
			displayWidth = winWidth;
			displayHeight = Math.round(winWidth / aspect);
		} else {
			displayHeight = winHeight;
			displayWidth = Math.round(winHeight * aspect);
		}

		canvas.style.width = displayWidth + 'px';
		canvas.style.height = displayHeight + 'px';
		canvas.style.left = Math.round((winWidth - displayWidth) / 2) + 'px';
		canvas.style.top = Math.round((winHeight - displayHeight) / 2) + 'px';
		canvas.style.transform = 'none';
	}

	private _configureCloseButtonStyles(
		closeBtn: HTMLElement,
		closeImg: HTMLImageElement,
	) {
		closeBtn.style.position = 'absolute';
		closeBtn.style.top = '10px';
		closeBtn.style.right = '10px';
		closeBtn.style.width = '24px';
		closeBtn.style.height = '24px';
		closeBtn.style.cursor = 'pointer';
		closeImg.style.width = '100%';
		closeImg.style.height = '100%';
		closeImg.style.pointerEvents = 'none';
	}

	private _createPresenterHTML(
		parent: Element,
		width: number,
		height: number,
		showSwitchMonitors: boolean,
	) {
		const presenterContainer = window.L.DomUtil.create(
			'div',
			'leaflet-slideshow2',
			parent,
		);
		presenterContainer.id = 'presenter-container';
		const slideshowContainer = window.L.DomUtil.create(
			'div',
			'leaflet-slideshow2',
			presenterContainer,
		);
		slideshowContainer.id = 'slideshow-container';

		this._slideShowCanvas = this._createCanvas(
			slideshowContainer,
			width,
			height,
			showSwitchMonitors,
		);
		this._reportAndroidSlideShow(true);
		this.schedulePresentingSnackbarUpdate();

		// Inside a dialog the welcome slideshow has no close button of its own.
		if (
			this._isWelcomePresentation &&
			window.coolParams.get('embedded') !== 'true'
		) {
			const closeBtn = window.L.DomUtil.create(
				'div',
				'welcome-slideshow-close-btn',
				presenterContainer,
			);
			const closeImg = window.L.DomUtil.create(
				'img',
				'',
				closeBtn,
			) as HTMLImageElement;
			closeImg.src = app.LOUtil.getImageURL('closedoc.svg');

			this._configureCloseButtonStyles(closeBtn, closeImg);

			closeBtn.onclick = function (e: MouseEvent) {
				e.stopPropagation();
				app.dispatcher.dispatch('closeapp');
			};
		}

		return presenterContainer;
	}

	_createCanvas(
		parent: Element,
		width: number,
		height: number,
		showSwitchMonitors: boolean,
	) {
		const canvas = window.L.DomUtil.create(
			'canvas',
			'leaflet-slideshow2',
			parent,
		);

		canvas.id = 'slideshow-canvas';
		// set canvas styles
		canvas.style.margin = 0;
		canvas.style.position = 'absolute';

		if (this._enableA11y) {
			canvas.setAttribute('aria-live', 'assertive');
		}

		this._progressBarContainer = this._createProgressBar(parent);
		const presenterConsoleActive = !!this._map.presenterConsole?._active;
		if (!this._isWelcomePresentation && !presenterConsoleActive) {
			this._slideNavContainer = this._createSlideNav(
				parent,
				showSwitchMonitors,
			);
			this._showSlideControls();
		}

		canvas.addEventListener(
			'click',
			this._slideShowNavigator.onClick.bind(this._slideShowNavigator),
		);
		canvas.addEventListener(
			'mousemove',
			this._slideShowNavigator.onMouseMove.bind(this._slideShowNavigator),
		);
		if (!this._isWelcomePresentation && !presenterConsoleActive) {
			canvas.addEventListener('mousemove', this._showSlideControls.bind(this));
		}

		if (this._hammer) {
			this._hammer.off('swipe');
		}
		this._hammer = new Hammer(canvas);
		this._hammer.get('swipe').set({
			direction: Hammer.DIRECTION_ALL,
		});
		this._hammer.on(
			'swipe',
			window.touch
				.touchOnly(this._slideShowNavigator.onSwipe)
				.bind(this._slideShowNavigator),
		);

		this._slideShowHandler.getContext()._canvas = canvas;

		try {
			this._slideRenderer = new SlideRendererGl(canvas);
		} catch (error) {
			this._slideRenderer = new SlideRenderer2d(canvas);
		}

		return canvas;
	}

	exitSlideshowWithWarning(): boolean {
		// TODO 2D version for disabled webGL
		if (this._slideRenderer._context.is2dGl()) return false;
		new SlideShow.StaticTextRenderer(this._slideRenderer._context).display(
			_('Click to exit presentation...'),
		);
		return true;
	}
	private _createProgressBar(parent: Element): HTMLDivElement {
		const progressContainer = window.L.DomUtil.create(
			'div',
			'slideshow-progress-container',
			parent,
		);

		this._configureProgressBarStyles(progressContainer);
		this._initializeProgressBarWidget(progressContainer);
		return progressContainer;
	}

	private _configureProgressBarStyles(container: HTMLDivElement): void {
		container.style.position = 'absolute';
		container.style.bottom = '0';
		container.style.left = '0';
		container.style.width = '100%';
		container.style.zIndex = '1000000000000';
		container.style.display = 'none';
		container.style.height = '6px';
	}

	private _initializeProgressBarWidget(container: HTMLDivElement): void {
		const progressData = {
			id: 'slideshow-progress-bar',
			type: 'progressbar',
			value: 0,
			maxValue: 100,
			infinite: true,
		};

		const builderOptions = {
			options: {
				cssClass: 'slideshow-progress',
			},
		};

		JSDialog.progressbar(container, progressData, builderOptions);
	}

	private _createSlideNav(
		parent: Element,
		showSwitchMonitors: boolean,
	): HTMLDivElement {
		const slideNavContainer = window.L.DomUtil.create(
			'div',
			'slideshow-nav-container',
			parent,
		);
		slideNavContainer.tabIndex = -1;
		this._configureSlideNavStyles(slideNavContainer);
		this._initializeSlideNavWidget(slideNavContainer, showSwitchMonitors);
		return slideNavContainer;
	}

	private _configureSlideNavStyles(container: HTMLDivElement): void {
		container.style.backgroundColor = 'rgba(0, 0, 0, 0.25)';
		container.style.position = 'absolute';
		container.style.bottom = '8px';
		container.style.left = '8px';
		container.style.zIndex = '1000000000000';
		container.style.display = 'flex';
		container.style.padding = '2px';
		container.style.borderRadius = '25px';
		container.style.left = '50%';
		container.style.transform = 'translateX(-50%)';
	}

	private _onA11yString(target: any) {
		if (!target) {
			return;
		}

		this._slideShowHandler.addA11yString(target.getAttribute('aria-label'));
	}

	private _onPrevNextSlide = (e: Event) => {
		const currentSlide = this._slideShowNavigator.currentSlideIndex;
		const isFollowing = this.isFollowing();
		if ((e.target as any).id === 'previous') {
			if (this._canGoPrev(currentSlide)) {
				this._onPrevSlide(e);
				if (isFollowing) this.setFollowing(false);
			}
		} else if ((e.target as any).id === 'next') {
			if (this._canGoNext(currentSlide)) {
				this._onNextSlide(e);
				if (isFollowing) this.setFollowing(false);
			}
		}
	};

	private _onPrevSlide = (e: Event) => {
		e.stopPropagation();
		this._slideShowNavigator.rewindEffect();
	};

	private _onNextSlide = (e: Event) => {
		e.stopPropagation();
		if (this._navigateSkipTransition) this._slideShowNavigator.skipEffect();
		else this._slideShowNavigator.dispatchEffect();
	};

	private _onQuit = (e: Event) => {
		e.stopPropagation();
		this.endPresentation(true);
	};

	_hideSlideControls() {
		if (!this._slideNavContainer) return;
		this._slideNavContainer.style.visibility = 'hidden';
		this._slideNavContainer.style.opacity = '0';
		this._slideNavContainer.style.transition =
			'visibility 0s 0.5s, opacity 0.5s ease-in-out';
	}

	_showSlideControls() {
		if (!this._slideNavContainer) return;

		this._slideNavContainer.style.visibility = 'visible';
		this._slideNavContainer.style.opacity = '1';
		this._slideNavContainer.style.transition = 'opacity 1s linear';

		clearTimeout(this._slideControlsTimer);
		this._slideControlsTimer = setTimeout(
			this._hideSlideControls.bind(this),
			3000,
		);
	}

	private _setButtonState(
		button: HTMLImageElement,
		disabled: boolean,
		tooltip: string,
	) {
		if (!button) return;
		if (disabled) {
			button.style.filter = 'brightness(0.5)';
			button.style.cursor = 'default';
			button.setAttribute('aria-disabled', 'true');
		} else {
			button.style.filter = '';
			button.style.cursor = 'pointer';
			button.setAttribute('aria-disabled', 'false');
		}
		button.setAttribute('aria-label', tooltip);
		button.setAttribute('data-cooltip', tooltip);
	}

	private _canGoPrev(currentSlide: number): boolean {
		if (this.isFollower()) {
			return currentSlide > 0;
		}
		return true;
	}

	private _canGoNext(currentSlide: number): boolean {
		if (this.isFollower()) {
			const leaderSlide = this._slideShowNavigator.getLeaderSlide();
			return leaderSlide !== -1 && currentSlide < leaderSlide;
		}

		// In normal mode, we can go next if there are more slides
		return true;
	}

	private _updatePrevButtonState(currentSlide: number) {
		const enabled = this._canGoPrev(currentSlide);
		const tooltip = enabled ? _('Previous') : _('You are on the first slide');
		this._setButtonState(this._prevButton, !enabled, tooltip);
	}

	private _updateNextButtonState(currentSlide: number) {
		const enabled = this._canGoNext(currentSlide);
		let tooltip = _('Next');
		if (!enabled && this.isFollower()) {
			tooltip = _('Waiting for presenter to advance');
		}
		this._setButtonState(this._nextButton, !enabled, tooltip);
	}

	updateControls() {
		if (!this._prevButton || !this._nextButton || !this._slideShowNavigator)
			return;

		const currentSlide = this._slideShowNavigator.currentSlideIndex ?? 0;

		this._updatePrevButtonState(currentSlide);
		this._updateNextButtonState(currentSlide);
	}

	private _initializeSlideNavWidget(
		container: HTMLDivElement,
		showSwitchMonitors: boolean,
	): void {
		const tooltipTarget = this._slideTooltip || this._map;

		const closeImg = window.L.DomUtil.create('img', 'left-img', container);
		const setImgSize = (img: HTMLImageElement) => {
			img.style.width = '48px';
			img.style.height = '48px';
			img.style.flex = '1 1 25%';
			img.style.maxWidth = '100%';
			img.style.borderRadius = '100%';
		};
		closeImg.id = 'endshow';
		const slideshowCloseText = _('End Show');
		app.LOUtil.setImage(closeImg, 'slideshow-exit.svg', this._map);
		closeImg.setAttribute('aria-label', slideshowCloseText);
		closeImg.setAttribute('data-cooltip', slideshowCloseText);
		setImgSize(closeImg);
		window.L.control.attachTooltipEventListener(closeImg, tooltipTarget);
		closeImg.addEventListener('click', this._onQuit);

		const leftImg = window.L.DomUtil.create('img', 'left-img', container);
		leftImg.id = 'previous';
		const slideshowPrevText = _('Previous');
		leftImg.setAttribute('aria-label', slideshowPrevText);
		leftImg.setAttribute('data-cooltip', slideshowPrevText);
		setImgSize(leftImg);
		this._prevButton = leftImg;
		window.L.control.attachTooltipEventListener(leftImg, tooltipTarget);
		app.LOUtil.setImage(leftImg, 'slideshow-slidePrevious.svg', this._map);
		leftImg.addEventListener('click', this._onPrevNextSlide);

		const rightImg = window.L.DomUtil.create('img', 'right-img', container);
		rightImg.id = 'next';
		const slideshowNextText = _('Next');
		this._nextButton = rightImg;
		window.L.control.attachTooltipEventListener(rightImg, tooltipTarget);
		rightImg.setAttribute('aria-label', slideshowNextText);
		rightImg.setAttribute('data-cooltip', slideshowNextText);
		setImgSize(rightImg);
		app.LOUtil.setImage(rightImg, 'slideshow-slideNext.svg', this._map);
		rightImg.addEventListener('click', this._onPrevNextSlide);

		const animationsImage = window.L.DomUtil.create(
			'img',
			'animations-img skipTransition-false',
			container,
		);
		animationsImage.id = 'disableanimation';
		const slideshowAnimIniText = _('Disable Animations');
		animationsImage.setAttribute('aria-label', slideshowAnimIniText);
		animationsImage.setAttribute('data-cooltip', slideshowAnimIniText);
		setImgSize(animationsImage);
		window.L.control.attachTooltipEventListener(animationsImage, tooltipTarget);
		app.LOUtil.setImage(animationsImage, 'slideshow-transition.svg', this._map);
		animationsImage.addEventListener(
			'click',
			function (this: SlideShowPresenter, e: Event) {
				this._onA11yString(e.target);
				this._navigateSkipTransition = !this._navigateSkipTransition;
				const slideshowAnimToggleText =
					this._navigateSkipTransition ?
						_('Enable Animations')
					:	_('Disable Animations');
				animationsImage.setAttribute('aria-label', slideshowAnimToggleText);
				animationsImage.setAttribute('data-cooltip', slideshowAnimToggleText);

				animationsImage.className =
					'animations-img skipTransition-' + this._navigateSkipTransition;
			}.bind(this),
		);

		if (showSwitchMonitors && window.mode.isCODesktop()) {
			const ExchangeImg = window.L.DomUtil.create(
				'img',
				'right-img',
				container,
			);
			ExchangeImg.id = 'exchange';
			const followText = _('Exchange');
			window.L.control.attachTooltipEventListener(ExchangeImg, tooltipTarget);
			ExchangeImg.setAttribute('aria-label', followText);
			ExchangeImg.setAttribute('data-cooltip', followText);
			app.LOUtil.setImage(
				ExchangeImg,
				'slideshow-switchMonitor.svg',
				this._map,
			);
			ExchangeImg.addEventListener('click', (e: Event) => {
				e.stopPropagation();
				this._onA11yString(e.target);
				window.postMobileMessage('EXCHANGEMONITORS');
			});
		}

		if (this.isFollower()) {
			const followImg = window.L.DomUtil.create('img', 'right-img', container);
			this._followBtn = followImg;
			followImg.id = 'follow';
			window.L.control.attachTooltipEventListener(followImg, tooltipTarget);
			this.setFollowing(this.isFollowing());
			setImgSize(followImg);
			app.LOUtil.setImage(
				followImg,
				'slideshow-followPresenter.svg',
				this._map,
			);
			followImg.addEventListener('click', (e: Event) => {
				e.stopPropagation();
				this._onA11yString(e.target);
				if (this.isFollowing()) {
					this.setFollowing(false);
				} else {
					this._slideShowNavigator.followLeaderSlide();
				}
			});
		}

		// Make sure slide controls don't disappear when mouse is over them
		container.addEventListener(
			'mouseenter',
			function (this: SlideShowPresenter) {
				clearTimeout(this._slideControlsTimer);
			}.bind(this),
		);
		container.addEventListener(
			'mouseleave',
			this._showSlideControls.bind(this),
		);
		container.addEventListener('click', (e: Event) => {
			const target = e.target as HTMLElement;
			if (target.getAttribute('aria-disabled') === 'true') return;
			this.setFollowing(false);
		});

		this.updateControls();
	}

	private startTimer(loopAndRepeatDuration: number) {
		app.console.debug('SlideShowPresenter.startTimer');
		const renderContext = this._slideRenderer._context;
		const onTimeoutHandler = this._slideShowNavigator.goToFirstSlide.bind(
			this._slideShowNavigator,
		);
		const PauseTimerType =
			renderContext instanceof RenderContextGl ? PauseTimerGl : PauseTimer2d;
		this._pauseTimer = new PauseTimerType(
			renderContext,
			loopAndRepeatDuration,
			onTimeoutHandler,
		);

		this._pauseTimer.startTimer();
	}

	// Keeps the first slide of a show back until the show is released. Only the first start
	// of a show is held. Returns whether it holds this one.
	holdStart(start: () => void): boolean {
		if (this._startWasHeld) return false;
		this._startWasHeld = true;
		this._heldStart = start;
		return true;
	}

	// Holds or releases the countdown that moves the show on to the next slide by itself.
	// A release also shows a first slide that was kept back.
	setAutomaticAdvancePaused(paused: boolean): void {
		const handler = this._slideShowHandler;
		if (!handler) return;
		// This change is not announced to a screen reader.
		if (handler.isAutomaticAdvancePaused() !== paused)
			handler.toggleAutomaticAdvancePause(false);
		if (paused || !this._heldStart) return;
		const start = this._heldStart;
		this._heldStart = null;
		start();
	}

	endPresentation(force: boolean) {
		app.console.debug('SlideShowPresenter.endPresentation');
		if (this._pauseTimer) this._pauseTimer.stopTimer();

		const settings = this._presentationInfo;
		if (!force && !settings.isEndless && this.exitSlideshowWithWarning()) {
			return;
		}

		this.sendSlideShowFollowMessage('endpresentation');
		this.checkDarkMode(false);
		this.setLeader(false);
		this.setFollowing(false);

		if (force || !settings.isEndless) {
			this._stopFullScreen();
			this._closeSlideShowWindow();
			if (
				window.detect(window.features.welcomeSlideshow) &&
				this._isWelcomePresentation
			) {
				this._isWelcomePresentation = false;
				app.dispatcher.dispatch('closeapp');
			}
		} else {
			this.startTimer(settings.loopAndRepeatDuration);
		}
	}

	public handleSlideShowProgressBar(event: { isVisible: boolean }): void {
		try {
			if (!this._progressBarContainer) return;
			this._progressBarContainer.style.display =
				event?.isVisible ? 'block' : 'none';
		} catch (error) {
			app.console.error('Not able to Slideshow progress bar', error);
		}
	}

	private startLoader(): void {
		try {
			this._canvasLoader = new CanvasLoaderGl(this._slideRenderer._context);
		} catch (error) {
			this._canvasLoader = new CanvasLoader2d(this._slideRenderer._context);
		}

		this._canvasLoader.startLoader();
		this._startingPresentation = false;
	}

	public stopLoader(): void {
		if (!this._canvasLoader) return;

		this._canvasLoader.stopLoader();
		this._canvasLoader = null;
	}

	_generateSlideWindowHtml() {
		return `
			<!DOCTYPE html>
			<html lang="en">
			<head>
				<meta charset="UTF-8">
				<meta name="viewport" content="width=device-width, initial-scale=1">
				<link rel="stylesheet" href="progressbar.css" />
			</head>
			<body>
				<div id="root-in-window"></div>
			</body>
			</html>
			`;
	}

	private presentingInAnotherWindowLabel(): string {
		return _('Presenting in another window');
	}

	_closeSlideShowWindow() {
		const proxy = this._slideShowWindowProxy;
		if (!proxy) return;
		const isSeparateWindow = this._slideShowInSeparateWindow;
		// Take ownership of the window now so that a second close, such as the
		// shell closing the other window at the same moment, returns here instead
		// of running the cleanup again.
		this._slideShowWindowProxy = null;
		this._disposeSlideTooltip();
		setTimeout(
			function () {
				// The shell may have closed the window already; if so, only the
				// cleanup below still needs to run, so the present in console
				// control gets re-enabled either way.
				if (isSeparateWindow) {
					const win = proxy as Window;
					if (win && !win.closed) win.close();
				} else {
					const frame = proxy as HTMLIFrameElement;
					if (frame && frame.isConnected)
						frame.parentElement.removeChild(frame);
				}
				this._map.fire('presentinwindowclose');
				// enable present in console on closeSlideShowWindow
				this._enablePresenterConsole(false);
				this._map.uiManager.closeSnackbarWithLabel(
					this.presentingInAnotherWindowLabel(),
				);
				this._map.focus();
			}.bind(this),
			this._enableA11y ? 500 : 0,
		);
	}

	// Styled from code, as in PresenterConsole: the slide show document does not
	// load tooltip.css, and the Content-Security-Policy blocks inline <style>.
	private _createSlideTooltip(doc: Document): void {
		this._disposeSlideTooltip();

		const container = doc.createElement('div');
		Object.assign(container.style, {
			position: 'absolute',
			visibility: 'hidden',
			pointerEvents: 'none',
			zIndex: '2147483647',
			padding: '7px 9px',
			borderRadius: '6px',
			backgroundColor: '#262626',
			color: '#e8e8e8',
			boxShadow: 'rgba(77, 77, 77, 0.5) 0px 0px 4px 0px',
			font: '14px sans-serif',
			whiteSpace: 'nowrap',
		});
		// In the body, so the slide show container cannot clip it.
		doc.body.appendChild(container);
		this._slideTooltipContainer = container;

		this._slideTooltip = window.L.control.tooltip({
			window: doc.defaultView,
			container: container,
			// One press of Escape must still end the show.
			passEscape: true,
		});
	}

	private _disposeSlideTooltip(): void {
		// Also drops a tooltip that is still waiting to be shown.
		this._slideTooltip?.disable();
		this._slideTooltip = null;
		this._slideTooltipContainer?.remove();
		this._slideTooltipContainer = null;
	}

	_doFallbackPresentation() {
		this._stopFullScreen();
		this._doInWindowPresentation(false);
	}

	_getProxyDocumentNode() {
		if (this._slideShowInSeparateWindow)
			return (this._slideShowWindowProxy as Window).document;
		return (this._slideShowWindowProxy as HTMLIFrameElement).contentWindow
			.document;
	}

	// The Qt and macOS shells play the slideshow in their own window, leaving
	// the document window in place. The Windows shell takes the document window
	// full screen instead.
	_shellOpensSlideshowWindow(): boolean {
		return !!(window.ThisIsTheQtApp || window.ThisIsTheMacOSApp);
	}

	_isConsoleFullScreen(): boolean {
		return (
			!!this._map.presenterConsole?._active &&
			!this._map.presenterConsole._inDocumentWindow
		);
	}

	_doInWindowPresentation(showSwitchMonitors: boolean) {
		// Only the separate full-screen window shows this title, the windowed iframe does not.
		const popupTitle = _('Slide Show') + ': ' + document.title;
		const htmlContent = this._generateSlideWindowHtml();

		// On the Qt and macOS shells a full screen show or a presenter-console
		// show opens its own window with window.origOpen. "Present in Window",
		// with or without the console, and the web build keep the in-page iframe.
		const separateWindowOpen =
			(showSwitchMonitors || this._isConsoleFullScreen()) &&
			this._shellOpensSlideshowWindow() &&
			window.origOpen;
		this._slideShowInSeparateWindow = !!separateWindowOpen;

		if (separateWindowOpen) {
			// The fragment names the window's role to the shell. Read in
			// qt/WebView.cpp claimChildWindow and macos ViewController.swift
			// webView(_:createWebViewWith:). Keep these in sync.
			this._slideShowWindowProxy = separateWindowOpen(
				'about:blank#coda-presentation',
				'_blank',
				'toolbar=0,scrollbars=0,location=0,statusbar=0,menubar=0,resizable=1,popup=true',
			);
		} else {
			this._slideShowWindowProxy = window.L.DomUtil.createWithId(
				'iframe',
				'slideshow-cypress-iframe',
				document.body,
			);
		}

		if (!this._slideShowWindowProxy) {
			this._notifyBlockedPresenting();
			return;
		}

		this._getProxyDocumentNode().open();
		// eslint-disable-next-line no-restricted-syntax -- fixed markup
		this._getProxyDocumentNode().write(htmlContent);
		this._getProxyDocumentNode().close();
		this._getProxyDocumentNode().title = popupTitle;

		this._slideShowWindowProxy.focus();

		// set body styles
		this._getProxyDocumentNode().body.style.margin = '0';
		this._getProxyDocumentNode().body.style.padding = '0';
		this._getProxyDocumentNode().body.style.height = '100%';
		this._getProxyDocumentNode().body.style.overflow = 'hidden';

		this._createSlideTooltip(this._getProxyDocumentNode());

		const body = this._getProxyDocumentNode().querySelector('#root-in-window');
		this._presenterContainer = this._createPresenterHTML(
			body,
			window.screen.width,
			window.screen.height,
			showSwitchMonitors,
		);

		window.addEventListener('resize', this.onSlideWindowResize);
		if (this._slideShowInSeparateWindow) {
			// The shell takes this window full screen after it opens, which
			// resizes the window itself rather than the document window, so
			// re-fit the slide when that resize arrives.
			(this._slideShowWindowProxy as Window).addEventListener(
				'resize',
				this.onSlideWindowResize,
			);
		}
		this._getProxyDocumentNode().addEventListener(
			'keydown',
			this._onKeyDownHandler,
		);
		// Also listen on the top window, so keys still reach the slideshow when
		// focus is outside its iframe.
		window.addEventListener('keydown', this._onKeyDownHandler, true);
		this._slideShowWindowProxy.addEventListener(
			'unload',
			window.L.bind(this._closeSlideShowWindow, this),
		);
		const slideShowWindow = this._slideShowWindowProxy;
		if (this._slideShowInSeparateWindow && !this.isFollowing()) {
			this._map.uiManager.showSnackbar(
				this.presentingInAnotherWindowLabel(),
				_('Close Presentation'),
				window.L.bind(this._closeSlideShowWindow, this),
				-1,
				false,
				true,
			);
		}

		const isSeparateWindow = this._slideShowInSeparateWindow;
		this._windowCloseInterval = app.timerRegistry.setInterval(
			'slideshowwindowclose',
			function () {
				const closed =
					isSeparateWindow ?
						(slideShowWindow as Window).closed
					:	!(slideShowWindow as HTMLIFrameElement).isConnected;
				if (closed) this.slideshowWindowCleanUp();
			}.bind(this),
			500,
		);

		window.addEventListener(
			'beforeunload',
			this.slideshowWindowCleanUp.bind(this),
		);
		document.body.classList.add('slideshow-presenting-in-window');
		this._slideShowCanvas.focus();
	}

	slideshowWindowCleanUp = () => {
		this._disposeSlideTooltip();
		app.timerRegistry.clearInterval(this._windowCloseInterval);
		this._reportAndroidSlideShow(false);
		this._slideShowNavigator.quit();
		this._map.uiManager.closeSnackbarWithLabel(
			this.presentingInAnotherWindowLabel(),
		);
		this._slideShowCanvas = null;
		this.schedulePresentingSnackbarUpdate();
		if (this._presenterContainer) {
			this._presenterContainer = null;
			// Only the Windows shell took the document window full screen and
			// needs to be told to restore it.
			if (window.mode.isCODesktop() && !this._shellOpensSlideshowWindow()) {
				app.socket.sendMessage('FULLSCREENPRESENTATION false');
			}
		}
		if (this._slideShowInSeparateWindow && this._slideShowWindowProxy) {
			(this._slideShowWindowProxy as Window).removeEventListener(
				'resize',
				this.onSlideWindowResize,
			);
		}
		this._slideShowWindowProxy = null;
		this._slideShowInSeparateWindow = false;
		document.body.classList.remove('slideshow-presenting-in-window');
		window.removeEventListener('resize', this.onSlideWindowResize);
		window.removeEventListener('beforeunload', this.slideshowWindowCleanUp);
	};

	_onImpressModeChangedImpl(e: any, inWindow: boolean) {
		if (this._onImpressModeChanged && e.mode === 0) {
			this._map.off('impressmodechanged', this._onImpressModeChanged, this);
			this._onImpressModeChanged = null;
			const startSlide = {
				startSlideNumber: this._startSlide,
			};
			const startSlideshow = inWindow ? this._onStartInWindow : this._onStart;
			setTimeout(startSlideshow.bind(this, startSlide), 500);
		}
	}

	/// returns true on success
	_onPrepareScreen(inWindow: boolean) {
		if (this._checkPresentationDisabled()) {
			this._notifyPresentationDisabled();
			return false;
		}

		if (this._checkAlreadyPresenting()) {
			if (!this._presentToAllInProgress) this._notifyAlreadyPresenting();
			return false;
		}

		if (app.impress.notesMode) {
			app.console.debug(
				'SlideShowPresenter._onPrepareScreen: notes mode is enabled, exiting',
			);
			// exit notes view mode and wait for status update notification
			// so we're sure that impress mode is changed
			// finally skip next partsupdate event,
			// since it's only due to the mode change
			this._skipNextSlideShowInfoChangedMsg = true;
			this._onImpressModeChanged = function (e: any) {
				this._onImpressModeChangedImpl(e, inWindow);
			};
			this._map.on('impressmodechanged', this._onImpressModeChanged, this);
			app.map.sendUnoCommand('.uno:NormalMultiPaneGUI');
			return false;
		}

		if (app.impress.areAllSlidesHidden()) {
			this._notifyAllSlidesHidden();
			return false;
		}

		// if we're playing a video, it'll continue *under* the presentation if we aren't careful
		// that's not a problem for visuals, but the audio of the video will also play
		// we don't currently need to do this for <audio> elements, since as we just use <video> tags for that anyway
		const videos = document.getElementsByTagName('video');
		for (const video of Array.from(videos)) {
			video.pause();
		}

		if (!this._map['wopi'].DownloadAsPostMessage) {
			if (inWindow) {
				// inWindow is also true when a console show plays full screen.
				if (
					window.mode.isCODesktop() &&
					!this._shellOpensSlideshowWindow() &&
					this._isConsoleFullScreen()
				)
					app.socket.sendMessage('FULLSCREENPRESENTATION true');
				this._doInWindowPresentation(false);
				return true;
			}

			if (window.mode.isCODesktop()) {
				// Only the Windows shell takes the document window full screen.
				// The Qt and macOS shells open their own window instead.
				if (!this._shellOpensSlideshowWindow())
					app.socket.sendMessage('FULLSCREENPRESENTATION true');
				this._doInWindowPresentation(true);
				return true;
			}

			// fullscreen
			const width = window.screen.width;
			const height = window.screen.height;
			this._presenterContainer = this._createPresenterHTML(
				this._map._container,
				width,
				height,
				true,
			);

			if (this._presenterContainer.requestFullscreen) {
				this._presenterContainer
					.requestFullscreen()
					.then(() => {
						// success
					})
					.catch(() => {
						this._doFallbackPresentation();
					});
				return true;
			}
		}

		this._doFallbackPresentation();
		return true;
	}

	onSlideWindowResize = () => {
		this.centerCanvas();
	};

	_checkAlreadyPresenting() {
		if (this._slideShowCanvas) return true;
		return false;
	}

	_notifyAllSlidesHidden() {
		this._map.uiManager.showInfoModal(
			'allslidehidden-modal',
			_('Empty Slide Show'),
			_('All slides are hidden.'),
			'',
			_('OK'),
			() => {
				/*do nothing*/
			},
			false,
			'allslidehidden-modal-response',
		);
	}

	_notifyAlreadyPresenting() {
		this._map.uiManager.showInfoModal(
			'already-presenting-modal',
			_('Already presenting'),
			_('You are already presenting this document'),
			'',
			_('OK'),
			null,
			false,
		);
	}

	_notifyBlockedPresenting() {
		this._enablePresenterConsole(false);
		this._map.uiManager.showInfoModal(
			'popup-blocked-modal',
			_('Windowed Presentation Blocked'),
			_(
				'Presentation was blocked. Please allow pop-ups in your browser. This lets slide shows to be displayed in separated windows, allowing for easy screen sharing.',
			),
			'',
			_('OK'),
			null,
			false,
		);
	}

	_enablePresenterConsole(disabled: boolean) {
		// The state handler records whatever each update carries, so send the
		// checked state and not only the disabled flag.
		this._map.fire('commandstatechanged', {
			commandName: 'presenterconsole',
			disabled: disabled,
			state: app.map.uiManager.shouldShowPresenterConsole() ? 'true' : 'false',
		});
	}

	_checkPresentationDisabled() {
		return this._map['wopi'].DisablePresentation;
	}

	_notifyPresentationDisabled() {
		this._map.uiManager.showInfoModal(
			'presentation-disabled-modal',
			_('Presentation disabled'),
			_('Presentation mode has been disabled for this document'),
			'',
			_('OK'),
			null,
			false,
		);
	}

	// We want to present the slides in default (light) mode. The switch is for
	// the duration of the show only, so it must not be saved as the user's
	// preference nor change the theme of the other open windows - pass persist
	// false. The saved preference is restored when the show ends.
	private checkDarkMode(starting: boolean) {
		if (starting) {
			const isDarkMode = window.prefs.getBoolean('darkTheme');
			if (isDarkMode) {
				this._wasInDarkMode = true;
				app.map.uiManager.applyDarkMode(false, false);
			}
		} else if (this._wasInDarkMode) {
			app.map.uiManager.applyDarkMode(true, false);
			this._wasInDarkMode = false;
		}
	}

	/// called when user triggers the presentation using UI
	_onStart(that: any) {
		this._startSlide = that?.startSlideNumber ?? 0;
		if (!this._onPrepareScreen(false))
			// opens full screen, has to be on user interaction
			return;

		this.sendSlideShowFollowMessage('newfollowmepresentation');
		this.checkDarkMode(true);

		// disable slide sorter or it will receive key events
		this._map._docLayer._preview.partsFocused = false;
		this._startingPresentation = true;
		app.socket.sendMessage('getpresentationinfo');
	}

	/// called when user triggers the in-window presentation using UI
	_onStartInWindow(that: any) {
		this._isWelcomePresentation = that?.isWelcomePresentation ?? false;
		this.sendSlideShowFollowMessage('newfollowmepresentation');
		this._startSlide = that?.startSlideNumber ?? 0;
		this._startEffect = that?.startEffectNumber;
		if (!this._onPrepareScreen(true))
			// opens full screen, has to be on user interaction
			return;

		this.checkDarkMode(true);

		// disable present in console onStartInWindow
		this._enablePresenterConsole(true);
		this._startingPresentation = true;
		app.socket.sendMessage('getpresentationinfo');
		// Attach the keydown event listener for present in window
		window.addEventListener('keydown', this._onKeyDownHandler, true);
	}

	/// called as a response on getpresentationinfo
	onSlideShowInfo(data: PresentationInfo) {
		app.console.debug('SlideShow: received information about presentation');

		this._presentationInfo = data;

		const numberOfSlides = this._getSlidesCount();
		if (numberOfSlides === 0) return;

		if (!this.getCanvas()) {
			app.console.debug('onSlideShowInfo: no canvas available');
			return;
		}

		let skipTransition = false;

		if (!this._slideCompositor) {
			// A vector-rendered document draws the slides from the primitive
			// cache instead of the server-rendered bitmap layers. The compositor
			// comes first: the animation trees of the presentation ask it for
			// their animated elements.
			this._slideCompositor =
				RenderManager.drawsSlidesFromVectors() ?
					new SlideShow.VectorCompositor(this)
				:	new SlideShow.LayersCompositor(this);
		}

		if (!this._metaPresentation) {
			this._metaPresentation = new MetaPresentation(
				data,
				this._slideShowHandler,
				this._slideShowNavigator,
			);
			this._slideShowHandler.setMetaPresentation(this._metaPresentation);
			this._slideShowNavigator.setMetaPresentation(this._metaPresentation);
		} else if (this._canvasLoader) {
			// The loader is on the canvas while the first slide of this show is
			// being fetched. Take the newer info, and let the fetch that is
			// already running bring the slide. This answers a refresh that was
			// asked for in the meantime as well.
			this._metaPresentation.update(data);
			this._presentationInfoChanged = false;
			this._updateAnimatedElementsCanvasSize(
				this._slideCompositor.getCanvasSize(),
			);
			return;
		} else {
			// don't allow user interaction
			this._slideShowNavigator.disable();
			const currentSlideHash = this._metaPresentation.getCurrentSlideHash();
			if (this._presentationInfoChanged || currentSlideHash) {
				// presentation is changed and presentation info has been updated
				this._presentationInfoChanged = false;
				// clean
				if (currentSlideHash)
					this._slideCompositor.pauseVideos(currentSlideHash);
				this._slideShowHandler.skipAllEffects();
				this._slideShowHandler.cleanLeavingSlideStatus(
					this._slideShowNavigator.currentSlideIndex,
					true,
				);

				this._metaPresentation.update(data);
				// try to restore previously displayed slide
				const slideInfo = this._metaPresentation.getSlideInfo(currentSlideHash);
				this._startSlide = slideInfo ? slideInfo.indexInSlideShow : 0;
				skipTransition = true;
			} else {
				// slideshow has been started again
				this._metaPresentation.update(data);
			}
		}

		this._slideCompositor.setMetaPresentation(this._metaPresentation);
		this._slideCompositor.onUpdatePresentationInfo();
		const canvasSize = this._slideCompositor.getCanvasSize();
		this._slideShowCanvas.width = canvasSize[0];
		this._slideShowCanvas.height = canvasSize[1];
		this.centerCanvas();

		this._updateAnimatedElementsCanvasSize(canvasSize);

		this.startLoader();

		// allow user interaction
		this._slideShowNavigator.enable();

		this._slideShowNavigator.startPresentation(
			this._startSlide,
			skipTransition,
			this._startEffect,
		);
	}

	/// The animated elements draw at the canvas size, so every new set of meta
	/// slides is given it.
	private _updateAnimatedElementsCanvasSize(canvasSize: [number, number]) {
		this._metaPresentation.getMetaSlides().forEach((metaSlide) => {
			if (metaSlide.animationsHandler) {
				const animElemMap = metaSlide.animationsHandler.getAnimatedElementMap();
				animElemMap.forEach((animatedElement) => {
					animatedElement.updateCanvasSize(canvasSize);
				});
			}
		});
	}

	onSlideShowInfoChanged() {
		if (this._presentationInfoChanged) return;
		if (this._skipNextSlideShowInfoChangedMsg) {
			this._skipNextSlideShowInfoChangedMsg = false;
			return;
		}

		this._presentationInfoChanged = true;
		app.socket.sendMessage('getpresentationinfo');
	}

	isLeader(): boolean {
		return this._isLeader;
	}

	setLeader(leader: boolean): void {
		this._isLeader = leader;
	}

	setFollower(follower: boolean): void {
		this._isFollower = follower;
	}

	isFollower(): boolean {
		return this._isFollower;
	}

	setFollowing(follow: boolean): void {
		this._isFollowing = follow;
		if (this._followBtn) {
			if (follow) {
				this._followBtn.classList.add('following');
				const stopFollowText = _('Stop Following');
				this._followBtn.setAttribute('aria-label', stopFollowText);
				this._followBtn.setAttribute('data-cooltip', stopFollowText);
			} else {
				this._followBtn.classList.remove('following');
				const followText = _('Follow Presenter');
				this._followBtn.setAttribute('aria-label', followText);
				this._followBtn.setAttribute('data-cooltip', followText);
			}
		}
		this.updateControls();
	}

	isFollowing(): boolean {
		return this._isFollowing;
	}

	sendSlideShowFollowMessage(msg: string): void {
		if (this.isLeader()) app.socket.sendMessage('slideshowfollow ' + msg);
	}
}

SlideShow.SlideShowPresenter = SlideShowPresenter;
