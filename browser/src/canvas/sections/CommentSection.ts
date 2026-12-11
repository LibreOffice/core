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
/* See CanvasSectionContainer.ts for explanations. */

declare var Autolinker: any;
declare var DOMPurify : any;

interface FocusOptions {
	focusVisible?: boolean;
}

// By default DOMPurify will strip all targets, so set everything
// as target=_blank with rel=noopener
DOMPurify.addHook('afterSanitizeAttributes', function (node: HTMLElement) {
	if (node.tagName === 'A' && !node.classList.contains('context-menu-link')) {
		node.setAttribute('target', '_blank');
		node.setAttribute('rel', 'noopener');
	}
});

namespace cool {

/*
	data.layoutStatus: Enumartion sent from the core side.
	0: INVISIBLE, 1: VISIBLE, 2: INSERTED, 3: DELETED, 4: NONE, 5: HIDDEN
	Ex: "DELETED" means that the comment is deleted while the "track changes" is on.
*/
export enum CommentLayoutStatus {
	INVISIBLE,
	VISIBLE,
	INSERTED,
	DELETED,
	NONE,
	HIDDEN
}

export class Comment extends CanvasSectionObject {
	// Cache the expensive to localize frequently created strings
	static readonly editCommentLabel = _('Edit comment');
	static readonly replyCommentLabel = _('Reply comment');
	static readonly openMenuLabel = _('Open menu');

	// Typing and pointing inside a comment card mean the user is still working. Pointer
	// movement stays out of this list, because a comment that moves under a resting pointer
	// produces it on its own.
	static readonly activityEvents = ['input', 'keydown', 'mousedown', 'touchstart'];

	processingOrder: number = app.CSections.Comment.processingOrder;
	drawingOrder: number = app.CSections.Comment.drawingOrder;
	zIndex: number = app.CSections.Comment.zIndex;

	valid: boolean = true;
	map: any;
	pendingInit: boolean = true;

	cachedCommentHeight: number | null = null;
	// The distance from the top of the card to the bottom of its avatar, in CSS pixels, or null
	// when it has not been measured since the card last changed.
	cachedAvatarBottom: number | null = null;
	cachedIsEdit: boolean = false;
	hidden: boolean | null = null;

	containerPosX: number = 0;
	containerPosY: number = 0;
	// Final top after clamping (canvas-relative CSS px), so children can follow a clamped parent.
	renderedPosY: number = 0;
	// Height the card had when its position was last worked out, or null while no clamped
	// position has been worked out yet.
	positionedHeight: number | null = null;
	canvasContainerBounds: DOMRect = new DOMRect();
	// True while the text that selectText selected still has to be scrolled into view.
	searchSelectionPending: boolean = false;

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	public static makeName(data: any): string {
		return data.id === 'new' ? 'new comment' : 'comment ' + data.id;
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	constructor (name: string, data: any, options: any, commentListSectionPointer: cool.CommentSection) {
		super(name);

		this.myTopLeft = [0, 0];
		this.documentObject = true;
		this.map = window.L.Map.THIS;

		if (!options)
			options = {};

		this.sectionProperties.commentListSection = commentListSectionPointer;
		this.sectionProperties.docLayer = this.map._docLayer;

		this.sectionProperties.selectedAreaPoint = null;
		this.sectionProperties.cellCursorPoint = null;

		this.sectionProperties.draggingStarted = false;
		this.sectionProperties.dragStartPosition = null;

		this.sectionProperties.minWidth = options.minWidth ? options.minWidth : 160;
		this.sectionProperties.maxHeight = options.maxHeight ? options.maxHeight : 50;
		this.sectionProperties.imgSize = options.imgSize ? options.imgSize : [32, 32];
		this.sectionProperties.margin = options.margin ? options.margin : [40, 40];
		this.sectionProperties.noMenu = options.noMenu ? options.noMenu : false;

		if (data.parent === undefined)
			data.parent = '0';

		this.setData(data);

		/*
			possibleParentCommentId:
				* User deletes a parent comment.
				* User deletes also its child comment.
				* User reverts the last change (deletion of child comment).
				* A comment "Add" action is sent from the core side.
				* The child comment has also its parent id.
				* But there is no such parent at the moment.
				* So we will remember its possible parent comment in case user also reverts the deletion of parent comment.
				* In that case, parent comment will come with its old id.
				* Child comment can now find its parent.
				* We will check child comment to see if its parent has also been revived.
		*/
		this.sectionProperties.possibleParentCommentId = null;
		this.sectionProperties.wrapper = null;
		this.sectionProperties.container = null;
		this.sectionProperties.author = null;
		this.sectionProperties.resolvedTextElement = null;
		this.sectionProperties.removedTextElement = null;
		this.sectionProperties.authorAvatarImg = null;
		this.sectionProperties.authorAvatartdImg = null;
		this.sectionProperties.contentAuthor = null;
		this.sectionProperties.contentDate = null;
		this.sectionProperties.acceptButton = null;
		this.sectionProperties.rejectButton = null;
		this.sectionProperties.menu = null;
		this.sectionProperties.menuBarCell = null;
		this.sectionProperties.captionNode = null;
		this.sectionProperties.captionText = null;

		this.sectionProperties.contentNode = null;
		this.sectionProperties.nodeModify = null;
		this.sectionProperties.nodeModifyText = null;
		this.sectionProperties.saveButton = null;
		this.sectionProperties.cancelButton = null;
		this.sectionProperties.replyButton = null;
		this.sectionProperties.cancelReplyButton = null;
		this.sectionProperties.statusNode = null;
		this.sectionProperties.statusTimer = null;
		this.sectionProperties.contentText = null;
		this.sectionProperties.lastContentRaw = '';
		this.sectionProperties.nodeReply = null;
		this.sectionProperties.nodeReplyText = null;
		this.sectionProperties.contextMenu = false;

		this.sectionProperties.highlightedTextColor = '#777777'; // Writer.
		this.sectionProperties.usedTextColor = this.sectionProperties.data.color; // Writer.
		this.sectionProperties.showSelectedCoordinate = true; // Writer.

		if (app.map._docLayer._docType === 'presentation' || app.map._docLayer._docType === 'drawing') {
			this.sectionProperties.part = this.sectionProperties.data.part;
			this.sectionProperties.partIndex = app.impress.getIndexFromPart(this.sectionProperties.part);
		}

		this.sectionProperties.isHighlighted = false;

		this.sectionProperties.commentContainerRemoved = false;
		this.sectionProperties.children = []; // This is used for Writer comments. There is parent / child relationship between comments in Writer files.
		this.sectionProperties.childLinesNode = null;
		this.sectionProperties.childLines = [];
		this.sectionProperties.childCommentOffset = 24;
		this.sectionProperties.commentMarkerSubSection = null; // For Impress and Draw documents.
		this.sectionProperties.commentAnchorAreaSubSection = null; // For comments with an explicit anchor area (PDF /Rect, drag-to-area).
		this.sectionProperties.calcCommentAreaWidth = 40; // Calc comment area doesn't cover the whole cell, in order to allow multi-cell selections.
		// The upper right corner of the commented cell in Calc, in twips. Null until the comment is
		// placed.
		this.sectionProperties.calcCellCorner = null;

		app.map.on('sheetgeometrychanged', this.setPositionAndSize.bind(this));
	}

	// Comments import can be costly if the document has a lot of them. If they are all imported/initialized
	// when online gets comments message from core, the initial doc render is delayed. To avoid that we do
	// lazy import of each comment when it needs to be shown (based on its coordinates).
	private doPendingInitializationInView (force: boolean = false): void {
		if (!this.pendingInit)
			return;

		if (!force) {
			if (!this.convertRectanglesToViewCoordinates())
				return;

			// skip comments on other tabs than the current
			if (app.map._docLayer._docType === 'spreadsheet' && parseInt(this.sectionProperties.data.tab) !== app.map._docLayer._selectedPart)
				return;
		}

		var button = window.L.DomUtil.create('div', 'annotation-btns-container', this.sectionProperties.nodeModify);
		window.L.DomEvent.on(this.sectionProperties.nodeModifyText, 'focus', this.onFocus, this);
		window.L.DomEvent.on(this.sectionProperties.nodeReplyText, 'focus', this.onFocusReply, this);
		window.L.DomEvent.on(this.sectionProperties.nodeModifyText, 'input', this.textAreaInput, this);
		window.L.DomEvent.on(this.sectionProperties.nodeReplyText, 'input', this.textAreaInput, this);
		window.L.DomEvent.on(this.sectionProperties.nodeModifyText, 'keydown', this.textAreaKeyDown, this);
		window.L.DomEvent.on(this.sectionProperties.nodeReplyText, 'keydown', this.textAreaKeyDown, this);
		window.L.DomEvent.on(this.sectionProperties.nodeModifyText, 'paste', app.LOUtil.onPastePlainText);
		window.L.DomEvent.on(this.sectionProperties.nodeReplyText, 'paste', app.LOUtil.onPastePlainText);
		this.sectionProperties.cancelButton = this.createButton(button, 'annotation-cancel-' + this.sectionProperties.data.id, 'annotation-button button', _('Cancel'), this.handleCancelCommentButton);
		this.sectionProperties.saveButton = this.createButton(button, 'annotation-save-' + this.sectionProperties.data.id, 'annotation-button button button-primary',_('Save'), this.handleSaveCommentButton);
		button = window.L.DomUtil.create('div', '', this.sectionProperties.nodeReply);
		this.sectionProperties.cancelReplyButton = this.createButton(button, 'annotation-cancel-reply-' + this.sectionProperties.data.id, 'annotation-button button', _('Cancel'), this.handleCancelCommentButton);
		this.sectionProperties.replyButton = this.createButton(button, 'annotation-reply-' + this.sectionProperties.data.id, 'annotation-button button button-primary', _('Reply'), this.handleReplyCommentButton);
		this.sectionProperties.statusNode = window.L.DomUtil.create('div', 'visuallyhidden', this.sectionProperties.container);
		this.sectionProperties.statusNode.setAttribute('role', 'status');
		window.L.DomEvent.disableScrollPropagation(this.sectionProperties.container);

		// Since this is a late called function, if the width is enough, we shouldn't collapse the comments.
		if (app.map._docLayer._docType !== 'text' || this.sectionProperties.commentListSection.isCollapsed === true)
			this.sectionProperties.container.style.visibility = 'hidden';

		this.sectionProperties.nodeModify.style.display = 'none';
		this.sectionProperties.nodeReply.style.display = 'none';

		var events = ['click', 'dblclick', 'mousedown', 'mouseup', 'mouseover', 'mouseout', 'keydown', 'keypress', 'keyup', 'touchstart', 'touchmove', 'touchend'];
		window.L.DomEvent.on(this.sectionProperties.container, 'click', this.onMouseClick, this);
		window.L.DomEvent.on(this.sectionProperties.container, 'keydown', this.onCommentKeyDown, this);

		// Events on a comment card stay inside the card. This is where the idle handler
		// hears about the ones that show the user is still working.
		for (const name of Comment.activityEvents) {
			window.L.DomEvent.on(this.sectionProperties.container, name, this.notifyActive, this);
		}

		for (var it = 0; it < events.length; it++) {
			window.L.DomEvent.on(this.sectionProperties.container, events[it], window.L.DomEvent.stopPropagation, this);
		}

		window.L.DomEvent.on(this.sectionProperties.container, 'touchstart',
			function (e: TouchEvent) {
				if (e && e.touches.length > 1) {
					window.L.DomEvent.preventDefault(e);
				}
			},
			this);

		this.update();

		this.pendingInit = false;
	}

	public onInitialize (): void {
		this.createContainerAndWrapper();

		this.createAuthorTable();

		if (this.sectionProperties.data.trackchange && !this.map.isReadOnlyMode() && !app.map['wopi'].HideChangeTrackingControls) {
			this.createTrackChangeButtons();
		}

		// Always create the menu if allowed; its visibility is kept in sync with
		// the current edit permission by updateEditability() so the Viewing/
		// Editing toggle can show or hide the Edit/Reply/Delete affordances
		// without re-rendering the comment.
		if (this.sectionProperties.noMenu !== true) {
			this.createMenu();
		}

		if (this.sectionProperties.data.trackchange) {
			this.sectionProperties.captionNode = window.L.DomUtil.create('div', 'cool-annotation-caption', this.sectionProperties.wrapper);
			this.sectionProperties.captionText = window.L.DomUtil.create('div', '', this.sectionProperties.captionNode);
			this.sectionProperties.captionText.id = 'annotation-caption-text-' + this.sectionProperties.data.id;
		}

		this.sectionProperties.contentNode = window.L.DomUtil.create('div', 'cool-annotation-content cool-dont-break', this.sectionProperties.wrapper);
		this.sectionProperties.contentNode.id = 'annotation-content-area-' + this.sectionProperties.data.id;
		this.sectionProperties.contentNode.setAttribute('tabindex', '0');

		const commentFooter = window.L.DomUtil.create('div', 'cool-annotation-footer', this.sectionProperties.wrapper);
		this.sectionProperties.contentDate = window.L.DomUtil.create('div', 'cool-annotation-date', commentFooter);
		const resolvedEl = window.L.DomUtil.create('div', 'cool-annotation-content-resolved', commentFooter);
		this.sectionProperties.resolvedTextElement = resolvedEl;
		this.updateResolvedField(this.sectionProperties.data.resolved);


		this.sectionProperties.nodeModify = window.L.DomUtil.create('div', 'cool-annotation-edit' + ' modify-annotation', this.sectionProperties.wrapper);
		this.sectionProperties.nodeModifyText = window.L.DomUtil.create('div', 'cool-annotation-textarea', this.sectionProperties.nodeModify);
		this.createReplyHint(this.sectionProperties.nodeModify);
		this.sectionProperties.nodeModifyText.setAttribute('contenteditable', 'true');
		this.sectionProperties.nodeModifyText.setAttribute('role', 'textbox');
		this.sectionProperties.nodeModifyText.setAttribute('aria-label', Comment.editCommentLabel);
		this.sectionProperties.nodeModifyText.id = 'annotation-modify-textarea-' + this.sectionProperties.data.id;
		this.sectionProperties.contentText = window.L.DomUtil.create('div', '', this.sectionProperties.contentNode);
		this.sectionProperties.nodeReply = window.L.DomUtil.create('div', 'cool-annotation-edit' + ' reply-annotation', this.sectionProperties.wrapper);
		this.sectionProperties.nodeReplyText = window.L.DomUtil.create('div', 'cool-annotation-textarea', this.sectionProperties.nodeReply);
		this.createReplyHint(this.sectionProperties.nodeReply);
		this.sectionProperties.nodeReplyText.setAttribute('contenteditable', 'true');
		this.sectionProperties.nodeReplyText.setAttribute('role', 'textbox');
		this.sectionProperties.nodeReplyText.setAttribute('aria-label', Comment.replyCommentLabel);
		this.sectionProperties.nodeReplyText.id = 'annotation-reply-textarea-' + this.sectionProperties.data.id;
		this.createChildLinesNode();

		this.sectionProperties.container.style.visibility = 'hidden';

		if (this.sectionProperties.commentMarkerSubSection === null && app.map._docLayer._docType === 'presentation' || app.map._docLayer._docType === 'drawing')
			this.createMarkerSubSection();

		this.doPendingInitializationInView();

		if (!(<any>window).mode.phoneView())
			document.getElementById('document-container').appendChild(this.sectionProperties.container);

		this.updateEditability();
		this.sectionProperties.onUpdatePermissionBound = this.updateEditability.bind(this);
		app.events.on('updatepermission', this.sectionProperties.onUpdatePermissionBound);
	}

	// Syncs visible edit affordances with the current comment-editing
	// permission. The editable=true branch only re-shows the menubar
	// cell: nodeModify/nodeReply remain hidden until the user explicitly
	// triggers edit()/reply(), so we deliberately do NOT auto-reopen a
	// previously open edit/reply pane when permission is restored.
	private makeEditable (editable: boolean): void {
		const props = this.sectionProperties;
		if (props.menuBarCell?.style)
			props.menuBarCell.style.display = editable ? '' : 'none';
		if (editable) return;
		if (props.nodeModify?.style) props.nodeModify.style.display = 'none';
		if (props.nodeReply?.style) props.nodeReply.style.display = 'none';
		if (props.contentNode?.style) props.contentNode.style.display = '';
		props.container.classList.remove('modify-annotation-container');
		props.container.classList.remove('reply-annotation-container');
		this.cachedIsEdit = false;
	}

	// Invoked at init and on every updatepermission event, so toggling
	// between Viewing and Editing mode immediately hides or restores the
	// per-comment controls.
	private updateEditability (): void {
		this.makeEditable(app.isCommentEditingAllowed());
	}

	private createContainerAndWrapper (): void {
		var isRTL = document.documentElement.dir === 'rtl';
		this.sectionProperties.container = window.L.DomUtil.create('div', 'cool-annotation' + (isRTL ? ' rtl' : ''));
		this.sectionProperties.container.id = 'comment-container-' + this.sectionProperties.data.id;
		this.sectionProperties.container.setAttribute('role', 'article');
		this.sectionProperties.container.setAttribute('aria-roledescription', _('comment'));
		// A drag from the card carries the text of the comment.
		app.LOUtil.dragSelectionOnly(
			this.sectionProperties.container,
			'.cool-annotation-content',
		);
		window.L.DomEvent.on(this.sectionProperties.container, 'focusout', this.onLostFocus, this);

		var mobileClass = (<any>window).mode.phoneView() ? ' wizard-comment-box': '';

		if (this.sectionProperties.data.trackchange) {
			this.sectionProperties.wrapper = window.L.DomUtil.create('div', 'cool-annotation-redline-content-wrapper' + mobileClass, this.sectionProperties.container);
		} else {
			this.sectionProperties.wrapper = window.L.DomUtil.create('div', 'cool-annotation-content-wrapper' + mobileClass, this.sectionProperties.container);
		}

		this.sectionProperties.wrapper.style.marginLeft = this.sectionProperties.childCommentOffset*this.getChildLevel() + 'px';

		if (document.documentElement.dir === 'rtl')
			this.sectionProperties.wrapper.dir = 'rtl';

		// We make comment directly visible when its transitioned to its determined position
		if (cool.CommentSection.autoSavedComment)
			this.sectionProperties.container.style.visibility = 'hidden';
	}

	private createAuthorTable (): void {
		this.sectionProperties.author = window.L.DomUtil.create('table', 'cool-annotation-table', this.sectionProperties.wrapper);
		this.sectionProperties.author.setAttribute('role', 'presentation'); // a layout table

		var tbody = window.L.DomUtil.create('tbody', '', this.sectionProperties.author);

		var tr = window.L.DomUtil.create('tr', 'cool-annotation-author-header', tbody);
		this.sectionProperties.authorRow = tr;
		tr.id = 'author table row ' + this.sectionProperties.data.id;
		var tdImg = window.L.DomUtil.create('td', 'cool-annotation-img', tr);
		var tdAuthor = window.L.DomUtil.create('td', 'cool-annotation-author', tr);
		var imgAuthor = window.L.DomUtil.create('img', 'avatar-img', tdImg);
		app.LOUtil.preventDrag(imgAuthor);
		imgAuthor.setAttribute('alt', this.sectionProperties.data.author);
		var viewId = this.map.getViewId(this.sectionProperties.data.author);
		if (this.map['wopi'] && this.map['wopi'].CommentAvatarUrl)
			imgAuthor.setAttribute('src', this.map['wopi'].CommentAvatarUrl);
		else
			app.LOUtil.setUserImage(imgAuthor, this.map, viewId);
		imgAuthor.setAttribute('width', this.sectionProperties.imgSize[0]);
		imgAuthor.setAttribute('height', this.sectionProperties.imgSize[1]);

		if (app.map._docLayer._docType !== 'spreadsheet') {
			this.sectionProperties.collapsedInfoNode = window.L.DomUtil.create('div', 'cool-annotation-info-collapsed', tdImg);
			this.sectionProperties.collapsedInfoNode.style.display = 'none';
		}

		this.sectionProperties.authorAvatarImg = imgAuthor;
		this.sectionProperties.authorAvatartdImg = tdImg;
		this.sectionProperties.contentAuthor = window.L.DomUtil.create('div', 'cool-annotation-content-author', tdAuthor);
		this.sectionProperties.contentAuthor.id = 'annotation-content-author-' + this.sectionProperties.data.id;
	}

	private createMenu (): void {
		var tdMenu = window.L.DomUtil.create('td', 'cool-annotation-menubar', this.sectionProperties.authorRow);
		this.sectionProperties.menuBarCell = tdMenu;
		// describe the buttons by the comment author and text, and the kind of change
		const id = this.sectionProperties.data.id;
		const describedBy = 'annotation-content-author-' + id
			+ (this.sectionProperties.data.trackchange ? ' annotation-caption-text-' + id : '')
			+ ' annotation-content-area-' + id; // not the text, copied into itself by autolinking
		if (this.isAuthor()) {
			const edit = window.L.DomUtil.create('div', 'cool-annotation-menu-edit', tdMenu);
			edit.id = 'comment-annotation-menu-edit-' + this.sectionProperties.data.id;
			// Honor an earlier Hide_Command for .uno:EditAnnotation; the class
			// is toggled symmetrically by UIManager.showCommand later.
			if (!app.map.uiManager.isCommandVisible('.uno:EditAnnotation'))
				edit.classList.add('hidden-by-command');
			edit.tabIndex = 0;
			edit.onclick = this.onEditComment.bind(this);
			edit.onkeypress = this.editOnKeyPress.bind(this);
			edit.dataset.title = Comment.editCommentLabel;
			edit.setAttribute('aria-label', Comment.editCommentLabel);
			edit.setAttribute('role', 'button');
			edit.setAttribute('aria-describedby', describedBy);
		}

		this.sectionProperties.menu = window.L.DomUtil.create('div', this.sectionProperties.data.trackchange ? 'cool-annotation-menu-redline' : 'cool-annotation-menu', tdMenu);
		this.sectionProperties.menu.id = 'comment-annotation-menu-' + this.sectionProperties.data.id;
		this.sectionProperties.menu.tabIndex = 0;
		this.sectionProperties.menu.onclick = this.menuOnMouseClick.bind(this);
		this.sectionProperties.menu.onkeypress = this.menuOnKeyPress.bind(this);
		this.sectionProperties.menu.dataset.title = Comment.openMenuLabel;
		this.sectionProperties.menu.setAttribute('aria-label', Comment.openMenuLabel);
		this.sectionProperties.menu.setAttribute('role', 'button');
		this.sectionProperties.menu.setAttribute('aria-describedby', describedBy);
	}

	// Returns the final (post-clamp) top in canvas-relative CSS px, so a thread's
	// replies can follow a parent that was clamped to stay in view.
	public setContainerPos(forceUpdate: boolean, canvasContainerBounds?: DOMRect, left?: number, top?: number): number {
		if ((<any>window).mode.phoneView()) {
			return this.renderedPosY;
		}

		// A call without explicit coordinates re-applies the position the layout
		// gave the container earlier. Until the first layout pass there is none,
		// so the container keeps its place and its first position comes straight
		// from the layout. A comment in edit state is the exception: its box is
		// visible right away, so it takes the clamped placement below even
		// before a layout pass has run.
		if (
			left === undefined &&
			top === undefined &&
			this.sectionProperties.container.style.left === '' &&
			!this.isEdit()
		) {
			return this.renderedPosY;
		}

		if (canvasContainerBounds === undefined) {
			canvasContainerBounds = this.canvasContainerBounds;
		}

		if (left === undefined) {
			left = this.containerPosX;
		}

		if (top === undefined) {
			top = this.containerPosY;
		}

		// A card in a page's box is positioned by the box, relative to the box. The box
		// stacks the cards the same way as the layout, so the card lands where it is asked.
		if (this.sectionProperties.container.parentElement?.classList.contains('cool-annotation-page-scroller')) {
			this.containerPosX = left;
			this.containerPosY = top;
			this.canvasContainerBounds = canvasContainerBounds;
			this.renderedPosY = top;
			return this.renderedPosY;
		}

		// A selected or edited card is held inside the view by the clamp below, so where it
		// ends up depends on how tall it is. Its text is capped after the layout places it,
		// which changes that height while the layout asks for the same place. So the height
		// is part of what makes a position out of date, along with the place and the bounds.
		const clamped = this.isSelected() || this.isEdit();
		const height = clamped ? this.getCommentHeight() : null;

		if (this.containerPosX === left
				&& this.containerPosY === top
				&& this.canvasContainerBounds.left === canvasContainerBounds.left
				&& this.canvasContainerBounds.right === canvasContainerBounds.right
				&& this.canvasContainerBounds.top === canvasContainerBounds.top
				&& this.canvasContainerBounds.bottom === canvasContainerBounds.bottom
				&& this.positionedHeight === height
				&& !forceUpdate
		) {
			return this.renderedPosY;
		}

		this.positionedHeight = height;
		this.containerPosX = left;
		this.containerPosY = top;
		this.canvasContainerBounds = canvasContainerBounds;

		left += canvasContainerBounds.left;
		top += canvasContainerBounds.top;

		if (this.isSelected() || this.isEdit()) {
			// Gap kept between the comment and the toolbar/canvas edges.
			const margin = this.sectionProperties.commentListSection.sectionProperties.marginY / app.dpiScale;
			// In the per-page layout a selected or edited card stays beside its
			// page, so it is kept inside the view vertically only in full view.
			const clampY = !this.sectionProperties.commentListSection.usePerPageLayout()
				|| this.sectionProperties.commentListSection.isShownBig(this);

			if (left < canvasContainerBounds.left) {
				left = canvasContainerBounds.left;
			}

			if (clampY && top < canvasContainerBounds.top + margin) {
				top = canvasContainerBounds.top + margin;
			}

			const width = this.getCommentWidth() / app.dpiScale;
			if (left + width > canvasContainerBounds.right && !this.sectionProperties.commentListSection.keepsSelectedCommentBesideThePage()) {
				left = canvasContainerBounds.right - width;
			}

			if (clampY && top + height > canvasContainerBounds.bottom - margin) {
				top = canvasContainerBounds.bottom - height - margin;
			}

			// A comment taller than the view would be pushed up by the line above until
			// its top slips under the toolbar; keep the top below the toolbar.
			if (clampY && top < canvasContainerBounds.top + margin) {
				top = canvasContainerBounds.top + margin;
			}
		}

		let maxHeight = '';
		if (this.sectionProperties.commentListSection.isShownBig(this)) {
			// Full view lifts the card and the overlay it casts over the sidebars.
			// That level lives in the stylesheet, so leave the inline value empty
			// here instead of pinning the card back down beside the document.
			this.sectionProperties.container.style.zIndex = '';
			// Content taller than the viewport would otherwise cut the content.
			const marginY = this.sectionProperties.commentListSection.sectionProperties.marginY / app.dpiScale;
			maxHeight = Math.round(canvasContainerBounds.bottom - top - marginY) + 'px';
		} else if (this.isEdit()) {
			this.sectionProperties.container.style.zIndex = 14;
		} else if (this.isSelected()) {
			this.sectionProperties.container.style.zIndex = 13;
		} else {
			this.sectionProperties.container.style.zIndex = ''; // Default for .cool-annotation is 12
		}
		this.sectionProperties.container.style.maxHeight = maxHeight;

		if (clamped) {
			const marker = this.sectionProperties.commentMarkerSubSection;
			app.console.debug('comment card placed: ' + this.sectionProperties.data.id
				+ ' at ' + Math.round(left) + ',' + Math.round(top)
				+ ' asked ' + this.containerPosX + ',' + this.containerPosY
				+ ' bounds ' + canvasContainerBounds.left + ',' + canvasContainerBounds.top
				+ ',' + canvasContainerBounds.right + ',' + canvasContainerBounds.bottom
				+ ' anchor ' + this.sectionProperties.data.anchorPos
				+ ' marker ' + (marker ? marker.position : 'none'));
		}

		this.sectionProperties.container.style.left = Math.round(left) + 'px';
		this.sectionProperties.container.style.top = Math.round(top) + 'px';

		this.renderedPosY = top - canvasContainerBounds.top;
		return this.renderedPosY;
	}

	private createReplyHint (commentType: HTMLElement): void {
		this.sectionProperties.replyHint = window.L.DomUtil.create('p', '', commentType);
		var small = document.createElement('small');
		small.classList.add('cool-font');
		small.innerText = _('Press Ctrl + Enter to post');
		this.sectionProperties.replyHint.appendChild(small);
	}

	private createChildLinesNode (): void {
		this.sectionProperties.childLinesNode = window.L.DomUtil.create('div', 'cool-annotation-child-lines', this.sectionProperties.container);
		this.sectionProperties.childLinesNode.id = 'annotation-child-lines-' + this.sectionProperties.data.id;
		this.sectionProperties.childLinesNode.style.width = this.sectionProperties.childCommentOffset*(this.getChildLevel() + 1) + 'px';
	}

	private updateReplyLabel (): void {
		const container = this.sectionProperties.container;
		const parentComment = this.isRootComment() ? null :
			this.sectionProperties.commentListSection.getComment(this.getParentCommentId());
		if (!parentComment) {
			container.removeAttribute('aria-label');
			return;
		}
		const label = _('Reply to {0}').replace('{0}', () => parentComment.sectionProperties.data.author);
		if (container.getAttribute('aria-label') !== label)
			container.setAttribute('aria-label', label);
	}

	public getContainerPosX(): number {
		return this.containerPosX;
	}

	public getContainerPosY(): number {
		return this.containerPosY;
	}

	public updateChildLines (): void {
		this.updateReplyLabel();
		if (!this.isContainerVisible())
			return;
		this.sectionProperties.wrapper.style.marginLeft =  this.sectionProperties.childCommentOffset*this.getChildLevel() + 'px';
		this.sectionProperties.childLinesNode.style.width = this.sectionProperties.childCommentOffset*(this.getChildLevel() + 1) + 'px';

		const childPositions = [];
		for (let i = 0; i < this.sectionProperties.children.length; i++) {
			if (this.sectionProperties.children[i].isContainerVisible())
				childPositions.push({ id: this.sectionProperties.children[i].sectionProperties.data.id,
					posY: this.sectionProperties.children[i].renderedPosY
				});
		}
		childPositions.sort((a, b) => { return a.posY - b.posY; });
		// Use renderedPosY (post-clamp), not getContainerPosY (pre-clamp): a clamped
		// parent renders elsewhere than its requested top, so the line must follow where
		// things actually are, otherwise it stretches down to the stale position.
		let lastPosY = this.renderedPosY + this.getCommentHeight(false);
		let i = 0;
		for (; i < childPositions.length; i++) {
			if (this.sectionProperties.childLines[i] === undefined) {
				this.sectionProperties.childLines[i] = window.L.DomUtil.create('div', 'cool-annotation-child-line', this.sectionProperties.childLinesNode);
				this.sectionProperties.childLines[i].id = 'annotation-child-line-' + this.sectionProperties.data.id + '-' + i;
				this.sectionProperties.childLines[i].style.width = (this.sectionProperties.childCommentOffset - 4) + 'px';
			}
			this.sectionProperties.childLines[i].style.marginLeft =  (this.sectionProperties.childCommentOffset*this.getChildLevel() + 4) + 'px';
			this.sectionProperties.childLines[i].style.height = (childPositions[i].posY + 24 - lastPosY) + 'px';
			lastPosY = childPositions[i].posY + 24;
		}
		while (i < this.sectionProperties.childLines.length) {
			this.sectionProperties.childLinesNode.removeChild(this.sectionProperties.childLines[i]);
			this.sectionProperties.childLines.splice(i, 1);
		}

	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	public setData (data: any): void {
		this.sectionProperties.data = data;
		const rectangles = this.sectionProperties.data.rectangles;

		if (rectangles) {
			// Convert the rectangles into simple rectangles as soon as possible.
			for (let i = 0; i < rectangles.length; i++) {
				rectangles[i] = new cool.SimpleRectangle(rectangles[i][0], rectangles[i][1], rectangles[i][2], rectangles[i][3]);
			}
		}
	}

	private createTrackChangeButtons (): void {
		var tdAccept = window.L.DomUtil.create('td', 'cool-annotation-menubar', this.sectionProperties.authorRow);
		var acceptButton = this.sectionProperties.acceptButton = window.L.DomUtil.create('button', 'cool-redline-accept-button', tdAccept);

		var tdReject = window.L.DomUtil.create('td', 'cool-annotation-menubar', this.sectionProperties.authorRow);
		var rejectButton = this.sectionProperties.rejectButton = window.L.DomUtil.create('button', 'cool-redline-reject-button', tdReject);

		acceptButton.dataset.title = _('Accept change');
		acceptButton.setAttribute('aria-label', _('Accept change'));

		window.L.DomEvent.on(acceptButton, 'click', function() {
			this.map.fire('RedlineAccept', {id: this.sectionProperties.data.id});
		}, this);

		rejectButton.dataset.title = _('Reject change');
		rejectButton.setAttribute('aria-label', _('Reject change'));

		window.L.DomEvent.on(rejectButton, 'click', function() {
			this.map.fire('RedlineReject', {id: this.sectionProperties.data.id});
		}, this);
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	private createButton (container: any, id: any, cssClass: string, value: any, handler: any): HTMLButtonElement {
		var button = window.L.DomUtil.create('input', cssClass, container);
		button.id = id;
		button.type = 'button';
		button.value = value;
		window.L.DomEvent.on(button, 'mousedown', window.L.DomEvent.preventDefault);
		window.L.DomEvent.on(button, 'click', handler, this);
		return button;
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	public parentOf (comment: any): boolean {
		return this.sectionProperties.data.id === comment.sectionProperties.data.parent;
	}

	public updateResolvedField (state: string): void {
		this.sectionProperties.resolvedTextElement.innerText = state === 'true' ? _('Resolved') : '';
	}

	public updateRemovedField (): void {
		var isDeleted = this.sectionProperties.data.layoutStatus === CommentLayoutStatus.DELETED;
		if (isDeleted && !this.sectionProperties.removedTextElement) {
			var commentFooter = this.sectionProperties.contentDate.parentNode;
			this.sectionProperties.removedTextElement = window.L.DomUtil.create('div', 'cool-annotation-content-removed', commentFooter);
		}
		if (this.sectionProperties.removedTextElement) {
			this.sectionProperties.removedTextElement.innerText = isDeleted ? _('Removed') : '';
		}
		if (isDeleted) {
			this.sectionProperties.resolvedTextElement.innerText = '';
		} else {
			this.updateResolvedField(this.sectionProperties.data.resolved);
		}
	}

	private isNewPara(): boolean {
		const selection = window.getSelection();
		if (!selection.rangeCount) return;

		const range = selection.getRangeAt(0);
		const cursorPosition = range.startOffset;
		const node = range.startContainer;

		const beforeCursor = node.textContent.slice(0, cursorPosition);
		return /^\s*$/.test(beforeCursor.slice(0, -1));
	}

	private textAreaInput(ev: any): void {
		if (ev && app.map._docLayer._docType === 'text') {
			// special handling for mentions
			this.map?.mention.handleMentionInput(ev, this.isNewPara());
		}
	}

	private handleKeyDownForPopup (ev: any, id: string): void {
		var popup = this.map._textInput._handleKeyDownForPopup(ev, id);
		// Block Esc from propagating if it closes the comment mention Popup
		if (popup && id === 'mentionPopup' && ev.key === 'Escape') {
			ev.preventDefault();
			ev.stopPropagation();
		}
	}

	private isCtrlEnter(ev: KeyboardEvent): boolean {
		return !!ev && ev.ctrlKey && ev.key === "Enter";
	}

	private handleCommentCtrlEnter(ev: KeyboardEvent): void {
		this.map.mention?.closeMentionPopup(false);
		const targetId = (ev.target as HTMLElement).id;
		if (this.sectionProperties.nodeReplyText.id === targetId) {
			this.handleReplyCommentButton(ev);
		} else {
			this.handleSaveCommentButton(ev);
		}
	}

	// Working inside a comment card keeps the document awake, in the same way that working
	// in the document itself does.
	private notifyActive(): void {
		app.idleHandler.notifyActive();
	}

	private textAreaKeyDown(ev: KeyboardEvent): void {
		if (window.KeyboardShortcuts.processEvent(app.UI.language.fromURL, ev)) {
			return;
		}
		this.handleKeyDownForPopup(ev, 'mentionPopup');
	}

	private onFocus() {
		this.resetControl(this.sectionProperties.saveButton, _('Save'), 'annotation-button-autosaved');
	}

	private onFocusReply() {
		this.resetControl(this.sectionProperties.replyButton, _('Reply'), 'annotation-button-autosaved');
	}

	private updateContent (): void {
		let contentModified = true;
		let contentRaw = '';

		if (this.sectionProperties.data.html)
			contentRaw = app.LOUtil.sanitize(this.sectionProperties.data.html);
		else
			contentRaw = this.sectionProperties.data.text ? this.sectionProperties.data.text: '';

		if (this.sectionProperties.lastContentRaw === contentRaw) contentModified = false;

		// happens when comment anchor is moved due to typing in the same paragraph
		if (!contentModified) return;

		this.sectionProperties.lastContentRaw = contentRaw;

		if (this.sectionProperties.data.html)
			// eslint-disable-next-line no-restricted-syntax -- sanitized markup
			this.sectionProperties.contentText.innerHTML = app.LOUtil.sanitize(this.sectionProperties.data.html);
		else
			this.sectionProperties.contentText.innerText = this.sectionProperties.data.text ? this.sectionProperties.data.text: '';
		// Get the escaped HTML out and find for possible, useful links
		var linkedText = Autolinker.link(this.sectionProperties.contentText.outerHTML);
		// eslint-disable-next-line no-restricted-syntax -- sanitized markup
		this.sectionProperties.contentText.innerHTML = app.LOUtil.sanitize(linkedText);
		// Original unlinked text
		this.sectionProperties.contentText.origText = this.sectionProperties.data.text ? this.sectionProperties.data.text: '';
		this.sectionProperties.contentText.origHTML = this.sectionProperties.data.html ? this.sectionProperties.data.html: '';
		this.sectionProperties.nodeModifyText.innerText = this.sectionProperties.data.text ? this.sectionProperties.data.text: '';
		if (this.sectionProperties.data.html) {
			// eslint-disable-next-line no-restricted-syntax -- sanitized markup
			this.sectionProperties.nodeModifyText.innerHTML = app.LOUtil.sanitize(this.sectionProperties.data.html);
		}
	}

	private updateMetadata (): void {
		this.sectionProperties.contentAuthor.innerText = this.sectionProperties.data.author;
		this.updateReplyLabel();

		this.updateResolvedField(this.sectionProperties.data.resolved);
		this.updateRemovedField();
		if (this.map['wopi'] && this.map['wopi'].CommentAvatarUrl) {
			this.sectionProperties.authorAvatarImg.setAttribute('src', this.map['wopi'].CommentAvatarUrl);
		}
		else if (this.sectionProperties.data.avatar) {
			this.sectionProperties.authorAvatarImg.setAttribute('src', this.sectionProperties.data.avatar);
		}
		else {
			$(this.sectionProperties.authorAvatarImg).css('padding', '1.8px');
		}
		var user = this.map.getViewId(this.sectionProperties.data.author);
		if (user >= 0) {
			var color = app.LOUtil.rgbToHex(this.map.getViewColor(user));
			this.sectionProperties.authorAvatartdImg.style.borderColor = color;
		}

		// dateTimeUtc, when the server sends one, is the moment the comment was written, so the
		// time can be shown on the viewer's own clock. dateTime beside it is the author's wall
		// clock with no zone, which is all a comment from an older document carries.
		const d = this.sectionProperties.data.dateTimeUtc ?
			new Date(this.sectionProperties.data.dateTimeUtc) :
			new Date(this.sectionProperties.data.dateTime.replace(/,.*/, ''));
		var dateOptions: any = { weekday: 'short', year: 'numeric', month: 'short', day: 'numeric', hour: 'numeric', minute: 'numeric'};
		this.sectionProperties.contentDate.innerText = isNaN(d.getTime()) ? this.sectionProperties.data.dateTime: d.toLocaleDateString((<any>String).locale, dateOptions);

		if (this.sectionProperties.data.trackchange) {
			this.sectionProperties.captionText.innerText = this.sectionProperties.data.description;
		}
	}

	private updateLayout (): void {
		var style = this.sectionProperties.wrapper.style;
		style.width = '';
		style.whiteSpace = 'nowrap';

		style.whiteSpace = '';
	}

	private setPositionAndSize (): void {
		var rectangles = this.sectionProperties.data.rectanglesOriginal;
		if (rectangles && app.map._docLayer._docType === 'text') {
			var xMin: number = Infinity, yMin: number = Infinity, xMax: number = 0, yMax: number = 0;
			for (var i = 0; i < rectangles.length; i++) {
				if (rectangles[i][0] < xMin)
					xMin = rectangles[i][0];

				if (rectangles[i][1] < yMin)
					yMin = rectangles[i][1];

				if (rectangles[i][0] + rectangles[i][2] > xMax)
					xMax = rectangles[i][0] + rectangles[i][2];

				if (rectangles[i][1] + rectangles[i][3] > yMax)
					yMax = rectangles[i][1] + rectangles[i][3];
			}
			// Rectangles are in twips. Convert them to core pixels.
			xMin = Math.round(xMin * app.twipsToPixels);
			yMin = Math.round(yMin * app.twipsToPixels);
			xMax = Math.round(xMax * app.twipsToPixels);
			yMax = Math.round(yMax * app.twipsToPixels);

			this.setPosition(xMin, yMin); // This function is added by section container.
			this.size = [xMax - xMin, yMax - yMin];
			if (this.size[0] < 5)
				this.size[0] = 5;
		}
		else if (this.sectionProperties.data.cellRange && app.map._docLayer._docType === 'spreadsheet') {
			this.size = this.calcOptimumSizeForCalc();
			var cellPos = app.map._docLayer._cellRangeToTwipRect(this.sectionProperties.data.cellRange).toRectangle();
			let startX = cellPos[0];
			if (this.isCalcRTL()) { // Mirroring is done in setPosition
				const sizeX = cellPos[2];
				startX += sizeX;  // but adjust for width of the cell.
			}
			// A comment on another sheet sits at the same cell position as one on this sheet. Only
			// a comment on the selected sheet is shown, so it is the one that receives the mouse.
			this.setShowSection(parseInt(this.sectionProperties.data.tab) === app.map._docLayer._selectedPart);
			var position: Array<number> = [Math.round((cellPos[0] + cellPos[2]) * app.twipsToPixels - this.size[0]), Math.round(cellPos[1] * app.twipsToPixels)];
			this.sectionProperties.calcCellCorner = new cool.SimplePoint(cellPos[0] + cellPos[2], cellPos[1]);

			this.setPosition(position[0], position[1]);
		}
		else if (app.map._docLayer._docType === 'presentation' || app.map._docLayer._docType === 'drawing') {
			this.size = [Math.round(this.sectionProperties.imgSize[0] * app.dpiScale), Math.round(this.sectionProperties.imgSize[1] * app.dpiScale)];
			this.setPosition(Math.round(this.sectionProperties.data.rectangle[0] * app.twipsToPixels), Math.round(this.sectionProperties.data.rectangle[1] * app.twipsToPixels));
		}
	}

	public removeHighlight (): void {
		if (app.map._docLayer._docType === 'text') {
			this.sectionProperties.usedTextColor = this.sectionProperties.data.color;
		}
		else if (app.map._docLayer._docType === 'spreadsheet') {
			this.backgroundColor = null;
			this.backgroundOpacity = 1;
		}

		this.containerObject.requestReDraw();
		this.sectionProperties.isHighlighted = false;
	}

	// Paints this comment in the highlight colours.
	public highlight (): void {
		if (app.map._docLayer._docType === 'text') {
			this.sectionProperties.usedTextColor = this.sectionProperties.highlightedTextColor;
		}
		else if (app.map._docLayer._docType === 'spreadsheet') {
			this.backgroundColor = '#777777'; //background: rgba(119, 119, 119, 0.25);
			this.backgroundOpacity = 0.25;
		}

		this.containerObject.requestReDraw();
		this.sectionProperties.isHighlighted = true;
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	private static doesRectIntersectView(pos: number[], size: number[], viewContext: any): boolean {
		var paneBoundsList = <any[]>viewContext.paneBoundsList;
		var endPos = [pos[0] + size[0], pos[1] + size[1]];
		for (var i = 0; i < paneBoundsList.length; ++i) {
			var paneBounds = paneBoundsList[i];
			var rectInvisible = (endPos[0] < paneBounds.min.x || endPos[1] < paneBounds.min.y ||
				pos[0] > paneBounds.max.x || pos[1] > paneBounds.max.y);
			if (!rectInvisible)
				return true;
		}
		return false;
	}

	// This is for svg elements that will be bound to document-container.
	// This also returns whether any rectangle has an intersection with the visible area/panes.
	// This function calculates the core pixel coordinates then converts them into view coordinates.
	private convertRectanglesToViewCoordinates () : boolean {
		var rectangles = this.sectionProperties.data.rectangles;
		var viewContext = this.map.getTileSectionMgr()._paintContext();
		var intersectsVisibleArea = false;

		if (rectangles) {
			for (let i = 0; i < rectangles.length; i++) {
				if (app.activeDocument.activeLayout.viewedRectangle.intersectsRectangle(rectangles[i].toArray())) {
					intersectsVisibleArea = true;
					break;
				}
			}
		} else if (this.sectionProperties.data.trackchange && this.sectionProperties.data.anchorPos) {
			// For redline comments there are no 'rectangles' or 'rectangleOriginal' properties in sectionProperties.data
			// So use the comment rectangle stored in anchorPos (in display? twips).
			intersectsVisibleArea = Comment.doesRectIntersectView(this.getPosition(), this.getSize(), viewContext);
		}

		return intersectsVisibleArea;
	}

	public getPosition (): number[] {
		// For redline comments there are no 'rectangles' or 'rectangleOriginal' properties in sectionProperties.data
		// So use the comment rectangle stored in anchorPos (in display? twips).
		if (this.sectionProperties.data.trackchange && this.sectionProperties.data.anchorPos) {
			var anchorPos = this.sectionProperties.data.anchorPos;
			return [
				Math.round(anchorPos[0] * app.twipsToPixels),
				Math.round(anchorPos[1] * app.twipsToPixels)
			];
		} else {
			return this.position;
		}
	}

	public getSize(): number[] {
		// For redline comments there are no 'rectangles' or 'rectangleOriginal' properties in sectionProperties.data
		// So use the comment rectangle stored in anchorPos (in display? twips).
		if (this.sectionProperties.data.trackchange && this.sectionProperties.data.anchorPos) {
			var anchorPos = this.sectionProperties.data.anchorPos;
			return [
				Math.round(anchorPos[2] * app.twipsToPixels),
				Math.round(anchorPos[3] * app.twipsToPixels)
			];
		} else {
			return this.size;
		}
	}

	private updatePosition (): void {
		this.setPositionAndSize();
		if (app.map._docLayer._docType === 'spreadsheet')
			this.positionCalcComment();
		else if (app.map._docLayer._docType === "presentation" || app.map._docLayer._docType === "drawing") {
			if (this.sectionProperties.commentMarkerSubSection !== null) {
				this.sectionProperties.commentMarkerSubSection.sectionProperties.data = this.sectionProperties.data;
				this.sectionProperties.commentMarkerSubSection.setPosition(
					this.sectionProperties.data.anchorPos[0] * app.twipsToPixels,
					this.sectionProperties.data.anchorPos[1] * app.twipsToPixels
				);
			}
			if (this.sectionProperties.commentAnchorAreaSubSection !== null) {
				const data = this.sectionProperties.data;
				this.sectionProperties.commentAnchorAreaSubSection.sectionProperties.data = data;
				this.sectionProperties.commentAnchorAreaSubSection.setPosition(
					data.anchorPos[0] * app.twipsToPixels,
					data.anchorPos[1] * app.twipsToPixels
				);
				// rectangle = [x, y, width, height] in twips (ImpressTileLayer.newAnnotation
				// builds it from the data; the JSON form coming back from core uses the
				// same shape via tools::Rectangle::toString()).
				this.sectionProperties.commentAnchorAreaSubSection.resize(
					data.rectangle[2] * app.twipsToPixels / app.dpiScale,
					data.rectangle[3] * app.twipsToPixels / app.dpiScale
				);
			}
		}
	}

	private createMarkerSubSection() {
		if (this.sectionProperties.data.rectangle === null)
			return;

		const showMarker = app.impress.partList[app.map._docLayer._selectedPart].part === this.sectionProperties.data.part ||
							app.file.fileBasedView;

		this.setShowSection(showMarker);

		// Anchor-area outline: only when the comment carries an explicit
		// area (set by core via the hasArea JSON field for PDF /Rect or
		// the Width/Height args of .uno:InsertAnnotation). Added before
		// the marker sub-section so findSectionContainingPoint, which
		// iterates last-to-first, lets the smaller marker icon take a
		// click at the rectangle's top-left while the area catches
		// clicks elsewhere inside the rectangle.
		if (this.sectionProperties.data.hasArea) {
			const widthCssPx = this.sectionProperties.data.rectangle[2]
				* app.twipsToPixels / app.dpiScale;
			const heightCssPx = this.sectionProperties.data.rectangle[3]
				* app.twipsToPixels / app.dpiScale;
			this.sectionProperties.commentAnchorAreaSubSection = new CommentAnchorAreaSubSection(
				this.name + this.sectionProperties.data.id + '-area' + String(Math.random()),
				widthCssPx,
				heightCssPx,
				new SimplePoint(this.sectionProperties.data.anchorPos[0], this.sectionProperties.data.anchorPos[1]),
				showMarker,
				this,
				this.sectionProperties.data
			);
			app.sectionContainer.addSection(this.sectionProperties.commentAnchorAreaSubSection);
		}

		this.sectionProperties.commentMarkerSubSection = new CommentMarkerSubSection(
			this.name + this.sectionProperties.data.id + String(Math.random()), // Section name - only as a placeholder.
			28, 28, // Width and height.
			new SimplePoint(this.sectionProperties.data.anchorPos[0], this.sectionProperties.data.anchorPos[1]), // Document position.
			'annotation-marker', // Extra class.
			showMarker, // Show section.
			this, // Parent section.
			this.sectionProperties.data
		);

		app.sectionContainer.addSection(this.sectionProperties.commentMarkerSubSection);
	}

	public isContainerVisible (): boolean {
		return this.sectionProperties.container.style &&
			this.sectionProperties.container.style.display !== 'none' &&
			(
				this.sectionProperties.container.style.visibility === 'visible' ||
				this.sectionProperties.container.style.visibility === ''
			);
	}

	public update (): void {
		this.updateContent();
		this.updateMetadata();
		this.updateLayout();
		this.updatePosition();
	}

	private showMarker (): void {
		if (this.sectionProperties.commentMarkerSubSection != null) {
			this.sectionProperties.commentMarkerSubSection.showSection = true;
			this.sectionProperties.commentMarkerSubSection.onSectionShowStatusChange();
			this.setShowSection(true);
		}
		if (this.sectionProperties.commentAnchorAreaSubSection != null) {
			this.sectionProperties.commentAnchorAreaSubSection.showSection = true;
			this.sectionProperties.commentAnchorAreaSubSection.onSectionShowStatusChange();
		}
	}

	private hideMarker (): void {
		if (this.sectionProperties.commentMarkerSubSection != null) {
			this.sectionProperties.commentMarkerSubSection.showSection = false;
			this.sectionProperties.commentMarkerSubSection.onSectionShowStatusChange();
			this.setShowSection(false);
		}
		if (this.sectionProperties.commentAnchorAreaSubSection != null) {
			this.sectionProperties.commentAnchorAreaSubSection.showSection = false;
			this.sectionProperties.commentAnchorAreaSubSection.onSectionShowStatusChange();
		}
	}

	private showWriter() {
		if (!this.isCollapsed || this.isSelected()) {
			this.sectionProperties.container.style.visibility = '';
			this.sectionProperties.container.style.display = '';
		}
		if (this.sectionProperties.data.resolved !== 'true' || this.sectionProperties.commentListSection.sectionProperties.showResolved) {
			window.L.DomUtil.addClass(this.sectionProperties.container, 'cool-annotation-collapsed-show');
			this.sectionProperties.showSelectedCoordinate = true;
		}
		this.sectionProperties.contentNode.style.display = '';
		this.sectionProperties.nodeModify.style.display = 'none';
		this.sectionProperties.nodeReply.style.display = 'none';
		this.sectionProperties.collapsedInfoNode.style.visibility = '';
		this.cachedIsEdit = false;
		this.setContainerPos(true);
	}

	private showCalc() {
		this.sectionProperties.container.style.display = '';
		this.sectionProperties.contentNode.style.display = '';
		this.sectionProperties.nodeModify.style.display = 'none';
		this.sectionProperties.nodeReply.style.display = 'none';
		this.cachedIsEdit = false;

		this.positionCalcComment();
		if (!(<any>window).mode.phoneView()) {
			this.sectionProperties.commentListSection.select(this);
		}
		this.sectionProperties.container.style.visibility = '';
	}

	public getCommentWidth() {
		// note: getComputedStyle can be an exceptional bottle-neck with many comments
		return parseFloat(getComputedStyle(this.sectionProperties.container).width) * app.dpiScale;
	}

	public positionCalcComment(): void {
		if (!(<any>window).mode.phoneView()) {
			const cellSize = this.calcOptimumSizeForCalc()[0];
			const startX = this.isCalcRTL()
				? this.myTopLeft[0] - cellSize - this.getCommentWidth() + 3
				: this.myTopLeft[0] + cellSize - 3;

			var pos: Array<number> = [Math.round(startX / app.dpiScale), Math.round(this.myTopLeft[1] / app.dpiScale)];
			this.sectionProperties.container.style.transform = 'translate3d(' + pos[0] + 'px, ' + pos[1] + 'px, 0px)';
		}
	}

	// True when the comment was put on display, false when it belongs to another
	// slide or page and was left alone.
	private showImpressDraw(): boolean {
		if (!this.isInsideActivePart())
			return false;

		this.sectionProperties.container.style.display = '';
		this.sectionProperties.nodeModify.style.display = 'none';
		this.sectionProperties.nodeReply.style.display = 'none';
		this.sectionProperties.contentNode.style.display = '';
		this.cachedIsEdit = false;
		this.setContainerPos(true);
		if (this.isSelected() || !this.isCollapsed) {
			this.sectionProperties.container.style.visibility = '';
		}
		else {
			this.sectionProperties.container.style.visibility = 'hidden';
		}
		window.L.DomUtil.addClass(this.sectionProperties.container, 'cool-annotation-collapsed-show');
		return true;
	}

	public setLayoutClass(): void {
		this.sectionProperties.container.classList.remove('tracked-deleted-comment-show');
		this.sectionProperties.container.classList.remove('tracked-deleted-comment-hide');

		var showTrackedChanges: boolean = this.map['stateChangeHandler'].getItemValue('.uno:ShowTrackedChanges') === 'true';
		var layoutClass: string = showTrackedChanges ? 'tracked-deleted-comment-show' : 'tracked-deleted-comment-hide';
		if (this.sectionProperties.data.layoutStatus === CommentLayoutStatus.DELETED) {
			this.sectionProperties.container.classList.add(layoutClass);
		}
		this.updateRemovedField();
	}

	public show(): void {
		this.doPendingInitializationInView(true /* force */);

		if (this.hidden === false && !this.isEdit()) return;

		// A marker belongs on the page its comment is anchored to. The
		// file-based view has every page on display at once, so every marker is
		// on screen there; otherwise the current slide carries the markers.
		if (this.isInsideActivePart() || app.file.fileBasedView)
			this.showMarker();

		// On mobile, container shouldn't be 'document-container', but it is 'document-container' on initialization. So we hide the comment until comment wizard is opened.
		if ((<any>window).mode.phoneView() && this.sectionProperties.container.parentElement === document.getElementById('document-container'))
			this.sectionProperties.container.style.visibility = 'hidden';

		if (cool.CommentSection.commentWasAutoAdded)
			return;

		// We don't cache the hidden state for spreadsheets. Only one comment can be
		// visible and they're hidden when scrolling, so it's easier this way.
		if (app.map._docLayer._docType === 'text') {
			this.showWriter();
			this.hidden = false;
		} else if (app.map._docLayer._docType === 'presentation' || app.map._docLayer._docType === 'drawing') {
			// The flag holds whether the box ended up on display. A comment
			// anchored to another slide or page keeps its box closed, so it
			// stays hidden.
			this.hidden = !this.showImpressDraw();
		} else if (app.map._docLayer._docType === 'spreadsheet')
			this.showCalc();

		this.setLayoutClass();
	}

	private hideWriter() {
		this.sectionProperties.container.style.visibility = 'hidden';
		this.sectionProperties.nodeModify.style.display = 'none';
		this.sectionProperties.nodeReply.style.display = 'none';
		this.sectionProperties.showSelectedCoordinate = false;
		window.L.DomUtil.removeClass(this.sectionProperties.container, 'cool-annotation-collapsed-show');
		this.cachedIsEdit = false;
		this.setContainerPos(true);
		this.hidden = true;
	}

	private hideCalc() {
		if (!(<any>window).mode.phoneView())
			this.sectionProperties.container.style.visibility = 'hidden';
		this.sectionProperties.nodeModify.style.display = 'none';
		this.sectionProperties.nodeReply.style.display = 'none';
		this.cachedIsEdit = false;

		if (this.sectionProperties.commentListSection.sectionProperties.selectedComment === this)
			this.sectionProperties.commentListSection.sectionProperties.selectedComment = null;
	}

	private hideImpressDraw() {
		// While comments as a whole are hidden, a comment on the current slide or page is hidden
		// along with its marker, the same as a comment on any other slide or page.
		if (!this.isInsideActivePart()
			|| this.sectionProperties.commentListSection.sectionProperties.show === false) {
			this.sectionProperties.container.style.display = 'none';
			this.hideMarker();
		}
		else {
			this.sectionProperties.container.style.display = '';
			if (this.isCollapsed)
				this.sectionProperties.container.style.visibility = 'hidden';

			this.sectionProperties.nodeModify.style.display = 'none';
			this.sectionProperties.nodeReply.style.display = 'none';
			this.cachedIsEdit = false;
			this.setContainerPos(true);
		}
		window.L.DomUtil.removeClass(this.sectionProperties.container, 'cool-annotation-collapsed-show');
		this.hidden = true;
	}

	public isAuthor(): boolean {
		return this.map.getViewName(app.map._docLayer._viewId) === this.sectionProperties.data.author;
	}

	public canRemove(): boolean {
		return this.isAuthor() || !this.map.isReadOnlyMode();
	}

	public canModerate(): boolean {
		return this.isAuthor() || app.isCommentEditingAllowed();
	}

	// check if this is "our" autosaved comment
	// core is not aware it's autosaved one so use this simplified detection based on content
	public isAutoSaved (): boolean {
		var autoSavedComment = cool.CommentSection.autoSavedComment;
		if (!autoSavedComment)
			return false;

		return this.isAuthor();
	}

	public hide (): void {
		if (this.hidden === true || this.isEdit()) {
			return;
		}

		if (this.sectionProperties.data.id === 'new') {
			this.sectionProperties.commentListSection.removeItem(this.sectionProperties.data.id);
			return;
		}

		if (app.map._docLayer._docType === 'text')
			this.hideWriter();
		else if (app.map._docLayer._docType === 'spreadsheet')
			this.hideCalc();
		else if (app.map._docLayer._docType === 'presentation' || app.map._docLayer._docType === 'drawing')
			this.hideImpressDraw();
	}

	public isInsideActivePart(): boolean {
		// Impress and Draw only.
		return this.sectionProperties.partIndex === app.map._docLayer._selectedPart;
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	private menuOnMouseClick (e: any): void {
		this.openContextMenu();
		window.L.DomEvent.stopPropagation(e);
	}

	private onEditComment (e: any): void {
		this.sectionProperties.commentListSection.modify(this);
		window.L.DomEvent.stopPropagation(e);
	}

	private editOnKeyPress (e: any): void {
		if (e.code === 'Space' || e.code === 'Enter')
		{
			this.onEditComment(e);
			window.L.DomEvent.stopPropagation(e);
		}
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	private menuOnKeyPress (e: any): void {
		if (e.code === 'Space' || e.code === 'Enter')
			this.openContextMenu();
		window.L.DomEvent.stopPropagation(e);
	}

	private openContextMenu (): void {
		const listSection = this.sectionProperties.commentListSection;
		const data = this.sectionProperties.data;
		const docLayer = app.map._docLayer;
		const entries: Array<any> = [];
		let pos = 0;
		// Honor Hide_Command for entries that map to a UNO command, so a host
		// can suppress comment-dialog actions the same way it suppresses
		// menubar / toolbar items.
		const isShown = (uno: string): boolean =>
			app.map.uiManager.isCommandVisible(uno);

		if (data.trackchange) {
			entries.push({ text: _('Comment'), type: 'action', id: 'modify', pos: String(pos++) });
		} else {
			const isAuthor = this.isAuthor();
			const canRemove = this.canRemove();
			const canModerate = this.canModerate();
			const removeUno = docLayer._docType === 'text' ? '.uno:DeleteComment'
				: (docLayer._docType === 'spreadsheet' ? '.uno:DeleteNote'
					: '.uno:DeleteAnnotation');

			if (isAuthor && isShown('.uno:EditAnnotation'))
				entries.push({ text: _('Modify'), type: 'action', id: 'modify', pos: String(pos++) });

			if (docLayer._docType === 'text' && isShown('.uno:ReplyComment'))
				entries.push({ text: _('Reply'), type: 'action', id: 'reply', pos: String(pos++) });

			if (canRemove && isShown(removeUno))
				entries.push({ text: _('Remove'), type: 'action', id: 'remove', pos: String(pos++) });

			if (docLayer._docType === 'text' && this.isRootComment() && canRemove
				&& isShown('.uno:DeleteCommentThread'))
				entries.push({ text: _('Remove Thread'), type: 'action', id: 'removeThread', pos: String(pos++) });

			const isNonWriterComponent = ['spreadsheet', 'drawing', 'presentation'].includes(docLayer._docType);
			if (canModerate
				&& (docLayer._docType === 'text' || (isNonWriterComponent && data.threaded))
				&& isShown('.uno:ResolveComment'))
				entries.push({
					text: data.resolved === 'false' ? _('Resolve') : _('Unresolve'),
					type: 'action', id: 'resolve', pos: String(pos++),
				});

			if (docLayer._docType === 'text' && this.isRootComment() && canModerate
				&& isShown('.uno:ResolveCommentThread'))
				entries.push({
					text: listSection.isThreadResolved(this) ? _('Unresolve Thread') : _('Resolve Thread'),
					type: 'action', id: 'resolveThread', pos: String(pos++),
				});

			if (docLayer._docType === 'text' && !this.isRootComment() && isAuthor
				&& isShown('.uno:PromoteComment'))
				entries.push({ text: _('Promote to top comment'), type: 'action', id: 'promote', pos: String(pos++) });

			if (docLayer._docType === 'text' && !window.mode.phoneView()) {
				const isShownBig = listSection.isShownBig(this);
				entries.push({
					text: isShownBig ? _('Show on the side') : _('Open in full view'),
					type: 'action', id: 'showBigger', pos: String(pos++),
				});
			}

			if ((docLayer._docType === 'text' || docLayer._docType === 'spreadsheet')
				&& !window.mode.phoneView())
				entries.push({ text: _('Show in navigator'), type: 'action', id: 'showInNavigator', pos: String(pos++) });
		}

		if (entries.length === 0)
			return;

		const menuEl = this.sectionProperties.menu;
		menuEl._onDropDown = function (open: boolean) {
			this.sectionProperties.contextMenu = open;
		}.bind(this);

		if (window.mode.phoneView()) {
			const menu: any[] = [];
			entries.forEach((entry: any) => {
				menu.push({
					name: entry.text,
					command: entry.text,
					callback: () => {
						this.handleMenuAction(entry.id);
						if (entry.id !== 'reply' && entry.id !== 'modify')
							app.map.uiManager.mobileWizard?.goLevelUp();
					},
				});
			});
			const menuData =
				window.L.Control.JSDialogBuilder.getMenuStructureForMobileWizard(
					menu,
					true,
					'',
				);
			app.map.fire('mobilewizard', { data: menuData });
			return;
		}

		const dropdownId = 'comment-menu-' + data.id;
		const callback = function (_objectType: string, eventType: string, _object: any, _data: any, entry: any) {
			if (eventType !== 'selected')
				return false;
			// reply and modify set focus on the comment textbox
			// tell the dropdown not to restore focus in those cases
			const focusHandled = entry?.id === 'reply' || entry?.id === 'modify';
			JSDialog.CloseDropdown(dropdownId, focusHandled);
			this.handleMenuAction(entry?.id);
			return true;
		}.bind(this);

		JSDialog.OpenDropdown(
			dropdownId,
			menuEl,
			entries,
			callback,
			'',
			false,
			false,
			true,
		);
	}

	private handleMenuAction (id: string): void {
		const listSection = this.sectionProperties.commentListSection;
		switch (id) {
		case 'modify': listSection.modify(this); break;
		case 'reply': listSection.reply(this); break;
		case 'remove': listSection.remove(this.sectionProperties.data.id); break;
		case 'removeThread': listSection.removeThread(this.sectionProperties.data.id); break;
		case 'resolve': listSection.resolve(this); break;
		case 'resolveThread': listSection.resolveThread(this); break;
		case 'promote': listSection.promote(this); break;
		case 'showBigger': listSection.toggleShowBigger(this); break;
		case 'showInNavigator': listSection.showInNavigator(this); break;
		}
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	private onMouseClick (e: any): void {
		if (((<any>window).mode.phoneView() || (<any>window).mode.tabletView())
			&& this.map.getDocType() == 'spreadsheet'
			&& !this.map.uiManager.mobileWizard.isOpen()) {
			this.hide();
		}
		window.L.DomEvent.stopPropagation(e);
		this.sectionProperties.commentListSection.click(this);
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	public onCommentKeyDown(e: KeyboardEvent): void {
		if (!(<any>window).mode.desktopView()) {
			return;
		}

		if (e.key !== 'Escape')
			this.clearStatus(); // the Escape hint is stale after any other key

		if (this.isCtrlEnter(e)) {
			e.preventDefault();
			e.stopPropagation();
			this.handleCommentCtrlEnter(e);
			return;
		}

		if (e.altKey && !e.ctrlKey && !e.shiftKey && !e.metaKey && e.key === 'F12') {
			// back to the caret, which Alt+F12 and the Navigator leave at the anchor
			e.preventDefault();
			e.stopPropagation();
			app.map.focus();
			return;
		}

		if (e.key === 'Tab' && this.isEdit()) {
			this.cycleEditFocus(e);
			return;
		}

		if (e.key === 'F6' && !this.sectionProperties.nodeModifyText.contains(e.target as Node)
			&& !this.sectionProperties.nodeReplyText.contains(e.target as Node)) {
			window.KeyboardShortcuts.processEvent(app.UI.language.fromURL, e);
			return;
		}

		if (!this.isEdit() && this.moveFocusByKey(e))
			return;

		if (e.key === 'Escape') {
			// When a comment is being edited and focus is in the textbox,
			// Esc should not close it but mark it with attention, unless
			// closing it discards nothing.
			const editingComment = this.isEdit() ? this : Comment.isAnyEdit();
			if (editingComment) {
				e.preventDefault();
				e.stopPropagation();
				if (!editingComment.hasUnsavedText()) {
					editingComment.handleCancelCommentButton(e);
					return;
				}
				this.sectionProperties.commentListSection
					.addCommentAttention(editingComment);
				editingComment.announceUnsavedText();
			}
			return;
		}

		if (e.keyCode === 33 || e.keyCode === 34) {
			this.handleCommentPageNav(e);
			return;
		}
	}

	public getTabStops(): HTMLElement[] {
		const candidates = this.sectionProperties.container.querySelectorAll('button, a[href], [tabindex="0"]');
		return (Array.from(candidates) as HTMLElement[]).filter((element) =>
			element.getClientRects().length > 0 && !element.closest('.cool-annotation-edit'));
	}

	public focusTabStop(stop: 'first' | 'last' | 'body'): void {
		const stops = this.getTabStops();
		let element: HTMLElement = stop === 'first' ? stops[0] : stops[stops.length - 1];
		if (stop === 'body' && stops.includes(this.sectionProperties.contentNode))
			element = this.sectionProperties.contentNode;
		if (!element)
			return;
		element.focus({ preventScroll: true });
		this.scrollDocumentToShow(element.getBoundingClientRect());
	}

	private moveFocusByKey(e: KeyboardEvent): boolean {
		if (e.ctrlKey || e.altKey || e.metaKey)
			return false;
		const isTab = e.key === 'Tab';
		const isArrow = (e.key === 'ArrowDown' || e.key === 'ArrowUp') && !e.shiftKey;
		if (!isTab && !isArrow)
			return false;

		const commentList = this.sectionProperties.commentListSection;
		if (!commentList.getNavigableComments().includes(this))
			return false;

		const stops = this.getTabStops();
		const current = stops.indexOf(e.target as HTMLElement);
		if (current === -1)
			return false;

		const forward = isTab ? !e.shiftKey : e.key === 'ArrowDown';
		const content = this.sectionProperties.contentNode;
		if (isArrow && e.target === content) {
			const canScroll = forward
				? content.scrollTop + content.clientHeight < content.scrollHeight - 1
				: content.scrollTop > 0;
			if (canScroll)
				return false;
		}

		e.preventDefault();
		e.stopPropagation();

		const nextStop = isTab ? stops[current + (forward ? 1 : -1)] : null;
		if (nextStop) {
			nextStop.focus({ preventScroll: true });
			this.scrollDocumentToShow(nextStop.getBoundingClientRect());
			return true;
		}

		const next = commentList.getAdjacentComment(this, forward ? 1 : -1);
		if (next)
			commentList.focusComment(next, isArrow ? 'body' : (forward ? 'first' : 'last'));
		else if (isTab)
			app.map.focus();
		return true;
	}

	public scrollDocumentToShowRight(): void {
		const rect = this.sectionProperties.wrapper.getBoundingClientRect();
		const documentRect = document.getElementById('document-container').getBoundingClientRect();
		const margin = this.sectionProperties.commentListSection.sectionProperties.columnEndMargin;
		const offset = rect.right + margin - documentRect.right;
		if (offset > 0)
			app.activeDocument.activeLayout.scroll(Math.ceil(offset * app.dpiScale), 0);
	}

	private scrollDocumentToShow(rect: DOMRect): void {
		const documentRect = document.getElementById('document-container').getBoundingClientRect();
		const margin = this.sectionProperties.commentListSection.sectionProperties.marginY / app.dpiScale;
		let offset = 0;
		if (rect.top < documentRect.top + margin)
			offset = rect.top - documentRect.top - margin;
		else if (rect.bottom > documentRect.bottom - margin)
			offset = Math.min(rect.bottom - documentRect.bottom + margin, rect.top - documentRect.top - margin);
		if (offset !== 0)
			app.activeDocument.activeLayout.scroll(0, Math.round(offset * app.dpiScale));
	}

	// Tab/Shift+Tab within the modify or reply pane cycles between the text
	// area and its own buttons, rather than leaving the popup - the "..."
	// menu button in the comment's author row stays out of this order since
	// it belongs to the view pane, not the pane currently being edited.
	private cycleEditFocus(e: KeyboardEvent): void {
		const props = this.sectionProperties;
		const inReply = props.nodeReply.style.display !== 'none';
		const order = inReply
			? [props.nodeReplyText, props.cancelReplyButton, props.replyButton]
			: [props.nodeModifyText, props.cancelButton, props.saveButton];

		const current = order.indexOf(document.activeElement as HTMLElement);
		if (current === -1)
			return;

		e.preventDefault();
		e.stopPropagation();
		const next = (current + (e.shiftKey ? -1 : 1) + order.length) % order.length;
		order[next].focus();
	}

	/**
	 * Workaround for Chrome desktop bug where PageUp/PageDown in a textarea
	 * scrolls the page instead of moving the caret.
	 * https://issues.chromium.org/issues/41417806
	 */
	private handleCommentPageNav(e: KeyboardEvent): void {
		window.L.DomEvent.preventDefault(e);
		const target = e.target as HTMLTextAreaElement;
		const pos = e.keyCode === 33 ? 0 : target.textLength;
		const currentPos = target.selectionStart;
		if (e.shiftKey) {
			const [start, end] = currentPos <= pos
				? [currentPos, pos]
				: [pos, currentPos];
			target.setSelectionRange(
				start, end,
				currentPos > pos ? 'backward' : 'forward');
		} else {
			target.setSelectionRange(pos, pos);
		}
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	public handleReplyCommentButton (e: any): void {
		cool.CommentSection.autoSavedComment = null;
		cool.CommentSection.commentWasAutoAdded = false;
		this.textAreaInput(null);
		this.onReplyClick(e);
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	public onReplyClick (e: any): void {
		window.L.DomEvent.stopPropagation(e);
		if ((<any>window).mode.phoneView()) {
			this.sectionProperties.data.reply = this.sectionProperties.data.text;
			this.sectionProperties.commentListSection.saveReply(this);
		} else {
			this.removeLastBRTag(this.sectionProperties.nodeReplyText);
			this.sectionProperties.data.reply = this.sectionProperties.nodeReplyText.innerText;
			this.sectionProperties.data.html = this.sectionProperties.nodeReplyText.innerHTML;
			// Assigning an empty string to .innerHTML property in some browsers will convert it to 'null'
			// While in browsers like Chrome and Firefox, a null value is automatically converted to ''
			// Better to assign '' here instead of null to keep the behavior same for all
			this.sectionProperties.nodeReplyText.innerText = '';
			this.show();
			this.sectionProperties.commentListSection.saveReply(this);
		}
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	public handleCancelCommentButton (e: any): void {
		if (cool.CommentSection.commentWasAutoAdded) {
			app.sectionContainer.getSectionWithName(app.CSections.CommentList.name).remove(this.sectionProperties.data.id);
		}

		if (cool.CommentSection.autoSavedComment) {
			this.sectionProperties.contentText.origText = this.sectionProperties.contentText.uneditedText;
			this.sectionProperties.contentText.uneditedText = null;
			this.sectionProperties.contentText.origHTML = this.sectionProperties.contentText.uneditedHTML;
			this.sectionProperties.contentText.uneditedHTML = null;
		}

		// These lines are repeated in onCancelClick,
		// it makes things simple by not adding so many condition for different apps and different situation
		// It is mandatory to change these values before handleSaveCommentButton is called
		// calling handleSaveCommentButton in onCancelClick causes problem because that is also called from many other events/function (i.e: onPartChange)
		if (this.sectionProperties.contentText.origHTML) {
			// eslint-disable-next-line no-restricted-syntax -- sanitized markup
			this.sectionProperties.nodeModifyText.innerHTML = app.LOUtil.sanitize(this.sectionProperties.contentText.origHTML);
		}
		else {
			this.sectionProperties.nodeModifyText.innerText = this.sectionProperties.contentText.origText;
		}
		this.sectionProperties.nodeReplyText.innerText = '';

		if (cool.CommentSection.autoSavedComment)
			this.handleSaveCommentButton(e);

		this.onCancelClick(e);
		if (app.map._docLayer._docType === 'spreadsheet')
			this.hideCalc();
		cool.CommentSection.commentWasAutoAdded = false;
		cool.CommentSection.autoSavedComment = null;
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	public onCancelClick (e: any): void {
		if (e)
			window.L.DomEvent.stopPropagation(e);
		if (this.sectionProperties.contentText.origHTML) {
			// eslint-disable-next-line no-restricted-syntax -- sanitized markup
			this.sectionProperties.nodeModifyText.innerHTML = app.LOUtil.sanitize(this.sectionProperties.contentText.origHTML);
		}
		else {
			this.sectionProperties.nodeModifyText.innerText = this.sectionProperties.contentText.origText;
		}
		this.sectionProperties.nodeReplyText.innerText = '';
		if (app.map._docLayer._docType !== 'spreadsheet')
			this.show();
		this.sectionProperties.commentListSection.cancel(this);
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	public handleSaveCommentButton (e: any): void {
		cool.CommentSection.autoSavedComment = null;
		cool.CommentSection.commentWasAutoAdded = false;
		this.sectionProperties.contentText.uneditedText = null;
		this.sectionProperties.contentText.uneditedHTML = null;
		this.textAreaInput(null);
		this.onSaveComment(e);
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	public onSaveComment (e: any): void {
		this.sectionProperties.commentContainerRemoved = true;
		window.L.DomEvent.stopPropagation(e);
		this.removeLastBRTag(this.sectionProperties.nodeModifyText);
		this.sectionProperties.data.text = this.sectionProperties.nodeModifyText.innerText;
		this.sectionProperties.data.html = this.sectionProperties.nodeModifyText.innerHTML;
		this.updateContent();
		this.updateMetadata();
		if (!cool.CommentSection.autoSavedComment)
			this.show();
		this.sectionProperties.commentListSection.save(this);
	}

	// for some reason firefox adds <br> at of the end of text in contenteditable div
	// there have been similar reports: https://bugzilla.mozilla.org/show_bug.cgi?id=1615852
	private removeLastBRTag(element: HTMLElement) {
		if (!window.L.Browser.gecko)
			return;
		const last = element.lastChild;
		if (last && last.nodeName === 'BR') // a <br> elsewhere is a line break of the text
			last.remove();
	}

	private hasUnsavedText(): boolean {
		// Cancel deletes an autosaved new comment and reverts an autosaved edit
		if (cool.CommentSection.autoSavedComment || cool.CommentSection.commentWasAutoAdded)
			return true;
		const props = this.sectionProperties;
		if (props.nodeReply.style.display !== 'none')
			return props.nodeReplyText.innerText.trim() !== '';
		return this.isModifiedTextChanged();
	}

	private isModifiedTextChanged(): boolean {
		const props = this.sectionProperties;
		// a new comment has no original text; one without HTML, as in Impress, has text only
		const origHTML = props.contentText.origHTML || '';
		if (origHTML) {
			const node = props.nodeModifyText.cloneNode(true) as HTMLElement;
			this.removeLastBRTag(node);
			return origHTML !== node.innerHTML;
		}
		// innerText has line breaks and single spaces only where the element is laid out
		const text = (s: string) => s.replace(/[ \t]+/g, ' ').replace(/ ?\n ?/g, '\n').trim();
		return text(props.contentText.origText || '') !== text(props.nodeModifyText.innerText);
	}

	private announceUnsavedText(): void {
		const props = this.sectionProperties;
		const cancel = props.nodeReply.style.display !== 'none' ? props.cancelReplyButton : props.cancelButton;
		const status = props.statusNode;
		// a live region is announced on a change, so empty it for a repeated Escape
		this.clearStatus();
		props.statusTimer = setTimeout(() => {
			status.textContent = _('Press Ctrl + Enter to post, or %1 to discard').replace('%1', cancel.value);
		}, 100);
	}

	private clearStatus(): void {
		clearTimeout(this.sectionProperties.statusTimer);
		this.sectionProperties.statusNode.textContent = '';
	}

	private isNodeEmpty(): boolean {
		this.removeLastBRTag(this.sectionProperties.nodeModifyText);
		if (this.sectionProperties.nodeModifyText.innerText == "" &&
			this.sectionProperties.nodeModifyText.innerHTML == "")
			return true;
		return false;
	}

	private updateControl(
		button: HTMLButtonElement | null,
		label: string,
		className: string
	): void {
		if (button) {
			button.value = label;
			button.classList.add(className);
		}
	}

	private updateSaveControls() {
		this.updateControl(this.sectionProperties.saveButton, _('Saved'), 'annotation-button-autosaved');
		this.updateControl(this.sectionProperties.cancelButton, _('Delete'), 'annotation-button-delete');
	}

	private updateReplyControls() {
		this.updateControl(this.sectionProperties.replyButton, _('Saved'), 'annotation-button-autosaved');
		this.updateControl(this.sectionProperties.cancelReplyButton, _('Delete'), 'annotation-button-delete');
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	public onLostFocus (e: any): void {

		if (!this.isEdit() || this.sectionProperties.container.contains(e.relatedTarget))
			return;
		// The card loses the focus while the layout moves it into or out of a
		// page's box. The user has not left it.
		if (this.sectionProperties.commentListSection.movingCards)
			return;
		if (this.sectionProperties.nodeReply.contains(e.target)) {
			this.onLostFocusReply(e);
			return;
		}

		if (app.map._docLayer._docType === 'text' && this.map.mention?.isTypingMention()) {
			return;
		}
		if (!this.sectionProperties.commentContainerRemoved) {
			$(this.sectionProperties.container).removeClass('annotation-active reply-annotation-container modify-annotation-container');
			if (this.isModifiedTextChanged()) {
				if(!document.hasFocus())
					app.definitions.CommentSection.needFocus = this;
				if (!this.sectionProperties.contentText.uneditedHTML)
					this.sectionProperties.contentText.uneditedHTML = this.sectionProperties.contentText.origHTML;
				if (!this.sectionProperties.contentText.uneditedText)
					this.sectionProperties.contentText.uneditedText = this.sectionProperties.contentText.origText;
				cool.CommentSection.autoSavedComment = this;
				this.onSaveComment(e);
			}
			else if (this.containerObject.testing) {
				var insertButton = document.getElementById('menu-insertcomment');
				if (insertButton) {
					if (window.getComputedStyle(insertButton).display === 'none') {
						this.onCancelClick(e);
					}
				}
			}
			else if (app.map._docLayer._docType === 'text' && this.isNodeEmpty())
				this.onCancelClick(e);
		}
	}

	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	public onLostFocusReply (e: any): void {
		if (app.map._docLayer._docType === 'text' && this.map.mention?.isTypingMention()) {
			return;
		}
		if (this.sectionProperties.nodeReplyText.innerText !== '') {
			if(!document.hasFocus())
				app.definitions.CommentSection.needFocus = this;
			if (!this.sectionProperties.contentText.uneditedHTML)
				this.sectionProperties.contentText.uneditedHTML = this.sectionProperties.contentText.origHTML;
			if (!this.sectionProperties.contentText.uneditedText)
				this.sectionProperties.contentText.uneditedText = this.sectionProperties.contentText.origText;
			cool.CommentSection.autoSavedComment = this;
			this.onReplyClick(e);
		}
		else {
			this.sectionProperties.nodeReply.style.display = 'none';
			if (!this.sectionProperties.nodeModify || this.sectionProperties.nodeModify.style.display === 'none') {
				this.cachedIsEdit = false;
				if (app.map._docLayer._docType !== 'spreadsheet') {
					this.setContainerPos(true);
				}
			}
		}
	}

	private resetControl(
		button: HTMLButtonElement | null,
		label: string,
		className: string
	): void {
		if (button) {
			button.value = label;
			button.classList.remove(className);
		}
	}

	private resetSaveControls(): void {
		this.resetControl(this.sectionProperties.saveButton, _('Save'), 'annotation-button-autosaved');
		this.resetControl(this.sectionProperties.cancelButton, _('Cancel'), 'annotation-button-delete');
	}

	private resetReplyControls(): void {
		this.resetControl(this.sectionProperties.replyButton, _('Reply'), 'annotation-button-autosaved');
		this.resetControl(this.sectionProperties.cancelReplyButton, _('Cancel'), 'annotation-button-delete');
	}

	public focus (): void {
		this.sectionProperties.container.classList.add('annotation-active');
		this.sectionProperties.nodeModifyText.focus({ focusVisible: true, preventScroll: true });
		this.sectionProperties.nodeReplyText.focus({ focusVisible: true, preventScroll: true });

		// set cursor at the last position on refocus after autosave
		if (this.isModifying() && this.sectionProperties.nodeModifyText.childNodes.length > 0) {
			var range = document.createRange()
			var sel = document.getSelection()
			range.setStartAfter(this.sectionProperties.nodeModifyText.lastChild)
			range.collapse(true)
			sel.removeAllRanges()
			sel.addRange(range)
		}

		if (document.activeElement === this.sectionProperties.nodeModifyText || document.activeElement === this.sectionProperties.nodeReplyText)
			(document.activeElement as HTMLElement).focus({ focusVisible: true, preventScroll: true });

		this.resetSaveControls();
		this.resetReplyControls();
	}

	public focusLost (): void {
		this.updateSaveControls();
		this.updateReplyControls();
	}

	public reply (): Comment {
		this.sectionProperties.container.classList.add('reply-annotation-container');
		this.sectionProperties.container.style.visibility = '';
		this.sectionProperties.contentNode.style.display = '';
		this.sectionProperties.nodeModify.style.display = 'none';
		this.sectionProperties.nodeReply.style.display = '';
		this.cachedIsEdit = true;
		if (app.map._docLayer._docType !== 'spreadsheet') {
			this.setContainerPos(true);
		}
		return this;
	}

	public edit (): Comment {
		this.doPendingInitializationInView(true /* force */);
		this.sectionProperties.container.classList.add('modify-annotation-container');
		this.sectionProperties.nodeModify.style.display = '';
		this.sectionProperties.nodeReply.style.display = 'none';
		this.sectionProperties.container.style.visibility = '';
		this.sectionProperties.contentNode.style.display = 'none';
		this.cachedIsEdit = true;
		if (app.map._docLayer._docType !== 'spreadsheet') {
			this.setContainerPos(true);
		}
		return this;
	}

	public isEdit (): boolean {
		return this.cachedIsEdit;
	}

	public isModifying(): boolean {
		return !this.pendingInit && this.sectionProperties.nodeModify && this.sectionProperties.nodeModify.style.display !== 'none';
	}

	public static isAnyEdit (): Comment {
		var section = app.sectionContainer && app.sectionContainer instanceof CanvasSectionContainer ?
			app.sectionContainer.getSectionWithName(app.CSections.CommentList.name) : null;
		if (!section) {
			return null;
		}

		var commentList = section.sectionProperties.commentList;
		for (var i in commentList) {
			var modifyNode = commentList[i].sectionProperties.nodeModify;
			var replyNode = commentList[i].sectionProperties.nodeReply;
			if (!commentList[i].pendingInit &&
				((modifyNode && modifyNode.style.display !== 'none') ||
				(replyNode && replyNode.style.display !== 'none')))
					return commentList[i];
		}
		return null;
	}

	public static isAnyFocus(): boolean {
		const comment_: Comment = Comment.isAnyEdit();

		// We have a comment in edit mode. Is it focused?
		if (comment_ && (document.activeElement === comment_.sectionProperties.nodeModifyText || document.activeElement === comment_.sectionProperties.nodeReplyText))
			return true;

		return false;
	}

	public isDisplayed (): boolean {
		return (this.sectionProperties.container.style && this.sectionProperties.container.style.visibility === '');
	}

	public onResize (): void {
		this.updatePosition();
	}

	private isSelected(): boolean {
		return this.sectionProperties.commentListSection.sectionProperties.selectedComment === this;
	}

	/*
		point is the core pixel coordinate of the cursor.
		Not adjusted according to the view.
		For adjusting, we need to take document top left and documentAnchor top left into account.
		No need to do that for now.
	*/
	private checkIfCursorIsOnThisCommentWriter(newPosition: cool.SimpleRectangle) {
		if (this.sectionProperties.commentListSection.sectionProperties.show == false)
			return;
		if (this.sectionProperties.commentListSection.cursorMovedByRemove)
			return;

		const rectangles: cool.SimpleRectangle[] = this.sectionProperties.data.rectangles;

		for (var i: number = 0; i < rectangles.length; i++) {
			if (rectangles[i].containsPoint([newPosition.x1, newPosition.y1])) {
				if (!this.isSelected())
					this.sectionProperties.commentListSection.selectById(this.sectionProperties.data.id);

				this.stopPropagating();
				return;
			}
		}

		// If we are here, this comment is not selected.
		if (this.isSelected()) {
			if (this.isCollapsed)
				this.setCollapsed();
			this.sectionProperties.commentListSection.unselect();
		}
	}

	/// This event is Writer-only. Fired by CanvasSectionContainer.
	public onCursorPositionChanged(newPosition: cool.SimpleRectangle): void {
		if (this.sectionProperties.data.rectangles) {
			this.checkIfCursorIsOnThisCommentWriter(newPosition);
		}
	}

	/// This event is Calc-only. Fired by CanvasSectionContainer.
	// eslint-disable-next-line @typescript-eslint/explicit-module-boundary-types
	public onCellAddressChanged(): void {
		if (this.sectionProperties.data.rectangles) {
			if (this.sectionProperties.data.rectangles[0].containsPoint(app.calc.cellCursor.rectangle.center))
				this.sectionProperties.commentListSection.sectionProperties.calcCurrentComment = this;
			else if (this.isSelected()) {
				if (!this.sectionProperties.commentListSection.sectionProperties.doNotHideCommentTimer) {
					this.hide();
					this.sectionProperties.commentListSection.sectionProperties.calcCurrentComment = null;
				}
			}
			else if (this.sectionProperties.commentListSection.sectionProperties.calcCurrentComment == this)
				this.sectionProperties.commentListSection.sectionProperties.calcCurrentComment = null;
		}
	}

	private sendClickToCore(point: cool.SimplePoint, count: number) {
		/*
			On Calc, comments are shown when user focuses to the cell or moves the mouse pointer over the cell.
			Comment class (this class) covers the cell area. So the document is blocked now.
			We need to pass the click and double click events to the document.
		*/
		app.map._docLayer._postMouseEvent('buttondown', point.x, point.y, count, 1, 0);
		app.map._docLayer._postMouseEvent('buttonup', point.x, point.y, count, 1, 0);
		app.map.focus();
	}

	public onClick (point: cool.SimplePoint, e: MouseEvent): void {
		const docType = app.map._docLayer._docType;

		if (['presentation', 'drawing'].includes(docType)) {
			app.console.debug('comment card clicked: ' + this.sectionProperties.data.id
				+ ' card at ' + this.position + ' click at ' + point.pX + ',' + point.pY);
			this.sectionProperties.commentListSection.selectById(this.sectionProperties.data.id);
			// This click selected the comment. Stop it from reaching the document
			// view, where the canvas-targeted listener would treat it as a click
			// outside the comment and close it again. The marker sub section stops
			// its own click for the same reason.
			e.stopPropagation();
			this.stopPropagating();
		}
		else if (docType === 'text') {
			app.activeDocument.mouseControl.onClick(this.toMouseControlLocal(point), e);
		}
		else if (docType === 'spreadsheet') {
			point.pX += this.position[0];
			point.pY += this.position[1];
			this.sendClickToCore(point, 1);
		}
	}

	public onDoubleClick(point: cool.SimplePoint, e: MouseEvent): void {
		if ('spreadsheet' === app.map._docLayer._docType) {
			point.pX += this.position[0];
			point.pY += this.position[1];
			this.sendClickToCore(point, 2);
		}
	}

	public onDraw (): void {
		if (this.sectionProperties.showSelectedCoordinate) {
			if (app.map._docLayer._docType === 'text') {
				const rectangles: Array<cool.SimpleRectangle> = this.sectionProperties.data.rectangles;
				if (rectangles) {
					this.context.translate(-this.myTopLeft[0], -this.myTopLeft[1]);

					this.context.fillStyle = this.sectionProperties.usedTextColor;
					this.context.globalAlpha = 0.25;

					for (let i = 0; i < rectangles.length;i ++) {
						const height = Math.max(rectangles[i].v4Y - rectangles[i].v1Y, 3);
						const width = Math.max(rectangles[i].v4X - rectangles[i].v1X, 3);
						this.context.fillRect(rectangles[i].v1X, rectangles[i].v1Y, width, height);
					}

					this.context.globalAlpha = 1;
					this.context.translate(this.myTopLeft[0], this.myTopLeft[1]);
				}
			}
			else if (app.map._docLayer._docType === 'spreadsheet' &&
				 parseInt(this.sectionProperties.data.tab) === app.map._docLayer._selectedPart &&
				 // Don't draw with stale section myTopLeft after a tab-switch.
				 // Wait for a 'commandstatechanged'.
				 this.sectionProperties.commentListSection.sectionProperties.calcCommandStateChanged === true) {

				var cellSize = this.calcOptimumSizeForCalc();
				if (cellSize[0] !== 0 && cellSize[1] !== 0) { // don't draw notes in hidden cells
					// dim scales the marker with the zoom level.
					var margin = 1;
					var baseSize = 2;
					var zoom = this.map.getZoom();
					var dim = baseSize + zoom;

					const isRTL = this.isCalcRTL();

					// Anchor at the cell's outer-top corner and grow inward;
					// in RTL the section is mirrored (see note above).
					// The corner is the corner of the cell in the document, as the view shows it
					// now, so it is scaled along with the cells in a zoom animation frame.
					const sign = isRTL ? -1 : 1;
					const corner = this.sectionProperties.calcCellCorner;
					if (!corner) return;
					const ax = corner.vX - this.myTopLeft[0] - sign * margin;
					const px = (o: number): number => ax - sign * o;

					this.context.fillStyle = getComputedStyle(document.body).getPropertyValue('--color-calc-comment');
					var region = new Path2D();
					if (this.sectionProperties.data.threaded) {
						// Threaded comment: a speech-bubble icon with a tail
						// hanging from the inner-bottom corner.
						var bodyW = dim * 0.72;
						var bodyH = dim * 0.52;
						var tailH = dim * 0.26;
						var tailW = dim * 0.36;
						region.moveTo(px(0), 0);
						region.lineTo(px(bodyW), 0);
						region.lineTo(px(bodyW), bodyH + tailH);
						region.lineTo(px(bodyW - tailW), bodyH);
						region.lineTo(px(0), bodyH);
					} else {
						// Plain note: the classic corner triangle.
						region.moveTo(px(0), 0);
						region.lineTo(px(dim), 0);
						region.lineTo(px(0), dim);
					}
					region.closePath();
					this.context.fill(region);
				}
			}
		}
	}

	// Comment-local + this.myTopLeft is the canvas-pixel coordinate; MouseControl
	// is bound to the tiles section and expects its argument in that section's
	// local frame, which is offset from canvas by the document anchor (e.g. the
	// ruler height in Writer). Without removing the anchor, forwarded events
	// drift by that amount.
	private toMouseControlLocal(point: cool.SimplePoint): cool.SimplePoint {
		const docAnchor = app.sectionContainer.getDocumentAnchor();
		const result = point.clone();
		result.pX += this.myTopLeft[0] - docAnchor[0];
		result.pY += this.myTopLeft[1] - docAnchor[1];
		return result;
	}

	// In Writer, a comment-highlighted region overlays the document. By default
	// this section would swallow mouse events, so neither a text selection drag
	// nor a plain hover started on top of a commented passage ever reaches core.
	// That means e.g. the tracked-change tooltip is never requested when the
	// change is also covered by a comment. Forward the drag lifecycle
	// (down/move/up) and hover moves to MouseControl while leaving click handling
	// to the existing onClick path.
	private forwardWriterMouseEventToCore(handler: 'onMouseDown' | 'onMouseMove' | 'onMouseUp', point: cool.SimplePoint, dragDistance: Array<number>, e: MouseEvent): void {
		const mousePoint = this.toMouseControlLocal(point);
		const mouseControl = app.activeDocument.mouseControl;
		if (handler === 'onMouseMove')
			mouseControl.onMouseMove(mousePoint, dragDistance, e);
		else if (handler === 'onMouseDown')
			mouseControl.onMouseDown(mousePoint, e);
		else
			mouseControl.onMouseUp(mousePoint, e);
	}

	public onMouseDown(point: cool.SimplePoint, e: MouseEvent): void {
		if (app.map._docLayer._docType === 'text')
			this.forwardWriterMouseEventToCore('onMouseDown', point, [0, 0], e);
	}

	public onMouseMove(point: cool.SimplePoint, dragDistance: Array<number>, e: MouseEvent): void {
		// Forward both drags (text selection) and plain hovers (so core can
		// request tooltips, e.g. for tracked changes under the comment).
		if (app.map._docLayer._docType === 'text')
			this.forwardWriterMouseEventToCore('onMouseMove', point, dragDistance, e);
	}

	public onMouseUp (point: cool.SimplePoint, e: MouseEvent): void {
		// A drag finishing on top of a commented region: let MouseControl
		// send the matching buttonup so core completes the selection.
		if (this.containerObject.isDraggingSomething() && app.map._docLayer._docType === 'text') {
			this.forwardWriterMouseEventToCore('onMouseUp', point, [0, 0], e);
			return;
		}

		// Hammer.js doesn't fire onClick event after touchEnd event.
		// CanvasSectionContainer fires the onClick event. But since Hammer.js is used for map, it disables the onClick for SectionContainer.
		// We will use this event as click event on touch devices, until we remove Hammer.js (then this code will be removed from here).
		// Control.ColumnHeader.js file is not affected by this situation, because map element (so Hammer.js) doesn't cover headers.
		if (!this.containerObject.isDraggingSomething() && (<any>window).mode.phoneView() || (<any>window).mode.tabletView()) {
			if (app.map._docLayer._docType === 'presentation' || app.map._docLayer._docType === 'drawing')
				app.map._docLayer._openCommentWizard(this);
			this.onMouseEnter();
			this.onClick(point, e);
		}
	}

	private calcContinueWithMouseEvent (): boolean {
		if (app.map._docLayer._docType === 'spreadsheet') {
			var conditions: boolean = !this.isEdit();
			if (conditions) {
				var sc = this.sectionProperties.commentListSection.sectionProperties.selectedComment;
				if (sc)
					conditions = sc.sectionProperties.data.id !== 'new';
			}
			return conditions;
		}
		else {
			return false;
		}
	}

	private calcCellSize(): number[] {
		var cellPos = app.map._docLayer._cellRangeToTwipRect(this.sectionProperties.data.cellRange).toRectangle();
		return [Math.round((cellPos[2]) * app.twipsToPixels), Math.round((cellPos[3]) * app.twipsToPixels)];
	}

	private calcOptimumSizeForCalc(): number[] {
		const size = this.calcCellSize();

		if (size[0] > this.sectionProperties.calcCommentAreaWidth) size[0] = this.sectionProperties.calcCommentAreaWidth;

		return size;
	}

	public onMouseEnter(): void {
		if (this.calcContinueWithMouseEvent()) {
			// When mouse is above this section, comment's HTML element will be shown.
			// If mouse pointer goes to HTML element, onMouseLeave event shouldn't be fired.
			// But mouse pointer will have left the borders of this section and onMouseLeave event will be fired.
			// Let's do it properly, when mouse is above this section, we will make this section's size bigger and onMouseLeave event will not be fired.
			if (parseInt(this.sectionProperties.data.tab) === app.map._docLayer._selectedPart) {
				var sc = this.sectionProperties.commentListSection.sectionProperties.selectedComment;
				if (sc) {
					if (!sc.isEdit())
						sc.hide();
					else
						return; // Another comment is being edited. Return.
				}

				var containerWidth: number = this.sectionProperties.container.getBoundingClientRect().width;
				var cellPos = app.map._docLayer._cellRangeToTwipRect(this.sectionProperties.data.cellRange).toRectangle();
				this.size = [Math.round((cellPos[2]) * app.twipsToPixels + containerWidth), Math.round((cellPos[3]) * app.twipsToPixels)];
				this.sectionProperties.commentListSection.selectById(this.sectionProperties.data.id);
				this.show();
			}
		}
	}

	public onMouseLeave(point: cool.SimplePoint): void {
		if (this.calcContinueWithMouseEvent()) {
			if (parseInt(this.sectionProperties.data.tab) === app.map._docLayer._selectedPart) {
				// Revert the changes we did on "onMouseEnter" event.
				this.size = this.calcOptimumSizeForCalc();
				if (point) {
					this.hide();
				}
			}
		}
	}

	public onNewDocumentTopLeft (): void {
		this.doPendingInitializationInView();
		this.updatePosition();
	}

	public onCommentDataUpdate(): void {
		this.doPendingInitializationInView();
		this.updatePosition();
	}

	public onRemove (): void {
		this.sectionProperties.commentContainerRemoved = true;

		if (this.sectionProperties.onUpdatePermissionBound) {
			app.events.off('updatepermission', this.sectionProperties.onUpdatePermissionBound);
			this.sectionProperties.onUpdatePermissionBound = null;
		}

		if (this.sectionProperties.commentListSection.sectionProperties.selectedComment === this)
			this.sectionProperties.commentListSection.sectionProperties.selectedComment = null;
		this.sectionProperties.commentListSection.forgetCommentSearchHit(this);

		this.sectionProperties.commentListSection.hideArrow();
		var container = this.sectionProperties.container;

		if (this.sectionProperties.commentMarkerSubSection !== null)
			app.sectionContainer.removeSection(this.sectionProperties.commentMarkerSubSection.name);

		if (this.sectionProperties.commentAnchorAreaSubSection !== null)
			app.sectionContainer.removeSection(this.sectionProperties.commentAnchorAreaSubSection.name);

		if (container && container.parentElement) {
			var c: number = 0;
			while (c < 10) {
				try {
					container.parentElement.removeChild(container);
					break;
				}
				catch (e) {
					c++;
				}
			}
		}
	}

	public isRootComment(): boolean {
		return this.sectionProperties.data.parent === '0';
	}

	public setAsRootComment(): void {
		this.sectionProperties.data.parent = '0';
		if (app.map._docLayer._docType === 'text')
			this.sectionProperties.data.parentId = '0';
	}

	public getChildrenLength(): number {
		return this.sectionProperties.children.length;
	}

	public getChildByIndex(index: number): Comment {
		if (this.sectionProperties.children.length > index)
			return this.sectionProperties.children[index];
		else
			return null;
	}

	public removeChildByIndex(index: number): void {
		if (this.sectionProperties.children.length > index)
			this.sectionProperties.children.splice(index, 1);
	}

	public getParentCommentId(): string {
		if (this.sectionProperties.data.parent && this.sectionProperties.data.parent !== '0')
			return this.sectionProperties.data.parent;
		else
			return null;
	}

	public getIndexOfChild(comment: Comment): number {
		return this.sectionProperties.children.indexOf(comment);
	}

	public getChildLevel(): number {
		if (this.isRootComment()) return 0;
		const parentComment = this.sectionProperties.commentListSection.getComment(this.getParentCommentId());
		if (parentComment) return parentComment.getChildLevel() + 1;
		return 1; // Comment list not fully initialized but we know we are not root
	}

	public getCommentHeight(invalidateCache: boolean = true): number {
		if (invalidateCache)
			this.cachedCommentHeight = null;
		if (this.cachedCommentHeight === null)
			this.cachedCommentHeight = this.sectionProperties.container.getBoundingClientRect().height;
		return this.cachedCommentHeight;
	}

	// The height the comment takes in a stack of comments, in CSS pixels. A collapsed comment shows
	// only its avatar, so its height ends at the bottom of the avatar. The avatar keeps its place in
	// the card wherever the card is, so it is measured again only when the height is.
	public getStackedHeight(invalidateCache: boolean = true): number {
		const height = this.getCommentHeight(invalidateCache);
		const avatar = this.sectionProperties.authorAvatartdImg;
		if (!this.isCollapsed || !avatar)
			return height;
		if (invalidateCache)
			this.cachedAvatarBottom = null;
		if (this.cachedAvatarBottom === null)
			this.cachedAvatarBottom =
				avatar.getBoundingClientRect().bottom -
				this.sectionProperties.container.getBoundingClientRect().top;
		// A card that is not on display has no avatar to end at.
		if (this.cachedAvatarBottom <= 0)
			return height;
		return Math.min(height, this.cachedAvatarBottom);
	}

	public setCollapsed(): void {
		this.isCollapsed = true;
		this.cachedAvatarBottom = null;

		// A collapsed comment shows only its avatar bubble, and only on the slide
		// it belongs to; on any other slide it is fully hidden. In the file-based
		// view every page is on display at once, so every comment keeps its
		// bubble. A comment in edit state falls through instead, taking the same
		// route as on the displayed slide, where the code below closes its box.
		if (
			(app.map._docLayer._docType === 'presentation' ||
				app.map._docLayer._docType === 'drawing') &&
			!app.file.fileBasedView &&
			!this.isInsideActivePart() &&
			!this.isEdit()
		) {
			this.hide();
			return;
		}

		if (this.sectionProperties.commentListSection.sectionProperties.show != false && !this.isEdit()) {
			this.show();
			this.sectionProperties.commentListSection.removeCommentAttention(this);
		}

		if (this.isRootComment() || app.map._docLayer._docType === 'presentation' || app.map._docLayer._docType === 'drawing') {
			this.sectionProperties.container.style.display = '';
			this.sectionProperties.container.style.visibility = 'hidden';
		}
		this.updateThreadInfoIndicator();
		if (this.sectionProperties.data.resolved === 'false'
		|| this.sectionProperties.commentListSection.sectionProperties.showResolved
		|| app.map._docLayer._docType === 'presentation'
		|| app.map._docLayer._docType === 'drawing')
			window.L.DomUtil.addClass(this.sectionProperties.container, 'cool-annotation-collapsed-show');
	}

	public updateThreadInfoIndicator(replycount:number | string = -1): void {
		if (app.map._docLayer._docType === 'spreadsheet')
			return;

		var innerText;
		if (this.isEdit())
			innerText = '!';
		else if (replycount === '!' || typeof replycount === "number" && replycount > 0)
			innerText = replycount;
		else
			innerText = '';

		if (this.sectionProperties.collapsedInfoNode.innerText != innerText)
			this.sectionProperties.collapsedInfoNode.innerText = innerText;

		const containerVisible = this.isContainerVisible();
		if (innerText === '' || containerVisible)
			this.sectionProperties.collapsedInfoNode.style.display = 'none';
		else if (!containerVisible && innerText !== '')
			this.sectionProperties.collapsedInfoNode.style.display = '';
	}

	public setExpanded(): void {
		if (!this.isCollapsed)
			return;
		this.isCollapsed = false;
		// While comments as a whole are hidden, the box stays hidden and only the collapsed state
		// is cleared.
		if (this.sectionProperties.commentListSection.sectionProperties.show !== false
		&& (app.map.getDocType() !== 'text' // Comments are resolved only in writer, always show in other apps
		|| this.sectionProperties.data.resolved === 'false'
		|| this.sectionProperties.commentListSection.sectionProperties.showResolved)) {
			this.sectionProperties.container.style.display = '';
			// For presentations, only expand if the comment is on the active slide.
			if ((app.map.getDocType() !== 'presentation' && app.map.getDocType() !== 'drawing') || this.isInsideActivePart()) {
				this.sectionProperties.container.style.visibility = '';
			}
		}
		if (app.map._docLayer._docType === 'text')
			this.sectionProperties.collapsedInfoNode.style.display = 'none';
		window.L.DomUtil.removeClass(this.sectionProperties.container, 'cool-annotation-collapsed-show');
	}

	// Returns the text node and the offset in it for an offset into all the text of an element.
	private static getTextPosition(element: Node, offset: number): { node: Node, offset: number } | null {
		const walker = document.createTreeWalker(element, NodeFilter.SHOW_TEXT, null);
		let remaining = offset;
		for (let node = walker.nextNode(); node; node = walker.nextNode()) {
			const length = (node as Text).length;
			if (remaining <= length)
				return { node: node, offset: remaining };
			remaining -= length;
		}
		return null;
	}

	// Selects text of this comment. searchText is the selected text, and searchOccurrence is the
	// number of times it starts earlier in the paragraph. When they are given, they place the
	// selection, because the paragraph here writes each link out and shortens the links that
	// Autolinker finds, while the indexes count the text as the document engine has it.
	public selectText(startParagraph: number, startIndex: number, endParagraph: number, endIndex: number,
		searchText?: string, searchOccurrence?: number): void {
		const selection = window.getSelection();
		selection.removeAllRanges();

		const paragraphElements = Array.from(this.sectionProperties.contentText.firstChild.children);
		if (paragraphElements.length === 0) {
			return;
		}
		if (startParagraph > paragraphElements.length - 1 || endParagraph > paragraphElements.length - 1) {
			return;
		}

		const startElement = paragraphElements[startParagraph] as HTMLElement;
		const endElement = paragraphElements[endParagraph] as HTMLElement;

		if (searchText && startParagraph === endParagraph) {
			const paragraphText = startElement.textContent;
			let found = paragraphText.indexOf(searchText);
			for (let i = 0; found >= 0 && i < searchOccurrence; i++)
				found = paragraphText.indexOf(searchText, found + 1);
			if (found >= 0) {
				startIndex = found;
				endIndex = found + searchText.length;
			}
		}

		const start = Comment.getTextPosition(startElement, startIndex);
		const end = Comment.getTextPosition(endElement, endIndex);
		if (!start || !end)
			return;

		// Create and apply the selection range
		const range = document.createRange();
		range.setStart(start.node, start.offset);
		range.setEnd(end.node, end.offset);

		selection.addRange(range);

		// Ensure the selection is visible
		this.sectionProperties.contentText.focus();
		this.searchSelectionPending = true;
		this.revealSearchSelection();
	}

	// Scrolls the text of this comment to the text that selectText selected, and scrolls the
	// document when that text is outside the document area, as a reply below the view can be. The
	// text of a long comment scrolls inside its card, and the card moves with the document. While
	// the comment is hidden, the selection waits for the layout that shows it.
	public revealSearchSelection(): void {
		if (!this.searchSelectionPending)
			return;

		const selection = window.getSelection();
		const contentNode = this.sectionProperties.contentNode;
		if (!selection.rangeCount || !contentNode.contains(selection.anchorNode)) {
			this.searchSelectionPending = false;
			return;
		}

		const contentRect = contentNode.getBoundingClientRect();
		if (contentRect.height === 0)
			return;

		const selectionRect = selection.getRangeAt(0).getBoundingClientRect();
		if (selectionRect.top < contentRect.top || selectionRect.bottom > contentRect.bottom)
			contentNode.scrollTop += selectionRect.top - contentRect.top
				- (contentRect.height - selectionRect.height) / 2;
		this.searchSelectionPending = false;

		this.scrollDocumentToShow(selection.getRangeAt(0).getBoundingClientRect());
	}

	// Drops the text that selectText selected, when it is still selected.
	public clearSearchSelection(): void {
		this.searchSelectionPending = false;

		const selection = window.getSelection();
		if (selection && selection.rangeCount
			&& this.sectionProperties.contentText.contains(selection.anchorNode))
			selection.removeAllRanges();
	}

	public autoCompleteMention(username: string, profileLink: string, replacement: string): void {
		const selection = window.getSelection();
		if (!selection)
			return;

		const editorElement = this.getActiveEditorElement();
		let range: Range | null = null;
		if (selection.rangeCount) {
			const candidateRange = selection.getRangeAt(0);
			if (
				!editorElement ||
				editorElement.contains(candidateRange.startContainer)
			)
				range = candidateRange;
		}
		const container = range ? range.startContainer : null;
		let textNode: Text | null = null;
		let cursorPosition = range ? range.endOffset : 0;

		if (container && container.nodeType === Node.TEXT_NODE) {
			textNode = container as Text;
		} else if (!range) {
			if (!editorElement) return;
			const walker = document.createTreeWalker(
				editorElement,
				NodeFilter.SHOW_TEXT,
				null,
			);
			textNode = walker.nextNode() as Text | null;
			if (!textNode) {
				textNode = document.createTextNode('');
				editorElement.appendChild(textNode);
			}
			cursorPosition = textNode.textContent?.length ?? 0;
		}

		const containerText = textNode?.textContent || container?.textContent || editorElement?.textContent || '';
		const mentionStart = containerText.lastIndexOf(replacement, cursorPosition);

		if (mentionStart !== -1) {
			const mentionEnd = mentionStart + replacement.length;

			const beforeMention = containerText.substring(0, mentionStart);
			const afterMention = containerText.substring(mentionEnd);

			const hyperlink = document.createElement('a');
			hyperlink.href = profileLink;
			hyperlink.textContent = `@${username}`;

			if (!textNode || !textNode.parentNode) {
				return;
			}

			textNode.textContent = beforeMention;
			textNode.parentNode?.insertBefore(hyperlink, textNode.nextSibling);

			const afterTextNode = document.createTextNode(afterMention);
			const extraSpaceNode = document.createTextNode('\u00A0');
			hyperlink.parentNode?.insertBefore(extraSpaceNode, hyperlink.nextSibling);
			hyperlink.parentNode?.insertBefore(afterTextNode, extraSpaceNode.nextSibling);

			const newRange = document.createRange();
			newRange.setStartAfter(extraSpaceNode);
			newRange.setEndAfter(extraSpaceNode);

			selection.removeAllRanges();
			selection.addRange(newRange);
		}
	}

	private getActiveEditorElement(): HTMLElement | null {
		if ((<any>window).mode.phoneView()) {
			const commentSection = app.sectionContainer.getSectionWithName(
				app.CSections.CommentList.name,
			);
			const isMobileCommentActive = commentSection?.isMobileCommentActive();
			if (!isMobileCommentActive) return null;
			const mobileCommentModalId = commentSection?.getMobileCommentModalId();
			return document.getElementById(mobileCommentModalId);
		}
		if (
			this.sectionProperties.nodeModify &&
			this.sectionProperties.nodeModify.style.display !== 'none'
		)
			return this.sectionProperties.nodeModifyText;
		if (
			this.sectionProperties.nodeReply &&
			this.sectionProperties.nodeReply.style.display !== 'none'
		)
			return this.sectionProperties.nodeReplyText;
		return (
			this.sectionProperties.nodeModifyText ||
			this.sectionProperties.nodeReplyText ||
			null
		);
	}

	public onContextMenu(point: cool.SimplePoint, e: MouseEvent): void {
		MouseControl.contextMenuFrom(this, point, e);
	}
}

}

app.definitions.Comment = cool.Comment;
