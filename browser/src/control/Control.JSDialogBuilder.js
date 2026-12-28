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
 * window.L.Control.JSDialogBuilder used for building the native HTML components
 * from the JSON description provided by the server.
 */

/* global app $ _ JSDialog ColorPicker DocUtil */

window.L.Control.JSDialogBuilder = window.L.Control.extend({

	options: {
		// window id
		windowId: null,
		// reference to map
		map: null,
		// reference to the parent container
		mobileWizard: null,
		// css class name added to the html nodes
		cssClass: 'mobile-wizard',
		// custom tabs placement handled by the parent container
		useSetTabs: false,

		// create only icon without label
		noLabelsForUnoButtons: false,

		// create labels next to the icon
		useInLineLabelsForUnoButtons: false
	},

	windowId: null,

	/* Handler is a function which takes three parameters:
	 * parentContainer - place where insert the content
	 * data - data of a control under process
	 * builder - current builder reference
	 *
	 * returns boolean: true if children should be processed
	 * and false otherwise
	 */
	_controlHandlers: null,
	_toolitemHandlers: null,
	_menuItemHandlers: null,
	_menus: null,
	_colorPickers: null,

	// Responses are included in a parent container. While buttons are created, responses need to be checked.
	// So we save the button ids and responses to check them later.
	_responses: {}, // Button id = response

	_currentDepth: 0,
	_expanderDepth: 0,

	rendersCache: {
		fontnamecombobox: { persistent: true, images: [] },
		layoutpanel_icons: { persistent: true, images: [] },
		transitions_icons: { persistent: true, images: [] },
		iconview_theme_colors: { persistent: true, images: [] },
		ctlFavoriteswin: { persistent: true, images: [] },
	}, // eg. custom renders for combobox entries

	setWindowId: function (id) {
		this.windowId = id;
	},

	_setup: function(options) {
		this._clearColorPickers();
		this.wizard = options.mobileWizard;
		this.map = options.map;
		this.windowId = options.windowId;
		this.dialogId = null;
		this.callback = options.callback ? options.callback : this._defaultCallbackHandler;

		this._colorPickers = [];

		// list of types which can have multiple children but are not considered as containers
		this._nonContainerType = ['buttonbox', 'treelistbox', 'iconview', 'iconviewlist', 'combobox', 'listbox',
			'scrollwindow', 'grid', 'tabcontrol', 'multilineedit', 'formulabaredit', 'frame', 'expander'];

		this._controlHandlers = {};
		this._controlHandlers['overflowgroup'] = JSDialog.OverflowGroup;
		this._controlHandlers['overflowmanager'] = JSDialog.OverflowManager;
		this._controlHandlers['radiobutton'] = JSDialog.RadioButton;
		this._controlHandlers['progressbar'] = JSDialog.progressbar;
		this._controlHandlers['slider'] = JSDialog.slider;
		this._controlHandlers['pagemarginentry'] = JSDialog.PageMarginEntry;
		this._controlHandlers['newslidelayoutentry'] = JSDialog.slideLayoutEntry;
		this._controlHandlers['pagesizeentry'] = JSDialog.pageSizeEntry;
		this._controlHandlers['linewidthcustom'] = JSDialog.LineWidthCustom;
		this._controlHandlers['checkbox'] = JSDialog.Checkbox;
		this._controlHandlers['basespinfield'] = JSDialog.baseSpinField;
		this._controlHandlers['spinfield'] = JSDialog.spinfieldControl;
		this._controlHandlers['metricfield'] = JSDialog.metricfieldControl;
		this._controlHandlers['time'] = JSDialog.timeField;
		this._controlHandlers['formattedfield'] = JSDialog.formattedfieldControl;
		this._controlHandlers['edit'] = JSDialog.edit;
		this._controlHandlers['searchedit'] = JSDialog.searchEdit;
		this._controlHandlers['formulabaredit'] = JSDialog.formulabarEdit;
		this._controlHandlers['multilineedit'] = JSDialog.multilineEdit;
		this._controlHandlers['pushbutton'] = JSDialog.pushButton;
		this._controlHandlers['okbutton'] = JSDialog.pushButton;
		this._controlHandlers['helpbutton'] = JSDialog.pushButton;
		this._controlHandlers['cancelbutton'] = JSDialog.pushButton;
		this._controlHandlers['combobox'] = JSDialog.combobox;
		this._controlHandlers['comboboxentry'] = JSDialog.comboboxEntry;
		this._controlHandlers['listbox'] = JSDialog.listbox;
		this._controlHandlers['valueset'] = this._valuesetControl;
		this._controlHandlers['fixedtext'] = JSDialog.fixedtextControl;
		this._controlHandlers['linkbutton'] = this._linkButtonControl;
		this._controlHandlers['htmlcontrol'] = this._htmlControl;
		this._controlHandlers['expander'] = this._expanderHandler;
		this._controlHandlers['grid'] = JSDialog.grid;
		this._controlHandlers['alignment'] = this._alignmentHandler;
		this._controlHandlers['buttonbox'] = JSDialog.buttonBox;
		this._controlHandlers['frame'] = JSDialog.frame;
		this._controlHandlers['deck'] = JSDialog.deck;
		this._controlHandlers['panel'] = JSDialog.panel;
		this._controlHandlers['calcfuncpanel'] = this._calcFuncListPanelHandler;
		this._controlHandlers['tabcontrol'] = JSDialog.tabControl;
		this._controlHandlers['tabpage'] = this._tabPageHandler;
		this._controlHandlers['singlepanel'] = this._singlePanelHandler;
		this._controlHandlers['container'] = JSDialog.container;
		this._controlHandlers['dialog'] = JSDialog.container;
		this._controlHandlers['messagebox'] = JSDialog.container;
		this._controlHandlers['window'] = JSDialog.container;
		this._controlHandlers['borderwindow'] = this._borderwindowHandler;
		this._controlHandlers['control'] = JSDialog.container;
		this._controlHandlers['scrollbar'] = this._ignoreHandler;
		this._controlHandlers['toolbox'] = JSDialog.toolbox;
		this._controlHandlers['spacer'] = JSDialog.spacer;
		this._controlHandlers['toolitem'] = this._toolitemHandler;
		this._controlHandlers['colorsample'] = this._colorSampleControl;
		this._controlHandlers['divcontainer'] = this._divContainerHandler;
		this._controlHandlers['colorlistbox'] = JSDialog.colorPickerButton;
		this._controlHandlers['treelistbox'] = JSDialog.treeView;
		this._controlHandlers['iconview'] = JSDialog.iconView;
		this._controlHandlers['iconviewlist'] = JSDialog.notebookbarIconViewList;
		this._controlHandlers['drawingarea'] = JSDialog.drawingArea;
		this._controlHandlers['customwidget'] = JSDialog.customWidget;
		this._controlHandlers['rootcomment'] = JSDialog.rootCommentControl;
		this._controlHandlers['comment'] = JSDialog.commentControl;
		this._controlHandlers['emptyCommentWizard'] = JSDialog.rootCommentControl;
		this._controlHandlers['separator'] = this._separatorControl;
		this._controlHandlers['menubutton'] = JSDialog.menubuttonControl;
		this._controlHandlers['spinner'] = this._spinnerControl;
		this._controlHandlers['spinnerimg'] = this._spinnerImgControl;
		this._controlHandlers['image'] = this._imageHandler;
		this._controlHandlers['scrollwindow'] = JSDialog.scrolledWindow;
		this._controlHandlers['customtoolitem'] = JSDialog.dispatchToolitem;
		this._controlHandlers['bigcustomtoolitem'] = JSDialog.bigDispatchToolitem;
		this._controlHandlers['calendar'] = JSDialog.calendar;
		this._controlHandlers['htmlcontent'] = JSDialog.htmlContent;
		this._controlHandlers['colorpicker'] = JSDialog.colorPicker;
		this._controlHandlers['emojipicker'] = JSDialog.emojiPicker;
		this._controlHandlers['chip'] = JSDialog.chip;
		this._controlHandlers['progressdots'] = JSDialog.progressDots;
		this._controlHandlers['cardview'] = JSDialog.cardView;
		this._controlHandlers['dropdown'] = JSDialog.Dropdown;
		this._controlHandlers['menu'] = JSDialog.treeView;

		this._controlHandlers['mainmenu'] = JSDialog.container;
		this._controlHandlers['submenu'] = this._subMenuHandler;
		this._controlHandlers['menuitem'] = this._menuItemHandler;

		this._menuItemHandlers = {};
		this._menuItemHandlers['inserttable'] = this._insertTableMenuItem;

		this._toolitemHandlers = {};
		this._toolitemHandlers['.uno:XLineColor'] = JSDialog.colorPickerButton;
		this._toolitemHandlers['.uno:FontColor'] = JSDialog.colorPickerButton;
		this._toolitemHandlers['.uno:CharBackColor'] = JSDialog.colorPickerButton;
		this._toolitemHandlers['.uno:BackgroundColor'] = JSDialog.colorPickerButton;
		this._toolitemHandlers['.uno:TableCellBackgroundColor'] = JSDialog.colorPickerButton;
		this._toolitemHandlers['.uno:FrameLineColor'] = JSDialog.colorPickerButton;
		this._toolitemHandlers['.uno:Color'] = JSDialog.colorPickerButton;
		this._toolitemHandlers['.uno:FillColor'] = JSDialog.colorPickerButton;
		this._toolitemHandlers['.uno:Extrusion3DColor'] = JSDialog.colorPickerButton;

		this._toolitemHandlers['.uno:InsertFormula'] = function () {};

		this._menus = JSDialog.MenuDefinitions;

		this._currentDepth = 0;
		this._expanderDepth = 0;
		this._tabControlDepth = 0;

		app.localeService.initializeNumberFormatting();
	},

	reportValidity: function() {
		var isValid = true;
		if (!this._container)
			return isValid;

		var inputs = this._container.querySelectorAll('.spinfield');
		for (var item = 0; item < inputs.length; item++) {
			if (!inputs[item].checkVisibility())
				continue;

			var value = JSDialog._parseSpinFieldValue(inputs[item].value);
			if (value !== '' && isNaN(parseFloat(value))) {
				isValid = false;
				inputs[item].focus();
				break;
			}
		}

		return isValid;
	},

	isContainerType: function(type) {
		return this._nonContainerType.indexOf(type) < 0;
	},

	setContainer: function(container) {
		this._container = container;
	},

	_clearColorPickers: function() {
		this._colorPickers = [];
		ColorPicker.ID = 0;
	},

	_preventDocumentLosingFocusOnClick: function(div) {
		$(div).on('mousedown',function (e) {
			e.preventDefault();
			e.stopPropagation();
		});
	},

	_toolitemHandler: function(parentContainer, data, builder) {
		if (data.command || data.postmessage) {
			var handler = builder._toolitemHandlers[data.command];
			if (handler)
				handler(parentContainer, data, builder);
			else if (data.text || data.command || data.postmessage) {
				builder._unoToolButton(parentContainer, data, builder);
			} else
				window.app.console.warn('Unsupported toolitem type: "' + data.command + '"');
		}

		builder.postProcess(parentContainer, data);

		return false;
	},

	_defaultCallbackHandlerSendMessage: function(objectType, eventType, object, data, builder) {
		if (!builder) {
			app.console.error('JSDialogBuilder: default callback without builder');
			return;
		}

		switch (typeof data) {
		case 'string':
			// escape backspaces, quotes, newlines, and so on; remove added quotes
			data = JSON.stringify(data).slice(1, -1);
			break;
		case 'object':
			data = encodeURIComponent(JSON.stringify(data));
			break;
		}
		const windowId = JSDialog.resolveWindowId(builder);

		if (typeof windowId !== 'number') {
			window.app.console.error('JSDialog: windowId "' + windowId + '" is not valid. Use a number.');
			return; // core will fail parsing the command, it is a mistake most probably
		}

		if (objectType === 'popover' && object.id === '__POPOVER__' && JSDialog.isBrowserOnlyWindow(builder)) {
			app.console.warn('That only makes sense for engine-backed windows. Check used builder and WindowId');
			return;
		}

		var message = 'dialogevent ' + windowId
				+ ' {\"id\":\"' + object.id
			+ '\", \"cmd\": \"' + eventType
			+ '\", \"data\": \"' + data
			+ '\", \"type\": \"' + objectType + '\"}';
		app.socket.sendMessage(message);
		window._firstDialogHandled = true;
	},

	// by default send new state to the core
	_defaultCallbackHandler: function(objectType, eventType, object, data, builder) {
		if (builder.map.uiManager.isUIBlocked())
			return;

		if (objectType === 'responsebutton' && data === 1 && !builder.reportValidity())
			return;

		const hasValidId = typeof object.id === 'number'
			|| (typeof object.id === 'string' && object.id.length > 0);
		if (!hasValidId) {
			// The kit asserts when a dialogevent arrives without a widget
			// id, so drop the message here. Log enough context to track
			// down whichever widget is firing without an id.
			window.app.console.error(
				'JSDialog: dropping ' + objectType + ' \'' + eventType + '\' callback with empty id',
				{ object: object, data: data });
			return;
		}

		if (JSDialog.verbose) {
			window.app.console.debug('control: \'' + objectType + '\' id:\'' + object.id + '\' event: \'' + eventType + '\' state: \'' + data + '\'');
		}

		// if user does action - enter following own cursor mode
		var viewId = builder.map && builder.map._docLayer ? builder.map._docLayer._getViewId() : -1;
		if (viewId >= 0)
			app.setFollowingUser(viewId);

		if (builder.wizard.setCurrentScrollPosition)
			builder.wizard.setCurrentScrollPosition();

		if (objectType == 'toolbutton' && eventType == 'click' && data.indexOf('.uno:') >= 0) {
			// encode spaces
			var encodedCommand = data.replace(' ', '%20');
			// A button in a popup, for example a sub-toolbar, picks a command
			// the popup is open for: run it, then close the popup.
			const popup = builder.map.jsdialog ? builder.map.jsdialog.dialogs[builder.windowId] : null;
			if (popup && popup.isModalPopUp && !popup.isDropdown) {
				builder.map.sendUnoCommand(encodedCommand, null, true);
				builder.map.jsdialog.closePopover(builder.windowId, true);
			} else
				builder.map.sendUnoCommand(encodedCommand);
		} else if (object) {
			// The text import and macro security warning dialogs are shown before the document
			// loads. Closing or cancelling the first of them ends the load, so the app returns to
			// the integration.
			if (!builder.map._docLoaded &&
				 !window._firstDialogHandled &&
				 (eventType === 'close' ||
				 (objectType === 'responsebutton' && data == 7))) {
				app.definitions['dispatcher'].current().dispatch('closeapp');
			}
			builder._defaultCallbackHandlerSendMessage(objectType, eventType, object, data, builder);

			// A menu of the engine is not closed by the engine, which takes the choice
			// as an answer it does not wait for: the choice closes it here.
			const menu = builder.map.jsdialog ? builder.map.jsdialog.dialogs[builder.windowId] : null;
			if (object.id === '__MENU__' && eventType === 'select' && menu && menu.isDropdown)
				builder.map.jsdialog.close(builder.windowId, false);

			if (objectType === 'combobox' && eventType === 'selected'
				&& JSDialog.focusMapUnlessInDialog(builder)) {
				return 'focusHandled';
			}
		}
	},

	_setupHandlers: function (controlElement, handlers) {
		if (handlers) {
			for (var i = 0; i < handlers.length; ++i) {
				var event = handlers[i].event;
				var handler = handlers[i].handler;
				if (!app.util.isEmpty(event) && handler) {
					if (event === 'click') {
						var eventData = {
							id: controlElement.id
						};
						$(controlElement).click(
							// avoid to access mutable variable (that is `i` dependent) in closure
							(function (lhandler, leventData) {
								return function() { lhandler(leventData); };
							})(handler, eventData)
						);
					}
				}
			}
		}
	},

	_stressAccessKey: function(element, accessKey) {
		if (!accessKey || window.mode.phoneView() ||
			window.prefs.getBoolean('accessibilityState'))
			return;

		var text = element.textContent;
		var index = text.indexOf(accessKey);
		if (index >= 0) {
			// Underline the access key by building the label from DOM nodes.
			var underline = document.createElement('u');
			underline.className = 'access-key';
			underline.textContent = accessKey.replace('~', '');

			element.textContent = '';
			if (index > 0)
				element.appendChild(document.createTextNode(text.slice(0, index)));
			element.appendChild(underline);
			element.appendChild(document.createTextNode(text.slice(index + accessKey.length)));
		}
	},

	_setAccessKey: function(element, key) {
		if (key)
			element.accessKey = key;
	},

	_getAccessKeyFromText: function(text) {
		var nextChar = null;
		if (text && text.includes('~')) {
			var index = text.indexOf('~');
			if (index < text.length - 1) {
				nextChar = text.charAt(index + 1);
			}
		}
		return nextChar;
	},

	_cleanText: function(text) {
		if (!text)
			return '';
		// Strip a trailing ellipsis (the "opens a dialog" affordance, e.g.
		// "Browse...") only when there is text before it - a button whose
		// whole label is "..." must keep it instead of becoming blank.
		if (text.length > 3 && text.endsWith('...'))
			text = text.slice(0, -3);
		if (text.length > 1 && text.endsWith('…'))
			text = text.slice(0, -1);
		return text.replace('~', '');
	},

	_gradientStyleToLabel: function(state) {
		switch (state) {
		case 'NONE':
			return _('None');

		case 'SOLID':
			return _('Solid');

		case 'LINEAR':
			return _('Linear');

		case 'AXIAL':
			return _('Axial');

		case 'RADIAL':
			return _('Radial');

		case 'ELLIPTICAL':
			return _('Ellipsoid');

		// no, not a typo (square - quadratic, rect - square) - same as in the core
		case 'SQUARE':
			return _('Quadratic');

		case 'RECT':
			return _('Square');

		case 'MAKE_FIXED_SIZE':
			return _('Fixed size');
		}

		return '';
	},

	_borderwindowHandler: function(parentContainer, data, builder) {
		if (data.visible === false) {
			for (var i in data.children)
				data.children[i].visible = false;
		}

		return JSDialog.container(parentContainer, data, builder);
	},

	_handleResponses: function(data, builder) {
		// Dialogue is a parent container of a buttonbox, so we will save the responses first, then we will check them while creating the buttons.
		if (data.responses) {
			for (var i in data.responses) {
				// Button id = response
				builder._responses[data.responses[i].id] = data.responses[i].response;
			}
		}
	},

	// used inside tab control and assistant (chart wizard, where it should create own container)
	_tabPageHandler: function(parentContainer, data, builder) {
		var page = window.L.DomUtil.create('div', builder.options.cssClass + ' ui-tabpage', parentContainer);
		page.id = data.id;

		builder.build(page, data.children, false);

		return false;
	},

	_alignmentHandler: function(parentContainer, data, builder) {
		window.L.DomUtil.addClass(parentContainer, 'ui-alignment');
		return JSDialog.container(parentContainer, data, builder);
	},

	_ignoreHandler: function() {
		return false;
	},

	_getGridColumns: function(children) {
		var columns = 0;
		for (var index in children) {
			if (parseInt(children[index].left) > columns)
				columns = parseInt(children[index].left);
		}
		return columns + 1;
	},

	_getGridRows: function(children) {
		var rows = 0;
		for (var index in children) {
			if (parseInt(children[index].top) > rows)
				rows = parseInt(children[index].top);
		}
		return rows + 1;
	},

	// Applies spacing and homogeneous sizing along a container's main axis
	// (columns for a horizontal container, rows for a vertical one). A
	// horizontal container always needs a CSS grid to lay its cells out in a
	// row. A vertical container only switches to grid for homogeneous sizing;
	// with spacing alone the row gap works in its existing layout, so its
	// display is left to CSS.
	_applyGridLayout: function(table, childData, isVertical) {
		if (!isVertical) {
			$(table).css('display', 'grid');

			var rows = this._getGridRows(childData.children);
			var cols = this._getGridColumns(childData.children);
			var trackSize = childData.homogeneous ? '1fr' : 'auto';

			if (rows > 1 && cols > 1) {
				table.style.gridTemplateRows = 'repeat(' + rows + ', ' + trackSize + ')';
				table.style.gridTemplateColumns = 'repeat(' + cols + ', ' + trackSize + ')';
			} else {
				$(table).css('grid-auto-flow', 'column');
				if (childData.homogeneous)
					table.style.gridAutoColumns = '1fr';
			}

			if (childData.spacing)
				table.style.columnGap = childData.spacing + 'px';
		} else {
			if (childData.homogeneous) {
				$(table).css('display', 'grid');
				table.style.gridAutoRows = '1fr';
			}

			if (childData.spacing)
				table.style.rowGap = childData.spacing + 'px';
		}
	},

	_explorableEntry: function(parentContainer, data, content, builder, valueNode, iconURL, updateCallback) {
		var mainContainer = window.L.DomUtil.create('div', 'ui-explorable-entry level-' + builder._currentDepth + ' ' + builder.options.cssClass, parentContainer);
		if (data) {
			if (data.name)
				mainContainer.id = data.name; // use legacy panel id FIXME: convert all CSS and cypress to vcl id
			else if (data.id)
				mainContainer.id = data.id;
		}

		var sectionTitle = window.L.DomUtil.create('div', 'ui-header level-' + builder._currentDepth + ' ' + builder.options.cssClass + ' ui-widget', mainContainer);
		$(sectionTitle).css('justify-content', 'space-between');

		if (data.enabled === 'false' || data.enabled === false) {
			mainContainer.disabled = true;
			$(mainContainer).addClass('disabled');
		}

		var leftDiv = window.L.DomUtil.create('div', 'ui-header-left', sectionTitle);
		var titleClass = '';

		switch (sectionTitle.id)
		{
		case 'paperformat':
		case 'orientation':
		case 'masterslide':
		case 'ChartTypePanel':
		case 'rotation':
			iconURL = 'lc_'+ sectionTitle.id.toLowerCase() +'.svg';
			break;
		}
		if (iconURL) {
			var icon = window.L.DomUtil.create('img', 'menu-entry-icon', leftDiv);
			app.LOUtil.setImage(icon, iconURL, builder.map);
			icon.alt = '';
			titleClass = 'menu-entry-with-icon';

		}
		var titleSpan = window.L.DomUtil.create('span', titleClass, leftDiv);

		if (!valueNode && data.command) {
			var items = builder.map['stateChangeHandler'];
			var val = items.getItemValue(data.command);
			if (val)
				valueNode = window.L.DomUtil.create('div', '', null);
		}

		var rightDiv = window.L.DomUtil.create('div', 'ui-header-right', sectionTitle);
		if (valueNode) {
			var valueDiv = window.L.DomUtil.create('div', 'entry-value', rightDiv);
			valueDiv.appendChild(valueNode);
		}

		var arrowSpan = window.L.DomUtil.create('span', 'sub-menu-arrow', rightDiv);
		arrowSpan.textContent = '>';

		var updateFunction = function(titleSpan) {
			titleSpan.textContent = data.text;
		};

		updateCallback ? updateCallback(titleSpan) : updateFunction(titleSpan);

		var contentDiv = window.L.DomUtil.create('div', 'ui-content level-' + builder._currentDepth + ' ' + builder.options.cssClass, mainContainer);
		contentDiv.title = data.text;

		var contentData = content.length ? content : [content];
		var contentNode = contentData.length === 1 ? contentData[0] : null;

		builder._currentDepth++;
		builder.build(contentDiv, contentData);
		builder._currentDepth--;

		if (!data.nosubmenu)
		{
			$(contentDiv).hide();
			if (builder.wizard) {
				$(sectionTitle).click(function(event, data) {
					if (!mainContainer.hasAttribute('disabled')) {
						builder.wizard.goLevelDown(mainContainer, data);
						if (contentNode && contentNode.onshow && !builder.wizard._inBuilding)
							contentNode.onshow();
					}
				});

				if (mainContainer.hasAttribute('disabled')) {
					$(arrowSpan).hide();
				}
			} else {
				window.app.console.debug('Builder used outside of mobile wizard: please implement the click handler');
			}
		}
		else
			$(sectionTitle).hide();
	},

	_calcFunctionEntry: function(parentContainer, data, contentNode, builder) {
		var mainContainer = window.L.DomUtil.create('div', 'ui-explorable-entry level-' + builder._currentDepth + ' ' + builder.options.cssClass, parentContainer);
		var sectionTitle = window.L.DomUtil.create('div', 'func-entry ui-header level-' + builder._currentDepth + ' ' + builder.options.cssClass + ' ui-widget', mainContainer);
		$(sectionTitle).css('justify-content', 'space-between');
		if (data && data.id)
			sectionTitle.id = data.id;

		var leftDiv = window.L.DomUtil.create('div', 'ui-header-left', sectionTitle);
		var titleClass = 'func-name';
		var titleSpan = window.L.DomUtil.create('span', titleClass, leftDiv);
		titleSpan.textContent = data.text;

		var rightDiv = window.L.DomUtil.create('div', 'ui-header-right', sectionTitle);
		var arrowSpan = window.L.DomUtil.create('div', 'func-info-icon', rightDiv);
		arrowSpan.textContent = '';

		var contentDiv = window.L.DomUtil.create('div', 'ui-content level-' + builder._currentDepth + ' ' + builder.options.cssClass, mainContainer);
		contentDiv.title = data.text;

		builder._currentDepth++;
		builder.build(contentDiv, [contentNode]);
		builder._currentDepth--;

		$(contentDiv).hide();
		if (builder.wizard) {
			var that = this;
			var functionName = data.functionName;
			$(rightDiv).click(e => {
				e.stopPropagation();
				builder.wizard.goLevelDown(mainContainer);
				if (contentNode.onshow)
					contentNode.onshow();
			});
			$(sectionTitle).click(() => {
				if (functionName !== '') {
					app.socket.sendMessage('completefunction name=' + functionName);
					that.map.fire('closemobilewizard');
				}
			});
		} else {
			window.app.console.debug('Builder used outside of mobile wizard: please implement the click handler');
		}
	},

	_expanderHandler: function(parentContainer, data, builder, customCallback) {
		if (data.children.length > 0) {
			var container = window.L.DomUtil.create('div', 'ui-expander-container ' + builder.options.cssClass, parentContainer);
			container.id = data.id;
			container.dataset.expanderDepth = builder._expanderDepth;

			var expanded = data.expanded === true || (data.children[0] && data.children[0].checked === true);
			var expander = window.L.DomUtil.create('div', 'ui-expander ' + builder.options.cssClass, container);
			if (data.children[0].text && data.children[0].text !== '') {
				var prefix = data.children[0].id ? data.children[0].id : data.id;

				// W3C accordion pattern: https://www.w3.org/WAI/ARIA/apg/patterns/accordion/examples/accordion
				// For an initial expander (_expanderDepth of 0) we use h2 instead of h1
				// to leave room for a conceptual parent heading
				var headingLevel = Math.min(builder._expanderDepth + 2, 6);
				var heading = window.L.DomUtil.create('h' + headingLevel, 'ui-expander-heading ' + builder.options.cssClass, expander);
				var expanderBtn = window.L.DomUtil.create('button', 'ui-expander-btn ' + builder.options.cssClass, heading);
				expanderBtn.id = prefix + '-button';
				expanderBtn.tabIndex = '0';
				expanderBtn.setAttribute('aria-controls', prefix + '-children');

				var label = window.L.DomUtil.create('span', 'ui-expander-label ' + builder.options.cssClass, expanderBtn);
				label.innerText = builder._cleanText(data.children[0].text);
				label.id = prefix + '-label';

				// A heading that says a second thing about what it holds, such as how many rows
				// there are or what a set of values comes to, carries it beside the name.
				if (data.secondaryText) {
					var secondary = window.L.DomUtil.create('span', 'ui-expander-secondary ' + builder.options.cssClass, expanderBtn);
					secondary.innerText = builder._cleanText(data.secondaryText);
					secondary.id = prefix + '-secondary';
				}
				if (data.children[0].visible === false) {
					window.L.DomUtil.addClass(label, 'hidden');
					window.L.DomUtil.addClass(expanderBtn, 'hidden');
				}
				builder.postProcess(expanderBtn, data.children[0]);

				// The button is the heading on screen, so the tooltip of the
				// heading shows beside the name rather than under everything
				// the section holds.
				if (data.children[0].tooltip) {
					expanderBtn.setAttribute('data-cooltip',
						builder._cleanText(data.children[0].tooltip));
					window.L.control.attachTooltipEventListener(expanderBtn, builder.map);
				}

				var state = data.children.length > 1 && expanded;
				if (state) {
					window.L.DomUtil.addClass(label, 'expanded');
				}
				expanderBtn.setAttribute('aria-expanded', state);

				var toggleFunction = function () {
					if (customCallback)
						customCallback();
					else
						builder.callback('expander', 'toggle', data, null, builder);

					$(label).toggleClass('expanded');
					$(expander).siblings().toggleClass('expanded');
					$(expander).siblings('.ui-expander-content.expanded').each(function () {
						const content = this;
						const onFadeEnd = (event) => {
							if (event.target !== content)
								return;
							content.classList.remove('expanding');
							content.removeEventListener('animationend', onFadeEnd);
						};
						content.classList.add('expanding');
						content.addEventListener('animationend', onFadeEnd);
					});

					// Toggle aria-expanded attribute
					const currentState = expanderBtn.getAttribute('aria-expanded') === 'true';
					expanderBtn.setAttribute('aria-expanded', (!currentState).toString());
				};

				$(expanderBtn).click(toggleFunction);
				$(expanderBtn).keypress(function (event) {
					if (event.which === 13) {
						toggleFunction();
						event.preventDefault();
					}
				});
			}

			var expanderChildren = window.L.DomUtil.create('div', 'ui-expander-content ' + builder.options.cssClass, container);
			expanderChildren.id = prefix + '-children';
			expanderChildren.setAttribute('role', 'region');
			expanderChildren.setAttribute('aria-labelledby', prefix + '-label');

			if (expanded) {
				if (data.children.length > 1) {
					label.classList.add('expanded');
					expanderBtn.setAttribute('aria-expanded', 'true');
				}
				expanderChildren.classList.add('expanded');
			}
			else {
				expanderBtn.setAttribute('aria-expanded', 'false');
			}

			var children = [];
			var startPos = 1;

			if (data.children[0].type === 'grid' ||
				data.children[0].type === 'container') {
				startPos = 0;
			}

			for (var i = startPos; i < data.children.length; i++) {
				if (data.children[i].visible === false)
					data.children[i].visible = true;
				children.push(data.children[i]);
			}

			builder._expanderDepth++;
			builder.build(expanderChildren, children);
			builder._expanderDepth--;
		} else {
			return true;
		}

		return false;
	},

	_generateMenuIconName: function(commandName) {
		// command has no parameter
		if (commandName.indexOf('?') === -1) {
			if (commandName.indexOf('InsertDateContentControl') !== -1)
				return 'insertdatefield';
			return commandName.toLowerCase();
		}

		if (commandName.indexOf('SpellCheckIgnoreAll') !== -1)
			return 'spellcheckignoreall';
		if (commandName.indexOf('SpellCheckIgnore') !== -1)
			return 'spellcheckignore';
		if (commandName === 'LanguageStatus?Language:string=Current_LANGUAGE_NONE')
			return 'selectionlanugagenone';
		if (commandName === 'LanguageStatus?Language:string=Current_RESET_LANGUAGES')
			return 'selectionlanugagedefault';
		if (commandName === 'LanguageStatus?Language:string=Paragraph_LANGUAGE_NONE')
			return 'paragraphlanugagenone';
		if (commandName === 'LanguageStatus?Language:string=Paragraph_RESET_LANGUAGES')
			return 'paragraphlanugagedefault';
		if ((this.map.getDocType() === 'spreadsheet' || this.map.getDocType() === 'presentation') &&
						commandName.indexOf('LanguageStatus?Language:string=Paragraph_') !== -1)
			return 'paragraphlanugagesuggestion';
		if ((this.map.getDocType() === 'spreadsheet' || this.map.getDocType() === 'presentation') &&
						commandName.indexOf('LanguageStatus?Language:string=Current_') !== -1)
			return 'selectionlanugagesuggestion';
		return commandName.toLowerCase();
	},

	_explorableMenu: function(parentContainer, title, children, builder, customContent, dataid) {
		dataid = dataid || 0;
		var icon = null;
		var mainContainer = window.L.DomUtil.create('div', 'ui-explorable-entry level-' + builder._currentDepth + ' ' + builder.options.cssClass, parentContainer);
		var sectionTitle = window.L.DomUtil.create('div', 'ui-header level-' + builder._currentDepth + ' ' + builder.options.cssClass + ' ui-widget', mainContainer);
		$(sectionTitle).css('justify-content', 'space-between');

		var commandName = dataid;
		if (commandName && commandName.length && app.LOUtil.existsIconForCommand(commandName, builder.map.getDocType())) {
			var iconName = builder._generateMenuIconName(commandName);
			var iconSpan = window.L.DomUtil.create('span', 'menu-entry-icon ' + iconName, sectionTitle);
			iconName = app.LOUtil.getIconNameOfCommand(iconName, true);
			icon = window.L.DomUtil.create('img', '', iconSpan);
			app.LOUtil.setImage(icon, iconName, builder.map);
			icon.alt = '';
			var titleSpan2 = window.L.DomUtil.create('span', 'menu-entry-with-icon flex-fullwidth', sectionTitle);
			titleSpan2.textContent = title;
		}
		else {
			var titleSpan = window.L.DomUtil.create('span', 'sub-menu-title', sectionTitle);
			titleSpan.textContent = title;
		}
		var arrowSpan = window.L.DomUtil.create('span', 'sub-menu-arrow', sectionTitle);
		arrowSpan.textContent = '>';

		var contentDiv = window.L.DomUtil.create('div', 'ui-content level-' + builder._currentDepth + ' ' + builder.options.cssClass, mainContainer);
		contentDiv.title = title;

		if (customContent) {
			contentDiv.appendChild(customContent);
		} else {
			builder._currentDepth++;
			for (var i = 0; i < children.length; i++) {
				builder.build(contentDiv, [children[i]]);
			}
			builder._currentDepth--;
		}

		$(contentDiv).hide();
		if (builder.wizard) {
			$(sectionTitle).click(() => { builder.wizard.goLevelDown(mainContainer); });
		} else {
			window.app.console.debug('Builder used outside of mobile wizard: please implement the click handler');
		}
	},

	_calcFuncListPanelHandler: function(parentContainer, data, builder) {
		var contentNode = data.children[0];

		builder._calcFunctionEntry(parentContainer, data, contentNode, builder);

		return false;
	},

	_createTabClick: function(builder, t, tabs, contentDivs, tabIds)
	{
		return function() {
			$(tabs[t]).addClass('selected');
			tabs[t].tabIndex = '0';
			tabs[t].setAttribute('aria-selected', 'true');

			for (var i = 0; i < tabs.length; i++) {
				if (i !== t)
				{
					$(tabs[i]).removeClass('selected');
					$(contentDivs[i]).addClass('hidden');
					tabs[i].setAttribute('aria-selected', 'false');
					tabs[i].tabIndex = -1;
				}
			}
			$(contentDivs[t]).removeClass('hidden');
			// A size group can have members outside this tab control, so re-run over the
			// whole dialog when one is known, not just the tab page that changed visibility.
			builder.equalizeSizeGroups(builder._container || contentDivs[t]);
			builder.wizard.selectedTab(tabIds[t]);
		};
	},

	_tabsControlHandler: function(parentContainer, data, builder, tabTooltip) {
		if (tabTooltip === undefined) {
			tabTooltip = '';
		}

		var contentDivs = [];
		var isMultiTabJSON = false;
		var singleTabId = null;

		if (data.tabs) {
			var tabs = 0;
			for (var tabIdx = 0; data.children && tabIdx < data.children.length; tabIdx++) {
				if (data.children[tabIdx].type === 'tabpage' || data.vertical)
					tabs++;
			}
			isMultiTabJSON = tabs > 1;

			var tabWidgetRootContainer = window.L.DomUtil.create('div', 'ui-tabs-root ' + builder.options.cssClass, parentContainer);
			tabWidgetRootContainer.id = data.id;

			var tabsContainer = window.L.DomUtil.create('div', 'ui-tabs ' + builder.options.cssClass + ' ui-widget', builder.options.useSetTabs ? undefined : tabWidgetRootContainer);
			tabsContainer.setAttribute('role', 'tablist');

			var contentsContainer = window.L.DomUtil.create('div', 'ui-tabs-content ' + builder.options.cssClass, tabWidgetRootContainer);

			var tabs = [];
			var tabIds = [];
			for (var tabIdx = 0; tabIdx < data.tabs.length; tabIdx++) {
				var item = data.tabs[tabIdx];

				var contentDiv = window.L.DomUtil.create('div', 'ui-content level-' + builder._currentDepth + ' ' + builder.options.cssClass, contentsContainer);
				contentDiv.id = item.name;
				contentDiv.setAttribute('role', 'tabpanel');

				var title = builder._cleanText(item.text);

				var tab = window.L.DomUtil.create('button', 'ui-tab ' + builder.options.cssClass, tabsContainer);
				// avoid duplicated ids: we receive plain number from core, append prefix
				tab.id = Number.isInteger(parseInt(item.id)) ? data.id + '-' + item.id : item.id;

				contentDiv.setAttribute('aria-labelledby', tab.id);

				tab.textContent = title;
				tab.setAttribute('role', 'tab');
				tab.setAttribute('aria-controls', contentDiv.id);
				JSDialog.AddAriaLabel(tab, item, builder);
				builder._setAccessKey(tab, builder._getAccessKeyFromText(item.text));
				builder._stressAccessKey(tab, tab.accessKey);

				var isSelectedTab = data.selected == item.id;
				if (isSelectedTab) {
					$(tab).addClass('selected');
					tab.setAttribute('aria-selected', 'true');
					tab.tabIndex = '0';
					tab.setAttribute('data-cooltip', tabTooltip);
					singleTabId = tabIdx;
				} else {
					tab.setAttribute('aria-selected', 'false');
					tab.tabIndex = -1;
				}

				var tabContext = item.context;
				if (tabContext) {
					var tabHasCurrentContext = builder.map.context.context !== ''
											&& tabContext.indexOf(builder.map.context.context) !== -1;
					var tabHasDefultContext = tabContext.indexOf('default') !== -1;

					if (!tabHasCurrentContext && !tabHasDefultContext) {
						$(tab).addClass('hidden');
					}

					if (!tabHasDefultContext) {
						$(tab).addClass('contextual');
					}
				}

				tabs[tabIdx] = tab;
				tabIds[tabIdx] = item.name;

				if (!isSelectedTab)
					$(contentDiv).addClass('hidden');
				contentDivs[tabIdx] = contentDiv;
			}

			if (builder.wizard) {
				if (builder.options.useSetTabs)
					builder.wizard.setTabs(tabsContainer, builder);

				tabs.forEach(function (tab, index) {
					var eventHandler = builder._createTabClick(builder, index, tabs, contentDivs, tabIds);
					tab.addEventListener('click', function(event) {
						eventHandler(event);
						if (!data.noCoreEvents) {
							builder.callback('tabcontrol', 'selecttab', tabWidgetRootContainer, index, builder);
						}
					});
				});

				// Initialize keyboard navigation for tabs
				JSDialog.KeyboardTabNavigation(tabs, contentDivs);
			} else {
				window.app.console.debug('Builder used outside of mobile wizard: please implement the click handler');
			}
		}

		if (isMultiTabJSON) {
			var tabId = 0;
			for (var tabIdx = 0; tabIdx < data.children.length; tabIdx++) {
				var tab = data.children[tabIdx];

				if (tab.type !== 'tabpage' && !data.vertical)
					continue;

				builder.build(contentDivs[tabId], [tab], false, false);
				tabId++;
			}
		} else if (singleTabId != null) {
			for (var tabIdx = 0; tabIdx < data.children.length; tabIdx++) {
				var tab = data.children[tabIdx];

				if (tab.type !== 'tabpage' && !data.vertical)
					continue;

				builder.build(contentDivs[singleTabId], [tab], false, false);
				break;
			}
		}

		if (data.tabs && data.isNotebookbar) {
			let that = this;
			contentDivs.forEach(function(tabPage)
			{
				tabPage.addEventListener('keydown', function(e) {
					let key = e.key;
					if (key === 'Escape' && !e.defaultPrevented) {
						var selectedTab = document.querySelector('.ui-tab.notebookbar.selected');
						if (selectedTab) {
							selectedTab.focus();
							e.preventDefault();
							e.stopPropagation();
						}
						return;
					}
					if (['ArrowUp', 'ArrowDown', 'ArrowLeft', 'ArrowRight'].includes(key)) {
						var currentElement = e.srcElement;
						// Inside a text-entry widget arrow keys move the cursor, so
						// don't intercept. Checkbox/radio/button inputs don't use
						// arrows internally, so let arrow keys move focus off them.
						var tag = currentElement.tagName;
						var arrowsConsumed = tag === 'TEXTAREA' ||
							(tag === 'INPUT' && !['checkbox', 'radio', 'button', 'submit', 'reset'].includes(currentElement.type));
						if (!arrowsConsumed) {
							let container = document.getElementsByClassName('ui-tabs-content notebookbar');
							let elementToFocus;
							// Use DOM order for left/right (ray-casting misses small
							// vertically-stacked buttons) and also for up/down when
							// inside an iconview widget.
							const useDomOrder = key === 'ArrowLeft' || key === 'ArrowRight'
								|| currentElement.closest('.ui-iconview-root');
							if (useDomOrder) {
								var allFocusables = Array.from(container[0].querySelectorAll('*'))
									.filter(function(el) { return JSDialog.IsFocusable(el); });
								// Only leaf-level focusable elements are navigation targets.
								var focusables = allFocusables.filter(function(el) {
									return !allFocusables.some(function(other) { return other !== el && el.contains(other); });
								});
								var idx = focusables.indexOf(currentElement);
								if (idx !== -1) {
									var forward = key === 'ArrowRight' || key === 'ArrowDown';
									// When entering an iconview from outside, skip to the selected
									// entry (per WAI-ARIA toolbar radio group pattern). When already
									// inside the iconview, arrows move between entries normally.
									var inIconview = currentElement.classList.contains('ui-iconview-entry');
									var shouldSkip = function(el) {
										if (inIconview)
											return false;
										return el.classList.contains('ui-iconview-entry') && !el.classList.contains('selected');
									};
									var advance = function(i) {
										i = forward ? i + 1 : i - 1;
										if (i >= focusables.length) i = 0;
										else if (i < 0) i = focusables.length - 1;
										return i;
									};
									var next = idx;
									do {
										next = advance(next);
									} while (next !== idx && shouldSkip(focusables[next]));
									// If skip logic found nothing (e.g. iconview with no
									// selected entry), just move to the next element.
									if (next === idx)
										next = advance(next);
									if (next !== idx)
										elementToFocus = focusables[next];
								}
							}
							if (!elementToFocus)
								elementToFocus = JSDialog.FindNextElementInContainer(container[0], currentElement, key);
							if (elementToFocus && elementToFocus.tagName !== 'NAV')
								elementToFocus.focus();
							else if (elementToFocus || key === 'ArrowUp') {
								var selectedTab = document.querySelector('.ui-tab.notebookbar.selected');
								if (selectedTab) {
									selectedTab.focus();
									e.preventDefault();
								}
							}
						}
					}
				}.bind(that));
			});
		}

		return false;
	},

	_singlePanelHandler: function(parentContainer, data, builder) {
		var item = data[0];
		if (item.children) {
			var child = item.children[0];
			builder.build(parentContainer, [child]);
		}
		return false;
	},

	_unitToVisibleString: function(unit) {
		if (unit == 'inch') {
			return '"';
		} else if (unit == 'percent') {
			return '%';
		} else if (unit == 'degree') {
			return '°';
		}
		return unit;
	},

	_unitLabel: function(data) {
		if (typeof data.unitLabel === 'string')
			return data.unitLabel;
		return this._unitToVisibleString(data.unit);
	},

	_getUnoStateForItemId: function(id, builder) {
		var items = builder.map['stateChangeHandler'];
		var state = null;

		switch (id) {
		case 'fillattr':
			state = items.getItemValue('.uno:FillPageColor');
			if (state) {
				return state;
			}
			break;

		case 'fillattr2':
			state = items.getItemValue('.uno:FillPageGradient');
			if (state) {
				return state.startcolor;
			}
			break;

		case 'fillattr3':
			state = items.getItemValue('.uno:FillPageGradient');
			if (state) {
				return state.endcolor;
			}
			break;

		case 'gradientstyle':
			state = items.getItemValue('.uno:FillGradient');
			if (state) {
				return builder._gradientStyleToLabel(state.style);
			}
			break;

		case 'gradangle':
			state = items.getItemValue('.uno:FillGradient');
			if (state) {
				return state.angle;
			}
			break;

		case 'fillgrad1':
			state = items.getItemValue('.uno:FillGradient');
			if (state) {
				return state.startcolor;
			}
			break;

		case 'fillgrad2':
			state = items.getItemValue('.uno:FillGradient');
			if (state) {
				return state.endcolor;
			}
			break;

		case 'LB_SHADOW_COLOR':
			state = items.getItemValue('.uno:FillShadowColor');
			if (state) {
				return state;
			}
			break;

		case 'LB_GLOW_COLOR':
			state = items.getItemValue('.uno:GlowEffect');
			if (state && state.Color) {
				return parseInt(state.Color.RGB, 16);
			}
			break;
		}

		return null;
	},

	_getTitleForControlWithId: function(id) {
		switch (id) {

		case 'fillgrad1':
			return _('From');

		case 'fillgrad2':
			return _('To');

		case 'LB_SHADOW_COLOR':
			return _('Color');
		}

		return null;
	},

	_linkButtonControl: function(parentContainer, data, builder) {
		var buttonLink = window.L.DomUtil.create('button', builder.options.cssClass + " ui-linkbutton", parentContainer);

		if (data.text)
			buttonLink.textContent = builder._cleanText(data.text);
		else if (data.html)
			// eslint-disable-next-line no-restricted-syntax -- sanitized markup
			buttonLink.innerHTML = app.LOUtil.sanitize(data.html);

		var accKey = builder._getAccessKeyFromText(data.text);
		builder._stressAccessKey(buttonLink, accKey);

		buttonLink.id = data.id;

		// Follow the horizontal text alignment the link button asks for, the
		// same way a fixed text label does.
		if (data.xalign)
			buttonLink.style.textAlign = data.xalign;

		if (data.style && data.style.length) {
			window.L.DomUtil.addClass(buttonLink, data.style);
		} else {
			window.L.DomUtil.addClass(buttonLink, 'ui-text');
		}
		if (data.hidden)
			$(buttonLink).hide();

		var clickFunction = function () {
				builder.callback('linkbutton', 'click', data, null, builder);
		};
		$(buttonLink).click(clickFunction);
		return false;
	},

	_setIconAndNameForCombobox: function(data) {
		if (data.command == '.uno:CharFontName') {
			data.text = _('Font Name');
		} else if (data.command == '.uno:FontHeight') {
			data.text = _('Font Size');
		} else if (data.command == '.uno:StyleApply') {
			data.text = _('Style');
		}
	},

	_valuesetControl: function (parentContainer, data, builder) {
		var elem;
		var image;
		var image64;

		if (!data.entries || data.entries.length === 0) {
			return false;
		}

		for (var index in data.entries) {
			image = data.entries[index].image;
			image64 = data.entries[index].image64;
			if (image) {
				image = image.substr(0, image.lastIndexOf('.'));
				image = image.substr(image.lastIndexOf('/') + 1);
				image = 'url("' + app.LOUtil.getImageURL(image + '.svg') + '")';
			}

			if (image64) {
				image = 'url("' + image64 + '")';
			}
			app.LOUtil.checkIfImageExists(image);
			elem = window.L.DomUtil.create('div', 'layout ' +
				(data.entries[index].selected ? ' cool-context-down' : ''), parentContainer);
			$(elem).data('id', data.entries[index].id);
			$(elem).click(function () {
				builder.callback('valueset', 'selected', { id: data.id }, $(this).data('id'), builder);
			});

			elem.style.setProperty('background', image + ' no-repeat center', 'important');
		}

		return false;
	},

	_separatorControl: function(parentContainer, data, builder) {
		if (data.orientation && data.orientation === 'vertical') {
			var separator = window.L.DomUtil.create('div', builder.options.cssClass + ' ui-separator vertical', parentContainer);
		} else {
			separator = window.L.DomUtil.create('hr', builder.options.cssClass + ' ui-separator horizontal', parentContainer);
		}
		separator.id = data.id;

		return false;
	},

	_spinnerControl: function(parentContainer, data, builder) {
		var spinner = window.L.DomUtil.create('div', builder.options.cssClass + ' spinner', parentContainer);
		spinner.id = data.id;

		return false;
	},

	_spinnerImgControl: function(parentContainer, data, builder) {
		var svgElement = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
		svgElement.setAttribute('xmlns', 'http://www.w3.org/2000/svg');
		svgElement.setAttribute('width', '298');
		svgElement.setAttribute('height', '192');
		// todo: change svg paths color depending on document type
		// eslint-disable-next-line no-restricted-syntax -- fixed SVG markup
		svgElement.innerHTML = '<defs> <linearGradient id="spinner-shadow-bottom-linearGradient" x1="131.73" x2="184.28" y1="124.94" y2="177.49" gradientUnits="userSpaceOnUse"> <stop stop-color="#e6e6e6" offset="0"/> <stop stop-color="#ccc" stop-opacity="0" offset="1"/> </linearGradient> <linearGradient id="spinner-shadow-top-linearGradient" x1="130.72" x2="203.26" y1="151.3" y2="118.61" gradientUnits="userSpaceOnUse"> <stop stop-color="#e6e6e6" offset="0"/> <stop stop-color="#b3b3b3" stop-opacity="0" offset="1"/> </linearGradient> <linearGradient id="spinner-paper-linearGradient" x1="166.04" x2="106.19" y1="71.233" y2="36.679" gradientUnits="userSpaceOnUse"> <stop stop-color="#b3d3e5" offset="0"/> <stop stop-color="#d9e9f2" offset="1"/> </linearGradient> <linearGradient id="spinner-paper-fold-linearGradient" x1="167.16" x2="175.12" y1="46.783" y2="51.379" gradientUnits="userSpaceOnUse"> <stop stop-color="#68a7ca" offset="0"/> <stop stop-color="#4290bd" offset="1"/> </linearGradient> <linearGradient id="spinner-inner-left-linearGradient" x1="114.56" x2="142.35" y1="103.94" y2="103.94" gradientUnits="userSpaceOnUse"> <stop stop-color="#4290bd" offset="0"/> <stop stop-color="#4290bd" stop-opacity="0" offset="1"/> </linearGradient> </defs> <g id="spinner-box-g" transform="translate(9.8904)"> <g id="spinner-shadow-g"> <path id="spinner-shadow-top" d="m196.39 151.18 16.366-9.4488-81.829-47.244-16.366 9.4488z" fill="url(#spinner-shadow-top-linearGradient)"/> <path id="spinner-shadow-bottom" d="m130.93 188.98 65.463-37.795 16.366 9.4488-65.463 37.795z" fill="url(#spinner-shadow-bottom-linearGradient)"/> </g> <path id="spinner-box-back" d="m130.93 56.693-65.463 37.795 65.463 37.795 65.463-37.795z" fill="#b4d3e4" fill-opacity=".97667"/> <g> <path id="spinner-box-f-right-bg" d="m130.93 132.28v56.693l65.463-37.795v-56.693z" fill="white"/> <path id="spinner-box-f-right" d="m130.93 132.28v56.693l65.463-37.795v-56.693z" fill="#8ebdd7"/> <path id="spinner-box-f-left" d="m130.93 132.28v56.693l-65.463-37.795v-56.693z" fill="#d9e9f2"/> <path id="spinner-inner-right-bg" d="m81.829 103.94 49.098-28.346 49.098 28.346-49.098 28.346z" fill="white"/> <path id="spinner-inner-right" d="m81.829 103.94 49.098-28.346 49.098 28.346-49.098 28.346z" fill="#68a7ca"/> <path id="spinner-inner-left-bg" d="m130.93 75.591v56.693l-49.098-28.346z" fill="white"/> <path id="spinner-inner-left" d="m130.93 75.591v56.693l-49.098-28.346z" fill="url(#spinner-inner-left-linearGradient)"/> </g> <path id="spinner-handle" d="m114.56 153.07-6.5463 3.7795-32.732-18.898 6.5463-3.7795" fill="none" stroke="#4290bd" stroke-linecap="round" stroke-width="3"/> </g> <g id="spinner-paper-g" transform="translate(9.8904)"> <path id="spinner-paper-bg" d="m130.93 18.898s-14.524 12.927-49.098 28.346l49.098 28.346c16.428-6.7073 29.159-14.202 37.537-19.8 7.5473-5.0432 6.4305-9.2141 6.4305-9.2141-0.42453-2.5692-4.7288-5.0245-4.7288-5.0245z" fill="white"/> <path id="spinner-paper" d="m130.93 18.898s-14.524 12.927-49.098 28.346l49.098 28.346c16.428-6.7073 29.159-14.202 37.537-19.8 7.5473-5.0432 6.4305-9.2141 6.4305-9.2141-0.42453-2.5692-4.7288-5.0245-4.7288-5.0245z" fill="url(#spinner-paper-linearGradient)"/> <path id="spinner-paper-fold-bg" d="m168.46 55.791c7.5473-5.0432-1.2989-9.0071-1.2989-9.0071-0.42453-2.5692 3.0006-5.2315 3.0006-5.2315 4.4877 2.646 4.7288 5.0245 4.7288 5.0245 1.0076 4.4201-6.4305 9.2141-6.4305 9.2141z" fill="white"/> <path id="spinner-paper-fold" d="m168.46 55.791c7.5473-5.0432-1.2989-9.0071-1.2989-9.0071-0.42453-2.5692 3.0006-5.2315 3.0006-5.2315 4.4877 2.646 4.7288 5.0245 4.7288 5.0245 1.0076 4.4201-6.4305 9.2141-6.4305 9.2141z" fill="url(#spinner-paper-fold-linearGradient)"/> </g>';
		var spinner = window.L.DomUtil.create('div', builder.options.cssClass + ' spinner-img ', parentContainer);
		spinner.appendChild(svgElement);
		spinner.id = data.id;

		return false;
	},

	_imageHandler: function(parentContainer, data, builder) {
		if (!data.id)
			return false;

		var image = window.L.DomUtil.create('img', builder.options.cssClass + ' ui-image ui-decorative-image', parentContainer);
		image.id = data.id;
		image.alt = data.text;
		const bitmap = data.image ? data.image.replace(/\\/g, '') : '';
		// An image of the icon theme of the engine that we have an icon of our own
		// for shows that, in the theme of the user; the icon of the theme of the
		// engine is the fallback.
		const iconName = app.LOUtil.getIconNameOfIconPath(data.iconpath);
		if (iconName || data.iconpath) {
			window.L.DomUtil.addClass(image, 'ui-image-icon');
			// The icon takes the place of the bitmap, at its size; the class gives the size of
			// the common case.
			const iconSize = app.LOUtil.getEngineImageSize(data);
			if (iconSize) {
				image.style.width = iconSize.width + 'px';
				image.style.height = iconSize.height + 'px';
			}
		}
		if (iconName) {
			app.LOUtil.setImage(image, iconName, builder.map);
			app.LOUtil.setEngineBitmapFallback(image, bitmap, data.iconpath);
		} else if (data.iconpath && bitmap) {
			app.LOUtil.showEngineBitmap(image, bitmap, data.iconpath);
		} else if (data.iconpath) {
			app.LOUtil.showThemeIcon(image, data.iconpath);
		} else {
			// A picture that the engine rendered.
			image.src = bitmap;
		}

		return false;
	},

	_htmlControl: function(parentContainer, data, builder) {
		var container = window.L.DomUtil.create('div', builder.options.cssClass, parentContainer);
		container.appendChild(data.content);
		container.id = data.id;
		if (data.style && data.style.length) {
			window.L.DomUtil.addClass(container, data.style);
		}

		if (data.hidden)
			$(container).hide();

		return false;
	},

	// Create a DOM node with an identifiable parent class
	_createIdentifiable : function(type, classNames, parentContainer, data) {
		return window.L.DomUtil.create(
			type, classNames + this._getParentId(data),
			parentContainer);
	},

	_isStringCloseToURL : function(str) {
		// Assume anything with a "/" path separator or a URL scheme prefix is a URL that
		// shall be loaded directly:
		return str.indexOf('/') !== -1 || /^[a-z][a-z0-9+.-]*:/i.test(str);
	},

	// TODO: move to jsdialog/Widget.Toolitem.ts
	_unoToolButton: function(parentContainer, data, builder, options) {
		var button = null;

		var controls = {};

		let div = window.L.DomUtil.create('div', 'unotoolbutton ' + builder.options.cssClass + ' ui-content unospan', parentContainer, data);

		controls['container'] = div;
		div.tabIndex = data.tabIndex !== undefined ? data.tabIndex : -1;

		if (data.index)
			div.setAttribute('index', data.index);

		if (data.class)
			window.L.DomUtil.addClass(div, data.class);

		const hasDropdownArrow = !!(options && options.hasDropdownArrow);
		const isSplitButton = !!data.applyCallback;
		const isDropdownButton = !!data.dropdown;
		var shouldHaveArrowbackground = hasDropdownArrow || isDropdownButton;

		const hasPopupRole = data.aria && data.aria.role === 'popup';

		var isRealUnoCommand = true;
		var hasImage = true;

		if (data.text && data.text.endsWith('...')) {
			data.text = data.text.replace('...', '');
		}

		if (data && data.image === false) {
			hasImage = false;
		}

		const itemsToSyncWithContainer = [];

		if (data.visible === false)
			div.classList.add('hidden');

		let enabledTooltip = null;
		// Set the disabled attribute and the disabled property together, so both describe the
		// same state.
		const setDisabled = (disabled) => {
			if (disabled) {
				div.setAttribute('disabled', 'true');
				div.disabled = true;
				if (button) {
					button.setAttribute('aria-disabled', true);
				}
				if (data.disabledTooltip) {
					div.setAttribute('data-cooltip', builder._cleanText(data.disabledTooltip));
				}
			} else {
				div.removeAttribute('disabled');
				div.disabled = false;
				if (button) {
					button.removeAttribute('aria-disabled');
				}
				if (data.disabledTooltip && enabledTooltip) {
					div.setAttribute('data-cooltip', enabledTooltip);
				}
			}
		};

		if (data.command || data.postmessage === true) {
			var id = data.id ? data.id : (data.command && data.command !== '') ? data.command.replace('.uno:', '') : data.text;
			var isUnoCommand = data.command && data.command.indexOf('.uno:') >= 0;

			isRealUnoCommand = isUnoCommand;

			if (id)
				id.replace(/\%/g, '').replace(/\./g, '-').replace(' ', '');
			else
				console.warn('_unoToolButton: no id provided');

			if (data.command)
				window.L.DomUtil.addClass(div, data.command.replace(':', '').replace('.', ''));

			// The button of a folded overflow group carries its group id as the command.
			const isOverflowButton = !!id && id.startsWith('overflow-button');

			if (isRealUnoCommand || isOverflowButton) {
				// there is a problem with JSON crafted manually on the JS side
				// we do not have warranty the id we passed is the one used in the DOM
				// updates might then fail to find such item
				// we need to remember the original ID
				div.setAttribute('modelId', id);
				id = JSDialog.MakeIdUnique(id);
			}

			div.id = id;

			var buttonId = id + '-button';

			button = window.L.DomUtil.create('button', 'ui-content unobutton', div);
			if (div.tabIndex == 0)
				button.tabIndex = -1; // prevent button from taking focus since container div itself is focusable element
			button.id = buttonId;

			JSDialog.SetupA11yLabelForNonLabelableElement(button, data, builder);

			itemsToSyncWithContainer.push(button);

			if (!data.accessKey)
				builder._setAccessKey(button, builder._getAccessKeyFromText(data.text));
			else
				button.accessKey = data.accessKey;

			if (data.w2icon) {
				// FIXME: DEPRECATED, this is legacy way to setup icon based on CSS class
				var buttonImage = window.L.DomUtil.create('div', 'w2ui-icon ' + data.w2icon, button);
			}
			else if (hasImage !== false){
				// The icon is fetched only once the button is rendered, so a button
				// that starts hidden requests its icon when it is first shown.
				const createButtonImage = function() {
					const image = window.L.DomUtil.create('img', '', button);
					image.loading = 'lazy';
					return image;
				};
				var isIconURL = data.icon && this._isStringCloseToURL(data.icon);
				// The engine sends the icon theme link name, map it to the icon
				// we ship under that name, so that we don't request a file that
				// is not there and fall back to the icon theme of the engine instead.
				var coreIconName = !isIconURL ?
					app.LOUtil.getIconNameOfIconPath(data.iconpath) ||
					app.LOUtil.getIconNameOfIcon(data.icon) : '';
				// What a bitmap of the engine stands for, when it is an icon of its icon theme.
				const engineIconSource = data.iconpath || data.icon;
				if (isIconURL) {
					buttonImage = createButtonImage();
					buttonImage.src = data.icon;
					app.LOUtil.publishIconURL(buttonImage, data.icon);
				}
				else if (coreIconName) {
					buttonImage = createButtonImage();
					app.LOUtil.setImage(buttonImage, coreIconName, builder.map);
					app.LOUtil.setEngineBitmapFallback(buttonImage, data.image, engineIconSource);
				}
				else if (data.image) {
					buttonImage = createButtonImage();
					if (engineIconSource)
						app.LOUtil.showEngineBitmap(buttonImage, data.image, engineIconSource);
					else // a picture that the engine rendered
						buttonImage.src = data.image;
				}
				else if (app.LOUtil.isThemeIconPath(data.iconpath)) {
					buttonImage = createButtonImage();
					app.LOUtil.showThemeIcon(buttonImage, data.iconpath);
				}
				else {
					var iconName = app.LOUtil.getIconNameOfCommand(data.command);
					if (iconName) {
						buttonImage = createButtonImage();
						app.LOUtil.setImage(buttonImage, iconName, builder.map);
					} else {
						buttonImage = false;
					}
				}
			} else {
				buttonImage = false;
			}

			controls['button'] = button;
			var span;
			// NOTE: menubutton handles the noLabel case differently from other types
			// like toolitem, please see function `_menubuttonControl`
			if (data.noLabel && data.type != 'menubutton')
				$(div).addClass('no-label');
			else if (builder.options.noLabelsForUnoButtons !== true && data.text) {
				span = window.L.DomUtil.create('span', 'ui-content unolabel', button);
				span.textContent = builder._cleanText(data.text);
				builder._stressAccessKey(span, button.accessKey);
				controls['label'] = span;
				$(div).addClass('has-label');
			} else if (builder.options.useInLineLabelsForUnoButtons === true && data.text) {
				$(div).addClass('inline');
				span = window.L.DomUtil.create('span', 'ui-content unolabel', button);
				span.textContent = builder._cleanText(data.text);

				controls['label'] = span;
			} else {
				$(div).addClass('no-label');
			}

			let tooltip = builder._cleanText(data.tooltip) || builder._cleanText(data.text);
			if (data.command && (!tooltip || !tooltip.includes('('))) // Add shortcut to tooltip based on command
				tooltip = JSDialog.ShortcutsUtil.getTooltipLabel(tooltip, data.command);
			else if (tooltip)
				tooltip = JSDialog.ShortcutsUtil.localizeModifiers(tooltip);
			div.setAttribute('data-cooltip', tooltip);
			enabledTooltip = tooltip;

			// Set aria-pressed only if:
			// 1. A real toggle button
			const setAriaPressedForToggleBtn = (value) => {
				if (data.stateValue !== undefined || JSDialog.IsToggleButton(id, data.command, builder)) {
					button.setAttribute('aria-pressed', value);
				}
			};
			const selectFn = () => {
				window.L.DomUtil.addClass(button, 'selected');
				window.L.DomUtil.addClass(div, 'selected');
				setAriaPressedForToggleBtn(true);
			};

			const unSelectFn = () => {
				window.L.DomUtil.removeClass(button, 'selected');
				window.L.DomUtil.removeClass(div, 'selected');
				setAriaPressedForToggleBtn(false);
			};

			if (data.command) {
				// A button with a stateValue is selected while stateCommand has that
				// value, like the cell of the current slide's layout in a layout grid.
				const stateCommand = data.stateCommand || data.command;
				const updateFunction = () => {
					const items = builder.map['stateChangeHandler'];
					const state = items.getItemValue(stateCommand);
					const isOn = data.stateValue !== undefined
						? state === data.stateValue
						: state && state === 'true';

					if (isOn)
						selectFn();
					else
						unSelectFn();

					// Swap icon if stateIcons are provided
					if (data.stateIcons && buttonImage) {
						const iconName = isOn ? data.stateIcons.on : data.stateIcons.off;
						app.LOUtil.setImage(
							buttonImage,
							'lc_' + iconName + '.svg',
							builder.map,
						);
					}

					// Swap tooltip text when activeTooltip is set
					if (data.activeTooltip) {
						if (isOn) {
							div._wasActiveTooltip = true;
							div.setAttribute('data-cooltip', data.activeTooltip);
						} else if (div._wasActiveTooltip) {
							div._wasActiveTooltip = false;
							div.setAttribute('data-cooltip', enabledTooltip);
						}
					}
				};

				// A button can drop out of the layout based on command state
				// instead of just greying out:
				//   hideWhenDisabled - hide while its own command is disabled
				//   hideWhenEnabled  - hide while the named command is enabled
				// The Group/Ungroup pair uses this: Ungroup is hidden unless a
				// group is selected (hideWhenDisabled), while Group stays
				// visible (greyed when not applicable) and only hides once a
				// group is selected (hideWhenEnabled FormatUngroup).
				const updateVisibility = () => {
					if (!data.hideWhenDisabled && !data.hideWhenEnabled)
						return;
					const items = builder.map['stateChangeHandler'];
					let hide = false;
					if (data.hideWhenDisabled && items.getItemValue(data.command) === 'disabled')
						hide = true;
					if (data.hideWhenEnabled && items.getItemValue(data.hideWhenEnabled) === 'enabled')
						hide = true;
					div.classList.toggle('hidden', hide);
				};

				updateFunction();
				updateVisibility();
				setDisabled(data.enabled === false);

				// A button is built before it is put into the document. Once it has been in the
				// document and has left it again, the dialog, the dropdown or the widget that held
				// it is gone, and its listener is removed. A dialog is put into the document by a
				// layouting task, so the button is checked again after the queued tasks have run.
				let hasBeenInDocument = false;
				let isCheckQueued = false;
				const checkInDocument = () => {
					isCheckQueued = false;
					if (div.isConnected)
						hasBeenInDocument = true;
					else if (hasBeenInDocument)
						builder.map.off('commandstatechanged', onCommandStateChanged, this);
				};
				const queueCheckInDocument = () => {
					if (isCheckQueued)
						return;
					isCheckQueued = true;
					app.layoutingService.onDrain(checkInDocument);
				};
				const onCommandStateChanged = function(e) {
					if (div.isConnected)
						hasBeenInDocument = true;
					else if (hasBeenInDocument)
						queueCheckInDocument();

					if (e.commandName === data.command)
					{
						updateFunction();
						// in some cases we will get both property like state and disabled
						// to handle it we will set disable var based on INCOMING info (ex: .uno:ParaRightToLft)
						setDisabled(e.disabled || e.state == 'disabled' || (data.readOnlyDisabled && builder.map.isReadOnlyMode()));
						updateVisibility();
					}
					else if (data.hideWhenEnabled && e.commandName === data.hideWhenEnabled) {
						updateVisibility();
					}
					else if (data.stateCommand && e.commandName === data.stateCommand) {
						updateFunction();
					}
				};
				builder.map.on('commandstatechanged', onCommandStateChanged, this);
				queueCheckInDocument();
			}

			setDisabled(data.enabled === false);
			div.onSelect = selectFn;
			div.onUnSelect = unSelectFn;

			if (data.selected === true)
				selectFn();
		} else {
			var span = window.L.DomUtil.create('span', 'ui-content unolabel', div);
			span.textContent = builder._cleanText(data.text);
			controls['button'] = button;
			controls['label'] = span;
		}

		const opensSameDropdown = !!(options && options.opensSameDropdown) || JSDialog.IsDropdownButton(id, data.command);
		const isDialogButton = JSDialog.IsDialogButton(id, data.command);
		const hasPopUp = hasPopupRole || isDialogButton || opensSameDropdown;

		if (hasPopUp) {
			if (isDialogButton) {
				button.setAttribute('aria-haspopup', 'dialog');
			} else {
				button.setAttribute('aria-haspopup', true);
				button.setAttribute('aria-expanded', false);
			}
		}

		JSDialog.SetupA11yLabelForNonLabelableElement(button, data, builder);

		// for Accessibility : graphic elements are located within buttons, the img should receive an empty alt
		if (button.getAttribute('aria-label') || button.getAttribute('aria-labelledby')){ // if we already set the aria-label or aria-labelledby then do not go for image alt attr
			buttonImage.alt = '';
		}
		else if (buttonImage !== false) {
			if (data.aria)
				buttonImage.alt = data.aria.label;
			else
				buttonImage.alt = builder._cleanText(data.text);
		}

		const getAriaLabelGroupText = function(command) {
			if (JSDialog.IsToggleButton(id, command, builder))
				return _('Toggle dropdown');
			else if (JSDialog.IsDialogButton(id, command))
				return _('Dialog dropdown');
			else if (opensSameDropdown)
				return _('Dropdown');

			return _('Apply action dropdown');
		};

		var arrowbackground;
		if (shouldHaveArrowbackground) {
			$(div).addClass('has-dropdown');
			div.setAttribute('role', 'group');

			const a11yData = {
				id: id,
				type: data.type,
				aria: {
					label: getAriaLabelGroupText(data.command),
				},
			};
			JSDialog.AddAriaLabel(div, a11yData, builder);

			// shouldHaveArrowbackground is true when we have dropdown arrow or dropdown button
			// if main button and arrowbackground opens same dropdown then only arrowbackground should be div.
			// otherwise, it should be button always.
			const shouldArrowbackgroundButton = isSplitButton || !opensSameDropdown;
			if (shouldArrowbackgroundButton) {
				// Arrow should be a real button (user can interact with it)
				arrowbackground = window.L.DomUtil.create('button', 'arrowbackground', div);

				const buttonText = data.aria && data.aria.label ? data.aria.label : builder._cleanText(data.text);
				// TRANSLATORS: keep {name} as it is, untranslated: it is replaced with the name of the control
				const dropdownAriaLabelText = _('Open {name}').replace('{name}', buttonText);
				arrowbackground.setAttribute('aria-label', dropdownAriaLabelText);

				arrowbackground.setAttribute('aria-haspopup', true);
				arrowbackground.setAttribute('aria-expanded', false);
			} else {
				// Arrow is just decoration
				arrowbackground = window.L.DomUtil.create('div', 'arrowbackground', div);
				arrowbackground.setAttribute('aria-hidden', 'true');
				arrowbackground.tabIndex = '-1'; // arrow is just decorative
			}
			var unoarrow = window.L.DomUtil.create('span', 'unoarrow', arrowbackground);
			unoarrow.setAttribute('aria-hidden', 'true');
			controls['arrow'] = arrowbackground;

			if (!hasDropdownArrow && isDropdownButton) {
				// Attach 'click' event listeners for dropdown buttons only
				arrowbackground.addEventListener('click', function (event) {
					openToolBoxMenu(event);

					if (shouldArrowbackgroundButton) {
						arrowbackground.setAttribute('aria-expanded', 'true');
					} else {
						button.setAttribute('aria-expanded', 'true');
					}
				});

				const closemenuParentId = parentContainer.id;
				div.closeDropdown = function() {
					builder.callback('toolbox', 'closemenu',
						closemenuParentId ? {id: closemenuParentId} : parentContainer,
						data.command, builder);

					if (shouldArrowbackgroundButton) {
						arrowbackground.setAttribute('aria-expanded', 'false');
					} else {
						button.setAttribute('aria-expanded', 'false');
					}
				};
			}
			itemsToSyncWithContainer.push(arrowbackground);
		}

		JSDialog.SynchronizeDisabledState(div, itemsToSyncWithContainer);

		// _onDropDown only works for splitbutton or dropdown arrow button
		// for decorative button we need to manage it via click function and closeDropdown
		div._onDropDown = function(open) {
			// A menu of one entry gets no arrow, so the button itself owns the popup.
			if (opensSameDropdown || !arrowbackground)
				button.setAttribute('aria-expanded', open);
			else
				arrowbackground.setAttribute('aria-expanded', open);
		};

		var openToolBoxMenu = function(event) {
			if (!div.hasAttribute('disabled')) {
				builder.callback('toolbox', 'openmenu', parentContainer, data.command, builder);
				event.stopPropagation();
			}
		};

		var clickFunction = function (e) {
			if (builder.map.isLockedUser() && builder.map.isLockedItem(data)) {
				builder.map.openUnlockPopup(data.command);
				e.preventDefault();
				e.stopPropagation();
				return;
			}
			if (!div.hasAttribute('disabled')) {
				if (data.postmessage) {
					let isContextualButton = e.target.offsetParent.id === 'context-toolbar';
					const msgId = isContextualButton ? 'Clicked_ContextualButton' : 'Clicked_Button';
					builder.map.fire('postMessage', {msgId: msgId, args: {Id: data.id} });
				}
				else if (isRealUnoCommand && data.dropdown !== true)
					builder.callback('toolbutton', 'click', button, data.command, builder);
				else {
					builder.callback('toolbox', 'click', parentContainer, data.command, builder);
					button.setAttribute('aria-expanded', 'true');
				}
			}
			e.preventDefault();
			e.stopPropagation();
		};

		const hasLabel = !!controls.label;
		const hasExplicitTooltip = !!data.tooltip || !!data.disabledTooltip;
		const hasShortcut = JSDialog.ShortcutsUtil.hasShortcut(data.command);
		var mouseEnterFunction = window.touch.mouseOnly(function () {
			if (builder.map.tooltip)
				builder.map.tooltip.beginShow(div);
		});

		var mouseLeaveFunction = function () {
			if (builder.map.tooltip)
				builder.map.tooltip.beginHide();
		};

		$(controls.button).on('click', clickFunction);
		$(controls.label).on('click', clickFunction);
		if (data.doubleClickCommand) {
			var doubleClickHandler = function(e) {
				e.preventDefault();
				e.stopPropagation();
				if (div.hasAttribute('disabled')) return;
				builder.map.sendUnoCommand(data.doubleClickCommand, data.doubleClickCommandArgs);
			};
			$(controls.button).on('dblclick', doubleClickHandler);
			$(controls.label).on('dblclick', doubleClickHandler);
		}
		// We need a way to also handle the custom tooltip for any tool button like save in shortcut bar
		if (data.isCustomTooltip) {
			this._handleCustomTooltip(div, builder);
		}
		else if (!hasLabel || hasExplicitTooltip || hasShortcut) {
			$(div).on('mouseenter', mouseEnterFunction);
			$(div).on('mouseleave', mouseLeaveFunction);
		} else {
			div.removeAttribute('data-cooltip'); // We don't need a tooltip for this button
		}

		div.addEventListener('keydown', function(e) {
			switch (e.key) {
			case 'Escape':
				builder.map.focus();
				break;
			// A button whose container takes the focus, as in a grid of buttons, is pressed with
			// Enter or Space on the container. Elsewhere the focus is on the button itself, which
			// the browser presses.
			case 'Enter':
			case ' ':
				if (e.target === div)
					clickFunction(e);
				break;
			}
		});

		builder._preventDocumentLosingFocusOnClick(div);

		setDisabled(data.enabled === false);
		builder.map.hideRestrictedItems(data, controls['container'], controls['container']);
		builder.map.disableLockedItem(data, controls['container'], controls['container']);

		return controls;
	},

	_handleCustomTooltip: function(elem, builder) {
		// Prefer modelid, fallback to id if modelid is missing
		const lookupId = elem.getAttribute('modelid') || elem.id;
		switch (lookupId) {
			case 'save':
				$(elem).on('mouseenter', window.touch.mouseOnly(function() {
					if (builder.map.tooltip && !builder.map.tooltip.isPointerHeld())
						builder.map.tooltip.show(elem, builder.map.getLastModDateValue()); // Show the tooltip with the correct content
				}));

				$(elem).on('mouseleave', function() {
					if (builder.map.tooltip)
						builder.map.tooltip.hide(elem);
				});
		}
	},

	_divContainerHandler: function (parentContainer, data, builder) {
		if (!(data.children && data.children.length))
			return false;

		var divElem = window.L.DomUtil.create('div', builder.options.cssClass, parentContainer);
		if (data.style && data.style.length)
			window.L.DomUtil.addClass(divElem, data.style);
		for (var i = 0; i < data.children.length; ++i) {
			var entry = data.children[i];
			var handle = builder._controlHandlers[entry.type];
			if (handle) {
				handle(divElem, entry, builder);
			}
		}
		builder._setupHandlers(divElem, data.handlers);
		return false;
	},

	_colorSampleControl: function (parentContainer, data, builder) {
		var sampleSizeClass = 'color-sample-small';
		if (data.size === 'big')
			sampleSizeClass = 'color-sample-big';
		var colorSample = window.L.DomUtil.create('div', builder.options.cssClass + ' ' + sampleSizeClass, parentContainer);
		colorSample.id = data.id;
		colorSample.style.backgroundColor = data.color;
		colorSample.name = data.color.substring(1);

		if (data.size === 'big') {
			var selectionMarker = window.L.DomUtil.create('div', 'colors-container-tint-mark', colorSample);
			if (data.selected) {
				selectionMarker.style.visibility = 'visible';
			} else {
				selectionMarker.style.visibility = 'hidden';
			}
		} else if (data.selected && data.mark) {
			colorSample.appendChild(data.mark);
			window.L.DomUtil.addClass(colorSample, 'colors-container-selected-basic-color');
		}

		 builder._setupHandlers(colorSample, data.handlers);

		 return false;
	},

	_subMenuHandler: function(parentContainer, data, builder) {
		var title = data.text;
		builder._explorableMenu(parentContainer, title, data.children, builder, undefined, data.id);

		return false;
	},

	_menuItemHandler: function(parentContainer, data, builder) {
		var title = data.text;
		var cssClassHeader = 'ui-header';
		// separator
		if (title === '') {
			return false;
		}

		var id = data.id;
		if (id) {
			cssClassHeader += ' ui-header-' + id;
			var handler = builder._menuItemHandlers[id];
			if (handler) {
				handler(parentContainer, data, builder);
				return;
			}
		}

		var menuEntry = window.L.DomUtil.create('div', cssClassHeader + ' level-' + builder._currentDepth + ' ' + builder.options.cssClass + ' ui-widget', parentContainer);

		if (data.hyperlink) {
			menuEntry = window.L.DomUtil.create('a', 'context-menu-link', menuEntry);
			menuEntry.href = '#';
		}

		var icon = null;
		var commandName = data.iconCommand ? data.iconCommand :
			(data.command && data.command.startsWith('.uno:') ? data.command.substring('.uno:'.length) : data.id);
		if (commandName && commandName.length && app.LOUtil.existsIconForCommand(commandName, builder.map.getDocType())) {
			var iconName = builder._generateMenuIconName(commandName);
			var iconSpan = window.L.DomUtil.create('span', 'menu-entry-icon ' + iconName, menuEntry);
			iconName = app.LOUtil.getIconNameOfCommand(iconName, true);
			icon = window.L.DomUtil.create('img', '', iconSpan);
			app.LOUtil.setImage(icon, iconName, builder.map);
			icon.alt = '';
		} else if (data.icon) {
			// An entry whose command has no icon of its own, e.g. .uno:None or an extension
			// command, shows the icon that the entry names.
			var namedIconSpan = window.L.DomUtil.create('span', 'menu-entry-icon', menuEntry);
			icon = window.L.DomUtil.create('img', '', namedIconSpan);
			if (builder._isStringCloseToURL(data.icon))
				icon.src = data.icon;
			else
				app.LOUtil.setImage(icon, app.LOUtil.getIconNameOfIcon(data.icon), builder.map);
			icon.alt = '';
		}
		if (data.checked && data.checked === true) {
			window.L.DomUtil.addClass(menuEntry, 'menu-entry-checked');
		}

		var titleSpan = window.L.DomUtil.create('span', '', menuEntry);
		titleSpan.textContent = title;
		var paddingClass = icon ? 'menu-entry-with-icon flex-fullwidth' : 'menu-entry-no-icon';
		window.L.DomUtil.addClass(titleSpan, paddingClass);

		if (builder.wizard) {
			$(menuEntry).click(() => {
				if (window.insertionMobileWizard)
					app.dispatcher.dispatch('insertion_mobile_wizard');
				else if (window.mobileMenuWizard) {
					const menuState = document.getElementById('main-menu-state');
					if (menuState) menuState.click();
				}
				else if (window.contextMenuWizard) {
					window.contextMenuWizard = false;
					builder.map.fire('closemobilewizard');
				}

				// before close the wizard then execute the action
				if (data.executionType === 'action') {
					builder.map.menubar._executeAction(undefined, data);
				} else if (data.executionType === 'callback') {
					data.callback();
				} else if (!builder.map._clip || !builder.map._clip.filterExecCopyPaste(data.command)) {
					// Header / footer is already inserted.
					if ((data.command.startsWith('.uno:InsertPageHeader') ||
							 data.command.startsWith('.uno:InsertPageFooter')) &&
							data.checked && data.checked === true) {
						return;
					}
					builder.map.sendUnoCommand(data.command);
				}
			});
		} else {
			window.app.console.debug('Builder used outside of mobile wizard: please implement the click handler');
		}

		builder.map.hideRestrictedItems(data, menuEntry, menuEntry);
		builder.map.disableLockedItem(data, menuEntry, menuEntry);

		return false;
	},

	_insertTableMenuItem: function(parentContainer, data, builder) {
		var title = data.text;

		var content = window.L.DomUtil.create('div', 'inserttablecontrols');

		var rowsData = { min: 0, id: 'rows', text: '2', label: _('Rows') };
		var colsData = { min: 0, id: 'cols', text: '2', label: _('Columns') };

		var callbackFunction = function(objectType, eventType, object) {
			if (eventType == 'plus') {
				$(object).find('input').val(function(i, oldval) {
					return parseInt(oldval, 10) + 1;
				});
			} else if (eventType == 'minus') {
				$(object).find('input').val(function(i, oldval) {
					if (oldval > 0)
						return parseInt(oldval, 10) - 1;
					else
						return 0;
				});
			}
		};

		JSDialog.spinfieldControl(content, rowsData, builder, callbackFunction);
		JSDialog.spinfieldControl(content, colsData, builder, callbackFunction);

		var buttonData = { text: _('Insert Table') };
		JSDialog.pushButton(content, buttonData, builder, function() {
			var rowsCount = parseInt($('#rows > input.spinfield').get(0).value);
			var colsCount = parseInt($('#cols > input.spinfield').get(0).value);
			builder.map.sendUnoCommand('.uno:InsertTable?Columns=' + colsCount + '&Rows=' + rowsCount);
			builder.map.fire('closemobilewizard');
		});

		builder._explorableMenu(parentContainer, title, data.children, builder, content, data.id);
	},

	_getItemById: function(container, id) {
		const plainId = this._removeMenuId(id);
		// prefer the modelId first which is unique within single component, DOM id might be changed due to conflict
		let control = container.querySelector('[modelId=\'' + plainId + '\']');
		// A tab of a vertical tab control has the id of its page, which a widget
		// on a page can share: the Replace page of AutoCorrect has a Replace
		// button. Actions are for widgets, so prefer the one that is not a tab.
		if (!control)
			control = container.querySelector('[id=\'' + plainId + '\']:not(.ui-tab)');
		if (!control)
			control = container.querySelector('[id=\'' + plainId + '\']');
		return control;
	},

	// executes actions like changing the selection without rebuilding the widget
	//
	// container may be an element, or a function returning one. A caller
	// whose own container can be replaced before this runs (this is applied
	// on a deferred layouting task, not immediately) should pass a function,
	// so the container is read fresh here rather than a snapshot taken when
	// the action was queued. Applying it to a stale snapshot would silently
	// update a container already removed from the document, for example
	// dropping the on-demand render replies that populate a style gallery.
	executeAction: function(container, data) {
		app.layoutingService.appendLayoutingTask(() => {
			const target = typeof container === 'function' ? container() : container;
			if (!target)
				return;
			this.executeActionImpl(target, data);
		});
	},

	executeActionImpl: function(container, data) {
		// Decrement before control lookup: this balances the increment
		// in OnDemandRenderer's IntersectionObserver, which fires per
		// reply regardless of whether the original placeholder still
		// resolves to a control. Counting it here keeps the counter
		// honest when the target widget was destroyed/rebuilt while
		// the render_entry round-trip was in flight.
		if (data.action_type === 'rendered_entry' || data.action_type === 'rendered_combobox_entry') {
			const pendingKey = data.control_id + ':' + data.pos;
			if (app.pendingOnDemandRenderRequests.delete(pendingKey) && app.pendingOnDemandRenders > 0)
				app.pendingOnDemandRenders--;
			JSDialog.OnDemandRenderAnswered(pendingKey);
		}

		let control = this._getItemById(container, this._removeMenuId(data.control_id));
		if (!control && data.control)
			control = this._getItemById(container, this._removeMenuId(data.control.id));
		if (!control) {
			window.app.console.warn('executeAction: not found control with id: "' + data.control_id +
				'" to perform action: "' + data.action_type + '"');
			return;
		}

		console.assert(data.action_type);

		switch (data.action_type) {
		case 'grab_focus':
			if (typeof control.onFocus === 'function')
				control.onFocus();
			else
				control.focus();
			break;

		case 'updateeditengine':
			if (typeof control.onEditEngineUpdate === 'function')
				control.onEditEngineUpdate(data);
			else
				window.app.console.warn('widget "' + data.control_id + '" doesn\'t support "updateeditengine" action');
			break;
		case 'select':
			if (typeof control.onSelect === 'function')
				control.onSelect(parseInt(data.position));
			else
				window.app.console.warn('widget "' + data.control_id + '" doesn\'t support "select" action');
			break;

		case 'unselect':
			if (typeof control.onUnSelect === 'function')
				control.onUnSelect(parseInt(data.position));
			else
				window.app.console.warn('widget "' + data.control_id + '" doesn\'t support "unselect" action');
			break;

		case 'reedit_cell':
			if (typeof control.onReeditCell === 'function')
				control.onReeditCell(parseInt(data.row), parseInt(data.col));
			break;

		case 'show':
			$(control).removeClass('hidden');
			$(control).show();
			break;

		case 'hide':
			$(control).addClass('hidden');
			break;

		case 'enable':
			control.disabled = false;
			control.removeAttribute('disabled');
			break;

		case 'disable':
			control.setAttribute('disabled', 'true');
			control.disabled = true;
			break;

		case 'setValue':
			if (typeof control.onSetValue === 'function') {
				if (JSDialog._holdBackSpinFieldValue(control, data.value,
					() => { if (container.isConnected) this.executeActionImpl(container, data); }))
					break;
				control.onSetValue(data.value);
			} else
				window.app.console.warn('widget "' + data.control_id + '" doesn\'t support "setValue" action');
			break;

		case 'setText':
			if (typeof control.onSetText === 'function') {
				control.onSetText(data.text);
				break;
			}

			// eg. in mobile wizard input is inside spin button div
			var innerInput = control.querySelector('input');
			var isSpinField = innerInput && control.classList.contains('spinfieldcontainer');
			if (innerInput)
				control = innerInput;

			var currentText = this._cleanText(data.text);
			if (isSpinField && JSDialog._holdBackSpinFieldValue(control.parentElement, currentText,
				() => { if (container.isConnected) this.executeActionImpl(container, data); }))
				break;
			if (isSpinField)
				JSDialog._setSpinFieldValue(control, currentText);
			else
				control.value = currentText;
			if (data.selection) {
				var selection = data.selection.split(';');
				if (selection.length === 2) {
					var start = parseInt(selection[0]);
					var end = parseInt(selection[1]);

					if (start > end) {
						var tmp = start;
						start = end;
						end = tmp;
					}

					if (document.activeElement === control) // Safari/Gnome Web compatibility
						control.setSelectionRange(start, end);
				} else if (selection.length === 4) {
					var startPos = parseInt(selection[0]);
					var endPos = parseInt(selection[1]);
					var startPara = parseInt(selection[2]);
					var endPara = parseInt(selection[3]);
					var start = 0;
					var end = 0;

					var row = 0;
					for (;row < startPara; row++) {
						var found = currentText.indexOf('\n', start);
						if (found === -1)
							break;
						start = found + 1;
					}

					start += startPos;

					row = 0;
					for (;row < endPara; row++) {
						found = currentText.indexOf('\n', end);
						if (found === -1)
							break;
						end = found + 1;
					}

					end += endPos;

					if (start > end) {
						var tmp = start;
						start = end;
						end = tmp;
					}

					if (document.activeElement === control) // Safari/Gnome Web compatibility
						control.setSelectionRange(start, end);
				}
			}
			break;

		case 'rename':
			control.setAttribute('modelId', data.new_id);
			// A widget renamed before its first full update already carries the new id.
			if (control.id !== data.new_id)
				control.id = JSDialog.MakeIdUnique(data.new_id);
			break;

		case 'rendered_entry':
		case 'rendered_combobox_entry':
		{
			if (!this.rendersCache[control.id])
				this.rendersCache[control.id] = { persistent: false, images: [], dpiScale: window.devicePixelRatio };

			const oldImage = this.rendersCache[control.id].images[data.pos];
			if (oldImage === data.image) {
					app.console.debug('rendered_entry: "' + data.pos + '" for "' + control.id + '" - no change');
					break;
			}

			this.rendersCache[control.id].images[data.pos] = data.image;

			if (typeof control.updateRenders == 'function')
				control.updateRenders(data.pos);
			else
				app.console.error('widget "' + control.id + '" doesn\'t support custom entries');
		}
		break;

		case 'redraw':
			// A widget that applies the new state to its existing elements keeps them, along
			// with the focus.
			if (typeof control.onRedraw !== 'function' || !control.onRedraw(data.control))
				this._updateWidgetImpl(container, data.control, this.build);
			break;

		default:
			app.console.error('unknown action: "' + data.action_type + '" for "' + control.id + '"');
			break;
		}
	},

	_removeMenuId: function (rawId) {
		var elementId = typeof rawId === 'string' ? rawId : (rawId ? String(rawId) : rawId);
		var separatorPos = elementId ? elementId.indexOf(':') : 0; // delete menuId
		if (separatorPos > 0)
			elementId = elementId.substr(0, separatorPos);
		return elementId;
	},

	_updateWidgetImpl: function (container, data, buildFunc) {
		const elementId = this._removeMenuId(data.id);
		const control = this._getItemById(container, elementId);
		if (!control) {
			window.app.console.warn('jsdialogupdate: not found control with id: "' + elementId + '"');
			return;
		}

		var parent = control.parentNode;
		if (!parent)
			return;

		// Don't rebuild a tree view while inline cell editing is active;
		// the backend will send an up-to-date state after editend.
		if (control.querySelector('.ui-treeview-inline-edit'))
			return;

		// A slider whose thumb is held stays as it is, so the drag goes on; the value it is let
		// go at goes to the core with the release, and the core answers that one.
		if (control.matches('[data-thumb-held]') || control.querySelector('[data-thumb-held]'))
			return;

		// A spin field that was stepped further since the engine wrote this update keeps its newer
		// value, and takes the update later if the engine sends no other.
		if (control.classList.contains('spinfieldcontainer')
			&& JSDialog._holdBackSpinFieldValue(control, data.text,
				() => { if (container.isConnected) this._updateWidgetImpl(container, data, buildFunc); }))
			return;

		// Restore expander depth so heading levels are correct when
		// rebuilding a nested expander on-demand (see _expanderHandler).
		var savedExpanderDepth = this._expanderDepth;
		if (control.dataset && control.dataset.expanderDepth !== undefined) {
			this._expanderDepth = parseInt(control.dataset.expanderDepth);
		}

		var scrollTop = control.scrollTop;
		var scrollLeft = control.scrollLeft;
		var userHidden = control.classList.contains('user-hidden');
		var focusedElement = document.activeElement;
		var focusedElementInDialog = focusedElement ? container.querySelector('[id=\'' + focusedElement.id + '\']') : null;
		var focusedId = focusedElementInDialog ? focusedElementInDialog.id : null;

		// A text box inside the rebuilt widget that opted in (e.g. the series
		// name box in the chart Data Table headers) keeps the text typed so
		// far and its caret when the update races the user's typing.
		var keepValueInput = focusedElementInDialog
			&& focusedElementInDialog !== control
			&& control.contains(focusedElementInDialog)
			&& focusedElementInDialog.dataset
			&& focusedElementInDialog.dataset.keepValueOnRebuild !== undefined
			? focusedElementInDialog : null;
		var keptValue = keepValueInput ? keepValueInput.value : null;
		var keptSelectionStart = keepValueInput ? keepValueInput.selectionStart : null;
		var keptSelectionEnd = keepValueInput ? keepValueInput.selectionEnd : null;

		var temporaryParent = new DocumentFragment();

		// Preserve spinfield unit across rebuilds: if the old element stored
		// a unit and the incoming data does not carry one, inject it so the
		// rebuilt widget keeps showing the unit.
		if (!data.unit && control.dataset && control.dataset.unit)
			data.unit = control.dataset.unit;

		// Remove the id of the to-be-removed control, so JSDialog.MakeIdUnique() won't rename
		// data.id to something we can't find later.
		control.id = '';

		buildFunc.bind(this)(temporaryParent, [data], false);
		this._expanderDepth = savedExpanderDepth;
		var backupGridColSpan = control.style.gridColumn;
		var backupGridRowSpan = control.style.gridRow;
		var backupWidth = control.style.width;

		control.replaceWith(temporaryParent.firstChild)

		var newControl = container.querySelector('[id=\'' + elementId + '\']');
		if (newControl) {
			newControl.scrollTop = scrollTop;
			newControl.scrollLeft = scrollLeft;
			newControl.style.gridColumn = backupGridColSpan;
			newControl.style.gridRow = backupGridRowSpan;
			newControl.style.width = backupWidth;
			// Answers to the steps made before the rebuild can still arrive.
			if (control._inFlight)
				newControl._inFlight = control._inFlight;
			if (userHidden)
				window.L.DomUtil.addClass(newControl, 'user-hidden');

			// todo: is that needed? should be in widget impl?
			if (data.has_default === true && (data.type === 'pushbutton' || data.type === 'okbutton')) {
				const buttonNode = newControl.querySelector('button');
				if (buttonNode) {
					window.L.DomUtil.addClass(buttonNode, 'button');
					window.L.DomUtil.addClass(buttonNode, 'button-primary');
				}
			}
		}

		if (focusedId) {
			var found = container.querySelector('[id=\'' + focusedId + '\']');
			if (found) {
				found.focus();
				if (keepValueInput && found.tagName === 'INPUT' && found.value !== keptValue) {
					found.value = keptValue;
					found.setSelectionRange(keptSelectionStart, keptSelectionEnd);
				}
			} else {
				// Iconview builds its entries in a deferred layouting task, so
				// the element is not present yet here. Retry after those tasks
				// run to keep focus on the active item.
				app.layoutingService.appendLayoutingTask(function () {
					var deferred = container.querySelector('[id=\'' + focusedId + '\']');
					if (deferred)
						deferred.focus();
				});
			}
		}
	},

	// replaces widget in-place with new instance with updated data
	updateWidget: function (container, data) {
		app.layoutingService.appendLayoutingTask(() => {
			this._updateWidgetImpl(container, data, this.build);
		});
	},

	// Helper to compose the grid style for the row or column with span
	_composeGridStyle: function(pos, size) {
		let span, grid;
		if (size) {
			span = 'span ' + parseInt(size);
		}
		if (pos) {
			grid = parseInt(pos) + 1;
		}
		if (span) {
			if (grid) {
				return grid + ' / ' + span;
			}
			return span;
		}
		return grid;
	},

	// Helper to set the grid styles for the row and column with span
	_setGridStyles: function(control, data) {
		let gridColumn = this._composeGridStyle(data.left, data.width);
		if (gridColumn) {
			control.style.gridColumn = gridColumn;
		}

		let gridRow = this._composeGridStyle(data.top, data.height);
		if (gridRow) {
			control.style.gridRow = gridRow;
		}

		// The mobile wizard sizes widgets through CSS.
		if (data.hexpand && this.options.cssClass !== 'mobile-wizard') {
			control.style.width = '100%';
		}

		if (data.vexpand) {
			window.L.DomUtil.addClass(control, 'jsdialog-vexpand');
		}

		if (data.valign) {
			control.style.alignSelf = data.valign;
		}
	},

	postProcess: function(parent, data) {
		if (!parent || !data || !data.id || data.id === '')
			return;

		const control = this._getItemById(parent, data.id);
		if (data.visible === 'false' || data.visible === false) {
			if (control)
				window.L.DomUtil.addClass(control, 'hidden');
			else if (parent.id === data.id)
				window.L.DomUtil.addClass(parent, 'hidden');
		}

		if (control) {
			this._setGridStyles(control, data);

			// Per-node extra class(es) from the JSON. Distinct from the
			// builder-wide options.cssClass which goes on every widget root.
			if (data.cssClass)
				window.L.DomUtil.addClass(control, data.cssClass);

			if (data.tooltip) {
				control.setAttribute('data-cooltip', this._cleanText(data.tooltip));
				window.L.control.attachTooltipEventListener(control, this.map);
			}

			if (data.sizeGroupId)
				control.dataset.sizeGroupId = data.sizeGroupId;
		}

		// natural tab-order when using keyboard navigation
		if (control && !control.hasAttribute('tabIndex')
			&& control.querySelectorAll('[tabindex]').length === 0
			&& data.type !== 'container'
			&& data.type !== 'tabpage'
			&& data.type !== 'tabcontrol'
			&& data.type !== 'drawingarea'
			&& data.type !== 'customwidget'
			&& data.type !== 'grid'
			&& data.type !== 'image'
			&& data.type !== 'toolbox'
			&& data.type !== 'listbox'
			&& data.type !== 'combobox'
			&& data.type !== 'radiobutton'
			&& data.type !== 'checkbox'
			&& data.type !== 'spinfield'
			&& data.type !== 'metricfield'
			&& data.type !== 'formattedfield'
			&& data.type !== 'fixedtext'
			&& data.type !== 'frame'
			&& data.type !== 'expander'
			&& data.type !== 'panel'
			&& data.type !== 'buttonbox'
			&& data.type !== 'treelistbox'
			&& data.type !== 'time'
			&& data.type !== 'separator'
			&& data.type !== 'spacer'
			&& data.type !== 'edit'
			&& data.type !== 'deck'
			&& data.type !== 'pushbutton'
			&& data.type !== 'iconview'
			&& data.type !== 'iconviewlist'
			&& data.type !== 'overflowgroup'
			&& data.type !== 'formulabaredit'
			&& data.type !== 'htmlcontent'
			)
			control.setAttribute('tabIndex', '0');
	},

	// some widgets we want to modify / change
	isHyperlinkTarget: function (builder, data) {
		return data.type === 'combobox' && (data.id === 'target' || data.id === 'receiver');
	},

	requiresOverwriting: function(builder, data) {
		if (builder.isHyperlinkTarget(builder, data))
			return true;

		// Compatibility for older core versions (e.g. 25.04) where showlocation is a linkbutton
		if (data.id === 'showlocation' && data.type === 'linkbutton')
			return true;

		return false;
	},

	overwriteHandler: function(parentContainer, data, builder) {
		if (builder.isHyperlinkTarget(builder, data)) {
			// Replace combobox with edit
			var callback = function(value) {
				builder.callback('combobox', 'change', data, value, builder);
			};

			const result = builder._controlHandlers['edit'](parentContainer, data, builder, callback);

			// Keep what the combobox did on setText: leave the field alone while the user
			// types in it. The dialog's initial setText can be applied after typing started.
			const container = parentContainer.querySelector(':scope > [id=\'' + data.id + '\']');
			const input = container ? container.querySelector('input') : null;
			if (input) {
				container.onSetText = function (text) {
					if (input.ownerDocument.activeElement !== input)
						input.value = text;
				};
			}

			return result;
		} else if (data.id === 'showlocation' && data.type === 'linkbutton') {
			data.type = 'fixedtext';
			return builder._controlHandlers['fixedtext'](parentContainer, data, builder);
		}

		console.error('It seems widget doesn\'t require overwriting.');
	},

	// Set equal min-width on all widgets sharing a sizeGroupId (mirrors GTK size groups).
	// A widget on a tab page that is not the open one keeps its layout box (see
	// .ui-content.hidden in jsdialogs.css) and measures the same there as it does on
	// the open page, so every page gets its final widths here, and the tab page area
	// grows to fit the largest of them.
	equalizeSizeGroups: function(container) {
		var groups = {};
		container.querySelectorAll('[data-size-group-id]').forEach(function(el) {
			el.style.minWidth = '';
			var id = el.dataset.sizeGroupId;
			if (!groups[id])
				groups[id] = [];
			groups[id].push(el);
		});
		Object.keys(groups).forEach(function(id) {
			var els = groups[id];
			// width:max-content avoids measuring the grid-stretched column width. Each
			// widget's own width (e.g. 100% for a hexpand widget) is restored afterwards
			// rather than cleared, since that inline value can carry meaning of its own.
			var origWidths = els.map(function(el) { return el.style.width; });
			els.forEach(function(el) { el.style.width = 'max-content'; });
			var maxWidth = els.reduce(function(max, el) {
				return Math.max(max, el.getBoundingClientRect().width);
			}, 0);
			els.forEach(function(el, i) { el.style.width = origWidths[i]; });
			if (maxWidth > 0)
				els.forEach(function(el) { el.style.minWidth = maxWidth + 'px'; });
		});
	},

	build: function(parent, data, hasVerticalParent) {

		// TODO: check and probably remove additional containers
		if (hasVerticalParent === undefined) {
			parent = window.L.DomUtil.create('div', 'root-container ' + this.options.cssClass, parent);
			parent = window.L.DomUtil.create('div', 'vertical ' + this.options.cssClass, parent);
		}

		for (var childIndex in data) {
			var childData = data[childIndex];
			if (!childData)
				continue;

			var childType = childData.type;

			this._handleResponses(childData, this);

			var containerToInsert = parent;

			if (childData.dialogid) {
				containerToInsert.id = childData.dialogid;
				this.dialogId = childData.dialogid;
			}

			var isVertical = childData.vertical === 'true' || childData.vertical === true ? true : false;

			var processChildren = true;

			if ((childData.id === undefined || childData.id === '' || childData.id === null)
				&& (childType == 'checkbox' || childType == 'radiobutton')) {
				continue;
			}

			var hasManyChildren = childData.children && childData.children.length > 1;
			var isContainer = this.isContainerType(childData.type);
			if (hasManyChildren && isContainer) {
				var table = window.L.DomUtil.createWithId('div', childData.id, containerToInsert);

				if (childData.cargo && childData.cargo['custom-label']) {
					var label = window.L.DomUtil.create('label', '', table);
					label.textContent = childData.cargo['custom-label'];
					label.htmlFor = childData.cargo['custom-label-for'] + '-input';
					table.id = '';
					table = window.L.DomUtil.createWithId('div', childData.id, table);
				}

				$(table).addClass(this.options.cssClass);

				// Per-node extra class(es) from the JSON. Applied here as well as
				// in postProcess so id-less containers (not reachable by id
				// lookup) still get them.
				if (childData.cssClass)
					$(table).addClass(childData.cssClass);

				if (!isVertical || childData.spacing || childData.homogeneous)
					this._applyGridLayout(table, childData, isVertical);

				$(table).addClass('ui-grid-cell');

				// if 'table' has no id - postprocess won't work...
				this._setGridStyles(table, childData);

				var childObject = table;

				this.postProcess(containerToInsert, childData);
			} else {
				childObject = containerToInsert;
			}

			var handler = this._controlHandlers[childType];

			const savedTabControlDepth = this._tabControlDepth;
			if (childType === 'tabcontrol') {
				if (childData.tabControlDepth === undefined)
					childData.tabControlDepth = savedTabControlDepth;
				this._tabControlDepth = childData.tabControlDepth + 1;
			}

			if (handler) {
				if (this.requiresOverwriting(this, childData))
					processChildren = this.overwriteHandler(childObject, childData, this);
				else
					processChildren = handler(childObject, childData, this);
				this.postProcess(childObject, childData);
			} else
				window.app.console.warn('JSDialogBuilder: Unsupported control type: "' + childType + '"');

			if (processChildren && childData.children != undefined)
				this.build(childObject, childData.children, isVertical);
			else if (childData.visible && (childData.visible === false || childData.visible === 'false')) {
				$('#' + childData.id).addClass('hidden-from-event');
			}

			this._tabControlDepth = savedTabControlDepth;
		}
	}
});

window.L.Control.JSDialogBuilder.getMenuStructureForMobileWizard = function(menu, mainMenu, itemCommand) {
	if (itemCommand.indexOf('sep') >= 0)
		return null;

	// An entry with a visible callback is only offered while that callback returns true.
	if (typeof menu.visible === 'function' && !menu.visible())
		return null;

	var itemText = '';
	if (menu.name) {
		// An HTML name carries markup for the desktop menu widget. The mobile
		// wizard shows entry titles as plain text.
		itemText = menu.isHtmlName ? DocUtil.stripHTML(menu.name) : menu.name;
	}

	var itemType = 'submenu';
	var executionType = 'menu';
	if (mainMenu) {
		itemType = 'mainmenu';
		executionType = 'menu';
	} else if (menu.callback) {
		itemType = 'menuitem';
		executionType = 'callback';
	} else if (!menu.items) {
		itemType = 'menuitem';
		executionType = 'command';
	}

	var menuStructure = {
		type : itemType,
		enabled : true,
		text : itemText,
		executionType : executionType,
		children : []
	};
	if (itemCommand)
		menuStructure['command'] = itemCommand;
	if (menu.checked)
		menuStructure['checked'] = true;
	if (typeof menu._checked === 'function' && menu._checked())
		menuStructure['checked'] = true;
	if (menu.callback)
		menuStructure['callback'] = menu.callback;
	if (menu.isHtmlName)
		menuStructure['hyperlink'] = true;
	// The _image field holds the name of the command whose icon the entry shows.
	if (menu._image)
		menuStructure['iconCommand'] = menu._image;
	// The icon field holds an icon theme name such as 'lc_lightproof.svg', or the URL of an
	// image.
	if (menu.icon)
		menuStructure['icon'] = menu.icon;

	if (mainMenu) {
		for (var menuItem in menu) {
			var subItemCommand = menu[menuItem].command ? menu[menuItem].command : menuItem;
			var element = this.getMenuStructureForMobileWizard(menu[menuItem], false, subItemCommand);
			if (element)
				menuStructure['children'].push(element);
		}
	} else if (itemType == 'submenu') {
		for (menuItem in menu.items) {
			element = this.getMenuStructureForMobileWizard(menu.items[menuItem], false, menuItem);
			if (element)
				menuStructure['children'].push(element);
		}
		if (menu.command) {
			menuStructure.id = menu.command.substring(5).toLowerCase();
		}
	}

	return menuStructure;
};

window.L.control.jsDialogBuilder = function (options) {
	var builder = new window.L.Control.JSDialogBuilder(options);
	builder._setup(options);
	return builder;
};
