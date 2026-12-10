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

/* global globalThis UIManager */
/* global errorMessages accessToken accessTokenTTL noAuthHeader accessHeader createOnlineModule */
/* global app $ host idleTimeoutSecs outOfFocusTimeoutSecs _ LocaleService LayoutingService DropFileOverlay CrashReportPrompt */
/* global ServerConnectionService syncAccountPresets */
/*eslint indent: [error, "tab", { "outerIIFEBody": 0 }]*/

(function (global) {


var wopiParams = {};
var wopiSrc = global.coolParams.get('WOPISrc');

if (wopiSrc !== '' && accessToken !== '') {
	wopiParams = { 'access_token': accessToken, 'access_token_ttl': accessTokenTTL };
	if (noAuthHeader == "1" || noAuthHeader == "true") {
		wopiParams.no_auth_header = noAuthHeader;
	}
}
else if (wopiSrc !== '' && accessHeader !== '') {
	wopiParams = { 'access_header': accessHeader };
}

// Debug-only: an explicit user id, sent as a WOPI param (a sibling of the
// access token, NOT part of WOPISrc, so the doc key and collaboration are
// unaffected). The test WOPI host reads it as the UserId. This lets us debug
// multi-user scenarios that the single hard-coded test user cannot. An
// explicit owner id goes the same way and names the OwnerId.
if (window.enableDebug) {
	var debugUserId = global.coolParams.get('userid');
	if (wopiSrc !== '' && debugUserId)
		wopiParams.userid = debugUserId;
	const debugOwnerId = global.coolParams.get('ownerid');
	if (wopiSrc !== '' && debugOwnerId)
		wopiParams.ownerid = debugOwnerId;
}

var filePath = global.coolParams.get('file_path');

app.localeService = new LocaleService();
app.requestPermission(global.coolParams.get('permission') || (window.mode.isInteractivePreview() ? 'readonly' : 'edit'));
app.serverConnectionService = new ServerConnectionService();
app.layoutingService = new LayoutingService();
app.pendingOnDemandRenders = 0;
app.pendingOnDemandRenderRequests = new Set();

var timestamp = global.coolParams.get('timestamp');
var target = global.coolParams.get('target') || '';
// Should the document go inactive or not
var alwaysActive = global.coolParams.get('alwaysactive');
// Cool Debug mode
var debugMode = global.coolParams.get('debug');

var docURL, docParams;
var isWopi = false;
if (wopiSrc != '') {
	docURL = decodeURIComponent(wopiSrc);
	docParams = wopiParams;
	isWopi = true;
} else {
	docURL = filePath;
	docParams = {};
}

var notWopiButIframe = global.coolParams.get('NotWOPIButIframe') != '';
var map = window.L.map('map', {
	server: host,
	doc: docURL,
	docParams: docParams,
	timestamp: timestamp,
	docTarget: target,
	documentContainer: 'document-container',
	debug: debugMode,
	// the wopi and wopiSrc properties are in sync: false/true : empty/non-empty
	wopi: isWopi,
	wopiSrc: wopiSrc,
	notWopiButIframe: notWopiButIframe,
	alwaysActive: alwaysActive,
	idleTimeoutSecs: idleTimeoutSecs,  // Dim when user is idle.
	outOfFocusTimeoutSecs: outOfFocusTimeoutSecs, // Dim after switching tabs.
});

////// Controls /////

window.L.Map.THIS = map;
app.map = map;

map.uiManager = new UIManager();
map.addControl(map.uiManager);
if (!window.L.Browser.cypressTest || global.coolParams.get('tooltips') === 'true') {
	map.tooltip = window.L.control.tooltip();
	// An open dropdown shows what its button offers, so the button's tooltip goes at once.
	map.on('dropdownopen', function () { map.tooltip.dismiss(); });
}

app.idleHandler.map = map;

// The native shell toggles these while a file is dragged over the window, so
// they must exist in both the starter screen and an open document.
app.showDropOverlay = function () { DropFileOverlay.show(); };
app.hideDropOverlay = function () { DropFileOverlay.hide(); };

if (window.coolParams.get('starterMode')) {
	if (window.ThisIsTheQtApp && !window.bridgeReady) {
		window.addEventListener('bridgeready', () => {
			map.uiManager.initializeBackstageView();
		}, { once: true });
	} else {
		map.uiManager.initializeBackstageView();
		// the Windows app asks about a crash of its last run
		CrashReportPrompt.check(map);
	}
	return;
}

// Opened straight into a document: ask once it is there.
if (window.ThisIsTheWindowsApp) {
	map.once('docloaded', function () {
		CrashReportPrompt.check(map);
	});
}

var initEmscriptenModule = function(docKind, docDescriptor) {
	globalThis.Module = { arguments: [docKind, docDescriptor] };
	globalThis.Module.onRuntimeInitialized = function() {
		map.loadDocument(global.socket);
	};
	createOnlineModule(globalThis.Module);
};

var initUI = function() {
	if (window.coolParams.get('welcome'))
		map.uiManager.initializeNonInteractiveUI();
	else
		map.uiManager.initializeBasicUI();

	if (wopiSrc === '' && filePath === '' && !window.ThisIsAnApp) {
		map.uiManager.showInfoModal('wrong-wopi-src-modal', '', errorMessages.wrongwopisrc, '', _('OK'), null, false);
	}
	if (host === '' && !window.ThisIsAnApp) {
		map.uiManager.showInfoModal('empty-host-url-modal', '', errorMessages.emptyhosturl, '', _('OK'), null, false);
	}
};

// The wait before the next try, given the wait before the last one, which is zero for the
// first try. The first wait is 2 seconds, and each later one is twice as long, up to a minute.
const _codaNextRetryDelay = function(lastDelay) {
	const firstDelay = 2 * 1000;
	const maxDelay = 60 * 1000;
	return Math.min(lastDelay * 2 || firstDelay, maxDelay);
};

// The Promise of the sign-in of a reconnect that still runs, or null.
let _codaSigningIn = null;

// Whether an upload failed and no later upload has reached storage.
let _codaHasUploadToRetry = false;

// The wait before the next try of the upload to retry, zero until a try fails.
let _codaUploadRetryDelay = 0;

// The timer of the next try of the upload to retry, or null when no try waits.
let _codaUploadRetryTimer = null;

// The number of uploads that run or wait for the one before them.
let _codaUnfinishedUploads = 0;

// The saves whose local copy is being read for their upload.
let _codaSavesBeingRead = 0;

// Settles when the upload that the page asked for last has ended.
let _codaLatestUploadEnded = Promise.resolve();

const _codaClearUploadRetryTimer = function() {
	if (_codaUploadRetryTimer === null)
		return;
	app.timerRegistry.clearTimeout(_codaUploadRetryTimer);
	_codaUploadRetryTimer = null;
};

// Storage has the local copy, or only the user can decide what storage gets.
const _codaForgetUploadToRetry = function() {
	_codaHasUploadToRetry = false;
	_codaUploadRetryDelay = 0;
	_codaClearUploadRetryTimer();
};

const _codaUpload = function(fileBytes, force) {
	// _codaReconnect signs in only when the connection is down. Every save during a sign-in
	// starts after that sign-in.
	const upload = function() {
		const send = function() {
			return global.collab.uploadFile(fileBytes, force);
		};
		_codaReconnect();
		return _codaSigningIn ? _codaSigningIn.then(send) : send();
	};

	const succeeded = function(result) {
		_codaUnfinishedUploads--;
		_codaForgetUploadToRetry();
		map._closeUploadFailedPrompt();
		return result;
	};

	// A refused upload and a forced upload end the tries. A 403 waits for a new access token or
	// for the next connection, and every other failure sets the timer of the next try.
	const failed = function(err) {
		const statusesThatPass = [401, 403, 408, 410, 423, 429];

		_codaUnfinishedUploads--;
		const isUploadRefused = err.permanent || (err.status >= 400 && err.status < 500
			&& !statusesThatPass.includes(err.status));
		if (isUploadRefused || force) {
			_codaForgetUploadToRetry();
			throw err;
		}

		_codaHasUploadToRetry = true;
		_codaClearUploadRetryTimer();
		const waitsForAccessToken = err.status === 403;
		if (waitsForAccessToken)
			throw err;

		_codaUploadRetryDelay = _codaNextRetryDelay(_codaUploadRetryDelay);
		_codaUploadRetryTimer = app.timerRegistry.setTimeout(
			'collab-upload-retry', _codaRetryUpload, _codaUploadRetryDelay);
		throw err;
	};

	_codaUnfinishedUploads++;
	// An upload starts when the one before it has ended, so it sends the time of the version
	// that the one before it put in storage.
	const uploading = _codaLatestUploadEnded.then(upload).then(succeeded, failed);
	_codaLatestUploadEnded = uploading.catch(function() {});
	return uploading;
};

// The bytes of the local copy of the document, or null when the bridge gives none.
const _codaReadLocalDocument = function() {
	return new Promise(function(resolve) {
		window.bridge.readLocalDocBytes(resolve);
	}).then(function(base64Text) {
		if (!base64Text)
			return null;
		const binaryText = atob(base64Text);
		const bytes = new Uint8Array(binaryText.length);
		for (let i = 0; i < binaryText.length; i++)
			bytes[i] = binaryText.charCodeAt(i);
		return bytes;
	});
};

// Upload the local copy that storage still lacks. An upload that runs now sends the same local
// copy, and its result decides about the next try. A try is never forced, so storage answers 409
// when it has a version that the page has not seen, and the user decides.
const _codaRetryUpload = function() {
	_codaClearUploadRetryTimer();
	if (!_codaHasUploadToRetry || _codaUnfinishedUploads > 0)
		return;

	const isRemoteDocument = !!window._codaRemoteInfo;
	const isClosing = global.collab.left;
	const isOnServer = global.collab.switchedToServer;
	if (!isRemoteDocument || isClosing || isOnServer || !window.bridge) {
		_codaForgetUploadToRetry();
		return;
	}

	_codaReadLocalDocument().then(function(bytes) {
		if (!bytes) {
			_codaForgetUploadToRetry();
			return;
		}
		if (_codaUnfinishedUploads > 0)
			return;
		return _codaUpload(bytes, false /* force */);
	}).catch(function(err) {
		window.app.console.log('CODA: upload retry failed: ' + err.message);
		if (err.status === 409)
			map._showConflictOfUploadRetry(err.message);
	});
};

// The try starts now, and the waits start from the first one again.
const _codaRetryUploadAtOnce = function() {
	_codaUploadRetryDelay = 0;
	_codaRetryUpload();
};

// Local save callback shared by COWASM and CODA remote-doc paths.
// Both flavours have already saved the document bytes locally; this
// pushes them up to the integrator via /cool/collab/put, then runs any
// queued "save-and-switch-to-server-mode" hand-off.
var _codaUploadOnSave = function(fileBytes, tag, force) {
	window.app.console.log(tag + ': uploading ' + fileBytes.length + ' bytes');
	map.fire('showbusy', {label: _('Saving...')});
	return _codaUpload(fileBytes, force).then(function() {
		window.app.console.log(tag + ': upload completed');
		map.fire('hidebusy');
		if (window._switchToServerAfterSave) {
			window._switchToServerAfterSave = false;
			window.app.console.log(tag + ': switching to server mode after save');
			window.collab.sendMessage({type: 'saved_and_switching'});
			window.switchToServerMode();
		}
	}).catch(function(err) {
		window.app.console.error(tag + ': upload failed: ' + err.message);
		map.fire('hidebusy');
		// Stay with the local document, which is the only copy of the changes:
		err.wasSwitching = window._switchToServerAfterSave;
		window._switchToServerAfterSave = false;
		throw err;
	});
};

// The address of the server with its service root, which is what comes before /browser/ in
// the path of its editor page.
const _codaServerWithServiceRoot = function(info) {
	const coolPath = info.coolPath || '';
	const browserPathIndex = coolPath.indexOf('/browser/');
	const serviceRoot = browserPathIndex > 0 ? coolPath.slice(0, browserPathIndex) : '';
	return info.coolServer + serviceRoot;
};

// The wait before the next reconnect, zero until a try fails.
let _codaReconnectDelay = 0;

// The timer of the next reconnect, or null when no try waits.
let _codaReconnectTimer = null;

// Whether the user closed the offline notice since the last successful sign-in.
let _codaOfflineNoticeDismissed = false;

const _codaOfflineNoticeText = function() {
	return _('Not connected. Your changes are kept on this computer.');
};

// A try that waits for its timer starts now, and the waits start from the first one again.
const _codaReconnectNow = function() {
	if (_codaReconnectTimer === null)
		return;

	_codaReconnectDelay = 0;
	_codaReconnect();
};

// The notice stays until the connection is back or the user closes it. The keyboard focus
// stays in the document.
const _codaShowOfflineNotice = function() {
	const text = _codaOfflineNoticeText();
	if (_codaOfflineNoticeDismissed || map.uiManager.hasSnackbar(text))
		return;

	map.uiManager.showSnackbar(
		text,
		_('Reconnect'),
		_codaReconnectNow,
		-1 /* timeout */,
		false /* hasProgress */,
		true /* withDismiss */,
		false /* focusAction */,
		function() { _codaOfflineNoticeDismissed = true; });
};

// A remote document reconnects after its collab connection drops, so others see it
// again. Each failed try doubles the wait, up to a minute.
const _codaReconnect = function() {
	if (_codaReconnectTimer !== null) {
		app.timerRegistry.clearTimeout(_codaReconnectTimer);
		_codaReconnectTimer = null;
	}

	const info = window._codaRemoteInfo;

	const isRemoteDocument = !!info;
	const isClosing = global.collab.left;
	const isOnServer = global.collab.switchedToServer;
	if (!isRemoteDocument || isClosing || isOnServer)
		return;

	// A socket that failed its sign-in can still be closing, so the sign-in state decides.
	const isSignedInOrSigningIn = global.collab.signedIn || _codaSigningIn !== null;
	if (isSignedInOrSigningIn)
		return;

	const rejoin = function() {
		_codaSigningIn = null;
		_codaReconnectDelay = 0;
		_codaOfflineNoticeDismissed = false;
		map.uiManager.closeSnackbarWithLabel(_codaOfflineNoticeText());
		if (map.isEditMode())
			map._sendEditingStarted();
		global.collab.resendRequests();
		_codaRetryUploadAtOnce();
	};

	const retryLater = function(err) {
		_codaSigningIn = null;
		window.app.console.log('CODA: collab reconnect failed: ' + err.message);
		_codaReconnectDelay = _codaNextRetryDelay(_codaReconnectDelay);
		_codaReconnectTimer = app.timerRegistry.setTimeout(
			'collab-reconnect', _codaReconnect, _codaReconnectDelay);
		_codaShowOfflineNotice();
	};

	_codaSigningIn = global.collab.connect(
		info.wopiSrc, info.accessToken, _codaServerWithServiceRoot(info));
	_codaSigningIn.then(rejoin, retryLater);
};

global.collab.onDisconnect = _codaReconnect;

// The server took a new access token, and the uploads that follow go to storage with it.
global.collab.addNotificationListener(function(msg) {
	if (msg.type === 'access_token' && msg.accepted)
		_codaRetryUploadAtOnce();
});

// The browser reports that the network went away. A page that reconnects closes its connection
// now, which starts the reconnect.
window.addEventListener('offline', function() {
	if (window._codaRemoteInfo)
		global.collab.dropSilentConnection();
});

// The browser reports that the network returned.
window.addEventListener('online', _codaReconnectNow);

app.timerRegistry.setInterval('collab-sleep-check', global.collab.checkForSleep, 10 * 1000);

// Download the files that the cloud account of this document lists. Only the Qt app stores
// them, from its editor page in an account window.
const _codaSyncAccountPresets = function() {
	if (!window.ThisIsTheQtApp)
		return;

	const bridge = window.bridge;
	if (!bridge || typeof bridge.applyAccountPresetList !== 'function')
		return;

	syncAccountPresets({
		fetchStream: global.collab.fetchStream,
		download: function(url, maxBytes) {
			return fetch(url).then(function(response) {
				if (!response.ok)
					throw new Error('HTTP ' + response.status);
				if (Number(response.headers.get('Content-Length')) > maxBytes) {
					if (response.body)
						response.body.cancel();
					throw new Error('the file is larger than the limit');
				}
				return response.arrayBuffer();
			});
		},
		applyList: function(list, group, entriesJson) {
			return new Promise(function(resolve) {
				bridge.applyAccountPresetList(list, group, entriesJson, resolve);
			}).then(function(reply) { return JSON.parse(reply || '[]'); });
		},
		storePart: function(list, group, uri, offset, base64) {
			return new Promise(function(resolve) {
				bridge.storeAccountPresetPart(list, group, uri, offset, base64, resolve);
			}).then(function(reply) { return reply === 'true'; });
		},
		finishFile: function(list, group, uri, stamp) {
			return new Promise(function(resolve) {
				bridge.finishAccountPresetFile(list, group, uri, stamp, resolve);
			}).then(function(reply) { return reply === 'true'; });
		},
	});
};

// Common per-doc collab-notification wiring (peer joins, peer-driven
// switch requests, etc.).  Used by both COWASM and CODA after the
// /cool/collab fetch resolves.
var _codaWireCollabNotifications = function() {
	// If a collaborative editing session is already active, ask the
	// new user whether they want to join.  Defer to the next tick
	// after updatepermission, because _enterReadOnlyMode fires
	// closealldialogs right after updatepermission.
	if (global.collab.editingActive) {
		var showCollabDialog = function () {
			app.events.off('updatepermission', showCollabDialog);
			setTimeout(function () {
				map._onCollabEditingActive();
			}, 0);
		};
		app.events.on('updatepermission', showCollabDialog);
	}

	global.collab.addNotificationListener(function(msg) {
		if (msg.type === 'editing_started' && msg.user) {
			map._onOtherUserEditingStarted(
				msg.user.name || msg.user.id,
				msg.user.avatar);
		} else if (msg.type === 'switch_to_collab') {
			map._onSwitchToCollabRequest(msg.user ? msg.user.name || msg.user.id : '');
		} else if (msg.type === 'saved_and_switching') {
			map._onEditorSavedAndSwitching();
		} else if (msg.type === 'user_left') {
			map._onCollabUserLeft(msg.user && msg.user.id);
		} else if (msg.type === 'user_joined' && msg.user) {
			map._onCollabUserJoined(
				msg.user.name || msg.user.id, msg.user.avatar, msg.user.id);
		}
	});
};

if (window.ThisIsTheQtApp || window.ThisIsTheWindowsApp || window.codaRemotePage) {
	// A CODA-Q remote doc in local-edit mode uploads before the host hears the result.
	map.on('commandresult', function(ev) {
		if (ev.commandName !== '.uno:Save')
			return;
		// A save with nothing to write reports failure with this result.
		var unmodified = ev.result && ev.result.value === 'unmodified';
		if (!ev.success && !unmodified) {
			// The engine puts the reason of a failed save in the result.
			map._nativeSaveFailed(ev.isAutosave, ev.result && ev.result.value);
			return;
		}
		var done = function() {
			map._nativeSaveSucceeded(ev.isAutosave);
		};
		const isLocalEdit = global.collab.isLocalEdit();
		if (unmodified || !window.bridge || !isLocalEdit) {
			done();
			return;
		}

		// The engine has saved the local copy, but the server gets it only after this read and
		// the upload. The document is no longer modified, so if the frame goes away meanwhile,
		// pagehide reports this save as uploadpending=1, and native code asks the user to save
		// the copy locally. Once the read ends, _codaUnfinishedUploads counts the upload instead.
		_codaSavesBeingRead++;
		const read = _codaReadLocalDocument().finally(function() {
			_codaSavesBeingRead--;
		});

		read.then(function(bytes) {
			if (!bytes) {
				done();
				return;
			}
			const force = window._codaForceNextUpload;
			window._codaForceNextUpload = false;
			_codaUploadOnSave(bytes, 'CODA', force).then(done, (err) => {
				// A save that a switch to server mode asked for always gets its prompt (the
				// in-process server can report it as its autosave, when it joined one):
				map._nativeSaveFailed(
					ev.isAutosave && !err.wasSwitching, err.message,
					err.status === 409 ? {wasSwitching: err.wasSwitching} : undefined,
					true /* the upload failed */);
			});
		}, done);
	});
}

// Every Qt page has window.bridge over the web channel. On the other apps,
// only a remote page in an integrator's editor frame has one.
const opensThroughBridge = window.ThisIsTheQtApp || !!window.codaRemotePage;

if (window.ThisIsTheEmscriptenApp) {
	// Ensure the access token is available on the global object
	// for switchToServerMode (AppInitializer does not set
	// window.accessToken, unlike BrowserAppInitializer).
	if (typeof accessToken !== 'undefined') {
		global.accessToken = accessToken;
		global.accessTokenTTL = accessTokenTTL;
	}

	if (isWopi) {
		// Use collab WebSocket endpoint to get a download URL
		var docParamsString = $.param(docParams);
		var docParamsPart = docParamsString ? (docURL.includes('?') ? '&' : '?') + docParamsString : '';
		var fullDocUrl = docURL + docParamsPart;

		// Set up save callback before initializing the module.
		// The C++ saveToServer() calls this via MAIN_THREAD_EM_ASM
		// with the file bytes.
		globalThis.collabSaveToServer = function(fileBytes) {
			_codaUploadOnSave(fileBytes, 'WASM').catch(() => {});
		};

		// The collab WebSocket gets the WOPISrc as /cool/ws does, without the access token (which
		// goes in its first message):
		global.collab.fetchFile(wopiSrc, accessToken).then(function(result) {
			window.app.console.log('WASM: Using collab fetch URL: ' + result.url);
			if (result.filename) {
				map['wopi'].BaseFileName = result.filename;
				map['wopi'].BreadcrumbDocName = result.filename;
				globalThis.collabFilename = result.filename;
			}
			initUI();
			initEmscriptenModule('collab', result.url);
			_codaWireCollabNotifications();
		}).catch(function(err) {
			if (err.cleanExport === false) {
				window.app.console.log('WASM: no local copy allowed, opening through the server');
				initUI();
				window.switchToServerMode();
				return;
			}
			window.app.console.error('WASM: Collab fetch failed: ' + err.message + ', falling back to direct fetch');
			initUI();
			// Fallback to old /wasm/ endpoint
			var encodedWOPI = encodeURIComponent(fullDocUrl);
			initEmscriptenModule('server', encodedWOPI);
		});
	} else {
		initUI();
		// Local file, use directly
		initEmscriptenModule('local', docURL);
	}
} else if (opensThroughBridge) {
	// The page opens its document through window.bridge. For a remote document, getRemoteInfo
	// returns the WOPI values (wopiSrc, accessToken, coolServer, coolPath). The page fetches the
	// file through /cool/collab and hands the bytes to native code with writeRemoteDocFile, so
	// the engine loads them through the standard fake socket. A local document takes the
	// default path: initUI and map.loadDocument.
	var _codaBridgeBootstrap = function() {
		const remoteInfo = new Promise(function(resolve) {
			window.bridge.getRemoteInfo(resolve);
		});

		remoteInfo.then(function(infoJson) {
			if (!infoJson) {
				// Local-only document: standard path.
				initUI();
				map.loadDocument(global.socket);
				return;
			}
			var info = JSON.parse(infoJson);
			// Cache for Permission.js's switchToServerMode override,
			// which rebuilds the cool-server /cool/ws URL from these
			// values (in an app that cannot show the server's own editor instead).
			window._codaRemoteInfo = info;
			window.app.console.log('CODA: remote doc, wopiSrc=' + info.wopiSrc);
			const coolServer = _codaServerWithServiceRoot(info);
			global.collab.fetchFile(info.wopiSrc, info.accessToken, coolServer).then(function(result) {
				if (!result.filename)
					throw new Error('CheckFileInfo returned an empty BaseFileName');

				// The file properties come before initUI, so controls such as Share follow them.
				window.codaRemoteFileInfo = result.fileInfo;
				if (!result.fileInfo.UserCanWrite)
					app.setPermission('readonly');
				map.fire('wopiprops', result.fileInfo);
				initUI();
				window.app.console.log('CODA: fetch URL: ' + result.url);
				map['wopi'].BaseFileName = result.filename;
				map['wopi'].BreadcrumbDocName = result.filename;
				return fetch(result.url).then(function(r) {
					if (!r.ok)
						throw new Error('GET ' + result.url + ' returned ' + r.status);
					return r.arrayBuffer();
				}).then(function(buf) {
					// The bridge carries text, so the body crosses to native code as base64.
					var bytes = new Uint8Array(buf);
					var binary = '';
					for (var i = 0; i < bytes.length; i++)
						binary += String.fromCharCode(bytes[i]);
					var b64 = btoa(binary);
					return new Promise(function(r) {
						window.bridge.writeRemoteDocFile(result.filename, b64, r);
					});
				}).then(function(localPath) {
					if (!localPath)
						throw new Error('the app could not write a local copy of the document');
					window.app.console.log('CODA: wrote local temp file ' + localPath);
					// Point the FakeWebSocket's load message at the
					// just-written file before opening the socket.
					global.docURL = 'file://' + localPath;
					map.options.doc = global.docURL;
					document.title = result.filename + ' - ' + window.brandProductName;
					// Mirror the auto-fire in global.js (now gated on
					// docURL being non-empty): now that we have a path,
					// kick HULLO + the FakeWebSocket's onopen so
					// coolwsd gets a non-empty 'load url=' message.
					// Must happen *before* map.loadDocument hands the
					// socket to app.socket.connect, which replaces
					// onopen without firing it.
					window.postMobileMessage('HULLO');
					global.socket.onopen();
					map.loadDocument(global.socket);
					_codaWireCollabNotifications();
					_codaSyncAccountPresets();
				});
			}).catch(function(err) {
				if (err && err.cleanExport === false) {
					window.app.console.log('CODA: no local copy allowed, opening through the server');
					window.switchToServerMode();
					return;
				}
				// When the server or the app is too old for the other, the frame
				// shows the server's own editor, where the app can do that:
				if (err && err.tooOld && window.bridge.useServerEditor) {
					window.app.console.log(
						'CODA: the ' + err.tooOld + ' is too old, opening the server\'s own editor');
					window.bridge.useServerEditor(
						err.tooOld === 'server' ? 'unsupported' : 'outdated');
					return;
				}
				var msg = err && err.message ? err.message : String(err);
				window.app.console.error(
					'CODA: remote bootstrap failed: ' + msg);
				// Surface the failure as a native error dialog on the
				// doc window rather than just a console message: the
				// page has no visible affordance to report it, so the
				// window would otherwise sit on its pre-load screen.
				window.postMobileMessage(
					'REMOTEBOOTSTRAPFAILED ' + msg);
			});
		});
	};
	if (window.bridgeReady)
		_codaBridgeBootstrap();
	else
		window.addEventListener('bridgeready', _codaBridgeBootstrap);
} else {
	initUI();
	map.loadDocument(global.socket);
}

window.addEventListener('beforeunload', function () {
	if (map && app.socket) {
		if (app.map)
			app.map.acceptPendingCellEdit();
		// A preference changed in the last few seconds is still waiting in the
		// batch, so send it before the socket closes.
		window.prefs.sendPendingBrowserSettingsUpdate();
	}
});

// An account window cancels a navigation that redirects to a sign-in after
// beforeunload has fired, so a CODA page closes its socket on pagehide.
const closeEvent = window.codaRemotePage ? 'pagehide' : 'beforeunload';
window.addEventListener(closeEvent, function () {
	// An integrator can remove the frame with no save, leaving the edits only in the engine.
	if (window.codaRemotePage) {
		const isUploading = _codaUnfinishedUploads > 0 || _codaSavesBeingRead > 0;
		const hasUploadPending = _codaHasUploadToRetry || isUploading;
		const postKeepAlive = window.postMobileMessageKeepAlive || window.postMobileMessage;
		postKeepAlive('REMOTEUNSAVED uploadpending=' + (hasUploadPending ? 1 : 0));
	}

	if (map && app.socket) {
		if (app.socket.setUnloading)
			app.socket.setUnloading();
		app.socket.close();
	}
});

window.bundlejsLoaded = true;


////// Unsupported Browser Warning /////

var uaLowerCase = navigator.userAgent.toLowerCase();
if (uaLowerCase.indexOf('msie') != -1 || uaLowerCase.indexOf('trident') != -1) {
	map.uiManager.showInfoModal(
		'browser-not-supported-modal', '',
		_('Warning! The browser you are using is not supported.'),
		'', _('OK'), null, false);
}

if (window.ThisIsAnApp && !window.ThisIsTheEmscriptenApp && !window.ThisIsTheiOSApp && !window.ThisIsTheAndroidApp)
	window.postMobileMessage('SYNCSETTINGS');

}(window));
