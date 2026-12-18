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
 * Class Tooltip - tooltip manager
 */

/* global app JSDialog */

class Tooltip {
	constructor(options) {
		// hoverGrace: how long the tooltip outlives the pointer leaving the
		// widget while the accessibility setting is on, so the pointer can
		// cross the gap and reach it.
		this._options = window.L.extend({ timeout: 150, hoverGrace: 600 }, options);
		let win = this._options.window ? this._options.window : window;
		this._container =
			this._options.container ?
				this._options.container
			:	window.L.DomUtil.create('div', 'cooltip-text', win.document.body);
		this._container.id = 'cooltip';
		// The container does not take pointer events, so whether the pointer is
		// on it is answered by its rectangle rather than by enter and leave.
		win.document.addEventListener(
			'mousemove',
			window.L.bind(this.pointerMoved, this),
			{ capture: true, passive: true },
		);
		// mouseover comes before the mouseenter of the same step, so a hover that
		// starts there already knows whether a button is held.
		win.document.addEventListener(
			'mouseover',
			window.L.bind(this.buttonsChanged, this),
			{ capture: true, passive: true },
		);
		win.document.addEventListener(
			'mouseup',
			window.L.bind(this.buttonsChanged, this),
			{ capture: true, passive: true },
		);

		win.addEventListener('keydown', window.L.bind(this.keyDown, this), {
			capture: true,
		});
		// The container does not take pointer events either, so a click on it lands on the
		// widget it covers.
		win.addEventListener('click', window.L.bind(this.clicked, this), {
			capture: true,
			passive: true,
		});
	}

	beginShow(elem) {
		if (this._pointerHeld) {
			// Shown once the button is released, if the pointer is still on it.
			this._heldOver = elem;
			return;
		}
		if (this._cancel || this._disabled) return;

		app.timerRegistry.clearTimeout(this._showTimeout);
		this._showTimeout = app.timerRegistry.setTimeout(
			'tooltip',
			() => {
				if (!this._pointerHeld) this.show(elem);
			},
			this._options.timeout,
		);
	}

	// True while a mouse button is held down, as in a drag. The pointer then passes over
	// widgets on its way somewhere else, so hovering them shows no tooltip.
	isPointerHeld() {
		return !!this._pointerHeld;
	}

	beginHide() {
		this._heldOver = null;
		if (this._cancel || this._disabled || this._locked) return;

		app.timerRegistry.clearTimeout(this._showTimeout);
		app.timerRegistry.clearTimeout(this._hideTimeout);
		// Armed for what is on screen, not for what the pointer left.
		if (this._current)
			this._hideTimeout = app.timerRegistry.setTimeout(
				'tooltip',
				window.L.bind(this.hide, this, this._current),
				this.hideDelay(),
			);
	}

	isHoverable() {
		return window.prefs.getBoolean('accessibilityState');
	}

	// A hoverable tooltip stays long enough to be reached and read, and a plain one leaves
	// with the pointer so it is not in the way of the next button.
	hideDelay() {
		return this.isHoverable() ?
				this._options.hoverGrace
			:	this._options.timeout / 2;
	}

	// Pin the tooltip on a specific element so it stays visible while the
	// caller animates it (e.g. live value during a drag). Cancels any pending
	// hide and re-runs show() so the icon/label DOM is correct.
	lock(elem, textContent) {
		if (this._disabled) return;
		app.timerRegistry.clearTimeout(this._hideTimeout);
		app.timerRegistry.clearTimeout(this._showTimeout);
		this._locked = true;
		this.show(elem, textContent);
	}

	// Update just the label text on an already-locked tooltip, without
	// recomputing the position. Cheap enough to call from a mousemove.
	updateLabel(elem, textContent) {
		if (this._current !== elem) return;
		let label = this._container.querySelector('.cooltip-label');
		if (label) label.textContent = textContent;
	}

	unlock() {
		this._locked = false;
		this.hide();
	}

	// Switch the tooltip subsystem off entirely and hide live tooltip if any.
	disable() {
		if (this._disabled) return;
		this._disabled = true;
		app.timerRegistry.clearTimeout(this._showTimeout);
		app.timerRegistry.clearTimeout(this._hideTimeout);
		this._container.style.visibility = 'hidden';
		this._current = null;
		this._cancel = false;
	}

	enable() {
		this._disabled = false;
	}

	/**
	 * Calculate one of the 8 different position
	 * of the tooltip, around the elem parameter
	 *
	 * - bottom-right, bottom-left, top-right, top-left
	 * - and their left/right aligned versions
	 *
	 * @param elem - element that the cursor is over
	 * @param popup - tooltip rectangle
	 * @param index - used to determine one of the 8 tooltip location
	 * @returns tooltip rectangle with its location calculated
	 */
	position(elem, popup, index) {
		let rect = new DOMRect();
		switch (index) {
			case 0: // below cursor, bottom-right (aligned to left)
				rect.x = elem.left;
				rect.y = elem.bottom + 12;
				break;
			case 1: // below cursor, bottom-left (aligned to right)
				rect.x = elem.right - popup.width;
				rect.y = elem.bottom + 12;
				break;
			case 2: // above cursor, top-right (aligned to left)
				rect.x = elem.left;
				rect.y = elem.top - popup.height - 8;
				break;
			case 3: // above cursor, top-left (aligned to right)
				rect.x = elem.right - popup.width;
				rect.y = elem.top - popup.height - 8;
				break;
			case 4: // below cursor, bottom-right
				rect.x = elem.right;
				rect.y = elem.bottom + 4;
				break;
			case 5: // below cursor, bottom-left
				rect.x = elem.left - popup.width;
				rect.y = elem.bottom + 4;
				break;
			case 6: // above cursor, top-right
				rect.x = elem.right;
				rect.y = elem.top - popup.height - 4;
				break;
			case 7: // above cursor, top-left
				rect.x = elem.left - popup.width;
				rect.y = elem.top - popup.height - 4;
				break;
			default:
				break;
		}

		rect.width = popup.width;
		rect.height = popup.height;

		return rect;
	}

	show(elem, textContent) {
		if (this._disabled) return;
		// The window the tooltip is drawn in, which can close while a show is pending.
		const view = this._options.window || window;
		if (!elem || !elem.isConnected || view.closed) {
			this.hide();
			return;
		}
		// `textContent` adds flexibility, enabling custom messages like document "Saved" instead of the fixed "cool-tooltip."
		let content = textContent ? textContent : elem.dataset.cooltip,
			iconUrl = elem.dataset.cooltipIcon,
			rectView = new DOMRect(0, 0, view.innerWidth, view.innerHeight),
			rectElem = elem.getBoundingClientRect(),
			rectCont,
			rectTooltip,
			index = 0;

		// Clear any prior content (built safely via DOM nodes to support
		// an optional icon without resorting to innerHTML).
		while (this._container.firstChild)
			this._container.removeChild(this._container.firstChild);

		if (!content && !iconUrl) {
			this.hide();
			return;
		}

		const parts =
			textContent ? null : JSDialog.ShortcutsUtil.splitTooltip(content || '');
		if (parts) content = parts.label;

		this._container.classList.toggle('cooltip-with-icon', !!iconUrl);

		if (iconUrl) {
			let icon = document.createElement('img');
			icon.src = iconUrl;
			icon.alt = '';
			icon.className = 'cooltip-icon';
			this._container.appendChild(icon);
		}
		if (content) {
			let label = document.createElement('span');
			label.className = 'cooltip-label';
			label.textContent = content;
			this._container.appendChild(label);
		}
		if (parts)
			this._container.appendChild(
				JSDialog.ShortcutsUtil.createKeyCap(parts.shortcut),
			);

		rectCont = this._container.getBoundingClientRect();

		do {
			rectTooltip = this.position(rectElem, rectCont, index++);
		} while (index < 8 && !app.LOUtil.containsDOMRect(rectView, rectTooltip));
		// containsDOMRect() checks if the tooltip box(rectTooltip) is inside the boundaries of the window(rectView)

		if (!app.LOUtil.containsDOMRect(rectView, rectTooltip)) {
			rectTooltip = this.position(rectElem, rectCont, 0);
			if (rectTooltip.bottom > rectView.bottom)
				rectTooltip = this.position(rectElem, rectCont, 2);
			rectTooltip.x = Math.max(
				0,
				Math.min(rectTooltip.x, rectView.width - rectTooltip.width),
			);
			rectTooltip.y = Math.max(0, rectTooltip.y);
		}

		this._container.style.left = rectTooltip.left + 'px';
		this._container.style.top = rectTooltip.top + 'px';
		this._container.style.visibility = 'visible';
		this._current = elem;
	}

	hide(elem) {
		if (this._cancel || this._locked) return;
		// Stale for another live widget; a rebuilt widget leaves a detached node.
		if (
			elem &&
			elem !== this._current &&
			this._current &&
			this._current.isConnected
		)
			return;

		this._container.style.visibility = 'hidden';
		this._current = null;
	}

	// A drag that ends on a widget leaves the pointer resting there, so that widget
	// gets the tooltip that its hover was refused during the drag.
	buttonsChanged(e) {
		const wasHeld = this._pointerHeld;
		this._pointerHeld = !!e.buttons;
		if (!wasHeld || this._pointerHeld || !this._heldOver) return;

		const elem = this._heldOver;
		this._heldOver = null;
		this.beginShow(elem);
	}

	// True when the pointer of the mouse event e is inside the rectangle of the tooltip.
	isPointerOn(e) {
		const box = this._container.getBoundingClientRect();
		return (
			e.clientX >= box.left &&
			e.clientX <= box.right &&
			e.clientY >= box.top &&
			e.clientY <= box.bottom
		);
	}

	pointerMoved(e) {
		this.buttonsChanged(e);
		if (this._disabled || !this._current) return;

		// A plain tooltip takes no notice of the pointer resting on it, and a hold that
		// the accessibility setting granted ends when the setting goes off.
		if (!this.isHoverable()) {
			if (this._cancel) this.mouseLeave();
			return;
		}

		if (this.isPointerOn(e)) this.mouseEnter();
		else if (this._cancel) this.mouseLeave();
	}

	mouseEnter() {
		if (this._disabled) return;
		if (this._current) {
			this._cancel = true;
			app.timerRegistry.clearTimeout(this._hideTimeout);
			app.timerRegistry.clearTimeout(this._showTimeout);
		}
	}

	mouseLeave() {
		if (this._disabled) return;
		this._cancel = false;
		this.beginHide();
	}

	// Take the tooltip down now, without the grace period, and drop a show that is still
	// waiting for its delay.
	dismiss() {
		if (this._disabled) return;
		app.timerRegistry.clearTimeout(this._showTimeout);
		app.timerRegistry.clearTimeout(this._hideTimeout);
		this._cancel = false;
		this.hide();
	}

	// A click inside the tooltip goes to the widget under it, so the pointer is no longer
	// reading the tooltip and it goes away at once.
	clicked(e) {
		if (this._disabled || this._locked || !this._current) return;
		if (!this.isPointerOn(e)) return;

		app.timerRegistry.clearTimeout(this._showTimeout);
		app.timerRegistry.clearTimeout(this._hideTimeout);
		this._cancel = false;
		this.hide();
	}

	keyDown(e) {
		if (this._disabled || !this._current) return;
		if (this._container.style.visibility !== 'visible') return;

		if (e.key.toUpperCase() === 'ESCAPE') {
			this._cancel = false;
			this.hide();
			// Some owners need the same key press, e.g. to end a slide show.
			if (this._options.passEscape) return;
			e.stopPropagation();
			if (e.cancelable) e.preventDefault();
			return;
		}

		// The grace period can leave a tooltip up after the pointer has gone, and
		// by then the keyboard is elsewhere. Typing is not aimed at it, so drop it
		// and leave the key to whatever holds the focus.
		this._cancel = false;
		this.hide();
	}

	// `target` is a Tooltip, or an object such as the map that holds one.
	static attachEventListener(elem, target) {
		// Looked up on each event, as map.tooltip can change after attaching.
		const getTooltip = () =>
			target instanceof Tooltip ? target : target.tooltip;
		if (!getTooltip()) {
			return;
		}

		elem.addEventListener('mouseenter', function () {
			getTooltip().beginShow(elem);
		});
		elem.addEventListener('mouseleave', function () {
			getTooltip().beginHide();
		});
		elem.addEventListener('click', function () {
			getTooltip().mouseLeave();
		});
	}
}

window.L.control.tooltip = function (options) {
	return new Tooltip(options);
};

window.L.control.attachTooltipEventListener = Tooltip.attachEventListener;

/*
 * ValueTooltip - a small floating tooltip that shows a value, optionally with
 * an icon and a label.
 *
 * Unlike the Tooltip class above, which is a single shared hover manager (one
 * #cooltip element shown on hover, placed automatically), ValueTooltip is a
 * lightweight widget the caller instantiates and drives directly. One instance
 * owns one element, so several can be shown at once - which is what the rulers
 * use to present all indent values together with one of them focused. The
 * caller decides when it appears (show/hide) and where it sits (setPosition or
 * placeNearPoint).
 *
 * Two looks are supported. A focused tooltip shows an icon, a label and the
 * value in the standard tooltip style. A plain (chip) tooltip shows only the
 * value as a small dark pill.
 *
 * The content passed to render() has the shape { value, focused?, iconName?,
 * label? } (see the ValueTooltip declaration in global.d.ts).
 */
class ValueTooltip {
	constructor() {
		this._container = window.L.DomUtil.create(
			'div',
			'cool-value-tooltip',
			document.body,
		);
	}

	// Rebuild the tooltip content. The icon path is resolved here on every
	// render so the correct theme variant is used after a theme change.
	render(content) {
		const tip = this._container;
		tip.innerText = '';
		if (content.focused) {
			window.L.DomUtil.addClass(tip, 'cool-value-tooltip--focused');
			// Only add the icon when one is given, so a focused tooltip without
			// an icon (such as a text hint) has no empty icon gap.
			if (content.iconName) {
				const icon = window.L.DomUtil.create(
					'span',
					'cool-value-tooltip-icon',
					tip,
				);
				icon.style.backgroundImage =
					'url("' + app.LOUtil.getImageURL(content.iconName) + '")';
			}
			const text = window.L.DomUtil.create(
				'span',
				'cool-value-tooltip-text',
				tip,
			);
			text.innerText =
				content.label ? content.label + ': ' + content.value : content.value;
		} else {
			window.L.DomUtil.removeClass(tip, 'cool-value-tooltip--focused');
			tip.innerText = content.value;
		}
	}

	show() {
		this._container.style.display = 'block';
	}

	hide() {
		this._container.style.display = 'none';
	}

	isVisible() {
		return this._container.style.display === 'block';
	}

	// Place the tooltip at fixed viewport coordinates.
	setPosition(left, top) {
		this._container.style.left = left + 'px';
		this._container.style.top = top + 'px';
	}

	// Place the tooltip next to a pointer position, kept inside the viewport.
	placeNearPoint(x, y) {
		const w = this._container.offsetWidth;
		const h = this._container.offsetHeight;
		let left = x + 12;
		let top = y + 12;
		if (left + w > window.innerWidth) left = x - w - 12;
		if (top + h > window.innerHeight) top = y - h - 12;
		this.setPosition(Math.max(0, left), Math.max(0, top));
	}

	get offsetWidth() {
		return this._container.offsetWidth;
	}

	get offsetHeight() {
		return this._container.offsetHeight;
	}

	destroy() {
		this._container.remove();
	}
}

app.definitions.valueTooltip = ValueTooltip;
