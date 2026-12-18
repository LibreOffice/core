// @ts-strict-ignore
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
 * JSDialog.TreeView - tree view widget with or without header
 *
 * Example JSON:
 * a) without header
 * {
 *     id: 'id',
 *     type: 'treelistbox',
 *     entries: [
 *         { row: 0, text: 'first entry', collapsed: true, children: [ { row: 1, text: 'first subentry' } ] },
 *         { row: 2, text: 'second entry', selected: true, state: false, ondemand: true }
 *     ]
 *     hideIfEmpty: true // hide treelistbox if entries array is empty
 * }
 *
 * b) with headers
 * {
 *     id: 'id',
 *     type: 'treelistbox',
 *     headers: [ { text: 'first column' }, { text: 'second' }],
 *     entries: [
 *         { row: 0, columns [ { text: 'a' }, { collapsed: 'collapsedIcon.svg' }, { collapsedimage: '<BASE64 encoded PNG>' } ] },
 *         { row: 1, columns [ { link: 'http://example.com' }, { expanded: 'expandedIcon.svg' }, selected: true ]}
 *     ]
 * }
 *
 * c) with header and is a tree, not a list
 * {
 *     id: 'id',
 *     type: 'treelistbox',
 *     headers: [ { text: 'first column' }, { text: 'second' }],
 *     entries: [
 *         { row: 0, columns [ { text: 'a' }, { collapsed: 'collapsedIcon.svg' } ] },
 *         { row: 1, columns [ { text: 'a' }, { collapsed: 'collapsedIcon.svg' }, { expandedimage: '<BASE64 encoded PNG>' } ],
 * 			   children: [
 *                 { row: 2, columns [ { text: 'a2' }, { expanded: 'expandedIcon.svg' }, selected: true ]}
 *             ]
 *         },
 *     ]
 * }
 *
 * 'row' property is used in the callback to differentiate entries
 * 'state' property defines if entry has the checkbox (false/true), when is missing - no checkbox
 * 'enabled' property defines if entry checkbox is enabled
 * 'ondemand' property can be set to provide nodes lazy loading
 * 'collapsed' property means, this entry have childrens, but they are not visible, because
 *             this branch is collapsed.
 * 'totalEntries' property is the number of rows of a long flat list, whose 'entries' are only
 *             its first rows, its last rows and the rows around the row of the last 'showrows'
 * 'longestEntry' property comes with 'totalEntries', the length of the longest text of the list
 */

declare var JSDialog: any;

// A row of a list, or the gap for the rows of a long list that are not loaded.
interface TreeRowElement extends HTMLElement {
	_row?: number | string; // the row, or the first row of the gap
	_rowCount?: number; // gap only: the number of its rows
}

// TODO: remove this hack
var lastClickHelperRow: string | number = -1;
var lastClickHelperId = '';
// TODO: remove this hack

class TreeViewControl {
	_isRealTree: boolean;
	_isListbox: boolean;
	_containerRole: string;
	_container: HTMLElement;
	_tbody: HTMLElement;
	_thead: HTMLElement = null;
	_columns: number;
	_maxColumnsIncludingState: number = 0;
	_gridModeCache: boolean | undefined;
	_hasState: boolean;
	// A tree with headers puts the expander of each row in a column of the grid
	// that the headers share.
	_hasExpanderColumn: boolean;
	_hasIcon: boolean;
	_toggleColumns: Set<number> = new Set<number>();
	// A flat list of rows that hold one selection element and one text. Each row
	// is laid out on its own, so the cost of a row is the same for any list length.
	_isSimpleList: boolean;
	_isNavigator: boolean;
	_singleClickActivate: boolean;
	_filterTimer: ReturnType<typeof setTimeout>;
	// Type-ahead keystrokes accumulated since the last pause.
	_typeAheadText: string = '';
	_typeAheadTimer: ReturnType<typeof setTimeout>;
	_rows: Map<string, HTMLElement>;
	// Keyboard "active cell" column index within the current row.
	// Only meaningful in grid mode; the marker class follows row focus
	// so the user sees one highlighted cell at all times.
	_activeColumn: number = 0;
	_rowGapObserver: IntersectionObserver = null;
	_rowGaps: Array<TreeRowElement> = [];
	_requestedRow: number = -1;
	// The searches for typed text in a long list that wait for the redraw that answers them.
	_findingRows: number = 0;
	// What each row of a long list was built from, as JSON, by row number. A redraw compares
	// with these, as the model of the dialog has the new entries by then.
	_builtEntries: Map<string, string> = new Map<string, string>();
	readonly PAGE_ENTRY_PREFIX = '-$#~';
	readonly PAGE_ENTRY_SUFFIX = '~#$-';
	readonly PAGE_DIVIDER_ROW_CLASS = 'page-divider-row';
	// Idle time after which the accumulated type-ahead text is cleared, in milliseconds.
	readonly TYPE_AHEAD_RESET_TIMEOUT = 1000;
	// The rows of a gap are asked for when the row this far from it comes into view. It is
	// less than ROWS_AT_EACH_END and than half of ROWS_IN_PART in svtabbx.cxx, so that such a
	// row exists on both sides of a gap.
	readonly ROWS_LOADED_AHEAD = 50;

	// Lazy-evaluated: at construction/build time the container isn't in
	// the DOM yet, so closest() returns null. Only cache once connected,
	// otherwise an early access (e.g. during build()) would latch a wrong
	// `false` for the widget's whole lifetime.
	get _gridMode(): boolean {
		if (this._gridModeCache !== undefined) return this._gridModeCache;
		const isGrid = !!this._container.closest('#ChartDataDialog');
		// Only cache once connected; a detached early access (e.g. during
		// build()) must not latch its `false` for the widget's lifetime.
		if (this._container.isConnected) this._gridModeCache = isGrid;
		return isGrid;
	}

	constructor(data: TreeWidgetJSON, builder: JSBuilder) {
		this._container = window.L.DomUtil.create(
			'div',
			builder.options.cssClass + ' ui-treeview',
		);
		this._container.id = data.id;
		this._rows = new Map<string, HTMLElement>();
		JSDialog.SetupA11yLabelForNonLabelableElement(
			this._container,
			data,
			builder,
		);
	}

	get Container() {
		return this._container;
	}

	setActiveColumn(col: number) {
		this._activeColumn = col;
		// Persist on the treeview's DOM parent so the value survives a
		// widget rebuild (e.g. the one triggered by editend after the user
		// presses Enter to commit a cell). The parent element lives for
		// the dialog's lifetime but is destroyed on close, so reopens
		// don't inherit a stale column.
		const parent = this._container.parentElement;
		if (parent) (parent as any)._chartDataActiveColumn = col;
	}

	static countColumns(data: TreeWidgetJSON) {
		if (!data.entries || !data.entries.length)
			return data.headers ? data.headers.length : 1;

		// Every header gets a column, and so does every cell of a child entry, even when the
		// top-level entries have fewer cells.
		let maxColumns = data.headers ? data.headers.length : 0;
		const countEntries = (entries: Array<TreeEntryJSON>) => {
			for (const entry of entries) {
				const count = entry.columns ? entry.columns.length : 0;
				if (count > maxColumns) maxColumns = count;
				if (entry.children) countEntries(entry.children);
			}
		};
		countEntries(data.entries);

		return maxColumns;
	}

	static hasState(data: TreeWidgetJSON) {
		for (var e in data.entries) {
			const entry = data.entries[e];
			if (entry.state !== undefined) return true;
		}

		return false;
	}

	static hasIcon(data: TreeWidgetJSON) {
		for (var e in data.entries) {
			const entry = data.entries[e];
			for (var i in entry.columns) {
				if (
					entry.columns[i].collapsed !== undefined ||
					entry.columns[i].expanded !== undefined ||
					entry.columns[i].collapsedimage !== undefined ||
					entry.columns[i].expandedimage !== undefined
				) {
					return true;
				}
			}
		}
		return false;
	}

	// The columns in which rows have a checkbox of its own (see createToggleCell).
	static getToggleColumns(data: TreeWidgetJSON): Set<number> {
		const columns = new Set<number>();
		for (const entry of data.entries || [])
			(entry.columns || []).forEach((column: TreeColumnJSON, index: number) => {
				if (column.toggle !== undefined) columns.add(index);
			});
		return columns;
	}

	static isSimpleList(data: TreeWidgetJSON): boolean {
		if (TreeViewControl.isRealTree(data) || TreeViewControl.isMenu(data))
			return false;
		if (data.headers && data.headers.length > 0) return false;
		if (data.customEntryRenderer || data.highlightTerm !== undefined)
			return false;
		if (!data.entries || !data.entries.length) return false;

		let hasState = false;
		for (const entry of data.entries) {
			if (entry.children && entry.children.length) return false;
			if (!entry.columns || entry.columns.length !== 1) return false;
			const column = entry.columns[0];
			if (
				column.customEntryRenderer ||
				column.toggle !== undefined ||
				column.collapsed !== undefined ||
				column.expanded !== undefined ||
				column.collapsedimage !== undefined ||
				column.expandedimage !== undefined
			)
				return false;
			if (entry.state !== undefined) hasState = true;
		}

		return hasState;
	}

	// The number of characters in the longest text of the entries.
	static getLongestTextLength(data: TreeWidgetJSON): number {
		if (data.longestEntry !== undefined) return data.longestEntry;
		let longest = 0;
		for (const entry of data.entries || []) {
			const column = entry.columns && entry.columns[0];
			const text =
				column && column.text !== undefined ? column.text : entry.text;
			if (text && text.length > longest) longest = text.length;
		}
		return longest;
	}

	findEntryWithRow(
		entries: Array<TreeEntryJSON>,
		row: number | string,
	): TreeEntryJSON {
		for (const i in entries) {
			if (entries[i].row == row) return entries[i];
			else if (entries[i].children) {
				var found = this.findEntryWithRow(entries[i].children, row);
				if (found) return found;
			}
		}

		return null;
	}

	changeCheckboxStateOnClick(
		checkbox: HTMLInputElement,
		treeViewData: TreeWidgetJSON,
		builder: JSBuilder,
		entry: TreeEntryJSON,
	) {
		let foundEntry: TreeEntryJSON;
		if (checkbox.checked) {
			foundEntry = this.findEntryWithRow(treeViewData.entries, entry.row);
			if (foundEntry) checkbox.checked = foundEntry.state = true;
			builder.callback(
				'treeview',
				'change',
				treeViewData,
				{ row: entry.row, value: true },
				builder,
			);
		} else {
			foundEntry = this.findEntryWithRow(treeViewData.entries, entry.row);
			if (foundEntry) checkbox.checked = foundEntry.state = false;
			builder.callback(
				'treeview',
				'change',
				treeViewData,
				{ row: entry.row, value: false },
				builder,
			);
		}
	}

	createCheckbox(
		parent: HTMLElement,
		treeViewData: TreeWidgetJSON,
		builder: any,
		entry: TreeEntryJSON,
	) {
		const checkbox = window.L.DomUtil.create(
			'input',
			builder.options.cssClass + ' ui-treeview-checkbox',
			parent,
		);
		checkbox.id = `${treeViewData.id}-checkbox-${entry.row}`;
		checkbox.type = 'checkbox';
		checkbox.tabIndex = -1;

		if (entry.state === true) checkbox.checked = true;
		else checkbox.checked = false;

		return checkbox;
	}

	// A checkbox in a column of its own, as when a row has more than one, each
	// under a header of its own. The row's own check button is the one in
	// createCheckbox.
	createToggleCell(
		parent: HTMLElement,
		treeViewData: TreeWidgetJSON,
		entry: TreeEntryJSON,
		index: string,
		builder: JSBuilder,
	) {
		const column = entry.columns[parseInt(index)];
		const checkbox = window.L.DomUtil.create(
			'input',
			builder.options.cssClass + ' ui-treeview-checkbox',
			parent,
		) as HTMLInputElement;
		checkbox.id = `${treeViewData.id}-checkbox-${entry.row}-${column.togglecolumn}`;
		checkbox.type = 'checkbox';
		checkbox.tabIndex = -1;
		checkbox.checked = column.toggle === true;

		// The headers are over the last columns when there are fewer of them
		// (see fillHeaders).
		const headers = treeViewData.headers;
		const header =
			headers ?
				headers[parseInt(index) - (this._columns - headers.length)]
			:	undefined;
		// The entry's own text can be the blank that stands in for a missing
		// checkbox, so name the row after its first cell with text in it.
		const textColumn = entry.columns.find(
			(cell: TreeColumnJSON) =>
				typeof cell.text === 'string' && cell.text !== '',
		);
		const rowText = textColumn ? textColumn.text : entry.text;
		const label = header && header.text ? header.text + ' ' + rowText : rowText;
		if (label) checkbox.setAttribute('aria-label', label);

		checkbox.addEventListener('change', () => {
			column.toggle = checkbox.checked;
			builder.callback(
				'treeview',
				'change',
				treeViewData,
				{ row: entry.row, col: column.togglecolumn, value: checkbox.checked },
				builder,
			);
		});

		return checkbox;
	}

	createRadioButton(
		parent: HTMLElement,
		treeViewData: TreeWidgetJSON,
		builder: JSBuilder,
		entry: TreeEntryJSON,
	) {
		const radioButton = window.L.DomUtil.create(
			'input',
			builder.options.cssClass + ' ui-treeview-checkbox',
			parent,
		);
		radioButton.id = `${treeViewData.id}-radio-${entry.row}`;
		radioButton.type = 'radio';
		radioButton.tabIndex = -1;

		if (entry.state === true) radioButton.checked = true;
		else radioButton.checked = false;

		return radioButton;
	}

	createSelectionElement(
		parent: HTMLElement,
		treeViewData: TreeWidgetJSON,
		entry: TreeEntryJSON,
		builder: JSBuilder,
	) {
		let selectionElement: HTMLInputElement;
		const checkboxtype = treeViewData.checkboxtype;
		if (checkboxtype == 'radio') {
			selectionElement = this.createRadioButton(
				parent,
				treeViewData,
				builder,
				entry,
			);
		} else {
			selectionElement = this.createCheckbox(
				parent,
				treeViewData,
				builder,
				entry,
			);
		}

		if (entry.enabled === false) selectionElement.disabled = true;

		if (treeViewData.enabled !== false) {
			selectionElement.addEventListener('change', () => {
				this.changeCheckboxStateOnClick(
					selectionElement,
					treeViewData,
					builder,
					entry,
				);
			});
		}

		return selectionElement;
	}

	isSeparator(element: TreeColumnJSON) {
		return element.separator === true;
	}

	static isSingleClickActivate(treeViewData: TreeWidgetJSON) {
		return treeViewData.singleclickactivate === true;
	}

	isNavigator(data: TreeWidgetJSON) {
		return (
			data.id && typeof data.id === 'string' && data.id.startsWith('Navigator')
		);
	}

	getCellIconId(cellData: TreeColumnJSON) {
		let iconId = (
			cellData.collapsed ?
				cellData.collapsed
			:	cellData.expanded) as string;
		const newLength = iconId.lastIndexOf('.');
		if (newLength > 0)
			iconId = (iconId.substr(0, newLength) as any).replaceAll('/', '');
		else iconId = (iconId as any).replaceAll('/', '');
		return iconId;
	}

	createImageColumn(
		parentContainer: HTMLElement,
		builder: JSBuilder,
		imageUrl: string,
	) {
		const image = window.L.DomUtil.create(
			'img',
			builder.options.cssClass +
				' ui-treeview-checkbox ui-treeview-image ui-decorative-image',
			parentContainer,
		);
		image.src = imageUrl;
		image.tabIndex = -1;
		image.alt = ''; //In this case, it is advisable to use an empty alt tag, as the information of the function is available in text form

		return image;
	}

	isExpanded(entry: TreeEntryJSON) {
		for (const i in entry.columns)
			if (entry.columns[i].expanded === true) return true;
		return false;
	}

	fillHeader(
		header: TreeHeaderJSON,
		builder: JSBuilder,
		data?: TreeWidgetJSON,
		columnIndex?: number,
	) {
		if (!header) return;

		const th = window.L.DomUtil.create(
			'div',
			builder.options.cssClass + ' ui-treeview-header',
			this._thead,
		);
		th.setAttribute('role', 'columnheader');

		if (header.headerName !== undefined) {
			const nameInput = window.L.DomUtil.create(
				'input',
				builder.options.cssClass + ' ui-treeview-header-name',
				th,
			) as HTMLInputElement;
			nameInput.type = 'text';
			nameInput.value = header.headerName;
			// The header-name box has no visible label, so it needs an
			// accessible name. Core sends one in headerNameAriaLabel; only
			// fall back to a generic name if it is missing.
			const headerNameLabel = header.headerNameAriaLabel || _('Name');
			nameInput.setAttribute('aria-label', headerNameLabel);

			if (data && columnIndex !== undefined) {
				// Stable id so _updateWidgetImpl's id-based focus restore finds
				// the same box across a widget rebuild; the marker lets it keep
				// the text typed so far as well.
				nameInput.id = data.id + '-header-' + columnIndex + '-name';
				nameInput.dataset.keepValueOnRebuild = '';
				// Keep the input's intrinsic width out of the column's
				// min-content, the grid track decides the width.
				nameInput.size = 1;

				const engineValue = header.headerName;
				// Commit on blur rather than on 'change': a value restored by
				// _updateWidgetImpl after a rebuild never sets the dirty flag,
				// so 'change' would not fire for it.
				nameInput.addEventListener('blur', () => {
					// Window lost focus (Alt+Tab): keep the text, commit later.
					if (!document.hasFocus()) return;
					if (nameInput.value === engineValue) return;
					builder.callback(
						'treeview',
						'headernamechanged',
						data,
						{ column: columnIndex, value: nameInput.value },
						builder,
					);
				});
				nameInput.addEventListener('keydown', (e: KeyboardEvent) => {
					if (e.key === 'Enter') {
						e.preventDefault();
						nameInput.blur();
					} else if (e.key === 'Escape') {
						// Revert an uncommitted edit and stay in the box; an
						// unchanged box lets Escape bubble up to close the dialog.
						if (nameInput.value !== engineValue) {
							nameInput.value = engineValue;
							e.preventDefault();
							e.stopPropagation();
						}
					} else if (TreeViewControl.headerNameOwnedKeys.includes(e.key)) {
						// Caret movement and '*' belong to the text box; keep
						// them away from the grid's row navigation handler.
						e.stopPropagation();
					}
				});
			}
		}

		if (header.color) {
			const colorBar = window.L.DomUtil.create(
				'div',
				'ui-treeview-header-color',
				th,
			);
			colorBar.style.backgroundColor = '#' + header.color;
		}

		if (header.sortable !== false) {
			const button = window.L.DomUtil.create(
				'button',
				builder.options.cssClass + ' ui-treeview-header-button',
				th,
			);
			if (data && columnIndex !== undefined) {
				button.id = data.id + '-header-' + columnIndex + '-button';
			}
			button.textContent = header.text;
			// A header with no label and no sort indicator (e.g. the
			// row-number column in the chart data grid) has no visible
			// action; keep it out of the Tab order so focus skips it.
			if (!header.text && !header.arrow) button.tabIndex = -1;
			if (header.arrow) {
				th.setAttribute(
					'aria-sort',
					header.arrow === 'up' ? 'ascending' : 'descending',
				);
			}
			const icon = window.L.DomUtil.create(
				'span',
				builder.options.cssClass + ' ui-treeview-header-sort-icon',
				button,
			);
			icon.setAttribute('aria-hidden', 'true');
			if (header.arrow) window.L.DomUtil.addClass(icon, header.arrow);
		} else {
			const span = window.L.DomUtil.create(
				'span',
				builder.options.cssClass + ' ui-treeview-header-text',
				th,
			);
			span.innerText = header.text;
		}
	}

	fillRow(
		data: TreeWidgetJSON,
		entry: TreeEntryJSON,
		builder: JSBuilder,
		level: number,
		parent: HTMLElement,
	): HTMLElement {
		var highlight = false;
		if (data.highlightTerm && data.highlightTerm.trim().length > 0) {
			highlight =
				entry.text &&
				entry.text.toLowerCase().indexOf(data.highlightTerm.toLowerCase()) >= 0;
		}
		const tr: HTMLElement = window.L.DomUtil.create(
			'div',
			builder.options.cssClass +
				' ui-treeview-entry' +
				(highlight ? ' highlighted' : ''),
			parent,
		);
		this._rows.set(String(entry.row), tr);

		//id is needed to find the element to regain focus after widget is updated. see updateWidget in Control.JSDialogBuilder.js
		tr.id = data.id + '_' + entry.row;
		tr.setAttribute('level', String(level));
		(tr as any)._row = entry.row;
		const rowRole =
			this._containerRole === 'tree' ? 'treeitem'
			: this._containerRole === 'listbox' ? 'option'
			: 'row';
		tr.setAttribute('role', rowRole);

		const dummyColumns = this.getLeadingColumns();
		if (!this._isSimpleList)
			tr.style.gridColumn = '1 / ' + (this._columns + dummyColumns + 1);
		if (this._columns + dummyColumns + 1 > this._maxColumnsIncludingState) {
			this._maxColumnsIncludingState = this._columns + dummyColumns + 1;
		}
		if (
			this.isPageDivider(entry, this.PAGE_ENTRY_PREFIX, this.PAGE_ENTRY_SUFFIX)
		) {
			window.L.DomUtil.addClass(tr, this.PAGE_DIVIDER_ROW_CLASS);
		} else {
			tr.setAttribute('tabindex', '-1');
		}

		let selectionElement;
		if (this._hasState) {
			const td = window.L.DomUtil.create('div', '', tr);
			// The tree carries checkbox/radio cells overall, but this
			// particular row may not be one of them. Keep the placeholder
			// div so column widths line up across rows, and only render
			// the actual input when the engine sent toggle info for it.
			if (entry.state !== undefined || entry.enabled !== undefined) {
				selectionElement = this.createSelectionElement(
					td,
					data,
					entry,
					builder,
				);
			}
			if (this._isRealTree) td.setAttribute('aria-level', level);
		}

		this.fillCells(entry, builder, data, tr, level, selectionElement);

		this.setupRowProperties(tr, entry, level, selectionElement);
		this.setupRowDragAndDrop(tr, data, entry, builder);

		return tr;
	}

	highlightAllTreeViews(highlight: boolean) {
		if (highlight) {
			document.querySelectorAll('.ui-treeview').forEach((item) => {
				window.L.DomUtil.addClass(item, 'droptarget');
			});
		} else {
			document.querySelectorAll('.ui-treeview').forEach((item) => {
				window.L.DomUtil.removeClass(item, 'droptarget');
			});
		}
	}

	setupDragAndDrop(treeViewData: TreeWidgetJSON, builder: JSBuilder) {
		if (treeViewData.enabled !== false) {
			this._container.ondrop = (ev) => {
				ev.preventDefault();
				var row = ev.dataTransfer.getData('text');
				builder.callback('treeview', 'dragend', treeViewData, row, builder);
				this.highlightAllTreeViews(false);
			};
			this._container.ondragover = (event) => {
				event.preventDefault();
			};
		}
	}

	setupRowDragAndDrop(
		tr: HTMLElement,
		treeViewData: TreeWidgetJSON,
		entry: TreeEntryJSON,
		builder: JSBuilder,
	) {
		if (treeViewData.enabled !== false && entry.state == null) {
			tr.draggable = treeViewData.draggable === false ? false : true;

			tr.ondragstart = (ev) => {
				ev.dataTransfer.setData('text', '' + entry.row);
				builder.callback(
					'treeview',
					'dragstart',
					treeViewData,
					entry.row,
					builder,
				);

				this.highlightAllTreeViews(true);
			};

			tr.ondragend = () => {
				this.highlightAllTreeViews(false);
			};
			tr.ondragover = (event) => {
				event.preventDefault();
			};
		}
	}

	setupRowProperties(
		tr: HTMLElement,
		entry: TreeEntryJSON,
		level: number,
		selectionElement: HTMLInputElement,
	) {
		if (entry.children) tr.setAttribute('aria-expanded', 'true');

		if (level !== undefined && this._isRealTree)
			tr.setAttribute('aria-level', '' + level);

		if (entry.selected === true) this.selectEntry(tr, selectionElement, false);

		const disabled = entry.enabled === false;
		if (disabled) {
			window.L.DomUtil.addClass(tr, 'disabled');
			tr.setAttribute('aria-disabled', 'true');
		}

		if (entry.ondemand || entry.collapsed) {
			window.L.DomUtil.addClass(tr, 'collapsed');
			tr.setAttribute('aria-expanded', 'false');
		}
	}

	private setupCellTooltip(cell: HTMLElement, map: MapInterface) {
		app.layoutingService.onDrain(() => {
			if (cell.scrollWidth > cell.clientWidth) {
				cell.dataset.cooltip = cell.innerText;
				window.L.control.attachTooltipEventListener(cell, map);
			}
		});
	}

	// Shows the whole text of a row as a tooltip while the pointer is over a row
	// that is too narrow for its text. The row is measured when the pointer
	// enters it, so building the list reads no geometry.
	private setupSimpleListTooltips(map: MapInterface) {
		if (!map.tooltip) return;

		const rowOf = (target: EventTarget | null): HTMLElement | null => {
			const element = target as HTMLElement;
			return element && element.closest ?
					element.closest('.ui-treeview-entry')
				:	null;
		};

		this._container.addEventListener('mouseover', (event: MouseEvent) => {
			const row = rowOf(event.target);
			if (!row || row === rowOf(event.relatedTarget)) return;
			const cell = row.lastElementChild as HTMLElement;
			if (!cell || cell.scrollWidth <= cell.clientWidth) return;
			const content = this.getTextCellForElement(cell);
			cell.dataset.cooltip = (content as any)?._text || cell.innerText;
			map.tooltip.beginShow(cell);
		});
		this._container.addEventListener('mouseout', (event: MouseEvent) => {
			const row = rowOf(event.target);
			if (row && row !== rowOf(event.relatedTarget)) map.tooltip.beginHide();
		});
	}

	createExpandableIconCell(
		parent: HTMLElement,
		entry: TreeEntryJSON,
		index: any,
		builder: JSBuilder,
	) {
		const icon = window.L.DomUtil.create(
			'img',
			'ui-treeview-icon ui-decorative-image',
			parent,
		);

		if (this._isNavigator) icon.draggable = false;

		const iconId = this.getCellIconId(entry.columns[index]);
		window.L.DomUtil.addClass(icon, iconId + 'img');
		const iconName = app.LOUtil.getIconNameOfCommand(iconId, true);
		app.LOUtil.setImage(icon, iconName, builder.map);
		icon.tabIndex = -1;
		icon.alt = ''; //In this case, it is advisable to use an empty alt tag for the icons, as the information of the function is available in text form
	}

	createTextCell(
		treeViewData: TreeWidgetJSON,
		parent: HTMLElement,
		entry: TreeEntryJSON,
		index: any,
		selectionElement: HTMLInputElement,
		builder: JSBuilder,
	) {
		const text =
			entry.columns[index].text !== undefined ?
				builder._cleanText(entry.columns[index].text)
			:	builder._cleanText(entry.text);

		const hasRenderer =
			entry.columns[index].customEntryRenderer ||
			treeViewData.customEntryRenderer;
		const hasCache = hasRenderer && builder.rendersCache[treeViewData.id];
		const hasCachedImage =
			hasCache && builder.rendersCache[treeViewData.id].images[entry.row];
		let cell = null;

		if (hasCachedImage) {
			// if we rendered entry in the past already
			const image = builder.rendersCache[treeViewData.id].images[entry.row];
			cell = window.L.DomUtil.create(
				'span',
				builder.options.cssClass +
					` ui-treeview-cell-text ui-treeview-cell-text-content ui-treeview-${entry.row}-${index}`,
				parent,
			);
			const img = window.L.DomUtil.create(
				'img',
				'ui-treeview-custom-render',
				cell,
			);
			img.src = image;
			img.alt = text;
			cell = img; // use as placeholder only the image
		} else if (
			this.isPageDivider(entry, this.PAGE_ENTRY_PREFIX, this.PAGE_ENTRY_SUFFIX)
		) {
			// first time we want to render the entry
			cell = window.L.DomUtil.create(
				'span',
				builder.options.cssClass +
					` ui-treeview-cell-text-content page-divider`,
				parent,
			);
			cell.innerText = this.getPageEntryText(
				entry.text,
				this.PAGE_ENTRY_PREFIX,
				this.PAGE_ENTRY_SUFFIX,
			);
			this.setupCellTooltip(cell, builder.map);
		} else if (treeViewData.highlightTerm !== undefined) {
			cell = this.createHighlightedCell(
				parent,
				entry,
				index,
				builder,
				treeViewData.highlightTerm,
			);
		} else {
			const elementType = selectionElement ? 'label' : 'span';
			cell = window.L.DomUtil.create(
				elementType,
				builder.options.cssClass +
					` ui-treeview-cell-text-content ui-treeview-${entry.row}-${index}`,
				parent,
			);
			if (selectionElement) {
				cell.setAttribute('for', selectionElement.id);
			}
			if (this._isSimpleList) {
				cell.innerText = text.replace(/\n/g, ' ');
				(cell as any)._text = text;
			} else {
				cell.innerText = text;
				this.setupCellTooltip(cell, builder.map);
			}
		}

		// in case of non-persistent entries we want to re-render in case of change
		if (hasRenderer) {
			JSDialog.OnDemandRenderer(
				builder,
				treeViewData.id,
				'treeview',
				entry.row,
				cell,
				parent,
				entry.text,
			);
		}
	}

	/**
	 * Creates a partially highlighted cell for the tree view.
	 * Highlighted part of text corresponds to where core has marked a hit
	 *
	 * e.g. searching for 'line', core sends the following:
	 * 		Collabora On[line],
	 * 		https://www.collaboraon[line].com,
	 * 		des graphiques spark[line],
	 *      etc.
	 */
	createHighlightedCell(
		parent: HTMLElement,
		entry: TreeEntryJSON,
		index: any,
		builder: JSBuilder,
		searchTerm: string,
	) {
		const sourceText = entry.text;

		const searchPattern = `[${searchTerm}]`;
		const mainSpan = window.L.DomUtil.create(
			'span',
			builder.options.cssClass + ` ui-treeview-cell-text-content`,
			parent,
		);

		const fragments = this.caseInsensitiveSplit(sourceText, searchPattern);
		if (fragments.length === 1) {
			/// not found
			mainSpan.appendChild(document.createTextNode(sourceText));
		} else {
			// found, can be many times
			for (let i = 0; i < fragments.length - 1; i += 2) {
				mainSpan.appendChild(document.createTextNode(fragments[i])); // pre
				const highlightSpan = window.L.DomUtil.create(
					'span',
					builder.options.cssClass + ' highlighted',
					mainSpan,
				);
				highlightSpan.innerText = fragments[i + 1].substring(
					1,
					fragments[i + 1].length - 1,
				);
				mainSpan.appendChild(highlightSpan);
			}
			mainSpan.appendChild(
				document.createTextNode(fragments[fragments.length - 1]),
			); // post
		}

		this.setupCellTooltip(mainSpan, builder.map);
		return mainSpan;
	}

	isPageDivider(
		entry: TreeEntryJSON,
		pageEntryPrefix: string,
		pageEntrySuffix: string,
	): boolean {
		// Matches page divider prefix and suffix: -$#~ PAGE ~#$- as set in core: QuickFindPanel::FillSearchFindsList() (QuickFindPanel.cxx)
		return (
			entry.text &&
			entry.text.startsWith(pageEntryPrefix) &&
			entry.text.endsWith(pageEntrySuffix)
		);
	}

	getPageEntryText(
		text: string,
		pageEntryPrefix: string,
		pageEntrySuffix: string,
	): string {
		return text.substring(
			pageEntryPrefix.length,
			text.length - pageEntrySuffix.length,
		);
	}

	caseInsensitiveSplit(text: string, delimeter: string) {
		// escape regex special chars
		const escapedPattern = delimeter.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
		// '()' indicate keeping the delimeter, g:global, i:insensitive
		const regex = new RegExp(`(${escapedPattern})`, 'gi');

		return text.split(regex);
	}

	createLinkCell(
		parent: HTMLElement,
		entry: TreeEntryJSON,
		index: any,
		builder: JSBuilder,
	) {
		const cell = window.L.DomUtil.create(
			'span',
			builder.options.cssClass + ' ui-treeview-cell-text',
			parent,
		);
		const link = window.L.DomUtil.create('a', '', cell);
		link.href = entry.columns[index].link || entry.columns[index].text;
		link.innerText = entry.columns[index].text || entry.text;
		link.target = '_blank';
		link.rel = 'noopener';
		// WCAG 3.2.5: without altering what sighted users see.
		const srOnly = window.L.DomUtil.create('span', 'visuallyhidden', link);
		srOnly.innerText = ' ' + _('(opens in new tab)');
	}

	fillCells(
		entry: TreeEntryJSON,
		builder: JSBuilder,
		treeViewData: TreeWidgetJSON,
		tr: HTMLElement,
		level: number,
		selectionElement: HTMLInputElement,
	) {
		let td, expander, span, text, img;

		const rowElements = [];

		// row is a separator
		if (this.isSeparator(entry))
			window.L.DomUtil.addClass(tr, 'context-menu-separator');

		// an entry that tells something by the color of its text, e.g. a broken link
		if (entry.textcolor) {
			tr.style.color = '#' + entry.textcolor;
			window.L.DomUtil.addClass(tr, 'ui-treeview-entry-textcolor');
		}

		// column for expander
		if (this._isRealTree) {
			td = window.L.DomUtil.create('div', 'ui-treeview-expander-column', tr);
			rowElements.push(td);

			if (entry.children && entry.children.length)
				expander = window.L.DomUtil.create(
					'div',
					builder.options.cssClass + ' ui-treeview-expander',
					td,
				);
		}

		// regular columns
		for (const index in entry.columns) {
			td = window.L.DomUtil.create('div', '', tr);
			rowElements.push(td);
			if (
				this._containerRole === 'grid' ||
				this._containerRole === 'treegrid'
			) {
				// Stable per-cell id so _updateWidgetImpl's id-based focus
				// restore finds the same cell across a widget rebuild.
				// tabindex=-1 keeps the cell focusable (the active cell is
				// elevated to 0 by updateActiveCellMarker) while letting
				// Tab traversal skip it, per the WAI-ARIA grid pattern.
				td.id = `${treeViewData.id}-cell-${entry.row}-${index}`;
				td.tabIndex = -1;
			}
			if (
				parseInt(index) === 0 &&
				(this._containerRole === 'grid' || this._containerRole === 'treegrid')
			) {
				window.L.DomUtil.addClass(td, 'ui-treeview-rowheader');
				td.setAttribute('role', 'rowheader');
			}

			span = window.L.DomUtil.create(
				'span',
				builder.options.cssClass + ' ui-treeview-cell',
				td,
			);
			text = window.L.DomUtil.create(
				'span',
				builder.options.cssClass + ' ui-treeview-cell-text',
				span,
			);

			if (entry.text == '<dummy>') continue;

			img =
				entry.columns[index].collapsedimage ?
					entry.columns[index].collapsedimage
				:	entry.columns[index].expandedimage;
			if (img) {
				window.L.DomUtil.addClass(td, 'ui-treeview-icon-column');
				this.createImageColumn(text, builder, img);
			} else if (
				entry.columns[index].collapsed ||
				entry.columns[index].expanded
			) {
				window.L.DomUtil.addClass(td, 'ui-treeview-icon-column');
				window.L.DomUtil.addClass(span, 'ui-treeview-expandable-with-icon');
				this.createExpandableIconCell(text, entry, index, builder);
			} else if (entry.columns[index].toggle !== undefined) {
				window.L.DomUtil.addClass(td, 'ui-treeview-toggle-column');
				this.createToggleCell(text, treeViewData, entry, index, builder);
			} else if (
				entry.columns[index].link &&
				!this.isSeparator(entry.columns[index])
			) {
				this.createLinkCell(text, entry, index, builder);
			} else if (
				entry.columns[index].text !== undefined &&
				!this.isSeparator(entry.columns[index])
			) {
				this.createTextCell(
					treeViewData,
					text,
					entry,
					index,
					selectionElement,
					builder,
				);
			}

			// row sub-elements
			for (const i in rowElements) {
				const element = rowElements[i];

				// setup properties
				if (
					this._containerRole === 'grid' ||
					this._containerRole === 'treegrid'
				) {
					if (!element.getAttribute('role'))
						element.setAttribute('role', 'gridcell');
				}
			}
		}

		if (
			!this.isPageDivider(entry, this.PAGE_ENTRY_PREFIX, this.PAGE_ENTRY_SUFFIX)
		) {
			// setup callbacks
			var clickFunction = this.createClickFunction(
				tr,
				selectionElement,
				true,
				this._singleClickActivate,
				builder,
				treeViewData,
				entry,
			);
			var doubleClickFunction = this.createClickFunction(
				tr,
				selectionElement,
				false,
				true,
				builder,
				treeViewData,
				entry,
			);

			this.setupEntryMouseEvents(
				tr,
				entry,
				treeViewData,
				builder,
				selectionElement,
				expander,
				clickFunction,
				doubleClickFunction,
			);

			this.setupEntryKeyboardEvents(
				tr,
				entry,
				selectionElement,
				expander,
				clickFunction,
				doubleClickFunction,
				builder,
				treeViewData,
			);

			this.setupEntryContextMenuEvent(tr, entry, treeViewData, builder);
		}
	}

	setupEntryContextMenuEvent(
		tr: HTMLElement,
		entry: TreeEntryJSON,
		treeViewData: TreeWidgetJSON,
		builder: JSBuilder,
	) {
		tr.addEventListener('contextmenu', (e: Event) => {
			builder.callback(
				'treeview',
				'contextmenu',
				treeViewData,
				entry.row,
				builder,
			);
			e.preventDefault();
		});
	}

	setupEntryMouseEvents(
		tr: HTMLElement,
		entry: TreeEntryJSON,
		treeViewData: TreeWidgetJSON,
		builder: JSBuilder,
		selectionElement: HTMLInputElement,
		expander: HTMLElement,
		clickFunction: any,
		doubleClickFunction: any,
	) {
		tr.addEventListener('click', clickFunction as any);

		if (!this._singleClickActivate) {
			if (window.ThisIsTheiOSApp) {
				// TODO: remove this hack
				tr.addEventListener('click', (event) => {
					if (window.L.DomUtil.hasClass(tr, 'disabled')) return;

					if (
						entry.row == lastClickHelperRow &&
						treeViewData.id == lastClickHelperId
					)
						doubleClickFunction(event);
					else {
						lastClickHelperRow = entry.row;
						lastClickHelperId = treeViewData.id;
						setTimeout(() => {
							lastClickHelperRow = -1;
						}, 300);
					}
				});
				// TODO: remove this hack
			} else {
				tr.addEventListener('dblclick', doubleClickFunction as any);
			}
		}

		const toggleFunction = (e: MouseEvent) => {
			this.toggleEntry(tr, treeViewData, entry, builder);
			e.preventDefault();
		};
		const expandFunction = (e: MouseEvent) => {
			this.expandEntry(tr, treeViewData, entry, builder);
			e.preventDefault();
		};

		if (expander && entry.children && entry.children.length) {
			if (entry.ondemand) {
				window.L.DomEvent.on(expander, 'click', expandFunction);
			} else {
				expander.onclick = function (e) {
					if (entry.state && e.target === selectionElement) e.preventDefault(); // do not toggle on checkbox
					toggleFunction(e);
				};
			}
		}
	}

	selectParentEntry(tr: HTMLElement, builder: JSBuilder, data: TreeWidgetJSON) {
		const expandedContent = tr.parentElement;
		if (
			!expandedContent ||
			!expandedContent.classList.contains('ui-treeview-expanded-content')
		)
			return;

		const parentEntry = expandedContent.previousElementSibling as HTMLElement;
		if (parentEntry && parentEntry.classList.contains('ui-treeview-entry')) {
			const listElements = Array.from(
				this._container.querySelectorAll(
					`.ui-treeview-entry:not(.${this.PAGE_DIVIDER_ROW_CLASS})`,
				),
			) as Array<HTMLElement>;
			const fromIndex = listElements.indexOf(tr);
			const toIndex = listElements.indexOf(parentEntry);
			if (toIndex >= 0)
				this.changeFocusedRow(listElements, fromIndex, toIndex, builder, data);
		}
	}

	selectFirstChild(tr: HTMLElement, builder: JSBuilder, data: TreeWidgetJSON) {
		const expandedContent = tr.nextElementSibling as HTMLElement;
		if (
			!expandedContent ||
			!expandedContent.classList.contains('ui-treeview-expanded-content')
		)
			return;

		const firstChild = expandedContent.querySelector(
			'.ui-treeview-entry',
		) as HTMLElement;

		if (firstChild) {
			const listElements = Array.from(
				this._container.querySelectorAll(
					`.ui-treeview-entry:not(.${this.PAGE_DIVIDER_ROW_CLASS})`,
				),
			) as Array<HTMLElement>;
			const fromIndex = listElements.indexOf(tr);
			const toIndex = listElements.indexOf(firstChild);
			if (toIndex >= 0)
				this.changeFocusedRow(listElements, fromIndex, toIndex, builder, data);
		}
	}

	setupEntryKeyboardEvents(
		tr: HTMLElement,
		entry: TreeEntryJSON,
		selectionElement: HTMLInputElement,
		expander: HTMLElement,
		clickFunction: any,
		doubleClickFunction: any,
		builder: JSBuilder,
		data: TreeWidgetJSON,
	) {
		if (entry.enabled === false) return;

		tr.addEventListener('keydown', (event) => {
			let preventDef = false;

			if (this._gridMode && (event.key === 'F2' || event.key === 'Enter')) {
				this.startEditingActiveCell(tr, entry, builder, data);
				preventDef = true;
			} else if (this._gridMode && event.key === ' ') {
				// Space has no meaning in the data grid; swallow it so it
				// doesn't fall through to row selection/activation.
				preventDef = true;
			} else if (event.key === ' ' && expander) {
				expander.click();
				preventDef = true;
			} else if (event.key === 'Enter') {
				// In a menu Enter chooses the entry, as a click does.
				if (this._singleClickActivate || TreeViewControl.isMenu(data))
					clickFunction(event);
				else doubleClickFunction(event);

				if (selectionElement) selectionElement.click();
				if (expander) {
					expander.click();
				}
				preventDef = true;
			} else if (event.key === ' ') {
				clickFunction(event);
				if (selectionElement) selectionElement.click();
				if (expander) {
					expander.click();
				}
				preventDef = true;
			} else if (event.key === 'ArrowLeft') {
				if (this._gridMode) {
					preventDef = this.moveActiveCell(
						tr,
						0,
						-1,
						false,
						builder,
						data,
						entry,
					);
				} else {
					// Always collapse if expanded
					if (expander && !window.L.DomUtil.hasClass(tr, 'collapsed')) {
						expander.click();
					} else {
						this.selectParentEntry(tr, builder, data);
					}
					preventDef = true;
				}
			} else if (event.key === 'ArrowRight') {
				if (this._gridMode) {
					preventDef = this.moveActiveCell(
						tr,
						0,
						1,
						false,
						builder,
						data,
						entry,
					);
				} else {
					// Always expand if collapsed
					if (expander && window.L.DomUtil.hasClass(tr, 'collapsed')) {
						expander.click();
					} else if (expander && !window.L.DomUtil.hasClass(tr, 'collapsed')) {
						this.selectFirstChild(tr, builder, data);
					}
					preventDef = true;
				}
			} else if (event.key === 'Tab') {
				// WAI-ARIA grid pattern: the grid is a single tab stop, so
				// Tab / Shift-Tab exit it - leave preventDef false and let
				// the browser's default focus traversal take over. (Cell-to-
				// cell navigation is via the arrow keys; while editing, Tab
				// is handled in the inline-edit input handler and moves
				// between editable cells, per APG.) Outside grid mode, keep
				// the original behavior of dropping the row's tab stop.
				if (!this._gridMode && !window.L.DomUtil.hasClass(tr, 'selected'))
					this.unselectEntry(tr);
			}

			if (preventDef) {
				event.preventDefault();
				event.stopPropagation();
			}
		});
	}

	toggleEntry(
		span: HTMLElement,
		treeViewData: TreeWidgetJSON,
		entry: TreeEntryJSON,
		builder: JSBuilder,
	) {
		if (entry.enabled === false) return;

		if (window.L.DomUtil.hasClass(span, 'collapsed')) {
			builder.callback('treeview', 'expand', treeViewData, entry.row, builder);
			span.setAttribute('aria-expanded', 'true');
		} else {
			builder.callback(
				'treeview',
				'collapse',
				treeViewData,
				entry.row,
				builder,
			);
			span.setAttribute('aria-expanded', 'false');
		}
		$(span).toggleClass('collapsed');
	}

	expandEntry(
		span: HTMLElement,
		treeViewData: TreeWidgetJSON,
		entry: TreeEntryJSON,
		builder: JSBuilder,
	) {
		if (entry.enabled === false) return;

		if (entry.ondemand && window.L.DomUtil.hasClass(span, 'collapsed'))
			builder.callback('treeview', 'expand', treeViewData, entry.row, builder);
		$(span).toggleClass('collapsed');
		if (window.L.DomUtil.hasClass(span, 'collapsed'))
			span.setAttribute('aria-expanded', 'false');
		else span.setAttribute('aria-expanded', 'true');
	}

	selectEntry(
		span: HTMLElement,
		checkbox: HTMLInputElement,
		shouldFocus: boolean = false,
	) {
		window.L.DomUtil.addClass(span, 'selected');
		span.setAttribute('aria-selected', 'true');
		// In grid mode the tab stop sits on the active cell, not the row.
		if (!this._gridMode) {
			// The selected entry is the only entry of the tree that Tab reaches.
			this._container
				.querySelectorAll('.ui-treeview-entry[tabindex="0"]')
				.forEach((item: HTMLElement) => (item.tabIndex = -1));
			span.tabIndex = 0;
			if (shouldFocus) span.focus();
		}

		if (checkbox) checkbox.removeAttribute('tabindex');
	}

	selectEntryByRow(row: number, shouldFocus: boolean = false) {
		// Don't change selection while inline cell editing is active:
		// it would blur the input and discard the edit in progress.
		if (this._container.querySelector('.ui-treeview-inline-edit')) return;

		const rowElement = this._rows.get(String(row));
		if (!rowElement) {
			console.warn('TreeView onSelect: row "' + row + '" not found');
			return;
		}

		// Remember if the focused element is inside this treeview,
		// because clearing selections removes tabindex which drops
		// focus to BODY for non-natively-focusable elements.
		const hadFocus = this._container.contains(document.activeElement);

		// Clear existing selections
		this._container
			.querySelectorAll('.ui-treeview-entry.selected')
			.forEach((item: HTMLElement) => {
				this.unselectEntry(item);
			});

		// Clear stale active-cell markers; the new row gets its marker below.
		if (this._gridMode) {
			this._container
				.querySelectorAll('.ui-treeview-cell-active')
				.forEach((el: Element) =>
					el.classList.remove('ui-treeview-cell-active'),
				);
		}

		// Select the target row
		const checkbox = rowElement.querySelector('input') as HTMLInputElement;
		this.selectEntry(rowElement, checkbox, shouldFocus || hadFocus);

		if (this._gridMode)
			// Pass 'shouldFocus||hadFocus' through so the active cell is
			// refocused: unselectEntry above stripped tabindex from the
			// (possibly currently-focused) cell, dropping focus to <body>.
			// Without this, an arrow-key round-trip from core would leave
			// the marker on the right cell but focus nowhere.
			this.updateActiveCellMarker(
				rowElement,
				this._activeColumn,
				shouldFocus || hadFocus,
			);
	}

	unselectEntry(item: HTMLElement) {
		window.L.DomUtil.removeClass(item, 'selected');
		item.removeAttribute('aria-selected');
		item.tabIndex = -1;
		var itemCheckbox = item.querySelector('input');
		if (itemCheckbox) itemCheckbox.tabIndex = -1;
		if (this._gridMode) {
			// Demote the row's cells back to tabindex=-1;
			// updateActiveCellMarker on the newly selected row will
			// re-elevate the active cell to 0.
			this.getRowCells(item).forEach((c) => {
				c.classList.remove('ui-treeview-cell-active');
				c.tabIndex = -1;
			});
		}
	}

	createClickFunction(
		parentContainer: HTMLElement,
		checkbox: HTMLInputElement,
		select: boolean,
		activate: boolean,
		builder: JSBuilder,
		treeViewData: TreeWidgetJSON,
		entry: TreeEntryJSON,
	) {
		return (e: MouseEvent | KeyboardEvent) => {
			if (e && e.target === checkbox) return; // allow default handler to trigger change event

			if (e && window.L.DomUtil.hasClass(parentContainer, 'disabled')) {
				e.preventDefault();
				return;
			}

			this._container
				.querySelectorAll('.ui-treeview-entry.selected')
				.forEach((item: HTMLElement) => {
					this.unselectEntry(item);
				});

			this.selectEntry(parentContainer, checkbox, true);
			if (checkbox && (!e || e.target === checkbox))
				this.changeCheckboxStateOnClick(checkbox, treeViewData, builder, entry);

			let cell: Element = this.getTextCellForElement(e.target as Element);

			let column: number | null | undefined;
			let editable: boolean = false;
			if (cell) {
				column = this.getColumnForCell(entry, cell);
				editable = this.canEdit(entry, column);
			}

			// Fallback: determine column from click position when the
			// target is the row itself (empty cells have zero-size spans).
			// Only needed in grid mode where empty cells must be clickable.
			if (column == null && e instanceof MouseEvent && this._gridMode) {
				const row = parentContainer;
				const cells = row.querySelectorAll(
					':scope > [role="gridcell"], :scope > [role="rowheader"]',
				);
				for (let i = 0; i < cells.length; i++) {
					const rect = cells[i].getBoundingClientRect();
					if (e.clientX >= rect.left && e.clientX < rect.right) {
						column = i;
						editable = this.canEdit(entry, column);
						const spans = cells[i].getElementsByClassName(
							'ui-treeview-cell-text-content',
						);
						if (spans.length === 1) cell = spans[0] as Element;
						break;
					}
				}
			}

			if (select) {
				// Only send {row, col} in grid mode;
				// all other consumers expect a plain row number.
				const selectData =
					column != null && this._gridMode ?
						{ row: entry.row, col: column }
					:	entry.row;
				builder.callback(
					'treeview',
					'select',
					treeViewData,
					selectData,
					builder,
				);
			}

			if (this._gridMode && column != null) {
				// Column 0 (rowheader) is not navigable; clicking it still
				// selects the row but keeps the previous active column.
				if (column >= 1) this.setActiveColumn(column);
				this.updateActiveCellMarker(
					parentContainer,
					Math.max(1, this._activeColumn),
				);
			}

			// Highlight selected column header
			if (column != null && this._thead) {
				this._thead
					.querySelectorAll('.ui-treeview-header')
					.forEach((h: Element) => h.classList.remove('selected'));
				const headers = this._thead.querySelectorAll('.ui-treeview-header');
				if (headers[column]) headers[column].classList.add('selected');
			}

			// Inline editing is only supported in grid mode.
			// All other consumers treat cells as read-only.
			const inlineEditable = editable && this._gridMode;

			if (!inlineEditable && activate)
				builder.callback(
					'treeview',
					'activate',
					treeViewData,
					entry.row,
					builder,
				);

			if (inlineEditable && activate && cell)
				this.startEditing(
					builder,
					cell,
					column,
					entry,
					parentContainer,
					treeViewData,
				);
		};
	}

	getTextCellForElement(element: Element): Element {
		const textCells = Array.from(
			element.getElementsByClassName('ui-treeview-cell-text-content'),
		);

		if (element.classList.contains('ui-treeview-cell-text-content')) {
			textCells.push(element);
		}

		if (textCells.length !== 1) {
			return null;
		}

		const cell = textCells[0];

		return cell;
	}

	getColumnForCell(entry: TreeEntryJSON, cell: Element): number | null {
		let column: number | undefined;
		for (const className of Array.from(cell.classList)) {
			const prefix = `ui-treeview-${entry.row}-`;
			if (className.startsWith(prefix)) {
				column = parseInt(className.slice(prefix.length));
			}
		}
		if (column === undefined || Number.isNaN(column)) {
			return null;
		}
		if (column >= entry.columns.length) {
			return null;
		}

		return column;
	}

	canEdit(entry: TreeEntryJSON, column: number | null): boolean {
		if (column === null || entry.columns[column].text === undefined) {
			return false;
		}

		return !!entry.columns[column].editable;
	}

	getRowCells(tr: HTMLElement): Array<HTMLElement> {
		return Array.from(
			tr.querySelectorAll(
				':scope > [role="gridcell"], :scope > [role="rowheader"]',
			),
		) as Array<HTMLElement>;
	}

	// Apply the active-cell marker class to the column-th cell of the row,
	// clearing it from the other cells in the same row. The active cell is
	// made focusable (tabindex) so DOM focus can sit on the cell itself
	// rather than the whole row. Pass focus=true to move focus there now.
	// Safe to call with an out-of-range column (clamped to [0, last]).
	updateActiveCellMarker(tr: HTMLElement, column: number, focus = false) {
		if (!this._gridMode) return;
		const cells = this.getRowCells(tr);
		if (!cells.length) return;
		// Skip column 0 (rowheader / row number) - non-interactive.
		const target = Math.max(1, Math.min(column, cells.length - 1));
		// In grid mode the active cell is the sole tab stop for the
		// widget. Remove the row's own tabindex so
		// Tab from outside lands directly on the cell, not on the
		// (invisible) row first.
		tr.tabIndex = -1;
		// Claim the new cell first (tabindex + focus) so a same-row move
		// transfers focus directly to the new cell. Doing this before
		// stripping tabindex from the previously focused cell avoids a
		// transient where no cell is the tab stop and focus would drop
		// to <body>.
		const newCell = cells[target];
		newCell.classList.add('ui-treeview-cell-active');
		newCell.tabIndex = 0;
		if (focus) newCell.focus({ preventScroll: false });
		for (let i = 0; i < cells.length; i++) {
			if (i === target) continue;
			cells[i].classList.remove('ui-treeview-cell-active');
			// Keep cells focusable programmatically (id-based focus
			// restore in JSDialogBuilder._updateWidgetImpl relies on
			// being able to focus them by id).
			cells[i].tabIndex = -1;
		}
	}

	// Notify core of the keyboard-driven {row, col} change so that
	// set_cursor_column() stays in sync (toolbar buttons like
	// InsertColumn act on the cursor column).
	notifyActiveCell(
		builder: JSBuilder,
		data: TreeWidgetJSON,
		entry: TreeEntryJSON,
		column: number,
	) {
		if (!this._gridMode) return;
		(builder as any).callback(
			'treeview',
			'select',
			data,
			{ row: entry.row, col: column },
			builder,
		);
	}

	// Move the active cell by (rowDelta, colDelta) relative to the row
	// currently holding focus and the stored _activeColumn. `wrap` controls
	// what happens when the column delta walks off the row edge: true (Tab)
	// wraps to the next/prev row, false (Arrow Left/Right) stops at the
	// edge. Returns true if the move happened (caller should
	// preventDefault); false at the grid's outer corner so Tab can fall
	// through to default focus traversal.
	moveActiveCell(
		tr: HTMLElement,
		rowDelta: number,
		colDelta: number,
		wrap: boolean,
		builder: JSBuilder,
		data: TreeWidgetJSON,
		entry: TreeEntryJSON,
	): boolean {
		if (!this._gridMode) return false;
		const cellsInRow = this.getRowCells(tr);
		const colCount = cellsInRow.length;
		// Column 0 is the rowheader (row number, non-editable, no other
		// interaction), so navigation starts at column 1.
		const minCol = 1;
		if (colCount <= minCol) return false;

		const listElements = Array.from(
			this._container.querySelectorAll(
				`.ui-treeview-entry:not(.${this.PAGE_DIVIDER_ROW_CLASS})`,
			),
		) as Array<HTMLElement>;
		const fromIndex = listElements.indexOf(tr);
		if (fromIndex < 0) return false;

		// Treat any below-min stored column (e.g. initial 0) as minCol for
		// the delta calculation, so the first Tab/arrow lands on a sensible
		// cell rather than skipping past it.
		const currentCol = Math.max(minCol, this._activeColumn);
		let newCol = currentCol + colDelta;
		let newRowIndex = fromIndex + rowDelta;

		if (colDelta !== 0 && rowDelta === 0) {
			if (newCol >= colCount) {
				if (!wrap) return true; // stop at row edge
				if (fromIndex >= listElements.length - 1) return false;
				newCol = minCol;
				newRowIndex = fromIndex + 1;
			} else if (newCol < minCol) {
				if (!wrap) return true; // stop at row edge
				if (fromIndex <= 0) return false;
				newCol = colCount - 1;
				newRowIndex = fromIndex - 1;
			}
		}

		if (newRowIndex < 0 || newRowIndex >= listElements.length) return false;
		if (newCol < minCol || newCol >= colCount) return false;

		this.setActiveColumn(newCol);

		if (newRowIndex !== fromIndex) {
			this.changeFocusedRow(
				listElements,
				fromIndex,
				newRowIndex,
				builder,
				data,
			);
			// Restore active-cell marker on the new row at the new column.
			this.updateActiveCellMarker(listElements[newRowIndex], newCol);
			// changeFocusedRow already fires a row-only select callback;
			// follow up with the {row, col} payload for grid mode.
			const newEntry = this.findEntryWithRow(
				data.entries,
				(listElements[newRowIndex] as any)._row,
			);
			if (newEntry) this.notifyActiveCell(builder, data, newEntry, newCol);
		} else {
			this.updateActiveCellMarker(tr, newCol, true);
			this.notifyActiveCell(builder, data, entry, newCol);
		}

		return true;
	}

	// Start inline editing of the keyboard-active cell of the given row,
	// if that cell is editable. Used by Enter/F2 in grid mode.
	startEditingActiveCell(
		tr: HTMLElement,
		entry: TreeEntryJSON,
		builder: JSBuilder,
		treeViewData: TreeWidgetJSON,
	): void {
		if (!this._gridMode) return;
		if (!this.canEdit(entry, this._activeColumn)) return;
		const cell = tr.querySelector(
			`.ui-treeview-${entry.row}-${this._activeColumn}`,
		) as Element;
		if (cell)
			this.startEditing(
				builder,
				cell,
				this._activeColumn,
				entry,
				tr,
				treeViewData,
			);
	}

	// Reactive handler for core's 'reedit_cell' action: after a rejected
	// numeric edit, Tab has already optimistically moved focus to the next
	// cell; once the user dismisses the warning popup, core asks us to put
	// the user back on the rejected cell (row, col) in edit mode.
	reeditCell(
		row: number,
		col: number,
		builder: JSBuilder,
		data: TreeWidgetJSON,
	): void {
		if (!this._gridMode) return;

		// Close any editor the optimistic Tab opened on the next cell.
		const openInput = this._container.querySelector(
			'.ui-treeview-inline-edit',
		) as HTMLInputElement;
		if (openInput) openInput.blur();

		const rowElement = this._rows.get(String(row));
		if (!rowElement) return;
		const entry = this.findEntryWithRow(data.entries, row);
		if (!entry) return;

		// Select the target row and mark/focus the rejected cell.
		this.setActiveColumn(col);
		this.selectEntryByRow(row, true);
		this.updateActiveCellMarker(rowElement, col, true);
		this.startEditingActiveCell(rowElement, entry, builder, data);
	}

	startEditing(
		builder: JSBuilder,
		cell: Element,
		column: number,
		entry: TreeEntryJSON,
		parentContainer: HTMLElement,
		treeViewData: TreeWidgetJSON,
	): void {
		// Hide existing text but keep it in the layout so column widths don't shift
		for (const child of Array.from(cell.childNodes)) {
			if (child instanceof HTMLElement) child.style.visibility = 'hidden';
			else if (child.nodeType === Node.TEXT_NODE) {
				const wrapper = document.createElement('span');
				wrapper.style.visibility = 'hidden';
				wrapper.textContent = child.textContent;
				child.replaceWith(wrapper);
			}
		}

		const rowShouldBeDraggable = parentContainer.draggable; // TODO: does this work with tree views or only tables?

		// Use the gridcell div as positioning context so the input
		// has consistent size regardless of text content
		const gridCell = (cell as HTMLElement).closest(
			'[role="gridcell"], [role="rowheader"]',
		) as HTMLElement;
		const posParent = gridCell || (cell as HTMLElement);
		posParent.style.position = 'relative';

		const input = document.createElement('input');
		input.className = 'ui-treeview-inline-edit';

		input.value = entry.columns[column].text;

		// Accessible name for the cell editor: there is no visible <label>,
		// and the grid does not expose aria-row/colindex, so name the editor
		// after its column (series name, or role label like
		// "Categories"/"Y-Values") and the row's category label so it is
		// self-describing for screen readers.
		const headerInfo = treeViewData.headers?.[column];
		const columnLabel =
			headerInfo?.headerName || headerInfo?.text || _('Cell value');
		// Identify the row by its first category cell (a column with a header
		// but no series name), read fresh so it tracks edits. Fall back to the
		// positional row number when the row has no category text.
		let rowLabel = _('row %1').replace('%1', String(Number(entry.row) + 1));
		for (let c = 1; c < entry.columns.length; c++) {
			if (!treeViewData.headers?.[c]?.headerName && entry.columns[c]?.text) {
				rowLabel = entry.columns[c].text;
				break;
			}
		}
		input.setAttribute(
			'aria-label',
			_('%1, %2').replace('%1', columnLabel).replace('%2', rowLabel),
		);

		input.enterKeyHint = 'done';

		let cancelledUpdate = false;

		input.addEventListener(
			'keydown',
			(e) => {
				if (e.code === 'Enter') {
					if (this._gridMode) {
						// Commit the value (blur fires endEditing which sends
						// editend to core) and close the editor, returning to
						// the normal active-cell highlight. Focus is moved
						// back to the cell now; after the core rebuild lands,
						// _updateWidgetImpl restores focus to the active cell
						// of the new DOM (see the deferred focus path there).
						e.preventDefault();
						input.blur();
						this.updateActiveCellMarker(
							parentContainer,
							this._activeColumn,
							true,
						);
					} else {
						input.blur();
					}
				} else if (e.code === 'Escape') {
					cancelledUpdate = true;
					input.blur();
					if (this._gridMode) {
						e.preventDefault();
						this.updateActiveCellMarker(
							parentContainer,
							this._activeColumn,
							true,
						);
					}
				} else if (
					e.code === 'Tab' &&
					this._gridMode &&
					!e.altKey &&
					!e.ctrlKey &&
					!e.metaKey
				) {
					// Only plain Tab (next) and Shift+Tab (prev) commit and
					// move between cells. Alt/Ctrl/Meta+Tab are left to the
					// browser/OS (e.g. window switching) - don't preventDefault,
					// don't commit, don't move.
					e.preventDefault();
					const direction = e.shiftKey ? -1 : 1;
					// Commit current edit. blur fires synchronously and
					// runs endEditing which writes the value back.
					input.blur();
					const moved = this.moveActiveCell(
						parentContainer,
						0,
						direction,
						true,
						builder,
						treeViewData,
						entry,
					);
					if (moved) {
						// moveActiveCell focuses the new active cell; resolve
						// its row (which may differ from the edited one when
						// Tab wrapped to the next/previous row) and re-enter
						// edit mode on it.
						const focused = document.activeElement as HTMLElement;
						const newRow = (focused?.closest('.ui-treeview-entry') ||
							parentContainer) as HTMLElement;
						const newEntry = this.findEntryWithRow(
							treeViewData.entries,
							(newRow as any)._row,
						);
						if (newEntry)
							this.startEditingActiveCell(
								newRow,
								newEntry,
								builder,
								treeViewData,
							);
					}
				}
				e.stopImmediatePropagation(); // We need events to type and with some keys that doesn't happen (e.g. space which selects a different cell)
			},
			{ capture: true },
		);
		const conflictingEventTypes = ['click', 'dblclick'];
		for (const eventType of conflictingEventTypes) {
			input.addEventListener(eventType, (e) => {
				e.stopPropagation();
			});
		}
		input.addEventListener('blur', () => {
			// In grid mode, don't commit when the blur is caused by the
			// whole window losing focus (Alt+Tab, switching apps). Keep
			// the editor open and untouched so the edit is neither saved
			// nor lost; it resumes when the user returns. A genuine
			// in-app focus move (clicking another cell, Tab, etc.) keeps
			// document focus, so endEditing runs as normal.
			if (this._gridMode && !document.hasFocus()) return;
			this.endEditing(
				builder,
				cancelledUpdate,
				cell,
				column,
				entry,
				input,
				parentContainer,
				posParent,
				rowShouldBeDraggable,
				treeViewData,
			);
		});

		parentContainer.draggable = false;
		(
			parentContainer.parentElement as HTMLElement & { onFocus?: () => void }
		).onFocus = () => {
			/* no-op */
		};
		// We need to cancel focus events - which are used when we select - or we will blur our input and stop editing
		// The grab_focus is on the grid we're already in - i.e. we're not changing anything about what is being selected - so there is no need to re-do a selection/etc. once editing is done

		posParent.appendChild(input);
		input.focus();
	}

	endEditing(
		builder: JSBuilder,
		cancelledUpdate: boolean,
		cell: Element,
		column: number,
		entry: TreeEntryJSON,
		input: HTMLInputElement,
		parentContainer: HTMLElement,
		posParent: HTMLElement,
		rowShouldBeDraggable: boolean,
		treeViewData: TreeWidgetJSON,
	) {
		parentContainer.draggable = rowShouldBeDraggable;
		// Restore the container's no-op onFocus that build() installs (and
		// startEditing re-set), rather than clearing it. Clearing it to
		// undefined made a later core grab_focus (e.g. from the select sent
		// on arrow-key navigation) fall through to control.focus() and focus
		// the whole grid container instead of the active cell.
		(
			parentContainer.parentElement as HTMLElement & { onFocus?: () => void }
		).onFocus = () => {
			/* no-op: focus is managed on the rows/cells, not the container */
		};

		posParent.style.position = '';
		input.remove();

		const newValue = cancelledUpdate ? entry.columns[column].text : input.value;

		// cell is the ui-treeview-cell-text-content span — replace its
		// contents with the new value, removing the visibility-hidden
		// wrapper spans that startEditing created.
		cell.textContent = newValue;

		if (cancelledUpdate) return;

		this.commitEditValue(builder, treeViewData, entry, column, input.value);
	}

	// Send the edited cell value to core (set_cursor cell -> set_text).
	// Shared by endEditing (editor closes) and the grid Enter handler
	// (editor stays open).
	commitEditValue(
		builder: JSBuilder,
		treeViewData: TreeWidgetJSON,
		entry: TreeEntryJSON,
		column: number,
		value: string,
	) {
		// Keep the client-side model in sync. While the editor stays open
		// (grid Enter / Tab-to-next-cell) the core round-trip that would
		// refresh this is skipped, so without this, re-entering the cell
		// via startEditing would show the stale original value.
		if (entry.columns && entry.columns[column])
			entry.columns[column].text = value;
		builder.callback(
			'treeview',
			'editend',
			treeViewData,
			{ row: entry.row, column, value },
			builder,
		);
	}

	filterEntries(filter: string, immediately: boolean = false) {
		if (this._filterTimer) clearTimeout(this._filterTimer);

		var entriesToHide: Array<HTMLElement> = [];
		var allEntries = this._container.querySelectorAll('.ui-treeview-entry');

		filter = filter.trim();

		allEntries.forEach((entry: HTMLElement) => {
			if (filter === '') return;

			var cells = entry.querySelectorAll('div');
			for (var i in cells) {
				var entryText = cells[i].innerText;
				if (
					entryText &&
					entryText.toLowerCase().indexOf(filter.toLowerCase()) >= 0
				) {
					return;
				}
			}

			entriesToHide.push(entry);
		});

		const hideEntries = () => {
			allEntries.forEach((entry) => {
				window.L.DomUtil.removeClass(entry, 'hidden');
			});
			entriesToHide.forEach((entry) => {
				window.L.DomUtil.addClass(entry, 'hidden');
			});
		};

		if (immediately) hideEntries();
		else this._filterTimer = setTimeout(hideEntries, 100);
	}

	highlightEntries(searchTerm: string) {
		app.layoutingService.appendLayoutingTask(() => {
			var entriesToHighlight: Array<HTMLElement> = [];
			var allEntries = this._container.querySelectorAll('.ui-treeview-entry');

			searchTerm = searchTerm.trim();

			allEntries.forEach((entry: HTMLElement) => {
				if (searchTerm === '') return;

				var cells = entry.querySelectorAll('div');
				for (var i in cells) {
					var entryText = cells[i].innerText;
					if (
						entryText &&
						entryText.toLowerCase().indexOf(searchTerm.toLowerCase()) >= 0
					) {
						entriesToHighlight.push(entry);
					}
				}

				return;
			});

			allEntries.forEach((entry) => {
				window.L.DomUtil.removeClass(entry, 'highlighted');
			});
			entriesToHighlight.forEach((entry) => {
				window.L.DomUtil.addClass(entry, 'highlighted');
			});
		});
	}

	setupKeyEvents(data: TreeWidgetJSON, builder: JSBuilder) {
		this._container.addEventListener('keydown', (event) => {
			const listElements = this._container.querySelectorAll(
				`.ui-treeview-entry:not(.${this.PAGE_DIVIDER_ROW_CLASS})`,
			);
			this.handleKeyEvent(event, listElements, builder, data);
		});
	}

	setupFocusOutHandler() {
		this._container.addEventListener('focusout', (event) => {
			app.layoutingService.appendLayoutingTask(() => {
				const activeElement = document.activeElement as HTMLElement;
				const isFocusInTreeView =
					activeElement && this._container.contains(activeElement);

				if (!isFocusInTreeView) {
					const listElements = this._container.querySelectorAll(
						`.ui-treeview-entry:not(.${this.PAGE_DIVIDER_ROW_CLASS})`,
					);
					this.restoreInitialTabIndexes(
						Array.from(listElements) as Array<HTMLElement>,
					);
				}
			});
		});
	}

	restoreInitialTabIndexes(listElements: Array<HTMLElement>) {
		var selectedEntry: HTMLElement = null;
		listElements.forEach((entry: HTMLElement) => {
			if (entry.classList.contains('selected')) selectedEntry = entry;
			entry.tabIndex = -1;
		});
		if (this._gridMode) {
			// Tab stop lives on the active cell; the cell's tabindex was
			// set by updateActiveCellMarker and is what we want re-entry
			// focus to land on. Don't put a competing tabindex on the row.
			return;
		}
		if (selectedEntry) selectedEntry.tabIndex = 0;
		else if (listElements.length > 0) listElements[0].tabIndex = 0;
	}

	changeFocusedRow(
		listElements: Array<HTMLElement>,
		fromIndex: number,
		toIndex: number,
		builder: JSBuilder,
		data: TreeWidgetJSON,
	) {
		var nextElement = listElements.at(toIndex);

		if (this._gridMode) {
			// In grid mode the row is not focusable - the active cell is
			// the tab stop. Clean up the old row's cell marker + tabindex
			// and then apply marker/focus to the new row's active cell.
			if (fromIndex >= 0) {
				const oldRow = listElements.at(fromIndex);
				this.getRowCells(oldRow).forEach((c) => {
					c.classList.remove('ui-treeview-cell-active');
					c.tabIndex = -1;
				});
			}
			this.updateActiveCellMarker(
				nextElement as HTMLElement,
				this._activeColumn,
				true,
			);
		} else {
			nextElement.tabIndex = 0;
			nextElement.focus();
		}

		// In a menu a select is the choice of the entry, so the arrow keys only move the focus.
		if (data.serverSyncSelection !== false && !TreeViewControl.isMenu(data)) {
			(builder as any).callback(
				'treeview',
				'select',
				data,
				(nextElement as any)._row,
				builder,
			);
		}

		// Update tabindex so the new entry is in the tab order and the
		// old one is removed. Selected entries keep their tabindex so
		// they remain reachable via Tab.
		var nextInput = Array.from(
			listElements
				.at(toIndex)
				.querySelectorAll('.ui-treeview-entry > div > input'),
		) as Array<HTMLElement>;
		if (nextInput && nextInput.length)
			nextInput.at(0).removeAttribute('tabindex');

		if (fromIndex >= 0) {
			var oldElement = listElements.at(fromIndex);
			oldElement.tabIndex = -1;
			var oldInput = Array.from(
				listElements
					.at(fromIndex)
					.querySelectorAll('.ui-treeview-entry > div > input'),
			) as Array<HTMLElement>;
			if (oldInput && oldInput.length) oldInput.at(0).tabIndex = -1;
		}
	}

	getCurrentEntry(listElements: Array<HTMLElement>) {
		var focusedElement = document.activeElement as HTMLElement;
		// tr - row itself
		var currIndex = listElements.indexOf(focusedElement);
		// focus may sit on a cell (grid mode) or any descendant - climb to
		// the nearest row entry.
		if (currIndex < 0 && focusedElement) {
			const row = focusedElement.closest('.ui-treeview-entry') as HTMLElement;
			if (row) currIndex = listElements.indexOf(row);
		}
		// input - child of a row
		if (currIndex < 0)
			currIndex = listElements.indexOf(
				focusedElement.parentNode.parentNode as HTMLElement,
			);
		// no focused entry - try with selected one
		if (currIndex < 0) {
			var selected = listElements.filter((o) => {
				return o.classList.contains('selected');
			});
			if (selected && selected.length)
				currIndex = listElements.indexOf(selected[0]);
		}
		if (currIndex < 0) {
			for (var i in listElements) {
				var parent = listElements[i].parentNode;

				if (parent) parent = parent.parentNode;
				else break;

				if (parent && window.L.DomUtil.hasClass(parent, 'selected')) {
					currIndex = listElements.indexOf(listElements[i]);
					break;
				}
			}
		}

		return currIndex;
	}

	typeAheadSearch(
		listElements: Array<HTMLElement>,
		currIndex: number,
		char: string,
		builder: JSBuilder,
		data: TreeWidgetJSON,
	) {
		if (this._typeAheadTimer) clearTimeout(this._typeAheadTimer);
		this._typeAheadTimer = setTimeout(() => {
			this._typeAheadText = '';
		}, this.TYPE_AHEAD_RESET_TIMEOUT);

		this._typeAheadText += char.toLowerCase();
		const search = this._typeAheadText;

		// The kit finds the row in a long list, which has only some of its rows here, and
		// selects it.
		if (this._rowGapObserver) {
			const current =
				currIndex >= 0 ?
					Number((listElements[currIndex] as TreeRowElement)._row)
				:	-1;
			const row = search.length > 1 ? Math.max(current, 0) : current + 1;
			// The rows around the one that is found take the place of the ones last asked for.
			this._requestedRow = -1;
			this._findingRows++;
			builder.callback(
				'treeview',
				'findrow',
				data,
				{ row, text: search },
				builder,
			);
			return;
		}

		// With a single character, begin after the current row so repeated
		// presses of the same key step through the matches. With more, begin
		// at the current row so refining the text keeps the row in place when
		// it still matches instead of jumping to the next one.
		const startIndex =
			search.length > 1 ? Math.max(currIndex, 0)
			: currIndex >= 0 ? currIndex + 1
			: 0;
		const total = listElements.length;

		// A flat list matches the text anywhere in an entry, so values with
		// shared endings or embedded digits stay reachable; a real tree keeps
		// the usual jump to an entry that starts with the text.
		for (let i = 0; i < total; i++) {
			const index = (startIndex + i) % total;
			const el = listElements[index];
			if (el.clientHeight <= 0) continue;
			const text = el.innerText.trim().toLowerCase();
			const matches =
				this._isListbox ? text.indexOf(search) >= 0 : text.startsWith(search);
			if (matches) {
				this.changeFocusedRow(listElements, currIndex, index, builder, data);
				return;
			}
		}
	}

	expandSiblings(
		listElements: Array<HTMLElement>,
		currIndex: number,
		data: TreeWidgetJSON,
		builder: JSBuilder,
	) {
		if (currIndex < 0) return;
		const currentEntry = listElements[currIndex];
		const level = currentEntry.getAttribute('aria-level');
		if (!level) return;

		const parent = currentEntry.parentElement;
		if (!parent) return;

		const siblings = parent.querySelectorAll(
			'.ui-treeview-entry',
		) as NodeListOf<HTMLElement>;
		siblings.forEach((sibling: HTMLElement) => {
			if (
				sibling.getAttribute('aria-level') === level &&
				sibling.classList.contains('collapsed') &&
				sibling.hasAttribute('aria-expanded')
			) {
				const row = (sibling as any)._row;
				builder.callback('treeview', 'expand', data, row, builder);
				sibling.classList.remove('collapsed');
				sibling.setAttribute('aria-expanded', 'true');
			}
		});
	}

	handleKeyEvent(
		event: KeyboardEvent,
		nodeList: NodeList,
		builder: JSBuilder,
		data: TreeWidgetJSON,
	) {
		var preventDef = false;
		var listElements = Array.from(nodeList) as Array<HTMLElement>; // querySelector returns NodeList not array
		var treeLength = listElements.length;
		var currIndex = this.getCurrentEntry(listElements);

		if (event.key === 'ArrowDown') {
			if (currIndex < 0)
				this.changeFocusedRow(listElements, currIndex, 0, builder, data);
			else {
				var nextIndex = currIndex + 1;
				while (
					nextIndex < treeLength &&
					listElements[nextIndex].clientHeight <= 0
				)
					nextIndex++;
				if (
					nextIndex < treeLength &&
					!TreeViewControl.isRowGap(listElements[currIndex].nextElementSibling)
				)
					this.changeFocusedRow(
						listElements,
						currIndex,
						nextIndex,
						builder,
						data,
					);
			}
			preventDef = true;
		} else if (event.key === 'ArrowUp') {
			if (currIndex < 0)
				this.changeFocusedRow(
					listElements,
					currIndex,
					treeLength - 1,
					builder,
					data,
				);
			else {
				var nextIndex = currIndex - 1;
				while (nextIndex >= 0 && listElements[nextIndex].clientHeight <= 0)
					nextIndex--;
				if (nextIndex >= 0) {
					if (
						!TreeViewControl.isRowGap(
							listElements[currIndex].previousElementSibling,
						)
					)
						this.changeFocusedRow(
							listElements,
							currIndex,
							nextIndex,
							builder,
							data,
						);
				} else {
					const searchInput = this._container.querySelector(
						'.ui-treeview-search-input',
					) as HTMLElement;
					if (searchInput) searchInput.focus();
				}
			}

			preventDef = true;
		} else if (event.key === 'Home') {
			var firstIndex = 0;
			while (
				firstIndex < treeLength - 1 &&
				listElements[firstIndex].clientHeight <= 0
			)
				firstIndex++;
			if (firstIndex < treeLength)
				this.changeFocusedRow(
					listElements,
					currIndex,
					firstIndex,
					builder,
					data,
				);
			preventDef = true;
		} else if (event.key === 'End') {
			var lastIndex = treeLength - 1;
			while (lastIndex > 0 && listElements[lastIndex].clientHeight <= 0)
				lastIndex--;
			if (lastIndex >= 0)
				this.changeFocusedRow(
					listElements,
					currIndex,
					lastIndex,
					builder,
					data,
				);
			preventDef = true;
		} else if (event.key === '*') {
			this.expandSiblings(listElements, currIndex, data, builder);
			preventDef = true;
		} else if (
			event.key.length === 1 &&
			event.key !== ' ' &&
			!event.ctrlKey &&
			!event.altKey &&
			!event.metaKey &&
			!TreeViewControl.isEditableTarget(event.target)
		) {
			this.typeAheadSearch(listElements, currIndex, event.key, builder, data);
			preventDef = true;
		} else if (
			data.fireKeyEvents &&
			// FIXME: can callback return boolean?
			(builder as any).callback(
				'treeview',
				'keydown',
				{ id: data.id, key: event.key },
				currIndex,
				builder,
			)
		) {
			// used in mentions
			preventDef = true;
		}

		if (preventDef) {
			event.preventDefault();
			event.stopPropagation();
		}
	}

	static isRealTree(data: TreeWidgetJSON) {
		if (data.role) return data.role === 'tree' || data.role === 'treegrid';

		let isRealTreeView = false;
		for (var i in data.entries) {
			if (data.entries[i].children && data.entries[i].children.length) {
				isRealTreeView = true;
				break;
			}
		}
		return isRealTreeView;
	}

	getSortComparator(columnIndex: number, up: boolean) {
		return (a: HTMLElement, b: HTMLElement) => {
			if (!a || !b) return 0;

			var tda = a.querySelectorAll('div').item(columnIndex);
			var tdb = b.querySelectorAll('div').item(columnIndex);

			if (tda.querySelector('input')) {
				if (
					tda.querySelector('input').checked ===
					tdb.querySelector('input').checked
				)
					return 0;
				if (up) {
					if (
						tda.querySelector('input').checked >
						tdb.querySelector('input').checked
					)
						return 1;
					else return -1;
				} else if (
					tdb.querySelector('input').checked >
					tda.querySelector('input').checked
				)
					return 1;
				else return -1;
			}

			if (up)
				return tdb.innerText
					.toLowerCase()
					.localeCompare(tda.innerText.toLowerCase());
			else
				return tda.innerText
					.toLowerCase()
					.localeCompare(tdb.innerText.toLowerCase());
		};
	}

	sortByColumn(icon: HTMLSpanElement, columnIndex: number, up: boolean) {
		this.clearSorting();
		window.L.DomUtil.addClass(icon, up ? 'up' : 'down');
		const headerEl = icon.closest('.ui-treeview-header') as HTMLElement;
		if (headerEl) {
			headerEl.setAttribute('aria-sort', up ? 'ascending' : 'descending');
		}

		var toSort: Array<HTMLDivElement> = [];

		const container = this._container;
		container
			.querySelectorAll(
				':not(.ui-treeview-expanded-content) .ui-treeview-entry',
			)
			.forEach((item: HTMLDivElement) => {
				toSort.push(item);
				container.removeChild(item);
			});

		toSort.sort(this.getSortComparator(columnIndex, up));

		toSort.forEach((item) => {
			container.insertBefore(item, container.lastChild.nextSibling);
		});
	}

	clearSorting() {
		var icons = this._thead.querySelectorAll('.ui-treeview-header-sort-icon');
		icons.forEach((icon) => {
			window.L.DomUtil.removeClass(icon, 'down');
			window.L.DomUtil.removeClass(icon, 'up');
		});
		var headers = this._thead.querySelectorAll('.ui-treeview-header');
		headers.forEach((header: HTMLElement) => {
			header.removeAttribute('aria-sort');
		});
	}

	// The grid columns ahead of the columns of an entry: one for the checkbox
	// and one for the expander, when the tree has them.
	getLeadingColumns(): number {
		return (this._hasState ? 1 : 0) + (this._hasExpanderColumn ? 1 : 0);
	}

	fillHeaders(
		data: TreeWidgetJSON,
		headers: Array<TreeHeaderJSON>,
		builder: JSBuilder,
	) {
		if (!headers) return;

		this._thead = window.L.DomUtil.create(
			'div',
			'ui-treeview-headers',
			this._container,
		);

		this._thead.setAttribute('role', 'row');

		let dummyCells = this._columns - headers.length;
		if (this._hasState) dummyCells++;
		this._thead.style.gridColumn =
			'1 / ' + (this._columns + this.getLeadingColumns() + 1);

		// Empty header cells over the cells that come before the headed columns:
		// the checkbox, the expander and the columns without a header.
		if (this._hasState) {
			this.fillHeader({ text: '', sortable: false }, builder);
			window.L.DomUtil.addClass(
				this._thead.lastChild,
				'ui-treeview-state-column',
			);
		}
		if (this._hasExpanderColumn) {
			this.fillHeader({ text: '', sortable: false }, builder);
			window.L.DomUtil.addClass(
				this._thead.lastChild,
				'ui-treeview-expander-column',
			);
		}
		// An icon column without a heading of its own shares a column with the text after it
		// in the dialog description, so the first heading spans both.
		const iconCells = this._columns - headers.length;
		if (!headers.length)
			for (let index = 0; index < iconCells; index++) {
				this.fillHeader({ text: '', sortable: false }, builder);
				window.L.DomUtil.addClass(
					this._thead.lastChild,
					'ui-treeview-icon-column',
				);
			}

		for (const index in headers) {
			this.fillHeader(headers[index], builder, data, parseInt(index));
			if (index === '0' && iconCells > 0)
				(this._thead.lastChild as HTMLElement).style.gridColumn =
					'span ' + (iconCells + 1);
			const column = parseInt(index) + this._columns - headers.length;
			if (this._toggleColumns.has(column))
				window.L.DomUtil.addClass(
					this._thead.lastChild,
					'ui-treeview-toggle-column',
				);

			if (headers[index].sortable === false) continue;

			var clickFunction = (columnIndex: number, icon: HTMLSpanElement) => {
				return () => {
					if (data.sortLocally) {
						if (window.L.DomUtil.hasClass(icon, 'down'))
							this.sortByColumn(icon, columnIndex + dummyCells, true);
						else this.sortByColumn(icon, columnIndex + dummyCells, false);
					} else
						builder.callback('treeview', 'columnclick', data, index, builder);
				};
			};

			const lastHeader = this._thead.lastChild as HTMLElement;
			const button = lastHeader.querySelector(
				'.ui-treeview-header-button',
			) as HTMLElement;
			button.onclick = clickFunction(
				parseInt(index),
				lastHeader.querySelector(
					'.ui-treeview-header-sort-icon',
				) as HTMLSpanElement,
			);
		}
	}

	makeEmptyList(data: TreeWidgetJSON, builder: JSBuilder) {
		// contentbox and tree can never be empty, 1 page or 1 sheet always exists
		if (data.id === 'contenttree') {
			var tr = window.L.DomUtil.create(
				'div',
				builder.options.cssClass + ' ui-treview-entry ui-treeview-placeholder',
				this._container,
			);
			tr.innerText = _(
				'Headings and objects that you add to the document will appear here',
			);
		} else {
			window.L.DomUtil.addClass(this._container, 'empty');
			if (data.hideIfEmpty)
				window.L.DomUtil.addClass(this._container, 'hidden');
		}
	}

	// when no entry is selected - allow first one to be focusable
	makeTreeViewFocusable(enable: boolean) {
		const firstElement = this._container.querySelector(
			`.ui-treeview-entry:not(.${this.PAGE_DIVIDER_ROW_CLASS})`,
		);
		if (firstElement) {
			if (enable) (firstElement as HTMLElement).tabIndex = 0;
			else firstElement.removeAttribute('tabindex');
		}
	}

	fillEntries(
		data: TreeWidgetJSON,
		entries: Array<TreeEntryJSON>,
		builder: JSBuilder,
		level: number,
		parent: HTMLElement,
		selection: { hasSelectedEntry: boolean } = { hasSelectedEntry: false },
	) {
		// A menu lists only the actions that apply to the entry it was opened on,
		// the same as the document context menu, so the loop skips a disabled entry.
		const hideDisabled =
			TreeViewControl.isMenu(data) &&
			!TreeViewControl.menuShowsDisabled(entries);

		for (const index in entries) {
			if (hideDisabled && entries[index].enabled === false) continue;
			if (entries[index].selected) selection.hasSelectedEntry = true;
			this.fillEntry(data, entries[index], builder, level, parent, selection);
		}

		if (entries && entries.length === 0) this.makeEmptyList(data, builder);

		// we need to provide a way for making the treeview control focusable
		// when no entry is selected, at the top level or inside a subtree
		if (level === 1 && !selection.hasSelectedEntry)
			this.makeTreeViewFocusable(true);
	}

	showSearchBar(parent: HTMLElement) {
		const searchBox = document.createElement('input');
		// A form field needs its own id. Derive it from the treeview id, the
		// way the row and header ids are, so it stays the same when the
		// treeview is rebuilt.
		searchBox.id = this._container.id + '-search-input';
		searchBox.type = 'search';
		searchBox.setAttribute(
			'class',
			'jsdialog ui-edit ui-treeview-search-input',
		);
		searchBox.setAttribute('aria-label', _('Search items'));
		searchBox.setAttribute('aria-controls', this._container.id);
		searchBox.placeholder = _('Search...');
		searchBox.addEventListener('input', () =>
			this.filterEntries(searchBox.value),
		);

		// A rebuilt treeview is built while the old one is still on the page. The
		// new field takes over the text of the old field with the same id, and the
		// entries are filtered at once, so the list keeps its filtered state.
		const previousSearchBox = document.getElementById(
			searchBox.id,
		) as HTMLInputElement;
		if (previousSearchBox && previousSearchBox.value) {
			searchBox.value = previousSearchBox.value;
			this.filterEntries(searchBox.value, true);
		}

		const searchContainer = document.createElement('div');
		searchContainer.className = 'ui-treeview-search-container';
		searchContainer.style.gridColumn = '1 / ' + this._maxColumnsIncludingState;
		searchContainer.appendChild(searchBox);

		parent.insertAdjacentElement('afterbegin', searchContainer);
	}

	fillEntry(
		data: TreeWidgetJSON,
		entry: TreeEntryJSON,
		builder: JSBuilder,
		level: number,
		parent: HTMLElement,
		selection?: { hasSelectedEntry: boolean },
	): Array<HTMLElement> {
		const entryElements = new Array<HTMLElement>();
		const row: HTMLElement = this.fillRow(data, entry, builder, level, parent);
		entryElements.push(row);

		if (entry.children && entry.children.length) {
			window.L.DomUtil.addClass(row, 'ui-treeview-expandable');
			const subGrid = window.L.DomUtil.create(
				'div',
				'ui-treeview-expanded-content',
				parent,
			);
			if (this._containerRole === 'tree') subGrid.setAttribute('role', 'group');
			else if (this._containerRole === 'treegrid')
				subGrid.setAttribute('role', 'rowgroup');
			entryElements.push(subGrid);

			const dummyColumns = this.getLeadingColumns();
			subGrid.style.gridColumn = '1 / ' + (this._columns + dummyColumns + 1);
			if (this._columns + dummyColumns + 1 > this._maxColumnsIncludingState) {
				this._maxColumnsIncludingState = this._columns + dummyColumns + 1;
			}

			this.fillEntries(
				data,
				entry.children,
				builder,
				level + 1,
				subGrid,
				selection,
			);
		}

		return entryElements;
	}

	getColumnType(column: TreeColumnJSON) {
		const isString = column.link || column.text;
		const isIcon =
			column.collapsed ||
			column.collapsedimage ||
			column.expanded ||
			column.expandedimage;

		let columnType = 'unknown';
		if (this.isSeparator(column)) columnType = 'separator';
		else if (isString) columnType = 'string';
		else if (isIcon) columnType = 'icon';

		return columnType;
	}

	preprocessColumnData(entires: Array<TreeEntryJSON>) {
		if (!entires || !entires.length) return;

		// generate array of types for each entry
		const columnTypes = entires
			.map(
				(entry: TreeEntryJSON): Array<string> => {
					const currentTypes = new Array<string>();

					entry.columns.forEach((column: TreeColumnJSON) => {
						currentTypes.push(this.getColumnType(column));
					});

					return currentTypes;
				},
				// use the longest entry - naive approach
			)
			.reduce((prev: Array<string>, next: Array<string>): Array<string> => {
				if (!next || prev.length > next.length) return prev;
				return next;
			});

		// put missing dummy columns where are missing
		entires.forEach((entry: TreeEntryJSON) => {
			const existingColumns = entry.columns;
			const missingColumns = columnTypes.length - existingColumns.length;
			if (missingColumns <= 0) return;

			const newColumns = Array<TreeColumnJSON>();
			let targetIndex = 0;
			let existingIndex = 0;
			while (targetIndex < columnTypes.length) {
				const isExistingColumn = existingIndex < existingColumns.length;
				const currentType =
					isExistingColumn ?
						this.getColumnType(existingColumns[existingIndex])
					:	'unknown';

				if (currentType === 'separator') break; // don't add new columns - full width

				if (!isExistingColumn || currentType !== columnTypes[targetIndex]) {
					newColumns.push({ text: '' });
				} else {
					newColumns.push(existingColumns[existingIndex]);
					existingIndex++;
				}

				targetIndex++;
			}
			entry.columns = newColumns;
		});
	}

	static isMenu(data: TreeWidgetJSON): boolean {
		if (data.type === 'menu') return true;
		return false;
	}

	// Whether a menu shows its disabled entries. A menu lists only the actions that apply to
	// the entry it was opened on. A menu with no enabled entry shows them all greyed.
	static menuShowsDisabled(entries: Array<TreeEntryJSON>): boolean {
		return !entries.some((entry) => entry.enabled !== false);
	}

	// Icons for the entries of the engine menus, by entry id.
	static menuEntryIcons: { [row: string]: string } = {
		rename: 'lc_rename.svg',
		delete: 'lc_delete.svg',
	};

	// Puts an icon in front of the text when every entry that the menu shows has an icon.
	static withMenuIcons(data: TreeWidgetJSON): TreeWidgetJSON {
		const icons = TreeViewControl.menuEntryIcons;
		const entries = data.entries || [];
		const showsDisabled = TreeViewControl.menuShowsDisabled(entries);
		const shown = entries.filter(
			(entry) => showsDisabled || entry.enabled !== false,
		);
		if (!shown.length || !shown.every((entry) => icons[entry.row])) return data;

		return {
			...data,
			entries: entries.map((entry) => ({
				...entry,
				columns: [
					{ collapsed: icons[entry.row] || '' },
					...(entry.columns || []),
				],
			})),
		};
	}

	static isAutoFilter(data: TreeWidgetJSON): boolean {
		if (data.id === 'check_list_box' || data.id === 'check_tree_box')
			return true;
		return false;
	}

	// Keys the grid's container handler would otherwise turn into row
	// navigation while the user is editing a column header name.
	static headerNameOwnedKeys = [
		'ArrowUp',
		'ArrowDown',
		'ArrowLeft',
		'ArrowRight',
		'Home',
		'End',
		'*',
	];

	// True when the key was typed into a text field, such as the tree's own
	// search box, where it should edit that field rather than jump in the list.
	static isEditableTarget(target: EventTarget | null): boolean {
		const element = target as HTMLElement;
		if (!element || !element.tagName) return false;
		const tag = element.tagName.toLowerCase();
		return tag === 'input' || tag === 'textarea' || element.isContentEditable;
	}

	static hasSearchField(data: TreeWidgetJSON): boolean {
		return (
			!data.noSearchField &&
			!TreeViewControl.isMenu(data) &&
			!TreeViewControl.isAutoFilter(data) &&
			TreeViewControl.isListbox(data) &&
			data.entries &&
			data.entries.length > 25
		);
	}

	static isListbox(data: TreeWidgetJSON): boolean {
		if (data.role) return data.role === 'listbox';

		if (TreeViewControl.isRealTree(data)) return false;

		const columns = TreeViewControl.countColumns(data);
		if (columns !== 1) return false;

		if (data.headers && data.headers.length > 0) return false;

		if (data.entries) {
			for (const entry of data.entries) {
				if (entry.children && entry.children.length > 0) return false;
			}
		}

		return true;
	}

	focusSelectedRow() {
		if (this._gridMode) return;
		if (this._container.classList.contains('sidebar')) return;
		if (this._container.querySelector('.ui-treeview-inline-edit')) return;

		const selected = this._container.querySelector(
			'.ui-treeview-entry.selected',
		) as HTMLElement | null;
		if (!selected) return;

		selected.focus({ preventScroll: true });
		const blockOption = JSDialog.ScrollIntoViewBlockOption('nearest');
		selected.scrollIntoView({ block: blockOption, inline: 'nearest' });
	}

	// Scrolls the list itself, and no element around it, by the least amount that shows the
	// selected row below the sticky search field. A row that is already in view stays where it is.
	scrollSelectedRowIntoView() {
		const selected = this._container.querySelector(
			'.ui-treeview-entry.selected',
		) as HTMLElement | null;
		if (!selected) return;

		const row = selected.getBoundingClientRect();
		if (row.height === 0) return;

		const list = this._container.getBoundingClientRect();
		const search = this._container.querySelector(
			':scope > .ui-treeview-search-container',
		) as HTMLElement | null;
		const viewTop =
			list.top + this._container.clientTop + (search ? search.offsetHeight : 0);
		const viewBottom =
			list.top + this._container.clientTop + this._container.clientHeight;

		if (row.top < viewTop) this._container.scrollTop -= viewTop - row.top;
		else if (row.bottom > viewBottom)
			this._container.scrollTop += row.bottom - viewBottom;
	}

	// True for the gap that stands for the rows of a long list that are not loaded.
	static isRowGap(element: Element | null): boolean {
		return !!element && element.classList.contains('ui-treeview-rows-gap');
	}

	// Puts a gap as tall as the rows that are left out wherever the row numbers of a long
	// list skip some, so the list is as long as all of its rows.
	private fillRowGaps(data: TreeWidgetJSON, builder: JSBuilder) {
		if (this._rowGapObserver) this._rowGapObserver.disconnect();
		this._rowGapObserver = new IntersectionObserver(
			(entries: Array<IntersectionObserverEntry>) =>
				this.showRowsInView(entries, data, builder),
		);

		const rows = data.entries.map((entry) => this._rows.get(String(entry.row)));
		const ahead = this.ROWS_LOADED_AHEAD;
		const isOption = this._containerRole === 'listbox';
		let next = 0;
		this._builtEntries.clear();
		this._rowGaps = [];
		rows.forEach((row: HTMLElement, index: number) => {
			const position = Number(data.entries[index].row);
			this._builtEntries.set(
				String(position),
				JSON.stringify(data.entries[index]),
			);
			if (isOption) {
				row.setAttribute('aria-posinset', String(position + 1));
				row.setAttribute('aria-setsize', String(data.totalEntries));
			} else row.setAttribute('aria-rowindex', String(position + 1));

			if (position > next) {
				const gap: TreeRowElement = window.L.DomUtil.create(
					'div',
					'ui-treeview-rows-gap',
				);
				gap.style.setProperty('--treeview-rows', String(position - next));
				gap._row = next;
				gap._rowCount = position - next;
				this._container.insertBefore(gap, row);
				this._rowGapObserver.observe(gap);
				this._rowGaps.push(gap);

				const before = data.entries[index - 1 - ahead];
				if (before && Number(before.row) === next - 1 - ahead)
					this._rowGapObserver.observe(rows[index - 1 - ahead]);
				const after = data.entries[index + ahead];
				if (after && Number(after.row) === position + ahead)
					this._rowGapObserver.observe(rows[index + ahead]);
			}
			next = position + 1;
		});
		if (!isOption)
			this._container.setAttribute('aria-rowcount', String(data.totalEntries));
	}

	// Asks for the rows around the place of a gap, or of a row near a gap, that came into
	// view.
	private showRowsInView(
		entries: Array<IntersectionObserverEntry>,
		data: TreeWidgetJSON,
		builder: JSBuilder,
	) {
		const entry = entries.find((entry) => entry.isIntersecting);
		if (!entry) return;

		const target = entry.target as TreeRowElement;
		let row = Number(target._row);
		if (target._rowCount) {
			const hidden = entry.intersectionRect.top - entry.boundingClientRect.top;
			row += Math.floor(
				(hidden / entry.boundingClientRect.height) * target._rowCount,
			);
		}
		if (row === this._requestedRow) return;
		this._requestedRow = row;
		builder.callback('treeview', 'showrows', data, row, builder);
	}

	// Puts the rows of newData in place of the rows of a long list. The list stays as it
	// is, with its scroll position.
	redrawRows(
		data: TreeWidgetJSON,
		newData: TreeWidgetJSON,
		builder: JSBuilder,
	): boolean {
		if (!this._rowGapObserver || newData.totalEntries === undefined)
			return false;

		const focused = document.activeElement as HTMLElement | null;
		const focusedRow =
			focused && this._container.contains(focused) ?
				focused.closest('.ui-treeview-entry')
			:	null;

		// A row whose entry is the same as before stays, and the others are built again.
		const oldRows = this._rows;
		const oldFirstRow = oldRows.values().next().value;
		this._rows = new Map<string, HTMLElement>();
		const newRows = document.createElement('div');
		let previous: HTMLElement = null;
		for (const entry of newData.entries) {
			const key = String(entry.row);
			let row = oldRows.get(key);
			if (row && this._builtEntries.get(key) === JSON.stringify(entry)) {
				this._rows.set(key, row);
				oldRows.delete(key);
			} else {
				row = this.fillRow(data, entry, builder, 1, newRows);
				if (previous) previous.after(row);
				else this._container.insertBefore(row, oldFirstRow);
			}
			previous = row;
		}
		// The gaps go after the rows, so the list keeps its height, and with it its scroll
		// position, while the focus leaves a row that is removed.
		oldRows.forEach((row) => row.remove());
		this._rowGaps.forEach((gap) => gap.remove());

		data.entries = newData.entries;
		data.totalEntries = newData.totalEntries;
		this._container.style.setProperty(
			'--treeview-longest-entry',
			String(newData.longestEntry),
		);
		this.fillRowGaps(data, builder);
		if (!newData.entries.some((entry) => entry.selected))
			this.makeTreeViewFocusable(true);

		const found =
			this._findingRows > 0 && newData.entries.find((entry) => entry.selected);
		if (this._findingRows > 0) this._findingRows--;
		if (found) {
			this.scrollSelectedRowIntoView();
			const row = this._rows.get(String(found.row));
			row.tabIndex = 0;
			row.focus({ preventScroll: true });
		} else if (focusedRow) {
			// The focus goes to the row that was asked for, which is in view, when its own
			// row is left out.
			const target =
				document.getElementById(focused.id) ||
				this._rows.get(String(this._requestedRow));
			if (target) target.focus({ preventScroll: true });
		}
		return true;
	}

	static findSelectedRow(
		entries: Array<TreeEntryJSON>,
	): number | string | undefined {
		for (const entry of entries || []) {
			if (entry.selected === true) return entry.row;
			const row = TreeViewControl.findSelectedRow(entry.children);
			if (row !== undefined) return row;
		}
		return undefined;
	}

	build(
		data: TreeWidgetJSON,
		builder: JSBuilder,
		parentContainer: HTMLElement,
	) {
		this._isRealTree = TreeViewControl.isRealTree(data);
		this._isListbox = TreeViewControl.isListbox(data);
		this._columns = TreeViewControl.countColumns(data);
		this._hasState = TreeViewControl.hasState(data);
		this._hasExpanderColumn =
			this._isRealTree && !!data.headers && data.headers.length > 0;
		this._hasIcon = TreeViewControl.hasIcon(data);
		this._toggleColumns = TreeViewControl.getToggleColumns(data);
		this._isSimpleList = TreeViewControl.isSimpleList(data);
		this._isNavigator = this.isNavigator(data);
		this._singleClickActivate = TreeViewControl.isSingleClickActivate(data);
		this._containerRole =
			data.role ||
			(this._isRealTree ?
				this._isNavigator ?
					'tree'
				:	'treegrid'
			: this._isListbox ? 'listbox'
			: 'grid');

		this._tbody = this._container;
		(this._container as any).onSelect = (position: number) => {
			this.selectEntryByRow(position, false);
			app.layoutingService.appendLayoutingTask(() =>
				this.scrollSelectedRowIntoView(),
			);
		};
		(this._container as any).onReeditCell = (row: number, col: number) => {
			this.reeditCell(row, col, builder, data);
		};
		(this._container as any).filterEntries = this.filterEntries.bind(this);
		(this._container as any).highlightEntries =
			this.highlightEntries.bind(this);

		// A core grab_focus goes to the selected row
		(this._container as any).onFocus = () => this.focusSelectedRow();

		this.setupDragAndDrop(data, builder);
		this.setupKeyEvents(data, builder);
		this.setupFocusOutHandler();

		this._container.setAttribute('role', this._containerRole);
		if (data.heightRows)
			this._container.style.setProperty(
				'--treeview-height-rows',
				String(data.heightRows),
			);
		if (data.widthChars)
			this._container.style.setProperty(
				'--treeview-width-chars',
				String(data.widthChars),
			);
		if (this._isRealTree && (!data.headers || data.headers.length === 0))
			window.L.DomUtil.addClass(this._container, 'ui-treeview-tree');
		if (this._isSimpleList) {
			window.L.DomUtil.addClass(this._container, 'ui-treeview-simple-list');
			// The list takes its width from the length of the longest text.
			this._container.style.setProperty(
				'--treeview-longest-entry',
				String(TreeViewControl.getLongestTextLength(data)),
			);
			this.setupSimpleListTooltips(builder.map);
		}
		// A column of checkboxes is as wide as a checkbox or its header, and
		// each header sits over its column.
		if (this._toggleColumns.size) {
			window.L.DomUtil.addClass(this._container, 'ui-treeview-toggle-columns');
			const tracks = [];
			if (this._hasState) tracks.push('auto');
			if (this._hasExpanderColumn) tracks.push('auto');
			for (let index = 0; index < this._columns; index++)
				tracks.push(this._toggleColumns.has(index) ? 'min-content' : 'auto');
			this._container.style.gridTemplateColumns = tracks.join(' ');
		}

		this.preprocessColumnData(data.entries);
		this.fillHeaders(data, data.headers, builder);
		this.fillEntries(data, data.entries, builder, 1, this._tbody);
		if (this._isSimpleList && data.totalEntries !== undefined)
			this.fillRowGaps(data, builder);
		else if (data.totalEntries !== undefined)
			app.console.error(
				'treeview: "' +
					data.id +
					'" has only some of its rows, and is not a list that can load the others',
			);

		if (TreeViewControl.hasSearchField(data)) {
			this.showSearchBar(this._container);
		}

		return true;
	}
}

JSDialog.treeView = function (
	parentContainer: HTMLElement,
	data: TreeWidgetJSON,
	builder: JSBuilder,
) {
	if (TreeViewControl.isMenu(data)) data = TreeViewControl.withMenuIcons(data);

	const entryTexts: { [row: string]: string } = {};
	let hasRenderer = !!data.customEntryRenderer;
	const collectEntryTexts = (entries: Array<TreeEntryJSON>) => {
		for (const entry of entries || []) {
			const columns = entry.columns || [];
			if (columns.some((column) => column.customEntryRenderer))
				hasRenderer = true;
			entryTexts[entry.row] = columns
				.map((column) => column.text)
				.concat(entry.text)
				.join('\t');
			collectEntryTexts(entry.children);
		}
	};
	collectEntryTexts(data.entries);

	if (hasRenderer) {
		if (!builder.rendersCache[data.id])
			builder.rendersCache[data.id] = {
				persistent: false,
				images: [],
				dpiScale: window.devicePixelRatio,
			};

		const rendersCache = builder.rendersCache[data.id];
		if (!rendersCache.persistent) {
			const cachedTexts = rendersCache.entryTexts || {};
			for (const row of Object.keys(rendersCache.images)) {
				if (cachedTexts[row] !== entryTexts[row])
					delete rendersCache.images[row];
			}
			rendersCache.entryTexts = entryTexts;
		}
	}

	// A rebuilt treeview is built while the old one is still on the page, so the old row with the
	// same id tells whether the selection moved to another row.
	const selectedRow = TreeViewControl.findSelectedRow(data.entries);
	const previousRow =
		selectedRow !== undefined ?
			document.getElementById(data.id + '_' + selectedRow)
		:	null;
	const selectionMoved =
		selectedRow !== undefined &&
		!(previousRow && previousRow.classList.contains('selected'));

	var treeView = new TreeViewControl(data, builder);
	treeView.build(data, builder, parentContainer);
	parentContainer.appendChild(treeView._container);

	// The task runs after a rebuild has put back the scroll position of the old list.
	if (selectionMoved)
		app.layoutingService.appendLayoutingTask(() =>
			treeView.scrollSelectedRowIntoView(),
		);

	// Set up the initial active-cell tab stop on the selected row so Tab
	// from outside lands directly on a cell instead of the (invisible)
	// row. Deferred so the dialog DOM is fully attached and the _gridMode
	// getter resolves correctly.
	app.layoutingService.appendLayoutingTask(() => {
		if (!treeView._gridMode) return;
		const selected = treeView._container.querySelector(
			'.ui-treeview-entry.selected',
		) as HTMLElement;
		if (!selected) return;
		// Restore the persisted active column (set on the parent element
		// by setActiveColumn) so a widget rebuild keeps the user's
		// position. Falls back to column 1 (first interactive cell).
		const parent = treeView._container.parentElement as HTMLElement | null;
		const persisted = parent && (parent as any)._chartDataActiveColumn;
		if (typeof persisted === 'number' && persisted >= 1)
			treeView.setActiveColumn(persisted);
		else if (treeView._activeColumn < 1) treeView.setActiveColumn(1);
		treeView.updateActiveCellMarker(selected, treeView._activeColumn);
	});

	const updateRenders: CustomEntryRenderCallback = (pos: number | string) => {
		const row = treeView.findEntryWithRow(data.entries, pos);
		if (!row) {
			console.error('treeview updateRenders: row "' + pos + '" not found');
			return;
		}

		const originalRow = treeView._rows.get(String(pos));
		if (!originalRow) {
			console.error('treeview updateRenders: missing original row');
			return;
		}

		const activeElement = document.activeElement as HTMLElement | null;
		const wasRowFocused = activeElement === originalRow;
		const isExpandable = originalRow.classList.contains(
			'ui-treeview-expandable',
		);
		const originalSubTree =
			isExpandable ? (originalRow.nextSibling as HTMLElement | null) : null;
		const focusedChildId =
			(
				!wasRowFocused &&
				activeElement &&
				activeElement.id &&
				(originalRow.contains(activeElement) ||
					(originalSubTree && originalSubTree.contains(activeElement)))
			) ?
				activeElement.id
			:	null;
		const focusedTabZero =
			activeElement ? activeElement.getAttribute('tabindex') === '0' : false;
		const wasSelected = originalRow.classList.contains('selected');
		const originalTabIndex = originalRow.getAttribute('tabindex');

		const level = parseInt(originalRow.getAttribute('level'));
		const dummyParent = document.createElement('div');
		const newRow: Array<HTMLElement> = treeView.fillEntry(
			data,
			row,
			builder,
			level,
			dummyParent,
		);

		if (wasSelected && !newRow[0].classList.contains('selected')) {
			window.L.DomUtil.addClass(newRow[0], 'selected');
			newRow[0].setAttribute('aria-selected', 'true');
		}
		if (originalTabIndex === '0') newRow[0].tabIndex = 0;

		if (isExpandable) {
			// we need to remove also sub nodes
			originalRow.nextSibling.replaceWith(newRow[1]);
			originalRow.replaceWith(newRow[0]);
		} else {
			originalRow.replaceWith(newRow[0]);
		}

		treeView._rows.set(String(pos), newRow[0]);

		if (wasRowFocused) {
			newRow[0].focus({ preventScroll: true });
		} else if (focusedChildId) {
			const restoredChild = treeView._container.querySelector(
				'[id="' + CSS.escape(focusedChildId) + '"]',
			) as HTMLElement | null;
			if (restoredChild) {
				if (focusedTabZero) restoredChild.tabIndex = 0;
				restoredChild.focus({ preventScroll: true });
			}
		}
		app.console.debug('treeview: updated render for pos: ' + pos);
	};

	(treeView._container as any).updateRenders = updateRenders;
	(treeView._container as any).onRedraw = (newData: TreeWidgetJSON) =>
		treeView.redrawRows(data, newData, builder);

	return false;
};

JSDialog.TreeViewHasSearchField = TreeViewControl.hasSearchField;

JSDialog.isDnDActive = function () {
	var dndElements = document.querySelectorAll('.droptarget');
	return dndElements && dndElements.length;
};
