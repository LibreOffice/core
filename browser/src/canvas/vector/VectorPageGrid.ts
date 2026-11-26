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
 * VectorPageGrid - the grid of a slide or drawing page that is drawn from vector primitives,
 * while "Display Grid" is on. The grid is a setting of the view, not part of the document, so
 * the engine does not send it. It is an entry that only the view shows, made of primitives like
 * any object, and it lies over the background and the master page and behind the objects.
 *
 * The grid fills the area inside the page margins. A cross marks each point of the coarse grid
 * and a single pixel marks each point of the fine grid along the lines between them. The steps
 * double while they are too close together on screen, as the engine does for a page drawn into
 * tiles. Only the points in the visible area are made.
 */

/* global app */

namespace cool {
	/// The part info of a page, with all lengths in 1/100 mm.
	export interface PageGridInfo {
		width: number;
		height: number;
		leftBorder: number;
		rightBorder: number;
		upperBorder: number;
		lowerBorder: number;
		gridCoarseWidth: number;
		gridCoarseHeight: number;
		innerSpacesX: number;
		innerSpacesY: number;
	}

	/// The steps of the grid along one axis, in 1/100 mm.
	export interface PageGridSteps {
		step: number;
		smallStep: number;
		/// The count of fine steps that make up one coarse step. Zero when the grid has no fine
		/// points.
		smallSteps: number;
	}

	export class VectorPageGrid {
		/// The name the grid entry is kept under among the entries that only the view shows.
		static readonly entryName = 'pageGrid';

		// The default grid color of the engine.
		private static readonly gridColor = '#666666';
		// The coarse points are at least this many pixels apart on screen.
		private static readonly smallestViewDistance = 10;
		// The fine points are at least this many pixels apart on screen.
		private static readonly smallestSubdivisionViewDistance = 3;
		// The smallest coarse step in 1/100 mm.
		private static readonly minimalStep = 10;
		// Half the size of the cross that marks a coarse point, in pixels.
		private static readonly halfCrossSize = 1;

		// What the grid entry in place was made for. Empty while there is none.
		private static _madeFor = '';

		/// The grid of the page the view edits, or undefined while no grid shows on it.
		static shown(): PageGridInfo | undefined {
			if (app.file.fileBasedView) return undefined;
			if (
				app.map.stateChangeHandler.getItemValue('.uno:GridVisible') !== 'true'
			)
				return undefined;

			Util.ensureValue(app.activeDocument);
			// The part info describes the slides, and a master page has the size and margins of
			// the slides that use it. A notes page has a size of its own.
			const mode = app.activeDocument.activeModes[0];
			if (
				mode !== cool.VectorMode.Slides &&
				mode !== cool.VectorMode.MasterPages
			)
				return undefined;

			return app.impress.partList?.[app.map._docLayer._selectedPart];
		}

		/// Forget what the grid entry in place was made for, so the next update makes it again.
		/// The entry is held by the render manager, which a switch of the drawing replaces.
		static forget(): void {
			VectorPageGrid._madeFor = '';
		}

		/// Bring the grid entry of the edit view in line with the page, the zoom and the visible
		/// area. The entry is made again only when one of them changed.
		static update(): void {
			const info = VectorPageGrid.shown();
			Util.ensureValue(app.activeDocument);
			const visible = app.activeDocument.activeLayout.viewedRectangle;

			const madeFor =
				info ?
					[
						info.width,
						info.height,
						info.leftBorder,
						info.rightBorder,
						info.upperBorder,
						info.lowerBorder,
						info.gridCoarseWidth,
						info.gridCoarseHeight,
						info.innerSpacesX,
						info.innerSpacesY,
						app.twipsToPixels,
						visible.x1,
						visible.y1,
						visible.width,
						visible.height,
					].join(':')
				:	'';
			if (madeFor === VectorPageGrid._madeFor) return;
			VectorPageGrid._madeFor = madeFor;

			RenderManager.setViewOnlyEntry(
				VectorPageGrid.entryName,
				info ? VectorPageGrid._entryOf(info, visible) : undefined,
			);
		}

		/// The coarse step grows to at least the minimal step and then doubles until its points
		/// are far enough apart on screen. The fine step doubles the same way, and the fine
		/// points fill the whole of the coarse step that results. The scale is pixels for one
		/// 1/100 mm.
		static stepsOf(
			coarse: number,
			subdivisions: number,
			scale: number,
		): PageGridSteps {
			let step = Math.max(coarse, VectorPageGrid.minimalStep);
			let smallStep = subdivisions > 0 ? step / subdivisions : 0;

			while (step * scale < VectorPageGrid.smallestViewDistance) step *= 2;

			let smallSteps = 0;
			if (subdivisions > 0) {
				while (
					smallStep * scale <
					VectorPageGrid.smallestSubdivisionViewDistance
				)
					smallStep *= 2;
				smallSteps = Math.floor(step / smallStep);
			}

			return { step: step, smallStep: smallStep, smallSteps: smallSteps };
		}

		// The first and the end position of the coarse points that can show, in 1/100 mm from
		// the corner of the margins. The visible stretch is given the same way, and the area is
		// the size of the grid in 1/100 mm.
		private static _visibleRange(
			visibleStart: number,
			visibleEnd: number,
			areaSize: number,
			step: number,
			scale: number,
		): number[] {
			const reach = (VectorPageGrid.halfCrossSize + 1) / scale;
			const first = Math.floor((visibleStart - reach) / step) * step;
			const end = Math.ceil((visibleEnd + reach) / step) * step;
			return [Math.max(first, 0), Math.min(end, areaSize)];
		}

		// The entry that draws the grid over the visible area, in the twips of the page.
		private static _entryOf(
			info: PageGridInfo,
			visible: cool.SimpleRectangle,
		): SlideObject | undefined {
			const areaWidth = info.width - info.leftBorder - info.rightBorder;
			const areaHeight = info.height - info.upperBorder - info.lowerBorder;
			if (
				areaWidth <= 0 ||
				areaHeight <= 0 ||
				info.gridCoarseWidth <= 0 ||
				info.gridCoarseHeight <= 0
			)
				return undefined;

			// Twips for one 1/100 mm, and pixels for one 1/100 mm.
			const toTwips = app.impress.twipsCorrection;
			const scale = toTwips * app.twipsToPixels;

			const stepsX = VectorPageGrid.stepsOf(
				info.gridCoarseWidth,
				info.innerSpacesX,
				scale,
			);
			const stepsY = VectorPageGrid.stepsOf(
				info.gridCoarseHeight,
				info.innerSpacesY,
				scale,
			);

			const rangeX = VectorPageGrid._visibleRange(
				visible.x1 / toTwips - info.leftBorder,
				visible.x2 / toTwips - info.leftBorder,
				areaWidth,
				stepsX.step,
				scale,
			);
			const rangeY = VectorPageGrid._visibleRange(
				visible.y1 / toTwips - info.upperBorder,
				visible.y2 / toTwips - info.upperBorder,
				areaHeight,
				stepsY.step,
				scale,
			);
			if (rangeX[0] >= rangeX[1] || rangeY[0] >= rangeY[1]) return undefined;

			// The place in twips of the page of a position measured from the corner of the
			// margins.
			const twipsX = (x: number): number => (info.leftBorder + x) * toTwips;
			const twipsY = (y: number): number => (info.upperBorder + y) * toTwips;

			// A cross marks a coarse point only where the page has fine points as well. Without
			// them the coarse points are single pixels too. The arms of a cross are whole pixels
			// long at this zoom.
			const withCross = stepsX.smallSteps > 0 || stepsY.smallSteps > 0;
			const arm = VectorPageGrid.halfCrossSize / app.twipsToPixels;

			const points: { x: number; y: number }[] = [];

			// The points on the left and the top edge of the area are left out, so the grid
			// starts one step inside the margins.
			for (let x = rangeX[0]; x < rangeX[1]; x += stepsX.step) {
				const atLeftEdge = x === 0;
				const pointX = twipsX(x);

				for (let y = rangeY[0]; y < rangeY[1]; y += stepsY.step) {
					const atTopEdge = y === 0;
					const pointY = twipsY(y);

					if (!atLeftEdge && !atTopEdge) {
						points.push({ x: pointX, y: pointY });
						if (withCross) {
							points.push({ x: pointX - arm, y: pointY });
							points.push({ x: pointX + arm, y: pointY });
							points.push({ x: pointX, y: pointY - arm });
							points.push({ x: pointX, y: pointY + arm });
						}
					}

					// The fine points to the right of this coarse point, on its row.
					if (stepsX.smallSteps > 0 && !atTopEdge) {
						let fine = x + stepsX.smallStep;
						for (
							let index = 1;
							index < stepsX.smallSteps && fine < rangeX[1];
							index++, fine += stepsX.smallStep
						)
							points.push({ x: twipsX(fine), y: pointY });
					}

					// The fine points below this coarse point, on its column.
					if (stepsY.smallSteps > 0 && !atLeftEdge) {
						let fine = y + stepsY.smallStep;
						for (
							let index = 1;
							index < stepsY.smallSteps && fine < rangeY[1];
							index++, fine += stepsY.smallStep
						)
							points.push({ x: pointX, y: twipsY(fine) });
					}
				}
			}

			const grid: PointArrayPrimitive = {
				type: PointArrayPrimitive.type,
				color: VectorPageGrid.gridColor,
				points: points,
			};
			return { viewOnly: 'behindObjects', primitives: [grid] };
		}
	}
}
