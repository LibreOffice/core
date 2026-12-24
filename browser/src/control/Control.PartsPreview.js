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
 * window.L.Control.PartsPreview
 */

/* global _ _n app $ Hammer _UNO cool JSDialog buildSlideSectionHeader buildSlideDragGhost LinkUpdate
   buildSlideLinkPanel buildSlidePresentationsRow DPIChangeListener SlideLinkCompare */

// Drag data type that marks a drag as carrying slides to import from another
// presentation, with a payload of {slides:[...]} source slide indices. A drag
// reordering the current slides carries no custom type, so the presence of
// this type tells an import drag apart from a reorder drag.
const SLIDE_IMPORT_DND_TYPE = 'application/x-cool-slide-import';

// True when the drag carries slides from the slide import pane.
function isSlideImportDrag(e) {
	const types = e.dataTransfer && e.dataTransfer.types;
	return !!types && Array.prototype.indexOf.call(types, SLIDE_IMPORT_DND_TYPE) !== -1;
}

// The slides named by a slide import drag, or an empty array. The data is
// only readable once the drop happens, so this returns nothing on dragover.
function readSlideImportDrag(e) {
	try {
		const data = e.dataTransfer.getData(SLIDE_IMPORT_DND_TYPE);
		const parsed = data ? JSON.parse(data) : null;
		return parsed && Array.isArray(parsed.slides) ? parsed.slides : [];
	} catch (ex) {
		return [];
	}
}

// The size in CSS pixels at which the slide previews are requested, from the custom properties
// that the stylesheets set on the root element. The slide list holds a thumbnail inside its
// largest size, and a thumbnail in the grid view is square.
function previewSize(gridMode) {
	const style = getComputedStyle(document.documentElement);
	if (gridMode) {
		const size = parseFloat(style.getPropertyValue('--preview-img-grid-size'));
		return { width: size, height: size };
	}
	return {
		width: parseFloat(style.getPropertyValue('--preview-img-max-width')),
		height: parseFloat(style.getPropertyValue('--preview-img-max-height')),
	};
}

window.L.Control.PartsPreview = window.L.Control.extend({
	options: {
		fetchThumbnail: true,
		autoUpdate: true,
		imageClass: '',
		frameClass: '',
		axis: '',
		allowOrientation: true
	},
	partsFocused: false,

	_focusedCurrentPart: undefined,

	initialize: function (container, preview, options) {
		window.L.setOptions(this, options);

		if (!container) {
			container = window.L.DomUtil.get('presentation-controls-wrapper');
		}

		if (!preview) {
			preview = window.L.DomUtil.get('slide-sorter');
		}

		this._container = container;
		this._partsPreviewCont = preview;
		this._partsPreviewCont.setAttribute('role', 'listbox');
		this._partsPreviewCont.setAttribute('aria-multiselectable', 'true');
		this._partsPreviewCont.onscroll = this._onScroll.bind(this);
		this._partsPreviewCont.addEventListener('click', this._onEmptyAreaClick.bind(this));
		this._idNum = 0;
		this._width = 0;
		this._height = 0;
		this._scrollTask = null;
		this._menuPosEl = null;
		this.partsFocusedApplied = false;
		this._dragState = null;

		// A click clears the slide sorter focus mode, unless that same click
		// re-focused a preview.
		document.addEventListener('click', () => {
			this.partsFocusedApplied = false;
		}, true);
		document.body.addEventListener('click', () => {
			if (!this.partsFocusedApplied && this.partsFocused)
				this.partsFocused = false;
		});
	},

	onAdd: function (map) {
		this._previewInitialized = false;
		this._gridMode = false;
		const size = previewSize(false);
		this.options.maxWidth = size.width;
		this.options.maxHeight = size.height;
		this._previewTiles = [];
		this._sectionHeaders = []; // Section header DOM elements
		this._collapsedSections = new Set(); // Names of sections collapsed by the user
		// The headers of the linked presentations, one above the first section of each, and
		// what they were built from, as _presentationsKey gives it.
		this._presentationHeaders = [];
		this._presentationsShown = '';
		// The identifiers of the linked presentations the user expanded. A presentation
		// shows collapsed, as one tile under its header, until it is expanded.
		this._expandedPresentations = new Set();
		// The row above the maximized grid with the actions on every linked presentation at
		// once, with its two buttons, once the sorter has shown a presentation.
		this._presentationsRow = null;
		// The panel beside the sorter that shows one linked presentation, while it is open:
		// the identifier of the presentation, its header in the sorter, the panel element,
		// its title row and the deck inside it that holds the section headers and the
		// frames of the presentation.
		this._linkPanel = null;
		// The identifier of the presentation the panel is closed on for the length of a
		// change to the frames or the headers, the element that held the focus in the panel
		// then, and how far the deck of the panel was scrolled.
		this._linkPanelSuspended = null;
		this._addedSectionPart = undefined;
		this._direction = this.options.allowOrientation ?
			(!window.mode.desktopView() && window.L.DomUtil.isPortrait() ? 'x' : 'y') :
			this.options.axis;

		map.on('updateparts', this._updateDisabled, this);
		map.on('updatepart', this._updatePart, this);
		map.on('invalidateparts', this._invalidateParts, this);
		map.on('vectorcontentstale', this._onVectorContentStale, this);
		map.on('tilepreview', this._updatePreview, this);
		map.on('tilepreviewgone', this._onPreviewGone, this);
		map.on('insertpage', this._insertPreview, this);
		map.on('deletepage', this._deletePreview, this);
		map.on('scrolllimit', this._invalidateCurrentPart, this);
		map.on('scrolllimits', this._invalidateParts, this);
		map.on('scrolltopart', this._scrollToPart, this);
		map.on('beforerequestpreview', this._beforeRequestPreview, this);
		map.on('updatesections', this._updateSections, this);
		app.events.on('slidelink:changed', this._onLinksChanged.bind(this));
		map.on('addview', this._updateViewAvatars, this);
		map.on('removeview', this._updateViewAvatars, this);
		map.on('updateviewpart', this._updateViewAvatars, this);
		map.on('updateviewparked', this._updateViewAvatars, this);

		window.addEventListener('resize', window.L.bind(this._resize, this));

		// Browser zoom, and moving the window to a screen with another scale, change the device
		// pixel ratio, and the thumbnails are fetched again at the new one. The fetch runs as a
		// layouting task, so it comes after the canvas has taken the new ratio into app.dpiScale,
		// which sets the size of the requests.
		this._dpiListener = new DPIChangeListener(() => {
			app.layoutingService.appendLayoutingTask(() => this._onDevicePixelRatioChange());
		});
		this._dpiListener.start();
	},

	onRemove: function () {
		this._dpiListener.stop();
	},

	createScrollbar: function () {
		this._partsPreviewCont.style.whiteSpace = 'nowrap';
	},

	_updateDisabled: function () {
		const selectedPart = app.map._docLayer._selectedPart;

		const docType = app.map._docLayer._docType;

		if (docType === 'presentation' || docType === 'drawing') {
			if (!this._previewInitialized)
			{
				// Draw documents have pages, presentations have slides.
				this._partsPreviewCont.setAttribute('aria-label',
					docType === 'drawing' ? _('Pages') : _('Slides'));

				// make room for the preview
				var docContainer = this._map.options.documentContainer;

				if (!window.L.DomUtil.hasClass(docContainer, 'parts-preview-document'))
					window.L.DomUtil.addClass(docContainer, 'parts-preview-document');

				this._addContainerDnDHandlers();

				// Add a special frame just as a drop-site for reordering.
				var frameClass = 'preview-frame ' + this.options.frameClass;
				var frame = window.L.DomUtil.create('div', frameClass, this._partsPreviewCont);
				this._addDnDHandlers(frame);
				frame.setAttribute('draggable', false);
				frame.setAttribute('id', 'first-drop-site');
				// reorder-only drop target, not a slide - keep it out of the listbox
				frame.setAttribute('aria-hidden', 'true');

				if (window.mode.desktopView()) {
					window.L.DomUtil.setStyle(frame, 'height', '20px');
					window.L.DomUtil.setStyle(frame, 'margin', '0em');
				}

				// Create the preview parts
				for (var i = 0; i < app.impress.partList.length; i++) {
					this._previewTiles.push(this._createPreview(i, app.impress.partList[i].part));
				}
				if (!app.file.fileBasedView)
					window.L.DomUtil.addClass(this._previewTiles[selectedPart], 'preview-img-currentpart');
				this._ensureVisiblePreviews(); // Load previews.
				this._previewInitialized = true;
				this._focusCurrentSlideOnLoad();
				this._updateSelectedSection();
				// The link list may be known before the previews are.
				this._updatePresentationHeaders(true);
			}
			else
			{
				this._syncPreviews();

				if (!app.file.fileBasedView) {
					// change the border style of the selected preview.
					for (let j = 0; j < app.impress.partList.length; j++) {
						window.L.DomUtil.removeClass(this._previewTiles[j], 'preview-img-currentpart');
						window.L.DomUtil.removeClass(this._previewTiles[j], 'preview-img-selectedpart');
						if (j === selectedPart)
							window.L.DomUtil.addClass(this._previewTiles[j], 'preview-img-currentpart');
						else if (app.impress.partList[j].selected)
							window.L.DomUtil.addClass(this._previewTiles[j], 'preview-img-selectedpart');
					}

					// The engine can move the current slide on its own, as it
					// does for the slide an insert creates. The focus follows
					// it while the sorter owns the keyboard, so a screen
					// reader announces the slide the sorter marks as the
					// current one. Without the keyboard, the sorter scrolls to show
					// the current slide.
					const currentPartMoved = this._focusedCurrentPart !== selectedPart;
					this._focusedCurrentPart = selectedPart;
					if (currentPartMoved) {
						this._revealPart(selectedPart);
						if (this.hasSlideFocus() || this.partsFocused)
							this.focusCurrentSlide();
						else
							this._scrollToPart(selectedPart);
					}
					this._sendTabThumbnail();
				}
				this._updateSelectedSection();
			}

			this._updateLinkMarks();
			this._updateA11ySelection();
			this._updateViewAvatars();

			if (!this.options.allowOrientation) {
				return;
			}

			// update portrait / landscape
			var removePreviewImg = 'preview-img-portrait';
			var addPreviewImg = 'preview-img-landscape';
			var removePreviewFrame = 'preview-frame-portrait';
			var addPreviewFrame = 'preview-frame-landscape';
			if (window.L.DomUtil.isPortrait()) {
				removePreviewImg = 'preview-img-landscape';
				addPreviewImg = 'preview-img-portrait';
				removePreviewFrame = 'preview-frame-landscape';
				addPreviewFrame = 'preview-frame-portrait';
			}

			for (i = 0; i < app.impress.partList.length; i++) {
				window.L.DomUtil.removeClass(this._previewTiles[i], removePreviewImg);
				window.L.DomUtil.addClass(this._previewTiles[i], addPreviewImg);
				if (app.impress.isSlideHidden(i))
					window.L.DomUtil.addClass(this._previewTiles[i], 'hidden-slide');
				else
					window.L.DomUtil.removeClass(this._previewTiles[i], 'hidden-slide');
			}

			var previewFrame = $(this._partsPreviewCont).find('.preview-frame');
			previewFrame.removeClass(removePreviewFrame);
			previewFrame.addClass(addPreviewFrame);

			// re-create scrollbar with new direction
			this._direction = !window.mode.desktopView() && !window.mode.tabletView() && window.L.DomUtil.isPortrait() ? 'x' : 'y';
		}
	},

	// Keep the listbox selection state current: aria-selected on every
	// selected slide, and the roving tab stop (tabindex 0) on the current one.
	_updateA11ySelection: function () {
		var selectedPart = this._map._docLayer._selectedPart;
		var partList = (app.impress && app.impress.partList) || [];
		var activeTab = (selectedPart >= 0 && selectedPart < this._previewTiles.length)
			? selectedPart : 0;
		var focusedTab = this._previewTiles.indexOf(document.activeElement);
		if (focusedTab !== -1)
			activeTab = focusedTab;
		for (var i = 0; i < this._previewTiles.length; i++) {
			var img = this._previewTiles[i];
			if (!img)
				continue;
			var selected = app.file.fileBasedView
				? i === activeTab
				: (i === selectedPart || (partList[i] && partList[i].selected));
			img.setAttribute('aria-selected', selected ? 'true' : 'false');
			img.setAttribute('tabindex', i === activeTab ? '0' : '-1');
		}
	},

	isPaddingClick: function (element, e, part) {
		var style = window.getComputedStyle(element, null);
		var nTop = parseInt(style.getPropertyValue('padding-top'));
		var nRight = parseFloat(style.getPropertyValue('padding-right'));
		var nLeft = parseFloat(style.getPropertyValue('padding-left'));
		var nBottom = parseFloat(style.getPropertyValue('padding-bottom'));
		var width = element.offsetWidth;
		var height = element.offsetHeight;
		var x = parseFloat(e.offsetX);
		var y = parseFloat(e.offsetY);

		if (part === 'top')         // Clicked on top padding?
			return !(y > nTop);
		else if (part === 'bottom') // Clicked on bottom padding?
			return !(y < height - nBottom);
		else                        // Clicked on any padding?
			return !((x > nLeft && x < width - nRight) && (y > nTop && y < height - nBottom));
	},

	_getMenuPosEl: function () {
		if (!this._menuPosEl) {
			this._menuPosEl = document.createElement('div');
			this._menuPosEl.id = 'slide-context-menu-pos';
			this._menuPosEl.style.position = 'absolute';
			this._container.appendChild(this._menuPosEl);
		}
		return this._menuPosEl;
	},

	// Puts the anchor of the context menus at the point of the given event and returns it.
	_menuPosElAt: function (e) {
		var menuPosEl = this._getMenuPosEl();
		var rect = this._container.getBoundingClientRect();
		menuPosEl.style.left = (e.clientX - rect.left) + 'px';
		menuPosEl.style.top = (e.clientY - rect.top) + 'px';
		return menuPosEl;
	},

	// The proportions of the document's slides, as height over width, from
	// the same document sizes the preview fetch uses. Falls back to the 16:9
	// slide default while the sizes are not known yet.
	_slideRatio: function () {
		const docLayer = this._map._docLayer;
		let width = 0;
		let height = 0;
		if (docLayer) {
			if (docLayer._partDimensions &&
			    docLayer._partDimensions.length === docLayer._parts) {
				width = docLayer.getPartWidth(0);
				height = docLayer.getPartHeight(0);
			}
			if (!(width > 0 && height > 0)) {
				width = docLayer._partWidthTwips;
				height = docLayer._partHeightTwips;
			}
		}
		if (!(width > 0 && height > 0) && app.activeDocument && app.activeDocument.fileSize) {
			width = app.activeDocument.fileSize.x;
			height = app.activeDocument.fileSize.y;
		}
		return (width > 0 && height > 0) ? height / width : 9 / 16;
	},

	// The picture a preview shows in place of a thumbnail that has not
	// arrived: the glyph from the named meta tag (the previewSmile mark, or
	// the previewImg spinner while a request is under way) centered on a box
	// with the slides' own proportions. The box gives the placeholder the
	// intrinsic shape of a loaded thumbnail, so it takes the same size in
	// every layout; the glyph's own square would otherwise set the shape.
	_placeholderSrc: function (metaName) {
		const ratio = this._slideRatio();
		this._placeholderCache = this._placeholderCache || {};
		const cached = this._placeholderCache[metaName];
		if (cached && cached.ratio === ratio)
			return cached.src;

		const base64Prefix = 'data:image/svg+xml;base64,';
		const content = document.querySelector('meta[name="' + metaName + '"]').content;
		const glyphMarkup = window.atob(content.substring(base64Prefix.length));
		const boxWidth = 512;
		const boxHeight = Math.round(boxWidth * ratio);
		const glyphSize = Math.round(Math.min(boxWidth, boxHeight) / 2);
		// The glyph goes in as a nested svg sized to its spot in the box;
		// its own fixed width and height would win over the wrapper's
		// sizes, so they go away.
		const tagEnd = glyphMarkup.indexOf('>');
		const glyph = glyphMarkup.substring(0, tagEnd)
			.replace(/\s(?:width|height)=(?:"[^"]*"|'[^']*')/g, '') +
			' x="' + Math.round((boxWidth - glyphSize) / 2) + '"' +
			' y="' + Math.round((boxHeight - glyphSize) / 2) + '"' +
			' width="' + glyphSize + '" height="' + glyphSize + '"' +
			glyphMarkup.substring(tagEnd);
		const src = base64Prefix + window.btoa(
			'<svg xmlns="http://www.w3.org/2000/svg" width="' + boxWidth +
			'" height="' + boxHeight + '">' + glyph + '</svg>');
		this._placeholderCache[metaName] = {ratio: ratio, src: src};
		return src;
	},

	// Point a preview at the named placeholder glyph. The property holds the
	// name of the meta tag the picture is built from; a preview showing a
	// fetched thumbnail has it unset.
	_setPlaceholder: function (img, metaName) {
		img.placeholderName = metaName;
		const src = this._placeholderSrc(metaName);
		if (img.src !== src)
			img.src = src;
	},

	// Rebuild the placeholders on the previews that still show one, so their
	// boxes follow the slide proportions currently in use. A preview showing
	// a fetched thumbnail is left alone.
	_refreshPlaceholders: function () {
		for (let i = 0; i < this._previewTiles.length; ++i) {
			const img = this._previewTiles[i];
			if (img && img.placeholderName)
				this._setPlaceholder(img, img.placeholderName);
		}
	},

	// Put every other user's avatar on the preview of the slide that user is on.
	_updateViewAvatars: function () {
		if (!this._previewInitialized || !this._map.userList)
			return;

		if (window.mode.phoneView() || window.mode.isInteractivePreview() || this._map.userList.hideUserList())
			return;

		var viewIdsByPart = new Map();
		var myViewId = this._map._docLayer._viewId;

		for (var viewId in this._map._viewInfo) {
			var id = parseInt(viewId);
			var part = this._map._viewInfo[viewId].part;
			// A parked view has nobody behind it until its browser comes back.
			if (id === myViewId || !part || this._map.isViewParked(id))
				continue;
			if (!viewIdsByPart.has(part))
				viewIdsByPart.set(part, []);
			viewIdsByPart.get(part).push(id);
		}

		for (var i = 0; i < this._previewTiles.length; i++) {
			var img = this._previewTiles[i];
			if (!img || !img.parentNode)
				continue;
			this._setFrameAvatars(img, i, viewIdsByPart.get(img._part) || []);
		}
	},

	// The avatars of the given views over one preview
	_setFrameAvatars: function (img, i, viewIds) {
		// Every slide is offered on every update; only redo the ones that changed.
		var key = viewIds.join(',');
		if (img.viewKey === key)
			return;
		img.viewKey = key;

		var map = this._map;
		var frame = img.parentNode;
		var strip = frame.querySelector('.preview-avatars');

		img.viewNames = viewIds.map(function (viewId) {
			return map.getViewName(viewId) || '';
		});
		this._setPreviewPositionLabels(img, i);

		if (!viewIds.length) {
			if (strip)
				strip.remove();
			return;
		}

		if (!strip) {
			strip = window.L.DomUtil.create('div', 'preview-avatars');
			strip.setAttribute('aria-hidden', 'true');
			frame.insertBefore(strip, img.nextSibling);
		}

		var slots = app.SlideAvatars.slots(viewIds.length);

		var children = viewIds.slice(0, slots.faces).map(function (viewId, index) {
			// The user list keeps the avatar between updates
			var user = map.userList.users.get(viewId);
			var avatar = map.userList.createAvatar(user && user.cachedSlideAvatar,
				viewId, img.viewNames[index], undefined,
				app.LOUtil.rgbToHex(map.getViewColor(viewId)));
			if (user)
				user.cachedSlideAvatar = avatar;
			avatar.setAttribute('data-cooltip', img.viewNames[index]);
			// A drag grabbed on a face starts from the frame, as one
			// grabbed on the picture does.
			avatar.draggable = false;
			if (!avatar.namesItsUser) {
				avatar.namesItsUser = true;
				window.L.control.attachTooltipEventListener(avatar, map);
				window.L.DomEvent.on(avatar, 'click', this._selectSlideUnder);
			}
			return avatar;
		}, this);

		if (slots.hidden) {
			var more = window.L.DomUtil.create('span', 'preview-avatars-more');
			more.textContent = app.SlideAvatars.counterText(slots.hidden);
			more.setAttribute('data-cooltip', _('Show everyone on this slide'));
			window.L.control.attachTooltipEventListener(more, map);
			window.L.DomEvent.on(more, 'click', function (e) {
				window.L.DomEvent.stop(e);
				this._openFrameUserList(more, viewIds);
			}, this);
			children.push(more);
		}

		strip.replaceChildren.apply(strip, children);
	},

	_openFrameUserList: function (anchor, viewIds) {
		var map = this._map;
		var present = viewIds.filter(function (viewId) {
			return map.hasInfoForView(viewId);
		});

		JSDialog.OpenDropdown(
			'slide-frame-users',
			anchor,
			[{
				type: 'json',
				content: {
					id: 'slide-frame-users-list',
					type: 'htmlcontent',
					htmlId: 'slideuserspopup',
					viewIds: present,
				},
			}],
			function () {
				JSDialog.CloseAllDropdowns();
				return true;
			},
			'', false, false, true);
	},

	_createPreview: function (i, part) {
		var frameClass = 'preview-frame ' + this.options.frameClass;
		var frame = window.L.DomUtil.create('div', frameClass, this._partsPreviewCont);
		frame.id = 'preview-frame-part-' + this._idNum;
		this._addDnDHandlers(frame);
		window.L.DomUtil.create('span', 'preview-helper', frame);

		// Holds the slide's 1-based position as its text.
		const slideNumber = window.L.DomUtil.create('span', 'preview-slide-number', frame);
		slideNumber.setAttribute('aria-hidden', 'true');

		var imgClassName = 'preview-img ' + this.options.imageClass;
		var img = window.L.DomUtil.create('img', imgClassName, frame);
		// A drag grabbed on the picture starts from the frame, the nearest
		// draggable ancestor, so it carries the slide marker data and shows
		// the framed preview as its ghost.
		img.draggable = false;
		img.setAttribute('role', 'option');
		img.setAttribute('aria-selected', 'false');
		// roving tabindex - only the current slide is a tab stop so Tab
		// enters the list once and the arrow keys move within it
		img.setAttribute('tabindex', '-1');
		window.L.control.attachTooltipEventListener(img, this._map);
		img.id = 'preview-img-part-' + this._idNum;
		// The part number of the slide this preview shows: the slide's
		// stable unique id, carried by the slide list entries.
		img._part = part;
		// The mark of a slide that is linked to another file, drawn over the
		// corner of the thumbnail. It is a picture alone, so the pointer goes
		// through it to the thumbnail, which describes the link.
		img._linkBadge = window.L.DomUtil.create('span', 'preview-link-badge', frame);
		img._linkBadge.setAttribute('aria-hidden', 'true');
		this._setPreviewLinkMark(img, i);
		this._setPlaceholder(img, 'previewSmile');
		img.fetched = false;
		if (!window.mode.desktopView()) {
			(new Hammer(img, {recognizers: [[Hammer.Press]]}))
				.on('press', function (e) {
					// The overview slide stays the first slide.
					const partId = parseInt(this._findClickedPart(e.target.parentNode)) - 1;
					if (this._map.isEditMode() && !this._isMasterView() &&
						!this._isOverviewPart(partId)) {
						this._addDnDTouchHandlers(e);
					}
				}.bind(this));
		}
		window.L.DomEvent.on(img, 'click', function (e) {
			window.L.DomEvent.stopPropagation(e);
			window.L.DomEvent.stop(e);
			var part = this._findClickedPart(e.target.parentNode);
			if (part !== null)
				var partId = parseInt(part) - 1; // The first part is just a drop-site for reordering.
			if (!window.mode.desktopView() && partId === this._map._docLayer._selectedPart && !app.file.fileBasedView) {
				// if mobile or tab then second tap will open the mobile wizard
				if (this._map._permission === 'edit') {
					// Remove selection to get the slide properties in mobile wizard.
					app.socket.sendMessage('resetselection');
					setTimeout(function () {
						app.dispatcher.dispatch('mobile_wizard');
					}, 0);
				}
			} else {
				this._setPart(e);
				if (!window.mode.desktopView()) {
					// needed so on-screen keyboard doesn't pop up when switching slides,
					// but would cause PgUp/Down to not work on desktop in slide sorter
					document.activeElement.blur();
				}
				// A plain click on the tile of a collapsed presentation opens the panel
				// on the presentation, with the slide of the tile the current one.
				if (!e.ctrlKey && !e.shiftKey && !e.altKey && !e.metaKey &&
				    !cool.Comment.isAnyEdit() &&
				    frame.classList.contains('presentation-tile')) {
					const header = this._presentationHeaderStartingAt(img);
					if (header)
						this._openLinkPanel(header);
				}
			}
			img.focus();
		}, this);

		// A double-click on a slide in the maximized grid returns to the normal layout. The first
		// click of the pair has already selected the slide, so the strip scrolls to show it and it
		// keeps the focus. While a comment is being edited a click stays on the comment and the
		// slide does not change, so the double-click leaves the layout as it is too.
		window.L.DomEvent.on(img, 'dblclick', function (e) {
			var expander = this._map.paneExpander;
			if (!expander || expander.getMode() !== 'expanded')
				return;
			if (e.ctrlKey || e.shiftKey || e.altKey || e.metaKey)
				return;
			if (cool.Comment.isAnyEdit())
				return;
			window.L.DomEvent.stop(e);
			var part = this._findClickedPart(img.parentNode);
			expander.reset();
			if (part !== null && part !== -1)
				this._scrollToPart(parseInt(part) - 1);
			img.focus();
		}, this);

		var that = this;
		img.onfocus = function () {
			that._map._clip.clearSelection();
			that._map._clip.setTextSelectionType('slide');
			that.partsFocused = true;
			that.partsFocusedApplied = true;
		};

		var that = this;
		window.L.DomEvent.on(frame, 'contextmenu', function(e) {
			e.preventDefault();
			if (this._isMasterView()) {
				this._openMasterContextMenu(e, img, false);
				return;
			}
			// The frame area only offers Paste and Insert, both of which need
			// edit access, so in read-only mode just suppress the system menu.
			if (app.map.isReadOnlyMode())
				return;

			var nPos = undefined;
			if (this.isPaddingClick(frame, e, 'top'))
				nPos = that._findClickedPart(frame) - 1;
			else if (this.isPaddingClick(frame, e, 'bottom'))
				nPos = that._findClickedPart(frame);
			else if (this.isPaddingClick(frame, e, 'right') || this.isPaddingClick(frame, e, 'left'))
				nPos = that._findClickedPart(frame);

			if (!that._isSelected(e))
				that._setPart(e);
			img.focus();

			var entries = [];
			// Offer Paste whenever we can read the clipboard: the browser Clipboard
			// API, or the Mac app's native clipboard bridge. (The other apps drive
			// slide copy/paste through their own native clipboard, which is not
			// wired up for slides yet, so leave them on the Clipboard-API check.)
			if (window.L.Browser.clipboardApiAvailable || window.ThisIsTheMacOSApp) {
				entries.push({
					id: 'paste',
					type: 'comboboxentry',
					text: _('Paste'),
					img: 'Paste',
					class: 'unoPaste',
					pos: 0,
				});
			}
			entries.push({
				id: 'newslide',
				type: 'comboboxentry',
				text: _UNO(that._map._docLayer._docType == 'presentation' ? '.uno:InsertSlide' : '.uno:InsertPage', 'presentation'),
				img: 'InsertPage',
				class: 'unoInsertPage',
				pos: 0,
			});

			var menuPosEl = that._getMenuPosEl();
			var rect = that._container.getBoundingClientRect();
			menuPosEl.style.left = (e.clientX - rect.left) + 'px';
			menuPosEl.style.top = (e.clientY - rect.top) + 'px';

			var callback = function(objectType, eventType, object, data, entry) {
				if (eventType !== 'selected')
					return false;
				if (entry.id === 'paste') {
					if (nPos === undefined)
						nPos = that._findClickedPart(frame);
					that._pasteSlide(nPos);
				} else if (entry.id === 'newslide') {
					that._map.insertPage(nPos);
				}
				JSDialog.CloseAllDropdowns();
				return true;
			};

			JSDialog.OpenDropdown(
				'slide-frame-menu',
				menuPosEl,
				entries,
				callback,
				'',
				false,
				false,
				true,
			);
		}, this);

		window.L.DomEvent.on(img, 'contextmenu', function(e) {
			e.stopPropagation();
			e.preventDefault();
			if (this._isMasterView()) {
				this._openMasterContextMenu(e, img, true);
				return;
			}

			if (!that._isSelected(e))
				that._setPart(e);
			img.focus();

			var part = that._findClickedPart(img.parentNode);
			var partIndex = parseInt(part) - 1;
			let sectionStartPart = app.impress.getFirstSelectedSlideIndex();
			if (sectionStartPart === -1)
				sectionStartPart = that._map._docLayer._selectedPart;
			var isPresentation = that._map._docLayer._docType === 'presentation';

			var entries = [];
			if (!(app.impress.hasOverviewPage && that._map._docLayer._selectedPart === 0)) {
				entries.push({
					id: 'copy',
					type: 'comboboxentry',
					text: _('Copy'),
					img: 'Copy',
					class: 'unoCopy',
					pos: 0,
				});
			}
			entries.push({
				id: 'paste',
				type: 'comboboxentry',
				text: _('Paste'),
				img: 'Paste',
				class: 'unoPaste',
				pos: 0,
			});
			entries.push({
				id: 'newslide',
				type: 'comboboxentry',
				text: _UNO(isPresentation ? '.uno:InsertSlide' : '.uno:InsertPage', 'presentation'),
				img: 'InsertPage',
				class: 'unoInsertPage',
				pos: 0,
			});
			entries.push({
				id: 'duplicateslide',
				type: 'comboboxentry',
				text: _UNO(isPresentation ? '.uno:DuplicateSlide' : '.uno:DuplicatePage', 'presentation'),
				img: 'DuplicatePage',
				class: 'unoDuplicatePage',
				pos: 0,
			});
			entries.push({
				id: 'renameslide',
				type: 'comboboxentry',
				text: _UNO(isPresentation ? '.uno:RenameSlide' : '.uno:RenamePage', 'presentation'),
				img: 'renamemasterpage',
				class: 'unoRenamePage',
				pos: 0,
			});
			if (that._map._docLayer._parts > 1) {
				entries.push({
					id: 'delete',
					type: 'comboboxentry',
					text: _UNO(isPresentation ? '.uno:DeleteSlide' : '.uno:DeletePage', 'presentation'),
					img: 'DeletePage',
					class: 'unoDeletePage',
					pos: 0,
				});
			}
			entries.push({
				id: 'slideproperties',
				type: 'comboboxentry',
				text: _UNO(isPresentation ? '.uno:SlideSetup' : '.uno:PageSetup', 'presentation'),
				img: 'PageSetup',
				class: 'slideproperties',
				pos: 0,
			});
			if (isPresentation && !(app.impress.hasOverviewPage && that._map._docLayer._selectedPart === 0)) {
				// The layout grid of the Change Layout toolbar button, without the separator
				// entry that only gives that button its dropdown arrow.
				const layoutMenu = JSDialog.MenuDefinitions.get('ChangeSlideLayoutMenu').filter(
					function (item) { return item.type !== 'separator'; });
				entries.push({
					id: 'changelayout',
					type: 'comboboxentry',
					text: _('Layout'),
					img: 'changelayout',
					class: 'changelayout',
					pos: 0,
					items: layoutMenu,
				});
			}
			if (isPresentation && app.impress.isSlideHidden(partIndex)) {
				entries.push({
					id: 'showslide',
					type: 'comboboxentry',
					text: _UNO('.uno:ShowSlide', 'presentation'),
					img: 'ShowSlide',
					class: 'showslide',
					pos: 0,
				});
			}
			if (isPresentation && !app.impress.isSlideHidden(partIndex)) {
				entries.push({
					id: 'hideslide',
					type: 'comboboxentry',
					text: _UNO('.uno:HideSlide', 'presentation'),
					img: 'Hideslide',
					class: 'hideslide',
					pos: 0,
				});
			}

			if (that._pageLink(img) !== null) {
				entries.push({
					id: 'unlinkslide',
					type: 'comboboxentry',
					text: _('Unlink Slide'),
					img: 'removehyperlink',
					class: 'unlinkslide',
					pos: 0,
				});
			}

			// Offer Add Section unless a section already starts where the new one would
			var isFirstSectionSlide = false;
			const sections = app.impress.sections;
			if (sections) {
				for (let i = 0; i < sections.length; i++) {
					if (sections[i].startIndex === sectionStartPart) {
						isFirstSectionSlide = true;
						break;
					}
				}
			}
			if (!isFirstSectionSlide) {
				entries.push({
					id: 'addsection',
					type: 'comboboxentry',
					text: _('Add Section'),
					img: 'addslidesection',
					class: 'addsection',
					pos: 0,
				});
			}

			if (isPresentation) {
				entries.push({
					id: 'startfromcurrent',
					type: 'comboboxentry',
					text: _('Start Slideshow from This Slide'),
					img: 'presentation-currentslide',
					class: 'startfromcurrent',
					pos: 0,
				});
			}

			// In read-only mode the slide cannot be changed, but copying it and
			// presenting are still allowed, so drop only the editing entries. The
			// system menu is already suppressed, so when nothing is left just
			// close out.
			if (app.map.isReadOnlyMode())
				entries = entries.filter(function(entry) {
					return entry.id === 'copy' || entry.id === 'startfromcurrent';
				});
			if (entries.length === 0)
				return;

			var menuPosEl = that._getMenuPosEl();
			var rect = that._container.getBoundingClientRect();
			menuPosEl.style.left = (e.clientX - rect.left) + 'px';
			menuPosEl.style.top = (e.clientY - rect.top) + 'px';

			var callback = function(objectType, eventType, object, data, entry) {
				// A click on a cell of the layout grid in the Layout submenu.
				if (objectType === 'toolbutton' && eventType === 'click' &&
					typeof data === 'string' && data.indexOf('.uno:') === 0) {
					that._map.sendUnoCommand(data);
					JSDialog.CloseAllDropdowns();
					return true;
				}
				if (eventType !== 'selected')
					return false;
				switch (entry.id) {
				case 'copy':
					that._map._clip.clearSelection();
					that._map._clip.setTextSelectionType('slide');
					that._map._clip._execCopyCutPaste('copy', '.uno:CopySlide');
					break;
				case 'paste':
					that._pasteSlide(part);
					break;
				case 'newslide':
					that._map.insertPage();
					break;
				case 'duplicateslide':
					that._map.duplicatePage();
					break;
				case 'renameslide':
					app.socket.sendMessage('uno .uno:RenamePage');
					break;
				case 'delete':
					app.dispatcher.dispatch('deletepage');
					break;
				case 'slideproperties':
					app.socket.sendMessage('uno .uno:PageSetup');
					break;
				case 'showslide':
					that._map.showSlide();
					break;
				case 'hideslide':
					that._map.hideSlide();
					break;
				case 'addsection':
					that._addedSectionPart = sectionStartPart;
					app.socket.sendMessage('uno .uno:AddSlideSection');
					break;
				case 'unlinkslide':
					that._map.slideLinks.breakLink(img._part);
					break;
				case 'startfromcurrent':
					app.dispatcher.dispatch('presentation-currentslide', { startSlideNumber: partIndex });
					break;
				}
				JSDialog.CloseAllDropdowns();
				return true;
			};

			JSDialog.OpenDropdown(
				'slide-img-menu',
				menuPosEl,
				entries,
				callback,
				'',
				false,
				false,
				true,
			);
		}, this);

		var imgSize = this._map.getPreview(i, i,
						   this.options.maxWidth,
						   this.options.maxHeight,
						   {autoUpdate: this.options.autoUpdate,
						    fetchThumbnail: false});

		window.L.DomUtil.setStyle(img, 'width', imgSize.width + 'px');
		window.L.DomUtil.setStyle(img, 'height', imgSize.height + 'px');

		this._idNum++;

		return img;
	},

	// An avatar is kept between updates and travels with its user, so the
	// slide it selects is the one it is drawn on now.
	_selectSlideUnder: function (e) {
		window.L.DomEvent.stop(e);
		const frame = e.currentTarget.closest('.preview-frame');
		const picture = frame && frame.querySelector('.preview-img');
		if (!picture)
			return;
		// ctrl and shift pick a slide differently, so they travel with the
		// click rather than being dropped by a synthetic one.
		picture.dispatchEvent(
			new MouseEvent('click', {
				bubbles: true,
				cancelable: true,
				ctrlKey: e.ctrlKey,
				shiftKey: e.shiftKey,
				altKey: e.altKey,
				metaKey: e.metaKey,
			}),
		);
	},

	// The names the faces show, then a count for anyone past them.
	_peopleHere: function (img) {
		const all = img.viewNames || [];
		if (!all.length)
			return '';
		const named = all.filter(function (name) { return name; });
		if (!named.length)
			return _n('with 1 other', 'with %n others', all.length);
		const names = named.slice(0, app.SlideAvatars.slots(all.length).faces);
		const shown = names.join(', ');
		const rest = all.length - names.length;
		// The name goes in through a function, so one holding a '$' pattern
		// goes in as it is.
		const put = function (text) {
			return text.replace('%1', function () { return shown; });
		};
		if (!rest)
			return put(_('with %1'));
		return put(_n('with %1 and 1 other', 'with %1 and %n others', rest));
	},

	// The visible digit is the position. The alt text and the tooltip name a
	// slide by the name it was given, and by its position when it has none.
	// Callers that move a preview to a different position must call this
	// again with the new position. A slide linked to another file names
	// that file and the slide of it in the alt text and the tooltip.
	_setPreviewPositionLabels: function (img, i) {
		const link = this._pageLink(img);
		const position = String(i + 1);
		const name = this._slideName(img);
		const people = this._peopleHere(img);
		const withPeople = function (text) {
			return people ? text + ', ' + people : text;
		};
		const slideNumber = img.parentNode &&
			img.parentNode.querySelector('.preview-slide-number');
		if (slideNumber)
			slideNumber.textContent = position;
		// One pass, with the replacement returned by a function, so a name
		// holding a '$' pattern or a '%N' of its own goes in as it is.
		const fill = function (text, values) {
			return text.replace(/%[123]/g, function (token) {
				return values[token];
			});
		};
		const altSlide = name ? position + ', ' + name : position;
		const tooltipSlide = name || fill(_('Slide %1'), { '%1': position });
		if (link) {
			// A slide tracked by the identifier of the slide it came from
			// names no slide of the source, so %2 is the source then.
			const sourceSlide =
				this._map.slideLinks.getSourceSlideName(img._part) || link.name;
			const sourceName = this._map.slideLinks.getSourceName(link.source);
			const values = { '%2': sourceSlide || sourceName, '%3': sourceName };
			const labels = this._linkLabels(img, sourceSlide);
			values['%1'] = altSlide;
			img.setAttribute('alt', withPeople(fill(labels[0], values)));
			values['%1'] = tooltipSlide;
			img.setAttribute('data-cooltip', withPeople(fill(labels[1], values)));
			return;
		}
		img.setAttribute('aria-posinset', position);
		const setSize =
			(app.impress && app.impress.partList && app.impress.partList.length) ||
			this._previewTiles.length;
		if (setSize > 0) img.setAttribute('aria-setsize', String(setSize));
		img.setAttribute(
			'alt',
			withPeople(fill(_('preview of page %1'), { '%1': altSlide })),
		);
		img.setAttribute('data-cooltip', withPeople(tooltipSlide));
	},

	_slideName: function (img) {
		const layer = this._map._docLayer;
		const index = layer && img._part ? layer.getIndexFromPart(img._part) : -1;
		const entry = index >= 0 ? app.impress.partList[index] : null;
		return (entry && entry.realName) || '';
	},

	// The alt text and the tooltip of a linked slide, naming what the badge
	// shows, or what is wrong with the source when it cannot be read.
	_linkLabels: function (img, sourceSlide) {
		const links = this._map.slideLinks;
		const state = links.getSourceState(img._part);
		if (state === 'missing')
			return [
				_('preview of page %1, %3 is missing'),
				_('%1, %3 is missing'),
			];
		if (links.isMissing(img._part))
			return [
				_('preview of page %1, not found in %3'),
				_('%1, not found in %3'),
			];
		if (state === 'noaccess')
			return [
				_('preview of page %1, no access to %3'),
				_('%1, no access to %3'),
			];
		if (state === 'failed')
			return [
				_('preview of page %1, could not open %3'),
				_('%1, could not open %3'),
			];
		if (links.isOutdated(img._part))
			return sourceSlide
				? [
						_('preview of page %1, %2 changed in %3'),
						_('%1, %2 changed in %3'),
					]
				: [
						_('preview of page %1, changed in %3'),
						_('%1, changed in %3'),
					];
		if (state === 'disconnected')
			return [
				_('preview of page %1, %3 is disconnected'),
				_('%1, %3 is disconnected'),
			];
		return sourceSlide
			? [
					_('preview of page %1, linked to %2 in %3'),
					_('%1, linked to %2 in %3'),
				]
			: [
					_('preview of page %1, linked to %2'),
					_('%1, linked to %2'),
				];
	},

	// The context menu of the slide pane in master view. Its entries act on the masters. A right
	// click on a master offers the entries for that master, and one beside a master offers only
	// the entries for the whole list. Copied masters can be pasted into this presentation or into
	// another one that shows its masters.
	_openMasterContextMenu: function (e, img, onSlide) {
		if (app.map.isReadOnlyMode())
			return;

		if (onSlide && !this._isSelected(e))
			this._setPart(e);
		img.focus();

		const entries = [];
		if (onSlide) {
			entries.push({
				id: 'copy',
				type: 'comboboxentry',
				text: _('Copy'),
				img: 'Copy',
				class: 'unoCopy',
				pos: 0,
			});
		}
		// Beside a master, Paste is offered only where the clipboard can be read, as for slides.
		if (onSlide || window.L.Browser.clipboardApiAvailable || window.ThisIsTheMacOSApp) {
			entries.push({
				id: 'paste',
				type: 'comboboxentry',
				text: _('Paste'),
				img: 'Paste',
				class: 'unoPaste',
				pos: 0,
			});
		}
		entries.push({
			id: 'newmaster',
			type: 'comboboxentry',
			text: _('New Master'),
			img: 'InsertPage',
			class: 'unoInsertMasterPage',
			pos: 0,
		});
		if (onSlide) {
			entries.push({
				id: 'renamemaster',
				type: 'comboboxentry',
				text: _UNO('.uno:RenameMasterPage', 'presentation'),
				img: 'renamemasterpage',
				class: 'unoRenameMasterPage',
				pos: 0,
			});
			entries.push({
				id: 'slideproperties',
				type: 'comboboxentry',
				text: _UNO('.uno:SlideSetup', 'presentation'),
				img: 'PageSetup',
				class: 'slideproperties',
				pos: 0,
			});
		}
		entries.push({
			id: 'closemasterview',
			type: 'comboboxentry',
			text: _UNO('.uno:CloseMasterView', 'presentation'),
			img: 'closemasterview',
			class: 'unoCloseMasterView',
			pos: 0,
		});

		const menuPosEl = this._getMenuPosEl();
		const rect = this._container.getBoundingClientRect();
		menuPosEl.style.left = e.clientX - rect.left + 'px';
		menuPosEl.style.top = e.clientY - rect.top + 'px';

		const callback = (objectType, eventType, object, data, entry) => {
			if (eventType !== 'selected')
				return false;
			switch (entry.id) {
			case 'copy':
				this._map._clip.clearSelection();
				this._map._clip.setTextSelectionType('slide');
				this._map._clip._execCopyCutPaste('copy', '.uno:CopySlide');
				break;
			case 'paste':
				this._pasteSlide();
				break;
			case 'newmaster':
				app.socket.sendMessage('uno .uno:InsertMasterPage');
				break;
			case 'renamemaster':
				app.socket.sendMessage('uno .uno:RenameMasterPage');
				break;
			case 'slideproperties':
				app.socket.sendMessage('uno .uno:PageSetup');
				break;
			case 'closemasterview':
				app.socket.sendMessage('uno .uno:CloseMasterView');
				break;
			}
			JSDialog.CloseAllDropdowns();
			return true;
		};

		JSDialog.OpenDropdown(
			onSlide ? 'slide-img-menu' : 'slide-frame-menu',
			menuPosEl,
			entries,
			callback,
			'',
			false,
			false,
			true,
		);
	},

	// The link of a slide, naming the source document and the slide of it the
	// page was made from, or null for a slide that holds no link of its own.
	_pageLink: function (img) {
		const links = this._map.slideLinks;
		return links && img._part ? links.getLink(img._part) : null;
	},

	// Shows the link mark on the preview of a slide that is linked to another
	// file, and describes the link in the preview's labels.
	_setPreviewLinkMark: function (img, i) {
		this._setLinkMark(img._linkBadge, img._part);
		this._setPreviewPositionLabels(img, i);
	},

	// Marks a badge with the state of the link of the given identifier, as SlideLinks reports
	// it: the class linked while the unit holds a link, and one of broken, outdated, connected
	// and disconnected for the state of the link. Returns the state, an empty string for a unit
	// that holds no link.
	_setLinkMark: function (badge, id) {
		const links = this._map.slideLinks;
		const state = links && id ? links.getLinkState(id) : '';
		badge.classList.toggle('linked', state !== '');
		for (const name of ['broken', 'outdated', 'connected', 'disconnected'])
			badge.classList.toggle(name, state === name);
		return state;
	},

	// Brings the link marks of every preview, section header and presentation header to what
	// the document reports its links to be.
	_updateLinkMarks: function () {
		for (let i = 0; i < this._previewTiles.length; i++) {
			if (this._previewTiles[i])
				this._setPreviewLinkMark(this._previewTiles[i], i);
		}
		for (let h = 0; h < this._sectionHeaders.length; h++) {
			const section = this._sectionHeaders[h]._section;
			this._setHeaderLinkMark(this._sectionHeaders[h], section ? section.id : '');
		}
		for (let p = 0; p < this._presentationHeaders.length; p++) {
			const header = this._presentationHeaders[p];
			this._setHeaderLinkMark(header, header._link.id);
		}
		if (this._linkPanel)
			this._setHeaderLinkMark(this._linkPanel.title, this._linkPanel.id);
	},

	// The link list, or the state of a source, changed: the presentation headers follow the
	// list, and every mark shows its state.
	_onLinksChanged: function () {
		this._updatePresentationHeaders(false);
		this._updateLinkMarks();
	},

	// Relabels every preview from startIndex onward to match its current
	// position in _previewTiles, for callers that insert or remove a
	// preview and thereby shift the position of every one that follows it.
	_updatePreviewPositionLabelsFrom: function (startIndex) {
		for (var i = startIndex; i < this._previewTiles.length; i++) {
			this._setPreviewPositionLabels(this._previewTiles[i], i);
		}
	},

	_updateSections: function (e) {
		if (!this._previewInitialized)
			return;

		var sections = e.sections || [];

		// The headers are about to be built anew; a section drag in progress holds the header
		// it started on and section indices that may no longer apply.
		if (this._dragState && this._dragState.section)
			this._finishDrag(false);

		// The panel of a linked presentation holds section headers of its own, which go
		// with the others; the panel opens again once the presentation headers are rebuilt.
		this._suspendLinkPanel();

		// Remove existing section headers
		for (var i = 0; i < this._sectionHeaders.length; i++) {
			window.L.DomUtil.remove(this._sectionHeaders[i]);
		}
		this._sectionHeaders = [];

		if (!sections || sections.length === 0) {
			this._collapsedSections.clear();
			this._clearAllSectionCollapse();
			this._updatePresentationHeaders(true);
			// Removing the last section un-hides its slides; fetch the
			// thumbnails for any that were collapsed before they were loaded.
			this._ensureVisiblePreviews();
			return;
		}

		// Drop any remembered names that no longer correspond to a section
		// (e.g. after a rename or removal).
		var liveNames = new Set();
		for (var ln = 0; ln < sections.length; ln++)
			liveNames.add(sections[ln].name);
		this._collapsedSections.forEach(function (name) {
			if (!liveNames.has(name))
				this._collapsedSections.delete(name);
		}, this);

		// Insert section headers before the frame of each section's first slide.
		// The container children are: #first-drop-site, frame0, frame1, ...
		// So slide index N corresponds to child index N+1.
		for (var s = 0; s < sections.length; s++) {
			var section = sections[s];
			var slideIndex = section.startIndex;

			if (slideIndex < 0 || slideIndex >= this._previewTiles.length)
				continue;

			var header = this._createSectionHeader(section, s);
			this._sectionHeaders.push(header);

			// Insert before the frame of this section's first slide
			var slideFrame = this._previewTiles[slideIndex].parentNode;
			slideFrame.parentNode.insertBefore(header, slideFrame);
		}

		this._applyAllSectionsCollapse();
		// The presentation headers go above the section headers just built.
		this._updatePresentationHeaders(true);
		// Removing a section can turn its slides back into ungrouped, visible
		// ones; fetch their thumbnails now that they show again.
		this._ensureVisiblePreviews();

		this._updateSelectedSection();

		if (this._addedSectionPart !== undefined) {
			this._scrollToPart(this._addedSectionPart, 'smooth');
			this._announceAddedSection(sections, this._addedSectionPart);
			this._addedSectionPart = undefined;
		}
	},

	_announceAddedSection: function (sections, part) {
		const textInput = this._map._textInput;
		if (!textInput || !textInput.hasAccessibilitySupport())
			return;
		const section = sections.find(function (candidate) {
			return candidate.startIndex === part;
		});
		if (!section)
			return;
		const values = { '%1': section.name, '%2': String(part + 1) };
		const message = _('Added section %1, starting at slide %2').replace(/%[12]/g,
			function (token) {
				return values[token];
			});
		textInput._announce(message);
	},

	_updateSelectedSection: function () {
		if (!this._sectionHeaders || this._sectionHeaders.length === 0)
			return;

		var sections = (app.impress && app.impress.sections) || [];
		var partList = (app.impress && app.impress.partList) || [];
		var fullySelected = new Set();
		for (var s = 0; s < sections.length; s++) {
			var start = sections[s].startIndex;
			var end = (s + 1 < sections.length)
				? sections[s + 1].startIndex - 1
				: this._previewTiles.length - 1;
			if (start < 0 || end < start)
				continue;

			var allSelected = true;
			for (var p = start; p <= end; p++) {
				if (!partList[p] || !partList[p].selected) {
					allSelected = false;
					break;
				}
			}
			if (allSelected)
				fullySelected.add(s);
		}

		for (var h = 0; h < this._sectionHeaders.length; h++) {
			var header = this._sectionHeaders[h];
			var nameSpan = header.querySelector('.slide-section-name');
			if (!nameSpan)
				continue;
			var headerSectionIndex = parseInt(header.getAttribute('data-section-index'), 10);
			if (fullySelected.has(headerSectionIndex))
				window.L.DomUtil.addClass(nameSpan, 'selected');
			else
				window.L.DomUtil.removeClass(nameSpan, 'selected');
		}
	},

	_createSectionHeader: function (section, sectionIndex) {
		var that = this;

		// The shared builder wires the collapse toggle and the click that
		// selects all slides in the section.
		var header = buildSlideSectionHeader(
			section.name, sectionIndex,
			this._collapsedSections.has(section.name), {
				onToggle: function () {
					that._toggleSectionCollapse(sectionIndex);
				},
				onSelect: function () {
					that._selectSection(sectionIndex);
				},
			});

		header._section = section;
		this._setHeaderLinkMark(header, section.id);

		const toggleBtn = header.querySelector('.slide-section-toggle');

		// The second press of a double-click on the header (but not on the toggle) opens
		// the rename dialog.
		if (this._map.isEditMode()) {
			window.L.DomEvent.on(header, 'mousedown', function (e) {
				if (e.detail !== 2 || e.button !== 0 || toggleBtn.contains(e.target))
					return;
				window.L.DomEvent.stopPropagation(e);
				window.L.DomEvent.preventDefault(e);

				if (app.map.isReadOnlyMode())
					return;

				that._renameSection(section, sectionIndex);
			}, this);
		}

		// The header is dragged to move the section, with its slides.
		if (this._map.isEditMode())
			this._addDnDHandlers(header);

		// Section context menu
		if (this._map.isEditMode()) {
			window.L.DomEvent.on(header, 'contextmenu', function(e) {
				window.L.DomEvent.stopPropagation(e);
				window.L.DomEvent.preventDefault(e);

				if (app.map.isReadOnlyMode())
					return;

				that._openSectionContextMenu(section, sectionIndex, e);
			}, this);
		}

		return header;
	},

	// Shows the link mark on the header of a section or a presentation that holds a copy of a
	// unit of another file, and describes the link in the tooltip of the mark.
	_setHeaderLinkMark: function (header, id) {
		const links = this._map.slideLinks;
		const link = links && id ? links.getLink(id) : null;
		let badge = header.querySelector('.slide-section-link');
		if (!link) {
			if (badge) badge.remove();
			return;
		}
		if (!badge) {
			badge = document.createElement('span');
			badge.className = 'slide-section-link';
			badge.setAttribute('role', 'img');
			header.querySelector('.slide-section-name').after(badge);
		}

		const state = this._setLinkMark(badge, id);
		const sourceName = links.getSourceName(link.source);
		const label = this._linkMarkLabel(link, state).replace('%1', () => sourceName);
		badge.setAttribute('aria-label', label);
		badge.title = label;
	},

	// Describes the link of a header by the unit it holds and the state of the link, with %1
	// standing for the source document. A section that names no section of the source holds
	// the slides the source keeps outside its sections.
	_linkMarkLabel: function (link, state) {
		if (link.unit === 'presentation') {
			if (state === 'broken')
				return _('Linked to the presentation %1 that is missing');
			if (state === 'outdated')
				return _('Linked to the presentation %1 that has changed');
			if (state === 'disconnected')
				return _('Linked to the presentation %1, disconnected');
			return _('Linked to the presentation %1');
		}
		if (!link.sourceId) {
			if (state === 'broken')
				return _(
					'Linked to the slides outside the sections of %1, which is missing');
			if (state === 'outdated')
				return _(
					'Linked to the slides outside the sections of %1, which has changed');
			if (state === 'disconnected')
				return _(
					'Linked to the slides outside the sections of %1, disconnected');
			return _('Linked to the slides outside the sections of %1');
		}
		if (state === 'broken')
			return _('Linked to a section of %1 that is missing');
		if (state === 'outdated')
			return _('Linked to a section of %1 that has changed');
		if (state === 'disconnected')
			return _('Linked to a section of %1, disconnected');
		return _('Linked to a section of %1');
	},

	_selectSection: function (sectionIndex) {
		var sections = app.impress && app.impress.sections;
		if (!sections || !sections[sectionIndex])
			return;

		var start = sections[sectionIndex].startIndex;
		var end = (sectionIndex + 1 < sections.length)
			? sections[sectionIndex + 1].startIndex - 1
			: this._previewTiles.length - 1;
		this._selectRange(start, end);
	},

	// Makes the slides from start to end the selection, with the slide at start the current
	// one.
	_selectRange: function (start, end) {
		if (start < 0 || end < start)
			return;

		var applyRange = () => {
			this._map.selectPart(start, 1, false);
			for (var id = start + 1; id <= end; ++id)
				this._map.selectPart(id, 1, false);
			this._selectedPartRange = [start, end];
		};

		this._map.deselectAll();

		if (this._map._docLayer._selectedPart === start) {
			applyRange();
			return;
		}

		// setPart(start) triggers SwitchPage in core, which posts itself
		// for async execution when a paint is in progress (common under
		// CI load). SwitchPage deselects every page before selecting the
		// new current one, so issuing the multi-select before it runs
		// loses slides start+1..end. Wait for the kit's setpart:
		// confirmation - it only fires after SwitchPage actually
		// completes - before extending the selection.
		var done = false;
		var onSetPart = function () {
			if (done) return;
			done = true;
			applyRange();
		};
		this._map.once('setpart', onSetPart);
		// Safety net in case setpart: never arrives.
		setTimeout(onSetPart, 2000);

		this._map.setPart(start);
	},

	_toggleSectionCollapse: function (sectionIndex) {
		var sections = app.impress.sections || [];
		var section = sections[sectionIndex];
		if (!section)
			return;

		if (this._collapsedSections.has(section.name))
			this._collapsedSections.delete(section.name);
		else
			this._collapsedSections.add(section.name);

		// Sections with the same name share their collapsed state, so all of them are redrawn.
		for (let i = 0; i < sections.length; i++) {
			if (sections[i].name === section.name)
				this._applySectionCollapse(i);
		}
		// Expanding may reveal thumbnails whose images were never fetched.
		this._ensureVisiblePreviews();
	},

	// Apply the collapsed class to one section's header and its slide frames.
	_applySectionCollapse: function (sectionIndex) {
		var section = app.impress.sections && app.impress.sections[sectionIndex];
		if (!section)
			return;

		var collapsed = this._collapsedSections.has(section.name);
		var end = section.startIndex + section.slideCount;

		var header = this._sectionHeaders[sectionIndex];
		if (header)
			this._setHeaderCollapsed(header, collapsed);

		for (var i = section.startIndex; i < end; i++) {
			var frame = this._previewTiles[i] && this._previewTiles[i].parentNode;
			if (frame)
				frame.classList.toggle('section-collapsed', collapsed);
		}
	},

	// Shows a section or presentation header as collapsed or expanded: the
	// chevron turns, and the toggle says which way it is.
	_setHeaderCollapsed: function (header, collapsed) {
		header.classList.toggle('collapsed', collapsed);
		const toggleButton = header.querySelector('.slide-section-toggle');
		if (toggleButton)
			toggleButton.setAttribute('aria-expanded', collapsed ? 'false' : 'true');
	},

	// Remove the collapsed marker from every slide frame. Section membership is
	// recomputed from the current section list, so a slide that dropped out of a
	// section, for example when a collapsed section was removed, must not keep
	// the hidden state of the section it used to belong to.
	_clearAllSectionCollapse: function () {
		for (let i = 0; i < this._previewTiles.length; i++) {
			const frame = this._previewTiles[i] && this._previewTiles[i].parentNode;
			if (frame)
				frame.classList.remove('section-collapsed');
		}
	},

	// Apply collapsed state to every section, starting from a clean slate so
	// only slides in a section that is currently collapsed stay hidden.
	_applyAllSectionsCollapse: function () {
		this._clearAllSectionCollapse();
		var sections = app.impress.sections || [];
		for (var s = 0; s < sections.length; s++)
			this._applySectionCollapse(s);
	},

	// Collapse every section.
	_collapseAllSections: function () {
		const sections = app.impress.sections || [];
		if (sections.length === 0)
			return;
		for (let i = 0; i < sections.length; i++)
			this._collapsedSections.add(sections[i].name);
		this._applyAllSectionsCollapse();
	},

	// Expand every section.
	_expandAllSections: function () {
		if (this._collapsedSections.size === 0)
			return;
		this._collapsedSections.clear();
		this._applyAllSectionsCollapse();
		// Expanding may reveal thumbnails whose images were never fetched.
		this._ensureVisiblePreviews();
	},

	// The index of every slide the sorter shows, by the part number of the slide.
	_partIndexes: function () {
		const indexes = new Map();
		for (let i = 0; i < this._previewTiles.length; i++) {
			if (this._previewTiles[i] && this._previewTiles[i]._part)
				indexes.set(this._previewTiles[i]._part, i);
		}
		return indexes;
	},

	// The indexes of the slides a presentation link spans, one run of consecutive slides in
	// slide order, or null while this view does not show them that way: the link list and
	// the slide list each reach the view on their own, so one can be ahead of the other.
	_presentationRun: function (link, partIndexes) {
		const run = [];
		for (const part of link.slides) {
			const index = partIndexes.get(part);
			if (index === undefined || (run.length > 0 && index !== run[run.length - 1] + 1))
				return null;
			run.push(index);
		}
		return run.length > 0 ? run : null;
	},

	// What the presentation headers are built from, as one string: each linked presentation
	// with its name and the slides of its run. Empty while the sorter shows no slides.
	_presentationsKey: function () {
		if (!this._previewInitialized || !this._map.slideLinks)
			return '';
		const links = this._map.slideLinks;
		return JSON.stringify(links.getPresentations().map(function (link) {
			return [link.id, links.getPresentationName(link.id), link.slides];
		}));
	},

	// Rebuilds the headers of the linked presentations from the link list and the slides: one
	// header above the first section of each presentation, or above the first slide of its run
	// while the sections are not known yet. The headers are left as they are while nothing they
	// are built from changed, unless the rebuild is asked for, as it is once the section
	// headers are built anew.
	_updatePresentationHeaders: function (rebuild) {
		const key = this._presentationsKey();
		if (!rebuild && key === this._presentationsShown)
			return;
		this._presentationsShown = key;

		// The panel holds the frames of its presentation, which go back under the header
		// before the header goes; the panel opens again on the header built anew.
		this._suspendLinkPanel();
		for (let h = 0; h < this._presentationHeaders.length; h++)
			window.L.DomUtil.remove(this._presentationHeaders[h]);
		this._presentationHeaders = [];
		this._clearAllPresentationCollapse();
		if (key === '') {
			this._updatePresentationsRow();
			this._resumeLinkPanel();
			return;
		}

		const partIndexes = this._partIndexes();
		const live = new Set();
		for (const link of this._map.slideLinks.getPresentations()) {
			const run = this._presentationRun(link, partIndexes);
			if (!run)
				continue;
			live.add(link.id);
			const header = this._createPresentationHeader(link, run);
			this._presentationHeaders.push(header);
			const first = this._previewTiles[run[0]].parentNode;
			const before = this._sectionHeaderAt(run[0]) || first;
			before.parentNode.insertBefore(header, before);
			this._applyPresentationCollapse(header, run);
		}
		// A presentation the document lists no longer is forgotten.
		this._expandedPresentations.forEach(function (id) {
			if (!live.has(id))
				this._expandedPresentations.delete(id);
		}, this);
		this._updatePresentationsRow();
		this._resumeLinkPanel();
		this._ensureVisiblePreviews();
	},

	_createPresentationHeader: function (link, run) {
		var that = this;
		const name = this._map.slideLinks.getPresentationName(link.id);

		// The shared builder wires the collapse toggle and the click that selects every
		// slide of the presentation.
		const header = buildSlideSectionHeader(
			name, -1,
			!this._expandedPresentations.has(link.id), {
				onToggle: function () {
					that._togglePresentationCollapse(link.id);
				},
				onSelect: function () {
					that._selectPresentation(link);
				},
			},
			_n('%n slide', '%n slides', run.length),
			{ toggleLabel: _('Toggle presentation %1').replace('%1', name) });
		header.classList.add('slide-presentation-header');
		// The header stands for no section of the document, so it carries no section index.
		header.removeAttribute('data-section-index');
		header._link = link;
		this._setHeaderLinkMark(header, link.id);

		if (this._map.isEditMode()) {
			window.L.DomEvent.on(header, 'contextmenu', function (e) {
				window.L.DomEvent.stopPropagation(e);
				window.L.DomEvent.preventDefault(e);

				if (app.map.isReadOnlyMode())
					return;

				that._openPresentationContextMenu(header, e);
			}, this);
		}

		return header;
	},

	// Selects every slide of a linked presentation, with its first slide the current one.
	_selectPresentation: function (link) {
		const run = this._presentationRun(link, this._partIndexes());
		if (run)
			this._selectRange(run[0], run[run.length - 1]);
	},

	// Expands a collapsed presentation in the sorter, so that its slides and the headers of its
	// sections show under its header, or collapses it to its tile. A presentation shown in the
	// panel is expanded already, and is collapsed by closing the panel.
	_setPresentationExpanded: function (id, expanded) {
		if (this._isLinkPanelOn(id)) {
			if (!expanded)
				this.closeLinkPanel();
			return;
		}
		if (expanded)
			this._expandedPresentations.add(id);
		else
			this._expandedPresentations.delete(id);

		this._applyAllPresentationsCollapse();
		// Expanding may reveal thumbnails whose images were never fetched.
		this._ensureVisiblePreviews();
	},

	_togglePresentationCollapse: function (id) {
		this._setPresentationExpanded(id, !this._isPresentationExpanded(id));
	},

	// Whether a linked presentation shows its slides and sections: expanded in place, or shown
	// in the panel.
	_isPresentationExpanded: function (id) {
		return this._expandedPresentations.has(id) || this._isLinkPanelOn(id);
	},

	// Expands every linked presentation the sorter shows in place. The one in the panel is
	// expanded there already.
	_expandAllPresentations: function () {
		for (let h = 0; h < this._presentationHeaders.length; h++) {
			const id = this._presentationHeaders[h]._link.id;
			if (!this._isLinkPanelOn(id))
				this._expandedPresentations.add(id);
		}
		this._applyAllPresentationsCollapse();
		// Expanding may reveal thumbnails whose images were never fetched.
		this._ensureVisiblePreviews();
	},

	// Collapses every linked presentation to its tile, the one in the panel by closing it.
	_collapseAllPresentations: function () {
		this.closeLinkPanel();
		this._expandedPresentations.clear();
		this._applyAllPresentationsCollapse();
		// The slides below the collapsed runs move up into view, and their thumbnails may
		// never have been fetched.
		this._ensureVisiblePreviews();
	},

	// Applies the collapsed state of every linked presentation, starting from a clean slate so
	// that only the frames and the section headers inside a presentation that is collapsed now
	// stay hidden.
	_applyAllPresentationsCollapse: function () {
		this._clearAllPresentationCollapse();
		const partIndexes = this._partIndexes();
		for (let h = 0; h < this._presentationHeaders.length; h++) {
			const header = this._presentationHeaders[h];
			const run = this._presentationRun(header._link, partIndexes);
			if (run)
				this._applyPresentationCollapse(header, run);
		}
		this._updatePresentationsRow();
	},

	// Whether the given slide frame is hidden in a collapsed section or presentation. The tile
	// of a collapsed presentation shows even while the section of its slide is collapsed.
	_isFrameHidden: function (frame) {
		return frame.classList.contains('presentation-collapsed') ||
			(frame.classList.contains('section-collapsed') &&
			 !frame.classList.contains('presentation-tile'));
	},

	// Applies the collapsed state of one presentation to its header, to the frames of its run
	// and to the headers of its sections. Collapsed, the first frame shows as the tile of the
	// presentation under its header, and the other frames and the section headers are hidden.
	// A presentation shown in the panel is expanded there, so its frames and section headers
	// carry no collapsed state.
	_applyPresentationCollapse: function (header, run) {
		const id = header._link.id;
		const collapsed = !this._isPresentationExpanded(id);
		this._setHeaderCollapsed(header, collapsed);

		for (let i = 0; i < run.length; i++) {
			const frame = this._previewTiles[run[i]].parentNode;
			frame.classList.toggle('presentation-tile', collapsed && i === 0);
			frame.classList.toggle('presentation-collapsed', collapsed && i > 0);
		}

		const first = run[0];
		const last = run[run.length - 1];
		for (let h = 0; h < this._sectionHeaders.length; h++) {
			const sectionHeader = this._sectionHeaders[h];
			const section = sectionHeader._section;
			if (!section || section.startIndex < first || section.startIndex > last)
				continue;
			sectionHeader.classList.add('in-presentation');
			sectionHeader.classList.toggle('presentation-collapsed', collapsed);
		}
	},

	// Shows the row above the grid with the actions on every linked presentation at once while
	// the sorter shows a presentation header, and enables each action while a presentation it
	// applies to is there: a collapsed one for Expand all, an expanded one for Collapse all.
	// The row is built when the first presentation shows and kept from then on. An action
	// disabled while it holds the focus hands the focus to the other action, which applies
	// then, so the keyboard stays in the row. The row reads the state of every presentation,
	// so it is brought up to date after each change to that state.
	_updatePresentationsRow: function () {
		const count = this._presentationHeaders.length;
		if (!this._presentationsRow) {
			if (count === 0)
				return;
			const row = buildSlidePresentationsRow({
				onExpandAll: this._expandAllPresentations.bind(this),
				onCollapseAll: this._collapseAllPresentations.bind(this),
			});
			this._presentationsRow = {
				row: row,
				expandAll: row.querySelector('.slide-presentations-expand-all'),
				collapseAll: row.querySelector('.slide-presentations-collapse-all'),
			};
			this._container.insertBefore(row, this._partsPreviewCont);
		}
		let expanded = 0;
		for (let h = 0; h < count; h++) {
			if (this._isPresentationExpanded(this._presentationHeaders[h]._link.id))
				expanded++;
		}
		const actions = this._presentationsRow;
		const focused = document.activeElement;
		actions.row.classList.toggle('hidden', count === 0);
		this._setRowActionEnabled(actions.expandAll, expanded < count);
		this._setRowActionEnabled(actions.collapseAll, expanded > 0);
		if (focused === actions.expandAll && actions.expandAll.disabled)
			actions.collapseAll.focus();
		else if (focused === actions.collapseAll && actions.collapseAll.disabled)
			actions.expandAll.focus();
	},

	// Enables or disables one action of the row. A disabled action carries aria-disabled as
	// well as the disabled property, so the styles and a screen reader read the same state.
	_setRowActionEnabled: function (button, enabled) {
		button.disabled = !enabled;
		button.setAttribute('aria-disabled', enabled ? 'false' : 'true');
	},

	// Takes the presentation state off every frame and every section header.
	_clearAllPresentationCollapse: function () {
		for (let i = 0; i < this._previewTiles.length; i++) {
			const frame = this._previewTiles[i] && this._previewTiles[i].parentNode;
			if (frame)
				frame.classList.remove('presentation-tile', 'presentation-collapsed');
		}
		for (let h = 0; h < this._sectionHeaders.length; h++) {
			this._sectionHeaders[h].classList.remove(
				'in-presentation', 'presentation-collapsed');
		}
	},

	// Shows the slide at the given index when a collapsed presentation hides it: the panel
	// opens on that presentation. The maximized grid has no panel, so there the presentation
	// expands in the grid. The first slide of a collapsed presentation shows as its tile
	// already.
	_revealPart: function (index) {
		const img = this._previewTiles[index];
		if (!img || !img._part)
			return;
		for (let h = 0; h < this._presentationHeaders.length; h++) {
			const header = this._presentationHeaders[h];
			const id = header._link.id;
			if (this._isPresentationExpanded(id) ||
			    header._link.slides.indexOf(img._part) <= 0)
				continue;
			if (!this._gridMode && window.mode.desktopView()) {
				this._openLinkPanel(header);
				continue;
			}
			const run = this._presentationRun(header._link, this._partIndexes());
			if (!run)
				continue;
			this._expandedPresentations.add(id);
			this._applyPresentationCollapse(header, run);
			this._ensureVisiblePreviews();
		}
		this._updatePresentationsRow();
	},

	// Whether the slide sorter shows in the navigation sidebar. The wrapper of the sorter has
	// an inline display of none while another tab of the sidebar shows.
	_isSorterShown: function () {
		const wrapper = this._container.closest('#presentation-controls-wrapper');
		return !wrapper || wrapper.style.display !== 'none';
	},

	// Whether the panel is open on the linked presentation of the given identifier.
	_isLinkPanelOn: function (id) {
		return !!this._linkPanel && this._linkPanel.id === id;
	},

	// The header of the linked presentation of the given identifier, or null while the sorter
	// shows none for it.
	_presentationHeaderOf: function (id) {
		for (let h = 0; h < this._presentationHeaders.length; h++) {
			if (this._presentationHeaders[h]._link.id === id)
				return this._presentationHeaders[h];
		}
		return null;
	},

	// The header of the linked presentation whose first slide the given preview shows, or
	// null for any other preview.
	_presentationHeaderStartingAt: function (img) {
		for (let h = 0; h < this._presentationHeaders.length; h++) {
			const link = this._presentationHeaders[h]._link;
			if (link.slides.length > 0 && link.slides[0] === img._part)
				return this._presentationHeaders[h];
		}
		return null;
	},

	// Opens the panel beside the sorter on the linked presentation of the given header. The
	// section headers and the slide frames of the presentation move from the sorter into the
	// deck of the panel, in their order, so that they keep their selection, their pictures
	// and their handlers; the header stays in the sorter, marked as open, and the tile of the
	// presentation stays under it as a picture of the first slide. A panel open on another
	// presentation closes first. The panel is a column of the navigation sidebar
	// beside everything the sidebar holds, as tall as the sidebar, while it is open; the
	// maximized grid and the tablet and phone layouts have no panel, and neither has another
	// tab of the sidebar, such as the navigator.
	_openLinkPanel: function (header) {
		if (this._gridMode || !window.mode.desktopView() || !this._isSorterShown())
			return;
		const link = header._link;
		if (this._isLinkPanelOn(link.id))
			return;
		const run = this._presentationRun(link, this._partIndexes());
		if (!run)
			return;
		this.closeLinkPanel();
		this._expandedPresentations.delete(link.id);

		const name = this._map.slideLinks.getPresentationName(link.id);
		const panel = buildSlideLinkPanel(name, this.closeLinkPanel.bind(this));
		const deck = panel.querySelector('.slide-link-panel-deck');
		deck.onscroll = this._onScroll.bind(this);
		for (let i = 0; i < run.length; i++) {
			const sectionHeader = this._sectionHeaderAt(run[i]);
			if (sectionHeader)
				deck.appendChild(sectionHeader);
			deck.appendChild(this._previewTiles[run[i]].parentNode);
		}

		const wrapper = this._container;
		const tileImg = this._previewTiles[run[0]];
		const tile = this._buildLinkPanelTile(tileImg);
		header.after(tile);
		this._linkPanel = {
			id: link.id,
			header: header,
			panel: panel,
			title: panel.querySelector('.slide-link-panel-title'),
			deck: deck,
			tile: tile,
			tileImg: tileImg,
		};
		this._setHeaderLinkMark(this._linkPanel.title, link.id);
		// The panel sits in the sidebar that holds the wrapper, after everything else in it.
		const sidebar = wrapper.closest('#navigation-sidebar') || wrapper;
		sidebar.appendChild(panel);
		wrapper.classList.add('slide-link-panel-open');
		header.classList.add('panel-open');
		this._applyPresentationCollapse(header, run);
		this._updatePresentationsRow();
		this._ensureVisiblePreviews();
	},

	// Closes the panel. Its section headers and slide frames go back into the sorter after
	// the header of the presentation, which shows the presentation as its collapsed tile
	// again. With quiet the focus stays where it is; otherwise a focus that was in the panel
	// moves to the current slide while that shows, else to the toggle of the header.
	closeLinkPanel: function (quiet) {
		const open = this._linkPanel;
		if (!open)
			return;
		this._linkPanel = null;

		const hadFocus = open.panel.contains(document.activeElement);
		const header = open.header;
		open.tile.remove();
		// The header leaves the sorter only after the panel closed, so the frames always
		// find it there. Should it be gone, the frames go to the end of the sorter rather
		// than away with the panel.
		let anchor = header.parentNode ? header : null;
		while (open.deck.firstChild) {
			const node = open.deck.firstChild;
			if (anchor)
				anchor.after(node);
			else
				this._partsPreviewCont.appendChild(node);
			anchor = node;
		}
		open.panel.remove();

		this._container.classList.remove('slide-link-panel-open');
		header.classList.remove('panel-open');
		if (header.parentNode) {
			const run = this._presentationRun(header._link, this._partIndexes());
			if (run)
				this._applyPresentationCollapse(header, run);
		}
		this._updatePresentationsRow();

		if (quiet || !hadFocus)
			return;
		const current = this._previewTiles[this._map._docLayer._selectedPart];
		const frame = current ? current.parentNode : null;
		if (frame && !this._isFrameHidden(frame)) {
			this.focusCurrentSlide();
			return;
		}
		const toggle = header.querySelector('.slide-section-toggle');
		if (toggle)
			toggle.focus();
	},

	// The tile of a presentation that the panel shows: the picture of its first slide with the
	// number and the link mark of that slide, under the header in the sorter. The frame of the
	// slide itself is in the deck, so a click on the tile clicks the picture there, which
	// selects the slide. The tile is no slide of the sorter, so it takes no drag and no focus,
	// and its picture follows the picture of the slide.
	_buildLinkPanelTile: function (img) {
		const frame = img.parentNode;
		const tile = window.L.DomUtil.create('div', 'preview-frame link-panel-tile');
		tile.setAttribute('aria-hidden', 'true');
		window.L.DomUtil.create('span', 'preview-helper', tile);
		const number = window.L.DomUtil.create('span', 'preview-slide-number', tile);
		const sourceNumber = frame.querySelector('.preview-slide-number');
		number.textContent = sourceNumber ? sourceNumber.textContent : '';
		const picture = window.L.DomUtil.create('img', 'preview-img', tile);
		picture.draggable = false;
		picture.src = img.src;
		if (img._linkBadge)
			tile.appendChild(img._linkBadge.cloneNode(true));
		window.L.DomEvent.on(picture, 'click', function (e) {
			window.L.DomEvent.stop(e);
			img.dispatchEvent(new MouseEvent('click', {
				bubbles: true,
				cancelable: true,
				ctrlKey: e.ctrlKey,
				shiftKey: e.shiftKey,
				altKey: e.altKey,
				metaKey: e.metaKey,
			}));
		}, this);
		return tile;
	},

	// Closes the panel for the length of a change to the frames or the headers it holds,
	// keeping the presentation it is open on, the element that holds the focus in it and the
	// scroll position of its deck.
	_suspendLinkPanel: function () {
		if (this._linkPanel && !this._linkPanelSuspended) {
			const panel = this._linkPanel.panel;
			this._linkPanelSuspended = {
				id: this._linkPanel.id,
				focused: panel.contains(document.activeElement) ? document.activeElement : null,
				scrollTop: this._linkPanel.deck.scrollTop,
			};
		}
		this.closeLinkPanel(true);
	},

	// Opens the panel again on the presentation it was closed on for a change, while the
	// sorter still shows that presentation under a header, scrolls its deck back to where it
	// was and puts the focus back where it was in the panel.
	_resumeLinkPanel: function () {
		const suspended = this._linkPanelSuspended;
		if (!suspended)
			return;
		this._linkPanelSuspended = null;
		const header = this._presentationHeaderOf(suspended.id);
		if (header)
			this._openLinkPanel(header);
		// The deck of the panel opened again is a new element, scrolled to the top.
		if (this._isLinkPanelOn(suspended.id) && suspended.scrollTop > 0) {
			const deck = this._linkPanel.deck;
			app.layoutingService.appendLayoutingTask(() => {
				if (this._linkPanel && this._linkPanel.deck === deck)
					deck.scrollTop = suspended.scrollTop;
			});
		}
		if (!suspended.focused)
			return;
		if (this._isLinkPanelOn(suspended.id) && suspended.focused.isConnected)
			suspended.focused.focus();
		else
			this.focusCurrentSlide();
	},

	// The container that scrolls the given preview: the deck of the panel while the frame of
	// the preview is in it, else the sorter.
	_scrollContainerOf: function (img) {
		const deck = this._linkPanel ? this._linkPanel.deck : null;
		return deck && img.parentNode && img.parentNode.parentNode === deck ?
			deck : this._partsPreviewCont;
	},

	_openSectionContextMenu: function (section, sectionIndex, e) {
		var that = this;
		var sections = app.impress.sections || [];

		const hasCollapsed = this._collapsedSections.size > 0;
		// The collapsed state is kept by name, and several sections can have the same name.
		const hasExpanded = sections.some(
			(other) => !this._collapsedSections.has(other.name));

		var entries = [{
			id: 'renameSection',
			type: 'comboboxentry',
			text: _('Rename Section'),
			img: 'renameslidesection',
			pos: 0,
		}];
		entries.push({
			id: 'duplicateSection',
			type: 'comboboxentry',
			text: _('Duplicate Section'),
			img: 'DuplicatePage',
			pos: 0,
		});
		entries.push({
			id: 'removeSection',
			type: 'comboboxentry',
			text: _('Remove Section'),
			img: 'removeslidesection',
			pos: 0,
		});
		if (sections.length > 1) {
			entries.push({
				id: 'removeSectionAndSlides',
				type: 'comboboxentry',
				text: _('Remove Section & Slides'),
				img: 'removesectionandslides',
				pos: 0,
			});
		}
		if (sectionIndex > 0) {
			entries.push({
				id: 'moveSectionUp',
				type: 'comboboxentry',
				text: _('Move Section Up'),
				img: 'arrowup',
				pos: 0,
			});
		}
		if (sectionIndex < sections.length - 1) {
			entries.push({
				id: 'moveSectionDown',
				type: 'comboboxentry',
				text: _('Move Section Down'),
				img: 'arrowdown',
				pos: 0,
			});
		}
		const links = this._map.slideLinks;
		if (links && section.id && links.getLink(section.id)) {
			if (links.isUpdatable(section.id)) {
				entries.push({
					id: 'updateSection',
					type: 'comboboxentry',
					text: _('Update Section'),
					img: 'updateall',
					pos: 0,
				});
			}
			entries.push({
				id: 'unlinkSection',
				type: 'comboboxentry',
				text: _('Unlink Section'),
				img: 'removehyperlink',
				pos: 0,
			});
			entries.push({
				id: 'unlinkSectionAndSlides',
				type: 'comboboxentry',
				text: _('Unlink Section & Slides'),
				img: 'removehyperlink',
				pos: 0,
			});
		}
		if (sections.length > 1 && hasExpanded) {
			entries.push({
				id: 'collapseAllSections',
				type: 'comboboxentry',
				text: _('Collapse All Sections'),
				pos: 0,
			});
		}
		if (sections.length > 1 && hasCollapsed) {
			entries.push({
				id: 'expandAllSections',
				type: 'comboboxentry',
				text: _('Expand All Sections'),
				pos: 0,
			});
		}

		var menuPosEl = this._menuPosElAt(e);

		var callback = function (objectType, eventType, object, data, entry) {
			if (eventType !== 'selected')
				return false;
			switch (entry.id) {
			case 'renameSection':
				that._renameSection(section, sectionIndex);
				break;
			case 'duplicateSection': {
				// Another user can change the sections while the menu is open, so the
				// section is looked up again by its id. Not every section has an id.
				const index = section.id
					? (app.impress.sections || []).findIndex(
						(other) => other.id === section.id)
					: sectionIndex;
				if (index >= 0) {
					app.socket.sendMessage('uno .uno:DuplicateSlideSection ' + JSON.stringify({
						SectionIndex: { type: 'long', value: index },
					}));
				}
				break;
			}
			case 'moveSectionUp':
				that._map.setPart(section.startIndex);
				that._map.selectPart(section.startIndex, 1, false);
				app.socket.sendMessage('uno .uno:MoveSlideSectionUp');
				break;
			case 'moveSectionDown':
				that._map.setPart(section.startIndex);
				that._map.selectPart(section.startIndex, 1, false);
				app.socket.sendMessage('uno .uno:MoveSlideSectionDown');
				break;
			case 'removeSection':
				that._selectOnlyPart(section.startIndex);
				app.socket.sendMessage('uno .uno:RemoveSlideSection');
				break;
			case 'removeSectionAndSlides': {
				var n = section.slideCount;
				var msg = _n(
					'Delete section "%1" and its %n slide?',
					'Delete section "%1" and its %n slides?',
					n
				).replace('%1', section.name);
				app.map.uiManager.showInfoModal(
					'remove-section-slides-modal',
					_('Delete'),
					msg,
					'',
					_('OK'),
					function () {
						that._map.setPart(section.startIndex);
						that._map.selectPart(section.startIndex, 1, false);
						app.socket.sendMessage('uno .uno:RemoveSlideSectionAndSlides');
					},
					true,
					'remove-section-slides-modal-response',
				);
				break;
			}
			case 'updateSection':
				LinkUpdate.update(that._map, { kind: 'slides', id: section.id });
				break;
			case 'unlinkSection':
				that._map.slideLinks.breakLink(section.id, false);
				break;
			case 'unlinkSectionAndSlides':
				that._map.slideLinks.breakLink(section.id, true);
				break;
			case 'collapseAllSections':
				that._collapseAllSections();
				break;
			case 'expandAllSections':
				that._expandAllSections();
				break;
			}
			JSDialog.CloseAllDropdowns();
			return true;
		};

		JSDialog.OpenDropdown(
			'slide-section-menu',
			menuPosEl,
			entries,
			callback,
			'',
			false,
			false,
			true,
		);
	},

	// The menu of a presentation header: the presentation opens in the panel beside the sorter
	// or the panel closes, or in the maximized grid, which has no panel, the presentation
	// expands in place or collapses to its tile; the presentation is brought up to date from
	// its file while the file can be read, and its link taken off, on its own or with every
	// link under it.
	_openPresentationContextMenu: function (header, e) {
		var that = this;
		const link = header._link;
		const links = this._map.slideLinks;

		var entries = [];
		if (this._isLinkPanelOn(link.id)) {
			entries.push({
				id: 'closePanel',
				type: 'comboboxentry',
				text: _('Close Panel'),
				pos: 0,
			});
		} else if (this._gridMode) {
			const expanded = this._isPresentationExpanded(link.id);
			entries.push({
				id: expanded ? 'collapsePresentation' : 'expandPresentation',
				type: 'comboboxentry',
				text: expanded ?
					_('Collapse Presentation') : _('Expand Presentation'),
				pos: 0,
			});
		} else if (window.mode.desktopView()) {
			entries.push({
				id: 'openInPanel',
				type: 'comboboxentry',
				text: _('Open in Panel'),
				pos: 0,
			});
		}
		if (links.isUpdatable(link.id)) {
			entries.push({
				id: 'updatePresentation',
				type: 'comboboxentry',
				text: _('Update Presentation'),
				img: 'updateall',
				pos: 0,
			});
		}
		entries.push({
			id: 'unlinkPresentation',
			type: 'comboboxentry',
			text: _('Unlink Presentation'),
			img: 'removehyperlink',
			pos: 0,
		});
		entries.push({
			id: 'unlinkPresentationAndContents',
			type: 'comboboxentry',
			text: _('Unlink Presentation & Contents'),
			img: 'removehyperlink',
			pos: 0,
		});

		var menuPosEl = this._menuPosElAt(e);

		var callback = function (objectType, eventType, object, data, entry) {
			if (eventType !== 'selected')
				return false;
			switch (entry.id) {
			case 'openInPanel':
				that._openLinkPanel(header);
				break;
			case 'closePanel':
				that.closeLinkPanel();
				break;
			case 'expandPresentation':
				that._setPresentationExpanded(link.id, true);
				break;
			case 'collapsePresentation':
				that._setPresentationExpanded(link.id, false);
				break;
			case 'updatePresentation':
				LinkUpdate.update(that._map, { kind: 'slides', id: link.id });
				break;
			case 'unlinkPresentation':
				that._map.slideLinks.breakLink(link.id, false);
				break;
			case 'unlinkPresentationAndContents':
				that._map.slideLinks.breakLink(link.id, true);
				break;
			}
			JSDialog.CloseAllDropdowns();
			return true;
		};

		JSDialog.OpenDropdown(
			'slide-presentation-menu',
			menuPosEl,
			entries,
			callback,
			'',
			false,
			false,
			true,
		);
	},

	_renameSection: function (section, sectionIndex) {
		var currentName = section.name;

		app.map.uiManager.showInputModal(
			'rename-section',
			_('Rename Section'),
			_('Enter new section name:'),
			currentName,
			_('OK'),
			function (newName) {
				if (newName && newName !== currentName) {
					var command = {
						'SectionIndex': {
							'type': 'long',
							'value': sectionIndex
						},
						'Name': {
							'type': 'string',
							'value': newName
						}
					};
					app.socket.sendMessage('uno .uno:RenameSlideSection ' + JSON.stringify(command));
				}
			}
		);
	},

	_scrollToPart: function(part, behavior = 'auto') {
		if (behavior === 'smooth' && window.matchMedia &&
		    window.matchMedia('(prefers-reduced-motion: reduce)').matches)
			behavior = 'auto';

		var partNo = part !== undefined ? part : this._map.getCurrentPartNumber();
		// Use the preview tile's parent frame directly instead of child index
		var node = this._previewTiles[partNo] ? this._previewTiles[partNo].parentNode : null;
		if (!node)
			return;

		if (this._scrollTask !== null)
			app.layoutingService.cancelLayoutingTask(this._scrollTask);
		// 'nearest' leaves a fully visible slide in place and scrolls a partly visible or hidden
		// one by the least amount that shows it whole.
		this._scrollTask = app.layoutingService.appendLayoutingTask(() => {
			this._scrollTask = null;
			node.scrollIntoView({block: 'nearest', inline: 'nearest', behavior: behavior});
		});
	},

	// The position of the slide whose frame or preview the given element is, counting the drop
	// site at the start of the sorter as position 0 and the first slide as 1, or -1 for any
	// other element. The slide is read off the preview list, so a frame finds its slide in the
	// panel of a linked presentation as well as in the sorter.
	_findClickedPart: function (element) {
		if (element && element.id === 'first-drop-site')
			return 0;
		for (var i = 0; i < this._previewTiles.length; i++) {
			var img = this._previewTiles[i];
			if (img && (img === element || img.parentNode === element))
				return i + 1;
		}
		return -1;
	},

	// This is used with fileBasedView.
	_scrollViewToPartPosition: function (partNumber, fromBottom) {
		if (this._map._docLayer && this._map._docLayer._isZooming)
			return;

		if (partNumber < 0) partNumber = 0;
		if (partNumber >= this._map._docLayer._parts) partNumber = this._map._docLayer._parts - 1;

		var viewHeight = app.sectionContainer.getViewSize()[1];
		var currentScrollX = app.activeDocument.activeLayout.viewedRectangle.pX1;

		var layout = app.activeDocument.activeLayout;
		var scrollTop;
		var partHeightPixels;
		if (layout.viewRectangles && layout.viewRectangles[partNumber]) {
			scrollTop = layout.viewRectangles[partNumber].pY1;
			partHeightPixels = layout.viewRectangles[partNumber].pHeight + Math.round(this._map._docLayer._spaceBetweenParts * app.twipsToPixels);
		} else {
			partHeightPixels = Math.round((this._map._docLayer._partHeightTwips + this._map._docLayer._spaceBetweenParts) * app.twipsToPixels);
			scrollTop = partHeightPixels * partNumber;
		}

		if (viewHeight > partHeightPixels && partNumber > 0)
			scrollTop -= Math.round((viewHeight - partHeightPixels) * 0.5);

		// scroll to the bottom of the selected part/page instead of its top px
		if (fromBottom)
			scrollTop += partHeightPixels - viewHeight;

		app.activeDocument.activeLayout.scrollTo(currentScrollX, scrollTop);
	},

	_scrollViewByDirection: function(buttonType) {
		if (this._map._docLayer && this._map._docLayer._isZooming)
			return;
		var viewHeight = Math.floor(app.sectionContainer.getViewSize()[1]);
		var viewHeightScaled = Math.round(Math.floor(viewHeight) / app.dpiScale);
		var scrollBySize = Math.floor(viewHeightScaled * 0.75);
		var currentScrollX = app.activeDocument.activeLayout.viewedRectangle.cX1;

		app.sectionContainer.getSectionWithName(app.CSections.Scroll.name).onScrollBy({x: currentScrollX, y: buttonType === 'prev' ? -scrollBySize : scrollBySize});
	},

	// Paste a slide. Always read from the system clipboard and force-upload
	// to the local Kit (skipping the same-tab pTransferClip shortcut),
	// so that a copy from another tab/document wins over any stale local copy.
	// nPos: insertion position for the frame context menu (may be undefined for img context menu).
	_pasteSlide: async function(nPos) {
		if (this._pastePending)
			return;
		this._pastePending = true;
		try {
			if (nPos !== undefined)
				this._map.setPart(Math.max(0, nPos - 1));

			const clip = this._map._clip;

			// Read the system clipboard so a copy from another tab/document wins
			// over a stale local copy. _readClipboardItems handles the CODA/mobile
			// app native bridges (where navigator.clipboard.read() is unavailable
			// or would pop up the WebView's system "Paste" confirmation).
			const canReadClipboard = window.L.Browser.clipboardApiAvailable
				|| window.detect(window.features.engineClipboardProvider);
			if (canReadClipboard) {
				let html = '';
				try {
					const items = await clip._readClipboardItems();
					let foundItem = null;
					for (const item of (items || [])) {
						if (item.types.includes('text/html')) {
							foundItem = item;
							break;
						}
					}

					if (foundItem) {
						const blob = await foundItem.getType('text/html');
						html = await blob.text();
					}
				} catch (e) {
					html = '';
				}
				if (html) {
					// preferInternal=false skips the pTransferClip shortcut,
					// so the most recent system-clipboard content wins.
					clip.dataTransferToDocument(null, false, html, false);
					return;
				}
			}

			// No usable HTML on the clipboard (or the native app reported an
			// internal copy): let the paste event / native clipboard bridge
			// drive things.
			clip.filterExecCopyPaste('.uno:Paste');
		} finally {
			this._pastePending = false;
		}
	},

	_isSelected: function (e) {
		var part = this._findClickedPart(e.target.parentNode);
		var partId = parseInt(part) - 1; // The first part is just a drop-site for reordering.
		if (partId < 0)
			return false;
		else
			return app.impress.isSlideSelected(partId);
	},

	_setPart: function (e) {
		const editingComment = cool.Comment.isAnyEdit();
		if (editingComment) {
			const commentSection = app.sectionContainer.getSectionWithName(app.CSections.CommentList.name);
			if (commentSection) {
				commentSection.navigateAndFocusComment(editingComment);
			}
			return;
		}

		var part = this._findClickedPart(e.target.parentNode);
		if (part !== -1) {
			var partId = parseInt(part) - 1; // The first part is just a drop-site for reordering.

			if (app.file.fileBasedView) {
				this._map.setPart(partId);
				this._scrollViewToPartPosition(partId);
				return;
			}

			if (e.ctrlKey) {
				this._map.selectPart(partId, 2, false); // Toggle selection on ctrl+click.
			} else if (e.altKey) {
				window.app.console.log('alt');
			} else if (e.shiftKey) {
				this._selectPartRange(this._map._docLayer._selectedPart, partId);
			} else {
				this._selectOnlyPart(partId);
			}
		}
	},

	// Make the given slide the current one and the only selected one. The
	// server switches to the slide before it gets the deselections, so the
	// status that answers each deselection already names this slide as the
	// current one, and the view stays on it.
	_selectOnlyPart: function (partId) {
		this._map.setPart(partId);
		this._map.deselectAll();
		this._map.selectPart(partId, 1, false);
	},

	_selectPartRange: function (start, end, scrollToEnd = true) {
		if (start === undefined || start === null)
			start = this._map._docLayer._selectedPart;

		var maxIndex = this._previewTiles.length - 1;
		start = Math.max(0, Math.min(start, maxIndex));
		end = Math.max(0, Math.min(end, maxIndex));

		if (start !== this._map._docLayer._selectedPart) {
			this._map.setPart(start);
			// setPart deleselcts every slide in the engine so we need to
			// mirror this in online.
			for (const part of app.impress.partList)
				part.selected = 0;
		}

		// Only the slides whose selection changes are sent to the server, so moving the end of
		// the range by one slide sends one message. The slides of the range are selected
		// before the others are deselected, so a slide stays selected all through.
		const first = Math.min(start, end);
		const last = Math.max(start, end);
		const partList = app.impress.partList;
		let changed = false;
		for (let id = first; id <= last; ++id) {
			if (!partList[id].selected) {
				this._map.selectPart(id, 1, false, false);
				changed = true;
			}
		}
		for (let id = 0; id < partList.length; ++id) {
			if ((id < first || id > last) && partList[id].selected) {
				this._map.selectPart(id, 0, false, false);
				changed = true;
			}
		}
		if (changed)
			this._map.fire('updateparts', {});

		this._selectedPartRange = [start, end];
		if (scrollToEnd)
			this._scrollToPart(end);
	},

	// Selects every part. The current part stays the current one, so the view does not jump.
	_selectAllParts: function () {
		if (app.file.fileBasedView)
			return;

		this._selectedPartRange = undefined;
		for (let id = 0; id < app.impress.partList.length; ++id)
			this._map.selectPart(id, 1, false, false);
		this._map.fire('updateparts', {});
	},

	_modifySelectedPartRange: function (direction) {
		var start, end;
		if (this._selectedPartRange) {
			start = this._selectedPartRange[0];
			end = this._selectedPartRange[1];
		} else {
			start = end = this._map._docLayer._selectedPart;
		}

		if (direction === "UP")
			this._selectPartRange(start, end - 1);
		if (direction === "DOWN")
			this._selectPartRange(start, end + 1);
	},

	_updatePart: function (e) {
		if ((e.docType === 'presentation' || e.docType === 'drawing') && e.part >= 0) {
			this._map.getPreview(e.part, e.part, this.options.maxWidth, this.options.maxHeight,
					     {autoUpdate: this.options.autoUpdate,
					      fetchThumbnail: this.options.fetchThumbnail});
		}
	},

	_syncPreviews: function () {
		var it = 0;

		// The preview images that exist now, keyed by part number. A part
		// number stays the same for the slide's whole lifetime, so an image
		// fetched for a part number is still right for that slide wherever
		// the update puts it.
		const previewByPart = {};
		for (it = 0; it < this._previewTiles.length; it++) {
			if (this._previewTiles[it]._part) {
				previewByPart[this._previewTiles[it]._part] = {
					src: this._previewTiles[it].src,
					fetched: this._previewTiles[it].fetched,
					placeholderName: this._previewTiles[it].placeholderName,
					requestTime: this._previewTiles[it].requestTime
				};
			}
		}

		if (app.impress.partList.length !== this._previewTiles.length) {
			if (Math.abs(app.impress.partList.length - this._previewTiles.length) === 1) {
				if (app.impress.partList.length > this._previewTiles.length) {
					for (it = 0; it < app.impress.partList.length; it++) {
						if (it === this._previewTiles.length) {
							this._insertPreview({selectedPart: it - 1, part: app.impress.partList[it].part});
							break;
						}
						if (this._previewTiles[it]._part !== app.impress.partList[it].part) {
							// new slide is at it; _insertPreview adds at selectedPart + 1
							this._insertPreview({selectedPart: it - 1, part: app.impress.partList[it].part});
							break;
						}
					}
				}
				else {
					for (it = 0; it < this._previewTiles.length; it++) {
						if (it === app.impress.partList.length ||
						    this._previewTiles[it]._part !== app.impress.partList[it].part) {
							this._deletePreview({selectedPart: it});
							break;
						}
					}
				}
			}
			else {
				// A batch insert or delete changed the count by more than
				// one in a single update. Bring the preview list to the
				// new length with placeholder tiles that carry no part
				// number; the matching loop below hands every index its
				// part number and the image that already carries it, so
				// only genuinely new slides are left with the placeholder.
				while (this._previewTiles.length < app.impress.partList.length) {
					this._insertPreview({selectedPart: this._previewTiles.length - 1});
				}

				while (this._previewTiles.length > app.impress.partList.length) {
					this._deletePreview({selectedPart: this._previewTiles.length - 1});
				}
			}
		}

		// The counts match here, but a part number can sit at a new index:
		// the slides were reordered, an index holds a new slide, or the
		// batch path above left placeholders at the tail. The preview image
		// that already carries a part number can move to the slide's new
		// index and show up there immediately; a part number no image
		// carries yet is a new slide and shows the placeholder.
		let partsMoved = false;
		for (it = 0; it < app.impress.partList.length; it++) {
			const newPart = app.impress.partList[it].part;
			if (this._previewTiles[it]._part !== newPart) {
				partsMoved = true;
				this._previewTiles[it]._part = newPart;
				const knownPreview = newPart ? previewByPart[newPart] : undefined;
				if (knownPreview) {
					this._previewTiles[it].src = knownPreview.src;
					this._previewTiles[it].fetched = knownPreview.fetched;
					this._previewTiles[it].placeholderName = knownPreview.placeholderName;
					this._previewTiles[it].requestTime = knownPreview.requestTime;
				} else {
					this._setPlaceholder(this._previewTiles[it], 'previewSmile');
					this._previewTiles[it].fetched = false;
					this._previewTiles[it].requestTime = undefined;
				}
			}
		}
		// The panel of a linked presentation holds the frames of the slides of the
		// presentation. A slide now at another index shows in the frame at that index, so
		// the panel takes the frames of its slides anew.
		if (partsMoved && this._linkPanel) {
			this._suspendLinkPanel();
			this._resumeLinkPanel();
		}
		// A tile left with a placeholder - a new slide, or a moved
		// preview that was never fetched - stays unfetched until it is
		// in view; fetch the ones that are in view now. The ones out of
		// view are fetched as scrolling reaches them.
		this._ensureVisiblePreviews();
	},

	_resize: function () {
		if (this._height == window.innerHeight &&
		    this._width == window.innerWidth)
			return;

		if (this._previewInitialized) {
			clearTimeout(this._resizeTimer);
			this._resizeTimer = setTimeout(window.L.bind(this._onScroll, this), 50);
		}

		this._height = window.innerHeight;
		this._width = window.innerWidth;
	},

	// Switch the slide list between the narrow vertical strip and a wide
	// grid. The grid shows bigger thumbnails, so the previews are re-fetched
	// at a larger size to stay crisp.
	setGridMode: function (enabled) {
		enabled = !!enabled;
		if (this._gridMode === enabled)
			return;
		this._gridMode = enabled;
		// The grid shows a linked presentation in place, so it has no panel.
		if (enabled)
			this.closeLinkPanel();

		var wrapper = window.L.DomUtil.get('presentation-controls-wrapper');
		if (wrapper) {
			if (enabled)
				window.L.DomUtil.addClass(wrapper, 'parts-preview-grid');
			else
				window.L.DomUtil.removeClass(wrapper, 'parts-preview-grid');
		}

		const size = previewSize(enabled);
		this.options.maxWidth = size.width;
		this.options.maxHeight = size.height;

		if (this._previewInitialized)
			this._invalidateParts();
	},

	// A preview tile keeps the time its last request went out, in milliseconds since the page was
	// loaded.
	_beforeRequestPreview: function (e) {
		if (e.part !== undefined && e.part >= 0 && e.part < this._previewTiles.length) {
			this._previewTiles[e.part].requestTime = performance.now();
			if (this._previewTiles[e.part].placeholderName === 'previewSmile')
				this._setPlaceholder(this._previewTiles[e.part], 'previewImg');
		}
	},

	// No pixels come for a preview of a page that is gone, so the request is answered.
	_onPreviewGone: function () {
		if (this._map.isPresentationOrDrawing())
			this._map._previewRequestAnswered();
	},

	_updatePreview: function (e) {
		if (this._map.isPresentationOrDrawing()) {
			this._map._previewRequestAnswered();
			if (!this._previewInitialized)
				return;
			if (e.part === undefined)
				return;
			// A thumbnail is asked for with the index of its slide as the identifier. An
			// identifier from SlideLinkCompare.firstPictureId up names a picture of another size.
			if (parseInt(e.id) >= SlideLinkCompare.firstPictureId)
				return;
			// The response names the part it rendered, so the image lands on
			// that slide wherever it now sits, even if the parts were
			// renumbered while the request was under way. A slide deleted in
			// the meantime has no preview left, so its image is dropped.
			const tile = this._previewTiles.find(function (candidate) {
				return candidate._part === e.part;
			});
			if (tile) {
				tile.placeholderName = null;
				tile.src = e.tile.src;
				tile.fetched = true;
				if (this._linkPanel && this._linkPanel.tileImg === tile)
					this._linkPanel.tile.querySelector('.preview-img').src = tile.src;
				window.app.console.debug('PREVIEW: part fetched : ' + parseInt(e.id));
				this._sendTabThumbnail();
			}
		}
	},

	// Give the desktop app the image of the current slide, for the hover card on the document tab.
	_sendTabThumbnail: function () {
		if (
			!(window.ThisIsTheQtApp || window.ThisIsTheWindowsApp || window.ThisIsTheMacOSApp) ||
			app.file.fileBasedView
		)
			return;
		const tile = this._previewTiles[this._map._docLayer._selectedPart];
		if (!tile || !tile.fetched || tile.src === this._lastTabThumbnail)
			return;
		this._lastTabThumbnail = tile.src;
		window.postMobileMessage('TABTHUMBNAIL ' + tile.src);
	},

	_insertPreview: function (e) {
		if (this._map.isPresentationOrDrawing()) {
			// The frames are about to change; a drag in progress cannot
			// keep its collapsed frames and gap bookkeeping.
			this._finishDrag(false);
			// The new frame goes in next to the frame of the selected slide, which sits in
			// the sorter while the panel of a linked presentation is closed.
			this._suspendLinkPanel();
			var newIndex = e.selectedPart + 1;
			var newPreview = this._createPreview(newIndex, (e.part === undefined ? null : e.part));

			// insert newPreview to newIndex position
			this._previewTiles.splice(newIndex, 0, newPreview);
			// Update labels and aria-posinset/aria-setsize on every preview so
			// existing slides also reflect the new total count.
			this._updatePreviewPositionLabelsFrom(0);

			var newFrame = newPreview.parentNode;
			if (e.selectedPart >= 0) {
				// after selectedPart's frame (null sibling appends at the end)
				var selectedFrame = this._previewTiles[e.selectedPart].parentNode;
				selectedFrame.parentNode.insertBefore(newFrame, selectedFrame.nextSibling);
			} else {
				// no preceding slide: before the old first tile, now at index 1
				var followingFrame = this._previewTiles[1] ? this._previewTiles[1].parentNode : null;
				newFrame.parentNode.insertBefore(newFrame, followingFrame);
			}

			this._resumeLinkPanel();
			this._ensureVisiblePreviews(); // Load previews
		}
	},

	_deletePreview: function (e) {
		if (this._map.isPresentationOrDrawing()) {
			// The frames are about to change; a drag in progress cannot
			// keep its collapsed frames and gap bookkeeping.
			this._finishDrag(false);
			// The panel of a linked presentation follows the frames that are left.
			this._suspendLinkPanel();
			var selectedFrame = this._previewTiles[e.selectedPart].parentNode;
			window.L.DomUtil.remove(selectedFrame);

			this._previewTiles.splice(e.selectedPart, 1);
			// Update labels and aria-posinset/aria-setsize on every remaining
			// preview so existing slides also reflect the new total count.
			this._updatePreviewPositionLabelsFrom(0);
			this._resumeLinkPanel();
			if (this._map._deletePageFromPreview || this.partsFocused)
				this.focusCurrentSlide(); // came from focus + Delete key -> keep focus in preview
			else
				this._map.focus();

			this._map._deletePageFromPreview = false;
		}
	},

	// Fetches the preview of every slide in view that has none yet. A slide is in view when
	// its preview overlaps the container that scrolls it: the deck of the panel for a slide
	// of the linked presentation shown there, the sorter for every other slide. Each
	// container is measured once per pass. A slide whose request went out less than two seconds
	// ago waits for that answer. After two seconds it is asked for again, because the server
	// may not answer every request.
	_ensureVisiblePreviews: function () {
		if (this._previewTimer) clearTimeout(this._previewTimer);
		this._previewTimer = setTimeout(window.L.bind(function () {
			const sorterRect = this._partsPreviewCont.getBoundingClientRect();
			const deck = this._linkPanel ? this._linkPanel.deck : null;
			const deckRect = deck ? deck.getBoundingClientRect() : null;
			const now = performance.now();
			for (var i = 0; i < this._previewTiles.length; ++i) {
				var img = this._previewTiles[i];
				if (!img || img.fetched)
					continue;
				if (img.requestTime !== undefined && now - img.requestTime < 2000)
					continue;
				const inDeck = this._scrollContainerOf(img) === deck;
				if (this._isPreviewVisible(i, inDeck ? deckRect : sorterRect)) {
					this._map.getPreview(i, i, this.options.maxWidth, this.options.maxHeight,
							     {autoUpdate: this.options.autoUpdate,
							      fetchThumbnail: this.options.fetchThumbnail});
				}
			}
		}, this), 0);
	},

	_onScroll: function () {
		this._ensureVisiblePreviews();
	},

	// The vector content the previews were drawn from may be behind the
	// document, so every preview is fetched again.
	_onVectorContentStale: function () {
		this._refetchPreviews();
	},

	// Every preview counts as not fetched, so the ones in view are asked for
	// now and the rest once scrolling reaches them. Each keeps its image until
	// the new one arrives.
	_refetchPreviews: function () {
		this._markPreviewsUnfetched();
		this._ensureVisiblePreviews();
	},

	_markPreviewsUnfetched: function () {
		if (!this._previewTiles)
			return;
		for (let part = 0; part < this._previewTiles.length; ++part)
			this._markPreviewUnfetched(part);
	},

	// The preview of the slide at the given index counts as not fetched, and no request for it
	// is waited for. It keeps its image until the new one arrives.
	_markPreviewUnfetched: function (part) {
		if (this._previewTiles && this._previewTiles[part]) {
			this._previewTiles[part].fetched = false;
			this._previewTiles[part].requestTime = undefined;
		}
	},

	// A hidden slide pane has an empty box, and its previews are marked as not fetched without a
	// request. They are fetched at the new ratio by the next scroll, resize or slide change that
	// loads the visible previews.
	_onDevicePixelRatioChange: function () {
		const sorterRect = document.getElementById('slide-sorter').getBoundingClientRect();
		if (sorterRect.width > 0 && sorterRect.height > 0)
			this._refetchPreviews();
		else
			this._markPreviewsUnfetched();
	},

	// Whether the preview of the given slide overlaps the container that scrolls it: the deck
	// of the panel for a slide of the linked presentation shown there, the sorter for every
	// other slide. The rectangle of that container is measured here unless one is given.
	_isPreviewVisible: function(part, viewRect) {
		var el = this._previewTiles[part];
		if (!el)
			return false;

		var elemRect = el.getBoundingClientRect();
		if (!viewRect)
			viewRect = this._scrollContainerOf(el).getBoundingClientRect();

		return (elemRect.left <= viewRect.right &&
			viewRect.left <= elemRect.right &&
			elemRect.top <= viewRect.bottom &&
			viewRect.top <= elemRect.bottom)
	},

	_isMasterView: function () {
		return this._map._docLayer.isMasterView();
	},

	_isOverviewPart: function (part) {
		return app.impress.hasOverviewPage && part === 0;
	},

	_addDnDHandlers: function (elem) {
		if (app.file.fileBasedView) // No drag & drop for pdf files and the like.
			return;

		if (elem) {
			elem.setAttribute('draggable', true);
			elem.addEventListener('dragstart', this._handleDragStart, false);
			elem.addEventListener('dragend', this._handleDragEnd, false);
			elem.partsPreview = this;
		}
	},

	// The insertion point moves with the pointer rather than being tied to
	// the frame under it, so the drag position and the drop are handled on
	// the whole sorter.
	_addContainerDnDHandlers: function () {
		if (app.file.fileBasedView || this._containerDnDHandlersAdded)
			return;

		this._partsPreviewCont.addEventListener('dragover', this._handleContainerDragOver.bind(this), false);
		this._partsPreviewCont.addEventListener('dragleave', this._handleContainerDragLeave.bind(this), false);
		this._partsPreviewCont.addEventListener('drop', this._handleContainerDrop.bind(this), false);
		this._containerDnDHandlersAdded = true;
	},

	_addDnDTouchHandlers: function (e) {
		$(e.target).bind('touchmove', this._handleTouchMove.bind(this));
		$(e.target).bind('touchcancel', this._handleTouchCancel.bind(this));
		$(e.target).bind('touchend', this._handleTouchEnd.bind(this));

		// To avoid having to add a new message to move an arbitrary part, let's select the
		// slide that is being dragged.
		var part = this._findClickedPart(e.target.parentNode);
		if (part !== null) {
			var partId = parseInt(part) - 1; // The first part is just a drop-site for reordering.
			this._map.setPart(partId);
			this._map.selectPart(partId, 1, false); // And select.
		}
		this.draggedSlide = window.L.DomUtil.create('img', '', document.body);
		this.draggedSlide.setAttribute('src', e.target.currentSrc);
		$(this.draggedSlide).css('position', 'absolute');
		$(this.draggedSlide).css('height', e.target.height);
		$(this.draggedSlide).css('width', e.target.width);
		$(this.draggedSlide).css('left', e.center.x - (e.target.width/2));
		$(this.draggedSlide).css('top', e.center.y - e.target.height);
		$(this.draggedSlide).css('z-index', '10');
		$(this.draggedSlide).css('opacity', '75%');
		$(this.draggedSlide).css('pointer-events', 'none');
		$('.preview-img').css('pointer-events', 'none');

		this.currentNode = null;
		this.previousNode = null;
	},

	_removeDnDTouchHandlers: function (e) {
		$(e.target).unbind('touchmove');
		$(e.target).unbind('touchcancel');
		$(e.target).unbind('touchend');
		$('.preview-img').css('pointer-events', '');
	},

	_handleTouchMove: function (e) {
		if (e.preventDefault) {
			e.preventDefault();
		}

		this.currentNode = document.elementFromPoint(e.originalEvent.touches[0].clientX, e.originalEvent.touches[0].clientY);

		if (this.currentNode !== this.previousNode && this.previousNode !== null) {
			$('.preview-frame').removeClass('preview-img-dropsite');
		}

		if (this.currentNode.draggable || this.currentNode.id === 'first-drop-site') {
			this.currentNode.classList.add('preview-img-dropsite');
		}

		this.previousNode = this.currentNode;

		$(this.draggedSlide).css('left', e.originalEvent.touches[0].clientX - (e.target.width/2));
		$(this.draggedSlide).css('top', e.originalEvent.touches[0].clientY - e.target.height);
		return false;
	},

	_handleTouchCancel: function(e) {
		$('.preview-frame').removeClass('preview-img-dropsite');
		$(this.draggedSlide).remove();
		this._removeDnDTouchHandlers(e);
	},

	_handleTouchEnd: function (e) {
		if (e.stopPropagation) {
			e.stopPropagation();
		}
		if (this.currentNode) {
			var part = this._findClickedPart(this.currentNode);
			if (part !== null) {
				var partId = parseInt(part) - 1; // First frame is a drop-site for reordering.
				if (partId < 0)
					partId = -1; // First item is -1.
				app.socket.sendMessage('moveselectedclientparts position=' + partId);
			}
		}
		$('.preview-frame').removeClass('preview-img-dropsite');
		$(this.draggedSlide).remove();
		this._removeDnDTouchHandlers(e);
		return false;
	},

	_handleDragStart: function (e) {
		const partsPreview = this.partsPreview;
		// In master view the previews are the masters, which keep their order:
		// the server moves slides only.
		if (!partsPreview._map.isEditMode() || partsPreview._isMasterView()) {
			e.preventDefault();
			return;
		}
		if (this.classList.contains('slide-section-header')) {
			partsPreview._handleSectionDragStart(e, this);
			return;
		}
		// To avoid having to add a new message to move an arbitrary part, let's select the
		// slide that is being dragged.
		const targetNode = (e.target.id.startsWith('preview') ? e.target : e.target.parentNode);
		const part = partsPreview._findClickedPart(targetNode);
		const partId = parseInt(part) - 1; // The first part is just a drop-site for reordering.
		// The overview slide stays the first slide.
		if (part === -1 || partId < 0 || partsPreview._isOverviewPart(partId)) {
			e.preventDefault();
			return;
		}
		const alreadySelected = app.impress.isSlideSelected(partId);
		if (partsPreview._map._docLayer && !alreadySelected)
		{
			// Same selection change as a plain click on the slide: the
			// previous selection is dropped on the client and the server
			// alike, so both agree on which slides the move applies to.
			partsPreview._selectOnlyPart(partId);
		}
		// By default we move when dragging, but can
		// support duplication with ctrl in the future.
		e.dataTransfer.effectAllowed = 'move';
		// The drag carries only the custom type. A drag that starts on the
		// preview picture is a native image drag, which the browser preloads
		// with the picture's URL as text and HTML; clearing that keeps a drop
		// on a text input or another application from pasting the preview
		// data there.
		e.dataTransfer.clearData();
		e.dataTransfer.setData('application/x-cool-slide', String(partId));

		partsPreview._beginDrag(partId, alreadySelected);

		// The drag ghost is the grabbed slide's picture at its on-screen
		// size with the standard preview border, held at the grab point;
		// the other dragged slides stack behind it and a badge counts them.
		const img = partsPreview._previewTiles[partId];
		if (img && e.dataTransfer.setDragImage) {
			const rect = img.getBoundingClientRect();
			const draggedParts = partsPreview._dragState.draggedParts;
			const sources = [partId]
				.concat(draggedParts.filter(function (part) { return part !== partId; }))
				.map(function (part) { return partsPreview._previewTiles[part].src; });
			const ghost = buildSlideDragGhost(sources, rect.width, rect.height,
				draggedParts.length);
			document.body.appendChild(ghost);
			e.dataTransfer.setDragImage(ghost, e.clientX - rect.left, e.clientY - rect.top);
			// The snapshot is taken when the dragstart handler returns;
			// the ghost element itself is no longer needed after that.
			setTimeout(function () { ghost.remove(); }, 0);
		}
	},

	_handleSectionDragStart: function (e, header) {
		const sections = (app.impress && app.impress.sections) || [];
		const sectionIndex = parseInt(header.getAttribute('data-section-index'), 10);
		const section = sections[sectionIndex];
		// The sections of a linked presentation keep the order of their source, and with a
		// single section there is no other place to move it to.
		if (!section || sections.length < 2 || header.classList.contains('in-presentation')) {
			e.preventDefault();
			return;
		}

		const end = sectionIndex + 1 < sections.length ?
			sections[sectionIndex + 1].startIndex : this._previewTiles.length;
		const draggedParts = [];
		for (let i = section.startIndex; i < end; i++) {
			// The overview slide stays the first slide.
			if (!this._isOverviewPart(i))
				draggedParts.push(i);
		}
		// A section of the overview slide alone has no slide that can move.
		if (!draggedParts.length) {
			e.preventDefault();
			return;
		}

		e.dataTransfer.effectAllowed = 'move';
		e.dataTransfer.clearData();
		e.dataTransfer.setData('application/x-cool-slide-section', String(sectionIndex));

		this._beginDragOf(draggedParts, { index: sectionIndex, header: header });
	},

	// Collect the slides taking part in the drag and start the drag
	// visuals: the dragged frames close smoothly, so the remaining slides
	// move in to take their place.
	_beginDrag: function (partId, includeSelection) {
		const draggedParts = [];
		if (includeSelection) {
			for (let i = 0; i < this._previewTiles.length; i++) {
				if (this._isOverviewPart(i))
					continue;
				if (i === partId || app.impress.isSlideSelected(i))
					draggedParts.push(i);
			}
		} else {
			draggedParts.push(partId);
		}
		this._beginDragOf(draggedParts, null);
	},

	// Start the drag visuals for the given slides. In a section drag, section names the
	// index of the dragged section and its header, which leaves the sorter with the slides
	// for the time of the drag.
	_beginDragOf: function (draggedParts, section) {
		// A drag that the browser ended without a dragend event gives its slides back first.
		this._finishDrag(false);

		// In the horizontal sorter layout the frames close and the gap
		// opens along the x axis.
		const sizeProperty = this._direction === 'x' ? 'width' : 'height';
		const frames = [];
		const sizes = [];
		for (let i = 0; i < draggedParts.length; i++) {
			const frame = this._previewTiles[draggedParts[i]].parentNode;
			frames.push(frame);
			sizes.push(frame.getBoundingClientRect()[sizeProperty]);
		}
		// The dragged slides travel as one stack, so the gap takes the
		// size of a single slide, whatever the number of slides dragged.
		// A selected slide in a collapsed section is hidden and measures
		// as zero, so the gap takes the first size that is not zero.
		// A collapsed section shows no slide at all, so its gap takes the size of its header.
		const gapSize = sizes.find((size) => size > 0) ||
			(section ? section.header.getBoundingClientRect()[sizeProperty] : 0);

		this._dragState = {
			draggedParts: draggedParts,
			section: section,
			sectionNewIndex: null,
			frames: frames,
			sizes: sizes,
			sizeProperty: sizeProperty,
			stackSpaceProperty: this._direction === 'x' ? 'paddingInlineEnd' : 'paddingBottom',
			grid: this._gridMode,
			gapSize: gapSize,
			gapFrame: null,
			gapSide: null,
			gapPlaceholder: null,
			insertIndex: null,
			intoSection: null,
			pointer: null,
			autoScrollId: null
		};
		this._watchForDragEndWithoutEvent(this._dragState);

		this._partsPreviewCont.classList.add('dragging-slide');

		// The browser takes its snapshot for the drag ghost when the
		// dragstart handler returns, so the collapse runs afterwards and
		// the ghost shows the frame at full size.
		const state = this._dragState;
		setTimeout(() => {
			if (this._dragState !== state)
				return;
			if (section)
				section.header.style.display = 'none';
			// A grid frame keeps occupying its cell at zero size, so in the
			// grid the dragged frames leave the flow entirely and the
			// remaining slides slide into the freed cells.
			if (state.grid) {
				this._animateGridChange(function () {
					for (let i = 0; i < frames.length; i++)
						frames[i].style.display = 'none';
				});
				this._schedulePreviewRefresh();
				return;
			}
			for (let i = 0; i < frames.length; i++) {
				frames[i].style.boxSizing = 'border-box';
				frames[i].style[sizeProperty] = sizes[i] + 'px';
				frames[i].style.overflow = 'hidden';
			}
			// Give the frames their measured size first, so the change
			// animates from the real value.
			window.L.DomUtil.forceLayoutFlush(this._partsPreviewCont);
			for (let i = 0; i < frames.length; i++) {
				frames[i].style[sizeProperty] = '0px';
				frames[i].style.padding = '0px';
				frames[i].style.opacity = '0';
			}
			// The gap holds one slide of the stack. The space of the others
			// moves to the end of the sorter, so the sorter keeps its length
			// and its scroll position while the drag goes on.
			const stackSpace = Math.max(0, sizes.reduce((sum, size) => sum + size, 0) - gapSize);
			this._partsPreviewCont.style[state.stackSpaceProperty] = stackSpace + 'px';
			// Closing the dragged frames pulls slides from below the view
			// into it; load their previews once the frames have closed.
			this._schedulePreviewRefresh();
		}, 0);
	},

	// Load the previews that a layout change brought into view, once the
	// size and margin transitions have settled. Debounced, and fetching
	// stays limited to slides that are visible and have no preview yet.
	_schedulePreviewRefresh: function () {
		clearTimeout(this._layoutPreviewTimer);
		this._layoutPreviewTimer = setTimeout(() => {
			this._layoutPreviewTimer = null;
			this._ensureVisiblePreviews();
		}, 200);
	},

	_handleContainerDragOver: function (e) {
		// A drag from the slide import pane brings slides in from another
		// file. It starts outside the sorter, so it opens its own drag
		// state on the first move rather than in a dragstart handler.
		const importDrag = isSlideImportDrag(e);
		let state = this._dragState;
		if (importDrag && (!state || !state.external)) {
			if (!this._map.isEditMode()) {
				e.preventDefault();
				if (e.dataTransfer)
					e.dataTransfer.dropEffect = 'none';
				return;
			}
			state = this._beginImportDrag();
		}

		// A drag that did not start on a slide (a file from the desktop,
		// for example) has no drop target here; refusing it keeps the
		// browser from opening the file in place of the editor.
		if (!state) {
			e.preventDefault();
			if (e.dataTransfer)
				e.dataTransfer.dropEffect = 'none';
			return;
		}

		e.preventDefault();
		if (e.dataTransfer)
			e.dataTransfer.dropEffect = importDrag ? 'copy' : 'move';

		// dragover keeps firing while the pointer rests; the gap only
		// needs recomputing when the pointer moved.
		if (state.pointer && state.pointer.x === e.clientX && state.pointer.y === e.clientY)
			return;

		state.pointer = { x: e.clientX, y: e.clientY };
		this._updateDropGap();
		this._ensureAutoScroll();
	},

	// Start the drag visuals for an import drag. Nothing leaves the sorter,
	// so there are no frames to collapse; the state's only job is to open a
	// slide-sized insertion gap that follows the pointer, the same way a
	// reorder drag does. The gap takes the size of the first preview frame.
	_beginImportDrag: function () {
		// A drag that the browser ended without a dragend event gives its slides back first.
		this._finishDrag(false);

		const sizeProperty = this._direction === 'x' ? 'width' : 'height';
		let gapSize = 0;
		// Size the gap from the first preview still on show; a frame in a
		// collapsed section is hidden and would measure as zero.
		for (var i = 0; i < this._previewTiles.length; i++) {
			var size = this._previewTiles[i].parentNode.getBoundingClientRect()[sizeProperty];
			if (size > 0) {
				gapSize = size;
				break;
			}
		}
		this._dragState = {
			external: true,
			draggedParts: [],
			frames: [],
			sizes: [],
			sizeProperty: sizeProperty,
			grid: this._gridMode,
			gapSize: gapSize,
			gapFrame: null,
			gapSide: null,
			gapPlaceholder: null,
			insertIndex: null,
			intoSection: null,
			pointer: null,
			autoScrollId: null
		};
		this._watchForDragEndWithoutEvent(this._dragState);
		this._partsPreviewCont.classList.add('dragging-slide');
		return this._dragState;
	},

	// Some browsers end a drag without a dragend event, for example when the drop is refused
	// or the drag fails to start. A pointer event that shows the drag is over then ends the
	// drag state as a cancelled drag, and the slides come back. A pointer press or release
	// means the drag is over. A move with no button held means it too, once the drag events
	// have stopped: while the drag goes on, the dragged element gets a drag event on every
	// pointer motion. A browser can send one such move as the drag begins, before the first
	// drag event, and that move leaves the drag open.
	_watchForDragEndWithoutEvent: function (state) {
		let lastDragEventTime = null;
		const onDragEvent = (e) => {
			lastDragEventTime = e.timeStamp;
		};
		const onPointerEvent = (e) => {
			if (e.type === 'pointermove' && (e.buttons !== 0 || lastDragEventTime === null ||
			    e.timeStamp - lastDragEventTime < 250))
				return;
			if (this._dragState === state)
				this._finishDrag(true);
		};
		const types = ['pointerdown', 'pointerup', 'pointermove'];
		window.addEventListener('drag', onDragEvent, true);
		types.forEach((type) => window.addEventListener(type, onPointerEvent, true));
		state.stopWatchingForDragEnd = () => {
			window.removeEventListener('drag', onDragEvent, true);
			types.forEach((type) => window.removeEventListener(type, onPointerEvent, true));
		};
	},

	_handleContainerDragLeave: function (e) {
		const state = this._dragState;
		if (!state)
			return;
		// Moving between children of the sorter also fires dragleave, on
		// some browsers with a null relatedTarget; the gap only closes
		// when the pointer really left the sorter area.
		if (e.relatedTarget && this._partsPreviewCont.contains(e.relatedTarget))
			return;
		const rect = this._partsPreviewCont.getBoundingClientRect();
		if (e.clientX >= rect.left && e.clientX < rect.right &&
		    e.clientY >= rect.top && e.clientY < rect.bottom)
			return;
		// An import drag ends on a thumbnail in another pane, so no dragend
		// reaches the sorter to clear its visuals; leaving the sorter ends
		// them here.
		if (state.external) {
			this._finishDrag(false);
			return;
		}
		this._closeDropGap(state);
		state.insertIndex = null;
		state.pointer = null;
	},

	_handleContainerDrop: function (e) {
		const state = this._dragState;
		if (!state) {
			e.preventDefault();
			return;
		}
		e.preventDefault();
		e.stopPropagation();

		const insertIndex = state.insertIndex;

		// An import drag hands the slides to the import session to insert
		// from the other file; the current slides are not reordered and
		// the inserted previews arrive with the server's status update.
		if (state.external) {
			if (insertIndex !== null && this._map.isEditMode()) {
				app.events.fire('slideimport:dropinsert', {
					pos: insertIndex - 1,
					slides: readSlideImportDrag(e),
				});
			}
			this._finishDrag(false);
			return;
		}

		if (insertIndex === null) {
			this._finishDrag(true);
			return;
		}

		if (state.section) {
			this._dropSection(state);
			return;
		}

		// Insert after the slide preceding the gap; -1 inserts before the
		// first slide. On a section boundary intoSection names the section
		// whose first slides the dropped slides become; without it they
		// land above the section, outside it.
		let message = 'moveselectedclientparts position=' + (insertIndex - 1);
		if (state.intoSection !== null)
			message += ' intoSection=' + state.intoSection;
		app.socket.sendMessage(message);

		this._applyDropLocally(insertIndex, state.draggedParts,
			state.intoSection !== null);
		this._finishDrag(false, true);
	},

	// Ends a section drag on the place its gap shows: the section takes its new place among
	// the sections on the server, and the header and the previews move there at once.
	_dropSection: function (state) {
		const header = state.section.header;
		if (state.sectionNewIndex === state.section.index) {
			this._finishDrag(true);
			return;
		}

		const command = {
			'SectionIndex': {
				'type': 'long',
				'value': state.section.index
			},
			'NewIndex': {
				'type': 'long',
				'value': state.sectionNewIndex
			}
		};
		app.socket.sendMessage('uno .uno:MoveSlideSection ' + JSON.stringify(command));

		this._applyDropLocally(state.insertIndex, state.draggedParts, false);
		// The header goes above its slides, which stay hidden while the section is
		// collapsed.
		const collapsed = header.classList.contains('collapsed');
		for (let i = 0; i < state.frames.length; i++)
			state.frames[i].classList.toggle('section-collapsed', collapsed);
		if (state.frames.length)
			this._partsPreviewCont.insertBefore(header, state.frames[0]);
		this._finishDrag(false, true);
	},

	// Slide the sorter's children from where they are into the places a
	// layout change gives them. The grid re-places whole cells in one
	// step, so each moved child briefly keeps its old position as a
	// transform and then slides from there into its new cell. mutate()
	// applies the layout change.
	_animateGridChange: function (mutate) {
		if (window.matchMedia &&
		    window.matchMedia('(prefers-reduced-motion: reduce)').matches) {
			mutate();
			return;
		}

		const container = this._partsPreviewCont;
		const children = Array.prototype.slice.call(container.children);
		const before = new Map();
		for (let i = 0; i < children.length; i++) {
			const el = children[i];
			// A change arriving mid-slide starts from the spot the child
			// has reached: the rect includes the running transform, which
			// then resets so the new layout measures clean.
			before.set(el, el.getBoundingClientRect());
			if (el._gridSlideTimer) {
				clearTimeout(el._gridSlideTimer);
				el._gridSlideTimer = null;
			}
			el.style.transition = '';
			el.style.transform = '';
		}

		mutate();

		const moved = [];
		for (let i = 0; i < container.children.length; i++) {
			const el = container.children[i];
			const from = before.get(el);
			if (!from || (!from.width && !from.height))
				continue;
			const to = el.getBoundingClientRect();
			if (!to.width && !to.height)
				continue;
			const deltaX = from.left - to.left;
			const deltaY = from.top - to.top;
			if (!deltaX && !deltaY)
				continue;
			el.style.transition = 'none';
			el.style.transform =
				'translate(' + deltaX + 'px, ' + deltaY + 'px)';
			moved.push(el);
		}
		if (!moved.length)
			return;

		// With the old positions frozen in as transforms, releasing them
		// after a reflow slides each child into its new cell.
		window.L.DomUtil.forceLayoutFlush(container);
		const slideMs = window.L.DomUtil.getDurationMs('--duration-fast') + 50;
		for (let i = 0; i < moved.length; i++) {
			const el = moved[i];
			el.style.transition = 'transform var(--duration-fast) var(--ease-out)';
			el.style.transform = '';
			el._gridSlideTimer = setTimeout(() => {
				el.style.transition = '';
				el._gridSlideTimer = null;
			}, slideMs);
		}
	},

	// Close the insertion gap; in the grid the surrounding slides move
	// back into the freed cells.
	_closeDropGap: function (state) {
		if (!state.gapFrame)
			return;
		if (state.grid)
			this._animateGridChange(() => this._removeDropGap(state));
		else
			this._removeDropGap(state);
	},

	// The header of the presentation whose first section the given section
	// header is, or null for any other section header.
	_presentationHeaderBefore: function (sectionHeader) {
		const previous = sectionHeader.previousElementSibling;
		return previous && previous.classList.contains('slide-presentation-header') ?
			previous : null;
	},

	// The header of the section whose first slide sits at the given slide
	// index, or null when no section starts there.
	_sectionHeaderAt: function (slideIndex) {
		const sections = (app.impress && app.impress.sections) || [];
		for (let h = 0; h < this._sectionHeaders.length; h++) {
			const header = this._sectionHeaders[h];
			const s = parseInt(header.getAttribute('data-section-index'), 10);
			if (sections[s] && sections[s].startIndex === slideIndex)
				return header;
		}
		return null;
	},

	// Choose the insertion point from the pointer position and open a
	// slide-sized gap there. The gap is a margin on the frame the dragged
	// slides would be inserted before (or after the last frame, when the
	// pointer is past it), and it moves along with the pointer.
	_updateDropGap: function () {
		const state = this._dragState;
		if (!state || !state.pointer)
			return;

		if (state.section) {
			this._updateSectionDropGap(state);
			return;
		}

		const horizontal = this._direction === 'x';

		let insertIndex = this._previewTiles.length;
		let gapFrame = null;
		let gapSide = 'before';
		let lastFrame = null;
		for (let i = 0; i < this._previewTiles.length; i++) {
			if (state.draggedParts.indexOf(i) !== -1)
				continue;
			const frame = this._previewTiles[i].parentNode;
			// A frame hidden in a collapsed section or presentation measures as
			// nothing, and a frame in the panel of a linked presentation is no
			// spot of the sorter.
			if (frame.parentNode !== this._partsPreviewCont || this._isFrameHidden(frame))
				continue;
			// Nothing goes before the overview slide: the gap can open after
			// its frame, but never before it.
			if (this._isOverviewPart(i)) {
				lastFrame = frame;
				continue;
			}
			if (this._isPointerBefore(state, frame)) {
				insertIndex = i;
				gapFrame = frame;
				break;
			}
			lastFrame = frame;
		}
		if (!gapFrame && lastFrame) {
			gapFrame = lastFrame;
			gapSide = 'after';
		}

		// The same insertion index means two spots when a section starts
		// there: the last spot outside the section, above its header, and
		// the spot of the section's first slide, below it. The side of the
		// header's middle the pointer is on picks between them: above it
		// the slides land outside the section and the gap opens above the
		// header; below it they become the section's first slides and the
		// gap opens between the header and the slide.
		// An import drag has one outcome at the boundary: the inserted
		// slides become the section's first slides, so its gap keeps to
		// the spot below the header.
		let intoSection = null;
		const sectionHeader =
			(!state.external && gapFrame && gapSide === 'before') ?
				this._sectionHeaderAt(insertIndex) : null;
		// The header of the first section of a collapsed presentation is
		// hidden, and the header of the presentation stands above the slide
		// in its place.
		const boundaryHeader =
			sectionHeader && sectionHeader.classList.contains('presentation-collapsed') ?
				this._presentationHeaderBefore(sectionHeader) : sectionHeader;
		if (boundaryHeader) {
			const rect = boundaryHeader.getBoundingClientRect();
			// A grid header spans its own full row, so the grid boundary
			// reads vertically even though the slides flow in rows.
			const useX = horizontal && !state.grid;
			const middle = useX ?
				rect.left + rect.width / 2 : rect.top + rect.height / 2;
			const pointer = useX ? state.pointer.x : state.pointer.y;
			if (pointer < middle) {
				// Above the first section of a presentation the slides land
				// before the presentation, so the gap opens above its header.
				gapFrame = this._presentationHeaderBefore(sectionHeader) || sectionHeader;
			} else {
				intoSection = parseInt(
					sectionHeader.getAttribute('data-section-index'), 10);
			}
		}

		state.insertIndex = insertIndex;
		state.intoSection = intoSection;
		this._setDropGap(state, gapFrame, gapSide);
	},

	// Whether the drag pointer comes before the given frame or header of the sorter.
	_isPointerBefore: function (state, element) {
		const rect = element.getBoundingClientRect();
		if (state.grid) {
			// The grid flows in reading order: the pointer comes before
			// a frame when it is above the frame's row, or in the same
			// row on the near side of the frame's middle.
			const rtl = document.documentElement.dir === 'rtl';
			const middleX = rect.left + rect.width / 2;
			const beforeInRow = rtl ?
				state.pointer.x > middleX : state.pointer.x < middleX;
			return state.pointer.y < rect.top ||
				(state.pointer.y < rect.bottom && beforeInRow);
		}
		if (this._direction === 'x')
			return state.pointer.x < rect.left + rect.width / 2;
		return state.pointer.y < rect.top + rect.height / 2;
	},

	// Choose the place of a dragged section from the pointer position and open the gap
	// there. A section lands above the header of another section, the first one the pointer
	// comes before, or after the last slide.
	_updateSectionDropGap: function (state) {
		const sections = (app.impress && app.impress.sections) || [];
		const dragged = state.section.index;
		for (let h = 0; h < this._sectionHeaders.length; h++) {
			const header = this._sectionHeaders[h];
			const index = parseInt(header.getAttribute('data-section-index'), 10);
			if (index === dragged || !sections[index])
				continue;
			// The place above the first section of a linked presentation is above the
			// header of the presentation. Its other sections offer no place, because the
			// presentation keeps its sections together.
			const presentationHeader = this._presentationHeaderBefore(header);
			if (header.classList.contains('in-presentation') && !presentationHeader)
				continue;
			// Nothing goes above a first section that holds the overview slide alone.
			if (index === 0 && this._isOverviewPart(sections[0].startIndex) &&
			    sections[1].startIndex === 1)
				continue;
			const boundary = presentationHeader || header;
			if (!this._isPointerBefore(state, boundary))
				continue;
			state.insertIndex = sections[index].startIndex;
			// Taking the dragged section out moves the sections after it one place up.
			state.sectionNewIndex = index < dragged ? index : index - 1;
			this._setDropGap(state, boundary, 'before');
			return;
		}

		let lastFrame = null;
		for (let i = this._previewTiles.length - 1; i >= 0 && !lastFrame; i--) {
			const frame = this._previewTiles[i].parentNode;
			if (state.draggedParts.indexOf(i) === -1 &&
			    frame.parentNode === this._partsPreviewCont && !this._isFrameHidden(frame))
				lastFrame = frame;
		}
		state.insertIndex = this._previewTiles.length;
		state.sectionNewIndex = sections.length - 1;
		this._setDropGap(state, lastFrame, 'after');
	},

	// Open the insertion gap on the given side of the given frame or header, and close the
	// gap that was open elsewhere.
	_setDropGap: function (state, gapFrame, gapSide) {
		if (gapFrame === state.gapFrame && gapSide === state.gapSide)
			return;

		const applyGap = () => {
			this._removeDropGap(state);
			state.gapFrame = gapFrame;
			state.gapSide = gapSide;
			if (!gapFrame)
				return;
			if (state.grid) {
				// A margin on a grid item stays inside its own cell and
				// moves no neighbour, so the grid gap is an empty cell
				// inserted into the flow where the slides would land.
				const cell = document.createElement('div');
				cell.className = 'drop-gap-cell';
				cell.style.height = state.gapSize + 'px';
				this._partsPreviewCont.insertBefore(cell,
					gapSide === 'before' ? gapFrame : gapFrame.nextSibling);
				state.gapPlaceholder = cell;
			} else {
				gapFrame.style[this._gapMarginProperty(gapSide)] = state.gapSize + 'px';
			}
		};
		// A gap move re-places the slides around it in one step; the
		// animation slides them from their old cells into the new ones.
		if (state.grid)
			this._animateGridChange(applyGap);
		else
			applyGap();

		// A gap move shifts the slides around it; load the previews of the
		// ones it brought into view.
		this._schedulePreviewRefresh();
	},

	_gapMarginProperty: function (side) {
		if (this._direction === 'x')
			return side === 'before' ? 'marginLeft' : 'marginRight';
		return side === 'before' ? 'marginTop' : 'marginBottom';
	},

	_removeDropGap: function (state) {
		if (!state || !state.gapFrame)
			return;
		if (state.gapPlaceholder) {
			state.gapPlaceholder.remove();
			state.gapPlaceholder = null;
		} else {
			state.gapFrame.style[this._gapMarginProperty(state.gapSide)] = '';
		}
		state.gapFrame = null;
		state.gapSide = null;
	},

	// Scroll the sorter when the pointer is near one of its edges during a
	// drag, so slides outside the visible area can be reached. Runs as an
	// animation frame loop; the speed grows the closer the pointer is to
	// the edge, and the loop ends when the pointer moves away from it.
	_autoScrollStep: function () {
		const state = this._dragState;
		if (!state)
			return;
		state.autoScrollId = null;
		if (!state.pointer)
			return;

		const horizontal = this._direction === 'x';
		const rect = this._partsPreviewCont.getBoundingClientRect();
		const zone = 48;
		const maxSpeed = 14;
		const pointerPosition = horizontal ? state.pointer.x : state.pointer.y;
		const start = horizontal ? rect.left : rect.top;
		const end = horizontal ? rect.right : rect.bottom;

		let speed = 0;
		if (pointerPosition < start + zone)
			speed = -maxSpeed * Math.min(1, (start + zone - pointerPosition) / zone);
		else if (pointerPosition > end - zone)
			speed = maxSpeed * Math.min(1, (pointerPosition - (end - zone)) / zone);
		if (!speed)
			return;

		if (horizontal)
			this._partsPreviewCont.scrollLeft += speed;
		else
			this._partsPreviewCont.scrollTop += speed;

		// Scrolling moved the frames under the pointer.
		this._updateDropGap();

		state.autoScrollId = requestAnimationFrame(this._autoScrollStep.bind(this));
	},

	_ensureAutoScroll: function () {
		const state = this._dragState;
		if (state && state.autoScrollId === null)
			state.autoScrollId = requestAnimationFrame(this._autoScrollStep.bind(this));
	},

	// Rearrange the local previews into the order the server will confirm.
	// The sorter settles instantly, each preview image travels with its
	// slide, and the status update that follows finds every preview
	// already at its part's index. intoSection is true when the slides
	// become the first slides of the section starting at the insertion
	// point, and false when they stay outside it.
	_applyDropLocally: function (insertIndex, draggedParts, intoSection) {
		const draggedTiles = [];
		for (let i = 0; i < draggedParts.length; i++)
			draggedTiles.push(this._previewTiles[draggedParts[i]]);
		// The frames land in front of the first slide at or after the
		// insertion point that is not itself being dragged.
		let anchorIndex = insertIndex;
		while (anchorIndex < this._previewTiles.length &&
		       draggedParts.indexOf(anchorIndex) !== -1)
			anchorIndex++;
		const anchorTile = anchorIndex < this._previewTiles.length ?
			this._previewTiles[anchorIndex] : null;

		// The client's part bookkeeping moves along, so selection changes
		// made before the server confirms the move already address the
		// parts at their new indices.
		const parts = app.impress.partList;
		if (parts && parts.length === this._previewTiles.length) {
			const draggedEntries = [];
			for (let i = 0; i < draggedParts.length; i++)
				draggedEntries.push(parts[draggedParts[i]]);
			const anchorEntry = anchorIndex < parts.length ? parts[anchorIndex] : null;
			const remainingEntries = parts.filter(function (entry) {
				return draggedEntries.indexOf(entry) === -1;
			});
			const entriesInsertAt = anchorEntry ?
				remainingEntries.indexOf(anchorEntry) : remainingEntries.length;
			Array.prototype.splice.apply(remainingEntries,
				[entriesInsertAt, 0].concat(draggedEntries));
			app.impress.partList = remainingEntries;
		}

		this._previewTiles = this._previewTiles.filter(function (tile) {
			return draggedTiles.indexOf(tile) === -1;
		});
		let anchorNode = anchorTile ? anchorTile.parentNode : null;
		// When the slides stay outside the section that starts at the
		// anchor, they also go in front of its header.
		if (!intoSection && anchorNode) {
			let nodeBefore = anchorNode.previousElementSibling;
			while (nodeBefore && nodeBefore.classList.contains('slide-section-header')) {
				anchorNode = nodeBefore;
				nodeBefore = anchorNode.previousElementSibling;
			}
		}
		for (let i = 0; i < draggedTiles.length; i++) {
			const frame = draggedTiles[i].parentNode;
			// Moving takes a slide out of its section and its presentation. When it
			// lands in a collapsed one, the next sections update hides it again.
			frame.classList.remove(
				'section-collapsed', 'presentation-collapsed', 'presentation-tile');
			this._partsPreviewCont.insertBefore(frame, anchorNode);
		}
		const insertAt = anchorTile ?
			this._previewTiles.indexOf(anchorTile) : this._previewTiles.length;
		Array.prototype.splice.apply(this._previewTiles, [insertAt, 0].concat(draggedTiles));

		// The visible digit, the alt text and the tooltip are positional,
		// so renumber every preview after the previews change order.
		this._updatePreviewPositionLabelsFrom(0);
	},

	// End the drag visuals. With animate = false the frames take back their
	// size at once. After a cancelled drag (animate = true) the gap closes and
	// the dragged frames grow back at their original position. After a
	// completed drop (dropped = true) the dragged frames have just been moved
	// into the gap: the first of them takes the gap's place at once, and the
	// others grow in after it while the space at the end of the sorter
	// shrinks by the same amount.
	_finishDrag: function (animate, dropped) {
		const state = this._dragState;
		if (!state)
			return;
		this._dragState = null;
		state.stopWatchingForDragEnd();

		if (state.autoScrollId !== null)
			cancelAnimationFrame(state.autoScrollId);

		// The header of a dragged section shows again.
		if (state.section)
			state.section.header.style.display = '';

		const container = this._partsPreviewCont;
		const restoreFrame = function (frame) {
			frame.style.display = '';
			frame.style.width = '';
			frame.style.height = '';
			frame.style.padding = '';
			frame.style.opacity = '';
			frame.style.overflow = '';
			frame.style.boxSizing = '';
		};

		// A grid drag settles by sliding the slides from their current
		// cells into the ones the closed gap and the returning frames
		// give them. The frames come back whole, so there is no size to
		// grow back.
		if (state.grid) {
			this._animateGridChange(() => {
				this._removeDropGap(state);
				state.frames.forEach(restoreFrame);
			});
			container.classList.remove('dragging-slide');
			this._schedulePreviewRefresh();
			return;
		}

		if (!animate)
			container.classList.add('drag-no-transition');

		this._removeDropGap(state);

		if (!animate && !dropped) {
			state.frames.forEach(restoreFrame);
			container.style[state.stackSpaceProperty] = '';
			// The restored sizes land while transitions are still off, so
			// the frames appear at once when the class comes back off.
			window.L.DomUtil.forceLayoutFlush(container);
			container.classList.remove('drag-no-transition');
			container.classList.remove('dragging-slide');
			this._schedulePreviewRefresh();
			return;
		}

		// The frame that fills the gap is the one that gave the gap its size.
		let gapFillIndex = -1;
		if (dropped) {
			gapFillIndex = state.sizes.findIndex((size) => size > 0);
			if (gapFillIndex !== -1)
				restoreFrame(state.frames[gapFillIndex]);
			window.L.DomUtil.forceLayoutFlush(container);
			container.classList.remove('drag-no-transition');
		}

		// Grow the frames back to their measured size so the change
		// animates, then drop the inline styles once the transition is over.
		container.style[state.stackSpaceProperty] = '';
		for (let i = 0; i < state.frames.length; i++) {
			if (i === gapFillIndex)
				continue;
			state.frames[i].style[state.sizeProperty] = state.sizes[i] + 'px';
			state.frames[i].style.padding = '';
			state.frames[i].style.opacity = '';
		}
		const that = this;
		setTimeout(function () {
			// A drag that started during the restore owns the drag visuals:
			// its frames keep their styles and the container keeps its class.
			const activeDrag = that._dragState;
			for (let i = 0; i < state.frames.length; i++) {
				if (!activeDrag || activeDrag.frames.indexOf(state.frames[i]) === -1)
					restoreFrame(state.frames[i]);
			}
			if (!activeDrag)
				container.classList.remove('dragging-slide');
			that._schedulePreviewRefresh();
		}, 200);
	},

	_handleDragEnd: function () {
		// Reached without a drop when the drag was cancelled or released
		// outside a drop target: put the dragged slides back where they were.
		this.partsPreview._finishDrag(true);
	},

	_invalidateParts: function () {
		if (!this._container ||
		    !this._partsPreviewCont ||
		    !this._previewInitialized ||
		    !this._previewTiles)
			return;

		// The invalidation may come from a slide size change. The requests
		// below only reach the slides in view, so the placeholders on the
		// rest pick up the new proportions here.
		this._refreshPlaceholders();

		for (var part = 0; part < this._previewTiles.length; part++) {
			this._previewTiles[part].fetched = false;
			var imgSize = this._map.getPreview(part, part,
					     this.options.maxWidth,
					     this.options.maxHeight,
					     {autoUpdate: this.options.autoUpdate,
					      fetchThumbnail: this.options.fetchThumbnail});
			window.L.DomUtil.setStyle(this._previewTiles[part], 'width', imgSize.width + 'px');
			window.L.DomUtil.setStyle(this._previewTiles[part], 'height', imgSize.height + 'px');
		}

	},

	_invalidateCurrentPart: function () {
		if (!this._container ||
		    !this._partsPreviewCont ||
		    !this._previewInitialized ||
		    !this._previewTiles)
			return;

		// When a new slide is inserted
		if (this._previewTiles[this._map._docLayer._selectedPart] === undefined) {
			this._invalidateParts();
			return;
		}
		this._previewTiles[this._map._docLayer._selectedPart].fetched = false;
		this._map.getPreview(this._map._docLayer._selectedPart, this._map._docLayer._selectedPart,
				     this.options.maxWidth,
				     this.options.maxHeight,
				     {autoUpdate: this.options.autoUpdate,
				      fetchThumbnail: this.options.fetchThumbnail});
	},

	hasSlideFocus: function () {
		var active = document.activeElement;
		return !!active && !!this._previewTiles &&
		       this._previewTiles.indexOf(active) !== -1;
	},

	// With scrollToSlide false the sorter stays where it is.
	focusCurrentSlide: function (scrollToSlide = true) {
		var selectedPart = this._map._docLayer._selectedPart;
		var img = this._previewTiles[selectedPart];
		if (!img)
			return;

		img.focus({preventScroll: true});
		if (scrollToSlide)
			this._scrollToPart(selectedPart);

		if (document.activeElement === img) {
			this.partsFocused = true;
			this.partsFocusedApplied = true;
		}
	},

	// A click on the empty part of the sorter, between or below the slides, leaves the keyboard
	// with the sorter, as on desktop, so Ctrl+M, the arrows and Delete act on the slides. The
	// current slide takes the focus where it is, and the sorter does not scroll to it. A click on a
	// control in the sorter, such as a section header, keeps the focus on that control.
	_onEmptyAreaClick: function () {
		if (!window.mode.desktopView() || !this._previewInitialized || app.file.fileBasedView)
			return;
		if (this._partsPreviewCont.contains(document.activeElement))
			return;
		this.focusCurrentSlide(false);
	},

	// On load on desktop, move focus to the current slide preview so arrow keys
	// navigate the slides right away. Only take focus while it still rests
	// on the document itself; if the user has already moved it to another
	// control, leave it where they put it. This runs once, when the previews
	// are first built. Every status message fires 'docloaded', among them the
	// one a new slide brings, so a focus taken there pulled the keyboard out
	// of the document after the first Ctrl+M, and the sorter dropped the next.
	_focusCurrentSlideOnLoad: function () {
		if (!window.mode.desktopView())
			return;

		var active = document.activeElement;
		if (active && active !== document.body &&
		    active !== this._map.getContainer() && !this._map.hasFocus())
			return;

		this.focusCurrentSlide();
	},
});

window.L.control.createSlideUserList = function (viewIds) {
	var map = app.map;
	var list = window.L.DomUtil.create('div', 'slide-user-list');
	list.replaceChildren.apply(list, viewIds.map(function (viewId) {
		var item = window.L.DomUtil.create('div', 'slide-user-item');
		var name = map.getViewName(viewId) || '';
		var avatar = map.userList.createAvatar(undefined, viewId, name, undefined,
			app.LOUtil.rgbToHex(map.getViewColor(viewId)));
		// The row's own text names the user, so the picture stays decoration.
		avatar.alt = '';
		avatar.setAttribute('aria-hidden', 'true');
		item.appendChild(avatar);
		window.L.DomUtil.create('span', 'slide-user-name', item).textContent = name;
		return item;
	}));
	return list;
};

window.L.control.partsPreview = function (container, preview, options) {
	return new window.L.Control.PartsPreview(container, preview, options);
};
