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
/* global _ */

/*
 * The "closed unexpectedly" prompt of the Windows app. When the app crashed, it wrote a minidump;
 * on the next start the first window asks the app whether there is one and offers to send it to
 * the crash report server or to save a copy for the support. The Store package is never asked:
 * its crashes go to Partner Center through Windows Error Reporting.
 */

namespace CrashReportPrompt {
	let asked = false;

	function nativeCall(message: string): Promise<any> {
		return (window as any).postMobileCall(message);
	}

	export function check(map: any): void {
		if (asked || !window.ThisIsTheWindowsApp || !(window as any).postMobileCall)
			return;
		asked = true;
		nativeCall('crashReportStatus').then((status: any) => {
			if (status && status.pending) show(map, status);
		});
	}

	function show(map: any, status: any): void {
		const uiManager = map.uiManager;
		const id = 'crash-report';
		const dialogId = uiManager.generateModalId(id);
		const closeId = 'crash-report-close';
		let dontAsk = false;

		const productName = (window as any).brandProductName || 'Collabora Office';

		const finish = () => {
			window.postMobileMessage('crashReportDone' + (dontAsk ? ' dontask' : ''));
		};

		const happened = _('The app closed unexpectedly on %1.').replace(
			'%1',
			status.time,
		);
		const advice =
			status.canSend ?
				_(
					'A crash report was saved. You can help to fix the problem by sending it to the developers, or save a copy and give it to your support contact.',
				)
			:	_(
					'A crash report was saved. You can help to fix the problem by saving a copy and giving it to your support contact.',
				);

		const json = uiManager._modalDialogJSON(
			id,
			_('%1 closed unexpectedly').replace('%1', productName),
			true,
			[
				{
					// one text: two would stand on one line
					id: 'crash-report-message',
					type: 'fixedtext',
					text: happened + ' ' + advice,
				},
				{
					id: 'crash-report-dontask',
					type: 'checkbox',
					text: _('Do not ask again'),
					checked: false,
				},
				{
					id: '',
					type: 'buttonbox',
					text: '',
					enabled: true,
					vertical: false,
					layoutstyle: 'end',
					children: [
						{ id: closeId, type: 'pushbutton', text: _("Don't Send") },
						{
							id: 'crash-report-save',
							type: 'pushbutton',
							text: _('Save a Copy...'),
						},
						status.canSend ?
							{
								id: 'crash-report-send',
								type: 'pushbutton',
								text: _('Send'),
								has_default: true,
							}
						:	{ type: 'container' },
					],
				},
			],
			status.canSend ? 'crash-report-send' : 'crash-report-save',
		);

		uiManager.showModal(
			json,
			[
				{
					id: 'crash-report-dontask',
					type: 'change',
					func: (objectType: any, eventType: any, object: any, data: any) => {
						dontAsk = !!data;
					},
				},
				// closing the dialog itself is done by showModal for this id
				{ id: closeId, func: finish },
				{
					id: 'crash-report-save',
					func: () => {
						nativeCall('crashReportSave').then((path: string) => {
							if (!path) return; // cancelled: the prompt stays
							uiManager.closeModal(dialogId);
							finish();
							uiManager.showInfoModal(
								'crash-report-saved',
								_('Crash report saved'),
								_('The crash report was saved to %1.').replace('%1', path),
								null,
								_('OK'),
							);
						});
					},
				},
				{
					id: 'crash-report-send',
					func: () => {
						uiManager.closeModal(dialogId);
						nativeCall('crashReportSend').then((reply: any) => {
							finish();
							if (reply && reply.sent)
								uiManager.showInfoModal(
									'crash-report-sent',
									_('Crash report sent'),
									_(
										'Thank you. If you contact your support about this crash, give them this crash ID:',
									),
									reply.result,
									_('OK'),
								);
							else
								uiManager.showInfoModal(
									'crash-report-failed',
									_('Crash report not sent'),
									reply ? reply.result : '',
									null,
									_('OK'),
								);
						});
					},
				},
			],
			closeId,
		);
	}
}
