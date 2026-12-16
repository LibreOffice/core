/* global cy  require Cypress expect before beforeEach afterEach */

var helper = require('./helper');

// Make the sidebar visible by clicking on the corresponding toolbar item.
// We assume that the sidebar is hidden, when this method is called.

function showSidebar() {
	cy.log('>> showSidebar - start');

	cy.cGet('#sidebar').should('not.have.class', 'selected');
	cy.cGet('#sidebar-dock-wrapper').should('not.be.visible');
	cy.cGet('#sidebar').click();
	cy.cGet('#sidebar').should('have.class', 'selected');
	cy.cGet('#sidebar-dock-wrapper').should('be.visible').should('not.be.empty');

	cy.log('<< showSidebar - end');
}

// Hide the sidebar by clicking on the corresponding toolbar item.
// We assume that the sidebar is visible, when this method is called.
function hideSidebar() {
	cy.log('>> hideSidebar - start');

	cy.cGet('#sidebar').should('have.class', 'selected');
	cy.cGet('#sidebar-dock-wrapper').should('be.visible').should('not.be.empty');
	cy.cGet('#sidebar').click();
	cy.cGet('#sidebar').should('not.have.class', 'selected');
	cy.cGet('#sidebar-dock-wrapper').should('not.be.visible');

	cy.log('<< hideSidebar - end');
}

function hideSidebarImpress() {
	cy.log('>> hideSidebarImpress - start');

	cy.cGet('.unoModifyPage').should('have.class', 'selected');
	cy.cGet('#sidebar-dock-wrapper').should('be.visible').should('not.be.empty');
	cy.cGet('.unoModifyPage button').click();
	cy.cGet('.unoModifyPage').should('not.have.class', 'selected');
	cy.cGet('#sidebar-dock-wrapper').should('not.be.visible');

	cy.log('<< hideSidebarImpress - end');
}

function sidebarToggle() {
	cy.log('>> sidebarToggle');
	// for notebookbar
	cy.cGet('#optionscontainer [id^="SidebarDeck.PropertyDeck"] button').click();
}

// Ensure the sidebar dock is hidden, regardless of starting state.
function ensureSidebarHidden() {
	cy.log('>> ensureSidebarHidden');
	cy.cGet('#sidebar-dock-wrapper').then(function($dock) {
		if ($dock.is(':visible')) {
			cy.cGet('#optionscontainer [id^="SidebarDeck.PropertyDeck"] button').click();
		}
	});
	cy.cGet('#sidebar-dock-wrapper').should('not.be.visible');
	cy.log('<< ensureSidebarHidden - end');
}

// Ensure the sidebar dock is shown, regardless of starting state.
function ensureSidebarVisible() {
	cy.log('>> ensureSidebarVisible');
	cy.cGet('#sidebar-dock-wrapper').then(function($dock) {
		if (!$dock.is(':visible')) {
			cy.cGet('#optionscontainer [id^="SidebarDeck.PropertyDeck"] button').click();
		}
	});
	cy.cGet('#sidebar-dock-wrapper').should('be.visible').should('not.be.empty');
	cy.log('<< ensureSidebarVisible - end');
}

// Wait for the sidebar to reshow and grab focus to its first focusable
// element via the 'sidebarstealfocus' timer scheduled in
// Control.Sidebar.ts.
function assertSidebarStealsFocus(win) {
	cy.log('>> assertSidebarStealsFocus - start');

	cy.cGet('#sidebar-dock-wrapper').should('be.visible').then(function(sidebar) {
		// This first waitUntilLayoutingIsIdle ensures the sidebar
		// update task has run and registered the timer.
		helper.waitUntilLayoutingIsIdle(win);
		// Wait for that timer to complete
		helper.waitForTimers(win, 'sidebarstealfocus');
		// Wait until dispatched tasks get done
		helper.waitUntilLayoutingIsIdle(win);
		helper.containsFocusElement(sidebar[0], true);
	});

	cy.log('<< assertSidebarStealsFocus - end');
}

// Make the status bar visible if it's hidden at the moment.
// We use the menu option under 'View' menu to make it visible.
function showStatusBarIfHidden() {
	cy.log('>> showStatusBarIfHidden - start');

	cy.cGet('#toolbar-down')
		.then(function(statusbar) {
			if (!Cypress.dom.isVisible(statusbar[0])) {
				cy.get('#menu-view')
					.click();

				cy.get('#menu-showstatusbar')
					.click();
			}
		});

	cy.cGet('#toolbar-down').should('be.visible');

	cy.log('<< showStatusBarIfHidden - end');
}

// Select a color from colour palette widget used on top toolbar.
// Parameters:
// color - a hexadecimal color code without the '#' mark (e.g. 'FF011B')
function selectColorFromPalette(color) {
	cy.log('>> selectColorFromPalette - start');

	cy.cGet('.ui-color-picker').should('be.visible');
	// The picker also carries a custom and a recent row, and a colour picked
	// once shows up there too. The entry from the palette itself is the one to
	// click.
	cy.cGet('.ui-color-picker-palette .ui-color-picker-entry[value="' + color + '"]').click();
	cy.cGet('.ui-color-picker').should('not.exist');

	cy.log('<< selectColorFromPalette - end');
}

// Select an item from a listbox/combobox widget used on top toolbar.
// Parameters:
// item - item string, that we use a selector to find the right list item.
function selectFromListbox(item) {
	cy.log('>> selectFromListbox - start');

	cy.cGet('[id$="-dropdown"].modalpopup').should('be.visible');
	cy.cGet('[id$="-dropdown"].modalpopup').contains('span', item).click();
	cy.cGet('[id$="-dropdown"].modalpopup').should('not.exist');

	cy.log('<< selectFromListbox - end');
}

// Select an item from a JSDialog dropdown widget used on top toolbar.
// Parameters:
// item - item string, that we use a selector to find the right list item.
function selectFromJSDialogListbox(item, isImage) {
	cy.log('>> selectFromJSDialogListbox - start');

	cy.cGet('[id$="-dropdown"].modalpopup').should('be.visible');
	if (isImage) {
		cy.cGet('[id$="-dropdown"].modalpopup img[alt="' + item + '"]').should('be.visible').click();
	} else
		cy.cGet('[id$="-dropdown"].modalpopup').contains('span', item).click();

	cy.cGet('[id$="-dropdown"].modalpopup').should('not.exist');

	cy.log('<< selectFromJSDialogListbox - end');
}

// Make sure the right dialog is opened and then we close it.
// Used for tunneled dialogs. We don't interact with this dialogs
// now, because they are just images. We mostly just check that
// the dialog is open.
// Parameters:
// dialogTitle - a title string to make sure the right dialog was opened.
function checkDialogAndClose(dialogTitle) {
	cy.log('>> checkDialogAndClose - start');

	// Dialog is opened
	cy.cGet('.lokdialog_canvas').should('be.visible');
	cy.cGet('.ui-dialog-title').should('have.text', dialogTitle);

	// Close the dialog
	cy.cGet('body').type('{esc}');
	cy.cGet('.lokdialog_canvas').should('not.exist');

	cy.log('<< checkDialogAndClose - end');
}

// Checks wether the document has the given zoom level according to the status bar.
// Parameters:
// zoomLevel        the expected zoom level (e.g. '100' means 100%).
function shouldHaveZoomLevel(zoomLevel) {
	cy.log('>> shouldHaveZoomLevel - start');

	cy.cGet('#toolbar-down #zoom .unolabel').should('have.text', zoomLevel);

	cy.log('<< shouldHaveZoomLevel - end');
}

// Make the zoom related status bar items visible if they are hidden.
// The status bar can be long to not fit on the screen. We have a scroll
// item for navigation in this case.
function makeZoomItemsVisible() {
	cy.log('>> makeZoomItemsVisible - start');

	// Ensure the #zoomin element is visible
	cy.cGet('#toolbar-down #zoomin').should('be.visible');

	cy.log('<< makeZoomItemsVisible - end');
}

// Increase / decrease the zoom level using the status bar related items.
// Parameters:
// zoomIn - do a zoom in (e.g. increase zoom level) or zoom out.
function doZoom(zoomIn) {
	cy.log('>> doZoom - start');

	var prevZoom = '';
	cy.cGet('#toolbar-down #zoom .unolabel')
		.should(function(zoomLevel) {
			prevZoom = zoomLevel.text();
			expect(prevZoom).to.not.equal('');
		});

	// Force because sometimes the icons are scrolled off the screen to the right
	if (zoomIn) {
		cy.cGet('#toolbar-down #zoomin').click();
	} else {
		cy.cGet('#toolbar-down #zoomout').click();
	}

	cy.cGet('#toolbar-down #zoom .unolabel')
		.should(function(zoomLevel) {
			expect(zoomLevel.text()).to.not.equal(prevZoom);
		});

	cy.log('<< doZoom - end');
}

// Zoom in the document.
function zoomIn() {
	doZoom(true);
}

// Zoom out of the document.
function zoomOut() {
	doZoom(false);
}

// Similarly to zoomIn() and zoomOut() we can change the zoom level.
// However, in this case we can specify the exact zoom level.
// Parameters:
// zoomLevel - a number specifing the zoom level  (e.g. '100' means 100%).
//             See also the status bar's zoom level list for possible values.
function selectZoomLevel(zoomLevel, makeZoomVisible = true) {
	cy.log('>> selectZoomLevel - start');

	// Force because sometimes the icons are scrolled off the screen to the right
	if (makeZoomVisible)
		makeZoomItemsVisible();
	// A zoom end closes every drop-down, and a resize still pending from an earlier step
	// refits the zoom in Impress, so the layout settles before the drop-down opens.
	cy.getFrameWindow().then(function(win) {
		helper.processToIdle(win);
	});
	cy.cGet('#toolbar-down #zoom .arrowbackground').click();
	// wait for fade-in animation end
	cy.cGet('#zoom-dropdown').should('have.css', 'opacity', '1');
	cy.cGet('#zoom-dropdown').contains('.ui-combobox-entry', zoomLevel).click();
	shouldHaveZoomLevel(zoomLevel);

	cy.log('<< selectZoomLevel - end');
}

// Reset zoom level to 100%.
// WARN: doesn't work for writer, use fitWidthZoom for that.
function resetZoomLevel() {
	cy.log('>> resetZoomLevel - start');

	// Force because sometimes the icons are scrolled off the screen to the right
	cy.cGet('#toolbar-down #zoomreset').click();
	shouldHaveZoomLevel('100');

	cy.log('<< resetZoomLevel - end');
}

function fitWidthZoom(isWriter = true) {
	cy.log('>> fitWidthZoom - start');

	if (isWriter)
		cy.cGet('#toolbar-down #fitwidthzoom-writer').click();
	else
		cy.cGet('#toolbar-down #fitwidthzoom-impress').click();

	cy.log('<< fitWidthZoom - end');
}

function insertImage() {
	cy.log('>> insertImage - start');

	selectZoomLevel('50', false);

	const mode = Cypress.env('USER_INTERFACE');

	if (mode === 'notebookbar') {
		cy.cGet('#Insert-tab-label').click();
		cy.cGet('#Insert-container').then(function($container) {
			// A narrow window folds the Illustrations group, so open it first.
			if ($container.find('[modelId="overflow-button-insert-illustrations"]:visible').length)
				openOverflowGroup('overflow-button-insert-illustrations');
		});
		cy.cGet('.unoInsertGraphic').filter(':visible').click();
	} else {
		cy.cGet('#toolbar-up .unoInsertGraphic').filter(':visible').click();
	}

	cy.cGet('#insertgraphic[type=file]').attachFile('/desktop/writer/image_to_insert.png');
	cy.cGet('#document-container svg g').should('exist');

	cy.log('<< insertImage - end');
}

// Insert a QR code that holds the given text, with the button on the Insert tab of the
// notebookbar.
function insertQrCode(win, text) {
	cy.log('>> insertQrCode - start');

	selectNotebookbarTab('Insert');
	getNbItem('InsertQrCode', 'Insert').should('not.have.attr', 'disabled');
	getNbIcon('InsertQrCode', 'Insert').click();

	cy.cGet('.ui-dialog[role="dialog"]:not(.snackbar) textarea').should('be.visible');
	helper.processToIdle(win);
	cy.cGet('.ui-dialog[role="dialog"]:not(.snackbar) textarea').type('{selectall}{backspace}' + text);
	helper.processToIdle(win);
	cy.cGet('.ui-dialog[role="dialog"]:not(.snackbar) #ok').click();
	cy.cGet('.ui-dialog[role="dialog"]:not(.snackbar)').should('not.exist');
	helper.processToIdle(win);

	cy.log('<< insertQrCode - end');
}

// Open the context menu on the selected shape, and the dialog that edits the QR code from
// there.
function openQrCodeEditDialog() {
	cy.log('>> openQrCodeEditDialog - start');

	helper.getShapeSVGCenter().then(function(center) {
		cy.cGet('#document-canvas').rightclick(center.x, center.y);
	});
	helper.getContextMenuItem('Edit Barcode...').click();
	cy.cGet('.ui-dialog[role="dialog"]:not(.snackbar) textarea').should('be.visible');

	cy.log('<< openQrCodeEditDialog - end');
}

function insertVideo() {
	cy.log('>> insertVideo - start');

	selectZoomLevel('50', false);

	cy.cGet('#Insert-tab-label').click();
	cy.cGet('#Insert-container .inline.insertmultimedia').click();

	cy.cGet('#insertmultimedia[type=file]').attachFile(
		'/desktop/impress/video_to_insert.mp4'
	);
	// The inserted video is selected and gets its player: inside an SVG when the slides are
	// drawn from tiles, in a media player section when they are drawn from vectors.
	cy.cGet('#document-container video').should('exist');

	cy.log('<< insertVideo - end');
}

function deleteImage() {
	cy.log('>> deleteImage - start');

	helper.typeIntoDocument('{del}');
	cy.cGet('#document-container svg g').should('not.exist');

	cy.log('<< deleteImage - end');
}

function closeNavigatorSidebar () {
	cy.cGet('.close-navigation-button').click();
}

// Flips one Interface Settings toggle of a document type in the Options dialog and saves it.
// The toggle has to be in the state given by wasChecked before the flip.
function toggleInterfaceSetting(docType, setting, wasChecked) {
	cy.log('>> toggleInterfaceSetting - start');

	var settingsBody = function() {
		return cy.cframe()
			.find('.iframe-settings-modal')
			.its('0.contentDocument').should('exist')
			.its('body').should('not.be.empty')
			.then(cy.wrap);
	};

	cy.getFrameWindow().then(function(win) {
		win.app.map.settings.showSettingsDialog('browser-setting');
	});
	cy.cGet('.iframe-settings-wrap').should('be.visible');

	// The dialog opens on the Calc tab. Wait for that, otherwise its own click on that tab
	// replaces the tab picked below.
	settingsBody().find('#bs-tab-spreadsheet.active').should('exist');
	settingsBody().find('#bs-tab-' + docType).click();

	// The switch draws over its input, which hides the input from a plain click.
	settingsBody()
		.find('#' + docType + '-' + setting + '-input')
		.should(wasChecked ? 'be.checked' : 'not.be.checked')
		.click({ force: true });

	cy.cGet('#iframe-settings-save').click();
	cy.cGet('.iframe-settings-wrap').should('not.exist');

	cy.log('<< toggleInterfaceSetting - end');
}

function insertComment(text = 'some text0', save = true) {
	cy.log('>> insertComment - start');

	cy.getFrameWindow().then(function(win) {
		return helper.processToIdle(win);
	});

	var mode = Cypress.env('USER_INTERFACE');
	if (mode === 'notebookbar') {
		cy.cGet('body').invoke('attr', 'data-docType').then(function(docType) {
			if (docType === 'spreadsheet') {
				cy.getFrameWindow().then(function(win) {
					win.app.map.insertComment();
				});
			} else {
				cy.cGet('#Insert-tab-label').then(function($tab) {
					if (!$tab.hasClass('selected'))
						cy.wrap($tab).click();
				});
				cy.cGet('#Insert .unoInsertAnnotation').click();
			}
		});
	} else {
		cy.cGet('#menu-insert').click();
		cy.cGet('#menu-insertcomment').click();
	}

	// Wait for the annotation to be created
	cy.cGet('.cool-annotation').last({log: false}).find('#annotation-modify-textarea-new').should('exist');
	// Wait for core to process and layouting to settle so the textarea has its final ID
	cy.getFrameWindow().then(function(win) {
		return helper.processToIdle(win);
	});

	// Use class selector since processToIdle may have caused the textarea ID to change from 'new' to a number
	cy.cGet('.cool-annotation').last({log: false}).find('.modify-annotation .cool-annotation-textarea').should('not.have.attr','disabled');
	cy.cGet('.cool-annotation').last({log: false}).find('.modify-annotation .cool-annotation-textarea').type(text);
	// Check that comment exists
	cy.cGet('.cool-annotation').last({log: false}).find('.cool-annotation-textarea').should('contain',text);

	if (save) {
		cy.cGet('.cool-annotation').last({log: false}).find('[value="Save"]').click();
		cy.cGet('.cool-annotation').last({log: false}).find('.modify-annotation').should('not.be.visible');
		cy.cGet('.cool-annotation').last({log: false}).find('.cool-annotation-content').should('contain',text);
		// Comments can be automatically hidden after save in some cases,
		// so we can't check that the final content is visible
		// cy.cGet('.cool-annotation').last({log: false}).find('.cool-annotation-content').should('be.visible');

		// Wait for the animation to stop
		cy.cGet('.cool-annotation').last({log: false}).invoke('attr','style').should('not.contain','transition');
		cy.getFrameWindow().then(function(win) {
			return helper.processToIdle(win);
		});
	} else {
		cy.cGet('.cool-annotation').last({log: false}).find('.cool-annotation-content').should('not.be.visible');
		cy.cGet('.cool-annotation').last({log: false}).find('.modify-annotation').should('be.visible');
	}

	cy.log('<< insertComment - end');
}


function toggleComments(resolved = false) {
	cy.log('>> toggleComments - start');

	// Both comments buttons decide which way to toggle from the engine's answer
	// to the previous toggle, so the click is made once the engine has answered
	// everything so far.
	cy.getFrameWindow().then(function(win) {
		return helper.processToIdle(win);
	});

	var mode = Cypress.env('USER_INTERFACE');
	if (mode === 'notebookbar') {
		cy.cGet('#Review-tab-label').click();
		if (resolved) {
			// A click is acted on only while the item holding the icon carries no
			// disabled attribute, and the engine takes that attribute away again
			// once it is done with the document. Wait for that, so the click is
			// not dropped without a trace.
			getNbItem('ShowResolvedAnnotations', 'Review').should('not.have.attr', 'disabled');
			// The engine's answer to this click sets the checked state, so the state
			// changing shows that the toggle was applied.
			getNbCheckbox('ShowResolvedAnnotations', 'Review').then(function($input) {
				var wasChecked = $input.is(':checked');
				getNbCheckbox('ShowResolvedAnnotations', 'Review').click();
				getNbCheckbox('ShowResolvedAnnotations', 'Review')
					.should(wasChecked ? 'not.be.checked' : 'be.checked');
			});
		}
		else cy.cGet('#showannotations-input').click();
		// to avoid notebookbar collapse in subsequent calls to toggleComments.
		cy.cGet('#Home-tab-label').click();
	} else {
		cy.cGet('#menu-view').click();
		if (resolved) cy.cGet('#menu-showresolved').click();
		else cy.cGet('#menu-showannotations').click();
	}

	cy.log('>> toggleComments - end');
}

function switchUIToNotebookbar() {
	cy.log('>> switchUIToNotebookbar - start');

	// Helpers read this flag while the test body is still queueing commands, to
	// pick the classic or the notebookbar path. The switch below runs before any
	// of those queued commands, so notebookbar is the right value for them now.
	Cypress.env('USER_INTERFACE', 'notebookbar');

	cy.window().then(win => {
		var userInterfaceMode = win['0'].userInterfaceMode;
		if (userInterfaceMode !== 'notebookbar') {
			cy.cGet('#menu-view').click();
			cy.cGet('#menu-toggleuimode').click();
		}
	});

	cy.log('<< switchUIToNotebookbar - end');
}

function switchUIToCompact() {
	cy.log('>> switchUIToCompact - start');

	cy.window().then(win => {
		var userInterfaceMode = win['0'].userInterfaceMode;
		if (userInterfaceMode === 'notebookbar') {
			cy.cGet('#View-tab-label').click();
			getNbIcon('toggleuimode', 'View').click();
			// Wait for the compact toolbar to load
			cy.cGet('#toolbar-up').should('be.visible');
			// Core resends the status bar state after the switch. Wait for
			// that to settle before the caller uses the classic UI.
			cy.getFrameWindow().then(function(frameWindow) {
				return helper.processToIdle(frameWindow);
			});
		}
	});

	cy.log('<< switchUIToCompact - end');
}

function actionOnSelector(name, func) {
	cy.task('getSelectors', {
		mode: Cypress.env('USER_INTERFACE'),
		name: name,
	}).then((selector) => {
		func(selector);
	});
}

//type represent horizontal/vertical scrollbar
//arr : In both cypress GUI and CLI the scrollposition are slightly different
//so we are passing both in array and assert using oneOf
function assertScrollbarPosition(type, lowerBound, upperBound) {
	cy.log('>> assertScrollbarPosition - start');

	cy.cGet('#test-div-' + type + '-scrollbar')
		.should(function($item) {
			const x = parseInt($item.text());
			expect(x).to.be.within(lowerBound, upperBound);
		});

	cy.log('<< assertScrollbarPosition - end');
}

function pressKey(n, key) {
	cy.log('>> pressKey - start');

	for (let i=0; i<n; i++) {
		helper.typeIntoDocument('{' + key + '}');
	}

	cy.log('<< pressKey - end');
}

function openReadOnlyFile(filePath) {
	cy.log('>> openReadOnlyFile - start');

	var newFilePath = helper.setupDocument(filePath);
	// Skip document checks because sidebar does not appear
	helper.loadDocument(filePath, true, false, undefined, 'vector=false');

	//check doc is loaded
	cy.cGet('.leaflet-canvas-container canvas');

	helper.isCanvasWhite(false);

	cy.cGet('#PermissionMode').should('be.visible').should('have.text', ' Read-only ');

	cy.log('<< openReadOnlyFile - end');
	return newFilePath;
}

function checkAccessibilityEnabledToBe(state) {
	cy.log('>> checkAccessibilityEnabledToBe - start');

	cy.window().then(win => {
		cy.log('check accessibility enabled to be: ' + state);
		var isAccessibilityEnabledAtServerLevel = win['0'].enableAccessibility;
		// expect(isAccessibilityEnabledAtServerLevel).to.eq(true);
		if (isAccessibilityEnabledAtServerLevel) {
			var userInterfaceMode = win['0'].userInterfaceMode;
			if (userInterfaceMode === 'notebookbar') {
				if (state) {
					cy.cGet('#togglea11ystate').should('have.class', 'selected');
				} else {
					cy.cGet('#togglea11ystate').should('not.have.class', 'selected');
				}
			} else {
				cy.cGet('#menu-tools').click();
				if (state) {
					cy.cGet('#menu-togglea11ystate a').should('have.class', 'lo-menu-item-checked');
				} else {
					cy.cGet('#menu-togglea11ystate a').should('not.have.class', 'lo-menu-item-checked');
				}
				cy.cGet('div.clipboard').type('{esc}', {force: true});
			}
			cy.cGet('div.clipboard').then((clipboard) => {
				expect(clipboard.get(0)._hasAccessibilitySupport()).to.eq(state);
			});
		} else {
			cy.log('accessibility disabled at server level');
		}
	});

	cy.log('<< checkAccessibilityEnabledToBe - end');
}

function setAccessibilityState(enable) {
	cy.log('>> setAccessibilityState - start');

	cy.window().then(win => {
		cy.log('set accessibility state to: ' + enable);
		var a11yEnabled = win['0'].enableAccessibility;
		if (a11yEnabled) {
			var userInterfaceMode = win['0'].userInterfaceMode;
			if (userInterfaceMode === 'notebookbar') {
				cy.cGet('#Help-tab-label').click();
				cy.cGet('#togglea11ystate').then((button) => {
					var currentState = button.hasClass('selected');
					if (currentState !== enable) {
						button.click();
						cy.log('accessibility state changed: ' + enable);
					} else {
						cy.log('accessibility already in requested state: ' + enable);
					}
				});
			} else  {
				cy.cGet('#menu-tools').click();
				cy.cGet('#menu-togglea11ystate a').then((item) => {
					var currentState = item.hasClass('lo-menu-item-checked');
					if (currentState !== enable) {
						cy.cGet('#menu-togglea11ystate').click();
						cy.log('accessibility state changed: ' + enable);
					} else {
						cy.log('accessibility already in requested state: ' + enable);
					}
				});
			}
			cy.cGet('div.clipboard').then((clipboard) => {
				expect(clipboard.get(0)._hasAccessibilitySupport()).to.eq(enable);
			});
		} else {
			cy.log('accessibility disabled at server level');
		}
	});

	cy.log('<< setAccessibilityState - end');
}

// Scroll through the scroll section, the path a wheel and a scrollbar drag take,
// so a test scroll gets the same view bookkeeping a real one does.
function scrollVerticalAsUser(win, offset) {
	win.app.sectionContainer
		.getSectionWithName(win.app.CSections.Scroll.name)
		.scrollVerticalWithOffset(offset);
}

function scrollWriterDocumentToTop() {
	// A large negative view-space delta clamps to the top; the horizontal
	// position (page centering) is preserved.
	cy.getFrameWindow()
		.then(function(win) {
			scrollVerticalAsUser(win, -100000);
		});
	assertScrollbarPosition('vertical', 0, 10);
}

function scrollViewDown(win) {
	cy.then(function() {
		scrollVerticalAsUser(win, 4000);
	});
}

function assertVisiblePage(min, max, allPages) {
	const expectedArray = [];

	if (min === max) {
		expectedArray.push('Page ' + min + ' of ' + allPages);
	} else {
		expectedArray.push('Page ' + min + ' of ' + allPages);
		expectedArray.push('Pages ' + min + ' and ' + max + ' of ' + allPages);
		expectedArray.push('Page ' + max + ' of ' + allPages);
	}

	cy.cGet('#StatePageNumber').invoke('text').should('be.oneOf', expectedArray);
}

/// get icon for given uno command from classic toolbar
function getCompactIcon(unoCommand) {
	return cy.cGet('#toolbar-up .uno' + unoCommand + ':visible');
}

/// get icon for given uno command from notebookbar
function getNbIcon(unoCommand, tabName) {
	return cy.cGet((tabName ? '#' + tabName + '-container' : '') + '.notebookbar  .uno' + unoCommand + ' > button.unobutton:visible');
}

// Get the notebookbar item that holds the icon for the given uno command.
//
// A click on the icon is acted on while this item carries no disabled attribute,
// and the icon inside it takes that attribute one layouting task after the item
// does. So this item, not the icon, is what tells whether a click is going to be
// acted on.
function getNbItem(unoCommand, tabName) {
	return cy.cGet((tabName ? '#' + tabName + '-container' : '') + '.notebookbar  .uno' + unoCommand + ':visible');
}

/// get the input of a notebookbar checkbox for the given uno command
function getNbCheckbox(unoCommand, tabName) {
	return cy.cGet((tabName ? '#' + tabName + '-container' : '') + '.notebookbar  .uno' + unoCommand + ':visible input.ui-checkbox-input');
}

// Bring a notebookbar tab's icons on screen.
//
// The click is made only while the tab's icons are away, which covers all three
// starting points: another tab is up, this tab is up but the strip is collapsed, and
// this tab is already showing. Clicking the label of the tab that is already up
// collapses the strip instead of doing nothing, so an unconditional click hides the
// icons the caller is asking for.
function selectNotebookbarTab(tabName) {
	cy.log('>> selectNotebookbarTab - start');

	cy.cGet('body').then(function($body) {
		if (!$body.find('#' + tabName + '-container:visible').length)
			cy.cGet('#' + tabName + '-tab-label').click();
	});

	cy.cGet('#' + tabName + '-container').should('be.visible');

	cy.log('<< selectNotebookbarTab - end');
}

/// get icon arrow for given uno command from classic toolbar to open the dropdown
function getCompactIconArrow(unoCommand) {
	return cy.cGet('#toolbar-up .uno' + unoCommand + ' > .arrowbackground:visible');
}

/// get icon arrow for given uno command from notebookbar to open the dropdown
function getNbIconArrow(unoCommand, tabName) {
	return cy.cGet((tabName ? '#' + tabName + '-container' : '') + '.notebookbar  .uno' + unoCommand + ' > .arrowbackground:visible');
}

/// get gropdown element for menu with given id
function getDropdown(dropdownId) {
	return cy.cGet('[id^="' + dropdownId + '"].modalpopup');
}

/// the entries of the menu popup that is open, in the order it shows them
function getOpenMenuEntries() {
	return cy.cGet('.modalpopup [role="listbox"] [role="option"]:visible');
}

/// a widget is addressed by the id it was declared with, kept in modelId; its
/// DOM id carries a counter over the whole notebookbar
function widgetButtonSelector(modelId) {
	return '[modelId="' + modelId + '"] button';
}

/// get the button of the widget declared with the given id
function getWidgetButton(modelId) {
	return cy.cGet(widgetButtonSelector(modelId));
}

/// whether that button is on screen - a folded overflow group hides its own
function isWidgetButtonShown(win, modelId) {
	const button = win.document.querySelector(widgetButtonSelector(modelId));
	return !!button && button.checkVisibility();
}

/// open the popup of a folded overflow group, which holds the buttons the group hides
function openOverflowGroup(overflowId) {
	getWidgetButton(overflowId).filter(':visible').click();
}

/// click the button of a widget declared in an overflow group - a folded group shows its
/// buttons only in the popup that its own overflow button opens
function clickWidgetButtonInOverflowGroup(win, modelId, overflowId) {
	// The fold decision runs again after layout and resize changes, so wait until it settles.
	helper.processToIdle(win);
	cy.then(function() {
		if (isWidgetButtonShown(win, modelId)) return;
		getWidgetButton(overflowId).click();
	});
	getWidgetButton(modelId).filter(':visible').click();
}

// A menu button of a notebookbar tab whose menu has several entries and no
// state on any of them, so its popup opens with nothing to focus by id.
// Returns { id, overflow } or null, read from the model the client built.
function findStatelessMenuButton(win, tabName) {
	const definitions = win.JSDialog.MenuDefinitions;
	// The wrapper exposes getFullJSON; getTabsJSON sits on the impl it holds.
	const model = win.app.map.uiManager.notebookbar.getFullJSON();

	function findPage(node) {
		if (!node) return null;
		if (node.type === 'tabpage')
			return node.name === tabName ? node : null;

		let page = null;
		(node.children || []).forEach(function (child) {
			page = page || findPage(child);
		});
		return page;
	}

	function isStateless(entries) {
		return !!entries && entries.length > 1 && entries.every(function (entry) {
			return entry.type === undefined && entry.items === undefined &&
				entry.checked === undefined && entry.selected === undefined &&
				entry.statusCommand === undefined;
		});
	}

	let found = null;

	function walk(node, overflow) {
		if (!node || found) return;

		if (node.type === 'overflowgroup') overflow = 'overflow-button-' + node.id;

		// A menu button declares itself as '<widget id>:<menu id>'.
		if (node.type === 'menubutton' && typeof node.id === 'string' &&
			node.id.indexOf(':') > 0) {
			const parts = node.id.split(':');
			if (isStateless(definitions.get(parts[1])))
				found = { id: parts[0], overflow: overflow };
		}

		(node.children || []).forEach(function (child) {
			walk(child, overflow);
		});
	}

	walk(findPage(model), null);
	return found;
}

// Ask core for the current undo depth with a commandvalues round-trip,
// answered from the live undo manager. The reply is a bare number, for
// example "commandvalues: 3".
function getUndoCount(win) {
	var spy;
	var ownSpy = false;
	var baseline = 0;
	var result = { count: 0 };

	cy.then(function() {
		if (win.app.socket._onMessage.restore) {
			spy = win.app.socket._onMessage;
		} else {
			spy = Cypress.sinon.spy(win.app.socket, '_onMessage');
			ownSpy = true;
		}
		baseline = spy.callCount;
		win.app.socket.sendMessage('commandvalues command=.uno:UndoCount');
	});

	cy.wrap(null).should(function() {
		var reply = spy.getCalls().slice(baseline).reverse().find(function(call) {
			var textMsg = call.args && call.args[0] && call.args[0].textMsg;
			return textMsg && /^commandvalues:\s*\d+\s*$/.test(textMsg);
		});
		expect(reply, '.uno:UndoCount reply').to.exist;
		result.count = parseInt(reply.args[0].textMsg.replace('commandvalues:', '').trim(), 10);
	});

	return cy.then(function() {
		if (ownSpy && spy && spy.restore)
			spy.restore();
		return result.count;
	});
}

// Undo every change, undoing as many steps as core reports on the stack.
// A step can still land on the stack while the earlier ones are being
// undone, for example from a click whose change reached core late, so the
// count is read again after undoing and the round is repeated until it
// reports zero.
function undoAll() {
	cy.log('>> undoAll - start');

	function undoWhilePending(win, attemptsLeft) {
		getUndoCount(win).then(function(count) {
			if (count === 0)
				return;

			expect(attemptsLeft, 'rounds left to empty the undo stack').to.be.greaterThan(0);

			for (var i = 0; i < count; i++)
				win.app.map.sendUnoCommand('.uno:Undo');
			helper.processToIdle(win);

			undoWhilePending(win, attemptsLeft - 1);
		});
	}

	cy.getFrameWindow().then(function(win) {
		helper.processToIdle(win);
		undoWhilePending(win, 3);
	});

	// Every step has been undone, so the undo stack is empty. Core answers for
	// this, which keeps the check working whichever toolbar the test uses.
	cy.getFrameWindow().then(function(win) {
		getUndoCount(win).then(function(count) {
			expect(count, 'undo steps left').to.equal(0);
		});
	});

	cy.log('<< undoAll - end');
}

// Close every dialog left on screen, innermost first, and confirm the screen is
// clear afterwards.
function closeAnyOpenDialogs() {
	cy.log('>> closeAnyOpenDialogs - start');

	cy.cGet('body').then(function($body) {
		var closeButtons = $body.find('.jsdialog-window .ui-dialog-titlebar-close');
		for (var i = closeButtons.length - 1; i >= 0; i--) {
			cy.wrap(closeButtons[i]).click({force: true});
		}
	});

	// A popup or a dropdown has no titlebar close button, so the application's
	// own close-everything event takes care of whatever is left.
	cy.getFrameWindow().then(function(win) {
		win.app.map.fire('closealldialogs');
	});

	cy.cGet('.jsdialog-window:not(.ui-overflow-group-popup):not(.snackbar)').should('not.exist');

	// An overlay covers what is under it, so a click in the next test lands on
	// the overlay instead of the element the test asked for.
	cy.cGet('.jsdialog-overlay').should('not.exist');

	cy.log('<< closeAnyOpenDialogs - end');
}

// Loads the test document once for a whole spec file and gives each test the
// document as it was loaded. Register it at the top of a describe that turns
// test isolation off:
//
//	describe(['tagdesktop'], 'My tests', { testIsolation: false }, function() {
//		desktopHelper.shareDocumentAcrossTests('writer/top_toolbar.odt', { notebookbar: true });
//
//		it('...', function() { ... });
//	});
//
// filePath: test document path, for example 'writer/top_toolbar.odt'
// options.notebookbar: true to switch the user interface to the notebookbar
// options.viewport: [width, height] of the browser window, for specs whose tests
//   need a particular size; left alone when this is not given
// options.caretToDocumentStart: true to put the caret back at the start of the
//   document before each test, for tests that count cursor movements from there
// options.setup: function that prepares the loaded document for the whole file,
//   such as a zoom level or a toolbar mode, run after each load
//
// Tests that share a document run in file order, and each one starts from the
// state the previous ones left in the parts that undo does not reach: the user
// interface, the caret, and the scroll position. A test that needs a control in
// its untouched state belongs before the tests that change it.
//
// A retried test starts on an empty page, so it loads the document again and
// runs options.setup on it.
function shareDocumentAcrossTests(filePath, options) {
	var settings = options || {};

	function setViewport() {
		if (settings.viewport) {
			cy.viewport(settings.viewport[0], settings.viewport[1]);
		}
	}

	function loadDocument() {
		setViewport();
		helper.setupAndLoadDocument(filePath, false, false, undefined, 'vector=false');

		if (settings.notebookbar) {
			switchUIToNotebookbar();
		}

		if (settings.setup) {
			settings.setup();
		}
	}

	before(function() {
		loadDocument();
	});

	beforeEach(function() {
		if (this.currentTest._currentRetry > 0) {
			loadDocument();
		}

		// Cypress restores the configured viewport before every test, so the
		// size the tests were written for is set again here.
		setViewport();

		// The copy results land in this container, so every test starts with
		// it empty.
		cy.cGet('#copy-paste-container').invoke('html', '');

		if (settings.caretToDocumentStart) {
			helper.typeIntoDocument('{ctrl}{home}');
		}
	});

	// The run stops at the first failure, so a test that passed is the one
	// with formatting to hand back.
	afterEach(function() {
		if (this.currentTest.state === 'passed') {
			closeAnyOpenDialogs();

			// Escape closes a dropdown or leaves cell edit mode, which puts the
			// document itself in front of the undo that follows.
			helper.typeIntoDocument('{esc}');
			undoAll();
		}
	});
}

// Opens the backstage, the File view that covers the document. A browser run has no backstage
// unless the integration asks for one, so the view is built here, as the app builds it.
function openBackstage() {
	cy.log('>> openBackstage - start');

	cy.getFrameWindow().then(function (win) {
		if (!win.app.map.backstageView)
			win.app.map.backstageView = new win.L.Control.BackstageView(win.app.map);
		win.app.map.backstageView.show();
	});
	cy.cGet('.backstage-view').should('be.visible');
	cy.cGet('.backstage-view').should(function (backstage) {
		expect(backstage[0].contains(backstage[0].ownerDocument.activeElement),
			'the focus is in the backstage').to.be.true;
	});

	cy.log('<< openBackstage - end');
}

module.exports.showSidebar = showSidebar;
module.exports.hideSidebar = hideSidebar;
module.exports.hideSidebarImpress = hideSidebarImpress;
module.exports.showStatusBarIfHidden = showStatusBarIfHidden;
module.exports.selectColorFromPalette = selectColorFromPalette;
module.exports.selectFromListbox = selectFromListbox;
module.exports.selectFromJSDialogListbox = selectFromJSDialogListbox;
module.exports.checkDialogAndClose = checkDialogAndClose;
module.exports.makeZoomItemsVisible = makeZoomItemsVisible;
module.exports.zoomIn = zoomIn;
module.exports.zoomOut = zoomOut;
module.exports.shouldHaveZoomLevel = shouldHaveZoomLevel;
module.exports.selectZoomLevel = selectZoomLevel;
module.exports.resetZoomLevel = resetZoomLevel;
module.exports.fitWidthZoom = fitWidthZoom;
module.exports.insertImage = insertImage;
module.exports.insertQrCode = insertQrCode;
module.exports.openQrCodeEditDialog = openQrCodeEditDialog;
module.exports.insertVideo = insertVideo;
module.exports.deleteImage = deleteImage;
module.exports.insertComment = insertComment;
module.exports.toggleComments = toggleComments;
module.exports.actionOnSelector = actionOnSelector;
module.exports.assertScrollbarPosition = assertScrollbarPosition;
module.exports.pressKey = pressKey;
module.exports.openReadOnlyFile = openReadOnlyFile;
module.exports.switchUIToNotebookbar = switchUIToNotebookbar;
module.exports.switchUIToCompact = switchUIToCompact;
module.exports.checkAccessibilityEnabledToBe = checkAccessibilityEnabledToBe;
module.exports.setAccessibilityState = setAccessibilityState;
module.exports.scrollWriterDocumentToTop = scrollWriterDocumentToTop;
module.exports.scrollViewDown = scrollViewDown;
module.exports.assertVisiblePage = assertVisiblePage;
module.exports.closeNavigatorSidebar = closeNavigatorSidebar;
module.exports.toggleInterfaceSetting = toggleInterfaceSetting;
module.exports.sidebarToggle = sidebarToggle;
module.exports.ensureSidebarHidden = ensureSidebarHidden;
module.exports.ensureSidebarVisible = ensureSidebarVisible;
module.exports.assertSidebarStealsFocus = assertSidebarStealsFocus;
module.exports.getCompactIcon = getCompactIcon;
module.exports.getNbIcon = getNbIcon;
module.exports.getNbItem = getNbItem;
module.exports.getNbCheckbox = getNbCheckbox;
module.exports.selectNotebookbarTab = selectNotebookbarTab;
module.exports.getCompactIconArrow = getCompactIconArrow;
module.exports.getNbIconArrow = getNbIconArrow;
module.exports.getDropdown = getDropdown;
module.exports.getOpenMenuEntries = getOpenMenuEntries;
module.exports.getWidgetButton = getWidgetButton;
module.exports.isWidgetButtonShown = isWidgetButtonShown;
module.exports.clickWidgetButtonInOverflowGroup = clickWidgetButtonInOverflowGroup;
module.exports.openOverflowGroup = openOverflowGroup;
module.exports.findStatelessMenuButton = findStatelessMenuButton;
module.exports.getUndoCount = getUndoCount;
module.exports.undoAll = undoAll;
module.exports.closeAnyOpenDialogs = closeAnyOpenDialogs;
module.exports.shareDocumentAcrossTests = shareDocumentAcrossTests;
module.exports.openBackstage = openBackstage;
