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
 * The input that went to the engine without showing here first: a key that the cached text does
 * not answer, such as Enter or Ctrl+A, a click that the engine places the caret for, a change that
 * the prediction did not show, and a command or a paste in a running edit. Until the engine has
 * answered all of it, the caret and the text here may be behind the engine's.
 *
 * A click on the edited text only moves the caret: on the press, or on the release after a press in
 * selected text. So the caret update answers the click, or inputapplied if the caret did not move.
 */

namespace cool {
	/// A press on the edited text: where it is, in twips, and whether text was selected then.
	interface PressOnText extends PointLike {
		inSelection: boolean;
	}

	/// What the client knows of the edited text when a press goes out.
	export interface EditedTextAtPress {
		/// True when a press at (x, y), in twips, lands on the edited text as cached here.
		holdsPressAt(x: number, y: number): boolean;
		/// True while edited text is selected.
		hasSelection(): boolean;
	}

	export class UnpredictedInput {
		/// The prefixes of the numbered messages that may change the text of the document
		/// or move its caret.
		private static readonly kinds: string[] = [
			'key type=input ',
			'mouse ',
			'textinput id=0 ',
			'removetextcontext id=0 ',
		];

		/// The commands of the messages without a number that may change the text of a
		/// running edit or move its caret: a command such as an undo or a format, pasted
		/// content, and a selection dragged by its handles.
		private static readonly unnumberedKinds: string[] = [
			'uno',
			'paste',
			'selecttext',
		];

		/// The commands that the kit answers itself without the document: reporting when the
		/// engine is idle, tracking the coverage of the UI, and showing or hiding the sidebar.
		/// The text and the caret stay as they are.
		private static readonly unoCommandsOfTheKit: string[] = [
			'.uno:ReportWhenIdle',
			'.uno:UICoverage',
			'.uno:SidebarShow',
			'.uno:SidebarHide',
			'.uno:KitSidebarWriterPage',
		];

		/// The tickets of the input not answered yet. A ticket without a number belongs to
		/// a message that has not gone out yet.
		private tickets: InputTicket[] = [];

		/// The tickets of clicks on the edited text, which a caret update answers alone.
		private caretOnly = new Set<InputTicket>();

		/// The last numbered message, when it was a press on the edited text.
		private pressOnText: PressOnText | null = null;

		constructor(
			private readonly editedText: EditedTextAtPress = {
				holdsPressAt: () => false,
				hasSelection: () => false,
			},
		) {}

		/// The newest input that a caret update of the engine reflects, or 0 before the
		/// first.
		private caretAnswered = 0;

		/// The newest input that the content of the edited part reflects, or 0 before the
		/// first.
		private contentAnswered = 0;

		/// True while input that did not show here waits for the engine.
		waits(): boolean {
			return this.tickets.length > 0;
		}

		/// Notes the change that goes out in the next numbered message and that did not
		/// show here.
		noteTheNextMessage(): void {
			this.tickets.push(InputSequence.ticketForTheNextMessage());
		}

		/// Notes a message on its way out when it may change the text or move the caret and
		/// carries no change that shows here.
		noteMessage(message: string): void {
			if (!UnpredictedInput.kinds.some((kind) => message.startsWith(kind)))
				return;
			if (InputSequence.hasTickets(message)) return;
			if (UnpredictedInput.pressesOnlyAModifier(message)) return;
			const parser = new MessageParser(message);
			const sequence = parser.sequence;
			if (sequence === undefined) return;

			const press = this.pressOnText;
			this.pressOnText = null;
			let caretOnly = false;
			const at = UnpredictedInput.clickAt(parser, 'buttondown');
			// The cached text is current only while nothing waits.
			if (at && !this.waits() && this.editedText.holdsPressAt(at.x, at.y)) {
				caretOnly = true;
				this.pressOnText = {
					...at,
					inSelection: this.editedText.hasSelection(),
				};
			} else if (press) {
				const release = UnpredictedInput.clickAt(parser, 'buttonup');
				if (release && release.x === press.x && release.y === press.y) {
					// The release moves the caret only after a press in
					// selected text.
					if (!press.inSelection) return;
					caretOnly = true;
				}
			}

			// The numbers rise, so an answer to this message answers every numbered one
			// before it.
			this.keepTickets((ticket) => ticket.sentAs() === undefined);
			const ticket = new InputTicket();
			ticket.goesOutAs(sequence);
			this.tickets.push(ticket);
			if (caretOnly) this.caretOnly.add(ticket);
		}

		/// Where a left click message of that type goes, alone or with Shift, in twips, or
		/// null.
		private static clickAt(
			parser: MessageParser,
			type: 'buttondown' | 'buttonup',
		): PointLike | null {
			if (parser.command !== 'mouse' || parser.value('type') !== type)
				return null;
			const modifier = parser.count('modifier');
			if (
				parser.count('buttons') !== app.LOButtons.left ||
				(modifier !== 0 && modifier !== app.UNOModifier.SHIFT)
			)
				return null;
			const x = Number(parser.value('x'));
			const y = Number(parser.value('y'));
			return Number.isFinite(x) && Number.isFinite(y) ? { x, y } : null;
		}

		/// Notes a message without a number on its way out when it may change the text of a
		/// running edit or move its caret. The engine applies the next numbered message
		/// after it, so the answer to that message answers this one too.
		noteUnnumbered(message: string): void {
			const [command = '', unoCommand = ''] = message.split(/\s+/, 2);
			if (!UnpredictedInput.unnumberedKinds.includes(command)) return;
			if (
				command === 'uno' &&
				UnpredictedInput.unoCommandsOfTheKit.includes(unoCommand)
			)
				return;
			this.noteTheNextMessage();
		}

		/// True for the key message of a press of Shift, Control, Alt, AltGr, either
		/// Windows key, Meta or CapsLock itself. The engine binds nothing to such a press,
		/// so the text and the caret stay as they are.
		private static pressesOnlyAModifier(message: string): boolean {
			const key = /^key type=input char=0 key=(\d+)/.exec(message);
			if (!key) return false;
			// The modifiers held with the key are in the bits above the low twelve.
			return [16, 17, 18, 20, 91, 92, 224, 225].includes(
				Number(key[1]) & 0xfff,
			);
		}

		/// Takes a caret update of the engine that reflects the input up to inputSequence.
		caretAnsweredUpTo(inputSequence: number | undefined): void {
			if (inputSequence === undefined || !(inputSequence > this.caretAnswered))
				return;
			this.caretAnswered = inputSequence;
			this.dropTheAnswered();
		}

		/// Takes content of the edited part that reflects the input up to inputSequence.
		contentAnsweredUpTo(inputSequence: number | undefined): void {
			if (
				inputSequence === undefined ||
				!(inputSequence > this.contentAnswered)
			)
				return;
			this.contentAnswered = inputSequence;
			this.dropTheAnswered();
		}

		/// Takes that the engine applied the input up to inputSequence and sent every caret
		/// update and content that it caused. Input that moved no caret and changed no text
		/// is answered by this alone.
		appliedUpTo(inputSequence: number | undefined): void {
			this.caretAnsweredUpTo(inputSequence);
			this.contentAnsweredUpTo(inputSequence);
		}

		private dropTheAnswered(): void {
			const answered = Math.min(this.caretAnswered, this.contentAnswered);
			this.keepTickets(
				(ticket) =>
					!ticket.appliedBy(
						this.caretOnly.has(ticket) ? this.caretAnswered : answered,
					),
			);
		}

		private keepTickets(keeps: (ticket: InputTicket) => boolean): void {
			this.tickets = this.tickets.filter(keeps);
			for (const ticket of this.caretOnly)
				if (!this.tickets.includes(ticket)) this.caretOnly.delete(ticket);
		}
	}
}
