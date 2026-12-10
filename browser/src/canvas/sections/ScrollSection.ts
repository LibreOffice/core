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
/* See CanvasSectionContainer.ts for explanations. */

// We will keep below definitions until we use tsconfig.json.

namespace cool {

export class ScrollSection extends CanvasSectionObject {
	// The fraction of the line-height per 16.6ms to accelerate
	static readonly scrollAnimationAcceleration: number = 0.1;

	// The number of lines a scroll-wheel tick should travel. Note that
	// this is approximate, as it doesn't include deceleration once the target is reached.
	static readonly scrollWheelDelta: number = 3;

	// Any scroll events within this number of milliseconds after direct (e.g. touchpad)
	// scrolling will be treated as direct scroll events.
	static readonly scrollDirectTimeoutMs: number = 100;

	processingOrder: number = app.CSections.Scroll.processingOrder
	drawingOrder: number = app.CSections.Scroll.drawingOrder;
	zIndex: number = app.CSections.Scroll.zIndex;
	windowSection: boolean = true; // This section covers the entire canvas.

	map: any;
	autoScrollTimer: any;
	// The velocity the running autoscroll timer scrolls by each tick, or null
	// when no timer runs. Compared against so a stream of same-velocity requests
	// keeps one timer running instead of restarting (and starving) it.
	autoScrollVelocity: { x: number; y: number } = null;
	// The rectangle of the document that the running autoscroll stays within, null for the
	// whole document.
	autoScrollLimit: cool.SimpleRectangle | null = null;
	pendingScrollEvent: any = null;
	stepByStepScrolling: boolean = false; // quick scroll will move "page up/down" not "jump to"

	isRTL: () => boolean;

	constructor (isRTL?: () => boolean) {
		super(app.CSections.Scroll.name);

		this.map = window.L.Map.THIS;

		this.isRTL = isRTL ?? (() => false);

		this.map.on('scrollby', this.onScrollBy, this);
		this.map.on('scrollvelocity', this.onScrollVelocity, this);
		this.map.on('handleautoscroll', this.onHandleAutoScroll, this);
	}

	public onInitialize (): void {
		// [viewX, viewY] when a bar drag began, null when no bar is dragged.
		this.sectionProperties.viewAtDragStart = null;

		this.sectionProperties.scrollBarThickness = 6 * app.roundedDpiScale;

		this.sectionProperties.drawScrollBarRailway = true;
		this.sectionProperties.scrollBarRailwayThickness = 6 * app.roundedDpiScale;
		this.sectionProperties.scrollBarRailwayAlpha = this.map._docLayer._docType === 'spreadsheet' ? 1.0 : 0.5;

		this.refreshScrollBarColors();
		this.map.on('darkmodechanged', this.refreshScrollBarColors, this);

		this.sectionProperties.drawVerticalScrollBar = ((<any>window).mode.isDesktop() ? true: false);
		this.sectionProperties.drawHorizontalScrollBar = ((<any>window).mode.isDesktop() ? true: false);

		this.sectionProperties.clickScrollVertical = false; // true when user presses on the scroll bar drawing.
		this.sectionProperties.clickScrollHorizontal = false;

		this.sectionProperties.mouseIsOnVerticalScrollBar = false;
		this.sectionProperties.mouseIsOnHorizontalScrollBar = false;

		this.sectionProperties.minimumScrollSize = 80 * app.roundedDpiScale;

		this.sectionProperties.circleSliderRadius = 24 * app.roundedDpiScale; // Radius of the mobile vertical circular slider.
		this.sectionProperties.arrowCornerLength = 10 * app.roundedDpiScale; // Corner length of the arrows inside circular slider.

		// Opacity.
		this.sectionProperties.alphaWhenVisible = 0.5; // Scroll bar is visible but not being used.
		this.sectionProperties.alphaWhenBeingUsed = 0.8; // Scroll bar is being used.
		this.sectionProperties.currentAlpha = 1.0; // This variable will be updated while animating. When not animating, this will be equal to one of the above variables.

		// Durations.
		this.sectionProperties.idleDuration = 2000; // In milliseconds. Scroll bar will be visible for this period of time after being used.
		this.sectionProperties.fadeOutStartingTime = 1800; // After this period, scroll bar starts to disappear. This duration is included in "idleDuration".
		this.sectionProperties.fadeOutDuration = this.sectionProperties.idleDuration - this.sectionProperties.fadeOutStartingTime;

		this.sectionProperties.animatingScroll = false;

		// Scroll in discrete steps instead of animating when the user has asked
		// the system for reduced motion.
		this.sectionProperties.reducedMotionQuery = window.matchMedia ?
			window.matchMedia('(prefers-reduced-motion: reduce)') : null;
		this.updateAnimateWheelScroll();
		if (this.sectionProperties.reducedMotionQuery) {
			this.sectionProperties.reducedMotionQuery.addEventListener(
				'change', this.updateAnimateWheelScroll.bind(this));
		}
		this.sectionProperties.lastElapsedTime = 0;
		this.sectionProperties.scrollAnimationDelta = [0, 0];
		this.sectionProperties.scrollAnimationAcc = [0, 0];
		this.sectionProperties.scrollAnimationVelocity = [0, 0];
		this.sectionProperties.scrollAnimationDirection = [0, 0];
		this.sectionProperties.scrollAnimationDisableTimeout = null;
		this.sectionProperties.scrollWheelDelta = [0, 0];	// Used for non-animated scrolling

		// Step by step scrolling interval in ms
		this.sectionProperties.stepDuration = 50;
		this.sectionProperties.quickScrollHorizontalTimer = null;

		// Chrome's mouse-wheel events are extremely inconsistent between platforms and they don't
		// use the deltaMode property, so we need to apply heuristics to determine when a wheel event
		// comes from a mouse-wheel or a touchpad.
		this.sectionProperties.scrollQuirks = true;

		this.sectionProperties.alwaysDrawVerticalScrollBar =
			(this.map._docLayer._docType === 'spreadsheet' &&
				!(<any>window).mode.isDesktop()) ||
			(app.map.getDocType() === 'text' && (<any>window).mode.isDesktop());
	}

	private updateAnimateWheelScroll(): void {
		const reduceMotion = this.sectionProperties.reducedMotionQuery !== null
			&& this.sectionProperties.reducedMotionQuery.matches;
		// macOS already smooths wheel and trackpad scrolling at the system
		// level, so animating it again here scrolls too far and feels wrong.
		// Always scroll in discrete steps there.
		const isMac = window.L.Browser.mac;
		const smoothScroll = window.prefs.getBoolean('smoothScroll', true);
		this.sectionProperties.animateWheelScroll =
			(<any>window).mode.isDesktop() && !reduceMotion && !isMac && smoothScroll;
	}

	public completePendingScroll(): void {
		if (this.pendingScrollEvent) {
			this.onScrollTo(this.pendingScrollEvent);
			this.pendingScrollEvent = null;
		}
	}

	private refreshScrollBarColors(): void {
		const style = getComputedStyle(document.documentElement);
		this.sectionProperties.scrollBarThumbColor =
			style.getPropertyValue('--color-scrollbar-thumb').trim() || '#7E8182';
		this.sectionProperties.scrollBarRailwayColor =
			style.getPropertyValue('--color-scrollbar-railway').trim() || '#EFEFEF';
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	public onScrollTo (e: any): void {
		if (!this.containerObject.drawingAllowed()) {
			// Only remember the last scroll-to position.
			this.pendingScrollEvent = e;
			return;
		}
		// Triggered by the document (e.g. search result out of the viewing area).
		app.activeDocument.activeLayout.scrollTo(e.x, e.y);
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	public onScrollBy (e: any): void {
		app.activeDocument.activeLayout.scroll(e.x, e.y);
	}

	public cancelAutoScroll(): void {
		if (this.autoScrollTimer !== null) {
			app.timerRegistry.clearInterval(this.autoScrollTimer);
			this.autoScrollTimer = null;
		}
		this.autoScrollVelocity = null;
		this.autoScrollLimit = null;
		this.map.isAutoScrolling = false;
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	public onScrollVelocity (e: any): void {
		if (e.vx === 0 && e.vy === 0) {
			this.cancelAutoScroll();
			return;
		}

		// A drag near an edge sends this on every pointer move. Keep the running
		// timer when the velocity is unchanged, otherwise each move would restart
		// the 100ms timer before it ever fires and no autoscroll would happen.
		if (
			this.autoScrollTimer !== null &&
			this.autoScrollVelocity !== null &&
			this.autoScrollVelocity.x === e.vx &&
			this.autoScrollVelocity.y === e.vy
		) {
			this.autoScrollLimit = e.limit ?? null;
			return;
		}

		this.cancelAutoScroll();
		this.autoScrollVelocity = { x: e.vx, y: e.vy };
		this.autoScrollLimit = e.limit ?? null;
		this.map.isAutoScrolling = true;
		this.autoScrollTimer = app.timerRegistry.setInterval('autoscroll', window.L.bind(function() {
			const step = this.stepWithinLimit({x: e.vx, y: e.vy}, this.autoScrollLimit);
			if (step.x === 0 && step.y === 0)
				this.cancelAutoScroll();
			else
				this.onScrollBy(step);
		}, this), 100);
	}

	// The part of a scroll step, in core pixels, that keeps the view within the limit.
	private stepWithinLimit(
		step: { x: number; y: number },
		limit: cool.SimpleRectangle | null | undefined,
	): { x: number; y: number } {
		if (!limit) return step;

		const view = app.activeDocument.activeLayout.viewedRectangle;
		const within = (wanted: number, roomAfter: number, roomBefore: number): number => {
			if (wanted > 0) return Math.min(wanted, Math.max(0, Math.ceil(roomAfter)));
			if (wanted < 0) return -Math.min(-wanted, Math.max(0, Math.ceil(roomBefore)));
			return 0;
		};

		return {
			x: within(step.x, limit.pX2 - view.pX2, view.pX1 - limit.pX1),
			y: within(step.y, limit.pY2 - view.pY2, view.pY1 - limit.pY1),
		};
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	public onHandleAutoScroll (e: any): void {
		var vx = 0;
		var vy = 0;

		// How far the view is scrolled from the start, in CSS pixels. Where room is laid before
		// the document, as the lawn of the vector view, the viewed rectangle starts before the
		// document's origin, so the scroll itself says it. Elsewhere the rectangle, as always.
		const layout = app.activeDocument.activeLayout;
		const roomBefore = layout.laysRoomBeforeTheDocument();
		const topLeftX = roomBefore
			? layout.scrollProperties.viewX / app.dpiScale
			: layout.viewedRectangle.cX1;
		const topLeftY = roomBefore
			? layout.scrollProperties.viewY / app.dpiScale
			: layout.viewedRectangle.cY1;

		// The document area (anchor/tiles section) the map used to represent.
		const frame = app.activeDocument.activeLayout.frameSize;

		/*
			How far one step scrolls, in CSS pixels, for the mouse standing that far into the band
			along the edge, the band being 50 pixels wide inside the frame. In the vector view a
			mouse in the band or just past the edge scrolls gently, and taken further out it
			scrolls faster the further out it is, up to a limit, so a long way across the lawn is
			quick and a short one stays under control. Elsewhere a
			step is always 50, as it was. The vector view scrolls up and left as long as there is
			anything to scroll to; elsewhere it waits for a band's width of it, as it did.
		*/
		const band = 50;
		// The step at the edge and just past it, how far past the edge it stays so, how many CSS
		// pixels further out the step doubles, and the largest step. Doubling makes it grow
		// slowly near the edge and quickly further out.
		const calmStep = 25;
		const calmPastTheEdge = 30;
		const doublingDistance = 75;
		const largestStep = 150;
		const stepFor = (intoTheBand: number): number => {
			if (!roomBefore) return band;
			const beyondTheCalm = Math.max(0, intoTheBand - band - calmPastTheEdge);
			return Math.min(
				largestStep,
				calmStep * Math.pow(2, beyondTheCalm / doublingDistance),
			);
		};
		const roomNeeded = roomBefore ? 0 : band;

		if (e.pos.y > frame.cY - band) {
			vy = stepFor(e.pos.y - (frame.cY - band));
		} else if (e.pos.y < band && topLeftY > roomNeeded) {
			vy = -stepFor(band - e.pos.y);
		}

		const mousePosX: number = this.isRTL() ? frame.cX - e.pos.x : e.pos.x;
		const mapLeft: number = this.isRTL() ? frame.cX - topLeftX : topLeftX;
		if (mousePosX > frame.cX - band) {
			vx = stepFor(mousePosX - (frame.cX - band));
		} else if (mousePosX < band && mapLeft > roomNeeded) {
			vx = -stepFor(band - mousePosX);
		}

		// Scroll only in the directions that have room within the limit.
		const possible = this.stepWithinLimit({ x: vx, y: vy }, e.limit);
		if (possible.x === 0) vx = 0;
		if (possible.y === 0) vy = 0;

		this.onScrollVelocity({ vx: vx, vy: vy, pos: e.pos, limit: e.limit });
	}

	private DrawVerticalScrollBarMobile(): void {
		const scrollProps: ScrollProperties = (app.activeDocument as DocumentBase).activeLayout.scrollProperties;

		this.context.globalAlpha = this.sectionProperties.clickScrollVertical ? this.sectionProperties.alphaWhenBeingUsed: this.sectionProperties.alphaWhenVisible;

		this.context.strokeStyle = '#7E8182';
		this.context.fillStyle = 'white';

		var circleStartY = scrollProps.startY + this.sectionProperties.circleSliderRadius;
		var circleStartX = this.isRTL()
			? this.sectionProperties.circleSliderRadius * 0.5
			: this.size[0] - this.sectionProperties.circleSliderRadius * 0.5;

		this.context.beginPath();
		this.context.arc(circleStartX, circleStartY, this.sectionProperties.circleSliderRadius, 0, Math.PI * 2, true);
		this.context.fill();
		this.context.stroke();

		this.context.fillStyle = '#7E8182';
		this.context.beginPath();
		var x: number = circleStartX - this.sectionProperties.arrowCornerLength * 0.5;
		var y: number = circleStartY - 5 * app.roundedDpiScale;
		this.context.moveTo(x, y);
		x += this.sectionProperties.arrowCornerLength;
		this.context.lineTo(x, y);
		x -= this.sectionProperties.arrowCornerLength * 0.5;
		y -= Math.sin(Math.PI / 3) * this.sectionProperties.arrowCornerLength;
		this.context.lineTo(x, y);
		x -= this.sectionProperties.arrowCornerLength * 0.5;
		y += Math.sin(Math.PI / 3) * this.sectionProperties.arrowCornerLength;
		this.context.lineTo(x, y);
		this.context.fill();

		x = circleStartX - this.sectionProperties.arrowCornerLength * 0.5;
		y = circleStartY + 5 * app.roundedDpiScale;
		this.context.moveTo(x, y);
		x += this.sectionProperties.arrowCornerLength;
		this.context.lineTo(x, y);
		x -= this.sectionProperties.arrowCornerLength * 0.5;
		y += Math.sin(Math.PI / 3) * this.sectionProperties.arrowCornerLength;
		this.context.lineTo(x, y);
		x -= this.sectionProperties.arrowCornerLength * 0.5;
		y -= Math.sin(Math.PI / 3) * this.sectionProperties.arrowCornerLength;
		this.context.lineTo(x, y);
		this.context.fill();

		this.context.globalAlpha = 1.0;
	}

	private drawVerticalScrollBar(): void {
		const scrollProps: ScrollProperties = (app.activeDocument as DocumentBase).activeLayout.scrollProperties;
		const isDarkBackground = this.map.uiManager.isBackgroundDark();
		const docType = app.map._docLayer._docType;

		var startX = this.isRTL() ? scrollProps.edgeOffset : this.size[0] - this.sectionProperties.scrollBarThickness - scrollProps.edgeOffset;

		if (isDarkBackground && (docType === 'text' || docType === 'drawing')) {
			this.sectionProperties.scrollBarRailwayColor = 'transparent';
		}

		if (this.sectionProperties.drawScrollBarRailway) {
			this.context.globalAlpha = this.sectionProperties.scrollBarRailwayAlpha;
			this.context.fillStyle = this.sectionProperties.scrollBarRailwayColor;
			this.context.fillRect(
				this.myTopLeft[0] + this.size[0] - scrollProps.edgeOffset - this.sectionProperties.scrollBarRailwayThickness,
				scrollProps.verticalScrollRailwayOffset,
				this.sectionProperties.scrollBarRailwayThickness,
				scrollProps.verticalScrollRailwayLength
			);
		}

		this.context.globalAlpha = this.sectionProperties.clickScrollVertical ? this.sectionProperties.alphaWhenBeingUsed: this.sectionProperties.alphaWhenVisible;

		this.context.fillStyle = this.sectionProperties.scrollBarThumbColor;


		this.context.fillRect(startX, scrollProps.startY, this.sectionProperties.scrollBarThickness, scrollProps.verticalScrollSize - this.sectionProperties.scrollBarThickness);

		this.context.globalAlpha = 1.0;

		if (this.containerObject.testing) {
			var element: HTMLDivElement = <HTMLDivElement>document.getElementById('test-div-vertical-scrollbar');
			if (!element) {
				element = document.createElement('div');
				element.id = 'test-div-vertical-scrollbar';
				document.body.appendChild(element);
			}
			element.textContent = String(scrollProps.startY);
			element.style.display = 'none';
			element.style.position = 'fixed';
			element.style.zIndex = '-1';
		}
	}

	private drawHorizontalScrollBar(): void {
		const scrollProps: ScrollProperties = (app.activeDocument as DocumentBase).activeLayout.scrollProperties;

		var startY = this.size[1] - this.sectionProperties.scrollBarThickness - scrollProps.edgeOffset;

		const sizeX = scrollProps.horizontalScrollSize - this.sectionProperties.scrollBarThickness;
		const docWidth: number = app.sectionContainer.getWidth();
		const startX = this.isRTL() ? docWidth - scrollProps.startX - sizeX : scrollProps.startX;

		if (this.sectionProperties.drawScrollBarRailway) {
			this.context.globalAlpha = this.sectionProperties.scrollBarRailwayAlpha;
			this.context.fillStyle = this.sectionProperties.scrollBarRailwayColor;
			this.context.fillRect(
				scrollProps.horizontalScrollRailwayOffset,
				this.myTopLeft[1] + this.size[1] - scrollProps.edgeOffset - this.sectionProperties.scrollBarRailwayThickness,
				scrollProps.horizontalScrollRailwayLength,
				this.sectionProperties.scrollBarRailwayThickness
			);
		}

		this.context.globalAlpha = this.sectionProperties.clickScrollHorizontal ? this.sectionProperties.alphaWhenBeingUsed: this.sectionProperties.alphaWhenVisible;

		this.context.fillStyle = this.sectionProperties.scrollBarThumbColor;

		this.context.fillRect(startX, startY, sizeX, this.sectionProperties.scrollBarThickness);

		this.context.globalAlpha = 1.0;

		if (this.containerObject.testing) {
			var element: HTMLDivElement = <HTMLDivElement>document.getElementById('test-div-horizontal-scrollbar');
			if (!element) {
				element = document.createElement('div');
				element.id = 'test-div-horizontal-scrollbar';
				document.body.appendChild(element);
			}
			element.textContent = String(scrollProps.startX);
			element.style.display = 'none';
			element.style.position = 'fixed';
			element.style.zIndex = '-1';
		}

	}

	private calculateCurrentAlpha(elapsedTime: number): void {
		if (elapsedTime >= this.sectionProperties.fadeOutStartingTime) {
			this.sectionProperties.currentAlpha = Math.max((1 - ((elapsedTime - this.sectionProperties.fadeOutStartingTime) / this.sectionProperties.fadeOutDuration)) * this.sectionProperties.alphaWhenVisible, 0.1);
		}
		else {
			this.sectionProperties.currentAlpha = this.sectionProperties.alphaWhenVisible;
		}
	}

	public onDraw(frameCount: number, elapsedTime: number): void {
		app.activeDocument.activeLayout.refreshScrollProperties();

		if (this.isAnimating && frameCount >= 0)
			this.calculateCurrentAlpha(elapsedTime);

		if ((this.sectionProperties.drawVerticalScrollBar || this.sectionProperties.alwaysDrawVerticalScrollBar)) {
			if ((<any>window).mode.isSmallScreenDevice())
				this.DrawVerticalScrollBarMobile();
			else
				this.drawVerticalScrollBar();
		}

		if (this.sectionProperties.drawHorizontalScrollBar) {
			this.drawHorizontalScrollBar();
		}
	}

	public onAnimate(frameCount: number, elapsedTime: number): void {
		const timeDelta = (elapsedTime - this.sectionProperties.lastElapsedTime) / (1000/60);
		if (this.sectionProperties.animatingScroll) {
			const lineHeight = this.containerObject.getScrollLineHeight();
			// Smoothness will be affected by Firefox bug #1967935
			// Note that we should really use geometric series to calculate acceleration when frames
			// are skipped, but given we expect consistent performance, this shouldn't make a
			// noticeable difference and isn't worth the added complication.
			const accel = lineHeight * ScrollSection.scrollAnimationAcceleration * timeDelta * app.dpiScale;

			// Calculate horizontal and vertical scroll deltas for this animation step
			const deltas = [0, 0];
			for (let i = 0; i < 2; ++i) {
				const sign = this.sectionProperties.scrollAnimationDirection[i];

				// Note for future implementers: if we wanted to accelerate the scroll distance over time,
				// we ought to multiply the scrollAnimationDelta here by some factor that increases with
				// elapsedTime.
				this.sectionProperties.scrollAnimationAcc[i] += this.sectionProperties.scrollAnimationDelta[i];
				this.sectionProperties.scrollAnimationDelta[i] = 0;

				this.sectionProperties.scrollAnimationVelocity[i] += this.sectionProperties.scrollAnimationAcc[i] != 0 ? accel : -accel;
				this.sectionProperties.scrollAnimationVelocity[i] = Math.max(0, this.sectionProperties.scrollAnimationVelocity[i]);

				deltas[i] = this.sectionProperties.scrollAnimationVelocity[i] * sign;

				if (Math.abs(deltas[i]) >= Math.abs(this.sectionProperties.scrollAnimationAcc[i]))
					this.sectionProperties.scrollAnimationAcc[i] = 0;
				else
					this.sectionProperties.scrollAnimationAcc[i] -= deltas[i];
			}

			// Perform scrolling, if necessary
			if (deltas[0] !== 0)
				this.scrollHorizontalWithOffset(deltas[0]);
			if (deltas[1] !== 0)
				this.scrollVerticalWithOffset(deltas[1]);
		} else {
			if (this.sectionProperties.scrollWheelDelta[0] !== 0) {
				const delta = this.sectionProperties.scrollWheelDelta[0];
				this.sectionProperties.scrollWheelDelta[0] = 0;
				this.scrollHorizontalWithOffset(delta);
			}
			if (this.sectionProperties.scrollWheelDelta[1] !== 0) {
				const delta = this.sectionProperties.scrollWheelDelta[1];
				this.sectionProperties.scrollWheelDelta[1] = 0;
				this.scrollVerticalWithOffset(delta);
			}
		}

		this.sectionProperties.lastElapsedTime = elapsedTime;

		const animatingScrollbar = elapsedTime && (elapsedTime < this.sectionProperties.fadeOutDuration);
		const animatingScroll = this.sectionProperties.animatingScroll
			&& (timeDelta <= 0 || this.sectionProperties.scrollAnimationVelocity.reduce((a: number, x: number) => a + x, 0) !== 0);
		if (!animatingScrollbar && !animatingScroll) this.containerObject.stopAnimating();
	}

	public onAnimationEnded(frameCount: number, elapsedTime: number): void {
		this.sectionProperties.animatingScroll = false;
		this.sectionProperties.scrollAnimationAcc = [0, 0];
		this.sectionProperties.scrollAnimationVelocity = [0, 0];
		this.sectionProperties.scrollAnimationDirection = [0, 0];
	}

	// Sets the thickness of the bars and their railways. Returns true if it changed.
	private setScrollBarThickness (thickness: number): boolean {
		if (this.sectionProperties.scrollBarThickness === thickness &&
			this.sectionProperties.scrollBarRailwayThickness === thickness)
			return false;

		this.sectionProperties.scrollBarThickness = this.sectionProperties.scrollBarRailwayThickness = thickness;
		return true;
	}

	private increaseScrollBarThickness () : void {
		if (this.setScrollBarThickness(8 * app.roundedDpiScale))
			this.containerObject.requestReDraw();
	}

	private hideHorizontalScrollBar(): void {
		const wasDrawn = this.sectionProperties.drawHorizontalScrollBar;
		this.sectionProperties.drawHorizontalScrollBar = false;
		this.sectionProperties.mouseIsOnHorizontalScrollBar = false;

		const thicknessChanged = this.setScrollBarThickness(6 * app.roundedDpiScale);
		if (wasDrawn || thicknessChanged)
			this.containerObject.requestReDraw();
	}

	private hideVerticalScrollBar (): void {
		const wasDrawn = this.sectionProperties.drawVerticalScrollBar;
		this.sectionProperties.mouseIsOnVerticalScrollBar = false;

		const thicknessChanged = this.setScrollBarThickness(6 * app.roundedDpiScale);

		if (!(<any>window).mode.isDesktop() || app.map._docLayer._docType !== 'spreadsheet') { // On desktop, we don't want to hide the vertical scroll bar.
			this.sectionProperties.drawVerticalScrollBar = false;
		}

		if (thicknessChanged || wasDrawn !== this.sectionProperties.drawVerticalScrollBar)
			this.containerObject.requestReDraw();
	}

	private showHorizontalScrollBar (): void {
		this.sectionProperties.drawHorizontalScrollBar = true;

		// Prevent Instant Mouse hover
		setTimeout(() => {
			if (this.sectionProperties.mouseIsOnHorizontalScrollBar) {
				this.increaseScrollBarThickness();
			}
		}, 100);

		if (!this.containerObject.isDraggingSomething() && !(<any>window).mode.isDesktop())
			this.containerObject.requestReDraw();
	}

	private showVerticalScrollBar (): void {
		this.sectionProperties.drawVerticalScrollBar = true;

		// Prevent Instant Mouse hover
		setTimeout(() => {
			if (this.sectionProperties.mouseIsOnVerticalScrollBar) {
				this.increaseScrollBarThickness();
			}
		}, 100);

		if (!this.containerObject.isDraggingSomething() && !(<any>window).mode.isDesktop())
			this.containerObject.requestReDraw();
	}

	private setCursorForScrollBar(): void {
		this.context.canvas.style.cursor = 'pointer';
		if (this.context.canvas.classList.contains('spreadsheet-cursor'))
			this.context.canvas.classList.remove('spreadsheet-cursor');
	}

	private isMouseOnScrollBar (point: cool.SimplePoint): void {
		const scrollProps: ScrollProperties = (app.activeDocument as DocumentBase).activeLayout.scrollProperties;
		const documentAnchor: CanvasSectionObject = app.sectionContainer.getSectionWithName(app.CSections.Tiles.name);

		const mirrorX = this.isRTL();

		let temp = point.pY >= this.size[1] - scrollProps.usableThickness;
		temp = temp && ((!mirrorX && point.pX <= this.size[0] - scrollProps.horizontalScrollRightOffset && point.pX >= scrollProps.xOffset)
					|| (mirrorX && point.pX >= scrollProps.horizontalScrollRightOffset && point.pX >= scrollProps.xOffset));

		this.sectionProperties.mouseIsOnHorizontalScrollBar = temp;

		if (app.activeDocument.activeLayout.canScrollHorizontal(documentAnchor)) {
			if ((<any>window).mode.isDesktop() || this.sectionProperties.mouseIsOnHorizontalScrollBar)
				this.showHorizontalScrollBar();
			else if (this.sectionProperties.drawHorizontalScrollBar === true)
				this.hideHorizontalScrollBar();
		}
		else if (this.sectionProperties.drawHorizontalScrollBar === true) this.hideHorizontalScrollBar();

		temp = point.pX >= this.size[0] - scrollProps.usableThickness;
		temp = temp && (!mirrorX && point.pX >= this.size[0] - scrollProps.usableThickness) || (mirrorX && point.pX <= scrollProps.usableThickness);
		this.sectionProperties.mouseIsOnVerticalScrollBar = temp;

		if (app.activeDocument.activeLayout.canScrollVertical(documentAnchor)) {
			if ((<any>window).mode.isDesktop() || this.sectionProperties.mouseIsOnVerticalScrollBar)
				this.showVerticalScrollBar();
			else
				this.hideVerticalScrollBar();
		}
		else this.hideVerticalScrollBar();

		if (this.sectionProperties.mouseIsOnHorizontalScrollBar || this.sectionProperties.mouseIsOnVerticalScrollBar) {
			this.setCursorForScrollBar();
		}
	}

	public onMouseLeave (): void {
		this.hideVerticalScrollBar();
		this.hideHorizontalScrollBar();
	}

	public scrollVerticalWithOffset (offset: number): boolean {
		if (!app.activeDocument.activeLayout.canScrollVertical(app.sectionContainer.getSectionWithName(app.CSections.Tiles.name)))
			return;

		const userIsScrolling: boolean = true;
		app.activeDocument.activeLayout.scroll(0, offset, userIsScrolling);

		if (app.file.fileBasedView) this.map._docLayer._checkSelectedPart();

		return true;
	}

	public scrollHorizontalWithOffset (offset: number): boolean {
		if (!app.activeDocument.activeLayout.canScrollHorizontal(app.sectionContainer.getSectionWithName(app.CSections.Tiles.name)))
			return;

		const userIsScrolling: boolean = true;
		app.activeDocument.activeLayout.scroll(offset, 0, userIsScrolling);

		return true;
	}

	public onMouseMove (position: cool.SimplePoint, dragDistance: Array<number>, e: MouseEvent): void {
		const scrollProps: ScrollProperties = (app.activeDocument as DocumentBase).activeLayout.scrollProperties;

		this.clearQuickScrollTimeout();

		if (this.sectionProperties.clickScrollVertical && this.containerObject.isDraggingSomething()) {
			if (!this.sectionProperties.viewAtDragStart)
				this.sectionProperties.viewAtDragStart = [scrollProps.viewX, scrollProps.viewY];

			this.showVerticalScrollBar();

			// The view is placed from where it stood when the drag began, so a move clamped at an
			// end of the document is not carried into the next ones and the bar stays under the
			// pointer.
			const wantedY = this.sectionProperties.viewAtDragStart[1]
				+ dragDistance[1] * scrollProps.verticalScrollRatio;
			this.scrollVerticalWithOffset(wantedY - scrollProps.viewY);

			this.stopPropagating(); // Don't propagate to other sections.
		}
		else if (this.sectionProperties.clickScrollHorizontal && this.containerObject.isDraggingSomething()) {
			if (!this.sectionProperties.viewAtDragStart)
				this.sectionProperties.viewAtDragStart = [scrollProps.viewX, scrollProps.viewY];

			this.showHorizontalScrollBar();

			// viewX runs in document direction, the drag and the offset scroll() takes run in
			// screen direction, which is mirrored in an RTL sheet.
			const sign = this.isRTL() ? -1 : 1;
			this.scrollHorizontalWithOffset(
				sign * (this.sectionProperties.viewAtDragStart[0] - scrollProps.viewX)
				+ dragDistance[0] * scrollProps.horizontalScrollRatio);

			this.stopPropagating(); // Don't propagate to other sections.
		}
		else {
			const draggingOnDocument = this.containerObject.isDraggingSomething();

			this.isMouseOnScrollBar(position);
			const onScrollBar = this.sectionProperties.mouseIsOnVerticalScrollBar || this.sectionProperties.mouseIsOnHorizontalScrollBar;

			// To stop propagation, user shouldn't be dragging something and mouse should be on a scroll bar.
			if (!draggingOnDocument && onScrollBar)
				this.stopPropagating(); // Don't propagate to other sections.
		}
	}

	/*
		When user presses the button while the mouse pointer is on the railway of the scroll bar but not on the scroll bar directly,
		we quickly scroll the document to that position.
	*/
	private quickScrollVertical (point: cool.SimplePoint, originalSign?: number): void {
		// Desktop only for now.
		if (!(<any>window).mode.isDesktop())
			return;

		window.L.DomUtil.addClass(document.documentElement, 'prevent-select');
		const scrollProps: ScrollProperties = app.activeDocument.activeLayout.scrollProperties;

		if (this.stepByStepScrolling) {
			var sign = (point.pY - (scrollProps.startY + scrollProps.verticalScrollSize)) > 0
				? 1 : ((point.pY - scrollProps.startY) < 0 ? -1 : 0);
			var offset = scrollProps.verticalScrollStep * sign;

			if (this.sectionProperties.quickScrollVerticalTimer)
				clearTimeout(this.sectionProperties.quickScrollVerticalTimer);
			if (this.sectionProperties.clickScrollVertical)
				this.sectionProperties.quickScrollVerticalTimer = setTimeout(() => {
					if (!originalSign || originalSign === sign) {
						this.quickScrollVertical(point, sign);
					}
				}, this.sectionProperties.stepDuration);
		} else {
			offset = (point.pY - (scrollProps.startY + scrollProps.verticalScrollSize * 0.5)) * scrollProps.verticalScrollRatio
		}

		this.scrollVerticalWithOffset(offset);
	}

	/*
		When user presses the button while the mouse pointer is on the railway of the scroll bar but not on the scroll bar directly,
		we quickly scroll the document to that position.
	*/
	private quickScrollHorizontal (point: cool.SimplePoint, originalSign?: number): void {
		// Desktop only for now.
		if (!(<any>window).mode.isDesktop())
			return;

		window.L.DomUtil.addClass(document.documentElement, 'prevent-select');
		const scrollProps: ScrollProperties = app.activeDocument.activeLayout.scrollProperties;
		const sizeX = scrollProps.horizontalScrollSize - this.sectionProperties.scrollBarThickness;
		const docWidth: number = app.sectionContainer.getWidth();
		const startX = this.isRTL() ? docWidth - scrollProps.startX - sizeX : scrollProps.startX;

		if (this.stepByStepScrolling) {
			var sign = (point.pX - (startX + sizeX)) > 0
				? 1 : ((point.pX - startX) < 0 ? -1 : 0);
			var offset = scrollProps.horizontalScrollStep * sign;

			if (this.sectionProperties.quickScrollHorizontalTimer)
				clearTimeout(this.sectionProperties.quickScrollHorizontalTimer);
			if (this.sectionProperties.clickScrollHorizontal)
				this.sectionProperties.quickScrollHorizontalTimer = setTimeout(() => {
					if (!originalSign || originalSign === sign) {
						this.quickScrollHorizontal(point, sign);
					}
				}, this.sectionProperties.stepDuration);
		} else {
			offset = (point.pX - (scrollProps.startX + scrollProps.horizontalScrollSize * 0.5)) * scrollProps.horizontalScrollRatio;
		}

		this.scrollHorizontalWithOffset(offset);
	}

	private clearQuickScrollTimeout() {
		if (this.sectionProperties.quickScrollVerticalTimer) {
			clearTimeout(this.sectionProperties.quickScrollVerticalTimer);
			this.sectionProperties.quickScrollVerticalTimer = null;
		}
		if (this.sectionProperties.quickScrollHorizontalTimer) {
			clearTimeout(this.sectionProperties.quickScrollHorizontalTimer);
			this.sectionProperties.quickScrollHorizontalTimer = null;
		}
	}

	/*
		Scroll bar dragging maps the mouse movement to a document position with
		the current ratio between the scroll bar length and the scrollable area.
		In spreadsheets the scrollable area grows when the view reaches its end,
		which changes that ratio mid-drag: the scroll bar shrinks and jumps under
		the pointer and the document grows without limit while the user keeps
		dragging. So freeze the document size when the scroll bar is grabbed and
		recalculate it once when it is released.
	*/
	private freezeDocumentSize(): void {
		if (this.map._docLayer._docType === 'spreadsheet')
			this.map._docLayer.freezeDocumentSize();
	}

	private unfreezeDocumentSize(): void {
		if (this.map._docLayer._docType === 'spreadsheet')
			this.map._docLayer.unfreezeDocumentSize();
	}

	public onMouseDown (point: cool.SimplePoint, e: MouseEvent): void {
		const layout = (app.activeDocument as DocumentBase).activeLayout;
		const scrollProps: ScrollProperties = layout.scrollProperties;

		this.clearQuickScrollTimeout();
		this.onMouseMove(point, null, e);
		this.isMouseOnScrollBar(point);

		const mirrorX = this.isRTL();
		const documentAnchor = app.sectionContainer.getSectionWithName(app.CSections.Tiles.name);

		// Whether a bar can be taken hold of. The viewed rectangle starts before the document's
		// origin wherever room is laid before the document - the compare view, the lawn of the
		// vector view - so there the layout is asked whether it can scroll. Elsewhere the
		// rectangle's start says it, as it always did.
		const roomBefore =
			layout.type === 'ViewLayoutCompareChanges' || layout.laysRoomBeforeTheDocument();

		// Where the view stood when a bar was taken hold of, so Escape can put it back. Only the
		// vector view keeps its view in terms that can be put back this simply.
		this.sectionProperties.viewBeforeTheBarDrag = layout.laysRoomBeforeTheDocument()
			? layout.zoomAnchorPoint()
			: null;
		this.listenForEscape(this.sectionProperties.viewBeforeTheBarDrag !== null);
		const initialVerticalCheck = roomBefore
			? layout.canScrollVertical(documentAnchor)
			: layout.viewedRectangle.pY1 >= 0;

		if (initialVerticalCheck) {
			if ((!mirrorX && point.pX >= this.size[0] - scrollProps.usableThickness)
				|| (mirrorX && point.pY <= scrollProps.usableThickness)) {
				if (point.pY > scrollProps.yOffset) {
					this.sectionProperties.clickScrollVertical = true;
					this.map.scrollingIsHandled = true;
					this.containerObject.capturePointerForDrag();
					this.freezeDocumentSize();
					this.quickScrollVertical(point);
					e.stopPropagation(); // Don't propagate to map.
					this.stopPropagating(); // Don't propagate to bound sections.
				}
				else {
					this.sectionProperties.clickScrollVertical = false;
				}
			}
			else {
				this.sectionProperties.clickScrollVertical = false;
			}
		}

		// The same test decides whether the bar is drawn.
		const canScrollH = layout.canScrollHorizontal(documentAnchor);

		if (canScrollH) {
			if (point.pY >= this.size[1] - scrollProps.usableThickness) {
				if ((!mirrorX && point.pX >= scrollProps.xOffset && point.pX <= this.size[0] - scrollProps.horizontalScrollRightOffset)
					|| (mirrorX && point.pX >= scrollProps.xOffset && point.pX >= scrollProps.horizontalScrollRightOffset)) {
					this.sectionProperties.clickScrollHorizontal = true;
					this.map.scrollingIsHandled = true;
					this.containerObject.capturePointerForDrag();
					this.freezeDocumentSize();
					this.quickScrollHorizontal(point);
					e.stopPropagation(); // Don't propagate to map.
					this.stopPropagating(); // Don't propagate to bound sections.
				}
				else {
					this.sectionProperties.clickScrollHorizontal = false;
				}
			}
			else {
				this.sectionProperties.clickScrollHorizontal = false;
			}
		}
	}

	/*
		Escape while a bar is dragged in the vector view puts the view back where it stood when the
		bar was taken hold of, as the user asked to interrupt the scroll. This section is a window
		section, and the container tells only the section a press landed on that a drag was called
		off, so the section listens for the key itself while a bar is held.
	*/
	private readonly onEscapeKey = (event: KeyboardEvent): void => {
		if (event.key !== 'Escape') return;

		const before: cool.SimplePoint | null = this.sectionProperties.viewBeforeTheBarDrag;
		const onABar = this.sectionProperties.clickScrollVertical || this.sectionProperties.clickScrollHorizontal;
		if (!onABar || !before) return;

		event.preventDefault();
		event.stopPropagation();

		this.sectionProperties.clickScrollVertical = false;
		this.sectionProperties.clickScrollHorizontal = false;
		this.sectionProperties.viewAtDragStart = null;
		this.sectionProperties.viewBeforeTheBarDrag = null;
		this.listenForEscape(false);

		app.sectionContainer.cancelDragging();
		app.activeDocument.activeLayout.showAtTheMiddle(before);
	};

	private listenForEscape (listen: boolean): void {
		document.removeEventListener('keydown', this.onEscapeKey, true);
		if (listen) document.addEventListener('keydown', this.onEscapeKey, true);
	}

	public onMouseUp (point: cool.SimplePoint, e: MouseEvent): void {
		window.L.DomUtil.removeClass(document.documentElement, 'prevent-select');
		this.map.scrollingIsHandled = false;
		this.clearQuickScrollTimeout();
		this.unfreezeDocumentSize();

		if (this.sectionProperties.clickScrollVertical) {
			this.containerObject.releasePointerForDrag();
			e.stopPropagation(); // Don't propagate to map.
			this.stopPropagating(); // Don't propagate to bound sections.
			this.sectionProperties.clickScrollVertical = false;
		}
		else if (this.sectionProperties.clickScrollHorizontal) {
			this.containerObject.releasePointerForDrag();
			e.stopPropagation(); // Don't propagate to map.
			this.stopPropagating(); // Don't propagate to bound sections.
			this.sectionProperties.clickScrollHorizontal = false;
		}

		this.sectionProperties.viewAtDragStart = null;
		this.sectionProperties.viewBeforeTheBarDrag = null;
		this.listenForEscape(false);

		if (e.type === 'touchend')
			this.onMouseLeave();
		else
			this.onMouseMove(point, null, e);
	}

	public onClick(point: cool.SimplePoint, e: MouseEvent): void {
		if (this.isAnimating && this.sectionProperties.animatingWheelScrollVertical)
			this.containerObject.stopAnimating();
	}

	private animateScroll(delta: [number, number]): void {
		const lineHeight = this.containerObject.getScrollLineHeight();

		for (let i = 0; i < 2; ++i) {
			if (Math.abs(delta[i]) === 0) continue;

			const sign = delta[i] > 0 ? 1 : -1;
			if (sign !== this.sectionProperties.scrollAnimationDirection[i]) {
				// Stop animation on scroll change direction
				this.sectionProperties.scrollAnimationVelocity[i] = 0;
				this.sectionProperties.scrollAnimationAcc[i] = 0;
				this.sectionProperties.scrollAnimationDirection[i] = sign;
			}

			this.sectionProperties.scrollAnimationDelta[i] =
				lineHeight * ScrollSection.scrollWheelDelta * sign * app.dpiScale;
		}

		if (!this.sectionProperties.animatingScroll) {
			this.sectionProperties.animatingScroll = true;
			this.sectionProperties.lastElapsedTime = 0;
			// We're about to start a duration-less animation, so we need to
			// ensure the animation is reset.
			if (!this.startAnimating({ 'defer': true })) {
				if (this.isAnimating) this.resetAnimation();
				// Another section, such as a zoom, holds the animation. This wheel turn
				// is dropped, and the next one starts the scroll animation again.
				else this.sectionProperties.animatingScroll = false;
			}
		}
	}

	public onMouseWheel (point: cool.SimplePoint, delta: Array<number>, e: WheelEvent): void {
		if (e.ctrlKey) {
			e.preventDefault();
			e.stopImmediatePropagation();
			this.stopPropagating();
			// ZoomControl is itself a window section and receives this same wheel
			// event from the container, so it handles the ctrl+wheel zoom. Nothing
			// more to do here.
			return;
		}

		this.map.fire('closepopups'); // close all popups when scrolling

		if (e.deltaX !== 0)
			e.preventDefault();

		let hscroll = 0, vscroll = 0;
		if (Math.abs(delta[1]) > Math.abs(delta[0])) {
			if (e.shiftKey)
				hscroll = delta[1];
			else
				vscroll = delta[1];
		} else
			hscroll = delta[0];

		let shouldAnimate = this.sectionProperties.animateWheelScroll
			&& !this.sectionProperties.scrollAnimationDisableTimeout;

		// We don't want to animate in the case of touchpad events. There is no
		// completely browser/OS-agnostic way of determining if a wheel event was
		// generated by a touchpad or a mouse-wheel.
		if (shouldAnimate) {
			// Firefox sends line scroll events for the mouse-wheel and pixel events
			// for the touch-pad. If we receive a non-pixel mousewheel scroll, we know
			// that we can rely on this and disable other heuristics that may cause
			// false-positives.
			if (e.deltaMode !== WheelEvent.DOM_DELTA_PIXEL) {
				this.sectionProperties.scrollQuirks = false;
				// Some touchpads with bad drivers generate mousewheel events. In those cases, the
				// line height will be much smaller and we can treat them as a janky touchpad. Not
				// doing so otherwise makes scrolling difficult to control.
				if (Math.abs((e as any).wheelDeltaY) <= 32 && Math.abs((e as any).wheelDeltaX) <= 32)
					shouldAnimate = false;
			} else if (!this.sectionProperties.scrollQuirks)
				shouldAnimate = false;

			if (e.deltaX !== 0 && e.deltaY !== 0) {
				// It's not a mouse-wheel if both components are non-zero. I suppose it's
				// theoretically possible to scroll in both directions at once with a wheel,
				// but very difficult.
				shouldAnimate = false;
			} else if (this.sectionProperties.scrollQuirks) {
				const nowIsAccurate = performance.now() % 1 !== 0;
				const hasFractionalComponent = (e.deltaX % 1 !== 0) || (e.deltaY % 1 !== 0);
				const deltaMaybeDiscrete = Math.abs((e as any).wheelDelta) % 60 === 0;

				if (hasFractionalComponent && (!nowIsAccurate || !deltaMaybeDiscrete)) {
					// Firefox touchpad deltas always seem to have a fractional
					// component on Linux, but this is also true of wheel events for
					// Chrome on Mac.
					// To distinguish Firefox from Chrome, we can use the fact that
					// Firefox performance.now() is rounded to a whole number and that
					// the wheelDelta on Mac will be discrete.
					shouldAnimate = false;
				} else if (nowIsAccurate && !deltaMaybeDiscrete) {
					// In Chrome, performance.now can (and usually does) have a
					// fractional component. We can use this to single it out, then
					// check if the delta is discrete. This would indicate the event
					// was generated by a mouse-wheel.
					shouldAnimate = false;
				}
			}
		}

		hscroll *= app.dpiScale;
		vscroll *= app.dpiScale;

		if (shouldAnimate)
			this.animateScroll([hscroll, vscroll]);
		else {
			this.sectionProperties.animatingScroll = false;

			if (this.sectionProperties.scrollAnimationDisableTimeout)
				clearTimeout(this.sectionProperties.scrollAnimationDisableTimeout);
			this.sectionProperties.scrollAnimationDisableTimeout =
				setTimeout(() => { this.sectionProperties.scrollAnimationDisableTimeout = null; },
					ScrollSection.scrollDirectTimeoutMs);

			this.sectionProperties.scrollWheelDelta[0] += hscroll;
			this.sectionProperties.scrollWheelDelta[1] += vscroll;

			if (!this.isAnimating) this.startAnimating({});
		}
	}
}

}
