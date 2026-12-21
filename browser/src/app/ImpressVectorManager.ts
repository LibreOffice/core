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
 * ImpressVectorManager - Draws the slides of a presentation or the pages of a drawing from vector
 * primitives. The client also selects, moves and edits their objects itself.
 *
 * Next to what VectorPartManagerBase holds, it maps slide numbers to parts, draws a slide over its
 * master page and in the states an animation gives its objects, draws the ghosts and aids of
 * objects being edited, keeps the hidden layers of the view, and draws the previews of slides.
 *
 * The text that is edited lies on the selected slide. The rectangle of the caret finds the
 * object it is in, and a press moves the caret only inside that object.
 */

// The primitives of an object split in two: copies that hold only its text, and copies that hold
// the rest.
interface ObjectTextApart {
	text: cool.Primitive[];
	rest: cool.Primitive[];
}

// An empty placeholder split for an edit begun on it: text and rest as for ObjectTextApart, and
// box, the entry that holds the text of the edit.
interface PlaceholderTextApart extends ObjectTextApart {
	box: cool.SlideObject;
}

// The object of a text edit, by the id of its part and its own id.
interface EndedTextEdit {
	partId: cool.VectorPartGuid;
	objectId: number;
}

class ImpressVectorManager extends VectorPartManagerBase {
	/// The entries that only the view shows on the page of the edit view, by the name of what
	/// adds them. They are kept apart from the objects of the page, which the engine sends.
	private _viewOnlyEntries = new Map<string, cool.SlideObject>();
	private _viewOnlyVersion = 0;

	override kind(): RenderManagerKind {
		return 'slides';
	}

	override drawsSlidesFromVectors(): boolean {
		return true;
	}

	/// The deltas of a slide answer every change made here, so each change waits until the
	/// changes before it are answered.
	override heldBackChanges(): HeldBackChanges {
		return 'all';
	}

	/// The id of the slide in the edit view, or undefined while the slide list does not name it.
	private _selectedPartId(): cool.VectorPartGuid | undefined {
		// Parts can arrive before the document layer is registered on the map.
		const selected = app.map ? this._docLayer?._selectedPart : undefined;
		if (selected === undefined) return undefined;
		const entry = app.impress?.partList?.[selected];
		return typeof entry?.part === 'string' ? entry.part : undefined;
	}

	/// How many slides before and after the one in the edit view have pictures of their 3D
	/// scenes fetched ahead.
	private static readonly fetchAheadReach = 2;

	/// The slide in the edit view, then the ones after and before it, by turns, nearest first.
	protected override _partsNearTheShownOne(): cool.VectorPartGuid[] {
		const partList = app.impress?.partList ?? [];
		const selected = this._docLayer?._selectedPart;
		const near: cool.VectorPartGuid[] = [];
		if (selected === undefined) return near;
		for (
			let distance = 0;
			distance <= ImpressVectorManager.fetchAheadReach;
			++distance
		)
			for (const index of distance ?
				[selected + distance, selected - distance]
			:	[selected]) {
				const part = partList[index]?.part;
				if (typeof part === 'string') near.push(part);
			}
		return near;
	}

	/// The predicted edits lie on the slide in the edit view.
	protected override _editedPartId(): cool.VectorPartGuid | undefined {
		return this._selectedPartId();
	}

	/// The text of a slide grows inside its object.
	protected override _paragraphsKeepTheirLines(): boolean {
		return false;
	}

	/// A delta that answers an edit of a slide can leave the edited entry out.
	protected override _answerCarriesEditedEntries(): boolean {
		return false;
	}

	/// The tree with the entries of other views' running text edits left out of
	/// the order. Every view that edits an object has its own entry for it.
	private _asThisViewEditsIt(
		data: cool.VectorPrimitivesData,
	): cool.VectorPrimitivesData {
		const ownViewId = this._ownViewId;
		if (ownViewId === undefined) return data;
		const order = data.order.filter((id) => {
			const object = data.objects.get(id);
			return object?.kind !== 'texteditoverlay' || object.viewId === ownViewId;
		});
		return order.length === data.order.length ? data : { ...data, order };
	}

	/// The cached tree of the slide in the edit view and the caret, or null when no caret is
	/// visible or the slide is not cached.
	protected override _caretTarget(): EditTarget | null {
		const cursor = app.file.textCursor;
		if (!cursor || !cursor.visible || !cursor.rectangle) return null;
		const partId = this._selectedPartId();
		const data = partId === undefined ? undefined : this._cache.get(partId);
		if (!data) return null;
		return {
			tree: this._treeOf(this._asThisViewEditsIt(data)),
			caret: cursor.rectangle,
			logical: cursor.logical ?? null,
		};
	}

	/// The rectangle of the caret finds the object the caret is in, and the logical caret the
	/// place in its text.
	protected override _caretPositionIn(
		target: EditTarget,
	): cool.CaretPosition | null {
		return cool.TextPrediction.caretAt(
			target.tree,
			target.caret,
			target.logical,
		);
	}

	/// A press takes the caret only inside the object that is edited. A press off that object
	/// ends the edit, so it is for the engine.
	protected override _pressedEntry(
		x: number,
		y: number,
		hitId: number | undefined,
	): PressedEntry | null {
		const target = this._caretTarget();
		if (!target) return null;
		const entryId = this._caretPositionIn(target)?.objectId;
		if (entryId === undefined) return null;
		const partId = target.tree.data.partId;
		const editedId = this._editedObjectOf(partId, entryId);
		if (hitId === entryId || hitId === editedId)
			return this._mayHoldTheCaret(partId, entryId, hitId, x, y) ?
					{ target, entryId }
				:	null;
		// The engine asks the edited text before any object, see SdrView::PickAnything, so
		// a press in the box of the entry or of the edited object is in the text, even
		// where it hits no object or another one. In a table only the box of the entry
		// counts, since the table spans every cell.
		const objects = this._cache.get(partId)?.objects;
		const isTable =
			objects?.get(editedId)?.objectKind === ImpressVectorManager.tableKind;
		const inside = (isTable ? [entryId] : [entryId, editedId]).some(
			(id) => ImpressVectorManager._boxHolds(objects?.get(id), x, y) === true,
		);
		return inside ? { target, entryId } : null;
	}

	// Whether (x, y), in document twips, lies in the box that the object paints into.
	// Undefined for an object that paints nothing and so has no box.
	private static _boxHolds(
		object: cool.SlideObject | undefined,
		x: number,
		y: number,
	): boolean | undefined {
		if (
			object?.x === undefined ||
			object.y === undefined ||
			object.width === undefined ||
			object.height === undefined
		)
			return undefined;
		return (
			x >= object.x &&
			x <= object.x + object.width &&
			y >= object.y &&
			y <= object.y + object.height
		);
	}

	// The objectKind of a table, the value of SdrObjKind::Table in the engine.
	private static readonly tableKind: number = 35;

	// The objectKind of the outline placeholder of a slide.
	private static readonly outlineTextKind: number = 21;

	/// In the outline placeholder of a slide, a press on the bullet or the number of a paragraph
	/// selects the paragraph.
	protected override _labelSelectsItsParagraph(pressed: PressedText): boolean {
		const partId = pressed.target.tree.data.partId;
		const objectId = this._editedObjectOf(partId, pressed.entryId);
		const objectKind = this._cache
			.get(partId)
			?.objects.get(objectId)?.objectKind;
		return (
			objectKind === ImpressVectorManager.outlineTextKind &&
			pressed.text.isOnLabel(pressed.x, pressed.y)
		);
	}

	// How long an edit started here waits for the engine to report its own, in milliseconds.
	protected _editWait: number = 5000;

	// How far beside the text of a line a press still lands on the text, in twips. The engine
	// uses 2000 hundredths of a millimeter, see SdrView::PickAnything and
	// SdrObjEditView::IsTextEditHit.
	private static readonly textPressReach = (2000 * 1440) / 2540;

	protected override _textPressReach(): number | undefined {
		return ImpressVectorManager.textPressReach;
	}

	/*
		True when a single press at (x, y), in document twips, lands on the text of the
		object hitId: in its box, on a line, and within textPressReach of the text of the
		line. False for an object in a group, on the master, edited already, or with rotated
		or slanted text.
	*/
	override pressEditsTextAt(
		x: number,
		y: number,
		hitId: number | undefined,
	): boolean {
		const partId = this._selectedPartId();
		const data = partId === undefined ? undefined : this._cache.get(partId);
		const object = hitId === undefined ? undefined : data?.objects.get(hitId);
		// The text of an edit that ended here is still in the entry of the edit.
		const endedHere = this.textEditEndedHere(hitId);
		const viewId = this._ownViewId;
		if (
			!data ||
			hitId === undefined ||
			!object ||
			object.kind !== undefined ||
			(object.textEdit && !endedHere) ||
			object.masterContent ||
			(object.parent ?? 0) !== 0 ||
			(!endedHere && !ImpressVectorManager._textApart(object.primitives))
		)
			return false;
		const textId =
			endedHere && viewId !== undefined ? cool.textEditEntryId(viewId) : hitId;
		// Without a box, the lines of the text alone tell where it is.
		if (ImpressVectorManager._boxHolds(object, x, y) === false) return false;
		return this._nearTextOf(data, textId, x, y) === true;
	}

	// Whether (x, y), in document twips, lies on a line of the text of the entry textId and
	// within textPressReach of its text. Undefined where the entry or its text is not here.
	private _nearTextOf(
		data: cool.VectorPrimitivesData,
		textId: number,
		x: number,
		y: number,
	): boolean | undefined {
		const origin = this._entryOrigin(data, textId);
		const text = cool.ObjectText.collectFrom(this._treeOf(data), textId);
		if (!origin || !text) return undefined;
		return text.isNearLineAt(
			x - origin.x,
			y - origin.y,
			ImpressVectorManager.textPressReach,
		);
	}

	/*
		Starts this view's edit of the text of the object hitId for a press at (x, y), in
		document twips. The text moves to this view's "texteditoverlay" entry and the caret
		goes where the press lands. The engine's entry replaces this one, and without it in
		time the object gets its text back. False when the edit is left to the engine: a
		caret shown, input waiting for the engine, an object in a group, on the master, in a
		table or edited already, an empty placeholder without emptyEdit, rotated or slanted
		text, text outside the paragraph nodes, or a press off the text.
	*/
	override beginTextEditAt(
		x: number,
		y: number,
		hitId: number | undefined,
	): boolean {
		return this._beginTextEdit(hitId, (text, origin) =>
			text.caretAtPoint(
				x - origin.x,
				y - origin.y,
				ImpressVectorManager.textPressReach,
			),
		);
	}

	/*
		Starts this view's edit of the text of the selected object objectId for typing on
		it, with the caret at the end of the text. False where the edit is left to the
		engine, as for a press, and when the last paragraph shows no text or holds a field.
	*/
	override beginTextEditByTyping(objectId: number): boolean {
		return this._beginTextEdit(objectId, (text) => text.caretAtEnd());
	}

	// The engine moves the end of the selection that holds the caret, see
	// ImpEditEngine::MoveCursor.
	protected override _plainMoveStartsAtCaret(): boolean {
		return true;
	}

	/// Move the caret to the start (step -1) or the end (step 1) of its line. With extend, the
	/// selection follows the caret. True when it is there.
	override moveCaretToLineEdge(
		step: cool.CaretStep,
		extend: boolean = false,
	): boolean {
		return this._stepCaret(extend, (position, logical) =>
			cool.stepToLineEdge(position, logical, step),
		);
	}

	/// Move the caret to the start (step -1) or the end (step 1) of the edited text. With
	/// extend, the selection follows the caret. True when it is there.
	override moveCaretToTextEdge(
		step: cool.CaretStep,
		extend: boolean = false,
	): boolean {
		return this._moveCaretInText(extend, (text) =>
			step < 0 ? text.caretAtStart() : text.caretAtEnd(),
		);
	}

	// Starts the edit of the text of the object hitId with the caret that caretOf gives in its
	// text, whose origin is in document twips. An empty placeholder starts from its emptyEdit,
	// with the caret at the start. False where the edit is left to the engine.
	private _beginTextEdit(
		hitId: number | undefined,
		caretOf: (
			text: cool.ObjectText,
			origin: cool.PointLike,
		) => cool.LogicalCaret | null,
	): boolean {
		const partId = this._selectedPartId();
		const data = partId === undefined ? undefined : this._cache.get(partId);
		const viewId = this._ownViewId;
		if (
			partId === undefined ||
			!data ||
			viewId === undefined ||
			hitId === undefined ||
			app.file.textCursor.visible ||
			this._inputWaits()
		)
			return false;
		const entryId = cool.textEditEntryId(viewId);
		const givenBack =
			data.objects.has(entryId) &&
			this._giveBackEndedEdit(partId, data, entryId);
		if (this._beginTextEditOf(partId, data, viewId, hitId, caretOf))
			return true;
		// The text of the ended edit is back in its object, and the slide shows it there.
		if (givenBack) this._fireChanged([]);
		return false;
	}

	// Starts the edit of the text of the object hitId with the caret from caretOf, after the
	// edit that ended here gave its text back where it could. False where the engine edits it.
	private _beginTextEditOf(
		partId: cool.VectorPartGuid,
		data: cool.VectorPrimitivesData,
		viewId: number,
		hitId: number,
		caretOf: (
			text: cool.ObjectText,
			origin: cool.PointLike,
		) => cool.LogicalCaret | null,
	): boolean {
		const entryId = cool.textEditEntryId(viewId);
		// The entry of an ended edit of another object moves aside while the engine still
		// answers it.
		const endedOn = data.objects.get(entryId)?.parent;
		const object = data.objects.get(hitId);
		if (!object) return false;
		if (
			object.kind !== undefined ||
			object.textEdit ||
			object.masterContent ||
			(object.parent ?? 0) !== 0 ||
			object.objectKind === ImpressVectorManager.tableKind ||
			(data.objects.has(entryId) &&
				(endedOn === hitId || !this.textEditEndedHere(endedOn)))
		)
			return false;
		const textApart = ImpressVectorManager._textApart(object.primitives);
		const parts =
			object.emptyPlaceholder ?
				ImpressVectorManager._promptApart(object)
			:	textApart && { ...textApart, box: object };
		if (!parts) return false;

		const edit: cool.SlideObject = {
			id: entryId,
			kind: 'texteditoverlay',
			viewId,
			parent: hitId,
			layer: object.layer,
			x: parts.box.x,
			y: parts.box.y,
			width: parts.box.width,
			height: parts.box.height,
			transform: parts.box.transform,
			primitives: parts.text,
		};
		// The caret is looked up before the text moves to the entry.
		const trial: cool.VectorPrimitivesData = {
			...data,
			objects: new Map(data.objects).set(entryId, edit),
		};
		const origin = this._entryOrigin(trial, entryId);
		const text = cool.ObjectText.collectFrom(this._treeOf(trial), entryId);
		const logical =
			object.emptyPlaceholder ? { paragraph: 0, index: 0 }
			: origin && text ? caretOf(text, origin)
			: null;
		if (!logical) return false;
		if (
			data.objects.has(entryId) &&
			!this._moveEndedEdit(partId, entryId, this._editWait)
		)
			return false;
		this._endedEditInPlace = null;

		const withoutText: cool.SlideObject = {
			...object,
			textEdit: true,
			primitives: parts.rest,
		};
		data.objects.set(hitId, withoutText);
		if (
			!this.addProvisionalObject(partId, edit, this._editWait, () =>
				this._editNotBegun(partId, hitId, object, withoutText),
			)
		) {
			data.objects.set(hitId, object);
			return false;
		}
		if (this._showLocalEdit(partId, entryId, logical)) return true;
		// The entry goes, and the object gets its text back, as when the engine does not
		// start the edit.
		this._dropProvisional(entryId);
		return false;
	}

	// The object whose text edit this view ended here, and its part, while the entry of the edit
	// is still in its place and shows the text.
	private _endedEditInPlace: EndedTextEdit | null = null;

	/*
		Ends this view's text edit here, also one the engine has not started yet: the caret
		and the text selection go, and the entry of the edit shows the text until the engine
		gives it back to the object. Answers the edited object, or undefined where the
		engine ends the edit: in a group, on the master, in a table, or of an empty text.
	*/
	override endTextEditHere(): number | undefined {
		const partId = this._selectedPartId();
		const data = partId === undefined ? undefined : this._cache.get(partId);
		const viewId = this._ownViewId;
		if (
			partId === undefined ||
			!data ||
			viewId === undefined ||
			!app.file.textCursor.visible
		)
			return undefined;
		const entryId = cool.textEditEntryId(viewId);
		const entry = data.objects.get(entryId);
		const objectId = entry?.parent;
		const object =
			objectId === undefined ? undefined : data.objects.get(objectId);
		if (
			!entry ||
			entry.kind !== 'texteditoverlay' ||
			objectId === undefined ||
			!object ||
			(object.parent ?? 0) !== 0 ||
			object.masterContent ||
			object.objectKind === ImpressVectorManager.tableKind ||
			!cool.TextRun.collect(entry.primitives).some((run) => run.visibleText)
		)
			return undefined;

		this._endedEditInPlace = { partId, objectId };
		this._docLayer._setCursorVisible(false);
		// Hiding the caret applies the selection messages held back for the edit.
		if (TextSelections.isActive()) this._docLayer.showTextSelection([]);
		app.file.textCursor.anchor = null;
		return objectId;
	}

	/*
		Whether a press at (x, y), in document twips, lands on the text of this view's
		running edit, by the rule of SdrObjEditView::IsTextEditHit: inside the box of the
		edited object or of its text, on a line, and within textPressReach of the text of
		the line. Undefined without an edit entry or its text here.
	*/
	protected override _editedTextHitAt(
		x: number,
		y: number,
	): boolean | undefined {
		const partId = this._selectedPartId();
		const data = partId === undefined ? undefined : this._cache.get(partId);
		const viewId = this._ownViewId;
		const entryId =
			viewId === undefined ? undefined : cool.textEditEntryId(viewId);
		const entry =
			entryId === undefined ? undefined : data?.objects.get(entryId);
		const object =
			entry?.parent === undefined ? undefined : data?.objects.get(entry.parent);
		const near =
			data && entryId !== undefined ?
				this._nearTextOf(data, entryId, x, y)
			:	undefined;
		if (!entry || !object || near === undefined) return undefined;
		// Without a box, the lines of the text alone tell where it is.
		const contains = (box: cool.SlideObject) =>
			ImpressVectorManager._boxHolds(box, x, y) !== false;
		return near && (contains(object) || contains(entry));
	}

	/// True while the text edit of this view on objectId ended here, with its entry still there
	/// and the caret hidden. A call that finds the caret shown again, or the entry gone or on
	/// another object, forgets the ended edit.
	override textEditEndedHere(objectId: number | undefined): boolean {
		const ended = this._endedEditInPlace;
		if (!ended) return false;
		const viewId = this._ownViewId;
		const entry =
			viewId === undefined ? undefined : (
				this._cache.get(ended.partId)?.objects.get(cool.textEditEntryId(viewId))
			);
		if (app.file.textCursor.visible || entry?.parent !== ended.objectId) {
			this._endedEditInPlace = null;
			return false;
		}
		return objectId === ended.objectId;
	}

	/*
		Gives the object of the edit that ended here its text back from the entry of the
		edit, and removes the entry, so a new edit can take its place. Nothing changes while
		typed text of the part waits for the engine, or while the engine has not reported
		the edit, because the engine's answer then writes the entry again. True when the
		text went back.
	*/
	private _giveBackEndedEdit(
		partId: cool.VectorPartGuid,
		data: cool.VectorPrimitivesData,
		entryId: number,
	): boolean {
		const entry = data.objects.get(entryId);
		const objectId = entry?.parent;
		const object =
			objectId === undefined ? undefined : data.objects.get(objectId);
		if (
			!entry ||
			objectId === undefined ||
			!object ||
			!this.textEditEndedHere(objectId) ||
			this._typedEdits.has((edit) => edit.partId === partId) ||
			this._isProvisional(entryId)
		)
			return false;
		// The primitives of an entry start at its own box, and the engine gives the entry
		// of an edit the box of the text. So the text moves by the distance from the box of
		// the object to that box.
		const from = VectorPartManagerBase.entryOrigin(data, object) ?? {
			x: 0,
			y: 0,
		};
		const to = VectorPartManagerBase.entryOrigin(data, entry) ?? { x: 0, y: 0 };
		const text = entry.primitives ?? [];
		data.objects.set(objectId, {
			...object,
			textEdit: false,
			primitives: [
				...(object.primitives ?? []),
				...(to.x === from.x && to.y === from.y ?
					text
				:	[
						{
							type: cool.TransformPrimitive.type,
							matrix: [1, 0, 0, 1, to.x - from.x, to.y - from.y],
							children: text,
						} as cool.TransformPrimitive,
					]),
			],
		});
		VectorPartManagerBase._removeEntry(data, entryId);
		this._endedEditInPlace = null;
		return true;
	}

	// The object gets its text back where the engine did not start the edit begun here, and
	// the caret of the edit goes.
	private _editNotBegun(
		partId: cool.VectorPartGuid,
		objectId: number,
		object: cool.SlideObject,
		withoutText: cool.SlideObject,
	): void {
		const data = this._cache.get(partId);
		if (data && data.objects.get(objectId) === withoutText) {
			data.objects.set(objectId, object);
			this._fireChanged([]);
		}
		const cursor = app.file.textCursor;
		if (cursor.visible && cursor.object === objectId)
			this._docLayer._setCursorVisible(false);
	}

	/*
		Splits the primitives of an object in two: copies that hold only its text, the
		paragraph nodes with what is above them, and copies that hold the rest. Null when
		the object has no text in paragraph nodes, text outside them, such as the copy of a
		shadow, or rotated or slanted text.
	*/
	private static _textApart(
		primitives: cool.Primitive[] | undefined,
	): ObjectTextApart | null {
		const split = (nodes: cool.Primitive[]): ObjectTextApart => {
			const text: cool.Primitive[] = [];
			const rest: cool.Primitive[] = [];
			for (const node of nodes) {
				if (node.type === cool.TextHierarchyBlockPrimitive.type) {
					text.push(node);
					continue;
				}
				// The copy of the text that a shadow draws stays with the object.
				const apart =
					node.type === cool.ShadowPrimitive.type ||
					node.type === cool.HiddenGeometryPrimitive.type ||
					node.type === cool.ExclusiveEditViewPrimitive.type;
				const below = node.children && !apart ? split(node.children) : null;
				if (!below || !below.text.length) {
					rest.push(node);
					continue;
				}
				text.push({ ...node, children: below.text });
				if (below.rest.length) rest.push({ ...node, children: below.rest });
			}
			return { text, rest };
		};
		const parts = split(primitives ?? []);
		const runs = cool.TextRun.collect(parts.text);
		if (
			!runs.length ||
			cool.TextRun.collect(parts.rest).length ||
			ImpressVectorManager._hasRotatedOrShearedText(runs)
		)
			return null;
		return parts;
	}

	private static _hasRotatedOrShearedText(runs: cool.TextRun[]): boolean {
		return runs.some(
			(run) => run.rotated || run.transform.b !== 0 || run.transform.c !== 0,
		);
	}

	/*
		The parts of an empty placeholder for an edit begun on it: the primitives and the
		box of the entry, from its emptyEdit, and its own primitives without the prompt.
		Null without an emptyEdit, and for a rotated or slanted prompt.
	*/
	private static _promptApart(
		object: cool.SlideObject,
	): PlaceholderTextApart | null {
		const edit = object.emptyEdit;
		if (
			!edit?.primitives ||
			ImpressVectorManager._hasRotatedOrShearedText(
				cool.TextRun.collect(object.primitives ?? []),
			)
		)
			return null;
		const withoutPrompt = (nodes: cool.Primitive[]): cool.Primitive[] =>
			nodes
				.filter((node) => node.type !== cool.ExclusiveEditViewPrimitive.type)
				.map((node) =>
					node.children ?
						{ ...node, children: withoutPrompt(node.children) }
					:	node,
				);
		return {
			text: edit.primitives,
			rest: withoutPrompt(object.primitives ?? []),
			box: edit,
		};
	}

	// True when a press at (x, y) on the object hitId may land in the entry's text. A table
	// edits one cell at a time, so there the press has to be inside that cell's text.
	private _mayHoldTheCaret(
		partId: cool.VectorPartGuid,
		entryId: number,
		hitId: number,
		x: number,
		y: number,
	): boolean {
		const objects = this._cache.get(partId)?.objects;
		if (
			!objects ||
			objects.get(hitId)?.objectKind !== ImpressVectorManager.tableKind
		)
			return true;
		return ImpressVectorManager._boxHolds(objects.get(entryId), x, y) === true;
	}

	/// The edited object: the parent of the entry of a running edit, or the entry itself.
	protected override _editedObjectOf(
		partId: cool.VectorPartGuid,
		objectId: number,
	): number {
		const entry = this._cache.get(partId)?.objects.get(objectId);
		return entry?.kind === 'texteditoverlay' && entry.parent !== undefined ?
				entry.parent
			:	objectId;
	}

	// Previews waiting for a JSON primitive tree response, keyed by page id.
	private _pendingPreviews: Map<cool.VectorPartGuid, cool.PendingPreview[]> =
		new Map();

	// Size and part of every preview that has been rendered. A redraw
	// triggered by a decoded bitmap reuses these so the re-fired
	// preview keeps the size and part it was rendered at.
	private _renderedPreviews: Map<cool.PreviewId, cool.RenderedPreview> =
		new Map();

	// The parts with 3D scenes asked for again after WebGL stopped drawing the scenes, until they
	// come whole. They came without pictures of their scenes, so their previews keep the images
	// they have.
	private _scenePartsAskedAgain: Set<cool.VectorPartGuid> = new Set();

	// Ids of the layers this view does not show. Objects on them are
	// kept in the cache and skipped when drawing.
	private _hiddenLayers: Set<number> = new Set();

	/// The id of the page at the given index of the page list on screen, or
	/// undefined when the list on screen is of another mode or holds no page
	/// at the index. The status message names every page of that list by id.
	override partIdAt(
		part: number,
		mode: number,
	): cool.VectorPartGuid | undefined {
		const entry = app.impress?.partList?.[part];
		if (entry && entry.mode === mode && typeof entry.part === 'string')
			return entry.part;
		return undefined;
	}

	/// The index of the page with the given id in the page list on screen, or
	/// -1 when the list on screen is of another mode or does not hold the page.
	private _indexOf(partId: cool.VectorPartGuid, mode: number): number {
		const list = app.impress?.partList;
		if (!list) return -1;
		return list.findIndex(
			(entry: any) => entry.mode === mode && entry.part === partId,
		);
	}

	/// Return the cached primitive tree for the page at the given index of
	/// the page list on screen, or undefined while a request is sent or while
	/// the list does not name the page. Subscribers registered with
	/// onVectorChanged are notified once the data arrives, and again when the
	/// page list is replaced.
	override requestPart(
		part: number,
		mode: number,
	): cool.VectorPrimitivesData | undefined {
		const partId = this.partIdAt(part, mode);
		if (partId === undefined) return undefined;
		return this.requestPartById(partId, mode);
	}

	/// Listen for the layers this view hides. The engine reports them as a
	/// state change whenever the view's layer state is rebuilt. The ids for
	/// the objects created here are reserved now, and the look of a new text
	/// asked for, so the first object made has them at hand, also on a slow
	/// connection. Another slide shown has the pictures of the 3D scenes near it fetched ahead.
	override initialize(): void {
		app.map.on('commandstatechanged', (event: any) => {
			if (event.commandName === '.uno:LayerVisibility')
				this.setHiddenLayers(event.state);
		});
		app.map.on('setpart', () => this._planFetchAhead());
		ReservedObjectIds.keepEnough();
		ClassicTextCreateContext.lookAhead();
	}

	/// The layers this view hides, given as their ids. Objects on them stay
	/// cached and are skipped when drawing. Anything that is not a list
	/// hides nothing.
	override setHiddenLayers(layers: unknown): void {
		const ids =
			Array.isArray(layers) ?
				layers.filter((id): id is number => typeof id === 'number')
			:	[];
		const next = new Set<number>(ids);
		const same =
			next.size === this._hiddenLayers.size &&
			ids.every((id) => this._hiddenLayers.has(id));
		if (same) return;
		this._hiddenLayers = next;
		// Hiding a layer changes nothing at the engine, so no object is answered.
		this._fireChanged([]);
	}

	override isLayerVisible(layer: number): boolean {
		return !this._hiddenLayers.has(layer);
	}

	/// The color the text run is drawn in, with no animation color in its place.
	override textColorOf(
		data: cool.VectorPrimitivesData,
		primitive:
			cool.TextSimplePortionPrimitive | cool.TextDecoratedPortionPrimitive,
	): string {
		this._setUpColors(data);
		return this._renderer.ownTextColor(primitive);
	}

	/// Take the master reference the page entry carries into the cached part
	/// and fetch the master, so it is usually cached before the first paint.
	private _takeMasterReference(
		data: cool.VectorPrimitivesData,
		page: cool.SlideObject,
	): void {
		data.masterPartId = page.masterPartId;
		data.masterHiddenLayers =
			page.masterHiddenLayers ? new Set(page.masterHiddenLayers) : undefined;
		if (data.masterPartId !== undefined)
			this.requestPartById(data.masterPartId, cool.VectorMode.MasterPages);
	}

	/// True when the part and the master it names are both cached. Fetches
	/// whatever is missing.
	override isPartDrawable(part: number, mode: number): boolean {
		const data = this.requestPart(part, mode);
		if (!data) return false;
		return this._isDrawable(data);
	}

	/// True when the page with the given id and the master it names are both
	/// cached. Fetches whatever is missing.
	override isPartDrawableById(
		partId: cool.VectorPartGuid,
		mode: number,
	): boolean {
		const data = this.requestPartById(partId, mode);
		if (!data) return false;
		return this._isDrawable(data);
	}

	private _isDrawable(data: cool.VectorPrimitivesData): boolean {
		if (data.masterPartId === undefined) return true;
		return (
			this.requestPartById(data.masterPartId, cool.VectorMode.MasterPages) !==
			undefined
		);
	}

	/// Render a part's objects in paint order, the page entry first. The
	/// caller sets up the context transform that maps the part's twips to
	/// the target pixels. Objects on a hidden layer are skipped.
	override renderInto(
		context: CanvasRenderingContext2D,
		data: cool.VectorPrimitivesData,
		options?: cool.VectorRenderOptions,
	): void {
		this._setUpRenderer(
			data,
			options?.editView === true,
			options?.authoredColors === true,
		);
		const textEdits = this._textEditEntriesToDraw(data);
		// a shape filled with the slide background draws the fill where the page lies
		this._renderer.notePage(context);
		// an object active in place covers its upright window, not its own box
		const window = options?.activeInPlace?.area;
		const edited =
			options?.edited !== undefined ?
				ImpressVectorManager._editedPart(
					data,
					options.edited.objectId,
					(
						options.activeInPlace?.objectId === options.edited.objectId &&
							window
					) ?
						[window[0], window[1], window[0] + window[2], window[1] + window[3]]
					:	undefined,
				)
			:	undefined;
		const range = options?.paintRange;
		let index = -1;
		for (const id of data.order) {
			++index;
			if (range && (index < range.start || index >= range.end)) continue;
			const obj = data.objects.get(id);
			if (!obj) continue;
			if (obj.layer !== undefined && this._hiddenLayers.has(obj.layer))
				continue;
			if (obj.kind === 'texteditoverlay' && !textEdits.has(id)) continue;
			if (this._drawnElsewhere.has(id)) continue;
			// The slide's copy of a master placeholder is drawn with the master.
			if (obj.masterContent) continue;
			if (
				options?.withoutFormControls &&
				obj.objectKind === ImpressVectorManager.formControlKind
			)
				continue;
			const state = ImpressVectorManager.stateOf(data, id, options?.states);
			if (state?.hidden) continue;
			// A page entry that draws only the upper part of its master leaves out its own
			// background, which the part below has drawn.
			const isUpperMaster =
				obj.kind === 'page' && (options?.masterRange?.start ?? 0) > 0;
			// a 3D scene may be drawn here from its 3D objects
			const sceneId =
				obj.scene3D && cool.Scene3DPainter.isOn() ? id : undefined;
			if (sceneId !== undefined) {
				const onThePage = context.getTransform();
				// a step of a key shows as made until the engine answers for it
				const step = Turn3DInteraction.keyStepIn(data).find(
					(change: Changed3D) =>
						cool.Scene3D.liesIn(data, change.sceneId, sceneId),
				);
				const drawnData =
					step ?
						(cool.Scene3DPainter.withTheTransforms(
							data,
							step.sceneId,
							step.transforms,
						) ?? data)
					:	data;
				// the engine's shadow is that of the 3D objects as they stood; where a key step
				// turned them, the shadow is thrown here as the engine throws it
				const shadow =
					drawnData !== data ?
						cool.Scene3D.shadowsOf(drawnData, sceneId)
					:	undefined;
				this._renderer.noteScene(
					(into: CanvasRenderingContext2D, toTheTarget: DOMMatrix | null) =>
						cool.Scene3DPainter.drawInto(
							into,
							drawnData,
							sceneId,
							toTheTarget ? toTheTarget.multiply(onThePage) : onThePage,
							options?.editView === true,
							(checksum: number) => this._imageFor(checksum),
						),
					shadow,
				);
			}
			if (obj.primitives && !isUpperMaster) {
				const outside =
					edited !== undefined &&
					obj.kind === undefined &&
					!ImpressVectorManager._isInside(data, id, edited.objectId);
				const inFront =
					outside &&
					index > edited.lastAt &&
					ImpressVectorManager._overlaps(obj, edited.box);
				const pale = outside && options?.edited?.paleOutside === true;
				if (pale || inFront) this._renderGhosted(context, obj, inFront, pale);
				else if (state) this._renderInState(context, obj, state);
				else {
					this._renderer.noteObject(id);
					for (const primitive of obj.primitives) {
						this._renderer.renderPrimitive(context, primitive);
					}
					this._renderer.noteObject(null);
				}
			}
			if (sceneId !== undefined) this._renderer.noteScene(null);
			// The master lies between the page's own background and its objects, and so do the
			// entries of the view that lie behind the objects.
			if (obj.kind === 'page') {
				this._renderMaster(context, data, options);
				if (options?.editView) this._renderViewOnly(context, 'behindObjects');
			}
			options?.drawOver?.get(id)?.(context);
		}
		if (options?.editView) this._renderViewOnly(context, 'inFrontOfObjects');
		this._renderer.notePage(null);
	}

	override setViewOnlyEntry(
		name: string,
		entry: cool.SlideObject | undefined,
	): void {
		if (this._viewOnlyEntries.get(name) === entry) return;
		if (entry) this._viewOnlyEntries.set(name, entry);
		else this._viewOnlyEntries.delete(name);
		++this._viewOnlyVersion;
	}

	override viewOnlyVersion(): number {
		return this._viewOnlyVersion;
	}

	/// Draw the entries that only the view shows at the given place among the objects.
	private _renderViewOnly(
		context: CanvasRenderingContext2D,
		place: cool.ViewOnlyPlace,
	): void {
		for (const entry of this._viewOnlyEntries.values()) {
			if (entry.viewOnly !== place) continue;
			for (const primitive of entry.primitives ?? [])
				this._renderer.renderPrimitive(context, primitive);
		}
	}

	/// Draw one paragraph of an object's text alone, in the colors and text look given. The
	/// context transform maps the part's twips to the target pixels.
	override renderObjectParagraph(
		context: CanvasRenderingContext2D,
		data: cool.VectorPrimitivesData,
		objectId: number,
		paragraph: number,
		options?: cool.ParagraphRenderOptions,
	): void {
		const object = data.objects.get(objectId);
		if (!object) return;
		this._setUpRenderer(
			data,
			/*editView=*/ false,
			options?.authoredColors === true,
		);
		this._renderUnder(
			context,
			object,
			{
				colorOverride: options?.colorOverride,
				textOverride: options?.textOverride,
			},
			{ only: paragraph },
		);
	}

	// the objectKind of a form control
	private static readonly formControlKind: number = 32;

	// The state of the object, or else of the nearest group above it, since an effect on a
	// group moves every member. Undefined when neither has one.
	static stateOf(
		data: cool.VectorPrimitivesData,
		objectId: number,
		states: Map<number, cool.ObjectRenderState> | undefined,
	): cool.ObjectRenderState | undefined {
		if (!states) return undefined;
		for (
			let at: number | undefined = objectId, guard = 0;
			at !== undefined && guard < 100;
			at = data.objects.get(at)?.parent, ++guard
		) {
			const state = states.get(at);
			if (state) return state;
		}
		return undefined;
	}

	// Draw the object in its state, without the paragraphs that have a state of their own.
	// Those follow right after, each in its own state, so they keep their place in the paint
	// order.
	private _renderInState(
		context: CanvasRenderingContext2D,
		object: cool.SlideObject,
		state: cool.ObjectRenderState,
	): void {
		const paragraphs =
			state.paragraphs ?
				[...state.paragraphs.entries()].sort(
					([first], [second]) => first - second,
				)
			:	[];
		this._renderUnder(
			context,
			object,
			state,
			paragraphs.length ? { skip: paragraphs.map(([index]) => index) } : null,
		);
		for (const [index, paragraphState] of paragraphs)
			this._renderUnder(context, object, paragraphState, { only: index });
	}

	private _renderUnder(
		context: CanvasRenderingContext2D,
		object: cool.SlideObject,
		state: cool.DrawState,
		paragraphFilter: cool.ParagraphFilter | null,
	): void {
		if (state.hidden || !object.primitives) return;
		context.save();
		if (state.alpha !== undefined) context.globalAlpha = state.alpha;
		const matrix = cool.Matrix2D.fromArray(state.transform);
		if (matrix) matrix.applyTo(context);
		if (state.clip) ImpressVectorManager.clipTo(context, state.clip);
		this._renderer.setColorOverride(state.colorOverride ?? null);
		this._renderer.setTextOverride(state.textOverride ?? null);
		this._renderer.setParagraphFilter(paragraphFilter);
		for (const primitive of object.primitives) {
			this._renderer.renderPrimitive(context, primitive);
		}
		this._renderer.setParagraphFilter(null);
		this._renderer.setTextOverride(null);
		this._renderer.setColorOverride(null);
		context.restore();
	}

	/*
		Clip what is drawn next to the clip's area. The clip's transform applies only while
		its paths are built.
	*/
	static clipTo(context: CanvasRenderingContext2D, clip: cool.DrawClip): void {
		const saved = context.getTransform();
		cool.Matrix2D.fromArray(clip.transform)?.applyTo(context);

		const [x, y, width, height] = clip.frame;
		const frame = new Path2D();
		frame.rect(x, y, width, height);
		context.clip(frame);

		// Frame and pieces in one even-odd path: the frame minus the pieces, which do not overlap.
		const area = new Path2D();
		if (clip.inverted) area.rect(x, y, width, height);
		for (const piece of clip.pieces)
			ImpressVectorManager._addPiece(area, piece);
		context.clip(area, clip.inverted ? 'evenodd' : 'nonzero');

		context.setTransform(saved);
	}

	// Each piece is a figure of its own.
	private static _addPiece(path: Path2D, piece: cool.AreaPiece): void {
		if ('rectangle' in piece) {
			const [x, y, width, height] = piece.rectangle;
			path.rect(x, y, width, height);
		} else if ('polygon' in piece) {
			const corners = piece.polygon;
			if (corners.length < 6) return;
			path.moveTo(corners[0], corners[1]);
			for (let at = 2; at + 1 < corners.length; at += 2)
				path.lineTo(corners[at], corners[at + 1]);
			path.closePath();
		} else if ('ellipse' in piece) {
			const [centerX, centerY, radiusX, radiusY] = piece.ellipse;
			path.moveTo(centerX + radiusX, centerY);
			path.ellipse(centerX, centerY, radiusX, radiusY, 0, 0, 2 * Math.PI);
			path.closePath();
		} else {
			const [centerX, centerY, radius, start, end] = piece.slice;
			path.moveTo(centerX, centerY);
			path.arc(centerX, centerY, radius, start, end);
			path.closePath();
		}
	}

	// whether the object is the one edited or lies in it, a group, at any depth
	private static _isInside(
		data: cool.VectorPrimitivesData,
		objectId: number,
		editedId: number,
	): boolean {
		for (
			let at: number | undefined = objectId, guard = 0;
			at !== undefined && guard < 100;
			at = data.objects.get(at)?.parent, ++guard
		)
			if (at === editedId) return true;
		return false;
	}

	/*
		What is being edited, a group or one object, as the ghosting needs it: the place of its
		last object in the paint order, and the box round its objects, or the box given. An object
		after that place and over that box lies in front of what is being edited.
	*/
	private static _editedPart(
		data: cool.VectorPrimitivesData,
		objectId: number,
		given: number[] | undefined,
	): { objectId: number; lastAt: number; box: number[] | undefined } {
		let lastAt = -1;
		let box: number[] | undefined = given;
		data.order.forEach((id: number, at: number) => {
			const object = data.objects.get(id);
			if (!object || object.kind !== undefined) return;
			if (!ImpressVectorManager._isInside(data, id, objectId)) return;

			lastAt = at;
			const own = ImpressVectorManager._boxOf(object);
			if (!own || given) return;
			box =
				box ?
					[
						Math.min(box[0], own[0]),
						Math.min(box[1], own[1]),
						Math.max(box[2], own[2]),
						Math.max(box[3], own[3]),
					]
				:	own;
		});
		return { objectId, lastAt, box };
	}

	// the box an object paints in, as [minX, minY, maxX, maxY] in twips, where it has one
	private static _boxOf(object: cool.SlideObject): number[] | undefined {
		return (
				object.x !== undefined &&
					object.y !== undefined &&
					object.width !== undefined &&
					object.height !== undefined
			) ?
				[object.x, object.y, object.x + object.width, object.y + object.height]
			:	undefined;
	}

	private static _overlaps(
		object: cool.SlideObject,
		box: number[] | undefined,
	): boolean {
		const own = ImpressVectorManager._boxOf(object);
		return (
			!!own &&
			!!box &&
			own[0] < box[2] &&
			box[0] < own[2] &&
			own[1] < box[3] &&
			box[1] < own[3]
		);
	}

	/*
		How what lies outside what is being edited is drawn, from the settings: the colour it is
		mixed with (vectorGhostColor, the document background of the view), how far towards it
		from 0 to 1 (vectorGhostAmount, 0.5 as the office has it), and how transparent an object
		in front of it is from 0 to 1 (vectorGhostTransparency, 0.8), so that what is edited
		shows through.
	*/
	private static _ghosting(): {
		color: string;
		amount: number;
		transparency: number;
	} {
		const share = (name: string, byDefault: number) => {
			const value = window.prefs?.getNumber(name, byDefault) ?? byDefault;
			return value >= 0 && value <= 1 ? value : byDefault;
		};
		const background = cool.VectorColors.documentBackground();
		const color = window.prefs?.get('vectorGhostColor', background);
		return {
			color:
				typeof color === 'string' && /^#[0-9a-fA-F]{6}$/.test(color) ?
					color
				:	background,
			amount: share('vectorGhostAmount', 0.5),
			transparency: share('vectorGhostTransparency', 0.8),
		};
	}

	// an object outside what is being edited, mixed towards the ghost colour where pale, as the
	// office draws it, and made transparent where it lies in front
	private _renderGhosted(
		context: CanvasRenderingContext2D,
		object: cool.SlideObject,
		inFront: boolean,
		pale: boolean,
	): void {
		const ghosting = ImpressVectorManager._ghosting();
		// the box the object paints in bounds the change, without one it covers the view
		const mixed = {
			type: cool.ModifiedColorPrimitive.type,
			modifier: 'interpolate',
			color: ghosting.color,
			// the value is the share of the original colour
			value: 1 - ghosting.amount,
			bounds: ImpressVectorManager._boxOf(object),
			children: object.primitives,
		} as cool.ModifiedColorPrimitive;
		const drawn: cool.Primitive[] = pale ? [mixed] : (object.primitives ?? []);

		if (!inFront) {
			for (const primitive of drawn)
				this._renderer.renderPrimitive(context, primitive);
			return;
		}

		this._renderer.renderPrimitive(context, {
			type: cool.UnifiedTransparencePrimitive.type,
			transparence: ghosting.transparency,
			children: drawn,
		} as cool.UnifiedTransparencePrimitive);
	}

	/*
		Draw the objects named, with a transformation laid over what they draw. It is the picture
		a drag shows of itself: the objects as they would look where the drag has taken them. The
		caller sets up the context the same way as for a whole part.
	*/
	override renderObjectsWith(
		context: CanvasRenderingContext2D,
		data: cool.VectorPrimitivesData,
		objectIds: number[],
		matrix: cool.Matrix2D,
	): void {
		this._setUpRenderer(data, /*editView=*/ true, /*authoredColors=*/ false);
		for (const id of objectIds) {
			// a 3D scene is drawn from its 3D objects, on the page as the change leaves it
			const sceneId =
				data.objects.get(id)?.scene3D && cool.Scene3DPainter.isOn() ?
					id
				:	undefined;
			if (sceneId !== undefined) {
				const onThePage = context
					.getTransform()
					.multiply(
						new DOMMatrix([
							matrix.a,
							matrix.b,
							matrix.c,
							matrix.d,
							matrix.e,
							matrix.f,
						]),
					);
				this._renderer.noteScene(
					(into: CanvasRenderingContext2D, toTheTarget: DOMMatrix | null) =>
						cool.Scene3DPainter.drawInto(
							into,
							data,
							sceneId,
							toTheTarget ? toTheTarget.multiply(onThePage) : onThePage,
							true,
							(checksum: number) => this._imageFor(checksum),
						),
				);
			}
			this._renderer.renderObjectsMoved(context, data.objects, [id], matrix);
			if (sceneId !== undefined) this._renderer.noteScene(null);
		}
	}

	/// Draw the master that a page names under it, in the master's order. A
	/// shared object comes from the master, a per-slide one from the page's
	/// own copy, if it has one. An object on a layer the page hides is left
	/// out. The master's page entry is skipped, since the page draws its own
	/// background. A text edit on a master object is drawn from its edit
	/// entry, since the object hides its text during the edit. Only the
	/// positions of the master range of the options are drawn, without the
	/// master objects the options name as hidden, and what the options give
	/// to draw over an object is drawn right after it.
	private _renderMaster(
		context: CanvasRenderingContext2D,
		data: cool.VectorPrimitivesData,
		options?: cool.VectorRenderOptions,
	): void {
		if (data.masterPartId === undefined) return;
		const master = this._cache.get(data.masterPartId);
		if (!master) return;

		const textEdits = this._textEditEntriesToDraw(master);
		const start = options?.masterRange?.start ?? 0;
		const end = Math.min(
			options?.masterRange?.end ?? master.order.length,
			master.order.length,
		);
		for (let position = start; position < end; ++position) {
			const id = master.order[position];
			const obj = master.objects.get(id);
			if (!obj || obj.hiddenBehindSlide) continue;
			if (options?.hiddenMasterObjects?.has(id)) continue;
			if (obj.kind !== undefined) {
				if (obj.kind !== 'texteditoverlay' || !textEdits.has(id)) continue;
				const parent = master.objects.get(obj.parent ?? 0);
				if (parent?.hiddenBehindSlide) continue;
			}
			if (obj.layer !== undefined && this._hiddenLayers.has(obj.layer))
				continue;
			if (obj.layer !== undefined && data.masterHiddenLayers?.has(obj.layer))
				continue;
			const drawn = obj.slideDependent ? data.objects.get(id) : obj;
			for (const primitive of drawn?.primitives ?? []) {
				this._renderer.renderPrimitive(context, primitive);
			}
			options?.drawOver?.get(id)?.(context);
		}
	}

	/// The text edit entries to draw, one per edited object: this view's own
	/// where it has one, otherwise the first in the order. Several views can
	/// edit one object, and drawing every entry would paint the text twice.
	/// One entry is always drawn, whichever view is editing, because an object
	/// under edit carries none of its own text, so the edit entry is the only
	/// source of that text.
	private _textEditEntriesToDraw(data: cool.VectorPrimitivesData): Set<number> {
		const ownViewId = this._ownViewId;
		const chosen = new Map<number, cool.SlideObject>();
		for (const id of data.order) {
			const obj = data.objects.get(id);
			if (!obj || obj.kind !== 'texteditoverlay') continue;
			const parent = obj.parent ?? 0;
			const current = chosen.get(parent);
			const isOwn = ownViewId !== undefined && obj.viewId === ownViewId;
			if (!current || (isOwn && current.viewId !== ownViewId))
				chosen.set(parent, obj);
		}
		const ids = new Set<number>();
		for (const obj of chosen.values()) {
			if (obj.id !== undefined) ids.add(obj.id);
		}
		return ids;
	}

	/// Draw the aids that mark out the placeholders on a page: the dashed
	/// boundary of each and, on a master page, the name of the area. They
	/// are drawn over the page content, so a later object does not cover
	/// them, and objects on a hidden layer are skipped as ever.
	override renderPlaceholderAids(
		context: CanvasRenderingContext2D,
		data: cool.VectorPrimitivesData,
	): void {
		this._renderer.setSlideBounds(data.slideWidth, data.slideHeight);
		this._renderer.setAuthoredColors(false);
		this._setUpColors(data);
		for (const id of data.order) {
			const obj = data.objects.get(id);
			if (!obj || !obj.aids) continue;
			if (obj.layer !== undefined && this._hiddenLayers.has(obj.layer))
				continue;
			for (const primitive of obj.aids) {
				this._renderer.renderPrimitive(context, primitive);
			}
		}
	}

	/// Request a thumbnail for a preview of the page at the given index of
	/// the page list on screen. Nothing is drawn while the list does not name
	/// the page.
	override requestThumbnail(
		id: cool.PreviewId,
		part: number,
		mode: number,
		maxWidth: number,
		maxHeight: number,
	): void {
		const partId = this.partIdAt(part, mode);
		if (partId === undefined) return;
		const cached = this._cache.get(partId);
		if (cached) this._revalidateIfStale(cached);
		if (cached && this._isDrawable(cached)) {
			this._renderAndFire(id, maxWidth, maxHeight, cached);
			return;
		}

		// The part or the master it names is still on its way, so the preview
		// waits for whichever arrives last.
		let queue = this._pendingPreviews.get(partId);
		if (!queue) {
			queue = [];
			this._pendingPreviews.set(partId, queue);
		}
		// One preview waits once, at the size it last asked for.
		const pending = { id: id, maxWidth: maxWidth, maxHeight: maxHeight };
		const waiting = queue.findIndex((entry) => entry.id === id);
		if (waiting >= 0) queue[waiting] = pending;
		else queue.push(pending);

		if (!cached) this._request(partId, mode);
	}

	/// A master arrived or changed, so every page drawing under it can be
	/// drawn now, and every preview showing such a page is drawn again. Which
	/// pages those are is read off the cache. A preview that was waiting for
	/// the master is drawn by the drain alone.
	private _onMasterArrived(masterPartId: cool.VectorPartGuid): void {
		for (const [partId, data] of this._cache) {
			if (data.masterPartId !== masterPartId) continue;
			const drained = this._drainDrawable(partId);
			this._redrawRenderedPreviews(partId, drained);
		}
	}

	// The parts whose previews draw again in the layouting task planned for them, if one is.
	private _previewPartsToRedraw = new Set<cool.VectorPartGuid>();
	private _previewRedrawPlanned = false;

	/// Re-render every preview already shown for a part against its
	/// current cached data, leaving out the ones named.
	private _redrawRenderedPreviews(
		partId: cool.VectorPartGuid,
		except?: Set<cool.PreviewId>,
	): void {
		const data = this._cache.get(partId);
		if (!data) return;
		for (const [id, info] of this._renderedPreviews) {
			if (info.partId !== partId || except?.has(id)) continue;
			this._renderAndFire(id, info.maxWidth, info.maxHeight, data);
		}
	}

	/// Draw the previews waiting for a part once the part and the master it
	/// names are both cached. Returns the ids of the previews drawn.
	private _drainDrawable(partId: cool.VectorPartGuid): Set<cool.PreviewId> {
		const drawn = new Set<cool.PreviewId>();
		const data = this._cache.get(partId);
		if (!data || !this._isDrawable(data)) return drawn;

		const queue = this._pendingPreviews.get(partId);
		if (!queue) return drawn;
		this._pendingPreviews.delete(partId);

		for (const pending of queue) {
			this._renderAndFire(
				pending.id,
				pending.maxWidth,
				pending.maxHeight,
				data,
			);
			drawn.add(pending.id);
		}
		return drawn;
	}

	/// Render to an offscreen canvas and trigger rendering of the thumbnail.
	private _renderAndFire(
		id: cool.PreviewId,
		maxWidth: number,
		maxHeight: number,
		data: cool.VectorPrimitivesData,
	): void {
		if (data.slideWidth <= 0 || data.slideHeight <= 0) return;
		if (
			this._scenePartsAskedAgain.has(data.partId) &&
			this._renderedPreviews.has(id)
		)
			return;

		this._renderedPreviews.set(id, {
			partId: data.partId,
			mode: data.mode,
			maxWidth: maxWidth,
			maxHeight: maxHeight,
		});

		// The canvas is the preview's CSS size times the exact device pixel ratio, so at a ratio
		// such as 1.25 the thumbnail maps one to one onto the screen pixels.
		const pxW = Math.max(1, Math.round(maxWidth * app.dpiScale));
		const pxH = Math.max(1, Math.round(maxHeight * app.dpiScale));

		const canvas = document.createElement('canvas');
		canvas.width = pxW;
		canvas.height = pxH;
		const context = canvas.getContext('2d');
		if (!context) return;

		// Twips to canvas pixels.
		context.scale(pxW / data.slideWidth, pxH / data.slideHeight);

		// A master page is only ever looked at while it is being edited, so
		// its thumbnail draws the prompt text of an empty placeholder. A slide
		// stands on its own, and its thumbnail leaves the prompts out.
		// a preview is drawn once, so its 3D scenes keep the small picture the engine sent
		const scenePictures = this._renderer.getScenePictures();
		this._renderer.setScenePictures(null);
		try {
			this.renderInto(context, data, {
				editView: data.mode === cool.VectorMode.MasterPages,
			});
		} finally {
			this._renderer.setScenePictures(scenePictures);
		}

		const previewImage = new Image();
		previewImage.width = maxWidth;
		previewImage.height = maxHeight;
		previewImage.src = canvas.toDataURL('image/png');

		// The image shows the page with this id, at the index the page list on
		// screen gives it now, or -1 when that list does not hold the page.
		app.map.fire('tilepreview', {
			tile: previewImage,
			id: id,
			width: maxWidth,
			height: maxHeight,
			part: data.partId,
			partIndex: this._indexOf(data.partId, data.mode),
			mode: data.mode,
			docType: this._docLayer._docType,
		});
	}

	/// Redraw what is on screen in the view's current theme, the previews too.
	override refreshTheme(): void {
		for (const [id, info] of this._renderedPreviews) {
			const data = this._cache.get(info.partId);
			if (data) this._renderAndFire(id, info.maxWidth, info.maxHeight, data);
		}
		super.refreshTheme();
	}

	/// Draw again the previews already shown of the parts with 3D scenes.
	protected override _redrawScenePreviews(): void {
		this._scenePartsAskedAgain.clear();
		for (const [id, info] of this._renderedPreviews) {
			const data = this._cache.get(info.partId);
			if (data && this._holdsScenes(data))
				this._renderAndFire(id, info.maxWidth, info.maxHeight, data);
		}
	}

	protected override _keepScenePreviewsUntilPartsCome(): void {
		for (const [partId, data] of this._cache)
			if (this._holdsScenes(data)) this._scenePartsAskedAgain.add(partId);
	}

	/// Drop all cached data for all parts, and the previews drawn from them.
	override discardAllCache(): void {
		this._pendingPreviews.clear();
		this._renderedPreviews.clear();
		this._scenePartsAskedAgain.clear();
		super.discardAllCache();
	}

	/// The master page of a slide is named by its page entry.
	protected override _takePageEntry(
		data: cool.VectorPrimitivesData,
		objects: cool.SlideObject[],
	): void {
		const page = VectorPartManagerBase.pageEntryOf(objects);
		if (page) this._takeMasterReference(data, page);
	}

	/*
		A preview already shown for the page is drawn again from the new content. This is how a
		client that asked for its cached pages again after being away gets fresh thumbnails. A
		preview that was waiting for a whole part is drawn by the drain alone.
	*/
	protected override _partArrived(
		data: cool.VectorPrimitivesData,
		whole: boolean,
	): void {
		const partId = data.partId;
		if (whole) {
			this._scenePartsAskedAgain.delete(partId);
			const drained = this._drainDrawable(partId);
			if (this._isDrawable(data)) this._redrawRenderedPreviews(partId, drained);
		} else this._redrawRenderedPreviews(partId);
		if (data.mode === cool.VectorMode.MasterPages)
			this._onMasterArrived(partId);
	}

	/// The previews waiting for the part are drawn from what the cache holds.
	protected override _partKept(partId: cool.VectorPartGuid): void {
		this._drainDrawable(partId);
	}

	/// The previews queued for a part that is not there are dropped.
	protected override _partMissing(partId: cool.VectorPartGuid): void {
		this._pendingPreviews.delete(partId);
	}

	/*
		Every preview is drawn again once for all the pictures that load at the same moment, as
		the pictures of many controls come in together.
	*/
	protected override _onPictureReady(): void {
		super._onPictureReady();
		const parts = new Set<cool.VectorPartGuid>();
		for (const info of this._renderedPreviews.values()) parts.add(info.partId);
		this._redrawPartsUsing(parts);
	}

	/*
		Draw the previews of the parts again, with the pages under a master among them, as a page
		draws the objects of its master too. They draw once in a layouting task, however many
		bitmaps and fonts come in at the same moment, as the ones of a master do.
	*/
	protected override _redrawPartsUsing(
		parts: Set<cool.VectorPartGuid> | undefined,
	): void {
		if (!parts) return;
		for (const partId of parts) {
			this._previewPartsToRedraw.add(partId);
			for (const [pageId, data] of this._cache) {
				if (data.masterPartId === partId)
					this._previewPartsToRedraw.add(pageId);
			}
		}
		if (this._previewRedrawPlanned || this._previewPartsToRedraw.size === 0)
			return;
		this._previewRedrawPlanned = true;
		app.layoutingService.appendLayoutingTask(() => {
			this._previewRedrawPlanned = false;
			const pending = this._previewPartsToRedraw;
			this._previewPartsToRedraw = new Set();
			for (const partId of pending) this._redrawRenderedPreviews(partId);
		});
	}
}
