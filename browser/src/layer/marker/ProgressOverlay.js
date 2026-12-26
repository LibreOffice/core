/* -*- js-indent-level: 8 -*- */
/*
 * L.ProgressOverlay is used to overlay progress images over the map.
 */

/* global app $ */
L.ProgressOverlay = window.L.Layer.extend({

	options: {
		spinnerSpeed: 30
	},

	initialize: function (size) {

		window.L.Layer.prototype.initialize.call(this);

		this._size = size;
		this._percent = 0;
		this._initLayout();
		this.intervalTimer = undefined;
	},

	// create layout but don't add to the DOM yet
	_initLayout: function () {
		this._container = window.L.DomUtil.create('div', 'leaflet-progress-layer');
		this._spinner = window.L.DomUtil.create('div', 'leaflet-progress-spinner', this._container);
		this._spinnerCanvas = window.L.DomUtil.create('canvas', 'leaflet-progress-spinner-canvas', this._spinner);

		if (window.logoURL) {
			this._spinner.style.setProperty(
				'--spinner-logo',
				`url("${window.logoURL}")`
			);
			this._spinnerCanvas.style.opacity = '0';
		}
		this._brandLabel = window.L.DomUtil.create('div', 'leaflet-progress-label brand-label', this._container);
		this._brandLabel.textContent = app.util.getProductName();


		this._label = window.L.DomUtil.create('div', 'leaflet-progress-label', this._container);
		this._label.id = 'leaflet-progress-label';
		this._progress = window.L.DomUtil.create('div', 'leaflet-progress', this._container);
		this._bar = window.L.DomUtil.create('span', '', this._progress);
		this._value = window.L.DomUtil.create('span', '', this._bar);

		window.L.DomUtil.setStyle(this._value, 'line-height', this._size.y + 'px');

		this._container.style.width  = this._size.x + 'px';

		window.L.DomEvent
			.disableClickPropagation(this._progress)
			.disableScrollPropagation(this._container);
	},

	shutdownTimer: function() {
		if (this.intervalTimer)
			clearInterval(this.intervalTimer);
		this.intervalTimer = undefined;

		if (this._spinnerInterval)
			clearInterval(this._spinnerInterval);
		this._spinnerInterval = undefined;
	},

	showSpinner: function() {
		this._container.style.opacity = '';
		this._container.style.pointerEvents = '';
		const documentContainer = window.L.DomUtil.get('document-container');
		if (this._container.parentNode !== documentContainer) // a move drops the focus
			documentContainer.appendChild(this._container);
		this._spinnerInterval = app.LOUtil.startSpinner(this._spinnerCanvas, this.options.spinnerSpeed);
	},

	hasFocus: function() {
		return this._container.contains(document.activeElement);
	},

	hideSpinner: function() {
		if (!this._container)
			return;
		if (!this.hasFocus()) {
			$(this._container).remove();
			return;
		}
		// the overlay stays until the focus moves
		this._container.style.opacity = '0';
		this._container.style.pointerEvents = 'none';
		const deadline = Date.now() + 5000;
		this.intervalTimer = setInterval(() => { // no focus events in a background tab
			const map = this._focusMap;
			const ready = map && map._docLoaded && !map.uiManager.isAnyDialogOpen();
			if (this.hasFocus() && ready)
				map.focus(); // to the document, also in view mode
			if (this.hasFocus() && Date.now() < deadline)
				return;
			this.shutdownTimer();
			$(this._container).remove();
		}, 100);
	},

	// with the focus here at load, a screen reader skips reading out the page
	_holdFocus: function() {
		if (!window.enableAccessibility || !window.prefs.getBoolean('accessibilityState')
			|| !this._isFocusFree())
			return false;
		this._container.setAttribute('role', 'progressbar');
		this._container.setAttribute('aria-labelledby', this._label.id);
		this._container.tabIndex = -1;
		this.showSpinner();
		// after main.js sets app.idleHandler.map, before the load event
		queueMicrotask(() => {
			if (this._isFocusFree())
				this._container.focus({ preventScroll: true });
		});
		return true;
	},

	_isFocusFree: function() {
		const active = document.activeElement;
		return !active || active === document.body || this.hasFocus();
	},

	// Show the progress bar, but only if things seem slow, or at once with screen reading on
	delayedStart: function(map, label, bar) {
		this.setLabel(label);
		this.setBar(false);
		this.setValue(0);

		this.shutdownTimer();
		this._focusMap = map;
		const shown = this._holdFocus();

		var self = this;
		self.state = 0;
		this.intervalTimer = setInterval(
			function() {
				self.state = self.state + 1;
				switch (self.state) {
				// 0.5s -> start the spinner
				case 1:
					if (!shown)
						self.showSpinner();
					break;
				// 2s -> enable the progress bar if we have one & it's low
				case 4:
					if (self._percent < 80)
						self.setBar(bar);
					break;
				// 3s -> show the bar if it's not up.
				case 6:
					self.setBar(bar);
					break;
				}
			}, 500 /* ms */);
	},

	// Hide ourselves if there is anything to hide
	end: function() {
		this.shutdownTimer();
		this.hideSpinner();
	},

	setLabel: function (label) {
		if (this._container && this._label.textContent !== label) {
			this._label.textContent = label;
		}
	},

	setBar: function (bar) {
		if (this._container) {
			if (bar) {
				this._progress.style.visibility = '';
			}
			else {
				this._progress.style.visibility = 'hidden';
			}
		}
	},

	setValue: function (value) {
		if (this._container) {
			this._percent = value;
			this._bar.style.width = value + '%';
			this._value.textContent = value + '%';
		}
	}
});

window.L.progressOverlay = function (size) {
	return new window.L.ProgressOverlay(size);
};
