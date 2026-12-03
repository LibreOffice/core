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

/*
 * Keeps the spelling marks of the engine under their words while predicted edits move the text.
 */

namespace cool {
	// A spelling mark and the characters it is under: the paragraph, and the start and the end
	// in the units of the paragraph text. below is how far the mark lies under the baseline.
	interface MarkedSpan {
		primitive: WrongSpellPrimitive;
		paragraph: number;
		start: number;
		end: number;
		below: number;
	}

	// A character boundary in a run: the run, and the offset in units of the paragraph text.
	interface RunBoundary {
		run: TextRun;
		offset: number;
	}

	// True when the character joins a word. White space, punctuation and symbols of any script
	// end a word, and an underscore joins one.
	function inWord(character: string | undefined): boolean {
		return (
			character !== undefined &&
			(character === '_' || !/[\s\p{P}\p{S}]/u.test(character))
		);
	}

	/// The spelling marks of some paragraphs of an object, by the characters they are under.
	export class SpellingMarks {
		private constructor(
			private readonly first: number,
			private readonly texts: string[],
			private readonly spans: MarkedSpan[],
			private readonly containers: Primitive[][],
		) {}

		/// The marks under the text of the paragraphs from first to last, in the runs of an
		/// object.
		static of(
			runs: TextRun[],
			first: number,
			last: number,
			measurer: TextMeasurer,
		): SpellingMarks {
			const texts: string[] = [];
			const spans: MarkedSpan[] = [];
			const containers: Primitive[][] = [];
			for (let paragraph = first; paragraph <= last; paragraph++) {
				const own = runs.filter((run) => run.paragraph === paragraph);
				texts.push(sharedParagraphText(own) ?? '');
				for (const run of own) {
					if (containers.includes(run.container)) continue;
					containers.push(run.container);
					for (const primitive of run.container)
						if (primitive.type === WrongSpellPrimitive.type) {
							const span = SpellingMarks.locate(
								primitive as WrongSpellPrimitive,
								run.container,
								own,
								measurer,
							);
							if (span) spans.push(span);
						}
				}
			}
			return new SpellingMarks(first, texts, spans, containers);
		}

		// The characters under the mark, from the runs of its line.
		private static locate(
			primitive: WrongSpellPrimitive,
			container: Primitive[],
			runs: TextRun[],
			measurer: TextMeasurer,
		): MarkedSpan | null {
			const line = runs.filter((run) => run.container === container);
			const start = SpellingMarks.offsetAt(
				line,
				primitive.startX ?? 0,
				measurer,
			);
			const end = SpellingMarks.offsetAt(line, primitive.endX ?? 0, measurer);
			if (!start || !end || end.offset <= start.offset) return null;
			return {
				primitive,
				paragraph: start.run.paragraph ?? 0,
				start: start.offset,
				end: end.offset,
				below: (primitive.startY ?? 0) - start.run.localBaseline,
			};
		}

		// The character boundary nearest to x, in the runs of a line, with its run.
		private static offsetAt(
			line: TextRun[],
			x: number,
			measurer: TextMeasurer,
		): RunBoundary | null {
			let best: RunBoundary | null = null;
			let bestDistance = Infinity;
			for (const run of line) {
				const positions = run.characterPositions(measurer);
				for (let index = 0; index < positions.length; index++) {
					const distance = Math.abs(run.localX + positions[index] - x);
					if (distance < bestDistance) {
						bestDistance = distance;
						best = { run, offset: run.start + index };
					}
				}
			}
			return best;
		}

		/// Puts the marks under their characters again after an edit, in the runs of the
		/// object after it. The paragraphs from the first one on now number count. A mark
		/// whose word the edit changed or made longer is dropped, as the engine checks that
		/// word again.
		follow(runs: TextRun[], count: number, measurer: TextMeasurer): void {
			for (const container of this.containers)
				for (let index = container.length - 1; index >= 0; index--)
					if (container[index].type === WrongSpellPrimitive.type)
						container.splice(index, 1);

			const texts: string[] = [];
			for (
				let paragraph = this.first;
				paragraph < this.first + count;
				paragraph++
			)
				texts.push(
					sharedParagraphText(
						runs.filter((run) => run.paragraph === paragraph),
					) ?? '',
				);

			// The paragraphs are read as one text with a line break between them. The
			// edit lies between the start and the end that the two texts share.
			const before = this.texts.join('\n');
			const after = texts.join('\n');
			let head = 0;
			while (
				head < before.length &&
				head < after.length &&
				before[head] === after[head]
			)
				head++;
			let tail = 0;
			while (
				tail < before.length - head &&
				tail < after.length - head &&
				before[before.length - 1 - tail] === after[after.length - 1 - tail]
			)
				tail++;
			const changedEnd = before.length - tail;
			const growth = after.length - before.length;

			const startOf = (texts: string[], paragraph: number): number => {
				let start = 0;
				for (let index = 0; index < paragraph - this.first; index++)
					start += texts[index].length + 1;
				return start;
			};
			for (const span of this.spans) {
				const start = startOf(this.texts, span.paragraph) + span.start;
				const end = startOf(this.texts, span.paragraph) + span.end;
				const touched =
					(start < changedEnd && end > head) ||
					(end === head && inWord(after[head])) ||
					(start === changedEnd && inWord(after[changedEnd + growth - 1]));
				if (touched) continue;
				const shift = start >= changedEnd ? growth : 0;
				this.place(span, runs, texts, start + shift, end + shift, measurer);
			}
		}

		// Puts the mark under the characters from start to end of the joined texts, when
		// they lie on one line.
		private place(
			span: MarkedSpan,
			runs: TextRun[],
			texts: string[],
			start: number,
			end: number,
			measurer: TextMeasurer,
		): void {
			let paragraph = this.first;
			let offset = start;
			while (paragraph - this.first < texts.length - 1) {
				const length = texts[paragraph - this.first].length;
				if (offset <= length) break;
				offset -= length + 1;
				paragraph++;
			}
			const length = end - start;
			const own = runs.filter((run) => run.paragraph === paragraph);
			const first = own.find((run) => run.start <= offset && offset < run.end);
			const last = own.find(
				(run) => run.start < offset + length && offset + length <= run.end,
			);
			if (!first || !last || first.localBaseline !== last.localBaseline) return;

			const primitive = span.primitive;
			const y = first.localBaseline + span.below;
			primitive.startX =
				first.localX + first.characterPositions(measurer)[offset - first.start];
			primitive.endX =
				last.localX +
				last.characterPositions(measurer)[offset + length - last.start];
			primitive.startY = y;
			primitive.endY = y;
			first.container.push(primitive);
		}
	}
}
