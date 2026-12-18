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
 * window.L.TextInput is the hidden textarea, which handles text input events
 *
 * This is made significantly more difficult than expected by such a
 * mess of browser, and mobile IME quirks that it is not possible to
 * follow events, but we have to re-construct input from a browser
 * text area itself.
 */

/* global app _ CursorHandler cool RenderManager ClassicShapeCreateContext ClassicPageContext */

window.L.TextInput = window.L.Layer.extend({
	initialize: function() {

		window.L.Layer.prototype.initialize.call(this);

		this._className = 'TextInput';

		// Flag to denote the composing state, derived from
		// compositionstart/compositionend events; unused
		this._isComposing = false;

		// We need to detect whether delete or backspace was
		// pressed sometimes - consider '  foo' -> ' foo'
		this._deleteHint = ''; // or 'delete' or 'backspace'

		// When <enter> key is hit a <div> element is created and appended to the editable area:
		// inputType: insertParagraph. No new char is added to the editable area textContent property.
		this._newlineHint = false;

		// We need to detect line break in the tunneled formula
		// input window for the multiline case.
		this._linebreakHint = false;

		// Clearing the area can generate input events
		this._ignoreInputCount = 0;

		// If the last focus intended to accept user input.
		// Signifies whether the keyboard is meant to be visible.
		this._setAcceptInput(false);

		// tristate - null = no keyboard request, false = wait for caret, true = show keyboard
		this._keyboardRequest = null;

		// Date.now() of the last mousedown anywhere in the page.
		this._lastPressTime = 0;
		this._onPressBound = this._onPress.bind(this);

		// Content
		this._lastContent = []; // unicode characters
		this._hasWorkingSelectionStart = undefined; // does it work ?
		this._ignoreNextBackspace = false;

		// The Windows text cursor indicator follows the caret only while the editable holds text,
		// so the editable keeps a zero width space in front of the typed text.
		this._caretMarker = this._usesCaretMarker() ? '\u200B' : '';
		const hidden = this._caretMarker ? '' : ' aria-hidden="true"';
		this._preSpaceChar = '<img id="pre-space" alt=" "' + hidden + '>';
		this._postSpaceChar = '<img id="post-space" alt=" "' + hidden + '>';
		this._initialContent = this._preSpaceChar + this._caretMarker + this._postSpaceChar;

		// Debug flag, used in fancyLog(). See the debug() method.
		// this._isDebugOn = true;
		this._isDebugOn = false;

		this._initLayout();

		// Under-caret orange marker.
		this._addCursorHandler();

		// Auto-correct characters can trigger auto-correction, but
		// must be sent as key-up/down if we want correction.
		// cf. SvxAutoCorrect::IsAutoCorrectChar
		this._autoCorrectChars = {
			// tab, newline - handled elsewhere
			' ':  [ 32, 0,      0, 1284 ],
			'!':  [ 33, 0,      0, 4353 ],
			'"':  [ 34, 0,      0, 4353 ],
			'%':  [ 37, 0,      0, 4357 ],
			'\'': [ 39, 0,      0,  192 ],
			'*':  [ 42, 0,      0, 4360 ],
			',':  [ 44, 0,      0, 1291 ],
			'-':  [ 45, 0,      0, 1288 ],
			'.':  [ 46, 0,      0,  190 ],
			'/':  [ 47, 0,      0,  191 ],
			':':  [ 58, 0,      0, 5413 ],
			';':  [ 59, 0,      0, 1317 ],
			'?':  [ 63, 0,      0, 4287 ],
			'_':  [ 95, 0,      0, 5384 ]
		};

		// unoKeyCode values of the digits.
		this._unoKeyMap = {
			'48': 96,   // 0
			'49': 97,   // 1
			'50': 98,   // 2
			'51': 99,   // 3
			'52': 100,  // 4
			'53': 101,  // 5
			'54': 102,  // 6
			'55': 103,  // 7
			'56': 104,  // 8
			'57': 105   // 9
		};

	},

	_addCursorHandler() {
		if (document.getElementById('canvas-container')) {
			this._cursorHandler = new CursorHandler();
			app.sectionContainer.addSection(this._cursorHandler);
		}
		else {
			app.layoutingService.appendLayoutingTask(() => {
				this._addCursorHandler();
			});
		}
	},

	hasAccessibilitySupport: function() {
		return false;
	},

	onAdd: function() {
		if (this._container) {
			var docContainer = document.getElementById('document-container');
			if (docContainer)
				docContainer.appendChild(this._container);
			this.update();
		}

		if (!this.hasAccessibilitySupport()) {
			this._emptyArea();
			this._map.on('commandresult', this._onCommandResult, this);
		}

		app.events.on('updatepermission', this._onPermission.bind(this));
		window.L.DomEvent.on(this._textArea, 'focus blur', this._onFocusBlur, this);

		// Do not wait for a 'focus' event to attach events if the
		// textarea/contenteditable is already focused (due to the browser
		// focusing it on DOM creation, or whatever)
		if (document.activeElement === this._textArea) {
			this._onFocusBlur({ type: 'focus' });
		}

		if (window.ThisIsTheiOSApp) {
			var that = this;
			window.MagicToGetHWKeyboardWorking = function() {
				var that2 = that;
				window.MagicKeyDownHandler = function(e) {
					that2._onKeyDown(e);
				};
				window.MagicKeyUpHandler = function(e) {
					that2._onKeyUp(e);
				};
			};

			// The iOS app calls this once the on-screen keyboard is dismissed. A hide
			// within a second of a mouse down is a tap blurring the text area, so the
			// edit goes on.
			window.onNativeKeyboardHidden = function () {
				if (Date.now() - that._lastPressTime < 1000)
					return;
				that._setAcceptInput(false);
				if (
					app.map.getDocType() === 'spreadsheet' &&
					app.file.textCursor.visible
				) {
					app.setCursorVisibility(false);
					app.dispatcher.acceptFormulaInPlace();
				}
			};

			document.addEventListener('mousedown', this._onPressBound, true);

			window.postMobileMessage('FOCUSIFHWKBD');
		}

		window.L.DomEvent.on(this._map.getContainer(), 'mousedown touchstart', this._abortComposition, this);
	},

	onRemove: function() {
		app.timerRegistry.clearTimeout(this._visibleAreaTimer);
		this._visibleAreaTimer = null;
		window.MagicToGetHWKeyboardWorking = null;
		window.MagicKeyDownHandler = null;
		window.MagicKeyUpHandler = null;
		window.onNativeKeyboardHidden = null;

		if (this._container && this._container.parentNode) {
			this._container.parentNode.removeChild(this._container);
		}

		if (!this.hasAccessibilitySupport()) {
			this._map.off('commandresult', this._onCommandResult, this);
		}
		window.L.DomEvent.off(this._textArea, 'focus blur', this._onFocusBlur, this);
		window.L.DomEvent.off(this._map.getContainer(), 'mousedown touchstart', this._abortComposition, this);
		if (window.ThisIsTheiOSApp)
			document.removeEventListener('mousedown', this._onPressBound, true);

		if (this._cursorHandler)
			app.sectionContainer.removeSection(this._cursorHandler.name);
	},

	disable: function () {
		this._textArea.setAttribute('disabled', true);
	},

	enable: function () {
		this._textArea.removeAttribute('disabled');
	},

	_onPermission: function(e) {
		if (e.detail.perm === 'edit') {
			this._textArea.removeAttribute('disabled');
			this._textArea.setAttribute('contenteditable', 'true');
			this._textArea.removeAttribute('aria-disabled');
		} else {
			this._textArea.setAttribute('disabled', true);
			this._textArea.setAttribute('contenteditable', 'false');
			this._textArea.setAttribute('aria-disabled', 'true');
		}
	},

	_onCommandResult: function(e) {
		if (this.hasAccessibilitySupport())
			return;

		if (e.commandName === '.uno:Undo' || e.commandName === '.uno:Redo') {
			//undoing something does not trigger any input method
			// this causes the editable area content not to be a substring
			// of the document text; moreover this causes problem
			// in mobile working with suggestions:
			//i.e: type "than" and then select "thank" from suggestion
			//now undo and then again select "thanks" from suggestions
			//final output is "thans"
			//this happens because undo doesn't change the editable area content.
			//So better to clean the editable area content.
			this._emptyArea();
		}
	},

	hasFocus: function() {
		return this._textArea && this._textArea === document.activeElement;
	},

	_onFocusBlur: function(ev) {
		this._fancyLog(ev.type, '');
		this._statusLog('_onFocusBlur');
		var onoff = (ev.type === 'focus' ? window.L.DomEvent.on : window.L.DomEvent.off).bind(window.L.DomEvent);

		// Debug - connect first for saner logging.
		onoff(
			this._textArea,
			'copy cut compositionstart compositionupdate compositionend select keydown keypress keyup beforeinput textInput textinput input',
			this._onEvent,
			this
		);

		// we already do the same in _onBeforeInput, anyway for Safari on iOS is too late:
		// the selection is messed up, so we miss the first typed key.
		// Needed also after a Ctrl+C.
		if (ev.type === 'focus') {
			this._a11yFocusTime = Date.now();
			this._a11yFocusDescription = this._textArea.getAttribute('aria-description');

			// e.g. the paragraph changed through a dialog
			if (this.hasAccessibilitySupport() && (this._remoteContent !== undefined
				|| this._remoteSelectionEnd !== undefined || this._remotePosition !== undefined)) {
				this._updateFocusedParagraph();
			} else if (!this._isSelectionValid() || this._isCursorAtBeginning()) {
				if (this.hasAccessibilitySupport()) {
					this._setSelectionRange(this._lastSelectionStart, this._lastSelectionEnd);
				} else {
					this._emptyArea();
				}
			} else if (this.hasAccessibilitySupport()) {
				this._updateFocusedParagraph();
			}
		}

		onoff(this._textArea, 'input', this._onInput, this);
		onoff(this._textArea, 'beforeinput', this._onBeforeInput, this);
		onoff(this._textArea, 'compositionstart', this._onCompositionStart, this);
		onoff(this._textArea, 'compositionupdate', this._onCompositionUpdate, this);
		onoff(this._textArea, 'compositionend', this._onCompositionEnd, this);
		onoff(this._textArea, 'keydown', this._onKeyDown, this);
		onoff(this._textArea, 'keyup', this._onKeyUp, this);
		onoff(this._textArea, 'copy cut paste', this._map._handleDOMEvent, this._map);

		if (ev.type === 'blur') {
			this._textArea.setAttribute('aria-description', '');
			this._a11yFocusDescription = '';
		}

		if (ev.type === 'blur' && this._isComposing) {
			this._abortComposition(ev);
		}
	},

	// Focus the textarea/contenteditable
	// @acceptInput (only on "mobile" (= mobile phone) or on iOS and Android in general) true if we want to
	// accept key input, and show the virtual keyboard.
	focus: function(acceptInput) {
		// Note that the acceptInput parameter intentionally
		// is a tri-state boolean: undefined, false, or true.

		// Clicking or otherwise focusing the map should focus on the clipboard
		// container in order for the user to input text (and on-screen keyboards
		// to pop-up), unless the document is read only.
		if (!this._map.isEditMode()) {
			this._setAcceptInput(false);
			// on clicking focus is important
			// specially in chrome once document loses focus it never gets it back
			// which causes shortcuts to stop working (i.e: print, search etc...)
			this._map.getContainer().focus();
			return;
		}

		if (!window.keyboard.guessOnscreenKeyboard()) {
			this._setAcceptInput(true);
			// preventScroll keeps Chromium from auto-scrolling html or body to bring
			// the caret in this hidden contenteditable back into view when focus
			// arrives during a chrome rebuild like the readonly-to-edit transition
			// (which would otherwise shift the visible UI up by the chrome-height
			// delta even though body has overflow:hidden):
			this._textArea.focus({ preventScroll: true });
			return;
		}

		// The text area stays focused so that a hardware keyboard works, so to avoid
		// an onscreen keyboard popping up when we don't want that we need to use
		// inputmode=none to hide it
		this._updateInputMode();

		if (acceptInput === true && !this._acceptInput && document.activeElement === this._textArea) {
			this._textArea.blur();
		}

		if (acceptInput !== undefined)
			this._setAcceptInput(acceptInput);

		if (document.activeElement !== this._textArea) {
			this._textArea.focus({ preventScroll: true });
			this._updateInputMode();
		}
	},

	requestKeyboardWhenCaretAppears: function() {
		this._keyboardRequest = false;
	},

	cancelKeyboardRequest: function() {
		this._keyboardRequest = null;
	},

	caretAppeared: function() {
		if (this._keyboardRequest === false)
			this._keyboardRequest = true;
	},

	takeKeyboardRequest: function() {
		if (this._keyboardRequest !== true)
			return false;
		this._keyboardRequest = null;
		return true;
	},

	blur: function() {
		this._setAcceptInput(false);
		if (!window.ThisIsTheiOSApp && navigator.platform !== 'iPhone' && !window.mode.isChromebook())
			this._textArea.blur();
	},

	// Returns true if the last focus was to accept input.
	// Used to restore the keyboard.
	canAcceptKeyboardInput: function() {
		return this._acceptInput;
	},

	// Marks the content of the textarea/contenteditable as selected,
	// for system clipboard interaction.
	select: function() {
		this._setSelectionRange(0, this.getPlainTextContent().length);
	},

	getValue: function() {
		return this.getPlainTextContent();
	},

	getPlainTextContent: function() {
		let text = this._textArea.textContent;
		if (this._textArea.querySelector('.caret-stop')) {
			text = '';
			const walker = this._createTextWalker();
			for (let node = walker.nextNode(); node; node = walker.nextNode())
				text += node.data;
		}
		return this._caretMarker && text.startsWith(this._caretMarker) ? text.slice(1) : text;
	},

	getHTML: function() {
		return 	this._textArea.innerHTML;
	},

	_wrapContent: function(content, elements) {
		const escapedContent = this._escapeWithLinks(content, elements);
		const wrappedContent = this.hasAccessibilitySupport()
			? this._wrapReadableContent(escapedContent)
			: escapedContent;
		// an empty paragraph may still have an image anchored to it
		const images = elements && elements.images;
		return content.length === 0 && !(images || []).some(this._isAnchoredImage)
			? this._initialContent
			: this._preSpaceChar + this._caretMarker + wrappedContent + this._postSpaceChar;
	},

	_wrapReadableContent: function(escapedContent) {
		const open = '<span id="readable-content" role="presentation">';
		return open + escapedContent + '</span>';
	},

	// elements: the inline elements of content, see cool.InlineElements
	_createLinkedNodes: function(content, elements) {
		const links = elements ? elements.links : undefined;
		const comments = elements ? elements.comments : undefined;
		const controls = elements ? elements.contentControls : undefined;
		const formats = elements ? elements.formats : undefined;
		const changes = elements ? elements.changes : undefined;
		const errors = elements ? elements.errors : undefined;
		const nodes = [];
		let pos = 0;
		let images = elements ? elements.images : undefined;
		for (const link of links || []) {
			const start = parseInt(link.start);
			const end = parseInt(link.end);
			if (start < pos || end <= start || end > content.length)
				continue;
			nodes.push(...this._createCommentNodes(content, pos, start, images, comments, controls,
				formats, changes, errors));
			images = this._takeAnchoredImages(images, start, nodes);
			const anchor = document.createElement('a');
			anchor.setAttribute('href', window.sanitizeUrl(link.url));
			anchor.append(...this._createCommentNodes(content, start, end, images, comments,
				controls, formats, changes, errors));
			nodes.push(anchor);
			pos = end;
		}
		nodes.push(...this._createCommentNodes(content, pos, content.length, images, comments,
			controls, formats, changes, errors));
		nodes.push(...this._createEndImageNodes(content, images));
		return nodes;
	},

	// the text between start and end, with its commented ranges, its content controls and its
	// spelling and grammar errors; a comment's range ends after the U+FFFC of its anchor, and a
	// comment without a range is that character alone
	_createCommentNodes: function(content, start, end, images, comments, controls, formats,
		changes, errors) {
		const commentRanges = (comments || []).map(function (comment) {
			return { id: comment.id, start: parseInt(comment.start), end: parseInt(comment.end),
				anchor: parseInt(comment.end) - 1 };
		});
		const controlRanges = (controls || []).map(function (control) {
			return { control: control, start: parseInt(control.start), end: parseInt(control.end) };
		});
		const errorRanges = (errors || []).map(function (error) {
			return { error: error.kind, start: parseInt(error.start), end: parseInt(error.end) };
		});
		const ranges = commentRanges.concat(controlRanges, errorRanges).map(function (range) {
			return Object.assign({}, range, { start: Math.max(start, range.start),
				end: Math.min(end, range.end) });
		}).filter(function (range) { return range.start < range.end; });
		return this._createMarkNodes(content, start, end, images, ranges, formats, changes);
	},

	// a range inside another one, e.g. a reply repeating the range of its comment, is a mark in its
	// mark; one partly inside is split at the end of the outer mark
	_createMarkNodes: function(content, start, end, images, ranges, formats, changes) {
		ranges.sort(function (a, b) { return a.start - b.start || b.end - a.end; });
		const nodes = [];
		let pos = start;
		while (ranges.length) {
			const range = ranges.shift();
			const inner = [];
			while (ranges.length && ranges[0].start < range.end) {
				const next = ranges.shift();
				if (next.end > range.end) {
					ranges.push(Object.assign({}, next, { start: range.end }));
					ranges.sort(function (a, b) { return a.start - b.start || b.end - a.end; });
				}
				inner.push(Object.assign({}, next, { end: Math.min(next.end, range.end) }));
			}
			nodes.push(...this._createChangeNodes(content, pos, range.start, images, formats,
				changes));
			images = this._takeAnchoredImages(images, range.start, nodes);
			const anchor = this._createCommentAnchor(content, range, images);
			if (anchor && range.start === range.anchor) {
				nodes.push(anchor);
				pos = range.end;
				continue;
			}
			const mark = this._createRangeElement(range);
			const textEnd = anchor ? range.anchor : range.end;
			const markNodes = this._createMarkNodes(content, range.start, textEnd, images,
				inner.map((next) => Object.assign({}, next, { end: Math.min(next.end, textEnd) }))
					.filter((next) => next.start < next.end), formats, changes);
			if (anchor) {
				delete mark.dataset.commentId;
				// keep an image anchored there
				images = this._takeAnchoredImages(images, range.anchor, markNodes);
				markNodes.push(anchor);
			}
			if (range.control && range.control.type === 'checkbox') {
				// a reader presents the state, not the character drawn for it
				const drawn = document.createElement('span');
				drawn.setAttribute('aria-hidden', 'true');
				drawn.append(...markNodes);
				mark.append(drawn);
			} else {
				mark.append(...markNodes);
			}
			nodes.push(mark);
			pos = range.end;
		}
		nodes.push(...this._createChangeNodes(content, pos, end, images, formats, changes));
		return nodes;
	},

	// the text between start and end, with its tracked changes; split where a link or mark ends
	_createChangeNodes: function(content, start, end, images, formats, changes) {
		const nodes = [];
		let pos = start;
		for (const change of changes || []) {
			const from = Math.max(pos, parseInt(change.start));
			const to = Math.min(end, parseInt(change.end));
			if (!(to > from))
				continue;
			if (from > pos)
				nodes.push(...this._createImageNodes(content, pos, from, images, formats));
			images = this._takeAnchoredImages(images, from, nodes);
			const element = this._createChangeElement(change);
			element.append(...this._createImageNodes(content, from, to, images, formats));
			nodes.push(element);
			pos = to;
		}
		if (pos < end)
			nodes.push(...this._createImageNodes(content, pos, end, images, formats));
		return nodes;
	},

	_createChangeElement: function(change) {
		let element;
		if (change.type === 'insertion') {
			element = document.createElement('ins');
		} else if (change.type === 'deletion') {
			element = document.createElement('del');
		} else {
			// a formatting change has no HTML element or ARIA role
			element = document.createElement('span');
			element.setAttribute('aria-description', _('Formatting changed'));
		}
		const details = this._getChangeDetails(change);
		if (details)
			element.dataset.changeDetails = details;
		return element;
	},

	_getChangeType: function(change) {
		return change.type === 'insertion' ? _('Insertion')
			: change.type === 'deletion' ? _('Deletion') : _('Formatting changed');
	},

	// the type, the author and the time of a change, as a reader reads them on demand
	_getChangeDetails: function(change) {
		if (!change.author && !change.dateTime)
			return '';
		const parts = [this._getChangeType(change)];
		if (change.author)
			parts.push(change.author);
		// with no zone, read as a local time
		const date = new Date(change.dateTime);
		if (change.dateTime && !isNaN(date.getTime())) {
			parts.push(date.toLocaleString(String.locale, { year: 'numeric', month: 'long',
				day: 'numeric', hour: 'numeric', minute: 'numeric' }));
		}
		return parts.join(', ');
	},

	// Orca reads nothing for a U+FFFC with no element behind it, so in the editable the anchor of a
	// comment is an element of its own, as an image is; outside it is another character.
	_createCommentAnchor: function(content, range, images) {
		if (!('anchor' in range) || range.anchor !== range.end - 1
			|| content.charAt(range.anchor) !== '￼'
			|| (images || []).some((image) => !this._isAnchoredImage(image)
				&& parseInt(image.position) === range.anchor))
			return null;
		const element = document.createElement('span');
		element.setAttribute('contenteditable', 'false');
		element.setAttribute('role', 'img');
		element.setAttribute('aria-roledescription', _('Comment'));
		element.dataset.commentAnchor = range.id;
		element.textContent = '￼';
		return element;
	},

	// the element of a commented range, of a content control or of an error
	_createRangeElement: function(range) {
		const element = document.createElement('span');
		if (range.error) {
			element.setAttribute('aria-invalid', range.error === 'grammar' ? 'grammar' : 'spelling');
			return element;
		}
		const control = range.control;
		if (!control) {
			element.setAttribute('role', 'mark');
			element.setAttribute('aria-roledescription', _('Comment'));
			element.dataset.commentId = range.id;
			return element;
		}
		// in an editable, a reader in focus mode reads the description of a span but not its label
		const description = this._getContentControlDescription(control);
		if (description)
			element.setAttribute('aria-description', description);
		if (control.type === 'checkbox') {
			// one unit for the caret, so a reader announces it entered and left, as for an image
			element.setAttribute('contenteditable', 'false');
			element.setAttribute('role', 'checkbox');
			element.setAttribute('aria-checked', String(control.checked) === 'true' ? 'true' : 'false');
			// in its line, Orca reads the label of a checkbox, and NVDA its description
			if (description)
				element.setAttribute('aria-label', description);
			return element;
		}
		element.setAttribute('role', 'mark');
		element.setAttribute('aria-roledescription', this._getContentControlLabel(control));
		return element;
	},

	// the title of a content control, and whether it shows its placeholder
	_getContentControlDescription: function(control) {
		// a checkbox shows its state, never placeholder text
		const placeholder = control.type !== 'checkbox' && String(control.placeholder) === 'true';
		return [(control.alias || '').trim(), placeholder ? _('Placeholder') : '']
			.filter(Boolean).join(', ');
	},

	// read in place of "mark"
	_getContentControlLabel: function(control) {
		switch (control.type) {
		case 'dropDown':
			return _('Drop-down list');
		case 'comboBox':
			return _('Combo box');
		case 'date':
			return _('Date');
		case 'picture':
			return _('Picture');
		}
		return _('Content control');
	},

	// read in place of "image"
	_getImageKindLabel: function(kind) {
		switch (kind) {
		case 'shape':
			return _('Shape');
		case 'formula':
			return _('Formula');
		case 'chart':
			return _('Chart');
		case 'object':
			return _('Object');
		case 'frame':
			return _('Frame');
		}
		return null;
	},

	// the text between start and end, with its images; an anchored image takes no character
	_createImageNodes: function(content, start, end, images, formats) {
		const nodes = [];
		let pos = start;
		const sorted = [...(images || [])].sort((a, b) =>
			parseInt(a.position) - parseInt(b.position)
			|| this._isAnchoredImage(b) - this._isAnchoredImage(a));
		for (const image of sorted) {
			const position = parseInt(image.position);
			const anchored = this._isAnchoredImage(image);
			if (!Number.isInteger(position) || position < pos || position >= end
				|| (!anchored && content.charAt(position) !== '\ufffc'))
				continue;
			if (position > pos)
				nodes.push(...this._createFormatNodes(content, pos, position, formats));
			nodes.push(this._createImageNode(image, anchored ? '' : content.charAt(position)));
			pos = anchored ? position : position + 1;
		}
		if (pos < end)
			nodes.push(...this._createFormatNodes(content, pos, end, formats));
		return nodes;
	},

	// appends to nodes the images anchored at pos, so that an element starting there does not hold
	// them, and returns the other images
	_takeAnchoredImages: function(images, pos, nodes) {
		const taken = (images || []).filter((image) => {
			return this._isAnchoredImage(image) && parseInt(image.position) === pos;
		});
		nodes.push(...taken.map((image) => this._createImageNode(image, '')));
		return (images || []).filter((image) => !taken.includes(image));
	},

	// the images anchored after the last character, which no range of the text holds
	_createEndImageNodes: function(content, images) {
		return (images || []).filter((image) => {
			return this._isAnchoredImage(image) && parseInt(image.position) === content.length;
		}).map((image) => this._createImageNode(image, ''));
	},

	_isAnchoredImage: function(image) {
		return String(image.anchored) === 'true';
	},

	_createImageNode: function(image, character) {
		const node = document.createElement('span');
		// one unit for the caret, so a reader announces it entered and left, as for <img>
		node.setAttribute('contenteditable', 'false');
		node.setAttribute('role', 'img');
		// a shape is read by its type when the engine sends one, unless that is its name already
		const type = image.kind === 'shape' && image.shapeType;
		const kind = type && type !== (image.name || '').trim()
			? type : this._getImageKindLabel(image.kind);
		if (kind)
			node.setAttribute('aria-roledescription', kind);
		node.setAttribute('aria-label', image.name);
		if (image.description && image.description !== image.name)
			node.setAttribute('aria-description', image.description);
		if (!character)
			node.dataset.anchored = 'true';
		if (image.objectName) {
			// to select it from the menu, see getAnchoredObjectsAtCaret
			node.dataset.objectName = image.objectName;
			node.dataset.kind = image.kind || '';
		}
		node.textContent = character;
		return node;
	},

	// the text between start and end, its formatted runs in elements whose computed style the
	// browser exposes as text attributes (e.g. NVDA+F), and in <sup>/<sub>; see leaflet.css
	_createFormatNodes: function(content, start, end, formats) {
		const nodes = [];
		let pos = start;
		for (const format of formats || []) {
			const from = Math.max(start, parseInt(format.start));
			const to = Math.min(end, parseInt(format.end));
			if (!(from >= pos && to > from))
				continue;
			if (from > pos)
				nodes.push(document.createTextNode(content.substring(pos, from)));
			nodes.push(this._createFormatElement(format, content.substring(from, to)));
			pos = to;
		}
		if (pos < end)
			nodes.push(document.createTextNode(content.substring(pos, end)));
		return nodes;
	},

	_createFormatElement: function(format, text) {
		const isSet = (flag) => String(flag) === 'true';
		const classes = [isSet(format.bold) ? 'a11y-bold' : '',
			isSet(format.italic) ? 'a11y-italic' : '',
			isSet(format.underline) ? 'a11y-underline' : '',
			isSet(format.strikethrough) ? 'a11y-line-through' : ''].filter(Boolean);
		let element = document.createTextNode(text);
		if (classes.length) {
			const span = document.createElement('span');
			span.className = classes.join(' ');
			span.append(element);
			element = span;
		}
		if (format.escapement === 'super' || format.escapement === 'sub') {
			const script = document.createElement(format.escapement === 'super' ? 'sup' : 'sub');
			script.append(element);
			element = script;
		}
		return element;
	},

	_escapeWithLinks: function(content, elements) {
		const span = document.createElement('span');
		span.append(...this._createLinkedNodes(content, elements));
		return span.innerHTML;
	},

	resetContent: function() {
		// eslint-disable-next-line no-restricted-syntax -- fixed spacer markup
		this._textArea.innerHTML = this._initialContent;
	},

	// Convert an array of Unicode code points to a string of UTF-16 code units. Workaround
	// for String.fromCodePoint() that is missing in IE.
	codePointsToString: function(codePoints) {
		var result = '';
		for (var i = 0; i < codePoints.length; ++i) {
			if (codePoints[i] <= 0xFFFF)
				result = (result +
					String.fromCharCode(codePoints[i]));
			else
				result = (result +
					String.fromCharCode(((codePoints[i] - 0x10000) >> 10) + 0xD800) +
					String.fromCharCode(((codePoints[i] - 0x10000) % 0x400) + 0xDC00));
		}
		return result;
	},

	// As the name says, this returns this._textArea.value as an array of numbers that are
	// Unicode code points. *Not* UTF-16 code units.
	getValueAsCodePoints: function(value) {
		// this._logCharCodeSequence(value);
		var arr = [];
		var code;
		for (var i = 0; i < value.length; ++i)
		{
			code = value.charCodeAt(i);
			arr.push(code);
		}
		return arr;
	},

	update: function() {
		if (this._container && this._map && app.file.textCursor.rectangle && app.activeDocument) {
			var rect = app.file.textCursor.rectangle;
			// the container is fixed, so its position is relative to the viewport
			const canvasRect = app.sectionContainer.getCanvasBoundingClientRect();
			const x = canvasRect.left + rect.v1X / app.dpiScale;
			const top = canvasRect.top + rect.v1Y / app.dpiScale;
			const bottom = canvasRect.top + rect.v3Y / app.dpiScale;
			const outside = x < canvasRect.left || x > canvasRect.right
				|| top < canvasRect.top || bottom > canvasRect.bottom;
			const pos = outside ? new cool.Point(-10000, -10000) : new cool.Point(Math.round(x), Math.round(bottom));
			if (!outside)
				this._setCaretHeight(bottom - top);
			this._setPos(pos);
		}
	},

	onVisibleAreaChanged: function() {
		if (!this._visibleAreaTimer && !this._isComposing && this._container)
			this._setPos(new cool.Point(-10000, -10000));
		app.timerRegistry.clearTimeout(this._visibleAreaTimer);
		this._visibleAreaTimer = app.timerRegistry.setTimeout('text-input-visible-area', function() {
			this._visibleAreaTimer = null;
			if (this._map)
				this.update();
		}.bind(this), 100);
	},

	_initLayout: function() {
		this._container = window.L.DomUtil.create('div', 'clipboard-container');
		this._container.id = 'doc-clipboard-container';

		// The textarea allows the keyboard to pop up and so on.
		// Note that the contents of the textarea are NOT deleted on each composed
		// word, in order to make
		this._textArea = window.L.DomUtil.create('div', 'clipboard', this._container);
		this._textArea.id = 'clipboard-area';
		this._textArea.setAttribute('contenteditable', 'true');
		this._textArea.setAttribute('autocapitalize', 'off');
		this._textArea.setAttribute('autocorrect', 'off');
		this._textArea.setAttribute('autocomplete', 'off');
		this._textArea.setAttribute('spellcheck', 'false');

		if (this.hasAccessibilitySupport()) {
			this._setSelectionFlag(false);

			if (window.L.Browser.mac) {
				// required for keyboard movement to produce screen reader output on macOS
				this._a11yLiveRegion = window.L.DomUtil.create('div', 'visuallyhidden', this._container);
				this._a11yLiveRegion.id = 'a11y-live-region';
				this._a11yLiveRegion.setAttribute('aria-live', 'assertive');
				this._a11yLiveRegion.setAttribute('aria-atomic', 'true');
			}
		}

		// Prevent automatic line breaks in the textarea. Without this,
		// chromium/blink will trigger input/insertLineBreak events by
		// just adding whitespace.
		// See https://developer.mozilla.org/en-US/docs/Web/HTML/Element/textarea#attr-wrap
		this._textArea.setAttribute('wrap', 'off');

		this._textArea.setAttribute('disabled', true);

		if (window.L.Browser.cypressTest) {
			var that = this;
			this._textArea._hasAccessibilitySupport = function() {
				return that.hasAccessibilitySupport();
			};
			this._textArea._wrapContent = function(content) {
				return that._wrapContent(content);
			};
			this._textArea._getSelectionStart = function() {
				return that._getSelectionStart();
			};
			this._textArea._getSelectionEnd = function() {
				return that._getSelectionEnd();
			};
			this._textArea._getPlainTextContent = function() {
				return that.getPlainTextContent();
			};
		}

		this._setupStyles();
		this._updateInputMode();

		this._emptyArea();

		if (!this.hasAccessibilitySupport()) {
			var warningMessage =
				_('Screen reader support for text content is disabled. ') +
				_('You need to enable it both at server level and in the UI. ') +
				_('Look for the accessibility section in coolwsd.xml for server setting. ') +
				_('Also check the voice over toggle under {parentControl}.').replace(
					'{parentControl}',
					window.userInterfaceMode === 'notebookbar' ? _('the Help tab') : _('the View menu')
				);
			this._textArea.setAttribute('aria-description', warningMessage);
		}
	},

	_setupStyles: function() {
		this._textAreaScale = 1; // the styles below drop the transform
		if (this._isDebugOn) {
			// Style for debugging
			this._container.style.opacity = 0.5;
			this._textArea.style.cssText = 'border:1px solid red !important';
			this._textArea.style.width = window.L.Browser.cypressTest ? '1px' : '120px';
			this._textArea.style.height = window.L.Browser.cypressTest ? '1px' : '50px';
			this._textArea.style.overflow = 'display';

			this._textArea.style.fontSize = '20px';
			this._textArea.style.position = 'relative';
			this._textArea.style.left = '10px';
		} else {
			this._textArea.style.cssText = ''; // drops the debugging box's styles
			this._container.style.opacity = 0;
			this._textArea.style.width = '1px';
			this._textArea.style.height = '1px';
			this._textArea.style.caretColor = 'transparent';
			this._textArea.style.resize = 'none';
		}
		this._textArea.style['white-space'] = 'pre';
	},

	debug: function(debugOn) {
		this._isDebugOn = !!debugOn;
		this._setupStyles();
	},

	activeElement: function() {
		return this._textArea;
	},

	// Displays the caret and the under-caret marker.
	// Fetches the coordinates of the caret from the map's doclayer.
	showCursor: function() {
		if (!this._map._docLayer._cursorMarker || app.tile.size.x === 0 || !app.activeDocument) {
			return;
		}

		if (!this._map._docLayer._cursorMarker.isDomAttached()) {
			// Display caret
			this._map._docLayer._cursorMarker.add();
		}
		this._map._docLayer._cursorMarker.setMouseCursorForTextBox();

		// Move and display under-caret marker

		if (window.touch.currentlyUsingTouchscreen() && !app.activeDocument.activeView.hasTextSelection && this._cursorHandler) {
			this._cursorHandler.moveUnderCaret();
			this._cursorHandler.setShowSection(true);
		} else if (this._cursorHandler) {
			this._cursorHandler.setShowSection(false);
		}

		// Move the hidden text area with the cursor
		this.update();
		// shape handlers hidden (if selected)
		this._map.fire('handlerstatus', {hidden: true});
		if (this._map._docLoaded && this._map.getDocType() === 'spreadsheet')
			this._map.onFormulaBarFocus();
	},

	// Hides the caret and the under-caret marker.
	hideCursor: function() {
		if (!this._map._docLayer._cursorMarker) {
			return;
		}
		if (this._map._docLayer._cursorMarker.isDomAttached())
			this._map._docLayer._cursorMarker.remove();

		if (this._cursorHandler)
			this._cursorHandler.setShowSection(false);

		// shape handlers visible again (if selected)
		this._map.fire('handlerstatus', {hidden: false});
	},

	// the editable's caret as high as the document caret; a scale is no text attribute
	_setCaretHeight: function(height) {
		const caret = this._getCaretOffset().height;
		if (height <= 0 || !caret || Math.abs(height - caret) < 0.5)
			return;
		this._textAreaScale *= height / caret;
		this._textArea.style.transformOrigin = '0 0';
		this._textArea.style.transform = 'scale(' + this._textAreaScale + ')';
		if (!this._isDebugOn) {
			const size = 1 / this._textAreaScale + 'px'; // 1px for hit testing
			this._textArea.style.width = size;
			this._textArea.style.height = size;
		}
	},

	// the bottom of the editable's caret, from the editable's top left corner, and its height
	_getCaretOffset: function() {
		if (!this._selectionInEditable())
			return { x: 0, y: 0, height: 0 };
		const selection = window.getSelection();
		return this._getOffsetAt(selection.focusNode, selection.focusOffset);
	},

	_selectionInEditable: function() {
		const selection = window.getSelection();
		return selection.rangeCount > 0 && this._textArea.contains(selection.focusNode);
	},

	_hasCaret: function() {
		return document.activeElement === this._textArea && this._selectionInEditable();
	},

	// the given point in the editable's DOM, from the editable's top left corner
	_getOffsetAt: function(node, offset) {
		const range = document.createRange();
		range.setStart(node, offset);
		let caret = range.getBoundingClientRect();
		// A point between two elements, such as after the leading spacer image, has no box of its
		// own. The caret is drawn at the right edge of the node before it, or at the left edge of
		// the first one.
		if (caret.height === 0 && node.nodeType === Node.ELEMENT_NODE && node.firstChild) {
			range.selectNode(offset > 0 ? node.childNodes[offset - 1] : node.firstChild);
			const box = range.getBoundingClientRect();
			caret = { left: offset > 0 ? box.right : box.left, top: box.top, height: box.height };
		}
		if (caret.height === 0)
			return { x: 0, y: 0, height: 0 }; // not laid out
		const area = this._textArea.getBoundingClientRect();
		return { x: caret.left - area.left, y: caret.top + caret.height - area.top, height: caret.height };
	},

	_setPos: function(pos) {
		const caret = this._getCaretOffset();
		pos.x -= caret.x;
		pos.y -= caret.y;
		if (window.L.Browser.cypressTest) {
			// Some cypress tests require for the editable area to be as near as possible
			// to the caret overlay when editing. In fact a synthetic mouse click on
			// the editable area is performed in order to make it focused and ready for the input.
			// However, since this click is forwarded to core, it could change the current caret
			// position causing a test failure.
			pos.x += 10;
			pos.y += 10;
		}
		else if (this._isDebugOn) {
			// keeps the visible debugging box off the text
			pos.y += 50;
		}
		if (this._placedLeft === pos.x && this._placedTop === pos.y)
			return;
		this._placedLeft = pos.x;
		this._placedTop = pos.y;
		this._moveContainer(pos.x, pos.y);
		this._reportCaret();
	},

	_moveContainer: function(left, top) {
		this._container.style.transform = 'translate(' + left + 'px, ' + top + 'px)';
	},

	_usesCaretMarker: function() {
		return window.L.Browser.chrome && window.L.Browser.win && window.mode.isDesktop();
	},

	// The text cursor indicator moves when the selection changes. Chromium sees no change in the
	// same place selected again, so the caret switches between the end of the text and the place
	// after it, which look the same.
	_reportCaret: function() {
		if (this._isComposing || !this._hasCaret())
			return;
		const selection = window.getSelection();
		const node = selection.focusNode;
		const offset = selection.focusOffset;
		if (!this._caretMarker || !selection.isCollapsed) {
			selection.setBaseAndExtent(selection.anchorNode, selection.anchorOffset, node, offset);
			return;
		}
		const text = this._hasPostSpace() ? this._textArea.lastChild.previousSibling : null;
		if (!text || text.nodeType !== Node.TEXT_NODE)
			return;
		const afterText = this._textArea.childNodes.length - 1;
		if (node === text && offset === text.length)
			selection.setBaseAndExtent(this._textArea, afterText, this._textArea, afterText);
		else if (node === this._textArea && offset === afterText)
			selection.setBaseAndExtent(text, text.length, text, text.length);
	},

	// move the editable to keep caret in place
	_keepCaretOnScreen: function(caretBefore) {
		const caret = this._getCaretOffset();
		this._placedLeft += caretBefore.x - caret.x;
		this._placedTop += caretBefore.y - caret.y;
		this._moveContainer(this._placedLeft, this._placedTop);
	},

	// Generic handle attached to most text area events, just for debugging purposes.
	_onEvent: function(ev) {
		if (this._map.uiManager.isUIBlocked())
			return;
		var msg = {
			inputType: ev.inputType,
			data: ev.data,
			key: ev.key,
			isComposing: ev.isComposing
		};

		if ('key' in ev) {
			msg.key = ev.key;
			msg.keyCode = ev.keyCode;
			msg.code = ev.code;
			msg.which = ev.which;
		}
		this._fancyLog(ev.type, msg);
	},

	_fancyLog: function(type, payload) {
		// Avoid unhelpful exceptions
		if (payload === undefined)
			payload = 'undefined';
		else if (payload === null)
			payload = 'null';

		// Pretty-print on console (but only if "tile layer debug mode" is active)
		if (this._isDebugOn) {
			var state = this._isComposing ? 'C' : 'N';
			state += this._hasWorkingSelectionStart ? 'S' : '-';
			state += this._ignoreNextBackspace ? 'I' : '-';
			state += ' ';

			var textSel = this._getSelectionStart() + '!' + this._getSelectionEnd();
			state += textSel + ' ';

			var sel = window.getSelection();
			var content = this.getValue();
			if (sel === null)
				state += '-1';
			else
			{
				state += sel.rangeCount;

				state += ' ';
				var cursorPos = -1;
				for (var i = 0; i < sel.rangeCount; ++i)
				{
					var range = sel.getRangeAt(i);
					state += range.startOffset + '-' + range.endOffset + ' ';
					if (cursorPos < 0)
						cursorPos = range.startOffset;
				}
				if (sel.toString() !== '')
					state += ': "' + sel.toString() + '" ';

				// inject probable cursor
				if (cursorPos >= 0)
					content = content.slice(0, cursorPos) + '|' + content.slice(cursorPos);
			}

			state += '[' + this._deleteHint + '] ';

			window.app.console.log(
				+ new Date() + ' %cINPUT%c: ' + state
				+ '"' + content + '" ' + type + '%c ',
				'background:#bfb;color:black',
				'color:green',
				'color:black',
				JSON.stringify(payload)
			);
		}
	},

	_handleMisplacedCursorAtBeginning: function(ev) {
		// It seems some inputs e.g. GBoard can magically move the cursor from " | " to "|  "
		window.app.console.log('Oh dear, gboard sabotaged our cursor position, fixing');
		// But when we detect the problem only emit a delete when we have one.
		if (ev.inputType && ev.inputType === 'deleteContentBackward')
		{
			this._removeTextContent(1, 0);
			// Having mended it we now get a real backspace on input (sometimes)
			this._ignoreNextBackspace = true;
		}
		else if (this.hasAccessibilitySupport()) {
			this._setCursorPosition(this._getLastCursorPosition());
		}
		if (!this.hasAccessibilitySupport()) {
			this._emptyArea();
		}
	},

	// Backspaces and deletes at the beginning / end are filtered out, so
	// we get a beforeinput, but no input for them. Sometimes we can end up
	// in a state where we lost our leading / terminal chars and can't recover
	_onBeforeInput: function(ev) {
		if (this._map.uiManager.isUIBlocked())
			return;
		this._statusLog('_onBeforeInput [');
		this._ignoreNextBackspace = false;
		if (!this._isSelectionValid()) {
			this._emptyArea();
		}
		// In front of the caret marker the caret is misplaced, as in front of the pre-space.
		else if ((this._isInitialContent() || this._caretMarker) && this._isCursorAtBeginning()) {
			this._handleMisplacedCursorAtBeginning(ev);
		}
		// Firefox is not able to delete the <img> post space. Since no 'input' event is generated,
		// we need to handle a <delete> at the end of the paragraph, here.
		if (window.L.Browser.gecko && this._isCursorAtEnd() && this._deleteHint === 'delete') {
			if (this._map._debug.logKeyboardEvents) {
				window.app.console.log('Sending delete');
			}
			this._removeTextContent(0, 1);
			this._emptyArea();
		}
		this._statusLog('_onBeforeInput ]');
	},

	_isDigit: function(asciiChar) {
		return asciiChar >= 48 && asciiChar <= 57;
	},

	_hasFormulaBarFocus: function() {
		return 	this._map && this._map.formulabar && this._map.formulabar.hasFocus();
	},

	// Fired when text has been entered, *during* and after composing/spellchecking
	_onInput: function(ev) {
		if (this._map.uiManager.isUIBlocked())
			return;
		this._statusLog('_onInput [');
		app.idleHandler.notifyActive();

		if (this._ignoreInputCount > 0) {
			window.app.console.log('ignoring synthetic input ' + this._ignoreInputCount);
			return;
		}

		if (this._deleteHint === '' && ev.inputType) {
			if (ev.inputType === 'deleteContentForward')
				this._deleteHint = 'delete';
			else if (ev.inputType === 'deleteContentBackward')
				this._deleteHint = 'backspace';
		}

		var ignoreBackspace = this._ignoreNextBackspace;
		this._ignoreNextBackspace = false;

		if (this._newlineHint) {
			this._sendNewlineEvent();
			return;
		}

		// We use a different leading and terminal space character
		// to differentiate backspace from delete, then replace the character.
		// A backspace at the start takes the caret marker, when there is one.
		if (!this._hasPreSpace() || (this._caretMarker && !this._hasCaretMarker())) {
			if (this._map._debug.logKeyboardEvents) {
				window.app.console.log('Sending backspace');
			}
			if (!ignoreBackspace)
				this._removeTextContent(1, 0);
			this._emptyArea();
			return;
		}
		if (!this._hasPostSpace()) { // missing trailing space.
			if (this._map._debug.logKeyboardEvents) {
				window.app.console.log('Sending delete');
			}
			this._removeTextContent(0, 1);
			this._emptyArea();
			return;
		}

		var value = this.getValue();
		var content = this.getValueAsCodePoints(value);
		// Note that content is an array of Unicode code points

		// In the android keyboard when you try to erase in an empty area
		// and then enter some character,
		// The first character will likely travel with the cursor,
		// And that is caused because after entering the first character
		// cursor position is never updated by keyboard (I know it is strange)
		// so here we manually correct the position
		if (window.mode.phoneView() && content.length === 1 && this._lastContent.length === 0)
			this._setCursorPosition(1);

		var matchTo = 0;
		var sharedLength = Math.min(content.length, this._lastContent.length);
		while (matchTo < sharedLength && content[matchTo] === this._lastContent[matchTo])
			matchTo++;

		if (this._map._debug.logKeyboardEvents) {
			window.app.console.log('Comparison matchAt ' + matchTo + '\n' +
				'\tnew "' + this.codePointsToString(content) + '" (' + content.length + ')' + '\n' +
				'\told "' + this.codePointsToString(this._lastContent) + '" (' + this._lastContent.length + ')');
		}

		var removeBefore = this._lastContent.length - matchTo;
		var removeAfter = 0;

		if (this._lastContent.length > content.length)
		{
			// Pressing '<space><delete>' can delete our terminal space
			// such that subsequent deletes will do nothing; need to
			// detect and reset in this case.
			if (this._deleteHint === 'delete')
			{
				removeBefore--;
				removeAfter++;
			}
		}

		if (removeBefore > 0 || removeAfter > 0)
			this._removeTextContent(removeBefore, removeAfter);

		var newText = content;
		if (matchTo > 0)
			newText = newText.slice(matchTo);

		this._lastContent = content;

		if (newText.length > 0) {
			this._sendNewText(ev, content, newText);
		}

		// was a 'delete' and we need to reset world.
		if (removeAfter > 0)
			this._emptyArea();

		// special handling for formula bar
		this._finishFormulabarEditing(content, matchTo);

		// special handling for mentions
		if (this._map.getDocType() === 'text') {
			const contentStr = this.codePointsToString(content);
			const newPara = contentStr.length === 1;
			this._map.mention.handleMentionInput(ev, newPara);
		}

		this._statusLog('_onInput ]');
	},

	_sendNewText: function (ev, content, newText) {
		// When the cell formatted as percent, to trig percentage sign addition
		// automatically we send the first digit character as KeyEvent.
		if (this._map.getDocType() === 'spreadsheet' &&
			content.length === 1 && ev.inputType === 'insertText' &&
			this._isDigit(newText) && window.mode.desktopView()) {
			this._sendKeyEvent(newText, this._unoKeyMap[newText], 'input');
		}
		else {
			this._sendText(this.codePointsToString(newText));
		}
	},

	_finishFormulabarEditing: function(content, matchTo) {
		if (this._hasFormulaBarFocus() && content.length) {
			var contentString = this.codePointsToString(content);
			if (contentString[matchTo] === '\n' || contentString.charCodeAt(matchTo) === 13) {
				app.dispatcher.dispatch('acceptformula');
			}
		}
	},

	// Sends the given (UTF-8) string of text to coolwsd, as IME (text composition)
	// messages
	_sendText: function(text) {
		// this._logCharCodeSequence(text);
		this._fancyLog('send-text-to-coolwsd', text);

		// Text typed on a shape made here just now, or on a selected object with text,
		// begins its edit at once, so it is predicted into it.
		if (!app.file.textCursor.visible &&
			!ClassicShapeCreateContext.beginTheEditByTyping(text))
			ClassicPageContext.beginTheEditByTyping(text);

		// Predict the text. Its ticket takes the next number, so send it right after.
		if (cool.canPredictText(text)) {
			RenderManager.predictTextInsert(text);
		}

		// MSIE/Edge cannot compare a string to "\n" for whatever reason,
		// so compare charcode as well
		if (text === '\n' || (text.length === 1 && text.charCodeAt(0) === 13)) {
			this._sendNewlineEvent();
		} else {
			// The composition messages doesn't play well with line breaks inside
			// the composed word (e.g. word and a newline are queued client-side
			// and are sent together), therefore split and send keystrokes accordingly.

			var parts = text.split(/[\n\r]/);
			var l = parts.length;
			for (var i = 0; i < l; i++) {
				if (i !== 0) {
					this._sendKeyEvent(13, 1280);
					if (!this.hasAccessibilitySupport()) {
						this._emptyArea();
					}
				}
				if (parts[i].length > 0) {
					this._sendCompositionEvent(parts[i]);
				}
			}
		}
	},

	// Empties the textarea / contenteditable element.
	// If the browser supports the 'inputType' property on 'input' events, then
	// add empty spaces to the textarea / contenteditable, in order to
	// always catch deleteContentBackward/deleteContentForward input events
	// (some combination of browser + input method don't fire those on an
	// empty contenteditable).
	_emptyArea: function(noSelect) {
		this._statusLog('_emptyArea [');
		this._fancyLog('empty-area');
		const caretBefore = this._caretMarker && this._hasCaret() ? this._getCaretOffset() : null;

		this._ignoreInputCount++;
		// Note: 0xA0 is 160, which is the character code for non-breaking space:
		// https://www.fileformat.info/info/unicode/char/00a0/index.htm

		// Using normal spaces would make FFX/Gecko collapse them into an
		// empty string.
		// FIXME: is that true !? ...

		// window.app.console.log('Set old/lastContent to empty');
		this._lastContent = [];
		if (this.hasAccessibilitySupport()) {
			this._setLastCursorPosition(0);
		}

		this.resetContent();

		// avoid setting the focus keyboard
		if (!noSelect && document.getElementById(this._textArea.id)) {
			this._setCursorPosition(0);
			if (this._hasWorkingSelectionStart === undefined)
				this._hasWorkingSelectionStart = (this._getSelectionStart() === 0);
		}
		if (caretBefore)
			this._keepCaretOnScreen(caretBefore);

		this._fancyLog('empty-area-end');
		this._statusLog('_emptyArea ]');
		this._ignoreInputCount--;
	},

	_onCompositionStart: function(/*ev*/) {
		this._isComposing = true;
	},

	// Handled only in legacy situations ('input' events with an inputType
	// property are preferred).
	_onCompositionUpdate: function(ev) {
		app.idleHandler.notifyActive();
		this._onInput(ev);
	},

	// Chrome doesn't fire any "input/insertCompositionText" with "isComposing" set to false.
	// Instead , it fires non-standard "textInput" events, but those can be tricky
	// to handle since Chrome also fires "input/insertText" events.
	// The approach here is to use "compositionend" events *only in Chrome* to mark
	// the composing text as committed to the text area.
	_onCompositionEnd: function(ev) {
		app.idleHandler.notifyActive();
		this._isComposing = false;
		if (ev.data && ev.data.charCodeAt(ev.data.length-1) === 10) // 10 === charCode('\n')
			this._newlineHint = true;
		if (this.hasAccessibilitySupport()) {
			if (!this._isWrappedBySpan()) {
				this._restoreSpanWrapper();
			}
		}
		this._onInput(ev);
		if (this.hasAccessibilitySupport()) {
			this._updateFocusedParagraph();
		}
	},

	_onPress: function() {
		this._lastPressTime = Date.now();
	},

	// Called when the user goes back to a word to spellcheck or replace it,
	// on a timeout.
	// Very difficult to handle right now, so the strategy is to panic and
	// empty the text area.
	_abortComposition: function(ev) {
		this._fancyLog('abort-composition', ev.type);
		if (this._isComposing)
			this._isComposing = false;
		if (this.hasAccessibilitySupport()) {
			this._isLeftRightArrow = 0;
			this._updateFocusedParagraph();
			this._requestFocusedParagraph();
		} else {
			this._emptyArea(document.activeElement !== this._textArea);
		}
	},

	_handleKeyDownForPopup: function (ev, id) {
		var popup = window.L.DomUtil.get(id);
		if (popup) {
			const entries = document.querySelectorAll('#' + id + ' span.ui-treeview-cell');
			if (ev.key === 'ArrowDown') {
				const initialFocusElement = entries[0];
				if (initialFocusElement) {
					initialFocusElement.tabIndex = 0;
					initialFocusElement.focus();
					ev.preventDefault();
					ev.stopPropagation();
				}
			} else if (ev.key === 'Enter' && entries.length === 1) {
					const event = new KeyboardEvent('keydown', {
						key: 'Enter',
						bubbles: true,
						cancelable: true,
					});
					entries[0].dispatchEvent(event);
					ev.preventDefault();
					ev.stopPropagation();
			} else if (ev.key === 'ArrowLeft' || ev.key === 'ArrowRight' ||
				ev.key === 'ArrowUp' || ev.key === 'Home' ||
				ev.key === 'End' || ev.key === 'PageUp' ||
				ev.key === 'PageDown' || ev.key === 'Enter' ||
				ev.key === 'Escape' || ev.key === 'Control' ||
				ev.key === 'Tab') {

				if (id === 'mentionPopup')
					this._map.mention.closeMentionPopup(false);
				else if (id === 'formulaautocompletePopup')
					this._map.fire('closepopup');
			}
		}
		return popup;
	},

	_onKeyDown: function(ev) {
		if (this._map.uiManager.isUIBlocked())
			return;

		this._a11yFocusTime = 0;

		if (ev.keyCode === 8)
			this._deleteHint = 'backspace';
		else if (ev.keyCode === 46)
			this._deleteHint = 'delete';
		else {
			this._deleteHint = '';
		}
		this._newlineHint = ev.keyCode === 13;
		this._linebreakHint = this._newlineHint && ev.shiftKey;

		// In Firefox 117 up to 120 no copy/cut input event is emitted when CTRL+C/X is pressed
		// with no selection in a text element with contenteditable='true'. Since no copy/cut event
		// is emitted, Clipboard.copy/cut is never invoked. So we need to emit it manually.
		// To be honest it seems a Firefox bug. We need to check if they fix it in later version.
		if (!this.hasAccessibilitySupport() && !window.L.Browser.win &&
			window.L.Browser.gecko && window.L.Browser.geckoVersion >= '117.0' && window.L.Browser.geckoVersion <= '120.0' &&
			ev.ctrlKey && window.getSelection().isCollapsed) {
			if (ev.key === 'c') {
				document.execCommand('copy');
			}
			else if (ev.key === 'x') {
				document.execCommand('cut');
			}
		}

		if (this.hasAccessibilitySupport()) {
			if (!app.file.textCursor.visible &&
				((this._hasAnySelection && !this._isEditingInSelection && this._map.getDocType() !== 'spreadsheet') ||
				(!this._hasAnySelection && this._map.getDocType() === 'presentation'))) {
				// A Cypress test types with this filter off, unless it loads the document with
				// a11ykeyfilter=true.
				if (!window.L.Browser.cypressTest ||
					window.coolParams.get('a11ykeyfilter') === 'true') {
					var allowedKeyEvent =
						this._map.keyboard.allowedKeyCodeWhenNotEditing[ev.keyCode] ||
						ev.ctrlKey ||
						ev.altKey ||
						(this._newlineHint && ev.shiftKey);
					if (!allowedKeyEvent) {
						window.console.log('TextInput._onKeyDown: any input default prevented since no shape editing is active.');
						ev.preventDefault();
					}
				}
			}
			// In order to allow screen reader to track caret navigation properly even if there is some connection delay
			// default behaviour for Left/Right arrow key press is no more prevented in Map.Keyboard._handleKeyEvent,
			// Here we set _isLeftRightArrow flag and handle some special cases.
			else {
				this._isLeftRightArrow = 0;
				if (ev.key === 'ArrowLeft') {
					this._isLeftRightArrow = -1;
				} else if (ev.key === 'ArrowRight') {
					this._isLeftRightArrow = 1;
				}

				// If we are at paragraph begin/end and left/right arrow is pressed, we need to prevent default behaviour
				if (this._isLeftRightArrow) {
					app.timerRegistry.clearTimeout(this._onNavigationEndTimeout);
					if (!this._isSelectionValid() || this._isComposing ||
						(this._isLeftRightArrow > 0 && this._isCursorAtEnd()) ||
						(this._isLeftRightArrow < 0 && this._isCursorAtStart())) {
						this._log('_onKeyDown: preventDefault');
						ev.preventDefault();
					}
				}

				if (this._isLeftRightArrow) {
					if (this._listPrefixLength > 0) {
						var cursorPosition = this._getSelectionEnd();
						// a plain Left after an image anchored at the prefix steps over it first
						const plain = !ev.shiftKey && !ev.ctrlKey && !ev.altKey && !ev.metaKey;
						if (cursorPosition === this._listPrefixLength && this._isLeftRightArrow < 0
							&& !(plain && this._countAnchoredImagesBeforeCaret(cursorPosition))) {
							// if caret is at begin of list entry content: "1. |Item 1" and shift+left arrow is pressed,
							// then caret is moved at the end of previous paragraph, if any; or it's not moved at all
							// if we are at the document beginning; so we only need to prevent default behaviour
							ev.preventDefault();
							if (!ev.shiftKey) {
								// when shift is not pressed, caret is moved ahead of list prefix: "|1. Item 1",
								// selection is cleared, if any
								this._updateCursorPosition(0);
							}
						}
						// if caret is ahead of list prefix: "|1. Item 1" and right arrow is pressed, with or without shift,
						// caret is moved at begin of list entry content: "1. |Item 1", nothing is selected
						if (cursorPosition === 0 && this._isLeftRightArrow > 0) {
							ev.preventDefault();
							this._updateCursorPosition(this._listPrefixLength);
						}
					}

					// When left/right arrow is pressed and text is selected, selection is cleared
					// and caret needs to be moved by one char left/right.
					// However, for an editable div the behaviour is different:
					// - when left arrow is pressed caret moves at start of previously selected text
					// - when right arrow is pressed caret moves at end of previously selected text
					// So we need to prevent default behaviour and simulate the same behaviour that occurs in LibreOffice.
					if (!ev.shiftKey) {
						var selection = window.getSelection();
						if (!selection.isCollapsed) {
							// The case where a left arrow is pressed with caret at the beginning of a list entry content
							// is already handled earlier.
							if (!(this._listPrefixLength > 0 &&
								this._lastCursorPosition === this._listPrefixLength && this._isLeftRightArrow < 0)) {
								this._log('_onKeyDown: pressed left/right arrows with selected text');
								ev.preventDefault();
								var pos = this._lastCursorPosition + this._isLeftRightArrow;
								// _updateCursorPosition takes care to normalize pos value
								this._updateCursorPosition(pos);
							}
						}
					}
				}
			}
		}

		// We want to open drowdown menu when cursor is above a dropdown content control.
		if (ev.key === ' ' || ev.key === 'Enter') {
			if (this._map['stateChangeHandler'].getItemValue('.uno:ContentControlProperties') === 'enabled') {
				if (app.sectionContainer.doesSectionExist(app.CSections.ContentControl.name)) {
					var section = app.sectionContainer.getSectionWithName(app.CSections.ContentControl.name);
					if (section.sectionProperties.dropdownSection)
						section.sectionProperties.dropdownSection.onClick(null, ev);
				}
			}
		}

		if (ev.altKey && ev.code === 'KeyC') {
			// We want to focus on the comment menu if a comment is currently shown in Writer or Calc.
			// This is the key combination (Alt+C or Alt+Shift+C) for focusing on the comment menu.

			// On Calc, first press opens the comment, second press focuses on it.
			section = app.sectionContainer.getSectionWithName(app.CSections.CommentList.name);
			if (section) {
				if (section.sectionProperties.selectedComment) {
					var id = section.sectionProperties.selectedComment.sectionProperties.menu.id;
					var element = document.getElementById(id);
					if (element)
						element.focus();
				}
				else if (this._map._docLayer._docType === 'spreadsheet') {
					if (section.sectionProperties.calcCurrentComment !== null)
						section.sectionProperties.calcCurrentComment.show();
				}
			}
		}

		this._handleKeyDownForPopup(ev, 'mentionPopup');
		this._handleKeyDownForPopup(ev, 'formulaautocompletePopup');
	},

	// Check arrow keys on 'keyup' event; using 'ArrowLeft' or 'ArrowRight'
	// shall empty the textarea, to prevent FFX/Gecko from ever not having
	// whitespace around the caret.
	// Across browsers, arrow up/down / home / end would move the caret to
	// the beginning/end of the textarea/contenteditable.
	_onKeyUp: function(ev) {
		if (this._map.uiManager.isUIBlocked())
			return;

		app.idleHandler.notifyActive();
		if (!this.hasAccessibilitySupport() && !this._isComposing &&
			(ev.key === 'ArrowLeft' || ev.key === 'ArrowRight' ||
			ev.key === 'ArrowUp' || ev.key === 'ArrowDown' ||
			ev.key === 'Home' || ev.key === 'End' ||
			ev.key === 'PageUp' || ev.key === 'PageDown' ||
			ev.key === 'Escape')) {
			this._emptyArea();
		}

		if (this.hasAccessibilitySupport()) {
			if (ev.key === 'ArrowLeft' || ev.key === 'ArrowRight') {
				app.timerRegistry.clearTimeout(this._onNavigationEndTimeout);
				this._onNavigationEndTimeout = app.timerRegistry.setTimeout('a11y-navigation-end',
					function () {
						if (this._isLeftRightArrow) {
							this._isLeftRightArrow = 0;
							this._updateFocusedParagraph();
						}
						// after a report held back until now
						if (this._anchoredImageStop && this._anchoredImageStop.fromRight)
							this._anchoredImageStop = null;
					}.bind(this), 1000);
			}
			else if (ev.key === 'Shift') {
				if (this._isLeftRightArrow/* && this._remotePosition !== undefined*/) {
					this._isLeftRightArrow = 0;
					this._updateFocusedParagraph();
				}
			}
		}
	},

	// Used in the deleteContentBackward for deleting multiple characters with a single
	// message.
	// Will remove characters from the queue first, if there are any.
	_removeTextContent: function(before, after) {
		if (this._map._debug.logKeyboardEvents) {
			window.app.console.log('Remove ' + before + ' before, and ' + after + ' after');
		}

		// Predict the deletion. Its ticket takes the next number, so send it right after.
		RenderManager.predictTextDelete(before, after);

		this._followMyCursor();

		const windowId = app.map._docLayer._formID !== null ? app.map._docLayer._formID : this._map.getWinId();

		/// TODO: rename the event to 'removetextcontent' as soon as coolwsd supports it
		/// TODO: Ask Marco about it
		app.socket.sendMessage(
			cool.InputSequence.stamp(
				'removetextcontext id=' + windowId +
				' before=' + before +
				' after=' + after
			)
		);
	},

	_followMyCursor: function() {
		if (this._map && this._map.userList)
		this._map.userList.followUser(this._map._docLayer._getViewId());
	},

	// Tiny helper - encapsulates sending a 'textinput' websocket message.
	// sends a pair of "input" for a composition update pair with an "end"
	_sendCompositionEvent: function(text) {
		// this._logCharCodeSequence(text);

		// We want to trigger auto-correction, but not if we may
		// have to delete a count of characters in the future,
		// which is specific to crazy mobile keyboard / IMEs:
		if (!window.mode.phoneView() && !window.mode.tabletView() &&
			this._autoCorrectChars[text])
		{
			let codes;

			if (app.calc.decimalSeparator && this._map.numPadDecimalPressed) { // decimalSeparator is set only for Calc.
				this._map.numPadDecimalPressed = false;
				codes = this._autoCorrectChars[app.calc.decimalSeparator];
			}
			else codes = this._autoCorrectChars[text];

			this._sendKeyEvent(codes[0], codes[1], 'input');
			this._sendKeyEvent(codes[2], codes[3], 'up');
		}
		else
		{
			var encodedText = encodeURIComponent(text);
			var winId = this._map.getWinId();
			this._followMyCursor();
			app.socket.sendMessage(
				cool.InputSequence.stamp('textinput id=' + winId + ' text=' + encodedText));
		}
	},

	// Tiny helper - encapsulates sending a 'key' or 'windowkey' websocket message
	// "type" can be "input" (default) or "up"
	_sendKeyEvent: function(charCode, unoKeyCode, type) {
		this._followMyCursor();
		if (!type) {
			type = 'input';
		}
		if (this._map.editorHasFocus() || this._hasFormulaBarFocus()) {
			app.socket.sendMessage(
				cool.InputSequence.stamp(
					'key type=' + type + ' char=' + charCode + ' key=' + unoKeyCode
				) + '\n'
			);
		} else {
			app.socket.sendMessage(
				cool.InputSequence.stamp(
					'windowkey id=' +
					this._map.getWinId() +
					' type=' +
					type +
					' char=' +
					charCode +
					' key=' +
					unoKeyCode
				) + '\n'
			);
		}
	},

	_sendNewlineEvent: function() {
		// The composition messages doesn't play well with just a line break,
		// therefore send a keystroke.
		var unoKeyCode = this._linebreakHint ? 5376 : 1280;
		// Predict the break. Its ticket takes the next number, so send the key right after.
		if (!this._linebreakHint)
			RenderManager.predictParagraphBreak();
		this._sendKeyEvent(13, unoKeyCode);
		this._newlineHint = false;
		if (this.hasAccessibilitySupport()) {
			var pos = this._getLastCursorPosition();
			var empty = this._lastContent.length === 0;
		}
		this._emptyArea();
		if (this.hasAccessibilitySupport()) {
			this._setSelectionFlag(false);
			if (pos === 0 && !empty)
				this._requestFocusedParagraph();
		}
	},

	_onCursorHandlerDragEnd: function(ev) {
		var cursorPos = this._map._docLayer._internToTwips(ev.target.getIntern());
		this._map._docLayer._postMouseEvent('buttondown', cursorPos.x, cursorPos.y, 1, 1, 0);
		this._map._docLayer._postMouseEvent('buttonup', cursorPos.x, cursorPos.y, 1, 1, 0);
	},

	_setCursorPosition: function(pos) {
		try {
			this._setSelectionRange(pos, pos);
		} catch (err) {
			// old firefox throws an exception on start.
		}
	},

	setSwitchedToEditMode: function() {
		if (this.hasAccessibilitySupport()) {
			this._justSwitchedToEditMode = true;
		}
	},

	_updateInputMode: function() {
		if (!this._textArea)
			return;
		if (!window.keyboard.guessOnscreenKeyboard())
			this._textArea.removeAttribute('inputmode');
		else
			this._textArea.setAttribute('inputmode', this._acceptInput ? 'text' : 'none');
	},

	_setAcceptInput: function(accept) {
		if (window.L.Browser.cypressTest && this._textArea) {
			// This is used to track whether we *intended*
			// the keyboard to be visible or hidden.
			// There is no way track the keyboard state
			// programmatically, so the next best thing
			// is to track what we intended to do.
			this._textArea.setAttribute('data-accept-input', accept);
		}
		if (!this.hasAccessibilitySupport()) {
			this._acceptInput = accept;
		}
		else if (this._acceptInput !== accept) {
			this._acceptInput = accept;
			if (this._justSwitchedToEditMode && accept && this._isInitialContent()) {
				// We need to make the paragraph at the cursor position focused in core
				// so its content is sent to the editable area.
				this._justSwitchedToEditMode = false;
				if (this._map._docLayer && app.file.textCursor.visible) {
					window.app.console.log('A11yTextInput._setAcceptInput: going to emit a synthetic click after switching to edit mode.');
					let center = app.file.textCursor.rectangle.center;
					center[0] = Math.round(center[0]);
					center[1] = Math.round(center[1]);
					this._map._docLayer._postMouseEvent('buttondown', center[0], center[1], 1, 1, 0);
					this._map._docLayer._postMouseEvent('buttonup', center[0], center[1], 1, 1, 0);
				}
			}
		}
		this._updateInputMode();
	},

	_hasPreSpace: function() {
		var child = this._textArea.firstChild;
		return child && child.id === 'pre-space';
	},

	_hasPostSpace: function() {
		var child = this._textArea.lastChild;
		return child && child.id === 'post-space';
	},

	_isInitialContent: function() {
		var children = this._textArea.childNodes;
		if (this._caretMarker)
			return children.length === 3 && this._hasPreSpace() && this._hasPostSpace()
				&& children[1].nodeType === Node.TEXT_NODE && children[1].data === this._caretMarker;
		return children.length === 2 && this._hasPreSpace() && this._hasPostSpace();
	},

	// the line break that an empty paragraph's element holds, see A11yTextInput
	_getEmptyParagraphLine: function() {
		return null;
	},

	// The text node after the pre-space starts with the caret marker.
	_hasCaretMarker: function() {
		const first = this._textArea.childNodes[1];
		return !!first && first.nodeType === Node.TEXT_NODE && first.data.startsWith(this._caretMarker);
	},

	_caretMarkerNode: function() {
		return this._caretMarker && this._hasPreSpace() && this._hasCaretMarker()
			? this._textArea.childNodes[1] : null;
	},

	_isCursorAtBeginning: function() {
		var selection = window.getSelection();
		return selection.isCollapsed && this._getSelectionStart() === -1;
	},

	_isSelectionValid: function() {
		return typeof this._getSelectionStart() === 'number' && typeof this._getSelectionEnd() === 'number';
	},

	_isCursorAtStart: function() {
		var selection = window.getSelection();
		return selection.isCollapsed && this._getSelectionStart() === 0;
	},

	_isCursorAtEnd: function() {
		var selection = window.getSelection();
		return selection.isCollapsed && this._getSelectionEnd() === this.getPlainTextContent().length;
	},

	// When the cursor is on a text node return the position wrt. the whole plain text content
	// When the cursor is on a pre- / post-space node return -1 / -2
	// When the cursor is between elements of the content, e.g. beside an image, return the
	// position of the text after it
	// Otherwise return undefined
	_getSelection: function(isStart) {
		var selection = window.getSelection();
		var node, offset;
		if (isStart) {
			node = selection.anchorNode;
			offset = selection.anchorOffset;
		} else {
			node = selection.focusNode;
			offset = selection.focusOffset;
		}

		if (!node)
			return;
		if (node.id === 'pre-space')      // cursor position: <div><img>|</img> ... <img></img></div>
			return -1;
		if (node.id === 'post-space')     // cursor position: <div><img></img> ... <img>|</img></div>
			return -2;
		if (node.id === this._textArea.id) {
			if (this._hasPreSpace()) {
				if (offset === 0)         // cursor position: <div>|<img></img> ... <img></img></div>
					return -1;
				else if (offset === 1)    // cursor position: <div><img></img>| ... <img></img></div>
					return this._caretMarker ? -1 : 0; // in front of the caret marker
			} else if (this._hasPostSpace()) {
				if (offset === node.childNodes.length)    // cursor position: <div><img></img> ... <img></img>|</div>
					return -2;
			}
		}
		// in a caret stop: before it
		if (this._isCaretStop(node.parentNode)) {
			offset = Array.prototype.indexOf.call(node.parentNode.parentNode.childNodes,
				node.parentNode);
			node = node.parentNode.parentNode;
		}
		const markerNode = this._caretMarkerNode();
		if (node.nodeType !== Node.TEXT_NODE) {
			// beside an image the caret is between elements: count the text before it
			if ((node === this._textArea && !markerNode) || !this._textArea.contains(node))
				return;
			const before = document.createRange();
			before.setStart(this._textArea, 0);
			before.setEnd(node, offset);
			if (markerNode && !before.toString().startsWith(this._caretMarker))
				return -1; // in front of the caret marker
			return this._getTextLength(before);
		}

		const walker = this._createTextWalker();
		var currentNode = walker.nextNode();
		var pos = 0;
		while (currentNode) {
			const markerLength = currentNode === markerNode ? 1 : 0;
			if (currentNode === node) {
				return offset < markerLength ? -1 : pos + offset - markerLength;
			}
			pos += currentNode.textContent.length - markerLength;
			currentNode = walker.nextNode();
		}
	},

	_getSelectionStart: function() {
		return this._getSelection(true);
	},

	_getSelectionEnd: function() {
		return this._getSelection(false);
	},

	// set the selection range
	// start/end refer to the string represented by the whole plain text content
	// it's not possible to set range start/end position at <img> delimiters
	_setSelectionRange: function(start, end) {
		// Putting the selection inside the contenteditable focuses it, so a
		// cursor update must not run while the keyboard is on another widget.
		const active = document.activeElement;
		if (active && active !== document.body && active !== this._textArea &&
			!this._textArea.contains(active))
			return;
		// With an on-screen keyboard, focus on nothing is how focus() keeps the keyboard down.
		if ((!active || active === document.body) && window.keyboard.guessOnscreenKeyboard())
			return;

		this._statusLog('_setSelectionRange [');
		var selection = window.getSelection();
		selection.removeAllRanges();
		var range = document.createRange();

		// The empty editable holds no text, or the caret marker alone, and the caret goes after it.
		if (this._isInitialContent()) {
			if (this._caretMarker)
				range.setStart(this._textArea.childNodes[1], 1);
			else
				range.setStart(this._textArea, 1);
			range.collapse(true);
			selection.addRange(range);
			this._statusLog('_setSelectionRange ]');
			return;
		}

		// Normalize input parameters
		var l = this.getPlainTextContent().length;
		if (start < 0)
			start = 0;
		if (end < 0)
			end = 0;
		if (start > l)
			start = l;
		if (end > l)
			end = l;
		const backward = start > end;
		if (backward) {
			var t = start;
			start = end;
			end = t;
		}
		var msg = '_setSelectionRange:\n' +
			'    start: ' + start + ', end: ' + end +'\n';

		// the character of an image or a checkbox is not editable: the caret goes beside it
		const textArea = this._textArea;
		const getUnit = function(node) {
			let unit = null;
			for (let element = node.parentNode.closest('[contenteditable="false"]');
				element && element !== textArea && textArea.contains(element);
				element = element.parentNode.closest('[contenteditable="false"]'))
				unit = element;
			return unit;
		};
		const getPositionOutsideUnit = function(node, offset) {
			const unit = getUnit(node);
			if (!unit)
				return [node, offset];
			const index = Array.prototype.indexOf.call(unit.parentNode.childNodes, unit);
			return [unit.parentNode, offset > 0 ? index + 1 : index];
		};
		var startContainer = null;
		let endContainer = null;
		let lastNode = null;
		const walker = this._createTextWalker();
		var currentNode = walker.nextNode(); // first text node in <div>
		var pos = 0;
		const markerNode = this._caretMarkerNode();
		// walker iterates over text nodes only
		while (currentNode) {
			msg += '    current node: ' + currentNode + ', text content: "' + currentNode.textContent + '"\n';
			// the caret marker is not part of the plain text
			const markerLength = currentNode === markerNode ? 1 : 0;
			var len = currentNode.textContent.length - markerLength;
			msg += '    pos: ' + pos + ', len: ' + len +'\n';
			// after an image or a checkbox, the offset belongs to the text that follows it
			const inUnit = getUnit(currentNode) !== null;
			if (!startContainer && (start < pos + len || (start === pos + len && !inUnit))) {
				startContainer = currentNode;
				range.setStart(...getPositionOutsideUnit(currentNode, start - pos + markerLength));
				msg += '    current node set as start: offset: ' + (start - pos) + '\n';
			}
			// The range end is set only after the range start has been set.
			if (startContainer && (end < pos + len || (end === pos + len && !inUnit))) {
				endContainer = currentNode;
				range.setEnd(...getPositionOutsideUnit(currentNode, end - pos + markerLength));
				msg += '    current node set as end:   offset: ' + (end - pos) + '\n';
				break;
			}
			lastNode = currentNode;
			pos += len;
			currentNode = walker.nextNode();
		}
		// an image or a checkbox ends the paragraph: the caret goes after it
		if (!startContainer && lastNode)
			range.setStart(...getPositionOutsideUnit(lastNode, lastNode.textContent.length));
		if (!endContainer && lastNode)
			range.setEnd(...getPositionOutsideUnit(lastNode, lastNode.textContent.length));
		// no text node: before an empty paragraph's line break, else after the pre-space
		// as at the start
		const line = !startContainer && !lastNode ? this._getEmptyParagraphLine() : null;
		if (line) {
			range.setStartBefore(line);
			range.setEndBefore(line);
		} else if (!startContainer && !lastNode) {
			const offset = Math.min(1, this._textArea.childNodes.length);
			range.setStart(this._textArea, offset);
			range.setEnd(this._textArea, offset);
		}

		if (start === end)
			this._placeBesideAnchoredImages(range, start);
		else
			this._removeCaretStops(null);

		// Get the selection object and add the range to it
		if (backward) // the caret at the start
			selection.setBaseAndExtent(range.endContainer, range.endOffset, range.startContainer,
				range.startOffset);
		else
			selection.addRange(range);
		window.console.log(msg);
		this._statusLog('_setSelectionRange ]');
	},

	// the images anchored to the text at pos, in their order
	_getAnchoredImagesAt: function(pos) {
		return [...this._textArea.querySelectorAll('[data-anchored="true"]')].filter((image) => {
			const before = document.createRange();
			before.setStart(this._textArea, 0);
			before.setEndBefore(image);
			return this._getTextLength(before) === pos;
		});
	},

	// the objects anchored where the caret is, and one anchored as a character on each side of
	// it, first those a reader reads from the caret on: {name, objectName, kind}
	getAnchoredObjectsAtCaret: function() {
		const selection = window.getSelection();
		if (!selection.rangeCount || !selection.isCollapsed
			|| !this._textArea.contains(selection.anchorNode))
			return [];
		const pos = this._getSelectionEnd();
		const nodes = this._textArea.querySelectorAll('[data-object-name]');
		const images = [...nodes].filter((image) => {
			const before = document.createRange();
			before.setStart(this._textArea, 0);
			before.setEndBefore(image);
			const start = this._getTextLength(before);
			return start === pos || (!image.dataset.anchored && start === pos - 1);
		});
		// the caret may stop among the images anchored at one position
		const caret = selection.getRangeAt(0);
		const ahead = images.filter((image) => caret.comparePoint(image, 0) >= 0);
		const behind = images.filter((image) => caret.comparePoint(image, 0) < 0);
		return ahead.concat(behind).map((image) => ({
			name: image.getAttribute('aria-label'),
			objectName: image.dataset.objectName,
			kind: image.dataset.kind,
		}));
	},

	// one document position for the images at pos and the text: the caret goes before them,
	// after them when it came from the right or leapt, or to the stop it stepped to
	_placeBesideAnchoredImages: function(range, pos) {
		const images = this._getAnchoredImagesAt(pos);
		if (!images.length) {
			this._anchoredImageStop = null; // the caret left it
			this._removeCaretStops(null);
			return;
		}
		const index = this._chooseAnchoredImageStop(pos, images);
		this._anchoredImageStop = { pos: pos, index: index, count: images.length };
		this._setRangeAmongAnchoredImages(range, images, index);
	},

	_chooseAnchoredImageStop: function(pos, images) {
		const stop = this._anchoredImageStop;
		if (stop && stop.pos === pos)
			return Math.min(stop.index, images.length);
		if (stop && stop.fromRight)
			return images.length;
		if (!this._caretLeapt || !this._usesCaretStops())
			return 0;
		// a reader reads a stop's character apart from the line
		const after = this._getTextStartingAfter(images[images.length - 1]);
		return after && !this._getTextEndingBefore(images[0]) ? images.length : 0;
	},

	// of the images anchored at pos
	_countAnchoredImagesBeforeCaret: function(pos) {
		const selection = window.getSelection();
		if (!selection.rangeCount)
			return 0;
		const caret = selection.getRangeAt(0);
		return this._getAnchoredImagesAt(pos).filter((image) => {
			return caret.comparePoint(image, 0) < 0;
		}).length;
	},

	// over an image anchored at the caret, which has no document position of its own
	stepOverAnchoredImage: function(step) {
		const selection = window.getSelection();
		if (!selection.isCollapsed || !selection.rangeCount || !this.hasFocus())
			return false;
		const pos = this._getSelectionStart();
		if (typeof pos !== 'number' || pos < 0)
			return false;
		const images = this._getAnchoredImagesAt(pos);
		const index = this._countAnchoredImagesBeforeCaret(pos) + step;
		if (!images.length || index < 0 || index > images.length)
			return false;
		this._selectAmongAnchoredImages(images, index);
		this._anchoredImageStop = { pos: pos, index: index, count: images.length };
		return true;
	},

	// so that the browser deletes the character beyond them, as the document does
	moveCaretPastAnchoredImages: function(forward) {
		const selection = window.getSelection();
		if (!selection.isCollapsed || !selection.rangeCount)
			return;
		const pos = this._getSelectionStart();
		if (typeof pos !== 'number' || pos < 0)
			return;
		const images = this._getAnchoredImagesAt(pos);
		if (images.length)
			this._selectAmongAnchoredImages(images, forward ? images.length : 0, !forward);
	},

	_selectAmongAnchoredImages: function(images, index, deleting) {
		const range = document.createRange();
		this._setRangeAmongAnchoredImages(range, images, index, deleting);
		const selection = window.getSelection();
		selection.removeAllRanges();
		selection.addRange(range);
	},

	// collapsed after index of the images; for deleting, outside any caret stop
	_setRangeAmongAnchoredImages: function(range, images, index, deleting) {
		// Firefox reports a caret move only in a text node
		const text = index === 0 ? this._getTextEndingBefore(images[0]) : null;
		let stop = null;
		if (text) {
			range.setStart(text, text.length);
		} else if (index === 0 && !deleting && this._usesCaretStops()) {
			stop = this._getCaretStopBefore(images[0]);
			range.setStart(stop.firstChild, stop.firstChild.length);
		} else if (index === 0) {
			range.setStartBefore(images[0]);
		} else {
			range.setStartAfter(images[index - 1]);
		}
		range.collapse(true);
		this._removeCaretStops(stop);
	},

	// the text node ending right before node, in plain formatting only: the end of a link's text
	// is the end of the link's line for Orca
	_getTextEndingBefore: function(node) {
		let last = node.previousSibling;
		while (last && last.nodeType === Node.ELEMENT_NODE && this._isPlainFormattingSpan(last)
			&& !this._isCaretStop(last))
			last = last.lastChild;
		return last && last.nodeType === Node.TEXT_NODE && last.length ? last : null;
	},

	// the text node starting right after node, in plain formatting only
	_getTextStartingAfter: function(node) {
		let first = node.nextSibling;
		while (first && first.nodeType === Node.ELEMENT_NODE
			&& this._isPlainFormattingSpan(first))
			first = first.firstChild;
		return first && first.nodeType === Node.TEXT_NODE && first.length ? first : null;
	},

	// a span with no accessible object of its own
	_isPlainFormattingSpan: function(element) {
		return element.tagName === 'SPAN'
			&& [...element.attributes].every((attribute) => attribute.name === 'class');
	},

	// where _setRangeAmongAnchoredImages puts it before the images
	_isCaretPlacedBeforeAnchoredImages: function(images) {
		const selection = window.getSelection();
		if (!selection.rangeCount)
			return false;
		const caret = selection.getRangeAt(0);
		const node = caret.startContainer;
		if (this._isCaretStop(node.parentNode))
			return node.parentNode.nextSibling === images[0];
		const text = this._getTextEndingBefore(images[0]);
		if (!text) { // before the element, outside any link
			return !this._usesCaretStops() && node.childNodes[caret.startOffset] === images[0];
		}
		return node === text && caret.startOffset === text.length;
	},

	// other browsers report a caret move before an element too
	_usesCaretStops: function() {
		return window.L.Browser.gecko;
	},

	// a zero-width space right before the image, which no document position has
	_getCaretStopBefore: function(image) {
		const previous = image.previousSibling;
		if (this._isCaretStop(previous) && previous.firstChild)
			return previous;
		const stop = document.createElement('span');
		stop.className = 'caret-stop';
		stop.textContent = '​'; // ZERO WIDTH SPACE
		image.before(stop);
		return stop;
	},

	_isCaretStop: function(node) {
		return !!node && node.nodeType === Node.ELEMENT_NODE
			&& node.classList.contains('caret-stop');
	},

	// all caret stops but except; an emptied one goes with the elements kept for the reader
	_removeCaretStops: function(except) {
		for (const stop of this._textArea.querySelectorAll('.caret-stop')) {
			if (stop !== except && stop.firstChild)
				stop.remove();
		}
	},

	// before the caret stop holding the caret, so that no key moves the caret over its character
	leaveCaretStop: function() {
		const selection = window.getSelection();
		const node = selection.rangeCount ? selection.getRangeAt(0).startContainer : null;
		if (selection.isCollapsed && node && this._isCaretStop(node.parentNode)) {
			const range = document.createRange();
			range.setStartBefore(node.parentNode);
			range.collapse(true);
			selection.removeAllRanges();
			selection.addRange(range);
		}
		this._removeCaretStops(null);
	},

	// the text nodes of the editable, but for caret stops
	_createTextWalker: function() {
		return document.createTreeWalker(this._textArea, NodeFilter.SHOW_TEXT, {
			acceptNode: (node) => this._isCaretStop(node.parentNode)
				? NodeFilter.FILTER_REJECT : NodeFilter.FILTER_ACCEPT,
		});
	},

	// the length of the text in range, but for caret stops and the caret marker
	_getTextLength: function(range) {
		const stops = [...this._textArea.querySelectorAll('.caret-stop')].filter((stop) => {
			const text = stop.firstChild;
			return text && range.isPointInRange(text, 0) && range.isPointInRange(text, text.length);
		});
		const marker = this._caretMarkerNode();
		const markerLength = marker && range.isPointInRange(marker, 0)
			&& range.isPointInRange(marker, 1) ? 1 : 0;
		return range.toString().length - stops.length - markerLength;
	},

	_logCharCodeSequence: function(text) {
		var s = '[';
		for (var ii = 0; ii < text.length; ++ii) {
			if (ii > 0)
				s = s + ',';
			s = s + '0x' + text.charCodeAt(ii).toString(16);
		}
		s = s + ']';
		window.app.console.log('L.' + this._className + '._sendText: ' + s);
	},

	_log: function(msg) {
		if (!this._isDebugOn)
			return;
		window.app.console.log(msg);
	},

	_statusLog: function(header) {
		if (!this._isDebugOn)
			return;

		var msg = this._className + ' ' + header + '\n';
		msg += '  _lastContent: ' + this._lastContent  +'\n';
		msg += '  _lastContent: >' + this.codePointsToString(this._lastContent) + '<\n';
		if (this.hasAccessibilitySupport()) {
			msg += '  _remotePosition: ' + this._remotePosition + '\n';
			msg += '  _lastCursorPosition: ' + this._getLastCursorPosition() + '\n';
			msg += '  _lastSelectionStart: ' + this._lastSelectionStart + '\n';
			msg += '  _lastSelectionEnd: ' + this._lastSelectionEnd + '\n';
			msg += '  _hasSelection: ' + this._hasSelection + '\n';
		}
		msg += '  SelectionStart: ' + this._getSelectionStart() + '\n';
		msg += '  SelectionEnd: ' + this._getSelectionEnd() + '\n';
		msg += '  active element: ' + document.activeElement +'\n';
		msg += '  _isComposing: ' + this._isComposing + '\n';
		var textArea = this._textArea;
		msg += '  editable element: ' + '\n';
		msg += '    innerHTML: >' +  textArea.innerHTML + '<\n';
		msg += '    innerText: >' +  textArea.innerText + '<\n';
		msg += '    textContent: >' +  textArea.textContent + '<\n';
		msg += '    has focus: ' + (textArea === document.activeElement) + '\n';
		msg += '    has pre space: ' + this._hasPreSpace() + '\n';
		msg += '    has post space: ' + this._hasPostSpace() + '\n';

		var children = textArea.childNodes;
		for (var i = 0; i < children.length; ++i) {
			var child = children[i];
			msg += '    child: ' + child + '\n';
			if (child) {
				msg += '      name: ' + child.nodeName + '\n';
				msg += '      textContent: >' + child.textContent + '<\n';
			}
		}

		var selection = window.getSelection();
		msg += '  selection: \n';
		msg += '    content: >' + selection.toString() + '<\n';
		msg += '    range count: ' + selection.rangeCount + '\n';
		msg += '    anchorNode: ' + selection.anchorNode + '\n';
		if (selection.anchorNode) {
			msg += '      name: ' + selection.anchorNode.nodeName + '\n';
			msg += '      textContent: >' + selection.anchorNode.textContent + '<\n';
			for (i = 0; i < children.length; ++i) {
				if (children[i] === selection.anchorNode) {
					msg += '      equal to child: ' + i + '\n';
				} else if (children[i].contains(selection.anchorNode)) {
					msg += '      contained in child: ' + i + '\n';
				}
			}
		}
		msg += '    focusNode: ' + selection.focusNode + '\n';
		if (selection.focusNode) {
			msg += '      name: ' + selection.focusNode.nodeName + '\n';
			msg += '      textContent: >' + selection.focusNode.textContent + '<\n';
			for (i = 0; i < children.length; ++i) {
				if (children[i] === selection.focusNode) {
					msg += '      equal to child: ' + i + '\n';
				} else if (children[i].contains(selection.focusNode)) {
					msg += '      contained in child: ' + i + '\n';
				}
			}
		}
		msg += '    editable element contains anchorNode: ' + textArea.contains(selection.anchorNode) + '\n';
		msg += '    anchorNode == focusNode ? ' + (selection.anchorNode === selection.focusNode) + '\n';
		msg += '    anchorOffset: ' + selection.anchorOffset + '\n';
		msg += '    focusOffset: ' + selection.focusOffset + '\n';
		msg += '    is collapsed: ' + selection.isCollapsed + '\n';

		window.app.console.log(msg);
	},

	onAccessibilityCaretChange: function () {
		window.app.console.warn('invalid call: ' + (new Error()).stack);
	},

	onAccessibilityTextSelectionChanged: function () {
		window.app.console.warn('invalid call: ' + (new Error()).stack);
	},

	onAccessibilityFocusedCellChanged: function () {
		window.app.console.warn('invalid call: ' + (new Error()).stack);
	},

	onAccessibilityEditingInSelectionState: function () {
		window.app.console.warn('invalid call: ' + (new Error()).stack);
	},

	onAccessibilitySelectionChanged: function () {
		window.app.console.warn('invalid call: ' + (new Error()).stack);
	},

	setA11yFocusedParagraph: function () {
		window.app.console.warn('invalid call: ' + (new Error()).stack);
	},

	setA11yCaretPosition: function () {
		window.app.console.warn('invalid call: ' + (new Error()).stack);
	}
});

window.L.textInput = function() {
	return new window.L.TextInput();
};
