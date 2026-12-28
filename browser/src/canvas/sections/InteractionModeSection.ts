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
	The mouse of an interaction mode: while a mode is on, the section lies over the whole page and
	hands every press, movement and release on it to the mode, and draws what the mode shows. It
	knows nothing of what the mode does. It stays a while after the mode is over where the mode
	still draws something that waits for the engine, taking no mouse then.
	It is bound to the tiles, so it covers the page wherever the document is shown, and lies above
	the selection of the objects. Each event it takes goes no further down to the sections bound
	to the tiles, so while a mode is on the page answers only through the mode.
*/
class InteractionModeSection extends CanvasSectionObject {
	boundToSection: string = app.CSections.Tiles.name;
	processingOrder: number = app.CSections.InteractionMode.processingOrder;
	drawingOrder: number = app.CSections.InteractionMode.drawingOrder;
	zIndex: number = app.CSections.InteractionMode.zIndex;

	/// The mode last on, which may still draw after it is over.
	private static lastMode: InteractionMode | null = null;

	/// The press and the release of the right button over the canvas, which the container does
	/// not hand on.
	private rightPressed: (event: PointerEvent) => void;
	private rightReleased: (event: PointerEvent) => void;

	constructor() {
		super(app.CSections.InteractionMode.name);
		this.rightPressed = (event: PointerEvent) => this.onRight(event, true);
		this.rightReleased = (event: PointerEvent) => this.onRight(event, false);
	}

	onInitialize(): void {
		this.context.canvas.addEventListener('pointerdown', this.rightPressed);
		this.context.canvas.addEventListener('pointerup', this.rightReleased);
	}

	onRemove(): void {
		this.context.canvas.removeEventListener('pointerdown', this.rightPressed);
		this.context.canvas.removeEventListener('pointerup', this.rightReleased);
	}

	/// Whether each axis of the pane of a sheet that a drag began in is frozen. The drag keeps to
	/// that pane until it ends, as it keeps to its ScGridWindow on the desktop. Null outside one.
	private heldPane: boolean[] | null = null;

	/// Whether the section takes its points as on a sheet, where frozen panes do not scroll.
	private static onASheet(): boolean {
		const docLayer = app.map._docLayer;
		return docLayer._docType === 'spreadsheet' && !docLayer.isCalcRTL();
	}

	/// The point of the view, counted from the document anchor, of a point on the section.
	private inTheView(point: cool.SimplePoint): number[] {
		const anchor = this.containerObject.getDocumentAnchor();
		return [
			point.pX + this.myTopLeft[0] - anchor[0],
			point.pY + this.myTopLeft[1] - anchor[1],
		];
	}

	/// A drag begins at that point on the section, and its points keep to the pane it is in.
	private holdThePane(point: cool.SimplePoint): void {
		if (!InteractionModeSection.onASheet()) return;
		const [x, y] = this.inTheView(point);
		this.heldPane = MouseControl.frozenAt(x, y);
	}

	/// The drag is over.
	private releaseThePane(): void {
		this.heldPane = null;
	}

	/// The place on the page, in twips, of a point on the section.
	private inTheDocument(point: cool.SimplePoint): cool.Point {
		const inDocument = point.clone();
		if (InteractionModeSection.onASheet()) {
			// A frozen pane of a sheet does not scroll, and the start of the view that the
			// section is placed at can lie under one, so the point counts from the document
			// anchor as the mouse of the cells does.
			const [viewX, viewY] = this.inTheView(point);
			const [x, y] = MouseControl.viewToDocument(
				viewX,
				viewY,
				this.heldPane ?? undefined,
			);
			inDocument.pX = x;
			inDocument.pY = y;
		} else {
			// the section starts where the view of the document starts
			Util.ensureValue(app.activeDocument);
			const viewed = app.activeDocument.activeLayout.viewedRectangle;
			inDocument.pX += viewed.pX1;
			inDocument.pY += viewed.pY1;
		}
		return new cool.Point(inDocument.x, inDocument.y);
	}

	/// The place on the page, in twips, of a mouse event over the canvas.
	private inTheDocumentAt(event: MouseEvent): cool.Point {
		const rect = this.context.canvas.getBoundingClientRect();
		return this.inTheDocument(
			cool.SimplePoint.fromCorePixels([
				(event.clientX - rect.left) * app.dpiScale - this.myTopLeft[0],
				(event.clientY - rect.top) * app.dpiScale - this.myTopLeft[1],
			]),
		);
	}

	private onRight(event: PointerEvent, down: boolean): void {
		const mode = Interaction.modeOn();
		if (event.button !== 2 || !mode || !mode.takesTheRightButton()) return;
		const at = this.inTheDocumentAt(event);
		const modifier = MouseControl.readModifier(event);
		if (down) mode.rightDown(at, modifier);
		else mode.rightUp(at, modifier);
		this.containerObject.requestReDraw();
	}

	// the menu opens on the press or on the release, as the system has it
	onContextMenu(_point: cool.SimplePoint, e: MouseEvent): void {
		this.stopPropagating();
		if (!Interaction.modeOn()?.takesTheRightButton()) return;
		e.preventDefault();
		e.stopPropagation();
	}

	/// How long the double click that follows a release is waited for, in milliseconds.
	private static readonly doubleClickWait: number = 500;

	/*
		Passes over the double click the browser reports after the release that just ended a mode,
		so it reaches nothing under the mode, which would start a text edit on the object made, or
		take the selection away from it.
	*/
	public static passOverTheDoubleClick(): void {
		app.sectionContainer?.passOverTheNextDoubleClick(
			InteractionModeSection.doubleClickWait,
		);
	}

	/// The section, where it is there.
	private static section(): InteractionModeSection | null {
		const section = app.sectionContainer?.getSectionWithName(
			app.CSections.InteractionMode.name,
		);
		return section instanceof InteractionModeSection ? section : null;
	}

	/// Puts the section over the page while a mode is on or still draws, and takes it away after.
	public static follow(): void {
		const mode = Interaction.modeOn();
		if (mode) InteractionModeSection.lastMode = mode;
		const drawing = mode ?? InteractionModeSection.lastMode;
		const needed = !!mode || !!drawing?.stillDraws();
		InteractionModeSection.showThePointerEverywhere(mode);
		InteractionModeBar.show(mode ? mode.step() : null);

		let section = InteractionModeSection.section();
		if (!needed) {
			InteractionModeSection.lastMode = null;
			if (section) {
				section.context.canvas.style.cursor = '';
				app.sectionContainer.removeSection(section.name);
			}
			app.sectionContainer?.requestReDraw();
			return;
		}

		if (!section) {
			section = new InteractionModeSection();
			app.sectionContainer.addSection(section);
		}
		section.interactable = !!mode;
		if (!mode) section.context.canvas.style.cursor = '';
		app.sectionContainer.requestReDraw();
	}

	/// The pointer the whole page shows, the one of the mode that is on; null while none is on.
	private static pointerEverywhere: string | null = null;

	/*
		While a mode is on, the whole page shows its pointer, outside the document as well, so it
		is clear that the mode is on before the mouse reaches the page. The canvas shows the
		pointers the sections give it. Once no mode is on, every element shows its own pointer
		again. The page is changed in a layouting task, and only when the pointer changes.
	*/
	private static showThePointerEverywhere(mode: InteractionMode | null): void {
		const pointer = mode ? mode.pointer() : null;
		if (pointer === InteractionModeSection.pointerEverywhere) return;
		InteractionModeSection.pointerEverywhere = pointer;
		app.layoutingService.appendLayoutingTask(() => {
			const root = document.documentElement;
			const shown = InteractionModeSection.pointerEverywhere;
			if (shown) {
				root.style.setProperty('--interaction-mode-pointer', shown);
				root.classList.add('interaction-mode-pointer');
			} else {
				root.classList.remove('interaction-mode-pointer');
				root.style.removeProperty('--interaction-mode-pointer');
			}
		});
	}

	private showThePointer(mode: InteractionMode): void {
		this.context.canvas.style.cursor = mode.pointer();
	}

	onMouseDown(point: cool.SimplePoint, e: MouseEvent): void {
		this.stopPropagating();
		const mode = Interaction.modeOn();
		if (!mode) return;
		this.holdThePane(point);
		mode.mouseDown(this.inTheDocument(point), MouseControl.readModifier(e));
		this.containerObject.requestReDraw();
	}

	onMouseMove(
		point: cool.SimplePoint,
		_dragDistance: number[],
		e: MouseEvent,
	): void {
		this.stopPropagating();
		const mode = Interaction.modeOn();
		if (!mode) return;

		// a finger that moves is on the screen; a mouse tells whether its button is down
		const touched =
			typeof TouchEvent !== 'undefined' && e instanceof TouchEvent;
		const pressed = touched || (e.buttons & 1) === 1;
		mode.mouseAt(
			this.inTheDocument(point),
			MouseControl.readModifier(e),
			pressed,
		);
		this.showThePointer(mode);
		this.containerObject.requestReDraw();

		// the view scrolls on by itself while a drag stands near an edge of it, or outside
		if (!pressed) return;
		const onCanvas = point.clone();
		onCanvas.pX += this.myTopLeft[0];
		onCanvas.pY += this.myTopLeft[1];
		app.map.fire('handleautoscroll', {
			pos: { x: onCanvas.cX, y: onCanvas.cY },
			map: app.map,
		});
	}

	onMouseUp(point: cool.SimplePoint, e: MouseEvent): void {
		this.stopPropagating();
		const mode = Interaction.modeOn();
		app.map.fire('scrollvelocity', { vx: 0, vy: 0 });
		const at = this.inTheDocument(point);
		this.releaseThePane();
		if (!mode) return;
		const dragged = this.containerObject.isDraggingSomething();
		mode.mouseUp(at, MouseControl.readModifier(e), dragged);
		// A release that ended the mode ends its press too, so the click the browser reports
		// after it reaches nothing under the mode. A drag is followed by no click.
		if (!dragged && !Interaction.modeOn()) this.containerObject.cancelPress();
		this.containerObject.requestReDraw();
	}

	/*
		Once a mode is on, the mouse leaves the section that was under it before, and the sections
		bound to the tiles hear that leave, this one first. That leave is theirs and goes on to them.
	*/
	onMouseLeave(): void {
		if (this.containerObject.targetSection !== this.name) return;
		this.stopPropagating();
		Interaction.modeOn()?.mouseLeft();
		this.containerObject.requestReDraw();
	}

	// The mode takes no other event of the page, and the sections below get none of them either.
	onMouseEnter(): void {
		this.stopPropagating();
	}
	onClick(): void {
		this.stopPropagating();
	}
	onMiddleClick(): void {
		this.stopPropagating();
	}
	onDoubleClick(): void {
		this.stopPropagating();
	}
	onMouseWheel(): void {
		this.stopPropagating();
	}
	onMultiTouchStart(): void {
		this.stopPropagating();
	}
	onMultiTouchMove(): void {
		this.stopPropagating();
	}
	onMultiTouchEnd(): void {
		this.stopPropagating();
	}
	onDrop(): void {
		this.stopPropagating();
	}

	onDragCancel(): void {
		this.releaseThePane();
		app.map.fire('scrollvelocity', { vx: 0, vy: 0 });
		Interaction.modeOn()?.dragCancelled();
		this.containerObject.requestReDraw();
	}

	/// Draws what the mode shows, and shows the step it is at in the bar.
	onDraw(): void {
		const on = Interaction.modeOn();
		if (on) InteractionModeBar.show(on.step());
		const mode = on ?? InteractionModeSection.lastMode;
		if (!mode) return;

		mode.draw(this);
	}
}
