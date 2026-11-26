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
 * VideoBackgroundDialog offers no video, our sample videos and a video of the user's own, for the
 * background video of the master slide of the current slide.
 */

class VideoBackgroundDialog {
	private static readonly id = 'VideoBackgroundDialog';

	// Each sample is videobackgrounds/<name>.mp4, with its thumbnail at
	// images/videobackgrounds/<name>.png.
	private static getSamples(): Array<{ name: string; text: string }> {
		return [
			{ name: 'clouds-day', text: _('Clouds') },
			{ name: 'clouds-dusk', text: _('Clouds at dusk') },
			{ name: 'bokeh', text: _('Bokeh') },
		];
	}

	// The index of the sample that fileName, the file name of a background video in the document,
	// was made from, or -1. A sample goes in under its own file name. A server puts 16
	// hexadecimal digits and a hyphen before that name, and a name the document holds already
	// gets a number before the extension.
	private static sampleIndexOf(
		samples: Array<{ name: string; text: string }>,
		fileName: string,
	): number {
		return samples.findIndex((sample) =>
			new RegExp('^([0-9A-Fa-f]{16}-)?' + sample.name + '[0-9]*\\.mp4$').test(
				fileName,
			),
		);
	}

	public static show(): void {
		const uiManager = app.map.uiManager;
		const id = VideoBackgroundDialog.id;
		const dialogId = uiManager.generateModalId(id);
		const samplesId = id + '-samples';
		const ownId = id + '-own';
		const applyId = id + '-apply';
		const cancelId = id + '-cancel';
		const noneValue = 'none';
		const samples = VideoBackgroundDialog.getSamples();
		// The state is the file name of the background video, or "disabled" when there is none.
		const videoState = app.map['stateChangeHandler'].getItemValue(
			'.uno:RemoveVideoBackground',
		);
		const hasVideo =
			typeof videoState === 'string' && videoState !== 'disabled';
		const sampleIndex =
			hasVideo ? VideoBackgroundDialog.sampleIndexOf(samples, videoState) : -1;
		// The card of the background the document has now. A video of the user's own has no
		// card.
		let currentValue = '';
		if (!hasVideo) currentValue = noneValue;
		else if (sampleIndex >= 0) currentValue = samples[sampleIndex].name;
		let selectedValue = currentValue;

		const json = uiManager._modalDialogJSON(
			id,
			_('Background Video'),
			true,
			[
				{
					id: id + '-info',
					type: 'fixedtext',
					text: _('All slides that use this master slide get this video.'),
				},
				{
					id: samplesId,
					type: 'cardview',
					text: _('Background Video'),
					entries: [
						{
							value: noneValue,
							text: _('None'),
							checked: currentValue === noneValue,
						},
						...samples.map((sample) => ({
							value: sample.name,
							text: sample.text,
							image: app.LOUtil.getURL(
								'images/videobackgrounds/' + sample.name + '.png',
							),
							checked: currentValue === sample.name,
						})),
					],
				},
				{
					id: id + '-buttons',
					type: 'buttonbox',
					text: '',
					enabled: true,
					vertical: false,
					layoutstyle: 'end',
					children: [
						{
							id: ownId,
							type: 'pushbutton',
							text: _('Choose Your Own Video...'),
						},
						{ id: cancelId, type: 'pushbutton', text: _('Cancel') },
						{
							id: applyId,
							type: 'pushbutton',
							text: _('Apply'),
							has_default: true,
						},
					],
				},
			],
			currentValue ? samplesId + '-' + currentValue : applyId,
		);

		const apply = () => {
			uiManager.closeModal(dialogId);
			if (selectedValue === currentValue) return;
			if (selectedValue === noneValue)
				app.map.sendUnoCommand('.uno:RemoveVideoBackground');
			else VideoBackgroundDialog.insertSample(selectedValue);
		};

		uiManager.showModal(
			json,
			[
				{
					id: samplesId,
					type: 'change',
					func: (
						objectType: string,
						eventType: string,
						object: any,
						value: string,
					) => {
						selectedValue = value;
					},
				},
				{
					id: samplesId,
					type: 'activate',
					func: (
						objectType: string,
						eventType: string,
						object: any,
						value: string,
					) => {
						// A card applies only once the user has selected it.
						if (value === selectedValue) apply();
					},
				},
				{ id: applyId, func: apply },
				{
					id: ownId,
					func: () => {
						uiManager.closeModal(dialogId);
						app.LOUtil.openFilePicker('videobackground');
					},
				},
			],
			cancelId,
		);
	}

	// The sample goes in the same way as a video the user picks: the file is sent to the
	// document.
	private static async insertSample(name: string): Promise<void> {
		const fileName = name + '.mp4';
		try {
			const response = await fetch(
				app.LOUtil.getURL('videobackgrounds/' + fileName),
			);
			// WebKit answers a file: URL it has read with status 0.
			const isRead =
				response.ok ||
				(response.status === 0 && response.url.startsWith('file:'));
			if (!isRead) throw new Error(response.statusText);
			const blob = await response.blob();
			app.map.fire('videobackground', {
				file: new File([blob], fileName, { type: 'video/mp4' }),
			});
		} catch (error) {
			window.app.console.error(
				'VideoBackgroundDialog: cannot load ' + fileName + ': ' + error,
			);
		}
	}
}
