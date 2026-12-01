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
 * LinkUpdate - the one way the client reads anew what a document links to,
 * whatever it is. Every update the user asks for goes through here, and here
 * it goes the way its kind is read: linked slides from their source
 * presentation, which the server opens and has write the slides out, and the
 * chapter of a master document by the download of its file, which the server
 * gives the document to read.
 */

/* global app */

// What the user asks to read anew: a linked slide, section or presentation by
// the identifier of its link, every link to one source presentation by its
// persistent link, or a chapter of a master document by its path relative to
// the document.
type LinkUpdateTarget =
	| { kind: 'slides'; id: string }
	| { kind: 'source'; source: string }
	| { kind: 'chapter'; id: string };

class LinkUpdate {
	public static update(map: any, target: LinkUpdateTarget): void {
		switch (target.kind) {
			case 'slides':
				if (map.slideLinks) map.slideLinks.update(target.id);
				break;
			case 'source':
				if (map.slideLinks) map.slideLinks.updateSource(target.source);
				break;
			case 'chapter':
				app.socket.sendMessage(
					'linkedfile refresh id=' + encodeURIComponent(target.id),
				);
				break;
		}
	}

	// Reads anew everything the document links to: the slides of a
	// presentation, or the chapters of a text document, which a view that may
	// change the document reads once the server told it of any.
	public static updateAll(map: any): void {
		if (!map.isText()) {
			if (map.slideLinks) map.slideLinks.updateAll();
			return;
		}
		if (map.isEditMode() && (app.linkedFileStatus || []).length)
			app.socket.sendMessage('linkedfile refresh');
	}

	// Asks the storage again how the files the chapters of a text document
	// read are, without reading them.
	public static checkFiles(): void {
		app.socket.sendMessage('linkedfile check');
	}
}
