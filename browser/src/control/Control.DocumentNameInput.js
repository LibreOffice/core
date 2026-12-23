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
 * window.L.Control.DocumentNameInput
 */

/* global $ _ */
window.L.Control.DocumentNameInput = window.L.Control.extend({
	onAdd: function (map) {
		this.map = map;
		if (window.mode.phoneView())
			this.progressBar = document.getElementById('mobile-progress-bar');
		else
			this.progressBar = document.getElementById(
				'document-name-input-progress-bar',
			);

		this.nameInput = document.getElementById('document-name-input');
		this.loadingBar = document.getElementById(
			'document-name-input-loading-bar',
		);
		this.titlebar = document.getElementById('document-titlebar');

		this._onKeyPress = this.onDocumentNameKeyPress.bind(this);
		this._onFocus = this.onDocumentNameFocus.bind(this);
		this._onBlur = this.documentNameCancel.bind(this, true);

		var label = document.querySelector('label[for="document-name-input"]');
		if (label) label.textContent = _('Document name');

		map.on('doclayerinit', this.onDocLayerInit, this);
		map.on('wopiprops', this.onWopiProps, this);
		map.on('documentready loadgivenup', this._onLoadEnded, this);
		map.on('error warn', this._onLoadProblem, this);
	},

	// A document name is a single name. A host is free to take the name it is
	// given literally, so a name with a slash in it creates the folders it names
	// and puts the document in the last of them. The server refuses such a name
	// as well. Answering here puts the message next to the name field.
	_invalidNameMessage: function(value) {
		if (value.indexOf('/') !== -1 || value.indexOf('\\') !== -1)
			return _('A document name cannot contain a slash or a backslash.');

		if (value === '.' || value === '..')
			return _('Please enter a valid document name.');

		return null;
	},

	// True when the host offers RenameFile and lets this user use it.
	_canRenameFile: function () {
		return this.map['wopi'].UserCanRename && this.map['wopi'].SupportsRename;
	},

	// The extension of a name, or null when the name has none. A name that starts with its only
	// dot has no extension.
	_extensionOf: function (name) {
		const dot = name.lastIndexOf('.');
		return dot > 0 ? name.substr(dot + 1) : null;
	},

	// A name with a new extension asks for a new file format, which is saved as a new file with
	// PutRelativeFile. When the host does not allow PutRelativeFile, this returns the message that
	// tells the user why the name cannot be used. Otherwise it returns null.
	_formatChangeMessage: function (value) {
		const extension = this._extensionOf(value);
		if (
			!this.map['wopi'].UserCanNotWriteRelative ||
			extension === null ||
			extension === this._extensionOf(this.map['wopi'].BaseFileName)
		)
			return null;

		return _(
			'This document cannot be saved in another file format, so the extension of its name cannot change.',
		);
	},

	documentNameConfirm: function(value) {
		if (value !== null && value != '' && value != this.map['wopi'].BaseFileName) {
			var invalidName = this._invalidNameMessage(value);
			if (invalidName) {
				// The modal takes the focus, so the name field goes back to the
				// name the document still has.
				this.map.uiManager.showInfoModal(
					'invalid-document-name',
					_('Invalid document name'),
					invalidName,
					'',
					_('OK'));
				return;
			}

			const formatChange = this._formatChangeMessage(value);
			if (formatChange) {
				this.map.uiManager.showInfoModal(
					'document-format-change',
					_('Cannot change the file format'),
					formatChange,
					'',
					_('OK'),
				);
				return;
			}

			this._renaming = true;
			if (this._canRenameFile()) {
				if (value.lastIndexOf('.') > 0) {
					var fname = this.map['wopi'].BaseFileName;
					var ext = fname.substr(fname.lastIndexOf('.') + 1, fname.length);
					// check format conversion
					if (ext != value.substr(value.lastIndexOf('.') + 1, value.length)) {
						this.map.saveAs(value);
					} else {
						// same extension, just rename the file
						// file name must be without the extension for rename
						value = value.substr(0, value.lastIndexOf('.'));
						this.map.renameFile(value);
					}
				} else {
					// when user doesn't specify any extension
					this.map.renameFile(value);
				}
			} else {
				// saveAs for rename
				this.map.saveAs(value);
			}
		}
		this.map._onGotFocus();
	},

	documentNameCancel: function (blur) {
		if (this._renaming) return;

		this.nameInput.value = this.map['wopi'].BreadcrumbDocName;
		if (blur !== true) {
			this.map._onGotFocus();
		}
	},

	// The name can be changed with RenameFile, or, when the host does not offer that, by
	// saving the document under the new name with PutRelativeFile.
	_canEditDocumentName: function () {
		return (
			(this._canRenameFile() || !this.map['wopi'].UserCanNotWriteRelative) &&
			!this.map.isReadOnlyMode()
		);
	},

	// Put the name field back to the state the current permissions allow, after a
	// progress bar or a loading animation took it over. It stays disabled while the
	// loading bar shows.
	restoreDocumentNameInput: function () {
		if (!this._isLoadingBarShown() && this._canEditDocumentName())
			this.enableDocumentNameInput();
		else this.disableDocumentNameInput();
	},

	disableDocumentNameInput: function () {
		this.nameInput.disabled = true;
		this.nameInput.classList.remove('editable');
		this.nameInput.removeEventListener('keypress', this._onKeyPress);
	},

	enableDocumentNameInput: function () {
		this.nameInput.disabled = false;
		this.nameInput.classList.add('editable');
		// addEventListener ignores a listener that is already registered,
		// so repeated enables do not stack handlers.
		this.nameInput.addEventListener('keypress', this._onKeyPress);
		this.nameInput.addEventListener('focus', this._onFocus);
		this.nameInput.addEventListener('blur', this._onBlur);
	},

	onDocumentNameKeyPress: function (e) {
		if (e.keyCode === 13) {
			// Enter key
			this.documentNameConfirm(this.nameInput.value);
		} else if (e.keyCode === 27) {
			// Escape key
			this.documentNameCancel();
		}
	},

	onDocumentNameFocus: function () {
		// hide the caret in the main document
		delete this._renaming;
		this.map._onLostFocus();
		var name = this.map['wopi'].BaseFileName;
		var extn = name.lastIndexOf('.');
		if (extn < 0) extn = name.length;
		this.nameInput.value = name;
		this.nameInput.setSelectionRange(0, extn);
	},

	onDocLayerInit: function () {
		var el = this.nameInput;

		// WOPISrc's path segment is an opaque file identifier on a real WOPI
		// host, not a folder path, so showing it as a "Path" tooltip would just
		// display technical noise to the user; only the filename is meaningful.
		el.title = this.map['wopi'].BaseFileName;

		// FIXME: Android app would display a temporary filename, not the actual filename
		if (window.ThisIsTheAndroidApp) {
			el.style.display = 'none';
		} else {
			el.style.display = '';
		}

		if (window.ThisIsAnApp) {
			// We can now set the document name in the menu bar
			el.disabled = false;
			el.classList.remove('editable');
			el.addEventListener('focus', function () {
				this.blur();
			});
			// Call decodeURIComponent twice: Reverse both our encoding and the encoding of
			// the name in the file system.
			el.value = window.ThisIsTheEmscriptenApp
				? this.map['wopi'].BaseFileName
				: decodeURIComponent(
						decodeURIComponent(this.map.options.doc.replace(/.*\//, '')),
					);
			// To conveniently see the initial visualViewport scale and size, un-comment the following line.
			// + ' (' + window.visualViewport.scale + '*' + window.visualViewport.width + 'x' + window.visualViewport.height + ')'
			// TODO: Yes, it would be better to see it change as you rotate the device or invoke Split View.
		}

		if (this.map.isReadOnlyMode()) {
			this.disableDocumentNameInput();
		}
	},

	onWopiProps: function (e) {
		if (e.BaseFileName !== null && e.BaseFileName !== undefined) {
			// set the document name into the name field
			var input = this.nameInput;
			input.value =
				e.BreadcrumbDocName !== undefined
					? e.BreadcrumbDocName
					: e.BaseFileName;
			input.setAttribute('data-cooltip', input.value);
			window.L.control.attachTooltipEventListener(input, this.map);
		}

		this.restoreDocumentNameInput();
	},

	showProgressBar: function () {
		this.disableDocumentNameInput();
		this.progressBar.style.display = 'block';
	},

	hideProgressBar: function () {
		this.restoreDocumentNameInput();
		this.progressBar.style.display = 'none';
	},

	setProgressBarValue: function (value) {
		this.progressBar.value = value;
	},

	showLoadingAnimation: function () {
		this.disableDocumentNameInput();
		this.loadingBar.style.display = 'block';
	},

	hideLoadingAnimation: function () {
		this.loadingBar.style.display = 'none';
		this.restoreDocumentNameInput();
	},

	_isLoadingBarShown: function () {
		return this.loadingBar.style.display === 'block';
	},

	// A rename ends with the renamed document loaded again, or with the load given up.
	_onLoadEnded: function () {
		if (this._isLoadingBarShown()) this.hideLoadingAnimation();
	},

	// A problem reported while the renamed document loads can be the end of that load, so the
	// loading bar stops and leaves the message to tell the user what happened. The warning about
	// opening an external link says nothing about the load, and a document that is still
	// unloading is asked for again.
	_onLoadProblem: function (e) {
		const loadGoesOn =
			e.cmd === 'openlink' ||
			(e.cmd === 'load' && e.kind && e.kind.startsWith('docunloading'));
		if (!loadGoesOn && this._isLoadingBarShown()) this.hideLoadingAnimation();
	},

	_getMaxAvailableWidth: function () {
		var x =
			this.titlebar.offsetLeft +
			$('.document-title').prop('offsetLeft') +
			this.nameInput.offsetLeft;
		var containerWidth = parseInt($('.main-nav').css('width'));
		var maxWidth = Math.max(containerWidth - x - 30, 0);
		maxWidth = Math.max(maxWidth, 300); // input field at least 300px
		return maxWidth;
	},
});

window.L.control.documentNameInput = function () {
	return new window.L.Control.DocumentNameInput();
};
