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
 * JSDialog.FormulaBar - implementation of formulabar toolbar
 */

/* global JSDialog _ _UNO UNOKey WindowId app TextSelections */

const EXPAND_FORMULA_BAR_TEXT = _('Expand Formula Bar');
const FUNCTION_WIZARD_TEXT = _('Function Wizard');
class FormulaBar {
	constructor(map) {
		this.map = map;
		this.parentContainer = window.L.DomUtil.get('formulabar');

		this.map.on('formulabar', this.onFormulaBar, this);
		this.map.on('jsdialogupdate', this.onJSUpdate, this);
		this.map.on('jsdialogaction', this.onJSAction, this);
		this.map.on('doclayerinit', this.onDocLayerInit, this);
		this._onUpdatePermission = this.onUpdatePermission.bind(this);
		app.events.on('updatepermission', this._onUpdatePermission);

		this.builder = new window.L.control.jsDialogBuilder(
			{
				mobileWizard: this,
				map: this.map,
				windowId: WindowId.Formulabar,
				cssClass: 'formulabar jsdialog',
				callback: this.callback.bind(this),
				suffix: 'formulabar',
			});

		this.createFormulabar('');
	}

	onRemove() {
		this.map.off('formulabar', this.onFormulaBar, this);
		this.map.off('jsdialogupdate', this.onJSUpdate, this);
		this.map.off('jsdialogaction', this.onJSAction, this);
		this.map.off('doclayerinit', this.onDocLayerInit, this);
		app.events.off('updatepermission', this._onUpdatePermission);
	}

	onDocLayerInit() {
		var docType = this.map.getDocType();
		if (docType == 'spreadsheet') {
			this.showFormulabar();
			this._updateEditButtons();
		}
	}

	onUpdatePermission() {
		if (this.map.getDocType() == 'spreadsheet')
			this._updateEditButtons();
	}

	_updateEditButtons() {
		var enabled = this.map.isEditMode();
		for (var btn of ['functiondialog', 'AutoSumMenu', 'startformula'])
			this._setButtonEnabled(btn, enabled);
		var inputField = this.getInputField();
		if (inputField)
			inputField.setReadOnly(!enabled);
	}

	_setButtonEnabled(action, enabled) {
		this.onJSAction({
			data: {
				jsontype: 'formulabar',
				id: this.builder.windowId,
				data: {
					'control_id': action,
					'action_type': enabled ? 'enable' : 'disable'
				}
			}
		});
	}

	createFormulabar(text) {
		if (!window.mode.phoneView()) {
			this.data = [
				{
					id: 'formulabar-buttons-toolbox',
					type: 'toolbox',
					children: [
						{
							id: 'functiondialog',
							type: 'toolitem',
							text: FUNCTION_WIZARD_TEXT,
							command: '.uno:FunctionDialog',
							readOnlyDisabled: true,
							accessibility: { focusBack: true, combination: 'ZF' }
						},
						{
							id: 'AutoSumMenu:AutoSumMenu',
							type: 'menubutton',
							class: 'AutoSumMenu',
							noLabel: true,
							text: _('Select Function'),
							command: '.uno:AutoSumMenu',
							readOnlyDisabled: true,
							accessibility: { focusBack: true, combination: 'AS' }
						},
						{
							id: 'startformula',
							type: 'customtoolitem',
							text: _('Formula'),
						},
						{
							// on mobile we show other buttons on the top bar
							id: 'acceptformula',
							type: 'customtoolitem',
							text: _('Accept'),
							visible: false
						},
						{
							id: 'cancelformula',
							type: 'customtoolitem',
							text: _UNO('.uno:Cancel', 'spreadsheet'),
							visible: false
						}
					]
				},
				{
					id: 'formulabar-toolbox',
					type: 'toolbox',
					children: [
						{
							id: 'sc_input_window',
							type: 'formulabaredit',
							text: text ? text : ''
						},
						{
							id: 'expand',
							type: 'pushbutton',
							text: EXPAND_FORMULA_BAR_TEXT,
							symbol: 'SPIN_DOWN',
						}]
				}];
		} else {
			this.data = [
				{
					id: 'formulabar-toolbox',
					type: 'toolbox',
					children: [
						{
							id: 'functiondialog',
							type: 'toolitem',
							text: FUNCTION_WIZARD_TEXT,
							command: '.uno:FunctionDialog',
							readOnlyDisabled: true
						}, {
							id: 'sc_input_window',
							type: 'formulabaredit',
							text: text ? text : ''
						},
						{
							id: 'expand',
							type: 'pushbutton',
							text: EXPAND_FORMULA_BAR_TEXT,
							symbol: 'SPIN_DOWN',
						}]
				}];
		}

		this.parentContainer.replaceChildren();
		this.builder.build(this.parentContainer, this.data);
	}

	getFormulaItems() {
		return this.data;
	}

	toggleMultiLine(input) {
		if (window.L.DomUtil.hasClass(input, 'expanded')) {
			window.L.DomUtil.removeClass(input, 'expanded');
			window.L.DomUtil.removeClass(this.parentContainer, 'expanded');
			this.onJSUpdate({
				data: {
					jsontype: 'formulabar',
					id: this.builder.windowId,
					'control_id': 'expand',
					control: {
						id: 'expand',
						type: 'pushbutton',
						text: EXPAND_FORMULA_BAR_TEXT,
						symbol: 'SPIN_DOWN'
					}
				}
			});
		} else {
			window.L.DomUtil.addClass(input, 'expanded');
			window.L.DomUtil.addClass(this.parentContainer, 'expanded');
			this.onJSUpdate({
				data: {
					jsontype: 'formulabar',
					id: this.builder.windowId,
					'control_id': 'expand',
					control: {
						id: 'expand',
						type: 'pushbutton',
						text: _('Collapse Formula Bar'),
						symbol: 'SPIN_UP'
					}
				}
			});
		}
	}

	callback(objectType, eventType, object, data, builder) {
		if (object.id === 'expand') {
			var input = this.getInputField();
			if (input)
				this.toggleMultiLine(input);
			return;
		}

		// in the core we have DrawingArea not TextView
		if (object.id.indexOf('sc_input_window') === 0) {
			const map = builder.map;
			objectType = 'drawingarea';

			if (eventType === 'keypress' && data === UNOKey.RETURN || data === UNOKey.ESCAPE)
				map.focus();
			else if (eventType === 'grab_focus') {
				if (!map.isEditMode())
					return;
				this.focusField();
				map.onFormulaBarFocus();
			}

			map.userList.followUser(map._docLayer._getViewId(), false);
		}

		return builder._defaultCallbackHandler(objectType, eventType, object, data, builder);
	}

	focusField() {
		window.L.DomUtil.addClass(this.getInputField(), 'focused');
		this.refreshSelectionHandles();
	}

	// The handles show in the formula bar while it has the focus, and in the cell otherwise.
	refreshSelectionHandles() {
		const input = this.getInputField();
		if (input) input.refreshSelectionHandles();
		TextSelections.refreshHandles();
	}

	// Selects the span "start;end;startPara;endPara" of the formula text.
	selectText(selection) {
		this.callback('edit', 'textselection', { id: 'sc_input_window' }, selection, this.builder);
	}

	blurField() {
		window.L.DomUtil.removeClass(this.getInputField(), 'focused');
		this.refreshSelectionHandles();
	}

	// Move keyboard focus into the formula bar, the same way a click on it
	// does. Returns false when it cannot take focus, either because there is
	// no field yet or the view is not editing.
	focus() {
		if (!this.map.isEditMode())
			return false;
		var input = this.getInputField();
		if (!input)
			return false;
		this.map.setWinId(0);
		this.map._textInput._emptyArea();
		this.map._textInput.focus(true);
		this.focusField();
		this.map.onFormulaBarFocus();
		return true;
	}

	enable() {
		var input = this.getInputField();
		if (!input)
			return;

		input.enable();
	}

	disable() {
		var input = this.getInputField();
		if (!input)
			return;

		input.disable();
	}

	hasFocus() {
		var input = this.getInputField();
		if (!input)
			return false;
		return window.L.DomUtil.hasClass(input, 'focused');
	}

	setReferenceMarks(marks) {
		const input = this.getInputField();
		if (input && input.setReferenceMarks) input.setReferenceMarks(marks);
	}

	isInEditMode() {
		var acceptButton = this.parentContainer.querySelector('#acceptformula');
		if (acceptButton)
			return !acceptButton.classList.contains('hidden');
		return false;
	}

	showFormulabar() {
		if (this.parentContainer)
			this.parentContainer.style.setProperty('display', 'table-cell');
	}

	show(action) {
		this.showButton(action, true);
	}

	hide(action) {
		this.showButton(action, false);
	}

	showButton(action, show) {
		this.onJSAction(
			{
				data: {
					jsontype: 'formulabar',
					id: this.builder.windowId,
					data: {
						'control_id': action,
						'action_type': show ? 'show' : 'hide'
					}
				}
			});
	}

	getControl(controlId) {
		if (!this.parentContainer)
			return;

		var control = this.parentContainer.querySelector('[id=\'' + controlId + '\']');
		if (!control)
			window.app.console.warn('formulabar update: not found control with id: "' + controlId + '"');

		return control;
	}

	getInputField() {
		return this.getControl('sc_input_window');
	}

	onFormulaBar(e) {
		var data = e.data;
		if (data.jsontype !== 'formulabar')
			return;

		console.warn('formulabar: old style formulabar full update - to fix in core');
		return;
	}

	onJSUpdate (e) {
		var data = e.data;
		if (data.jsontype !== 'formulabar')
			return;

		var control = this.getControl(data.control.id);
		if (!control)
			return;

		var parent = control.parentNode;
		if (!parent)
			return;

		control.style.visibility = 'hidden';
		var temporaryParent = window.L.DomUtil.create('div');
		this.builder.build(temporaryParent, [data.control], false);
		parent.insertBefore(temporaryParent.firstChild, control.nextSibling);
		window.L.DomUtil.remove(control);
	}

	onJSAction (e) {
		var data = e.data;

		if (data.jsontype !== 'formulabar')
			return;

		if (!this.builder)
			return;

		this.builder.setWindowId(data.id);

		var innerData = data ? data.data : null;

		if (this.parentContainer.firstChild) {
			var messageForInputField = innerData && innerData.control_id === 'sc_input_window';
			var isSetTextMessage = innerData && innerData.action_type === 'setText';
			var isGrabFocusMessage = innerData && innerData.action_type === 'grab_focus';

			if (messageForInputField && isGrabFocusMessage) {
				this.focusField();
				return;
			}

			if (messageForInputField && isSetTextMessage) {
				var customEditArea = this.getInputField();
				if (customEditArea) {
					var selection = innerData.selection.split(';');
					customEditArea.setText(innerData.text, selection);
				}
				return;
			}

			this.builder.executeAction(this.parentContainer, innerData);
		} else if (innerData) {
			this.createFormulabar(innerData.text);
		}
	}
}

JSDialog.FormulaBar = function (map) {
	return new FormulaBar(map);
};
