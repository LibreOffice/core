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
 * Impress tile layer is used to display a presentation document
 */

/* global app $ cool RenderManager ViewLayoutVector ViewLayoutFileBased GraphicSelection PageGridSettings */

// Single source of truth for Impress view modes. Keyed by the core
// 'contextchange' context. 'mode' is the persisted string, 'uno' enters the
// mode, 'activeMode' is the app.activeDocument.activeModes number. Note: the
// Master activeMode (1) is applied from the .uno:SlideMasterPage state change
// in Map.StateChanges.js, not here.
const IMPRESS_VIEW_MODES = {
	DrawPage: { mode: 'normal', uno: '.uno:NormalMultiPaneGUI', activeMode: 0 },
	NotesPage: { mode: 'notes', uno: '.uno:NotesMode', activeMode: 2 },
	MasterPage: { mode: 'master', uno: '.uno:SlideMasterPage', activeMode: 1 },
};

window.L.ImpressTileLayer = window.L.CanvasTileLayer.extend({
	initialize: function (options) {
		window.L.CanvasTileLayer.prototype.initialize.call(this, options);
		// The identifiers of the slides this view asked the server to switch to, oldest
		// first, until the server confirms them.
		this._pendingPartPicks = [];
		// If this is mobile view, we we'll change the layout position of 'presentation-controls-wrapper'.
		if (window.mode.isSmallScreenDevice()) {
			this._putPCWOutsideFlex();
		}

		// The welcome slideshow covers the slide pane for as long as the window is open, so the
		// pane there shows no thumbnails and asks for none.
		const welcome = !!window.coolParams.get('welcome');
		this._preview = window.L.control.partsPreview(null, null, {
			fetchThumbnail: !welcome,
			autoUpdate: !welcome,
		});

		if (window.mode.isSmallScreenDevice()) {
			this._addButton = window.L.control.mobileSlide();
			window.L.DomUtil.addClass(
				window.L.DomUtil.get('mobile-edit-button'),
				'impress',
			);
		}
		this._spaceBetweenParts = 300; // In twips. This is used when all parts of an Impress or Draw document is shown in one view (like a Writer file). This mode is used when document is read only.

		// app.file variable should exist, this is a precaution.
		if (!app.file) app.file = {};

		// Before this instance is created, app.file.readOnly and app.file.editComments variables are set.
		// If document is on read only mode, we will draw all parts at once.
		// Let's call default view the "part based view" and new view the "file based view".
		// On small-screen devices and tablets, Permission.js sets the UI in read-only mode
		// until the user taps #mobile-edit-button. Start in fileBasedView so the user gets
		// endless slide scrolling while viewing.
		var mobileViewing =
			window.mode.isSmallScreenDevice() || window.mode.isTablet();
		if (app.file.readOnly || mobileViewing) app.file.fileBasedView = true;

		this._partHeightTwips = 0; // Single part's height.
		this._partWidthTwips = 0; // Single part's width. These values are equal to app.activeDocument.fileSize.x & app.activeDocument.fileSize.y when app.file.partBasedView is true.

		this._partDimensions = []; // Width & Height of all the parts
		this._fbCachedFileSize = null; // Cached filebased fileSize from the last status that carried partdimensions; used to prevent shrinking when a later message omits the field.

		// View-mode persistence state machine (see _handleViewModeState).
		this._viewModeRestored = false;
		this._restoringViewMode = false;
		this._lastReportedViewMode = null;

		// The context last seen that named a view mode, so that a context naming a selection
		// instead does not lose which mode the view is in.
		this._lastViewModeContext = null;

		app.events.on('contextchange', this._onContextChange.bind(this));
	},

	_onContextChange(e) {
		/*
			We need to check the context content for now. Because we are using this property for both context and the page kind.
			When user modifies the content of the notes, the context is changed again. As we use context as a view mode, we shouldn't change our variable in that case.
			We need to check if the context is something related to view mode or not.
			For a better solution, we need to send the page kinds along with status messages. Then we will check the page kind and set the notes view toggle accordingly.
		*/

		const newContext = e.detail.context;
		const viewMode = IMPRESS_VIEW_MODES[newContext];
		const isDrawOrNotesPage =
			newContext === 'DrawPage' || newContext === 'NotesPage';

		if (isDrawOrNotesPage) {
			app.impress.notesMode = newContext === 'NotesPage';
			// The handout page just turned on or off, so the View Notes menu and
			// the status bar Notes button need their active state refreshed.
			if (app.map.notesPanel) app.map.notesPanel.refreshState();
		}

		if (
			app.map.uiManager.getCurrentMode() === 'notebookbar' &&
			isDrawOrNotesPage
		) {
			const targetElement = document.getElementById('notesmode');
			// Guard rather than return: a missing button must not skip the
			// activeModes update, master handling or view-mode persistence below.
			if (targetElement)
				targetElement.classList.toggle('selected', newContext === 'NotesPage');
		}

		if (isDrawOrNotesPage) {
			app.activeDocument.activeModes = [viewMode.activeMode];
			RenderManager.refreshTilesInBackground();
			RenderManager.update();
		}

		/*
			The master view shows a different page list than the other views, so the parts have to
			be asked for again when the view goes in or out of it. The context is what tells us,
			but it names what is selected as well as the view mode: selecting a shape in the master
			view moves it to TextObject, and from there on no context names the master view any
			more, so leaving it went unnoticed and the parts of the master view stayed. Only the
			contexts that name a view mode are looked at, and the last of them is what the view is
			in.
		*/
		if (viewMode) {
			const wasMasterView = this._lastViewModeContext === 'MasterPage';
			const isMasterView = newContext === 'MasterPage';
			this._lastViewModeContext = newContext;

			if (wasMasterView !== isMasterView) {
				app.socket.sendMessage('status');
				this.invalidatePreviewsUponContextChange = true;
			}
		}

		// Persist/restore the view mode for all three view contexts. Master
		// view's activeModes=[1] is set from the .uno:SlideMasterPage state
		// change (Map.StateChanges.js), so we don't touch activeModes here.
		if (viewMode) this._handleViewModeState(viewMode.mode);
	},

	// Whether the view shows the masters. The context that names the view mode arrives before the
	// state of the master view command, and the slide pane changes to the masters with it.
	isMasterView: function () {
		return this._lastViewModeContext === 'MasterPage';
	},

	// Restore the remembered view mode on first load, then report later user
	// switches so they are persisted per user per document. We key off the
	// first authoritative view context change ('normal'|'notes'|'master'),
	// which means the view is live and a UNO mode command will take effect.
	_handleViewModeState: function (mode) {
		if (!this._viewModeRestored) {
			this._viewModeRestored = true;
			this._lastReportedViewMode = mode;

			const saved = app.impress.savedViewMode;
			// Documents always open in Normal, so restoring only ever enters a
			// mode. Master view is an editing context, so skip restoring it on
			// read-only documents - the UNO command would no-op, no echo would
			// arrive, and the restore guard would stay stuck.
			const canRestore = saved !== 'master' || !app.file.readOnly;
			const target = Object.values(IMPRESS_VIEW_MODES).find(
				(v) => v.mode === saved,
			);
			if (target && saved !== mode && canRestore) {
				// Apply once; the resulting context change is our own echo and
				// must not be reported back as a user action.
				this._restoringViewMode = true;
				this._lastReportedViewMode = saved;
				app.map.sendUnoCommand(target.uno);
			}
			return;
		}

		if (this._restoringViewMode) {
			this._restoringViewMode = false;
			return;
		}

		if (mode !== this._lastReportedViewMode) {
			this._lastReportedViewMode = mode;
			// updateviewmode persists the choice through the WOPI host. The
			// native app builds have no WOPI host and no handler for it, so
			// the bridge rejects it as an unknown command.
			if (!window.ThisIsAnApp)
				app.socket.sendMessage('updateviewmode mode=' + mode);
		}
	},

	_markingObjectsChanged: function (marking) {
		if (marking) app.activeDocument.selectionMiddleware.activate();
		else app.activeDocument.selectionMiddleware.deactivate();
	},

	_isPCWInsideFlex: function () {
		var PCW = document
			.getElementById('main-document-content')
			.querySelector('#presentation-controls-wrapper');
		return PCW ? true : false;
	},

	_putPCWOutsideFlex: function () {
		if (this._isPCWInsideFlex()) {
			var pcw = document.getElementById('presentation-controls-wrapper');
			if (pcw && pcw.parentNode) {
				pcw.parentNode.removeChild(pcw); // Remove from its actual parent
				var frc = document.getElementById('main-document-content');
				frc.parentNode.insertBefore(pcw, frc.nextSibling);
			}
		}
	},

	_putPCWInsideFlex: function () {
		if (!this._isPCWInsideFlex()) {
			var pcw = document.getElementById('presentation-controls-wrapper');
			if (pcw && pcw.parentNode) {
				var frc = document.getElementById('main-document-content');
				pcw.parentNode.removeChild(pcw);
				frc.insertBefore(pcw, frc.firstElementChild);
			}
		}
	},

	newAnnotation: function (commentData) {
		// commentData.position (twips, top-left) lets the caller pin the new
		// comment to a specific document point; used by the PDF click-to-place
		// flow. Without it and without a selected shape, the marker lands at the
		// current viewport top-left.
		// commentData.size (twips, [w,h]) further pins the marker rectangle
		// to a user-dragged area; without it the marker stays at the default
		// 566x566 twips placeholder.
		// With a shape selected, the engine places the comment on the top right
		// corner of the shape, so the marker is shown there while it is edited.
		const w = commentData.size ? commentData.size[0] : 566;
		const h = commentData.size ? commentData.size[1] : 566;
		const shape =
			GraphicSelection.hasActiveSelection() ? GraphicSelection.rectangle : null;
		let anchorX = app.activeDocument.activeLayout.viewedRectangle.x1;
		let anchorY = app.activeDocument.activeLayout.viewedRectangle.y1;
		if (commentData.position) {
			anchorX = commentData.position[0];
			anchorY = commentData.position[1];
		} else if (shape) {
			anchorX = Math.max(shape.x2 - w / 2, 0);
			anchorY = Math.max(shape.y1 - h / 2, 0);
		}
		commentData.anchorPos = [anchorX, anchorY];
		commentData.rectangle = [anchorX, anchorY, w, h];

		commentData.part = app.impress.partList[this._selectedPart].part;

		const name = cool.Comment.makeName(commentData);
		const comment = new cool.Comment(
			name,
			commentData,
			{},
			app.sectionContainer.getSectionWithName(app.CSections.CommentList.name),
		);

		var annotation = app.sectionContainer
			.getSectionWithName(app.CSections.CommentList.name)
			.add(comment);
		app.sectionContainer
			.getSectionWithName(app.CSections.CommentList.name)
			.modify(annotation);
	},

	beforeAdd: function (map) {
		this._map = map;
		map.addControl(this._preview);
		map.on('updateparts', this.onUpdateParts, this);
		map.on('commandstatechanged', this._onSlideSectionsCommandState, this);
		app.events.on('updatepermission', this.onUpdatePermission.bind(this));

		if (!map._docPreviews) map._docPreviews = {};

		map.uiManager.initializeSpecializedUI(this._docType);
	},

	// Sections arrive as a .uno:SlideSections state-change pushed by core, so
	// the panel stays consistent with the async UNO dispatch.
	_onSlideSectionsCommandState: function (e) {
		if (!e || e.commandName !== '.uno:SlideSections') return;

		var sections = e.state;
		if (typeof sections === 'string') {
			try {
				sections = JSON.parse(sections);
			} catch (ex) {
				console.warn('Failed to parse .uno:SlideSections state: ' + ex);
				sections = [];
			}
		}
		if (!Array.isArray(sections)) sections = [];

		app.impress.sections = sections;
		this._map.fire('updatesections', { sections: sections });
	},

	onResizeImpress: function () {
		window.L.DomUtil.updateElementsOrientation([
			'presentation-controls-wrapper',
			'document-container',
			'slide-sorter',
		]);

		var mobileEditButton = document.getElementById('mobile-edit-button');

		if (window.mode.isSmallScreenDevice()) {
			if (window.L.DomUtil.isPortrait()) {
				this._putPCWOutsideFlex();
				if (mobileEditButton) mobileEditButton.classList.add('portrait');
			} else {
				this._putPCWInsideFlex();
				if (mobileEditButton) mobileEditButton.classList.remove('portrait');
			}
		} else {
			var container = window.L.DomUtil.get('main-document-content'); // consider height of document area to calculate estimated height for slide-sorter
			var slideSorter = window.L.DomUtil.get('slide-sorter');
			var navigationOptions = window.L.DomUtil.get(
				'navigation-options-wrapper',
			);
			if (container && slideSorter && toolbar) {
				$(slideSorter).height(
					$(container).height() - $(navigationOptions).height(),
				);
			}
		}
	},

	onRemove: function () {
		clearTimeout(this._previewInvalidator);
		this._map.off(
			'commandstatechanged',
			this._onSlideSectionsCommandState,
			this,
		);
		this._preview.onRemove(this._map);
	},

	_openMobileWizard: function (data) {
		window.L.CanvasTileLayer.prototype._openMobileWizard.call(this, data);
	},

	onUpdateParts: function () {
		if (this._map.uiManager.isAnyDialogOpen())
			// Need this check else dialog loses focus
			return;

		let commentSection = app.sectionContainer.getSectionWithName(
			app.CSections.CommentList.name,
		);
		if (commentSection) {
			commentSection.onPartChange();
		}
	},

	onUpdatePermission: function (e) {
		if (window.mode.isSmallScreenDevice()) {
			if (e.detail.perm === 'edit') {
				this._addButton.addTo(this._map);
			} else {
				this._addButton.remove();
			}
		}

		// Mobile Impress starts in fileBasedView for endless slide scrolling
		// during the read-only UI phase. Flip back to partBasedView when the user enters
		// edit mode
		if (app.file.readOnly) return;
		var mobile = window.mode.isSmallScreenDevice() || window.mode.isTablet();
		if (!mobile) return;

		if (e.detail.perm === 'edit' && app.file.fileBasedView)
			this._switchToPartBasedView();
		else if (
			(e.detail.perm === 'readonly' || e.detail.perm === 'view') &&
			!app.file.fileBasedView
		)
			this._switchToFileBasedView();
	},

	_switchToPartBasedView: function () {
		app.file.fileBasedView = false;
		this._fbCachedFileSize = null;

		// Collapse the stacked canvas back to a single slide
		app.activeDocument.fileSize = new cool.SimplePoint(
			this._partWidthTwips,
			this._partHeightTwips,
		);
		app.activeDocument.swapLayout(ViewLayoutVector.forAPresentation());
		app.activeDocument.activeLayout.viewSize =
			app.activeDocument.fileSize.clone();
		this._updateScrollLimits(true);
		this._refreshAnnotationsForLayout();
	},

	// Ask for the comments again so they are laid out for the new view.
	_refreshAnnotationsForLayout: function () {
		app.socket.sendMessage('commandvalues command=.uno:ViewAnnotations');
	},

	// Total fileSize for filebased view: width = max width across parts (so
	// landscape pages aren't clipped), height = sum of per-part heights plus
	// _spaceBetweenParts between each pair.
	_computeFileBasedFileSize: function () {
		// Prefer per-part dimensions when available. _partWidthTwips and
		// _partHeightTwips reflect the current selected page (the caller in
		// _onStatusMsg overwrites them from statusJSON.width/height) and must
		// not seed maxWidth here - otherwise switching to a narrower page
		// would shrink fileSize.x and clip wider pages.
		if (this._partDimensions.length === this._parts && this._parts > 0) {
			var maxWidth = 0;
			var totalHeight = 0;
			for (var i = 0; i < this._parts; i++) {
				maxWidth = Math.max(maxWidth, this.getPartWidth(i));
				totalHeight += this.getPartHeight(i);
			}
			totalHeight += this._parts * this._spaceBetweenParts;
			this._fbCachedFileSize = new cool.SimplePoint(maxWidth, totalHeight);
			return this._fbCachedFileSize.clone();
		}
		if (this._fbCachedFileSize) return this._fbCachedFileSize.clone();
		// First message before partdimensions from statusMsg ever arrives.
		return new cool.SimplePoint(
			this._partWidthTwips,
			this._parts * (this._partHeightTwips + this._spaceBetweenParts),
		);
	},

	_switchToFileBasedView: function () {
		// fileSize stays as the canonical "total document extent" in twips for
		// the consumers that still read it directly. The new ViewLayoutFileBased
		// owns its own viewSize, computed from the per-part rectangles.
		app.activeDocument.fileSize = this._computeFileBasedFileSize();
		app.activeDocument.swapLayout(new ViewLayoutFileBased());
		// Flip the flag after swapLayout so paint code never sees the flag true
		// while activeLayout still points at the previous ViewLayoutImpress.
		app.file.fileBasedView = true;
		this._updateScrollLimits(true);
		RenderManager.updateFileBasedView();
		this._refreshAnnotationsForLayout();
	},

	_onCommandValuesMsg: function (textMsg) {
		try {
			var values = JSON.parse(textMsg.substring(textMsg.indexOf('{')));
		} catch (e) {
			// One such case is 'commandvalues: ' for draw documents in response to .uno:AcceptTrackedChanges
			values = null;
		}

		if (!values) {
			return;
		}

		this._readInputSequence(textMsg, values);

		if (this._onVectorValues(values)) {
			return;
		}

		if (values.comments && !window.mode.isInteractivePreview()) {
			var comments =
				Array.isArray(values.comments) ?
					values.comments
				:	Object.values(values.comments);
			comments.forEach(function (comment) {
				comment.id = String(comment.id);
				if (comment.parentId !== undefined)
					comment.parentId = String(comment.parentId);
			});
			app.sectionContainer
				.getSectionWithName(app.CSections.CommentList.name)
				.importComments(comments);
		} else {
			window.L.CanvasTileLayer.prototype._onCommandValuesMsg.call(
				this,
				textMsg,
			);
		}
	},

	_onSetPartMsg: function (textMsg) {
		// The server names the slide by its part identifier. Find the index
		// of the slide carrying that part. A part this view does not know yet
		// selects nothing. The status that follows carries the selection.
		const part = app.socket.parseServerCmd(textMsg).part || '';
		const partIndex = this.getIndexFromPart(part);
		// A confirmation of a part this view picked leaves the view where it is. The view
		// has already shown that part, and may have moved on to a later pick since. The
		// server can merge several confirmations into the one for the latest part, so the
		// picks before it are dropped as well. A part picked more than once is matched to
		// its oldest pick, because the confirmations of the later picks can still come.
		const pickedIndex = this._pendingPartPicks.indexOf(part);
		if (pickedIndex >= 0) {
			this._pendingPartPicks.splice(0, pickedIndex + 1);
		} else {
			// The server moved the view on its own. The server gives no confirmation
			// for a pick of the part it already shows, so the picks still waiting are
			// dropped, and the confirmations that come for them later move the view
			// like this one.
			this._pendingPartPicks = [];
			if (partIndex >= 0 && partIndex !== this._selectedPart) {
				this._map.deselectAll(); // Deselect all first. This is a single selection.
				this._map.setPart(partIndex, true);
			}
		}
		// Fire 'setpart' even when the local _selectedPart was already updated
		// synchronously by Parts.js setPart (fileBasedView path), so listeners
		// waiting on server confirmation are not stuck.
		this._map.fire('setpart', {
			selectedPart: this._selectedPart,
			parts: this._parts,
			docType: this._docType,
		});
	},

	// The part waits in _pendingPartPicks until the server confirms it.
	_requestPart: function (part) {
		this._pendingPartPicks.push(part);
		window.L.CanvasTileLayer.prototype._requestPart.call(this, part);
	},

	// The part identifier of a presentation or drawing page is the page's
	// GUID, carried by each part list entry, so the tile keys survive when
	// slides are moved, inserted or deleted. An empty string means no page
	// holds the given index.
	getPartFromIndex: function (index) {
		const list = app.impress.partList;
		if (list && index >= 0 && index < list.length) return list[index].part;
		return '';
	},

	// The map from each slide's part identifier to the index the slide holds
	// in the given part list. The part list is replaced as a whole when the
	// parts change, so the map stays valid as long as the list it was built
	// from is the current one, and is rebuilt when another list arrives.
	_slideIndexByPart: function (list) {
		if (this._slideIndexCacheSource !== list) {
			this._slideIndexCacheSource = list;
			this._slideIndexCache = new Map();
			for (let i = 0; i < list.length; i++) {
				if (!this._slideIndexCache.has(list[i].part))
					this._slideIndexCache.set(list[i].part, i);
			}
		}
		return this._slideIndexCache;
	},

	getIndexFromPart: function (part, partsInfo) {
		const list = Array.isArray(partsInfo) ? partsInfo : app.impress.partList;
		if (!list) return -1;
		const index = this._slideIndexByPart(list).get(part);
		return index === undefined ? -1 : index;
	},

	_onStatusMsg: function (textMsg) {
		const statusJSON = JSON.parse(
			textMsg
				.replace('partstatus:', '')
				.replace('status:', '')
				.replace('statusupdate:', ''),
		);
		const isOwnStatus = textMsg.startsWith('status:');

		// Since we have three status commands, remove them so we store and compare payloads only.
		textMsg = textMsg.replace('partstatus: ', '');
		textMsg = textMsg.replace('status: ', '');
		textMsg = textMsg.replace('statusupdate: ', '');
		if (
			statusJSON.width &&
			statusJSON.height &&
			this._documentInfo !== textMsg
		) {
			let dimensionsChanged = false;
			if (statusJSON.partdimensions) {
				const oldDims = this._partDimensions;
				this._partDimensions = [];
				for (let i = 0; i < statusJSON.partdimensions.length; i++) {
					this._partDimensions.push(
						new cool.SimplePoint(
							statusJSON.partdimensions[i].width,
							statusJSON.partdimensions[i].height,
						),
					);
				}
				if (!oldDims || oldDims.length !== this._partDimensions.length) {
					dimensionsChanged = true;
				} else {
					for (let i = 0; i < oldDims.length; i++) {
						if (
							oldDims[i].x !== this._partDimensions[i].x ||
							oldDims[i].y !== this._partDimensions[i].y
						) {
							dimensionsChanged = true;
							break;
						}
					}
				}
			}

			if (statusJSON.readonly && !this._documentInfo)
				this._map.setPermission('readonly');

			app.activeDocument.fileSize = new cool.SimplePoint(
				statusJSON.width,
				statusJSON.height,
			);

			this._docType = statusJSON.type;
			if (this._docType === 'drawing') {
				window.L.DomUtil.addClass(
					window.L.DomUtil.get('presentation-controls-wrapper'),
					'drawing',
				);
			}
			this._parts = statusJSON.partscount;
			this._partHeightTwips = app.activeDocument.fileSize.y;
			this._partWidthTwips = app.activeDocument.fileSize.x;

			if (app.file.fileBasedView) {
				// Rebuild the full filebased fileSize: max width across parts
				// and the stacked total height. Both must be set before
				// _updateScrollLimits below so the scroll limits cover the
				// widest page.
				app.activeDocument.fileSize = this._computeFileBasedFileSize();
			}

			app.activeDocument.activeLayout.viewSize =
				app.activeDocument.fileSize.clone();

			// Rebuild the per-part rectangles in the filebased layout whenever
			// part dimensions arrive (or any status update reshapes the parts).
			if (
				app.file.fileBasedView &&
				app.activeDocument.activeLayout.type === 'ViewLayoutFileBased'
			) {
				app.activeDocument.activeLayout.reset();
			}

			let allPagesResized = !statusJSON.currentpageresized;
			this._updateScrollLimits(allPagesResized);

			// statusupdate could be a broadcast from another view
			if (isOwnStatus || statusJSON.viewid === this._viewId) {
				this._viewId = statusJSON.viewid;
				app.activeDocument.setActiveViewID(this._viewId);
				app.console.assert(
					this._viewId >= 0,
					'Incorrect viewId received: ' + this._viewId,
				);
				if (app.socket._reconnecting) {
					// The new session confirms none of the earlier picks.
					this._pendingPartPicks = [];
					// Before the first status arrives there is no part list, so
					// there is no identifier to restore the selection with.
					// A reattached view is still on its slide in the kit.
					const selectedPart = this.getSelectedPart();
					if (selectedPart && !statusJSON.reattached)
						app.socket.sendMessage('setclientpart part=' + selectedPart);
				} else {
					// The status names the selected slide by its part
					// identifier. Find the index of the slide carrying it. The
					// part info of this status is the authority. A partstatus
					// carries no part info, so fall back to the current list.
					const selectedIndex = this.getIndexFromPart(
						statusJSON.selectedpart,
						statusJSON.parts,
					);
					if (selectedIndex >= 0) this._selectedPart = selectedIndex;
				}
			}

			RenderManager.resetPreFetching(true);

			// partdimensions is only included in statusJSON in case of current page resize or switching to a page having different size
			// The following statements seems unnecessary in those cases
			if (allPagesResized) {
				// A view that draws from objects keeps the grid settings of the user, and the
				// status of the document is for a view that draws tiles.
				if (!PageGridSettings.announce()) {
					// The status says whether the view snaps to the grid and shows it, either for the
					// document or with its first part, and it can say no as well as yes. The engine
					// tells only of a change to them, so the switches take their first state from here.
					const firstPart =
						statusJSON.parts.length > 0 ? statusJSON.parts[0] : {};
					const gridSnapEnabled =
						statusJSON.gridSnapEnabled !== undefined ?
							statusJSON.gridSnapEnabled
						:	firstPart.gridSnapEnabled;
					if (gridSnapEnabled !== undefined)
						app.map.fire('commandstatechanged', {
							commandName: '.uno:GridUse',
							state: gridSnapEnabled ? 'true' : 'false',
						});

					const gridVisible =
						statusJSON.gridVisible !== undefined ?
							statusJSON.gridVisible
						:	firstPart.gridVisible;
					if (gridVisible !== undefined)
						app.map.fire('commandstatechanged', {
							commandName: '.uno:GridVisible',
							state: gridVisible ? 'true' : 'false',
						});
				}

				app.impress.partList = Object.assign([], statusJSON.parts);
				// A pick of a slide that is gone gets no confirmation, so it is dropped.
				this._pendingPartPicks = this._pendingPartPicks.filter(
					(part) => this.getIndexFromPart(part, statusJSON.parts) >= 0,
				);
				var refreshAnnotation = this._documentInfo !== textMsg;

				this._documentInfo = textMsg;

				const mode =
					statusJSON.mode !== undefined ? statusJSON.mode
					: (
						statusJSON.parts.length > 0 &&
						statusJSON.parts[0].mode !== undefined
					) ?
						statusJSON.parts[0].mode
					:	0;
				app.activeDocument.activeModes = [mode];
				this._map.fire('impressmodechanged', { mode: mode });

				// The status replaces the page list, and the selected part
				// indexes the new one. A vector view asked against the old
				// list, so let it ask again for what it now wants.
				RenderManager.partListChanged();

				this._map.fire('updateparts', {
					selectedPart: this._selectedPart,
					parts: this._parts,
					docType: this._docType,
				});

				if (refreshAnnotation)
					app.socket.sendMessage('commandvalues command=.uno:ViewAnnotations');

				// Fetch slide sections data
				app.socket.sendMessage('getslidesections');
			}

			this._documentInfo = textMsg;

			if (dimensionsChanged) {
				this._invalidateAllPreviews();
			}
		}

		if (app.file.fileBasedView) RenderManager.updateFileBasedView();

		if (this.invalidatePreviewsUponContextChange === true) {
			this._invalidateAllPreviews();
			this.invalidatePreviewsUponContextChange = false;
		}
	},

	getPartDimensions: function (partIndex) {
		if (this._partDimensions && this._partDimensions[partIndex]) {
			return this._partDimensions[partIndex];
		} else {
			return app.activeDocument.fileSize;
		}
	},

	getPartWidth: function (partIndex) {
		const dimensions = this.getPartDimensions(partIndex);
		return dimensions.x;
	},

	getPartHeight: function (partIndex) {
		const dimensions = this.getPartDimensions(partIndex);
		return dimensions.y;
	},

	_invalidateAllPreviews: function () {
		window.L.CanvasTileLayer.prototype._invalidateAllPreviews.call(this);
		this._map.fire('invalidateparts');
	},
});
