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
 * Calc tile layer is used to display a spreadsheet document
 */

/* global app cool RenderManager */
/* global CellRangeMarkerSection DocumentInventory FocusCellSection SheetInventory SplitterLinesSection */
/* global LocalCellCursor CellSelectionMarkers */

window.L.CalcTileLayer = window.L.CanvasTileLayer.extend({
	options: {
		// TODO: sync these automatically from SAL_LOK_OPTIONS
		sheetGeometryDataEnabled: true,
		printTwipsMsgsEnabled: true,
		syncSplits: true, // if false, the splits/freezes are not synced with other users viewing the same sheet.
	},

	twipsToHMM: function (twips) {
		return (twips * 127 + 36) / 72;
	},

	newAnnotation: function (commentData) {
		var commentList = app.sectionContainer.getSectionWithName(app.CSections.CommentList.name).sectionProperties.commentList;
		var comment = null;

		for (var i = 0; i < commentList.length; i++) {
			if (commentList[i].sectionProperties.data.tab == this._selectedPart) {
				if (commentList[i].sectionProperties.data.cellRange.contains(app.calc.cellCursor.address.toArray())) {
					comment = commentList[i];
					break;
				}
			}
		}

		if (!comment) {
			var pixelStart = new cool.Point(app.calc.cellCursor.rectangle.pX1, app.calc.cellCursor.rectangle.pY1);
			var rangeStart = this.sheetGeometry.getCellFromPos(pixelStart, 'corepixels');
			var pixelEnd = new cool.Point(app.calc.cellCursor.rectangle.pX2 - 1, app.calc.cellCursor.rectangle.pY2 - 1);
			var rangeEnd = this.sheetGeometry.getCellFromPos(pixelEnd, 'corepixels');

			var newComment = {
				cellRange: new cool.Bounds(rangeStart, rangeEnd),
				anchorPos: app.calc.cellCursor.rectangle.toArray(),
				id: 'new',
				tab: this._selectedPart,
				dateTime: new Date().toISOString(),
				author: this._map.getViewName(this._viewId),
				threaded: commentData ? commentData.threaded : undefined,
			};

			comment = app.sectionContainer.getSectionWithName(app.CSections.CommentList.name).add(newComment);
			comment.positionCalcComment();
		}
		app.sectionContainer.getSectionWithName(app.CSections.CommentList.name).modify(comment);
		comment.focus();
	},

	beforeAdd: function (map) {
		map._addZoomLimit(this);
		map.on('zoomend', this._onZoomRowColumns, this);
		map.on('updateparts', this._onUpdateParts, this);
		map.on('splitposchanged', this.setSplitCellFromPos, this);
		map.on('commandstatechanged', this._onCommandStateChanged, this);
		map.uiManager.initializeSpecializedUI('spreadsheet');
		window.keyboard.applyOnscreenKeyboardMode();
	},

	onAdd: function (map) {
		map.addControl(window.L.control.tabs());
		window.L.CanvasTileLayer.prototype.onAdd.call(this, map);

		app.sectionContainer.addSection(new app.definitions.CellFillMarkerSection());
		app.sectionContainer.addSection(new SplitterLinesSection());

		app.calc.documentInventory = new DocumentInventory();
		this._cellRangeMarkerSection = new CellRangeMarkerSection();
		app.sectionContainer.addSection(this._cellRangeMarkerSection);

		this.reportViewOptions();

		this.insertMode = false;
		this._resetInternalState();
		this._sheetSwitch = new cool.SheetSwitchViewRestore(map);
		this._sheetGrid = true;

		if (window.prefs.getBoolean('ColumnRowHighlightEnabled', false))
			FocusCellSection.addFocusCellSection();
	},

	_resetInternalState: function() {
		this._cellSelections = Array(0);
		app.calc.cellCursor.visible = false;
		this._gotFirstCellCursor = false;
		this._lastColumn = 0; // with data
		this._lastRow = 0; // with data
		this.requestCellCursor();
	},

	_onUpdateParts: function (e) {
		if (typeof this._prevSelectedPart === 'number' && !e.source) {
			this.refreshViewData(undefined, false /* compatDataSrcOnly */, true /* sheetGeometryChanged */);
			this._switchSplitPanesContext();
		}
	},

	_onMessage: function (textMsg, img) {
		if (textMsg.startsWith('invalidateheader: column')) {
			this.refreshViewData({x: app.activeDocument.activeLayout.viewedRectangle.cX1, y: 0,
				offset: {x: undefined, y: 0}}, true /* compatDataSrcOnly */);
		} else if (textMsg.startsWith('invalidateheader: row')) {
			this.refreshViewData({x: 0, y: app.activeDocument.activeLayout.viewedRectangle.cY1,
				offset: {x: 0, y: undefined}}, true /* compatDataSrcOnly */);
		} else if (textMsg.startsWith('invalidateheader: all')) {
			this.refreshViewData({x: app.activeDocument.activeLayout.viewedRectangle.cX1, y: app.activeDocument.activeLayout.viewedRectangle.cY1,
				offset: {x: undefined, y: undefined}}, true /* compatDataSrcOnly */);
		} else if (this.options.sheetGeometryDataEnabled &&
				textMsg.startsWith('invalidatesheetgeometry:')) {
			var params = textMsg.substring('invalidatesheetgeometry:'.length).trim().split(' ');
			var flags = {};
			params.forEach(function (param) {
				flags[param] = true;
			});
			this.requestSheetGeometryData(flags);
		} else if (textMsg.startsWith('invalidatesheetinventory:')) {
			this._onInvalidateSheetInventoryMsg(textMsg);
		} else if (textMsg.startsWith('sheetinventorydelta:')) {
			this._onSheetInventoryDeltaMsg(textMsg);
		} else if (textMsg.startsWith('cellselection:')) {
			this._onCellSelectionMsg(textMsg);
		} else if (textMsg.startsWith('cellviewselection:')) {
			this._onCellViewSelectionMsg(textMsg);
		} else if (textMsg.startsWith('cellcursorstate:')) {
			this._saveMessageForReplay(textMsg);
			this._onCellCursorStateMsg(textMsg);
		} else if (textMsg.startsWith('printranges:')) {
			this._onPrintRangesMsg(textMsg);
		} else {
			window.L.CanvasTileLayer.prototype._onMessage.call(this, textMsg, img);
		}
	},

	// The styled tables or sparkline groups of a sheet changed. The selected sheet is fetched
	// again, and keeps its stored inventory until the reply replaces it; another sheet is
	// fetched when the view switches to it.
	_onInvalidateSheetInventoryMsg: function (textMsg) {
		// The message names the sheet by its id.
		const match = textMsg.match(/partId=(\S+)/);
		if (!match)
			return;

		const partId = match[1];
		if (partId === app.calc.getPartId(this._selectedPart))
			this.requestSheetInventory(this._selectedPart);
		else
			app.calc.documentInventory.clearSheet(partId);
	},

	/**
	 * The inventory of a sheet changed, and the message holds the change.
	 * The selected sheet merges it into its stored inventory, and is fetched
	 * again when it has none or the change does not fit it. Another sheet
	 * drops its stored inventory and is fetched when the view switches to it.
	 */
	_onSheetInventoryDeltaMsg: function (textMsg) {
		const delta = JSON.parse(textMsg.substring('sheetinventorydelta:'.length));
		if (!delta || typeof delta.partId !== 'string')
			return;

		// The delta names the sheet by its id.
		const partId = delta.partId;
		const part = this._selectedPart;
		if (partId !== app.calc.getPartId(part)) {
			app.calc.documentInventory.clearSheet(partId);
			return;
		}

		const inventory = app.calc.documentInventory.getSheet(partId);
		const changes = SheetInventory.deltaFromPlainObject(delta);
		if (!inventory || !inventory.merge(changes)) {
			// The sheet inventory is not stored, or the delta does not fit it.
			this.requestSheetInventory(part);
			return;
		}

		this._cellRangeMarkerSection.showTableMarkers(part);
		app.sectionContainer.requestReDraw();
	},

	reportViewOptions() {
		// Notify the engine that this view moves the cell cursor by itself.
		const debug = this._map._debug;
		if (debug && debug.localCellCursorOn)
			LocalCellCursor.reportMode(true);
	},

	// Sends the .uno:SheetInventory command for one sheet.
	requestSheetInventory: function (part) {
		app.socket.sendMessage('commandvalues command=.uno:SheetInventory?part=' + part);
	},

	// Shows the markers of a sheet if its cell ranges are stored, otherwise fetches them.
	_showSheetMarkers: function (part) {
		const partId = app.calc.getPartId(part);
		if (app.calc.documentInventory.hasSheet(partId))
			this._cellRangeMarkerSection.showTableMarkers(part);
		else
			this.requestSheetInventory(part);
	},

	/**
	 * Select the cell ranges that the engine reports, unless the client
	 * moved since.
	 */
	_onCellSelectionMsg(textMsg) {
		const selection = JSON.parse(textMsg.substring('cellselection:'.length));
		if (LocalCellCursor.isStale(selection.inputSequence))
			return;

		// A sheet switch is on its way; its own reports will follow.
		if (selection.part !== this._selectedPart)
			return;

		// The selection while a cell is edited is a text selection.
		const editing = this.insertMode && app.file.textCursor.visible;
		if (editing || !app.calc.cellCursor.visible)
			return;

		this.setCellSelection(selection.ranges);
	},

	/**
	 * Draw the cell ranges that another view selected, when that view is on
	 * the selected sheet.
	 */
	_onCellViewSelectionMsg(textMsg) {
		const selection = JSON.parse(textMsg.substring('cellviewselection:'.length));
		const viewId = parseInt(selection.viewId);
		if (viewId === this._viewId || !this._map._viewInfo[viewId])
			return;

		this._saveMessageForReplay(textMsg, viewId);

		// The sheet geometry covers only the selected sheet.
		const part = this.getIndexFromPart(selection.part);
		if (part !== this._selectedPart)
			return;

		const rawRectangles = [];
		for (const cellRange of selection.ranges) {
			const rectangle = this._cellRangeToRectangle(cellRange);
			rawRectangles.push(rectangle.toArray());
		}

		const viewMode = parseInt(selection.mode);
		const view = app.activeDocument.getView(viewId);
		view.updateSelectionRawData(viewMode, part, rawRectangles);
	},

	/**
	 * Adopt the cell cursor and the selection that the engine reports,
	 * unless the client moved since.
	 */
	_onCellCursorStateMsg(textMsg) {
		const state = JSON.parse(textMsg.substring('cellcursorstate:'.length));
		if (LocalCellCursor.isStale(state.inputSequence))
			return;

		this._adoptCellCursorState(state);
	},

	/**
	 * Adopt the cell cursor and the selection in the engine's reply to a
	 * setcellcursor, when it put them elsewhere than the client asked.
	 */
	_onCellCursorStateReply(values) {
		const inputSequence = values.inputSequence;
		if (LocalCellCursor.isStale(inputSequence))
			return;

		const state = values.commandValues;
		const correct = LocalCellCursor.isCorrection(state, inputSequence);
		LocalCellCursor.forget();
		if (!correct)
			return;

		this._adoptCellCursorState(state);
	},

	/** Put the cell cursor and the selection as specified by the engine. */
	_adoptCellCursorState(state) {
		// A sheet switch is on its way; its own reports will follow.
		if (state.part !== this._selectedPart)
			return;

		if (!state.cursor.visible) {
			this.setCellCursor(null);
			return;
		}

		const cursorCell = state.cursor.cell;
		this.setCellCursor({ col: cursorCell[0], row: cursorCell[1] });

		// The selection while a cell is edited is a text selection.
		const editing = this.insertMode && app.file.textCursor.visible;
		if (!editing)
			this.setCellSelection(state.selection);
	},

	/**
	 * Select cell ranges, each as [startCol, startRow, endCol, endRow], drawn
	 * from the sheet geometry; no ranges clear the selection.
	 */
	setCellSelection(cellRanges) {
		const rectangles = [];
		const rawRectangles = [];
		for (const cellRange of cellRanges) {
			const rectangle = this._cellRangeToRectangle(cellRange);
			rectangles.push(rectangle);
			rawRectangles.push(rectangle.toArray());
		}

		this.showTextSelection(rawRectangles);
		this._cellSelections = rectangles;
		this._refreshRowColumnHeaders();

		if (!cellRanges.length) {
			this._setCellSelectionArea(null);
			return;
		}

		const boundingRange = this._boundingCellRange(cellRanges);
		this._setCellSelectionArea(this._cellRangeToRectangle(boundingRange));
	},

	/** Get the smallest cell range that holds all the given ranges. */
	_boundingCellRange(cellRanges) {
		const boundingRange = cellRanges[0].slice();
		for (const cellRange of cellRanges) {
			boundingRange[0] = Math.min(boundingRange[0], cellRange[0]);
			boundingRange[1] = Math.min(boundingRange[1], cellRange[1]);
			boundingRange[2] = Math.max(boundingRange[2], cellRange[2]);
			boundingRange[3] = Math.max(boundingRange[3], cellRange[3]);
		}
		return boundingRange;
	},

	/**
	 * Get the rectangle of a cell range sent as [col1, row1, col2, row2], in
	 * tile twips.
	 */
	_cellRangeToRectangle(cellRange) {
		const startCell = this.sheetGeometry.getCellSimpleRectangle(cellRange[0], cellRange[1]);
		const endCell = this.sheetGeometry.getCellSimpleRectangle(cellRange[2], cellRange[3]);
		const width = endCell.x2 - startCell.x1;
		const height = endCell.y2 - startCell.y1;
		return new cool.SimpleRectangle(startCell.x1, startCell.y1, width, height);
	},

	/**
	 * Test whether the client can move the cell cursor locally.
	 */
	canMoveCellCursorHere() {
		const debug = this._map._debug;
		if (!debug || !debug.localCellCursorOn)
			// local cell cursor is not enabled
			return false;

		// The keys move the caret of a cell being edited.
		if (app.file.textCursor.visible)
			return false;

		if (!app.calc.cellCursor.visible)
			return false;

		if (app.calc.isPartProtected(this._selectedPart))
			return false;

		// If the sheet ranges haven't arrived yet, we need to fall back to
		// the engine-based handling.
		const partId = app.calc.getPartId(this._selectedPart);
		return app.calc.documentInventory.hasSheet(partId);
	},

	/** Test whether any cells are selected. */
	hasCellSelection() {
		return this._cellSelections.length > 0;
	},

	/**
	 * Test whether the client can extend the selection itself: one range
	 * at most, with the cell cursor at a corner of it, so that the other
	 * corner is the end to move.
	 */
	canExtendCellSelectionHere() {
		return this.canMoveCellCursorHere() && this._cellSelectionEnd() !== null;
	},

	/**
	 * Get the range of the merged cell that covers a cell, or of the cell
	 * alone when it is not merged.
	 */
	_mergedCellRangeAt(col, row) {
		const partId = app.calc.getPartId(this._selectedPart);
		const inventory = app.calc.documentInventory.getSheet(partId);
		const mergedCell = inventory ? inventory.getMergedCellAt(col, row) : null;
		if (mergedCell === null)
			return [col, row, col, row];

		return [mergedCell.min.x, mergedCell.min.y, mergedCell.max.x, mergedCell.max.y];
	},

	/**
	 * Move the cell cursor by numbers of visible columns and rows,
	 * stopping at the sheet edge.
	 */
	moveCellCursorHere(colSteps, rowSteps) {
		const address = app.calc.cellCursor.address;
		const cell = this._stepFromCell([address.x, address.y], colSteps, rowSteps);
		this._moveCellCursorTo(cell[0], cell[1]);
	},

	/**
	 * Step numbers of visible columns and rows from a cell, and from the
	 * edge of its merged cell when it has one, accounting for the hidden
	 * and filtered rows and columns.
	 *
	 * @returns {number[]} The cell reached, as [col, row]
	 */
	_stepFromCell(cell, colSteps, rowSteps) {
		const merged = this._mergedCellRangeAt(cell[0], cell[1]);
		let startCol = cell[0];
		if (colSteps)
			startCol = colSteps > 0 ? merged[2] : merged[0];

		let startRow = cell[1];
		if (rowSteps)
			startRow = rowSteps > 0 ? merged[3] : merged[1];

		const columns = this.sheetGeometry.getColumnsGeometry();
		const rows = this.sheetGeometry.getRowsGeometry();
		const col = this._stepSigned(columns, startCol, colSteps);
		const row = this._stepSigned(rows, startRow, rowSteps);
		return [col, row];
	},

	/**
	 * Extend the selection by numbers of visible columns and rows from its
	 * moving end, keeping the cell cursor on the anchor.
	 */
	extendCellSelectionHere(colSteps, rowSteps) {
		const end = this._cellSelectionEnd();
		if (!end)
			return;

		const cell = this._stepFromCell(end, colSteps, rowSteps);
		this._extendCellSelectionTo(cell[0], cell[1]);
	},

	/**
	 * Start selecting cells from a press at a position in core pixels: the
	 * cell cursor goes to the pressed cell, the anchor, with nothing
	 * selected. False when the client cannot move the cursor.
	 */
	selectCellsFrom(position) {
		if (!this.canMoveCellCursorHere())
			return false;

		const cell = this._cellAtPosition(position);
		this._moveCellCursorTo(cell.x, cell.y);
		return true;
	},

	/**
	 * Extend the selection from the cell cursor, the anchor, to the cell
	 * at a position in core pixels. False when the client cannot extend
	 * it.
	 */
	selectCellsTo(position) {
		if (!this.canExtendCellSelectionHere())
			return false;

		const cell = this._cellAtPosition(position);
		this._extendCellSelectionTo(cell.x, cell.y);
		return true;
	},

	/** Get the cell at a position in core pixels, as a cool.Point. */
	_cellAtPosition(position) {
		const point = new cool.Point(position.pX, position.pY);
		return this.sheetGeometry.getCellFromPos(point, 'corepixels');
	},

	/**
	 * Move the cell cursor a page of rows backward or forward, and scroll
	 * the view by as much, so the cursor keeps its place on the screen.
	 *
	 * @param direction {cool.IndexDirection} Backward for up, Forward for down
	 */
	pageCellCursorHere(direction) {
		const address = app.calc.cellCursor.address;
		const fromRow = this._pageStartRow([address.x, address.y], direction);
		const row = this._pageRowHere(fromRow, direction);
		if (row === fromRow)
			return;

		this._moveCellCursorTo(address.x, row);
	},

	/**
	 * Extend the selection a page of rows backward or forward from its
	 * moving end, and scroll the view by as much.
	 *
	 * @param direction {cool.IndexDirection} Backward for up, Forward for down
	 */
	pageCellSelectionHere(direction) {
		const end = this._cellSelectionEnd();
		if (!end)
			return;

		const fromRow = this._pageStartRow(end, direction);
		const row = this._pageRowHere(fromRow, direction);
		if (row === fromRow)
			return;

		this._extendCellSelectionTo(end[0], row);
	},

	/**
	 * Get the row to page from for a cell: the far row of its merged cell
	 * when it has one.
	 */
	_pageStartRow(cell, direction) {
		const from = this._mergedCellRangeAt(cell[0], cell[1]);
		return direction === cool.IndexDirection.Forward ? from[3] : from[1];
	},

	/**
	 * Step a page of visible rows from a row, and scroll the view by as
	 * much, so the cell on the row reached keeps its place on the screen.
	 *
	 * @returns {number} The row reached, the same row at the sheet edge
	 */
	_pageRowHere(fromRow, direction) {
		const viewRows = this.sheetGeometry.getViewRowRange();
		const pageRows = Math.max(1, viewRows.end - viewRows.start);
		const rows = this.sheetGeometry.getRowsGeometry();
		const row = this._stepVisible(rows, fromRow, direction, pageRows);
		if (row === fromRow)
			return row;

		const col = app.calc.cellCursor.address.x;
		const from = this.sheetGeometry.getCellSimpleRectangle(col, fromRow);
		const to = this.sheetGeometry.getCellSimpleRectangle(col, row);
		const layout = app.activeDocument.activeLayout;
		const viewed = layout.viewedRectangle;
		const target = new cool.SimplePoint(viewed.x1, viewed.y1 + to.y1 - from.y1);
		layout.scrollTo(target.pX, target.pY);
		return row;
	},

	/** Step a signed number of visible columns or rows. */
	_stepSigned(dimension, index, steps) {
		const direction =
			steps > 0 ? cool.IndexDirection.Forward : cool.IndexDirection.Backward;
		return this._stepVisible(dimension, index, direction, Math.abs(steps));
	},

	/**
	 * Step a number of visible columns or rows, stopping at the last one.
	 *
	 * @param dimension {SheetDimension} The columns or the rows
	 * @param index {number} The column or row to step from
	 * @param direction {cool.IndexDirection} Which way to step
	 * @param count {number} How many visible columns or rows to step
	 * @returns {number} The column or row reached
	 */
	_stepVisible(dimension, index, direction, count) {
		let result = index;
		for (let left = count; left > 0; left--) {
			const next = dimension.getNextVisibleIndex(result, direction);
			if (next < 0)
				break;

			result = next;
		}
		return result;
	},

	/**
	 * Put the cell cursor on a cell with nothing selected, and report it at
	 * rest.
	 */
	_moveCellCursorTo(col, row) {
		// Start from the first cell of the merged cell, if any.
		const target = this._mergedCellRangeAt(col, row);
		col = target[0];
		row = target[1];

		const address = app.calc.cellCursor.address;
		const selected = this.hasCellSelection();
		if (col === address.x && row === address.y && !selected)
			return;

		const cell = [col, row];
		LocalCellCursor.moved({ part: this._selectedPart, cell: cell, anchor: null });
		this.setCellCursor({ col: col, row: row });
		if (selected)
			this.setCellSelection([]); // clear the selection
	},

	/**
	 * Select the cells from the cell cursor, the anchor, to a cell, and
	 * report it at rest.
	 */
	_extendCellSelectionTo(col, row) {
		const end = this._cellSelectionEnd();
		if (!end || (col === end[0] && row === end[1]))
			return;

		const cursor = app.calc.cellCursor.address;
		const anchor = [cursor.x, cursor.y];
		const cell = [col, row];
		const part = this._selectedPart;
		let range = LocalCellCursor.rangeBetween(anchor, cell);
		const partId = app.calc.getPartId(part);
		const inventory = app.calc.documentInventory.getSheet(partId);
		if (inventory)
			range = inventory.coverMergedCells(range);
		LocalCellCursor.moved({ part: part, cell: cell, anchor: anchor });
		this.setCellSelection([range]);
		this._localCellSelection = { part: part, anchor: anchor, end: cell, range: range };
	},

	/**
	 * Get the moving end of the selection i.e. the diagonally opposite
	 * end of the anchor cell.  It equals the cell cursor position if no
	 * selection is present.
	 *
	 * @note It returns null when there is more than one selected range,
	 *     or the cursor is not at a corner.
	 */
	_cellSelectionEnd() {
		const cursor = app.calc.cellCursor.address;
		const anchor = [cursor.x, cursor.y];
		const selections = this._cellSelections;
		if (!selections.length)
			return anchor;
		if (selections.length > 1)
			return null;

		const range = this._rectangleToCellRange(selections[0]);

		// Use the end kept from the selection made on the client, when that
		// selection is still the one shown.
		const local = this._localCellSelection;
		if (local && local.part === this._selectedPart) {
			const sameAnchor = LocalCellCursor.equalArrays(local.anchor, anchor);
			const sameRange = LocalCellCursor.equalArrays(local.range, range);
			if (sameAnchor && sameRange)
				return local.end;
		}

		const anchorRange = this._mergedCellRangeAt(cursor.x, cursor.y);
		return LocalCellCursor.selectionEnd(range, anchorRange);
	},

	/** Get the cells that a rectangle in tile twips covers, as a range. */
	_rectangleToCellRange(rectangle) {
		const start = new cool.Point(rectangle.pX1, rectangle.pY1);
		const end = new cool.Point(rectangle.pX2 - 1, rectangle.pY2 - 1);
		const startCell = this.sheetGeometry.getCellFromPos(start, 'corepixels');
		const endCell = this.sheetGeometry.getCellFromPos(end, 'corepixels');
		return [startCell.x, startCell.y, endCell.x, endCell.y];
	},

	/** Convert a cell range sent as [col1, row1, col2, row2] into cool.Bounds. */
	_cellRangeToBounds(cellRange) {
		const startCell = [cellRange[0], cellRange[1]];
		const endCell = [cellRange[2], cellRange[3]];
		return new cool.Bounds(startCell, endCell);
	},

	/**
	 * Callback function to handle the responses on the SheetInventory
	 * requests.
	 */
	_onSheetInventoryMsg: function (values) {
		const source = values.commandValues;
		if (!source || typeof source.partId !== 'string')
			return;

		// The reply names the sheet by its id.
		const inventory = SheetInventory.fromPlainObject(source);
		app.calc.documentInventory.setSheet(source.partId, inventory);

		if (source.partId === app.calc.getPartId(this._selectedPart))
			this._cellRangeMarkerSection.showTableMarkers(this._selectedPart);
		app.sectionContainer.requestReDraw();
	},

	// This is used to read and parse printranges so that the next
	// canvas grid paint will show the visual indication of the print range
	// in the current sheet if any.
	_onPrintRangesMsg: function (textMsg) {
		textMsg = textMsg.substr('printranges:'.length);
		var msgData = JSON.parse(textMsg);
		if (!msgData['printranges'] || !Array.isArray(msgData['printranges']))
			return;

		if (!this._printRanges) {
			this._printRanges = [];
		}

		msgData['printranges'].forEach(function (sheetPrintRange) {
			if (typeof sheetPrintRange['sheet'] !== 'number' || !Array.isArray(sheetPrintRange['ranges'])) {
				return;
			}

			this._printRanges[sheetPrintRange['sheet']] = sheetPrintRange['ranges'];
		}, this);
	},

	_onSetPartMsg: function (textMsg) {
		var part = parseInt(textMsg.match(/\d+/g)[0]);
		if (!app.calc.isPartHidden(part)) {
			this.refreshViewData(undefined, true /* compatDataSrcOnly */, false /* sheetGeometryChanged */);
			this._replayPrintTwipsMsgAllViews('cellviewcursor');
			this._replayPrintTwipsMsgAllViews('textviewselection');
			this._replayPrintTwipsMsgAllViews('cellviewselection');
			// Hide previous tab's shown comment (if any).
			let section = app.sectionContainer.getSectionWithName(app.CSections.CommentList.name);
			if (section) {
				section.hideAllComments();
			}
			this._sheetSwitch.gotSetPart(part);
			this._showSheetMarkers(part);
			this._syncTileContainerSize();
		}
	},

	_onZoomRowColumns: function () {
		this._sendClientZoom();
		if (this.sheetGeometry) {
			this.sheetGeometry.setTileGeometryData(app.tile.size.x, app.tile.size.y,
				RenderManager.tileSize);
		}
		this._restrictDocumentSize();
		this.dontSendSplitPosToCore = true;
		this.setSplitPosFromCell();
		this.dontSendSplitPosToCore = false;
		this._map.fire('zoomchanged');
		this.refreshViewData();
		this._replayPrintTwipsMsgs(false);
		// refreshViewData above fetches the row and column headers and the sheet
		// geometry; the tiles for the new zoom are requested here.
		app.activeDocument.activeLayout.refreshTiles();
	},

	// The largest extent (in twips) the scrollable area can span: the sheet up to its last
	// column and row, and 40 CSS pixels more. A sheet whose last columns or rows are hidden
	// then shows a little empty room after its last shown cell when it is scrolled to the end.
	_scrollableSheetSize: function () {
		const size = this.sheetGeometry.getSize('tiletwips');
		const margin = Math.round(40 * app.dpiScale * app.pixelsToTwips);
		size.x += margin;
		size.y += margin;
		return size;
	},

	// The extent (in twips) the scrollable area should span: the data area plus a
	// screen of margin to scroll into, up to the size of the sheet. Null when the
	// document already spans exactly that.
	_restrictedDocumentSize: function () {
		if (this._documentSizeFrozen) {
			return null;
		}

		if (!this.sheetGeometry) {
			return null;
		}

		var maxDocSize = this._scrollableSheetSize();
		var newDocWidth = Math.min(maxDocSize.x, app.activeDocument.fileSize.x);
		var newDocHeight = Math.min(maxDocSize.y, app.activeDocument.fileSize.y);

		var lastCellPixel = this.sheetGeometry.getCellRect(this._lastColumn, this._lastRow);
		var isCalcRTL = this._map._docLayer.isCalcRTL();
		lastCellPixel = isCalcRTL ? lastCellPixel.getBottomRight() : lastCellPixel.getBottomLeft();
		var lastCellTwips = this._corePixelsToTwips(lastCellPixel);
		var mapSizeTwips = new cool.Point(app.activeDocument.activeLayout.viewedRectangle.width, app.activeDocument.activeLayout.viewedRectangle.height);
		var mapPosTwips = new cool.Point(app.activeDocument.activeLayout.viewedRectangle.x1, app.activeDocument.activeLayout.viewedRectangle.y1);

		// margin outside data area we allow to scroll
		// has to be bigger on mobile to allow scroll
		// to the next place where we extend that area
		// (allow few mobile screens down and right)
		var limitMargin = mapSizeTwips;
		if (!window.mode.isDesktop()) {
			limitMargin.x *= 8;
			limitMargin.y *= 8;
		}

		var limitWidth = mapPosTwips.x + mapSizeTwips.x < lastCellTwips.x && !this.widthShrinked;
		var limitHeight = mapPosTwips.y + mapSizeTwips.y < lastCellTwips.y && !this.heightShrinked;

		// limit to data area only (and map size for margin), up to the size of the sheet
		if (limitWidth)
			newDocWidth = Math.min(lastCellTwips.x + limitMargin.x, maxDocSize.x);

		if (limitHeight)
			newDocHeight = Math.min(lastCellTwips.y + limitMargin.y, maxDocSize.y);

		if (!limitWidth && maxDocSize.x > app.activeDocument.fileSize.x) {
			newDocWidth = Math.min(app.activeDocument.fileSize.x + mapSizeTwips.x, maxDocSize.x);
		}

		if (!limitHeight && maxDocSize.y > app.activeDocument.fileSize.y) {
			newDocHeight = Math.min(app.activeDocument.fileSize.y + mapSizeTwips.y, maxDocSize.y);
		}

		if (newDocWidth === app.activeDocument.fileSize.x &&
				newDocHeight === app.activeDocument.fileSize.y) {
			return null;
		}

		return new cool.SimplePoint(newDocWidth, newDocHeight);
	},

	_applyDocumentSize: function (size) {
		app.activeDocument.fileSize = size;
		app.activeDocument.activeLayout.viewSize = size.clone();

		// When there will be a Intern conversion, we should use CSS pixels.
		const sizePx = this._twipsToPixels(new cool.Point(size.x, size.y));
		this._docPixelSize = sizePx.clone();
		this._map.fire('scrolllimits', sizePx.clone());
	},

	_restrictDocumentSize: function () {
		const size = this._restrictedDocumentSize();
		if (!size)
			return;

		this._applyDocumentSize(size);
		this._syncTileContainerSize();
	},

	// The scrollable area only reaches the cells this view has been to, so a position
	// outside it cannot be scrolled to until the area covers it. The area grows here even
	// while the document size is frozen, because the scroll happens right away. One grow
	// to a given position does not lead to another, so the freeze is not needed for it.
	extendDocumentSizeToInclude: function (position) {
		if (!this.sheetGeometry)
			return;

		const fileSize = app.activeDocument.fileSize;
		const maxDocumentSize = this._scrollableSheetSize();

		// A frame past the position, so it can still be centered.
		const frameSize = app.activeDocument.activeLayout.frameSize;
		const newWidth = Math.min(maxDocumentSize.x, Math.max(fileSize.x, position.x + frameSize.x));
		const newHeight = Math.min(maxDocumentSize.y, Math.max(fileSize.y, position.y + frameSize.y));

		// A size waiting for the freeze to end replaces the current one, so it has to
		// cover the position as well.
		if (this._pendingDocumentSize) {
			this._pendingDocumentSize.x = Math.max(this._pendingDocumentSize.x, newWidth);
			this._pendingDocumentSize.y = Math.max(this._pendingDocumentSize.y, newHeight);
		}

		if (newWidth === fileSize.x && newHeight === fileSize.y)
			return;

		this._applyDocumentSize(new cool.SimplePoint(newWidth, newHeight));
		this._syncTileContainerSize();
	},

	// While the document size is frozen, the scrollable area does not grow or
	// shrink. A size received from the engine in the meantime is stored and
	// applied when the freeze ends.
	freezeDocumentSize: function () {
		this._documentSizeFrozen = true;
	},

	unfreezeDocumentSize: function () {
		if (!this._documentSizeFrozen)
			return;

		this._documentSizeFrozen = false;

		if (this._pendingDocumentSize) {
			this._applyDocumentSize(this._pendingDocumentSize);
			this._pendingDocumentSize = null;
			this._syncTileContainerSize();
		}
		else {
			this._restrictDocumentSize();
		}
	},

	_getCursorPosSize: function () {
		var x = -1, y = -1;
		var size = new cool.Point(0, 0);

		if (app.calc.cellCursor.visible) {
			x = app.calc.cellCursor.address.x + 1;
			y = app.calc.cellCursor.address.y + 1;

			size = { x: app.calc.cellCursor.rectangle.width, y: app.calc.cellCursor.rectangle.height };
		}

		return { curX: x, curY: y, width: size.x, height: size.y };
	},

	_hasPartsCountOrNamesChanged(lastStatusJSON, statusJSON) {
		if (!lastStatusJSON)
			return true;

		if (lastStatusJSON.parts.length !== statusJSON.parts.length)
			return true;
		else {
			for (let i = 0; i < statusJSON.parts.length; i++) {
				if (statusJSON.parts[i].name !== lastStatusJSON.parts[i].name)
					return true;
			}
			return false;
		}
	},

	_refreshPartNames(statusJSON) {
		this._partNames = [];

		for (let i = 0; i < statusJSON.parts.length; i++) {
			this._partNames.push(statusJSON.parts[i].name);
		}
	},

	// The engine's hash of the selected sheet from the last status, undefined before the
	// first status.
	_selectedPartHash: function () {
		return app.calc.partHashes ? app.calc.partHashes[this._selectedPart] : undefined;
	},

	_refreshPartHashes(statusJSON) {
		app.calc.partHashes = [];

		// The status carries the hash as a string, the form every comparison with a hash
		// from another message uses.
		for (let i = 0; i < statusJSON.parts.length; i++) {
			app.calc.partHashes.push(String(statusJSON.parts[i].hash));
		}
	},

	_refreshPartIds(statusJSON) {
		app.calc.partIds = [];

		// The id of a sheet stays with it when it moves to another index. A status without ids
		// leaves each entry empty, and such a sheet is not asked for as vector primitives.
		for (let i = 0; i < statusJSON.parts.length; i++) {
			const id = statusJSON.parts[i].id;
			app.calc.partIds.push(typeof id === 'string' ? id : '');
		}

		// What is held of each sheet as vector primitives follows the sheet to its new index.
		if (app.calc.vectorManager) app.calc.vectorManager.partIdsChanged();

		// Drop the inventory of each sheet that is gone. The engine sends no message for it.
		app.calc.documentInventory.updateSheets(app.calc.partIds);
	},

	_getMarginPropertiesForTheMap: function() {
		const rowHeaderSection = app.sectionContainer.getSectionWithName(app.CSections.RowHeader.name);
		const columnHeaderSection = app.sectionContainer.getSectionWithName(app.CSections.ColumnHeader.name);
		const rowGroupSection = app.sectionContainer.getSectionWithName(app.CSections.RowGroup.name);
		const columnGroupSection = app.sectionContainer.getSectionWithName(app.CSections.ColumnGroup.name);
		const scrollSection = app.sectionContainer.getSectionWithName(app.CSections.Scroll.name);
		const scrollBarThickness = scrollSection ? scrollSection.sectionProperties.scrollBarThickness : 0;

		const marginLeft = (rowHeaderSection ? rowHeaderSection.size[0] : 0) + (rowGroupSection ? rowGroupSection.size[0] : 0);
		const marginTop = (columnHeaderSection ? columnHeaderSection.size[1] : 0) + (columnGroupSection ? columnGroupSection.size[1] : 0);

		return { marginLeft, marginTop, scrollBarThickness };
	},

	_updateHeaderSections: function() {
		if (app.sectionContainer.doesSectionExist(app.CSections.RowHeader.name)) {
			app.sectionContainer.getSectionWithName(app.CSections.RowHeader.name)._updateCanvas();
			app.sectionContainer.getSectionWithName(app.CSections.ColumnHeader.name)._updateCanvas();
		}
	},

	// Size the layout spacers so the tiles (document-anchor) section shrinks to
	// the content when the document is smaller than the frame. We no longer
	// resize the canvas or map element here; the canvas fills the document
	// container automatically and the tiles section expands into it, stopping at
	// whichever spacer has a non-zero size. The spacer spans the full canvas on
	// its cross axis so the layout engine's hit test always finds it.
	_updateSpacerSizes: function() {
		const rightSpacer = app.sectionContainer.getSectionWithName(app.CSections.RightSpacer.name);
		const bottomSpacer = app.sectionContainer.getSectionWithName(app.CSections.BottomSpacer.name);
		if (!rightSpacer || !bottomSpacer)
			return;

		const documentContainerSize = this._getDocumentContainerSize();
		const canvasWidth = Math.round(documentContainerSize[0] * app.dpiScale);
		const canvasHeight = Math.round(documentContainerSize[1] * app.dpiScale);

		// Row/column headers, groups and the scrollbars take space the tiles
		// section cannot use.
		const { marginLeft, marginTop, scrollBarThickness } = this._getMarginPropertiesForTheMap();
		const availableWidth = canvasWidth - marginLeft - scrollBarThickness;
		const availableHeight = canvasHeight - marginTop - scrollBarThickness;

		// The scrollable area (in core pixels). Smaller than the frame => leftover.
		// On mobile in landscape with the on-screen keyboard up, the margins and the scroll bar can
		// take more space than the document container, so the available size goes negative. Clamp
		// the leftover to zero to keep the spacer sizes valid.
		const viewSize = app.activeDocument.activeLayout.viewSize;
		const leftoverX = Math.max(0, availableWidth - viewSize.pX);
		const leftoverY = Math.max(0, availableHeight - viewSize.pY);

		this.widthShrinked = leftoverX > 0;
		this.heightShrinked = leftoverY > 0;

		// In RTL Calc the content is anchored to the right edge, so the leftover
		// horizontal space (and therefore the spacer) sits on the left.
		rightSpacer.anchor = this.isCalcRTL() ? ['top', 'left'] : ['top', 'right'];

		rightSpacer.size = [leftoverX, canvasHeight];
		bottomSpacer.size = [canvasWidth, leftoverY];
	},

	_syncTileContainerSize: function() {
		// Remember the frame size across the relayout.
		const oldFrame = app.activeDocument.activeLayout.frameSize;

		// Size the spacers, then let the canvas match the document container
		// automatically: onResize(0, 0) reads the container's own size. Calc no
		// longer computes or imposes a canvas/map size here; the tiles section
		// shrinks to the content via the spacers during the relayout.
		this._updateSpacerSizes();
		app.sectionContainer.onResize(0, 0);

		// The viewed rectangle spans the visible frame (the tiles section). Now
		// that the layout has settled, rebuild it at that size from the scroll
		// position the layout holds. Nothing else maintains the viewed rectangle
		// on load/resize, so establishing it here is what makes the document draw
		// on load and after a resize.
		app.activeDocument.activeLayout.rebuildViewedRectangle();

		if (this.widthShrinked || this.heightShrinked) {
			const restrictedSize = this._restrictedDocumentSize();
			if (restrictedSize) {
				this._applyDocumentSize(restrictedSize);
				this._updateSpacerSizes();
				app.sectionContainer.onResize(0, 0);
				app.activeDocument.activeLayout.rebuildViewedRectangle();
			}
		}

		this._updateHeaderSections();

		const frame = app.activeDocument.activeLayout.frameSize;
		const widthIncreased = oldFrame.pX < frame.pX;
		const heightIncreased = oldFrame.pY < frame.pY;

		this._mobileChecksAfterResizeEvent(heightIncreased);
		this._nonDesktopChecksAfterResizeEvent(heightIncreased);

		// Keep the cell edit cursor in view after the relayout (was a map
		// 'resize' listener; folded here now that resize is map-free).
		if (app.file.textCursor.visible) this._onUpdateCursor(true /* scroll */);

		app.sectionContainer.requestReDraw();

		// A larger frame exposes area whose tiles may not be cached yet.
		if (heightIncreased || widthIncreased)
			this._map.fire('sizeincreased');
	},

	_onStatusMsg: function (textMsg) {
		console.log('DEBUG: onStatusMsg: ' + textMsg);

		const statusJSON = JSON.parse(textMsg.replace('status:', '').replace('statusupdate:', ''));

		if (statusJSON.width && statusJSON.height && this._documentInfo !== textMsg) {
			const previousStatusJSON = this._lastStatusJSON ? Object.assign({}, this._lastStatusJSON): null;
			this._lastStatusJSON = statusJSON;

			if (statusJSON.readonly && !this._documentInfo)
				this._map.setPermission('readonly');

			this._documentInfo = textMsg;

			var firstSelectedPart = (typeof this._selectedPart !== 'number');

			if (this._documentSizeFrozen) {
				this._pendingDocumentSize = new cool.SimplePoint(statusJSON.width, statusJSON.height);
			}
			else {
				this._applyDocumentSize(new cool.SimplePoint(statusJSON.width, statusJSON.height));

				if (app.map._docLoaded)
					this._syncTileContainerSize();
			}

			this._docType = statusJSON.type;
			this._parts = statusJSON.partscount;
			// The names and hashes of the sheets come first, so the check of the sheet
			// geometry below sees the sheet that is at the selected index now.
			this._refreshPartNames(statusJSON);
			this._refreshPartHashes(statusJSON);
			this._refreshPartIds(statusJSON);

			const reconnecting = app.socket._reconnecting;
			if (reconnecting) {
				// A reattached view still has its sheet, cell cursor and selection
				// in the kit.
				if (!statusJSON.reattached) {
					app.socket.sendMessage('setclientpart part=' + this._selectedPart);
					this._resetInternalState();
				}
				window.keyboard.applyOnscreenKeyboardMode();
			} else {
				// The status names the selected sheet by its part identifier,
				// the sheet index in decimal form.
				this._selectedPart = parseInt(statusJSON.selectedpart);
			}

			this._lastColumn = statusJSON.lastcolumn;
			this._lastRow = statusJSON.lastrow;

			const mode = (statusJSON.mode !== undefined) ? statusJSON.mode : 0;
			app.activeDocument.activeModes = [mode];

			if (reconnecting) {
				// The server view is a new one and the sheet may have changed while the
				// connection was down, so the whole geometry of the selected sheet is
				// fetched again. The wait for a first response starts over with it.
				this._sheetGeomFirstWait = false;
				this.requestSheetGeometryData();
			} else if (this.sheetGeometry) {
				const selectedHash = this._selectedPartHash();
				if (this.sheetGeometry.isSameSheet(selectedHash)) {
					// The selected sheet only changed its index, because a sheet before
					// it was deleted or inserted; its geometry stays as it is.
					this.sheetGeometry.setPart(this._selectedPart);
				} else if (!this.sheetGeometry.isForSheet(this._selectedPart, selectedHash)) {
					// The engine switched the sheet, or another sheet took the index of
					// the selected one, so the whole geometry of the selected sheet is
					// fetched.
					this.requestSheetGeometryData();
				}
			}

			// The engine sends the changes of the sheet inventories, but not to a view that
			// was gone. A new server view starts afresh.
			if (reconnecting)
				app.calc.documentInventory.clear();
			this._showSheetMarkers(this._selectedPart);

			this._viewId = statusJSON.viewid;
			app.activeDocument.setActiveViewID(this._viewId);

			console.assert(this._viewId >= 0, 'Incorrect viewId received: ' + this._viewId);

			this._adjustCanvasSectionsForLayoutChange();

			// if the number of parts, or order has changed then refresh comment positions
			if (this._hasPartsCountOrNamesChanged(previousStatusJSON, statusJSON))
				app.socket.sendMessage('commandvalues command=.uno:ViewAnnotationsPosition');


			this._map.fire('updateparts', {
				selectedPart: this._selectedPart,
				parts: this._parts,
				docType: this._docType,
				source: 'status',
				partNames: this._partNames
			});

			RenderManager.resetPreFetching(true);

			/*
				Side note: There is a getPrintRanges function on the core side that sends the JSON inside a printranges object.
				When we get the printranges object, we put it into another printranges object on the server side. So we have a longer path here.
			*/
			if (statusJSON.printranges && statusJSON.printranges.printranges) {
				this._printRanges = [];
				const info = statusJSON.printranges.printranges;
				for (let i = 0; i < info.length; i++)
					this._printRanges[info[i]['sheet']] = info[i]['ranges'];
			}

			if (firstSelectedPart || (previousStatusJSON && previousStatusJSON.selectedpart !== statusJSON.selectedpart))
				this._switchSplitPanesContext();

			this._map.fire('statusupdated');
		} else {
			this._adjustCanvasSectionsForLayoutChange();
		}

		var scrollSection = app.sectionContainer.getSectionWithName(app.CSections.Scroll.name);
		scrollSection.stepByStepScrolling = true;
	},

	// This initiates a selective repainting of row/col headers and
	// gridlines based on the settings of coordinatesData.offset. This
	// should be called whenever the view area changes (scrolling, panning,
	// zooming, cursor moving out of view-area etc.).  Depending on the
	// active sheet geometry data-source, it may ask core to send current
	// view area's data or the global data on geometry changes.
	refreshViewData: function (coordinatesData, compatDataSrcOnly, sheetGeometryChanged) {

		if (this.options.sheetGeometryDataEnabled && compatDataSrcOnly) {
			return;
		}
		// There are places that call this function with no arguments to indicate that the
		// command arguments should be the current map area coordinates.
		if (typeof coordinatesData != 'object') {
			coordinatesData = {};
		}

		var offset = coordinatesData.offset || {};

		var topLeftPoint = new cool.Point(coordinatesData.x, coordinatesData.y);
		// frameSize is a SimplePoint; copy its CSS pixels into a mutable Point
		// as the code below may zero a component before converting to twips.
		var frameSize = app.activeDocument.activeLayout.frameSize;
		var sizePx = new cool.Point(frameSize.cX, frameSize.cY);

		if (topLeftPoint.x === undefined) {
			topLeftPoint.x = app.activeDocument.activeLayout.viewedRectangle.cX1;
		}
		if (topLeftPoint.y === undefined) {
			topLeftPoint.y = app.activeDocument.activeLayout.viewedRectangle.cY1;
		}

		var updateRows = true;
		var updateCols = true;

		if (offset.x === 0) {
			updateCols = false;
			if (!this.options.sheetGeometryDataEnabled) {
				topLeftPoint.x = -1;
				sizePx.x = 0;
			}
		}
		if (offset.y === 0) {
			updateRows = false;
			if (!this.options.sheetGeometryDataEnabled) {
				topLeftPoint.y = -1;
				sizePx.y = 0;
			}
		}

		var pos = this._pixelsToTwips(topLeftPoint);
		var size = this._pixelsToTwips(sizePx);

		if (!this.options.sheetGeometryDataEnabled) {
			this.requestViewRowColumnData(pos, size);
			return;
		}

		if (sheetGeometryChanged || !this.sheetGeometry) {
			this.requestSheetGeometryData(
				{columns: updateCols, rows: updateRows});
			return;
		}

		if (this.sheetGeometry) {
			this.sheetGeometry.setViewArea(pos, size);
			this._updateHeadersGridLines(undefined, updateCols, updateRows);
		}
	},

	// This send .uno:ViewRowColumnHeaders command to core with the new view coordinates (tile-twips).
	requestViewRowColumnData: function (pos, size) {

		var payload = 'commandvalues command=.uno:ViewRowColumnHeaders?x=' + Math.round(pos.x) + '&y=' + Math.round(pos.y) +
			'&width=' + Math.round(size.x) + '&height=' + Math.round(size.y);

		app.socket.sendMessage(payload);
	},

	// sends the .uno:SheetGeometryData command optionally with arguments.
	requestSheetGeometryData: function (flags) {
		if (!this.sheetGeometry) {
			// Suppress multiple requests at document load, till we get a response.
			if (this._sheetGeomFirstWait === true) {
				return;
			}
			this._sheetGeomFirstWait = true;
		}
		var unoCmd = '.uno:SheetGeometryData';
		var haveArgs = (typeof flags == 'object' &&
			(flags.columns === true || flags.rows === true || flags.all === true));
		var payload = 'commandvalues command=' + unoCmd;

		if (haveArgs) {
			var argList = [];
			var both = (flags.all === true);
			if (both || flags.columns === true) {
				argList.push('columns=1');
			}
			if (both || flags.rows === true) {
				argList.push('rows=1');
			}

			var dataTypeFlagNames = ['sizes', 'hidden', 'filtered', 'groups'];
			var dataTypesPresent = false;
			dataTypeFlagNames.forEach(function (name) {
				if (flags[name] === true) {
					argList.push(name + '=1');
					dataTypesPresent = true;
				}
			});

			if (!dataTypesPresent) {
				dataTypeFlagNames.forEach(function (name) {
					argList.push(name + '=1');
				});
			}

			payload += '?' + argList.join('&');
		}

		app.socket.sendMessage(payload);
	},

	// Sends a notification to the row/col header and gridline controls that
	// they need repainting.
	// viewAreaData is the parsed .uno:ViewRowColumnHeaders JSON if that source is used.
	// else it should be undefined.
	_updateHeadersGridLines: function (viewAreaData, updateCols, updateRows) {
		this._map.fire('viewrowcolumnheaders', {
			data: viewAreaData,
			updaterows: updateRows,
			updatecolumns: updateCols,
			cursor: this._getCursorPosSize(),
			context: this
		});
	},

	// Returns true if a group section was added.
	_addRemoveGroupSections: function () {
		let added = false;

		// If there are row and column groups at the same time, add CornerGroup section.
		if (this.sheetGeometry._rows._outlines._outlines.length > 0 && this.sheetGeometry._columns._outlines._outlines.length > 0) {
			if (!app.sectionContainer.doesSectionExist(app.CSections.CornerGroup.name)) {
				app.sectionContainer.addSection(new cool.CornerGroup());
				added = true;
			}
		}
		else { // If not, remove CornerGroup section.
			app.sectionContainer.removeSection(app.CSections.CornerGroup.name);
		}

		// If there are row groups, add RowGroup section.
		if (this.sheetGeometry._rows._outlines._outlines.length > 0) {
			if (!app.sectionContainer.doesSectionExist(app.CSections.RowGroup.name)) {
				app.sectionContainer.addSection(new cool.RowGroup());
				added = true;
			}
		}
		else { // If not, remove RowGroup section.
			app.sectionContainer.removeSection(app.CSections.RowGroup.name);
		}

		// If there are column groups, add ColumnGroup section.
		if (this.sheetGeometry._columns._outlines._outlines.length > 0) {
			if (!app.sectionContainer.doesSectionExist(app.CSections.ColumnGroup.name)) {
				app.sectionContainer.addSection(new cool.ColumnGroup());
				app.sectionContainer.canvas.style.border = '1px solid darkgrey';
				added = true;
			}
		}
		else { // If not, remove ColumnGroup section.
			app.sectionContainer.removeSection(app.CSections.ColumnGroup.name);
			app.sectionContainer.canvas.style.border = '0px solid darkgrey';
		}

		return added;
	},

	_setAnchor: function(name, section, value) {
		if (!section) {
			console.debug('_setAnchor: no section found: "' + name + '"');
			return;
		}

		section.anchor = value;
	},

	// A new group section starts with left-to-right anchors. On a right-to-left sheet the
	// right-to-left anchors are set again when groupSectionAdded is true.
	_adjustCanvasSectionsForLayoutChange: function (groupSectionAdded) {
		var sheetIsRTL = app.calc.isRTL();
		if (sheetIsRTL && (this._layoutIsRTL !== true || groupSectionAdded)) {
			console.log('debug: in LTR -> RTL canvas section adjustments');
			var sectionContainer = app.sectionContainer;

			var tilesSection = sectionContainer.getSectionWithName(app.CSections.Tiles.name);
			var rowHeaderSection = sectionContainer.getSectionWithName(app.CSections.RowHeader.name);
			var columnHeaderSection = sectionContainer.getSectionWithName(app.CSections.ColumnHeader.name);
			var cornerHeaderSection = sectionContainer.getSectionWithName(app.CSections.CornerHeader.name);
			var columnGroupSection = sectionContainer.getSectionWithName(app.CSections.ColumnGroup.name);
			var rowGroupSection = sectionContainer.getSectionWithName(app.CSections.RowGroup.name);
			var cornerGroupSection = sectionContainer.getSectionWithName(app.CSections.CornerGroup.name);
			// Scroll section covers the entire document area, and needs RTL adjustments internally.

			this._setAnchor('cornerGroupSection', cornerGroupSection, ['top', 'right']);

			this._setAnchor('rowGroupSection', rowGroupSection,
				[[app.CSections.CornerGroup.name, 'bottom', 'top'], 'right']);

			this._setAnchor('columnGroupSection', columnGroupSection,
				['top', [app.CSections.CornerGroup.name, '-left', 'right']]);

			this._setAnchor('cornerHeaderSection', cornerHeaderSection,
				[[app.CSections.ColumnGroup.name, 'bottom', 'top'], [app.CSections.RowGroup.name, '-left', 'right']]);

			this._setAnchor('rowHeaderSection', rowHeaderSection,
				[[app.CSections.CornerHeader.name, 'bottom', 'top'], [app.CSections.RowGroup.name, '-left', 'right']]);

			this._setAnchor('columnHeaderSection', columnHeaderSection,
				[[app.CSections.ColumnGroup.name, 'bottom', 'top'], [app.CSections.CornerHeader.name, '-left', 'right']]);
			if (columnHeaderSection) columnHeaderSection.expand = ['left'];

			this._setAnchor('tilesSection', tilesSection,
				[[app.CSections.ColumnHeader.name, 'bottom', 'top'], [app.CSections.RowHeader.name, '-left', 'right']]);

			// Do not set layoutIsRtl to true prematurely. If set before all sections are defined
			// (e.g., during load with onStatusMsg), some sections may not update to their correct positions.
			// Ensure all sections are adjusted first, then set layoutIsRtl to true to show that they have moved.
			if (rowHeaderSection)
				this._layoutIsRTL = true;

			sectionContainer.reNewAllSections(true);
			this._syncTileContainerSize();

		} else if (!sheetIsRTL && this._layoutIsRTL === true) {

			console.log('debug: in RTL -> LTR canvas section adjustments');
			var sectionContainer = app.sectionContainer;

			var tilesSection = sectionContainer.getSectionWithName(app.CSections.Tiles.name);
			var rowHeaderSection = sectionContainer.getSectionWithName(app.CSections.RowHeader.name);
			var columnHeaderSection = sectionContainer.getSectionWithName(app.CSections.ColumnHeader.name);
			var cornerHeaderSection = sectionContainer.getSectionWithName(app.CSections.CornerHeader.name);
			var columnGroupSection = sectionContainer.getSectionWithName(app.CSections.ColumnGroup.name);
			var rowGroupSection = sectionContainer.getSectionWithName(app.CSections.RowGroup.name);
			var cornerGroupSection = sectionContainer.getSectionWithName(app.CSections.CornerGroup.name);

			if (cornerGroupSection) {
				cornerGroupSection.anchor = ['top', 'left'];
			}

			if (rowGroupSection) {
				rowGroupSection.anchor = [[app.CSections.CornerGroup.name, 'bottom', 'top'], 'left'];
			}

			if (columnGroupSection) {
				columnGroupSection.anchor = ['top', [app.CSections.CornerGroup.name, 'right', 'left']];
			}

			cornerHeaderSection.anchor = [[app.CSections.ColumnGroup.name, 'bottom', 'top'], [app.CSections.RowGroup.name, 'right', 'left']];

			rowHeaderSection.anchor = [[app.CSections.CornerHeader.name, 'bottom', 'top'], [app.CSections.RowGroup.name, 'right', 'left']];

			columnHeaderSection.anchor = [[app.CSections.ColumnGroup.name, 'bottom', 'top'], [app.CSections.CornerHeader.name, 'right', 'left']];
			columnHeaderSection.expand = ['right'];

			if (rowHeaderSection)
				this._layoutIsRTL = false;

			tilesSection.anchor = [[app.CSections.ColumnHeader.name, 'bottom', 'top'], [app.CSections.RowHeader.name, 'right', 'left']];

			sectionContainer.reNewAllSections(true);
			this._syncTileContainerSize();
		}
	},

	_handleSheetGeometryDataMsg: function (jsonMsgObj, differentSheet) {
		// When an autofilter change is incoming, remember which row sits at
		// the top of the view right now, so we can keep it there after the
		// geometry update. The cached view range is only refreshed on header
		// updates, not on every scroll, so read the row from the live scroll
		// position against the current (pre-update) geometry instead.
		let autoFilterAnchorRow = -1;
		if (this.sheetGeometry && this.sheetGeometry.autoFilterChanged) {
			this.sheetGeometry.setViewArea(
				new cool.Point(app.activeDocument.activeLayout.viewedRectangle.x1, app.activeDocument.activeLayout.viewedRectangle.y1),
				new cool.Point(app.activeDocument.activeLayout.viewedRectangle.width, app.activeDocument.activeLayout.viewedRectangle.height));
			autoFilterAnchorRow = this.sheetGeometry.getViewRowRange().start;
		}

		if (!this.sheetGeometry) {
			this._sheetGeomFirstWait = false;
			this.sheetGeometry = new cool.SheetGeometry(jsonMsgObj,
				app.tile.size.x, app.tile.size.y,
				RenderManager.tileSize, this._selectedPart, this._selectedPartHash());

			app.sectionContainer.addSection(new cool.CornerHeader());
			app.sectionContainer.addSection(new app.definitions.rowHeader());
			app.sectionContainer.addSection(new app.definitions.columnHeader());
		}
		else {
			this.sheetGeometry.update(jsonMsgObj, /* checkCompleteness */ false, this._selectedPart,
				this._selectedPartHash());
		}

		this._replayPrintTwipsMsgs(differentSheet);

		if (this.sheetGeometry.autoFilterChanged) {
			this.sheetGeometry.autoFilterChanged = false;
			const targetData = this.sheetGeometry.getRowsGeometry().getElementData(autoFilterAnchorRow);
			if (targetData) {
				app.activeDocument.activeLayout.scrollTo(
					app.activeDocument.activeLayout.viewedRectangle.pX1,
					targetData.startpos);
			}
		} else {
			this.sheetGeometry.setViewArea(
				new cool.Point(app.activeDocument.activeLayout.viewedRectangle.x1, app.activeDocument.activeLayout.viewedRectangle.y1),
				new cool.Point(app.activeDocument.activeLayout.viewedRectangle.width, app.activeDocument.activeLayout.viewedRectangle.height));
		}

		const groupSectionAdded = this._addRemoveGroupSections();

		console.log('debug: got sheetGeometry: this._rtlParts = ' + this._rtlParts + ' this._selectedPart = ' + this._selectedPart);

		this._adjustCanvasSectionsForLayoutChange(groupSectionAdded);

		this._updateHeadersGridLines(undefined, true /* updateCols */,
			true /* updateRows */);

		this.dontSendSplitPosToCore = true;
		this.setSplitPosFromCell();
		this.dontSendSplitPosToCore = false;

		app.sectionContainer.reNewAllSections(true);
		this._syncTileContainerSize();

		this._map.fire('sheetgeometrychanged');
	},

	// Calculates the split position in (core-pixels) from the split-cell.
	setSplitPosFromCell: function (forceSplittersUpdate) {
		if (!this.sheetGeometry || !this._splitPanesContext) {
			return;
		}

		this._splitPanesContext.setSplitPosFromCell(forceSplittersUpdate);
	},

	// Calculates the split-cell from the split position in (core-pixels).
	setSplitCellFromPos: function () {

		if (!this.sheetGeometry || !this._splitPanesContext) {
			return;
		}

		this._splitPanesContext.setSplitCellFromPos();
	},

	_switchSplitPanesContext: function () {

		if (!this.hasSplitPanesSupport()) {
			return;
		}

		if (!this._splitPaneCache) {
			this._splitPaneCache = {};
		}

		window.app.console.assert(typeof this._selectedPart === 'number', 'invalid selectedPart');

		var spContext = this._splitPaneCache[this._selectedPart];
		if (!spContext) {
			spContext = new cool.CalcSplitPanesContext(this);
			this._splitPaneCache[this._selectedPart] = spContext;
		}

		this._splitPanesContext = spContext;
		if (this.sheetGeometry) {
			// Force update of the splitter lines.
			this.setSplitPosFromCell(true);
		}

		var splitPos = spContext.getSplitPos();
		app.calc.splitCoordinate.pX = Math.round(splitPos.x * app.dpiScale);
		app.calc.splitCoordinate.pY = Math.round(splitPos.y * app.dpiScale);
	},

	_onRowColSelCount: function (state) {
		if (state.trim() !== '') {
			var rowCount = parseInt(state.split(', ')[0].trim().split(' ')[0].replace(',', '').replace(',', ''));
			var columnCount = parseInt(state.split(', ')[1].trim().split(' ')[0].replace(',', '').replace(',', ''));
			if (rowCount === app.calc.maxRowCount)
				this._map.wholeColumnSelected = true;
			else
				this._map.wholeColumnSelected = false;

			if (columnCount === app.calc.maxColumnCount)
				this._map.wholeRowSelected = true;
			else
				this._map.wholeRowSelected = false;
		}
		else {
			this._map.wholeColumnSelected = false;
			this._map.wholeRowSelected = false;
		}
	},

	_onCommandStateChanged: function (e) {

		if (e.commandName === '.uno:FreezePanesColumn') {
			this._onSplitStateChanged(e, true /* isSplitCol */);
		}
		else if (e.commandName === '.uno:FreezePanesRow') {
			this._onSplitStateChanged(e, false /* isSplitCol */);
		}
		else if (e.commandName === '.uno:RowColSelCount') {
			// We also call the function when state is empty, because row/column variables should be set.
			if (e.state.trim() === '' || e.state.startsWith('Selected'))
				this._onRowColSelCount(e.state.replace('Selected:', '').replace('row', '').replace('column', '').replace('s', ''));
		}
		else if (e.commandName === '.uno:InsertMode') {
			/* If we get textselection message from core:
				When insertMode is active:  User is selecting some text.
				When insertMode is passive: User is selecting cells.
			*/
			this.insertMode = e.state.trim() === '' ? false: true;
			if (!this.insertMode) {
				app.setCursorVisibility(false);
				CellSelectionMarkers.update();
				const cellFillMarker = app.sectionContainer.getSectionWithName(
					app.CSections.CellFillMarker.name,
				);
				cellFillMarker.setShowSection(null);
				if (this._map._docLayer._cursorMarker)
					this._map._docLayer._cursorMarker.remove();

				var grid = document.getElementById('document-canvas');
				grid.classList.add('spreadsheet-cursor');
				grid.style.cursor = '';
			}
		}
		else if (e.commandName === '.uno:ToggleSheetGrid') {
			let trimmedState = e.state.trim();
			// Disabled mean we don't change the sheet grid state.
			if (trimmedState != 'disabled') {
				let newState = trimmedState === 'true';
				if (this._sheetGrid != newState) {
					this._sheetGrid = newState;
					app.sectionContainer.requestReDraw();
				}
			}
		}
		else if (e.commandName === 'AutoFilterInfo') {
			app.calc.filterPopupCell = { 'popupId': e.state.popupId, 'row': e.state.row, 'column': e.state.column };
		}
		else if (e.commandName === 'AutoFilterChange')
		{
			this.sheetGeometry.autoFilterChanged = true;
		}
		else if (e.commandName === 'PivotTableFilterInfo') {
			app.calc.filterPopupCell = { 'popupId': e.state.popupId, 'row': e.state.row, 'column': e.state.column };
		}
		else if (e.commandName === 'CellRangeMarker') {
			if (!LocalCellCursor.isStale(e.inputSequence))
				this._onCellRangeMarkerMsg(e.state);
		}
		else if (e.commandName === 'CellFormulaError') {
			this._onCellFormulaError(e.state);
		}
	},

	// Cells the engine wants marked out. A kind of marker owns the ranges under its name, each
	// given as "startColumn, startRow, endColumn, endRow". No ranges clears the kind.
	_onCellRangeMarkerMsg: function (state) {
		if (!state || !state.name)
			return;

		if (!state.cellRanges || !state.cellRanges.length) {
			this._cellRangeMarkerSection.clearMarkers(state.name);
			return;
		}

		const cellRanges = state.cellRanges.map(function (cellRange) {
			return this._cellRangeToBounds(cellRange);
		}, this);

		this._cellRangeMarkerSection.setMarkers(state.name, cellRanges, state.part, {
			color: state.color ? '#' + state.color : undefined,
			dashed: state.dashed,
			fillOpacity: state.fillOpacity,
			handleCommand: state.handleCommand });
	},

	_onSplitStateChanged: function (e, isSplitCol) {
		if (!this._splitPanesContext) {
			return;
		}

		if (!this._splitCellState) {
			this._splitCellState = new cool.Point(-1, -1);
		}

		if (!e.state || e.state.length === 0) {
			window.app.console.warn('Empty argument for ' + e.commandName);
			return;
		}

		var values = e.state.split('/');
		var newSplitIndex = Math.floor(parseInt(values[0]));
		window.app.console.assert(!isNaN(newSplitIndex) && newSplitIndex >= 0, 'invalid argument for ' + e.commandName);

		// This stores the current split-cell state of core, so this should not be modified.
		this._splitCellState[isSplitCol ? 'x' : 'y'] = newSplitIndex;

		if (!this.options.syncSplits) {
			return;
		}

		var changed = isSplitCol ? this._splitPanesContext.setSplitCol(newSplitIndex) :
			this._splitPanesContext.setSplitRow(newSplitIndex);

		if (changed) {
			// newSplitIndex just came from core, so it is already authoritative. Converting
			// it to a pixel position and back to an index (as setSplitPosFromCell() does) can
			// round to a different index at an exact span boundary (e.g. right after a run of
			// hidden columns), and re-sending that rounded index would overwrite the correct
			// one core just told us about.
			this.dontSendSplitPosToCore = true;
			this.setSplitPosFromCell();
			this.dontSendSplitPosToCore = false;
		}
	},

	sendSplitIndex: function (newSplitIndex, isSplitCol) {

		if (!this._map.isEditMode() || !this._splitCellState || !this.options.syncSplits) {
			return false;
		}

		var splitColState = this._splitCellState.x;
		var splitRowState = this._splitCellState.y;
		if (splitColState === -1 || splitRowState === -1) {
			// Did not get the 'first' FreezePanesColumn/FreezePanesRow messages from core yet.
			return false;
		}

		var currentState = isSplitCol ? splitColState : splitRowState;
		if (currentState === newSplitIndex) {
			return false;
		}

		var unoName = isSplitCol ? 'FreezePanesColumn' : 'FreezePanesRow';
		var command = {};
		command['Index'] = {
			type: 'int32',
			value: newSplitIndex
		};

		this._map.sendUnoCommand('.uno:' + unoName, command);
		return true;
	},

	_onCommandValuesMsg: function (textMsg) {
		var jsonIdx = textMsg.indexOf('{');
		if (jsonIdx === -1)
			return;

		var values = JSON.parse(textMsg.substring(jsonIdx));
		if (!values) {
			return;
		}

		// A vector-drawn sheet receives its content here.
		if (values.docType === 'spreadsheet' &&
			(values.type === 'vectorprimitives' || values.type === 'vectorprimitivesdelta')) {
			this._readInputSequence(textMsg, values);
			// An answer that comes after the view went back to tiles is dropped.
			const calcVectorManager = RenderManager.calcVectorManager();
			if (calcVectorManager) calcVectorManager.handleVectorPrimitives(values);
			return;
		}
		var comment;
		if (values.commandName === '.uno:ViewRowColumnHeaders') {
			this._updateHeadersGridLines(values);

		} else if (values.commandName === '.uno:SheetInventory') {
			this._onSheetInventoryMsg(values);

		} else if (values.commandName === '.uno:CellCursorState') {
			this._readInputSequence(textMsg, values);
			this._onCellCursorStateReply(values);

		} else if (values.commandName === '.uno:SheetGeometryData') {
			var selectedHash = this._selectedPartHash();
			if (values.hash !== undefined && selectedHash !== undefined &&
				String(values.hash) !== String(selectedHash)) {
				// The reply describes the sheet the server view showed when it answered,
				// and the sheets changed since, so the selected sheet is asked for again.
				this._sheetGeomFirstWait = false;
				this.requestSheetGeometryData();
				return;
			}
			var differentSheet = this.sheetGeometry === undefined || this._selectedPart !== this.sheetGeometry.getPart();
			// duplicate sheet-geometry for same sheet triggers replay of other messages that
			// disrupt the view restore during sheet switch.
			if (this._oldSheetGeomMsg === textMsg && !differentSheet)
				return;

			this._oldSheetGeomMsg = textMsg;
			this._handleSheetGeometryDataMsg(values, differentSheet);
			this._syncTileContainerSize();
		} else if (values.comments && !window.mode.isInteractivePreview()) {
			values.comments.forEach(function(comment) {
				comment.id = String(comment.id);
			});
			app.sectionContainer.getSectionWithName(app.CSections.CommentList.name).importComments(values.comments);
		} else if (values.commentsPos && !window.mode.isInteractivePreview()) {
			var section = app.sectionContainer.getSectionWithName(app.CSections.CommentList.name);
			// invalidate all comments
			section.sectionProperties.commentList.forEach(function (comment) {
				comment.valid = false;
			});
			for (var index in values.commentsPos) {
				comment = values.commentsPos[index];
				var commentObject = section.getComment(String(comment.id));
				if (commentObject) {
					if (commentObject.sectionProperties.data.tab !== comment.tab) {
						// tabs can be moved around and we need to update the tab because the id is still valid.
						commentObject.sectionProperties.data.tab = comment.tab;
					}
					commentObject.valid = true;

					// turn cell range string into Bounds
					commentObject.sectionProperties.data.cellRange = this._parseCellRange(comment.cellRange);

				}
			}

			section.onCommentsDataUpdate();

		} else {
			window.L.CanvasTileLayer.prototype._onCommandValuesMsg.call(this, textMsg);
		}
	},

	_onTextSelectionMsg: function (textMsg) {
		window.L.CanvasTileLayer.prototype._onTextSelectionMsg.call(this, textMsg);
		// If this is a cellSelection message, user shouldn't be editing a cell. Below check is for ensuring that.
		if ((this.insertMode === false || app.file.textCursor.visible === false) && app.calc.cellCursor.visible) {
			// When insertMode is false, this is a cell selection message.
			textMsg = textMsg.replace('textselection:', '').trim();
			if (textMsg !== 'EMPTY' && textMsg !== '') {
				this._cellSelections = this._getRawRectangles(textMsg);

				this._cellSelections = this._cellSelections.map(function(element) {
					return new cool.SimpleRectangle(element[0], element[1], element[2], element[3]);
				});
			}
			else {
				this._cellSelections = Array(0);
			}
			this._refreshRowColumnHeaders();
		}
	},

	allowDrawing: function () {
		// Drawing is disabled from CalcTileLayer construction, enable it now.
		this._gotFirstCellCursor = true;
	},

	setCellCursor(cell) {
		if (cell && !cell.area) {
			const cellRange = this._mergedCellRangeAt(cell.col, cell.row);
			cell.area = this._cellRangeToRectangle(cellRange);
		}

		window.L.CanvasTileLayer.prototype.setCellCursor.call(this, cell);
		this._refreshRowColumnHeaders();
		if (!this._gotFirstCellCursor) {
			this.allowDrawing();
			RenderManager.update();
			this.enableDrawing();
		}
	},

	_getEditCursorRectangle: function (msgObj) {

		if (!this.options.printTwipsMsgsEnabled || !this.sheetGeometry ||
			!Object.prototype.hasOwnProperty.call(msgObj, 'relrect') || !Object.prototype.hasOwnProperty.call(msgObj, 'refpoint')) {
			// 1) non-print-twips messaging mode OR
			// 2) the edit-cursor belongs to draw/chart objects.
			var rectangle = window.L.CanvasTileLayer.prototype._getEditCursorRectangle.call(this, msgObj);
			return this._placedLikeItsObject(rectangle, msgObj.object);
		}

		if (typeof msgObj !== 'object') {
			window.app.console.error('invalid edit cursor message');
			return undefined;
		}

		var relrect = cool.Bounds.parse(msgObj.relrect);
		var refpoint = cool.Point.parse(msgObj.refpoint);
		refpoint = this.sheetGeometry.getTileTwipsPointFromPrint(refpoint);
		return relrect.add(refpoint);
	},

	// In a view of vectors an object of the sheet stands where the shown geometry puts its anchor,
	// and so does the text edited in it. A caret in that text comes in print twips, so it takes
	// the placing of its object too.
	_placedLikeItsObject: function (rectangle, objectId) {
		var calcVectorManager = RenderManager.calcVectorManager();
		if (!rectangle || !calcVectorManager)
			return rectangle;
		var part = this._selectedPart;
		return cool.calcPlacedCaret(rectangle, objectId, function (id) {
			return calcVectorManager.objectPlacingOf(part, id);
		});
	},

	_getTextSelectionRectangles: function (textMsg) {

		if (!this.options.printTwipsMsgsEnabled || !this.sheetGeometry) {
			return window.L.CanvasTileLayer.prototype._getTextSelectionRectangles.call(this, textMsg);
		}

		if (typeof textMsg !== 'string') {
			window.app.console.error('invalid text selection message');
			return [];
		}

		var refpointDelim = '::';
		var delimIndex = textMsg.indexOf(refpointDelim);
		if (delimIndex === -1) {
			// No refpoint information available, treat it as cell-range selection rectangle.
			var rangeRectArray = cool.Bounds.parseArray(textMsg);
			rangeRectArray = rangeRectArray.map(function (rect) {
				return this._convertToTileTwipsSheetArea(rect);
			}, this);
			return rangeRectArray;
		}

		var refpoint = cool.Point.parse(textMsg.substring(delimIndex + refpointDelim.length));
		refpoint = this.sheetGeometry.getTileTwipsPointFromPrint(refpoint);

		var rectArray = cool.Bounds.parseArray(textMsg.substring(0, delimIndex));
		rectArray.forEach(function (rect) {
			rect._add(refpoint); // compute absolute coordinates and update in-place.
		});

		return rectArray;
	},

	getSnapDocPosX: function (docPosX, unit) {
		if (!this.options.sheetGeometryDataEnabled) {
			return docPosX;
		}

		unit = unit || 'corepixels';

		return this.sheetGeometry.getSnapDocPosX(docPosX, unit);
	},

	getSnapDocPosY: function (docPosY, unit) {
		if (!this.options.sheetGeometryDataEnabled) {
			return docPosY;
		}

		unit = unit || 'corepixels';

		return this.sheetGeometry.getSnapDocPosY(docPosY, unit);
	},

	getSplitPanesContext: function () {
		if (!this.hasSplitPanesSupport()) {
			return undefined;
		}

		return this._splitPanesContext;
	},

	getMaxDocSize: function () {

		if (this.sheetGeometry) {
			return this.sheetGeometry.getSize('corepixels');
		}

		return this._twipsToPixels(new cool.Point(app.activeDocument.fileSize.x, app.activeDocument.fileSize.y));
	},

	// Scroll by the smallest amount that brings the whole cell cursor inside one of the
	// view panes. The view stays where it is when the cell cursor is already visible.
	_scrollCellCursorIntoView: function () {
		const scroll = this._calculateScrollForNewCellCursor();
		if (scroll.x !== 0 || scroll.y !== 0) {
			scroll.x += app.activeDocument.activeLayout.viewedRectangle.x1;
			scroll.y += app.activeDocument.activeLayout.viewedRectangle.y1;
			app.activeDocument.activeLayout.scrollTo(scroll.pX, scroll.pY);
		}
	},

	_calculateScrollForNewCellCursor: function () {
		var scroll = new cool.SimplePoint(0, 0);

		if (!app.calc.cellCursor.visible) {
			return scroll;
		}

		let paneRectangles = app.getViewRectangles(); // SimpleRectangle array.

		// A1 sits inside the frozen pane whenever a row and/or column is frozen, so it
		// always looks "contained" there below, even when the scrollable pane past the
		// freeze is left showing a stale position from before the cursor moved there.
		// Only force that pane back to the top for an explicit Ctrl+Home: plain
		// navigation (e.g. paging up) can also land the cursor on A1 without the user
		// asking to see the top of the sheet, and A1 is already visible in that case.
		const resetFreePaneToTop = this._scrollFreePaneToTopOnA1;
		this._scrollFreePaneToTopOnA1 = false;
		if (resetFreePaneToTop && paneRectangles.length > 1 &&
		    app.calc.cellCursor.address.x === 0 && app.calc.cellCursor.address.y === 0) {
			let freePane = paneRectangles[paneRectangles.length - 1];
			scroll.x = app.calc.splitCoordinate.x - freePane.x1;
			scroll.y = app.calc.splitCoordinate.y - freePane.y1;
			return scroll;
		}

		let contained = false;
		for (let i = 0; i < paneRectangles.length; i++) {
			if (paneRectangles[i].containsRectangle(app.calc.cellCursor.rectangle.toArray()))
				contained = true;
		}

		if (contained)
			return scroll; // No scroll needed.

		var noSplit = !this._splitPanesContext || this._splitPanesContext.getSplitPos().equals(new cool.Point(0, 0));

		// No split panes. Check if target cell is bigger than screen but partially visible.
		if (noSplit && app.calc.cellCursor.rectangle.intersectsRectangle(paneRectangles[0].toArray())) {
			if (app.calc.cellCursor.rectangle.width > paneRectangles[0].width || app.calc.cellCursor.rectangle.height > paneRectangles[0].height)
				return scroll; // no scroll needed.
		}

		let freePane = paneRectangles[paneRectangles.length - 1]; // Last pane, this should be the scrollable - not frozen one.

		// Horizontal split.
		if (app.calc.cellCursor.rectangle.x2 > app.calc.splitCoordinate.x) {
			scroll.x = this._freePaneScrollForAxis(
				app.calc.cellCursor.rectangle.x1, app.calc.cellCursor.rectangle.x2,
				freePane.x1, freePane.x2);
		}

		// Vertical split.
		if (app.calc.cellCursor.rectangle.y2 > app.calc.splitCoordinate.y) {
			scroll.y = this._freePaneScrollForAxis(
				app.calc.cellCursor.rectangle.y1, app.calc.cellCursor.rectangle.y2,
				freePane.y1, freePane.y2);
		}

		return scroll;
	},

	// How far the pane past a freeze has to move on one axis to show the cell
	// cursor, given the cursor's and the pane's start and end on that axis.
	_freePaneScrollForAxis: function (cellStart, cellEnd, paneStart, paneEnd) {
		if (cellEnd - cellStart > paneEnd - paneStart) {
			// The cell is bigger than the pane, so no scroll can show all of it.
			// Its start edge is the one worth having on screen - that is where
			// the content of the cell begins - but only move the view when
			// doing so gains something.

			// The start edge is on screen already.
			if (cellStart >= paneStart && cellStart <= paneEnd)
				return 0;

			// The cell covers the whole pane, so the view sits somewhere in the
			// middle of it. Scrolling could not bring the start edge into view
			// without leaving the cell, and the user is reading here.
			if (cellStart <= paneStart && cellEnd >= paneEnd)
				return 0;

			// The start edge is off screen and the cell does not fill the
			// pane, so there is room to show it. Pull it to the near edge.
			return cellStart - paneStart;
		}

		// The cell fits, so move by as little as brings all of it into view.
		if (cellStart < paneStart)
			return cellStart - paneStart;

		if (cellEnd > paneEnd)
			return cellEnd - paneEnd;

		return 0;
	},
});
