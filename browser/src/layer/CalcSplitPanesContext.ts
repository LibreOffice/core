// @ts-strict-ignore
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


namespace cool {

export class CalcSplitPanesContext extends SplitPanesContext {

	private _splitCell: Point;

	protected _setDefaults(): void {
		this._splitPos = new Point(0, 0);
		this._splitCell = new Point(0, 0);
	}

	public setSplitCol(splitCol: number): boolean {
		console.assert(typeof splitCol === 'number', 'invalid argument type');
		return this._splitCell.setX(splitCol);
	}

	public setSplitRow(splitRow: number): boolean {
		console.assert(typeof splitRow === 'number', 'invalid argument type');
		return this._splitCell.setY(splitRow);
	}

	/// Calculates the split position in (core-pixels) from the split-cell. The split-cell is the
	/// freeze index core reports, and the position only places the splitters on the screen.
	public setSplitPosFromCell(forceSplittersUpdate: boolean): void {
		if (this._docLayer.sheetGeometry.getPart() !== this._docLayer._selectedPart)
			return;
		var newSplitPos = this._docLayer.sheetGeometry.getCellRect(this._splitCell.x, this._splitCell.y).min;

		// setSplitPos limits the split position based on the screen size.
		this.setSplitPos(newSplitPos.x, newSplitPos.y, forceSplittersUpdate);
	}
}

}
