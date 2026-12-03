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

describe('MouseControl: a click shown here', function () {
	let savedToDocumentPoint: (point: cool.SimplePoint) => cool.SimplePoint;
	let savedMap: any;
	let savedSequence: number;
	let sent: string[];

	useMouseMessageCodes();

	beforeEach(function () {
		savedToDocumentPoint = (MouseControl as any).toDocumentPoint;
		savedMap = app.map;
		sent = [];
		// Messages are numbered from 10, with no ticket waiting.
		savedSequence = app.file.inputSequence;
		app.file.inputSequence = 10;
		cool.InputSequence.forget();
		app.map = {
			_docLayer: {
				_postMouseEvent: (
					type: string,
					_x: number,
					_y: number,
					_count: number,
					_buttons: number,
					_modifier: number,
					tickets: cool.InputTicket[],
				) => sent.push(cool.InputSequence.stamp('mouse type=' + type, tickets)),
			},
		} as any;
	});
	afterEach(function () {
		(MouseControl as any).toDocumentPoint = savedToDocumentPoint;
		app.map = savedMap;
		app.file.inputSequence = savedSequence;
		cool.InputSequence.forget();
	});

	function clickAt(documentPoint: cool.SimplePoint): void {
		(MouseControl as any).toDocumentPoint = () => documentPoint;
		const control = Object.create(MouseControl.prototype);
		const clickInfo = {
			sendingPosition: new cool.SimplePoint(0, 0),
			buttons: app.LOButtons.left,
			modifier: 0,
		};
		control.sendClick(clickInfo, 1, true);
	}

	// The tickets that hold the number of a message, which must be the one stamped last.
	function ticketsOf(message: string): cool.InputTicket[] {
		return cool.InputSequence.unstamp(message)?.tickets ?? [];
	}

	it('marks the press and the release as shown here', function () {
		clickAt(new cool.SimplePoint(100, 200));
		nodeassert.strictEqual(sent.length, 2);
		nodeassert.strictEqual(ticketsOf(sent[1]).length, 1);
	});

	it('leaves the next message unmarked when the click has no page under it', function () {
		clickAt(new cool.SimplePoint(NaN, NaN));
		nodeassert.strictEqual(sent.length, 0);
		const next = cool.InputSequence.stamp('key type=input char=97 key=0');
		nodeassert.deepStrictEqual(ticketsOf(next), []);
	});
});
