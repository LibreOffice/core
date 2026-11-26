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

describe('The grid of the page', function () {
	// The settings of the user, by key, the states told to the widgets, the states the engine
	// reported and the messages sent to the engine.
	let settings: Map<string, string>;
	let told: { commandName: string; state: string }[];
	let engineStates: { [command: string]: string };
	let sent: string[];

	let saved: { [name: string]: any };
	beforeEach(function () {
		saved = {
			instance: (RenderManager as any)._instance,
			prefs: window.prefs,
			map: (app as any).map,
			socket: (app as any).socket,
			file: (app as any).file,
			impress: (app as any).impress,
			activeDocument: (app as any).activeDocument,
			twipsToPixels: app.twipsToPixels,
			followsTheSettingsFile: (PageGridSettings as any).followsTheSettingsFile,
		};
		// The settings are told again when the settings file of the user arrives. These tests
		// tell them themselves, so no listener is added to the window.
		(PageGridSettings as any).followsTheSettingsFile = true;

		settings = new Map();
		told = [];
		engineStates = {};
		sent = [];

		window.prefs = {
			getBoolean: (key: string, fallback: boolean = false) =>
				settings.has(key) ? settings.get(key) === 'true' : fallback,
			set: (key: string, value: any) => settings.set(key, String(value)),
		} as any;
		(app as any).map = {
			fire(type: string, event: any) {
				if (type === 'commandstatechanged') told.push(event);
			},
			on() {},
			off() {},
			getDocType: () => 'presentation',
			stateChangeHandler: {
				getItemValue: (command: string) => engineStates[command],
			},
			_docLayer: { _selectedPart: 0 },
		};
		(app as any).socket = {
			sendMessage: (message: string) => sent.push(message),
		};
	});
	afterEach(function () {
		(RenderManager as any)._instance = saved.instance;
		window.prefs = saved.prefs;
		(app as any).map = saved.map;
		(app as any).socket = saved.socket;
		(app as any).file = saved.file;
		(app as any).impress = saved.impress;
		(app as any).activeDocument = saved.activeDocument;
		app.twipsToPixels = saved.twipsToPixels;
		(PageGridSettings as any).followsTheSettingsFile =
			saved.followsTheSettingsFile;
		cool.VectorPageGrid.forget();
	});

	// Only what a test does after the manager is made counts as sent.
	function drawFromVectors(): ImpressVectorManager {
		const manager = new ImpressVectorManager();
		(RenderManager as any)._instance = manager;
		sent.length = 0;
		return manager;
	}

	function drawIntoTiles(): void {
		(RenderManager as any)._instance = new BitmapTileManager();
	}

	describe('settings in a view drawn from vector primitives', function () {
		beforeEach(function () {
			drawFromVectors();
		});

		it('are off for a user who never switched them, whatever the engine reports', function () {
			engineStates['.uno:GridVisible'] = 'true';
			engineStates['.uno:GridUse'] = 'true';

			nodeassert.strictEqual(PageGridSettings.showsGrid(), false);
			nodeassert.strictEqual(PageGridSettings.snapsToGrid(), false);
		});

		it('switch as settings of the user, tell the widgets and send nothing to the engine', function () {
			nodeassert.strictEqual(PageGridSettings.toggle('.uno:GridVisible'), true);
			nodeassert.strictEqual(settings.get('presentation.ShowGrid'), 'true');
			nodeassert.strictEqual(PageGridSettings.showsGrid(), true);
			nodeassert.deepStrictEqual(told, [
				{ commandName: '.uno:GridVisible', state: 'true' },
			]);

			PageGridSettings.toggle('.uno:GridVisible');
			nodeassert.strictEqual(PageGridSettings.showsGrid(), false);
			nodeassert.deepStrictEqual(sent, []);
		});

		it('keep Snap to Grid apart from Show Grid', function () {
			PageGridSettings.toggle('.uno:GridUse');

			nodeassert.strictEqual(settings.get('presentation.SnapToGrid'), 'true');
			nodeassert.strictEqual(PageGridSettings.snapsToGrid(), true);
			nodeassert.strictEqual(PageGridSettings.showsGrid(), false);
		});

		it('are kept for each document type', function () {
			(app as any).map.getDocType = () => 'drawing';
			PageGridSettings.toggle('.uno:GridVisible');

			nodeassert.strictEqual(settings.get('drawing.ShowGrid'), 'true');
			nodeassert.strictEqual(settings.has('presentation.ShowGrid'), false);
		});

		it('leave aside the state the engine sends for the two commands only', function () {
			nodeassert.strictEqual(
				PageGridSettings.givesTheState('.uno:GridVisible'),
				true,
			);
			nodeassert.strictEqual(
				PageGridSettings.givesTheState('.uno:GridUse'),
				true,
			);
			nodeassert.strictEqual(
				PageGridSettings.givesTheState('.uno:Bold'),
				false,
			);
		});

		it('are told to the widgets when the document loads', function () {
			settings.set('presentation.SnapToGrid', 'true');

			nodeassert.strictEqual(PageGridSettings.announce(), true);
			nodeassert.deepStrictEqual(told, [
				{ commandName: '.uno:GridVisible', state: 'false' },
				{ commandName: '.uno:GridUse', state: 'true' },
			]);
		});
	});

	describe('settings in a view drawn into tiles', function () {
		beforeEach(function () {
			drawIntoTiles();
		});

		it('are left to the engine', function () {
			engineStates['.uno:GridVisible'] = 'true';

			nodeassert.strictEqual(
				PageGridSettings.toggle('.uno:GridVisible'),
				false,
			);
			nodeassert.strictEqual(settings.size, 0);
			nodeassert.strictEqual(PageGridSettings.showsGrid(), true);
			nodeassert.strictEqual(PageGridSettings.snapsToGrid(), false);
			nodeassert.strictEqual(
				PageGridSettings.givesTheState('.uno:GridVisible'),
				false,
			);
			nodeassert.strictEqual(PageGridSettings.announce(), false);
			nodeassert.deepStrictEqual(told, []);
		});
	});

	/*
		A page 1000 wide and 800 high with margins of 100 at the sides and 50 at the top and the
		bottom, so the grid fills an area of 800 by 700 from (100, 50). A coarse step of 200 with
		two fine steps in it. With a twips correction of 1 the lengths are in twips, and at 0.1
		pixels for a twip a coarse step is 20 pixels and a fine one 10.
	*/
	describe('drawing in a view drawn from vector primitives', function () {
		let manager: ImpressVectorManager;
		beforeEach(function () {
			manager = drawFromVectors();
			settings.set('presentation.ShowGrid', 'true');
			cool.VectorPageGrid.forget();
			(app as any).file = { fileBasedView: false };
			(app as any).impress = {
				twipsCorrection: 1,
				partList: [
					{
						part: 'S0',
						mode: cool.VectorMode.Slides,
						width: 1000,
						height: 800,
						leftBorder: 100,
						rightBorder: 100,
						upperBorder: 50,
						lowerBorder: 50,
						gridCoarseWidth: 200,
						gridCoarseHeight: 200,
						innerSpacesX: 2,
						innerSpacesY: 2,
					},
				],
			};
			app.twipsToPixels = 0.1;
			showTheArea(new cool.SimpleRectangle(0, 0, 1000, 800));
		});

		function showTheArea(visible: cool.SimpleRectangle): void {
			(app as any).activeDocument = {
				activeModes: [cool.VectorMode.Slides],
				activeLayout: { viewedRectangle: visible },
			};
		}

		function gridEntry(): cool.SlideObject | undefined {
			cool.VectorPageGrid.update();
			return (manager as any)._viewOnlyEntries.get(
				cool.VectorPageGrid.entryName,
			);
		}

		function gridPoints(): { x: number; y: number }[] {
			const entry = gridEntry();
			nodeassert.ok(entry, 'no grid entry');
			const grid = entry.primitives?.[0] as
				cool.PointArrayPrimitive | undefined;
			return grid?.points ?? [];
		}

		function has(
			points: { x: number; y: number }[],
			x: number,
			y: number,
		): boolean {
			return points.some(
				(point) => Math.abs(point.x - x) < 1e-6 && Math.abs(point.y - y) < 1e-6,
			);
		}

		it('lies behind the objects and starts one step inside the margins', function () {
			nodeassert.strictEqual(gridEntry()?.viewOnly, 'behindObjects');

			const points = gridPoints();
			nodeassert.ok(points.length > 0, 'no points');
			nodeassert.ok(points.every((point) => point.x > 100 && point.y > 50));
		});

		it('marks a coarse point with a cross one pixel to each side', function () {
			const points = gridPoints();
			for (const [x, y] of [
				[300, 250],
				[290, 250],
				[310, 250],
				[300, 240],
				[300, 260],
			])
				nodeassert.ok(has(points, x, y), 'no point at ' + x + ', ' + y);
		});

		it('marks the fine points along the lines between the coarse points', function () {
			const points = gridPoints();
			nodeassert.ok(has(points, 200, 250), 'no fine point on the row');
			nodeassert.ok(has(points, 300, 150), 'no fine point on the column');
			nodeassert.ok(!has(points, 200, 150), 'a fine point inside a cell');
		});

		// At 0.04 pixels for a twip a coarse step of 200 is 8 pixels, so it becomes 400. A fine
		// step of 100 is 4 pixels and stays.
		it('doubles the steps while the points are too close on screen', function () {
			app.twipsToPixels = 0.04;

			const points = gridPoints();
			nodeassert.ok(
				!has(points, 300, 250),
				'a cross at the coarse step of 200',
			);
			nodeassert.ok(
				has(points, 500, 450),
				'no cross at the coarse step of 400',
			);
			nodeassert.ok(has(points, 475, 450), 'no arm of 25 twips, one pixel');
			nodeassert.ok(has(points, 300, 450), 'no fine point at the step of 100');
		});

		// The coarse points reach one step past the visible area, and the fine points fill the
		// last of those steps.
		it('makes only the points of the visible area', function () {
			showTheArea(new cool.SimpleRectangle(0, 0, 300, 300));

			const points = gridPoints();
			nodeassert.ok(has(points, 300, 250));
			nodeassert.ok(points.length > 0, 'no points');
			nodeassert.ok(points.every((point) => point.x <= 400 && point.y <= 350));
		});

		it('goes away when Show Grid is switched off', function () {
			nodeassert.ok(gridEntry());

			settings.set('presentation.ShowGrid', 'false');
			nodeassert.strictEqual(gridEntry(), undefined);
		});

		// The grid shows on the page and nowhere else, so a press on one of its points meets what
		// lies under that point. A press on the object meets the object.
		it('is not met by the hit test', function () {
			manager.handleVectorPrimitivesResponse({
				partId: 'S0',
				objects: [
					{ id: 0, kind: 'page', width: 1000, height: 800, primitives: [] },
					{ id: 11, x: 600, y: 500, width: 100, height: 100, primitives: [] },
				],
			});
			const data: any = manager.requestPart(0, cool.VectorMode.Slides);
			nodeassert.ok(has(gridPoints(), 300, 250), 'no grid point to press on');

			const entryAt = (x: number, y: number) =>
				cool.VectorHitTest.topmostEntryAt(
					data,
					{ x: x, y: y, toleranceX: 10, toleranceY: 10 },
					(entry: cool.SlideObject) => entry.kind !== 'page',
					(entry: cool.SlideObject) =>
						VectorPartManagerBase.entryOrigin(data, entry),
					() => true,
				);
			nodeassert.strictEqual(entryAt(650, 550)?.id, 11);
			nodeassert.strictEqual(entryAt(300, 250), undefined);
		});

		// The page is drawn again only when the grid changes.
		it('is made again only when what it shows changes', function () {
			gridEntry();
			const version = manager.viewOnlyVersion();

			gridEntry();
			nodeassert.strictEqual(manager.viewOnlyVersion(), version);

			showTheArea(new cool.SimpleRectangle(0, 100, 1000, 800));
			gridEntry();
			nodeassert.strictEqual(manager.viewOnlyVersion(), version + 1);
		});
	});
});
