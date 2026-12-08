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
 * TextPageVectorSection - Canvas section that draws the pages of a text document from vector
 * primitives. Each page is a part of its own, asked for by the id the status names it by, and
 * drawn where the view layout puts it. Only the pages in view and the pages around them are asked
 * for, the pages in view at once and the pages around them a few at a time. These are the wanted
 * pages, which stay cached, and the cache drops the other pages once it holds more than its
 * budget.
 *
 * Other sections ask for a redraw often, so the pixels of each page in view are kept on a canvas
 * of its own, and a redraw of a page that did not change copies them. Where entries changed, only
 * their old and new regions are drawn again. A page too large for the pixel budget, as at a high
 * zoom, is drawn from its primitives at each redraw.
 */

namespace cool {
	/// What the section keeps of a page between redraws.
	interface KeptTextPage {
		/// The data the page was drawn from.
		data: VectorPrimitivesData;
		/// Everything else the pixels depend on. Empty when the page could not be drawn whole.
		key: string;
		/// The pixels of the page with a margin around it, or null for a page that is drawn
		/// from its primitives at each redraw.
		canvas: HTMLCanvasElement | null;
		/// The entries drawn, their paint order, and the changes announced when they were drawn.
		drawn: Map<number, DrawnEntry>;
		order: string;
		changesSeen: number;
	}

	/// An entry as it was drawn: the object, its count of edits in place, and its extent in
	/// twips of the page as [left, top, right, bottom], null where not known.
	interface DrawnEntry {
		entry: SlideObject;
		edits: number;
		extent: number[] | null;
	}

	export class TextPageVectorSection extends CanvasSectionObject {
		processingOrder: number = app.CSections.VectorContent.processingOrder;
		drawingOrder: number = app.CSections.VectorContent.drawingOrder;
		zIndex: number = app.CSections.VectorContent.zIndex;
		boundToSection: string = 'tiles';
		interactable: boolean = false;

		/// The manager the section draws the pages of.
		private readonly _manager: WriterVectorManager;

		constructor(manager: WriterVectorManager) {
			super(app.CSections.VectorContent.name);
			this._manager = manager;

			// A page that arrived or changed is drawn again.
			RenderManager.onVectorChanged(this._onVectorChanged);
			// Text drawn in a font of the browser that was still loading is drawn again in
			// that font.
			document.fonts?.addEventListener('loadingdone', this._onFontsLoaded);
		}

		/// The margin kept around a page, in pixels, for what an entry draws beyond its box.
		private static readonly keptMargin = 16;

		/// The most pixels all the kept canvases hold together, whatever the size of the view.
		private static readonly mostKeptPixels = 16000000;

		// The kept pixels of the pages, by page id.
		private _kept = new Map<string, KeptTextPage>();

		// The pages in view at the last redraw and the pages around them, each with its data,
		// its top left in pixels of the section and its rectangle in twips of the document. The
		// data is undefined for a page in view whose data has not arrived and for a page around
		// the view, which shows its paper alone.
		private _drawnPages: {
			pageId: string;
			data: VectorPrimitivesData | undefined;
			origin: number[];
			rectangle: number[];
		}[] = [];
		// The twips to core pixels scale of the last redraw, and the left and top of the view
		// then, in core pixels. Zero before the first redraw.
		private _drawnScale = 0;
		private _drawnViewX = 0;
		private _drawnViewY = 0;

		// Changes announced, and those that may have changed anything, such as the colors of
		// the view.
		private _changes = 0;
		private _changesOfAll = 0;

		// Changes of vector content arrive here and none name the page they changed. answered
		// contains the ids of the objects the engine replaced, or an empty list for a change
		// made locally (i.e. predicted typing). If answered is null, anything may have
		// changed, so every page is redrawn in full.
		private _onVectorChanged = (answered?: number[]): void => {
			++this._changes;
			if (answered === undefined) ++this._changesOfAll;
			if (app.sectionContainer) app.sectionContainer.requestReDraw();
		};

		private _onFontsLoaded = (): void => this._onVectorChanged();

		onRemove(): void {
			RenderManager.offVectorChanged(this._onVectorChanged);
			document.fonts?.removeEventListener('loadingdone', this._onFontsLoaded);
			this._kept.clear();
		}

		// Draw the page from its primitives with its top left at (x, y), in pixels of the
		// context, or only the entries drawsEntry accepts. A page that cannot be drawn is
		// reported, and the other pages and sections still draw. True when it was drawn.
		private _renderPage(
			context: CanvasRenderingContext2D,
			pageId: string,
			data: VectorPrimitivesData,
			x: number,
			y: number,
			scale: number,
			drawsEntry?: (entry: SlideObject) => boolean,
		): boolean {
			context.save();
			try {
				context.translate(x, y);
				context.scale(scale, scale);
				this._manager.renderTextPage(context, data, drawsEntry);
				return true;
			} catch (error) {
				app.console.error(
					'TextPageVectorSection: page ' +
						pageId +
						' could not be drawn: ' +
						error,
				);
				return false;
			} finally {
				context.restore();
			}
		}

		// True when the box of every entry that draws lies on the page, or beyond it by at
		// most the slack, in twips.
		private static _staysOnPage(
			data: VectorPrimitivesData,
			width: number,
			height: number,
			slack: number,
		): boolean {
			for (const entry of data.objects.values()) {
				if (!entry.primitives?.length || entry.printed === false) continue;
				if (
					entry.x === undefined ||
					entry.y === undefined ||
					entry.width === undefined ||
					entry.height === undefined ||
					entry.x < -slack ||
					entry.y < -slack ||
					entry.x + entry.width > width + slack ||
					entry.y + entry.height > height + slack
				)
					return false;
			}
			return true;
		}

		// The pixels all the kept canvases hold together.
		private _keptPixels(): number {
			let pixels = 0;
			for (const kept of this._kept.values())
				if (kept.canvas) pixels += kept.canvas.width * kept.canvas.height;
			return pixels;
		}

		// A canvas of that size for the page, or null when the kept canvases would hold more
		// pixels than the budget with it. The canvases of pages out of view go first.
		private _canvasFor(
			pageId: string,
			width: number,
			height: number,
			inView: Set<string>,
		): HTMLCanvasElement | null {
			const budget = Math.min(
				3 * this.size[0] * this.size[1],
				TextPageVectorSection.mostKeptPixels,
			);
			const own = this._kept.get(pageId)?.canvas ?? null;
			let others = this._keptPixels() - (own ? own.width * own.height : 0);
			if (others + width * height > budget) {
				for (const [otherId, kept] of Array.from(this._kept)) {
					if (inView.has(otherId) || !kept.canvas) continue;
					others -= kept.canvas.width * kept.canvas.height;
					this._kept.delete(otherId);
				}
			}
			if (others + width * height > budget) return null;

			const canvas = own ?? document.createElement('canvas');
			if (canvas.width !== width || canvas.height !== height) {
				canvas.width = width;
				canvas.height = height;
			}
			return canvas;
		}

		// Draw the page with its top left at the origin, in pixels of the section, from its
		// kept pixels, which are made anew when what they depend on changed. False when the
		// page keeps no pixels, and nothing was drawn.
		private _drawKeptPage(
			pageId: string,
			data: VectorPrimitivesData,
			origin: number[],
			rectangle: number[],
			scale: number,
			inView: Set<string>,
		): boolean {
			const margin = TextPageVectorSection.keptMargin;
			// The canvas lies on whole pixels, and the page starts in it at the same part of a
			// pixel as in the section, so its edges and its text fall on the same pixels.
			const left = Math.floor(origin[0]);
			const top = Math.floor(origin[1]);
			const x = margin + origin[0] - left;
			const y = margin + origin[1] - top;
			const width = Math.ceil(x + rectangle[2] * scale) + margin;
			const height = Math.ceil(y + rectangle[3] * scale) + margin;
			const paper = cool.VectorColors.documentBackground();
			const key = [
				this._changesOfAll,
				this._manager.resourceLoadsFor(data.partId),
				scale,
				x,
				y,
				width,
				height,
				rectangle[2],
				rectangle[3],
				paper,
			].join(':');

			let kept = this._kept.get(pageId);
			const paperRect = [x, y, rectangle[2] * scale, rectangle[3] * scale];
			if (
				!kept ||
				kept.data !== data ||
				kept.key !== key ||
				(kept.canvas && !this._redrawChanged(kept, scale, paperRect))
			) {
				// An entry may draw beyond its box by half the margin and still be whole.
				const canvas =
					(
						TextPageVectorSection._staysOnPage(
							data,
							rectangle[2],
							rectangle[3],
							margin / 2 / scale,
						)
					) ?
						this._canvasFor(pageId, width, height, inView)
					:	null;
				const context = canvas?.getContext('2d') ?? null;
				kept = {
					data,
					key,
					canvas: context ? canvas : null,
					drawn: this._drawnEntries(data),
					order: data.order.join(),
					changesSeen: this._changes,
				};
				this._kept.set(pageId, kept);
				// A page that was not drawn whole is drawn again at the next redraw.
				if (context && !this._drawOn(context, pageId, data, scale, paperRect))
					kept.key = '';
			}
			if (!kept.canvas) return false;
			this.context.drawImage(kept.canvas, left - margin, top - margin);
			return true;
		}

		// Clear the context and draw the page on its paper, as it is drawn in the section.
		private _drawOn(
			context: CanvasRenderingContext2D,
			pageId: string,
			data: VectorPrimitivesData,
			scale: number,
			paperRect: number[],
			drawsEntry?: (entry: SlideObject) => boolean,
		): boolean {
			context.setTransform(1, 0, 0, 1, 0, 0);
			context.clearRect(0, 0, context.canvas.width, context.canvas.height);
			context.fillStyle = cool.VectorColors.documentBackground();
			context.fillRect(paperRect[0], paperRect[1], paperRect[2], paperRect[3]);
			const [x, y] = paperRect;
			return this._renderPage(context, pageId, data, x, y, scale, drawsEntry);
		}

		// Where the entry draws. Text typed here changes an entry in place and can reach past
		// the box the engine gave it, so such an entry takes in the lines of its text.
		private _extentOf(
			data: VectorPrimitivesData,
			entry: SlideObject,
		): number[] | null {
			const { x, y, width, height } = entry;
			if (
				x === undefined ||
				y === undefined ||
				width === undefined ||
				height === undefined
			)
				return null;

			const extent = [x, y, x + width, y + height];
			if (!this._manager.entryEdits(entry)) return extent;

			const origin = VectorPartManagerBase.entryOrigin(data, entry);
			if (!origin) return null;

			// moved: the text is in a container that may move it, so its place is not known.
			const grow = (primitives: Primitive[], moved: boolean): boolean =>
				primitives.every((primitive) => {
					const type = primitive.type ?? '';
					if (
						type === TextSimplePortionPrimitive.type ||
						type === TextDecoratedPortionPrimitive.type
					) {
						const { matrix, advances, lineAscent, lineHeight } =
							primitive as TextSimplePortionPrimitive;
						if (moved || !matrix || matrix[1] || matrix[2] || !advances)
							return false;
						if (lineAscent === undefined || lineHeight === undefined)
							return false;

						const left = origin.x + matrix[4];
						const top = origin.y + matrix[5] - lineAscent;
						const right =
							left + advances.reduce((sum, advance) => sum + advance, 0);
						extent[0] = Math.min(extent[0], left);
						extent[1] = Math.min(extent[1], top);
						extent[2] = Math.max(extent[2], right);
						extent[3] = Math.max(extent[3], top + lineHeight);
					}

					const plain = TextPageVectorSection._plainContainer(type);
					return (
						!primitive.children || grow(primitive.children, moved || !plain)
					);
				});
			return grow(entry.primitives ?? [], false) ? extent : null;
		}

		private _drawnEntries(data: VectorPrimitivesData): Map<number, DrawnEntry> {
			const drawn = new Map<number, DrawnEntry>();
			for (const id of data.order) {
				const entry = data.objects.get(id);
				if (!entry?.primitives?.length || entry.printed === false) continue;

				const edits = this._manager.entryEdits(entry);
				drawn.set(id, { entry, edits, extent: this._extentOf(data, entry) });
			}
			return drawn;
		}

		// Rectangles as [left, top, right, bottom]: whether they overlap, and their bounds.
		private static _overlap(a: number[], b: number[]): boolean {
			return a[0] < b[2] && a[2] > b[0] && a[1] < b[3] && a[3] > b[1];
		}

		private static _union(a: number[], b: number[]): number[] {
			return [0, 1]
				.map((i) => Math.min(a[i], b[i]))
				.concat([2, 3].map((i) => Math.max(a[i], b[i])));
		}

		// Redraw kept pixels where entries changed since they were last drawn. Done in one
		// rectangle around where each entry drew and where it draws now, half the margin around,
		// as an entry may draw that far past its box. False when the page should be drawn whole:
		// when the paint order changed, an extent is not known, an entry reaches past the page,
		// or the redraw rectangle covers half the page.
		private _redrawChanged(
			kept: KeptTextPage,
			scale: number,
			paperRect: number[],
		): boolean {
			if (kept.changesSeen === this._changes) return true;
			kept.changesSeen = this._changes;

			const { data, canvas } = kept;
			if (!canvas || kept.order !== data.order.join()) return false;

			const reach = TextPageVectorSection.keptMargin / 2;
			const pixels = (e: number[]) => [
				Math.floor(paperRect[0] + e[0] * scale) - reach,
				Math.floor(paperRect[1] + e[1] * scale) - reach,
				Math.ceil(paperRect[0] + e[2] * scale) + reach,
				Math.ceil(paperRect[1] + e[3] * scale) + reach,
			];

			const drawn = this._drawnEntries(data);
			const changed: number[][] = [];
			for (const [id, is] of drawn) {
				const was = kept.drawn.get(id);
				if (was && was.entry === is.entry && was.edits === is.edits) continue;
				if (!was?.extent || !is.extent) return false;
				changed.push(pixels(was.extent), pixels(is.extent));
			}
			kept.drawn = drawn;
			if (!changed.length) return true;

			const [pageWidth, pageHeight] = [
				paperRect[2] / scale,
				paperRect[3] / scale,
			];
			if (
				!TextPageVectorSection._staysOnPage(
					data,
					pageWidth,
					pageHeight,
					reach / scale,
				)
			)
				return false;

			// Text cut by a clip comes out the same but a path does not, nor a path in any non-
			// rectangular clip, so the rectangle grows to take in any non-text entry it reaches.
			let bounds = changed.reduce(TextPageVectorSection._union);
			for (let grown = true; grown;) {
				grown = false;
				for (const { entry, extent } of drawn.values()) {
					if (TextPageVectorSection._plainText(entry.primitives)) continue;
					if (!extent) return false;

					const at = pixels(extent);
					if (!TextPageVectorSection._overlap(at, bounds)) continue;

					const wider = TextPageVectorSection._union(bounds, at);
					grown ||= wider.some((value, i) => value !== bounds[i]);
					bounds = wider;
				}
			}

			const [left, top, right, bottom] = bounds;
			const context = canvas.getContext('2d');
			if (
				!context ||
				(right - left) * (bottom - top) > (canvas.width * canvas.height) / 2
			)
				return false;

			context.save();
			context.beginPath();
			context.rect(left, top, right - left, bottom - top);
			context.clip();
			const drawsEntry = (entry: SlideObject) => {
				const extent = drawn.get(entry.id ?? -1)?.extent;
				return (
					!extent || TextPageVectorSection._overlap(pixels(extent), bounds)
				);
			};
			const done = this._drawOn(
				context,
				data.partId,
				data,
				scale,
				paperRect,
				drawsEntry,
			);
			context.restore();
			return done;
		}

		// Whether the primitive type draws its children where they are: a group, the text
		// hierarchy, or what the engine sends decomposed.
		private static _plainContainer(type: string): boolean {
			return (
				type.includes(':') ||
				type.startsWith('textHierarchy') ||
				['group', 'objectInfo', 'exclusiveEditView'].includes(type)
			);
		}

		// Whether the primitives draw nothing but text, in plain containers.
		private static _plainText(primitives: Primitive[] | undefined): boolean {
			return (primitives ?? []).every((primitive) => {
				const type = primitive.type ?? '';
				if (type === TextSimplePortionPrimitive.type)
					return !primitive.children;
				return (
					TextPageVectorSection._plainContainer(type) &&
					TextPageVectorSection._plainText(primitive.children)
				);
			});
		}

		// Keep the pixels of the wanted pages only. A page that was drawn from its primitives
		// because the pixel budget had no room for it gets kept pixels again at its next redraw.
		private _keepPixelsOf(wanted: Set<string>): void {
			for (const [pageId, kept] of Array.from(this._kept))
				if (!wanted.has(pageId) || !kept.canvas) this._kept.delete(pageId);
		}

		/// Where the top left of the page lies in this section, in pixels.
		private static pageOrigin(
			layout: ViewLayoutBase,
			index: number,
			rectangle: number[],
		): number[] {
			const corner = new cool.SimplePoint(rectangle[0], rectangle[1]);
			const anchor = app.sectionContainer.getDocumentAnchor();
			// The multi-page layout places pages apart from where the document has them and
			// says where a given page went. The other layouts keep the document's places.
			const onCanvas =
				layout instanceof ViewLayoutMultiPage ?
					layout.documentPointToScreenWithIndex(corner, index)
				:	{
						x: layout.documentToViewX(corner),
						y: layout.documentToViewY(corner),
					};
			return [onCanvas.x - anchor[0], onCanvas.y - anchor[1]];
		}

		/*
			Draws the pages of the last redraw scaled to the zoom frame on screen. The zoom frame
			sets the scale and the view, so a point of a page lands where the frame shows it. A
			page with kept pixels is drawn from them, another page from its primitives, and a
			page without data shows its paper alone.
		*/
		private _drawZoomFrame(): void {
			const layout = app.activeDocument?.activeLayout;
			if (!layout || !this._drawnScale) return;

			const scale = app.twipsToPixels;
			const ratio = scale / this._drawnScale;
			const shiftX = this._drawnViewX * ratio - layout.viewedRectangle.pX1;
			const shiftY = this._drawnViewY * ratio - layout.viewedRectangle.pY1;
			const margin = TextPageVectorSection.keptMargin;
			for (const page of this._drawnPages) {
				const x = page.origin[0] * ratio + shiftX;
				const y = page.origin[1] * ratio + shiftY;
				this.context.fillStyle = cool.VectorColors.documentBackground();
				this.context.fillRect(
					x,
					y,
					page.rectangle[2] * scale,
					page.rectangle[3] * scale,
				);

				if (!page.data) continue;
				const kept = this._kept.get(page.pageId);
				if (kept?.canvas && kept.data === page.data) {
					// The kept pixels start at the whole pixel before the page, less the margin.
					const left = Math.floor(page.origin[0]) - margin;
					const top = Math.floor(page.origin[1]) - margin;
					this.context.drawImage(
						kept.canvas,
						left * ratio + shiftX,
						top * ratio + shiftY,
						kept.canvas.width * ratio,
						kept.canvas.height * ratio,
					);
				} else
					this._renderPage(this.context, page.pageId, page.data, x, y, scale);
			}
		}

		onDraw(): void {
			if (this.containerObject.isInZoomAnimation()) {
				this._drawZoomFrame();
				return;
			}

			const manager = this._manager;
			// The ids come with the rectangles, and until both arrived there is no page to name.
			const rectangles = manager.pageRectangles();
			const layout = app.activeDocument?.activeLayout;
			if (!layout) return;

			const scale = app.twipsToPixels;
			this._drawnPages = [];
			this._drawnScale = scale;
			this._drawnViewX = layout.viewedRectangle.pX1;
			this._drawnViewY = layout.viewedRectangle.pY1;
			// The pages in view, and the pages within one view height above and below them.
			const wanted = new Set<string>();
			const origins = new Map<number, number[]>();
			const nearby: string[] = [];
			const viewHeight = this.size[1];
			for (let index = 0; index < rectangles.length; ++index) {
				const pageId = manager.partIdAt(index);
				if (pageId === undefined) continue;
				const rectangle = rectangles[index];
				const origin = TextPageVectorSection.pageOrigin(
					layout,
					index,
					rectangle,
				);
				const width = rectangle[2] * scale;
				const height = rectangle[3] * scale;
				if (
					origin[0] + width < 0 ||
					origin[0] > this.size[0] ||
					origin[1] + height < -viewHeight ||
					origin[1] > 2 * viewHeight
				)
					continue;
				wanted.add(pageId);
				if (origin[1] + height >= 0 && origin[1] <= viewHeight)
					origins.set(index, origin);
				else {
					nearby.push(pageId);
					this._drawnPages.push({
						pageId,
						data: undefined,
						origin,
						rectangle,
					});
				}
			}
			if (origins.size === 0) {
				this._keepPixelsOf(wanted);
				return;
			}

			// With the cache off in the debug panel, no page keeps pixels, and every page in
			// view is drawn from its primitives.
			const keepsPixels = !app.map?._debug?.vectorCacheOff;
			if (!keepsPixels) this._kept.clear();

			const inView = new Set<string>();
			for (const index of origins.keys()) {
				const pageId = manager.partIdAt(index);
				if (pageId !== undefined) inView.add(pageId);
			}

			for (const [index, origin] of origins) {
				const rectangle = rectangles[index];

				// The paper is the document background of the view, and the page draws on it.
				this.context.fillStyle = cool.VectorColors.documentBackground();
				this.context.fillRect(
					origin[0],
					origin[1],
					rectangle[2] * scale,
					rectangle[3] * scale,
				);

				const pageId = manager.partIdAt(index);
				const data =
					pageId === undefined ? undefined : manager.requestTextPage(pageId);
				if (pageId !== undefined)
					this._drawnPages.push({ pageId, data, origin, rectangle });
				if (!data || pageId === undefined) continue;
				if (
					!keepsPixels ||
					!this._drawKeptPage(pageId, data, origin, rectangle, scale, inView)
				)
					this._renderPage(
						this.context,
						pageId,
						data,
						origin[0],
						origin[1],
						scale,
					);
			}

			this._keepPixelsOf(wanted);
			manager.keepTextPages(wanted);
			// The pages in view were asked for first, so they arrive first. The pages around
			// them are asked for a few at a time, while they are among the wanted pages.
			for (const pageId of nearby) manager.requestTextPageAhead(pageId);
		}
	}
}
