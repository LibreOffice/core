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
 * VideoPosterManager gives a video of a presentation a preview image when the user asks for it
 * in the context menu of the video. The engine cannot play a video, so a video without an image
 * shows a placeholder in the tiles, the slide previews and the saved file. This view plays the
 * video for a moment, takes the frame at one second, or at the middle of a shorter video, since
 * the first frame of many videos is black, and sends it to the engine, which keeps the first
 * image it is given for a video. The image changes the document, so it is made only on request.
 */

class VideoPosterManager {
	// The longer side of the image sent, in pixels. A frame of a large video
	// is scaled down to it, so the image stays small in the file.
	public static readonly maxPosterSide = 1280;
	// How long one capture may take before it is given up.
	public static readonly captureTimeoutMs = 15000;

	private _map: any;
	private _presentationInfo: any = null;
	// The videos waiting for their turn, oldest first.
	private _queue: VideoInfo[] = [];
	// The video being captured, or null.
	private _capturing: VideoInfo | null = null;

	constructor(map: any) {
		this._map = map;
		map.on('presentationinfo', this._onPresentationInfo, this);
	}

	// Where in the video the frame is taken, in seconds: one second in, or
	// the middle of a video shorter than two seconds. A video whose length is
	// not known yet gets half a second.
	public static posterTime(duration: number): number {
		if (!Number.isFinite(duration) || duration <= 0) return 0.5;
		return duration < 2 ? duration / 2 : 1;
	}

	// Whether this view takes part at all: an editing view of a presentation
	// or drawing in a browser. The engine stores the image, which a read-only
	// view may not ask for. The apps, mobile and desktop, send a file inside a
	// message rather than as an upload, so they take no part either.
	private _mayCapture(): boolean {
		if (window.ThisIsAnApp) return false;
		const docType = this._map.getDocType();
		if (docType !== 'presentation' && docType !== 'drawing') return false;
		return this._map.isEditMode();
	}

	private _onPresentationInfo(info: any) {
		this._presentationInfo = info;
	}

	// All the videos the presentation info lists, slide and master videos,
	// each once.
	private _videos(): VideoInfo[] {
		const videos: VideoInfo[] = [];
		const seen = new Set<number>();
		const slides = this._presentationInfo?.slides || [];
		for (const slide of slides) {
			for (const list of [slide.videos, slide.masterVideos]) {
				for (const video of list || []) {
					if (seen.has(video.id)) continue;
					seen.add(video.id);
					videos.push(video);
				}
			}
		}
		return videos;
	}

	// The video with this id as the latest presentation info describes it.
	private _videoOf(id: number): VideoInfo | undefined {
		return this._videos().find((video) => video.id === id);
	}

	// Whether this view can make the image of the video with this id: the
	// video has none yet, and this browser plays its kind of video.
	public canGenerate(id: number): boolean {
		if (!this._mayCapture()) return false;
		const video = this._videoOf(id);
		if (!video || video.hasPoster) return false;
		return !video.mimeType || VideoPosterManager.canPlay(video.mimeType);
	}

	// Makes the image of the video with this id and sends it to the engine.
	// A video already waiting or being captured is taken once.
	public generate(id: number) {
		if (!this.canGenerate(id)) return;
		if (this._capturing?.id === id) return;
		if (this._queue.some((video) => video.id === id)) return;
		const video = this._videoOf(id);
		if (!video) return;
		this._queue.push(video);
		this._next();
	}

	// Whether this browser plays the kind of video. The engine does not know
	// the kind, so the server names it by the file.
	public static canPlay(mimeType: string): boolean {
		const video = document.createElement('video');
		return video.canPlayType(mimeType) !== '';
	}

	private _next() {
		if (this._capturing) return;
		const video = this._queue.shift();
		if (!video) return;
		this._capturing = video;
		this.captureFrame(video.url, { width: video.width, height: video.height })
			.catch(() => null)
			.then((blob: Blob | null) => {
				this._capturing = null;
				this._send(video.id, blob);
				this._next();
			});
	}

	// Sends the image, unless another view gave the video one meanwhile, or
	// this view may no longer change the document. The user asked for the
	// image, so a frame that could not be taken is reported.
	private _send(id: number, blob: Blob | null) {
		if (!this._mayCapture()) return;
		const current = this._videoOf(id);
		if (!current || current.hasPoster) return;
		if (!blob) {
			this._map.uiManager.showSnackbar(
				_('The preview image could not be made from this video.'),
			);
			return;
		}
		const file = new File([blob], 'poster-' + String(id) + '.jpg', {
			type: 'image/jpeg',
		});
		this._map.fire('videoposter', { file: file, id: id });
	}

	/*
		The size of the poster of a video and the place of the video's frame in it, in pixels.
	*/
	public static posterLayout(
		videoWidth: number,
		videoHeight: number,
		boxWidth: number,
		boxHeight: number,
	): {
		width: number;
		height: number;
		frame: { x: number; y: number; width: number; height: number };
	} {
		const videoAspect = videoWidth / videoHeight;
		const boxAspect =
			boxWidth > 0 && boxHeight > 0 ? boxWidth / boxHeight : videoAspect;
		// Bars at the sides where the box is wider than the frame, above and below otherwise.
		const barsAtTheSides = boxAspect >= videoAspect;
		const fullWidth = barsAtTheSides ? videoHeight * boxAspect : videoWidth;
		const fullHeight = barsAtTheSides ? videoHeight : videoWidth / boxAspect;
		const scale = Math.min(
			1,
			VideoPosterManager.maxPosterSide / Math.max(fullWidth, fullHeight),
		);
		const width = Math.max(1, Math.round(fullWidth * scale));
		const height = Math.max(1, Math.round(fullHeight * scale));
		const frameWidth =
			barsAtTheSides ? Math.max(1, Math.round(height * videoAspect)) : width;
		const frameHeight =
			barsAtTheSides ? height : Math.max(1, Math.round(width / videoAspect));
		return {
			width: width,
			height: height,
			frame: {
				x: Math.floor((width - frameWidth) / 2),
				y: Math.floor((height - frameHeight) / 2),
				width: frameWidth,
				height: frameHeight,
			},
		};
	}

	// The frame of the video at the poster time, as a JPEG at the shape of
	// the video's box, no larger than maxPosterSide, or null when the video
	// cannot be played here or takes too long. The box is the size the video
	// has on the slide, in any unit, since only its shape matters.
	public captureFrame(
		url: string,
		box: { width: number; height: number } = { width: 0, height: 0 },
	): Promise<Blob | null> {
		return new Promise<Blob | null>((resolve) => {
			const video = document.createElement('video');
			video.muted = true;
			video.playsInline = true;
			video.preload = 'auto';
			// A same-origin video needs no permission to be drawn; a cross
			// origin one is drawable only with the server's consent.
			if (new URL(url, location.href).origin !== location.origin)
				video.crossOrigin = 'anonymous';

			let done = false;
			const finish = (blob: Blob | null) => {
				if (done) return;
				done = true;
				app.timerRegistry.clearTimeout(timer);
				video.removeAttribute('src');
				video.load();
				resolve(blob);
			};
			const timer = app.timerRegistry.setTimeout(
				'videoposter',
				() => finish(null),
				VideoPosterManager.captureTimeoutMs,
			);

			video.addEventListener('error', () => finish(null));
			video.addEventListener('loadedmetadata', () => {
				if (video.videoWidth === 0 || video.videoHeight === 0) {
					finish(null);
					return;
				}
				video.currentTime = VideoPosterManager.posterTime(video.duration);
			});
			video.addEventListener('seeked', () => {
				if (video.readyState < HTMLMediaElement.HAVE_CURRENT_DATA) {
					video.addEventListener(
						'loadeddata',
						() => this._draw(video, box, finish),
						{
							once: true,
						},
					);
					return;
				}
				this._draw(video, box, finish);
			});
			video.src = url;
		});
	}

	private _draw(
		video: HTMLVideoElement,
		box: { width: number; height: number },
		finish: (blob: Blob | null) => void,
	) {
		const layout = VideoPosterManager.posterLayout(
			video.videoWidth,
			video.videoHeight,
			box.width,
			box.height,
		);
		const canvas = document.createElement('canvas');
		canvas.width = layout.width;
		canvas.height = layout.height;
		try {
			const context = canvas.getContext('2d');
			if (!context) {
				finish(null);
				return;
			}
			// The bars beside the frame are black, as a player shows them.
			context.fillStyle = '#000000';
			context.fillRect(0, 0, canvas.width, canvas.height);
			const frame = layout.frame;
			context.drawImage(video, frame.x, frame.y, frame.width, frame.height);
			// A frame of a video from another origin cannot be read back.
			canvas.toBlob((blob) => finish(blob), 'image/jpeg', 0.85);
		} catch (error) {
			finish(null);
		}
	}
}
