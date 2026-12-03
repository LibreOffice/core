/* global describe it cy require beforeEach expect */

var helper = require('../../common/helper');

const onePixelPng =
	'iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNk+M9QDwADhgGAWjR9awAAAABJRU5ErkJggg==';

// Returns the embed source entry of clipboard content in the format of the kit, a list of MIME
// type, length in hexadecimal and data entries, as a binary string.
function getEmbedSource(bytes) {
	let pos = 0;
	const readLine = function() {
		const end = bytes.indexOf(10, pos);
		const line = String.fromCharCode.apply(null, bytes.subarray(pos, end));
		pos = end + 1;
		return line;
	};
	while (pos < bytes.length) {
		const mimeType = readLine();
		const size = parseInt(readLine(), 16);
		const data = bytes.subarray(pos, pos + size);
		pos += size + 1;
		if (mimeType.startsWith('application/x-openoffice-embed-source-xml')) {
			let binary = '';
			for (let i = 0; i < data.length; ++i)
				binary += String.fromCharCode(data[i]);
			return binary;
		}
	}
	throw new Error('No embed source in the clipboard content');
}

describe(['tagmultiuser'], 'Multiuser Slide Cross-Document Paste', function() {

	beforeEach(function() {
		helper.setupAndLoadTwoDocuments(
			'impress/slide_operations.odp',
			'impress/slide_operations.odp', undefined, 'vector=false');
	});

	it('Right-click copy in file A and Ctrl+V paste in file B inserts the slide', function() {
		// File B starts with a single slide.
		cy.cSetActiveFrame('#iframe2');
		cy.cGet('#preview-frame-part-0').should('exist');
		cy.cGet('#preview-frame-part-1').should('not.exist');

		// Install a dummy clipboard in file A's Clipboard.js that captures
		// the html written by the right-click "Copy" path. We later replay
		// that html into file B's paste handler, the same flow Ctrl+V uses
		// through document.onpaste.
		cy.cSetActiveFrame('#iframe1');
		helper.setDummyClipboardForCopy('text/html');

		// Right-click the slide preview and pick "Copy" from the menu.
		cy.cGet('#preview-frame-part-0 img').rightclick();
		cy.cGet('[id$="-dropdown"]:visible')
			.contains('.ui-combobox-entry', 'Copy').click();

		// The copy is async (it fetches /clipboard, builds a ClipboardItem,
		// then writes). Wait for the html to land in the dummy div.
		cy.cGet('#copy-paste-container').should(function($el) {
			expect($el.html()).to.contain('meta-origin');
		});

		// Read the captured html out of file A's iframe.
		cy.cSetActiveFrame('#iframe1');
		cy.cGet('#copy-paste-container').invoke('html').then(function(html) {
			// Simulate Ctrl+V in file B: dispatch the same paste event the
			// browser would deliver, with file A's clipboard html attached.
			cy.cSetActiveFrame('#iframe2');
			cy.getFrameWindow().then(function(win) {
				win.app.map._clip.paste({
					clipboardData: {
						getData: function(t) {
							return t === 'text/html' ? html : '';
						},
						types: ['text/html'],
					},
					preventDefault: function() {},
				});
			});
		});

		// After paste, file B must have a second slide preview.
		cy.cSetActiveFrame('#iframe2');
		cy.cGet('#preview-frame-part-1', { timeout: 20000 }).should('exist');
	});

	// Copies the first slide of file A and yields its ODF package, base64 encoded. The desktop
	// application puts that package into the HTML of a copy of slides.
	function copySlidePackageInFileA() {
		cy.cSetActiveFrame('#iframe1');
		helper.setDummyClipboardForCopy('text/html');
		cy.cGet('#preview-frame-part-0 img').rightclick();
		cy.cGet('[id$="-dropdown"]:visible')
			.contains('.ui-combobox-entry', 'Copy').click();
		cy.cGet('#copy-paste-container').should(function($el) {
			expect($el.html()).to.contain('meta-origin');
		});

		return cy.cGet('#copy-paste-container').invoke('html').then(function(originHtml) {
			return cy.getFrameWindow().then(function(win) {
				const url = win.app.map._clip.getMetaOrigin(originHtml);
				expect(url).to.not.equal('');
				return cy.wrap(win.fetch(url).then(function(response) {
					return response.arrayBuffer();
				}));
			}).then(function(buffer) {
				return btoa(getEmbedSource(new Uint8Array(buffer)));
			});
		});
	}

	it('Slides carried inside the HTML of the desktop application paste as slides', function() {
		cy.cSetActiveFrame('#iframe2');
		cy.cGet('#preview-frame-part-0').should('exist');
		cy.cGet('#preview-frame-part-1').should('not.exist');

		copySlidePackageInFileA().then(function(slidePackage) {
			const html = '<!DOCTYPE html>\n<html><head><meta charset="utf-8"></head><body>' +
				'<img data-coolxml="' + slidePackage + '" alt=""></body></html>';

			// File B runs in a kit of its own, so the slide can only come from the HTML.
			cy.cSetActiveFrame('#iframe2');
			cy.getFrameWindow().then(function(win) {
				win.app.map._clip.paste({
					clipboardData: {
						getData: function(t) {
							return t === 'text/html' ? html : '';
						},
						types: ['text/html'],
					},
					preventDefault: function() {},
				});
			});
		});

		cy.cSetActiveFrame('#iframe2');
		cy.cGet('#preview-frame-part-1', { timeout: 20000 }).should('exist');
	});

	it('The Paste button pastes slides from the HTML of the desktop application', function() {
		cy.cSetActiveFrame('#iframe2');
		cy.cGet('#preview-frame-part-0').should('exist');
		cy.cGet('#preview-frame-part-1').should('not.exist');

		copySlidePackageInFileA().then(function(slidePackage) {
			// The HTML as the clipboard API of the browser returns it, which also offers the
			// picture of the slide.
			const html = '<meta charset="utf-8"><img src="data:image/png;base64,' + onePixelPng +
				'" data-coolxml="' + slidePackage + '" alt="">';

			cy.cSetActiveFrame('#iframe2');
			cy.getFrameWindow().then(function(win) {
				const clipboard = win.app.map._clip;
				const clipboardItem = {
					types: ['text/html', 'image/png'],
					getType: function(type) {
						if (type === 'image/png') {
							const bytes = Uint8Array.from(atob(onePixelPng), (c) => c.charCodeAt(0));
							return Promise.resolve(new win.Blob([bytes], { type: 'image/png' }));
						}
						return Promise.resolve(new win.Blob([html], { type: 'text/html' }));
					},
				};
				clipboard._dummyClipboard.read = function() {
					return Promise.resolve([clipboardItem]);
				};
				clipboard.filterExecCopyPaste('.uno:Paste');
			});
		});

		cy.cSetActiveFrame('#iframe2');
		cy.cGet('#preview-frame-part-1', { timeout: 20000 }).should('exist');
	});
});
