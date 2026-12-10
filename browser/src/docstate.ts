/* global Proxy _ */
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
	Shouldn't have any functions defined. See "docstatefunctions.js" for state functions.
	Class definitions can be added into "definitions" property and used like in below examples:
		* app.sectionContainer.addSection(new app.definitions.CellFillMarkerSection());
		* var cellFillSection = new app.definitions.CellFillMarkerSection();
*/
(window.app as any) = {
	/*
	 * These are from <vcl/keycodes.h>. Correspond to the published
	 * com::sun::star::awt::KeyModifier constants, left-shifted by 12.
	 */
	UNOModifier: {
		SHIFT: 4096,
		CTRL: 8192,
		ALT: 16384,
		CTRLMAC: 32768,
	},
	JSButtons: {
		left: 1,
		middle: 4,
		right: 2,
	},
	LOButtons: {
		left: 1,
		middle: 2,
		right: 4,
	},
	CSections: {},
	activeDocument: null, // Active document manager.
	zoomControl: null, // ZoomControl section; assigned in DocumentBase.
	definitions: {}, // Class instances are created using definitions under this variable.
	dpiScale: window.devicePixelRatio,
	roundedDpiScale: Math.round(window.devicePixelRatio),
	canvasSize: null, // To be assigned SimplePoint.
	viewId: null, // Unique view id of the user.
	isAdminUser: null, // Is admin on the integrator side - used eg. to show update warnings
	calc: {
		maxColumnCount: 16384, // Calc MAXCOLCOUNT (sc/inc/address.hxx).
		maxRowCount: 1048576, // Calc MAXROWCOUNT (sc/inc/address.hxx).
		cellCursor: {
			address: null, // To be assigned SimplePoint.
			visible: false,
			rectangle: null, // To be assigned SimpleRectangle.
			sheet: -1, // The sheet that the cell cursor was last set on.
		},
		decimalSeparator: null, // Current cell's decimal separator.
		otherCellCursors: {},
		splitCoordinate: null, // SimplePoint.
		documentInventory: null, // The sheet inventories that the client holds; assigned in CalcTileLayer.
		partHashes: null, // the engine's hash of each sheet, from the status message
		partIds: null, // the id of each sheet as a vector part, from the status message
		filterPopupCell: null, // The cell a filter popup belongs to: { popupId, column, row }.
		partWithActiveSheetView: -1, // Default part index with an active sheet view, or -1 if none.
		vectorManager: null, // Holds the cells drawn from vector primitives, once a view draws from them.
	},
	impress: {
		partList: null, // Info for parts.
		sections: null as Array<{
			name: string;
			id?: string;
			startIndex: number;
			slideCount: number;
		}> | null,
		hasOverviewPage: false, //Whether the file has an overview page
		previewRects: null as Array<{ part: number; rectangle: any }> | null, // Canvas-space preview rectangles, twips.
		previewEditMode: {
			active: false,
			part: -1,
			rectangle: null as any, // The entered preview's canvas rectangle, twips.
			slideWidth: 0, // Slide size in twips, for building slide-space rectangles.
			slideHeight: 0,
		},
		previewShapeSelection: null as any, // Canvas-space rectangle of the preview-selected shape.
		selectedPreviewPart: -1, // Part whose preview is the current graphic selection on the overview page, or -1.
		notesMode: false, // Opposite of "NormalMultiPaneGUI".
		savedViewMode: null as string | null, // Remembered view mode ('normal'|'notes'|'master') for this document, sent by the server on load.
		twipsCorrection: 0.567, // There is a constant ratio between tiletwips and impress page twips. For now, this seems safe to use.
	},
	writer: {
		compareDocumentProperties: null,
		compareDocumentOldFileName: null,
		savedViewMode: null as string | null, // Remembered view mode ('multipage'|'normal') for this document, sent by the server on load.
	},
	map: null, // Make map object a part of this.
	util: null, // Attach the Util class.
	LOUtil: null, // Attach the LOUtil class.
	Evented: null, // Attach the Evented class.
	Log: null, // Attach Logger instance.
	DebugManager: null, // Attach DebugManager class.
	dispatcher: null, // A Dispatcher class instance is assigned to this.
	layoutingService: null, // Instance of a service processing squashed DOM updates.
	serverConnectionService: null, // Service which coordinates operations on the integration events.
	twipsToPixels: 0, // Twips to pixels multiplier, according to the current zoom level.
	pixelsToTwips: 0, // Pixels to twips multiplier, according to the current zoom level.
	accessibilityState: false, // If accessibility was enabled by user
	UI: {
		language: {
			fromURL: window.langParam, // This is set in global.js.
			fromBrowser: window.L.Browser.lang, // Again in global.js.
			notebookbarAccessibility: null,
		},
		horizontalRuler: null, // HRuler instance that is used in Writer, Impress and Draw.
		verticalRuler: null, // VRuler instance that is used in Writer.
	},
	file: {
		editComment: false,
		allowManageRedlines: false,
		readOnly: true,
		permission: 'readonly',
		// The permission this client asks for when it opens a connection: edit or readonly.
		requestedPermission: 'readonly',
		modified: false, // Whether the document currently has unsaved changes.
		disableSidebar: false,
		textCursor: {
			visible: false,

			/*
				Starts as null, so we can see if the first invalidation happened or not.
				This is a simpleRectangle.
				One should consider this as a document object coordinate as in CanvasSectionContainer.
				This gives the coordinate relative to the document, not relative to the UI.
			*/
			rectangle: null, // SimpleRectangle.
			logical: null, // { paragraph, index } once a cursor message carries it.
			anchor: null, // { paragraph, index } of the selection's other end.
			object: null, // The id of the text frame or drawing object holding the caret.
		},
		// The sequence number of the newest input message, 0 before any. See cool.InputSequence.
		inputSequence: 0,
		fileBasedView: false, // (draw-impress only) Default is false. For read-only documents, user can view all parts at once. In that case, this variable is set to "true".
		writer: {
			pageRectangleList: [], // Array of arrays: [x, y, w, h] (as usual) // twips only. Pixels will be calculated on the fly. Corresponding pixels may change too often.
			// The ids of the pages, in the order of pageRectangleList. An id names its page for as
			// long as the page exists.
			pageIds: [],
		},
		viewModeExtensions: '',
		// True when the file is a hybrid PDF, a PDF that carries the document it was made from.
		// Such a file is edited as that document.
		isHybridPDF: false,
		masterDocument: false, // Whether the engine says the document is a master document.
	},
	following: {
		// describes which cursor we follow with the view
		mode: 'none', // none | user | editor
		viewId: -1, // viewId of currently followed user
	},
	tile: {
		size: null, // SimplePoint.
		count: null, // To be assigned: the tiles held in the browser.
	},
	exportFormats: [], // formats the document can be exported to, see ExportFormats.ts
	socket: window.app.socket,
	console: window.app.console,

	// Below 2 are related to document. I guess we can move these into "file" property.
	languages: [], // all available languages, fetched from core
	favouriteLanguages: [
		'de-DE',
		'en-US',
		'en-GB',
		'es-ES',
		'fr-FR',
		'it',
		'nl-NL',
		'pt-BR',
		'pt-PT',
		'ru',
	],
	colorNames: null,
	colorPalettes: {
		// Core sends the colors of these palettes in the colorpalettes message.
		StandardColors: { name: _('Standard'), colors: [] },
		ThemeColors: { name: _('Theme colors'), colors: [] },
		DocumentColors: { name: _('Document colors'), colors: [] },
	},
	tableStyles: null, // TableStylesService
	tableStyleGallery: null, // TableStyleGalleryService
	onboardingTour: null, // OnboardingTourController, the tour that introduces the screen
	colorLastSelection: {}, // last used colors for uno commands

	serverAudit: null, // contains list of warnings / errors detected on the server instance

	events: new DocEvents(),

	showNavigator: false, // ShowNavigator class instance is assigned to this.

	// Below are only used for Cypress tests
	allDialogs: undefined, // List of UNO commands for dialogs
	a11yValidator: undefined, // Accessibility validator
	serverInfo: {
		coolwsdVersion: '',
		coolwsdHash: '',
		serverId: '',
		osInfo: '',
		wsdOptions: '',
	},
};

var activateValidation = false;

if (activateValidation) {
	/*
	For debugging purposes.

	* Easier debugging.
	* Value range checks.

	It logs the changes of the variables of "window.app" object.
	This provides debugging of window.app object and makes easier use of these global states of the document.
	window.app object can contain cursor position etc. variables related to document state.
	One needs to only watch the data structure and add new variables into related sub-object (file, view, tile etc.).

	This validator also enables global data validation.
	If a variable of window.app should stay in a specified range:
		* One can add a check for that variable into "set" function below.
	This validation feature may also be useful with Cypress tests and Javascript unit tests.

	This first version only contains the logging of the changes.
*/
	var validator = {
		set: function (obj: any, prop: string, value: any) {
			// The default behavior to store the value
			obj[prop] = value;
			console.log('window.app property changed: ' + prop, value);
			// Indicate success
			return true;
		},
	};

	window.app = new Proxy(window.app, validator);
	window.app.file = new Proxy(window.app.file, validator);
}

window.JSDialog = { verbose: false }; // initialize jsdialog module
window.SlideShow = {}; // initialize slideshow module
