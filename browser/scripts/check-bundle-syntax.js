#!/usr/bin/env node
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

// Parse JS files at a fixed ECMAScript version to catch syntax newer than
// the minifier can handle. With --chromium=N, also fail on syntax that
// Chromium N cannot parse, for the system WebView of the Android app.
// Fails with file, line and column.

const fs = require('fs');
const acorn = require('acorn');

const ECMA_VERSION = 2022;

// Syntax within ES2022 that came to Chromium later, by AST node type
const CHROMIUM_SINCE = {
	StaticBlock: 94,
};

let chromium = 0;
const files = [];
for (const arg of process.argv.slice(2)) {
	const match = arg.match(/^--chromium=(\d+)$/);
	if (match) chromium = parseInt(match[1]);
	else files.push(arg);
}

if (files.length === 0) {
	console.error('Usage: check-bundle-syntax.js [--chromium=N] <file.js>...');
	process.exit(2);
}

// Find the first node of a type newer than the given Chromium
function findTooNew(ast) {
	const stack = [ast];
	while (stack.length > 0) {
		const node = stack.pop();
		const since = CHROMIUM_SINCE[node.type];
		if (since && since > chromium) return { node: node, since: since };
		for (const key in node) {
			const value = node[key];
			if (Array.isArray(value)) {
				for (const child of value)
					if (child && typeof child.type === 'string') stack.push(child);
			} else if (value && typeof value.type === 'string') {
				stack.push(value);
			}
		}
	}
	return null;
}

let failed = false;
for (const file of files) {
	let ast;
	try {
		ast = acorn.parse(fs.readFileSync(file, 'utf8'), {
			ecmaVersion: ECMA_VERSION,
			sourceType: 'script',
			locations: chromium > 0,
		});
	} catch (e) {
		console.error(
			`${file}: parse failed at line ${e.loc?.line}, column ${e.loc?.column}: ${e.message}`,
		);
		console.error(
			`A dep or hand-written JS uses syntax newer than ES${ECMA_VERSION}, which the minifier cannot parse. Check recent package.json updates.`,
		);
		failed = true;
		continue;
	}

	if (chromium > 0) {
		const tooNew = findTooNew(ast);
		if (tooNew) {
			const start = tooNew.node.loc.start;
			console.error(
				`${file}: line ${start.line}, column ${start.column}: ${tooNew.node.type} needs Chromium ${tooNew.since}, newer than the Chromium ${chromium} the Android app supports.`,
			);
			failed = true;
		}
	}
}

process.exit(failed ? 1 : 0);
