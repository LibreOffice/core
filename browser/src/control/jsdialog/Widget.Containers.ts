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
 * JSDialog.Containers - various container widgets
 */

declare var JSDialog: any;

function _getGridChild(
	children: Array<WidgetJSON>,
	row: number,
	col: number,
): WidgetJSON {
	for (var index in children) {
		if (
			parseInt(children[index].top) == row &&
			parseInt(children[index].left) == col
		)
			return children[index];
	}
	return null;
}

function _setupTablistKeyboardNavigation(tablist: Element) {
	if (tablist.hasAttribute('data-tablist-nav')) return;
	tablist.setAttribute('data-tablist-nav', 'true');

	tablist.addEventListener('keydown', function (e: KeyboardEvent) {
		const tabs = Array.from(
			tablist.querySelectorAll<HTMLButtonElement>(
				'[role="tab"]:not([disabled]):not(.hidden)',
			),
		);
		if (tabs.length === 0) return;

		const currentIndex = tabs.indexOf(
			document.activeElement as HTMLButtonElement,
		);
		if (currentIndex === -1) return;

		let nextIndex = -1;
		if (e.key === 'ArrowLeft') {
			nextIndex = (currentIndex - 1 + tabs.length) % tabs.length;
		} else if (e.key === 'ArrowRight') {
			nextIndex = (currentIndex + 1) % tabs.length;
		} else if (e.key === 'Home') {
			nextIndex = 0;
		} else if (e.key === 'End') {
			nextIndex = tabs.length - 1;
		} else {
			return;
		}

		e.preventDefault();
		e.stopPropagation();
		tabs[nextIndex].focus();
		tabs[nextIndex].click();
	});
}

JSDialog.container = function (
	parentContainer: Element,
	data: ContainerWidgetJSON | GridWidgetJSON,
	builder: JSBuilder,
) {
	if ((data as GridWidgetJSON).cols && (data as GridWidgetJSON).rows)
		return JSDialog.grid(parentContainer, data, builder);

	let id = data.id;
	if ((!id || id === '') && builder)
		id = JSDialog.MakeIdUnique('unnamed-container');

	if (parentContainer && !parentContainer.id) parentContainer.id = id;

	// ARIA support for non-grid containers
	if (parentContainer) {
		const role = data.allyRole || data.aria?.role;
		if (role) parentContainer.setAttribute('role', role);
		if (data.aria?.label)
			parentContainer.setAttribute('aria-label', data.aria.label);
		if (data.ariaLive) parentContainer.setAttribute('aria-live', data.ariaLive);
		if (role === 'tablist') _setupTablistKeyboardNavigation(parentContainer);
	}

	return true;
};

JSDialog.grid = function (
	parentContainer: Element,
	data: GridWidgetJSON,
	builder: JSBuilder,
) {
	const rows = builder._getGridRows(data.children);
	const cols = builder._getGridColumns(data.children);

	const processedChildren = [];
	const isSingleChild = data.children && data.children.length === 1;

	const table = window.L.DomUtil.create(
		'div',
		builder.options.cssClass +
			' ui-grid' +
			(isSingleChild ? ' single-child-grid' : ''),
		parentContainer,
	);
	table.id = data.id;

	if (data.allyRole) {
		table.role = data.allyRole;

		if (data.allyRole === 'listbox' && data.initialSelectedId)
			table.setAttribute('aria-activedescendant', data.initialSelectedId);
	}

	if (data.aria?.label) table.setAttribute('aria-label', data.aria.label);
	if (data.aria?.describedBy)
		table.setAttribute('aria-describedby', data.aria.describedBy);

	if (data.tabIndex !== undefined)
		table.setAttribute('tabindex', data.tabIndex);

	const expandCols = new Set<number>();
	const expandRows = new Set<number>();
	let hasSizeGroup = false;
	let hasVexpandChild = false;
	for (const child of data.children || []) {
		// A widget that is not shown takes up no space, so a column or row that
		// holds only hidden widgets stays at its content width or height instead
		// of claiming a share of the leftover space.
		const isShown = !(
			child.visible === false || (child.visible as unknown) === 'false'
		);
		if (isShown && child.hexpand && child.left !== undefined)
			expandCols.add(parseInt(child.left));
		if (child.sizeGroupId) hasSizeGroup = true;
		if (child.vexpand) {
			hasVexpandChild = true;
			if (isShown && child.top !== undefined)
				expandRows.add(parseInt(child.top));
		}
	}

	let colTemplate = '';
	for (let c = 0; c < cols; c++)
		colTemplate += (c > 0 ? ' ' : '') + (expandCols.has(c) ? '1fr' : 'auto');

	// The rows for a grid taller than its content: the spare height goes to the
	// row core marked. A grid only as tall as its content keeps the all-auto rows
	// above, where an fr row would grow to the tallest its widget could ever be.
	let filledRowTemplate = '';
	for (let r = 0; r < rows; r++)
		filledRowTemplate +=
			(r > 0 ? ' ' : '') + (expandRows.has(r) ? '1fr' : 'auto');

	const gridRowColStyle =
		'grid-template-rows: repeat(' +
		rows +
		', auto); grid-template-columns: ' +
		colTemplate +
		';' +
		// With no hexpand column to claim it, leftover width in the grid would
		// otherwise be divided up between the "auto" columns, so two grids with
		// the same column content can end up with differently sized columns
		// depending on how much leftover space each has to share out. A size
		// group's min-width equalization relies on matching column widths across
		// grids, so pin columns to their content width for a grid that has one.
		(expandCols.size === 0 && hasSizeGroup ? ' justify-content: start;' : '') +
		(hasVexpandChild ?
			' --jsdialog-filled-rows: ' + filledRowTemplate + ';'
		:	'') +
		(data.columnSpacing > 0 ? ' column-gap:' + data.columnSpacing + 'px;' : '');

	table.style = gridRowColStyle;

	for (let row = 0; row < rows; row++) {
		let prevChild = null;

		for (let col = 0; col < cols; col++) {
			const child = _getGridChild(data.children, row, col);
			const isMergedCell =
				prevChild &&
				prevChild.width &&
				parseInt(prevChild.left) + parseInt(prevChild.width) > col;

			if (child) {
				if (!child.id || child.id === '')
					// required for postprocess...
					child.id = table.id + '-cell-' + row + '-' + col;

				const sandbox = window.L.DomUtil.create('div');
				builder.build(sandbox, [child], false);

				const control = sandbox.firstChild;
				if (control) {
					window.L.DomUtil.addClass(control, 'ui-grid-cell');
					table.appendChild(control);
				}

				processedChildren.push(child);
				prevChild = child;
			} else if (!isMergedCell) {
				// empty placeholder to keep correct layout in some cases.
				window.L.DomUtil.create('div', 'ui-grid-cell', table);
			}
		}
	}

	for (let i = 0; i < (data.children || []).length; i++) {
		const child = data.children[i];
		if (processedChildren.indexOf(child) === -1) {
			const sandbox = window.L.DomUtil.create('div');
			builder.build(sandbox, [child], false);

			// For listbox role, process all children from sandbox
			// all children will be of role="option"
			if (data.allyRole === 'listbox') {
				const controls = Array.from(sandbox.children);
				for (let j = 0; j < controls.length; j++) {
					const control = controls[j];
					if (control) {
						window.L.DomUtil.addClass(control, 'ui-grid-cell');
						table.appendChild(control);
					}
				}
			} else {
				const control = sandbox.firstChild;
				if (control) {
					window.L.DomUtil.addClass(control, 'ui-grid-cell');
					table.appendChild(control);
				}
			}

			processedChildren.push(child);
		}
	}

	return false;
};

JSDialog.toolbox = function (
	parentContainer: Element,
	data: ToolboxWidgetJSON,
	builder: JSBuilder,
) {
	const levelClass =
		builder._currentDepth !== undefined ?
			' level-' + builder._currentDepth
		:	'';
	const toolbox = window.L.DomUtil.create(
		'div',
		builder.options.cssClass + ' horizontal toolbox' + levelClass,
		parentContainer,
	);
	toolbox.id = data.id;

	if (data.enabled === false) {
		toolbox.disabled = true;
		for (const index in data.children) {
			data.children[index].enabled = false;
		}
	}

	if (data.aria?.role) {
		toolbox.setAttribute('role', data.aria.role);
	}

	const enabledCallback = function (enable: boolean) {
		for (const j in data.children) {
			const childId = data.children[j].id;
			const toolboxChild = toolbox.querySelector('#' + childId);
			if (!toolboxChild) continue;
			if (enable) {
				toolboxChild.removeAttribute('disabled');
				toolboxChild.disabled = false;
				toolboxChild.classList.remove('disabled');
			} else {
				toolboxChild.disabled = true;
				toolboxChild.classList.add('disabled');
			}
		}
	};
	JSDialog.OnStateChange(toolbox, enabledCallback);

	// builder modifiers
	const noLabels = builder.options.noLabelsForUnoButtons;
	builder.options.noLabelsForUnoButtons = true;

	const inlineLabels = builder.options.useInLineLabelsForUnoButtons;
	if (data.hasVerticalParent === true && data.children.length === 1)
		builder.options.useInLineLabelsForUnoButtons = true;

	if (data.children.length === 1) {
		if (!data.children[0].labelledBy && data.labelledBy)
			data.children[0].labelledBy = data.labelledBy;
		else if (!data.children[0].aria && data.aria)
			data.children[0].aria = data.aria;
	} else {
		JSDialog.SetupA11yLabelForNonLabelableElement(toolbox, data, builder);
	}

	builder.build(toolbox, data.children, false);

	// reset modifiers
	builder.options.useInLineLabelsForUnoButtons = inlineLabels;
	builder.options.noLabelsForUnoButtons = noLabels;

	return false;
};

JSDialog.spacer = function (
	parentContainer: Element,
	data: WidgetJSON,
	builder: JSBuilder,
) {
	const spacer = window.L.DomUtil.create(
		'div',
		builder.options.cssClass + ' ui-spacer',
		parentContainer,
	);
	spacer.id = data.id;

	return false;
};
