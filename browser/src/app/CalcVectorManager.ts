/* -*- js-indent-level: 8; fill-column: 100 -*- */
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
 * CalcVectorManager - the blocks of cells, drawing objects and cell edits of the sheets as vector
 * primitives, and the fonts and images they name.
 *
 * Content comes in the exact document geometry, which is the same at every zoom. Each block is
 * placed on the rounded cells of the sheet geometry when drawn, so it lines up with the grid and
 * cursor, and a zoom asks for nothing again. A block in view is asked for with the version held,
 * and the engine answers only when it is newer. Changes arrive as pushed deltas.
 *
 * The engine names a sheet by an id that stays with the sheet when it moves to another index. The
 * status lists the id of the sheet at each index, in app.calc.partIds. What is held of a sheet is
 * kept under its id, and the index of the sheet is looked up in the status.
 */

/// What the object view of a sheet was last placed for.
interface CalcObjectViewPlacement {
	/// The count of content and geometry changes at the time.
	count: number;
	/// Whether the sheet was laid out right to left.
	rightToLeft: boolean;
}

class CalcVectorManager extends VectorManagerBase {
	/// The most blocks kept for one sheet. Blocks out of view go first.
	private static readonly maxBlocks = 512;

	/// The most sheets kept.
	private static readonly maxSheets = 4;

	/// The most requests waiting for an answer at once. The engine answers one at a time, and one
	/// extra request keeps it busy. A refresh of stale blocks around the view takes one at most,
	/// so a block the view comes to show is not held up behind it.
	private static readonly maxRequestsInFlight = 2;

	/// The most held blocks asked for in one request. A held block is asked for again when it may
	/// have changed, and the engine builds it again for the answer, so a few at a time keep each
	/// answer short and let other messages in between. A view that shows many blocks, as at a
	/// low zoom, takes twice as many.
	private static readonly maxHeldBlocksPerRequest = 4;

	/// The most missing blocks asked for in one request. A missing block shows as soon as it is
	/// built, so at a high zoom each gets a request of its own, and a view that shows many
	/// blocks asks for a few at a time.
	private static readonly maxMissingBlocksPerRequest = 4;

	/// How far around the blocks asked for, in blocks, held stale blocks are asked for again while
	/// the view has all it needs, so they are up to date before they are scrolled to. The limit
	/// keeps the engine from building every stale block of a long sheet. A view that spans more
	/// blocks reaches twice as many block rows as it spans, and as many block columns.
	private static readonly refreshBlockRows = 3;
	private static readonly refreshBlockColumns = 1;

	constructor() {
		super();
		// The document state names the manager, for the tests.
		app.calc.vectorManager = this;
	}

	override kind(): RenderManagerKind {
		return 'sheet';
	}

	// The typing of this view in its cell edit, measured like the renderer.
	private _typing = new cool.CalcTyping(
		new cool.TextMeasurer(this._textMeasure()),
	);

	// Font attributes of cell text by id. An id is stable within an epoch.
	private _textStyles: Map<number, cool.CalcTextStyle> = new Map();

	// What is held of each sheet, keyed by the id of the sheet.
	private _sheets: Map<string, cool.CalcSheetData> = new Map();

	// The epoch the held versions count in.
	private _epoch: number | undefined = undefined;

	// Sheets that were asked for at least once.
	private _sheetRequested: Set<string> = new Set();

	// The id of the sheet at each index in the last status that named the sheets, empty before it.
	private _lastPartIds: string[] = [];

	// For each sheet marked stale, the id of the first request sent after the mark. Only an
	// answer to that request or a later one brings the stale blocks of the sheet up to date.
	private _staleFrom: Map<string, number> = new Map();

	// Sheets marked stale whose drawing objects and settings the next request asks for again,
	// even when it asks for no block.
	private _sheetsBehind: Set<string> = new Set();

	// The requests in flight. Each asks for blocks, keyed by sheet and block, and carries the
	// key of its sheet. A request that got no answer in time is given up, so its blocks can be
	// asked for again. The listeners are told then, so the view draws again, and the next
	// blocks queued are asked for.
	private _requests = new cool.RequestTracker<string, string>({
		timeout: CalcVectorManager.requestTimeout,
		expired: () => {
			this._fireChanged([]);
			this._sendQueued();
		},
	});

	// The block rows and columns the view spans, from the last draw. They set how many blocks go
	// in one request and how far around the view stale blocks are refreshed.
	private _view: { rows: number; columns: number } = { rows: 1, columns: 1 };

	// Blocks of a sheet waiting to be asked for, most wanted first. Each draw replaces them, so
	// only blocks still in view are asked for. A refresh holds stale blocks around the view, none
	// of which the view shows.
	private _queue: {
		sheetKey: string;
		keys: string[];
		refresh?: boolean;
	} | null = null;

	// Callbacks that release graphics memory held for drawing the content.
	private _reclaimListeners: (() => void)[] = [];

	// Counts up each time a font or an image the content names has loaded.
	private _resourceVersion = 0;

	// The drawing objects of each sheet in tile twips, keyed by the id of the sheet.
	private _objectViews: Map<string, cool.CalcObjectView> = new Map();
	// Counts changes of content and geometry. Older object views get rebuilt, and so do views
	// placed for the other direction of the sheet.
	private _changeCount = 0;
	private _viewsPlacedFor: Map<string, CalcObjectViewPlacement> = new Map();
	private _listensToGeometry = false;
	// Counts up on every change of the sheet geometry, the zoom among them.
	private _geometryCount = 0;

	// Blocks placed at the zoom of the view, keyed by sheet and block. The pixel size is in tile
	// twips.
	private _placedBlocks: Map<
		string,
		{
			source: cool.CalcBlockEntry<cool.CalcCellRect>;
			count: number;
			pixel: number;
			/// The versions of the shifts the block was placed by.
			shifted: string;
			/// Whether the block was placed to be shown mirrored left to right.
			mirrored: boolean;
			/// The block placed whole, and as shown without the cells that views edit.
			whole: cool.CalcBlockEntry;
			edited: string;
			placed: cool.CalcBlockEntry;
		}
	> = new Map();

	/// The mode content is asked in: cell positions, which the view places at any zoom, so a
	/// column or a row that changes size moves the content after it without sending it again.
	static readonly contentMode = -1;

	/// Call back to release graphics memory, such as when the document is hidden.
	onReclaimGraphicsMemory(callback: () => void): void {
		this._reclaimListeners.push(callback);
	}

	offReclaimGraphicsMemory(callback: () => void): void {
		const index = this._reclaimListeners.indexOf(callback);
		if (index >= 0) this._reclaimListeners.splice(index, 1);
	}

	/// Release graphics memory: what the sections keep for drawing, the decoded images and what
	/// the renderer keeps between draws. What is still needed is asked for and drawn again when
	/// shown.
	override reclaimGraphicsMemory(): void {
		for (const listener of this._reclaimListeners) listener();
		super.reclaimGraphicsMemory();
	}

	protected override _fireChanged(
		answered?: number[],
		inputSequence?: number,
	): void {
		this._changeCount++;
		super._fireChanged(answered, inputSequence);
	}

	/// Draw again the objects the client changed, such as after a drag.
	override changedHere(): void {
		this._fireChanged([]);
	}

	/// The renderer the content of the sheet is drawn with.
	get renderer(): cool.VectorPrimitiveRenderer {
		return this._renderer;
	}

	/// A loaded image or font counts the resource version up, so the drawings made before it go.
	protected override _resourcesLoaded(owners: Set<string> | undefined): void {
		this._resourceVersion++;
		super._resourcesLoaded(owners);
	}

	/// Counts up each time a font or image that the content names has loaded.
	resourceVersion(): number {
		return this._resourceVersion;
	}

	isDrawnElsewhere(objectId: number): boolean {
		return this._drawnElsewhere.has(objectId);
	}

	/// The text edits of the sheet, with the unanswered typing of this view.
	textEditsOf(sheet: cool.CalcSheetData): cool.CalcTextEdit[] {
		return this._typing.editsOf(sheet.part, sheet.textEdits);
	}

	/// True when a keystroke at the caret can show before the engine answers.
	override canPredictAtCaret(): boolean {
		const context = this._typingContext();
		if (!context) return false;
		return this._typing.canTypeAt(
			context.edits,
			context.viewId,
			context.places,
			context.caret,
		);
	}

	/// Show typed text in the text edit of this view before the engine answers, replacing a
	/// selection in the paragraph of the caret. True when it shows.
	override predictTextInsert(text: string): boolean {
		return this._type((selected) => cool.typedChange(text, selected));
	}

	/// Delete before characters left of the caret and after characters right of it in the text
	/// edit of this view. True when it shows.
	override predictTextDelete(before: number, after: number): boolean {
		if (before <= 0 && after <= 0) return false;
		return this._type((selected) =>
			cool.deletedChange(before, after, selected),
		);
	}

	/// After an input that ends the cell edit or moves its caret, drop the typing and predict
	/// nothing until the engine reports the caret again.
	noteInput(message: string): void {
		if (!cool.calcInputMovesEdit(message)) return;
		const wasTyping = this._typing.isTyping();
		this._typing.holdUntilCaret();
		if (wasTyping) this._fireChanged([]);
	}

	/// True when the caret update is older than the newest typing. A caret replayed for a geometry
	/// change predates the typing, so the typed caret is placed again with the current geometry.
	override keepPredictedCaret(update: cool.CaretUpdate): boolean {
		const docLayer = app.map && app.map._docLayer;
		if (docLayer?._isReplayingMessages && this._typing.isTyping()) {
			const context = this._typingContext();
			const typed =
				context ?
					this._typing.caretAfterTyping(context.viewId, context.places)
				:	null;
			if (typed) {
				this._showTypedCaret(typed);
				return true;
			}
		}
		const wasTyping = this._typing.isTyping();
		const kept = this._typing.keepsCaret(update);
		// A dropped typing leaves the edits of the engine to draw.
		if (wasTyping && !this._typing.isTyping()) this._fireChanged([]);
		return kept;
	}

	private _type(
		build: (selected: cool.SelectedAround | null) => cool.PredictedChange,
	): boolean {
		const context = this._typingContext();
		if (!context) return false;
		const caret = context.caret;
		const typed = this._typing.type(
			context.part,
			context.edits,
			context.viewId,
			context.places,
			caret,
			// The ticket takes the number of the input message sent next.
			cool.InputSequence.ticketForTheNextMessage(),
			build,
		);
		if (!typed) return false;
		if (caret.selected || caret.anchor) cool.dropReplacedSelection();
		this._showTypedCaret(typed);
		this._fireChanged([]);
		return true;
	}

	private _showTypedCaret(typed: cool.CalcTypedCaret): void {
		app.file.textCursor.logical = typed.logical;
		cool.showCaret(typed.geometry);
	}

	/// What typing in a text edit of this view needs, in a cell or in a drawing object, or null
	/// when no caret shows.
	private _typingContext(): {
		part: number;
		edits: cool.CalcTextEdit[];
		viewId: number;
		places: cool.CalcEditPlaces;
		caret: cool.CalcCaret;
	} | null {
		const docLayer = app.map && app.map._docLayer;
		const cursor = app.file.textCursor;
		if (!docLayer || !cursor || !cursor.visible || !cursor.rectangle)
			return null;
		// Typing in the formula bar shows in the bar.
		if (app.map.calcInputBarHasFocus()) return null;
		const part: number = docLayer._selectedPart;
		const viewId: number | undefined = docLayer._viewId;
		const geometry: cool.SheetGeometry | undefined = docLayer.sheetGeometry;
		if (viewId === undefined || !geometry || geometry.getPart() !== part)
			return null;
		const sheet = this.getSheet(part);
		if (!sheet) return null;
		return {
			part,
			edits: sheet.textEdits,
			viewId,
			places: {
				cell: (column: number, row: number) => {
					const x = geometry
						.getColumnsGeometry()
						.getElementDataAny(column, 'tiletwips');
					const y = geometry
						.getRowsGeometry()
						.getElementDataAny(row, 'tiletwips');
					return x && y ? new cool.Point(x.startpos, y.startpos) : undefined;
				},
				object: (id: number) => this.objectPlacingOf(part, id),
			},
			caret: {
				rectangle: cursor.rectangle,
				logical: cursor.logical ?? null,
				anchor: cursor.anchor ?? null,
				selected: TextSelections.isActive(),
			},
		};
	}

	/// Draw the given objects of a view of objects through the matrix.
	override renderObjectsWith(
		context: CanvasRenderingContext2D,
		data: cool.VectorPrimitivesData,
		objectIds: number[],
		matrix: cool.Matrix2D,
	): void {
		this.renderer.setEditViewContentVisible(true);
		this.renderer.renderObjectsMoved(context, data.objects, objectIds, matrix);
	}

	override renderPrimitives(
		context: CanvasRenderingContext2D,
		_data: cool.VectorPrimitivesData,
		primitives: cool.Primitive[],
	): void {
		this.renderer.setEditViewContentVisible(true);
		for (const primitive of primitives)
			this.renderer.renderPrimitive(context, primitive);
	}

	/// A message that changes drawing objects, with its positions converted from tile twips to
	/// print twips. Other messages come back unchanged.
	messageInPrintTwips(message: string): string {
		if (!cool.calcMessageHasPositions(message)) return message;
		const docLayer = app.map && app.map._docLayer;
		if (!docLayer) return message;
		const part: number = docLayer._selectedPart;
		const view = this._objectView(part);
		const geometry: cool.SheetGeometry | undefined = docLayer.sheetGeometry;
		if (!view || !geometry) return message;
		const objects = view.data.objects;
		const outermostOf = (id: number): number => {
			const seen = new Set<number>([id]);
			let top = id;
			for (;;) {
				const parent = objects.get(top)?.parent;
				if (!parent || seen.has(parent) || !objects.has(parent)) return top;
				seen.add(parent);
				top = parent;
			}
		};
		// A group holds other objects and draws nothing of its own.
		const groups = new Set<number>();
		for (const object of objects.values())
			if (object.parent) groups.add(object.parent);
		return cool.calcMessageInPrintTwips(message, {
			placingOf: (id: number) => view.placingOf(id),
			outermostOf,
			membersOf: (outermost: number) =>
				Array.from(objects.keys()).filter(
					(id) => !groups.has(id) && outermostOf(id) === outermost,
				),
			placingAt: (id: number, point: cool.Point) => {
				const print = geometry.getPrintTwipsPointFromTile(point);
				// The engine writes the objects of a sheet laid out right to left with
				// negative X.
				const printX = docLayer.isCalcRTL() ? -print.x : print.x;
				const scale = view.placingOf(id) ?? cool.calcIdentityPlacing;
				return {
					scaleX: scale.scaleX,
					scaleY: scale.scaleY,
					moveX: point.x - scale.scaleX * printX,
					moveY: point.y - scale.scaleY * print.y,
				};
			},
		});
	}

	/// The drawing objects of a sheet in tile twips, placed by the shown geometry. Undefined until
	/// they arrive, or while the geometry is still that of the previous sheet.
	objectsOf(part: number): cool.VectorPrimitivesData | undefined {
		const view = this._objectView(part);
		return view ? view.data : undefined;
	}

	/// The placing of the object from print twips of the sheet to tile twips, if held.
	objectPlacingOf(
		part: number,
		id: number,
	): cool.CalcObjectPlacing | undefined {
		const view = this._objectView(part);
		return view ? view.placingOf(id) : undefined;
	}

	/// The placing of the content of the one selected object in the shown sheet, undefined when
	/// no single object with a known placing is selected. With placeAgain false it is the placing
	/// the objects were last placed with, undefined when they have changed since.
	private _placingOfTheOnlySelected(
		selection: SelectionSection,
		placeAgain: boolean,
	): cool.CalcObjectPlacing | undefined {
		const selected = selection.selectedObjects();
		if (selected.length !== 1) return undefined;
		const docLayer = app.map && app.map._docLayer;
		if (!docLayer) return undefined;
		const part: number = docLayer._selectedPart;
		let view: cool.CalcObjectView | undefined;
		if (placeAgain) view = this._objectView(part);
		else {
			const sheet = this._sheetWithObjects(part);
			const placedFor = sheet ? this._viewsPlacedFor.get(sheet.id) : undefined;
			if (
				sheet &&
				placedFor &&
				placedFor.count === this._changeCount &&
				placedFor.rightToLeft === !!docLayer.isCalcRTL()
			)
				view = this._objectViews.get(sheet.id);
		}
		return view ? view.contentPlacingOf(selected[0]) : undefined;
	}

	private _objectView(part: number): cool.CalcObjectView | undefined {
		const docLayer = app.map && app.map._docLayer;
		const geometry: cool.SheetGeometry | undefined =
			docLayer ? docLayer.sheetGeometry : undefined;
		if (!geometry || geometry.getPart() !== part) return undefined;
		const sheet = this._sheetWithObjects(part);
		if (!sheet) return undefined;

		this._listenToGeometry();

		let view = this._objectViews.get(sheet.id);
		if (!view) {
			view = new cool.CalcObjectView(sheet.id);
			this._objectViews.set(sheet.id, view);
		}
		const rightToLeft = !!docLayer.isCalcRTL();
		const placedFor = this._viewsPlacedFor.get(sheet.id);
		if (
			!placedFor ||
			placedFor.count !== this._changeCount ||
			placedFor.rightToLeft !== rightToLeft
		) {
			view.update(sheet, geometry, rightToLeft);
			this._viewsPlacedFor.set(sheet.id, {
				count: this._changeCount,
				rightToLeft,
			});
		}
		return view;
	}

	private _listenToGeometry(): void {
		if (this._listensToGeometry) return;
		this._listensToGeometry = true;
		app.map.on('sheetgeometrychanged', () => {
			// The selection belongs to the manager of the sheet drawn now.
			const selection =
				RenderManager.calcVectorManager() === this ?
					GraphicSelection.selectionSection
				:	null;
			const before =
				selection ?
					this._placingOfTheOnlySelected(selection, false)
				:	undefined;
			this._changeCount++;
			this._geometryCount++;
			if (!selection) return;

			/*
				The objects are placed again in the new geometry, and the handles of the selection
				are worked out again from them. The frame of one object goes the way the object
				went, so it stays turned over where it was. The frame of several objects is the
				upright box round them, and each of them can move its own way, so the box is made
				again.
			*/
			const after = this._placingOfTheOnlySelected(selection, true);
			const change =
				before && after ? cool.calcPlacingChange(before, after) : null;
			if (change) selection.carryTheSquare(change);
			else selection.forgetTheSquare();
			GraphicSelection.refreshLocalHandles();
		});
	}

	/// The sheet whose drawing objects are shown, once it arrived whole.
	private _sheetWithObjects(part: number): cool.CalcSheetData | undefined {
		const sheet = this.getSheet(part);
		return sheet && sheet.complete ? sheet : undefined;
	}

	/// The block placed at the view zoom, in tile twips from its first cell, without the stored
	/// text of the cells that views edit. Undefined while the geometry of its sheet is not known.
	placedBlock(
		sheet: cool.CalcSheetData,
		block: cool.CalcBlockEntry<cool.CalcCellRect>,
	): cool.CalcBlockEntry | undefined {
		const docLayer = app.map && app.map._docLayer;
		const geometry: cool.SheetGeometry | undefined =
			docLayer ? docLayer.sheetGeometry : undefined;
		if (!geometry || geometry.getPart() !== sheet.part || !app.tile.size)
			return undefined;
		this._listenToGeometry();

		const key =
			sheet.id + '/' + cool.calcBlockKey(block.blockRow, block.blockColumn);
		const pixel = app.tile.size.x / RenderManager.tileSize;
		// A sheet laid out right to left is shown mirrored, as its tiles are.
		const mirrored = !!docLayer.isCalcRTL();
		const editedCells = this._editedCellsIn(sheet, block);
		const edited = editedCells
			.map((cell) => String(cell.column) + ':' + String(cell.row))
			.join(',');
		const shifts = this.blockShifts(sheet, block);
		const shifted = shifts.map((shift) => String(shift.version)).join(',');
		const held = this._placedBlocks.get(key);
		const placedAsHeld =
			held &&
			held.source === block &&
			held.count === this._geometryCount &&
			held.pixel === pixel &&
			held.shifted === shifted &&
			held.mirrored === mirrored;
		if (held && placedAsHeld && held.edited === edited) return held.placed;
		const whole =
			held && placedAsHeld ?
				held.whole
			:	cool.calcPlacedBlock(block, geometry, pixel, shifts, mirrored);
		if (!whole) return undefined;
		// A new block is drawn again, text rasters too, so only a block with an edit changes.
		const placed =
			editedCells.length ?
				cool.calcBlockWithoutCellText(whole, editedCells)
			:	whole;
		this._placedBlocks.set(key, {
			source: block,
			count: this._geometryCount,
			pixel,
			shifted,
			mirrored,
			whole,
			edited,
			placed,
		});
		return placed;
	}

	/// The shifts of the sheet that a held block predates and that moved all of its cells, so
	/// the block is placed as they moved until it is built again. A shift across a part of the
	/// block leaves it in place.
	blockShifts(
		sheet: cool.CalcSheetData,
		block: cool.CalcBlockEntry<cool.CalcCellRect>,
	): Array<cool.CalcShift & { version: number }> {
		return sheet.shifts.filter((shift) => {
			if (shift.version <= block.current) return false;
			const [first, last] =
				shift.axis === 'rows' ?
					[block.startColumn, block.endColumn]
				:	[block.startRow, block.endRow];
			return shift.across[0] <= first && last <= shift.across[1];
		});
	}

	/// The cells of the block that views edit, whose edits are drawn over them.
	private _editedCellsIn(
		sheet: cool.CalcSheetData,
		block: cool.CalcBlockEntry<cool.CalcCellRect>,
	): Array<{ column: number; row: number }> {
		const cells: Array<{ column: number; row: number }> = [];
		for (const edit of this.textEditsOf(sheet)) {
			if (
				edit.parent !== undefined ||
				edit.column === undefined ||
				edit.row === undefined
			)
				continue;
			if (
				edit.column >= block.startColumn &&
				edit.column <= block.endColumn &&
				edit.row >= block.startRow &&
				edit.row <= block.endRow
			)
				cells.push({ column: edit.column, row: edit.row });
		}
		return cells;
	}

	// Forget the placed blocks of a sheet, or of one block of it.
	private _forgetPlaced(sheetKey: string, blockKey?: string): void {
		if (blockKey !== undefined) {
			this._placedBlocks.delete(sheetKey + '/' + blockKey);
			return;
		}
		for (const key of Array.from(this._placedBlocks.keys()))
			if (key.startsWith(sheetKey + '/')) this._placedBlocks.delete(key);
	}

	// The id of the sheet at the index, from the last status. Undefined before the first status
	// and for an index the status does not name.
	private static _sheetKey(part: number): string | undefined {
		const ids = app.calc.partIds;
		return (ids && ids[part]) || undefined;
	}

	// The index of the sheet with the id in the last status, or -1 when the status names no such
	// sheet.
	private static _partOf(sheetKey: string): number {
		const ids = app.calc.partIds;
		return ids ? ids.indexOf(sheetKey) : -1;
	}

	/// Follow the sheet list of a new status. A sheet that moved keeps what is held of it under
	/// its new index, and what is held of a sheet that is gone is dropped. A status with the same
	/// list as the last one changes nothing.
	partIdsChanged(): void {
		const ids = app.calc.partIds ?? [];
		const listChanged =
			ids.length !== this._lastPartIds.length ||
			ids.some((id, index) => id !== this._lastPartIds[index]);
		this._lastPartIds = ids.slice();
		if (!listChanged) return;

		let changed = false;
		for (const [sheetKey, sheet] of Array.from(this._sheets.entries())) {
			const part = CalcVectorManager._partOf(sheetKey);
			if (part < 0) {
				this._dropSheet(sheetKey, sheet);
				changed = true;
			} else if (part !== sheet.part) {
				sheet.part = part;
				changed = true;
			}
		}
		// The typing is kept by the index of its sheet, so it ends when a sheet moved.
		if (changed) this._typing.forget();
		// The view draws again, and asks for the blocks of a sheet that just got its id.
		this._fireChanged([]);
	}

	// The owner name of the fonts and images of an entry, released with it.
	private static _resourceOwner(sheetKey: string, entryKey: string): string {
		return 'calc:' + sheetKey + ':' + entryKey;
	}

	getSheet(part: number): cool.CalcSheetData | undefined {
		const key = CalcVectorManager._sheetKey(part);
		return key === undefined ? undefined : this._sheets.get(key);
	}

	private _ensureSheet(key: string, part: number): cool.CalcSheetData {
		let sheet = this._sheets.get(key);
		if (!sheet) {
			sheet = {
				id: key,
				part: part,
				version: 0,
				complete: false,
				blockRows: 64,
				blockColumns: 16,
				sheet: undefined,
				blocks: new Map(),
				staleBlocks: new Set(),
				shifts: [],
				objects: new Map(),
				drawOrder: [],
				objectBlocks: [],
				changeBlocks: [],
				textEdits: [],
			};
			this._sheets.set(key, sheet);
		}
		return sheet;
	}

	/// Ask for the blocks that are not held or may be behind, most wanted first, replacing the
	/// earlier queue. A missing block gets a request of its own, so the first one shows as soon
	/// as the engine has built it, unless the view spans many blocks. direction is the sign of
	/// the last scroll in x and y, which the stale blocks around the view are refreshed towards
	/// first, and view the block rows and columns the view spans. around is the blocks that the
	/// stale blocks are refreshed around, which is the blocks of the view.
	requestBlocks(
		part: number,
		blocks: Array<[number, number]>,
		direction: [number, number] = [0, 0],
		view?: { rows: number; columns: number },
		around: Array<[number, number]> = blocks,
	): void {
		if (view) this._view = view;
		// Before the first status the sheet has no id, so nothing is asked for.
		const sheetKey = CalcVectorManager._sheetKey(part);
		if (sheetKey === undefined) return;
		const sheet = this._ensureSheet(sheetKey, part);
		const keys: string[] = [];
		for (const [blockRow, blockColumn] of blocks) {
			const key = cool.calcBlockKey(blockRow, blockColumn);
			if (keys.indexOf(key) < 0 && this._isWanted(sheet, sheetKey, key))
				keys.push(key);
		}

		// The first request brings the drawing objects and settings of the sheet, even with no
		// block. A view that has all it needs refreshes the stale blocks around it.
		const needsSheet =
			!this._sheetRequested.has(sheetKey) || this._sheetsBehind.has(sheetKey);
		let refresh = false;
		if (keys.length === 0 && !needsSheet) {
			keys.push(...this._staleAround(sheet, sheetKey, around, direction));
			refresh = keys.length > 0;
		}
		this._queue = { sheetKey, keys, refresh };
		if (keys.length === 0 && needsSheet) this._sendRequest(sheet, []);
		this._sendQueued();
	}

	/// The held stale blocks near the given blocks that are not asked for yet. As the tiles are
	/// fetched ahead, the side the view scrolls towards reaches twice as far and comes first, and
	/// nearer blocks come before farther ones.
	private _staleAround(
		sheet: cool.CalcSheetData,
		sheetKey: string,
		blocks: Array<[number, number]>,
		direction: [number, number],
	): string[] {
		if (!blocks.length || !sheet.staleBlocks.size) return [];
		const [towardsX, towardsY] = direction;
		const reach = (sign: number, towards: number, distance: number): number =>
			sign === towards ? 2 * distance : distance;
		const rows = blocks.map(([blockRow]) => blockRow);
		const columns = blocks.map(([, blockColumn]) => blockColumn);
		const rowReach = Math.max(
			CalcVectorManager.refreshBlockRows,
			2 * this._view.rows,
		);
		const columnReach = Math.max(
			CalcVectorManager.refreshBlockColumns,
			this._view.columns,
		);
		const top = Math.min(...rows) - reach(-1, towardsY, rowReach);
		const bottom = Math.max(...rows) + reach(1, towardsY, rowReach);
		const left = Math.min(...columns) - reach(-1, towardsX, columnReach);
		const right = Math.max(...columns) + reach(1, towardsX, columnReach);
		const middleRow = (Math.min(...rows) + Math.max(...rows)) / 2;
		const middleColumn = (Math.min(...columns) + Math.max(...columns)) / 2;

		const near: Array<{ key: string; ahead: boolean; distance: number }> = [];
		for (const key of sheet.staleBlocks) {
			const block = sheet.blocks.get(key);
			if (!block || !this._isWanted(sheet, sheetKey, key)) continue;
			if (
				block.blockRow < top ||
				block.blockRow > bottom ||
				block.blockColumn < left ||
				block.blockColumn > right
			)
				continue;
			near.push({
				key,
				ahead:
					(towardsY !== 0 &&
						Math.sign(block.blockRow - middleRow) === towardsY) ||
					(towardsX !== 0 &&
						Math.sign(block.blockColumn - middleColumn) === towardsX),
				distance: Math.hypot(
					block.blockRow - middleRow,
					block.blockColumn - middleColumn,
				),
			});
		}
		near.sort(
			(a, b) => Number(b.ahead) - Number(a.ahead) || a.distance - b.distance,
		);
		return near.map((entry) => entry.key);
	}

	/// Whether a block is missing or stale and not already asked for.
	private _isWanted(
		sheet: cool.CalcSheetData,
		sheetKey: string,
		key: string,
	): boolean {
		if (this._requests.isOut(sheetKey + '/' + key)) return false;
		return !sheet.blocks.has(key) || sheet.staleBlocks.has(key);
	}

	/// Ask for the queued blocks, one per request, up to the limit in flight. A request for another
	/// sheet gives its place to the sheet shown, and its answer is still taken when it comes.
	private _sendQueued(): void {
		const queue = this._queue;
		if (!queue) return;
		const sheetKey = queue.sheetKey;
		const sheet = this._sheets.get(sheetKey);
		if (!sheet) {
			this._queue = null;
			return;
		}
		// A request that got no answer in time gives its place up.
		this._requests.dropLate();
		// A view that shows many blocks, as at a low zoom, asks for more blocks in one request.
		const shown = this._view.rows * this._view.columns;
		const missingPerRequest = Math.min(
			CalcVectorManager.maxMissingBlocksPerRequest,
			Math.max(1, Math.floor(shown / 8)),
		);
		const heldPerRequest =
			shown > 16 ?
				2 * CalcVectorManager.maxHeldBlocksPerRequest
			:	CalcVectorManager.maxHeldBlocksPerRequest;
		while (queue.keys.length > 0) {
			const key = queue.keys[0];
			// The block may have arrived in a push since it was queued.
			if (!this._isWanted(sheet, sheetKey, key)) {
				queue.keys.shift();
				continue;
			}
			// A refresh leaves one request free for a block the view comes to show.
			const limit =
				queue.refresh ?
					CalcVectorManager.maxRequestsInFlight - 1
				:	CalcVectorManager.maxRequestsInFlight;
			if (
				this._requests.requestCount >= limit &&
				!this._forgetRequestOfOtherSheet(sheetKey)
			)
				break;
			queue.keys.shift();
			const keys = [key];
			// Blocks of one kind go together. A held block is drawn already, so a few held blocks
			// share a request. A missing block shows as soon as it is built, so missing blocks
			// share one only when the view shows many of them.
			const held = sheet.blocks.has(key);
			const perRequest = held ? heldPerRequest : missingPerRequest;
			queue.keys = queue.keys.filter((other) => {
				if (sheet.blocks.has(other) !== held) return true;
				if (keys.length >= perRequest) return true;
				if (this._isWanted(sheet, sheetKey, other)) keys.push(other);
				return false;
			});
			this._sendRequest(sheet, keys);
		}
	}

	// Forget the oldest request for another sheet. True when there was one.
	private _forgetRequestOfOtherSheet(sheetKey: string): boolean {
		for (const request of this._requests.requests()) {
			if (request.data === sheetKey) continue;
			this._requests.takeRequest(request.id);
			return true;
		}
		return false;
	}

	/// Ask for blocks of a sheet, and for changes to its objects and settings.
	private _sendRequest(sheet: cool.CalcSheetData, keys: string[]): void {
		const sheetKey = sheet.id;
		const names: string[] = [];
		for (const key of keys) {
			const held = sheet.blocks.get(key);
			// A held block is answered with the parts changed after its version.
			names.push(held ? key + ':' + String(held.current) : key);
		}
		this._sheetRequested.add(sheetKey);
		this._sheetsBehind.delete(sheetKey);

		this._requests.requestKeys(
			keys.map((key) => sheetKey + '/' + key),
			sheetKey,
			(requestId) =>
				app.socket.sendMessage(
					cool.vectorPrimitivesRequest({
						partId: sheetKey,
						mode: CalcVectorManager.contentMode,
						requestId: requestId,
						blocks: names,
						epoch: this._epoch,
						// Only a complete sheet asks for changes since its version. A sheet
						// filled only by pushes asks for its drawing objects whole.
						since: sheet.complete ? sheet.version : undefined,
						drawsScenes: cool.Scene3DPainter.isOn(),
					}),
				),
		);
	}

	// The blocks that a request asked for, without the key of the sheet.
	private static _blocksOf(request: cool.RequestOut<string, string>): string[] {
		const sheetKeyLength = (request.data ?? '').length;
		return request.keys.map((key) => key.substring(sheetKeyLength + 1));
	}

	/// Drop blocks out of view once a sheet holds too many. Once a block in view is held, also drop
	/// the sheets shown longest ago beyond maxSheets.
	evict(part: number, keep: Set<string>): void {
		const sheetKey = CalcVectorManager._sheetKey(part);
		const sheet =
			sheetKey === undefined ? undefined : this._sheets.get(sheetKey);
		if (sheetKey === undefined || !sheet) return;

		let holdsVisible = false;
		for (const key of keep) {
			if (sheet.blocks.has(key)) {
				holdsVisible = true;
				break;
			}
		}
		if (holdsVisible) {
			// The sheets are kept in the order last shown, this one last.
			this._sheets.delete(sheetKey);
			this._sheets.set(sheetKey, sheet);
			for (const [key, other] of Array.from(this._sheets.entries())) {
				if (key === sheetKey) continue;
				if (this._sheets.size > CalcVectorManager.maxSheets)
					this._dropSheet(key, other);
			}
		}

		if (sheet.blocks.size <= CalcVectorManager.maxBlocks) return;
		const dropped: number[] = [];
		for (const [key, block] of Array.from(sheet.blocks.entries())) {
			if (keep.has(key)) continue;
			sheet.blocks.delete(key);
			this._forgetPlaced(sheetKey, key);
			sheet.staleBlocks.delete(key);
			this._resources.release(CalcVectorManager._resourceOwner(sheetKey, key));
			// The objects of the block go with it, and come back when it is asked for.
			for (const id of Array.from(block.objects))
				this._dropObject(sheet, sheetKey, id, dropped);
			if (sheet.blocks.size <= CalcVectorManager.maxBlocks / 2) break;
		}
		if (dropped.length) this._fireChanged(dropped);
	}

	private _dropSheet(sheetKey: string, sheet: cool.CalcSheetData): void {
		for (const key of sheet.blocks.keys())
			this._resources.release(CalcVectorManager._resourceOwner(sheetKey, key));
		for (const id of sheet.objects.keys())
			this._resources.release(
				CalcVectorManager._resourceOwner(sheetKey, 'o' + id),
			);
		this._resources.release(
			CalcVectorManager._resourceOwner(sheetKey, 'edits'),
		);
		this._sheets.delete(sheetKey);
		this._forgetPlaced(sheetKey);
		this._objectViews.delete(sheetKey);
		this._viewsPlacedFor.delete(sheetKey);
		// The server pushes the changes of a sheet that was asked for until it hears that the
		// sheet is held no more. A later request for the sheet asks for it whole.
		if (this._sheetRequested.has(sheetKey))
			app.socket.sendMessage(
				'commandvalues command=.uno:VectorForgetPart?partid=' + sheetKey,
			);
		this._sheetRequested.delete(sheetKey);
		this._staleFrom.delete(sheetKey);
		this._sheetsBehind.delete(sheetKey);
		// A later answer for the sheet finds no request and is dropped.
		this._requests.forgetWhere((request) => request.data === sheetKey);
		if (this._queue && this._queue.sheetKey === sheetKey) this._queue = null;
	}

	/// Mark one sheet as possibly behind, to ask again with the versions held.
	markPartStale(part: number): void {
		for (const [sheetKey, sheet] of this._sheets) {
			if (sheet.part !== part) continue;
			this._markSheetStale(sheetKey, sheet);
			// The next request asks again for the drawing objects and settings of the sheet.
			this._sheetsBehind.add(sheetKey);
		}
		this._fireChanged([]);
	}

	// Mark the blocks held and the blocks asked for as stale. The answers to the requests
	// already sent leave the marks in place.
	private _markSheetStale(sheetKey: string, sheet: cool.CalcSheetData): void {
		for (const key of sheet.blocks.keys()) sheet.staleBlocks.add(key);
		for (const flightKey of this._requests.outKeys())
			if (flightKey.startsWith(sheetKey + '/'))
				sheet.staleBlocks.add(flightKey.substring(sheetKey.length + 1));
		this._staleFrom.set(sheetKey, this._requests.nextRequestId);
	}

	/// Forget all content and the fonts and images it named, and take the fonts off the
	/// document.
	override discardAllCache(): void {
		this.clearAll();
		this._resources.discard();
	}

	/// Forget all content, keeping the fonts and images that are loaded.
	clearAll(): void {
		this._typing.forget();
		this._textStyles.clear();
		this._sheets.clear();
		this._placedBlocks.clear();
		this._objectViews.clear();
		this._viewsPlacedFor.clear();
		this._requests.forgetAll();
		this._queue = null;
		this._sheetRequested.clear();
		this._staleFrom.clear();
		this._sheetsBehind.clear();
		this._resources.forgetOwners();
		this._fireChanged();
	}

	/// Handle an answer to .uno:VectorPrimitives or a pushed delta.
	handleVectorPrimitives(values: cool.CalcVectorResponse): void {
		const sheetKey = values.partId;
		if (!sheetKey) return;

		const requestId = values.requestId;
		const request =
			requestId !== undefined ?
				this._requests.takeRequest(requestId)
			:	undefined;

		// A new epoch makes the held versions invalid. The answer that brings it was built in the
		// new epoch, so it is kept and the rest is asked for again.
		if (this._epoch !== values.epoch) {
			const hadEpoch = this._epoch !== undefined;
			this._epoch = values.epoch;
			if (hadEpoch) this.clearAll();
		}

		// Pushes go to every client holding the sheet, and an answer can arrive after its request
		// was dropped. Keep both only for a sheet held and asked for.
		const pushed = requestId === undefined;
		if (
			!request &&
			(!this._sheets.has(sheetKey) || !this._sheetRequested.has(sheetKey))
		)
			return;

		// A sheet held knows its index. An answer for a sheet that the status no longer names is
		// dropped.
		const heldSheet = this._sheets.get(sheetKey);
		const part =
			heldSheet ? heldSheet.part : CalcVectorManager._partOf(sheetKey);
		if (part < 0) return;

		const sheet = this._ensureSheet(sheetKey, part);
		if (request) this._sheetRequested.add(sheetKey);
		if (values.type === 'vectorprimitives') sheet.complete = true;
		// The answer names the blocks asked for and carries those that changed, so all of them are
		// current, even when the request was forgotten before the answer came.
		const asked =
			values.blocks ?? (request ? CalcVectorManager._blocksOf(request) : []);
		// An answer to a request sent before the sheet was marked stale leaves the marks.
		const clearsStale =
			requestId === undefined ||
			requestId >= (this._staleFrom.get(sheetKey) ?? 0);
		if (clearsStale) for (const key of asked) sheet.staleBlocks.delete(key);

		if (values.blockRows) sheet.blockRows = values.blockRows;
		if (values.blockColumns) sheet.blockColumns = values.blockColumns;
		if (values.sheet) sheet.sheet = values.sheet;
		if (values.version !== undefined)
			sheet.version = Math.max(sheet.version, values.version);

		for (const [id, style] of Object.entries(values.textStyles ?? {}))
			this._textStyles.set(Number(id), style);

		// The drawing objects that the answer replaced or removed.
		const answered: number[] = [];
		// The version of the sheet that the answer brings what is held up to.
		const current = values.version ?? 0;
		// A push tells how rows and columns moved, which places a block older than the push as its
		// cells moved.
		if (pushed)
			for (const shift of values.shifts ?? [])
				sheet.shifts.push({ ...shift, version: current });
		// The blocks whose update builds on parts that are not held.
		const behind = new Set<string>();
		const stale = new Set(values.stale ?? []);
		for (const entry of values.objects ?? []) {
			if (entry.kind !== 'cells') continue;
			const key = cool.calcBlockKey(entry.blockRow, entry.blockColumn);
			const held = sheet.blocks.get(key);
			// A push carries changed blocks for all clients. Keep only held ones.
			if (pushed && !held) continue;
			if (held && held.current >= entry.version) continue;
			for (const part of [entry.borders, ...(entry.rows ?? [])]) {
				const layers = part?.content.layers ?? {};
				for (const layer of Object.values(layers))
					cool.calcApplyTextStyles(layer, this._textStyles);
			}
			const block = cool.calcUpdatedBlock(held, entry, current);
			if (!block) {
				// The update builds on missing parts, so ask for the block again.
				sheet.staleBlocks.add(key);
				behind.add(key);
				continue;
			}
			// A push names a block stale when the engine has not rebuilt all of it. If the entry
			// brings only objects and tracked changes, the cells are as old as the held ones, so
			// the shift of the push still applies to them. Rows in the entry were rebuilt after
			// the shift and are already in place.
			if (
				pushed &&
				held &&
				!cool.calcIsSnapshot(entry.from) &&
				stale.has(key) &&
				!entry.borders &&
				!entry.rows?.length
			)
				block.current = held.current;
			sheet.blocks.set(key, block);
			if (clearsStale) sheet.staleBlocks.delete(key);
			this._resources.replace(
				CalcVectorManager._resourceOwner(sheetKey, key),
				(walker) => {
					const layers = block.content.layers;
					for (const layer of Object.values(layers))
						if (layer) walker.walkPrimitives(layer as cool.Primitive[]);
				},
			);

			// The objects travel with the block holding their anchor cell. A whole block names all
			// of its objects, so a held one it leaves out has left.
			if (cool.calcIsSnapshot(entry.from)) {
				const named = new Set((entry.objects ?? []).map((object) => object.id));
				for (const id of Array.from(block.objects))
					if (!named.has(id)) this._leaveBlock(block, id);
			}
			for (const object of entry.objects ?? []) {
				block.objects.add(object.id);
				const heldObject = sheet.objects.get(object.id);
				if (heldObject && heldObject.version >= object.version) continue;
				sheet.objects.set(object.id, object);
				answered.push(object.id);
				this._resources.replace(
					CalcVectorManager._resourceOwner(sheetKey, 'o' + object.id),
					(walker) => walker.walkPrimitives(object.content.primitives),
				);
			}
			for (const id of entry.removed ?? []) this._leaveBlock(block, id);
		}

		// A block the answer leaves out is unchanged up to the answer version. A push carries every
		// block changed since its base, and a request names each held version. A block older than
		// the push base may miss a change, and so may a block the answer names stale: it is asked
		// for again once it is shown.
		for (const [key, block] of sheet.blocks) {
			if (behind.has(key)) continue;
			// A block still stale from an earlier push is not current up to this one either.
			if (stale.has(key) || sheet.staleBlocks.has(key)) {
				sheet.staleBlocks.add(key);
				continue;
			}
			if (pushed) {
				if (block.current >= (values.from ?? 0))
					block.current = Math.max(block.current, current);
				else sheet.staleBlocks.add(key);
			} else if (asked.indexOf(key) >= 0)
				block.current = Math.max(block.current, current);
		}

		if (values.objectBlocks) {
			const before = new Map(
				sheet.objectBlocks.map((block) => [
					cool.calcBlockKey(block.blockRow, block.blockColumn),
					block,
				]),
			);
			sheet.objectBlocks = values.objectBlocks;
			// An object that left its block for one not held keeps drawing as it was until that
			// block answers. The blocks whose objects changed are asked for first, so the answer
			// comes with the next round trip.
			if (this._hasObjectWithoutBlock(sheet)) {
				const moved: string[] = [];
				for (const block of values.objectBlocks) {
					const key = cool.calcBlockKey(block.blockRow, block.blockColumn);
					const was = before.get(key);
					if (
						sheet.blocks.has(key) ||
						(was &&
							was.startColumn === block.startColumn &&
							was.startRow === block.startRow &&
							was.endColumn === block.endColumn &&
							was.endRow === block.endRow)
					)
						continue;
					moved.push(key);
				}
				if (moved.length > 0) {
					const queued =
						this._queue && this._queue.sheetKey === sheetKey ?
							this._queue.keys.filter((key) => moved.indexOf(key) < 0)
						:	[];
					this._queue = { sheetKey, keys: moved.concat(queued) };
					this._sendQueued();
				}
			}
		}
		if (values.trackedChanges)
			sheet.changeBlocks = values.trackedChanges.blocks;
		if (values.drawOrder) {
			sheet.drawOrder = values.drawOrder;
			// An object the order no longer names is gone.
			const named = new Set(values.drawOrder);
			for (const id of Array.from(sheet.objects.keys()))
				if (!named.has(id)) this._dropObject(sheet, sheetKey, id, answered);
		}

		const textEdits = values.textEdits;
		if (textEdits) {
			sheet.textEdits = textEdits;
			this._answerTyping(part, textEdits, values.inputSequence);
			this._resources.replace(
				CalcVectorManager._resourceOwner(sheetKey, 'edits'),
				(walker) => {
					for (const edit of textEdits) walker.walkPrimitives(edit.primitives);
				},
			);
		}

		if (sheet.blocks.size > 0) this.markVisualsReady();
		// A shift that no held block predates any more has been built into every block.
		if (sheet.shifts.length) {
			let oldest = Infinity;
			for (const block of sheet.blocks.values())
				oldest = Math.min(oldest, block.current);
			sheet.shifts = sheet.shifts.filter((shift) => shift.version > oldest);
		}
		this._fireChanged(answered, values.inputSequence);

		// An answer frees a place for the next block waiting.
		if (request) this._sendQueued();
	}

	/// Take an object out of a block. The object stays held as it was: it moved to another block,
	/// and the draw order drops it once it is gone.
	private _leaveBlock(
		block: cool.CalcBlockEntry<cool.CalcCellRect>,
		id: number,
	): void {
		block.objects.delete(id);
	}

	/// Whether an object held is named by no held block, so it waits for the block it moved to.
	private _hasObjectWithoutBlock(sheet: cool.CalcSheetData): boolean {
		const named = new Set<number>();
		for (const block of sheet.blocks.values())
			for (const id of block.objects) named.add(id);
		for (const id of sheet.objects.keys()) if (!named.has(id)) return true;
		return false;
	}

	/// Forget an object, and the block it was held from. An object that is gone is answered, so the
	/// views drawing it hear of it.
	private _dropObject(
		sheet: cool.CalcSheetData,
		sheetKey: string,
		id: number,
		answered: number[],
	): void {
		for (const block of sheet.blocks.values()) block.objects.delete(id);
		if (sheet.objects.delete(id)) answered.push(id);
		this._resources.release(
			CalcVectorManager._resourceOwner(sheetKey, 'o' + id),
		);
	}

	// Apply again the typing that the engine edits do not include yet, and place the caret where
	// the typing leaves it.
	private _answerTyping(
		part: number,
		edits: cool.CalcTextEdit[],
		inputSequence: number | undefined,
	): void {
		if (!this._typing.isTyping(part)) return;
		const context = this._typingContext();
		// Typing without a caret in the sheet does not show.
		if (!context || context.part !== part) {
			this._typing.forget();
			return;
		}
		const typed = this._typing.answered(
			part,
			edits,
			inputSequence,
			context.viewId,
			context.places,
		);
		if (typed) this._showTypedCaret(typed);
	}

	// The client selects and moves the drawing objects of the sheet itself.
	override drawsFromObjects(): boolean {
		return true;
	}

	// The engine places the objects of a sheet in print twips. An input that ends the cell edit
	// or moves its caret drops the typing shown.
	override toEngine(message: string): string {
		this.noteInput(message);
		return this.messageInPrintTwips(message);
	}

	// The drawing objects of a sheet are the same in every mode.
	override requestPart(
		part: number,
		_mode: number,
	): cool.VectorPrimitivesData | undefined {
		return this.objectsOf(part);
	}

	// Only objects on the front layer take the pointer and keys. Back layer objects need the
	// selection mode of the drawing toolbar, and the internal layer holds comment captions,
	// which the comments handle.
	override isLayerVisible(layer: number): boolean {
		return layer === cool.calcLayerId('front');
	}

	/// Changes may have been missed while away, so every sheet held is asked for again with the
	/// versions held, its drawing objects and settings too. It is still drawn meanwhile, and the
	/// answers on their way are kept.
	override revalidateCachedParts(): void {
		for (const [sheetKey, sheet] of this._sheets) {
			this._markSheetStale(sheetKey, sheet);
			this._sheetsBehind.add(sheetKey);
		}
		this._fireChanged([]);
	}

	/// Answers to requests sent before a reconnect never come, so their blocks are asked for
	/// again when they are drawn.
	override forgetRequestsInFlight(): void {
		super.forgetRequestsInFlight();
		this._queue = null;
		this._sheetRequested.clear();
	}

	/// A tile still on its way from before the view drew from vectors is acknowledged and dropped.
	override onTileMsg(textMsg: string, _img: any): void {
		const tileMessage = app.socket.parseServerCmd(textMsg);
		if (tileMessage.wireId !== undefined)
			app.socket.sendMessage('tileprocessed wids=' + tileMessage.wireId);
	}
}
