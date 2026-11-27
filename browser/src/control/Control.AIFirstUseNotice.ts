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
/* global _ app JSDialog */

/*
 * Control.AIFirstUseNotice - the notice a user gets the first time they start the AI Assistant.
 * It says that the assistant is an AI system, what is sent to it, how it and its answers are
 * marked, and how the AI model in use is rated. The request that opened the notice goes ahead
 * only when the user selects Continue. The user's acknowledgement is stored with the version of
 * the notice, so a later version of the notice is shown again.
 */

declare var JSDialog: any;

namespace cool {
	interface AIFirstUseRequest {
		onContinue: () => void;
		onCancel?: () => void;
	}

	export class AIFirstUseNotice {
		// The version of the notice text. A user who acknowledged a lower version sees the
		// notice again.
		private static readonly version = 1;
		private static readonly preference = 'aichat.firstUseNotice';
		private static readonly modalId = 'ai-first-use-notice';

		// The request that opened the notice, while the notice is open. Null otherwise.
		private request: AIFirstUseRequest | null = null;

		// True when the notice comes before the next use of the AI Assistant.
		isDue(): boolean {
			if (window.aiFirstUseNotice === false) return false;
			const acknowledged = parseInt(
				window.prefs.get(AIFirstUseNotice.preference, '0'),
				10,
			);
			return !(acknowledged >= AIFirstUseNotice.version);
		}

		// Shows the notice. Continue stores the acknowledgement and runs onContinue.
		// Cancel, Escape, the close button and a click outside the notice run onCancel and
		// store nothing. Turn Off AI Assistant stores the acknowledgement, turns the AI
		// Assistant off and runs onCancel, with the focus on the document. Otherwise the
		// focus goes back to where it was before the notice. Each callback runs after the
		// notice has closed and the focus has moved, so a callback can move the focus on.
		// The notice offers Turn Off AI Assistant only when the page has the AI Assistant
		// tab, because the tab holds the button that turns it on again.
		ask(onContinue: () => void, onCancel?: () => void): void {
			// A notice closed without its close callback, as closing every dialog can
			// do, leaves a request that is no longer on screen. That request is
			// cancelled.
			if (this.request && !this.isOpen()) this.cancel();

			// One notice is open at a time. A second request while it is open is
			// cancelled.
			if (this.request) {
				if (onCancel) onCancel();
				return;
			}

			this.request = { onContinue: onContinue, onCancel: onCancel };

			const uiManager = app.map.uiManager;
			const canTurnOff = uiManager.isAIAssistantTabOffered();
			const json = uiManager._modalDialogJSON(
				AIFirstUseNotice.modalId,
				_('Using AI for the First Time'),
				true,
				this.buildWidgets(canTurnOff),
				'ai-first-use-notice-continue-button',
			);
			uiManager.showModal(json, [
				{
					id: 'ai-first-use-notice-continue',
					type: 'click',
					func: () => this.proceed(),
				},
				{
					id: 'ai-first-use-notice-cancel',
					type: 'click',
					func: () => this.cancel(),
				},
				{
					id: 'ai-first-use-notice-turn-off',
					type: 'click',
					func: () => this.turnOff(),
				},
				// Escape, the close button of the title bar and a click on the
				// overlay.
				{ id: '__POPOVER__', type: 'close', func: () => this.cancel() },
			]);

			// The text is read with the title when the notice opens. This task runs
			// after the one that attaches the notice to the page.
			const dialogId = AIFirstUseNotice.dialogId();
			const describedBy = this.describingIds(canTurnOff).join(' ');
			app.layoutingService.appendLayoutingTask(() => {
				const form = document.getElementById(dialogId)?.querySelector('form');
				if (form) form.setAttribute('aria-describedby', describedBy);
			});
		}

		private static dialogId(): string {
			return JSDialog.generateModalId(AIFirstUseNotice.modalId);
		}

		private isOpen(): boolean {
			const jsdialog = app.map.jsdialog;
			return !!jsdialog && !!jsdialog.dialogs[AIFirstUseNotice.dialogId()];
		}

		// Closes the notice and hands back the request it was opened for, or null when
		// there is none. With focusHandled, the focus stays where the caller puts it.
		private close(focusHandled: boolean): AIFirstUseRequest | null {
			const request = this.request;
			this.request = null;
			app.map.uiManager.closeModal(AIFirstUseNotice.dialogId(), focusHandled);
			return request;
		}

		private proceed(): void {
			const request = this.close(false);
			if (!request) return;
			this.remember();
			app.layoutingService.appendLayoutingTask(request.onContinue);
		}

		private cancel(focusHandled: boolean = false): void {
			const request = this.close(focusHandled);
			if (request && request.onCancel)
				app.layoutingService.appendLayoutingTask(request.onCancel);
		}

		// The notice counts as read, the request is cancelled and the AI Assistant is
		// turned off. The focus goes to the document.
		private turnOff(): void {
			if (!this.request) return;
			this.remember();
			this.cancel(true);
			app.map.uiManager.setAIAssistantTurnedOff(true);
		}

		private remember(): void {
			window.prefs.set(
				AIFirstUseNotice.preference,
				String(AIFirstUseNotice.version),
			);
			// The setting goes to the server at once, so the next document the user
			// opens has it already.
			window.prefs.sendPendingBrowserSettingsUpdate();
		}

		// The ids of the paragraphs of the notice, in the order they are shown. canTurnOff is
		// true when the notice offers Turn Off AI Assistant.
		private describingIds(canTurnOff: boolean): string[] {
			const ids = [
				'ai-first-use-notice-intro',
				'ai-first-use-notice-data',
				'ai-first-use-notice-marking',
			];
			if (window.aiEthicalRatingMessage !== false)
				ids.push(
					'ai-first-use-notice-rating',
					...AIFirstUseNotice.ratings().map((rating) => rating.id),
				);
			if (canTurnOff) ids.push('ai-first-use-notice-turn-off-text');
			return ids;
		}

		// The colors of the rating dot of the AI Assistant, each with what it means. The
		// letters are the ratings the server gives.
		private static ratings(): { id: string; letter: string; text: string }[] {
			return [
				{
					id: 'ai-first-use-notice-rating-a',
					letter: 'A',
					// TRANSLATORS: {0} is the name of the rating, such as Best
					text: _('Green ({0}): an open model on a self-hosted server'),
				},
				{
					id: 'ai-first-use-notice-rating-b',
					letter: 'B',
					// TRANSLATORS: {0} is the name of the rating, such as Good
					text: _('Orange ({0}): an open model from an online service'),
				},
				{
					id: 'ai-first-use-notice-rating-c',
					letter: 'C',
					// TRANSLATORS: {0} is the name of the rating, such as Poor
					text: _('Red ({0}): a closed model'),
				},
				{
					id: 'ai-first-use-notice-rating-u',
					letter: 'U',
					// TRANSLATORS: {0} is the name of the rating, such as
					// Unknown
					text: _('Gray ({0}): the model is not known'),
				},
			];
		}

		// canTurnOff is true when the notice offers Turn Off AI Assistant.
		private buildWidgets(canTurnOff: boolean): WidgetJSON[] {
			const model = app.map.aiModelName || '';
			const sentToModel = _(
				// TRANSLATORS: {0} is the name of the AI model, such as llama3.1
				'What you type and the content you select are sent to the AI model {0}.',
			);
			const sentTo =
				model ?
					sentToModel.replace('{0}', model)
				:	_('What you type and the content you select are sent to an AI model.');

			const widgets: WidgetJSON[] = [
				{
					id: 'ai-first-use-notice-intro',
					type: 'fixedtext',
					text: [
						_(
							'You are about to use an artificial intelligence (AI) feature for the first time.',
						),
						_('The AI Assistant is an AI system, not a person.'),
					].join(' '),
				} as TextWidget,
				{
					id: 'ai-first-use-notice-data',
					type: 'fixedtext',
					text: [
						sentTo,
						_('Its answers can be wrong, so check them before you use them.'),
					].join(' '),
				} as TextWidget,
				{
					id: 'ai-first-use-notice-marking-row',
					type: 'container',
					vertical: false,
					children: [
						// The sentence beside it names the icon, so the
						// image has no text.
						{
							id: 'ai-first-use-notice-icon',
							type: 'image',
							image: app.LOUtil.getImageURL('lc_aichat_sparkle.svg'),
							text: '',
						} as ImageWidgetJSON,
						{
							id: 'ai-first-use-notice-marking',
							type: 'fixedtext',
							text: _(
								'The AI Assistant and every answer it writes are marked with a sparkle icon.',
							),
						} as TextWidget,
					],
				} as ContainerWidgetJSON,
			];

			if (window.aiEthicalRatingMessage !== false)
				widgets.push(
					{
						id: 'ai-first-use-notice-rating',
						type: 'fixedtext',
						text: _(
							'In the AI Assistant, a colored dot rates the AI model in use:',
						),
					} as TextWidget,
					{
						id: 'ai-first-use-notice-ratings',
						type: 'container',
						vertical: true,
						children: AIFirstUseNotice.ratings().map(
							(rating) =>
								({
									id: rating.id,
									type: 'fixedtext',
									text: rating.text.replace(
										'{0}',
										AIChatSidebar.ratingLabel(rating.letter),
									),
								}) as TextWidget,
						),
					} as ContainerWidgetJSON,
				);

			const buttons: PushButtonWidget[] = [];
			if (canTurnOff) {
				widgets.push({
					id: 'ai-first-use-notice-turn-off-text',
					type: 'fixedtext',
					text: [
						_('If you do not want to use AI, select Turn Off AI Assistant.'),
						_('You can turn it on again at any time in the AI Assistant tab.'),
					].join(' '),
				} as TextWidget);
				buttons.push({
					id: 'ai-first-use-notice-turn-off',
					type: 'pushbutton',
					text: _('Turn Off AI Assistant'),
				} as PushButtonWidget);
			}

			buttons.push(
				{
					id: 'ai-first-use-notice-cancel',
					type: 'pushbutton',
					text: _('Cancel'),
				} as PushButtonWidget,
				{
					id: 'ai-first-use-notice-continue',
					type: 'pushbutton',
					text: _('Continue'),
					has_default: true,
				} as PushButtonWidget,
			);

			widgets.push({
				id: 'ai-first-use-notice-buttons',
				type: 'buttonbox',
				layoutstyle: 'end',
				children: buttons,
			} as ButtonBoxWidget);

			return widgets;
		}
	}
}

JSDialog.AIFirstUseNotice = new cool.AIFirstUseNotice();
