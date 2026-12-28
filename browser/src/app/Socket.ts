/* -*- js-indent-level: 8; fill-column: 100 -*- */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */
/* eslint-disable @typescript-eslint/no-empty-function */

class Socket {
	// Close status for a connection that the browser ends on purpose, for example because the
	// user closed the document.
	private static readonly UserExitCode: number = 4000;
	private static readonly MaxTokenRequests: number = 10;
	// A host that renews the token with the same expiry is asked again at most this often.
	private static readonly MinTokenRequestDelayMs: number = 30 * 1000;
	private static readonly TokenRequestIntervalMs: number = 2 * 60 * 1000;
	private ProtocolVersionNumber: string = '0.1';
	private ReconnectCount: number = 0;
	private WasShownLimitDialog: boolean = false;
	public WSDServer: WSDServerInfo = {
		Id: '',
		Version: '',
		Hash: '',
		Protocol: '',
		Options: '',
	};
	private IndirectSocketReconnectCount: number = 0;
	// Runs while the document is being handed to another server. See beginMigration.
	private _migrationTimer: TimeoutHdl | undefined;
	// Runs from the loss of the connection until the user is told of it, or null.
	private _connectionLostTimer: TimeoutHdl | null = null;
	private _initialConnectRetries: number = 0;
	// Once the compact /cool/ws URL has failed to connect and we have dropped
	// back to the legacy /cool/<doc>/ws URL, stay on the legacy URL for the
	// rest of the session.
	private _forceLegacyWsUrl: boolean = false;
	private _connectCount: number = 0;

	/// Whether Trace Event recording is enabled or not. ("Enabled" here means whether it can be
	/// turned on (and off again), not whether it is on.)
	private enableTraceEventLogging: boolean = false;

	// Will be set from lokitversion message
	private TunnelledDialogImageCacheSize: number = 0;

	public _map: MapInterface;
	private _msgQueue: MessageInterface[];
	private _delayedMessages: DelayedMessageInterface[];
	private _slurpQueue: SlurpMessageEvent[];
	private _handlingDelayedMessages: boolean;
	private _inLayerTransaction: boolean;
	private _slurpDuringTransaction: boolean;
	private _accessTokenExpireTimeout: TimeoutHdl | undefined;
	private _accessTokenExpireWarningCount: number = 0;
	private _accessTokenExpiry: number = 0;
	private _reconnecting: boolean;
	// External-content (linked graphics etc.) held back pending consent.
	private _externalLinksDisabled: boolean = false;
	private _externalLinksListening: boolean = false;
	private _externalLinksShown: boolean = false;
	private _linkedFilesAsked: boolean = false;
	private _slurpTimer: TimeoutHdl | undefined;
	private _renderEventTimer: TimeoutHdl | undefined;
	private _renderEventTimerStart: DOMHighResTimeStamp | undefined;
	private _slurpTimerDelay: number | undefined;
	private _slurpTimerLaunchTime: number | undefined;
	private timer: ReturnType<typeof setInterval> | undefined;
	private workers: Worker[] = [];
	private workerMessageHandlers: Map<string, any> = new Map();
	private workerErrorHandlers: any[] = [];
	public threadLocalLoggingLevelToggle: boolean;

	private socket?: SockInterface;
	public traceEvents: TraceEvents;

	constructor(map: MapInterface) {
		window.app.console.debug('socket.initialize:');
		this._map = map;
		this._slurpQueue = [];
		this._msgQueue = [];
		this._delayedMessages = [];
		this._handlingDelayedMessages = false;
		this._inLayerTransaction = false;
		this._slurpDuringTransaction = false;
		this.threadLocalLoggingLevelToggle = false;
		this._accessTokenExpireTimeout = undefined;
		this._reconnecting = false;
		this._slurpTimer = undefined;
		this._renderEventTimer = undefined;
		this._renderEventTimerStart = undefined;
		this._slurpTimerDelay = undefined;
		this._slurpTimerLaunchTime = undefined;
		this.timer = undefined;
		this.socket = undefined;
		this.traceEvents = new TraceEvents(this);

		const hasWorkerSupport = !!window.Worker;
		const isMobileApp = window.ThisIsAnApp && !window.mode.isCODesktop();
		const workerUrl =
			hasWorkerSupport && !isMobileApp ? this.taskWorkerUrl() : '';
		if (workerUrl) {
			window.app.console.info('Creating TaskWorkers');
			for (let i = 0; i < 4; ++i) {
				try {
					this.workers.push(new Worker(workerUrl));
					this.workers[i].addEventListener('message', (e: any) =>
						this.onWorkerMessage(e),
					);
					this.workers[i].addEventListener('error', (e: any) =>
						this.onWorkerError(e),
					);
				} catch (e) {
					this.onWorkerError(e);
					break;
				}
			}
		}
	}

	// A worker must load from the frame's origin. On a remote page, only the app's
	// TaskWorker.js is used, as coolwsd's may be another version than the page.
	private taskWorkerUrl(): string {
		const url = app.LOUtil.getURL('/src/app/TaskWorker.js');

		// Windows serves the app's files on the frame's origin, under "/coollocal/bundled/".
		// Qt uses "coollocal://", so this would be false for Qt.
		const isServedHere = url.startsWith(location.origin + '/');
		if (window.codaRemotePage && !isServedHere) {
			window.app.console.info('No TaskWorkers on this remote page');
			return '';
		}

		return url;
	}

	public getTaskWorkers(): Worker[] {
		return this.workers.slice();
	}

	public setTaskHandler(message: string, callback: any) {
		if (this.workerMessageHandlers.has(message))
			window.app.console.warn(
				'Duplicate task handler for ' + message,
				callback,
			);
		this.workerMessageHandlers.set(message, callback);
	}

	public addTaskErrorHandler(callback: any) {
		this.workerErrorHandlers.push(callback);
	}

	private onWorkerMessage(e: any) {
		const callback = this.workerMessageHandlers.get(e.data.message);
		if (!callback) {
			window.app.console.warn('Unhandled worker message', e);
			return;
		}

		callback(e);
	}

	private onWorkerError(e: any) {
		if (e) window.app.console.error('Worker-related error encountered', e);
		while (this.workers.length) {
			const worker = this.workers.shift();
			if (!worker) continue;
			try {
				worker.terminate();
			} catch (e) {
				window.app.console.error('Error terminating worker thread', e);
			}
		}
		this.workerMessageHandlers.clear();
		if (e) for (const callback of this.workerErrorHandlers) callback(e);
		this.workerErrorHandlers = [];
	}

	public disableTaskWorkers() {
		this.onWorkerError(null);
	}

	// Wrap the active socket in a DelaySocket so all incoming and outgoing
	// messages are delayed by delayMs (preserving FIFO order). No-op if
	// already wrapped or no socket is connected.
	public enableMessageDelay(delayMs: number): void {
		if (!this.socket || this.socket instanceof DelaySocket) return;

		const wrapper = new DelaySocket(this.socket, delayMs);
		wrapper.onerror = this._onSocketError.bind(this);
		wrapper.onclose = this._onSocketClose.bind(this);
		wrapper.onopen = this._onSocketOpen.bind(this);
		wrapper.onmessage = this._slurpMessage.bind(this);
		this.socket = wrapper;
	}

	public setMessageDelay(delayMs: number): void {
		if (this.socket instanceof DelaySocket) this.socket.setDelay(delayMs);
	}

	// Unwrap a previously-installed DelaySocket, restoring the raw socket.
	// No-op if there is no wrapper.
	public disableMessageDelay(): void {
		if (!this.socket || !(this.socket instanceof DelaySocket)) return;

		const inner = this.socket.unwrap();
		inner.onerror = this._onSocketError.bind(this);
		inner.onclose = this._onSocketClose.bind(this);
		inner.onopen = this._onSocketOpen.bind(this);
		inner.onmessage = this._slurpMessage.bind(this);
		this.socket = inner;
	}

	/// Sends the message. Where the outbox takes it as a change of objects, the ticket of that
	/// change is added to the given tickets.
	public sendMessage(
		msg: MessageInterface,
		tickets?: cool.InputTicket[],
	): void {
		if (!this.socket) {
			console.error('sendMessage() called with non-existent socket!');
			return;
		}

		if (this._map._debug.eventDelayWatchdog) this._map._debug.timeEventDelay();

		if (this._map._fatal) {
			// Avoid communicating when we're in fatal state
			return;
		}

		if (!app.idleHandler._active) {
			// Avoid communicating when we're inactive.
			if (typeof msg !== 'string') return;

			if (!msg.startsWith('useractive') && !msg.startsWith('userinactive')) {
				window.app.console.log(
					'Ignore outgoing message due to inactivity: "' + msg + '"',
				);
				return;
			}
		}

		if (this._map.uiManager && this._map.uiManager.isUIBlocked()) return;

		// A caret moved here goes to the engine ahead of a message that may read or move
		// it.
		if (typeof msg === 'string') msg = LocalCaret.tellBefore(msg);

		// So does a cell cursor moved here.
		if (typeof msg === 'string') msg = LocalCellCursor.reportBefore(msg);

		// The changes of objects, undos, redos and typed text of a view drawn from the
		// objects go to the engine at its pace through the outbox, which sends its text
		// ahead of a message that follows it.
		if (typeof msg === 'string') {
			// The positions of objects go in the unit the engine places them in.
			msg = RenderManager.toEngine(msg);
			if (ChangeOutbox.take(msg, tickets)) return;
			msg = ChangeOutbox.sendAhead(msg);
			// The message goes out as it is from here, with its final number.
			RenderManager.noteSentMessage(msg);
		} else {
			// A binary message is a paste, with its content after the command.
			RenderManager.noteSentMessage('paste');
		}

		const socketState = this.socket.readyState;
		if (socketState === 2 || socketState === 3) {
			this._map.loadDocument();
		}

		if (socketState === 1) {
			this._doSend(msg);
		} else {
			// push message while trying to connect socket again.
			this._msgQueue.push(msg);
		}
	}

	public sendTraceEvent(
		name: any,
		ph: string,
		timeRange: undefined | string,
		args?: any,
		id?: number | string,
		tid?: number | string,
	): void {
		this.traceEvents.send(name, ph, timeRange, args, id, tid);
	}

	get traceEventRecordingToggle(): boolean {
		return this.traceEvents.getRecordingToggle();
	}

	public setTraceEventLogging(enabled: boolean) {
		this.traceEvents.setLogging(enabled);
	}

	public createAsyncTraceEvent(
		name: string,
		args?: any,
	): CompleteTraceEvent | null {
		return this.traceEvents.createAsync(name, args);
	}

	public _stringifyArgs(args: any): string {
		return args == null ? '' : ' args=' + JSON.stringify(args);
	}

	public createCompleteTraceEvent(
		name: string,
		args?: any,
	): CompleteTraceEvent | null {
		return this.traceEvents.createComplete(name, args);
	}

	public createCompleteTraceEventFromEvent(
		textMsg?: string,
	): CompleteTraceEvent | null {
		return this.traceEvents.createCompleteFromEvent(textMsg);
	}

	public parseServerCmd(msg: string): ServerCommand {
		return new ServerCommand(msg, this._map);
	}

	private getWebSocketBaseURI(map: MapInterface): string {
		if (map.options.wopiSrc && !this._forceLegacyWsUrl) {
			// Use the new Cool WS URL for WOPI documents. It carries the latest token
			// the server sent, so the server can attach this socket to the previous
			// session.
			let docParams = $.param(map.options.docParams);
			if (window.reconnectToken)
				docParams +=
					(docParams ? '&' : '') + 'ReconnectToken=' + window.reconnectToken;
			return window.makeWopiCoolWsUrl(window.makeWsUrl('/cool'), docParams);
		} else {
			return window.makeWsUrlWopiSrc(
				'/cool/',
				map.options.doc + '?' + $.param(map.options.docParams),
			);
		}
	}

	public connect(socket: SockInterface): void {
		const map = this._map;
		// Keep the connection that is still opening. It reports itself as not connected
		// until it settles, so a caller that asks again in that window gets the one that
		// is already in flight.
		if (!socket && this.socket && this.socket.readyState === 0) {
			window.app.console.debug('connect: a connection is already opening');
			return;
		}
		map._docHasPasswordToModify = false;
		map._modifyPasswordProvided = false;
		// A new view starts from the permission this client asks for, and the server answers
		// with the one it gets. An app keeps its view and its permission, which can come from
		// the remote host.
		if (!window.ThisIsAnApp) app.setPermission(app.file.requestedPermission);
		map.options.docParams['permission'] = app.getPermission();
		if (this.socket) {
			this.close();
		}
		if (socket && (socket.readyState === 1 || socket.readyState === 0)) {
			this.socket = socket;
		} else if (window.ThisIsAnApp) {
			// We have already opened the FakeWebSocket or MobileSocket over in global.js
			// With the FakeWebSocket do we then set this.socket at all?
			// With the MobileSocket we definitely do - this is load-bearing for opening password protected documents
		} else {
			try {
				this.socket = window.createWebSocket(this.getWebSocketBaseURI(map));
				window.socket = this.socket;
			} catch (e) {
				this._map.fire('error', {
					msg:
						_('Oops, there is a problem connecting to {productname}: ').replace(
							'{productname}',
							app.util.getProductName(),
						) + e,
					cmd: 'socket',
					kind: 'failed',
					id: 3,
				});
				return;
			}
		}

		if (!this.socket) {
			console.error('connect: this.socket is still undefined!');
			return;
		}

		this.socket.onerror = this._onSocketError.bind(this);
		this.socket.onclose = this._onSocketClose.bind(this);
		this.socket.onopen = this._onSocketOpen.bind(this);
		this.socket.onmessage = this._slurpMessage.bind(this);
		this.socket.binaryType = 'arraybuffer';

		this._connectCount++;
		this._faultInjection();

		// The delay of the messages holds for every connection while it is switched on.
		const debug = this._map._debug;
		if (debug && debug.messageDelayOn)
			this.enableMessageDelay(debug.messageDelayMs);
		this.resetTokenExpiryTimer();

		// process messages for early socket connection
		this._emptyQueue();
	}

	public resetTokenExpiryTimer(): void {
		clearTimeout(this._accessTokenExpireTimeout); // Always clear the old timer.
		const ttl = parseInt(
			this._map.options.docParams.access_token_ttl as string,
		);

		// A renewal that keeps the expiry leaves the earlier requests unanswered.
		const expiryKept = ttl === this._accessTokenExpiry;
		this._accessTokenExpiry = ttl;
		if (!expiryKept) this._accessTokenExpireWarningCount = 0;

		const tokenExpires = this._map.options.docParams.access_token && ttl;
		const requestsLeft =
			this._accessTokenExpireWarningCount < Socket.MaxTokenRequests;
		if (tokenExpires && requestsLeft) {
			const fifteenMinutes = 15 * 60 * 1000;
			const remainingMs = ttl - Date.now();
			const warningDelay = remainingMs - fifteenMinutes;

			// A token shorter than 15 minutes is renewed when a quarter of it is left.
			const quarterLeftDelay = (remainingMs * 3) / 4;
			const requestDelay = warningDelay > 0 ? warningDelay : quarterLeftDelay;
			const minDelayMs = expiryKept ? Socket.MinTokenRequestDelayMs : 0;
			const delayMs = Math.max(requestDelay, minDelayMs);
			this._accessTokenExpireTimeout = setTimeout(
				this._sessionExpiredWarning.bind(this),
				delayMs,
			);
		}
	}

	public close(code?: number, reason?: string): void {
		if (!this.socket) {
			console.error('Tried close() on non-existent socket!');
			return;
		}
		this.socket.onerror = function () {};
		this.socket.onclose = function () {};
		// In a mobile app the socket stays open as the link to the native shell, so events like
		// OS back button still arrive.
		this.socket.onmessage =
			window.ThisIsAnApp ?
				this._onShellEventWhileClosed.bind(this)
			:	function () {};
		this.socket.close(code ?? Socket.UserExitCode, reason);

		// Reset wopi's app loaded so that reconnecting again informs outerframe about initialization
		this._map['wopi'].resetAppLoaded();
		this._map.fire('docloaded', { status: false });
		clearTimeout(this._accessTokenExpireTimeout);
	}

	private _onShellEventWhileClosed(evt: MessageEvent): void {
		if (typeof evt.data === 'string' && evt.data.startsWith('mobile:')) {
			this._onMessage({ textMsg: evt.data });
		}
	}

	private _doSend(msg: MessageInterface): void {
		if (!this.socket) {
			console.error('_doSend() called when socket is non-existent!');
			return;
		}
		// Only attempt to log text frames, not binary ones.
		if (typeof msg === 'string') this._logSocket('OUTGOING', msg);

		this.socket.send(msg);
	}

	private _onSocketOpen(evt: Event): void {
		window.app.console.debug('_onSocketOpen:');
		app.idleHandler._serverRecycling = false;
		app.idleHandler._documentIdle = false;

		// Always send the protocol version number.
		// TODO: Move the version number somewhere sensible.

		// Note there are two socket "onopen" handlers, this one which ends up as part of
		// bundle.js and the other in browser/js/global.js. The global.js one attempts to
		// set up the connection early while bundle.js is still loading. If bundle.js
		// starts before global.js has connected, then this _onSocketOpen will do the
		// connection instead, after taking over the socket in "connect"

		// Typically in a "make run" scenario it is the global.js case that sends the
		// 'coolclient' and 'load' messages while currently in the "WASM app" case it is
		// this code that gets invoked.

		// Also send information about our performance timer epoch
		const now0 = Date.now();
		const now1 = performance.now();
		const now2 = Date.now();
		this._doSend(
			'coolclient ' +
				this.ProtocolVersionNumber +
				' ' +
				(now0 + now2) / 2 +
				' ' +
				now1,
		);

		let msg = 'load url=' + encodeURIComponent(this._map.options.doc);
		if (this._map._docLayer) {
			this._reconnecting = true;
			// we are reconnecting after a lost connection
			msg += ' part=' + this._map.getCurrentPartNumber();
		}
		if (this._map.options.timestamp) {
			msg += ' timestamp=' + this._map.options.timestamp;
		}
		if (this._map._docPassword) {
			msg += ' password=' + this._map._docPassword;
		}
		if (String.locale) {
			msg += ' lang=' + String.locale;
		}
		if (window.deviceFormFactor) {
			msg += ' deviceFormFactor=' + window.deviceFormFactor;
		}

		msg += ' timezone=' + Intl.DateTimeFormat().resolvedOptions().timeZone;

		const spellOnline = window.prefs.spellOnlineForLoad();
		if (spellOnline) {
			msg += ' spellOnline=' + spellOnline;
		}

		// Formatting marks are a Writer-only setting, so the doc type the
		// preference is stored under is known without waiting for the document.
		const formattingMarks = window.prefs.get('text.ShowFormattingMarks');
		if (formattingMarks) {
			msg += ' formattingMarks=' + formattingMarks;
		}

		const darkTheme = window.prefs.seedDarkModeDefault();
		msg += ' darkTheme=' + darkTheme;

		const darkBackground = window.prefs.getBoolean(
			'darkBackgroundForTheme.' + (darkTheme ? 'dark' : 'light'),
			darkTheme,
		);
		msg += ' darkBackground=' + darkBackground;
		// The server-stored user settings can still be on their way here, and they
		// win over what these two were worked out from. Keep them so that the
		// answer they are replaced with can be sent to the engine, which has no
		// other way of hearing about it (see initDarkModeFromSettings).
		this._map.uiManager.rememberThemeSentWithLoad(darkTheme, darkBackground);
		this._map.uiManager.initDarkBackgroundUI(darkBackground);

		const focusRingColor = window.getFocusRingColor();
		if (focusRingColor) {
			msg += ' focusRingColor=' + focusRingColor;
		}

		window.seedCypressAccessibilityState();
		msg += ' accessibilityState=' + window.getAccessibilityState();

		msg += ' clientvisiblearea=' + window.makeClientVisibleArea();

		if (cool.VectorRenderingConfig.drawsSlidesFromVectors()) {
			msg += ' vectorRendering=true';
		}

		this._doSend(msg);
		for (let i = 0; i < this._msgQueue.length; i++) {
			this._doSend(this._msgQueue[i]);
		}
		this._msgQueue = [];

		app.idleHandler._activate();
	}

	private _onSocketClose(event?: Partial<CloseEvent>): void {
		const reason = event?.reason ?? '';
		window.app.console.debug(
			'_onSocketClose: code=' +
				event?.code +
				' wasClean=' +
				event?.wasClean +
				' reason=' +
				reason,
		);
		SignInPage.hide();
		if (!this._map._docLoadedOnce && this.ReconnectCount === 0) {
			let errorType: string = '';
			let errorMsg: string;
			let errorDetail: string | undefined;
			if (reason && reason.startsWith('error:')) {
				var command = this.parseServerCmd(reason);
				// The server sends this error as a message too, and the load is retried from there.
				if (
					command.errorCmd === 'load' &&
					command.errorKind?.startsWith('docunloading')
				)
					return;
				errorDetail = command.errorDetail;
				const loadError =
					command.errorCmd === 'internal' ?
						this._buildLoadError(command)
					:	null;
				if (loadError) {
					errorType = loadError.errorType;
					errorMsg = loadError.errorMsg;
				} else if (
					command.errorCmd === 'storage' &&
					command.errorKind === 'loadfailed'
				) {
					errorType = 'websocketloadfailed';
					errorMsg = window.errorMessages.storage.loadfailed;
				} else {
					errorType = 'websocketgenericfailure';
					errorMsg = window.errorMessages.websocketgenericfailure;
				}
			} else if (this._initialConnectRetries++ < 3) {
				// Transient connection failure with no server error.
				// Retry the initial connection before giving up.
				window.app.console.debug(
					'_onSocketClose: transient failure during initial load, attempt ' +
						this._initialConnectRetries,
				);
				this._map['wopi'].resetAppLoaded();
				setTimeout(() => {
					this._scheduleReconnect();
				}, 1);
				return;
			} else if (this._map.options.wopiSrc && !this._forceLegacyWsUrl) {
				// The compact /cool/ws URL never connected.
				//
				// Perhaps a reverse proxy that only tunnels the legacy
				// /cool/<doc>/ws URL drops the upgrade for the compact URL.
				// So fall back to the legacy URL, which such a proxy still tunnels.
				this._forceLegacyWsUrl = true;
				this._initialConnectRetries = 0;
				this._map['wopi'].resetAppLoaded();
				setTimeout(() => {
					this._scheduleReconnect();
				}, 1);
				return;
			} else {
				errorType = 'websocketproxyfailure';
				errorMsg = window.errorMessages.websocketproxyfailure;
			}
			this._reportLoadFailure(errorType, errorMsg, errorDetail);
			return;
		}
		if (this.ReconnectCount > 0) return;

		const isActive = app.idleHandler._active;
		this._map.hideBusy();
		app.idleHandler._active = false;
		app.idleHandler._serverRecycling = false;

		if (this._map._docLayer) {
			// Remember the scroll offset before teardown changes the layout, so
			// a reconnect can put the view back where it was. Save it only on
			// the first close of a reconnect cycle. A second close can arrive
			// once teardown has already moved the view, and saving again then
			// would replace the real offset with that moved-away one. While a
			// reconnect is already in progress the offset from the first close
			// is the one to keep.
			if (app.activeDocument && !this._reconnecting)
				this._map._docLayer._savedScrollPos =
					app.activeDocument.activeLayout.viewedRectangle.clone();
			this._map._docLayer._restoringViewScroll = false;
			this._map._docLayer.removeAllViews();
			this._map._docLayer._resetClientVisArea();
			if (GraphicSelection.hasActiveSelection())
				GraphicSelection.rectangle = null;
			if (this._map._docLayer._docType === 'presentation') {
				// The new session starts with no text edit for a caret moved here
				// to be ahead of, and no ticket waiting for a message that never
				// went out.
				LocalCaret.forget();
				cool.InputSequence.forget();
				app.setCursorVisibility(false);
			}
			// The new session starts with the engine's cursor.
			if (this._map._docLayer._docType === 'spreadsheet')
				LocalCellCursor.forget();

			this._map._docLayer._resetCanonicalIdStatus();
			this._map._docLayer._resetViewId();
			this._map._docLayer._resetDocumentInfo();
		}

		// We don't want them back on re-connection.
		this._delayedMessages = [];

		if (isActive && this._reconnecting) {
			// Don't show this before first transparently trying to reconnect.
			this._map.fire('error', {
				msg: _(
					'Well, this is embarrassing, we cannot connect to your document. Please try again.',
				),
				cmd: 'socket',
				kind: 'closed',
				id: 4,
			});
		}

		// Reset wopi's app loaded so that reconnecting again informs outerframe about initialization
		this._map['wopi'].resetAppLoaded();
		this._map.fire('docloaded', { status: false });

		// We need to make sure that the message slurping processes the
		// events first, because there could have been a message like
		// "close: idle" from the server.
		// Without the timeout, we'd immediately reconnect (because the
		// "close: idle" was not processed yet).
		setTimeout(() => this._reconnectAfterClose(), 1 /* ms */);

		if (this._map.isEditMode()) {
			this._map.setPermission('view');
		}

		if (
			!this._map['wopi'].DisableInactiveMessages &&
			app.sectionContainer &&
			!app.sectionContainer.testing
		)
			this._tellConnectionLost();
	}

	// Tells the user that the connection is gone. A connection often comes back at once, and the
	// snackbar would only flash then, so it waits two seconds.
	private _tellConnectionLost(): void {
		if (this._connectionLostTimer !== null) return;
		this._connectionLostTimer = app.timerRegistry.setTimeout(
			'connection-lost',
			() => {
				this._connectionLostTimer = null;
				// An idle document and a fatal error tell the user why the connection is gone.
				if (
					this.connected() ||
					this._map._fatal ||
					app.idleHandler._documentIdle
				)
					return;
				// Each failed attempt to connect again ends up here, and one notice is enough.
				const text = this._connectionLostText();
				if (!this._map.uiManager.hasSnackbar(text))
					this._map.uiManager.showSnackbar(text);
			},
			2000,
		);
	}

	// Takes back what the user was told, or is about to be told, of a lost connection.
	private _clearConnectionLost(): void {
		if (this._connectionLostTimer !== null) {
			app.timerRegistry.clearTimeout(this._connectionLostTimer);
			this._connectionLostTimer = null;
		}
		this._map.uiManager.closeSnackbarWithLabel(this._connectionLostText());
	}

	// The text of the snackbar that tells the user the connection to the server is gone.
	private _connectionLostText(): string {
		return window.mode.isCODesktop() ?
				_('The connection to the document has been lost.')
			:	_('The server has been disconnected.');
	}

	// Simulate error conditions for testing via the
	// simulateError URL parameter.
	private _faultInjection(): void {
		if (
			this._connectCount === 1 &&
			this.socket &&
			window.simulateError('socket:initialClose')
		) {
			const sock = this.socket;
			if (sock.readyState === 1) {
				// global.js may have already connected the socket
				// before bundle.js loaded - close after current
				// event processing
				setTimeout(function () {
					sock.close();
				}, 0);
			} else {
				const realOnOpen = sock.onopen;
				sock.onopen = function (evt: Event) {
					realOnOpen(evt);
					setTimeout(function () {
						sock.close();
					}, 0);
				};
			}
		}
	}

	// Connects again once the messages that arrived before the close are handled, unless
	// one of them was a fatal error, which ends the session.
	private _reconnectAfterClose(): void {
		if (this._slurpQueue.length > 0) {
			setTimeout(() => this._reconnectAfterClose(), 1 /* ms */);
			return;
		}
		if (this._map._fatal) return;
		if (!this._reconnecting) {
			this._reconnecting = true;
			this._scheduleReconnect();
		}
	}

	private _scheduleReconnect(): void {
		app.idleHandler._active = false;
		if (!app.idleHandler._documentIdle)
			this._map.showBusy(_('Reconnecting...'), false);
		app.idleHandler._activate();
	}

	private _onSocketError(evt?: Event): void {
		window.app.console.warn('_onSocketError:', evt);
		this._map.hideBusy();
		// Let onclose (_onSocketClose) report errors.
	}

	// The problem: if we process one websocket message at a time, the
	// browser -loves- to trigger a re-render as we hit the main-loop,
	// this takes ~200ms on a large screen, and worse we get
	// producer/consumer issues that can fill a multi-second long
	// buffer of web-socket messages in the client that we can't
	// process so - slurp and then emit at idle - its faster to delay!
	private _slurpMessage(evt: MessageEvent): void {
		const e = evt as SlurpMessageEvent;
		this._extractTextImg(e);

		// Some messages - we want to process & filter early.
		const docLayer = this._map ? this._map._docLayer : undefined;
		if (docLayer && docLayer.filterSlurpedMessage(e)) return;

		const predictedTiles = RenderManager.predictTilesToSlurp();
		// scale delay, to a max of 50ms, according to the number of
		// tiles predicted to arrive.
		const delayMS = Math.max(Math.min(predictedTiles, 50), 1);

		if (!this._slurpQueue) this._slurpQueue = [];
		this._slurpQueue.push(e);
		this._queueSlurpEventEmission(delayMS);
	}

	private _emptyQueue(): void {
		if (window.queueMsg && window.queueMsg.length > 0) {
			for (let it = 0; it < window.queueMsg.length; it++) {
				const msg: MessageInterface = window.queueMsg[it];
				const evt: any = { data: msg, textMsg: msg };
				this._slurpMessage(evt);
			}
			window.queueMsg = [];
		}
	}

	private _sessionExpiredWarning(): void {
		clearTimeout(this._accessTokenExpireTimeout);
		const remainingMs =
			parseInt(this._map.options.docParams.access_token_ttl as string) -
			Date.now();
		const expirymsg =
			remainingMs <= 0 ?
				window.errorMessages.sessionexpired
			:	window.errorMessages.sessionexpiry;
		const timerepr = Util.humanizeDuration(remainingMs, 1);

		// The user is warned at once when the token has expired, and otherwise as soon
		// as the host left a request without a new token.
		const requestUnanswered = this._accessTokenExpireWarningCount > 0;
		const expired = remainingMs <= 0;
		if (requestUnanswered || expired)
			this._map.fire('warn', { msg: expirymsg.replace('{time}', timerepr) });

		// Notify the host so it can refresh the token programmatically.
		this._map.fire('postMessage', {
			msgId: 'App_TokenExpiring',
			args: {
				Timeout: Math.max(remainingMs, 0),
			},
		});

		// The second request, which warns, comes no later than halfway to the expiry.
		let retryDelayMs = Socket.TokenRequestIntervalMs;
		if (!requestUnanswered && !expired)
			retryDelayMs = Math.min(retryDelayMs, remainingMs / 2);

		// If user still doesn't refresh the session, warn again periodically.
		// Cap at 10 retries (~20 minutes, i.e. ~5 minutes after the access_token
		// expires) so we don't spam the host indefinitely.
		this._accessTokenExpireWarningCount++;
		if (this._accessTokenExpireWarningCount < Socket.MaxTokenRequests) {
			this._accessTokenExpireTimeout = setTimeout(
				this._sessionExpiredWarning.bind(this),
				retryDelayMs,
			);
		}
	}

	public setUnloading(): void {
		if (this.socket && this.socket.setUnloading) this.socket.setUnloading();
	}

	public connected(): boolean {
		return this.socket !== undefined && this.socket.readyState === 1;
	}

	private _logSocket(type: Direction, msg: string): void {
		const logMessage =
			this._map._debug.debugNeverStarted ||
			this._map._debug.logIncomingMessages;
		if (!logMessage) return;

		if (window.ThisIsTheQtApp) window.postMobileDebug(type + ' ' + msg);

		const debugOn = this._map._debug.debugOn;

		if (this._map._debug.overlayOn) {
			this._map._debug.setOverlayMessage('postMessage', type + ': ' + msg);
		}

		if (!debugOn && !window.L.Browser.cypressTest && msg.length > 256)
			// for reasonable performance.
			msg =
				msg.substring(0, 256) + '<truncated ' + (msg.length - 256) + 'chars>';

		let status = '';
		if (!window.fullyLoadedAndReady) status += '[!fullyLoadedAndReady]';
		if (!window.bundlejsLoaded) status += '[!bundlejsLoaded]';

		app.Log.log(msg, type, status);

		if (!window.protocolDebug && !debugOn) return;

		const color = type === 'OUTGOING' ? 'color:red' : 'color:#2e67cf';
		window.app.console.log(
			+new Date() +
				' %c' +
				type +
				status +
				'%c: ' +
				msg.concat(' ').replace(' ', '%c '),
			'background:#ddf;color:black',
			color,
			'color:',
		);
	}

	private _getParameterByName(url: string, name: string): string {
		// Escape all regex characters.
		const escape = (str: string): string => {
			return str.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
		};
		const regex = new RegExp('[\\?&]' + escape(name) + '=([^&#]*)');
		const results = regex.exec(url);
		return results === null ? '' : results[1].replace(/\+/g, ' ');
	}

	private _utf8ToString(data: Uint8Array): string {
		let strBytes = '';
		for (let it = 0; it < data.length; it++) {
			strBytes += String.fromCharCode(data[it]);
		}
		return strBytes;
	}

	// Returns true if, and only if, we are ready to start loading
	// the tiles and rendering the document.
	private _isReady(): boolean {
		if (window.bundlejsLoaded == false || window.fullyLoadedAndReady == false) {
			return false;
		}

		if (
			typeof this._map == 'undefined' ||
			isNaN(this._map.options.tileWidthTwips) ||
			isNaN(this._map.options.tileHeightTwips)
		) {
			return false;
		}

		// The map zoom is set during map init, so a valid zoom means the map is
		// initialised (the viewed rectangle / scroll comes from the layout now).
		if (isNaN(this._map.getZoom())) {
			return false;
		}

		return true;
	}

	private _queueSlurpEventEmission(delayMS: number): void {
		let now = Date.now();
		if (this._slurpTimer && this._slurpTimerDelay != delayMS) {
			// The timer already exists, but now want to change timeout _slurpTimerDelay to delayMS.
			// Cancel it and reschedule by replacement with another timer using the desired delayMS
			// adjusted as if used at the original launch time.
			clearTimeout(this._slurpTimer);
			this._slurpTimer = undefined;
			this._slurpTimerDelay = delayMS;

			now = Date.now();
			if (this._slurpTimerLaunchTime === undefined) {
				console.assert(
					false,
					'_slurpTimerLaunchTime is undefined when _slurpTimer exists!',
				);
				return;
			}
			const sinceLaunchMS = now - this._slurpTimerLaunchTime;
			delayMS -= sinceLaunchMS;
			if (delayMS <= 0) delayMS = 1;
		}

		if (!this._slurpTimer) {
			if (!this._slurpTimerLaunchTime) {
				// The initial launch of the timer, rescheduling replacements retain
				// the launch time
				this._slurpTimerLaunchTime = now;
				this._slurpTimerDelay = delayMS;
			}
			this._slurpTimer = setTimeout(
				function (this: Socket) {
					this._slurpTimer = undefined;
					this._slurpTimerLaunchTime = undefined;
					this._slurpTimerDelay = undefined;
					if (this._inLayerTransaction) {
						this._slurpDuringTransaction = true;
						return;
					}
					this._emitSlurpedEvents();
				}.bind(this),
				delayMS,
			);
		}
	}

	private _emitSlurpedEvents(): void {
		if (this._map._debug.eventDelayWatchdog) this._map._debug.timeEventDelay();

		const queueLength = this._slurpQueue.length;
		const completeEventWholeFunction = this.createCompleteTraceEvent(
			'emitSlurped-' + String(queueLength),
			{ '_slurpQueue.length': String(queueLength) },
		);
		if (this._map && this._map._docLayer) {
			RenderManager.beginTransaction();
			this._inLayerTransaction = true;

			// Queue an instant timeout early to try to measure the
			// re-rendering delay before we get back to the main-loop.
			if (this.traceEventRecordingToggle) {
				if (!this._renderEventTimer)
					this._renderEventTimer = setTimeout(function (this: Socket) {
						if (this._renderEventTimerStart === undefined) {
							console.assert(
								false,
								'_renderEventTimerStart is undefined when renderEvent is run!',
							);
							return;
						}
						const now = performance.now();
						const delta = now - this._renderEventTimerStart;
						if (delta >= 2 /* ms */) {
							// significant
							this.sendTraceEvent(
								name,
								'X',
								'ts=' +
									Math.round(this._renderEventTimerStart * 1000) +
									' dur=' +
									Math.round((now - this._renderEventTimerStart) * 1000),
							);
							this._renderEventTimerStart = undefined;
						}
						this._renderEventTimer = undefined;
					}, 0);
			}
		}
		// window.app.console.log('Slurp events ' + that._slurpQueue.length);
		let complete = true;
		try {
			for (let i = 0; i < queueLength; ++i) {
				const evt = this._slurpQueue[i];

				if (evt.isComplete()) {
					let textMsg;
					if (typeof evt.data === 'string') {
						textMsg = evt.data.replace(/\s+/g, '.');
					} else if (typeof evt.data === 'object') {
						textMsg = evt.textMsg.replace(/\s+/g, '.');
					}

					const completeEventOneMessage =
						this.createCompleteTraceEventFromEvent(textMsg);
					try {
						// it is - are you ?
						this._onMessage(evt);
					} catch (e: any) {
						// unpleasant - but stops this one problem event
						// stopping an unknown number of others.
						const msg =
							'Exception ' + e + ' emitting event ' + evt.data + '\n' + e.stack;
						window.app.console.error(msg);

						// When debugging let QA know something is up.
						if (window.enableDebug || window.L.Browser.cypressTest)
							this._map.uiManager.showInfoModal(
								'cool_alert',
								'',
								msg,
								'',
								_('Close'),
								function () {
									/* Do nothing. */
								},
								false,
							);

						// If we're cypress testing, fail the run. Cypress will fail anyway, but this way we may get
						// a nice error in the logs rather than guessing that the run failed from our popup blocking input...
						if (
							window.L.Browser.cypressTest &&
							window.parent !== window &&
							e !== null
						) {
							console.log('Sending event error to Cypress...', e);
							window.parent.postMessage(e);
						}
					} finally {
						if (completeEventOneMessage) completeEventOneMessage.finish();
					}
				} else {
					// Stop emitting, re-start when we async images load.
					this._slurpQueue = this._slurpQueue.slice(i, queueLength);
					complete = false;
					break;
				}
			}
		} finally {
			if (completeEventWholeFunction) completeEventWholeFunction.finish();
		}

		if (complete)
			// Finished all elements in the queue.
			this._slurpQueue = [];

		if (this._map) {
			const completeCallback = () => {
				// Let other layers / overlays catch up.
				this._map.fire('messagesdone');

				this._renderEventTimerStart = performance.now();

				this._inLayerTransaction = false;
				if (this._slurpDuringTransaction) {
					this._slurpDuringTransaction = false;
					this._queueSlurpEventEmission(1);
				}
			};

			if (this._inLayerTransaction && this._map._docLayer) {
				// Resume with redraw if dirty due to previous _onMessage() calls.
				RenderManager.endTransaction(completeCallback);
			} else {
				completeCallback();
			}
		}
	}

	private _exportAsCallback(command: ServerCommand): void {
		this._map.hideBusy();
		Util.ensureValue(command.filename);
		this._map.uiManager.showInfoModal(
			'exported-success',
			_('Exported to storage'),
			_('Successfully exported: ') + decodeURIComponent(command.filename),
			'',
			_('OK'),
		);
	}

	private _onStatusMsg(textMsg: string, command: ServerCommand): void {
		if (!this._isReady()) {
			// Retry in a bit.
			setTimeout(() => {
				this._onStatusMsg(textMsg, command);
			}, 10);
			return;
		}

		// The formats, the menus and the Navigator of a master document differ.
		app.file.masterDocument = !!command.masterdocument;

		if (!this._map._docLayer) {
			Util.ensureValue(command.type);
			// initialize and append text input before doc layer
			this._map.initTextInput(command.type);
			app.initExportFormats(command.type);

			// Reinitialize the menubar and top toolbar if browser settings are enabled.
			// During the initial `initializeBasicUI` call, we don't know if compact mode is enabled.
			// Before `doclayerinit`, we recheck the compact mode setting and if conditions are met,
			// add the top toolbar and menubar controls to the map.
			if (window.prefs.useBrowserSetting) {
				if (
					!window.mode.phoneView() &&
					this._map.uiManager.getCurrentMode() === 'notebookbar'
				)
					this._map.uiManager.removeClassicUI();
				else if (!this._map.menubar)
					this._map.uiManager.initializeMenubarAndTopToolbar();
			}

			// first status message, we need to create the document layer
			let tileWidthTwips = this._map.options.tileWidthTwips;
			let tileHeightTwips = this._map.options.tileHeightTwips;
			if (this._map.options.zoom !== this._map.options.defaultZoom) {
				const scale = InternPointUtil.scale(
					this._map.options.defaultZoom - this._map.options.zoom,
				);
				tileWidthTwips = Math.round(tileWidthTwips * scale);
				tileHeightTwips = Math.round(tileHeightTwips * scale);
			}

			let docLayer: DocLayerInterface | null = null;
			const options = {
				tileWidthTwips: tileWidthTwips / app.dpiScale,
				tileHeightTwips: tileHeightTwips / app.dpiScale,
				docType: command.type,
				viewId: command.viewid,
				partHasComments: command.partHasComments,
				documentWidthTwips: command.width,
			};
			if (command.type === 'text')
				docLayer = new window.L.WriterTileLayer(options);
			else if (command.type === 'spreadsheet')
				docLayer = new window.L.CalcTileLayer(options);
			else if (command.type === 'presentation' || command.type === 'drawing')
				docLayer = new window.L.ImpressTileLayer(options);

			Util.ensureValue(docLayer);
			this._map._docLayer = docLayer;
			this._map.addLayer(docLayer);
			this._map.fire('doclayerinit');
		} else if (this._reconnecting) {
			// we are reconnecting ...
			this._map._docLayer._resetClientVisArea();
			RenderManager.refreshTilesInBackground();
			// Vector content is pushed, and nothing was pushed here while the
			// connection was down, so the cache is marked as stale. The requests
			// sent before the connection dropped get no answer, so they are
			// forgotten first.
			RenderManager.forgetRequestsInFlight();
			this._map._docLayer._forgetToolbarCommandsRequests();
			RenderManager.revalidateCachedParts();
			this._map.fire('statusindicator', { statusType: 'reconnected' });
			this._clearConnectionLost();

			// A reattached view keeps its mode, notebookbar, sidebar and dialogs
			// in the kit, so only a new view needs them set up again.
			if (!command.reattached) {
				// The new view has no object active in place, so the notebookbar of the
				// document comes back too.
				if (GraphicSelection.inPlaceArea) GraphicSelection.leaveInPlace();

				const darkTheme = window.prefs.getBoolean('darkTheme');
				this._map.uiManager.activateDarkModeInCore(darkTheme);
				this._map.uiManager.applyInvert();
				this._map.uiManager.setCanvasColorAfterModeChange();

				// close all the popups otherwise document textArea will not get focus
				this._map.uiManager.closeAll();

				// A new view reports the mouse pointer until it is told not to.
				if (RenderGeometrySection.answersPointer())
					RenderGeometrySection.requestPointerFromServer(false);

				this._map._docLayer.reportViewOptions();
			}
			this._map.setPermission(app.file.permission);
			this.endMigration();
			if (!command.reattached) {
				this._map.uiManager.initializeSidebar();
				this._map.uiManager.refreshTheme();
			}
		}

		this._map.fire('docloaded', { status: true });
		if (this._map._docLayer) {
			this._map._docLayer._onMessage(textMsg);

			// call update view list viewId if it is not defined yet
			if (!this._map._docLayer._getViewId()) this._map.fire('updateviewslist');

			this._reconnecting = false;

			// Applying delayed messages
			// note: delayed messages cannot be done before:
			// a) docLayer.map is set by map.addLayer(docLayer)
			// b) docLayer._onStatusMsg (via _docLayer._onMessage)
			// has set the viewid
			this._handleDelayedMessages(this._map._docLayer);
		}

		this._maybeOfferExternalLinks(command);

		// In an app, the app finds the files a text document links to, the
		// chapters of a master document, where the server does it otherwise.
		if (
			window.ThisIsAnApp &&
			command.type === 'text' &&
			!this._linkedFilesAsked
		) {
			this._linkedFilesAsked = true;
			this.sendMessage('linkedfile list');
		}
	}

	// Let the user agree to load this document's disabled external links.
	// Editors only; the choice lasts the session.
	private _maybeOfferExternalLinks(command: ServerCommand): void {
		this._externalLinksDisabled = !!command.externallinksdisabled;
		if (!this._externalLinksDisabled) return;

		// The document loads read-only first, and this prompt is editors-only,
		// so also offer once the permission changes to edit.
		if (!this._externalLinksListening) {
			this._externalLinksListening = true;
			app.events.on('updatepermission', this._offerExternalLinks.bind(this));
		}
		this._offerExternalLinks();
	}

	private _offerExternalLinks(): void {
		if (
			this._externalLinksShown ||
			!this._externalLinksDisabled ||
			this._map.isReadOnlyMode()
		)
			return;
		this._externalLinksShown = true;

		this._map.uiManager.showSnackbar(
			_('This document has links to external content.'),
			_('Allow'),
			() => {
				this.sendMessage('allowlinkupdate');
			},
			-1 /* no timeout */,
			false /* no progress */,
			true /* dismissable - dismiss keeps links blocked */,
		);
	}

	private _onJSDialog(
		textMsg: string,
		callback?: JSDialogCallback | DefCallBack,
	): void {
		const msgData = JSON.parse(textMsg.substring('jsdialog:'.length + 1));

		if (msgData.children && !app.util.isArray(msgData.children)) {
			window.app.console.warn(
				"_onJSDialogMsg: The children's data should be created of array type",
			);
			return;
		}

		JSDialog.MessageRouter.processMessage(msgData, callback);
	}

	private _onHyperlinkClickedMsg(textMsg: string): void {
		let link: string | null = null;
		let coords: string | null = null;
		const hyperlinkMsgStart = 'hyperlinkclicked: ';
		const coordinatesMsgStart = ' coordinates: ';

		if (textMsg.indexOf(coordinatesMsgStart) !== -1) {
			const coordpos = textMsg.indexOf(coordinatesMsgStart);
			link = textMsg.substring(hyperlinkMsgStart.length, coordpos);
			coords = textMsg.substring(coordpos + coordinatesMsgStart.length);
		} else link = textMsg.substring(hyperlinkMsgStart.length);

		this._map.fire('hyperlinkclicked', { url: link, coordinates: coords });
	}

	private _delayMessage(textMsg: string): void {
		const message = { msg: textMsg };
		this._delayedMessages.push(message);
	}

	private _handleDelayedMessages(docLayer: DocLayerInterface): void {
		this._handlingDelayedMessages = true;

		while (this._delayedMessages.length) {
			const message = this._delayedMessages.shift();
			Util.ensureValue(message);
			try {
				docLayer._onMessage(message.msg);
			} catch (e) {
				// unpleasant - but stops this one problem
				// event stopping an unknown number of others.
				window.app.console.error(
					'Exception ' + e + ' emitting event ' + message,
					(e as Error).stack,
				);
			}
		}

		this._handlingDelayedMessages = false;
	}

	public _onMessage(e: SlurpMessageEvent | MinimalMessageEvent): void {
		let textMsg = e.textMsg;
		const imgBytes: Uint8Array | undefined = (e as SlurpMessageEvent).imgBytes;

		if (window.L.Browser.cypressTest) {
			window.L.initial._stubMessage(textMsg);
		}

		this._logSocket('INCOMING', textMsg);

		// Only a few kinds of message read the parsed command, so it is parsed when first read.
		let parsedCommand: ServerCommand | undefined;
		const getCommand = (): ServerCommand => {
			if (!parsedCommand) parsedCommand = this.parseServerCmd(textMsg);
			return parsedCommand;
		};

		if (textMsg.startsWith('coolserver ')) {
			if (this._onCoolServerMsg(textMsg)) {
				return;
			}
		} else if (textMsg.startsWith('lokitversion ')) {
			this._onLokitVersionMsg(textMsg);
		} else if (textMsg.startsWith('enabletraceeventlogging ')) {
			this.enableTraceEventLogging = true;
		} else if (textMsg.startsWith('osinfo ')) {
			this._onOsInfoMsg(textMsg);
		} else if (textMsg.startsWith('clipboardkey: ')) {
			this._onClipboardKeyMsg(textMsg);
		} else if (textMsg.startsWith('reconnecttoken: ')) {
			window.reconnectToken = textMsg.substring('reconnecttoken: '.length);
		} else if (textMsg.startsWith('executescriptresult: ')) {
			try {
				const result = JSON.parse(
					textMsg.substring('executescriptresult: '.length),
				);
				this._map.fire('executescriptresult', result);
			} catch (e) {
				app.console.error('Failed to parse executescriptresult: ' + e);
			}
			return;
		} else if (textMsg.startsWith('proxycall: ')) {
			try {
				const call = JSON.parse(textMsg.substring('proxycall: '.length));
				this._map.fire('proxycall', call);
			} catch (ex) {
				app.console.error('Failed to parse proxycall: ' + ex);
			}
			return;
		} else if (textMsg.startsWith('consolemsg ')) {
			let newline = textMsg.indexOf('\n');
			if (newline === -1) newline = textMsg.length;
			this._map.fire('consolemsg', {
				level: textMsg.substring('consolemsg '.length, newline),
				message: textMsg.substring(newline + 1),
			});
			return;
		} else if (textMsg.startsWith('legacyunoapinotice:')) {
			this._map.fire('legacyunoapinotice');
			return;
		} else if (textMsg.startsWith('hybridpdf:')) {
			this._onHybridPDFMsg(textMsg);
			return;
		} else if (textMsg.startsWith('perm:')) {
			this._onPermMsg(textMsg);
			return;
		} else if (textMsg.startsWith('filemode:')) {
			this._onFileModeMsg(textMsg);
		} else if (textMsg.startsWith('recovered:')) {
			if (textMsg === 'recovered: saved')
				this._map.fire('recoveredsaved', { inPlace: true });
			else
				this._map.fire('recovered', {
					saveAs: textMsg === 'recovered: saveas',
				});
		} else if (textMsg.startsWith('haspasswordtomodify:')) {
			this._map._docHasPasswordToModify = true;
			this._map._modifyPasswordProvided = false;
			return;
		} else if (textMsg.startsWith('editwithpassword:')) {
			if (textMsg.substring('editwithpassword:'.length).trim() === 'success') {
				this._map._modifyPasswordProvided = true;
				this._map._proceedEditMode();
			}
			return;
		} else if (textMsg.startsWith('lockfailed:')) {
			this._map.onLockFailed(textMsg.substring('lockfailed:'.length).trim());
			return;
		} else if (textMsg.startsWith('wopi: ')) {
			this._onWopiMsg(textMsg);
			return;
		} else if (textMsg.startsWith('loadstorage: ')) {
			this._onLoadStorageMsg(textMsg);
		} else if (textMsg.startsWith('lastmodtime: ')) {
			this._onLastModTimeMsg(textMsg);
			return;
		} else if (textMsg.startsWith('commandresult: ')) {
			this._onCommandResultMsg(textMsg);
			return;
		} else if (textMsg.startsWith('inputapplied:')) {
			this._onInputAppliedMessage(textMsg);
			return;
		} else if (textMsg.startsWith('migrate:') && window.indirectSocket) {
			this._onMigrateMsg(textMsg);
			return;
		} else if (textMsg.startsWith('tokenexpired')) {
			// Server got a 401 on save. Ask the host for a fresh token.
			this._map.fire('postMessage', {
				msgId: 'App_TokenExpired',
				args: {},
			});
			return;
		} else if (textMsg.startsWith('close: ')) {
			this._onCloseMsg(textMsg);
			return;
		} else if (textMsg.startsWith('signin: ')) {
			this._onSignInMsg(textMsg);
			return;
		} else if (
			textMsg.startsWith('signedin:') ||
			textMsg.startsWith('signinfailed:')
		) {
			SignInPage.hide();
			return;
		} else if (textMsg.startsWith('error:')) {
			if (this._onErrorMsg(textMsg, getCommand())) return;
		} else if (textMsg.startsWith('fontsmissing:')) {
			this._onFontsMissing(textMsg, getCommand());
		} else if (
			textMsg.startsWith('info:') &&
			getCommand().errorCmd === 'socket'
		) {
			this._onInfoMsg(textMsg, getCommand());
		} else if (textMsg.startsWith('pong ') && this._map._debug.pingOn) {
			const rendercount = getCommand().rendercount;
			this._map._debug.reportPong(rendercount ? rendercount : 0);
		} else if (textMsg.startsWith('serverloadtimings: ')) {
			this._onServerLoadTimingsMsg(
				textMsg.substring('serverloadtimings: '.length),
			);
			return;
		} else if (
			textMsg.startsWith('saveas:') ||
			textMsg.startsWith('renamefile:')
		) {
			this._renameOrSaveAsCallback(textMsg, getCommand());
		} else if (textMsg.startsWith('exportas:')) {
			this._exportAsCallback(getCommand());
		} else if (textMsg.startsWith('warn:')) {
			this._onWarnMsg(textMsg, getCommand());
		} else if (window.ThisIsAnApp && textMsg.startsWith('mobile:')) {
			// allow passing some events easily from the mobile app
			const mobileEvent = textMsg.substring('mobile: '.length);
			this._map.fire(mobileEvent);
		} else if (textMsg.startsWith('blockui:')) {
			this._onBlockUIMsg(textMsg);
			return;
		} else if (textMsg.startsWith('unblockui:')) {
			this._map.fire('unblockUI');
			return;
		} else if (textMsg.startsWith('featurelock: ')) {
			// Handle feature locking related messages
			const lockInfo = JSON.parse(textMsg.substring(textMsg.indexOf('{')));
			this._map._setLockProps(lockInfo);
			return;
		} else if (textMsg.startsWith('restrictedCommands: ')) {
			// Handle restriction related messages
			const restrictionInfo = JSON.parse(
				textMsg.substring(textMsg.indexOf('{')),
			);
			this._map._setRestrictions(restrictionInfo);
			return;
		} else if (textMsg.startsWith('blockedcommand: ')) {
			this._onBlockedCommandMsg(textMsg);
			return;
		} else if (
			textMsg.startsWith('updateroutetoken') &&
			window.indirectSocket
		) {
			window.routeToken = textMsg.split(' ')[1];
			window.app.console.log('updated routeToken: ' + window.routeToken);
		} else if (textMsg.startsWith('reload')) {
			// Switching modes.
			// boolean argument is deprecated. false is default.
			window.location.reload();
		} else if (textMsg.startsWith('slidelayer:')) {
			this._onSlideLayerMsg(textMsg, e);
			return;
		} else if (textMsg.startsWith('zstdslidelayer:')) {
			this._onZstdSlideLayerMsg(textMsg, e);
			return;
		} else if (
			textMsg.startsWith('zstdvectorprimitives:') ||
			textMsg.startsWith('zstdvectorprimitivesdelta:')
		) {
			// Primitive trees and pushed deltas carry the same kind of JSON, so
			// they share one handler that routes by the JSON type. Only a delta
			// arrives as a push.
			this._onZstdVectorPrimitivesMsg(
				e,
				textMsg.startsWith('zstdvectorprimitivesdelta:'),
			);
			return;
		} else if (textMsg.startsWith('zstdvectorrenderingfont:')) {
			this._onZstdVectorRenderingFontMsg(e);
			return;
		} else if (textMsg.startsWith('vectorrenderinggraphics:')) {
			this._onVectorRenderingGraphicsMsg(e);
			return;
		} else if (textMsg.startsWith('sliderenderingcomplete:')) {
			this._onSlideRenderingCompleteMsg(textMsg, e);
			return;
		} else if (textMsg.startsWith('slideimport:')) {
			this._onSlideImportMsg(textMsg);
			return;
		} else if (textMsg.startsWith('slidelinks:')) {
			this._map.fire('slidelinks', {
				message: JSON.parse(textMsg.substring('slidelinks:'.length + 1)),
			});
			return;
		} else if (textMsg.startsWith('slidelink:')) {
			this._map.fire('slidelink', {
				message: JSON.parse(textMsg.substring('slidelink:'.length + 1)),
			});
			return;
		} else if (textMsg.startsWith('remotedoccommandresult:')) {
			this._onRemoteDocCommandResult(textMsg, e as SlurpMessageEvent);
			return;
		} else if (
			!Socket.pixelFramePrefixes.some((prefix) => textMsg.startsWith(prefix))
		) {
			if (imgBytes !== undefined) {
				try {
					// if it's not a tile, parse the whole message
					textMsg = String.fromCharCode.apply(
						null,
						imgBytes as unknown as number[],
					);
				} catch (error) {
					// big data string
					textMsg = this._utf8ToString(imgBytes);
				}
			}

			// Decode UTF-8 in case it is binary frame. Disable this block
			// in the iOS app as the image data is not URL encoded.
			if (typeof (e as SlurpMessageEvent).data === 'object') {
				// FIXME: Not sure what this code is supposed to do. Doesn't
				// decodeURIComponent() exactly reverse what window.escape() (which
				// is a deprecated equivalent of encodeURIComponent()) does? In what
				// case is this code even hit? If somebody figures out what is going
				// on here, please replace this comment with an explanation.
				textMsg = decodeURIComponent(window.escape(textMsg));
			}
		}

		if (textMsg.startsWith('status:')) {
			this._onStatusMsg(
				textMsg,
				JSON.parse(textMsg.replace('status:', '').replace('statusupdate:', '')),
			);
			return;
		}

		// These can arrive very early during the startup, and never again.
		if (textMsg.startsWith('progress:')) {
			this._onProgressMsg(textMsg);
			return;
		} else if (textMsg.startsWith('jsdialog:')) {
			this._onJSDialog(textMsg, e.callback);
		} else if (textMsg.startsWith('hyperlinkclicked:')) {
			this._onHyperlinkClickedMsg(textMsg);
		} else if (textMsg.startsWith('versionhistory:')) {
			window.L.Control.VersionHistory.handleMessage(
				this._map,
				JSON.parse(textMsg.substring('versionhistory:'.length).trim()),
			);
		} else if (textMsg.startsWith('browsersetting:')) {
			window.prefs._initializeBrowserSetting(textMsg);
		} else if (textMsg.startsWith('remotelinks:')) {
			const links = JSON.parse(textMsg.substring('remotelinks:'.length + 1));
			app.remoteLinks = links.documents || [];
			// The files the sections of a text document link to, next to the
			// sources of slides.
			app.linkedFileStatus = links.files || [];
			this._map.fire('remotelinks', {
				documents: app.remoteLinks,
				files: app.linkedFileStatus,
			});
		} else if (textMsg.startsWith('linktoken:')) {
			app.linkToken = textMsg.substring('linktoken:'.length).trim();
			this._map.fire('linktoken', {
				token: app.linkToken,
			});
		} else if (textMsg.startsWith('presetconfigid:')) {
			app.presetConfigId = textMsg.substring('presetconfigid:'.length).trim();
		} else if (textMsg.startsWith('localeditors:')) {
			const previous = app.localEditorNames || [];
			app.localEditorNames = JSON.parse(
				textMsg.substring('localeditors:'.length),
			);
			// A view that has its first permission already keeps its mode:
			if (this._map._permission !== undefined)
				this._map._onLocalEditorsChanged(previous);
		} else if (textMsg.startsWith('userpresetsapplied:')) {
			app.userPresetsApplied =
				textMsg.substring('userpresetsapplied:'.length).trim() === 'true';
			this._map.fire('documentsettingsscope');
		} else if (textMsg.startsWith('documentsettingslive:')) {
			app.documentSettingsLive =
				textMsg.substring('documentsettingslive:'.length).trim() === 'true';
			// Sent again whenever someone joins or leaves, so a dialog that is
			// already open is told rather than left on what was true when it
			// was opened.
			this._map.fire('documentsettingsscope');
		} else if (textMsg.startsWith('settingssaved:')) {
			this._map.fire('settingssaved', {
				aiChange: textMsg.substring('settingssaved:'.length).trim(),
			});
		} else if (textMsg.startsWith('viewsetting:')) {
			const settingJSON = JSON.parse(
				textMsg.substring('viewsetting:'.length + 1),
			);
			app.serverConnectionService.onViewSetting(settingJSON);

			// Desktop bootstrap: the native bridge syncs the raw
			// viewsetting.json at startup (no aiConfigured/aiModelName yet).
			// Push it back via updateviewsettings so the session applies the
			// AI credentials. The handleUpdateViewSettings echo carries
			// aiConfigured, which is how we avoid re-sending and looping.
			if (window.ThisIsAnApp && settingJSON.aiConfigured === undefined) {
				this.sendMessage('updateviewsettings ' + JSON.stringify(settingJSON));
			}
		}

		if (textMsg.startsWith('downloadas:') || textMsg.startsWith('exportas:')) {
			const postMessageObj = {
				success: true,
				result: 'exportas',
				errorMsg: '',
			};

			this._map.fire('postMessage', {
				msgId: 'Action_Save_Resp',
				args: postMessageObj,
			});
			// intentional falltrough
		}

		if (!this._map._docLayer || this._handlingDelayedMessages) {
			this._delayMessage(textMsg);
		} else {
			this._map._docLayer._onMessage(textMsg, (e as SlurpMessageEvent).image);
		}
	}

	// The message names whose frames carry binary pixels after their header
	// line. Every other frame is text through to the end.
	private static readonly pixelFramePrefixes = [
		'tile:',
		'delta:',
		'slidelayer:',
		'zstdslidelayer:',
		'zstdvectorthumbnail:',
		'windowpaint:',
	];

	// A reply from a remote document, wrapped as
	// "remotedoccommandresult: source=<enc>\n<inner frame>". Unwraps the
	// header, then fires a remotedoccommandresult map event carrying the
	// persistent link of the remote link and the inner frame as an ordinary
	// (textMsg, imgBytes, imgIndex) triple, so a consumer reads it the way it
	// reads any frame.
	private _onRemoteDocCommandResult(
		textMsg: string,
		e: SlurpMessageEvent,
	): void {
		const imgBytes: Uint8Array | undefined = e.imgBytes;

		// The header is the first line; it is all of textMsg for a text frame
		// and just the wrapper line for a binary one.
		const headerEnd = textMsg.indexOf('\n');
		const header = headerEnd >= 0 ? textMsg.substring(0, headerEnd) : textMsg;

		let source = '';
		for (const token of header.split(' ')) {
			if (token.startsWith('source=')) {
				source = decodeURIComponent(token.substring('source='.length));
				break;
			}
		}

		let innerText: string;
		let innerImgIndex = 0;
		if (imgBytes !== undefined) {
			// Binary frame. The inner frame starts at imgIndex and is read like
			// any top-level frame: its first token decides its shape. A reply
			// that carries pixels (tile:, delta:, ...) is one header line then
			// the bytes; every other reply is text to the end. A text reply's
			// own body may contain newlines, so it must be taken whole and not
			// split at the first one.
			const start = e.imgIndex ?? 0;
			const newlineAt = imgBytes.indexOf(10, start);
			const spaceAt = imgBytes.indexOf(32, start);
			let tokenEnd = imgBytes.length;
			if (spaceAt >= 0) tokenEnd = spaceAt;
			if (newlineAt >= 0 && newlineAt < tokenEnd) tokenEnd = newlineAt;
			const innerFirstToken = this._utf8ToString(
				imgBytes.subarray(start, tokenEnd),
			);
			if (Socket.pixelFramePrefixes.includes(innerFirstToken)) {
				const innerHeaderEnd = newlineAt >= 0 ? newlineAt : imgBytes.length;
				innerText = this._utf8ToString(
					imgBytes.subarray(start, innerHeaderEnd),
				);
				innerImgIndex =
					innerHeaderEnd < imgBytes.length ?
						innerHeaderEnd + 1
					:	imgBytes.length;
			} else {
				innerText = this._utf8ToString(imgBytes.subarray(start));
				innerImgIndex = imgBytes.length;
			}
		} else {
			innerText = headerEnd >= 0 ? textMsg.substring(headerEnd + 1) : '';
		}

		this._map.fire('remotedoccommandresult', {
			source: source,
			textMsg: innerText,
			imgBytes: imgBytes,
			imgIndex: innerImgIndex,
		});
	}

	private static readonly appImageFramePrefixes = [
		'tile:',
		'tilecombine:',
		'delta:',
		'rendersearchresult:',
		'slidelayer:',
		'zstdslidelayer:',
		'zstdvectorprimitives:',
		'zstdvectorprimitivesdelta:',
		'zstdvectorrenderingfont:',
		'vectorrenderinggraphics:',
		'zstdvectorthumbnail:',
		'windowpaint:',
	];

	private _extractTextImg(e: SlurpMessageEvent): void {
		if (
			(window.ThisIsTheiOSApp ||
				window.ThisIsTheWindowsApp ||
				window.ThisIsTheMacOSApp ||
				window.ThisIsTheEmscriptenApp ||
				window.ThisIsTheQtApp) &&
			typeof e.data === 'string'
		) {
			// Another fix for issue #5843 limit splitting on the first newline
			// to only certain message types on iOS. Also, fix mangled UTF-8
			// text on iOS in jsdialogs when using languages like Greek and
			// Japanese by only setting the image bytes for only the same set
			// of message types.
			const data = e.data;
			const isImageFrame = Socket.appImageFramePrefixes.some((prefix) =>
				data.startsWith(prefix),
			);
			if (isImageFrame) {
				let index: number;
				index = e.data.indexOf('\n');
				if (index < 0) index = e.data.length;
				e.imgBytes = new Uint8Array(e.data.length);
				for (let i = 0; i < e.data.length; i++) {
					e.imgBytes[i] = e.data.charCodeAt(i);
				}
				e.imgIndex = index + 1;
				e.textMsg = e.data.substring(0, index);
			} else {
				e.textMsg = e.data;
			}
		} else if (typeof e.data === 'string') {
			e.textMsg = e.data;
		} else if (typeof e.data === 'object') {
			this._extractCopyObject(e);
		}
		e.isComplete = function () {
			if (this.image) return !!this.imageIsComplete;
			return true;
		};

		const isTile = e.textMsg.startsWith('tile:');
		const isDelta = e.textMsg.startsWith('delta:');
		if (
			!isTile &&
			!isDelta &&
			!e.textMsg.startsWith('slidelayer:') &&
			!e.textMsg.startsWith('windowpaint:')
		)
			return;

		if (e.textMsg.indexOf(' nopng') !== -1) return;

		// pass deltas through quickly.
		if (
			e.imgBytes &&
			e.imgIndex !== undefined &&
			(isTile || isDelta) &&
			e.imgBytes[e.imgIndex] != 80 /* P(ng) */
		) {
			// window.app.console.log('Passed through delta object');
			const imgEl: CoolHTMLImageElement = new Image();
			imgEl.rawData = e.imgBytes.subarray(e.imgIndex);
			imgEl.isKeyframe = isTile;
			e.image = imgEl;
			e.imageIsComplete = true;
			return;
		}

		// window.app.console.log('PNG preview');

		// lazy-loaded PNG slide previews
		const img = this._extractImage(e);
		if (isTile) {
			const imgEl: CoolHTMLImageElement = new Image();
			imgEl.src = img;
			e.image = imgEl;
			e.imageIsComplete = true;
			return;
		}

		// PNG dialog bits
		const imageElement: CoolHTMLImageElement = new Image();
		e.image = imageElement;
		imageElement.onload = function (this: Socket) {
			e.imageIsComplete = true;
			this._queueSlurpEventEmission(1);
			if (imageElement.completeTraceEvent)
				imageElement.completeTraceEvent.finish();
		}.bind(this);
		// imageElement.onerror expects a different type of handler according to tsc.
		// (event: Event | string, source?: string, lineno?: number, colno?: number, error?: Error): any;
		// So use addEventListener() for 'error' event.
		imageElement.addEventListener(
			'error',
			function (this: Socket, err: ErrorEvent) {
				window.app.console.log('Failed to load image ' + img + ' fun ' + err);
				e.imageIsComplete = true;
				this._queueSlurpEventEmission(1);
				if (imageElement.completeTraceEvent)
					imageElement.completeTraceEvent.abort();
			}.bind(this),
		);

		// This can return null.
		const traceEvt = this.createAsyncTraceEvent('loadTile');
		imageElement.completeTraceEvent = traceEvt ? traceEvt : undefined;
		imageElement.src = img;
	}

	// make profiling easier
	private _extractCopyObject(e: SlurpMessageEvent): void {
		let index: number;

		e.imgBytes = new Uint8Array(e.data as ArrayBufferLike);

		// search for the first newline which marks the end of the message
		index = e.imgBytes.indexOf(10);
		if (index < 0) index = e.imgBytes.length;

		e.textMsg = String.fromCharCode.apply(
			null,
			e.imgBytes.subarray(0, index) as unknown as number[],
		);

		e.imgIndex = index + 1;
	}

	// convert to string of bytes without blowing the stack if data is large.
	private _strFromUint8(prefix: string, data: Uint8Array): string {
		let i: number;
		const chunk = 4096;
		let strBytes = prefix;
		for (i = 0; i < data.length; i += chunk)
			strBytes += String.fromCharCode.apply(
				null,
				data.slice(i, i + chunk) as unknown as number[],
			);
		strBytes += String.fromCharCode.apply(
			null,
			data.slice(i) as unknown as number[],
		);
		return strBytes;
	}

	// A data URL for PNG bytes as tiles carry them: the leading 0x89 of the
	// PNG signature is put back when it was stripped (TileCache::appendBlob
	// removes it). A content security policy forbids blob URLs for images, so
	// the bytes travel inline as base64.
	public pngDataUrl(data: Uint8Array): string {
		let prefix = '';
		if (data[0] != 0x89) prefix = String.fromCharCode(0x89);
		return (
			'data:image/png;base64,' + window.btoa(this._strFromUint8(prefix, data))
		);
	}

	private _extractImage(e: SlurpMessageEvent): string {
		if (!e.imgBytes) {
			console.assert(
				false,
				'Called _extractImage with and event that does not have imgBytes member!',
			);
			return '';
		}

		if (e.imgIndex === undefined) {
			console.assert(false, '_extractImage: event does not have imgIndex!');
			return '';
		}

		const data = e.imgBytes.subarray(e.imgIndex);
		const img = this.pngDataUrl(data);
		if (
			window.L.Browser.cypressTest &&
			window.prefs.getBoolean('image_validation_test')
		) {
			if (!window.imgDatas) window.imgDatas = [];
			window.imgDatas.push(img);
		}
		return img;
	}

	private _buildUnauthorizedMessage(command: ServerCommand): string {
		let unauthorizedMsg = window.errorMessages.unauthorized;
		if (command.errorCode) {
			// X509_verify_cert_error_string output
			const authError = window.atob(command.errorCode);
			const verifyError = window.errorMessages.verificationerror.replace(
				'{errormessage}',
				authError,
			);
			unauthorizedMsg += ' ' + verifyError;
		}
		return unauthorizedMsg;
	}

	// Tells the user, and the host with Action_Load_Resp, that the document could not load.
	private _reportLoadFailure(
		errorType: string,
		errorMsg: string,
		errorDetail: string | undefined,
	): void {
		this._map.fire('error', {
			msg: errorMsg,
			cmd: 'socket',
			kind: 'closed',
			id: 4,
			errorDetail: errorDetail,
		});
		this._postLoadFailure(errorType, errorMsg);
	}

	// The error type and message that report a document that could not load, for the kinds of
	// the internal error that say why, or null for any other kind.
	private _buildLoadError(
		command: ServerCommand,
	): { errorType: string; errorMsg: string } | null {
		if (command.errorKind === 'unauthorized') {
			return {
				errorType: 'websocketunauthorized',
				errorMsg: this._buildUnauthorizedMessage(command),
			};
		}
		if (command.errorKind === 'storageunavailable') {
			// The storage didn't answer, or asked to come back later, so the user is told it
			// is unavailable.
			return {
				errorType: 'websocketstorageunavailable',
				errorMsg: window.errorMessages.storageunavailable,
			};
		}
		if (command.errorKind === 'configfailed') {
			// The settings that the host gives for this document, for everyone or for this user,
			// could not be loaded, so the document is not opened without them.
			return {
				errorType: 'websocketconfigfailed',
				errorMsg: window.errorMessages.configfailed,
			};
		}
		if (command.errorKind === 'accessdenied') {
			// The document's own protection, such as the key server of an encrypted document,
			// refused this user.
			return {
				errorType: 'websocketaccessdenied',
				errorMsg: window.errorMessages.accessdenied,
			};
		}
		if (command.errorKind === 'signinfailed') {
			return {
				errorType: 'websocketsigninfailed',
				errorMsg: window.errorMessages.signinfailed,
			};
		}
		return null;
	}

	private _postLoadFailure(errorType: string, errorMsg: string): void {
		this._map.fire('postMessage', {
			msgId: 'Action_Load_Resp',
			args: {
				errorType: errorType,
				success: false,
				errorMsg: errorMsg,
				result: '',
			},
		});
	}

	public manualReconnect(timeout: number): void {
		if (this._map._docLayer) {
			this._map._docLayer.removeAllViews();
		}
		app.idleHandler._active = false;
		this.close();
		clearTimeout(this.timer);
		setTimeout(function () {
			try {
				app.idleHandler._activate();
			} catch (error) {
				window.app.console.warn('Cannot activate map');
			}
		}, timeout);
	}

	private _showDocumentConflictPopUp(errorDetail?: string): void {
		const buttonList: { id: string; text: string }[] = [];
		const callbackList: { id: string; func_: (() => void) | null }[] = [];

		buttonList.push({ id: 'cancel-conflict-popup', text: _('Cancel') });
		callbackList.push({ id: 'cancel-conflict-popup', func_: null });

		buttonList.push({ id: 'discard-button', text: _('Discard') });
		buttonList.push({ id: 'overwrite-button', text: _('Overwrite') });

		callbackList.push({
			id: 'discard-button',
			func_: function (this: Socket) {
				this.sendMessage('closedocument');
			}.bind(this),
		});

		callbackList.push({
			id: 'overwrite-button',
			func_: function (this: Socket) {
				this.sendMessage('savetostorage force=1');
			}.bind(this),
		});

		if (!this._map['wopi'].UserCanNotWriteRelative) {
			buttonList.push({ id: 'save-to-new-file', text: _('Save to new file') });
			callbackList.push({
				id: 'save-to-new-file',
				func_: function (this: Socket) {
					let filename = this._map['wopi'].BaseFileName;
					if (filename) {
						filename = app.LOUtil.generateNewFileName(filename, '_new');
						this._map.saveAs(filename);
					}
				}.bind(this),
			});
		}

		const title = _('Document has been changed');
		const message = _(
			'Document has been changed in storage. What would you like to do with your unsaved changes?',
		);

		this._map.uiManager.showModalWithCustomButtons(
			'document-conflict-popup',
			title,
			message,
			false,
			buttonList,
			callbackList,
			errorDetail,
		);
	}

	private _askForDocumentPassword(passwordType: string, msg: string): void {
		// Runs when the user dismisses the dialog
		const giveUp = (): void => {
			if (passwordType === 'to-modify') {
				this._map._docPassword = '';
				this._map.loadDocument();
			} else if (window.ThisIsAnApp && !window.ThisIsTheEmscriptenApp) {
				window.postMobileMessage('BYE');
			} else {
				this._map.fire('postMessage', { msgId: 'UI_Cancel_Password' });
				this._map.hideBusy();
				this._map.fire('loadgivenup');
			}
		};

		this._map.uiManager.showInputModal(
			'password-popup',
			'',
			msg,
			'',
			_('OK'),
			(data: string): void => {
				this._map._docPassword = data;
				if (window.ThisIsAnApp) {
					window.postMobileMessage('loadwithpassword password=' + data);
				}
				this._map.loadDocument();
			},
			true /* password input */,
			giveUp,
		);
	}

	// Tells the user and the host that the document has a new name and is about to reload.
	private _onFileRenamed(command: ServerCommand): void {
		// The preview and the desktop apps have no document name field.
		this._map.uiManager.documentNameInput?.showLoadingAnimation();
		// A host may answer without a name. The reload then brings the name of the document.
		if (!command.filename) return;
		this._map['wopi'].onRenameFile(
			this._withDocumentExtension(decodeURIComponent(command.filename)),
		);
		this._map.fire('postMessage', {
			msgId: 'File_Rename',
			args: {
				NewName: command.filename,
			},
		});
	}

	// A rename keeps the extension of the document, and a host may leave it out of the new name.
	private _withDocumentExtension(name: string): string {
		const currentName = this._map['wopi'].BaseFileName || '';
		const dot = currentName.lastIndexOf('.');
		const extension = dot > 0 ? currentName.substring(dot) : '';
		return name.toLowerCase().endsWith(extension.toLowerCase()) ?
				name
			:	name + extension;
	}

	private _renameOrSaveAsCallback(
		textMsg: string,
		command: ServerCommand,
	): void {
		this._map.hideBusy();

		// The Url in the answer of the host to RenameFile is optional. Without one the document
		// reloads from the address it already has.
		if (textMsg.startsWith('renamefile:')) this._onFileRenamed(command);

		if (
			command !== undefined &&
			command.url !== undefined &&
			command.url !== ''
		) {
			const url = command.url;

			// A remote document that this page edits stays open.
			if (window.collab.isLocalEdit() && textMsg.startsWith('saveas:')) {
				// The saved file is a copy on this computer, and the URL names it.
				const fileName = decodeURIComponent(
					url.split('?')[0].split('/').pop() as string,
				);
				this._map.uiManager.showSnackbar(
					_(
						'A copy was saved as {filename}. This window still shows the remote document.',
					).replace('{filename}', () => fileName),
				);
				return;
			}

			// setup for loading the new document, and trigger the load
			const docUrl = url.split('?')[0];
			this._map.options.doc = docUrl;
			// After save-as op, we may connect to another server, then
			// code will think that server has restarted. In this case,
			// we don't want to reload the page (detect the file name is
			// different).
			this._map.options.previousWopiSrc = this._map.options.wopiSrc;
			this._map.options.wopiSrc = docUrl;
			window.wopiSrc = this._map.options.wopiSrc;

			if (textMsg.startsWith('saveas:')) {
				const accessToken = this._getParameterByName(url, 'access_token');
				let accessTokenTtl = this._getParameterByName(url, 'access_token_ttl');
				const noAuthHeader = this._getParameterByName(url, 'no_auth_header');

				if (accessToken !== '') {
					if (accessTokenTtl === '') {
						accessTokenTtl = '0';
					}
					this._map.options.docParams = {
						access_token: accessToken,
						access_token_ttl: accessTokenTtl,
					};
					if (noAuthHeader == '1' || noAuthHeader == 'true') {
						this._map.options.docParams.no_auth_header = noAuthHeader;
					}
				}

				if (this._map._recovered) this._map.fire('recoveredsaved');

				// if this is save-as, we need to load the document with
				// edit permission otherwise the user has to close the
				// doc then re-open it again in order to be able to
				// edit.
				app.requestPermission('edit');
				this._map._isDraft = false;
				// Unknown until the reply to the init pass below: the reload must
				// not keep the format of the file it replaced. A reconnect runs no
				// init pass, and keeps the format.
				this._map.documentFormat = undefined;
				this.close();
				if (window.ThisIsTheQtApp || window.ThisIsTheWindowsApp) {
					window.postMobileMessage('loaddocument url=' + this._map.options.doc);
					this.socket?.onopen(new Event('open'));
				}
				this._map.loadDocument();
				this._map.sendInitUNOCommands();
				Util.ensureValue(command.filename);
				this._map.fire('postMessage', {
					msgId: 'Action_Save_Resp',
					args: {
						success: true,
						fileName: decodeURIComponent(command.filename),
					},
				});
			}
		}
		// let name = command.name; - ignored, we get the new name via the wopi's BaseFileName
	}

	/* _onMessage() subtasks */

	// 'coolserver ' message.
	// returns boolean whether or not to return immediately from _onMessage().
	private _onCoolServerMsg(textMsg: string): boolean {
		// This must be the first message, unless we reconnect.
		let oldVersion = '';
		let sameFile = true;
		// Check if we are reconnecting.
		if (this.WSDServer && this.WSDServer.Id) {
			// Yes we are reconnecting.
			// If our connection was lost and is ready again, we will not need to refresh the page.
			oldVersion = this.WSDServer.Version;

			window.app.console.assert(
				this._map.options.wopiSrc === window.wopiSrc,
				'wopiSrc mismatch!: ' +
					this._map.options.wopiSrc +
					' != ' +
					window.wopiSrc,
			);
			// If another file is opened, we will not refresh the page.
			if (this._map.options.previousWopiSrc && this._map.options.wopiSrc) {
				if (this._map.options.previousWopiSrc !== this._map.options.wopiSrc)
					sameFile = false;
			}
		}

		this.WSDServer = JSON.parse(
			textMsg.substring(textMsg.indexOf('{')),
		) as WSDServerInfo;

		if (oldVersion && sameFile) {
			if (this.WSDServer.Version !== oldVersion) {
				let reloadMessage = _(
					'Server is now reachable. We have to refresh the page now.',
				);
				if (window.mode.phoneView())
					reloadMessage = _('Server is now reachable...');

				const reloadFunc = function () {
					window.location.reload();
				};
				if (!this._map['wopi'].DisableInactiveMessages)
					this._map.uiManager.showSnackbar(
						reloadMessage,
						_('RELOAD'),
						reloadFunc,
					);
				else
					this._map.fire('postMessage', {
						msgId: 'Reloading',
						args: { Reason: 'Reconnected' },
					});
				setTimeout(reloadFunc, 5000);
			}
		}
		if (window.indirectSocket) {
			if (
				window.expectedServerId &&
				window.expectedServerId != this.WSDServer.Id
			) {
				if (this.IndirectSocketReconnectCount++ >= 3) {
					let msg = window.errorMessages.clusterconfiguration.replace(
						'{productname}',
						app.util.getProductName(),
					);
					msg = msg.replace('{0}', window.expectedServerId);
					msg = msg.replace('{1}', window.routeToken);
					msg = msg.replace('{2}', this.WSDServer.Id);
					this._map.uiManager.showInfoModal(
						'wrong-server-modal',
						_('Cluster configuration warning'),
						msg,
						'',
						_('OK'),
						null,
						false,
					);
					this.IndirectSocketReconnectCount = 0;
				} else {
					this._map.showBusy(_('Wrong server, reconnecting...'), false);
					// Ask the controller to check the tokens before
					// manualReconnect, which closes the socket and
					// stops outgoing messages.
					this.sendMessage('routetokensanitycheck');
					this.manualReconnect(3000);
					return true;
				}
			}
		}

		Socket.setServerInfo(this.WSDServer);

		// TODO: For now we expect perfect match in protocol versions
		if (this.WSDServer.Protocol !== this.ProtocolVersionNumber) {
			this._map.fire('error', {
				msg:
					window.mode.isCODesktop() ?
						_('Unsupported version.')
					:	_('Unsupported server version.'),
			});
		}

		return false;
	}

	public static setServerInfo(server: Partial<WSDServerInfo>): void {
		Object.assign(window.app.serverInfo, {
			coolwsdVersion: server.Version || '',
			coolwsdHash: server.Hash || '',
			serverId: server.Id || '',
			wsdOptions: server.Options || '',
		});
	}

	// 'lokitversion ' message.
	private _onLokitVersionMsg(textMsg: string): void {
		const lokitVersionObj = JSON.parse(textMsg.substring(textMsg.indexOf('{')));

		this.TunnelledDialogImageCacheSize =
			lokitVersionObj.tunnelled_dialog_image_cache_size;
	}

	// 'osinfo ' message.
	private _onOsInfoMsg(textMsg: string) {
		const osInfo = textMsg.replace('osinfo ', '');
		window.app.serverInfo.osInfo = osInfo;
	}

	// 'clipboardkey:' message.
	private _onClipboardKeyMsg(textMsg: string): void {
		const key = textMsg.substring('clipboardkey: '.length);
		if (this._map._clip) this._map._clip.setKey(key);
	}

	// 'hybridpdf:' message. The PDF carries the document it was made from. With 'edit', this view
	// opened read-only only because the file is a PDF, and it may edit the document now. It
	// becomes writable here, and the file mode message that follows switches it to edit.
	private _onHybridPDFMsg(textMsg: string): void {
		app.file.isHybridPDF = true;
		if (textMsg.substring('hybridpdf:'.length).trim() !== 'edit') return;

		if (this._map['wopi']) this._map['wopi'].UserCanWrite = true;
		app.setPermission('edit');
		app.file.disableSidebar = app.isReadOnly();
	}

	// 'perm:' message.
	private _onPermMsg(textMsg: string): void {
		const perm = textMsg.substring('perm:'.length).trim();

		// Never make the permission more permissive than it originally was.
		if (!app.isReadOnly()) app.setPermission(perm);

		this.applyFilePermission();

		app.file.disableSidebar = app.isReadOnly();
	}

	// Give a loaded view the file permission. A loading view gets it with its status reply.
	private applyFilePermission(): void {
		if (this._map._docLayer && this._map._docLoaded)
			this._map.setPermission(app.file.permission);
	}

	// 'filemode:' message.
	private _onFileModeMsg(textMsg: string): void {
		const json = JSON.parse(textMsg.substring('filemode:'.length).trim());

		// Never make the permission more permissive than it originally was.
		if (!app.isReadOnly() && json.readOnly) {
			app.setPermission('readonly');
		}

		this.applyFilePermission();

		// Store the view mode extensions list from server configuration
		if (json.viewModeExtensions) {
			app.file.viewModeExtensions = json.viewModeExtensions;
		}

		app.setCommentEditingPermission(json.editComment); // May be allowed even in readonly mode.
		app.setRedlineManagementAllowed(json.manageRedlines); // May be allowed even in readonly mode.

		// The welcome slideshow loads from the app's own read-only files, and a
		// document the user asked to open read-only needs no reason for it. An app
		// that loads the page again for a document that stays open says whether the
		// user dismissed the notice on the earlier page.
		if (
			json.readOnlyFile &&
			!window.coolParams.get('welcome') &&
			window.coolParams.get('permission') !== 'readonly' &&
			window.coolParams.get('readonlynoticedismissed') !== 'true'
		) {
			this._map.once('docloaded', (e: { status: boolean }) => {
				if (!e.status) return;
				this._map.uiManager.showSnackbar(
					_(
						'This file cannot be written, so the document opened read-only. Use Save As to keep your changes in a new file.',
					),
					null,
					null,
					-1,
					false,
					true,
					true,
					() => {
						if (
							window.ThisIsTheWindowsApp ||
							window.ThisIsTheQtApp ||
							window.ThisIsTheMacOSApp
						)
							window.postMobileMessage('READONLYNOTICEDISMISSED');
					},
				);
			});
		}
	}

	// 'wopi:' message.
	private _onWopiMsg(textMsg: string): void {
		// Handle WOPI related messages
		const wopiInfo = JSON.parse(textMsg.substring(textMsg.indexOf('{')));
		if (window.ThisIsAnApp) Object.assign(wopiInfo, window.codaRemoteFileInfo);

		this._map.fire('wopiprops', wopiInfo);
	}

	// 'loadstorage: ' message.
	private _onLoadStorageMsg(textMsg: string): void {
		if (textMsg.substring(textMsg.indexOf(':') + 2) === 'failed') {
			window.app.console.debug('Loading document from a storage failed');
			this._map.fire('postMessage', {
				msgId: 'App_LoadingStatus',
				args: {
					Status: 'Failed',
				},
			});
		}
	}

	// 'lastmodtime: ' message.
	private _onLastModTimeMsg(textMsg: string): void {
		const time = textMsg.substring(textMsg.indexOf(' ') + 1);
		this._map.updateModificationIndicator(time);
		// Sent on load and after every upload, so the WOPI host can track the mtime in storage
		this._map.fire('postMessage', {
			msgId: 'Doc_LastModifiedTime',
			args: { LastModifiedTime: time },
		});
	}

	private _onServerLoadTimingsMsg(payload: string): void {
		const parsed: { [k: string]: number } = {};
		for (const tok of payload.split(/\s+/)) {
			if (!tok) continue;
			const eq = tok.indexOf('=');
			if (eq < 0) continue;
			const k = tok.substring(0, eq);
			const v = Number(tok.substring(eq + 1));
			if (!isFinite(v)) continue;
			parsed[k] = v;
		}
		this._map._serverLoadTimings = parsed;
		if (this._map._debug && this._map._debug.dumpServerLoadTimings) {
			this._map._debug.dumpServerLoadTimings();
		}
	}

	// 'commandresult: ' message.
	private _onCommandResultMsg(textMsg: string): void {
		const commandresult = JSON.parse(textMsg.substring(textMsg.indexOf('{')));
		if (
			commandresult['command'] === 'savetostorage' ||
			commandresult['command'] === 'save'
		) {
			const postMessageObj = {
				success: commandresult['success'],
				result: commandresult['result'],
				errorMsg: commandresult['errorMsg'],
			};

			this._map.fire('postMessage', {
				msgId: 'Action_Save_Resp',
				args: postMessageObj,
			});
		} else if (commandresult['command'] === 'load') {
			const postMessageObj = {
				success: commandresult['success'],
				result: commandresult['result'],
				errorMsg: commandresult['errorMsg'],
			};
			this._map.fire('postMessage', {
				msgId: 'Action_Load_Resp',
				args: postMessageObj,
			});
		}
	}

	// 'inputapplied: ' message.
	private _onInputAppliedMessage(textMessage: string): void {
		const sequence = cool.InputSequence.readFrom(textMessage);
		if (sequence !== undefined) RenderManager.inputApplied(sequence);
	}

	// The controller is handing the document to another server. window.migrating keeps the
	// client off the controller for the reconnect that follows, because the new route is
	// already in hand. Nothing guarantees the rest of the exchange arrives, so after this long
	// the timer puts the permission back and makes the connection again, which asks the
	// controller for a fresh route. The server gives the handover
	// indirection_endpoint.migration_timeout_secs, 180 by default, so this is comfortably
	// longer.
	private static readonly MigrationTimeoutMs: number = 240000;

	private beginMigration(): void {
		this.endMigration();
		window.migrating = true;
		this._migrationTimer = setTimeout(() => {
			window.app.console.warn(
				'Migration did not complete, asking the controller again',
			);
			this.endMigration();
			this._map.setPermission(app.file.permission);
			this.manualReconnect(2000);
		}, Socket.MigrationTimeoutMs);
	}

	private endMigration(): void {
		if (this._migrationTimer !== undefined) {
			clearTimeout(this._migrationTimer);
			this._migrationTimer = undefined;
		}
		window.migrating = false;
	}

	// 'migrate: ' message.
	private _onMigrateMsg(textMsg: string): void {
		let migrate;
		try {
			migrate = JSON.parse(textMsg.substring(textMsg.indexOf('{')));
		} catch {
			window.app.console.error('Unparseable migrate message: ' + textMsg);
			return;
		}
		const afterSave = migrate.afterSave as boolean;
		app.idleHandler._serverRecycling = false;
		if (!afterSave) {
			this.beginMigration();
			this._map.uiManager.closeAll();
			if (this._map.isEditMode()) {
				this._map.setPermission('view');
				this._map.uiManager.showSnackbar(
					_('Document is getting migrated'),
					null,
					null,
					3000,
				);
			}
			if (migrate.saved) {
				window.routeToken = migrate.routeToken;
				window.expectedServerId = migrate.serverId;
				this.manualReconnect(2000);
			}
			return;
		}
		// even after save attempt, if document is unsaved reset the file permission
		if (migrate.saved) {
			window.routeToken = migrate.routeToken;
			window.expectedServerId = migrate.serverId;
			this.manualReconnect(2000);
		} else {
			this._map.setPermission(app.file.permission);
			this.endMigration();
		}
	}

	// Tells the user why the document reloaded, once the new version has loaded.
	private _explainConflictReload(e: { status: boolean }): void {
		if (!e.status) return;
		this._map.off('docloaded', this._explainConflictReload, this);
		this._map.uiManager.showSnackbar(
			_(
				'Document has been changed in storage, so it was reloaded with the new version.',
			),
			null,
			null,
			-1,
			false,
			true,
		);
	}

	// 'close: ' message.
	private _onCloseMsg(textMsg: string): void {
		textMsg = textMsg.substring('close: '.length);
		const postMsgData: any = {};
		let showMsgAndReload = false;
		// This is due to document owner terminating the session
		if (textMsg === 'ownertermination') {
			postMsgData['Reason'] = 'OwnerTermination';
		} else if (textMsg === 'idle' || textMsg === 'oom') {
			app.idleHandler._documentIdle = true;
			this._map._docLayer._documentInfo = undefined;
			postMsgData['Reason'] = 'DocumentIdle';
			if (textMsg === 'oom') postMsgData['Reason'] = 'OOM';
		} else if (textMsg === 'shuttingdown') {
			postMsgData['Reason'] = 'ShuttingDown';
			app.idleHandler._active = false;
			app.idleHandler._serverRecycling = true;
		} else if (textMsg === 'docdisconnected') {
			postMsgData['Reason'] = 'DocumentDisconnected';
		} else if (textMsg === 'recycling') {
			app.idleHandler._active = false;
			app.idleHandler._serverRecycling = true;

			// Prevent reconnecting the world at the same time.
			const min = 5000;
			const max = 10000;
			const timeoutMs = Math.floor(Math.random() * (max - min) + min);

			clearTimeout(this.timer);
			this.timer = setInterval(() => {
				// Connected, or given up on with a fatal error: cancel timer and dialog.
				if (this.connected() || this._map._fatal) {
					clearTimeout(this.timer);
					return;
				}

				try {
					this._map.loadDocument(this.socket);
				} catch (error) {
					window.app.console.warn('Cannot load document.');
				}
			}, timeoutMs);
		} else if (textMsg.startsWith('documentconflict')) {
			showMsgAndReload = true;
			// The map holds a listener with the same context only once.
			this._map.on('docloaded', this._explainConflictReload, this);
		} else if (textMsg.startsWith('versionrestore:')) {
			textMsg = textMsg.substring('versionrestore:'.length).trim();
			if (textMsg === 'prerestore_ack') {
				this._map.fire('postMessage', {
					msgId: 'App_VersionRestore',
					args: { Status: 'Pre_Restore_Ack' },
				});
				showMsgAndReload = true;
			}
		} else if (textMsg.startsWith('reloadafterrename')) {
			showMsgAndReload = true;
		}

		if (showMsgAndReload) {
			if (this._map._docLayer) {
				this._map._docLayer.removeAllViews();
			}
			// Detach all the handlers from current socket, otherwise _onSocketClose tries to reconnect again
			// However, we want to reconnect manually here.
			this.close();

			// Reload the document
			app.idleHandler._active = false;
			clearTimeout(this.timer);
			this.timer = setInterval(() => {
				try {
					// Activate and cancel timer and dialogs.
					app.idleHandler._activate();
				} catch (error) {
					window.app.console.warn('Cannot activate map');
				}
			}, 3000);
		}

		// The socket can close before this message is handled, and the server closed it on purpose.
		this._clearConnectionLost();

		// Close any open dialogs first. The reason for a fatal error stays.
		if (this._map._fatal) this._map.fire('closealldialogs');
		else this._map.uiManager.closeAll();

		if (textMsg === 'idle' || textMsg === 'oom') {
			app.idleHandler._dim();
			RenderManager.discardAllCache();
		}

		if (postMsgData['Reason']) {
			// Tell WOPI host about it which should handle this situation
			this._map.fire('postMessage', {
				msgId: 'Session_Closed',
				args: postMsgData,
			});
		}

		if (textMsg === 'ownertermination') {
			this._map.remove();
		}
	}

	private _showCollabConflictWait(userNames: string | undefined): void {
		const waitDialogId = this._map.uiManager.generateModalId(
			'collab-conflict-wait',
		);
		if (document.getElementById(waitDialogId)) {
			return;
		}

		this._map.uiManager.showInfoModal(
			'collab-conflict-wait',
			'',
			_(
				'Waiting for %USERS to decide which version of this document to keep. The document opens here once they decide.',
			).replace('%USERS', decodeURIComponent(userNames || '')),
			null,
			_('Close'),
			() => {
				// No action runs while a dialog is open, so the message goes first:
				clearTimeout(this.timer);
				this._map.uiManager.closeModal(waitDialogId);
				app.dispatcher.dispatch('closeapp');
				return true;
			},
		);
	}

	// 'signin: <address> [origin=<origin>] [retry] [again]' message.
	private _onSignInMsg(textMsg: string): void {
		const parts = textMsg.substring('signin: '.length).split(' ');
		const origin = parts.find((part) => part.startsWith('origin='));
		const wopi = this._map['wopi'];
		const again = parts.includes('again');
		const firstSignIn = !again && !SignInPage.isShown();
		SignInPage.show(parts[0], parts.includes('retry'), again);
		if (origin) wopi.PostMessageOrigin = origin.substring('origin='.length);
		// A WOPI host shows the frame once it has Frame_Ready, so the sign-in page shows too.
		if (firstSignIn) wopi.sendFrameReady();
	}

	private _closeCollabConflictWait(): void {
		const waitDialogId = this._map.uiManager.generateModalId(
			'collab-conflict-wait',
		);
		if (document.getElementById(waitDialogId)) {
			this._map.uiManager.closeModal(waitDialogId);
		}
	}

	// 'error: ' message.
	// returns true if the caller need to exit immediately.
	private _onErrorMsg(textMsg: string, command: ServerCommand): boolean {
		const errorMessages = window.errorMessages;
		let msg = '';
		let passwordType: string = '';
		if (
			(textMsg.startsWith('error:') &&
				(command.errorCmd === 'storage' || command.errorCmd === 'saveas')) ||
			command.errorCmd === 'downloadas' ||
			command.errorCmd === 'exportas'
		) {
			if (command.errorCmd !== 'storage') {
				this._map.fire('postMessage', {
					msgId: 'Action_Save_Resp',
					args: {
						success: false,
						result: command.errorKind,
					},
				});
			}

			this._map.hideBusy();

			// The desktop apps prompt with Save As from the result of a save.
			// A Save As that the engine could not write has no result, so the
			// prompt shows from here. A storage error keeps its dialog.
			if (
				(window.ThisIsTheQtApp || window.ThisIsTheWindowsApp) &&
				command.errorKind === 'savefailed' &&
				command.errorCmd === 'saveas'
			) {
				this._map._showSaveFailedPrompt(
					command.errorDetail,
					command.filename ? decodeURIComponent(command.filename) : undefined,
				);
				return true; // caller should exit immediately.
			}
			// The engine reports the same failed Save As again, and another
			// error dialog would close the prompt.
			if (
				(window.ThisIsTheQtApp || window.ThisIsTheWindowsApp) &&
				this._map._saveFailedPrompt &&
				(command.errorCmd === 'saveas' || command.errorCmd === 'exportas')
			)
				return true; // caller should exit immediately.

			let storageError: string | undefined = undefined;
			let storageErrorDetail = command.errorDetail;
			if (command.errorKind === 'savediskfull') {
				storageError = errorMessages.storage.savediskfull;
			} else if (command.errorKind === 'savetoolarge') {
				storageError = errorMessages.storage.savetoolarge;
			} else if (command.errorKind === 'savefailed') {
				storageError = errorMessages.storage.savefailed;
			} else if (command.errorKind === 'renamefailed') {
				storageError = errorMessages.storage.renamefailed;
			} else if (command.errorKind === 'saveunauthorized') {
				storageError = errorMessages.storage.saveunauthorized;
			} else if (command.errorKind === 'saveprecondition') {
				// The host refused the document and says why: that is the message,
				// not a technical detail. Ours stands in when it gave none.
				storageError =
					storageErrorDetail || errorMessages.storage.saveprecondition;
				storageErrorDetail = undefined;
			} else if (command.errorKind === 'saveasfailed') {
				storageError = errorMessages.storage.saveasfailed;
			} else if (command.errorKind === 'loadfailed') {
				storageError = errorMessages.storage.loadfailed;
				// Since this is a document load failure, wsd will disconnect the socket anyway,
				// better we do it first so that another error message doesn't override this one
				// upon socket close.
				this.close();
			} else if (command.errorKind === 'documentconflict') {
				console.error(
					'Document conflict: storage copy changed underneath unsaved edits.',
					'\nTechnical details: ' + command.errorDetail,
				);
				if (this._map.isReadOnlyMode())
					return true; // caller should exit immediately.
				else this._showDocumentConflictPopUp(command.errorDetail);

				return true; // caller should exit immediately.
			}

			// Skip empty errors (and allow for suppressing errors by making them blank).
			if (storageError && storageError != '') {
				// Parse the storage url as link
				const tmpLink = document.createElement('a');
				tmpLink.href = this._map.options.doc;
				// Insert the storage server address to be more friendly
				storageError = storageError.replace('%storageserver', tmpLink.host);

				// show message to the user in Control.AlertDialog
				this._map.fire('warn', {
					msg: storageError,
					errorDetail: storageErrorDetail,
				});

				// send to wopi handler so we can respond
				const postMessageObj = {
					success: false,
					cmd: command.errorCmd,
					result: command.errorKind,
					errorMsg: storageError,
				};

				this._map.fire('postMessage', {
					msgId: 'Action_Save_Resp',
					args: postMessageObj,
				});

				return true; // caller should exit immediately.
			}
		} else if (textMsg.startsWith('error:') && command.errorCmd === 'save') {
			this._map.saveState?.showSaveFailedStatus();
			// A session that cannot write refuses the save and sends no result,
			// so the refusal prompts in place of one. The engine's own report
			// of a failed save has another kind.
			if (window.ThisIsTheQtApp || window.ThisIsTheWindowsApp) {
				if (command.errorKind === 'savefailed')
					this._map._nativeSaveFailed(false);
				return true; // caller should exit immediately.
			}
		} else if (
			textMsg.startsWith('error:') &&
			command.errorCmd === 'renamefile'
		) {
			// A rename the server turns down otherwise falls through to the
			// generic report, which only names the command and the kind of
			// error the message carried.
			this._map.hideBusy();
			this._map.fire('warn', {
				msg:
					command.errorKind === 'invalid' ?
						_('Please enter a valid document name.')
					:	errorMessages.storage.renamefailed,
			});

			return true; // caller should exit immediately.
		} else if (
			textMsg.startsWith('error:') &&
			command.errorCmd === 'internal'
		) {
			this._map.hideBusy();
			this._map._fatal = true;
			// Nothing to load again: stop asking for the document.
			clearTimeout(this.timer);
			this.timer = undefined;
			this._map.fire('loadgivenup');
			if (command.errorKind === 'diskfull') {
				this._map.fire('error', {
					msg: errorMessages.diskfull,
					errorDetail: command.errorDetail,
				});
			} else if (command.errorKind === 'accessrevoked') {
				// The host took this user's access away, after a security label
				// change. The error ends the session, and the host is told why.
				SessionEndedPage.show(errorMessages.accessrevoked);
				this._map.fire('postMessage', {
					msgId: 'Session_Closed',
					args: { Reason: 'AccessRevoked' },
				});
			} else if (command.errorKind === 'accessunverified') {
				// The host gave no decision on this user's access after a security
				// label change, and the server closed the view. Loading the page
				// again opens the document anew, and the host is asked again.
				window.location.reload();
			} else {
				const loadError = this._buildLoadError(command);
				if (loadError) {
					// This branch closes the socket itself, and that close reports nothing, so the
					// user is told here, as when the socket closes before this message is read.
					this._reportLoadFailure(
						loadError.errorType,
						loadError.errorMsg,
						command.errorDetail,
					);
				}
			}

			if (this._map._docLayer) {
				this._map._docLayer.removeAllViews();
				this._map._docLayer._resetClientVisArea();
			}
			this.close();

			return true; // caller should exit immediately.
		} else if (textMsg.startsWith('error:') && command.errorCmd === 'load') {
			this._map.hideBusy();
			this.close();

			const errorKind = command.errorKind ? command.errorKind : '';
			let passwordNeeded = false;
			if (errorKind.startsWith('passwordrequired')) {
				passwordNeeded = true;
				msg = '';
				passwordType = errorKind.split(':')[1];
				if (passwordType === 'to-view') {
					msg += _('Document requires password to view.');
				} else if (passwordType === 'to-modify') {
					msg += _('Document requires password to modify.');
					msg += ' ';
					msg += _('Hit Cancel to open in view-only mode.');
				}
			} else if (errorKind.startsWith('wrongpassword')) {
				passwordNeeded = true;
				msg = _('Wrong password provided. Please try again.');
			} else if (errorKind.startsWith('faileddocloading')) {
				this._map._recovered = false;
				this._map._fatal = true;
				this._map.fire('error', {
					msg: errorMessages.faileddocloading,
					errorDetail: command.errorDetail,
				});
			} else if (errorKind.startsWith('docloadtimeout')) {
				this._map._fatal = true;
				this._map.fire('error', { msg: errorMessages.docloadtimeout });
			} else if (errorKind.startsWith('docunloading')) {
				// The document is unloading. Have to wait a bit. User activity is
				// held off while it unloads, so the timer below is the one thing
				// that asks for the document again. The hold is dropped when the
				// next socket opens.
				app.idleHandler._active = false;
				app.idleHandler._serverRecycling = true;

				// A conflict with what this page uploaded waits for as long as the other users take
				// to decide (as the upload already holds the changes of this page):
				const waitsForConflict = errorKind === 'docunloading:collabconflict';

				clearTimeout(this.timer);
				if (waitsForConflict) {
					// Counted as retrying (where a closing socket reports no error), but without
					// nearing the limit:
					this.ReconnectCount = 1;
				} else if (this.ReconnectCount++ >= 10) {
					this._map.fire('error', { msg: errorMessages.docunloadinggiveup });
					if (!this._map._docLoadedOnce)
						this._postLoadFailure(
							'docunloadinggiveup',
							errorMessages.docunloadinggiveup,
						);
					// Give up.
					return true; // caller should exit immediately.
				}

				this.timer = setInterval(
					() => {
						// Connected, or given up on with a fatal error: cancel timer and
						// dialog.
						if (this.connected() || this._map._fatal) {
							clearTimeout(this.timer);
							this._closeCollabConflictWait();
							return;
						}

						try {
							this._map.loadDocument();
						} catch (error) {
							window.app.console.warn('Cannot load document.');
						}
						// .5, 2, 4.5, 8, 12.5, 18, 24.5, 32, 40.5 seconds
					},
					waitsForConflict ? 3000 : (
						500 * this.ReconnectCount * this.ReconnectCount
					),
				); // Quadratic back-off.

				if (waitsForConflict) {
					this._showCollabConflictWait(command.username);
				} else if (this.ReconnectCount > 1) {
					this._map.showBusy(errorMessages.docunloadingretry, false);
				}
			} else {
				// Any other load error (io, network, etc.)
				this._map._fatal = true;
				this._map.fire('error', {
					msg: errorMessages.faileddocloading,
					errorDetail: command.errorDetail,
				});
			}

			if (passwordNeeded) {
				this._askForDocumentPassword(passwordType, msg);
				return true; // caller should exit immediately.
			}
		} else if (
			textMsg.startsWith('error:') &&
			command.errorCmd === 'dialogevent' &&
			command.errorKind === 'cantchangepass'
		) {
			const msg = _('Only the document owner can change the password.');
			this._map.uiManager.showInfoModal('cool_alert', '', msg, '', _('OK'));
			return true; // caller should exit immediately.
		} else if (
			textMsg.startsWith('error:') &&
			command.errorCmd === 'editwithpassword'
		) {
			this._map.hideBusy();
			this._map._modifyPasswordProvided = false;
			if (command.errorKind === 'wrongpassword') {
				this._map._askForPasswordToModify(true);
			} else {
				const msg =
					command.errorKind === 'notallowed' ?
						_('You do not have permission to edit this document.')
					:	_('The document could not be made editable.');
				this._map.uiManager.showInfoModal('cool_alert', '', msg, '', _('OK'));
			}
			return true; // caller should exit immediately.
		} else if (
			textMsg.startsWith('error:') &&
			command.errorCmd === 'deleteobjects'
		) {
			// The objects stay, and they show again where they were taken away at once. The answer
			// names the objects, so the delete it refuses is known among several in flight.
			const named = textMsg.match(/\bids=(\S+)/);
			if (named)
				this._map.fire('deleteobjectsrefused', {
					objectIds: named[1].split(',').map(Number),
				});
			return true; // caller should exit immediately.
		} else if (
			textMsg.startsWith('error:') &&
			command.errorCmd === 'slideimport'
		) {
			this._map.fire('slideimporterror', {
				kind: command.errorKind ? command.errorKind : '',
			});
			return true; // caller should exit immediately.
		} else if (
			textMsg.startsWith('error:') &&
			command.errorCmd === 'slidelink'
		) {
			// An answer of an update names the source it was sent for, and an
			// answer of a break or of an update of one unit names that unit by
			// unit= and id=, so the answers travel on and a reader takes the
			// ones it is waiting for. The source and the identifier are
			// percent-encoded, so none of the three holds a space.
			const named = textMsg.match(/\bsource=(\S+)/);
			const unit = textMsg.match(/\bunit=(\S+)/);
			const id = textMsg.match(/\bid=(\S+)/);
			this._map.fire('slidelinkerror', {
				kind: command.errorKind ? command.errorKind : '',
				source: named ? decodeURIComponent(named[1]) : '',
				unit: unit ? unit[1] : '',
				id: id ? decodeURIComponent(id[1]) : '',
			});
			return true; // caller should exit immediately.
		} else if (textMsg.startsWith('error:') && !this._map._docLayer) {
			textMsg = textMsg.substring(6);
			if (command.errorKind === 'hardlimitreached') {
				textMsg = errorMessages.limitreachedprod;
				if (command.params) {
					textMsg = textMsg.replace('{0}', command.params[0]);
					textMsg = textMsg.replace('{1}', command.params[1]);
				}
			} else if (command.errorKind === 'serviceunavailable') {
				textMsg = errorMessages.serviceunavailable;
			}
			this._map._fatal = true;
			app.idleHandler._active = false; // Practically disconnected.
			this._map.fire('error', {
				msg: textMsg,
				errorDetail: command.errorDetail,
			});
		}

		return false;
	}

	// 'fontsmissing: ' message.
	private _onFontsMissing(textMsg: string, command: ServerCommand): void {
		const fontsMissingObj = JSON.parse(textMsg.substring(textMsg.indexOf('{')));
		let msg = ' ';
		for (let i = 0; i < fontsMissingObj.fontsmissing.length; ++i) {
			if (i > 0) msg += ', ';
			msg += fontsMissingObj.fontsmissing[i];
		}

		if (
			this._map.welcome &&
			!this._map.welcome.isGuest() &&
			this._map.welcome.shouldWelcome() &&
			window.autoShowWelcome
		) {
			setTimeout(
				function (this: Socket) {
					this._map.uiManager.showInfoModal(
						'fontsmissing',
						_('Missing Fonts'),
						msg,
						null,
						_('Close'),
					);
				}.bind(this),
				60000,
			);
		} else {
			this._map.uiManager.showInfoModal(
				'fontsmissing',
				_('Missing Fonts'),
				msg,
				null,
				_('Close'),
			);
		}
	}

	// 'info: ' message.
	private _onInfoMsg(textMsg: string, command: ServerCommand): void {
		if (command.errorKind === 'limitreached' && !this.WasShownLimitDialog) {
			this.WasShownLimitDialog = true;
			textMsg = window.errorMessages.limitreached;
			if (command.params === undefined) {
				console.error('_onInfoMsg(): command.params is undefined!');
			} else {
				textMsg = textMsg.replace('{docs}', command.params[0]);
				textMsg = textMsg.replace('{connections}', command.params[1]);
			}
			textMsg = textMsg.replace('{productname}', app.util.getProductName());
			this._map.fire('infobar', {
				msg: textMsg,
				action: app.util.getProduct(),
				actionLabel: window.errorMessages.infoandsupport,
			});
		}
	}

	// 'warn: ' message.
	private _onWarnMsg(textMsg: string, command: ServerCommand): void {
		const len = 'warn: '.length;
		textMsg = textMsg.substring(len);
		if (textMsg.startsWith('saveas:')) {
			const userName = command.username ? command.username : _('Someone');
			const message = _(
				'{username} saved this document as {filename}. Do you want to join?',
			)
				.replace('{username}', userName)
				.replace('{filename}', command.filename as string);

			this._map.uiManager.showConfirmModal(
				'save-as-warning',
				'',
				message,
				_('OK'),
				function (this: Socket) {
					this._renameOrSaveAsCallback(textMsg, command);
				}.bind(this),
			);
		}
	}

	// 'blockui: ' message.
	private _onBlockUIMsg(textMsg: string): void {
		textMsg = textMsg.substring('blockui:'.length).trim();
		let msg: string | null = null;

		if (textMsg === 'rename') {
			msg = _('The document is being renamed and will reload shortly');
		} else if (textMsg === 'switchingtooffline') {
			msg = _(
				'The document is switching to Offline mode and will reload shortly',
			);
		}

		this._map.fire('blockUI', { message: msg });
	}

	// 'blockedcommand: ' message.
	private _onBlockedCommandMsg(textMsg: string): void {
		const blockedInfo = app.socket.parseServerCmd(textMsg.substring(16));
		if (blockedInfo.errorKind === 'restricted')
			window.app.console.log(
				'Restricted command "' + blockedInfo.errorCmd + '" was blocked',
			);
		else if (blockedInfo.errorKind === 'locked')
			this._map.openUnlockPopup(blockedInfo.errorCmd as string);
	}

	// 'slidelayer: ' message.
	private _onSlideLayerMsg(
		textMsg: string,
		e: SlurpMessageEvent | MinimalMessageEvent,
	): void {
		const content = JSON.parse(textMsg.substring('slidelayer:'.length + 1));
		this._map.fire('slidelayer', {
			message: content,
			image: (e as SlurpMessageEvent).image,
		});
	}

	// 'zstdslidelayer: ' message.
	private _onZstdSlideLayerMsg(
		textMsg: string,
		e: SlurpMessageEvent | MinimalMessageEvent,
	): void {
		const content = JSON.parse(textMsg.substring('zstdslidelayer:'.length + 1));
		const event = e as SlurpMessageEvent;
		if (event.imgBytes && event.imgIndex !== undefined)
			this._map.fire('slidelayer', {
				message: content,
				imgBytes: event.imgBytes.subarray(event.imgIndex),
			});
		else window.app.console.warn('zstdslidelayer with no image');
	}

	// 'slideimport: ' message: a JSON status reply for the slide import.
	private _onSlideImportMsg(textMsg: string): void {
		const content = JSON.parse(textMsg.substring('slideimport:'.length + 1));
		this._map.fire('slideimport', { message: content });
	}

	// 'zstdvectorprimitives:' message: a zstd-compressed .uno:VectorPrimitives response.
	// Decompress the binary payload and route it through the normal
	// command-values handler.
	private _onZstdVectorPrimitivesMsg(
		e: SlurpMessageEvent | MinimalMessageEvent,
		pushed: boolean,
	): void {
		const event = e as SlurpMessageEvent;
		if (!event.imgBytes || event.imgIndex === undefined) {
			window.app.console.warn('zstdvectorprimitives with no payload');
			return;
		}
		const compressed = event.imgBytes.subarray(event.imgIndex);
		const json = new TextDecoder().decode(
			(window as any).fzstd.decompress(compressed),
		);
		// The header line carries this view's input sequence, which goes after the command
		// name, where an uncompressed response has it.
		const sequence = cool.InputSequence.readFrom(event.textMsg.split('\n')[0]);
		let type = 'unknown';
		let detail = '';
		try {
			const parsed = JSON.parse(json);
			type = parsed.type || 'unknown';
			detail = ', objects=' + (parsed.objects ? parsed.objects.length : 0);
			if (parsed.order) detail += ', order=' + parsed.order.length;
			if (parsed.version !== undefined) detail += ', version=' + parsed.version;
		} catch (error) {
			// Leave the detail empty.
		}
		this._map._debug?.vectorDataAdd(
			'content',
			compressed.length,
			json.length,
			pushed,
		);
		window.app.console.log(
			'zstd' +
				type +
				(pushed ? ' PUSHED' : ' pulled') +
				' payload: ' +
				compressed.length +
				' bytes compressed, ' +
				json.length +
				' bytes JSON' +
				detail,
		);
		const docLayer = (this._map as any)._docLayer;
		if (docLayer && docLayer._onCommandValuesMsg)
			docLayer._onCommandValuesMsg(
				'commandvalues:' +
					(sequence !== undefined ? ' inputSequence=' + sequence : '') +
					' ' +
					json,
			);
	}

	// 'zstdvectorrenderingfont:' message: the answer to a .uno:VectorRenderingFont request. The
	// first line holds the JSON, and the font file follows it, compressed with zstd.
	private _onZstdVectorRenderingFontMsg(
		e: SlurpMessageEvent | MinimalMessageEvent,
	): void {
		const event = e as SlurpMessageEvent;
		const textMsg = event.textMsg;
		const values: cool.VectorRenderingFontResponse = JSON.parse(
			textMsg.substring(textMsg.indexOf('{')),
		);
		let compressedLength = 0;
		if (
			event.imgBytes &&
			event.imgIndex !== undefined &&
			event.imgIndex < event.imgBytes.length
		) {
			const compressed = event.imgBytes.subarray(event.imgIndex);
			compressedLength = compressed.length;
			values.bytes = (window as any).fzstd.decompress(compressed);
		}
		this._map._debug?.vectorDataAdd(
			'font',
			textMsg.length + compressedLength,
			textMsg.length + (values.bytes ? values.bytes.length : 0),
			false,
		);
		window.app.console.log(
			'zstdvectorrenderingfont pulled payload: ' +
				compressedLength +
				' bytes compressed, fontId=' +
				values.fontId +
				', font=' +
				(values.bytes ? values.bytes.length : 0) +
				' bytes',
		);
		RenderManager.handleVectorRenderingFontResponse(values);
	}

	// 'vectorrenderinggraphics:' message: the answer to a .uno:VectorRenderingGraphics request.
	// The first line holds the JSON, and the bytes of the image file follow it.
	private _onVectorRenderingGraphicsMsg(
		e: SlurpMessageEvent | MinimalMessageEvent,
	): void {
		const event = e as SlurpMessageEvent;
		const textMsg = event.textMsg;
		const values: cool.VectorRenderingGraphicsResponse = JSON.parse(
			textMsg.substring(textMsg.indexOf('{')),
		);
		if (values.mime && event.imgBytes && event.imgIndex !== undefined)
			values.bytes = event.imgBytes.subarray(event.imgIndex);
		// The frame is counted whole, and its JSON is the first line.
		this._map._debug?.vectorDataAdd(
			'graphics',
			event.imgBytes ? event.imgBytes.length : textMsg.length,
			textMsg.length,
			false,
		);
		RenderManager.handleVectorRenderingGraphicsResponse(values);
	}

	// 'sliderenderingcomplete: ' message.
	private _onSlideRenderingCompleteMsg(
		textMsg: string,
		e: SlurpMessageEvent | MinimalMessageEvent,
	): void {
		const json = JSON.parse(
			textMsg.substring('sliderenderingcomplete:'.length + 1),
		);
		this._map.fire('sliderenderingcomplete', {
			message: json,
			success: json.status === 'success',
		});
	}

	// 'progress: ' message.
	private _onProgressMsg(textMsg: string): void {
		const info = JSON.parse(textMsg.substring(textMsg.indexOf('{')));
		if (!info) {
			window.app.console.error('Missing info in progress: message');
			return;
		}
		info.statusType = info.id;
		info.background = info.type == 'bg';

		if (info.id == 'find' || info.id == 'connect' || info.id == 'ready') {
			this._map.showBusy(
				window.ThisIsAnApp ? _('Loading...') : _('Connecting...'),
				true,
			);
			if (info.id == 'ready') {
				// We're connected: cancel timer and dialog.
				this.ReconnectCount = 0;
				clearTimeout(this.timer);
			}
		} else if (info.id == 'start' || info.id == 'setvalue') {
			this._map.fire('statusindicator', info);
		} else if (info.id == 'finish') {
			this._map.fire('statusindicator', info);
			this._map._fireInitComplete('statusindicatorfinish');
			// show shutting down popup after saving is finished
			// if we show the popup just after the shuttingdown message, it will be overwitten by save popup
			if (app.idleHandler._serverRecycling) {
				this._map.showBusy(_('Server is shutting down'), false);
			}
		} else {
			window.app.console.error('Unknown progress status ' + info.id);
		}
	}
}

app.definitions.Socket = Socket;
