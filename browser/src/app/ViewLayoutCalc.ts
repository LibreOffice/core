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

class ViewLayoutCalc extends ViewLayoutBase {
	public readonly type: string = 'ViewLayoutCalc';

	// The shortest time between two visible area messages sent while the view scrolls.
	private static readonly visibleAreaRequestIntervalMs: number = 200;

	// The time of the last visible area message, in performance.now() milliseconds.
	private lastVisibleAreaRequestTime: number = -Infinity;

	// Runs after a scroll that sent no visible area message, until the interval has passed.
	// Null otherwise.
	private visibleAreaRequestTimer: ReturnType<typeof setTimeout> | null = null;

	constructor() {
		super();
	}

	private isRTL(): boolean {
		const docLayer = app.map._docLayer;
		return !!(docLayer && docLayer.isCalcRTL && docLayer.isCalcRTL());
	}

	private splitAwareOffset(
		coord: number,
		viewedStart: number,
		split: number,
	): number {
		if (coord < split) return coord;
		const scrolled = coord - viewedStart;
		if (scrolled < split) return split;
		return scrolled;
	}

	// In RTL Calc the document origin (column A) sits at the right edge of
	// the document area, so a point's view X must be mirrored across the
	// document anchor's horizontal extent. LTR matches the base class.
	public override documentToViewX(point: cool.SimplePoint): number {
		const splitX = app.calc.splitCoordinate ? app.calc.splitCoordinate.pX : 0;
		const offset = this.splitAwareOffset(
			point.pX,
			this._viewedRectangle.pX1,
			splitX,
		);

		if (this.isRTL()) {
			return (
				this._documentAnchorPosition[0] +
				this.getDocumentAnchorSection().size[0] -
				offset
			);
		}
		return offset + this._documentAnchorPosition[0];
	}

	public override documentToViewY(point: cool.SimplePoint): number {
		const splitY = app.calc.splitCoordinate ? app.calc.splitCoordinate.pY : 0;
		const offset = this.splitAwareOffset(
			point.pY,
			this._viewedRectangle.pY1,
			splitY,
		);
		return offset + this._documentAnchorPosition[1];
	}

	/// The view in core pixels of the document, and the panes of it that a split shows; the view
	/// alone is the one pane without a split. The frozen panes end where the canvas shows them
	/// end when shown is true, and where they end in the view otherwise.
	private viewAndPanes(shown: boolean = false): {
		view: cool.Bounds;
		panes: cool.Bounds[];
	} {
		const r = this._viewedRectangle;
		const view = new cool.Bounds(
			new cool.Point(r.pX1, r.pY1),
			new cool.Point(r.pX1 + r.pWidth, r.pY1 + r.pHeight),
		);
		const split = app.map._docLayer.getSplitPanesContext();
		if (!split) return { view: view, panes: [view] };
		// A zoom animation frame shows the frozen panes scaled by the scale of the frame.
		let splitScale = 1;
		const painter = app.map._docLayer._painter;
		if (shown && painter && painter._inZoomAnim)
			splitScale = painter.zoomFrameScale() ?? 1;
		return { view: view, panes: split.getPxBoundList(view, splitScale) };
	}

	/*
		A frozen pane does not scroll while the rest of the sheet does, so the drawing is made
		once in each pane and cut to it, with the panes that the cells are drawn in. The start of
		the sheet can be out of view, and each pane counts from where it would lie. The panes
		follow the view as it is, also while a zoom runs, as the drawing of other documents does.
		The start of the document sits at the right edge in RTL, and the X of the document grows
		to the left from there.
	*/
	public override drawInTwips(
		context: CanvasRenderingContext2D,
		draw: () => void,
	): void {
		const { view: viewBounds, panes: paneBoundsList } = this.viewAndPanes(true);
		viewBounds.round();
		const anchor = this._documentAnchorPosition;
		const width = this.getDocumentAnchorSection().size[0];
		const rightToLeft = this.isRTL();
		for (const paneBounds of paneBoundsList) {
			// The pane offset in canvas pixels, computed as in the tiles section.
			paneBounds.round();
			const offset = paneBounds.getTopLeft();
			offset.x = Math.min(offset.x, viewBounds.min.x);
			offset.y = Math.min(offset.y, viewBounds.min.y);
			const left =
				rightToLeft ?
					anchor[0] + width - (paneBounds.max.x - offset.x)
				:	anchor[0] + paneBounds.min.x - offset.x;

			context.save();
			context.setTransform(1, 0, 0, 1, 0, 0);
			context.beginPath();
			context.rect(
				left,
				anchor[1] + paneBounds.min.y - offset.y,
				paneBounds.max.x - paneBounds.min.x,
				paneBounds.max.y - paneBounds.min.y,
			);
			context.clip();
			context.translate(
				rightToLeft ? anchor[0] + width + offset.x : anchor[0] - offset.x,
				anchor[1] - offset.y,
			);
			context.scale(
				rightToLeft ? -app.twipsToPixels : app.twipsToPixels,
				app.twipsToPixels,
			);
			draw();
			context.restore();
		}
	}

	// The X of the document grows to the left in RTL.
	public override documentToViewDirection(direction: cool.Point): cool.Point {
		return this.isRTL() ? new cool.Point(-direction.x, direction.y) : direction;
	}

	public override documentToViewAngle(angle: number): number {
		return this.isRTL() ? Math.PI - angle : angle;
	}

	public override canvasToDocumentPoint(
		point: cool.SimplePoint,
	): cool.SimplePoint {
		const result = point.clone();

		if (this.isRTL()) {
			result.pX =
				this._documentAnchorPosition[0] +
				this.getDocumentAnchorSection().size[0] +
				this._viewedRectangle.pX1 -
				point.pX;
		} else {
			result.pX =
				point.pX + this._viewedRectangle.pX1 - this._documentAnchorPosition[0];
		}
		result.pY =
			point.pY + this._viewedRectangle.pY1 - this._documentAnchorPosition[1];

		return result;
	}

	// A zoom keeps the cell the user works in on screen: the anchor is the top
	// left corner of the cell cursor, or the middle of a cell selection when
	// there is no cell cursor in view. With neither on screen the middle of the
	// view (the base class anchor) is kept.
	public override zoomAnchorPoint(): cool.SimplePoint {
		const cursor = app.calc.cellCursor.rectangle;
		if (cursor && this._viewedRectangle.containsPoint([cursor.x1, cursor.y1]))
			return new cool.SimplePoint(cursor.x1, cursor.y1);

		const selection = app.map._docLayer._cellSelectionArea;
		if (selection && this._viewedRectangle.containsPoint(selection.center)) {
			const center = selection.center;
			return new cool.SimplePoint(center[0], center[1]);
		}

		return super.zoomAnchorPoint();
	}

	// Push the current viewed rectangle into the sheet geometry's view limits,
	// which feed the in-view row and column range and group collection. The
	// rectangle is authoritative even mid-scroll, before the map catches up.
	public override refreshViewArea(): void {
		const docLayer = app.map && app.map._docLayer;
		if (!docLayer || !docLayer.sheetGeometry) return;

		const rectangle = this._viewedRectangle;
		docLayer.sheetGeometry.setViewArea(
			new cool.Point(rectangle.x1, rectangle.y1),
			new cool.Point(rectangle.width, rectangle.height),
		);
	}

	// Calc needs splitx/splity so the server renders frozen and split panes
	// correctly.
	protected override clientVisibleAreaMessage(): string {
		const splitPosition = app.map._docLayer._corePixelsToTwips(
			app.map._docLayer._splitPanesContext ?
				app.map._docLayer._splitPanesContext.getSplitPos()
			:	new cool.Point(0, 0),
		);

		return (
			super.clientVisibleAreaMessage() +
			' splitx=' +
			Math.round(splitPosition.x) +
			' splity=' +
			Math.round(splitPosition.y)
		);
	}

	// The splitters are placed from the visible area, so they follow it.
	protected override onVisibleAreaChanged(): void {
		if (app.map._docLayer._ySplitter)
			app.map._docLayer._ySplitter.onPositionChange();
		if (app.map._docLayer._xSplitter)
			app.map._docLayer._xSplitter.onPositionChange();
	}

	public override refreshScrollProperties(): any {
		const documentAnchor = this.getDocumentAnchorSection();
		const scrollProps = this.scrollProperties;

		// The railway is drawn across the whole document anchor, so a frozen
		// row or column never leaves a gap in it.
		scrollProps.horizontalScrollRailwayOffset = documentAnchor.myTopLeft[0];
		scrollProps.horizontalScrollRailwayLength =
			documentAnchor.size[0] - scrollProps.horizontalScrollRightOffset;
		scrollProps.verticalScrollRailwayOffset = documentAnchor.myTopLeft[1];
		scrollProps.verticalScrollRailwayLength = documentAnchor.size[1];

		// The thumb only travels across the scrollable part, past any
		// frozen/split panes, since that part of the view never moves.
		scrollProps.xOffset = documentAnchor.myTopLeft[0];
		scrollProps.yOffset = documentAnchor.myTopLeft[1];

		const splitPanesContext: any = app.map.getSplitPanesContext();
		let splitX = 0;
		let splitY = 0;
		if (splitPanesContext) {
			const splitPos = splitPanesContext.getSplitPos();
			splitX = Math.round(splitPos.x * app.dpiScale);
			splitY = Math.round(splitPos.y * app.dpiScale);
		}
		scrollProps.xOffset += splitX;
		scrollProps.yOffset += splitY;

		scrollProps.horizontalScrollLength =
			documentAnchor.size[0] - splitX - scrollProps.horizontalScrollRightOffset;
		scrollProps.verticalScrollLength = documentAnchor.size[1] - splitY;

		this.calculateTheScrollSizes();

		// The ratio maps scrollbar-track pixels to view-space pixels.
		// ScrollSection.quickScroll* multiplies its pointer delta by this
		// ratio before calling scroll(), so scroll() always receives
		// view-space deltas regardless of entry point (wheel, drag, keys).
		scrollProps.horizontalScrollRatio = ViewLayoutCalc.trackToViewRatio(
			this.viewSize.pX,
			documentAnchor.size[0],
			scrollProps.horizontalScrollLength,
			scrollProps.horizontalScrollSize,
		);
		scrollProps.verticalScrollRatio = ViewLayoutCalc.trackToViewRatio(
			this.viewSize.pY,
			documentAnchor.size[1],
			scrollProps.verticalScrollLength,
			scrollProps.verticalScrollSize,
		);

		// Project the current scroll position onto the scrollbar track.
		scrollProps.startX =
			scrollProps.xOffset +
			ViewLayoutCalc.viewToTrack(
				scrollProps.viewX,
				this.viewSize.pX,
				documentAnchor.size[0],
				scrollProps.horizontalScrollLength,
				scrollProps.horizontalScrollSize,
			);
		scrollProps.startY =
			scrollProps.yOffset +
			ViewLayoutCalc.viewToTrack(
				scrollProps.viewY,
				this.viewSize.pY,
				documentAnchor.size[1],
				scrollProps.verticalScrollLength,
				scrollProps.verticalScrollSize,
			);

		scrollProps.verticalScrollStep = documentAnchor.size[1] / 2;
		scrollProps.horizontalScrollStep = documentAnchor.size[0] / 2;
	}

	private static trackToViewRatio(
		viewSize: number,
		anchorSize: number,
		trackLen: number,
		trackSize: number,
	): number {
		const num = viewSize - anchorSize;
		const den = trackLen - trackSize;
		return den > 0 ? num / den : 1;
	}

	private static viewToTrack(
		viewPos: number,
		viewSize: number,
		anchorSize: number,
		trackLen: number,
		trackSize: number,
	): number {
		const maxView = Math.max(0, viewSize - anchorSize);
		const trackMax = Math.max(0, trackLen - trackSize);
		if (maxView <= 0 || trackMax <= 0) return 0;
		return (viewPos / maxView) * trackMax;
	}

	// pX, pY are view-space deltas in screen (canvas) pixels, from a relative
	// scroll (wheel, scrollbar, auto-scroll). In RTL a rightward screen delta
	// moves the document the other way, so mirror X here - at the screen-input
	// boundary - and keep the document-space core direction-agnostic.
	public override scroll(
		pX: number,
		pY: number,
		userIsScrolling: boolean = false,
	): boolean {
		if (this.isRTL()) pX = -pX;
		const scrolled = this.scrollByDocumentDelta(pX, pY);

		// Following our own cursor only holds while the cursor is on screen.
		if (userIsScrolling) app.updateFollowingUsers();
		return scrolled;
	}

	// The scroll position is scrollProperties.viewX and viewY, in canvas (core)
	// pixels. Calc's viewed rectangle is the frame placed at that position, so it
	// is rebuilt from there whenever the position or the frame size changes.
	// Assigning through the property rather than the field keeps the section
	// container refresh and the previous-rectangle bookkeeping.
	public rebuildViewedRectangle(): void {
		const frame = this.frameSize;

		// A document container that is hidden or not laid out yet has no frame, so
		// there is nowhere to place it and the current rectangle stays.
		if (frame.pX <= 0 || frame.pY <= 0) return;

		this.clampScrollPosition(frame);

		this.viewedRectangle = cool.SimpleRectangle.fromCorePixels([
			this.scrollProperties.viewX,
			this.scrollProperties.viewY,
			frame.pX,
			frame.pY,
		]);
	}

	// Keep the scroll position inside the range the document spans at the current
	// frame size, [0, view size - frame]. A frame that grows - a larger window, a
	// sidebar or a ribbon that closes, the on-screen keyboard going down - makes
	// that range smaller, while the position stays where the last scroll left it.
	private clampScrollPosition(frame: cool.SimplePoint): void {
		const maxX = Math.max(0, this.viewSize.pX - frame.pX);
		const maxY = Math.max(0, this.viewSize.pY - frame.pY);

		this.scrollProperties.viewX = Math.min(
			maxX,
			Math.max(0, this.scrollProperties.viewX),
		);
		this.scrollProperties.viewY = Math.min(
			maxY,
			Math.max(0, this.scrollProperties.viewY),
		);
	}

	// Calc has one shape for the viewed rectangle, so both a scroll and a zoom
	// arrive at it the same way.
	protected override refreshVisibleAreaRectangle(): void {
		this.rebuildViewedRectangle();
	}

	// pX, pY are document-space scroll deltas in canvas (core) pixels (no RTL
	// mirroring). Clamps to the scrollable range, moves the scroll position and
	// refreshes headers/cursor/tiles. Both scroll() (screen input) and
	// scrollTo() (absolute document position) funnel through here. Returns true
	// when the scroll position changed.
	private scrollByDocumentDelta(pX: number, pY: number): boolean {
		const documentAnchor = this.getDocumentAnchorSection();

		const prevX = this.scrollProperties.viewX;
		const prevY = this.scrollProperties.viewY;
		let newX = prevX;
		let newY = prevY;

		if (pX !== 0 && this.canScrollHorizontal(documentAnchor)) {
			const maxView = Math.max(0, this.viewSize.pX - documentAnchor.size[0]);
			newX = Math.max(0, Math.min(maxView, prevX + pX));
		}

		if (pY !== 0 && this.canScrollVertical(documentAnchor)) {
			const maxView = Math.max(0, this.viewSize.pY - documentAnchor.size[1]);
			newY = Math.max(0, Math.min(maxView, prevY + pY));
		}

		if (newX === prevX && newY === prevY) return false;

		this.scrollProperties.viewX = newX;
		this.scrollProperties.viewY = newY;
		this.rebuildViewedRectangle();

		// Row/column headers recompute their visible entries from the viewed
		// rectangle. They used to do this off the leaflet map 'move' event;
		// drive it from the layout so scrolling stays correct without the map.
		this.refreshHeaders();

		// The blinking DOM text cursor (only attached while editing a cell)
		// repositions itself from the viewed rectangle. It also used the map
		// 'move' event; drive it from the layout instead.
		this.refreshTextCursor();

		// The last scroll of a run can land inside the interval and send nothing. The timer runs
		// out just after the interval has passed, so the area where the scroll settles goes out
		// then.
		if (this.visibleAreaRequestTimer !== null) {
			app.timerRegistry.clearTimeout(this.visibleAreaRequestTimer);
			this.visibleAreaRequestTimer = null;
		}
		if (!this.requestVisibleArea())
			this.visibleAreaRequestTimer = app.timerRegistry.setTimeout(
				'calc-visible-area-request',
				() => {
					this.visibleAreaRequestTimer = null;
					// The document can have changed its layout while the time ran.
					if (app.activeDocument?.activeLayout === this)
						this.requestVisibleArea();
				},
				this.lastVisibleAreaRequestTime +
					ViewLayoutCalc.visibleAreaRequestIntervalMs -
					performance.now() +
					5,
			);

		this.onViewMoved();
		return true;
	}

	// Tell the server about the visible area and ask for its tiles at most once per
	// visibleAreaRequestIntervalMs. A call that lands inside that time shows the tiles the
	// browser already holds. Returns whether the area was sent.
	private requestVisibleArea(): boolean {
		const now = performance.now();
		if (
			now - this.lastVisibleAreaRequestTime <
			ViewLayoutCalc.visibleAreaRequestIntervalMs
		) {
			this.refreshCurrentCoordList();
			RenderManager.showVisibleTiles(this.currentCoordList);
			return false;
		} else {
			this.lastVisibleAreaRequestTime = now;
			this.sendClientVisibleArea();

			// Request the tiles that cover the new visible area and mark the
			// already-loaded ones current.
			this.refreshTiles();

			// Then request the tiles ahead of the view in the direction it moved.
			RenderManager.initPreFetchAdjacentTiles();
			return true;
		}
	}

	// Refresh the visible-tile list from the viewed rectangle and hand it to
	// the tile manager, which fetches the missing tiles and marks the loaded
	// ones current. Public so the tile manager can drive it from update() for
	// invalidation-triggered refetches (see BitmapTileManager.update).
	public refreshTiles(): void {
		this.refreshCurrentCoordList();
		RenderManager.requestVisibleTiles(this.currentCoordList);
	}

	// Calc scrolls by moving the viewed rectangle. It holds the plain scroll
	// offset in core pixels, with no centring, so it is the viewport.
	public override getViewportCorePixelBounds(): cool.Bounds {
		const rect = this._viewedRectangle;
		return new cool.Bounds(
			new cool.Point(rect.pX1, rect.pY1),
			new cool.Point(rect.pX1 + rect.pWidth, rect.pY1 + rect.pHeight),
		);
	}

	// pX, pY are absolute view-space positions in canvas (core) pixels. This is
	// an absolute document-space move, so it bypasses scroll()'s RTL screen
	// mirroring and applies the delta directly.
	public override scrollTo(pX: number, pY: number): void {
		const deltaX = pX - this.scrollProperties.viewX;
		const deltaY = pY - this.scrollProperties.viewY;
		if (deltaX !== 0 || deltaY !== 0)
			this.scrollByDocumentDelta(deltaX, deltaY);
	}

	// Recompute the visible entries of the row and column headers after a
	// scroll. _updateCanvas() refreshes each header's HeaderInfo from the
	// current viewed rectangle and requests a redraw; onDraw stays draw-only.
	private refreshHeaders(): void {
		const rowHeader = app.sectionContainer.getSectionWithName(
			app.CSections.RowHeader.name,
		) as any;
		const columnHeader = app.sectionContainer.getSectionWithName(
			app.CSections.ColumnHeader.name,
		) as any;
		if (rowHeader) rowHeader._updateCanvas();
		if (columnHeader) columnHeader._updateCanvas();
	}

	// Reposition the blinking DOM text cursor after a scroll. update() reads
	// the text cursor rectangle and viewed rectangle and handles its own
	// visibility; it is a no-op when no cursor marker is attached.
	private refreshTextCursor(): void {
		const cursorMarker = (app.map as any)?._docLayer?._cursorMarker;
		if (cursorMarker) cursorMarker.update();
	}

	// Build the list of tiles covering the visible area from the viewed
	// rectangle. The base version hard-codes part 0; Calc tiles are per-sheet,
	// so the coordinates must carry the selected part or the visible sheet's
	// tiles are never fetched. The grid covers exactly the visible tiles (no
	// margin): checkRequestTiles() marks every listed tile current
	// (distanceFromView 0), and the coherency-pause resume waits on all such
	// tiles, so the list holds on-screen tiles only.
	protected override refreshCurrentCoordList(): void {
		this.currentCoordList.length = 0;

		const zoom = Math.round(app.map.getZoom());
		const tileSize = RenderManager.tileSize;
		const part = app.map._docLayer.getSelectedPart();

		// With frozen rows/columns the fixed panes show cells at fixed document
		// positions that lie outside the scrolled rectangle, so the list covers
		// every split pane on screen, not just the free pane. getPxBoundList
		// returns the single viewport rectangle when no split is active, and only
		// ever returns visible pane regions, so the list holds on-screen tiles
		// only.
		const boundList = this.viewAndPanes().panes;

		const added = new Set<string>();
		for (const bounds of boundList) {
			const tl = bounds.getTopLeft();
			const br = bounds.getBottomRight();
			const startCol = Math.floor(tl.x / tileSize);
			const startRow = Math.floor(tl.y / tileSize);
			// Tile of the last visible pixel; the difference is the inclusive count
			// pushTileGrid iterates with (<= columnCount / <= rowCount).
			const endCol = Math.floor((br.x - 1) / tileSize);
			const endRow = Math.floor((br.y - 1) / tileSize);

			this.pushTileGrid(
				startCol * tileSize,
				startRow * tileSize,
				endCol - startCol,
				endRow - startRow,
				zoom,
				tileSize,
				part,
				added,
			);
		}
	}
}
