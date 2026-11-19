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
/* global _ */

/*
 * One cloud service a branding offers. A branding declares its list in
 * branding.js, the same file that declares brandProductName, so the
 * services on offer come from the branding rather than from this tree.
 * The kind is a short identifier in lower-case letters, digits and
 * dashes. The label is the service name shown to the user, and is left
 * out when the kind reads well enough on its own.
 */
interface BrandCloudProvider {
	kind?: string;
	label?: string;
}

declare const brandCloudProviders: BrandCloudProvider[] | undefined;

/*
 * The cloud services the backstage Add-account dialog offers, and the
 * name and icon each one is drawn with.
 */
namespace BackstageCloudKinds {
	export interface CloudKindEntry {
		kind: CloudProviderKind;
		label: string;
		isBrand: boolean;
		logo?: string;
		logoDark?: string;
	}

	// Any server that speaks the protocol, whichever product runs it.
	const otherKind = 'other';

	// The provider file of each account that has one, in the order of the accounts.
	let providerFileByAccount = new Map<string, CloudProviderList.ProviderFile>();

	export function isValidKind(kind: unknown): boolean {
		return CloudProviderList.isValidKind(kind);
	}

	// The services on offer, in the order they are listed to the user. A branding that declares
	// a list is taken at its word, even when nothing in that list is usable: the downloaded
	// services appear only where no branding declared a list at all. Before the first download
	// the built-in services are on offer. Other comes last, and exactly once: a branding that
	// names it as well gets the translated entry, not two rows. The services that provider files
	// add follow the downloaded ones, and the first entry of a kind is the one that stays.
	export function list(): CloudKindEntry[] {
		const branded = brandedKinds();
		const offered =
			branded !== undefined ? branded : (
				appendUnlistedServerProviders(downloadedKinds())
			);
		return offered.concat([
			{ kind: otherKind, label: _('Other'), isBrand: false },
		]);
	}

	// Reads the provider files of the accounts. reply is a list of objects with the id of an
	// account and the text of its file. accountIds are the accounts that exist, and the files are
	// kept in their order.
	export function replaceProviderFiles(
		reply: unknown,
		accountIds: string[],
	): void {
		const entries = Array.isArray(reply) ? reply : [];
		providerFileByAccount = new Map();
		accountIds.forEach((accountId) => {
			const entry = entries.find(
				(candidate) =>
					candidate &&
					candidate.account === accountId &&
					typeof candidate.text === 'string',
			);
			if (!entry) return;
			const file = CloudProviderList.parseProviderFile(entry.text, (reason) =>
				warnAboutProviderFile(accountId, reason + ', so it is ignored'),
			);
			if (file) providerFileByAccount.set(accountId, file);
		});
		warnAboutLeftOutProviders();
	}

	// listed, followed by the providers that the provider files add. onLeftOut gets each provider
	// that is left out because an entry of its kind with another label or logo comes first.
	function appendUnlistedServerProviders(
		listed: CloudKindEntry[],
		onLeftOut?: (accountId: string, kind: CloudProviderKind) => void,
	): CloudKindEntry[] {
		const offered = listed.slice();
		providerFileByAccount.forEach((file, accountId) => {
			file.providers.forEach((provider) => {
				const candidate = kindEntryOf(provider);
				const listedEntry = offered.find(
					(entry) => entry.kind === candidate.kind,
				);
				if (!listedEntry) offered.push(candidate);
				else if (onLeftOut && !hasSameLabelAndLogos(listedEntry, candidate))
					onLeftOut(accountId, candidate.kind);
			});
		});
		return offered;
	}

	function hasSameLabelAndLogos(
		one: CloudKindEntry,
		other: CloudKindEntry,
	): boolean {
		return (
			one.label === other.label &&
			one.logo === other.logo &&
			one.logoDark === other.logoDark
		);
	}

	// Logs one warning for each provider of a provider file that is left out of the list.
	function warnAboutLeftOutProviders(): void {
		if (isBranded()) return;
		appendUnlistedServerProviders(downloadedKinds(), (accountId, kind) =>
			warnAboutProviderFile(
				accountId,
				'the list already has the kind ' +
					kind +
					', so that provider is ignored',
			),
		);
	}

	function warnAboutProviderFile(accountId: string, problem: string): void {
		window.app.console.warn(
			'Cloud provider file of account ' + accountId + ': ' + problem,
		);
	}

	// The service an account is drawn as. An account stored while another branding was in
	// place names a service that is no longer on offer, and is drawn as Other.
	export function offeredKind(kind: CloudProviderKind): CloudProviderKind {
		return find(kind) ? kind : otherKind;
	}

	// The kind the Add-account dialog starts on.
	export function defaultKind(): CloudProviderKind {
		return list()[0].kind;
	}

	// The name of a service. An account stored while another branding was in place names a
	// service that is no longer on offer, and reads as Other.
	export function label(kind: CloudProviderKind): string {
		const entry = find(kind);
		return entry ? entry.label : _('Other');
	}

	// Whether a branding declares its own list of services.
	export function isBranded(): boolean {
		return brandedKinds() !== undefined;
	}

	// Whether there is a list to check a kind against: one that a branding declares, or one that
	// was downloaded. Before the first download of a build without a branding list there is none.
	export function isListKnown(): boolean {
		return isBranded() || downloadedList() !== null;
	}

	// The icon of a service, with className added to its classes. A listed service shows its
	// logo, and a second logo for the dark theme when it has one. The bare backstage-cloud-icon
	// class draws the generic cloud, which a service that is no longer listed gets. A branded
	// service gets the classes that a branding stylesheet draws.
	export function icon(
		kind: CloudProviderKind,
		className: string,
	): HTMLElement {
		const classes = [className, 'backstage-cloud-icon'];
		const entry = find(kind);
		if (entry && entry.isBrand)
			classes.push(
				'backstage-cloud-icon-' + entry.kind,
				'backstage-cloud-brand-icon',
			);
		return iconElement(classes, entry);
	}

	// The icon of an account, with className added to its classes. An account whose provider file
	// sets a logo shows that logo, without the classes of a branding. Any other account shows the
	// icon of its kind.
	export function accountIcon(
		accountId: string,
		kind: CloudProviderKind,
		className: string,
	): HTMLElement {
		const file = providerFileByAccount.get(accountId);
		if (!file || !file.server) return icon(kind, className);
		return iconElement([className, 'backstage-cloud-icon'], file.server);
	}

	function iconElement(
		classes: string[],
		logos: { logo?: string; logoDark?: string } | undefined,
	): HTMLElement {
		const element = document.createElement('span');
		element.setAttribute('aria-hidden', 'true');
		if (logos && logos.logo) {
			classes.push('has-logo');
			element.appendChild(logoImage(logos.logo, ''));
			if (logos.logoDark)
				element.appendChild(
					logoImage(logos.logoDark, 'backstage-cloud-logo-dark'),
				);
		}
		element.className = classes.join(' ');
		return element;
	}

	function logoImage(source: string, className: string): HTMLImageElement {
		const image = document.createElement('img');
		image.setAttribute('src', source);
		image.setAttribute('alt', '');
		image.draggable = false;
		if (className) image.className = className;
		return image;
	}

	// Downloads the published list unless a branding declares its own. Resolves with true when
	// the list on offer changed.
	export function refreshList(): Promise<boolean> {
		if (isBranded()) return Promise.resolve(false);
		const storage = pageStorage();
		if (!storage) return Promise.resolve(false);
		return CloudProviderList.refresh(
			(url, init) => fetch(url, init),
			storage,
		).then((data) => {
			if (data !== null) warnAboutLeftOutProviders();
			return data !== null;
		});
	}

	// The storage of the page, or null where the browser refuses access to it.
	function pageStorage(): Storage | null {
		try {
			return localStorage;
		} catch (error) {
			return null;
		}
	}

	// The last downloaded list, or null when there is none.
	function downloadedList(): CloudProviderList.Data | null {
		const storage = pageStorage();
		return storage ? CloudProviderList.cached(storage) : null;
	}

	function downloadedKinds(): CloudKindEntry[] {
		const data =
			downloadedList() ||
			CloudProviderList.validate(CloudProviderList.builtInList);
		return data ? data.providers.map(kindEntryOf) : [];
	}

	function kindEntryOf(provider: CloudProviderList.Provider): CloudKindEntry {
		return {
			kind: provider.kind,
			label: provider.label,
			isBrand: false,
			logo: provider.logo,
			logoDark: provider.logoDark,
		};
	}

	function find(kind: CloudProviderKind): CloudKindEntry | undefined {
		return list().find((entry) => entry.kind === kind);
	}

	// The services a branding declares, or undefined where no branding declared a list. An
	// empty result means a branding declared a list that named no usable service.
	function brandedKinds(): CloudKindEntry[] | undefined {
		const declared =
			typeof brandCloudProviders !== 'undefined' ? brandCloudProviders : (
				undefined
			);
		if (!Array.isArray(declared)) return undefined;
		const entries: CloudKindEntry[] = [];
		declared.forEach((provider) => {
			if (!provider || !isValidKind(provider.kind)) return;
			if (provider.kind === otherKind) return;
			const named =
				typeof provider.label === 'string' && provider.label.length > 0;
			entries.push({
				kind: provider.kind,
				label: named ? provider.label : provider.kind,
				isBrand: true,
			});
		});
		return entries;
	}
}
