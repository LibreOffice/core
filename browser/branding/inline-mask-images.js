#!/usr/bin/env node
//
// Copyright the Collabora Office contributors.
//
// SPDX-License-Identifier: Apache-2.0
//
// Rewrite the mask images in a compiled branding CSS file to data URIs.
//
// The iOS app web view renders a mask image only when the image is inlined in the stylesheet.
// A mask that points at a file URL loads nothing there, and the element paints fully
// transparent. Background images render fine from file URLs, so only the mask properties are
// rewritten.
//
// Usage: node inline-mask-images.js <css-file> <images-dir>
//
// The images directory must already hold the per-theme svg files. Run this after the svg files
// referenced by the CSS have been copied next to it, so each mask picks up the icon that the
// theme actually ships.

'use strict';

const fs = require('fs');
const path = require('path');

const cssFile = process.argv[2];
const imagesDir = process.argv[3];

if (!cssFile || !imagesDir) {
    console.error('Usage: node inline-mask-images.js <css-file> <images-dir>');
    process.exit(1);
}

let inlined = 0;
const missing = [];

// The stylesheet is scanned in one pass. A comment is matched as a whole and kept as it is, so
// only declarations in style rules are rewritten. A mask declaration runs from the property name
// up to the ';', '{' or '}' that ends its value, which keeps the match inside a single
// declaration even when a selector ends in the word mask. The declaration is matched wherever it
// appears in the file, so the rewrite covers both expanded and compressed stylesheet output.
const css = fs.readFileSync(cssFile, 'utf8');
const rewritten = css.replace(
    /\/\*[\s\S]*?\*\/|(?<![\w-])((?:-webkit-)?mask(?:-image)?\s*:[^;{}]*)/g,
    (match, declaration) => declaration === undefined ? match :
    declaration.replace(/url\((["']?)images\/([^)"']+\.svg)\1\)/g, (match, quote, name) => {
        let svg;
        try {
            svg = fs.readFileSync(path.join(imagesDir, name), 'utf8');
        } catch {
            missing.push(name);
            return match;
        }
        inlined++;
        return 'url("data:image/svg+xml,' + encodeURIComponent(svg) + '")';
    }));

if (inlined > 0) {
    fs.writeFileSync(cssFile, rewritten);
}
console.log(path.basename(cssFile) + ': ' + inlined + ' mask image(s) inlined');
for (const name of missing) {
    console.error(path.basename(cssFile) + ': mask image images/' + name +
        ' not found in ' + imagesDir);
}
process.exit(missing.length > 0 ? 1 : 0);
