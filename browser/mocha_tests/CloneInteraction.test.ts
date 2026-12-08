/* -*- js-indent-level: 8; fill-column: 100 -*- */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

describe('A drag on copies in the engine', function () {
	let sent: string[];
	let savedSend: any;
	let savedNow: () => number;
	let savedPrefs: any;
	let limit: number;

	// the answers of the engine reach every listener the drag registered, once for all tests
	const listeners: ((event: any) => void)[] = [];
	before(function () {
		app.map = Object.assign({}, app.map, {
			on: (name: string, listener: (event: any) => void) => {
				if (name === 'commandvalues') listeners.push(listener);
			},
		});
	});

	beforeEach(function () {
		installFakeClock();
		savedNow = Date.now;
		Date.now = () => clockNow;
		sent = [];
		savedSend = app.socket.sendMessage;
		app.socket.sendMessage = (message: string) => sent.push(message);
		savedPrefs = window.prefs;
		limit = 1000;
		(window as any).prefs = { getNumber: () => limit };
	});

	afterEach(function () {
		app.socket.sendMessage = savedSend;
		Date.now = savedNow;
		(window as any).prefs = savedPrefs;
		restoreClock();
	});

	function generationOf(message: string): number {
		return Number(/Generation=(\d+)/.exec(message)?.[1]);
	}

	function answer(generation: number): void {
		for (const listener of listeners)
			listener({
				commandName: '.uno:InteractionGhost',
				commandValues: {
					generation: generation,
					interaction: true,
					objects: [{ id: 5, primitives: [] }],
					outlines: [{ id: 5, outline: [{ points: [{ x: 0, y: 0 }] }] }],
				},
			});
	}

	function changesSent(): string[] {
		return sent.filter((message) => message.startsWith('move '));
	}

	it('asks at most every 50 ms, and for the newest place only', function () {
		const drag = CloneInteraction.begin([5], () => {});
		const generation = generationOf(sent[0]);
		drag.change('move 1');
		drag.change('move 2');
		drag.change('move 3');
		nodeassert.deepStrictEqual(changesSent(), ['move 1']);

		// the answer comes quickly, the next place waits for the gap
		advanceClock(10);
		answer(generation);
		nodeassert.deepStrictEqual(changesSent(), ['move 1']);
		advanceClock(40);
		nodeassert.deepStrictEqual(changesSent(), ['move 1', 'move 3']);
		drag.cancel();
	});

	it('does not ask again for the place asked last', function () {
		const drag = CloneInteraction.begin([5], () => {});
		const generation = generationOf(sent[0]);
		drag.change('move 1');
		advanceClock(60);
		answer(generation);
		drag.change('move 1');
		advanceClock(60);
		nodeassert.deepStrictEqual(changesSent(), ['move 1']);
		drag.cancel();
	});

	it('draws the copies the engine answered', function () {
		const drag = CloneInteraction.begin([5], () => {});
		drag.change('move 1');
		answer(generationOf(sent[0]));
		nodeassert.deepStrictEqual(drag.ids(), [5]);
		nodeassert.strictEqual(drag.outline()?.length, 1);
		drag.cancel();
		nodeassert.strictEqual(CloneInteraction.drawn(), null);
	});

	it('goes without copies once an answer takes longer than the setting', function () {
		limit = 1000;
		const drag = CloneInteraction.begin([5], () => {});
		const generation = generationOf(sent[0]);
		drag.change('move 1');
		advanceClock(1500);
		answer(generation);
		nodeassert.deepStrictEqual(drag.ids(), []);

		// the rest of this drag asks nothing more
		drag.change('move 2');
		advanceClock(100);
		nodeassert.deepStrictEqual(changesSent(), ['move 1']);
		drag.cancel();
	});

	it('asks for the pictures of 3D scenes at their size, with less quality on a slower line', function () {
		const asked = (): { pixelsPerTwip: number; quality: number } => {
			const message =
				sent.filter((one) => one.includes('InteractionGhost')).pop() ?? '';
			return {
				pixelsPerTwip: Number(/PixelsPerTwip=([0-9.e-]+)/.exec(message)?.[1]),
				quality: Number(/Quality=([0-9.e-]+)/.exec(message)?.[1]),
			};
		};
		ConnectionSpeed.forget();
		try {
			// nothing measured yet: the line counts as fast
			const first = CloneInteraction.begin([5], () => {});
			first.change('move 1');
			nodeassert.strictEqual(asked().pixelsPerTwip, app.twipsToPixels);
			nodeassert.strictEqual(asked().quality, 0.95);
			first.cancel();

			// a line taking half of a frame leaves the other half to the engine
			ConnectionSpeed.changeSent(1, 0);
			ConnectionSpeed.changesAnswered(1, 75);
			const second = CloneInteraction.begin([5], () => {});
			second.change('move 1');
			nodeassert.strictEqual(asked().pixelsPerTwip, app.twipsToPixels);
			nodeassert.strictEqual(asked().quality, 0.5);
			second.cancel();

			// a line slower than a frame still gets the least quality
			ConnectionSpeed.forget();
			ConnectionSpeed.changeSent(2, 0);
			ConnectionSpeed.changesAnswered(2, 400);
			const third = CloneInteraction.begin([5], () => {});
			third.change('move 1');
			nodeassert.strictEqual(asked().quality, 0.1);
			third.cancel();
		} finally {
			ConnectionSpeed.forget();
		}
	});

	it('runs no drag on copies with the setting at 0', function () {
		limit = 0;
		nodeassert.strictEqual(CloneInteraction.enabled(), false);
	});

	it('takes no answer of an earlier drag', function () {
		const first = CloneInteraction.begin([5], () => {});
		const earlier = generationOf(sent[0]);
		first.cancel();
		const drag = CloneInteraction.begin([5], () => {});
		drag.change('move 1');
		answer(earlier);
		nodeassert.deepStrictEqual(drag.ids(), []);
		drag.cancel();
	});

	it('holds the pictures of the copies it draws only, and none once it is gone', function () {
		// what the drag holds pictures for, as the list of the copies' ids, null once released
		let held: number[] | null = null;
		const savedOnly = RenderManager.useOnlyResourcesOf;
		const savedRelease = RenderManager.releaseResourcesOf;
		RenderManager.useOnlyResourcesOf = (_owner, objects) => {
			held = objects.map((object: cool.SlideObject) => object.id as number);
		};
		RenderManager.releaseResourcesOf = () => {
			held = null;
		};
		try {
			const drag = CloneInteraction.begin([5], () => {});
			const generation = generationOf(sent[0]);
			drag.change('move 1');
			answer(generation);
			nodeassert.deepStrictEqual(held, [5]);

			// the next answer takes the place of the first, its pictures do not add up
			advanceClock(60);
			drag.change('move 2');
			answer(generation);
			nodeassert.deepStrictEqual(held, [5]);

			drag.cancel();
			nodeassert.strictEqual(held, null);
		} finally {
			RenderManager.useOnlyResourcesOf = savedOnly;
			RenderManager.releaseResourcesOf = savedRelease;
		}
	});

	it('ends with a message of its own', function () {
		const drag = CloneInteraction.begin([5], () => {});
		drag.end();
		nodeassert.ok(
			sent[sent.length - 1].startsWith(
				'commandvalues command=.uno:EndInteraction?Generation=',
			),
		);
	});
	describe('3D changes', function () {
		let savedPerformanceNow: () => number;
		let savedSections: any;
		beforeEach(function () {
			savedPerformanceNow = performance.now;
			performance.now = () => clockNow;
			savedSections = app.sectionContainer;
			app.sectionContainer = { requestReDraw: () => {} } as any;
			ConnectionSpeed.forget();
		});
		afterEach(function () {
			performance.now = savedPerformanceNow;
			app.sectionContainer = savedSections;
			ConnectionSpeed.forget();
		});

		// a scene with one 3D object in it
		const data = {
			partId: 0,
			version: 1,
			objects: new Map<number, any>([
				[7, { id: 7, scene3D: true }],
				[8, { id: 8, parent: 7 }],
			]),
		} as any;
		const turned = (): Map<number, cool.Matrix3D> =>
			new Map([[8, cool.Matrix3D.IDENTITY.turned(0.3, 0.5, 0.2)]]);

		it('starts a turn in 3D on copies however slowly the changes before were answered', function () {
			// the engine took two seconds for a change the user made before
			ConnectionSpeed.changeSent(1, 0);
			ConnectionSpeed.changesAnswered(1, 2000);
			const drag = Turn3DInteraction.followIn3D(
				null,
				data,
				7,
				turned(),
				() => {},
			);
			nodeassert.notStrictEqual(drag, null);
			nodeassert.ok(sent.some((one) => one.includes('BeginInteraction?Ids=7')));
			drag?.cancel();
		});

		it('turns a copy in the engine while a key is held, and the objects once it is let go', function () {
			const lines = [
				{
					points: [
						{ x: 0, y: 0 },
						{ x: 10, y: 10 },
					],
				},
			] as any;
			const kinds = (): string[] =>
				sent.map((message) =>
					message.startsWith('setobjecttransform') ? 'change' : (
						(/command=\.uno:(\w+)/.exec(message)?.[1] ?? message)
					),
				);
			// a time of 0 stands for no change on its way
			advanceClock(1000);
			Turn3DInteraction.asAKeyStep(() =>
				Turn3DInteraction.send(data, 7, turned(), lines),
			);
			// the change goes to the copy of the scene, which the engine draws at once
			nodeassert.deepStrictEqual(kinds(), [
				'BeginInteraction',
				'change',
				'InteractionGhost',
			]);
			nodeassert.ok(sent[0].includes('Ids=7'));

			// the key is let go: the copy ends, and the objects take the change
			sent.length = 0;
			document.dispatchEvent(new Event('keyup'));
			nodeassert.deepStrictEqual(kinds(), ['EndInteraction', 'change']);
			// the copy asked for is still to come, and stands in until the objects are drawn
			nodeassert.notStrictEqual(CloneInteraction.drawn(), null);
			CloneInteraction.drawn()?.cancel();
		});
	});
});
