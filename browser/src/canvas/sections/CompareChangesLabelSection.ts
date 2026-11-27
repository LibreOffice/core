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
 * CompareChangesLabelSection - draws a label above the left and the right
 * pages in the compare changes view, naming what each side shows. Each label
 * has a close button, which leaves the compare changes view. The label of the
 * read-only side holds the keyboard focus while the keyboard belongs to that side.
 */

class CompareChangesLabelSection extends HTMLObjectSection {
	processingOrder: number = app.CSections.CompareChangesLabel.processingOrder;
	drawingOrder: number = app.CSections.CompareChangesLabel.drawingOrder;
	zIndex: number = app.CSections.CompareChangesLabel.zIndex;
	documentObject: boolean = false;
	interactable: boolean = false;
	boundToSection: string = 'tiles';
	anchor: string[] = ['top', 'left'];

	/// The height of the label above each side, in CSS pixels.
	public static readonly labelHeight: number = 32;

	// Left and right labels, a title & optional subtitle inside each.
	private leftLabel: HTMLDivElement;
	private leftTitle: HTMLDivElement;
	private leftSubtitle: HTMLDivElement;
	private rightLabel: HTMLDivElement;
	private rightTitle: HTMLDivElement;
	private rightSubtitle: HTMLDivElement;
	private leftCloseButton: HTMLButtonElement;
	private rightCloseButton: HTMLButtonElement;

	constructor() {
		super(
			app.CSections.CompareChangesLabel.name,
			0,
			0,
			new cool.SimplePoint(0, 0),
			'compare-changes-labels',
		);
		this.leftLabel = document.createElement('div');
		this.leftTitle = document.createElement('div');
		this.leftSubtitle = document.createElement('div');
		this.rightLabel = document.createElement('div');
		this.rightTitle = document.createElement('div');
		this.rightSubtitle = document.createElement('div');
		this.leftCloseButton = document.createElement('button');
		this.rightCloseButton = document.createElement('button');
		this.setupLabels();
	}

	private setupLabels(): void {
		const container = this.getHTMLObject();
		container.style.pointerEvents = 'none';
		container.style.overflow = 'visible';
		// Be on top of the text cursor.
		container.style.zIndex = '1001';

		this.leftLabel.id = 'compare-changes-left-label';
		this.leftTitle.id = 'compare-changes-left-title';
		this.leftSubtitle.id = 'compare-changes-left-subtitle';
		this.rightLabel.id = 'compare-changes-right-label';
		this.rightTitle.id = 'compare-changes-right-title';
		this.rightSubtitle.id = 'compare-changes-right-subtitle';
		this.leftCloseButton.id = 'compare-changes-left-close';
		this.rightCloseButton.id = 'compare-changes-right-close';
		this.setupLabel(
			container,
			this.leftLabel,
			this.leftTitle,
			this.leftSubtitle,
			this.leftCloseButton,
		);
		this.setupLabel(
			container,
			this.rightLabel,
			this.rightTitle,
			this.rightSubtitle,
			this.rightCloseButton,
		);
		this.leftCloseButton.addEventListener('click', () =>
			CompareChangesLabelSection.closeSide(true),
		);
		this.rightCloseButton.addEventListener('click', () =>
			CompareChangesLabelSection.closeSide(false),
		);
	}

	/// Leaves the compare changes view for the normal view that is closest to the side that stays
	/// open. The current version stays as the view without markup, and every other side becomes
	/// the view with inline changes, because the normal view cannot show the initial version alone.
	private static closeSide(closesLeft: boolean): void {
		const layout = app.activeDocument?.activeLayout;
		if (layout?.type !== 'ViewLayoutCompareChanges') return;

		const pair = (layout as ViewLayoutCompareChanges).pair;
		const keptMode = closesLeft ? pair.right : pair.left;
		app.dispatcher.dispatch(
			keptMode === RedlineRenderMode.OmitDeletes ?
				'viewchanges-hidden'
			:	'viewchanges-inline',
		);
	}

	private setupLabel(
		container: HTMLDivElement,
		label: HTMLDivElement,
		title: HTMLDivElement,
		subtitle: HTMLDivElement,
		closeButton: HTMLButtonElement,
	): void {
		label.style.height = CompareChangesLabelSection.labelHeight + 'px';
		title.style.fontSize = '16px';
		title.style.lineHeight = '16px';
		subtitle.style.fontSize = '12px';
		subtitle.style.lineHeight = '16px';
		label.tabIndex = -1;
		label.setAttribute('role', 'region');
		label.setAttribute('aria-labelledby', title.id);
		closeButton.type = 'button';
		closeButton.className = 'compare-changes-close';
		closeButton.title = _('Close');
		closeButton.setAttribute('aria-label', _('Close'));
		closeButton.setAttribute('aria-describedby', title.id);
		label.appendChild(title);
		label.appendChild(subtitle);
		label.appendChild(closeButton);
		container.appendChild(label);
	}

	/// Puts the keyboard focus on the label of the read-only side of the given view.
	public static focusReadOnlySide(layout: ViewLayoutCompareChanges): void {
		const id =
			layout.isLeftReadOnly() ?
				'compare-changes-left-label'
			:	'compare-changes-right-label';
		document.getElementById(id)?.focus({ preventScroll: true });
	}

	private static setTextContent(element: HTMLElement, text: string): void {
		if (element.textContent !== text) {
			element.textContent = text;
		}
	}

	/// Names what a side in the given render mode shows. Right after a compare the title carries
	/// the file name and the subtitle tells who last edited that version and when.
	private updateLabel(
		mode: RedlineRenderMode,
		title: HTMLDivElement,
		subtitle: HTMLDivElement,
		props: CompareDocumentProperties | null,
	): void {
		const showsInitialVersion = mode === RedlineRenderMode.OmitInserts;

		if (!props) {
			let text: string;
			if (showsInitialVersion) text = _('Initial Version');
			else if (mode === RedlineRenderMode.OmitDeletes)
				text = _('Current Version');
			else {
				// TRANSLATORS: Label above the side of the compare view that shows the document with
				// every tracked change marked.
				text = _('Changes');
			}
			CompareChangesLabelSection.setTextContent(title, text);
			return;
		}

		const docName =
			(document.getElementById('document-name-input') as HTMLInputElement)
				?.value || '';
		// See if onCompareDocuments() has an old doc name for us.
		const oldDocName = app.writer.compareDocumentOldFileName || docName;
		let text: string;
		if (showsInitialVersion)
			text = _('%1: Initial Version').replace('%1', oldDocName);
		else if (mode === RedlineRenderMode.OmitDeletes)
			text = _('%1: Current Version').replace('%1', docName);
		else {
			// TRANSLATORS: Label above the side of the compare view that shows the document with
			// every tracked change marked. %1 is the file name.
			text = _('%1: Changes').replace('%1', docName);
		}
		CompareChangesLabelSection.setTextContent(title, text);
		this.updateSubtitle(
			subtitle,
			showsInitialVersion ?
				props.metadata.otherDocument
			:	props.metadata.thisDocument,
		);
	}

	private updateSubtitle(
		element: HTMLDivElement,
		info: DocumentMetadata,
	): void {
		const locale = String.locale;
		const dateOptions: Intl.DateTimeFormatOptions = {
			year: 'numeric',
			month: 'long',
			day: 'numeric',
		};
		const date = new Date(info.modificationDate).toLocaleDateString(
			locale,
			dateOptions,
		);
		CompareChangesLabelSection.setTextContent(
			element,
			_('Last edited by %1 on %2')
				.replace('%1', info.modifiedBy)
				.replace('%2', date),
		);
	}

	private checkSettings() {
		if (app.activeDocument) {
			this.size = app.activeDocument.fileSize.pToArray();

			const layoutCheck =
				app.activeDocument.activeLayout.type === 'ViewLayoutCompareChanges';

			if (!layoutCheck) {
				if (this.isSectionShown()) this.setShowSection(false);
				return false;
			} else {
				if (!this.isSectionShown()) this.setShowSection(true);
				return true;
			}
		} else return false;
	}

	public onNewDocumentTopLeft(): void {
		super.onNewDocumentTopLeft();
		this.checkSettings();
	}

	override onDraw(): void {
		if (!this.checkSettings() || !app.activeDocument) return;

		this.adjustHTMLObjectPosition();

		const layout = app.activeDocument.activeLayout as ViewLayoutCompareChanges;

		// Use page rectangle to get actual page position and width (in twips).
		const pageRects = app.file.writer.pageRectangleList;
		if (!pageRects || pageRects.length === 0) {
			return;
		}
		const firstPage = pageRects[0];
		// firstPage has its dimensions as x, y, w, h; in twips.
		const pageX = firstPage[0];
		const pageY = firstPage[1];
		// documentToViewX/Y and twipsToPixels return core (device) pixels, but
		// the labels are positioned via DOM styles which use CSS pixels. Divide
		// by dpiScale to convert, matching HTMLObjectSection.adjustHTMLObjectPosition.
		const pageWidth = Math.round(
			(firstPage[2] * app.twipsToPixels) / app.dpiScale,
		);

		// Left page label position.
		const part = -1;
		const leftOrigin = new cool.SimplePoint(
			pageX,
			pageY,
			part,
			layout.pair.left,
		);
		const leftX = layout.documentToViewX(leftOrigin) / app.dpiScale;
		const topY =
			layout.documentToViewY(leftOrigin) / app.dpiScale -
			CompareChangesLabelSection.labelHeight;

		// Right page label position.
		const rightOrigin = new cool.SimplePoint(
			pageX,
			pageY,
			part,
			layout.pair.right,
		);
		const rightX = layout.documentToViewX(rightOrigin) / app.dpiScale;

		const props = app.writer.compareDocumentProperties;
		this.updateLabel(
			layout.pair.left,
			this.leftTitle,
			this.leftSubtitle,
			props,
		);
		this.updateLabel(
			layout.pair.right,
			this.rightTitle,
			this.rightSubtitle,
			props,
		);

		// We only have a subtitle right after comparing; so if we don't have a subtitle,
		// center the title vertically.
		const labelHeight = CompareChangesLabelSection.labelHeight;
		const titleHeight = props ? labelHeight / 2 : labelHeight;
		this.leftTitle.style.lineHeight = titleHeight + 'px';
		this.rightTitle.style.lineHeight = titleHeight + 'px';

		this.leftLabel.style.left = leftX + 'px';
		this.leftLabel.style.top = topY + 'px';
		this.leftLabel.style.width = pageWidth + 'px';

		this.rightLabel.style.left = rightX + 'px';
		this.rightLabel.style.top = topY + 'px';
		this.rightLabel.style.width = pageWidth + 'px';
	}
}
