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
 * window.L.A11yTextInput is the hidden textarea, which handles text input events
 *
 * This is made significantly more difficult than expected by such a
 * mess of browser, and mobile IME quirks that it is not possible to
 * follow events, but we have to re-construct input from a browser
 * text area itself.
 */

/* global app _ _n cool UNOKey */

const A11Y_FOCUS_ANNOUNCEMENT_MS = 500;

class A11yTextInput extends window.L.TextInput {
	_usesCaretMarker() {
		return false;
	}

	initialize() {
		super.initialize();

		this._className = 'A11yTextInput';

		// Used for signaling when in a mobile device the user tapped the edit button
		this._justSwitchedToEditMode = false;

		// Used when editing a shape text content.
		this._isEditingInSelection = false;
		this._hasAnySelection = false;


		// In core text selection exists even if it's empty and <backspace> deletes the empty selection
		// instead of the previous character.
		this._hasSelection = false;
		this._lastCursorPosition = 0;
		this._lastSelectionStart = 0;
		this._lastSelectionEnd = 0;
		this._listPrefixLength = 0;
		// the previous message's paragraph, see _setParagraphId
		this._paragraphId = null;
		this._sameParagraph = false;
		this._anotherParagraph = false;
		this._isLeftRightArrow = 0;
		// inputs no report includes yet, while a caret key is among them: {sequence, step, shift}
		this._inputsAhead = [];
		this._caretBeforeKey = null;
		this._focusedControls = [];
		// {pos, key, held} of the last arrow: the caret after it, whether it stayed
		this._lastArrow = null;
		this._pendingFocusedParagraph = null;
		this._holdsFirstFocus = true;
		this._focusHeld = false;
		this._lineNavigation = false;
		this._caretLeapt = false; // by line or page, a click or a jump

		// pending macOS live region update
		this._a11yLiveRegionUpdate = 0;

		// what this element stands for while it is not a text box
		this._a11yContext = '';

		this._updateA11yEditableStateBound = this._updateA11yEditableState.bind(this);
		this._onStrayKeyDownBound = this._onStrayKeyDown.bind(this);
		// a click places the caret, not a step among anchored images
		this._forgetAnchoredImageStopBound = (ev) => {
			this._caretLeapt = true;
			const canvas = document.getElementById('document-canvas');
			if (ev.button === 0 && (ev.target === canvas || this._textArea.contains(ev.target)))
				this._anchoredImageStop = null;
		};
		// for a jump that moved nothing
		this._endCommentJumpBound = () => {
			this._commentJump = false;
			this._changeJump = false;
		};
	}

	onAdd() {
		super.onAdd();
		this._initContextRegions();
		// the canvas only exists once the doc layer has been built
		this._map.on('doclayerinit', this._bindCanvasFocusGuard, this);
		this._map.on('doclayerinit', this._updateA11yEditableState, this);
		this._map.on('updateparts', this._onA11yPartChanged, this);
		this._map.on('trackedchangereached', this._onTrackedChangeReached, this);
		app.events.on('updatepermission', this._updateA11yEditableStateBound);
		document.addEventListener('keydown', this._onStrayKeyDownBound, true);
		for (const type of ['pointerdown', 'keydown', 'wheel'])
			document.addEventListener(type, this._endCommentJumpBound, true);
		document.addEventListener('pointerdown', this._forgetAnchoredImageStopBound, true);
		window.L.DomEvent.on(this._textArea, 'click auxclick contextmenu dragstart',
			this._onLinkEvent, this);
	}

	onRemove() {
		this._cancelCaretDescription();
		clearTimeout(this._heldFocusTimer);
		clearTimeout(this._commentRegionsTimer);
		clearTimeout(this._headingJump);
		clearTimeout(this._contextRequestTimer);
		clearTimeout(this._headingsRequestTimer);
		this._contextRequestTimer = null;
		this._headingsRequestTimer = null;
		this._commentRegionsTimer = null;
		this._headingJump = null;
		this._commentsListKey = null;
		this._commentsKey = null;
		this._commentLinks = null;
		this._map.off('doclayerinit', this._bindCanvasFocusGuard, this);
		this._map.off('doclayerinit', this._updateA11yEditableState, this);
		this._map.off('updateparts', this._onA11yPartChanged, this);
		this._map.off('trackedchangereached', this._onTrackedChangeReached, this);
		app.events.off('updatepermission', this._updateA11yEditableStateBound);
		document.removeEventListener('keydown', this._onStrayKeyDownBound, true);
		for (const type of ['pointerdown', 'keydown', 'wheel'])
			document.removeEventListener(type, this._endCommentJumpBound, true);
		document.removeEventListener('pointerdown', this._forgetAnchoredImageStopBound, true);
		window.L.DomEvent.off(this._textArea, 'click auxclick contextmenu dragstart',
			this._onLinkEvent, this);
		var canvas = document.getElementById('document-canvas');
		if (canvas)
			window.L.DomEvent.off(canvas, 'mousedown', this._keepFocusOnCanvasClick, this);
		super.onRemove();
	}

	// What a screen reader says about this element while it is the idle
	_setA11yContext(text) {
		this._a11yContext = text;
		if (this._textArea.isContentEditable)
			return;
		this._textArea.setAttribute('role', 'group');
		this._textArea.setAttribute('aria-roledescription', text);
	}

	_slideContext() {
		return _('Slide');
	}

	// A part change drops the selection with it, so the context goes back to
	// naming the slide.
	_onA11yPartChanged() {
		this._setA11yContext(this._slideContext());
	}

	// the editable is empty while an object is selected
	_setSelectedObjectLabel(label, objectName) {
		this._selectedObjectLabel = label;
		this._selectedObjectName = objectName;
		// a focused name change is read after the status
		if (document.activeElement === this._textArea && document.hasFocus())
			this._textArea.removeAttribute('aria-label');
		else
			this._applySelectedObjectLabel();
	}

	_applySelectedObjectLabel() {
		const label = this._selectedObjectLabel;
		// a group stands for the object by its role description, see _setA11yContext
		if (label && this._textArea.isContentEditable)
			this._textArea.setAttribute('aria-label', _('{0} selected').replace('{0}', label));
		else
			this._textArea.removeAttribute('aria-label');
	}

	// macOS only: this hands the announcing over to the assertive live region,
	// which is itself macOS only, since a screen reader reads aria-description
	// as part of announcing a form field and stops doing so once this is a plain div.
	_updateA11yEditableState() {
		if (!window.L.Browser.mac)
			return;
		// a read-only document has its own contenteditable handling, see
		// TextInput._onPermission
		if (!this._map.isEditMode())
			return;

		var idleSurface = this._map.getDocType() === 'presentation' && !this._isEditingInSelection;
		// already in the wanted state?
		if (this._textArea.isContentEditable === !idleSurface)
			return;

		var hadFocus = document.activeElement === this._textArea;
		if (idleSurface) {
			// a div that is not editable needs a tabindex to stay focusable, so
			// give it one before taking the contenteditable away
			this._textArea.setAttribute('tabindex', '0');
			this._textArea.setAttribute('contenteditable', 'false');
			this._setA11yContext(this._a11yContext || this._slideContext());
		} else {
			this._textArea.setAttribute('contenteditable', 'true');
			this._textArea.removeAttribute('tabindex');
			// a text box announces itself as one again
			this._textArea.removeAttribute('role');
			this._textArea.removeAttribute('aria-roledescription');
		}
		// dropping contenteditable can drop the focus with it
		if (hadFocus && document.activeElement !== this._textArea)
			this._textArea.focus({ preventScroll: true });
	}

	// a link is there to be read, not followed
	_onLinkEvent(ev) {
		const link = ev.target.closest ? ev.target.closest('a') : null;
		if (!link)
			return;
		ev.preventDefault();
		// activating a link around the caret takes the caret to its paragraph
		const paragraph = link.closest('.a11y-context > span');
		if (ev.type === 'click' && paragraph && paragraph.dataset.twips && !this._contextJump)
			this._jumpToContextParagraph(paragraph.dataset.twips);
	}

	_bindCanvasFocusGuard() {
		var canvas = document.getElementById('document-canvas');
		if (canvas)
			window.L.DomEvent.on(canvas, 'mousedown', this._keepFocusOnCanvasClick, this);
	}

	_keepFocusOnCanvasClick(ev) {
		if (ev.button === 0 && this._map.getDocType() === 'presentation'
			&& document.activeElement === this._textArea)
			ev.preventDefault();
	}

	hasAccessibilitySupport() {
		return true;
	}

	_setupStyles() {
		super._setupStyles();
		this._updateHitTestable();
	}

	// Orca runs on Linux; the debugging box would cover the document
	_updateHitTestable() {
		const browser = window.L.Browser;
		const firefoxOnLinux = browser.gecko && !browser.win && !browser.mac && !browser.android;
		this._textArea.classList.toggle('hit-testable',
			!this._isDebugOn && (firefoxOnLinux || A11yTextInput.hitTestableForced));
	}

	// in any browser, for testing, until the page is loaded again
	static forceHitTestable(force) {
		A11yTextInput.hitTestableForced = !!force;
		const input = app.map && app.map._textInput;
		if (input instanceof A11yTextInput)
			input._updateHitTestable();
	}

	// in Writer, where a paragraph may be a heading
	_keepsParagraphElement() {
		return this._map.getDocType() === 'text';
	}

	// Firefox replaces an element's accessible object when its role changes, so in Writer the
	// paragraph's element has a role on every line, and a heading is an element inside it
	_wrapReadableContent(escapedContent) {
		if (!this._keepsParagraphElement())
			return super._wrapReadableContent(escapedContent);
		const level = this._headingLevel;
		const heading = '<span role="heading" aria-level="' + level + '">';
		const content = level ? heading + escapedContent + '</span>' : escapedContent;
		return '<span id="readable-content" role="paragraph">' + content + '</span>';
	}

	// in Writer an empty paragraph keeps its element, with a line break to hold the caret
	_wrapContent(content, elements) {
		const images = (elements && elements.images) || [];
		if (content.length || !this._keepsParagraphElement()
			|| images.some(this._isAnchoredImage))
			return super._wrapContent(content, elements);
		return this._preSpaceChar + this._wrapReadableContent('<br>') + this._postSpaceChar;
	}

	// the line break of an empty paragraph, see _wrapContent
	_getEmptyParagraphLine() {
		const paragraph = this._textArea.querySelector('#readable-content');
		if (!paragraph || this.getPlainTextContent() !== '')
			return null;
		const first = paragraph.firstChild;
		const line = this._isHeading(first) ? first.firstChild : first;
		return line && line.nodeName === 'BR' ? line : null;
	}

	// edits go before the emptied element, as into the plain spacers
	_clearEmptyParagraph() {
		const paragraph = this._textArea.querySelector('#readable-content');
		const heading = this._isHeading(paragraph.firstChild) ? paragraph.firstChild : null;
		// one by one, as Firefox gives a reinserted element a new accessible object
		for (const child of [...paragraph.childNodes]) {
			if (child !== heading)
				child.remove();
		}
		if (heading)
			heading.replaceChildren();
	}

	// the line break of a paragraph left empty after an edit, see _clearEmptyParagraph
	_restoreEmptyParagraphLine() {
		if (!this._keepsParagraphElement() || this.getPlainTextContent() !== ''
			|| this._getEmptyParagraphLine())
			return;
		const paragraph = this._textArea.querySelector('#readable-content');
		// Chrome deletes the emptied element with a spacer
		if (!paragraph && !this._isInitialContent())
			return;
		// no line beside an anchored image, see _wrapContent
		if (paragraph && paragraph.querySelector('[data-anchored]'))
			return;
		// the emptied elements a line move leaves go too
		this._fillEditable(this._wrapContent(''));
		this._setCursorPosition(0);
	}

	// elements: cool.InlineElements of content
	// kept: elements of the old content, from the paragraph down, left empty (a zero-width space
	// on Windows) after the new one until the editable is rebuilt or the next key
	// inPlace: the paragraph's element takes the new content, see _fillParagraphInPlace
	setHTML(content, elements, kept, inPlace) {
		if (inPlace) {
			this._fillParagraphInPlace(content, elements);
			return;
		}
		if (!kept) {
			// Orca keeps focus mode on a line, as the content under its caret goes away
			const lineBreak = content.length === 0 && this._lineNavigation
				&& !window.L.Browser.win && !this._keepsParagraphElement()
				&& this._textArea.childNodes.length > 2
				&& !(elements && (elements.images || []).some(this._isAnchoredImage));
			const html = lineBreak ? this._preSpaceChar + '<br>' + this._postSpaceChar
				: this._wrapContent(content, elements);
			// the paragraph asked for again keeps the element with the caret, whose going away
			// switches Orca to browse mode
			if (!this._refreshingParagraph || html !== this._filledSource
				|| this._textArea.innerHTML !== this._filledHTML) {
				this._fillEditable(html);
				this._filledSource = html;
				this._keptElements = null;
			}
			this._linkCommentDetails();
			this._linkChangeDetails();
			this._filledHTML = this._textArea.innerHTML;
			return;
		}
		for (const [index, element] of [this._textArea, ...kept].entries()) {
			for (const child of [...element.childNodes]) {
				if (child !== kept[index])
					child.remove();
			}
		}
		kept[0].removeAttribute('id'); // the new paragraph has it
		for (const element of kept) {
			delete element.dataset.commentId;
			delete element.dataset.commentAnchor;
			delete element.dataset.changeDetails;
			element.removeAttribute('aria-details');
		}
		const template = document.createElement('template');
		this._filledSource = this._wrapContent(content, elements);
		// eslint-disable-next-line no-restricted-syntax -- markup around escaped text
		template.innerHTML = this._filledSource;
		// Chrome refuses offset 0 of an empty element, where NVDA may still read the line
		if (window.L.Browser.win)
			kept[kept.length - 1].textContent = '\u200b';
		kept[0].before(template.content); // the offsets of the new text stay
		kept[0].after(kept[0].previousSibling); // the post-space stays last
		this._keptElements = kept;
		this._linkCommentDetails();
		this._linkChangeDetails();
		this._filledHTML = this._textArea.innerHTML; // for a paragraph asked for again
	}

	_isHeading(node) {
		return !!node && node.nodeType === Node.ELEMENT_NODE
			&& node.getAttribute('role') === 'heading';
	}

	// In Writer the paragraph's element, and a heading's element for a heading, take the
	// content of html: replaced, they take the object holding Orca's caret with them
	_fillEditable(html) {
		const template = document.createElement('template');
		// eslint-disable-next-line no-restricted-syntax -- markup around escaped text
		template.innerHTML = html;
		const old = this._textArea.childNodes;
		const fresh = template.content.childNodes;
		const isParagraph = (nodes) => nodes.length === 3 && nodes[0].id === 'pre-space'
			&& nodes[1].id === 'readable-content' && nodes[2].id === 'post-space';
		if (!this._keepsParagraphElement() || !isParagraph(old) || !isParagraph(fresh)) {
			this._textArea.replaceChildren(template.content);
			return;
		}
		const paragraph = old[1];
		const content = fresh[1];
		const heading = paragraph.firstChild;
		const freshHeading = content.firstChild;
		if (content.childNodes.length === 1 && this._isHeading(heading)
			&& this._isHeading(freshHeading)) {
			heading.setAttribute('aria-level', freshHeading.getAttribute('aria-level'));
			heading.replaceChildren(...freshHeading.childNodes);
			while (heading.nextSibling)
				heading.nextSibling.remove();
		} else {
			paragraph.replaceChildren(...content.childNodes);
		}
	}

	// The elements down to the caret stay, emptied, after the new content: Orca leaves focus
	// mode, or reads no line, when its caret's object goes before it handles the move.
	_fillParagraphInPlace(content, elements) {
		const html = this._wrapContent(content, elements);
		// the paragraph asked for again, with Windows' zero-width space still there
		if (this._refreshingParagraph && html === this._filledSource
			&& this._textArea.innerHTML === this._filledHTML)
			return;
		const paragraph = this._textArea.querySelector('#readable-content');
		let kept = [];
		let node = window.getSelection().focusNode;
		while (node && node !== paragraph && node !== this._textArea) {
			if (node.nodeType === Node.ELEMENT_NODE)
				kept.unshift(node);
			node = node.parentNode;
		}
		if (node !== paragraph)
			kept = [];
		for (const [index, element] of [paragraph, ...kept].entries()) {
			for (const child of [...element.childNodes]) {
				if (child !== kept[index])
					child.remove();
			}
		}
		const template = document.createElement('template');
		// eslint-disable-next-line no-restricted-syntax -- markup around escaped text
		template.innerHTML = html;
		const fresh = template.content.querySelector('#readable-content');
		paragraph.prepend(...fresh.childNodes);
		for (const element of kept) {
			delete element.dataset.commentId;
			delete element.dataset.commentAnchor;
			delete element.dataset.changeDetails;
			element.removeAttribute('aria-details');
		}
		this._keptElements = null;
		if (kept.length && window.L.Browser.win) {
			// NVDA reads the line after its own caret timeout, so the emptied elements
			// go with the next key; Chrome refuses offset 0 of an empty element, and
			// NVDA announces a role
			for (const element of kept) {
				for (const name of element.getAttributeNames())
					element.removeAttribute(name);
				element.setAttribute('role', 'none');
			}
			kept[kept.length - 1].textContent = '\u200b';
			this._keptElements = kept;
		} else if (kept.length) {
			// the emptied elements go once Orca has handled the move, some 200 ms, and
			// before a list of headings shows them
			setTimeout(() => {
				// unless a fill has reused it as the paragraph's heading
				if (!kept[0].isConnected || kept[0] === paragraph.firstChild)
					return;
				const filled = this._textArea.innerHTML === this._filledHTML;
				kept[0].remove();
				if (filled)
					this._filledHTML = this._textArea.innerHTML;
			}, 600);
		}
		this._filledSource = html;
		this._linkCommentDetails();
		this._linkChangeDetails();
		this._filledHTML = this._textArea.innerHTML;
	}

	_hasLineBreakOnly() {
		const children = this._textArea.childNodes;
		return children.length === 3 && this._hasPreSpace() && this._hasPostSpace()
			&& children[1].nodeName === 'BR';
	}

	_removeKeptElements() {
		if (!this._keptElements)
			return;
		this._keptElements[0].remove();
		this._keptElements = null;
		this._filledHTML = this._textArea.innerHTML; // as a fill without them leaves it
		this.updateLastContent();
	}

	// the elements from the paragraph wrapper down to the one holding the caret, when they start
	// with the first element of the paragraph, else none
	_getCaretElements() {
		const node = window.getSelection().focusNode;
		if (!node || !this._textArea.contains(node))
			return [];
		const elements = [];
		for (let parent = node; parent !== this._textArea; parent = parent.parentNode) {
			if (parent.nodeType === Node.ELEMENT_NODE)
				elements.unshift(parent);
		}
		// the wrapper has no accessible object
		const isFirst = elements.length > 1 && elements[0].id === 'readable-content'
			&& !elements[1].previousElementSibling;
		return isFirst ? elements : [];
	}

	_prependSpace() {
		// eslint-disable-next-line no-restricted-syntax -- spacer markup around escaped text
		this._textArea.innerHTML = this._preSpaceChar + this._textArea.innerHTML;
		this._restoreEmptyParagraphLine();
	}

	_appendSpace() {
		// eslint-disable-next-line no-restricted-syntax -- spacer markup around escaped text
		this._textArea.innerHTML = this._textArea.innerHTML + this._postSpaceChar;
		this._restoreEmptyParagraphLine();
	}

	_getLastCursorPosition() {
		return this._lastCursorPosition;
	}

	_clampToText(nPos) {
		return Math.min(Math.max(nPos, 0), this.getPlainTextContent().length);
	}

	_setLastCursorPosition(nPos) {
		this._lastCursorPosition = nPos;
		this._lastSelectionStart = this._lastSelectionEnd = nPos;
	}

	_setLastSelection(nStart, nEnd) {
		this._lastSelectionStart = nStart;
		this._lastSelectionEnd = this._lastCursorPosition = nEnd;
	}

	_isLastSelectionEmpty() {
		return this._lastSelectionStart === this._lastSelectionEnd;
	}

	_isLastSelection(start, end) {
		return this._hasSelection &&  this._lastSelectionStart === start && this._lastSelectionEnd === end;
	}

	_updateCursorPosition(pos) {
		if (typeof pos !== 'number')
			return;
		pos = this._clampToText(pos);

		this._setLastCursorPosition(pos);
		this._setCursorPosition(pos);
		this.update();
		this._announceCommentAt(pos);
	}

	// Ctrl+Alt+PageDown/PageUp are not reader navigation keys, so no speech follows the move to
	// a comment; a status message gives the comment reached.
	_announceCommentAt(pos) {
		// the paragraph refill to come carries the caret
		if (!this._commentJump || this._pendingFocusedParagraph)
			return;
		this._commentJump = false;
		const comments = (this._focusedComments || []).filter((c) => parseInt(c.end) - 1 === pos);
		// a range continuing past this paragraph ends here too, without its anchor here
		const comment = comments.find((c) => parseInt(c.start) === pos) || comments[0];
		if (!comment)
			return;
		// functions, as the text may hold "$&" and the like
		this._announce(_('Comment by {0}: {1}').replace('{0}', () => comment.author)
			.replace('{1}', () => comment.text));
	}

	// No speech identifies the change Next or Previous Tracked Change selected, so a status
	// message gives it. The selection may come before the state the move sends, or after it.
	_onTrackedChangeReached() {
		this._changeJump = true;
		this._announceChangeReached(/*onSelection=*/false);
	}

	// onSelection: on a selection update, the last chance for this move
	_announceChangeReached(onSelection) {
		// the paragraph refill to come carries the selection; with the focus elsewhere, such as in
		// a menu, the selection here is the one before the move
		if (!this._changeJump || this._pendingFocusedParagraph || !this.hasFocus())
			return;
		const start = Math.min(this._lastSelectionStart, this._lastSelectionEnd);
		const end = Math.max(this._lastSelectionStart, this._lastSelectionEnd);
		const change = this._hasSelection && start < end ? (this._focusedChanges || []).find(
			(c) => parseInt(c.start) <= start && start < parseInt(c.end)) : undefined;
		if (!change && !onSelection)
			return;
		this._changeJump = false;
		if (!change)
			return;
		const details = this._getChangeDetails(change) || this._getChangeType(change);
		const text = this.getPlainTextContent().slice(start, end);
		// TRANSLATORS: {0} is the type, the author and the time of a tracked change, {1} its text
		this._announce(_('{0}: {1}').replace('{0}', () => details).replace('{1}', () => text));
	}

	_announce(message) {
		if (!this._commentStatus)
			return;
		const status = this._commentStatus;
		// a live region is announced on a change, so empty it for a repeated message
		status.textContent = '';
		clearTimeout(this._commentStatusTimer);
		this._commentStatusTimer = setTimeout(() => {
			status.textContent = message;
			// kept out of a later reading of the page
			this._commentStatusTimer = setTimeout(() => { status.textContent = ''; }, 5000);
		}, 100);
	}

	_updateSelection(pos, start, end, forced) {
		window.app.console.log('_updateSelection: pos: ' + pos + ', start: ' + start + ', end: ' + end);
		if (typeof pos !== 'number' || typeof start !== 'number' || typeof end !== 'number')
			return;

		var hasSelection= !(start === -1 && end === -1);
		if (!hasSelection) {
			this._updateCursorPosition(pos);
		} else if (forced || !this._isLastSelection(start, end)) {
			if (forced || start !== end || !this._hasSelection || !this._isLastSelectionEmpty()) {
				// When the new selection is empty (start == end). the cursor position is updated
				// only if there was no previous selection, or previous selection was not empty.
				// In fact when both old and new selection are empty, it means that the old selection
				// has been moved to a new position by some typing. Anyway changing cursor position
				// while typing can mess up editable area content.
				this._setLastSelection(start, end);
				this._setSelectionRange(start, end);
				this.update();
			}
		}
		this._setSelectionFlag(hasSelection);
		this._announceChangeReached(/*onSelection=*/true);
	}

	_setSelectionFlag(flag) {
		this._hasSelection = flag;
		if (window.L.Browser.cypressTest)
			this._textArea.isSelectionNull = !flag;
	}

	_setFocusedParagraph(content, pos, start, end, elements) {
		window.app.console.log('_setFocusedParagraph:'
			+ '\n    content "' + content + '"'
			+ '\n    pos: ' + pos
			+ '\n    start: ' + start + ', end: ' + end);

		this._isComposing = false;
		this._isLeftRightArrow = 0;
		if (this._hasFormulaBarFocus()) {
			this._placeContextRegions();
			return;
		}

		this._pendingFocusedParagraph = null;
		// NVDA reads the line itself
		if (window.L.Browser.win && this._lineNavigation && !this._movingToCell
			&& this._isShown(content, elements)) {
			this._refreshingParagraph = true;
			try {
				this._fillFocusedParagraph(content, pos, start, end, elements);
			} finally {
				this._refreshingParagraph = false;
			}
			return;
		}
		const current = this.getPlainTextContent();
		// a move to an equal paragraph too, which keeps the elements holding the caret as
		// any other line or cell move does
		const another = current !== '' && content !== ''
			&& (content !== current || this._anotherParagraph);
		const moved = this._lineNavigation || this._movingToCell;
		// on Windows the emptied elements hold a zero-width space, which takes the caret in
		// an empty paragraph
		const empty = content === '' ? !window.L.Browser.win : current === '';
		if ((another || empty) && moved && this._keepsParagraphElement()
			&& this._textArea.querySelector('#readable-content')) {
			this._fillFocusedParagraph(content, pos, start, end, elements, null, true);
			return;
		}

		if (!this._lineNavigation || !another) {
			this._fillFocusedParagraph(content, pos, start, end, elements);
			return;
		}

		// Orca leaves focus mode when the element with the caret goes away on Up or Down, and NVDA
		// reads "blank" when it reads the line in that element after it has gone
		const kept = this._getCaretElements();
		if (kept.length) {
			this._fillFocusedParagraph(content, pos, start, end, elements, kept);
			return;
		}

		// Orca reads the line again for a caret move into an accessible element
		if (window.L.Browser.win || this._isCaretPlacedInElement(content, pos, elements)) {
			this._fillFocusedParagraph(content, pos, start, end, elements);
			return;
		}

		// Emptied first so Orca hears the new paragraph whole; NVDA would catch the editable empty.
		const pending = { content: content, pos: pos, start: start, end: end, elements: elements };
		this._pendingFocusedParagraph = pending;
		this.resetContent();
		requestAnimationFrame(() => requestAnimationFrame(() => {
			if (this._pendingFocusedParagraph === pending)
				this._flushFocusedParagraph();
		}));
	}

	// whether the editable shows the paragraph's markup as it is
	_isShown(content, elements) {
		return this._wrapContent(content, elements) === this._filledSource
			&& this._textArea.innerHTML === this._filledHTML;
	}

	// whether _setSelectionRange puts the caret at pos in an element with an accessible object
	_isCaretPlacedInElement(content, pos, elements) {
		const at = Math.max(0, Math.min(pos, content.length)); // as _updateCursorPosition
		const images = (elements && elements.images) || [];
		const anchored = images.some((image) => this._isAnchoredImage(image)
			&& parseInt(image.position) === at);
		if (anchored)
			return false; // the caret goes among the images
		const template = document.createElement('template');
		// eslint-disable-next-line no-restricted-syntax -- markup around escaped text
		template.innerHTML = this._wrapContent(content, elements);
		// an image or a checkbox has the caret beside it
		const getUnit = (node) => {
			let unit = null;
			for (let element = node.parentNode.closest('[contenteditable="false"]'); element;
				element = element.parentNode.closest('[contenteditable="false"]'))
				unit = element;
			return unit;
		};
		const walker = document.createTreeWalker(template.content, NodeFilter.SHOW_TEXT);
		let offset = at;
		let last = null;
		let node = walker.nextNode();
		for (; node; last = node, node = walker.nextNode()) {
			if (offset < node.length || (offset === node.length && !getUnit(node)))
				break;
			offset -= node.length;
		}
		node = node || last;
		if (!node)
			return false;
		const unit = getUnit(node);
		for (let element = unit ? unit.parentNode : node.parentNode;
			element.nodeType === Node.ELEMENT_NODE && element.id !== 'readable-content';
			element = element.parentNode) {
			if (!this._isPlainFormattingSpan(element))
				return true;
		}
		return false;
	}

	_fillFocusedParagraph(content, pos, start, end, elements, kept, inPlace) {
		this._focusedComments = Array.isArray(elements.comments) ? elements.comments : [];
		this._focusedChanges = Array.isArray(elements.changes) ? elements.changes : [];
		this._focusedControls = Array.isArray(elements.contentControls)
			? elements.contentControls : [];
		const changed = content !== this.getPlainTextContent();
		if (changed)
			this._lastArrow = null; // another paragraph
		this.setHTML(content, elements, kept, inPlace);
		// another user's edit moves the stop with its images, or takes them
		const stop = this._anchoredImageStop;
		if (stop && !stop.fromRight) {
			if (this._getAnchoredImagesAt(pos).length !== stop.count)
				this._anchoredImageStop = null;
			else if (changed)
				stop.pos = pos;
		}
		this.updateLastContent();
		this._updateSelection(pos, start, end, true);
		this._placeContextRegions();
	}

	_flushFocusedParagraph() {
		const pending = this._pendingFocusedParagraph;
		if (!pending)
			return;
		this._pendingFocusedParagraph = null;
		this._fillFocusedParagraph(pending.content, pending.pos, pending.start, pending.end,
			pending.elements);
	}

	_onKeyDown(ev) {
		this._flushFocusedParagraph();
		// a plain Right steps over the images itself; a modifier, or a reader's key such as Orca's
		// Insert, moves nothing
		const plainRight = ev.key === 'ArrowRight' && !ev.shiftKey && !ev.ctrlKey && !ev.altKey
			&& !ev.metaKey;
		const modifier = ['Shift', 'Control', 'Alt', 'AltGraph', 'Meta', 'Insert', 'CapsLock',
			'NumLock'].includes(ev.key);
		this._lineNavigation = ['ArrowUp', 'ArrowDown', 'PageUp', 'PageDown'].includes(ev.key)
			|| ((ev.key === 'Home' || ev.key === 'End') && ev.ctrlKey);
		if (!modifier)
			this._caretLeapt = this._lineNavigation;
		// off Windows, a line move, or a bare modifier that may start one, leaves the kept
		// elements to the rebuild or the next key: removed alone by a key of a line move,
		// right before the rebuild, they make Orca cache the editable's old relations
		const bareModifier = ['Shift', 'Control', 'Alt', 'AltGraph', 'Meta'].includes(ev.key);
		if (window.L.Browser.win || !(this._lineNavigation || bareModifier))
			this._removeKeptElements();
		// the document's answer replaces the stop; a caret moved out of it first makes NVDA read
		// the line being left
		if (!plainRight && !modifier && !this._lineNavigation)
			this.leaveCaretStop();
		// Ctrl or, on a Mac, Cmd: the modifier sent as Ctrl to the document
		this._commentJump = (ev.key === 'PageUp' || ev.key === 'PageDown') && ev.altKey
			&& !ev.shiftKey && (ev.ctrlKey || ev.metaKey);
		// for noteKeySequence, as TextInput may move the caret first
		const before = {
			end: this._getSelectionEnd(),
			collapsed: window.getSelection().isCollapsed,
		};
		if (ev.key === 'ArrowLeft' || ev.key === 'ArrowRight') {
			// at a control's edge, an arrow continuing the way the caret came only enters or leaves
			// the control, one back moves, and one after anything else is held
			const last = this._lastArrow;
			const plain = !ev.ctrlKey && !ev.altKey && !ev.metaKey
				&& (ev.shiftKey || before.collapsed);
			const moves = last && last.pos === before.end
				&& (last.held ? ev.key === last.key : ev.key !== last.key);
			before.held = plain && this._isAtControlEdge(before.end) && !moves;
			const step = ev.key === 'ArrowRight' ? 1 : -1;
			this._lastArrow = plain ? { pos: before.held ? before.end : before.end + step,
				key: ev.key, held: before.held } : null;
			if (before.held)
				ev.preventDefault();
		} else if (!['Shift', 'Control', 'Alt', 'Meta'].includes(ev.key)) {
			this._lastArrow = null;
		}
		this._caretBeforeKey = before;
		// an image anchored at the caret has no character to delete
		// Shift+Delete cuts, Shift+Backspace deletes; the document puts typed text after them
		const typed = [...ev.key].length === 1 && !ev.isComposing && !this._hasAnySelection;
		const altGraph = ev.getModifierState && ev.getModifierState('AltGraph');
		if ((ev.key === 'Backspace' || (ev.key === 'Delete' && !ev.shiftKey) || typed)
			&& before.collapsed && (altGraph || (!ev.ctrlKey && !ev.altKey)) && !ev.metaKey)
			this.moveCaretPastAnchoredImages(ev.key !== 'Backspace');
		super._onKeyDown(ev);
	}

	// the focus waits for the paragraph report; an on-screen keyboard opens only within a tap
	focus(acceptInput) {
		if (!this._holdsFirstFocus || !this._map.isEditMode() || !this._isFocusFree()
			|| window.keyboard.guessOnscreenKeyboard()) {
			super.focus(acceptInput);
			return;
		}
		if (this._focusHeld)
			return;
		this._focusHeld = true;
		this._requestFocusedParagraph();
		this._heldFocusTimer = setTimeout(this._releaseHeldFocus.bind(this), 2000);
	}

	_isFocusFree() {
		return this._map._progressBar.isFocusFree();
	}

	_releaseHeldFocus() {
		clearTimeout(this._heldFocusTimer);
		this._holdsFirstFocus = false;
		const held = this._focusHeld;
		this._focusHeld = false;
		if (held && this._isFocusFree())
			super.focus();
	}

	_updateFocusedParagraph() {
		this._log('_updateFocusedParagraph');
		if (this._remoteContent !== undefined) {
			this._setFocusedParagraph(this._remoteContent, this._remotePosition,
				this._remoteSelectionStart, this._remoteSelectionEnd, this._remoteElements);
		} else if (this._remoteSelectionEnd !== undefined) {
			this._updateSelection(this._remotePosition, this._remoteSelectionStart, this._remoteSelectionEnd);
		} else if (this._remotePosition !== undefined) {
			this._updateCursorPosition(this._remotePosition);
		}
		this._remoteContent = undefined;
		this._remoteElements = undefined;
		this._remotePosition = undefined;
		this._remoteSelectionStart = undefined;
		this._remoteSelectionEnd = undefined;
	}

	// the caret's area, which every description set also carries
	_caretDescription() {
		return this._area ? this._areaName(this._area) : '';
	}

	_describeCaretState() {
		const description = this._caretDescription();
		if (!description && !this._caretDescribed)
			return;

		this._caretDescribed = !!description;
		this._setDescription(description);
	}

	// TextInput empties the description on blur.
	_onFocusBlur(ev) {
		if (ev.type === 'blur') {
			this._cancelCaretDescription();
			this._caretDescribed = false;
			this._applySelectedObjectLabel(); // for the focus coming back
		} else {
			this._describeCaretState();
		}
		super._onFocusBlur(ev);
	}

	// paragraphId: new for each paragraph the caret goes to, also one equal to the previous
	// one; absent, as from a test, it sets neither flag
	_setParagraphId(paragraphId) {
		const known = paragraphId !== undefined;
		this._sameParagraph = known && paragraphId === this._paragraphId;
		this._anotherParagraph = known && paragraphId !== this._paragraphId;
		this._paragraphId = paragraphId;
	}

	// for the paragraph's markup, see _wrapReadableContent
	_setHeadingLevel(level) {
		const parsed = parseInt(level) || 0;
		// a heading style applied to the paragraph of the previous message: the caret
		// doesn't move, so no reader announces the new level
		if (parsed && parsed !== this._headingLevel && this._sameParagraph)
			this._announce(_('Heading level {0}').replace('{0}', parsed));
		this._headingLevel = parsed;
	}

	// Orca rereads the line on the caret move of the new paragraph and cuts a description sent before it.
	_cancelCaretDescription() {
		if (this._caretDescriptionFrame)
			cancelAnimationFrame(this._caretDescriptionFrame);
		this._caretDescriptionFrame = 0;
	}

	_describeCaretStateAfterFill() {
		this._cancelCaretDescription();
		this._caretDescriptionFrame = requestAnimationFrame(() => {
			this._caretDescriptionFrame = requestAnimationFrame(() => {
				this._caretDescriptionFrame = 0;
				if (this._pendingFocusedParagraph)
					this._describeCaretStateAfterFill();
				else
					this._describeCaretState();
			});
		});
	}

	_areaName(area) {
		switch (area) {
		case 'header':
			return _('Header');
		case 'footer':
			return _('Footer');
		case 'footnote':
			return _('Footnote');
		case 'endnote':
			return _('Endnote');
		}
		return '';
	}

	_areaExitName(area) {
		switch (area) {
		case 'header':
			return _('Out of header');
		case 'footer':
			return _('Out of footer');
		case 'footnote':
			return _('Out of footnote');
		case 'endnote':
			return _('Out of endnote');
		}
		return '';
	}

	// area: 'header', 'footer', 'footnote' or 'endnote' for a paragraph outside the body text.
	// Returns null for the same area, else the description of leaving the previous one, if any.
	_setArea(area) {
		const previous = this._area || '';
		this._area = area || '';
		if (this._area === previous)
			return null;
		return previous ? this._areaExitName(previous) + '. ' : '';
	}

	// Leaving an area is announced once, like leaving a table.
	_updateArea(area) {
		const exitDescription = this._setArea(area);
		if (exitDescription === null)
			return;
		if (this._timeoutForA11yDescription)
			clearTimeout(this._timeoutForA11yDescription);
		if (!exitDescription) {
			this._describeCaretStateAfterFill();
			return;
		}
		this._cancelCaretDescription();
		this._setDescription(exitDescription + this._caretDescription());
		this._caretDescribed = true;
		this._timeoutForA11yDescription = setTimeout(this._describeCaretState.bind(this), 1000);
	}

	// elements: cool.ParagraphInlineElements
	// contextOnly: the paragraph and the caret are as last sent, so the editable keeps its content
	onAccessibilityFocusChanged(content, pos, start, end, listPrefixLength, force, before, after,
		beforeRects, afterRects, headingLevel, beforeLevels, afterLevels, elements, list, table, area,
		contextOnly, paragraphId) {
		if (contextOnly) {
			this._keepCommentDetails(elements, list, table);
			this._setContextParagraphs(before, after, beforeRects, afterRects, beforeLevels,
				afterLevels, elements);
			this._setContextList(list);
			this._setContextTable(table);
			this._placeContextRegions();
			return;
		}
		this._listPrefixLength = listPrefixLength;
		this._setParagraphId(paragraphId);
		this._setHeadingLevel(headingLevel);
		// after the focus returns from a context region, which describes the caret again
		this._endContextJump();
		this._updateArea(area);
		this._keepCommentDetails(elements, list, table);
		this._setContextParagraphs(before, after, beforeRects, afterRects, beforeLevels,
			afterLevels, elements);
		this._setContextList(list);
		this._setContextTable(table);
		this._requestHeadings();
		if (!this.hasFocus() || (this._isComposing && !force)) {
			this._log('onAccessibilityFocusChanged: skipped updating: '
				+ '\n  hasFocus: ' + this.hasFocus()
				+ '\n  _isComposing: ' + this._isComposing
				+ '\n  force: ' + force);
			this._remoteContent = content;
			this._remoteElements = elements.paragraph;
			this._remotePosition = pos;
			this._remoteSelectionStart = start;
			this._remoteSelectionEnd = end;
		} else {
			this._setFocusedParagraph(content, pos, start, end, elements.paragraph);
		}
		this._releaseHeldFocus();
	}

	// elements: cool.ParagraphInlineElements
	setA11yFocusedParagraph(content, pos, start, end, before, after, beforeRects, afterRects, headingLevel,
		beforeLevels, afterLevels, elements, list, table, area, paragraphId) {
		this._contextPending = Math.max(0, (this._contextPending || 0) - 1);
		this._setParagraphId(paragraphId);
		this._setHeadingLevel(headingLevel);
		this._updateArea(area);
		this._keepCommentDetails(elements, list, table);
		if (this._isComposing) {
			this._remoteContent = content;
			this._remoteElements = elements.paragraph;
			this._remotePosition = pos;
			this._remoteSelectionStart = start;
			this._remoteSelectionEnd = end;
		} else {
			this._refreshingParagraph = true;
			try {
				this._setFocusedParagraph(content, pos, start, end, elements.paragraph);
			} finally {
				this._refreshingParagraph = false;
			}
		}
		this._setContextParagraphs(before, after, beforeRects, afterRects, beforeLevels,
			afterLevels, elements);
		this._setContextList(list);
		this._setContextTable(table);
		this._requestHeadings();
		this._releaseHeldFocus();
	}

	// getPlainTextContent() reads the whole editable, and every caret offset is
	// measured against it.
	_initContextRegions() {
		if (this._contextBefore || !this._container)
			return;

		const createContextRegion = function (id) {
			const region = document.createElement('div');
			region.id = id;
			region.className = 'a11y-context';
			region.setAttribute('aria-hidden', 'false');
			region.setAttribute('contenteditable', 'false');
			return region;
		};

		this._headingsAbove = createContextRegion('a11y-headings-above');
		this._commentsAbove = createContextRegion('a11y-comments-above');
		this._contextBefore = createContextRegion('a11y-context-before');
		this._contextList = createContextRegion('a11y-context-list');
		this._contextTable = createContextRegion('a11y-context-table');
		this._contextListAfter = createContextRegion('a11y-context-list-after');
		this._contextAfter = createContextRegion('a11y-context-after');
		this._headingsBelow = createContextRegion('a11y-headings-below');
		this._commentsBelow = createContextRegion('a11y-comments-below');
		for (const region of [this._contextBefore, this._contextAfter]) {
			window.L.DomEvent.on(region, 'focusin', this._onContextFocus, this);
			window.L.DomEvent.on(region, 'click auxclick contextmenu dragstart', this._onLinkEvent,
				this);
		}
		window.L.DomEvent.on(this._contextList, 'focusin', this._onContextFocus, this);
		window.L.DomEvent.on(this._contextTable, 'focusin', this._onContextFocus, this);
		window.L.DomEvent.on(this._contextListAfter, 'focusin', this._onContextFocus, this);
		this._container.insertBefore(this._headingsAbove, this._textArea);
		this._container.insertBefore(this._contextBefore, this._textArea);
		this._container.insertBefore(this._contextList, this._textArea);
		this._container.insertBefore(this._contextTable, this._textArea);
		this._container.insertBefore(this._contextAfter, this._textArea.nextSibling);
		this._container.insertBefore(this._contextListAfter, this._contextAfter);
		this._container.insertBefore(this._headingsBelow, this._contextAfter.nextSibling);

		// present from the start, as a live region added just before its text can go unheard
		this._commentStatus = window.L.DomUtil.create('div', 'visuallyhidden', this._container);
		this._commentStatus.id = 'a11y-jump-status';
		this._commentStatus.setAttribute('aria-live', 'polite');
		this._commentStatus.setAttribute('aria-atomic', 'true');
	}

	_setContextList(list) {
		this._initContextRegions();
		if (!this._contextList)
			return;

		const items = list && Array.isArray(list.items) ? list.items : [];
		const caretItem = items.length ? parseInt(list.caretItem) : -1;
		// the editable holds the caret's item: only its level shapes the regions
		const shown = items.map(function (item, index) {
			return index === caretItem ? item.level : item;
		});
		const key = JSON.stringify([window.L.Browser.win, shown, caretItem]);
		if (key === this._contextListKey)
			return;
		this._contextListKey = key;
		this._contextList.replaceChildren();
		this._contextListAfter.replaceChildren();
		if (items.length === 0)
			return;

		const levels = items.map(function (item) {
			return parseInt(item.level);
		});
		const root = document.createElement('ul');
		let after = null;
		const outer = { level: Math.min.apply(null, levels), element: root, siblings: [] };
		const stack = [outer];
		const groups = [outer.siblings];
		items.forEach((item, index) => {
			const level = levels[index];
			while (stack.length > 1 && stack[stack.length - 1].level > level)
				stack.pop();
			let top = stack[stack.length - 1];
			if (level > top.level) {
				const nested = document.createElement('ul');
				// into the last item, never into a nested list
				const last = top.element.lastElementChild;
				const parent = last && last.tagName === 'LI' ? last : top.element;
				parent.appendChild(nested);
				top = { level: level, element: nested, siblings: [] };
				groups.push(top.siblings);
				stack.push(top);
			}
			// the rest follow the editable
			if (index === caretItem) {
				top.siblings.push(null); // counted, not shown
				stack.forEach(function (entry, depth) {
					entry.element = document.createElement('ul');
					if (depth)
						stack[depth - 1].element.appendChild(entry.element);
				});
				after = stack[0].element;
				return;
			}
			const li = document.createElement('li');
			li.append(...this._createLinkedNodes(this._withCommentAnchors(item.text, item.comments),
				{ errors: item.errors, comments: item.comments }));
			if (window.L.Browser.win)
				li.tabIndex = -1;
			if (typeof item.rect === 'string')
				li.dataset.twips = item.rect;
			// Firefox's own level needs lists nested in items
			li.setAttribute('aria-level', stack.length);
			top.siblings.push(li);
			top.element.appendChild(li);
		});
		groups.forEach(function (siblings) {
			siblings.forEach(function (li, index) {
				if (!li)
					return;
				li.setAttribute('aria-posinset', index + 1);
				li.setAttribute('aria-setsize', siblings.length);
			});
		});
		// a level left empty by the split
		for (const tree of after ? [root, after] : [root]) {
			for (const nested of Array.from(tree.querySelectorAll('ul')).reverse()) {
				if (!nested.firstElementChild)
					nested.remove();
			}
		}
		if (root.firstElementChild)
			this._contextList.appendChild(root);
		if (after && after.firstElementChild)
			this._contextListAfter.appendChild(after);
		this._linkCommentDetails();
	}

	_setContextTable(table) {
		this._initContextRegions();
		if (!this._contextTable)
			return;

		const rows = table && Array.isArray(table.rows) ? table.rows : [];
		const key = JSON.stringify([window.L.Browser.win, table && rows.length ? table : null]);
		if (key === this._contextTableKey)
			return;
		this._contextTableKey = key;
		this._contextTable.replaceChildren();
		if (rows.length === 0)
			return;

		const element = document.createElement('table');
		// Chrome exposes an unmarked table as a layout table, which readers do not navigate.
		element.setAttribute('role', 'table');
		element.setAttribute('aria-rowcount', table.rowCount);
		element.setAttribute('aria-colcount', table.colCount);
		rows.forEach((row) => {
			const tr = document.createElement('tr');
			tr.setAttribute('aria-rowindex', parseInt(row.row) + 1);
			// cells is "" for a row in which no cell starts
			(Array.isArray(row.cells) ? row.cells : []).forEach((cell) => {
				const td = document.createElement('td');
				td.setAttribute('aria-colindex', parseInt(cell.col) + 1);
				if (cell.rowSpan !== undefined)
					td.rowSpan = parseInt(cell.rowSpan);
				if (cell.colSpan !== undefined)
					td.colSpan = parseInt(cell.colSpan);
				td.append(...this._createLinkedNodes(this._withCommentAnchors(cell.text, cell.comments),
					{ errors: cell.errors, comments: cell.comments }));
				if (window.L.Browser.win)
					td.tabIndex = -1;
				tr.appendChild(td);
			});
			element.appendChild(tr);
		});
		this._contextTable.appendChild(element);
		this._linkCommentDetails();
	}

	_requestHeadings() {
		if (this._map.getDocType() !== 'text')
			return;

		this._headingsStale = true;
		clearTimeout(this._headingsRequestTimer);
		this._headingsRequestTimer = setTimeout(function () {
			this._headingsRequestTimer = null;
			this._headingsPending = (this._headingsPending || 0) + 1;
			app.socket.sendMessage('commandvalues command=.uno:Headings');
		}.bind(this), 250);
	}

	// A heading's side is measured against the caret of its request; only the last answer is current.
	setA11yHeadings(values) {
		this._headingsPending = Math.max(0, (this._headingsPending || 0) - 1);
		if (this._headingsPending || this._headingsRequestTimer)
			return;
		this._headingsStale = false;
		this._headings = values && Array.isArray(values.headings) ? values.headings : [];
		this._initContextRegions();
		this._fillHeadingRegions();
	}

	// A heading given around the caret, or the one being edited, is left out: the
	// reader would list it twice.
	_fillHeadingRegions() {
		if (!this._headingsAbove || !this._headings || this._headingsStale)
			return;

		const toRect = function (twips) {
			return typeof twips === 'string' ? twips.split(',').map(Number) : null;
		};
		const holds = function (rect, x, y) {
			return rect && x >= rect[0] && x <= rect[0] + rect[2] && y >= rect[1] && y <= rect[1] + rect[3];
		};
		const given = Array.from(this._contextBefore.children).concat(Array.from(this._contextAfter.children))
			.map(function (span) { return toRect(span.dataset.twips); }).filter(Boolean);

		const above = [];
		const below = [];
		this._headings.forEach(function (heading) {
			if (heading.side === 'caret')
				return;
			const rect = toRect(heading.rect);
			if (rect && given.some(function (span) { return holds(span, rect[0] + rect[2] / 2, rect[1] + rect[3] / 2); }))
				return;
			(heading.side === 'above' ? above : below).push(heading);
		});

		const key = JSON.stringify([above, below]);
		if (key === this._headingsKey)
			return;
		this._headingsKey = key;

		const fill = function (region, headings) {
			region.replaceChildren();
			headings.forEach(function (heading) {
				const element = document.createElement('div');
				element.setAttribute('role', 'heading');
				element.setAttribute('aria-level', heading.level);
				const link = document.createElement('a');
				link.href = '#';
				link.textContent = heading.text;
				link.dataset.target = heading.target;
				link.dataset.index = heading.index;
				link.addEventListener('click', function (event) {
					event.preventDefault();
					this._jumpToHeading(heading.index, heading.target);
				}.bind(this));
				element.appendChild(link);
				region.appendChild(element);
			}.bind(this));
		}.bind(this);
		const focused = document.activeElement;
		const focusedTarget = focused && (this._headingsAbove.contains(focused) || this._headingsBelow.contains(focused))
			? focused.dataset.target : undefined;
		fill(this._headingsAbove, above);
		fill(this._headingsBelow, below);
		if (focusedTarget !== undefined) {
			const links = Array.from(this._headingsAbove.querySelectorAll('a'))
				.concat(Array.from(this._headingsBelow.querySelectorAll('a')));
			const same = links.find(function (link) { return link.dataset.target === focusedTarget; });
			if (same)
				same.focus();
			else
				this.focus();
		}
		this._placeContextRegions();
	}

	// NVDA puts its browse cursor where the focus lands, so the paragraphs around must be there first.
	// Headings without numbering share their target, so the index tells them apart.
	_jumpToHeading(index, target) {
		this._anchoredImageStop = null;
		this._caretLeapt = true;
		this._lineNavigation = false;
		app.map.sendUnoCommand('.uno:GotoOutlineIndex', {
			Index: { type: 'unsigned long', value: index },
			Name: { type: 'string', value: target },
		});
		clearTimeout(this._headingJump);
		this._headingJump = setTimeout(this._endHeadingJump.bind(this), 1000);
	}

	_jumpToComment(id) {
		this._anchoredImageStop = null;
		this._caretLeapt = true;
		this._lineNavigation = false;
		app.map.sendUnoCommand('.uno:GotoComment', { Id: { type: 'string', value: id } });
		clearTimeout(this._headingJump);
		this._headingJump = setTimeout(this._endHeadingJump.bind(this), 1000);
	}

	// comments: [{ id, author, text, anchorPos }] of the comments shown, anchorPos in twips
	setA11yComments(comments) {
		const key = JSON.stringify(comments);
		if (key === this._commentsListKey)
			return;
		this._commentsListKey = key;
		this._comments = comments;
		this._initContextRegions();
		this._scheduleCommentRegions();
	}

	_scheduleCommentRegions() {
		clearTimeout(this._commentRegionsTimer);
		this._commentRegionsTimer = setTimeout(() => {
			this._commentRegionsTimer = null;
			this._fillCommentRegions();
		}, 300);
	}

	_commentLinkElement(comment) {
		this._commentLinks = this._commentLinks || new Map();
		const id = String(comment.id);
		let element = this._commentLinks.get(id);
		if (!element) {
			element = document.createElement('div');
			const link = document.createElement('a');
			link.href = '#';
			link.dataset.commentLink = id;
			link.addEventListener('click', (event) => {
				event.preventDefault();
				this._jumpToComment(link.dataset.commentLink);
			});
			element.appendChild(link);
			this._commentLinks.set(id, element);
		}
		const name = _('Comment by {0}: {1}').replace('{0}', () => comment.author)
			.replace('{1}', () => comment.text);
		if (element.firstChild.textContent !== name)
			element.firstChild.textContent = name;
		return element;
	}

	_fillCommentRegions() {
		if (!this._commentsAbove || !this._comments || this._map.getDocType() !== 'text')
			return;

		const given = new Set();
		for (const mark of this._container.querySelectorAll('[data-comment-id], [data-comment-anchor]'))
			given.add(mark.dataset.commentId || mark.dataset.commentAnchor);
		const caretY = app.file.textCursor.rectangle.y1;
		const away = this._comments.filter((comment) => !given.has(String(comment.id)));
		const split = away.findIndex((comment) => comment.anchorPos[1] >= caretY);
		const above = split < 0 ? away : away.slice(0, split);
		const below = split < 0 ? [] : away.slice(split);

		const key = JSON.stringify([above, below].map((list) => list.map((comment) =>
			[comment.id, comment.author, comment.text])));
		if (key === this._commentsKey)
			return;
		this._commentsKey = key;

		const focused = document.activeElement;
		const focusedId = focused && (this._commentsAbove.contains(focused) || this._commentsBelow.contains(focused))
			? focused.dataset.commentLink : undefined;
		const listed = new Set(above.concat(below).map((comment) => String(comment.id)));
		for (const [id, element] of this._commentLinks || []) {
			if (!listed.has(id)) {
				element.remove();
				this._commentLinks.delete(id);
			}
		}
		const place = (region, comments) => {
			const wanted = comments.map((comment) => this._commentLinkElement(comment));
			const set = new Set(wanted);
			for (const child of Array.from(region.children)) {
				if (!set.has(child))
					child.remove();
			}
			wanted.forEach((element, index) => {
				if (region.children[index] !== element)
					region.insertBefore(element, region.children[index] || null);
			});
			if (!comments.length)
				region.remove();
			else if (!region.isConnected)
				this._container.insertBefore(region, region === this._commentsAbove
					? this._contextBefore : this._headingsBelow.nextSibling);
		};
		// an empty region next to the editable makes Chromium recreate the editable's accessible object
		place(this._commentsAbove, above);
		place(this._commentsBelow, below);
		if (focusedId !== undefined && !this._container.contains(document.activeElement)) {
			const same = this._commentLinks.get(focusedId);
			if (same)
				same.firstChild.focus();
			else
				this.focus();
		}
		this._placeContextRegions();
	}

	_endHeadingJump() {
		if (!this._headingJump)
			return;
		clearTimeout(this._headingJump);
		this._headingJump = null;
		this.focus();
	}

	update() {
		super.update();
		this._placeContextRegions();
	}

	onVisibleAreaChanged() {
		if (!this._map || !this._map._docLoaded)
			return;
		super.onVisibleAreaChanged();
		if (!this.hasAccessibilitySupport() || !this.hasFocus())
			return;

		clearTimeout(this._contextRequestTimer);
		this._contextRequestTimer = setTimeout(function () {
			this._contextRequestTimer = null;
			this._requestFocusedParagraph();
		}.bind(this), 250);
	}

	// elements: cool.ParagraphInlineElements, of which the paragraphs before and after are used
	_setContextParagraphs(before, after, beforeRects, afterRects, beforeLevels,
		afterLevels, elements) {
		this._initContextRegions();
		if (!this._contextBefore)
			return;

		// The spans are reused: a reader whose position is on one that goes away looks for
		// another nearby and leaves focus mode.
		const fillContextRegion = (region, paragraphs, rects, levels, sideElements) => {
			const links = sideElements.links;
			const formats = sideElements.formats;
			const changes = sideElements.changes;
			const images = sideElements.images;
			const comments = sideElements.comments;
			const controls = sideElements.contentControls;
			const errors = sideElements.errors;
			const texts = Array.isArray(paragraphs) ? paragraphs : [];
			while (region.children.length > texts.length)
				region.lastElementChild.remove();
			texts.forEach((text, index) => {
				const level = Array.isArray(levels) ? parseInt(levels[index]) || 0 : 0;
				const role = level > 0 ? 'heading' : 'paragraph';
				let span = region.children[index];
				// Orca keeps the level a node had when it first met it.
				if (span && span.getAttribute('role') !== role) {
					const fresh = document.createElement('span');
					span.replaceWith(fresh);
					span = fresh;
				}
				if (!span) {
					span = document.createElement('span');
					region.appendChild(span);
				}
				// NVDA and JAWS focus it on leaving browse mode; Orca would focus every one it reads.
				if (window.L.Browser.win)
					span.tabIndex = -1;
				else
					span.removeAttribute('tabindex');
				const spanLinks = Array.isArray(links) && Array.isArray(links[index])
					? links[index] : [];
				const linksKey = JSON.stringify(spanLinks);
				const spanFormats = Array.isArray(formats) && Array.isArray(formats[index])
					? formats[index] : [];
				const formatsKey = JSON.stringify(spanFormats);
				const spanChanges = Array.isArray(changes) && Array.isArray(changes[index])
					? changes[index] : [];
				const changesKey = JSON.stringify(spanChanges);
				const spanImages = Array.isArray(images) && Array.isArray(images[index])
					? images[index] : [];
				const imagesKey = JSON.stringify(spanImages);
				const spanComments = Array.isArray(comments) && Array.isArray(comments[index])
					? comments[index] : [];
				const commentsKey = JSON.stringify(spanComments);
				const spanControls = Array.isArray(controls) && Array.isArray(controls[index])
					? controls[index] : [];
				const controlsKey = JSON.stringify(spanControls);
				const spanErrors = Array.isArray(errors) && Array.isArray(errors[index])
					? errors[index] : [];
				const errorsKey = JSON.stringify(spanErrors);
				const shown = this._withCommentAnchors(text, spanComments, spanImages);
				if (span.textContent !== shown || (span.dataset.links || '[]') !== linksKey
					|| (span.dataset.formats || '[]') !== formatsKey
					|| (span.dataset.changes || '[]') !== changesKey
					|| (span.dataset.images || '[]') !== imagesKey
					|| (span.dataset.comments || '[]') !== commentsKey
					|| (span.dataset.contentControls || '[]') !== controlsKey
					|| (span.dataset.errors || '[]') !== errorsKey) {
					span.replaceChildren(...this._createLinkedNodes(shown, { links: spanLinks,
						formats: spanFormats, changes: spanChanges, images: spanImages,
						comments: spanComments, contentControls: spanControls, errors: spanErrors }));
					// a reader still reaches them; Tab does not
					for (const link of span.querySelectorAll('a'))
						link.tabIndex = -1;
					if (spanLinks.length)
						span.dataset.links = linksKey;
					else
						delete span.dataset.links;
					if (spanFormats.length)
						span.dataset.formats = formatsKey;
					else
						delete span.dataset.formats;
					if (spanChanges.length)
						span.dataset.changes = changesKey;
					else
						delete span.dataset.changes;
					if (spanImages.length)
						span.dataset.images = imagesKey;
					else
						delete span.dataset.images;
					if (spanComments.length)
						span.dataset.comments = commentsKey;
					else
						delete span.dataset.comments;
					if (spanControls.length)
						span.dataset.contentControls = controlsKey;
					else
						delete span.dataset.contentControls;
					if (spanErrors.length)
						span.dataset.errors = errorsKey;
					else
						delete span.dataset.errors;
				}
				if (span.getAttribute('role') !== role)
					span.setAttribute('role', role);
				if (level > 0 && span.getAttribute('aria-level') !== String(level))
					span.setAttribute('aria-level', level);
				else if (level === 0 && span.hasAttribute('aria-level'))
					span.removeAttribute('aria-level');
				if (Array.isArray(rects) && typeof rects[index] === 'string')
					span.dataset.twips = rects[index];
				else
					delete span.dataset.twips;
			});
		};

		fillContextRegion(this._contextBefore, before, beforeRects, beforeLevels, elements.before);
		fillContextRegion(this._contextAfter, after, afterRects, afterLevels, elements.after);
		this._linkCommentDetails();
		this._linkChangeDetails();
		this._fillHeadingRegions();
		this._scheduleCommentRegions();
		this._placeContextRegions();
		this._endHeadingJump();
	}

	// the marks shown keep their details until the paragraphs given with these replace them
	// elements: cool.ParagraphInlineElements
	_keepCommentDetails(elements, list, table) {
		const previous = this._commentDetails || new Map();
		this._commentDetails = new Map();
		const keep = (id) => {
			if (previous.has(id))
				this._commentDetails.set(id, previous.get(id));
		};
		if (this._container) {
			for (const mark of this._container.querySelectorAll('[data-comment-id], [data-comment-anchor]'))
				keep(mark.dataset.commentId || mark.dataset.commentAnchor);
		}
		// a paragraph not shown yet
		const pending = this._pendingFocusedParagraph && this._pendingFocusedParagraph.elements
			? this._pendingFocusedParagraph.elements.comments : null;
		const remote = this._remoteElements ? this._remoteElements.comments : null;
		for (const list of [pending, remote]) {
			for (const comment of Array.isArray(list) ? list : [])
				keep(String(comment.id));
		}
		const add = (list) => {
			for (const comment of Array.isArray(list) ? list : [])
				this._commentDetails.set(String(comment.id), comment);
		};
		add(elements.paragraph.comments);
		for (const paragraphs of [elements.before.comments, elements.after.comments]) {
			for (const comments of Array.isArray(paragraphs) ? paragraphs : [])
				add(comments);
		}
		for (const item of list && Array.isArray(list.items) ? list.items : [])
			add(item.comments);
		for (const row of table && Array.isArray(table.rows) ? table.rows : []) {
			for (const cell of Array.isArray(row.cells) ? row.cells : [])
				add(cell.comments);
		}
	}

	// aria-details gives the author and the text of a comment on demand (NVDA+D), and not inline at
	// each mark. NVDA reads only the first of several targets, where the comment panel has
	// the author and the text in two nodes, and a target hidden in any way drops the link; so the
	// target is a copy of both off the screen. In the editable NVDA+D asks the anchor at the caret, and
	// its copy has no name, as Orca would read it after the author.
	_linkCommentDetails() {
		if (!this._container)
			return;
		const copies = new Map();
		const link = (element, id, details, named) => {
			const comment = this._commentDetails ? this._commentDetails.get(id) : undefined;
			if (!comment) {
				element.removeAttribute('aria-details');
				return null;
			}
			copies.set(details, { comment: comment, named: named });
			if (element.getAttribute('aria-details') !== details)
				element.setAttribute('aria-details', details);
			return comment;
		};
		const lineDetails = new Map();
		for (const mark of this._container.querySelectorAll('[data-comment-id]')) {
			const id = mark.dataset.commentId;
			const comment = link(mark, id, 'a11y-comment-' + id, true);
			const line = window.L.Browser.win ? this._contextLineOf(mark) : null;
			if (!comment || !line)
				continue;
			const details = 'a11y-comment-' + id + '-details';
			copies.set(details, { comment: comment, named: false });
			if (!lineDetails.has(line))
				lineDetails.set(line, []);
			lineDetails.get(line).push(details);
		}
		// NVDA+D in browse mode asks the line at its cursor; Orca would announce its details on entering and leaving it
		for (const line of this._contextLines()) {
			const details = (lineDetails.get(line) || []).join(' ');
			if (!details)
				line.removeAttribute('aria-details');
			else if (line.getAttribute('aria-details') !== details)
				line.setAttribute('aria-details', details);
		}
		const anchorDetails = [];
		for (const anchor of this._container.querySelectorAll('[data-comment-anchor]')) {
			const id = anchor.dataset.commentAnchor;
			const details = 'a11y-comment-' + id + '-details';
			const comment = link(anchor, id, details, false);
			if (comment)
				anchorDetails.push(details);
			if (comment && comment.author)
				anchor.setAttribute('aria-label', comment.author);
			else
				anchor.removeAttribute('aria-label');
		}
		// in focus mode NVDA+D away from an anchor asks the focused editable
		const editableDetails = anchorDetails.join(' ');
		if (!editableDetails)
			this._textArea.removeAttribute('aria-details');
		else if (this._textArea.getAttribute('aria-details') !== editableDetails)
			this._textArea.setAttribute('aria-details', editableDetails);
		this._fillCommentCopies(copies);
	}

	_contextLines() {
		if (!this._contextBefore)
			return [];
		return [...this._contextBefore.children, ...this._contextList.querySelectorAll('li'),
			...this._contextTable.querySelectorAll('td'),
			...this._contextListAfter.querySelectorAll('li'),
			...this._contextAfter.children];
	}

	_contextLineOf(element) {
		if (!this._contextBefore)
			return null;
		for (const region of [this._contextBefore, this._contextAfter]) {
			if (region.contains(element)) {
				let line = element;
				while (line.parentNode !== region)
					line = line.parentNode;
				return line;
			}
		}
		if (this._contextList.contains(element) || this._contextListAfter.contains(element))
			return element.closest('li');
		if (this._contextTable.contains(element))
			return element.closest('td');
		return null;
	}

	// A reader takes U+FFFC for an embedded object, so outside the editable a comment anchor reads as nothing.
	_withCommentAnchors(text, comments, images) {
		// an anchored image takes no character
		const imagePositions = new Set((images || [])
			.filter((image) => !this._isAnchoredImage(image))
			.map((image) => parseInt(image.position)));
		const chars = text.split('');
		for (const comment of comments || []) {
			const anchor = parseInt(comment.end) - 1;
			if (chars[anchor] === '\ufffc' && !imagePositions.has(anchor))
				chars[anchor] = '\u2060';
		}
		return chars.join('');
	}

	_fillCommentCopies(copies) {
		// not the positions, which change on typing
		const key = JSON.stringify(Array.from(copies, ([id, copy]) => [id, copy.comment.author,
			copy.comment.text]));
		if (key === this._commentCopiesKey)
			return;
		this._commentCopiesKey = key;
		if (!this._commentCopies) {
			this._commentCopies = document.createElement('div');
			this._commentCopies.className = 'visuallyhidden';
			this._container.appendChild(this._commentCopies);
		}
		this._commentCopies.replaceChildren();
		for (const [id, { comment, named }] of copies) {
			const copy = document.createElement('div');
			copy.id = id;
			copy.setAttribute('role', 'comment');
			const author = document.createElement('div');
			author.id = id + '-author';
			author.textContent = comment.author;
			const text = document.createElement('div');
			text.id = id + '-text';
			text.textContent = comment.text;
			// Orca reads only the name of a details target, never its content
			if (named)
				copy.setAttribute('aria-labelledby', author.id + ' ' + text.id);
			copy.append(author, text);
			this._commentCopies.appendChild(copy);
		}
	}

	// aria-details gives the type, the author and the time of a tracked change on demand, as for a
	// comment; changes with the same details share a target
	_linkChangeDetails() {
		if (!this._container)
			return;
		const targets = new Map(); // the details and the id of their target
		for (const element of this._container.querySelectorAll('[data-change-details]')) {
			const details = element.dataset.changeDetails;
			if (!targets.has(details))
				targets.set(details, 'a11y-change-' + targets.size);
			const id = targets.get(details);
			if (element.getAttribute('aria-details') !== id)
				element.setAttribute('aria-details', id);
		}
		const key = JSON.stringify(Array.from(targets));
		if (key === this._changeTargetsKey)
			return;
		this._changeTargetsKey = key;
		if (!this._changeTargets) {
			this._changeTargets = document.createElement('div');
			this._changeTargets.className = 'visuallyhidden';
			this._container.appendChild(this._changeTargets);
		}
		this._changeTargets.replaceChildren();
		for (const [details, id] of targets) {
			const target = document.createElement('div');
			target.id = id;
			target.textContent = details;
			this._changeTargets.appendChild(target);
		}
	}

	_onContextFocus(ev) {
		// off Windows only a link can take the focus, and Orca focuses each one it reads
		if (!window.L.Browser.win)
			return;
		// NVDA focuses a link before activating it, and a jump now would replace the link
		if (ev.target.closest && ev.target.closest('a'))
			return;
		const paragraph = ev.target.closest ? ev.target.closest('.a11y-context > span, .a11y-context li, .a11y-context td') : null;
		if (paragraph)
			this._jumpToContext(paragraph);
	}

	// Orca leaves the focus on the outline link, or on the page with the selection on the
	// paragraph, it was reading when it enters focus mode, so the first key decides where the
	// caret goes.
	_onStrayKeyDown(ev) {
		if (!this._contextBefore)
			return;
		if (['Tab', 'Shift', 'Control', 'Alt', 'Meta', 'Insert', 'CapsLock'].includes(ev.key))
			return;
		const active = document.activeElement;
		if (ev.key !== 'Enter' && active && active.dataset && active.dataset.target
			&& (this._headingsAbove.contains(active) || this._headingsBelow.contains(active))) {
			window.L.DomEvent.stop(ev);
			this._jumpToHeading(parseInt(active.dataset.index), active.dataset.target);
			return;
		}
		const movesOn = ev.key.startsWith('Arrow') || (ev.key.length === 1 && !ev.ctrlKey && !ev.altKey && !ev.metaKey);
		if (movesOn && active && active.dataset && active.dataset.commentLink
			&& (this._commentsAbove.contains(active) || this._commentsBelow.contains(active))) {
			window.L.DomEvent.stop(ev);
			this._jumpToComment(active.dataset.commentLink);
			return;
		}
		const regions = [this._contextBefore, this._contextList, this._contextTable,
			this._contextListAfter, this._contextAfter];
		const inContext = active && regions.some((region) => region.contains(active));
		if (active !== document.body && !inContext)
			return;
		const anchor = window.getSelection() ? window.getSelection().anchorNode : null;
		const element = anchor && anchor.nodeType === Node.TEXT_NODE ? anchor.parentNode : anchor;
		let paragraph = element && element.closest ? element.closest('.a11y-context > span, .a11y-context li, .a11y-context td') : null;
		if (!paragraph && inContext) // the link NVDA left the focus on
			paragraph = active.closest('.a11y-context > span, .a11y-context li, .a11y-context td');
		if (!paragraph || (!paragraph.dataset.twips && paragraph.tagName !== 'TD'))
			return;

		window.L.DomEvent.stop(ev);
		let target = paragraph;
		if (paragraph.tagName === 'TD' && (ev.key === 'ArrowDown' || ev.key === 'ArrowUp')) {
			const down = ev.key === 'ArrowDown';
			const beside = this._cellBeside(paragraph, down);
			if (!beside && this._rowPastGivenRows(paragraph, down)) {
				this._moveFromCell(paragraph, down);
				return;
			}
			target = beside
				|| (down ? this._contextAfter.firstElementChild : this._contextBefore.lastElementChild) || paragraph;
		} else if (ev.key === 'ArrowDown' || ev.key === 'ArrowUp') {
			const down = ev.key === 'ArrowDown';
			const above = Array.from(this._contextBefore.children).concat(
				Array.from(this._contextList.querySelectorAll('li')));
			const paragraphs = above.concat(
				Array.from(this._contextListAfter.querySelectorAll('li')),
				Array.from(this._contextAfter.children));
			const next = paragraphs[paragraphs.indexOf(paragraph) + (down ? 1 : -1)];
			// the rows a cell starts in
			const rows = Array.from(this._contextTable.querySelectorAll('tr'))
				.filter((row) => row.firstElementChild);
			const entry = rows.length ? (down ? rows[0] : rows[rows.length - 1]).firstElementChild : null;
			// in a table the caret's paragraph is one of its cells
			if (entry && (paragraph.parentNode === this._contextBefore) === down
				&& (!next || next.parentNode !== paragraph.parentNode)) {
				this._jumpToCell(entry, false);
				return;
			}
			// the caret's paragraph, a list item too, follows the paragraphs above
			if (above.includes(paragraph) === down
				&& (!next || above.includes(next) !== down)) {
				this._textArea.focus({ preventScroll: true });
				return;
			}
			if (next)
				target = next;
		}
		this._jumpToContext(target);
	}

	// The cell in the next or previous row that covers the column the cell starts in.
	_cellBeside(cell, down) {
		const col = parseInt(cell.getAttribute('aria-colindex'));
		let row = cell.parentNode;
		for (let i = 1; down && i < cell.rowSpan && row; i++)
			row = row.nextElementSibling;
		for (row = row && (down ? row.nextElementSibling : row.previousElementSibling); row;
			row = down ? row.nextElementSibling : row.previousElementSibling) {
			const beside = Array.from(row.children).find(function (td) {
				const start = parseInt(td.getAttribute('aria-colindex'));
				return start <= col && col < start + td.colSpan;
			});
			if (beside)
				return beside;
		}
		return null;
	}

	// Whether the row above or below the cell is in the table but not among the rows given.
	_rowPastGivenRows(cell, down) {
		const row = cell.parentNode;
		const table = row.closest('table');
		const index = parseInt(row.getAttribute('aria-rowindex'));
		const next = down ? index + cell.rowSpan : index - 1;
		return next >= 1 && next <= parseInt(table.getAttribute('aria-rowcount'))
			&& !table.querySelector('tr[aria-rowindex="' + next + '"]');
	}

	// Writer moves the caret a line at a time, so start from the cell's line next to that row.
	_moveFromCell(cell, down) {
		this._jumpToCell(cell, down);
		const key = down ? UNOKey.DOWN : UNOKey.UP;
		this._map._docLayer.postKeyboardEvent('input', 0, key);
		this._map._docLayer.postKeyboardEvent('up', 0, key);
	}

	_jumpToContext(element) {
		this._anchoredImageStop = null;
		if (element.tagName === 'TD')
			this._jumpToCell(element, false);
		else if (element.dataset.twips)
			this._jumpToContextParagraph(element.dataset.twips);
	}

	// A click near a cell's edge would select its row or column instead.
	_jumpToCell(cell, end) {
		this._anchoredImageStop = null;
		this._caretLeapt = true;
		this._lineNavigation = false;
		this._contextJump = setTimeout(this._endContextJump.bind(this), 1000);
		const row = parseInt(cell.parentNode.getAttribute('aria-rowindex')) - 1;
		const col = parseInt(cell.getAttribute('aria-colindex')) - 1;
		app.socket.sendMessage('seta11ycaretincell row=' + row + ' col=' + col + ' end=' + (end ? 1 : 0));
	}

	_jumpToContextParagraph(twips) {
		if (!this._map._docLayer)
			return;

		this._anchoredImageStop = null;
		this._caretLeapt = true;
		this._lineNavigation = false;
		this._contextJump = setTimeout(this._endContextJump.bind(this), 1000);
		const rect = twips.split(',').map(Number);
		const x = rect[0] + 1;
		const y = rect[1] + Math.min(rect[3] / 2, 120);
		this._map._docLayer._postMouseEvent('buttondown', x, y, 1, app.LOButtons.left, 0);
		this._map._docLayer._postMouseEvent('buttonup', x, y, 1, app.LOButtons.left, 0);
	}

	// Given back once the caret is there, and before the regions are refilled: the focused
	// paragraph going away with them makes the reader announce the page again.
	_endContextJump() {
		if (!this._contextJump)
			return;
		clearTimeout(this._contextJump);
		this._contextJump = null;
		this._textArea.focus({ preventScroll: true });
	}

	// The editable is 1px tall and its text overflows below it: a region drawn over that
	// text is read by a screen reader as part of the same line.
	_placeContextRegions() {
		if (!this._container || !this._contextBefore)
			return;

		const textArea = this._textArea;
		const regions = Array.from(this._container.children).filter(function (child) {
			return child.classList.contains('a11y-context');
		});
		const isBefore = function (region) {
			return !!(region.compareDocumentPosition(textArea) & Node.DOCUMENT_POSITION_FOLLOWING);
		};

		// Each paragraph goes down to where the document draws it, but not over another one.
		// Only Writer sends the rectangles in document coordinates.
		const isText = this._map.getDocType() === 'text';
		const containerRect = this._container.getBoundingClientRect();
		const canvasRect = app.sectionContainer.getCanvasBoundingClientRect();
		const getDocumentRect = function (span) {
			if (!isText || !span.dataset.twips)
				return null;
			const twips = span.dataset.twips.split(',').map(Number);
			return new cool.SimpleRectangle(twips[0], twips[1], twips[2], twips[3]);
		};
		const getDocumentTop = function (span) {
			const rect = getDocumentRect(span);
			return rect ? canvasRect.top + rect.v1Y / app.dpiScale - containerRect.top : NaN;
		};
		const getDocumentLeft = function (span) {
			const rect = getDocumentRect(span);
			return rect ? canvasRect.left + rect.v1X / app.dpiScale - containerRect.left : NaN;
		};
		const spread = function (region, top) {
			region.style.top = top + 'px';
			const spans = Array.from(region.children);
			const heights = spans.map(function (span) { return span.offsetHeight; });
			let bottom = top;
			spans.forEach(function (span, index) {
				const gap = Math.max(0, getDocumentTop(span) - bottom) || 0;
				span.style.marginTop = gap + 'px';
				bottom += gap + heights[index];
			});
			return bottom;
		};

		// not left of the paragraphs: the text starts far left with the caret on a wrapped line
		const anySpan = this._contextBefore.firstElementChild
			|| this._contextAfter.firstElementChild;
		const pageLeft = anySpan ? getDocumentLeft(anySpan) : NaN;
		const firstText = document.createTreeWalker(textArea, NodeFilter.SHOW_TEXT).nextNode();
		const textLeft = textArea.offsetLeft + (firstText ? this._getOffsetAt(firstText, 0).x : 0);
		const left = (isNaN(pageLeft) ? textLeft : Math.max(textLeft, pageLeft)) + 'px';
		regions.forEach(function (region) { region.style.left = left; });

		let above = textArea.offsetTop;
		regions.filter(isBefore).reverse().forEach(function (region) {
			const first = region.firstElementChild;
			const firstTop = first ? getDocumentTop(first) : NaN;
			const top = isNaN(firstTop) ? above : firstTop;
			const overlap = Math.max(0, spread(region, top) - above);
			above = top - overlap;
			region.style.top = above + 'px';
		});

		let below = textArea.offsetTop + textArea.scrollHeight * this._textAreaScale;
		regions.filter(function (region) { return !isBefore(region); }).forEach(function (region) {
			below = spread(region, below);
		});
	}

	noteKeySequence(unoKeyCode, sequence, type) {
		if (!this.hasAccessibilitySupport())
			return;
		const before = this._caretBeforeKey || { end: this._getSelectionEnd(), collapsed: true };
		this._caretBeforeKey = null;
		const key = unoKeyCode % app.UNOModifier.SHIFT;
		const isArrow = key === UNOKey.LEFT || key === UNOKey.RIGHT;
		// the document moves the caret: a stop among anchored images is placed anew, unless the
		// arrow placed it already, or held at a control's edge moves nothing
		if (type === 'input' && !before.placed && !before.held)
			this._anchoredImageStop = null;
		// Home and End: also a Mac's Cmd+Left and Cmd+Right, which move the caret here
		const isCaretKey = isArrow || key === UNOKey.HOME || key === UNOKey.END;
		if (type !== 'input' || !isCaretKey) {
			// a release moves nothing, another key moves the caret by what it does
			this._noteInput(sequence, type === 'input' ? NaN : 0);
			return;
		}
		const left = key === UNOKey.LEFT;
		const shift = (unoKeyCode & app.UNOModifier.SHIFT) !== 0;
		// a Left into the previous paragraph puts the caret after its anchored images; a Left
		// that moves nothing brings no report, and its mark ends with the navigation
		if (left && !shift && before.collapsed && !before.held && before.end === 0
			&& (unoKeyCode & (app.UNOModifier.CTRL | app.UNOModifier.ALT)) === 0)
			this._anchoredImageStop = { fromRight: true };
		const prefix = this._listPrefixLength;
		// steps the client takes itself: over a list prefix, or out of a selection
		const ownStep = (prefix > 0 && (left ? before.end <= prefix : before.end === 0))
			|| (!shift && !before.collapsed);
		const unknown = !isArrow || ownStep || this._passesCluster(before.end, left)
			|| before.held
			|| (unoKeyCode & (app.UNOModifier.CTRL | app.UNOModifier.ALT)) !== 0;
		this._pushInput(sequence, unknown ? NaN : (left ? -1 : 1), shift);
		// the core moves its caret by this key before it applies an edit typed now
		if (!unknown && !shift)
			this._setLastCursorPosition(this._clampToText(before.end + (left ? -1 : 1)));
		// a report held from before this key, for the timer after the last arrow; a held
		// paragraph keeps its caret
		if (this._remoteContent === undefined) {
			this._remotePosition = undefined;
			this._remoteSelectionStart = undefined;
			this._remoteSelectionEnd = undefined;
		}
	}

	stepOverAnchoredImage(step, ev) {
		// a held arrow enters or leaves a control; a step taken already is the whole move
		const before = this._caretBeforeKey;
		if (!before || before.held || !before.collapsed || this._getSelectionEnd() !== before.end)
			return false;
		if (!super.stepOverAnchoredImage(step)) {
			this._arriveBesideAnchoredImages(step, ev);
			return false;
		}
		// the key goes nowhere: no note of it, and the caret stays at the same document position
		this._caretBeforeKey = null;
		if (this._lastArrow)
			this._lastArrow = Object.assign({}, this._lastArrow, { pos: before.end });
		return true;
	}

	// on the side an arrow comes from, where the browser might put it; the key still goes on
	_arriveBesideAnchoredImages(step, ev) {
		if (!ev || !window.getSelection().isCollapsed || !this.hasFocus())
			return;
		const pos = this._getSelectionStart();
		if (typeof pos !== 'number' || pos < 0)
			return;
		// over a whole emoji or letter with its marks
		const boundary = cool.graphemeBoundary(this.getPlainTextContent(), pos, step);
		const target = boundary !== null ? boundary : pos + step;
		const images = this._getAnchoredImagesAt(target);
		if (!images.length)
			return;
		ev.preventDefault();
		const index = step < 0 ? images.length : 0;
		this._selectAmongAnchoredImages(images, index);
		this._anchoredImageStop = { pos: target, index: index, count: images.length };
		if (this._caretBeforeKey)
			this._caretBeforeKey.placed = true;
	}

	_isAtControlEdge(pos) {
		return this._focusedControls.some(function (control) {
			return parseInt(control.start) === pos || parseInt(control.end) === pos;
		});
	}

	// Whether an arrow from pos passes a character of several code units, such as an emoji or a
	// letter with its marks, which a step of one unit misses
	_passesCluster(pos, left) {
		if (typeof pos !== 'number' || pos < 0)
			return false;
		const boundary = cool.graphemeBoundary(this.getPlainTextContent(), pos, left ? -1 : 1);
		return boundary !== null && Math.abs(boundary - pos) > 1;
	}

	// an input after a caret key that no report includes yet
	_noteInput(sequence, step) {
		if (this._inputsAhead.length)
			this._pushInput(sequence, step);
	}

	_pushInput(sequence, step, shift = false) {
		// a report older than the dropped entry then has a gap
		if (this._inputsAhead.length >= 64)
			this._inputsAhead.shift();
		this._inputsAhead.push({ sequence: sequence, step: step, shift: shift });
	}

	// Forgets the inputs a report includes and returns the rest, which the caret here is ahead
	// by. A gap in their numbers, or a number sent after them, is an input not noted here, such
	// as typed text or a click.
	_takeInputsAfter(inputSequence) {
		if (inputSequence === undefined) {
			// a Kit that stamps no report
			this._inputsAhead = [];
			return this._inputsAhead;
		}
		this._inputsAhead = this._inputsAhead.filter((input) => input.sequence > inputSequence);
		let expected = inputSequence + 1;
		for (const input of this._inputsAhead) {
			if (input.sequence !== expected)
				break;
			expected++;
		}
		if (this._inputsAhead.length && expected <= app.file.inputSequence)
			return this._inputsAhead.concat([{ sequence: expected, step: NaN }]);
		return this._inputsAhead;
	}

	onAccessibilityCaretChanged(nPos, inputSequence) {
		this._log('onAccessibilityCaretChanged: \n' +
			'    position: ' + nPos + '\n' +
			'    _isComposing: ' + this._isComposing);
		const after = this._takeInputsAfter(inputSequence);
		if (after.length) {
			// older than this report
			this._remotePosition = undefined;
			// where those keys take the caret from the reported one
			const unknown = after.findIndex((input) => isNaN(input.step));
			const known = unknown === -1 ? after : after.slice(0, unknown);
			nPos = this._clampToText(known.reduce((pos, input) => pos + input.step, nPos));
			if (unknown !== -1) {
				// The caret here stays where it is. The core has the caret where the keys of known
				// step take it. A key that moves the caret further brings a new report.
				if (window.getSelection().isCollapsed)
					this._setLastCursorPosition(nPos);
				return;
			}
		}
		// where the caret is now, also during arrow keys when the report includes them all
		if ((after.length || (inputSequence !== undefined && this._isLeftRightArrow))
			&& this.hasFocus() && !this._isComposing && !this._hasFormulaBarFocus()) {
			if (!window.getSelection().isCollapsed)
				return; // a caret report has no selection anchor
			// a move missed, as of Home, or the wrong side of anchored images
			const images = this._getAnchoredImagesAt(nPos);
			const index = images.length ? this._chooseAnchoredImageStop(nPos, images) : 0;
			// before the images, also where the browser reports the caret move
			const misplaced = images.length
				&& (index !== this._countAnchoredImagesBeforeCaret(nPos)
					|| (index === 0 && !this._isCaretPlacedBeforeAnchoredImages(images)));
			if (nPos !== this._getSelectionEnd() || misplaced)
				this._updateCursorPosition(nPos);
			else {
				this._setLastCursorPosition(nPos); // the native moves took it there
				this._anchoredImageStop = images.length ? {
					pos: nPos,
					index: this._countAnchoredImagesBeforeCaret(nPos),
					count: images.length,
				} : null;
			}
			return;
		}
		if (this._isLeftRightArrow || !this.hasFocus() || this._isComposing) {
			this._log('onAccessibilityCaretChanged: skip updating');
			this._remotePosition = nPos;
		}
		else if (!this._hasFormulaBarFocus()) {
			this._updateCursorPosition(nPos);
		}
	}

	setA11yCaretPosition(nPos) {
		if (this._isLastSelectionEmpty()) {
			this.onAccessibilityCaretChanged(nPos);
		}
	}

	onAccessibilityTextSelectionChanged(start, end, inputSequence) {
		const hasSelection = !(start === -1 && end === -1);
		const after = this._takeInputsAfter(inputSequence);
		// a report of no selection with only releases pending is current
		if (after.length && (hasSelection || after.some((input) => input.step !== 0))) {
			// older than this report
			this._remoteSelectionStart = undefined;
			this._remoteSelectionEnd = undefined;
			this._remotePosition = undefined;
			// sent once, when a selection goes
			if (!hasSelection)
				this._setSelectionFlag(false);
			// a selection moved only by Shift arrows
			const moves = after.filter((input) => input.step !== 0);
			if (hasSelection && moves.every((input) => input.shift))
				this._rebaseSelection(start, moves.reduce((pos, input) => pos + input.step, end));
			return;
		}
		if (this._isLeftRightArrow || !this.hasFocus() || this._isComposing) {
			this._remoteSelectionStart = start;
			this._remoteSelectionEnd = end;
			this._setSelectionFlag(hasSelection);
			if (hasSelection) {
				this._remotePosition = end;
			}
			this._statusLog('onAccessibilityTextSelectionChanged: skip updating');
		} else {
			this._updateSelection(this._lastCursorPosition, start, end);
		}
	}

	// end: the caret end of the reported selection, moved by the Shift arrows pending
	_rebaseSelection(anchor, end) {
		if (isNaN(end) || !this.hasFocus() || this._isComposing || this._hasFormulaBarFocus())
			return;
		end = this._clampToText(end);
		if (anchor === this._getSelectionStart() && end === this._getSelectionEnd()) {
			// the last selection trails the native moves
			this._setLastSelection(anchor, end);
			this._setSelectionFlag(true);
			return;
		}
		// the selection here missed a move, as after Shift+Home
		this._updateSelection(end, anchor, end, true);
	}

	_setDescription(text) {
		this._log('setDescription: ' + text);
		this._textArea.setAttribute('aria-description', text);

		if (window.L.Browser.mac) {
			// avoid duplicate cell announcement in Chrome
			var sinceFocus = Date.now() - (this._a11yFocusTime || 0);
			if (this._textArea.isContentEditable && text
				&& sinceFocus < A11Y_FOCUS_ANNOUNCEMENT_MS
				&& text === this._a11yFocusDescription)
				return;

			// required on macOS as VoiceOver is not triggered by description change only
			var region = this._a11yLiveRegion;
			if (region) {
				if (this._a11yLiveRegionUpdate)
					cancelAnimationFrame(this._a11yLiveRegionUpdate);
				region.textContent = '';
				var t = text;
				var that = this;
				this._a11yLiveRegionUpdate = requestAnimationFrame(function () {
					that._a11yLiveRegionUpdate = 0;
					region.textContent = t;
				});
			}
		}
	}

	// areaExit: the description of leaving a header, a footer or a note, if the cell is outside it
	_updateTable(outCount, inList, row, col, rowSpan, colSpan, areaExit) {
		this._log('_updateTable: '
			+ '\n outCount: ' + outCount
			+ '\n inList: ' + inList.toString()
			+ '\n row: ' + row + ', rowSpan: ' + rowSpan
			+ '\n col: ' + col + ', colSpan: ' + colSpan
		);

		if (this._timeoutForA11yDescription)
			clearTimeout(this._timeoutForA11yDescription);

		var eventDescription = '';
		if (outCount > 0 || inList.length > 0) {
			this._lastRowIndex = 0;
			this._lastColIndex = 0;
			this._lastRowSpan = 1;
			this._lastColSpan = 1;
		}
		for (var i = 0; i < outCount; i++) {
			eventDescription += _('Out of table') + '. ';
		}
		// a table in the area is left before the area
		eventDescription += areaExit;
		for (i = 0; i < inList.length; i++) {
			// One msgid can carry only one plural count, so the row and the column
			// count are separate plural entries that the sentence below composes.
			const rows = _n('%n row', '%n rows', inList[i].rowCount);
			const columns = _n('%n column', '%n columns', inList[i].colCount);
			// TRANSLATORS: {0} is a row count, {1} a column count, both already
			// TRANSLATORS: in their plural form, e.g. "3 rows" and "1 column"
			eventDescription += _('Table with {0} and {1}').replace('{0}', rows).replace('{1}', columns) + '. ';
		}
		if (this._lastRowIndex !== row || this._lastRowSpan !== rowSpan) {
			this._lastRowIndex = row;
			if (this._lastRowSpan !== rowSpan && rowSpan > 1) {
				eventDescription += _('Row {0} through {1}').replace('{0}', row).replace('{1}', row + rowSpan - 1);
			}
			else {
				eventDescription += _('Row {0}').replace('{0}', row);
			}
			eventDescription += '. ';
			this._lastRowSpan = rowSpan;
		}
		if (this._lastColIndex !== col || this._lastColSpan !== colSpan) {
			this._lastColIndex = col;
			if (this._lastColSpan !== colSpan && colSpan > 1) {
				eventDescription += _('Column {0} through {1}').replace('{0}', col).replace('{1}', col + colSpan - 1);
			}
			else {
				eventDescription += _('Column {0}').replace('{0}', col);
			}
			eventDescription += '. ';
			this._lastColSpan = colSpan;
		}
		this._cancelCaretDescription();
		this._setDescription(eventDescription + this._caretDescription());
		this._caretDescribed = true;

		this._timeoutForA11yDescription = setTimeout(this._describeCaretState.bind(this), 1000);
	}

	onAccessibilityFocusedCellChanged(outCount, inList, row, col, rowSpan, colSpan, paragraph) {
		this._endContextJump();
		const elements = cool.inlineElements(paragraph);
		this._keepCommentDetails(elements, paragraph.list, paragraph.table);
		this._requestHeadings();
		this._setContextParagraphs(paragraph.before, paragraph.after, paragraph.beforeRects, paragraph.afterRects,
			paragraph.beforeLevels, paragraph.afterLevels, elements);
		this._setContextList(paragraph.list);
		this._setContextTable(paragraph.table);
		this._setParagraphId(paragraph.paragraphId);
		this._setHeadingLevel(paragraph.headingLevel);
		// as on Up or Down, Orca reads nothing of the cell when its caret's object goes
		this._movingToCell = true;
		try {
			const pos = parseInt(paragraph.position);
			this._setFocusedParagraph(paragraph.content, pos, parseInt(paragraph.start),
				parseInt(paragraph.end), elements.paragraph);
		} finally {
			this._movingToCell = false;
		}
		const areaExit = this._setArea(paragraph.area);
		this._updateTable(outCount, inList, row + 1, col + 1, rowSpan, colSpan, areaExit || '');
	}

	onAccessibilityEditingInSelectionState(cell, enabled, selectionDescr, paragraph) {
		this._log('onAccessibilityEditingInSelectionState: cell: ' + cell + ', enabled: ' + enabled);
		if (!cell) {
			this._isEditingInSelection = enabled;
			// entering shape text editing makes this a real text box again
			this._updateA11yEditableState();
		}
		if (enabled) {
			clearTimeout(this._timeoutForA11yDescription);
			var eventDescription = '';
			if (typeof selectionDescr === 'string' && selectionDescr.length > 0)
				eventDescription += selectionDescr + '. ';
			eventDescription += _('Editing activated. ');
			if (typeof paragraph === 'string' && paragraph.length > 0)
				eventDescription += paragraph;
			if (!cell && !window.L.Browser.mac) { // as for an object selected
				this._setSelectedObjectLabel(''); // the text is edited, not the object
				this._setDescription('');
				this._announce(eventDescription);
				return;
			}
			this._setDescription(eventDescription);
			this._timeoutForA11yDescription = setTimeout(function () {
				this._setDescription('');
			}.bind(this), 1000);
		}
	}

	// control: the content control holding the object, e.g. a picture control holding an image
	onAccessibilitySelectionChanged(cell, action, name, textContent, control) {
		this._log('onAccessibilitySelectionChanged: cell: ' + cell + ', action: ' + action + ', name: ' + name);
		if (this._timeoutForA11yDescription)
			clearTimeout(this._timeoutForA11yDescription);
		if (!this._isFormula())
			this._emptyArea();
		var eventDescription = '';
		const objectName = name; // as a remove gives it
		if (action === 'create' || action === 'add') {
			if (control)
				name = [this._getContentControlDescription(control), name].filter(Boolean).join(', ');
			this._hasAnySelection = true;
			// the selected object is now what this element stands for, so that is
			// what a screen reader reads when the focus next enters the document
			this._setA11yContext(name);
			eventDescription =  _('{0} selected').replace('{0}', name) + '. ';
			if (typeof textContent === 'string' && textContent.length > 0) {
				eventDescription += (cell ? '' : _('Has text: ')) + textContent;
			}
		}
		else if (action === 'remove') {
			this._hasAnySelection = false;
			this._setA11yContext(this._slideContext());
			eventDescription = _('{0} unselected').replace('{0}', name);
		}
		else if (action === 'delete') {
			this._hasAnySelection = false;
			this._setA11yContext(this._slideContext());
			eventDescription = _('{0} deleted').replace('{0}', name);
		}
		if (!cell && !window.L.Browser.mac) { // macOS has a live region of its own
			// Orca skips a description too similar to the previous description, and Firefox on
			// Linux passes a description change on only when the description is read
			this._setDescription('');
			if (action === 'create' || action === 'add') {
				this._setSelectedObjectLabel(name, objectName);
			} else if (objectName === this._selectedObjectName) {
				// not of an object selected just before
				this._setSelectedObjectLabel('');
			}
			if (eventDescription)
				this._announce(eventDescription);
			return;
		}
		this._setDescription(eventDescription);
		if (action !== 'create' && action !== 'add') {
			this._timeoutForA11yDescription = setTimeout(function () {
				this._setDescription('');
			}.bind(this), 1000);
		}
	}

	// Check if a UTF-16 pair represents a Unicode code point
	_isSurrogatePair(hi, lo) {
		return 	hi >= 0xd800 && hi <= 0xdbff && lo >= 0xdc00 && lo <= 0xdfff;
	}

	// Backspaces and deletes at the beginning / end are filtered out, so
	// we get a beforeinput, but no input for them. Sometimes we can end up
	// in a state where we lost our leading / terminal chars and can't recover
	_onBeforeInput(ev) {
		if (this._map.uiManager.isUIBlocked())
			return;
		this._statusLog('_onBeforeInput [');
		this._ignoreNextBackspace = false;
		// text that comes with no key, as from dictation, goes to the document, not to the stop
		this.leaveCaretStop();
		// edits go to the plain spacers, or before an empty paragraph's element; a
		// composition keeps its selection
		if (this._hasLineBreakOnly()) {
			this._textArea.childNodes[1].remove();
			this._setCursorPosition(0);
		} else if (this._getEmptyParagraphLine() && !this._isGeckoDeleteAtEnd()
			&& !this._isComposing && ev.inputType !== 'insertCompositionText') {
			this._clearEmptyParagraph();
			this._setCursorPosition(0);
		}
		if (!this._isSelectionValid()) {
			this._setCursorPosition(this._getLastCursorPosition());
		}
		else if (this._isCursorAtBeginning()) {
			this._handleMisplacedCursorAtBeginning(ev);
		}
		else if (!this._isLastSelectionEmpty() && !this._hasFormulaBarFocus() && this._isFormula()) {
			// A cell address is selected in formula input mode,
			// before inserting a new input we need to clear selection
			this._updateCursorPosition(this._lastSelectionEnd);
		}

		if (!this._isComposing && !this._isLeftRightArrow && this._remotePosition !== undefined) {
			this._updateFocusedParagraph();
		}
		this._caretBeforeInput = window.getSelection().isCollapsed ? this._getSelectionEnd() : undefined;

		// Firefox is not able to delete the <img> post space. Since no 'input' event is generated,
		// we need to handle a <delete> at the end of the paragraph, here.
		if (this._isGeckoDeleteAtEnd()) {
			if (this._map._debug.logKeyboardEvents) {
				window.app.console.log('Sending delete');
			}
			this._removeEmptySelectionIfAny();
			this._removeTextContent(0, 1);
		}
		this._statusLog('_onBeforeInput ]');
	}

	_isGeckoDeleteAtEnd() {
		return window.L.Browser.gecko
			&& (!this._hasSelection || this._isLastSelectionEmpty())
			&& this._getLastCursorPosition() === this.getPlainTextContent().length
			&& this._deleteHint === 'delete';
	}

	updateLastContent() {
		var value = this.getValue();
		this._lastContent = this.getValueAsCodePoints(value);
	}

	_isFormula() {
		var content = this.getValue();
		return this._map._docLoaded && this._map.getDocType() === 'spreadsheet'
			&& content.length > 0 && content[0] === '=';
	}

	_requestFocusedParagraph() {
		this._contextPending = (this._contextPending || 0) + 1;
		app.socket.sendMessage('geta11yfocusedparagraph');
	}

	_restoreSpanWrapper() {
		var children = this._textArea.childNodes;
		if (children.length >= 3 && children[1].nodeName === '#text') {
			if (children.length === 3) {
				// When typing in an empty paragraph, we get <img>H<img>
				this.setHTML(children[1].textContent);
			}
			else if (children.length === 4 && children[2].id === 'readable-content') {
				// When typing, let's say 'k', at beginning of a not empty paragraph,
				// we get: <img>k<span>Hello World</span><img>
				// moved as a node, which keeps any link of the paragraph
				const first = children[2].firstChild;
				const parent = this._isHeading(first) ? first : children[2];
				parent.insertBefore(children[1], parent.firstChild);
			}
		}
	}

	// Fired when text has been inputted, *during* and after composing/spellchecking
	_onInput(ev) {
		const caretBeforeInput = this._caretBeforeInput;
		this._caretBeforeInput = undefined;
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
		if (!this._hasPreSpace()) { // missing initial space
			if (this._map._debug.logKeyboardEvents) {
				window.app.console.log('Sending backspace');
			}
			if (!ignoreBackspace) {
				this._removeEmptySelectionIfAny();
				this._removeTextContent(1, 0);
			}
			// Lately we receive the new paragraph == above paragraph + current paragraph,
			// except current paragraph is the first one.
			// In this last case we need to restore the pre space.
			this._prependSpace();
			this._updateCursorPosition(0);
			return;
		}
		if (!this._hasPostSpace()) { // missing trailing space.
			if (this._map._debug.logKeyboardEvents) {
				window.app.console.log('Sending delete');
			}
			this._removeTextContent(0, this._hasSelection && this._isLastSelectionEmpty() ? 2 : 1);
			this._appendSpace();
			var pos = this._getLastCursorPosition();
			this._updateCursorPosition(pos);
			return;
		}

		// We assume that what is on the right of the new cursor position has not been modified
		// We also assume that lastCursorPosition is synchronized with the cursor position in core
		var cursorPosition = this._getSelectionEnd();
		var lastCursorPosition = this._getLastCursorPosition();
		// caret keys that no report includes yet moved the caret in core as they did here
		if (this._inputsAhead.length && caretBeforeInput !== undefined
			&& !this._inputsAhead.some((input) => isNaN(input.step)))
			lastCursorPosition = caretBeforeInput;
		var value = this.getValue();

		// In the android keyboard when you try to erase the pre-space
		// and then enter some character,
		// The first character will likely travel with the cursor,
		// And that is caused because after entering the first character
		// cursor position is never updated by keyboard (I know it is strange)
		// so here we manually correct the position
		if (lastCursorPosition === 0 && cursorPosition < 1 && value.length - this._lastContent.length === 1) {
			cursorPosition = 1;
			if (!this._isComposing)
				this._setCursorPosition(1);
		}

		// We need to take into account the case that lastCursorPosition is beyond the new cursor position.
		// For instance that can happen when after entering a word, several spaces are typed:
		// a '.' is appended automatically.
		var contentTailLength = value.length - cursorPosition;
		var lastContentTailLength = this._lastContent.length - lastCursorPosition;
		var guessedBackMatchTo = Math.min(lastContentTailLength, contentTailLength);
		var contentEnd = value.length - guessedBackMatchTo;
		var content = this.getValueAsCodePoints(value.slice(0, contentEnd));
		// Note that content is an array of Unicode code points
		var lastContentEnd = this._lastContent.length - guessedBackMatchTo;
		var lastContent = this._lastContent.slice(0, lastContentEnd);

		window.app.console.log('_onInput: cursorPosition: ' + cursorPosition + ', lastContentEnd: ' + lastContentEnd);

		var matchTo = 0;
		var compareUpTo = Math.min(content.length, lastContent.length);
		if (!this._isLastSelectionEmpty()) {
			// Selected text has always to be removed, so there is no need for comparing old and new content
			// over selection start. Moreover, if selection content starts with the typed key, it would lead to
			// an empty new content and the input would never be forwarded to core.
			compareUpTo = Math.min(compareUpTo, this._lastSelectionStart);
		}
		while (matchTo < compareUpTo && content[matchTo] === lastContent[matchTo])
			matchTo++;

		if (this._map._debug.logKeyboardEvents) {
			window.app.console.log('Comparison matchAt ' + matchTo + '\n' +
				'\tnew "' + this.codePointsToString(content) + '" (' + content.length + ')' + '\n' +
				'\told "' + this.codePointsToString(lastContent) + '" (' + lastContent.length + ')');
		}

		// no new content; Firefox's Delete at the end takes an empty paragraph's line break
		if (matchTo === content.length && matchTo === lastContent.length) {
			this._restoreEmptyParagraphLine();
			return;
		}

		// matchTo <= lastCursorPosition <= lastContent.length
		matchTo = Math.min(matchTo, lastCursorPosition);

		var removeAfter = 0;
		var removeBefore = 0;
		if (!this._hasSelection) {
			removeAfter = lastContent.length - lastCursorPosition;
			removeBefore = (lastContent.length - matchTo) - removeAfter;
		}
		else if (this._deleteHint === 'backspace') {
			this._removeEmptySelectionIfAny();
			this._setSelectionFlag(false);
			removeBefore = 1;
		}
		else if (this._deleteHint === 'delete') {
			// when in core there is an empty selection the first <delete> deletes
			// the selection instead of the next char
			this._setSelectionFlag(false);
			removeAfter = this._isLastSelectionEmpty() ? 2 : 1;
		}

		// A browser selection range counts a surrogate UTF-16 pair as 2 chars.
		// The same occurs in core for the text cursor position reported by the caret changed accessibility event.
		// However, in core a single <backspace> or <delete> is needed for deleting a surrogate pair.
        if (removeBefore > 1) {
			var start = lastCursorPosition - removeBefore;
			for (var i = start; i < lastCursorPosition; i++) {
				if (this._isSurrogatePair(lastContent[i], lastContent[i+1])) {
					removeBefore--;
					i++;
				}
			}
		}
		if (removeAfter > 1) {
			var end = lastCursorPosition + removeAfter;
			for (var j = lastCursorPosition; j < end; j++) {
				if (this._isSurrogatePair(lastContent[j], lastContent[j+1])) {
					removeAfter--;
					j++;
				}
			}
		}

		if (removeBefore > 0 || removeAfter > 0)
			this._removeTextContent(removeBefore, removeAfter);

		var newText = content;
		if (matchTo > 0)
			newText = newText.slice(matchTo);

		var head = this._lastContent.slice(0, matchTo);
		var tail = this._lastContent.slice(lastContentEnd);
		this._lastContent = head.concat(newText, tail);
		window.app.console.log('_onInput: \n'
			+ 'head: "' + this.codePointsToString(head) + '"\n'
			+ 'newText: "' + this.codePointsToString(newText) + '"\n'
			+ 'tail: "' + this.codePointsToString(tail) + '"');

		this._setLastCursorPosition(cursorPosition);

		if (newText.length > 0) {
			if (!this._isComposing && !this._isWrappedBySpan()) {
				this._restoreSpanWrapper();
				this._setCursorPosition(cursorPosition);
			}
			this._sendNewText(ev, content, newText);
		}

		// special handling for formula bar
		this._finishFormulabarEditing(content, matchTo);

		// special handling for mentions
		if (this._map.getDocType() === 'text')
			this._map.mention.handleMentionInput(ev);

		this._statusLog('_onInput ]');
	}

	_removeEmptySelectionIfAny() {
		if (this._hasSelection && this._isLastSelectionEmpty()) {
			// when in core there is an empty selection a <backspace> or a <delete> removes
			// the selection instead of the previous or next char, so we send a fake <delete>
			// in order to remove the empty selection.
			this._sendDelete();
		}
	}

	_sendDelete() {
		this._sendKeyEvent(46, 1286, 'input');
	}

	_hasPreSpace() {
		var child = this._textArea.firstChild;
		while (child && child.tagName !== 'img') {
			if (child.id === 'pre-space')
				return true;
			child = child.firstChild;
		}
		return false;
	}

	_hasPostSpace() {
		var child = this._textArea.lastChild;
		while (child) {
			if (child.id === 'post-space')
				return true;
			child = child.lastChild;
		}
		return false;
	}

	_isWrappedBySpan() {
		var children = this._textArea.childNodes;
		return children.length === 3 && children[1].nodeName === 'SPAN';
	}
}

A11yTextInput.hitTestableForced = false; // kept when screen reading is turned off and on

window.L.A11yTextInput = A11yTextInput;

L.a11yTextInput = function() {
	return new window.L.A11yTextInput();
};
