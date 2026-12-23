// @ts-strict-ignore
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
 * DebugManager contains debugging tools and support for toggling them.
 * Open the Debug Menu with
 * - Ctrl+Shift+Alt+D (Map.Keyboard.js _handleCtrlCommand)
 * - Help > About > D (Toolbar.js aboutDialogKeyHandler)
 * - Help > About > Triple Click (Toolbar.js aboutDialogClickHandler)
 * - &debug=true URL parameter (Map.js initialize)
 * - &randomUser=true URL parameter (global.js)
 */

/* global app L _ InvalidationRectangleSection RenderManager */

type TimeoutHdl = ReturnType<typeof setTimeout>;

interface DebugToolInput {
	value: number;
	min: number;
	unit: string;
	onChange: (value: number) => void;
}

interface DebugTool {
	name: string;
	category: string;
	startsOn: boolean;
	onAdd: () => void;
	onRemove: () => void;
	input?: DebugToolInput;
	/// Name of the tool this one belongs under.
	dependsOn?: string;
	/// Left running when the debug panel closes, instead of being switched off with it.
	keepOnClose?: boolean;
	/// Returns true while the tool applies to the document as it is drawn now. A tool without it
	/// always applies.
	offered?: () => boolean;
}

interface DebugToolEntry {
	tool: DebugTool;
	checkbox: HTMLInputElement;
	label: HTMLLabelElement;
}

interface DebugTimeArray {
	count: number;
	ms: number;
	best: number;
	worst: number;
	date: number;
}

type AutomatedTaskFn = (pn: number) => number;

interface AutomatedTaskSet {
	[name: string]: AutomatedTaskFn;
}

/// Vector data counted apart: document content, font files and images.
type VectorDataKind = 'content' | 'font' | 'graphics';

/// Frames of vector data, with sizes in compressed bytes.
interface VectorFrameCount {
	frames: number;
	compressed: number;
	smallest: number;
	largest: number;
}

/// One kind of vector data: all frames, JSON bytes, and the pushed deltas.
interface VectorDataCount {
	all: VectorFrameCount;
	json: number;
	pushed: VectorFrameCount;
}

class DebugManager {
	private _map: MapInterface;
	private _docLayer: DocLayerInterface | null;
	private _painter: PainterInterface | null;
	public debugOn: boolean;
	public debugNeverStarted: boolean;
	private _panel: HTMLDivElement;
	private _toolEntries: DebugToolEntry[];
	/// The names of the tools whose switch the user has changed in the panel.
	private _switchedByUser: Set<string> = new Set();

	public overlayOn: boolean;
	private _overlayData: OverlaysInterface;

	private tileOverlaysOn: boolean;
	public renderGeometryOn: boolean;
	public vectorOn: boolean;
	public predictedCaretOn: boolean;
	public vectorCacheOff: boolean = false;
	public localCellCursorOn: boolean;
	/// True when the document was opened with a parameter that sets the local cell cursor.
	private _localCellCursorGiven: boolean;

	public tileInvalidationsOn: boolean;
	private _tileInvalidationMessages: Map<number, string>;
	private _tileInvalidationId: number;
	private _tileInvalidationKeypressQueue: number[];
	private _tileInvalidationKeypressTimes: DebugTimeArray;
	private _tileInvalidationTimeoutId: TimeoutHdl;

	public tileDataOn: boolean;
	private _tileDataTotalMessages: number;
	private _tileDataTotalLoads: number;
	private _tileDataTotalUpdates: number;
	private _tileDataTotalDeltas: number;
	private _tileDataTotalInvalidates: number;

	// Vector data received since the document loaded, by kind.
	private _vectorData: Map<VectorDataKind, VectorDataCount> = new Map();

	public pingOn: boolean;
	private _pingQueue: number[];
	private _pingTimes: DebugTimeArray;
	private _pingTimeoutId: TimeoutHdl;

	private _keyWatch: ((event: KeyboardEvent) => void) | undefined;

	public logIncomingMessages: boolean;
	private logOutgoingMessages: boolean;
	private logKeyboardEvents: boolean;
	private logTrace: boolean;

	public messageDelayOn: boolean;
	/// whether 3D scenes are drawn in the page with WebGL
	public webGLOn: boolean;
	/// whether they are where the document does not say
	private static readonly webGLByDefault: boolean = false;
	/// The delay of the messages in each direction, in milliseconds.
	public get messageDelayMs(): number {
		return this._messageDelayMs;
	}
	private _messageDelayMs: number = 1000;
	public mostInFlightOn: boolean;
	// The most changes in flight at a time that the tool sets.
	private _mostInFlight: number = ChangeOutbox.usualMostInFlight;
	public textWaitOn: boolean;
	public glideOn: boolean;
	// How long the caret and the text selection glide while the tool is on, in milliseconds.
	private _glideMs: number = Cursor.usualGlideTime;
	/// The longest round trip a drag runs on copies in the engine with, in milliseconds.
	private _engineCopiesMs: number =
		CloneInteraction.limit() || CloneInteraction.usualLimit;
	public cellCursorGlideOn: boolean;
	// How long the cell cursor glides while the tool is on, in milliseconds. It jumps while
	// the tool is off.
	private _cellCursorGlideMs: number = CellCursorSection.initialGlideTime;
	// How long typed text waits to be combined while the tool is on, in milliseconds.
	private _textWaitMs: number = 100;

	public eventDelayWatchdog: boolean;
	private _eventDelayTimeout: TimeoutHdl | null;
	private _lastEventDelayTime?: number;
	private _lastEventDelay?: number;
	private _eventDelayWatchStart?: number;

	private _typerLorem: string;
	private _typerLoremPos: number;
	private _typerTimeoutId: TimeoutHdl;
	// How fast the typer types, in characters a second on average.
	private _typerCharactersPerSecond: number = 20;

	private _automatedUserTimeoutId: TimeoutHdl;
	private _automatedUserTask?: string;
	private _automatedUserTasks: AutomatedTaskSet;
	private _automatedUserQueue: string[];
	private _automatedUserPhase: number;

	// DOM touching in LayoutingTask check
	private _domObserver: MutationObserver;
	private _stopOnDomTouching: boolean;

	constructor(map: MapInterface) {
		this._map = map;
		this._docLayer = null;
		this._painter = null;
		this.debugOn = false;
		this.debugNeverStarted = true;

		// The vector switch starts out at what the document was opened with, and is what the
		// rendering follows from then on. The type of the document is not known yet, so the
		// switch starts out at the default for a document without a type.
		this.vectorOn = cool.VectorRenderingConfig.startsOn();

		// A round trip given with the document holds the messages back from the start, and the
		// panel shows the delay as switched on with that round trip.
		const startingRoundTrip = parseInt(window.coolParams.get('messagedelay'));
		this.messageDelayOn = startingRoundTrip > 0;
		if (this.messageDelayOn) this._messageDelayMs = startingRoundTrip / 2;
		this.predictedCaretOn = false;

		// 3D scenes are drawn with WebGL from the start where the document asks for it, or by
		// default, and the panel shows the switch so
		const webGL = window.coolParams.get('webgl');
		this.webGLOn =
			webGL === '' ? DebugManager.webGLByDefault : webGL === 'true';
		cool.Scene3DPainter.setOn(this.webGLOn);

		// The local cell cursor starts out as the vector switch does, unless
		// the document was opened with a parameter of its own.
		const localCellCursor = window.coolParams.get('localcellcursor');
		this._localCellCursorGiven = localCellCursor !== '';
		this.localCellCursorOn =
			this._localCellCursorGiven ? localCellCursor === 'true' : this.vectorOn;
	}

	/// Set the vector switch to the default for the type of the document, which is known once
	/// the document has a layer. A switch that the user has changed stays as it is.
	public startVectorFor(docType: string): void {
		if (this._switchedByUser.has('Vector')) return;
		this.vectorOn = cool.VectorRenderingConfig.startsOn(docType);
		this.followVectorWithLocalCellCursor();
	}

	/// Set the local cell cursor to what the vector switch is, which is its default. It stays as
	/// it is when the document was opened with a parameter for it, or when the user has changed
	/// its switch.
	private followVectorWithLocalCellCursor(): void {
		if (
			this._localCellCursorGiven ||
			this._switchedByUser.has('Local cell cursor')
		)
			return;

		const entry = this._toolEntries?.find(
			(item) => item.tool.name === 'Local cell cursor',
		);
		if (entry) this.setToolOn(entry, this.vectorOn);
		else this.localCellCursorOn = this.vectorOn;
	}

	public toggle(): void {
		if (!this.debugOn) {
			this._start();
		} else {
			this._stop();
		}

		Util.ensureValue(this._painter);

		// redraw canvas with changed debug overlays
		this._painter.update();

		if (this._map.uiManager.notebookbar) {
			if (this.debugOn) {
				this._map.uiManager.notebookbar.showItem('validatesidebara11y');
				this._map.uiManager.notebookbar.showItem('validatedialogsa11y');
			} else {
				this._map.uiManager.notebookbar.hideItem('validatesidebara11y');
				this._map.uiManager.notebookbar.hideItem('validatedialogsa11y');
			}
		}
	}

	private _start(): void {
		this._docLayer = this._map._docLayer;
		this._painter = this._map._docLayer._painter;

		this.debugOn = true;
		this.debugNeverStarted = false;

		// Build custom debug panel
		this._panel = document.createElement('div');
		this._panel.id = 'debug-panel';

		const header = document.createElement('div');
		header.className = 'debug-panel-header';
		header.textContent = _('Debug Tools');
		this._panel.appendChild(header);

		const hint = document.createElement('div');
		hint.className = 'debug-panel-hint';
		hint.textContent = _('Ctrl+Shift+Alt+D to exit');
		this._panel.appendChild(hint);

		const container = document.getElementById('document-container');
		if (container) container.appendChild(this._panel);

		this._toolEntries = [];
		this._addDebugTools();

		// Initialize here because tasks can add themselves to the queue even
		// if the user is not active
		this._automatedUserQueue = [];
		this._automatedUserTasks = {};

		// Display debug info in About box
		const wopiHostId = document.getElementById('wopi-host-id-cloned');
		if (wopiHostId) wopiHostId.style.display = 'block';

		const servedBy = document.getElementById('served-by-cloned');
		if (servedBy) servedBy.style.display = 'flex';
	}

	private _stop(): void {
		this.debugOn = false;

		// Deactivate the checked tools, apart from the ones that are kept: what those draw
		// stays as it is until the panel is opened again and they are switched off there.
		for (const entry of this._toolEntries) {
			if (entry.checkbox.checked && !entry.tool.keepOnClose) {
				entry.tool.onRemove();
			}
		}
		this._toolEntries = [];

		// Remove panel from DOM
		if (this._panel) {
			this._panel.remove();
		}

		// Hide debug info in About box
		const wopiHostId = document.getElementById('wopi-host-id-cloned');
		if (wopiHostId) wopiHostId.style.display = 'none';

		const servedBy = document.getElementById('served-by-cloned');
		if (servedBy) servedBy.style.display = 'none';
	}

	private setupObserver() {
		this._domObserver = new MutationObserver(() => {
			app.console.error('DOM Modification outside LayoutingTask or RAF');
			if (this._stopOnDomTouching) {
				// eslint-disable-next-line
				debugger;
			}
		});
	}

	public enterRAF() {
		if (this._domObserver) this._domObserver.disconnect();
	}

	public exitRAF() {
		if (this._domObserver) {
			const config = {
				attributes: true,
				childList: true,
				subtree: true,
			};

			this._domObserver.observe(app.map.getContainer(), config);
		}
	}

	/// Whether the tool applies now: the tool it belongs under is on, and the tool applies to
	/// the document as it is drawn.
	private isOffered(tool: DebugTool): boolean {
		if (tool.dependsOn) {
			const owner = this._toolEntries.find(
				(entry) => entry.tool.name === tool.dependsOn,
			);
			if (!owner || !owner.checkbox.checked) return false;
		}
		return !tool.offered || tool.offered();
	}

	/// Show the tools that apply now, and hide the others. One that is on when it is hidden is
	/// switched off first, so what it draws goes with it. One that is shown again is set to its
	/// default. A tool comes after the one it belongs under, so one pass settles both.
	private updateOfferedTools(): void {
		for (const entry of this._toolEntries) {
			const offered = this.isOffered(entry.tool);
			const shown = entry.label.style.display !== 'none';
			if (offered === shown) continue;

			if (!offered) this.setToolOn(entry, false);
			entry.label.style.display = offered ? '' : 'none';
			if (offered && entry.tool.startsOn) this.setToolOn(entry, true);
		}
	}

	/// Switch the tool on or off, if it is not that way already.
	private setToolOn(entry: DebugToolEntry, on: boolean): void {
		if (entry.checkbox.checked === on) return;

		entry.checkbox.checked = on;
		if (on) entry.tool.onAdd();
		else entry.tool.onRemove();
	}

	/*
		Every key event of the whole page, with the element it went to and the element that has the
		focus. The document's own handler sees only what reaches the document container, so a key
		that goes somewhere else - a toolbar, a dialog, a panel - shows up here and nowhere else.
	*/
	private watchKeysAtTheDocument(wanted: boolean): void {
		if (wanted === (this._keyWatch !== undefined)) return;

		if (!wanted) {
			document.removeEventListener('keydown', this._keyWatch, true);
			document.removeEventListener('keyup', this._keyWatch, true);
			this._keyWatch = undefined;
			return;
		}

		const nameOf = (element: Element | null): string =>
			element ?
				element.tagName +
				(element.id ? '#' + element.id : '') +
				(element.className ? '.' + String(element.className).split(' ')[0] : '')
			:	'none';

		this._keyWatch = (event: KeyboardEvent): void => {
			app.console.log(
				'key at the document:',
				event.type,
				event.key,
				'to',
				nameOf(event.target as Element),
				'focus',
				nameOf(document.activeElement),
			);
		};

		document.addEventListener('keydown', this._keyWatch, true);
		document.addEventListener('keyup', this._keyWatch, true);
	}

	/// The group of the panel that holds the entries of a category, made when it is first needed.
	private _categoryFieldset(category: string): HTMLFieldSetElement {
		let fieldset = this._panel.querySelector(
			'fieldset[data-category="' + category + '"]',
		) as HTMLFieldSetElement | null;
		if (!fieldset) {
			fieldset = document.createElement('fieldset');
			fieldset.className = 'debug-panel-group';
			fieldset.dataset.category = category;
			const legend = document.createElement('legend');
			legend.textContent = category;
			fieldset.appendChild(legend);
			this._panel.appendChild(fieldset);
		}
		return fieldset;
	}

	private _addDebugTool(tool: DebugTool) {
		const fieldset = this._categoryFieldset(tool.category);

		// Create checkbox + label
		const label = document.createElement('label');
		const checkbox = document.createElement('input');
		checkbox.type = 'checkbox';
		const span = document.createElement('span');
		span.textContent = tool.name;
		label.appendChild(checkbox);
		label.appendChild(span);
		if (tool.input) {
			const toolInput = tool.input;
			const numberInput = document.createElement('input');
			numberInput.type = 'number';
			numberInput.className = 'debug-panel-number';
			numberInput.min = String(toolInput.min);
			numberInput.value = String(toolInput.value);
			const unit = document.createElement('span');
			unit.textContent = ' ' + toolInput.unit;
			label.appendChild(numberInput);
			label.appendChild(unit);
			// The keys typed into the field are the field's, and the document hears none of them.
			for (const type of ['keydown', 'keypress', 'keyup'])
				numberInput.addEventListener(type, (event: Event) =>
					event.stopPropagation(),
				);
			numberInput.addEventListener('change', function () {
				let value = parseInt(numberInput.value, 10);
				if (isNaN(value) || value < toolInput.min) value = toolInput.min;
				numberInput.value = String(value);
				toolInput.onChange(value);
			});
		}
		if (tool.dependsOn) label.className = 'debug-panel-subtool';

		const offered = this.isOffered(tool);
		if (!offered) label.style.display = 'none';

		fieldset.appendChild(label);

		this._toolEntries.push({ tool, checkbox, label });

		// The change event comes only from the user, never from a switch set here.
		checkbox.addEventListener('change', () => {
			this._switchedByUser.add(tool.name);
			if (checkbox.checked) {
				tool.onAdd();
			} else {
				tool.onRemove();
			}
		});

		// A hidden tool starts once it is shown.
		if (tool.startsOn && offered) {
			checkbox.checked = true;
			tool.onAdd();
		}
	}

	/// A name with a list to choose one of those values from, rather than a switch: one of them is
	/// always chosen, the one given at first.
	private _addDebugChoice(
		name: string,
		category: string,
		dependsOn: string | undefined,
		choices: { value: string; label: string }[],
		chosen: string,
		onChange: (value: string) => void,
	) {
		const fieldset = this._categoryFieldset(category);
		const label = document.createElement('label');
		if (dependsOn) label.className = 'debug-panel-subtool';
		const span = document.createElement('span');
		span.textContent = name + ' ';
		const select = document.createElement('select');
		for (const choice of choices) {
			const option = document.createElement('option');
			option.value = choice.value;
			option.textContent = choice.label;
			option.selected = choice.value === chosen;
			select.appendChild(option);
		}
		// The keys used in the list are the list's, and the document hears none of them.
		for (const type of ['keydown', 'keypress', 'keyup'])
			select.addEventListener(type, (event: Event) => event.stopPropagation());
		select.addEventListener('change', () => onChange(select.value));
		label.appendChild(span);
		label.appendChild(select);
		fieldset.appendChild(label);
	}

	/// A button rather than a switch, for something that is done once each time it is pressed.
	private _addDebugAction(name: string, category: string, onClick: () => void) {
		const fieldset = this._categoryFieldset(category);
		const button = document.createElement('button');
		button.type = 'button';
		button.className = 'debug-panel-action';
		button.textContent = name;
		button.addEventListener('click', onClick);
		fieldset.appendChild(button);
	}

	private _addDebugTools(): void {
		Util.ensureValue(this._docLayer);
		// eslint-disable-next-line @typescript-eslint/no-this-alias
		const self = this; // easier than using (function (){}).bind(this) each time

		// A document drawn from vector primitives has no tiles, so the switches that watch or
		// steer the tiles are hidden while it is.
		const tilesDrawn = () => RenderManager.kind() === 'tiles';

		// The engine sends the primitives of slides, drawings and text document pages, and the
		// cells of spreadsheets. The tools for the objects of a page are for slides and drawings.
		// The vector tools come first, so their group is at the top of the panel.
		const docType = self._docLayer._docType;
		const vectorDocument = docType === 'presentation' || docType === 'drawing';
		const vectorText = docType === 'text';
		const vectorSpreadsheet = docType === 'spreadsheet';

		if (vectorDocument || vectorText || vectorSpreadsheet)
			this._addDebugTool({
				name: 'Vector',
				category: 'Render',
				startsOn: cool.VectorRenderingConfig.isEnabled(),
				keepOnClose: true,
				onAdd: function () {
					self.vectorOn = true;
					RenderManager.reinitialize(self._docLayer._docType);
					RenderManager.updateVectorSections();
					GraphicSelection.drawingSwitched();
					self.updateOfferedTools();
					self.followVectorWithLocalCellCursor();
					app.sectionContainer.requestReDraw();
				},
				onRemove: function () {
					// The tools under this one go while the document is still drawn from
					// vector primitives, and the tile tools come once it is drawn from tiles.
					self.updateOfferedTools();
					self.vectorOn = false;
					RenderManager.reinitialize(self._docLayer._docType);
					RenderManager.updateVectorSections();
					GraphicSelection.drawingSwitched();
					self.updateOfferedTools();
					self.followVectorWithLocalCellCursor();

					// Tell the engine, the kit and the server that this view draws from tiles again.
					if (!RenderManager.drawsFromPrimitives())
						app.socket.sendMessage('commandvalues command=.uno:DrawFromTiles');

					// The manager that draws tiles starts out holding none, and the next
					// request for them waits for something to change the view. Ask now.
					if (!RenderManager.drawsFromPrimitives())
						self._docLayer._requestNewTiles();

					app.sectionContainer.requestReDraw();
				},
			});

		// The geometry of each object is drawn from the vector rendering cache. The tool turns
		// the drawing of that geometry on. The section that holds it is there whenever the
		// document is drawn from vector primitives.
		if (vectorDocument)
			this._addDebugTool({
				name: 'Vector Overlays',
				category: 'Render',
				startsOn: self.renderGeometryOn,
				dependsOn: 'Vector',
				keepOnClose: true,
				onAdd: function () {
					self.renderGeometryOn = true;
					RenderGeometrySection.update();
				},
				onRemove: function () {
					self.renderGeometryOn = false;
					RenderGeometrySection.update();
				},
			});

		// switching it off and on again forgets the looks of shapes kept so far
		if (vectorDocument)
			this._addDebugTool({
				name: 'Keep shape looks',
				category: 'Render',
				startsOn: true,
				dependsOn: 'Vector',
				keepOnClose: true,
				onAdd: function () {
					ClassicShapeCreateContext.keepTheLooks(true);
				},
				onRemove: function () {
					ClassicShapeCreateContext.keepTheLooks(false);
				},
			});

		// Drags of objects run on copies in the engine up to the round trip given; 0 switches
		// them off, as switching the tool off does.
		if (vectorDocument)
			this._addDebugTool({
				name: 'Engine copies of a drag',
				category: 'Render',
				startsOn: CloneInteraction.enabled(),
				dependsOn: 'Vector',
				keepOnClose: true,
				onAdd: function () {
					CloneInteraction.setLimit(self._engineCopiesMs);
				},
				onRemove: function () {
					CloneInteraction.setLimit(0);
				},
				input: {
					value: this._engineCopiesMs,
					min: 0,
					unit: 'ms',
					onChange: function (value: number) {
						self._engineCopiesMs = value;
						CloneInteraction.setLimit(value);
						// the switch shows whether the copies run
						const entry = self._toolEntries.find(
							(item) => item.tool.name === 'Engine copies of a drag',
						);
						if (entry) entry.checkbox.checked = value > 0;
					},
				},
			});

		// Several selected objects show the common handles on the frame round them, the own
		// handles of each object, or both.
		if (vectorDocument)
			this._addDebugChoice(
				'Multiselection',
				'Display',
				'Vector',
				[
					{ value: 'both', label: 'common and own handles' },
					{ value: 'frame', label: 'common handles' },
					{ value: 'each', label: 'own handles' },
				],
				VectorSettings.multiSelection(),
				function (value: string) {
					window.prefs.set('vectorMultiSelection', value);
					GraphicSelection.selectionSection?.refresh();
					app.sectionContainer.requestReDraw();
				},
			);

		// 3D scenes drawn in the client with WebGL instead of the engine's picture of them
		if (vectorDocument)
			this._addDebugTool({
				name: 'Client 3D (WebGL)',
				category: 'Render',
				startsOn: self.webGLOn,
				dependsOn: 'Vector',
				keepOnClose: true,
				onAdd: function () {
					self.webGLOn = true;
					cool.Scene3DPainter.setOn(true);
					app.sectionContainer.requestReDraw();
				},
				onRemove: function () {
					self.webGLOn = false;
					cool.Scene3DPainter.setOn(false);
					app.sectionContainer.requestReDraw();
				},
			});

		// Predicted edits change the vector cache, so the caret that shows
		// them is a Vector tool.
		if (vectorDocument || vectorText || vectorSpreadsheet)
			this._addDebugTool({
				name: 'Predicted caret',
				category: 'Render',
				startsOn: false,
				dependsOn: 'Vector',
				onAdd: function () {
					self.predictedCaretOn = true;
				},
				onRemove: function () {
					self.predictedCaretOn = false;
				},
			});

		// Every redraw draws the pages in view from their primitives.
		if (vectorText)
			this._addDebugTool({
				name: 'Disable cache',
				category: 'Render',
				startsOn: self.vectorCacheOff,
				dependsOn: 'Vector',
				keepOnClose: true,
				onAdd: function () {
					self.vectorCacheOff = true;
					app.sectionContainer.requestReDraw();
				},
				onRemove: function () {
					self.vectorCacheOff = false;
					app.sectionContainer.requestReDraw();
				},
			});

		if (vectorDocument)
			this._addDebugTool({
				name: 'Caret and selection glide',
				category: 'Render',
				startsOn: false,
				dependsOn: 'Vector',
				onAdd: function () {
					self.glideOn = true;
					Cursor.glideTime = self._glideMs;
				},
				onRemove: function () {
					self.glideOn = false;
					Cursor.glideTime = Cursor.usualGlideTime;
				},
				input: {
					value: this._glideMs,
					min: 0,
					unit: 'ms',
					onChange: function (value: number) {
						self._glideMs = value;
						if (self.glideOn) Cursor.glideTime = value;
					},
				},
			});

		this._addDebugTool({
			name: 'Data Overlay',
			category: 'Display',
			startsOn: true,
			onAdd: function () {
				Util.ensureValue(self._painter);
				self.overlayOn = true;
				self._overlayData = {};
				self._painter._addDebugOverlaySection();
				if (self._map._serverLoadTimings) self.dumpServerLoadTimings();
			},
			onRemove: function () {
				Util.ensureValue(self._painter);
				self.overlayOn = false;
				self._overlayData = {};
				self._painter._removeDebugOverlaySection();
			},
		});

		// The client moves the cell cursor locally and reports it to the
		// engine.
		if (docType === 'spreadsheet')
			this._addDebugTool({
				name: 'Local cell cursor',
				category: 'Functionality',
				startsOn: self.localCellCursorOn,
				keepOnClose: true,
				onAdd: function () {
					self.localCellCursorOn = true;
					LocalCellCursor.reportMode(true);
					self.updateOfferedTools();
				},
				onRemove: function () {
					self.updateOfferedTools();
					self.localCellCursorOn = false;
					LocalCellCursor.report();
					LocalCellCursor.reportMode(false);
				},
			});

		if (docType === 'spreadsheet')
			this._addDebugTool({
				name: 'Cell cursor glide',
				category: 'Functionality',
				startsOn: true,
				dependsOn: 'Local cell cursor',
				onAdd: function () {
					self.cellCursorGlideOn = true;
					CellCursorSection.glideTime = self._cellCursorGlideMs;
				},
				onRemove: function () {
					// The cell cursor jumps while the tool is off.
					self.cellCursorGlideOn = false;
					CellCursorSection.glideTime = 0;
				},
				input: {
					value: this._cellCursorGlideMs,
					min: 0,
					unit: 'ms',
					onChange: function (value: number) {
						self._cellCursorGlideMs = value;
						if (self.cellCursorGlideOn) CellCursorSection.glideTime = value;
					},
				},
			});

		this._addDebugTool({
			name: 'Tile Overlays',
			category: 'Display',
			offered: tilesDrawn,
			startsOn: false,
			onAdd: function () {
				Util.ensureValue(self._painter);
				self.tileOverlaysOn = true;
				self._painter.update();
			},
			onRemove: function () {
				Util.ensureValue(self._painter);
				self.tileOverlaysOn = false;
				self._painter.update();
			},
		});

		this._addDebugTool({
			name: 'Tile Invalidations',
			category: 'Display',
			offered: tilesDrawn,
			startsOn: false,
			onAdd: function () {
				self.tileInvalidationsOn = true;
				self._tileInvalidationMessages = new Map();
				self._tileInvalidationId = 0;
				self._tileInvalidationKeypressQueue = [];
				self._tileInvalidationKeypressTimes = self.getTimeArray();
				self._tileInvalidationTimeout();
			},
			onRemove: function () {
				Util.ensureValue(self._painter);
				self.tileInvalidationsOn = false;
				self.clearOverlayMessage('tileInvalidationMessages');
				self.clearOverlayMessage('tileInvalidationTime');
				clearTimeout(self._tileInvalidationTimeoutId);
				self._painter.update();
			},
		});

		this._addDebugTool({
			name: 'Tile data',
			category: 'Display',
			offered: tilesDrawn,
			startsOn: true,
			onAdd: function () {
				self.tileDataOn = true;
				self._tileDataTotalMessages = 0;
				self._tileDataTotalLoads = 0;
				self._tileDataTotalUpdates = 0;
				self._tileDataTotalDeltas = 0;
				self._tileDataTotalInvalidates = 0;
			},
			onRemove: function () {
				self.tileDataOn = false;
				self.clearOverlayMessage('top-tileData');
			},
		});

		/*
		 * Doesn't seem to do anything
		 * TODO: Reenable
		this._addDebugTool({
			name: 'Always Active',
			category: 'Functionality',
			startsOn: false,
			onAdd: function () {
				self._map._debugAlwaysActive = true;
			},
			onRemove: function () {
				self._map._debugAlwaysActive = false;
			},
		});
		*/

		this._addDebugTool({
			name: 'Show Clipboard',
			category: 'Display',
			startsOn: false,
			onAdd: function () {
				self._map._textInput.debug(true);
			},
			onRemove: function () {
				self._map._textInput.debug(false);
			},
		});

		// for a screen reader test in a browser other than Firefox on Linux
		this._addDebugTool({
			name: 'Hit-testable editable',
			category: 'Display',
			startsOn: window.L.A11yTextInput.hitTestableForced,
			keepOnClose: true,
			onAdd: function () {
				window.L.A11yTextInput.forceHitTestable(true);
			},
			onRemove: function () {
				window.L.A11yTextInput.forceHitTestable(false);
			},
		});

		this._addDebugTool({
			name: 'Tile pixel grid section',
			category: 'Display',
			offered: tilesDrawn,
			startsOn: false,
			onAdd: function () {
				Util.ensureValue(self._painter);
				self._painter._addTilePixelGridSection();
			},
			onRemove: function () {
				Util.ensureValue(self._painter);
				self._painter._removeTilePixelGridSection();
			},
		});

		this._addDebugTool({
			name: 'Tile preload map',
			category: 'Display',
			offered: tilesDrawn,
			startsOn: false,
			onAdd: function () {
				Util.ensureValue(self._painter);
				self._painter._addPreloadMap();
			},
			onRemove: function () {
				Util.ensureValue(self._painter);
				self._painter._removePreloadMap();
			},
		});

		if (this._docLayer.isCalc()) {
			this._addDebugTool({
				name: 'Splits section',
				category: 'Display',
				startsOn: false,
				onAdd: function () {
					Util.ensureValue(self._painter);
					self._painter._addSplitsSection();
				},
				onRemove: function () {
					Util.ensureValue(self._painter);
					self._painter._removeSplitsSection();
				},
			});
		}

		this._addDebugTool({
			name: 'Ping',
			category: 'Display',
			startsOn: false,
			onAdd: function () {
				self.pingOn = true;
				self._pingQueue = [];
				self._pingTimes = self.getTimeArray();
				self._pingTimeout();
			},
			onRemove: function () {
				self.pingOn = false;
				self.clearOverlayMessage('rendercount');
				self.clearOverlayMessage('ping');
				clearTimeout(self._pingTimeoutId);
			},
		});

		// A desktop app can open one more view of the same document, as one more user would have,
		// in a window of its own, each time the button is pressed. The views in those windows do
		// not offer it again.
		const secondaryViewsSupported =
			(window.ThisIsTheQtApp ||
				window.ThisIsTheMacOSApp ||
				window.ThisIsTheWindowsApp) &&
			!window.codaRemotePage &&
			window.coolParams.get('secondaryview') !== 'true';
		if (secondaryViewsSupported) {
			this._addDebugAction(
				'Open one more view in a window',
				'Functionality',
				function () {
					window.postMobileMessage('OPENSECONDARYVIEW');
				},
			);
		}

		if (this._docLayer.isCalc()) {
			this._addDebugTool({
				name: 'Disable workers',
				category: 'Display',
				startsOn: false,
				onAdd: function () {
					Util.ensureValue(self._painter);
					app.socket.disableTaskWorkers();
				},
				onRemove: function () {
					Util.ensureValue(self._painter);
				},
			});
		}

		this._addDebugTool({
			name: 'Performance Tracing',
			category: 'Logging',
			startsOn: app.socket.traceEventRecordingToggle,
			onAdd: function () {
				app.socket.setTraceEventLogging(true);
			},
			onRemove: function () {
				app.socket.setTraceEventLogging(false);
			},
		});

		this._addDebugTool({
			name: 'Protocol Logging',
			category: 'Logging',
			startsOn: true,
			onAdd: function () {
				window.setLogging(true);
				app.Log.print();
			},
			onRemove: function () {
				window.setLogging(false);
			},
		});

		this._addDebugTool({
			name: 'Log incoming messages',
			category: 'Logging',
			startsOn: true,
			onAdd: function () {
				self.logIncomingMessages = true;
			},
			onRemove: function () {
				self.logIncomingMessages = false;
			},
		});

		this._addDebugTool({
			name: 'Log outgoing messages',
			category: 'Logging',
			startsOn: true,
			onAdd: function () {
				self.logOutgoingMessages = true;
			},
			onRemove: function () {
				self.logOutgoingMessages = false;
			},
		});

		this._addDebugTool({
			name: 'Log keyboard events',
			category: 'Logging',
			startsOn: true,
			onAdd: function () {
				self.logKeyboardEvents = true;
				self.watchKeysAtTheDocument(true);
			},
			onRemove: function () {
				self.logKeyboardEvents = false;
				self.watchKeysAtTheDocument(false);
			},
		});

		this._addDebugTool({
			name: 'Log Trace',
			category: 'Logging',
			startsOn: false,
			onAdd: function () {
				self.logTrace = true;
			},
			onRemove: function () {
				self.logTrace = false;
			},
		});

		this._addDebugTool({
			name: 'Verbose JSDialog log',
			category: 'Logging',
			startsOn: false,
			onAdd: function () {
				JSDialog.verbose = true;
			},
			onRemove: function () {
				JSDialog.verbose = false;
			},
		});

		this._addDebugTool({
			name: 'Tile Dumping',
			category: 'Logging',
			offered: tilesDrawn,
			startsOn: false,
			onAdd: function () {
				app.socket.sendMessage('toggletiledumping true');
			},
			onRemove: function () {
				app.socket.sendMessage('toggletiledumping false');
			},
		});

		this._addDebugTool({
			name: 'Debug Deltas',
			category: 'Logging',
			offered: tilesDrawn,
			startsOn: false,
			onAdd: function () {
				RenderManager.setDebugDeltas(true);
			},
			onRemove: function () {
				RenderManager.setDebugDeltas(false);
			},
		});

		this._addDebugTool({
			name: 'Event delay watchdog',
			category: 'Logging',
			startsOn: true,
			onAdd: function () {
				self.eventDelayWatchdog = true;
				self._eventDelayTimeout = null;
				self._lastEventDelayTime = 0;
				self._lastEventDelay = 0;
			},
			onRemove: function () {
				self.eventDelayWatchdog = false;
				self.clearOverlayMessage('eventDelayTime');

				if (self._eventDelayTimeout) clearTimeout(self._eventDelayTimeout);
				self._eventDelayTimeout = null;
				delete self._eventDelayWatchStart;
				delete self._lastEventDelayTime;
				delete self._lastEventDelay;
			},
		});

		this._addDebugTool({
			name: 'DOM touching outside task',
			category: 'Logging',
			startsOn: true,
			onAdd: function () {
				self.setupObserver();
				self.exitRAF();
			},
			onRemove: function () {
				self._domObserver.disconnect();
				delete self._domObserver;
			},
		});

		this._addDebugTool({
			name: 'DOM touching - breakpoint',
			category: 'Logging',
			startsOn: false,
			onAdd: function () {
				self._stopOnDomTouching = true;
			},
			onRemove: function () {
				self._stopOnDomTouching = false;
			},
		});

		this._addDebugTool({
			name: 'Typer',
			category: 'Functionality',
			startsOn: false,
			onAdd: function () {
				self._typerLorem =
					'Lorem ipsum dolor sit amet, consectetur adipiscing elit, sed do eiusmod tempor incididunt ut labore et dolore magna aliqua.\n';
				self._typerLoremPos = 0;
				self._typerTimeout();
			},
			onRemove: function () {
				clearTimeout(self._typerTimeoutId);
			},
			input: {
				value: this._typerCharactersPerSecond,
				min: 1,
				unit: 'characters a second',
				onChange: function (value: number) {
					self._typerCharactersPerSecond = value;
				},
			},
		});

		this._addDebugTool({
			name: 'Delay messages',
			category: 'Functionality',
			startsOn: self.messageDelayOn,
			onAdd: function () {
				self.messageDelayOn = true;
				app.socket.enableMessageDelay(self._messageDelayMs);
			},
			onRemove: function () {
				self.messageDelayOn = false;
				app.socket.disableMessageDelay();
			},
			input: {
				// The delay is applied once on send and once on receive, so
				// show the round-trip time: twice the per-direction delay.
				value: this._messageDelayMs * 2,
				min: 0,
				unit: 'ms round trip',
				onChange: function (value: number) {
					self._messageDelayMs = value / 2;
					if (self.messageDelayOn)
						app.socket.setMessageDelay(self._messageDelayMs);
				},
			},
		});

		// The view sends its changes to the engine a few at a time while it draws from the
		// objects, and its typed text while it draws the pages of a text document.
		if (vectorDocument || vectorText)
			this._addDebugTool({
				name: 'Changes in flight',
				category: 'Functionality',
				startsOn: false,
				onAdd: function () {
					self.mostInFlightOn = true;
					ChangeOutbox.setMostInFlight(self._mostInFlight);
				},
				onRemove: function () {
					self.mostInFlightOn = false;
					ChangeOutbox.setMostInFlight(null);
				},
				input: {
					value: this._mostInFlight,
					min: 1,
					unit: 'at a time',
					onChange: function (value: number) {
						self._mostInFlight = value;
						if (self.mostInFlightOn) ChangeOutbox.setMostInFlight(value);
					},
				},
			});

		if (vectorDocument || vectorText)
			this._addDebugTool({
				name: 'Combine typed text',
				category: 'Functionality',
				startsOn: false,
				onAdd: function () {
					self.textWaitOn = true;
					ChangeOutbox.setTextWait(self._textWaitMs);
				},
				onRemove: function () {
					self.textWaitOn = false;
					ChangeOutbox.setTextWait(0);
				},
				input: {
					value: this._textWaitMs,
					min: 0,
					unit: 'ms wait',
					onChange: function (value: number) {
						self._textWaitMs = value;
						if (self.textWaitOn) ChangeOutbox.setTextWait(value);
					},
				},
			});

		this._addDebugTool({
			name: 'Test refetching tiles',
			category: 'Functionality',
			offered: tilesDrawn,
			startsOn: false,
			onAdd: function () {
				BitmapTileManager.setLimitedCacheSize();
			},
			onRemove: function () {
				BitmapTileManager.setDefaultCacheSize();
			},
		});

		this._addDebugTool({
			name: 'Randomize user settings',
			category: 'Functionality',
			startsOn: !!window.coolParams.get('randomUser'),
			onAdd: function () {
				self._randomizeSettings();
			},
			onRemove: function () {
				// do nothing
			},
		});

		this._addDebugTool({
			name: 'Enable automated user',
			category: 'Automated User',
			startsOn: false,
			onAdd: function () {
				self._automatedUserTimeout();
			},
			onRemove: function () {
				clearTimeout(self._automatedUserTimeoutId);
				self._automatedUserTask = undefined;
				self._automatedUserPhase = 0;
			},
		});

		if (this._docLayer.isCalc()) {
			this._addDebugTool({
				name: 'Click, type, delete, cells & formulas',
				category: 'Automated User',
				startsOn: false,
				onAdd: function () {
					self._automatedUserAddTask(
						this.name,
						self._automatedUserTypeCellFormula.bind(self),
					);
				},
				onRemove: function () {
					self._automatedUserRemoveTask(this.name);
				},
			});
		}

		this._addDebugTool({
			name: 'Insert and delete shape',
			category: 'Automated User',
			startsOn: false,
			onAdd: function () {
				self._automatedUserAddTask(
					this.name,
					self._automatedUserInsertTypeShape.bind(self),
				);
			},
			onRemove: function () {
				self._automatedUserRemoveTask(this.name);
			},
		});

		if (this._docLayer.isCalc()) {
			this._addDebugTool({
				name: 'Resize rows and columns',
				category: 'Automated User',
				startsOn: false,
				onAdd: function () {
					self._automatedUserAddTask(
						this.name,
						self._automatedUserResizeRowsColumns.bind(self),
					);
				},
				onRemove: function () {
					self._automatedUserRemoveTask(this.name);
				},
			});
		}

		if (this._docLayer.isCalc()) {
			this._addDebugTool({
				name: 'Insert rows and columns',
				category: 'Automated User',
				startsOn: false,
				onAdd: function () {
					self._automatedUserAddTask(
						this.name,
						self._automatedUserInsertRowsColumns.bind(self),
					);
				},
				onRemove: function () {
					self._automatedUserRemoveTask(this.name);
				},
			});
		}

		if (this._docLayer.isCalc()) {
			this._addDebugTool({
				name: 'Delete rows and columns',
				category: 'Automated User',
				startsOn: false,
				onAdd: function () {
					self._automatedUserAddTask(
						this.name,
						self._automatedUserDeleteRowsColumns.bind(self),
					);
				},
				onRemove: function () {
					self._automatedUserRemoveTask(this.name);
				},
			});
		}
	}

	private _randomizeSettings(): void {
		Util.ensureValue(this._docLayer);
		Util.ensureValue(this._painter);
		// Toggle dark mode
		const isDark = window.prefs.getBoolean('darkTheme');
		if (Math.random() < 0.5) {
			window.app.console.log(
				'Randomize Settings: Toggle dark mode to ' +
					(isDark ? 'Light' : 'Dark'),
			);
			this._map.uiManager.toggleDarkMode();
		} else {
			window.app.console.log(
				'Randomize Settings: Leave dark mode as ' + (isDark ? 'Dark' : 'Light'),
			);
		}

		// Set zoom
		const targetZoom = Math.floor(Math.random() * 9) + 6; // 6 to 14, 50% to 200%
		window.app.console.log('Randomize Settings: Set zoom to ' + targetZoom);
		app.activeDocument.activeLayout.applyZoom(targetZoom);

		// Toggle spell check
		const isSpellCheck =
			this._map['stateChangeHandler'].getItemValue('.uno:SpellOnline');
		if (Math.random() < 0.5) {
			window.app.console.log(
				'Randomize Settings: Toggle spell check to ' +
					(isSpellCheck == 'true' ? 'off' : 'on'),
			);
			this._map.sendUnoCommand('.uno:SpellOnline');
		} else {
			window.app.console.log(
				'Randomize Settings: Leave spell check as ' +
					(isSpellCheck == 'true' ? 'on' : 'off'),
			);
		}

		// Toggle formatting marks
		if (this._docLayer.isWriter()) {
			if (Math.random() < 0.5) {
				window.app.console.log('Randomize Settings: Toggle formatting marks');
				this._map.sendUnoCommand('.uno:ControlCodes');
			} else {
				window.app.console.log('Randomize Settings: Leave formatting marks');
			}
		}

		// Move to different part of sheet
		if (this._docLayer.isCalc()) {
			// Select random position
			const docSize = this._map.getDocSize();
			const maxX = docSize.x; //Math.min(docSize.x, 10000);
			const maxY = docSize.y; //Math.min(docSize.y, 10000);
			const positions = [
				{ x: maxX, y: 0 }, // top right
				{ x: 0, y: maxY }, // bottom left
				{ x: maxX, y: maxY }, // bottom right
				{ x: maxX / 2, y: maxY / 2 }, // center
			];
			const pos = positions[Math.floor(Math.random() * positions.length)];

			// Calculate mouse click position
			const frame = app.activeDocument.activeLayout.frameSize;
			const centerPos = {
				x: pos.x + frame.cX / 2,
				y: pos.y + frame.cY / 2,
			};
			const centerTwips = this._docLayer._pixelsToTwips(centerPos);

			// Perform action
			window.app.console.log(
				'Randomize Settings: Move to ',
				pos,
				' click at ',
				centerPos,
				centerTwips,
			);
			app.map._docLayer.scrollToPos(pos);
			this._docLayer._postMouseEvent(
				'buttondown',
				centerTwips.x,
				centerTwips.y,
				1,
				1,
				0,
			);
			this._docLayer._postMouseEvent(
				'buttonup',
				centerTwips.x,
				centerTwips.y,
				1,
				1,
				0,
			);
		}

		// Toggle sidebar
		if (!this._map._docLoadedOnce) {
			// When first opening the document, initializeSidebar is called
			// 200ms after setup, which would overwrite our randomization.
			// So in this case, wait for sidebar initialization and the
			// response to complete so that we know the current state
			setTimeout(this._randomizeSidebar.bind(this), 1000);
		} else {
			this._randomizeSidebar();
		}

		this._painter.update();
	}

	private _randomizeSidebar(): void {
		Util.ensureValue(this._docLayer);
		let sidebars = ['none', '.uno:SidebarDeck.PropertyDeck', '.uno:Navigator'];
		if (this._docLayer.isImpress()) {
			sidebars = sidebars.concat(['.uno:CustomAnimation', '.uno:ModifyPage']);
		}
		const sidebar = sidebars[Math.floor(Math.random() * sidebars.length)];
		window.app.console.log('Randomize Settings: Target sidebar: ' + sidebar);
		if (this._map.sidebar && this._map.sidebar.isVisible()) {
			// There is currently a sidebar
			const currentSidebar = this._map.sidebar.getTargetDeck();
			if (sidebar == 'none') {
				window.app.console.log('Randomize Settings: Remove sidebar');
				// Send message for existing sidebar to remove it
				this._map.sendUnoCommand(currentSidebar);
			} else if (sidebar == currentSidebar) {
				window.app.console.log(
					'Randomize Settings: Leave sidebar as ' + sidebar,
				);
			} else {
				window.app.console.log(
					'Randomize Settings: Switch sidebar to ' + sidebar,
				);
				this._map.sendUnoCommand(sidebar);
			}
		} else {
			// Sidebar currently hidden
			// eslint-disable-next-line no-lonely-if
			if (sidebar == 'none') {
				window.app.console.log('Randomize Settings: Leave sidebar off');
			} else {
				window.app.console.log('Randomize Settings: Open sidebar ' + sidebar);
				this._map.sendUnoCommand(sidebar);
			}
		}
	}

	private _automatedUserAddTask(
		name: string,
		taskFn: (pn: number) => number,
	): void {
		// task function takes phase number, returns waitTime
		// When waitTime == 0, task is done.

		// Save taskFn
		this._automatedUserTasks[name] = taskFn;
		// Add to queue
		if (!this._automatedUserQueue.includes(name)) {
			this._automatedUserQueue.push(name);
		}
	}

	private _automatedUserRemoveTask(name: string): void {
		// Don't bother deleting function from _debugAutomatedUserTasks
		// Remove from queue
		if (this._automatedUserQueue.includes(name)) {
			this._automatedUserQueue.splice(
				this._automatedUserQueue.indexOf(name),
				1,
			);
		}
	}

	private _automatedUserTimeout(): void {
		if (!this._automatedUserTask) {
			// Not in the middle of a task, pick a new one
			window.app.console.log(
				'Automated User: Pick a new task. Current queue: ',
				this._automatedUserQueue,
			);
			this._automatedUserTask = this._automatedUserQueue.shift();
			this._automatedUserPhase = 0;
		}

		if (this._automatedUserTask && this._automatedUserPhase == 0) {
			window.app.console.log(
				'Automated User: Starting task ' + this._automatedUserTask,
			);
			// Re-enqueue task
			this._automatedUserQueue.push(this._automatedUserTask);
		}

		if (this._automatedUserTask) {
			window.app.console.log(
				'Automated User: Current task: ' +
					this._automatedUserTask +
					' Current phase: ' +
					this._automatedUserPhase,
			);
			const taskFn = this._automatedUserTasks[this._automatedUserTask];
			const waitTime = taskFn(this._automatedUserPhase);
			this._automatedUserPhase++;
			if (waitTime == 0) {
				window.app.console.log(
					'Automated User: Task complete: ' + this._automatedUserTask,
				);
				this._automatedUserTask = undefined;
				this._automatedUserPhase = 0;
			}
			this._automatedUserTimeoutId = setTimeout(
				this._automatedUserTimeout.bind(this),
				waitTime,
			);
		} else {
			window.app.console.log('Automated User: Waiting for tasks');
			// Nothing in queue, check again in 1s
			this._automatedUserTimeoutId = setTimeout(
				this._automatedUserTimeout.bind(this),
				1000,
			);
		}
	}

	private _automatedUserTypeCellFormula(phase: number): number {
		Util.ensureValue(this._docLayer);
		let waitTime = 0;
		switch (phase) {
			case 0:
				{
					window.app.console.log('Automated User: Click in center');
					const center = app.activeDocument.activeLayout.viewedRectangle.center;
					this._docLayer._postMouseEvent(
						'buttondown',
						center[0],
						center[1],
						1,
						1,
						0,
					);
					this._docLayer._postMouseEvent(
						'buttonup',
						center[0],
						center[1],
						1,
						1,
						0,
					);
					waitTime = 500;
				}
				break;
			case 1:
				{
					window.app.console.log('Automated User: Type text');
					this._typeText('asdf\nqwer\n', 100);
					waitTime = 1000;
				}
				break;
			case 2:
				{
					window.app.console.log('Automated User: Click formula bar');
					this._map.sendUnoCommand('.uno:StartFormula');
					waitTime = 500;
				}
				break;
			case 3:
				{
					window.app.console.log('Automated User: Type formula');
					this._typeText('A1\n', 100);
					waitTime = 1000;
				}
				break;
			case 4:
				{
					window.app.console.log('Automated User: Delete row');
					this._docLayer.postKeyboardEvent('input', 0, 1025); //up
					this._docLayer.postKeyboardEvent('input', 0, 1025); //up
					this._map.sendUnoCommand('.uno:DeleteRows');
					waitTime = 1000;
				}
				break;
			case 5:
				{
					window.app.console.log('Automated User: Delete cells');
					app.socket.sendMessage('removetextcontext id=0 before=0 after=1'); //delete
					this._docLayer.postKeyboardEvent('input', 0, 1025); //up
					app.socket.sendMessage('removetextcontext id=0 before=0 after=1'); //delete
					waitTime = 500;
				}
				break;
		}
		return waitTime;
	}

	private _automatedUserInsertTypeShape(phase: number): number {
		Util.ensureValue(this._docLayer);
		let waitTime = 0;
		switch (phase) {
			case 0:
				{
					window.app.console.log('Automated User: Insert Shape');
					const shapes = ['rectangle', 'circle', 'diamond', 'pentagon'];
					const shape = shapes[Math.floor(Math.random() * shapes.length)];
					this._map.sendUnoCommand('.uno:BasicShapes.' + shape);
					waitTime = 1000;
				}
				break;
			case 1:
				{
					window.app.console.log('Automated User: Type in Shape');
					this._docLayer.postKeyboardEvent('input', 0, 1280); // enter to select text
					this._typeText('textinshape', 100);
					waitTime = 1500;
				}
				break;
			case 2:
				{
					window.app.console.log('Automated User: Type Escape');
					this._docLayer.postKeyboardEvent('input', 0, 1281); // esc
					waitTime = 500;
				}
				break;
			case 3:
				{
					window.app.console.log('Automated User: Select Shape');
					const center = app.activeDocument.activeLayout.viewedRectangle.center;
					this._docLayer._postMouseEvent(
						'buttondown',
						center[0],
						center[1],
						1,
						1,
						0,
					);
					this._docLayer._postMouseEvent(
						'buttonup',
						center[0],
						center[1],
						1,
						1,
						0,
					);
					waitTime = 1000;
				}
				break;
			case 4:
				{
					window.app.console.log('Automated User: Delete Shape');
					app.socket.sendMessage('removetextcontext id=0 before=0 after=1');
					waitTime = 1000;
				}
				break;
		}
		return waitTime;
	}

	private _automatedUserResizeRowsColumns(phase: number): number {
		let waitTime = 0;
		switch (phase) {
			case 0:
				{
					window.app.console.log('Automated User: Resize row smaller');
					// Not necessary here, but nice to highlight the row being changed
					app.sectionContainer
						.getSectionWithName('row header')
						._selectRow(1, 0);
					this._map.sendUnoCommand(
						'.uno:RowHeight {"RowHeight":{"type":"unsigned short","value":200},"Row":{"type":"long","value":2}}',
					);
					waitTime = 2000;
				}
				break;
			case 1:
				{
					window.app.console.log('Automated User: Resize row larger');
					// Not necessary here, but nice to highlight the row being changed
					app.sectionContainer
						.getSectionWithName('row header')
						._selectRow(1, 0);
					this._map.sendUnoCommand(
						'.uno:RowHeight {"RowHeight":{"type":"unsigned short","value":2000},"Row":{"type":"long","value":2}}',
					);
					waitTime = 2000;
				}
				break;
			case 2:
				{
					window.app.console.log('Automated User: Resize row auto');
					// Selecting row is necessary here
					app.sectionContainer
						.getSectionWithName('row header')
						._selectRow(1, 0);
					this._map.sendUnoCommand(
						'.uno:SetOptimalRowHeight {"aExtraHeight":{"type":"unsigned short","value":0}}',
					);
					waitTime = 2000;
				}
				break;
			case 3:
				{
					window.app.console.log('Automated User: Resize column smaller');
					// Not necessary here, but nice to highlight the column being changed
					app.sectionContainer
						.getSectionWithName('column header')
						._selectColumn(1, 0);
					this._map.sendUnoCommand(
						'.uno:ColumnWidth {"ColumnWidth":{"type":"unsigned short","value":400},"Column":{"type":"long","value":2}}',
					);
					waitTime = 2000;
				}
				break;
			case 4:
				{
					window.app.console.log('Automated User: Resize column larger');
					// Not necessary here, but nice to highlight the column being changed
					app.sectionContainer
						.getSectionWithName('column header')
						._selectColumn(1, 0);
					this._map.sendUnoCommand(
						'.uno:ColumnWidth {"ColumnWidth":{"type":"unsigned short","value":8000},"Column":{"type":"long","value":2}}',
					);
					waitTime = 2000;
				}
				break;
			case 5:
				{
					window.app.console.log('Automated User: Resize column auto');
					// Selecting column is necessary here
					app.sectionContainer
						.getSectionWithName('column header')
						._selectColumn(1, 0);
					this._map.sendUnoCommand(
						'.uno:SetOptimalColumnWidth {"aExtraWidth":{"type":"unsigned short","value":200}}',
					);
					waitTime = 2000;
				}
				break;
		}
		return waitTime;
	}

	private _automatedUserInsertRowsColumns(phase: number): number {
		let waitTime = 0;
		switch (phase) {
			case 0:
				{
					window.app.console.log('Automated User: Insert row');
					// Select just this row first, doesn't work if multiple rows are selected
					app.sectionContainer
						.getSectionWithName('row header')
						._selectRow(1, 0);
					app.sectionContainer
						.getSectionWithName('row header')
						.insertRowAbove(1);
					waitTime = 2000;
				}
				break;
			case 1:
				{
					window.app.console.log('Automated User: Delete column');
					// Select just this column first, doesn't work if multiple columns are selected
					app.sectionContainer
						.getSectionWithName('column header')
						._selectColumn(1, 0);
					app.sectionContainer
						.getSectionWithName('column header')
						.insertColumnBefore(1);
					waitTime = 2000;
				}
				break;
		}
		return waitTime;
	}

	private _automatedUserDeleteRowsColumns(phase: number): number {
		let waitTime = 0;
		switch (phase) {
			case 0:
				{
					window.app.console.log('Automated User: Delete row');
					// Select just this row first, otherwise multiple rows could get deleted
					app.sectionContainer
						.getSectionWithName('row header')
						._selectRow(1, 0);
					app.sectionContainer.getSectionWithName('row header').deleteRow(1);
					waitTime = 2000;
				}
				break;
			case 1:
				{
					window.app.console.log('Automated User: Delete column');
					// Select just this column first, otherwise multiple columns could get deleted
					app.sectionContainer
						.getSectionWithName('column header')
						._selectColumn(1, 0);
					app.sectionContainer
						.getSectionWithName('column header')
						.deleteColumn(1);
					waitTime = 2000;
				}
				break;
		}
		return waitTime;
	}

	// The typer types only while the document has the focus, at an uneven pace. Each pause is
	// between half and one and a half times the average one.
	private _typerTimeout() {
		const textInput = this._map._textInput;
		if (textInput && document.activeElement === textInput.activeElement()) {
			this._typeKey(
				this._typerLorem.charAt(this._typerLoremPos % this._typerLorem.length),
			);
			this._typerLoremPos++;
		}
		const averagePause = 1000 / this._typerCharactersPerSecond;
		this._typerTimeoutId = setTimeout(
			this._typerTimeout.bind(this),
			averagePause * (0.5 + Math.random()),
		);
	}

	// Types the character as a real key does: a keydown, the insert by the browser with its
	// beforeinput and input events, and a keyup. A newline is Enter.
	private _typeKey(character: string): void {
		if (this.tileInvalidationsOn) {
			this.addTileInvalidationKeypress();
		}
		const target = this._map._textInput.activeElement();
		const enter = character === '\n';
		const key = enter ? 'Enter' : character;
		const keyCode = DebugManager._legacyKeyCode(character);
		const press = (type: string) => {
			const event = new KeyboardEvent(type, {
				key: key,
				code: DebugManager._physicalKeyName(character),
				shiftKey: character !== character.toLowerCase(),
				bubbles: true,
				cancelable: true,
			});
			Object.defineProperty(event, 'keyCode', { get: () => keyCode });
			Object.defineProperty(event, 'which', { get: () => keyCode });
			return target.dispatchEvent(event);
		};

		// A cancelled keydown inserts nothing, as in the browser.
		if (press('keydown')) {
			if (enter) document.execCommand('insertParagraph');
			else document.execCommand('insertText', false, character);
		}
		press('keyup');
	}

	// The legacy keyCode of the key for the character on a US keyboard, or 0.
	private static _legacyKeyCode(character: string): number {
		const punctuation: { [character: string]: number } = {
			',': 188,
			'.': 190,
			'-': 189,
			';': 186,
			'/': 191,
			"'": 222,
		};
		if (character === '\n') return 13;
		if (character in punctuation) return punctuation[character];
		const upper = character.toUpperCase();
		if (/^[A-Z0-9 ]$/.test(upper)) return upper.charCodeAt(0);
		return 0;
	}

	// The code of the key for the character on a US keyboard, or an empty string.
	private static _physicalKeyName(character: string): string {
		const names: { [character: string]: string } = {
			'\n': 'Enter',
			' ': 'Space',
			',': 'Comma',
			'.': 'Period',
			'-': 'Minus',
			';': 'Semicolon',
			'/': 'Slash',
			"'": 'Quote',
		};
		if (character in names) return names[character];
		const upper = character.toUpperCase();
		if (/^[A-Z]$/.test(upper)) return 'Key' + upper;
		if (/^[0-9]$/.test(upper)) return 'Digit' + upper;
		return '';
	}

	private _typeText(text: string, delayMs: number) {
		for (let i = 0; i < text.length; i++) {
			if (delayMs) {
				setTimeout(
					window.L.bind(this._typeChar, this, text.charCodeAt(i)),
					i * delayMs,
				);
			} else {
				this._typeChar(text.charCodeAt(i));
			}
		}
	}

	private _typeChar(charCode: number): void {
		Util.ensureValue(this._docLayer);
		if (this.tileInvalidationsOn) {
			this.addTileInvalidationKeypress();
		}
		if (charCode === '\n'.charCodeAt(0)) {
			this._docLayer.postKeyboardEvent('input', 0, 1280);
		} else {
			this._docLayer.postKeyboardEvent('input', charCode, 0);
		}
	}

	public setOverlayMessage(id: string, message: string): void {
		if (this.overlayOn) {
			this._overlayData[id] = message;
		}
	}

	public clearOverlayMessage(id: string): void {
		if (this.overlayOn && this._overlayData[id]) {
			delete this._overlayData[id];
		}
	}

	public getOverlayMessages(): any {
		if (this.tileDataOn) this._tileDataUpdateOverlay();

		return this._overlayData;
	}

	public getTimeArray(): DebugTimeArray {
		return {
			count: 0,
			ms: 0,
			best: Number.MAX_SAFE_INTEGER,
			worst: 0,
			date: 0,
		};
	}

	public updateTimeArray(times: DebugTimeArray, value: number) {
		if (value < times.best) {
			times.best = value;
		}
		if (value > times.worst) {
			times.worst = value;
		}
		times.ms += value;
		times.count++;
		return (
			'best: ' +
			times.best +
			' ms, worst: ' +
			times.worst +
			' ms, avg: ' +
			Math.round(times.ms / times.count) +
			' ms, last: ' +
			value +
			' ms'
		);
	}

	private _tileDataUpdateOverlay(): void {
		const messages = this._tileDataTotalMessages;
		const loads = this._tileDataTotalLoads;
		const deltas = this._tileDataTotalDeltas;
		const updates = this._tileDataTotalUpdates;
		const invalidates = this._tileDataTotalInvalidates;
		this.setOverlayMessage(
			'top-tileData',
			'Total tile messages: ' +
				messages +
				'\n' +
				'loads: ' +
				loads +
				' ' +
				'deltas: ' +
				deltas +
				' ' +
				'updates: ' +
				updates +
				'\n' +
				'invalidates: ' +
				invalidates +
				'\n' +
				'Tile update waste: ' +
				Math.round((100.0 * updates) / (updates + deltas)) +
				'%\n' +
				'New Tile ratio: ' +
				Math.round((100.0 * loads) / (loads + updates + deltas)) +
				'%',
		);
	}

	/// Count a frame of vector data and show the totals in the data overlay.
	public vectorDataAdd(
		kind: VectorDataKind,
		compressed: number,
		json: number,
		pushed: boolean,
	): void {
		const frames = (): VectorFrameCount => ({
			frames: 0,
			compressed: 0,
			smallest: Number.MAX_SAFE_INTEGER,
			largest: 0,
		});
		const add = (into: VectorFrameCount): void => {
			into.frames++;
			into.compressed += compressed;
			into.smallest = Math.min(into.smallest, compressed);
			into.largest = Math.max(into.largest, compressed);
		};
		let count = this._vectorData.get(kind);
		if (!count) {
			count = { all: frames(), json: 0, pushed: frames() };
			this._vectorData.set(kind, count);
		}
		add(count.all);
		count.json += json;
		if (pushed) add(count.pushed);
		if (!this.overlayOn) return;

		const bytes = DebugManager._formatBytes;
		const sizes = (held: VectorFrameCount): string =>
			bytes(held.compressed) +
			', smallest ' +
			bytes(held.smallest) +
			', largest ' +
			bytes(held.largest);
		const names: Array<[VectorDataKind, string]> = [
			['content', 'Vector content'],
			['font', 'Vector fonts'],
			['graphics', 'Vector graphics'],
		];
		const lines: string[] = [];
		for (const [name, label] of names) {
			const held = this._vectorData.get(name);
			if (!held) continue;
			const ratio =
				held.all.compressed > 0 ?
					(held.json / held.all.compressed).toFixed(1)
				:	'-';
			lines.push(
				label +
					': ' +
					held.all.frames +
					' frames, ' +
					sizes(held.all) +
					', JSON ' +
					bytes(held.json) +
					' (' +
					ratio +
					':1)',
			);
			if (held.pushed.frames)
				lines.push(
					'  pushed deltas: ' + held.pushed.frames + ', ' + sizes(held.pushed),
				);
		}
		this.setOverlayMessage('top-vectorData', lines.join('\n'));
	}

	private static _formatBytes(bytes: number): string {
		if (bytes < 1024) return bytes + ' B';
		if (bytes < 1024 * 1024) return (bytes / 1024).toFixed(1) + ' KB';
		return (bytes / (1024 * 1024)).toFixed(1) + ' MB';
	}

	public tileDataAddMessage(): void {
		this._tileDataTotalMessages++;
	}

	public tileDataAddLoad(): void {
		this._tileDataTotalLoads++;
	}

	public tileDataAddUpdate(): void {
		this._tileDataTotalUpdates++;
	}

	public tileDataAddDelta(): void {
		this._tileDataTotalDeltas++;
	}

	public tileDataAddInvalidate(): void {
		this._tileDataTotalInvalidates++;
	}

	private _tileInvalidationTimeout(): void {
		const keys = this._tileInvalidationMessages.keys();
		for (const key of keys) {
			if (key < this._tileInvalidationId - 5) {
				this._tileInvalidationMessages.delete(key);
			}
		}
		this._tileInvalidationTimeoutId = setTimeout(
			window.L.bind(this._tileInvalidationTimeout, this),
			50,
		);
	}

	// key press times will be paired with the invalidation messages
	public addTileInvalidationKeypress(): void {
		if (!this.tileInvalidationsOn) {
			return;
		}
		this._tileInvalidationKeypressQueue.push(+new Date());
	}

	public addTileInvalidationMessage(message: string): void {
		if (!this.tileInvalidationsOn) {
			return;
		}

		this._tileInvalidationMessages.set(this._tileInvalidationId - 1, message);

		let messages = '';
		for (
			let i = this._tileInvalidationId - 1;
			i > this._tileInvalidationId - 6;
			i--
		) {
			if (i >= 0 && this._tileInvalidationMessages.has(i)) {
				messages +=
					'' + i + ': ' + this._tileInvalidationMessages.get(i) + '\n';
			}
		}
		this.setOverlayMessage('tileInvalidationMessages', messages);
	}

	public addTileInvalidationRectangle(
		rectangleArray: number[] /* [x, y, width, height] in twips */,
		command: string,
	): void {
		Util.ensureValue(this._docLayer);
		if (!this.tileInvalidationsOn) {
			return;
		}

		const signX = this._docLayer.isCalcRTL() ? -1 : 1;

		const absTopLeftTwips = cool.Point.toPoint(
			rectangleArray[0] * signX,
			rectangleArray[1],
		);
		const absBottomRightTwips = cool.Point.toPoint(
			(rectangleArray[0] + rectangleArray[2]) * signX,
			rectangleArray[1] + rectangleArray[3],
		);

		this._tileInvalidationMessages.set(this._tileInvalidationId, command);
		this._tileInvalidationId++;

		const x = absTopLeftTwips.x * app.twipsToPixels;
		const y = absTopLeftTwips.y * app.twipsToPixels;
		const w = (absBottomRightTwips.x - absTopLeftTwips.x) * app.twipsToPixels;
		const h = (absBottomRightTwips.y - absTopLeftTwips.y) * app.twipsToPixels;
		InvalidationRectangleSection.setRectangle(x, y, w, h);

		// There is not always an invalidation for every keypress.
		// Keypresses at the front of the queue that are older than 1s
		// are probably stale and should be ignored.
		const now = +new Date();
		let oldestKeypress: number | undefined;
		do {
			oldestKeypress = this._tileInvalidationKeypressQueue.shift();
		} while (oldestKeypress && now - oldestKeypress > 1000);
		if (oldestKeypress) {
			const timeText = this.updateTimeArray(
				this._tileInvalidationKeypressTimes,
				now - oldestKeypress,
			);
			this.setOverlayMessage(
				'tileInvalidationTime',
				'Tile invalidation time: ' + timeText,
			);
		}
	}

	private _pingTimeout(): void {
		// pings will be paired with the pong messages
		this._pingQueue.push(+new Date());
		app.socket.sendMessage('ping');
		this._pingTimeoutId = setTimeout(this._pingTimeout.bind(this), 2000);
	}

	public dumpServerLoadTimings(): void {
		const t = this._map._serverLoadTimings;
		if (!t) return;
		if (!this.overlayOn) return;

		const entries = Object.keys(t)
			.map((k) => ({ key: k, us: t[k] }))
			.sort((a, b) => a.us - b.us);

		window.app.console.group('Server load timings (steady_clock us)');
		let prev = entries.length ? entries[0].us : 0;
		for (const e of entries) {
			const delta = e.us - prev;
			window.app.console.log(
				e.key.padEnd(24, ' ') +
					' ' +
					String(e.us).padStart(16, ' ') +
					' us (+' +
					(delta / 1000).toFixed(3) +
					' ms)',
			);
			prev = e.us;
		}
		window.app.console.groupEnd();

		const first = entries.length ? entries[0].us : 0;
		const lines = entries.map(
			(e) => e.key + '=' + ((e.us - first) / 1000).toFixed(1) + 'ms',
		);
		this.setOverlayMessage(
			'serverLoadTimings',
			'Server load: ' + lines.join(' '),
		);
	}

	public reportPong(rendercount: number): void {
		if (!this.pingOn) {
			return;
		}

		// TODO: move rendercount from pong to tile data tool
		this.setOverlayMessage(
			'rendercount',
			'Server rendered tiles: ' + rendercount,
		);

		const oldestPing = this._pingQueue.shift();
		if (oldestPing) {
			const now = +new Date();
			const timeText = this._map._debug.updateTimeArray(
				this._pingTimes,
				now - oldestPing,
			);
			this.setOverlayMessage('ping', 'Server ping time: ' + timeText);
		}
	}

	public timeEventDelay(): void {
		if (!this.eventDelayWatchdog || this._eventDelayTimeout !== null) return;

		this._eventDelayWatchStart = performance.now();
		this._eventDelayTimeout = setTimeout(() => {
			Util.ensureValue(this._eventDelayWatchStart);
			this._eventDelayTimeout = null;
			this.reportEventDelay(performance.now() - this._eventDelayWatchStart);
		}, 0);
	}

	public reportEventDelay(delayMs: number): void {
		if (!this.eventDelayWatchdog) return;

		// a hidden tab clamps timers to ~1Hz, so the setTimeout(0) reports a false ~1s delay
		if (document.hidden) return;

		// Time in ms to prefer showing a large, slow event handling time
		const slow_time_display_timeout = 3000;

		// Threshold above which event handling is considered 'slow', in ms
		const slow_time_threshold = 50;

		// Threshold above which event handling is considered to be catastrophically slow, in ms
		const very_slow_time_threshold = 250;

		const currentTime = performance.now();
		Util.ensureValue(this._lastEventDelay);
		Util.ensureValue(this._lastEventDelayTime);
		if (
			this._lastEventDelay < slow_time_threshold ||
			delayMs > this._lastEventDelay ||
			currentTime - this._lastEventDelayTime > slow_time_display_timeout
		) {
			this._lastEventDelayTime = currentTime;
			this._lastEventDelay = delayMs;
			this.setOverlayMessage(
				'top-eventDelayTime',
				'Event handling delay: ' + Math.ceil(delayMs) + 'ms',
			);

			if (delayMs > very_slow_time_threshold && !window.L.Browser.cypressTest) {
				const msg = _(
					'Event handling has been delayed for an unexpectedly long time: {0}ms',
				);
				this._map.uiManager.showInfoModal(
					'cool_alert',
					'',
					msg.replace('{0}', delayMs.toString()),
					'',
					_('OK'),
				);
			}
		}
	}
}

app.DebugManager = DebugManager;
