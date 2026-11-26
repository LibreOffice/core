// @ts-strict-ignore
/* -*- tab-width: 4 -*- */

/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */
/* See CanvasSectionContainer.ts for explanations. */

/* global L */

namespace cool {

export class TilesSection extends CanvasSectionObject {

	anchor: any = [[app.CSections.RulerSpacer.name, 'bottom', app.CSections.ColumnHeader.name, 'bottom', 'top'], [app.CSections.RowHeader.name, 'right', 'left']];
	expand: any = ['top', 'left', 'bottom', 'right'];
	processingOrder: number = app.CSections.Tiles.processingOrder;
	drawingOrder: number = app.CSections.Tiles.drawingOrder;
	zIndex: number = app.CSections.Tiles.zIndex;

	map: any;
	isJSDOM: boolean = false; // testing
	checkpattern: any;

	constructor () {
		super(app.CSections.Tiles.name);

		this.map = window.L.Map.THIS;

		this.sectionProperties.docLayer = this.map._docLayer;
		this.sectionProperties.tsManager = this.sectionProperties.docLayer._painter;
		this.sectionProperties.pageBackgroundInnerMargin = 0; // In core pixels. We don't want backgrounds to have exact same borders with tiles for not making them visible when tiles are rendered.
		this.sectionProperties.pageBackgroundBorderColor = 'lightgrey';
		this.sectionProperties.pageBackgroundTextColor = 'grey';
		this.sectionProperties.pageBackgroundFont = String(40 * app.roundedDpiScale) + 'px Arial';

		// Loading-state skeleton: for a subtle hint of a heading / cell content
		// drawn over a page's white background before tiles arrive.
		this.sectionProperties.skeletonHeadingColor = '#c8d2dc';
		this.sectionProperties.skeletonLineColor = '#dde3ea';

		this.isJSDOM = typeof window === 'object' && window.name === 'nodejs';

		this.checkpattern = this.makeCheckPattern();
	}

	private makeCheckPattern() {
		var canvas = document.createElement('canvas');
		canvas.width = 256;
		canvas.height = 256;
		var drawctx = canvas.getContext('2d');
		var patternOn = true;
		for (var y = 0; y < 256; y+=32) {
			for (var x = 0; x < 256; x+=32) {
				if (patternOn)
					drawctx.fillStyle = 'darkgray';
				else
					drawctx.fillStyle = 'gray';
				patternOn = !patternOn;
				drawctx.fillRect(x, y, 32, 32);
			}
			patternOn = !patternOn;
		}
		return canvas;
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	private paintWithPanes (tile: any, ctx: any, async: boolean): void {
		var tileTopLeft = tile.coords.getPos();
		var tileBounds = new cool.Bounds(tileTopLeft, tileTopLeft.add(new cool.Point(RenderManager.tileSize, RenderManager.tileSize)));

		for (var i = 0; i < ctx.paneBoundsList.length; ++i) {
			// co-ordinates of this pane in core document pixels
			var paneBounds = ctx.paneBoundsList[i];
			// co-ordinates of the main-(bottom right) pane in core document pixels
			var viewBounds = ctx.viewBounds;

			// into real pixel-land ...
			paneBounds.round();
			viewBounds.round();

			if (paneBounds.intersects(tileBounds)) {
				var paneOffset = paneBounds.getTopLeft(); // allocates
				// Cute way to detect the in-canvas pixel offset of each pane
				paneOffset.x = Math.min(paneOffset.x, viewBounds.min.x);
				paneOffset.y = Math.min(paneOffset.y, viewBounds.min.y);

				this.drawTileInPane(tile, tileBounds, paneBounds, paneOffset, this.context, async);
			}
		}
	}

	private beforeDraw(canvasCtx: CanvasRenderingContext2D): void {
		const mirrorTile: boolean = this.isCalcRTL();
		if (mirrorTile) {
			canvasCtx.save();
			canvasCtx.translate(this.size[0], 0);
			canvasCtx.scale(-1, 1);
		}
	}

	private afterDraw(canvasCtx: CanvasRenderingContext2D): void {
		const mirrorTile: boolean = this.isCalcRTL();
		if (mirrorTile) {
			canvasCtx.restore();
		}
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	private drawTileInPane (tile: any, tileBounds: any, paneBounds: any, paneOffset: any, canvasCtx: CanvasRenderingContext2D, clearBackground: boolean): void {
		// intersect - to avoid state thrash through clipping
		var crop = new cool.Bounds(tileBounds.min, tileBounds.max);
		crop.min.x = Math.max(paneBounds.min.x, tileBounds.min.x);
		crop.min.y = Math.max(paneBounds.min.y, tileBounds.min.y);
		crop.max.x = Math.min(paneBounds.max.x, tileBounds.max.x);
		crop.max.y = Math.min(paneBounds.max.y, tileBounds.max.y);

		var cropWidth = crop.max.x - crop.min.x;
		var cropHeight = crop.max.y - crop.min.y;

		if (cropWidth && cropHeight) {
			if (clearBackground || canvasCtx !== this.context) {
				canvasCtx.fillStyle = this.containerObject.getClearColor();
				this.beforeDraw(canvasCtx);
				canvasCtx.fillRect(
					crop.min.x - paneOffset.x,
					crop.min.y - paneOffset.y,
					cropWidth, cropHeight);
				this.afterDraw(canvasCtx);
				var gridSection = this.containerObject.getSectionWithName(app.CSections.CalcGrid.name);
				gridSection.onDrawArea(crop, paneOffset, canvasCtx);
			}

			this.beforeDraw(canvasCtx);
			this.drawTileToCanvasCrop(tile, canvasCtx,
									  crop.min.x - tileBounds.min.x,
									  crop.min.y - tileBounds.min.y,
									  cropWidth, cropHeight,
									  crop.min.x - paneOffset.x,
									  crop.min.y - paneOffset.y,
									  cropWidth, cropHeight);
			this.afterDraw(canvasCtx);
		}
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	pdfViewDrawTileBorders (tile: any, offset: any, tileSize: number): void {
		this.context.strokeStyle = 'red';
		this.context.strokeRect(offset.x, offset.y, tileSize, tileSize);
		this.context.font = '20px Verdana';
		this.context.fillStyle = 'black';
		this.context.fillText(tile.coords.x + ' ' + tile.coords.y + ' ' + tile.coords.part, Math.round(offset.x + tileSize * 0.5), Math.round(offset.y + tileSize * 0.5));
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	private paintSimple (tile: any, async: boolean): void {
		const tilePos: cool.SimplePoint = tile.coords.getPosSimplePoint();

		if (async && !app.file.fileBasedView) {
			// Non Calc tiles(handled by paintSimple) can have transparent pixels,
			// so clear before paint if the call is an async one.
			// For the full view area repaint, whole canvas is cleared by section container.
			this.context.fillStyle = this.containerObject.getClearColor();
			this.context.fillRect(tilePos.vX, tilePos.vY, RenderManager.tileSize, RenderManager.tileSize);
		}

		if (app.file.fileBasedView) {
			// Narrow activeLayout to ViewLayoutFileBased before reading
			// documentRectangles; TypeScript can't see through the flag.
			const activeLayout = app.activeDocument.activeLayout;
			const layout =
				activeLayout && activeLayout.type === 'ViewLayoutFileBased'
					? (activeLayout as ViewLayoutFileBased)
					: null;
			// The layout rectangles sit at part indexes, while the tile names
			// its part by part number.
			const partIndex = this.sectionProperties.docLayer.getIndexFromPart(
				tile.coords.part,
			);
			const docRect =
				layout && partIndex >= 0 && layout.documentRectangles[partIndex];
			if (docRect) {
				// tile.coords.x/y are page-local pixels. Set the tile position
				// in twips by combining docRect.y1 (exact twips) with the
				// pixel-to-twip conversion of tile.coords. Setting via .pX /
				// .pY would compose docRect.pY1 (already rounded) with the
				// tile coord and convert the sum back to twips - that double
				// round-trip can shift the resulting twip value by a few
				// twips relative to docRect.y1, which then causes
				// SimpleRectangle.containsPoint inside
				// getClosestRectangleIndex to miss this docRect and fall
				// through to closest-by-center. The closest-by-center pick
				// can land on a neighbouring part and route the tile through
				// its viewRect; if that neighbour has a different X centering
				// offset (e.g. mixed page orientations) the page paints at
				// the wrong X.
				tilePos.x = docRect.x1 + Math.round(tile.coords.x * app.pixelsToTwips);
				tilePos.y = docRect.y1 + Math.round(tile.coords.y * app.pixelsToTwips);

				// Clip the tile to page bounds. The last row/column of tiles
				// can extend up to tileSize-1 pixels past the page edge. Those
				// pixels are drawn at the canvas position of the next page
				// (vertically) or to the right of the page (horizontally) and
				// the next page may be narrower or positioned differently,
				// leaving a visible bleed strip. drawTileToCanvasCrop only
				// draws the in-page portion of the tile.
				const drawW = Math.min(RenderManager.tileSize, docRect.pWidth - tile.coords.x);
				const drawH = Math.min(RenderManager.tileSize, docRect.pHeight - tile.coords.y);
				if (drawW <= 0 || drawH <= 0) return;
				if (drawW < RenderManager.tileSize || drawH < RenderManager.tileSize) {
					this.drawTileToCanvasCrop(
						tile, this.context,
						0, 0, drawW, drawH,
						tilePos.vX - this.myTopLeft[0],
						tilePos.vY - this.myTopLeft[1],
						drawW, drawH,
					);
					return;
				}
			} else if (partIndex >= 0) {
				// Fallback before the layout has built rectangles.
				const partHeightPixels = Math.round((this.sectionProperties.docLayer._partHeightTwips + this.sectionProperties.docLayer._spaceBetweenParts) * app.twipsToPixels);
				tilePos.pY = partIndex * partHeightPixels + tile.coords.y;
			} else {
				// The tile belongs to a page that is gone.
				window.app.console.log(
					'Skip painting the tile of a gone page: ' + tile.coords.key());
				return;
			}
		}

		this.drawTileToCanvas(tile, this.context, tilePos.vX - this.myTopLeft[0], tilePos.vY - this.myTopLeft[1], RenderManager.tileSize, RenderManager.tileSize);
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	public paint (tile: any, ctx: any, async: boolean): void {
		if (this.containerObject.isInZoomAnimation())
			return;

		if (!ctx)
			ctx = this.sectionProperties.tsManager._paintContext();

		this.containerObject.setPenPosition(this);

		if (ctx.paneBoundsActive === true)
			this.paintWithPanes(tile, ctx, async);
		else
			this.paintSimple(tile, async);
	}

	private forEachTileInView(zoom: number, part: PartNumber, mode: number, ctx: any,
		callback: (tile: any, coords: any) => boolean) {
		var tileRanges = ctx.paneBoundsList.map(RenderManager.pxBoundsToTileRange, RenderManager);

		if (app.file.fileBasedView) {
			const coordList = RenderManager.updateFileBasedView(true);

			for (var k: number = 0; k < coordList.length; k++) {
				const tile: Tile = RenderManager.get(coordList[k]);
				if (!callback(tile, coordList[k]))
					return;
			}
		}
		else {
			for (var rangeIdx = 0; rangeIdx < tileRanges.length; ++rangeIdx) {
				var tileRange = tileRanges[rangeIdx];
				for (var j = tileRange.min.y; j <= tileRange.max.y; ++j) {
					for (var i: number = tileRange.min.x; i <= tileRange.max.x; ++i) {
						var coords = new TileCoordData(
							i * RenderManager.tileSize,
							j * RenderManager.tileSize,
							zoom,
							part,
							mode);

						const tile: Tile = RenderManager.get(coords);

						if (!callback(tile, coords))
							return;
					}
				}
			}
		}
	}

	private drawPageBackgroundWriter (ctx: any) {
		const viewRectangleTwips = app.activeDocument.activeLayout.viewedRectangle.toArray();
		const docBg = this.containerObject.getDocumentBackgroundColor();

		for (let i: number = 0; i < app.file.writer.pageRectangleList.length; i++) {
			const simpleRectangle = new cool.SimpleRectangle(
				app.file.writer.pageRectangleList[i][0],
				app.file.writer.pageRectangleList[i][1],
				app.file.writer.pageRectangleList[i][2],
				app.file.writer.pageRectangleList[i][3]
			);

			if (!simpleRectangle.intersectsRectangle(viewRectangleTwips))
				continue;

			this.drawWriterPageBackground(simpleRectangle, docBg);
		}
	}

	// Fill a single Writer page with the document background colour and paint a
	// loading skeleton over it. The rectangle's view-space getters place the
	// page (honouring its tile mode), so this works for both the inline and the
	// side-by-side compare-changes views.
	private drawWriterPageBackground(rectangle: cool.SimpleRectangle, docBg: string): void {
		this.context.fillStyle = docBg;
		this.drawViewRectangle(rectangle, true);

		// Position from the view-space top-left; the page size is scale-only and
		// independent of the column offset, so read it from the pixel getters.
		this.drawWriterLoadingSkeleton(
			rectangle.v1X, rectangle.v1Y, rectangle.pWidth, rectangle.pHeight);
	}

	// Paint a skeleton of a heading + a few paragraph lines on a Writer page
	// before tiles arrive and over-paint that; FIXME: eventually writer tiles
	// should be transparent, and we'll need to clip this.
	private drawWriterLoadingSkeleton(px: number, py: number, pw: number, ph: number): void {
		// Roughly mirror a 1" margin on so the skeleton sits inside
		// the would-be text frame rather than against the page edge.
		const marginX = Math.round(pw * 0.12);
		const marginY = Math.round(ph * 0.12);
		const textLeft = px + marginX;
		const textTop = py + marginY;
		const textWidth = pw - 2 * marginX;
		if (textWidth <= 0)
			return;

		const headingHeight = Math.max(8, Math.round(ph * 0.035));
		const headingWidth = Math.round(textWidth * 0.55);
		const lineHeight = Math.max(4, Math.round(ph * 0.014));
		const lineGap = Math.max(3, Math.round(ph * 0.014));
		const paragraphGap = Math.max(6, Math.round(ph * 0.025));
		const radius = Math.max(2, Math.round(lineHeight * 0.5));

		// Heading.
		this.context.fillStyle = this.sectionProperties.skeletonHeadingColor;
		this.roundedFillRect(textLeft, textTop, headingWidth, headingHeight, Math.max(3, Math.round(headingHeight * 0.35)));

		// Paragraph lines: two short paragraphs with a ragged last line, so it
		// reads as prose rather than a UI placeholder.
		this.context.fillStyle = this.sectionProperties.skeletonLineColor;
		const lineWidths = [1.0, 0.97, 0.94, 0.62, /* gap */ 0.98, 0.95, 0.93, 0.45];
		const gapAfter = 3; // index 3 is the last line of the first paragraph.

		let y = textTop + headingHeight + paragraphGap;
		for (let i = 0; i < lineWidths.length; i++) {
			const w = Math.round(textWidth * lineWidths[i]);
			if (y + lineHeight > py + ph - marginY)
				break;
			this.roundedFillRect(textLeft, y, w, lineHeight, radius);
			y += lineHeight + lineGap;
			if (i === gapAfter)
				y += paragraphGap;
		}
	}

	private roundedFillRect(x: number, y: number, w: number, h: number, r: number): void {
		const ctx = this.context as any;
		if (typeof ctx.roundRect === 'function') {
			ctx.beginPath();
			ctx.roundRect(x, y, w, h, r);
			ctx.fill();
			return;
		}
		// Fallback for older canvas implementations.
		const rr = Math.min(r, w * 0.5, h * 0.5);
		ctx.beginPath();
		ctx.moveTo(x + rr, y);
		ctx.lineTo(x + w - rr, y);
		ctx.quadraticCurveTo(x + w, y, x + w, y + rr);
		ctx.lineTo(x + w, y + h - rr);
		ctx.quadraticCurveTo(x + w, y + h, x + w - rr, y + h);
		ctx.lineTo(x + rr, y + h);
		ctx.quadraticCurveTo(x, y + h, x, y + h - rr);
		ctx.lineTo(x, y + rr);
		ctx.quadraticCurveTo(x, y, x + rr, y);
		ctx.closePath();
		ctx.fill();
	}

	private drawPageBackgroundFileBasedView (ctx: any) {
		const layout = app.activeDocument.activeLayout as ViewLayoutFileBased;
		if (!layout || !layout.documentRectangles || layout.documentRectangles.length === 0)
			return;

		const viewRectTwips = app.activeDocument.activeLayout.viewedRectangle.toArray();
		const innerMargin = this.sectionProperties.pageBackgroundInnerMargin;

		for (let i = 0; i < layout.documentRectangles.length; i++) {
			const docRect = layout.documentRectangles[i];

			if (!docRect.intersectsRectangle(viewRectTwips)) continue;

			// v1X/v1Y route through activeLayout.documentToViewX/Y, so the
			// centering offset and scroll are applied exactly once - matching
			// where paintSimple places tiles. The caller has already
			// translate()-d the canvas by -myTopLeft.
			// Inset by innerMargin on all four sides: the top-left point shifts
			// right/down by innerMargin and the width/height shrink by twice
			// that to leave a matching margin on the right/bottom.
			const x = docRect.v1X + innerMargin;
			const y = docRect.v1Y + innerMargin;
			const w = (docRect.v2X - docRect.v1X) - 2 * innerMargin;
			const h = (docRect.v3Y - docRect.v1Y) - 2 * innerMargin;

			this.context.strokeRect(x, y, w, h);

			this.context.fillText(
				String(i + 1),
				Math.round(x + w * 0.5),
				Math.round(y + h * 0.5),
				w * 0.4,
			);
		}
	}

	private drawPageBackgrounds (ctx: any) {
		if (!app.file.fileBasedView && this.map._docLayer._docType !== 'text')
			return;

		if (!this.containerObject.getDocumentAnchorSection())
			return;

		this.context.fillStyle = this.sectionProperties.pageBackgroundTextColor;
		this.context.strokeStyle = this.sectionProperties.pageBackgroundBorderColor;
		this.context.lineWidth = app.roundedDpiScale;

		this.context.font = this.sectionProperties.pageBackgroundFont;

		if (app.file.fileBasedView)
			this.drawPageBackgroundFileBasedView(ctx);
		else if (this.map._docLayer._docType === 'text')
			this.drawPageBackgroundWriter(ctx);
	}

	private drawForViewLayoutMultiPage() {
		Util.ensureValue(app.activeDocument);

		const view = app.activeDocument.activeLayout as ViewLayoutMultiPage;

		const visibleCoordList: Array<TileCoordData> = view.getCurrentCoordList();
		const tileSize = RenderManager.tileSize;

		for (let i = 0; i < visibleCoordList.length; i++) {
			const tile = RenderManager.get(visibleCoordList[i]);

			if (!(tile && tile.isReadyToDraw())) continue;

			const tilePos = tile.coords.getPosSimplePoint();

			// Core tiles live on a single continuous stacked-document grid. In
			// multipage view the pages are re-laid into a grid, so one tile can
			// overlap several pages (two vertically-consecutive pages, three when
			// a page is shorter than a tile, and the area beyond a narrow page's
			// right edge). Clip the tile to each page it overlaps in document
			// space and blit only that intersection into the page's grid cell.
			// This handles horizontal clipping, inter-page gaps and degenerate
			// (0x0) pages uniformly.
			const tx1 = tilePos.pX;
			const ty1 = tilePos.pY;
			const tx2 = tx1 + tileSize;
			const ty2 = ty1 + tileSize;

			for (let p = 0; p < view.documentRectangles.length; p++) {
				const pr = view.documentRectangles[p];

				const ix1 = Math.max(tx1, pr.pX1);
				const iy1 = Math.max(ty1, pr.pY1);
				const ix2 = Math.min(tx2, pr.pX2);
				const iy2 = Math.min(ty2, pr.pY2);

				if (ix2 <= ix1 || iy2 <= iy1) continue; // No overlap with this page.

				const sx = ix1 - tx1;
				const sy = iy1 - ty1;
				const sw = ix2 - ix1;
				const sh = iy2 - iy1;

				const screen = view.documentPointToScreenWithIndex(
					cool.SimplePoint.fromCorePixels([ix1, iy1]),
					p,
				);

				this.drawTileToCanvasCrop(
					tile,
					this.context,
					sx,
					sy,
					sw,
					sh,
					screen.x,
					screen.y,
					sw,
					sh,
				);
			}
		}
	}

	// The side-by-side compare-changes view renders each page twice, once in
	// the render mode of each side. Draw the page
	// background + loading skeleton for both columns so pages whose tiles have
	// not arrived yet show a placeholder, matching the inline Writer view.
	private drawPageBackgroundsCompareChanges() {
		if (this.map._docLayer._docType !== 'text')
			return;

		if (!this.containerObject.getDocumentAnchorSection())
			return;

		const viewRectangleTwips = app.activeDocument.activeLayout.viewedRectangle.toArray();
		const docBg = this.containerObject.getDocumentBackgroundColor();

		const pair = (app.activeDocument.activeLayout as ViewLayoutCompareChanges).pair;
		for (const mode of [pair.left, pair.right]) {
			for (let i = 0; i < app.file.writer.pageRectangleList.length; i++) {
				const rect = app.file.writer.pageRectangleList[i];

				// Both columns show the same pages; set the tile mode so the
				// rectangle's view-space getters resolve to the correct (left or
				// right) column.
				const pageRectangle = new cool.SimpleRectangle(
					rect[0], rect[1], rect[2], rect[3], -1, mode);

				if (!pageRectangle.intersectsRectangle(viewRectangleTwips))
					continue;

				this.drawWriterPageBackground(pageRectangle, docBg);
			}
		}
	}

	private drawForViewLayoutCompareChanges() {
		Util.ensureValue(app.activeDocument);

		const view = app.activeDocument.activeLayout as ViewLayoutCompareChanges;

		const visibleCoordList: Array<TileCoordData> = view.getCurrentCoordList();

		for (let i = 0; i < visibleCoordList.length; i++) {
			const tile = RenderManager.get(visibleCoordList[i]);

			if (tile && tile.isReadyToDraw()) {
				const tilePos = tile.coords.getPosSimplePoint();

				this.drawTileToCanvas(tile, this.context, tilePos.vX, tilePos.vY, RenderManager.tileSize, RenderManager.tileSize);
			}
		}
	}

	public onDraw (frameCount: number = null, elapsedTime: number = null): void {
		if (this.containerObject.isInZoomAnimation()) {
			// While a zoom animation runs the tiles are painted scaled from the
			// zoom frame rather than at their normal positions.
			this.drawZoomFrame();
			return;
		}

		if (this.containerObject.testing) {
			this.containerObject.createUpdateSingleDivElement(this);
		}

		// Calculate all this here instead of doing it per tile.
		var ctx = this.sectionProperties.tsManager._paintContext();

		if (app.activeDocument && app.activeDocument.activeLayout.type === 'ViewLayoutMultiPage') {
			this.context.translate(-this.myTopLeft[0], -this.myTopLeft[1]);
			this.drawPageBackgrounds(ctx);
			this.drawForViewLayoutMultiPage();
			this.context.translate(this.myTopLeft[0], this.myTopLeft[1]);
			return;
		}
		else if (app.activeDocument.activeLayout.type === 'ViewLayoutCompareChanges') {
			this.context.translate(-this.myTopLeft[0], -this.myTopLeft[1]);
			this.drawPageBackgroundsCompareChanges();
			this.drawForViewLayoutCompareChanges();
			this.context.translate(this.myTopLeft[0], this.myTopLeft[1]);
			return;
		}

		var zoom = Math.round(this.map.getZoom());
		var part = this.sectionProperties.docLayer.getSelectedPart();
		var mode = app.activeDocument.activeModes[0];

		// drawPageBackgroundWriter uses absolute view coordinates (v1X, v1Y etc.)
		// but the context is already translated by myTopLeft (by the section container).
		// Compensate for this offset, same as the multipage view path.
		this.context.translate(-this.myTopLeft[0], -this.myTopLeft[1]);
		this.drawPageBackgrounds(ctx);
		this.context.translate(this.myTopLeft[0], this.myTopLeft[1]);

		// A spreadsheet drawn from vector primitives draws its cells in a section of its own.
		if (RenderManager.calcVectorManager())
			return;

		var doneTiles = new Set();
		this.forEachTileInView(zoom, part, mode, ctx, function (tile: any, coords: TileCoordData): boolean {

			if (doneTiles.has(coords.key()))
				return true;

			// Ensure tile is within document bounds.
			if (tile && RenderManager.isValidTile(coords)) {
				if (!this.isJSDOM) { // perf-test code
					if (tile.isReadyToDraw() || this.map._debug.tileOverlaysOn) { // Ensure tile is loaded
						this.paint(tile, ctx, false /* async? */);
					}
				}
			}
			doneTiles.add(coords.key());
			return true; // continue with remaining tiles.
		}.bind(this));
	}

	public onClick(point: cool.SimplePoint, e: MouseEvent): void {
		// Slides pane is not focusable, we are using a variable to follow its focused state.
		// Until the pane is focusable, we will need to keep below check here.
		if (this.map._docLayer._docType === 'presentation' || this.map._docLayer._docType === 'drawing') {
			this.map._docLayer._preview.partsFocused = false; // Parts (slide preview pane) is no longer focused, we need to set this here to avoid unwanted behavior.
			if (this.map._clip) {
				this.map._clip.clearSelection();
			}
			this.map.focus();
		}
	}

	// Return the fraction of intersection area with area1.
	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	static getTileIntersectionAreaFraction(tileBounds: any, viewBounds: any): number {

		var size = tileBounds.getSize();
		if (size.x <= 0 || size.y <= 0)
			return 0;

		var intersection = new cool.Bounds(
			new cool.Point(
				Math.max(tileBounds.min.x, viewBounds.min.x),
				Math.max(tileBounds.min.y, viewBounds.min.y)),
			new cool.Point(
				Math.min(tileBounds.max.x, viewBounds.max.x),
				Math.min(tileBounds.max.y, viewBounds.max.y))
		);

		var interSize = intersection.getSize();
		return Math.max(0, interSize.x) * Math.max(0, interSize.y) / (size.x * size.y);
	}

	private forEachTileInArea(area: any, zoom: number, part: PartNumber, mode: number, ctx: any,
		callback: (tile: any, coords: TileCoordData, section: TilesSection) => boolean) {

		if (app.file.fileBasedView) {
			const coordList = RenderManager.updateFileBasedView(true, area, zoom);

			for (var k: number = 0; k < coordList.length; k++) {
				const coords = coordList[k];
				const tile: Tile = RenderManager.get(coords);
				if (tile)
					callback(tile, coords, this);
			}

			return;
		}

		var tileRange = RenderManager.pxBoundsToTileRange(area);

		for (var j = tileRange.min.y; j <= tileRange.max.y; ++j) {
			for (var i = tileRange.min.x; i <= tileRange.max.x; ++i) {
				const coords = new TileCoordData(
					i * RenderManager.tileSize,
					j * RenderManager.tileSize,
					zoom,
					part,
					mode);

				const tile: Tile = RenderManager.get(coords);
				if (tile)
					callback(tile, coords, this);
			}
		}
	}

	/**
	 * Used for rendering a zoom-out frame, to determine which zoom level tiles
	 * to use for rendering.
	 *
	 * @param area specifies the document area in core-pixels at the current
	 * zoom level.
	 *
	 * @returns the zoom-level with maximum tile content.
	 */
	private zoomLevelWithMaxContentInArea(area: any,
		areaZoom: number, part: PartNumber, mode: number, ctx: any): number {

		var frameScale = this.sectionProperties.tsManager.zoomFrameScale();
		var docLayer = this.sectionProperties.docLayer;
		var targetZoom = Math.round(app.activeDocument.getScaleZoom(frameScale, areaZoom));
		var bestZoomLevel = targetZoom;
		var availAreaScoreAtBestZL = -Infinity; // Higher the better.
		var area = area.clone();
		if (area.min.x < 0)
			area.min.x = 0;
		if (area.min.y < 0)
			area.min.y = 0;

		var minZoom = <number> this.map.options.minZoom;
		var maxZoom = <number> this.map.options.maxZoom;
		for (var zoom = minZoom; zoom <= maxZoom; ++zoom) {
			var availAreaScore = 0; // Higher the better.
			var hasTiles = false;

			// To scale up missing-area scores to maxZoom as we need an
			// good resolution integer score at the end.
			var dimensionCorrection = this.map.zoomToFactor(maxZoom - zoom + this.map.options.zoom);

			// Compute area for zoom-level 'zoom'.
			var areaAtZoom = this.scaleBoundsForZoom(area, zoom, areaZoom);
			//console.log('DEBUG:: areaAtZoom = ' + areaAtZoom);
			var relScale = app.activeDocument.getZoomScale(zoom, areaZoom);

			this.forEachTileInArea(areaAtZoom, zoom, part, mode, ctx, function(tile, coords, section) {
				if (tile && tile.image) {
					var tilePos = coords.getPos();

					if (app.file.fileBasedView) {
						var layout = app.activeDocument.activeLayout;
						if (layout && layout.type === 'ViewLayoutFileBased') {
							var ratio = RenderManager.tileSize * relScale / app.tile.size.y;
							// The layout rectangles sit at part indexes, while
							// the tile names its part by part number.
							var rect = (layout as ViewLayoutFileBased).getViewPartRectAtRatio(
								app.map._docLayer.getIndexFromPart(coords.part), ratio);
							if (rect) {
								tilePos.x = rect.x + tilePos.x;
								tilePos.y = rect.y + tilePos.y;
							}
						}
					}

					var tileBounds = new cool.Bounds(tilePos, tilePos.add(new cool.Point(RenderManager.tileSize, RenderManager.tileSize)));
					var interFrac = TilesSection.getTileIntersectionAreaFraction(tileBounds, areaAtZoom);

					// Add to score how much of tile area is available.
					availAreaScore += interFrac;
					if (!hasTiles)
						hasTiles = true;
				}

				return true;
			});

			// Scale up with a correction factor to make area scores comparable b/w zoom levels.
			availAreaScore = hasTiles ? Math.round(availAreaScore
				* dimensionCorrection /* width */
				* dimensionCorrection /* height */
				/ 10 /* resolution control */) : -Infinity;

			// Accept this zoom if it has a lower missing-area score
			// In case of a tie we prefer tiles from a zoom level closer to targetZoom.
			if (availAreaScore > availAreaScoreAtBestZL ||
				(availAreaScore == availAreaScoreAtBestZL && Math.abs(targetZoom - bestZoomLevel) > Math.abs(targetZoom - zoom))) {
				availAreaScoreAtBestZL = availAreaScore;
				bestZoomLevel = zoom;
			}
		}

		return bestZoomLevel;
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	public drawTileToCanvas(tile: any, canvas: CanvasRenderingContext2D,
							dx: number, dy: number, dWidth: number, dHeight: number): void
	{
		this.drawTileToCanvasCrop(tile, canvas,
								  0, 0, RenderManager.tileSize, RenderManager.tileSize,
								  dx, dy, dWidth, dHeight);
	}

	private drawDebugHistogram(canvas: CanvasRenderingContext2D, x: number, y: number, value: number, offset: number)
	{
			const tSize = 256;
			const deltaSize = 4;
			var maxDeltas = (tSize - 16) / deltaSize;

			// offset vertically down to 'offset'
			const yoff = Math.floor(offset / maxDeltas);
			y += yoff * deltaSize;
			offset -= yoff * maxDeltas;

			var firstRowFill = Math.min(value, maxDeltas - offset);

			// fill first row from offset
			if (firstRowFill > 0)
				canvas.fillRect(x + offset * deltaSize, y, firstRowFill * deltaSize, deltaSize);

			// render the rest:
			value = value - firstRowFill;

			// central rectangle
			var rowBlock = Math.floor(value / maxDeltas);

			if (rowBlock > 0)
				canvas.fillRect(x, y + deltaSize, maxDeltas * deltaSize, rowBlock * deltaSize);

			// Fill last row
			var rowLeft = value % maxDeltas;
			if (rowLeft > 0)
				canvas.fillRect(x, y + rowBlock * deltaSize + deltaSize, rowLeft * deltaSize, deltaSize);
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	public drawTileToCanvasCrop(tile: any, canvas: CanvasRenderingContext2D,
								sx: number, sy: number, sWidth: number, sHeight: number,
								dx: number, dy: number, dWidth: number, dHeight: number): void
	{
		RenderManager.touchImage(tile);

		/* if (!(tile.wireId % 4)) // great for debugging tile grid alignment.
				canvas.drawImage(this.checkpattern, sx, sy, sWidth, sHeight, dx, dy, dWidth, dHeight);
		else */
		if (tile.image)
			canvas.drawImage(tile.image, sx, sy, sWidth, sHeight, dx, dy, dWidth, dHeight);

		if (this.map._debug.tileOverlaysOn)
		{
			this.beforeDraw(canvas);

			// clipping push - normally we avoid clipping for perf.
			canvas.save();
			const clipRegion = new Path2D();
			clipRegion.rect(dx, dy, dWidth, dHeight);
			canvas.clip(clipRegion);

			// want to render our bits 'inside' the tile - but we may have only part of it.
			// so offset our rendering and rely on clipping to help.
			const ox = -sx;
			const oy = -sy;
			const tSize = 256;

			// blue boundary line on tiles
			canvas.lineWidth = 1;
			canvas.strokeStyle = 'rgba(0, 0, 255, 0.8)';
			canvas.beginPath();
			canvas.moveTo(ox + dx + 0.5, oy + dy + 0.5);
			canvas.lineTo(ox + dx + 0.5, oy + dy + tSize + 0.5);
			canvas.lineTo(ox + dx + tSize + 0.5, oy + dy + tSize + 0.5);
			canvas.lineTo(ox + dx + tSize + 0.5, oy + dy + 0.5);
			canvas.lineTo(ox + dx + 0.5, oy + dy + 0.5);
			canvas.stroke();

			// state of the tile
			if (!tile.hasContent())
				canvas.fillStyle = 'rgba(255, 0, 0, 0.8)';   // red
			else if (tile.needsFetch())
				canvas.fillStyle = 'rgba(255, 255, 0, 0.8)'; // yellow
			else if (!tile.isReady())
				canvas.fillStyle = 'rgba(0, 160, 0, 0.8)'; // dark green
			else // present
				canvas.fillStyle = 'rgba(0, 255, 0, 0.5)';   // green
			canvas.fillRect(ox + dx + 1.5, oy + dy + 1.5, 12, 12);

			// deltas graph
			if (tile.deltaCount)
			{
				// blue/grey deltas
				canvas.fillStyle = 'rgba(0, 0, 256, 0.3)';
				this.drawDebugHistogram(canvas, ox + dx + 1.5 + 14, oy + dy + 1.5, tile.deltaCount, 0);
				// yellow/grey deltas
				canvas.fillStyle = 'rgba(256, 256, 0, 0.3)';
				this.drawDebugHistogram(canvas, ox + dx + 1.5 + 14, oy + dy + 1.5, tile.updateCount, tile.deltaCount);
			}

			// Metrics on-top of the tile:
			var lines = [
				'wireId: ' + tile.wireId,
				'invalidFrom: ' + tile.invalidFrom,
				'nviewid: ' + tile.viewId,
				'invalidates: ' + tile.invalidateCount,
				'tile: ' + tile.loadCount + ' \u0394: ' + tile.deltaCount + ' upd: ' + tile.updateCount,
				'misses: ' + tile.missingContent + ' gce: ' + tile.gcErrors,
				'dlta size/kB: ' + ((tile.rawDeltas ? tile.rawDeltas.length : 0)/1024).toFixed(2)
			];

			// FIXME: generate metrics of how long a tile has been visible & invalid for.
			//			if (tile._debugTime && tile._debugTime.date !== 0)
			//					lines.push(this.map._debug.updateTimeArray(tile._debugTime, +new Date() - tile._debugTime.date));

			const startY = tSize - 12 * lines.length;

			// background
			canvas.fillStyle = 'rgba(220, 220, 220, 0.5)'; // greyish
			canvas.fillRect(ox + dx + 1.5, oy + dy + startY - 12.0, 100, 12 * lines.length + 8.0);

			canvas.font = '12px sans';
			canvas.fillStyle = 'rgba(0, 0, 0, 1.0)';   // black
			canvas.textAlign = 'left';
			for (var i = 0 ; i < lines.length; ++i)
					canvas.fillText(lines[i], ox + dx + 5.5, oy + dy + startY + i*12);

			canvas.restore();
			this.afterDraw(canvas);
		}
	}

	// The cells of a spreadsheet drawn from vector primitives, drawn when a zoom starts, without
	// the grid, the cell cursor, the selections and the other sections drawn over them. The zoom
	// frames are drawn scaled from it: the tiles held are not drawn in vector mode and show the
	// sheet as it was before the switch.
	private _vectorZoomSnapshot: HTMLCanvasElement | undefined = undefined;

	/// Keep the cells as the view shows them now for the zoom frames, when the sheet is drawn from
	/// vectors.
	public captureVectorZoomSnapshot(): void {
		this._vectorZoomSnapshot = undefined;
		if (!RenderManager.calcVectorManager()) return;
		const content = this.containerObject.getSectionWithName(
			app.CSections.CalcVectorContent.name) as cool.CalcVectorContentSection;
		if (!content) return;
		const snapshot = document.createElement('canvas');
		snapshot.width = this.size[0];
		snapshot.height = this.size[1];
		const context = snapshot.getContext('2d');
		if (!context) return;
		content.drawInto(context);
		this._vectorZoomSnapshot = snapshot;
	}

	public dropVectorZoomSnapshot(): void {
		this._vectorZoomSnapshot = undefined;
	}

	// Draw the zoom frame of a pane from the snapshot, scaled and placed the way a tile is. The
	// snapshot shows the pane's bounds at the pane's place on the canvas.
	private _drawVectorZoomFrame(paneBounds: cool.Bounds, docRange: cool.Bounds, destPos: cool.Point, scale: number): void {
		const snapshot = this._vectorZoomSnapshot;
		if (!snapshot) return;
		const crop = new cool.Bounds(
			new cool.Point(Math.max(docRange.min.x, paneBounds.min.x), Math.max(docRange.min.y, paneBounds.min.y)),
			new cool.Point(Math.min(docRange.max.x, paneBounds.max.x), Math.min(docRange.max.y, paneBounds.max.y)));
		const cropWidth = crop.max.x - crop.min.x;
		const cropHeight = crop.max.y - crop.min.y;
		if (cropWidth <= 0 || cropHeight <= 0) return;
		const source = crop.min.subtract(paneBounds.min).add(destPos);
		const paneOffset = crop.min.subtract(docRange.min.subtract(destPos));
		this.context.drawImage(
			snapshot,
			source.x, source.y, cropWidth, cropHeight,
			Math.floor(paneOffset.x * scale) + 0.5, Math.floor(paneOffset.y * scale) + 0.5,
			Math.floor(cropWidth * scale) + 1.5, Math.floor(cropHeight * scale) + 1.5);
	}

	// Called by tsManager to draw a zoom animation frame.
	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	public drawZoomFrame(): void {
		var tsManager = this.sectionProperties.tsManager;
		if (!tsManager._inZoomAnim)
			return;

		// The zoom-frame scale is owned by ZoomControl for Calc (published via the
		// tiles section) and by the painter otherwise; zoomFrameScale() picks the
		// right source.
		var scale = tsManager.zoomFrameScale();
		if (!scale || !tsManager._newCenter)
			return;

		var ctx = this.sectionProperties.tsManager._paintContext();
		var docLayer = this.sectionProperties.docLayer;
		var zoom = Math.round(this.map.getZoom());
		var part = docLayer.getSelectedPart();
		var mode = app.activeDocument.activeModes[0];
		var splitPos = ctx.splitPos;

		this.containerObject.setPenPosition(this);
		var viewSize = ctx.viewBounds.getSize();
		// clear the document area first.
		this.context.fillStyle = this.containerObject.getClearColor();
		this.context.fillRect(0, 0, viewSize.x, viewSize.y);

		var paneBoundsList = ctx.paneBoundsList;

		let maxXBound = 0;
		let maxYBound = 0;

		for (const paneBounds of paneBoundsList) {
			maxXBound = Math.max(maxXBound, paneBounds.min.x);
			maxYBound = Math.max(maxYBound, paneBounds.min.y);
		}

		// The free (scrollable) pane's doc range, in base core-pixels. Used after
		// the loop to drive the global scale and viewedRectangle so vector
		// document sections follow this zoom frame.
		var freeDocRange = null;

		for (var k = 0; k < paneBoundsList.length ; ++k) {
			var paneBounds = paneBoundsList[k];
			var paneSize = paneBounds.getSize();

			var destPos = new cool.Point(0, 0);
			var docAreaSize = paneSize.divideBy(scale);

			let freezeX: boolean;
			let freezeY: boolean;

			if (paneBounds.min.x === 0 && maxXBound !== 0) {
				// There is another pane in the X direction and we are at 0, so we are fixed in X
				docAreaSize.x = paneSize.x;
				freezeX = true;
			} else {
				// Pane is free to move in X direction.
				destPos.x = splitPos.x;
				docAreaSize.x += splitPos.x / scale;
				freezeX = false;
			}

			if (paneBounds.min.y === 0 && maxYBound !== 0) {
				// There is another pane in the Y direction and we are at 0, so we are fixed in Y
				docAreaSize.y = paneSize.y;
				freezeY = true;
			} else {
				// Pane is free to move in Y direction.
				destPos.y = splitPos.y;
				docAreaSize.y += splitPos.y / scale;
				freezeY = false;
			}

			// Calculate top-left in doc core-pixels for the frame.
			var docPos = tsManager._getZoomDocPos(
				tsManager._newCenter,
				tsManager._layer._pinchStartCenter,
				paneBounds,
				{ freezeX, freezeY },
				splitPos,
				scale,
				false /* findFreePaneCenter? */
			);

			if (!freezeX) {
				tsManager._zoomAtDocEdgeX = docPos.topLeft.x == splitPos.x;
			}

			if (!freezeY) {
				tsManager._zoomAtDocEdgeY = docPos.topLeft.y == splitPos.y;
			}

			var docRange = new cool.Bounds(docPos.topLeft, docPos.topLeft.add(docAreaSize));
			if (!freezeX && !freezeY)
				freeDocRange = docRange;
			if (tsManager._calcGridSection) {
				tsManager._calcGridSection.onDrawArea(docRange, docRange.min.subtract(destPos), this.context);
			}
			// A spreadsheet drawn from vector primitives shows its last frame scaled, since the
			// tiles held are not drawn in vector mode and can be out of date.
			if (RenderManager.calcVectorManager()) {
				this._drawVectorZoomFrame(paneBounds, docRange, destPos, scale);
				continue;
			}
			var canvasContext = this.context;

			var bestZoomSrc = zoom;
			var sheetGeometry = docLayer.sheetGeometry;
			var useSheetGeometry = false;
			if (scale < 1.0) {
				useSheetGeometry = !!sheetGeometry;
				bestZoomSrc = this.zoomLevelWithMaxContentInArea(docRange, zoom, part, mode, ctx);
			}

			var docRangeScaled = (bestZoomSrc == zoom) ? docRange : this.scaleBoundsForZoom(docRange, bestZoomSrc, zoom);
			var destPosScaled = (bestZoomSrc == zoom) ? destPos : this.scalePosForZoom(destPos, bestZoomSrc, zoom);
			var relScale = (bestZoomSrc == zoom) ? 1 : app.activeDocument.getZoomScale(bestZoomSrc, zoom);

			this.beforeDraw(canvasContext);
			this.forEachTileInArea(docRangeScaled, bestZoomSrc, part, mode, ctx, function (tile, coords, section): boolean {
				if (!tile || !tile.isReadyToDraw() || !RenderManager.isValidTile(coords))
					return false;

				var tileCoords = tile.coords.getPos();
				if (app.file.fileBasedView) {
					var layout = app.activeDocument.activeLayout;
					if (layout && layout.type === 'ViewLayoutFileBased') {
						var ratio = RenderManager.tileSize * relScale / app.tile.size.y;
						// The layout rectangles sit at part indexes, while the
						// tile names its part by part number.
						var rect = (layout as ViewLayoutFileBased).getViewPartRectAtRatio(
							app.map._docLayer.getIndexFromPart(tile.coords.part), ratio);
						if (rect) {
							tileCoords.x = rect.x + tileCoords.x;
							tileCoords.y = rect.y + tileCoords.y;
						}
					}
				}
				var tileBounds = new cool.Bounds(tileCoords, tileCoords.add(new cool.Point(RenderManager.tileSize, RenderManager.tileSize)));

				var crop = new cool.Bounds(tileBounds.min, tileBounds.max);
				crop.min.x = Math.max(docRangeScaled.min.x, tileBounds.min.x);
				crop.min.y = Math.max(docRangeScaled.min.y, tileBounds.min.y);
				crop.max.x = Math.min(docRangeScaled.max.x, tileBounds.max.x);
				crop.max.y = Math.min(docRangeScaled.max.y, tileBounds.max.y);

				var cropWidth = crop.max.x - crop.min.x;
				var cropHeight = crop.max.y - crop.min.y;

				var tileOffset = crop.min.subtract(tileBounds.min);
				var paneOffset = crop.min.subtract(docRangeScaled.min.subtract(destPosScaled));
				if (cropWidth && cropHeight) {
						section.drawTileToCanvasCrop(
								tile, canvasContext,
								tileOffset.x, tileOffset.y, // source x, y
								cropWidth, cropHeight, // source size
								// Destination x, y, w, h (In non-Chrome browsers it leaves lines without the 0.5 correction).
								Math.floor(paneOffset.x / relScale * scale) + 0.5, // Destination x
								Math.floor(paneOffset.y / relScale * scale) + 0.5, // Destination y
								Math.floor((cropWidth / relScale) * scale) + 1.5,    // Destination width
								Math.floor((cropHeight / relScale) * scale) + 1.5);    // Destination height
				}

				return true;
			}); // end of forEachTileInArea call.
			this.afterDraw(canvasContext);

		} // End of pane bounds list loop.

		// Drive the global scale + viewedRectangle to this zoom frame so the
		// document sections (drawn after the tiles in this pass) scale and
		// position in lockstep with the tiles.
		if (freeDocRange && tsManager._zoomBaseTwipsToPixels) {
			const baseTwipsToPixels = tsManager._zoomBaseTwipsToPixels;
			const basePixelsToTwips = 1 / baseTwipsToPixels;

			app.twipsToPixels = baseTwipsToPixels * scale;
			app.pixelsToTwips = 1 / app.twipsToPixels;

			// The free pane starts at the split, and the viewed rectangle starts the split before
			// it, as the tiles of the free pane are drawn the split after the start of the view.
			const viewStart = freeDocRange.min.subtract(splitPos);
			const size = freeDocRange.getSize();
			app.activeDocument.activeLayout.setZoomFrameViewedRectangle(
				new cool.SimpleRectangle(
					Math.round(viewStart.x * basePixelsToTwips),
					Math.round(viewStart.y * basePixelsToTwips),
					Math.round(size.x * basePixelsToTwips),
					Math.round(size.y * basePixelsToTwips),
				),
			);
			// A layout that builds its viewed rectangle from its pages places the document from
			// its scroll position, which a frame leaves as it was, so its document objects stay
			// where they are.
			if (!app.activeDocument.activeLayout.buildsViewedRectangleFromPages())
				this.containerObject.placeDocumentObjectsForZoomFrame();
		}
	}

	private scalePosForZoom(pos: any, toZoom: number, fromZoom: number): any {
		var docLayer = this.sectionProperties.docLayer;
		var convScale = app.activeDocument.getZoomScale(toZoom, fromZoom);

		if (docLayer.sheetGeometry) {
			var toScale = convScale * RenderManager.tileSize * 15.0 / app.tile.size.x;
			toScale = RenderManager.tileSize * 15.0 / Math.round(15.0 * RenderManager.tileSize / toScale);
			var posScaled = docLayer.sheetGeometry.getCorePixelsAtZoom(pos, toScale);
			return posScaled;
		}

		return pos.multiplyBy(convScale);
	}

	private scaleBoundsForZoom(corePxBounds: any, toZoom: number, fromZoom: number) {
		var docLayer = this.sectionProperties.docLayer;
		var convScale = app.activeDocument.getZoomScale(toZoom, fromZoom);

		if (docLayer.sheetGeometry) {

			var topLeft = this.scalePosForZoom(corePxBounds.min, toZoom, fromZoom);
			var size = corePxBounds.getSize().multiplyBy(convScale);
			return new cool.Bounds(
				topLeft,
				topLeft.add(size)
			);
		}

		return new cool.Bounds(
			corePxBounds.min.multiplyBy(convScale),
			corePxBounds.max.multiplyBy(convScale)
		);
	}

	onNewDocumentTopLeft(): void {
		if (app.map._textInput && app.map._textInput._isDebugOn)
			app.map._textInput.update();
	}
}

}
