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

declare var SlideShow: any;

class VideoRenderInfo extends AnimatedContentRenderInfo {
	public videoElement: HTMLVideoElement;
	public playing: boolean;
	public ended: boolean;
	// True while the video plays muted only because the browser refused to start it with sound.
	private mutedToStart = false;
	private readonly restoreSoundHandler = this.restoreSound.bind(this);
	// The click or key press that last gave the sound back.
	private soundRestoringEvent: Event = null;
	private presentedFrames = 0;
	// The handle of the frame callback asked for last, or null when none is waiting.
	private frameCallback: number = null;

	private sId: string;
	private slideRenderer: SlideRenderer;

	public setup(
		sId: string,
		slideRenderer: SlideRenderer,
		videoInfo: VideoInfo,
	): void {
		this.sId = sId;
		this.slideRenderer = slideRenderer;

		const video = document.createElement('video');
		video.playsInline = true;
		video.crossOrigin = 'anonymous';
		video.loop = videoInfo.loop;
		video.muted = videoInfo.mute;

		video.addEventListener(
			'playing',
			() => {
				this.playing = true;
				this.ended = false;
				this.slideRenderer.notifyVideoStarted(this.sId);
			},
			true,
		);

		video.addEventListener(
			'pause',
			() => {
				this.playing = false;
				this.slideRenderer.notifyVideoEnded(this.sId);
			},
			true,
		);

		video.addEventListener(
			'ended',
			() => {
				this.playing = false;
				this.ended = true;
				this.slideRenderer.notifyVideoEnded(this.sId);
			},
			true,
		);

		video.src = videoInfo.url;
		this.videoElement = video;
		this.watchFrames();
	}

	private watchFrames(): void {
		if (!this.videoElement.requestVideoFrameCallback) return;
		this.frameCallback = this.videoElement.requestVideoFrameCallback(
			(_now, metadata) => {
				this.presentedFrames = metadata.presentedFrames;
				this.watchFrames();
			},
		);
	}

	// A browser that cannot report video frames gives a new count on every call.
	public getPresentedFrames(): number {
		if (!this.videoElement.requestVideoFrameCallback) ++this.presentedFrames;
		return this.presentedFrames;
	}

	public load(): void {
		this.videoElement.load();
	}

	// Whether the media has a picture. Audio has none, and neither has a video before its size is
	// known.
	public get hasPicture(): boolean {
		return (
			this.videoElement.videoWidth > 0 && this.videoElement.videoHeight > 0
		);
	}

	public play(reset: boolean = true): void {
		if (reset) this.videoElement.currentTime = 0;
		this.videoElement.play().catch(this.onPlayRefused.bind(this));
	}

	// A browser starts a video with sound only after the viewer has clicked or pressed a key in
	// the page, so play muted for now and give the sound back at the next click or key press.
	private onPlayRefused(error: DOMException): void {
		// Playing muted is the only fallback, so a refusal of a muted video ends here.
		if (error.name !== 'NotAllowedError' || this.videoElement.muted) {
			app.console.debug('VideoRenderInfo.play: ' + error.message);
			return;
		}
		this.mutedToStart = true;
		this.videoElement.muted = true;
		const canvasWindow = this.slideRenderer.canvasWindow;
		// Capture, because the slideshow stops its clicks and keys from bubbling.
		canvasWindow.addEventListener('click', this.restoreSoundHandler, true);
		canvasWindow.addEventListener('keydown', this.restoreSoundHandler, true);
		this.videoElement.play().catch(this.onPlayRefused.bind(this));
	}

	private restoreSound(event?: Event): void {
		const canvasWindow = this.slideRenderer.canvasWindow;
		canvasWindow.removeEventListener('click', this.restoreSoundHandler, true);
		canvasWindow.removeEventListener('keydown', this.restoreSoundHandler, true);
		if (!this.mutedToStart) return;
		this.mutedToStart = false;
		this.videoElement.muted = false;
		this.soundRestoringEvent = event || null;
	}

	public pause(): void {
		app.console.debug('VideoRenderInfo.pause');
		this.videoElement.pause();
	}

	public stop(): void {
		this.pause();
		this.videoElement.currentTime = 0;
	}

	public playFrom(seconds: number): void {
		this.videoElement.currentTime = seconds;
		this.videoElement.play().catch(this.onPlayRefused.bind(this));
	}

	public handleUserClick(event?: Event): boolean {
		const restoresSound =
			this.mutedToStart || (!!event && event === this.soundRestoringEvent);
		if (this.mutedToStart) this.restoreSound(event);
		// The click that gives the sound back leaves a playing video playing.
		if (restoresSound && this.playing) return false;
		this.handleClick();
		return true;
	}

	public handleClick(): void {
		if (this.playing) {
			this.pause();
		} else if (this.ended) {
			this.play(true);
		} else {
			this.play(false);
		}
	}

	// Dropping the source stops the download and frees the buffer. It also drops the pause
	// event still waiting to be sent, so the slide renderer is told here that the video
	// stopped.
	public deleteResources(context: RenderContext) {
		if (this.frameCallback !== null)
			this.videoElement.cancelVideoFrameCallback(this.frameCallback);
		this.frameCallback = null;
		this.pause();
		this.videoElement.removeAttribute('src');
		this.videoElement.load();
		this.playing = false;
		this.slideRenderer.notifyVideoEnded(this.sId);
		this.restoreSound();
		super.deleteResources(context);
	}
}

class VideoRenderer2d extends AnimatedContentRenderer2d {
	public prepare(
		videoInfo: VideoInfo,
		docWidth: number,
		docHeight: number,
	): void {
		const video = new VideoRenderInfo();
		video.setup(this.sId, this._slideRenderer, videoInfo);
		video.pos2d = this.getDocumentPositions(
			videoInfo.x,
			videoInfo.y,
			videoInfo.width,
			videoInfo.height,
			docWidth,
			docHeight,
		);
		this.info = video;
		this.infoId = videoInfo.id;
	}

	// Media without a picture draws nothing, so the slide's own image of it stays visible.
	protected getDrawable(): CanvasImageSource | null {
		const video = this.info as VideoRenderInfo;
		return video.hasPicture ? video.videoElement : null;
	}

	// A video shows a frame once it holds the picture of its current time.
	public currentFrame(): ContentFrame | null {
		const video = this.info as VideoRenderInfo;
		if (!video || !video.hasPicture) return null;
		const element = video.videoElement;
		if (element.readyState < HTMLMediaElement.HAVE_CURRENT_DATA) return null;
		return { source: element, edges: video.pos2d, mirror: video.mirror };
	}
}

class VideoRendererGl extends AnimatedContentRendererGl {
	// WebGL reads the raw decoded video frame and ignores any rotation
	// recorded in the container (for example the display matrix that
	// phone-recorded videos carry), so a video whose frames are stored
	// sideways would end up sideways in the texture too. A 2D canvas
	// context applies that rotation when it draws a video frame, so the
	// frame is normalized through one before it is uploaded as a texture.
	private frameCanvas: HTMLCanvasElement;
	private frameContext: CanvasRenderingContext2D;

	public prepare(videoInfo: VideoInfo, docWidth: number, docHeight: number) {
		const video = new VideoRenderInfo();
		video.setup(this.sId, this._slideRenderer, videoInfo);
		video.replaceTexture(this._context, this.initTexture());
		video.pos2d = this.getDocumentPositions(
			videoInfo.x,
			videoInfo.y,
			videoInfo.width,
			videoInfo.height,
			docWidth,
			docHeight,
		);
		video.replaceVao(
			this._context,
			this.setupRectangleInDocumentPositions(
				videoInfo.x,
				videoInfo.y,
				videoInfo.width,
				videoInfo.height,
				docWidth,
				docHeight,
			),
		);
		this.info = video;
		this.infoId = videoInfo.id;
	}

	protected placeholderPixel(): Uint8Array {
		return new Uint8Array([0, 0, 255, 255]); // opaque blue
	}

	protected getDrawable(): TexImageSource | null {
		const video = this.info as VideoRenderInfo;
		// Keep returning the current decoded frame once playback has started,
		// including after the video ends, so the final frame stays on screen
		// instead of the slide's own still image showing through underneath.
		// Media without a picture, such as audio, leaves that still image in place.
		if (video.videoElement.currentTime <= 0 || !video.hasPicture) return null;
		return this.getOrientedFrame(video.videoElement);
	}

	public currentFrame(): ContentFrame | null {
		const video = this.info as VideoRenderInfo;
		if (!video) return null;
		const source = this.getDrawable();
		if (!source) return null;
		return { source, edges: video.pos2d, mirror: video.mirror };
	}

	private getOrientedFrame(video: HTMLVideoElement): HTMLCanvasElement {
		if (!this.frameCanvas) {
			this.frameCanvas = document.createElement('canvas');
			this.frameContext = this.frameCanvas.getContext('2d');
		}

		if (
			this.frameCanvas.width !== video.videoWidth ||
			this.frameCanvas.height !== video.videoHeight
		) {
			this.frameCanvas.width = video.videoWidth;
			this.frameCanvas.height = video.videoHeight;
		}

		this.frameContext.drawImage(video, 0, 0);
		return this.frameCanvas;
	}
}

function makeVideoRenderer(
	sId: string,
	context: RenderContext,
	slideRenderer: SlideRenderer,
): AnimatedContentRenderer {
	return context.is2dGl() ?
			new VideoRenderer2d(sId, context, slideRenderer)
		:	new VideoRendererGl(sId, context, slideRenderer);
}
