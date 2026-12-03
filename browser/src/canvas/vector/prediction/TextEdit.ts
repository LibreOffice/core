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
 * Edits the cached tree as the user types, so text shows before the server re-renders.
 *
 * Existing glyphs keep the server's advances, and typed text is measured. The line takes the
 * change in width as its alignment places it. A line that crosses its wrap width re-wraps the
 * paragraph. Rotated runs, and text written right to left, are left to the server.
 */

namespace cool {
	/// True for text without line breaks and tabs, which need the server's layout.
	export function canPredictText(text: string): boolean {
		return (
			!!text &&
			text.indexOf('\n') === -1 &&
			text.indexOf('\r') === -1 &&
			text.indexOf('\t') === -1
		);
	}

	/// The width of the typed text and the caret move, both in slide twips.
	export interface PredictedInsertion {
		advance: number;
		caretShift: number;
	}

	/// The code points deleted before and after the caret, and then the text inserted there or,
	/// with paragraphBreak, the paragraph broken there in two.
	export interface PredictedChange {
		text?: string;
		deleteBefore?: number;
		deleteAfter?: number;
		paragraphBreak?: boolean;
	}

	/// A change applied to a tree. The caret shift is in slide twips. caretAfter is the caret
	/// after a change that takes it to another paragraph. partly is true when only the deletion
	/// of a paragraph break applied, and the break itself is left to the engine.
	export interface AppliedChange {
		indexShift: number;
		caretShift: number;
		position: CaretPosition;
		change: PredictedChange;
		caretAfter?: LogicalCaret;
		partly?: boolean;
	}

	/// The UTF-16 units removed, those before the caret, and the caret move in slide twips.
	export interface PredictedDeletion {
		removed: number;
		removedBefore: number;
		caretShift: number;
	}

	/// The drawn caret in slide twips.
	export interface CaretGeometry {
		x: number;
		top: number;
		height: number;
	}

	// Steps count code points from index towards limit and returns where it stops.
	function stepCodePoints(
		text: string,
		index: number,
		count: number,
		limit: number,
	): number {
		const direction = limit < index ? -1 : 1;
		for (; count > 0 && index !== limit; count--) {
			index += direction;
			if (
				index !== limit &&
				isLowSurrogate(text.charCodeAt(index)) &&
				isHighSurrogate(text.charCodeAt(index - 1))
			)
				index += direction;
		}
		return index;
	}

	/// An offset in a run where edits apply. positions[k] is the local x before character k.
	export class CaretPosition {
		constructor(
			readonly run: TextRun,
			readonly offset: number,
			readonly rightward: TextRun[],
			readonly positions: number[],
			// Every run of the run's object.
			readonly objectRuns: TextRun[],
			readonly measurer: TextMeasurer,
			// The id of the run's object, when the tree has ids.
			readonly objectId?: number,
			// True when an edit keeps the paragraph to the lines it has.
			readonly fixedLines: boolean = false,
		) {}

		/// True when the position ends its run, which at a line break also starts the next.
		get atEnd(): boolean {
			return this.offset > 0 && this.offset === this.positions.length - 1;
		}

		/// The caret at this position, in slide twips.
		geometry(): CaretGeometry {
			const run = this.run;
			const x = run.slideX(this.positions[this.offset] ?? 0);
			const lineTop = run.lineTop;
			const bottom = lineTop + (run.caretTop + run.caretHeight) * run.scaleY;
			// The engine cuts its caret at the top of the text, so the caret of a first
			// line that is shorter than its text starts at the top of that line.
			const top = Math.max(lineTop + run.caretTop * run.scaleY, this.textTop());
			return { x, top, height: bottom - top };
		}

		// The slide y of the top of the first line of the object's paragraphs.
		private textTop(): number {
			let top = this.run.lineTop;
			for (const run of this.objectRuns)
				if (run.paragraph !== undefined) top = Math.min(top, run.lineTop);
			return top;
		}

		/// Inserts text and returns its width, or a width of 0 when nothing changed.
		insert(text: string): PredictedInsertion {
			const nothing: PredictedInsertion = { advance: 0, caretShift: 0 };
			if (
				!canPredictText(text) ||
				hasRightToLeft(text) ||
				hasRightToLeft(this.run.text)
			)
				return nothing;
			const paragraph = Paragraph.at(this);

			// Typed text is measured and scaled to the server's measure.
			const scale = this.measurer.serverScale(this.run);
			const advance = this.measurer.width(this.run.primitive, text) * scale;
			// Text without width is left to the server.
			if (!(advance > 0)) return nothing;

			const overflows =
				paragraph !== null && paragraph.lineOverflows(this, advance);
			// Text that takes the paragraph to another line is left to the server, which
			// moves the text after the paragraph down.
			if (
				this.fixedLines &&
				this.addsALine(paragraph, overflows, text, scale, advance)
			)
				return nothing;

			const trailingBefore = this.trailingSpaces();
			this.insertIntoRun(text, scale);

			const slideAdvance = advance * this.run.scaleX;
			if (paragraph && overflows) {
				paragraph.reflow();
				return { advance: slideAdvance, caretShift: slideAdvance };
			}
			// The caret moves with the typed text, less what its line moved left.
			const leftShare = this.alignLine(slideAdvance, trailingBefore);
			return { advance: slideAdvance, caretShift: slideAdvance - leftShare };
		}

		/// Deletes code points before and after the caret. A wrapped paragraph, or one the
		/// deletion leaves the run in, is re-wrapped so words can move up.
		delete(before: number, after: number): PredictedDeletion {
			const nothing: PredictedDeletion = {
				removed: 0,
				removedBefore: 0,
				caretShift: 0,
			};
			if (hasRightToLeft(this.run.text)) return nothing;
			const paragraph = Paragraph.at(this);

			// In a paragraph that can re-wrap, a deletion may leave the run, so a
			// backspace at a line start removes the break space.
			const run = this.run;
			const whole = run.text;
			const lowest = paragraph ? paragraph.firstStart : run.start;
			const highest = paragraph ? paragraph.lastEnd : run.end;

			const caret = run.start + this.offset;
			const from = stepCodePoints(whole, caret, before, lowest);
			const to = stepCodePoints(whole, caret, after, highest);
			if (to <= from) return nothing;

			const scale = this.measurer.serverScale(run);
			const removedWidth = this.widthOf(from, to, scale) * run.scaleX;
			const beforeWidth = this.widthOf(from, caret, scale) * run.scaleX;
			const crossed = from < run.start || to > run.end;

			const trailingBefore = this.trailingSpaces();
			this.deleteRange(from, to);

			let leftShare = 0;
			if (paragraph && (paragraph.lineCount > 1 || crossed)) paragraph.reflow();
			else leftShare = this.alignLine(-removedWidth, trailingBefore);
			// The caret moves back over the text removed before it, less what its line
			// moved left.
			return {
				removed: to - from,
				removedBefore: caret - from,
				caretShift: 0 - beforeWidth - leftShare,
			};
		}

		// True when inserting the text at the caret makes the paragraph wrap to more lines than
		// it has. Without a paragraph that re-wraps, any text past the width of the caret's line
		// does.
		private addsALine(
			paragraph: Paragraph | null,
			overflows: boolean,
			text: string,
			scale: number,
			advance: number,
		): boolean {
			if (!paragraph) {
				const wrapWidth = this.run.primitive.lineWidth;
				return (
					wrapWidth !== undefined && this.lineExtent() + advance > wrapWidth
				);
			}
			return (
				overflows &&
				paragraph.linesWith(
					text,
					this.run.start + this.offset,
					this.run.primitive,
					scale,
				) > paragraph.lineCount
			);
		}

		// The runs of the caret's paragraph on the caret's line, raised or lowered text
		// included.
		lineRuns(): TextRun[] {
			return this.objectRuns.filter(
				(run) =>
					run.paragraph === this.run.paragraph && onSameLine(run, this.run),
			);
		}

		// The extent of the caret's line in local space.
		lineExtent(): number {
			let left = Infinity;
			let right = -Infinity;
			for (const run of this.lineRuns()) {
				left = Math.min(left, run.localX);
				right = Math.max(right, run.localX + run.width(this.measurer));
			}
			return right > left ? right - left : 0;
		}

		// The width of the caret's line without justification, in the server's measure.
		naturalLineWidth(): number {
			let width = 0;
			for (const run of this.lineRuns())
				width +=
					this.measurer.width(run.primitive, run.visibleText) *
					this.measurer.serverScale(run);
			return width;
		}

		// The local width of the paragraph offsets [from, to). Text outside the run is
		// measured and scaled.
		private widthOf(from: number, to: number, scale: number): number {
			if (to <= from) return 0;
			const run = this.run;
			const insideFrom = Math.max(from, run.start) - run.start;
			const insideTo = Math.min(to, run.end) - run.start;
			let width = 0;
			if (insideTo > insideFrom)
				width += this.positions[insideTo] - this.positions[insideFrom];
			let outside = '';
			if (from < run.start)
				outside += run.text.substring(from, Math.min(to, run.start));
			if (to > run.end)
				outside += run.text.substring(Math.max(from, run.end), to);
			if (outside) width += this.measurer.width(run.primitive, outside) * scale;
			return width;
		}

		// The runs of the paragraph that share the caret run's buffer.
		private bufferRuns(): TextRun[] {
			const run = this.run;
			if (run.paragraph == null) return [run];
			return this.objectRuns.filter(
				(other) => other.paragraph === run.paragraph && other.text === run.text,
			);
		}

		// Inserts text into every run of the buffer, with scaled advances for the typed
		// characters. Windows after the caret shift right.
		private insertIntoRun(text: string, scale: number): void {
			const run = this.run;
			const length = run.length;
			const clamped = Math.max(0, Math.min(this.offset, length));
			const at = run.start + clamped;

			const inserted = this.measurer
				.unitAdvances(run.primitive, text)
				.map((advance) => advance * scale);
			run.spliceAdvances(clamped, clamped, inserted);

			for (const other of this.bufferRuns()) {
				const whole = other.text;
				other.text = whole.substring(0, at) + text + whole.substring(at);
				if (other === run) other.length = length + text.length;
				else if (other.start >= at) other.start += text.length;
			}
		}

		// Removes [from, to) from every run of the buffer. Later windows move left and
		// overlapping ones shrink.
		private deleteRange(from: number, to: number): void {
			const removed = to - from;
			for (const other of this.bufferRuns()) {
				const whole = other.text;
				const start = other.start;
				const length = other.length;
				const cutFrom = Math.max(from, start) - start;
				const cutTo = Math.min(to, start + length) - start;
				if (cutTo > cutFrom) {
					other.spliceAdvances(cutFrom, cutTo, []);
					other.length = length - (cutTo - cutFrom);
				}
				if (start >= to) other.start = start - removed;
				else if (start > from) other.start = from;
				other.text = whole.substring(0, from) + whole.substring(to);
			}
		}

		// The slide width of the spaces at the end of the caret's line.
		private trailingSpaces(): number {
			return (
				trailingSpaceWidth(this.lineRuns(), this.measurer) * this.run.scaleX
			);
		}

		/*
			Keeps the caret's line aligned after its width changed by delta, in slide
			twips, and returns how far the line's start moved left. trailingBefore is
			the slide width of the spaces at the end of the line before the change. The
			runs before the caret move left by half of the change on a centered line and
			by all of delta on a right-aligned one, and the runs after the caret take
			the rest. A centered line is placed by its width without the spaces at its
			end, as the engine places it, so a space typed at the end leaves the line
			where it is. A justified line keeps its start and its word spacing, and
			grows at its end like a left-aligned one, until the server lays it out
			again.
		*/
		private alignLine(delta: number, trailingBefore: number): number {
			const align = this.run.primitive.align;
			const leftShare =
				align === 'center' ?
					(delta - (this.trailingSpaces() - trailingBefore)) / 2
				: align === 'right' ? delta
				: 0;
			if (leftShare)
				for (const run of this.lineRuns())
					if (!this.rightward.includes(run)) run.shift(-leftShare);
			for (const run of this.rightward) run.shift(delta - leftShare);
			return leftShare;
		}
	}

	/// The code points selected before and after the caret in its paragraph.
	export interface SelectedAround {
		before: number;
		after: number;
	}

	/// Typed text, which replaces a selection in the caret's paragraph, as in the engine.
	export function typedChange(
		text: string,
		selected: SelectedAround | null,
	): PredictedChange {
		return selected ?
				{ text, deleteBefore: selected.before, deleteAfter: selected.after }
			:	{ text };
	}

	/// A deletion around the caret that takes the selection in its paragraph, like the engine.
	export function deletedChange(
		before: number,
		after: number,
		selected: SelectedAround | null,
	): PredictedChange {
		if (selected) {
			// The engine takes one key to delete the selection, whichever kind comes first.
			if (before > 0) before--;
			else after--;
			before += selected.before;
			after += selected.after;
		}
		return { deleteBefore: before, deleteAfter: after };
	}

	/// A paragraph break at the caret, which replaces a selection in the caret's paragraph, as
	/// Enter does in the engine.
	export function paragraphBreakChange(
		selected: SelectedAround | null,
	): PredictedChange {
		return selected ?
				{
					paragraphBreak: true,
					deleteBefore: selected.before,
					deleteAfter: selected.after,
				}
			:	{ paragraphBreak: true };
	}

	/// Applies the deletion, then the insertion or the paragraph break at the caret looked up
	/// again after it. The result has no text and no break when those were not predicted. Null
	/// when nothing changed. The paragraphs of the object move when the line count or the line
	/// of an empty line changes, and the spelling marks around the caret stay under their
	/// words.
	export function applyPredictedChange(
		tree: PredictionTree,
		position: CaretPosition,
		logical: LogicalCaret | null,
		change: PredictedChange,
	): AppliedChange | null {
		const objectId = position.objectId;
		const paragraph = position.run.paragraph;
		const object =
			objectId === undefined ? undefined : tree.data.objects.get(objectId);
		if (!object || paragraph === undefined)
			return applyChange(tree, position, logical, change);

		// A join or a break changes the paragraph next to the caret's too.
		const countBefore = paragraphCount(position.objectRuns);
		const first = Math.max(0, paragraph - 1);
		const last = Math.min(countBefore - 1, paragraph + 1);
		const marks = SpellingMarks.of(
			position.objectRuns,
			first,
			last,
			position.measurer,
		);
		const applied = applyChange(tree, position, logical, change);
		if (applied) {
			const runs = TextRun.collect(object.primitives);
			const count = last - first + 1 + paragraphCount(runs) - countBefore;
			marks.follow(runs, count, position.measurer);
		}
		return applied;
	}

	// The number of paragraphs that the runs of an object are in.
	function paragraphCount(runs: TextRun[]): number {
		let count = 0;
		for (const run of runs)
			if (run.paragraph !== undefined)
				count = Math.max(count, run.paragraph + 1);
		return count;
	}

	function applyChange(
		tree: PredictionTree,
		position: CaretPosition,
		logical: LogicalCaret | null,
		change: PredictedChange,
	): AppliedChange | null {
		if (change.paragraphBreak)
			return applyParagraphBreak(tree, position, logical, change);
		const joined = applyParagraphJoin(tree, position, change);
		if (joined !== undefined) return joined;
		const objectId = position.objectId;
		const run = position.run;
		const paragraph = run.paragraph;
		const linesBefore = paragraphLineCount(tree, objectId, paragraph);
		const wasEmpty = run.length === 0;
		const applied = applyChangeAtCaret(tree, position, logical, change);
		if (applied) {
			if (wasEmpty && run.length > 0)
				moveToLineWithText(tree, objectId, paragraph, run);
			const addedLines =
				paragraphLineCount(tree, objectId, paragraph) - linesBefore;
			if (addedLines !== 0)
				moveParagraphsForLines(tree, objectId, paragraph, addedLines, run);
		}
		return applied;
	}

	// Applies the deletion, then breaks the paragraph at the caret looked up again after it.
	function applyParagraphBreak(
		tree: PredictionTree,
		position: CaretPosition,
		logical: LogicalCaret | null,
		change: PredictedChange,
	): AppliedChange | null {
		const objectId = position.objectId;
		if (objectId === undefined || !logical) return null;
		const deleteBefore = change.deleteBefore ?? 0;
		const deleteAfter = change.deleteAfter ?? 0;
		let deletion: AppliedChange | null = null;
		if (deleteBefore > 0 || deleteAfter > 0) {
			deletion = applyChange(tree, position, logical, {
				deleteBefore,
				deleteAfter,
			});
			if (!deletion) return null;
			const after = tree.caretIn(objectId, {
				paragraph: logical.paragraph,
				index: Math.max(0, logical.index + deletion.indexShift),
			});
			if (!after) return { ...deletion, partly: true };
			position = after;
		}
		const paragraph = position.run.paragraph;
		if (paragraph === undefined || !breakParagraph(tree, position))
			return deletion && { ...deletion, partly: true };
		const caretAfter = { paragraph: paragraph + 1, index: 0, atEnd: false };
		return {
			indexShift: deletion?.indexShift ?? 0,
			caretShift: 0,
			position: tree.caretIn(objectId, caretAfter) ?? position,
			change:
				deletion ?
					{ ...deletion.change, paragraphBreak: true }
				:	{ paragraphBreak: true },
			caretAfter,
		};
	}

	/*
		Joins two paragraphs when one code point is deleted over the break between them:
		Backspace at the start of a paragraph or Delete at the end of one. The later
		paragraphs move up and the caret goes where the texts meet. Undefined for any other
		change, and null when the join is left to the engine.
	*/
	function applyParagraphJoin(
		tree: PredictionTree,
		position: CaretPosition,
		change: PredictedChange,
	): AppliedChange | null | undefined {
		if (change.text !== undefined) return undefined;
		const deleteBefore = change.deleteBefore ?? 0;
		const deleteAfter = change.deleteAfter ?? 0;
		const run = position.run;
		const paragraph = run.paragraph;
		const wrapped = Paragraph.at(position);
		if (paragraph === undefined || !wrapped) return undefined;
		const offset = run.start + position.offset;
		let upper: number;
		if (deleteBefore === 1 && deleteAfter === 0 && offset === 0)
			upper = paragraph - 1;
		else if (
			deleteBefore === 0 &&
			deleteAfter === 1 &&
			offset === (sharedParagraphText(wrapped.runs) ?? '').length
		)
			upper = paragraph;
		else return undefined;
		const objectId = position.objectId;
		const index =
			upper < 0 || objectId === undefined ?
				null
			:	joinParagraphs(tree, position, upper);
		if (index === null || objectId === undefined) return null;

		const caretAfter = { paragraph: upper, index, atEnd: false };
		return {
			indexShift: 0,
			caretShift: 0,
			position: tree.caretIn(objectId, caretAfter) ?? position,
			change: { deleteBefore, deleteAfter },
			caretAfter,
		};
	}

	/*
		Joins the paragraph after upper onto the end of upper. Returns the index in upper
		where the texts meet, or null when the join is left to the engine: right to left
		text, text only the engine moves, no paragraph nodes or anchor, a bullet or number
		on the lower paragraph, text not all drawn, different line spacing or alignment, or
		an empty upper paragraph whose line no run with text names.
	*/
	function joinParagraphs(
		tree: PredictionTree,
		position: CaretPosition,
		upper: number,
	): number | null {
		const objectId = position.objectId;
		const object =
			objectId === undefined ? undefined : tree.data.objects.get(objectId);
		const anchor = position.run.primitive.verticalAnchor;
		if (!object || !anchor || position.fixedLines) return null;
		const nodes = TextHierarchyParagraphPrimitive.collect(object.primitives);
		const lowerNode = nodes[upper + 1];
		const block = lowerNode ? parentOf(object.primitives, lowerNode) : null;
		const top = Paragraph.numbered(position, upper);
		const bottom = Paragraph.numbered(position, upper + 1);
		if (!nodes[upper] || !lowerNode || !block || !top || !bottom) return null;
		if (TextRun.collectLabels(lowerNode.children).length) return null;

		const topText = sharedParagraphText(top.runs) ?? '';
		const bottomText = sharedParagraphText(bottom.runs) ?? '';
		if (
			hasRightToLeft(topText) ||
			hasRightToLeft(bottomText) ||
			top.firstStart !== 0 ||
			top.lastEnd !== topText.length ||
			bottom.firstStart !== 0 ||
			bottom.lastEnd !== bottomText.length
		)
			return null;
		// The lower text is laid out in the space of the upper runs.
		const topScale = top.runs[0].transform;
		const bottomScale = bottom.runs[0].transform;
		if (topScale.a !== bottomScale.a || topScale.d !== bottomScale.d)
			return null;
		const template = top.box.template;
		if (bottomText.length) {
			if (!topText.length && template.lineHeightWithText !== undefined)
				return null;
			for (const run of bottom.runs) {
				const primitive = run.primitive;
				if (
					primitive.lineHeight !== template.lineHeight ||
					primitive.lineAscent !== template.lineAscent ||
					(primitive.align ?? 'left') !== top.box.align
				)
					return null;
			}
		}

		// The lower paragraph and the space above it go, and the upper one may wrap to
		// another number of lines.
		const runs = position.objectRuns;
		const removed =
			(paragraphBottom(runs, upper + 1) - paragraphBottom(runs, upper)) /
			top.runs[0].scaleY;
		const linesBefore = top.lineCount;
		const lines = top.join(bottom);
		const grownBy = (lines - linesBefore) * top.box.lineHeight - removed;

		for (const other of runs)
			if (other.paragraph !== undefined && other.paragraph > upper + 1)
				other.primitive.paragraph = other.paragraph - 1;
		const siblings = block.children as Primitive[];
		siblings.splice(siblings.indexOf(lowerNode), 1);
		moveParagraphs(tree, objectId, upper, grownBy, anchor);
		return topText.length;
	}

	/*
		Breaks the caret's paragraph in two, as Enter does. The text after the caret goes to
		a new paragraph node below, without its bullet or number until the engine answers.
		The later paragraphs move down as the vertical anchor keeps the text. False when the
		break is left to the engine: right to left text, text only the engine moves, no
		paragraph nodes or anchor, an empty paragraph with a bullet or number, and the start
		of the first paragraph, whose empty first line has a line spacing that no run names.
	*/
	function breakParagraph(
		tree: PredictionTree,
		position: CaretPosition,
	): boolean {
		const run = position.run;
		const paragraph = run.paragraph;
		const objectId = position.objectId;
		const object =
			objectId === undefined ? undefined : tree.data.objects.get(objectId);
		const anchor = run.primitive.verticalAnchor;
		if (
			!object ||
			paragraph === undefined ||
			!anchor ||
			position.fixedLines ||
			hasRightToLeft(run.text)
		)
			return false;
		const nodes = TextHierarchyParagraphPrimitive.collect(object.primitives);
		const node = nodes[paragraph];
		const block = node ? parentOf(object.primitives, node) : null;
		const wrapped = Paragraph.at(position);
		if (!node || !block || !wrapped) return false;

		const offset = run.start + position.offset;
		const empty = wrapped.firstStart === wrapped.lastEnd;
		if (empty && TextRun.collectLabels(node.children).length) return false;
		if (paragraph === 0 && offset <= wrapped.firstStart && !empty) return false;

		// The paragraph keeps its runs where its first run is, and the new paragraph node
		// holds its runs at the same place, under copies of the same primitives. That
		// leaves out the bullet or the number.
		const path = pathTo(node, wrapped.runs[0].primitive);
		if (!path) return false;

		const later = position.objectRuns.filter(
			(other) => other.paragraph !== undefined && other.paragraph > paragraph,
		);
		// The new paragraph takes the attributes of this one, so it takes the same space.
		const gap = paragraphGap(position.objectRuns, paragraph) / run.scaleY;
		const split = wrapped.split(offset, gap, run.primitive);
		let children: Primitive[] = split.runs;
		for (let at = path.length - 1; at >= 0; at--)
			children = [{ ...path[at], children }];
		const newNode = children[0] as TextHierarchyParagraphPrimitive;
		delete newNode.bounds;

		for (const other of later)
			other.primitive.paragraph = (other.primitive.paragraph ?? 0) + 1;
		const siblings = block.children as Primitive[];
		siblings.splice(siblings.indexOf(node) + 1, 0, newNode);
		moveParagraphs(tree, objectId, paragraph + 1, split.grownBy, anchor);
		return true;
	}

	/*
		The space between two paragraphs of the object, in slide twips: after the paragraph,
		or before it for the last one, and 0 for a single paragraph.
	*/
	function paragraphGap(runs: TextRun[], paragraph: number): number {
		const top = (index: number): number => {
			let value = Infinity;
			for (const run of runs)
				if (run.paragraph === index) value = Math.min(value, run.lineTop);
			return value;
		};
		for (const [upper, lower] of [
			[paragraph, paragraph + 1],
			[paragraph - 1, paragraph],
		]) {
			const gap = top(lower) - paragraphBottom(runs, upper);
			if (isFinite(gap)) return Math.max(0, gap);
		}
		return 0;
	}

	// The bottom of the last line of the paragraph, in slide twips, or -Infinity when no run
	// is in the paragraph.
	function paragraphBottom(runs: TextRun[], paragraph: number): number {
		let value = -Infinity;
		for (const run of runs)
			if (run.paragraph === paragraph) value = Math.max(value, run.lineBottom);
		return value;
	}

	// The primitive whose children hold the primitive, among the primitives and below them, or
	// null.
	function parentOf(
		primitives: Primitive[] | undefined,
		primitive: Primitive,
	): Primitive | null {
		for (const candidate of primitives ?? []) {
			if (candidate.children?.includes(primitive)) return candidate;
			const found = parentOf(candidate.children, primitive);
			if (found) return found;
		}
		return null;
	}

	// The primitives from the root down to the one whose children hold the target, or null when
	// the target is not below the root.
	function pathTo(root: Primitive, target: Primitive): Primitive[] | null {
		for (const child of root.children ?? []) {
			if (child === target) return [root];
			const below = pathTo(child, target);
			if (below) return [root, ...below];
		}
		return null;
	}

	// The number of lines that the runs of the paragraph of the object lie on.
	function paragraphLineCount(
		tree: PredictionTree,
		objectId: number | undefined,
		paragraph: number | undefined,
	): number {
		const object =
			objectId === undefined ? undefined : tree.data.objects.get(objectId);
		if (!object || paragraph === undefined) return 0;
		const baselines = new Set<number>();
		for (const run of TextRun.collect(object.primitives))
			if (run.paragraph === paragraph) baselines.add(run.baseline);
		return baselines.size;
	}

	// Moves the paragraphs of the object after one of them gained addedLines lines, or lost
	// them when it is negative. The run gives the line height.
	function moveParagraphsForLines(
		tree: PredictionTree,
		objectId: number | undefined,
		paragraph: number | undefined,
		addedLines: number,
		run: TextRun,
	): void {
		const lineHeight = run.primitive.lineHeight;
		if (!lineHeight) return;
		moveParagraphs(
			tree,
			objectId,
			paragraph,
			addedLines * lineHeight,
			run.primitive.verticalAnchor,
		);
	}

	/*
		Gives the run of an empty line that now holds text the line that the engine names
		for it with text. The run moves down by the change of the ascent, and the paragraphs
		of the object move for the change of the height.
	*/
	function moveToLineWithText(
		tree: PredictionTree,
		objectId: number | undefined,
		paragraph: number | undefined,
		run: TextRun,
	): void {
		const primitive = run.primitive;
		const changes = takeTheLineWithText(primitive);
		if (!changes) return;

		const [a, b, c, d, e, f] = primitive.matrix ?? [1, 0, 0, 1, 0, 0];
		primitive.matrix = [a, b, c, d, e, f + changes.ascentChange];
		moveParagraphs(
			tree,
			objectId,
			paragraph,
			changes.heightChange,
			primitive.verticalAnchor,
		);
	}

	/*
		After a paragraph grows by height, in the space of its runs, or shrinks when it is
		negative, moves the paragraphs below it down by the height, and the whole text up by
		the share that the vertical anchor gives: none at the top, half in the middle, all
		at the bottom.
	*/
	function moveParagraphs(
		tree: PredictionTree,
		objectId: number | undefined,
		paragraph: number | undefined,
		height: number,
		anchor: TextSimplePortionPrimitive['verticalAnchor'],
	): void {
		const object =
			objectId === undefined ? undefined : tree.data.objects.get(objectId);
		if (!anchor || !height || !object || paragraph === undefined) return;
		const nodes = TextHierarchyParagraphPrimitive.collect(object.primitives);
		if (paragraph >= nodes.length) return;

		const share =
			anchor === 'middle' ? 0.5
			: anchor === 'bottom' ? 1
			: 0;
		nodes.forEach((node, index) => {
			const offset = (index > paragraph ? height : 0) - height * share;
			if (offset === 0 || !node.children?.length) return;
			const moved: TransformPrimitive = {
				type: TransformPrimitive.type,
				matrix: [1, 0, 0, 1, 0, offset],
				children: node.children,
			};
			node.children = [moved];
		});
	}

	// Applies the deletion, then the insertion at the caret looked up again after it.
	function applyChangeAtCaret(
		tree: PredictionTree,
		position: CaretPosition,
		logical: LogicalCaret | null,
		change: PredictedChange,
	): AppliedChange | null {
		const deleteBefore = change.deleteBefore ?? 0;
		const deleteAfter = change.deleteAfter ?? 0;
		let indexShift = 0;
		let caretShift = 0;
		let deleted = false;
		if (deleteBefore > 0 || deleteAfter > 0) {
			const result = position.delete(deleteBefore, deleteAfter);
			if (result.removed === 0) return null;
			deleted = true;
			indexShift = -result.removedBefore;
			caretShift = result.caretShift;
		}
		const deletion = {
			indexShift,
			caretShift,
			position,
			change: { deleteBefore, deleteAfter },
		};
		const text = change.text;
		if (text === undefined) return deleted ? deletion : null;
		if (deleted) {
			const objectId = position.objectId;
			if (objectId === undefined || !logical) return deletion;
			const after = tree.caretIn(objectId, {
				paragraph: logical.paragraph,
				index: Math.max(0, logical.index + indexShift),
			});
			if (!after) return deletion;
			position = after;
		}
		const inserted = position.insert(text);
		if (!(inserted.advance > 0)) return deleted ? deletion : null;
		return {
			indexShift: indexShift + text.length,
			caretShift: caretShift + inserted.caretShift,
			position,
			change: deleted ? { text, deleteBefore, deleteAfter } : { text },
		};
	}

	/// The code points selected before and after the caret, up to the anchor.
	export function selectedAround(
		position: CaretPosition,
		anchor: LogicalCaret,
	): SelectedAround {
		const text = position.run.text;
		const caret = position.run.start + position.offset;
		const count = (from: number, to: number) =>
			[...text.slice(from, to)].length;
		return {
			before: anchor.index < caret ? count(anchor.index, caret) : 0,
			after: anchor.index > caret ? count(caret, anchor.index) : 0,
		};
	}
}
