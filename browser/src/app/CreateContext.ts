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

/*
	Creating an object by dragging out its box, as the office does: an object chosen to be added
	is not put in the middle of the slide, it puts one into this mode. A press sets one corner of
	the box and the drag sets its size; letting go asks the engine for the object in that
	rectangle, and the mode is over. Escape, a command or a press anywhere else end the mode
	without an object; what a click without a drag does is the kind's own.

	Before the press lines across the view mark where the drag would begin, snapped as the drag
	snaps, with its place beside them; during the drag the frame of the object is drawn with its
	size beside it. As in the office, Shift makes the box as wide as high, Alt drags it from its
	middle, and Ctrl turns the snap over.

	This is what every kind made by a box shares; a kind of object says the rest in a class of its
	own.
*/
abstract class ClassicCreateContext implements InteractionMode {
	/// The command that makes the object, without its .uno: prefix, as BasicShapes.rectangle.
	protected shape: string;
	/// The part the mode was entered on; it ends when another one is shown.
	private part: number;
	/// Where the mouse stands snapped, in twips, while no drag runs; null off the page.
	protected hover: cool.Point | null = null;
	/// The corner the drag began at, snapped, in twips; null while no drag runs.
	private from: cool.Point | null = null;
	/// Where the press was, in twips, as it came, not snapped.
	private pressedAt: cool.Point | null = null;
	/// The rectangle of the drag, in twips, as the shape would get it.
	private box: cool.Range2D | null = null;
	/// The rectangle sent to the engine, drawn until the engine's answer brings the object.
	protected sent: cool.Range2D | null = null;
	private sentWait: ReturnType<typeof setTimeout> | null = null;
	/// What is found to snap to, drawn as lines.
	private snap: SelectionSnap = new SelectionSnap();
	/// A press anywhere outside the page ends the mode, except on the buttons that finish it.
	private pressedOutside: (event: PointerEvent) => void;
	/// Where the mouse was last, in twips, as it came, and whether the button was down.
	private lastAt: cool.Point | null = null;
	private lastPressed: boolean = false;

	/// The least size a drag gives, in CSS pixels; a smaller one is a click.
	private static readonly leastSize: number = 3;

	/// How long the frame sent stays drawn when no answer brings the object, in milliseconds.
	protected static readonly longestWait: number = 5000;

	/// Whether the answers of the engine are followed, which they are once.
	private static listening: boolean = false;

	constructor(shape: string) {
		this.shape = shape;
		this.part = app.map._docLayer._selectedPart;
		this.pressedOutside = (event: PointerEvent) => {
			const target = event.target;
			if (target === document.getElementById('document-canvas')) return;
			// a click on the bar of the mode, or on a button that offers the kind, is left to the
			// button, which finishes the mode or leaves it
			if (target instanceof Element && target.closest(this.finishers())) return;
			Interaction.leaveMode();
		};
		document.addEventListener('pointerdown', this.pressedOutside, true);
	}

	/// Whether that command can be created by a drag here, as one of the kinds there is a class
	/// for.
	public static canCreate(shape: string): boolean {
		return (
			(ClassicShapeCreateContext.makes(shape) ||
				ClassicTextCreateContext.makes(shape) ||
				ClassicLineCreateContext.makes(shape) ||
				ClassicConnectorCreateContext.makes(shape) ||
				ClassicPathCreateContext.makes(shape) ||
				(ClassicFormControlCreateContext.makes(shape) &&
					app.map.isFormControlDesignMode())) &&
			RenderGeometrySection.answersPointer() &&
			app.map.isEditMode()
		);
	}

	/// The command of a text box, which is made by a drag too, or by a click.
	public static readonly text: string = 'Text';

	/// Enters the mode for that command, with the class of its kind.
	public static start(shape: string): void {
		const mode =
			ClassicTextCreateContext.makes(shape) ?
				new ClassicTextCreateContext(shape)
			: ClassicLineCreateContext.makes(shape) ?
				new ClassicLineCreateContext(shape)
			: ClassicConnectorCreateContext.makes(shape) ?
				new ClassicConnectorCreateContext(shape)
			: ClassicPathCreateContext.makes(shape) ?
				new ClassicPathCreateContext(shape)
			: ClassicFormControlCreateContext.makes(shape) ?
				new ClassicFormControlCreateContext(shape)
			:	new ClassicShapeCreateContext(shape);
		ClassicCreateContext.startWith(mode);
	}

	/// Enters that mode.
	protected static startWith(mode: ClassicCreateContext): void {
		ClassicCreateContext.listen();
		Interaction.enterMode(mode);
		mode.started();
		mode.showTheButton(true);
	}

	/// The commands of the toolbar buttons whose menus offer the kind; empty where none does.
	protected offeredBy(): string[] {
		return [];
	}

	/*
		While a mode is on, the command of a button that offers its kind comes from a press of that
		button, which shows pressed. The command finishes the mode, as a press turns a switch off.
		Answers whether it finished the mode.
	*/
	public static finishedBy(command: string): boolean {
		const mode = Interaction.modeOn();
		if (!(mode instanceof ClassicCreateContext)) return false;
		if (mode.offeredBy().indexOf(command) < 0) return false;
		mode.finish();
		return true;
	}

	/// The elements whose click finishes the mode, as a selector: the bar of the mode with its
	/// buttons, and the buttons that offer the kind, whose classes are named from their commands.
	private finishers(): string {
		return ['#' + InteractionModeBar.id]
			.concat(
				this.offeredBy().map(
					(command: string) => '.uno' + command.substring('.uno:'.length),
				),
			)
			.join(', ');
	}

	/*
		The buttons that offer the kind are shown pressed while the mode is on, as a switch is, so
		it is clear that the mode is on before the mouse reaches the page. The mode is the
		client's own, so the client reports the state of those buttons.
	*/
	private showTheButton(on: boolean): void {
		for (const command of this.offeredBy())
			app.map.fire('commandstatechanged', {
				commandName: command,
				state: on ? 'true' : 'false',
			});
	}

	/// Follows the answers of the engine, so the frame sent goes once the object is drawn.
	private static listen(): void {
		if (ClassicCreateContext.listening) return;
		ClassicCreateContext.listening = true;
		RenderManager.onVectorChanged(() => ClassicCreateContext.answered());
	}

	// What a kind of object says of itself.

	/// The mode was entered; nothing more for most kinds.
	public started(): void {
		// Most kinds need nothing from the engine before the drag.
	}

	/// The pointer over the page while the mode is on.
	public abstract pointer(): string;

	/// A click without a drag at that point, snapped, and where it was as it came. Answers
	/// whether it was taken; one that was not ends the mode, as for most kinds.
	protected clicked(_at: cool.Point, _pressedAt: cool.Point): boolean {
		return false;
	}

	/// Whether the box is as wide as high without Shift.
	protected asWideAsHighByItself(): boolean {
		return false;
	}

	/// The arguments the command takes besides the rectangle.
	protected moreArguments(): { [name: string]: { type: string; value: any } } {
		return {};
	}

	/// The rectangle a drag from that corner to that point gives, with Shift and Alt.
	protected dragTo(
		from: cool.Point,
		to: cool.Point,
		modifier: number,
	): cool.Range2D | null {
		return this.boxTo(from, to, modifier);
	}

	/// Whether that rectangle is large enough for an object; a smaller one is a click.
	protected largeEnough(box: cool.Range2D, least: number): boolean {
		return box.width >= least && box.height >= least;
	}

	/// The arguments that place the object, the rectangle in twips.
	protected placeArguments(box: cool.Range2D): {
		[name: string]: { type: string; value: any };
	} {
		const place = ClassicCreateContext.inTheEngine(box);
		return {
			X: ClassicCreateContext.twipsArgument(place.minX),
			Y: ClassicCreateContext.twipsArgument(place.minY),
			Width: ClassicCreateContext.twipsArgument(place.width),
			Height: ClassicCreateContext.twipsArgument(place.height),
		};
	}

	/// The rectangle as the engine reads it, see pointInTheEngine().
	protected static inTheEngine(box: cool.Range2D): cool.Range2D {
		return cool.Range2D.fromPoints([
			ClassicCreateContext.pointInTheEngine(new cool.Point(box.minX, box.minY)),
			ClassicCreateContext.pointInTheEngine(new cool.Point(box.maxX, box.maxY)),
		]);
	}

	/// The point as the engine reads it. A sheet is placed by tile twips here, while Calc reads
	/// print twips, as for a shape moved by its handles; the sign of a right-to-left sheet stays.
	protected static pointInTheEngine(point: cool.Point): cool.Point {
		const sheetGeometry = app.map._docLayer.sheetGeometry;
		if (app.map._docLayer._docType !== 'spreadsheet' || !sheetGeometry)
			return point;
		const sign = point.x < 0 ? -1 : 1;
		const print = sheetGeometry.getPrintTwipsPointFromTile(
			new cool.Point(Math.abs(point.x), point.y),
		);
		return new cool.Point(sign * print.x, print.y);
	}

	/// What is written beside the mouse while it drags, of that size of the drag.
	protected readingOf(size: cool.Point): string {
		return (
			'(' +
			ClassicCreateContext.inTheUnit(size.x) +
			', ' +
			ClassicCreateContext.inTheUnit(size.y) +
			')'
		);
	}

	/// A length in twips as an argument of a command.
	protected static twipsArgument(twips: number): {
		type: string;
		value: string;
	} {
		return { type: 'long', value: String(Math.round(twips)) };
	}

	/// Draws the object as it looks in that rectangle, half see-through while dragged and whole
	/// once sent. Answers whether it could; where not the frame stands in for it.
	protected drawTheObject(
		_context: CanvasRenderingContext2D,
		_box: cool.Range2D,
		_whole: boolean,
	): boolean {
		return false;
	}

	/// The command for the object in that rectangle went out; nothing more for most kinds.
	protected wasSent(_box: cool.Range2D): void {
		// Most kinds wait for the engine's report of the object.
	}

	/// The id given to the object sent, one reserved for this view; undefined where none was at
	/// hand, and the object then takes one of its own.
	protected givenId: number | undefined = undefined;

	/// The argument that gives the object the next id reserved for this view, where one is at
	/// hand.
	protected idArgument(): { [name: string]: { type: string; value: any } } {
		this.givenId = ReservedObjectIds.take();
		return this.givenId === undefined ?
				{}
			:	{ Id: { type: 'unsigned long', value: String(this.givenId) } };
	}

	/*
		Where the object sent was given an id, it is taken as created at once, under that id, which
		is its real one: it is in the part and selected, drawn as those polygons in hairlines in
		that rectangle, filled in that colour under them where one is given, and the engine's
		report of it replaces it. With mapped, its mapping is the one of the unit square onto the
		rectangle, as the engine gives a shape, so it is moved and sized as one before the report.
	*/
	protected standInAsCreated(
		box: cool.Range2D,
		polygons: cool.ObjectPathPolygon[],
		fill?: string,
		mapped: boolean = false,
	): void {
		const id = this.givenId;
		if (id === undefined) return;
		const filled: cool.Primitive[] =
			fill ?
				[
					{
						type: cool.PolyPolygonColorPrimitive.type,
						color: fill,
						path: PathGeometry.asSvg(polygons),
					} as cool.PolyPolygonColorPrimitive,
				]
			:	[];
		this.takeAsCreated({
			id: id,
			x: box.minX,
			y: box.minY,
			width: box.width,
			height: box.height,
			transform:
				mapped ? [box.width, 0, 0, box.height, box.minX, box.minY] : undefined,
			primitives: filled.concat(
				polygons.map(
					(polygon) =>
						({
							type: cool.PolygonHairlinePrimitive.type,
							color: HandleLook.outlineColour,
							path: PathGeometry.asSvg([polygon]),
						}) as cool.PolygonHairlinePrimitive,
				),
			),
		});
	}

	/// The mapping of the box made onto that rectangle.
	protected static mapping(
		made: cool.Range2D,
		box: cool.Range2D,
	): cool.Matrix2D {
		const across = box.width / made.width;
		const down = box.height / made.height;
		return new cool.Matrix2D(
			across,
			0,
			0,
			down,
			box.minX - made.minX * across,
			box.minY - made.minY * down,
		);
	}

	/*
		The entry of an object made in the box made, as created in that rectangle under that id, as
		the engine is to report it: what it draws, its box and its mapping taken onto the
		rectangle. Its own handles and path are left to the engine's report, which brings them
		where they are.
	*/
	protected static entryOnto(
		entry: cool.SlideObject,
		made: cool.Range2D,
		box: cool.Range2D,
		id: number,
	): cool.SlideObject {
		const mapping = ClassicCreateContext.mapping(made, box);
		const transform = cool.Matrix2D.fromArray(entry.transform);
		const at = (x: number, y: number) =>
			new cool.Point(
				mapping.a * x + mapping.c * y + mapping.e,
				mapping.b * x + mapping.d * y + mapping.f,
			);
		const from = at(entry.x ?? 0, entry.y ?? 0);
		const to = at(
			(entry.x ?? 0) + (entry.width ?? 0),
			(entry.y ?? 0) + (entry.height ?? 0),
		);
		return {
			...entry,
			id: id,
			x: from.x,
			y: from.y,
			width: to.x - from.x,
			height: to.y - from.y,
			transform: transform ? transform.then(mapping).toArray() : undefined,
			primitives: [
				{
					type: cool.TransformPrimitive.type,
					matrix: mapping.toArray(),
					children: entry.primitives ?? [],
				} as cool.TransformPrimitive,
			],
			handles: undefined,
			path: undefined,
		};
	}

	/*
		Begins this view's edit of the object with that id, made here, from that entry of its edit:
		the entry goes into the part, as the engine reports an edit it begins, and the caret to the
		start of its text. Where the engine never makes the object, the edit goes with it.
	*/
	protected static beginTheEdit(
		partId: cool.VectorPartGuid,
		id: number,
		edit: cool.SlideObject,
	): boolean {
		return (
			RenderManager.addProvisionalObject(
				partId,
				edit,
				ClassicCreateContext.longestWait,
				() => ClassicCreateContext.editNotMade(id),
			) && RenderManager.beginLocalTextEdit(partId, edit.id as number)
		);
	}

	/// The edit of an object the engine never made ends with it.
	private static editNotMade(id: number): void {
		const cursor = app.file.textCursor;
		if (!cursor.visible || cursor.object !== id) return;
		(
			app.map._docLayer as unknown as cool.CanvasTileLayerInterface
		)._setCursorVisible(false);
	}

	/*
		A copy of that part of a look moved by across and down, in twips, with its text that much
		wider: the box, the mapping and the places of what it draws move, and the room of its lines
		grows with the width. With byAlignment a centred run moves on by half of what its line grew,
		and one aligned to the right by all of it, as the engine places them in a text area that
		grew by that much. A mapping moves what it holds along, which is not moved again.
	*/
	protected static moved(
		node: any,
		across: number,
		down: number,
		wider: number,
		byAlignment: boolean = true,
	): any {
		if (Array.isArray(node))
			return node.map((one) =>
				ClassicCreateContext.moved(one, across, down, wider, byAlignment),
			);
		if (!node || typeof node !== 'object') return node;
		const aligned =
			!byAlignment ? 0
			: node.align === 'center' ? wider / 2
			: node.align === 'right' ? wider
			: 0;
		const copy: any = {};
		for (const key in node) {
			const value = node[key];
			if ((key === 'matrix' || key === 'transform') && Array.isArray(value)) {
				copy[key] = value.slice();
				copy[key][4] += across + aligned;
				copy[key][5] += down;
			} else if (key === 'bounds' && Array.isArray(value) && value.length === 4)
				copy[key] = [
					value[0] + across,
					value[1] + down,
					value[2] + across,
					value[3] + down,
				];
			else if (key === 'x' && typeof value === 'number')
				copy[key] = value + across;
			else if (key === 'y' && typeof value === 'number')
				copy[key] = value + down;
			else if (
				(key === 'textAreaWidth' || key === 'lineWidth') &&
				typeof value === 'number'
			)
				copy[key] = value + wider;
			else if (key === 'children' && node.type === cool.TransformPrimitive.type)
				copy[key] = value;
			else
				copy[key] = ClassicCreateContext.moved(
					value,
					across,
					down,
					wider,
					byAlignment,
				);
		}
		return copy;
	}

	/// Takes that object as created, in the part and selected, until the engine's report of it
	/// replaces it. With markedByTheEngine the engine has selected the object itself and is not
	/// told.
	protected takeAsCreated(
		created: cool.SlideObject,
		markedByTheEngine: boolean = false,
	): void {
		const part = RenderGeometrySection.currentPart();
		if (
			created.id !== undefined &&
			part &&
			RenderManager.addProvisionalObject(
				part.partId,
				created,
				ClassicCreateContext.longestWait,
			)
		) {
			this.forgetTheSent();
			if (markedByTheEngine) GraphicSelection.selectAndShowHere([created.id]);
			else GraphicSelection.selectAndShow([created.id]);
		}
	}

	/// Whether the right button is the mode's; for most kinds it opens the menu as anywhere.
	takesTheRightButton(): boolean {
		return false;
	}

	rightDown(_at: cool.Point, _modifier: number): void {
		// The right button is not taken by most kinds.
	}

	rightUp(_at: cool.Point, _modifier: number): void {
		// The right button is not taken by most kinds.
	}

	/// The frame waiting for the engine, of the mode last on.
	private static waiting: ClassicCreateContext | null = null;

	private static answered(): void {
		const waiting = ClassicCreateContext.waiting;
		if (!waiting) return;
		waiting.forgetTheSent();
	}

	protected forgetTheSent(): void {
		if (this.sentWait !== null) app.timerRegistry.clearTimeout(this.sentWait);
		this.sentWait = null;
		this.sent = null;
		if (ClassicCreateContext.waiting === this)
			ClassicCreateContext.waiting = null;
		InteractionModeSection.follow();
	}

	// the context under the mode, where the selection stands
	private under(): InteractionContext {
		return Interaction.contextAt(
			Interaction.placeOf(GraphicSelection.selectedObjectIDs),
		);
	}

	// a length in CSS pixels, in twips
	protected static twips(cssPixels: number): number {
		return cssPixels * app.dpiScale * app.pixelsToTwips;
	}

	/// Whether the last snap was to the grid, where every point snaps.
	private snappedToTheGrid: boolean = false;

	/// Where the mouse at that point places the drag; for most kinds the point snapped.
	protected placeOf(at: cool.Point, modifier: number): cool.Point {
		return this.snapped(at, modifier);
	}

	/// What a kind draws besides the object and the readings; nothing for most kinds.
	protected drawMore(_context: CanvasRenderingContext2D): void {
		// Most kinds draw nothing more.
	}

	/// That point of the page snapped as the drag snaps, to the grid or to the other objects.
	protected snapped(at: cool.Point, modifier: number): cool.Point {
		const point = new cool.SimplePoint(at.x, at.y);
		const turnedOver =
			(modifier & (app.UNOModifier.CTRL | app.UNOModifier.CTRLMAC)) !== 0;
		const gridOn = PageGridSettings.snapsToGrid();
		this.snappedToTheGrid = gridOn !== turnedOver;
		this.snap.look([0, 0], [point.pX, point.pY], [0, 0], turnedOver);
		if (!this.snap.found()) return at;
		const corner = this.snap.corner(point.pX, point.pY);
		const snapped = cool.SimplePoint.fromCorePixels(corner);
		return new cool.Point(snapped.x, snapped.y);
	}

	/// The rectangle from the corner the drag began at to that point, with Shift and Alt.
	private boxTo(
		from: cool.Point,
		to: cool.Point,
		modifier: number,
	): cool.Range2D | null {
		let width = to.x - from.x;
		let height = to.y - from.y;
		// as in the office, Shift makes a shape as wide as high, and lets one that is made so
		// be dragged out freely
		const shift = (modifier & app.UNOModifier.SHIFT) !== 0;
		if (this.asWideAsHighByItself() !== shift) {
			const side = Math.max(Math.abs(width), Math.abs(height));
			width = width < 0 ? -side : side;
			height = height < 0 ? -side : side;
		}
		// with Alt the drag began at the middle of the shape
		const fromMiddle = (modifier & app.UNOModifier.ALT) !== 0;
		const x1 = fromMiddle ? from.x - width : from.x;
		const y1 = fromMiddle ? from.y - height : from.y;
		return cool.Range2D.fromPoints([
			new cool.Point(x1, y1),
			new cool.Point(from.x + width, from.y + height),
		]);
	}

	// the size of the drag as it goes, which is negative towards the upper left
	private signedSize: cool.Point | null = null;

	mouseAt(at: cool.Point, modifier: number, pressed: boolean): void {
		if (this.leftThePart()) return;
		this.lastAt = at;
		this.lastPressed = pressed;
		const point = this.placeOf(at, modifier);
		if (!pressed || !this.from) {
			this.hover = point;
			return;
		}
		this.box = this.dragTo(this.from, point, modifier);
		this.signedSize = new cool.Point(
			point.x - this.from.x,
			point.y - this.from.y,
		);
	}

	mouseDown(at: cool.Point, modifier: number): void {
		if (this.leftThePart()) return;
		this.from = this.placeOf(at, modifier);
		this.pressedAt = at;
		this.hover = null;
		this.box = null;
		this.signedSize = null;
	}

	mouseUp(at: cool.Point, modifier: number, dragged: boolean): void {
		if (!this.from) return;
		this.mouseAt(at, modifier, true);
		const box = this.box;
		const least = ClassicCreateContext.twips(ClassicCreateContext.leastSize);
		// a click, or a drag too small for an object, is the kind's own, or ends the mode
		if (!dragged || !box || !this.largeEnough(box, least)) {
			if (!this.clicked(this.from, this.pressedAt ?? this.from))
				Interaction.leaveMode();
			return;
		}
		this.send(box);
	}

	dragCancelled(): void {
		Interaction.leaveMode();
	}

	mouseLeft(): void {
		this.hover = null;
		this.snap.forget();
	}

	/*
		Asks the engine for the object in that rectangle and ends the mode. The mode is left first,
		so the command that goes out does not end it again. The frame stays drawn until the
		engine's answer brings the object.
	*/
	protected send(box: cool.Range2D): void {
		this.sent = box;
		ClassicCreateContext.waiting = this;
		this.sentWait = app.timerRegistry.setTimeout(
			'createdshapeanswer',
			() => this.forgetTheSent(),
			ClassicCreateContext.longestWait,
		);
		Interaction.leaveMode();
		app.map.sendUnoCommand(this.command(), {
			...this.placeArguments(box),
			...this.moreArguments(),
		});
		this.wasSent(box);
	}

	/// The command that makes the object, with the place and the arguments of its kind: the
	/// command of the mode for most kinds.
	protected command(): string {
		return '.uno:' + this.shape;
	}

	/// Ends the mode where another part is shown than the one it was entered on.
	private leftThePart(): boolean {
		if (app.map._docLayer._selectedPart === this.part) return false;
		Interaction.leaveMode();
		return true;
	}

	stillDraws(): boolean {
		return this.sent !== null;
	}

	ended(): void {
		document.removeEventListener('pointerdown', this.pressedOutside, true);
		this.showTheButton(false);
		this.lastAt = null;
		this.from = null;
		this.box = null;
		this.hover = null;
		this.snap.forget();
	}

	/*
		The length in the unit the sidebar measures positions and sizes in: inches where the
		ruler says so or the language is American English, centimetres otherwise.
	*/
	public static inTheUnit(twips: number): string {
		const ruler = app.map.stateChangeHandler.getItemValue(
			'.uno:LeftRightParaMargin',
		);
		const unit =
			ruler && typeof ruler === 'object' && ruler.unit ? ruler.unit
			: (window.coolParams?.get('lang') || navigator.language) === 'en-US' ?
				'inch'
			:	'cm';
		if (unit === 'inch') return (twips / 1440).toFixed(2) + '"';
		if (unit === 'mm') return (twips / 56.7).toFixed(1) + ' mm';
		return (twips / 567).toFixed(2) + ' cm';
	}

	/*
		Writes a reading beside that point of the canvas, as the turn angle is: below and to the
		right of it, or to the left and above where the drag goes that way, so it stays outside
		the frame.
	*/
	private static writeAt(
		context: CanvasRenderingContext2D,
		text: string,
		at: cool.SimplePoint,
		toTheLeft: boolean,
		above: boolean,
	): void {
		const scale = app.dpiScale;
		const x = at.vX + (toTheLeft ? -8 : 16) * scale;
		const y = at.vY + (above ? -8 : 24) * scale;
		context.font = Math.round(11 * scale) + 'px sans-serif';
		context.textAlign = toTheLeft ? 'right' : 'left';
		context.textBaseline = above ? 'bottom' : 'middle';
		context.strokeStyle = '#FFFFFF';
		context.lineWidth = 3;
		context.strokeText(text, x, y);
		context.fillStyle = HandleLook.outlineColour;
		context.fillText(text, x, y);
	}

	draw(section: CanvasSectionObject): void {
		const context = section.context;
		context.save();
		context.setTransform(1, 0, 0, 1, 0, 0);

		// the object as it looks where its kind can tell, the frame of it otherwise
		const frame = this.box ?? this.sent;
		if (frame && !this.drawTheObject(context, frame, !this.box)) {
			const from = new cool.SimplePoint(frame.minX, frame.minY);
			const to = new cool.SimplePoint(frame.maxX, frame.maxY);
			context.strokeStyle = HandleLook.outlineOfADrag;
			context.lineWidth = 1;
			context.strokeRect(
				Math.round(from.vX) + 0.5,
				Math.round(from.vY) + 0.5,
				Math.round(to.vX - from.vX),
				Math.round(to.vY - from.vY),
			);
		}

		if (this.box && this.from && this.signedSize) {
			// the size beside the corner the mouse holds
			const corner = new cool.SimplePoint(
				this.from.x + this.signedSize.x,
				this.from.y + this.signedSize.y,
			);
			ClassicCreateContext.writeAt(
				context,
				this.readingOf(this.signedSize),
				corner,
				this.signedSize.x < 0,
				this.signedSize.y < 0,
			);
		} else if (this.hover && !this.sent) {
			// lines across the whole view through where the drag would begin, with its place above
			// and to the left; they have a light edge, so they show on any page and object
			const at = new cool.SimplePoint(this.hover.x, this.hover.y);
			const x = Math.round(at.vX) + 0.5;
			const y = Math.round(at.vY) + 0.5;
			const canvas = context.canvas;
			// the line of an axis that met an edge of another object takes the colour of the lines
			// a snap shows; on the grid every point snaps, so that says nothing there
			if (!HelperLineStyles.smartGuidesStyle) HelperLineStyles.initiate();
			const snappedAt = this.snappedToTheGrid ? [null, null] : this.snap.at();
			const across = (
				fromX: number,
				fromY: number,
				toX: number,
				toY: number,
			) => {
				context.beginPath();
				context.moveTo(fromX, fromY);
				context.lineTo(toX, toY);
			};
			const line = (snapped: boolean, draw: () => void) => {
				draw();
				context.strokeStyle = '#FFFFFF';
				context.lineWidth = 3;
				context.stroke();
				draw();
				context.strokeStyle =
					snapped ?
						HelperLineStyles.smartGuidesStyle
					:	HandleLook.outlineOfADrag;
				context.lineWidth = 1;
				context.stroke();
			};
			line(snappedAt[1] !== null, () => across(0, y, canvas.width, y));
			line(snappedAt[0] !== null, () => across(x, 0, x, canvas.height));
			ClassicCreateContext.writeAt(
				context,
				'(' +
					ClassicCreateContext.inTheUnit(this.hover.x) +
					', ' +
					ClassicCreateContext.inTheUnit(this.hover.y) +
					')',
				at,
				true,
				true,
			);
		}
		this.drawMore(context);
		context.restore();
	}

	// What the mode answers of the actions of a context: it takes every press and key itself,
	// and the rest is answered as where the selection stands.

	press(_hit: number | undefined, _modifier: number): boolean {
		return true;
	}
	takesHoldFor(_hit: number, _modifier: number): number | undefined {
		return undefined;
	}
	doublePress(_hit: number | undefined): boolean {
		return true;
	}
	altPress(_hits: number[], _backwards: boolean): boolean {
		return true;
	}
	arrowKey(_towards: cool.Point, _event: KeyboardEvent): boolean {
		return true;
	}
	/*
		Shift, Ctrl and Alt change the drag and the snap at once, also while the mouse stands
		still. Escape ends the mode; any other key ends it too and goes on as it would.
	*/
	keyEvent(event: KeyboardEvent, modifier: number): boolean {
		if (['Shift', 'Control', 'Alt', 'Meta'].indexOf(event.key) >= 0) {
			if (this.lastAt) {
				this.mouseAt(this.lastAt, modifier, this.lastPressed);
				app.sectionContainer?.requestReDraw();
			}
			return true;
		}
		if (event.type !== 'keydown') return true;
		if (event.key === 'Escape') return this.escape();
		Interaction.leaveMode();
		return false;
	}

	escape(): boolean {
		Interaction.leaveMode();
		return true;
	}
	/// Most kinds are made by the drag or the click that ends them, so a mode of one of those ends
	/// with nothing made.
	finish(): void {
		Interaction.leaveMode();
	}
	/// Most kinds are made by one drag, so finishing makes nothing.
	step(): InteractionModeStep {
		return { text: this.whatToDo(), canFinish: false };
	}
	/// What to do to make the object: a drag for most kinds.
	protected whatToDo(): string {
		return _('Drag to draw the shape.');
	}
	enterKey(): boolean {
		return true;
	}
	leaveKey(): boolean {
		return true;
	}
	commandStates(): { [command: string]: boolean } {
		return this.under().commandStates();
	}
	showsGroupBands(): boolean {
		return this.under().showsGroupBands();
	}
	theOnesThatHaveASay(objectIds: number[]): number[] {
		return this.under().theOnesThatHaveASay(objectIds);
	}
	theOnesAChangeNames(objectIds: number[]): number[] {
		return this.under().theOnesAChangeNames(objectIds);
	}
	heldToItsWay(objectIds: number[], by: cool.Point): cool.Point {
		return this.under().heldToItsWay(objectIds, by);
	}
	ungroup(): boolean {
		return true;
	}
	tabKey(_forwards: boolean): boolean {
		return true;
	}
	frameSelects(
		_frame: cool.Range2D,
		_extending: boolean,
	): number[] | undefined {
		return undefined;
	}
	lassoSelects(
		_lasso: cool.Point[],
		_extending: boolean,
	): number[] | undefined {
		return undefined;
	}
	toAnEnd(_first: boolean): boolean {
		return true;
	}
	groupEntered(): void {
		this.under().groupEntered();
	}
	enteredBy(
		selection: number[],
		hits?: number[],
		backwards?: boolean,
	): number[] {
		return this.under().enteredBy(selection, hits, backwards);
	}
	whatIsLeft(selected: number[], groupsAbove: number[]): number[] {
		return this.under().whatIsLeft(selected, groupsAbove);
	}
}

/// How a shape looks in its default size, as the engine made it: the box it was made in, in
/// twips, what it draws, and whether it is as wide as high by itself.
interface ShapeLook {
	box: cool.Range2D;
	primitives: cool.Primitive[];
	asWideAsHigh: boolean;
	// the entry a new shape of it has in the part, but its id
	entry: cool.SlideObject;
	// for a text, the entry of the edit of this view just begun on it, with its text empty
	edit?: cool.SlideObject;
	// for a text, the look of one made by a click, which grows in width too
	grows?: ShapeLook;
}

/// A run of object ids the engine reserved for this view: the first one and how many of them are
/// still free. A count of 0 is an empty set.
interface IdSet {
	first: number;
	count: number;
}

/*
	Object ids the engine reserved for this view, which no other object takes. The client gives
	each shape it creates one of them, so the shape has its real id from the start and nothing has
	to be told again once the engine reports it. We hold two sets, the active one the ids are taken
	from and a reserve. Both are asked for when the slides start to be drawn from objects, and again
	when a mode that creates objects starts where they are not there; when the active one is used
	up, the reserve becomes the active one and a new reserve is asked for.
*/
class ReservedObjectIds {
	/// How many ids the engine is asked for in one set.
	public static setSize: number = 50;

	/// The set the ids are taken from.
	private static active: IdSet = { first: 0, count: 0 };

	/// The set that takes over once the active one is used up.
	private static reserve: IdSet = { first: 0, count: 0 };

	/// How many sets were asked for and have not come yet.
	private static asked: number = 0;

	/// Whether the answers are followed, which they are once.
	private static following: boolean = false;

	/// Asks for as many sets as are empty and not asked for yet.
	public static keepEnough(): void {
		ReservedObjectIds.follow();
		const empty =
			(ReservedObjectIds.active.count === 0 ? 1 : 0) +
			(ReservedObjectIds.reserve.count === 0 ? 1 : 0);
		for (; ReservedObjectIds.asked < empty; ++ReservedObjectIds.asked)
			app.socket.sendMessage(
				'commandvalues command=.uno:ReserveObjectIds?Count=' +
					ReservedObjectIds.setSize,
			);
	}

	/// Takes the next id of the active set, where there is one.
	public static take(): number | undefined {
		ReservedObjectIds.moveTheReserveUp();
		const set = ReservedObjectIds.active;
		const id = set.count > 0 ? set.first : undefined;
		if (id !== undefined) {
			++set.first;
			--set.count;
		}
		ReservedObjectIds.moveTheReserveUp();
		ReservedObjectIds.keepEnough();
		return id;
	}

	// a used up active set is followed by the reserve, so a new set asked for becomes the reserve
	private static moveTheReserveUp(): void {
		if (ReservedObjectIds.active.count > 0) return;
		ReservedObjectIds.active = ReservedObjectIds.reserve;
		ReservedObjectIds.reserve = { first: 0, count: 0 };
	}

	// an answer fills the active set where it is empty, else the reserve
	private static follow(): void {
		if (ReservedObjectIds.following) return;
		ReservedObjectIds.following = true;
		app.map.on('commandvalues', (event: any) => {
			if (event.commandName !== '.uno:ReserveObjectIds') return;
			ReservedObjectIds.asked = Math.max(0, ReservedObjectIds.asked - 1);
			const set: IdSet = {
				first: Number(event.commandValues?.first) || 0,
				count: Number(event.commandValues?.count) || 0,
			};
			if (set.first <= 0 || set.count <= 0) return;
			if (ReservedObjectIds.active.count === 0) ReservedObjectIds.active = set;
			else if (ReservedObjectIds.reserve.count === 0)
				ReservedObjectIds.reserve = set;
		});
	}
}

/*
	The looks of shapes kept in the browser's storage, so they hold over documents and restarts.
	They are kept under the key of the attributes they were made with, which the engine gives and
	which names its build too, for the few keys used last; looks of a key not used for long, or
	kept in another format, are dropped. Where the storage cannot be used, nothing is kept.
*/
class ShapeLookStore {
	/// The name the looks have in the storage.
	private static readonly storageName: string = 'cool-shape-looks';

	/// The format the looks are kept in; looks of another one are dropped.
	private static readonly format: number = 1;

	/// How many keys keep their looks, the ones used last.
	private static readonly keys: number = 4;

	/// When the looks are written next, where they are to be.
	private static writing: ReturnType<typeof setTimeout> | null = null;

	// what the storage holds: the looks by key, the key used last first
	private static read(): { key: string; looks: any }[] {
		try {
			const kept = JSON.parse(
				window.localStorage.getItem(ShapeLookStore.storageName) || 'null',
			);
			if (
				kept &&
				kept.format === ShapeLookStore.format &&
				Array.isArray(kept.keys)
			)
				return kept.keys;
		} catch (error) {
			// a storage that cannot be read or holds no looks keeps none
		}
		return [];
	}

	/// The looks kept under that key.
	public static load(key: string): Map<string, ShapeLook> {
		const looks: Map<string, ShapeLook> = new Map();
		const kept =
			ShapeLookStore.read().find((entry) => entry.key === key)?.looks ?? {};
		for (const shape in kept) {
			const look = ShapeLookStore.lookOf(kept[shape]);
			if (look) looks.set(shape, look);
		}
		return looks;
	}

	// a look as kept, or null for one kept wrong
	private static lookOf(kept: any): ShapeLook | null {
		const box = kept?.box;
		if (!Array.isArray(box) || box.length !== 4) return null;
		if (!Array.isArray(kept.primitives) || !kept.entry) return null;
		const grows = kept.grows ? ShapeLookStore.lookOf(kept.grows) : null;
		return {
			box: new cool.Range2D(box[0], box[1], box[2], box[3]),
			primitives: kept.primitives,
			asWideAsHigh: kept.asWideAsHigh === true,
			entry: kept.entry,
			edit: kept.edit,
			grows: grows ?? undefined,
		};
	}

	// a look as it is kept
	private static keptOf(look: ShapeLook): any {
		return {
			box: [look.box.minX, look.box.minY, look.box.maxX, look.box.maxY],
			primitives: look.primitives,
			asWideAsHigh: look.asWideAsHigh,
			entry: look.entry,
			edit: look.edit,
			grows: look.grows ? ShapeLookStore.keptOf(look.grows) : undefined,
		};
	}

	/// Keeps those looks under that key, a moment later, so a run of looks is written once.
	public static save(key: string, looks: Map<string, ShapeLook>): void {
		if (ShapeLookStore.writing !== null) clearTimeout(ShapeLookStore.writing);
		ShapeLookStore.writing = setTimeout(() => {
			ShapeLookStore.writing = null;
			const written: any = {};
			looks.forEach((look, shape) => {
				written[shape] = ShapeLookStore.keptOf(look);
			});
			const keys = ShapeLookStore.read().filter((entry) => entry.key !== key);
			keys.unshift({ key: key, looks: written });
			try {
				window.localStorage.setItem(
					ShapeLookStore.storageName,
					JSON.stringify({
						format: ShapeLookStore.format,
						keys: keys.slice(0, ShapeLookStore.keys),
					}),
				);
			} catch (error) {
				// a full or blocked storage keeps what it had
			}
		}, 1000);
	}

	/// Forgets all looks kept.
	public static clear(): void {
		if (ShapeLookStore.writing !== null) clearTimeout(ShapeLookStore.writing);
		ShapeLookStore.writing = null;
		try {
			window.localStorage.removeItem(ShapeLookStore.storageName);
		} catch (error) {
			// a blocked storage holds nothing to forget
		}
	}
}

/*
	Creating a shape of the shapes grid by a drag. The library of looks knows how the shape looks
	from before or from a look ahead, or the engine is asked at once; the drag shows it, and the
	frame until it is known. Letting go creates the shape under an id reserved for this view and
	takes it as created at once, selected; the engine's report of it replaces it. Some shapes are
	as wide as high by themselves, and Shift lets those go free, as in the office. A click makes no
	shape.
*/
class ClassicShapeCreateContext extends ClassicCreateContext {
	/// The groups of the shapes grid that make a shape by a drag.
	private static readonly shapeGroups: string[] = [
		'BasicShapes',
		'SymbolShapes',
		'ArrowShapes',
		'StarShapes',
		'CalloutShapes',
		'FlowChartShapes',
	];

	/// Whether that command is one of the shapes grid.
	public static makes(shape: string): boolean {
		return (
			shape.indexOf('.') > 0 &&
			ClassicShapeCreateContext.shapeGroups.indexOf(shape.split('.')[0]) >= 0
		);
	}

	/// The looks of the shapes known so far in this session, by command; a shape looks the same
	/// whenever it is made with the same attributes, so the drag shows it at once where it is
	/// known.
	private static library: Map<string, ShapeLook> = new Map();

	/// The key of the attributes new shapes take, which the engine tells with every look; the
	/// looks in the library are all of this key.
	private static styleKey: string = '';

	/// The shapes created by a drag under the key of the library, or whose looks came from the
	/// storage; only their looks are stored, not those only asked for ahead.
	private static used: Set<string> = new Set();

	/// The shapes whose look was asked for ahead, so each is asked for once.
	private static askedAhead: Set<string> = new Set();

	/// Forgets every look the library holds, so each shape is asked for again.
	public static forgetTheLooks(): void {
		ClassicTextCreateContext.takeTheLook(null);
		ClassicShapeCreateContext.library.clear();
		ClassicShapeCreateContext.used.clear();
		ClassicShapeCreateContext.askedAhead.clear();
	}

	/// The look of that command where the library knows it; where not, it is asked for, once.
	public static knownLook(shape: string): ShapeLook | undefined {
		ClassicShapeCreateContext.followTheGhosts();
		const look = ClassicShapeCreateContext.library.get(shape);
		if (!look && !ClassicShapeCreateContext.askedAhead.has(shape))
			ClassicShapeCreateContext.ask(shape);
		return look;
	}

	/// One of that command was made, so its look is one to keep, also over a restart.
	public static made(shape: string): void {
		ClassicShapeCreateContext.used.add(shape);
		ClassicShapeCreateContext.storeTheUsed();
	}

	/// Stores the looks of the shapes used, where the library keeps looks.
	private static storeTheUsed(): void {
		if (
			!ClassicShapeCreateContext.keeping ||
			ClassicShapeCreateContext.styleKey === ''
		)
			return;
		const looks: Map<string, ShapeLook> = new Map();
		ClassicShapeCreateContext.library.forEach((look, shape) => {
			if (ClassicShapeCreateContext.used.has(shape)) looks.set(shape, look);
		});
		ShapeLookStore.save(ClassicShapeCreateContext.styleKey, looks);
	}

	/// Whether the library keeps the looks; without it every drag asks for its shape.
	private static keeping: boolean = true;

	/// Keeps the looks of shapes from now on, or forgets them, the stored ones too, and keeps none.
	public static keepTheLooks(keep: boolean): void {
		ClassicShapeCreateContext.keeping = keep;
		if (keep) return;
		ClassicShapeCreateContext.forgetTheLooks();
		ShapeLookStore.clear();
	}

	/// Asks the engine for the key of the attributes new shapes take where it is not known yet,
	/// so the looks kept for it are there before the first drag.
	private static learnTheKey(): void {
		ClassicShapeCreateContext.followTheGhosts();
		if (ClassicShapeCreateContext.styleKey === '')
			app.socket.sendMessage('commandvalues command=.uno:ShapeStyleKey');
	}

	/// Whether the answers about shapes are followed, which they are once.
	private static followingTheGhosts: boolean = false;

	/// Takes every answer about a shape into the library, and the one about the shape of the mode
	/// that is on into that mode.
	private static followTheGhosts(): void {
		if (ClassicShapeCreateContext.followingTheGhosts) return;
		ClassicShapeCreateContext.followingTheGhosts = true;
		// the engine tells a changed key by itself as well
		app.map.on('commandstatechanged', (event: any) => {
			if (event.commandName === '.uno:ShapeStyleKey')
				ClassicShapeCreateContext.takeTheKey(event.state);
		});
		app.map.on('commandvalues', (event: any) => {
			if (event.commandName === '.uno:ShapeStyleKey') {
				ClassicShapeCreateContext.takeTheKey(event.commandValues?.styleKey);
				return;
			}
			if (event.commandName !== '.uno:ShapeGhost') return;
			const values = event.commandValues;
			ClassicShapeCreateContext.takeTheKey(values?.styleKey);
			const look = ClassicShapeCreateContext.lookOf(values);
			if (look && ClassicShapeCreateContext.keeping) {
				ClassicShapeCreateContext.library.set(values.shape, look);
				if (ClassicShapeCreateContext.used.has(values.shape))
					ClassicShapeCreateContext.storeTheUsed();
			}
			if (look && values.shape === ClassicCreateContext.text)
				ClassicTextCreateContext.takeTheLook(look);
			const mode = Interaction.modeOn();
			if (mode instanceof ClassicShapeCreateContext) mode.takeTheGhost(values);
		});
	}

	/*
		Where the attributes of new shapes changed, as by a change of the default drawing style,
		the looks kept are not right any more: we take those kept for the new key instead, and the
		shape of a mode that is on is asked for again.
	*/
	private static takeTheKey(key: string | undefined): void {
		if (!key || key === ClassicShapeCreateContext.styleKey) return;
		ClassicShapeCreateContext.styleKey = key;
		ClassicShapeCreateContext.forgetTheLooks();
		if (ClassicShapeCreateContext.keeping) {
			ClassicShapeCreateContext.library = ShapeLookStore.load(key);
			ClassicShapeCreateContext.library.forEach((_look, shape) =>
				ClassicShapeCreateContext.used.add(shape),
			);
		}
		const mode = Interaction.modeOn();
		if (mode instanceof ClassicShapeCreateContext)
			ClassicShapeCreateContext.ask(mode.shape);
	}

	/// Asks the engine how that shape looks.
	private static ask(shape: string): void {
		ClassicShapeCreateContext.askedAhead.add(shape);
		app.socket.sendMessage(
			'commandvalues command=.uno:ShapeGhost?Shape=' +
				encodeURIComponent(shape),
		);
	}

	/// The look an answer about a shape tells, where it tells one.
	private static lookOf(values: any): ShapeLook | null {
		const entry: cool.SlideObject | undefined =
			Array.isArray(values?.objects) ? values.objects[0] : undefined;
		const primitives = entry?.primitives;
		// a dimension line or a connector has no box; it is laid out from its measurement, or
		// its run is worked out from its routing numbers
		const hasABox = values?.width > 0 && values?.height > 0;
		const laidOut = !!entry?.measurement || !!entry?.routing;
		if (!((hasABox || laidOut) && Array.isArray(primitives))) return null;
		const x = values.x ?? 0;
		const y = values.y ?? 0;
		// a text comes with the entry of its edit, and the look of one made by a click
		const edit: cool.SlideObject | undefined = values.objects[1];
		const grows =
			values.grows ? ClassicShapeCreateContext.lookOf(values.grows) : null;
		return {
			box: new cool.Range2D(x, y, x + values.width, y + values.height),
			primitives: primitives,
			asWideAsHigh: values.asWideAsHigh === true,
			entry: { ...(entry as cool.SlideObject), id: undefined },
			edit: edit?.kind === 'texteditoverlay' ? edit : undefined,
			grows: grows ?? undefined,
		};
	}

	/*
		Asks the engine how a shape looks, ahead of its use, where the library does not know it
		yet: when the mouse rests on it in the shapes grid.
	*/
	public static lookAhead(shape: string): void {
		if (
			!ClassicShapeCreateContext.makes(shape) ||
			!RenderGeometrySection.answersPointer() ||
			!ClassicShapeCreateContext.keeping ||
			ClassicShapeCreateContext.library.has(shape) ||
			ClassicShapeCreateContext.askedAhead.has(shape)
		)
			return;
		// the key is asked for the first time shapes are looked at, not on loading
		ClassicShapeCreateContext.learnTheKey();
		ReservedObjectIds.keepEnough();
		ClassicShapeCreateContext.ask(shape);
	}

	/*
		Shows the shape at once where the library knows how it looks, and asks the engine whether
		the attributes of new shapes are still those of the library; else it asks for the look.
	*/
	public started(): void {
		ClassicShapeCreateContext.followTheGhosts();
		ReservedObjectIds.keepEnough();
		const look = ClassicShapeCreateContext.library.get(this.shape);
		if (!look) {
			ClassicShapeCreateContext.ask(this.shape);
			return;
		}
		this.asWideAsHigh = look.asWideAsHigh;
		this.ghost = look;
		app.socket.sendMessage('commandvalues command=.uno:ShapeStyleKey');
	}

	/// The office shows the plain cross while a custom shape is created.
	public pointer(): string {
		return 'crosshair';
	}

	/// How the shape looks in its default size, as the engine made it, and the size it was
	/// made in, in twips; null until the engine or the library told.
	private ghost: ShapeLook | null = null;

	/// Whether the shape is always as wide as high, as the engine makes some.
	private asWideAsHigh: boolean = false;

	protected asWideAsHighByItself(): boolean {
		return this.asWideAsHigh;
	}

	/// Takes the engine's answer about the shape, where it is about this one.
	private takeTheGhost(values: any): void {
		if (!values || values.shape !== this.shape) return;
		const look = ClassicShapeCreateContext.lookOf(values);
		if (look) {
			this.asWideAsHigh = look.asWideAsHigh;
			this.ghost = look;
		}
		app.sectionContainer?.requestReDraw();
	}

	/// The mapping of the box the shape was made in onto that rectangle.
	private mappingOnto(box: cool.Range2D): cool.Matrix2D {
		return ClassicCreateContext.mapping(this.ghost?.box ?? box, box);
	}

	/// The shape as created in that rectangle, as the engine is to report it.
	private createdIn(box: cool.Range2D, id: number): cool.SlideObject | null {
		const look = this.ghost;
		return look ?
				ClassicCreateContext.entryOnto(look.entry, look.box, box, id)
			:	null;
	}

	/*
		Draws the shape as it looks, mapped from the box it was made in onto that rectangle: half
		see-through while it is dragged, as a drag shows what it moves, and whole once it is sent,
		as the shape the engine is making. Answers whether it could.
	*/
	protected drawTheObject(
		context: CanvasRenderingContext2D,
		box: cool.Range2D,
		whole: boolean,
	): boolean {
		const data = RenderGeometrySection.currentPart();
		if (!this.ghost || !data) return false;

		const primitives = this.ghost.primitives;
		const mapping = this.mappingOnto(box);
		Util.ensureValue(app.activeDocument);
		app.activeDocument.activeLayout.drawInTwips(context, () => {
			if (!whole) context.globalAlpha = 0.5;
			RenderManager.renderPrimitives(context, data, [
				{
					type: cool.TransformPrimitive.type,
					matrix: mapping.toArray(),
					children: primitives,
				} as cool.TransformPrimitive,
			]);
		});
		return true;
	}

	/// The id the shape is to take, the next reserved for this view, where one is at hand.
	protected moreArguments(): { [name: string]: { type: string; value: any } } {
		return this.idArgument();
	}

	/*
		Where the shape was given an id and its look is known, the shape is taken as created at
		once, under that id, which is its real one: it is in the part and selected, and the
		engine's report of it replaces it.
	*/
	protected wasSent(box: cool.Range2D): void {
		ClassicShapeCreateContext.made(this.shape);

		const id = this.givenId;
		const created = id === undefined ? null : this.createdIn(box, id);
		if (!created) {
			// a shape whose look is not known yet stands in as its box in hairlines, selected
			// and with its handles, until the engine's report of it comes
			this.standInAsCreated(
				box,
				[
					{
						closed: true,
						points: [
							new cool.Point(box.minX, box.minY),
							new cool.Point(box.maxX, box.minY),
							new cool.Point(box.maxX, box.maxY),
							new cool.Point(box.minX, box.maxY),
						],
					},
				],
				undefined,
				true,
			);
			return;
		}
		this.takeAsCreated(created);
		const part = RenderGeometrySection.currentPart();
		if (this.ghost?.edit && part)
			ClassicShapeCreateContext.madeHere = {
				id: id as number,
				partId: part.partId,
				look: this.ghost,
				box: box,
				madeAt: cool.Matrix2D.fromArray(created.transform),
			};
	}

	/// The shape made here last, with the look and the box it was made from and the mapping it
	/// was taken as created with, whose edit typing begins here; null when there is none.
	private static madeHere: {
		id: number;
		partId: cool.VectorPartGuid;
		look: ShapeLook;
		box: cool.Range2D;
		madeAt: cool.Matrix2D | null;
	} | null = null;

	/*
		Text typed while the shape made here last is selected alone begins its edit here, as
		typing on a selected shape begins it at the engine: from the edit its look tells, mapped
		onto the box the shape stands in now, moved or sized since it was made. A shape turned or
		slanted since is left to the engine. The text goes on to the edit, and the engine begins
		the edit by it as well. Answers whether the edit began; it begins once for a shape.
	*/
	public static beginTheEditByTyping(text: string): boolean {
		const made = ClassicShapeCreateContext.madeHere;
		if (!made || !text || text === '\n' || text === '\r') return false;
		ClassicShapeCreateContext.madeHere = null;

		const selected = GraphicSelection.selectedObjectIDs;
		const part = RenderGeometrySection.currentPart();
		const object = part?.objects.get(made.id);
		const viewId = (
			app.map._docLayer as unknown as cool.CanvasTileLayerInterface
		)._viewId;
		// what was done to the shape since it was made: its mapping now after the one it was
		// made with undone
		const now = cool.Matrix2D.fromArray(object?.transform);
		const since = now ? made.madeAt?.invert()?.then(now) : null;
		if (
			selected.length !== 1 ||
			selected[0] !== made.id ||
			!part ||
			part.partId !== made.partId ||
			!object ||
			!since ||
			// a turned, slanted or mirrored text is laid out by the engine
			Math.abs(since.b) > 1e-6 ||
			Math.abs(since.c) > 1e-6 ||
			since.a <= 0 ||
			since.d <= 0 ||
			viewId === undefined ||
			!made.look.edit ||
			// a shape that holds text since has its edit begun by the engine, from that text
			ClassicShapeCreateContext.firstRunOf(object.primitives) !== undefined
		)
			return false;

		// the text area of a shape grows with the shape, and the text in it keeps its size: the
		// empty text moves to where the mapping takes its place and the middle of its line, and
		// the room of its line grows with the width
		const edit = made.look.edit;
		const from = since.apply(made.box.minX, made.box.minY);
		const to = since.apply(made.box.maxX, made.box.maxY);
		const box = new cool.Range2D(from.x, from.y, to.x, to.y);
		const mapping = ClassicCreateContext.mapping(made.look.box, box);
		const run = ClassicShapeCreateContext.firstRunOf(edit.primitives);
		const x = run?.matrix?.[4] ?? edit.x ?? 0;
		const middle = (edit.y ?? 0) + (edit.height ?? 0) / 2;
		const room = run?.textAreaWidth ?? 0;
		const placed: cool.SlideObject = {
			...ClassicCreateContext.moved(
				edit,
				mapping.a * x + mapping.e - x,
				mapping.d * middle + mapping.f - middle,
				room * (mapping.a - 1),
				false,
			),
			id: cool.textEditEntryId(viewId),
			viewId: viewId,
			parent: made.id,
		};
		return ClassicCreateContext.beginTheEdit(part.partId, made.id, placed);
	}

	/// The first run of text under those primitives, or undefined.
	private static firstRunOf(
		primitives: cool.Primitive[] | undefined,
	): cool.TextSimplePortionPrimitive | undefined {
		for (const primitive of primitives ?? []) {
			if (primitive.type === cool.TextSimplePortionPrimitive.type)
				return primitive as cool.TextSimplePortionPrimitive;
			const below = ClassicShapeCreateContext.firstRunOf(primitive.children);
			if (below) return below;
		}
		return undefined;
	}
}

/*
	Creating a text box, as the office's text tool does: a drag makes one of the dragged width,
	which grows downwards with its text, and a click makes one at that point that grows in width
	as well. Either goes into its text at once. An empty text box draws nothing, so the drag shows
	its frame.
	The engine tells how a new text looks with this view's edit just begun on it. Where that is
	known, the text is made under an id reserved for this view and taken as created at once, in
	its edit, so typing shows before the engine answers; the engine's report replaces it.
*/
class ClassicTextCreateContext extends ClassicCreateContext {
	/// Whether that command makes a text box.
	public static makes(shape: string): boolean {
		return shape === ClassicCreateContext.text;
	}

	/// The room a clicked text box starts with, in CSS pixels, before its text widens it.
	private static readonly room: number = 6;

	/// Whether the text box sent grows in width with its text.
	private grows: boolean = false;

	/// The look of a text the engine told last, or null.
	private static told: ShapeLook | null = null;

	/// Takes the look of a text the engine told, or forgets it with null.
	public static takeTheLook(look: ShapeLook | null): void {
		ClassicTextCreateContext.told = look;
	}

	/// The look of a text where it is known, from the engine or kept from before; where not, it
	/// is asked for. The fonts it names are asked for too, so its text is measured in them.
	private static look(): ShapeLook | undefined {
		const look =
			ClassicTextCreateContext.told ??
			ClassicShapeCreateContext.knownLook(ClassicCreateContext.text);
		if (look?.edit)
			RenderManager.useResourcesOf('textlook', [look.entry, look.edit]);
		return look;
	}

	/// Asks for the look of a text ahead of its use, where it is not known.
	public static lookAhead(): void {
		ClassicTextCreateContext.look();
	}

	/// The look is asked for when the mode starts, so it is there when the text is made.
	public started(): void {
		ReservedObjectIds.keepEnough();
		ClassicTextCreateContext.look();
	}

	/// The office shows its text pointer while a text box is made.
	public pointer(): string {
		// the address is made whole, so it names the same file wherever the pointer is shown
		const image = new URL(
			app.LOUtil.getURL('images/cursors/draw_text.svg'),
			location.href,
		).href;
		return 'url(' + image + ') 8 8, text';
	}

	/// A text box is made by a drag, or by a click.
	protected whatToDo(): string {
		return _('Tap, click or drag where the text goes.');
	}

	// the kinds of object that hold no text of their own: a picture, an embedded object
	private static readonly holdNoText: number[] = [22, 23];

	/*
		A click on an object that holds text edits that text, with the cursor where it was clicked,
		as the office's text tool does: the mode ends and the click goes to the engine there. A
		click anywhere else makes a text box there.
	*/
	protected clicked(at: cool.Point, pressedAt: cool.Point): boolean {
		const hit = RenderGeometrySection.objectIdAt(pressedAt.x, pressedAt.y);
		const kind =
			hit === undefined ? undefined : (
				RenderGeometrySection.objectOf(hit)?.objectKind
			);
		if (
			hit !== undefined &&
			(kind === undefined ||
				ClassicTextCreateContext.holdNoText.indexOf(kind) < 0)
		) {
			Interaction.leaveMode();
			const layer = app.map._docLayer;
			layer._postMouseEvent('buttondown', pressedAt.x, pressedAt.y, 1, 1, 0);
			layer._postMouseEvent('buttonup', pressedAt.x, pressedAt.y, 1, 1, 0);
			return true;
		}

		const room = ClassicCreateContext.twips(ClassicTextCreateContext.room);
		this.grows = true;
		this.send(new cool.Range2D(at.x, at.y, at.x + room, at.y + room));
		return true;
	}

	protected moreArguments(): { [name: string]: { type: string; value: any } } {
		return {
			Grow: { type: 'boolean', value: this.grows },
			...this.idArgument(),
		};
	}

	/// A drag sets the width of a text, which grows down by itself, so a flat one is a drag too.
	protected largeEnough(box: cool.Range2D, least: number): boolean {
		return box.width >= least;
	}

	/// A dragged text is at least as high as one empty line, which it grows to in its edit.
	private placed(box: cool.Range2D): cool.Range2D {
		const look = ClassicTextCreateContext.look();
		if (this.grows || !look || box.height >= look.box.height) return box;
		return new cool.Range2D(
			box.minX,
			box.minY,
			box.maxX,
			box.minY + look.box.height,
		);
	}

	protected placeArguments(box: cool.Range2D): {
		[name: string]: { type: string; value: any };
	} {
		return super.placeArguments(this.placed(box));
	}

	/*
		Where the text was given an id and its look is known, it is taken as created at once, in
		the part and selected, with the entry of this view's edit after it and the caret at its
		start, as the engine begins the edit. A click makes it as large as the look; a drag gives
		it the dragged width. Where the engine never reports it, the edit goes with it.
	*/
	protected wasSent(box: cool.Range2D): void {
		const id = this.givenId;
		const told = ClassicTextCreateContext.look();
		const look = this.grows ? told?.grows : told;
		const part = RenderGeometrySection.currentPart();
		const viewId = (
			app.map._docLayer as unknown as cool.CanvasTileLayerInterface
		)._viewId;
		if (id === undefined || !look?.edit || !part || viewId === undefined)
			return;

		const made = look.box;
		const placed =
			this.grows ?
				new cool.Range2D(
					box.minX,
					box.minY,
					box.minX + made.width,
					box.minY + made.height,
				)
			:	this.placed(box);
		// the engine marks the text it makes and begins its edit
		this.takeAsCreated(
			ClassicCreateContext.entryOnto(look.entry, made, placed, id),
			true,
		);

		// the entry of an edit has the id the engine gives the edits of this view
		const editId = cool.textEditEntryId(viewId);
		const edit: cool.SlideObject = {
			...ClassicCreateContext.moved(
				look.edit,
				placed.minX - made.minX,
				placed.minY - made.minY,
				placed.width - made.width,
			),
			id: editId,
			viewId: viewId,
			parent: id,
		};
		ClassicCreateContext.beginTheEdit(part.partId, id, edit);
	}

	/// Calc makes a text box with its own command.
	protected override command(): string {
		return app.map._docLayer._docType === 'spreadsheet' ?
				'.uno:DrawText'
			:	super.command();
	}
}

/*
	Creating a line with two clicks: the first one sets the start where the button goes down, the
	end follows the mouse, and the next click sets it where the button comes up. A press that
	moves before it comes up is a click too, so a drag draws no line. Shift keeps the line at a
	multiple of 45 degrees, or lets the line at 45 degrees go free, Alt sets the start in the
	middle of the line, and Ctrl turns the snap over.
	Until the engine reports it, the line is drawn plain, without its arrows; the second click
	creates it under an id reserved for this view and takes it as created at once, selected.
*/
class ClassicLineCreateContext extends ClassicCreateContext {
	/// The commands that make a line, from its start to its end.
	private static readonly lines: string[] = [
		'Line',
		'Line_Diagonal',
		'MeasureLine',
		'LineArrowStart',
		'LineArrowEnd',
		'LineArrows',
		'LineArrowCircle',
		'LineCircleArrow',
		'LineArrowSquare',
		'LineSquareArrow',
	];

	/// Whether that command makes a line.
	public static makes(shape: string): boolean {
		return ClassicLineCreateContext.lines.indexOf(shape) >= 0;
	}

	/// The start and the end of the line as drawn, in twips; null before the start is set.
	protected start: cool.Point | null = null;
	protected end: cool.Point | null = null;

	/// Whether a click set the start, so the end follows the mouse with the button up until the
	/// next click sets it.
	private endFollows: boolean = false;

	/// The Lines button offers every kind of line and connector.
	protected offeredBy(): string[] {
		return ['.uno:Line'];
	}

	/// A click that leaves the line too short sets no end, so the end still follows the mouse.
	protected clicked(_at: cool.Point, _pressedAt: cool.Point): boolean {
		return true;
	}

	/// Where the first press went down on the page, as it came; null outside that press.
	private firstPressAt: cool.Point | null = null;

	/// Before the start is set, the lines across the view follow the mouse, and stay where the
	/// first press went down until it comes up. Once the start is set, the end follows the mouse.
	mouseAt(at: cool.Point, modifier: number, _pressed: boolean): void {
		if (!this.endFollows && this.firstPressAt) return;
		super.mouseAt(at, modifier, this.endFollows);
	}

	/// The press of the second click moves the end to it; the first press only marks its place.
	mouseDown(at: cool.Point, modifier: number): void {
		this.mouseAt(at, modifier, true);
		if (!this.endFollows) this.firstPressAt = at;
	}

	/*
		The first click sets the start where it went down, wherever it came up. The second one
		sets the end where it comes up and creates the line, which ends the mode. The press of
		that click ends with the mode, and so does the double click the browser may report after
		it, so the line made stays selected as it is.
	*/
	mouseUp(at: cool.Point, modifier: number, _dragged: boolean): void {
		if (!this.endFollows) {
			const start = this.firstPressAt ?? at;
			this.firstPressAt = null;
			this.setTheStart(start, at, modifier);
			return;
		}
		super.mouseUp(at, modifier, true);
		if (Interaction.modeOn() === this) return;
		app.sectionContainer?.cancelPress();
		InteractionModeSection.passOverTheDoubleClick();
	}

	/// Sets the start at that place, and the end follows the mouse from where it is now.
	private setTheStart(
		start: cool.Point,
		mouse: cool.Point,
		modifier: number,
	): void {
		super.mouseDown(start, modifier);
		// the mode is over where another part is shown than the one it was entered on
		if (Interaction.modeOn() !== this) return;
		this.startWasSet();
		this.endFollows = true;
		this.mouseAt(mouse, modifier, false);
	}

	/// The start was set where the mouse is; nothing more for a plain line.
	protected startWasSet(): void {
		// A plain line keeps nothing of the place of its start.
	}

	/// The look of a dimension line is asked for at once, where it is not known yet.
	public started(): void {
		ReservedObjectIds.keepEnough();
		if (this.shape === ClassicLineCreateContext.measureLine)
			ClassicShapeCreateContext.knownLook(this.shape);
	}

	/// The office shows the plain cross while a line is created.
	public pointer(): string {
		return 'crosshair';
	}

	/// The line is made by its second click, so finishing makes nothing.
	step(): InteractionModeStep {
		return {
			text: this.endFollows ? this.whereItEnds() : this.whereItStarts(),
			canFinish: false,
		};
	}

	protected whereItStarts(): string {
		return _('Tap or click where the line starts.');
	}

	protected whereItEnds(): string {
		return _('Tap or click where the line ends.');
	}

	/// The line from its start to that point, and the rectangle around it.
	protected dragTo(
		from: cool.Point,
		to: cool.Point,
		modifier: number,
	): cool.Range2D | null {
		// as in the office, Shift turns the line to the nearest multiple of 45 degrees; the line at
		// 45 degrees keeps to those by itself, and Shift lets it go free
		const shift = (modifier & app.UNOModifier.SHIFT) !== 0;
		const held =
			shift !== (this.shape === 'Line_Diagonal') ?
				PathGeometry.inStepsOfFortyFiveDegrees(from, to)
			:	to;
		const x = held.x - from.x;
		const y = held.y - from.y;
		this.end = new cool.Point(from.x + x, from.y + y);
		// with Alt the start set is the middle of the line
		this.start =
			(modifier & app.UNOModifier.ALT) !== 0 ?
				new cool.Point(from.x - x, from.y - y)
			:	from;
		return cool.Range2D.fromPoints([this.start, this.end]);
	}

	/// A line is long enough where its length is, whatever its direction.
	protected largeEnough(_box: cool.Range2D, least: number): boolean {
		return (
			!!this.start &&
			!!this.end &&
			Math.hypot(this.end.x - this.start.x, this.end.y - this.start.y) >= least
		);
	}

	protected placeArguments(_box: cool.Range2D): {
		[name: string]: { type: string; value: any };
	} {
		const from = this.start ?? new cool.Point(0, 0);
		const start = ClassicCreateContext.pointInTheEngine(from);
		const end = ClassicCreateContext.pointInTheEngine(this.end ?? from);
		return {
			StartX: ClassicCreateContext.twipsArgument(start.x),
			StartY: ClassicCreateContext.twipsArgument(start.y),
			EndX: ClassicCreateContext.twipsArgument(end.x),
			EndY: ClassicCreateContext.twipsArgument(end.y),
		};
	}

	/// The id the line is to take, the next reserved for this view, where one is at hand.
	protected moreArguments(): { [name: string]: { type: string; value: any } } {
		return this.idArgument();
	}

	/// The length of the line and its angle, counted upwards from the right as the office does.
	protected readingOf(_size: cool.Point): string {
		if (!this.start || !this.end) return '';
		// a dimension line shows the value it will write
		const value = this.measured()?.value;
		if (value) return value;
		const x = this.end.x - this.start.x;
		const y = this.end.y - this.start.y;
		const degrees = (-Math.atan2(y, x) * 180) / Math.PI;
		return (
			ClassicCreateContext.inTheUnit(Math.hypot(x, y)) +
			', ' +
			((degrees + 360) % 360).toFixed(1) +
			ClassicLineCreateContext.degreeSign
		);
	}

	/// The sign after an angle in degrees.
	private static readonly degreeSign: string = String.fromCharCode(0xb0);

	/// The command of the dimension line, whose look the engine tells.
	private static readonly measureLine: string = 'MeasureLine';

	/// The dimension line as drawn, laid out from the look of the default one: its lines, the
	/// box of its text and the value it writes. Nothing for another kind, or before the look is
	/// known.
	private measured(): {
		outline: cool.ObjectPathPolygon[];
		value: string | null;
	} | null {
		if (this.shape !== ClassicLineCreateContext.measureLine) return null;
		if (!this.start || !this.end) return null;
		const entry = ClassicShapeCreateContext.knownLook(this.shape)?.entry;
		const square = cool.Matrix2D.fromArray(entry?.transform);
		if (!entry?.measurement || !square) return null;
		return MeasurementGhost.between(
			entry.measurement,
			square,
			this.start,
			this.end,
		);
	}

	/// What the stand-in draws as hairlines: the lines of a dimension line where its look is
	/// known; nothing for the plain line.
	protected standInPolygons(): cool.ObjectPathPolygon[] | null {
		return this.measured()?.outline ?? null;
	}

	/*
		The start set shows as a point handle while the end follows the mouse, also where no mouse
		moves the end away from it, as on a touch screen.
	*/
	protected drawMore(context: CanvasRenderingContext2D): void {
		if (this.endFollows && this.start && !this.sent)
			PathEditing.paintHandle(context, 'pathPoint', this.start);
	}

	/// Draws the line plain from its start to its end, half see-through while it is drawn; a
	/// dimension line as laid out where its look is known.
	protected drawTheObject(
		context: CanvasRenderingContext2D,
		_box: cool.Range2D,
		whole: boolean,
	): boolean {
		if (!this.start || !this.end) return false;
		context.save();
		context.globalAlpha = whole ? 1 : 0.5;
		SelectionSection.strokeOutline(
			context,
			this.measured()?.outline ?? [{ points: [this.start, this.end] }],
			HandleLook.outlineColour,
		);
		context.restore();
		return true;
	}

	/*
		Where the line was given an id, it is taken as created at once, under that id, which is its
		real one: it is in the part and selected, and the engine's report of it replaces it with
		its arrows.
	*/
	protected wasSent(box: cool.Range2D): void {
		// a kind with a look keeps it, also over a restart; a plain line has none to keep
		ClassicShapeCreateContext.made(this.shape);

		if (!this.start || !this.end) return;
		// the stand-in is the line, or the lines of the dimension line, as hairlines
		this.standInAsCreated(
			box,
			this.standInPolygons() ?? [{ points: [this.start, this.end] }],
		);
	}
}

/// Where an end of a connector ties itself: the object, and the place on it as the engine counts
/// it.
type ConnectorEndTie = ReturnType<typeof SelectionSection.tieOn>;

/*
	Creating a connector with two clicks, as a line is created: the object under the mouse shows
	the places an end can tie itself to, already before the first click, and the start and the
	end snap to the one within reach, which is lit. An end set over none of them stays free. The
	connector is drawn as a line between its ends until the engine reports it, tied as the client
	found its ends.
*/
class ClassicConnectorCreateContext extends ClassicLineCreateContext {
	/// The commands that make a connector.
	private static readonly connectors: string[] = [
		'Connector',
		'ConnectorArrowStart',
		'ConnectorArrowEnd',
		'ConnectorArrows',
		'ConnectorCircleStart',
		'ConnectorCircleEnd',
		'ConnectorCircles',
		'ConnectorLine',
		'ConnectorLineArrowStart',
		'ConnectorLineArrowEnd',
		'ConnectorLineArrows',
		'ConnectorLineCircleStart',
		'ConnectorLineCircleEnd',
		'ConnectorLineCircles',
		'ConnectorCurve',
		'ConnectorCurveArrowStart',
		'ConnectorCurveArrowEnd',
		'ConnectorCurveArrows',
		'ConnectorCurveCircleStart',
		'ConnectorCurveCircleEnd',
		'ConnectorCurveCircles',
		'ConnectorLines',
		'ConnectorLinesArrowStart',
		'ConnectorLinesArrowEnd',
		'ConnectorLinesArrows',
		'ConnectorLinesCircleStart',
		'ConnectorLinesCircleEnd',
		'ConnectorLinesCircles',
	];

	/// Whether that command makes a connector.
	public static makes(shape: string): boolean {
		return ClassicConnectorCreateContext.connectors.indexOf(shape) >= 0;
	}

	/// The object under the mouse, whose places to tie to are shown; null over none.
	private aimed: number | null = null;

	/// Where the mouse would tie an end now, and where the start and the end are tied.
	private here: ConnectorEndTie = null;
	private startTie: ConnectorEndTie = null;
	private endTie: ConnectorEndTie = null;

	/// The look of the connector is asked for at once, where it is not known yet: it holds the
	/// numbers its run is worked out from.
	public started(): void {
		super.started();
		ClassicShapeCreateContext.knownLook(this.shape);
	}

	/*
		The run the connector will take, worked out the way the engine works it out, from the
		numbers of the default connector of its command and what its ends tie to: the place on
		an object, or the point a free end lies at. Nothing before those numbers are known.
	*/
	private run(): cool.ObjectPathPoint[] | undefined {
		const routing = ClassicShapeCreateContext.knownLook(this.shape)?.entry
			?.routing;
		const data = RenderGeometrySection.currentPart();
		if (!routing || !data || !this.start || !this.end) return undefined;

		const tieOf = (tie: ConnectorEndTie, at: cool.Point): cool.ConnectorTie =>
			tie ? tie.tie : { x: at.x, y: at.y };
		const nodeOf = (tie: ConnectorEndTie) =>
			tie ? ConnectorRouter.nodeOf(data.objects.get(tie.objectId)) : undefined;
		return ConnectorRouter.route(
			{
				...routing,
				trackUserDefined: false,
				lineDeltas: routing.lineDeltas.map(() => 0),
				tieAtStart: tieOf(this.startTie, this.start),
				tieAtEnd: tieOf(this.endTie, this.end),
			},
			nodeOf(this.startTie),
			nodeOf(this.endTie),
		);
	}

	/*
		The connector along the run it will take, where that is known, else as a line. It is drawn
		as it draws its line and its shadow, half see-through while dragged; a connector whose look
		has no line is drawn as a line along the run.
	*/
	protected drawTheObject(
		context: CanvasRenderingContext2D,
		box: cool.Range2D,
		whole: boolean,
	): boolean {
		const run = this.run();
		if (!run) return super.drawTheObject(context, box, whole);
		const entry = ClassicShapeCreateContext.knownLook(this.shape)?.entry;
		const data = RenderGeometrySection.currentPart();
		if (entry?.line && data) {
			const primitives = cool.ConnectorLine.seeThroughOf(
				run,
				entry.line,
				entry.shadow,
				whole ? 0 : 0.5,
			);
			Util.ensureValue(app.activeDocument);
			app.activeDocument.activeLayout.drawInTwips(context, () => {
				RenderManager.renderPrimitives(context, data, primitives);
			});
			return true;
		}
		context.save();
		context.globalAlpha = whole ? 1 : 0.5;
		SelectionSection.strokeOutline(
			context,
			[{ closed: false, points: run }],
			HandleLook.outlineColour,
		);
		context.restore();
		return true;
	}

	/// The stand-in follows the run as well, where it is known.
	protected standInPolygons(): cool.ObjectPathPolygon[] | null {
		const run = this.run();
		return run ? [{ closed: false, points: run }] : super.standInPolygons();
	}

	/// The stand-in is drawn as the connector draws its line and its shadow, where its look is
	/// known, else as a line's.
	protected wasSent(box: cool.Range2D): void {
		const run = this.run();
		const entry = ClassicShapeCreateContext.knownLook(this.shape)?.entry;
		const id = this.givenId;
		if (!run || !entry?.line || id === undefined) {
			super.wasSent(box);
			return;
		}
		ClassicShapeCreateContext.made(this.shape);
		this.takeAsCreated({
			id: id,
			x: box.minX,
			y: box.minY,
			width: box.width,
			height: box.height,
			primitives: cool.ConnectorLine.primitivesOf(
				run,
				entry.line,
				entry.shadow,
			),
		});
	}

	/// An end lands on the place within reach on the object under the mouse, else as a line's.
	protected placeOf(at: cool.Point, modifier: number): cool.Point {
		this.aimed = SelectionSection.tieTargetAt(at);
		this.here =
			this.aimed === null ? null : SelectionSection.tieOn(this.aimed, at);
		return this.here?.point ?? (this.here ? at : this.snapped(at, modifier));
	}

	/// The Connectors button offers every kind of connector, and so does the Lines button.
	protected offeredBy(): string[] {
		return ['.uno:ConnectorToolbox', ...super.offeredBy()];
	}

	protected whereItStarts(): string {
		return _('Tap or click where the connector starts.');
	}

	protected whereItEnds(): string {
		return _('Tap or click where the connector ends.');
	}

	/// The start ties itself to the place found where it was set.
	protected startWasSet(): void {
		this.startTie = this.here;
		this.endTie = null;
	}

	/// A connector goes from its start to the mouse; Shift and Alt change nothing.
	protected dragTo(
		from: cool.Point,
		to: cool.Point,
		_modifier: number,
	): cool.Range2D | null {
		this.start = from;
		this.end = to;
		this.endTie = this.here;
		return cool.Range2D.fromPoints([from, to]);
	}

	/// The ties go along as four numbers: the object at the start and its glue point, then the
	/// same for the end. An object of 0 leaves that end free.
	protected moreArguments(): { [name: string]: { type: string; value: any } } {
		const counted = (tie: ConnectorEndTie): string =>
			tie ?
				tie.objectId + ' ' + SelectionSection.gluePointIndexOf(tie.tie)
			:	'0 -1';
		return {
			...super.moreArguments(),
			Ties: {
				type: 'string',
				value: counted(this.startTie) + ' ' + counted(this.endTie),
			},
		};
	}

	/// A connector shows its length only.
	protected readingOf(_size: cool.Point): string {
		if (!this.start || !this.end) return '';
		return ClassicCreateContext.inTheUnit(
			Math.hypot(this.end.x - this.start.x, this.end.y - this.start.y),
		);
	}

	/// The places to tie to on the object under the mouse, and the one the start is tied to, over
	/// the start as a line shows it.
	protected drawMore(context: CanvasRenderingContext2D): void {
		super.drawMore(context);
		if (this.aimed !== null)
			SelectionSection.paintTargets(
				context,
				this.aimed,
				this.here?.point ?? null,
			);
		if (this.startTie && this.startTie.objectId !== this.aimed)
			SelectionSection.paintTargets(
				context,
				this.startTie.objectId,
				this.startTie.point ?? null,
			);
	}
}

/*
	Creating a polygon by setting its points one by one, as the office does, but with several
	parts: a point is set where the button comes up, and follows the mouse while it is pressed. A
	right click sets the last point of a part and ends it, and a click on the start point of the
	part ends it with no point set there. A filled kind closes every part, an unfilled one leaves
	every part open.
	The next part begins where the mouse sets its first point. A double click or Enter makes the
	object of the parts drawn. Backspace takes back the last point, Delete the part being drawn,
	then the parts before; the mode ends once nothing is left. Escape makes the object of the
	parts ended, without the one being drawn.
*/
class ClassicPathCreateContext extends ClassicCreateContext {
	/// The commands that make a polygon or a curve, each with the way its path is drawn.
	private static readonly kinds: { [shape: string]: PathDrawingKind } = {
		Polygon: { multi: true, closes: true, inSteps: false },
		Polygon_Unfilled: { multi: true, closes: false, inSteps: false },
		Polygon_Diagonal: { multi: true, closes: true, inSteps: true },
		Polygon_Diagonal_Unfilled: { multi: true, closes: false, inSteps: true },
		BezierFill: { multi: true, closes: true, inSteps: false, curves: true },
		Bezier_Unfilled: {
			multi: true,
			closes: false,
			inSteps: false,
			curves: true,
		},
		Freeline: { multi: true, closes: true, inSteps: false, freehand: true },
		Freeline_Unfilled: {
			multi: true,
			closes: false,
			inSteps: false,
			freehand: true,
		},
	};

	/// The least step from one place of a stroke drawn by hand to the next, how far the curves
	/// fitted to it may stray from it, and over how long a run a turn is looked at for a
	/// corner, in CSS pixels.
	private static readonly strokeStep: number = 2;
	private static readonly strokeTolerance: number = 3;
	private static readonly cornerReach: number = 12;

	/// Whether that command makes a polygon, a curve or a line drawn by hand.
	public static makes(shape: string): boolean {
		return ClassicPathCreateContext.kinds[shape] !== undefined;
	}

	/// How near the start point of a part the mouse is drawn onto it, in CSS pixels.
	private static readonly reach: number = 6;

	/// Two clicks this near in time, in milliseconds, and in place, in CSS pixels, are a double
	/// click.
	private static readonly doubleClickTime: number = 500;
	private static readonly doubleClickReach: number = 4;

	private drawing: PathDrawing;
	/// Whether the kind draws curves, whose points are set when the button goes down.
	private curves: boolean;
	/// Whether the kind is drawn by hand, a stroke for every part.
	private freehand: boolean;
	/// Whether the button that went down is the second one of a double click, which makes the
	/// object when it comes up.
	private secondClick: boolean = false;

	/// The path sent, drawn until the engine's answer brings the object.
	private sentPath: cool.ObjectPathPolygon[] = [];

	/// When and where the last click came up, as it came.
	private lastUpTime: number = 0;
	private lastUpAt: cool.Point | null = null;

	/// The path is drawn the way of that command, or the way given.
	constructor(
		shape: string,
		kind: PathDrawingKind = ClassicPathCreateContext.kinds[shape],
	) {
		super(shape);
		this.drawing = new PathDrawing(
			kind,
			ClassicCreateContext.twips(ClassicPathCreateContext.reach),
		);
		this.curves = !!kind.curves;
		this.freehand = !!kind.freehand;
		this.drawing.strokesTaken(
			ClassicCreateContext.twips(ClassicPathCreateContext.strokeStep),
			ClassicCreateContext.twips(ClassicPathCreateContext.strokeTolerance),
			ClassicCreateContext.twips(ClassicPathCreateContext.cornerReach),
		);
	}

	/// The look of a default shape is asked for at once, where it is not known yet, as it tells
	/// the colour a filled kind is filled with.
	public started(): void {
		ReservedObjectIds.keepEnough();
		if (this.fills()) ClassicShapeCreateContext.knownLook(this.fillTaker);
	}

	public pointer(): string {
		return 'crosshair';
	}

	/// The Curves button offers every kind of curve, polygon and line drawn by hand.
	protected offeredBy(): string[] {
		return ['.uno:Bezier_Unfilled'];
	}

	/// The shape whose look tells the fill of the default style, which a filled kind takes too.
	private readonly fillTaker: string = 'BasicShapes.rectangle';

	/// Whether the kind is filled, so its parts close.
	private fills(): boolean {
		return ClassicPathCreateContext.kinds[this.shape].closes;
	}

	/*
		The colour the object will be filled with: the fill of a default shape, which takes the
		same default style. Until its look is known, the colour of the outline stands in.
	*/
	private fillColour(): string {
		const find = (primitives: cool.Primitive[]): string | null => {
			for (const primitive of primitives) {
				if (primitive.type === cool.PolyPolygonColorPrimitive.type)
					return (primitive as cool.PolyPolygonColorPrimitive).color;
				const children = (primitive as { children?: cool.Primitive[] })
					.children;
				const found = children ? find(children) : null;
				if (found) return found;
			}
			return null;
		};
		const look = ClassicShapeCreateContext.knownLook(this.fillTaker);
		return (look && find(look.primitives)) ?? HandleLook.outlineColour;
	}

	/// Draws that path as the object will look, filled half see-through where the kind fills,
	/// with its outline over it.
	private drawThePath(
		context: CanvasRenderingContext2D,
		path: cool.ObjectPathPolygon[],
	): void {
		if (this.fills()) {
			context.save();
			context.globalAlpha = 0.5;
			SelectionSection.fillOutline(context, path, this.fillColour());
			context.restore();
		}
		SelectionSection.strokeOutline(context, path, HandleLook.outlineColour);
	}

	/*
		The point the mouse places follows it, snapped; Shift keeps the edge to steps of 45
		degrees, or lets it go free for a kind that keeps to them. Before the first point of a
		part the lines across the view show where it would be set. While a point of a curve is
		held, the mouse pulls its weights as it is, and Shift keeps them to steps of 45 degrees.
	*/
	mouseAt(at: cool.Point, modifier: number, _pressed: boolean): void {
		super.mouseAt(at, modifier, false);
		if (Interaction.modeOn() !== this || !this.hover) return;
		// Alt holds the start point off, so a point or a stroke can end beside it
		this.drawing.holdOffTheStart((modifier & app.UNOModifier.ALT) !== 0);
		if (this.drawing.stroking()) {
			// a stroke of a kind that closes ends by itself when it comes back to its start
			this.hover = null;
			const outcome = this.drawing.strokeTo(at);
			if (outcome !== 'goesOn') this.went(outcome);
			return;
		}
		const shift = (modifier & app.UNOModifier.SHIFT) !== 0;
		if (this.drawing.pulling()) {
			this.drawing.pull(at, shift);
			this.hover = null;
			return;
		}
		this.drawing.moveTo(this.hover, shift);
		if (!this.drawing.beforeThePart()) this.hover = null;
	}

	/// A press soon after a click and near it is the second click of a double click, which sets
	/// no point; another one sets the point of a curve.
	mouseDown(at: cool.Point, modifier: number): void {
		this.mouseAt(at, modifier, true);
		if (this.freehand) {
			this.drawing.strokeFrom(at);
			return;
		}
		this.secondClick =
			!!this.lastUpAt &&
			Date.now() - this.lastUpTime <=
				ClassicPathCreateContext.doubleClickTime &&
			this.lastUpAt.subtract(at).length() <=
				ClassicCreateContext.twips(ClassicPathCreateContext.doubleClickReach);
		if (!this.secondClick && this.curves) this.drawing.press(at);
	}

	/// The second click of a double click makes the object; another click sets the point of a
	/// polygon, or lets go of the point of a curve.
	mouseUp(at: cool.Point, modifier: number, _dragged: boolean): void {
		this.mouseAt(at, modifier, false);
		if (Interaction.modeOn() !== this) return;

		if (this.freehand) {
			this.handUp();
			this.placeAgain(at, modifier);
			return;
		}

		const secondClick = this.secondClick;
		this.secondClick = false;
		this.lastUpTime = secondClick ? 0 : Date.now();
		this.lastUpAt = secondClick ? null : at;

		this.went(
			secondClick ? this.drawing.finish()
			: this.curves ? this.drawing.release(false)
			: this.drawing.setThePoint(false),
		);
		// the double click the browser reports after this release is the one that made the object
		if (secondClick) InteractionModeSection.passOverTheDoubleClick();
		this.placeAgain(at, modifier);
	}

	/*
		The button came up after a stroke drawn by hand: the stroke becomes a part. A click that
		drew nothing makes the object of the parts drawn. A stroke that already ended on its start
		leaves nothing to do.
	*/
	private handUp(): void {
		if (!this.drawing.stroking()) return;
		if (this.drawing.strokeWent()) this.went(this.drawing.strokeEnd());
		else {
			this.drawing.strokeDropped();
			this.went(this.drawing.finish());
		}
	}

	/*
		After a part ended, the lines across the view show at once where the next one would begin.
		Where the release ended the mode, its press ends with it, so its click reaches nothing
		under the mode, which would select there.
	*/
	private placeAgain(at: cool.Point, modifier: number): void {
		if (Interaction.modeOn() === this) this.mouseAt(at, modifier, false);
		else app.sectionContainer?.cancelPress();
	}

	takesTheRightButton(): boolean {
		return true;
	}

	/// The right button sets the point of a curve as the left one does, where the part has a
	/// point already; before its first one the right button makes the object.
	rightDown(at: cool.Point, modifier: number): void {
		this.mouseAt(at, modifier, true);
		if (Interaction.modeOn() !== this || !this.curves) return;
		if (!this.drawing.beforeThePart()) this.drawing.press(at);
	}

	/// The right button sets the last point of a part, or lets go of it, and ends the part. For a
	/// line drawn by hand, and before the first point of a part, it makes the object.
	rightUp(at: cool.Point, modifier: number): void {
		this.mouseAt(at, modifier, false);
		if (Interaction.modeOn() !== this) return;
		this.lastUpAt = null;
		// with nothing drawn of the part being begun, the right button is done drawing
		const done =
			this.freehand ||
			(!this.drawing.pulling() && this.drawing.beforeThePart());
		this.went(
			done ? this.drawing.finish()
			: this.curves ? this.drawing.release(true)
			: this.drawing.setThePoint(true),
		);
		this.placeAgain(at, modifier);
	}

	/// A path drawn goes on over a drag the container calls off.
	dragCancelled(): void {
		// The points set so far stay.
	}

	mouseLeft(): void {
		super.mouseLeft();
		this.drawing.mouseLeft();
	}

	/// Enter makes the object, Backspace takes back the last point, Delete the part being drawn.
	keyEvent(event: KeyboardEvent, modifier: number): boolean {
		if (event.type === 'keydown' && !modifier) {
			if (event.key === 'Enter') return this.byKey(() => this.drawing.finish());
			if (event.key === 'Backspace')
				return this.byKey(() => this.drawing.back());
			if (event.key === 'Delete')
				return this.byKey(() => this.drawing.dropThePart());
		}
		return super.keyEvent(event, modifier);
	}

	/// Escape stops with what is done: the parts ended make the object, the one being drawn goes.
	escape(): boolean {
		return this.byKey(() => this.drawing.stopHere());
	}

	/// Finishing is as Enter: the parts drawn make the object, the one being drawn among them.
	finish(): void {
		this.byKey(() => this.drawing.finish());
	}

	/*
		The step as far as the path is drawn: its first point, the next one, the start point that
		closes the part, or another part. A part drawn by hand is one drag.
	*/
	step(): InteractionModeStep {
		const progress = this.drawing.progress();
		return {
			text: this.whatToDoAt(progress),
			canFinish: progress.canFinish,
		};
	}

	private whatToDoAt(progress: PathDrawingProgress): string {
		if (this.freehand)
			return progress.parts ?
					_('Drag to draw another part.')
				:	_('Drag to draw the line.');
		if (progress.points === 0)
			return progress.parts ?
					_('Tap or click where another part starts.')
				:	_('Tap or click where the first point goes.');
		if (progress.closesOnTheStart)
			return this.curves ?
					_(
						'Tap or click where the next point goes, or on the first point to close the shape. Drag to bend the curve.',
					)
				:	_(
						'Tap or click where the next point goes, or on the first point to close the shape.',
					);
		return this.curves ?
				_('Tap or click where the next point goes, or drag to bend the curve.')
			:	_('Tap or click where the next point goes.');
	}

	/*
		Takes a step of the drawing for a key. Where the button was down drawing a stroke or
		pulling weights, the step took what it drew, and the press ends with it, so its release
		and its click reach nothing.
	*/
	private byKey(step: () => PathDrawingOutcome): boolean {
		const held = this.drawing.stroking() || this.drawing.pulling();
		this.went(step());
		if (held) app.sectionContainer?.cancelPress();
		return true;
	}

	/// What follows a step of the drawing: the object is made once the path is finished, the
	/// mode ends with nothing made once nothing is left.
	private went(outcome: PathDrawingOutcome): void {
		if (outcome === 'finished') {
			this.sentPath = this.drawing.path();
			this.send(PathGeometry.rangeOf(this.sentPath));
		} else if (outcome === 'nothingLeft') Interaction.leaveMode();
		app.sectionContainer?.requestReDraw();
	}

	/// The path goes point by point in twips, which places the object as well.
	protected placeArguments(_box: cool.Range2D): {
		[name: string]: { type: string; value: any };
	} {
		return {
			Path: { type: 'string', value: PathGeometry.asJson(this.sentPath) },
		};
	}

	protected moreArguments(): { [name: string]: { type: string; value: any } } {
		return this.idArgument();
	}

	/*
		The path drawn so far, with the piece to the mouse, the first point of the part being drawn
		as a point handle, the point of a curve with its weights as point editing shows them, and
		the start point of the part where a click would end it. The handle shows the first point
		also where no mouse moves away from it, as on a touch screen.
	*/
	protected drawMore(context: CanvasRenderingContext2D): void {
		if (this.sent) return;
		this.drawThePath(context, this.drawing.shown());
		const first = this.drawing.startOfThePart();
		if (first) PathEditing.paintHandle(context, 'pathPoint', first);
		const held = this.drawing.pointOfTheWeights();
		if (held) PathEditing.paintPointWithWeights(context, held);

		// a circle as wide as the reach around the start point says the mouse is drawn onto it;
		// it has a light edge, as the lines across the view have, so it shows on any page and
		// object
		const start = this.drawing.startOnTheMouse();
		if (!start) return;
		const at = new cool.SimplePoint(start.x, start.y);
		const radius = ClassicPathCreateContext.reach * app.dpiScale;
		context.save();
		context.beginPath();
		context.arc(at.vX, at.vY, radius, 0, 2 * Math.PI);
		context.strokeStyle = '#FFFFFF';
		context.lineWidth = 3 * app.dpiScale;
		context.stroke();
		context.strokeStyle = HandleLook.outlineColour;
		context.lineWidth = app.dpiScale;
		context.stroke();
		context.restore();
	}

	/// The path sent stands for the object until the engine reports it.
	protected drawTheObject(
		context: CanvasRenderingContext2D,
		_box: cool.Range2D,
		_whole: boolean,
	): boolean {
		this.drawThePath(context, this.sentPath);
		return true;
	}

	protected wasSent(box: cool.Range2D): void {
		this.standInAsCreated(
			box,
			this.sentPath,
			this.fills() ? this.fillColour() : undefined,
		);
	}
}

/// What a motion path is drawn for, as the animation pane names it: an object by its id, or a
/// paragraph of its text by its number.
interface MotionPathTarget {
	id: string;
	paragraph?: number;
}

/*
	Drawing a motion path, as the animation pane asks for one: a curve, a polygon or a line drawn
	by hand, drawn as the open kind of it is drawn, but of one part. The path drawn makes no
	object; it goes to the engine as an effect along it for each target, and the targets are
	selected again.
*/
class ClassicMotionPathCreateContext extends ClassicPathCreateContext {
	/// The kind as the animation pane names it, and the command whose way of drawing it takes.
	private static readonly drawnAs: { [kind: string]: string } = {
		curve: 'Bezier_Unfilled',
		polygon: 'Polygon_Unfilled',
		freeform: 'Freeline_Unfilled',
	};

	/// A motion path is one polygon, as the office draws it: the path is finished once its
	/// part ends, a line drawn by hand when the button comes up after the stroke.
	private static readonly ways: { [kind: string]: PathDrawingKind } = {
		curve: { multi: false, closes: false, inSteps: false, curves: true },
		polygon: { multi: false, closes: false, inSteps: false },
		freeform: { multi: false, closes: false, inSteps: false, freehand: true },
	};

	private kind: string;
	private targets: MotionPathTarget[];
	/// How long the effect plays, in seconds, as the pane has it.
	private duration: number;

	constructor(kind: string, targets: MotionPathTarget[], duration: number) {
		super(
			ClassicMotionPathCreateContext.drawnAs[kind],
			ClassicMotionPathCreateContext.ways[kind],
		);
		this.kind = kind;
		this.targets = targets;
		this.duration = duration;
	}

	/// Enters the mode for the pane's ask; a kind it does not know, or no target, asks nothing.
	public static startFor(state: {
		kind: string;
		duration?: number;
		targets?: MotionPathTarget[];
	}): void {
		if (
			!ClassicMotionPathCreateContext.drawnAs[state.kind] ||
			!state.targets?.length
		)
			return;
		ClassicCreateContext.startWith(
			new ClassicMotionPathCreateContext(
				state.kind,
				state.targets,
				state.duration ?? 0,
			),
		);
	}

	protected command(): string {
		return '.uno:AddMotionPath';
	}

	/// No toolbar button offers a motion path.
	protected offeredBy(): string[] {
		return [];
	}

	protected moreArguments(): { [name: string]: { type: string; value: any } } {
		return {
			Kind: { type: 'string', value: this.kind },
			Targets: {
				type: 'string',
				value: JSON.stringify({ targets: this.targets }),
			},
			Duration: { type: 'string', value: String(this.duration) },
		};
	}

	/*
		The path stays drawn until the engine's answer brings it; no object stands in for it. The
		targets are selected again once the answer shows the new path, so their paths show, and
		the animation pane selects their effects, the new one among them, and another one can
		be added at once.
	*/
	protected wasSent(_box: cool.Range2D): void {
		ClassicMotionPathCreateContext.selectAgain = {
			ids: this.targets.map((target: MotionPathTarget) => Number(target.id)),
			paths: ClassicMotionPathCreateContext.pathCount(this.targets[0]),
		};
		if (ClassicMotionPathCreateContext.followingTheAnswers) return;
		ClassicMotionPathCreateContext.followingTheAnswers = true;
		RenderManager.onVectorChanged(() =>
			ClassicMotionPathCreateContext.selectWhenAdded(),
		);
	}

	/// The targets to select again, and how many paths the first one had before the add.
	private static selectAgain: { ids: number[]; paths: number } | null = null;

	/// Whether the answers of the engine are followed, which they are once.
	private static followingTheAnswers: boolean = false;

	/// How many motion paths the object of that target has.
	private static pathCount(target: MotionPathTarget): number {
		return (
			RenderGeometrySection.objectOf(Number(target.id))?.motionPaths?.length ??
			0
		);
	}

	/// Selects the targets again once the first one has a path more than before the add.
	private static selectWhenAdded(): void {
		const again = ClassicMotionPathCreateContext.selectAgain;
		if (!again) return;
		const object = RenderGeometrySection.objectOf(again.ids[0]);
		if ((object?.motionPaths?.length ?? 0) <= again.paths) return;

		ClassicMotionPathCreateContext.selectAgain = null;
		GraphicSelection.selectObjects(again.ids);
	}
}

/// A kind of form control as the engine makes it, by the number of its kind there, and as the
/// client draws it, by the kind of its primitive.
interface FormControlCreateKind {
	identifier: number;
	kind: cool.FormControlPrimitive['kind'];
	/// Whether a control of the kind shows a label of its own, its name, as a new one does.
	labelled?: boolean;
}

/// A control drawn while it is dragged, with the size in CSS pixels its picture is made for.
interface ControlPicture {
	control: cool.FormControlPrimitive;
	width: number;
	height: number;
}

/*
	Creating a form control by dragging out its rectangle, in design mode, as the office does: the
	control shows in the rectangle while dragged, drawn as the view draws form controls, with the
	values a new one of its kind has, and is made there and selected at once when let go. There is
	no look to ask the engine for, as the view draws every control from its kind and its values.
*/
class ClassicFormControlCreateContext extends ClassicCreateContext {
	/// The commands that make a form control, each with its kind. The engine numbers a kind
	/// 300 and the form component type, SdrObjKind there.
	private static readonly kinds: { [shape: string]: FormControlCreateKind } = {
		Pushbutton: { identifier: 302, kind: 'pushButton', labelled: true },
		CheckBox: { identifier: 305, kind: 'checkBox', labelled: true },
		RadioButton: { identifier: 303, kind: 'optionButton', labelled: true },
		Label: { identifier: 310, kind: 'label', labelled: true },
		GroupBox: { identifier: 308, kind: 'groupBox', labelled: true },
		Edit: { identifier: 309, kind: 'textBox' },
		ListBox: { identifier: 306, kind: 'listBox' },
		ComboBox: { identifier: 307, kind: 'comboBox' },
		Imagebutton: { identifier: 304, kind: 'imageButton' },
		FileControl: { identifier: 312, kind: 'fileSelection' },
		DateField: { identifier: 315, kind: 'dateField' },
		TimeField: { identifier: 316, kind: 'timeField' },
		NumericField: { identifier: 317, kind: 'numericField' },
		CurrencyField: { identifier: 318, kind: 'currencyField' },
		PatternField: { identifier: 319, kind: 'patternField' },
		ImageControl: { identifier: 314, kind: 'imageControl' },
		FormattedField: { identifier: 320, kind: 'formattedField' },
		ScrollBar: { identifier: 321, kind: 'scrollBar' },
		SpinButton: { identifier: 322, kind: 'spinButton' },
	};

	/// The number the engine gives the form controls as their maker, 'FM01' read as four bytes,
	/// SdrInventor::FmForm there.
	private static readonly inventor: number =
		0x46 | (0x4d << 8) | (0x30 << 16) | (0x31 << 24);

	/// Whether that command makes a form control.
	public static makes(shape: string): boolean {
		return ClassicFormControlCreateContext.kinds[shape] !== undefined;
	}

	public started(): void {
		ReservedObjectIds.keepEnough();
	}

	/// The office shows the plain cross while a control is created.
	public pointer(): string {
		return 'crosshair';
	}

	protected whatToDo(): string {
		return _('Drag to draw the control.');
	}

	/// The control as a new one of the kind is drawn in that rectangle, in twips.
	private primitiveIn(box: cool.Range2D): cool.FormControlPrimitive {
		const kind = ClassicFormControlCreateContext.kinds[this.shape];
		return {
			type: cool.FormControlPrimitive.type,
			kind: kind.kind,
			matrix: [box.width, 0, 0, box.height, box.minX, box.minY],
			label: kind.labelled ? _UNO('.uno:' + this.shape) : undefined,
		} as cool.FormControlPrimitive;
	}

	/// Draws the control as the view draws form controls, half see-through while it is dragged.
	protected drawTheObject(
		context: CanvasRenderingContext2D,
		box: cool.Range2D,
		whole: boolean,
	): boolean {
		const data = RenderGeometrySection.currentPart();
		if (!data) return false;

		const control = this.controlIn(context, box);
		if (!control) return true;
		Util.ensureValue(app.activeDocument);
		app.activeDocument.activeLayout.drawInTwips(context, () => {
			if (!whole) context.globalAlpha = 0.5;
			this.pictures.render(context, control);
		});
		return true;
	}

	/// Makes the pictures of the control while it is dragged, and draws the view again once one
	/// has loaded.
	private pictures = new cool.VectorFormControlRenderer(() =>
		app.sectionContainer.requestReDraw(),
	);

	/// The control whose picture is loaded and the one whose picture is being made, each with the
	/// size in CSS pixels its picture is made for.
	private shown: ControlPicture | null = null;
	private coming: ControlPicture | null = null;

	/*
		The control to draw in that rectangle. A picture of a control is made for its size and
		loads a moment later, so the control whose picture is loaded is drawn stretched into the
		rectangle, and a picture of the size the drag has reached is made meanwhile, one at a time,
		which takes over once loaded. Null before the first picture loaded.
	*/
	private controlIn(
		context: CanvasRenderingContext2D,
		box: cool.Range2D,
	): cool.FormControlPrimitive | null {
		if (this.coming && this.pictures.hasPicture(this.coming.control)) {
			this.shown = this.coming;
			this.coming = null;
		}
		const wanted = this.primitiveIn(box);
		const size = cool.VectorFormControlRenderer.sizeOf(wanted);
		if (!size) return null;
		const width = Math.round(size.width);
		const height = Math.round(size.height);
		const shownFits =
			!!this.shown &&
			this.shown.width === width &&
			this.shown.height === height;
		if (!this.coming && !shownFits) {
			this.coming = { control: wanted, width: width, height: height };
			// the first render of a control starts its picture and draws nothing
			this.pictures.render(context, wanted);
		}
		if (!this.shown) return null;
		this.shown.control.matrix = wanted.matrix;
		return this.shown.control;
	}

	/// The command of a kind of control makes one in the middle of the slide; this one takes the
	/// kind and the rectangle.
	protected command(): string {
		return '.uno:CreateControl';
	}

	/// The kind of the control, by the engine's numbers, and the id it is to take, the next
	/// reserved for this view, where one is at hand.
	protected moreArguments(): { [name: string]: { type: string; value: any } } {
		const kind = ClassicFormControlCreateContext.kinds[this.shape];
		return {
			Identifier: { type: 'unsigned short', value: String(kind.identifier) },
			Inventor: {
				type: 'unsigned long',
				value: String(ClassicFormControlCreateContext.inventor >>> 0),
			},
			...this.idArgument(),
		};
	}

	/// The control is taken as created at once, drawn as it was dragged, until the engine's
	/// report of it replaces it.
	protected wasSent(box: cool.Range2D): void {
		const id = this.givenId;
		if (id === undefined) return;
		this.takeAsCreated({
			id: id,
			x: box.minX,
			y: box.minY,
			width: box.width,
			height: box.height,
			transform: [box.width, 0, 0, box.height, box.minX, box.minY],
			objectKind: RenderGeometrySection.formControlKind,
			primitives: [this.primitiveIn(box)],
		});
	}
}
