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
 * VectorPartManagerBase - Draws the parts of a document, slides or text document pages, from
 * vector primitives.
 *
 * It owns the vector data of each part. A part is fetched and decoded only once, kept up to date
 * by deltas, and the change listeners hear of each change. The typing, caret moves and
 * selections done here before the engine answers work on the cached primitives. The subclass
 * says where the caret is and which entry a press lands in. A vector-rendered document has no
 * bitmap tile grid, so the tile methods stay the no-ops of RenderManagerBase.
 */

/// The part and the entry that a predicted edit went into.
interface PredictedEditKey {
	partId: cool.VectorPartGuid;
	/// The id of the edited entry.
	objectId: number;
}

/// A predicted edit the server has not acknowledged yet.
type PredictedTextEdit = cool.KeyedEdit<PredictedEditKey>;

/// Where a press puts the caret: the edit target, the entry and the logical caret in it.
interface CaretPress {
	target: EditTarget;
	entryId: number;
	logical: cool.LogicalCaret;
}

/// The text that a press lands in: the edit target, the entry, its text, and the point of the
/// press in the twips of the entry.
interface PressedText {
	target: EditTarget;
	entryId: number;
	text: cool.ObjectText;
	x: number;
	y: number;
}

/// The cached tree and caret that a predicted edit works on.
interface EditTarget {
	tree: cool.PredictionTree;
	caret: cool.SimpleRectangle;
	logical: cool.LogicalCaret | null;
	/// The id of the entry that holds the caret, where the caret names its entry. Undefined
	/// where the rectangle of the caret finds the entry.
	entryId?: number;
}

/// A 3D scene of a part held: the part, the object whose drawing holds it, its node, and the area
/// of the engine's own picture of it, as a, b, c, d, e and f of the mapping of the unit square in
/// the coordinates of the node.
interface SceneOfAPart {
	held: cool.HeldScene;
	data: cool.VectorPrimitivesData;
	objectId: number;
	node: cool.ScenePrimitive;
	area: number[];
}

/// Objects deleted here that the engine has not reported gone yet: the part they were in, their
/// ids, and the time after which the part is asked for again.
interface DeletedHere {
	partId: cool.VectorPartGuid;
	objectIds: Set<number>;
	timer: ReturnType<typeof setTimeout>;
}

/// The entry of a text edit that ended here, moved to an id of its own: its part, its id, the
/// edited object, and the number of the selection change that ended the edit.
interface EndedEditEntry {
	partId: cool.VectorPartGuid;
	entryId: number;
	objectId: number;
	endSequence: number;
}

/// The entry a press lands in, with the edit target the caret is put in.
interface PressedEntry {
	target: EditTarget;
	entryId: number;
}

abstract class VectorPartManagerBase extends VectorManagerBase {
	// Cached parsed JSON primitive tree keyed by page id. The id names the
	// page wherever it sits in its list, so a slide inserted or removed
	// before a cached page leaves that page's content valid.
	protected _cache: Map<cool.VectorPartGuid, cool.VectorPrimitivesData> =
		new Map();

	// Cached pages that may be behind the document, because the client was
	// away while they could change. A stale page is still drawn from the
	// cache, and its next draw asks for what changed since the version held.
	private _staleParts: Set<cool.VectorPartGuid> = new Set();

	// The most stale pages that ask for what changed at a time. A client back from being
	// away draws every cached page in view at once, and the engine compares every object
	// of a page it answers, so the pages ask a few at a time.
	private static readonly revalidationsAtATime = 2;

	// The pages a JSON primitive tree request is out for, by page id, each with the mode it
	// was asked for in. A stale page that asks for what changed, and a page asked for ahead of
	// its draw, are limited requests, so a few ask at a time and the rest wait in the order
	// they were asked in.
	private _pageRequests = new cool.RequestTracker<cool.VectorPartGuid, number>({
		limit: VectorPartManagerBase.revalidationsAtATime,
		timeout: VectorPartManagerBase.requestTimeout,
		expired: (requests) => this._pageRequestsExpired(requests),
	});

	// Pages the document said it does not hold. Asking again is pointless
	// until the page list is replaced.
	private _missingParts: Set<cool.VectorPartGuid> = new Set();

	// The parts the server was asked for and has not been told to forget since. The server
	// pushes the changes of each of them to this view.
	private _askedParts: Set<cool.VectorPartGuid> = new Set();

	// The parts the server was told to forget since they were last asked for. An answer to a
	// request sent before, one given up for taking too long included, is the last the server
	// sends of the part, so it is left out of the cache.
	private _answersToLeaveOut: Set<cool.VectorPartGuid> = new Set();

	/// A decoded bitmap, or the one drawn in its place until it is decoded.
	protected override _imageFor(checksum: number): HTMLImageElement | undefined {
		return super._imageFor(checksum) ?? this._standInFor(checksum);
	}

	/// The parts that use a loaded image or font draw again.
	protected override _resourcesLoaded(partIds: Set<string> | undefined): void {
		for (const partId of partIds ?? ['']) this._countResourceLoad(partId);
		this._redrawPartsUsing(partIds);
		super._resourcesLoaded(partIds);
	}

	/// A picture made of a form control may be on any part.
	protected override _onPictureReady(): void {
		this._countResourceLoad('');
		super._onPictureReady();
	}

	// Counts of images and fonts that have finished loading, indexed by the part that uses them.
	// '' counts loads that may affect any part.
	private _resourceLoads = new Map<string, number>();

	// Counts of in-place edits made by predicted typing.
	private _entryEdits = new WeakMap<cool.SlideObject, number>();

	private _countResourceLoad(partId: string): void {
		this._resourceLoads.set(partId, (this._resourceLoads.get(partId) ?? 0) + 1);
	}

	resourceLoadsFor(partId: cool.VectorPartGuid): string {
		return `${this._resourceLoads.get('') ?? 0}.${this._resourceLoads.get(partId) ?? 0}`;
	}

	entryEdits(entry: cool.SlideObject): number {
		return this._entryEdits.get(entry) ?? 0;
	}

	private _editedInPlace(partId: cool.VectorPartGuid, objectId?: number): void {
		const objects = this._cache.get(partId)?.objects;
		const entry = objectId === undefined ? undefined : objects?.get(objectId);
		if (entry) this._entryEdits.set(entry, this.entryEdits(entry) + 1);
	}

	/// A bitmap that decoded, or turned out unavailable, needs its stand-in no more.
	protected override _imageSettled(checksum: number): void {
		this._standIns.delete(checksum);
	}

	// Decoded bitmap images keyed by their checksum.
	private _bitmaps = this._resources.images;

	/*
		Bitmaps drawn in place of one that is not decoded yet, by its checksum: the bitmap the
		object had at the same place before the engine's answer. A picture the engine renders
		anew at every size, a 3D scene for one, so shows the old picture at the new size until
		the new one is there, rather than nothing.
	*/
	private _standIns: Map<number, number> = new Map();

	// Loaded font faces keyed by font id, registered on document.fonts
	// under the family name "vecfont-<id>".
	private _fonts = this._resources.fonts;

	// The document layer, read lazily so the manager can be created before
	// the layer is registered on the map.
	protected get _docLayer(): cool.CanvasTileLayerInterface {
		return app.map._docLayer as unknown as cool.CanvasTileLayerInterface;
	}

	/// The id of the view this client is, or undefined before the document
	/// reported it or before there is a document at all.
	protected get _ownViewId(): number | undefined {
		const docLayer = app.map?._docLayer as unknown as
			cool.CanvasTileLayerInterface | undefined;
		return docLayer?._viewId;
	}

	override drawsFromPrimitives(): boolean {
		return true;
	}

	/// The view draws the part that is now selected, from the cache when it holds it, at once
	/// and without an answer from the engine.
	override updateOnChangePart(): void {
		this._fireChanged();
	}

	/*
		Says that the objects the client holds have changed here rather than at the engine, which
		is what a drag does when it lays what it did on them. Whoever keeps a picture of a part
		draws it again, as it does when an update arrives.
	*/
	override changedHere(): void {
		// The objects changed in place, so text measured from them is out of date.
		this._objectText = null;
		super.changedHere();
	}

	/// Return the cached primitive tree for the page with the given id, or
	/// undefined while a request is sent.
	override requestPartById(
		partId: cool.VectorPartGuid,
		mode: number,
	): cool.VectorPrimitivesData | undefined {
		const cached = this._cache.get(partId);
		if (cached) {
			this._revalidateIfStale(cached);
			return cached;
		}

		this._request(partId, mode);
		return undefined;
	}

	/// Ask for what changed on a stale page since the version held. A request already out
	/// brings the current content too, so it is not sent twice. Only a few stale pages ask
	/// at a time, and a page whose turn comes when it is no longer stale or no longer cached
	/// asks for nothing.
	protected _revalidateIfStale(stale: cool.VectorPrimitivesData): void {
		const partId = stale.partId;
		if (!this._staleParts.has(partId)) return;
		this._pageRequests.request(
			partId,
			() => {
				// The page may have changed while it waited its turn.
				const held = this._cache.get(partId);
				if (!held) return;
				this._staleParts.delete(partId);
				this._sendVectorPrimitivesRequest(partId, held.mode, held);
			},
			{
				limited: true,
				needed: () => this._cache.has(partId) && this._staleParts.has(partId),
				data: stale.mode,
			},
		);
	}

	/// Send for a page unless a request for it is already out.
	protected _request(partId: cool.VectorPartGuid, mode: number): void {
		if (this._missingParts.has(partId)) return;
		this._pageRequests.request(
			partId,
			() => this._sendVectorPrimitivesRequest(partId, mode),
			{ data: mode },
		);
	}

	/// Send for a page ahead of its draw, unless a request for it is already out. It is a
	/// limited request, so a few are out at a time and the rest wait in the order they were
	/// asked for. A page whose turn comes when it is cached, or when wanted answers false,
	/// asks for nothing.
	protected _requestAhead(
		partId: cool.VectorPartGuid,
		mode: number,
		wanted: () => boolean,
	): void {
		if (this._cache.has(partId) || this._missingParts.has(partId)) return;
		this._pageRequests.request(
			partId,
			() => this._sendVectorPrimitivesRequest(partId, mode),
			{
				limited: true,
				needed: () => !this._cache.has(partId) && wanted(),
				data: mode,
			},
		);
	}

	// The requests got no answer in time. A page that is held asks again for what changed
	// when it is next drawn. A page that is not held is asked for again now, as a preview may
	// wait for it. A page asked for ahead of its draw is asked for again by a later draw.
	private _pageRequestsExpired(
		requests: cool.RequestOut<cool.VectorPartGuid, number>[],
	): void {
		let stale = false;
		for (const request of requests) {
			for (const partId of request.keys) {
				if (this._cache.has(partId)) {
					this._staleParts.add(partId);
					stale = true;
				} else if (!request.limited && request.data !== undefined) {
					this._request(partId, request.data);
				}
			}
		}
		if (!stale) return;
		this._fireChanged([]);
		app.map.fire('vectorcontentstale');
	}

	/// The page rectangle carried by the entry that stands for the page, or
	/// zeroes when there is no such entry among the given objects.
	static pageBoundsOf(objects: cool.SlideObject[]): [number, number] {
		for (const object of objects) {
			if (object.kind === 'page')
				return [object.width ?? 0, object.height ?? 0];
		}
		return [0, 0];
	}

	/// The entry that stands for the page among the given objects, if any.
	static pageEntryOf(
		objects: Iterable<cool.SlideObject>,
	): cool.SlideObject | undefined {
		for (const object of objects) {
			if (object.kind === 'page') return object;
		}
		return undefined;
	}

	/// Tell the renderer what the automatic colors mean in this view and what
	/// the page holds behind its objects. The tree carries both unresolved,
	/// and the renderer keeps what it was last given.
	protected _setUpColors(data: cool.VectorPrimitivesData): void {
		this._renderer.setUpPageColors(
			VectorPartManagerBase.pageEntryOf(data.objects.values()),
		);
	}

	/// Set the renderer up for a draw of the part: the bounds of its page, whether the content
	/// that only an editing view shows is drawn, whether fills and lines keep the colors the
	/// document gives them or follow a dark view, and the colors of the view and of the page.
	/// The renderer keeps each of them as it was last given.
	protected _setUpRenderer(
		data: cool.VectorPrimitivesData,
		editView: boolean,
		authoredColors: boolean,
	): void {
		this._renderer.setSlideBounds(data.slideWidth, data.slideHeight);
		this._renderer.setEditViewContentVisible(editView);
		this._renderer.setAuthoredColors(authoredColors);
		this._setUpColors(data);
	}

	/*
		Draw primitives the client built itself, in document twips, the way the objects of the
		part are drawn. The caller sets up the context the same way as for a whole part.
	*/
	override renderPrimitives(
		context: CanvasRenderingContext2D,
		data: cool.VectorPrimitivesData,
		primitives: cool.Primitive[],
	): void {
		this._setUpRenderer(data, /*editView=*/ true, /*authoredColors=*/ false);

		for (const primitive of primitives)
			this._renderer.renderPrimitive(context, primitive);
	}

	/// Redraw what is on screen in the view's current theme. The cached
	/// trees hold the automatic colors unresolved, so a theme change
	/// costs a repaint and nothing else.
	override refreshTheme(): void {
		this._fireChanged();
	}

	private _sendVectorPrimitivesRequest(
		partId: cool.VectorPartGuid,
		mode: number,
		held?: cool.VectorPrimitivesData,
	): void {
		// A client that holds the page says at which version, and in which
		// version space, so the answer is the step from there rather than
		// the whole page.
		const holds = held?.version !== undefined && held.epoch !== undefined;
		this._askedParts.add(partId);
		this._answersToLeaveOut.delete(partId);
		app.socket.sendMessage(
			cool.vectorPrimitivesRequest({
				partId: partId,
				mode: mode,
				epoch: holds ? held?.epoch : undefined,
				since: holds ? held?.version : undefined,
				drawsScenes: cool.Scene3DPainter.isOn(),
			}),
		);
	}

	/// Note what the page entry of a part says, such as the master page of a slide.
	protected _takePageEntry(
		_data: cool.VectorPrimitivesData,
		_objects: cool.SlideObject[],
		// eslint-disable-next-line @typescript-eslint/no-empty-function
	): void {}

	/// A part arrived whole or changed, and the cache holds its new content.
	protected _partArrived(
		_data: cool.VectorPrimitivesData,
		_whole: boolean,
		// eslint-disable-next-line @typescript-eslint/no-empty-function
	): void {}

	/// An answer older than the cached part arrived, and the cache keeps what it holds.
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	protected _partKept(_partId: cool.VectorPartGuid): void {}

	/// The document said that it holds no such part.
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	protected _partMissing(_partId: cool.VectorPartGuid): void {}

	/// The page list on screen has been replaced, so an index may name
	/// another page than it did. The cache and the requests in flight are
	/// keyed by page id and stay. The change listeners are notified.
	override partListChanged(): void {
		this._missingParts.clear();
		// The list brings no object from the engine, so no object is answered.
		this._fireChanged([]);
	}

	/// Handle a vector primitives response.
	override handleVectorPrimitivesResponse(
		values: cool.VectorPrimitivesResponse,
	): void {
		const mode =
			values.mode !== undefined ? values.mode : cool.VectorMode.Slides;
		// Every request names its page by id, and the answer names it back.
		const partId = values.partId;
		if (partId === undefined) return;
		cool.LineLook.takeDefaults(values.lineLookDefaults);
		this._scenePictures.takeLimits(values.scenePictures);
		this._pageRequests.answered(partId);
		if (this._answersToLeaveOut.delete(partId)) return;

		// A response with no objects names a part the document does not
		// hold. It happens while the page list is catching up with a mode
		// switch, or when the page was removed while the client was away. So
		// nothing stays cached for it, the previews queued for a page that
		// is not there are dropped, and the page is not asked for again until
		// the page list is replaced.
		if (values.objects === undefined) {
			this._forgetAtServer(partId);
			this._cache.delete(partId);
			this._staleParts.delete(partId);
			this._missingParts.add(partId);
			this._partMissing(partId);
			return;
		}

		// A full response older than the cache would roll it back, so the
		// cache keeps its newer version and the waiting previews are drawn
		// from that. Versions from two epochs cannot be compared, so a
		// response from another epoch always replaces the cache.
		const held = this._cache.get(partId);
		if (
			held?.epoch === values.epoch &&
			held?.version !== undefined &&
			values.version !== undefined &&
			values.version < held.version
		) {
			this._partKept(partId);
			return;
		}

		this._routeToEndedEdit(values);
		const received = values.objects;
		VectorPartManagerBase._fillSharedTexts(received);
		const objects = new Map<number, cool.SlideObject>();
		const arrived: number[] = [];
		for (const object of received) {
			if (object.id === undefined) continue;
			objects.set(object.id, object);
			arrived.push(object.id);
		}

		const [nWidth, nHeight] = VectorPartManagerBase.pageBoundsOf(received);
		const data: cool.VectorPrimitivesData = {
			partId: partId,
			mode: mode,
			epoch: values.epoch,
			version: values.version,
			coordinates: values.coordinates === 'entry' ? 'entry' : 'page',
			slideWidth: nWidth,
			slideHeight: nHeight,
			objects: objects,
			// A full response lists the objects in paint order, so the order
			// they arrive in is the order they are drawn in.
			order: values.order || arrived,
		};
		this._keepProvisional(partId, data, arrived);
		this._keepDeleted(partId, data, true);
		this._takePageEntry(data, received);
		this._cache.set(partId, data);
		this._staleParts.delete(partId);
		// the scenes of the part in the edit view are drawn at once, so their pictures are asked
		// for now, while the rest of the content still comes; where WebGL draws the scenes,
		// none are asked for
		if (partId === this._editedPartId() && !cool.Scene3DPainter.isOn())
			this._scenePictures.fetchAhead(
				Array.from(this._scenesOf([data]), (scene) => scene.held),
				app.twipsToPixels,
				window.devicePixelRatio || 1,
				true,
			);
		this._planFetchAhead();

		this._resources.add(partId, (walker) => {
			walker.walkObjects(received);
		});

		this._partArrived(data, /*whole=*/ true);
		this._endedEditAnswered(partId, values.inputSequence);
		this._reconcile(partId, values.inputSequence);
		this._fireChanged(undefined, values.inputSequence);
		this.setVisualsReady();
	}

	/// The 3D scenes in the parts held that are near the part shown, nearest first, each once.
	protected override _heldScenes(): Iterable<cool.HeldScene> {
		return Array.from(
			this._scenesOf(this._partsNearHeld()),
			(scene) => scene.held,
		);
	}

	/// The parts held near the one shown, nearest first, or every part held where nearness does
	/// not count.
	private _partsNearHeld(): cool.VectorPrimitivesData[] {
		const near = this._partsNearTheShownOne();
		if (!near) return Array.from(this._cache.values());
		const held: cool.VectorPrimitivesData[] = [];
		for (const partId of near) {
			const data = this._cache.get(partId);
			if (data) held.push(data);
		}
		return held;
	}

	/// The parts near the one shown, nearest first, or nothing where every part held counts.
	protected _partsNearTheShownOne(): cool.VectorPartGuid[] | undefined {
		return undefined;
	}

	/// Whether the part has 3D scenes.
	protected _holdsScenes(data: cool.VectorPrimitivesData): boolean {
		return this._scenesOf([data]).length > 0;
	}

	/// The 3D scenes in the parts, each once.
	private _scenesOf(
		parts: Iterable<cool.VectorPrimitivesData>,
	): SceneOfAPart[] {
		const scenes = new Map<number, SceneOfAPart>();
		for (const data of parts)
			for (const [objectId, object] of data.objects)
				VectorPartManagerBase._collectScenes(
					object.primitives ?? [],
					[1, 0, 0, 1],
					{
						data,
						objectId,
						scenes,
					},
				);
		return Array.from(scenes.values());
	}

	/*
		Collects the 3D scenes among the primitives of an object, drawn with the linear part of
		the mapping above them as a, b, c and d. The area of a scene's own picture is where its
		picture is drawn, or the area it gives where it came without one.
	*/
	private static _collectScenes(
		primitives: cool.Primitive[],
		above: number[],
		into: {
			data: cool.VectorPrimitivesData;
			objectId: number;
			scenes: Map<number, SceneOfAPart>;
		},
	): void {
		for (const primitive of primitives) {
			let mapping = above;
			if (primitive.type === cool.TransformPrimitive.type) {
				const matrix = (primitive as cool.TransformPrimitive).matrix;
				if (matrix?.length === 6)
					mapping = VectorPartManagerBase._linearProduct(above, matrix);
			}
			if (primitive.type === cool.ScenePrimitive.type) {
				const node = primitive as cool.ScenePrimitive;
				const children = node.children ?? [];
				const last = children[children.length - 1] as
					cool.BitmapPrimitive | undefined;
				const picture =
					!node.pictureArea && last?.type === cool.BitmapPrimitive.type ?
						last
					:	undefined;
				const area = picture ? picture.matrix : node.pictureArea;
				if (node.picture !== undefined && area?.length === 6) {
					const [a, b, c, d] = VectorPartManagerBase._linearProduct(
						mapping,
						area,
					);
					into.scenes.set(node.picture, {
						held: {
							key: node.picture,
							twipsWidth: Math.hypot(a, b),
							twipsHeight: Math.hypot(c, d),
							pictureWidth: picture?.width ?? 0,
							pictureHeight: picture?.height ?? 0,
						},
						data: into.data,
						objectId: into.objectId,
						node,
						area,
					});
				}
				continue;
			}
			if (primitive.children)
				VectorPartManagerBase._collectScenes(primitive.children, mapping, into);
		}
	}

	/*
		Draws each 3D scene near the part shown with WebGL once more, at the size of the whole
		picture the view would ask for now, and keeps the drawing as that picture: the scene's
		unit square fills the canvas. A scene of a 3D scene object is drawn from its objects,
		one inside the drawing of another object from its node.
	*/
	protected override _keepLastDrawings(): void {
		const pixelRatio = window.devicePixelRatio || 1;
		for (const scene of this._scenesOf(this._partsNearHeld())) {
			const whole = this._scenePictures.wholeFor(
				scene.held,
				app.twipsToPixels,
				pixelRatio,
			);
			if (!whole) continue;
			const canvas = document.createElement('canvas');
			canvas.width = whole.width;
			canvas.height = whole.height;
			const context = canvas.getContext('2d');
			if (!context) continue;
			const toCanvas = new DOMMatrix()
				.scale(whole.width, whole.height)
				.multiply(new DOMMatrix(scene.area).inverse());
			const imageFor = (checksum: number) => this._imageFor(checksum);
			let drawn: boolean;
			if (scene.data.objects.get(scene.objectId)?.scene3D)
				drawn = cool.Scene3DPainter.drawInto(
					context,
					scene.data,
					scene.objectId,
					toCanvas,
					false,
					imageFor,
				);
			else {
				context.setTransform(toCanvas);
				drawn = cool.Scene3DPainter.drawPrimitive(
					context,
					scene.node,
					imageFor,
				);
			}
			if (drawn)
				this._scenePictures.keepDrawn(scene.held.key, whole.name, canvas);
		}
	}

	/// Ask for every part held again, whole, a few at a time.
	protected override _askHeldPartsAgain(): void {
		for (const [partId, data] of this._cache)
			this._pageRequests.request(
				partId,
				() => this._sendVectorPrimitivesRequest(partId, data.mode),
				{ limited: true, data: data.mode },
			);
	}

	/// The linear part of the mapping first after mapping second, as a, b, c and d.
	private static _linearProduct(first: number[], second: number[]): number[] {
		return [
			first[0] * second[0] + first[2] * second[1],
			first[1] * second[0] + first[3] * second[1],
			first[0] * second[2] + first[2] * second[3],
			first[1] * second[2] + first[3] * second[3],
		];
	}

	/// The objects created here that the engine has not reported yet, by id: the part they are in,
	/// the entry they stand as, and the time after which they go again.
	private _provisional = new Map<
		number,
		{
			partId: cool.VectorPartGuid;
			object: cool.SlideObject;
			timer: ReturnType<typeof setTimeout>;
			dropped?: () => void;
		}
	>();

	override addProvisionalObject(
		partId: cool.VectorPartGuid,
		object: cool.SlideObject,
		wait: number,
		dropped?: () => void,
	): boolean {
		const data = this._cache.get(partId);
		const id = object.id;
		if (!data || id === undefined) return false;

		this._forgetProvisional(id);
		data.objects.set(id, object);
		if (data.order.indexOf(id) < 0) data.order = data.order.concat([id]);
		this._holdProvisional(partId, id, object, wait, dropped);
		this._fireChanged([]);
		return true;
	}

	// Holds the object as created here, under the id, until the engine reports it or wait runs
	// out.
	private _holdProvisional(
		partId: cool.VectorPartGuid,
		id: number,
		object: cool.SlideObject,
		wait: number,
		dropped?: () => void,
	): void {
		this._provisional.set(id, {
			partId: partId,
			object: object,
			timer: setTimeout(() => this._dropProvisional(id), wait),
			dropped: dropped,
		});
	}

	/// True for an object created here that the engine has not reported yet.
	protected _isProvisional(id: number): boolean {
		return this._provisional.has(id);
	}

	// True while the entry of this view's text edit is one created here.
	private _ownEditIsProvisional(): boolean {
		const viewId = this._ownViewId;
		return (
			viewId !== undefined && this._isProvisional(cool.textEditEntryId(viewId))
		);
	}

	override editAwaitsTheEngine(): boolean {
		if (this._ownEditIsProvisional()) return true;
		const partId = this._editedPartId();
		return (
			partId !== undefined &&
			this._typedEdits.has(VectorPartManagerBase._ofPart(partId))
		);
	}

	override caretOfUnreportedEdit(): boolean {
		return app.file.textCursor.visible && this._ownEditIsProvisional();
	}

	private _forgetProvisional(id: number): void {
		const held = this._provisional.get(id);
		if (!held) return;
		clearTimeout(held.timer);
		this._provisional.delete(id);
	}

	/// Removes the entry with the id from the part.
	protected static _removeEntry(
		data: cool.VectorPrimitivesData,
		id: number,
	): void {
		data.objects.delete(id);
		data.order = data.order.filter((one: number) => one !== id);
	}

	/// Takes away an object created here that the engine never reported.
	protected _dropProvisional(id: number): void {
		const held = this._provisional.get(id);
		if (!held) return;
		this._forgetProvisional(id);
		const data = this._cache.get(held.partId);
		if (!data || data.objects.get(id) !== held.object) return;
		VectorPartManagerBase._removeEntry(data, id);
		this._fireChanged([]);
		held.dropped?.();
	}

	/*
		The engine starts an edit by the entry of its text, the caret and the caret shown; here the
		entry is in the part already, and the caret goes at the start of its first paragraph, as
		where an edit of a new text starts.
	*/
	override beginLocalTextEdit(
		partId: cool.VectorPartGuid,
		entryId: number,
	): boolean {
		return this._showLocalEdit(partId, entryId, { paragraph: 0, index: 0 });
	}

	/// Shows the caret of this view's edit at the logical caret in the entry with that id.
	/// False when the part or the place is not known.
	protected _showLocalEdit(
		partId: cool.VectorPartGuid,
		entryId: number,
		start: cool.LogicalCaret,
	): boolean {
		const data = this._cache.get(partId);
		if (!data) return false;
		const local = this._treeOf(data).caretIn(entryId, start)?.geometry();
		const geometry = local ? this._inDocument(data, entryId, local) : null;
		if (!geometry) return false;

		const cursor = app.file.textCursor;
		cursor.rectangle = new cool.SimpleRectangle(
			geometry.x,
			geometry.top,
			0,
			geometry.height,
		);
		cursor.logical = start;
		cursor.anchor = null;
		cursor.object = data.objects.get(entryId)?.parent ?? null;
		(
			this._docLayer as unknown as cool.CanvasTileLayerInterface
		)._setCursorVisible(true);
		return true;
	}

	/*
		Keeps the objects created here in the part an answer of the engine brought, until the
		engine reports them: an answer about a change made before carries an order without them,
		which would drop them. They stay on top, where they were created. An object the answer
		carries is the engine's own now.
	*/
	private _keepProvisional(
		partId: cool.VectorPartGuid,
		data: cool.VectorPrimitivesData,
		carried: number[],
	): void {
		for (const id of carried) this._forgetProvisional(id);
		for (const [id, held] of this._provisional) {
			if (held.partId !== partId) continue;
			if (!data.objects.has(id)) data.objects.set(id, held.object);
			if (data.order.indexOf(id) < 0) data.order = data.order.concat([id]);
		}
	}

	/// The entry of this view's text edit that ended here, moved aside to an id of its own, while
	/// the engine has not answered the end.
	private _endedEditAside: EndedEditEntry | undefined;

	/// The id that the entry of an ended edit of the view moves to, below every id the engine
	/// gives.
	private static _endedEntryId(viewId: number): number {
		return cool.textEditEntryId(viewId) - (1 << 30);
	}

	/*
		Moves this view's edit entry, of an edit that ended here, to an id of its own, with
		the unanswered text typed into it, so that a new edit can take the entry. An entry
		that the engine has not reported yet waits again for wait milliseconds. False when
		the end of the edit has no number, or the entry of an earlier ended edit has not
		gone.
	*/
	protected _moveEndedEdit(
		partId: cool.VectorPartGuid,
		entryId: number,
		wait: number,
	): boolean {
		const data = this._cache.get(partId);
		const entry = data?.objects.get(entryId);
		const viewId = this._ownViewId;
		const endSequence = this._editEndSequence;
		if (
			!data ||
			!entry ||
			entry.parent === undefined ||
			viewId === undefined ||
			endSequence === undefined ||
			this._endedEditAside
		)
			return false;
		const movedId = VectorPartManagerBase._endedEntryId(viewId);
		const moved: cool.SlideObject = { ...entry, id: movedId };
		data.objects.delete(entryId);
		data.objects.set(movedId, moved);
		data.order = data.order.map((id: number) =>
			id === entryId ? movedId : id,
		);
		this._typedEdits.rekey(
			(edit) => edit.partId === partId && edit.objectId === entryId,
			{ objectId: movedId },
		);
		const held = this._provisional.get(entryId);
		if (held) {
			this._forgetProvisional(entryId);
			this._holdProvisional(partId, movedId, moved, wait, held.dropped);
		}
		this._endedEditAside = {
			partId: partId,
			entryId: movedId,
			objectId: entry.parent,
			endSequence,
		};
		return true;
	}

	/// True for an edit typed into the entry of an edit that ended here.
	private _inEndedEdit(edit: PredictedTextEdit): boolean {
		const ended = this._endedEditAside;
		return (
			!!ended && edit.partId === ended.partId && edit.objectId === ended.entryId
		);
	}

	// A report numbered below the selection change that ended an edit here is about that edit,
	// so this view's edit entry in it belongs to the ended edit.
	private _routeToEndedEdit(values: cool.VectorPrimitivesResponse): void {
		const ended = this._endedEditAside;
		const viewId = this._ownViewId;
		if (
			!ended ||
			viewId === undefined ||
			values.partId !== ended.partId ||
			values.inputSequence === undefined ||
			values.inputSequence >= ended.endSequence
		)
			return;
		const entryId = cool.textEditEntryId(viewId);
		for (const object of values.objects ?? [])
			if (object.id === entryId) object.id = ended.entryId;
		if (values.order)
			values.order = values.order.map((id: number) =>
				id === entryId ? ended.entryId : id,
			);
	}

	// The engine answered the end of the edit that ended here once a report is numbered at or
	// above the selection change, or the edited object draws its own text again. The entry of
	// the ended edit and the text typed into it go then.
	private _endedEditAnswered(
		partId: cool.VectorPartGuid,
		inputSequence: number | undefined,
	): void {
		const ended = this._endedEditAside;
		if (!ended || ended.partId !== partId) return;
		const data = this._cache.get(partId);
		if (
			data &&
			inputSequence !== undefined &&
			inputSequence < ended.endSequence &&
			data.objects.get(ended.objectId)?.textEdit
		)
			return;
		this._forgetEndedEdit();
	}

	private _forgetEndedEdit(): void {
		const ended = this._endedEditAside;
		if (!ended) return;
		this._endedEditAside = undefined;
		this._forgetProvisional(ended.entryId);
		this._typedEdits.forget(
			(edit) => edit.partId === ended.partId && edit.objectId === ended.entryId,
		);
		const data = this._cache.get(ended.partId);
		if (data && data.objects.has(ended.entryId))
			VectorPartManagerBase._removeEntry(data, ended.entryId);
	}

	/// The objects deleted here that the engine has not reported gone yet: the part they were in,
	/// their ids, and the time after which the part is asked for again.
	private _deletedHere: DeletedHere[] = [];

	override deleteLocally(
		partId: cool.VectorPartGuid,
		objectIds: number[],
		wait: number,
	): boolean {
		const data = this._cache.get(partId);
		if (!data || !objectIds.length) return false;

		// the members of a deleted group go with it, however deep, and a group whose members all
		// went goes too, upwards, as the engine deletes it
		const gone = new Set(objectIds);
		for (let grew = true; grew;) {
			grew = false;
			for (const [id, object] of data.objects) {
				if (!gone.has(id) && object.parent && gone.has(object.parent)) {
					gone.add(id);
					grew = true;
				}
			}
			for (const id of Array.from(gone)) {
				const parent = data.objects.get(id)?.parent;
				if (!parent || gone.has(parent)) continue;
				const members = Array.from(data.objects.values()).filter(
					(object) => object.parent === parent,
				);
				if (members.every((object) => gone.has(object.id ?? -1))) {
					gone.add(parent);
					grew = true;
				}
			}
		}

		const note: DeletedHere = {
			partId: partId,
			objectIds: gone,
			timer: setTimeout(() => this._noDeleteReported(note), wait),
		};
		this._deletedHere.push(note);
		this._takeOut(data, gone);
		this._fireChanged([]);
		return true;
	}

	private _takeOut(data: cool.VectorPrimitivesData, gone: Set<number>): void {
		for (const id of gone) data.objects.delete(id);
		data.order = data.order.filter((id: number) => !gone.has(id));
	}

	/*
		The engine refused a delete made here, which changes nothing on the page, so the part is
		asked for again as the engine has it. The delete is the oldest one that took all of those
		objects out, where they are named, and the oldest one otherwise.
	*/
	override deleteRefused(objectIds?: number[]): void {
		const refused =
			objectIds ?
				this._deletedHere.find((note) =>
					objectIds.every((id: number) => note.objectIds.has(id)),
				)
			:	this._deletedHere[0];
		if (refused) this._noDeleteReported(refused);
	}

	/// No report of the engine took the objects deleted here away, as where it refused to delete
	/// them, so the part is asked for again as the engine has it.
	private _noDeleteReported(note: DeletedHere): void {
		const at = this._deletedHere.indexOf(note);
		if (at < 0) return;
		this._deletedHere.splice(at, 1);
		this.clearCachedPart(note.partId);
		this._fireChanged([]);
	}

	/*
		Keeps the objects deleted here out of the part an answer of the engine brought, until the
		engine reports them gone: an answer about a change made before can bring them back. An
		order without any of them is the engine's report that they are gone.
	*/
	private _keepDeleted(
		partId: cool.VectorPartGuid,
		data: cool.VectorPrimitivesData,
		orderCame: boolean,
	): void {
		this._deletedHere = this._deletedHere.filter((note) => {
			if (note.partId !== partId) return true;
			const named = data.order.some((id: number) => note.objectIds.has(id));
			if (orderCame && !named) {
				clearTimeout(note.timer);
				return false;
			}
			this._takeOut(data, note.objectIds);
			return true;
		});
	}

	/// Apply a pushed delta and replay the pending edits on the objects it
	/// replaced.
	override handleVectorPrimitivesDelta(
		values: cool.VectorPrimitivesResponse,
	): void {
		const partId = values.partId;
		if (partId === undefined) return;
		this._routeToEndedEdit(values);
		const replaced = this._applyDelta(values);
		if (!replaced) return;
		this._endedEditAnswered(partId, values.inputSequence);
		this._reconcile(partId, values.inputSequence, replaced);
	}

	/// Apply a delta to a cached part. The objects it carries replace
	/// theirs and the rest keep what was cached. A delta not newer than
	/// the cache is ignored. A part that is not cached, a delta that starts
	/// above the version held, or an order that names content the client
	/// never had, falls back to a full re-fetch. Returns the ids of the
	/// objects whose content it replaced, or null when the cached tree is
	/// unchanged.
	private _applyDelta(values: cool.VectorPrimitivesResponse): number[] | null {
		const partId = values.partId;
		if (partId === undefined) return null;

		const cached = this._cache.get(partId);
		if (!cached) return null;

		// A delta is also what answers a request that said which version the
		// client holds, and only a client that holds the page says that.
		this._pageRequests.answered(partId);

		// A delta from another epoch counts its versions from another start, so
		// it says nothing about what is cached and the part is fetched whole.
		if (cached.epoch !== values.epoch) {
			this.clearCachedPart(partId);
			return null;
		}

		// Every later delta is checked against the version, so a delta without
		// one cannot be applied.
		if (values.version === undefined) {
			window.app.console.warn(
				'VectorPrimitivesDelta: delta for part ' +
					partId +
					' carries no version and is ignored',
			);
			return null;
		}

		// A delta computed against an older version can arrive after a
		// newer full response. Its order describes that older state, so
		// applying it would roll the cache backwards.
		if (
			cached.version !== undefined &&
			values.version !== undefined &&
			values.version <= cached.version
		)
			return null;

		// A delta that starts at or below the version held carries every object that changed
		// since, and each entry replaces a whole object, so it is applied as it is. A delta that
		// starts above the version held leaves out the objects that changed in between, and no
		// later delta carries them, so the part is dropped and the next draw asks for it whole.
		if (
			cached.version !== undefined &&
			values.from !== undefined &&
			values.from > cached.version
		) {
			this.clearCachedPart(partId);
			return null;
		}

		const carried = values.objects || [];
		VectorPartManagerBase._fillSharedTexts(carried);
		// The order is the paint order, so an object it does not name has no
		// place to be drawn. Without a new order the part is fetched whole.
		if (!values.order) {
			const known = new Set(cached.order);
			if (
				carried.some(
					(object) => object.id !== undefined && !known.has(object.id),
				)
			) {
				this.clearCachedPart(partId);
				return null;
			}
		}
		// The entries whose content the delta replaced. An entry without primitives only moved,
		// so it keeps what it draws, the edits typed here included.
		const replaced: number[] = [];
		for (const object of carried) {
			if (object.id === undefined) continue;
			const before = cached.objects.get(object.id);
			if (before && object.primitives === undefined)
				object.primitives = before.primitives;
			else replaced.push(object.id);
			if (before) this._noteStandIns(before, object);
			cached.objects.set(object.id, object);
		}

		// The page rectangle rides on the page entry, so a delta that carries
		// that entry is also how a resized page reaches the client. So does the
		// master the page draws under itself and the page's copies of its objects.
		const [nWidth, nHeight] = VectorPartManagerBase.pageBoundsOf(carried);
		if (nWidth > 0 && nHeight > 0) {
			cached.slideWidth = nWidth;
			cached.slideHeight = nHeight;
		}
		this._takePageEntry(cached, carried);

		// The order travels only when the object set or its order changed.
		// When it does it names the whole live set, so anything missing from
		// it is gone and is dropped from the cache.
		if (values.order) {
			for (const id of values.order) {
				if (!cached.objects.has(id)) {
					this.clearCachedPart(partId);
					return null;
				}
			}
			const live = new Set(values.order);
			const gone: number[] = [];
			for (const id of cached.objects.keys()) {
				if (!live.has(id)) gone.push(id);
			}
			for (const id of gone) cached.objects.delete(id);
			cached.order = values.order;
		}

		this._keepProvisional(
			partId,
			cached,
			carried.flatMap((object) => (object.id === undefined ? [] : [object.id])),
		);
		this._keepDeleted(partId, cached, values.order !== undefined);

		cached.version = values.version;

		this._resources.add(partId, (walker) => {
			walker.walkObjects(carried);
		});

		this._partArrived(cached, /*whole=*/ false);
		const answered = carried.flatMap((object) =>
			object.id === undefined ? [] : [object.id],
		);
		this._fireChanged(answered, values.inputSequence);
		return replaced;
	}

	/// The decoded bitmap standing in for that checksum, where one does.
	private _standInFor(checksum: number): HTMLImageElement | undefined {
		const standIn = this._standIns.get(checksum);
		return standIn === undefined ? undefined : this._bitmaps.get(standIn);
	}

	/*
		Gives every text portion its string. An entry carries each distinct string of its portions
		once: the first portion with the string has it as text and its number as textId, and the
		others name that number as textRef. Each of those gets the string of that number as its
		text, so the portions of a paragraph hold one string value, with a range each.
	*/
	private static _fillSharedTexts(objects: cool.SlideObject[]): void {
		for (const object of objects) {
			if (!object.primitives) continue;
			// The strings of the entry by their number, and the portions that name a number
			// ahead of the portion that carries its string.
			const texts: string[] = [];
			const waiting: cool.TextSimplePortionPrimitive[] = [];
			const walk = (list: cool.Primitive[]) => {
				for (const primitive of list) {
					const portion = primitive as cool.TextSimplePortionPrimitive;
					if (typeof portion.textId === 'number' && portion.text !== undefined)
						texts[portion.textId] = portion.text;
					if (typeof portion.textRef === 'number') {
						const text = texts[portion.textRef];
						if (text !== undefined) portion.text = text;
						else waiting.push(portion);
					}
					if (primitive.children) walk(primitive.children);
					const transparence = (primitive as cool.TransparencePrimitive)
						.transparence;
					if (Array.isArray(transparence)) walk(transparence);
					const decorated = primitive as cool.TextDecoratedPortionPrimitive;
					if (decorated.decorations) walk(decorated.decorations);
					if (decorated.decorationsInTextColor)
						walk(decorated.decorationsInTextColor);
				}
			};
			walk(object.primitives);
			for (const portion of waiting)
				portion.text = texts[portion.textRef as number];
		}
	}

	// The bitmaps the primitives name, in the order they are drawn.
	private static _bitmapsInOrder(
		primitives: cool.Primitive[] | undefined,
	): number[] {
		const found: number[] = [];
		const walk = (list: cool.Primitive[]) => {
			for (const primitive of list) {
				if (cool.GraphicResource.is(primitive)) found.push(primitive.checksum);
				const fillGraphic = (primitive as cool.FillGraphicPrimitive)
					.fillGraphic;
				if (fillGraphic && typeof fillGraphic.checksum === 'number')
					found.push(fillGraphic.checksum);
				const transparence = (primitive as cool.TransparencePrimitive)
					.transparence;
				if (Array.isArray(transparence)) walk(transparence);
				if (primitive.children) walk(primitive.children);
			}
		};
		walk(primitives ?? []);
		return found;
	}

	/*
		Pairs the bitmaps of an object as it was and as the engine answered, in drawing order,
		and notes the old one as standing in for each new one that is not decoded yet.
	*/
	private _noteStandIns(
		before: cool.SlideObject,
		after: cool.SlideObject,
	): void {
		// a 3D scene's new picture shows it turned or resized, so its old one would stand in
		// stretched; the lines of the turn stand for it instead until it is there
		if (after.objectKind === 202 && after.scene3D) return;

		const was = VectorPartManagerBase._bitmapsInOrder(before.primitives);
		const now = VectorPartManagerBase._bitmapsInOrder(after.primitives);
		const count = Math.min(was.length, now.length);
		for (let at = 0; at < count; ++at) {
			if (now[at] === was[at] || this._bitmaps.get(now[at])) continue;
			// the old one may itself still be stood in for
			const standIn =
				this._bitmaps.get(was[at]) ? was[at] : this._standIns.get(was[at]);
			if (standIn !== undefined) this._standIns.set(now[at], standIn);
		}
	}

	// The measurer over that width, created on first use.
	private _textMeasurer: cool.TextMeasurer | null = null;

	private _measurer(): cool.TextMeasurer {
		if (!this._textMeasurer)
			this._textMeasurer = new cool.TextMeasurer(this._textMeasure());
		return this._textMeasurer;
	}

	protected _treeOf(data: cool.VectorPrimitivesData): cool.PredictionTree {
		return new cool.PredictionTree(
			data,
			this._measurer(),
			this._paragraphsKeepTheirLines(),
		);
	}

	/// True when the text after each paragraph lies where the server placed it, so an edit here
	/// keeps a paragraph to the lines it has. False when the text grows inside its object.
	protected abstract _paragraphsKeepTheirLines(): boolean;

	// The measured text of the last entry pointed at, reused while the tree still holds it and
	// nothing changed it here.
	private _objectText: { entryId: number; text: cool.ObjectText } | null = null;

	protected _textOf(
		tree: cool.PredictionTree,
		entryId: number,
	): cool.ObjectText | null {
		const kept = this._objectText;
		if (
			kept &&
			kept.entryId === entryId &&
			kept.text.isCollectedFrom(tree, entryId)
		)
			return kept.text;
		const text = cool.ObjectText.collectFrom(tree, entryId);
		this._objectText = text ? { entryId, text } : null;
		return text;
	}

	// The caret of this view with the other end of its selection, as an edit finds them.
	private static _typingCaret(): cool.TypingCaret {
		const cursor = app.file.textCursor;
		return {
			logical: cursor.logical ?? null,
			anchor: cursor.anchor ?? null,
			selected: TextSelections.isActive(),
		};
	}

	// The cached tree of the edited part and the caret in it, or null when no caret is visible,
	// the part is not cached, the tree shows no such place or input that did not show here
	// waits for the engine.
	private _typingPlace(): (cool.TypingPlace & { target: EditTarget }) | null {
		const target = this._caretTargetForInput();
		if (!target) return null;
		const position = this._caretPositionIn(target);
		return position ? { tree: target.tree, position, target } : null;
	}

	// The caret target that a key or a click here works from, or null while input that did not
	// show here waits for the engine, because the caret and the text here may then be behind
	// the engine's.
	private _caretTargetForInput(): EditTarget | null {
		return this._unpredicted.waits() ? null : this._caretTarget();
	}

	// The input that went to the engine without showing here and that it has not answered.
	private _unpredicted = new cool.UnpredictedInput({
		holdsPressAt: (x, y) =>
			app.file.textCursor.visible && this._editedTextHitAt(x, y) === true,
		hasSelection: () => TextSelections.isActive(),
	});

	/// Whether a press at (x, y), in twips, lands on the edited text of this view, or undefined
	/// when the cache does not tell.
	protected _editedTextHitAt(_x: number, _y: number): boolean | undefined {
		return undefined;
	}

	/// True when a press at (x, y), in twips, lands on the edited text of this view, or when
	/// that is not known.
	override pressIsInEditedText(x: number, y: number): boolean {
		return this._editedTextHitAt(x, y) ?? true;
	}

	/// True while input that did not show here waits for the engine.
	protected _inputWaits(): boolean {
		return this._unpredicted.waits();
	}

	override noteSentMessage(message: string): void {
		this._unpredicted.noteMessage(message);
		// A command without a number changes the text of a running edit only in the engine.
		if (app.file.textCursor.visible) this._unpredicted.noteUnnumbered(message);
	}

	override inputApplied(inputSequence: number): void {
		this._unpredicted.appliedUpTo(inputSequence);
		this._endAnsweredUpTo(inputSequence);
		// An entry of an ended edit that the engine never reported went when its wait ran
		// out.
		const ended = this._endedEditAside;
		if (
			ended &&
			inputSequence >= ended.endSequence &&
			!this._cache.get(ended.partId)?.objects.has(ended.entryId)
		)
			this._forgetEndedEdit();
	}

	/// The sequence number of the selection change that ended this view's text edit while the
	/// edit held input that the engine had not answered, until the engine answers the change.
	protected _editEndSequence: number | undefined;

	override editEndsAt(sequence: number): void {
		this._editEndSequence = sequence;
	}

	override reportsEndedEdit(inputSequence: number | undefined): boolean {
		return (
			this._editEndSequence !== undefined &&
			inputSequence !== undefined &&
			inputSequence < this._editEndSequence
		);
	}

	// An answer of the engine numbered at or above the selection change reflects the change.
	private _endAnsweredUpTo(inputSequence: number | undefined): void {
		if (
			this._editEndSequence !== undefined &&
			inputSequence !== undefined &&
			inputSequence >= this._editEndSequence
		)
			this._editEndSequence = undefined;
	}

	/// The cached tree and caret of the part the caret is in, with text selected or not, or null
	/// when no caret is visible, the part is not cached or the text of the caret is edited at
	/// the server alone.
	protected abstract _caretTarget(): EditTarget | null;

	/// The caret position in the edit target, read from the tree as it is now, or null when
	/// the tree shows no such place.
	protected abstract _caretPositionIn(
		target: EditTarget,
	): cool.CaretPosition | null;

	/// The entry that takes the caret for a press at (x, y), in document twips, with the edit
	/// target of that entry. hitId is the entry at the point, if any. Null when the press is
	/// for the server.
	protected abstract _pressedEntry(
		x: number,
		y: number,
		hitId: number | undefined,
	): PressedEntry | null;

	/// The part that the predicted edits lie on, or undefined when no part is named.
	protected abstract _editedPartId(): cool.VectorPartGuid | undefined;

	/// The object that is edited through the entry. It is the entry itself, unless the entry
	/// stands for a running edit of another object.
	protected _editedObjectOf(
		_partId: cool.VectorPartGuid,
		entryId: number,
	): number {
		return entryId;
	}

	/// Where the primitives of an entry start in the twips of its part: at zero for data in page
	/// coordinates, and at the top left of the box of the entry for data in entry coordinates.
	/// Null when the data is in entry coordinates and the entry is not known.
	static entryOrigin(
		data: cool.VectorPrimitivesData,
		entry: cool.SlideObject | undefined,
	): cool.PointLike | null {
		if (data.coordinates !== 'entry') return { x: 0, y: 0 };
		return entry ? { x: entry.x ?? 0, y: entry.y ?? 0 } : null;
	}

	/// Where the twips of a part start in document twips, or null when the place of the part
	/// in the document is not known. The twips of a slide are document twips already.
	protected _partOrigin(_partId: cool.VectorPartGuid): cool.PointLike | null {
		return { x: 0, y: 0 };
	}

	/// Where the primitives of an entry start in document twips, or null when the part or the
	/// entry is not known.
	protected _entryOrigin(
		data: cool.VectorPrimitivesData,
		entryId: number | undefined,
	): cool.PointLike | null {
		const partOrigin = this._partOrigin(data.partId);
		const origin = VectorPartManagerBase.entryOrigin(
			data,
			entryId === undefined ? undefined : data.objects.get(entryId),
		);
		if (!partOrigin || !origin) return null;
		return { x: partOrigin.x + origin.x, y: partOrigin.y + origin.y };
	}

	// A caret in the twips of the entry, moved to document twips, or null.
	private _inDocument(
		data: cool.VectorPrimitivesData,
		entryId: number | undefined,
		geometry: cool.CaretGeometry,
	): cool.CaretGeometry | null {
		const origin = this._entryOrigin(data, entryId);
		if (!origin) return null;
		return {
			x: geometry.x + origin.x,
			top: geometry.top + origin.y,
			height: geometry.height,
		};
	}

	/// The color that automatic text has at the caret: in the run at the caret, or on the page
	/// where the tree shows no run there, as in empty text. Undefined without a caret here.
	override caretColor(): string | undefined {
		const target = this._caretTarget();
		if (!target) return undefined;
		// the caret is over the document, which draws fills in the colors of the view
		this._setUpRenderer(
			target.tree.data,
			/*editView=*/ true,
			/*authoredColors=*/ false,
		);
		const position = this._caretPositionIn(target);
		return position ?
				this._renderer.automaticTextColor(position.run.primitive)
			:	this._renderer.automaticPageColor();
	}

	/// True when a keystroke at the caret can be predicted. The tree stays
	/// unchanged.
	override canPredictAtCaret(): boolean {
		return this._typedEdits.canTypeAt(
			VectorPartManagerBase._typingCaret(),
			() => this._typingPlace(),
		);
	}

	/// Insert typed text into the cached tree so it shows before the server re-renders. It
	/// replaces a selection in the caret's paragraph, as in the engine. True when the tree
	/// changed.
	override predictTextInsert(text: string): boolean {
		return this._predictEdit((selected) => cool.typedChange(text, selected));
	}

	/// Delete before characters left of the caret and after characters right of it in the
	/// cached tree. A selection in the caret's paragraph is the first one deleted, as in the
	/// engine. True when the tree changed.
	override predictTextDelete(before: number, after: number): boolean {
		if (before <= 0 && after <= 0) return false;
		return this._predictEdit((selected) =>
			cool.deletedChange(before, after, selected),
		);
	}

	/// Breaks the paragraph in two at the caret in the cached tree, as Enter does. A selection
	/// in the caret's paragraph is deleted first. True when the tree changed.
	override predictParagraphBreak(): boolean {
		return this._predictEdit((selected) => cool.paragraphBreakChange(selected));
	}

	/*
		The anchor a move here selects from, or null for no selection. Undefined when the
		move is for the server: the anchor is not known here, or the move drops a selection
		by a rule that is not known here.
	*/
	private _anchorForMove(
		caret: cool.LogicalCaret,
		extend: boolean,
	): cool.LogicalCaret | null | undefined {
		const anchor = app.file.textCursor.anchor ?? null;
		// A selection over a paragraph break alone draws no rectangle and still has its
		// anchor.
		if (extend && anchor) return anchor;
		if (TextSelections.isActive())
			return !extend && this._plainMoveStartsAtCaret() ? null : undefined;
		return extend ? { paragraph: caret.paragraph, index: caret.index } : null;
	}

	/// True when a move without Shift over selected text starts at the caret and drops the
	/// selection.
	protected _plainMoveStartsAtCaret(): boolean {
		return false;
	}

	/// Move the caret one character left (step -1) or right (step 1). With extend, the
	/// selection follows the caret. True when it moved.
	override moveCaretByCharacter(
		step: cool.CaretStep,
		extend: boolean = false,
	): boolean {
		return this._stepCaret(extend, (position, logical) =>
			cool.stepByCharacter(position, logical, step),
		);
	}

	/// Move the caret one word left (step -1) or right (step 1). With extend, the selection
	/// follows the caret. True when it moved.
	override moveCaretByWord(
		step: cool.CaretStep,
		extend: boolean = false,
	): boolean {
		return this._stepCaret(extend, (position, logical) =>
			cool.stepByWord(position, logical, step),
		);
	}

	// Move the caret to where step takes it, and with extend select from the anchor to it. True
	// when it moved.
	protected _stepCaret(
		extend: boolean,
		step: (
			position: cool.CaretPosition,
			logical: cool.LogicalCaret,
		) => cool.LogicalCaret | null,
	): boolean {
		const start = this._moveStart(extend);
		if (!start) return false;
		const logical = step(start.position, start.logical);
		return (
			logical !== null &&
			this._moveCaret(start.target, start.entryId, logical, start.anchor)
		);
	}

	// Move the caret to where place puts it in the text of its entry, and with extend select
	// from the anchor to it. True when it is there.
	protected _moveCaretInText(
		extend: boolean,
		place: (text: cool.ObjectText) => cool.LogicalCaret | null,
	): boolean {
		const start = this._moveStart(extend);
		if (!start) return false;
		const text = this._textOf(start.target.tree, start.entryId);
		const logical = text ? place(text) : null;
		return (
			logical !== null &&
			this._moveCaret(start.target, start.entryId, logical, start.anchor)
		);
	}

	// Where a caret key moves the caret from: the edited part, the caret, the anchor the move
	// selects from and the caret's entry. Null when the move is for the server.
	private _moveStart(extend: boolean): {
		target: EditTarget;
		logical: cool.LogicalCaret;
		anchor: cool.LogicalCaret | null;
		position: cool.CaretPosition;
		entryId: number;
	} | null {
		const target = this._caretTargetForInput();
		if (!target || !target.logical) return null;
		const anchor = this._anchorForMove(target.logical, extend);
		if (anchor === undefined) return null;
		const position = this._caretPositionIn(target);
		const entryId = position?.objectId;
		if (!position || entryId === undefined) return null;
		return { target, logical: target.logical, anchor, position, entryId };
	}

	/// Move the caret one line up (step -1) or down (step 1), keeping its starting x over
	/// several moves. With extend, the selection follows the caret. True when it moved.
	override moveCaretByLine(
		step: cool.CaretStep,
		extend: boolean = false,
	): boolean {
		const start = this._moveStart(extend);
		if (!start) return false;
		const { target, entryId, position } = start;

		const travel = this._travelX;
		const x =
			(
				travel &&
				travel.logical.paragraph === start.logical.paragraph &&
				travel.logical.index === start.logical.index
			) ?
				travel.x
			:	position.geometry().x;
		const logical =
			this._textOf(target.tree, entryId)?.caretOnNextLine(
				position.run,
				x,
				step,
			) ?? null;
		if (!logical || !this._moveCaret(target, entryId, logical, start.anchor))
			return false;
		this._travelX = { x, logical: { ...logical } };
		return true;
	}

	// The x kept over moves by line, and the caret the last of them left.
	private _travelX: { x: number; logical: cool.LogicalCaret } | null = null;

	// The edited part, the entry and the caret where a press at (x, y) on the object hitId
	// lands, or null when the press is for the server.
	private _pressAt(
		x: number,
		y: number,
		hitId: number | undefined,
	): CaretPress | null {
		const pressed = this._pressedText(x, y, hitId);
		if (!pressed || this._labelSelectsItsParagraph(pressed)) return null;
		const logical = pressed.text.caretAtPoint(
			pressed.x,
			pressed.y,
			this._textPressReach(),
		);
		return logical ?
				{ target: pressed.target, entryId: pressed.entryId, logical }
			:	null;
	}

	/// How far beside the text of a line a press still puts the caret on that line, in twips,
	/// as the engine tests it, or undefined where no fixed distance applies.
	protected _textPressReach(): number | undefined {
		return undefined;
	}

	// The text where a press at (x, y) on the object hitId lands, or null when the press is for
	// the server.
	private _pressedText(
		x: number,
		y: number,
		hitId: number | undefined,
	): PressedText | null {
		if (this._unpredicted.waits()) return null;
		const pressed = this._pressedEntry(x, y, hitId);
		if (!pressed) return null;
		const { target, entryId } = pressed;
		const origin = this._entryOrigin(target.tree.data, entryId);
		if (!origin) return null;
		const text = this._textOf(target.tree, entryId);
		if (!text) return null;
		return { target, entryId, text, x: x - origin.x, y: y - origin.y };
	}

	/// True when the press lands on the bullet or the number of a paragraph, and the engine
	/// selects the paragraph for a press there. Elsewhere a bullet is part of the text in front
	/// of the paragraph.
	protected _labelSelectsItsParagraph(_pressed: PressedText): boolean {
		return false;
	}

	/*
		The pointer at (x, y), in document twips, in front of a line of the edited text that has a
		bullet or a number, in the names the engine sends: 'move' where a press selects the
		paragraph, 'text' where it puts the caret at the start of the text. Undefined elsewhere.
		hitId is the object at the point, if any.
	*/
	override labelPointerAt(
		x: number,
		y: number,
		hitId: number | undefined,
	): string | undefined {
		const pressed = this._pressedText(x, y, hitId);
		if (!pressed) return undefined;
		if (this._labelSelectsItsParagraph(pressed)) return 'move';
		return pressed.text.caretInFrontAt(pressed.x, pressed.y) ?
				'text'
			:	undefined;
	}

	/// Put the caret where a click at (x, y), in document twips, lands in the edited text, and
	/// drop any selection. hitId is the object at the point, if any. True when the caret moved.
	override placeCaretAt(
		x: number,
		y: number,
		hitId: number | undefined,
	): boolean {
		const press = this._pressAt(x, y, hitId);
		return (
			press !== null &&
			this._moveCaret(press.target, press.entryId, press.logical, null)
		);
	}

	/// Select the word under a double click at (x, y), in document twips, as the engine does.
	/// hitId is the object at the point, if any. True when the word is selected.
	override selectWordAt(
		x: number,
		y: number,
		hitId: number | undefined,
	): boolean {
		return this._selectAt(x, y, hitId, cool.wordAt);
	}

	/// Select the paragraph under a triple click at (x, y), in document twips. hitId is the
	/// object at the point, if any. True when the paragraph is selected.
	override selectParagraphAt(
		x: number,
		y: number,
		hitId: number | undefined,
	): boolean {
		return this._selectAt(x, y, hitId, cool.paragraphAt);
	}

	// Select the span that extent gives around the caret where a click at (x, y) lands.
	private _selectAt(
		x: number,
		y: number,
		hitId: number | undefined,
		extent: (
			position: cool.CaretPosition,
			logical: cool.LogicalCaret,
		) => cool.CaretSpan | null,
	): boolean {
		const press = this._pressAt(x, y, hitId);
		if (!press) return false;
		const { target, entryId, logical } = press;
		const position = target.tree.caretIn(entryId, logical);
		const span = position ? extent(position, logical) : null;
		return (
			span !== null && this._moveCaret(target, entryId, span.caret, span.anchor)
		);
	}

	// The entry and the caret where a drag that selects text started.
	protected _dragStart: { entryId: number; anchor: cool.LogicalCaret } | null =
		null;

	/// Start a drag that selects text from a press at (x, y), in document twips. hitId is the
	/// object at the point, if any. True when the caret moved to the press.
	override startTextDrag(
		x: number,
		y: number,
		hitId: number | undefined,
	): boolean {
		this._dragStart = null;
		const press = this._pressAt(x, y, hitId);
		if (
			!press ||
			!this._moveCaret(press.target, press.entryId, press.logical, null)
		)
			return false;
		this._dragStart = { entryId: press.entryId, anchor: press.logical };
		return true;
	}

	/// Select the text from where the drag started to the mouse at (x, y), in document twips.
	override dragTextTo(x: number, y: number): void {
		const start = this._dragStart;
		const target = this._caretTarget();
		const origin =
			target ? this._entryOrigin(target.tree.data, start?.entryId) : null;
		if (!start || !target || !origin) return;
		const logical = this._textOf(target.tree, start.entryId)?.caretNearPoint(
			x - origin.x,
			y - origin.y,
		);
		if (logical) this._moveCaret(target, start.entryId, logical, start.anchor);
	}

	override endTextDrag(): void {
		this._dragStart = null;
	}

	// Put the caret at logical in the entry and draw it, with the text from the anchor to it
	// selected. The engine is told later. False when no run shows the position.
	private _moveCaret(
		target: EditTarget,
		entryId: number,
		logical: cool.LogicalCaret,
		anchor: cool.LogicalCaret | null,
	): boolean {
		const local = target.tree.caretIn(entryId, logical)?.geometry();
		const geometry =
			local ? this._inDocument(target.tree.data, entryId, local) : null;
		if (!geometry) return false;
		// An anchor at the caret selects nothing.
		if (anchor && cool.compareCarets(anchor, logical) === 0) anchor = null;

		this._travelX = null;
		const partId = target.tree.data.partId;
		LocalCaret.moved({
			partId,
			entryId,
			objectId: this._editedObjectOf(partId, entryId),
			logical,
			anchor,
		});
		app.file.textCursor.logical = { ...logical };
		app.file.textCursor.anchor = anchor ? { ...anchor } : null;
		this._caretMovedTo(entryId);
		this._setCaretRectangle(geometry);
		this._showSelection(target.tree, entryId, anchor, logical);
		return true;
	}

	/// The caret moved here into the entry.
	// eslint-disable-next-line @typescript-eslint/no-empty-function
	protected _caretMovedTo(_entryId: number): void {}

	// Draw the selection from the anchor to the caret, or remove it without an anchor.
	private _showSelection(
		tree: cool.PredictionTree,
		entryId: number,
		anchor: cool.LogicalCaret | null,
		logical: cool.LogicalCaret,
	): void {
		const documentLayer = this._docLayer;
		if (!anchor) {
			if (TextSelections.isActive()) documentLayer.showTextSelection([]);
			return;
		}
		const origin = this._entryOrigin(tree.data, entryId);
		if (!origin) return;
		const rectangles =
			this._textOf(tree, entryId)?.selectionRectangles(anchor, logical) ?? [];
		documentLayer.showTextSelection(
			rectangles.map((rectangle) =>
				[
					rectangle.x + origin.x,
					rectangle.y + origin.y,
					rectangle.width,
					rectangle.height,
				].map(Math.round),
			),
		);

		// The handles go at the start and the end of the selection, in reading order.
		const [from, to] =
			cool.compareCarets(anchor, logical) <= 0 ?
				[anchor, logical]
			:	[logical, anchor];
		const handle = (caret: cool.LogicalCaret): cool.SimpleRectangle | null => {
			const local = tree.caretIn(entryId, caret)?.geometry();
			const geometry =
				local ? this._inDocument(tree.data, entryId, local) : null;
			return geometry ?
					new cool.SimpleRectangle(
						Math.round(geometry.x),
						Math.round(geometry.top),
						0,
						Math.round(geometry.height),
					)
				:	null;
		};
		TextSelections.setStartRectangle(handle(from), from === logical);
		TextSelections.setEndRectangle(handle(to), to === logical);
	}

	// Apply an edit at the caret, record it for replay and move the caret. build gets the code
	// points selected before and after the caret in its paragraph, or null without a selection,
	// and returns the change to apply.
	private _predictEdit(
		build: (selected: cool.SelectedAround | null) => cool.PredictedChange,
	): boolean {
		// The engine learns of a caret moved here before the edit, so the edit's number is
		// the one after it.
		LocalCaret.tell();
		const typed = this._typedEdits.type(
			VectorPartManagerBase._typingCaret(),
			() => this._typingPlace(),
			build,
			// An edit without an object id is not recorded.
			(place) => {
				const objectId = place.position.objectId;
				return objectId === undefined ? null : (
						{
							ticket: cool.InputSequence.ticketForTheNextMessage(),
							partId: place.tree.data.partId,
							objectId,
						}
					);
			},
		);
		if (!typed) {
			// The engine gets the change in the next message all the same.
			this._unpredicted.noteTheNextMessage();
			return false;
		}
		// The engine applies the rest of the change, which the text here then lacks.
		if (typed.partly) this._unpredicted.noteTheNextMessage();
		this._editedInPlace(
			typed.place.tree.data.partId,
			typed.place.position.objectId,
		);
		const target = typed.place.target;
		if (target.logical && typed.caretAfter) {
			target.logical.paragraph = typed.caretAfter.paragraph;
			target.logical.index = typed.caretAfter.index;
		}
		if (typed.replacedSelection) cool.dropReplacedSelection();
		this._placeCaret(target, typed.caretShift);
		this.changedHere();
		return true;
	}

	// Place the caret at its logical position in the edited tree, so it follows
	// text a re-wrap moved to another line, and redraw it. Without a logical
	// position, slide it along its line by the edit's width. target.caret is
	// the caret before the edit, which finds the edited object in the new tree.
	protected _placeCaret(target: EditTarget, fallbackShift: number): void {
		if (target.logical) {
			const local = this._caretPositionIn(target)?.geometry();
			const geometry =
				local ?
					this._inDocument(target.tree.data, target.entryId, local)
				:	null;
			if (geometry) {
				this._setCaretRectangle(geometry);
				return;
			}
		}
		this._advanceCaret(target.caret, fallbackShift);
	}

	private _advanceCaret(caret: cool.SimpleRectangle, shift: number): void {
		if (shift === 0) return;
		caret.moveBy([shift, 0]);
		(this._docLayer as any)._onUpdateCursor();
	}

	protected _setCaretRectangle(geometry: cool.CaretGeometry): void {
		cool.showCaret(geometry);
	}

	// The edits typed here that the engine has not answered, of every part.
	protected _typedEdits = new cool.TextPrediction<PredictedEditKey>();

	// The edits of the part.
	private static _ofPart(
		partId: cool.VectorPartGuid,
	): (edit: PredictedTextEdit) => boolean {
		return (edit) => edit.partId === partId;
	}

	// Drop the part's edits and ask for the whole part again, as the cached tree
	// still holds the predicted text. A full response replaces every object,
	// where a delta replaces only those the server changed. The cached tree
	// stays drawn until the response arrives.
	private _abandonEdits(partId: cool.VectorPartGuid): void {
		this._typedEdits.forget(VectorPartManagerBase._ofPart(partId));
		const data = this._cache.get(partId);
		if (!data) return;
		// A request out for the page is answered with a delta, so the full one goes out
		// beside it.
		this._pageRequests.forget(partId);
		this._pageRequests.request(
			partId,
			() => this._sendVectorPrimitivesRequest(partId, data.mode),
			{ data: data.mode },
		);
	}

	// Drop the edits the content includes and replay the rest, only on the
	// replaced objects when given. Content without a sequence drops all of the
	// part's edits. An edit that no longer fits drops them too and re-fetches
	// the part, as the edits replayed before it stay in the tree.
	private _reconcile(
		partId: cool.VectorPartGuid,
		inputSequence: number | undefined,
		replaced?: number[],
	): void {
		if (partId === this._editedPartId()) {
			this._unpredicted.contentAnsweredUpTo(inputSequence);
			this._endAnsweredUpTo(inputSequence);
		}
		const ofPart = VectorPartManagerBase._ofPart(partId);
		if (!this._typedEdits.has(ofPart)) return;
		if (
			replaced &&
			inputSequence !== undefined &&
			this._answerCarriesEditedEntries()
		) {
			// An edit this delta answers whose entry came without new content was not applied,
			// so the part is asked for whole, which takes the predicted text out of the tree.
			const sequence: number = inputSequence;
			const replacedIds: number[] = replaced;
			const notApplied = this._typedEdits.has(
				(edit) =>
					ofPart(edit) &&
					edit.ticket.appliedBy(sequence) &&
					!replacedIds.includes(edit.objectId),
			);
			if (notApplied) {
				this._abandonEdits(partId);
				return;
			}
		}
		const remaining = this._typedEdits.answered(inputSequence, ofPart);
		const toReplay =
			replaced ?
				remaining.filter((edit) => replaced.includes(edit.objectId))
			:	remaining;
		if (!toReplay.length) return;
		const data = this._cache.get(partId);
		if (!data) {
			this._typedEdits.forget(ofPart);
			return;
		}
		const tree = this._treeOf(data);
		const treeChanged = cool.TextPrediction.applyAgain(toReplay, (edit) => {
			this._editedInPlace(partId, edit.objectId);
			return { tree, objectId: edit.objectId };
		});
		if (!treeChanged) this._abandonEdits(partId);
		if (treeChanged) {
			// The newest edit of the running edit set the caret, replayed or not,
			// unless the caret moved here after it.
			const running = remaining.filter((edit) => !this._inEndedEdit(edit));
			const newest = running[running.length - 1];
			const moved = LocalCaret.ahead();
			const caret =
				(
					moved &&
					moved.caret.partId === partId &&
					(!newest || moved.sequence > cool.UnansweredEdits.sentAs(newest))
				) ?
					{ entryId: moved.caret.entryId, logical: moved.caret.logical }
				: newest ? { entryId: newest.objectId, logical: newest.caretAfter }
				: null;
			const local =
				caret &&
				this._treeOf(data).caretIn(caret.entryId, caret.logical)?.geometry();
			const geometry =
				caret && local ? this._inDocument(data, caret.entryId, local) : null;
			if (geometry) this._setCaretRectangle(geometry);
			if (caret)
				app.file.textCursor.logical = {
					paragraph: caret.logical.paragraph,
					index: caret.logical.index,
				};
		}
		this.changedHere();
	}

	/// True when the delta that answers an applied edit always carries the new content of the
	/// entry the edit went into. An answered edit whose entry came without new content was then
	/// not applied by the engine.
	protected abstract _answerCarriesEditedEntries(): boolean;

	/// True for a text selection that the engine sent for the input up to inputSequence, when
	/// a change that shows here in the running edit is newer and not answered yet. Such a
	/// change replaces the selected text, so the selection is gone here.
	override selectionPredatesEdits(inputSequence: number | undefined): boolean {
		if (inputSequence === undefined) return false;
		const partId = this._editedPartId();
		if (partId === undefined) return false;
		const newest = this._typedEdits.newest(
			(edit) =>
				VectorPartManagerBase._ofPart(partId)(edit) && !this._inEndedEdit(edit),
		);
		// A change whose message has not gone out yet is newer than every answer.
		return (
			newest !== undefined &&
			inputSequence < (newest.ticket.sentAs() ?? Infinity)
		);
	}

	/// True when the update is older than the newest edit, so the local caret
	/// stays. A current update that puts the caret elsewhere, as after
	/// autocorrect, drops the edits and re-fetches the part.
	override keepPredictedCaret(update: cool.CaretUpdate): boolean {
		const inputSequence = cool.numberInMessage(update.inputSequence);
		this._unpredicted.caretAnsweredUpTo(inputSequence);
		// The caret of an edit that a selection change ended is not this view's caret.
		if (this.reportsEndedEdit(inputSequence)) return true;
		this._endAnsweredUpTo(inputSequence);
		// The caret moved here, read before isAhead clears it once the engine has caught
		// up.
		const moved = LocalCaret.ahead();
		if (LocalCaret.isAhead(update)) return true;
		const partId = this._editedPartId();
		if (partId === undefined) return false;
		return this._typedEdits.keepsCaret(update, {
			// A running edit's entry keeps its id across objects, so compare with the
			// edited object.
			inEdit: (objectId, newest) =>
				objectId === this._editedObjectOf(partId, newest.objectId),
			// The caret is in the running edit.
			matches: (edit) =>
				VectorPartManagerBase._ofPart(partId)(edit) && !this._inEndedEdit(edit),
			// A caret moved here after the newest edit is where the engine's caret
			// answers from.
			expected: (newest) =>
				(
					moved &&
					moved.caret.partId === partId &&
					moved.sequence > cool.UnansweredEdits.sentAs(newest)
				) ?
					moved.caret.logical
				:	newest.caretAfter,
			elsewhere: () => this._abandonEdits(partId),
		});
	}

	/// Draw again what shows the parts, once a picture or a font that they use has loaded. The
	/// base class does nothing, because the change listeners report the change.
	protected _redrawPartsUsing(
		_parts: Set<cool.VectorPartGuid> | undefined,
		// eslint-disable-next-line @typescript-eslint/no-empty-function
	): void {}

	/// Mark every cached part as stale. A client that was away while a part changed has
	/// nothing else that tells it so. The views and the previews in view draw again, and each
	/// stale part they draw asks for the delta since the version held, or a header alone
	/// when nothing changed. A part that is not drawn is not asked for until it is.
	override revalidateCachedParts(): void {
		for (const partId of this._cache.keys()) this._staleParts.add(partId);
		this._fireChanged([]);
		app.map.fire('vectorcontentstale');
	}

	/// Drop cached data for a page and any in-flight state, and the bitmaps
	/// no other cached page uses. The predicted edits stay pending.
	override clearCachedPart(partId: cool.VectorPartGuid): void {
		this._dropCachedPart(partId);
		this._fireChanged();
	}

	/// Drop the cached data of a part and any request for it, and tell the server to forget
	/// the part.
	protected _dropCachedPart(partId: cool.VectorPartGuid): void {
		this._forgetAtServer(partId);
		this._cache.delete(partId);
		this._staleParts.delete(partId);
		this._pageRequests.forget(partId);
		this._resources.release(partId);
	}

	/// Drop the cached data of every part and every request, and tell the server to forget
	/// each part.
	protected _dropAllCachedParts(): void {
		for (const partId of Array.from(this._askedParts))
			this._forgetAtServer(partId);
		this._cache.clear();
		this._staleParts.clear();
		this._pageRequests.forgetAll();
	}

	// Tell the server that a part it was asked for is held no more, so it stops pushing the
	// changes of the part. Messages arrive in the order they are sent, so a request that
	// follows makes the server push them again.
	private _forgetAtServer(partId: cool.VectorPartGuid): void {
		if (!this._askedParts.has(partId)) return;
		const requestOut = this._pageRequests.isOut(partId);
		// A part that is not cached has its answer on the way. The answer is taken into the
		// cache when it comes, so the part stays one the server pushes the changes of.
		if (requestOut && !this._cache.has(partId)) return;
		this._answersToLeaveOut.add(partId);
		this._askedParts.delete(partId);
		app.socket.sendMessage(
			'commandvalues command=.uno:VectorForgetPart?partid=' + partId,
		);
	}

	/// Drop the cached primitive trees for every part so the views
	/// re-fetch them. Decoded bitmaps stay cached, since an image that
	/// actually changed comes back under a new checksum anyway. The
	/// predicted edits stay pending.
	override clearAllParts(): void {
		this._dropAllCachedParts();
		this._resources.forgetOwners();
		this._fireChanged();
	}

	/// Drop the decoded bitmaps and the primitive trees that reference
	/// them, so the next paint re-fetches what it draws. The loaded
	/// fonts stay registered, since they are few and small. The predicted
	/// edits stay pending.
	override reclaimGraphicsMemory(): void {
		super.reclaimGraphicsMemory();
		this._resources.forgetOwners();
		this._dropAllCachedParts();
		this._fireChanged();
	}

	/// Drop all cached data for all parts.
	override discardAllCache(): void {
		LocalCaret.forget();
		this._dropAllCachedParts();
		this._typedEdits.forget();
		this._resources.discard();
		this._renderer.releaseScratchCanvases();
		this._renderer.releaseColorChangedImages();
		this._fireChanged();
	}
}
