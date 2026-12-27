/* -*- js-indent-level: 8; fill-column: 100 -*- */
/*
 * window.L.CanvasTileLayer is a layer with canvas based rendering.
 */

/* global app cool $ _ JSDialog UNOKey DocumentBase ViewState RenderManager AnimatedGifManager */
/* global VideoPosterManager */
/* global CanvasSectionContainer CanvasOverlay SplitSection RenderGeometrySection URLPopUpSection */
/* global CursorHeaderSection CellCursorSection TextCursorSection CompareChangesLabelSection */
/* global OtherViewCellCursorSection OtherViewGraphicSelectionSection */
/* global Cursor GraphicSelection TextSelections CellSelectionMarkers CSelections CReferences */
/* global LocalCaret LocalCellCursor */
/* global CPolyUtil CPolygon CStyleData CalcValidityDropDown FormFieldButton */
/* global ShapeLockLabelSection ShapeLockCalloutSection DropCaretSection PageGridSettings */
/* global ClassicTableContext InPlaceCellCursorSection */

function clamp(num, min, max)
{
	return Math.min(Math.max(num, min), max);
}

window.L.TileSectionManager = window.L.Class.extend({

	initialize: function (layer) {
		this._layer = layer;
		this._canvas = this._layer._canvas;
		this._map = this._layer._map;
		var mapSize = { x:  app.sectionContainer.getWidth(), y:  app.sectionContainer.getHeight() };
		this._tilesSection = null; // Shortcut.

		if (window.L.Browser.cypressTest) // If cypress is active, create test divs.
			app.sectionContainer.testing = true;

		app.sectionContainer.onResize(mapSize.x, mapSize.y);

		var splitPanesContext = this._layer.getSplitPanesContext();
		this._splitPos = splitPanesContext ?
			splitPanesContext.getSplitPos() : new cool.Point(0, 0);
		this._updatesRunning = false;

		this._zoomAtDocEdgeX = true;
		this._zoomAtDocEdgeY = true;
	},

	getSplitPos: function () {
		var splitPanesContext = this._layer.getSplitPanesContext();
		return splitPanesContext ?
			splitPanesContext.getSplitPos().multiplyBy(app.dpiScale) :
			new cool.Point(0, 0);
	},

	// Details of tile areas to render
	_paintContext: function() {
		// Which tiles are drawn, and where, is anchored to viewBounds. The
		// layout scrolls itself, not the leaflet map, so read the viewed
		// rectangle (already in core pixels) so drawing tracks the scroll.
		var layout = app.activeDocument.activeLayout;
		var viewBounds;
		if (this._inZoomAnim && this._zoomStartViewBounds) {
			// During a zoom the viewed rectangle is driven to intermediate
			// frame values; anchor the frame and final-center computation to
			// the gesture's starting bounds instead.
			viewBounds = this._zoomStartViewBounds;
		} else {
			var r = layout.viewedRectangle;
			viewBounds = new cool.Bounds(
				new cool.Point(r.pX1, r.pY1),
				new cool.Point(r.pX1 + r.pWidth, r.pY1 + r.pHeight),
			);
		}
		var splitPanesContext = this._layer.getSplitPanesContext();
		var paneBoundsList = splitPanesContext ?
		    splitPanesContext.getPxBoundList(viewBounds) :
		    [viewBounds];

		return {
			 viewBounds: viewBounds,
			 paneBoundsList: paneBoundsList,
			 paneBoundsActive: splitPanesContext ? true: false,
			 splitPos: this.getSplitPos(),
		};
	},

	// Debug tool. Splits are enabled for only Calc for now.
	_addSplitsSection: function () {
		const splitSection = new SplitSection();
		app.sectionContainer.addSection(splitSection);
	},

	_removeSplitsSection: function () {
		var section = app.sectionContainer.getSectionWithName('calc grid');
		if (section) {
			section.setDrawingOrder(app.CSections.CalcGrid.drawingOrder);
			section.sectionProperties.strokeStyle = '#c0c0c0';
		}
		app.sectionContainer.removeSection(app.CSections.Debug.Splits.name);
	},

	// Debug tool
	_addTilePixelGridSection: function () {
		app.sectionContainer.addSection(new app.definitions.pixelGridSection());
	},

	_removeTilePixelGridSection: function () {
		app.sectionContainer.removeSection(app.CSections.Debug.TilePixelGrid.name);
	},

	_addDebugOverlaySection: function () {
		app.sectionContainer.addSection(new app.definitions.debugOverlaySection(this._map._debug));
	},

	_removeDebugOverlaySection: function () {
		app.sectionContainer.removeSection(app.CSections.Debug.DebugOverlay.name);
	},

	_addPreloadMap: function () {
		if (RenderManager.drawsFromPrimitives())
			return; // no bitmap tile grid to map
		this._preloadMap = new app.definitions.preloadMapOverlay();
	},

	_removePreloadMap: function () {
		if (!this._preloadMap)
			return;
		this._preloadMap.destroy();
		this._preloadMap = null;
	},

	update: function () {
		app.sectionContainer.requestReDraw();
	},

	/**
	 * Everything in this doc comment is speculation: I didn't write the code that supplies it and I'm guessing to
	 * have something to work on for this function. That said, given my observations, they seem incredibly likely to be correct
	 *
	 * @param pinchCenter {{x: number, y: number}} The current pinch center in doc core-pixels
	 * Normally expressed as an cool.Point instance
	 *
	 * @param pinchStartCenter {{x: number, y: number}} The pinch center at the start of the pinch in doc core-pixels
	 * Normally expressed as an cool.Point instance
	 *
	 * @param paneBounds {{min: {x: number, y: number}, max: {x: number, y: number}}} The edges of the current pane
	 * Traditionally this is the map border at the start of the pinch
	 *
	 * @param freezePane {{freezeX: boolean, freezeY: boolean}} Whether the pane is frozen in the x or y directions
	 *
	 * @param splitPos {{x: number, y: number}} The inset in core-pixels into the document caused by any splits (e.g. a frozen row at the start of the document)
	 *
	 * @param scale {number} The scale, relative to the initial size, of the document currently
	 * Or rather this is equivalent to: old_width / new_width
	 *
	 * @param findFreePaneCenter {boolean} Wether to return a center point
	 *
	 * @returns {{topLeft: {x: number, y: number}, center?: {x: number, y: number}}} An object with a top left point in core-pixels and optionally a center point
	 * Center is included iff findFreePaneCenter is true
	 * (probably this should be encoded into the type, e.g. with an overload when this is converted to TypeScript)
	 **/
	_getZoomDocPos: function (pinchCenter, pinchStartCenter, paneBounds, freezePane, splitPos, scale, findFreePaneCenter) {
		let xMin = 0;
		const hasXMargin = !this._layer.isCalc();
		if (hasXMargin) {
			xMin = -Infinity;
		} else if (paneBounds.min.x > 0) {
			xMin = splitPos.x;
		}

		let yMin = 0;
		if (paneBounds.min.y < 0) {
			yMin = -Infinity;
		} else if (paneBounds.min.y > 0) {
			yMin = splitPos.y;
		}

		const minTopLeft = new cool.Point(xMin, yMin);

		const paneSize = paneBounds.getSize();

		pinchCenter = pinchCenter.subtract(this._offset);

		let centerOffset = {
			x: pinchCenter.x - pinchStartCenter.x,
			y: pinchCenter.y - pinchStartCenter.y,
		};

		// Portion of the pane away that our pinchStart (which should be where we zoom round) is
		const panePortion = {
			x: (pinchStartCenter.x - this._offset.x - paneBounds.min.x) / paneSize.x,
			y: (pinchStartCenter.y - this._offset.y - paneBounds.min.y) / paneSize.y,
		};

		let docTopLeft = new cool.Point(
			pinchStartCenter.x + (centerOffset.x - paneSize.x * panePortion.x) / scale,
			pinchStartCenter.y + (centerOffset.y - paneSize.y * panePortion.y) / scale
		);

		// Top left in document coordinates.
		const clampedDocTopLeft = new cool.Point(
			Math.max(minTopLeft.x, docTopLeft.x),
			Math.max(minTopLeft.y, docTopLeft.y)
		);

		const offset = clampedDocTopLeft.subtract(docTopLeft);

		if (freezePane.freezeX) {
			docTopLeft.x = paneBounds.min.x;
		} else {
			this._offset.x = Math.round(Math.max(this._offset.x, offset.x));
			docTopLeft.x += this._offset.x;
		}

		if (freezePane.freezeY) {
			docTopLeft.y = paneBounds.min.y;
		} else {
			this._offset.y = Math.round(Math.max(this._offset.y, offset.y));
			docTopLeft.y += this._offset.y;
		}

		if (!findFreePaneCenter) {
			return { offset: this._offset, topLeft: docTopLeft };
		}

		const newPaneCenter = new cool.Point(
			(docTopLeft.x - splitPos.x + (paneSize.x + splitPos.x) * 0.5 / scale),
			(docTopLeft.y - splitPos.y + (paneSize.y + splitPos.y) * 0.5 / scale));

		return {
			offset: this._offset,
			topLeft: docTopLeft.add(this._offset),
			center: app.activeDocument.rescale(newPaneCenter, this._map.getZoom(), app.activeDocument.getScaleZoom(scale)),
		};
	},

	// The current zoom-frame scale (frame twips->px relative to the zoom
	// start). Owned by ZoomControl, which publishes the effective and base
	// twips->px into the tiles section.
	zoomFrameScale: function () {
		var props = this._tilesSection && this._tilesSection.sectionProperties;
		if (props && props.effectiveTwipsToPixels && props.zoomBaseTwipsToPixels)
			return props.effectiveTwipsToPixels / props.zoomBaseTwipsToPixels;
		return undefined;
	},

	getTileSectionPos : function () {
		return new cool.Point(this._tilesSection.myTopLeft[0], this._tilesSection.myTopLeft[1]);
	}
});

window.L.CanvasTileLayer = window.L.Layer.extend({

	options: {
		tileSize: window.tileSize,
		opacity: 1,

		updateWhenIdle: (window.mode.phoneView() || window.mode.tabletView()),

		attribution: null,
		zIndex: null,
		bounds: null,

		previewInvalidationTimeout: 1000,
	},

	_pngCache: [],

	initialize: function (options) {

		window.L.Layer.prototype.initialize.call(this);

		options = window.L.setOptions(this, options);

		// text, presentation, spreadsheet, etc
		this._docType = options.docType;
		this._partHasComments = options.partHasComments;
		this._documentWidthTwips = options.documentWidthTwips;
		this._documentInfo = '';
		if (!this.isWriter())
			app.setCursorVisibility(false); // Don't change the default for Writer.
		// Last cursor position for invalidation
		this.lastCursorPos = null;
		// Are we zooming currently ? - if so, no cursor.
		this._isZooming = false;
		// True while the saved messages are pushed back through the message
		// handlers, after a zoom or a sheet geometry change.
		this._isReplayingMessages = false;

		app.calc.cellCursor.visible = false;
		this._prevCellCursorAddress = null;
		this._mousePressedDuringCellEdit = false;
		// True when the latest key or mouse press of the user is a key pressed in the document
		// that moves the end of the cell selection.
		this.lastPressExtendsSelection = false;
		this._scrollFreePaneToTopOnA1 = false;
		this._shapeGridOffset = new cool.SimplePoint(0, 0);

		// Position and size of the selection start (as if there would be a cursor caret there).

		this._lastValidPart = -1;
		this._lastViewportHeight = 0;
		this._lastViewportWidth = 0;
		this._viewportWidthChangedAt = 0;
		// Cursor marker
		this._cursorMarker = null;

		this._msgQueue = [];
		this._toolbarCommandValues = {};
		// The toolbar commands whose values were asked for and have not arrived yet.
		this._pendingToolbarCommandValues = new Set();
		this._previewInvalidations = [];

		this._editorId = -1;
		app.setFollowingUser(options.viewId);

		this._selectedTextContent = '';

		this._canonicalIdInitialized = false;

		// The type of the document is known from here on, and the vector switch starts out
		// at the default for it.
		if (app.map && app.map._debug)
			app.map._debug.startVectorFor(this._docType);
		RenderManager.initialize(this._docType);
	},

	_initContainer: function () {
		if (this._canvasContainer) {
			window.app.console.error('called _initContainer() when this._canvasContainer is present!');
		}

		if (this._container) { return; }

		this._container = window.L.DomUtil.create('div', 'leaflet-layer');
		this._updateZIndex();

		this.getPane().appendChild(this._container);

		var mapContainer = document.getElementById('document-container');
		var canvasContainerClass = 'leaflet-canvas-container';
		this._canvasContainer = window.L.DomUtil.create('div', canvasContainerClass, mapContainer);
		this._canvasContainer.id = 'canvas-container';
		this._setup();
	},

	_setup: function () {

		if (!this._canvasContainer) {
			window.app.console.error('canvas container not found. _initContainer failed ?');
		}

		this._canvas = window.L.DomUtil.createWithId('canvas', 'document-canvas', this._canvasContainer);
		this._canvas.style.visibility = 'hidden';
		this._canvas.role = 'img';
		this._canvas.ariaLabel = _('Online Editor');

		app.sectionContainer = new CanvasSectionContainer(this._canvas, this.isCalc() /* disableDrawing? */);
		app.activeDocument = new DocumentBase();

		this._container.style.position = 'absolute';
		this._cursorDataDiv = window.L.DomUtil.create('div', 'cell-cursor-data', this._canvasContainer);
		this._selectionsDataDiv = window.L.DomUtil.create('div', 'selections-data', this._canvasContainer);
		this._splittersDataDiv = window.L.DomUtil.create('div', 'splitters-data', this._canvasContainer);
		this._cursorOverlayDiv = window.L.DomUtil.create('div', 'cursor-overlay', this._canvasContainer);
		if (window.L.Browser.cypressTest) {
			this._emptyDeltaDiv = window.L.DomUtil.create('div', 'empty-deltas', this._canvasContainer);
			this._emptyDeltaDiv.innerText = 0;
		}
		this._splittersStyleData = new CStyleData(this._splittersDataDiv);

		this._painter = new window.L.TileSectionManager(this);

		app.sectionContainer.addSection(new cool.TilesSection());
		this._painter._tilesSection = app.sectionContainer.getSectionWithName('tiles');
		app.sectionContainer.setDocumentAnchorSection(app.CSections.Tiles.name);

		if (this._docType === 'text')
			app.sectionContainer.addSection(new CompareChangesLabelSection());

		app.sectionContainer.getSectionWithName('tiles').onResize();

		// The sections that draw from vector primitives and answer for the mouse are added for
		// the manager in use. The layout made with the document is the one that manager draws in.
		RenderManager.matchVectorSections();

		this._canvasOverlay = new CanvasOverlay(this._map, app.sectionContainer.getContext());
		app.sectionContainer.addSection(this._canvasOverlay);

		app.sectionContainer.addSection(new cool.ScrollSection(() => this.isCalcRTL()));

		this._map.on('zoomend', this._painter.update, this._painter);
		this._map.on('splitposchanged', function () {
			RenderManager.update();
			RenderManager.resetPreFetching(true);
		}, this);
		this._map.on('sheetgeometrychanged', this._painter.update, this._painter);

		this._map.on('viewrowcolumnheaders', this._painter.update, this._painter);
		this._map.on('messagesdone', RenderManager.sendProcessedResponse, RenderManager);

		if (this._docType === 'spreadsheet') {
			const calcGridSection = new app.definitions.calcGridSection();
			calcGridSection.sectionProperties.tsManager = this._painter;
			this._painter._calcGridSection = calcGridSection;
			app.sectionContainer.addSection(calcGridSection);
		}

		// Add it regardless of the file type.
		if (!window.mode.isInteractivePreview()) {
			app.sectionContainer.addSection(new app.definitions.CommentSection());
		}

		document.addEventListener('blur', this._onDocumentBlur.bind(this));
		document.addEventListener('focus', this._onDocumentFocus.bind(this));

		this._syncTileContainerSize();
	},

	// Returns true if the document type is Writer.
	isWriter: function() {
		return this._docType === 'text';
	},

	/**
	 * Notify the engine of the options of this view. A new view in the engine
	 * starts without them.
	 */
	reportViewOptions() {},

	// Returns true if the document type is Calc.
	isCalc: function() {
		return this._docType === 'spreadsheet';
	},

	// Returns true if the document type is Impress.
	isImpress: function() {
		return this._docType === 'presentation';
	},

	// Returns true if the document type is Draw.
	isDraw: function() {
		return this._docType === 'drawing';
	},

	getContainer: function () {
		return this._container;
	},

	_updateZIndex: function () {
		if (this._container && this.options.zIndex !== undefined && this.options.zIndex !== null) {
			this._container.style.zIndex = this.options.zIndex;
		}
	},

	_onDocumentBlur: function() {
		// Reclaim the graphics memory of non-visible tiles when the document loses focus
		// (which happens when the browser is minimised, switched away from or when switching
		// tabs).
		// We do this as systems with poor video memory management can show bad side-effects
		// in other applications while we hold onto lots of video memory.
		this.onDocumentBlurTimeout = setTimeout(() => {
			this.onDocumentBlurTimeout = null;
			RenderManager.clearPreFetch();
			RenderManager.pruneTiles();
			RenderManager.reclaimGraphicsMemory();
		}, 500);
	},

	_onDocumentFocus: function() {
		if (this.onDocumentBlurTimeout) {
			clearTimeout(this.onDocumentBlurTimeout);
			this.onDocumentBlurTimeout = null;
			return;
		}

		RenderManager.resetPreFetching();

		// We may want to consider touching tiles in an area surrounding the visible area
		// for enhanced interactivity on the first scroll after refocusing.
		// Anecdotally, I don't notice any negative impact right now though.
	},

	_reset: function (hard) {
		var tileZoom = Math.round(this._map.getZoom()),
		    tileZoomChanged = this._tileZoom !== tileZoom;

		if (hard || tileZoomChanged) {
			this._resetClientVisArea();

			this._tileZoom = tileZoom;
			if (tileZoomChanged) {
				this._updateTileTwips();
				this._updateScrollLimits();
			}

			if (app.tile.size.x === 0 || app.tile.size.y === 0) {
				let tileWidthTwips = this.options.tileWidthTwips;
				app.twipsToPixels =  RenderManager.tileSize / tileWidthTwips;
				app.pixelsToTwips = 1 / app.twipsToPixels;
				app.tile.size.pX = app.tile.size.pY = RenderManager.tileSize;
			}

			if (!window.L.Browser.mobileWebkit)
				RenderManager.update(tileZoom);

			if (tileZoomChanged)
				RenderManager.pruneTiles();

			if (this._docType === 'spreadsheet')
				this._syncTileContainerSize();
		}
	},

	// These variables indicates the clientvisiblearea sent to the server and stored by the server
	// We need to reset them when we are reconnecting to the server or reloading a document
	// because the server needs new data even if the client is unmodified.
	_resetClientVisArea: function ()  {
		this._clientZoom = '';
		app.activeDocument.activeLayout.resetClientVisibleArea();
	},

	_resetCanonicalIdStatus: function() {
		this._canonicalIdInitialized = false;
	},

	_resetViewId: function () {
		this._viewId = undefined;
	},

	_resetDocumentInfo: function () {
		this._documentInfo = "";
	},

	_getViewId: function () {
		return this._viewId;
	},

	_updateTileTwips: function () {
		// smaller zoom = zoom in
		const factor = Math.pow(1.2, (this._map.options.zoom - this._tileZoom));
		const tileWidthTwips = Math.round(this.options.tileWidthTwips * factor);

		app.twipsToPixels = RenderManager.tileSize / tileWidthTwips;
		app.pixelsToTwips = 1 / app.twipsToPixels;
		app.tile.size.pX = app.tile.size.pY = RenderManager.tileSize;

		if (this._docType === 'spreadsheet')
			this._syncTileContainerSize();
	},

	_requestNewTiles: function () {
		this.handleInvalidateTilesMsg('invalidatetiles: EMPTY');
		RenderManager.update();
	},

	_sendClientZoom: function (forceUpdate) {
		if (!this._map._docLoaded)
			return;

		var newClientZoom = 'tilepixelwidth=' + RenderManager.tileSize + ' ' +
		    'tilepixelheight=' + RenderManager.tileSize + ' ' +
		    'tiletwipwidth=' + app.tile.size.x + ' ' +
		    'tiletwipheight=' + app.tile.size.y + ' ' +
		    'dpiscale=' + window.devicePixelRatio + ' ' +
		    'zoompercent=' + app.activeDocument.getZoomPercent()

		if (this._clientZoom !== newClientZoom || forceUpdate || this.isImpress()) {
			// the zoom level has changed
			app.socket.sendMessage('clientzoom ' + newClientZoom);

			if (!this._map._fatal && app.idleHandler._active && app.socket.connected())
				this._clientZoom = newClientZoom;
		}
	},

	_twipsRectangleToPixelBounds: function (strRectangle) {
		// TODO use this more
		// strRectangle = x, y, width, height
		var strTwips = strRectangle.match(/\d+/g);
		if (!strTwips) {
			return null;
		}
		var topLeftTwips = new cool.Point(parseInt(strTwips[0]), parseInt(strTwips[1]));
		var offset = new cool.Point(parseInt(strTwips[2]), parseInt(strTwips[3]));
		var bottomRightTwips = topLeftTwips.add(offset);
		return new cool.Bounds(
			this._twipsToPixels(topLeftTwips),
			this._twipsToPixels(bottomRightTwips));
	},

	_twipsRectanglesToPixelBounds: function (strRectangles) {
		// used when we have more rectangles
		strRectangles = strRectangles.split(';');
		var boundsList = [];
		for (var i = 0; i < strRectangles.length; i++) {
			var bounds = this._twipsRectangleToPixelBounds(strRectangles[i]);
			if (bounds) {
				boundsList.push(bounds);
			}
		}
		return boundsList;
	},

	getMaxDocSize: function () {
		return undefined;
	},

	getSnapDocPosX: function (docPosPixX) {
		return docPosPixX;
	},

	getSnapDocPosY: function (docPosPixY) {
		return docPosPixY;
	},

	getSplitPanesContext: function () {
		return undefined;
	},

	_createNewMouseEvent: function (type, inputEvent) {
		var event = inputEvent;
		if (inputEvent.type == 'touchstart' || inputEvent.type == 'touchmove') {
			event = inputEvent.touches[0];
		}
		else if (inputEvent.type == 'touchend') {
			event = inputEvent.changedTouches[0];
		}
		var newEvent = document.createEvent('MouseEvents');
		newEvent.initMouseEvent(
			type, true, true, window, 1,
			event.screenX, event.screenY,
			event.clientX, event.clientY,
			false, false, false, false, 0, null
		);
		return newEvent;
	},

	_getToolbarCommandsValues: function() {
		for (const command of this._map.unoToolbarCommands) {
			// The answer to the request in flight brings the current values.
			if (this._pendingToolbarCommandValues.has(command))
				continue;
			this._pendingToolbarCommandValues.add(command);
			app.socket.sendMessage('commandvalues command=' + command);
		}
	},

	_forgetToolbarCommandsRequests: function() {
		this._pendingToolbarCommandValues.clear();
	},

	/**
	 * Parse a string formatted "col1, row1, col2, row2" into cool.Bounds.
	 */
	_parseCellRange: function(cellRange) {
		var strTwips = cellRange.match(/\d+/g);
		var startCellAddress = [parseInt(strTwips[0]), parseInt(strTwips[1])];
		var endCellAddress = [parseInt(strTwips[2]), parseInt(strTwips[3])];
		return new cool.Bounds(startCellAddress, endCellAddress);
	},

	_cellRangeToTwipRect: function(cellRange) {
		var startCell = cellRange.getTopLeft();
		var startCellRectPixel = this.sheetGeometry.getCellRect(startCell.x, startCell.y);
		var topLeftTwips = this._corePixelsToTwips(startCellRectPixel.min);
		var endCell = cellRange.getBottomRight();
		var endCellRectPixel = this.sheetGeometry.getCellRect(endCell.x, endCell.y);
		var bottomRightTwips = this._corePixelsToTwips(endCellRectPixel.max);
		return new cool.Bounds(topLeftTwips, bottomRightTwips);
	},

	// Rebuilds app.colorPalettes from a colorpalettes message: Standard first, then the
	// palettes installed in core, then the palettes of the document, the order desktop uses.
	// A palette that the message leaves out keeps the colors of the earlier message.
	_updateColorPalettes: function (json) {
		const old = app.colorPalettes;
		const result = {};
		// A palette without colors is not listed, for example Document colors in Impress.
		const add = function (key, name, colors) {
			if (colors && colors.length)
				result[key] = { name: name, colors: colors };
		};

		const files = json.Palettes;
		const standard = files && files.find(function (palette) {
			return palette.id === 'standard';
		});
		add('StandardColors', _('Standard'),
			standard ? standard.colors : old.StandardColors && old.StandardColors.colors);

		// The keys of the installed palettes have a prefix, so they cannot clash with the
		// keys above and below, and a file name of digits keeps its place in the list.
		if (files) {
			for (const palette of files) {
				if (palette.id !== 'standard')
					add('palette-' + palette.id, palette.name, palette.colors);
			}
		} else {
			for (const key in old) {
				if (key.startsWith('palette-'))
					result[key] = old[key];
			}
		}

		const documentPalettes = {
			ThemeColors: _('Theme colors'),
			DocumentColors: _('Document colors'),
		};
		for (const key in documentPalettes) {
			const colors = json[key] !== undefined ? json[key] : old[key] && old[key].colors;
			add(key, documentPalettes[key], colors);
		}

		for (const key in json) {
			if (key !== 'Palettes' && key !== 'ColorNames' && !documentPalettes[key])
				window.app.console.warn('Unknown palette: "' + key + '"');
		}

		app.colorPalettes = result;
	},

	_onMessage: function (textMsg, img) {
		this._saveMessageForReplay(textMsg);
		// 'tile:' is the most common message type; keep this the first.
		if (textMsg.startsWith('tile:') || textMsg.startsWith('delta:')) {
			RenderManager.onTileMsg(textMsg, img);
		}
		else if (textMsg.startsWith('tilegone:')) {
			RenderManager.onTileGoneMsg(textMsg);
		}
		else if (textMsg.startsWith('commandvalues:')) {
			this._onCommandValuesMsg(textMsg);
		}
		else if (textMsg.startsWith('cursorvisible:')) {
			this._onCursorVisibleMsg(textMsg);
		}
		else if (textMsg.startsWith('downloadas:')) {
			this._onDownloadAsMsg(textMsg);
		}
		else if (textMsg.startsWith('exportfile:')) {
			this._onExportFileMsg(textMsg);
		}
		else if (textMsg.startsWith('error:')) {
			this._onErrorMsg(textMsg);
		}
		else if (textMsg.startsWith('getchildid:')) {
			this._onGetChildIdMsg(textMsg);
		}
		else if (textMsg.startsWith('clipboardhascontents:')) {
			this._map._clip.receiveClipboardHasContents(textMsg === 'clipboardhascontents: true');
		}
		else if (textMsg.startsWith('linkpicker:')) {
			this._map.fire('linkpicker', JSON.parse(textMsg.substring('linkpicker:'.length + 1)));
		}
		else if (textMsg.startsWith('filepicker:')) {
			this._map.fire('filepicker', JSON.parse(textMsg.substring('filepicker:'.length + 1)));
		}
		else if (textMsg.startsWith('shapeselectioncontent:')) {
			GraphicSelection.onShapeSelectionContent(textMsg);
		}
		else if (textMsg.startsWith('graphicselection:')) {
			this._map.fire('resettopbottompagespacing');
			GraphicSelection.onMessage(textMsg);
			if (this._animatedGifManager)
				this._animatedGifManager.onGraphicSelectionMessage();
		}
		else if (textMsg.startsWith('shapedragpreview:')) {
			GraphicSelection.onShapeDragPreview(textMsg);
		}
		else if (textMsg.startsWith('cellcursor:')) {
			this._onCellCursorMsg(textMsg);
		}
		else if (textMsg.startsWith('celladdress:')) {
			this._onCellAddressMsg(textMsg);
		}
		else if (textMsg.startsWith('cellformula:')) {
			this._onCellFormulaMsg(textMsg);
		}
		else if (textMsg.startsWith('referencemarks:')) {
			this._onReferencesMsg(textMsg);
		}
		else if (textMsg.startsWith('referenceclear:')) {
			this._clearReferences();
		}
		else if (textMsg.startsWith('invalidatecursor:')) {
			this._onInvalidateCursorMsg(textMsg);
		}
		else if (textMsg.startsWith('invalidatetiles:')) {
			console.error("Message should be filterd during slurp");
		}
		else if (textMsg.startsWith('mousepointer:')) {
			this._onMousePointerMsg(textMsg);
		}
		else if (textMsg.startsWith('searchnotfound:')) {
			this._onSearchNotFoundMsg(textMsg);
		}
		else if (textMsg.startsWith('searchresultselection:')) {
			this._onSearchResultSelection(textMsg);
		}
		else if (textMsg.startsWith('setpart:')) {
			this._onSetPartMsg(textMsg);
		}
		else if (textMsg.startsWith('statechanged:')) {
			this._onStateChangedMsg(textMsg);
		}
		else if (textMsg.startsWith('viewposition:')) {
			if (this._viewState)
				this._viewState.onViewPositionMsg(textMsg);
		}
		else if (textMsg.startsWith('status:') || textMsg.startsWith('statusupdate:')) {
			const oldModes = app.activeDocument.activeModes.join();
			const oldPart = this.getSelectedPart();
			this._onStatusMsg(textMsg);

			// Update tiles when the mode or part changed.
			if (oldModes !== app.activeDocument.activeModes.join() || oldPart !== this.getSelectedPart())
				RenderManager.update();
			OtherViewGraphicSelectionSection.updateVisibilities();
			TextCursorSection.updateVisibilities();
		}
		else if (textMsg.startsWith('partstatus:')) {
			this._onStatusMsg(textMsg);
		}
		else if (textMsg.startsWith('vectorpartids:')) {
			// A text document is the one that names its pages by such a list.
			if (this._onVectorPartIdsMsg)
				this._onVectorPartIdsMsg(textMsg);
		}
		else if (textMsg.startsWith('textselection:') ||
		         textMsg.startsWith('textselectionstart:') ||
		         textMsg.startsWith('textselectionend:')) {
			// While the caret moved here is ahead of the server, the server's selection
			// waits for the caret update that catches up.
			if (!LocalCaret.hold(textMsg))
				this._onSelectionMessage(textMsg);
		}
		else if (textMsg.startsWith('textselectioncontent:')) {
			let textMsgContent = textMsg.substr(22);

			if (this._map._clip && this._map._clip.isActionCopy()) {
				// This is the Action_Copy PostMessage API, create the response and
				// don't touch the clipboard.
				this._map._clip.setActionCopy(false);
				const message = {
					msgId: 'Action_Copy_Resp',
					args: {
						content: textMsgContent
					}
				};
				this._map.fire('postMessage', message);
				return;
			}

			let textMsgHtml = '';
			let textMsgPlainText = '';
			if (textMsgContent.startsWith('{')) {
				// Multiple formats: JSON.
				let textMsgJson = JSON.parse(textMsgContent);
				textMsgHtml = textMsgJson['text/html'];
				textMsgPlainText = textMsgJson['text/plain;charset=utf-8'];
			} else {
				// Single format: as-is.
				textMsgHtml = textMsgContent;
			}

			if (this._map._clip) {
				this._map._clip.setTextSelectionHTML(textMsgHtml, textMsgPlainText);
			} else
				// hack for ios and android to get selected text into hyperlink insertion dialog
				this._selectedTextContent = textMsgHtml;

			// Fire map event for external listeners
			if (this._map) {
				this._map.fire('textselectioncontent', {
					msg: textMsg,
					html: textMsgHtml,
					plainText: textMsgPlainText
				});
			}
	}
		else if (textMsg.startsWith('clipboardchanged')) {
			var jMessage = JSON.parse(textMsg.substr(17));

			if (jMessage.mimeType === 'text/plain') {
				this._map._clip.setTextSelectionHTML(jMessage.content);

				// If _navigatorClipboardWrite is available, use it.
				if (window.L.Browser.clipboardApiAvailable || window.ThisIsTheiOSApp)
					this._map.fire('clipboardchanged', { commandName: '.uno:CopyHyperlinkLocation' });
				else // Or use previous method.
					this._map._clip._execCopyCutPaste('copy');
			}
		}
		else if (textMsg.startsWith('cellselectionarea:')) {
			// a spreadsheet active in place in another document shows its selection as text does,
			// the cells of a table on a slide or a page come here
			if (this.isCalc() || !GraphicSelection.inPlaceCalc)
				this._onCellSelectionAreaMsg(textMsg);
		}
		else if (textMsg.startsWith('cellautofillarea:')) {
			if (this.isCalc())
				this._onCellAutoFillAreaMsg(textMsg);
		}
		else if (textMsg.startsWith('complexselection:')) {
			if (this._map._clip)
				this._map._clip.onComplexSelection(textMsg.substr('complexselection:'.length));
			if (this._map)
				this._map.fire('complexselection', { msg: textMsg });
		}
		else if (textMsg.startsWith('windowpaint:')) {
			this._onDialogPaintMsg(textMsg, img);
		}
		else if (textMsg.startsWith('window:')) {
			this._onDialogMsg(textMsg);
		}
		else if (textMsg.startsWith('unocommandresult:')) {
			this._onUnoCommandResultMsg(textMsg);
		}
		else if (textMsg.startsWith('aichatresult:')) {
			try {
				var json = JSON.parse(textMsg.substring('aichatresult:'.length));
				this._map.fire('aichatresult', json);
			} catch (e) {
				window.app.console.error('Failed to parse aichatresult: ' + e);
			}
		}
		else if (textMsg.startsWith('aichatprogress:')) {
			try {
				var json = JSON.parse(textMsg.substring('aichatprogress:'.length));
				this._map.fire('aichatprogress', json);
			} catch (e) {
				window.app.console.error('Failed to parse aichatprogress: ' + e);
			}
		}
		else if (textMsg.startsWith('aichatapproval:')) {
			try {
				var json = JSON.parse(textMsg.substring('aichatapproval:'.length));
				this._map.fire('aichatapproval', json);
			} catch (e) {
				window.app.console.error('Failed to parse aichatapproval: ' + e);
			}
		}
		else if (textMsg.startsWith('aichatchoices:')) {
			try {
				var json = JSON.parse(textMsg.substring('aichatchoices:'.length));
				this._map.fire('aichatchoices', json);
			} catch (e) {
				window.app.console.error('Failed to parse aichatchoices: ' + e);
			}
		}
		else if (textMsg.startsWith('aichatoutline:')) {
			try {
				const json = JSON.parse(textMsg.substring('aichatoutline:'.length));
				this._map.fire('aichatoutline', json);
			} catch (e) {
				window.app.console.error('Failed to parse aichatoutline: ' + e);
			}
		}
		else if (textMsg.startsWith('hrulerupdate:')) {
			this._onRulerUpdate(textMsg);
		}
		else if (textMsg.startsWith('vrulerupdate:')) {
			this._onRulerUpdate(textMsg);
		}
		else if (textMsg.startsWith('contextmenu:')) {
			this._onContextMenuMsg(textMsg);
		}
		else if (textMsg.startsWith('invalidateviewcursor:')) {
			this._onInvalidateViewCursorMsg(textMsg);
		}
		else if (textMsg.startsWith('viewcursorvisible:')) {
			this._onViewCursorVisibleMsg(textMsg);
		}
		else if (textMsg.startsWith('cellviewcursor:')) {
			this._onCellViewCursorMsg(textMsg);
		}
		else if (textMsg.startsWith('viewlock')) {
			this._onViewLockInfoMsg(textMsg);
		}
		else if (textMsg.startsWith('viewinfo:')) {
			this._onViewInfoMsg(textMsg);
		}
		else if (textMsg.startsWith('viewpart:')) {
			this._onViewPartMsg(textMsg);
		}
		else if (textMsg.startsWith('textviewselection:')) {
			this._onTextViewSelectionMsg(textMsg);
		}
		else if (textMsg.startsWith('graphicviewselection:')) {
			this._onGraphicViewSelectionMsg(textMsg);
		}
		else if (textMsg.startsWith('tableselected:')) {
			app.activeDocument.tableMiddleware.onTableSelectedMsg(textMsg);
		}
		else if (textMsg.startsWith('editor:')) {
			this._updateEditor(textMsg);
		}
		else if (textMsg.startsWith('validitylistbutton:')) {
			this._onValidityListButtonMsg(textMsg);
		}
		else if (textMsg.startsWith('validityinputhelp:')) {
			this._onValidityInputHelpMsg(textMsg);
		}
		else if (textMsg.startsWith('signaturestatus:')) {
			var signstatus = textMsg.substring('signaturestatus:'.length + 1);
			this._map.onChangeSignStatus(signstatus);
		}
		else if (textMsg.startsWith('removesession')) {
			var viewId = parseInt(textMsg.substring('removesession'.length + 1));
			if (this._map._docLayer._viewId === viewId)
				app.dispatcher.dispatch('closeapp');
		}
		else if (textMsg.startsWith('calcfunctionlist:')) {
			this._onCalcFunctionListMsg(textMsg.substring('calcfunctionlist:'.length + 1));
		}
		else if (textMsg.startsWith('tooltip:')) {
			var tooltipInfo = JSON.parse(textMsg.substring('tooltip:'.length + 1));
			if (tooltipInfo.type === 'formulausage') {
				this._onCalcFunctionUsageMsg(tooltipInfo.text);
			}
			else if (tooltipInfo.type === 'generaltooltip') {
				var tooltipInfo = JSON.parse(textMsg.substring(textMsg.indexOf('{')));
				this._map.uiManager.showDocumentTooltip(tooltipInfo);
			}
			else if (tooltipInfo.type === 'autofillpreviewtooltip') {

				var strTwips = textMsg.match(/\d+/g);
				if (strTwips != null && this._map.isEditMode())
					this._map.fire('openautofillpreviewpopup', { data: tooltipInfo });
			}
			else {
				console.error('unknown tooltip type');
			}
		}
		else if (textMsg.startsWith('tabstoplistupdate:')) {
			this._onTabStopListUpdate(textMsg);
		}
		else if (textMsg.startsWith('context:')) {
			var message = textMsg.substring('context:'.length + 1);
			message = message.split(' ');
			if (message.length > 1) {
				var old = this._map.context || {};
				// The context of the selection itself comes first, followed by
				// the contexts of the structures that enclose the selection.
				var newContext = {appId: message[0], context: message[1], contexts: message.slice(1)};
				var oldContexts = old.contexts || (old.context ? [old.context] : []);
				if (old.appId !== newContext.appId || oldContexts.join(' ') !== newContext.contexts.join(' ')) {
					this._map.context = newContext;
					app.events.fire('contextchange', {
						appId: newContext.appId, context: newContext.context, contexts: newContext.contexts,
						oldAppId: old.appId, oldContext: old.context, oldContexts: oldContexts
					});
				}
			}
		}
		else if (textMsg.startsWith('formfieldbutton:')) {
			this._onFormFieldButtonMsg(textMsg);
		}
		else if (textMsg.startsWith('canonicalidchange:')) {
			var payload = textMsg.substring('canonicalidchange:'.length + 1);
			var viewRenderedState = payload.split('=')[3].split(' ')[0];
			if (this._debug.overlayOn) {
				var viewId = payload.split('=')[1].split(' ')[0];
				var canonicalId = payload.split('=')[2].split(' ')[0];
				this._debug.setOverlayMessage('canonicalViewId',
					'Canonical id changed to: ' + canonicalId + ' for view id: ' + viewId + ' with view renderend state: ' + viewRenderedState
				);
			}
			if (!this._canonicalIdInitialized) {
				this._canonicalIdInitialized = true;
				RenderManager.update();
			} else {
				this._requestNewTiles();
				this._invalidateAllPreviews();
				RenderManager.redraw();
			}
		}
		else if (textMsg.startsWith('comment:')) {
			var obj = JSON.parse(textMsg.substring('comment:'.length + 1));
			let section = app.sectionContainer.getSectionWithName(app.CSections.CommentList.name);
			if (section) {
				section.onACKComment(obj);
			}
			this._map.fire('comment', obj);
		}
		else if (textMsg.startsWith('redlinetablemodified:')) {
			obj = JSON.parse(textMsg.substring('redlinetablemodified:'.length + 1));
			let section = app.sectionContainer.getSectionWithName(app.CSections.CommentList.name);
			if (section) {
				section.onACKComment(obj);
			}
		}
		else if (textMsg.startsWith('redlinerecordingforallviews:')) {
			this._onRedlineRecordingForAllViewsMsg(textMsg);
		}
		else if (textMsg.startsWith('openlinkeddocument:')) {
			this._onOpenLinkedDocumentMsg(textMsg);
		}
		else if (textMsg.startsWith('linkedfiles:')) {
			this._onLinkedFilesMsg(textMsg);
		}
		else if (textMsg.startsWith('linkedfilesrefresh:')) {
			this._onLinkedFilesRefreshMsg(textMsg);
		}
		else if (textMsg.startsWith('redlinetablechanged:')) {
			obj = JSON.parse(textMsg.substring('redlinetablechanged:'.length + 1));
			let section = app.sectionContainer.getSectionWithName(app.CSections.CommentList.name);
			if (section) {
				section.onACKComment(obj);
			}
		}
		else if (textMsg.startsWith('applicationbackgroundcolor:')) {
			app.sectionContainer.setClearColor('#' + textMsg.substring('applicationbackgroundcolor:'.length + 1).trim());
			app.sectionContainer.requestReDraw();
			if (window.mode.isCODesktop())
				RenderManager.markThumbnailStale();
		}
		else if (textMsg.startsWith('documentbackgroundcolor:')) {
			app.sectionContainer.setDocumentBackgroundColor('#' + textMsg.substring('documentbackgroundcolor:'.length + 1).trim());
			RenderManager.refreshTheme();
		}
		else if (textMsg.startsWith('contentcontrol:')) {
			textMsg = textMsg.substring('contentcontrol:'.length + 1);
			var contentControl = JSON.parse(textMsg);
			// a zoom replays the last message, and the list opens on a key only
			if (contentControl.action !== 'popup' || !this._isReplayingMessages) {
				if (!app.sectionContainer.doesSectionExist(app.CSections.ContentControl.name)) {
					app.sectionContainer.addSection(new cool.ContentControlSection());
				}
				var section = app.sectionContainer.getSectionWithName(app.CSections.ContentControl.name);
				section.drawContentControl(contentControl);
			}
		}
		else if (textMsg.startsWith('versionbar:')) {
			obj = JSON.parse(textMsg.substring('versionbar:'.length + 1));
			this._map.fire('versionbar', obj);
		}
		else if (textMsg.startsWith('lockaccessibilityon')) {
			// a11y forced on by DocumentBroker, from interface settings overrides.
			this._map.lockAccessibilityOn();
		}
		else if (textMsg.startsWith('a11y')) {
			if (!window.prefs.getBoolean('accessibilityState')) {
				window.app.console.warn(
					'dropping a11y event received with accessibility disabled: ' + textMsg);
				return;
			}

			if (textMsg.startsWith('a11yfocuschanged:')) {
				obj = JSON.parse(textMsg.substring('a11yfocuschanged:'.length + 1));
				var listPrefixLength = obj.listPrefixLength !== undefined ? parseInt(obj.listPrefixLength) : 0;
				if (typeof this._map._textInput.onAccessibilityFocusChanged === 'function') {
					this._map._textInput.onAccessibilityFocusChanged(
						obj.content,
						parseInt(obj.position),
						parseInt(obj.start),
						parseInt(obj.end),
						listPrefixLength,
						parseInt(obj.force) > 0,
						obj.before,
						obj.after,
						obj.beforeRects,
						obj.afterRects,
						obj.headingLevel,
						obj.beforeLevels,
						obj.afterLevels,
						cool.inlineElements(obj),
						obj.list,
						obj.table,
						obj.area,
						parseInt(obj.contextOnly) > 0,
						obj.paragraphId);
				}
			}
			else if (textMsg.startsWith('a11ycaretchanged:')) {
				obj = JSON.parse(textMsg.substring('a11yfocuschanged:'.length + 1));
				if (typeof this._map._textInput.onAccessibilityCaretChanged === 'function')
					this._map._textInput.onAccessibilityCaretChanged(parseInt(obj.position),
						obj.inputSequence);
			}
			else if (textMsg.startsWith('a11ytextselectionchanged:')) {
				obj = JSON.parse(textMsg.substring('a11ytextselectionchanged:'.length + 1));
				this._map._textInput.onAccessibilityTextSelectionChanged(parseInt(obj.start),
					parseInt(obj.end), obj.inputSequence);
			}
			else if (textMsg.startsWith('a11yfocusedcellchanged:')) {
				obj = JSON.parse(textMsg.substring('a11yfocusedcellchanged:'.length + 1));
				var outCount = obj.outCount !== undefined ? parseInt(obj.outCount) : 0;
				var inList = obj.inList !== undefined ? obj.inList : [];
				var row = parseInt(obj.row);
				var col = parseInt(obj.col);
				var rowSpan = obj.rowSpan !== undefined ? parseInt(obj.rowSpan) : 1;
				var colSpan = obj.colSpan !== undefined ? parseInt(obj.colSpan) : 1;
				this._map._textInput.onAccessibilityFocusedCellChanged(
						outCount, inList, row, col, rowSpan, colSpan, obj.paragraph);
			}
			else if (textMsg.startsWith('a11yeditinginselectionstate:')) {
				obj = JSON.parse(textMsg.substring('a11yeditinginselectionstate:'.length + 1));
				this._map._textInput.onAccessibilityEditingInSelectionState(
					parseInt(obj.cell) > 0, parseInt(obj.enabled) > 0, obj.selection, obj.paragraph);
			}
			else if (textMsg.startsWith('a11yselectionchanged:')) {
				obj = JSON.parse(textMsg.substring('a11yselectionchanged:'.length + 1));
				this._map._textInput.onAccessibilitySelectionChanged(
					parseInt(obj.cell) > 0, obj.action, obj.name, obj.text, obj.contentControl);
			}
			else if (textMsg.startsWith('a11yfocusedparagraph:')) {
				obj = JSON.parse(textMsg.substring('a11yfocusedparagraph:'.length + 1));
				this._map._textInput.setA11yFocusedParagraph(
					obj.content, parseInt(obj.position), parseInt(obj.start), parseInt(obj.end),
					obj.before, obj.after, obj.beforeRects, obj.afterRects, obj.headingLevel,
					obj.beforeLevels, obj.afterLevels, cool.inlineElements(obj), obj.list, obj.table,
					obj.area, obj.paragraphId);
			}
			else if (textMsg.startsWith('a11ycaretposition:')) {
				var pos = textMsg.substring('a11ycaretposition:'.length + 1);
				this._map._textInput.setA11yCaretPosition(parseInt(pos));
			}
		}
		else if (textMsg.startsWith('colorpalettes:')) {
			const json = JSON.parse(textMsg.substring('colorpalettes:'.length + 1));
			if (json.ColorNames)
				window.app.colorNames = json.ColorNames;
			this._updateColorPalettes(json);
		} else if (textMsg.startsWith('serveraudit:')) {
			var serverAudit = textMsg.substr(12).trim();
			if (serverAudit !== 'disabled') {
				// if isAdminUser property is not set by integration - enable audit dialog for all users
				if (app.isAdminUser !== false) {
					this._map.serverAuditDialog = JSDialog.serverAuditDialog(this._map);

					if (this._map.uiManager.notebookbar) {
						this._map.uiManager.notebookbar.showItem('server-audit');
						this._map.uiManager.notebookbar.showItem('help-serveraudit-break');
					}
				}

				var json = JSON.parse(serverAudit);
				app.setServerAuditFromCore(json.serverAudit);
			}
		} else if (textMsg.startsWith('adminuser:')) {
			var value = textMsg.substr(10).trim();
			if (value === 'true')
				app.isAdminUser = true;
			else if (value === 'false')
				app.isAdminUser = false;
			else
				app.isAdminUser = null;

			this._map.fire('adminuser');
		} else if (textMsg.startsWith('presentationinfo:')) {
			var content = JSON.parse(textMsg.substring('presentationinfo:'.length + 1));
			this._map.fire('presentationinfo', content);
		} else if (textMsg.startsWith('slidesections:')) {
			var sections = JSON.parse(textMsg.substring('slidesections:'.length + 1));
			app.impress.sections = sections;
			this._map.fire('updatesections', {sections: sections});
		} else if (textMsg.startsWith('slideshowfollow')) {
			const eventInfo = textMsg.substr('slideshowfollow '.length);
			const parameterStartIndex = eventInfo.indexOf('{');
			if (parameterStartIndex === -1) {
				this._map.fire(eventInfo);
			} else {
				const event = eventInfo.substring(0, parameterStartIndex).trim();
				const parameter = JSON.parse(eventInfo.substring(parameterStartIndex));
				this._map.fire(event, parameter);
			}
		} else if (textMsg.startsWith('changepagezoom:')) {
			const payload = textMsg.substring('changepagezoom:'.length).trim();
			const strZoomPercent = payload.match(/\d+/);
			const zoomPercent = strZoomPercent ? parseInt(strZoomPercent[0], 10) : NaN;
			if (zoomPercent) {
				const zoomIndex = app.activeDocument.getZoomIndex(zoomPercent);
				app.activeDocument.activeLayout.applyZoom(zoomIndex);
			}
		}
	},

	// The part identifier of the part at the given index: the string the
	// tiles of that part are keyed by. For a presentation or drawing document
	// it is the page's GUID; for other document types it is the index in
	// decimal form. Part identifiers carry no order, so nothing can be
	// computed from one. Go through the index for that.
	getPartFromIndex: function (index) {
		// An index no part can hold names nothing.
		if (!(index >= 0))
			return '';
		return String(index);
	},

	// The current index of the part with the given part identifier, or -1
	// when no part carries it.
	getIndexFromPart: function (part) {
		return parseInt(part);
	},

	getSelectedPart: function () {
		return this.getPartFromIndex(this._selectedPart);
	},

	// Asks the server to show the part with the given part identifier in this view.
	_requestPart: function (part) {
		app.socket.sendMessage('setclientpart part=' + part);
	},

	// allParts says that the message is about every part although it names one.
	_onInvalidateTilesMsg: function (textMsg, allParts) {
		const command = app.socket.parseServerCmd(textMsg);
		// A message that names no part, or the wildcard, is about every part.
		const everyPart = allParts === true || command.part === undefined || command.part === '-1';
		if (command.x === undefined || command.y === undefined || command.part === undefined) {
			var strTwips = textMsg.match(/\d+/g);
			command.x = parseInt(strTwips[0]);
			command.y = parseInt(strTwips[1]);
			command.width = parseInt(strTwips[2]);
			command.height = parseInt(strTwips[3]);
			command.part = this.getSelectedPart();
		} else if (command.part === '-1') {
			// The wildcard for every part: treat it as the shown one.
			command.part = this.getSelectedPart();
		}

		if (isNaN(command.mode))
			command.mode = app.activeDocument.activeModes[0];

		const invalidArea = new cool.SimpleRectangle(command.x, command.y, command.width, command.height);
		RenderManager.overlapInvalidatedRectangleWithView(command.part, command.mode, command.wireId, invalidArea, textMsg);

		// A whole-sheet invalidation can be a structural change that has no pushed delta, so ask
		// again for what is held of that sheet.
		const calcVectorManager = RenderManager.calcVectorManager();
		if (calcVectorManager && command.width === Number.MAX_SAFE_INTEGER)
			calcVectorManager.markPartStale(parseInt(command.part));

		if (this.isImpress() || this.isDraw()) {
			// The message names the part by its part identifier, the way
			// tiles are keyed. The preview bookkeeping and the part events
			// work with the index the part holds now. The identifier of a
			// gone page matches no index and updates nothing.
			const partIndex = this.getIndexFromPart(command.part);
			if (partIndex >= 0 && partIndex === this._selectedPart &&
				app.activeDocument.isModeActive(command.mode) &&
				partIndex !== this._lastValidPart) {
				this._map.fire('updatepart', {part: this._lastValidPart, docType: this._docType});
				this._lastValidPart = partIndex;
				this._map.fire('updatepart', {part: partIndex, docType: this._docType});
			}

			const preview = this._map._docPreviews && partIndex >= 0 ? this._map._docPreviews[partIndex] : null;
			if (preview) { preview.invalid = true; }

			// The part whose content changed is announced by its identifier, and a change of
			// every part with an empty one.
			if (this._map.listens('invalidatepart'))
				this._map.fire('invalidatepart', {part: everyPart ? '' : command.part});

			// A vector-rendered view has no tiles. A change inside a
			// rectangle is delivered to this view as a pushed delta, so
			// there is nothing to fetch for it. An invalidation without a
			// rectangle (width covers everything) has no pushed delta and
			// may be a structural change, so drop the cached part and
			// re-fetch it in full. Without a part, drop every part. The
			// part is named by its identifier here, which is a page guid,
			// so an empty one means no part, and the vector cache is keyed
			// by that same identifier.
			if (!command.part)
				RenderManager.clearAllParts();
			else if (command.width === Number.MAX_SAFE_INTEGER)
				RenderManager.clearCachedPart(command.part);

			const topLeftTwips = new cool.Point(command.x, command.y);
			const offset = new cool.Point(command.width, command.height);
			const bottomRightTwips = topLeftTwips.add(offset);
			this._previewInvalidations.push(new cool.Bounds(topLeftTwips, bottomRightTwips));
			// 1s after the last invalidation, update the preview
			clearTimeout(this._previewInvalidator);
			this._previewInvalidator = setTimeout(window.L.bind(this._invalidatePreviews, this), this.options.previewInvalidationTimeout);
		}
	},


	handleInvalidateTilesMsg: function(textMsg) {
		var payload = textMsg.substring('invalidatetiles:'.length + 1);
		if (!payload.startsWith('EMPTY')) {
			this._onInvalidateTilesMsg(textMsg);
		}
		else {
			var msg = 'invalidatetiles: ';

			// see invalidatetiles: in wsd/protocol.txt for structure
			var tmp = payload.substring('EMPTY'.length).replaceAll(',', ' , ');
			var tokens = tmp.split(/[ \n]+/);

			var wireIdToken = undefined;
			var commaargs = [];

			var commaarg = false;
			for (var i = 0; i < tokens.length; i++) {
				if (tokens[i] === ',') {
					commaarg = true;
					continue;
				}
				if (commaarg) {
					commaargs.push(tokens[i]);
					commaarg = false;
				}
				else if (tokens[i].startsWith('wid=')) {
					wireIdToken = tokens[i];
				}
				else if (tokens[i])
					console.error('unsupported invalidatetile token: ' + tokens[i]);
			}

			// A message for every part is passed on with the selected part in place of the
			// wildcard, and is still about every part.
			let allParts = false;
			if (this.isWriter()) {
				msg += 'part=0 ';
			} else {

				var part = commaargs.length > 0 ? commaargs[0].trim() : '';
				allParts = !part || part === '-1';
				var mode = parseInt(commaargs.length > 1 ? commaargs[1] : '');

				mode = (isNaN(mode) ? app.activeDocument.activeModes[0] : mode);
				msg += 'part=' + (!part || part === '-1' ? this.getSelectedPart() : part)
					+ ((mode && mode !== 0) ? (' mode=' + mode) : '')
					+ ' ';
			}
			msg += 'x=0 y=0 ';
			msg += 'width=' + Number.MAX_SAFE_INTEGER + ' ';
			msg += 'height=' + Number.MAX_SAFE_INTEGER;
			if (wireIdToken !== undefined)
				msg += ' ' + wireIdToken;
			this._onInvalidateTilesMsg(msg, allParts);
		}
	},

	// Process messages early that won't mess with the DOM
	filterSlurpedMessage: function(evt) {
		var textMsg = evt.textMsg;

		if (textMsg.startsWith('invalidatetiles:')) {
			app.socket._logSocket('INCOMING', textMsg);
			this.handleInvalidateTilesMsg(textMsg);
			return true; // filter
		}

		return false; // continue processing
	},

	_onTabStopListUpdate: function (textMsg) {
		textMsg = textMsg.substring('tabstoplistupdate:'.length + 1);
		var json = JSON.parse(textMsg);
		this._map.fire('tabstoplistupdate', json);
	},

	// Vector primitives can name the newest input they reflect before the JSON. Copy it into
	// the parsed values.
	_readInputSequence: function (textMsg, values) {
		const sequence = cool.InputSequence.readFrom(textMsg.substring(0, textMsg.indexOf('{')));
		if (sequence !== undefined)
			values.inputSequence = sequence;
	},

	// Hands an answer that carries vector primitives to the render manager. Returns true when the
	// values were such an answer.
	_onVectorValues: function (values) {
		switch (values.type) {
		case 'vectorprimitives':
			RenderManager.handleVectorPrimitivesResponse(values);
			return true;
		case 'vectorprimitivesdelta':
			RenderManager.handleVectorPrimitivesDelta(values);
			return true;
		}
		return false;
	},

	_onCommandValuesMsg: function (textMsg) {
		var jsonIdx = textMsg.indexOf('{');
		if (jsonIdx === -1) {
			return;
		}
		var obj = JSON.parse(textMsg.substring(jsonIdx));
		this._readInputSequence(textMsg, obj);
		if (obj.commandName === '.uno:DocumentRepair') {
			this._onDocumentRepair(obj);
		}
		else if (obj.commandName === '.uno:CellCursor') {
			const cell = this._parseCellCursor(obj.commandValues);
			this.setCellCursor(cell);
		}
		else if (obj.commandName === '.uno:Headings') {
			if (this._map._textInput.setA11yHeadings)
				this._map._textInput.setA11yHeadings(obj.commandValues);
		}
		else if (this._map.unoToolbarCommands.indexOf(obj.commandName) !== -1) {
			this._pendingToolbarCommandValues.delete(obj.commandName);
			this._toolbarCommandValues[obj.commandName] = obj.commandValues;
			this._map.fire('updatetoolbarcommandvalues', {
				commandName: obj.commandName,
				commandValues: obj.commandValues
			});
		}
		else {
			this._map.fire('commandvalues', {
				commandName: obj.commandName,
				commandValues: obj.commandValues
			});
		}
	},

	// The user chose Edit for a file that a master document links to. The apps
	// open it in a window of their own. In a browser the integration opens it, as
	// it knows the file by its path relative to the master document.
	_onOpenLinkedDocumentMsg: function (textMsg) {
		const obj = JSON.parse(textMsg.substring('openlinkeddocument:'.length + 1));
		if (window.ThisIsAnApp) {
			// The path relative to the master document finds the file where the
			// app reads it through a folder the user allowed.
			if (obj.url)
				window.postMobileMessage(
					'opendoc file=' +
						encodeURIComponent(obj.url) +
						(obj.id ? ' id=' + encodeURIComponent(obj.id) : ''),
				);
		} else if (obj.id) {
			this._map.fire('postMessage', {
				msgId: 'UI_OpenLinkedDocument',
				args: { RelativePath: obj.id, SectionName: obj.section },
			});
		}
	},

	// The user asked to read the files the document links to anew. The mobile
	// apps read them from copies, or from a cloud provider that keeps local
	// copies, and refresh those; the desktop apps read them where they are.
	_onLinkedFilesRefreshMsg: function (textMsg) {
		if (!window.ThisIsTheAndroidApp && !window.ThisIsTheiOSApp)
			return;
		const json = textMsg.substring('linkedfilesrefresh:'.length + 1);
		window.postMobileMessage('LINKEDFILESREFRESH ' + json);
	},

	// The files the document links to. In an app, files the app may not read
	// yet, as they are in a folder the user did not open, are offered to the
	// app, which asks the user for that folder. The Windows app reads the
	// files where they are and asks for no folder.
	_onLinkedFilesMsg: function (textMsg) {
		if (
			!window.ThisIsAnApp ||
			window.ThisIsTheWindowsApp ||
			this._linkedFilesOffered
		)
			return;
		const obj = JSON.parse(textMsg.substring('linkedfiles:'.length + 1));
		const unreadable = (obj.links || []).filter((link) => !link.readable);
		if (unreadable.length === 0)
			return;

		this._linkedFilesOffered = true;
		this._map.uiManager.showSnackbar(
			_('This document links to files in a folder the app may not read.'),
			_('Allow access'),
			() => {
				window.postMobileMessage(
					'GRANTLINKEDFILES ' + JSON.stringify({ links: unreadable }),
				);
			},
			-1 /* no timeout */,
			false /* no progress */,
			true /* dismissable */,
		);
	},

	// A user turned on recording of tracked changes for all users. That user sees the Review
	// tab. The others get a notice naming that user. The snackbar takes no focus, so typing goes
	// on.
	_onRedlineRecordingForAllViewsMsg: function (textMsg) {
		const obj = JSON.parse(textMsg.substring('redlinerecordingforallviews:'.length + 1));
		const starterViewId = parseInt(obj.viewId);
		if (starterViewId === parseInt(this._viewId)) {
			if (this._map.uiManager.notebookbar)
				this._map.uiManager.notebookbar.selectTab('Review');
			return;
		}

		const userName = this._map.getViewName(starterViewId);
		let message = userName
			? _('%1 started recording changes for all users.').replace('%1', () => userName)
			: _('Recording changes was started for all users.');
		if (this._map.isEditMode())
			message += ' ' + _('Your changes are tracked now.');
		this._map.uiManager.showSnackbar(message);
	},

	_onCellAddressMsg: function (textMsg) {
		// When the user moves the focus to a different cell, a 'cellformula'
		// message is received from coolwsd, *then* a 'celladdress' message.
		// It can come first, e.g. with a whole row selected on load, before any cell text.
		var address = textMsg.substring(13);
		this._cellAddress = address;
		if (this._map._clip && !this._map['wopi'].DisableCopy && this._lastFormula !== undefined) {
			this._map._clip.setTextSelectionText(this._lastFormula);
		}
		this._map.fire('celladdress', {address: address});
	},

	_onCellFormulaMsg: function (textMsg) {
		// When a 'cellformula' message from coolwsd is received,
		// store the text contents of the cell, but don't push
		// them to the clipboard container (yet).
		// This is done because coolwsd will send several 'cellformula'
		// messages during text composition, and resetting the contents
		// of the clipboard container mid-composition will easily break it.

		let newFormula = textMsg.substring(13);
		if (this._lastFormula) {
			let minLength = Math.min(newFormula.length, this._lastFormula.length);
			let index = -1;
			for (let i = 0; i < minLength; i++) {
				if (newFormula.charAt(i) !== this._lastFormula.charAt(i)) {
					index = i;
					break;
				}
			}

			if (index === -1)
				index = newFormula.length-1;

			// newFormulaDiffIndex have index of last added character in formula
			// It is used during Formula Autocomplete to find partial remaining text
			this._newFormulaDiffIndex = index;
		}
		this._lastFormula = newFormula;
		this._map.fire('cellformula', {formula: newFormula});

		// Clear pending error; statechanged CellFormulaError will set it
		// if the new cell has one.
		this._pendingCellError = null;
	},

	_onCellFormulaError: function (state) {
		if (state && typeof state === 'object' && state.error) {
			this._pendingCellError = state;
		} else {
			this._pendingCellError = null;
			app.definitions.formulaErrorHelpSection.hide();
		}
		this._showPendingCellError();
	},

	_showPendingCellError: function () {
		if (!this._pendingCellError || !app.calc.cellCursor.visible)
			return;
		var rect = app.calc.cellCursor.rectangle;
		var pos = new cool.SimplePoint(rect.x1, rect.y2);
		app.definitions.formulaErrorHelpSection.show(pos, this._pendingCellError);
	},

	_onCalcFunctionUsageMsg: function (textMsg) {
		this._map.fire('closepopup');
		this._map.fire('sendformulausagetext', {data: textMsg});
	},

	_onCalcFunctionListMsg: function (textMsg) {
		if (textMsg.startsWith('hidetip')) {
			this._map.fire('closepopup');
		} else {
			var funcData = JSON.parse(textMsg);

			if (window.mode.phoneView()) {
				this._closeMobileWizard();

				// The formula bar stays on screen with the list, so the typed formula is
				// visible while the user picks a function.
				var data = {
					id: 'funclist',
					type: '',
					text: _('Functions'),
					enabled: true,
					keepFormulabarVisible: true,
					children: []
				};

				if (funcData.categories)
					this._onCalcFunctionListWithCategories(funcData, data);
				else
					this._onCalcFunctionList(funcData, data);

				if (funcData.wholeList)
					this._map._functionWizardData = data;

				this._openMobileWizard(data);
			}
			else {
				var functionList = this._getFunctionList(textMsg);
				this._map.fire('sendformulatext', {data: functionList});
			}
		}
	},

	_getCalcFunctionListEntry: function(name, category, index, signature, description) {
		return  {
			id: '',
			type: 'calcfuncpanel',
			text: name,
			functionName: name,
			index: index,
			category: category,
			enabled: true,
			children: [
				{
					id: '',
					type: 'fixedtext',
					html: '<div class="func-info-sig">' + signature + '</div>' + '<div class="func-info-desc">' + description + '</div>',
					enabled: true,
					style: 'func-info'
				}
			]
		};
	},

	_onCalcFunctionList: function (funcList, data) {
		var entries = data.children;
		for (var idx = 0; idx < funcList.length; ++idx) {
			var func =  funcList[idx];
			var name = func.signature.split('(')[0];
			entries.push(this._getCalcFunctionListEntry(
				name, undefined, func.index, func.signature, func.description));
		}
	},

	_onCalcFunctionListWithCategories: function (funcData, data) {
		var categoryList = funcData.categories;
		var categoryEntries = data.children;
		for (var idx = 0; idx < categoryList.length; ++idx) {
			var category = categoryList[idx];
			var categoryEntry = {
				id: '',
				type: 'panel',
				text: category.name,
				index: idx,
				enabled: true,
				children: []
			};
			categoryEntries.push(categoryEntry);
		}

		var funcList = funcData.functions;
		for (idx = 0; idx < funcList.length; ++idx) {
			var func =  funcList[idx];
			var name = func.signature.split('(')[0];
			var funcEntries = categoryEntries[func.category].children;
			funcEntries.push(this._getCalcFunctionListEntry(
				name, func.category, func.index, func.signature, func.description));
		}
	},

	_onCursorVisibleMsg: function(textMsg) {
		const shows = textMsg.match('cursorvisible: true') !== null;
		// A hide that comes before the engine reports an edit started here belongs to an
		// earlier edit. So does a message numbered before the selection change that ended
		// an edit here.
		if ((!shows && RenderManager.caretOfUnreportedEdit()) ||
			RenderManager.reportsEndedEdit(cool.InputSequence.readFrom(textMsg)))
			return;
		this._setCursorVisible(shows);
	},

	_setCursorVisible: function(visible) {
		if (visible && !app.file.textCursor.visible)
			this._map._textInput.caretAppeared();
		// With the caret hidden, the last selection the engine sent applies.
		if (!visible)
			for (const held of LocalCaret.release())
				this._onSelectionMessage(held);
		app.setCursorVisibility(visible);
		CellSelectionMarkers.update();
		const cellfillMarkerSection = app.sectionContainer.getSectionWithName(app.CSections.CellFillMarker.name);
		if (cellfillMarkerSection)
			cellfillMarkerSection.setShowSection(null);
		this._onUpdateCursor();
		app.events.fire('TextCursorVisibility', { visible: app.file.textCursor.visible });
	},

	_onDownloadAsMsg: function (textMsg) {
		var command = app.socket.parseServerCmd(textMsg);
		var parser = document.createElement('a');
		parser.href = window.host;

		var url = window.makeHttpUrlWopiSrc('/' + this._map.options.urlPrefix + '/',
			this._map.options.doc, '/download/' + command.downloadid);

		this._map.hideBusy();
		if (this._map['wopi'].DownloadAsPostMessage) {
			this._map.fire('postMessage', {msgId: 'Download_As', args: {Type: command.id, URL: url, filename: command.filename}});
		}
		else if (command.id === 'print') {
			if (this._map.options.print === false || window.L.Browser.cypressTest) {
				// open the pdf in a new tab, it can be printed directly in the browser's pdf viewer
				url = window.makeHttpUrlWopiSrc('/' + this._map.options.urlPrefix + '/',
					this._map.options.doc, '/download/' + command.downloadid,
					'attachment=0');

				if ('processCoolUrl' in window) {
					url = window.processCoolUrl({ url: url, type: 'print' });
				}

				window.open(url, '_blank');
			}
			else {
				if ('processCoolUrl' in window) {
					url = window.processCoolUrl({ url: url, type: 'print' });
				}

				this._map.fire('filedownloadready', {url: url});
			}
		}
		else if (command.id === 'slideshow') {
			this._map.fire('slidedownloadready', {url: url});
		}
		else if (command.id === 'export') {
			if ('processCoolUrl' in window) {
				url = window.processCoolUrl({ url: url, type: 'export' });
			}

			// Don't do a real download during testing
			if (!window.L.Browser.cypressTest)
				this._map._fileDownloader.src = url;
			else
				this._map._fileDownloader.setAttribute('data-src', url);
		}
	},

	_onExportFileMsg: function (textMsg) {
		this._map.hideBusy();
		var command = app.socket.parseServerCmd(textMsg);
		if (command.url) {
			window.postMobileMessage('exportfile url=' + command.url);
		}
	},

	_onErrorMsg: function (textMsg) {
		var command = app.socket.parseServerCmd(textMsg);

		// let's provide some convenience error codes for the UI
		var errorId = 1; // internal error
		if (command.errorCmd === 'load') {
			errorId = 2; // document cannot be loaded
		}
		else if (command.errorCmd === 'save' || command.errorCmd === 'saveas') {
			errorId = 5; // document cannot be saved
		}

		var errorCode = -1;
		if (command.errorCode !== undefined) {
			errorCode = command.errorCode;
		}

		this._map.fire('error', { cmd: command.errorCmd, kind: command.errorKind, id: errorId, code: errorCode, errorDetail: command.errorDetail });
	},

	_onGetChildIdMsg: function (textMsg) {
		var command = app.socket.parseServerCmd(textMsg);
		this._map.fire('childid', {id: command.id});
	},

	_openMobileWizard: function(data) {
		this._map.fire('mobilewizard', {data: data});
	},

	_closeMobileWizard: function() {
		this._map.fire('closemobilewizard');
	},

	_onGraphicViewSelectionMsg: function (textMsg) {
		var obj = JSON.parse(textMsg.substring('graphicviewselection:'.length + 1));
		var viewId = parseInt(obj.viewId);

		// Ignore if viewid is ours or not in our db
		if (viewId === this._viewId || !this._map._viewInfo[viewId]) {
			return;
		}

		var strTwips = obj.selection.match(/-?\d+/g);

		OtherViewGraphicSelectionSection.addOrUpdateGraphicSelectionIndicator(viewId, strTwips, obj.part, obj.mode !== undefined ? parseInt(obj.mode): 0);

		// A selection with coordinates points at what the view is working on.
		if (strTwips)
			this._moveFollowingToActiveView(viewId);

		if (app.getFollowedViewId() === viewId && app.isFollowingUser()) {
			if (this.isImpress() || this.isDraw() || this.isWriter()) {
				this.goToOtherUserView(viewId);
			}
		}

		this._saveMessageForReplay(textMsg, viewId);
	},

	hideCellCursor: function () {
		app.calc.cellCursor.visible = false;
		var cellfillMarkerSection = app.sectionContainer.getSectionWithName(app.CSections.CellFillMarker.name);
		if (cellfillMarkerSection)
			cellfillMarkerSection.calculatePositionViaCellCursor(null);
	},

	// The cell cursor of a spreadsheet active in place in another document, in the coordinates
	// of that document.
	_onInPlaceCellCursorMsg: function (textMsg) {
		let rectangle = null;
		if (!textMsg.match('EMPTY')) {
			// an object can reach past the left or upper edge of a slide
			const strTwips = textMsg.match(/-?\d+/g);
			if (strTwips && strTwips.length >= 4)
				rectangle = new cool.SimpleRectangle(parseInt(strTwips[0]), parseInt(strTwips[1]),
					parseInt(strTwips[2]), parseInt(strTwips[3]));
		}

		if (!this._inPlaceCellCursorSection) {
			if (!rectangle)
				return;
			const cursorStyle = new CStyleData(this._cursorDataDiv);
			const weight = cursorStyle.getFloatPropWithoutUnit('border-top-width') * app.dpiScale;
			const color = cursorStyle.getPropValue('border-top-color');
			this._inPlaceCellCursorSection = new InPlaceCellCursorSection(color, weight);
			app.sectionContainer.addSection(this._inPlaceCellCursorSection);
		}
		this._inPlaceCellCursorSection.setRectangle(rectangle);
	},

	_onCellCursorMsg(textMsg) {
		if (!this.isCalc()) {
			this._onInPlaceCellCursorMsg(textMsg);
			return;
		}

		const inputSequence = this._readInputSequenceToken(textMsg);
		if (LocalCellCursor.isStale(inputSequence))
			return;

		const cell = this._parseCellCursor(this._stripInputSequence(textMsg));
		this.setCellCursor(cell);
	},

	/**
	 * Read the cell of a cell cursor report, "x, y, width, height, col, row"
	 * in print twips, as {col, row, area}; null for EMPTY.
	 */
	_parseCellCursor(textMsg) {
		if (textMsg.match('EMPTY'))
			return null;

		const strTwips = textMsg.match(/\d+/g);
		const topLeftTwips = new cool.Point(parseInt(strTwips[0]), parseInt(strTwips[1]));
		const offset = new cool.Point(parseInt(strTwips[2]), parseInt(strTwips[3]));
		const bottomRightTwips = topLeftTwips.add(offset);
		const printTwips = new cool.Bounds(topLeftTwips, bottomRightTwips);
		const tileTwips = this._convertToTileTwipsSheetArea(printTwips).toRectangle();
		const area = new cool.SimpleRectangle(tileTwips[0], tileTwips[1], tileTwips[2], tileTwips[3]);
		return { col: parseInt(strTwips[4]), row: parseInt(strTwips[5]), area: area };
	},

	/**
	 * Put the cell cursor on a cell, as {col, row, area}, or hide it for null.
	 * The area is the cell's rectangle in tile twips; without it the sheet
	 * geometry gives the rectangle.
	 */
	setCellCursor(cell) {
		var cellfillMarkerSection = app.sectionContainer.getSectionWithName(app.CSections.CellFillMarker.name);

		var oldCursorAddress = app.calc.cellCursor.address.clone();
		const drawnBefore = this._cellCursorSection.getDrawnRectangle();

		if (!cell) {
			this.hideCellCursor();
			if (this._map._clip)
				this._map._clip.clearSelection();
		}
		else {
			app.calc.cellCursor.address = new cool.SimplePoint(cell.col, cell.row);
			if (cell.area)
				app.calc.cellCursor.rectangle = cell.area;
			else
				app.calc.cellCursor.rectangle = this.sheetGeometry.getCellSimpleRectangle(cell.col, cell.row);
			this._cellCursorSection.size[0] = app.calc.cellCursor.rectangle.pWidth;
			this._cellCursorSection.size[1] = app.calc.cellCursor.rectangle.pHeight;
			this._cellCursorSection.setPosition(app.calc.cellCursor.rectangle.pX1, app.calc.cellCursor.rectangle.pY1);
			app.calc.cellCursor.visible = true;

			app.sectionContainer.onCellAddressChanged();
			if (cellfillMarkerSection)
				cellfillMarkerSection.calculatePositionViaCellCursor([app.calc.cellCursor.rectangle.pX2, app.calc.cellCursor.rectangle.pY2]);
		}

		var sameAddress = oldCursorAddress.equals(app.calc.cellCursor.address.toArray());

		const sheet = this._selectedPart;
		const sameSheet = sheet === app.calc.cellCursor.sheet;
		app.calc.cellCursor.sheet = sheet;

		// Glide the cursor to another cell. Keep the glide running if an updated cell
		// cursor position is the same as the current cell position.
		if (!cell || !drawnBefore || !sameSheet)
			// The cursor is or was not visible, or it changed sheets.
			this._cellCursorSection.endGlide();
		else if (!sameAddress)
			this._cellCursorSection.startGlideFrom(drawnBefore);

		var isFollowingOwnCursor = parseInt(app.getFollowedViewId()) === parseInt(this._viewId);
		var notJump = sameAddress || !isFollowingOwnCursor;
		var scrollToCursor = this._sheetSwitch.tryRestore(notJump, this._selectedPart);

		this._onUpdateCellCursor(scrollToCursor, notJump);

		// A tap that moves the cursor into view turns the following on again, so the
		// keyboard relayout keeps the cell in view. Only a scroll by the user turns it off.
		if (!sameAddress && app.isFollowingOff() && app.isOwnCursorInView())
			app.setFollowingUser(this._viewId);

		// Remove the validity input help only when the cursor really moved away
		// from the cell it belongs to, that is a different address or a hidden
		// cursor. The kit resends the cellcursor for the unchanged cell on view
		// updates and the engine never resends the help, so removing it on every
		// cellcursor would make a help that should stay visible disappear right
		// after it appears. Removal on a sheet change is handled where the sheet
		// switch happens, because switching sheets does not always produce a
		// cellcursor with a changed address.
		var cursorHidden = !cell;
		if (!sameAddress || cursorHidden)
			app.definitions.validityInputHelpSection.removeValidityInputHelp();

		// Reposition formula error button with the updated cursor rect.
		app.definitions.formulaErrorHelpSection.hide();
		this._showPendingCellError();
	},

	_onDocumentRepair: function (textMsg) {
		if (!this._docRepair) {
			this._docRepair = window.L.control.documentRepair();
		}

		if (!this._docRepair.isVisible()) {
			this._docRepair.addTo(this._map);
			this._docRepair.fillActions(textMsg);
			this._docRepair.show();
		}
	},

	_onMousePointerMsg: function (textMsg) {
		textMsg = textMsg.substring(14); // "mousepointer: "
		textMsg = Cursor.getCustomCursor(textMsg) || textMsg;
		this._coreMousePointer = textMsg;

		// The pointer is kept and stays available, but while the shapes answer for it theirs is
		// the one on screen.
		if (RenderGeometrySection.answersPointer())
			return;

		const canvas = document.getElementById('document-canvas');
		if (canvas && canvas.style.cursor !== textMsg) {
			canvas.style.cursor = textMsg;
		}
	},

	_getFunctionList: function(textMsg) {
		var resultList = [];
		var suggestionArray = JSON.parse(textMsg);
		for (var i = 0; i < suggestionArray.length; i++) {
			var signature = suggestionArray[i].signature;
			var namedRange = suggestionArray[i].namedRange;
			var name, description;
			if (namedRange) {
				name = signature;
				description = _('Named Range');
			} else {
				name = signature.substring(0,signature.indexOf('('));
				description = suggestionArray[i].description;
			}
			resultList.push({'name': name, 'description': description, 'namedRange': namedRange});
		}
		return resultList;
	},

	_isMultiPageView: function() {
		const layout = app.activeDocument ? (app.activeDocument.activeLayout ?  app.activeDocument.activeLayout.type : "") : "";
		return layout === 'ViewLayoutMultiPage';
	},

	_onInvalidateCursorMsg: function (textMsg) {
		textMsg = textMsg.substring('invalidatecursor:'.length + 1);
		var obj = JSON.parse(textMsg);

		const editorViewId = obj.editorViewId !== undefined ? parseInt(obj.editorViewId) : null;
		var modifierViewId = editorViewId !== null && editorViewId !== -1 ? editorViewId : parseInt(obj.viewId);
		var weAreModifier = (modifierViewId === this._viewId);

		// A followed link lands where the caret may already be, so its update moves nothing, but
		// the view still has to go to the target. The first caret update of this view after the
		// link uses up the mark, and a mark that no update took within two seconds lapses.
		const followJump = weAreModifier && this._followCursorJumpUntil > performance.now();
		if (weAreModifier)
			this._followCursorJumpUntil = 0;

		// While a selection is dragged over the document, the cursor marks where it would land,
		// and the caret of the view stays where it is, so this update is none of its own. A drop
		// position without a rectangle means that the selection would land nowhere there.
		if (obj.dropPosition) {
			if (obj.rectangle === 'EMPTY') {
				DropCaretSection.hide();
				return;
			}
			var recDrop = this._getEditCursorRectangle(obj);
			if (recDrop !== undefined)
				DropCaretSection.showAt(new cool.SimpleRectangle(
					recDrop.getTopLeft().x, recDrop.getTopLeft().y,
					recDrop.getSize().x, recDrop.getSize().y));
			return;
		}
		DropCaretSection.hide();

		var recCursor = this._getEditCursorRectangle(obj);

		// A cursor without a drop position ends the drag of the selection. A drop elsewhere sends
		// the selection of the dropped text, which shows the toolbar. A drag that changed nothing
		// keeps the selection as it was, so its toolbar shows again here.
		const contextToolbar = this._map.contextToolbar;
		if (contextToolbar && contextToolbar.hiddenForDrag)
			contextToolbar.endDrag();

		// The local caret stays while predicted edits are ahead of this update.
		const keepPredictedCaret = RenderManager.keepPredictedCaret(obj);
		// The server's selection that waited for this caret update.
		for (const held of LocalCaret.takeHeld())
			this._onSelectionMessage(held);

		if (recCursor === undefined || this.persistCursorPositionInWriter) {
			this.persistCursorPositionInWriter = false;
			return;
		}

		this._cursorAtMispelledWord = obj.mispelledWord ? Boolean(parseInt(obj.mispelledWord)).valueOf() : false;

		if (obj.controlEvent === true)
			this._formID = obj.windowId;
		else
			this._formID = null;

		// Remember the last position of the caret (in core pixels).
		this._cursorPreviousPositionCorePixels = app.file.textCursor.rectangle.clone();

		if (!keepPredictedCaret) {
			app.file.textCursor.rectangle = new cool.SimpleRectangle(recCursor.getTopLeft().x, recCursor.getTopLeft().y, recCursor.getSize().x, recCursor.getSize().y);

			// The logical caret, parsed from strings, or null when missing.
			const cursorParagraph = obj.paragraph !== undefined ? parseInt(obj.paragraph) : NaN;
			const cursorIndex = obj.index !== undefined ? parseInt(obj.index) : NaN;
			if (!isNaN(cursorParagraph) && !isNaN(cursorIndex))
				app.file.textCursor.logical = { paragraph: cursorParagraph, index: cursorIndex };
			else
				app.file.textCursor.logical = null;
			const cursorObject = obj.object !== undefined ? parseInt(obj.object) : NaN;
			app.file.textCursor.object = isNaN(cursorObject) ? null : cursorObject;

			// The other end of the selected text, when text is selected.
			const anchorParagraph = obj.anchorParagraph !== undefined ? parseInt(obj.anchorParagraph) : NaN;
			const anchorIndex = obj.anchorIndex !== undefined ? parseInt(obj.anchorIndex) : NaN;
			if (!isNaN(anchorParagraph) && !isNaN(anchorIndex))
				app.file.textCursor.anchor = { paragraph: anchorParagraph, index: anchorIndex };
			else
				app.file.textCursor.anchor = null;
		}

		if (this.isWriter()) {
			app.sectionContainer.onCursorPositionChanged();
		}

		if (!this._map.editorHasFocus() && app.file.textCursor.visible && weAreModifier) {
			// Regain cursor if we had been out of focus and now have input.
			// Unless the focus is in the Calc Formula-Bar, don't steal the focus.
			if (!this._map.calcInputBarHasFocus())
				this._map.fire('editorgotfocus');
		}

		//first time document open, set last cursor position
		if (!this.lastCursorPos)
			this.lastCursorPos = app.file.textCursor.rectangle.clone();

		var updateCursor = false;
		if (!this.lastCursorPos.equals(app.file.textCursor.rectangle.toArray())) {
			updateCursor = true;
			this.lastCursorPos = app.file.textCursor.rectangle.clone();
		}

		const isHyperlinkChanged = this._isHyperlinkChanged(obj.hyperlink);
		this._map.hyperlinkUnderCursor = obj.hyperlink;
		if (URLPopUpSection.isOpen() && !(obj.hyperlink && obj.hyperlink.link))
			URLPopUpSection.closeURLPopUp();

		// a small screen opens the link from the tap, not from the cursor, and a mouse that
		// selects text over a link gets the context toolbar when the button comes up
		if (obj.hyperlink && obj.hyperlink.link && !window.mode.phoneView() &&
			!this._isSelectingWithMouse() &&
			( !URLPopUpSection.isOpen() || updateCursor || isHyperlinkChanged))
			URLPopUpSection.showURLPopUP(obj.hyperlink.link, new cool.SimplePoint(app.file.textCursor.rectangle.x1, app.file.textCursor.rectangle.y1));

		// Removing a comment puts the caret where the comment was. The view stays with the comments
		// and does not scroll to the caret.
		const commentList = app.sectionContainer.getSectionWithName(app.CSections.CommentList.name);
		const followCaret = (updateCursor || followJump) && weAreModifier &&
			!this._mousePressedDuringCellEdit &&
			!(commentList && commentList.cursorMovedByRemove);

		// If modifier view is different than the current view
		// we'll keep the caret position at the same point relative to screen.
		// In the multi-page layout the pages sit in fixed screen slots, so the
		// view stays where it is.
		this._onUpdateCursor(
			/* scroll */ followCaret,
			/* zoom */ undefined,
			/* keepCaretPositionRelativeToScreen */ !weAreModifier && !this._isMultiPageView());

		// Only for reference equality comparison.
		this._lastVisibleCursorRef = app.file.textCursor.rectangle.clone();

		// Normally we don't need to refresh the ruler offset.
		// But in multi page view, user may have clicked at the page next to the current one.
		// In that case, we need to fix offset again (if required - it checks values before changing offset).
		if (this._isMultiPageView() && app.UI.horizontalRuler)
			app.UI.horizontalRuler.fixOffset();
	},

	_isHyperlinkChanged: function(hyperlink)
	{
		// If there is a new hyperlink or existing hyperlink changed or deleted
		if (hyperlink && hyperlink.link)
		{
			if ((this._map.hyperlinkUnderCursor == null || this._map.hyperlinkUnderCursor == undefined) ||
				(this._map.hyperlinkUnderCursor.link != hyperlink.link ||
			     this._map.hyperlinkUnderCursor.text != hyperlink.text))
				return true;
		}
		else if (this._map.hyperlinkUnderCursor != null && this._map.hyperlinkUnderCursor != undefined)
				return true;

		return false;
	},

	_updateEditor: function(textMsg) {
		textMsg = textMsg.substring('editor:'.length + 1);
		var editorId = parseInt(textMsg);
		var docLayer = this._map._docLayer;

		docLayer._editorId = editorId;

		if (app.isFollowingEditor()) {
			app.setFollowingEditor(editorId);
		}

		if (this._map._viewInfo[editorId])
			this._map.fire('updateEditorName', {username: this._map._viewInfo[editorId].username});
	},

	_onInvalidateViewCursorMsg: function (textMsg) {
		var obj = JSON.parse(textMsg.substring('invalidateviewcursor:'.length + 1));
		var viewId = parseInt(obj.viewId);

		// Ignore if viewid is same as ours or not in our db
		if (viewId === this._viewId || !this._map._viewInfo[viewId]) {
			return;
		}

		const username = this._map._viewInfo[viewId].username;
		const mode = obj.mode ? parseInt(obj.mode): 0;

		let rectangle;
		if (obj.refpoint) {
			let refPoint = obj.refpoint.split(',');
			refPoint = new cool.SimplePoint(parseInt(refPoint[0]), parseInt(refPoint[1]));

			if (this.sheetGeometry) {
				this.sheetGeometry.convertToTileTwips(refPoint);

				rectangle = obj.relrect.split(',');
				for (let i = 0; i < rectangle.length; i++) rectangle[i] = parseInt(rectangle[i]);

				rectangle[0] += refPoint.x;
				rectangle[1] += refPoint.y;
			}
		}
		else {
			rectangle = obj.rectangle.split(',');
			for (let i = 0; i < rectangle.length; i++) rectangle[i] = parseInt(rectangle[i]);
		}

		TextCursorSection.addOrUpdateOtherViewCursor(viewId, username, rectangle, obj.part, mode);

		// The message names the view that moved this caret, which is another view
		// when its own change moved the text the caret sits in. A server that
		// doesn't name one leaves the move with the view it belongs to.
		const editorViewId = obj.editorViewId !== undefined ? parseInt(obj.editorViewId) : -1;
		if (editorViewId === -1 || editorViewId === viewId)
			this._moveFollowingToActiveView(viewId);

		if (app.getFollowedViewId() === viewId && (app.isFollowingEditor() || app.isFollowingUser())) {
			if (this.isWriter() || this.isImpress() || this.isDraw()) {
				this.goToViewCursor(viewId);
			}
			else if (this._map.getDocType() === 'spreadsheet') {
				this.goToCellViewCursor(viewId);
			}
		}

		this._saveMessageForReplay(textMsg, viewId);
	},

	_convertRawTwipsToTileTwips: function(strTwips) {
		if (!strTwips)
			return null;

		var topLeftTwips = new cool.Point(parseInt(strTwips[0]), parseInt(strTwips[1]));
		var offset = new cool.Point(parseInt(strTwips[2]), parseInt(strTwips[3]));
		var bottomRightTwips = topLeftTwips.add(offset);
		strTwips = this._convertToTileTwipsSheetArea(new cool.Bounds(topLeftTwips, bottomRightTwips)).toRectangle();
		return strTwips;
	},

	_onViewLockInfoMsg: function(textMsg) {
		var obj = JSON.parse(textMsg.substring('viewlock:'.length + 1));
		const viewId = parseInt(obj.viewId);
		// The view that edits the text just changed the text or its formatting.
		const isTextChanged = obj.changed === true && !this._isReplayingMessages;

		// The lock of this view comes to this view only when this user changed the text.
		if (viewId === this._viewId) {
			if (isTextChanged)
				ShapeLockCalloutSection.onOwnInput();
			return;
		}

		if (obj.rectangle !== "EMPTY")
			OtherViewGraphicSelectionSection.setViewLockInfo(viewId, obj);
		else
			OtherViewGraphicSelectionSection.setViewLockInfo(viewId, null);

		if (!(this.isImpress() || this.isDraw()))
			return;

		// The lock of a view whose view info has not arrived yet is kept, and its label shows once
		// that view info arrives.
		this._saveMessageForReplay(textMsg, viewId);
		if (!this._map._viewInfo[viewId])
			return;

		const rectangleTwips = obj.rectangle !== 'EMPTY' ? obj.rectangle.match(/-?\d+/g) : null;
		const rectangle = rectangleTwips ? new cool.SimpleRectangle(parseInt(rectangleTwips[0]), parseInt(rectangleTwips[1]), parseInt(rectangleTwips[2]), parseInt(rectangleTwips[3])) : null;
		ShapeLockLabelSection.setLock(viewId, rectangle, obj.part, obj.mode !== undefined ? parseInt(obj.mode) : 0, obj.objectId !== undefined ? String(obj.objectId) : '', obj.existing === true);
		if (isTextChanged)
			ShapeLockLabelSection.onTextChanged(viewId);
	},

	// This view and another view both want to edit the text of one shape.
	_onTextEditLocked: function (state) {
		const viewId = parseInt(state.viewId);

		if (viewId === this._viewId || !this._map._viewInfo[viewId] || !(this.isImpress() || this.isDraw()))
			return;

		ShapeLockLabelSection.onTextEditLocked(viewId, state.reason);
	},

	_onCellViewCursorMsg: function (textMsg) {
		var obj = JSON.parse(textMsg.substring('cellviewcursor:'.length + 1));
		var viewId = parseInt(obj.viewId);

		// Ignore our own view and views we don't know
		if (viewId === this._viewId || !this._map._viewInfo[viewId]) {
			return;
		}

		if (obj.rectangle.match('EMPTY'))
			OtherViewCellCursorSection.removeView(viewId);
		else {
			let strTwips = obj.rectangle.match(/\d+/g);
			const cellAddress = strTwips.slice(4).join(','); // Column and row.
			strTwips = this._convertRawTwipsToTileTwips(strTwips);

			const moved = OtherViewCellCursorSection.addOrUpdateOtherViewCellCursor(viewId, this._map.getViewName(viewId), strTwips, this.getIndexFromPart(obj.part), cellAddress);
			CursorHeaderSection.deletePopUpNow(viewId);

			// A move to another cell takes the following along. The cursor is also
			// re-sent for the cell it already sits in, on zoom and on row and column
			// resizes, and those leave the view where it is.
			if (moved) {
				this._moveFollowingToActiveView(viewId);

				if (app.getFollowedViewId() === viewId && (app.isFollowingEditor() || app.isFollowingUser()))
					this.goToCellViewCursor(viewId);
			}
		}

		if (this.isCalc()) {
			this._saveMessageForReplay(textMsg, viewId);
		}
	},

	goToCellViewCursor: function(viewId) {
		if (OtherViewCellCursorSection.doesViewCursorExist(viewId)) {
			const viewCursorSection = OtherViewCellCursorSection.getViewCursorSection(viewId);

			if (this._selectedPart !== viewCursorSection.sectionProperties.part)
				this._map.setPart(viewCursorSection.sectionProperties.part);

			if (!viewCursorSection.isVisible) {
				const scrollX = viewCursorSection.position[0];
				const scrollY = viewCursorSection.position[1];
				const position = new cool.SimplePoint(scrollX * app.pixelsToTwips, scrollY * app.pixelsToTwips);
				this.extendDocumentSizeToInclude(position);
				this.scrollToPos(position);
			}

			OtherViewCellCursorSection.showPopUpForView(viewId);
		}
	},

	_onViewCursorVisibleMsg: function(textMsg) {
		textMsg = textMsg.substring('viewcursorvisible:'.length + 1);
		var obj = JSON.parse(textMsg);
		var viewId = parseInt(obj.viewId);

		// Ignore if viewid is same as ours or not in our db
		if (viewId === this._viewId || !this._map._viewInfo[viewId]) {
			return;
		}

		const section = TextCursorSection.getViewCursorSection(viewId);
		if (section) {
			section.sectionProperties.showCursor = obj.visible === 'true';
			section.applyVisibility();
			if (!section.showSection)
				CursorHeaderSection.deletePopUpNow(viewId);
		}
	},

	_addView: function(viewInfo) {
		if (viewInfo.color === 0 && this._map.getDocType() !== 'text') {
			viewInfo.color = app.LOUtil.getViewIdColor(viewInfo.id);
		}

		this._map.addView(viewInfo);

		// A lock of this view that arrived before its view info shows now.
		const viewLock = this._printTwipsMessagesForReplay ? this._printTwipsMessagesForReplay.get('viewlock', parseInt(viewInfo.id)) : undefined;
		if (viewLock)
			this._onViewLockInfoMsg(viewLock);
	},

	_removeView: function(viewId) {
		// Remove selection, if any.
		app.activeDocument.removeView(viewId);

		TextCursorSection.removeView(viewId);

		OtherViewCellCursorSection.removeView(viewId);
		OtherViewGraphicSelectionSection.removeView(viewId);
		ShapeLockLabelSection.removeView(viewId);

		if (this._printTwipsMessagesForReplay)
			this._printTwipsMessagesForReplay.removeView(viewId);

		this._map.removeView(viewId);
	},

	removeAllViews: function() {
		for (var viewInfoIdx in this._map._viewInfo) {
			this._removeView(parseInt(viewInfoIdx));
		}
	},

	// Another view moved to a part. Only the part identifier travels; the
	// rest of that view's info stays as the last viewinfo left it.
	_onViewPartMsg: function(textMsg) {
		var obj = JSON.parse(textMsg.substring('viewpart:'.length + 1));
		var viewId = parseInt(obj.viewId);

		if (viewId === this._viewId || !this._map._viewInfo[viewId])
			return;

		this._map._viewInfo[viewId].part = obj.part;
		this._map.fire('updateviewpart', {viewId: viewId, part: obj.part});
	},

	// The server parks a view whose connection dropped and holds it for the browser to come
	// back to.
	_updateViewParked: function(viewId, parked) {
		const known = this._map._viewInfo[viewId];
		if (known.parked === parked)
			return;

		known.parked = parked;
		this._map.fire('updateviewparked', {viewId: viewId, parked: this._map.isViewParked(viewId)});
	},

	// A view that opened read-only becomes editable, for example in a hybrid PDF.
	_updateViewReadOnly: function(viewId, readonly) {
		const known = this._map._viewInfo[viewId];
		if (known.readonly === readonly)
			return;

		known.readonly = readonly;
		this._map.fire('updateviewreadonly', {viewId: viewId, readonly: this._map.isViewReadOnly(viewId)});
	},

	_onViewInfoMsg: function(textMsg) {
		textMsg = textMsg.substring('viewinfo: '.length);
		var viewInfo = JSON.parse(textMsg);
		this._map.fire('viewinfo', viewInfo);

		// A new view
		var viewIds = [];
		for (var viewInfoIdx in viewInfo) {
			const viewId = parseInt(viewInfo[viewInfoIdx].id);
			if (!(viewId in this._map._viewInfo)) {
				this._addView(viewInfo[viewInfoIdx]);
			} else {
				this._updateViewParked(viewId, viewInfo[viewInfoIdx].parked);
				this._updateViewReadOnly(viewId, viewInfo[viewInfoIdx].readonly);
			}
			viewIds.push(viewInfo[viewInfoIdx].id);
		}

		// Check if any view is deleted
		for (viewInfoIdx in this._map._viewInfo) {
			if (viewIds.indexOf(parseInt(viewInfoIdx)) === -1) {
				this._removeView(parseInt(viewInfoIdx));
			}
		}

		// Sending postMessage about View_Added / View_Removed is
		// deprecated, going forward we prefer sending the entire information.
		this._map.fire('updateviewslist');
	},

	_onSearchNotFoundMsg: function (textMsg) {
		this._clearSearchResults();
		var originalPhrase = textMsg.substring(16);
		this._map.fire('search', {originalPhrase: originalPhrase, count: 0});
	},

	_getSearchResultRectangles: function (obj, results) {
		for (var i = 0; i < obj.searchResultSelection.length; i++) {
			results.push({
				part: parseInt(obj.searchResultSelection[i].part),
				rectangles: this._twipsRectanglesToPixelBounds(obj.searchResultSelection[i].rectangles),
				twipsRectangles: obj.searchResultSelection[i].rectangles
			});
		}
	},

	_getSearchResultRectanglesFileBasedView: function (obj, results) {
		var additionPerPart = this._partHeightTwips + this._spaceBetweenParts;

		for (var i = 0; i < obj.searchResultSelection.length; i++) {
			var rectangles = obj.searchResultSelection[i].rectangles;
			var part = parseInt(obj.searchResultSelection[i].part);
			rectangles = rectangles.split(',');
			rectangles = rectangles.map(function(element, index) {
				element = parseInt(element);
				if (index < 2)
					element += additionPerPart * part;
				return element;
			});

			rectangles = String(rectangles[0]) + ', ' + String(rectangles[1]) + ', ' + String(rectangles[2]) + ', ' + String(rectangles[3]);

			results.push({
				part: parseInt(obj.searchResultSelection[i].part),
				rectangles: this._twipsRectanglesToPixelBounds(rectangles),
				twipsRectangles: rectangles
			});
		}
	},

	_onSearchResultSelection: function (textMsg) {
		textMsg = textMsg.substring(23);
		var obj = JSON.parse(textMsg);
		var originalPhrase = obj.searchString;
		var count = obj.searchResultSelection.length;
		var highlightAll = obj.highlightAll;
		var results = [];

		if (!app.file.fileBasedView)
			this._getSearchResultRectangles(obj, results);
		else
			this._getSearchResultRectanglesFileBasedView(obj, results);

		// do not cache search results if there is only one result.
		// this way regular searches works fine
		if (count > 1)
		{
			this._clearSearchResults();
			this._searchResults = results;
			if (!app.file.fileBasedView)
				this._map.setPart(results[0].part); // go to first result.
			else
				this._map._docLayer._preview._scrollViewToPartPosition(results[0].part);
		} else if (count === 1) {
			this._lastSearchResult = results[0];
		}
		this._searchTerm = originalPhrase;
		this._map.fire('search', {originalPhrase: originalPhrase, count: count, highlightAll: highlightAll, results: results});

		app.setFollowingUser(this._viewId);

		// always jump to search result - we already received cell / text cursor before so we need
		// to force it in case we had following OFF
		if (app.file.textCursor.visible)
			this._onUpdateCursor(/* scroll */ true);
		else if (app.calc.cellCursor.visible)
			this._onUpdateCellCursor(/* scroll */ true);
	},

	_clearSearchResults: function() {
		if (this._searchTerm)
			app.activeDocument.activeView.clearTextSelection();

		this._lastSearchResult = null;
		this._searchResults = null;
		this._searchTerm = null;
	},

	_onStateChangedMsg: function (textMsg) {
		textMsg = textMsg.substr(14);
		let json = null;

		if (textMsg.trim().startsWith('{') && textMsg.trim().endsWith('}')) {
			try {
				json = JSON.parse(textMsg);
			} catch (e) {
				// Not a valid JSON.
			}
		}

		if (json) {
			// This is an event for the shape lock label, not the state of a command.
			if (json.commandName === '.uno:TextEditLocked') {
				if (json.state)
					this._onTextEditLocked(json.state);
				return;
			}

			// The colors of the marks of tracked changes in a spreadsheet.
			if (json.commandName === '.uno:TrackedChangeColors') {
				const manager = RenderManager.calcVectorManager();
				if (manager && json.state) manager.changeColors.take(json.state);
				return;
			}
			if (json.commandName === '.uno:TrackedChangeAuthors') {
				const manager = RenderManager.calcVectorManager();
				if (manager && json.state)
					manager.changeColors.takeAuthors(json.state);
				return;
			}

			// json.state as empty string is fine, for example it means no selection
			// when json.commandName is '.uno:RowColSelCount'.
			// A command may only carry 'enabled' flag (.uno:DatabaseSettings).
			if (json.commandName && (json.state !== undefined || json.enabled !== undefined)) {
				// A state the view that draws from the objects gives itself is not taken from here.
				if (GraphicSelection.givesTheState(json.commandName) ||
					PageGridSettings.givesTheState(json.commandName))
					return;
				this._map.fire('commandstatechanged', json);
				if (window.ThisIsTheMacOSApp || window.ThisIsTheQtApp || window.ThisIsTheWindowsApp) {
					window.postMobileMessage('COMMANDSTATECHANGED ' + JSON.stringify(json));
				}
			}
		}
		else if (textMsg.startsWith('.uno:Context=') && this.isImpress()) {
			var selectionContext = textMsg.replace('.uno:Context=', '');
			// the status bar shows it as the text of the selection
			this._map.fire('commandstatechanged', {commandName: '.uno:Context', state: selectionContext});
		}
		else if (textMsg.startsWith('.uno:MarkingObjects=') && this.isImpress()) {
			this._markingObjectsChanged(textMsg === '.uno:MarkingObjects=true');
		}
		else if (textMsg.startsWith('headerfooterboundary=')) {
			textMsg = textMsg.substring('headerfooterboundary='.length);
			if (!app.sectionContainer.doesSectionExist(app.CSections.HeaderFooterBoundary.name)) {
				app.sectionContainer.addSection(new cool.HeaderFooterBoundarySection());
			}
			var hfBoundarySection = app.sectionContainer.getSectionWithName(app.CSections.HeaderFooterBoundary.name);
			hfBoundarySection.update(JSON.parse(textMsg));
		}
		else {
			var index = textMsg.indexOf('=');
			var commandName = index !== -1 ? textMsg.substr(0, index) : '';
			var state = index !== -1 ? textMsg.substr(index + 1) : '';
			// A state the view that draws from the objects gives itself is not taken from here.
			if (GraphicSelection.givesTheState(commandName) ||
				PageGridSettings.givesTheState(commandName))
				return;
			const json = {commandName : commandName, state : state};
			this._map.fire('commandstatechanged', json);
			if (window.ThisIsTheMacOSApp || window.ThisIsTheQtApp || window.ThisIsTheWindowsApp) {
				window.postMobileMessage('COMMANDSTATECHANGED ' + JSON.stringify(json));
			}
		}
	},

	_onUnoCommandResultMsg: function (textMsg) {
		// window.app.console.log('_onUnoCommandResultMsg: "' + textMsg + '"');
		textMsg = textMsg.substring(18);
		var obj = JSON.parse(textMsg);
		var commandName = obj.commandName;
		if (obj.success === 'true' || obj.success === true) {
			var success = true;
		}
		else if (obj.success === 'false' || obj.success === false) {
			success = false;
		}

		// A presentation cleanup run reports every step of itself through this message, and
		// none of those steps is the answer to a command the user is waiting on. So the busy
		// overlay stays as it is, and the steps are kept off the COMMANDRESULT bridge to the
		// native shells as well, which carries the answers to the commands a shell sent.
		const isCleanupEvent = commandName === '.uno:PresentationCleanup';

		if (!isCleanupEvent)
			this._map.hideBusy();
		this._map.fire('commandresult', {
			commandName: commandName,
			success: success,
			result: obj.result,
			// Set by wsd on the result of a save it started on its own.
			isAutosave: obj.isAutosave === true,
		});
		if (!isCleanupEvent && window.ThisIsTheMacOSApp) {
			window.postMobileMessage('COMMANDRESULT ' + textMsg);
		}

		if (this._map.CallPythonScriptSource != null) {
			this._map.CallPythonScriptSource.postMessage(JSON.stringify({'MessageId': 'CallPythonScript-Result',
										     'SendTime': Date.now(),
										     'Values': obj
										    }),
								     '*');
			this._map.CallPythonScriptSource = null;
		}
	},

	_onRulerUpdate: function (textMsg) {
		var horizontalRuler = true;
		if(textMsg.startsWith('vrulerupdate:')) {
			horizontalRuler = false;
		}
		textMsg = textMsg.substring(13);
		var obj = JSON.parse(textMsg);
		if (!horizontalRuler) {
			this._map.fire('vrulerupdate', obj);
		}
		else {
			this._map.fire('rulerupdate', obj);
		}
	},

	_onContextMenuMsg: function (textMsg) {
		textMsg = textMsg.substring(13);
		var obj = JSON.parse(textMsg);

		this._map.fire('locontextmenu', obj);
	},

	_convertToPointSet(rectangleArray) {
		const result = CPolyUtil.rectanglesToPointSet(rectangleArray,
			function (twipsPoint) {
				var corePxPt = app.map._docLayer._twipsToCorePixels(twipsPoint);
				corePxPt.round();
				return corePxPt;
			});

		return result;
	},

	_getRawRectangles(message) {
		let rawRectangles = message.split('::')[0].split(';');

		let refpoint = new cool.SimplePoint(0, 0);
		if (message.indexOf('::') !== -1) {
			refpoint = message.split('::')[1].split(',');
			refpoint = new cool.SimplePoint(parseInt(refpoint[0]), parseInt(refpoint[1]));
		}

		if (message !== '' && message !== 'EMPTY') {
			rawRectangles = rawRectangles.map((rectangle) => {
				const temp = rectangle.split(',');
				return [parseInt(temp[0]) + refpoint.x, parseInt(temp[1]) + refpoint.y, parseInt(temp[2]), parseInt(temp[3])];
			});
		}
		else rawRectangles = [];

		if (this.isCalc() && this.sheetGeometry) {
			for (let i = 0; i < rawRectangles.length; i++) {
				this.sheetGeometry.convertRawRectangleToTileTwips(rawRectangles[i]);
			}
		}

		return rawRectangles;
	},

	// Removes the input sequence that kit appends to a cell report, as in
	// "textselection: EMPTY inputSequence=5", so the rest parses as before.
	_stripInputSequence(textMsg) {
		return textMsg.replace(/ inputSequence=\d+$/, '');
	},

	/** Read the input sequence that kit appends to a cell report, if any. */
	_readInputSequenceToken(textMsg) {
		const match = textMsg.match(/ inputSequence=(\d+)$/);
		return match ? parseInt(match[1]) : undefined;
	},

	// A textselection, textselectionstart or textselectionend message.
	_onSelectionMessage: function (textMsg) {
		if (textMsg.startsWith('textselectionstart:'))
			this._onTextSelectionStartMsg(textMsg);
		else if (textMsg.startsWith('textselectionend:'))
			this._onTextSelectionEndMsg(textMsg);
		else {
			const inputSequence = this._readInputSequenceToken(textMsg);
			if (LocalCellCursor.isStale(inputSequence))
				return;
			// A text selection that a change shown here already replaced stays hidden.
			if (RenderManager.selectionPredatesEdits(inputSequence))
				return;
			this._onTextSelectionMsg(this._stripInputSequence(textMsg));
		}
	},

	_onTextSelectionMsg: function (textMsg) {
		textMsg = textMsg.replace('textselection:', '').trim();
		const rawRectangles = this._getRawRectangles(textMsg);
		// a report of table cells asked before the newest is passed over
		if (ClassicTableContext.outdatedCellReport(
			rawRectangles.length === 1 ? rawRectangles[0] : rawRectangles.length ? [-1] : null))
			return;
		// Core selects text in the document for a search match there, and leaves the document with
		// no selected text for a match in a comment. So text selected in the document ends the
		// match that an earlier search selected in a comment.
		if (rawRectangles.length > 0) {
			const commentList = app.sectionContainer.getSectionWithName(app.CSections.CommentList.name);
			if (commentList)
				commentList.clearCommentSearchHit();
		}
		this.showTextSelection(rawRectangles);
	},

	// Draws the selected text from its rectangles, each as [x, y, width, height] in twips, or
	// removes the selection when there are none.
	showTextSelection: function (rawRectangles) {
		if (rawRectangles.length > 0) {
			TextSelections.activate();

			// the click that starts a selection can open the popup of a link before the
			// selection arrives
			if (this._isSelectingWithMouse())
				URLPopUpSection.closeURLPopUp();

			if (app.file.fileBasedView && this._lastSearchResult) {
				// We rely on that _lastSearchResult has been updated before this function is called.
				const additionPerPart = this._partHeightTwips + this._spaceBetweenParts;

				for (let i = 0; i < rawRectangles.length; i++) {
					rawRectangles[i][1] += additionPerPart * this._lastSearchResult.part;
				}

				this._map._docLayer._preview._scrollViewToPartPosition(this._lastSearchResult.part);
				RenderManager.updateFileBasedView();
				setTimeout(function () {app.sectionContainer.requestReDraw();}, 100);
			}

			app.activeDocument.activeView.updateSelectionRawData(app.activeDocument.activeModes[0], this._selectedPart, rawRectangles);

			if (this._map._textInput._cursorHandler)
				this._map._textInput._cursorHandler.setShowSection(false); // User selected text, we remove the carret marker.

			if (window.L.Browser.clipboardApiAvailable) {
				// Just set the selection type, no fetch of the content.
				this._map._clip.setTextSelectionType('text');
			} else {
				// Trigger fetching the selection content, we already need to have
				// it locally by the time 'copy' is executed.
				if (this._selectionContentRequest) {
					clearTimeout(this._selectionContentRequest);
				}
				this._selectionContentRequest = setTimeout(window.L.bind(function () {
					app.socket.sendMessage('gettextselection mimetype=text/html,text/plain;charset=utf-8');}, this), 100);
			}

			if (this._map.contextToolbar)
				this._map.contextToolbar.showContextToolbar();
		}
		else {
			TextSelections.deactivate();
			app.activeDocument.activeView.clearTextSelection();
			this._selectedTextContent = '';
			if (this._map.contextToolbar)
				this._map.contextToolbar.hideContextToolbar();
			if (this._map._clip && this._map._clip._selectionType === 'complex')
				this._map._clip.clearSelection();
		}
	},

	_onTextViewSelectionMsg: function (textMsg) {
		const obj = JSON.parse(textMsg.substring('textviewselection:'.length + 1));
		const viewId = parseInt(obj.viewId);
		const viewMode = (obj.mode !== undefined) ? parseInt(obj.mode) : 0;

		// Ignore if viewid is same as ours or not in our db
		if (viewId === this._viewId || !this._map._viewInfo[viewId])
			return;

		// Get raw rectangles.
		const rawRectangles = this._getRawRectangles(obj.selection.trim());

		// The message names the part by its part identifier; the selection
		// data tracks parts by index.
		app.activeDocument.getView(viewId).updateSelectionRawData(viewMode, this.getIndexFromPart(obj.part), rawRectangles);

		this._saveMessageForReplay(textMsg, viewId);
	},

	_updateReferenceMarks: function() {
		this._clearReferences();

		if (!this._referencesAll)
			return;

		for (var i = 0; i < this._referencesAll.length; i++) {
			// Avoid doubled marks, add only marks for current sheet
			if (!this._references.hasMark(this._referencesAll[i].mark)
				&& this._selectedPart === this._referencesAll[i].part) {
				this._references.addMark(this._referencesAll[i].mark);
			}
		}
	},

	// Build the list of references from the marks array of a referencemarks payload. Each mark
	// becomes a CPolygon that fills the cell range with a translucent highlight. The selection
	// is the text span in the formula as "start;end;startPara;endPara".
	_marksToReferences: function (marks) {
		var references = [];

		for (var mark = 0; mark < marks.length; mark++) {
			var strTwips = marks[mark].rectangle.match(/\d+/g);
			var strColor = marks[mark].color;
			var part = parseInt(marks[mark].part);

			if (strTwips != null) {
				var rectangles = [];
				var rectangle = null;
				for (var i = 0; i < strTwips.length; i += 4) {
					var topLeftTwips = new cool.Point(parseInt(strTwips[i]), parseInt(strTwips[i + 1]));
					var offset = new cool.Point(parseInt(strTwips[i + 2]), parseInt(strTwips[i + 3]));
					var boundsTwips = this._convertToTileTwipsSheetArea(
						new cool.Bounds(topLeftTwips, topLeftTwips.add(offset)));
					rectangles.push([boundsTwips.getBottomLeft(), boundsTwips.getBottomRight(),
						boundsTwips.getTopLeft(), boundsTwips.getTopRight()]);
					if (!rectangle)
						rectangle = new cool.SimpleRectangle(boundsTwips.min.x, boundsTwips.min.y,
							boundsTwips.max.x - boundsTwips.min.x, boundsTwips.max.y - boundsTwips.min.y);
				}

				var docLayer = this;
				var pointSet = CPolyUtil.rectanglesToPointSet(rectangles, function (twipsPoint) {
					var corePxPt = docLayer._twipsToCorePixels(twipsPoint);
					corePxPt.round();
					return corePxPt;
				});
				var reference = new CPolygon(pointSet, {
					pointerEvents: 'none',
					fillColor: '#' + strColor,
					fillOpacity: 0.25,
					weight: 2 * app.dpiScale,
					opacity: 0.25});

				references.push({mark: reference, part: part, rectangle: rectangle,
					selection: marks[mark].selection || null,
					active: marks[mark].active === 'true',
					picked: marks[mark].picked === 'true',
					structured: marks[mark].structured === 'true'});
			}
		}

		return references;
	},

	isPickingFormulaReference: function () {
		if (!this._referencesAll)
			return false;

		for (var i = 0; i < this._referencesAll.length; i++) {
			if (this._referencesAll[i].picked)
				return true;
		}

		return false;
	},

	getReferencesOnSheet: function () {
		var references = [];
		if (!this._referencesAll)
			return references;

		for (var i = 0; i < this._referencesAll.length; i++) {
			var reference = this._referencesAll[i];
			if (reference.part !== this._selectedPart)
				continue;

			// Handles need text to select: a span in the formula, or the pick itself.
			if (reference.selection === null && !reference.picked)
				continue;

			// A structured reference has no corner to drag.
			if (reference.structured)
				continue;

			references.push({rectangle: reference.rectangle, selection: reference.selection,
				active: reference.active});
		}

		return references;
	},

	_onReferencesMsg: function (textMsg) {
		textMsg = textMsg.substr(textMsg.indexOf(' ') + 1);
		var marks = JSON.parse(textMsg);
		this._referencesAll = this._marksToReferences(marks.marks);
		this._updateReferenceMarks();
		if (this._map.formulabar)
			this._map.formulabar.setReferenceMarks(marks.marks);
		CellSelectionMarkers.update();
		TextSelections.refreshHandles();
	},

	_getStringPart: function (string) {
		var code = '';
		var i = 0;
		while (i < string.length) {
			if (string.charCodeAt(i) < 48 || string.charCodeAt(i) > 57) {
				code += string.charAt(i);
			}
			i++;
		}
		return code;
	},

	_getNumberPart: function (string) {
		var number = '';
		var i = 0;
		while (i < string.length) {
			if (string.charCodeAt(i) >= 48 && string.charCodeAt(i) <= 57) {
				number += string.charAt(i);
			}
			i++;
		}
		return parseInt(number);
	},

	_isWholeColumnSelected: function (cellAddress) {
		if (!cellAddress)
			cellAddress = document.querySelector('#addressInput input').value;

		var startEnd = cellAddress.split(':');
		if (startEnd.length === 1)
			return false; // Selection is not a range.

		var rangeStart = this._getNumberPart(startEnd[0]);
		if (rangeStart !== 1)
			return false; // Selection doesn't start at first row.

		var rangeEnd = this._getNumberPart(startEnd[1]);
		if (rangeEnd === app.calc.maxRowCount) // Last row's number.
			return true;
		else
			return false;
	},

	_isWholeRowSelected: function (cellAddress) {
		if (!cellAddress)
			cellAddress = document.querySelector('#addressInput input').value;

		var startEnd = cellAddress.split(':');
		if (startEnd.length === 1)
			return false; // Selection is not a range.

		var rangeStart = this._getStringPart(startEnd[0]);
		if (rangeStart !== 'A')
			return false; // Selection doesn't start at first column.

		var rangeEnd = this._getStringPart(startEnd[1]);
		if (this._columnLabelToNumber(rangeEnd) === app.calc.maxColumnCount) // Last column.
			return true;
		else
			return false;
	},

	// Converts a spreadsheet column label ('A', 'AA', 'XFD'...) to its 1-based number.
	_columnLabelToNumber: function (label) {
		var number = 0;
		for (var i = 0; i < label.length; i++)
			number = number * 26 + (label.charCodeAt(i) - 64); // 'A'.charCodeAt(0) === 65.
		return number;
	},

	_updateScrollOnCellSelection: function (oldSelection, newSelection) {
		if (!oldSelection)
			return;

		if (newSelection.equals(oldSelection.toArray()))
			return;

		// The view follows the moving end of a selection that the user extends from the keyboard.
		// A selection that core makes, for example the data range marked for a dialog, leaves
		// the view where it is.
		if (!this.lastPressExtendsSelection)
			return;

		// When user is scrolling the view, don't scroll to selection position.
		// We also don't scroll when reference marks are visible. They are visible only when user is scrolling via ScrollSection.
		const mouseControl = app.activeDocument && app.activeDocument.mouseControl;
		if (mouseControl && mouseControl.mouseDownSent)
			return;

		if (this._references && !this._references.empty())
			return;

		const viewedRectangle = app.activeDocument.activeLayout.viewedRectangle;
		const directionDownOrRight = (newSelection.pX2 !== oldSelection.pX2) || (newSelection.pY2 !== oldSelection.pY2);

		let needsScroll = false;
		let xVisible;
		let yVisible;

		if (directionDownOrRight) {
			xVisible = app.isXVisibleInTheDisplayedArea(newSelection.x2);
			yVisible = app.isYVisibleInTheDisplayedArea(newSelection.y2);
			needsScroll = !xVisible || !yVisible;
		}
		else {
			xVisible = app.isXVisibleInTheDisplayedArea(newSelection.x1);
			yVisible = app.isYVisibleInTheDisplayedArea(newSelection.y1);
			needsScroll = !xVisible || !yVisible;
		}

		if (needsScroll) {
			const spacingX = Math.abs(app.calc.cellCursor.rectangle.pWidth) / 4.0;
			const spacingY = Math.abs(app.calc.cellCursor.rectangle.pHeight) / 2.0;
			let scrollX = 0, scrollY = 0;

			if (directionDownOrRight) {
				if (!xVisible)
					scrollX = newSelection.pX2 - viewedRectangle.pX2 + spacingX;

				if (!yVisible)
					scrollY = newSelection.pY2 - viewedRectangle.pY2 + spacingY;
			}
			else {
				if (!xVisible)
					scrollX = newSelection.pX1 - viewedRectangle.pX1 - spacingX;

				if (!yVisible)
					scrollY = newSelection.pY1 - viewedRectangle.pY1 - spacingY;
			}

			// A whole row reaches the last column and a whole column reaches the last row, so
			// that edge is never in view. Scroll only along the other direction, which keeps
			// the view following the selection as whole rows or columns are added to it.
			const address = document.querySelector('#addressInput input').value;
			if (this._map.wholeRowSelected || this._isWholeRowSelected(address))
				scrollX = 0;
			if (this._map.wholeColumnSelected || this._isWholeColumnSelected(address))
				scrollY = 0;

			if (scrollX !== 0 || scrollY !== 0)
				app.activeDocument.activeLayout.scroll(scrollX, scrollY);
		}
	},

	_selectionEndHoldsCursor: function (textMsg) {
		return textMsg.includes(', cursor');
	},

	_onTextSelectionEndMsg: function (textMsg) {
		var rectangles = this._getTextSelectionRectangles(textMsg);

		if (rectangles.length) {
			var topLeftTwips = rectangles[0].getTopLeft();
			var bottomRightTwips = rectangles[0].getBottomRight();
			TextSelections.setEndRectangle(new cool.SimpleRectangle(topLeftTwips.x, topLeftTwips.y, (bottomRightTwips.x - topLeftTwips.x), (bottomRightTwips.y - topLeftTwips.y)), this._selectionEndHoldsCursor(textMsg));
		}
		else
			TextSelections.setEndRectangle(null);
	},

	_onTextSelectionStartMsg: function (textMsg) {
		var rectangles = this._getTextSelectionRectangles(textMsg);

		if (rectangles.length) {
			var topLeftTwips = rectangles[0].getTopLeft();
			var bottomRightTwips = rectangles[0].getBottomRight();
			TextSelections.setStartRectangle(new cool.SimpleRectangle(topLeftTwips.x, topLeftTwips.y, (bottomRightTwips.x - topLeftTwips.x), (bottomRightTwips.y - topLeftTwips.y)), this._selectionEndHoldsCursor(textMsg));
		}
		else
			TextSelections.setStartRectangle(null);
	},

	_refreshRowColumnHeaders: function () {
		if (app.sectionContainer.doesSectionExist(app.CSections.RowHeader.name))
			app.sectionContainer.getSectionWithName(app.CSections.RowHeader.name)._updateCanvas();
		if (app.sectionContainer.doesSectionExist(app.CSections.ColumnHeader.name))
			app.sectionContainer.getSectionWithName(app.CSections.ColumnHeader.name)._updateCanvas();
	},

	_onCellSelectionAreaMsg(textMsg) {
		if (LocalCellCursor.isStale(this._readInputSequenceToken(textMsg)))
			return;

		textMsg = this._stripInputSequence(textMsg);
		var strTwips = textMsg.match(/\d+/g);
		// a report of table cells asked before the newest is passed over
		if (ClassicTableContext.outdatedCellReport(
			strTwips ? strTwips.slice(0, 4).map(function (value) { return parseInt(value); }) : null))
			return;
		if (strTwips == null) {
			this._setCellSelectionArea(null);
			return;
		}

		var topLeftTwips = new cool.Point(parseInt(strTwips[0]), parseInt(strTwips[1]));
		var offset = new cool.Point(parseInt(strTwips[2]), parseInt(strTwips[3]));
		var bottomRightTwips = topLeftTwips.add(offset);
		var boundsTwips = this._convertToTileTwipsSheetArea(new cool.Bounds(topLeftTwips, bottomRightTwips));
		const adjustedTwipsWidth = boundsTwips.max.x - boundsTwips.min.x;
		const adjustedTwipsHeight = boundsTwips.max.y - boundsTwips.min.y;
		const area = new cool.SimpleRectangle(boundsTwips.min.x, boundsTwips.min.y, adjustedTwipsWidth, adjustedTwipsHeight);
		this._setCellSelectionArea(area);
	},

	/**
	 * Set the bounding box of the cell selection, in tile twips, or clear it
	 * for null.
	 */
	_setCellSelectionArea(area) {
		var cellfillMarkerSection = app.sectionContainer.getSectionWithName(app.CSections.CellFillMarker.name);
		if (area) {
			var oldSelection = this._cellSelectionArea ? this._cellSelectionArea.clone(): null;
			this._cellSelectionArea = area;

			if (cellfillMarkerSection)
				cellfillMarkerSection.calculatePositionViaCellSelection([this._cellSelectionArea.pX2, this._cellSelectionArea.pY2]);

			this._updateScrollOnCellSelection(oldSelection, this._cellSelectionArea);

			CellSelectionMarkers.update();
		} else {
			this._cellSelectionArea = null;
			if (cellfillMarkerSection)
				cellfillMarkerSection.calculatePositionViaCellSelection(null);
			this._cellSelections = Array(0);
			this._map.wholeColumnSelected = false; // Message related to whole column/row selection should be on the way, we should update the variables now.
			this._map.wholeRowSelected = false;
			if (this._refreshRowColumnHeaders)
				this._refreshRowColumnHeaders();
		}
	},

	_onCellAutoFillAreaMsg(textMsg) {
		if (LocalCellCursor.isStale(this._readInputSequenceToken(textMsg)))
			return;

		textMsg = this._stripInputSequence(textMsg);
		var strTwips = textMsg.match(/\d+/g);
		if (strTwips != null && this._map.isEditMode()) {
			var topLeftTwips = new cool.Point(parseInt(strTwips[0]), parseInt(strTwips[1]));
			var offset = new cool.Point(parseInt(strTwips[2]), parseInt(strTwips[3]));

			var topLeftPixels = this._twipsToCorePixels(topLeftTwips);
			var offsetPixels = this._twipsToCorePixels(offset);
			this._cellAutoFillAreaPixels = app.LOUtil.createRectangle(topLeftPixels.x, topLeftPixels.y, offsetPixels.x, offsetPixels.y);
		}
		else {
			this._cellAutoFillAreaPixels = null;
		}
	},

	_onDialogPaintMsg: function(textMsg, img) {
		var command = app.socket.parseServerCmd(textMsg);

		// app.socket.sendMessage('DEBUG _onDialogPaintMsg: hash=' + command.hash + ' img=' + typeof(img) + (typeof(img) == 'string' ? (' (length:' + img.length + ':"' + img.substring(0, 30) + (img.length > 30 ? '...' : '') + '")') : '') + ', cache size ' + this._pngCache.length);
		if (command.nopng) {
			var found = false;
			for (var i = 0; i < this._pngCache.length; i++) {
				if (this._pngCache[i].hash == command.hash) {
					found = true;
					// app.socket.sendMessage('DEBUG - Found in cache');
					img = this._pngCache[i].img;
					// Remove item (and add it below at the start of the array)
					this._pngCache.splice(i, 1);
					break;
				}
			}
			if (!found) {
				var message = 'windowpaint: message assumed PNG for hash ' + command.hash
				    + ' is cached here in the client but not found';
				if (window.L.Browser.cypressTest)
					throw new Error(message);
				app.socket.sendMessage('ERROR ' + message);
				// Not sure what to do. Ask the server to re-send the windowpaint: message but this time including the PNG?
			}
		} else {
			// Sanity check: If we get a PNG it should be for a hash that we don't have cached
			for (i = 0; i < this._pngCache.length; i++) {
				if (this._pngCache[i].hash == command.hash) {
					message = 'windowpaint: message included PNG for hash ' + command.hash
					    + ' even if it was already cached here in the client';
					if (window.L.Browser.cypressTest)
						throw new Error(message);
					app.socket.sendMessage('ERROR ' + message);
					// Remove the extra copy, code below will add it at the start of the array
					this._pngCache.splice(i, 1);
					break;
				}
			}
		}

		// If cache is max size, drop the last element
		if (this._pngCache.length == app.socket.TunnelledDialogImageCacheSize) {
			// app.socket.sendMessage('DEBUG - Dropping last cache element');
			this._pngCache.pop();
		}

		// Add element to cache
		this._pngCache.unshift({hash: command.hash, img:img});

		// app.socket.sendMessage('DEBUG - Cache size now ' + this._pngCache.length);

		this._map.fire('windowpaint', {
			id: command.id,
			img: img,
			width: command.width,
			height: command.height,
			rectangle: command.rectangle,
			hash: command.hash
		});
	},

	_onDialogMsg: function(textMsg) {
		textMsg = textMsg.substring('window: '.length);
		var dialogMsg = JSON.parse(textMsg);
		// e.type refers to signal type
		dialogMsg.winType = dialogMsg.type;
		this._map.fire('window', dialogMsg);
	},

	_mapOnError: function (e) {
		if (e.msg && this._map.isEditMode() && e.critical !== false) {
			this._map.setPermission('view');
		}
	},

	_clearSelections: function (calledFromSetPartHandler) {
		// hide the cursor if not editable
		this._onUpdateCursor(calledFromSetPartHandler);
		// hide the text selection
		app.activeDocument.activeView.clearTextSelection();
		// hide the ole selection
		this._oleCSelections.clear();

		this._onUpdateCellCursor();
		if (this._map._clip)
			this._map._clip.clearSelection();
		else
			this._selectedTextContent = '';
	},

	_clearReferences: function () {
		this._references.clear();
	},

	_resetReferencesMarks: function (type) {
		this._clearReferences();

        if (type === undefined)
		    this._referencesAll = [];
        else if (type === 'focuscell')
            this._referencesAll = this._referencesAll.filter(function(e) { return e.type !== 'focuscell' });

		this._updateReferenceMarks();
		CellSelectionMarkers.update();
		TextSelections.refreshHandles();
	},

	// A mouse drag is under way in the document, and it has selected text.
	_isSelectingWithMouse: function () {
		const mouseControl = app.activeDocument && app.activeDocument.mouseControl;
		return !!mouseControl && mouseControl.startedDocumentDrag() && TextSelections.isActive();
	},

	_postMouseEvent: function(type, x, y, count, buttons, modifier, tickets = []) {
		if (!this._map._docLoaded)
			return;

		if (type === 'buttondown')
			ClassicTableContext.noteInputSent();

		if (this._map.calcInputBarHasFocus() && type === 'move') {
			// When the Formula-bar has the focus, sending
			// mouse move with the document coordinates
			// hides the cursor (lost focus?). This is clearly
			// a bug in Core, but we need to work around it
			// until fixed. Just don't send mouse move.
			return;
		}

		if (this.isCalc() && buttons === app.LOButtons.left)
			this._mousePressedDuringCellEdit = app.file.textCursor.visible;

		const verticalOffset = this.getFiledBasedViewVerticalOffset();
		if (verticalOffset) {
			y -= verticalOffset;
		}

		if (this._map.contextToolbar)
			this._map.contextToolbar.setLastInputEventType({input: "mouse", type: type});

		// A click moves the caret, so it is numbered like a keystroke. The caret update
		// after it then reports the click, not an earlier keystroke. A move with no button
		// down can overtake waiting text, so it is not numbered. The tickets get the number of
		// the message.
		const message = 'mouse type=' + type +
				' x=' + x + ' y=' + y + ' count=' + count +
				' buttons=' + buttons + ' modifier=' + modifier;
		const hover = type === 'move' && buttons === 0;
		app.socket.sendMessage(hover ? message : cool.InputSequence.stamp(message, tickets));


		const tempPageLinks = this._map['stateChangeHandler'].getItemValue('PageLinks');
		const thereArePageLinks =  tempPageLinks && tempPageLinks.length > 0;
		if (type === 'buttonup' && thereArePageLinks) {
			URLPopUpSection.closeURLPopUp();
			for (const link of this._map['stateChangeHandler'].getItemValue('PageLinks')) {
				if (link.rectangle.containsPoint([x, y])) {
					URLPopUpSection.showURLPopUP(link.uri, new cool.SimplePoint(x, y + this.getFiledBasedViewVerticalOffset()), undefined, /*linkIsClientSide:*/true);
				}
			}
		}

		if (type === 'move' && thereArePageLinks) {
			let overLink = false;
			for (const link of tempPageLinks) {
				if (link.rectangle.containsPoint([x, y])) {
					overLink = true;
					break;
				}
			}
			const canvas = document.getElementById('document-canvas');
			if (overLink) {
				if (canvas && canvas.style.cursor !== 'pointer')
					canvas.style.cursor = 'pointer';
			} else if (canvas && canvas.style.cursor === 'pointer') {
				canvas.style.cursor = '';
			}
		}

		if (type === 'buttondown')
			this._clearSearchResults();

		if (this._map && this._map._docLayer && (type === 'buttondown' || type === 'buttonup') && !window.mode.isInteractivePreview())
			this._map.userList.followUser(this._map._docLayer._getViewId(), false);
	},

	// If viewing multi-page PDF files, get the twips offset of the current part. This is
	// needed, because core has multiple draw pages in such a case, but we have just one canvas.
	getFiledBasedViewVerticalOffset: function() {
		if (!app.file.fileBasedView) {
			return;
		}

		const additionPerPart = this._partHeightTwips + this._spaceBetweenParts;
		const verticalOffset = additionPerPart * this._selectedPart;

		return verticalOffset;
	},

	// If viewing multi-page PDF files, no precise tracking of invalidations is implemented yet,
	// so this allows requesting new tiles when we know a viewed PDF changes for some special
	// reason.
	requestNewFiledBasedViewTiles: function() {
		if (!app.file.fileBasedView) {
			return;
		}

		this._requestNewTiles();
		RenderManager.redraw();
	},

	// Given a character code and a UNO keycode, send a "key" message to coolwsd.
	//
	// "type" is either "input" for key presses (akin to the DOM "keypress"
	// / "beforeinput" events) and "up" for key releases (akin to the DOM
	// "keyup" event).
	//
	// PageUp/PageDown and select column & row are handled as special cases for spreadsheets - in
	// addition of sending messages to coolwsd, they move the cell cursor around.
	postKeyboardEvent: function(type, charCode, unoKeyCode) {
		if (!this._map._docLoaded)
			return;

		if (type === 'input')
			ClassicTableContext.noteInputSent();

		this._mousePressedDuringCellEdit = false;

		if (window.L.Browser.mac) {
			// Map Mac standard shortcuts to the LO shortcuts for the corresponding
			// functions when possible. Note that the Cmd modifier comes here as CTRL.

			// Cmd+UpArrow -> Ctrl+Home
			if (unoKeyCode == UNOKey.UP + app.UNOModifier.CTRL)
				unoKeyCode = UNOKey.HOME + app.UNOModifier.CTRL;
			// Cmd+Shift+UpArrow -> Ctrl+Shift+Home (select to start of document)
			else if (unoKeyCode == UNOKey.UP + app.UNOModifier.CTRL + app.UNOModifier.SHIFT)
				unoKeyCode = UNOKey.HOME + app.UNOModifier.CTRL + app.UNOModifier.SHIFT;
			// Cmd+DownArrow -> Ctrl+End
			else if (unoKeyCode == UNOKey.DOWN + app.UNOModifier.CTRL)
				unoKeyCode = UNOKey.END + app.UNOModifier.CTRL;
			// Cmd+Shift+DownArrow -> Ctrl+Shift+End (select to end of document)
			else if (unoKeyCode == UNOKey.DOWN + app.UNOModifier.CTRL + app.UNOModifier.SHIFT)
				unoKeyCode = UNOKey.END + app.UNOModifier.CTRL + app.UNOModifier.SHIFT;
			// Cmd+LeftArrow -> Home
			else if (unoKeyCode == UNOKey.LEFT + app.UNOModifier.CTRL)
				unoKeyCode = UNOKey.HOME;
			// Cmd+Shift+LeftArrow -> Shift+Home (select to start of line, not word by word)
			else if (unoKeyCode == UNOKey.LEFT + app.UNOModifier.CTRL + app.UNOModifier.SHIFT)
				unoKeyCode = UNOKey.HOME + app.UNOModifier.SHIFT;
			// Cmd+RightArrow -> End
			else if (unoKeyCode == UNOKey.RIGHT + app.UNOModifier.CTRL)
				unoKeyCode = UNOKey.END;
			// Cmd+Shift+RightArrow -> Shift+End (select to end of line, not word by word)
			else if (unoKeyCode == UNOKey.RIGHT + app.UNOModifier.CTRL + app.UNOModifier.SHIFT)
				unoKeyCode = UNOKey.END + app.UNOModifier.SHIFT;
			// Option+LeftArrow -> Ctrl+LeftArrow
			else if (unoKeyCode == UNOKey.LEFT + app.UNOModifier.ALT)
				unoKeyCode = UNOKey.LEFT + app.UNOModifier.CTRL;
			// Option+Shift+LeftArrow -> Ctrl+Shift+LeftArrow (select the previous word)
			else if (unoKeyCode == UNOKey.LEFT + app.UNOModifier.ALT + app.UNOModifier.SHIFT)
				unoKeyCode = UNOKey.LEFT + app.UNOModifier.CTRL + app.UNOModifier.SHIFT;
			// Option+RightArrow -> Ctrl+RightArrow (Not entirely equivalent, should go
			// to end of word (or next), LO goes to beginning of next word.)
			else if (unoKeyCode == UNOKey.RIGHT + app.UNOModifier.ALT)
				unoKeyCode = UNOKey.RIGHT + app.UNOModifier.CTRL;
			// Option+Shift+RightArrow -> Ctrl+Shift+RightArrow (select the next word)
			else if (unoKeyCode == UNOKey.RIGHT + app.UNOModifier.ALT + app.UNOModifier.SHIFT)
				unoKeyCode = UNOKey.RIGHT + app.UNOModifier.CTRL + app.UNOModifier.SHIFT;
		}

		// Ctrl+Home asks to see the top of the whole sheet, so remember to scroll the
		// pane below a frozen row/column back to its start once the cursor gets there,
		// even though that pane's own view already contains A1's cell address.
		if (this.isCalc() && type === 'input' && unoKeyCode === UNOKey.HOME + app.UNOModifier.CTRL)
			this._scrollFreePaneToTopOnA1 = true;

		var completeEvent = app.socket.createCompleteTraceEvent('L.TileSectionManager.postKeyboardEvent', { type: type, charCode: charCode });

		if (this._map.contextToolbar)
			this._map.contextToolbar.setLastInputEventType({input: "key", type: type});
		var winId = this._map.getWinId();
		if (
			this.isCalc() &&
			type === 'input' &&
			winId === 0
		) {
			if (unoKeyCode === UNOKey.SPACE + app.UNOModifier.CTRL) { // Select whole column.
				this._map.wholeColumnSelected = true;
			}
			else if (unoKeyCode === UNOKey.SPACE + app.UNOModifier.SHIFT) { // Select whole row.
				this._map.wholeRowSelected = true;
			}
		}

		if (winId === 0) {
			app.socket.sendMessage(
				cool.InputSequence.stamp(
					'key' +
					' type=' + type +
					' char=' + charCode +
					' key=' + unoKeyCode
				) + '\n'
			);
			// read after sending, as a caret moved ahead can take the number on the way out
			if (this._map._textInput.noteKeySequence)
				this._map._textInput.noteKeySequence(unoKeyCode, app.file.inputSequence, type);
		} else {
			app.socket.sendMessage(
				'windowkey id=' + winId +
				' type=' + type +
				' char=' + charCode +
				' key=' + unoKeyCode +
				'\n'
			);
		}
		if (completeEvent)
			completeEvent.finish();
	},

	_postSelectTextEvent: function(type, x, y) {
		app.socket.sendMessage('selecttext type=' + type +
				' x=' + x + ' y=' + y);
	},

	_onZoomStart: function () {
		this._isZooming = true;
	},


	_onZoomEnd: function () {
		this._isZooming = false;
		app.sectionContainer.setPostZoomReplay(true);
		if (!this.isCalc())
			this._replayPrintTwipsMsgs(false);
		app.sectionContainer.setPostZoomReplay(false);
		this._onUpdateCursor(null, true);
		TextCursorSection.updateVisibilities();
	},

	_updateCursorPos: function () {
		if (!this._cursorMarker) {
			this._cursorMarker = new Cursor(app.file.textCursor.rectangle.clone(), this._map, { blink: true });
		} else {
			this._cursorMarker.setRectangle(app.file.textCursor.rectangle.clone());
		}
	},

	// The next caret update of this view, within two seconds, comes from a followed link, and the
	// view scrolls to the caret even when the caret is already at the target.
	followNextCursorJump: function() {
		this._followCursorJumpUntil = performance.now() + 2000;
	},

	goToTarget: function(target) {
		var command = {
			'Name': {
				type: 'string',
				value: 'URL'
			},
			'URL': {
				type: 'string',
				value: '#' + target
			}
		};

		this._map.sendUnoCommand('.uno:OpenHyperlink', command);
	},

	_allowViewJump: function() {
		return (!this._map._clip || this._map._clip._selectionType !== 'complex');
	},

	// The followed view id may arrive as a string from the integrator, so compare numbers.
	_viewFollowsOwnCursor: function() {
		return app.isFollowingUser() &&
			parseInt(app.getFollowedViewId()) === parseInt(this._viewId);
	},

	// Scrolls the view to selected position
	scrollToPos: function(pos) {
		// The multipage layout arranges pages in a grid and its scrollTo() takes a
		// document point, locates the page containing it and brings that page into
		// view. Pass the document point straight to the layout.
		if (pos instanceof cool.SimplePoint &&
			app.activeDocument.activeLayout.type === 'ViewLayoutMultiPage') {
			app.activeDocument.activeLayout.scrollTo(pos.pX, pos.pY);
			return;
		}

		var center;
		if (pos instanceof cool.SimplePoint)
			// twips -> CSS pixels directly. This used to round-trip through the
			// CRS as project(_twipsToIntern(pos)), which cancels out.
			center = this._twipsToCssPixels({ x: pos.x, y: pos.y });
		else
			center = app.activeDocument.project(pos); // intern (CRS) point

		let needsXScroll = false;
		let needsYScroll = false;
		const CSSPixelsToTwips = app.dpiScale * app.pixelsToTwips;

		// If x coordinate is already within visible area, we won't scroll to that direction.
		if (app.isXVisibleInTheDisplayedArea(Math.round(center.x * CSSPixelsToTwips)))
			center.x = app.activeDocument.activeLayout.viewedRectangle.cX1;
		else {
			center.x -= app.activeDocument.activeLayout.frameSize.cX / 2;
			center.x = Math.round(center.x < 0 ? 0 : center.x);
			needsXScroll = true;
		}

		// If y coordinate is already within visible area, we won't scroll to that direction.
		const controlYDown = center.y + (app.file.textCursor.visible ? app.file.textCursor.rectangle.cHeight :
			(app.calc.cellCursor.visible ? app.calc.cellCursor.rectangle.cHeight : 0));

		const controlYUp = center.y - (app.file.textCursor.visible ? app.file.textCursor.rectangle.cHeight :
			(app.calc.cellCursor.visible ? app.calc.cellCursor.rectangle.cHeight : 0));

		if (app.isYVisibleInTheDisplayedArea(Math.round(controlYDown * CSSPixelsToTwips)) && app.isYVisibleInTheDisplayedArea(Math.round(controlYUp * CSSPixelsToTwips)))
			center.y = app.activeDocument.activeLayout.viewedRectangle.cY1;
		else {
			center.y -= app.activeDocument.activeLayout.frameSize.cY / 2;
			center.y = Math.round(center.y < 0 ? 0 : center.y);
			needsYScroll = true;
		}

		if (needsXScroll || needsYScroll) {
			const section = app.sectionContainer.getSectionWithName(app.CSections.Scroll.name);
			if (section) {
				section.onScrollTo({x: center.x * app.dpiScale, y: center.y * app.dpiScale});
			}
		}
	},

	// Scroll the view by an amount given by a simplePoint. The scroll is counted in core
	// pixels, which is what the point holds in pX and pY.
	scrollByPoint: function(offset) {
		this._map.fire('scrollby', {x: offset.pX, y: offset.pY});
	},

	// Update cursor layer (blinking cursor).
	_onUpdateCursor: function (scroll, zoom, keepCaretPositionRelativeToScreen) {

		if (this._map.ignoreCursorUpdate()) {
			return;
		}

		// While a reconnect view restore is pending, scroll straight to the
		// saved offset and clear the pending state. The multipage layout's
		// scrollTo expects a document point, not a viewport top-left, so there
		// the normal cursor path below runs instead.
		if (this._restoringViewScroll && this._savedScrollPos &&
			app.activeDocument.activeLayout.type !== 'ViewLayoutMultiPage') {
			app.activeDocument.activeLayout.scrollTo(this._savedScrollPos.pX1, this._savedScrollPos.pY1);
			this._restoringViewScroll = false;
			this._savedScrollPos = null;
			this._updateCursorAndOverlay();
			TextCursorSection.updateVisibilities();
			return;
		}

		if (!app.file.textCursor.visible && !GraphicSelection.hasActiveSelection()) {
			this._updateCursorAndOverlay();
			TextCursorSection.updateVisibilities();
			return;
		}

		if (!zoom
		&& scroll !== false
		&& (app.file.textCursor.visible || GraphicSelection.hasActiveSelection())
		// Do not center view in Calc if no new cursor coordinates have arrived yet.
		// ie, 'invalidatecursor' has not arrived after 'cursorvisible' yet.
		&& (!this.isCalc() || (this._lastVisibleCursorRef && !this._lastVisibleCursorRef.equals(app.file.textCursor.rectangle.toArray())))
		&& this._allowViewJump()) {

			// Cursor invalidation should take most precedence among all the scrolling to follow the cursor
			// so here we disregard all the pending scrolling
			app.sectionContainer.getSectionWithName(app.CSections.Scroll.name).pendingScrollEvent = null;
			var correctedCursor = app.file.textCursor.rectangle.clone();

			if (this.isWriter()) {
				// For Writer documents, disallow scrolling to cursor outside of the page (horizontally)
				// Use document dimensions to approximate page width
				correctedCursor.x1 = clamp(correctedCursor.x1, 0, app.activeDocument.activeLayout.viewSize.x);
				correctedCursor.x2 = clamp(correctedCursor.x2, 0, app.activeDocument.activeLayout.viewSize.x);
			}

			if (!app.isPointVisibleInTheDisplayedArea(new cool.SimplePoint(correctedCursor.x1, correctedCursor.y1).toArray()) ||
				!app.isPointVisibleInTheDisplayedArea(new cool.SimplePoint(correctedCursor.x2, correctedCursor.y2).toArray())) {
				if (this._viewFollowsOwnCursor() &&
					!this._map.calcInputBarHasFocus()) {
					this.scrollToPos(new cool.SimplePoint(correctedCursor.x1, correctedCursor.y1));
				}
			}
		}
		else if (keepCaretPositionRelativeToScreen) {
			// Another view's edit reflowed the text and moved our cursor. Keep the
			// caret at the same spot on screen by scrolling the view by the same
			// amount the caret moved, so the content the user is reading stays put.
			var y = app.file.textCursor.rectangle.pY1 - this._cursorPreviousPositionCorePixels.pY1;
			if (y) {
				app.sectionContainer.getSectionWithName(app.CSections.Scroll.name).scrollVerticalWithOffset(y);
			}
		}

		this._updateCursorAndOverlay();

		TextCursorSection.updateVisibilities();
	},

	// enable or disable blinking cursor and the cursor overlay depending on
	// the state of the document (if the flags are set)
	_updateCursorAndOverlay: function (/*update*/) {
		if (app.file.textCursor.visible   // only when COKit has told us it is ok
			&& this._map.editorHasFocus()   // not when document is not focused
			&& !this._map.isSearching()  	// not when searching within the doc
			&& !this._isZooming             // not when zooming
			&& this._map._permission !== 'readonly' // not when we don't have permission to edit
		) {
			this._updateCursorPos();

			var scrollSection = app.sectionContainer.getSectionWithName(app.CSections.Scroll.name);
			if (!scrollSection.sectionProperties.mouseIsOnVerticalScrollBar && !scrollSection.sectionProperties.mouseIsOnHorizontalScrollBar) {
				this._map._textInput.showCursor();
			}

			var hasMobileWizardOpened = this._map.uiManager.mobileWizard ? this._map.uiManager.mobileWizard.isOpen() : false;
			var hasIframeModalOpened = $('.iframe-dialog-modal').is(':visible');
			// Don't show the keyboard when the Wizard is visible, or when we have just been in a zoom
			if (!window.mobileWizard && !window.pageMobileWizard &&
				!window.insertionMobileWizard && !hasMobileWizardOpened &&
				!JSDialog.IsAnyInputFocused() && !hasIframeModalOpened && !app.sectionContainer.isPostZoomReplay()) {
				// If the user is editing, show the keyboard, but don't change
				// anything if nothing is changed.

				// We will focus map if no comment is being edited (writer only for now).
				if (this.isWriter()) {
					var section = app.sectionContainer.getSectionWithName(app.CSections.CommentList.name);
					if (!section || !section.sectionProperties.selectedComment || !section.sectionProperties.selectedComment.isEdit())
						this._map.focus(this._map._textInput.takeKeyboardRequest() ? true : undefined);
				}
				else
					this._map.focus(this._map._textInput.takeKeyboardRequest() ? true : undefined);
			}
		} else {
			this._map._textInput.hideCursor();
			// Maintain input if a dialog or search-box has the focus.
			if (this._map.editorHasFocus() && !this._map.uiManager.isAnyDialogOpen() && !this._map.isSearching()
				&& !JSDialog.IsAnyInputFocused() && (this._map._docLayer._preview && !this._map._docLayer._preview.partsFocused))
				this._map.focus(false);
		}

		if (app.map._textInput && app.activeDocument)
			app.map._textInput.update();

		// when first time we updated the cursor - document is loaded
		// let's move cursor to the target
		if (this._map.options.docTarget !== '') {
			this.goToTarget(this._map.options.docTarget);
			this._map.options.docTarget = '';
		}
	},

	// Jump to view of user with given *viewId*
	goToOtherUserView: function(viewId) {
		const graphicSection = OtherViewGraphicSelectionSection.getViewSection(viewId);

		// The part is -1 when the other view is on a page this view does not list, such as the
		// handout page, so this view stays where it is.
		const part = graphicSection ? graphicSection.getPartIndex() : -1;
		if (part >= 0) {
			if (this._selectedPart !== part) {
				this._map.deselectAll();
				this._map.setPart(part);
			}
			graphicSection.goToSection();
		}
	},

	goToViewCursor: function(viewId) {
		if (viewId === this._viewId) {
			this._onUpdateCursor();
			return;
		}

		const section = TextCursorSection.getViewCursorSection(viewId);

		if (section) {
			// The part is -1 when the other view is on a page this view does not list, such as
			// the handout page, so this view stays on its own part.
			const part = section.getPartIndex();
			if ((this.isImpress() || this.isDraw()) && part >= 0 && this._selectedPart !== part) {
				this._map.deselectAll();
				this._map.setPart(part);
			}

			if (section.showSection) {
				section.goToSection();
				app.definitions.cursorHeaderSection.showCursorHeader(viewId);
			}
		}
	},

	eachView: function (views, method, context, item) {
		for (var key in views) {
			method.call(context, item ? views[key] : key);
		}
	},

	// TODO: used only in calc: move to CalcTileLayer
	_onUpdateCellCursor: function (scrollToCursor, sameAddress) {
		CellSelectionMarkers.update();

		if (app.calc.cellCursor.visible) {
			if (scrollToCursor &&
			    !this._map.calcInputBarHasFocus()) {
				this._scrollCellCursorIntoView();

				this._prevCellCursorAddress = app.calc.cellCursor.address.clone();
			}

			this._addCellDropDownArrow();

			var focusOutOfDocument = document.activeElement === document.body;
			var dontFocusDocument = JSDialog.IsAnyInputFocused() || focusOutOfDocument;
			var dontStealFocus = sameAddress && this._map.calcInputBarHasFocus();
			dontFocusDocument = dontFocusDocument || dontStealFocus;

			// when the cell cursor is moving, the user is in the document,
			// and the focus should leave the cell input bar
			// exception: when dialog opened don't focus the document
			if (!dontFocusDocument)
				this._map.fire('editorgotfocus');
		}

		this._removeCellDropDownArrow();
		URLPopUpSection.closeURLPopUp();
	},

	_onValidityListButtonMsg: function(textMsg) {
		var strXY = textMsg.match(/\d+/g);
		var validatedCellAddress = new cool.SimplePoint(parseInt(strXY[0]), parseInt(strXY[1])); // Cell address of the validity list.
		var show = parseInt(strXY[2]) === 1;
		if (show) {
			if (this._validatedCellAddress && !validatedCellAddress.equals(this._validatedCellAddress.toArray())) {
				this._validatedCellAddress = null;
				this._removeCellDropDownArrow();
			}
			this._validatedCellAddress = validatedCellAddress;
			this._addCellDropDownArrow();
		}
		else if (this._validatedCellAddress && validatedCellAddress.equals(this._validatedCellAddress.toArray())) {
			this._validatedCellAddress = null;
			this._removeCellDropDownArrow();
		}
	},

	_onValidityInputHelpMsg: function(textMsg) {
		app.definitions.validityInputHelpSection.removeValidityInputHelp();
		app.definitions.validityInputHelpSection.showValidityInputHelp(textMsg, new cool.SimplePoint(app.calc.cellCursor.rectangle.x2, app.calc.cellCursor.rectangle.y1));
	},

	_addCellDropDownArrow: function () {
		if (this._validatedCellAddress && app.calc.cellCursor.visible && this._validatedCellAddress.equals(app.calc.cellCursor.address.toArray())) {
			let position;
			if (this.sheetGeometry) {
				position = this.sheetGeometry.getCellRect(this._validatedCellAddress.x, this._validatedCellAddress.y);
				position = new cool.SimplePoint(app.calc.cellCursor.rectangle.x2, (position.max.y - CalcValidityDropDown.dropDownArrowSize * app.dpiScale) * app.pixelsToTwips);
			}
			else
				position = new cool.SimplePoint(app.calc.cellCursor.rectangle.x2, app.calc.cellCursor.rectangle.y2 - CalcValidityDropDown.dropDownArrowSize * app.dpiScale * app.pixelsToTwips);

			if (!app.sectionContainer.getSectionWithName(app.CSections.CalcValidityDropDown.name)) {
				let dropDownSection = new CalcValidityDropDown(position);
				app.sectionContainer.addSection(dropDownSection);
			}
			else {
				app.sectionContainer.getSectionWithName(app.CSections.CalcValidityDropDown.name).setPosition(position.pX, position.pY);
			}
		}
	},

	_removeCellDropDownArrow: function () {
		if (!this._validatedCellAddress)
			app.sectionContainer.removeSection(app.CSections.CalcValidityDropDown.name);
	},

	_removeSelection: function() {
		this._selectedTextContent = '';
		app.activeDocument.activeView.clearTextSelection();
	},

	// The point is in physical pixels relative to the web view; dividing by the device pixel
	// ratio gives the position in the page. The click carries no modifier: a Ctrl held for the
	// drag would make it a Ctrl+click, which leaves the caret where it is.
	_moveCursorToDropPoint: function (x, y) {
		const scale = window.devicePixelRatio || 1;
		const canvasRectangle = app.sectionContainer.getCanvasBoundingClientRect();
		const documentAnchor = app.sectionContainer.getDocumentAnchor();
		// The mouse control section starts at the document anchor, so subtract it to get the
		// point in that section's own coordinates.
		const point = cool.SimplePoint.fromCorePixels([
			(x / scale - canvasRectangle.left) * app.dpiScale - documentAnchor[0],
			(y / scale - canvasRectangle.top) * app.dpiScale - documentAnchor[1]]);
		app.activeDocument.mouseControl.moveCursorToPoint(point, 0);
	},

	// Insert a file that the app received as a drag and drop from the desktop, at the point where it
	// was dropped. The bytes arrive base64-encoded, as the bridge from the app carries strings only.
	// A negative point means the file was dropped on the window frame rather than on the document,
	// and the file then goes in where the cursor already is.
	insertDroppedFile: function (name, mimetype, base64Data, x, y) {
		if (!this._map._clip)
			return;

		if (x >= 0 && y >= 0)
			this._moveCursorToDropPoint(x, y);

		const bytes = Uint8Array.from(window.atob(base64Data), (c) => c.charCodeAt(0));
		this._map._clip._asyncReadPasteFile(new File([bytes], name, { type: mimetype }));
	},

	// Insert files dropped from the desktop at the drop point. The list is a text/uri-list,
	// base64-encoded as the bridge from the app carries strings only; the kit inserts it in one
	// undo step.
	insertDroppedFiles: function (x, y, base64UriList) {
		if (this._map.isReadOnlyMode())
			return;

		if (x >= 0 && y >= 0)
			this._moveCursorToDropPoint(x, y);

		app.socket.sendMessage('insertfilelist\n' + window.atob(base64UriList));
	},

	recalculateZoomOnResize: function() {
		const isWriterSinglePageView = this.isWriter() && !this._isMultiPageView();
		if (isWriterSinglePageView || this.isImpress())
			this._invalidateZoomFirstFit = true;
	},

	_getWriterDefaultZoom: function() {
		const ZOOM_LEVEL_20 = 1;
		const ZOOM_LEVEL_400 = 18;
		const ZOOM_LEVEL_100 = 10;

		let defaultZoom = parseInt(window.prefs.get('defaultZoom'));
		defaultZoom = isNaN(defaultZoom) ? ZOOM_LEVEL_100 : defaultZoom + 1;
		if (ZOOM_LEVEL_20 <= defaultZoom && defaultZoom <= ZOOM_LEVEL_400) {
			return defaultZoom;
		} else {
			return ZOOM_LEVEL_100;
		}
	},

	_getMaxZoom: function() {
		if (this.isImpress())
			return 13; /* 170% */
		if (this.isWriter())
			return 13; /* 170% */

		if (!window.mode.isInteractivePreview()) {
			// In the interactive preview it is called to set the proper size for Draw
			// as well.
			window.app.console.error('_getMaxZoom should only be called for Impress or Writer.');
		}
		return 10; /* failsafe 100% */
	},

	/* assume that this is the range of diagonal sizes we are going to get
	 * for the window and find where the current window size lies in these,
	 * clamping it between [0,1]. then find appropriate margin between 4-9%
	 * based on the window size factor. */
	_impressDynamicZoom: function(containerWidth, containerHeight, documentWidth, documentHeight) {
		const MAX_DIAGONAL = 2200;
		const MIN_DIAGONAL = 1000;
		const diagonal = Math.sqrt((window.innerWidth * window.innerWidth) + (window.innerHeight * window.innerHeight));
		const factor = clamp((diagonal - MIN_DIAGONAL) / (MAX_DIAGONAL - MIN_DIAGONAL), 0, 1);

		const percentMargin = 0.04 + factor * (0.09 - 0.04);
		const availW = containerWidth * (1 - percentMargin);
		const availH = containerHeight * (1 - percentMargin);

		const xRatio = availW / documentWidth;
		const yRatio = availH / documentHeight;
		const ratio = Math.min(xRatio, yRatio);
		return app.activeDocument.getScaleZoom(ratio);
	},

	_writerDynamicZoom: function(containerWidth, documentWidth, bringCommentsIntoView) {
		const commentSection = app.sectionContainer.getSectionWithName(app.CSections.CommentList.name);
		if (bringCommentsIntoView && commentSection)
			containerWidth -= commentSection.sectionProperties.commentWidth;
		const ratio = containerWidth / documentWidth;
		return app.activeDocument.getScaleZoom(ratio);
	},

	_recalcZoom: function(newSize, bringCommentsIntoView, maxZoom) {
		let _zoom;
		let documentWidth = app.activeDocument.fileSize.pX;

		if (this.isWriter()) {
			_zoom = this._writerDynamicZoom(newSize.x, documentWidth, bringCommentsIntoView);
		} else if (this.isImpress()) {
			const slideHeight = Math.round(this._partHeightTwips * app.twipsToPixels);
			_zoom = this._impressDynamicZoom(newSize.x, newSize.y, documentWidth, slideHeight);
		}

		if (maxZoom) _zoom = Math.min(maxZoom, Math.max(0.1, _zoom));
		return _zoom;
	},

	/**
	 * This is really just called on zoomend
	 *
	 * @param recalcFirstFit
	 * 		Passed by the UI dispatches like 'Zoom to Fit Page Width' button
	 *		in order to reset the zoom. It is used to recalculate/reset the
	 *		document zoom level to the maximum possible value based on the
	 *		window size (available canvas area).
	 *
	 * 		The `smartZoom` option should not block fit-width-zoom if this
	 * 		parameter is set to `true`, in case smartZoom is disabled (== false).
	 */
	_fitWidthZoom: function (e, maxZoom, recalcFirstFit=false) {
		if (this.isCalc() || this.isDraw() || this._isMultiPageView())
			return;
		if (app.activeDocument.fileSize.x === 0)
			return;
		if (this._map.uiManager.getStartCompareChanges()) // comparechanges view, don't zoom in, to have space for two pages side by side.
			return;

		const frame = app.activeDocument.activeLayout.frameSize;
		var oldSize = e && e.oldSize ? e.oldSize : new cool.Point(frame.cX, frame.cY);
		var newSize = e && e.newSize ? e.newSize : new cool.Point(frame.cX, frame.cY);
		newSize.x *= app.dpiScale;
		newSize.y *= app.dpiScale;
		oldSize.x *= app.dpiScale;
		oldSize.y *= app.dpiScale;

		// Only a frame with an area gets a fitted zoom. The frame has none while the document
		// container is hidden, and the resize that shows it again fits the document.
		if (newSize.x <= 0 || newSize.y <= 0)
			return;

		let bringCommentsIntoView = false;
		let changeZoom = false;

		const smartZoomEnabled = window.prefs.get('smartZoom') != 'false';

		// Writer only honours a deferred refit with smart zoom on.
		const takesPendingFit = this.isImpress() || (this.isWriter() && smartZoomEnabled);
		if (takesPendingFit && this._invalidateZoomFirstFit) {
			recalcFirstFit = true;
			this._invalidateZoomFirstFit = false;
		}

		if (this.isWriter()) {
			const considerCommentWidthInOffset = () => {
				if (app.activeDocument.partHasComments) {
					if ((recalcFirstFit || !this._includedCommentsInFirstFit)) {
						bringCommentsIntoView = true;
						this._includedCommentsInFirstFit = true;
						this._firstFitDone = false;
					}
				}
			}

			changeZoom  = smartZoomEnabled || recalcFirstFit;
			if (changeZoom)
				considerCommentWidthInOffset();
		} else if (this.isImpress()) {
			// On mobile a resize refits the slide only when the width changed and the zoom
			// is still the one from the last fit. The on-screen keyboard changes only the
			// height, so opening it keeps the zoom.
			const onMobile = !window.mode.desktopView();
			if (onMobile && !recalcFirstFit && this._impressFitZoom !== undefined) {
				const zoomChanged = this._map._zoom !== this._impressFitZoom;
				const widthChanged = newSize.x !== this._impressFitFrameWidth;
				if (zoomChanged || !widthChanged)
					return;
			}
			recalcFirstFit = true;
		}

		if (recalcFirstFit)
			this._firstFitDone = false;
		if (this._firstFitDone && newSize.x - oldSize.x === 0)
			return;

		maxZoom = maxZoom || this._getMaxZoom();

		var zoom;
		if (this.isImpress() || changeZoom /* writer */) {
			zoom = this._recalcZoom(newSize, bringCommentsIntoView, maxZoom);
		} else {
			zoom = this._getWriterDefaultZoom();
		}

		// Not clear why we wanted to zoom in the past.
		// This resets the view & scroll area and does a 'panTo'
		// to keep the cursor in view.
		// But of course, zoom to fit the first time.
		if (this._firstFitDone)
			zoom = this._map._zoom;
		this._firstFitDone = true;

		if (zoom > 1)
			zoom = Math.floor(zoom);

		app.activeDocument.activeLayout.applyZoom(zoom);

		if (this.isImpress()) {
			this._impressFitZoom = this._map._zoom;
			this._impressFitFrameWidth = newSize.x;
		}
	},

	// Cells can change position during changes of zoom level in calc
	// hence we need to request an updated cell cursor position for this level.
	_onCellCursorShift: function (force) {
		if ((this._cellCursorSection && !this.options.sheetGeometryDataEnabled) || force) {
			this.requestCellCursor();
		}
	},

	requestCellCursor: function() {
		app.socket.sendMessage('commandvalues command=.uno:CellCursor'
			+ '?outputHeight=' + RenderManager.tileSize
			+ '&outputWidth=' + RenderManager.tileSize
			+ '&tileHeight=' + app.tile.size.x
			+ '&tileWidth=' + app.tile.size.y);
	},

	_invalidateAllPreviews: function () {
		this._previewInvalidations = [];
		for (var key in this._map._docPreviews) {
			var preview = this._map._docPreviews[key];
			preview.invalid = true;
			this._previewInvalidations.push(new cool.Bounds(new cool.Point(0, 0), new cool.Point(preview.maxWidth, preview.maxHeight)));
		}
		this._invalidatePreviews();
	},

	_invalidatePreviews: function () {
		if (this._map && this._map._docPreviews && this._previewInvalidations.length > 0) {
			var toInvalidate = {};
			for (var i = 0; i < this._previewInvalidations.length; i++) {
				var invalidBounds = this._previewInvalidations[i];
				for (var key in this._map._docPreviews) {
					// find preview tiles that need to be updated and add them in a set
					var preview = this._map._docPreviews[key];
					if (preview.index >= 0) {
						// we have a preview for a part
						if (preview.invalid || preview.index === this._selectedPart ||
								(preview.index === this._prevSelectedPart && this._prevSelectedPartNeedsUpdate)) {
							// if the current part needs its preview updated OR
							// the part has been changed and we need to update the previous part preview
							if (preview.index === this._prevSelectedPart) {
								this._prevSelectedPartNeedsUpdate = false;
							}
							toInvalidate[key] = true;
						}
					}
					else {
						// we have a custom preview
						var bounds = new cool.Bounds(
							new cool.Point(preview.tilePosX, preview.tilePosY),
							new cool.Point(preview.tilePosX + preview.tileWidth, preview.tilePosY + preview.tileHeight));
						if (preview.invalid || (preview.part === this._selectedPart ||
								(preview.part === this._prevSelectedPart && this._prevSelectedPartNeedsUpdate)) &&
								invalidBounds.intersects(bounds)) {
							// if the current part needs its preview updated OR
							// the part has been changed and we need to update the previous part preview
							if (preview.index === this._prevSelectedPart) {
								this._prevSelectedPartNeedsUpdate = false;
							}
							toInvalidate[key] = true;
						}

					}
				}

			}

			for (key in toInvalidate) {
				// update invalid preview tiles
				preview = this._map._docPreviews[key];
				if (preview.autoUpdate) {
					if (preview.index >= 0) {
						this._map.getPreview(preview.id, preview.index, preview.maxWidth, preview.maxHeight, {autoUpdate: true});
					}
					else {
						this._map.getCustomPreview(preview.id, preview.part, preview.width, preview.height, preview.tilePosX,
							preview.tilePosY, preview.tileWidth, preview.tileHeight, {autoUpdate: true});
					}
				}
			}
		}
		this._previewInvalidations = [];
	},

	_onFormFieldButtonMsg: function (textMsg) {
		textMsg = textMsg.substring('formfieldbutton:'.length + 1);
		var json = JSON.parse(textMsg);
		if (json.action === 'show') {
			if (this._formFieldButton)
				app.sectionContainer.removeSection(this._formFieldButton.name);

			this._formFieldButton = new FormFieldButton(json);
			app.sectionContainer.addSection(this._formFieldButton);
		} else if (this._formFieldButton)
			app.sectionContainer.removeSection(this._formFieldButton.name);
	},

	// converts rectangle in print-twips to tile-twips rectangle of the smallest cell-range that encloses it.
	_convertToTileTwipsSheetArea: function (rectangle) {
		if (!(rectangle instanceof cool.Bounds) || !this.options.printTwipsMsgsEnabled || !this.sheetGeometry) {
			return rectangle;
		}

		return this.sheetGeometry.getTileTwipsSheetAreaFromPrint(rectangle);
	},

	_getEditCursorRectangle: function (msgObj) {

		if (typeof msgObj !== 'object' || !Object.prototype.hasOwnProperty.call(msgObj,'rectangle')) {
			window.app.console.error('invalid edit cursor message');
			return undefined;
		}

		return cool.Bounds.parse(msgObj.rectangle);
	},

	_getTextSelectionRectangles: function (textMsg) {

		if (typeof textMsg !== 'string') {
			window.app.console.error('invalid text selection message');
			return [];
		}

		return cool.Bounds.parseArray(textMsg);
	},

	// Needed for the split-panes feature to determine the active split-pane.
	// Needs to be implemented by the app specific TileLayer.
	getCursorPos: function () {
		window.app.console.error('No implementations available for getCursorPos!');
		return new cool.Point(0, 0);
	},

	/// onlyThread - takes annotation indicating which thread will be generated
	getCommentWizardStructure: function(menuStructure, onlyThread) {
		var customTitleBar = window.L.DomUtil.create('div');
		window.L.DomUtil.addClass(customTitleBar, 'mobile-wizard-titlebar-btn-container');
		var title = window.L.DomUtil.create('span', '', customTitleBar);
		title.innerText = _('Comment');
		var button = window.L.DomUtil.createWithId('button', 'insert_comment', customTitleBar);
		window.L.DomUtil.addClass(button, 'mobile-wizard-titlebar-btn');
		button.innerText = _('Insert Comment');
		button.onclick = this._map.insertComment.bind(this._map);

		if (menuStructure === undefined) {
			menuStructure = {
				id : 'comment',
				type : 'mainmenu',
				enabled : true,
				text : _('Comment'),
				executionType : 'menu',
				data : [],
				children : []
			};

			if (app.isCommentEditingAllowed())
				menuStructure['customTitle'] = customTitleBar;
		}

		app.sectionContainer.getSectionWithName(app.CSections.CommentList.name).createCommentStructure(menuStructure, onlyThread);

		if (menuStructure.children.length === 0) {
			var noComments = {
				id: 'emptyWizard',
				enable: true,
				type: 'emptyCommentWizard',
				text: _('No Comments'),
				children: []
			};
			menuStructure['children'].push(noComments);
		}
		return menuStructure;
	},

	_openCommentWizard: function(annotation) {
		window.commentWizard = true;
		var menuData = this._map._docLayer.getCommentWizardStructure();
		this._map.fire('mobilewizard', {data: menuData});

		// if annotation is provided we can select particular comment
		if (annotation) {
			$('#comment' + annotation.sectionProperties.data.id).click();
		}
	},

	_saveMessageForReplay: function (textMsg, viewId) {
		// We will not get some messages (with coordinates)
		// from core when zoom changes because print-twips coordinates are zoom-invariant. So we need to
		// remember the last version of them and replay, when zoom is changed.
		// In calc we need to replay the messages when sheet-geometry changes too. This is because it is possible for
		// the updated print-twips messages to arrive before the sheet-geometry update message arrives.

		if (!this._printTwipsMessagesForReplay) {
			var ownViewTypes = this.isCalc() ? [
				'cellcursor',
				'referencemarks',
				'cellselectionarea',
				'textselection',
				'invalidatecursor',
				'textselectionstart',
				'textselectionend',
				'graphicselection',
				// cellcursorstate must be replayed after cellcursor,
				// cellselectionarea and textselection, to override them.
				'cellcursorstate',
			] : [
				'invalidatecursor',
				'textselection',
				'graphicselection'
			];

			if (this.isWriter())
				ownViewTypes.push('contentcontrol');

			var otherViewTypes = this.isCalc() ? [
				'cellviewcursor',
				'textviewselection',
				'cellviewselection',
				'invalidateviewcursor',
				'graphicviewselection',
			] : [
				'textviewselection',
				'invalidateviewcursor',
				'graphicviewselection',
				'viewlock'
			];

			this._printTwipsMessagesForReplay = new window.L.MessageStore(ownViewTypes, otherViewTypes);
		}

		var colonIndex = textMsg.indexOf(':');
		if (colonIndex === -1) {
			return;
		}

		var msgType = textMsg.substring(0, colonIndex);
		this._printTwipsMessagesForReplay.save(msgType, textMsg, viewId);
	},

	_clearMsgReplayStore: function (notOtherMsg) {
		if (!this._printTwipsMessagesForReplay) {
			return;
		}

		this._printTwipsMessagesForReplay.clear(notOtherMsg);
	},

	_replayPrintTwipsMsgs: function (differentSheet) {
		if (!this._printTwipsMessagesForReplay) {
			return;
		}

		this._isReplayingMessages = true;
		try {
			this._printTwipsMessagesForReplay.forEach(function (msg) {
				// don't try and replace graphic selection if the sheet/page has changed
				var skipMessage = differentSheet && msg.startsWith('graphicselection:');
				if (!skipMessage)
					this._onMessage(msg);
			}.bind(this));
		} finally {
			this._isReplayingMessages = false;
		}
	},

	_replayPrintTwipsMsgAllViews: function (msgType) {
		this._isReplayingMessages = true;
		try {
			Object.keys(this._map._viewInfo).forEach(function (viewId) {
				var msg = this._printTwipsMessagesForReplay.get(msgType, parseInt(viewId));
				if (msg)
					this._onMessage(msg);
			}.bind(this));
		} finally {
			this._isReplayingMessages = false;
		}
	},

	// Following goes to the view the user is acting in. A replayed message
	// repeats a position a view already had, so it does not count as acting.
	_moveFollowingToActiveView: function (viewId) {
		if (this._map.userList && !this._isReplayingMessages)
			this._map.userList.moveFollowingToActiveView(viewId);
	},

	pauseDrawing: function () {
		if (this._painter && app.sectionContainer)
			app.sectionContainer.pauseDrawing();
	},

	resumeDrawing: function (topLevel) {
		if (this._painter && app.sectionContainer)
			app.sectionContainer.resumeDrawing(topLevel);
	},

	// used in Calc, see CalcTileLayer
	allowDrawing: function() {},

	enableDrawing: function () {
		if (this._painter && app.sectionContainer)
			app.sectionContainer.enableDrawing();
	},

	_getUIWidth: function () {
		var section = app.sectionContainer.getSectionWithName(app.CSections.RowHeader.name);
		if (section) {
			return Math.round(section.size[0] / app.dpiScale);
		}
		else {
			return 0;
		}
	},

	_getUIHeight: function () {
		var section = app.sectionContainer.getSectionWithName(app.CSections.ColumnHeader.name);
		if (section) {
			return Math.round(section.size[1] / app.dpiScale);
		}
		else {
			return 0;
		}
	},

	_getGroupWidth: function () {
		var section = app.sectionContainer.getSectionWithName(app.CSections.RowGroup.name);
		if (section) {
			return Math.round(section.size[0] / app.dpiScale);
		}
		else {
			return 0;
		}
	},

	_getGroupHeight: function () {
		var section = app.sectionContainer.getSectionWithName(app.CSections.ColumnGroup.name);
		if (section) {
			return Math.round(section.size[1] / app.dpiScale);
		}
		else {
			return 0;
		}
	},

	_getDocumentContainerSize: function() {
		let documentContainerSize = document.getElementById('document-container').getBoundingClientRect();
		documentContainerSize = [documentContainerSize.width, documentContainerSize.height];
		return documentContainerSize;
	},

	_mobileChecksAfterResizeEvent: function(heightIncreased) {
		const isSmallScreen = window.mode.phoneView();
		if (!isSmallScreen && !window.mode.tabletView()) return;

		// The document area grows when the wizard closes too, so go by the viewport.
		const viewport = window.visualViewport
			? { width: window.visualViewport.width, height: window.visualViewport.height }
			: { width: window.innerWidth, height: window.innerHeight };
		const now = Date.now();
		if (this._lastViewportWidth !== viewport.width)
			this._viewportWidthChangedAt = now; // for keyboard down detection, we want to rule out rotations/etc. we can do that by making sure the width isn't also changing
		const viewportGrew = this._lastViewportHeight < viewport.height
			&& now - this._viewportWidthChangedAt > 1000;
		this._lastViewportHeight = viewport.height;
		this._lastViewportWidth = viewport.width;

		const hasMobileWizardOpened = this._map.uiManager.mobileWizard ? this._map.uiManager.mobileWizard.isOpen() : false;
		const hasIframeModalOpened = $('.iframe-dialog-modal').is(':visible');
		// when integrator has opened dialog in parent frame (eg. save as) we shouldn't steal the focus
		const focusedUI = document.activeElement === document.body;
		if (!hasMobileWizardOpened && !hasIframeModalOpened && !focusedUI) {
			if (heightIncreased) {
				if (viewportGrew && !window.ThisIsTheiOSApp)
					this._map.setAcceptInput(false);
			} else if (isSmallScreen)
				this._onUpdateCursor(true);
		}
	},

	_nonDesktopChecksAfterResizeEvent: function(heightIncreased) {
		// We want to keep cursor visible when we show the keyboard on mobile device or tablet
		if (!window.mode.phoneView() && !window.mode.tabletView()) return;
		if (heightIncreased || !this._map._docLoaded) return;

		if (this.isCalc() &&
			(!this._viewFollowsOwnCursor() || this.isPickingFormulaReference()))
			return;

		const hasVisibleCursor = app.file.textCursor.visible
			&& this._map._docLayer._cursorMarker && this._map._docLayer._cursorMarker.isDomAttached();
		if (hasVisibleCursor) {
			const cursor = app.file.textCursor.rectangle;
			const view = app.activeDocument.activeLayout.viewedRectangle;
			if (!view.containsPoint([cursor.x1, cursor.y2]))
				app.activeDocument.activeLayout.scrollTo(
					cursor.pX1 - view.pWidth / 2,
					cursor.pY2 - view.pHeight / 2);
		}
		// In Calc a cell is selected for typing without an active caret cursor. The
		// keyboard is up, so scroll the sheet to keep the selected cell visible.
		else if (
			this.isCalc() &&
			app.calc.cellCursor.visible &&
			!this._map.calcInputBarHasFocus()
		)
			this._scrollCellCursorIntoView();
	},

	_syncTileContainerSize: function () {
		if (!this._map) return;

		// Impress/Draw lay out their mobile presentation chrome here (moving the
		// slide sorter out of the flex so document-container gets its height). It
		// must run for every Impress layout - the edit view (ViewLayoutImpress) AND
		// the read-only/mobile fileBasedView (ViewLayoutFileBased) - and for the
		// canvas-size safety net which calls this directly, so keep it here rather
		// than in a single layout's onResize.
		if (this.isImpress() || this.isDraw()) this.onResizeImpress();

		if (!this._container) return;

		// Remember the visible frame across the relayout to detect growth.
		const oldFrame = app.activeDocument.activeLayout.frameSize;

		const documentContainerSize = this._getDocumentContainerSize();

		// Canvas matches the document container. The map element is CSS-sized
		// (absolute inset:0) and is no longer resized here; the layout rebuilds
		// its viewed rectangle from the new frame in ViewLayout.onResize.
		app.sectionContainer.onResize(documentContainerSize[0], documentContainerSize[1]);

		const frame = app.activeDocument.activeLayout.frameSize;
		const heightIncreased = oldFrame.pY < frame.pY;
		const widthIncreased = oldFrame.pX < frame.pX;

		this._mobileChecksAfterResizeEvent(heightIncreased);

		this._fitWidthZoom();

		this._nonDesktopChecksAfterResizeEvent(heightIncreased);

		if (heightIncreased || widthIncreased) {
			app.sectionContainer.requestReDraw();
			this._map.fire('sizeincreased');
		}

		//Recompute the file-based layout here, after the width has settled, so the
		//stacked pages stay centered.
		if (
			app.file.fileBasedView &&
			app.activeDocument.activeLayout.type === 'ViewLayoutFileBased'
		) {
			app.activeDocument.activeLayout.reset();
		}
	},

	hasSplitPanesSupport: function () {
		// Only enabled for Calc for now
		// It may work without this.options.sheetGeometryDataEnabled but not tested.
		// The overlay-pane with split-panes is still based on svg renderer,
		// and not available for VML or canvas yet.
		if (this.isCalc() &&
			this.options.sheetGeometryDataEnabled) {
			return true;
		}

		return false;
	},

	setInitialZoom: function (map) {
		// We want dynamic zoom (smartZoom) in interactive preview (except calc).
		const wantDynamicZoom = window.mode.isInteractivePreview() && !this.isCalc();
		if (wantDynamicZoom || this.isWriter()) {
			let zoom;
			const smartZoomEnabled = window.prefs.get('smartZoom') != 'false' || wantDynamicZoom;
			const maxZoom = this._getMaxZoom();

			if (smartZoomEnabled) {
				const documentWidth = (this._documentWidthTwips / app.tile.size.x) * (RenderManager.tileSize * app.dpiScale)
				const containerSize = this._getDocumentContainerSize()[0] * app.dpiScale;
				zoom = this._writerDynamicZoom(containerSize, documentWidth, this._partHasComments);
			} else {
				zoom = this._getWriterDefaultZoom();
			}

			if (maxZoom)
				zoom = Math.min(maxZoom, Math.max(0.1, zoom));
			if (zoom > 1)
				zoom = Math.floor(zoom);

			this._firstFitDone = true;
			if (this._partHasComments)
				this._includedCommentsInFirstFit = true;
			app.activeDocument.activeLayout.applyZoom(zoom);
		} else  {
			// Client zoom if one is already set, else the default option.
			app.activeDocument.activeLayout.applyZoom(map._clientZoom || map.options.zoom);
		}

		this._viewReset();
		this._resetClientVisArea();
		this._requestNewTiles();
	},

	onAdd: function (map) {
		this._initContainer();

		const showSidebarWriter = window.prefs.getBoolean('text.ShowSidebar');
		if (this.isWriter() && showSidebarWriter) {
			if (map.sidebar)
				map.sidebar.showSidebar();
			else
				window.app.console.warn('The sidebar is set to be shown but it has not been created.');
		}

		// Plays animated GIFs over the document.
		if (!this._animatedGifManager)
			this._animatedGifManager = new AnimatedGifManager(map);

		// Gives a video a preview image on request, which the engine cannot make itself.
		if (!this._videoPosterManager)
			this._videoPosterManager = new VideoPosterManager(map);

		if (!this._viewState)
			this._viewState = new ViewState(map);

		/*
			Because of special handling of delete and backspace chars, we need to know which Writer form is focused.
			When sending removeTextContext event to core side, we send the formID instead of the map id.
		*/
		this._formID = null;

		// Initiate selection handles.
		TextSelections.initiate();

		// Initiate cell selection handles.
		CellSelectionMarkers.initiate();

		if (this.isCalc()) {
			var cursorStyle = new CStyleData(this._cursorDataDiv);
			var weight = cursorStyle.getFloatPropWithoutUnit('border-top-width') * app.dpiScale;
			var color = cursorStyle.getPropValue('border-top-color');
			this._cellCursorSection = new CellCursorSection(color, weight);
			app.sectionContainer.addSection(this._cellCursorSection);
		}

		this._oleCSelections = new CSelections(undefined, this._canvasOverlay,
			this._selectionsDataDiv, this._map, false /* isView */, undefined, 'ole');
		this._references = new CReferences(this._canvasOverlay);

		/*
		 * `recalculateZoomOnResize` sets this flag to `true`. Then in `_fitWidthZoom`
		 * we set the `recalcFirstFit` to `true` & set this flag to `false`. It helps
		 * deal with delayed resizes as the 'resize' events are fired separately from the
		 * UI code which triggers them.
		 */
		this._invalidateZoomFirstFit = false;
		this._includedCommentsInFirstFit = false;

		this._impressFitZoom = undefined;
		this._impressFitFrameWidth = undefined;

		this._referencesAll = [];

		this._debug = map._debug;

		app.socket.sendMessage('commandvalues command=.uno:AcceptTrackedChanges');

		map._fadeAnimated = false;

		map.on('zoomstart', this._onZoomStart, this);
		map.on('zoomend', this._onZoomEnd, this);
		if (this._docType === 'spreadsheet') {
			map.on('zoomend', this._onCellCursorShift, this);
		}
		map.on('error', this._mapOnError, this);
		// Retrieve the initial cell cursor position (as COKit only sends us an
		// updated cell cursor when the selected cell is changed and not the initial
		// cell).
		map.on('statusindicator',
			function (e) {
				if (e.statusType === 'alltilesloaded' && this._docType === 'spreadsheet') {
					if (!this._map.uiManager.isAnyDialogOpen())
						this._onCellCursorShift(true);
				}
			},
			this);

		app.events.on('updatepermission', function(e) {
			if (e.detail.perm !== 'edit') {
				this._clearSelections();
			}
			RenderManager.update();
		}.bind(this));

		map.setPermission(app.file.permission);

		map.fire('statusindicator', {statusType: 'coolloaded'});

		this._map.sendInitUNOCommands();

		this.setInitialZoom(map);

		// This is called when page size is increased
		// the content of the page that become visible may stay empty
		// unless we have the tiles in the cache already
		// This will only fetch the tiles which are invalid or does not exist
		map.on('sizeincreased', function() {
			RenderManager.update();
		}.bind(this));
	},

	onRemove: function (map) {
		window.L.DomUtil.remove(this._container);
		map._removeZoomLimit(this);
		this._container = null;
		this._tileZoom = null;
		RenderManager.clearPreFetch();
		clearTimeout(this._previewInvalidator);

		app.activeDocument.activeView.clearTextSelection();

		if (!this._oleCSelections.empty()) {
			this._oleCSelections.clear();
		}

		if (this._cursorMarker && this._cursorMarker.isDomAttached()) {
			this._cursorMarker.remove();
		}

		TextSelections.dispose();

		this._removeSplitters();
		window.L.DomUtil.remove(this._canvasContainer);
	},

	_viewReset: function (e) {
		this._reset(e && e.hard);
		if (this._docType === 'spreadsheet' && this._annotations !== undefined) {
			app.socket.sendMessage('commandvalues command=.uno:ViewAnnotationsPosition');
		}
	},

	_removeSplitters: function () {
		if (this._xSplitter) {
			this._canvasOverlay.removePath(this._xSplitter);
			this._xSplitter = undefined;
		}

		if (this._ySplitter) {
			this._canvasOverlay.removePath(this._ySplitter);
			this._ySplitter = undefined;
		}
	},

	_cssPixelsToCore: function (cssPixels) {
		return cssPixels.multiplyBy(app.dpiScale);
	},

	_twipsToCorePixels: function (twips) {
		return new cool.Point(
			twips.x * app.twipsToPixels,
			twips.y * app.twipsToPixels);
	},

	_twipsToCorePixelsBounds: function (twips) {
		return new cool.Bounds(
			this._twipsToCorePixels(twips.min),
			this._twipsToCorePixels(twips.max)
		);
	},

	_corePixelsToTwips: function (corePixels) {
		return new cool.Point(
			corePixels.x * app.pixelsToTwips,
			corePixels.y * app.pixelsToTwips);
	},

	_twipsToCssPixels: function (twips) {
		return new cool.Point(
			(twips.x / app.tile.size.x) * (RenderManager.tileSize / app.dpiScale),
			(twips.y / app.tile.size.y) * (RenderManager.tileSize / app.dpiScale));
	},

	_cssPixelsToTwips: function (pixels) {
		return new cool.Point(
			(pixels.x * app.dpiScale) * app.pixelsToTwips,
			(pixels.y * app.dpiScale) * app.pixelsToTwips);
	},

	_twipsToIntern: function (twips, zoom) {
		var pixels = this._twipsToCssPixels(twips);
		return app.activeDocument.unproject(pixels, zoom);
	},

	_internToTwips: function (intern, zoom) {
		var pixels = app.activeDocument.project(intern, zoom);
		return this._cssPixelsToTwips(pixels);
	},

	_twipsToPixels: function (twips) { // css pixels
		return this._twipsToCssPixels(twips);
	},

	_pixelsToTwips: function (pixels) { // css pixels
		return this._cssPixelsToTwips(pixels);
	},

	_updateScrollLimits: function (allPages = true) {
		if (app.activeDocument.fileSize.x === 0 || app.activeDocument.fileSize.y === 0) {
			return;
		}

		var docPixelLimits = new cool.Point(app.activeDocument.fileSize.pX / app.dpiScale, app.activeDocument.fileSize.pY / app.dpiScale);

		this._docPixelSize = {x: docPixelLimits.x, y: docPixelLimits.y};
		if (allPages) this._map.fire('scrolllimits', {});
		else this._map.fire('scrolllimit', {})
	},

	// Used with filebasedview.
	_getMostVisiblePart: function (queue) {
		var parts = [];
		var found = false;

		for (var i = 0; i < queue.length; i++) {
			// The queue coords name their part by part number. The geometry
			// below works with the index the part holds now.
			const partIndex = this.getIndexFromPart(queue[i].part);
			if (partIndex < 0)
				continue;
			for (var j = 0; j < parts.length; j++) {
				if (parts[j].part === partIndex) {
					found = true;
					break;
				}
			}
			if (!found)
				parts.push({part: partIndex});
			found = false;
		}

		const layout = app.activeDocument.activeLayout;
		const useLayoutRects = layout.viewRectangles && layout.viewRectangles.length === this._parts;
		var partHeightPixels = Math.round((this._partHeightTwips + this._spaceBetweenParts) * app.twipsToPixels);
		var partWidthPixels = Math.round(this._partWidthTwips * app.twipsToPixels);

		var rectangle;
		var maxArea = -1;
		// Use the actual canvas viewport instead of layout.viewedRectangle:
		// ViewLayoutFileBased inflates viewedRectangle to the full bounds of every
		// intersecting page, which would make all visible parts report the same
		// area here and freeze the selection on _selectedPart.
		let visibleRect;
		if (useLayoutRects) {
			const documentAnchor = app.sectionContainer.getSectionWithName(app.CSections.Tiles.name);
			visibleRect = [
				layout.scrollProperties.viewX,
				layout.scrollProperties.viewY,
				documentAnchor.size[0],
				documentAnchor.size[1],
			];
		} else {
			visibleRect = layout.viewedRectangle.pToArray();
		}
		const candidates = [];
		for (i = 0; i < parts.length; i++) {
			if (useLayoutRects) {
				const vr = layout.viewRectangles[parts[i].part];
				rectangle = [vr.pX1, vr.pY1, vr.pWidth, vr.pHeight];
			} else {
				rectangle = [0, partHeightPixels * parts[i].part, partWidthPixels, Math.round(this._partHeightTwips * app.twipsToPixels)];
			}
			rectangle = app.LOUtil._getIntersectionRectangle(rectangle, visibleRect);
			if (rectangle) {
				const currentArea = rectangle[2] * rectangle[3];
				if (currentArea > maxArea) {
					candidates.length = 0;
					maxArea = currentArea;
					candidates.push({part: parts[i].part, area: currentArea});
				}
				else if (currentArea === maxArea)
					candidates.push({part: parts[i].part, area: currentArea});
			}
		}

		// If one of the most visible parts is the selected part, return it.
		for (let i = 0; i < candidates.length; i++) {
			if (candidates[i].area === maxArea && candidates[i].part === this._selectedPart) {
				return this._selectedPart;
			}
		}

		// Otherwise return the first most visible part.
		return candidates[0].part;
	},

	highlightCurrentPart: function (part) {
		var previews = document.getElementsByClassName('preview-frame');
		for (var i = 0; i < previews.length; i++) {
			const img = previews[i].querySelector('img');
			if (parseInt(previews[i].id.replace('preview-frame-part-', '')) === part) {
				window.L.DomUtil.addClass(img, 'preview-img-currentpart');
			}
			else {
				window.L.DomUtil.removeClass(img, 'preview-img-currentpart');
			}
		}
	},

	// Used with file based view. Check the most visible part and set the selected part if needed.
	_checkSelectedPart: function () {
		var queue = RenderManager.updateFileBasedView(true);
		if (queue.length > 0) {
			var partToSelect = this._getMostVisiblePart(queue);
			if (this._selectedPart !== partToSelect) {
				this._selectedPart = partToSelect;
				this._requestPart(this.getSelectedPart());
				this._map.fire('setpart', {
					selectedPart: this._selectedPart,
					parts: this._parts,
					docType: this._docType
				});
			}
			this._preview._scrollToPart();
			this.highlightCurrentPart(partToSelect);
		}
	},

	// Update debug overlay for a tile
	_showDebugForTile: function(key) {
		if (!this._debug.debugOn)
			return;

		const tile = RenderManager.get(key);
		tile._debugTime = this._debug.getTimeArray();
	},

	_coordsToPixBounds: function (coords) {
		// coords.x and coords.y are the pixel coordinates of the top-left corner of the tile.
		var topLeft = new cool.Point(coords.x, coords.y);
		var bottomRight = topLeft.add(new cool.Point(RenderManager.tileSize, RenderManager.tileSize));
		return new cool.Bounds(topLeft, bottomRight);
	},

	hasXSplitter: function () {
		return !!(this._xSplitter);
	},

	hasYSplitter: function () {
		return !!(this._ySplitter);
	},

	getTileSectionPos: function () {
		return this._painter.getTileSectionPos();
	},

	isCalcRTL: function () {
		return !!(this.isCalc() && app.calc && app.calc.isRTL && app.calc.isRTL());
	}

});

window.L.MessageStore = window.L.Class.extend({

	// ownViewTypes : The types of messages related to own view.
	// otherViewTypes: The types of messages related to other views.
	initialize: function (ownViewTypes, otherViewTypes) {

		if (!Array.isArray(ownViewTypes) || !Array.isArray(otherViewTypes)) {
			window.app.console.error('Unexpected argument types');
			return;
		}

		var ownMessages = {};
		ownViewTypes.forEach(function (msgType) {
			ownMessages[msgType] = '';
		});
		this._ownMessages = ownMessages;

		var othersMessages = {};
		otherViewTypes.forEach(function (msgType) {
			othersMessages[msgType] = [];
		});
		this._othersMessages = othersMessages;
	},

	clear: function (notOtherMsg) {
		var msgs = this._ownMessages;
		Object.keys(msgs).forEach(function (msgType) {
			msgs[msgType] = '';
		});

		if (!notOtherMsg) {
			msgs = this._othersMessages;
			Object.keys(msgs).forEach(function (msgType) {
				msgs[msgType] = [];
			});
		}
	},

	// Drop the saved messages of a view that is gone.
	removeView: function (viewId) {
		const msgs = this._othersMessages;
		Object.keys(msgs).forEach(function (msgType) {
			delete msgs[msgType][viewId];
		});
	},

	save: function (msgType, textMsg, viewId) {

		var othersMessage = (typeof viewId === 'number');

		if (!othersMessage && Object.prototype.hasOwnProperty.call(this._ownMessages, msgType)) {
			this._ownMessages[msgType] = textMsg;
			return;
		}

		if (othersMessage && Object.prototype.hasOwnProperty.call(this._othersMessages, msgType)) {
			this._othersMessages[msgType][viewId] = textMsg;
		}
	},

	get: function (msgType, viewId) {

		var othersMessage = (typeof viewId === 'number');

		if (!othersMessage && Object.prototype.hasOwnProperty.call(this._ownMessages, msgType)) {
			return this._ownMessages[msgType];
		}

		if (othersMessage && Object.prototype.hasOwnProperty.call(this._othersMessages, msgType)) {
			return this._othersMessages[msgType][viewId];
		}
	},

	forEach: function (callback) {
		if (typeof callback !== 'function') {
			window.app.console.error('Invalid callback type');
			return;
		}

		this._cleanUpSelectionMessages(this._ownMessages);

		var ownMessages = this._ownMessages;
		Object.keys(this._ownMessages).forEach(function (msgType) {
			callback(ownMessages[msgType]);
		});

		var othersMessages = this._othersMessages;
		Object.keys(othersMessages).forEach(function (msgType) {
			othersMessages[msgType].forEach(callback);
		});
	},

	_cleanUpSelectionMessages: function(messages) {
		// check if textselection is empty
		// if it is, we need to handle textselectionstart and textselectionend
		// otherwise we get handles without selection and they also may appear in the wrong cell
		// but it is also reproducible on the same cell too. e.g. selection handles without selection
		if (!messages && !messages['textselection'] && messages['textselection'] !== 'textselection: ')
			return;
		messages['textselectionstart'] = 'textselectionstart: ';
		messages['textselectionend'] = 'textselectionend: ';
	}
});
