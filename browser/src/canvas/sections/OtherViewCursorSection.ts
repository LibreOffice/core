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

// This is used for other views' cursors.

class TextCursorSection extends HTMLObjectSection {
	documentObject: boolean = true;
	interactable: boolean = true;
	zIndex: number = app.CSections.DefaultForDocumentObjects.zIndex;
	drawingOrder: number = app.CSections.DefaultForDocumentObjects.drawingOrder;
	processingOrder: number =
		app.CSections.DefaultForDocumentObjects.processingOrder;

	static sectionNamePrefix = 'OtherViewCursor ';
	static sectionPointers: Array<TextCursorSection> = [];

	constructor(
		viewId: number,
		color: string,
		rectangle: cool.SimpleRectangle,
		part: string,
		mode: number,
	) {
		super(
			TextCursorSection.sectionNamePrefix + viewId,
			rectangle.pWidth / app.dpiScale,
			rectangle.pHeight / app.dpiScale,
			new cool.SimplePoint(rectangle.x1, rectangle.y1),
		);

		this.sectionProperties.color = color;
		this.sectionProperties.viewId = viewId;
		this.sectionProperties.part = part;
		this.sectionProperties.mode = mode;
		this.sectionProperties.showCursor = true;
		this.showSection = true;
		this.getHTMLObject().style.backgroundColor = this.sectionProperties.color;
	}

	onDraw(frameCount?: number, elapsedTime?: number): void {
		// Outside a zoom animation the section container keeps document objects
		// positioned via onNewDocumentTopLeft, so the base behaviour suffices.
		if (app.sectionContainer.isInZoomAnimation())
			super.onDraw(frameCount, elapsedTime);
	}

	// The index the part of this cursor holds in the current part list, or -1 when no part
	// carries it. The part is kept as its identifier, because the index of a slide changes when
	// slides are inserted, deleted or moved.
	public getPartIndex(): number {
		return app.map._docLayer.getIndexFromPart(this.sectionProperties.part);
	}

	checkMyVisibility() {
		Util.ensureValue(app.activeDocument);

		let result = this.sectionProperties.showCursor && this.size[1] > 0;

		if (result) {
			if (!app.map._docLayer.isWriter()) {
				if (
					this.getPartIndex() !== app.map._docLayer._selectedPart ||
					!app.activeDocument.isModeActive(this.sectionProperties.mode)
				)
					result = false;
			}
		}

		if (result && app.file.textCursor.visible) {
			Util.ensureValue(app.file.textCursor.rectangle);
			const pos = [
				app.file.textCursor.rectangle.pX1,
				app.file.textCursor.rectangle.pY1,
			];
			if (this.position[0] === pos[0] && this.position[1] === pos[1])
				result = false;
		}

		if (result && app.map.isViewReadOnly(this.sectionProperties.viewId))
			result = false;

		return result;
	}

	// Show or hide the cursor according to the current state. The place of the
	// HTML object is held as a copy of a view-relative coordinate, so it is
	// taken again here: the visible area can have moved since the last cursor
	// position arrived.
	public applyVisibility(): void {
		this.setPosition(this.position[0], this.position[1]);
		this.setShowSection(this.checkMyVisibility());

		// The object is hidden while it lies outside the visible area.
		this.onNewDocumentTopLeft();
	}

	// Calculate the position of the cursor header above the actual cursor.
	getHeaderPosition(): cool.SimplePoint {
		return new cool.SimplePoint(
			this.position[0] * app.pixelsToTwips,
			(this.position[1] - 20) * app.pixelsToTwips,
		);
	}

	onMouseEnter(): void {
		if (!this.sectionProperties.username) {
			return;
		}

		// Show the name of the other user, even if the cursor position didn't change.
		app.definitions.cursorHeaderSection.showCursorHeader(
			this.sectionProperties.viewId,
			this.sectionProperties.username,
			this.getHeaderPosition(),
			this.sectionProperties.color,
		);
	}

	public static addOrUpdateOtherViewCursor(
		viewId: number,
		username: string,
		rectangleData: Array<string>,
		part: string,
		mode: number,
	) {
		let rectangle = new cool.SimpleRectangle(0, 0, 0, 0);
		const color = app.LOUtil.rgbToHex(app.map.getViewCursorColor(viewId));

		if (rectangleData) {
			rectangle = new cool.SimpleRectangle(
				parseInt(rectangleData[0]),
				parseInt(rectangleData[1]),
				parseInt(rectangleData[2]),
				parseInt(rectangleData[3]),
			);
		}

		rectangle.pWidth = 2 * app.dpiScale; // Width of the cursor.

		const sectionName = TextCursorSection.sectionNamePrefix + viewId;
		let section: TextCursorSection;
		if (app.sectionContainer.doesSectionExist(sectionName)) {
			section = app.sectionContainer.getSectionWithName(
				sectionName,
			) as TextCursorSection;
			section.sectionProperties.part = part;
			section.sectionProperties.mode = mode;
			section.size[0] = rectangle.pWidth;
			section.size[1] = rectangle.pHeight;

			section.getHTMLObject().style.width =
				section.size[0] / app.dpiScale + 'px';
			section.getHTMLObject().style.height =
				section.size[1] / app.dpiScale + 'px';

			section.setPosition(rectangle.pX1, rectangle.pY1);
		} else {
			section = new TextCursorSection(viewId, color, rectangle, part, mode);
			app.sectionContainer.addSection(section);
			TextCursorSection.sectionPointers.push(section);
		}

		section.applyVisibility();
		section.sectionProperties.username = username;

		if (section.showSection && section.isVisible)
			app.definitions.cursorHeaderSection.showCursorHeader(
				viewId,
				username,
				section.getHeaderPosition(),
				color,
			);

		app.sectionContainer.requestReDraw();
	}

	public static removeView(viewId: number) {
		const sectionName = TextCursorSection.sectionNamePrefix + viewId;
		if (app.sectionContainer.doesSectionExist(sectionName)) {
			const section = app.sectionContainer.getSectionWithName(
				sectionName,
			) as TextCursorSection;
			TextCursorSection.sectionPointers.splice(
				TextCursorSection.sectionPointers.indexOf(section),
				1,
			);
			app.sectionContainer.removeSection(sectionName);
			app.sectionContainer.requestReDraw();
		}
	}

	public static doesViewCursorSectionExist(viewId: number) {
		const name = TextCursorSection.sectionNamePrefix + viewId;
		return app.sectionContainer.doesSectionExist(name);
	}

	public static getViewCursorSection(viewId: number): TextCursorSection | null {
		if (TextCursorSection.doesViewCursorSectionExist(viewId)) {
			const name = TextCursorSection.sectionNamePrefix + viewId;
			return app.sectionContainer.getSectionWithName(name) as TextCursorSection;
		} else return null;
	}

	public static updateVisibilities() {
		for (let i = 0; i < TextCursorSection.sectionPointers.length; i++) {
			const section = TextCursorSection.sectionPointers[i];
			section.applyVisibility();
			if (!section.showSection)
				CursorHeaderSection.deletePopUpNow(section.sectionProperties.viewId);
		}
		app.sectionContainer.requestReDraw();
	}
}
