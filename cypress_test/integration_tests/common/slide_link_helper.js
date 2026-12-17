/* -*- js-indent-level: 8 -*- */
/* global cy Cypress expect require */

var helper = require('./helper');

// The frame window of the active frame, or the given one.
function frameWindow(frameSelector) {
	return frameSelector ? cy.getFrameWindow(frameSelector) : cy.getFrameWindow();
}

// Copies a test document into the work directory of the test and returns its path there,
// relative to the data directory.
function setupSource(filePath) {
	return helper.setupDocument(filePath);
}

// Gives the opened document a second test document as a remote link, under the name the
// links of the opened document store for their source. The server then reads the source
// for this view. lastModifiedTime is the time the source reports: a link that stores another
// time counts as outdated. The view of frameSelector registers the link, or the active frame.
function addSource(sourcePath, name, lastModifiedTime, frameSelector) {
	// The server names a one-time token for the registration after the document loaded.
	frameWindow(frameSelector).should(function(win) {
		expect(win.app.linkToken,
			'the link token of the view, which a server with remote_links.enable names')
			.to.be.a('string').and.not.equal('');
	});

	frameWindow(frameSelector).then(function(win) {
		// The source is served the way the opened document is: by its path below the
		// address of the files of this server.
		var filesPath = '/wopi/files/';
		var filesEnd = win.wopiSrc.indexOf(filesPath) + filesPath.length;
		expect(filesEnd, 'the opened document is a file of this server').to.be.greaterThan(filesPath.length);
		var absolutePath = Cypress.env('DATA_WORKDIR') + sourcePath;
		var body = {
			Nonce: win.app.linkToken,
			Links: [{
				WOPISrc: win.wopiSrc.substring(0, filesEnd) + encodeURIComponent(absolutePath.substring(1)),
				AccessToken: 'test',
				BaseFileName: name,
				LastModifiedTime: lastModifiedTime,
				PersistentLink: name,
			}],
		};
		return win.fetch(win.makeHttpUrl('/cool/links') + '?WOPISrc=' + encodeURIComponent(win.wopiSrc), {
			method: 'POST',
			headers: { 'Content-Type': 'application/json' },
			body: JSON.stringify(body),
		}).then(function(response) {
			return response.text().then(function(reason) {
				expect(response.status, 'the answer to the registration: ' + reason).to.equal(200);
			});
		});
	});

	// The list of remote links arrives on the socket of the view, with the state of the source.
	frameWindow(frameSelector).should(function(win) {
		var found = (win.app.remoteLinks || []).filter(function(link) {
			return link.persistentLink === name;
		});
		expect(found, 'the remote link ' + name).to.have.length(1);
		expect(found[0].lastModifiedTime).to.equal(lastModifiedTime);
	});
}

// Chooses an entry of the menu of the header of the linked presentation in the slide sorter,
// in the active frame.
function clickPresentationMenuItem(text) {
	cy.cGet('.slide-presentation-header').rightclick();
	// The menu holds one entry of each text, and it is built anew each time it opens.
	cy.cGet('[id$="-dropdown"]:visible')
		.contains('.ui-combobox-entry', text).click();
}

module.exports.setupSource = setupSource;
module.exports.clickPresentationMenuItem = clickPresentationMenuItem;
module.exports.addSource = addSource;
