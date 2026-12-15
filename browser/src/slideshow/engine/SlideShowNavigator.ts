// @ts-strict-ignore
/* -*- tab-width: 4 -*- */

/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

class SlideShowNavigator {
	private theMetaPres: MetaPresentation = null;
	private slideShowHandler: SlideShowHandler;
	private presenter: SlideShowPresenter;
	private keyHandlerMap: Record<string, () => void>;
	private altKeyHandlerMap: Record<string, () => void>;
	private swipeHandlerMap: Record<string, () => void>;
	private _canvasClickHandler: MouseClickHandler;
	private currentSlide: number;
	private prevSlide: number;
	private isEnabled: boolean;
	private isRewindingToPrevSlide: boolean;
	private currentLeaderSlide: number = -1;
	private currentLeaderEffect: number = 0;
	private isSlideLoading: boolean = false;
	private isEffectPending: boolean = false;
	private soundPlayer: HTMLAudioElement = null;
	private transitionSound = new TransitionSound();
	// Covers the slide while the screen is blanked with B or W.
	private blankScreenOverlay: HTMLDivElement = null;
	private pausedForBlankScreen: boolean = false;

	constructor(slideShowHandler: SlideShowHandler) {
		this.slideShowHandler = slideShowHandler;
		this.currentSlide = undefined;
		this.prevSlide = undefined;
		this.isRewindingToPrevSlide = false;
		this.initKeyMap();
		this.addHandlers();
	}

	private initKeyMap() {
		this.keyHandlerMap = {
			ArrowLeft: this.rewindEffect.bind(this),
			ArrowRight: this.dispatchEffect.bind(this),
			ArrowUp: this.rewindEffect.bind(this),
			ArrowDown: this.dispatchEffect.bind(this),
			PageUp: this.rewindEffect.bind(this),
			PageDown: this.dispatchEffect.bind(this),
			Home: this.goToFirstSlide.bind(this),
			End: this.goToLastSlide.bind(this),
			Space: this.dispatchEffect.bind(this),
			Backspace: this.rewindEffect.bind(this),
			Escape: this.quit.bind(this),
			KeyP: this.slideShowHandler.toggleAutomaticAdvancePause.bind(
				this.slideShowHandler,
			),
			Pause: this.slideShowHandler.toggleAutomaticAdvancePause.bind(
				this.slideShowHandler,
			),
			KeyB: this.blankScreen.bind(this, 'black'),
			KeyW: this.blankScreen.bind(this, 'white'),
		};
		// With Alt held, PageDown and PageUp change the slide in one press.
		this.altKeyHandlerMap = {
			PageDown: this.goToNextSlide.bind(this),
			PageUp: this.goToPreviousSlide.bind(this),
		};
		this.swipeHandlerMap = {
			[Hammer.DIRECTION_RIGHT]: this.rewindEffect.bind(this),
			[Hammer.DIRECTION_LEFT]: this.dispatchEffect.bind(this),
			[Hammer.DIRECTION_UP]: this.quit.bind(this),
			[Hammer.DIRECTION_DOWN]: this.quit.bind(this),
		};
	}

	private addHandlers() {
		this._canvasClickHandler = {
			handleClick: this.clickHandler.bind(this),
		};
	}

	private removeHandlers() {
		this._canvasClickHandler.handleClick = null;
	}

	public setMetaPresentation(metaPres: MetaPresentation) {
		this.theMetaPres = metaPres;
	}

	public get currentSlideIndex(): number {
		return this.currentSlide;
	}

	public get canvasClickHandler(): MouseClickHandler {
		return this._canvasClickHandler;
	}

	dispatchEffect(userInitiated: boolean = true) {
		if (userInitiated && !this.canUserAdvanceEffect()) return;
		// Follower: drop dispatcheffect messages that arrive while a
		// slide is loading. The leader's subsequent displayslide /
		// effect messages are authoritative, and the fetchAndRun
		// callback's follower catch-up reconciles state after load.
		if (!userInitiated && this.isSlideLoading) return;
		// Leader: set isEffectPending so the fetchAndRun callback
		// replays the press as switchSlide(+1) after the load.
		// The replay itself starts a new load; presses that arrive
		// during that next load are absorbed by its own callback, so
		// rapid-click-through can still chain multiple advances across
		// successive loads.
		if (this.isSlideLoading) {
			this.isEffectPending = true;
			this.presenter.sendSlideShowFollowMessage('dispatcheffect');
			return;
		}
		this.presenter.sendSlideShowFollowMessage('dispatcheffect');
		NAVDBG.print(
			'SlideShowNavigator.dispatchEffect: current index: ' + this.currentSlide,
		);

		// A press ends the transition or the effects that are playing, and starts the next
		// effect when nothing plays. Every press is one step, so a held key ends one effect per
		// repeat and the slide after the last effect comes with its transition.
		const bRet = this.slideShowHandler.nextEffect();
		if (!bRet) {
			this.switchSlide(1, false);
		}
	}

	skipEffect() {
		if (!this.canUserAdvanceEffect()) return;
		NAVDBG.print(
			'SlideShowNavigator.skipEffect: current index: ' + this.currentSlide,
		);
		const bRet = this.slideShowHandler.skipPlayingOrNextEffect();
		if (!bRet) {
			if (
				this.presenter.isFollower() &&
				this.currentSlide >= this.getLeaderSlide()
			)
				return;
			this.switchSlide(1, true);
		}
	}

	skipAllEffects() {
		if (!this.canUserAdvanceEffect()) return;
		NAVDBG.print(
			'SlideShowNavigator.skipAllEffects: current index: ' + this.currentSlide,
		);
		if (this.presenter.isFollower()) {
			// skip only up to leader's current effect
			const nToSkip =
				this.currentLeaderEffect - this.slideShowHandler.getCurrentEffect();
			if (nToSkip > 0) this.slideShowHandler.skipNEffects(nToSkip);
			if (this.currentSlide < this.getLeaderSlide()) this.switchSlide(1, true);
			return;
		}
		const bRet = this.slideShowHandler.skipAllEffects();
		if (!bRet) {
			this.switchSlide(1, true);
		}
	}

	// Go to the next slide at once, with its transition. The effects that are playing and the ones
	// still waiting on the current slide are dropped.
	goToNextSlide() {
		if (!this.canUserAdvanceEffect()) return;
		NAVDBG.print(
			'SlideShowNavigator.goToNextSlide: current index: ' + this.currentSlide,
		);
		// A follower goes only as far as the leader.
		if (this.presenter.isFollower()) {
			this.skipAllEffects();
			return;
		}
		// The slide index moves when the slide being fetched is shown. A press while it loads is
		// replayed as a step to the slide after it.
		if (this.isSlideLoading) {
			this.isEffectPending = true;
			return;
		}
		this.switchSlide(1, false);
	}

	// Go to the previous slide at once, without its transition. It starts before its first effect.
	goToPreviousSlide() {
		NAVDBG.print(
			'SlideShowNavigator.goToPreviousSlide: current index: ' +
				this.currentSlide,
		);
		if (this.backToLastSlide()) return;
		if (this.isSlideLoading || !this.currentSlide) return;
		this.switchSlide(-1, true);
	}

	rewindEffect() {
		this.presenter.sendSlideShowFollowMessage('rewindeffect');
		NAVDBG.print(
			'SlideShowNavigator.rewindEffect: current index: ' + this.currentSlide,
		);
		if (this.backToLastSlide()) return;
		this.slideShowHandler.rewindEffect();
	}

	rewindAllEffects() {
		NAVDBG.print(
			'SlideShowNavigator.rewindAllEffects: current index: ' +
				this.currentSlide,
		);
		if (this.backToLastSlide()) return;
		this.slideShowHandler.rewindAllEffects();
	}

	canUserAdvanceEffect(): boolean {
		if (!this.presenter.isFollower()) return true;
		return (
			this.currentSlide < this.getLeaderSlide() ||
			this.slideShowHandler.getCurrentEffect() < this.currentLeaderEffect
		);
	}

	goToFirstSlide() {
		NAVDBG.print(
			'SlideShowNavigator.goToFirstSlide: current index: ' + this.currentSlide,
		);
		this.startPresentation(0, false);
	}

	goToLastSlide() {
		NAVDBG.print(
			'SlideShowNavigator.goToLastSlide: current index: ' + this.currentSlide,
		);
		const lastSlide =
			this.presenter.isFollower() ?
				this.getLeaderSlide()
			:	this.theMetaPres.numberOfSlides - 1;
		if (lastSlide < 0) return;
		this.displaySlide(lastSlide, true);
	}

	goToSlideAtBookmark(targetSlide: string) {
		NAVDBG.print(
			'SlideShowNavigator.goToSlideAtBookmark: ' +
				targetSlide +
				' current index: ' +
				this.currentSlide,
		);
		if (!targetSlide) return;
		for (let i = 0; i < this.theMetaPres.numberOfSlides; i++) {
			if (this.theMetaPres.getSlideHash(i) === targetSlide) {
				this.displaySlide(i, true);
				break;
			}
		}
	}

	private openExternalLink(url?: string, fromPresenterConsole = false) {
		if (!url) return;
		const map = this.presenter._map;

		const presenterConsole = map.presenterConsole;
		if (fromPresenterConsole && presenterConsole && presenterConsole._active) {
			presenterConsole.showExternalLinkDialog(url);
			return;
		}

		map.fire('warn', { url: url, map: map, cmd: 'openlink' });
	}

	private backToLastSlide(): boolean {
		if (this.currentSlide >= this.theMetaPres.numberOfSlides) {
			this.goToLastSlide();
			return true;
		}
		return false;
	}

	quit() {
		NAVDBG.print(
			'SlideShowNavigator.quit: current index: ' + this.currentSlide,
		);

		this.endBlankScreen();
		this.slideShowHandler.exitSlideShow();
		this.endPresentation(true);
		this.currentSlide = undefined;
		this.prevSlide = undefined;
		this.removeHandlers();
	}

	private playSound(url: string) {
		this.stopSound();
		if (!url) return;
		this.soundPlayer = new Audio(url);
		this.soundPlayer.play().catch((error) => {
			NAVDBG.print('SlideShowNavigator.playSound: ' + error);
		});
	}

	private stopSound() {
		if (!this.soundPlayer) return;
		this.soundPlayer.pause();
		this.soundPlayer = null;
	}

	switchSlide(nOffset: number, bSkipTransition: boolean) {
		NAVDBG.print('SlideShowNavigator.switchSlide: nOffset: ' + nOffset);
		if (this.currentSlide === undefined) {
			NAVDBG.print('SlideShowNavigator.switchSlide: currentSlide undefined');
			return;
		}
		this.displaySlide(this.currentSlide + nOffset, bSkipTransition);
	}

	rewindToPreviousSlide() {
		// play again transition on first slide and any effect that starts
		// automatically after the first slide is displayed
		if (this.currentSlide === 0) this.goToFirstSlide();

		let prevSlide = 0;
		if (this.currentSlide !== undefined && this.currentSlide > 0) {
			prevSlide = this.currentSlide - 1;
		}
		NAVDBG.print(
			'SlideShowNavigator.rewindToPreviousSlide: slide to display: ' +
				prevSlide,
		);
		this.isRewindingToPrevSlide = true;
		this.displaySlide(prevSlide, true);
		this.isRewindingToPrevSlide = false;
		this.presenter.sendSlideShowFollowMessage('skipalleffect');
	}

	setLeaderSlide(info: any) {
		this.currentLeaderSlide = info.currentSlide;
	}

	getLeaderSlide(): number {
		return this.currentLeaderSlide;
	}

	resetLeaderSlide() {
		this.currentLeaderSlide = -1;
	}

	setLeaderEffect(info: any) {
		this.currentLeaderEffect = info.currentEffect;
	}

	getLeaderEffect(): number {
		return this.currentLeaderEffect;
	}

	resetLeaderEffect() {
		this.currentLeaderEffect = 0;
	}

	followLeaderDisplaySlide(nLeaderSlide: number) {
		if (nLeaderSlide === this.currentSlide) return;
		// If the follower is currently loading a slide, the catch-up
		// in the fetchAndRun callback will handle navigating to the
		// leader's slide. Starting a navigation here would overlap
		// with the in-flight fetchAndRun and cause rendering issues.
		if (this.isSlideLoading) return;
		this.displaySlide(nLeaderSlide, true);
	}

	followLeaderSlide() {
		if (this.presenter.isFollowing()) return;
		this.presenter.setFollowing(true);
		if (this.currentLeaderSlide === this.currentSlide) {
			if (this.slideShowHandler.hasAnyEffectStarted())
				this.slideShowHandler.rewindAllEffects();
			this.slideShowHandler.skipNEffects(this.currentLeaderEffect);
		} else {
			this.displaySlide(this.currentLeaderSlide, true);
		}
	}

	displaySlide(
		nNewSlide: number,
		bSkipTransition: boolean,
		nStartEffect: number = undefined,
	) {
		NAVDBG.print(
			'SlideShowNavigator.displaySlide: current index: ' +
				this.currentSlide +
				', nNewSlide: ' +
				nNewSlide +
				', bSkipTransition: ' +
				bSkipTransition,
		);

		if (!this.theMetaPres) return;
		if (this.presenter && !this.presenter._checkAlreadyPresenting()) {
			NAVDBG.print('SlideShowNavigator.displaySlide: no more presenting');
			this.quit();
			return;
		}
		if (nNewSlide === undefined || nNewSlide < 0) {
			NAVDBG.print('SlideShowNavigator.displaySlide: unexpected nNewSlide');
			return;
		}
		if (nNewSlide >= this.theMetaPres.numberOfSlides) {
			const force = nNewSlide > this.theMetaPres.numberOfSlides;
			// Inside a dialog the welcome slideshow starts again after its last slide.
			if (
				!force &&
				this.presenter._isWelcomePresentation &&
				window.coolParams.get('embedded') === 'true'
			) {
				this.goToFirstSlide();
				return;
			}
			this.currentSlide = nNewSlide;
			if (force) this.quit();
			else this.endPresentation(this.presenter._isWelcomePresentation);
			return;
		}

		let slideAvailable = true;
		const aNewMetaSlide = this.theMetaPres.getMetaSlideByIndex(nNewSlide);
		if (!aNewMetaSlide) {
			window.app.console.log(
				'SlideShowNavigator.displaySlide: no meta slide for index: ' +
					nNewSlide,
			);
			slideAvailable = false;
		} else if (aNewMetaSlide.hidden) {
			NAVDBG.print(
				'SlideShowNavigator.displaySlide: hidden slide: ' + nNewSlide,
			);
			slideAvailable = false;
		}
		if (!slideAvailable) {
			let offset = 1;
			if (this.currentSlide !== undefined)
				offset = Math.sign(nNewSlide - this.currentSlide);
			if (offset === 0) {
				NAVDBG.print('SlideShowNavigator.displaySlide: offset === 0');
				return;
			}
			this.displaySlide(nNewSlide + offset, bSkipTransition);
			return;
		}

		this.presenter.sendSlideShowFollowMessage(
			'displayslide ' + JSON.stringify({ currentSlide: nNewSlide }),
		);
		this.isSlideLoading = true;
		this.isEffectPending = false;
		this.slideCompositor.fetchAndRun(nNewSlide, () => {
			this.isSlideLoading = false;
			assert(
				this instanceof SlideShowNavigator,
				'SlideShowNavigator.displaySlide: slideCompositor.fetchAndRun: ' +
					'callback: this is not a SlideShowNavigator instance',
			);

			this.prevSlide = this.currentSlide;
			if (this.prevSlide >= this.theMetaPres.numberOfSlides)
				this.prevSlide = undefined;
			this.currentSlide = nNewSlide;
			if (this.presenter.updateControls) {
				this.presenter.updateControls();
			}

			if (this.currentSlide === this.prevSlide) {
				NAVDBG.print(
					'SlideShowNavigator.displaySlide: slideCompositor.fetchAndRun: this.currentSlide === this.prevSlide',
				);
				return;
			}

			// show welcome slideshow once 1st slide is rendered
			if (
				app.map.slideShowPresenter._isWelcomePresentation &&
				this.currentSlide === 0 &&
				window.mode.isCODesktop()
			) {
				const loader = document.getElementById('welcome-loader');
				if (loader) {
					loader.style.opacity = '0';
					// Wait for transition to complete before removing
					loader.addEventListener(
						'transitionend',
						function () {
							loader.parentNode.removeChild(loader);
						},
						{ once: true },
					);
				}
			}

			const currentSlide = this.currentSlide;
			const prevSlide = this.prevSlide;
			const display = () => {
				this.transitionSound.showSlide(
					this.theMetaPres.getMetaSlideByIndex(currentSlide).info,
				);
				this.slideShowHandler.displaySlide(
					currentSlide,
					prevSlide,
					bSkipTransition,
					nStartEffect,
				);
			};
			// A welcome slideshow inside another view holds its first slide and reports that it
			// is loaded. The slide comes with its transition once the show is released.
			if (
				window.coolParams.get('embedded') === 'true' &&
				this.presenter._isWelcomePresentation &&
				this.presenter.holdStart(display)
			)
				window.postMobileMessage('EMBEDDEDREADY');
			else display();
			if (this.isRewindingToPrevSlide) {
				this.slideShowHandler.skipAllEffects();
				this.isRewindingToPrevSlide = false;
			}
			// Replay the leader's pending press (see dispatchEffect).
			// At most one switchSlide(+1) runs per load callback;
			// presses that came in during this load collapse into
			// this single advance. The replay starts a new load,
			// where more presses can queue up independently.
			else if (this.isEffectPending) {
				this.isEffectPending = false;
				this.switchSlide(1, true);
			}
			// Follower catch-up: align to the leader's position now
			// that the load is done. If the leader has moved further
			// ahead while we were loading, navigate to that slide;
			// if they are on the same slide but further into its
			// effects, skip to that effect.
			else if (this.presenter.isFollowing() && nStartEffect === undefined) {
				if (this.currentLeaderSlide > this.currentSlide) {
					this.displaySlide(this.currentLeaderSlide, true);
				} else if (
					this.currentLeaderSlide === this.currentSlide &&
					this.currentLeaderEffect > 0
				) {
					this.slideShowHandler.skipNEffects(this.currentLeaderEffect);
				}
			}
		});
	}

	startPresentation(
		nStartSlide: number,
		bSkipTransition: boolean,
		nStartEffect: number = undefined,
	) {
		NAVDBG.print(
			'SlideShowNavigator.startPresentation: current index: ' +
				this.currentSlide +
				', nStartSlide: ' +
				nStartSlide,
		);
		this.slideShowHandler.isStarting = true;
		this.isRewindingToPrevSlide = false;
		this.currentSlide = undefined;
		this.prevSlide = undefined;
		this.displaySlide(nStartSlide, bSkipTransition, nStartEffect);
	}

	endPresentation(force: boolean = false) {
		this.stopSound();
		this.transitionSound.stop();
		this.presenter.endPresentation(force);
	}

	onClick(aEvent: MouseEvent) {
		aEvent.preventDefault();
		aEvent.stopPropagation();

		if (!this.isEnabled) return;

		const metaSlide = this.theMetaPres.getMetaSlideByIndex(this.currentSlide);
		if (!metaSlide)
			window.app.console.log(
				'SlideShowNavigator.onClick: no meta slide available for index: ' +
					this.currentSlide,
			);

		if (metaSlide && metaSlide.animationsHandler) {
			const aEventMultiplexer = metaSlide.animationsHandler.eventMultiplexer;
			if (aEventMultiplexer) {
				if (aEventMultiplexer.hasRegisteredMouseClickHandlers()) {
					aEventMultiplexer.notifyMouseClick(aEvent);
					return;
				}
			}
		}
		this.clickHandler(aEvent);
	}

	private clickHandler(aEvent: MouseEvent) {
		if (this.presenter.isFollower()) this.presenter.setFollowing(false);
		if (aEvent.button === 0) {
			const slideInfo = this.theMetaPres.getSlideInfoByIndex(this.currentSlide);
			const slideHasInteractions =
				slideInfo &&
				slideInfo.interactions &&
				slideInfo.interactions.length > 0;
			const slideHasVideos =
				slideInfo && slideInfo.videos && slideInfo.videos.length > 0;
			if (!slideHasInteractions && !slideHasVideos) {
				this.dispatchEffect();
				return;
			}

			// Get the coordinates of the click
			const canvas = this.presenter.getCanvas();
			const width = canvas.clientWidth;
			const height = canvas.clientHeight;

			const x = (aEvent.offsetX / width) * this.theMetaPres.getDocWidth();
			const y = (aEvent.offsetY / height) * this.theMetaPres.getDocHeight();

			if (this.tryExecuteInteractionAt(x, y)) return;

			const videoInfo = slideInfo.videos.find((videoInfo) =>
				hitTest(videoInfo, x, y),
			);
			if (videoInfo) {
				const video = this.presenter.getVideoRenderer(
					slideInfo.hash,
					videoInfo,
				);
				if (video.handleUserClick(aEvent)) {
					this.presenter.sendSlideShowFollowMessage(
						'followvideo ' +
							JSON.stringify({
								currentSlide: this.currentSlide,
								videoInfoId: videoInfo.id,
							}),
					);
				}
			} else {
				this.dispatchEffect();
			}
		} else if (aEvent.button === 2) {
			this.switchSlide(-1, false);
		}
	}

	// Hit-test the given document coordinates against the current slide's
	// click interactions (text/shape hyperlinks) and execute the first match.
	public tryExecuteInteractionAt(
		x: number,
		y: number,
		fromPresenterConsole = false,
	): boolean {
		const slideInfo = this.theMetaPres.getSlideInfoByIndex(this.currentSlide);
		if (!slideInfo || !slideInfo.interactions) return false;

		const shape = slideInfo.interactions.find((shape) =>
			hitTest(shape.bounds, x, y),
		);
		if (!shape) return false;

		this._onExecuteInteraction(shape.clickAction, fromPresenterConsole);
		return true;
	}

	followVideo(info: any) {
		const slideInfo = this.theMetaPres.getSlideInfoByIndex(info.currentSlide);
		if (!slideInfo) return;
		const videoInfo = slideInfo.videos.find(
			(videoInfo) => info.videoInfoId === videoInfo.id,
		);
		const video = this.presenter.getVideoRenderer(slideInfo.hash, videoInfo);
		video.handleClick();
	}

	onMouseMove(aEvent: MouseEvent) {
		if (!this.isEnabled) return;

		const canvas = this.presenter.getCanvas();
		const width = canvas.clientWidth;
		const height = canvas.clientHeight;

		const x = (aEvent.offsetX / width) * this.theMetaPres.getDocWidth();
		const y = (aEvent.offsetY / height) * this.theMetaPres.getDocHeight();

		// Show a pointer cursor while hovering an interaction (hyperlink or
		// shape click action)
		const slideInfo = this.theMetaPres.getSlideInfoByIndex(this.currentSlide);
		const overClickable =
			!!slideInfo &&
			!!slideInfo.interactions &&
			slideInfo.interactions.some((shape) => hitTest(shape.bounds, x, y));
		canvas.style.cursor = overClickable ? 'pointer' : 'default';

		const metaSlide = this.theMetaPres.getMetaSlideByIndex(this.currentSlide);
		if (!metaSlide)
			window.app.console.log(
				'SlideShowNavigator.onMouseMove: no meta slide available for index: ' +
					this.currentSlide,
			);

		if (metaSlide && metaSlide.animationsHandler) {
			const aEventMultiplexer = metaSlide.animationsHandler.eventMultiplexer;
			if (aEventMultiplexer) {
				if (aEventMultiplexer.hasRegisteredMouseClickHandlers()) {
					aEventMultiplexer.notifyMouseMove({ x: x, y: y });
					return;
				}
			}
		}
	}

	_onExecuteInteraction(action: ClickAction, fromPresenterConsole = false) {
		if (action) {
			switch (action.action) {
				case 'prevpage':
					this.switchSlide(-1, true);
					break;
				case 'nextpage':
					this.switchSlide(1, true);
					break;
				case 'firstpage':
					this.goToFirstSlide();
					break;
				case 'lastpage':
					this.goToLastSlide();
					break;
				case 'bookmark':
					this.goToSlideAtBookmark(action.targetSlide);
					break;
				case 'document':
					this.openExternalLink(action.document, fromPresenterConsole);
					break;
				case 'sound':
					this.playSound(action.sound);
					break;
				case 'stoppresentation':
					this.quit();
					break;
			}
		} else {
			this.dispatchEffect();
		}
	}

	// Hides the slide behind a black or white screen. Automatic advance waits while the screen
	// is blank.
	blankScreen(color: string) {
		const canvas = this.presenter.getCanvas();
		if (!canvas || !canvas.parentElement || this.blankScreenOverlay) return;

		const overlay = canvas.ownerDocument.createElement('div');
		overlay.className = 'slideshow-blank-screen';
		overlay.style.position = 'absolute';
		overlay.style.inset = '0';
		overlay.style.backgroundColor = color;
		// Same as the slide controls, but added later, so it covers them.
		overlay.style.zIndex = '1000000000000';
		overlay.addEventListener('click', (e: MouseEvent) => {
			e.stopPropagation();
			this.endBlankScreen();
		});
		canvas.parentElement.appendChild(overlay);
		this.blankScreenOverlay = overlay;

		if (!this.slideShowHandler.isAutomaticAdvancePaused()) {
			this.slideShowHandler.toggleAutomaticAdvancePause();
			this.pausedForBlankScreen = true;
		}
	}

	endBlankScreen() {
		if (!this.blankScreenOverlay) return;

		this.blankScreenOverlay.remove();
		this.blankScreenOverlay = null;
		if (this.pausedForBlankScreen) {
			this.pausedForBlankScreen = false;
			if (this.slideShowHandler.isAutomaticAdvancePaused())
				this.slideShowHandler.toggleAutomaticAdvancePause();
		}
	}

	onKeyDown(aEvent: KeyboardEvent) {
		if (this.blankScreenOverlay) {
			// Any key just brings the slide back, so e.g. Space does not also advance.
			if (['Shift', 'Control', 'Alt', 'Meta'].includes(aEvent.key)) return;
			aEvent.preventDefault();
			aEvent.stopPropagation();
			this.endBlankScreen();
			return;
		}
		if (!this.isEnabled && aEvent.code !== 'Escape') return;
		const handler =
			(aEvent.altKey && this.altKeyHandlerMap[aEvent.code]) ||
			this.keyHandlerMap[aEvent.code];
		if (handler) {
			aEvent.preventDefault();
			aEvent.stopPropagation();
			// Blanking the screen is local, so a follower keeps following.
			const blanks = aEvent.code === 'KeyB' || aEvent.code === 'KeyW';
			if (this.presenter.isFollower() && !blanks)
				this.presenter.setFollowing(false);
			handler();
		}
	}

	onSwipe(event: HammerInput) {
		event.preventDefault();
		if (
			!this.isEnabled &&
			event.direction !== Hammer.DIRECTION_DOWN &&
			event.direction !== Hammer.DIRECTION_UP
		)
			return;
		const handler = this.swipeHandlerMap[event.direction];
		if (handler) handler();
	}

	setPresenter(presenter: SlideShowPresenter) {
		this.presenter = presenter;
	}

	private get slideCompositor(): SlideCompositor {
		return this.presenter._slideCompositor;
	}

	enable() {
		this.isEnabled = true;
	}

	disable() {
		this.isEnabled = false;
	}
}
