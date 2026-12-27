// @ts-strict-ignore -*- Mode: JavaScript; js-indent-level: 8; fill-column: 100 -*-

/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */
/* global $ _ */

/*
 * Backstage view: state, event wiring, view transitions, and data
 * preparation. The DOM structure for each view lives in the .tsx files
 * under control/backstage/, which export pure render functions that this
 * class composes.
 */

class BackstageView extends window.L.Class {
	private readonly container: HTMLElement;
	private contentArea!: HTMLElement;
	private isVisible: boolean = false;
	private readonly map: any;
	private templates: TemplateManifestEntry[] | null = null;
	private templatesPromise: Promise<void> | null = null;
	private templatesLoadError: boolean = false;
	private templateSearchQuery: string = '';
	private templateFilter: TemplateFilter = 'all';
	private aboutLoading: boolean = false;
	private templateSectionsContainer: HTMLElement | null = null;
	private newViewStartRow: HTMLElement | null = null;
	private manageSearchQuery: string = '';
	private manageFilter: TemplateFilter = 'all';
	private manageListContainer: HTMLElement | null = null;
	private userTemplates: UserTemplate[] = [];
	private accountTemplates: AccountTemplates[] = [];
	// Shows a dropped file in the open Add template dialog. Null while that dialog is closed.
	private templateDropHandler: ((file: TemplateFileInfo) => void) | null = null;
	private closeAddTemplateDialog: (() => void) | null = null;
	// Counts the views asked for. A view that waits for data renders only if it is the latest.
	private viewRequest: number = 0;
	private saveTabElement: HTMLElement | null = null;
	private readonly isStarterMode: boolean;
	private boundOnKeyDown: (e: KeyboardEvent) => void;
	private boundOnCloseKeyDown: (e: KeyboardEvent) => void;
	private snackbarElement: HTMLElement | null = null;
	private snackbarTimer: ReturnType<typeof setTimeout> | null = null;

	public isOpen(): boolean {
		return this.isVisible;
	}

	private actionHandlers: Record<string, () => void> = {
		open: () => this.executeOpen(),
		save: () => this.executeSave(),
		saveas: () => this.executeSaveAs(),
		print: () => this.executePrint(),
		share: () => this.executeShare(),
		repair: () => this.executeRepair(),
		properties: () => this.executeDocumentProperties(),
		history: () => this.executeRevisionHistory(),
		options: () => this.executeOptions(),
		about: () => this.executeAbout(),
		sign: () => this.executeSign(),
		quit: () => this.executeQuit(),
	};

	constructor(map: any) {
		super();
		this.map = map;
		this.isStarterMode = window.starterScreen;
		this.container = this.createContainer();
		document.body.appendChild(this.container);
		this.map?.on('commandstatechanged', this.onCommandStateChanged, this);
		this.boundOnKeyDown = (e: KeyboardEvent) => this.onKeyDown(e);
		document.addEventListener('keydown', this.boundOnKeyDown);
		// In the capture phase, so the key reaches this listener before any element of the page.
		this.boundOnCloseKeyDown = (e: KeyboardEvent) => this.onCloseKeyDown(e);
		document.addEventListener('keydown', this.boundOnCloseKeyDown, true);
		if (this.hasAccountStore()) this.loadProviderFiles();
	}

	private onBack = (event: Event): void =>
		this.hide() && event.stopImmediatePropagation();

	private onCommandStateChanged(e: any): void {
		if (e.commandName === '.uno:ModifiedStatus') {
			this.updateSaveButtonState();
		}
	}

	// Removes the view from the page and from the map, with all its listeners.
	public destroy(): void {
		this.hide();
		this.map?.off('commandstatechanged', this.onCommandStateChanged, this);
		document.removeEventListener('keydown', this.boundOnKeyDown);
		document.removeEventListener('keydown', this.boundOnCloseKeyDown, true);
		this.container.remove();
	}

	// The reply of the app to GETACCOUNTCLOUDPROVIDERS: the cloud provider file that the server
	// of each account shares, if any.
	private providerFilesReply: unknown = [];

	// Asks the app for the cloud provider files of the servers of the accounts. An error leaves an
	// empty list.
	private async loadProviderFiles(): Promise<void> {
		const request = this.viewRequest;
		try {
			this.providerFilesReply = await window.postMobileCall(
				'GETACCOUNTCLOUDPROVIDERS',
			);
		} catch (error) {
			this.providerFilesReply = [];
		}
		this.applyProviderFiles();
		if (this.isVisible && request === this.viewRequest) this.renderOpenView();
	}

	// Reads the provider files again when the view that shows them is open.
	public onProviderFilesChanged(): void {
		if (!this.isVisible || !this.hasAccountStore()) return;
		const openTab = document.getElementById('backstage-open');
		if (openTab?.classList.contains('active')) this.loadProviderFiles();
	}

	private applyProviderFiles(): void {
		BackstageCloudKinds.replaceProviderFiles(
			this.providerFilesReply,
			this.getRegisteredCloudProviders().map((provider) => provider.id),
		);
	}

	private createContainer(): HTMLElement {
		const container = BackstageTemplates.shell({
			isStarterMode: this.isStarterMode,
			closeButtonEnabled: !!window.L.Params.closeButtonEnabled,
			tabs: this.getTabsConfig(),
			onTabClick: (cfg) => this.onTabClick(cfg),
			onClose: () => this.hide(),
			onBackClick: () => this.hide(),
			saveTabRef: (el) => {
				this.saveTabElement = el;
			},
			contentAreaRef: (el) => {
				this.contentArea = el;
			},
		});

		new ResizeObserver(() => this.fitHomeTemplateCards()).observe(
			this.contentArea,
		);

		if (this.isInEditorFrame()) this.renderOpenView();
		else if (window.detect(window.features.backstageHome))
			this.renderHomeView();
		else this.renderInfoView();
		return container;
	}

	private onTabClick(config: BackstageTabConfig): void {
		if (config.disabled) return;
		if (config.type === 'view') this.handleViewTab(config);
		else this.handleActionTab(config);
	}

	private isPdfOpen(): boolean {
		// The backstage only exists in the apps, which do not populate the WOPI
		// CheckFileInfo properties: take the file name from the document URL. Its
		// directory is obfuscated, but the file name keeps its real extension.
		const name: string = String(this.map.options.doc || '').split('?')[0];
		return name.toLowerCase().endsWith('.pdf');
	}

	private getTabsConfig(): BackstageTabConfig[] {
		return [
			{
				id: 'home',
				label: _('Home'),
				type: 'view',
				viewType: 'home',
				icon: 'lc_home.svg',
				visible:
					window.detect(window.features.backstageHome) &&
					!this.isInEditorFrame(),
			},
			{
				id: 'new',
				label: _('New'),
				type: 'view',
				viewType: 'templates',
				icon: 'lc_newdoc.svg',
				visible:
					window.detect(window.features.backstageNew) &&
					!this.isInEditorFrame(),
			},
			{
				id: 'open',
				label: _('Open'),
				type:
					window.detect(window.features.backstageOpenNative) ? 'action' : (
						'view'
					),
				actionType: 'open',
				viewType: 'open',
				icon: 'lc_open.svg',
				visible: window.detect(window.features.backstageOpen),
			},
			{
				type: 'separator',
				id: 'sidebar-common-break',
				label: '',
				visible:
					!this.isStarterMode &&
					((window.detect(window.features.backstageNew) &&
						!this.isInEditorFrame()) ||
						window.detect(window.features.backstageOpen)),
			},
			{
				id: 'share',
				label: _('Share'),
				type: 'action',
				actionType: 'share',
				icon: 'lc_shareas.svg',
				visible: !this.isStarterMode && this.isFeatureEnabled('share'),
			},
			{
				id: 'info',
				label: _('Info'),
				type: 'view',
				viewType: 'info',
				icon: 'lc_printpreview.svg',
				visible: !this.isStarterMode,
			},
			{
				id: 'save',
				label: _('Save'),
				type: 'action',
				actionType: 'save',
				icon: 'backstage-save.svg',
				visible: !this.isStarterMode && this.isFeatureEnabled('save'),
			},
			{
				id: 'saveas',
				label: _('Save As'),
				// The Qt app picks the format on a backstage view before its file
				// dialog, which cannot change the proposed name with the filter
				// (the portal picker under flatpak). The others keep the action.
				type:
					window.detect(window.features.saveAsFormatChooser) ? 'view' : (
						'action'
					),
				actionType: 'saveas',
				viewType: 'saveas',
				icon: 'lc_saveacopy.svg',
				visible:
					!this.isStarterMode &&
					window.detect(window.features.backstageSaveAs) &&
					this.isFeatureEnabled('saveAs'),
			},
			{
				id: 'print',
				label: _('Print'),
				type: 'action',
				actionType: 'print',
				icon: 'lc_printlayout.svg',
				visible: !this.isStarterMode && this.isFeatureEnabled('print'),
			},
			{
				id: 'export',
				label: _('Export'),
				type: 'view',
				viewType: 'export',
				icon: 'lc_exportto.svg',
				visible: !this.isStarterMode,
			},
			{
				id: 'history',
				label: _('Version History'),
				type: 'action',
				actionType: 'history',
				icon: 'lc_rev-history.svg',
				visible: !this.isStarterMode && !!window.L.Params.revHistoryEnabled,
			},
			{
				id: 'sign',
				label: _('Sign'),
				type: 'action',
				actionType: 'sign',
				icon: 'lc_signature.svg',
				// Hidden for PDF: the Sign action dispatches .uno:Signature, which
				// opens the document signature dialog. That is not the way PDFs are
				// signed here (use Insert > Signature Line instead).
				visible:
					!this.isStarterMode &&
					window.detect(window.features.backstageSign) &&
					!!window.documentSigningEnabled &&
					!this.isPdfOpen(),
			},
			{
				type: 'separator',
				id: 'sidebar-horizontal-break',
				label: '',
				visible:
					window.detect(window.features.backstageOptions) ||
					(!this.isStarterMode && window.detect(window.features.backstageQuit)),
			},
			{
				id: 'quit',
				label: _('Quit'),
				type: 'action',
				actionType: 'quit',
				visible: window.detect(window.features.backstageQuit),
			},
			{
				id: 'options',
				label: _('Options'),
				type: 'action',
				actionType: 'options',
				visible: window.detect(window.features.backstageOptions),
			},
			{
				id: 'about',
				label: _('About'),
				type: 'action',
				actionType: 'about',
			},
		];
	}

	private handleViewTab(config: BackstageTabConfig): void {
		const viewRenderers: Record<string, () => void> = {
			home: () => this.renderHomeView(),
			templates: () => this.renderNewView(),
			open: () => {
				this.renderOpenView();
				if (this.hasAccountStore()) this.loadProviderFiles();
			},
			info: () => this.renderInfoView(),
			export: () => this.renderExportView(),
			saveas: () => this.renderSaveAsView(),
		};

		const viewType = config.viewType;
		if (!viewType) return;

		const renderer = viewRenderers[viewType];
		if (renderer) renderer();
	}

	private handleActionTab(config: BackstageTabConfig): void {
		if (config.actionType === 'save' && !this.isDocumentModified()) return;
		const handler = this.actionHandlers[config.actionType || ''];
		if (handler) handler();
	}

	private isFeatureEnabled(feature: string): boolean {
		const wopi = this.map['wopi'] || {};
		const featureFlags: Record<string, boolean> = {
			share: !!wopi.EnableShare,
			save: !wopi.HideSaveOption && !this.map.isReadOnlyMode(),
			saveAs:
				!wopi.UserCanNotWriteRelative ||
				window.ThisIsTheQtApp ||
				window.ThisIsTheWindowsApp,
			print: !wopi.HidePrintOption,
			repair: !wopi.HideRepairOption,
		};
		return featureFlags[feature] !== false;
	}

	private renderHomeView(userTemplatesLoaded: boolean = false): void {
		// A favorite can be a template of the user, which other windows can remove.
		if (this.hasUserTemplates() && !userTemplatesLoaded) {
			this.afterUserTemplatesLoad(() => this.renderHomeView(true));
			return;
		}

		this.setActiveTab('backstage-home');
		this.clearContent();

		this.contentArea.appendChild(
			BackstageTemplates.sectionHeader(
				_('Home'),
				_('Start something new, or continue where you left off.'),
			),
		);

		if (!this.templates) {
			this.contentArea.appendChild(BackstageTemplates.templatesLoading());
			this.loadTemplatesData().then(() => {
				if (this.isVisible) this.renderHomeView(true);
			});
			return;
		}

		this.contentArea.appendChild(
			BackstageTemplates.homeTemplatesSection({
				favoriteTemplates: this.getFavoriteTemplates(),
				favoriteState: (template) =>
					this.favoriteState(template, () => this.renderHomeView(true)),
				blankTemplates: [
					this.getBlankTemplate('writer'),
					this.getBlankTemplate('calc'),
					this.getBlankTemplate('impress'),
					this.getBlankTemplate('draw'),
				],
				onTemplateClick: (t) => this.triggerNewDocument(t),
				onMoreTemplatesClick: () => {
					const newTabElement = document.getElementById('backstage-new');
					if (newTabElement) newTabElement.click();
					else this.renderNewView();
				},
			}),
		);
		this.fitHomeTemplateCards();

		this.contentArea.appendChild(BackstageTemplates.sectionHeader(_('Recent')));
		this.renderRecentDocuments();
	}

	private fitHomeTemplateCards(): void {
		const row = this.contentArea.querySelector<HTMLElement>(
			'.backstage-home-templates-row',
		);
		if (!row) return;

		const cards = Array.from(
			row.querySelectorAll<HTMLElement>('.backstage-template-card'),
		);

		cards.forEach((card) => {
			card.style.display = '';
		});

		for (
			let index = cards.length - 1;
			index >= 0 && row.scrollWidth > row.clientWidth;
			index--
		) {
			cards[index].style.display = 'none';
		}
	}

	private async renderRecentDocuments(): Promise<void> {
		try {
			const result = await window.postMobileCall('GETRECENTDOCS');
			if (!result || typeof result !== 'string') {
				this.contentArea.appendChild(BackstageTemplates.emptyRecentDocs());
				return;
			}

			const docs = JSON.parse(result);
			if (!Array.isArray(docs) || docs.length === 0) {
				this.contentArea.appendChild(BackstageTemplates.emptyRecentDocs());
				return;
			}

			const rows: BackstageTemplates.RecentDocRowData[] = docs.map((doc, i) => {
				const { fileName, filePath, timestamp, uri } =
					this.parseDocumentData(doc);
				return {
					index: i,
					fileName,
					filePath,
					formattedTime: this.formatTimestamp(timestamp),
					uri,
					iconClass: this.getDocumentIconClass(doc.doctype || 'writer'),
				};
			});

			this.contentArea.appendChild(
				BackstageTemplates.recentDocsTable(rows, (uri) =>
					this.openRecentDocument(uri),
				),
			);
		} catch (e) {
			console.error('Failed to get recent documents:', e);
			this.contentArea.appendChild(BackstageTemplates.emptyRecentDocs());
		}
	}

	private parseDocumentData(doc: any): {
		fileName: string;
		filePath: string;
		timestamp: string | null;
		uri: string;
	} {
		const uri = doc.uri || '';
		// Stores the real host path in a flatpak sandbox
		const displayUri = doc.displayUri || uri;
		const url = new URL(displayUri);
		let fullPath = url.pathname;

		// On Windows a file: URI for a local file looks like this:
		// file:///C:/Users/tml/foo.odt .  URL::pathname has a leading slash and is thus not
		// valid as a pathname, we need to strip that slash away.
		if (
			window.ThisIsTheWindowsApp &&
			fullPath[0] === '/' &&
			fullPath[2] === ':'
		)
			fullPath = fullPath.slice(1);

		// On Windows, a file: URI for a UNC path looks like this:
		// file://server/share/sibdur/foo.odt . We obviously want to show the complete UNC
		// path for the directory where the document is, and the "server" path is in
		// url.host.
		if (window.ThisIsTheWindowsApp && url.host !== '')
			fullPath = '//' + url.host + fullPath;

		// We want to show a more native pathname with backslashes instead of the slashes as
		// used in file URIs.
		if (window.ThisIsTheWindowsApp)
			fullPath = (fullPath as any).replaceAll('/', '\\');

		// We want to show non-ASCII characters in the pathname as such, not
		// percent-encoded.
		fullPath = decodeURIComponent(fullPath);

		const lastSlashIndex = Math.max(
			fullPath.lastIndexOf('/'),
			fullPath.lastIndexOf('\\'),
		);

		const fileName =
			doc.name ||
			(lastSlashIndex >= 0 ? fullPath.slice(lastSlashIndex + 1) : fullPath);
		const filePath =
			lastSlashIndex >= 0 ? fullPath.slice(0, lastSlashIndex + 1) : '/';

		if (!doc.doctype) {
			const ext = fileName.split('.').pop()?.toLowerCase() || '';
			if (['ods', 'ots', 'xls', 'xlsx', 'csv', 'fods'].includes(ext)) {
				doc.doctype = 'calc';
			} else if (['odp', 'otp', 'ppt', 'pptx', 'fodp'].includes(ext)) {
				doc.doctype = 'impress';
			} else if (['odg', 'otg', 'svg', 'vsd', 'vsdx', 'fodg'].includes(ext)) {
				doc.doctype = 'draw';
			} else if (ext === 'pdf') {
				doc.doctype = 'pdf';
			} else {
				doc.doctype = 'writer'; // Default
			}
		}

		return {
			fileName,
			filePath,
			timestamp: doc.timestamp || '',
			uri,
		};
	}

	private formatTimestamp(timestamp: string): string {
		if (!timestamp) return '';

		try {
			const date = new Date(timestamp);
			if (isNaN(date.getTime())) return timestamp;

			const year = date.getFullYear();
			const month = String(date.getMonth() + 1).padStart(2, '0');
			const day = String(date.getDate()).padStart(2, '0');
			const hours = String(date.getHours()).padStart(2, '0');
			const minutes = String(date.getMinutes()).padStart(2, '0');
			const seconds = String(date.getSeconds()).padStart(2, '0');

			// The local date and time in ISO 8601 form, with a space instead of the "T".
			return `${year}-${month}-${day} ${hours}:${minutes}:${seconds}`;
		} catch {
			return timestamp;
		}
	}

	private openRecentDocument(uri: string): void {
		if (!uri) {
			console.warn('openRecentDocument: URI is missing');
			return;
		}

		// If the clicked entry is the document already open in this session,
		// close the backstage and return to it instead of reopening it. The
		// whole path is compared, not just the file name, so two files that
		// share a name in different folders stay distinct.
		const currentDoc = this.map?.options?.doc;
		if (
			currentDoc &&
			decodeURIComponent(uri) === decodeURIComponent(currentDoc)
		) {
			this.returnToDocumentView();
			return;
		}

		window.postMobileMessage(`opendoc file=${encodeURIComponent(uri)}`);
		this.returnToDocumentView();
	}

	private getDocumentIconClass(docType: string): string {
		switch (docType) {
			case 'calc':
				return 'backstage-doc-icon-calc';
			case 'impress':
				return 'backstage-doc-icon-impress';
			case 'draw':
				return 'backstage-doc-icon-draw';
			case 'pdf':
				return 'backstage-doc-icon-pdf';
			case 'writer':
			default:
				return 'backstage-doc-icon-writer';
		}
	}

	private renderOpenView(): void {
		this.setActiveTab('backstage-open');
		this.clearContent();
		this.contentArea.appendChild(
			BackstageTemplates.openView({
				// The editor frame may not open a cloud account, nor change one.
				showCloud: !this.isInEditorFrame(),
				onOpenLocal: () => this.executeOpen(),
				cloudTiles: this.getRegisteredCloudProviders().map((p) => ({
					id: p.id,
					typeName: BackstageCloudKinds.label(p.kind),
					kind: p.kind,
					userName: p.name,
					onClick: () => this.openCloudProvider(p),
					onEdit: () => this.showAddCloudDialog(p),
				})),
				onAddCloudClick: () => this.showAddCloudDialog(),
			}),
		);
	}

	private mountDialog(build: (close: () => void) => HTMLElement): void {
		const opener = document.activeElement as HTMLElement | null;
		const ref: { overlay?: HTMLElement } = {};
		const close = () => {
			ref.overlay?.remove();
			if (
				opener &&
				document.contains(opener) &&
				typeof opener.focus === 'function'
			) {
				opener.focus();
			} else {
				const activeTab =
					this.container.querySelector<HTMLElement>(
						'.backstage-sidebar-item.active',
					) ||
					this.getSidebarNavItems()[0] ||
					this.container;
				activeTab?.focus();
			}
		};
		ref.overlay = build(close);
		(ref.overlay as any).onDismiss = close;
		this.container.appendChild(ref.overlay);
	}

	private showAddCloudDialog(provider?: CloudProvider): void {
		this.mountDialog((close) =>
			BackstageTemplates.addCloudDialog({
				isEdit: !!provider,
				initialKind: provider ? provider.kind : null,
				initialDomain: provider?.url ?? '',
				initialName: provider?.name ?? '',
				onCancel: close,
				onSubmit: async (kind, name, domain) => {
					if (provider) {
						if (
							!(await this.updateCloudProvider(provider.id, kind, name, domain))
						)
							return;
						close();
						this.renderOpenView();
					} else {
						const added = this.saveCloudProvider(kind, name, domain);
						close();
						this.renderOpenView();
						this.showCloudAddedDialog(added);
					}
				},
				onDelete:
					provider ?
						() =>
							this.showRemoveConfirmDialog(provider, async () => {
								if (!(await this.removeCloudProvider(provider.id))) return;
								close();
								this.applyProviderFiles();
								this.renderOpenView();
							})
					:	undefined,
			}),
		);
	}

	private showCloudAddedDialog(provider: CloudProvider): void {
		this.mountDialog((close) =>
			BackstageTemplates.cloudAddedDialog({
				typeName: BackstageCloudKinds.label(provider.kind),
				kind: provider.kind,
				userName: provider.name,
				onClose: close,
				onOpen: () => {
					close();
					this.openCloudProvider(provider);
				},
			}),
		);
	}

	private showRemoveConfirmDialog(
		provider: CloudProvider,
		onConfirm: () => void,
	): void {
		this.mountDialog((close) =>
			BackstageTemplates.removeConfirmDialog({
				accountId: provider.id,
				typeName: BackstageCloudKinds.label(provider.kind),
				kind: provider.kind,
				userName: provider.name,
				onCancel: close,
				onConfirm: () => {
					close();
					onConfirm();
				},
			}),
		);
	}

	// Interim per-user persistence via localStorage. When the native
	// per-user cloud provider config bridge lands, swap the three methods
	// below over to it; callers are UI-only and stay unchanged.
	private static readonly CLOUD_PROVIDERS_KEY = 'coda.cloudProviders';

	private getRegisteredCloudProviders(): CloudProvider[] {
		try {
			const raw = localStorage.getItem(BackstageView.CLOUD_PROVIDERS_KEY);
			if (!raw) return [];
			const parsed = JSON.parse(raw);
			if (!Array.isArray(parsed)) return [];
			// An account stored while another branding was in place names a service that is
			// no longer on offer, and is kept: it reads as Other with the generic icon.
			return parsed.filter(
				(p: any): p is CloudProvider =>
					p &&
					typeof p.id === 'string' &&
					typeof p.name === 'string' &&
					typeof p.url === 'string' &&
					BackstageCloudKinds.isValidKind(p.kind),
			);
		} catch (e) {
			console.error('Failed to read cloud providers:', e);
			return [];
		}
	}

	private saveCloudProvider(
		kind: CloudProviderKind,
		name: string,
		domain: string,
	): CloudProvider {
		const newProvider: CloudProvider = {
			id: `${kind}-${Date.now()}`,
			kind,
			name,
			url: domain,
		};
		const providers = this.getRegisteredCloudProviders();
		providers.push(newProvider);
		try {
			localStorage.setItem(
				BackstageView.CLOUD_PROVIDERS_KEY,
				JSON.stringify(providers),
			);
		} catch (e) {
			console.error('Failed to persist cloud provider:', e);
		}
		return newProvider;
	}

	// Returns false when the app keeps the old address because the account still has open
	// documents.
	private async updateCloudProvider(
		id: string,
		kind: CloudProviderKind,
		name: string,
		domain: string,
	): Promise<boolean> {
		const stored = this.getRegisteredCloudProviders();
		const previous = stored.find((p) => p.id === id);
		const newAddress = !!previous && previous.url !== domain;
		if (newAddress && this.hasAccountStore()) {
			const answer = await window.postMobileCall(
				'CLEARACCOUNTPRESETS account=' + id,
			);
			if (answer === 'refused') {
				this.showAccountInUse(
					_(
						'Close the windows and documents of this account before you change its address.',
					),
				);
				return false;
			}
		}

		const providers = stored.map((p) =>
			p.id === id ? { ...p, kind, name, url: domain } : p,
		);
		try {
			localStorage.setItem(
				BackstageView.CLOUD_PROVIDERS_KEY,
				JSON.stringify(providers),
			);
		} catch (e) {
			console.error('Failed to update cloud provider:', e);
		}

		if (newAddress) this.forgetProviderFiles(id);
		return true;
	}

	// Removes the files that the server of the account sent from this page.
	private forgetProviderFiles(id: string): void {
		if (Array.isArray(this.providerFilesReply))
			this.providerFilesReply = this.providerFilesReply.filter(
				(entry) => entry?.account !== id,
			);
		this.applyProviderFiles();
	}

	private showAccountInUse(message: string): void {
		this.mountDialog((close) =>
			BackstageTemplates.accountInUseDialog({ message, onClose: close }),
		);
	}

	// Returns false when the app keeps the account because it still has open documents.
	private async removeCloudProvider(id: string): Promise<boolean> {
		window.app.console.debug('Backstage: removing account ' + id);
		const answer = await window.postMobileCall(
			'removecloudaccount account=' + id,
		);
		if (answer === 'refused') {
			this.showAccountInUse(
				_(
					'Close the windows and documents of this account before you remove it.',
				),
			);
			return false;
		}

		const providers = this.getRegisteredCloudProviders().filter(
			(p) => p.id !== id,
		);
		try {
			localStorage.setItem(
				BackstageView.CLOUD_PROVIDERS_KEY,
				JSON.stringify(providers),
			);
		} catch (e) {
			console.error('Failed to remove cloud provider:', e);
		}
		return true;
	}

	private openCloudProvider(provider: CloudProvider): void {
		window.app.console.debug('Backstage: opening account ' + provider.id);
		window.postMobileMessage(
			'openremote ' + provider.url + ' account=' + provider.id,
		);
	}

	private renderNewView(userTemplatesLoaded: boolean = false): void {
		// Other windows can add or remove templates, so the list is read each time the view opens.
		if (this.hasUserTemplates() && !userTemplatesLoaded) {
			this.afterUserTemplatesLoad(() => this.renderNewView(true));
			return;
		}

		this.setActiveTab('backstage-new');
		this.clearContent();
		this.templateSectionsContainer = null;
		this.newViewStartRow = null;

		this.contentArea.appendChild(BackstageTemplates.sectionHeader(_('New')));

		if (!this.templates) {
			this.contentArea.appendChild(BackstageTemplates.templatesLoading());
			this.loadTemplatesData().then(() => {
				if (this.isVisible) this.renderNewView();
			});
			return;
		}

		this.newViewStartRow = this.buildNewViewStartRow();
		this.templateSectionsContainer = this.buildTemplateSections();
		this.contentArea.appendChild(
			BackstageTemplates.templateExplorer({
				startRow: this.newViewStartRow,
				searchQuery: this.templateSearchQuery,
				filter: this.templateFilter,
				sections: this.templateSectionsContainer,
				onTemplateClick: (t) => this.triggerNewDocument(t),
				onSearchInput: (value) => {
					this.templateSearchQuery = value;
					this.updateTemplateSections();
				},
				onFilterChange: (filter) => {
					this.templateFilter = filter;
					this.updateTemplateSections();
				},
			}),
		);
	}

	private buildTemplateSections(): HTMLElement {
		const builtInTemplates = [
			...this.getIntroDocsData(),
			...this.getTemplatesData(),
		];
		return BackstageTemplates.templateSections({
			userTemplates:
				this.hasUserTemplates() ?
					this.getFilteredTemplates(this.getUserTemplateCards())
				:	null,
			accountSections:
				this.hasUserTemplates() ? this.getAccountTemplateSections() : [],
			builtInTemplates: this.getFilteredTemplates(builtInTemplates),
			searchQuery: this.templateSearchQuery,
			onClick: (t) => this.triggerNewDocument(t),
			onAddTemplate: () =>
				this.showAddTemplateDialog(() => this.renderNewView()),
			onManageTemplates: () => this.renderManageTemplatesView(),
			favoriteState: (template) => this.newViewFavoriteState(template),
		});
	}

	private buildNewViewStartRow(): HTMLElement {
		return BackstageTemplates.newViewStartRow({
			favoriteTemplates: this.getFavoriteTemplates(),
			favoriteState: (template) => this.newViewFavoriteState(template),
			blankTemplates: this.getNewViewBlankTemplates(),
			onTemplateClick: (t) => this.triggerNewDocument(t),
		});
	}

	private newViewFavoriteState(
		template: TemplateData,
	): BackstageTemplates.TemplateFavoriteState {
		return this.favoriteState(template, () => {
			if (this.newViewStartRow) {
				const row = this.buildNewViewStartRow();
				this.newViewStartRow.replaceWith(row);
				this.newViewStartRow = row;
			}
			this.updateTemplateSections();
		});
	}

	// The ids of the template cards that the user marked as favorites, in the order of marking.
	private static readonly FAVORITES_KEY = 'templateFavorites';

	private getFavoriteIds(): string[] {
		try {
			const ids = JSON.parse(
				window.prefs.get(BackstageView.FAVORITES_KEY) || '[]',
			);
			return Array.isArray(ids) ?
					ids.filter((id) => typeof id === 'string')
				:	[];
		} catch {
			return [];
		}
	}

	private setFavoriteIds(ids: string[]): void {
		window.prefs.set(BackstageView.FAVORITES_KEY, JSON.stringify(ids));
	}

	private favoriteState(
		template: TemplateData,
		refresh: () => void,
	): BackstageTemplates.TemplateFavoriteState {
		return {
			isFavorite: this.getFavoriteIds().includes(template.id),
			onToggle: () => this.toggleFavorite(template, refresh),
		};
	}

	private toggleFavorite(template: TemplateData, refresh: () => void): void {
		const ids = this.getFavoriteIds();
		const wasFavorite = ids.includes(template.id);
		this.setFavoriteIds(
			wasFavorite ?
				ids.filter((id) => id !== template.id)
			:	[...ids, template.id],
		);
		this.showSnackbar(
			wasFavorite ?
				_('Template removed from favorites')
			:	_('Template added to favorites'),
		);

		// The refresh builds new cards. A star that the keyboard focused gives the focus to the
		// star of the new card, and after a mouse click the new star has no focus.
		const starHadKeyboardFocus = !!document.activeElement?.matches(
			'.backstage-template-favorite:focus-visible',
		);
		refresh();
		if (starHadKeyboardFocus)
			this.contentArea
				.querySelector<HTMLElement>(
					'#' + CSS.escape(template.id) + ' .backstage-template-favorite',
				)
				?.focus();
	}

	private showSnackbar(text: string): void {
		this.snackbarElement?.remove();
		app.timerRegistry.clearTimeout(this.snackbarTimer);
		const snackbar = BackstageTemplates.snackbar(text);
		this.snackbarElement = snackbar;
		this.container.appendChild(snackbar);
		this.snackbarTimer = app.timerRegistry.setTimeout(
			'backstagesnackbar',
			() => {
				// The bar fades out, then leaves the page.
				snackbar.classList.add('is-leaving');
				this.snackbarTimer = app.timerRegistry.setTimeout(
					'backstagesnackbarfade',
					() => {
						snackbar.remove();
						this.snackbarElement = null;
						this.snackbarTimer = null;
					},
					window.L.DomUtil.getDurationMs('--duration-fast'),
				);
			},
			10000,
		);
	}

	// The page of a document from a cloud account runs in the integrator's editor frame. Native
	// code refuses to create or open other documents for it, or to list recent documents and
	// templates (see common/EditorFrameMessages.hpp).
	private isInEditorFrame(): boolean {
		return !!window.codaRemotePage;
	}

	// Only the Qt app keeps templates of the user so far.
	private hasUserTemplates(): boolean {
		return !!window.ThisIsTheQtApp;
	}

	// Only the Qt app keeps files per cloud account. The editor frame of an account window has no
	// access to them.
	private hasAccountStore(): boolean {
		return !!window.ThisIsTheQtApp && !this.isInEditorFrame();
	}

	private async loadUserTemplates(): Promise<void> {
		const [list, accounts] = await Promise.all([
			window.postMobileCall('GETUSERTEMPLATES'),
			window.postMobileCall('GETACCOUNTTEMPLATES'),
		]);
		this.userTemplates = Array.isArray(list) ? list : [];
		this.accountTemplates = Array.isArray(accounts) ? accounts : [];
	}

	// One section for each cloud account that still exists and has templates, with the
	// templates that pass the search and the type filter.
	private getAccountTemplateSections(): AccountTemplateSection[] {
		return BackstageTemplates.accountTemplateSections(
			this.accountTemplates,
			this.getRegisteredCloudProviders(),
		).map((section) => ({
			heading: section.heading,
			templates: this.getFilteredTemplates(section.templates),
		}));
	}

	// Renders the view when the list arrives, if the backstage still shows the same view. When the
	// list cannot be read, the view shows the templates that it had before.
	private afterUserTemplatesLoad(render: () => void): void {
		const request = ++this.viewRequest;
		this.loadUserTemplates()
			.catch((e) => console.error('Failed to read user templates:', e))
			.then(() => {
				if (this.isVisible && request === this.viewRequest) render();
			});
	}

	private getUserTemplateCards(): TemplateData[] {
		return this.userTemplates.map((template) => ({
			id: 'user-template-' + template.id,
			name: template.name,
			type: template.type,
			path: template.path,
			basename: template.name,
			preview: template.preview,
			searchText: [template.name, template.type].join(' ').toLowerCase(),
		}));
	}

	// The favorite templates, in the order that the user marked them. A favorite whose template
	// no longer exists is left out.
	private getFavoriteTemplates(): TemplateData[] {
		const templates = new Map<string, TemplateData>();
		[
			...(this.hasUserTemplates() ? this.getUserTemplateCards() : []),
			...this.getIntroDocsData(),
			...this.getTemplatesData(),
		].forEach((template) => templates.set(template.id, template));
		return this.getFavoriteIds()
			.map((id) => templates.get(id))
			.filter(Boolean);
	}

	private renderManageTemplatesView(
		userTemplatesLoaded: boolean = false,
	): void {
		if (!userTemplatesLoaded) {
			this.afterUserTemplatesLoad(() => this.renderManageTemplatesView(true));
			return;
		}

		this.setActiveTab('backstage-new');
		this.clearContent();
		this.templateSectionsContainer = null;
		this.newViewStartRow = null;

		this.manageListContainer = this.buildManageTemplatesList();
		this.contentArea.appendChild(
			BackstageTemplates.manageTemplatesView({
				hasTemplates: this.userTemplates.length > 0,
				searchQuery: this.manageSearchQuery,
				filter: this.manageFilter,
				list: this.manageListContainer,
				onAdd: () =>
					this.showAddTemplateDialog(() => this.renderManageTemplatesView()),
				onBack: () => this.renderNewView(),
				onSearchInput: (value) => {
					this.manageSearchQuery = value;
					this.updateManageTemplatesList();
				},
				onFilterChange: (filter) => {
					this.manageFilter = filter;
					this.updateManageTemplatesList();
				},
			}),
		);
	}

	private buildManageTemplatesList(): HTMLElement {
		const query = this.manageSearchQuery.trim().toLowerCase();
		return BackstageTemplates.manageTemplatesList({
			templates: this.userTemplates.filter(
				(template) =>
					(this.manageFilter === 'all' ||
						template.type === this.manageFilter) &&
					(!query || template.name.toLowerCase().includes(query)),
			),
			searchQuery: this.manageSearchQuery,
			onRename: (template) => this.showRenameTemplateDialog(template),
			onRemove: (template) => this.showRemoveTemplateDialog(template),
		});
	}

	// Only the list is rebuilt, so the search field keeps its focus.
	private updateManageTemplatesList(): void {
		if (!this.manageListContainer?.isConnected) return;
		const list = this.buildManageTemplatesList();
		this.manageListContainer.replaceWith(list);
		this.manageListContainer = list;
	}

	private showAddTemplateDialog(onAdded: () => void): void {
		this.mountDialog((close) => {
			const finish = () => {
				this.closeAddTemplateDialog = null;
				this.templateDropHandler = null;
				window.postMobileMessage('SETTEMPLATEDROPTARGET off');
				close();
			};
			const dialog = BackstageTemplates.addTemplateDialog({
				onBrowse: async () =>
					(await window.postMobileCall('PICKUSERTEMPLATE')) || null,
				onCancel: finish,
				onAdd: async (file, name) => {
					const added = await window.postMobileCall(
						'ADDUSERTEMPLATE name=' +
							encodeURIComponent(name) +
							' source=' +
							encodeURIComponent(file.path),
					);
					if (!added) return false;
					finish();
					onAdded();
					return true;
				},
			});
			this.closeAddTemplateDialog = finish;
			this.templateDropHandler = dialog.setFile;
			window.postMobileMessage('SETTEMPLATEDROPTARGET on');
			return dialog.element;
		});
	}

	// Takes a file dropped on the window as the file to add as a template.
	public onTemplateFileDropped(file: TemplateFileInfo): void {
		if (this.templateDropHandler) this.templateDropHandler(file);
	}

	private showRenameTemplateDialog(template: UserTemplate): void {
		this.mountDialog((close) =>
			BackstageTemplates.renameTemplateDialog({
				name: template.name,
				onCancel: close,
				onRename: async (name) => {
					const renamed = await window.postMobileCall(
						'RENAMEUSERTEMPLATE id=' +
							template.id +
							' name=' +
							encodeURIComponent(name),
					);
					if (!renamed) return false;
					close();
					this.renderManageTemplatesView();
					return true;
				},
			}),
		);
	}

	private showRemoveTemplateDialog(template: UserTemplate): void {
		this.mountDialog((close) =>
			BackstageTemplates.removeTemplateDialog({
				name: template.name,
				onCancel: close,
				onConfirm: async () => {
					close();
					if (
						await window.postMobileCall('REMOVEUSERTEMPLATE id=' + template.id)
					) {
						const cardId = 'user-template-' + template.id;
						this.setFavoriteIds(
							this.getFavoriteIds().filter((id) => id !== cardId),
						);
					}
					this.renderManageTemplatesView();
				},
			}),
		);
	}

	private updateTemplateSections(): void {
		if (!this.templateSectionsContainer) return;
		const sections = this.buildTemplateSections();
		this.templateSectionsContainer.replaceWith(sections);
		this.templateSectionsContainer = sections;
	}

	// The New view names the blank documents by their type alone.
	private getNewViewBlankTemplates(): TemplateData[] {
		return (['writer', 'calc', 'impress', 'draw'] as TemplateType[]).map(
			(type) => ({
				...this.getBlankTemplate(type),
				name: BackstageTemplates.typeLabel(type),
			}),
		);
	}

	// The intro document for the type of the open document, or null where there is none.
	public getIntroDoc(): TemplateData | null {
		const types: Record<string, TemplateType> = {
			text: 'writer',
			spreadsheet: 'calc',
			presentation: 'impress',
			drawing: 'draw',
		};
		const type = types[this.getDocTypeString()];
		return this.getIntroDocsData().find((doc) => doc.type === type) || null;
	}

	private getIntroDocsData(): TemplateData[] {
		const entries: TemplateManifestEntry[] =
			(window as any).CODA_INTRODOCS || [];
		const docs: TemplateData[] = [];

		entries.forEach((entry) => {
			const path = entry.path;
			if (!path) return;

			const type = this.normalizeTemplateType(entry.type, path);
			if (!type) return;

			if (!entry.name) return;

			// The manifest marks its strings with N_(), so translate them here,
			// once the localization table is loaded.
			const name = _(entry.name);
			const id = entry.id || this.slugify(entry.name + path);
			const previews = this.localizedPreviews(entry.preview);
			docs.push({
				id,
				name,
				type,
				path,
				basename: entry.basename ? _(entry.basename) : undefined,
				preview: previews[0],
				previewFallbacks: previews.slice(1),
				searchText: [name, type, path].join(' ').toLowerCase(),
			});
		});

		return docs;
	}

	// The build ships the English preview of an intro document as
	// introdocs/preview/<Doc>.png and a rendering per translated language as
	// <Doc>-<bcp47>.png (see introdocs/render_previews.py). Lists the files
	// to try for the UI language, most specific first, ending with the
	// English one.
	private localizedPreviews(preview: string | null | undefined): string[] {
		if (!preview) return [];
		const match = /^(.*)\.png$/.exec(preview);
		if (!match) return [preview];

		const candidates: string[] = [];
		for (const tag of this.previewLanguageTags())
			candidates.push(match[1] + '-' + tag + '.png');
		candidates.push(preview);
		return candidates;
	}

	// The tags the engine matches the UI language against when it
	// translates the document, in its order: the full tag, then the
	// language alone. English is the source language and has no file of
	// its own.
	private previewLanguageTags(): string[] {
		const lang = String((window as any).LANG || '').replace(/_/g, '-');
		if (!lang || lang === 'en-US') return [];

		const tags = [lang];
		const language = lang.split('-')[0];
		if (language !== lang) tags.push(language);
		return tags;
	}

	private renderInfoView(): void {
		this.setActiveTab('backstage-info');
		this.clearContent();

		this.contentArea.appendChild(
			BackstageTemplates.sectionHeader(
				_('Document Info'),
				_('View document properties and information'),
			),
		);

		this.contentArea.appendChild(
			BackstageTemplates.infoPropertiesColumn(
				this.getDocumentProperties(),
				() => this.executeDocumentProperties(),
			),
		);
	}

	private renderExportView(): void {
		this.setActiveTab('backstage-export');
		this.clearContent();

		// extract list from notebookbar - in case need to add condition better to add there?
		const exportOptions = this.getExportOptionsFromNotebookbar();
		// A desktop app asks where a master document made of this one goes, with a
		// document per chapter next to it, unless the engine disabled the command as
		// the app may not ask.
		if (
			window.mode.isCODesktop() &&
			this.map.isText() &&
			!app.LOUtil.isMasterDocument() &&
			this.map.stateChangeHandler.getItemValue('.uno:NewGlobalDoc') !==
				'disabled'
		)
			exportOptions.downloadAs.push({
				action: 'exportodm',
				text: _('Master document, a document per chapter'),
				command: 'createmasterdocument',
			});

		if (exportOptions.downloadAs.length > 0) {
			this.contentArea.appendChild(
				BackstageTemplates.sectionHeader(
					_('Export Document'),
					_('export your documents in different formats'),
				),
			);

			this.contentArea.appendChild(
				BackstageTemplates.exportGrid(
					exportOptions.downloadAs,
					(action, command) => this.dispatchExportAction(action, command),
				),
			);
		}
	}

	private renderSaveAsView(): void {
		this.setActiveTab('backstage-saveas');
		this.clearContent();

		this.contentArea.appendChild(
			BackstageTemplates.sectionHeader(
				_('Save As'),
				_('save your document in a different format'),
			),
		);

		const formats = this.getSaveAsFormats();
		this.contentArea.appendChild(
			BackstageTemplates.exportGrid(formats, (action) => {
				const card = formats.find((item) => item.action === action);
				if (card) this.saveAsFormat(card);
			}),
		);
	}

	// The Save As formats of the document type, the document's current format
	// first when it is among them.
	private getSaveAsFormats(): ExportOptionItem[] {
		const formats: ExportOptionItem[] = app
			.getSaveAsFormats(this.getDocTypeString())
			.map((format: ExportFormat) => ({
				action: 'saveas-' + format.format,
				text: format.label,
			}));

		const current = formats.findIndex(
			(format) => format.action === 'saveas-' + this.map.documentFormat,
		);
		if (current > 0) formats.unshift(...formats.splice(current, 1));

		return formats;
	}

	private saveAsFormat(card: ExportOptionItem): void {
		// Unknown until the engine replies. Without it the bridge cannot tell a
		// plain save of the open file from a saveas onto it.
		const format = this.map.documentFormat;
		const current = format ? ' currentformat=' + format : '';
		// The label names the file dialog's filter. The bridge refuses a typed
		// name that ends in another extension the engine has a filter for; the
		// view's own formats stand in until the engine's list is known.
		const extensions: string[] =
			this.map.filterExtensions?.length ?
				this.map.filterExtensions
			:	this.getSaveAsFormats().map((format) =>
					BackstageTemplates.formatOfAction(format.action),
				);
		window.postMobileMessage(
			'uno .uno:SaveAs format=' +
				BackstageTemplates.formatOfAction(card.action) +
				' label=' +
				encodeURIComponent(card.text) +
				current +
				' extensions=' +
				extensions.join(','),
		);
		this.hide();
	}

	private getFileName = (wopi: any): string => {
		if (wopi?.BreadcrumbDocName) return wopi.BreadcrumbDocName;
		if (wopi?.BaseFileName) return wopi.BaseFileName;

		const doc = this.map?.options?.doc;
		if (doc) {
			const filename = doc.split('/').pop()?.split('?')[0];
			if (filename) return decodeURIComponent(filename);
		}

		return '';
	};

	private getDocumentProperties(): BackstageTemplates.DocumentProperty[] {
		const docType = this.getDocTypeString();
		const docLayer = this.map?._docLayer;
		const wopi = this.map?.['wopi'];

		const typeLabels: Record<string, { type: string; parts: string }> = {
			text: { type: _('Text Document'), parts: _('Pages') },
			spreadsheet: { type: _('Spreadsheet'), parts: _('Sheets') },
			presentation: { type: _('Presentation'), parts: _('Slides') },
			drawing: { type: _('Drawing'), parts: _('Pages') },
		};

		const config = typeLabels[docType] || {
			type: _('Document'),
			parts: _('Parts'),
		};

		const properties: BackstageTemplates.DocumentProperty[] = [
			{ label: _('Type'), value: config.type },
			{
				label: config.parts,
				value: docLayer?._parts ? String(docLayer._parts) : '-',
			},
			{
				label: _('Mode'),
				value: this.map?.isEditMode() ? _('Edit') : _('View Only'),
			},
		];

		const filename = this.getFileName(wopi);
		if (filename) {
			properties.splice(1, 0, {
				label: _('File Name'),
				value: filename,
			});
		}

		return properties;
	}

	private clearContent(): void {
		this.contentArea.replaceChildren();
	}

	private setActiveTab(tabId: string): void {
		++this.viewRequest;
		document
			.querySelectorAll('.backstage-sidebar-item')
			.forEach((el) => el.classList.remove('active'));
		document.getElementById(tabId)?.classList.add('active');
	}

	private getTemplatesData(): TemplateData[] {
		const entries = this.templates || [];
		const templates: TemplateData[] = [];

		entries.forEach((entry) => {
			const absolutePath = entry.path;
			if (!absolutePath) return;

			const type = this.normalizeTemplateType(entry.type, absolutePath);
			if (!type) return;

			if (!entry.name) return;

			// The manifest marks its strings with N_(), so translate them here,
			// once the localization table is loaded.
			const name = _(entry.name);
			const id = entry.id || this.slugify(entry.name + absolutePath);
			const searchComponents = [name, type, absolutePath];

			templates.push({
				id,
				name,
				type,
				path: absolutePath,
				basename: entry.basename ? _(entry.basename) : undefined,
				preview: entry.preview || undefined,
				featured: !!entry.featured,
				searchText: searchComponents.join(' ').toLowerCase(),
			});
		});

		// Sort by type first (writer, calc, impress, draw), then alphabetically by name
		const typeOrder: Record<TemplateType, number> = {
			writer: 1,
			calc: 2,
			impress: 3,
			draw: 4,
		};

		return templates.sort((a, b) => {
			const typeComparison = typeOrder[a.type] - typeOrder[b.type];
			if (typeComparison !== 0) return typeComparison;
			return a.name.localeCompare(b.name, undefined, { sensitivity: 'base' });
		});
	}

	private async loadTemplatesData(): Promise<void> {
		if (this.templatesPromise) return this.templatesPromise;

		const loader = (async () => {
			try {
				// fetch templates from templates/templates.js build path
				const entries = (window as any).CODA_TEMPLATES || [];
				this.templates = entries;
				this.templatesLoadError = false;

				if (!entries || entries.length === 0) {
					console.warn('Templates manifest loaded but contains no templates!');
				}
			} catch (error) {
				console.error('Unable to load templates manifest', error);
				this.templates = [];
				this.templatesLoadError = true;
			}
		})();

		this.templatesPromise = loader.finally(() => {
			this.templatesPromise = null;
		});

		return this.templatesPromise;
	}

	private getFilteredTemplates(allTemplates: TemplateData[]): TemplateData[] {
		const query = this.templateSearchQuery.trim().toLowerCase();
		return allTemplates.filter(
			(template) =>
				(this.templateFilter === 'all' ||
					template.type === this.templateFilter) &&
				(!query || template.searchText.includes(query)),
		);
	}

	private getBlankTemplate(type: TemplateType): TemplateData | null {
		let name: string;
		let previewFile: string;
		switch (type) {
			case 'calc':
				name = _('Blank Spreadsheet');
				previewFile = 'blank_spreadsheet.svg';
				break;
			case 'impress':
				name = _('Blank Presentation');
				previewFile = 'blank_presentation.svg';
				break;
			case 'draw':
				name = _('Blank Drawing');
				previewFile = 'blank_drawing.svg';
				break;
			case 'writer':
			default:
				name = _('Blank Document');
				previewFile = 'blank_writer.svg';
				break;
		}

		return {
			id: `blank-${type}`,
			name,
			type,
			preview: app.LOUtil.getImageURL('templates/preview/' + previewFile),
			searchText: `${name.toLowerCase()} ${type} blank`,
		};
	}

	private detectTypeFromPath(templatePath: string): TemplateType | null {
		const extension = templatePath.split('.').pop()?.toLowerCase() || '';
		const map: Record<string, TemplateType> = {
			ott: 'writer',
			oth: 'writer',
			otm: 'writer',
			ots: 'calc',
			otp: 'impress',
			otg: 'draw',
		};
		return map[extension] || null;
	}

	private normalizeTemplateType(
		entryType: string | undefined,
		templatePath: string,
	): TemplateType | null {
		const normalized = (entryType || '').toLowerCase();
		if (
			normalized === 'writer' ||
			normalized === 'calc' ||
			normalized === 'impress' ||
			normalized === 'draw'
		)
			return normalized as TemplateType;
		return this.detectTypeFromPath(templatePath);
	}

	private slugify(value: string): string {
		return value
			.toLowerCase()
			.replace(/[^a-z0-9]+/g, '-')
			.replace(/^-+|-+$/g, '')
			.replace(/-{2,}/g, '-');
	}

	private getDocTypeString(): string {
		const docLayer = this.map && this.map._docLayer;
		const docType = docLayer && docLayer._docType;
		return docType || 'text';
	}

	private getExportOptionsFromNotebookbar(): ExportSections {
		const builder = new (window.L.Control.NotebookbarBuilder as any)();

		const downloadAsOpts: ExportOptionItem[] =
			builder._getDownloadAsSubmenuOpts ?
				builder._getDownloadAsSubmenuOpts() || []
			:	[];

		return {
			exportAs: [],
			downloadAs: downloadAsOpts,
		};
	}

	private executeOpen(): void {
		if (window.detect(window.features.backstageOpenNative)) {
			window.postMobileMessage('uno .uno:Open');
			this.hide();
		} else if (this.isStarterMode) {
			window.postMobileMessage('uno .uno:Open');
		} else {
			this.sendUnoCommand('.uno:Open');
		}
	}

	private executeOptions(): void {
		if (window.detect(window.features.backstageOptionsNative))
			window.postMobileMessage('SETTINGS');
		else this.map.settings.showSettingsDialog();
	}

	private async executeAbout(): Promise<void> {
		if (this.isStarterMode && !window.ThisIsTheMacOSApp) {
			if (this.aboutLoading) return;
			this.aboutLoading = true;
			await this.loadVersionInfo();
			this.aboutLoading = false;
			if (!this.map.aboutDialog)
				this.map.aboutDialog = JSDialog.aboutDialog(this.map);
		}
		this.map.showLOAboutDialog();
	}

	// Asks the app for its version information. An error, or no answer within two seconds, leaves
	// the version empty.
	private async loadVersionInfo(): Promise<void> {
		if (window.app.serverInfo.coolwsdVersion) return;
		try {
			const reply = await Promise.race([
				window.postMobileCall('GETVERSIONINFO'),
				new Promise((resolve) => setTimeout(resolve, 2000)),
			]);
			if (typeof reply === 'string' && reply)
				Socket.setServerInfo(JSON.parse(reply));
		} catch (error) {
			app.console.error('BackstageView: no version information: ' + error);
		}
	}

	private executeSave(): void {
		// Hide first: the save of a draft can show the Save As
		// view instead.
		this.hide();
		if (this.map && this.map.save) {
			this.map.save(false, false);
		}
	}

	private executeSaveAs(): void {
		this.sendUnoCommand('.uno:SaveAs');
		this.hide();
	}

	private executePrint(): void {
		if (window.ThisIsAnApp) {
			window.postMobileMessage('PRINT');
		} else if (this.map && this.map.print) {
			this.map.print();
		}
		this.hide();
	}

	private executeShare(): void {
		this.fireMapEvent('postMessage', { msgId: 'UI_Share' });
		this.hide();
	}

	private executeRevisionHistory(): void {
		window.app.dispatcher.dispatch('rev-history');
		this.hide();
	}

	private executeRepair(): void {
		this.sendUnoCommand('.uno:Repair');
		this.hide();
	}

	private executeSign(): void {
		this.sendUnoCommand('.uno:Signature');
		this.hide();
	}

	private executeQuit(): void {
		if (this.isStarterMode) {
			window.postMobileMessage('uno .uno:Quit');
		} else {
			// .uno:Quit is answered by the desktop shell and never reaches the document.
			this.sendUnoCommand('.uno:Quit');
		}
	}

	private executeDocumentProperties(): void {
		this.sendUnoCommand('.uno:SetDocumentProperties');
		this.hide();
	}

	public triggerNewDocument(template: TemplateData): void {
		const docType = template.type || 'writer';
		const params: string[] = ['type=' + docType];
		if (template.path) {
			params.push('template=' + encodeURIComponent(template.path));
		}

		// URI-encode the basename parameter because the syntax for these keyword=value
		// style of messages doesn't allow spaces inside a value, and a translation of
		// the template file basename might contains a space.

		// A built-in template has its basename in the templates.js file, and a template of
		// the user has its own name. Otherwise the localisation of "Untitled" is the default.
		const basename = template.basename || _('Untitled');
		params.push('basename=' + encodeURIComponent(basename));

		window.postMobileMessage('newdoc ' + params.join(' '));
		this.returnToDocumentView();
	}

	// In starter mode there is no document to return to; the app closes
	// the starter window itself. Also called by the apps once a native
	// file-open dialog picks a document.
	public returnToDocumentView(): void {
		if (!this.isStarterMode) {
			this.hide();
		}
	}

	private dispatchExportAction(action: string, command?: string): void {
		const actionToDispatch = command || action;

		if (window.app && window.app.dispatcher) {
			window.app.dispatcher.dispatch(actionToDispatch);
		} else {
			console.warn('app.dispatcher not available, using fallback');
			this.handleExportFallback(actionToDispatch);
		}
		this.hide();
	}

	private getBaseFileName(): string {
		const fileName = this.map?.['wopi']?.BaseFileName || 'document';
		const lastDot = fileName.lastIndexOf('.');
		return lastDot > 0 ? fileName.substring(0, lastDot) : fileName;
	}

	private handleExportFallback(action: string): void {
		if (action === 'exportdirectpdf') {
			if (this.map && this.map.downloadAs) {
				this.map.downloadAs(this.getBaseFileName() + '.pdf', 'pdf');
			}
			return;
		}

		if (action.startsWith('downloadas-')) {
			const format = action.substring('downloadas-'.length);
			if (this.map && this.map.downloadAs) {
				this.map.downloadAs(this.getBaseFileName() + '.' + format, format);
			}
			return;
		}

		console.error('something want wrong with this action: ', action);
	}

	private sendUnoCommand(command: string): void {
		if (this.map && this.map.sendUnoCommand) {
			this.map.sendUnoCommand(command);
		}
	}

	private fireMapEvent(eventName: string, data?: any): void {
		if (this.map && this.map.fire) {
			this.map.fire(eventName, data);
		}
	}

	public show(tab: 'home' | 'new' | 'saveas' = 'home'): void {
		if (this.isVisible && tab === 'home') {
			return;
		}

		if (!this.isVisible) {
			this.isVisible = true;
			$(this.container).removeClass('hidden');
			this.hideDocumentContainer();
			this.updateSaveButtonState();
			this.fireMapEvent('backstageshow');
			if (this.hasAccountStore()) this.loadProviderFiles();
			this.map?.prepend('back', this.onBack);
		}

		if (this.isInEditorFrame()) {
			this.renderOpenView();
		} else if (tab === 'new') {
			this.renderNewView();
		} else if (tab === 'saveas') {
			this.renderSaveAsView();
		} else if (window.detect(window.features.backstageHome)) {
			this.renderHomeView();
		} else {
			this.renderInfoView();
		}

		const activeTab =
			this.container.querySelector<HTMLElement>(
				'.backstage-sidebar-item.active',
			) ||
			this.getSidebarNavItems()[0] ||
			this.container;
		if (activeTab) {
			activeTab.focus();
		}
	}

	public hasSaveAsCard(format: string): boolean {
		return this.getSaveAsFormats().some(
			(item) => item.action === 'saveas-' + format,
		);
	}

	// A format with a card opens its Save dialog; anything else shows the
	// Save As view. An app without that view has the formats in its Save
	// dialog. Answers whether the Save dialog opens.
	public saveAs(format?: string): boolean {
		const formats = this.getSaveAsFormats();
		const card = formats.find((item) => item.action === 'saveas-' + format);
		if (card) this.saveAsFormat(card);
		else if (!window.detect(window.features.saveAsFormatChooser)) {
			window.postMobileMessage('uno .uno:SaveAs');
			this.hide();
			return true;
		} else this.show('saveas');
		return !!card;
	}

	public hide(): boolean {
		if (!this.isVisible) {
			return false;
		}

		this.isVisible = false;
		this.closeAddTemplateDialog?.();
		$(this.container).addClass('hidden');
		this.showDocumentContainer();
		this.focusMap();
		this.fireMapEvent('backstagehide');

		this.map?.off('back', this.onBack);

		return true;
	}

	public toggle(): void {
		if (this.isVisible) {
			this.hide();
		} else {
			this.show();
		}
	}

	private hideDocumentContainer(): void {
		const container = document.getElementById('document-container');
		if (container) container.classList.add('hidden');
		$('.notebookbar-scroll-wrapper').addClass('hidden');
	}

	private showDocumentContainer(): void {
		const container = document.getElementById('document-container');
		if (container) container.classList.remove('hidden');
		$('.notebookbar-scroll-wrapper').removeClass('hidden');
	}

	private focusMap(): void {
		if (this.map && this.map.focus) {
			this.map.focus();
		}
	}

	private isDocumentModified(): boolean {
		return (
			this.map?.stateChangeHandler?.getItemValue('.uno:ModifiedStatus') ===
			'true'
		);
	}

	private updateSaveButtonState(): void {
		if (!this.saveTabElement) return;
		this.saveTabElement.classList.toggle(
			'disabled',
			!this.isDocumentModified(),
		);
	}

	private getSidebarNavItems(): HTMLElement[] {
		const sidebar = this.container.querySelector('.backstage-sidebar');
		if (!sidebar) return [];
		const items = Array.from(
			sidebar.querySelectorAll<HTMLElement>(
				'.backstage-sidebar-back, .backstage-sidebar-item:not(.separator):not(.disabled)',
			),
		);
		return items.filter((el) => el.offsetParent !== null);
	}

	// In the apps, the key that closes a window, Ctrl+W, or Cmd+W on macOS, closes the backstage of
	// a document and goes back to the document, as the back button does. The document and its
	// window stay. The starter screen has no document, so there the key closes the starter screen.
	// The page of the starter screen has no connection to the server, so the message goes straight
	// to the app. In CODA-M the Close menu item takes Cmd+W in the starter screen.
	private onCloseKeyDown(e: KeyboardEvent): void {
		if (!window.ThisIsAnApp || !this.isVisible) return;

		const isApple = window.detect(window.features.apple);
		const closeModifier = isApple ? e.metaKey : e.ctrlKey;
		const otherModifier =
			e.shiftKey || e.altKey || (isApple ? e.ctrlKey : e.metaKey);
		if (!closeModifier || otherModifier || e.key.toLowerCase() !== 'w') return;

		if (this.isStarterMode) {
			if (isApple) return;

			e.preventDefault();
			e.stopPropagation();
			window.postMobileMessage('uno .uno:CloseWin');
			return;
		}

		e.preventDefault();
		e.stopPropagation();
		this.hide();
	}

	private onKeyDown(e: KeyboardEvent): void {
		if (!this.isVisible) return;

		if (
			(this.map?.uiManager && this.map.uiManager.isAnyDialogOpen()) ||
			(this.map?.jsdialog && this.map.jsdialog.hasDialogOpened())
		) {
			return;
		}

		const activeEl = document.activeElement as HTMLElement;
		if (
			activeEl &&
			activeEl !== document.body &&
			!this.container.contains(activeEl)
		) {
			return;
		}

		const overlays = this.container.querySelectorAll<HTMLElement>(
			'.backstage-modal-overlay',
		);
		const modalOverlay = overlays[overlays.length - 1];
		if (modalOverlay) {
			if (e.key === 'Escape') {
				e.stopPropagation();
				e.preventDefault();
				const onDismiss = (modalOverlay as any).onDismiss;
				if (typeof onDismiss === 'function') {
					onDismiss();
				} else {
					const cancelBtn = modalOverlay.querySelector<HTMLElement>(
						'.backstage-modal-cancel',
					);
					if (cancelBtn) {
						cancelBtn.click();
					} else {
						modalOverlay.remove();
					}
				}
			}
			return;
		}

		if (e.key === 'Escape') {
			e.stopPropagation();
			e.preventDefault();
			if (!this.isStarterMode) {
				this.hide();
			}
			return;
		}

		const items = this.getSidebarNavItems();
		if (!items.length) return;

		const currentIndex = items.indexOf(activeEl);
		const sidebar = this.container.querySelector('.backstage-sidebar');
		const inSidebar =
			currentIndex !== -1 ||
			(sidebar && sidebar.contains(activeEl)) ||
			activeEl === this.container;

		const isTextInput =
			activeEl instanceof HTMLInputElement ||
			activeEl instanceof HTMLTextAreaElement ||
			activeEl.isContentEditable;

		if (e.key === 'ArrowDown' || (e.key === 'Tab' && !e.shiftKey)) {
			if (inSidebar) {
				e.stopPropagation();
				e.preventDefault();
				const nextIndex =
					currentIndex === -1 ? 0 : (currentIndex + 1) % items.length;
				items[nextIndex].focus();
				return;
			}
		} else if (e.key === 'ArrowUp' || (e.key === 'Tab' && e.shiftKey)) {
			if (inSidebar) {
				e.stopPropagation();
				e.preventDefault();
				const prevIndex =
					currentIndex <= 0 ? items.length - 1 : currentIndex - 1;
				items[prevIndex].focus();
				return;
			}
		} else if (e.key === 'Enter' || e.key === ' ') {
			if (currentIndex !== -1) {
				e.stopPropagation();
				e.preventDefault();
				items[currentIndex].click();
				return;
			}
		} else if (e.key === 'ArrowRight' && inSidebar) {
			const firstContentFocusable = this.contentArea.querySelector<HTMLElement>(
				'button:not([disabled]), input:not([disabled]), a[href], [tabindex="0"]',
			);
			if (firstContentFocusable) {
				e.stopPropagation();
				e.preventDefault();
				firstContentFocusable.focus();
				return;
			}
		} else if (
			e.key === 'ArrowLeft' &&
			!isTextInput &&
			this.contentArea.contains(activeEl)
		) {
			const activeTab =
				this.container.querySelector<HTMLElement>(
					'.backstage-sidebar-item.active',
				) || items[0];
			if (activeTab) {
				e.stopPropagation();
				e.preventDefault();
				activeTab.focus();
				return;
			}
		}
	}
}

window.L.Control.BackstageView = BackstageView;
