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
 * JSDialog.Pushbutton - push button widget
 */

declare var JSDialog: any;

function _customPushButtonTextForId(buttonId: string) {
	if (buttonId == 'validref') return _('Select range');
	return '';
}

function _isStringLCIcon(str: string) {
	return str.indexOf('lc_') === 0;
}

JSDialog.pushButton = function (
	parentContainer: HTMLElement,
	data: PushButtonWidget,
	builder: JSBuilder,
	customCallback: JSDialogCallback,
) {
	if (
		data.id &&
		data.id === 'changepass' &&
		builder.map['wopi'].IsOwner === false
	) {
		data.enabled = false;
	}

	const wrapperClass =
		window.mode.isSmallScreenDevice() ? '' : 'd-flex justify-content-center';

	const wrapper = window.L.DomUtil.create(
		'div',
		wrapperClass + ' ui-pushbutton-wrapper ' + builder.options.cssClass,
		parentContainer,
	); // need for locking overlay
	wrapper.id = data.id;
	// A button that expands fills the width of its grid column.
	if (data.hexpand) window.L.DomUtil.addClass(wrapper, 'ui-pushbutton-hexpand');

	const pushbutton = window.L.DomUtil.create(
		'button',
		'ui-pushbutton ' + builder.options.cssClass,
		wrapper,
	);
	pushbutton.id = wrapper.id + '-button';
	pushbutton.setAttribute('tabindex', '0');

	builder._setAccessKey(
		pushbutton,
		builder._getAccessKeyFromText(data.text ? data.text : ''),
	);

	const pushbuttonText =
		_customPushButtonTextForId(data.id) !== '' ?
			_customPushButtonTextForId(data.id)
		:	builder._cleanText(data.text ? data.text : '');

	// An icon name lets us use our own SVG, which is crisp at any DPI and has a
	// dark variant; for an icon we do not ship, the icon theme of the engine is
	// asked for the path.
	const iconName =
		app.LOUtil.getIconNameOfIconPath(data.iconpath) ||
		app.LOUtil.getIconNameOfIcon(data.icon);
	// What a bitmap of the engine stands for, when it is an icon of its icon theme.
	const engineIconSource = data.iconpath || data.icon;
	const showBitmap = (img: HTMLImageElement, bitmap: string) => {
		if (engineIconSource)
			app.LOUtil.showEngineBitmap(img, bitmap, engineIconSource);
		else img.src = bitmap; // a picture that the engine rendered
	};

	let image;
	if (iconName) {
		window.L.DomUtil.addClass(
			pushbutton,
			'has-img d-flex align-content-center justify-content-center align-items-center',
		);
		image = window.L.DomUtil.create('img', '', pushbutton);
		app.LOUtil.setImage(image, iconName, builder.map);
		app.LOUtil.setEngineBitmapFallback(image, data.image, engineIconSource);
		if (pushbuttonText !== '') {
			const text = window.L.DomUtil.create('span', '', pushbutton);
			text.innerText = pushbuttonText;
			builder._stressAccessKey(text, pushbutton.accessKey);
		}
	} else if (data.image && pushbuttonText !== '') {
		window.L.DomUtil.addClass(
			pushbutton,
			'has-img d-flex align-content-center justify-content-center align-items-center',
		);
		image = window.L.DomUtil.create('img', '', pushbutton);
		showBitmap(image, data.image);
		const text = window.L.DomUtil.create('span', '', pushbutton);
		text.innerText = pushbuttonText;
		builder._stressAccessKey(text, pushbutton.accessKey);
	} else if (data.image) {
		window.L.DomUtil.addClass(
			pushbutton,
			'has-img d-flex align-content-center justify-content-center align-items-center',
		);
		image = window.L.DomUtil.create('img', '', pushbutton);
		if (_isStringLCIcon(data.image)) {
			app.LOUtil.setImage(
				image,
				app.LOUtil.getIconNameOfIcon(data.image) || data.image,
				builder.map,
			);
		} else {
			showBitmap(image, data.image);
		}
	} else if (app.LOUtil.isThemeIconPath(data.iconpath)) {
		// An icon of the theme of the engine that we have no icon of our own for.
		window.L.DomUtil.addClass(
			pushbutton,
			'has-img d-flex align-content-center justify-content-center align-items-center',
		);
		image = window.L.DomUtil.create('img', '', pushbutton);
		app.LOUtil.showThemeIcon(image, data.iconpath as string);
		if (pushbuttonText !== '') {
			const text = window.L.DomUtil.create('span', '', pushbutton);
			text.innerText = pushbuttonText;
			builder._stressAccessKey(text, pushbutton.accessKey);
		}
	} else if (data.symbol) {
		window.L.DomUtil.addClass(
			pushbutton,
			'has-img d-flex align-content-center justify-content-center align-items-center',
		);
		image = window.L.DomUtil.create('img', '', pushbutton);
		app.LOUtil.setImage(image, 'symbol_' + data.symbol + '.svg', builder.map);
	} else {
		pushbutton.innerText = pushbuttonText;
		builder._stressAccessKey(pushbutton, pushbutton.accessKey);
	}
	if (image) image.alt = '';

	const isDisabled = data.enabled === false;
	if (isDisabled) {
		wrapper.setAttribute('disabled', 'true');
		pushbutton.setAttribute('disabled', 'true');
		pushbutton.setAttribute('aria-disabled', true);
	}

	JSDialog.SynchronizeDisabledState(wrapper, [pushbutton]);

	if (data.isToggle) {
		wrapper.classList.add('ui-toggle');
		if (data.checked === true) wrapper.classList.add('checked');
	}

	if (customCallback) {
		pushbutton.onclick = customCallback;
	} else if (builder._responses[data.id] !== undefined) {
		const responseCallback = builder.callback.bind(
			builder,
			'responsebutton',
			'click',
			{ id: data.id },
			builder._responses[data.id],
			builder,
		);
		if (builder.options.isMessageBox) {
			pushbutton.onclick = function (ev: MouseEvent) {
				pushbutton.setAttribute('disabled', 'true');
				pushbutton.setAttribute('aria-disabled', 'true');
				responseCallback(ev);
			};
		} else {
			pushbutton.onclick = responseCallback;
		}
	} else {
		pushbutton.onclick = builder.callback.bind(
			builder,
			'pushbutton',
			data.isToggle ? 'toggle' : 'click',
			wrapper,
			data.command,
			builder,
		);
	}

	// Prevent opening multiple dialogs via the quick fix buttons in the accessibility check panel.
	if (data.id && data.id.startsWith('accessibilityCheckEntryFixButton')) {
		const fixClickHandler = pushbutton.onclick;
		pushbutton.onclick = function (ev: MouseEvent) {
			if (
				app.map.dialog.hasOpenedDialog() ||
				(app.map.jsdialog && app.map.jsdialog.hasDialogOpened())
			) {
				app.map.dialog.blinkOpenDialog();
				return;
			}
			fixClickHandler.call(pushbutton, ev);
		};
	}

	JSDialog.SetupA11yLabelForLabelableElement(
		parentContainer,
		pushbutton,
		data,
		builder,
	);

	const tooltipText =
		data.tooltip || (data.aria && data.aria.label) || data.text;
	if (!pushbuttonText && tooltipText) {
		pushbutton.setAttribute('data-cooltip', builder._cleanText(tooltipText));
		window.L.control.attachTooltipEventListener(pushbutton, builder.map);
	}

	if (data.aria && data.aria.role) {
		pushbutton.setAttribute('role', data.aria.role);
	}

	// Honour aria.pressed only when it's explicitly a boolean. `undefined`
	// must not emit aria-pressed="false" - that would falsely advertise
	// every regular pushbutton as a toggle to assistive tech.
	if (data.aria && data.aria.role === 'tab') {
		const isSelected = data.checked === true || data.aria.pressed === true;
		pushbutton.setAttribute('aria-selected', isSelected ? 'true' : 'false');
		pushbutton.setAttribute('tabindex', isSelected ? '0' : '-1');
	} else if (data.aria && typeof data.aria.pressed === 'boolean') {
		pushbutton.setAttribute(
			'aria-pressed',
			data.aria.pressed ? 'true' : 'false',
		);
	}

	if (data.aria && typeof data.aria.expanded === 'boolean')
		pushbutton.setAttribute('aria-expanded', String(data.aria.expanded));
	if (data.aria && data.aria.haspopup)
		pushbutton.setAttribute('aria-haspopup', 'true');

	builder.map.hideRestrictedItems(data, wrapper, pushbutton);
	builder.map.disableLockedItem(data, wrapper, pushbutton);
	if (data.hidden) $(wrapper).hide(); // Both pushbutton and its wrapper needs to be hidden.

	return false;
};
