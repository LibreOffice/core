/* -*- js-indent-level: 8; fill-column: 100 -*- */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

describe('JSDialogModelState', function () {
	// A notebookbar model with one checkbox inside a container.
	function notebookbarModel(): JSDialogModelState {
		const model = new JSDialogModelState('notebookbar');
		model.fullUpdate({
			id: '-2',
			jsontype: 'notebookbar',
			type: 'notebookbar',
			children: [
				{
					id: 'options',
					type: 'container',
					children: [
						{ id: 'present-to-all', type: 'checkbox', text: 'Present to All' },
					],
				},
			],
		} as any);
		return model;
	}

	function act(model: JSDialogModelState, actionType: string) {
		model.widgetAction({
			data: { control_id: 'present-to-all', action_type: actionType },
		} as any);
	}

	// The checkbox as the notebookbar is built again from the model.
	function rebuiltCheckbox(model: JSDialogModelState): any {
		return model.getSnapshot().children[0].children[0];
	}

	it('a widget disabled by an action stays disabled when the notebookbar is built again', function () {
		const model = notebookbarModel();
		nodeassert.notStrictEqual(rebuiltCheckbox(model).enabled, false);

		act(model, 'disable');
		nodeassert.strictEqual(rebuiltCheckbox(model).enabled, false);

		act(model, 'enable');
		nodeassert.strictEqual(rebuiltCheckbox(model).enabled, true);
	});
});
