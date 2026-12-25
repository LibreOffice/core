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

describe('Save errors in the desktop apps', function () {
	let savedErrorMessages: any;
	let savedQtApp: any;
	let warnings: string[];
	let prompts: any[];
	let map: any;
	let socket: any;

	beforeEach(function () {
		savedErrorMessages = (window as any).errorMessages;
		(window as any).errorMessages = {
			storage: { savefailed: 'storage save failed' },
		};
		savedQtApp = (window as any).ThisIsTheQtApp;
		(window as any).ThisIsTheQtApp = true;

		warnings = [];
		prompts = [];
		map = {
			_fatal: false,
			_docLayer: null,
			options: { doc: 'file:///tmp/doc.odt' },
			_saveFailedPrompt: null,
			fire: (name: string, args: any) => {
				if (name === 'warn') warnings.push(args.msg);
			},
			hideBusy: () => {},
			showBusy: () => {},
			_showSaveFailedPrompt: (errorDetail: string, fileName: string) => {
				prompts.push({ errorDetail, fileName });
			},
		};

		socket = new Socket(map);
		socket.connected = () => false;
		socket.close = () => {};
	});

	afterEach(function () {
		(window as any).errorMessages = savedErrorMessages;
		(window as any).ThisIsTheQtApp = savedQtApp;
	});

	function receive(message: string): boolean {
		return socket._onErrorMsg(message, socket.parseServerCmd(message));
	}

	it('prompts with the chosen name for a Save As the engine could not write', function () {
		nodeassert.strictEqual(
			receive('error: cmd=saveas kind=savefailed filename=chosen%20name.odt'),
			true,
		);
		nodeassert.deepStrictEqual(prompts, [
			{ errorDetail: undefined, fileName: 'chosen name.odt' },
		]);
		nodeassert.deepStrictEqual(warnings, []);
	});

	it('keeps the prompt over the engine reports that follow a failed Save As', function () {
		map._saveFailedPrompt = { closing: false };
		nodeassert.strictEqual(
			receive('error: cmd=saveas kind=io errordetail=x'),
			true,
		);
		nodeassert.strictEqual(
			receive('error: cmd=exportas kind=saveasfailed'),
			true,
		);
		nodeassert.deepStrictEqual(prompts, []);
		nodeassert.deepStrictEqual(warnings, []);
	});

	it('keeps the storage error dialog for a Save As the server could not place', function () {
		nodeassert.strictEqual(receive('error: cmd=storage kind=savefailed'), true);
		nodeassert.deepStrictEqual(prompts, []);
		nodeassert.deepStrictEqual(warnings, ['storage save failed']);
	});
});

describe('Save As of a remote document in the desktop apps', function () {
	const remoteDoc = 'file:///tmp/coda-remote-abc.odt';
	let savedCollab: any;

	beforeEach(function () {
		savedCollab = (window as any).collab;
		(window as any).collab = { isLocalEdit: () => true };
	});

	afterEach(function () {
		(window as any).collab = savedCollab;
	});

	it('keeps the remote document open and names the copy', function () {
		const snackbars: string[] = [];
		let loads = 0;
		let closes = 0;
		const map: any = {
			options: { doc: remoteDoc },
			hideBusy: () => {},
			loadDocument: () => {
				loads++;
			},
			uiManager: {
				showSnackbar: (text: string) => {
					snackbars.push(text);
				},
			},
		};
		const socket: any = new Socket(map);
		socket.close = () => {
			closes++;
		};

		const message = 'saveas: url=file:///tmp/my%20copy.odt filename=';
		socket._renameOrSaveAsCallback(message, socket.parseServerCmd(message));

		nodeassert.strictEqual(map.options.doc, remoteDoc);
		nodeassert.strictEqual(loads, 0);
		nodeassert.strictEqual(closes, 0);
		nodeassert.strictEqual(snackbars.length, 1);
		nodeassert.ok(snackbars[0].includes('my copy.odt'));
	});
});

describe('The alert dialog', function () {
	it('leaves the open dialogs alone for an error that shows nothing', function () {
		let closedAll = 0;
		const map = {
			_fatal: false,
			uiManager: {
				closeAll: () => {
					closedAll++;
				},
				showErrorModal: () => {
					throw new Error('nothing to show');
				},
			},
		};
		const dialog = { _map: map };
		const onError = (globalThis as any).L.Control.AlertDialog.prototype
			._onError;
		// The engine reports one such error after each failed save.
		onError.call(dialog, { cmd: '', kind: '', id: 1, code: -1 });
		nodeassert.strictEqual(closedAll, 0);
	});
});

describe('Save results in the desktop apps', function () {
	let posted: string[];
	let prompts: boolean[];
	let conflictPrompts: string[];
	let savedPost: any;
	let map: any;

	beforeEach(function () {
		posted = [];
		prompts = [];
		conflictPrompts = [];
		savedPost = (window as any).postMobileMessage;
		(window as any).postMobileMessage = (message: string) => {
			posted.push(message);
		};
		const methods = (globalThis as any).L.Map.included.find(
			(set: any) => set && typeof set._nativeSaveFailed === 'function',
		);
		map = Object.create(methods);
		map._pendingNativeSave = null;
		// The save asked again after one wsd started on its own always starts.
		map._saveForNativeHost = () => true;
		map._showSaveFailedPrompt = (
			errorDetail: string,
			fileName: string,
			closing: boolean,
		) => {
			prompts.push(closing);
		};
		map._showCollabConflictPrompt = (errorDetail: string) => {
			conflictPrompts.push(errorDetail);
		};
	});

	afterEach(function () {
		(window as any).postMobileMessage = savedPost;
	});

	it('leaves the save of the host waiting when a save wsd started on its own fails', function () {
		map._pendingNativeSave = 'quiet';
		map._nativeSaveFailed(true, 'cannot write');
		nodeassert.strictEqual(map._pendingNativeSave, 'quiet');
		nodeassert.deepStrictEqual(posted, []);

		map._nativeSaveSucceeded(false);
		nodeassert.strictEqual(map._pendingNativeSave, null);
		nodeassert.deepStrictEqual(posted, ['SAVECOMPLETED']);
		nodeassert.deepStrictEqual(prompts, []);
	});

	it('does not close on the success of a save wsd started on its own', function () {
		map._pendingNativeSave = 'close';
		map._nativeSaveSucceeded(true);
		nodeassert.strictEqual(map._pendingNativeSave, 'close');
		nodeassert.deepStrictEqual(posted, []);

		map._nativeSaveFailed(false, 'cannot write');
		nodeassert.deepStrictEqual(posted, ['SAVEFAILED prompt']);
		nodeassert.deepStrictEqual(prompts, [true]);
	});

	it('fails a quiet save without a prompt', function () {
		map._pendingNativeSave = 'quiet';
		map._nativeSaveFailed(false, 'cannot write');
		nodeassert.deepStrictEqual(posted, ['SAVEFAILED']);
		nodeassert.deepStrictEqual(prompts, []);
	});

	it('shows the conflict choices when a quiet save finds the file changed in storage', function () {
		map._pendingNativeSave = 'quiet';
		map._nativeSaveFailed(false, 'status 409', { wasSwitching: false });
		nodeassert.deepStrictEqual(conflictPrompts, ['status 409']);
		nodeassert.deepStrictEqual(prompts, []);
		// The tab of a quiet save stays where it is.
		nodeassert.deepStrictEqual(posted, ['SAVEFAILED']);
	});

	it('shows the conflict choices when a save wsd started on its own finds the file changed in storage', function () {
		map._nativeSaveFailed(true, 'status 409', { wasSwitching: false });
		nodeassert.deepStrictEqual(conflictPrompts, ['status 409']);
		nodeassert.deepStrictEqual(prompts, []);
		// The host asked for no save, so it hears nothing.
		nodeassert.deepStrictEqual(posted, []);
	});

	it('leaves the conflict to the save of the host when one waits', function () {
		map._pendingNativeSave = 'quiet';
		map._nativeSaveFailed(true, 'status 409', { wasSwitching: false });
		nodeassert.strictEqual(map._pendingNativeSave, 'quiet');
		nodeassert.deepStrictEqual(conflictPrompts, []);

		// The save that was asked again finds the same conflict.
		map._nativeSaveFailed(false, 'status 409', { wasSwitching: false });
		nodeassert.deepStrictEqual(conflictPrompts, ['status 409']);
		nodeassert.deepStrictEqual(posted, ['SAVEFAILED']);
	});

	it('shows nothing when a save wsd started on its own fails for another reason', function () {
		map._nativeSaveFailed(true, 'status 502');
		nodeassert.deepStrictEqual(conflictPrompts, []);
		nodeassert.deepStrictEqual(prompts, []);
		nodeassert.deepStrictEqual(posted, []);
	});

	describe('with the prompt of a failed save open', function () {
		let closedModals: string[];
		let finishedCloses: number;

		beforeEach(function () {
			closedModals = [];
			finishedCloses = 0;
			map.uiManager = {
				generateModalId: (id: string) => 'modal-' + id,
				closeModal: (id: string) => {
					closedModals.push(id);
				},
			};
			map._finishClose = () => {
				finishedCloses++;
			};
		});

		it('close the prompt once storage has the document', function () {
			map._saveFailedPrompt = {
				errorDetail: 'status 502',
				closing: false,
				uploadFailed: true,
			};
			map._closeUploadFailedPrompt();
			nodeassert.deepStrictEqual(closedModals, ['modal-savefailed']);
			nodeassert.strictEqual(map._saveFailedPrompt, null);
			nodeassert.strictEqual(finishedCloses, 0);
			nodeassert.deepStrictEqual(posted, []);
		});

		it('end the close that waited on the prompt once storage has the document', function () {
			map._saveFailedPrompt = {
				errorDetail: 'status 502',
				closing: true,
				uploadFailed: true,
			};
			map._closeUploadFailedPrompt();
			nodeassert.deepStrictEqual(closedModals, ['modal-savefailed']);
			nodeassert.strictEqual(finishedCloses, 1);
		});

		it('keep the prompt of a save that could not write the local file, and the close that waits on it', function () {
			const prompt = {
				errorDetail: 'cannot write',
				closing: true,
				uploadFailed: false,
			};
			map._saveFailedPrompt = prompt;
			map._closeUploadFailedPrompt();
			nodeassert.deepStrictEqual(closedModals, []);
			nodeassert.strictEqual(map._saveFailedPrompt, prompt);
			nodeassert.strictEqual(finishedCloses, 0);
		});

		it('keep the prompt of a Save As that could not write its file', function () {
			const prompt = {
				fileName: 'chosen name.odt',
				closing: false,
				uploadFailed: false,
			};
			map._saveFailedPrompt = prompt;
			map._closeUploadFailedPrompt();
			nodeassert.deepStrictEqual(closedModals, []);
			nodeassert.strictEqual(map._saveFailedPrompt, prompt);
		});

		it('show the conflict choices in place of the prompt when a later try finds the file changed in storage', function () {
			map._saveFailedPrompt = {
				errorDetail: 'status 502',
				closing: false,
				uploadFailed: true,
			};
			map._showConflictOfUploadRetry('status 409');
			nodeassert.deepStrictEqual(closedModals, ['modal-savefailed']);
			nodeassert.strictEqual(map._saveFailedPrompt, null);
			nodeassert.deepStrictEqual(conflictPrompts, ['status 409']);
			nodeassert.deepStrictEqual(posted, []);
		});

		it('cancel the close that waited on the prompt when a later try finds the file changed in storage', function () {
			map._saveFailedPrompt = {
				errorDetail: 'status 502',
				closing: true,
				uploadFailed: true,
			};
			map._showConflictOfUploadRetry('status 409');
			nodeassert.deepStrictEqual(closedModals, ['modal-savefailed']);
			nodeassert.deepStrictEqual(conflictPrompts, ['status 409']);
			nodeassert.deepStrictEqual(posted, ['CLOSE_CANCELLED']);
			nodeassert.strictEqual(finishedCloses, 0);
		});

		it('keep the prompt of a save that could not write the local file when a later try finds the file changed in storage', function () {
			const prompt = {
				errorDetail: 'cannot write',
				closing: true,
				uploadFailed: false,
			};
			map._saveFailedPrompt = prompt;
			map._showConflictOfUploadRetry('status 409');
			nodeassert.deepStrictEqual(closedModals, []);
			nodeassert.strictEqual(map._saveFailedPrompt, prompt);
			nodeassert.deepStrictEqual(conflictPrompts, ['status 409']);
			nodeassert.deepStrictEqual(posted, []);
		});
	});
});

describe('Saves of a draft', function () {
	let posted: string[];
	let sent: string[];
	let shown: string[];
	let fired: string[];
	let savedPost: any;
	let savedSocket: any;
	let map: any;

	function methodsWith(name: string): any {
		return (globalThis as any).L.Map.included.find(
			(set: any) => set && typeof set[name] === 'function',
		);
	}

	beforeEach(function () {
		posted = [];
		sent = [];
		shown = [];
		fired = [];
		savedPost = (window as any).postMobileMessage;
		(window as any).postMobileMessage = (message: string) => {
			posted.push(message);
		};
		savedSocket = app.socket;
		(app as any).socket = {
			connected: () => true,
			sendMessage: (message: string) => {
				sent.push(message);
			},
		};

		map = Object.assign(
			{},
			methodsWith('save'),
			methodsWith('_saveForNativeHost'),
		);
		map._pendingNativeSave = null;
		map._permission = 'edit';
		map._everModified = true;
		map._fatal = false;
		map._isDraft = true;
		map.fire = (name: string) => {
			fired.push(name);
		};
		map.documentFormat = 'dotx';
		map.backstageView = {
			show: (view: string) => {
				shown.push(view);
			},
			saveAs: (format: string) => {
				shown.push('saveas-' + format);
			},
		};
	});

	afterEach(function () {
		(window as any).postMobileMessage = savedPost;
		(app as any).socket = savedSocket;
	});

	it('offers the template document format for a save the user asked for', function () {
		map.save(false, false);
		nodeassert.deepStrictEqual(shown, ['saveas-docx']);
		nodeassert.deepStrictEqual(sent, []);
		nodeassert.deepStrictEqual(posted, []);
		nodeassert.deepStrictEqual(fired, []);
	});

	it('answers a save the host asked for with nothing to save', function () {
		map._saveQuietlyForNativeHost();
		nodeassert.deepStrictEqual(posted, ['SAVECOMPLETED']);
		nodeassert.deepStrictEqual(sent, []);
		nodeassert.deepStrictEqual(shown, []);
		nodeassert.strictEqual(map._pendingNativeSave, null);
	});
});

describe('Save As entries in the Qt app', function () {
	let savedFeature: any;
	let chosen: any[];
	let fired: string[];
	let map: any;

	beforeEach(function () {
		// The mocha globals have no features, so the cases set this one.
		savedFeature = window.features.saveAsFormatChooser;
		window.features.saveAsFormatChooser = window.Platform.ALL;
		chosen = [];
		fired = [];

		const methods = (globalThis as any).L.Map.included.find(
			(set: any) => set && typeof set.openSaveAs === 'function',
		);
		map = Object.assign({}, methods);
		map.wopi = { WopiHostIsSharePoint: false, BaseFileName: 'doc.odt' };
		map.fire = (name: string) => {
			fired.push(name);
		};
		map.backstageView = {
			hasSaveAsCard: () => true,
			saveAs: (format?: string) => {
				chosen.push(format);
			},
		};
	});

	afterEach(function () {
		window.features.saveAsFormatChooser = savedFeature;
	});

	it('hands a format entry to the Save As view', function () {
		map.openSaveAs('docx');
		nodeassert.deepStrictEqual(chosen, ['docx']);
		nodeassert.deepStrictEqual(fired, []);
	});

	it('hands a plain entry to the Save As view', function () {
		map.openSaveAs();
		nodeassert.deepStrictEqual(chosen, [undefined]);
		nodeassert.deepStrictEqual(fired, []);
	});
});

describe('Save As in an integration', function () {
	let savedReady: any;
	let savedApp: any;
	let savedFeature: any;
	let prompts: any[];
	let fired: any[];
	let map: any;

	beforeEach(function () {
		savedReady = window.WOPIPostmessageReady;
		savedApp = (window as any).ThisIsAnApp;
		savedFeature = window.features.saveAsFormatChooser;
		(window as any).ThisIsAnApp = false;
		window.features.saveAsFormatChooser = 0 as any;
		prompts = [];
		fired = [];

		const methods = (globalThis as any).L.Map.included.find(
			(set: any) => set && typeof set.openSaveAs === 'function',
		);
		map = Object.assign({}, methods);
		map.wopi = {
			WopiHostIsSharePoint: false,
			UserCanNotWriteRelative: false,
			BaseFileName: 'doc.odt',
			performSaveOrExportAs: () => {},
			requestSaveAsName: (fileName: string, format: string) => {
				prompts.push([fileName, format]);
			},
		};
		map.fire = (name: string, args: any) => {
			fired.push([name, args.msgId, args.args.format]);
		};
	});

	afterEach(function () {
		window.WOPIPostmessageReady = savedReady;
		(window as any).ThisIsAnApp = savedApp;
		window.features.saveAsFormatChooser = savedFeature;
	});

	it('leaves the file name to a host that completed the handshake', function () {
		window.WOPIPostmessageReady = true;
		map.openSaveAs('docx');
		nodeassert.deepStrictEqual(fired, [['postMessage', 'UI_SaveAs', 'docx']]);
		nodeassert.deepStrictEqual(prompts, []);
	});

	it('asks for the file name when the host never completed the handshake', function () {
		window.WOPIPostmessageReady = false;
		map.openSaveAs();
		map.openSaveAs('pdf');
		nodeassert.deepStrictEqual(prompts, [
			['doc.odt', 'odt'],
			['doc.odt', 'pdf'],
		]);
		nodeassert.deepStrictEqual(fired, []);
	});

	it('does not ask for a file name when the host allows no new file', function () {
		window.WOPIPostmessageReady = false;
		map.wopi.UserCanNotWriteRelative = true;
		map.openSaveAs();
		nodeassert.deepStrictEqual(prompts, []);
		nodeassert.deepStrictEqual(fired, [
			['postMessage', 'UI_SaveAs', undefined],
		]);
	});

	it('does not ask for a file name in the apps', function () {
		window.WOPIPostmessageReady = false;
		(window as any).ThisIsAnApp = true;
		map.openSaveAs();
		nodeassert.deepStrictEqual(prompts, []);
		nodeassert.deepStrictEqual(fired, [
			['postMessage', 'UI_SaveAs', undefined],
		]);
	});
});
