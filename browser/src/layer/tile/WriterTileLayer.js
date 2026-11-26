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
 * Writer tile layer is used to display a text document
 */

/* global app GraphicSelection cool RenderManager CompareOriginalAndCurrent */
window.L.WriterTileLayer = window.L.CanvasTileLayer.extend({

	newAnnotation: function (commentData) {
		const name = cool.Comment.makeName(commentData);
		const comment = new cool.Comment(name, commentData, {}, app.sectionContainer.getSectionWithName(app.CSections.CommentList.name));

		if (app.file.textCursor.visible) {
			comment.sectionProperties.data.anchorPos = [app.file.textCursor.rectangle.x2, app.file.textCursor.rectangle.y1];
		} else if (GraphicSelection.hasActiveSelection()) {
			// An image is selected, then guess the anchor based on the graphic selection.
			comment.sectionProperties.data.anchorPos = [GraphicSelection.rectangle.x1, GraphicSelection.rectangle.y2];
		}

		const commentList = app.sectionContainer.getSectionWithName(app.CSections.CommentList.name);
		commentList.modify(commentList.add(comment));
	},

	beforeAdd: function (map) {
		map.on('commandstatechanged', this._onCommandStateChanged, this);
		map.uiManager.initializeSpecializedUI('text');
	},

	_onCommandStateChanged: function (e) {
		if (e.commandName === 'CompareDocumentsProperties') {
			if (e.state) {
				app.writer.compareDocumentProperties = e.state;
				// A compare that this view ran has finished: show the document with the changes
				// next to the original.
				app.dispatcher.dispatch('viewchanges-changesandoriginal');
			}
		}
	},

	_onCommandValuesMsg: function (textMsg) {
		var braceIndex = textMsg.indexOf('{');
		if (braceIndex < 0) {
			return;
		}

		var values = JSON.parse(textMsg.substring(braceIndex));
		if (!values) {
			return;
		}

		this._readInputSequence(textMsg, values);
		if (this._onVectorValues(values)) {
			return;
		}

		if (values.commandName === '.uno:AnimatedImages') {
			this._map.fire('animatedimages', { images: values.commandValues.images });
		}
		else if (values.comments && !window.mode.isInteractivePreview()) {
			values.comments.forEach(function(comment) {
				comment.id = comment.id.toString();
				comment.parent = comment.parentId.toString();
			});
			app.sectionContainer.getSectionWithName(app.CSections.CommentList.name).importComments(values.comments);
			app.map.fire('importannotations');
		}
		else if (values.redlines && values.redlines.length > 0) {
			app.sectionContainer.getSectionWithName(app.CSections.CommentList.name).importChanges(values.redlines);
		}
		else if (this._map.zotero && values.userDefinedProperties) {
			this._map.zotero.handleCustomProperty(values.userDefinedProperties);
		}
		else if (this._map.zotero && values.fields) {
			this._map.zotero.onFieldValue(values.fields);
		} else if (this._map.zotero && values.field) {
			this._map.zotero.handleFieldUnderCursor(values.field);
		} else if (this._map.zotero && values.setRefs) {
			this._map.zotero.onFieldValue(values.setRefs);
		} else if (this._map.zotero && values.setRef) {
			this._map.zotero.handleFieldUnderCursor(values.setRef);
		} else if (this._map.zotero && values.bookmarks) {
			this._map.zotero.handleBookmark(values.bookmarks);
		} else if (this._map.zotero && values.bookmark) {
			this._map.zotero.fetchCustomProperty(values.bookmark.name);
		} else if (this._map.zotero && values.sections) {
			this._map.zotero.onFieldValue(values.sections);
		} else {
			window.L.CanvasTileLayer.prototype._onCommandValuesMsg.call(this, textMsg);
		}
	},

	_shouldIgnoreServerPageSync: function () {
		return !this._map.isEditMode() && !app.file.textCursor.visible;
	},

	_onSetPartMsg: function (textMsg) {
		if (this._shouldIgnoreServerPageSync()) {
			return;
		}

		var part = parseInt(textMsg.match(/\d+/g)[0]);
		if (part !== this._currentPage) {
			this._currentPage = part;
			this._map.fire('pagenumberchanged', {
				currentPage: part,
				pages: this._pages,
				docType: this._docType
			});
		}
	},

	// The engine sends new sizes often while a document loads, and
	// each one set the scrollable width back to the page width until
	// the next comment layout. Keep the extra width beside the page:
	// the comment column and the empty strip left of a centred page.
	_setNewSize: function (/*cool.SimplePoint*/ size) {
		const layout = app.activeDocument.activeLayout;
		const oldSize = app.activeDocument.fileSize;
		const extraWidth = oldSize ? Math.max(0, layout.viewSize.x - oldSize.x) : 0;

		app.activeDocument.fileSize = size;
		layout.viewSize = new cool.SimplePoint(size.x + extraWidth, size.y);

		const commentSection = app.sectionContainer.getSectionWithName(app.CSections.CommentList.name);
		if (commentSection && !commentSection.commentsHiddenOrNotPresent())
			commentSection.layoutOnNextDraw();

		this._updateScrollLimits();
	},

	_releaseReconnectFileSize: function () {
		this._reconnectFileSize = null;
		this._reconnectFileSizeTimer = null;
		var last = this._reconnectLatestStatus;
		this._reconnectLatestStatus = null;
		if (last && (last.x !== app.activeDocument.fileSize.x || last.y !== app.activeDocument.fileSize.y))
			this._setNewSize(last);
	},

	// Takes the rectangles of the pages and the ids of the same pages, in the same order. A
	// document without page ids gives none.
	_setPageList: function (pageRectangles, pageIds) {
		app.file.writer.pageRectangleList = pageRectangles.slice(); // Copy the array.
		app.file.writer.pageIds = pageIds ? pageIds.slice() : [];
		// Pages without ids are drawn from tiles. A loaded document that goes to tiles has none
		// yet, so it asks for them.
		if (RenderManager.layoutChanged() && !RenderManager.drawsFromPrimitives() &&
			this._map._docLoaded)
			this._requestNewTiles();
		RenderManager.partListChanged();
		// Recalculate view layout so view size reflects the new pages.
		// Needed for ViewLayoutMultiPage where the viewSize setter is a no-op.
		if (app.activeDocument.activeLayout.type === 'ViewLayoutMultiPage')
			app.activeDocument.activeLayout.reset();
	},

	// The list of the pages changed. The message carries the ids and the rectangles of the
	// pages, which are taken together. The first status brings the first list, so a message
	// that comes before it is ignored.
	_onVectorPartIdsMsg: function (textMsg) {
		if (!this._documentInfo)
			return;
		const pageList = JSON.parse(textMsg.substring('vectorpartids:'.length));
		if (!Array.isArray(pageList.pageids) || !Array.isArray(pageList.pagerectangles)
			|| pageList.pageids.length !== pageList.pagerectangles.length)
			return;
		this._setPageList(pageList.pagerectangles, pageList.pageids);
		// The page list is no longer the one of the last status, so the next status is taken in
		// full, also when its text is the text of the last one.
		this._documentInfo = textMsg;
		RenderManager.update();
	},

	_onStatusMsg: function (textMsg) {
		const statusJSON = JSON.parse(textMsg.replace('status:', '').replace('statusupdate:', ''));

		// A reattached view still has its cursor in the kit.
		if (app.socket._reconnecting && !statusJSON.reattached) {
			// persist cursor position on reconnection
			// In writer, core always sends the cursor coordinates
			// of the first paragraph of the document so we want to ignore that
			// to eliminate document jumping while reconnecting
			this.persistCursorPositionInWriter = true;
			if (this.lastCursorPos) {
				// Save position to restore when we have the full layout of the document back
				this._savedCursorPos = this.lastCursorPos.clone();
			}
		}
		if (!statusJSON.width || !statusJSON.height || this._documentInfo === textMsg)
			return;

		if (statusJSON.readonly && !this._documentInfo)
			this._map.setPermission('readonly');

		// Suppress shrinking sizes during reconnect's incremental reload
		// so the view doesn't jump; timer covers real shrinks.
		if (app.socket._reconnecting && !this._reconnectFileSize && app.activeDocument.fileSize.y > 0)
			this._reconnectFileSize = app.activeDocument.fileSize.clone();
		if (this._reconnectFileSize) {
			if (this._reconnectFileSizeTimer)
				app.timerRegistry.clearTimeout(this._reconnectFileSizeTimer);
			if (statusJSON.width >= this._reconnectFileSize.x && statusJSON.height >= this._reconnectFileSize.y) {
				this._reconnectFileSize = null;
				this._reconnectFileSizeTimer = null;
			} else {
				const RECONNECT_FILE_SIZE_RELEASE_MS = 5000;
				this._reconnectLatestStatus = new cool.SimplePoint(statusJSON.width, statusJSON.height);
				this._reconnectFileSizeTimer = app.timerRegistry.setTimeout('reconnectfilesize', this._releaseReconnectFileSize.bind(this), RECONNECT_FILE_SIZE_RELEASE_MS);
			}
		}
		var sizeChanged = !this._reconnectFileSize &&
			(statusJSON.width !== app.activeDocument.fileSize.x || statusJSON.height !== app.activeDocument.fileSize.y);

		if (statusJSON.viewid !== undefined) {
			this._viewId = statusJSON.viewid;
			app.activeDocument.setActiveViewID(this._viewId);
		}

		if (statusJSON.partHasComments !== undefined && statusJSON.partHasComments !== app.activeDocument.partHasComments && !window.mode.isSmallScreenDevice()) {
			const hadValue = app.activeDocument.partHasComments !== undefined;
			app.activeDocument.partHasComments = statusJSON.partHasComments;
			// Only re-fit zoom when comment presence genuinely
			// changes (added or removed), not on the first status
			// message where it goes from undefined to a real value.
			if (hadValue)
				this._fitWidthZoom();
		}

		console.assert(this._viewId >= 0, 'Incorrect viewId received: ' + this._viewId);

		if (sizeChanged) {
			this._docType = statusJSON.type;
			this._setNewSize(new cool.SimplePoint(statusJSON.width, statusJSON.height));
		}

		this._documentInfo = textMsg;
		this._selectedPart = 0;

		const mode = (statusJSON.mode !== undefined) ? statusJSON.mode : 0;

		// Mode 2 means the changes are compared side by side. Each side shows a redline
		// render mode of its own, and the layout knows which pair is shown.
		if (mode === 2) {
			const layout = app.activeDocument.activeLayout;
			const pair = layout && layout.type === 'ViewLayoutCompareChanges' ?
				layout.pair : CompareOriginalAndCurrent;
			app.activeDocument.activeModes = [pair.left, pair.right];
		}
		else
			app.activeDocument.activeModes = [mode];

		this._parts = 1;
		if (!this._shouldIgnoreServerPageSync()) {
			this._currentPage = parseInt(statusJSON.selectedpart);
		}
		this._pages = statusJSON.partscount;
		this._setPageList(statusJSON.pagerectangles, statusJSON.pageids);

		// Restore the multi-page view the user last used for this document. The
		// server sends the remembered mode in the viewsetting: message; we apply
		// it once, now that the first status has populated pageRectangleList
		// (which ViewLayoutMultiPage needs to lay out). Reuse the dispatcher
		// toggle so the UI state, visible area and redraw all go through the
		// normal path.
		if (!this._viewModeRestored) {
			this._viewModeRestored = true;
			var notYetMultiPage = app.activeDocument.activeLayout.type !== 'ViewLayoutMultiPage';
			var havePages = app.file.writer.pageRectangleList.length > 0;
			if (app.writer.savedViewMode === 'multipage' && notYetMultiPage && havePages)
				app.dispatcher.dispatch('multipageview');
		}
		this._map.fire('pagenumberchanged', {
			currentPage: this._currentPage,
			pages: this._pages,
			docType: this._docType
		});
		RenderManager.resetPreFetching(true);

		if (this._savedCursorPos && this._savedCursorPos.center[0] <= statusJSON.width && this._savedCursorPos.center[1] <= statusJSON.height) {
			this._postMouseEvent('buttondown', this._savedCursorPos.center[0], this._savedCursorPos.center[1], 1, 1, 0);
			this._postMouseEvent('buttonup', this._savedCursorPos.center[0], this._savedCursorPos.center[1], 1, 1, 0);
			this._savedCursorPos = null;
			// The full layout is back, so put the view on the saved offset now.
			// Setting the flag makes the cursor update from the click above
			// reaffirm this offset as its scroll.
			if (this._savedScrollPos && app.activeDocument.activeLayout.type !== 'ViewLayoutMultiPage') {
				this._restoringViewScroll = true;
				app.activeDocument.activeLayout.scrollTo(this._savedScrollPos.pX1, this._savedScrollPos.pY1);
			}
		}
	},
});
