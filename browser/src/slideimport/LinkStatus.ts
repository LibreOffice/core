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
 * LinkStatus - how a file this document links to is, as the storage said, and
 * what the user is shown of it. The sources of linked slides and the chapters
 * of a master document are both files on the storage, the server reports both
 * in the same states, and the user sees both the same way.
 */

/* global _ */

interface LinkStatusBadge {
	// The kind of the badge, which the style sheet draws.
	kind: string;
	// What the badge says.
	label: string;
}

// How a file a text document links to is, as the server says in the files of
// remotelinks:, by its path relative to the document.
interface LinkedFileStatus {
	id: string;
	// available, moved, missing, noaccess, failed or notchecked.
	state: string;
	// When the file was last modified as the document read it, and as the
	// storage says now; empty when not known.
	sourceModifiedTime: string;
	lastModifiedTime: string;
	persistentLink: string;
	// Where a moved file is now, relative to the document.
	newPath?: string;
	// The names of the sections that show the file.
	sections?: Array<string>;
}

class LinkStatus {
	// A time the storage gave or a document kept, as milliseconds since the
	// epoch, or NaN for one that is not an ISO 8601 time. Storages give times
	// down to the second, the millisecond or the microsecond; a time is read to
	// the millisecond, so the same moment given in two precisions is the same.
	public static parseTime(time: string): number {
		const parts =
			/^(\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2})(?:\.(\d+))?(Z|[+-]\d{2}:?\d{2})?$/.exec(
				time || '',
			);
		if (!parts) return NaN;
		const fraction = ((parts[2] || '') + '000').substring(0, 3);
		// A zone written without a colon gets one, which every browser reads.
		let zone = parts[3] || 'Z';
		if (zone.length === 5)
			zone = zone.substring(0, 3) + ':' + zone.substring(3);
		return Date.parse(parts[1] + '.' + fraction + zone);
	}

	// Whether a time is given to the second only.
	private static isWholeSeconds(time: string): boolean {
		return /T\d{2}:\d{2}:\d{2}(Z|[+-]|$)/.test(time);
	}

	// Whether two times name the same moment. When one of them is given to the
	// second only, they are compared to the second.
	public static sameTime(a: string, b: string): boolean {
		if (a === b) return true;
		let timeA = LinkStatus.parseTime(a);
		let timeB = LinkStatus.parseTime(b);
		if (LinkStatus.isWholeSeconds(a) || LinkStatus.isWholeSeconds(b)) {
			timeA = Math.floor(timeA / 1000);
			timeB = Math.floor(timeB / 1000);
		}
		return !isNaN(timeA) && timeA === timeB;
	}

	// Whether a file changed since it was read: when it was last modified as
	// it was read and as the storage says now are both known, and differ.
	public static isOutdated(readTime: string, currentTime: string): boolean {
		return (
			!!readTime && !!currentTime && !LinkStatus.sameTime(readTime, currentTime)
		);
	}

	// Whether a file in the given state can be read: the storage named it, this
	// view holds a token for it, and reading it has not failed. A source the
	// server closed after a time without use is idle, and a subscription to it
	// loads it again, so it can be read.
	public static isReadable(state: string): boolean {
		return (
			state !== '' &&
			state !== 'noaccess' &&
			state !== 'missing' &&
			state !== 'failed'
		);
	}

	// The badge of a file that cannot be read, or null for any other. Red is
	// kept for these.
	public static problemBadge(state: string): LinkStatusBadge | null {
		if (state === 'missing') return { kind: 'missing', label: _('Missing') };
		if (state === 'noaccess') return { kind: 'missing', label: _('No access') };
		if (state === 'failed')
			return { kind: 'missing', label: _('Could not open') };
		return null;
	}
}
