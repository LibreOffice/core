/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */
// A part identifier: the string tiles and part-carrying messages name a part
// by. For a presentation or drawing document it is the page's GUID in braced
// form; for other document types it is the part's index in decimal form. The
// brand keeps a plain index from being stored or passed where a part
// identifier belongs: get one from getPartFromIndex or getSelectedPart, or go
// through the index for order.
type PartNumber = string & { readonly __partNumberBrand: 'PartNumber' };

interface PainterInterface {
	update(): void;
	_addTilePixelGridSection(): void;
	_removeTilePixelGridSection(): void;
	_addPreloadMap(): void;
	_removePreloadMap(): void;
	_addSplitsSection(): void;
	_removeSplitsSection(): void;
	_addDebugOverlaySection(): void;
	_removeDebugOverlaySection(): void;
	/// True while a zoom animation runs.
	_inZoomAnim: boolean;
	/// The scale of the current zoom animation frame against the zoom it started from, undefined
	/// when no scale is known.
	zoomFrameScale(): number | undefined;
	_paintContext(): {
		viewBounds: cool.Bounds;
		paneBoundsList: cool.Bounds[];
		paneBoundsActive: boolean;
		splitPos: cool.Point;
	};
}

interface DocLayerInterface {
	_toolbarCommandValues: any;

	_getViewId(): string;
	_painter: PainterInterface;
	_docType: string;
	_coreMousePointer: string;

	/// Drops the tiles that are held and asks for the ones the view needs now.
	_requestNewTiles(): void;

	/// Notifies the engine of the options of this view, which a new view starts without.
	reportViewOptions(): void;

	isCalc(): boolean;
	isWriter(): boolean;
	isImpress(): boolean;
	isMasterView?(): boolean;
	isCalcRTL(): boolean;

	_pixelsToTwips(cssPix: cool.PointLike): cool.PointLike;
	_internToTwips(normPoint: InternPointLike): cool.Point;

	/// The tickets get the number of the message that the event sends.
	_postMouseEvent(
		typ: string,
		x: number,
		y: number,
		count: number,
		buttons: number,
		modifier: number,
		tickets?: cool.InputTicket[],
	): void;
	postKeyboardEvent(typ: string, charCode: number, unoKeyCode: number): void;
	// Marks the next caret update of this view as the result of following a link.
	followNextCursorJump(): void;

	filterSlurpedMessage(e: SlurpMessageEvent): boolean;
	_documentInfo?: string;
	/// Spreadsheet only: the content of the cell under the cursor, as the formula bar shows
	/// it. Undefined until the first cell content arrives.
	_lastFormula?: string;

	removeAllViews(): void;
	_resetClientVisArea(): void;
	/// Forgets the requests for toolbar command values in flight, so each command is asked for
	/// again next time.
	_forgetToolbarCommandsRequests(): void;

	_onMessage(textMsg: string, img?: CoolHTMLImageElement): void;
	_resetCanonicalIdStatus(): void;
	_resetViewId(): void;
	_resetDocumentInfo(): void;

	options: {
		tileWidthTwips: number;
	};

	// Spreadsheet only
	sheetGeometry?: cool.SheetGeometry;
	_cellSelectionArea?: cool.SimpleRectangle | null;
	showTextSelection(rawRectangles: number[][]): void;
	selectCellsFrom(position: cool.SimplePoint): boolean;
	selectCellsTo(position: cool.SimplePoint): boolean;

	// True while the selection of the edited formula is the reference last picked into it.
	isPickingFormulaReference(): boolean;
	// The references of the edited formula on the shown sheet, the rectangle in tile twips. The
	// selection is the text span "start;end;startPara;endPara", null for a pick not yet in the text.
	getReferencesOnSheet(): {
		rectangle: cool.SimpleRectangle;
		selection: string | null;
		active: boolean;
	}[];
	// The view scroll offset saved at the start of a reconnect.
	_savedScrollPos?: cool.SimpleRectangle;
	// True while that saved offset still needs to be re-applied to the view.
	_restoringViewScroll?: boolean;
	// True while the stored messages in print twips are handled again, for example after the
	// sheet geometry changed.
	_isReplayingMessages: boolean;
	scrollToPos(pos: InternPointLike): void;
	// Scrolls the view by the offset the point holds.
	scrollByPoint(offset: cool.SimplePoint): void;

	_selectedPart: number;
	// The part identifier of the part at the given index: the string the
	// tiles of that part are keyed by. For a presentation or drawing document
	// it is the page's GUID; for other document types it is the index in
	// decimal form. Part identifiers carry no order, so nothing can be
	// computed from one. Go through the index for that. An empty string means
	// no part holds the given index.
	getPartFromIndex(index: number): PartNumber;
	// The current index of the part with the given part identifier, or -1
	// when no part carries it.
	getIndexFromPart(part: PartNumber): number;
	getSelectedPart(): PartNumber;
	_oleCSelections: CSelections;
	_shapeGridOffset: cool.SimplePoint;
	getFiledBasedViewVerticalOffset(): number;
	focus(acceptInput?: boolean): void;
	_updateCursorAndOverlay(): void;
	_twipsToPixels(twips: cool.Point): cool.Point;
	_allowViewJump(): boolean;
	_selectionContentRequest?: TimeoutHdl;
	recalculateZoomOnResize(): void;
	_splitPanesContext?: cool.SplitPanesContext;
	getSplitPanesContext(): cool.SplitPanesContext | undefined;
	_debug: DebugManager;
	_videoPosterManager?: VideoPosterManager;
	_canonicalIdInitialized: boolean;
	_gotFirstCellCursor?: boolean;
	_sendClientZoom(forceUpdate?: boolean): void;
	_emptyDeltaDiv?: HTMLDivElement;
	_partHeightTwips: number;
	_isZooming: boolean;
	_spaceBetweenParts: number;
	_partWidthTwips: number;
	_parts: number;
	_partDimensions?: cool.SimplePoint[];
	_fitWidthZoom(
		e?: { oldSize: number; newsize: number },
		maxZoom?: number,
		recalcFirstFit?: boolean,
	): void;
	_updateScrollLimits(allPages?: boolean): void;
	_corePixelsToTwips(corePixels: { x: number; y: number }): cool.Point;
	// Is this still in user?
	_ySplitter: any;
	_xSplitter: any;
	_cursorMarker?: Cursor;
	_syncTileContainerSize(): void;
	_postSelectTextEvent(type: string, x: number, y: number): void;
	_viewId: number;
	_openCommentWizard(annotation?: cool.Comment): void;
	_parseCellRange(cellRange: string): cool.Bounds;
	_cellRangeToTwipRect(cellRange: cool.Bounds): cool.Bounds;
	_checkSelectedPart(): void;
	requestNewFiledBasedViewTiles(): void;
	_docPixelSize: cool.PointLike;
	_closeMobileWizard(): void;
	_openMobileWizard(data: WidgetJSON): void;

	// TODO: window.L.Control.PartsPreview.
	_preview?: any;
	getCommentWizardStructure(
		menuStructure?: WidgetJSON,
		onlyThread?: any,
	): WidgetJSON;

	_resetReferencesMarks(type?: string): void;
	_clearReferences(): void;
	_clearSelections(calledFromSetPartHandler?: boolean): void;

	insertDroppedFile(
		name: string,
		mimetype: string,
		base64Data: string,
		x: number,
		y: number,
	): void;
}
