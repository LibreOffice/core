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

describe('The notice before the first use of the AI Assistant', function () {
	// Each step of a test waits up to 5 s, so a step that fails says what it waited for.
	this.timeout(20000);
	// The tests share one page, and each test puts the page back as it found it.
	let page: DocumentPage;
	// The number of messages the page had sent when the test started.
	let sentBefore: number;
	// The timer that answers the requests for the selected text, while one runs.
	let selectionAnswers: any = null;

	before(async function () {
		this.timeout(60000);
		page = await openDocumentPage(this, 'text');
		page.serverSays('perm: edit');
		await page.waitFor(() => page.map.isEditMode(), 'edit mode');
		page.skipNotebookbarKeyboardHintsScan();
		// The page has no server address, and says so in a dialog. Actions do not run while
		// a dialog is open.
		page.map.uiManager.closeModal(
			page.window.JSDialog.generateModalId('empty-host-url-modal'),
		);
		await page.waitFor(() => page.window.app.dispatcher, 'the dispatcher');
		await resetPage();
		nodeassert.deepEqual(
			page.errors.splice(0),
			[],
			'the page loads without errors',
		);
	});

	after(function () {
		page?.close();
	});

	beforeEach(function () {
		sentBefore = page.sent.length;
	});

	afterEach(async function () {
		await resetPage();
		nodeassert.deepEqual(
			page.errors.splice(0),
			[],
			'the page reported no errors',
		);
	});

	// Puts the page back in the state a test starts from: a provider is configured, the
	// preferences of the AI Assistant are empty, the server settings have their defaults,
	// no text is selected, no dialog is open and the AI Assistant is closed and empty.
	async function resetPage(): Promise<void> {
		if (selectionAnswers !== null) page.window.clearInterval(selectionAnswers);
		selectionAnswers = null;
		page.map.jsdialog.closeAll();
		const sidebar = page.window.JSDialog.AIChatSidebar;
		if (sidebar) {
			sidebar.clearConversation();
			if (sidebar.isVisible()) sidebar.hide();
		}
		page.serverSays('textselection: ');
		page.window.prefs.remove('aichat.firstUseNotice');
		page.window.prefs.remove('aichat.turnedOff');
		page.window.aiFirstUseNotice = true;
		// The page has no value for the server settings, so this one takes the server's
		// default.
		page.window.aiEthicalRatingMessage = true;
		configureAI(true);
		await page.waitFor(() => page.map.isAIConfigured, 'AI to be configured');
		page.map.uiManager.notebookbar.impl.refreshIfChanged();
		await page.waitFor(
			() => !page.map.jsdialog.hasDialogOpened(),
			'no dialog to be open',
		);
		await settle();
	}

	// The server's answer to a change of the AI settings: a provider is configured or not.
	function configureAI(configured: boolean): void {
		page.serverSays(
			'viewsetting: ' +
				JSON.stringify({
					aiConfigured: configured,
					aiModelName: 'test-model',
					aiEthicalRating: 'A',
				}),
		);
	}

	function element(id: string): any {
		return page.window.document.getElementById(id);
	}

	function noticeId(): string {
		return page.window.JSDialog.generateModalId('ai-first-use-notice');
	}

	function noticeIsOpen(): boolean {
		return !!element(noticeId());
	}

	// Resolves once the notice is on the page with its buttons, and its text has been given to
	// the dialog as its description.
	async function waitForNotice(): Promise<void> {
		await page.waitFor(
			() =>
				element('ai-first-use-notice-continue-button') &&
				element(noticeId())
					.querySelector('form')
					.hasAttribute('aria-describedby'),
			'the notice',
		);
	}

	async function waitForNoticeToClose(): Promise<void> {
		await page.waitFor(
			() => !noticeIsOpen() && !page.map.jsdialog.hasDialogOpened(),
			'the notice to close',
		);
	}

	function sidebarIsOpen(): boolean {
		const sidebar = page.window.JSDialog.AIChatSidebar;
		return !!sidebar && sidebar.isVisible();
	}

	// The acknowledgement of the notice as the browser stores it, or null when there is none.
	function acknowledgement(): string | null {
		return page.window.localStorage.getItem('aichat.firstUseNotice');
	}

	function dispatch(action: string): void {
		page.window.app.dispatcher.dispatch(action);
	}

	// The AI requests the page has sent since the test started.
	function requestsSent(): string[] {
		return page.sent
			.slice(sentBefore)
			.filter((message) => message.startsWith('aichat: '));
	}

	// Lets every layouting task that is queued now run.
	async function settle(): Promise<void> {
		const service = page.window.app.layoutingService;
		await page.waitFor(
			() => !service.hasTasksPending(),
			'the layout to settle',
		);
	}

	// Opens the AI Assistant, types text in its input and sends it.
	async function openAndSend(text: string): Promise<void> {
		page.window.JSDialog.getAIChatSidebar().show();
		const input = await page.waitFor(
			() => page.window.document.querySelector('#aichat-input.ui-textarea'),
			'the AI chat input',
		);
		input.value = text;
		for (const type of ['input', 'change'])
			input.dispatchEvent(new page.window.Event(type, { bubbles: true }));
		const send = await page.waitFor(
			() =>
				page.window.document.querySelector(
					'#aichat-send-btn button:not([disabled])',
				),
			'send to be enabled',
		);
		send.click();
	}

	// Each way of leaving the notice without continuing.
	const cancelWays: { name: string; leave: () => void }[] = [
		{
			name: 'Cancel',
			leave: () => element('ai-first-use-notice-cancel-button').click(),
		},
		{
			name: 'Escape',
			leave: () =>
				element('ai-first-use-notice-continue-button').dispatchEvent(
					new page.window.KeyboardEvent('keydown', {
						key: 'Escape',
						keyCode: 27,
						bubbles: true,
					}),
				),
		},
		{
			name: 'the close button of the title bar',
			leave: () =>
				element(noticeId()).querySelector('.ui-dialog-titlebar-close').click(),
		},
		{
			name: 'a click outside the notice',
			leave: () => element(noticeId() + '-overlay').click(),
		},
	];

	it('the first start of the AI Assistant shows the notice and leaves the AI Assistant closed', async function () {
		dispatch('aichat');
		await waitForNotice();

		nodeassert.ok(!sidebarIsOpen(), 'the AI Assistant is still closed');
	});

	it('Continue opens the AI Assistant, and the next start does not show the notice', async function () {
		dispatch('aichat');
		await waitForNotice();

		element('ai-first-use-notice-continue-button').click();
		await waitForNoticeToClose();
		await page.waitFor(() => sidebarIsOpen(), 'the AI Assistant to open');
		nodeassert.strictEqual(acknowledgement(), '1');

		dispatch('aichat');
		nodeassert.ok(!sidebarIsOpen(), 'the AI Assistant closes');
		dispatch('aichat');
		await settle();
		nodeassert.ok(sidebarIsOpen(), 'the AI Assistant opens again');
		nodeassert.ok(!noticeIsOpen(), 'without the notice');
	});

	for (const way of cancelWays) {
		it(
			way.name +
				' closes the notice, opens nothing and remembers nothing, so the next start asks again',
			async function () {
				dispatch('aichat');
				await waitForNotice();

				way.leave();
				await waitForNoticeToClose();
				await settle();
				nodeassert.ok(!sidebarIsOpen(), 'the AI Assistant is still closed');
				nodeassert.strictEqual(acknowledgement(), null);

				dispatch('aichat');
				await waitForNotice();
			},
		);
	}

	it('Continue has the focus, and Cancel gives it back to the AI Assistant button', async function () {
		const button = await page.waitFor(
			() =>
				page.window.document.querySelector('#aiassistant-open-sidebar button'),
			'the AI Assistant button',
		);
		button.focus();
		nodeassert.strictEqual(page.window.document.activeElement, button);
		dispatch('aichat');
		await waitForNotice();
		await page.waitFor(
			() =>
				page.window.document.activeElement ===
				element('ai-first-use-notice-continue-button'),
			'Continue to have the focus',
		);

		element('ai-first-use-notice-cancel-button').click();
		await waitForNoticeToClose();
		await page.waitFor(
			() => page.window.document.activeElement === button,
			'the focus to go back',
		);
	});

	describe('a quick action on a selection', function () {
		// Selects some text, and answers each request for it as markdown with that text.
		// The page asks for the selection in other formats too, for the clipboard, and
		// those requests stay unanswered.
		function selectText(): void {
			page.serverSays('textselection: 1000, 1000, 2000, 300');
			let seen = page.sent.length;
			selectionAnswers = page.window.setInterval(() => {
				const asked = page.sent
					.slice(seen)
					.some((message) =>
						message.startsWith('gettextselection mimetype=text/markdown'),
					);
				seen = page.sent.length;
				if (asked) page.serverSays('textselectioncontent: Some selected text');
			}, 10);
		}

		it('Continue sends the request', async function () {
			selectText();
			dispatch('aichatquick-shorten');
			await waitForNotice();
			nodeassert.deepEqual(
				requestsSent(),
				[],
				'nothing is sent before Continue',
			);

			element('ai-first-use-notice-continue-button').click();
			const request = await page.waitFor(
				() => requestsSent()[0],
				'the request',
			);
			nodeassert.ok(request.includes('Some selected text'));
		});

		it('Cancel sends nothing', async function () {
			selectText();
			dispatch('aichatquick-shorten');
			await waitForNotice();

			element('ai-first-use-notice-cancel-button').click();
			await waitForNoticeToClose();
			await settle();
			nodeassert.deepEqual(requestsSent(), []);
			nodeassert.ok(!sidebarIsOpen(), 'the AI Assistant is still closed');
		});
	});

	// A new AI action registered in the dispatcher is covered here without a change to this
	// test.
	it('every AI action shows the notice before it runs', async function () {
		const actions = Object.keys(page.window.app.dispatcher.actionsMap).filter(
			(action) => /^aichat|^helpfixformulaerror$/.test(action),
		);
		nodeassert.ok(actions.length > 5, 'the AI actions are registered');

		for (const action of actions) {
			dispatch(action);
			await waitForNotice().catch(() => {
				throw new Error(action + ' runs without the notice');
			});
			element('ai-first-use-notice-cancel-button').click();
			await waitForNoticeToClose();
			await settle();
			nodeassert.ok(
				!sidebarIsOpen(),
				action + ' leaves the AI Assistant closed',
			);
		}
		nodeassert.deepEqual(requestsSent(), []);
	});

	it('without a provider, the AI Assistant asks for one and does not show the notice', async function () {
		configureAI(false);
		await page.waitFor(() => !page.map.isAIConfigured, 'AI to be unconfigured');

		dispatch('aichat');
		await page.waitFor(
			() =>
				page.window.document.body.textContent.includes(
					'AI is not configured, contact your administrator',
				),
			'the message about the missing provider',
		);
		nodeassert.ok(!noticeIsOpen(), 'no notice');
		nodeassert.ok(!sidebarIsOpen(), 'the AI Assistant is still closed');
	});

	describe('the AI Assistant opened directly', function () {
		it('the first message shows the notice, and Continue sends it', async function () {
			await openAndSend('Hello');
			await waitForNotice();
			nodeassert.deepEqual(
				requestsSent(),
				[],
				'nothing is sent before Continue',
			);

			element('ai-first-use-notice-continue-button').click();
			const request = await page.waitFor(
				() => requestsSent()[0],
				'the request',
			);
			nodeassert.ok(request.includes('Hello'));
		});

		it('Cancel sends nothing, takes the message out of the chat and puts it back in the input', async function () {
			await openAndSend('Hello');
			await waitForNotice();

			element('ai-first-use-notice-cancel-button').click();
			await waitForNoticeToClose();
			const input = await page.waitFor(
				() =>
					page.window.document.querySelector(
						'#aichat-input.ui-textarea:not([disabled])',
					),
				'the input to be enabled',
			);
			await settle();
			nodeassert.deepEqual(requestsSent(), []);
			nodeassert.strictEqual(input.value, 'Hello');
			const list = element('aichat-messages-list');
			nodeassert.ok(
				!list || !list.textContent.includes('Hello'),
				'the message is not in the chat',
			);
		});
	});

	it('with the notice turned off for the server, the AI Assistant opens at once', async function () {
		page.window.aiFirstUseNotice = false;

		dispatch('aichat');
		await settle();

		nodeassert.ok(sidebarIsOpen(), 'the AI Assistant is open');
		nodeassert.ok(!noticeIsOpen(), 'no notice');
	});

	it('says that the AI Assistant is an AI system and names the model', async function () {
		dispatch('aichat');
		await waitForNotice();

		const notice = element(noticeId());
		nodeassert.ok(
			notice.textContent.includes('Using AI for the First Time'),
			'the title',
		);
		nodeassert.ok(
			notice.textContent.includes(
				'The AI Assistant is an AI system, not a person.',
			),
		);
		nodeassert.ok(notice.textContent.includes('the AI model test-model.'));
		nodeassert.ok(
			notice.textContent.includes('marked with a sparkle icon'),
			'how answers are marked',
		);
		nodeassert.ok(
			element('ai-first-use-notice-rating-a').textContent.includes(
				'Green (Best)',
			),
			'the rating colors',
		);
		nodeassert.strictEqual(
			element('ai-first-use-notice-icon').getAttribute('alt'),
			'',
			'the icon is decorative',
		);
	});

	it('leaves out the rating when the rating explanation is turned off', async function () {
		page.window.aiEthicalRatingMessage = false;

		dispatch('aichat');
		await waitForNotice();

		nodeassert.strictEqual(element('ai-first-use-notice-rating'), null);
		nodeassert.strictEqual(element('ai-first-use-notice-rating-a'), null);
		const describedBy = element(noticeId())
			.querySelector('form')
			.getAttribute('aria-describedby');
		nodeassert.ok(!describedBy.includes('rating'));
	});

	it('a screen reader reads the text with the title, and Enter continues', async function () {
		dispatch('aichat');
		await waitForNotice();

		const form = element(noticeId()).querySelector('form');
		const describedBy = form.getAttribute('aria-describedby').split(' ');
		nodeassert.ok(describedBy.includes('ai-first-use-notice-intro'));
		nodeassert.ok(describedBy.includes('ai-first-use-notice-data'));
		for (const id of describedBy)
			nodeassert.ok(element(id), id + ' is on the page');
		nodeassert.ok(form.getAttribute('aria-labelledby'), 'the title names it');

		// Enter in the form presses its default button.
		form.querySelector('#default-button').click();
		await waitForNoticeToClose();
		await page.waitFor(() => sidebarIsOpen(), 'the AI Assistant to open');
	});

	describe('turning the AI Assistant off', function () {
		function turnedOff(): string | undefined {
			return page.window.prefs.get('aichat.turnedOff');
		}

		it('Turn Off AI Assistant turns it off, leaves only Turn On in its tab and runs nothing', async function () {
			dispatch('aichat');
			await waitForNotice();

			element('ai-first-use-notice-turn-off-button').click();
			await waitForNoticeToClose();
			await settle();

			nodeassert.strictEqual(turnedOff(), 'true');
			nodeassert.strictEqual(
				acknowledgement(),
				'1',
				'the notice counts as read',
			);
			nodeassert.ok(!sidebarIsOpen(), 'the AI Assistant is still closed');
			await page.waitFor(
				() => element('aiassistant-turn-on'),
				'the Turn On button',
			);
			nodeassert.strictEqual(element('aiassistant-open-sidebar'), null);
			nodeassert.ok(
				page.window.document.body.textContent.includes(
					'You can turn it on again in the AI Assistant tab.',
				),
				'the user is told where to turn it on',
			);
		});

		it('Turn On brings the tab back, and the AI Assistant opens without the notice', async function () {
			dispatch('aichat');
			await waitForNotice();
			element('ai-first-use-notice-turn-off-button').click();
			await waitForNoticeToClose();
			await page.waitFor(
				() => element('aiassistant-turn-on'),
				'the Turn On button',
			);

			dispatch('aiassistanton');
			await page.waitFor(
				() => element('aiassistant-open-sidebar'),
				'the AI Assistant button',
			);
			nodeassert.strictEqual(element('aiassistant-turn-on'), null);

			dispatch('aichat');
			await settle();
			nodeassert.ok(sidebarIsOpen(), 'the AI Assistant opens');
			nodeassert.ok(!noticeIsOpen(), 'without the notice');
		});

		it('the tab offers Turn Off AI Assistant, with and without a provider', async function () {
			await page.waitFor(
				() => element('aiassistant-turn-off'),
				'Turn Off with a provider',
			);

			// Without a provider the tab is there only for a user who can open the
			// settings to configure one.
			const settingBaseUrl = page.window.wopiSettingBaseUrl;
			page.window.wopiSettingBaseUrl = 'https://settings.test';
			try {
				configureAI(false);
				await page.waitFor(
					() => !page.map.isAIConfigured,
					'AI to be unconfigured',
				);
				await page.waitFor(
					() =>
						element('aiassistant-turn-off') && !element('aiassistant-shorten'),
					'Turn Off without a provider, and no actions',
				);
			} finally {
				page.window.wopiSettingBaseUrl = settingBaseUrl;
			}
		});

		it('a user who continued can turn the AI Assistant off from its tab, and the tab then holds only Turn On', async function () {
			dispatch('aichat');
			await waitForNotice();
			element('ai-first-use-notice-continue-button').click();
			await waitForNoticeToClose();
			await page.waitFor(() => sidebarIsOpen(), 'the AI Assistant to open');

			page.window.document
				.querySelector('#aiassistant-turn-off button')
				.click();

			await page.waitFor(
				() => element('aiassistant-turn-on'),
				'the Turn On button',
			);
			nodeassert.strictEqual(turnedOff(), 'true');
			nodeassert.ok(!sidebarIsOpen(), 'the AI Assistant closes');
			nodeassert.strictEqual(element('aiassistant-open-sidebar'), null);
			nodeassert.strictEqual(element('aiassistant-turn-off'), null);
		});

		it('no AI action runs for a user who turned the AI Assistant off', async function () {
			dispatch('aiassistantoff');
			await settle();
			const actions = Object.keys(page.window.app.dispatcher.actionsMap).filter(
				(action) => /^aichat|^helpfixformulaerror$/.test(action),
			);

			for (const action of actions) {
				dispatch(action);
				await settle();
				nodeassert.ok(!noticeIsOpen(), action + ' shows no notice');
				nodeassert.ok(
					!sidebarIsOpen(),
					action + ' leaves the AI Assistant closed',
				);
			}
			nodeassert.deepEqual(requestsSent(), []);
		});

		it('turning the AI Assistant off stops the request in progress', async function () {
			page.window.aiFirstUseNotice = false;
			await openAndSend('Hello');
			const request = await page.waitFor(
				() => requestsSent()[0],
				'the request',
			);
			const requestId = JSON.parse(
				request.substring('aichat: '.length),
			).requestId;

			dispatch('aiassistantoff');
			await settle();

			nodeassert.ok(
				page.sent.slice(sentBefore).includes('aichatcancel: ' + requestId),
				'the server is told to stop the request',
			);
			nodeassert.ok(!sidebarIsOpen(), 'the AI Assistant closes');
			nodeassert.ok(
				page.window.document.querySelector(
					'#aichat-input.ui-textarea:not([disabled])',
				),
				'the AI Assistant waits for a new message',
			);
		});

		it('a user who turned the AI Assistant off opens the document on the Home tab, even where it would open on the AI Assistant tab', async function () {
			const notebookbar = page.map.uiManager.notebookbar.impl;
			const showAINotebookbar = page.window.showAINotebookbar;
			page.window.showAINotebookbar = true;
			try {
				nodeassert.strictEqual(
					notebookbar.getInitialTabId(),
					'AIAssistant-tab-label',
					'the AI Assistant tab while the AI Assistant is on',
				);

				dispatch('aiassistantoff');
				await settle();

				nodeassert.strictEqual(notebookbar.getInitialTabId(), 'Home-tab-label');
			} finally {
				page.window.showAINotebookbar = showAINotebookbar;
			}
		});

		it('a user who turned the AI Assistant off does not get it opened with the document', async function () {
			const uiManager = page.map.uiManager;
			// Opens the AI Assistant the way the end of the load does, as a first time.
			const openOnLoad = async () => {
				uiManager.aiInitialStateApplied = false;
				uiManager.initializeAIAssistant();
				await settle();
			};
			const showAISidebar = page.window.showAISidebar;
			const documentReadyForAI = uiManager.documentReadyForAI;
			const aiInitialStateApplied = uiManager.aiInitialStateApplied;
			page.window.showAISidebar = true;
			// The test page does not play the step of the load that makes the document ready
			// for the AI Assistant.
			uiManager.documentReadyForAI = true;
			try {
				await openOnLoad();
				nodeassert.ok(sidebarIsOpen(), 'the AI Assistant opens while it is on');
				page.window.JSDialog.AIChatSidebar.hide();

				dispatch('aiassistantoff');
				await settle();
				await openOnLoad();
				nodeassert.ok(!sidebarIsOpen(), 'the AI Assistant stays closed');
			} finally {
				page.window.showAISidebar = showAISidebar;
				uiManager.documentReadyForAI = documentReadyForAI;
				uiManager.aiInitialStateApplied = aiInitialStateApplied;
			}
		});

		it('the notice offers Turn Off AI Assistant only when the AI Assistant tab is there to turn it on again', async function () {
			const turnOffText = 'ai-first-use-notice-turn-off-text';
			const describedBy = () =>
				element(noticeId())
					.querySelector('form')
					.getAttribute('aria-describedby')
					.split(' ');

			dispatch('aichat');
			await waitForNotice();
			nodeassert.ok(element('ai-first-use-notice-turn-off-button'), 'Turn Off');
			nodeassert.ok(element(turnOffText), 'the text about turning it off');
			nodeassert.ok(
				describedBy().includes(turnOffText),
				'is read with the title',
			);
			element('ai-first-use-notice-cancel-button').click();
			await waitForNoticeToClose();
			await settle();

			// An integrator can hide the tab.
			page.map.uiManager.showNotebookTab('AIAssistant', false);
			try {
				dispatch('aichat');
				await waitForNotice();
				nodeassert.strictEqual(
					element('ai-first-use-notice-turn-off-button'),
					null,
					'no Turn Off',
				);
				nodeassert.strictEqual(
					element(turnOffText),
					null,
					'no text about turning it off',
				);
				nodeassert.ok(
					!describedBy().includes(turnOffText),
					'nothing about turning it off is read with the title',
				);
				nodeassert.ok(element('ai-first-use-notice-cancel-button'), 'Cancel');
				nodeassert.ok(
					element('ai-first-use-notice-continue-button'),
					'Continue',
				);
			} finally {
				page.map.uiManager.showNotebookTab('AIAssistant', true);
			}
		});
	});
});
