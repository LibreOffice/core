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
 * VectorManagerBase - What every render manager that draws from vector primitives holds: the
 * images and fonts the content names, the primitive renderer, the listeners that hear of each
 * change of the content, and the objects drawn elsewhere.
 */

abstract class VectorManagerBase extends RenderManagerBase {
	/// How long a request waits for its answer, in milliseconds. After that it is given up, and
	/// what it asked for can be asked for again.
	protected static readonly requestTimeout = 10000;

	/// The images and fonts the content names, each kept for the owners that name it.
	protected _resources = new VectorResourceLoader(
		(owners) => this._resourcesLoaded(owners),
		(checksum) => this._imageSettled(checksum),
	);

	protected readonly _renderer: cool.VectorPrimitiveRenderer =
		new cool.VectorPrimitiveRenderer(
			(checksum) => this._imageFor(checksum),
			(fontId) => this._resources.hasFont(fontId),
			// a picture the client made of a form control is drawn once it has loaded
			() => this._onPictureReady(),
		);

	/// Pictures of 3D scenes at the size the view draws them, for scenes the client does not draw.
	protected _scenePictures = new cool.ScenePictures(
		(message) => app.socket.sendMessage(message),
		() => this._fireChanged([]),
	);

	/// The least and the most milliseconds the line stays idle before a picture of a 3D scene is
	/// fetched ahead. The wait is random in between, so the views of one document do not all
	/// ask the engine at the same moment.
	private static readonly fetchAheadLeast = 500;
	private static readonly fetchAheadMost = 1500;
	private _fetchAheadTimer: ReturnType<typeof setTimeout> | null = null;

	private _changeListeners = new cool.VectorChangeListeners();

	/// The objects left out of the drawing because something else draws them. Its version
	/// tells a drawing kept from before apart from one that matches them.
	protected _drawnElsewhere = new cool.DrawnElsewhere();

	constructor() {
		super();
		cool.Scene3DPainter.beforeSwitch((on) => this._beforeScenesSwitch(on));
		// where WebGL draws the 3D scenes, no pictures of them are asked for
		this._renderer.setScenePictures((key, where) =>
			cool.Scene3DPainter.isOn() ?
				[]
			:	this._scenePictures.piecesFor(key, where),
		);
	}

	/*
		Plans to fetch a picture of a 3D scene the client holds and has none of yet, at the size
		of the zoom now, once the line was idle for a random while. One picture is asked at a
		time, and the next is planned as it comes.
	*/
	protected _planFetchAhead(): void {
		if (this._fetchAheadTimer) clearTimeout(this._fetchAheadTimer);
		const wait =
			VectorManagerBase.fetchAheadLeast +
			Math.random() *
				(VectorManagerBase.fetchAheadMost - VectorManagerBase.fetchAheadLeast);
		this._fetchAheadTimer = setTimeout(() => {
			this._fetchAheadTimer = null;
			// where WebGL draws the 3D scenes, no pictures of them are asked for
			if (cool.Scene3DPainter.isOn()) return;
			if (!this._scenePictures.isIdle() || cool.RequestTracker.anyOut()) {
				this._planFetchAhead();
				return;
			}
			this._scenePictures.fetchAhead(
				this._heldScenes(),
				app.twipsToPixels,
				window.devicePixelRatio || 1,
			);
		}, wait);
	}

	/*
		Where WebGL is to draw the 3D scenes, the pictures of them go, as nothing draws them
		any more, and the previews showing scenes are drawn again with WebGL. Where it stops,
		the scenes near the part shown keep its last drawing as their picture, and the parts
		held are asked for again, as they came without the small first pictures of their
		scenes; the previews of parts with scenes stay as they are until their part comes.
	*/
	private _beforeScenesSwitch(on: boolean): void {
		if (on) {
			this._scenePictures.drop();
			this._renderer.forgetLatestScenePictures();
			// drawn once the switch is done, so WebGL draws their scenes
			setTimeout(() => this._redrawScenePreviews(), 0);
			return;
		}
		if (cool.Scene3DPainter.isOn()) this._keepLastDrawings();
		this._keepScenePreviewsUntilPartsCome();
		// asked once the switch is done, so the requests no longer say WebGL draws the scenes
		setTimeout(() => this._askHeldPartsAgain(), 0);
	}

	/// Draw again the previews of the parts held that have 3D scenes.
	protected _redrawScenePreviews(): void {
		// a manager without previews draws none
	}

	/// The previews of the parts held that have 3D scenes stay as they are until the part comes
	/// whole again.
	protected _keepScenePreviewsUntilPartsCome(): void {
		// a manager without previews keeps none
	}

	/// Keep the drawings WebGL makes now of the 3D scenes near the part shown as their pictures.
	protected _keepLastDrawings(): void {
		// a manager without parts holds no scenes
	}

	/// Ask for every part held again, whole.
	protected _askHeldPartsAgain(): void {
		// a manager without parts holds no scenes
	}

	/// The 3D scenes in the content the client holds.
	protected _heldScenes(): Iterable<cool.HeldScene> {
		return [];
	}

	override useResourcesOf(owner: string, objects: cool.SlideObject[]): void {
		this._resources.add(owner, (walker) => walker.walkObjects(objects));
	}

	override useOnlyResourcesOf(
		owner: string,
		objects: cool.SlideObject[],
	): void {
		this._resources.replace(owner, (walker) => walker.walkObjects(objects));
	}

	override releaseResourcesOf(owner: string): void {
		this._resources.release(owner);
	}

	/**
	 * Send the client zoom to the engine, which needs it to find the cell
	 * under a click. No tiles are asked for here.
	 */
	override update(): void {
		app.map._docLayer._sendClientZoom();
	}

	/*
		Register a callback fired whenever the content changes. It is handed the ids of the
		objects an answer from the engine replaced, an empty list where the change was made here
		and the engine answered nothing, and nothing at all where everything may have changed.
		inputSequence is the newest input of this view that an answer reflects.
	*/
	override onVectorChanged(callback: VectorChangeListener): void {
		this._changeListeners.add(callback);
	}

	/// Forget a callback registered with onVectorChanged.
	override offVectorChanged(callback: VectorChangeListener): void {
		this._changeListeners.remove(callback);
	}

	protected _fireChanged(answered?: number[], inputSequence?: number): void {
		this._changeListeners.fire(answered, inputSequence);
	}

	/// Draw again what the client changed in place, such as the objects after a drag.
	override changedHere(): void {
		this._fireChanged([]);
	}

	/// The objects to leave out of the drawing from now on, since they are drawn elsewhere. An
	/// empty list leaves nothing out.
	override drawnElsewhere(objectIds: number[]): void {
		this._drawnElsewhere.set(objectIds);
	}

	override drawnElsewhereVersion(): number {
		return this._drawnElsewhere.version();
	}

	/// Cache a fetched image, or mark it unavailable when it is missing or fails to decode.
	override handleVectorRenderingGraphicsResponse(
		values: cool.VectorRenderingGraphicsResponse,
	): void {
		if (values.picture !== undefined) {
			this._scenePictures.handle(values);
			this._planFetchAhead();
		} else this._resources.handleImage(values);
	}

	/// Register a fetched font as a FontFace, which is drawn with once it loads.
	override handleVectorRenderingFontResponse(
		values: cool.VectorRenderingFontResponse,
	): void {
		this._resources.handleFont(values);
	}

	/// Forget the requests that wait for an answer, whichever tracker holds them. An answer to
	/// a request sent before the connection dropped never comes, and every request went over
	/// that connection.
	override forgetRequestsInFlight(): void {
		cool.RequestTracker.forgetEverywhere();
	}

	/// Release the decoded images and what the renderer keeps between draws. What is still
	/// needed is asked for again. The fonts stay registered, since they are few and small.
	override reclaimGraphicsMemory(): void {
		this._resources.dropImages();
		this._scenePictures.drop();
		this._renderer.releaseScratchCanvases();
		this._renderer.forgetLatestScenePictures();
		this._renderer.releaseColorChangedImages();
	}

	/// The width of a string as the renderer draws the run, so predicted widths match the
	/// screen.
	protected _textMeasure(): cool.TextRunMeasure {
		return cool.canvasTextMeasure((fontId) => this._resources.hasFont(fontId));
	}

	/// The image the renderer draws for the checksum, or undefined while it is not decoded.
	protected _imageFor(checksum: number): HTMLImageElement | undefined {
		return this.imageFor(checksum);
	}

	override imageFor(checksum: number): HTMLImageElement | undefined {
		return this._resources.image(checksum);
	}

	/// An image or a font that the content names has loaded, for the owners that name it, or
	/// undefined when no owner does. It changes nothing at the engine, so no object is answered.
	protected _resourcesLoaded(_owners: Set<string> | undefined): void {
		this._fireChanged([]);
	}

	/// An image decoded or turned out to be unavailable.
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	protected _imageSettled(_checksum: number): void {}

	/// A picture the renderer made of a form control has loaded.
	protected _onPictureReady(): void {
		this._fireChanged([]);
	}
}
