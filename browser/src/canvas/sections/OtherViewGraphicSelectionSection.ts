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

// This is used for other views' graphic selections.

class OtherViewGraphicSelectionSection extends CanvasSectionObject {
    documentObject: boolean = true;
    interactable: boolean = false; // We don't bother with events.
    zIndex: number = app.CSections.DefaultForDocumentObjects.zIndex;
    drawingOrder: number = app.CSections.DefaultForDocumentObjects.drawingOrder;
    processingOrder: number = app.CSections.DefaultForDocumentObjects.processingOrder;

    static sectionNamePrefix = 'OtherViewGraphicSelection ';
    static sectionPointers: Array<OtherViewGraphicSelectionSection> = [];

    constructor(viewId: number, rectangle: cool.SimpleRectangle, part: string, mode: number) {
        super(OtherViewGraphicSelectionSection.sectionNamePrefix + viewId);

        this.size = [rectangle.pWidth, rectangle.pHeight];
        this.position = [rectangle.pX1, rectangle.pY1];
        this.sectionProperties.color = app.LOUtil.rgbToHex(app.map.getViewCursorColor(viewId));

        this.sectionProperties.viewId = viewId;
        this.sectionProperties.part = part;
        this.sectionProperties.mode = mode;
        this.sectionProperties.viewLockInfo = null;
    }

    onDraw(frameCount?: number, elapsedTime?: number): void {
		this.context.save();
		this.context.setTransform(1, 0, 0, 1, 0, 0);
        this.context.strokeStyle = this.sectionProperties.color;
        this.context.lineWidth = 2;
        this.drawViewRectangle(this.boundingRectangle);
        this.context.restore();
    }

    // The index the part of this selection holds in the current part list, or -1 when no part
    // carries it. The part is kept as its identifier, because the index of a slide changes when
    // slides are inserted, deleted or moved.
    public getPartIndex(): number {
        return app.map._docLayer.getIndexFromPart(this.sectionProperties.part);
    }

    checkMyVisibility() {
        Util.ensureValue(app.activeDocument);

        let result = this.size[0] > 0 && this.size[1] > 0;

        if (result) {
            if (!app.map._docLayer.isWriter()) {
                if (this.getPartIndex() !== app.map._docLayer._selectedPart ||
                    !app.activeDocument.isModeActive(this.sectionProperties.mode))
                    result = false;
            }
        }
        return result;
    }

    public static addOrUpdateGraphicSelectionIndicator(viewId: number, rectangleData: Array<string>, part: string, mode: number) {
        let rectangle = new cool.SimpleRectangle(0, 0, 0, 0);
        if (rectangleData)
            rectangle = new cool.SimpleRectangle(parseInt(rectangleData[0]), parseInt(rectangleData[1]), parseInt(rectangleData[2]), parseInt(rectangleData[3]));

        if (app.map._docLayer.isCalc() && app.map._docLayer.sheetGeometry)
            app.map._docLayer.sheetGeometry.convertRectangleToTileTwipsWithoutGridSnap(rectangle);

        const sectionName = OtherViewGraphicSelectionSection.sectionNamePrefix + viewId;
        let section: OtherViewGraphicSelectionSection;
        if (app.sectionContainer.doesSectionExist(sectionName)) {
            section = app.sectionContainer.getSectionWithName(sectionName) as OtherViewGraphicSelectionSection;
            section.sectionProperties.part = part;
            section.sectionProperties.mode = mode;
            section.size[0] = rectangle.pWidth;
            section.size[1] = rectangle.pHeight;
            section.setPosition(rectangle.pX1, rectangle.pY1);
        }
        else {
            section = new OtherViewGraphicSelectionSection(viewId, rectangle, part, mode);
            app.sectionContainer.addSection(section);
            OtherViewGraphicSelectionSection.sectionPointers.push(section);
        }

        section.setShowSection(section.checkMyVisibility());
        ShapeLockLabelSection.update(viewId);
        app.sectionContainer.requestReDraw();
    }

    public static removeView(viewId: number) {
        const sectionName = OtherViewGraphicSelectionSection.sectionNamePrefix + viewId;
        if (app.sectionContainer.doesSectionExist(sectionName)) {
            const section = app.sectionContainer.getSectionWithName(sectionName) as OtherViewGraphicSelectionSection;
            OtherViewGraphicSelectionSection.sectionPointers.splice(OtherViewGraphicSelectionSection.sectionPointers.indexOf(section), 1);
            app.sectionContainer.removeSection(sectionName);
            app.sectionContainer.requestReDraw();
        }
    }

    public static setViewLockInfo(viewId: number, viewLockInfo: any) {
        const sectionName = OtherViewGraphicSelectionSection.sectionNamePrefix + viewId;
        if (app.sectionContainer.doesSectionExist(sectionName)) {
            const section = app.sectionContainer.getSectionWithName(sectionName) as OtherViewGraphicSelectionSection;
            section.sectionProperties.viewLockInfo = viewLockInfo;
        }
    }

    public static hasViewLockInfo(viewId: number) {
        const sectionName = OtherViewGraphicSelectionSection.sectionNamePrefix + viewId;
        if (app.sectionContainer.doesSectionExist(sectionName)) {
            const section = app.sectionContainer.getSectionWithName(sectionName) as OtherViewGraphicSelectionSection;
            return section.sectionProperties.viewLockInfo !== null;
        }
        else return false;
    }

    public static doesViewExist(viewId: number): boolean {
        const name = OtherViewGraphicSelectionSection.sectionNamePrefix + viewId;
        return app.sectionContainer.doesSectionExist(name);
    }

    public static getViewSection(viewId: number): OtherViewGraphicSelectionSection | null {
        if (OtherViewGraphicSelectionSection.doesViewExist(viewId)) {
            const name = OtherViewGraphicSelectionSection.sectionNamePrefix + viewId;
            return app.sectionContainer.getSectionWithName(name) as OtherViewGraphicSelectionSection;
        }
        return null;
    }

    public static updateVisibilities() {
        for (let i = 0; i < OtherViewGraphicSelectionSection.sectionPointers.length; i++) {
            const section = OtherViewGraphicSelectionSection.sectionPointers[i];
            section.setShowSection(section.checkMyVisibility());
        }
        ShapeLockLabelSection.updateVisibilities();
        app.sectionContainer.requestReDraw();
    }
}
