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

describe('ClassicTextCreateContext', function () {
	// The edit of a new text as the engine tells its look: one empty run, placed by its
	// alignment in a box 4535 twips wide, with 142 twips of room on each side.
	function editOfTheLook(align: string, x: number): any {
		return {
			kind: 'texteditoverlay',
			x: x,
			y: 71,
			transform: [1, 0, 0, 404, x, 71],
			primitives: [
				{
					type: 'textSimplePortion',
					text: '',
					align: align,
					matrix: [360, 0, 0, 360, x, 397],
					lineWidth: 4251,
					textAreaWidth: 4251,
				},
			],
		};
	}

	// The edit placed in a box 573 twips narrower than the look's, at 2160, 7561.
	function placed(edit: any): any {
		return (ClassicTextCreateContext as any).moved(edit, 2160, 7561, -573);
	}

	it('keeps an empty text that starts at the left at the left of a narrower box', function () {
		const run = placed(editOfTheLook('left', 142)).primitives[0];
		nodeassert.strictEqual(run.matrix[4], 2302);
		nodeassert.strictEqual(run.matrix[5], 7958);
		nodeassert.strictEqual(run.lineWidth, 3678);
	});

	it('keeps a centred empty text in the middle of a narrower box', function () {
		const run = placed(editOfTheLook('center', 2267.5)).primitives[0];
		nodeassert.strictEqual(run.matrix[4], 2267.5 + 2160 - 286.5);
	});

	it('keeps an empty text aligned to the right at the right of a narrower box', function () {
		const run = placed(editOfTheLook('right', 4393)).primitives[0];
		nodeassert.strictEqual(run.matrix[4], 4393 + 2160 - 573);
	});

	// A shape's text area grows with the shape, so its empty text is placed by the mapping alone,
	// whatever its alignment, also where it lies deep in the edit.
	it('places a centred empty text of a shape by the shift given alone', function () {
		const edit = editOfTheLook('center', 2267.5);
		edit.primitives = [
			{ type: 'textHierarchyBlock', children: edit.primitives },
		];
		const run = (ClassicTextCreateContext as any).moved(
			edit,
			2160,
			7561,
			-573,
			false,
		).primitives[0].children[0];
		nodeassert.strictEqual(run.matrix[4], 2267.5 + 2160);
		nodeassert.strictEqual(run.lineWidth, 3678);
	});

	it('leaves the look itself as it is', function () {
		const edit = editOfTheLook('center', 2267.5);
		placed(edit);
		nodeassert.strictEqual(edit.primitives[0].matrix[4], 2267.5);
		nodeassert.strictEqual(edit.x, 2267.5);
	});
});
