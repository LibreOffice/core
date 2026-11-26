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

/*
 * PageGridSettings - whether the grid of a slide or drawing page shows, and whether objects snap
 * to it. These are the two settings that .uno:GridVisible and .uno:GridUse switch.
 *
 * A page drawn into tiles keeps both in the engine, which reports them as the states of the two
 * commands. A page drawn from vector primitives keeps both as settings of the user, under
 * "<document type>.ShowGrid" and "<document type>.SnapToGrid", and the engine is not asked. Both
 * are off for a user who never switched them. The widgets read the states of the two commands
 * in either case, so the settings of the user are told to them as those states.
 */

class PageGridSettings {
	static readonly showCommand = '.uno:GridVisible';
	static readonly snapCommand = '.uno:GridUse';

	// The names of the settings of the user, by the command that switches each.
	private static readonly settingNames: { [command: string]: string } = {
		'.uno:GridVisible': 'ShowGrid',
		'.uno:GridUse': 'SnapToGrid',
	};

	private static followsTheSettingsFile = false;

	/// True while the grid shows on the page.
	static showsGrid(): boolean {
		return PageGridSettings.isOn(PageGridSettings.showCommand);
	}

	/// True while objects snap to the grid.
	static snapsToGrid(): boolean {
		return PageGridSettings.isOn(PageGridSettings.snapCommand);
	}

	/// True when the state of the command is kept here, so the state the engine sends for it is
	/// left aside.
	static givesTheState(commandName: string): boolean {
		return (
			PageGridSettings.keptHere() &&
			PageGridSettings.settingNames[commandName] !== undefined
		);
	}

	/// Switches the setting that the command names, when it is kept here. True when it was
	/// switched, false when the command is left to the engine.
	static toggle(command: string): boolean {
		if (!PageGridSettings.givesTheState(command)) return false;
		window.prefs.set(
			PageGridSettings.settingKey(command),
			String(!PageGridSettings.isOn(command)),
		);
		PageGridSettings.tell(command);
		return true;
	}

	/// Tells the widgets the settings kept here, as the states of the two commands. True when
	/// the settings are kept here, false when the engine reports them.
	static announce(): boolean {
		if (!PageGridSettings.keptHere()) return false;

		// The settings file of the user can arrive after the document, and its values replace
		// those read before it.
		if (!PageGridSettings.followsTheSettingsFile) {
			PageGridSettings.followsTheSettingsFile = true;
			window.addEventListener('browsersettingchanged', () =>
				PageGridSettings.announce(),
			);
		}

		PageGridSettings.tell(PageGridSettings.showCommand);
		PageGridSettings.tell(PageGridSettings.snapCommand);
		return true;
	}

	// The settings are kept here while the page is drawn from vector primitives.
	private static keptHere(): boolean {
		return RenderManager.drawsSlidesFromVectors();
	}

	private static isOn(command: string): boolean {
		if (PageGridSettings.keptHere())
			return window.prefs.getBoolean(
				PageGridSettings.settingKey(command),
				false,
			);
		return app.map.stateChangeHandler.getItemValue(command) === 'true';
	}

	private static settingKey(command: string): string {
		return app.map.getDocType() + '.' + PageGridSettings.settingNames[command];
	}

	private static tell(command: string): void {
		app.map.fire('commandstatechanged', {
			commandName: command,
			state: PageGridSettings.isOn(command) ? 'true' : 'false',
		});
	}
}
