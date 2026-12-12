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
 * JSDialog.IconView - icon view widget
 *
 * Example JSON:
 * {
 *     id: 'id',
 *     type: 'iconview',
 *     singleclickactivate: true,
 *     entries: [
 *         { text: 'some text', tooltip: 'some tooltip', image: 'encoded png', selected: false },
 *         { text: 'some text', iconpath: 'sd/cmd/transition-wipe.png', icon: 'lc_transition-wipe.svg' }
 *     ]
 * }
 */

declare var JSDialog: any;
declare var UNOKey: any;

/// Falls back to the engine's render when this build ships no icon for it.
function _createEntryImageFromCommand(
	parent: HTMLElement,
	builder: JSBuilder,
	entryData: IconViewEntry,
	command: string,
	hasText: boolean,
) {
	const img = window.L.DomUtil.create(
		'img',
		builder.options.cssClass,
		parent,
	) as HTMLImageElement;

	img.alt = hasText ? '' : entryData.text || entryData.tooltip || '';
	_setEntryTooltip(img, builder, entryData);
	setupSize(entryData, img);

	img.addEventListener(
		'error',
		function () {
			window.L.DomUtil.remove(img);
			const placeholder = window.L.DomUtil.create(
				'span',
				builder.options.cssClass,
				parent,
			);
			setupSize(entryData, placeholder);
			placeholder.innerText = entryData.text ? entryData.text : '';
			(parent.parentNode as any).requestRenders(entryData, placeholder, parent);
		},
		{ once: true },
	);

	app.LOUtil.setImage(
		img,
		app.LOUtil.getIconNameOfCommand(command),
		builder.map,
	);
}

/// An entry with an image of the icon theme of the engine shows an icon of ours for it, or the
/// icon of that theme.
function _createEntryImageFromIconPath(
	parent: HTMLElement,
	builder: JSBuilder,
	entryData: IconViewEntry,
	iconPath: string,
	hasText: boolean,
) {
	const img = window.L.DomUtil.create(
		'img',
		builder.options.cssClass,
		parent,
	) as HTMLImageElement;

	img.alt = hasText ? '' : entryData.text || entryData.tooltip || '';
	_setEntryTooltip(img, builder, entryData);
	setupSize(entryData, img);

	const iconName =
		app.LOUtil.getIconNameOfIconPath(iconPath) ||
		app.LOUtil.getIconNameOfIcon(entryData.icon);
	if (iconName) {
		app.LOUtil.setImage(img, iconName, builder.map);
		app.LOUtil.setEngineBitmapFallback(img, undefined, iconPath);
	} else {
		app.LOUtil.showThemeIcon(img, iconPath);
	}
}

/// What the pointer shows on an entry. The placeholder carries it while the
/// image is on its way, and the image has to keep it once it arrives.
function _setEntryTooltip(
	element: HTMLElement,
	builder: JSBuilder,
	entryData: IconViewEntry,
) {
	const text = entryData.tooltip || entryData.text;
	if (!text) return;

	element.setAttribute('data-cooltip', text);
	window.L.control.attachTooltipEventListener(element, builder.map);
}

function _createEntryImage(
	parent: HTMLElement | undefined,
	builder: JSBuilder,
	entryData: IconViewEntry,
	image: string,
	hasText: boolean = false,
): HTMLImageElement {
	const img = window.L.DomUtil.create(
		'img',
		builder.options.cssClass,
		parent,
	) as HTMLImageElement;
	app.LOUtil.preventDrag(img);
	if (image) img.src = image;

	if (hasText) {
		img.alt = '';
	} else if (entryData.text) {
		img.alt = entryData.text;
	} else if (entryData.tooltip) {
		img.alt = entryData.tooltip;
	} else {
		img.alt = '';
	}

	_setEntryTooltip(img, builder, entryData);

	setupSize(entryData, img);
	return img;
}

function _createEntryText(parent: HTMLElement, entryData: IconViewEntry) {
	// Add text below Icon
	window.L.DomUtil.addClass(parent, 'icon-view-item-container');
	const placeholder = window.L.DomUtil.create(
		'span',
		'ui-iconview-entry-title',
		parent,
	);
	placeholder.setAttribute('aria-hidden', 'true');
	placeholder.innerText = entryData.text ? entryData.text : '';
}

function setupSize(entry: IconViewEntry, placeholder: HTMLElement) {
	// Ensure the placeholder is the same size as the image to avoid the dialog changing size
	if (entry.width && entry.height) {
		placeholder.style.width = entry.width + 'px';
		placeholder.style.height = entry.height + 'px';
		placeholder.style.overflow = 'hidden';
		placeholder.style.display = 'block';
	}
}

/// Shows the text of an entry whose image the engine draws on request, in the size of
/// that image when the entry gives one.
function _createEntryPlaceholder(
	parent: HTMLElement,
	builder: JSBuilder,
	entry: IconViewEntry,
): HTMLElement {
	const placeholder = window.L.DomUtil.create(
		'span',
		builder.options.cssClass,
		parent,
	) as HTMLElement;
	setupSize(entry, placeholder);
	placeholder.innerText = entry.text ? entry.text : '';
	_setEntryTooltip(placeholder, builder, entry);
	return placeholder;
}

// The image each entry is about to show while the browser decodes it. A newer image
// for the same entry takes its place, and the older swap then does nothing.
const pendingEntryImages = new WeakMap<HTMLElement, string>();

/// Puts the image the engine drew for an entry in place of what the entry holds, with
/// the title below it when the view shows text. With keepUntilDecoded the entry keeps
/// its placeholder until the image can be painted, so it never shows an empty box.
function _showRenderedEntry(
	entryContainer: HTMLElement,
	parentData: IconViewJSON,
	entry: IconViewEntry,
	image: string,
	builder: JSBuilder,
	keepUntilDecoded: boolean,
) {
	const hasText = !!(entry.text && parentData.textWithIconEnabled);

	let content: HTMLElement;
	let img: HTMLImageElement;
	if (hasText) {
		content = window.L.DomUtil.create('div', builder.options.cssClass);
		img = _createEntryImage(content, builder, entry, image, hasText);
		_createEntryText(content, entry);
	} else {
		img = _createEntryImage(undefined, builder, entry, image, hasText);
		content = img;
	}

	const swap = () => {
		if (pendingEntryImages.get(entryContainer) !== image) return;
		pendingEntryImages.delete(entryContainer);
		entryContainer.replaceChildren(content);
	};

	pendingEntryImages.set(entryContainer, image);
	if (keepUntilDecoded && typeof img.decode === 'function')
		img.decode().then(swap, swap);
	else swap();
}

/// Builds one entry of the view and returns it, or null for a separator. The entry goes at the
/// end of target, which is the view itself unless given.
function _iconViewEntry(
	parentContainer: IconViewElement,
	parentData: IconViewJSON,
	entry: IconViewEntry,
	builder: JSBuilder,
	target: Node = parentContainer,
): HTMLElement | null {
	const disabled = parentData.enabled === false;
	const hasText = !!(entry.text && parentData.textWithIconEnabled);
	const isMultiSelect = parentData.selectionmode === 'multiple';
	const ariaStateAttr = isMultiSelect ? 'aria-selected' : 'aria-checked';

	if (entry.separator && entry.separator === true) {
		if (entry.text) {
			const label = window.L.DomUtil.create(
				'div',
				builder.options.cssClass + ' ui-iconview-separator label',
				parentContainer,
			);
			label.innerText = entry.text;
		} else {
			window.L.DomUtil.create(
				'hr',
				builder.options.cssClass + ' ui-iconview-separator',
				parentContainer,
			);
		}
		return null;
	}

	const entryContainer = window.L.DomUtil.create(
		'div',
		builder.options.cssClass + ' ui-iconview-entry',
	);
	target.appendChild(entryContainer);

	//id is needed to find the element to regain focus after widget is updated. see updateWidget in Control.JSDialogBuilder.js
	entryContainer.id = parentData.id + '_' + entry.row;

	entryContainer.setAttribute('role', isMultiSelect ? 'option' : 'radio');
	if (hasText) entryContainer.setAttribute('aria-label', entry.text); // the title may be hidden
	// By default aria-selected/aria-checked should be false
	entryContainer.setAttribute(ariaStateAttr, 'false');

	if (entry.selected && entry.selected === true) {
		entryContainer.classList.add('selected');
		entryContainer.setAttribute(ariaStateAttr, 'true');
		entryContainer.setAttribute('tabindex', '0');
	} else {
		entryContainer.setAttribute('tabindex', '-1');
	}

	// Holds the place of an image that the engine draws on request.
	let placeholder: HTMLElement | null = null;

	if (entry.command) {
		_createEntryImageFromCommand(
			entryContainer,
			builder,
			entry,
			entry.command,
			hasText,
		);
	} else if (entry.iconpath) {
		_createEntryImageFromIconPath(
			entryContainer,
			builder,
			entry,
			entry.iconpath,
			hasText,
		);
	} else if (entry.ondemand) {
		placeholder = _createEntryPlaceholder(entryContainer, builder, entry);
	} else {
		_createEntryImage(entryContainer, builder, entry, entry.image, hasText);
	}

	if (hasText) _createEntryText(entryContainer, entry);

	// The image is asked for once the entry is complete. One that is already in the
	// cache replaces the placeholder and the title right away, the way an image from
	// the engine replaces them when it arrives.
	if (placeholder)
		parentContainer.requestRenders(entry, placeholder, entryContainer);

	if (!disabled) {
		const singleClick = parentData.singleclickactivate === true;
		entryContainer.addEventListener('click', function () {
			parentContainer
				.querySelectorAll('.ui-iconview-entry[tabindex="0"]')
				.forEach(function (el) {
					el.setAttribute('tabindex', '-1');
				});

			parentContainer
				.querySelectorAll('.ui-iconview-entry.selected')
				.forEach(function (el) {
					el.classList.remove('selected');
					el.setAttribute(ariaStateAttr, 'false');
				});

			entryContainer.setAttribute('tabindex', '0');
			entryContainer.focus();
			//avoid re-selecting already selected entry
			if (entryContainer.classList.contains('selected')) return;

			parentContainer.builderCallback('iconview', 'select', entry.row, builder);
			entryContainer.classList.add('selected');
			entryContainer.setAttribute(ariaStateAttr, 'true');

			if (singleClick) {
				parentContainer.builderCallback(
					'iconview',
					'activate',
					entry.row,
					builder,
				);
				JSDialog.focusMapUnlessInDialog(builder);
			}
		});

		entryContainer.addEventListener('contextmenu', function (e: Event) {
			parentContainer
				.querySelectorAll('.ui-iconview-entry')
				.forEach(function (el) {
					el.classList.remove('selected');
					el.setAttribute(ariaStateAttr, 'false');
				});

			parentContainer.builderCallback('iconview', 'select', entry.row, builder);
			entryContainer.classList.add('selected');
			entryContainer.setAttribute(ariaStateAttr, 'true');

			const contextMenuData: IconViewContextMenuData = {
				row: entry.row,
				clientX: (e as MouseEvent).clientX,
				clientY: (e as MouseEvent).clientY,
			};
			parentContainer.builderCallback(
				'iconview',
				'contextmenu',
				contextMenuData,
				builder,
			);
			e.preventDefault();
		});

		if (!singleClick) {
			entryContainer.addEventListener('dblclick', function () {
				parentContainer.builderCallback(
					'iconview',
					'activate',
					entry.row,
					builder,
				);
				JSDialog.focusMapUnlessInDialog(builder);
			});
		}
		builder._preventDocumentLosingFocusOnClick(entryContainer);

		const isInNotebookbar = builder.options.cssClass === 'notebookbar';
		entryContainer.addEventListener('keydown', function (e: KeyboardEvent) {
			const isSpace = e.key === ' ' || e.code === 'Space';
			const isEnter = e.key === 'Enter';
			if (isSpace || isEnter) {
				parentContainer.builderCallback(
					'iconview',
					'select',
					entry.row,
					builder,
				);
				parentContainer.builderCallback(
					'iconview',
					'keypress',
					isSpace ? UNOKey.SPACE : UNOKey.RETURN,
					builder,
				);
				if (isEnter) JSDialog.focusMapUnlessInDialog(builder);
				e.preventDefault();
			} else if (
				isInNotebookbar &&
				['ArrowUp', 'ArrowDown', 'ArrowLeft', 'ArrowRight'].includes(e.key)
			) {
				e.preventDefault();
				// In a notebookbar, arrows navigate the toolbar — don't send to core.
			} else {
				parentContainer.builderCallback(
					'iconview',
					'keypress',
					JSDialog.getUNOKeyCodeWithModifiers(e, builder.map),
					builder,
				);
			}
		});

		entryContainer.addEventListener('keyup', function (e: KeyboardEvent) {
			parentContainer.builderCallback(
				'iconview',
				'keyrelease',
				JSDialog.getUNOKeyCodeWithModifiers(e, builder.map),
				builder,
			);
		});
	}

	return entryContainer;
}

JSDialog.UpdateIconViewIndexes = function (iconview: HTMLElement) {
	if (!iconview) return;

	const entries = Array.from(
		iconview.querySelectorAll('.ui-iconview-entry'),
	) as HTMLElement[];
	if (!entries.length) return;

	const positionIn = (offsets: number[]) => {
		const distinct = Array.from(new Set(offsets)).sort((a, b) => a - b);
		return (offset: number) => distinct.indexOf(offset);
	};

	const rowOf = positionIn(entries.map((entry) => entry.offsetTop));
	const columnOf = positionIn(entries.map((entry) => entry.offsetLeft));

	entries.forEach((entry) => {
		entry.setAttribute(
			'index',
			rowOf(entry.offsetTop) + ':' + columnOf(entry.offsetLeft),
		);
	});
};

/// The last entry of the row that is at the top of the view, counting a row as there
/// once more than half of it shows.
function _lastEntryOfTopRow(iconview: HTMLElement): HTMLElement | null {
	const entries = iconview.querySelectorAll(
		'.ui-iconview-entry',
	) as NodeListOf<HTMLElement>;
	if (!entries.length) return null;

	const viewTop = iconview.getBoundingClientRect().top;
	const isBelowTop = (entry: HTMLElement) => {
		const rect = entry.getBoundingClientRect();
		return rect.top + rect.height / 2 > viewTop;
	};

	// The entries go down the view in order, so the first one below the top is found
	// by halving.
	let low = 0;
	let high = entries.length - 1;
	if (!isBelowTop(entries[high])) return null;
	while (low < high) {
		const middle = (low + high) >> 1;
		if (isBelowTop(entries[middle])) high = middle;
		else low = middle + 1;
	}

	const rowTop = entries[low].offsetTop;
	let last = low;
	while (last + 1 < entries.length && entries[last + 1].offsetTop === rowTop)
		last++;
	return entries[last];
}

/// Tells the engine which row the user has scrolled to the top, so the dialog can follow
/// it. A scroll that the view does itself to show a selection is not reported: there the
/// dialog already follows the selected entry. lastEntryOfTopRow gives the row of the last
/// entry in the top row of the view, or null when the view shows no entry.
function _setupTopRowScrolledReport(
	iconview: IconViewElement,
	builder: JSBuilder,
	lastEntryOfTopRow: () => string | null,
) {
	let scrolledByUser = false;
	const userScrolls = () => {
		scrolledByUser = true;
	};
	iconview.addEventListener('wheel', userScrolls, { passive: true });
	iconview.addEventListener('touchstart', userScrolls, { passive: true });
	// A press on the view itself rather than on an entry is one on its scrollbar.
	iconview.addEventListener('pointerdown', (e: PointerEvent) => {
		if (e.target === iconview) userScrolls();
	});
	iconview.addEventListener('keydown', (e: KeyboardEvent) => {
		if (e.target === iconview) userScrolls();
	});

	let reportedRow: string | null = null;
	let timer: ReturnType<typeof setTimeout> | null = null;

	// The dialog follows a selection too, so the row reported last may no longer be what
	// it shows: report the next row even when it is the same one.
	iconview.scrolledBySelection = () => {
		scrolledByUser = false;
		reportedRow = null;
		if (timer) clearTimeout(timer);
		timer = null;
	};
	const report = () => {
		timer = null;
		const row = lastEntryOfTopRow();
		if (row === null || row === reportedRow) return;

		reportedRow = row;
		iconview.builderCallback('iconview', 'toprowscrolled', row, builder);
	};

	iconview.addEventListener(
		'scroll',
		() => {
			if (!scrolledByUser) return;
			if (timer) clearTimeout(timer);
			timer = setTimeout(report, 100);
		},
		{ passive: true },
	);
}

// A view with at least this many entries builds only the rows that are near the visible part.
const ICONVIEW_VIRTUAL_MIN_ENTRIES = 1000;
// The entries a view builds first, before the size of its rows is known.
const ICONVIEW_VIRTUAL_INITIAL_ENTRIES = 256;

/// Whether the view builds only the rows near its visible part. That needs rows of one
/// height, so every entry has the same size, the entries show no text below the icon, and
/// there are no separators. A notebookbar view is small and is painted complete.
function _isVirtualIconView(data: IconViewJSON, builder: JSBuilder): boolean {
	const entries = data.entries;
	if (!entries || entries.length < ICONVIEW_VIRTUAL_MIN_ENTRIES) return false;
	if (builder.options.cssClass === 'notebookbar' || data.textWithIconEnabled)
		return false;

	const width = entries[0].width;
	const height = entries[0].height;
	return entries.every(
		(entry) =>
			!entry.separator && entry.width === width && entry.height === height,
	);
}

/// The entries of a large icon view. Only the rows in and near the visible part of the
/// view are in the document. An element above them and one below them take the height of
/// the rows that are not built, so the view scrolls over its full length. The view stays
/// a CSS grid, so its rows look the same as in a view that builds every entry.
class IconViewVirtualEntries {
	private readonly iconview: IconViewElement;
	private readonly data: IconViewJSON;
	private readonly builder: JSBuilder;
	// Keeps the row metrics of this view across rebuilds, such as after a change of font.
	private readonly cache: any;
	private readonly topSpacer: HTMLElement;
	private readonly bottomSpacer: HTMLElement;
	// The entries in the document, by position. They form whole rows, from the first
	// entry of rows.first to the last entry of rows.last.
	private readonly built = new Map<number, HTMLElement>();
	private rows: IconViewRowRange = { first: 0, last: -1 };
	private geometry: IconViewGridGeometry | null = null;
	// The position of each entry in the document.
	private readonly positions = new WeakMap<Element, number>();
	// Set once the view has measured its rows in the document.
	private placed = false;
	private windowUpdatePending = false;
	private remeasurePending = false;
	// The position of the selected entry, or -1 when no entry is selected.
	private selected = -1;
	// The position of the entry that has tabindex 0, so that Tab moves the focus to it.
	private tabStop = 0;
	// The position of an entry that had the focus when it left the document, or -1.
	private focusLostAt = -1;

	constructor(
		iconview: IconViewElement,
		data: IconViewJSON,
		builder: JSBuilder,
		cache: any,
	) {
		this.iconview = iconview;
		this.data = data;
		this.builder = builder;
		this.cache = cache;

		this.topSpacer = this.createSpacer();
		this.bottomSpacer = this.createSpacer();

		iconview.addEventListener('scroll', () => this.scheduleWindowUpdate(), {
			passive: true,
		});
		// The height of the view follows the height of the window, so a resize can
		// show more rows.
		new ResizeObserver(() => this.scheduleWindowUpdate(true)).observe(iconview);
		iconview.addEventListener('focusin', (e: FocusEvent) =>
			this.onEntryFocused(e.target as Element),
		);
	}

	/// The entry with the focus is the tab stop. In a view with one selected entry, the
	/// arrow keys select the entry that they move the focus to in the document. That entry
	/// becomes the selected one in the data too, so its row shows it when it is built again.
	private onEntryFocused(element: Element) {
		const position = this.positionOf(element);
		if (position < 0) return;

		const previous = this.built.get(this.tabStop);
		if (previous && previous !== element)
			previous.setAttribute('tabindex', '-1');
		this.tabStop = position;

		if (
			this.data.selectionmode === 'multiple' ||
			position === this.selected ||
			!element.classList.contains('selected')
		)
			return;
		this.markSelected(position);
		this.iconview.updateSelection(position);
	}

	private createSpacer(): HTMLElement {
		const spacer = window.L.DomUtil.create(
			'div',
			'ui-iconview-spacer',
			this.iconview,
		) as HTMLElement;
		spacer.setAttribute('aria-hidden', 'true');
		spacer.style.gridColumn = '1 / -1';
		spacer.style.display = 'none';
		return spacer;
	}

	/// Builds the first entries. When the view was measured before, the element below them
	/// already takes the height of the other rows, so the view can keep its scroll position.
	build() {
		this.selected = this.data.entries.findIndex(
			(entry) => entry.selected === true,
		);
		this.tabStop = Math.max(this.selected, 0);

		const metrics: IconViewGridMetrics | undefined = this.cache.gridMetrics;
		if (metrics) {
			this.geometry = new IconViewGridGeometry(
				this.data.entries.length,
				metrics,
			);
			const rowCount = Math.ceil(
				ICONVIEW_VIRTUAL_INITIAL_ENTRIES / metrics.columns,
			);
			this.showRows(
				{
					first: 0,
					last: Math.min(rowCount, this.geometry.rowCount) - 1,
				},
				0,
			);
		} else {
			const count = Math.min(
				ICONVIEW_VIRTUAL_INITIAL_ENTRIES,
				this.data.entries.length,
			);
			// The number of columns is not known yet, so these entries are no rows. The
			// first measurement replaces them with whole rows.
			this.buildEntries(0, count - 1, this.bottomSpacer);
		}
	}

	/// Measures the rows once the view is in the document, then shows the selected entry,
	/// or keeps the scroll position when nothing is selected.
	place() {
		if (!this.measure()) return;
		this.placed = true;

		const geometry = this.geometry as IconViewGridGeometry;
		const viewHeight = this.iconview.clientHeight;
		const scrollTop =
			this.selected >= 0 ?
				geometry.rowTop(geometry.rowOf(this.selected))
			:	this.iconview.scrollTop;

		this.showRows(this.rowsAround(scrollTop, viewHeight), scrollTop);
		this.iconview.scrollTop = scrollTop;
	}

	/// Reads the size of the rows from the entries in the document. A change in the number
	/// of columns rebuilds the entries, because the rows in the document are no longer whole.
	/// Returns false when the view shows no entry to measure, for example while it is hidden.
	private measure(): boolean {
		const first = this.built.get(this.firstBuiltEntry());
		if (!first || !this.iconview.isConnected) return false;

		const style = window.getComputedStyle(this.iconview);
		const columns = columnCount(this.iconview);
		const rowGap = parseFloat(style.rowGap) || 0;
		const viewRect = this.iconview.getBoundingClientRect();
		const firstRect = first.getBoundingClientRect();
		const below = this.built.get(this.firstBuiltEntry() + columns);
		const rowStride =
			below ?
				below.getBoundingClientRect().top - firstRect.top
			:	firstRect.height + rowGap;
		if (!(rowStride > 0)) return false;
		const firstTop =
			firstRect.top -
			viewRect.top -
			this.iconview.clientTop +
			this.iconview.scrollTop;

		const metrics: IconViewGridMetrics = {
			columns,
			rowHeight: rowStride - rowGap,
			rowGap,
			// The element above the entries stands for this.rows.first rows.
			paddingTop: firstTop - this.rows.first * rowStride,
		};

		const rowsAreWhole =
			!!this.geometry && this.geometry.metrics.columns === columns;
		this.cache.gridMetrics = metrics;
		this.geometry = new IconViewGridGeometry(this.data.entries.length, metrics);
		if (!rowsAreWhole) {
			this.removeEntries(() => true);
			this.rows = { first: 0, last: -1 };
		}
		return true;
	}

	/// The position of the first entry in the document. Before the first measurement the
	/// entries start at position 0.
	private firstBuiltEntry(): number {
		return this.geometry ? this.geometry.firstEntryOf(this.rows.first) : 0;
	}

	private rowsAround(scrollTop: number, viewHeight: number): IconViewRowRange {
		const geometry = this.geometry as IconViewGridGeometry;
		// One screen of rows above and below, so a short scroll or a move with the
		// arrow keys finds its rows built already.
		const extraRows = geometry.visibleRowCount(viewHeight);
		return geometry.rowRange(scrollTop, viewHeight, extraRows);
	}

	/// Brings the rows in the document up to date with the scroll position in the next
	/// layouting task. With remeasure the size of the rows is read again first. A view that
	/// could not be placed yet, because it was hidden, is placed then.
	private scheduleWindowUpdate(remeasure: boolean = false) {
		this.remeasurePending = this.remeasurePending || remeasure;
		if (this.windowUpdatePending) return;
		this.windowUpdatePending = true;
		app.layoutingService.appendLayoutingTask(() => {
			this.windowUpdatePending = false;
			const measureFirst = this.remeasurePending;
			this.remeasurePending = false;

			if (!this.placed) {
				this.place();
				return;
			}
			if (measureFirst && !this.measure()) return;
			const scrollTop = this.iconview.scrollTop;
			this.showRows(
				this.rowsAround(scrollTop, this.iconview.clientHeight),
				scrollTop,
			);
		});
	}

	/// Puts the entries of the given rows in the document and removes the others. The view
	/// is about to show the content from scrollTop on.
	private showRows(rows: IconViewRowRange, scrollTop: number) {
		const geometry = this.geometry as IconViewGridGeometry;
		// The spacers follow the geometry, which a new measurement may have changed even
		// when the rows stay the same.
		if (
			rows.first !== this.rows.first ||
			rows.last !== this.rows.last ||
			!this.built.size
		) {
			this.showEntries(geometry, rows);
			this.updateTabStop(scrollTop);
		}

		this.setSpacer(this.topSpacer, rows.first);
		this.setSpacer(this.bottomSpacer, geometry.rowCount - 1 - rows.last);
	}

	private showEntries(geometry: IconViewGridGeometry, rows: IconViewRowRange) {
		const firstEntry = geometry.firstEntryOf(rows.first);
		const lastEntry = geometry.lastEntryOf(rows.last);
		this.removeEntries(
			(position) => position < firstEntry || position > lastEntry,
		);

		if (this.built.size) {
			// The entries that stay are one block, so the new ones go before or after it.
			const keptFirst = Math.max(
				firstEntry,
				geometry.firstEntryOf(this.rows.first),
			);
			const keptLast = Math.min(
				lastEntry,
				geometry.lastEntryOf(this.rows.last),
			);
			this.buildEntries(
				firstEntry,
				keptFirst - 1,
				this.built.get(keptFirst) as HTMLElement,
			);
			this.buildEntries(keptLast + 1, lastEntry, this.bottomSpacer);
		} else {
			this.buildEntries(firstEntry, lastEntry, this.bottomSpacer);
		}

		this.rows = rows;
	}

	/// Builds the entries from first to last, both included, and puts them before the
	/// element before.
	private buildEntries(first: number, last: number, before: HTMLElement) {
		if (last < first) return;

		const fragment = document.createDocumentFragment();
		for (let position = first; position <= last; position++) {
			const entry = _iconViewEntry(
				this.iconview,
				this.data,
				this.data.entries[position],
				this.builder,
				fragment,
			) as HTMLElement;
			if (this.geometry)
				entry.setAttribute(
					'index',
					this.geometry.rowOf(position) +
						':' +
						this.geometry.columnOf(position),
				);
			entry.setAttribute('tabindex', position === this.tabStop ? '0' : '-1');
			this.positions.set(entry, position);
			this.built.set(position, entry);
		}
		before.before(fragment);
	}

	private removeEntries(isRemoved: (position: number) => boolean) {
		for (const [position, entry] of this.built) {
			if (!isRemoved(position)) continue;
			if (entry.contains(document.activeElement)) this.focusLostAt = position;
			entry.remove();
			this.built.delete(position);
		}
	}

	private setSpacer(spacer: HTMLElement, rows: number) {
		const geometry = this.geometry as IconViewGridGeometry;
		if (rows > 0) {
			spacer.style.height = geometry.spacerHeight(rows) + 'px';
			spacer.style.display = '';
		} else {
			spacer.style.display = 'none';
		}
	}

	/// The position of the built entry that is the element, or -1.
	private positionOf(element: Element | null): number {
		const position = element ? this.positions.get(element) : undefined;
		return position !== undefined && this.built.get(position) === element ?
				position
			:	-1;
	}

	/// Gives tabindex 0 to the built entry that the focus goes to when the user tabs into the
	/// view. That is the entry with the focus, or else the selected entry, or else the entry
	/// that had tabindex 0 before, or else the first entry of the row at the top of the view.
	/// When the entry that had the focus left the document, the new tab stop takes the focus,
	/// so the keys keep working in the view. The view is about to show the content from
	/// scrollTop on.
	private updateTabStop(scrollTop: number) {
		const focusLostAt = this.focusLostAt;
		this.focusLostAt = -1;

		let stop = this.positionOf(document.activeElement);
		if (stop < 0) {
			if (this.built.has(focusLostAt)) stop = focusLostAt;
			else if (this.built.has(this.selected)) stop = this.selected;
			else if (this.built.has(this.tabStop)) stop = this.tabStop;
			else stop = this.firstEntryOfTopRow(scrollTop);
		}

		const previous = this.built.get(this.tabStop);
		if (previous && stop !== this.tabStop)
			previous.setAttribute('tabindex', '-1');
		this.tabStop = stop;
		const entry = this.built.get(stop);
		if (!entry) return;
		entry.setAttribute('tabindex', '0');
		if (focusLostAt >= 0) entry.focus({ preventScroll: true });
	}

	/// The first entry of the row at the top of the view when it shows the content from
	/// scrollTop on. Before the rows are measured that is the first entry.
	private firstEntryOfTopRow(scrollTop: number): number {
		const geometry = this.geometry;
		if (!geometry) return 0;
		return geometry.firstEntryOf(
			geometry.rowOf(geometry.lastEntryOfTopRow(scrollTop)),
		);
	}

	entryAt(position: number): HTMLElement | null {
		return this.built.get(position) || null;
	}

	/// Marks the entry at the position as selected and scrolls the view so it shows.
	/// The entry may not be built yet: it is built selected once its row comes near.
	select(position: number) {
		const valid = position >= 0 && position < this.data.entries.length;
		if (!valid && position !== -1)
			app.console.warn(
				'not found entry: "' + position + '" in: "' + this.iconview.id + '"',
			);
		this.markSelected(valid ? position : -1);
		if (!valid) return;

		// Before the view is placed, placing it shows the selected entry.
		if (!this.placed) return;

		this.updateTabStop(this.iconview.scrollTop);

		if (this.iconview.scrolledBySelection) this.iconview.scrolledBySelection();

		const geometry = this.geometry as IconViewGridGeometry;
		const scrollTop = this.iconview.scrollTop;
		const target = geometry.scrollTopToShow(
			geometry.rowOf(position),
			scrollTop,
			this.iconview.clientHeight,
		);
		if (target === scrollTop) return;

		this.iconview.scrollTo({
			top: target,
			behavior:
				this.builder.options.useScrollAnimation !== false ? 'smooth' : 'auto',
		});
	}

	/// Shows the entry at the position as the selected one, and no other entry. A position
	/// of -1 selects no entry.
	private markSelected(position: number) {
		const ariaStateAttr =
			this.data.selectionmode === 'multiple' ? 'aria-selected' : 'aria-checked';
		for (const entry of this.built.values()) {
			if (!entry.classList.contains('selected')) continue;
			entry.classList.remove('selected');
			entry.setAttribute(ariaStateAttr, 'false');
		}

		this.selected = position;
		const entry = this.built.get(position);
		if (entry) {
			entry.classList.add('selected');
			entry.setAttribute(ariaStateAttr, 'true');
		}
	}

	/// The row of the last entry in the top row of the view.
	lastEntryOfTopRow(): string | null {
		if (!this.geometry) return null;
		const position = this.geometry.lastEntryOfTopRow(this.iconview.scrollTop);
		return position >= 0 ? String(this.data.entries[position].row) : null;
	}
}

JSDialog.iconView = function (
	parentContainer: Element,
	data: IconViewJSON,
	builder: JSBuilder,
) {
	// The renders cache is keyed by visual position, so it is only valid
	// while the entry at each position stays the same. If the entries
	// have shifted since the last render (e.g. the Theme dialog reopens
	// with a different document theme at position 0), every cached image
	// would be paired with the wrong label. A view can also be refilled
	// with the same texts and new images. Drop stale images when the
	// entry texts, tooltips or image checksums change, or when the engine
	// filled a view that draws its images on request again.
	const signature =
		data.entries ?
			(data.imagegeneration ?? '') +
			'\n' +
			data.entries
				.map(
					(e: IconViewEntry) =>
						(e.text || '') +
						'\t' +
						(e.tooltip || '') +
						'\t' +
						(e.imagechecksum || ''),
				)
				.join('|')
		:	'';
	const cache = builder.rendersCache[data.id];
	// The cache of a view is created on its first build, so one that exists means
	// the view was shown before.
	const shownBefore = !!cache;
	if (!cache) {
		// The first build records the signature of its entries, so a later
		// build with the same entries finds the images of this one.
		builder.rendersCache[data.id] = {
			persistent: false,
			images: [],
			dpiScale: window.devicePixelRatio,
			signature,
		};
	} else {
		// The entry images are bitmaps converted by core at a fixed pixel
		// density that is sent with the render request. When the display
		// density changes (browser zoom, or moving the window to a monitor
		// with a different scale) the cached bitmap no longer matches and the
		// browser upscales it, which looks blurry. Drop the images so the
		// entries are re-requested and re-rendered at the new density.
		// Persistent caches keep their images for the lifetime of the dialog
		// and are never re-requested, so leave them untouched here.
		const dpiChanged =
			!cache.persistent && cache.dpiScale !== window.devicePixelRatio;
		if (cache.signature !== signature || dpiChanged) {
			cache.images = [];
			cache.signature = signature;
			cache.dpiScale = window.devicePixelRatio;
		}
	}

	const iconview = window.L.DomUtil.create(
		'div',
		builder.options.cssClass + ' ui-iconview',
		parentContainer,
	);

	iconview.id = data.id;
	const isMultiSelect = data.selectionmode === 'multiple';

	const virtualEntries =
		_isVirtualIconView(data, builder) ?
			new IconViewVirtualEntries(
				iconview,
				data,
				builder,
				builder.rendersCache[data.id],
			)
		:	null;

	if (isMultiSelect) {
		iconview.setAttribute('role', 'listbox');
		iconview.setAttribute('aria-multiselectable', 'true');
	} else {
		iconview.setAttribute('role', 'radiogroup');
	}

	if (data.labelledBy) {
		const ids =
			Array.isArray(data.labelledBy) ?
				data.labelledBy.join(' ')
			:	data.labelledBy;
		iconview.setAttribute('aria-labelledby', ids);
	} else if (data.aria?.label) {
		JSDialog.AddAriaLabel(iconview, data, builder);
	} else {
		// Built detached, so the group is only there to be found once the
		// layout has run.
		app.layoutingService.appendLayoutingTask(() => {
			if (iconview.hasAttribute('aria-labelledby')) return;

			const group = iconview.closest('.ui-overflow-group');
			const caption =
				group ?
					(group.querySelector('.ui-overflow-group-label') as HTMLElement)
				:	null;

			if (caption && caption.id && caption.innerText)
				iconview.setAttribute('aria-labelledby', caption.id);
		});
	}

	const disabled = data.enabled === false;
	if (disabled) window.L.DomUtil.addClass(iconview, 'disabled');

	// Do not animate on creation - eg. when opening sidebar with icon view it might move the app
	const firstSelected = $(iconview).children('.selected').get(0);
	if (firstSelected) {
		const offsetTop = firstSelected.offsetTop;
		iconview.scrollTop = offsetTop;
	}

	iconview.updateSelectionImpl = (
		position: number,
		iconViewData: IconViewJSON,
	) => {
		if (!iconViewData.entries) return;

		for (const entry of iconViewData.entries) {
			entry.selected = false;
		}

		if (position >= 0 && iconViewData.entries.length > position) {
			const entry = iconViewData.entries[position];
			if (entry) entry.selected = true;
		}
	};

	iconview.updateSelection = (position: number) => {
		iconview.updateSelectionImpl(position, data);
	};

	const ariaStateAttr = isMultiSelect ? 'aria-selected' : 'aria-checked';

	// position can be -1
	iconview.onSelect = (position: number) => {
		if (virtualEntries) {
			iconview.updateSelection(position);
			virtualEntries.select(position);
			return;
		}

		$(iconview)
			.children('.selected')
			.each(function () {
				$(this).removeClass('selected');
				this.setAttribute(ariaStateAttr, 'false');
			});

		const entry =
			position >= 0 && iconview.children.length > position ?
				iconview.children[position]
			:	null;

		iconview.updateSelection(position);

		if (entry) {
			if (iconview.scrolledBySelection) iconview.scrolledBySelection();

			window.L.DomUtil.addClass(entry, 'selected');
			entry.setAttribute(ariaStateAttr, 'true');

			if (builder.options.useScrollAnimation !== false) {
				const blockOption = JSDialog.ScrollIntoViewBlockOption('nearest');
				entry.scrollIntoView({
					behavior: 'smooth',
					block: blockOption,
					inline: 'nearest',
				});
			} else {
				const offsetTop = entry.offsetTop;
				iconview.scrollTop = offsetTop;
			}
		} else if (position != -1)
			app.console.warn(
				'not found entry: "' + position + '" in: "' + iconview.id + '"',
			);
	};

	iconview.requestRendersImpl = (
		id: string,
		entry: IconViewEntry,
		placeholder: Element,
		entryContainer: Element,
	) => {
		// The engine drew this entry for an earlier build of the view and the image
		// is still in the cache, so it is the answer to this request. It goes in the
		// way a fresh render does, with the same size and tooltip.
		const cache = builder.rendersCache[id];
		if (cache && cache.images[entry.row]) {
			_showRenderedEntry(
				entryContainer as HTMLElement,
				data,
				entry,
				cache.images[entry.row],
				builder,
				false,
			);
			return;
		}

		JSDialog.OnDemandRenderer(
			builder,
			id,
			'iconview',
			entry.row,
			placeholder,
			entryContainer,
			entry.text ? entry.text : entry.tooltip,
			!entry.command,
		);
	};

	iconview.requestRenders = (
		entry: IconViewEntry,
		placeholder: Element,
		entryContainer: Element,
	) => {
		iconview.requestRendersImpl(data.id, entry, placeholder, entryContainer);
	};

	iconview.updateRendersImpl = (
		pos: number,
		id: string,
		where: HTMLElement,
	) => {
		if (virtualEntries) {
			// An entry that is not in the document gets the image from the cache once
			// its row is built. The position arrives as text in the message.
			const position = Number(pos);
			const built = virtualEntries.entryAt(position);
			if (built)
				_showRenderedEntry(
					built,
					data,
					data.entries[position],
					builder.rendersCache[id].images[position],
					builder,
					true,
				);
			return;
		}

		const dropdown = where.querySelectorAll(
			'.ui-iconview-entry, .ui-iconview-separator',
		);
		if (dropdown[pos]) {
			_showRenderedEntry(
				dropdown[pos] as HTMLElement,
				data,
				data.entries[pos],
				builder.rendersCache[id].images[pos],
				builder,
				true,
			);
		} else {
			app.console.debug('IconView: not found entry: ' + pos);
		}
	};

	iconview.builderCallback = (
		objectType: string,
		eventType: string,
		entryData: any,
		builder: JSBuilder,
	) => {
		builder.callback(objectType, eventType, data, entryData, builder);
	};

	iconview.updateRenders = (pos: number) => {
		iconview.updateRendersImpl(pos, data.id, iconview);
	};

	// In a notebookbar (toolbar), arrow keys are handled by the toolbar's
	// own navigation — radio group entries are navigated like any other
	// toolbar item, without changing selection (WAI-ARIA APG radio-in-toolbar).
	const inNotebookbar = builder.options.cssClass === 'notebookbar';
	if (!inNotebookbar) {
		if (isMultiSelect) JSDialog.KeyboardListNavigation(iconview);
		else JSDialog.KeyboardRadioGroupNavigation(iconview);
	}

	if (data.notifytoprowscrolled)
		_setupTopRowScrolledReport(iconview, builder, () => {
			if (virtualEntries) return virtualEntries.lastEntryOfTopRow();
			const entry = _lastEntryOfTopRow(iconview);
			return entry ? entry.id.substring(data.id.length + 1) : null;
		});

	iconview.addEventListener('focusin', function (e: FocusEvent) {
		const target = e.target as HTMLElement;

		/*
		 * when the iconview is shown in a dropdown and is the first
		 * child of the dropdown, it gets selected by default which
		 * is not desirable as that shows a blue frame around the
		 * iconview.
		 */
		if (target === iconview) {
			target.setAttribute('tabindex', '-1');
			return;
		}
	});

	const createEntries = () => {
		const hasSelection = !!data.entries?.some(
			(entry) => entry.selected === true,
		);
		if (!hasSelection && !data.allowNoSelection) {
			const firstValid = data.entries?.find((entry) => !entry.separator);
			if (firstValid) firstValid.selected = true;
		}

		if (virtualEntries) {
			virtualEntries.build();
			return;
		}

		for (const i in data.entries) {
			_iconViewEntry(iconview, data, data.entries[i], builder);
		}

		// With no entry selected, the first entry takes the keyboard focus when the user tabs
		// into the view.
		if (!hasSelection && data.allowNoSelection) {
			const firstEntry = iconview.querySelector('.ui-iconview-entry');
			if (firstEntry) firstEntry.setAttribute('tabindex', '0');
		}
	};

	// The indexes and the scroll position come from the layout, so they are settled
	// once the view is in the document.
	const placeEntries = () => {
		if (virtualEntries) {
			virtualEntries.place();
			return;
		}

		JSDialog.UpdateIconViewIndexes(iconview);

		// Do not animate on creation - eg. when opening sidebar with icon view it might move the app
		const firstSelected = $(iconview).children('.selected').get(0);
		if (firstSelected) {
			const offsetTop = firstSelected.offsetTop;
			iconview.scrollTop = offsetTop;
		}
	};

	// A view that was shown before is built complete, so a rebuilt notebookbar paints
	// it in the same frame as everything else. A view shown for the first time gets
	// its entries in a layouting task.
	if (shownBefore) {
		createEntries();
		app.layoutingService.appendLayoutingTask(placeEntries);
	} else {
		app.layoutingService.appendLayoutingTask(() => {
			createEntries();
			placeEntries();
		});
	}

	return false;
};
