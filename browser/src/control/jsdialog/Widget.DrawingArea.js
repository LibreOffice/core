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
 * JSDialog.DrawingArea - drawing area displaying picture sent from the server
 *
 * Example JSON:
 * {
 *     id: 'id',
 *     type: 'drawingarea',
 *     image: 'base64 encoded image',
 *     text: 'alternative text',
 *     loading: true, - show additional spinner div
 *     placeholderText: false,  - 'show text next to image'
 * }
 */

/* global JSDialog UNOKey app cool */

function _drawingAreaControl (parentContainer, data, builder) {
	var container = window.L.DomUtil.create('div', builder.options.cssClass + ' ui-drawing-area-container', parentContainer);
	container.id = data.id;

	container.getCurrent = function () {
		if (container.id == "") {
			return document.getElementById(data.id);
		} else {
			return container;
		}
	};

	container.onFocus = function () {
		var focusable = container.querySelector('[tabindex]');
		if (focusable)
			focusable.focus();
	};

	if (!data.image)
		return;

	var isTextbox = data.aria && data.aria.role === 'textbox';
	var imageId = data.id + '-img';

	// The widget applies these keys of a new state to its existing elements, and applyInPlace
	// returns false when it cannot apply them.
	const keysAppliedInPlace = ['image', 'scenePrimitive', 'lightControl'];
	let applyInPlace = null;

	var hadFocus = document.getElementById(imageId) === document.activeElement;
	if (hadFocus) {
		app.layoutingService.appendLayoutingTask(function () {
			if (document.activeElement && document.activeElement !== document.body)
				return;
			var current = document.getElementById(imageId);
			if (current)
				current.focus();
		});
	}

	if (isTextbox) {
		// Editable drawing areas (e.g. spell check sentence box) use a
		// div with role="textbox" wrapping the visual image.
		var wrapper = _createDrawingAreaWrapper(container, data, builder, imageId, false);
		wrapper.setAttribute('role', 'textbox');
		wrapper.setAttribute('aria-multiline', 'true');

		_setDescription(wrapper, data, imageId);

		if (data.editText) {
			wrapper.setAttribute('aria-label', data.editText);
		} else if (data.aria && data.aria.label) {
			wrapper.setAttribute('aria-label', data.aria.label);
		}

		if (data.text) {
			wrapper.setAttribute('data-cooltip', data.text);
			if (builder.map) {
				window.L.control.attachTooltipEventListener(wrapper, builder.map);
			}
		}
	} else if (data.selectedPoint) {
		var selectedIndex = data.selectedIndex !== undefined ? data.selectedIndex : 0;

		var wrapper = _createDrawingAreaWrapper(container, data, builder, imageId, true);
		wrapper.setAttribute('role', 'radiogroup');
		wrapper.setAttribute('aria-activedescendant', container.id + '-point-' + selectedIndex);

		var previousWrapper = document.getElementById(imageId);
		var isNavigating = previousWrapper && previousWrapper === document.activeElement;
		if (!isNavigating) {
			if (data.labelledBy) {
				wrapper.setAttribute('aria-labelledby', data.labelledBy);
			}
			if (data.aria && data.aria.label) {
				wrapper.setAttribute('aria-label', data.aria.label);
			}
			_setDescription(wrapper, data, imageId);
		}

		// Create 9 radio elements
		for (var i = 0; i < data.pointNames.length; i++) {
			var radio = window.L.DomUtil.create('span', 'visuallyhidden', wrapper);
			radio.id = container.id + '-point-' + i;
			radio.setAttribute('role', 'radio');
			radio.setAttribute('aria-checked', i === selectedIndex ? 'true' : 'false');
			radio.textContent = data.pointNames[i];
		}
	} else if (data.currentAngle !== undefined) {
		var wrapper = _createDrawingAreaWrapper(container, data, builder, imageId, true);
		wrapper.setAttribute('role', 'slider');
		wrapper.setAttribute('aria-valuemin', '0');
		wrapper.setAttribute('aria-valuemax', '359');
		wrapper.setAttribute('aria-valuenow', data.currentAngle);
		wrapper.setAttribute('aria-valuetext', data.currentAngle + '°');

		var previousWrapper = document.getElementById(imageId);
		var isNavigating = previousWrapper && previousWrapper === document.activeElement;
		if (!isNavigating) {
			if (data.labelledBy) {
				wrapper.setAttribute('aria-labelledby', data.labelledBy);
			}
			if (data.aria && data.aria.label) {
				wrapper.setAttribute('aria-label', data.aria.label);
			}
			_setDescription(wrapper, data, imageId);
		}
	} else if (data.borders) {
		var wrapper = _createDrawingAreaWrapper(container, data, builder, imageId, true);
		wrapper.setAttribute('role', 'application');
		if (data.labelledBy) {
			wrapper.setAttribute('aria-labelledby', data.labelledBy);
		}
		_setDescription(wrapper, data, imageId);
		_setupDrawingAreaFocusEvents(wrapper, container, builder);

		var checkboxes = new Map();
		for (var i = 0; i < data.borders.length; i++) {
			var checkbox = window.L.DomUtil.create('span', 'visuallyhidden', wrapper);
			checkbox.id = container.id + '-border-' + data.borders[i].type;
			checkbox.setAttribute('role', 'checkbox');
			checkboxes.set(data.borders[i].type, checkbox);
		}
		_showBorders(wrapper, checkboxes, data);

		keysAppliedInPlace.push('borders');
		applyInPlace = function (newData) {
			if (!newData.borders || newData.borders.length !== checkboxes.size
				|| !newData.borders.every((border) => checkboxes.has(border.type)))
				return false;
			_showBorders(wrapper, checkboxes, newData);
			return true;
		};
	} else if (data.pixels) {
		var wrapper = _createDrawingAreaWrapper(container, data, builder, imageId, true);
		wrapper.setAttribute('role', 'application');
		if (data.labelledBy) {
			wrapper.setAttribute('aria-labelledby', data.labelledBy);
		} else if (data.aria && data.aria.label) {
			wrapper.setAttribute('aria-label', data.aria.label);
		}
		_setDescription(wrapper, data, imageId);
		_setupDrawingAreaFocusEvents(wrapper, container, builder);

		var pixelCheckboxes = [];
		var lineCount = data.pixelLines || 8;
		for (var i = 0; i < data.pixels.length; i++) {
			var checkbox = window.L.DomUtil.create('span', 'visuallyhidden', wrapper);
			checkbox.id = container.id + '-pixel-' + i;
			checkbox.setAttribute('role', 'checkbox');
			var x = i % lineCount;
			var y = Math.floor(i / lineCount);
			checkbox.textContent = '(' + x + ',' + y + ')';
			pixelCheckboxes.push(checkbox);
		}
		_showPixels(wrapper, pixelCheckboxes, data);

		keysAppliedInPlace.push('pixels', 'focusedPixel', 'pixelLines');
		applyInPlace = function (newData) {
			if (!newData.pixels || newData.pixels.length !== pixelCheckboxes.length)
				return false;
			_showPixels(wrapper, pixelCheckboxes, newData);
			return true;
		};
	} else {
		var image = window.L.DomUtil.create('img', builder.options.cssClass + ' ui-drawing-area', container);
		image.id = imageId;
		image.src = _pictureOf(data);
		app.LOUtil.preventDrag(image);

		const isFocusableImg = data.enabled && data.canFocus;
		if (isFocusableImg) {
			image.tabIndex = 0;
			image.addEventListener('mousedown', function () { image.focus(); });
			JSDialog.AddAltAttrOnFocusableImg(image, data, builder);
			if (data.aria && data.aria.role) {
				image.setAttribute('role', data.aria.role);
			}
			if (data.aria && data.aria.label) {
				image.setAttribute('aria-label', data.aria.label);
			}
		} else {
			image.alt = '';
			image.classList.add('ui-decorative-image');
			image.setAttribute('aria-hidden', 'true');
		}

		if (data.text) {
			image.setAttribute('data-cooltip', data.text);

			if (builder.map) {
				window.L.control.attachTooltipEventListener(image, builder.map);
			}
		}

		// The picture arrives with the widget but is decoded later, so it has no
		// size of its own yet. Take the size from the data, so the drawing area
		// takes up the room the picture needs from the moment it is built, and
		// a dialog measured right away comes out large enough for it.
		if (image.width == 0 && image.height == 0) {
			image.width = data.imagewidth;
			image.height = data.imageheight;
		}

		if (data.loading && data.loading === 'true') {
			var loaderContainer = window.L.DomUtil.create('div', 'ui-drawing-area-loader-container', container);
			window.L.DomUtil.create('div', 'ui-drawing-area-loader', loaderContainer);
		}
		if (data.placeholderText && data.placeholderText === 'true') {
			var spanContainer = window.L.DomUtil.create('div', 'ui-drawing-area-placeholder-container', container);
			var span = window.L.DomUtil.create('span', 'ui-drawing-area-placeholder', spanContainer);
			span.innerText = data.text;
		}

		_setupDrawingAreaMouseEvents(image, container, builder, () => shownData);

		// the light preview of the 3D effects shows the light or the object where its sliders
		// say; answers whether it is drawn here
		container.showLightAt = function (position) {
			if (!shownData.lightControl || !cool.Scene3DPainter.canDraw())
				return false;
			const drag = cool.LightPreview3D.begin(shownData.scenePrimitive, shownData.lightControl);
			if (!drag)
				return false;
			const scene = drag.sceneAt(position);
			const shown = container.getCurrent().querySelector('img') || image;
			shown.src = _pictureOf(Object.assign({}, shownData, { scenePrimitive: scene }));
			return true;
		};
		_setupDrawingAreaKeyboardEvents(image, container, builder);
	}

	// data is shared with the dialog model, which takes a new state before it is shown here.
	const shownData = Object.assign({}, data);
	container.onRedraw = function (newData) {
		if (!newData.image || !_isUnchangedApartFrom(shownData, newData, keysAppliedInPlace))
			return false;
		if (applyInPlace && !applyInPlace(newData))
			return false;
		container.querySelector('img').src = _pictureOf(newData);
		Object.assign(shownData, newData);
		return true;
	};

	return false;
}

/*
	The picture of a drawing area: the engine's, or where WebGL is on and the area carries a 3D
	scene, the scene drawn here, sharp at the pixels of the screen. The scene is placed in the
	pixels of the engine's picture.
*/
function _pictureOf(data) {
	const picture = data.image.replace(/\\/g, '');
	if (!data.scenePrimitive || !cool.Scene3DPainter.canDraw())
		return picture;
	const ratio = window.devicePixelRatio || 1;
	const canvas = document.createElement('canvas');
	canvas.width = Math.round(data.imagewidth * ratio);
	canvas.height = Math.round(data.imageheight * ratio);
	const context = canvas.getContext('2d');
	if (!context)
		return picture;
	context.scale(ratio, ratio);
	return cool.Scene3DPainter.drawControlScene(context, data.scenePrimitive) ?
		canvas.toDataURL() : picture;
}

function _isUnchangedApartFrom(shownData, newData, keysAppliedInPlace) {
	return Object.keys(newData).every((key) => keysAppliedInPlace.includes(key)
		|| JSON.stringify(shownData[key]) === JSON.stringify(newData[key]));
}

function _showBorders(wrapper, checkboxes, data) {
	let activeBorderId = null;
	for (const border of data.borders) {
		const checkbox = checkboxes.get(border.type);
		if (!checkbox)
			continue;
		checkbox.setAttribute('aria-checked', border.dontcare ? 'mixed' : border.show ? 'true' : 'false');
		checkbox.textContent = border.name;

		if (border.selected && activeBorderId === null) {
			activeBorderId = checkbox.id;
		}
	}

	if (activeBorderId) {
		wrapper.setAttribute('aria-activedescendant', activeBorderId);
	} else {
		wrapper.removeAttribute('aria-activedescendant');
	}
}

function _showPixels(wrapper, pixelCheckboxes, data) {
	for (var i = 0; i < data.pixels.length; i++) {
		pixelCheckboxes[i].setAttribute('aria-checked', data.pixels[i] ? 'true' : 'false');
	}
	var focused = data.focusedPixel;
	if (focused !== undefined && focused >= 0 && focused < pixelCheckboxes.length) {
		wrapper.setAttribute('aria-activedescendant', pixelCheckboxes[focused].id);
	} else {
		wrapper.removeAttribute('aria-activedescendant');
	}
}

function _setupDrawingAreaFocusEvents(wrapper, container, builder) {
	// Rebuilding the widget moves the focus, and the element the events
	// carry is gone by the time they arrive. There is nothing to tell the
	// engine about then.
	var sendFocusEvent = function (eventType) {
		var current = container.getCurrent();
		if (current)
			builder.callback('drawingarea', eventType, current, '', builder);
	};

	wrapper.addEventListener('focus', function() {
		sendFocusEvent('focus_in');
	});
	wrapper.addEventListener('blur', function() {
		sendFocusEvent('focus_out');
	});
}

function _setDescription(wrapper, data, imageId) {
	if (data.aria && data.aria.description) {
		var descSpan = window.L.DomUtil.create('span', 'visuallyhidden', wrapper);
		descSpan.id = imageId + '-desc';
		descSpan.textContent = data.aria.description;
		wrapper.setAttribute('aria-describedby', descSpan.id);
	}
}

function _createDrawingAreaWrapper(container, data, builder, imageId, isDecorative) {
	var wrapper = window.L.DomUtil.create('div', builder.options.cssClass + ' ui-drawing-area', container);
	wrapper.id = imageId;
	wrapper.tabIndex = 0;

	var img = window.L.DomUtil.create('img', '', wrapper);
	img.src = data.image.replace(/\\/g, '');
	img.style.display = 'block';
	app.LOUtil.preventDrag(img);
	img.alt = '';
	img.setAttribute('aria-hidden', 'true');
	img.addEventListener('mousedown', function() { wrapper.focus(); });

	if (isDecorative) {
		img.classList.add('ui-decorative-image');
	}

	_setupDrawingAreaMouseEvents(img, container, builder);
	_setupDrawingAreaKeyboardEvents(wrapper, container, builder);

	return wrapper;
}

function _setupDrawingAreaMouseEvents (imageElement, container, builder, shownData) {
	var getCoordinatesFromEvent = function (e) {
		var currentElement = container.getCurrent().querySelector('img') || imageElement;
		var boundingBox = currentElement.getBoundingClientRect();
		var ret = [e.x - boundingBox.left, e.y - boundingBox.top];

		ret[0] = ret[0] / currentElement.offsetWidth;
		ret[1] = ret[1] / currentElement.offsetHeight;

		return ret;
	};

	var moveTimer = null;
	var moveFunc = null;
	// whether the press went out as mousedown, so that its mouseup ends it and the click the
	// browser fires after it is not a press of its own
	var pressSent = false;

	window.L.DomEvent.on(imageElement, 'dblclick', function(e) {
		var pos = getCoordinatesFromEvent(e);
		var coordinates = pos[0] + ';' + pos[1];

		clearTimeout(moveTimer);
		moveTimer = null;
		moveFunc = null;
		builder.callback('drawingarea', 'dblclick', container.getCurrent(), coordinates, builder);
	}, this);

	window.L.DomEvent.on(imageElement, 'click touchend', function(e) {
		var pos = getCoordinatesFromEvent(e);
		var coordinates = pos[0] + ';' + pos[1];

		clearTimeout(moveTimer);
		moveTimer = null;
		moveFunc = null;

		if (pressSent) {
			pressSent = false;
			return;
		}
		builder.callback('drawingarea', 'click', container.getCurrent(), coordinates, builder);
	}, this);

	var onMove = function (e) {
		if (moveTimer && moveFunc) {
			clearTimeout(moveTimer);
			moveTimer = null;
			moveFunc();
			moveFunc = null;
		}

		var pos = getCoordinatesFromEvent(e);
		var coordinates = pos[0] + ';' + pos[1];
		builder.callback('drawingarea', 'mousemove', container.getCurrent(), coordinates, builder);
	};

	var endMove = function (e) {
		clearTimeout(moveTimer);
		moveTimer = null;
		moveFunc = null;

		window.removeEventListener('mousemove', onMove);
		window.removeEventListener('mouseup', endMove);

		var pos = getCoordinatesFromEvent(e);
		var coordinates = pos[0] + ';' + pos[1];
		builder.callback('drawingarea', 'mouseup', container.getCurrent(), coordinates, builder);
	};

	imageElement.addEventListener('mousedown', function (e) {
		pressSent = false;
		if (_dragsHere(e, imageElement, container, builder, shownData && shownData(),
			getCoordinatesFromEvent, function () { pressSent = true; }))
			return;
		moveFunc = function () {
			var pos = getCoordinatesFromEvent(e);
			var coordinates = pos[0] + ';' + pos[1];
			pressSent = true;
			builder.callback('drawingarea', 'mousedown', container.getCurrent(), coordinates, builder);
		};

		moveTimer = setTimeout(function () {
			moveFunc();
			moveFunc = null;
			moveTimer = null;
		}, 200);

		window.addEventListener('mousemove', onMove);
		window.addEventListener('mouseup', endMove);
	});
}

/*
	A drag in the light preview of the 3D effects runs here where WebGL can draw its scene: the
	scene follows the mouse here, and the engine gets the press, the last place and the release
	once the button goes up, from which it comes to the same state. A press that moves too little
	to drag is left to the click that follows, as the engine selects by it. Answers whether the
	drag runs here.
*/
function _dragsHere(e, imageElement, container, builder, data, coordinatesOf, pressGoes) {
	if (!data || !data.lightControl || !cool.Scene3DPainter.canDraw())
		return false;
	const drag = cool.LightPreview3D.begin(data.scenePrimitive, data.lightControl);
	if (!drag)
		return false;

	// the pixels of the engine's picture, which it counts the drag in
	const pixelsOf = function (event) {
		const at = coordinatesOf(event);
		return [Math.trunc(at[0] * data.imagewidth), Math.trunc(at[1] * data.imageheight)];
	};
	const sent = function (pixels) {
		return (pixels[0] + 0.5) / data.imagewidth + ';' + (pixels[1] + 0.5) / data.imageheight;
	};
	const from = pixelsOf(e);
	let to = from;

	const onMove = function (event) {
		to = pixelsOf(event);
		const scene = drag.sceneAfter(to[0] - from[0], to[1] - from[1]);
		if (!scene)
			return;
		const shown = container.getCurrent().querySelector('img') || imageElement;
		shown.src = _pictureOf(Object.assign({}, data, { scenePrimitive: scene }));
		_showLightSliders(container, drag.position());
	};
	const onUp = function (event) {
		window.removeEventListener('mousemove', onMove);
		window.removeEventListener('mouseup', onUp);
		onMove(event);
		if (!drag.hasStarted())
			return;
		pressGoes();
		const area = container.getCurrent();
		builder.callback('drawingarea', 'mousedown', area, sent(from), builder);
		builder.callback('drawingarea', 'mousemove', area, sent(to), builder);
		builder.callback('drawingarea', 'mouseup', area, sent(to), builder);
	};
	window.addEventListener('mousemove', onMove);
	window.addEventListener('mouseup', onUp);
	return true;
}

// the horizontal and the vertical slider of the light preview, in the dialog of the area
function _lightSliders(area) {
	const dialog = area.closest('.jsdialog-window') || document;
	const horizontal = dialog.querySelector('input#horiscale');
	const vertical = dialog.querySelector('input#vertscale');
	return horizontal && vertical ? { horizontal: horizontal, vertical: vertical } : null;
}

// the sliders follow the light or the object as the engine sets them, without telling it
function _showLightSliders(container, position) {
	const sliders = _lightSliders(container.getCurrent());
	if (!sliders)
		return;
	const values = cool.LightPreview3D.slidersOf(position);
	sliders.horizontal.value = String(values.horizontal);
	sliders.vertical.value = String(values.vertical);
}

/*
	Shows the light or the object of the light preview in the dialog of the slider where the two
	sliders say, when the preview is drawn here. Answers whether it is.
*/
JSDialog.showLightOfSlider = function (slider) {
	if (slider.id !== 'horiscale' && slider.id !== 'vertscale')
		return false;
	const sliders = _lightSliders(slider);
	if (!sliders)
		return false;
	const dialog = slider.closest('.jsdialog-window') || document;
	const position = cool.LightPreview3D.positionOf({
		horizontal: Number(sliders.horizontal.value),
		vertical: Number(sliders.vertical.value),
	});
	return Array.from(dialog.querySelectorAll('.ui-drawing-area-container'))
		.some((area) => area.showLightAt && area.showLightAt(position));
};

function _setupDrawingAreaKeyboardEvents (focusElement, container, builder) {
	var modifier = 0;

	focusElement.addEventListener('keydown', function(event) {
		if (event.key === 'Enter') {
			builder.callback('drawingarea', 'keypress', container.getCurrent(), UNOKey.RETURN | modifier, builder);
			event.preventDefault();
		} else if (event.key === 'Escape' || event.key === 'Esc') {
			builder.callback('drawingarea', 'keypress', container.getCurrent(), UNOKey.ESCAPE | modifier, builder);
			event.preventDefault();
		} else if (event.key === 'Left' || event.key === 'ArrowLeft') {
			builder.callback('drawingarea', 'keypress', container.getCurrent(), UNOKey.LEFT | modifier, builder);
			event.preventDefault();
		} else if (event.key === 'Right' || event.key === 'ArrowRight') {
			builder.callback('drawingarea', 'keypress', container.getCurrent(), UNOKey.RIGHT | modifier, builder);
			event.preventDefault();
		} else if (event.key === 'Up' || event.key === 'ArrowUp') {
			builder.callback('drawingarea', 'keypress', container.getCurrent(), UNOKey.UP | modifier, builder);
			event.preventDefault();
		} else if (event.key === 'Down' || event.key === 'ArrowDown') {
			builder.callback('drawingarea', 'keypress', container.getCurrent(), UNOKey.DOWN | modifier, builder);
			event.preventDefault();
		} else if (event.key === 'Home') {
			builder.callback('drawingarea', 'keypress', container.getCurrent(), UNOKey.HOME | modifier, builder);
			event.preventDefault();
		} else if (event.key === 'End') {
			builder.callback('drawingarea', 'keypress', container.getCurrent(), UNOKey.END | modifier, builder);
			event.preventDefault();
		} else if (event.key === 'Backspace') {
			builder.callback('drawingarea', 'keypress', container.getCurrent(), UNOKey.BACKSPACE | modifier, builder);
			event.preventDefault();
		} else if (event.key === 'Delete') {
			builder.callback('drawingarea', 'keypress', container.getCurrent(), UNOKey.DELETE | modifier, builder);
			event.preventDefault();
		} else if (event.key === ' ' || event.code === 'Space') {
			builder.callback('drawingarea', 'keypress', container.getCurrent(), UNOKey.SPACE | modifier, builder);
			event.preventDefault();
		} else if (event.key === 'Tab') {
			builder.callback('drawingarea', 'keypress', container.getCurrent(), UNOKey.TAB | modifier, builder);
		} else if (event.key === 'Shift') {
			modifier = modifier | app.UNOModifier.SHIFT;
			event.preventDefault();
		} else if (event.key === 'Control') {
			modifier = modifier | app.UNOModifier.CTRL;
			event.preventDefault();
		} else if (event.key === 'a' && event.ctrlKey) {
			builder.callback('drawingarea', 'keypress', container.getCurrent(), UNOKey.A | app.UNOModifier.CTRL, builder);
		}
	});

	focusElement.addEventListener('keyup', function(event) {
		if (event.key === 'Shift') {
			modifier = modifier & (~app.UNOModifier.SHIFT);
			event.preventDefault();
		} else if (event.key === 'Control') {
			modifier = modifier & (~app.UNOModifier.CTRL);
			event.preventDefault();
		}
	});

	focusElement.addEventListener('blur', function() {
		modifier = 0;
	});

	focusElement.addEventListener('keypress', function(event) {
		if (event.key === 'Enter' ||
			event.key === 'Escape' ||
			event.key === 'Esc' ||
			event.key === 'Left' ||
			event.key === 'ArrowLeft' ||
			event.key === 'Right' ||
			event.key === 'ArrowRight' ||
			event.key === 'Up' ||
			event.key === 'ArrowUp' ||
			event.key === 'Down' ||
			event.key === 'ArrowDown' ||
			event.key === 'Home' ||
			event.key === 'End' ||
			event.key === 'Backspace' ||
			event.key === 'Delete' ||
			event.key === ' ' ||
			event.code === 'Space' ||
			event.key === 'Tab') {
			// skip
		} else {
			var keyCode = event.keyCode;
			if (event.ctrlKey) {
				keyCode = event.key.toUpperCase().charCodeAt(0);
				keyCode = builder.map.keyboard._toUNOKeyCode(keyCode);
				keyCode |= app.UNOModifier.CTRL;
			}

			builder.callback('drawingarea', 'keypress', container.getCurrent(), keyCode, builder);
		}

		event.preventDefault();
	});
}

JSDialog.drawingArea = function (parentContainer, data, builder) {
	var buildInnerData = _drawingAreaControl(parentContainer, data, builder);
	return buildInnerData;
};
