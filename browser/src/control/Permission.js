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
 * Document permission handler
 */
/* global app $ _ */
window.L.Map.include({
	readonlyStartingFormats: {
		'txt': { canEdit: true, odfFormat: 'odt' },
		'csv': { canEdit: true, odfFormat: 'ods' },
		'xlsb': { canEdit: false, odfFormat: 'ods' }
	},

	setPermission: function (perm) {
		var button = $('#mobile-edit-button');
		button.off('click');
		button.attr('tabindex', 0);
		button.attr('role', 'button');
		button.attr('title', _('Edit document'));
		button.attr('aria-label', _('Edit document'));
		// app.file.fileBasedView is new view that has continuous scrolling
		// used for PDF and we don't permit editing for PDFs
		// this._shouldStartReadOnly() is a check for files that should start in readonly mode and even on desktop browser
		// we warn the user about loosing the rich formatting and offer an option to
		// save as ODF instead of the current format
		//
		// For mobile we need to display the edit button for all the cases except for PDF (which is read-only)
		// we offer save-as to another place where the user can edit the document
		// The mobile apps use local storage not WOPI, so BaseFileName will be empty.
		// Fall back to the document URL which ends with the file name.
		var fileName = this['wopi'].BaseFileName || this.options.doc || '';
		var isPDF = fileName.toLowerCase().endsWith('.pdf');
		// A hybrid PDF, which carries the document it was made from, opens read-only like any PDF
		// until the server finds that document. The first edit permission after that is when the
		// document really opens, so it gets the same start as any other document.
		const hybridPDFOpens = app.file.isHybridPDF && perm === 'edit' && !this._hybridPDFOpened;
		if (hybridPDFOpens)
			this._hybridPDFOpened = true;
		const viewOnlyPDF = isPDF && !app.file.isHybridPDF;
		const mobileLayout = window.mode.phoneView() || window.mode.tabletView();
		if (!viewOnlyPDF && mobileLayout) {
			button.css('display', 'flex');
		} else {
			button.hide();
		}
		var that = this;
		if (perm === 'edit') {
			// The opt-in gate applies when the doc is first opened. Later
			// calls honor what was asked, except that on a mobile layout a
			// view in the read-only stage stays there with its edit button.
			const firstOpen = this._permission === undefined || hybridPDFOpens;
			const stayReadOnly = !firstOpen && this._permission === 'readonly' && mobileLayout;
			// A user who opens the document, or views it, while others edit a local
			// copy keeps viewing, and so does one who started viewing for that reason
			// (also after a reload):
			const editedLocally = (firstOpen || this._permission === 'readonly')
				&& ((app.localEditorNames || []).length > 0
					|| this._viewingForLocalEditors);
			if (this.options.canTryLock) {
				// This is a success response to an attempt to lock using mobile-edit-button
				this._switchToEditMode();
			}
			else if ((firstOpen && (this._shouldStartReadOnly() || mobileLayout))
				|| stayReadOnly || editedLocally)
			{
				button.on('click', function () {
					that._switchToEditMode();
				});

				// temporarily, before the user touches the floating action button
				this._enterReadOnlyMode('readonly');
				if (editedLocally && this._localEditorsWaitLabel !== undefined) {
					this._showLocalEditorsWait();
				} else if (editedLocally) {
					this._viewingForLocalEditors = true;
					if (app.localEditorNames.length === 0) {
						this._offerEditingWithoutLocalEditors();
					} else if (firstOpen || this._localEditorsDialogPending) {
						this._showLocalEditorsDialog();
					}
				} else if (this._localEditorsWaitLabel !== undefined) {
					// The users this view waited for no longer edit a local
					// copy (and it got here only as the mobile layout keeps a
					// view viewing):
					this._stopWaitingForLocalEditors();
					this._switchToEditMode();
				}
			}
			else {
				// Edit mode has no use for the button.
				button.hide();
				this._sendEditingStarted();
				this._enterEditMode(perm);
			}
		}
		else if (perm === 'view' || perm === 'readonly') {
			// View mode during an outage or a migration ends with the
			// reconnect, which chooses the mode again. The button stays
			// hidden until then.
			const reconnectPending = window.migrating || (app.socket && !app.socket.connected());
			if (perm === 'view' && reconnectPending) {
				button.hide();
			}
			else if (this.isLockedReadOnlyUser()) {
				button.on('click', function () {
					that.openUnlockPopup();
				});
			}
			else if (window.ThisIsTheAndroidApp) {
				button.on('click', function () {
					that._requestFileCopy();
				});
			} else if (!window.ThisIsAnApp && !this['wopi'].UserCanWrite) {
				$('#mobile-edit-button').hide();
			} else if (mobileLayout) {
				// Writeable user stepped back from edit to readonly: keep the FAB
				// visible so they can re-enter edit mode.
				button.on('click', function () {
					that._switchToEditMode();
				});
			}

			this._enterReadOnlyMode(perm);
		}
	},

	onLockFailed: function(reason) {
		if (this.options.canTryLock === undefined) {
			// This is the initial notification. This status is not permanent.
			// Allow to try to lock the file for edit again.
			this.options.canTryLock = true;

			var alertMsg = _('The document could not be locked, and is opened in read-only mode.');
			if (reason) {
				alertMsg += '\n' + _('Server returned this reason:') + '\n"' + reason + '"';
			}
			this.uiManager.showConfirmModal('lock_failed_message', '', alertMsg, _('OK'), function() {
				app.socket.sendMessage('attemptlock');
			}, true);
		}
		else if (this.options.canTryLock) {
			// This is a failed response to an attempt to lock using mobile-edit-button
			alertMsg = _('The document could not be locked.');
			if (reason) {
				alertMsg += '\n' + _('Server returned this reason:') + '\n"' + reason + '"';
			}
			this.uiManager.showConfirmModal('lock_failed_message', '', alertMsg, _('OK'), null, true);
		}
		// do nothing if this.options.canTryLock is defined and is false
	},

	_getFileExtension: function (filename) {
		return filename.substring(filename.lastIndexOf('.') + 1);
	},

	_shouldStartReadOnly: function () {
		if (this.isLockedReadOnlyUser())
			return true;
		if (window.coolParams.get('startreadonly') === 'true') {
			return true;
		}
		// A recovered document stays read-only until its changes are saved.
		if (this._recovered)
			return true;
		var fileName = this['wopi'].BaseFileName;
		// use this feature for only integration.
		if (!fileName) return false;
		var extension = this._getFileExtension(fileName).toLowerCase();
		
		// Check if this is a view mode format from server configuration
		if (app.isViewModeExtension(extension)) return true;
		
		if (!Object.prototype.hasOwnProperty.call(this.readonlyStartingFormats, extension))
			return false;
		return true;
	},

	// Offers the choice between viewing and asking the users who edit a local copy to edit
	// together:
	_showLocalEditorsDialog: function () {
		this._localEditorsDialogPending = true;
		const names = app.localEditorNames.join(', ');
		const subtitle = _(
			'A local copy is edited by: {0}. Choose how you\'d like to continue:')
			.replace('{0}', names);
		const dialog = document.getElementById(
			this.uiManager.generateModalId('local-editors-modal'));
		const shownSubtitle =
			dialog ? dialog.querySelector('#collab-choice-subtitle') : null;
		// A small screen gets the choice as a snackbar (as the mobile wizard renders the
		// dialog's cards without the elements that take the clicks, so the dialog would be
		// unusable):
		if (window.mode.phoneView()) {
			this._showLocalEditorsSnackbar(
				_('A local copy of this document is edited by: {0}')
					.replace('{0}', names),
				_('Join'),
				() => {
					this._localEditorsDialogPending = false;
					this._askLocalEditorsToJoin();
				},
				() => { this._localEditorsDialogPending = false; });
		} else if (shownSubtitle) {
			shownSubtitle.textContent = subtitle;
		} else {
			this._showTwoCardDialog(
				'local-editors-modal',
				_('Edited in a local copy'),
				subtitle,
				[
					{
						id: 'local-editors-keep-viewing',
						icon: 'images/coda-collab-local-viewing',
						heading: _('Keep viewing'),
						description: _('Their changes show once they save'),
						onClick: () => {
							this._localEditorsDialogPending = false;
						}
					},
					{
						id: 'local-editors-join',
						icon: 'images/coda-collab-collaborative-editing',
						heading: _('Join collaborative editing'),
						description: _('Edit together in real-time'),
						onClick: () => {
							this._localEditorsDialogPending = false;
							this._askLocalEditorsToJoin();
						}
					}
				]);
		}
	},

	// Asks the users who edit a local copy to save it and edit together, and waits until none
	// of them edits a local copy any more:
	_askLocalEditorsToJoin: function () {
		if (app.localEditorNames.length === 0) {
			this._switchToEditMode();
			return;
		}
		app.socket.sendMessage('requestcollabediting');
		this._viewingForLocalEditors = false;
		this._stopWaitingForLocalEditors();
		const label = _('Waiting for {0} to save and edit together...');
		this._localEditorsWaitLabel = label.replace('{0}', app.localEditorNames.join(', '));
		this._showLocalEditorsWait();
	},

	// Shows the wait for the users who edit a local copy (again after a reload):
	_showLocalEditorsWait: function () {
		this.uiManager.closeSnackbarWithLabel(this._localEditorsWaitLabel);
		this.uiManager.showSnackbar(
			this._localEditorsWaitLabel, null, null, -1, false, true, false,
			() => {
				// The view goes on as if its user had chosen to keep viewing:
				this._localEditorsWaitLabel = undefined;
				this._viewingForLocalEditors = true;
			});
	},

	// Follows a change in the users who edit a local copy, for a view that has its permission
	// already (and leaves a view that loads the document again to its next permission):
	_onLocalEditorsChanged: function (previous) {
		if (!this._docLoaded) {
			// The list is compared once the document is loaded (with the one from
			// before the first change in the meantime):
			if (this._localEditorsBeforeLoad === undefined) {
				this._localEditorsBeforeLoad = previous;
			}
			return;
		}
		const names = app.localEditorNames;
		if (names.length === previous.length
			&& names.every((name) => previous.includes(name)))
		{
			return;
		}
		if (names.length === 0 && this._localEditorsWaitLabel !== undefined) {
			this._stopWaitingForLocalEditors();
			if (this._permission === 'readonly') {
				this._switchToEditMode();
			}
		} else if (names.length === 0 && this._viewingForLocalEditors) {
			this._offerEditingWithoutLocalEditors();
		} else if (this._localEditorsDialogPending) {
			this._showLocalEditorsDialog();
		} else if (names.some((name) => !previous.includes(name))
			&& this._localEditorsWaitLabel !== undefined)
		{
			// Ask also the new ones:
			this._askLocalEditorsToJoin();
		} else if (names.some((name) => !previous.includes(name))) {
			const label = _('A local copy of this document is edited by: {0}')
				.replace('{0}', names.join(', '));
			this._showLocalEditorsSnackbar(label, null, null);
		} else {
			// The snackbar shown (if any) also names users who no longer edit a local
			// copy:
			this._closeLocalEditorsSnackbar();
		}
	},

	// Follows the changes in the users who edit a local copy that came while the document
	// loaded:
	_followLocalEditorsAfterLoad: function () {
		if (this._localEditorsBeforeLoad !== undefined) {
			const previous = this._localEditorsBeforeLoad;
			this._localEditorsBeforeLoad = undefined;
			this._onLocalEditorsChanged(previous);
		}
	},

	// Offers editing to a user who views because others edited a local copy, once nobody does:
	_offerEditingWithoutLocalEditors: function () {
		const dialogId = this.uiManager.generateModalId('local-editors-modal');
		this._localEditorsDialogPending = false;
		if (document.getElementById(dialogId)) {
			this.uiManager.closeModal(dialogId);
		}
		this._showLocalEditorsSnackbar(
			_('Nobody edits a local copy any more'), _('Edit'),
			() => { this._switchToEditMode(); });
	},

	// Shows a snackbar about who edits a local copy, in place of the one shown before:
	_showLocalEditorsSnackbar: function (label, action, callback, onDismiss) {
		this._closeLocalEditorsSnackbar();
		this._localEditorsLabel = label;
		this.uiManager.showSnackbar(
			label, action, callback, -1, false, true, false, onDismiss);
	},

	_closeLocalEditorsSnackbar: function () {
		if (this._localEditorsLabel !== undefined) {
			this.uiManager.closeSnackbarWithLabel(this._localEditorsLabel);
			this._localEditorsLabel = undefined;
		}
	},

	// Ends the wait of a view that asked the users who edit a local copy to edit together:
	_stopWaitingForLocalEditors: function () {
		if (this._localEditorsWaitLabel !== undefined) {
			this.uiManager.closeSnackbarWithLabel(this._localEditorsWaitLabel);
			this._localEditorsWaitLabel = undefined;
		}
	},

	_proceedEditMode: function() {
		var fileName = this['wopi'].BaseFileName;
		if (fileName) {
			var extension = this._getFileExtension(fileName);
			var extensionInfo = this.readonlyStartingFormats[extension];
			if (extensionInfo && !extensionInfo.canEdit)
				return;
		}

		// The document has a separate password for editing, and each view has to enter it itself.
		if (this._docHasPasswordToModify && !this._modifyPasswordProvided) {
			this._askForPasswordToModify(false);
			return;
		}

		this.options.canTryLock = false; // don't respond to lockfailed anymore
		$('#mobile-edit-button').hide();
		this._enterEditMode('edit');
		if (window.mode.phoneView() || window.mode.tabletView() || window.mode.isCODesktop()) {
			this.fire('editorgotfocus');
			this.fire('closemobilewizard');
		}

		// Defer focus until the layouting queue drains; on desktop the
		// notebookbar dropdown queues a task on close that would otherwise
		// steal focus back. In the iOS/android app, just clicking the
		// mobile-edit-button is not reason enough to pop up the on-screen
		// keyboard, so skip the focus there. With a physical keyboard there is
		// no on-screen keyboard to pop up, and taking the focus is what lets
		// typing reach the document straight away.
		const holdBackFocusForOnscreenKeyboard =
			(window.ThisIsTheiOSApp || window.ThisIsTheAndroidApp)
			&& !window.keyboard.hardwareKeyboardAttached;
		if (!holdBackFocusForOnscreenKeyboard)
			app.layoutingService.onDrain(this.focus.bind(this));
	},

	// Ask for the password that makes the document editable, and continue into
	// edit mode once it is sent.
	_askForPasswordToModify: function (wrongPassword) {
		const msg = wrongPassword
			? _('Wrong password provided. Please try again.')
			: _('Document requires a password to edit.');

		const that = this;

		// On a retry after a wrong password the button was hidden when edit
		// mode was first entered. The document is read-only while this prompt
		// is open, so bring the edit button back.
		if (window.mode.phoneView() || window.mode.tabletView()) {
			const button = $('#mobile-edit-button');
			button.css('display', 'flex');
			button.off('click');
			button.on('click', function () {
				that._switchToEditMode();
			});
		}

		this.uiManager.showInputModal(
			'modify-password-popup',
			'',
			msg,
			'',
			_('OK'),
			function (data) {
				if (data) {
					app.socket.sendMessage(
						'editwithpassword password=' + encodeURIComponent(data),
					);
				} else {
					setTimeout(function() {
						that._askForPasswordToModify(true);
					}, 0);
				}
			},
			true,
		);
	},

	_offerSaveAs: function() {
		var fileName = this['wopi'].BaseFileName;
		if (!fileName) return false;
		var extension = this._getFileExtension(fileName);
		var extensionInfo = this.readonlyStartingFormats[extension];
		var saveAsFormat = extensionInfo.odfFormat;

		this.wopi.requestSaveAsName(fileName, saveAsFormat, this.saveAs.bind(this));
	},

	// Show dialog when in WASM mode asking user to choose between
	// editing locally (WASM) or joining collaborative editing (server).
	// Show a two-column "card" dialog with a title, a subtitle,
	// and two side-by-side options each with a heading, a short
	// description, and a button.  If @p titleAvatar is a non-empty
	// URL, it is rendered as a circular image to the left of the
	// title (used for "X started editing").  Styling is applied by
	// CSS via the #collab-choice-dialog id.
	// @p title may be either a plain string or an object
	//   { name: '...', rest: '...' }
	// In the latter case, and when @p titleAvatar is set,
	// the avatar + name are wrapped in a pill and the rest
	// of the title text follows outside the pill.
	_showTwoCardDialog: function (id, title, subtitle, cards, titleAvatar) {
		var dialogId = this.uiManager.generateModalId(id);
		// The same dialog again (as when a user joins and starts editing at once) keeps the one
		// that is shown or still being built (as a second build would replace its wired cards):
		if (document.getElementById(dialogId)
			|| (this.jsdialog && this.jsdialog.dialogs[dialogId]))
		{
			return;
		}
		var that = this;

		var titleChildren = [];
		if (typeof title === 'object' && titleAvatar) {
			titleChildren.push({
				id: 'collab-choice-pill',
				type: 'container',
				vertical: false,
				children: [
					{
						id: 'collab-choice-avatar',
						type: 'image',
						image: titleAvatar,
						text: ''
					},
					{
						id: 'collab-choice-name',
						type: 'fixedtext',
						text: title.name
					}
				]
			});
			titleChildren.push({
				id: 'collab-choice-title',
				type: 'fixedtext',
				text: title.rest
			});
		}
		else {
			if (titleAvatar) {
				titleChildren.push({
					id: 'collab-choice-avatar',
					type: 'image',
					image: titleAvatar,
					text: ''
				});
			}
			titleChildren.push({
				id: 'collab-choice-title',
				type: 'fixedtext',
				text: (typeof title === 'object' ?
					(title.name + ' ' + title.rest) : title)
			});
		}

		// Icon paths in c.icon are theme-agnostic stems
		// ('images/coda-collab-<name>'); pick the dark or light
		// variant once, here at build time, based on the current
		// dark-theme pref.  The dialog is modal and short-lived, so
		// a theme change mid-decision (which would leave the icon
		// stale) is not worth optimising for.
		var darkTheme = window.prefs.getBoolean('darkTheme');
		var iconSuffix = darkTheme ? '-dark.svg' : '-light.svg';

		var cardWidgets = cards.map(function (c) {
			return {
				id: c.id + '-card',
				type: 'container',
				vertical: true,
				children: [
					{
						id: c.id + '-card-icon',
						type: 'image',
						// In the apps the icon is the app's own copy, also in the editor frame
						// of a cloud account's server, which does not have to have it.
						image: app.LOUtil.getURL(c.icon + iconSuffix),
						text: ''
					},
					{
						id: c.id + '-card-heading',
						type: 'fixedtext',
						text: c.heading
					},
					{
						id: c.id + '-card-description',
						type: 'fixedtext',
						text: c.description
					}
				]
			};
		});

		var json = {
			id: dialogId,
			dialogid: id,
			type: 'modalpopup',
			title: '',
			hasClose: false,
			hasOverlay: true,
			cancellable: false,
			jsontype: 'dialog',
			'init_focus_id': 'response',
			children: [{
				id: 'collab-choice-dialog',
				type: 'container',
				vertical: true,
				children: [
					{
						id: 'collab-choice-title-row',
						type: 'container',
						vertical: false,
						children: titleChildren
					},
					{
						id: 'collab-choice-subtitle',
						type: 'fixedtext',
						text: subtitle
					},
					{
						id: 'collab-choice-cards',
						type: 'container',
						vertical: false,
						children: cardWidgets
					}
				]
			}]
		};

		this.uiManager.showModal(json, []);
		// The cards are wired only while this build is the dialog registered under its ID (a close
		// before it rendered, or a later build after such a close, ends the wait):
		const registered = this.jsdialog && this.jsdialog.dialogs[dialogId];

		// The jsdialog builder renders the dialog asynchronously, so the card containers (and
		// the avatar <img>, if any) only exist some short time after showModal returns; poll
		// briefly for them and wire up the click and image-error handlers once present.
		var tries = 0;
		var wire = function () {
			if (that.jsdialog && that.jsdialog.dialogs[dialogId] !== registered) {
				return;
			}
			var anyMissing = false;
			cards.forEach(function (c) {
				var card = document.getElementById(c.id + '-card');
				if (!card) {
					anyMissing = true;
					return;
				}
				if (card.dataset.codaCollabCardWired) return;
				card.dataset.codaCollabCardWired = '1';
				card.setAttribute('role', 'button');
				card.setAttribute('tabindex', '0');
				card.addEventListener('click', function () {
					that.uiManager.closeModal(dialogId);
					c.onClick();
				});
				card.addEventListener('keydown', function (e) {
					if (e.key === 'Enter' || e.key === ' ') {
						e.preventDefault();
						that.uiManager.closeModal(dialogId);
						c.onClick();
					}
				});
			});
			if (titleAvatar) {
				var img = document.getElementById('collab-choice-avatar');
				if (!img) {
					anyMissing = true;
				} else if (!img.dataset.codaCollabAvatarWired) {
					img.dataset.codaCollabAvatarWired = '1';
					img.onerror = function () { img.style.display = 'none'; };
					if (img.complete && img.naturalWidth === 0)
						img.style.display = 'none';
				}
			}
			if (anyMissing && ++tries < 50) {
				setTimeout(wire, 50);
			}
		};
		setTimeout(wire, 0);
	},

	// Offer the choice between editing locally (changes sync on save) or starting a
	// collaborative session (all users edit together in real-time).
	_showCollabEditChoiceDialog: function (title, subtitle, onEditLocally, titleAvatar) {
		var that = this;
		this._showTwoCardDialog(
			'wasm-edit-choice-modal',
			title,
			subtitle,
			[
				{
					id: 'edit-locally',
					icon: 'images/coda-collab-local-editing',
					heading: _('Edit locally'),
					description: _('Changes sync when you save'),
					onClick: onEditLocally
				},
				{
					id: 'start-collaborative',
					icon: 'images/coda-collab-collaborative-editing',
					heading: _('Collaborative editing'),
					description: _('Edit together in real-time'),
					onClick: function () { that._saveAndSwitchToServerMode(); }
				}
			],
			titleAvatar
		);
	},

	// Show a "keep viewing vs. join collab editing" choice using
	// the two-card layout.  Used both when another user has just
	// started editing and when a collaborative session is already
	// active - only the title/subtitle (and optional avatar image
	// shown next to the title) differ.
	_showCollabJoinDialog: function (title, subtitle, avatar) {
		var that = this;
		this._showTwoCardDialog(
			'collab-join-modal',
			title,
			subtitle,
			[
				{
					id: 'collab-keep-viewing',
					icon: 'images/coda-collab-local-viewing',
					heading: _('Keep viewing local copy'),
					description: _('Continue with your version'),
					onClick: function () {
						// Stay in current WASM read-only mode.
					}
				},
				{
					id: 'collab-join',
					icon: 'images/coda-collab-collaborative-editing',
					heading: _('Join collaborative editing'),
					description: _('Edit together in real-time'),
					onClick: function () {
						if (window.collab.editingActive) {
							// Someone is editing locally - ask them to
							// save and switch, then wait.
							that._waitForCollabSave();
							window.collab.sendMessage({type: 'switch_to_collab'});
						} else {
							// No active editor - just switch directly.
							window.switchToServerMode();
						}
					}
				}
			],
			avatar
		);
	},

	// Start waiting for the local editor to save and switch.
	// Shows a busy indicator and sets a timeout so we switch
	// even if the editor does not respond (e.g., they have a
	// dialog open or have already left).
	_waitForCollabSave: function () {
		this._waitingForCollabSwitch = true;
		this.fire('showbusy', {
			label: _('Waiting for changes to be saved...')
		});
		var that = this;
		this._collabSaveTimeout = setTimeout(function () {
			that._finishCollabSwitch();
		}, 10000);
	},

	// Called when the wait is over (editor saved, timed out, or
	// all other users left).  Cleans up and switches.
	_finishCollabSwitch: function () {
		if (!this._waitingForCollabSwitch)
			return;
		this._waitingForCollabSwitch = false;
		if (this._collabSaveTimeout) {
			clearTimeout(this._collabSaveTimeout);
			this._collabSaveTimeout = null;
		}
		this.fire('hidebusy');
		window.switchToServerMode();
	},

	// The local editor has saved and is switching to server mode.
	_onEditorSavedAndSwitching: function () {
		this._finishCollabSwitch();
	},

	// A collab user left while we were waiting for their save.
	// If no other collab users remain, switch now.
	_onCollabUserLeft: function (userId) {
		if (this._waitingForCollabSwitch
			&& window.collab.users && window.collab.users.length === 0) {
			this._finishCollabSwitch();
		}
		// Forget a user who is still gone once a reload of their view would have joined
		// again (so that their return is named):
		if (userId && this._collabUsersNamed && this._collabUsersNamed.has(userId)) {
			setTimeout(() => {
				if (!window.collab.users.some((user) => user.id === userId)) {
					this._collabUsersNamed.delete(userId);
				}
			}, 30000);
		}
	},

	// Save any local-edit changes and then switch to server mode.
	// If the document has been modified, .uno:Save triggers the
	// per-platform upload path (collabSaveToServer for COWASM, the
	// commandresult-driven collab.uploadFile in main.js for CODA),
	// and the _switchToServerAfterSave flag causes switchToServerMode
	// to be called after the upload completes.  If there are no
	// modifications, .uno:Save is a no-op and we switch immediately.
	_saveAndSwitchToServerMode: function () {
		if (this._permission === 'edit' && this._everModified) {
			window._switchToServerAfterSave = true;
			this.save(true /* dontTerminateEdit */,
				false /* dontSaveIfUnmodified */);
		} else {
			window.collab.sendMessage({type: 'saved_and_switching'});
			window.switchToServerMode();
		}
	},

	// Save what the user changed, for a native host that is waiting on the
	// result.  A document with nothing to save is answered at once with
	// answerNothingToSave, so the host hears back either way.  Answers
	// whether a save was started.  A dead session can never answer a save,
	// and the page already showed its error for it.  A draft has no file of
	// its own to save to.
	_saveForNativeHost: function (answerNothingToSave) {
		if (this._permission !== 'edit' || !this._everModified ||
			this._fatal || !app.socket.connected() || this._isDraft) {
			answerNothingToSave();
			return false;
		}
		this.save(true /* dontTerminateEdit */,
			false /* dontSaveIfUnmodified */);
		return true;
	},

	// The purpose of the save the page runs for the native host, or null:
	// 'quiet' (the host asked on its own) or 'close'.
	_pendingNativeSave: null,

	// The open save-failed prompt, or null: what it shows, whether a close
	// waits on the user's choice, and whether the save failed in its upload
	// to storage.
	_saveFailedPrompt: null,

	// The last step of a close, after the save.
	_finishClose: null,

	// Save any local-edit changes and then close the window, or settle a
	// draft first (see _closeDraft).  Mirrors _saveAndSwitchToServerMode
	// but the post-save action is window close, signalled to the native
	// host via a CLOSE_WINDOW message once the save (and, for remote docs,
	// the subsequent integrator upload) completes.
	// A close joins the save that the page already runs, or the open prompt
	// of the save that failed.
	_saveAndClose: function (finishClose) {
		const closeWindow = function () { window.postMobileMessage('CLOSE_WINDOW'); };
		this._finishClose = finishClose || closeWindow;

		// A recovered draft is settled like any other draft.
		if (this._recovered && !this._isDraft) {
			this._showRecoveredClosePrompt();
			return;
		}

		var prompt = this._saveFailedPrompt;
		if (prompt) {
			if (window.ThisIsTheQtApp)
				window.postMobileMessage('BRING_TO_FRONT');
			if (!prompt.closing)
				this._showSaveFailedPrompt(
					prompt.errorDetail, prompt.fileName, true, prompt.uploadFailed);
			return;
		}

		if (this._isDraft) {
			this._closeDraft();
			return;
		}
		if (this._pendingNativeSave) {
			this._pendingNativeSave = 'close';
			return;
		}

		if (this._saveForNativeHost(this._finishClose))
			this._pendingNativeSave = 'close';
	},

	// A save the native host asked for on its own, not the user.  It joins
	// the save the page already runs, whose result answers the host too.
	_saveQuietlyForNativeHost: function () {
		if (this._pendingNativeSave)
			return;
		var answer = function () { window.postMobileMessage('SAVECOMPLETED'); };
		if (this._saveForNativeHost(answer))
			this._pendingNativeSave = 'quiet';
	},

	// A save wsd started on its own is nobody's, so the native host hears
	// nothing of its result.  wsd refuses a save while its own runs,
	// without a word, so a save the page asked for in that time is asked
	// again once wsd's save is done.  Answers whether the result was
	// wsd's own.
	_takeAutosaveResult: function (autosave) {
		if (!autosave)
			return false;
		var pending = this._pendingNativeSave;
		if (pending) {
			this._pendingNativeSave = null;
			if (pending === 'close')
				this._saveAndClose(this._finishClose);
			else
				this._saveQuietlyForNativeHost();
		}
		return true;
	},

	_nativeSaveSucceeded: function (autosave) {
		if (this._takeAutosaveResult(autosave))
			return;
		var pending = this._pendingNativeSave;
		this._pendingNativeSave = null;
		window.postMobileMessage('SAVECOMPLETED');
		if (pending === 'close')
			this._finishClose();
	},

	_nativeSaveFailed: function (autosave, errorDetail, storageConflict, uploadFailed) {
		const hadPendingSave = !!this._pendingNativeSave;
		if (this._takeAutosaveResult(autosave)) {
			// Only the user can settle a conflict. A save of the page that was
			// asked again meets the conflict itself.
			if (storageConflict && !hadPendingSave)
				this._showCollabConflictPrompt(errorDetail, storageConflict.wasSwitching);
			return;
		}
		var pending = this._pendingNativeSave;
		this._pendingNativeSave = null;
		// A quiet save tells the user only about a conflict, and its tab stays
		// where it is. The host hears of every other prompt, so it can bring a
		// hidden tab to the front for it.
		const isQuiet = pending === 'quiet';
		window.postMobileMessage(isQuiet ? 'SAVEFAILED' : 'SAVEFAILED prompt');
		if (storageConflict && pending !== 'close') {
			this._showCollabConflictPrompt(errorDetail, storageConflict.wasSwitching);
		} else if (!isQuiet) {
			this._showSaveFailedPrompt(
				errorDetail, undefined, pending === 'close', uploadFailed);
		}
	},

	// The prompt of an upload that failed closes. Answers that prompt, or null when none was
	// open. The prompt of a save that could not write its local file stays. With focusHandled,
	// the keyboard focus stays where it is.
	_takeUploadFailedPrompt: function (focusHandled) {
		const prompt = this._saveFailedPrompt;
		if (!prompt || !prompt.uploadFailed)
			return null;
		this.uiManager.closeModal(this.uiManager.generateModalId('savefailed'), focusHandled);
		this._saveFailedPrompt = null;
		return prompt;
	},

	// The prompt of an upload that failed closes, and a close that waited on the choice of the
	// user ends. The keyboard focus returns to the element that had it before the prompt opened.
	_closeUploadFailedPrompt: function () {
		const prompt = this._takeUploadFailedPrompt(false /* focusHandled */);
		if (prompt && prompt.closing)
			this._finishClose();
	},

	// A later try of an upload found the document changed in storage. The conflict choices
	// take the place of the prompt of the failed upload, and a close that waited on that
	// prompt is cancelled.
	_showConflictOfUploadRetry: function (errorDetail) {
		const prompt = this._takeUploadFailedPrompt(true /* focusHandled */);
		if (prompt && prompt.closing)
			window.postMobileMessage('CLOSE_CANCELLED');
		this._showCollabConflictPrompt(errorDetail, false /* wasSwitching */);
	},

	// A remote document whose upload was refused because it changed in storage in the meantime
	// offers the choices of the document conflict dialog (with Discard joining the others on the
	// server):
	_showCollabConflictPrompt: function (errorDetail, wasSwitching) {
		const buttons = [
			{ id: 'collab-conflict-cancel', text: _('Cancel') },
			{ id: 'collab-conflict-discard', text: _('Discard') },
			{ id: 'collab-conflict-overwrite', text: _('Overwrite') },
			{ id: 'collab-conflict-saveas', text: _('Save to new file') },
		];
		const callbacks = [
			{ id: 'collab-conflict-cancel', func_: null },
			{
				id: 'collab-conflict-discard',
				func_: () => {
					window.collab.sendMessage({type: 'saved_and_switching'});
					window.switchToServerMode();
				},
			},
			{
				id: 'collab-conflict-overwrite',
				func_: () => {
					window._codaForceNextUpload = true;
					window._switchToServerAfterSave = wasSwitching;
					this.save(true /* dontTerminateEdit */, false /* dontSaveIfUnmodified */);
				},
			},
			{
				id: 'collab-conflict-saveas',
				func_: () => { window.postMobileMessage('uno .uno:SaveAs'); },
			},
		];
		this.uiManager.showModalWithCustomButtons(
			'collab-conflict', _('Document has been changed'),
			_('Document has been changed in storage. What would you like to do with your unsaved changes?'),
			false, buttons, callbacks, errorDetail);
	},

	// True while the document is the copy recovered after a crash, and the user
	// has neither saved nor discarded it.
	_recovered: false,

	_recoveredBarText: function () {
		return _('Document recovered after a crash. Save to keep the recovered changes.');
	},

	_hideRecoveredBar: function () {
		this.uiManager.closeSnackbarWithLabel(this._recoveredBarText());
	},

	_showRecoveredBar: function () {
		if (!this._recovered || this._recoveredSaving)
			return;
		// One bar at a time. The one on screen may be fading out already, so the new one
		// waits in the queue and shows once it is gone.
		this._hideRecoveredBar();
		this.uiManager.showSnackbar(
			this._recoveredBarText(),
			_('Save'),
			() => {
				this._recoveredSaving = true;
				this.save(false /* dontTerminateEdit */, false /* dontSaveIfUnmodified */);
			},
			-1 /* timeout */,
			false /* hasProgress */,
			false /* withDismiss */);
	},

	// True from the pick of Save until that save ends. The bar stays away meanwhile.
	_recoveredSaving: false,

	_closeAfterRecoveredSave: false,

	_onRecoveredSaved: function (e) {
		this._recovered = false;
		this._recoveredSaving = false;
		this._hideRecoveredBar();
		// A document saved to its own file is not loaded again, so the save ends here and
		// the view turns editable.
		if (e.inPlace) {
			window.postMobileMessage('RECOVEREDSAVED');
			if (!this._closeAfterRecoveredSave)
				this.setPermission('edit');
		}
		if (this._closeAfterRecoveredSave) {
			this._closeAfterRecoveredSave = false;
			this._finishClose();
		}
	},

	_onRecovered: function (e) {
		if (e.saveAs) {
			// The save that the page asked for wrote nothing, and a Save As takes its place.
			// The user can leave that without a save, so a close stops here.
			this._closeAfterRecoveredSave = false;
			this._recoveredSaving = false;
			window.postMobileMessage('SAVEFAILED');
			window.postMobileMessage('uno .uno:SaveAs');
			return;
		}
		this._recovered = true;
	},

	// A recovered document that the user has neither saved nor discarded asks
	// before it closes. Save writes it over the file it had before the crash,
	// and the document closes after that.
	_showRecoveredClosePrompt: function () {
		const that = this;
		// While the prompt is open, it is the only place to decide, so the bar is closed.
		this._hideRecoveredBar();
		if (window.ThisIsTheQtApp || window.ThisIsTheWindowsApp)
			window.postMobileMessage('BRING_TO_FRONT');
		const keepOpen = function () { window.postMobileMessage('CLOSE_CANCELLED'); };
		const cancel = function () {
			keepOpen();
			that._showRecoveredBar();
		};
		const buttons = [
			{ id: 'recovered-cancel', text: _('Cancel') },
			{ id: 'recovered-discard', text: _('Discard') },
			{ id: 'recovered-save', text: _('Save'), 'has_default': true },
		];
		const callbacks = [
			{ id: 'recovered-cancel', func_: cancel },
			{ id: '__POPOVER__', func: cancel },
			// The X of the title bar.
			{ id: '__DIALOG__', func: cancel },
			{
				id: 'recovered-discard',
				func_: function () {
					that._recovered = false;
					app.socket.sendMessage('discardrecovered');
					that._finishClose();
				},
			},
			{
				id: 'recovered-save',
				func_: function () {
					keepOpen();
					that._closeAfterRecoveredSave = true;
					that._recoveredSaving = true;
					that.save(false /* dontTerminateEdit */, false /* dontSaveIfUnmodified */);
				},
			},
		];
		this.uiManager.showModalWithCustomButtons('recoveredclose',
			_('Document has been recovered'),
			_('Document was recovered after a crash. What would you like to do with the recovered changes?'),
			false, buttons, callbacks, undefined, 'recovered-save');
	},

	// The desktop apps write the user's own file, which can be read-only
	// or held open by another program. fileName names the file a Save As
	// failed to write. With closing, the user's choice ends a close. With
	// uploadFailed, the local file is written and its upload to storage failed.
	_showSaveFailedPrompt: function (errorDetail, fileName, closing, uploadFailed) {
		// A failed save keeps the recovered document open.
		this._closeAfterRecoveredSave = false;
		this._recoveredSaving = false;
		var dialogId = this.uiManager.generateModalId('savefailed');
		if (this._saveFailedPrompt)
			this.uiManager.closeModal(dialogId, true);
		closing = !!closing;
		this._saveFailedPrompt = {
			errorDetail: errorDetail,
			fileName: fileName,
			closing: closing,
			uploadFailed: !!uploadFailed,
		};

		var that = this;
		var decided = function (closeMessage) {
			that._saveFailedPrompt = null;
			if (closing)
				window.postMobileMessage(closeMessage);
			that._showRecoveredBar();
		};
		var cancel = function () { decided('CLOSE_CANCELLED'); };
		var closeWithoutSaving = function () {
			that._saveFailedPrompt = null;
			if (that._isDraft)
				window.postMobileMessage('DISCARD_DRAFT');
			that._finishClose();
		};
		var saveAs = function () {
			decided('CLOSE_CANCELLED');
			window.postMobileMessage('uno .uno:SaveAs');
		};

		var buttons = [{ id: 'savefailed-cancel', text: _('Cancel') }];
		var callbacks = [
			{ id: 'savefailed-cancel', func_: cancel },
			{ id: '__POPOVER__', func: cancel },
			// The X of the title bar.
			{ id: '__DIALOG__', func: cancel },
		];
		if (closing) {
			buttons.push({ id: 'savefailed-close', text: _('Close without saving') });
			callbacks.push({ id: 'savefailed-close', func_: closeWithoutSaving });
		}
		buttons.push({ id: 'savefailed-saveas', text: _('Save As'), 'has_default': true });
		callbacks.push({ id: 'savefailed-saveas', func_: saveAs });

		var message = _('"%FILENAME" could not be written. The file may be read-only or in use by another program. You can save your changes to a different file.');
		// A remote document save fails in the upload to the server, which
		// returns the error in the details. A Save As names the local file that
		// it failed to write.
		if (window.codaRemotePage && !fileName)
			message = _('"%FILENAME" could not be saved to the server. Your changes are kept on this computer, and you can save them to a different file.');

		if (!fileName)
			fileName = this['wopi'].BaseFileName
				|| decodeURIComponent(this.options.doc.split(/[?#]/)[0].split('/').pop());
		message = message.replace('%FILENAME', fileName);

		this.uiManager.showModalWithCustomButtons('savefailed',
			_('Cannot Save Document'), message, false, buttons, callbacks, errorDetail,
			'savefailed-saveas');
	},

	// A draft has no file the user chose yet, so its save picks a name first
	// and nothing is saved before. The Save dialog offers the format of the
	// document, for a template the format that the template is for. The Save
	// As view is the fallback while that format is unknown or has no card, in
	// an app that has that view. Answers whether the Save dialog opens.
	_saveDraft: function () {
		return this.backstageView.saveAs(
			app.getDocumentFormatOfTemplate(this.documentFormat));
	},

	// A draft lives only in the drafts folder, so closing one that holds
	// anything asks where to keep it. The native host gets one answer:
	// SAVEAS_AND_CLOSE (close once the open Save dialog saved the document),
	// DISCARD_DRAFT then CLOSE_WINDOW, or CLOSE_CANCELLED. BRING_TO_FRONT
	// comes before a prompt, because a page at the back does not draw one.
	// CODA-Q and CODA-W handle it.
	_closeDraft: function () {
		const that = this;
		var discard = function () {
			// The changes of a draft recovered after a crash go with it.
			if (that._recovered) {
				that._recovered = false;
				app.socket.sendMessage('discardrecovered');
			}
			window.postMobileMessage('DISCARD_DRAFT');
			window.postMobileMessage('CLOSE_WINDOW');
		};
		if (!this._everModified && !this._isRecoveredDraft && !this._recovered) {
			discard();
			return;
		}

		if (window.ThisIsTheQtApp || window.ThisIsTheWindowsApp)
			window.postMobileMessage('BRING_TO_FRONT');
		var promptId = 'draft-close-prompt';
		// A second close while the prompt is up waits for its answer.
		if (document.getElementById(this.uiManager.generateModalId(promptId)))
			return;

		var cancel = function () {
			window.postMobileMessage('CLOSE_CANCELLED');
		};
		// The file of a draft is in the format of its template, which the
		// user did not choose, so the name goes without the extension.
		var fileName = (this['wopi'] && this['wopi'].BaseFileName) || '';
		var dot = fileName.lastIndexOf('.');
		if (dot > 0)
			fileName = fileName.substring(0, dot);
		this.uiManager.showModalWithCustomButtons(
			promptId,
			_('Save Changes?'),
			_('Save changes to "%1" before closing? If you don\'t save, your changes will be permanently lost.')
				.replace('%1', fileName),
			false,
			[
				{ id: 'draft-close-cancel', text: _('Cancel') },
				{ id: 'draft-close-discard', text: _('Discard') },
				{ id: 'draft-close-save', text: _('Save'), 'has_default': true },
			],
			[
				// The close can wait for the Save dialog only. The user can
				// leave the Save As view without a save, so the close stops there.
				{ id: 'draft-close-save', func_: () => {
					window.postMobileMessage(
						this._saveDraft() ? 'SAVEAS_AND_CLOSE' : 'CLOSE_CANCELLED');
				} },
				{ id: 'draft-close-discard', func_: discard },
				{ id: 'draft-close-cancel', func_: cancel },
				// The title bar's close button and Escape.
				{ id: '__POPOVER__', func: cancel },
			]);
	},

	// Another user wants to start collaborative editing.  Ask
	// whether to save local changes and switch to server mode.  If
	// a dialog is already open (e.g., the edit choice dialog), do
	// nothing - the user will make their own choice via the dialog
	// buttons.
	_onSwitchToCollabRequest: function (userName) {
		if (this.uiManager.isAnyDialogOpen())
			return;
		if (this.isEditMode()) {
			this._showCollabEditChoiceDialog(
				_('{0} wants to edit together').replace('{0}', userName),
				_('Choose how you\'d like to continue:'),
				() => {});
		} else {
			this._saveAndSwitchToServerMode();
		}
	},

	// A newly-joining user opens a document where a
	// collaborative editing session is already active.
	_onCollabEditingActive: function () {
		this._showCollabJoinDialog(
			_('How would you like to edit?'),
			_('Other users are editing this document. Choose how you\'d like to continue:'));
	},

	// Someone opened the document we are editing locally.
	_onCollabUserJoined: function (userName, avatar, userId) {
		if (!this.isEditMode())
			return;
		// A user is named again only after being gone for longer than a reload takes (as
		// the view of a browser user loads the document again after every save of this
		// window, and so leaves and joins again):
		if (userId) {
			if (!this._collabUsersNamed) {
				this._collabUsersNamed = new Set();
			}
			if (this._collabUsersNamed.has(userId)) {
				return;
			}
			this._collabUsersNamed.add(userId);
		}
		this._showCollabEditChoiceDialog(
			avatar
				? { name: userName, rest: _('opened this document') }
				: _('{0} opened this document').replace('{0}', userName),
			_('Choose how you\'d like to continue:'),
			function () {},
			avatar);
	},

	// Another user has just started editing while we were
	// viewing.  Offer to keep viewing locally or join the
	// collaborative session.
	_onOtherUserEditingStarted: function (userName, avatar) {
		var title = avatar
			? { name: userName, rest: _('started editing') }
			: _('{0} started editing').replace('{0}', userName);
		// Joining from edit mode saves the local changes first.
		if (this.isEditMode())
		{
			this._showCollabEditChoiceDialog(
				title, _('Choose how you\'d like to continue:'), function () {}, avatar);
			return;
		}
		this._showCollabJoinDialog(
			title,
			_('Someone else is now editing this document. Choose how you\'d like to continue:'),
			avatar);
	},

	// Notify the collab broker that editing is starting so that
	// users who join later are informed.
	_sendEditingStarted: function () {
		if (window.ThisIsTheEmscriptenApp || window.mode.isCODesktop()) {
			window.collab.sendMessage({type: 'editing_started'});
		}
	},

	// from read-only to edit mode
	_switchToEditMode: function () {
		// A recovered document stays read-only until its changes are saved.
		if (this._recovered) {
			this._showRecoveredBar();
			return;
		}

		this._sendEditingStarted();

		// With other collab users present, offer the choice between
		// local and collaborative editing.
		if ((window.ThisIsTheEmscriptenApp || window.mode.isCODesktop())
			&& window.collab.users && window.collab.users.length > 0) {
			this._showCollabEditChoiceDialog(
				_('How would you like to edit?'),
				_('Other users are viewing this document. Choose how you\'d like to continue:'),
				this._proceedEditMode.bind(this));
			return;
		}

		// This will be handled by the native mobile app instead
		if (this._shouldStartReadOnly() && !window.ThisIsAnApp) {
			var fileName = this['wopi'].BaseFileName;
			var extension = this._getFileExtension(fileName);

			// For defined formats (from server config), just proceed to edit mode without dialog
			if (app.isViewModeExtension(extension)) {
				this._proceedEditMode();
				return;
			}

			var extensionInfo = this.readonlyStartingFormats[extension];

			var yesButtonText = !this['wopi'].UserCanNotWriteRelative ? _('Save as ODF format'): null;
			var noButtonText = extensionInfo.canEdit ? _('Continue editing') : _('Continue read only');

			if (!yesButtonText) {
				yesButtonText = noButtonText;
				noButtonText = null;
			}

			var yesFunction = !noButtonText ? function() { this._proceedEditMode(); }.bind(this) : function() { this._offerSaveAs(); }.bind(this);
			var noFunction = function() { this._proceedEditMode(); }.bind(this);

			this.uiManager.showYesNoButton(
				'switch-to-edit-mode-modal', // id.
				'', // Title.
				_('This document may contain formatting or content that cannot be saved in the current file format.'), // Message.
				yesButtonText,
				noButtonText,
				yesFunction,
				noFunction,
				false // Cancellable.
			);
		} else {
			this._proceedEditMode();
		}
	},

	_requestFileCopy: function() {
		if (app.isReadOnly()) {
			window.postMobileMessage('REQUESTFILECOPY');
		} else {
			this._switchToEditMode();
		}
	},

	// Update the client-side comment and redline edit flags for the view
	// and edit toggle. A genuinely read-only session is skipped: its flags
	// were set at session start from the real document state (for example
	// comments allowed on an otherwise read-only PDF).
	_setViewReadOnlyFlags: function (readOnly) {
		if (app.isReadOnly())
			return;
		app.file.editComment = !readOnly;
		app.file.allowManageRedlines = !readOnly;
	},

	// Tell core whether this view is read-only. Same gate as above.
	_sendViewReadOnly: function (readOnly) {
		if (app.isReadOnly())
			return;
		// Only a live view takes the message. The reconnect sets the state
		// of a reloaded view.
		if (app.socket && app.socket.connected())
			app.socket.sendMessage('setviewreadonly value=' + readOnly);
	},

	_enterEditMode: function (perm) {
		this._permission = perm;
		this._viewingForLocalEditors = false;
		this._localEditorsDialogPending = false;
		this._stopWaitingForLocalEditors();
		this._closeLocalEditorsSnackbar();

		if ((window.mode.phoneView() || window.mode.tabletView()) && this._textInput && this.getDocType() === 'text') {
			this._textInput.setSwitchedToEditMode();
		}

		if (app.map['stateChangeHandler'].getItemValue('EditDoc') === 'false')
			app.map.sendUnoCommand('.uno:EditDoc?Editable:bool=true');

		// Make the view editable in core before the listeners run, so the
		// commands they send are accepted.
		this._sendViewReadOnly(false);
		this._setViewReadOnlyFlags(false);

		app.events.fire('updatepermission', {perm : perm});

		if (this._docLayer._docType === 'text' && (window.mode.phoneView() || window.mode.tabletView())) {
			app.activeDocument.activeLayout.applyZoom(10);
		}

		if (window.ThisIsTheiOSApp && window.mode.tabletView() && this._docLayer._docType === 'spreadsheet')
			this.showCalcInputBar();

		if (
			window.ThisIsTheAndroidApp ||
			window.ThisIsTheMacOSApp ||
			window.ThisIsTheWindowsApp
		)
			window.postMobileMessage('EDITMODE on');
	},

	_enterReadOnlyMode: function (perm) {
		// The dispatcher refuses an action while a dialog is open,
		// close the dialogs first so the cell edit below is accepted.
		this.fire('closealldialogs');

		// Finish an open cell edit while the view is still editable
		this.acceptPendingCellEdit();

		this._permission = perm;

		// disable all user interaction, will need to add keyboard too
		if (this._docLayer) {
			this._docLayer._onUpdateCursor();
			this._docLayer._clearSelections();
		}

		this._setViewReadOnlyFlags(true);

		app.events.fire('updatepermission', {perm : perm});
		this.fire('closemobilewizard');

		// Mark the view read-only in core only after the listeners above
		// have sent their cleanup commands. The kit accepts sidebar show
		// and hide only for an editable view, so the sidebar hide sent on
		// updatepermission must arrive while the view is still editable,
		// or core keeps its sidebar open and it cannot be reopened later.
		this._sendViewReadOnly(true);

		if (
			window.ThisIsTheAndroidApp ||
			window.ThisIsTheMacOSApp ||
			window.ThisIsTheWindowsApp
		)
			window.postMobileMessage('EDITMODE off');
	},

	// Is user currently in read only mode (i.e: initial mobile read only view mode, user may have write access)
	isReadOnlyMode: function() {
		return this._permission === 'readonly';
	},

	// Is user currently in editing mode
	isEditMode: function() {
		return this._permission === 'edit';
	}
});

// The server marks the copy of a document recovered after a crash. Its bar shows while the
// document is neither saved nor discarded.
window.L.Map.addInitHook(function () {
	this.on('recovered', this._onRecovered, this);
	this.on('recoveredsaved', this._onRecoveredSaved, this);
	// A load that failed, or waits for a password, has no document to save yet.
	// Only the first status shows the bar, a large document sends many while it loads.
	const showRecoveredBarOnLoad = function (event) {
		if (!event.status)
			return;
		this.off('docloaded', showRecoveredBarOnLoad, this);
		this._showRecoveredBar();
	};
	this.on('docloaded', showRecoveredBarOnLoad, this);
	// A pick of viewing in the mode menu closes every snackbar, so the bar comes back. The
	// other picks go through the switch to editing, which shows it.
	this.on('modeselected', function (event) {
		if (event.mode === 'view')
			this._showRecoveredBar();
	}, this);
	// The bar belongs to the document, so it is away while the File view covers it.
	this.on('backstageshow', this._hideRecoveredBar, this);
	this.on('backstagehide', this._showRecoveredBar, this);
	this.on('saveascancelled', function () {
		this._closeAfterRecoveredSave = false;
		this._recoveredSaving = false;
		this._showRecoveredBar();
	}, this);
});
