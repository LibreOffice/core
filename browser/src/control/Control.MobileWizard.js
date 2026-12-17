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
 * window.L.Control.MobileWizard - main container can contain few MobileWizardWindows
 */

/* global app $ */
window.L.Control.MobileWizard = window.L.Control.extend({

	initialize: function (options) {
		window.L.setOptions(this, options);
		this.onBack = this.onBack.bind(this);
	},

	onAdd: function (map) {
		this.map = map;

		// for the moment, the mobile-wizard is mobile phone only
		if (!window.mode.phoneView())
			return;

		this.contents = [];
		this.keyboardWasOpen = false;
		this._switchingWizard = false;

		map.on('mobilewizard', this._onMobileWizard, this);
		map.on('closemobilewizard', this._closeWizard, this);
		map.on('showwizardsidebar', this._showWizardSidebar, this);
		// Orientation is a device/window signal, not a map one.
		this._boundOnResize = this._onResize.bind(this);
		window.addEventListener('resize', this._boundOnResize);
		map.on('jsdialogupdate', this.onJSUpdate, this);
		map.on('jsdialogaction', this.onJSAction, this);

		this._setupBackButton();
	},

	onRemove: function() {
		this.map.off('mobilewizard', this._onMobileWizard, this);
		this.map.off('closemobilewizard', this._closeWizard, this);
		this.map.off('showwizardsidebar', this._showWizardSidebar, this);
		this.map.off('back', this.onBack);
		this.map.off('jsdialogupdate', this.onJSUpdate, this);
		this.map.off('jsdialogaction', this.onJSAction, this);
		if (this._boundOnResize)
			window.removeEventListener('resize', this._boundOnResize);
	},

	onBack: function(event) {
		this.goLevelUp() && event.stopImmediatePropagation()
	},

	_setupBackButton: function() {
		this.backButton = document.getElementById('mobile-wizard-back');
		if (this.backButton)
			this.backButton.addEventListener('click', function() { history.back(); });
	},

	_showWizardSidebar: function() {
		this.map.showSidebar = true;
	},

	_closeWizard: function(e) {
		this._switchingWizard = !!(e && e.switching);
		const sidebarRequested = this.map.showSidebar
			|| window.mobileWizard === true || window.pageMobileWizard === true;
		let sidebarClosed = false;
		var items = this.contents.length;
		while (items--) {
			const content = this.contents[0];
			if (content.isSidebar)
				sidebarClosed = true;
			this.removeWindow(content);
			content.notifyPopupDismissed();
		}
		if (sidebarRequested && !sidebarClosed) {
			this.map.sendUnoCommand('.uno:SidebarHide');
			this.map.showSidebar = false;
		}
	},

	_hideWizard: function() {
		$('.jsdialog-overlay').remove();

		// dialog
		if (this.map.dialog.hasDialogInMobilePanelOpened()) {
			// TODO: use jsdialog approach
			this.map.dialog._onDialogClose(window.mobileDialogId, true);
			window.mobileDialogId = undefined;
		}

		if (window.commentWizard === true && app.sectionContainer) {
			app.sectionContainer.getSectionWithName(app.CSections.CommentList.name).removeHighlighters();
		}

		if (!this.contents.length) {
			const mobileWizardEl = document.getElementById('mobile-wizard');
			if (mobileWizardEl) mobileWizardEl.style.display = 'none';
		}

		document.getElementById('mobile-wizard').classList.remove('menuwizard');
		document.getElementById('mobile-wizard').classList.remove('shapeswizard');
		if (!document.getElementById('document-container').classList.contains('landscape')) {
			var pcw = document.getElementById('presentation-controls-wrapper');
			if (pcw)
				pcw.style.display = 'block';
		}

		if (this.map.isEditMode()) {
			const toolbarDown = document.getElementById('toolbar-down');
			if (toolbarDown) toolbarDown.style.display = 'block';
		}

		this.map.showSidebar = false;
		this._isActive = false;
		this._dialogid = '';
		this._currentPath = [];

		window.pageMobileWizard = false;

		if (window.mobileWizard === true)
			window.mobileWizard = false;

		if (window.insertionMobileWizard === true)
			window.insertionMobileWizard = false;

		if (window.commentWizard === true)
			window.commentWizard = false;

		this._updateToolbarItemStateByClose();

		if (!this.contents.length && this.keyboardWasOpen && !this._switchingWizard) {
			this.keyboardWasOpen = false;
			this.map.focus(true);
		} else if (!this.map.hasFocus()) {
			this.map.focus();
		}

		if (this.map.uiManager.sheetsBar)
			this.map.uiManager.sheetsBar.show();
		this.map.uiManager.setMobileFormulaBarVisible(true);
	},

	isOpen: function() {
		const mobileWizardEl = document.getElementById('mobile-wizard');
		return !!mobileWizardEl && getComputedStyle(mobileWizardEl).display !== 'none';
	},

	_updateToolbarItemStateByClose: function() {
		const mobileWizard = document.getElementById('mobile_wizard');
		if (window.mobileWizard === false && mobileWizard && mobileWizard.classList.contains('selected'))
			mobileWizard.classList.remove('selected');

		const insertionMobileWizard = document.getElementById('insertion_mobile_wizard');
		if (window.insertionMobileWizard === false && insertionMobileWizard && insertionMobileWizard.classList.contains('selected'))
			insertionMobileWizard.classList.remove('selected');

		const commentWizard = document.getElementById('comment_wizard');
		if (window.commentWizard === false && commentWizard && commentWizard.classList.contains('selected'))
			commentWizard.classList.remove('selected');
	},

	goLevelDown: function(contentToShow, options) {
		if (this.contents.length)
			this.contents[this.contents.length - 1].goLevelDown(contentToShow, options);
	},

	goLevelUp: function() {
		if (!this.contents.length)
			return false;

		this.contents[this.contents.length - 1].goLevelUp();
		return true;
	},

	_onResize: function() {
		window.L.DomUtil.updateElementsOrientation(['mobile-wizard', 'mobile-wizard-content']);
	},

	selectedTab: function(tabText) {
		var topWindow = this.contents.length ? this.contents[this.contents.length - 1] : null;
		if (topWindow)
			topWindow.selectedTab(tabText);
	},

	_getContentForWindowId: function(id) {
		for (var i in this.contents) {
			if (this.contents[i].id === 'mobile-wizard-content-' + id)
				return this.contents[i];
		}

		return null;
	},

	_onMobileWizard: function(data) {
		var callback = data.callback;
		data = data.data;
		if (data) {
			var existingWindow = this._getContentForWindowId(data.id);
			if (existingWindow) {
				existingWindow._onMobileWizard(data, callback);
			} else if (data.action === 'close' || data.action === 'fadeout') {
				// No window has this id, so the open windows stay as they are.
				return;
			} else {
				var newWindow = window.L.control.mobileWizardWindow(this, 'mobile-wizard-content-' + data.id);
				// a replacing wizard keeps the keyboard state
				if (!this.contents.length && !this._switchingWizard)
					this.keyboardWasOpen = false;
				this._switchingWizard = false;
				for (var i in this.contents)
					this.contents[i].hideWindow();
				this.map.off('back', this.onBack);
				this.map.prepend('back', this.onBack);
				this.contents.push(newWindow);
				this.map.addControl(newWindow);
				newWindow._onMobileWizard(data, callback);
			}
		}
	},

	removeWindow: function(window) {
		var pos = this.contents.indexOf(window);
		if (pos >= 0) {
			var wasPopup = false;
			// popup was closed so go level up in parent
			if (pos > 0 && this.contents[pos].isPopup) {
				wasPopup = true;
			}

			this.map.removeControl(window);
			this.contents.splice(pos, 1);
			// The engine keeps the sidebar deck open until it is told otherwise, and
			// it sends the deck contents only when the deck opens. Closing it here
			// makes the next show of the same deck arrive with its contents.
			if (window.isSidebar)
				this.map.sendUnoCommand('.uno:SidebarHide');
			if (this.contents.length) {
				var parentWindow = this.contents[this.contents.length - 1];
				parentWindow.showWindow();
				if (wasPopup)
					parentWindow.goLevelUp();
			} else {
				this.map.off('back', this.onBack);
			}
			this._hideWizard();
		}
	},

	onJSUpdate: function (e) {
		var data = e.data;

		if (data.jsontype === 'notebookbar')
			return;

		var existingWindow = this._getContentForWindowId(data.id);
		if (existingWindow) {
			existingWindow.onJSUpdate(e);
		}
	},

	onJSAction: function (e) {
		var data = e.data;

		if (data.jsontype === 'notebookbar')
			return;

		var existingWindow = this._getContentForWindowId(data.id);
		if (existingWindow) {
			existingWindow.onJSAction(e);
		}
	},
});

window.L.control.mobileWizard = function (options) {
	return new window.L.Control.MobileWizard(options);
};
