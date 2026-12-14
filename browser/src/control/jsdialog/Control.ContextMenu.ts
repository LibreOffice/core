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

interface PositionInterface {
	x: number;
	y: number;
}

interface MenuEntry {
	enabled: string;
	type: string;
	text?: string;
	menu?: MenuEntry[];
	command: string;
	checked?: string;
	checktype?: string;
	icon?: string;
	translated?: boolean; // text given translated, e.g. holding a name from the document
}

interface CtxtCommandEntry {
	name: string;
	isHtmlName: boolean;
	icon?: string;
	checked?: boolean;
	command?: string;
	items?: Record<string, CtxtValueType>;
	callback?: () => void;
}

type CtxtValueType = CtxtCommandEntry | string;

interface MenuCfg {
	entries: Array<ComboBoxEntry>;
	innerCallback: JSDialogMenuCallback;
}

class ContextMenuControl extends JSControl {
	private _prevMousePos: PositionInterface | null = null;
	private _currMousePos: PositionInterface | null = null;
	public static readonly menuID: string = 'jsd-context-menu';
	public static readonly generateVideoPoster: string =
		'.uno:GenerateVideoPoster';
	// Opens the user's dictionaries in the Options dialog.
	private static readonly editDictionariesCommand = 'dictionarysettings';
	private _menuID: string = ContextMenuControl.menuID;
	private _menuPosID: string = 'canvas-context-menupos';
	private _menuPosEl: HTMLElement | null = null;
	private _autoFillContextMenu: boolean = false;
	private _spellingContextMenu: boolean = false;
	// The editengine widget that had the focus when the menu arrived, or null.
	private _editEngine: HTMLElement | null = null;
	// The objects at the caret with an entry in the menu, indexed as their entries.
	private _anchoredObjects: Array<{
		name: string;
		objectName: string;
		kind: string;
	}> = [];
	public hasContextMenu: boolean = false;
	/// The fingers on the screen, as the last touch event counted them.
	private _fingersDown: number = 0;
	/// The menu for the mobile wizard that waits until the last finger is lifted; null where none
	/// waits.
	private _waitingMenu: any = null;

	constructor(options?: Record<string, any>) {
		super(options);
		this.options.allowlist = JSDialog.MenuCommands.allowlist;
		this.options.mobileDenylist = JSDialog.MenuCommands.mobileDenylist;
	}

	public onAdd(map: MapInterface): HTMLElement | null {
		this._prevMousePos = null;
		this._autoFillContextMenu = false;

		map._contextMenu = this;
		map.on('locontextmenu', this._onContextMenu, this);
		map.on('mousedown', this._onMouseDown, this);
		map.on('mouseup', this._onMouseUp, this);
		map.on('keydown', this._onKeyDown, this);
		map.on('closepopups', this._onClosePopup, this);

		const followTheFingers = (event: Event) =>
			this._followTheFingers(event as TouchEvent);
		for (const type of ['touchstart', 'touchend', 'touchcancel'])
			document.addEventListener(type, followTheFingers, {
				capture: true,
				passive: true,
			});
		return null;
	}

	/*
		Counts the fingers on the screen at every touch, before anything else handles it. Once the
		last finger is lifted, the menu that waits for that is shown in the wizard, in a layouting
		task, after the touch has reached the document.
	*/
	private _followTheFingers(event: TouchEvent): void {
		this._fingersDown = event.touches.length;
		if (this._fingersDown > 0 || !this._waitingMenu) return;
		const menuData = this._waitingMenu;
		this._waitingMenu = null;
		app.layoutingService.appendLayoutingTask(() =>
			this._showInTheWizard(menuData),
		);
	}

	private _showInTheWizard(menuData: any): void {
		window.contextMenuWizard = true;
		this._map?.fire('mobilewizard', { data: menuData });
	}

	private _onClosePopup() {
		if (!this.hasContextMenu) {
			return;
		}

		if (this._autoFillContextMenu) {
			this._autoFillContextMenu = false;
			app.map._docLayer._resetReferencesMarks();
		}
		this.hasContextMenu = false;

		// Escape or a click outside closes the menu on its own and returns the focus to where it
		// was before the menu opened, for example the notes, so the focus stays there.
		if (!JSDialog.IsDropdownOpen(this._menuID)) return;

		JSDialog.CloseDropdown(this._menuID);

		// Give the stolen focus back to map
		app.map.focus();
	}

	private _onMouseDown(): void {
		if (app.activeDocument && app.activeDocument.mouseControl)
			this._prevMousePos =
				app.activeDocument.mouseControl.getMousePagePosition();

		this._onClosePopup();
	}

	private _onMouseUp(): void {
		if (app.activeDocument && app.activeDocument.mouseControl)
			this._currMousePos =
				app.activeDocument.mouseControl.getMousePagePosition();
	}

	private _onKeyDown(e: Event) {
		if ((e as any).originalEvent.keyCode === 27 /* ESC */) {
			this._onClosePopup();
		}
	}

	private _onContextMenu(obj: any): void {
		Util.ensureValue(this._map);
		const map = this._map;

		const keyboardInvoked = obj.mouse === 'false';

		const active = document.activeElement;
		this._editEngine = active ? active.closest('.ui-editengine') : null;

		if (!map.isEditMode()) {
			return;
		}

		this._amendContextMenuData(obj);
		this._takeTheStatesGivenHere(obj.menu);
		this._appendContributedContextMenuItems(obj.menu);

		const contextMenu = this._createContextMenuStructure(obj);

		if (Object.keys(contextMenu).length == 0) {
			// We can sometimes end up filtering out everything in the menu ... in this case, there's nothing to display
			return;
		}

		this._spellingContextMenu = false;
		this._autoFillContextMenu = false;
		for (const menuItem in contextMenu) {
			if (menuItem.indexOf('.uno:SpellCheckIgnore') !== -1) {
				this._spellingContextMenu = true;
				break;
			} else if (menuItem.indexOf('.uno:AutoFill') !== -1) {
				// we should close the autofill preview popup before open autofill context menu
				map.fire('closeautofillpreviewpopup');
				this._autoFillContextMenu = true;
				break;
			}
		}

		if (window.mode.phoneView()) {
			const insertCommentEntry = contextMenu['.uno:InsertAnnotation'];
			if (insertCommentEntry && typeof insertCommentEntry !== 'string')
				insertCommentEntry.callback = () => app.map.insertComment();
			const posterEntry = contextMenu[ContextMenuControl.generateVideoPoster];
			if (posterEntry && typeof posterEntry !== 'string')
				posterEntry.callback = () => this._generateVideoPoster();
			const editPointsEntry = contextMenu[SelectionSection.pathPointsCommand];
			if (editPointsEntry && typeof editPointsEntry !== 'string')
				editPointsEntry.callback = () =>
					app.dispatcher.dispatch(SelectionSection.pathPointsCommand);
			const dictionariesEntry =
				contextMenu[ContextMenuControl.editDictionariesCommand];
			if (dictionariesEntry && typeof dictionariesEntry !== 'string')
				dictionariesEntry.callback = () =>
					app.dispatcher.dispatch(ContextMenuControl.editDictionariesCommand);
			const menuData =
				window.L.Control.JSDialogBuilder.getMenuStructureForMobileWizard(
					contextMenu,
					true,
					'',
				);
			// The wizard takes the lower part of the screen, and the document moves and shrinks for
			// it. While a finger is on the screen, the wizard waits until the finger is lifted, so
			// the long press that asked for the menu ends where it began on the document.
			if (this._fingersDown > 0) this._waitingMenu = menuData;
			else this._showInTheWizard(menuData);
		} else {
			this._addMenu(contextMenu, keyboardInvoked);
			$('#' + this._menuPosID).focus();
			this.hasContextMenu = true;
		}
	}

	private _addMenu(
		contextMenu: Record<string, CtxtValueType>,
		keyboardInvoked: boolean,
	): void {
		Util.ensureValue(this._map);
		const map = this._map;
		Util.ensureValue(app.activeDocument);
		Util.ensureValue(app.activeDocument.mouseControl);
		const container = document.getElementById('canvas-container');
		Util.ensureValue(container);
		// The menu of an editengine widget opens at the mouse when the mouse opened it, and at the
		// caret otherwise.
		// A keyboard-opened menu is placed at the caret or active cell, falling
		// back to the mouse when there is no visible cursor.
		const position =
			(this._editEngine && this._getEditEngineMenuPosition(container)) ||
			(keyboardInvoked &&
				app.activeDocument.mouseControl.getCursorCanvasPosition()) ||
			app.activeDocument.mouseControl.getMouseCanvasPosition();
		Util.ensureValue(position);
		if (!this._menuPosEl) {
			this._menuPosEl = document.createElement('div');
			this._menuPosEl.id = this._menuPosID;
			container.append(this._menuPosEl);
		}
		const menuPosEl = this._menuPosEl;
		menuPosEl.style.position = 'absolute';
		menuPosEl.style.zIndex = '1500';
		menuPosEl.style.left = position.x + 'px';
		menuPosEl.style.top = position.y + 'px';
		// An editengine widget is told when its menu opens and when it closes.
		const onEditEngineMenu = (this._editEngine as any)?.onEditEngineMenu;
		(menuPosEl as any)._onDropDown = onEditEngineMenu || null;
		const entries = this._getMenuEntries(contextMenu);
		const callback = (
			objectType: string,
			eventType: string,
			object: any,
			data: any,
			entry: JSBuilder | MenuDefinition,
		): boolean => {
			const key = (entry as MenuDefinition).id;
			if (key === '.uno:InsertAnnotation') {
				app.map.insertComment();
				return false;
			}

			if (key === ContextMenuControl.generateVideoPoster) {
				this._generateVideoPoster();
				this._map?.focus();
				return false;
			}

			if (key === 'saveimagetowopi') {
				const ext = GraphicSelection.graphicExtension() ?? 'png';
				map.openSaveAs(ext, true);
				return false;
			}

			if (key.startsWith('ext:')) {
				app.dispatcher.dispatch(key);
				this._map?.focus();
				return false;
			}

			if (key === SelectionSection.pathPointsCommand) {
				app.dispatcher.dispatch(key);
				this._map?.focus();
				return false;
			}

			if (key === ContextMenuControl.editDictionariesCommand) {
				app.dispatcher.dispatch(key);
				return false;
			}

			if (key.startsWith('anchoredobject-')) {
				const index = parseInt(key.substring('anchoredobject-'.length));
				const object = this._anchoredObjects[index];
				if (object) this._selectAnchoredObject(object);
				return false;
			}

			if (key === 'fitslidetoview') {
				app.dispatcher.dispatch('fitslidetoview', {
					part: app.impress.selectedPreviewPart,
				});
				this._map?.focus();
				return false;
			}

			// The command of an editengine menu applies to that widget, so the widget has the
			// focus again before the command goes out, and keeps it.
			if (this._editEngine) this._editEngine.focus();

			const unoentry = entry as MenuDefinition;
			Util.ensureValue(unoentry.uno);
			const uno =
				unoentry.uno.indexOf('.uno:') === 0 ?
					unoentry.uno
				:	'.uno:' + unoentry.uno;
			if (
				app.map._clip === undefined ||
				!app.map._clip.filterExecCopyPaste(uno)
			) {
				if (uno === '.uno:OpenHyperlinkOnCursor')
					app.map._docLayer.followNextCursorJump();
				app.map.sendUnoCommand(uno);
				// For spelling context menu we need to remove selection
				if (this._spellingContextMenu) app.map._docLayer._clearSelections();
			}

			if (!this._editEngine) this._map?.focus();
			return false;
		};

		JSDialog.OpenDropdown(
			this._menuID,
			menuPosEl,
			entries,
			callback,
			'',
			false,
			true /* earlyCallbackCall? */,
			// When opened from the keyboard, select and focus the first entry
			// so the arrow keys work at once. A right-click opens with no entry
			// preselected.
			!keyboardInvoked /* noDefaultSelection? */,
		);
	}

	// The point of the last mouse press in the editengine widget, or the bottom left of its caret
	// when a key was pressed after it, relative to the container.
	private _getEditEngineMenuPosition(
		container: HTMLElement,
	): PositionInterface | null {
		const origin = container.getBoundingClientRect();
		const mouse = (this._editEngine as any)?.editEngineMousePoint;
		if (mouse) return { x: mouse.x - origin.left, y: mouse.y - origin.top };

		const selection = window.getSelection();
		if (!selection || selection.rangeCount === 0) return null;

		const range = selection.getRangeAt(0);
		let caret = range.getBoundingClientRect();
		// A caret on an empty line has no box, so the line places the menu.
		if (!caret.height) {
			const node = range.startContainer;
			const line = node instanceof Element ? node : node.parentElement;
			if (line) caret = line.getBoundingClientRect();
		}
		return { x: caret.left - origin.left, y: caret.bottom - origin.top };
	}

	private _getMenuEntries(
		contextMenu: Record<string, CtxtValueType>,
	): MenuDefinition[] {
		const entries: MenuDefinition[] = [];
		for (const [command, value] of Object.entries(contextMenu)) {
			if (typeof value === 'string') {
				entries.push({
					id: command,
					type: 'separator',
				});
				continue;
			}

			if (!value.items) {
				// Shortcut is set only on leaf entries. Submenu entries use the
				// .ui-has-menu fixed-column grid with a chevron in the trailing
				// column, leaving no room for a shortcut span.
				entries.push({
					id: command,
					uno: command,
					type: 'comboboxentry',
					text: value.name,
					img: value.icon || command,
					class:
						this._commandClass(command) +
						(value.checked ? ' context-menu-checked' : ''),
					shortcut: JSDialog.ShortcutsUtil.getShortcutText(command),
				});
				continue;
			}

			const items = this._getMenuEntries(value.items);
			entries.push({
				id: command,
				uno: command,
				type: 'comboboxentry',
				text: value.name,
				items: items,
				img: command,
				class: this._commandClass(value.command || command),
			});
		}

		return entries;
	}

	private _commandClass(command: string): string {
		// allow only latin characters and numbers in a class name we generate
		return command.replace(/[^a-zA-Z0-9]/g, '');
	}

	/*
		A view that draws from the objects gives itself the states of the commands it works out
		from the selection, and the menu offers those as the toolbar does; the engine's own
		selection may lag behind the client's.
	*/
	private _takeTheStatesGivenHere(menu: MenuEntry[] | undefined): void {
		if (!menu || !RenderManager.drawsFromObjects()) return;

		let states: { [command: string]: boolean } | null = null;
		for (const item of menu) {
			if (item.menu) this._takeTheStatesGivenHere(item.menu);
			if (item.type !== 'command') continue;
			if (!Interaction.statesGivenHere.includes(item.command)) continue;

			states = states ?? Interaction.context().commandStates();
			item.enabled = states[item.command] ? 'true' : 'false';
		}
	}

	// In a menu opened from the keyboard, first a submenu with an entry for each object at the
	// caret, see getAnchoredObjectsAtCaret
	private _addAnchoredObjectEntries(obj: any): void {
		this._anchoredObjects = [];
		if (
			obj.mouse !== 'false' ||
			window.mode.phoneView() ||
			this._editEngine ||
			GraphicSelection.hasActiveSelection()
		)
			return;
		const input = app.map._textInput;
		if (!input || !input.getAnchoredObjectsAtCaret) return;
		this._anchoredObjects = input.getAnchoredObjectsAtCaret();
		if (!this._anchoredObjects.length) return;
		const entries: MenuEntry[] = this._anchoredObjects.map((object, index) => ({
			text: object.name || object.objectName,
			translated: true,
			type: 'command',
			command: 'anchoredobject-' + index,
			enabled: 'true',
		}));
		obj.menu.splice(
			0,
			0,
			{
				// TRANSLATORS: the submenu lists the objects at the caret, an entry selects one
				text: _('Select Object'),
				translated: true,
				type: 'menu',
				command: 'anchoredobjects',
				enabled: 'true',
				menu: entries,
			},
			{ type: 'separator', command: '', enabled: 'true' },
		);
	}

	// Selects the object as Shift+F4 does.
	private _selectAnchoredObject(object: {
		objectName: string;
		kind: string;
	}): void {
		const type =
			object.kind === 'frame' ? 'frame'
			: ['object', 'formula', 'chart'].includes(object.kind) ? 'ole'
			: 'graphic';
		// the dispatcher decodes the argument, and the jump decodes the mark again
		const mark = encodeURIComponent(object.objectName + '|' + type);
		app.map.sendUnoCommand(
			'.uno:JumpToMark?Bookmark:string=' + encodeURIComponent(mark),
		);
		// the jump puts the cursor in the text of a text frame, which Escape leaves for the frame
		if (type === 'frame') {
			const docLayer = app.map._docLayer;
			docLayer.postKeyboardEvent('input', 0, UNOKey.ESCAPE);
			docLayer.postKeyboardEvent('up', 0, UNOKey.ESCAPE);
		}
	}

	// The unique id of the first marked object, or NaN when nothing is marked.
	private _markedObjectId(): number {
		return Number(GraphicSelection.extraInfo?.id);
	}

	private _generateVideoPoster(): void {
		app.map._docLayer._videoPosterManager?.generate(this._markedObjectId());
	}

	private _amendContextMenuData(obj: any): void {
		this._addAnchoredObjectEntries(obj);

		// The menu of an editengine widget leaves out special paste formats and comments.
		if (this._editEngine) {
			const excluded = ['.uno:PasteSpecialMenu', '.uno:InsertAnnotation'];
			obj.menu = obj.menu.filter(
				(item: MenuEntry) => excluded.indexOf(item.command) === -1,
			);
		}

		// The engine offers to generate the preview image of a marked video without one. This view
		// plays the video to make the image, so the entry stays only where it can play that video
		// and send the image.
		const videoPosterManager = app.map._docLayer._videoPosterManager;
		obj.menu = obj.menu.filter(
			(item: MenuEntry) =>
				item.command !== ContextMenuControl.generateVideoPoster ||
				(videoPosterManager &&
					videoPosterManager.canGenerate(this._markedObjectId())),
		);

		// Add a 'delete' entry  for graphic selection on desktop and mobile device (in browser or app).
		if (GraphicSelection.hasActiveSelection()) {
			const menu: MenuEntry[] = obj.menu;
			let insertIndex = -1;
			menu.forEach(function (item: MenuEntry, index: number) {
				if (item.command === '.uno:Paste') {
					insertIndex = index + 1;
				}
			});

			if (insertIndex != -1) {
				menu.splice(insertIndex, 0, {
					text: _('Delete'),
					type: 'command',
					command: '.uno:Delete',
					enabled: 'true',
				});
			}

			Util.ensureValue(this._map);
			// Add "Save Image to Server" after SaveGraphic when WOPI supports save-as
			if (!this._map['wopi'].UserCanNotWriteRelative) {
				let saveGraphicIndex = -1;
				menu.forEach((item: MenuEntry, index: number) => {
					if (item.command === '.uno:SaveGraphic') {
						saveGraphicIndex = index + 1;
					}
				});

				if (saveGraphicIndex != -1) {
					menu.splice(saveGraphicIndex, 0, {
						text: _('Save Image to Server'),
						type: 'command',
						command: 'saveimagetowopi',
						enabled: 'true',
					});
				}
			}
		}

		// On the canvas the client draws itself, the client edits the points of a path. The
		// engine's Edit Points entry becomes the switch that shows them or hides them again, in
		// its place. An entry hidden with the Hide_Command postmessage stays hidden, and an entry
		// the engine disables stays disabled.
		const engineEditPoints = '.uno:ToggleObjectBezierMode';
		if (
			cool.VectorRenderingConfig.isEnabled() &&
			GraphicSelection.isOnePath() &&
			!this._map?.uiManager.hiddenCommands[engineEditPoints]
		) {
			const menu: MenuEntry[] = obj.menu;
			const editPoints = menu.findIndex(
				(item: MenuEntry) => item.command === engineEditPoints,
			);
			if (editPoints !== -1) {
				const shown = GraphicSelection.selectionSection?.pathPointsAreShown();
				menu[editPoints] = {
					text: _('Edit Points'),
					type: 'command',
					command: SelectionSection.pathPointsCommand,
					enabled: menu[editPoints].enabled,
					icon: 'lc_toggleobjectbeziermode.svg',
					checktype: 'checkmark',
					checked: shown ? 'true' : 'false',
				};
			}
		}

		this._addEditDictionariesEntry(obj.menu);

		// On the overview page a right click on a preview selects it; offer to fit that
		// preview to the view.
		if (
			app.map._docLayer._docType === 'presentation' &&
			app.impress.hasOverviewPage &&
			app.map._docLayer._selectedPart === 0 &&
			!app.impress.previewEditMode.active &&
			app.impress.selectedPreviewPart >= 1
		) {
			obj.menu.splice(0, 0, {
				text: _('Fit slide to view'),
				type: 'command',
				command: 'fitslidetoview',
				enabled: 'true',
			});
		}
	}

	// The menu of a misspelled word offers to edit the dictionaries right after
	// the entry that adds the word to one, where the Options dialog can be opened.
	private _addEditDictionariesEntry(menu: MenuEntry[]): void {
		if (!app.LOUtil.canOpenSettings()) return;
		const isAddToDictionary = (item: MenuEntry): boolean =>
			!!item.command && item.command.startsWith('.uno:AddToWordbook');
		const index = menu.findIndex(
			(item: MenuEntry) =>
				isAddToDictionary(item) ||
				(item.type === 'menu' &&
					!!item.menu &&
					item.menu.some(isAddToDictionary)),
		);
		if (index === -1) return;
		menu.splice(index + 1, 0, {
			text: _('Edit Dictionaries...'),
			type: 'command',
			command: ContextMenuControl.editDictionariesCommand,
			enabled: 'true',
			translated: true,
		});
	}

	// Appends each loaded extension's contributes.contextMenu entries to the raw menu
	// array sent by core, before it is turned into the render structure. Every
	// extension that contributes at least one matching entry gets its own trailing
	// group, separated from what came before by one separator - an extension never
	// gets to place an entry among the document's own items. A leading separator
	// with nothing before it (the first extension's own separator, when core sent no
	// items at all) is dropped by _createContextMenuStructure's own separator
	// handling, so this never has to special-case an empty starting menu.
	private _appendContributedContextMenuItems(menu: MenuEntry[]): void {
		if (!window.enableExperimentalFeatures) return;
		const hasTextSelection = !!(
			app.activeDocument && app.activeDocument.activeView.hasTextSelection
		);
		const hasImageSelection = GraphicSelection.hasActiveSelection();
		const matchesContext = (contexts?: string[]): boolean => {
			if (!contexts || contexts.length === 0) return true;
			return contexts.some((context) => {
				if (context === 'text-selection') return hasTextSelection;
				if (context === 'image') return hasImageSelection;
				return false;
			});
		};

		const exts = app.map._extensions || {};
		Object.keys(exts)
			.sort()
			.forEach((extId) => {
				const manifest = exts[extId].options.manifest;
				const contributed =
					manifest.contributes && manifest.contributes.contextMenu;
				if (!contributed || !contributed.length) return;
				const commands = manifest.contributes.commands || [];
				const baseUrl = exts[extId].options.baseUrl;
				let addedSeparator = false;
				contributed.forEach((contextMenuEntry: any) => {
					if (!matchesContext(contextMenuEntry.contexts)) return;
					const command = commands.filter(
						(c: { id: string }) => c.id === contextMenuEntry.command,
					)[0];
					if (!command) {
						console.warn(
							'extension ' +
								extId +
								': context menu references unknown command "' +
								contextMenuEntry.command +
								'"',
						);
						return;
					}
					if (!addedSeparator) {
						menu.push({ type: 'separator', command: '', enabled: 'true' });
						addedSeparator = true;
					}
					menu.push({
						text: command.title,
						type: 'command',
						command: 'ext:' + extId + ':' + contextMenuEntry.command,
						enabled: 'true',
						icon: command.icon ? baseUrl + command.icon : undefined,
					});
				});
			});
	}

	/// Whether the entry is a checkmark or radio entry that is checked.
	private static isChecked(item: MenuEntry): boolean {
		return (
			(item.checktype === 'checkmark' || item.checktype === 'radio') &&
			item.checked === 'true'
		);
	}

	private _createContextMenuStructure(obj: any): Record<string, CtxtValueType> {
		Util.ensureValue(this._map);
		const docType: string = this._map.getDocType();
		const contextMenu: Record<string, any> = {};
		let sepIdx = 1;
		let itemName: string;
		let subMenuIdx = 1;
		let isLastItemText = false;
		const menu: MenuEntry[] = obj.menu;
		for (const idx in menu) {
			const item = menu[idx];
			if (item.enabled === 'false') {
				continue;
			}

			// If the command was hidden with the Hide_Command postmessage...
			if (this._map.uiManager.hiddenCommands[item.command]) {
				continue;
			}

			// The Paste Special submenu becomes one entry that opens the Paste Special dialog, with
			// the icon of that command.
			if (
				item.type === 'menu' &&
				item.command === '.uno:PasteSpecialMenu' &&
				item.menu &&
				item.menu.length
			) {
				item.text = _('Paste Special');
				item.command = '.uno:PasteSpecial';
				item.icon = undefined;
				item.type = item.menu[0].type;
				item.menu = undefined;
			}

			if (
				item.type === 'command' &&
				item.command === '.uno:AutoFill?Copy:bool=true'
			)
				item.text = _('Copy Cells');

			if (
				item.type === 'command' &&
				item.command === '.uno:AutoFill?Copy:bool=false'
			)
				item.text = _('Fill Series');

			if (item.type === 'separator') {
				if (isLastItemText) {
					contextMenu['sep' + sepIdx++] = '';
				}
				isLastItemText = false;
			} else if (item.type === 'command') {
				// A command that isn't a UNO command carries its own display text (and
				// optionally its own icon) directly, rather than one looked up from a
				// UNO command name.
				if (item.command && !item.command.startsWith('.uno:')) {
					Util.ensureValue(item.text);
					itemName = item.text;
					contextMenu[item.command] = {
						name: item.translated ? itemName : _(itemName),
						isHtmlName: false,
					};
					if (item.icon) contextMenu[item.command].icon = item.icon;
					if (ContextMenuControl.isChecked(item))
						contextMenu[item.command].checked = true;
					isLastItemText = true;
					continue;
				}

				// Only show allowlisted items
				// Command name (excluding '.uno:') starts from index = 5
				let commandName = item.command.substring(5);

				// Command might have paramateres (e.g. .uno:SpellCheckIgnore?Type:string=Grammar)
				let hasParam = false;
				if (commandName.indexOf('?') !== -1) {
					commandName = commandName.substring(0, commandName.indexOf('?'));
					hasParam = true;
				}

				// We use a special character dialog in spelling context menu with a parameter
				if (commandName === 'FontDialog' && !hasParam) continue;

				Util.ensureValue(this.options.allowlist);
				Util.ensureValue(this.options.mobileDenylist);
				if (
					commandName !== 'None' &&
					this.options.allowlist.general.indexOf(commandName) === -1 &&
					(this._map['wopi'].HideChangeTrackingControls ||
						this.options.allowlist.tracking.indexOf(commandName) === -1) &&
					!(
						docType === 'text' &&
						this.options.allowlist.text.indexOf(commandName) !== -1
					) &&
					!(
						docType === 'spreadsheet' &&
						this.options.allowlist.spreadsheet.indexOf(commandName) !== -1
					) &&
					!(
						docType === 'presentation' &&
						this.options.allowlist.presentation.indexOf(commandName) !== -1
					) &&
					!(
						docType === 'drawing' &&
						this.options.allowlist.drawing.indexOf(commandName) !== -1
					)
				) {
					continue;
				}

				if (
					window.mode.phoneView() &&
					this.options.mobileDenylist.indexOf(commandName) !== -1
				)
					continue;

				if (commandName == 'None' && !item.text) continue;

				if (
					hasParam ||
					commandName === 'None' ||
					commandName === 'FontDialogForParagraph' ||
					commandName === 'Delete' ||
					commandName == 'PasteSpecial' ||
					commandName === 'UpdateCurIndex' ||
					commandName === 'RemoveTableOf' ||
					commandName === 'EditCurIndex' ||
					commandName === 'EditQrCode'
				) {
					Util.ensureValue(item.text);
					// These commands have a custom item.text, don't overwrite
					// that with a label based on 'item.command'.
					itemName = window.removeAccessKey(item.text);
					itemName = itemName.replace(' ', '\u00a0');
				} else {
					// Get the translated text associated with the command
					itemName = _UNO(item.command, docType, true);
				}

				contextMenu[item.command] = {
					name: _(itemName),
					isHtmlName: true,
				};

				// The engine names the icon of an item that has one, e.g. the
				// sentence checker's icon on the message of a grammar error.
				if (item.icon) contextMenu[item.command].icon = item.icon;

				// A checked entry keeps its icon, the menu marks the state on it.
				if (ContextMenuControl.isChecked(item))
					contextMenu[item.command].checked = true;

				isLastItemText = true;
			} else if (item.type === 'menu') {
				Util.ensureValue(item.text);
				itemName = item.text;
				const submenu = this._createContextMenuStructure(item);
				// ignore submenus with all items disabled
				if (Object.keys(submenu).length === 0) {
					continue;
				}

				contextMenu['submenu' + subMenuIdx++] = {
					name: (item.translated ? itemName : _(itemName))
						.replace(/\(~[A-Za-z]\)/, '')
						.replace('~', ''),
					command: item.command,
					items: submenu,
				};
				isLastItemText = true;
			}
		}

		// Remove separator, if present, at the end
		const lastItem =
			Object.keys(contextMenu)[Object.keys(contextMenu).length - 1];
		if (lastItem !== undefined && lastItem.startsWith('sep')) {
			delete contextMenu[lastItem];
		}

		return contextMenu;
	}
}
