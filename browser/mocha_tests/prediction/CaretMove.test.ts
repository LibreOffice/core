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

describe('text prediction caret steps', function () {
	const {
		measure,
		findCaretPosition,
		makeTwoParaSlide,
		makeFieldSlide,
		makeSharedWrapSlide,
	} = predictionTest;

	// The caret one step from the logical caret in the first object, or null.
	function step(
		data: cool.VectorPrimitivesData,
		logical: cool.LogicalCaret,
		direction: cool.CaretStep,
	): cool.LogicalCaret | null {
		const position = findCaretPosition(data, 0, 0, 0, measure, logical, 1);
		nodeassert.ok(position, 'the caret is in a run');
		return cool.stepByCharacter(position, logical, direction);
	}

	// A run of the paragraph at (x, y) that shows textLength characters of the buffer from
	// textPosition.
	function textPortion(
		paragraph: number,
		text: string,
		x: number,
		y: number,
		textPosition = 0,
		textLength = text.length,
	): any {
		return {
			type: 'textSimplePortion',
			text,
			textPosition,
			textLength,
			matrix: [1, 0, 0, 1, x, y],
			fontSize: 360,
			familyname: 'Arial',
			paragraph,
		};
	}

	// One box with a run per entry: its text, its baseline below the box top and its paragraph.
	function paragraphsAt(
		lines: Array<[string, number, number]>,
	): cool.VectorPrimitivesData {
		return predictionTest.boxPart(
			lines.map(([text, translateY, paragraph]) =>
				textPortion(paragraph, text, 0, translateY),
			),
		);
	}

	// A single line paragraph in one run.
	function oneLine(text: string): cool.VectorPrimitivesData {
		return makeSharedWrapSlide(text, [
			{ start: 0, length: text.length, translateY: 0 },
		]);
	}

	it('moves the caret one character right and left inside a paragraph', function () {
		const data = makeTwoParaSlide();
		nodeassert.deepStrictEqual(step(data, { paragraph: 0, index: 2 }, 1), {
			paragraph: 0,
			index: 3,
		});
		nodeassert.deepStrictEqual(step(data, { paragraph: 1, index: 2 }, -1), {
			paragraph: 1,
			index: 1,
		});
	});

	it('steps from the edge of a paragraph into the next or the previous one', function () {
		const data = makeTwoParaSlide();
		nodeassert.deepStrictEqual(step(data, { paragraph: 0, index: 5 }, 1), {
			paragraph: 1,
			index: 0,
		});
		nodeassert.deepStrictEqual(step(data, { paragraph: 1, index: 0 }, -1), {
			paragraph: 0,
			index: 5,
		});
	});

	it('leaves a step out of the text to the server', function () {
		const data = makeTwoParaSlide();
		nodeassert.strictEqual(step(data, { paragraph: 0, index: 0 }, -1), null);
		nodeassert.strictEqual(step(data, { paragraph: 1, index: 5 }, 1), null);
	});

	it('leaves a step into a paragraph without text to the server', function () {
		const data = paragraphsAt([
			['Hello', 0, 0],
			['World', 800, 2],
		]);
		nodeassert.strictEqual(step(data, { paragraph: 0, index: 5 }, 1), null);
	});

	it('steps from the end of a wrapped line to the start of the next one', function () {
		// "Hello " on the first line, "world" on the second.
		const data = makeSharedWrapSlide('Hello world', [
			{ start: 0, length: 6, translateY: 0 },
			{ start: 6, length: 5, translateY: 400 },
		]);
		const next = step(data, { paragraph: 0, index: 5 }, 1);
		nodeassert.deepStrictEqual(next, { paragraph: 0, index: 6 });

		const position = findCaretPosition(data, 0, 0, 0, measure, next!, 1);
		const geometry = position!.geometry();
		const firstLine = findCaretPosition(
			data,
			0,
			0,
			0,
			measure,
			{ paragraph: 0, index: 0 },
			1,
		)!.geometry();
		nodeassert.strictEqual(geometry.x, firstLine.x);
		nodeassert.strictEqual(geometry.top, firstLine.top + 400);
	});

	it('steps over a field as one character', function () {
		// "Visit " ends at 6, the field is offset 6, and " today" starts at 7.
		const data = makeFieldSlide();
		nodeassert.deepStrictEqual(step(data, { paragraph: 0, index: 6 }, 1), {
			paragraph: 0,
			index: 7,
		});
		nodeassert.deepStrictEqual(step(data, { paragraph: 0, index: 7 }, -1), {
			paragraph: 0,
			index: 6,
		});
	});

	it('steps over a letter and its combining accent together', function () {
		const data = oneLine('e\u0301x');
		nodeassert.deepStrictEqual(step(data, { paragraph: 0, index: 0 }, 1), {
			paragraph: 0,
			index: 2,
		});
		nodeassert.deepStrictEqual(step(data, { paragraph: 0, index: 2 }, -1), {
			paragraph: 0,
			index: 0,
		});
	});

	it('steps over a character outside the basic plane as one character', function () {
		const data = oneLine('\ud83d\ude00a');
		nodeassert.deepStrictEqual(step(data, { paragraph: 0, index: 0 }, 1), {
			paragraph: 0,
			index: 2,
		});
	});

	it('leaves text written right to left to the server', function () {
		const data = oneLine('ab \u05d0\u05d1');
		nodeassert.strictEqual(step(data, { paragraph: 0, index: 1 }, 1), null);
	});

	// The measured text of the first object.
	function textOf(data: cool.VectorPrimitivesData): cool.ObjectText {
		const text = cool.ObjectText.collectFrom(predictionTest.treeOf(data), 1);
		nodeassert.ok(text, 'the object has text');
		return text;
	}

	// The caret where a click at (x, y) lands in the first object.
	function click(
		data: cool.VectorPrimitivesData,
		x: number,
		y: number,
	): cool.LogicalCaret | null {
		return textOf(data).caretAtPoint(x, y);
	}

	it('puts the caret at the character boundary closest to a click', function () {
		// "Hello" spans 1000..1500 on the first line, "World" the same on the second.
		const data = makeTwoParaSlide();
		nodeassert.deepStrictEqual(click(data, 1220, 1950), {
			paragraph: 0,
			index: 2,
		});
		nodeassert.deepStrictEqual(click(data, 1480, 2400), {
			paragraph: 1,
			index: 5,
		});
	});

	it('keeps the caret on a wrapped line when the click is past its end', function () {
		// "Hello " ends the first line at 1600, and "world" starts the second.
		const data = makeSharedWrapSlide('Hello world', [
			{ start: 0, length: 6, translateY: 0 },
			{ start: 6, length: 5, translateY: 400 },
		]);
		nodeassert.deepStrictEqual(click(data, 1700, 1950), {
			paragraph: 0,
			index: 5,
		});
	});

	it('puts the caret at the end of a run that a raised run follows on the same line', function () {
		// "x" ends at 1100, and the raised "2" follows it on the same line.
		const data = makeSharedWrapSlide('x2 y', [
			{ start: 0, length: 1, translateY: 0 },
			{ start: 1, length: 1, translateX: 100, translateY: -120 },
			{ start: 2, length: 2, translateX: 200, translateY: 0 },
		]);
		nodeassert.deepStrictEqual(click(data, 1090, 1950), {
			paragraph: 0,
			index: 1,
		});
	});

	it('leaves a click away from the text to the server', function () {
		const data = makeTwoParaSlide();
		nodeassert.strictEqual(click(data, 5000, 1950), null);
		nodeassert.strictEqual(click(data, 1200, 6000), null);
	});

	// The caret at the start or the end of the line of the logical caret, or null.
	function lineEdge(
		data: cool.VectorPrimitivesData,
		logical: cool.LogicalCaret,
		direction: cool.CaretStep,
	): cool.LogicalCaret | null {
		const position = findCaretPosition(data, 0, 0, 0, measure, logical, 1);
		nodeassert.ok(position, 'the caret is in a run');
		return cool.stepToLineEdge(position, logical, direction);
	}

	it('moves the caret to the start and the end of its line', function () {
		const data = makeTwoParaSlide();
		const start = lineEdge(data, { paragraph: 1, index: 2 }, -1);
		nodeassert.deepStrictEqual(start, { paragraph: 1, index: 0 });
		const end = lineEdge(data, { paragraph: 0, index: 2 }, 1);
		nodeassert.deepStrictEqual(end, { paragraph: 0, index: 5 });
	});

	it('moves the caret to the ends of one line of a wrapped paragraph', function () {
		const data = makeSharedWrapSlide('Hello world', [
			{ start: 0, length: 6, translateY: 0 },
			{ start: 6, length: 5, translateY: 400 },
		]);
		// The engine puts the caret before the space that the first line breaks at.
		nodeassert.deepStrictEqual(lineEdge(data, { paragraph: 0, index: 2 }, 1), {
			paragraph: 0,
			index: 5,
		});
		nodeassert.deepStrictEqual(lineEdge(data, { paragraph: 0, index: 8 }, -1), {
			paragraph: 0,
			index: 6,
		});
		nodeassert.deepStrictEqual(lineEdge(data, { paragraph: 0, index: 8 }, 1), {
			paragraph: 0,
			index: 11,
		});
	});

	it('leaves End on a line that breaks inside a word to the server', function () {
		const data = makeSharedWrapSlide('Helloworld', [
			{ start: 0, length: 5, translateY: 0 },
			{ start: 5, length: 5, translateY: 400 },
		]);
		nodeassert.strictEqual(lineEdge(data, { paragraph: 0, index: 2 }, 1), null);
	});

	// The caret one line from the logical caret in the first object, closest to x, or null.
	function lineStep(
		data: cool.VectorPrimitivesData,
		logical: cool.LogicalCaret,
		x: number,
		direction: cool.CaretStep,
	): cool.LogicalCaret | null {
		const position = findCaretPosition(data, 0, 0, 0, measure, logical, 1);
		nodeassert.ok(position, 'the caret is in a run');
		return (
			cool.ObjectText.collectFrom(
				predictionTest.treeOf(data),
				1,
			)?.caretOnNextLine(position.run, x, direction) ?? null
		);
	}

	it('moves the caret to the closest place on the line below and above', function () {
		const data = makeTwoParaSlide();
		nodeassert.deepStrictEqual(
			lineStep(data, { paragraph: 0, index: 2 }, 1200, 1),
			{
				paragraph: 1,
				index: 2,
			},
		);
		nodeassert.deepStrictEqual(
			lineStep(data, { paragraph: 1, index: 4 }, 1400, -1),
			{
				paragraph: 0,
				index: 4,
			},
		);
	});

	it('moves the caret between the lines of a wrapped paragraph', function () {
		const data = makeSharedWrapSlide('Hello world', [
			{ start: 0, length: 6, translateY: 0 },
			{ start: 6, length: 5, translateY: 400 },
		]);
		nodeassert.deepStrictEqual(
			lineStep(data, { paragraph: 0, index: 2 }, 1200, 1),
			{
				paragraph: 0,
				index: 8,
			},
		);
		// From the end of "world", the closest place on the first line is before the break
		// space.
		nodeassert.deepStrictEqual(
			lineStep(data, { paragraph: 0, index: 11 }, 1900, -1),
			{ paragraph: 0, index: 5 },
		);
	});

	it('moves the caret to the line below when that line has a raised run', function () {
		// "wor" spans 1000..1300 on the second line, and the raised "ld" follows it.
		const data = makeSharedWrapSlide('Hello world', [
			{ start: 0, length: 6, translateY: 0 },
			{ start: 6, length: 3, translateY: 400 },
			{ start: 9, length: 2, translateX: 300, translateY: 280 },
		]);
		nodeassert.deepStrictEqual(
			lineStep(data, { paragraph: 0, index: 2 }, 1200, 1),
			{ paragraph: 0, index: 8 },
		);
	});

	it('leaves a move off the first or the last line to the server', function () {
		const data = makeTwoParaSlide();
		nodeassert.strictEqual(
			lineStep(data, { paragraph: 0, index: 2 }, 1200, -1),
			null,
		);
		nodeassert.strictEqual(
			lineStep(data, { paragraph: 1, index: 2 }, 1200, 1),
			null,
		);
	});

	it('leaves a move over a paragraph without text to the server', function () {
		const data = paragraphsAt([
			['Hello', 0, 0],
			['World', 800, 2],
		]);
		nodeassert.strictEqual(
			lineStep(data, { paragraph: 0, index: 2 }, 1200, 1),
			null,
		);
	});

	it('covers the selected text of each line with its own rectangle', function () {
		// "Hello " on the first line, "world" on the second, 400 twips apart.
		const data = makeSharedWrapSlide('Hello world', [
			{ start: 0, length: 6, translateY: 0 },
			{ start: 6, length: 5, translateY: 400 },
		]);
		const rectangles = textOf(data).selectionRectangles(
			{ paragraph: 0, index: 8 },
			{ paragraph: 0, index: 2 },
		);
		nodeassert.deepStrictEqual(
			rectangles.map((rectangle) => [rectangle.x, rectangle.width]),
			[
				[1200, 400],
				[1000, 200],
			],
		);
		nodeassert.strictEqual(rectangles[1].y - rectangles[0].y, 400);
	});

	it('takes a drag below the text to its last line', function () {
		const data = makeTwoParaSlide();
		nodeassert.deepStrictEqual(textOf(data).caretNearPoint(1220, 6000), {
			paragraph: 1,
			index: 2,
		});
	});

	it('takes a drag above the text to its first line when that line has a raised run', function () {
		// "Hel" spans 1000..1300 on the first line, and the raised "lo " follows it.
		const data = makeSharedWrapSlide('Hello world', [
			{ start: 0, length: 3, translateY: 0 },
			{ start: 3, length: 3, translateX: 300, translateY: -120 },
			{ start: 6, length: 5, translateY: 400 },
		]);
		nodeassert.deepStrictEqual(textOf(data).caretNearPoint(1220, -5000), {
			paragraph: 0,
			index: 2,
		});
	});

	// The index one word from the index in a one-line paragraph, or null.
	function wordStep(
		data: cool.VectorPrimitivesData,
		logical: cool.LogicalCaret,
		direction: cool.CaretStep,
	): cool.LogicalCaret | null {
		const position = findCaretPosition(data, 0, 0, 0, measure, logical, 1);
		nodeassert.ok(position, 'the caret is in a run');
		return cool.stepByWord(position, logical, direction);
	}

	// The span a double click at the index selects in a one-line paragraph, or null.
	function wordAt(
		data: cool.VectorPrimitivesData,
		index: number,
	): [number, number] | null {
		const logical = { paragraph: 0, index };
		const position = findCaretPosition(data, 0, 0, 0, measure, logical, 1);
		nodeassert.ok(position, 'the caret is in a run');
		const span = cool.wordAt(position, logical);
		return span ? [span.anchor.index, span.caret.index] : null;
	}

	it('selects the word at or after a double click, or the spaces there', function () {
		// "Hello" at 0, "," at 5, a space at 6, "big" at 7 and "world" at 11.
		const data = oneLine('Hello, big world');
		nodeassert.deepStrictEqual(wordAt(data, 1), [0, 5]);
		nodeassert.deepStrictEqual(wordAt(data, 0), [0, 5]);
		nodeassert.deepStrictEqual(wordAt(data, 6), [6, 7]);
		nodeassert.deepStrictEqual(wordAt(data, 11), [11, 16]);
	});

	it('leaves a double click on punctuation, at the end of the text or in a word with a symbol to the server', function () {
		nodeassert.strictEqual(wordAt(oneLine('Hello, big world'), 5), null);
		nodeassert.strictEqual(wordAt(oneLine('Hello, big world'), 16), null);
		nodeassert.strictEqual(wordAt(oneLine("don't stop"), 2), null);
		nodeassert.strictEqual(wordAt(oneLine('e.g. this'), 1), null);
		nodeassert.strictEqual(wordAt(oneLine('\u65e5\u672c\u8a9e'), 1), null);
	});

	it('selects the whole paragraph of a triple click', function () {
		const data = makeTwoParaSlide();
		const logical = { paragraph: 1, index: 2 };
		const position = findCaretPosition(data, 0, 0, 0, measure, logical, 1);
		nodeassert.ok(position, 'the caret is in a run');
		nodeassert.deepStrictEqual(cool.paragraphAt(position, logical), {
			anchor: { paragraph: 1, index: 0 },
			caret: { paragraph: 1, index: 5 },
		});
	});

	it('moves the caret to the start of the next word, with punctuation as a word', function () {
		// "Hello" at 0, "," at 5, "big" at 7 and "world" at 11.
		const data = oneLine('Hello, big world');
		const starts = [0, 5, 7, 11].map(
			(index) => wordStep(data, { paragraph: 0, index }, 1)?.index,
		);
		nodeassert.deepStrictEqual(starts, [5, 7, 11, undefined]);
	});

	it('moves the caret to the start of the word at or before it', function () {
		const data = oneLine('Hello, big world');
		const starts = [16, 13, 11, 8, 6, 1].map(
			(index) => wordStep(data, { paragraph: 0, index }, -1)?.index,
		);
		nodeassert.deepStrictEqual(starts, [11, 11, 7, 7, 5, 0]);
	});

	it('moves by word from the last word into the next paragraph and back to the end of the previous one', function () {
		const data = makeTwoParaSlide();
		nodeassert.deepStrictEqual(wordStep(data, { paragraph: 0, index: 2 }, 1), {
			paragraph: 1,
			index: 0,
		});
		nodeassert.deepStrictEqual(wordStep(data, { paragraph: 1, index: 0 }, -1), {
			paragraph: 0,
			index: 5,
		});
		nodeassert.strictEqual(
			wordStep(data, { paragraph: 0, index: 0 }, -1),
			null,
		);
	});

	// A run of the paragraph that shows textLength characters of the buffer from textPosition.
	function runIn(
		paragraph: number,
		text: string,
		textPosition = 0,
		textLength = text.length,
	): any {
		return textPortion(
			paragraph,
			text,
			textPosition * 100,
			paragraph * 400,
			textPosition,
			textLength,
		);
	}

	it('puts the caret of typing on an object at the end of its last paragraph', function () {
		const data = predictionTest.paragraphsPart([
			[runIn(0, 'Hello')],
			[runIn(1, 'Hi')],
		]);
		nodeassert.deepStrictEqual(textOf(data).caretAtEnd(), {
			paragraph: 1,
			index: 2,
		});
	});

	it('puts the caret at the start of the first paragraph', function () {
		const data = predictionTest.paragraphsPart([
			[runIn(0, 'Hello')],
			[runIn(1, 'Hi')],
		]);
		nodeassert.deepStrictEqual(textOf(data).caretAtStart(), {
			paragraph: 0,
			index: 0,
		});
	});

	it('gives no caret at the start of a first paragraph that shows no text', function () {
		const data = predictionTest.paragraphsPart([[], [runIn(1, 'Hi')]]);
		nodeassert.strictEqual(textOf(data).caretAtStart(), null);
	});

	it('gives no caret at the end of a last paragraph that shows no text', function () {
		const data = predictionTest.paragraphsPart([[runIn(0, 'Hello')], []]);
		nodeassert.strictEqual(textOf(data).caretAtEnd(), null);
	});

	// The field run carries its display text, which is not the text of the paragraph.
	it('gives no caret at the end of a last paragraph that holds a field', function () {
		const buffer = 'Visit \u0001';
		const data = predictionTest.paragraphsPart([
			[runIn(0, buffer, 0, 6), runIn(0, 'example.com')],
		]);
		nodeassert.strictEqual(textOf(data).caretAtEnd(), null);
	});

	// The end of a text written right to left is at the left of its last line.
	it('gives no caret at the end of a last paragraph written right to left', function () {
		const data = predictionTest.paragraphsPart([
			[runIn(0, '\u05e9\u05dc\u05d5\u05dd')],
		]);
		nodeassert.strictEqual(textOf(data).caretAtEnd(), null);
	});
});
