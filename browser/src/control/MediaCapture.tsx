/* -*- Mode: JavaScript; js-indent-level: 8; fill-column: 100 -*- */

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
 * Records the camera or the microphone in the browser and inserts the recording into the document
 * as a media object, through the same upload as a local multimedia file.
 */

type MediaRecordingKind = 'camera' | 'audio';

// A muted live view of a stream, or of nothing yet when stream is null. It stays silent, so the
// user does not hear their own microphone played back.
function mediaCaptureLiveVideo(
  stream: MediaStream | null,
  className: string,
): HTMLVideoElement {
  const video = (<video class={className} />) as HTMLVideoElement;
  video.muted = true;
  video.autoplay = true;
  video.playsInline = true;
  if (stream) video.srcObject = stream;
  return video;
}

// A dark area for a live video that shows message until the video plays. It is on screen at
// once, while the browser still asks for permission and starts the camera.
function mediaCaptureStage(
  video: HTMLVideoElement,
  message: string,
): HTMLElement {
  const stage = (
    <div class="media-capture-stage">
      <span class="media-capture-stage-message" role="status">
        {message}
      </span>
      {video}
    </div>
  );
  video.addEventListener('playing', () => stage.classList.add('live'));
  return stage;
}

// Shows text in place of the video of a stage.
function mediaCaptureStageMessage(stage: HTMLElement, text: string): void {
  stage.classList.remove('live');
  (
    stage.querySelector('.media-capture-stage-message') as HTMLElement
  ).textContent = text;
}

// The local date and time as 2026-11-12-14-05-09, for the name of an inserted file.
function mediaCaptureTimestamp(): string {
  const now = new Date();
  const parts = [
    now.getMonth() + 1,
    now.getDate(),
    now.getHours(),
    now.getMinutes(),
    now.getSeconds(),
  ];
  return (
    now.getFullYear() +
    '-' +
    parts.map((part) => String(part).padStart(2, '0')).join('-')
  );
}

// Whether a page around this one may block the devices without this page knowing it. Only Chromium
// reports the policy that the embedding page sets, and only a page in a frame has one.
function mediaCaptureEmbeddingPolicyUnknown(): boolean {
  return !(document as any).featurePolicy && window.parent !== window;
}

// The message for a capture that could not start, by the name of the error the browser raised.
// NotAllowedError comes from the user declining the prompt, from a permission blocked earlier in
// the site settings, or from an embedding page that does not allow the device, so the message says
// where to allow it. A camera recording also records sound, so it needs both devices.
function mediaCaptureFailureMessage(
  name: string,
  kind: MediaRecordingKind,
): string {
  const camera = kind === 'camera';
  switch (name) {
    case 'NotAllowedError':
      // Where the policy is known, a recording it blocks is not offered, so the error comes from
      // the user or the site settings. Elsewhere it may also come from the integration, which only
      // an administrator can change.
      if (mediaCaptureEmbeddingPolicyUnknown())
        return camera ?
            _(
              'The camera or the microphone cannot be used here. Allow them for this site in the browser. If they are already allowed, ask your administrator to enable recording.',
            )
          : _(
              'The microphone cannot be used here. Allow it for this site in the browser. If it is already allowed, ask your administrator to enable recording.',
            );
      return camera ?
          _(
            'Access to the camera or the microphone is blocked. Allow it in the browser site settings and try again.',
          )
        : _(
            'Access to the microphone is blocked. Allow it in the browser site settings and try again.',
          );
    case 'NotFoundError':
      return camera ?
          _(
            'No camera or no microphone was found. Recording the camera needs both.',
          )
        : _('No microphone was found.');
    case 'NotReadableError':
      return camera ?
          _(
            'The camera or the microphone could not be started. Another application may be using it.',
          )
        : _(
            'The microphone could not be started. Another application may be using it.',
          );
    default:
      return _('The recording could not be started.');
  }
}

function mediaCaptureFailed(error: unknown, kind: MediaRecordingKind): void {
  const name = error instanceof DOMException ? error.name : '';
  const message = mediaCaptureFailureMessage(name, kind);
  app.console.warn(message, error);
  app.map.fire('error', { msg: message, critical: false });
}

// Whether the Permissions Policy lets this page use a device feature such as 'camera'. Only
// Chromium reports the policy, so other browsers count as allowing it.
function mediaCaptureAllowedByPolicy(feature: string): boolean {
  const policy = (document as any).featurePolicy;
  return !policy || policy.allowsFeature(feature);
}

// Saves a file to the user's computer through the browser's download.
function mediaCaptureSave(file: File): void {
  const url = URL.createObjectURL(file);
  const link = (<a href={url} download={file.name} />) as HTMLAnchorElement;
  document.body.appendChild(link);
  link.click();
  link.remove();
  // The download has started by then, so the URL can go.
  app.timerRegistry.setTimeout(
    'mediarecording-save',
    () => URL.revokeObjectURL(url),
    10000,
  );
}

// Tells the user why a recording was not inserted and offers to save it, so it is not lost.
function mediaCaptureOfferSave(file: File, reason: string): void {
  app.map.uiManager.showConfirmModal(
    'media-recording-not-inserted',
    _('Recording not inserted'),
    reason + ' ' + _('Save the recording to this computer to keep it.'),
    _('Save Recording'),
    () => mediaCaptureSave(file),
  );
}

function mediaCaptureButton(
  text: string,
  onClick: () => void,
  primary: boolean = false,
): HTMLElement {
  return (
    <button
      type="button"
      class={primary ? 'button button-primary' : 'button'}
      onClick={onClick}
    >
      {text}
    </button>
  );
}

class MediaRecording {
  private static current: MediaRecording | null = null;

  private kind: MediaRecordingKind;
  private stream: MediaStream | null = null;
  private recorder: MediaRecorder | null = null;
  private chunks: Blob[] = [];
  private discarded: boolean = false;
  // Set once a stop is requested. The recorder delivers its last data later and then fires stop.
  private stopping: boolean = false;
  // Set when the recorder reported an error. It still fires stop with the data recorded so far.
  private failed: boolean = false;

  private panel: HTMLElement | null = null;
  private timeLabel: HTMLElement | null = null;
  private stateLabel: HTMLElement | null = null;
  private discardButton: HTMLButtonElement | null = null;
  private pauseButton: HTMLButtonElement | null = null;
  private stopButton: HTMLButtonElement | null = null;
  private cameraPreview: HTMLVideoElement | null = null;

  // Recorded time so far without the pauses, and when the running stretch began.
  private elapsedMs: number = 0;
  private runningSince: number = 0;
  private clockTimer: ReturnType<typeof setInterval> | null = null;

  private constructor(kind: MediaRecordingKind) {
    this.kind = kind;
  }

  public static isSupported(): boolean {
    return (
      typeof MediaRecorder !== 'undefined' &&
      !!navigator.mediaDevices &&
      typeof navigator.mediaDevices.getUserMedia === 'function'
    );
  }

  // Whether to offer the given kind of recording, or any kind when kind is undefined. The apps do
  // not grant the camera or the microphone to their web view yet, so only the browser offers it
  // for now. Both kinds record sound, so both need the microphone.
  public static isAvailable(kind?: MediaRecordingKind): boolean {
    return (
      !window.ThisIsAnApp &&
      MediaRecording.isSupported() &&
      mediaCaptureAllowedByPolicy('microphone') &&
      (kind !== 'camera' || mediaCaptureAllowedByPolicy('camera'))
    );
  }

  public static async start(kind: MediaRecordingKind): Promise<void> {
    if (MediaRecording.current) {
      MediaRecording.current.panel?.focus();
      return;
    }

    if (!MediaRecording.isSupported()) {
      app.map.fire('error', {
        msg: _('This browser cannot make recordings here.'),
        critical: false,
      });
      return;
    }

    const recording = new MediaRecording(kind);
    MediaRecording.current = recording;
    try {
      await recording.begin();
    } catch (error) {
      recording.cleanUp();
      // Discarding while the browser still asks for permission is the user's choice, so it ends
      // quietly.
      if (!recording.discarded) mediaCaptureFailed(error, kind);
    }
  }

  private async begin(): Promise<void> {
    const hasVideo = this.kind === 'camera';

    // The panel is up while the browser asks for permission, which can take a few seconds.
    this.showPanel();

    const stream = await navigator.mediaDevices.getUserMedia({
      video: hasVideo,
      audio: true,
    });
    this.stream = stream;
    this.endIfDiscarded();
    if (this.cameraPreview) this.cameraPreview.srcObject = stream;

    const mimeType = MediaRecording.pickMimeType(hasVideo);
    this.recorder = new MediaRecorder(stream, mimeType ? { mimeType } : {});
    this.recorder.addEventListener('dataavailable', (e: BlobEvent) => {
      if (e.data.size > 0) this.chunks.push(e.data);
    });
    this.recorder.addEventListener('error', (e: Event) => {
      this.failed = true;
      app.console.warn('The recording failed', (e as ErrorEvent).error);
    });
    this.recorder.addEventListener('stop', () => this.finish());

    // A camera or microphone that goes away, for example when it is unplugged, ends the recording
    // like the stop button does.
    for (const track of stream.getTracks())
      track.addEventListener('ended', () => this.stop());

    if (this.pauseButton) this.pauseButton.disabled = false;
    if (this.stopButton) {
      this.stopButton.disabled = false;
      this.stopButton.focus();
    }

    this.recorder.start(1000);
    this.runningSince = Date.now();
    this.panel?.classList.remove('starting');
    this.updateStateLabel();
    this.clockTimer = app.timerRegistry.setInterval(
      'mediarecording-clock',
      () => this.updateClock(),
      500,
    );
    this.updateClock();
  }

  private static pickMimeType(hasVideo: boolean): string {
    const candidates =
      hasVideo ?
        [
          'video/webm;codecs=vp9,opus',
          'video/webm;codecs=vp8,opus',
          'video/webm',
          'video/mp4',
        ]
      : [
          'audio/webm;codecs=opus',
          'audio/ogg;codecs=opus',
          'audio/webm',
          'audio/mp4',
        ];
    for (const candidate of candidates) {
      if (MediaRecorder.isTypeSupported(candidate)) return candidate;
    }
    return '';
  }

  private static extensionFor(mimeType: string): string {
    if (mimeType.endsWith('/mp4'))
      return mimeType.startsWith('audio') ? 'm4a' : 'mp4';
    if (mimeType.endsWith('/ogg')) return 'ogg';
    return 'webm';
  }

  private togglePause(): void {
    if (!this.recorder || !this.pauseButton) return;

    if (this.recorder.state === 'recording') {
      this.recorder.pause();
      this.elapsedMs += Date.now() - this.runningSince;
      this.pauseButton.textContent = _('Resume');
      this.panel?.classList.add('paused');
      this.updateStateLabel();
    } else if (this.recorder.state === 'paused') {
      this.recorder.resume();
      this.runningSince = Date.now();
      this.pauseButton.textContent = _('Pause');
      this.panel?.classList.remove('paused');
      this.updateStateLabel();
    }
    this.updateClock();
  }

  // Ends the recording once. A recorder that exists has started, so when it is inactive its stop
  // event is still to come and inserts the recording.
  private stop(): void {
    if (this.stopping) return;
    this.stopping = true;
    // A disabled button loses the focus to the page body, so the panel takes it over and hands it
    // back to the document when it closes.
    if (this.panel?.contains(document.activeElement)) this.panel.focus();
    for (const button of [
      this.discardButton,
      this.pauseButton,
      this.stopButton,
    ])
      if (button) button.disabled = true;

    if (!this.recorder) this.cleanUp();
    else if (this.recorder.state !== 'inactive') this.recorder.stop();
  }

  private discard(): void {
    this.discarded = true;
    this.stop();
  }

  // Ends the start of a recording that the user discarded while the browser was still asking for
  // permission.
  private endIfDiscarded(): void {
    if (this.discarded) throw new Error('The recording was discarded');
  }

  private finish(): void {
    const mimeType = this.recorder?.mimeType || 'video/webm';
    const chunks = this.chunks;
    const discarded = this.discarded;
    const failed = this.failed;
    this.cleanUp();

    if (discarded) return;

    if (chunks.length === 0) {
      app.map.fire('error', {
        msg:
          failed ?
            _('The recording failed before anything was recorded.')
          : _('Nothing was recorded.'),
        critical: false,
      });
      return;
    }

    // The data recorded before the error is inserted, so the user keeps what they recorded.
    if (failed)
      app.map.fire('error', {
        msg: _(
          'The recording stopped because of an error. The part recorded so far was inserted.',
        ),
        critical: false,
      });

    const type = mimeType.split(';')[0];
    const name =
      _('Recording') +
      ' ' +
      mediaCaptureTimestamp() +
      '.' +
      MediaRecording.extensionFor(type);
    const file = new File(chunks, name, { type });
    app.map.fire('insertmultimedia', {
      file: file,
      onUploadFailed: (message: string) => mediaCaptureOfferSave(file, message),
    });
  }

  private cleanUp(): void {
    if (this.clockTimer) app.timerRegistry.clearInterval(this.clockTimer);
    this.clockTimer = null;

    if (this.stream) {
      for (const track of this.stream.getTracks()) track.stop();
    }
    this.stream = null;

    // Focus goes back to the document when it was in the panel, so the keyboard keeps working.
    const panelHadFocus =
      !!this.panel && this.panel.contains(document.activeElement);
    this.panel?.remove();
    this.panel = null;
    if (panelHadFocus) app.map.focus();

    this.recorder = null;
    this.chunks = [];
    if (MediaRecording.current === this) MediaRecording.current = null;
  }

  private updateStateLabel(): void {
    if (!this.stateLabel) return;
    if (this.recorder?.state === 'paused')
      this.stateLabel.textContent = _('Paused');
    else
      this.stateLabel.textContent =
        this.kind === 'camera' ? _('Recording video') : _('Recording audio');
  }

  private updateClock(): void {
    if (!this.timeLabel || !this.recorder) return;
    let ms = this.elapsedMs;
    if (this.recorder?.state === 'recording')
      ms += Date.now() - this.runningSince;
    const seconds = Math.floor(ms / 1000);
    this.timeLabel.textContent =
      Math.floor(seconds / 60) + ':' + String(seconds % 60).padStart(2, '0');
  }

  private showPanel(): void {
    const pauseButton = mediaCaptureButton(_('Pause'), () =>
      this.togglePause(),
    ) as HTMLButtonElement;
    const stopButton = mediaCaptureButton(
      _('Stop and Insert'),
      () => this.stop(),
      true,
    ) as HTMLButtonElement;
    // Pausing and stopping wait until the recording runs.
    pauseButton.disabled = true;
    stopButton.disabled = true;
    this.pauseButton = pauseButton;
    this.stopButton = stopButton;

    let stage: HTMLElement | null = null;
    if (this.kind === 'camera') {
      this.cameraPreview = mediaCaptureLiveVideo(null, 'mirrored');
      stage = mediaCaptureStage(
        this.cameraPreview,
        _('Starting the camera...'),
      );
    }

    const discardButton = mediaCaptureButton(_('Discard'), () =>
      this.discard(),
    ) as HTMLButtonElement;
    this.discardButton = discardButton;
    const panel = (
      <div
        class="media-capture-panel media-recording-panel starting"
        role="region"
        aria-label={_('Recording')}
        tabindex="-1"
      >
        {stage}
        <div class="media-recording-status">
          <span class="media-recording-dot" aria-hidden="true" />
          <span
            class="media-recording-state"
            role="status"
            ref={(el: HTMLElement) => (this.stateLabel = el)}
          />
          <span
            class="media-recording-time"
            role="timer"
            ref={(el: HTMLElement) => (this.timeLabel = el)}
          >
            {_('Starting...')}
          </span>
        </div>
        <div class="media-capture-buttons">
          {discardButton}
          {pauseButton}
          {stopButton}
        </div>
      </div>
    );
    document.body.appendChild(panel);
    this.panel = panel;
    discardButton.focus();
  }
}
