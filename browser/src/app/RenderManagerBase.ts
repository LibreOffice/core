// @ts-strict-ignore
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
 * RenderManagerBase - Base class for the tile-managing implementations that
 * sit behind the static RenderManager facade.
 *
 * Every method has a default, a no-op or an answer that nothing is held, so a subclass overrides
 * only the parts that apply to its kind of content.
 */

type AfterVisualsReadyTask = () => void;

/*
	A callback for a change of the cached vector data. answered holds the ids of the
	objects that the engine's answer replaced: empty for a change made here, undefined
	where everything may have changed. inputSequence is the newest input of this view
	that the answer reflects, where it names one.
*/
type VectorChangeListener = (
	answered?: number[],
	inputSequence?: number,
) => void;

namespace cool {
	/// A caret update's JSON, each value optional: the newest input it reflects as a number,
	/// and the logical caret and the edited object's id as strings.
	export interface CaretUpdate {
		inputSequence?: number;
		paragraph?: string;
		index?: string;
		object?: string;
	}
}

/// What a render manager draws: the objects of slides or drawing pages, the pages of a text
/// document or the cells of a spreadsheet from vector primitives, or bitmap tiles.
type RenderManagerKind = 'slides' | 'text' | 'sheet' | 'tiles';

/// Which changes made here wait for the answers to the changes in flight before they go to the
/// engine: 'none' of them, 'shownText' for only the typed text and the deletions that already
/// show here, or 'all' for these and the changes of objects, the undos and the redos.
type HeldBackChanges = 'none' | 'shownText' | 'all';

abstract class RenderManagerBase {
	/// What the manager draws.
	abstract kind(): RenderManagerKind;

	// Whether some of the document's content has arrived and can be painted.
	private visualsReady: boolean = false;

	// Tasks to be executed once the first visuals are ready.
	private afterVisualsReadyTasks: Array<AfterVisualsReadyTask> = [];

	// -- lifecycle / discovery --
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	initialize(): void {}

	appendAfterVisualsReady(task: AfterVisualsReadyTask): void {
		// in case the visuals are already there -> do in next frame
		if (this.visualsReady)
			app.layoutingService.appendLayoutingTask(() => {
				task();
			});
		else this.afterVisualsReadyTasks.push(task);
	}

	/// Takes over the tasks that another manager still holds for its first
	/// visuals. They run once this manager has content to show.
	adoptAfterVisualsReadyTasks(previous: RenderManagerBase): void {
		for (const task of previous.afterVisualsReadyTasks)
			this.appendAfterVisualsReady(task);
		previous.afterVisualsReadyTasks = [];
	}

	/// Content to show arrived from outside the tiles. Run the waiting tasks.
	markVisualsReady(): void {
		if (!this.visualsReady) this.setVisualsReady();
	}

	protected setVisualsReady(): void {
		this.visualsReady = true;
		while (this.afterVisualsReadyTasks.length > 0) {
			const task = this.afterVisualsReadyTasks.shift();
			task();
		}
	}

	// -- rendering / drawing --
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	updateOverlayMessages(): void {}

	// -- transactions (delta processing) --
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	beginTransaction(): void {}
	endTransaction(callback: any = null): void {
		if (callback) callback();
	}
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	sendProcessedResponse(): void {}
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	onWorkerEndTransaction(_e: any): void {}
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	onWorkerError(_e: any): void {}

	// -- pre-fetching --
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	resetPreFetching(_resetBorder: boolean): void {}
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	clearPreFetch(): void {}
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	initPreFetchAdjacentTiles(): void {}

	// -- memory / cache --
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	pruneTiles(): void {}
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	reclaimGraphicsMemory(): void {}
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	discardAllCache(): void {}
	/// The tiles held.
	tileCount(): number {
		return 0;
	}
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	markThumbnailStale(): void {}

	// -- debug --
	// Tile state change subscribers. Static, so a subscriber survives the
	// instance being replaced when the document type becomes known. Nothing
	// subscribes unless the preload map debug overlay is on, so notifying
	// costs a length check.
	private static tileStateListeners: Array<() => void> = [];

	onTileStateChanged(callback: () => void): void {
		RenderManagerBase.tileStateListeners.push(callback);
	}

	offTileStateChanged(callback: () => void): void {
		const index = RenderManagerBase.tileStateListeners.indexOf(callback);
		if (index >= 0) RenderManagerBase.tileStateListeners.splice(index, 1);
	}

	/// Tell subscribers that some tile's state changed: created, destroyed,
	/// invalidated, requested, or given new content.
	protected notifyTileStateChanged(): void {
		for (const callback of RenderManagerBase.tileStateListeners) callback();
	}

	// eslint-disable-next-line @typescript-eslint/no-empty-function
	setDebugDeltas(_state: boolean): void {}
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	refreshTilesInBackground(): void {}

	// -- tile lookup --
	get(_coords: TileCoordData): Tile {
		return null;
	}
	getTiles(): Map<string, Tile> {
		return new Map();
	}
	isValidTile(_coords: TileCoordData): boolean {
		return false;
	}

	// -- geometry --
	pxBoundsToTileRange(_bounds: any): cool.Bounds {
		// An empty range, with max below min, so that a range loop that
		// counts up from min to max runs zero times.
		return new cool.Bounds(new cool.Point(0, 0), new cool.Point(-1, -1));
	}
	expandTileRange(range: cool.Bounds): cool.Bounds {
		return range;
	}
	predictTilesToSlurp(): number {
		return 0;
	}

	// -- invalidation --
	overlapInvalidatedRectangleWithView(
		_part: PartNumber,
		_mode: number,
		_wireId: number,
		_invalidatedRectangle: cool.SimpleRectangle,
		_textMsg: string,
		// eslint-disable-next-line @typescript-eslint/no-empty-function
	): void {}
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	invalidateTile(_key: string, _wireId: number): void {}

	// -- update / fetch --
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	update(_center: any = null, _zoom: number = null): void {}
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	updateOnChangePart(): void {}
	updateFileBasedView(
		_checkOnly: boolean = false,
		_zoomFrameBounds: any = null,
		_forZoom: any = null,
	): TileCoordData[] {
		return [];
	}
	checkRequestTiles(
		_currentCoordList: TileCoordData[],
		_sendTileCombine: boolean = true,
	): TileCoordData[] {
		return [];
	}
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	requestVisibleTiles(_currentCoordList: TileCoordData[]): void {}
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	showVisibleTiles(_currentCoordList: TileCoordData[]): void {}

	// -- message handling --
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	onTileMsg(_textMsg: string, _img: any): void {}
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	onTileGoneMsg(_textMsg: string): void {}

	// -- expiry / touch --
	getExpiryFactor(_tile: Tile): number {
		return 0;
	}
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	touchImage(_tile: Tile): void {}

	// -- vector rendering --
	/// Whether the view draws the objects of slides or drawing pages from vector primitives.
	drawsSlidesFromVectors(): boolean {
		return false;
	}

	/// Whether the client holds the drawing objects and selects, hit tests
	/// and moves them itself.
	drawsFromObjects(): boolean {
		return this.drawsSlidesFromVectors();
	}

	/// Which changes made here wait for the answers to the changes in flight.
	heldBackChanges(): HeldBackChanges {
		return 'none';
	}

	/// The message with object positions in the engine's placement.
	toEngine(message: string): string {
		return message;
	}

	/// True when the view draws the pages of the document from vector primitives. Unlike
	/// drawsSlidesFromVectors, it is also true for a text document, whose objects the server
	/// handles. A vector-drawn spreadsheet draws its cells in a section of its own and is false
	/// here.
	drawsFromPrimitives(): boolean {
		return false;
	}

	// Shows typed text before the engine answers. True when it shows.
	predictTextInsert(_text: string): boolean {
		return false;
	}

	// Removes characters before and after the caret before the engine answers. True when it
	// shows.
	predictTextDelete(_before: number, _after: number): boolean {
		return false;
	}

	// Breaks the paragraph at the caret before the engine answers. True when it shows.
	predictParagraphBreak(): boolean {
		return false;
	}

	// True for a text selection that the engine sent for the input up to inputSequence, when
	// a change that shows here is newer than that input.
	selectionPredatesEdits(_inputSequence: number | undefined): boolean {
		return false;
	}

	// True when the local caret is ahead of the update's input.
	keepPredictedCaret(_update: cool.CaretUpdate): boolean {
		return false;
	}

	// Takes in a message on its way to the engine, numbered already.
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	noteSentMessage(_message: string): void {}

	/// Takes in that the engine applied every input up to inputSequence and sent all that it
	/// changed.
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	inputApplied(_inputSequence: number): void {}

	// Returns true when a keystroke at the caret would be predicted.
	canPredictAtCaret(): boolean {
		return false;
	}

	// Moves the caret one character without the server, and with extend selects text to it.
	// True when it moved.
	moveCaretByCharacter(_step: cool.CaretStep, _extend?: boolean): boolean {
		return false;
	}

	// Moves the caret one word without the server, and with extend selects text to it. True
	// when it moved.
	moveCaretByWord(_step: cool.CaretStep, _extend?: boolean): boolean {
		return false;
	}

	// Moves the caret to the start or the end of its line without the server, and with extend
	// selects text to it. True when it is there.
	moveCaretToLineEdge(_step: cool.CaretStep, _extend?: boolean): boolean {
		return false;
	}

	// Moves the caret to the start or the end of the edited text without the server, and with
	// extend selects text to it. True when it is there.
	moveCaretToTextEdge(_step: cool.CaretStep, _extend?: boolean): boolean {
		return false;
	}

	// Moves the caret one line up or down without the server, and with extend selects text to
	// it. True when it moved.
	moveCaretByLine(_step: cool.CaretStep, _extend?: boolean): boolean {
		return false;
	}

	// Starts a drag that selects text without the server. True when the press is in the edited
	// text.
	startTextDrag(_x: number, _y: number, _hitId: number | undefined): boolean {
		return false;
	}

	// Selects the text from where the drag started to the mouse.
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	dragTextTo(_x: number, _y: number): void {}

	// eslint-disable-next-line @typescript-eslint/no-empty-function
	endTextDrag(): void {}

	/// True when (x, y), in document twips, lies outside the text where the running drag that
	/// selects text started. The selection made here stays inside that text.
	textDragLeavesItsText(_x: number, _y: number): boolean {
		return false;
	}

	/// The text frame at (x, y), in document twips, on a text document page drawn from vector
	/// primitives, or undefined.
	textFrameAt(_x: number, _y: number): number | undefined {
		return undefined;
	}

	// Puts the caret where a click lands in the edited text, without the server. True when it
	// moved.
	placeCaretAt(_x: number, _y: number, _hitId: number | undefined): boolean {
		return false;
	}

	// The pointer in front of a line of the edited text that has a bullet or a number, or
	// undefined elsewhere.
	labelPointerAt(
		_x: number,
		_y: number,
		_hitId: number | undefined,
	): string | undefined {
		return undefined;
	}

	// Selects the word under a double click in the edited text, without the server. True when
	// the word is selected.
	selectWordAt(_x: number, _y: number, _hitId: number | undefined): boolean {
		return false;
	}

	// Selects the paragraph under a triple click in the edited text, without the server. True
	// when the paragraph is selected.
	selectParagraphAt(
		_x: number,
		_y: number,
		_hitId: number | undefined,
	): boolean {
		return false;
	}

	requestThumbnail(
		_id: cool.PreviewId,
		_part: number,
		_mode: number,
		_maxWidth: number,
		_maxHeight: number,
		// eslint-disable-next-line @typescript-eslint/no-empty-function
	): void {}

	/// The vector content of a part, or undefined when none is held.
	requestPart(
		_part: number,
		_mode: number,
	): cool.VectorPrimitivesData | undefined {
		return undefined;
	}

	partIdAt(_part: number, _mode: number): cool.VectorPartGuid | undefined {
		return undefined;
	}

	renderInto(
		_context: CanvasRenderingContext2D,
		_data: cool.VectorPrimitivesData,
		_options?: cool.VectorRenderOptions,
		// eslint-disable-next-line @typescript-eslint/no-empty-function
	): void {}

	/// Takes that object into the part as created here, until the engine reports it; answers
	/// whether it could. dropped runs where it goes again with no report of it.
	addProvisionalObject(
		_partId: cool.VectorPartGuid,
		_object: cool.SlideObject,
		_wait: number,
		_dropped?: () => void,
	): boolean {
		return false;
	}

	/// Starts this view's edit of the text in the entry with that id here, as the engine starts
	/// it: the caret at the start of its first paragraph, shown. Answers whether it could.
	beginLocalTextEdit(_partId: cool.VectorPartGuid, _entryId: number): boolean {
		return false;
	}

	/// Starts this view's edit of the text of the object hitId for a press at (x, y), in
	/// document twips. Answers whether it could.
	beginTextEditAt(_x: number, _y: number, _hitId: number | undefined): boolean {
		return false;
	}

	/// Ends this view's text edit here. Answers the edited object, or undefined where the end
	/// is left to the engine.
	endTextEditHere(): number | undefined {
		return undefined;
	}

	/// True when a press at (x, y), in document twips, lands on the text of this view's running
	/// edit, or when that is not known here.
	pressIsInEditedText(_x: number, _y: number): boolean {
		return true;
	}

	/// True while the text edit of this view on objectId ended here and the engine has not
	/// answered for it yet.
	textEditEndedHere(_objectId: number | undefined): boolean {
		return false;
	}

	/// True while the caret shown belongs to a text edit of this view that started here and
	/// that the engine has not reported yet.
	caretOfUnreportedEdit(): boolean {
		return false;
	}

	/// True while the text edit of this view holds input that the engine has not answered: an
	/// edit started here, or text typed into it.
	editAwaitsTheEngine(): boolean {
		return false;
	}

	/// Notes that the selection change that ends this view's text edit went out with that input
	/// sequence number while the edit held input that the engine had not answered.
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	editEndsAt(_sequence: number): void {}

	/// True for a report of the engine about this view's text edit that a selection change
	/// ended: one numbered below that change while the engine has not answered the change.
	reportsEndedEdit(_inputSequence: number | undefined): boolean {
		return false;
	}

	/// Starts this view's edit of the text of the selected object objectId for typing on it.
	/// Answers whether it could.
	beginTextEditByTyping(_objectId: number): boolean {
		return false;
	}

	/// True when a single press at (x, y), in document twips, on the object hitId lands on its
	/// text.
	pressEditsTextAt(
		_x: number,
		_y: number,
		_hitId: number | undefined,
	): boolean {
		return false;
	}

	/// Asks for the images and fonts those objects name, for that owner, where they are not held.
	useResourcesOf(_owner: string, _objects: cool.SlideObject[]): void {
		// A view that draws no objects holds no images or fonts.
	}

	/// Makes the images and fonts those objects name all that owner uses, and asks for the ones
	/// that are not held; an image that no owner uses any more goes.
	useOnlyResourcesOf(_owner: string, _objects: cool.SlideObject[]): void {
		// A view that draws no objects holds no images or fonts.
	}

	/// Forgets what that owner uses; an image that only it used goes.
	releaseResourcesOf(_owner: string): void {
		// A view that draws no objects holds no images or fonts.
	}

	/// Takes those objects out of the part as deleted here, until the engine reports it; answers
	/// whether it could.
	deleteLocally(
		_partId: cool.VectorPartGuid,
		_objectIds: number[],
		_wait: number,
	): boolean {
		return false;
	}

	/// The engine refused a delete made here: the one of those objects where they are named,
	/// else the oldest one.
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	deleteRefused(_objectIds?: number[]): void {}

	renderObjectsWith(
		_context: CanvasRenderingContext2D,
		_data: cool.VectorPrimitivesData,
		_objectIds: number[],
		_matrix: cool.Matrix2D,
		// eslint-disable-next-line @typescript-eslint/no-empty-function
	): void {}

	renderPrimitives(
		_context: CanvasRenderingContext2D,
		_data: cool.VectorPrimitivesData,
		_primitives: cool.Primitive[],
		// eslint-disable-next-line @typescript-eslint/no-empty-function
	): void {}

	/// Draw one paragraph of an object's text alone, in the colors and text look given. The
	/// context transform maps the part's twips to the target pixels.
	renderObjectParagraph(
		_context: CanvasRenderingContext2D,
		_data: cool.VectorPrimitivesData,
		_objectId: number,
		_paragraph: number,
		_options?: cool.ParagraphRenderOptions,
		// eslint-disable-next-line @typescript-eslint/no-empty-function
	): void {}

	renderPlaceholderAids(
		_context: CanvasRenderingContext2D,
		_data: cool.VectorPrimitivesData,
		// eslint-disable-next-line @typescript-eslint/no-empty-function
	): void {}

	/// The color that automatic text has at the caret of this view, or undefined when the text at
	/// the caret is not known here.
	caretColor(): string | undefined {
		return undefined;
	}

	/// The color the text run is drawn in, with no animation color in its place.
	textColorOf(
		_data: cool.VectorPrimitivesData,
		primitive:
			cool.TextSimplePortionPrimitive | cool.TextDecoratedPortionPrimitive,
	): string {
		return primitive.fontcolor;
	}

	// eslint-disable-next-line @typescript-eslint/no-empty-function
	setHiddenLayers(_layers: unknown): void {}

	// eslint-disable-next-line @typescript-eslint/no-empty-function
	drawnElsewhere(_objectIds: number[]): void {}

	drawnElsewhereVersion(): number {
		return 0;
	}

	// eslint-disable-next-line @typescript-eslint/no-empty-function
	setViewOnlyEntry(_name: string, _entry: cool.SlideObject | undefined): void {}

	viewOnlyVersion(): number {
		return 0;
	}

	isPartDrawable(_part: number, _mode: number): boolean {
		return false;
	}

	requestPartById(
		_partId: cool.VectorPartGuid,
		_mode: number,
	): cool.VectorPrimitivesData | undefined {
		return undefined;
	}

	isPartDrawableById(_partId: cool.VectorPartGuid, _mode: number): boolean {
		return false;
	}

	isLayerVisible(_layer: number): boolean {
		return true;
	}

	/// The decoded image of that checksum, or undefined where the content draws no images or
	/// the image is not decoded yet.
	imageFor(_checksum: number): HTMLImageElement | undefined {
		return undefined;
	}

	// eslint-disable-next-line @typescript-eslint/no-empty-function
	onVectorChanged(_callback: VectorChangeListener): void {}

	// eslint-disable-next-line @typescript-eslint/no-empty-function
	offVectorChanged(_callback: () => void): void {}

	// eslint-disable-next-line @typescript-eslint/no-empty-function
	changedHere(): void {}

	handleVectorPrimitivesResponse(
		_values: cool.VectorPrimitivesResponse,
		// eslint-disable-next-line @typescript-eslint/no-empty-function
	): void {}

	handleVectorRenderingGraphicsResponse(
		_values: cool.VectorRenderingGraphicsResponse,
		// eslint-disable-next-line @typescript-eslint/no-empty-function
	): void {}

	handleVectorRenderingFontResponse(
		_values: cool.VectorRenderingFontResponse,
		// eslint-disable-next-line @typescript-eslint/no-empty-function
	): void {}

	handleVectorPrimitivesDelta(
		_values: cool.VectorPrimitivesResponse,
		// eslint-disable-next-line @typescript-eslint/no-empty-function
	): void {}

	// eslint-disable-next-line @typescript-eslint/no-empty-function
	partListChanged(): void {}

	/// Changes may have been missed while away, so ask again for what is held.
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	revalidateCachedParts(): void {}

	/// Answers to requests sent before a reconnect never come.
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	forgetRequestsInFlight(): void {}

	// eslint-disable-next-line @typescript-eslint/no-empty-function
	clearCachedPart(_partId: cool.VectorPartGuid): void {}

	// eslint-disable-next-line @typescript-eslint/no-empty-function
	clearAllParts(): void {}

	// eslint-disable-next-line @typescript-eslint/no-empty-function
	refreshTheme(): void {}

	// -- redraw --
	redraw(): RenderManagerBase {
		return this;
	}
}
