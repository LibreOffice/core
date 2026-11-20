/* -*- js-indent-level: 2 -*- */
/*
 * Copyright the Collabora Online contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

/**
 * The message handler used for the Android native parts, as defined in LOActivity.java
 */
interface COOLMessageHandler {
	postMobileMessage: (message: string) => void;
	postMobileError: (message: string) => void;
	postMobileDebug: (message: string) => void;
	isChromeOS: () => boolean;
	hasHardwareKeyboard: () => boolean;
}

interface Window {
	COOLMessageHandler?: COOLMessageHandler;
}
