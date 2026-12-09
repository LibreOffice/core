/* -*- js-indent-level: 8 -*- */
/*
	This class is used for managing the accessibility keys of notebookbar control.
*/

/* global JSDialog app NotebookbarAccessibilityDefinitions _ */

/*
	This class relies on following id convention (example for "Home" tab):
		* Tab button id: "Home-etc..."
		* Tab content container id: "Home-container"
*/
var NotebookbarAccessibility = function() {

	this.initialized = false;

	this.activeTabPointers = {
		id: '',
		contentList: [],
		infoBoxList: []
	},

	this.definitions = new NotebookbarAccessibilityDefinitions();
	this.tabInfoList = null; // This is to be fetched from NotebookbarAccessibilityDefinitions class at initialization.
	this.combination = null;
	this.filteredItem = null;
	this.state = 0; // 0: User needs to select a tab. 1: User needs to either select an access key of tab content, or navigate by arrow keys.

	this.infoBoxAnchors = [];
	this.infoBoxScrollParents = [];
	this.onInfoBoxScroll = null;

	this.getScrollParent = function(element) {
		for (let node = element.parentElement; node; node = node.parentElement) {
			const overflow = window.getComputedStyle(node).overflowY;
			if (node.scrollHeight > node.clientHeight &&
				(overflow === 'auto' || overflow === 'scroll'))
				return node;
		}
		return null;
	};

	this.placeInfoBox = function(entry) {
		const rectangle = entry.anchor.getBoundingClientRect();
		const clip = entry.scrollParent ?
			entry.scrollParent.getBoundingClientRect() : null;

		entry.box.classList.toggle('scrolled_out', !!clip &&
			(rectangle.top < clip.top || rectangle.top > clip.bottom));
		entry.box.style.top =
			(entry.anchorTop ? rectangle.top : rectangle.bottom - 5) + 'px';
		entry.box.style.left = rectangle.left + 'px';
	};

	this.repositionInfoBoxes = function() {
		for (let i = 0; i < this.infoBoxAnchors.length; i++)
			this.placeInfoBox(this.infoBoxAnchors[i]);
	};

	this.listenToInfoBoxScroll = function(scrollParent) {
		if (!scrollParent || this.infoBoxScrollParents.indexOf(scrollParent) !== -1)
			return;

		if (!this.onInfoBoxScroll)
			this.onInfoBoxScroll = this.repositionInfoBoxes.bind(this);

		this.infoBoxScrollParents.push(scrollParent);
		scrollParent.addEventListener('scroll', this.onInfoBoxScroll);
	};

	this.addInfoBox = function(anchorElement, definition) {
		var visible = anchorElement.id.replace('-button', '');
		visible = document.querySelector('[id^="' + visible + '"]');

		if (visible)
			visible = visible.style.display !== 'none';

		if (!visible)
			return null;

		const infoBox = document.createElement('div');
		infoBox.classList.add('accessibility-info-box');
		infoBox.textContent = anchorElement.accessKey;
		document.body.appendChild(infoBox);

		const entry = {
			box: infoBox,
			anchor: anchorElement,
			anchorTop: !!(definition && definition.anchorTop),
			scrollParent: this.getScrollParent(anchorElement)
		};

		this.infoBoxAnchors.push(entry);
		this.placeInfoBox(entry);
		this.listenToInfoBoxScroll(entry.scrollParent);

		return infoBox;
	};

	this.setupAcceleratorsForCurrentTab = function(id) {
		if (id === undefined)
			id = this.activeTabPointers.id;

		this.removeAllInfoBoxes();

		// The content list is first built when Alt is pressed, while the target
		// tab may still be hidden. A hidden tab's overflow groups are never
		// folded, so the snapshot lists each group's child items. Selecting the
		// tab then folds the groups that do not fit, hiding those children inside
		// collapsed popups. Rebuild the list now that the tab is active so it
		// reflects the settled overflow layout: a folded group contributes one
		// shortcut on its visible overflow button instead of children that are no
		// longer on screen.
		this.tabInfoList = this.definitions.getDefinitions();

		this.activeTabPointers.id = id;
		this.activeTabPointers.contentList = this.tabInfoList[id].contentList;
		this.activeTabPointers.infoBoxList = [];

		for (var i = 0; i < this.activeTabPointers.contentList.length; i++) {
			var element = document.querySelector('[id^="' + this.activeTabPointers.contentList[i].id + '"]');
			if (element && element.offsetParent !== null) {
				element.accessKey = this.activeTabPointers.contentList[i].combination;
				this.activeTabPointers.infoBoxList.push(
					this.addInfoBox(element, this.activeTabPointers.contentList[i]));
			}
			else if(!element) // element is null
				console.warn('NotebookbarAccessibility: Element with id ' + this.activeTabPointers.contentList[i].id + ' doesn\'t exist.');
		}
	};

	/*
		We want to show the accelerator info boxes if no JSDialog is open.
		When a JSDialog is open, we will underline the accelerator keys of the dialog.
	*/
	this.mayShowAcceleratorInfoBoxes = false;
	this.onDocumentKeyDown = function(event) {
		if (app.map && app.map.backstageView && app.map.backstageView.isOpen && app.map.backstageView.isOpen())
			return;

		if (this.initialized && event.keyCode === 18) // Alt
			this.mayShowAcceleratorInfoBoxes = true;
		else if (event.keyCode !== 16) // Alt+Shift alone still shows the info boxes; Alt+F12 is a shortcut
			this.mayShowAcceleratorInfoBoxes = false;
	};

	// A mouse press while Alt is held makes it an Alt+mouse action, like Alt-drag, so releasing
	// Alt afterwards does not show the info boxes.
	this.onDocumentMouseDown = function() {
		this.mayShowAcceleratorInfoBoxes = false;
	};

	this.onDocumentKeyUp = function(event) {
		if (document.body.dataset.userinterfacemode !== 'notebookbar')
			return;

		if (app.map && app.map.backstageView && app.map.backstageView.isOpen && app.map.backstageView.isOpen())
			return;

		if (this.initialized) {
			if (app.map && app.map.jsdialog && app.map.jsdialog.hasDialogOpened()) {
				if (event.keyCode === 18)
					document.body.classList.remove('activate-underlines');
			}
			else if (this.mayShowAcceleratorInfoBoxes && event.keyCode === 18) { // Alt
				this.resetState();
				this.setTabDescription(this.getCurrentSelectedTab());
				this.addTabAccelerators();
				this.accessibilityInputElement.focus();
			}
			else if (event.keyCode === 16) // ShiftLeft.
				return; // Ignore shift key.
			else {
				this.resetState();
			}
		}
	};

	this.onInputFocus = function() {
		this.addTabFocus();
		document.body.classList.add('activate-info-boxes');
	};

	this.onInputBlur = function() {
		document.body.classList.remove('activate-info-boxes');
		this.removeFocusFromTab();
		this.resetState();
	};

	this.isAllFilteredOut = function() {
		var count = document.querySelectorAll('.accessibility-info-box:not(.filtered_out)');
		count = count.length;
		return count === 0;
	};

	this.filterOutNonMatchingInfoBoxes = function() {
		var keyList = document.getElementsByClassName('accessibility-info-box');

		for (var i = 0; i < keyList.length; i++)
			keyList[i].classList.remove('filtered_out');

		if (this.combination !== null) {
			for (var i = 0; i < keyList.length; i++) {
				if (!keyList[i].textContent.startsWith(this.combination))
					keyList[i].classList.add('filtered_out');
			}
		}
	};

	this.checkTabAccelerators = function() {
		for (var tabId in this.tabInfoList) {
			if (Object.prototype.hasOwnProperty.call(this.tabInfoList, tabId)) {
				var element = this.findDefinitionElement(tabId, this.tabInfoList[tabId]);
				if (element && !element.classList.contains('hidden')) {
					if (this.tabInfoList[tabId].combination === this.combination) {
						this.filteredItem = this.tabInfoList[tabId];
						this.filteredItem.id = tabId;
						break;
					}
				}
			}
		}
	};

	this.checkContentAccelerators = function() {
		for (var i = 0; i < this.activeTabPointers.contentList.length; i++) {
			var item = this.activeTabPointers.contentList[i];
			if (this.combination === item.combination) {
				this.filteredItem = this.activeTabPointers.contentList[i];
				break;
			}
		}
	};

	this.checkCombinationAgainstAcccelerators = function() {
		this.filteredItem = null;

		if (this.state === 0)
			this.checkTabAccelerators();
		else if (this.state === 1)
			this.checkContentAccelerators();
	};

	this.clickOnFilteredItem = function() {
		var itemWasClicked = false;

		if (this.filteredItem !== null) {
			var element = this.findDefinitionElement(this.filteredItem.id, this.filteredItem);
			if (element) {
				// menu button & overflow button - prioritize dropdown arrow
				var dropdownArrow = element.querySelector('.arrowbackground');
				if (dropdownArrow) {
					element = dropdownArrow;
				}

				if (this.state === 0) {
					const listbox = element.tagName === 'SELECT' ? element : element.querySelector('select');
					if (listbox) {
						this.setTabItemDescription(element);
						this.accessibilityInputElement.blur();
						listbox.focus();
						// HTMLSelectElement.showPicker() is new in Chromium 121
						if (typeof listbox.showPicker === 'function')
							listbox.showPicker();
						this.filteredItem = null;
						return true;
					}

					if (this.filteredItem.focusOnly) {
						const target = element.querySelector('.ui-iconview-entry[tabindex="0"]')
							|| JSDialog.FindFocusableWithin(element, 'next')
							|| element;
						// The blur handler resets the accelerator state.
						this.accessibilityInputElement.blur();
						target.focus();
						this.filteredItem = null;
						return true;
					}

					this.removeFocusFromTab();
					element.click();
					var isFileTabForBackstage = (element.id === 'File-tab-label' || element.id === 'File') && window.detect(window.features.backstage);
					if (isFileTabForBackstage || (app.map && app.map.backstageView && app.map.backstageView.isOpen && app.map.backstageView.isOpen())) {
						this.accessibilityInputElement.blur();
						this.resetState();
						this.filteredItem = null;
						return true;
					}
					this.addTabFocus();
					this.setupAcceleratorsForCurrentTab(element.id);
					this.combination = null;
					this.accessibilityInputElement.value = '';
					this.setTabDescription(element);
					this.accessibilityInputElement.focus();
					this.state = 1;
				}
				else if (this.state === 1) {
					itemWasClicked = true;
					var selectTarget = element.tagName === 'SELECT' ? element : element.querySelector('select');
					if (selectTarget) {
						this.setTabItemDescription(element);
						selectTarget.focus();
						if (typeof selectTarget.showPicker === 'function')
							selectTarget.showPicker();
					} else {
						var clickTarget = element.querySelector('button.unobutton') || element;
						const doFocusToMap = this.filteredItem && this.filteredItem.focusBack === true;
						// Blur the offscreen role="tablist" input first so the screen reader doesn't enumerate the notebookbar tabs on focus-out.
						// The blur handler (onInputBlur) clears aria-description with resetState(). So, no need to clear it again here.
						this.accessibilityInputElement.blur();
						clickTarget.click();
						if (doFocusToMap)
							this.focusToMap();
					}
				}
			}
			this.filteredItem = null;
		}
		else
			this.focusToMap();

		return itemWasClicked;
	};

	this.addTabFocus = function() {
		var element = this.getCurrentSelectedTab();
		if (element) {
			element.classList.add('add-focus-to-tab');
		}
	};

	this.removeFocusFromTab = function() {
		var element = this.getCurrentSelectedTab();
		if (element) {
			element.classList.remove('add-focus-to-tab');
		}
	};

	this.focusToMap = function () {
		app.map.focus();
		this.mayShowAcceleratorInfoBoxes = false;
		this.removeFocusFromTab();
	};

	this.getCurrentSelectedTab = function() {
		return document.querySelector('button.ui-tab.notebookbar.selected');
	};

	this.setTabDescription = function(tabElem) {
		var tabDescr = tabElem ? _('{0} tab selected').replace('{0}', tabElem.textContent) : '';
		this.accessibilityInputElement.setAttribute('aria-description', tabDescr);
	};

	this.setTabItemDescription = function(element) {
		var descr = '';
		if (element) {
			var button = element.hasAttribute('alt') ? element : element.querySelector('button[alt]');
			if (button) {
				descr = button.getAttribute('alt');
			}
		}
		this.accessibilityInputElement.setAttribute('aria-description', descr);
	};

	this.getCurrentSelectedTabPage = function() {
		return document.querySelector('div.ui-content.level-0.notebookbar:not(.hidden)');
	};

	this.resetState = function() {
		this.removeAllInfoBoxes();
		this.state = 0;
		this.accessibilityInputElement.value = '';
		this.accessibilityInputElement.setAttribute('aria-description', '');
		this.combination = null;
		this.mayShowAcceleratorInfoBoxes = false;
		this.filteredItem = null;
		for (var i = 0; i < this.activeTabPointers.contentList.length; i++) {
			const found = document.querySelector('[id^="' + this.activeTabPointers.contentList[i].id + '"]');
			if (found)
				found.removeAttribute('accesskey');
			else
				console.warn('Accessibility - no element with id:' + this.activeTabPointers.contentList[i].id);
		}
	};

	this.onInputKeyDown = function(event) {
		if (event.ctrlKey) {
			this.resetState();
			return;
		}

		if (event.key === 'Tab' && !event.shiftKey) {
			const currentSelectedTabPage = this.getCurrentSelectedTabPage();
			const firstSelectableElement = currentSelectedTabPage ?
				JSDialog.FindFocusableElement(currentSelectedTabPage, 'next') : null;
			if (firstSelectableElement) {
				event.preventDefault();
				firstSelectableElement.focus();
			}
		}
	};

	this.onInputKeyUp = function(event) {
		var key = event.key.toUpperCase();
		event.preventDefault();
		event.stopPropagation();

		if (key === 'ESCAPE' || key === 'ALT') {
			if (this.combination === null)
				this.focusToMap();
			else {
				this.resetState();
			}
		}
		else if (event.keyCode === 16) // ShiftLeft.
			return; // Ignore shift key.
		else if (key === 'ARROWUP') {
			// Try to set focus on tab button.
			this.removeFocusFromTab();
			var currentSelectedTabButton = this.getCurrentSelectedTab();
			currentSelectedTabButton.focus();
		}
		else if (key === 'ARROWDOWN') {
			// Try to set focus on the first button of the tab content.
			var currentSelectedTabPage = this.getCurrentSelectedTabPage();
			var firstSelectableElement = JSDialog.FindFocusableElement(currentSelectedTabPage,'next');
			if (firstSelectableElement)
				firstSelectableElement.focus();
		}
		else if (key === 'ARROWRIGHT') {
			this.getNextTab('right');
		}
		else if (key === 'ARROWLEFT') {
			this.getNextTab('left');
		}
		else {
			if (this.combination === null) {
				this.combination = key;
				this.checkCombinationAgainstAcccelerators();
				this.filterOutNonMatchingInfoBoxes();
			}
			else {
				this.combination += key;
				this.checkCombinationAgainstAcccelerators();
				this.filterOutNonMatchingInfoBoxes();
			}
			// If item was clicked - don't focus the map to keep focus on dropdowns
			if (this.filteredItem !== null && this.clickOnFilteredItem())
				return;
			// So we checked the pressed key against available combinations. If there is no match, focus back to map.
			if (this.isAllFilteredOut() === true)
				this.focusToMap();
		}
	};

	this.getNextTab = function(move) {
		var currentSelectedTab = this.getCurrentSelectedTab();
		var isLeftMovement = move === 'left'? true : false;
		var tab = isLeftMovement ? currentSelectedTab.previousElementSibling : currentSelectedTab.nextElementSibling;
		if (!tab) {
			var tabs = document.querySelectorAll('.ui-tab.notebookbar:not(.hidden)');
			tab = isLeftMovement ? tabs[tabs.length - 1] : tabs[0];
		}
		while (tab) {
			if (!tab.classList.contains('hidden')) {
				// Found the next element without the "hidden" class
				break;
			}
			tab = isLeftMovement ? tab.previousElementSibling : tab.nextElementSibling;
		}
		this.removeFocusFromTab();
		tab.click();
		tab.focus();
	};

	this.removeAllInfoBoxes = function() {
		var infoBoxes = document.getElementsByClassName('accessibility-info-box');
		for (var i = infoBoxes.length - 1; i > -1; i--) {
			document.body.removeChild(infoBoxes[i]);
		}

		for (let i = 0; i < this.infoBoxScrollParents.length; i++)
			this.infoBoxScrollParents[i].removeEventListener('scroll', this.onInfoBoxScroll);

		this.infoBoxScrollParents = [];
		this.infoBoxAnchors = [];
	};

	/// Toolitems carry a counter after their id, so they are found by prefix.
	this.findDefinitionElement = function(id, definition) {
		if (definition && definition.exactId)
			return document.querySelector('[id="' + id + '"]');
		return document.querySelector('[id^="' + id + '"]');
	};

	this.addTabAccelerators = function() {
		// Remove all info boxes first.
		this.removeAllInfoBoxes();
		this.tabInfoList = this.definitions.getDefinitions();
		for (var tabId in this.tabInfoList) {
			if (Object.prototype.hasOwnProperty.call(this.tabInfoList, tabId)) {
				var element = this.findDefinitionElement(tabId, this.tabInfoList[tabId]);
				if (element && element.offsetParent !== null) {
					element.accessKey = this.tabInfoList[tabId].combination;
					this.addInfoBox(element, this.tabInfoList[tabId]);
				}
			}
		}
	};

	// The tab definitions, computed on first use. A failure leaves the list
	// empty, so that the next use tries again.
	this.ensureTabInfoList = function() {
		if (!this.tabInfoList) {
			try {
				this.tabInfoList = this.definitions.getDefinitions();
			} catch (e) {
				console.warn('NotebookbarAccessibility: cannot get the definitions.', e);
				this.tabInfoList = null;
			}
		}
		return this.tabInfoList;
	};

	// Alt on a notebookbar tab returns focus to the document. Delegated (and in the
	// capture phase) so that rebuilding the notebookbar does not drop it.
	this.initTabListeners = function() {
		if (this._tabListenerAttached)
			return;
		this._tabListenerAttached = true;

		document.addEventListener('keydown', function(event) {
			if (event.key !== 'Alt' || !this.ensureTabInfoList())
				return;

			for (var tabId in this.tabInfoList) {
				if (!Object.prototype.hasOwnProperty.call(this.tabInfoList, tabId))
					continue;
				var element = this.findDefinitionElement(tabId, this.tabInfoList[tabId]);
				if (element && element.contains(event.target)) {
					// focus back to document
					this.focusToMap();
					return;
				}
			}
		}.bind(this), true);
	};

	this.initAccessibilityInputElement = function() {
		// Create an input element for catching the events and prevent document from catching them.
		this.accessibilityInputElement = document.createElement('input');
		// type = 'submit' prevents the screen reader to report something like: "editable blank",
		// when <alt> is pressed, since at start the input field is empty and obviously editable;
		// note that an input element with type 'submit' still receives keyboard events
		this.accessibilityInputElement.type = 'submit';
		// role = 'tablist' prevents the screen reader to report "Submit button" when <alt> is pressed
		// screen reader uses to report 'tablist' role as 'tab control'
		this.accessibilityInputElement.setAttribute('role', 'tablist');
		this.accessibilityInputElement.style.width = this.accessibilityInputElement.style.height = '0';
		this.accessibilityInputElement.id = 'accessibilityInputElement';
		this.accessibilityInputElement.onfocus = this.onInputFocus.bind(this);
		this.accessibilityInputElement.onblur = this.onInputBlur.bind(this);
		this.accessibilityInputElement.onkeyup = this.onInputKeyUp.bind(this);
		this.accessibilityInputElement.onkeydown = this.onInputKeyDown.bind(this);
		this.accessibilityInputElement.autocomplete = 'off';

		var container = document.createElement('div');
		container.style.width = container.style.height = '0';
		container.style.overflow = 'hidden';
		container.appendChild(this.accessibilityInputElement);

		document.body.insertBefore(container, document.body.firstChild);
	};

	this.initialize = function() {
		if (!window.mode.isDesktop() || this.initialized)
			return;

		if (document.body.dataset.userinterfacemode !== 'notebookbar')
			return;

		// Every path that shows the notebookbar calls this once the mode is
		// 'notebookbar'. Nothing below needs the notebookbar to be built yet.
		this.initAccessibilityInputElement();
		this.initTabListeners();
		// Readers expect the definitions once initialized.
		this.ensureTabInfoList();
		this.initialized = true;
	};
};

app.definitions.NotebookbarAccessibility = NotebookbarAccessibility;

app.UI.notebookbarAccessibility = new app.definitions.NotebookbarAccessibility();
