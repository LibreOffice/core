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
 * Doc state functions.
 * This file is meant to be used for setting and getting the document states.
 */

/* global app _ cool RenderManager */

window.addEventListener('load', function () {
	app.calc.cellCursor.rectangle = new cool.SimpleRectangle(0, 0, 0, 0);
	app.calc.cellCursor.address = new cool.SimplePoint(0, 0);
	app.calc.splitCoordinate = new cool.SimplePoint(0, 0);
	app.file.textCursor.rectangle = new cool.SimpleRectangle(0, 0, 0, 0);
	app.tile.size = new cool.SimplePoint(0, 0);
	app.pixelsToTwips = 15;
	app.twipsToPixels = 1 / app.pixelsToTwips;
	app.tile.size.pX = app.tile.size.pY = 256;

	// Placeholder ZoomControl so app.zoomControl is a non-null object with the
	// methods callers use before DocumentBase creates the real section. Replaced
	// in the DocumentBase constructor when a document loads.
	app.zoomControl = { zoomTo: function () {} };
});

app.getViewRectangles = function () {
	if (app.map._docLayer._splitPanesContext)
		return app.map._docLayer._splitPanesContext.getViewRectangles();
	else return [app.activeDocument.activeLayout.viewedRectangle.clone()];
};

// ToDo: _splitPanesContext should be an app variable.
app.isPointVisibleInTheDisplayedArea = function (twipsArray /* x, y */) {
	if (app.map._docLayer._splitPanesContext) {
		let rectangles = app.map._docLayer._splitPanesContext.getViewRectangles();
		for (let i = 0; i < rectangles.length; i++) {
			if (rectangles[i].containsPoint(twipsArray)) return true;
		}
		return false;
	} else {
		return app.activeDocument.activeLayout.viewedRectangle.containsPoint(
			twipsArray,
		);
	}
};

app.isXVisibleInTheDisplayedArea = function (twipsX) {
	if (app.map._docLayer._splitPanesContext) {
		let rectangles = app.map._docLayer._splitPanesContext.getViewRectangles();
		for (let i = 0; i < rectangles.length; i++) {
			if (rectangles[i].containsX(twipsX)) return true;
		}
		return false;
	} else {
		return app.activeDocument.activeLayout.viewedRectangle.containsX(twipsX);
	}
};

app.isYVisibleInTheDisplayedArea = function (twipsY) {
	if (app.map._docLayer._splitPanesContext) {
		let rectangles = app.map._docLayer._splitPanesContext.getViewRectangles();
		for (let i = 0; i < rectangles.length; i++) {
			if (rectangles[i].containsY(twipsY)) return true;
		}
		return false;
	} else {
		return app.activeDocument.activeLayout.viewedRectangle.containsY(twipsY);
	}
};

app.isRectangleVisibleInTheDisplayedArea = function (
	twipsArray /* x, y, width, height */,
) {
	if (app.map._docLayer._splitPanesContext) {
		let rectangles = app.map._docLayer._splitPanesContext.getViewRectangles();
		for (let i = 0; i < rectangles.length; i++) {
			if (rectangles[i].intersectsRectangle(twipsArray)) return true;
		}
		return false;
	} else {
		return app.activeDocument.activeLayout.viewedRectangle.intersectsRectangle(
			twipsArray,
		);
	}
};

app.isXOrdinateInFrozenPane = function (pixelX) {
	if (app.map._docLayer._splitPanesContext) {
		const splitPos = app.map._docLayer._splitPanesContext
			.getSplitPos()
			.multiplyBy(app.dpiScale);

		if (pixelX < splitPos.x && pixelX >= 0) return true;
		else return false;
	} else return false;
};

app.isYOrdinateInFrozenPane = function (pixelY) {
	if (app.map._docLayer._splitPanesContext) {
		const splitPos = app.map._docLayer._splitPanesContext
			.getSplitPos()
			.multiplyBy(app.dpiScale);

		if (pixelY < splitPos.y && pixelY >= 0) return true;
		else return false;
	} else return false;
};

app.isReadOnly = function () {
	return app.file.readOnly;
};

app.isViewModeExtension = function (extension) {
	if (app.file.viewModeExtensions && extension) {
		var extensionList = app.file.viewModeExtensions.split('|');
		return extensionList.indexOf(extension.toLowerCase()) !== -1;
	}
	return false;
};

app.getScale = function () {
	return ((app.tile.size.pX / app.tile.size.x) * 15) / app.dpiScale;
};

app.setCursorVisibility = function (visible) {
	app.file.textCursor.visible = visible;
};

app.isCommentEditingAllowed = function () {
	return app.file.editComment;
};

app.isRedlineManagementAllowed = function () {
	return app.file.allowManageRedlines;
};

// Choose the permission this client asks for when it opens a connection, and take it for now. The
// server answers with the permission of the view, which can be stricter.
app.requestPermission = function (permission) {
	app.file.requestedPermission = permission;
	app.setPermission(permission);
};

app.setPermission = function (permission) {
	app.file.permission = permission;
	if (permission === 'edit') {
		app.file.readOnly = false;
		app.file.editComment = true;
		app.file.allowManageRedlines = true;
	} else if (permission === 'readonly') {
		app.file.readOnly = true;
		app.file.editComment = false;
		app.file.allowManageRedlines = false;
	}
};

app.setCommentEditingPermission = function (isAllowed) {
	app.file.editComment = isAllowed;
};

app.setRedlineManagementAllowed = function (isAllowed) {
	app.file.allowManageRedlines = isAllowed;
};

app.getPermission = function () {
	return app.file.permission;
};

app.getFollowedViewId = function () {
	return app.following.viewId;
};

app.setFollowingOff = function () {
	app.console.debug('user following: OFF');
	app.following.mode = 'none';
	app.following.viewId = -1;
};

app.setFollowingUser = function (viewId) {
	app.console.debug('user following: USER - ' + viewId);
	app.following.mode = 'user';
	app.following.viewId = viewId;
};

app.setFollowingEditor = function (viewId = -1) {
	app.console.debug('user following: EDITOR - ' + viewId);
	app.following.mode = 'editor';
	app.following.viewId = viewId;
};

app.isFollowingOff = function () {
	return app.following.mode === 'none';
};

app.isFollowingUser = function () {
	return app.following.mode === 'user';
};

app.isFollowingEditor = function () {
	return app.following.mode === 'editor';
};

// Whether the text of a cell of a sheet is being edited.
app.isEditingCell = function () {
	const docLayer = app.map._docLayer;
	return (
		docLayer.isCalc() && !!docLayer.insertMode && app.file.textCursor.visible
	);
};

// The area that the cell cursor frames around the text of the cell being edited, or null.
app.getTextEditArea = function () {
	return app.isEditingCell() ? app.calc.cellCursor.rectangle : null;
};

// The cell cursor while it is visible, the text cursor otherwise.
app.isOwnCursorInView = function () {
	let twipsArray;
	if (app.calc.cellCursor.visible)
		twipsArray = [
			app.calc.cellCursor.rectangle.x2,
			app.calc.cellCursor.rectangle.y2,
		];
	else if (app.file.textCursor.visible)
		twipsArray = [
			app.file.textCursor.rectangle.x2,
			app.file.textCursor.rectangle.y2,
		];
	else return false;

	return app.isPointVisibleInTheDisplayedArea(twipsArray);
};

app.updateFollowingUsers = function () {
	app.console.debug('user following: update');
	var isCellCursorVisible = app.calc.cellCursor.visible;
	var isTextCursorVisible = app.file.textCursor.visible;

	if (isCellCursorVisible || isTextCursorVisible) {
		const cursorPositionInView = app.isOwnCursorInView();

		if (
			parseInt(app.getFollowedViewId()) ===
				parseInt(app.map._docLayer._viewId) &&
			!cursorPositionInView
		) {
			app.setFollowingOff();
		} else if (
			parseInt(app.getFollowedViewId()) === -1 &&
			cursorPositionInView
		) {
			app.setFollowingUser(parseInt(app.map._docLayer._viewId));
		}
	}
};

app.showAsyncDownloadError = function (response, initialMsg) {
	const reader = new FileReader();
	const timeout = 10000;
	reader.onload = function () {
		if (reader.result === 'wrong server') {
			initialMsg += _(', cluster configuration error: mis-matching serverid');
			app.map.uiManager.showSnackbar(initialMsg, '', null, timeout);
		} else {
			app.map.uiManager.showSnackbar(initialMsg, '', null, timeout);
		}
	};
	reader.readAsText(response);
};

// The tiles the browser holds, for the tests.
app.tile.count = function () {
	return RenderManager.tileCount();
};

app.calc.isRTL = function () {
	if (!app.map._docLayer || !app.map._docLayer._lastStatusJSON) return false;

	const part =
		app.map._docLayer._lastStatusJSON.parts[app.map._docLayer._selectedPart];

	if (part) return part.rtllayout !== 0;
	else return false;
};

app.setServerAuditFromCore = function (entries) {
	app.serverAudit = entries;
	app.map.fire('receivedserveraudit');
};

app.isExperimentalMode = function () {
	if (app.socket && app.socket.WSDServer && app.socket.WSDServer.Options)
		return app.socket.WSDServer.Options.indexOf('E') !== -1;
	return false;
};

app.calc.isPartHidden = function (part) {
	if (!app.map._docLayer || !app.map._docLayer._lastStatusJSON) return false;
	if (part >= app.map._docLayer._lastStatusJSON.parts.length) return false;

	return app.map._docLayer._lastStatusJSON.parts[part].visible === 0; // ToDo: Move _lastStatusJSON into docstate.ts
};

/**
 * Get the id of the sheet at an index, from the last status. Returns
 * undefined before the first status and for a sheet that has no id.
 */
app.calc.getPartId = function (part) {
	const partIds = app.calc.partIds;
	if (!partIds || !partIds[part]) return undefined;

	return partIds[part];
};

app.calc.isPartProtected = function (part) {
	if (!app.map._docLayer || !app.map._docLayer._lastStatusJSON) return false;
	if (part >= app.map._docLayer._lastStatusJSON.parts.length) return false;

	return app.map._docLayer._lastStatusJSON.parts[part].protected === 1;
};

// Returns whether a structural edit is still allowed on the given sheet
// when that sheet is protected. The edit argument is one of
// 'insertcolumns', 'insertrows', 'deletecolumns' or 'deleterows', matching
// the flags core sends in the part status. Every edit is allowed on an
// unprotected sheet. On a protected sheet an edit is allowed only when core
// marked it so; a missing flag means the edit is blocked.
app.calc.isProtectedSheetEditAllowed = function (part, edit) {
	if (!app.calc.isPartProtected(part)) return true;
	return app.map._docLayer._lastStatusJSON.parts[part][edit + 'allowed'] === 1;
};

app.calc.isPartSheetView = function (part) {
	if (!app.map._docLayer || !app.map._docLayer._lastStatusJSON) return false;
	if (part >= app.map._docLayer._lastStatusJSON.parts.length) return false;

	return app.map._docLayer._lastStatusJSON.parts[part].sheetviewid >= 0;
};

app.calc.getPartColor = function (part) {
	if (!app.map._docLayer || !app.map._docLayer._lastStatusJSON) return null;
	const parts = app.map._docLayer._lastStatusJSON.parts;
	if (part >= parts.length) return null;
	return parts[part].color || null;
};

app.calc.isSelectedPartSheetView = function () {
	if (!app.map._docLayer || !app.map._docLayer._lastStatusJSON) return false;

	return app.calc.isPartSheetView(app.map._docLayer._selectedPart);
};

// Checks if the given part is the default (base) sheet of the currently selected sheet view.
app.calc.isDefaultPartOfSelectedSheetView = function (part) {
	if (!app.map._docLayer || !app.map._docLayer._lastStatusJSON) return false;
	var selectedPart = app.map._docLayer._selectedPart;
	if (!app.calc.isPartSheetView(selectedPart)) return false;

	var parts = app.map._docLayer._lastStatusJSON.parts;
	if (part >= parts.length) return false;

	var selectedPartData = parts[selectedPart];
	return (
		selectedPartData.defaultviewhash &&
		selectedPartData.defaultviewhash === parts[part].hash
	);
};

// Returns the sheet view part index that corresponds to the given default (base) part, or -1 if none.
app.calc.getSheetViewPartForDefaultPart = function (part) {
	if (!app.map._docLayer || !app.map._docLayer._lastStatusJSON) return -1;
	var parts = app.map._docLayer._lastStatusJSON.parts;
	if (part >= parts.length) return -1;

	var partHash = parts[part].hash;
	if (!partHash) return -1;

	for (var i = 0; i < parts.length; i++) {
		if (parts[i].sheetviewid >= 0 && parts[i].defaultviewhash === partHash) {
			return i;
		}
	}

	return -1;
};

// Updates the active sheet view part based on the selected part.
app.calc.updateActiveSheetView = function (selectedPart) {
	if (!app.map._docLayer || !app.map._docLayer._lastStatusJSON) return;

	if (app.calc.isPartSheetView(selectedPart)) {
		var parts = app.map._docLayer._lastStatusJSON.parts;
		var defaultViewHash = parts[selectedPart].defaultviewhash;
		if (defaultViewHash) {
			for (var i = 0; i < parts.length; i++) {
				if (parts[i].hash === defaultViewHash) {
					app.calc.partWithActiveSheetView = i;
					return;
				}
			}
		}
	}

	// Only clear when navigating back to the default part itself.
	if (selectedPart === app.calc.partWithActiveSheetView)
		app.calc.partWithActiveSheetView = -1;
};

// Checks if the given part has an active sheet view.
app.calc.hasActiveSheetView = function (part) {
	return app.calc.partWithActiveSheetView === part;
};

app.calc.isAnyPartHidden = function () {
	if (!app.map._docLayer || !app.map._docLayer._lastStatusJSON) return false;

	for (let i = 0; i < app.map._docLayer._lastStatusJSON.parts.length; i++) {
		if (app.map._docLayer._lastStatusJSON.parts[i].visible === 0) return true;
	}
	return false;
};

app.calc.getHiddenPartCount = function () {
	if (!app.map._docLayer || !app.map._docLayer._lastStatusJSON) return 0;

	let count = 0;

	for (let i = 0; i < app.map._docLayer._lastStatusJSON.parts.length; i++) {
		if (app.map._docLayer._lastStatusJSON.parts[i].visible === 0) count++;
	}

	return count;
};

app.calc.getVisiblePartCount = function () {
	if (!app.map._docLayer || !app.map._docLayer._lastStatusJSON) return 0;

	let count = 0;

	for (let i = 0; i < app.map._docLayer._lastStatusJSON.parts.length; i++) {
		if (app.map._docLayer._lastStatusJSON.parts[i].visible === 1) count++;
	}

	return count;
};

app.calc.getHiddenPartNameArray = function () {
	if (!app.map._docLayer || !app.map._docLayer._lastStatusJSON) return [];

	let array = [];

	for (let i = 0; i < app.map._docLayer._lastStatusJSON.parts.length; i++) {
		let part = app.map._docLayer._lastStatusJSON.parts[i];
		if (part.visible === 0) array.push(part.name);
	}

	return array;
};

app.impress.isSlideHidden = function (index) {
	if (app.impress.partList) {
		if (app.impress.partList.length > index)
			return !app.impress.partList[index].visible;
		else {
			app.console.warn(
				'Index is bigger than the part count (isSlideHidden): ' + index,
			);
			return true;
		}
	} else return false;
};

app.impress.areAllSlidesHidden = function () {
	if (app.impress.partList) {
		for (let i = 0; i < app.impress.partList.length; i++) {
			if (app.impress.partList[i].visible === 1) return false;
		}
		return true;
	} else return false;
};

app.impress.getSelectedSlidesCount = function () {
	let count = 0;

	if (app.impress.partList) {
		for (let i = 0; i < app.impress.partList.length; i++) {
			if (app.impress.partList[i].selected === 1) count++;
		}
	}

	return count;
};

app.impress.getSelectedSectionName = function () {
	const sections = app.impress.sections;
	if (!sections || sections.length === 0) return null;
	if (!app.impress.partList) return null;

	const selected = [];
	for (let i = 0; i < app.impress.partList.length; i++) {
		if (app.impress.partList[i].selected === 1) selected.push(i);
	}
	if (selected.length < 2) return null;

	// The selected indices are collected in order. When their count equals a
	// section's slide count and the first and last land on the section's first
	// and last slide, the selection fills the section exactly with no gaps.
	for (let s = 0; s < sections.length; s++) {
		const start = sections[s].startIndex;
		const end = start + sections[s].slideCount - 1;
		if (
			selected.length === sections[s].slideCount &&
			selected[0] === start &&
			selected[selected.length - 1] === end
		) {
			return sections[s].name;
		}
	}
	return null;
};

app.impress.getIndexFromPart = function (part) {
	if (app.impress.partList) {
		for (let i = 0; i < app.impress.partList.length; i++) {
			if (app.impress.partList[i].part === part) return i;
		}

		app.console.warn('No part with identifier (getIndexFromPart): ' + part);

		return 0;
	} else return 0;
};

app.impress.isSlideSelected = function (index) {
	if (
		app.impress.partList &&
		index >= 0 &&
		index < app.impress.partList.length
	) {
		return app.impress.partList[index].selected === 1;
	} else return false;
};

// The index of the topmost selected slide, or -1 when no slide is selected.
app.impress.getFirstSelectedSlideIndex = function () {
	if (!app.impress.partList) return -1;
	return app.impress.partList.findIndex((part) => part && part.selected === 1);
};

// Slide import builds on the live links between documents. It needs remote
// links enabled in the server configuration and a storage that resolves the
// persistent links.
app.impress.isSlideImportSupported = function () {
	return (
		!!window.remoteLinksEnabled &&
		!!(app.map && app.map.wopi && app.map.wopi.SupportsLinkAccess)
	);
};

app.enterRAF = function () {
	if (app.map._debug) app.map._debug.enterRAF();
};

app.exitRAF = function () {
	if (app.map._debug) app.map._debug.exitRAF();
};
