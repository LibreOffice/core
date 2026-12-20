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
 * JSDialog.FormulabarEdit - text field in the fromulabar
 *
 * Example JSON:
 * {
 *     id: 'id',
 *     type: 'formulabaredit',
 *     test: 'text content\nsecond line',
 *     cursor: true,
 *     enabled: false
 * }
 *
 * 'cursor' specifies if user can type into the field or it is readonly
 * 'enabled' editable field can be temporarily disabled
 */

/* global JSDialog FormulaBarSelectionHandle cool app _ */

var scrollToCursorTimeout = null;

// Keys that change only a modifier or lock state, so they neither edit text nor move the caret.
const STATE_KEYS = [
	'Shift',
	'Control',
	'Alt',
	'Meta',
	'AltGraph',
	'CapsLock',
	'NumLock',
	'ScrollLock',
	'Fn',
	'FnLock',
	'ContextMenu',
];

function _sendSelection(edit, builder, id) {
	if (document.activeElement != edit)
		return;

	var selection = document.getSelection();
	if (!selection)
		return;

	var anchorOffset = selection.anchorOffset;
	var focusOffset = selection.focusOffset;
	var startPos = 0;
	var endPos = 0;
	var startPara;
	var endPara;

	if (selection.anchorNode == edit) {
		// The offset counts the children of the layer.
		startPara = endPara = _placeOfChild(edit, (child, index) => index === anchorOffset).line;
	} else {
		// The offset counts inside the character that holds the end of the selection.
		const placeOfNode = (node) =>
			_placeOfChild(edit, (child) => child === node || child.firstChild === node);
		const start = placeOfNode(selection.anchorNode);
		const end = placeOfNode(selection.focusNode);
		startPos = start.column;
		startPara = start.line;
		endPos = end.column;
		endPara = end.line;
	}

	var selection = (startPos + anchorOffset) + ';' + (endPos + focusOffset) + ';' + startPara + ';' + endPara;
	builder.callback('edit', 'textselection', {id: id}, selection, builder);
}

// The line and the column that a child of the text layer starts at, or the place after the last
// child when isChild accepts none. isChild gets a child and its index.
function _placeOfChild(textLayer, isChild) {
	let index = 0;
	let end = { line: 0, column: 0 };
	const place = _walkText(textLayer, (child, line, column, isBreak) => {
		if (isChild(child, index++))
			return { line: line, column: column };

		end = isBreak ? { line: line + 1, column: 0 } : { line: line, column: column + 1 };
		return undefined;
	});

	return place || end;
}

// Calls visit for each child of the text layer, with the line and the column that the child
// starts at and with whether it is a line break. The layer holds one span per character and a br
// per line break. The walk ends when visit returns a value, and that value is the result.
function _walkText(textLayer, visit) {
	let line = 0;
	let column = 0;
	for (const child of textLayer.children) {
		const isBreak = child.tagName === 'BR';
		const result = visit(child, line, column, isBreak);
		if (result !== undefined)
			return result;

		if (isBreak) {
			line++;
			column = 0;
		} else {
			column++;
		}
	}

	return undefined;
}

// The line and the column of the character under a point, or null off the text.
function _findPlaceAtPoint(textLayer, clientX, clientY) {
	let node;
	if (document.caretPositionFromPoint) {
		const position = document.caretPositionFromPoint(clientX, clientY);
		node = position ? position.offsetNode : null;
	} else {
		const range = document.caretRangeFromPoint(clientX, clientY);
		node = range ? range.startContainer : null;
	}

	if (!node || !textLayer.contains(node) || textLayer === node)
		return null;

	if (node instanceof Text)
		node = node.parentElement;

	const place = _walkText(textLayer, (child, line, column) =>
		child === node ? { line: line, column: column } : undefined);

	return place || null;
}

// Whether a character reads from right to left, so that the place before it is at its right edge.
// previous and next are its neighbours in the text, each with the edges of its box. Text that reads
// from right to left has the next character at the left edge of a character. Only a neighbour on
// the same row whose box touches counts, and a character with no such neighbour reads the way the
// layer does. A mark that is drawn over its letter has a box of no width, so it takes its direction
// from a neighbour that has a width.
function _readsRightToLeft(character, previous, next, layerReadsRightToLeft) {
	const hasWidth = (box) => box.right - box.left >= 1;
	const touches = (edge, other, otherEdge) =>
		other !== undefined &&
		!other.isBreak &&
		(hasWidth(character) || hasWidth(other)) &&
		other.line === character.line &&
		Math.abs(other.top - character.top) < 1 &&
		Math.abs(character[edge] - other[otherEdge]) < 1;

	if (touches('left', next, 'right') || touches('right', previous, 'left'))
		return true;
	if (touches('right', next, 'left') || touches('left', previous, 'right'))
		return false;

	return layerReadsRightToLeft;
}

function _lineHeight(textLayer) {
	return parseFloat(getComputedStyle(textLayer).lineHeight) || 0;
}

// The children of the text layer, each with its line, its column, and whether it is a line break.
function _textChildren(textLayer) {
	const children = [];
	_walkText(textLayer, (child, line, column, isBreak) => {
		children.push({ child: child, line: line, column: column, isBreak: isBreak });
		return undefined;
	});

	return children;
}

// The boxes of the given children of the text layer that are drawn, in the order of the text. The
// edges of each box count from left and top, which are where the layer is now in client
// coordinates. A character takes its direction from the characters before and after it in children.
function _measure(textLayer, children) {
	const layer = textLayer.getBoundingClientRect();

	const characters = [];
	for (const { child, line, column, isBreak } of children) {
		const box = child.getBoundingClientRect();
		if (box.height > 0) {
			characters.push({
				line: line,
				column: column,
				isBreak: isBreak,
				left: box.left - layer.left,
				right: box.right - layer.left,
				top: box.top - layer.top,
				bottom: box.bottom - layer.top,
			});
		}
	}

	const layerReadsRightToLeft = getComputedStyle(textLayer).direction === 'rtl';
	characters.forEach((character, index) => {
		character.rightToLeft = !character.isBreak && _readsRightToLeft(
			character, characters[index - 1], characters[index + 1], layerReadsRightToLeft);
	});

	return {
		left: layer.left,
		top: layer.top,
		lineHeight: _lineHeight(textLayer),
		characters: characters,
	};
}

// The boxes of all the children of the text layer that are drawn.
function _drawnCharacters(textLayer) {
	return _measure(textLayer, _textChildren(textLayer));
}

// The place between two characters that is nearest to a point, as a line and a column. The row
// nearest to the point is taken first, then the nearest edge of a character on that row. It is null
// when the layer has no text.
function _findNearestPlace(textLayer, clientX, clientY) {
	const drawn = _drawnCharacters(textLayer);
	const pointX = clientX - drawn.left;
	const pointY = clientY - drawn.top;

	// A row is as tall as a line of text, around the middle of the box of a character. The box
	// can be taller than the line, and the rows are one line apart, so every point between two
	// rows is in one row only.
	const halfLine = drawn.lineHeight / 2;

	let nearest = null;
	const offer = (character, column, x) => {
		const middle = (character.top + character.bottom) / 2;
		const rowDistance = Math.max(Math.abs(pointY - middle) - halfLine, 0);
		const distance = Math.abs(pointX - x);
		if (
			nearest === null ||
			rowDistance < nearest.rowDistance ||
			(rowDistance === nearest.rowDistance && distance < nearest.distance)
		)
			nearest = { line: character.line, column: column, rowDistance: rowDistance, distance: distance };
	};

	for (const character of drawn.characters) {
		// A line break stands at the end of its line.
		if (character.isBreak) {
			offer(character, character.column, character.left);
			continue;
		}

		const rightToLeft = character.rightToLeft;
		offer(character, character.column, rightToLeft ? character.right : character.left);
		offer(character, character.column + 1, rightToLeft ? character.left : character.right);
	}

	// Text that ends with a line break has an empty last line. The line has one place, on the
	// row below the line break.
	const last = drawn.characters[drawn.characters.length - 1];
	if (last && last.isBreak) {
		const emptyLine = {
			line: last.line + 1,
			top: last.top + drawn.lineHeight,
			bottom: last.bottom + drawn.lineHeight,
		};
		offer(emptyLine, 0, last.left);
	}

	return nearest ? { line: nearest.line, column: nearest.column } : null;
}

// Where the handles of a selection stand, in client coordinates, or null when the selection holds
// no character. The start handle stands at the edge that the first selected character is read from,
// and the end handle at the edge that the last one is read to.
function _handlePlaces(textLayer, startLine, startColumn, endLine, endColumn) {
	const children = _textChildren(textLayer);
	const selected = [];
	children.forEach((character, index) => {
		if (
			!character.isBreak &&
			(character.line > startLine ||
				(character.line === startLine && character.column >= startColumn)) &&
			(character.line < endLine ||
				(character.line === endLine && character.column < endColumn))
		)
			selected.push(index);
	});

	if (!selected.length)
		return null;

	// Only the first and the last selected character are measured, each with the character
	// before and after it, which tell its direction.
	const firstIndex = selected[0];
	const lastIndex = selected[selected.length - 1];
	const wanted = children.filter((character, index) =>
		Math.abs(index - firstIndex) <= 1 || Math.abs(index - lastIndex) <= 1);
	const drawn = _measure(textLayer, wanted);
	const drawnAt = (index) => drawn.characters.find((character) =>
		character.line === children[index].line && character.column === children[index].column);

	const first = drawnAt(firstIndex);
	const last = drawnAt(lastIndex);
	if (!first || !last)
		return null;

	return {
		start: {
			x: drawn.left + (first.rightToLeft ? first.right : first.left),
			y: drawn.top + first.bottom,
			rightToLeft: first.rightToLeft,
		},
		end: {
			x: drawn.left + (last.rightToLeft ? last.left : last.right),
			y: drawn.top + last.bottom,
			rightToLeft: last.rightToLeft,
		},
	};
}

function _lineTexts(textLayer) {
	const lines = [''];
	for (const child of textLayer.children) {
		if (child.tagName === 'BR')
			lines.push('');
		else
			lines[lines.length - 1] += child.textContent;
	}

	return lines;
}

// The word the column stands on, or null on whitespace, on punctuation and past the text.
function _wordAround(text, column) {
	if (column < 0 || column >= text.length)
		return null;

	const word = cool.segmenter('word').segment(text).containing(column);
	return word && word.isWordLike
		? { start: word.index, end: word.index + word.segment.length }
		: null;
}

// The last tap, kept outside the control so a rebuild of the field does not lose the count.
// answered is true once that tap has chosen a word of its own.
let _lastTap = null;

function _goesWithLastTap(point) {
	return (
		_lastTap !== null &&
		Date.now() - _lastTap.time < app.LOUtil.tapsTogetherTime &&
		Math.abs(point.clientX - _lastTap.x) < app.LOUtil.tapsTogetherDistance &&
		Math.abs(point.clientY - _lastTap.y) < app.LOUtil.tapsTogetherDistance
	);
}

// A fourth tap starts the count again from one.
function _countTap(point) {
	const count = _goesWithLastTap(point) && _lastTap.count < 3 ? _lastTap.count + 1 : 1;
	_lastTap = {
		x: point.clientX,
		y: point.clientY,
		time: Date.now(),
		count: count,
		answered: false,
	};
	return count;
}

// True when the mouse event comes from a tap that has chosen a word already. The browser makes
// those events a moment after the touch ends, at the place the finger left.
function _answeredTap(event) {
	return _lastTap !== null && _lastTap.answered && _goesWithLastTap(event);
}

function _appendText(cursorLayer, text, style) {
	var span = window.L.DomUtil.create('span', style);
	span.innerText = text;
	cursorLayer.appendChild(span);
	return span;
}

function _appendNewLine(cursorLayer) {
	cursorLayer.appendChild(window.L.DomUtil.create('br', ''));
}

function _appendCursor(cursorLayer) {
	var cursor = window.L.DomUtil.create('span', 'cursor');
	cursorLayer.appendChild(cursor);
	return cursor;
}

// Draws a selection of the text and places the two handles at its ends. text has the lines of the
// text. The cursor is at endX on line endY, which is before the start in a reversed selection.
function _setSelection(field, text, startX, endX, startY, endY) {
	const { textLayer, cursorLayer, handles } = field;
	var newCursorLayer = document.createDocumentFragment();

	var reversedSelection = false;
	if (endY == startY && endX < startX) {
		reversedSelection = true;

		var tmp = startX;
		startX = endX;
		endX = tmp;
	}

	if (endY < startY) {
		reversedSelection = true;

		var tmp = startY;
		startY = endY;
		endY = tmp;

		tmp = startX;
		startX = endX;
		endX = tmp;
	}

	for (var i in text) {
		var line = text[i];

		if (i < startY) {
			_appendText(newCursorLayer, line, '');
			_appendNewLine(newCursorLayer);
		} else if (i == startY) {
			_appendText(newCursorLayer, line.substr(0, startX), '');

			if (reversedSelection)
				var cursor = _appendCursor(newCursorLayer);

			_appendText(newCursorLayer,
				line.substr(startX, startY == endY ? endX - startX : undefined),
				((startX != endX || startY != endY) ? 'selection' : ''));

			if (startY == endY) {
				if (!reversedSelection)
					cursor = _appendCursor(newCursorLayer);

				_appendText(newCursorLayer, line.substr(endX), '');
				_appendNewLine(newCursorLayer);
			} else
				_appendNewLine(newCursorLayer);
		} else if (i > startY && i < endY) {
			_appendText(newCursorLayer, line, 'selection');
			_appendNewLine(newCursorLayer);
		} else if (i == endY && endY != startY) {
			_appendText(newCursorLayer, line.substr(0, endX), 'selection');
			if (!reversedSelection)
				cursor = _appendCursor(newCursorLayer);
			_appendText(newCursorLayer, line.substr(endX), '');
			_appendNewLine(newCursorLayer);
		} else if (i > endY) {
			_appendText(newCursorLayer, line, '');
			_appendNewLine(newCursorLayer);
		}
	}

	cursorLayer.textContent = '';
	cursorLayer.appendChild(newCursorLayer);

	// possible after cursor is added to the DOM
	if (cursor) {
		if (scrollToCursorTimeout)
			clearTimeout(scrollToCursorTimeout);

		// put scrol at the end of the task queue so we will not scroll multiple times
		// during one session of processing events where multiple setSelection actions
		// can be found, profiling shows it is heavy operation
		scrollToCursorTimeout = setTimeout(function () {
			var blockOption = JSDialog.ScrollIntoViewBlockOption('nearest');
			cursor.scrollIntoView({behavior: 'smooth', block: blockOption, inline: 'nearest'});
			scrollToCursorTimeout = null;
		}, 0);
	}

	// A handle under drag moves the end of the selection that holds the cursor. It becomes the
	// handle of the other end when it passes the end that stays in place.
	const dragged = [handles.start, handles.end].find((handle) => handle.isDragging());
	const exchanged = dragged && dragged !== (reversedSelection ? handles.start : handles.end);
	const startHandle = exchanged ? handles.end : handles.start;
	const endHandle = exchanged ? handles.start : handles.end;

	startHandle.otherEnd = { line: endY, column: endX };
	endHandle.otherEnd = { line: startY, column: startX };

	// The handles hide when the selection holds no character that is drawn, as an empty
	// selection and a selection of one line break do. A handle under drag stays where it is,
	// because the finger still holds it and moves it on.
	const places = _handlePlaces(textLayer, startY, startX, endY, endX);
	if (!places) {
		[startHandle, endHandle].forEach((handle) => {
			if (!handle.isDragging())
				handle.requestVisible(false);
		});
		return;
	}

	const cursorLayerPosition = cursorLayer.getBoundingClientRect();

	// A handle hangs on the side of its place that is away from the selection, which is the
	// other side for a character that reads from right to left.
	startHandle.setSide(places.start.rightToLeft ? 'end' : 'start');
	startHandle.setPosition(new cool.SimplePoint(places.start.x - cursorLayerPosition.left, places.start.y - cursorLayerPosition.top));
	startHandle.requestVisible(true);

	endHandle.setSide(places.end.rightToLeft ? 'start' : 'end');
	endHandle.setPosition(new cool.SimplePoint(places.end.x - cursorLayerPosition.left, places.end.y - cursorLayerPosition.top));
	endHandle.requestVisible(true);
}

function _selectAllText(textLayer, builder, id) {
	const lines = _lineTexts(textLayer);
	const endY = lines.length - 1;
	const endX = lines[endY].length;

	builder.callback(
		'edit',
		'textselection',
		{ id: id },
		'0;' + endX + ';0;' + endY,
		builder,
	);
}

// On a touch device a long press selects the whole formula and offers Cut, Copy and Paste in the
// mobile wizard.
function _addLongPressContextMenu(
	textLayer,
	container,
	builder,
	isInactive,
	grabEditFocus,
) {
	let menuShownForThisPress = false;
	let touchActive = false;
	let longPressTimer = null;

	function clearLongPress() {
		if (longPressTimer) {
			clearTimeout(longPressTimer);
			longPressTimer = null;
		}
	}

	function clearNativeSelection() {
		const selection = document.getSelection();
		if (selection) selection.removeAllRanges();
		if (document.activeElement === textLayer) textLayer.blur();
	}

	function showFormulabarContextMenu() {
		if (menuShownForThisPress) return;
		if (!container.isConnected) return;
		if (isInactive()) return;
		if (!builder.map.isEditMode()) return;
		menuShownForThisPress = true;

		grabEditFocus(false);
		_selectAllText(textLayer, builder, container.id);
		clearNativeSelection();

		// Show the same mobile-wizard popup a cell long-press shows.
		const menu = {
			cut: { name: _('Cut'), command: '.uno:Cut' },
			copy: { name: _('Copy'), command: '.uno:Copy' },
			paste: { name: _('Paste'), command: '.uno:Paste' },
		};
		const menuData =
			window.L.Control.JSDialogBuilder.getMenuStructureForMobileWizard(
				menu,
				true,
				'',
			);
		menuData.keepFormulabarVisible = true;
		window.contextMenuWizard = true;
		builder.map.fire('mobilewizard', { data: menuData });
	}

	function onTouchEnd(event) {
		touchActive = event.touches.length > 0;
		clearLongPress();
	}

	textLayer.addEventListener('contextmenu', function (event) {
		event.preventDefault();
		if (!touchActive) menuShownForThisPress = false;
		clearLongPress();
		showFormulabarContextMenu();
	});

	// Detect the long press manually.
	textLayer.addEventListener('touchstart', function () {
		if (isInactive()) return;
		touchActive = true;
		menuShownForThisPress = false;
		clearLongPress();
		longPressTimer = setTimeout(function () {
			longPressTimer = null;
			showFormulabarContextMenu();
		}, app.LOUtil.longPressTime);
	});

	// A moving finger is a scroll or selection drag, not a long-press.
	textLayer.addEventListener('touchmove', clearLongPress);

	textLayer.addEventListener('touchend', onTouchEnd);
	textLayer.addEventListener('touchcancel', onTouchEnd);
}

function _formulabarEditControl(parentContainer, data, builder) {
	var container = window.L.DomUtil.create('div', 'ui-custom-textarea ' + builder.options.cssClass, parentContainer);
	var wrapper = window.L.DomUtil.create('div', 'ui-custom-textarea-overflow-wrapper ' + builder.options.cssClass, container);
	container.id = data.id;

	var textLayer = window.L.DomUtil.create('div', 'ui-custom-textarea-text-layer ' + builder.options.cssClass, wrapper);

	if (data.enabled !== false)
		textLayer.setAttribute('contenteditable', 'true');
	textLayer.setAttribute('spellcheck', 'false');

	textLayer.setAttribute('role', 'textbox');
	textLayer.setAttribute('aria-multiline', 'true');
	textLayer.setAttribute('aria-label', _('Formula bar'));

	textLayer.setAttribute('tabindex', data.enabled === false ? '-1' : '0');

	var cursorLayer = window.L.DomUtil.create('div', 'ui-custom-textarea-cursor-layer ' + builder.options.cssClass, wrapper);
	var handleLayer = window.L.DomUtil.create('div', 'ui-custom-textarea-handle-layer ' + builder.options.cssClass, wrapper);

	// The handle layer moves with the scroll of the text. This listener is added before the
	// handles add theirs, so the layer is at its new place when a handle looks whether it is
	// in view.
	wrapper.addEventListener('scroll', () => {
		app.layoutingService.appendLayoutingTask(() => {
			handleLayer.style.top = `${-wrapper.scrollTop}px`;
		});
	});

	// The text that a drag of a handle selects in. The dragged end comes last in the selection,
	// so it holds the cursor and the formula bar scrolls to it.
	const handleText = {
		nearestPlace: (point) => _findNearestPlace(textLayer, point[0], point[1]),
		lineHeight: () => _lineHeight(textLayer),
		select: (anchor, place) => {
			const selection = `${anchor.column};${place.column};${anchor.line};${place.line}`;
			builder.callback('edit', 'textselection', {id: container.id}, selection, builder);
		},
	};
	const handles = {
		start: new FormulaBarSelectionHandle(wrapper, handleLayer, 'start', handleText),
		end: new FormulaBarSelectionHandle(wrapper, handleLayer, 'end', handleText),
	};
	handles.start.otherHandle = handles.end;
	handles.end.otherHandle = handles.start;

	const field = {
		textLayer: textLayer,
		cursorLayer: cursorLayer,
		handles: handles,
	};

	// Text spans of the references, "startX;endX;startY;endY" like the selection.
	let referenceMarks = [];

	const isInsideMark = function (mark, line, column) {
		const afterStart =
			line > mark.startY || (line === mark.startY && column >= mark.startX);
		const beforeEnd =
			line < mark.endY || (line === mark.endY && column < mark.endX);
		return afterStart && beforeEnd;
	};

	// One span per character, a br per line break.
	const applyReferenceMarks = function () {
		_walkText(textLayer, (child, line, column, isBreak) => {
			if (!isBreak) {
				const mark = referenceMarks.find((candidate) =>
					isInsideMark(candidate, line, column),
				);
				child.style.color = mark ? '#' + mark.color : '';
			}
			return undefined;
		});
	};

	container.setReferenceMarks = function (marks) {
		referenceMarks = [];
		for (const mark of marks) {
			if (!mark.selection) continue;
			const parts = mark.selection.split(';').map(Number);
			referenceMarks.push({
				startX: parts[0],
				endX: parts[1],
				startY: parts[2],
				endY: parts[3],
				color: mark.color,
			});
		}
		applyReferenceMarks();
	};

	container.setText = function(text, selection) {
		var newTextLayer = document.createDocumentFragment();
		for (var c = 0; c < text.length; c++) {
			if (text[c] == '\n')
				_appendNewLine(newTextLayer);
			else
				_appendText(newTextLayer, text[c], '');
		}

		textLayer.textContent = '';
		textLayer.appendChild(newTextLayer);
		applyReferenceMarks();

		var startX = parseInt(selection[0]);
		var endX = parseInt(selection[1]);
		var startY = parseInt(selection[2]);
		var endY = parseInt(selection[3]);

		text = text.split('\n');

		_setSelection(field, text, startX, endX, startY, endY);
		if (!builder.map.isEditMode()) {
			var cursor = cursorLayer.querySelector('.cursor');
			if (cursor) cursor.style.display = 'none';
		}
	};

	container.refreshSelectionHandles = function () {
		handles.start.requestVisible();
		handles.end.requestVisible();
	};

	container.enable = function() {
		window.L.DomUtil.removeClass(container, 'disabled');
		textLayer.setAttribute('contenteditable', 'true');
		textLayer.setAttribute('tabindex', '0');
	};
	container.disable = function() {
		window.L.DomUtil.addClass(container, 'disabled');
		textLayer.setAttribute('contenteditable', 'false');
		textLayer.setAttribute('tabindex', '-1');
	};
	container.setReadOnly = function(readOnly) {
		textLayer.setAttribute('contenteditable', readOnly ? 'false' : 'true');
		textLayer.setAttribute('tabindex', readOnly ? '-1' : '0');
		var cursor = cursorLayer.querySelector('.cursor');
		if (cursor) cursor.style.display = readOnly ? 'none' : '';
	};

	var pointerFocus = false;
	// True from a press on the text layer until the release or the first key hands the field over.
	let buttonHeld = false;

	// Outside edit mode the formula bar is display only, so ignore it like the disabled case.
	var isInactive = function() {
		return window.L.DomUtil.hasClass(container, 'disabled') || !builder.map.isEditMode();
	};

	var grabEditFocus = function(sendSelection) {
		builder.callback('edit', 'grab_focus', container, null, builder);

		if (sendSelection)
			_sendSelection(textLayer, builder, container.id);

		builder.map.setWinId(0);
		builder.map._textInput._emptyArea();
		builder.map._textInput.focus(true);
	};

	// Gives the field over to the document, which takes the keyboard. sendSelection sends the
	// selection standing in the layer along with it.
	const handFieldOver = function (sendSelection) {
		pointerFocus = false;
		buttonHeld = false;
		window.removeEventListener('mouseup', textSelectionHandler);
		grabEditFocus(sendSelection);
	};

	// The selection the taps stand for, as "startX;endX;startY;endY", or null for a caret.
	const selectionByTaps = function (point, count) {
		const place = _findPlaceAtPoint(textLayer, point.clientX, point.clientY);
		if (!place)
			return null;

		const text = _lineTexts(textLayer)[place.line];
		const range = count === 2
			? _wordAround(text, place.column)
			: { start: 0, end: text.length };
		if (!range)
			return null;

		return range.start + ';' + range.end + ';' + place.line + ';' + place.line;
	};

	// A quick second tap gets no click from WebKit, so the taps are counted on the touch end,
	// which always arrives. A single tap waits for its click, since the caret it sends is the
	// one the browser puts in the layer once the touch is over.
	textLayer.addEventListener('touchend', function (event) {
		if (isInactive() || event.touches.length > 0 || event.changedTouches.length !== 1)
			return;

		const finger = event.changedTouches[0];
		const taps = _countTap(finger);
		const selection = taps > 1 ? selectionByTaps(finger, taps) : null;
		if (selection === null)
			return;

		_lastTap.answered = true;
		handFieldOver(false);
		builder.callback('edit', 'textselection', {id: container.id}, selection, builder);

		// This touch is spent, so the browser makes no mouse events out of it.
		event.preventDefault();
	}, { passive: false });

	var textSelectionHandler = function(event) {
		pointerFocus = false;
		buttonHeld = false;

		if (isInactive() || _answeredTap(event)) {
			event.preventDefault();
			return;
		}

		handFieldOver(true);

		event.preventDefault();
	};

	['click', 'dblclick'].forEach(function (ev) {
		textLayer.addEventListener(ev, textSelectionHandler);
	});

	if (!window.mode.phoneView())
		textLayer.addEventListener('contextmenu', textSelectionHandler);
	else
		_addLongPressContextMenu(
			textLayer,
			container,
			builder,
			isInactive,
			grabEditFocus,
		);

	// hide old selection when user starts to select something else
	textLayer.addEventListener('mousedown', function() {
		if (isInactive())
			return;

		pointerFocus = true;
		buttonHeld = true;
		// A drag can end outside the text layer.
		window.addEventListener('mouseup', textSelectionHandler, {once: true});
		builder.callback('edit', 'grab_focus', container, null, builder);

		cursorLayer.querySelectorAll('.selection').forEach(function (element) {
			window.L.DomUtil.addClass(element, 'hidden');
		});

		var cursor = cursorLayer.querySelector('.cursor');
		if (cursor)
			window.L.DomUtil.addClass(cursor, 'hidden');
	});

	// A key pressed while the button is still held hands the field over before the key is
	// applied, so the key lands in the document's text input. The layer sits outside the
	// document container, so the document's key handlers get the event by a direct call.
	textLayer.addEventListener('keydown', function (event) {
		if (!buttonHeld || isInactive())
			return;

		if (event.ctrlKey || event.metaKey || event.altKey || STATE_KEYS.includes(event.key))
			return;

		handFieldOver(true);

		builder.map._textInput._onKeyDown(event);
		builder.map.keyboard._onKeyDown(event);
	});

	textLayer.addEventListener('focus', function() {
		if (pointerFocus) {
			pointerFocus = false;
			return;
		}

		if (isInactive())
			return;

		grabEditFocus(false);
	});

	var text = builder._cleanText(data.text);
	container.setText(text, [0, 0, 0, 0]);

	if (data.enabled === false)
		window.L.DomUtil.addClass(container, 'disabled');

	if (data.hidden)
		window.L.DomUtil.addClass(container, 'hidden');

	return false;
}

JSDialog.formulabarEdit = function (parentContainer, data, builder) {
	var buildInnerData = _formulabarEditControl(parentContainer, data, builder);
	return buildInnerData;
};
