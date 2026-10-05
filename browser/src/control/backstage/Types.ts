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

/*
 * Shared types for the backstage view and its template files. With
 * tsconfig module: "none", these top-level interfaces are visible in any
 * .tsx file under browser/src/control/backstage/ without an import.
 */

interface BackstageTabConfig {
	id: string;
	label: string;
	type: 'view' | 'action' | 'separator';
	icon?: string;
	visible?: boolean;
	disabled?: boolean;
	tooltip?: string;
	viewType?: 'home' | 'templates' | 'info' | 'export' | 'open' | 'saveas';
	actionType?:
		| 'open'
		| 'save'
		| 'saveas'
		| 'print'
		| 'share'
		| 'repair'
		| 'properties'
		| 'history'
		| 'options'
		| 'about'
		| 'sign'
		| 'quit';
}

interface TemplateTypeMap {
	writer: 'writer';
	calc: 'calc';
	impress: 'impress';
	draw: 'draw';
}

type TemplateType = TemplateTypeMap[keyof TemplateTypeMap];

// The type of template shown in the New view, or 'all' for every type.
type TemplateFilter = 'all' | TemplateType;

interface TemplateData {
	id: string;
	name: string;
	type: TemplateType;
	path?: string;
	basename?: string;
	preview?: string;
	// Images to try in turn when the preview fails to load.
	previewFallbacks?: string[];
	featured?: boolean;
	searchText: string;
}

// A template that the user added, as the Qt app lists it.
interface UserTemplate {
	id: string;
	name: string;
	type: TemplateType;
	path: string;
	// A file URL of an image of the first page, when the template carries one.
	preview?: string;
}

// The stored templates of one cloud account.
interface AccountTemplates {
	// The id of the cloud account.
	account: string;
	templates: UserTemplate[];
}

// The templates of one cloud account, with the heading they stand under.
interface AccountTemplateSection {
	heading: string;
	templates: TemplateData[];
}

// A file that the user picked or dropped to add as a template. The type is empty for a file that
// is neither a template nor a document.
interface TemplateFileInfo {
	path: string;
	fileName: string;
	type: TemplateType | '';
	size: number;
}

interface TemplateManifestEntry {
	id?: string;
	name?: string;
	type?: string;
	category?: string;
	path: string;
	basename?: string | null;
	preview?: string | null;
	featured?: boolean;
}

interface TemplateManifest {
	templates?: TemplateManifestEntry[];
}

interface ExportFormatData {
	id: string;
	name: string;
	description: string;
}

interface ExportOptionItem {
	action: string;
	text: string;
	command?: string;
}

// todo: currently export as and downloadAs with pdf as not working, skipping for moment
interface ExportSections {
	exportAs: ExportOptionItem[];
	downloadAs: ExportOptionItem[];
}

/*
 * A cloud service identifier, in lower-case letters, digits and dashes:
 * 'other' for any server that speaks the protocol, otherwise one of the
 * services this build ships with or one a branding declares.
 */
type CloudProviderKind = string;

interface CloudProvider {
	id: string;
	kind: CloudProviderKind;
	name: string;
	url: string;
}

/*
 * BackstageSVGIcons is a generated map of the form 'icon_name' -> 'SVG content'.
 * It is created as generated JS directly, and bundled, so that things work
 * together. We need to do it this way, because it is very complicated to
 * combine a compiled TS with generated TS in out-of-tree builds.
 */
declare const BackstageSVGIcons: Record<string, string>;
