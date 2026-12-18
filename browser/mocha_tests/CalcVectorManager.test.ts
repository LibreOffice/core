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

// The id that the status names the sheet first listed at the index by, in the form of a GUID.
function calcSheetId(part: number): string {
	return '{00000000-0000-0000-0000-' + ('000000000000' + part).slice(-12) + '}';
}

// The ids of a status that lists the given number of sheets.
function calcSheetIds(count: number): string[] {
	const ids: string[] = [];
	for (let part = 0; part < count; part++) ids.push(calcSheetId(part));
	return ids;
}

describe('CalcVectorManager requests', function () {
	let recorder: SocketRecorder;
	let manager: CalcVectorManager;
	let changes: number;

	beforeEach(function () {
		recorder = new SocketRecorder();
		app.calc.partIds = calcSheetIds(4);
		manager = new CalcVectorManager();
		changes = 0;
		manager.onVectorChanged(() => changes++);
	});
	afterEach(function () {
		recorder.restore();
		app.calc.partIds = null;
	});

	it('acknowledges a tile that comes after the view switched to vectors, and keeps none', function () {
		const savedParse = (app.socket as any).parseServerCmd;
		// The tile message as the socket parses it.
		(app.socket as any).parseServerCmd = () => ({ part: '0', wireId: 5 });
		try {
			manager.onTileMsg('tile: wid=5', {
				rawData: new Uint8Array(8),
				isKeyframe: true,
			});
		} finally {
			(app.socket as any).parseServerCmd = savedParse;
		}
		nodeassert.deepStrictEqual(recorder.sent, ['tileprocessed wids=5']);
		nodeassert.strictEqual(manager.tileCount(), 0);
	});

	// The request ids named by the messages sent, in their order.
	function requestIds(): number[] {
		return recorder.sent.map((message) =>
			Number(message.split('requestid=')[1].split('&')[0]),
		);
	}

	// The sheets named by the messages sent, in their order, each by its index in the status.
	function parts(): number[] {
		return recorder.sent.map((message) =>
			(app.calc.partIds ?? []).indexOf(
				message.split('partid=')[1].split('&')[0],
			),
		);
	}

	// The block that each message asks for, or '' for a request without one.
	function blocksAsked(): string[] {
		return recorder.sent.map(
			(message) => message.split('blocks=')[1]?.split('&')[0] ?? '',
		);
	}

	function wholeBlock(
		blockRow: number,
		blockColumn: number,
	): cool.CalcBlockUpdate {
		return {
			kind: 'cells',
			blockRow,
			blockColumn,
			startRow: blockRow * 64,
			startColumn: blockColumn * 16,
			endRow: (blockRow + 1) * 64 - 1,
			endColumn: (blockColumn + 1) * 16 - 1,
			version: 3,
			from: cool.calcVersionWhole,
			bounds: { x: [0, 0], y: [0, 0], right: [16, 0], bottom: [64, 0] },
			rows: [],
		};
	}

	// A whole answer for the sheet that carries the given blocks.
	function answer(
		part: number,
		requestId: number,
		blocks: cool.CalcBlockUpdate[],
	): cool.CalcVectorResponse {
		return {
			type: 'vectorprimitives',
			docType: 'spreadsheet',
			mode: 0,
			partId: calcSheetId(part),
			epoch: 7,
			requestId,
			version: 3,
			blockRows: 64,
			blockColumns: 16,
			objects: blocks,
		};
	}

	// Move the time every request was sent back past the timeout.
	function ageRequests(): void {
		for (const request of (manager as any)._requests.requests())
			request.sent -= 2 * (CalcVectorManager as any).requestTimeout;
	}

	it('names the sheet by the id from the status', function () {
		manager.requestBlocks(1, [[0, 0]]);

		nodeassert.strictEqual(
			recorder.sent[0].split('partid=')[1].split('&')[0],
			calcSheetId(1),
		);
	});

	it('asks for nothing before the status names the sheets', function () {
		app.calc.partIds = null;

		manager.requestBlocks(0, [[0, 0]]);

		nodeassert.deepStrictEqual(recorder.sent, []);
		nodeassert.strictEqual(manager.getSheet(0), undefined);
	});

	it('keeps the blocks of a sheet that moved to another index', function () {
		manager.requestBlocks(0, [[0, 0]]);
		manager.handleVectorPrimitives(
			answer(0, requestIds()[0], [wholeBlock(0, 0)]),
		);
		const sent = recorder.sent.length;

		// Another sheet takes the first index.
		app.calc.partIds = [calcSheetId(9), calcSheetId(0)];
		manager.partIdsChanged();

		nodeassert.strictEqual(manager.getSheet(1)?.blocks.has('0:0'), true);
		nodeassert.strictEqual(manager.getSheet(1)?.part, 1);
		nodeassert.strictEqual(manager.getSheet(0), undefined);
		// The block is held, so the view of the moved sheet asks for nothing.
		manager.requestBlocks(1, [[0, 0]]);
		nodeassert.strictEqual(recorder.sent.length, sent);
	});

	it('takes a push for a sheet that moved under its new index', function () {
		manager.requestBlocks(0, [[0, 0]]);
		manager.handleVectorPrimitives(
			answer(0, requestIds()[0], [wholeBlock(0, 0)]),
		);
		app.calc.partIds = [calcSheetId(9), calcSheetId(0)];
		manager.partIdsChanged();

		const changed = wholeBlock(0, 0);
		changed.version = 4;
		manager.handleVectorPrimitives({
			type: 'vectorprimitivesdelta',
			docType: 'spreadsheet',
			mode: 0,
			partId: calcSheetId(0),
			epoch: 7,
			from: 3,
			version: 4,
			objects: [changed],
		});

		nodeassert.strictEqual(manager.getSheet(1)?.blocks.get('0:0')?.version, 4);
	});

	it('drops the blocks of a sheet that is gone from the status', function () {
		manager.requestBlocks(0, [[0, 0]]);
		const requestId = requestIds()[0];
		manager.handleVectorPrimitives(answer(0, requestId, [wholeBlock(0, 0)]));

		app.calc.partIds = [calcSheetId(1)];
		manager.partIdsChanged();

		nodeassert.strictEqual((manager as any)._sheets.size, 0);
		// A late answer for the sheet is not kept either.
		manager.handleVectorPrimitives(answer(0, requestId, [wholeBlock(0, 0)]));
		nodeassert.strictEqual((manager as any)._sheets.size, 0);
	});

	it('tells the server that a sheet gone from the status is held no more', function () {
		manager.requestBlocks(0, [[0, 0]]);
		manager.handleVectorPrimitives(
			answer(0, requestIds()[0], [wholeBlock(0, 0)]),
		);

		app.calc.partIds = [calcSheetId(1)];
		manager.partIdsChanged();

		nodeassert.strictEqual(
			recorder.sent[recorder.sent.length - 1],
			'commandvalues command=.uno:VectorForgetPart?partid=' + calcSheetId(0),
		);
	});

	it('draws nothing again for a status with the same sheet list', function () {
		manager.partIdsChanged();
		const drawn = changes;

		app.calc.partIds = calcSheetIds(4);
		manager.partIdsChanged();

		nodeassert.strictEqual(changes, drawn);
	});

	it('asks for one block in each request, two at a time', function () {
		manager.requestBlocks(0, [
			[0, 0],
			[0, 1],
			[1, 0],
		]);

		nodeassert.deepStrictEqual(blocksAsked(), ['0:0', '0:1']);
	});

	it('asks for the next block once an answer arrives', function () {
		manager.requestBlocks(0, [
			[0, 0],
			[0, 1],
			[1, 0],
		]);
		manager.handleVectorPrimitives(
			answer(0, requestIds()[0], [wholeBlock(0, 0)]),
		);

		nodeassert.deepStrictEqual(blocksAsked(), ['0:0', '0:1', '1:0']);
		nodeassert.strictEqual(manager.getSheet(0)?.blocks.has('0:0'), true);
	});

	it('keeps an answer that comes after its request gave its place up', function () {
		manager.requestBlocks(0, [[0, 0]]);
		const late = requestIds()[0];
		ageRequests();
		(manager as any)._requests.expire();

		manager.handleVectorPrimitives(answer(0, late, [wholeBlock(0, 0)]));

		nodeassert.strictEqual(manager.getSheet(0)?.blocks.has('0:0'), true);
	});

	it('drops an answer for a sheet it no longer holds', function () {
		manager.requestBlocks(0, [[0, 0]]);
		const requestId = requestIds()[0];
		manager.clearAll();

		manager.handleVectorPrimitives(answer(0, requestId, [wholeBlock(0, 0)]));

		nodeassert.strictEqual(manager.getSheet(0), undefined);
	});

	it('asks again for the blocks of a request that ran out of time', function () {
		manager.requestBlocks(0, [
			[0, 0],
			[0, 1],
			[1, 0],
		]);
		ageRequests();
		const before = changes;
		(manager as any)._requests.expire();

		// The waiting block takes the freed place, and the view asks to redraw.
		nodeassert.deepStrictEqual(blocksAsked(), ['0:0', '0:1', '1:0']);
		nodeassert.strictEqual(changes, before + 1);
		manager.requestBlocks(0, [
			[0, 0],
			[0, 1],
			[1, 0],
		]);
		nodeassert.deepStrictEqual(blocksAsked(), ['0:0', '0:1', '1:0', '0:0']);
		nodeassert.deepStrictEqual(parts(), [0, 0, 0, 0]);
	});

	it('keeps an object that moved to a block named before the one it left', function () {
		manager.requestBlocks(0, [
			[0, 0],
			[0, 1],
		]);
		const ids = requestIds();
		const object = (version: number): cool.CalcDrawingEntry => ({
			kind: 'drawing',
			id: 42,
			version,
			content: { primitives: [] } as unknown as cool.CalcDrawingContent,
		});
		manager.handleVectorPrimitives(
			answer(0, ids[0], [{ ...wholeBlock(0, 0), objects: [] }]),
		);
		manager.handleVectorPrimitives(
			answer(0, ids[1], [{ ...wholeBlock(0, 1), objects: [object(3)] }]),
		);

		// The push names the block the object joined before the one it left.
		const push = answer(0, undefined as unknown as number, [
			{ ...wholeBlock(0, 0), version: 4, from: 3, objects: [object(4)] },
			{ ...wholeBlock(0, 1), version: 4, from: 3, removed: [42] },
		]);
		push.version = 4;
		push.from = 3;
		delete (push as any).requestId;
		manager.handleVectorPrimitives(push);

		const sheet = manager.getSheet(0);
		nodeassert.strictEqual(sheet?.objects.get(42)?.version, 4);
		nodeassert.strictEqual(sheet?.blocks.get('0:0')?.objects.has(42), true);
		nodeassert.strictEqual(sheet?.blocks.get('0:1')?.objects.has(42), false);
	});

	it('keeps an object that left for a block not held and asks for that block', function () {
		manager.requestBlocks(0, [[0, 0]]);
		const object = (version: number): cool.CalcDrawingEntry => ({
			kind: 'drawing',
			id: 42,
			version,
			content: { primitives: [] } as unknown as cool.CalcDrawingContent,
		});
		const extent = (blockColumn: number): cool.CalcObjectBlock => ({
			blockRow: 0,
			blockColumn,
			startColumn: blockColumn * 16,
			startRow: 0,
			endColumn: blockColumn * 16 + 2,
			endRow: 4,
		});
		const first = answer(0, requestIds()[0], [
			{ ...wholeBlock(0, 0), objects: [object(3)] },
		]);
		first.objectBlocks = [extent(0)];
		manager.handleVectorPrimitives(first);

		// The push names only the block left: the engine has not built the other.
		const push = answer(0, 0, [
			{ ...wholeBlock(0, 0), version: 4, from: 3, removed: [42] },
		]);
		push.version = 4;
		push.from = 3;
		push.objectBlocks = [extent(1)];
		delete (push as any).requestId;
		manager.handleVectorPrimitives(push);

		const sheet = manager.getSheet(0);
		nodeassert.strictEqual(sheet?.objects.get(42)?.version, 3);
		nodeassert.deepStrictEqual(blocksAsked(), ['0:0', '0:1']);

		manager.handleVectorPrimitives(
			answer(0, requestIds()[1], [
				{ ...wholeBlock(0, 1), version: 4, objects: [object(4)] },
			]),
		);
		nodeassert.strictEqual(sheet?.objects.get(42)?.version, 4);
		nodeassert.strictEqual(sheet?.blocks.get('0:1')?.objects.has(42), true);
	});

	it('serves the sheet shown ahead of the requests of another sheet', function () {
		manager.requestBlocks(0, [
			[0, 0],
			[0, 1],
		]);
		const waiting = requestIds();

		manager.requestBlocks(1, [[0, 0]]);

		nodeassert.deepStrictEqual(parts(), [0, 0, 1]);
		// The answer of the request that gave its place up is still taken.
		manager.handleVectorPrimitives(answer(0, waiting[0], [wholeBlock(0, 0)]));
		nodeassert.strictEqual(manager.getSheet(0)?.blocks.has('0:0'), true);
	});

	it('keeps an answer on its way when it asks again after the view was away', function () {
		manager.requestBlocks(0, [[0, 0]]);
		const asked = requestIds()[0];

		manager.revalidateCachedParts();
		manager.handleVectorPrimitives(answer(0, asked, [wholeBlock(0, 0)]));

		nodeassert.ok(manager.getSheet(0)?.blocks.has('0:0'));
	});

	it('asks again for the blocks of the requests on their way before a reconnect', function () {
		manager.requestBlocks(0, [[0, 0]]);

		manager.forgetRequestsInFlight();
		manager.requestBlocks(0, [[0, 0]]);

		nodeassert.deepStrictEqual(blocksAsked(), ['0:0', '0:0']);
	});

	it('tells the listeners the newest input that an answer reflects', function () {
		let reflected: number | undefined;
		manager.onVectorChanged((_answered, inputSequence) => {
			reflected = inputSequence;
		});
		manager.requestBlocks(0, [[0, 0]]);
		const values = answer(0, requestIds()[0], [wholeBlock(0, 0)]);
		values.inputSequence = 12;

		manager.handleVectorPrimitives(values);

		nodeassert.strictEqual(reflected, 12);
	});

	it('asks again for a block that went stale while it was asked for', function () {
		manager.requestBlocks(0, [[0, 0]]);
		manager.handleVectorPrimitives(
			answer(0, requestIds()[0], [wholeBlock(0, 0)]),
		);
		manager.markPartStale(0);
		manager.requestBlocks(0, [[0, 0]]);
		const before = requestIds()[1];

		// The sheet changes again before the answer to the request comes.
		manager.markPartStale(0);
		const late = answer(0, before, []);
		late.blocks = ['0:0'];
		manager.handleVectorPrimitives(late);

		nodeassert.strictEqual(manager.getSheet(0)?.staleBlocks.has('0:0'), true);
		manager.requestBlocks(0, [[0, 0]]);
		nodeassert.deepStrictEqual(blocksAsked(), ['0:0', '0:0:3', '0:0:3']);

		// The answer to the request sent after the change brings the block up to date.
		const current = answer(0, requestIds()[2], []);
		current.blocks = ['0:0'];
		manager.handleVectorPrimitives(current);
		nodeassert.strictEqual(manager.getSheet(0)?.staleBlocks.has('0:0'), false);
	});

	it('takes the pushed changes of a stale sheet before it is asked for again', function () {
		manager.requestBlocks(0, [[0, 0]]);
		manager.handleVectorPrimitives(
			answer(0, requestIds()[0], [wholeBlock(0, 0)]),
		);
		manager.markPartStale(0);

		const push = answer(0, 0, [{ ...wholeBlock(0, 0), version: 4, from: 3 }]);
		push.type = 'vectorprimitivesdelta';
		push.version = 4;
		push.from = 3;
		delete (push as any).requestId;
		manager.handleVectorPrimitives(push);

		nodeassert.strictEqual(manager.getSheet(0)?.blocks.get('0:0')?.version, 4);
	});

	it('asks again for a block that a push names stale', function () {
		// After a change to many blocks, the engine names them stale instead of building them.
		manager.requestBlocks(0, [[0, 0]]);
		manager.handleVectorPrimitives(
			answer(0, requestIds()[0], [wholeBlock(0, 0)]),
		);

		const push = answer(0, 0, []);
		push.type = 'vectorprimitivesdelta';
		push.version = 4;
		push.from = 3;
		push.stale = ['0:0'];
		delete (push as any).requestId;
		manager.handleVectorPrimitives(push);

		const sheet = manager.getSheet(0);
		nodeassert.strictEqual(sheet?.staleBlocks.has('0:0'), true);
		// The block is still drawn as held, and is not taken as current up to the push.
		nodeassert.strictEqual(sheet?.blocks.get('0:0')?.current, 3);
		manager.requestBlocks(0, [[0, 0]]);
		nodeassert.deepStrictEqual(blocksAsked(), ['0:0', '0:0:3']);
	});

	it('refreshes the stale blocks near the view once the view has all it needs', function () {
		// Hold blocks 0:0, 2:0 and 9:0, then a push names 2:0 and 9:0 stale.
		for (const blockRow of [0, 2, 9]) {
			manager.requestBlocks(0, [[blockRow, 0]]);
			const ids = requestIds();
			manager.handleVectorPrimitives(
				answer(0, ids[ids.length - 1], [wholeBlock(blockRow, 0)]),
			);
		}
		const push = answer(0, 0, []);
		push.type = 'vectorprimitivesdelta';
		push.version = 4;
		push.from = 3;
		push.stale = ['2:0', '9:0'];
		delete (push as any).requestId;
		manager.handleVectorPrimitives(push);

		// The view shows block 0:0, which is current. Block 2:0 is near it, 9:0 is not.
		manager.requestBlocks(0, [[0, 0]]);
		nodeassert.deepStrictEqual(blocksAsked(), ['0:0', '2:0', '9:0', '2:0:3']);
	});

	it('refreshes the stale blocks around the view, not those towards a block held for a mark', function () {
		// Hold blocks 0:0, 4:0, 9:0 and 10:0, then a push names 4:0 and 10:0 stale.
		for (const blockRow of [0, 4, 9, 10]) {
			manager.requestBlocks(0, [[blockRow, 0]]);
			const ids = requestIds();
			manager.handleVectorPrimitives(
				answer(0, ids[ids.length - 1], [wholeBlock(blockRow, 0)]),
			);
		}
		const push = answer(0, 0, []);
		push.type = 'vectorprimitivesdelta';
		push.version = 4;
		push.from = 3;
		push.stale = ['4:0', '10:0'];
		delete (push as any).requestId;
		manager.handleVectorPrimitives(push);

		// The view shows block 9:0, and a mark of block 0:0 reaches into it. Block 10:0 is near
		// the view. Block 4:0 lies between the two blocks, far from the view.
		manager.requestBlocks(
			0,
			[
				[9, 0],
				[0, 0],
			],
			[0, 0],
			undefined,
			[[9, 0]],
		);
		nodeassert.deepStrictEqual(blocksAsked().slice(4), ['10:0:3']);
	});

	it('refreshes the stale blocks the view scrolls towards first, and further', function () {
		// The view shows block 5:0. Blocks 3:0 above it and 7:0 and 10:0 below it are stale.
		for (const blockRow of [5, 3, 7, 10]) {
			manager.requestBlocks(0, [[blockRow, 0]]);
			const ids = requestIds();
			manager.handleVectorPrimitives(
				answer(0, ids[ids.length - 1], [wholeBlock(blockRow, 0)]),
			);
		}
		const push = answer(0, 0, []);
		push.type = 'vectorprimitivesdelta';
		push.version = 4;
		push.from = 3;
		push.stale = ['3:0', '7:0', '10:0'];
		delete (push as any).requestId;
		manager.handleVectorPrimitives(push);

		// Scrolling down, 7:0 and then 10:0 below come before 3:0 above, and 10:0 is within the
		// longer reach. Held blocks travel together in one request.
		manager.requestBlocks(0, [[5, 0]], [0, 1]);
		nodeassert.deepStrictEqual(blocksAsked().slice(4), ['7:0:3,10:0:3,3:0:3']);
	});

	it('leaves a request free for the view while it refreshes the stale blocks around it', function () {
		// Hold blocks 0:0 and 2:0, then a push names 2:0 stale.
		for (const blockRow of [0, 2]) {
			manager.requestBlocks(0, [[blockRow, 0]]);
			const ids = requestIds();
			manager.handleVectorPrimitives(
				answer(0, ids[ids.length - 1], [wholeBlock(blockRow, 0)]),
			);
		}
		const push = answer(0, 0, []);
		push.type = 'vectorprimitivesdelta';
		push.version = 4;
		push.from = 3;
		push.stale = ['2:0'];
		delete (push as any).requestId;
		manager.handleVectorPrimitives(push);

		// The view shows 0:0 and 1:0, which is missing and asked for. While its answer is on its
		// way the refresh of 2:0 waits, and a block the view scrolls to goes out at once.
		manager.requestBlocks(0, [
			[0, 0],
			[1, 0],
		]);
		manager.requestBlocks(0, [
			[0, 0],
			[1, 0],
		]);
		nodeassert.deepStrictEqual(blocksAsked().slice(2), ['1:0']);
		manager.requestBlocks(0, [[3, 0]]);
		nodeassert.deepStrictEqual(blocksAsked().slice(2), ['1:0', '3:0']);

		// With both answered, the refresh goes out.
		const ids = requestIds();
		manager.handleVectorPrimitives(answer(0, ids[2], [wholeBlock(1, 0)]));
		manager.handleVectorPrimitives(answer(0, ids[3], [wholeBlock(3, 0)]));
		manager.requestBlocks(0, [
			[0, 0],
			[1, 0],
		]);
		nodeassert.deepStrictEqual(blocksAsked().slice(2), ['1:0', '3:0', '2:0:3']);
	});

	it('keeps the shift of a push for the stale blocks older than it', function () {
		// Hold blocks 0:0 and 2:0. A push after rows were inserted names 2:0 stale.
		for (const blockRow of [0, 2]) {
			manager.requestBlocks(0, [[blockRow, 0]]);
			const ids = requestIds();
			manager.handleVectorPrimitives(
				answer(0, ids[ids.length - 1], [wholeBlock(blockRow, 0)]),
			);
		}
		const push = answer(0, 0, []);
		push.type = 'vectorprimitivesdelta';
		push.version = 4;
		push.from = 3;
		push.stale = ['2:0'];
		push.shifts = [{ axis: 'rows', at: 100, by: 3, across: [0, 16383] }];
		delete (push as any).requestId;
		manager.handleVectorPrimitives(push);

		// The stale block predates the shift, the current one does not.
		const sheet = manager.getSheet(0)!;
		nodeassert.strictEqual(
			manager.blockShifts(sheet, sheet.blocks.get('2:0')!).length,
			1,
		);
		nodeassert.strictEqual(
			manager.blockShifts(sheet, sheet.blocks.get('0:0')!).length,
			0,
		);

		// Built again, the block no longer predates the shift, which is then forgotten.
		manager.requestBlocks(0, [[2, 0]]);
		const ids = requestIds();
		const built = answer(0, ids[ids.length - 1], [
			{ ...wholeBlock(2, 0), version: 5 },
		]);
		built.version = 5;
		manager.handleVectorPrimitives(built);
		nodeassert.strictEqual(
			manager.blockShifts(sheet, sheet.blocks.get('2:0')!).length,
			0,
		);
		nodeassert.strictEqual(sheet.shifts.length, 0);
	});

	it('places a stale block by the shift of the push that brings its tracked changes', function () {
		// Hold block 2:0 with a tracked change at row 150.
		const cellAt = (row: number): cool.CalcCellRange => ({
			startColumn: 0,
			startRow: row,
			endColumn: 0,
			endRow: row,
		});
		manager.requestBlocks(0, [[2, 0]]);
		manager.handleVectorPrimitives(
			answer(0, requestIds()[0], [
				{
					...wholeBlock(2, 0),
					trackedChanges: calcTrackedChanges([
						calcTrackedChange(1, 3, 'content', cellAt(150)),
					]),
				},
			]),
		);

		// Rows were inserted above. The engine has not built the block again, so the push names
		// it stale, and brings only its change, which moved with the rows.
		const push = answer(0, 0, [
			{
				...wholeBlock(2, 0),
				version: 4,
				from: 3,
				trackedChanges: calcTrackedChanges([
					calcTrackedChange(1, 4, 'content', cellAt(153)),
				]),
			},
		]);
		push.type = 'vectorprimitivesdelta';
		push.version = 4;
		push.from = 3;
		push.stale = ['2:0'];
		push.shifts = [{ axis: 'rows', at: 100, by: 3, across: [0, 16383] }];
		delete (push as any).requestId;
		manager.handleVectorPrimitives(push);

		// The change is where the engine has it, and the cells held predate the shift.
		const sheet = manager.getSheet(0)!;
		const block = sheet.blocks.get('2:0')!;
		nodeassert.strictEqual(block.changes.get(1)?.content.range?.startRow, 153);
		nodeassert.strictEqual(manager.blockShifts(sheet, block).length, 1);
		nodeassert.strictEqual(sheet.staleBlocks.has('2:0'), true);

		// The block is asked for from the version its cells were built at.
		manager.requestBlocks(0, [[2, 0]]);
		nodeassert.deepStrictEqual(blocksAsked(), ['2:0', '2:0:3']);
	});

	it('places the rows a stale block brings rebuilt where the engine has them', function () {
		manager.requestBlocks(0, [[2, 0]]);
		manager.handleVectorPrimitives(
			answer(0, requestIds()[0], [wholeBlock(2, 0)]),
		);

		// Rows were inserted above, and the engine built some rows of the block again for another
		// view, after the shift. The push names the block stale and brings those rows.
		const push = answer(0, 0, [
			{
				...wholeBlock(2, 0),
				version: 4,
				from: 3,
				rows: [{ row: 153, version: 4, content: { layers: { text: [] } } }],
			},
		]);
		push.type = 'vectorprimitivesdelta';
		push.version = 4;
		push.from = 3;
		push.stale = ['2:0'];
		push.shifts = [{ axis: 'rows', at: 100, by: 3, across: [0, 16383] }];
		delete (push as any).requestId;
		manager.handleVectorPrimitives(push);

		// The rows are not moved by the shift again.
		const sheet = manager.getSheet(0)!;
		const block = sheet.blocks.get('2:0')!;
		nodeassert.strictEqual(block.rows.has(153), true);
		nodeassert.deepStrictEqual(manager.blockShifts(sheet, block), []);
		nodeassert.strictEqual(sheet.staleBlocks.has('2:0'), true);
	});

	it('shows no tracked change that left a stale block out of view', function () {
		// Hold block 0:0 with a change in A1 and an inserted column C, whose mark runs down the
		// whole sheet.
		const cellA1 = { startColumn: 0, startRow: 0, endColumn: 0, endRow: 0 };
		const columnC = {
			startColumn: 2,
			startRow: 0,
			endColumn: 2,
			endRow: 1048575,
		};
		const marks = (cells: cool.CalcCellRange): cool.CalcObjectBlock => ({
			blockRow: 0,
			blockColumn: 0,
			...cells,
		});
		manager.requestBlocks(0, [[0, 0]]);
		const first = answer(0, requestIds()[0], [
			{
				...wholeBlock(0, 0),
				trackedChanges: calcTrackedChanges([
					calcTrackedChange(1, 3, 'content', cellA1),
					calcTrackedChange(2, 3, 'insertColumns', columnC),
				]),
			},
		]);
		first.trackedChanges = {
			blocks: [
				marks({ startColumn: 0, startRow: 0, endColumn: 2, endRow: 1048575 }),
			],
		};
		manager.handleVectorPrimitives(first);
		const sheet = manager.getSheet(0)!;
		const shown = () =>
			cool.CalcChangeMarks.changesOf(sheet).map((entry) => entry.id);
		nodeassert.deepStrictEqual(shown(), [1, 2]);

		// A push names the block stale. No view shows it, so it is not asked for again.
		const stale = answer(0, 0, []);
		stale.type = 'vectorprimitivesdelta';
		stale.version = 4;
		stale.from = 3;
		stale.stale = ['0:0'];
		delete (stale as any).requestId;
		manager.handleVectorPrimitives(stale);

		// The inserted column is accepted. The push builds on the previous push, which the stale
		// block did not take. It names the cells that the marks of the block still reach.
		const accepted = answer(0, 0, [
			{
				...wholeBlock(0, 0),
				version: 5,
				from: 4,
				trackedChanges: calcTrackedChanges([], [2]),
			},
		]);
		accepted.type = 'vectorprimitivesdelta';
		accepted.version = 5;
		accepted.from = 4;
		accepted.trackedChanges = { blocks: [marks(cellA1)] };
		delete (accepted as any).requestId;
		manager.handleVectorPrimitives(accepted);

		nodeassert.deepStrictEqual(shown(), [1]);
	});

	it('asks for a few missing blocks in one request when the view spans many blocks', function () {
		// At a low zoom the view spans 4 by 8 blocks, so missing blocks go four to a request.
		manager.requestBlocks(
			0,
			[
				[0, 0],
				[1, 0],
				[2, 0],
				[3, 0],
				[4, 0],
				[5, 0],
			],
			[0, 0],
			{ rows: 4, columns: 8 },
		);
		nodeassert.deepStrictEqual(blocksAsked(), ['0:0,1:0,2:0,3:0', '4:0,5:0']);
	});

	it('refreshes stale blocks farther away when the view spans more block rows', function () {
		// Hold blocks 0:0 and 7:0, then a push names 7:0 stale.
		for (const blockRow of [0, 7]) {
			manager.requestBlocks(0, [[blockRow, 0]]);
			const ids = requestIds();
			manager.handleVectorPrimitives(
				answer(0, ids[ids.length - 1], [wholeBlock(blockRow, 0)]),
			);
		}
		const push = answer(0, 0, []);
		push.type = 'vectorprimitivesdelta';
		push.version = 4;
		push.from = 3;
		push.stale = ['7:0'];
		delete (push as any).requestId;
		manager.handleVectorPrimitives(push);

		// A view of one block row reaches three block rows, which leaves 7:0 out. A view of four
		// block rows reaches eight.
		manager.requestBlocks(0, [[0, 0]], [0, 0], { rows: 1, columns: 1 });
		nodeassert.deepStrictEqual(blocksAsked().slice(2), []);
		manager.requestBlocks(0, [[0, 0]], [0, 0], { rows: 4, columns: 1 });
		nodeassert.deepStrictEqual(blocksAsked().slice(2), ['7:0:3']);
	});

	it('asks for a few held blocks in each request', function () {
		const held = [0, 1, 2, 3, 4, 5];
		for (const blockRow of held) {
			manager.requestBlocks(0, [[blockRow, 0]]);
			const ids = requestIds();
			manager.handleVectorPrimitives(
				answer(0, ids[ids.length - 1], [wholeBlock(blockRow, 0)]),
			);
		}
		manager.markPartStale(0);

		manager.requestBlocks(
			0,
			held.map((blockRow) => [blockRow, 0]),
		);
		nodeassert.deepStrictEqual(blocksAsked().slice(held.length), [
			'0:0:3,1:0:3,2:0:3,3:0:3',
			'4:0:3,5:0:3',
		]);
	});

	it('asks for a missing block in view before a stale block near it', function () {
		manager.requestBlocks(0, [[2, 0]]);
		manager.handleVectorPrimitives(
			answer(0, requestIds()[0], [wholeBlock(2, 0)]),
		);
		const push = answer(0, 0, []);
		push.type = 'vectorprimitivesdelta';
		push.version = 4;
		push.from = 3;
		push.stale = ['2:0'];
		delete (push as any).requestId;
		manager.handleVectorPrimitives(push);

		manager.requestBlocks(0, [[0, 0]]);
		nodeassert.deepStrictEqual(blocksAsked(), ['2:0', '0:0']);
	});

	it('asks again for the objects and settings of a stale sheet with no block in view', function () {
		manager.requestBlocks(0, [[0, 0]]);
		manager.handleVectorPrimitives(
			answer(0, requestIds()[0], [wholeBlock(0, 0)]),
		);
		manager.markPartStale(0);

		manager.requestBlocks(0, []);
		manager.requestBlocks(0, []);

		nodeassert.deepStrictEqual(blocksAsked(), ['0:0', '']);
	});
});

describe('CalcVectorManager eviction', function () {
	let recorder: SocketRecorder;
	let manager: CalcVectorManager;

	beforeEach(function () {
		recorder = new SocketRecorder();
		app.calc.partIds = calcSheetIds((CalcVectorManager as any).maxSheets + 1);
		manager = new CalcVectorManager();
	});
	afterEach(function () {
		recorder.restore();
		app.calc.partIds = null;
	});

	// Holds the sheet with its first block in view.
	function hold(part: number): void {
		manager.requestBlocks(part, [[0, 0]]);
		const asked = recorder.sent[recorder.sent.length - 1];
		const requestId = Number(asked.split('requestid=')[1].split('&')[0]);
		manager.handleVectorPrimitives({
			type: 'vectorprimitives',
			docType: 'spreadsheet',
			mode: 0,
			partId: calcSheetId(part),
			epoch: 7,
			requestId,
			version: 3,
			objects: [
				{
					kind: 'cells',
					blockRow: 0,
					blockColumn: 0,
					startRow: 0,
					startColumn: 0,
					endRow: 63,
					endColumn: 15,
					version: 3,
					from: cool.calcVersionWhole,
					bounds: { x: [0, 0], y: [0, 0], right: [16, 0], bottom: [64, 0] },
					rows: [],
				},
			],
		});
	}

	function heldParts(): number[] {
		return Array.from((manager as any)._sheets.values()).map(
			(sheet: any) => sheet.part,
		);
	}

	it('drops the sheets shown longest ago down to the limit', function () {
		const limit = (CalcVectorManager as any).maxSheets;
		for (let part = 0; part <= limit; part++) hold(part);

		manager.evict(limit, new Set(['0:0']));

		nodeassert.strictEqual(manager.getSheet(0), undefined);
		nodeassert.deepStrictEqual(heldParts().length, limit);
		nodeassert.strictEqual(manager.getSheet(limit) !== undefined, true);
	});

	it('keeps a sheet shown again ahead of the ones shown before', function () {
		const limit = (CalcVectorManager as any).maxSheets;
		for (let part = 0; part < limit; part++) hold(part);
		manager.evict(0, new Set(['0:0']));
		hold(limit);

		manager.evict(limit, new Set(['0:0']));

		nodeassert.strictEqual(manager.getSheet(0) !== undefined, true);
		nodeassert.strictEqual(manager.getSheet(1), undefined);
	});
});

describe('RenderManager for a spreadsheet', function () {
	let savedInstance: any;
	let savedIsEnabled: () => boolean;
	beforeEach(function () {
		savedInstance = (RenderManager as any)._instance;
		savedIsEnabled = cool.VectorRenderingConfig.isEnabled;
		(RenderManager as any)._instance = undefined;
	});
	afterEach(function () {
		(cool.VectorRenderingConfig as any).isEnabled = savedIsEnabled;
		(RenderManager as any)._instance = savedInstance;
	});

	it('draws a spreadsheet from vector primitives when the option is on', function () {
		(cool.VectorRenderingConfig as any).isEnabled = () => true;
		const manager = (RenderManager as any).makeInstance('spreadsheet');
		nodeassert.ok(manager instanceof CalcVectorManager);
		nodeassert.strictEqual(RenderManager.calcVectorManager(), manager);
		nodeassert.strictEqual(RenderManager.drawsFromObjects(), true);
		nodeassert.strictEqual(RenderManager.drawsSlidesFromVectors(), false);
	});

	it('keeps the change listeners when another manager takes over', function () {
		const savedListeners = (RenderManager as any)._vectorListeners;
		(RenderManager as any)._vectorListeners = [];
		try {
			const tiles: any = new BitmapTileManager();
			// The manager that draws tiles holds nothing to release here.
			tiles.discardAllCache = () => undefined;
			(RenderManager as any)._instance = tiles;
			let changes = 0;
			RenderManager.onVectorChanged(() => changes++);

			(cool.VectorRenderingConfig as any).isEnabled = () => true;
			const manager = (RenderManager as any).makeInstance('spreadsheet');
			manager.changedHere();

			nodeassert.strictEqual(changes, 1);
		} finally {
			(RenderManager as any)._vectorListeners = savedListeners;
		}
	});

	it('draws a spreadsheet from tiles when the option is off', function () {
		(cool.VectorRenderingConfig as any).isEnabled = () => false;
		const manager = (RenderManager as any).makeInstance('spreadsheet');
		nodeassert.ok(manager instanceof BitmapTileManager);
		nodeassert.strictEqual(RenderManager.calcVectorManager(), undefined);
		nodeassert.strictEqual(RenderManager.drawsFromObjects(), false);
	});
});

describe('calcWantedOrder', function () {
	function wanted(
		blockRow: number,
		inView: boolean,
		missing: boolean,
		distance: number,
	): cool.CalcWantedBlock {
		return { block: [blockRow, 0], inView, missing, distance };
	}

	it('asks for the missing blocks in view before the held ones', function () {
		// After a jump the engine builds a new block in the rows the view shows, and the rest of
		// it waits for the blocks in view that are still missing.
		const blocks = [
			wanted(0, true, false, 0.5),
			wanted(1, true, true, 1.5),
			wanted(2, false, true, 2.5),
			wanted(3, true, true, 0.7),
			wanted(4, false, false, 1),
		];
		blocks.sort(cool.calcWantedOrder);
		nodeassert.deepStrictEqual(
			blocks.map((entry) => entry.block[0]),
			[3, 1, 0, 4, 2],
		);
	});
});
