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
/* eslint-disable @typescript-eslint/explicit-module-boundary-types */

/* See CanvasSectionContainer.ts for explanations. */

window.L.Map.include({
	// Shared entry guard for the new-comment actions. Looks up the comment
	// list section and reports whether a fresh insertion may begin.
	_beginCommentInsertion: function(threaded?: boolean): { blocked: boolean; commentSection: cool.CommentSection } {
		const commentSection = app.sectionContainer.getSectionWithName(
			app.CSections.CommentList.name
		) as cool.CommentSection;
		// insertion is disabled -> block
		if (this.stateChangeHandler.getItemValue('InsertAnnotation') === 'disabled')
			return { blocked: true, commentSection };
		const editingComment = cool.Comment.isAnyEdit();
		// unsaved comment is already open -> block
		if (commentSection && editingComment) {
			if (app.map._docLayer._docType === 'spreadsheet'
				&& threaded !== undefined
				&& editingComment.sectionProperties.data.id === 'new') {
				// The user started a comment and then picked the other insert
				// type (Comment or Note) before saving it. Retype the pending
				// comment in place and keep it focused, so the choice takes
				// effect and the view stays where it is instead of scrolling to
				// the comment.
				editingComment.sectionProperties.data.threaded = threaded ? 'true' : undefined;
				editingComment.focus();
			} else {
				commentSection.navigateAndFocusComment(editingComment);
			}
			return { blocked: true, commentSection };
		}
		// Only one new comment can exist, because its section name comes from the id
		// 'new'. It waits in the list until its editor opens, and after an autosave until
		// core sends it back with its real id, so a second insert waits too. A new comment
		// with its editor closed and no autosave holds no text, so it makes way for the
		// next one.
		const pendingNewComment = commentSection ? commentSection.getComment('new') : null;
		if (pendingNewComment) {
			if (pendingNewComment.pendingInit
				|| pendingNewComment === cool.CommentSection.autoSavedComment)
				return { blocked: true, commentSection };
			commentSection.removeItem('new');
		}
		// Finish any in-progress cell edit before the comment popup opens
		if (
			app.map &&
			app.map.formulabar &&
			(app.map.formulabar.hasFocus() || app.map.formulabar.isInEditMode())
		) {
			app.dispatcher.dispatch('acceptformula');
		}
		return { blocked: false, commentSection };
	},

	// Data for a brand-new local comment authored by the current view; the
	// 'new' id marks it as one we added. threaded tags it as a threaded one.
	_newCommentData: function(threaded?: boolean): any {
		let avatar = undefined;
		const author = this.getViewName(this._docLayer._viewId);
		if (author in this._viewInfoByUserName)
			avatar = this._viewInfoByUserName[author].userextrainfo.avatar;
		const data: any = {
			text: '',
			textrange: '',
			author: author,
			dateTime: new Date().toISOString(),
			id: 'new',
			avatar: avatar,
		};
		if (threaded)
			data.threaded = 'true';
		return data;
	},

	insertComment: function() {
		const { blocked, commentSection } = this._beginCommentInsertion(false);
		if (blocked)
			return;

		/*
			if the user inserts a new comment when all the comments
			are hidden, the new comment also goes into hiding as it
			is saved. so we show all the comments instead of hiding
			the newly inserted one.

			comments in a 'spreadsheet' are hidden by default and
			only visible on hover. therefore we wouldn't want to
			show all the comments in a spreadsheet, this jumps the
			view as all the comments are quickly shown and hidden
			again.
		*/
		if (app.map._docLayer._docType !== 'spreadsheet')
			app.map.showComments(true);

		const commentData = this._newCommentData();
		// In PDF, enter a click-to-place mode and let the user pick the spot,
		// then open the in-place editor anchored there. Switching the active
		// part keeps save()'s setPart wrapper consistent and lets newAnnotation
		// pick up the correct part; yAddition lets save() back the per-page
		// offset out before sending PositionY.
		if (app.file.fileBasedView && commentSection) {
			commentSection.startCommentPlacement((pick: cool.CommentPlacementPick) => {
				commentData.yAddition = pick.partTopTwips;
				this.setPart(pick.partIndex, false);
				commentData.position = [pick.docTL.x, pick.docTL.y];
				if (pick.docBR)
					commentData.size = [pick.docBR.x - pick.docTL.x,
						pick.docBR.y - pick.docTL.y];
				this._docLayer.newAnnotation(commentData);
			});
			return;
		}
		this._docLayer.newAnnotation(commentData);
	},

	insertThreadedComment: function() {
		const { blocked } = this._beginCommentInsertion(true);
		if (blocked)
			return;
		this._docLayer.newAnnotation(this._newCommentData(true));
	},

	// Host-driven insertion: the host has the comment text ready and asks the
	// browser to pick the anchor interactively (PDF only). Args carries the
	// final UNO payload plus an InteractiveAnchor sentinel; we strip the
	// sentinel, run the click-to-place picker, then dispatch the command with
	// PositionX/Y (and Width/Height when the user dragged a rectangle) merged
	// in. Outside fileBasedView there is no picker, so we just strip and
	// dispatch as-is.
	insertCommentInteractive: function(command: string, args: InteractiveCommentArgs) {
		const { blocked, commentSection } = this._beginCommentInsertion();
		if (blocked)
			return;

		const cleanArgs: any = {};
		for (const key in args) {
			if (key !== 'InteractiveAnchor')
				cleanArgs[key] = args[key];
		}

		if (!app.file.fileBasedView || !commentSection) {
			if (commentSection)
				commentSection.expectAddedComment();
			this.sendUnoCommand(command, cleanArgs, true);
			return;
		}

		commentSection.startCommentPlacement((pick: cool.CommentPlacementPick) => {
			// docTL is stacked-document twips; the engine wants the page-local
			// Y, so back out the per-page offset. Width/Height follow when the
			// user dragged a rectangle.
			const partTop = pick.partTopTwips;
			const finalArgs: any = {
				...cleanArgs,
				PositionX: { type: 'int32', value: pick.docTL.x },
				PositionY: { type: 'int32', value: pick.docTL.y - partTop },
			};
			if (pick.docBR) {
				finalArgs.Width = { type: 'int32', value: pick.docBR.x - pick.docTL.x };
				finalArgs.Height = { type: 'int32', value: pick.docBR.y - pick.docTL.y };
			}
			this.setPart(pick.partIndex, false);
			commentSection.expectAddedComment();
			this.sendUnoCommand(command, finalArgs, true);
			this.setPart(0, false);
		});
	},

	showResolvedComments: function(on: boolean = false) {
		// A resolved comment is shown only while comments as a whole are shown,
		// so choosing them turns the comments on as well.
		if (on) {
			const shown = this.stateChangeHandler.getItemValue('showannotations');
			if (shown !== 'true' && shown !== true)
				this.showComments(true);
		}

		const unoCommand = '.uno:ShowResolvedAnnotations';
		this.sendUnoCommand(unoCommand);
		app.sectionContainer.getSectionWithName(app.CSections.CommentList.name).setViewResolved(on);
		this.uiManager.setDocTypePref('ShowResolved', on);
	},

	showComments: function(on: boolean = false) {
		// Resolved comments are a part of the comments, so their own choice is
		// switched off along with them.
		if (!on) {
			const resolved = this.stateChangeHandler.getItemValue('.uno:ShowResolvedAnnotations');
			if (resolved === 'true' || resolved === true)
				this.showResolvedComments(false);
		}

		app.sectionContainer.getSectionWithName(app.CSections.CommentList.name).setView(on);
		this.uiManager.setDocTypePref('ShowAnnotations', on);
		this.fire('commandstatechanged', {commandName : 'showannotations', state : on ? 'true': 'false'});
		this.fire('showannotationschanged', {state: on ? 'true': 'false'});
	}
});


declare var JSDialog: any;

namespace cool {

// Geometry a placement-mode pick hands back to its caller: the validated
// anchor in stacked-document twips (docTL, plus docBR when a rectangle was
// dragged), the containing page index, and partTopTwips - the page-top
// offset in stacked-document twips, so the caller can derive page-local
// coordinates without assuming uniform page spacing.
export type CommentPlacementPick = {
	partIndex: number;
	partTopTwips: number;
	docTL: { x: number; y: number };
	docBR: { x: number; y: number } | null;
};

export type InsertedComment = {
	id: string;
	author: string;
	dateTime: string;
	text?: string;
	parent?: string;
	threaded?: string;
};

export class CommentSection extends CanvasSectionObject {
	backgroundColor: string = app.sectionContainer.getClearColor();
	expand: string[] = ['bottom'];
	processingOrder: number = app.CSections.CommentList.processingOrder;
	drawingOrder: number = app.CSections.CommentList.drawingOrder;
	zIndex: number = app.CSections.CommentList.zIndex;
	interactable: boolean = false;
	declare sectionProperties: {
		// remember the tab when importComments() was called.
		calcLastTab: number;
		// Keep a reference to the original set of comments received.
		calcMasterList: Array<any>;
		// Has the 'commandstatechanged' msg arrived after a tab switch.
		// This a precondition for drawing spreadsheet comment marker.
		calcCommandStateChanged: boolean;
		commentList: Array<Comment>;
		selectedComment: Comment | null;
		// The comment whose text is shown at its full height, which is the one the user last
		// acted on. It is null while no comment is selected. A thread has one root and many
		// replies, and any of them can be this one.
		expandedComment: Comment | null;
		calcCurrentComment: Comment | null;
		marginY: number;
		offset: number;
		width: number;
		commentWidth: number;
		columnEndMargin: number;
		deflectionOfSelectedComment: number;
		showSelectedBigger: boolean;
		commentsAreListed: boolean;
		show: boolean;
		showResolved: boolean;
		[key: string]: any;
		canvasContainerBounds: DOMRect;
	};
	disableLayoutAnimation: boolean = false;

	mobileCommentId: string = 'new-annotation-dialog';
	mobileCommentModalId: string;

	map: any;
	static autoSavedComment: cool.Comment;
	static needFocus: cool.Comment;
	static commentWasAutoAdded: boolean = false;
	static pendingImport: boolean = false;
	static importingComments: boolean = false; // active during comments insertion, disable scroll
	static showingEveryComment: boolean = false; // active while every comment is shown or hidden at once, disable scroll

	// To associate comment id with its index in commentList array.
	private idIndexMap: Map<any, number>;

	// Dirty flag: set by onNewDocumentTopLeft, consumed by onDraw.
	// Collapses multiple onNewDocumentTopLeft calls into a single layout
	// pass and avoids the extra requestReDraw that updateDOM would trigger.
	private _commentPositionDirty: boolean = false;

	private pendingSelectedCommentReveal: boolean = false;

	private annotationMinSize: number;
	private annotationMaxSize: number;
	escapeListener: (e: KeyboardEvent) => void;

	// The thread that was selected at the end of the last per-page layout.
	private selectionShownInBox: Comment = null;
	// The card being edited that the document last scrolled to. It is null
	// when no card is being edited.
	private editShownInView: Comment = null;
	// The comment that this user added since the last layout, such as a posted
	// reply. It is null when there is none.
	private addedCommentToShow: Comment = null;
	// The number of comments and replies that this view has sent for insertion
	// and that have not come back from core as added yet.
	private insertionsAwaitingComment: number = 0;
	// True while the layout moves cards into or out of a page's box. A card
	// loses the focus for a moment while it moves.
	public movingCards: boolean = false;
	// Set from the moment this user removes a Writer comment until the user
	// next clicks, presses a key or touches the screen: it ends that time and
	// removes its listeners. Core moves the text cursor to where the removed
	// comment was, so the cursor moves in that time come from the removal and
	// not from the user.
	private endCursorMovedByRemove: () => void = null;
	// The scrolling box of each page whose comments do not fit beside it, by
	// page index.
	private pageScrollers = new Map<number, HTMLDivElement>();
	// The scroll position of each box, as the user or the layout last set it.
	private pageScrollTops = new WeakMap<HTMLElement, number>();
	// The places of the cards in each box at its last layout, as a string.
	private pageScrollerCards = new WeakMap<HTMLElement, string>();
	// The card next to one that is being removed from a box, with the card's
	// top on screen before the removal. It is kept until the removed comment
	// has left the list.
	private cardBesideRemoved: { card: HTMLElement, top: number, removed: Comment } = null;
	// A card in a box that the user pressed while its thread was not
	// selected, with the card's top on screen at that moment. It is null when
	// there is none, and it is cleared when the selection changes.
	private cardPressedToSelect: { card: HTMLElement, top: number } = null;
	// The boxes that the layout pass in progress has placed, by page index.
	private pageScrollersInUse = new Set<number>();
	// The comment whose text the last search found and selected. It is null
	// when the search found no text in a comment.
	private commentWithSearchHit: Comment = null;

	public get cursorMovedByRemove (): boolean {
		return this.endCursorMovedByRemove !== null;
	}

	// Active "click anywhere on the page to place a new comment" mode for PDF.
	// When non-null, the next document mousedown is consumed to position a new
	// comment at that point instead of being forwarded to the engine. A
	// click+drag instead of a plain click captures an anchor area; if the drag
	// stays below DRAG_THRESHOLD_PX the click is treated as a point placement.
	//
	// finishCommentPlacement reports the picked geometry (in stacked-document
	// twips) here and stays out of what happens next: the caller's routine
	// either opens the in-place editor (toolbar/menu Insert Comment) or
	// dispatches a ready UNO command (host-driven insertCommentInteractive).
	private placementOnPicked: ((pick: CommentPlacementPick) => void) | null = null;
	private placementStart: { cX: number; cY: number } | null = null;
	private placementOverlay: HTMLDivElement | null = null;
	private static readonly DRAG_THRESHOLD_PX = 5;

	constructor () {
		super(app.CSections.CommentList.name);

		this.map = window.L.Map.THIS;
		this.anchor = ['top', 'right'];
		this.sectionProperties.docLayer = this.map._docLayer;
		this.sectionProperties.calcLastTab = -1;
		this.sectionProperties.calcMasterList = [];
		this.sectionProperties.calcCommandStateChanged = true;
		this.sectionProperties.doNotHideCommentTimer = null; // For _goToCalcComment, where comment needs to show, despite async events trying to hide it
		this.sectionProperties.commentList = new Array(0);
		this.sectionProperties.selectedComment = null;
		this.sectionProperties.expandedComment = null;
		this.sectionProperties.arrow = null;
		this.sectionProperties.show = null;
		this.sectionProperties.showResolved = false;
		this.sectionProperties.marginY = 20 * app.dpiScale;
		this.sectionProperties.offset = 5 * app.dpiScale;
		this.sectionProperties.width = Math.round(1 * app.dpiScale); // Configurable variable.
		this.sectionProperties.scrollAnnotation = null; // For impress, when 1 or more comments exist.
		this.sectionProperties.commentWidth = CommentSection.getCommentWidth();
		this.sectionProperties.commentWidthBigger = CommentSection.getBiggerCommentWidth();
		this.sectionProperties.columnEndMargin = 8;
		this.sectionProperties.deflectionOfSelectedComment = 160; // CSS pixels.
		this.sectionProperties.showSelectedBigger = false;
		this.sectionProperties.calcCurrentComment = null; // We don't automatically show a Calc comment when cursor is on its cell. But we remember it to show if user presses Alt+C keys.
		this.sectionProperties.reLayout = true;

		// This (commentsAreListed) variable means that comments are shown as a list on the right side of the document.
		this.sectionProperties.commentsAreListed = (app.map._docLayer._docType === 'text' || app.map._docLayer._docType === 'presentation' || app.map._docLayer._docType === 'drawing') && !(<any>window).mode.isSmallScreenDevice();
		this.idIndexMap = new Map<any, number>();
		this.mobileCommentModalId = this.map.uiManager.generateModalId(this.mobileCommentId);
		this.annotationMinSize = Number(getComputedStyle(document.documentElement).getPropertyValue('--annotation-min-size'));
		this.annotationMaxSize = Number(getComputedStyle(document.documentElement).getPropertyValue('--annotation-max-size'));

		// PDF placement-mode handlers are added to / removed from the DOM via
		// addEventListener/removeEventListener; bind once here so the same
		// reference is used for both calls.
		this.onPlacementMouseDown = this.onPlacementMouseDown.bind(this);
		this.onPlacementMouseMove = this.onPlacementMouseMove.bind(this);
		this.onPlacementMouseUp = this.onPlacementMouseUp.bind(this);
		this.onPlacementKeyDown = this.onPlacementKeyDown.bind(this);
	}

	public onInitialize (): void {
		this.checkCollapseState();

		this.map.on('RedlineAccept', this.onRedlineAccept, this);
		this.map.on('RedlineReject', this.onRedlineReject, this);
		this.map.on('updateparts', this.importPartSpecificComments, this);
		this.map.on('updateparts', this.showHideComments, this);
		this.map.on('AnnotationScrollUp', this.onAnnotationScrollUp, this);
		this.map.on('AnnotationScrollDown', this.onAnnotationScrollDown, this);

		this.map.on('commandstatechanged', function (event: any) {
			this.sectionProperties.calcCommandStateChanged = true;
			if (event.commandName === '.uno:ShowResolvedAnnotations')
				this.setViewResolved(event.state === 'true');
			else if (event.commandName === 'showannotations')
				this.setView(event.state === 'true');
			else if (event.commandName === '.uno:ShowTrackedChanges' && event.state === 'true')
				app.socket.sendMessage('commandvalues command=.uno:ViewAnnotations');
		}, this);

		this.map.on('zoomend', function() {
			this.checkCollapseState();
			this.layout(true);
		}, this);

		this.backgroundColor = this.containerObject.getClearColor();

		if ((<any>window).mode.isSmallScreenDevice()) {
			this.setShowSection(false);
			this.size[0] = 0;
		}

		this.escapeSelectedComment();
	}

	public navigateAndFocusComment(annotation: any): void {
		if (!annotation) return;

		// Highlighting brings the anchor into view.
		this.highlightComment(annotation);

		if (this.sectionProperties.selectedComment !== annotation) {
			this.select(annotation, true);
		}

		annotation.focus();
		this.addCommentAttention(annotation);
	}

	public getNavigableComments(): Comment[] {
		const props = this.sectionProperties;
		if (props.show === false || !(<any>window).mode.isDesktop())
			return [];
		const docType = app.map._docLayer._docType;
		return props.commentList.filter((comment: Comment) => {
			const data = comment.sectionProperties.data;
			if (data.id === 'new' || comment.pendingInit)
				return false;
			if (docType === 'text')
				return data.resolved !== 'true' || props.showResolved;
			if (docType === 'presentation' || docType === 'drawing')
				return app.file.fileBasedView || comment.isInsideActivePart();
			return false;
		});
	}

	public getAdjacentComment(comment: Comment, direction: number): Comment | null {
		const comments = this.getNavigableComments();
		const index = comments.indexOf(comment);
		if (index === -1)
			return null;
		return comments[index + direction] || null;
	}

	public focusComment(comment: Comment, stop: 'first' | 'last' | 'body'): void {
		this.select(comment);
		app.layoutingService.appendLayoutingTask(() => {
			comment.focusTabStop(stop);
		});
	}

	public focusCommentRegion(): boolean {
		const comments = this.getNavigableComments();
		if (!comments.length)
			return false;

		const props = this.sectionProperties;
		let target = comments.find((comment) => comment === props.expandedComment)
			|| comments.find((comment) => comment === props.selectedComment);
		if (!target) {
			const viewTop = app.activeDocument.activeLayout.viewedRectangle.y1;
			target = comments.find((comment) =>
				Math.abs(comment.sectionProperties.data.anchorPos[1]) >= viewTop) || comments[0];
		}
		this.focusComment(target, 'body');
		return true;
	}

	private addCommentAttention(annotation: any): void {
		if (!annotation) return;

		const wrapper = annotation.sectionProperties.wrapper;
		if (wrapper) {
			wrapper.classList.add('cool-annotation-inedit');
		}
	}

	private removeCommentAttention(annotation: any): void {
		if (!annotation) return;

		const wrapper = annotation.sectionProperties.wrapper;
		if (wrapper) {
			wrapper.classList.remove('cool-annotation-inedit');
		}
	}

	private checkCollapseState(): void {
		if (!(<any>window).mode.isSmallScreenDevice() && app.map._docLayer._docType !== 'spreadsheet') {
			if (this.shouldCollapse()) {
				this.sectionProperties.deflectionOfSelectedComment = 180;
				this.setCollapsed();
			}
			else {
				this.sectionProperties.deflectionOfSelectedComment = 70;
				this.setExpanded();
			}

			if (app.map._docLayer._docType === 'presentation' || app.map._docLayer._docType === 'drawing')
				this.showHideComments();
		}
	}

	private findNextPartWithComment (currentPart: number): number {
		for (var i = 0;  i < this.sectionProperties.commentList.length; i++) {
			if (this.sectionProperties.commentList[i].sectionProperties.partIndex > currentPart) {
				return this.sectionProperties.commentList[i].sectionProperties.partIndex;
			}
		}
		return -1;
	}

	private findPreviousPartWithComment (currentPart: number): number {
		for (var i = this.sectionProperties.commentList.length - 1;  i > -1; i--) {
			if (this.sectionProperties.commentList[i].sectionProperties.partIndex < currentPart) {
				return this.sectionProperties.commentList[i].sectionProperties.partIndex;
			}
		}
		return -1;
	}

	// Drops the selection that the last search put in a comment.
	public clearCommentSearchHit (): void {
		if (this.commentWithSearchHit)
			this.commentWithSearchHit.clearSearchSelection();
		this.commentWithSearchHit = null;
	}

	// Forgets the search match of a comment that is removed from the list.
	public forgetCommentSearchHit (comment: Comment): void {
		if (this.commentWithSearchHit === comment)
			this.commentWithSearchHit = null;
	}

	public onAnnotationScrollDown (): void {
		var index = this.findNextPartWithComment(app.map._docLayer._selectedPart);
		if (index >= 0) {
			this.map.setPart(index);
		}
	}

	public onAnnotationScrollUp (): void {
		var index = this.findPreviousPartWithComment(app.map._docLayer._selectedPart);
		if (index >= 0) {
			this.map.setPart(index);
		}
	}

	private checkSize (): void {
		// When there is no comment || file is a spreadsheet || view type is mobile, we set this section's size to [0, 0].
		if (app.map._docLayer._docType === 'spreadsheet' || (<any>window).mode.isSmallScreenDevice() || this.sectionProperties.commentList.length === 0)
		{
			if (app.map._docLayer._docType === 'presentation' && this.sectionProperties.scrollAnnotation) {
				this.map.removeControl(this.sectionProperties.scrollAnnotation);
				this.sectionProperties.scrollAnnotation = null;
			}
		}
		else if (app.map._docLayer._docType === 'presentation') { // If there are comments but none of them are on the selected part.
			if (!this.sectionProperties.scrollAnnotation) {
				this.sectionProperties.scrollAnnotation = window.L.control.scrollannotation();
				this.sectionProperties.scrollAnnotation.addTo(this.map);
			}
		}
	}

	private isEditing(): boolean {
		const textBoxes = this.sectionProperties.commentList
			.flatMap((section: any) => [section.sectionProperties.nodeModifyText, section.sectionProperties.nodeReplyText])
			.filter((textBox: any) => textBox !== undefined);

		return textBoxes.includes(document.activeElement);
	}

	public getActiveEdit(): Comment {
		if (!this.sectionProperties.selectedComment) {
			return null;
		}
		if (this.sectionProperties.selectedComment.isEdit()) {
			return this.sectionProperties.selectedComment;
		}
		var openArray: Comment[] = [];
		this.getChildren(this.sectionProperties.selectedComment, openArray);
		for (var i = 0; i < openArray.length; i++) {
			if (openArray[i].isEdit()) {
				return openArray[i];
			}
		}
		return null;
	}

	public commentsHiddenOrNotPresent(): boolean {
		if (this.sectionProperties.show != true || this.sectionProperties.commentList.length == 0)
			return true;
		return false;
	}

	public setCollapsed(): void {
		if (this.sectionProperties.show != true || this.isEditing()) {
			return;
		}
		this.isCollapsed = true;
		this.unselect();
		for (var i: number = 0; i < this.sectionProperties.commentList.length; i++) {
			if (this.sectionProperties.commentList[i].sectionProperties.data.id !== 'new')
				this.sectionProperties.commentList[i].setCollapsed();
			$(this.sectionProperties.commentList[i].sectionProperties.container).addClass('collapsed-comment');
			if (this.sectionProperties.commentList[i].isRootComment())
				this.collapseReplies(i, this.sectionProperties.commentList[i].sectionProperties.data.id);
		}
	}

	public setExpanded(): void {
		this.isCollapsed = false;
		for (var i: number = 0; i < this.sectionProperties.commentList.length; i++) {
			this.sectionProperties.commentList[i].setExpanded();
			$(this.sectionProperties.commentList[i].sectionProperties.container).removeClass('collapsed-comment');
		}
	}

	public static getCommentWidth(): number {
		return 200 * 1.3 * app.dpiScale;
	}

	public static getBiggerCommentWidth(): number {
		return 588 * app.dpiScale;
	}

	/// If the current layout has more than one pages in a row, so the comment should be next to
	/// the document content instead of next to the page.
	private static isMultiColumnLayout(): boolean {
		const type = app.activeDocument.activeLayout.type;
		return (
			type === 'ViewLayoutMultiPage' ||
			type === 'ViewLayoutCompareChanges' ||
			type === 'ViewLayoutFileBased'
		);
	}

	private getCommentColumnX(availableSpace: number): number {
		// Follow horizontal scroll like the pages do (documentToViewX also
		// subtracts viewX), so scrolling right brings the comment column into
		// view instead of leaving it pinned off-screen.
		if (CommentSection.isMultiColumnLayout())
			return this.myTopLeft[0] - availableSpace - app.activeDocument.activeLayout.scrollProperties.viewX;

		if (document.documentElement.dir === 'rtl') {
			const shownComment = this.sectionProperties.commentList.find((comment: Comment) => comment.isContainerVisible());
			const width = shownComment ? shownComment.getCommentWidth() : this.sectionProperties.commentWidth;
			return (new cool.SimplePoint(0, 0)).vX - width;
		}

		let x = (app.activeDocument.fileSize.cX - app.activeDocument.activeLayout.viewedRectangle.cX1 - app.sectionContainer.getCanvasBoundingClientRect().x) * app.dpiScale;
		x += app.map.navigator ? app.map.navigator.navigationPanel.offsetWidth * app.dpiScale : 0;
		return x;
	}

	public keepsSelectedCommentBesideThePage(): boolean {
		// A small screen shows a comment in the mobile wizard, not beside the page.
		return !(<any>window).mode.isSmallScreenDevice()
			&& app.map._docLayer._docType === 'text'
			&& (!CommentSection.isMultiColumnLayout()
				|| app.activeDocument.activeLayout.type === 'ViewLayoutMultiPage')
			&& document.documentElement.dir !== 'rtl'
			&& !this.sectionProperties.showSelectedBigger;
	}

	private getDocumentCanvasWidth(): number {
		return parseInt((document.getElementById('document-canvas') as any).style.width);
	}

	private getSelectedCommentLeft(columnX: number): number {
		const isRTL = document.documentElement.dir === 'rtl';
		return Math.round(columnX / app.dpiScale) - this.sectionProperties.deflectionOfSelectedComment * (isRTL ? -1 : 1);
	}

	private getSelectedCommentOverflow(): number {
		const commentLeft = this.getSelectedCommentLeft(this.getCommentColumnX(this.calculateAvailableSpace()));
		const overflow = commentLeft + this.sectionProperties.commentWidth / app.dpiScale - this.getDocumentCanvasWidth();
		return overflow * app.dpiScale;
	}

	private scrollSelectedCommentBesideThePage(): boolean {
		const overflow = Math.round(this.getSelectedCommentOverflow());
		if (overflow <= 0)
			return true;

		app.activeDocument.activeLayout.scroll(overflow, 0);
		return Math.round(this.getSelectedCommentOverflow()) <= 0;
	}

	// Width of the empty space on one side of the document, in canvas pixels,
	// the unit the comment column widths and the section coordinates use.
	public calculateAvailableSpace() {
		if (CommentSection.isMultiColumnLayout()) {
			const layout = app.activeDocument.activeLayout as ViewLayoutMultiPage | ViewLayoutCompareChanges | ViewLayoutFileBased;
			const availableSpace = layout.getTotalSideSpace();
			return Math.round(availableSpace * 0.5);
		}
		else {
			const availableSpace = (this.containerObject.getDocumentAnchorSection().size[0] - app.activeDocument.fileSize.pX) * 0.5;
			// Rounding down keeps the two margins together within the gap.
			return Math.floor(availableSpace);
		}
	}

	public shouldCollapse (): boolean {
		if (app.map._docLayer._docType === 'text')
			return false;
		if (!this.containerObject.getDocumentAnchorSection() || app.map._docLayer._docType === 'spreadsheet' || (<any>window).mode.isSmallScreenDevice())
			return false;
		const availableSpace = this.calculateAvailableSpace();
		/*
			in case the comment section is half hidden and there
			is some space on the left side of the document (since
			the document is centered), we don't collapse the comments.
			the comments section doesn't end up in such layout normally,
			either the user resized the window, or zoomed in. both of
			those events are being listened to in ViewLayoutWriter and
			when that happens, `ViewLayoutWriter` shifts the document to
			the left through its `getCenteringOffset` override.
		*/
		if (app.activeDocument.activeLayout.viewHasEnoughSpaceToShowFullWidthComments())
			return false;
		// The space beside the page turns negative once the page is wider than
		// the view. That is less room than a narrow margin, so the comments
		// collapse there too.
		return availableSpace < this.sectionProperties.commentWidth;
	}

	public hideAllComments (): void {
		for (var i: number = 0; i < this.sectionProperties.commentList.length; i++) {
			if (!this.sectionProperties.doNotHideCommentTimer
				|| this.sectionProperties.commentList[i] !== this.sectionProperties.selectedComment)
				this.sectionProperties.commentList[i].hide();
			const part = app.map._docLayer._selectedPart;
			if (app.map._docLayer._docType === 'spreadsheet') {
				// Change drawing order so they don't prevent each other from being shown.
				if (parseInt(this.sectionProperties.commentList[i].sectionProperties.data.tab) === part) {
					this.sectionProperties.commentList[i].drawingOrder = 2;
				}
				else {
					this.sectionProperties.commentList[i].drawingOrder = 1;
				}
			}
		}

		if (app.map._docLayer._docType === 'spreadsheet')
			this.containerObject.applyDrawingOrders();
	}

	// Mobile.
	private getChildren(comment: any, array: Array<any>) {
		for (var i = 0; i < comment.sectionProperties.children.length; i++) {
			array.push(comment.sectionProperties.children[i]);
			if (comment.sectionProperties.children[i].sectionProperties.children.length > 0)
				this.getChildren(comment.sectionProperties.children[i], array);
		}
	}

	// Mobile.
	private getCommentListOneDimensionalArray() {
		// 1 dimensional array of ordered comments.
		var openArray = [];

		for (var i = 0; i < this.sectionProperties.commentList.length; i++) {
			if (this.sectionProperties.commentList[i].isRootComment()) {
				openArray.push(this.sectionProperties.commentList[i]);
				if (this.sectionProperties.commentList[i].sectionProperties.children.length > 0)
					this.getChildren(this.sectionProperties.commentList[i], openArray);
			}
		}
		return openArray;
	}

	private createCommentStructureWriter (menuStructure: any, threadOnly: any): void {
		var rootComment, comment;
		const commentList = this.getCommentListOneDimensionalArray();
		const showResolved = this.sectionProperties.showResolved;

		if (threadOnly) {
			if (!threadOnly.sectionProperties.data.trackchange && threadOnly.sectionProperties.data.parent !== '0')
				threadOnly = commentList[this.getIndexOf(threadOnly.sectionProperties.data.parent)];
		}

		for (var i = 0; i < commentList.length; i++) {
			if (commentList[i].isRootComment() || commentList[i].sectionProperties.data.trackchange) {
				var commentThread = [];
				do {
					comment = {
						id: 'comment' + commentList[i].sectionProperties.data.id,
						enable: true,
						data: commentList[i].sectionProperties.data,
						type: 'comment',
						text: commentList[i].sectionProperties.data.text,
						annotation: commentList[i],
						children: []
					};

					if (showResolved || comment.data.resolved !== 'true') {
						commentThread.unshift(comment);
					}
					i++;
				} while (commentList[i] && commentList[i].sectionProperties.data.parent !== '0');
				i--;

				if (commentThread.length > 0)
				{
					rootComment = {
						id: commentThread[commentThread.length - 1].id,
						enable: true,
						data: commentThread[commentThread.length - 1].data,
						type: 'rootcomment',
						text: commentThread[commentThread.length - 1].data.text,
						annotation: commentThread[commentThread.length - 1].annotation,
						children: commentThread
					};

					var matchingThread = threadOnly && threadOnly.sectionProperties.data.id === commentThread[0].data.id;
					if (matchingThread)
						menuStructure['children'] = commentThread;
					else if (!threadOnly)
						menuStructure['children'].push(rootComment);
				}
			}
		}
	}

	public createCommentStructureImpress (menuStructure: any, threadOnly: any): void {
		var rootComment;

		for (var i in this.sectionProperties.commentList) {
			const matchingThread = !threadOnly || (threadOnly && threadOnly.sectionProperties.data.id === this.sectionProperties.commentList[i].sectionProperties.data.id);
			if (matchingThread && (this.sectionProperties.commentList[i].sectionProperties.partIndex === app.map._docLayer._selectedPart || app.file.fileBasedView)) {
				rootComment = {
					id: 'comment' + this.sectionProperties.commentList[i].sectionProperties.data.id,
					enable: true,
					data: this.sectionProperties.commentList[i].sectionProperties.data,
					type: threadOnly ? 'comment' : 'rootcomment',
					text: this.sectionProperties.commentList[i].sectionProperties.data.text,
					annotation: this.sectionProperties.commentList[i],
					children: []
				};
				menuStructure['children'].push(rootComment);
			}
		}
	}

	public createCommentStructureCalc (menuStructure: any, threadOnly: any): void {
		var rootComment;
		const commentList = this.sectionProperties.commentList;
		const selectedTab = app.map._docLayer._selectedPart;

		for (var i: number = 0; i < commentList.length; i++) {
			var matchingThread = !threadOnly || (threadOnly && threadOnly.sectionProperties.data.id === commentList[i].sectionProperties.data.id);
			if (parseInt(commentList[i].sectionProperties.data.tab) === selectedTab && matchingThread) {
				rootComment = {
					id: 'comment' + commentList[i].sectionProperties.data.id,
					enable: true,
					data: commentList[i].sectionProperties.data,
					type: threadOnly ? 'comment' : 'rootcomment',
					text: commentList[i].sectionProperties.data.text,
					annotation: commentList[i],
					children: []
				};
				menuStructure['children'].push(rootComment);
			}
		}
	}

	// threadOnly - takes annotation indicating which thread will be generated
	public createCommentStructure (menuStructure: any, threadOnly: any): void {
		if (app.map._docLayer._docType === 'text') {
			this.createCommentStructureWriter(menuStructure, threadOnly);
		}
		else if (app.map._docLayer._docType === 'presentation' || app.map._docLayer._docType === 'drawing') {
			this.createCommentStructureImpress(menuStructure, threadOnly);
		}
		else if (app.map._docLayer._docType === 'spreadsheet') {
			this.createCommentStructureCalc(menuStructure, threadOnly);
		}
	}

	public isMobileCommentActive (): boolean {
		const newComment = document.getElementById(this.mobileCommentId);
		if (!newComment)
			return false;
		return newComment.style.display !== 'none'
	}

	public getMobileCommentModalId (): string {
		return this.mobileCommentModalId;
	}

	public newAnnotationMobile (comment: any, addCommentFn: any, isMod: any): void {
		const commentData = comment.sectionProperties.data;

		const callback = function(div: HTMLDivElement) {
			if (div.textContent || div.innerHTML) {
				var annotation = comment;

				annotation.sectionProperties.data.text = div.textContent;
				annotation.sectionProperties.data.html = div.innerHTML;
				comment.text = div.textContent;

				addCommentFn.call(annotation, annotation, comment);
				if (!isMod)
					this.containerObject.removeSection(annotation);
			}
			else {
				this.cancel(comment);
			}
		}.bind(this);

		let listId = 'mentionPopupList';
		if (this.map.mention)
			listId = this.map.mention.getPopupId() + 'List';
		const json = this.map.uiManager._modalDialogJSON(this.mobileCommentId, '', true, [
			{
				id: 'input-modal-input',
				type: 'multilineedit',
				text: (commentData.text && isMod ? commentData.text: ''),
				html: (commentData.html && isMod ? commentData.html: ''),
				contenteditable: true
			},
			{
				id: listId,
				type: 'treelistbox',
				text: '',
				enabled: true,
				singleclickactivate: false,
				fireKeyEvents: true,
				hideIfEmpty: true,
				entries: [] as Array<TreeEntryJSON>,
				noSearchField: true,
			},
			{
				id: '',
				type: 'buttonbox',
				text: '',
				enabled: true,
				children: [
					{
						id: 'response-cancel',
						type: 'pushbutton',
						text: _('Cancel'),
					},
					{
						id: 'response-ok',
						type: 'pushbutton',
						text: _('Save'),
						'has_default': true,
					}
				],
				vertical: false,
				layoutstyle: 'end'
			},
		]);

		const cancelFunction = function() {
			this.cancel(comment);
			this.map.uiManager.closeModal(this.mobileCommentModalId);
		}.bind(this);

		const mentionListCallback = function(objectType: any, eventType: any, object: any, index: number) {
				const mention = this.map.mention;
				if (eventType === 'close')
					mention.closeMentionPopup(false);
				else if (eventType === 'select' || eventType === 'activate') {
					const item = mention.getMentionUserData(index);
					const replacement = '@' + mention.getPartialMention();
					const uid = item.label ?? item.username
					if (uid !== '' && item.profile !== '')
						comment.autoCompleteMention(uid, item.profile, replacement)
					mention.closeMentionPopup(false);
				}
		}.bind(this);

		this.map.uiManager.showModal(json, [
			{id: 'response-ok', func: function() {
				if (typeof callback === 'function') {
					const input = document.getElementById('input-modal-input') as HTMLDivElement;
					callback(input);
				}
				this.map.uiManager.closeModal(this.mobileCommentModalId);
			}.bind(this)},
			{id: 'response-cancel', func: cancelFunction},
			{id: '__POPOVER__', func: cancelFunction},
			{id: '__DIALOG__', func: cancelFunction},
			{id: listId, func: mentionListCallback}
		]);

		app.layoutingService.appendLayoutingTask(() => {
			const multilineEditDiv = document.getElementById('input-modal-input');
			multilineEditDiv.addEventListener('input', function(ev: any){
				if (ev && app.map._docLayer._docType === 'text') {
					// special handling for mentions
					this.map?.mention.handleMentionInput(ev, comment.isNewPara());
				}
			}.bind(this));

			const tagTd = 'td',
			empty = '',
			tagDiv = 'div';
			const author = window.L.DomUtil.create('table', 'cool-annotation-table');
			app.LOUtil.dragSelectionAsText(author);
			const tbody = window.L.DomUtil.create('tbody', empty, author);
			const tr = window.L.DomUtil.create('tr', empty, tbody);
			const tdImg = window.L.DomUtil.create(tagTd, 'cool-annotation-img', tr);
			const tdAuthor = window.L.DomUtil.create(tagTd, 'cool-annotation-author', tr);
			const imgAuthor = window.L.DomUtil.create('img', 'avatar-img', tdImg);
			app.LOUtil.preventDrag(imgAuthor);
			const user = this.map.getViewId(commentData.author);
			if (this.map['wopi'] && this.map['wopi'].CommentAvatarUrl)
				imgAuthor.setAttribute('src', this.map['wopi'].CommentAvatarUrl);
			else
				app.LOUtil.setUserImage(imgAuthor, this.map, user);
			imgAuthor.setAttribute('width', 32);
			imgAuthor.setAttribute('height', 32);
			const authorAvatarImg = imgAuthor;
			const contentAuthor = window.L.DomUtil.create(tagDiv, 'cool-annotation-content-author', tdAuthor);
			const contentDate = window.L.DomUtil.create(tagDiv, 'cool-annotation-date', tdAuthor);

			$(contentAuthor).text(commentData.author);
			if (!this.map['wopi'] || !this.map['wopi'].CommentAvatarUrl)
				$(authorAvatarImg).attr('src', commentData.avatar);
			if (user >= 0) {
				const color = app.LOUtil.rgbToHex(this.map.getViewColor(user));
				$(authorAvatarImg).css('border-color', color);
			}

			if (commentData.dateTime) {
				// As on the comment card: the moment when the server sends one, the author's
				// wall clock otherwise.
				const d = commentData.dateTimeUtc ?
					new Date(commentData.dateTimeUtc) :
					new Date(commentData.dateTime.replace(/,.*/, ''));
				const dateOptions = { weekday: 'short', year: 'numeric', month: 'short', day: 'numeric' };
				$(contentDate).text(isNaN(d.getTime()) ? comment.dateTime: d.toLocaleDateString((<any>String).locale, <any>dateOptions));
			}

			const newAnnotationDialog = document.getElementById(this.mobileCommentId);
			$(newAnnotationDialog).css('width', '100%');
			const dialogInput = newAnnotationDialog.children[0];
			$(dialogInput).css('height', '30vh');
			const parent = newAnnotationDialog.parentElement;
			parent.insertBefore(author, parent.childNodes[0]);
			document.getElementById('input-modal-input').focus();
		});
	}

	public highlightComment (comment: any): void {
		this.removeHighlighters();

		const commentList = this.sectionProperties.commentList;
		let lastChild: any = this.getLastChildIndexOf(comment.sectionProperties.data.id);

		while (true && lastChild >= 0) {
			commentList[lastChild].highlight();
			if (commentList[lastChild].isRootComment())
				break;

			lastChild = this.getIndexOf(commentList[lastChild].sectionProperties.data.parent);
		}

		this.scrollCommentIntoView(comment);
	}

	public removeHighlighters (): void {
		var commentList = this.sectionProperties.commentList;
		for (var i: number = 0; i < commentList.length; i++) {
			if (commentList[i].sectionProperties.isHighlighted) {
				commentList[i].removeHighlight();
			}
		}
	}

	public removeItem (id: any): void {
		var annotation;
		for (var i = 0; i < this.sectionProperties.commentList.length; i++) {
			annotation = this.sectionProperties.commentList[i];
			if (annotation.sectionProperties.data.id === id) {
				this.containerObject.removeSection(annotation.name);
				this.sectionProperties.commentList.splice(i, 1);
				this.updateIdIndexMap();
				break;
			}
		}
		// Synchronize calcMasterList
		var masterElementIndex = this.sectionProperties.calcMasterList.findIndex(el => el.id == id);
		if (masterElementIndex >= 0) {
			this.sectionProperties.calcMasterList.splice(masterElementIndex, 1);
		}
		this.checkSize();
		app.map.fire('deleteannotation');
	}

	public startCommentPlacement(onPicked: (pick: CommentPlacementPick) => void): void {
		// An additional Insert Comment trigger while placement is already
		// pending is a no-op.
		if (this.placementOnPicked)
			return;

		const canvas = document.getElementById('document-canvas') as HTMLCanvasElement | null;
		if (!canvas)
			return;

		this.placementOnPicked = onPicked;
		canvas.classList.add('comment-placement-cursor');

		// Capture phase, before CanvasSectionContainer's onmousedown property
		// handler dispatches to MouseControl/etc.
		canvas.addEventListener('mousedown', this.onPlacementMouseDown, true);
		document.addEventListener('keydown', this.onPlacementKeyDown, true);
	}

	private exitCommentPlacement(): void {
		const canvas = document.getElementById('document-canvas') as HTMLCanvasElement | null;
		if (canvas) {
			canvas.removeEventListener('mousedown', this.onPlacementMouseDown, true);
			canvas.removeEventListener('mousemove', this.onPlacementMouseMove, true);
			canvas.removeEventListener('mouseup', this.onPlacementMouseUp, true);
			canvas.classList.remove('comment-placement-cursor');
		}
		document.removeEventListener('keydown', this.onPlacementKeyDown, true);
		this.removePlacementOverlay();
		this.placementOnPicked = null;
		this.placementStart = null;
	}

	private onPlacementMouseDown(e: MouseEvent): void {
		if (e.button !== 0) return; // ignore right/middle clicks
		e.stopImmediatePropagation();
		e.preventDefault();
		const canvas = e.currentTarget as HTMLCanvasElement;
		const rect = canvas.getBoundingClientRect();
		this.placementStart = {
			cX: e.clientX - rect.left,
			cY: e.clientY - rect.top,
		};
		// Track move/up on the canvas so a click-and-drag draws a rectangle.
		// A plain click without movement is handled by mouseup with the same
		// start/end point and falls through to point placement.
		canvas.addEventListener('mousemove', this.onPlacementMouseMove, true);
		canvas.addEventListener('mouseup', this.onPlacementMouseUp, true);
	}

	private onPlacementMouseMove(e: MouseEvent): void {
		if (!this.placementStart) return;
		e.stopImmediatePropagation();
		e.preventDefault();
		const canvas = e.currentTarget as HTMLCanvasElement;
		const rect = canvas.getBoundingClientRect();
		const cur = { cX: e.clientX - rect.left, cY: e.clientY - rect.top };
		const dx = cur.cX - this.placementStart.cX;
		const dy = cur.cY - this.placementStart.cY;
		if (!this.placementOverlay
			&& Math.hypot(dx, dy) < CommentSection.DRAG_THRESHOLD_PX)
			return;
		this.updatePlacementOverlay(canvas, rect, cur);
	}

	private onPlacementMouseUp(e: MouseEvent): void {
		if (e.button !== 0 || !this.placementStart) return;
		e.stopImmediatePropagation();
		e.preventDefault();
		const canvas = e.currentTarget as HTMLCanvasElement;
		const rect = canvas.getBoundingClientRect();
		const end = { cX: e.clientX - rect.left, cY: e.clientY - rect.top };
		this.finishCommentPlacement(canvas, end);
	}

	private updatePlacementOverlay(canvas: HTMLCanvasElement, rect: DOMRect,
		cur: { cX: number; cY: number }): void {
		if (!this.placementOverlay) {
			this.placementOverlay = document.createElement('div');
			this.placementOverlay.className = 'comment-placement-overlay';
			canvas.parentElement.appendChild(this.placementOverlay);
		}
		const x1 = Math.min(this.placementStart.cX, cur.cX);
		const y1 = Math.min(this.placementStart.cY, cur.cY);
		const w = Math.abs(cur.cX - this.placementStart.cX);
		const h = Math.abs(cur.cY - this.placementStart.cY);
		// rect.left/top are viewport-relative; the overlay is parented to the
		// canvas's parent, which uses the same offset, so add canvas.offsetLeft
		// /Top to align with the canvas position inside that parent.
		this.placementOverlay.style.left = (canvas.offsetLeft + x1) + 'px';
		this.placementOverlay.style.top = (canvas.offsetTop + y1) + 'px';
		this.placementOverlay.style.width = w + 'px';
		this.placementOverlay.style.height = h + 'px';
	}

	private removePlacementOverlay(): void {
		if (this.placementOverlay && this.placementOverlay.parentNode)
			this.placementOverlay.parentNode.removeChild(this.placementOverlay);
		this.placementOverlay = null;
	}

	private onPlacementKeyDown(e: KeyboardEvent): void {
		if (e.key !== 'Escape') return;
		e.stopImmediatePropagation();
		e.preventDefault();
		this.exitCommentPlacement();
	}

	private finishCommentPlacement(canvas: HTMLCanvasElement,
		end: { cX: number; cY: number }): void {
		const onPicked = this.placementOnPicked;
		const start = this.placementStart;
		// Treat the gesture as a drag-to-area when the user moved past the
		// threshold; otherwise it's a plain click and we anchor a 5x5 mm
		// marker at the click point (current behaviour, preserved by the
		// engine when no Width/Height args reach .uno:InsertAnnotation).
		const isDrag = Math.hypot(end.cX - start.cX, end.cY - start.cY)
			>= CommentSection.DRAG_THRESHOLD_PX;
		// canvasToDocumentPoint expects coordinates relative to the canvas DOM
		// element. Use the top-left corner of the dragged box as the anchor;
		// cap the bottom-right at the canvas in case the drag escaped it.
		const layout = app.activeDocument.activeLayout;
		const tlPoint = new cool.SimplePoint(0, 0);
		tlPoint.cX = isDrag ? Math.min(start.cX, end.cX) : end.cX;
		tlPoint.cY = isDrag ? Math.min(start.cY, end.cY) : end.cY;
		const docTL = layout.canvasToDocumentPoint(tlPoint);
		if (Number.isNaN(docTL.x) || Number.isNaN(docTL.y))
			return;

		let docBR = null;
		if (isDrag) {
			const brPoint = new cool.SimplePoint(0, 0);
			brPoint.cX = Math.max(start.cX, end.cX);
			brPoint.cY = Math.max(start.cY, end.cY);
			docBR = layout.canvasToDocumentPoint(brPoint);
			if (Number.isNaN(docBR.x) || Number.isNaN(docBR.y))
				return;
		}

		// docTL.x/.y are stacked-document twips. fileBasedView lays pages
		// out vertically with a fixed _spaceBetweenParts gap. Compute the
		// containing page and reject clicks that fell in a horizontal margin,
		// in an inter-page gap, or past the last page - the user should stay
		// in placement mode and try again on a real page.
		const docLayer = app.map._docLayer;
		const fbLayout =
			layout && layout.type === 'ViewLayoutFileBased'
				? (layout as ViewLayoutFileBased)
				: null;
		const docRects = fbLayout?.documentRectangles;
		const haveRects = docRects && docRects.length === docLayer._parts;
		let partIndex = -1;
		let yInPart = 0;
		let partTopTwips = 0;
		let partWidthTwips = docLayer._partWidthTwips;
		let partHeightTwips = docLayer._partHeightTwips;
		if (haveRects) {
			for (let i = 0; i < docRects.length; i++) {
				const r = docRects[i];
				if (docTL.y >= r.y1 && docTL.y < r.y1 + r.height) {
					partIndex = i;
					partTopTwips = r.y1;
					yInPart = docTL.y - r.y1;
					partWidthTwips = r.width;
					partHeightTwips = r.height;
					break;
				}
			}
			if (partIndex < 0) return;
			if (docTL.x < 0 || docTL.x > partWidthTwips || yInPart > partHeightTwips)
				return;
		} else {
			const additionPerPart = docLayer._partHeightTwips + docLayer._spaceBetweenParts;
			partIndex = Math.floor(docTL.y / additionPerPart);
			yInPart = docTL.y - partIndex * additionPerPart;
			partTopTwips = partIndex * additionPerPart;
			if (partIndex < 0 || partIndex >= docLayer._parts
				|| docTL.x < 0 || docTL.x > docLayer._partWidthTwips
				|| yInPart > docLayer._partHeightTwips)
				return;
		}

		// For a drag, clamp the bottom-right to the same page so a comment
		// that overshot the page boundary still produces a valid in-page area.
		if (docBR) {
			docBR.x = Math.min(docBR.x, partWidthTwips);
			docBR.y = Math.min(docBR.y, partTopTwips + partHeightTwips);
		}

		// Tear down placement mode, then hand the validated geometry to the
		// caller's routine. docTL/docBR are stacked-document twips; partIndex
		// and partTopTwips let the caller derive page-local coordinates or
		// switch the active part as it needs.
		this.exitCommentPlacement();
		onPicked({ partIndex, partTopTwips, docTL, docBR });
	}

	public click (annotation: any): void {
		this.select(annotation);
		app.map.fire('postMessage', {
			msgId: 'Clicked_Comment',
			args: { Id: annotation.sectionProperties.data.id }
		});
	}

	public save (annotation: any): void {
		var comment;
		if (annotation.sectionProperties.data.id === 'new') {
			// PDF click-to-place: when the user picked a position before
			// opening the editor, ship it as twips so core can place the
			// annotation there instead of (0, 0). Mirrors the EditAnnotation
			// pattern in CommentMarkerSubSection.sendAnnotationPositionChange.
			// PDF drag-to-area: when the user dragged out a rectangle,
			// also ship Width/Height so core stores the area as the PDF /Rect.
			let positionArgs: any = {};
			if (annotation.sectionProperties.data.position) {
				const pos = annotation.sectionProperties.data.position;
				let py = pos[1];
				if (app.file.fileBasedView)
					py -= annotation.sectionProperties.data.yAddition || 0;
				positionArgs = {
					PositionX: { type: 'int32', value: pos[0] },
					PositionY: { type: 'int32', value: py },
				};
				const size = annotation.sectionProperties.data.size;
				if (size) {
					positionArgs.Width = { type: 'int32', value: size[0] };
					positionArgs.Height = { type: 'int32', value: size[1] };
				}
			}
			comment = {
				Author: {
					type: 'string',
					value: annotation.sectionProperties.data.author
				},
				// send if html exists, and it's writer send just html, otherwise text
				... (app.map._docLayer._docType === 'text' &&
				     annotation.sectionProperties.data.html) ?
					{ Html: {
						type: 'string',
						value: annotation.sectionProperties.data.html
					} } :
					{ Text: {
						type: 'string',
						value: annotation.sectionProperties.data.text
					} },
				...positionArgs
			};
			var unoCommand = annotation.sectionProperties.data.threaded
				? '.uno:InsertThreadedComment' : '.uno:InsertAnnotation';
			this.expectAddedComment();
			if (app.file.fileBasedView) {
				this.map.setPart(app.map._docLayer._selectedPart, false);
				this.map.sendUnoCommand(unoCommand, comment, true /* force */);
				this.map.setPart(0, false);
			}
			else {
				this.map.sendUnoCommand(unoCommand, comment, true /* force */);
			}

			// Object is later removed in onACKComment when newly inserted comment object is available
			// It's to reduce the flicker when using comment autosave
			if (!CommentSection.autoSavedComment)
				this.removeItem(annotation.sectionProperties.data.id);
		} else if (annotation.sectionProperties.data.trackchange) {
			comment = {
				ChangeTrackingId: {
					type: 'long',
					value: annotation.sectionProperties.data.index
				},
				Text: {
					type: 'string',
					value: annotation.sectionProperties.data.text
				}
			};
			this.map.sendUnoCommand('.uno:CommentChangeTracking', comment, true /* force */);
		} else {
			comment = {
				Id: {
					type: 'string',
					value: annotation.sectionProperties.data.id
				},
				Author: {
					type: 'string',
					value: annotation.sectionProperties.data.author
				},
				// send if html exists, and it's writer send just html, otherwise text
				... (app.map._docLayer._docType === 'text' &&
				     annotation.sectionProperties.data.html) ?
					{ Html: {
						type: 'string',
						value: annotation.sectionProperties.data.html
					} } :
					{ Text: {
						type: 'string',
						value: annotation.sectionProperties.data.text
					} }
			};
			this.map.sendUnoCommand('.uno:EditAnnotation', comment, true /* force */);
		}
		this.unselect();
		this.removeCommentAttention(annotation);
		this.map.focus();
	}

	public reply (annotation: any): void {
		if (cool.Comment.isAnyEdit()) {
			this.navigateAndFocusComment(cool.Comment.isAnyEdit());
			return;
		}
		if ((<any>window).mode.isSmallScreenDevice()) {
			var avatar = undefined;
			var author = this.map.getViewName(app.map._docLayer._viewId);
			if (author in this.map._viewInfoByUserName) {
				avatar = this.map._viewInfoByUserName[author].userextrainfo.avatar;
			}

			if (app.map._docLayer._docType === 'presentation' || app.map._docLayer._docType === 'drawing') {
				this.newAnnotationMobile(annotation, annotation.onReplyClick, /* isMod */ false);
			}
			else {
				var replyAnnotation = {
					text: '',
					textrange: '',
					author: author,
					dateTime: new Date().toDateString(),
					id: annotation.sectionProperties.data.id,
					avatar: avatar,
					parent: annotation.sectionProperties.data.parent,
					anchorPos: [annotation.sectionProperties.data.anchorPos[0], annotation.sectionProperties.data.anchorPos[1]],
				};

				const name = cool.Comment.makeName(replyAnnotation) + '-reply';
				var replyAnnotationSection = new cool.Comment(name, replyAnnotation, replyAnnotation.id === 'new' ? {noMenu: true} : {}, this);

				this.newAnnotationMobile(replyAnnotationSection, annotation.onReplyClick, /* isMod */ false);
			}
		}
		else {
			annotation.reply();
			this.select(annotation, true);
			annotation.focus();
		}
	}

	public modify (annotation: any): void {
		if (!annotation.isAuthor())
			return;
		if (cool.Comment.isAnyEdit()) {
			this.navigateAndFocusComment(cool.Comment.isAnyEdit());
			return;
		}
		if ((<any>window).mode.isSmallScreenDevice()) {
			this.newAnnotationMobile(annotation, function(annotation: any) {
				this.save(annotation);
			}.bind(this), /* isMod */ true);
		}
		else {
			// Make sure that comment is not transitioning and comment menu is not open.
			var tempFunction = function() {
				setTimeout(function() {
					if (annotation.sectionProperties.container && annotation.sectionProperties.contextMenu === true
					) {
						tempFunction();
					}
					else {
						annotation.edit();
						this.select(annotation, true);
						annotation.focus();
					}
				}.bind(this), 1);
			}.bind(this);
			tempFunction();
		}
	}

	private showCollapsedReplies(rootIndex: number) {
		if (!this.sectionProperties.commentList.length)
			return;
		var lastIndex = this.getLastChildIndexOf(this.sectionProperties.commentList[rootIndex].sectionProperties.data.id);
		var rootComment = this.sectionProperties.commentList[rootIndex];

		while (rootIndex <= lastIndex) {
			this.sectionProperties.commentList[rootIndex].sectionProperties.container.style.display = '';
			this.sectionProperties.commentList[rootIndex].sectionProperties.container.style.visibility = '';
			$(this.sectionProperties.commentList[rootIndex].sectionProperties.container).removeClass('collapsed-comment');
			rootIndex++;
		}
		rootComment.updateThreadInfoIndicator();
	}

	private collapseReplies(rootIndex: number, rootId: number) {
		var lastChild = this.getLastChildIndexOf(rootId);

		$(this.sectionProperties.commentList[rootIndex].sectionProperties.container).addClass('collapsed-comment');
		for (var i = lastChild; i > rootIndex; i--) {
			this.sectionProperties.commentList[i].sectionProperties.container.style.display = 'none';
			$(this.sectionProperties.commentList[i].sectionProperties.container).addClass('collapsed-comment');
		}
		this.sectionProperties.commentList[i].updateThreadInfoIndicator();
	}

	private cssToCorePixels(cssPixels: number) {
		return cssPixels * app.dpiScale;
	}

	public select (annotation: Comment, force: boolean = false): void {
		app.console.debug('comment show requested: ' + annotation?.sectionProperties.data.id
			+ ' anchor ' + annotation?.sectionProperties.data.anchorPos
			+ ' pendingInit ' + annotation?.pendingInit
			+ ' selected ' + this.sectionProperties.selectedComment?.sectionProperties.data.id
			+ ' force ' + force);
		if (annotation && (force
			|| (!annotation.pendingInit && annotation !== this.sectionProperties.selectedComment
			&& (annotation.sectionProperties.data.resolved !== 'true' || this.sectionProperties.showResolved)
			))) {
			// Select the root comment
			var idx = this.getRootIndexOf(annotation.sectionProperties.data.id);

			// Selection covers a whole thread, so clicking a reply selects its root.
			// This is the card the click landed on, and the one shown in full.
			this.sectionProperties.expandedComment = annotation;

			// no need to reselect comment, it will cause to scroll to root comment unnecessarily
			if (this.sectionProperties.selectedComment === this.sectionProperties.commentList[idx]) {
				this.update();
				return;
			}

			// Unselect first if there anything selected
			if (this.sectionProperties.selectedComment)
				this.unselect();

			this.sectionProperties.selectedComment = this.sectionProperties.commentList[idx];

			if (this.sectionProperties.selectedComment && !$(this.sectionProperties.selectedComment.sectionProperties.container).hasClass('annotation-active')) {
				$(this.sectionProperties.selectedComment.sectionProperties.container).addClass('annotation-active');
			}

			if (app.map._docLayer._docType === 'text' && this.sectionProperties.showSelectedBigger) {
				this.setThreadPopup(this.sectionProperties.selectedComment, true);
			}

			this.scrollCommentIntoView(annotation);

			const selectedComment = this.sectionProperties.selectedComment;
			if (this.isCollapsed) {
				this.showCollapsedReplies(idx);
				selectedComment.updateThreadInfoIndicator();
			}

			if (app.map._docLayer._docType !== 'spreadsheet') {
				this.sectionProperties.selectedComment?.setContainerPos(true, this.sectionProperties.canvasContainerBounds);
			}

			if (app.map._docLayer._docType === 'presentation' || app.map._docLayer._docType === 'drawing'
				|| app.map._docLayer._docType === 'text')
				this.listenForClickOutsideComment(true);

			this.update();
		}
	}

	// Focus the edit icon of the given comment, else its menu: only the
	// author's comments have an edit icon
	private focusCommentButton(comment: Comment): void {
		var container = comment.sectionProperties.container;
		app.layoutingService.appendLayoutingTask(() => {
			var editIcon = container?.querySelector(
				'.cool-annotation-menu-edit',
			) as HTMLElement;
			if (editIcon) editIcon.focus();
			// a hidden edit icon does not take the focus
			if (!editIcon || document.activeElement !== editIcon)
				comment.sectionProperties.menu?.focus();
		});
	}

	private isCommentVerticallyInView (comment: Comment): boolean {
		const container = comment.sectionProperties.container;
		if (!container || !comment.isContainerVisible())
			return false;
		const rect = container.getBoundingClientRect();
		const documentRect = document.getElementById('document-container').getBoundingClientRect();
		return rect.top >= documentRect.top && rect.bottom <= documentRect.bottom;
	}

	private scrollCommentIntoView (comment: Comment) {
		if (CommentSection.importingComments || CommentSection.showingEveryComment
			|| !comment)
			return;

		if (!comment.sectionProperties || !comment.sectionProperties.data) {
			app.console.error('scrollCommentIntoView: comment without valid data');
			return;
		}

		const rootComment = this.sectionProperties.commentList[
			this.getRootIndexOf(comment.sectionProperties.data.id)];

		if (!rootComment) {
			app.console.error('scrollCommentIntoView: cannot find root comment with id: "' + comment.sectionProperties.data.id + '"');
			return;
		}

		if (!rootComment.sectionProperties.data.anchorSPoint) {
			const anchorPos = rootComment.sectionProperties.data.anchorPos;
			rootComment.sectionProperties.data.anchorSPoint = new cool.SimplePoint(anchorPos[0], anchorPos[1]);
		}

		const anchorPos = rootComment.sectionProperties.data.anchorSPoint;
		const isSpreadsheet = app.map._docLayer._docType === 'spreadsheet';
		const cellRange = isSpreadsheet ? rootComment.sectionProperties.data.cellRange : null;

		let leftTwips: number = anchorPos.toArray()[0];
		let topTwips: number = anchorPos.toArray()[1];
		if (cellRange) {
			// The sheet geometry gives the anchor cell in the same twips that the
			// viewed rectangle and the split position are measured in, exact down
			// to the grid line the cell starts on.
			const cellRectangle = app.map._docLayer._cellRangeToTwipRect(cellRange).toRectangle();
			leftTwips = cellRectangle[0];
			topTwips = cellRectangle[1];
		}
		else if (isSpreadsheet && rootComment.sectionProperties.data.id !== 'new') {
			// anchorPos is in display twips but the checks below expect print-twips.
			const anchorPrintTwips = (app.map._docLayer.sheetGeometry as cool.SheetGeometry)
				.getPrintTwipsPointFromTile(new cool.Point(leftTwips, topTwips));
			leftTwips = anchorPrintTwips.x;
			topTwips = anchorPrintTwips.y;
		}

		const layout = app.activeDocument.activeLayout;
		const view = layout.viewedRectangle;
		// Frozen rows and columns hold the top and the left of the view, so the pane
		// that actually scrolls starts this far into it. The split line itself is
		// the first grid line of that pane.
		const split = isSpreadsheet && app.calc.splitCoordinate
			? app.calc.splitCoordinate : new cool.SimplePoint(0, 0);
		const splitXPixels = split.pX;
		const splitYPixels = split.pY;

		const commentHeight = this.cssToCorePixels(rootComment.getCommentHeight());
		const commentBottomTwips = topTwips + Math.round(commentHeight * app.pixelsToTwips);
		const topVisible = CommentSection.isInScrollingPane(topTwips, split.y, view.y1, view.y2);
		const bottomVisible = CommentSection.isInScrollingPane(
			commentBottomTwips, split.y, view.y1, view.y2);

		let scrollX: number = view.pX1;
		let scrollY: number = view.pY1;

		// An anchor inside the frozen rows keeps its place on screen, so the
		// vertical position stays as it is.
		const pinnedByFrozenRows = topTwips < split.y;
		const alreadyShown = app.map._docLayer._docType === 'text' && this.isCommentVerticallyInView(comment);

		if (!pinnedByFrozenRows && !alreadyShown && (!topVisible || !bottomVisible)) {
			const topPixels = topTwips * app.twipsToPixels;
			const topBottom = this.getScreenTopBottom();
			const viewHeight = topBottom[1] - topBottom[0];
			// The anchor has to land below the frozen rows, in the pane that scrolls.
			const paneHeight = viewHeight - splitYPixels;
			const needsScrollDown = topPixels > topBottom[0] + splitYPixels;
			// Have a margin of 5% of the scrolling pane's height, to avoid edge
			// effects (e.g. when top of comment aligned with anchor will not fit
			// to view)
			scrollY = topPixels - splitYPixels - paneHeight * 0.05;
			if (needsScrollDown) {
				// Only consider when the comment can fit into view
				const bottomViewPos = topPixels + commentHeight + paneHeight * 0.05 - viewHeight;
				if (bottomViewPos < scrollY)
					scrollY = bottomViewPos;
			}
			scrollY = Math.round(scrollY);
		}

		// A Calc comment is anchored to a cell, and that cell can be off screen
		// sideways too. Frozen columns keep their own place on screen, so the target
		// is measured from where the scrolling pane starts, and it puts the anchor
		// near the left edge of that pane with the same 5% margin. Sheets that run
		// right to left keep the horizontal position they have.
		const pinnedByFrozenColumns = leftTwips < split.x;
		const leftVisible = CommentSection.isInScrollingPane(leftTwips, split.x, view.x1, view.x2);

		if (isSpreadsheet && !app.map._docLayer.isCalcRTL()
			&& !pinnedByFrozenColumns && !leftVisible) {
			const paneWidth = view.pWidth - splitXPixels;
			scrollX = Math.round(
				leftTwips * app.twipsToPixels - splitXPixels - paneWidth * 0.05);
		}

		const besideThePage = this.keepsSelectedCommentBesideThePage();
		const multiColumn = CommentSection.isMultiColumnLayout();

		if (besideThePage && !multiColumn)
			scrollX = Math.max(scrollX, Math.round(view.pX1 + this.getSelectedCommentOverflow()));

		if (scrollX !== view.pX1 || scrollY !== view.pY1) {
			layout.scrollTo(scrollX, scrollY);

			if (isSpreadsheet) {
				rootComment.positionCalcComment();
				rootComment.focus();
			}
		}

		if (besideThePage)
			this.pendingSelectedCommentReveal = !this.scrollSelectedCommentBesideThePage();
	}

	// Where a document position on one axis sits: the pane that scrolls runs from
	// the split line, where the frozen rows or columns end, to the far edge of the
	// view. Positions are in twips.
	private static isInScrollingPane (position: number, split: number,
		viewStart: number, viewEnd: number): boolean {
		return position >= viewStart + split && position <= viewEnd;
	}

	/// returns canvas top and bottom position in core pixels
	public getScreenTopBottom(): Array<number> {
		const screenTop = app.activeDocument.activeLayout.viewedRectangle.pY1;
		const mapEl = Util.getElementOrWarn('map');
		if (!mapEl) return [screenTop, screenTop];
		const screenBottom = screenTop + this.cssToCorePixels(mapEl.clientHeight);

		return [screenTop, screenBottom];
	}

	public unselect (): void {
		app.console.debug('comment unselected: ' + this.sectionProperties.selectedComment?.sectionProperties.data.id);
		this.pendingSelectedCommentReveal = false;
		this.listenForClickOutsideComment(false);
		if (this.sectionProperties.selectedComment && this.sectionProperties.selectedComment.sectionProperties.data.id != 'new') {
			if (this.sectionProperties.selectedComment.sectionProperties.isHighlighted)
				this.sectionProperties.selectedComment.removeHighlight();
			for (const comment of this.sectionProperties.commentList) {
				if (window.L.DomUtil.hasClass(comment.sectionProperties.container, 'annotation-active'))
					window.L.DomUtil.removeClass(comment.sectionProperties.container, 'annotation-active');
			}

			if (app.map._docLayer._docType === 'spreadsheet')
				this.sectionProperties.selectedComment.hide();

			if (this.sectionProperties.commentsAreListed && this.isCollapsed) {
				this.sectionProperties.selectedComment.setCollapsed();
				this.collapseReplies(this.getRootIndexOf(this.sectionProperties.selectedComment.sectionProperties.data.id), this.sectionProperties.selectedComment.sectionProperties.data.id);
			}
			if (app.map._docLayer._docType === 'text' && this.sectionProperties.showSelectedBigger) {
				this.setThreadPopup(this.sectionProperties.selectedComment, false);
				this.sectionProperties.showSelectedBigger = false;
			}

			const previouslySelectedComment = this.sectionProperties.selectedComment;
			this.sectionProperties.selectedComment = null;
			this.sectionProperties.expandedComment = null;
			if (app.map._docLayer._docType !== 'spreadsheet') {
				previouslySelectedComment.setContainerPos(true, this.sectionProperties.canvasContainerBounds); // Must be done after we clear the selection since as it resets the z-index based on this...
			}

			this.update();
		}
	}


	// Escape selected comment and also comment in full view mode.
	private escapeSelectedComment() {
		this.escapeListener = (e: KeyboardEvent) => {
			if (e.key !== 'Escape') return;
			this.unselect();
			this.map.focus();
		};

		document.addEventListener('keydown', this.escapeListener);
	}

	// Whether a card of the thread that starts at rootIndex is in edit mode.
	private threadInEditMode (rootIndex: number): boolean {
		const commentList = this.sectionProperties.commentList;
		if (rootIndex < 0)
			return false;

		for (let i = rootIndex; i < commentList.length; i++) {
			// A comment with no parent is the root of the next thread.
			if (i > rootIndex && commentList[i].sectionProperties.data.parent === '0')
				break;
			if (commentList[i].isEdit())
				return true;
		}
		return false;
	}

	// In Impress and Draw a comment is opened by clicking its avatar and stays
	// open until the user clicks away onto the slide or the grey area around it.
	// The whole document view, slide and grey area alike, is painted on the
	// single document canvas, so while a comment is open a click whose target is
	// that canvas is a click outside the comment. A click on the comment, on its
	// marker, or on a popup carries a different target, so it leaves the open
	// comment alone.
	private onClickOutsideComment = (e: MouseEvent): void => {
		const target = e.target as HTMLElement;
		if (!target || target.id !== 'document-canvas')
			return;

		const selected = this.sectionProperties.selectedComment;
		if (!selected)
			return;

		// A reply pane can be open on any card of the thread, not only on its root.
		if (this.threadInEditMode(this.getRootIndexOf(selected.sectionProperties.data.id)))
			return;

		// A click that leaves the text cursor where it was sends no new position, so
		// ask the open comment again with the position as it stands.
		if (app.map._docLayer._docType === 'text') {
			selected.onCursorPositionChanged(app.file.textCursor.rectangle.clone());
			return;
		}

		app.console.debug('comment closed by a click outside: ' + selected.sectionProperties.data.id
			+ ' click at ' + e.clientX + ',' + e.clientY);
		this.unselect();
	};

	// The listener lives only while a comment is open, attached on select and
	// detached on unselect.
	private listenForClickOutsideComment(listen: boolean): void {
		const documentContainer = document.getElementById('document-container');
		if (!documentContainer)
			return;

		if (listen)
			documentContainer.addEventListener('click', this.onClickOutsideComment);
		else
			documentContainer.removeEventListener('click', this.onClickOutsideComment);
	}

	private setThreadPopup (comment: Comment, popup: boolean) {
		if (popup && !$(comment.sectionProperties.container).hasClass('annotation-pop-up'))
			$(comment.sectionProperties.container).addClass('annotation-pop-up');
		else if (!popup && $(comment.sectionProperties.container).hasClass('annotation-pop-up'))
			$(comment.sectionProperties.container).removeClass('annotation-pop-up');

		for (const childComment of comment.sectionProperties.children) {
			this.setThreadPopup(childComment, popup);
		}
	}

	public toggleShowBigger (comment: Comment) {
		const rootComment = this.sectionProperties.commentList[this.getRootIndexOf(comment.sectionProperties.data.id)];
		const isSelected = this.sectionProperties.selectedComment === rootComment;
		if (this.sectionProperties.showSelectedBigger && isSelected) {
			this.sectionProperties.showSelectedBigger = false;
			this.setThreadPopup(this.sectionProperties.selectedComment, false);
		}
		else if (!isSelected) {
			if (this.sectionProperties.selectedComment)
				this.unselect();
			this.sectionProperties.showSelectedBigger = true;
			this.select(comment);
		}
		else {
			this.sectionProperties.showSelectedBigger = true;
			this.setThreadPopup(rootComment, true);
			this.scrollCommentIntoView(comment);
		}
		this.update();
	}

	public showInNavigator(comment: Comment) {
		if (app.map.getDocType() === 'text' || app.map.getDocType() === 'spreadsheet') {
			app.dispatcher.dispatch('showcommentsnavigator', comment.sectionProperties.data.id);
		}
	}

	public saveReply (annotation: any): void {
		const comment = {
			Id: {
				type: 'string',
				value: annotation.sectionProperties.data.id
			},
			// send if html exists, and it's writer send just html, otherwise text
			... (app.map._docLayer._docType === 'text' &&
			     annotation.sectionProperties.data.html) ?
				{ Html: {
					type: 'string',
					value: annotation.sectionProperties.data.html
				} } :
				{ Text: {
					type: 'string',
					value: annotation.sectionProperties.data.reply
				} }
		};

		this.expectAddedComment();
		if (app.map._docLayer._docType === 'text' || app.map._docLayer._docType === 'spreadsheet')
			this.map.sendUnoCommand('.uno:ReplyComment', comment);
		else if (app.map._docLayer._docType === 'presentation')
			this.map.sendUnoCommand('.uno:ReplyToAnnotation', comment);

		this.unselect();
		this.map.focus();
	}

	public cancel (annotation: any): void {
		this.removeCommentAttention(annotation);

		if (annotation.sectionProperties.data.id === 'new') {
			this.removeItem(annotation.sectionProperties.data.id);
		}
		if (this.sectionProperties.selectedComment === annotation) {
			this.unselect();
		} else {
			this.update();
		}
		this.map.focus();
	}

	private ignoreCursorUntilUserInput (): void {
		if (this.endCursorMovedByRemove)
			return;
		const events = ['mousedown', 'keydown', 'touchstart'];
		this.endCursorMovedByRemove = () => {
			this.cardBesideRemoved = null;
			for (const name of events)
				document.removeEventListener(name, this.endCursorMovedByRemove, true);
			this.endCursorMovedByRemove = null;
		};
		for (const name of events)
			document.addEventListener(name, this.endCursorMovedByRemove, true);
	}

	public onRedlineAccept (e: any): void {
		const command = {
			AcceptTrackedChange: {
				type: 'unsigned short',
				value: e.id.substring('change-'.length)
			}
		};
		this.map.sendUnoCommand('.uno:AcceptTrackedChange', command);
		this.unselect();
		this.map.focus();
	}

	public onRedlineReject (e: any): void {
		const command = {
			RejectTrackedChange: {
				type: 'unsigned short',
				value: e.id.substring('change-'.length)
			}
		};
		this.map.sendUnoCommand('.uno:RejectTrackedChange', command);
		this.unselect();
		this.map.focus();
	}

	public remove (id: any): void {
		var removedComment = this.getComment(id);
		if (removedComment && !removedComment.canRemove())
			return;

		const comment = {
			Id: {
				type: 'string',
				value: id
			}
		};

		if (removedComment) {
			removedComment.sectionProperties.selfRemoved = true;
		}
		if (app.file.fileBasedView) // We have to set the part from which the comment will be removed as selected part before the process.
			this.map.setPart(app.map._docLayer._selectedPart, false);

		if (app.map._docLayer._docType === 'text') {
			// The thread is unselected below, which changes the heights of
			// its cards, so the card beside the removed one is taken now.
			if (removedComment)
				this.rememberCardBesideRemoved(removedComment);
			this.ignoreCursorUntilUserInput();
			this.map.sendUnoCommand('.uno:DeleteComment', comment);
		}
		else if (app.map._docLayer._docType === 'presentation' || app.map._docLayer._docType === 'drawing')
			this.map.sendUnoCommand('.uno:DeleteAnnotation', comment);
		else if (app.map._docLayer._docType === 'spreadsheet')
			this.map.sendUnoCommand('.uno:DeleteNote', comment);

		if (app.file.fileBasedView)
			this.map.setPart(0, false);

		this.unselect();
		this.map.focus();
	}

	public removeThread (id: any): void {
		const rootComment = this.getComment(id);
		if (rootComment && !rootComment.canRemove())
			return;

		const comment = {
			Id: {
				type: 'string',
				value: id
			}
		};
		if (app.map._docLayer._docType === 'text')
			this.ignoreCursorUntilUserInput();
		this.map.sendUnoCommand('.uno:DeleteCommentThread', comment);
		this.unselect();
		this.map.focus();
	}

	public resolve (annotation: any): void {
		if (!annotation.canModerate())
			return;
		const comment = {
			Id: {
				type: 'string',
				value: annotation.sectionProperties.data.id
			}
		};
		this.map.sendUnoCommand('.uno:ResolveComment', comment);
	}

	public resolveThread (annotation: any): void {
		if (!annotation.canModerate())
			return;
		const comment = {
			Id: {
				type: 'string',
				value: annotation.sectionProperties.data.id
			}
		};
		this.map.sendUnoCommand('.uno:ResolveCommentThread', comment);
	}

	public promote(annotation: any): void {
		if (!annotation.isAuthor())
			return;
		const comment = {
			Id: {
				type: 'string',
				value: annotation.sectionProperties.data.id
			}
		};
		this.map.sendUnoCommand('.uno:PromoteComment', comment);
	}

	public getIndexOf (id: any): number {
		const index = this.idIndexMap.get(id);
		return (index === undefined) ? -1 : index;
	}

	private isSubThreadResolved(annotation: Comment): boolean {
		if (annotation.sectionProperties.data.resolved !== 'true')
			return false;
		for (var i = 0; i < annotation.sectionProperties.children.length; i++) {
			if (!this.isSubThreadResolved(annotation.sectionProperties.children[i]))
				return false;
		}
		return true;
	}

	public isThreadResolved(annotation: Comment): boolean {
		if (annotation.isRootComment())
			return this.isSubThreadResolved(annotation);
		const index = this.getRootIndexOf(annotation.sectionProperties.data.parent);
		const top_comment = this.sectionProperties.commentList[index];
		return this.isSubThreadResolved(top_comment);
	}

	public isShownBig (annotation: any): boolean {
		return this.sectionProperties.showSelectedBigger
			&& this.sectionProperties.selectedComment === this.sectionProperties.commentList[this.getRootIndexOf(annotation.sectionProperties.data.id)];
	}

	public onResize (): void {
		// A browser zoom changes app.dpiScale and arrives as a resize.
		this.sectionProperties.commentWidth = CommentSection.getCommentWidth();
		this.sectionProperties.commentWidthBigger = CommentSection.getBiggerCommentWidth();
		this.checkCollapseState();
		// When window is resized, it may mean that comment wizard is closed. So we hide the highlights.
		this.removeHighlighters();
		this.update();
	}

	public onNewDocumentTopLeft (): void {
		if (app.map._docLayer._docType === 'spreadsheet') {
			if (this.sectionProperties.selectedComment && !this.sectionProperties.doNotHideCommentTimer)
				this.sectionProperties.selectedComment.hide();
		}

		this._commentPositionDirty = true;
	}

	// The comments are laid out again on the next frame, without animation.
	public layoutOnNextDraw (): void {
		this._commentPositionDirty = true;
		app.sectionContainer.requestReDraw();
	}

	public onDraw (frameCount?: number, elapsedTime?: number): void {
		if (this._commentPositionDirty) {
			this._commentPositionDirty = false;
			var previousAnimationState = this.disableLayoutAnimation;
			this.disableLayoutAnimation = true;
			this.update(false);
			this.disableLayoutAnimation = previousAnimationState;
		}
	}

	private showHideComments (): void {
		for (var i: number = 0; i < this.sectionProperties.commentList.length; i++) {
			this.showHideComment(this.sectionProperties.commentList[i]);
		}
	}

	public showHideComment (annotation: Comment): void {
		// This manually shows/hides comments. A hidden comment is shown again only while comments
		// as a whole are shown.
		const commentsShown = this.sectionProperties.show !== false;
		if (!this.sectionProperties.showResolved && app.map._docLayer._docType === 'text') {
			const hide = annotation.isContainerVisible() && annotation.sectionProperties.data.resolved === 'true';

			if (hide && annotation.isContainerVisible()) {
				if (this.sectionProperties.selectedComment == annotation) {
					this.unselect();
				}
				annotation.hide();
				annotation.update();
			}
			else if (!hide && !annotation.isContainerVisible() && annotation.sectionProperties.data.resolved === 'false'
				&& commentsShown) {
				annotation.show();
				annotation.update();
			}
			this.update();
		}
		else if (app.map._docLayer._docType === 'presentation' || app.map._docLayer._docType === 'drawing') {
			if (annotation.sectionProperties.partIndex === app.map._docLayer._selectedPart || app.file.fileBasedView) {
				if (!annotation.isContainerVisible() && commentsShown) {
					annotation.show();
					annotation.update();
					this.update();
				}
			}
			else {
				annotation.hide();
				annotation.update();
				this.update();
			}
		}
	}

	public add (comment: any): cool.Comment {
		if (!comment.sectionProperties) {
			const name = cool.Comment.makeName(comment);
			const temp = new cool.Comment(name, comment, comment.id === 'new' ? {noMenu: true} : {}, this);
			temp.sectionProperties.data = comment;
			comment = temp;
		}

		comment.sectionProperties.noMenu  = comment.sectionProperties.data.id === 'new' ? true : false;

		/*
			Remove if a comment with the same id exists.
			When user deletes a parent and a child of that parent and undoes the operation respectively:
				* The first undo: Core side sends the deleted child - this is fine.
				* The second undo: Core side sends parent and child together - which is not fine. We already had the child with the first undo command.
			So, delete if a comment already exists and trust core side about the ids of the comments.
		*/
		const existing = this.containerObject.getSectionWithName(comment.name) as cool.Comment;
		if (existing) {
			this.removeItem(existing.sectionProperties.data.id);
			// A section that is in the container but not in the list goes here.
			if (this.containerObject.doesSectionExist(comment.name))
				this.containerObject.removeSection(comment.name);
		}

		// The list holds only comments that are in the container, because only those have
		// a card.
		if (!this.containerObject.addSection(comment)) {
			app.console.error('CommentSection.add: cannot add comment section "' + comment.name + '"');
			return this.containerObject.getSectionWithName(comment.name) as cool.Comment;
		}
		this.sectionProperties.commentList.push(comment);

		this.adjustParentAdd(comment);
		this.orderCommentList(); // Also updates the index map.
		this.checkSize();

		if (this.isCollapsed && comment.sectionProperties.data.id !== 'new')
			comment.setCollapsed();
		else
		comment.setExpanded();

		// check if we are the author
		// then select it so it does not get lost in a long list of comments and replies.
		const authorName = this.map.getViewName(app.map._docLayer._viewId);
		const newComment = comment.sectionProperties.data.id === 'new';
		if (!newComment && (authorName === comment.sectionProperties.data.author)) {
			this.select(comment);
		}

		app.map.fire('insertannotation');
		return comment;
	}

	public adjustRedLine (redline: any): boolean {
		// All sane values ?
		if (!redline.textRange) {
			console.warn('Redline received has invalid textRange');
			return false;
		}

		// transform change tracking index into an id
		redline.id = 'change-' + redline.index;
		redline.parent = '0'; // Redlines don't have parents, we need to specify this for consistency.
		redline.anchorPos = this.stringToRectangles(redline.textRange)[0];
		redline.anchorSPoint = new cool.SimplePoint(redline.anchorPos[0], redline.anchorPos[1]);
		redline.trackchange = true;
		redline.text = redline.comment;
		redline.rectanglesOriginal = this.stringToRectangles(redline.textRange || redline.anchorPos || redline.rectangle); // This unmodified version will be kept for re-calculations.

		return true;
	}

	public getComment (id: any): any {
		const index = this.getIndexOf(id);
		return index == -1 ? null : this.sectionProperties.commentList[index];
	}

	private checkIfCommentHasPreAssignedChildren(comment: CommentSection) {
		for (var i = 0; i < this.sectionProperties.commentList.length; i++) {
			var possibleChild: Comment = this.sectionProperties.commentList[i];
			if (possibleChild.sectionProperties.possibleParentCommentId !== null) {
				if (possibleChild.sectionProperties.possibleParentCommentId === comment.sectionProperties.data.id) {
					if (!comment.sectionProperties.children.includes(possibleChild))
						comment.sectionProperties.children.push(possibleChild);

					possibleChild.sectionProperties.data.parent = comment.sectionProperties.data.id;
					if (app.map._docLayer._docType === 'text')
						possibleChild.sectionProperties.data.parentId = comment.sectionProperties.data.id;

					possibleChild.sectionProperties.possibleParentCommentId = null;
				}
			}
		}
	}

	// Adjust parent-child relationship, if required, after `comment` is added
	public adjustParentAdd (comment: any): void {
		if (comment.sectionProperties.data.parent === undefined)
			comment.sectionProperties.data.parent = '0';

		if (comment.sectionProperties.data.parent !== '0') {
			var parentIdx = this.getIndexOf(comment.sectionProperties.data.parent);
			if (parentIdx === -1) {
				console.warn('adjustParentAdd: No parent comment to attach received comment to. ' +
					'Parent comment ID sought is :' + comment.sectionProperties.data.parent + ' for current comment with ID : ' + comment.sectionProperties.data.id);
				comment.sectionProperties.possibleParentCommentId = comment.sectionProperties.data.parent; // Save the proposed parentId so we can remember if such parent appears.
				comment.setAsRootComment(); // Set this to default since there is no such parent at the moment.
			}
			else {
				var parentComment = this.sectionProperties.commentList[parentIdx];
				if (parentComment && !parentComment.sectionProperties.children.includes(comment))
					parentComment.sectionProperties.children.unshift(comment);
			}
		}

		// Check if any of the child comments targets the newly added comment as parent.
		this.checkIfCommentHasPreAssignedChildren(comment);
	}

	// Adjust parent-child relationship, if required, after `comment` is removed
	public adjustParentRemove (comment: any): void {
		var parentIdx = this.getIndexOf(comment.getParentCommentId());

		// If a child comment is removed.
		var parentComment = this.sectionProperties.commentList[parentIdx];
		if (parentComment) {
			var index = parentComment.getIndexOfChild(comment);
			if (index >= 0)
				parentComment.removeChildByIndex(index); // Removed comment has a parent. Remove the comment also from its parent's list.
		}

		// If a parent comment is removed.
		for (var i = 0; i < comment.getChildrenLength(); i++) { // Loop over removed comment's children.
			var childComment = comment.getChildByIndex(i);
			if (childComment)
				childComment.setAsRootComment(); // The children have no parent comment any more.
		}
	}

	public overWriteCommentChanges(obj: any, editComment: Comment) {
		this.clearAutoSaveStatus();
		editComment.onCancelClick(null);
		this.onACKComment(obj);
	}

	public handleCommentConflict(obj: any, editComment: Comment) {
		if (document.getElementById(this.map.uiManager.generateModalId('comments-update')))
			return;

		if (obj.comment.action === 'Remove' || obj.comment.action === 'RedlinedDeletion') {
			JSDialog.showInfoModalWithOptions(
				'comments-update', {
				'title':_('Comments Updated'),
				'messages': [_('Another user has removed this comment.')],
				'buttons': [{'text': _('OK'),
				'callback': () => {
					this.overWriteCommentChanges(obj, editComment);
				}}],
				'withCancel': false}
			);
			return;
		}

		this.map.uiManager.showYesNoButton(
			'comments-update',
			_('Comments Updated'),
			_('Another user has updated the comment. Would you like to overwrite those changes?'),
			_('Overwrite'),
			_('Update'),
			null,
			() => {
				this.overWriteCommentChanges(obj, editComment);
			}, false
		);
	}

	public checkIfOnlyAnchorPosChanged(obj: any, editComment: Comment): boolean {
		if (obj.comment.action !== 'Modify')
			return false;

		var newComment = obj.comment;
		var editCommentData = editComment.sectionProperties.data;

		if (newComment.author !== editCommentData.author
		|| newComment.dateTime !== editCommentData.dateTime
		|| newComment.html !== editCommentData.html
		|| newComment.layoutStatus !== editCommentData.layoutStatus?.toString()
		|| newComment.parentId !== editCommentData.parentId
		|| newComment.resolved !== editCommentData.resolved
		|| newComment.textRange !== editCommentData.textRange)
			return false;

		// Writer sends the position in anchorPos, Impress and Draw send the marker
		// position in rectangle. Compare whichever the message carries.
		var newAnchorPos = newComment.anchorPos !== undefined ? newComment.anchorPos : newComment.rectangle;
		if (newAnchorPos === undefined)
			return false;

		if (newAnchorPos.replaceAll(" ", '') !== editCommentData.anchorPos.toString())
			return true;
		return false;
	}

	private actionPerformedByCurrentUser(obj: any): boolean {
		return obj.comment.author === this.map._viewInfo[this.map._docLayer._viewId].username;
	}

	// Counts a comment or a reply that this view sends to core for insertion.
	public expectAddedComment(): void {
		this.insertionsAwaitingComment++;
	}

	private notifyCommentInserted(data: InsertedComment): void {
		const parent = data.parent ? data.parent : '0';
		const type =
			parent !== '0'
				? 'reply'
				: data.threaded === 'true'
					? 'threaded'
					: 'annotation';
		this.map.fire('postMessage', {
			msgId: 'Inserted_Comment',
			args: {
				Id: data.id,
				Type: type,
				Parent: parent,
				Author: data.author,
				DateTime: data.dateTime,
				Text: data.text,
			},
		});
	}

	public onACKComment (obj: any): void {
		var id;

		if (!obj.redline && obj.comment.id !== undefined && obj.comment.id !== 'new')
			obj.comment.id = String(obj.comment.id);

		const anyEdit = Comment.isAnyEdit();
		if (anyEdit
			&& !this.checkIfOnlyAnchorPosChanged(obj, anyEdit)
			&& !anyEdit.sectionProperties.selfRemoved
			&& anyEdit.sectionProperties.data.id === obj.comment.id
			&& CommentSection.autoSavedComment !== anyEdit
			&& !this.actionPerformedByCurrentUser(obj)) {
			this.handleCommentConflict(obj, anyEdit);
			return;
		}
		var changetrack = obj.redline ? true : false;
		var dataroot = changetrack ? 'redline' : 'comment';
		if (changetrack) {
			obj.redline.id = 'change-' + obj.redline.index;
		}
		var action = changetrack ? obj.redline.action : obj.comment.action;

		if (action === 'Focus') {
			var comment = this.getComment(obj[dataroot].id);
			if (comment)
				this.focusCommentButton(comment);
			return;
		}

		if (!changetrack && obj.comment.parent === undefined) {
			if (obj.comment.parentId)
				obj.comment.parent = String(obj.comment.parentId);
			else
				obj.comment.parent = '0';
		}

		if (changetrack && obj.redline.author in this.map._viewInfoByUserName) {
			obj.redline.avatar = this.map._viewInfoByUserName[obj.redline.author].userextrainfo.avatar;
		}
		else if (!changetrack && obj.comment.author in this.map._viewInfoByUserName) {
			obj.comment.avatar = this.map._viewInfoByUserName[obj.comment.author].userextrainfo.avatar;
		}

		if ((<any>window).mode.isSmallScreenDevice()) {
			var annotation = this.sectionProperties.commentList[this.getRootIndexOf(obj[dataroot].id)];
			if (!annotation)
				annotation = this.sectionProperties.commentList[this.getRootIndexOf(obj[dataroot].parent)]; //this is required for reload after reply in writer
		}
		if (action === 'Add') {
			if (changetrack) {
				if (!this.adjustRedLine(obj.redline)) {
					// something wrong in this redline
					return;
				}
				this.add(obj.redline);
			} else {
				const currentComment = this.getComment(obj[dataroot].id);
				if (currentComment !== null) {
					if (obj[dataroot].layoutStatus !== undefined) {
						currentComment.sectionProperties.data.layoutStatus = parseInt(obj[dataroot].layoutStatus);
						currentComment.setLayoutClass();
					}
					return;
				}

				// Synchronize calcMasterList
				if (app.map._docLayer._docType === 'spreadsheet' && obj.comment.id !== 'new')
					this.sectionProperties.calcMasterList.push(structuredClone(obj.comment));

				this.adjustComment(obj.comment);
				annotation = this.add(obj.comment);
				if (app.map._docLayer._docType === 'spreadsheet')
					annotation.hide();

				if (this.actionPerformedByCurrentUser(obj)) {
					this.notifyCommentInserted(annotation.sectionProperties.data);
					// Core also reports a comment as added when the layout first
					// places it, for example on a later page some time after the
					// document has loaded. The view moves to a comment only when
					// this view sent it.
					if (this.insertionsAwaitingComment > 0) {
						this.insertionsAwaitingComment--;
						// An auto-saved comment is saved because the user left it,
						// so it is not brought back into view.
						if (app.map._docLayer._docType === 'text' && !annotation.isAutoSaved())
							this.addedCommentToShow = annotation;
						if (!annotation.isRootComment())
							app.layoutingService.appendLayoutingTask(() => {
								annotation.scrollDocumentToShowRight();
							});
					}
				}

				var autoSavedComment = CommentSection.autoSavedComment;
				if (autoSavedComment) {
					var isOurComment = annotation.isAutoSaved();
					if (isOurComment) {
						if (app.definitions.CommentSection.needFocus) {
							app.definitions.CommentSection.needFocus = annotation;
						}
						annotation.sectionProperties.container.style.visibility = 'visible';
						annotation.focusLost();
						if (app.map._docLayer._docType === 'spreadsheet')
							annotation.show();
						if (autoSavedComment.sectionProperties.data.id === 'new')
							this.removeItem(autoSavedComment.sectionProperties.data.id);
						annotation.edit();
						if(this.shouldCollapse())
							annotation.setCollapsed();
						CommentSection.autoSavedComment = null;
						CommentSection.commentWasAutoAdded = true;
					}
				}
			}
			if (this.changeAffectsShownComments(annotation))
				this.update();
			if (this.sectionProperties.selectedComment && !this.sectionProperties.selectedComment.isEdit()) {
				this.map.focus();
			}
		} else if (action === 'Remove') {
			id = obj[dataroot].id;
			var removed = this.getComment(id);
			if (removed) {
				this.rememberCardBesideRemoved(removed);
				this.adjustParentRemove(removed);
				if (this.sectionProperties.expandedComment === removed)
					this.sectionProperties.expandedComment = this.sectionProperties.selectedComment;
				if (this.sectionProperties.selectedComment === removed) {
					this.unselect();
					this.removeItem(id);
				}
				else {
					this.removeItem(id);
					if (this.changeAffectsShownComments(removed))
						this.update();
				}
			}
		} else if (action === 'RedlinedDeletion') {
			id = obj[dataroot].id;
			var _redlined = this.getComment(id);
			if (_redlined && _redlined.sectionProperties.data.layoutStatus === CommentLayoutStatus.INSERTED) {
				// Do normal removal if comment was added while recording was on
				// No need to keep the deleted comment
				obj[dataroot].action = 'Remove';
				this.onACKComment(obj);
				return;
			}
			if (_redlined) {
				_redlined.sectionProperties.data.layoutStatus = CommentLayoutStatus.DELETED;
				_redlined.setLayoutClass();
			}
		} else if (action === 'Modify') {
			id = obj[dataroot].id;
			var modified = this.getComment(id);
			if (modified) {
				var modifiedObj;
				if (changetrack) {
					if (!this.adjustRedLine(obj.redline)) {
						// something wrong in this redline
						return;
					}
					modifiedObj = obj.redline;
				} else {
					this.adjustComment(obj.comment);
					modifiedObj = obj.comment;
				}
				const oldParent = modified.getParentCommentId();
				modified.setData(modifiedObj);
				modified.update();
				if (modifiedObj.layoutStatus !== undefined && modifiedObj.layoutStatus !== null)
					modified.setLayoutClass();
				if (oldParent !== null && modified.isRootComment()) {
					const parentIdx = this.getIndexOf(oldParent);
					const parentComment = this.sectionProperties.commentList[parentIdx];
					if (parentComment) {
						const index = parentComment.getIndexOfChild(modified);
						if (index >= 0)
							parentComment.removeChildByIndex(index);
					}
				}
				if (this.changeAffectsShownComments(modified))
					this.update();

				if (CommentSection.autoSavedComment) {
					modified.focusLost();
					if (app.map._docLayer._docType === 'spreadsheet')
						modified.show();
					modified.edit();
					if(this.shouldCollapse())
						modified.setCollapsed();
				}
			}
		} else if (action === 'Resolve') {
			id = obj[dataroot].id;
			var resolved = this.getComment(id);
			if (resolved) {
				var resolvedObj;
				if (changetrack) {
					if (!this.adjustRedLine(obj.redline)) {
						// something wrong in this redline
						return;
					}
					resolvedObj = obj.redline;
				} else {
					this.adjustComment(obj.comment);
					resolvedObj = obj.comment;
				}
				resolved.setData(resolvedObj);
				resolved.update();
				this.showHideComment(resolved);
				this.update();
			}
		}
		else if (action === 'SearchHighlight') {
			id = obj[dataroot].id;
			const comment = this.getComment(id);
			if (comment) {
				this.clearCommentSearchHit();
				this.commentWithSearchHit = comment;
				const selection = obj[dataroot].searchSelection.split(",");
				comment.selectText(parseInt(selection[0]), parseInt(selection[1]), parseInt(selection[2]), parseInt(selection[3]),
					obj[dataroot].searchText, obj[dataroot].searchOccurrence);
				this.showHideComment(comment);
			}
		}
		if ((<any>window).mode.isSmallScreenDevice()) {
			var shouldOpenWizard = false;
			// Change-tracking messages carry a redline instead of a comment.
			var wePerformedAction = !changetrack && obj.comment.author === this.map.getViewName(app.map._docLayer._viewId);

			if ((<any>window).commentWizard || (action === 'Add' && wePerformedAction))
				shouldOpenWizard = true;

			if (shouldOpenWizard) {
				app.map._docLayer._openCommentWizard(annotation);
			}
		}

		if (app.map._docLayer._docType === 'text') {
			this.updateThreadInfoIndicator();
		}

		if (CommentSection.pendingImport) {
			app.socket.sendMessage('commandvalues command=.uno:ViewAnnotations');
			CommentSection.pendingImport = false;
		}
	}

	public selectById (commentId: any): void {
		const idx = this.getRootIndexOf(commentId);
		const annotation = this.sectionProperties.commentList[idx];
		this.select(annotation);
	}

	public stringToRectangles (str: string): number[][] {
		const strString = typeof str !== 'string' ? String(str) : str;
		const matches = strString.match(/\d+/g);
		const rectangles: number[][] = [];
		if (matches !== null) {
			for (var i: number = 0; i < matches.length; i += 4) {
				rectangles.push([parseInt(matches[i]), parseInt(matches[i + 1]), parseInt(matches[i + 2]), parseInt(matches[i + 3])]);
			}
		}
		return rectangles;
	}

	public onPartChange (): void {
		for (var i: number = 0; i < this.sectionProperties.commentList.length; i++) {
			this.showHideComment(this.sectionProperties.commentList[i]);
		}
		// Honor the doNotHideCommentTimer guard: when Action_GoToComment has
		// just navigated to a comment on another part, a status-msg-triggered
		// 'updateparts' can fire right after the select() and would otherwise
		// cancel the freshly-selected comment.
		if (this.sectionProperties.selectedComment && !this.sectionProperties.doNotHideCommentTimer)
			this.sectionProperties.selectedComment.onCancelClick(null);

		this.checkSize();
	}

	// In file based view, we need to move comments to their part's position.
	// Because all parts are drawn on the screen. Core side doesn't have this feature.
	// Core side sends the information in part coordinates.
	// When a coordinate like [0, 0] is inside 2nd part for example, that coordinate should correspond to a value like (just guessing) [0, 45646].
	// See that y value is different. Because there is 1st part above the 2nd one in the view.
	// We will add their part's position to comment's variables.
	// When we are saving their position, we will remove the additions before sending the information.
	private adjustCommentFileBasedView (comment: any): void {
		var index = app.impress.getIndexFromPart(comment.part);
		const layout = app.activeDocument.activeLayout;
		const fbLayout =
			layout && layout.type === 'ViewLayoutFileBased'
				? (layout as ViewLayoutFileBased)
				: null;
		const partRect = fbLayout?.getDocumentPartRect(index);
		var yAddition;
		if (partRect) {
			yAddition = partRect.y1;
		} else {
			var partHeightTwips = app.map._docLayer._partHeightTwips + app.map._docLayer._spaceBetweenParts;
			yAddition = index * partHeightTwips;
		}
		comment.yAddition = yAddition; // We'll use this while we save the new position of the comment.

		comment.trackchange = false;

		comment.rectangles = this.stringToRectangles(comment.textRange || comment.anchorPos || comment.rectangle); // Simple array of point arrays [x1, y1, x2, y2].
		comment.rectangles[0][1] += yAddition; // There is only one rectangle for our case.

		comment.rectanglesOriginal = this.stringToRectangles(comment.textRange || comment.anchorPos || comment.rectangle); // This unmodified version will be kept for re-calculations.
		comment.rectanglesOriginal[0][1] += yAddition;

		comment.anchorPos = this.stringToRectangles(comment.anchorPos || comment.rectangle)[0];
		comment.anchorPos[1] += yAddition;

		if (comment.rectangle) {
			comment.rectangle = this.stringToRectangles(comment.rectangle)[0]; // This is the position of the marker.
			comment.rectangle[1] += yAddition;
		}

		comment.anchorSPoint = new cool.SimplePoint(comment.anchorPos[0], comment.anchorPos[1]);

		comment.part = comment.part ? comment.part: null;

		if (comment.parentId)
			comment.parent = String(comment.parentId);

		var viewId = this.map.getViewId(comment.author);
		var color = viewId >= 0 ? app.LOUtil.rgbToHex(this.map.getViewColor(viewId)) : '#43ACE8';
		comment.color = color;
	}

	// Normally, a comment's position information is the same with the desktop version.
	// So we can use it directly.
	private adjustCommentNormal (comment: any): void {
		comment.trackchange = false;

		if (comment.cellRange) {
			// turn cell range string into cell bounds
			comment.cellRange = app.map._docLayer._parseCellRange(comment.cellRange);
		}

		const cellPos = comment.cellRange ? app.map._docLayer._cellRangeToTwipRect(comment.cellRange).toRectangle() : null;
		const rectangles = this.stringToRectangles(comment.textRange || comment.anchorPos || comment.rectangle); // Simple array of point arrays [x1, y1, x2, y2].
		if (rectangles.length === 0 && cellPos?.length) {
			rectangles.push(cellPos);
		}
		console.assert(rectangles.length, 'Found no rectangles in comment!');
		comment.rectangles = rectangles;
		comment.rectanglesOriginal = structuredClone(rectangles);
		comment.anchorPos = rectangles[0];
		comment.anchorSPoint = new cool.SimplePoint(comment.anchorPos[0], comment.anchorPos[1]);

		if (app.map._docLayer._docType === 'spreadsheet' && app.map._docLayer.sheetGeometry)
			app.map._docLayer.sheetGeometry.convertToTileTwips(comment.anchorSPoint);

		comment.part = comment.part ? comment.part: null;
		comment.tab = (comment.tab || comment.tab === 0) ? comment.tab: null;
		comment.layoutStatus = comment.layoutStatus !== undefined ? parseInt(comment.layoutStatus): null;

		if (comment.parentId)
			comment.parent = String(comment.parentId);

		if (comment.rectangle) {
			comment.rectangle = this.stringToRectangles(comment.rectangle)[0]; // This is the position of the marker (Impress & Draw).
		}

		var viewId = this.map.getViewId(comment.author);
		var color = viewId >= 0 ? app.LOUtil.rgbToHex(this.map.getViewColor(viewId)) : '#43ACE8';
		comment.color = color;
	}

	private adjustComment (comment: any): void {
		if (!app.file.fileBasedView)
			this.adjustCommentNormal(comment);
		else
			this.adjustCommentFileBasedView(comment);
	}

	// Returns the last comment id of comment thread containing the given id
	private getLastChildIndexOf (id: any): number {
		var index = this.getIndexOf(id);
		index = this.getRootIndexOf(this.sectionProperties.commentList[index].sectionProperties.data.id);

		while
		(
			this.sectionProperties.commentList[index + 1] &&
			index + 1 < this.sectionProperties.commentList.length &&
			this.sectionProperties.commentList[index + 1].sectionProperties.data.parent !== '0'
		) {
			index++;
		}

		return index;
	}

	// If the file type is presentation or drawing then we shall check the selected part in order to hide comments from other parts.
	// But if file is in fileBasedView, then we will not hide any comments from not-selected/viewed parts.
	private mustCheckSelectedPart (): boolean {
		return (app.map._docLayer._docType === 'presentation' || app.map._docLayer._docType === 'drawing') && !app.file.fileBasedView;
	}

	// Whether a change to the given comment can alter what is on screen. In
	// Writer and Calc every comment takes part in the visible layout, as does
	// every comment in the file-based view, where all slides are on display at
	// once. In Impress and Draw only the comments of the slide on display do.
	private changeAffectsShownComments(comment: Comment): boolean {
		if (!comment || !this.mustCheckSelectedPart()) return true;
		return comment.isInsideActivePart();
	}

	private layoutUp (subList: Array<Comment>, actualPosition: Array<number>, lastY: number, relayout: boolean = true): number {
		var height: number;
		for (var i = 0; i < subList.length; i++) {
			if (this.sectionProperties.show != false && !subList[i].isEdit())
				subList[i].show();
			height = subList[i].getCommentHeight(relayout);
			lastY = subList[i].sectionProperties.data.anchorSPoint.vY + height < lastY ? subList[i].sectionProperties.data.anchorSPoint.vY: lastY - (height * app.dpiScale);

			subList[i].setContainerPos(
				false,
				this.sectionProperties.canvasContainerBounds,
				actualPosition[0] / app.dpiScale,
				lastY / app.dpiScale
			);
		}
		return lastY;
	}

	private loopUp (startIndex: number, x: number, startY: number, relayout: boolean = true): number {
		var tmpIdx = 0;
		var checkSelectedPart: boolean = this.mustCheckSelectedPart();
		startY -= this.sectionProperties.marginY;
		// Pass over all comments present
		for (var i = startIndex; i > -1;) {
			var subList = [];
			tmpIdx = i;
			do {
				// Add this item to the list of comments.
				if (this.sectionProperties.commentList[tmpIdx].sectionProperties.data.resolved !== 'true' || this.sectionProperties.showResolved) {
					if (!checkSelectedPart || app.map._docLayer._selectedPart === this.sectionProperties.commentList[tmpIdx].sectionProperties.partIndex)
						subList.push(this.sectionProperties.commentList[tmpIdx]);
				}
				tmpIdx = tmpIdx - 1;
				// Continue this loop, until we reach the last item, or an item which is not a direct descendant of the previous item.
			} while (tmpIdx > -1 && this.sectionProperties.commentList[tmpIdx].sectionProperties.data.parent === this.sectionProperties.commentList[tmpIdx + 1].sectionProperties.data.id);

			if (subList.length > 0) {
				if (!subList[0].sectionProperties.data.anchorSPoint)
					subList[0].sectionProperties.data.anchorSPoint = new cool.SimplePoint(subList[0].sectionProperties.data.anchorPos[0], subList[0].sectionProperties.data.anchorPos[1]);

				startY = this.layoutUp(subList, [x, subList[0].sectionProperties.data.anchorSPoint.vY], startY, relayout);
				i = i - subList.length;
				// Only a thread that was laid out gets the inter-thread gap, so
				// the stack's positions depend only on the threads it shows.
				startY -= this.sectionProperties.marginY;
			} else {
				i = tmpIdx;
			}
		}
		return startY;
	}

	// With followAnchor false, the thread is placed at lastY even when that is
	// above its anchor.
	private layoutDown (subList: any, actualPosition: Array<number>, lastY: number, relayout: boolean = true, followAnchor: boolean = true): number {
		const selectedComment = subList[0] === this.sectionProperties.selectedComment;
		const documentCanvasWidth = this.getDocumentCanvasWidth();
		const isRTL = document.documentElement.dir === 'rtl';

		for (var i = 0; i < subList.length; i++) {
			if (followAnchor)
				lastY = subList[i].sectionProperties.data.anchorSPoint.vY > lastY ? subList[i].sectionProperties.data.anchorSPoint.vY: lastY;
			var renderedCommentTop: number;
			if (selectedComment) {
				const commentWidth = (this.sectionProperties.showSelectedBigger ? this.sectionProperties.commentWidthBigger: this.sectionProperties.commentWidth) / app.dpiScale;
								let posX = (this.sectionProperties.showSelectedBigger ?
								Math.round((documentCanvasWidth - commentWidth)/2) :
								this.getSelectedCommentLeft(actualPosition[0]));
				// if on selection full comment is not visible bring it fully inside view, helps in narrow windows and tablets
				if (isRTL && posX < 0)
					posX = 0;
				else if (posX + commentWidth > documentCanvasWidth && !this.keepsSelectedCommentBesideThePage())
				{
					posX = documentCanvasWidth - commentWidth;
				}

				renderedCommentTop = subList[i].setContainerPos(false, this.sectionProperties.canvasContainerBounds, posX, lastY / app.dpiScale);
			}
			else {
				renderedCommentTop = subList[i].setContainerPos(false, this.sectionProperties.canvasContainerBounds, actualPosition[0] / app.dpiScale, lastY / app.dpiScale);
			}

			// Follow where the comment actually landed (it may have been clamped), so
			// replies stack under the parent's real position instead of drifting away.
			lastY = renderedCommentTop * app.dpiScale;
			lastY += (subList[i].getCommentHeight(relayout) * app.dpiScale);
			lastY += Math.round(this.sectionProperties.marginY / 10); // small gap between a comment and its reply
			if (this.sectionProperties.show != false && !subList[i].isEdit())
				subList[i].show();
		}
		return lastY;
	}

	private loopDown (startIndex: number, x: number, startY: number, relayout: boolean = true): number {
		var tmpIdx = 0;
		var checkSelectedPart: boolean = this.mustCheckSelectedPart();
		// Pass over all comments present
		for (var i = startIndex; i < this.sectionProperties.commentList.length;) {
			var subList = [];
			tmpIdx = i;
			do {
				// Add this item to the list of comments.
				if (this.sectionProperties.commentList[tmpIdx].sectionProperties.data.resolved !== 'true' || this.sectionProperties.showResolved) {
					if (!checkSelectedPart || app.map._docLayer._selectedPart === this.sectionProperties.commentList[tmpIdx].sectionProperties.partIndex)
						subList.push(this.sectionProperties.commentList[tmpIdx]);
				}
				tmpIdx = tmpIdx + 1;
				// Continue this loop, until we reach the last item, or an item which is not a direct descendant of the previous item.
			} while (tmpIdx < this.sectionProperties.commentList.length && this.sectionProperties.commentList[tmpIdx].sectionProperties.data.parent !== '0');

			if (subList.length > 0) {
				if (!subList[0].sectionProperties.data.anchorSPoint)
					subList[0].sectionProperties.data.anchorSPoint = new cool.SimplePoint(subList[0].sectionProperties.data.anchorPos[0], subList[0].sectionProperties.data.anchorPos[1]);

				startY = this.layoutDown(subList, [x, subList[0].sectionProperties.data.anchorSPoint.vY], startY, relayout);
				i = i + subList.length;
				// Only a thread that was laid out gets the inter-thread gap, so
				// the stack's positions depend only on the threads it shows.
				startY += this.sectionProperties.marginY;
			} else {
				i = tmpIdx;
			}
		}
		return startY;
	}

	// True for Writer in the single-column view, once the page rectangles are
	// known.
	public usePerPageLayout (): boolean {
		return app.map._docLayer._docType === 'text'
			&& !CommentSection.isMultiColumnLayout()
			&& app.file.writer.pageRectangleList.length > 0;
	}

	// The Writer threads that the column shows. Each thread is a root followed
	// by its replies. Resolved comments are left out unless they are shown.
	private collectShownThreads (): Array<Array<Comment>> {
		const list = this.sectionProperties.commentList;
		const threads: Array<Array<Comment>> = [];
		for (let i = 0; i < list.length;) {
			const thread: Array<Comment> = [];
			let j = i;
			do {
				const data = list[j].sectionProperties.data;
				if (data.resolved !== 'true' || this.sectionProperties.showResolved)
					thread.push(list[j]);
				j++;
			} while (j < list.length && list[j].sectionProperties.data.parent !== '0');

			if (thread.length > 0) {
				const data = thread[0].sectionProperties.data;
				if (!data.anchorSPoint)
					data.anchorSPoint = new cool.SimplePoint(data.anchorPos[0], data.anchorPos[1]);
				threads.push(thread);
			}
			i = j;
		}
		return threads;
	}

	// The page a twips Y is on. A Y in the gap between two pages goes with the
	// page above.
	private pageIndexOfY (y: number): number {
		const pages = app.file.writer.pageRectangleList;
		let first = 0;
		let last = pages.length - 1;
		while (first < last) {
			const middle = (first + last + 1) >> 1;
			if (pages[middle][1] <= y)
				first = middle;
			else
				last = middle - 1;
		}
		return first;
	}

	// Lays each page's threads out beside that page, between its top and bottom
	// edges. Returns the bottom of the lowest thread shown, in core pixels.
	private layoutByPage (x: number, relayout: boolean): number {
		const pages = app.file.writer.pageRectangleList;
		const selected = this.sectionProperties.selectedComment;
		const threadsOfPage = new Map<number, Array<Array<Comment>>>();
		let lastY = 0;
		this.pageScrollersInUse.clear();

		for (const thread of this.collectShownThreads()) {
			// Full view centres the thread over the document, out of the column.
			if (this.sectionProperties.showSelectedBigger && thread[0] === selected) {
				// A thread in full view is taken out of its page's box.
				const documentContainer = document.getElementById('document-container');
				for (const comment of thread) {
					if (comment.sectionProperties.container.parentElement !== documentContainer)
						this.moveCard(comment.sectionProperties.container, documentContainer);
				}
				this.layoutDown(thread, [x, thread[0].sectionProperties.data.anchorSPoint.vY], 0, relayout);
				continue;
			}
			const page = this.pageIndexOfY(thread[0].sectionProperties.data.anchorPos[1]);
			if (!threadsOfPage.has(page))
				threadsOfPage.set(page, []);
			threadsOfPage.get(page).push(thread);
		}

		for (const [page, threads] of threadsOfPage) {
			const rect = pages[page];
			const top = new cool.SimplePoint(rect[0], rect[1]).vY;
			const bottom = new cool.SimplePoint(rect[0], rect[1] + rect[3]).vY;
			lastY = Math.max(lastY, this.layoutPage(page, threads, x, top, bottom, relayout));
		}

		// Pages that fit now, or have no comments left, lose their boxes.
		for (const page of Array.from(this.pageScrollers.keys())) {
			if (!this.pageScrollersInUse.has(page))
				this.releasePageScroller(page);
		}
		return lastY;
	}

	// When a reply or an edit starts on a card outside the page boxes that is
	// out of view, scrolls the document once so that the bottom of the card,
	// where its text box is, shows.
	private scrollToEditedComment (): void {
		const edited = Comment.isAnyEdit();
		if (edited === this.editShownInView)
			return;
		// A card that is being edited but does not have the focus, such as an
		// auto-saved one, waits until the user goes back to it.
		if (edited && !edited.sectionProperties.container.contains(document.activeElement))
			return;
		this.editShownInView = edited;
		if (edited)
			this.scrollDocumentToCard(edited, false);
	}

	// Scrolls the document so all of a card outside the page boxes shows.
	// Where the card is taller than the view, its top shows when topFirst is
	// true, and its bottom otherwise.
	private scrollDocumentToCard (comment: Comment, topFirst: boolean): void {
		const container = comment.sectionProperties.container;
		if (!container.parentElement || container.parentElement.id !== 'document-container'
			|| container.style.visibility === 'hidden')
			return;

		const margin = this.sectionProperties.marginY / app.dpiScale;
		const viewHeight = this.sectionProperties.canvasContainerBounds.height;
		const top = comment.renderedPosY;
		const bottom = top + comment.getCommentHeight(false);
		let by = 0;
		if (bottom > viewHeight - margin)
			by = bottom - (viewHeight - margin);
		if (top - by < margin && (topFirst || by === 0))
			by = top - margin;
		if (by === 0)
			return;

		// The position to scroll to is taken from the view the card was placed
		// in. The document can scroll again before the task runs, for example
		// to a comment that the cursor selects, and that scroll must not add
		// to this one.
		const scrollY = Math.max(0, Math.round(app.activeDocument.activeLayout.viewedRectangle.pY1 + by * app.dpiScale));
		app.layoutingService.appendLayoutingTask(() => {
			const layout = app.activeDocument.activeLayout;
			layout.scrollTo(layout.viewedRectangle.pX1, scrollY);
		});
	}

	// Places the threads of a page beside it. Ones that do not all fit between
	// the page's top and bottom edges go into a box as tall as the page, which
	// scrolls them. Returns the bottom of what is shown.
	private layoutPage (page: number, threads: Array<Array<Comment>>, x: number, top: number, bottom: number, relayout: boolean): number {
		const gap = this.sectionProperties.marginY;
		const replyGap = Math.round(this.sectionProperties.marginY / 10);
		const count = threads.length;
		const anchors = threads.map((thread) => thread[0].sectionProperties.data.anchorSPoint.vY);
		const heights = threads.map((thread) => {
			let height = -replyGap;
			for (const comment of thread)
				height += comment.getCommentHeight(relayout) * app.dpiScale + replyGap;
			return height;
		});
		const selected = threads.findIndex((thread) => thread[0] === this.sectionProperties.selectedComment);

		// The selected thread is placed at its anchor. The threads above it are
		// stacked upwards from it, and the ones below it downwards.
		const ys = anchors.slice();
		for (let i = selected - 1; i >= 0; i--)
			ys[i] = Math.min(anchors[i], ys[i + 1] - gap - heights[i]);
		// Each thread starts below the page top and below the thread before it.
		let next = top;
		for (let i = 0; i < count; i++) {
			ys[i] = Math.max(ys[i], next);
			next = ys[i] + heights[i] + gap;
		}
		// Threads that end past the page bottom move up into the free space
		// above them.
		if (next - gap > bottom) {
			let limit = bottom;
			for (let i = count - 1; i >= 0; i--) {
				ys[i] = Math.min(ys[i], limit - heights[i]);
				limit = ys[i] - gap;
			}
		}

		if (ys[0] >= top) {
			this.releasePageScroller(page);
			let lastY = 0;
			for (let i = 0; i < count; i++)
				lastY = this.layoutDown(threads[i], [x, anchors[i]], ys[i], false, false);
			return lastY;
		}

		// When the threads do not fit, they are stacked from the page top in a
		// box that scrolls.
		next = top;
		for (let i = 0; i < count; i++) {
			ys[i] = next;
			this.layoutDown(threads[i], [x, anchors[i]], ys[i], false, false);
			next = ys[i] + heights[i] + gap;
		}
		this.putPageInScroller(page, threads, ys, anchors, top, bottom - top, relayout);
		return bottom;
	}

	// Places the threads of a page in the page's scrolling box, stacked from
	// the top of the box. ys, top and height are in core pixels.
	private putPageInScroller (page: number, threads: Array<Array<Comment>>, ys: Array<number>, anchors: Array<number>, top: number, height: number, relayout: boolean): void {
		let scroller = this.pageScrollers.get(page);
		if (!scroller) {
			scroller = window.L.DomUtil.create('div', 'cool-annotation-page-scroller', document.getElementById('document-container'));
			scroller.addEventListener('scroll', () => {
				// A box at the end of its cards and above the remembered
				// position was moved there by the browser, because the cards
				// were shorter for a moment. Scrolling up by the user never
				// ends at the end of the cards, so the remembered position
				// stays.
				const wanted = this.pageScrollTops.get(scroller);
				if (wanted !== undefined && scroller.scrollTop < wanted
					&& scroller.scrollTop >= scroller.scrollHeight - scroller.clientHeight - 1)
					return;
				this.pageScrollTops.set(scroller, scroller.scrollTop);
			});
			// A button's tooltip goes above the button, or beside it where the
			// top of the box or of the view would cut it off. The listener runs
			// in the capture phase because the cards stop mouseover from
			// bubbling.
			scroller.addEventListener('mouseover', (e: MouseEvent) => {
				const button = (e.target as HTMLElement).closest('[data-title]');
				if (!button)
					return;
				// The tooltip and its gap above the button, in CSS pixels.
				const tooltipHeight = 40;
				const visibleTop = Math.max(scroller.getBoundingClientRect().top, this.sectionProperties.canvasContainerBounds.top);
				button.classList.toggle('cool-annotation-tooltip-beside', button.getBoundingClientRect().top - visibleTop < tooltipHeight);
			}, true);
			// Pressing a card of a thread that is not selected selects the
			// thread, and the card then stays where the user pressed it. The
			// listener runs in the capture phase because the cards stop the
			// event from bubbling.
			scroller.addEventListener('pointerdown', (e: PointerEvent) => {
				const card = (e.target as HTMLElement).closest('.cool-annotation') as HTMLElement;
				const comment = card && this.sectionProperties.commentList.find((item) => item.sectionProperties.container === card);
				if (!comment)
					return;
				const selected = this.sectionProperties.selectedComment;
				if (selected && this.getRootIndexOf(comment.sectionProperties.data.id) === this.getRootIndexOf(selected.sectionProperties.data.id))
					return;
				this.cardPressedToSelect = { card, top: card.getBoundingClientRect().top };
			}, true);
			this.pageScrollers.set(page, scroller);
		}
		this.pageScrollersInUse.add(page);

		const comments = threads.flat();
		const left = Math.min(...comments.map((comment) => comment.getContainerPosX()));
		const boxTop = top / app.dpiScale;
		const replyGap = Math.round(this.sectionProperties.marginY / 10) / app.dpiScale;
		// When the box cannot scroll far enough to put a selected thread level
		// with its text, as with the first thread, the box gets that much space
		// above the cards while the thread is selected.
		const selectedIndex = threads.findIndex((thread) => thread[0] === this.sectionProperties.selectedComment);
		const space = selectedIndex === -1 ? 0 : Math.max(0, (anchors[selectedIndex] - ys[selectedIndex]) / app.dpiScale);
		let selectedTop = -1;
		let selectedAnchor = 0;
		let edited: Comment = null;
		let added: Comment = null;
		// The left and top of each card in the box, in CSS pixels.
		const places: Array<Array<number>> = [];
		let cardsMoved = false;
		for (let i = 0; i < threads.length; i++) {
			// The cards of each thread are stacked from the thread top, with the
			// reply gap between them.
			let cardTop = (ys[i] - top) / app.dpiScale + space;
			if (threads[i][0] === this.sectionProperties.selectedComment) {
				selectedTop = cardTop;
				selectedAnchor = (anchors[i] - top) / app.dpiScale;
			}
			for (const comment of threads[i]) {
				if (comment.sectionProperties.container.parentElement !== scroller)
					cardsMoved = true;
				places.push([Math.round(comment.getContainerPosX() - left), Math.round(cardTop)]);
				// The card's top in the view.
				comment.renderedPosY = boxTop + cardTop;
				cardTop += comment.getCommentHeight(false) + replyGap;
				if (comment.isEdit())
					edited = comment;
				if (comment === this.addedCommentToShow)
					added = comment;
			}
		}

		const bounds = this.sectionProperties.canvasContainerBounds;
		// A strip between the cards and the scrollbar, where the mouse wheel
		// scrolls the box. The box ends where the comment column ends, so the
		// strip comes from moving the cards left.
		const scrollbarGap = 8;
		scroller.style.left = Math.round(bounds.left + left - scrollbarGap) + 'px';
		scroller.style.top = Math.round(bounds.top + boxTop) + 'px';
		scroller.style.height = Math.round(height / app.dpiScale) + 'px';

		// Scrolling the document moves the box but not the cards in it, so the
		// cards are placed and measured again only when their places change.
		const cardsKey = places.map((place) => place.join(',')).join(';');
		const cardsChanged = relayout || cardsMoved || this.pageScrollerCards.get(scroller) !== cardsKey;
		if (cardsChanged) {
			this.pageScrollerCards.set(scroller, cardsKey);
			comments.forEach((comment, i) => {
				const card = comment.sectionProperties.container;
				if (card.parentElement !== scroller)
					this.moveCard(card, scroller);
				card.style.left = places[i][0] + 'px';
				card.style.top = places[i][1] + 'px';
			});
			// Cards that the page does not show any more, such as a thread that
			// was resolved while resolved comments are hidden, leave the box.
			this.moveCardsOutOfBox(scroller, new Set(comments.map((comment) => comment.sectionProperties.container)));

			// The widths are read after all the cards are placed, so the browser
			// lays the box out once and not once for each card.
			let right = 0;
			comments.forEach((comment, i) => {
				right = Math.max(right, places[i][0] + comment.sectionProperties.container.offsetWidth);
			});
			// The box is as wide as the cards, the strip and the scrollbar
			// together.
			scroller.style.width = Math.round(right + scrollbarGap) + 'px';
			const scrollbarWidth = scroller.offsetWidth - scroller.clientWidth;
			if (scrollbarWidth > 0)
				scroller.style.width = Math.round(right + scrollbarGap + scrollbarWidth) + 'px';
			scroller.scrollLeft = 0;
		}

		// The user is typing in the card being edited.
		const editedFocused = edited && edited.sectionProperties.container.contains(document.activeElement);
		const selectionToShow = selectedTop !== -1 && this.sectionProperties.selectedComment !== this.selectionShownInBox;
		const beside = this.cardBesideRemoved && this.cardBesideRemoved.card.parentElement === scroller ? this.cardBesideRemoved : null;
		const pressed = this.cardPressedToSelect && selectedIndex !== -1
			&& threads[selectedIndex].some((comment) => comment.sectionProperties.container === this.cardPressedToSelect.card)
			? this.cardPressedToSelect : null;
		if (!cardsChanged && !added && !beside && !(edited ? editedFocused : selectionToShow))
			return;

		const wanted = this.pageScrollTops.get(scroller);
		if (wanted !== undefined)
			scroller.scrollTop = wanted;
		// The card next to a removed one stays where it was on screen.
		if (beside)
			scroller.scrollTop += beside.card.getBoundingClientRect().top - beside.top;
		const scrolledTo = scroller.scrollTop;

		// The part of the box on screen. At a high zoom the page, and so the
		// box, can start above the view or end below it.
		const visibleTop = scroller.scrollTop + Math.max(0, -boxTop);
		const visibleBottom = scroller.scrollTop + Math.min(scroller.clientHeight, bounds.height - boxTop);
		// A comment just added is scrolled into view once. While the user types
		// in a card in a box that is on screen, the bottom of the card, where
		// its reply or edit box is, stays in view. A thread just selected is
		// scrolled into view once, so the user can still scroll the box away
		// from it.
		if (added) {
			const addedTop = added.renderedPosY - boxTop;
			const addedBottom = addedTop + added.getCommentHeight(false);
			if (addedBottom > visibleBottom)
				scroller.scrollTop += Math.min(addedBottom - visibleBottom, addedTop - visibleTop);
			else if (addedTop < visibleTop)
				scroller.scrollTop -= visibleTop - addedTop;
		} else if (edited) {
			const editedBottom = edited.renderedPosY - boxTop + edited.getCommentHeight(false);
			if (editedFocused && visibleBottom > visibleTop && editedBottom > visibleBottom)
				scroller.scrollTop += editedBottom - visibleBottom;
		} else if (selectionToShow && pressed) {
			// A thread selected by pressing one of its cards keeps that card
			// where it was on screen.
			scroller.scrollTop += pressed.card.getBoundingClientRect().top - pressed.top;
		} else if (selectionToShow) {
			// The root card goes level with the text it comments on, as far as
			// the box can scroll.
			const scrollTop = scroller.scrollTop;
			scroller.scrollTop = selectedTop - selectedAnchor;
			const by = scroller.scrollTop - scrollTop;
			// When the text is out of view, the top of the root can be out of
			// view too. Then the box scrolls just enough to show the top of the
			// root with its author line, which fits in 60 CSS pixels.
			const authorLineHeight = 60;
			const headHeight = Math.min(authorLineHeight, this.sectionProperties.selectedComment.getCommentHeight(false));
			if (selectedTop < visibleTop + by)
				scroller.scrollTop -= visibleTop + by - selectedTop;
			else if (selectedTop + headHeight > visibleBottom + by)
				scroller.scrollTop += selectedTop + headHeight - visibleBottom - by;
		}
		if (scroller.scrollTop !== scrolledTo)
			this.pageScrollTops.set(scroller, scroller.scrollTop);
	}

	// Remembers the card above one that is being removed from a box, or the
	// card below it when it is the first, with that card's top on screen. The
	// cards left in the box change height and place after a removal.
	private rememberCardBesideRemoved (removed: Comment): void {
		if (this.cardBesideRemoved && this.cardBesideRemoved.removed === removed)
			return;
		const card = removed.sectionProperties.container;
		const scroller = card.parentElement;
		if (!scroller || !scroller.classList.contains('cool-annotation-page-scroller'))
			return;
		const cards = (Array.from(scroller.children) as HTMLElement[])
			.filter((child) => child.classList.contains('cool-annotation') && child.style.visibility !== 'hidden')
			.sort((a, b) => a.offsetTop - b.offsetTop);
		const index = cards.indexOf(card);
		const neighbour = index > 0 ? cards[index - 1] : cards[index + 1];
		if (neighbour)
			this.cardBesideRemoved = { card: neighbour, top: neighbour.getBoundingClientRect().top, removed };
	}

	// Moves a card into or out of a page's box. Taking a card out of the DOM
	// drops the focus, and a card that loses the focus with an empty reply or
	// edit box closes that box. So movingCards is true during the move, and
	// the card gets the focus and the caret back afterwards. The caret is kept
	// as a node and an offset, which stay valid while the card moves.
	private moveCard (card: HTMLElement, parent: HTMLElement): void {
		const focused = document.activeElement as HTMLElement;
		const hadFocus = focused && card.contains(focused);
		const selection = window.getSelection();
		const caret = hadFocus && selection.rangeCount ? { node: selection.anchorNode, offset: selection.anchorOffset } : null;

		this.movingCards = true;
		try {
			parent.appendChild(card);
			if (hadFocus) {
				focused.focus({ preventScroll: true });
				if (caret && focused.contains(caret.node))
					selection.collapse(caret.node, caret.offset);
			}
		} finally {
			this.movingCards = false;
		}
	}

	// Moves the cards in a box, except the ones in keep, back to their places
	// in the view.
	private moveCardsOutOfBox (scroller: HTMLElement, keep: Set<HTMLElement>): void {
		const documentContainer = document.getElementById('document-container');
		for (const comment of this.sectionProperties.commentList) {
			const card = comment.sectionProperties.container;
			if (card.parentElement === scroller && !keep.has(card)) {
				this.moveCard(card, documentContainer);
				comment.setContainerPos(true);
			}
		}
	}

	private releasePageScroller (page: number): void {
		const scroller = this.pageScrollers.get(page);
		if (!scroller)
			return;
		this.moveCardsOutOfBox(scroller, new Set());
		scroller.remove();
		this.pageScrollers.delete(page);
	}

	private releasePageScrollers (): void {
		for (const page of Array.from(this.pageScrollers.keys()))
			this.releasePageScroller(page);
	}

	public hideArrow (): void {
		if (this.sectionProperties.arrow) {
			document.getElementById('document-container').removeChild(this.sectionProperties.arrow);
			this.sectionProperties.arrow = null;
			app.sectionContainer.requestReDraw();
		}
	}

	// Ends the line from the text at the left edge of the selected card when
	// the card starts left of the comment column, as it can when it is held
	// inside the view or placed in its page's box.
	private endArrowAtSelectedComment (): void {
		const selected = this.sectionProperties.selectedComment;
		if (!this.sectionProperties.arrow || !selected)
			return;
		const line = this.sectionProperties.arrow.firstElementChild as SVGLineElement;
		const x1 = Number(line.getAttribute('x1'));
		const x2 = Number(line.getAttribute('x2'));
		// Right to left the column is on the other side.
		if (x2 <= x1)
			return;
		const cardLeft = Math.floor(selected.sectionProperties.container.getBoundingClientRect().left
			- this.sectionProperties.canvasContainerBounds.left);
		if (cardLeft < x2)
			line.setAttribute('x2', String(Math.max(x1, cardLeft)));
	}

	private showArrow (startPoint: Array<number>, endPoint: Array<number>): void {
		startPoint[0] = Math.floor(startPoint[0] / app.dpiScale);
		startPoint[1] = Math.floor(startPoint[1] / app.dpiScale);
		endPoint[0] = Math.floor(endPoint[0] / app.dpiScale);
		endPoint[1] = Math.floor(endPoint[1] / app.dpiScale);

		if (this.sectionProperties.arrow !== null) {
			var line: SVGLineElement = <SVGLineElement>(this.sectionProperties.arrow.firstElementChild);
			line.setAttribute('x1', String(startPoint[0]));
			line.setAttribute('y1', String(startPoint[1]));
			line.setAttribute('x2', String(endPoint[0]));
			line.setAttribute('y2', String(endPoint[1]));
		}
		else {
			var svg: SVGElement = (<any>document.createElementNS('http://www.w3.org/2000/svg', 'svg'));
			svg.setAttribute('version', '1.1');
			svg.style.zIndex = '12';
			svg.style.pointerEvents = 'none';
			svg.id = 'comment-arrow-container';
			svg.style.position = 'absolute';
			svg.style.top = svg.style.left = svg.style.right = svg.style.bottom = '0';
			svg.setAttribute('width', String(this.context.canvas.width));
			svg.setAttribute('height', String(this.context.canvas.height));
			var line  = document.createElementNS('http://www.w3.org/2000/svg','line');
			line.id = 'comment-arrow-line';
			line.setAttribute('x1', String(startPoint[0]));
			line.setAttribute('y1', String(startPoint[1]));
			line.setAttribute('x2', String(endPoint[0]));
			line.setAttribute('y2', String(endPoint[1]));
			line.setAttribute('stroke', 'darkblue');
			line.setAttribute('stroke-width', '1');
			svg.appendChild(line);
			document.getElementById('document-container').appendChild(svg);
			this.sectionProperties.arrow = svg;
		}
	}

	// The absolute VIEW-space Y (twips) the lowest comment reaches, used to grow
	// viewSize.y. `lastY` is the on-screen (scroll-relative) bottom of the comment
	// stack; converting it to view space needs the on-screen->view offset, which
	// is exactly what documentToViewY adds on top of a point's view-space Y:
	//   - Single-window layouts fold the scroll (and centering) into the viewed
	//     rectangle, and view space == document space, so viewedRectangle.pY1 is
	//     that offset.
	//   - The multi-column layouts (MultiPage/Compare/FileBased) keep the scroll in
	//     scrollProperties.viewY and the canvas anchor in the documentToViewY
	//     mapping (vY = viewY_of_point - scrollProperties.viewY + anchorThickness),
	//     so the offset is scrollProperties.viewY minus the anchor thickness.
	// Either way lastY already carries -offset (through the anchor vY used while the
	// stack was laid out this same frame), so the offset cancels and the result is
	// scroll-invariant - it does not run away as viewSize.y grows.
	private commentStackBottomViewTwips(lastY: number): number {
		const layout = app.activeDocument.activeLayout;

		if (!CommentSection.isMultiColumnLayout())
			return (lastY + layout.viewedRectangle.pY1) * app.pixelsToTwips;

		const anchorThickness = app.sectionContainer.getDocumentAnchor()[1];
		return (
			(lastY + layout.scrollProperties.viewY - anchorThickness) *
			app.pixelsToTwips
		);
	}

	private getColumnWidth (): number {
		if (app.map._docLayer._docType !== 'text')
			return this.sectionProperties.commentWidth;
		let widest = 0;
		for (const comment of this.sectionProperties.commentList)
			widest = Math.max(widest, comment.sectionProperties.container.offsetWidth);
		const width = widest * app.dpiScale;
		if (width <= this.sectionProperties.commentWidth)
			return this.sectionProperties.commentWidth;
		return width + this.sectionProperties.columnEndMargin * app.dpiScale;
	}

	private layout (relayout: boolean = true): void {
		if ((<any>window).mode.isSmallScreenDevice() || app.map._docLayer._docType === 'spreadsheet') {
			if (this.sectionProperties.commentList.length > 0)
				this.orderCommentList();
			this.addedCommentToShow = null;
			this.cardBesideRemoved = null;
			return; // No adjustments for Calc, since only one comment can be shown at a time and that comment is shown at its belonging cell.
		}

		this.sectionProperties.canvasContainerBounds = document.getElementById('document-container').getBoundingClientRect();

		const availableSpace = this.calculateAvailableSpace();
		let byPage = false;
		if (!this.commentsHiddenOrNotPresent()) {
			this.orderCommentList();
			if (relayout)
				this.resetCommentsSize();

			var isRTL = document.documentElement.dir === 'rtl';

			var topRight: Array<number> = [this.myTopLeft[0], this.myTopLeft[1] + this.sectionProperties.marginY + (new cool.SimplePoint(0, 0)).vY];
			var yOrigin = 0;
			var selectedIndex = null;
			var x = this.getCommentColumnX(availableSpace);

			if (this.sectionProperties.selectedComment) {
				selectedIndex = this.getRootIndexOf(this.sectionProperties.selectedComment.sectionProperties.data.id);

				yOrigin = this.sectionProperties.commentList[selectedIndex].sectionProperties.data.anchorSPoint.vY;
				var tempCrd: Array<number> = this.sectionProperties.commentList[selectedIndex].sectionProperties.data.anchorSPoint.vToArray();
				var resolved:string = this.sectionProperties.commentList[selectedIndex].sectionProperties.data.resolved;
				// In full view the card sits centred over the document instead of in
				// the comment column, so the connector would run to empty space.
				if (this.sectionProperties.showSelectedBigger) {
					this.hideArrow();
				}
				else if (!resolved || resolved === 'false' || this.sectionProperties.showResolved) {
					var posX = isRTL ? (new cool.SimplePoint(0, 0)).vX : x;
					this.showArrow([tempCrd[0], tempCrd[1]], [posX, tempCrd[1]]);
				}
			}
			else
				this.hideArrow();

			if (relayout)
				this.resizeLastComment();
			var lastY = 0;
			// In Writer a comment is anchored to a point in the text that flows
			// down the page, so comments before the selected one belong above it
			// and are laid out upwards from its anchor. In Impress and Draw every
			// comment is an independent thread pinned to a marker, and new comments
			// all land at the same viewport top-left point. Laying the earlier ones
			// upwards from that shared top anchor pushes them above the slide into
			// the toolbar. Keep them in a single top-down stack with the selected
			// comment expanded in place instead.
			var stackFromTop = selectedIndex === null
				|| app.map._docLayer._docType === 'presentation'
				|| app.map._docLayer._docType === 'drawing';
			byPage = this.usePerPageLayout();
			if (byPage) {
				lastY = this.layoutByPage(x, relayout);
			}
			else if (stackFromTop) {
				lastY = this.loopDown(0, x, topRight[1], relayout);
			}
			else {
				this.loopUp(selectedIndex - 1, x, yOrigin, relayout);
				lastY = this.loopDown(selectedIndex, x, yOrigin, relayout);
			}
			if (!byPage)
				this.releasePageScrollers();
		} else {
			this.releasePageScrollers();
			for (const comment of this.sectionProperties.commentList) {
				comment.setContainerPos(false, this.sectionProperties.canvasContainerBounds);
			}
		}
		if (relayout) {
			this.resizeComments();
			// resizeComments changes comment heights after they were positioned, which
			// detaches replies from their (now resized) parent. Reposition once more
			// with the final heights so replies sit right under the parent.
			if (!this.commentsHiddenOrNotPresent()) {
				if (byPage)
					lastY = this.layoutByPage(x, false);
				else if (stackFromTop)
					lastY = this.loopDown(0, x, topRight[1], false);
				else
					lastY = this.loopDown(selectedIndex, x, yOrigin, false);
				// Redraw indent lines for the repositioned replies (resizeComments drew
				// them against the pre-reposition positions).
				this.updateChildLines();
			}
		}
		// The cards have their final heights after the last pass. The boxes
		// scroll to a new selection in every pass until then.
		if (byPage && !this.commentsHiddenOrNotPresent()) {
			if (this.sectionProperties.selectedComment !== this.selectionShownInBox)
				this.cardPressedToSelect = null;
			this.selectionShownInBox = this.sectionProperties.selectedComment;
			// Each box keeps the position it has now, also where the browser
			// moved it to the end of cards that got shorter.
			if (relayout) {
				for (const scroller of this.pageScrollers.values())
					this.pageScrollTops.set(scroller, scroller.scrollTop);
			}
			this.scrollToEditedComment();
			if (this.addedCommentToShow)
				this.scrollDocumentToCard(this.addedCommentToShow, true);
		}
		// An added comment is shown by one layout only. The card beside a
		// removed one stays in place until the removed comment has left the
		// list.
		this.addedCommentToShow = null;
		if (this.cardBesideRemoved && this.sectionProperties.commentList.indexOf(this.cardBesideRemoved.removed) === -1)
			this.cardBesideRemoved = null;
		this.endArrowAtSelectedComment();

		// Grow the scrollable area to cover the comments. The layout owns viewSize
		// (ensureViewSizeCoversComments): extra column width (twips) when a comment
		// does not fit in the margin, and the absolute VIEW-space Y (twips) the
		// lowest comment reaches (commentStackBottomViewTwips). Assigning viewSize
		// directly here used to feed back into calculateAvailableSpace / page
		// positioning and drift the layout. lastY is only computed when comments are
		// laid out (the block above), so skip the growth otherwise - an undefined
		// lastY would poison viewSize with NaN and blank the tiles.
		const noComments = this.commentsHiddenOrNotPresent();
		const columnWidth = noComments ? 0 : this.getColumnWidth();
		const extraWidth =
			!noComments &&
			availableSpace < columnWidth &&
			!this.isCollapsed
				? columnWidth * app.pixelsToTwips
				: 0;
		const commentBottomY = noComments
			? 0
			: this.commentStackBottomViewTwips(lastY);

		app.activeDocument.activeLayout.ensureViewSizeCoversComments(
			extraWidth,
			commentBottomY,
		);

		if (this.pendingSelectedCommentReveal) {
			if (this.sectionProperties.selectedComment && this.keepsSelectedCommentBesideThePage())
				this.pendingSelectedCommentReveal = !this.scrollSelectedCommentBesideThePage();
			else
				this.pendingSelectedCommentReveal = false;
		}

		// The layout sets how much of each comment text is shown, so a search match in a comment
		// is scrolled into view after it.
		for (const comment of this.sectionProperties.commentList)
			comment.revealSearchSelection();

		this.disableLayoutAnimation = false;
	}

	private update (reLayout: boolean = true): void {
		if (reLayout)
			this.sectionProperties.reLayout = true;
		this.updateDOM();
	}

	private updateDOM(): void {
		if (!this.sectionProperties.firstImport) return;

		app.layoutingService.appendLayoutingTask(() => {
			const reLayout = this.sectionProperties.reLayout;
			this.sectionProperties.reLayout = false;

			this.layout(reLayout);

			if (reLayout && app.map._docLayer._docType === 'text')
				this.updateThreadInfoIndicator();

			if (app.map._docLayer._docType === 'text' && app.map._textInput.setA11yComments)
				app.map._textInput.setA11yComments(this.getA11yComments());
		});

		app.sectionContainer.requestReDraw();
	}

	private getA11yComments(): Array<any> {
		return this.sectionProperties.commentList
			.filter((comment: Comment) => comment.sectionProperties.data.id !== 'new'
				&& !comment.pendingInit
				&& !comment.sectionProperties.data.trackchange
				&& comment.sectionProperties.data.layoutStatus !== CommentLayoutStatus.DELETED
				&& Array.isArray(comment.sectionProperties.data.anchorPos)
				&& (this.sectionProperties.showResolved
					|| comment.sectionProperties.data.resolved !== 'true'))
			.map((comment: Comment) => ({
				id: comment.sectionProperties.data.id,
				author: comment.sectionProperties.data.author,
				text: comment.sectionProperties.contentText
					? comment.sectionProperties.contentText.textContent
					: comment.sectionProperties.data.text,
				anchorPos: comment.sectionProperties.data.anchorPos,
			}));
	}

	private updateThreadInfoIndicator(): void {
		for (var i = 0; i < this.sectionProperties.commentList.length; i++) {
			var comment = this.sectionProperties.commentList[i];
			var replyCount = 0;
			var anyEdit = false;

			if (comment && comment.isRootComment()) {
				var lastIndex = this.getLastChildIndexOf(comment.sectionProperties.data.id);
				var j = i;
				while (this.sectionProperties.commentList[j] && j <= lastIndex) {
					anyEdit = this.sectionProperties.commentList[j].isEdit() || anyEdit;
					if (this.sectionProperties.commentList[j].sectionProperties.data.parent !== '0') {
						if ((this.sectionProperties.commentList[j].sectionProperties.data.layoutStatus !== CommentLayoutStatus.DELETED ||
							this.map['stateChangeHandler'].getItemValue('.uno:ShowTrackedChanges') === 'true') &&
							this.sectionProperties.commentList[j].sectionProperties.data.resolved !== 'true') {
							replyCount++;
						}
					}
					j++;
				}
			}
			if (anyEdit)
				comment.updateThreadInfoIndicator('!');
			else
				comment.updateThreadInfoIndicator(replyCount);
		}
	}

	private updateChildLines () : void {
		for (let i = 0; i < this.sectionProperties.commentList.length; i++) {
			this.sectionProperties.commentList[i].updateChildLines();
		}
	}

	// Returns the root comment index of given id
	private getRootIndexOf (id: any): number {
		var index = this.getIndexOf(id);

		while (index >= 0) {
			if (this.sectionProperties.commentList[index].sectionProperties.data.parent !== '0')
				index--;
			else
				break;
		}

		return index;
	}

	public setViewResolved (state: boolean): void {
		this.sectionProperties.showResolved = state;

		// A resolved comment is shown only while comments as a whole are shown.
		const showResolvedComments = state && this.sectionProperties.show !== false;

		for (var idx = 0; idx < this.sectionProperties.commentList.length;idx++) {
			if (this.sectionProperties.commentList[idx].sectionProperties.data.resolved === 'true') {
				if (!showResolvedComments) {
					if (this.sectionProperties.selectedComment == this.sectionProperties.commentList[idx]) {
						this.unselect();
					}
					this.sectionProperties.commentList[idx].hide();
				} else {
					this.sectionProperties.commentList[idx].show();
				}
			}
			this.sectionProperties.commentList[idx].update();
		}
		this.update();
	}

	/*
		also consider whether the comment to be shown is a resolved
		comment and if so then check if the `showResolved` toggle
		is on or off.
	*/
	public setView(state: boolean): void {
		this.sectionProperties.show = state;
		const commentShouldCollapse = this.shouldCollapse();

		// Showing or hiding the whole list changes what is on screen, not where the
		// view is, so the view stays where the reader left it. In Calc each comment
		// shown here becomes the selected one in turn, and selecting a comment is
		// what moves the view to it.
		CommentSection.showingEveryComment = true;

		for (var idx = 0; idx < this.sectionProperties.commentList.length; idx++) {
			if (state == false) {
				this.sectionProperties.commentList[idx].hide();
			} else if (this.sectionProperties.commentList[idx].sectionProperties.data.resolved != 'true' || this.sectionProperties.showResolved == true) {
				this.sectionProperties.commentList[idx].show();
				if (commentShouldCollapse) {
					this.sectionProperties.commentList[idx].setCollapsed();
				}
			}
		}

		// The list records the collapsed layout only while comments are shown, so a list that
		// was hidden when the layout collapsed takes the collapsed state on here. A click on a
		// collapsed comment opens it only when the list is collapsed as well.
		if (state && commentShouldCollapse && !this.isCollapsed)
			this.setCollapsed();

		CommentSection.showingEveryComment = false;
		this.update();
	}

	private orderCommentList (): void {
		this.sectionProperties.commentList.sort(function(a: any, b: any) {
			return Math.abs(a.sectionProperties.data.anchorPos[1]) - Math.abs(b.sectionProperties.data.anchorPos[1]) ||
				Math.abs(a.sectionProperties.data.anchorPos[0]) - Math.abs(b.sectionProperties.data.anchorPos[0]);
		});

		if (app.map._docLayer._docType === 'text')
			this.orderTextComments();

		// idIndexMap is now invalid, update it.
		this.updateIdIndexMap();
	}

	// How tall the text can be for the whole card to fit the view.
	// The rest of the card is measured from the page.
	private maxContentHeightInView (comment: Comment): number {
		const contentHeight = comment.sectionProperties.contentNode.getBoundingClientRect().height;
		const rest = comment.getCommentHeight(true) - contentHeight;
		return this.sectionProperties.canvasContainerBounds.height - rest
			- 2 * this.sectionProperties.marginY / app.dpiScale;
	}

	// Give each comment its default text height, capped to what fits in view.
	private resetCommentsSize (): void {
		if (app.map._docLayer._docType === 'text') {
			for (var i = 0; i < this.sectionProperties.commentList.length;i++) {
				const comment = this.sectionProperties.commentList[i];
				if (comment.sectionProperties.contentNode.style.display !== 'none') {
					const maxHeight = (comment === this.sectionProperties.expandedComment) ?
						this.annotationMaxSize : this.annotationMinSize;
					// A comment in reply or edit state keeps this ceiling for as long
					// as it stays open, so cap it to the visible area here.
					const fits = Math.max(this.maxContentHeightInView(comment), this.annotationMinSize);
					comment.sectionProperties.contentNode.style.maxHeight =
						Math.round(Math.min(maxHeight, fits)) + 'px';
				}
			}
		}
	}

	// grow comments size if they have more text, and there is enough space between other comments
	private resizeComments (): void {
		// Change it true, if comments are allowed to grow up direction.
		// Now it is disabled, because without constant indicator of the comments anchor, it can be confusing.
		var growUp = false;
		if (app.map._docLayer._docType === 'text') {
			const minMaxHeight = Number(getComputedStyle(document.documentElement).getPropertyValue('--annotation-min-size'));
			const maxMaxHeight = Number(getComputedStyle(document.documentElement).getPropertyValue('--annotation-max-size'));
			for (var i = 0; i < this.sectionProperties.commentList.length;i++) {
				// Only if ContentNode is displayed.
				if (this.sectionProperties.commentList[i].sectionProperties.contentNode.style.display !== 'none'
				&& !this.sectionProperties.commentList[i].isEdit()) {
					// act commentText height
					var actHeight = this.sectionProperties.commentList[i].sectionProperties.contentText.getBoundingClientRect().height;
					// if the comment is taller then minimal, we may want to make it taller
					if (actHeight > minMaxHeight) {
						// but we don't want to make it taller then the maximum
						if (actHeight > maxMaxHeight) {
							actHeight = maxMaxHeight;
						}

						// check if there is more space after this comment.
						var maxSize = maxMaxHeight;
						if (i + 1 < this.sectionProperties.commentList.length)
							// max size of text should be the space between comments - size of non text parts
							maxSize = this.sectionProperties.commentList[i + 1].getContainerPosY()
								- this.sectionProperties.commentList[i].getContainerPosY()
								- this.sectionProperties.commentList[i].sectionProperties.author.getBoundingClientRect().height
								- 3 * this.sectionProperties.marginY / app.dpiScale //top/bottom of comment window + space between comments
								- 2; // not sure why

						if (maxSize > maxMaxHeight) {
							maxSize = maxMaxHeight;
						} else if (growUp && actHeight > maxSize) {
							// if more space needed as we have after the comment
							// check it there is any space before the comment
							var spaceBefore = this.sectionProperties.commentList[i].getContainerPosY();
							if (i > 0) {
								spaceBefore -= this.sectionProperties.commentList[i - 1].getContainerPosY()
									+ this.sectionProperties.commentList[i - 1].getCommentHeight()
									+ this.sectionProperties.marginY;
							} else {
								spaceBefore += app.activeDocument.activeLayout.viewedRectangle.pY1;
							}
							// if there is more space
							if (spaceBefore > 0) {
								var moveUp = 0;
								if (actHeight - maxSize < spaceBefore) {
									// there is enough space, move up as much as we can;
									moveUp = actHeight - maxSize;
								} else {
									// there is not enough space
									moveUp = spaceBefore;
								}
								// move up
								const posX = this.sectionProperties.commentList[i].getContainerPosX();
								const posY = this.sectionProperties.commentList[i].getContainerPosY() - moveUp;
								this.sectionProperties.commentList[i].setContainerPos(false, this.sectionProperties.canvasContainerBounds, posX, posY);
								// increase comment height
								maxSize += moveUp;
							}
						}
						if (maxSize > minMaxHeight) {
							const comment = this.sectionProperties.commentList[i];
							const contentNode = comment.sectionProperties.contentNode;
							const oldMaxHeight = parseFloat(contentNode.style.maxHeight) || minMaxHeight;
							const oldContent = Math.min(actHeight, oldMaxHeight);

							// Don't let a comment grow past the visible area; its text scrolls instead.
							maxSize = Math.min(maxSize, this.maxContentHeightInView(comment));
							contentNode.style.maxHeight = Math.round(maxSize) + 'px';

							// Without this, a later layout(false) would reuse a stale value.
							if (comment.cachedCommentHeight !== null) {
								const newContent = Math.min(actHeight, maxSize);
								comment.cachedCommentHeight += newContent - oldContent;
							}
						}
					}
				}
			}
			this.updateChildLines();
		}
	}

	private resizeLastComment (): void {
		if (app.map._docLayer._docType === 'text' && !this.commentsHiddenOrNotPresent()) {
			const minMaxHeight = Number(getComputedStyle(document.documentElement).getPropertyValue('--annotation-min-size'));
			const maxMaxHeight = Number(getComputedStyle(document.documentElement).getPropertyValue('--annotation-max-size'));
			//last comment
			var i = this.sectionProperties.commentList.length-1;
			// Only if ContentNode is displayed.
			if (this.sectionProperties.commentList[i].sectionProperties.contentNode.style.display !== 'none'
				&& !this.sectionProperties.commentList[i].isEdit()) {
				// act commentText height
				var actHeight = this.sectionProperties.commentList[i].sectionProperties.contentText.getBoundingClientRect().height;
				// if the comment is taller then minimal, we may want to make it taller
				if (actHeight > minMaxHeight) {
				// but we don't want to make it taller then the maximum
					if (actHeight > maxMaxHeight) {
						actHeight = maxMaxHeight;
					}
					this.sectionProperties.commentList[i].sectionProperties.contentNode.style.maxHeight = Math.round(actHeight) + 'px';
				}
			}
		}
	}

	private updateIdIndexMap(): void {
		this.idIndexMap.clear();
		const commentList = this.sectionProperties.commentList;
		for (var idx = 0; idx < commentList.length; idx++) {
			const comment = commentList[idx];
			console.assert(comment.sectionProperties && comment.sectionProperties.data, 'no sectionProperties.data!');
			this.idIndexMap.set(comment.sectionProperties.data.id, idx);
		}
	}

	private turnIntoAList (commentList: any): any[] {
		var newArray;
		if (!Array.isArray(commentList)) {
			newArray = new Array(0);
			for (var prop in commentList) {
				if (Object.prototype.hasOwnProperty.call(commentList, prop)) {
					newArray.push(commentList[prop]);
				}
			}
		}
		else {
			newArray = commentList;
		}
		return newArray;
	}

	private addUpdateChildGroups() {
		var parentCommentList: Array<any> = [];
		for (var i = 0; i < this.sectionProperties.commentList.length; i++) {
			var comment = this.sectionProperties.commentList[i];
			comment.sectionProperties.children = [];
			if (comment.sectionProperties.data.parent !== '0')
			{
				if (!parentCommentList.includes(comment.sectionProperties.data.parent))
					parentCommentList.push(comment.sectionProperties.data.parent);
			}
		}

		for (var i = 0; i < parentCommentList.length; i++) {
			var parentComment;
			for (var j = 0; j < this.sectionProperties.commentList.length; j++) {
				if (this.sectionProperties.commentList[j].sectionProperties.data.id === parentCommentList[i]) {
					parentComment = this.sectionProperties.commentList[j];
					break;
				}
			}

			if (parentComment) {
				for (var j = 0; j < this.sectionProperties.commentList.length; j++) {
					if (this.sectionProperties.commentList[j].sectionProperties.data.parent === parentCommentList[i])
						parentComment.sectionProperties.children.push(this.sectionProperties.commentList[j]);
				}
			}
			else
				console.warn('Couldn\'t find parent comment.');
		}
	}

	private addChildrenCommentsToList(comment: any, newOrder: Array<any>) {
		comment.sectionProperties.children.forEach(function(element: any) {
			newOrder.push(element);
			if (element.sectionProperties.children.length > 0)
				this.addChildrenCommentsToList(element, newOrder);
		}.bind(this));
	}

	private orderTextComments() {
		var newOrder = [];
		const ids = new Set(this.sectionProperties.commentList.map(
			(comment: Comment) => comment.sectionProperties.data.id));

		for (var i = 0; i < this.sectionProperties.commentList.length; i++) {
			var comment = this.sectionProperties.commentList[i];
			// A reply whose parent has gone carries on as a thread of its own.
			if (!comment.isRootComment() && !ids.has(comment.sectionProperties.data.parent))
				comment.setAsRootComment();

			if (comment.isRootComment()) {
				newOrder.push(comment);

				if (comment.sectionProperties.children.length > 0)
					this.addChildrenCommentsToList(comment, newOrder);
			}
		}

		this.sectionProperties.commentList = newOrder;
	}

	// Needed in the case of a document with lots of comments(30K)
	// filters out comments that don't below to current tab.
	// Doing this at this outer level makes a big difference.
	private spreadSheetFilteredComments(newCommentList?: any[]): any[] {
		const out: any[] = [];
		if (newCommentList) {
			this.sectionProperties.calcMasterList = newCommentList;
		}
		for (let i = 0; i < this.sectionProperties.calcMasterList.length; i++) {
			const comment = this.sectionProperties.calcMasterList[i];
			if (comment.tab == app.map._docLayer._selectedPart) {
				out.push(structuredClone(comment));
			}
		}

		this.sectionProperties.calcLastTab = app.map._docLayer._selectedPart;

		return out;
	}

	// Needed for calc because of spreadSheetFilteredComments().
	// Gets called every updateparts event.
	private importPartSpecificComments(): void {
		if (app.map._docLayer._docType !== 'spreadsheet') {
			return;
		}

		if (this.sectionProperties.calcLastTab == app.map._docLayer._selectedPart) {
			// To ignore updateparts events without actual change in sheet.
			return;
		}

		this.sectionProperties.calcCommandStateChanged = false;

		this.importComments();
	}

	public importComments (commentList?: any): void {
		this.disableLayoutAnimation = true;
		var comment;
		if (Comment.isAnyEdit()) {
			CommentSection.pendingImport = true;
			return;
		}

		// If a navigation (e.g. Action_GoToComment) just selected a comment
		// and set the doNotHideCommentTimer guard, remember the id so we can
		// re-select the rebuilt comment at the end of the import. Without
		// this, a status-msg-triggered annotations refresh arriving right
		// after the navigation would silently drop the selection.
		const preserveSelectedId = this.sectionProperties.doNotHideCommentTimer
				&& this.sectionProperties.selectedComment
			? this.sectionProperties.selectedComment.sectionProperties.data.id
			: null;

		CommentSection.importingComments = true;
		let drawPaused = false;
		if (app.map._docLayer._docType === 'spreadsheet') {
			if (!commentList) {
				this.containerObject.pauseDrawing();
				drawPaused = true;
				commentList = this.spreadSheetFilteredComments();
			} else {
				commentList = this.turnIntoAList(commentList);
				commentList = this.spreadSheetFilteredComments(commentList);
			}
		} else {
			// Non calc document commentList must never be undefined or null.
			console.assert(commentList);
			commentList = this.turnIntoAList(commentList);
		}
		this.clearList();

		if (commentList.length > 0) {
			for (var i = 0; i < commentList.length; i++) {
				comment = commentList[i];

				this.adjustComment(comment);
				if (comment.author in this.map._viewInfoByUserName) {
					comment.avatar = this.map._viewInfoByUserName[comment.author].userextrainfo.avatar;
				}
				const name = cool.Comment.makeName(comment);
				var commentSection = new cool.Comment(name, comment, {}, this);
				if (!this.containerObject.addSection(commentSection))
					continue;
				this.sectionProperties.commentList.push(commentSection);
				this.idIndexMap.set(commentSection.sectionProperties.data.id, i);
			}

			if (app.map._docLayer._docType === 'text')
				this.addUpdateChildGroups();

			this.orderCommentList();
			this.checkSize();
			this.update();
		}

		const show = this.map.stateChangeHandler.getItemValue('showannotations');
		this.setView(show === true || show === 'true');

		const showResolved = this.map.stateChangeHandler.getItemValue('ShowResolvedAnnotations');
		this.setViewResolved(showResolved === true || showResolved === 'true');

		if (app.map._docLayer._docType === 'spreadsheet')
			this.hideAllComments(); // Apply drawing orders.

		if ((app.map._docLayer._docType === 'presentation' || app.map._docLayer._docType === 'drawing'))
			this.showHideComments();

		this.sectionProperties.reLayout = true;
		this.sectionProperties.firstImport = true;
		this.updateDOM();
		CommentSection.importingComments = false;
		if (drawPaused) {
			this.containerObject.resumeDrawing();
		}
		if (preserveSelectedId !== null)
			this.selectById(preserveSelectedId);
	}

	// Accepts redlines/changes comments.
	public importChanges (changesList: any): void {
		var changeComment;
		this.clearChanges();
		changesList = this.turnIntoAList(changesList);

		if (changesList.length > 0) {
			for (let i = 0; i < changesList.length; i++) {
				changeComment = changesList[i];
				if (!this.adjustRedLine(changeComment))
					// something wrong in this redline, skip this one
					continue;

				if (changeComment.author in this.map._viewInfoByUserName) {
					changeComment.avatar = this.map._viewInfoByUserName[changeComment.author].userextrainfo.avatar;
				}
				const name = cool.Comment.makeName(changeComment);
				const commentSection = new cool.Comment(name, changeComment, {}, this);
				if (!this.containerObject.addSection(commentSection))
					continue;
				this.sectionProperties.commentList.push(commentSection);
			}

			this.orderCommentList();
			this.checkSize();
			this.update();
		}

		if (app.map._docLayer._docType === 'spreadsheet')
			this.hideAllComments(); // Apply drawing orders.
	}

	// Remove redline comments.
	private clearChanges(): void {
		this.containerObject.pauseDrawing();
		for (var i: number = this.sectionProperties.commentList.length -1; i > -1; i--) {
			if (this.sectionProperties.commentList[i].sectionProperties.data.trackchange) {
				this.containerObject.removeSection(this.sectionProperties.commentList[i].name);
				this.sectionProperties.commentList.splice(i, 1);
			}
		}
		this.updateIdIndexMap();
		this.containerObject.resumeDrawing();

		this.sectionProperties.selectedComment = null;
		this.sectionProperties.expandedComment = null;
		this.checkSize();
	}

	private clearAutoSaveStatus () {
		CommentSection.autoSavedComment = null;
		CommentSection.commentWasAutoAdded = false;
	}

	// Remove only text comments from the document (excluding change tracking comments)
	private clearList (): void {
		this.containerObject.pauseDrawing();
		for (var i: number = this.sectionProperties.commentList.length -1; i > -1; i--) {
			if (!this.sectionProperties.commentList[i].sectionProperties.data.trackchange) {
				this.containerObject.removeSection(this.sectionProperties.commentList[i].name);
				this.sectionProperties.commentList.splice(i, 1);
			}
		}
		this.updateIdIndexMap();
		this.containerObject.resumeDrawing();

		this.sectionProperties.selectedComment = null;
		this.sectionProperties.expandedComment = null;
		this.checkSize();
		this.clearAutoSaveStatus();
	}

	public onCommentsDataUpdate(): void {
		for (var i: number = this.sectionProperties.commentList.length -1; i > -1; i--) {
			const comment = this.sectionProperties.commentList[i];
			if (!comment.valid && comment.sectionProperties.data.id !== 'new') {
				comment.sectionProperties.commentListSection.removeItem(comment.sectionProperties.data.id);
			}
			comment.onCommentDataUpdate();
		}
	}

	public rejectAllTrackedCommentChanges(): void {
		for (var i = 0; i < this.sectionProperties.commentList.length; i++) {
			const comment = this.sectionProperties.commentList[i];
			if (comment.sectionProperties.data.layoutStatus === CommentLayoutStatus.DELETED) {
				comment.sectionProperties.data.layoutStatus = CommentLayoutStatus.VISIBLE;
				comment.sectionProperties.container.classList.remove('tracked-deleted-comment-show');
				comment.updateRemovedField();
			}
		}
	}

	public hasAnyComments(): boolean {
		return this.sectionProperties.commentList.length > 0;
	}
}

}

app.definitions.CommentSection = cool.CommentSection;
