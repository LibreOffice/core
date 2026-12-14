/* -*- js-indent-level: 8 -*- */
/* eslint-disable */
/*
 * Copyright the Collabora Office contributors.
 *
 * SPDX-License-Identifier: MPL-2.0
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/.
 */

var _: any = (window as any)._;

interface WordbookFile {
	headerType: string; // eg. "OOoUserDict1"
	language: string; // the value after "lang:" (eg. "<none>")
	dictType: string; // the value after "type:" (eg. "positive")
	title?: string; // the value after "title:", the name the dictionary is shown under
	words: string[]; // list of dictionary words
}

const languageMapping: Record<string, string> = {
	'<none>': 'All Language',
	ar: 'Arabic',
	bg: 'Bulgarian',
	ca: 'Catalan',
	cs: 'Czech',
	da: 'Danish',
	de: 'German',
	el: 'Greek',
	'en-US': 'English (US)',
	'en-GB': 'English (UK)',
	eo: 'Esperanto',
	es: 'Spanish',
	eu: 'Basque',
	fi: 'Finnish',
	fr: 'French',
	gl: 'Galician',
	he: 'Hebrew',
	hr: 'Croatian',
	hu: 'Hungarian',
	id: 'Indonesian',
	is: 'Icelandic',
	it: 'Italian',
	ja: 'Japanese',
	ko: 'Korean',
	lo: 'Lao',
	nb: 'Norwegian Bokmål',
	nl: 'Dutch',
	oc: 'Occitan',
	pl: 'Polish',
	pt: 'Portuguese',
	'pt-BR': 'Portuguese (Brazil)',
	sq: 'Albanian',
	ru: 'Russian',
	sk: 'Slovak',
	sl: 'Slovenian',
	sv: 'Swedish',
	tr: 'Turkish',
	uk: 'Ukrainian',
	vi: 'Vietnamese',
	'zh-CN': 'Chinese (Simplified)',
	'zh-TW': 'Chinese (Traditional)',
};

const supportedLanguages = [
	'<none>',
	'ar',
	'bg',
	'ca',
	'cs',
	'da',
	'de',
	'el',
	'en-US',
	'en-GB',
	'eo',
	'es',
	'eu',
	'fi',
	'fr',
	'gl',
	'he',
	'hr',
	'hu',
	'id',
	'is',
	'it',
	'ja',
	'ko',
	'lo',
	'nb',
	'nl',
	'oc',
	'pl',
	'pt',
	'pt-BR',
	'sq',
	'ru',
	'sk',
	'sl',
	'sv',
	'tr',
	'uk',
	'vi',
	'zh-CN',
	'zh-TW',
];

class WordBook {
	private loadingModal: HTMLDivElement | null = null;
	private currWordbookFile: WordbookFile;
	private virtualWordList: VirtualWordList | null = null;
	// Whether the open dictionary can be changed. A dictionary of the
	// installation is only shown.
	private editable = true;
	private options = [
		{
			value: 'positive',
			heading: _('Standard dictionary'),
			description: _('Words are ignored by the spell checker'),
		},
		{
			value: 'negative',
			heading: _('Dictionary of exceptions'),
			description: _('Exception words are underlined while checking spelling'),
		},
	];

	startLoader() {
		this.loadingModal = document.createElement('div');
		this.loadingModal.className = 'modal';
		const loadingContent = document.createElement('div');
		loadingContent.className = 'modal-content';
		loadingContent.textContent = _('Loading Dictionary...');
		this.loadingModal.appendChild(loadingContent);
		document.body.appendChild(this.loadingModal);
	}

	stopLoader() {
		if (this.loadingModal) {
			document.body.removeChild(this.loadingModal);
			this.loadingModal = null;
		}
	}
	renderWordItem = (
		container: HTMLElement,
		word: string,
		index: number,
	): void => {
		container.replaceChildren();
		container.style.removeProperty('display');
		container.classList.add('list-item__wrapper');

		const listItemDiv = document.createElement('div');
		listItemDiv.classList.add('list-item');

		const wordContainer = document.createElement('div');
		wordContainer.classList.add('list-item__anchor');

		const wordContentDiv = document.createElement('div');
		wordContentDiv.classList.add('list-item-content');

		const wordTextDiv = document.createElement('div');
		wordTextDiv.classList.add('list-item-content__main');

		const wordNameDiv = document.createElement('div');
		wordNameDiv.classList.add('list-item-content__name');
		wordNameDiv.textContent = word;

		wordTextDiv.appendChild(wordNameDiv);
		wordContentDiv.appendChild(wordTextDiv);
		wordContainer.appendChild(wordContentDiv);
		listItemDiv.appendChild(wordContainer);

		const delButton = document.createElement('button');
		delButton.type = 'button';
		delButton.classList.add(
			'button',
			'button--icon-only',
			'button--vue-secondary',
			'delete-icon',
		);
		delButton.innerHTML = `
		  <span class="button__wrapper">
			<span aria-hidden="true" class="button__icon">
			  <span aria-hidden="true" role="img" class="material-design-icon">
				<svg fill="currentColor" width="20" height="20" viewBox="0 0 24 24">
				  <path d="M19,4H15.5L14.5,3H9.5L8.5,4H5V6H19M6,19
							A2,2 0 0,0 8,21H16
							A2,2 0 0,0 18,19V7H6V19Z"></path>
				</svg>
			  </span>
			</span>
		  </span>
		`;
		delButton.addEventListener('click', () => {
			window.WordBook.currWordbookFile.words.splice(index, 1);
			if (window.WordBook.virtualWordList) {
				window.WordBook.virtualWordList.refresh(
					window.WordBook.currWordbookFile.words,
				);
			}
		});
		if (window.WordBook.editable) listItemDiv.appendChild(delButton);

		container.appendChild(listItemDiv);
	};

	private createDropdownElement(className, textContent, parent) {
		const element = document.createElement('div');
		element.className = className;
		element.textContent = textContent;
		if (parent) {
			parent.appendChild(element);
		}
		return element;
	}

	// fileUri is where the stored wordbook is read from, empty for one just
	// created.
	// Shows the words of a dictionary of the installation, which cannot be
	// changed: the editor without the controls that change it.
	viewWordbook(title: string, wordbook: WordbookFile): void {
		this.openWordbookEditor(title, wordbook, '', false);
	}

	openWordbookEditor(
		fileName: string,
		wordbook: WordbookFile,
		fileUri: string = '',
		editable: boolean = true,
	): void {
		this.currWordbookFile = wordbook;
		this.editable = editable;
		const openedWords = new Set(wordbook.words);
		const modal = document.createElement('div');
		modal.className = 'modal';

		const modalContent = document.createElement('div');
		modalContent.className = 'modal-content';

		const titleEl = document.createElement('h2');
		titleEl.textContent = editable ? `${fileName} (Edit)` : fileName;
		titleEl.style.textAlign = 'center';
		modalContent.appendChild(titleEl);

		const languageContainer = document.createElement('div');
		languageContainer.className = 'dic-select-container';

		const languageSelect = document.createElement('select');
		languageSelect.id = 'languageSelect';

		supportedLanguages.forEach((code) => {
			const option = document.createElement('option');
			option.value = code;
			option.textContent = languageMapping[code] || code;
			languageSelect.appendChild(option);
		});

		languageSelect.value = wordbook.language || '<none>';
		languageSelect.disabled = !editable;

		languageContainer.appendChild(languageSelect);
		modalContent.appendChild(languageContainer);

		const dictDropdownContainer = document.createElement('div');
		dictDropdownContainer.className = 'dic-dropdown-container';

		const currentDictType = wordbook.dictType || 'positive';
		dictDropdownContainer.setAttribute('data-selected', currentDictType);
		if (!editable)
			dictDropdownContainer.classList.add('dic-dropdown-container--read-only');

		const dictDropdownSelected = document.createElement('div');
		dictDropdownSelected.className = 'dic-dropdown-selected';

		const updateSelectedDisplay = (value: string) => {
			while (dictDropdownSelected.firstChild) {
				dictDropdownSelected.removeChild(dictDropdownSelected.firstChild);
			}
			const opt = this.options.find((o) => o.value === value);
			if (opt) {
				this.createDropdownElement(
					'dic-dropdown-heading',
					opt.heading,
					dictDropdownSelected,
				);
				this.createDropdownElement(
					'dic-dropdown-description',
					opt.description,
					dictDropdownSelected,
				);
			}
		};

		updateSelectedDisplay(currentDictType);
		dictDropdownContainer.appendChild(dictDropdownSelected);

		const dictDropdownList = document.createElement('div');
		dictDropdownList.className = 'dic-dropdown-list';
		dictDropdownList.style.display = 'none';

		const populateDropdownList = () => {
			dictDropdownList.replaceChildren();
			const selected = dictDropdownContainer.getAttribute('data-selected');
			this.options.forEach((option) => {
				if (option.value !== selected) {
					const optionDiv = document.createElement('div');
					optionDiv.className = 'dic-dropdown-option';
					optionDiv.setAttribute('data-value', option.value);
					this.createDropdownElement(
						'dic-dropdown-heading',
						option.heading,
						optionDiv,
					);
					this.createDropdownElement(
						'dic-dropdown-description',
						option.description,
						optionDiv,
					);
					optionDiv.addEventListener('click', () => {
						dictDropdownContainer.setAttribute('data-selected', option.value);
						updateSelectedDisplay(option.value);
						dictDropdownList.style.display = 'none';
						dictDropdownContainer.classList.remove('open');
					});
					dictDropdownList.appendChild(optionDiv);
				}
			});
		};

		populateDropdownList();
		dictDropdownContainer.appendChild(dictDropdownList);

		dictDropdownSelected.addEventListener('click', () => {
			if (!editable) return;
			if (dictDropdownList.style.display === 'none') {
				populateDropdownList();
				dictDropdownList.style.display = 'block';
				dictDropdownContainer.classList.add('open');
			} else {
				dictDropdownList.style.display = 'none';
				dictDropdownContainer.classList.remove('open');
			}
		});
		modalContent.appendChild(dictDropdownContainer);

		const inputContainer = document.createElement('div');
		inputContainer.className = 'dic-input-container';
		inputContainer.style.margin = '16px 0px';

		const newWordInput = document.createElement('input');
		newWordInput.type = 'text';
		newWordInput.placeholder = _('Type to add a word');
		newWordInput.className = 'input-field__input';
		inputContainer.appendChild(newWordInput);

		const addButton = document.createElement('button');
		addButton.textContent = _('Add');
		addButton.classList.add(
			'button',
			'button--vue-secondary',
			'wordbook-add-button',
		);

		addButton.disabled = true;
		let debounceTimer;
		newWordInput.addEventListener('input', () => {
			clearTimeout(debounceTimer);
			debounceTimer = setTimeout(() => {
				const newWord = newWordInput.value.trim();
				const wordExists = this.currWordbookFile.words.some(
					(w) => w.toLowerCase() === newWord.toLowerCase(),
				);
				addButton.disabled = newWord === '' || wordExists;
			}, 300);
		});

		addButton.addEventListener('click', () => {
			const newWord = newWordInput.value.trim();
			if (newWord) {
				this.currWordbookFile.words.push(newWord);
				if (this.virtualWordList) {
					this.virtualWordList.refresh(this.currWordbookFile.words);
					this.virtualWordList.scrollToBottom();
				}
				newWordInput.value = '';
				addButton.disabled = true;
			}
		});
		inputContainer.appendChild(addButton);
		if (editable) modalContent.appendChild(inputContainer);

		const wordList = document.createElement('ul');
		wordList.id = 'dicWordList';
		this.virtualWordList = new VirtualWordList(
			wordList,
			this.currWordbookFile.words,
			this.renderWordItem.bind(this),
		);
		modalContent.appendChild(wordList);

		const buttonContainer = document.createElement('div');
		buttonContainer.className = 'dic-button-container';

		const importInput = document.createElement('input');
		importInput.type = 'file';
		importInput.accept = '.dic,.txt';
		importInput.classList.add('hidden');
		modalContent.appendChild(importInput);

		const importStatus = document.createElement('p');
		importStatus.className = 'wordbook-import-status';
		importStatus.setAttribute('role', 'status');

		importInput.addEventListener('change', async () => {
			const file = importInput.files?.[0];
			importInput.value = '';
			if (!file) return;
			let added: number | null;
			try {
				added = await this.importWords(file);
			} catch (error) {
				console.error('Could not import words:', error);
				SettingIframe.showErrorModal(
					_('Something went wrong while reading the file.'),
				);
				return;
			}
			if (added !== null)
				importStatus.textContent = _('Words added: %1').replace(
					'%1',
					String(added),
				);
		});

		const importButton = document.createElement('button');
		importButton.type = 'button';
		importButton.textContent = _('Import Words...');
		importButton.classList.add(
			'button',
			'button--vue-secondary',
			'wordbook-import-button',
		);
		importButton.addEventListener('click', () => importInput.click());
		if (editable) buttonContainer.appendChild(importButton);

		const cancelButton = document.createElement('button');
		cancelButton.textContent = editable ? _('Cancel') : _('Close');
		cancelButton.classList.add('button', 'button--vue-tertiary');
		cancelButton.addEventListener('click', () => {
			document.body.removeChild(modal);
		});
		buttonContainer.appendChild(cancelButton);

		const submitButton = document.createElement('button');
		submitButton.textContent = _('Save');
		submitButton.classList.add('button', 'button-primary');

		submitButton.addEventListener('click', async () => {
			this.currWordbookFile.language = languageSelect.value;
			this.currWordbookFile.dictType =
				dictDropdownContainer.getAttribute('data-selected') || 'positive';
			if (fileUri) await this.takeWordsAddedMeanwhile(fileUri, openedWords);
			const updatedContent = this.buildWordbookFile(this.currWordbookFile);
			console.debug('Updated Dictionary Content:\n', updatedContent);
			await window.settingIframe.uploadWordbookFile(fileName, updatedContent);
			document.body.removeChild(modal);
		});
		if (editable) buttonContainer.appendChild(submitButton);
		modalContent.appendChild(importStatus);
		modalContent.appendChild(buttonContainer);
		modal.appendChild(modalContent);
		document.body.appendChild(modal);
	}

	parseWordbookFileAsync(content: string): Promise<WordbookFile> {
		return new Promise((resolve, reject) => {
			const workerCode = `
				self.onmessage = function(e) {
					const content = e.data;
					const lines = content.split(/\\r?\\n/).filter(line => line.trim() !== '');
					const delimiterIndex = lines.findIndex(line => line.trim() === '---');
					if (delimiterIndex === -1) {
						self.postMessage({ error: "Invalid dictionary format: missing delimiter '---'" });
						return;
					}
					if (delimiterIndex < 3) {
						self.postMessage({ error: "Invalid dictionary format: not enough header lines before delimiter" });
						return;
					}
					const headerType = lines[0].trim();
					const header = lines.slice(1, delimiterIndex).map(line => line.trim());
					const tag = (name) => {
						const line = header.find(line => line.toLowerCase().startsWith(name + ':'));
						return line === undefined ? undefined : line.slice(name.length + 1).trim();
					};
					const language = tag('lang') || '';
					const dictType = tag('type') || '';
					const title = tag('title');
					const words = lines.slice(delimiterIndex + 1).filter(line => line.trim() !== '');
					self.postMessage({ result: { headerType, language, dictType, title, words } });
				};
			`;
			const blob = new Blob([workerCode], { type: 'application/javascript' });
			const worker = new Worker(URL.createObjectURL(blob));

			worker.onmessage = function (e) {
				if (e.data.error) {
					reject(new Error(e.data.error));
				} else {
					resolve(e.data.result);
				}
				worker.terminate();
			};
			worker.onerror = function (e) {
				reject(e);
				worker.terminate();
			};

			worker.postMessage(content);
		});
	}

	async wordbookValidation(uploadPath: string, file: File) {
		try {
			const dicWords = await this.readWords(file);
			if (dicWords === null) return;
			const fileName = await this.chooseFileName(
				this.wordbookFileName(file.name),
			);
			if (fileName === null) return;
			const newContent = this.buildWordbookFile(this.newWordbook(dicWords));
			await window.settingIframe.uploadWordbookFile(fileName, newContent);
		} catch (error) {
			console.error('Could not import the dictionary:', error);
			SettingIframe.showErrorModal(
				_('Something went wrong while importing the dictionary.'),
			);
		}
	}

	// Asks for a name, stores an empty dictionary under it, and opens it in the
	// editor.
	async createWordbook(): Promise<void> {
		const nameInput = document.createElement('input');
		nameInput.type = 'text';
		nameInput.className = 'input-field__input';
		nameInput.placeholder = _('Dictionary name');
		nameInput.setAttribute('aria-label', _('Dictionary name'));
		const create = SettingIframe.showModal(
			_('New Dictionary'),
			[nameInput],
			[
				{ text: _('Cancel'), classes: ['button--vue-tertiary'], value: false },
				{ text: _('Create'), classes: ['button-primary'], value: true },
			],
		);
		nameInput.focus();
		if (!(await create)) return;

		// A name that is also a valid file name on every system the apps run on.
		const name = nameInput.value.trim();
		if (!name || /[<>:"/\\|?*\u0000-\u001f]/.test(name) || /^\.+$/.test(name)) {
			SettingIframe.showErrorModal(
				_(
					'A dictionary name cannot be empty, and cannot contain any of these characters: < > : " / \\ | ? *',
				),
			);
			return;
		}
		const fileName = await this.chooseFileName(
			name.toLowerCase().endsWith('.dic') ? name : name + '.dic',
		);
		if (fileName === null) return;

		const wordbook = this.newWordbook([]);
		await window.settingIframe.uploadWordbookFile(
			fileName,
			this.buildWordbookFile(wordbook),
		);
		this.openWordbookEditor(fileName, wordbook);
	}

	// A dictionary for any language whose words are accepted.
	private newWordbook(words: string[]): WordbookFile {
		return {
			headerType: 'OOoUserDict1',
			language: '<none>',
			dictType: 'positive',
			words: words,
		};
	}

	// The name an uploaded file is stored under: a wordbook is a file with the
	// .dic extension, which replaces the extension the file has.
	private wordbookFileName(name: string): string {
		return name.trim().replace(/\.[^.]*$/, '') + '.dic';
	}

	// The name to store a wordbook under, or null when it is not to be stored.
	// A wordbook whose name differs only in case is the same one, replaced if
	// the user agrees, under the name it has.
	private async chooseFileName(fileName: string): Promise<string | null> {
		const lowerCaseName = fileName.toLowerCase();
		const existing = window.settingIframe
			.wordbookFileNames()
			.find((name) => name.toLowerCase() === lowerCaseName);
		if (existing === undefined) return fileName;

		const messageEl = document.createElement('p');
		messageEl.textContent = _(
			'A dictionary named "%1" already exists. Do you want to replace it?',
		).replace('%1', existing);
		const replace = await SettingIframe.showModal(
			_('Replace Dictionary'),
			[messageEl],
			[
				{ text: _('Cancel'), classes: ['button--vue-tertiary'], value: false },
				{ text: _('Replace'), classes: ['button-primary'], value: true },
			],
		);
		return replace ? existing : null;
	}

	// Adds to the open dictionary the words that the stored file has gained
	// since the editor read it, such as one added from a document meanwhile.
	private async takeWordsAddedMeanwhile(
		fileUri: string,
		openedWords: Set<string>,
	): Promise<void> {
		let stored: WordbookFile;
		try {
			const content = await window.settingIframe.fetchSettingText(fileUri);
			if (!content) return;
			stored = await this.parseWordbookFileAsync(content);
		} catch (error) {
			console.error('Could not read the stored wordbook again:', error);
			return;
		}
		const words = new Set(this.currWordbookFile.words);
		for (const word of stored.words) {
			if (!openedWords.has(word) && !words.has(word)) {
				words.add(word);
				this.currWordbookFile.words.push(word);
			}
		}
	}

	// The words of a dictionary file or of a text file with one word on each line,
	// or null after telling the user why the file cannot be imported.
	private async readWords(file: File): Promise<string[] | null> {
		const content = (await this.readFileAsText(file)).replace(/^\uFEFF/, '');
		const error = this.checkWordList(content, file.name);
		if (error !== null) {
			SettingIframe.showErrorModal(error);
			return null;
		}
		return this.parseWords(content);
	}

	// Adds the words of the file that the open dictionary does not have yet.
	// Returns how many were added, or null when the file is not a list of words.
	private async importWords(file: File): Promise<number | null> {
		const words = await this.readWords(file);
		if (words === null) return null;
		// The spelling check tells words apart by case, so the comparison does too.
		const known = new Set(this.currWordbookFile.words);
		let added = 0;
		for (const word of words) {
			if (known.has(word)) continue;
			known.add(word);
			this.currWordbookFile.words.push(word);
			added++;
		}
		if (this.virtualWordList) {
			this.virtualWordList.refresh(this.currWordbookFile.words);
		}
		return added;
	}

	private buildWordbookFile(wordbook: WordbookFile): string {
		const header = [
			wordbook.headerType.trim(),
			`lang: ${wordbook.language}`,
			`type: ${wordbook.dictType}`,
		];
		if (wordbook.title) header.push(`title: ${wordbook.title}`);
		return [...header, '---', ...wordbook.words].join('\n');
	}

	private async readFileAsText(file: File): Promise<string> {
		return new Promise<string>((resolve, reject) => {
			const reader = new FileReader();
			reader.onload = () => resolve(reader.result as string);
			reader.onerror = () => reject(reader.error);
			reader.readAsText(file);
		});
	}

	// Null when the file can be imported, otherwise the message that tells the user why
	// not. A .dic file is imported only when it is a user dictionary, which starts with
	// the OOoUserDict1 header, as spelling, hyphenation and thesaurus files are .dic files
	// too. Any other text file is a list with one word on each line.
	private checkWordList(content: string, fileName: string): string | null {
		if (content.includes('\0') || content.includes('\uFFFD'))
			return _('This file is not text in UTF-8 encoding.');
		const firstLine = content.split(/\r?\n/, 1)[0].trim();
		if (fileName.toLowerCase().endsWith('.dic') && firstLine !== 'OOoUserDict1')
			return _(
				'This .dic file is not a user dictionary. Import a user dictionary or a text file with one word on each line.',
			);
		return null;
	}

	private parseWords(content: string): string[] {
		const lines = content
			.split(/\r?\n/)
			.map((line) => line.trim())
			.filter((line) => line !== '');
		const delimiterIndex = lines.findIndex((line) => line === '---');
		if (delimiterIndex !== -1) {
			return lines.slice(delimiterIndex + 1);
		}
		return lines;
	}
}

type RenderItemFunction = (
	container: HTMLElement,
	word: string,
	index: number,
) => void;

class VirtualWordList {
	private container: HTMLUListElement;
	private contentWrapper: HTMLDivElement;
	private viewport: HTMLDivElement;
	private words: string[];
	private itemHeight: number;
	private visibleCount: number;
	private pool: HTMLLIElement[];
	private renderItem: RenderItemFunction;

	constructor(
		containerEl: HTMLUListElement,
		words: string[],
		renderItem: RenderItemFunction,
	) {
		this.container = containerEl;
		this.words = words;
		this.renderItem = renderItem;
		this.itemHeight = 50;

		this.container.style.overflowY = 'auto';

		this.contentWrapper = document.createElement('div');
		this.contentWrapper.style.position = 'relative';
		this.visibleCount = 7;
		this.contentWrapper.style.height = `${this.visibleCount * this.itemHeight}px`;
		this.container.appendChild(this.contentWrapper);

		this.viewport = document.createElement('div');
		this.viewport.style.position = 'absolute';
		this.viewport.style.top = '0';
		this.viewport.style.left = '0';
		this.viewport.style.right = '0';
		this.contentWrapper.appendChild(this.viewport);

		this.pool = [];

		for (let i = 0; i < this.visibleCount; i++) {
			const li = document.createElement('li');
			li.style.display = 'none';
			li.style.height = this.itemHeight + 'px';
			this.pool.push(li);
			this.viewport.appendChild(li);
		}

		this.container.addEventListener('scroll', () => this.onScroll());
		this.onScroll();
	}

	private onScroll(): void {
		const scrollTop = this.container.scrollTop;
		let firstIndex = Math.floor(scrollTop / this.itemHeight);

		const maxFirstIndex = Math.max(0, this.words.length - this.pool.length);
		if (firstIndex > maxFirstIndex) {
			firstIndex = maxFirstIndex;
		}

		this.viewport.style.transform = `translateY(${firstIndex * this.itemHeight}px)`;

		for (let i = 0; i < this.pool.length; i++) {
			const wordIndex = firstIndex + i;
			if (wordIndex < this.words.length) {
				this.renderItem(this.pool[i], this.words[wordIndex], wordIndex);
			} else {
				this.pool[i].replaceChildren();
			}
		}
	}

	public refresh(newWords?: string[]): void {
		if (newWords) {
			this.words = newWords;
		}
		this.onScroll();
	}

	public scrollToBottom(): void {
		this.container.scrollTop = this.visibleCount * this.itemHeight;
	}
}

window.WordBook = new WordBook();
