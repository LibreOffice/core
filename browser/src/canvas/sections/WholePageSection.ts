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
	A section that lies over the whole page wherever the document is shown, and takes the mouse
	there. It knows the place on the page of a point on it.
*/
abstract class WholePageSection extends CanvasSectionObject {
	documentObject: boolean = true;

	constructor(name: string) {
		super(name);
		this.size = app.sectionContainer.getDocumentAnchorSection().size;
	}

	/// The section covers the page wherever the document is shown.
	isHit(point: number[]): boolean {
		const page = this.containerObject.getDocumentAnchorSection();
		return (
			point[0] >= page.myTopLeft[0] &&
			point[0] <= page.myTopLeft[0] + page.size[0] &&
			point[1] >= page.myTopLeft[1] &&
			point[1] <= page.myTopLeft[1] + page.size[1]
		);
	}

	// The section is added while the document is on screen, so it places itself right away.
	onInitialize(): void {
		this.onNewDocumentTopLeft();
	}

	onNewDocumentTopLeft(): void {
		Util.ensureValue(app.activeDocument);
		const viewed = app.activeDocument.activeLayout.viewedRectangle;
		this.setPosition(viewed.pX1, viewed.pY1);
	}

	/// Whether each axis of the pane of a sheet that a drag began in is frozen. The drag keeps to
	/// that pane until it ends, as it keeps to its ScGridWindow on the desktop. Null outside one.
	private heldPane: boolean[] | null = null;

	/// Whether the section takes its points as on a sheet, where frozen panes do not scroll.
	private static onASheet(): boolean {
		const docLayer = app.map._docLayer;
		return docLayer._docType === 'spreadsheet' && !docLayer.isCalcRTL();
	}

	/// The point of the view, counted from the document anchor, of a point on the section.
	private inTheView(point: cool.SimplePoint): number[] {
		const anchor = this.containerObject.getDocumentAnchor();
		return [
			point.pX + this.myTopLeft[0] - anchor[0],
			point.pY + this.myTopLeft[1] - anchor[1],
		];
	}

	/// A drag begins at that point on the section, and its points keep to the pane it is in.
	protected holdThePane(point: cool.SimplePoint): void {
		if (!WholePageSection.onASheet()) return;
		const [x, y] = this.inTheView(point);
		this.heldPane = MouseControl.frozenAt(x, y);
	}

	/// The drag is over.
	protected releaseThePane(): void {
		this.heldPane = null;
	}

	/// The place on the page, in twips, of a point on the section.
	protected inTheDocument(point: cool.SimplePoint): cool.Point {
		const inDocument = point.clone();
		if (WholePageSection.onASheet()) {
			// A frozen pane of a sheet does not scroll, and the start of the view that the
			// section is placed at can lie under one, so the point counts from the document
			// anchor as the mouse of the cells does.
			const [viewX, viewY] = this.inTheView(point);
			const [x, y] = MouseControl.viewToDocument(
				viewX,
				viewY,
				this.heldPane ?? undefined,
			);
			inDocument.pX = x;
			inDocument.pY = y;
		} else {
			inDocument.pX += this.position[0];
			inDocument.pY += this.position[1];
		}
		return new cool.Point(inDocument.x, inDocument.y);
	}
}
