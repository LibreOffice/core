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

/// The redline render modes a Writer tile is painted in. The values are the ones of
/// SwRedlineRenderMode in the engine.
enum RedlineRenderMode {
	/// Every change is shown and marked.
	Standard = 0,
	/// The document as it was before the changes.
	OmitInserts = 1,
	/// The document as it is after the changes.
	OmitDeletes = 2,
}

/// The render modes of the two sides of the side-by-side view. The edited side shows the
/// document the user works on.
interface CompareChangesPair {
	left: RedlineRenderMode;
	right: RedlineRenderMode;
	edited: RedlineRenderMode;
}

/// The original on the left, the current document on the right.
const CompareOriginalAndCurrent: CompareChangesPair = {
	left: RedlineRenderMode.OmitInserts,
	right: RedlineRenderMode.OmitDeletes,
	edited: RedlineRenderMode.OmitDeletes,
};

/// The document with every change marked on the left, the original on the right.
const CompareChangesAndOriginal: CompareChangesPair = {
	left: RedlineRenderMode.Standard,
	right: RedlineRenderMode.OmitInserts,
	edited: RedlineRenderMode.Standard,
};

class ViewLayoutCompareChanges extends ViewLayoutBase {
	public readonly type: string = 'ViewLayoutCompareChanges';

	/// The render modes the two sides show.
	public readonly pair: CompareChangesPair;

	/// Last tile mode seen when converting from canvas to document coordinates.
	public lastTileMode: RedlineRenderMode;

	/// Whether the keyboard belongs to the read-only side. It does from a mouse press on that side
	/// until a mouse press on the edited side, or until Escape gives it back to the edited side.
	public keyboardOnReadOnlySide: boolean = false;

	private halfWidth = 0; // Half width of the view.
	private viewGap = Math.round(20 / app.dpiScale); // The gap between the 2 views.
	// The space above the first page, in core pixels. It holds the labels of the two sides.
	private yStart = Math.round(
		CompareChangesLabelSection.labelHeight * app.dpiScale,
	);

	// The height in the document, in twips, that a zoom keeps on screen, and its distance from
	// the top of the frame, in core pixels. Set only while a zoom is applied.
	private pendingZoomAnchor: { y: number; pivotY: number } | undefined;

	constructor(pair: CompareChangesPair = CompareOriginalAndCurrent) {
		super();

		this.pair = pair;
		this.lastTileMode = pair.edited;

		app.map.on('zoomend', this.onZoomEnd, this);

		this.adjustViewZoomLevel();

		app.layoutingService.appendLayoutingTask(() => {
			app.sectionContainer.reNewAllSections();
			this.updateViewData();
		});
	}

	protected override spaceAboveStartPage(): number {
		return this.yStart;
	}

	public override dispose(): void {
		app.map.off('zoomend', this.onZoomEnd, this);
		super.dispose();
	}

	/// Refresh the view after scroll or zoom change.
	private refreshView(): void {
		this.updateViewData();
		app.sectionContainer.requestReDraw();
	}

	public override onResize(): void {
		super.onResize();
		// Defer so that the document anchor section picks up its new size
		// first.
		app.layoutingService.appendLayoutingTask(() => {
			this.adjustViewZoomLevel();
			this.refreshView();
		});
	}

	// The anchor is read before the scale changes. It is the given anchor, or the document point
	// at the centre of the frame.
	public override applyZoom(
		targetZoom: number,
		anchorTwips?: cool.SimplePoint,
		anchorOnCanvas?: cool.SimplePoint,
	): void {
		const pivotY =
			anchorTwips && anchorOnCanvas ?
				anchorOnCanvas.pY - this._documentAnchorPosition[1]
			:	this.frameSize.pY / 2;
		const y =
			anchorTwips ?
				anchorTwips.y
			:	(this.scrollProperties.viewY - this.yStart + pivotY) / app.twipsToPixels;
		this.pendingZoomAnchor = { y: y, pivotY: pivotY };
		super.applyZoom(targetZoom, anchorTwips, anchorOnCanvas);
		this.pendingZoomAnchor = undefined;
	}

	// After a zoom the anchor goes back to its distance from the top of the frame. The scroll
	// position stays inside the document, which the new scale may have made shorter.
	private onZoomEnd(): void {
		const zoomAnchor = this.pendingZoomAnchor;
		if (zoomAnchor) {
			this.updateViewSize();
			this.setScrollPosition(
				this.scrollProperties.viewX,
				zoomAnchor.y * app.twipsToPixels + this.yStart - zoomAnchor.pivotY,
			);
		}
		this.refreshView();
	}

	public override adjustViewZoomLevel() {
		Util.ensureValue(app.activeDocument);

		const min = 0.1;
		const max = 10;

		const anchorSection = this.getDocumentAnchorSection();

		// Reserve space for the comment section on the right side of the pages.
		const commentReserve =
			app.activeDocument.partHasComments ?
				cool.CommentSection.getCommentWidth()
			:	0;
		// Shift the center divider to the left so comments fit on the right.
		this.halfWidth = Math.round((anchorSection.size[0] - commentReserve) * 0.5);
		// The gap between the two pages is 2 * viewGap (each page is offset
		// by viewGap from the center divider).
		const targetPageWidth = Math.round(
			(anchorSection.size[0] - 2 * this.viewGap - commentReserve) * 0.5,
		);

		const ratio = targetPageWidth / app.activeDocument.fileSize.pX;
		let zoom = app.activeDocument.getScaleZoom(ratio);
		zoom = Math.min(max, Math.max(min, zoom));

		if (zoom > 1) zoom = Math.floor(zoom);

		this.applyZoom(zoom);
	}

	protected override refreshCurrentCoordList() {
		super.refreshCurrentCoordList();

		const additionalCoords: Array<TileCoordData> = [];

		for (let i = 0; i < this.currentCoordList.length; i++) {
			const item: TileCoordData = this.currentCoordList[i];

			additionalCoords.push(
				new TileCoordData(item.x, item.y, item.z, item.part, this.pair.right),
			);

			item.mode = this.pair.left;
		}

		for (let i = 0; i < additionalCoords.length; i++) {
			this.currentCoordList.push(additionalCoords[i]);
		}
	}

	public override buildsViewedRectangleFromPages(): boolean {
		return true;
	}

	protected refreshVisibleAreaRectangle(): void {
		Util.ensureValue(app.activeDocument);

		const documentAnchor = this.getDocumentAnchorSection();

		// Both left and right pages need tiles from different X ranges due to
		// their different screen positions (getDeflectionX). The right page may
		// need tiles starting from X=0 even when scrolled far right. Cover the
		// full document width with a small margin for twips rounding.
		const margin = 15;

		this.viewedRectangle = cool.SimpleRectangle.fromCorePixels([
			-margin,
			this.scrollProperties.viewY - this.yStart,
			app.activeDocument.fileSize.pX + 2 * margin,
			documentAnchor.size[1],
		]);
	}

	protected updateViewData() {
		this.updateViewSize();
		this.commitVisibleAreaAndRequestTiles();
	}

	// Sets the size of the view for the current scale: the two pages side by side, and the space
	// above them.
	private updateViewSize(): void {
		Util.ensureValue(app.activeDocument);

		const anchorSection = this.getDocumentAnchorSection();

		this._viewSize = cool.SimplePoint.fromCorePixels([
			Math.max(
				anchorSection.size[0],
				2 * app.activeDocument.fileSize.pX + 2 * this.viewGap,
			),
			Math.max(
				anchorSection.size[1],
				app.activeDocument.fileSize.pY + this.yStart,
			),
		]);

		// Comment-free extent. Comment overflow is applied on top via
		// ensureViewSizeCoversComments; page positioning (getDeflectionX) reads this
		// base so a comment-inflated viewSize does not shift the pages.
		this._baseViewSize = this._viewSize.clone();
	}

	protected override getBaseViewSize(): cool.SimplePoint {
		return this._baseViewSize;
	}

	private getDeflectionX(mode: RedlineRenderMode): number {
		Util.ensureValue(app.activeDocument);

		const canvasWidth = this.getDocumentAnchorSection().size[0];
		const viewXCenter = Math.max(0, this._baseViewSize.pX - canvasWidth) * 0.5;

		if (mode === this.pair.left)
			return (
				this.halfWidth -
				app.activeDocument.fileSize.pX -
				this.scrollProperties.viewX -
				this.viewGap +
				viewXCenter
			);
		else
			return (
				this.halfWidth +
				this.viewGap -
				this.scrollProperties.viewX +
				viewXCenter
			);
	}

	public override documentToViewX(point: cool.SimplePoint): number {
		Util.ensureValue(app.activeDocument);

		// A point without a mode, such as the cursor, belongs to the edited side.
		if (point.mode === -1) point.mode = this.pair.edited;

		return (
			point.pX +
			this.getDeflectionX(point.mode) +
			this._documentAnchorPosition[0]
		);
	}

	public override documentToViewY(point: cool.SimplePoint): number {
		return (
			point.pY +
			this.yStart -
			this.scrollProperties.viewY +
			this._documentAnchorPosition[1]
		);
	}

	/// The render mode of the side under a point on the canvas.
	private modeAt(point: cool.SimplePoint): RedlineRenderMode {
		return point.pX < this.halfWidth ? this.pair.left : this.pair.right;
	}

	/// Whether a point on the canvas lies on the side that only shows a version of the document,
	/// the side the user does not edit.
	public isReadOnlyAt(point: cool.SimplePoint): boolean {
		return this.modeAt(point) !== this.pair.edited;
	}

	/// Whether the left side is the read-only one.
	public isLeftReadOnly(): boolean {
		return this.pair.left !== this.pair.edited;
	}

	/// The compare changes view whose keyboard belongs to its read-only side, if that is the
	/// active layout. Keys there do not edit the document.
	public static withKeyboardOnReadOnlySide(): ViewLayoutCompareChanges | null {
		const layout = app.activeDocument?.activeLayout;
		if (layout?.type !== 'ViewLayoutCompareChanges') return null;
		const compareLayout = layout as ViewLayoutCompareChanges;
		return compareLayout.keyboardOnReadOnlySide ? compareLayout : null;
	}

	/// Gives the keyboard back to the edited side, where the cursor is.
	public static giveKeyboardToEditedSide(): void {
		const layout = ViewLayoutCompareChanges.withKeyboardOnReadOnlySide();
		if (!layout) return;
		layout.keyboardOnReadOnlySide = false;
		app.map.focus();
	}

	public override canvasToDocumentPoint(
		point: cool.SimplePoint,
	): cool.SimplePoint {
		const result = point.clone();

		point.mode = this.modeAt(point);

		// Remember which tile mode was used last.
		this.lastTileMode = point.mode;

		result.pX -=
			this.getDeflectionX(point.mode) + this._documentAnchorPosition[0];
		result.pY +=
			this.scrollProperties.viewY -
			this.yStart -
			this._documentAnchorPosition[1];

		return result;
	}

	public override canScrollHorizontal(
		documentAnchor: CanvasSectionObject,
	): boolean {
		return this.viewSize.pX > Math.round(documentAnchor.size[0] * 0.5);
	}

	public getTotalSideSpace(): number {
		Util.ensureValue(app.activeDocument);

		const anchorWidth = this.getDocumentAnchorSection().size[0];
		// Right page edge is the width center position + page width (with its gap).
		const rightPageRightEdge =
			this.halfWidth + this.viewGap + app.activeDocument.fileSize.pX;
		// Compute the actual right-side space and double it, because
		// CommentSection.calculateAvailableSpace() halves the result.
		return (anchorWidth - rightPageRightEdge) * 2;
	}
}
