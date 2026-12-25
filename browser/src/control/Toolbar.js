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

/*
 * Toolbar handler
 */

/* global app $ window DocUtil GraphicSelection _ Interaction ClassicCreateContext ClassicLineCreateContext ClassicConnectorCreateContext ClassicPathCreateContext ClassicFormControlCreateContext PageGridSettings */

window.L.Map.include({

	// a mapping of uno commands to more readable toolbar items
	unoToolbarCommands: [
		'.uno:StyleApply',
		'.uno:CharFontName'
	],

	_modalDialogOptions: {
		overlayClose:true,
		opacity: 80,
		overlayCss: {
			backgroundColor : '#000'
		},
		containerCss: {
			overflow : 'hidden',
			backgroundColor : '#fff',
			padding : '20px',
			border : '2px solid #000'
		}
	},

	_getCurrentFontName: function() {
		return this['stateChangeHandler'].getItemValue('.uno:CharFontName');
	},

	// The server font list holds the fonts that are available. Text in any other font is drawn
	// with a substitute, so the font name boxes show that font with a warning background.
	_updateMissingFontMark: function(fontName) {
		const fonts = this.getToolbarCommandValues('.uno:CharFontName');
		const isMissing = !!fontName && typeof fonts === 'object' &&
			!Object.prototype.hasOwnProperty.call(fonts, fontName);
		document.body.classList.toggle('current-font-missing', isMissing);
		document.querySelectorAll('.ui-combobox#fontnamecombobox')
			.forEach((box) => this.markFontNameBox(box));
	},

	// While the current font is missing, a font name box also says so in its tooltip and in the
	// accessible description of its input, as the engine font name box does. The warning
	// background comes from the body class instead, so a new box shows it on its first paint.
	markFontNameBox: function(box) {
		const input = box.querySelector('.ui-combobox-content');
		if (!input)
			return;

		if (box._availableFontTooltip === undefined) {
			box._availableFontTooltip = box.dataset.cooltip || '';
			if (!box._availableFontTooltip)
				window.L.control.attachTooltipEventListener(box, this);
		}

		if (document.body.classList.contains('current-font-missing')) {
			const warning = _('The current font is not available and will be substituted.');
			box.setAttribute('data-cooltip', warning);
			input.setAttribute('aria-description', warning);
		} else {
			box.setAttribute('data-cooltip', box._availableFontTooltip);
			input.removeAttribute('aria-description');
		}
	},

	createFontSelector: function(containerId) {
		var that = this;
		var container = document.getElementById(containerId);
		if (!container)
			return;

		var populateEntries = function() {
			var commandValues = that.getToolbarCommandValues('.uno:CharFontName');
			if (typeof commandValues === 'object' && container.updateEntries) {
				var fontNames = Object.keys(commandValues);
				container.updateEntries(fontNames);
			}
			var currentFont = that._getCurrentFontName();
			if (currentFont && container.onSetText)
				container.onSetText(currentFont);
		};

		populateEntries();

		var onCommandStateChanged = function(e) {
			if (e.commandName !== '.uno:CharFontName')
				return;

			if (container.onSetText)
				container.onSetText(e.state);
			this['stateChangeHandler'].setItemValue('.uno:CharFontName', e.state);
		};

		var onFontListChanged = function(e) {
			if (e.commandName === '.uno:CharFontName')
				populateEntries();
		};

		this.off('commandstatechanged', onCommandStateChanged);
		this.on('commandstatechanged', onCommandStateChanged);
		this.off('updatetoolbarcommandvalues', onFontListChanged);
		this.on('updatetoolbarcommandvalues', onFontListChanged);
	},

	createFontSizeSelector: function(containerId) {
		var container = document.getElementById(containerId);
		if (!container)
			return;

		var onCommandStateChanged = function(e) {
			if (e.commandName !== '.uno:FontHeight')
				return;

			var state = e.state;
			if (state === '0')
				state = '';

			if (container.onSetText)
				container.onSetText(state);
			this['stateChangeHandler'].setItemValue('.uno:FontHeight', state);
		};

		this.off('commandstatechanged', onCommandStateChanged);
		this.on('commandstatechanged', onCommandStateChanged);

		// Initialize with current state value if available
		var currentState = this['stateChangeHandler'].getItemValue('.uno:FontHeight');
		if (currentState) {
			onCommandStateChanged.call(this, {commandName: '.uno:FontHeight', state: currentState});
		}
	},

	applyFont: function (fontName) {
		if (!fontName)
			return;
		if (this.isEditMode()) {
			var msg = 'uno .uno:CharFontName {' +
				'"CharFontName.FamilyName": ' +
					'{"type": "string", "value": "' + fontName + '"}}';
			app.socket.sendMessage(msg);
		}
	},

	applyFontSize: function (fontSize) {
		if (this.isEditMode()) {
			var msg = 'uno .uno:FontHeight {' +
				'"FontHeight.Height": ' +
				'{"type": "float", "value": "' + fontSize + '"}}';
			app.socket.sendMessage(msg);
		}
	},

	getToolbarCommandValues: function (command) {
		if (this._docLayer) {
			return this._docLayer._toolbarCommandValues[command];
		}

		return undefined;
	},

	downloadAs: function (name, format, options, id) {
		if (this._fatal) {
			return;
		}

		id = id || 'export'; // not any special download, simple export

		if ((id === 'print' && this['wopi'].DisablePrint) ||
			(id === 'export' && this['wopi'].DisableExport)) {
			this.hideBusy();
			return;
		}

		if (format === undefined || format === null) {
			format = '';
		}
		if (options === undefined || options === null) {
			options = '';
		}

		// printing: don't export form fields, irrelevant, and can be buggy
		// comments are irrelevant, too
		if (id === 'print' && format === 'pdf' && options === '')
			options = '{\"ExportFormFields\":{\"type\":\"boolean\",\"value\":\"false\"},' +
						'\"ExportNotes\":{\"type\":\"boolean\",\"value\":\"false\"}}';

		// download: don't export comments into PDF by default
		if (id == 'export' && format === 'pdf' && options === '')
			options = '{\"ExportNotes\":{\"type\":\"boolean\",\"value\":\"false\"}}';

		if (!window.ThisIsAnApp)
			this.showBusy(_('Downloading...'), false);

		app.socket.sendMessage('downloadas ' +
			'name=' + encodeURIComponent(name) + ' ' +
			'id=' + id + ' ' +
			'format=' + format + ' ' +
			'options=' + options);
	},

	print: function (options) {
		if (window.ThisIsTheAndroidApp || window.ThisIsTheQtApp) {
			// The PDF export options follow the command, for example to print only one sheet.
			window.postMobileMessage(options ? 'PRINT options=' + options : 'PRINT');
		} else if (window.ThisIsTheiOSApp || window.ThisIsTheMacOSApp || window.ThisIsTheWindowsApp) {
			// These apps match the message exactly, so they get no options yet.
			window.postMobileMessage('PRINT');
		} else {
			this.showBusy(_('Downloading...'), false);
			this.downloadAs('print.pdf', 'pdf', options, 'print');
		}
	},

	saveAs: function (url, format, options) {
		if (url === undefined || url == null) {
			return;
		}
		if (format === undefined || format === null) {
			format = '';
		}
		if (options === undefined || options === null) {
			options = '';
		}

		this.showBusy(_('Saving...'), false);
		app.socket.sendMessage('saveas ' +
			'url=wopi:' + encodeURIComponent(url) + ' ' +
			'format=' + format + ' ' +
			'options=' + options);
	},

	exportAs: function (url) {
		if (url === undefined || url == null) {
			return;
		}

		app.socket.sendMessage('exportas url=wopi:' + encodeURIComponent(url));
	},

	renameFile: function (filename) {
		if (!filename) {
			return;
		}
		this.showBusy(_('Renaming...'), false);
		app.socket.sendMessage('renamefile filename=' + encodeURIComponent(filename));
	},

	applyStyle: function (style, familyName) {
		if (!style || !familyName) {
			this.fire('error', {cmd: 'setStyle', kind: 'incorrectparam'});
			return;
		}
		if (this.isEditMode()) {
			var msg = 'uno .uno:StyleApply {' +
					'"Style":{"type":"string", "value": "' + style + '"},' +
					'"FamilyName":{"type":"string", "value":"' + familyName + '"}' +
					'}';
			app.socket.sendMessage(msg);
		}
	},

	applyLayout: function (layout) {
		if (!layout) {
			this.fire('error', {cmd: 'setLayout', kind: 'incorrectparam'});
			return;
		}
		if (this.isEditMode()) {
			var msg = 'uno .uno:AssignLayout {' +
					'"WhatPage":{"type":"unsigned short", "value": "' + this.getCurrentPartNumber() + '"},' +
					'"WhatLayout":{"type":"unsigned short", "value": "' + layout + '"}' +
					'}';
			app.socket.sendMessage(msg);
		}
	},

	save: function(dontTerminateEdit, dontSaveIfUnmodified, extendedData) {
		if (this._isDraft) {
			this._saveDraft();
			return;
		}

		this.fire('updatemodificationindicator', { status: 'SAVING' });

		// Every save sent from here was asked for by the user or the integration. A save
		// the server starts on its own does not pass through this function.
		if (this.saveState) {
			this.saveState.markUserSave();
			this.saveState.showSavingStatus();
		}

		// Let the native host know a save round-trip has started so
		// it can defer a close-clicked-mid-save until the round-trip
		// finishes (rather than prompting about "unsaved changes"
		// for a save that is already in flight).  CODA-only (any
		// CODA variant's native bridge): the bridge's SAVESTARTED
		// handler sets a save-in-flight flag that the window's close
		// handler watches.  COWASM tracks save-in-flight purely in JS
		// (the _switchToServerAfterSave flag), and its WASM kit's
		// ClientSession would reject the unknown command with
		// "error: cmd=SAVESTARTED kind=unknown" which surfaces as a
		// stray "server encountered..." dialog.
		if (window.bridge) {
			window.postMobileMessage('SAVESTARTED');
		}

		var msg = 'save' +
					' dontTerminateEdit=' + (dontTerminateEdit ? 1 : 0) +
					' dontSaveIfUnmodified=' + (dontSaveIfUnmodified ? 1 : 0);

		if (extendedData !== undefined) {
			msg += ' extendedData=' + extendedData;
		}

		app.socket.sendMessage(msg);
	},

	sendUnoCommand: function (command, json, force) {
		const signingCommands = [
			'.uno:Signature',
			'.uno:MacroSignature',
			'.uno:SignSignatureLine',
		];
		const isSigning = signingCommands.includes(command.split('?')[0]);
		// The engine refuses to sign a remote document with the user's certificates.
		if (isSigning && window.collab.isLocalEdit()) {
			const message = _('Document signing is disabled for remote documents.');
			this.uiManager.showSnackbar(message, _('OK'), () => {});
			return;
		}

		// in a view that draws from objects the grid is a setting of the user, not of the engine
		if (PageGridSettings.toggle(command))
			return;

		// the pressed button of a mode that is on finishes the mode
		if ((!json || Object.keys(json).length === 0) && ClassicCreateContext.finishedBy(command))
			return;

		// a command ends a mode one was put into, as creating a shape by a drag
		Interaction.leaveMode();

		// in a view that draws from objects a line, a connector, a polygon or, in design mode, a
		// form control chosen anywhere is drawn where it goes; the command that brings its points
		// or its rectangle goes out as it is
		var line = command.startsWith('.uno:') ? command.substring('.uno:'.length) : '';
		if ((!json || Object.keys(json).length === 0) &&
			(ClassicLineCreateContext.makes(line) || ClassicConnectorCreateContext.makes(line) ||
				ClassicPathCreateContext.makes(line) || ClassicFormControlCreateContext.makes(line)) &&
			ClassicCreateContext.canCreate(line)) {
			ClassicCreateContext.start(line);
			return;
		}

		// A localized Save shortcut sends the command without passing save().
		if (command === '.uno:Save' && this._isDraft) {
			this._saveDraft();
			return;
		}

		if (command.indexOf('.uno:') < 0 && command.indexOf('vnd.sun.star.script') < 0)
			console.error('Trying to send uno command without prefix: "' + command + '"');

		if ((command.startsWith('.uno:Sidebar') && !command.startsWith('.uno:SidebarShow')) ||
			command.startsWith('.uno:CustomAnimation') || command.startsWith('.uno:ModifyPage') ||
			command.startsWith('.uno:MasterSlidesPanel') || command.startsWith('.uno:SidebarDeck')) {

			// sidebar control is present only in desktop/tablet case
			if (this.sidebar) {
				this.sidebar.noteDeckRequestOrigin(command);

				if (this.sidebar.isVisible()) {
					this.sidebar.setupTargetDeck(command);
				} else {
					// we don't know which deck was active last, show first then switch if needed
					this.sidebar.noteShowRequest();
					app.socket.sendMessage('uno .uno:SidebarShow');

					this.sidebar.setupTargetDeck(command);
					return;
				}
			}
		}

		var isAllowedInReadOnly = false;
		var allowedCommands = ['.uno:Save', '.uno:SaveAs', '.uno:WordCountDialog',
			'.uno:Signature', '.uno:PrepareSignature', '.uno:DownloadSignature', '.uno:InsertSignatureLine',
			'.uno:SetDocumentProperties', '.uno:JumpToNextTable', '.uno:JumpToPrevTable',
			'.uno:ShowResolvedAnnotations', '.uno:Open', '.uno:CloseWin', '.uno:Quit', '.uno:NextDocumentTab', '.uno:PreviousDocumentTab', '.uno:RecentlyUsedDocumentTab',
			'.uno:ToolbarMode?Mode:string=notebookbar_online.ui', '.uno:ToolbarMode?Mode:string=Default',
			'.uno:ExportToEPUB', '.uno:ExportToPDF', '.uno:ExportDirectToPDF', '.uno:MoveKeepInsertMode', '.uno:ShowRuler',
			'.uno:Navigator', '.uno:Navigator?Navigator:bool=true', '.uno:Navigator?Navigator:bool=false',
			'.uno:GotoPage', '.uno:GotoComment',
			// Selecting does not change the document, so a viewer may use it.
			// Copy goes through the clipboard path and never reaches here.
			'.uno:SelectAll'];
		if (app.isCommentEditingAllowed()) {
			allowedCommands.push('.uno:InsertAnnotation','.uno:DeleteCommentThread', '.uno:DeleteAnnotation', '.uno:DeleteNote',
				'.uno:DeleteComment', '.uno:ReplyComment', '.uno:ReplyToAnnotation', '.uno:PromoteComment', '.uno:ResolveComment',
				'.uno:ResolveCommentThread', '.uno:ResolveComment', '.uno:EditAnnotation', '.uno:ExportToEPUB', '.uno:ExportToPDF',
				'.uno:ExportDirectToPDF', '.uno:InsertThreadedComment');

			if (GraphicSelection.isBeingSigned())
			{
				// If the just added signature line shape is selected, allow
				// moving/resizing it.
				allowedCommands.push('.uno:TransformDialog', '.uno:MoveShapeHandle');
			}
		}
		if (app.isRedlineManagementAllowed()) {
			allowedCommands.push('.uno:ShowTrackedChanges', '.uno:AcceptTrackedChanges', '.uno:AcceptTrackedChange', '.uno:RejectTrackedChange',
				'.uno:AcceptAllTrackedChanges', '.uno:RejectAllTrackedChanges', '.uno:AcceptTrackedChangeToNext', '.uno:RejectTrackedChangeToNext',
				'.uno:CommentChangeTracking', '.uno:PreviousTrackedChange', '.uno:NextTrackedChange');
		}

		for (var i in allowedCommands) {
			if (allowedCommands[i] === command) {
				isAllowedInReadOnly = true;
				break;
			}
		}

		var map = this;

		// Where the client draws the selection itself, cropping is its own switch and the
		// engine is not sent into a mode for it.
		if (command === '.uno:Crop' && GraphicSelection.takesTheCropSwitch()) {
			GraphicSelection.toggleCropping();
			return;
		}

		if (command.startsWith('.uno:SpellOnline')) {
			var val = map['stateChangeHandler'].getItemValue('.uno:SpellOnline');

			// proceed if the toggle button is pressed
			if (val && (json === undefined || json === null)) {
				 // because it is toggle, state has to be the opposite
				var state = !(val === 'true');
				// Kept per document type, so turning it on in Writer leaves Calc alone
				var docType = map.getDocType();
				if (docType)
					window.prefs.set(docType + '.spellOnline', state);
			}
		}

		if (this.uiManager.isUIBlocked())
			return;
		if ((this.dialog.hasOpenedDialog() || (this.jsdialog && this.jsdialog.hasBlockingDialogOpened()))
			&& !command.startsWith('.uno:ToolbarMode') && !force) {
			console.debug('Cannot execute: ' + command + ' when dialog is opened.');
			this.dialog.blinkOpenDialog();
		} else if (this.isEditMode() || isAllowedInReadOnly) {
			// A view that draws from the objects enters and leaves groups itself.
			if (!GraphicSelection.takesTheCommand(command)) {
				app.socket.sendMessage('uno ' + command + (json ? ' ' + JSON.stringify(json) : ''));
				if (command === '.uno:EnterGroup')
					GraphicSelection.takeTheFirstOfTheGroup();
			}
			// user interaction turns off the following of other users
			if (map.userList && map._docLayer && map._docLayer._viewId)
				map.userList.followUser(map._docLayer._viewId, /* do instant scroll */ false);
		}
	},

	toggleCommandState: function (unoState) {
		if (this.isEditMode()) {
			if (!unoState.startsWith('.uno:')) {
				unoState = '.uno:' + unoState;
			}
			this.sendUnoCommand(unoState);
		}
	},

	insertGraphic: function (file) {
		this.fire('insertgraphic', {file: file});
	},

	insertMultimedia: function (file) {
		this.fire('insertmultimedia', {file: file});
	},

	insertURL: function (url, urltype) {
		this.fire('inserturl', {url: url, urltype: urltype});
	},

	selectBackground: function (file) {
		this.fire('selectbackground', {file: file});
	},

	videoBackground: function (file) {
		this.fire('videobackground', {file: file});
	},

	compareDocuments: function (file) {
		this.fire('comparedocuments', {file: file});
	},

	onHelpOpen: function(id, map, productName) {
		var i;
		// Display keyboard shortcut or online help
		if (id === 'keyboard-shortcuts-content') {
			document.getElementById('online-help-content').classList.add('hide');
			// Display help according to document opened
			if (map.getDocType() === 'text') {
				document.getElementById('text-shortcuts').classList.add('show');
			}
			else if (map.getDocType() === 'spreadsheet') {
				document.getElementById('spreadsheet-shortcuts').classList.add('show');
			}
			else if (map.getDocType() === 'presentation') {
				document.getElementById('presentation-shortcuts').classList.add('show');
			}
			else if (map.getDocType() === 'drawing') {
				document.getElementById('drawing-shortcuts').classList.add('show');
			}
		} else /* id === 'online-help' */ {
			document.getElementById('keyboard-shortcuts-content').classList.add('hide');
			// The help is shared by the web-based product and by the apps, so drop
			// the content of the other one, before the search can show or match it.
			const otherProduct = document.documentElement.getAttribute('data-app-type') === 'mobile'
				? '.webBasedCOOLOnly' : '.mobileAppAndCODAOnly';
			document.getElementById('online-help-content').querySelectorAll(otherProduct).forEach(function (element) {
				element.remove();
			});
			if (window.socketProxy) {
				var helpdiv = document.getElementById('online-help-content');
				var imgList = helpdiv.querySelectorAll('img');
				for (var p = 0; p < imgList.length; p++) {
					var imgSrc = imgList[p].src;
					imgSrc = imgSrc.substring(imgSrc.indexOf('/images'));
					imgList[p].src = window.makeWsUrl('/browser/dist'+ imgSrc);
				}
			}
			// Display help according to document opened
			if (map.getDocType() === 'text') {
				var x = document.getElementsByClassName('text');
				for (i = 0; i < x.length; i++) {
					x[i].classList.add('show');
				}
			}
			else if (map.getDocType() === 'spreadsheet') {
				x = document.getElementsByClassName('spreadsheet');
				for (i = 0; i < x.length; i++) {
					x[i].classList.add('show');
				}
			}
			else if (map.getDocType() === 'presentation' || map.getDocType() === 'drawing') {
				x = document.getElementsByClassName('presentation');
				for (i = 0; i < x.length; i++) {
					x[i].classList.add('show');
				}
			}
		}

		var contentElement = document.getElementById(id);

		// Let's translate
		var max;
		// The tags html2po extracts strings from; keep in sync with the source
		// references in po/templates/cool-help.pot.
		var translatableTags = ['h1', 'h2', 'h3', 'h4', 'td', 'p', 'li', 'button'];
		for (i = 0; i < translatableTags.length; i++) {
			contentElement.querySelectorAll(translatableTags[i]).forEach(function (element) {
				// html2po trims the extracted string, so the indentation the
				// element carries in cool-help.html is not part of the msgid.
				var orig = element.innerHTML.trim();
				var trans = orig.toLocaleHelpString();
				// Try harder when the whole content is wrapped in a single inline
				// tag: html2po trims those (<kbd> around the keyboard shortcuts,
				// <a> around the table of contents entries), so the string to look
				// up is the content without the wrapper.
				if (orig === trans) {
					var wrapped = /^(<(kbd|a)\b[^>]*>)([\s\S]*)(<\/\2>)$/.exec(orig);
					if (wrapped) {
						var unwrapped = wrapped[3].trim();
						var trimmedTrans = unwrapped.toLocaleHelpString();
						if (trimmedTrans !== unwrapped) {
							trans = wrapped[1] + trimmedTrans + wrapped[4];
						}
					}
				}
				// Assign only on an actual change: re-setting innerHTML recreates
				// the children, detaching elements that are yet to be translated.
				if (trans !== orig) {
					// eslint-disable-next-line no-restricted-syntax -- translated help page markup that we ship
					element.innerHTML = trans;
				}
			});
		}
		// The alternative texts of the screenshots are translated as well.
		contentElement.querySelectorAll('img[alt]').forEach(function (image) {
			image.alt = image.alt.toLocaleHelpString();
		});

		// Substitute {productname} in Online Help and replace special Mac key names
		if (id === 'online-help-content') {
			var productNameContent = contentElement.querySelectorAll('span.productname');
			for (i = 0, max = productNameContent.length; i < max; i++) {
				// eslint-disable-next-line no-restricted-syntax -- help page markup that we ship
				productNameContent[i].innerHTML = productNameContent[i].innerHTML.replace('{productname}', productName);
			}
			// eslint-disable-next-line no-restricted-syntax -- help page markup that we ship
			document.getElementById('online-help-content').innerHTML = app.util.replaceCtrlAltInMac(document.getElementById('online-help-content').innerHTML);
			window.JSDialog.ShortcutsUtil.groupKeys(document.getElementById('online-help-content'));

			// The screenshots are taken in the languages of the products. One
			// that a language lacks falls back to the English screenshot.
			const screenshotLanguage = this._helpScreenshotLanguage(String.locale);
			if (screenshotLanguage) {
				contentElement.querySelectorAll('.screenshot img').forEach(function (image) {
					const englishSrc = image.src;
					image.addEventListener('error', function () { image.src = englishSrc; }, { once: true });
					image.src = englishSrc.replace('/en/', '/' + screenshotLanguage + '/');
				});
			}
		}
		if (id === 'keyboard-shortcuts-content') {
			// The desktop apps and the browser have different file
			// shortcuts, so drop the rows tagged for the other one.
			var dropClass = window.mode.isCODesktop() ? '.online-only' : '.coda-only';
			contentElement.querySelectorAll(dropClass).forEach(function (row) { row.remove(); });
			// Fill tagged shortcut cells from the locale-aware lookup
			// table (generated from core's Accelerators.xcu).
			if (window.JSDialog && window.JSDialog.ShortcutsUtil) {
				var rows = contentElement.querySelectorAll('tr[data-uno]');
				for (i = 0; i < rows.length; i++) {
					var unoCmd = rows[i].getAttribute('data-uno');
					var shortcut = window.JSDialog.ShortcutsUtil.getShortcutText(unoCmd);
					var cell = rows[i].querySelector('.shortcut');
					if (!cell) continue;
					if (!shortcut) {
						console.warn('cool-help.html: no shortcut found for ' + unoCmd
							+ ' — row will render empty. Either drop the data-uno attribute'
							+ ' or add the binding to Accelerators.xcu / unoshortcuts.py.');
						continue;
					}
					cell.replaceChildren(window.JSDialog.ShortcutsUtil.createKeyCap(shortcut));
				}
			}
			// eslint-disable-next-line no-restricted-syntax -- help page markup that we ship
			document.getElementById('keyboard-shortcuts-content').innerHTML = app.util.replaceCtrlAltInMac(document.getElementById('keyboard-shortcuts-content').innerHTML);
			window.JSDialog.ShortcutsUtil.groupKeys(document.getElementById('keyboard-shortcuts-content'));
		}
		var searchInput = document.getElementById('online-help-search-input');
		searchInput.setAttribute('placeholder',_('Search'));
		searchInput.setAttribute('aria-label',_('Search'));
		var helpContentParent = document.getElementsByClassName('ui-dialog-content')[0];
		var startFilter = false;
		var isAnyMatchingContent = false;

		const performSearch = function() {
			// Hide all elements within the #online-help-content on first key stroke/at start of filter content
			if (!startFilter || !isAnyMatchingContent) {
				helpContentParent.style.backgroundColor = 'var(--color-background-dark) !important';
				// Hide all <p> tags within .text, .spreadsheet, or .presentation sections
				document.querySelectorAll('#online-help-content > *:not(a), .link-section p, .product-header').forEach(function (element) {
					// Check if the element has class text, spreadsheet, or presentation
					if (!element.classList.contains('text') && !element.classList.contains('spreadsheet') && !element.classList.contains('presentation')) {
						this.hide(element);
					}
				}.bind(this));

				startFilter = true;
			}
			var searchTerm = searchInput.value.trim();
			// Reset highlighting and visibility if search term is empty
			if (searchTerm === '') {
				this.resetFilterResults();
				startFilter = false;
			}
			else {
				this.filterResults(searchTerm, isAnyMatchingContent, id);
				this._focusContainer(id + '-box');
			}
		}.bind(this);

		searchInput.addEventListener('keydown', function (e) {
			if (e.key === 'Enter') {
				performSearch();
			}
		});

		// Restore the full list of sections as soon as the search field becomes empty.
		searchInput.addEventListener('input', function () {
			if (searchInput.value.trim() === '') {
				performSearch();
			}
		});

		const searchButton = document.getElementById('online-help-search-button');
		searchButton.setAttribute('aria-label', _('Search'));
		searchButton.addEventListener('click', performSearch);
		searchButton.addEventListener('keydown', function (e) {
			if (e.key === 'Enter') {
				performSearch();
			}
		});

		const onlineHelpContent = document.getElementById('online-help-content');
		const buttons = onlineHelpContent.querySelectorAll('.scroll-button');

		buttons.forEach((button) => {
			button.addEventListener('click', (e) => {
				const href = button.getAttribute('href');
				if (!href || !href.startsWith('#')) return;
				const targetElement = document.getElementById(href.substring(1));
				if (!targetElement) return;
				// Scroll only the help content area. The browser's default anchor
				// navigation can scroll the modal popup itself, pushing the
				// titlebar (and its close button) out of view.
				e.preventDefault();
				const scrollContainer = targetElement.closest('.ui-dialog-content');
				if (scrollContainer) {
					const containerRect = scrollContainer.getBoundingClientRect();
					const targetRect = targetElement.getBoundingClientRect();
					scrollContainer.scrollTop += targetRect.top - containerRect.top;
				} else {
					targetElement.scrollIntoView({ block: 'start' });
				}
			});
		});

		this._focusContainer(id + '-box');
	},

	// The folder under images/help/ with the screenshots for the given UI
	// language, or null for English. A regional variant without screenshots
	// of its own (de-AT, pt-PT) gets those of its language.
	_helpScreenshotLanguage: function(locale) {
		const languages = ['ar', 'bg', 'ca', 'cs', 'cy', 'da', 'de', 'el', 'en-GB', 'eo', 'es', 'eu', 'fi', 'fr',
			'ga', 'gl', 'he', 'hr', 'hu', 'hy', 'id', 'is', 'it', 'ja', 'kk', 'ko', 'lo', 'lt', 'nb', 'nl', 'nn',
			'oc', 'pl', 'pt', 'pt-BR', 'ro', 'ru', 'sk', 'sl', 'sq', 'sv', 'tr', 'uk', 'vi', 'zh-CN', 'zh-TW'];
		const tag = String(locale || '').replace(/_/g, '-').toLowerCase();
		const find = function (wanted) {
			return languages.find(function (language) { return language.toLowerCase() === wanted; });
		};
		return find(tag) || find(tag.split('-')[0]) || null;
	},

	_focusContainer: function(id) {
		app.layoutingService.appendLayoutingTask(() => {
			var contentContainer = document.getElementById(id);
			if (contentContainer) {
				contentContainer.setAttribute('tabindex', '-1');
				contentContainer.focus({preventScroll: true});
				var scrollContainer = contentContainer.closest('.ui-dialog-content');
				if (scrollContainer)
					scrollContainer.scrollTop = 0;
			}
		});
	},

	filterResults: function (searchTerm, isAnyMatchingContent, id) {

		var mainDiv = document.getElementById(id);
		// Combine query parameters to select main sections
		var mainSectionsQuery = '.section:not(div.text .section, div.spreadsheet .section, div.presentation .section)';
		var docType = this.getDocType() === 'drawing' ? 'presentation' : this.getDocType();
		mainSectionsQuery += ', div.' + docType + ' .section';

		// Select main sections elements within the mainDiv
		var mainSections = mainDiv.querySelectorAll(mainSectionsQuery);
		isAnyMatchingContent = false;

		// Loop through each main section
		mainSections.forEach(function (mainSection) {
			// check header text matches or not
			var headerText = mainSection.querySelector('.section-header').textContent.toLowerCase();
			var containsTermInHeader = headerText.includes(searchTerm.toLowerCase());
			// check main section text matches or not
			var sectionText = mainSection.textContent.toLowerCase();
			var containsTerm = sectionText.includes(searchTerm.toLowerCase());

			//sub-section text matches or not
			var subSections = mainSection.querySelectorAll('.sub-section');
			var subSectionContainsTerm = false;

			// if text matching with the main header then display full main section
			if (containsTermInHeader) {
				// first need to reset display of subsection
				subSections.forEach(function(subSection) {
					mainSection.style.backgroundColor = '';
					mainSection.style.paddingInline = '';
					mainSection.style.borderRadius = '';
					this.show(subSection);
				}.bind(this));
				mainSection.style.backgroundColor = 'var(--color-background-lighter)';
				mainSection.style.paddingInline = '12px';
				mainSection.style.borderRadius = 'var(--border-radius-large)';
				this.show(mainSection);
			}
			else {
				// else Loop through each sub-section and display subsections with matching text has search term
				subSections.forEach(function (subSection) {
					// Highlight matching sub-sections
					if (subSection.textContent.toLowerCase().includes(searchTerm.toLowerCase())) {
						subSection.style.color = 'var(--color-text-darker)';
						this.show(subSection);
						mainSection.style.backgroundColor = 'var(--color-background-lighter)';
						mainSection.style.paddingInline = '12px';
						mainSection.style.borderRadius = 'var(--border-radius-large)';
						// make sure main section of matched subsection is visible
						this.show(mainSection);
						subSectionContainsTerm = true;
					} else {
						subSection.style.color = ''; // Remove previous highlighting
						this.hide(subSection);
					}
				}.bind(this));
			}

			if (!subSectionContainsTerm && !containsTerm) {
				this.hide(mainSection);
			}
			else {
				isAnyMatchingContent = true;
			}

		}.bind(this));

		if (!isAnyMatchingContent) {
			this.resetFilterResults();
			const searchInput = document.getElementById('online-help-search-input');
			if (searchInput) {
				searchInput.classList.add('search-not-found');
				setTimeout(function () {
					searchInput.classList.remove('search-not-found');
				}, 800);
			}
		}
	},

	resetFilterResults: function () {
		var helpContentParent = document.getElementsByClassName('ui-dialog-content')[0];
		helpContentParent.style.backgroundColor='';
		// Select main sections and make it visible
		var mainSections = document.querySelectorAll('.section');
		mainSections.forEach(function(mainSection) {
			mainSection.style.backgroundColor = '';
			this.show(mainSection);

			var subSections = mainSection.querySelectorAll('.sub-section');
			subSections.forEach(function(subSection) {
				this.show(subSection);
			}.bind(this));
		}.bind(this));

		// select all event scroll elements, main-header elements, product header elements and make visible to user if search term is empty
		// Exclude doctype-tagged TOC entries so non-current-doctype items stay hidden after search clear
		document.querySelectorAll('.m-v-0:not(.text):not(.spreadsheet):not(.presentation), .product-header, .help-dialog-header, .help-toc').forEach(function(element) {
			this.show(element);
			element.style.backgroundColor = '';
		}.bind(this));
	},

	show: function(element) {
		element.classList.remove('hide');
		element.classList.add('show');
	},

	hide: function(element) {
		element.classList.remove('show');
		element.classList.add('hide');
	},

	_doOpenHelpFile: function(data, id, map) {
		const productName = app.util.getProductName();
		map.uiManager.showYesNoButton(id + '-box', productName, '', _('OK'), null, null, null, true);
		app.layoutingService.appendLayoutingTask(() => {
			const box = document.getElementById(id + '-box');
			const innerDiv = window.L.DomUtil.create('div', '', null);
			box.insertBefore(innerDiv, box.firstChild);
			// eslint-disable-next-line no-restricted-syntax -- help page markup that we ship
			innerDiv.innerHTML = data;

			this.onHelpOpen(id, map, productName);
		});
	},

	showHelp: function(id) {
		var map = this;
		if (window.ThisIsAnApp) {
			map._doOpenHelpFile(window.HelpFile, id, map);
			return;
		}
		var helpLocation = 'cool-help.html';
		if (window.socketProxy)
			helpLocation = window.makeWsUrl('/browser/dist/' + helpLocation);
		$.get(helpLocation, function(data) {
			map._doOpenHelpFile(data, id, map);
		});
	},

	showLOAboutDialog: function() {
		// CODA-M shows its About panel, which is one for the whole app.
		if (window.ThisIsTheMacOSApp) {
			window.postMobileMessage('ABOUT');
			return;
		}
		if (this.aboutDialog)
			this.aboutDialog.show();
	},

	extractContent: function(html) {
		html = DocUtil.stripHTML(html);
		var parser = new DOMParser;
		return parser.parseFromString(html, 'text/html').documentElement.getElementsByTagName('body')[0].textContent;
	},

	makeURLFromStr: function(str) {
		str = str.trim();
		const lowerStr = str.toLowerCase();

		if (!(lowerStr.startsWith('http://') || lowerStr.startsWith('https://') ||
			  lowerStr.startsWith('ftp://') || lowerStr.startsWith('mailto:'))) {
			// Regular expression to test if the string is an email address
			const emailPattern = /^[^\s@]+@[^\s@]+\.[^\s@]+$/;
			if (emailPattern.test(str))
				str = 'mailto:' + str;
			else
				str = 'http://' + str;
		}
		return str;
	},

	cancelSearch: function() {
		var toolbar = window.mode.phoneView() ? app.map.mobileSearchBar: app.map.statusBar;
		var searchInput = window.L.DomUtil.get('search-input');
		app.searchService.resetSelection();
		if (toolbar) {
			if (!window.mode.phoneView()) {
				toolbar.showItem('cancelsearch', false);
			}
			toolbar.enableItem('searchprev', false);
			toolbar.enableItem('searchnext', false);
		}
		searchInput.value = '';
		if (window.mode.phoneView()) {
			searchInput.focus();
			toolbar.enableItem('cancelsearch', false);
			return;
		}

		this._onGotFocus();
	},

	openRevisionHistory: function () {
		var map = this;
		if (window.mode.isCODesktop()) {
			// The reply opens the dialog (see Control.VersionHistory.js).
			app.socket.sendMessage('versionhistory list');
			return;
		}
		// if we are being loaded inside an iframe, ask
		// our host to show revision history mode
		map.fire('postMessage', {msgId: 'rev-history', args: {Deprecated: true}});
		map.fire('postMessage', {msgId: 'UI_FileVersions'});
	},
	openShare: function () {
		var map = this;
		if (!window.WOPIPostmessageReady) {
			// host advertised EnableShare but never completed the postMessage
			// handshake, so there is nothing to receive UI_Share
			var alertOptions = {
				messages: [
					_('Unable to share')
				],
			};
			window.JSDialog.showInfoModalWithOptions('unabletoshare', alertOptions);
			return;
		}
		map.fire('postMessage', {msgId: 'UI_Share'});
	},
	openSaveAs: function (format, saveImageToWopi = false) {
		let map = this;
		map._saveImageToWopi = saveImageToWopi;
		// A format with no card, e.g. an export format, is not a Save As.
		if (window.detect(window.features.saveAsFormatChooser) && map.backstageView
			&& (!format || map.backstageView.hasSaveAsCard(format))) {
			map.backstageView.saveAs(format);
			return;
		}
		let wopi = map.wopi;
		// Action_SaveAs is ignored until the host completes the postMessage handshake, so
		// without one the host cannot answer UI_SaveAs with a file name.
		const hostCannotAnswer = !window.ThisIsAnApp && !window.WOPIPostmessageReady
			&& !wopi.UserCanNotWriteRelative;
		if (wopi.WopiHostIsSharePoint || hostCannotAnswer) {
			// request filename. SharePoint doesn't support `UI_SaveAs`
			let fileName = wopi.BaseFileName;
			if (!format) {
				let dot = fileName.lastIndexOf('.');
				if (dot != -1) {
					format = fileName.substring(dot + 1);
				}
			}
			wopi.requestSaveAsName(fileName, format, wopi.performSaveOrExportAs.bind(wopi));
			return;
		}
		map.fire('postMessage', {msgId: 'UI_SaveAs', args: {format: format}});
	},

	onFormulaBarFocus: function() {
		if (window.mode.phoneView() === true) {
			var mobileTopBar = this.mobileTopBar;
			mobileTopBar.showItem('undo', false);
			mobileTopBar.showItem('redo', false);
			mobileTopBar.showItem('cancelformula', true);
			mobileTopBar.showItem('acceptformula', true);
		} else {
			var jsdialogFormulabar = this.formulabar;
			jsdialogFormulabar.hide('startformula');
			jsdialogFormulabar.hide('AutoSumMenu');
			jsdialogFormulabar.show('cancelformula');
			jsdialogFormulabar.show('acceptformula');
		}
	},

	onFormulaBarBlur: function() {
		var map = this;

		if (window.mode.phoneView() && this.isEditMode()) {
			var mobileTopBar = map.mobileTopBar;
			mobileTopBar.showItem('cancelformula', false);
			mobileTopBar.showItem('acceptformula', false);
			mobileTopBar.showItem('undo', true);
			mobileTopBar.showItem('redo', true);
		} else {
			var jsdialogFormulabar = map.formulabar;
			if (!jsdialogFormulabar && !window.mode.isInteractivePreview()) {
				console.error("onFormulaBarFocus: formulabar is nil");
				return;
			}
			jsdialogFormulabar.hide('cancelformula');
			jsdialogFormulabar.hide('acceptformula');
			jsdialogFormulabar.show('startformula');
			jsdialogFormulabar.show('AutoSumMenu');
		}

		const autoSumMenuButton = document.getElementById('AutoSumMenu-button');
		if (autoSumMenuButton) autoSumMenuButton.style.marginInline = '0';
		$('#AutoSumMenu .unoarrow').css('margin', '0');

		map.formulabar.blurField();
		$('#addressInput input').blur();
	},

	formulabarBlur: function() {
		if (!this.uiManager.isAnyDialogOpen())
			this.focus();
	},

	formulabarFocus: function() {
		this.formulabar.focusField();
	},

	formulabarSetDirty: function() {
		if (this.formulabar)
			this.formulabar.dirty = true;
	},
});
