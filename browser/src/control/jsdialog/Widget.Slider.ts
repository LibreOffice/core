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
 * JSDialog.slider - a whole number picked by dragging a thumb along a track
 *
 * Example JSON:
 * {
 *     id: 'id',
 *     type: 'slider',
 *     value: 30,
 *     min: 0,
 *     max: 100,
 *     step: 1
 * }
 */

declare var JSDialog: any;

JSDialog.slider = function (
	parentContainer: HTMLElement,
	data: SliderWidgetJSON,
	builder: JSBuilder,
) {
	const slider = window.L.DomUtil.create(
		'input',
		builder.options.cssClass + ' ui-slider',
		parentContainer,
	) as HTMLInputElement;
	slider.type = 'range';
	slider.id = data.id;
	slider.min = String(data.min ?? 0);
	slider.max = String(data.max ?? 100);
	slider.step = String(data.step ?? 1);
	slider.value = String(data.value ?? 0);
	if (data.vertical) slider.classList.add('ui-slider-upright');

	JSDialog.SetupA11yLabelForLabelableElement(
		parentContainer,
		slider,
		data,
		builder,
	);

	if (data.enabled === false) slider.disabled = true;

	// The slider is marked while its thumb is held, from the press until the release anywhere
	// on the page, so an update from the core leaves the element the drag runs on in place.
	slider.addEventListener('pointerdown', () => {
		slider.dataset.thumbHeld = '';
		const release = () => {
			delete slider.dataset.thumbHeld;
			window.removeEventListener('pointerup', release, true);
			window.removeEventListener('pointercancel', release, true);
		};
		window.addEventListener('pointerup', release, true);
		window.addEventListener('pointercancel', release, true);
	});

	// The change event comes once the thumb is released, so the core gets the
	// value that the user settled on.
	slider.addEventListener('change', () => {
		if (slider.disabled) return;
		builder.callback('slider', 'change', slider, slider.value, builder);
	});

	// While the thumb is dragged the core gets the value as well, at most every 100 ms, so
	// what depends on it follows the drag, as on the desktop. A light preview drawn here follows
	// it on its own, and the core gets only the value the thumb is let go at.
	let lastSent = 0;
	slider.addEventListener('input', () => {
		if (slider.disabled) return;
		if (JSDialog.showLightOfSlider(slider)) return;
		const now = Date.now();
		if (now - lastSent < 100) return;
		lastSent = now;
		builder.callback('slider', 'change', slider, slider.value, builder);
	});

	return false;
};
