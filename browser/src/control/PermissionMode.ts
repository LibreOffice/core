/* -*- js-indent-level: 8 -*- */
/**
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 *
 * PermissionMode.ts - Manages the Permission and View Mode UI
 *
 * This file controls the display and interaction of the "Viewing" vs "Editing" mode
 * dropdown and the "Read-only" indicator in the UI. It handles the logic for
 * switching between edit and readonly permissions based on user interaction and
 * document state.
 *
 * ### Key Features:
 * - **Permission Management**: Switches document permission between 'edit' and 'readonly'.
 * - **UI State Handling**: Dynamically shows a "Read-only" label or a "Thinking/Editing" dropdown.
 * - **Dropdown Integration**: Uses JSDialogBuilder to create and manage the mode selection menu.
 * - **Event Listeners**: Reacts to 'updatepermission' events to refresh the UI state.
 *
 * ### Guidelines:
 * - Use `updateReadonlyIndicator()` to refresh the UI based on current map permissions.
 * - `handleModeSelection(mode)` triggers the actual permission change logic.
 * - Ensure `_setupDropdown()` is called to initialize the JSDialog components.
 */

declare var JSDialog: any;

// The command that starts change recording for this view in review mode.
const reviewRecordingCommand = '.uno:TrackChangesInThisView';
// The command that stops change recording. It takes an argument because swriter.sdi gives
// TrackChangesInThisView none and core treats that as on.
const reviewStopCommand = '.uno:TrackChanges?TrackChanges:bool=false';

// True when the user may move between Editing mode and Viewing mode. The server administrator
// turns this off with view_mode.allow_switching in coolwsd.xml, and an integrator turns it off for
// one document with the ViewModeSwitching key in ui_defaults.
function isModeSwitchingAllowed(): boolean {
	return window.viewModeSwitching !== false;
}

function isCommandLocked(map: MapInterface, command: string): boolean {
	return map.isLockedUser() && map.isLockedItem(command);
}

function isCommandRestricted(map: MapInterface, command: string): boolean {
	return map.isRestrictedUser() && map.isRestrictedItem(command);
}

// Review mode is editing with change recording on. One value names the situation the view is in.
enum ReviewModeState {
	// Core has not yet reported whether recording is on. Not reviewing.
	Unknown,
	// Not reviewing: the view is read-only, or it is editing with recording off.
	Off,
	// The user picked Review Mode while the view was read-only. Waiting for the edit permission.
	Requested,
	// The recording command was sent. Waiting for core to confirm that recording is on.
	Starting,
	// Editing with recording on.
	On,
}

// What caused a transition.
enum ReviewModeTrigger {
	// A choice in the mode dropdown.
	User,
	// The view became editable or read-only.
	Permission,
	// Core reported the .uno:TrackChanges state.
	CoreState,
}

// The moves review mode can make, with what each one does to recording and the Review tab.
function reviewModeTransitions(
	map: MapInterface,
): StateMachineTransition<ReviewModeState, ReviewModeTrigger>[] {
	const { Unknown, Off, Requested, Starting, On } = ReviewModeState;
	const { User, Permission, CoreState } = ReviewModeTrigger;

	const showReviewTab = () => {
		map.uiManager.notebookbar?.selectTab('Review');
	};
	const startRecording = () => {
		map.sendUnoCommand(reviewRecordingCommand);
	};
	const startRecordingAndShowTab = () => {
		startRecording();
		showReviewTab();
	};
	// Viewing mode does not need recording off, so a user who may not stop recording still
	// switches to it.
	const stopRecording = () => {
		if (
			!isCommandLocked(map, reviewStopCommand) &&
			!isCommandRestricted(map, reviewStopCommand)
		)
			map.sendUnoCommand(reviewStopCommand);
	};

	return [
		// The first report from core. A document loaded with recording on keeps its tab.
		{ from: Unknown, to: Off, triggers: [CoreState] },
		{ from: Unknown, to: On, triggers: [CoreState, Permission] },
		{ from: Unknown, to: On, triggers: [User], action: showReviewTab },
		{
			from: Unknown,
			to: Starting,
			triggers: [User],
			action: startRecordingAndShowTab,
		},
		{ from: Unknown, to: Requested, triggers: [User] },

		// A core report of recording on keeps the current tab. Recording is shared by the
		// whole document, so the report can come from another user's action. A view that
		// becomes editable while recording is already on keeps its tab too.
		{ from: Off, to: On, triggers: [User], action: showReviewTab },
		{ from: Off, to: On, triggers: [CoreState, Permission] },
		{
			from: Off,
			to: Starting,
			triggers: [User],
			action: startRecordingAndShowTab,
		},
		{ from: Off, to: Requested, triggers: [User] },

		// The edit permission arrived for a review request made while read-only.
		{ from: Requested, to: Requested, triggers: [User] },
		{
			from: Requested,
			to: Starting,
			triggers: [Permission],
			action: startRecordingAndShowTab,
		},
		{ from: Requested, to: On, triggers: [Permission], action: showReviewTab },
		{ from: Requested, to: Off, triggers: [User, Permission] },

		// The view became editable again while waiting, so a reloaded view records too.
		{
			from: Starting,
			to: Starting,
			triggers: [Permission],
			action: startRecording,
		},
		{ from: Starting, to: On, triggers: [CoreState] },
		// Leaving review mode by choice stops this user's recording. A read-only view takes
		// no command.
		{ from: Starting, to: Off, triggers: [User], action: stopRecording },
		{ from: Starting, to: Off, triggers: [Permission] },
		{ from: On, to: Off, triggers: [User], action: stopRecording },
		{ from: On, to: Off, triggers: [CoreState, Permission] },
	];
}

// Holds the review mode state and performs every change to it.
class ReviewModeMachine extends StateMachine<
	ReviewModeState,
	ReviewModeTrigger
> {
	private map: MapInterface;

	constructor(map: MapInterface, onChanged: () => void) {
		super({
			name: 'ReviewModeMachine',
			initial: ReviewModeState.Unknown,
			transitions: reviewModeTransitions(map),
			stateNames: ReviewModeState,
			triggerNames: ReviewModeTrigger,
			onChanged: onChanged,
		});
		this.map = map;
	}

	// True while the view is in review mode, whether or not core has confirmed recording yet.
	isReviewing(): boolean {
		return this.is(ReviewModeState.Starting, ReviewModeState.On);
	}

	// The recording state core last reported for this view.
	isRecording(): boolean {
		const state =
			this.map['stateChangeHandler'].getItemValue('.uno:TrackChanges');
		return state === 'true' || state === true;
	}
}

class PermissionViewMode extends JSDialogComponent {
	viewModeContainer!: HTMLElement;
	viewModeLabel!: HTMLElement;
	// The text inside viewModeLabel. It names the mode the view is in: "Read-only" when the
	// user may not write, and otherwise the current mode when the mode switch is turned off.
	viewModeLabelText!: HTMLElement;
	viewModeDropdown!: HTMLElement;
	shareAsContainer!: HTMLElement;
	notebookbarBuilder!: JSBuilder;
	reviewMode: ReviewModeMachine;
	private documentWasLoaded = false;

	constructor(map: MapInterface) {
		super(map, 'PermissionViewMode', 'permission');
		this.reviewMode = new ReviewModeMachine(
			map,
			this.updateReadonlyIndicator.bind(this),
		);
	}

	init(): void {
		this.setupContainer();
		if (this.viewModeContainer) {
			app.events.on('updatepermission', this.onUpdatePermission.bind(this));
			this.map.prepend('back', this.onBack);
			this.map.on('commandstatechanged', this.onCommandStateChanged, this);

			this.documentWasLoaded = this.map._docLoaded;
			this.map.on('docloaded', this.onDocumentLoaded, this);

			// may be not ready now and will apply update in above callback
			this.updateReadonlyIndicator();
		}
	}

	protected createBuilder(): void {
		this.builder = new window.L.control.jsDialogBuilder({
			mobileWizard: this,
			map: this.map,
			cssClass: 'jsdialog',
			callback: this.onJSDialogEvent.bind(this),
			noLabelsForUnoButtons: false,
		});

		this.notebookbarBuilder = new window.L.control.notebookbarBuilder({
			mobileWizard: this,
			map: this.map,
			cssClass: 'notebookbar',
			suffix: 'notebookbar',
		});
	}

	protected setupContainer(parentContainer?: HTMLElement): void {
		this.viewModeContainer = window.L.DomUtil.get('viewMode');
		if (!this.viewModeContainer) return;

		// The label that names the mode, beside the dropdown that changes it.
		this.viewModeLabel = window.L.DomUtil.create(
			'div',
			'unotoolbutton notebookbar ui-content unospan inline hidden',
			this.viewModeContainer,
		);
		this.viewModeLabel.id = 'viewModeLabel';
		this.viewModeLabel.setAttribute('tabindex', '-1');
		this.viewModeLabel.setAttribute('data-cooltip', _('Permission Mode'));

		this.viewModeLabelText = window.L.DomUtil.create(
			'span',
			'ui-content unolabel',
			this.viewModeLabel,
		);
		this.viewModeLabelText.textContent = _('Read-only');

		// Dropdown container for JSDialog-based implementation
		this.viewModeDropdown = window.L.DomUtil.create(
			'div',
			'viewModeDropdown notebookbar',
			this.viewModeContainer,
		);
		this.viewModeDropdown.id = 'viewModeDropdown';
		const separator = window.L.DomUtil.get('closebuttonwrapperseparator');
		this.shareAsContainer = window.L.DomUtil.create(
			'div',
			'shareAsContainer notebookbar',
		);
		this.shareAsContainer.id = 'shareAsContainer';
		separator.parentNode.insertBefore(this.shareAsContainer, separator);

		this.createBuilder();
		this._buildUI();
	}

	private _getMenuButtonJSON(
		text: string,
		visible: boolean,
	): MenuButtonWidgetJSON {
		const isReview = this.reviewMode.isReviewing();
		const menu: Array<MenuDefinition> = [];
		// A restricted user does not see a mode whose command is blocked, and a locked user sees
		// it locked.
		const addMode = (id: string, modeText: string, selected: boolean) => {
			const command = this.modeCommand(id);
			if (command && isCommandRestricted(this.map, command)) return;
			menu.push({
				id: id,
				text: modeText,
				type: 'action',
				selected: selected,
				class:
					command && isCommandLocked(this.map, command) ? 'locking-disabled' : (
						undefined
					),
			});
		};
		addMode('view', _('Viewing Mode'), !this.map.isEditMode());
		addMode('edit', _('Editing Mode'), this.map.isEditMode() && !isReview);
		if (this.map.getDocType() === 'text')
			addMode('review', _('Review Mode'), this.map.isEditMode() && isReview);

		return {
			type: 'menubutton',
			id: 'viewModeDropdownButton',
			text: text,
			image: false, // Suppress image generation
			visible: visible, // JSDialogBuilder checks visible: false
			accessKey: 'VM',
			menu: menu,
		};
	}

	private _buildUI(): void {
		if (this.viewModeDropdown) {
			const data = [this._getMenuButtonJSON(_('Viewing'), false)];
			this.builder?.build(this.viewModeDropdown, data, false);
		}

		this._buildShareButton();
	}

	private _buildShareButton(): void {
		if (!this.shareAsContainer) return;

		const data = [
			{
				type: 'customtoolitem',
				id: 'shareas',
				text: _('Share'),
				command: 'shareas',
				inlineLabel: true,
				accessibility: {
					focusBack: false,
					combination: 'ZS',
					de: null as any,
				},
				tabIndex: 0,
				visible: false,
			},
		];
		this.notebookbarBuilder?.build(this.shareAsContainer, data, false);
	}

	onJSDialogEvent(
		objectType: string,
		eventType: string,
		object: any,
		data: any,
		builder: JSBuilder,
	) {
		if (eventType === 'select') {
			this.handleModeSelection(data);
		}
	}

	// The recording command that picking this mode sends, if any. Review mode starts recording
	// unless it is already on, and editing mode stops it when leaving review mode.
	private modeCommand(mode: string): string | null {
		const isReview = this.reviewMode.isReviewing();
		if (mode === 'review' && !isReview && !this.reviewMode.isRecording())
			return reviewRecordingCommand;
		if (mode === 'edit' && isReview) return reviewStopCommand;
		return null;
	}

	handleModeSelection(mode: string): void {
		if (!isModeSwitchingAllowed()) return;

		const command = this.modeCommand(mode);
		if (
			command &&
			(isCommandLocked(this.map, command) ||
				isCommandRestricted(this.map, command))
		) {
			this.map.openUnlockPopup(command);
			return;
		}

		const currentPermission = this.map._permission;
		const editing = currentPermission === 'edit';
		const state = this.reviewMode.state;
		const isReview = this.reviewMode.isReviewing();
		const requested = state === ReviewModeState.Requested;
		if (
			(mode === 'edit' && editing && !isReview) ||
			(mode === 'review' && editing && isReview) ||
			(mode === 'view' && currentPermission === 'readonly' && !requested)
		) {
			return;
		}

		this.map.uiManager.closeSnackbar();
		this.map.fire('modeselected', { mode: mode });

		if (mode === 'review') {
			if (editing) {
				const next =
					this.reviewMode.isRecording() ?
						ReviewModeState.On
					:	ReviewModeState.Starting;
				this.reviewMode.transition(state, next, ReviewModeTrigger.User);
				return;
			}
			// Recording starts in onUpdatePermission once the view is editable.
			this.reviewMode.transition(
				state,
				ReviewModeState.Requested,
				ReviewModeTrigger.User,
			);
			this.switchToEditMode();
			return;
		}

		if (isReview || requested)
			this.reviewMode.transition(
				state,
				ReviewModeState.Off,
				ReviewModeTrigger.User,
			);

		if (mode === 'edit') {
			if (editing) return;
			this.switchToEditMode();
			return;
		}

		if (currentPermission !== 'readonly') this.map.setPermission('readonly');
	}

	private switchToEditMode(): void {
		if (typeof this.map._switchToEditMode === 'function')
			this.map._switchToEditMode();
		else this.map.setPermission('edit');
	}

	private _isStrictReadonly(): boolean {
		const isEditMode = this.map.isEditMode ? this.map.isEditMode() : false;
		const userCanWrite = this.map['wopi'] && this.map['wopi'].UserCanWrite;
		return !isEditMode && app.file.permission === 'readonly' && !userCanWrite;
	}

	onUpdatePermission(): void {
		const state = this.reviewMode.state;
		const trigger = ReviewModeTrigger.Permission;
		if (this.map.isEditMode() && this.map.getDocType() === 'text') {
			const recording = this.reviewMode.isRecording();
			if (state === ReviewModeState.Requested) {
				const next = recording ? ReviewModeState.On : ReviewModeState.Starting;
				this.reviewMode.transition(state, next, trigger);
			} else if (state === ReviewModeState.Starting) {
				this.reviewMode.transition(state, state, trigger);
			} else if (state !== ReviewModeState.On && recording) {
				this.reviewMode.transition(state, ReviewModeState.On, trigger);
			}
		} else if (
			state !== ReviewModeState.Off &&
			state !== ReviewModeState.Unknown
		) {
			this.reviewMode.transition(state, ReviewModeState.Off, trigger);
		}
		this.updateReadonlyIndicator();
	}

	onCommandStateChanged(e: any): void {
		if (e.commandName !== '.uno:TrackChanges') return;
		const recording = e.state === 'true';
		const editingText =
			this.map.isEditMode() && this.map.getDocType() === 'text';
		const state = this.reviewMode.state;
		const trigger = ReviewModeTrigger.CoreState;
		switch (state) {
			case ReviewModeState.Unknown:
				this.reviewMode.transition(
					state,
					recording && editingText ? ReviewModeState.On : ReviewModeState.Off,
					trigger,
				);
				break;
			case ReviewModeState.Off:
				if (recording && editingText)
					this.reviewMode.transition(state, ReviewModeState.On, trigger);
				break;
			case ReviewModeState.Starting:
				// A report of recording off while waiting is the state from before the
				// command and is ignored.
				if (recording)
					this.reviewMode.transition(state, ReviewModeState.On, trigger);
				break;
			case ReviewModeState.On:
				if (!recording)
					this.reviewMode.transition(state, ReviewModeState.Off, trigger);
				break;
			case ReviewModeState.Requested:
				// The view is read-only, so the report is picked up once it is editable.
				break;
		}
	}

	private onBack = (event: EventBaseType): void => {
		if (this.map.isEditMode()) {
			this.map.setPermission('readonly');
			event.stopImmediatePropagation();
		}
	};

	onDocumentLoaded(e: { status: boolean }): void {
		if (e.status && !this.documentWasLoaded) this.updateReadonlyIndicator();
		this.documentWasLoaded = e.status;
	}

	updateReadonlyIndicator(): void {
		if (!this.map._docLoaded) return;

		// Safety check for map methods which might be missing in some contexts
		const isEditMode = this.map.isEditMode ? this.map.isEditMode() : false;
		const shouldStartReadOnly =
			this.map._shouldStartReadOnly ? this.map._shouldStartReadOnly() : false;

		let showReadonly = false;
		let showDropdown = false;
		let dropdownText = '';

		if (isEditMode) {
			showDropdown = true;
			dropdownText =
				this.reviewMode.isReviewing() ? _('Reviewing') : _('Editing');
		} else if (app.file.permission === 'edit' && shouldStartReadOnly) {
			showDropdown = true;
			dropdownText = _('Viewing');
		} else if (app.file.permission === 'readonly') {
			const userCanWrite = this.map['wopi'] && this.map['wopi'].UserCanWrite;

			if (userCanWrite) {
				showDropdown = true;
				dropdownText = _('Viewing');
			} else {
				showReadonly = true;
			}
		} else {
			showDropdown = true;
			dropdownText = _('Viewing');
		}

		// Without the mode switch the user still sees which mode the view is in, as a plain
		// label with no menu.
		const showModeLabel = showDropdown && !isModeSwitchingAllowed();
		if (showModeLabel) showDropdown = false;

		if (this.builder && this.viewModeContainer) {
			this.viewModeLabelText.textContent =
				showModeLabel ? dropdownText : _('Read-only');

			// The label is a status, not a control, so it stays out of the keyboard
			// order. The status role names it and announces the mode when it changes,
			// because the status bar hides its own badge for a view that may write.
			if (showModeLabel) {
				this.viewModeLabel.setAttribute('role', 'status');
				this.viewModeLabel.setAttribute(
					'aria-label',
					_('Permission Mode: {0}').replace('{0}', dropdownText),
				);
			} else {
				this.viewModeLabel.removeAttribute('role');
				this.viewModeLabel.removeAttribute('aria-label');
			}

			this.builder.executeAction(this.viewModeContainer, {
				control_id: 'viewModeLabel',
				action_type: showReadonly || showModeLabel ? 'show' : 'hide',
			} as ActionData);

			this.builder.executeAction(this.viewModeContainer, {
				control_id: 'viewModeDropdownButton',
				action_type: showDropdown ? 'show' : 'hide',
			} as ActionData);

			if (showDropdown) {
				this.builder.updateWidget(
					this.viewModeContainer,
					this._getMenuButtonJSON(dropdownText, true),
				);
			}
		}

		this.updateShareButton(showReadonly);
	}

	updateShareButton(showReadonly: boolean = this._isStrictReadonly()): void {
		if (!this.map._docLoaded) return;

		if ((this.map.wopi as any).EnableShare) {
			const isCompact = this.map.uiManager.getCurrentMode() === 'classic';
			if (
				isCompact &&
				this.shareAsContainer &&
				!this.shareAsContainer.querySelector('#shareas')
			)
				this._buildShareButton();

			if (this.builder && this.viewModeContainer) {
				this.notebookbarBuilder.executeAction(this.shareAsContainer, {
					control_id: 'shareas',
					action_type: showReadonly || isCompact ? 'show' : 'hide',
				} as ActionData);
			}
		}
	}
}
