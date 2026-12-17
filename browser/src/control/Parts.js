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
 * Document parts switching and selecting handler
 */

/* global _ app cool JSDialog OtherViewCellCursorSection RenderManager TextCursorSection OtherViewGraphicSelectionSection */

window.L.Map.include({
	/*
		@param {number} part - Target part
		@param {boolean} external - Do we need to inform a core
		@param {boolean} calledFromSetPartHandler - Requests a scroll to the cursor
	*/
	setPart: function (part, external, calledFromSetPartHandler) {
		const editingComment = cool.Comment.isAnyEdit();
		if (editingComment) {
			const commentSection = app.sectionContainer.getSectionWithName(app.CSections.CommentList.name);
			if (commentSection) {
				commentSection.navigateAndFocusComment(editingComment);
			}
			return;
		}

		app.idleHandler.notifyActive();

		var docLayer = this._docLayer;
		var docType = docLayer._docType;
		var isTheSamePart = false;

		// check hashes, when we add/delete/move parts they can have the same part number as before
		if (docType === 'spreadsheet') {
			isTheSamePart =
				app.calc.partHashes[docLayer._prevSelectedPart] === app.calc.partHashes[part];
		} else if ((docType === 'presentation' || docType === 'drawing')) {
			if (docLayer._prevSelectedPart !== undefined && part >= 0 && part < app.impress.partList.length && app.impress.partList[docLayer._prevSelectedPart])
				isTheSamePart = app.impress.partList[docLayer._prevSelectedPart].part === app.impress.partList[part].part;
		} else if (docType === 'text') {
			isTheSamePart = true;
		} else {
			console.error('Unknown docType: ' + docType);
		}

		if (docLayer._selectedPart === part && isTheSamePart) {
			return;
		}

		if (docLayer.isCalc()) {
			docLayer._sheetSwitch.save(part /* toPart */);
			// Drop the validity input help of the sheet we are leaving. The engine
			// sends a fresh one for the new sheet when its active cell has input help.
			app.definitions.validityInputHelpSection.removeValidityInputHelp();
			// The cursor rectangle is in document coordinates, so the old one
			// would land on unrelated cells of the new sheet.
			docLayer.hideCellCursor();
		}

		docLayer._clearMsgReplayStore(true /* notOtherMsg*/);
		docLayer._prevSelectedPart = docLayer._selectedPart;

		if (part === 'prev') {
			if (docLayer._selectedPart > 0) {
				docLayer._selectedPart -= 1;
				this._partsDirection = -1;
			}
		}
		else if (part === 'next') {
			if (docLayer._selectedPart < docLayer._parts - 1) {
				docLayer._selectedPart += 1;
				this._partsDirection = 1;
			}
		}
		else if (typeof (part) === 'number' && part >= 0 && part < docLayer._parts) {
			this._partsDirection = (part >= docLayer._selectedPart) ? 1 : -1;
			docLayer._selectedPart = part;
			docLayer._updateReferenceMarks();
		}
		else {
			return;
		}

		var notifyServer = function () {
			// If this wasn't triggered from the server,
			// then notify the server of the change.
			if (!external)
				docLayer._requestPart(docLayer.getSelectedPart());
		};

		if (app.file.fileBasedView) {
			docLayer._preview._scrollViewToPartPosition(docLayer._selectedPart);
			// _checkSelectedPart's "most visible part" reconciliation is for
			// free scroll; calling it after an explicit setPart would race
			// notifyServer with a stale guess. Run only its UI side effects.
			docLayer._preview._scrollToPart(docLayer._selectedPart);
			docLayer.highlightCurrentPart(docLayer._selectedPart);
			notifyServer();
			return;
		}

		this.fire('scrolltopart');

		if (app.file.textCursor.visible && !external) {
			// a click outside the slide to clear any selection
			app.socket.sendMessage('resetselection');
		}

		notifyServer();

		this.fire('updateparts', {
			selectedPart: docLayer._selectedPart,
			parts: docLayer._parts,
			docType: docLayer._docType
		});

		OtherViewCellCursorSection.updateVisibilities();
		TextCursorSection.updateVisibilities();
		OtherViewGraphicSelectionSection.updateVisibilities();
		docLayer._clearSelections(calledFromSetPartHandler);
		if (docLayer.isCalc()) {
			// The view goes to the saved position of the sheet before any tile is
			// requested for it, so nothing is drawn at the position of the sheet left.
			// The split panes context of the sheet is in place by now, so the visible
			// area sent with the scroll carries its split position.
			docLayer._sheetSwitch.restoreOnSwitch();
		}
		RenderManager.updateOnChangePart();
		RenderManager.pruneTiles();
		docLayer._prevSelectedPartNeedsUpdate = true;
		if (docLayer._invalidatePreviews) {
			docLayer._invalidatePreviews();
		}
		if (this._docLayer._docType === 'presentation' || this._docLayer._docType === 'drawing') {
			if (this._docLayer._preview.partsFocused)
				this._docLayer._preview.focusCurrentSlide();
		} else {
			this.focus();
		}
	},

	// part is the part index/id
	// how is 0 to deselect, 1 to select, and 2 to toggle selection
	// This function is Impress only.
	selectPart: function (part, how, external, fireEvent = true) {
		const currentSelectedCount = app.impress.getSelectedSlidesCount();

		const targetPart = app.impress.partList[part];

		if (how < 2) targetPart.selected = how;
		else targetPart.selected = targetPart.selected === 1 ? 0 : 1;

		if (currentSelectedCount !== app.impress.getSelectedSlidesCount()) {
			if (fireEvent) this.fire('updateparts', {});

			// If this wasn't triggered from the server,
			// then notify the server of the change.
			if (!external) {
				app.socket.sendMessage('selectclientpart part=' +
					this._docLayer.getPartFromIndex(part) + ' how=' + how);
			}
		}
	},

	deselectAll: function() {
		this._docLayer._preview._selectedPartRange = undefined;
		for (let i = 0; i < app.impress.partList.length; i++) {
			this.selectPart(i, 0, false, false);
		}
		this.fire('updateparts', {});
	},

	_processPreviewQueue: function() {
		if (!this._docLayer)
			return;

		if (!this._docLayer._canonicalIdInitialized)
			return;

		if (!this._docLayer._preview)
			return;

		if (this._previewRequestsOnFly > 1) {
			// we don't always get a response for each tile requests
			// especially when we have more than one view
			// the server can determine that we have the tile already
			// and does not response to us
			// in that case we cannot decrease previewRequestsOnFly counter
			// we should not wait more than 2 seconds for each 3 requests
			var now = new Date();
			const waited = now - this._timeToEmptyQueue;
			if (waited < 2000) {
				// wait until the queue is empty. A request may get no reply,
				// so the queue is looked at again once the wait is over.
				if (!this._previewQueueTimer) {
					this._previewQueueTimer = app.timerRegistry.setTimeout(
						'previewqueue',
						() => {
							this._previewQueueTimer = null;
							this._processPreviewQueue();
						},
						2000 - waited,
					);
				}
				return;
			}
			else {
				this._previewRequestsOnFly = 0;
				this._timeToEmptyQueue = now;
			}
		}

		var previewParts = [];
		// take 3 requests from the queue:
		while (this._previewRequestsOnFly < 3) {
			var tile = this._previewQueue.shift();
			if (!tile)
				break;
			var isVisible = this._docLayer._preview._isPreviewVisible(tile[0]);
			if (isVisible != true && !tile[3] && tile[1].indexOf('slideshow') < 0) {
				// A preview out of view is asked for once scrolling brings it into view.
				this._docLayer._preview._markPreviewUnfetched(tile[0]);
				continue;
			}
			// The wait for the answers counts from the first request of a batch.
			if (this._previewRequestsOnFly === 0) this._timeToEmptyQueue = new Date();
			this._previewRequestsOnFly++;
			this.fire('beforerequestpreview', { part: tile[0] });
			app.socket.sendMessage(tile[1]);
			previewParts.push(tile[0]);
		}

		if (previewParts.length > 0)
			window.app.console.debug('PREVIEW: request preview parts : ' + previewParts.join());
	},

	// A preview request under way has its answer, so the next one in the queue can go.
	_previewRequestAnswered: function() {
		this._previewRequestsOnFly--;
		if (this._previewRequestsOnFly < 0) {
			this._previewRequestsOnFly = 0;
			this._timeToEmptyQueue = new Date();
		}
		this._processPreviewQueue();
	},

	// always is true for a preview that is shown outside the slide sorter, so it is asked for
	// whether or not the sorter has the slide in view.
	_addPreviewToQueue: function(part, id, tileMsg, always) {
		for (var tile in this._previewQueue)
			if (this._previewQueue[tile][0] === part && this._previewQueue[tile][2] === id) {
				// One queued request per preview; the newest one carries the
				// freshest view of which slide sits at this index, so it wins.
				this._previewQueue[tile][1] = tileMsg;
				this._previewQueue[tile][3] = !!always;
				return;
			}
		this._previewQueue.push([part, tileMsg, id, !!always]);
	},

	getPreview: function (id, part, maxWidth, maxHeight, options) {

		if (!this._docPreviews) this._docPreviews = {};

		const autoUpdate = options ? !!options.autoUpdate : false;
		const fetchThumbnail = options && options.fetchThumbnail !== undefined ? options.fetchThumbnail : true;
		const isSlideshow = options && options.slideshow !== undefined ? options.slideshow : false;
		const always = options ? !!options.always : false;

		this._docPreviews[id] = {id: id, index: part, maxWidth: maxWidth, maxHeight: maxHeight, autoUpdate: autoUpdate, invalid: false};

		let docLayer = this._docLayer;

		if (docLayer._docType === 'text') return;

		// Use part specific dimensions if available, otherwise fall back to document size
		let tileWidth, tileHeight;
		if (docLayer._partDimensions.length === docLayer._parts) {
			tileWidth = docLayer.getPartWidth(part);
			tileHeight = docLayer.getPartHeight(part);
		} else {
			tileWidth = docLayer._partWidthTwips ? docLayer._partWidthTwips: app.activeDocument.fileSize.x;
			tileHeight = docLayer._partHeightTwips ? docLayer._partHeightTwips: app.activeDocument.fileSize.y;
		}

		const docRatio = tileWidth / tileHeight;
		const imgRatio = maxWidth / maxHeight;

		// fit into the given rectangle while maintaining the ratio
		if (imgRatio > docRatio) maxWidth = Math.round(tileWidth * maxHeight / tileHeight);
		else maxHeight = Math.round(tileHeight * maxWidth / tileWidth);

		if (fetchThumbnail) {
			// For Impress/Draw, route thumbnails through the vector renderer.
			if (RenderManager.drawsSlidesFromVectors()) {
				const vectorMode = app.activeDocument.activeModes[0];
				RenderManager.requestThumbnail(id, part, vectorMode, maxWidth, maxHeight);
			} else {
				var mode = app.activeDocument.activeModes[0];
				// The request names the part by its part identifier, so it
				// follows the page wherever it sits by the time it is
				// rendered. An index no part holds names nothing to render.
				const partNumber = docLayer.getPartFromIndex(part);
				if (!partNumber) return {width: maxWidth, height: maxHeight};
				// The bitmap is the preview's CSS size times the exact device pixel ratio, so at
				// a ratio such as 1.25 it maps one to one onto the screen pixels.
				this._addPreviewToQueue(part, id, 'tile ' +
								'nviewid=0' + ' ' +
								'part=' + String(partNumber) + ' ' +
								'mode=' + String(mode) + ' ' +
								'width=' + String(Math.round(maxWidth * app.dpiScale)) + ' ' +
								'height=' + String(Math.round(maxHeight * app.dpiScale)) + ' ' +
								'tileposx=' + '0 ' +
								'tileposy=' + '0 ' +
								'tilewidth=' + String(tileWidth) + ' ' +
								'tileheight=' + String(tileHeight) + ' ' +
								'id=' + String(id) +
								(isSlideshow ? ' slideshow=1' : ''), always);
				this._processPreviewQueue();
			}
		}

		return {width: maxWidth, height: maxHeight};
	},

	// getCustomPreview
	// Triggers the creation of a preview with the given id, of width X height size, of the [(tilePosX,tilePosY),
	// (tilePosX + tileWidth, tilePosY + tileHeight)] section of the document.
	getCustomPreview: function (id, part, width, height, tilePosX, tilePosY, tileWidth, tileHeight, options) {
		if (!this._docPreviews) {
			this._docPreviews = {};
		}
		var autoUpdate = options ? options.autoUpdate : false;
		this._docPreviews[id] = {id: id, part: part, width: width, height: height, tilePosX: tilePosX,
			tilePosY: tilePosY, tileWidth: tileWidth, tileHeight: tileHeight, autoUpdate: autoUpdate, invalid: false};

		var mode = app.activeDocument.activeModes[0];
		// The request names the part by its part identifier. An index no part
		// holds names nothing to render.
		const partNumber = this._docLayer.getPartFromIndex(part);
		if (!partNumber) return;
		this._addPreviewToQueue(part, id, 'tile ' +
							'nviewid=0' + ' ' +
							'part=' + partNumber + ' ' +
							((mode !== 0) ? ('mode=' + mode + ' ') : '') +
							'width=' + Math.round(width * app.dpiScale) + ' ' +
							'height=' + Math.round(height * app.dpiScale) + ' ' +
							'tileposx=' + tilePosX + ' ' +
							'tileposy=' + tilePosY + ' ' +
							'tilewidth=' + tileWidth + ' ' +
							'tileheight=' + tileHeight + ' ' +
							'id=' + id);
		this._processPreviewQueue();
	},

	// Give the desktop app a copy of what a Writer or Calc document shows, for the thumbnail on its
	// tab. A Calc canvas is fitted whole into the thumbnail's 240 x 135 shape. A Writer canvas is
	// cropped to that shape from the top of the first page in view, at the side where its lines
	// start.
	requestTabThumbnail: function () {
		const docLayer = this._docLayer;
		if (!(window.ThisIsTheQtApp || window.ThisIsTheWindowsApp || window.ThisIsTheMacOSApp))
			return;
		if (!docLayer || !(docLayer.isWriter() || docLayer.isCalc()))
			return;
		const source = document.getElementById('document-canvas');
		if (!source || !source.width || !source.height)
			return;

		const frameWidth = 240 * window.devicePixelRatio;
		const frameHeight = 135 * window.devicePixelRatio;

		let width, height, sx, sy, sw, sh;
		if (docLayer.isCalc()) {
			// Fit the whole canvas inside the frame; the app centres it on the card.
			const scale = Math.min(frameWidth / source.width, frameHeight / source.height);
			width = Math.max(1, Math.round(source.width * scale));
			height = Math.max(1, Math.round(source.height * scale));
			sx = 0;
			sy = 0;
			sw = source.width;
			sh = source.height;
		} else {
			// Fill the frame. A crop from the centre of a wide window left out the start of the
			// lines, so the crop starts at the top of the first page in view, kept inside the
			// canvas. The paragraph at the cursor tells at which edge of the page the lines start.
			width = Math.round(frameWidth);
			height = Math.round(frameHeight);
			const scale = Math.max(width / source.width, height / source.height);
			sw = width / scale;
			sh = height / scale;
			const page = this._firstWriterPageInView();
			const rightToLeft =
				this['stateChangeHandler'].getItemValue('.uno:ParaRightToLeft') === 'true';
			let x;
			if (rightToLeft) x = (page ? page.v2X : source.width) - sw;
			else x = page ? page.v1X : 0;
			sx = Math.min(Math.max(x, 0), source.width - sw);
			sy = Math.min(Math.max(page ? page.v1Y : 0, 0), source.height - sh);
		}

		const thumbnail = document.createElement('canvas');
		thumbnail.width = width;
		thumbnail.height = height;
		const context = thumbnail.getContext('2d');
		context.imageSmoothingQuality = 'high';
		context.drawImage(source, sx, sy, sw, sh, 0, 0, width, height);
		window.postMobileMessage('TABTHUMBNAIL ' + thumbnail.toDataURL('image/png'));
	},

	// The first Writer page that the view shows a part of, or null.
	_firstWriterPageInView: function () {
		const viewed = app.activeDocument.activeLayout.viewedRectangle.toArray();
		for (const rectangle of app.file.writer.pageRectangleList) {
			const page = new cool.SimpleRectangle(
				rectangle[0],
				rectangle[1],
				rectangle[2],
				rectangle[3],
			);
			if (page.intersectsRectangle(viewed)) return page;
		}
		return null;
	},

	_resolveCurrentPage: function (page, currentPage, pageRects) {
		if ((page !== 'prev' && page !== 'next') || !pageRects || pageRects.length === 0) {
			return currentPage;
		}

		// Without a visible cursor, _currentPage may not be the page in view.
		const center = app.activeDocument.activeLayout.zoomAnchorPoint();
		for (let i = 0; i < pageRects.length; i++) {
			const pageRectangle = new cool.SimpleRectangle(
				pageRects[i][0], pageRects[i][1], pageRects[i][2], pageRects[i][3]);
			if (pageRectangle.containsPoint(center.toArray()))
				return i;
		}

		for (let i = 0; i < pageRects.length; i++) {
			if (!app.isRectangleVisibleInTheDisplayedArea(pageRects[i]))
				continue;

			return i;
		}

		return currentPage;
	},

	goToPage: function (page) {
		const docLayer = this._docLayer;
		const pageRects = app.file && app.file.writer && app.file.writer.pageRectangleList;
		const isCursorInView = this.isEditMode() && app.isOwnCursorInView();
		const sourcePage = isCursorInView
			? docLayer._currentPage
			: this._resolveCurrentPage(page, docLayer._currentPage, pageRects);
		const cursorPage = docLayer._currentPage;
		app.idleHandler.notifyActive();

		if (page === 'prev') {
			docLayer._currentPage = (sourcePage > 0)
				? sourcePage - 1
				: sourcePage;
		}
		else if (page === 'next') {
			docLayer._currentPage = (sourcePage < docLayer._pages - 1)
				? sourcePage + 1
				: sourcePage;
		}
		else if (typeof (page) === 'number' && page >= 0 && page < docLayer._pages) {
			docLayer._currentPage = page;
		}

		if (!this.isEditMode() && pageRects && pageRects.length > docLayer._currentPage) {
			const posY = Math.round(pageRects[docLayer._currentPage][1] * app.twipsToPixels);

			const section = app.sectionContainer.getSectionWithName(app.CSections.Scroll.name);
			if (section)
				section.onScrollTo({x: 0, y: posY});

			const state = 'Page ' + (docLayer._currentPage + 1) + ' of ' + pageRects.length;
			this.fire('updatestatepagenumber', {
				state: state
			});
		}
		else {
			if (this.isEditMode() && this.userList)
				this.userList.followUser(docLayer._getViewId(), false);

			// Core may leave a cursor already on the target page where it is,
			// so scroll to it here.
			if (this.isEditMode() && !isCursorInView && docLayer._currentPage === cursorPage
				&& pageRects && pageRects.length > docLayer._currentPage) {
				const pageRectangle = pageRects[docLayer._currentPage];
				docLayer.scrollToPos(new cool.SimplePoint(pageRectangle[0], pageRectangle[1]));
			}
			app.socket.sendMessage('setpage page=' + docLayer._currentPage);
		}
		this.fire('pagenumberchanged', {
			currentPage: docLayer._currentPage,
			pages: docLayer._pages,
			docType: docLayer._docType
		});
	},

	insertPage: function(nPos) {
		const editingComment = cool.Comment.isAnyEdit();
		if (editingComment) {
			const commentSection = app.sectionContainer.getSectionWithName(app.CSections.CommentList.name);
			if (commentSection) {
				commentSection.navigateAndFocusComment(editingComment);
			}
			return;
		}

		app.idleHandler.notifyActive();
		if (this.isPresentationOrDrawing()) {
			if (nPos === undefined) {
				app.socket.sendMessage('uno .uno:InsertPage');
			}
			else {
				var argument = {InsertPos: {type: 'int16', value: nPos}};
				app.socket.sendMessage('uno .uno:InsertPage ' + JSON.stringify(argument));
			}
		}
		else if (this.getDocType() === 'spreadsheet') {
			this._docLayer._sheetSwitch.updateOnSheetInsertion(nPos);
			var command = {
				'Name': {
					'type': 'string',
					'value': ''
				},
				'Index': {
					'type': 'unsigned short',
					'value': nPos + 1
				}
			};

			app.socket.sendMessage('uno .uno:Insert ' + JSON.stringify(command));
		}
		else {
			return;
		}

		var docLayer = this._docLayer;

		// user interaction - follow own cursor so it's visible after switch
		if (this.userList)
			this.userList.followUser(docLayer._getViewId());

		// A presentation or drawing takes its new selection from the status the
		// engine sends back, which names the new slide by its part number.
		if (this.isPresentationOrDrawing()) {
			// The click on the insert control moves the focus out of the slide
			// sorter. Focusing the current slide again keeps the focus in the
			// sorter, and the status that arrives moves it on to the new slide.
			if (docLayer._preview.partsFocused)
				docLayer._preview.focusCurrentSlide();
			return;
		}

		this.fire('insertpage', {
			selectedPart: docLayer._selectedPart,
			parts:        docLayer._parts
		});

		docLayer._parts++;

		// Since we know which part we want to set, use the index (instead of 'next', 'prev')
		if (typeof nPos === 'number') {
			this.setPart(nPos);
		}
		else {
			this.setPart('next');
		}
	},

	duplicatePage: function(pos) {
		if (!this.isPresentationOrDrawing()) {
			return;
		}
		app.idleHandler.notifyActive();

		if (pos === undefined) {
			app.socket.sendMessage('uno .uno:DuplicatePage');
		} else {
			var argument = {InsertPos: {type: 'int16', value: pos}};
			app.socket.sendMessage('uno .uno:DuplicatePage ' + JSON.stringify(argument));
		}
	},

	deletePage: function (nPos) {
		if (this.isPresentationOrDrawing()) {
			if (this._docLayer._parts > 1)
				this._deletePageFromPreview = true;
			app.socket.sendMessage('uno .uno:DeletePage');
		}
		else if (this.getDocType() === 'spreadsheet') {
			this._docLayer._sheetSwitch.updateOnSheetDeleted(nPos);
			var command = {
				'Index': {
					'type': 'unsigned short',
					'value': nPos + 1
				}
			};

			app.socket.sendMessage('uno .uno:Remove ' + JSON.stringify(command));
		}
		else {
			return;
		}
		app.idleHandler.notifyActive();

		var docLayer = this._docLayer;
		// TO DO: Deleting all the pages causes problem.
		if (docLayer._parts === 1) {
			return;
		}

		if (this.getDocType() === 'spreadsheet' && docLayer._parts <= app.calc.getHiddenPartCount() + 1) {
			return;
		}

		// At least for Impress, we should not fire this. It causes a circular reference.
		if (!this.isPresentationOrDrawing()) {
			this.fire('deletepage', {
				selectedPart: docLayer._selectedPart,
				parts:        docLayer._parts
			});
		}

		docLayer._parts--;
		if (docLayer._selectedPart >= docLayer._parts) {
			docLayer._selectedPart--;
		}

		if (typeof nPos === 'number') {
			this.setPart(nPos);
		}
		else {
			this.setPart(docLayer._selectedPart);
		}
	},

	renamePage: function (name, nPos) {
		if (this.getDocType() === 'spreadsheet') {
			var command = {
				'Name': {
					'type': 'string',
					'value': name
				},
				'Index': {
					'type': 'unsigned short',
					'value': nPos + 1
				}
			};

			app.socket.sendMessage('uno .uno:Name ' + JSON.stringify(command));
			this.setPart(this._docLayer);
		}
	},

	showPage: function () {
		if (this.getDocType() !== 'spreadsheet' || !app.calc.isAnyPartHidden())
			return;

		const id = 'show-sheets-modal';
		const dialogId = this.uiManager.generateModalId(id);
		const responseButtonId = id + '-response';
		const cancelButtonId = id + '-cancel';
		const checkboxIdPrefix = 'hidden-part-checkbox-';

		const hiddenParts = app.calc.getHiddenPartNameArray();
		const checkedParts = new Set();

		// One checkbox widget per hidden sheet. The builder renders them, so
		// each platform applies its own checkbox layout.
		const checkboxes = hiddenParts.map((partName, index) => ({
			id: checkboxIdPrefix + index,
			type: 'checkbox',
			text: partName,
		}));

		const json = this.uiManager._modalDialogJSON(id, _('Show sheets'), true, [
			{
				id: 'info-modal-tile-m',
				type: 'fixedtext',
				text: _('Show sheets'),
				hidden: !window.mode.phoneView(),
			},
			{
				id: 'hidden-parts-container',
				type: 'container',
				vertical: true,
				children: checkboxes,
			},
			{
				id: '',
				type: 'buttonbox',
				text: '',
				enabled: true,
				children: [
					{
						id: cancelButtonId,
						type: 'pushbutton',
						text: _('Cancel'),
					},
					{
						id: responseButtonId,
						type: 'pushbutton',
						text: _('OK'),
						has_default: true,
						// OK stays disabled until at least one sheet is ticked.
						enabled: false,
					},
				],
				vertical: false,
				layoutstyle: 'end',
			},
		]);

		const callbacks = hiddenParts.map((partName, index) => ({
			id: checkboxIdPrefix + index,
			type: 'change',
			func: (objectType, eventType, object, checked) => {
				if (checked) checkedParts.add(partName);
				else checkedParts.delete(partName);
				JSDialog.enableButtonInModal(
					id,
					responseButtonId,
					checkedParts.size > 0,
				);
			},
		}));

		callbacks.push({
			id: responseButtonId,
			func: () => {
				checkedParts.forEach((partName) => {
					const argument = { aTableName: { type: 'string', value: partName } };
					app.socket.sendMessage('uno .uno:Show ' + JSON.stringify(argument));
				});
				this.uiManager.closeModal(dialogId);
			},
		});

		this.uiManager.showModal(json, callbacks, cancelButtonId);
	},

	hidePage: function (tabNumber) {
		if (this.getDocType() === 'spreadsheet' && app.calc.getVisiblePartCount() > 1) {
			var argument = {nTabNumber: {type: 'int16', value: tabNumber}};
			app.socket.sendMessage('uno .uno:Hide ' + JSON.stringify(argument));
		}
	},

	hideSlide: function() {
		for (let i = 0; i < app.impress.partList.length; i++) {
			if (app.impress.partList[i].selected) {
				app.impress.partList[i].visible = 0;
				window.L.DomUtil.addClass(this._docLayer._preview._previewTiles[i], 'hidden-slide');
			}
		}

		app.socket.sendMessage('uno .uno:HideSlide');
		this.fire('toggleslidehide');
	},

	showSlide: function() {
		for (let i = 0; i < app.impress.partList.length; i++) {
			if (app.impress.partList[i].selected) {
				app.impress.partList[i].visible = 1;
				window.L.DomUtil.removeClass(this._docLayer._preview._previewTiles[i], 'hidden-slide');
			}
		}

		app.socket.sendMessage('uno .uno:ShowSlide');
		this.fire('toggleslidehide');
	},

	getNumberOfParts: function () {
		return this._docLayer._parts;
	},

	getCurrentPartNumber: function () {
		return this._docLayer._selectedPart;
	},

	getDocSize: function () {
		return this._docLayer._docPixelSize;
	},

	getDocType: function () {
		if (!this._docLayer)
			return null;

		return this._docLayer._docType;
	},

	isPresentationOrDrawing: function () {
		return this.getDocType() === 'presentation' || this.getDocType() === 'drawing';
	},

	isText: function () {
		return this.getDocType() === 'text';
	},
});
