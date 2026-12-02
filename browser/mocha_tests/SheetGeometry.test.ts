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

describe('SheetGeometry', function () {
	describe('SheetGeometry public methods tests', function () {
		// To debug tests for some/one particular zoom levels, add to this array.
		var runOnlyForZooms: number[] = [];
		var runTestData = testData;
		if (runOnlyForZooms.length) {
			runTestData = testData.filter((testDataForZoom) =>
				runOnlyForZooms.includes(testDataForZoom.zoom),
			);
		}

		runTestData.forEach(function (testDataForZoom) {
			describe('Document zoom level = ' + testDataForZoom.zoom, function () {
				testsForDocZoom(testDataForZoom);
			});
		});
	});

	describe('SheetGeometry bugfix tests', function () {
		describe('update: On ungroup groups key will have an empty string - should not skip parsing', function () {
			var sgObj = {
				commandName: '.uno:SheetGeometryData',
				maxtiledcolumn: '1023',
				maxtiledrow: '500000',
				columns: {
					sizes: '1280:1023 ',
					hidden: '0:1023 ',
					filtered: '0:1023 ',
					groups: '',
				},
				rows: {
					sizes: '256:1048575 ',
					hidden: '0:1048575 ',
					filtered: '0:1048575 ',
					groups: '10:14:0:1, 13:9:0:1, 17:4:1:1, ',
				},
			};

			var tileSizePx = 256;
			// Important: this mirrors how it is done in CanvasTileLayer.js
			var tileWidthTwips = Math.round((tileSizePx * 15) / zoomToAbsScale(10));
			var tileHeightTwips = tileWidthTwips;

			var sg = new cool.SheetGeometry(
				sgObj,
				tileWidthTwips,
				tileHeightTwips,
				tileSizePx,
				0,
			);
			it('correctness of getRowGroupLevels() before ungroup', function () {
				nodeassert.equal(sg.getRowGroupLevels(), 3);
			});

			it('correctness of getRowGroupLevels() after ungroup', function () {
				sgObj.rows.groups = '';
				sg.update(sgObj, true, 0);
				nodeassert.equal(sg.getRowGroupLevels(), 0);
			});
		});

		describe('isForSheet: a sheet that took the index of another one is not the same sheet', function () {
			var sgObj = {
				commandName: '.uno:SheetGeometryData',
				maxtiledcolumn: '1023',
				maxtiledrow: '500000',
				columns: {
					sizes: '1280:1023 ',
					hidden: '0:1023 ',
					filtered: '0:1023 ',
					groups: '',
				},
				rows: {
					sizes: '256:1048575 ',
					hidden: '0:1048575 ',
					filtered: '0:1048575 ',
					groups: '',
				},
			};

			var tileSizePx = 256;
			var tileWidthTwips = Math.round((tileSizePx * 15) / zoomToAbsScale(10));
			var tileHeightTwips = tileWidthTwips;

			it('keeps the hash of the sheet the data was fetched for', function () {
				var sg = new cool.SheetGeometry(
					sgObj,
					tileWidthTwips,
					tileHeightTwips,
					tileSizePx,
					1,
					'sheet-b',
				);
				nodeassert.equal(sg.getPart(), 1);
				nodeassert.equal(sg.getPartHash(), 'sheet-b');
				nodeassert.equal(sg.isForSheet(1, 'sheet-b'), true);
			});

			it('is not for the sheet that moved into the same index', function () {
				var sg = new cool.SheetGeometry(
					sgObj,
					tileWidthTwips,
					tileHeightTwips,
					tileSizePx,
					1,
					'sheet-b',
				);
				// Sheet B was deleted and sheet C took index 1.
				nodeassert.equal(sg.isForSheet(1, 'sheet-c'), false);
				// The same sheet at another index is not the selected one either.
				nodeassert.equal(sg.isForSheet(2, 'sheet-b'), false);
			});

			it('falls back to the index when a hash is missing on either side', function () {
				var sg = new cool.SheetGeometry(
					sgObj,
					tileWidthTwips,
					tileHeightTwips,
					tileSizePx,
					1,
				);
				nodeassert.equal(sg.getPartHash(), undefined);
				nodeassert.equal(sg.isForSheet(1, 'sheet-c'), true);
				nodeassert.equal(sg.isForSheet(2, 'sheet-c'), false);
				sg.update(sgObj, true, 1, 'sheet-b');
				nodeassert.equal(sg.isForSheet(1, undefined), true);
			});

			it('follows its sheet to a new index without new data', function () {
				var sg = new cool.SheetGeometry(
					sgObj,
					tileWidthTwips,
					tileHeightTwips,
					tileSizePx,
					2,
					'sheet-c',
				);
				// The sheet before it was deleted, so sheet C sits at index 1 now.
				nodeassert.equal(sg.isSameSheet('sheet-c'), true);
				nodeassert.equal(sg.isSameSheet('sheet-b'), false);
				nodeassert.equal(sg.isSameSheet(undefined), false);
				sg.setPart(1);
				nodeassert.equal(sg.getPart(), 1);
				nodeassert.equal(sg.getPartHash(), 'sheet-c');
				nodeassert.equal(sg.isForSheet(1, 'sheet-c'), true);
			});

			it('takes the sheet named in the reply over the one the caller passes', function () {
				var namedObj = Object.assign({ part: '2', hash: 'sheet-c' }, sgObj);
				var sg = new cool.SheetGeometry(
					namedObj,
					tileWidthTwips,
					tileHeightTwips,
					tileSizePx,
					1,
					'sheet-b',
				);
				nodeassert.equal(sg.getPart(), 2);
				nodeassert.equal(sg.getPartHash(), 'sheet-c');
				nodeassert.equal(sg.isForSheet(2, 'sheet-c'), true);
				nodeassert.equal(sg.isForSheet(1, 'sheet-b'), false);
				// An update without a named sheet takes the caller's sheet again.
				sg.update(sgObj, true, 1, 'sheet-b');
				nodeassert.equal(sg.getPart(), 1);
				nodeassert.equal(sg.getPartHash(), 'sheet-b');
			});

			it('takes the hash of the sheet an update was fetched for', function () {
				var sg = new cool.SheetGeometry(
					sgObj,
					tileWidthTwips,
					tileHeightTwips,
					tileSizePx,
					1,
					'sheet-b',
				);
				sg.update(sgObj, true, 1, 'sheet-c');
				nodeassert.equal(sg.getPartHash(), 'sheet-c');
				nodeassert.equal(sg.isForSheet(1, 'sheet-b'), false);
				nodeassert.equal(sg.isForSheet(1, 'sheet-c'), true);
			});
		});

		describe('a row shorter than one pixel is one pixel high', function () {
			var sgObj = {
				commandName: '.uno:SheetGeometryData',
				maxtiledcolumn: '1023',
				maxtiledrow: '500000',
				columns: {
					sizes: '1280:1023 ',
					hidden: '0:1023 ',
					filtered: '0:1023 ',
					groups: '',
				},
				rows: {
					sizes: '10:99 256:1048575 ',
					hidden: '0:1048575 ',
					filtered: '0:1048575 ',
					groups: '',
				},
			};

			var tileSizePx = 256;
			var tileWidthTwips = Math.round((tileSizePx * 15) / zoomToAbsScale(10));
			var tileHeightTwips = tileWidthTwips;

			var sg = new cool.SheetGeometry(
				sgObj,
				tileWidthTwips,
				tileHeightTwips,
				tileSizePx,
				0,
			);

			it('each of the 100 short rows takes one pixel', function () {
				nodeassert.deepEqual(sg.getRowData(0), { startpos: 0, size: 1 });
				nodeassert.deepEqual(sg.getRowData(99), { startpos: 99, size: 1 });
			});

			it('the first normal row starts after the short rows', function () {
				nodeassert.deepEqual(sg.getRowData(100), { startpos: 100, size: 17 });
			});
		});
	});

	describe('getNextVisibleIndex', function () {
		// Hide rows 5 to 7, and every row from 1000 to the end.
		var sgObj = {
			commandName: '.uno:SheetGeometryData',
			maxtiledcolumn: '1023',
			maxtiledrow: '1999',
			columns: {
				sizes: '1280:1023 ',
				hidden: '0:1023 ',
				filtered: '0:1023 ',
				groups: '',
			},
			rows: {
				sizes: '256:1999 ',
				hidden: '0:4 7 999 1999 ',
				filtered: '0:1999 ',
				groups: '',
			},
		};
		var tileSizePx = 256; // width and height of one tile in device pixels
		var tileTwips = Math.round((tileSizePx * 15) / zoomToAbsScale(10));
		var sg = new cool.SheetGeometry(sgObj, tileTwips, tileTwips, tileSizePx, 0);
		var rows = sg.getRowsGeometry();
		const forward = cool.IndexDirection.Forward;
		const backward = cool.IndexDirection.Backward;

		it('steps to the next row when it is visible', function () {
			nodeassert.equal(rows.getNextVisibleIndex(3, forward), 4);
			nodeassert.equal(rows.getNextVisibleIndex(9, backward), 8);
		});

		it('skips a run of hidden rows', function () {
			nodeassert.equal(rows.getNextVisibleIndex(4, forward), 8);
			nodeassert.equal(rows.getNextVisibleIndex(8, backward), 4);
		});

		it('finds no row past the sheet edge or the last visible row', function () {
			nodeassert.equal(rows.getNextVisibleIndex(0, backward), -1);
			nodeassert.equal(rows.getNextVisibleIndex(999, forward), -1);
		});

		it('maps the end of the shown rows to the last row of the sheet', function () {
			const lastShown = rows.getElementData(999);
			const endPixels = lastShown.startpos + lastShown.size;
			nodeassert.equal(rows.getIndexFromPos(endPixels - 1, 'corepixels'), 999);
			nodeassert.equal(rows.getIndexFromPos(endPixels, 'corepixels'), 1999);
			nodeassert.equal(rows.getIndexFromPos(endPixels + 1, 'corepixels'), 1999);
			// 997 rows of 256 twips are shown.
			const endTwips = 997 * 256;
			nodeassert.equal(rows.getIndexFromPos(endTwips - 1, 'printtwips'), 999);
			nodeassert.equal(rows.getIndexFromPos(endTwips, 'printtwips'), 1999);
		});
	});

	function zoomToAbsScale(level: number): number {
		return Math.pow(1.2, level - 10);
	}

	function testsForDocZoom(testDataForZoom: TestDataForZoom) {
		var tileSizePx = 256;
		// Important: this mirrors how it is done in CanvasTileLayer.js
		var tileWidthTwips = Math.round(
			(tileSizePx * 15) / zoomToAbsScale(testDataForZoom.zoom),
		);
		var tileHeightTwips = tileWidthTwips;

		// To debug tests for some/one particular part levels, add to this array.
		var runOnlyForParts: number[] = [];
		var runPartsData = testDataForZoom.partsTestData;
		if (runOnlyForParts.length) {
			runPartsData = testDataForZoom.partsTestData.filter((partTestData) =>
				runOnlyForParts.includes(partTestData.part),
			);
		}

		runPartsData.forEach(function (partTestData) {
			var part = partTestData.part;
			var partTestDesc = ' part#' + part + ' - ' + partTestData.description;
			var sg = new cool.SheetGeometry(
				partTestData.sheetgeometrymsg,
				tileWidthTwips,
				tileHeightTwips,
				tileSizePx,
				part,
			);

			var viewBoundsTwips = testDataForZoom.viewBoundsTwips;
			sg.setViewArea(viewBoundsTwips.min, viewBoundsTwips.getSize());

			describe('Tests for' + partTestDesc, function () {
				testsForPart(partTestData, part, testDataForZoom.zoom, sg);
			});
		});
	}

	function testsForPart(
		partTestData: PartTestData,
		part: number,
		zoom: number,
		sg: cool.SheetGeometry,
	) {
		it('correctness of getPart()', function () {
			nodeassert.equal(sg.getPart(), part);
		});

		it('correctness of getViewColumnRange()', function () {
			var colrange = sg.getViewColumnRange();
			nodeassert.deepEqual(colrange, partTestData.viewCellArea.columnrange);
		});

		it('correctness of getViewRowRange()', function () {
			var rowrange = sg.getViewRowRange();
			nodeassert.deepEqual(rowrange, partTestData.viewCellArea.rowrange);
		});

		it('correctness of getRowData()', function () {
			var possize = sg.getRowData(partTestData.rowData.rowIndex);
			nodeassert.deepEqual(possize, partTestData.rowData.possize);
		});

		it('correctness of getColumnGroupLevels()', function () {
			var levels = sg.getColumnGroupLevels();
			nodeassert.equal(levels, partTestData.colGroupLevels);
		});

		it('correctness of getRowGroupLevels()', function () {
			var levels = sg.getRowGroupLevels();
			nodeassert.equal(levels, partTestData.rowGroupLevels);
		});

		it('correctness of getColumnGroupsDataInView()', function () {
			var groups = sg.getColumnGroupsDataInView();
			nodeassert.deepEqual(groups, partTestData.colGroupsInView);
		});

		it('correctness of getRowGroupsDataInView()', function () {
			var groups = sg.getRowGroupsDataInView();
			nodeassert.deepEqual(groups, partTestData.rowGroupsInView);
		});

		it('correctness of getTileTwipsAtZoom()', function () {
			var ttwipsAtZoom = sg.getTileTwipsAtZoom(
				partTestData.tileTwipsAtZoom.inputPoint,
				partTestData.tileTwipsAtZoom.zoomScale,
			);
			nodeassert.deepEqual(
				ttwipsAtZoom,
				partTestData.tileTwipsAtZoom.outputPoint,
			);
		});

		it('correctness of getTileTwipsPointFromPrint()', function () {
			var ttwips = sg.getTileTwipsPointFromPrint(
				partTestData.printTwipsToTile.inputPoint,
			);
			nodeassert.deepEqual(
				ttwips,
				partTestData.printTwipsToTile.gridAlignedOutputPoint,
			);
		});

		it('correctness of getPrintTwipsPointFromTile()', function () {
			// Feed the plain linear conversion of the input, not the grid-aligned
			// result, so the print-twips-from-tile direction maps back exactly
			// onto the original input point.
			var ptwips = sg.getPrintTwipsPointFromTile(
				partTestData.printTwipsToTile.outputPoint,
			);
			nodeassert.deepEqual(ptwips, partTestData.printTwipsToTile.inputPoint);
		});

		it('correctness of getTileTwipsSheetAreaFromPrint()', function () {
			var ptwips = sg.getTileTwipsSheetAreaFromPrint(
				partTestData.printTwipsSheetAreatoTile.inputArea,
			);
			nodeassert.deepEqual(
				ptwips,
				partTestData.printTwipsSheetAreatoTile.outputArea,
			);
		});

		it('correctness of getSize()', function () {
			var sheetSizeCorePixels = sg.getSize('corepixels');
			nodeassert.deepEqual(
				sheetSizeCorePixels,
				partTestData.sheetSize.corePixels,
				'Incorrect sheet size returned in core-pixels',
			);

			var sheetSizeTileTwips = sg.getSize('tiletwips');
			nodeassert.deepEqual(
				sheetSizeTileTwips,
				partTestData.sheetSize.tileTwips,
				'Incorrect sheet size returned in tile-twips',
			);

			var sheetSizePrintTwips = sg.getSize('printtwips');
			nodeassert.deepEqual(
				sheetSizePrintTwips,
				partTestData.sheetSize.printTwips,
				'Incorrect sheet size returned in print-twips',
			);
		});

		it('correctness of getCellRect()', function () {
			var cellRectData = partTestData.cellRectData;
			var cellBounds = sg.getCellRect(
				cellRectData.col,
				cellRectData.row,
				cellRectData.zoomScale,
			);
			nodeassert.deepEqual(
				cellBounds,
				cellRectData.cpixBoundsAtZoom,
				'Incorrect cell bounds at zoom returned',
			);

			var selfZoomScale = zoomToAbsScale(zoom);
			cellBounds = sg.getCellRect(
				cellRectData.col,
				cellRectData.row,
				selfZoomScale,
			);
			nodeassert.deepEqual(
				cellBounds,
				cellRectData.cpixBoundsAtSelfZoom,
				'Incorrect cell bounds at self zoom returned',
			);
		});

		it('correctness of getCellFromPos()', function () {
			var cellRectData = partTestData.cellRectData;
			var midPoint = cellRectData.cpixBoundsAtSelfZoom.getCenter(true);
			var cell = sg.getCellFromPos(midPoint, 'corepixels');
			nodeassert.deepEqual(
				cell,
				new cool.Point(cellRectData.col, cellRectData.row),
				'Incorrect cell indices at self zoom returned',
			);
		});

		it('correctness of getSnapDocPosX() and getSnapDocPosY()', function () {
			var cellRectData = partTestData.cellRectData;
			var midPoint = cellRectData.cpixBoundsAtSelfZoom.getCenter(true);

			var cellX = sg.getSnapDocPosX(midPoint.x, 'corepixels');
			nodeassert.deepEqual(
				cellX,
				cellRectData.cpixBoundsAtSelfZoom.min.x,
				'Incorrect cellX at self zoom returned',
			);

			var cellY = sg.getSnapDocPosY(midPoint.y, 'corepixels');
			nodeassert.deepEqual(
				cellY,
				cellRectData.cpixBoundsAtSelfZoom.min.y,
				'Incorrect cellY at self zoom returned',
			);
		});
	}
}); // root describe
