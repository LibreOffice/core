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
	MouseControl class is for handling mouse events if no other section (bound to tiles)
	handles it. This section is responsible for sending events to core side.
	This section is bound to tiles section. Tiles section represents the document view.
	Since this MouseControl class will handle mouse events that need to be sent to the core side,
	binding this class to tiles is normal. This class shouldn't cover all the canvas but only the document area.
*/

enum MouseSelecting {
	Nothing,
	Text,
	Cells,
}

// A click: where it is, with its mouse buttons and keyboard modifier.
interface MouseClickInfo {
	sendingPosition: cool.SimplePoint;
	buttons: number;
	modifier: number;
}

class MouseControl extends CanvasSectionObject {
	zIndex: number = app.CSections.MouseControl.zIndex;
	drawingOrder: number = app.CSections.MouseControl.drawingOrder;
	processingOrder: number = app.CSections.MouseControl.processingOrder;
	boundToSection: string = app.CSections.Tiles.name;

	mouseMoveTimer: any | null = null;
	clickTimer: any | null = null;
	currentPosition: cool.SimplePoint = new cool.SimplePoint(0, 0);
	clickCount: number = 0;
	pendingClickInfo: any | null = null;
	positionOnMouseDown: cool.SimplePoint | null = null;
	// The keyboard modifier that was held when the button went down.
	modifierOnMouseDown: number = 0;
	localPositionOnMouseDown: cool.SimplePoint | null = null;
	mouseDownSent: boolean = false;

	/// What a drag selects here, without the server, if anything.
	private selecting: MouseSelecting = MouseSelecting.Nothing;
	/// Whether the press came from a section whose drag the engine handles.
	private pressForEngine: boolean = false;
	// the cell of a table a drag that selects cells started in, and the one it reached last;
	// null while no such drag runs
	private cellsFrom: { column: number; row: number } | null = null;
	private cellsTo: { column: number; row: number } | null = null;

	// A press inside the selection drags the selection, which only a clear drag does: the pointer
	// moves further than selectionDragDistance CSS pixels, or the button is held still for
	// selectionDragHoldTime milliseconds before the pointer moves. A slight slip of a touchpad
	// press stays a click.
	private static readonly selectionDragDistance = 10;
	private static readonly selectionDragHoldTime = 300;
	// Whether the press landed inside this view's selection.
	private pressedInSelection: boolean = false;
	/// Whether the button went down on the read-only side of the compare view. Such a press, its
	/// drag and its release reach nothing in the document.
	private pressOnReadOnlySide: boolean = false;
	// When the button went down, and when the first drag move of this press arrived, both in
	// milliseconds since the epoch. The second is zero until a drag move arrives.
	private timeOfPress: number = 0;
	private timeOfFirstDragMove: number = 0;

	/// The selection this press is carrying, where the press marked the object itself. Null
	/// while no such drag is running.
	private carrying: SelectionSection | null = null;
	/// The selection this press draws by a drag on the empty page, a frame or another kind; null
	/// while none is drawn.
	private dragSelect: DragSelect | null = null;

	// The last mouse position during a button-down drag, in canvas-local
	// coordinates that do not include the scroll offset, together with the
	// keyboard modifier that was active then. Kept so the drag position can be
	// recomputed and re-sent when the view scrolls under a stationary mouse.
	lastDragLocalPoint: cool.SimplePoint | null = null;
	lastDragModifier: number = 0;

	inSwipeAction: boolean = false;
	swipeVelocity: number[] = [0, 0];
	swipeTimeStamp: number = 0;
	amplitude: number[] = [0, 0];
	touchstart: number = 0;

	// Section-local position of the previous touchmove during a one-finger drag.
	lastTouchDragPoint: cool.SimplePoint | null = null;

	/// The modifier keys held, as the engine numbers them, as the last mouse move or key said.
	private keysHeld: number = 0;
	/// Follows the modifier keys, so the pointer shows at once what a drag would do.
	private keyFollower: (event: KeyboardEvent) => void;
	/// Lets go of the modifier keys when the window loses focus. The release of a key in another
	/// window never reaches this one.
	private focusLoser: () => void;

	constructor(name: string) {
		super(name);
		this.keyFollower = (event: KeyboardEvent) => {
			if (['Shift', 'Control', 'Alt', 'Meta'].indexOf(event.key) < 0) return;
			this.followTheKeys(Interaction.modifiersOf(event));
		};
		this.focusLoser = () => this.followTheKeys(0);
		window.addEventListener('keydown', this.keyFollower, true);
		window.addEventListener('keyup', this.keyFollower, true);
		window.addEventListener('blur', this.focusLoser);
	}

	onRemove(): void {
		window.removeEventListener('keydown', this.keyFollower, true);
		window.removeEventListener('keyup', this.keyFollower, true);
		window.removeEventListener('blur', this.focusLoser);
	}

	/// Takes these as the modifier keys held, and shows at once what a drag or a click would do
	/// with them.
	private followTheKeys(keys: number): void {
		this.keysHeld = keys;
		this.followTheLassoPointer();
		// the hyperlink under the mouse is highlighted, and the pointer over the selection is
		// the hand, while a click would follow it
		RenderGeometrySection.redrawWhenHitMoved();
		GraphicSelection.selectionSection?.followTheLinkKey();
	}

	static readModifier(e: MouseEvent) {
		let modifier = 0;
		const shift = e.shiftKey ? app.UNOModifier.SHIFT : 0;
		const ctrl = e.ctrlKey ? app.UNOModifier.CTRL : 0;
		const alt = e.altKey ? app.UNOModifier.ALT : 0;
		const cmd = e.metaKey ? app.UNOModifier.CTRLMAC : 0;
		modifier = shift | ctrl | alt | cmd;

		return modifier;
	}

	/*
		We need to map view coordinates to document coordinates.
		When user clicks at a position on the screen, we have its document coordinate according to
		traditional document view: It starts from top-left and ends at bottom-right. Now the new ViewLayouts
		can paint multiple parts at the same time and they can paint objects in different locations than the objects' original positions.
		This means that the point user clicks/taps may not overlap with the document through simple math.
		During this transition phase (to view layouts), we need both point.pX and point.vX properties. Later, we may use only vX, vY etc.

		This function should be used only for real user interactions. If you want to simulate a click at a certain position, call _postMouseEvent directly.

		The tickets get the number of the message, and none when no message goes out.
	*/
	private postCoreMouseEvent(
		eventType: string,
		point: cool.SimplePoint,
		clickCount: number,
		buttons: number,
		modifier: number,
		tickets: cool.InputTicket[] = [],
	) {
		const viewToDocumentPos = MouseControl.toDocumentPoint(point);

		if (Number.isNaN(viewToDocumentPos.x) || Number.isNaN(viewToDocumentPos.y))
			return;
		else {
			app.map._docLayer._postMouseEvent(
				eventType,
				viewToDocumentPos.x,
				viewToDocumentPos.y,
				clickCount,
				buttons,
				modifier,
				tickets,
			);
		}
	}

	// The place on the page under a point of the mouse position, which the active view layout
	// may lay out in several pages side by side. Either coordinate is NaN when no page is there.
	private static toDocumentPoint(point: cool.SimplePoint): cool.SimplePoint {
		// The mouse position on a sheet is a place on the sheet already, with the frozen panes and
		// the direction of the sheet taken in.
		if (app.map.getDocType() === 'spreadsheet') return point.clone();

		Util.ensureValue(app.activeDocument);
		return app.activeDocument.activeLayout.canvasToDocumentPoint(
			MouseControl.toCanvasPoint(point),
		);
	}

	// The point on the canvas html element under a point of the mouse position.
	private static toCanvasPoint(point: cool.SimplePoint): cool.SimplePoint {
		const canvasPoint = point.clone();
		Util.ensureValue(app.activeDocument);

		canvasPoint.pX +=
			-app.activeDocument.activeLayout.viewedRectangle.pX1 +
			app.sectionContainer.getDocumentAnchor()[0];
		canvasPoint.pY +=
			-app.activeDocument.activeLayout.viewedRectangle.pY1 +
			app.sectionContainer.getDocumentAnchor()[1];

		return canvasPoint;
	}

	// Whether a point of the mouse position lies on the side of the compare view that only shows
	// the original. Input there leaves the document as it is.
	private static isOnReadOnlySide(point: cool.SimplePoint): boolean {
		const layout = app.activeDocument?.activeLayout;
		if (!layout || layout.type !== 'ViewLayoutCompareChanges') return false;
		return (layout as ViewLayoutCompareChanges).isReadOnlyAt(
			MouseControl.toCanvasPoint(point),
		);
	}

	/*
		Hands a press that landed on a section over to the document, so that the menu is about
		what lies under it on the page. A section is told where the press landed inside it, while
		the document wants to know where that is on the page.
	*/
	public static contextMenuFrom(
		section: CanvasSectionObject,
		point: cool.SimplePoint,
		e: MouseEvent,
	): void {
		const activeDocument = app.activeDocument;
		if (!activeDocument || !activeDocument.mouseControl) return;

		const mouseControl = activeDocument.mouseControl;
		point.pX = section.myTopLeft[0] + point.pX - mouseControl.myTopLeft[0];
		point.pY = section.myTopLeft[1] + point.pY - mouseControl.myTopLeft[1];
		mouseControl.refreshPosition(point);
		mouseControl.onContextMenu(point, e);
	}

	public onContextMenu(point: cool.SimplePoint, e: MouseEvent): void {
		// We need this to prevent native context menu.
		e.preventDefault();

		// We will remove below ones after we remove map HTML element.
		e.stopPropagation();
		e.stopImmediatePropagation();

		if (MouseControl.isOnReadOnlySide(point)) return;

		const buttons = app.LOButtons.right;
		const modifier = MouseControl.readModifier(e);

		// A double-click (count=2) is deferred by the 250ms timer.
		// If the user right-clicks before it fires, flush it now.
		this.flushPendingClick();

		if (modifier === 0) {
			this.postCoreMouseEvent(
				'buttondown',
				this.currentPosition,
				1,
				buttons,
				modifier,
			);
		}
	}

	// Transforms a point in document coordinates (twips) into a css-pixel
	// position, either relative to the browser page or within the canvas.
	private _documentToCssPosition(
		pagePosition: cool.SimplePoint,
		browserPage: boolean,
	): cool.PointLike {
		Util.ensureValue(app.activeDocument);
		let docTLx = app.activeDocument.activeLayout.viewedRectangle.pX1;
		let docTLy = app.activeDocument.activeLayout.viewedRectangle.pY1;
		if (app.map.getDocType() === 'spreadsheet') {
			if (app.isXOrdinateInFrozenPane(pagePosition.pX)) {
				docTLx = 0;
			}

			if (app.isYOrdinateInFrozenPane(pagePosition.pY)) {
				docTLy = 0;
			}
		}
		pagePosition.pX -= docTLx;
		pagePosition.pY -= docTLy;
		// A sheet laid out right to left is shown mirrored, as its tiles are.
		if (app.map._docLayer.isCalcRTL())
			pagePosition.pX = this.size[0] - pagePosition.pX;
		pagePosition.pX += this.containerObject.getDocumentAnchor()[0];
		pagePosition.pY += this.containerObject.getDocumentAnchor()[1];
		if (browserPage) {
			const boundingClientRectangle =
				this.context.canvas.getBoundingClientRect();
			return {
				x: pagePosition.cX + boundingClientRectangle.x,
				y: pagePosition.cY + boundingClientRectangle.y,
			};
		}
		return {
			x: pagePosition.cX,
			y: pagePosition.cY,
		};
	}

	// Gets the mouse position either on browser page or within the
	// canvas in css pixels.
	private _getMousePosition(browserPage: boolean): cool.PointLike {
		return this._documentToCssPosition(
			this.currentPosition.clone(),
			browserPage,
		);
	}

	// Gets the mouse position on browser page in CSS pixels.
	public getMousePagePosition() {
		return this._getMousePosition(true);
	}

	// Gets the mouse position on canvas in CSS pixels.
	public getMouseCanvasPosition() {
		return this._getMousePosition(false);
	}

	// Gets the position of the selected object unless its text is being edited, else of the
	// text caret (Writer, Impress) or active cell (Calc), on the canvas in css pixels, or null
	// when there is no visible cursor.
	public getCursorCanvasPosition(): cool.PointLike | null {
		let rectangle: cool.SimpleRectangle | null = null;
		if (
			GraphicSelection.hasActiveSelection() &&
			GraphicSelection.rectangle &&
			!app.file.textCursor.visible
		) {
			const point = new cool.SimplePoint(
				GraphicSelection.rectangle.x1,
				GraphicSelection.rectangle.y2,
			);
			const position = this._documentToCssPosition(point, false);
			// keep the menu from going above or left of the view
			const [anchorX, anchorY] = this.containerObject.getDocumentAnchor();
			return {
				x: Math.max(position.x, anchorX / app.dpiScale),
				y: Math.max(position.y, anchorY / app.dpiScale),
			};
		}
		if (app.calc.cellCursor.visible) rectangle = app.calc.cellCursor.rectangle;
		else if (app.file.textCursor.visible)
			rectangle = app.file.textCursor.rectangle;

		if (!rectangle) return null;

		// Anchor at the bottom-left corner so the menu opens just below the
		// caret or active cell instead of covering it.
		const point = new cool.SimplePoint(rectangle.x1, rectangle.y2);
		return this._documentToCssPosition(point, false);
	}

	private refreshPosition(point: cool.SimplePoint) {
		// A sheet laid out right to left is shown mirrored, as its tiles are, so its columns
		// count from the right edge.
		const viewX =
			app.map._docLayer.isCalcRTL() ? this.size[0] - point.pX : point.pX;
		const [x, y] = MouseControl.viewToDocument(viewX, point.pY);
		this.currentPosition.pX = x;
		this.currentPosition.pY = y;
	}

	/// Whether a point of the view, which counts from the document anchor, lies in a frozen pane
	/// of a sheet, across and down.
	public static frozenAt(x: number, y: number): boolean[] {
		if (app.map.getDocType() !== 'spreadsheet') return [false, false];
		return [app.isXOrdinateInFrozenPane(x), app.isYOrdinateInFrozenPane(y)];
	}

	/// The place on the page, in core pixels, of a point of the view, which counts from the
	/// document anchor. The view scrolls, except in a frozen pane of a sheet: the one that the
	/// point lies in, or the one given across and down.
	public static viewToDocument(
		x: number,
		y: number,
		frozen: boolean[] = MouseControl.frozenAt(x, y),
	): number[] {
		Util.ensureValue(app.activeDocument);
		const viewed = app.activeDocument.activeLayout.viewedRectangle;
		return [x + (frozen[0] ? 0 : viewed.pX1), y + (frozen[1] ? 0 : viewed.pY1)];
	}

	/*
		Shows the lasso pointer where a drag would now draw a lasso, as a modifier key went down
		or up while the mouse stands still, and takes it away where it no longer would. Every other
		pointer is left as the section under the mouse set it, and a mode sets its own.
	*/
	private followTheLassoPointer(): void {
		const canvas = this.context.canvas;
		if (!canvas.matches(':hover') || Interaction.modeOn()) return;
		const at = new cool.Point(this.currentPosition.x, this.currentPosition.y);
		const lasso =
			LassoSelect.drawnWith(this.keysHeld) &&
			!this.containerObject.isDraggingSomething() &&
			LassoSelect.mayBeginAt(at) &&
			RenderGeometrySection.pointerAt(at.x, at.y) === 'default';
		// the page writes the pointer back in a form of its own, quotes added
		const shown = canvas.style.cursor.indexOf(LassoSelect.pointerImage) >= 0;
		if (lasso && !shown) canvas.style.cursor = LassoSelect.pointer();
		else if (!lasso && shown) this.setCursorType();
	}

	private setCursorType() {
		/*
			The shapes the client holds can say what lies under the mouse, so while they answer for
			the pointer it is set from them and the engine is not asked. The answer arrives with the
			mouse event.
		*/
		// On a sheet the cells set their own pointer, except over an object.
		const overTheCells = (): boolean =>
			app.map._docLayer._docType === 'spreadsheet' &&
			RenderGeometrySection.objectIdAt(
				this.currentPosition.x,
				this.currentPosition.y,
			) === undefined;
		if (RenderGeometrySection.answersPointer() && !overTheCells()) {
			this.context.canvas.classList.remove('spreadsheet-cursor');
			const pointer = RenderGeometrySection.pointerAt(
				this.currentPosition.x,
				this.currentPosition.y,
			);
			let cursor = Cursor.getCustomCursor(pointer) || pointer;
			// a lasso drawn, or one a drag on the empty page would draw with the keys held
			if (
				RenderGeometrySection.dragSelect instanceof LassoSelect ||
				(pointer === 'default' &&
					!this.containerObject.isDraggingSomething() &&
					LassoSelect.drawnWith(this.keysHeld) &&
					LassoSelect.mayBeginAt(
						new cool.Point(this.currentPosition.x, this.currentPosition.y),
					))
			)
				cursor = LassoSelect.pointer();
			if (this.context.canvas.style.cursor !== cursor)
				this.context.canvas.style.cursor = cursor;
			return;
		}

		const corePointer = app.map._docLayer._coreMousePointer;

		if (app.map._docLayer._docType === 'spreadsheet') {
			// Core asks for a hand cursor over hyperlinks etc. The
			// 'spreadsheet-cursor' class ('cursor: cell !important') would
			// override the inline pointer core sets, so drop the class to let
			// it show.
			if (corePointer === 'pointer') {
				const change =
					this.context.canvas.style.cursor !== 'pointer' ||
					this.context.canvas.classList.contains('spreadsheet-cursor');
				if (change) {
					this.context.canvas.classList.remove('spreadsheet-cursor');
					this.context.canvas.style.cursor = 'pointer';
				}
				return;
			}

			const textCursor =
				app.file.textCursor.visible &&
				app.calc.cellCursor.rectangle &&
				app.calc.cellCursor.rectangle.pContainsPoint(
					this.currentPosition.pToArray(),
				);

			if (textCursor) {
				const change =
					this.context.canvas.style.cursor !== 'text' ||
					this.context.canvas.classList.contains('spreadsheet-cursor');
				if (change) {
					this.context.canvas.classList.remove('spreadsheet-cursor');
					this.context.canvas.style.cursor = 'text';
				}
			} else {
				const change =
					this.context.canvas.style.cursor !== '' ||
					!this.context.canvas.classList.contains('spreadsheet-cursor');
				if (change) {
					this.context.canvas.style.cursor = '';
					this.context.canvas.classList.add('spreadsheet-cursor');
				}
			}
			return;
		}

		// If the core has set a specific pointer (e.g. 'pointer' for
		// hyperlinks), let it take precedence over our client-side cursor.
		if (corePointer && corePointer !== 'default') return;

		// If we have blinking cursor visible
		// we need to change cursor from default style.
		if (app.file.textCursor.visible) {
			this.context.canvas.style.cursor = 'text';
		} else if (app.map._docLayer._docType === 'presentation') {
			this.context.canvas.style.cursor = '';
		}
	}

	private cancelSwipe() {
		this.inSwipeAction = false;

		if (this.containerObject.getAnimatingSectionName() === this.name)
			this.containerObject.stopAnimating();
	}

	// Scrolls by a core pixel distance, as a scroll the user makes with a finger. Returns
	// true when the view position changed.
	private scrollViewBy(pX: number, pY: number): boolean {
		Util.ensureValue(app.activeDocument);
		const userIsScrolling = true;
		return app.activeDocument.activeLayout.scroll(pX, pY, userIsScrolling);
	}

	onDraw(frameCount?: number, elapsedTime?: number): void {
		if (this.inSwipeAction) {
			const elapsed = Date.now() - this.swipeTimeStamp;
			const delta = [
				this.amplitude[0] * Math.exp(-elapsed / 650),
				this.amplitude[1] * Math.exp(-elapsed / 650),
			];

			if (Math.abs(delta[0]) > 0.2 || Math.abs(delta[1]) > 0.2) {
				if (!this.scrollViewBy(delta[0], delta[1])) this.cancelSwipe();
			} else this.cancelSwipe();
		}
	}

	// Comment from original author:
	/*
		Code and maths for the ergonomic scrolling is inspired by formulas at
		https://ariya.io/2013/11/javascript-kinetic-scrolling-part-2
		Some constants are changed based on the testing/experimenting/trial-error
	*/
	private swipe(e: any): void {
		const pointVelocity = [e.velocityX, e.velocityY];

		if (this.inSwipeAction) {
			this.swipeVelocity[0] += pointVelocity[0];
			this.swipeVelocity[1] += pointVelocity[1];
		} else {
			this.swipeVelocity = pointVelocity;
			this.inSwipeAction = true;
		}

		this.amplitude = [this.swipeVelocity[0] * 0.1, this.swipeVelocity[1] * 0.1];
		this.swipeTimeStamp = Date.now();

		const animatingSection = this.containerObject.getAnimatingSectionName();

		if (!animatingSection) this.startAnimating({ defer: true });

		app.idleHandler.notifyActive();
	}

	public onMouseMove(
		point: cool.SimplePoint,
		dragDistance: Array<number>,
		e: MouseEvent,
	): void {
		// Update the position first so the cursor type is computed for the
		// current mouse location.
		this.refreshPosition(point);
		this.keysHeld = MouseControl.readModifier(e);
		// the place of the mouse on the page, in twips
		app.events.fire('pointeronthepage', {
			x: this.currentPosition.pX / app.twipsToPixels,
			y: this.currentPosition.pY / app.twipsToPixels,
		});

		this.setCursorType();

		// Not while dragging, or it would fire in the middle of a selection.
		if (!this.containerObject.isDraggingSomething())
			OtherViewCellCursorSection.checkHover([
				point.pX + this.myTopLeft[0],
				point.pY + this.myTopLeft[1],
			]);

		if (this.clickTimer) return;

		clearTimeout(this.mouseMoveTimer);

		const count = 1;
		const modifier = MouseControl.readModifier(e);

		if (!this.containerObject.isDraggingSomething()) {
			// The engine hears of a mouse at rest for the pointer and the tooltips it shows. Where
			// the objects here answer for the pointer, the engine shows neither for a hover.
			if (RenderGeometrySection.answersPointer()) return;
			this.mouseMoveTimer = setTimeout(() => {
				this.postCoreMouseEvent(
					'move',
					this.currentPosition,
					count,
					0,
					modifier,
				);
			}, 100);
		} else if (e.type === 'touchmove' && this.lastTouchDragPoint) {
			// For non-touch events, we can select text etc, so we send the mouse button events to core while dragging.
			// Users can scroll the view using keyboard or mouse wheel, or the scroll bars in those devices.
			// On touch devices, dragging (touchmove) is used to scroll the view.
			// We don't send the mouse button down and up events to core while dragging (touchmove). Instead, we scroll the view.
			// Scroll by the finger's travel. A canvas distance is valid in every view layout.
			this.scrollViewBy(
				this.lastTouchDragPoint.pX - point.pX,
				this.lastTouchDragPoint.pY - point.pY,
			);
			this.lastTouchDragPoint = point.clone();
		} else {
			if (this.pressOnReadOnlySide) return;

			this.lastDragLocalPoint = point.clone();
			this.lastDragModifier = modifier;

			// A press that landed on an object nobody had selected yet, and became a drag: in a
			// view that draws from objects the client marks that object and carries it itself,
			// so no drag of the engine's own is begun.
			if (this.carryTheObject(modifier)) return;

			// A press that met no object, and became a drag: in a view that draws from objects the
			// client draws the selection itself, and the engine hears only what it selects.
			if (this.drawTheDragSelect()) {
				point.pX += this.position[0];
				point.pY += this.position[1];
				app.map.fire('handleautoscroll', {
					pos: { x: point.cX, y: point.cY },
					map: app.map,
				});
				app.idleHandler.notifyActive();
				return;
			}

			// A press inside the selection drags the selection itself, so it selects no text
			// here and waits for a clear drag before the engine hears of it.
			if (this.pressedInSelection) {
				if (!this.mouseDownSent && !this.isClearSelectionDrag(dragDistance))
					return;
			}
			// A drag in the edited cell of a table that reaches another cell selects cells.
			else if (this.selectCellsByDrag()) {
				this.autoscrollNear(point);
				app.idleHandler.notifyActive();
				return;
			}
			// A drag that starts in the text being edited selects the text here, while it stays
			// in that text.
			else if (
				(this.selecting === MouseSelecting.Text || this.startSelectingText()) &&
				this.keepsSelectingText()
			) {
				this.autoscrollNear(point);
				RenderManager.dragTextTo(
					this.currentPosition.x,
					this.currentPosition.y,
				);
				app.idleHandler.notifyActive();
				return;
			}
			// A drag that starts on a cell selects the cells here, where the client moves
			// the cell cursor itself.
			else if (
				this.selecting === MouseSelecting.Cells ||
				this.startSelectingCells()
			) {
				this.autoscrollNear(point);
				app.map._docLayer.selectCellsTo(this.currentPosition);
				app.idleHandler.notifyActive();
				return;
			}

			// The button-down goes to core only once the drag has started, but with the
			// modifier held at the press. A key pressed later, such as Ctrl to copy,
			// reaches core with the moves and the button-up.
			if (!this.mouseDownSent && this.positionOnMouseDown) {
				// The context toolbar belongs to the selection being dragged away. It shows again
				// once the drag is over.
				if (this.pressedInSelection) app.map.contextToolbar?.hideForDrag();

				this.postCoreMouseEvent(
					'buttondown',
					this.positionOnMouseDown,
					count,
					app.LOButtons.left,
					this.modifierOnMouseDown,
				);
				this.mouseDownSent = true;
			}

			this.autoscrollNear(point);

			this.postCoreMouseEvent(
				'move',
				this.currentPosition,
				count,
				app.LOButtons.left,
				modifier,
			);

			this.showShapeDragPreview(dragDistance);
		}

		app.idleHandler.notifyActive();
	}

	// Shows unselected shapes drag preview
	private showShapeDragPreview(dragDistance: number[]): void {
		// Do not show in edit mode of inner edit engine
		if (app.file.textCursor.visible || TextSelections.isActive()) return;

		const handles = GraphicSelection.handlesSection;
		if (!handles?.sectionProperties?.svg) return;
		if (handles?.sectionProperties?.hasVideo) return;
		if (!GraphicSelection.extraInfo?.isDraggable) return;

		// Pointer's current offset from drag start, in core pixels.
		handles.sectionProperties.lastDragDistance = [
			dragDistance[0],
			dragDistance[1],
		];
		this.containerObject.requestReDraw();

		handles.sectionProperties.svg.style.left =
			String((handles.myTopLeft[0] + dragDistance[0]) / app.dpiScale) + 'px';
		handles.sectionProperties.svg.style.top =
			String((handles.myTopLeft[1] + dragDistance[1]) / app.dpiScale) + 'px';
		handles.sectionProperties.svg.style.opacity = '0.5';
		handles.showSVG();
	}

	/*
		Carries the object the press landed on, where the client draws the document from objects
		and the press has turned into a drag. The object is marked first, which puts the section
		that draws a selection there, and that section is then told where the drag goes. Answers
		whether the drag is being carried here, so that nothing of it is sent to the engine.
	*/
	private carryTheObject(modifier: number): boolean {
		if (this.mouseDownSent) return false;
		if (!this.positionOnMouseDown) return false;
		if (!RenderGeometrySection.answersPointer()) return false;
		if (app.file.textCursor.visible) return false;

		if (!this.carrying) {
			// Which object a drag that begins there takes hold of is the context's business.
			const hit = RenderGeometrySection.objectIdAt(
				this.positionOnMouseDown.x,
				this.positionOnMouseDown.y,
			);
			if (hit === undefined) return false;

			// where the press is, for a context that asks, the one of an object active in place
			GraphicSelection.pressedAt = new cool.Point(
				this.positionOnMouseDown.x,
				this.positionOnMouseDown.y,
			);
			const objectId = Interaction.context().takesHoldFor(hit, modifier);
			if (objectId === undefined) return false;

			// While an undo or a redo is on its way the objects stand where only the engine's
			// answer tells, so the drag carries nothing then and nothing of it goes to the engine.
			if (ChangeOutbox.undoOnItsWay()) {
				GraphicSelection.selectionSection?.showTheHoldBack();
				return true;
			}

			GraphicSelection.selectObjects([objectId]);
			GraphicSelection.updateSelectionSection();

			this.carrying = GraphicSelection.selectionSection;
			if (!this.carrying) return false;

			this.carrying.beginCarrying(this.positionOnMouseDown);
		}

		this.carrying.carryTo(this.currentPosition);
		return true;
	}

	/*
		Draws the selection a drag that began on the empty page makes, from where the press landed
		to the mouse, where the press was no press of the engine's or in the selection and a kind
		of drag selection begins with it. Answers whether it is drawn here, so that nothing of the
		drag goes to the engine.
	*/
	private drawTheDragSelect(): boolean {
		if (!this.dragSelect) {
			const press = this.positionOnMouseDown;
			if (this.mouseDownSent || !press || this.pressedInSelection) return false;
			const at = new cool.Point(press.x, press.y);
			this.dragSelect =
				FrameSelect.begins(at, this.modifierOnMouseDown) ??
				LassoSelect.begins(at, this.modifierOnMouseDown);
			if (!this.dragSelect) return false;
			RenderGeometrySection.dragSelect = this.dragSelect;
		}

		this.dragSelect.dragTo(
			new cool.Point(this.currentPosition.x, this.currentPosition.y),
		);
		this.containerObject.requestReDraw();
		return true;
	}

	/// Selects what the drag selection holds, where finish is set, and takes it away either way.
	private stopTheDragSelect(finish: boolean): void {
		const dragSelect = this.dragSelect;
		if (!dragSelect) return;

		this.dragSelect = null;
		RenderGeometrySection.dragSelect = null;
		// The drag was scrolling the view while it reached past the edge.
		app.map.fire('scrollvelocity', { vx: 0, vy: 0 });
		this.containerObject.requestReDraw();

		const selection = finish ? dragSelect.selects() : undefined;
		if (!selection) return;
		GraphicSelection.selectObjects(selection);
		GraphicSelection.updateSelectionSection();
	}

	/// Lets a carried object go where it now stands, or lets it be, and forgets it either way.
	private stopCarrying(finish: boolean): void {
		if (!this.carrying) return;

		if (finish) this.carrying.finishCarrying(this.currentPosition);
		else this.carrying.cancelCarrying();

		this.carrying = null;
	}

	// Whether a drag from inside the selection moves the selection. In the text edited here
	// only the distance counts, because a slow click often slips a few pixels.
	private isClearSelectionDrag(dragDistance: Array<number>): boolean {
		if (!this.timeOfFirstDragMove) this.timeOfFirstDragMove = Date.now();

		const distance =
			Math.hypot(dragDistance[0], dragDistance[1]) / app.dpiScale;
		if (distance > MouseControl.selectionDragDistance) return true;
		return (
			!MouseControl.editsTextHere() &&
			this.timeOfFirstDragMove - this.timeOfPress >=
				MouseControl.selectionDragHoldTime
		);
	}

	/// Whether the document was told to drag as well, which it then has to be told to stop.
	public startedDocumentDrag(): boolean {
		return this.mouseDownSent;
	}

	/*
		The drag is off: the copy of the shape that followed the mouse goes back, and nothing more
		of this press is sent to the document - the button coming up would otherwise finish a drag
		that is no longer wanted.
	*/
	onDragCancel(): void {
		DropCaretSection.hide();
		this.stopCarrying(false);
		this.stopTheDragSelect(false);
		this.cellsFrom = null;
		this.cellsTo = null;
		this.hideShapeDragPreview();
		this.stopSelecting();
		this.mouseDownSent = false;
		this.positionOnMouseDown = null;
		this.lastDragLocalPoint = null;
		this.pressedInSelection = false;
	}

	private hideShapeDragPreview(): void {
		const handles = GraphicSelection.handlesSection;
		if (!handles?.sectionProperties?.svg) return;

		handles.sectionProperties.lastDragDistance = [0, 0];

		handles.sectionProperties.svg.style.opacity = '1';
		handles.hideSVG();
	}

	// Called whenever the document scrolls or pans. During a button-down drag
	// the mouse can stay still while the view moves, so the mouse now points at
	// a different document position. Recompute that position from the unchanged
	// screen point and re-send the drag move so the selection follows the view.
	public onNewDocumentTopLeft(): void {
		if (this.selecting === MouseSelecting.Text && this.lastDragLocalPoint) {
			this.refreshPosition(this.lastDragLocalPoint);
			if (this.keepsSelectingText()) {
				RenderManager.dragTextTo(
					this.currentPosition.x,
					this.currentPosition.y,
				);
				return;
			}
			// The engine handles the whole drag, starting with the press of the button.
			if (this.positionOnMouseDown) {
				this.postCoreMouseEvent(
					'buttondown',
					this.positionOnMouseDown,
					1,
					app.LOButtons.left,
					this.modifierOnMouseDown,
				);
				this.mouseDownSent = true;
			}
		}

		// a drag selection keeps up with the mouse while the view scrolls under it
		if (this.dragSelect && this.lastDragLocalPoint) {
			this.refreshPosition(this.lastDragLocalPoint);
			this.drawTheDragSelect();
			return;
		}

		if (this.selecting === MouseSelecting.Cells && this.lastDragLocalPoint) {
			this.refreshPosition(this.lastDragLocalPoint);
			app.map._docLayer.selectCellsTo(this.currentPosition);
			return;
		}

		if (!this.mouseDownSent || !this.lastDragLocalPoint) return;

		this.refreshPosition(this.lastDragLocalPoint);

		this.postCoreMouseEvent(
			'move',
			this.currentPosition,
			1,
			app.LOButtons.left,
			this.lastDragModifier,
		);
	}

	/**
	 * Take a press from another section, such as the fill handle, and leave
	 * its drag to the engine.
	 */
	public onMouseDownForEngine(point: cool.SimplePoint, e: MouseEvent): void {
		this.onMouseDown(point, e);
		this.pressForEngine = true;
	}

	onMouseDown(point: cool.SimplePoint, e: MouseEvent): void {
		this.pressForEngine = false;
		// a drag selection whose release never arrived, let go outside the window, ends unused
		this.stopTheDragSelect(false);
		this.refreshPosition(point);

		// A touch that moves scrolls the view on either side, so only a mouse press is held back here.
		this.pressOnReadOnlySide =
			e.type !== 'touchstart' && MouseControl.isOnReadOnlySide(point);
		// A mouse press gives the keyboard to the side under it.
		const layout = app.activeDocument?.activeLayout;
		if (e.type !== 'touchstart' && layout?.type === 'ViewLayoutCompareChanges')
			(layout as ViewLayoutCompareChanges).keyboardOnReadOnlySide =
				this.pressOnReadOnlySide;
		if (this.pressOnReadOnlySide) {
			this.positionOnMouseDown = null;
			this.pressedInSelection = false;
			app.map.focus();
			return;
		}

		this.positionOnMouseDown = this.currentPosition.clone();
		this.modifierOnMouseDown = MouseControl.readModifier(e);
		this.timeOfPress = Date.now();
		this.timeOfFirstDragMove = 0;
		// A press with Shift extends the selection, so it drags no selection.
		this.pressedInSelection =
			e.type !== 'touchstart' &&
			!(this.modifierOnMouseDown & app.UNOModifier.SHIFT) &&
			!!app.activeDocument?.activeView.selectionContains(
				MouseControl.toDocumentPoint(this.positionOnMouseDown),
			);

		if (e.type === 'touchstart') {
			// For swipe action.
			this.localPositionOnMouseDown = point.clone();
			this.lastTouchDragPoint = point.clone();
			this.touchstart = Date.now();
		}
	}

	onMouseUp(point: cool.SimplePoint, e: MouseEvent): void {
		this.refreshPosition(point);

		if (this.pressOnReadOnlySide) {
			this.pressOnReadOnlySide = false;
			return;
		}

		this.stopCarrying(true);
		this.stopTheDragSelect(true);
		this.stopSelecting();
		this.cellsFrom = null;
		this.cellsTo = null;

		this.hideShapeDragPreview();
		DropCaretSection.hide();

		if (this.mouseDownSent) {
			this.postCoreMouseEvent(
				'buttonup',
				this.currentPosition,
				1,
				app.LOButtons.left,
				MouseControl.readModifier(e),
			);

			app.map.fire('scrollvelocity', { vx: 0, vy: 0 });
		} else if (
			this.pressedInSelection &&
			this.positionOnMouseDown &&
			this.containerObject.isDraggingSomething()
		) {
			// A press inside the selection that never became a clear drag is a click there.
			this.answerClick({
				sendingPosition: this.positionOnMouseDown,
				buttons: app.LOButtons.left,
				modifier: this.modifierOnMouseDown,
			});
		} else if (e.type === 'touchend' && this.localPositionOnMouseDown) {
			// For swipe action.
			const diff = new cool.SimplePoint(
				this.localPositionOnMouseDown.x - point.x,
				this.localPositionOnMouseDown.y - point.y,
			);
			const timeDiff = Date.now() - this.touchstart;

			if (timeDiff < 200 && (Math.abs(diff.cX) > 5 || Math.abs(diff.cY) > 5))
				this.swipe({ velocityX: diff.pX, velocityY: diff.pY });
			else if (this.inSwipeAction) this.cancelSwipe();

			this.localPositionOnMouseDown = null;
		}

		this.positionOnMouseDown = null;
		this.lastTouchDragPoint = null;
		this.mouseDownSent = false;
		this.lastDragLocalPoint = null;
		this.pressedInSelection = false;

		// A touch pan is a drag too.
		if (this.containerObject.isDraggingSomething()) app.map.focus();
	}

	onMouseEnter(point: cool.SimplePoint, e: MouseEvent): void {
		if (app.map._docLayer._docType === 'spreadsheet') {
			this.context.canvas.classList.add('spreadsheet-cursor');
		}
		this.context.canvas.style.cursor = '';
	}

	onMouseLeave(point: cool.SimplePoint, e: MouseEvent): void {
		// Normally, we don't change the cursor style on mouse leave.
		// That is responsibility of the new target section.
		// But this is a class name and we need to remove it.
		if (app.map._docLayer._docType === 'spreadsheet') {
			this.context.canvas.classList.remove('spreadsheet-cursor');
			OtherViewCellCursorSection.resetHover();
		}
	}

	public getMobileKeyboardVisibility(): boolean {
		if (!app.map._docLayer) return false;
		else if (app.map._docLayer._docType === 'text') return true;
		else if (app.map._docLayer._docType === 'spreadsheet') {
			const acceptInput =
				app.calc.cellCursor.visible &&
				app.calc.cellCursor.rectangle &&
				app.calc.cellCursor.rectangle.containsPoint(
					this.currentPosition.toArray(),
				);
			return acceptInput as boolean;
		} else
			// editing text in a shape
			return !!(
				app.file.textCursor.visible &&
				GraphicSelection.rectangle?.containsPoint(
					this.currentPosition.toArray(),
				)
			);
	}

	/*
		Answers a single click. Old code always sends the first click, so do we, unless the
		client marks the object or places the caret itself. A press on the text of an object
		starts its edit, which shows here at once where it can. A press outside the edited text
		ends the edit here first.
	*/
	private answerClick(clickInfo: MouseClickInfo): void {
		const { sendingPosition, buttons, modifier } = clickInfo;
		this.endTextEditByPress(clickInfo);
		const textEdit = MouseControl.textEditOfPress(clickInfo);
		if (textEdit !== 'none') this.sendClick(clickInfo, 1, textEdit === 'here');
		else if (
			!this.followLinkAt(sendingPosition, buttons, modifier) &&
			!this.selectCellsByShiftClick(sendingPosition, buttons, modifier) &&
			!this.selectObjectAt(sendingPosition, buttons, modifier) &&
			!this.placeCaretAt(sendingPosition, buttons, modifier) &&
			!this.selectCellsAt(sendingPosition, buttons, modifier)
		)
			this.sendClick(clickInfo, 1);
	}

	/*
		How a single press starts a text edit: 'here' when the edit shows here at once,
		'engine' when the press lands on text whose edit only the engine can start, and
		'none' when it lands off the text. Only a plain left press on the page, with no edit
		running, starts an edit.
	*/
	public static textEditOfPress(
		clickInfo: MouseClickInfo,
	): 'here' | 'engine' | 'none' {
		if (
			!MouseControl.isPlainLeftPress(clickInfo) ||
			app.file.textCursor.visible ||
			!(Interaction.context() instanceof ClassicPageContext)
		)
			return 'none';
		const at = clickInfo.sendingPosition;
		const hitId = RenderGeometrySection.objectIdAt(at.x, at.y);
		if (!RenderManager.pressEditsTextAt(at.x, at.y, hitId)) return 'none';
		return RenderManager.beginTextEditAt(at.x, at.y, hitId) ? 'here' : 'engine';
	}

	/*
		A plain left press outside the text of this view's running edit ends the edit here
		and selects the edited object. The press then counts as one with that object
		selected. Answers whether the edit ended here.
	*/
	private endTextEditByPress(clickInfo: MouseClickInfo): boolean {
		if (
			!MouseControl.isPlainLeftPress(clickInfo) ||
			!app.file.textCursor.visible
		)
			return false;
		const at = clickInfo.sendingPosition;
		if (RenderManager.pressIsInEditedText(at.x, at.y)) return false;
		return ClassicPageContext.endTheEdit();
	}

	/// True for the modifier of a click that follows a hyperlink: Ctrl, or Command on macOS.
	private static followsLink(modifier: number): boolean {
		// On macOS a Ctrl+click is a right click.
		const keys =
			window.L.Browser.mac ?
				app.UNOModifier.CTRLMAC
			:	app.UNOModifier.CTRL | app.UNOModifier.CTRLMAC;
		return (modifier & keys) !== 0;
	}

	/// True for a click with the modifier that follows the hyperlink at that point of the page.
	public static followsLinkAt(x: number, y: number, modifier: number): boolean {
		return (
			MouseControl.followsLink(modifier) &&
			RenderGeometrySection.linkAt(x, y) !== undefined
		);
	}

	/*
		Opens the hyperlink under a click with the key that follows hyperlinks, in a document
		drawn from objects. The geometry holds the URL, so the click stays here and the
		selection is left as it is. A click in the text of the running edit is the engine's.
		Answers whether there was a hyperlink to open.
	*/
	public followLinkAt(
		point: cool.SimplePoint,
		buttons: number,
		modifier: number,
	): boolean {
		if (buttons !== app.LOButtons.left) return false;
		if (!RenderGeometrySection.answersPointer()) return false;
		if (
			app.file.textCursor.visible &&
			RenderManager.pressIsInEditedText(point.x, point.y)
		)
			return false;
		if (!MouseControl.followsLinkAt(point.x, point.y, modifier)) return false;

		app.map.fire('hyperlinkclicked', {
			url: RenderGeometrySection.linkAt(point.x, point.y),
			coordinates: null,
		});
		return true;
	}

	/// True while the keys held make a click follow the hyperlink under it.
	public holdsTheLinkKey(): boolean {
		return MouseControl.followsLink(this.keysHeld);
	}

	/// True while the keys held make a click at that point of the page follow the hyperlink
	/// there.
	public followsLinkWithTheKeysHeldAt(x: number, y: number): boolean {
		return MouseControl.followsLinkAt(x, y, this.keysHeld);
	}

	/// True for a press of the left button alone while the objects here answer for the pointer.
	private static isPlainLeftPress(clickInfo: MouseClickInfo): boolean {
		return (
			clickInfo.buttons === app.LOButtons.left &&
			clickInfo.modifier === 0 &&
			RenderGeometrySection.answersPointer()
		);
	}

	/// Sends a click of the count. With shownHere, the change that the click makes in the
	/// engine shows here already, so each of its messages that goes out holds a ticket.
	private sendClick(clickInfo: any, count: number, shownHere: boolean = false) {
		// Ctrl+click follows the link under the mouse, if there is one.
		if (
			clickInfo.buttons === app.LOButtons.left &&
			count === 1 &&
			MouseControl.followsLink(clickInfo.modifier)
		)
			app.map._docLayer.followNextCursorJump();

		const at = MouseControl.toDocumentPoint(clickInfo.sendingPosition);
		if (Number.isNaN(at.x) || Number.isNaN(at.y)) return;
		MouseControl.sendClickAt(
			at,
			count,
			clickInfo.buttons,
			clickInfo.modifier,
			shownHere,
		);
	}

	/// Sends a click of the count at a place on the page, in twips. With shownHere, the change
	/// that the click makes in the engine shows here already, so each of its messages that goes
	/// out holds a ticket.
	public static sendClickAt(
		at: cool.PointLike,
		count: number,
		buttons: number,
		modifier: number,
		shownHere: boolean = false,
	): void {
		for (const type of ['buttondown', 'buttonup'])
			app.map._docLayer._postMouseEvent(
				type,
				at.x,
				at.y,
				count,
				buttons,
				modifier,
				shownHere ? [new cool.InputTicket()] : [],
			);
	}

	/*
		Answers a click from the geometry the client holds, where the context takes it. The hit
		test is asked at the position of this click, so what is marked is what the click met and
		not what the mouse passed over earlier.

		False where the click is not one for selecting here: another button, a document not drawn
		from objects, a click while a text edit runs, which the engine ends on its own, or one the
		context leaves to the engine. Those take the click path to the engine.
	*/
	private selectObjectAt(
		point: cool.SimplePoint,
		buttons: number,
		modifier: number,
	): boolean {
		if (buttons !== app.LOButtons.left) return false;
		if (!RenderGeometrySection.answersPointer()) return false;
		if (app.file.textCursor.visible) return false;

		// where the press is, for a context that asks, the one of an object active in place
		GraphicSelection.pressedAt = new cool.Point(point.x, point.y);

		const alt = app.UNOModifier.ALT;
		const taken =
			modifier === alt || modifier === (alt | app.UNOModifier.SHIFT) ?
				Interaction.context().altPress(
					RenderGeometrySection.objectIdsAt(point.x, point.y),
					modifier !== alt,
				)
			:	Interaction.context().press(
					RenderGeometrySection.objectIdAt(point.x, point.y),
					modifier,
				);

		// The selection the click made is drawn at once, with its handles, so it can be worked
		// on before the engine reports it.
		if (taken) GraphicSelection.updateSelectionSection();
		return taken;
	}

	/// True while text is edited and the client answers presses in it from the objects it
	/// holds.
	private static editsTextHere(): boolean {
		return (
			app.file.textCursor.visible &&
			(RenderGeometrySection.answersPointer() || MouseControl.drawsTextPages())
		);
	}

	// The commands whose state is 'true' while the engine applies something to the text where
	// the mouse button comes up: Clone Formatting applies the copied format, and the
	// highlighting mode, which choosing a highlighting color without a selection turns on,
	// applies that color.
	private static readonly appliedOnRelease: string[] = [
		'.uno:FormatPaintbrush',
		'.uno:CharBackgroundExt',
	];

	// True when the pages of a text document are drawn from vector primitives, whose text
	// frames the caret can go to here. While a command that applies on release is on, the
	// presses go to the engine.
	private static drawsTextPages(): boolean {
		return (
			RenderManager.kind() === 'text' &&
			!MouseControl.appliedOnRelease.some(
				(command) =>
					app.map.stateChangeHandler?.getItemValue(command) === 'true',
			)
		);
	}

	// The text that a press at (x, y), in document twips, may put the caret in: the object of a
	// slide, or the text frame of a text document page.
	private static textAt(x: number, y: number): number | undefined {
		return MouseControl.drawsTextPages() ?
				RenderManager.textFrameAt(x, y)
			:	RenderGeometrySection.objectIdAt(x, y);
	}

	/// Starts a drag that selects text here when a plain left press landed in the edited text.
	/// Any other press goes to the engine.
	private startSelectingText(): boolean {
		const press = this.positionOnMouseDown;
		if (!press || this.mouseDownSent || this.modifierOnMouseDown !== 0)
			return false;
		if (!MouseControl.editsTextHere()) return false;
		const started = RenderManager.startTextDrag(
			press.x,
			press.y,
			MouseControl.textAt(press.x, press.y),
		);
		if (started) this.selecting = MouseSelecting.Text;
		return started;
	}

	/*
		Selects cells of a table by a drag, in the table context: a drag that selects text in the
		edited cell turns into one that selects cells once it reaches another cell, from the cell
		it started in to the one under the mouse, as in the office. Answers whether the drag
		selects cells.
	*/
	private selectCellsByDrag(): boolean {
		const press = this.positionOnMouseDown;
		if (!press) return false;
		const context = Interaction.context();
		if (!(context instanceof ClassicTableContext)) return false;
		const data = ClassicTableContext.data();
		if (!data) return false;
		const table = ClassicTableContext.layout(data);
		const now = ClassicTableContext.cellAt(
			table,
			this.currentPosition.x,
			this.currentPosition.y,
		);

		if (!this.cellsFrom) {
			if (this.selecting !== MouseSelecting.Text || !now) return false;
			const from = ClassicTableContext.cellAt(table, press.x, press.y);
			if (!from || (from.column === now.column && from.row === now.row))
				return false;
			this.stopSelecting();
			this.cellsFrom = from;
		}

		if (
			now &&
			(!this.cellsTo ||
				now.column !== this.cellsTo.column ||
				now.row !== this.cellsTo.row)
		) {
			this.cellsTo = now;
			context.selectCellRange(this.cellsFrom, now);
		}
		return true;
	}

	/*
		Selects cells of a table by Shift and a click on a cell, in the table context: from the
		cell being edited, or from the cell a selection of cells started at, to the clicked one.
		Answers whether the click was taken so.
	*/
	private selectCellsByShiftClick(
		point: cool.SimplePoint,
		buttons: number,
		modifier: number,
	): boolean {
		if (buttons !== app.LOButtons.left || modifier !== app.UNOModifier.SHIFT)
			return false;
		const context = Interaction.context();
		if (!(context instanceof ClassicTableContext)) return false;
		const data = ClassicTableContext.data();
		if (!data) return false;
		const table = ClassicTableContext.layout(data);
		const to = ClassicTableContext.cellAt(table, point.x, point.y);
		const from =
			MouseControl.editsTextHere() ? ClassicTableContext.editedCell(table)
			: app.map._docLayer._cellSelectionArea ? ClassicTableContext.anchor
			: null;
		if (!from || !to) return false;
		// within the edited cell Shift selects text, which the engine does
		if (
			MouseControl.editsTextHere() &&
			from.column === to.column &&
			from.row === to.row
		)
			return false;
		context.selectCellRange(from, to);
		return true;
	}

	/// True while the drag that selects text here stays in the text it started in. Once it
	/// leaves, the drag stops here, and the engine handles it, starting with the press of the
	/// button. The caret and the selection made here go to the engine first.
	private keepsSelectingText(): boolean {
		const point = this.currentPosition;
		if (!RenderManager.textDragLeavesItsText(point.x, point.y)) return true;
		this.stopSelecting();
		return false;
	}

	/**
	 * Start a range selection of cells where the pressed cell becomes the
	 * anchor.  This is Calc only.
	 */
	private startSelectingCells(): boolean {
		if (!app.map._docLayer.isCalc() || this.pressForEngine) return false;

		const pressedAt = this.positionOnMouseDown;
		if (!pressedAt || this.mouseDownSent || this.modifierOnMouseDown !== 0)
			return false;

		const started = app.map._docLayer.selectCellsFrom(pressedAt);
		if (started) this.selecting = MouseSelecting.Cells;

		return started;
	}

	/// Ends a drag that selects here, if one runs.
	private stopSelecting(): void {
		const selecting = this.selecting;
		if (selecting === MouseSelecting.Nothing) return;
		this.selecting = MouseSelecting.Nothing;
		// The drag was scrolling the view while it reached past the edge.
		app.map.fire('scrollvelocity', { vx: 0, vy: 0 });
		if (selecting === MouseSelecting.Text) RenderManager.endTextDrag();
	}

	/**
	 * Extend the range selection to the cell at point, in core pixels, when
	 * buttons and modifier make the click a Shift+click.
	 *
	 * @returns True when the action is complete here so that the click is
	 *          not to be sent to the engine, otherwise False.
	 */
	private selectCellsAt(
		point: cool.SimplePoint,
		buttons: number,
		modifier: number,
	): boolean {
		if (!app.map._docLayer.isCalc()) return false;
		if (buttons !== app.LOButtons.left || modifier !== app.UNOModifier.SHIFT)
			return false;
		return app.map._docLayer.selectCellsTo(point);
	}

	/**
	 * Scroll the view toward the edge that the point, which is in the
	 * section coordinate, is near or past. The handler stops the scroll
	 * when the point is away from edge.
	 */
	private autoscrollNear(point: cool.SimplePoint): void {
		// Translate point to the canvas coordinate.
		point.pX += this.position[0];
		point.pY += this.position[1];
		app.map.fire('handleautoscroll', {
			pos: { x: point.cX, y: point.cY },
			map: app.map,
		});
	}

	/// Puts the caret where a plain left click lands in the edited text, without the server.
	/// False when the click is for the engine: another button, a modifier, no text edit, or a
	/// point off the text.
	private placeCaretAt(
		point: cool.SimplePoint,
		buttons: number,
		modifier: number,
	): boolean {
		if (buttons !== app.LOButtons.left || modifier !== 0) return false;
		if (!MouseControl.editsTextHere()) return false;
		return RenderManager.placeCaretAt(
			point.x,
			point.y,
			MouseControl.textAt(point.x, point.y),
		);
	}

	/// Selects the word under a double click, or the paragraph under a triple click, without
	/// the server. False when the click is for the engine, as for a single click, or is a
	/// fourth click or more.
	private selectTextAt(clickInfo: MouseClickInfo, count: number): boolean {
		if (clickInfo.buttons !== app.LOButtons.left || clickInfo.modifier !== 0)
			return false;
		if (!MouseControl.editsTextHere()) return false;
		const point = clickInfo.sendingPosition;
		const hitId = MouseControl.textAt(point.x, point.y);
		if (count === 2) return RenderManager.selectWordAt(point.x, point.y, hitId);
		if (count === 3)
			return RenderManager.selectParagraphAt(point.x, point.y, hitId);
		return false;
	}

	/*
		Whether the context takes a double press itself, on the same terms as a single press is
		taken from the geometry the client holds.
	*/
	private doublePressTaken(clickInfo: MouseClickInfo): boolean {
		if (clickInfo.buttons !== app.LOButtons.left || clickInfo.modifier !== 0)
			return false;
		if (!RenderGeometrySection.answersPointer()) return false;
		if (app.file.textCursor.visible) return false;

		const at = clickInfo.sendingPosition;
		return Interaction.context().doublePress(
			RenderGeometrySection.objectIdAt(at.x, at.y),
		);
	}

	// A tap outside the open wizard only puts it away, so the cursor stays and a format picked
	// with nothing selected still applies to the next typed text. A snackbar passes it on.
	private wizardTakesTheTap(): boolean {
		if ((<any>window).mode.desktopView()) return false;
		const wizard = app.map.uiManager.mobileWizard;
		if (!wizard || !wizard.isOpen()) return false;
		const element = document.getElementById('mobile-wizard');
		return !(element && element.classList.contains('snackbar'));
	}

	onClick(point: cool.SimplePoint, e: MouseEvent): void {
		if (this.wizardTakesTheTap()) {
			app.map.fire('closemobilewizard');
			return;
		}

		app.map.fire('closepopups');
		app.map.fire('editorgotfocus');

		if (MouseControl.isOnReadOnlySide(point)) return;

		this.refreshPosition(point);
		this.clickCount++;

		if (!(<any>window).mode.desktopView()) app.map.fire('closemobilewizard');

		// Right click is not supported. And click event doesn't have "buttons" property set. Safe to set it here to default.
		let buttons = app.LOButtons.left;

		let modifier = MouseControl.readModifier(e);
		const sendingPosition = this.currentPosition.clone();

		// Turn ctrl-left-click into right-click for browsers on macOS
		if (window.L.Browser.mac) {
			if (modifier == app.UNOModifier.CTRL && buttons == app.LOButtons.left) {
				modifier = 0;
				buttons = app.LOButtons.right;
			}
		}

		const clickInfo: MouseClickInfo = {
			sendingPosition: sendingPosition,
			buttons: buttons,
			modifier: modifier,
		};

		/*
			Alt goes through the objects under the mouse one press at a time, so two presses close
			together are two steps, not a double press: each is answered at once and none is kept
			to be counted with the next.
		*/
		const alt = app.UNOModifier.ALT;
		if (
			(modifier === alt || modifier === (alt | app.UNOModifier.SHIFT)) &&
			this.selectObjectAt(sendingPosition, buttons, modifier)
		) {
			if (this.clickTimer) app.timerRegistry.clearTimeout(this.clickTimer);
			this.clickTimer = null;
			this.pendingClickInfo = null;
			this.clickCount = 0;
			return;
		}

		/*
			The system counts the clicks of a double or a triple click with its own double click
			time, which is often longer than the timer here. A click that the system counts as the
			second or the third one goes with the clicks before it, also when the timer has sent
			them already, so a slow triple click still selects the paragraph.
		*/
		if (!this.clickTimer && e.detail > 1) {
			this.clickCount = e.detail;
			this.pendingClickInfo = clickInfo;
			this.flushPendingClick();
			return;
		}

		/*
			In a view that draws from objects a second click counts toward a double click only
			close to the first one. One further away is a click of its own, so clicks quickly from
			one object to the next each select their object here.
		*/
		const pending = this.pendingClickInfo?.sendingPosition;
		const reach = 4 * app.dpiScale;
		if (
			this.clickTimer &&
			pending &&
			RenderGeometrySection.answersPointer() &&
			(Math.abs(pending.pX - sendingPosition.pX) > reach ||
				Math.abs(pending.pY - sendingPosition.pY) > reach)
		) {
			this.clickCount--;
			this.flushPendingClick();
			this.clickCount = 1;
		}

		if (this.clickTimer) {
			app.timerRegistry.clearTimeout(this.clickTimer);
			if (this.clickCount === 2 && !(<any>window).mode.desktopView())
				app.map._textInput.requestKeyboardWhenCaretAppears();
		} else {
			app.map._textInput.cancelKeyboardRequest();

			// A second click within the timer counts with this one, and is answered here or
			// sent when the timer runs out.
			this.answerClick(clickInfo);

			// For future: Here, we are checking the window size to determine the view mode, we can also check the event type (touch/click).
			app.map.focus(
				(<any>window).mode.desktopView() ?
					undefined
				:	this.getMobileKeyboardVisibility(),
			);
		}

		this.pendingClickInfo = clickInfo;

		this.clickTimer = app.timerRegistry.setTimeout(
			'clicktimer',
			() => {
				this.flushPendingClick();
			},
			250,
		);
	}

	// Over a hyperlink, the middle button opens it, the same as Ctrl+Click:
	// send a single left-button click carrying the platform's link modifier
	// so core reports the hyperlink. On macOS the link modifier is the
	// command key; elsewhere it is the control key.
	//
	// Elsewhere, the middle button pastes the primary selection, the
	// browser's own default action for the press. Send a plain left click
	// with no modifier first, so the cell or text cursor moves to the
	// pointer before that paste happens, the same as a left click would
	// move it, instead of the paste landing wherever the cursor was left
	// before.
	public onMiddleClick(
		point: cool.SimplePoint,
		e: MouseEvent,
		openHyperlink: boolean,
	): void {
		if (MouseControl.isOnReadOnlySide(point)) return;

		this.refreshPosition(point);

		const modifier =
			openHyperlink ?
				window.L.Browser.mac ?
					app.UNOModifier.CTRLMAC
				:	app.UNOModifier.CTRL
			:	0;

		this.sendClick(
			{
				sendingPosition: this.currentPosition.clone(),
				buttons: app.LOButtons.left,
				modifier: modifier,
			},
			1,
		);

		app.map.focus(
			(<any>window).mode.desktopView() ?
				undefined
			:	this.getMobileKeyboardVisibility(),
		);
	}

	// Send the deferred multi-click immediately and cancel the pending timer.
	private flushPendingClick(): void {
		if (this.clickTimer) {
			app.timerRegistry.clearTimeout(this.clickTimer);
			this.clickTimer = null;
		}

		const clickInfo = this.pendingClickInfo;
		if (clickInfo) {
			if (this.clickCount === 3 && app.map._docLayer.isCalc()) {
				// Also send a double click for a triple click in Calc.
				this.sendClick(clickInfo, 2);
				this.sendClick(clickInfo, 3);
			} else if (this.clickCount > 1) {
				const taken =
					(this.clickCount === 2 && this.doublePressTaken(clickInfo)) ||
					this.selectTextAt(clickInfo, this.clickCount);
				if (!taken) this.sendClick(clickInfo, this.clickCount);
			}
		}

		this.pendingClickInfo = null;
		this.clickCount = 0;
	}

	// Pinch zoom is handled by ZoomControl (a window section that receives the
	// same multi-touch events). Here we only interrupt an ongoing swipe.
	onMultiTouchStart(e: TouchEvent): void {
		if (this.inSwipeAction) this.containerObject.stopAnimating();
	}

	// Click at the given point, so that the insert position is as close to it as possible. The point
	// is local to this section, in core pixels.
	public moveCursorToPoint(point: cool.SimplePoint, modifier: number): void {
		this.refreshPosition(point);

		this.postCoreMouseEvent(
			'buttondown',
			this.currentPosition,
			1,
			app.LOButtons.left,
			modifier,
		);
		this.postCoreMouseEvent(
			'buttonup',
			this.currentPosition,
			1,
			app.LOButtons.left,
			modifier,
		);
	}

	onDrop(position: cool.SimplePoint, e: DragEvent): void {
		if (MouseControl.isOnReadOnlySide(position)) return;

		this.moveCursorToPoint(position, MouseControl.readModifier(e));

		if (app.map._clip && e.dataTransfer) {
			// Always capture the html content separate as we may lose it when we
			// pass the clipboard data to a different context (async calls, f.e.).
			const htmlText = e.dataTransfer.getData('text/html');
			// The apps paste dropped text directly. Files and pictures still go the usual way.
			if (
				window.detect(window.features.engineClipboardProvider) &&
				e.dataTransfer.files.length === 0 &&
				!app.map._clip.isHtmlImage(htmlText)
			) {
				app.map._clip.pasteDropped(
					htmlText,
					e.dataTransfer.getData('text/plain'),
				);
				return;
			}
			app.map._clip.dataTransferToDocument(
				e.dataTransfer,
				/* preferInternal = */ false,
				htmlText,
			);
		}
	}
}
