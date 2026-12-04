/*
 * Copyright the Collabora Online contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

interface WebkitMessageHandlers {
	lok: {
		postMessage: (msg: string) => void;
	};
	error: {
		postMessage: (msg: string) => void;
	};
	debug: {
		postMessage: (msg: string) => void;
	};
}

interface Window {
	webkit: {
		messageHandlers: WebkitMessageHandlers;
	};
}
