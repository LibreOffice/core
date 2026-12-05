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

/// The caret of the engine in the typing sample. Loads the sample, puts the caret into a line of it
/// and reads the caret that the engine reports. While it is open, the app holds stand-ins for the
/// map and the socket.
class EngineCaret {
	/// The UNO key codes of the keys that move the caret.
	static readonly KEY_DOWN = 1024;
	static readonly KEY_RIGHT = 1027;
	static readonly KEY_HOME = 1028;
	static readonly KEY_END = 1029;
	/// The modifier that a key code carries for Shift.
	static readonly SHIFT = 4096;

	/// How far a predicted line or caret may lie from the engine's, in twips. The engine rounds
	/// its layout to whole units.
	static readonly TOLERANCE = 20;

	/// The connection to the engine, the part that holds the sample and the id of this view.
	readonly client: any;
	readonly partId: string;
	readonly viewId: number;
	private _saved: any;

	private constructor(
		client: any,
		partId: string,
		viewId: number,
		ownsTheView: boolean,
	) {
		this.client = client;
		this.partId = partId;
		this.viewId = viewId;

		const anyApp = app as any;
		this._saved = {
			map: anyApp.map,
			impress: anyApp.impress,
			cursor: app.file.textCursor,
			selections: (window as any).TextSelections,
			sendMessage: anyApp.socket.sendMessage,
			timerRegistry: anyApp.timerRegistry,
		};
		const documentLayer: any = { _selectedPart: 0, _onUpdateCursor() {} };
		if (ownsTheView) {
			documentLayer._viewId = viewId;
			documentLayer._setCursorVisible = (visible: boolean) => {
				app.file.textCursor.visible = visible;
			};
		}
		anyApp.map = { _docLayer: documentLayer };
		anyApp.impress = {
			...anyApp.impress,
			partList: [{ part: partId, mode: 0 }],
		};
		(window as any).TextSelections = { isActive: () => false };
		// The tests leave out what the client code asks the engine for, such as fonts.
		anyApp.socket.sendMessage = () => {};
		anyApp.timerRegistry = new TimerRegistry();
	}

	/// Loads the typing sample in the engine. With ownsTheView, the stand-in for the document
	/// layer knows the id of this view and shows and hides the caret.
	static async open(ownsTheView: boolean = false): Promise<EngineCaret> {
		// The bundle is in the renderer folder of the build, next to the compiled helpers.
		const { SocketClient } = require('../helper/SocketClient');
		const { BASE_URL, sampleUrl } = require('../helper/Environment');
		const client = await SocketClient.connectAndLoad(
			BASE_URL,
			sampleUrl('impress-vector-typing.fodp'),
		);
		const status = await client.status();
		const partId = String(status.parts[0].part);
		client.setClientPart(partId);
		return new EngineCaret(client, partId, Number(status.viewid), ownsTheView);
	}

	close(): void {
		const anyApp = app as any;
		anyApp.map = this._saved.map;
		anyApp.impress = this._saved.impress;
		anyApp.file.textCursor = this._saved.cursor;
		(window as any).TextSelections = this._saved.selections;
		anyApp.socket.sendMessage = this._saved.sendMessage;
		anyApp.timerRegistry = this._saved.timerRegistry;
		this.client.close();
	}

	/// Shows the manager the sample as the engine has it, with the caret that the engine
	/// reported.
	async show(manager: ImpressVectorManager, caret: any): Promise<void> {
		manager.handleVectorPrimitivesResponse(
			await this.client.vectorPrimitives(this.partId),
		);
		const textCursor: any = {
			visible: true,
			rectangle: EngineCaret.rectangleOf(caret),
			logical: {
				paragraph: Number(caret.paragraph),
				index: Number(caret.index),
			},
		};
		const anchor = {
			paragraph: Number(caret.anchorParagraph),
			index: Number(caret.anchorIndex),
		};
		// Without a selection the engine reports the anchor at the caret, or none.
		if (
			caret.anchorIndex !== undefined &&
			cool.compareCarets(anchor, textCursor.logical) !== 0
		)
			textCursor.anchor = anchor;
		(app.file as any).textCursor = textCursor;
	}

	static near(actual: number, expected: number, what: string): void {
		nodeassert.ok(
			Math.abs(actual - expected) <= EngineCaret.TOLERANCE,
			what + ' is ' + actual + ', the engine has ' + expected,
		);
	}

	/// Checks that the predicted caret is where the engine reported its caret: in the text, and
	/// at the x, the top and, with withHeight, the height of the engine's.
	static checkCaret(predicted: any, engine: any, withHeight = true): void {
		nodeassert.deepStrictEqual(predicted.logical, {
			paragraph: Number(engine.paragraph),
			index: Number(engine.index),
		});
		const rectangle = EngineCaret.rectangleOf(engine);
		EngineCaret.near(predicted.rectangle.x1, rectangle.x1, 'the caret x');
		EngineCaret.near(predicted.rectangle.y1, rectangle.y1, 'the caret top');
		if (withHeight)
			EngineCaret.near(
				predicted.rectangle.height,
				rectangle.height,
				'the caret height',
			);
	}

	/// Checks that each piece of text, a line or a paragraph as what names it, has the text of
	/// the engine's and starts where it does.
	static checkPlaces(
		actual: EngineCaret.Place[],
		expected: EngineCaret.Place[],
		what: string,
	): void {
		nodeassert.deepStrictEqual(
			actual.map((place) => place.text),
			expected.map((place) => place.text),
		);
		expected.forEach((place, index) => {
			EngineCaret.near(
				actual[index].baseline,
				place.baseline,
				'the baseline of ' + what + ' ' + index,
			);
			EngineCaret.near(
				actual[index].left,
				place.left,
				'the left end of ' + what + ' ' + index,
			);
		});
	}

	/// The rectangle of a caret that the engine reported, in twips.
	static rectangleOf(caret: any): cool.SimpleRectangle {
		const [x, y, width, height] = String(caret.rectangle)
			.split(',')
			.map(Number);
		return new cool.SimpleRectangle(x, y, width, height);
	}

	/// The origin of the entry, in twips, and 0, 0 for an entry without one.
	static originOf(data: any, entry: any): cool.PointLike {
		return VectorPartManagerBase.entryOrigin(data, entry) ?? { x: 0, y: 0 };
	}

	/// The line of the sample that holds the text, the last one when several do.
	private static lineHolding(data: any, text: string): EngineCaret.Line {
		let line: EngineCaret.Line | undefined;
		for (const entry of data.objects) {
			const origin = EngineCaret.originOf(data, entry);
			for (const run of cool.TextRun.collect(entry.primitives))
				if (run.visibleText.includes(text))
					line = {
						run,
						origin,
						y: origin.y + run.baseline - (run.lineAscent * run.scaleY) / 2,
						id: entry.id,
					};
		}
		nodeassert.ok(line, 'no line of the sample holds "' + text + '"');
		return line;
	}

	/// Where a press that many characters into the text is, in twips, and the id of its text
	/// box.
	static pressInto(
		data: any,
		text: string,
		intoTheText: number,
	): EngineCaret.Press {
		const line = EngineCaret.lineHolding(data, text);
		// The engine sends the advances of its glyphs, so the press lands on a character
		// boundary.
		const positions = line.run.characterPositions(
			new cool.TextMeasurer(() => 0),
		);
		const boundary = line.run.visibleText.indexOf(text) + intoTheText;
		return {
			x: line.origin.x + line.run.slideX(positions[boundary]),
			y: line.y,
			id: line.id,
		};
	}

	/// The newest caret of this view among the messages from the mark on, or undefined.
	private _newestCaret(mark: number): any {
		const carets = this.client.messages
			.slice(mark)
			.filter((message: any) => message.text.startsWith('invalidatecursor:'));
		if (!carets.length) return undefined;
		const { jsonOf } = require('../helper/SocketClient');
		return jsonOf(carets[carets.length - 1]);
	}

	/// Waits until the engine has sent nothing for a while.
	async quiet(): Promise<void> {
		const client = this.client;
		let seen = client.messages.length;
		for (let round = 0; round < 25; round++) {
			await new Promise((resolve) => setTimeout(resolve, 400));
			if (client.messages.length === seen) break;
			seen = client.messages.length;
		}
	}

	/// The newest caret of this view after the mark, once the engine has sent nothing for a
	/// while.
	async settled(mark: number): Promise<any> {
		await this.quiet();
		const caret = this._newestCaret(mark);
		nodeassert.ok(caret, 'the engine reported no caret');
		return caret;
	}

	/// Puts the caret into the line of the sample that holds the text: at its end, or that many
	/// characters from its start, and then that many lines further down. Returns the caret that
	/// the engine reports.
	async putInto(
		text: string,
		fromTheStart?: number,
		linesDown: number = 0,
	): Promise<any> {
		const client = this.client;
		const line = EngineCaret.lineHolding(
			await client.vectorPrimitives(this.partId),
			text,
		);

		const mark = client.mark();
		client.click(line.origin.x + line.run.x + 50, line.y);
		if (fromTheStart === undefined) client.pressKey(EngineCaret.KEY_END);
		else {
			client.pressKey(EngineCaret.KEY_HOME);
			for (let step = 0; step < fromTheStart; step++)
				client.pressKey(EngineCaret.KEY_RIGHT);
		}
		for (let step = 0; step < linesDown; step++)
			client.pressKey(EngineCaret.KEY_DOWN);
		await this.quiet();
		// The engine reports a caret only when it differs from the one it reported last, so
		// a caret that is back where it was is the last one reported.
		const caret = this._newestCaret(mark) ?? this._newestCaret(0);
		nodeassert.ok(caret, 'the engine reported no caret');
		return caret;
	}
}

namespace EngineCaret {
	/// A piece of text and where it starts: the left end and the baseline of its first line, in
	/// twips.
	export interface Place {
		text: string;
		left: number;
		baseline: number;
	}

	/// Where a press is, in twips, and the id of the text box that it lands in.
	export interface Press {
		x: number;
		y: number;
		id: number;
	}

	/// A line of the sample: its text run, the origin and the id of its entry, and the y of the
	/// middle of the line, in twips.
	export interface Line {
		run: cool.TextRun;
		origin: cool.PointLike;
		y: number;
		id: number;
	}
}

/// A manager of the slides, with a measure for the text that the tests do not type. The text of the
/// engine comes with the advances of its glyphs.
class EngineSampleManager extends ImpressVectorManager {
	protected _textMeasure(): cool.TextRunMeasure {
		return (run, text) => text.length * (run.fontSize ?? 0) * 0.5;
	}
}
