/* -*- js-indent-level: 8 -*- */
/*
 * window.L.Map.Keyboard is handling keyboard interaction with the map, enabled by default.
 *
 * It handles keyboard interactions which are NOT text input, including those which
 * don't require edit permissions (e.g. page scroll). Text input is handled
 * at TextInput.
 */

/* global app cool UNOKey RenderManager GraphicSelection JSDialog URLPopUpSection Interaction
   ViewLayoutCompareChanges */

window.L.Map.mergeOptions({
	keyboard: true,
	keyboardPanOffset: 20,
	keyboardZoomOffset: 1
});

window.L.Map.Keyboard = window.L.Handler.extend({

	keymap: {
		8   : UNOKey.BACKSPACE,
		9   : UNOKey.TAB,
		13  : UNOKey.RETURN,
		16  : null, // shift		: UNKOWN
		17  : null, // ctrl		: UNKOWN
		18  : null, // alt		: UNKOWN
		19  : null, // pause/break	: UNKOWN
		20  : null, // caps lock	: UNKOWN
		27  : UNOKey.ESCAPE,
		32  : UNOKey.SPACE,
		33  : UNOKey.PAGEUP,
		34  : UNOKey.PAGEDOWN,
		35  : UNOKey.END,
		36  : UNOKey.HOME,
		37  : UNOKey.LEFT,
		38  : UNOKey.UP,
		39  : UNOKey.RIGHT,
		40  : UNOKey.DOWN,
		45  : UNOKey.INSERT,
		46  : UNOKey.DELETE,
		48  : UNOKey.NUM0,
		49  : UNOKey.NUM1,
		50  : UNOKey.NUM2,
		51  : UNOKey.NUM3,
		52  : UNOKey.NUM4,
		53  : UNOKey.NUM5,
		54  : UNOKey.NUM6,
		55  : UNOKey.NUM7,
		56  : UNOKey.NUM8,
		57  : UNOKey.NUM9,
		65  : UNOKey.A,
		66  : UNOKey.B,
		67  : UNOKey.C,
		68  : UNOKey.D,
		69  : UNOKey.E,
		70  : UNOKey.F,
		71  : UNOKey.G,
		72  : UNOKey.H,
		73  : UNOKey.I,
		74  : UNOKey.J,
		75  : UNOKey.K,
		76  : UNOKey.L,
		77  : UNOKey.M,
		78  : UNOKey.N,
		79  : UNOKey.O,
		80  : UNOKey.P,
		81  : UNOKey.Q,
		82  : UNOKey.R,
		83  : UNOKey.S,
		84  : UNOKey.T,
		85  : UNOKey.U,
		86  : UNOKey.V,
		87  : UNOKey.W,
		88  : UNOKey.X,
		89  : UNOKey.Y,
		90  : UNOKey.Z,
		91  : null, // left window key	: UNKOWN
		92  : null, // right window key	: UNKOWN
		93	: UNOKey.CONTEXTMENU,
		96  : UNOKey.NUM0,
		97  : UNOKey.NUM1,
		98  : UNOKey.NUM2,
		99  : UNOKey.NUM3,
		100 : UNOKey.NUM4,
		101 : UNOKey.NUM5,
		102 : UNOKey.NUM6,
		103 : UNOKey.NUM7,
		104 : UNOKey.NUM8,
		105 : UNOKey.NUM9,
		106 : UNOKey.MULTIPLY,
		107 : UNOKey.ADD,
		109 : UNOKey.SUBTRACT,
		110 : UNOKey.DECIMAL,
		111 : UNOKey.DIVIDE,
		112 : UNOKey.F1,
		113 : UNOKey.F2,
		114 : UNOKey.F3,
		115 : UNOKey.F4,
		116 : UNOKey.F5,
		117 : UNOKey.F6,
		118 : UNOKey.F7,
		119 : UNOKey.F8,
		120 : UNOKey.F9,
		121 : UNOKey.F10,
		122 : UNOKey.F11,
		123 : UNOKey.F12,
		144 : UNOKey.NUMLOCK,
		145 : UNOKey.SCROLLLOCK,
		173 : UNOKey.SUBTRACT,
		186 : UNOKey.SEMICOLON,
		187 : UNOKey.EQUAL,
		188 : UNOKey.COMMA,
		189 : UNOKey.SUBTRACT,
		190 : null, // period		: UNKOWN
		191 : null, // forward slash	: UNKOWN
		192 : null, // grave accent	: UNKOWN
		219 : null, // open bracket	: UNKOWN
		220 : null, // back slash	: UNKOWN
		221 : null, // close bracket	: UNKOWN
		222 : null  // single quote	: UNKOWN
	},

	handleOnKeyDownKeys: {
		// these keys need to be handled on keydown in order for them
		// to work on chrome
		// Backspace and Delete are handled at TextInput's 'beforeinput' handler.
		9   : true, // tab
		19  : true, // pause/break
		20  : true, // caps lock
		27  : true, // escape
		33  : true, // page up
		34  : true, // page down
		35  : true, // end
		36  : true, // home
		37  : true, // left arrow
		38  : true, // up arrow
		39  : true, // right arrow
		40  : true, // down arrow
		45  : true, // insert
		93  : true, // context menu
		113 : true, // f2
		116 : true, // f5
		120 : true  // f9
	},

	// See https://developer.mozilla.org/en-US/docs/Web/API/KeyboardEvent/keyCode for list of keycodes
	keyCodes: {

		pageUp:   33,
		pageDown: 34,
		enter:    13,
		BACKSPACE:8,
		TAB:      9,
		SPACE :   32,
		SHIFT:    16, // shift		: UNKOWN
		CTRL:     17, // ctrl		: UNKOWN
		ALT:      18, // alt		: UNKOWN
		PAUSE:    19, // pause/break	: UNKOWN
		CAPSLOCK: 20, // caps lock	: UNKOWN,
		ESCAPE:   27,
		PAGEUP:   33,
		PAGEDOWN: 34,
		END:      35,
		HOME:     36,
		LEFT:     37,
		UP:       38,
		RIGHT:    39,
		DOWN:     40,
		INSERT:   45,
		DELETE:   46,
		NUM0:     [48,96], // two values because of different mapping in mac and windows for same keys
		NUM1:     [49,97],
		NUM2:     [50,98],
		NUM3:     [51,99],
		NUM4:     [52,100],
		NUM5:     [53,101],
		NUM6:     [54,102],
		NUM7:     [55,103],
		NUM8:     [56,103],
		NUM9:     [57,104],
		A:        65,
		B:        66,
		C:        [67,99],
		//c:        99,
		D:        68,
		E:        69,
		//f:        70, no need for separate as for Windows it will remain the same
		F:        70,
		G:        71,
		H:        72,
		I:        73,
		J:        74,
		K:        75,
		L:        76,
		M:        77,
		N:        78,
		O:        79,
		P:        80,
		Q:        81,
		R:        82,
		S:        83,
		T:        84,
		U:        85,
		V:        [86,118],
		//v:        118, // this is for MAC as the value of v changes when we press keydown
		W:        87,
		X:        [88,120],
		//x:        120, // this is for MAC as the value of x changes when we press keydown
		Y:        89,
		Z:        90,
		LEFTWINDOWKEY :    [91,91], // left window key	: UNKOWN  and also for MAC
		RIGHTWINDOWKEY:    [92,93], // right window key	: UNKOWN  and also for MAC
		CONTEXTMENU:       93, // context menu
		// NUM0:     96,
		// NUM1:     97,
		// NUM2:     98,
		// NUM3:     99,
		// NUM4:     100,
		// NUM5:     101,
		// NUM6:     102,
		// NUM7:     103,
		// NUM8:     104,
		MULTIPLY:    106,
		ADD:         107,
		//SUBTRACT:    109,
		DECIMAL:     110,
		DIVIDE:      111,
		F1:       112,
		F2:       113,
		F3:       114,
		F4:       115,
		F5:       116,
		F6:       117,
		F7:       118,
		F8:       119,
		F9:       120,
		F10:      121,
		F11:      122,
		F12 :     123,
		NUMLOCK:  144,
		SCROLLLOCK:   145,
		SUBTRACT:     [109,173,189],
		SEMICOLON:    186,
		EQUAL:        187,
		COMMA:        188,
		//SUBTRACT:     189,
		PERIOD:       190, // period		: UNKOWN
		FORWARDSLASH: 191, // forward slash	: UNKOWN
		GRAVEACCENT:  192, // grave accent	: UNKOWN
		OPENBRACKET:  219, // open bracket	: UNKOWN
		BACKSLASH:    220, // back slash	: UNKOWN
		CLOSEBRACKET: 221, // close bracket	: UNKOWN
		SINGLEQUOTE : 222  // single quote	: UNKOWN

	},

	navigationKeyCodes: {
		left:    [37],
		right:   [39],
		down:    [40],
		up:      [38],
		zoomIn:  [187, 107, 61, 171],
		zoomOut: [189, 109, 173]
	},

	allowedKeyCodeWhenNotEditing: {
		27:    true,  // ESC
		33:    true,  // pageUp
		34:    true,  // pageDown
		13:    true,  // enter
		 8:    true,  // BACKSPACE
		16:    true,  // SHIFT
		17:    true,  // CTRL
		18:    true,  // ALT
		19:    true,  // PAUSE
		20:    true,  // CAPSLOCK
		35:    true,  // END
		36:    true,  // HOME
		45:    true,  // INSERT
		46:    true,  // DELETE
		91:    true,  // LEFTWINDOWKEY
		92:    true,  // RIGHTWINDOWKEY
		93:    true,  // CONTEXTMENU
		112:    true,  //F1
		113:    true,  //F2
		114:    true,  //F3
		115:    true,  //F4
		116:    true,  //F5
		117:    true,  //F6
		118:    true,  //F7
		119:    true,  //F8
		120:    true,  //F9
		121:    true,  //F10
		122:    true,  //F11
		123:    true,  //F12
		144:    true,  //NUMLOCK
		145:    true,  //SCROLLLOCK
	},

	initialize: function (map) {
		this._map = map;
		this._setPanOffset(map.options.keyboardPanOffset);
		this._setZoomOffset(map.options.keyboardZoomOffset);
		this.modifier = 0;
		// For each held key, whether every press since it was last released moved the caret
		// here. The release of such a key stays here too.
		this._heldKeysMoveCaretHere = new Map();
		// The held keys whose press switched the slide here. Their release stays here too.
		this._heldKeysSwitchPartHere = new Set();
		// For each held key, whether every press since it was last
		// released moved the cell cursor here. The release of such a
		// key stays here too.
		this._heldKeysMoveCellCursorHere = new Map();
		// The held keys whose last press the selection of objects took.
		this._heldKeysTakenBySelection = new Set();
		window.KeyboardShortcuts.initialize(map);
	},


	addHooks: function () {
		var container = this._map._container;

		// make the container focusable by tabbing
		if (container.tabIndex === -1) {
			container.tabIndex = '0';
		}

		// the context one stands in has every key first, before anything else uses it up
		Interaction.followTheKeys();

		this._keyEventContainer = document.getElementById('document-container');
		window.L.DomEvent.on(this._keyEventContainer, 'keydown keyup keypress', this._onKeyDown, this);
		window.L.DomEvent.on(window.document, 'keydown', this._globalKeyEvent, this);
		window.document.addEventListener('keyup', this._globalKeyUp.bind(this), true);
		this._boundGlobalMouseDown = this._globalMouseDown.bind(this);
		window.document.addEventListener('mousedown', this._boundGlobalMouseDown, true);
		this._boundGlobalKeyDownCapture = this._globalKeyDownCapture.bind(this);
		window.document.addEventListener('keydown', this._boundGlobalKeyDownCapture, true);
	},

	removeHooks: function () {
		window.L.DomEvent.off(this._keyEventContainer, 'keydown keyup keypress', this._onKeyDown, this);
		window.L.DomEvent.off(window.document, 'keydown', this._globalKeyEvent, this);
		window.document.removeEventListener('keyup', this._globalKeyUp.bind(this));
		window.document.removeEventListener('mousedown', this._boundGlobalMouseDown, true);
		window.document.removeEventListener('keydown', this._boundGlobalKeyDownCapture, true);
	},

	_ignoreKeyEvent: function(ev) {
		var shift = ev.shiftKey ? app.UNOModifier.SHIFT : 0;
		if (shift && (ev.keyCode === this.keyCodes.INSERT || ev.keyCode === this.keyCodes.DELETE)) {
			// don't handle shift+insert, shift+delete
			// These are converted to 'cut', 'paste' events which are
			// automatically handled by us, so avoid double-handling
			return true;
		}
	},

	_setPanOffset: function (pan) {
		var keys = {},
		    codes = this.navigationKeyCodes,
		    i, len;

		for (i = 0, len = codes.left.length; i < len; i++) {
			keys[codes.left[i]] = [-1 * pan, 0];
		}
		for (i = 0, len = codes.right.length; i < len; i++) {
			keys[codes.right[i]] = [pan, 0];
		}
		for (i = 0, len = codes.down.length; i < len; i++) {
			keys[codes.down[i]] = [0, pan];
		}
		for (i = 0, len = codes.up.length; i < len; i++) {
			keys[codes.up[i]] = [0, -1 * pan];
		}
	},

	_setZoomOffset: function (zoom) {
		var keys = this._zoomKeys = {},
		    codes = this.navigationKeyCodes,
		    i, len;

		for (i = 0, len = codes.zoomIn.length; i < len; i++) {
			keys[codes.zoomIn[i]] = zoom;
		}
		for (i = 0, len = codes.zoomOut.length; i < len; i++) {
			keys[codes.zoomOut[i]] = -zoom;
		}
	},

	// Convert javascript key codes to UNO key codes.
	_toUNOKeyCode: function (keyCode) {
		return this.keymap[keyCode] || keyCode;
	},

	_slideSorterFocused: function () {
		var docLayer = this._map._docLayer;
		if (!docLayer ||
		    (docLayer._docType !== 'presentation' && docLayer._docType !== 'drawing'))
			return false;

		var preview = docLayer._preview;
		if (!preview)
			return false;

		// The slide the sorter marks keeps the keys while the focus rests on it, and it keeps
		// them as well over a preview the sorter builds again, where the focus falls back to
		// the body. The document takes them back as soon as its own input holds the focus.
		if (this._map.hasFocus() || JSDialog.IsAnyInputFocused())
			return false;

		return preview.partsFocused === true || preview.hasSlideFocus();
	},

	_isNoModifier: function (ev) {
		return !ev.ctrlKey && !ev.altKey && !ev.shiftKey && !ev.metaKey;
	},

	_isShiftOnly: function (ev) {
		return ev.shiftKey && !ev.ctrlKey && !ev.altKey && !ev.metaKey;
	},

	_isNavigationKey: function (ev) {
		return [
			this.keyCodes.UP, this.keyCodes.DOWN,
			this.keyCodes.LEFT, this.keyCodes.RIGHT,
			this.keyCodes.PAGEUP, this.keyCodes.PAGEDOWN,
			this.keyCodes.HOME, this.keyCodes.END
		].includes(ev.keyCode);
	},

	_isSlideSorterDeleteKey: function (ev) {
		return [this.keyCodes.DELETE, this.keyCodes.BACKSPACE].includes(ev.keyCode);
	},

	_isSlideSorterKey: function (ev) {
		return this._isNavigationKey(ev) || this._isSlideSorterDeleteKey(ev);
	},

	// _extendsCellSelection - whether a key pressed in the document moves the end of the cell
	// selection: a navigation key with Shift held, or with Shift locked by the extending selection
	// mode.
	_extendsCellSelection: function (ev) {
		if (!this._isForDocument(ev) || !this._isNavigationKey(ev))
			return false;

		if (ev.shiftKey)
			return true;

		const selectionMode = this._map.stateChangeHandler.getItemValue('.uno:StatusSelectionMode');
		return String(selectionMode) === '1';
	},

	_isRangeExtendKeystroke: function (ev) {
		return this._isShiftOnly(ev) && [
			this.keyCodes.UP, this.keyCodes.DOWN,
			this.keyCodes.HOME, this.keyCodes.END
		].includes(ev.keyCode);
	},

	// _isMasterViewObjectKey - master view swallows keys so that its text
	// cannot be typed into, but the keys that act on the selected object
	// itself have to get through. Delete and Backspace remove the selected
	// shape; they are posted from TextInput's 'beforeinput' handler, so all
	// they need here is to escape the preventDefault() that would stop the
	// text area from ever emitting that event.
	_isMasterViewObjectKey: function (ev) {
		if (ev.keyCode !== this.keyCodes.DELETE && ev.keyCode !== this.keyCodes.BACKSPACE)
			return false;

		// With a text cursor up these delete characters instead of the
		// object, which is the text editing master view keeps out.
		if (app.file.textCursor.visible)
			return false;

		return GraphicSelection.hasActiveSelection();
	},

	// _onKeyDown - called only as a DOM event handler
	// Calls _handleKeyEvent(), but only if the event doesn't have
	// a charCode property (set to something different than 0) - that ignores
	// any 'beforeinput', 'keypress' and 'input' events that would add
	// printable characters. Those are handled by TextInput.js.
	_onKeyDown: function (ev) {
		if (this._map.uiManager.isUIBlocked() || this._slideSorterFocused())
			return;

		// the link popup's own controls, not the document
		if (URLPopUpSection.isOpen()
			&& URLPopUpSection.getCurrent().getHTMLObject().contains(ev.target))
			return;

		// the calendar of a date content control, not the document
		const datePicker = document.getElementById('datepicker');
		if (datePicker && datePicker.contains(ev.target))
			return;

		// the loading overlay, focused while the document loads
		if (this._map._progressBar.hasFocus())
			return;

		// the close buttons of the compare view, which the browser presses on Enter and Space
		if (ev.target.closest && ev.target.closest('.compare-changes-close'))
			return;

		if (ViewLayoutCompareChanges.withKeyboardOnReadOnlySide() && this._isForDocument(ev)) {
			this._keyOnReadOnlySide(ev);
			return;
		}

		if (this._map._debug.logKeyboardEvents) {
			window.app.console.log('keyboard handler:', ev.type, ev.key, ev.charCode, this._expectingInput, ev);
		}

		var completeEvent = app.socket.createCompleteTraceEvent('L.Map.Keyboard._onKeyDown', { type: ev.type, charCode: ev.charCode });

		if (this._map._docLayer && ev.type === 'keydown' && this._extendsCellSelection(ev))
			this._map._docLayer.lastPressExtendsSelection = true;
		if (ev.charCode == 0) {
			this._handleKeyEvent(ev);
		}
		if (completeEvent)
			completeEvent.finish();
	},

	// _isForDocument - whether a key is aimed at the document itself, rather than at a control
	// inside the document area, such as the text of a comment.
	_isForDocument: function (ev) {
		const target = ev.target;
		return target === this._map._container ||
			(this._map._textInput && target === this._map._textInput.activeElement()) ||
			!!(target.closest && target.closest('.compare-changes-labels'));
	},

	// _keyOnReadOnlySide - the read-only side of the compare view leaves the document as it is.
	// Escape gives the keyboard back to the edited side. Tab moves the focus on, and Copy copies the
	// selection. The browser does nothing for any other key, so Paste and Cut do not run.
	_keyOnReadOnlySide: function (ev) {
		if (ev.type !== 'keydown')
			return;
		if (ev.keyCode === this.keyCodes.ESCAPE) {
			ViewLayoutCompareChanges.giveKeyboardToEditedSide();
			ev.preventDefault();
			return;
		}
		const copies = (ev.ctrlKey || ev.metaKey) && !ev.altKey && this._letterKeyCode(ev) === this.keyCodes.C[0];
		if (ev.keyCode !== this.keyCodes.TAB && !copies)
			ev.preventDefault();
	},

	// _updateAccessibilityOnKeyDown - lets the accessibility helpers of both
	// user interfaces record the key that went down. They keep state of their
	// own and leave the event itself untouched.
	_updateAccessibilityOnKeyDown: function(ev) {
		if (app.UI.notebookbarAccessibility) {
			app.UI.notebookbarAccessibility.onDocumentKeyDown(ev);
		}

		if (app.UI.compactViewAccessibility) {
			app.UI.compactViewAccessibility.onDocumentKeyDown(ev);
		}
	},

	// _clearLastPressExtendsSelection - marks the latest key or mouse press as one that does not
	// extend the cell selection.
	_clearLastPressExtendsSelection: function() {
		if (this._map._docLayer)
			this._map._docLayer.lastPressExtendsSelection = false;
	},

	// _globalKeyDownCapture - runs for every key press in the page, before the handlers of the
	// element that has the focus, and marks the press as one that does not extend the cell
	// selection.
	_globalKeyDownCapture: function() {
		this._clearLastPressExtendsSelection();
	},

	// _globalMouseDown - marks the press as one that does not extend the cell selection, and lets
	// the accessibility helpers of both user interfaces record that a mouse button went down. The
	// event itself is left untouched.
	_globalMouseDown: function() {
		this._clearLastPressExtendsSelection();

		if (app.UI.notebookbarAccessibility) {
			app.UI.notebookbarAccessibility.onDocumentMouseDown();
		}

		if (app.UI.compactViewAccessibility) {
			app.UI.compactViewAccessibility.onDocumentMouseDown();
		}
	},

	// _hideTooltipOnPaging - takes the tooltip away while the user moves
	// through the document a page at a time.
	_hideTooltipOnPaging: function(ev) {
		if (ev.keyCode === this.keyCodes.PAGEUP || ev.keyCode === this.keyCodes.PAGEDOWN) {
			if (this._map && this._map.tooltip) {
				this._map.tooltip.hide();
			}
		}
	},

	// _isBrowserReloadKey - whether the browser would reload the page on this
	// key: F5 with any modifier, and Ctrl+R or Ctrl+Shift+R (Cmd on a Mac).
	_isBrowserReloadKey: function(ev) {
		if (ev.keyCode === this.keyCodes.F5)
			return true;
		return ev.keyCode === this.keyCodes.R && this._isCtrlKey(ev) && !ev.altKey;
	},

	_globalKeyEvent: function(ev) {
		// These keys have a meaning in the document, so the page must not reload
		// on them, wherever the focus is. Once the connection is lost, though,
		// reloading is how the user gets back in.
		if (this._isBrowserReloadKey(ev) && app.socket && app.socket.connected())
			ev.preventDefault();

		if (this._map.uiManager.isUIBlocked())
			return;

		this._updateAccessibilityOnKeyDown(ev);

		if (ev.shortCutActivated === true) {
			window.app.console.log('Shortcut for: ' + ev.code + ' already handled');
			return;
		}

		this._hideTooltipOnPaging(ev);

		const onReadOnlySide =
			!!ViewLayoutCompareChanges.withKeyboardOnReadOnlySide() && this._isForDocument(ev);
		if (window.KeyboardShortcuts.processEvent(app.UI.language.fromURL, ev, onReadOnlySide)) {
			return;
		}
		if (this._map.jsdialog
			&& (this._map.jsdialog.hasDialogOpened() || this._map.jsdialog.hasSnackbarOpened() || this._map.jsdialog.hasDropdownOpened())) {
			if (this._map.jsdialog.handleKeyEvent(ev))
				ev.preventDefault();
			return;
		}

		const comment = app.definitions.Comment.isAnyEdit();
		if (comment) {
			const container = comment.sectionProperties.container;
			if (container && !container.contains(document.activeElement) && ev.ctrlKey && ev.key === 'Enter') {
				comment.onCommentKeyDown(ev);
			}
		}

		if (this._passesShortcutToDocument(ev, comment)) {
			if (this._handleUndoRedoKey(ev))
				return;
			if (this._isInsertSlideKey(ev)) {
				this._insertPart(ev);
				return;
			}
		}

		if (this._slideSorterFocused()) {
			this._handleSlideSorterKey(ev);
		}
	},

	// _passesShortcutToDocument - the focus is outside the document, and the shortcuts of the
	// document act on the document from there, as on desktop. A text field keeps the keys for its
	// text, a widget that took the key acts on it itself, and a comment in editing and a slideshow
	// on the full screen keep the keys. The backstage hides the document, so the shortcuts of the
	// document do nothing while it is open. The document's own key handling covers the focus in
	// the document.
	// commentInEditing is the comment that is being edited, if there is one.
	_passesShortcutToDocument: function (ev, commentInEditing) {
		return !this._map.hasFocus() && !ev.altKey && !ev.defaultPrevented
			&& !this._isTextField(document.activeElement)
			&& !this._isSlideShowFullscreen()
			&& !this._isBackstageOpen()
			&& !commentInEditing;
	},

	// _isInsertSlideKey - Ctrl+M, the shortcut of New Slide in a presentation.
	_isInsertSlideKey: function (ev) {
		return this._map.getDocType() === 'presentation' && this._isCtrlKey(ev)
			&& !ev.shiftKey && ev.keyCode === this.keyCodes.M;
	},

	// _handleSlideSorterKey - acts on the slides the sorter shows: the range of selected
	// slides, which slide is the current one, inserting a slide and deleting one, and the keys
	// that hand the focus back to the document.
	_handleSlideSorterKey: function (ev) {
		if (this._isRangeExtendKeystroke(ev) && ev.type === 'keydown') {
			this._extendPartRange(ev);
		}

		// this.modifier belongs to _onKeyDown, which never runs while the
		// sorter has the focus, so it would hold whatever the document
		// last saw. Read the modifiers off this event instead.
		else if (this._isNoModifier(ev)
			&& this._isSlideSorterKey(ev)
			&& ev.type === 'keydown') {
			this._selectOrDeletePart(ev);
		}
		else if (ev.ctrlKey && !ev.altKey && ev.keyCode === this.keyCodes.HOME)
			app.map.setPart(0);
		else if (ev.ctrlKey && !ev.altKey && ev.keyCode === this.keyCodes.END)
			app.map.setPart(app.map._docLayer._parts - 1);
		else if (ev.ctrlKey && !ev.altKey && this._letterKeyCode(ev) === this.keyCodes.C[0]) {
			app.map._clip.clearSelection();
			app.map._clip.setTextSelectionType('slide');
		}
		else if (this._isNoModifier(ev)
			&& ev.keyCode === this.keyCodes.enter && ev.type === 'keydown') {
			this._insertPart(ev);
		}
		else if (!ev.ctrlKey && !ev.shiftKey) {
			this._leaveSlideSorter(ev);
		}
	},

	// _extendPartRange - grows the range of selected parts towards the key that was pressed,
	// or out to the first or the last part.
	_extendPartRange: function (ev) {
		if (ev.keyCode === this.keyCodes.UP)
			this._map._docLayer._preview._modifySelectedPartRange("UP");
		else if (ev.keyCode === this.keyCodes.DOWN)
			this._map._docLayer._preview._modifySelectedPartRange("DOWN");
		else if (ev.keyCode === this.keyCodes.HOME)
			this._map._docLayer._preview._selectPartRange(undefined, 0);
		else if (ev.keyCode === this.keyCodes.END)
			this._map._docLayer._preview._selectPartRange(undefined, this._map._docLayer._parts - 1);

		ev.preventDefault();
	},

	// _selectOrDeletePart - the key either moves the selection to another part or deletes the
	// selected one. Either way the key belongs to the sorter and the browser does not see it.
	_selectOrDeletePart: function (ev) {
		if (this._isSlideSorterDeleteKey(ev))
			this._deleteSelectedPart();
		else
			this._selectPartForKey(ev);

		ev.preventDefault();
	},

	// _selectPartForKey - makes another part the selected one: the first for Home, the last
	// for End, and the one before or after for the arrows and the page keys.
	_selectPartForKey: function (ev) {
		if (ev.keyCode === this.keyCodes.HOME) {
			this._map.deselectAll();
			this._map.setPart(0);
		} else if (ev.keyCode === this.keyCodes.END) {
			this._map.deselectAll();
			this._map.setPart(this._map._docLayer._parts - 1);
		} else {
			var partToSelect = (ev.keyCode === this.keyCodes.UP || ev.keyCode === this.keyCodes.LEFT ||
							ev.keyCode === this.keyCodes.PAGEUP) ? 'prev' : 'next';

			this._map.deselectAll();
			this._map.setPart(partToSelect);
		}
	},

	// _deleteSelectedPart - removes the selected part, in the cases where that is allowed: the
	// document is being edited, it is not the view that shows every page at once, and no dialog
	// is in the way.
	_deleteSelectedPart: function () {
		if (this._map.isEditMode() && !app.file.fileBasedView &&
				this._map.jsdialog &&
				!this._map.jsdialog.hasDialogOpened()
		) {
			app.dispatcher.dispatch('deletepage');
		}
	},

	// _insertPart - adds a part after the selected one, in the same cases where deleting one is
	// allowed.
	_insertPart: function (ev) {
		if (this._map.isEditMode() && !app.file.fileBasedView &&
			this._map.jsdialog && !this._map.jsdialog.hasDialogOpened()) {
			this._map.insertPage();
		}
		ev.preventDefault();
	},

	// _leaveSlideSorter - hands the focus back to the document. A key that only names a
	// modifier leaves the focus where it is, because the user is part way through a
	// combination, and so does a key the sorter acts on itself.
	_leaveSlideSorter: function (ev) {
		if (ev.key === 'Meta' || ev.key === 'Alt' ||
		    ev.key === 'AltGraph' || ev.key === 'CapsLock' ||
		    ev.key === 'NumLock')
			return;
		if (ev.key === 'Tab') {
			this._map._docLayer._preview.partsFocused = false;
			return;
		}
		if (this._isSlideSorterKey(ev))
			return;
		this._map._docLayer._preview.partsFocused = false;
		app.map._clip.clearSelection();
		app.map.focus();
	},

	_globalKeyUp: function (ev) {
		if (this._map.uiManager.isUIBlocked()) {
			return;
		}

		if (app.UI.notebookbarAccessibility &&
		    app.UI.notebookbarAccessibility.accessibilityInputElement !== document.activeElement) {
			app.UI.notebookbarAccessibility.onDocumentKeyUp(ev);
		}

		if (app.UI.compactViewAccessibility &&
			app.UI.compactViewAccessibility.accessibilityInputElement !== document.activeElement) {
			app.UI.compactViewAccessibility.onDocumentKeyUp(ev);
		}
	},

	// _isSlideShowFullscreen - a slideshow fills the screen, and it takes the keys.
	_isSlideShowFullscreen: function () {
		return (this._map.slideShow && this._map.slideShow.fullscreen) ||
			(this._map.slideShowPresenter && this._map.slideShowPresenter.isFullscreen());
	},

	// _isBackstageOpen - the backstage, the File view, covers the document.
	_isBackstageOpen: function () {
		return !!(this._map.backstageView && this._map.backstageView.isOpen());
	},

	// _handleKeyEvent - checks if the given keyboard event shall trigger
	// a message to coolwsd, and calls the given keyEventFn(type, charcode, keycode)
	// callback if so.
	// Called from _onKeyDown
	_handleKeyEvent: function (ev, keyEventFn) {
		if (this._map.uiManager.isUIBlocked())
			return;

		app.idleHandler.notifyActive();
		if (this._isSlideShowFullscreen()) {
			return;
		}

		if (ev.code === 'NumpadDecimal') this._map.numPadDecimalPressed = true;
		else this._map.numPadDecimalPressed = false;

		var docLayer = this._map._docLayer;

		// if any key is pressed, we stop the following other users
		if (docLayer && !window.mode.isInteractivePreview()) this._map.userList.followUser(docLayer._viewId, false);

		// The handles of a selection are traveled and moved with the keyboard, the way the
		// office does it, while the document is drawn from objects. A key used up there is not
		// sent on, or the document would travel a handle of its own beside it.
		if (ev.type === 'keydown') {
			if (GraphicSelection.handleKeyboard(ev)) {
				this._heldKeysTakenBySelection.add(ev.keyCode);
				ev.preventDefault();
				return;
			}
			this._heldKeysTakenBySelection.delete(ev.keyCode);
		}

		// A drag that is under way is called off by Escape, as it is in the office. The key
		// travels on to the document, which breaks the drag it runs of its own.
		if (ev.type === 'keydown' && ev.keyCode === 27 && app.sectionContainer
			&& app.sectionContainer.isDraggingSomething()) {
			const mouseControl = app.sectionContainer.getSectionWithName(app.CSections.MouseControl.name);
			const documentDrags = mouseControl && mouseControl.startedDocumentDrag();

			app.sectionContainer.cancelDragging();

			// The document breaks a drag of its own on this key. Where it has none, because the
			// client drew the whole drag, the key would drop the selection instead, and a
			// canceled drag is no reason to lose it.
			if (!documentDrags)
				return;
		}

		if (window.KeyboardShortcuts.processEvent(app.UI.language.fromURL, ev)) {
			ev.shortCutActivated = true;
			return;
		}
		if (!keyEventFn && docLayer && docLayer.postKeyboardEvent) {
			// default is to post keyboard events on the document
			keyEventFn = window.L.bind(docLayer.postKeyboardEvent, docLayer);
		}

		// Shift+F10 opens the context menu, for keyboards that have no
		// dedicated Menu key. Post the same context menu key that the
		// Menu key sends, so both open the menu on the current selection.
		if (ev.shiftKey && !ev.ctrlKey && !ev.altKey && !ev.metaKey
			&& ev.keyCode === this.keyCodes.F10) {
			if (keyEventFn) {
				if (ev.type === 'keydown')
					keyEventFn('input', 0, UNOKey.CONTEXTMENU);
				else if (ev.type === 'keyup')
					keyEventFn('up', 0, UNOKey.CONTEXTMENU);
			}
			ev.preventDefault();
			return;
		}

		// On macOS, Cmd+Backspace deletes back to the start of the line. The document
		// core has no such mode for a plain Backspace with a modifier, but it does have
		// a dedicated key for deleting back to the start of the paragraph, so send that
		// instead of Backspace+Ctrl, which would only delete the previous word.
		if ((window.ThisIsTheiOSApp || window.L.Browser.mac) && !ev.shiftKey && !ev.altKey
			&& (ev.ctrlKey || ev.metaKey) && ev.keyCode === this.keyCodes.BACKSPACE) {
			if (keyEventFn) {
				if (ev.type === 'keydown')
					keyEventFn('input', 0, UNOKey.DELETE_TO_BEGIN_OF_PARAGRAPH);
				else if (ev.type === 'keyup')
					keyEventFn('up', 0, UNOKey.DELETE_TO_BEGIN_OF_PARAGRAPH);
			}
			ev.preventDefault();
			return;
		}

		this.modifier = 0;
		var shift = ev.shiftKey ? app.UNOModifier.SHIFT : 0;
		var ctrl = (ev.ctrlKey || ev.metaKey) ? app.UNOModifier.CTRL : 0;
		var alt = ev.altKey ? app.UNOModifier.ALT : 0;
		var location = ev.location;
		this.modifier = shift | ctrl | alt;

		// On Windows, pressing AltGr = Alt + Ctrl
		// Presence of AltGr is detected if previous Ctrl + Alt 'location' === 2 (i.e right)
		// because Ctrl + Alt + <some char> won't give any 'location' information.
		if (ctrl && alt) {
			if (ev.type === 'keydown' && location === 2) {
				this._prevCtrlAltLocation = location;
				return;
			}
			else if (location === 1) {
				this._prevCtrlAltLocation = undefined;
			}

			if (this._prevCtrlAltLocation === 2 && location === 0) {
				// and we got the final character
				if (ev.type === 'keypress') {
					ctrl = alt = this.modifier = 0;
				}
				else {
					// Don't handle remnant 'keyup'
					return;
				}
			}
		}

		if (ctrl) {
			if (this._handleCtrlCommand(ev)) {
				return;
			}
		}

		var charCode = ev.charCode;
		var keyCode = ev.keyCode;

		if ((window.ThisIsTheiOSApp || window.L.Browser.mac) &&
		    keyCode === this.keyCodes.BACKSPACE && this.modifier === app.UNOModifier.ALT) {
			// On macOS, Option+Backspace is the system word-delete shortcut. The document
			// core has no delete binding for Alt+Backspace (that combination is reserved
			// there as an Undo accelerator this key event never reaches), but Ctrl+Backspace
			// already deletes the previous word, so send that modifier instead.
			this.modifier = app.UNOModifier.CTRL;
		}

		var DEFAULT =0;
		//var MAC=1; use this when you encounter a MAC value

		if ((this.modifier == app.UNOModifier.ALT || this.modifier == app.UNOModifier.SHIFT + app.UNOModifier.ALT) &&
		    keyCode >= this.keyCodes.NUM0[DEFAULT] &&
		    keyCode !== this.keyCodes.F12) { // Alt+F12 opens a comment; Alt+F1-F11 stay as they were
			// Presumably a Mac or iOS client accessing a "special character". Just ignore the alt modifier.
			// But don't ignore it for Alt + non-printing keys.
			this.modifier -= alt;
			alt = 0;
		}

		var unoKeyCode = this._toUNOKeyCode(keyCode);

		// A key that types "+" is the ADD key for the document core, as on the desktop. On many
		// layouts "+" shares a key with "=" and reports the same keyCode, so check the character.
		if (ev.key === '+')
			unoKeyCode = UNOKey.ADD;
		// The same goes for "`", which the core knows as QUOTELEFT. Its keyCode 192 is a letter
		// such as "Ö" on other layouts.
		else if (ev.key === '`')
			unoKeyCode = UNOKey.QUOTELEFT;

		if (this.modifier) {
			unoKeyCode |= this.modifier;
			if (ev.type !== 'keyup' && (this.modifier !== shift || (keyCode === this.keyCodes.SPACE && !app.file.textCursor.visible))) {
				if (!this._map.isEditMode() && !this._isModifierNavigationKey(keyCode)) {
					ev.preventDefault();
					return;
				}
				// A word move, plain or selecting, can be answered here.
				if (this._map.isEditMode() && this._pressMovesCaretHere(ev, keyCode)) {
					ev.preventDefault();
					return;
				}
				if (keyEventFn) {
					keyEventFn('input', charCode, unoKeyCode);
					ev.preventDefault();
				}

				return;
			}
		}

		if (this._map.stateChangeHandler._items['.uno:SlideMasterPage'] === 'true') {
			if (!this._isMasterViewObjectKey(ev))
				ev.preventDefault();
			return;
		}

		if (app.impress.previewEditMode && app.impress.previewEditMode.active &&
			ev.type === 'keydown' && !this.modifier) {
			if ((ev.keyCode === this.keyCodes.DELETE || ev.keyCode === this.keyCodes.BACKSPACE) &&
				app.impress.previewShapeSelection) {
				this._map.sendUnoCommand('.uno:DeletePreviewShape');
				ev.preventDefault();
				return;
			}
			if (ev.keyCode === this.keyCodes.ESCAPE) { // Escape leaves preview edit mode.
				// A real canvas-page selection or an active text edit can coexist with the
				// mode; Escape belongs to that inner state and falls through, unless the
				// mode itself has a preview selection to clear.
				const hasInnerState = !app.impress.previewShapeSelection &&
					(app.file.textCursor.visible || app.definitions.graphicSelection.hasActiveSelection());
				if (!hasInnerState) {
					this._map.sendUnoCommand('.uno:LeavePreviewEdit');
					ev.preventDefault();
					return;
				}
			}
		}

		if (this._map.isEditMode()) {
			RenderManager.resetPreFetching();

			if (this._ignoreKeyEvent(ev)) {
				// key ignored
			}
			else if (ev.type === 'keydown') {
				if (window.mode.desktopView()
					&& keyCode === this.keyCodes.enter
					&& this._isFormatPaintbrushActiveOnCalcCell()) {
					this._clickCellCursor();
				}
				if (this._pressSwitchesPartHere(ev, keyCode)) {
					ev.preventDefault();
				}
				else if (this._pressMovesCellCursorHere(ev, keyCode)) {
					ev.preventDefault();
				}
				else if (this._pressMovesCaretHere(ev, keyCode)) {
					ev.preventDefault();
				}
				else if (this.handleOnKeyDownKeys[keyCode] && charCode === 0) {
					if (keyEventFn) {
						keyEventFn('input', charCode, unoKeyCode);
						if (!(this._map._textInput.hasAccessibilitySupport() && this._map._textInput.hasFocus() &&
							(keyCode === this.keyCodes.LEFT || keyCode === this.keyCodes.RIGHT))) {
							ev.preventDefault();
						} else {
							window.app.console.log('Map.Keyboard._handleKeyEvent: default not prevented for left or right arrow.');
						}
					}
				}
				if (this._map._debug.tileInvalidationsOn) {
					this._map._debug.addTileInvalidationKeypress();
				}
			}
			else if ((ev.type === 'keypress') && (!this.handleOnKeyDownKeys[keyCode] || charCode !== 0)) {
				if (keyCode === this.keyCodes.BACKSPACE || keyCode === this.keyCodes.DELETE || keyCode === this.keyCodes.enter)
				{
					// handled generically in TextInput.js
					window.app.console.log('Ignore backspace/delete/enter keypress');
					return;
				}
				if (charCode === keyCode && charCode !== this.keyCodes.enter) {
					// Chrome sets keyCode = charCode for printable keys
					// while LO requires it to be 0
					keyCode = 0;
					unoKeyCode = this._toUNOKeyCode(keyCode);
				}
				if (this._map._debug.tileInvalidationsOn) {
					this._map._debug.addTileInvalidationKeypress();
				}

				if (keyEventFn) {
					keyEventFn('input', charCode, unoKeyCode);
				}
			}
			else if (ev.type === 'keyup') {
				const releaseStaysHere = this._heldKeysMoveCaretHere.get(keyCode) === true ||
					this._heldKeysSwitchPartHere.has(keyCode) ||
					this._heldKeysMoveCellCursorHere.get(keyCode) === true ||
					this._heldKeysTakenBySelection.has(keyCode);
				this._heldKeysMoveCaretHere.delete(keyCode);
				this._heldKeysSwitchPartHere.delete(keyCode);
				this._heldKeysMoveCellCursorHere.delete(keyCode);
				this._heldKeysTakenBySelection.delete(keyCode);
				if (!releaseStaysHere &&
				    ((this.handleOnKeyDownKeys[keyCode] && charCode === 0) ||
				    (this.modifier) ||
				    unoKeyCode === UNOKey.RETURN)) {
					if (keyEventFn) {
						keyEventFn('up', charCode, unoKeyCode);
					}
				} else {
					// was handled as textinput
				}
			}
			if (keyCode === this.keyCodes.TAB) {
				// tab would change focus to other DOM elements
				ev.preventDefault();
			}
		}
		else if (ev.type === 'keydown') {
			var key = ev.keyCode;
			var map = this._map;
			if (['ArrowLeft', 'ArrowRight', 'ArrowUp', 'ArrowDown', 'Home', 'End'].includes(ev.code)) {
				keyEventFn('input', charCode, unoKeyCode);
			}
			else if ((ev.code === 'PageUp' || ev.code === 'PageDown') &&
					this._isShiftOnly(ev) && map.getDocType() === 'spreadsheet') {
				keyEventFn('input', charCode, unoKeyCode);
				ev.preventDefault();
			}
			else if (key === this.keyCodes.F5) {
				// F5 opens the navigator, which is for reading too.
				keyEventFn('input', charCode, unoKeyCode);
				ev.preventDefault();
			}
			else if (key in this._zoomKeys) {
				const requestedZoom =
					app.zoomControl.getTargetZoom() +
					(ev.shiftKey ? 3 : 1) * this._zoomKeys[key];
				app.zoomControl.zoomTo(requestedZoom, undefined, true);
			}
			else if (ev.key && ev.key.length === 1 && !ev.ctrlKey && !ev.altKey && !map.isEditMode()) {
				map.uiManager.showViewModeAttention();
			}
		}

		window.L.DomEvent.stopPropagation(ev);
	},

	// Moves the caret here when the cached text answers the press, and notes for the release
	// whether the server saw a press of the key. Once one press went to the server, the release
	// goes there too.
	_pressMovesCaretHere: function (ev, keyCode) {
		const here = this._moveCaretHere(ev, keyCode);
		const held = this._heldKeysMoveCaretHere;
		held.set(keyCode, here && held.get(keyCode) !== false);
		return here;
	},

	/**
	 * Move the cell cursor here for the press of a key that the client
	 * handles, and note for the release whether the server saw a press of
	 * the key.
	 */
	_pressMovesCellCursorHere(ev, keyCode) {
		const here = this._moveCellCursorHere(ev, keyCode);
		const held = this._heldKeysMoveCellCursorHere;
		held.set(keyCode, here && held.get(keyCode) !== false);
		return here;
	},

	/**
	 * Move the cell cursor locally for a key press in a spreadsheet.
	 *
	 * Some keys are still sent to the engine, when the move depends on
	 * state that only the engine can handle.
	 *
	 * @returns {boolean} True when the key was handled here.
	 */
	_moveCellCursorHere(ev, keyCode) {
		if (ev.type !== 'keydown' || ev.isComposing)
			return false;

		if (this._map.getDocType() !== 'spreadsheet' || this._map.getWinId() !== 0)
			return false;

		const shift = this.modifier === app.UNOModifier.SHIFT;
		if (this.modifier !== 0 && !shift)
			return false;

		const docLayer = this._map._docLayer;
		if (!docLayer.canMoveCellCursorHere())
			return false;

		let colSteps = 0;
		let rowSteps = 0;
		let page = null;

		switch (keyCode) {
		case this.keyCodes.LEFT:
			colSteps = -1;
			break;
		case this.keyCodes.RIGHT:
			colSteps = 1;
			break;
		case this.keyCodes.UP:
			rowSteps = -1;
			break;
		case this.keyCodes.DOWN:
			rowSteps = 1;
			break;
		case this.keyCodes.PAGEUP:
			page = cool.IndexDirection.Backward;
			break;
		case this.keyCodes.PAGEDOWN:
			page = cool.IndexDirection.Forward;
			break;
		default:
			return false;
		}

		// A sheet laid out right to left is shown mirrored, so Left goes to the next column and
		// Right to the one before.
		if (docLayer.isCalcRTL())
			colSteps = -colSteps;

		// Shift extends the selection from its moving end.
		if (shift) {
			if (!docLayer.canExtendCellSelectionHere())
				return false;
			if (page !== null)
				docLayer.pageCellSelectionHere(page);
			else
				docLayer.extendCellSelectionHere(colSteps, rowSteps);
			return true;
		}

		if (page !== null)
			docLayer.pageCellCursorHere(page);
		else
			docLayer.moveCellCursorHere(colSteps, rowSteps);
		return true;
	},

	// Switches to the slide before or after for a plain PageUp or PageDown, in a presentation or
	// drawing drawn from objects while no text is edited. The slide shows at once from the
	// objects the client holds, and the server follows. True when the key was taken here.
	_pressSwitchesPartHere: function (ev, keyCode) {
		if (ev.type !== 'keydown' || this.modifier !== 0)
			return false;
		if (keyCode !== this.keyCodes.PAGEUP && keyCode !== this.keyCodes.PAGEDOWN)
			return false;
		if (!RenderManager.drawsSlidesFromVectors() || this._map.getWinId() !== 0)
			return false;
		const docType = this._map.getDocType();
		if (docType !== 'presentation' && docType !== 'drawing')
			return false;
		if (app.file.textCursor.visible)
			return false;
		this._selectPartForKey(ev);
		this._heldKeysSwitchPartHere.add(keyCode);
		return true;
	},

	// Moves the caret here for an arrow key, Home or End, in a document drawn from vector
	// primitives, or for an arrow key over an image anchored to the text. The word modifier
	// moves by word, Control with Home or End goes to an end of the text, and Shift selects
	// text to the caret. True when the caret moved here.
	_moveCaretHere: function (ev, keyCode) {
		if (ev.type !== 'keydown' || ev.isComposing)
			return false;
		const shift = app.UNOModifier.SHIFT;
		// On macOS Option moves by word, and Command goes to the end of the line.
		const wordModifier = window.L.Browser.mac ? app.UNOModifier.ALT : app.UNOModifier.CTRL;
		const extend = (this.modifier & shift) !== 0;
		const others = this.modifier & ~shift;
		if (others && others !== wordModifier)
			return false;
		// the document has no caret position beside an image anchored to the text
		const textInput = this._map._textInput;
		if (textInput.hasAccessibilitySupport() && !others && !extend && this._map.getWinId() === 0
			&& (keyCode === this.keyCodes.LEFT || keyCode === this.keyCodes.RIGHT))
			return textInput.stepOverAnchoredImage(keyCode === this.keyCodes.LEFT ? -1 : 1, ev);
		if (!RenderManager.drawsFromPrimitives() || this._map.getWinId() !== 0)
			return false;
		// With accessibility support the browser moves the caret of the text area on these
		// keys.
		if (this._map._textInput.hasAccessibilitySupport())
			return false;
		if (others) {
			if (keyCode === this.keyCodes.LEFT)
				return RenderManager.moveCaretByWord(-1, extend);
			if (keyCode === this.keyCodes.RIGHT)
				return RenderManager.moveCaretByWord(1, extend);
			if (others !== app.UNOModifier.CTRL)
				return false;
			if (keyCode === this.keyCodes.HOME)
				return RenderManager.moveCaretToTextEdge(-1, extend);
			if (keyCode === this.keyCodes.END)
				return RenderManager.moveCaretToTextEdge(1, extend);
			return false;
		}
		switch (keyCode) {
		case this.keyCodes.LEFT:
			return RenderManager.moveCaretByCharacter(-1, extend);
		case this.keyCodes.RIGHT:
			return RenderManager.moveCaretByCharacter(1, extend);
		case this.keyCodes.UP:
			return RenderManager.moveCaretByLine(-1, extend);
		case this.keyCodes.DOWN:
			return RenderManager.moveCaretByLine(1, extend);
		case this.keyCodes.HOME:
			return RenderManager.moveCaretToLineEdge(-1, extend);
		case this.keyCodes.END:
			return RenderManager.moveCaretToLineEdge(1, extend);
		}
		return false;
	},

	_isCtrlKey: function (e) {
		if (window.ThisIsTheiOSApp || window.L.Browser.mac)
			return e.metaKey;
		else
			return e.ctrlKey;
	},

	_isFormatPaintbrushActiveOnCalcCell: function () {
		if (this._map.getDocType() !== 'spreadsheet')
			return false;
		if (this._map._docLayer.insertMode)
			return false;
		return this._map.stateChangeHandler.getItemValue('.uno:FormatPaintbrush') === 'true';
	},

	// Simulates a click on the cell cursor, which is needed to apply
	// the format paintbrush in calc when pressing enter on a cell
	// with the paintbrush active.
	_clickCellCursor: function () {
		var center = app.calc.cellCursor.rectangle.center;
		var x = Math.round(center[0]);
		var y = Math.round(center[1]);
		this._map._docLayer._postMouseEvent('buttondown', x, y, 1, 1, 0);
		this._map._docLayer._postMouseEvent('buttonup', x, y, 1, 1, 0);
	},

	// Keys that should still be sent to core with modifiers in read-only mode.
	_isModifierNavigationKey: function (keyCode) {
		return (keyCode >= this.keyCodes.PAGEUP && keyCode <= this.keyCodes.DOWN) ||
			keyCode === this.keyCodes.A ||
			(keyCode >= this.keyCodes.F1 && keyCode <= this.keyCodes.F12);
	},

	// _handleUndoRedoKey - Ctrl+Y and Ctrl+Shift+Z redo, and Ctrl+Z undoes, the last change of
	// the document. Returns true when the key was one of them. The key marks the user as active,
	// because the socket sends nothing while the user counts as inactive.
	_handleUndoRedoKey: function (e) {
		if (
			(this._isCtrlKey(e) && e.keyCode === this.keyCodes.Y) ||
			(this._isCtrlKey(e) && e.shiftKey && e.keyCode === this.keyCodes.Z)
		) {
			app.idleHandler.notifyActive();
			app.socket.sendMessage('uno .uno:Redo');
			e.preventDefault();
			return true;
		}

		if (this._isCtrlKey(e) && e.keyCode === this.keyCodes.Z) {
			app.idleHandler.notifyActive();
			app.socket.sendMessage('uno .uno:Undo');
			e.preventDefault();
			return true;
		}

		return false;
	},

	// _isTextField - the element takes typed text, and the browser undoes the typing in it.
	_isTextField: function (element) {
		if (!element)
			return false;
		if (element.isContentEditable || element.tagName === 'TEXTAREA')
			return true;
		return element.tagName === 'INPUT' && !element.readOnly &&
			!['button', 'checkbox', 'color', 'file', 'image', 'radio', 'range', 'reset', 'submit']
				.includes(element.type);
	},

	// The key code of a key event, for the key that it is on keydown and keyup. Safari gives a
	// keypress of c, v, or x the code of the lowercase character, which is the code that keydown
	// gives numpad 3, F7, or F9. Such a keypress gets the code of the letter key here.
	_letterKeyCode: function (e) {
		if (e.type === 'keypress') {
			for (const codes of [this.keyCodes.C, this.keyCodes.V, this.keyCodes.X]) {
				if (e.keyCode === codes[1])
					return codes[0];
			}
		}
		return e.keyCode;
	},

	// Given a DOM keyboard event that happened while the Control key was depressed,
	// triggers the appropriate action or coolwsd message.
	_handleCtrlCommand: function (e) {

		var DEFAULT =0;
		var MAC=1;
		var keyCode = this._letterKeyCode(e);
		if (this._map.uiManager.isUIBlocked())
			return;

		// Control
		if (e.keyCode == this.keyCodes.CTRL)
			return true;

		if (e.type !== 'keydown' && keyCode !== this.keyCodes.C[DEFAULT] && keyCode !== this.keyCodes.V[DEFAULT] && keyCode !== this.keyCodes.X[DEFAULT]) {
			e.preventDefault();
			return true;
		}

		// Control + INSERT
		if (this._isCtrlKey(e) && e.keyCode === this.keyCodes.INSERT) {
			return true;
		}

		if (keyCode !== this.keyCodes.C[DEFAULT] && keyCode !== this.keyCodes.V[DEFAULT] && keyCode !== this.keyCodes.X[DEFAULT]) {
			// not copy or paste
			e.preventDefault();
		}

		// CTRL + ALT + N for new document. This needs to be handled by the integrator.
		if (this._isCtrlKey(e) && e.altKey && e.keyCode === this.keyCodes.N) {
			this._map.fire('postMessage', {msgId: 'UI_CreateFile', args: { DocumentType: this._map.getDocType() }});
			e.preventDefault();
			return true;
		}

		// CTRL + SHIFT + L is added to the core side for writer. Others can also be checked.
		if (this._isCtrlKey(e) && e.shiftKey && e.keyCode === this.keyCodes.L && this._map.getDocType() !== 'text' && this._map.getDocType() !== 'spreadsheet') {
			app.socket.sendMessage('uno .uno:DefaultBullet');
			e.preventDefault();
			return true;
		}

		// CTRL + SHIFT + S in the Qt app goes to its Save As view, where the format is
		// chosen. The core's own Save As would pick a name without a format.
		if (window.detect(window.features.saveAsFormatChooser) && this._isCtrlKey(e) && e.shiftKey && !e.altKey && e.keyCode === this.keyCodes.S) {
			app.socket.sendMessage('uno .uno:SaveAs');
			e.preventDefault();
			return true;
		}

		// CTRL + ALT + O to open a document. This needs to be handled by the integrator.
		if (this._isCtrlKey(e) && e.altKey && e.keyCode === this.keyCodes.O) {
			this._map.fire('postMessage', { msgId: 'UI_OpenDocument' });
			e.preventDefault();
			return true;
		}

		if (this._isCtrlKey(e) && e.shiftKey && e.key === '?') {
			this._map.showHelp('keyboard-shortcuts-content');
			e.preventDefault();
			return true;
		}

		// Handles unformatted paste
		if (this._isCtrlKey(e) && e.shiftKey && keyCode === this.keyCodes.V[DEFAULT]) {
			return true;
		}

		// Collapse / expand notebookbar.
		if (this._isCtrlKey(e) && e.keyCode === this.keyCodes.F1) {
			if (this._map.uiManager.getCurrentMode() === 'notebookbar') {
				if (this._map.uiManager.isNotebookbarCollapsed())
					this._map.uiManager.extendNotebookbar();
				else
					this._map.uiManager.collapseNotebookbar();
			}
			return true;
		}

		if (this._isCtrlKey(e) && !e.shiftKey && e.keyCode === this.keyCodes.K) {
			this._map.sendUnoCommand('.uno:HyperlinkDialog');
			e.preventDefault();
			return true;
		}

		if (this._handleUndoRedoKey(e))
			return true;

		if (e.altKey || e.shiftKey) {

			// need to handle Ctrl + Alt + C separately for Firefox
			// Adding also CTRL + Alt + R combination for Safari users. R_MOD1_MOD2 combination is empty on the core side. So this should be safe.
			if ((keyCode === this.keyCodes.C[DEFAULT] || e.keyCode === this.keyCodes.R) && e.altKey) {
				this._map.insertComment();
				return true;
			}

			// Ctrl + Alt
			if (!e.shiftKey) {
				switch (keyCode) {
				case this.keyCodes.C[DEFAULT]: // c
				case this.keyCodes.M: // m
					this._map.insertComment();
					return true;
				case this.keyCodes.pageUp:
				case this.keyCodes.pageDown :
					if (this._map.getDocType() === 'spreadsheet') {
						var currentSelectedPart = this._map._docLayer._selectedPart;
						var parts = this._map._docLayer._parts;
						var partToSelect = 0;
						this._map._docLayer._clearReferences();

						if (e.keyCode === this.keyCodes.pageDown) {
							partToSelect = currentSelectedPart != parts - 1 ? currentSelectedPart + 1 : 0;
						}
						else {
							partToSelect = currentSelectedPart != 0 ? currentSelectedPart - 1 : parts - 1;
						}
						this._map.setPart(parseInt(partToSelect), /*external:*/ false, /*calledFromSetPartHandler:*/ true);
						return;
					}

				}
			} else if (e.altKey) {
				switch (e.keyCode) {
					case this.keyCodes.D: // Ctrl + Shift + Alt + d for tile debugging mode
						this._map._debug.toggle();
				}
			}

			return false;
		}
		/* Without specifying the key type, the messages are sent twice (both keydown/up) */

		// In the desktop app variants (CODA-W, CODA-Q, CODA-M) the
		// copy/cut/paste is driven by the document.oncopy/oncut/onpaste
		// handlers in Clipboard.js. Sending the UNO command here as well
		// would run the operation twice, e.g. paste the content twice.
		if (e.type === 'keydown' && window.ThisIsAnApp && !window.ThisIsTheWindowsApp && !window.ThisIsTheQtApp && !window.ThisIsTheMacOSApp) {
			// The Android WebView follows the key with a DOM copy, cut or paste event, which
			// the Clipboard.js handlers turn into the same UNO command, so the default is
			// prevented here and the command is sent once.
			if (window.ThisIsTheAndroidApp)
				e.preventDefault();
			if (keyCode === this.keyCodes.C[DEFAULT]) {
				app.socket.sendMessage('uno .uno:Copy');
				return true;
			}
			else if (keyCode === this.keyCodes.V[DEFAULT]) {
				app.socket.sendMessage('uno .uno:Paste');
				return true;
			}
			else if (keyCode === this.keyCodes.X[DEFAULT]) {
				app.socket.sendMessage('uno .uno:Cut');
				return true;
			}
		}

		// A key that types "`" goes to the document core as QUOTELEFT, whatever key it is on the
		// layout. On some layouts it shares a key with "," and reports the keyCode of ",".
		if (e.key === '`')
			return false;

		switch (keyCode) {
		case this.keyCodes.NUM3[DEFAULT]: // 3
			if (this._map.getDocType() === 'spreadsheet') {
				app.socket.sendMessage('uno .uno:SetOptimalColumnWidthDirect');
				app.socket.sendMessage('commandvalues command=.uno:ViewRowColumnHeaders');
				return true;
			}
			return false;
		case this.keyCodes.NUM5[DEFAULT]: // 5
			if (this._map.getDocType() === 'spreadsheet') {
				app.socket.sendMessage('uno .uno:Strikeout');
				return true;
			}
			return false;
		case this.keyCodes.C[DEFAULT]: // 'C'
		case this.keyCodes.X[DEFAULT]: // 'X'
		case this.keyCodes.LEFTWINDOWKEY[MAC]: // Left Cmd (Safari)
		case this.keyCodes.RIGHTWINDOWKEY[MAC]: // Right Cmd (Safari)
			// we prepare for a copy or cut event
			// slide operations are handled differently avoid changing focus
			var slidePreviewFocused = this._map._docLayer._preview && this._map._docLayer._preview.partsFocused;
			if (!slidePreviewFocused)
				this._map.focus();
			// Not sure if the commented code is still used, so I didn't remove it.
			// Anyhow, by when editable area is populated with the focused paragraph
			// we can't select its content or on next editing the content is overwritten.
			// this._map._textInput.select();
			return true;
		case this.keyCodes.V[DEFAULT]: // v
			return true;
		case this.keyCodes.F1: // f1
			app.socket.sendMessage('uno .uno:NoteVisible');
			return true;
		case this.keyCodes.COMMA: // ,
			app.socket.sendMessage('uno .uno:SubScript');
			return true;
		case this.keyCodes.PERIOD: // .
			app.socket.sendMessage('uno .uno:SuperScript');
			return true;
		}
		if (e.type === 'keypress' && (e.ctrlKey || e.metaKey) &&
			(keyCode === this.keyCodes.C[DEFAULT] ||keyCode === this.keyCodes.V[DEFAULT] || keyCode === this.keyCodes.X[DEFAULT])) {
			// need to handle this separately for Firefox
			return true;
		}
		return false;
	},
});
