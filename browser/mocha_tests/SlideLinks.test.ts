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

describe('SlideLinks', function () {
	// The messages of the server the class listens for, by name, so a test
	// can hand it one as the socket would.
	let listeners: Map<string, (e: any) => void>;
	// What the class sent, said and asked the host for.
	let sent: string[];
	let told: string[];
	let posted: any[];
	// The messages the class took off the screen, by their text.
	let untold: string[];
	// The questions the class put to the user before it went on.
	let confirmed: string[];
	// The warnings the class put to the user, each with its text, its
	// buttons and the button that holds the focus.
	let warned: { message: string; buttons: any[]; focus: string }[];
	// The button the user presses in every warning.
	let warningAnswer: string;
	// Whether the page runs on a desktop, where the slides can be compared.
	let desktop: boolean;
	let savedMode: any;
	// What the class told the menubar and the notebookbar about the update
	// command. hidden starts true and itemShown starts empty, so a test
	// that reads them shown proves the show was really called.
	let hidden: boolean;
	let itemShown: Map<string, boolean>;
	let editable: boolean;
	let links: SlideLinks;
	let map: any;
	let savedSocket: any;
	let savedEvents: any;
	let savedRemoteLinks: any;
	let savedImpress: any;

	// The linked pages, by the identifier each one holds.
	const numbersPart = '{6A1C31B0-0001-4C5B-9E77-2F3D4A5B6C7D}';
	const outlookPart = '{6A1C31B0-0002-4C5B-9E77-2F3D4A5B6C7D}';
	const ticketsPart = '{6A1C31B0-0003-4C5B-9E77-2F3D4A5B6C7D}';
	// A page this document does not hold.
	const unknownPart = '{6A1C31B0-0099-4C5B-9E77-2F3D4A5B6C7D}';
	// The slides of the sources those pages were made from.
	const numbersGuid = '{7B2D42C1-0001-4D6C-8F88-3A4E5B6C7D8E}';
	const outlookGuid = '{7B2D42C1-0002-4D6C-8F88-3A4E5B6C7D8E}';
	const ticketsGuid = '{7B2D42C1-0003-4D6C-8F88-3A4E5B6C7D8E}';

	// A slide of this document linked to one slide of a source, by the
	// identifier of that slide.
	function slideLink(
		part: string,
		source: string,
		sourceId: string,
		name: string,
		parent: string = '',
	): any {
		return {
			unit: 'slide',
			id: part,
			parent: parent,
			source: source,
			sourceId: sourceId,
			name: name,
			lastModifiedTime: '',
			sourceHash: '',
			slides: [part],
		};
	}

	const list = {
		links: [
			slideLink(numbersPart, 'Sales deck.odp', numbersGuid, 'Numbers'),
			slideLink(outlookPart, 'Sales deck.odp', outlookGuid, 'Outlook'),
			slideLink(ticketsPart, 'Support deck.odp', ticketsGuid, 'Tickets'),
		],
	};

	function deliver(name: string, message: any): void {
		const listener = listeners.get(name);
		nodeassert.ok(listener, 'nothing listens for ' + name);
		listener(message);
	}

	// The document reports the links above, and what it did about them is
	// dropped, so that what follows is read on its own.
	function documentHoldsLinks(): void {
		deliver('slidelinks', { message: list });
		sent = [];
		told = [];
		posted = [];
	}

	// The remote links the storage named, one per source of the list above, each already
	// connected so that a refresh asks it straight away.
	function remoteLinks(state: string = 'connected'): any[] {
		return [linkOf('Sales deck.odp', state), linkOf('Support deck.odp', state)];
	}

	function linkOf(source: string, state: string): any {
		return { name: source, persistentLink: source, state: state };
	}

	// The command that asks one source to write its pages out: the slides of
	// the given identifiers, or its whole deck when none are given.
	function exportOf(source: string, guids?: string[]): string {
		return (
			'remotedoccommand source=' +
			encodeURIComponent(source) +
			' exportslides' +
			(guids ? ' guids=' + guids.join(',') : '')
		);
	}

	// The exports of the two sources of the list above, each asked for the
	// slides its pages were made from.
	const salesExport = exportOf('Sales deck.odp', [numbersGuid, outlookGuid]);
	const supportExport = exportOf('Support deck.odp', [ticketsGuid]);

	// The command that asks one source for the slides it holds.
	function infoOf(source: string): string {
		return (
			'remotedoccommand source=' +
			encodeURIComponent(source) +
			' getpresentationinfo'
		);
	}

	// The command that asks one source for the content hash of each slide.
	function hashesOf(source: string): string {
		return (
			'remotedoccommand source=' +
			encodeURIComponent(source) +
			' getslidecontenthashes'
		);
	}

	// The command that has the document read the links of one source from a
	// staged file, or the one link it names. A file of slides written by
	// identifier leaves the sections and the presentations as they are, and a
	// file of the whole deck does not.
	function updateOf(
		source: string,
		staged: string,
		unit?: string,
		id?: string,
		wholeDeck: boolean = false,
	): string {
		return (
			'slidelink update source=' +
			encodeURIComponent(source) +
			' file=' +
			encodeURIComponent(staged) +
			(unit ? ' unit=' + unit + ' id=' + encodeURIComponent(id) : '') +
			(wholeDeck ? '' : ' keep=1')
		);
	}

	// A section of this document linked to the section "Opening" of the sales
	// deck, the identifier that section has in the source, and the two slides
	// of the section here: the first still linked to its source slide, the
	// second edited here, so it holds no link of its own.
	const openingSection = '{4B1D2C3E-0001-4F00-8A00-1234567890AB}';
	const sourceOpening = '{D2A46A4F-3C82-4E7B-A6B3-9F1E5C0D7A21}';
	const openingFirst = '{6A1C31B0-0011-4C5B-9E77-2F3D4A5B6C7D}';
	const openingSecond = '{6A1C31B0-0012-4C5B-9E77-2F3D4A5B6C7D}';

	function sectionLink(section: string, slides: string[]): any {
		return {
			unit: 'section',
			id: section,
			parent: '',
			source: 'Sales deck.odp',
			sourceId: sourceOpening,
			name: 'Opening',
			lastModifiedTime: '',
			slides: slides,
		};
	}

	const sectionList = {
		links: [
			sectionLink(openingSection, [openingFirst, openingSecond]),
			slideLink(openingFirst, 'Sales deck.odp', 'g1', '', openingSection),
		],
	};

	// The whole sales deck linked into this document: one link over the
	// section that holds the deck's slide outside any section, named after the
	// deck and naming no section of it, and the section "Opening" under it.
	const deckPresentation = '{4B1D2C3E-0010-4F00-8A00-1234567890AB}';
	const looseSection = '{4B1D2C3E-0011-4F00-8A00-1234567890AB}';
	const loosePart = '{6A1C31B0-0021-4C5B-9E77-2F3D4A5B6C7D}';

	const presentationList = {
		links: [
			{
				unit: 'presentation',
				id: deckPresentation,
				parent: '',
				source: 'Sales deck.odp',
				sourceId: '',
				name: 'Sales deck.odp',
				lastModifiedTime: '',
				slides: [loosePart, openingFirst, openingSecond],
			},
			{
				unit: 'section',
				id: looseSection,
				parent: deckPresentation,
				source: 'Sales deck.odp',
				sourceId: '',
				name: 'Sales deck.odp',
				lastModifiedTime: '',
				slides: [loosePart],
			},
			{
				...sectionLink(openingSection, [openingFirst, openingSecond]),
				parent: deckPresentation,
			},
			slideLink(openingFirst, 'Sales deck.odp', 'g1', '', openingSection),
		],
	};

	// The source answers what it holds: three slides, the last two in the
	// section "Opening" under the name given, unless the source lost it.
	function sourceInfo(source: string, sectionName: string | null): void {
		const sections = [
			{
				name: 'Intro',
				id: '{AAAAAAAA-0000-4000-8000-000000000000}',
				startIndex: 0,
				slideCount: 1,
			},
		];
		if (sectionName !== null)
			sections.push({
				name: sectionName,
				id: sourceOpening,
				startIndex: 1,
				slideCount: 2,
			});
		deliver('remotedoccommandresult', {
			source: source,
			textMsg:
				'presentationinfo: ' +
				JSON.stringify({
					slides: [
						{ index: 0, part: 'p0', guid: numbersGuid },
						{ index: 1, part: 'p1', guid: 'g1' },
						{ index: 2, part: 'p2', guid: 'g2' },
					],
					sections: sections,
				}),
		});
	}

	// The server stages the pages a source wrote and names the file.
	function pagesStaged(staged: string): void {
		deliver('remotedoccommandresult', {
			textMsg: 'exportslides: {"status":"staged","name":"' + staged + '"}',
		});
	}

	// What the document made of the pages it was given: the answer names the
	// unit the update named, and none for an update of a whole source.
	function refreshEnded(
		source: string,
		count: number,
		unit?: string,
		id?: string,
		notUpdated: string[] = [],
	): void {
		const message: any = {
			status: 'updated',
			source: source,
			count: count,
			notUpdated: notUpdated,
		};
		if (unit) {
			message.unit = unit;
			message.id = id;
		}
		deliver('slidelink', { message: message });
	}

	beforeEach(function () {
		listeners = new Map();
		sent = [];
		told = [];
		untold = [];
		posted = [];
		confirmed = [];
		warned = [];
		warningAnswer = 'response-ok';
		hidden = true;
		itemShown = new Map();
		editable = true;
		desktop = true;
		savedMode = window.mode;
		(window as any).mode = { isDesktop: () => desktop };

		map = {
			on: function (name: string, callback: any, context: any) {
				listeners.set(name, callback.bind(context));
			},
			fire: function (name: string, args: any) {
				if (name === 'postMessage') posted.push(args);
			},
			isEditMode: () => editable,
			isPresentationOrDrawing: () => true,
			uiManager: {
				showSnackbar: (message: string) => told.push(message),
				closeSnackbarWithLabel: (label: string) => untold.push(label),
				// The user agrees to every question.
				showConfirmModal: (
					id: string,
					title: string,
					message: string,
					button: string,
					callback: () => void,
				) => {
					confirmed.push(message);
					callback();
				},
				showModalWithCustomButtons: (
					id: string,
					title: string,
					message: string,
					cancellable: boolean,
					buttons: any[],
					callbacks: any[],
					errorDetail: string | undefined,
					focus: string,
				) => {
					warned.push({ message: message, buttons: buttons, focus: focus });
					callbacks
						.find((callback: any) => callback.id === warningAnswer)
						.func_();
				},
				notebookbar: {
					showItem: (id: string) => {
						itemShown.set(id, true);
					},
					hideItem: (id: string) => {
						itemShown.set(id, false);
					},
				},
			},
			menubar: {
				showItem: () => {
					hidden = false;
				},
				hideItem: () => {
					hidden = true;
				},
			},
		};

		savedSocket = app.socket;
		savedEvents = app.events;
		savedRemoteLinks = (app as any).remoteLinks;
		savedImpress = (app as any).impress;
		(app as any).remoteLinks = remoteLinks();
		(app as any).socket = {
			sendMessage: (message: string) => sent.push(message),
		};
		(app as any).events = {
			on: () => {},
			fire: () => {},
		};
		// The slides of this document, in order, so a part can be named by
		// its number.
		(app as any).impress = {
			getIndexFromPart: (part: string) =>
				[numbersPart, outlookPart, ticketsPart].indexOf(part),
		};

		links = new SlideLinks(map);
	});

	afterEach(function () {
		(window as any).mode = savedMode;
		(app as any).socket = savedSocket;
		(app as any).events = savedEvents;
		(app as any).remoteLinks = savedRemoteLinks;
		(app as any).impress = savedImpress;
	});

	it('reads the links of the document once it is open', function () {
		deliver('docloaded', { status: true });
		// Every status update of the open document fires docloaded again,
		// and the list is read once all the same.
		deliver('docloaded', { status: true });
		nodeassert.deepEqual(sent, ['slidelink list']);
	});

	it('reads the links again once slides have been inserted', function () {
		documentHoldsLinks();
		deliver('slideimport', { message: { status: 'inserted', count: 2 } });
		nodeassert.deepEqual(sent, ['slidelink list']);

		// An import that opened or closed a file changed no page of this
		// document.
		sent = [];
		deliver('slideimport', { message: { status: 'open' } });
		deliver('slideimport', { message: { status: 'closed' } });
		nodeassert.deepEqual(sent, []);
	});

	it('reports which source and slide a page is linked to', function () {
		deliver('slidelinks', { message: list });

		nodeassert.equal(links.hasLinks(), true);
		nodeassert.deepEqual(links.getLink(outlookPart), {
			unit: 'slide',
			id: outlookPart,
			parent: '',
			source: 'Sales deck.odp',
			sourceId: outlookGuid,
			name: 'Outlook',
			lastModifiedTime: '',
			sourceHash: '',
			master: '',
			slides: [outlookPart],
			edited: false,
		});
		nodeassert.equal(links.getLink(ticketsPart).source, 'Support deck.odp');
		// A page that is linked to nothing.
		nodeassert.equal(links.getLink(unknownPart), null);
		nodeassert.deepEqual(links.linksOf(unknownPart), []);
	});

	it('leaves out an entry it cannot read', function () {
		deliver('slidelinks', {
			message: {
				links: [
					list.links[0],
					// No identifier, a unit of no known kind, and no slides.
					{ unit: 'slide', source: 'Sales deck.odp', slides: [outlookPart] },
					{ ...list.links[1], unit: 'page' },
					{ ...list.links[2], slides: 'all' },
				],
			},
		});
		nodeassert.ok(links.getLink(numbersPart));
		nodeassert.equal(links.getLink(outlookPart), null);
		nodeassert.equal(links.getLink(ticketsPart), null);
	});

	it('lists the links over a slide, innermost first', function () {
		deliver('slidelinks', { message: sectionList });

		// The first slide holds a link of its own under the section's.
		nodeassert.deepEqual(
			links.linksOf(openingFirst).map((link) => link.unit),
			['slide', 'section'],
		);
		nodeassert.equal(links.linksOf(openingFirst)[1].id, openingSection);
		// The second slide was edited here, so only the section holds it.
		nodeassert.deepEqual(
			links.linksOf(openingSecond).map((link) => link.id),
			[openingSection],
		);
	});

	it('counts the slides linked to a source, through their section too', function () {
		deliver('slidelinks', { message: sectionList });
		nodeassert.equal(links.countSlidesFrom('Sales deck.odp'), 2);
		nodeassert.equal(links.countSlidesFrom('Support deck.odp'), 0);
		nodeassert.equal(links.countOutdatedSlidesFrom('Sales deck.odp'), 0);

		// The section was read at one time, and the source has moved on since.
		const outdated = {
			links: [
				{ ...sectionList.links[0], lastModifiedTime: '2026-11-01T10:00:00Z' },
				sectionList.links[1],
			],
		};
		(app as any).remoteLinks = [
			{
				...linkOf('Sales deck.odp', 'connected'),
				lastModifiedTime: '2026-11-03T10:00:00Z',
			},
		];
		deliver('slidelinks', { message: outdated });
		nodeassert.equal(links.isOutdated(openingSection), true);
		nodeassert.equal(links.isOutdated(openingFirst), false);
		nodeassert.equal(links.countOutdatedSlidesFrom('Sales deck.odp'), 2);
	});

	it('marks a page as broken when its source is missing from storage', function () {
		(app as any).remoteLinks = [
			linkOf('Sales deck.odp', 'missing'),
			linkOf('Support deck.odp', 'connected'),
		];
		deliver('slidelinks', { message: list });

		// Both pages read from the missing source are broken.
		nodeassert.equal(links.getLinkState(numbersPart), 'broken');
		nodeassert.equal(links.getLinkState(outlookPart), 'broken');
		// A page whose source is present is not.
		nodeassert.equal(links.getLinkState(ticketsPart), 'connected');
		// A page that is linked to nothing has no state.
		nodeassert.equal(links.getLinkState(unknownPart), '');
	});

	it('stops marking pages broken once the source is read again', function () {
		(app as any).remoteLinks = [
			linkOf('Sales deck.odp', 'missing'),
			linkOf('Support deck.odp', 'connected'),
		];
		deliver('slidelinks', { message: list });
		nodeassert.equal(links.getLinkState(numbersPart), 'broken');

		// The source is subscribed again and connects, so its links are whole.
		(app as any).remoteLinks = remoteLinks();
		deliver('remotelinks', { documents: (app as any).remoteLinks });
		nodeassert.equal(links.getLinkState(numbersPart), 'connected');
	});

	it('marks a page as connected when its source is held open', function () {
		(app as any).remoteLinks = [
			linkOf('Sales deck.odp', 'connected'),
			linkOf('Support deck.odp', 'available'),
		];
		deliver('slidelinks', { message: list });

		// The pages read from the connected source are connected.
		nodeassert.equal(links.getLinkState(numbersPart), 'connected');
		nodeassert.equal(links.getLinkState(outlookPart), 'connected');
		// A page whose source is only available, not held open, is linked
		// and no more.
		nodeassert.equal(links.getLinkState(ticketsPart), 'linked');
	});

	it('marks a page as broken once its source no longer holds its slide', function () {
		deliver('slidelinks', { message: list });
		nodeassert.equal(links.isMissing(outlookPart), false);

		// The source reports the slides it holds, and the one the outlook
		// page came from is not among them.
		sourceInfo('Sales deck.odp', 'Opening');
		nodeassert.equal(links.isMissing(numbersPart), false);
		nodeassert.equal(links.isMissing(outlookPart), true);
		nodeassert.equal(links.getLinkState(outlookPart), 'broken');
		nodeassert.equal(links.isUpdatable(outlookPart), false);
		nodeassert.equal(links.isUpdatable(numbersPart), true);

		// Such a page is not read again, and the user is told why.
		sent = [];
		links.update(outlookPart);
		nodeassert.deepEqual(sent, []);
		nodeassert.equal(told.length, 1);
		nodeassert.ok(told[0].indexOf('no longer holds') >= 0);
	});

	it('offers the update command for a document that holds links alone', function () {
		deliver('slidelinks', { message: list });
		nodeassert.equal(itemShown.get('insert-update-slide-links'), true);
		nodeassert.equal(hidden, false);

		deliver('slidelinks', { message: { links: [] } });
		nodeassert.equal(links.hasLinks(), false);
		nodeassert.equal(itemShown.get('insert-update-slide-links'), false);
		nodeassert.equal(hidden, true);

		// The command comes back when the document gains links again.
		deliver('slidelinks', { message: list });
		nodeassert.equal(itemShown.get('insert-update-slide-links'), true);
		nodeassert.equal(hidden, false);
	});

	it('asks nothing of the user to update the slides of a source', function () {
		documentHoldsLinks();
		links.updateAll();

		nodeassert.deepEqual(posted, []);
		nodeassert.deepEqual(confirmed, []);
		nodeassert.deepEqual(sent, [salesExport]);
	});

	it('refreshes one source at a time, in the order they are listed', function () {
		documentHoldsLinks();
		links.updateAll();
		nodeassert.deepEqual(sent, [salesExport]);

		// While that source is writing its pages the next one waits.
		pagesStaged('sourceslides-1.odp');
		nodeassert.deepEqual(sent, [
			salesExport,
			updateOf('Sales deck.odp', 'sourceslides-1.odp'),
		]);

		// The document has read them, and only now is the second source asked.
		refreshEnded('Sales deck.odp', 2);
		nodeassert.deepEqual(sent, [
			salesExport,
			updateOf('Sales deck.odp', 'sourceslides-1.odp'),
			supportExport,
		]);
		nodeassert.deepEqual(told, ['2 slides updated from Sales deck.odp.']);
	});

	it('subscribes to a source nothing holds a link to yet', function () {
		(app as any).remoteLinks = remoteLinks('available');
		documentHoldsLinks();
		links.updateAll();

		// The source is asked for nothing until the link to it is live.
		nodeassert.deepEqual(sent, [
			'remotedocsubscribe source=' + encodeURIComponent('Sales deck.odp'),
		]);

		(app as any).remoteLinks = remoteLinks();
		deliver('remotelinks', { documents: (app as any).remoteLinks });

		// Every source that came up is asked for the slides it holds, and the one
		// the refresh in hand names for its pages.
		nodeassert.deepEqual(sent.slice(1), [
			infoOf('Sales deck.odp'),
			hashesOf('Sales deck.odp'),
			infoOf('Support deck.odp'),
			hashesOf('Support deck.odp'),
			salesExport,
		]);
	});

	it('carries on to the next source when one it waited on cannot be opened', function () {
		(app as any).remoteLinks = remoteLinks('available');
		documentHoldsLinks();
		links.updateAll();

		nodeassert.deepEqual(sent, [
			'remotedocsubscribe source=' + encodeURIComponent('Sales deck.odp'),
		]);

		// The source the refresh waits on could not be opened, so it comes up
		// in no state a refresh can read.
		(app as any).remoteLinks = [
			linkOf('Sales deck.odp', 'failed'),
			linkOf('Support deck.odp', 'connected'),
		];
		deliver('remotelinks', { documents: (app as any).remoteLinks });

		// The user is told why that source was left, and the source behind it
		// in the queue is refreshed.
		nodeassert.equal(told.length, 1);
		nodeassert.ok(told[0].indexOf('could not be read') >= 0);
		nodeassert.deepEqual(sent.slice(1), [
			infoOf('Support deck.odp'),
			hashesOf('Support deck.odp'),
			supportExport,
		]);
	});

	// The content hashes two slides had when they were linked, and another one.
	const numbersHash = '11111111111111111111111111111111';
	const outlookHash = '22222222222222222222222222222222';
	const revisedHash = '33333333333333333333333333333333';

	// The document holds the links above with the hashes the slides of the
	// sales deck had when they were read, and that source reports the hashes
	// its slides have now.
	function salesDeckReportsHashes(numbers: string, outlook: string): void {
		(app as any).remoteLinks = remoteLinks();
		deliver('remotelinks', { documents: (app as any).remoteLinks });
		deliver('slidelinks', {
			message: {
				links: [
					{ ...list.links[0], sourceHash: numbersHash },
					{ ...list.links[1], sourceHash: outlookHash },
					list.links[2],
				],
			},
		});
		salesDeckAnswersHashes(numbers, outlook);
		sent = [];
		told = [];
	}

	it('counts a slide as out of date only when its source slide reports another hash', function () {
		salesDeckReportsHashes(numbersHash, revisedHash);

		nodeassert.equal(links.isOutdated(numbersPart), false);
		nodeassert.equal(links.isOutdated(outlookPart), true);
	});

	// The sales deck answers an update that asked for its hashes anew.
	function salesDeckAnswersHashes(numbers: string, outlook: string): void {
		deliver('remotedoccommandresult', {
			source: 'Sales deck.odp',
			textMsg:
				'slidecontenthashes: ' +
				JSON.stringify({
					slides: [
						{ guid: numbersGuid, hash: numbers },
						{ guid: outlookGuid, hash: outlook },
					],
				}),
		});
	}

	it('asks a source only for the slides whose hash changed', function () {
		salesDeckReportsHashes(numbersHash, revisedHash);
		links.updateSource('Sales deck.odp');

		// The hashes are asked for anew before anything is written out.
		nodeassert.deepEqual(sent, [hashesOf('Sales deck.odp')]);
		salesDeckAnswersHashes(numbersHash, revisedHash);
		nodeassert.deepEqual(sent.slice(1), [
			exportOf('Sales deck.odp', [outlookGuid]),
		]);
	});

	it('goes by the hashes a source reports at the update, not by earlier ones', function () {
		// Nothing had changed when the source last reported its hashes, and
		// a slide was changed in it since.
		salesDeckReportsHashes(numbersHash, outlookHash);
		links.updateSource('Sales deck.odp');
		salesDeckAnswersHashes(revisedHash, outlookHash);

		nodeassert.deepEqual(sent.slice(1), [
			exportOf('Sales deck.odp', [numbersGuid]),
		]);
	});

	it('reads every slide when a source answers with no hashes', function () {
		salesDeckReportsHashes(numbersHash, outlookHash);
		links.updateSource('Sales deck.odp');
		deliver('remotedoccommandresult', {
			source: 'Sales deck.odp',
			textMsg: 'slidecontenthashes: {"slides":[]}',
		});

		nodeassert.deepEqual(sent.slice(1), [salesExport]);
	});

	it('says nothing about a slide it left out of an update because it is up to date', function () {
		salesDeckReportsHashes(numbersHash, revisedHash);
		links.updateSource('Sales deck.odp');
		salesDeckAnswersHashes(numbersHash, revisedHash);
		deliver('remotedoccommandresult', {
			source: 'Sales deck.odp',
			textMsg: 'exportslides: {"status":"staged","name":"staged.odp"}',
		});
		// The file holds nothing for the slide that was left out, so the
		// document lists it among the slides it did not update.
		deliver('slidelink', {
			message: {
				status: 'updated',
				source: 'Sales deck.odp',
				count: 1,
				notUpdated: [numbersPart],
			},
		});

		nodeassert.equal(told.length, 1);
		nodeassert.ok(told[0].indexOf('1 slide updated') >= 0);
	});

	// Hashes of 64 digits: the first 32 for what a slide holds of its own, the
	// last 32 for its master page.
	const numbersOwn = '1'.repeat(32);
	const outlookOwn = '2'.repeat(32);
	const revisedOwn = '3'.repeat(32);
	const design = 'a'.repeat(32);
	const revisedDesign = 'b'.repeat(32);
	const masterGuid = '{8C3E53D2-0001-4E7D-9F99-4B5C6D7E8F9A}';
	const otherMasterGuid = '{8C3E53D2-0002-4E7D-9F99-4B5C6D7E8F9A}';

	// The two slides of the sales deck are linked with the full hashes their
	// source slides had. The first one uses the master page of masterGuid here,
	// and so does the second one unless outlookHere names another. The source
	// answers with the hashes and the master pages its slides have now.
	function salesDeckReportsMasters(
		numbers: string,
		outlook: string,
		numbersMaster: string,
		outlookMaster: string,
		outlookHere: string = masterGuid,
	): void {
		(app as any).remoteLinks = remoteLinks();
		deliver('remotelinks', { documents: (app as any).remoteLinks });
		deliver('slidelinks', {
			message: {
				links: [
					{
						...list.links[0],
						sourceHash: numbersOwn + design,
						master: masterGuid,
					},
					{
						...list.links[1],
						sourceHash: outlookOwn + design,
						master: outlookHere,
					},
					list.links[2],
				],
			},
		});
		const answer = {
			source: 'Sales deck.odp',
			textMsg:
				'slidecontenthashes: ' +
				JSON.stringify({
					slides: [
						{ guid: numbersGuid, hash: numbers, master: numbersMaster },
						{ guid: outlookGuid, hash: outlook, master: outlookMaster },
					],
				}),
		};
		deliver('remotedoccommandresult', answer);
		sent = [];
		told = [];
		links.updateSource('Sales deck.odp');
		deliver('remotedoccommandresult', answer);
	}

	it('asks a source for one slide of a master page that changed alone', function () {
		salesDeckReportsMasters(
			numbersOwn + revisedDesign,
			outlookOwn + revisedDesign,
			masterGuid,
			masterGuid,
		);

		// Both slides are out of date, and one of them brings the master page.
		nodeassert.equal(links.isOutdated(numbersPart), true);
		nodeassert.equal(links.isOutdated(outlookPart), true);
		nodeassert.deepEqual(sent.slice(1), [
			exportOf('Sales deck.odp', [numbersGuid]),
		]);
	});

	it('asks a source for a slide that uses another master page now', function () {
		salesDeckReportsMasters(
			numbersOwn + revisedDesign,
			outlookOwn + revisedDesign,
			masterGuid,
			otherMasterGuid,
		);

		nodeassert.deepEqual(sent.slice(1), [
			exportOf('Sales deck.odp', [numbersGuid, outlookGuid]),
		]);
	});

	it('asks no other slide for a master page that a slide it reads brings', function () {
		salesDeckReportsMasters(
			numbersOwn + revisedDesign,
			revisedOwn + revisedDesign,
			masterGuid,
			masterGuid,
		);

		// The second slide changed of its own, so it is read, and it brings
		// the master page the first slide takes the change with.
		nodeassert.deepEqual(sent.slice(1), [
			exportOf('Sales deck.odp', [outlookGuid]),
		]);
	});

	it('asks for a slide on a changed master page that a slide it reads does not use here', function () {
		// The second slide changed of its own and uses another master page
		// here, so reading it brings no change to the master page of the first.
		salesDeckReportsMasters(
			numbersOwn + revisedDesign,
			revisedOwn + revisedDesign,
			masterGuid,
			masterGuid,
			otherMasterGuid,
		);

		nodeassert.deepEqual(sent.slice(1), [
			exportOf('Sales deck.odp', [numbersGuid, outlookGuid]),
		]);
	});

	it('asks nothing of a source whose slides are all up to date', function () {
		salesDeckReportsHashes(numbersHash, outlookHash);
		links.updateSource('Sales deck.odp');
		salesDeckAnswersHashes(numbersHash, outlookHash);

		nodeassert.deepEqual(sent, [hashesOf('Sales deck.odp')]);
		nodeassert.equal(told.length, 1);
		nodeassert.ok(told[0].indexOf('up to date') >= 0);
	});

	it('a refresh of an idle source subscribes to it again', function () {
		(app as any).remoteLinks = remoteLinks('idle');
		documentHoldsLinks();
		links.updateAll();

		nodeassert.deepEqual(sent, [
			'remotedocsubscribe source=' + encodeURIComponent('Sales deck.odp'),
		]);

		// A list sent before the server took the subscription still names the
		// source idle, and the refresh waits for the subscription all the same.
		deliver('remotelinks', { documents: (app as any).remoteLinks });
		nodeassert.deepEqual(told, []);
		nodeassert.equal(sent.length, 1);

		(app as any).remoteLinks = [
			linkOf('Sales deck.odp', 'subscribed'),
			linkOf('Support deck.odp', 'idle'),
		];
		deliver('remotelinks', { documents: (app as any).remoteLinks });
		(app as any).remoteLinks = [
			linkOf('Sales deck.odp', 'connected'),
			linkOf('Support deck.odp', 'idle'),
		];
		deliver('remotelinks', { documents: (app as any).remoteLinks });

		nodeassert.deepEqual(told, []);
		nodeassert.deepEqual(sent.slice(1), [
			infoOf('Sales deck.odp'),
			hashesOf('Sales deck.odp'),
			salesExport,
		]);
	});

	it('ends a refresh whose source is closed for idleness, says so, and carries on', function () {
		documentHoldsLinks();
		links.updateAll();
		nodeassert.deepEqual(sent, [salesExport]);

		(app as any).remoteLinks = [
			linkOf('Sales deck.odp', 'idle'),
			linkOf('Support deck.odp', 'connected'),
		];
		deliver('remotelinks', { documents: (app as any).remoteLinks });

		// The user is told the source was closed and can be loaded again, not
		// that it is broken, and the next source is refreshed.
		nodeassert.equal(told.length, 1);
		nodeassert.ok(told[0].indexOf('closed after a time without use') >= 0);
		nodeassert.ok(told[0].indexOf('could not be read') < 0);
		nodeassert.equal(sent[sent.length - 1], supportExport);
	});

	it('ends a refresh whose source went down and was then closed for idleness', function () {
		documentHoldsLinks();
		links.updateAll();

		(app as any).remoteLinks = remoteLinks('disconnected');
		deliver('remotelinks', { documents: (app as any).remoteLinks });
		nodeassert.deepEqual(told, []);

		(app as any).remoteLinks = [
			linkOf('Sales deck.odp', 'idle'),
			linkOf('Support deck.odp', 'connected'),
		];
		deliver('remotelinks', { documents: (app as any).remoteLinks });

		nodeassert.equal(told.length, 1);
		nodeassert.ok(told[0].indexOf('closed after a time without use') >= 0);
		nodeassert.equal(sent[sent.length - 1], supportExport);
	});

	it('ends a refresh whose new subscription is closed for idleness before it connects', function () {
		(app as any).remoteLinks = remoteLinks('available');
		documentHoldsLinks();
		links.updateAll();

		(app as any).remoteLinks = remoteLinks('subscribed');
		deliver('remotelinks', { documents: (app as any).remoteLinks });
		(app as any).remoteLinks = [
			linkOf('Sales deck.odp', 'idle'),
			linkOf('Support deck.odp', 'connected'),
		];
		deliver('remotelinks', { documents: (app as any).remoteLinks });

		nodeassert.equal(told.length, 1);
		nodeassert.ok(told[0].indexOf('closed after a time without use') >= 0);
		nodeassert.equal(sent[sent.length - 1], supportExport);
	});

	it('refreshes a source once however often the update is asked for', function () {
		documentHoldsLinks();
		links.updateAll();
		links.updateAll();

		pagesStaged('sourceslides-1.odp');
		refreshEnded('Sales deck.odp', 2);
		pagesStaged('sourceslides-2.odp');
		refreshEnded('Support deck.odp', 1);

		nodeassert.deepEqual(sent, [
			salesExport,
			updateOf('Sales deck.odp', 'sourceslides-1.odp'),
			supportExport,
			updateOf('Support deck.odp', 'sourceslides-2.odp'),
		]);
	});

	it('says why a source wrote no pages, and carries on', function () {
		documentHoldsLinks();
		links.updateAll();
		deliver('remotedoccommandresult', {
			textMsg: 'exportslides: {"status":"failed"}',
		});

		nodeassert.equal(told.length, 1);
		nodeassert.ok(told[0].indexOf('Sales deck.odp') >= 0);
		nodeassert.deepEqual(sent, [salesExport, supportExport]);
	});

	it('says so rather than waiting on a source that cannot be read', function () {
		(app as any).remoteLinks = [
			linkOf('Sales deck.odp', 'missing'),
			linkOf('Support deck.odp', 'connected'),
		];
		documentHoldsLinks();
		links.updateAll();

		// A source the storage could not give never comes up, so it is not
		// waited on, and the next source is asked straight away.
		nodeassert.equal(told.length, 1);
		nodeassert.ok(told[0].indexOf('could not be read') >= 0);
		nodeassert.deepEqual(sent, [supportExport]);
	});

	it('says when the document is related to no source of that name', function () {
		(app as any).remoteLinks = [];
		documentHoldsLinks();
		links.updateAll();

		nodeassert.ok(told[0].indexOf('not one of the documents') >= 0);
		nodeassert.deepEqual(sent, []);
	});

	it('marks a page as broken when no remote link stands for its source', function () {
		// The server reports the source by the persistent link the slides of this document
		// record, as missing, because the storage listed no remote link for it.
		(app as any).remoteLinks = [
			{
				name: 'Sales deck.odp',
				persistentLink: 'Sales deck.odp',
				state: 'missing',
			},
			linkOf('Support deck.odp', 'connected'),
		];
		documentHoldsLinks();

		nodeassert.equal(links.getLinkState(numbersPart), 'broken');
		nodeassert.equal(links.getLinkState(ticketsPart), 'connected');

		// Such a source is asked for nothing, and the user is told why.
		links.updateAll();
		nodeassert.ok(told[0].indexOf('could not be read') >= 0);
		nodeassert.deepEqual(sent, [supportExport]);
	});

	it('names a source by its persistent link whatever the storage calls it', function () {
		// The storage may call the file anything, so the persistent link is the only thing
		// that says which source the slides of this document came from.
		(app as any).remoteLinks = [
			{
				name: 'Q3 sales.odp',
				persistentLink: 'Sales deck.odp',
				state: 'connected',
			},
		];
		documentHoldsLinks();
		links.updateSource('Sales deck.odp');

		nodeassert.deepEqual(sent, [salesExport]);
	});

	it('drops a refresh the connection took with it', function () {
		documentHoldsLinks();
		links.updateAll();
		nodeassert.equal(sent.length, 1);

		// The connection goes down before the source answered, and comes back.
		// The reloaded document drops the refresh in flight rather than waiting
		// forever behind one nothing will answer.
		deliver('docloaded', { status: false });
		sent = [];
		deliver('docloaded', { status: true });
		nodeassert.deepEqual(sent, ['slidelink list']);

		// The document reads its links again, and an update starts over from
		// the first source.
		deliver('slidelinks', { message: list });
		sent = [];
		links.updateAll();
		nodeassert.deepEqual(sent, [salesExport]);
	});

	it('goes on to the next source when the document refuses the pages', function () {
		documentHoldsLinks();
		links.updateAll();
		pagesStaged('sourceslides-1.odp');

		// The document answers the update with an error naming the source.
		deliver('slidelinkerror', { kind: 'failed', source: 'Sales deck.odp' });

		nodeassert.deepEqual(told, [
			'Updating the slides of Sales deck.odp failed.',
		]);
		nodeassert.equal(sent[sent.length - 1], supportExport);
	});

	it('leaves the refresh in hand alone when another command fails', function () {
		documentHoldsLinks();
		links.updateAll();

		// A break of a page that is linked to nothing, and an answer naming a
		// source this one is not waiting for, are answered while the refresh in
		// hand is still out.
		deliver('slidelinkerror', {
			kind: 'notlinked',
			unit: 'slide',
			id: numbersPart,
		});
		deliver('slidelinkerror', { kind: 'failed', source: 'Support deck.odp' });

		nodeassert.deepEqual(told, []);
		nodeassert.deepEqual(sent, [salesExport]);
	});

	it('says so rather than refreshing a document that holds no links', function () {
		deliver('slidelinks', { message: { links: [] } });
		sent = [];
		told = [];
		links.updateAll();

		nodeassert.deepEqual(sent, []);
		nodeassert.equal(told.length, 1);
	});

	it('updates nothing from a view that cannot edit', function () {
		documentHoldsLinks();
		editable = false;
		links.updateAll();
		links.update(numbersPart);
		links.breakLink(numbersPart);

		nodeassert.deepEqual(sent, []);
		nodeassert.deepEqual(told, []);
	});

	it('reads one page again and leaves the rest of its source alone', function () {
		documentHoldsLinks();
		links.update(outlookPart);

		// The source writes the one slide out, and the update names the one
		// page the document reads from it.
		nodeassert.deepEqual(sent, [exportOf('Sales deck.odp', [outlookGuid])]);
		pagesStaged('sourceslides-1.odp');
		nodeassert.equal(
			sent[sent.length - 1],
			updateOf('Sales deck.odp', 'sourceslides-1.odp', 'slide', outlookPart),
		);

		// The answer of an update of the whole source is not the answer of
		// this one.
		refreshEnded('Sales deck.odp', 2);
		nodeassert.deepEqual(told, []);
		refreshEnded('Sales deck.odp', 1, 'slide', outlookPart);
		nodeassert.deepEqual(told, ['1 slide updated from Sales deck.odp.']);
	});

	it('names a source by its file name and never by its link', function () {
		const source = 'https://cloud.example/files/Quarterly%20plan.odp?token=1';
		const linked = {
			links: [
				{
					unit: 'slide',
					id: outlookPart,
					source: source,
					sourceId: outlookGuid,
					name: 'Outlook',
					slides: [outlookPart],
				},
			],
		};

		// The storage reports a name for the source.
		(app as any).remoteLinks = [
			{ name: 'Plan.odp', persistentLink: source, state: 'connected' },
		];
		deliver('slidelinks', { message: linked });
		sent = [];
		nodeassert.equal(links.getSourceName(source), 'Plan.odp');

		links.update(outlookPart);
		pagesStaged('sourceslides-1.odp');
		refreshEnded(source, 1, 'slide', outlookPart);
		nodeassert.deepEqual(told, ['1 slide updated from Plan.odp.']);

		// The storage reports no name, so the file name at the end of the link
		// stands for the source.
		(app as any).remoteLinks = [{ persistentLink: source, state: 'connected' }];
		nodeassert.equal(links.getSourceName(source), 'Quarterly plan.odp');

		// A presentation linked to the source recorded the name of its file.
		deliver('slidelinks', {
			message: {
				links: [
					{
						unit: 'presentation',
						id: 'presentation-1',
						source: source,
						name: 'Recorded plan.odp',
						slides: [outlookPart],
					},
				],
			},
		});
		nodeassert.equal(links.getSourceName(source), 'Recorded plan.odp');
	});

	it('leaves the answers of another document alone', function () {
		documentHoldsLinks();
		links.update(outlookPart);

		// The import pane may be reading a document of its own at the same time.
		deliver('remotedoccommandresult', {
			source: 'Support deck.odp',
			textMsg: 'exportslides: {"status":"staged","name":"other.odp"}',
		});
		nodeassert.deepEqual(sent, [exportOf('Sales deck.odp', [outlookGuid])]);
	});

	it('takes a page that left the list before its turn as up to date', function () {
		documentHoldsLinks();
		links.update(outlookPart);
		links.update(ticketsPart);
		pagesStaged('sourceslides-1.odp');

		// Another view refreshed or unlinked the page meanwhile, so the document
		// knows no page of that part any more. Nothing is wrong, and the next
		// refresh follows.
		deliver('slidelinkerror', {
			kind: 'notlinked',
			source: 'Sales deck.odp',
			unit: 'slide',
			id: outlookPart,
		});
		nodeassert.deepEqual(told, []);
		nodeassert.equal(
			sent[sent.length - 1],
			exportOf('Support deck.odp', [ticketsGuid]),
		);
	});

	it('reads the whole source over pages of it waiting on their own', function () {
		documentHoldsLinks();
		links.update(numbersPart);
		links.update(outlookPart);
		links.updateAll();

		pagesStaged('sourceslides-1.odp');
		refreshEnded('Sales deck.odp', 1, 'slide', numbersPart);
		pagesStaged('sourceslides-2.odp');
		refreshEnded('Sales deck.odp', 2);

		// The page in hand is read on its own, the one waiting is read with the
		// rest of its source, and then the other source follows.
		nodeassert.deepEqual(sent, [
			exportOf('Sales deck.odp', [numbersGuid]),
			updateOf('Sales deck.odp', 'sourceslides-1.odp', 'slide', numbersPart),
			salesExport,
			updateOf('Sales deck.odp', 'sourceslides-2.odp'),
			supportExport,
		]);
	});

	it('announces a list naming new parts once the part list holds them', function () {
		const fired: string[] = [];
		(app as any).events = {
			on: () => {},
			fire: (name: string) => fired.push(name),
		};
		// The view knows the parts of the list above; a refreshed page holds a
		// part it does not know until the next status message.
		let known = [numbersPart, outlookPart, ticketsPart];
		map._docLayer = {
			getIndexFromPart: (part: string) => (known.indexOf(part) >= 0 ? 0 : -1),
		};

		deliver('slidelinks', { message: list });
		nodeassert.deepEqual(fired, ['slidelink:changed']);

		deliver('slidelinks', {
			message: {
				links: [
					slideLink(unknownPart, 'Sales deck.odp', numbersGuid, 'Numbers'),
				],
			},
		});
		nodeassert.deepEqual(fired, ['slidelink:changed']);

		known = [unknownPart];
		deliver('updateparts', {});
		nodeassert.deepEqual(fired, ['slidelink:changed', 'slidelink:changed']);
		// The status that follows an ordinary change announces nothing more.
		deliver('updateparts', {});
		nodeassert.equal(fired.length, 2);
	});

	it('reads a page once when its source is already being refreshed', function () {
		documentHoldsLinks();
		links.updateAll();
		links.update(numbersPart);
		links.update(numbersPart);

		nodeassert.deepEqual(sent, [salesExport]);
	});

	it('says so rather than reading a page that is linked to nothing', function () {
		documentHoldsLinks();
		links.update(unknownPart);

		nodeassert.deepEqual(sent, []);
		nodeassert.equal(told.length, 1);
	});

	it('names the slides an update left as they were', function () {
		documentHoldsLinks();
		links.updateAll();
		pagesStaged('sourceslides-1.odp');

		// The file held nothing for the second page of the document.
		refreshEnded('Sales deck.odp', 1, undefined, undefined, [outlookPart]);
		nodeassert.deepEqual(told, [
			'1 slide updated from Sales deck.odp.',
			'Cannot update slide 2: the source lacks matching slide',
		]);
	});

	it('takes the link off a slide', function () {
		documentHoldsLinks();
		links.breakLink(numbersPart);
		// A page that is linked to nothing has nothing to take off.
		links.breakLink(unknownPart);
		nodeassert.deepEqual(sent, [
			'slidelink break unit=slide id=' + encodeURIComponent(numbersPart),
		]);
	});

	it('says so when the source could not be taken off a page', function () {
		documentHoldsLinks();
		deliver('slidelinkerror', {
			kind: 'failed',
			unit: 'slide',
			id: numbersPart,
		});
		nodeassert.deepEqual(told, ['Unlinking the slide failed.']);
	});

	it('tells whether the source of a page can be read', function () {
		(app as any).remoteLinks = [linkOf('Sales deck.odp', 'noaccess')];
		deliver('slidelinks', { message: list });

		nodeassert.equal(links.getSourceState(numbersPart), 'noaccess');
		nodeassert.equal(links.isUpdatable(numbersPart), false);
		// The storage named no document for this source.
		nodeassert.equal(links.getSourceState(ticketsPart), '');
		nodeassert.equal(links.isUpdatable(ticketsPart), false);

		(app as any).remoteLinks = remoteLinks('available');
		nodeassert.equal(links.getSourceState(numbersPart), 'available');
		nodeassert.equal(links.isUpdatable(numbersPart), true);
		// A page that is linked to nothing has no source to speak of.
		nodeassert.equal(links.getSourceState(unknownPart), '');
	});

	it('offers to update the pages of an idle source and marks them linked, not broken', function () {
		(app as any).remoteLinks = remoteLinks('idle');
		deliver('slidelinks', { message: list });

		nodeassert.equal(links.getSourceState(numbersPart), 'idle');
		nodeassert.equal(links.isUpdatable(numbersPart), true);
		nodeassert.equal(links.getLinkState(numbersPart), 'linked');
	});

	it('asks the server to look for the file of one source again', function () {
		sent = [];
		SlideImportSession.resolveRemoteLink('Q3 #1 100%.odp');

		// The link is a whole word of the command, so it carries no space of
		// its own and no character a command line reads.
		nodeassert.deepEqual(sent, [
			'remotelinkresolve source=Q3%20%231%20100%25.odp',
		]);
	});

	it('reads a page that follows a position from the whole deck', function () {
		// The page reads whichever slide stands third in the source, so the
		// source is asked for every slide rather than for one by identifier.
		deliver('slidelinks', {
			message: {
				links: [slideLink(numbersPart, 'Sales deck.odp', 'Slide 3', 'Slide 3')],
			},
		});
		sent = [];
		links.updateAll();
		nodeassert.deepEqual(sent, [exportOf('Sales deck.odp')]);
		// Such a page is never missing from its source.
		sourceInfo('Sales deck.odp', 'Opening');
		nodeassert.equal(links.isMissing(numbersPart), false);
		nodeassert.equal(links.getSourceSlideName(numbersPart), '');
	});

	it('names the slide a page came from as the source calls it now', function () {
		deliver('slidelinks', { message: list });
		nodeassert.equal(links.getSourceSlideName(numbersPart), '');

		// The source reports its slides, the first with no name of its own.
		sourceInfo('Sales deck.odp', 'Opening');
		nodeassert.equal(links.getSourceSlideName(numbersPart), 'Slide 1');
	});

	it('updates a linked section from the slides its source section holds now', function () {
		deliver('slidelinks', { message: sectionList });
		sent = [];

		// The document finds the section in the file by its identifier, so
		// the source writes its whole deck out, after the user agreed.
		links.update(openingSection);
		nodeassert.equal(confirmed.length, 1);
		nodeassert.ok(confirmed[0].indexOf('Sales deck.odp') >= 0);
		nodeassert.deepEqual(sent, [exportOf('Sales deck.odp')]);

		pagesStaged('staged.odp');
		nodeassert.equal(
			sent[1],
			updateOf('Sales deck.odp', 'staged.odp', 'section', openingSection, true),
		);

		// The answer for another section is not the answer of this update.
		refreshEnded(
			'Sales deck.odp',
			2,
			'section',
			'{4B1D2C3E-0002-4F00-8A00-1234567890AB}',
		);
		nodeassert.deepEqual(told, []);

		refreshEnded('Sales deck.odp', 2, 'section', openingSection);
		nodeassert.deepEqual(told, ['2 slides updated from Sales deck.odp.']);
	});

	// The document holds the section "Opening" with both of its slides linked
	// to the slides of the source section, under the hashes they had when
	// they were read, and the source reports the slides it holds now: one
	// outside any section, then those of "Opening" with the hashes given.
	function openingSectionReportsHashes(hashes: string[]): void {
		(app as any).remoteLinks = remoteLinks();
		deliver('remotelinks', { documents: (app as any).remoteLinks });
		deliver('slidelinks', {
			message: {
				links: [
					sectionLink(openingSection, [openingFirst, openingSecond]),
					{
						...slideLink(openingFirst, 'Sales deck.odp', numbersGuid, ''),
						parent: openingSection,
						sourceHash: numbersHash,
					},
					{
						...slideLink(openingSecond, 'Sales deck.odp', outlookGuid, ''),
						parent: openingSection,
						sourceHash: outlookHash,
					},
				],
			},
		});
		openingSectionAnswersHashes(hashes);
		sent = [];
		told = [];
	}

	// The sales deck answers with the hashes of the slides of "Opening", in
	// the order it holds them, after one slide outside any section.
	function openingSectionAnswersHashes(hashes: string[]): void {
		const guids = [numbersGuid, outlookGuid, ticketsGuid];
		deliver('remotedoccommandresult', {
			source: 'Sales deck.odp',
			textMsg:
				'slidecontenthashes: ' +
				JSON.stringify({
					slides: [
						{ guid: 'g0', hash: revisedHash, section: '' },
						...hashes.map((hash, index) => ({
							guid: guids[index],
							hash: hash,
							section: sourceOpening,
						})),
					],
				}),
		});
	}

	it('reads only the changed slide of a section that holds the slides of its source section', function () {
		openingSectionReportsHashes([numbersHash, revisedHash]);
		nodeassert.equal(links.isOutdated(openingSection), true);

		links.update(openingSection);
		nodeassert.deepEqual(sent, [hashesOf('Sales deck.odp')]);
		openingSectionAnswersHashes([numbersHash, revisedHash]);
		nodeassert.deepEqual(sent.slice(1), [
			exportOf('Sales deck.odp', [outlookGuid]),
		]);

		// The section keeps its slides, and the file is read for the slides
		// linked under it.
		pagesStaged('staged.odp');
		nodeassert.equal(
			sent[2],
			updateOf('Sales deck.odp', 'staged.odp', 'section', openingSection),
		);

		// The file holds nothing for the slide that was left out.
		refreshEnded('Sales deck.odp', 1, 'section', openingSection, [
			openingFirst,
		]);
		nodeassert.deepEqual(told, ['1 slide updated from Sales deck.odp.']);
	});

	it('counts a section as up to date when its slides are, whatever the time of its source', function () {
		openingSectionReportsHashes([numbersHash, outlookHash]);
		(app as any).remoteLinks = [
			{ ...linkOf('Sales deck.odp', 'connected'), lastModifiedTime: 'later' },
		];
		deliver('slidelinks', {
			message: {
				links: [
					{
						...sectionLink(openingSection, [openingFirst, openingSecond]),
						lastModifiedTime: 'earlier',
					},
					{
						...slideLink(openingFirst, 'Sales deck.odp', numbersGuid, ''),
						parent: openingSection,
						sourceHash: numbersHash,
					},
					{
						...slideLink(openingSecond, 'Sales deck.odp', outlookGuid, ''),
						parent: openingSection,
						sourceHash: outlookHash,
					},
				],
			},
		});
		openingSectionAnswersHashes([numbersHash, outlookHash]);
		sent = [];

		nodeassert.equal(links.isOutdated(openingSection), false);

		// An update asks for the hashes anew and has nothing to read.
		links.update(openingSection);
		openingSectionAnswersHashes([numbersHash, outlookHash]);
		nodeassert.deepEqual(sent, [hashesOf('Sales deck.odp')]);
		nodeassert.deepEqual(told, [
			'The slides of Sales deck.odp are up to date.',
		]);
	});

	it('reads the whole deck for a section whose source section holds another slide now', function () {
		openingSectionReportsHashes([numbersHash, outlookHash]);

		links.update(openingSection);
		openingSectionAnswersHashes([numbersHash, outlookHash, revisedHash]);
		nodeassert.deepEqual(sent.slice(1), [exportOf('Sales deck.odp')]);

		pagesStaged('staged.odp');
		nodeassert.equal(
			sent[2],
			updateOf('Sales deck.odp', 'staged.odp', 'section', openingSection, true),
		);
	});

	it('asks nothing when the slides of a section go in with the source', function () {
		// Every link of the source under no other link is refreshed by one
		// update, the section among them, so the question is asked once for
		// the source. The other source holds slides alone, which need no
		// question and are read by identifier, so it goes first.
		deliver('slidelinks', {
			message: { links: [...sectionList.links, ...list.links] },
		});
		sent = [];

		links.updateAll();
		nodeassert.equal(confirmed.length, 1);
		nodeassert.ok(confirmed[0].indexOf('Sales deck.odp') >= 0);
		nodeassert.deepEqual(sent, [supportExport]);

		pagesStaged('support.odp');
		refreshEnded('Support deck.odp', 1);
		nodeassert.equal(sent[2], exportOf('Sales deck.odp'));
		pagesStaged('staged.odp');
		nodeassert.equal(
			sent[3],
			updateOf('Sales deck.odp', 'staged.odp', undefined, undefined, true),
		);
	});

	it('asks no second time about a section already waiting for its update', function () {
		deliver('slidelinks', {
			message: { links: [...sectionList.links, ...list.links] },
		});
		sent = [];

		// The user agreed to the section from its own menu, and asks for every
		// link while that update is still out. The source is read whole, with
		// no further question, since the one section of it is agreed to.
		links.update(openingSection);
		links.updateAll();
		nodeassert.equal(confirmed.length, 1);
		nodeassert.deepEqual(sent, [exportOf('Sales deck.odp')]);

		pagesStaged('section.odp');
		refreshEnded('Sales deck.odp', 2, 'section', openingSection);
		nodeassert.deepEqual(sent.slice(2), [exportOf('Sales deck.odp')]);
	});

	it('refuses to update a section its source no longer holds', function () {
		deliver('slidelinks', { message: sectionList });
		nodeassert.equal(links.isMissing(openingSection), false);
		sourceInfo('Sales deck.odp', null);
		sent = [];

		nodeassert.equal(links.isMissing(openingSection), true);
		nodeassert.equal(links.getLinkState(openingSection), 'broken');
		nodeassert.equal(links.isUpdatable(openingSection), false);
		links.update(openingSection);
		nodeassert.deepEqual(confirmed, []);
		nodeassert.deepEqual(sent, []);
		nodeassert.equal(told.length, 1);
		nodeassert.ok(told[0].indexOf('no longer holds') >= 0);

		// The section can be updated again once the source holds it again.
		sourceInfo('Sales deck.odp', 'Opening');
		links.update(openingSection);
		nodeassert.deepEqual(sent, [exportOf('Sales deck.odp')]);
	});

	it('takes the link off a section, and off its slides when asked', function () {
		deliver('slidelinks', { message: sectionList });
		sent = [];

		links.breakLink(openingSection, false);
		links.breakLink(openingSection, true);
		nodeassert.deepEqual(sent, [
			'slidelink break unit=section id=' + encodeURIComponent(openingSection),
			'slidelink break unit=section id=' +
				encodeURIComponent(openingSection) +
				' deep=1',
		]);

		deliver('slidelinkerror', {
			kind: 'failed',
			unit: 'section',
			id: openingSection,
		});
		nodeassert.deepEqual(told, ['Unlinking the section failed.']);
	});

	it('offers Update Links in a document whose only links are sections', function () {
		deliver('slidelinks', { message: sectionList });
		nodeassert.equal(links.hasLinks(), true);
		nodeassert.equal(hidden, false);
		nodeassert.equal(itemShown.get('insert-update-slide-links'), true);
	});

	it('updates every linked section from Update Links after one question', function () {
		const second = sectionLink('{4B1D2C3E-0002-4F00-8A00-1234567890AB}', [
			numbersPart,
		]);
		deliver('slidelinks', {
			message: { links: [sectionList.links[0], second] },
		});
		sent = [];

		links.updateAll();
		nodeassert.equal(confirmed.length, 1);
		nodeassert.ok(confirmed[0].indexOf('2 linked sections') >= 0);
		nodeassert.deepEqual(sent, [exportOf('Sales deck.odp')]);
	});

	it('says which sources Update Links leaves as they are', function () {
		(app as any).remoteLinks = [linkOf('Sales deck.odp', 'noaccess')];
		deliver('slidelinks', { message: sectionList });
		sent = [];

		links.updateAll();
		nodeassert.deepEqual(confirmed, []);
		nodeassert.deepEqual(sent, []);
		nodeassert.deepEqual(told, [
			'You do not have access to Sales deck.odp, so its slides cannot be updated.',
		]);
	});

	it('drops a section update the user did not agree to', function () {
		// The user answers every question with Cancel.
		map.uiManager.showConfirmModal = (
			id: string,
			title: string,
			message: string,
			button: string,
			callback: () => void,
			hideCancel: boolean,
			cancel: () => void,
		) => {
			confirmed.push(message);
			cancel();
		};
		deliver('slidelinks', { message: sectionList });
		sent = [];

		links.update(openingSection);
		nodeassert.equal(confirmed.length, 1);
		nodeassert.deepEqual(sent, []);
	});

	it('reads the slides linked on their own when the section update is declined', function () {
		map.uiManager.showConfirmModal = (
			id: string,
			title: string,
			message: string,
			button: string,
			callback: () => void,
			hideCancel: boolean,
			cancel: () => void,
		) => {
			confirmed.push(message);
			cancel();
		};
		deliver('slidelinks', {
			message: { links: [...sectionList.links, ...list.links] },
		});
		sent = [];

		// The section keeps its slides, and the two slides of the same source
		// that are linked on their own are read one by one, the slide of the
		// section not among them.
		links.updateSource('Sales deck.odp');
		nodeassert.equal(confirmed.length, 1);
		nodeassert.deepEqual(sent, [exportOf('Sales deck.odp', [numbersGuid])]);
		pagesStaged('one.odp');
		refreshEnded('Sales deck.odp', 1, 'slide', numbersPart);
		nodeassert.deepEqual(sent.slice(2), [
			exportOf('Sales deck.odp', [outlookGuid]),
		]);
		pagesStaged('two.odp');
		refreshEnded('Sales deck.odp', 1, 'slide', outlookPart);
		nodeassert.equal(sent.length, 4);
	});

	it('lists the presentations of the document and names each by its file', function () {
		deliver('slidelinks', { message: presentationList });
		nodeassert.deepEqual(
			links.getPresentations().map((link) => link.id),
			[deckPresentation],
		);
		nodeassert.deepEqual(links.getLink(looseSection).parent, deckPresentation);

		// The storage names the file as it is called now while the source is
		// connected, and the link keeps the name it was read under otherwise.
		(app as any).remoteLinks = [
			{
				name: 'Sales deck 2027.odp',
				persistentLink: 'Sales deck.odp',
				state: 'connected',
			},
		];
		nodeassert.equal(
			links.getPresentationName(deckPresentation),
			'Sales deck 2027.odp',
		);
		(app as any).remoteLinks = remoteLinks('disconnected');
		nodeassert.equal(
			links.getPresentationName(deckPresentation),
			'Sales deck.odp',
		);
		// A section is named by nothing here, whatever its link records.
		nodeassert.equal(links.getPresentationName(openingSection), '');
		nodeassert.equal(links.getPresentationName(unknownPart), '');
	});

	it('keeps a presentation and the section of its loose slides while the source holds anything', function () {
		deliver('slidelinks', { message: presentationList });
		// The source lost its section "Opening". The presentation and the
		// section of the slides outside any section name nothing in the
		// source, so they hold as long as the source does.
		sourceInfo('Sales deck.odp', null);
		nodeassert.equal(links.isMissing(openingSection), true);
		nodeassert.equal(links.isMissing(looseSection), false);
		nodeassert.equal(links.isMissing(deckPresentation), false);
		nodeassert.equal(links.getLinkState(looseSection), 'connected');
		nodeassert.equal(links.getLinkState(deckPresentation), 'connected');
		nodeassert.equal(links.isUpdatable(deckPresentation), true);

		(app as any).remoteLinks = remoteLinks('missing');
		nodeassert.equal(links.getLinkState(looseSection), 'broken');
		nodeassert.equal(links.getLinkState(deckPresentation), 'broken');
		nodeassert.equal(links.isUpdatable(deckPresentation), false);
	});

	it('asks about the section of the loose slides in its own words', function () {
		deliver('slidelinks', { message: presentationList });
		sent = [];

		links.update(looseSection);
		nodeassert.equal(confirmed.length, 1);
		nodeassert.ok(confirmed[0].indexOf('outside its sections') >= 0);
		nodeassert.deepEqual(sent, [exportOf('Sales deck.odp')]);
	});

	it('updates a linked presentation after one question that names it', function () {
		deliver('slidelinks', { message: presentationList });
		sent = [];

		// Every slide of the presentation is replaced, so the user is asked
		// first, and the source writes its whole deck out.
		links.update(deckPresentation);
		nodeassert.equal(confirmed.length, 1);
		nodeassert.ok(confirmed[0].indexOf('linked presentation') >= 0);
		nodeassert.ok(confirmed[0].indexOf('Sales deck.odp') >= 0);
		nodeassert.deepEqual(sent, [exportOf('Sales deck.odp')]);

		pagesStaged('staged.odp');
		nodeassert.equal(
			sent[1],
			updateOf(
				'Sales deck.odp',
				'staged.odp',
				'presentation',
				deckPresentation,
				true,
			),
		);
		refreshEnded('Sales deck.odp', 3, 'presentation', deckPresentation);
		nodeassert.deepEqual(told, ['3 slides updated from Sales deck.odp.']);
	});

	it('reads only the changed slide of a presentation that holds the slides and sections of its source', function () {
		// Every slide of the presentation is linked to its source slide, in
		// the section it has in the source.
		(app as any).remoteLinks = remoteLinks();
		deliver('remotelinks', { documents: (app as any).remoteLinks });
		const linked = (part: string, guid: string, section: string): any => ({
			...slideLink(part, 'Sales deck.odp', guid, '', section),
			sourceHash: numbersHash,
		});
		deliver('slidelinks', {
			message: {
				links: [
					...presentationList.links.slice(0, 3),
					linked(loosePart, ticketsGuid, looseSection),
					linked(openingFirst, numbersGuid, openingSection),
					linked(openingSecond, outlookGuid, openingSection),
				],
			},
		});
		const sourceAnswers = (): void =>
			deliver('remotedoccommandresult', {
				source: 'Sales deck.odp',
				textMsg:
					'slidecontenthashes: ' +
					JSON.stringify({
						slides: [
							{ guid: ticketsGuid, hash: revisedHash, section: '' },
							{ guid: numbersGuid, hash: numbersHash, section: sourceOpening },
							{ guid: outlookGuid, hash: numbersHash, section: sourceOpening },
						],
					}),
			});
		sourceAnswers();
		sent = [];

		nodeassert.equal(links.isOutdated(deckPresentation), true);
		nodeassert.equal(links.isOutdated(openingSection), false);

		links.update(deckPresentation);
		sourceAnswers();
		nodeassert.deepEqual(sent, [
			hashesOf('Sales deck.odp'),
			exportOf('Sales deck.odp', [ticketsGuid]),
		]);
		pagesStaged('staged.odp');
		nodeassert.equal(
			sent[2],
			updateOf(
				'Sales deck.odp',
				'staged.odp',
				'presentation',
				deckPresentation,
			),
		);
	});

	it('asks once for a presentation, its sections included', function () {
		// The sections under the presentation are replaced along with it, so
		// the question counts the presentation alone.
		deliver('slidelinks', { message: presentationList });
		sent = [];
		links.updateAll();
		nodeassert.equal(confirmed.length, 1);
		nodeassert.ok(confirmed[0].indexOf('The linked presentation') >= 0);
		nodeassert.deepEqual(sent, [exportOf('Sales deck.odp')]);
	});

	it('counts the sections and presentations one update replaces', function () {
		// A section of the same source linked on its own goes with the
		// presentation in one refresh of the source, and the question counts
		// both.
		const alone = sectionLink('{4B1D2C3E-0002-4F00-8A00-1234567890AB}', [
			numbersPart,
		]);
		deliver('slidelinks', {
			message: { links: [...presentationList.links, alone] },
		});
		sent = [];
		links.updateAll();
		nodeassert.equal(confirmed.length, 1);
		nodeassert.ok(
			confirmed[0].indexOf('2 linked sections and presentations') >= 0,
		);
		nodeassert.deepEqual(sent, [exportOf('Sales deck.odp')]);
	});

	it('reads the slides linked on their own when the presentation update is declined', function () {
		map.uiManager.showConfirmModal = (
			id: string,
			title: string,
			message: string,
			button: string,
			callback: () => void,
			hideCancel: boolean,
			cancel: () => void,
		) => {
			confirmed.push(message);
			cancel();
		};
		deliver('slidelinks', {
			message: { links: [...presentationList.links, ...list.links] },
		});
		sent = [];

		// The presentation keeps its slides, the slide of its section among
		// them, and the slides of the same source linked on their own are
		// read one by one.
		links.updateSource('Sales deck.odp');
		nodeassert.equal(confirmed.length, 1);
		nodeassert.deepEqual(sent, [exportOf('Sales deck.odp', [numbersGuid])]);
	});

	it('takes the link off a presentation, and off everything in it when asked', function () {
		deliver('slidelinks', { message: presentationList });
		sent = [];

		links.breakLink(deckPresentation, false);
		links.breakLink(deckPresentation, true);
		nodeassert.deepEqual(sent, [
			'slidelink break unit=presentation id=' +
				encodeURIComponent(deckPresentation),
			'slidelink break unit=presentation id=' +
				encodeURIComponent(deckPresentation) +
				' deep=1',
		]);

		deliver('slidelinkerror', {
			kind: 'failed',
			unit: 'presentation',
			id: deckPresentation,
		});
		nodeassert.deepEqual(told, ['Unlinking the presentation failed.']);
	});

	it('knows the sources the document keeps with no slide linked', function () {
		deliver('slidelinks', {
			message: {
				links: list.links,
				sources: [
					{ source: 'Library.odp', name: 'Library.odp' },
					{ source: '', name: 'No link' },
					{ name: 'No source' },
				],
			},
		});
		nodeassert.equal(links.isKept('Library.odp'), true);
		nodeassert.equal(links.isKept('Sales deck.odp'), false);
		nodeassert.equal(links.isKept(''), false);
		// A kept source is no link, and slides linked on their own are no
		// link to the whole of their source.
		nodeassert.equal(links.countSlidesFrom('Library.odp'), 0);
		nodeassert.equal(links.isLinkedAsWhole('Sales deck.odp'), false);

		// The next list replaces the kept sources.
		deliver('slidelinks', { message: list });
		nodeassert.equal(links.isKept('Library.odp'), false);
	});
	// The section "Opening" of the sales deck once more, its two slides each
	// linked to a source slide by its identifier under the content hash it
	// recorded. The slides given are marked as edited.
	const firstSourceSlide = '{7B2D42C1-0011-4D6C-8F88-3A4E5B6C7D8E}';
	const secondSourceSlide = '{7B2D42C1-0012-4D6C-8F88-3A4E5B6C7D8E}';
	const checking =
		'Checking Sales deck.odp for changes made in this presentation.';

	// A content hash: 32 digits for what a slide holds of its own, then 32
	// for its master page.
	function hashOf(own: string, design: string = 'd'): string {
		return own.repeat(32) + design.repeat(32);
	}

	function hashedSection(edited: string[]): any[] {
		return [
			sectionLink(openingSection, [openingFirst, openingSecond]),
			{
				...slideLink(
					openingFirst,
					'Sales deck.odp',
					firstSourceSlide,
					'',
					openingSection,
				),
				sourceHash: hashOf('1'),
				edited: edited.indexOf(openingFirst) >= 0,
			},
			{
				...slideLink(
					openingSecond,
					'Sales deck.odp',
					secondSourceSlide,
					'',
					openingSection,
				),
				sourceHash: hashOf('2'),
				edited: edited.indexOf(openingSecond) >= 0,
			},
		];
	}

	// The document holds the given links, and its slides are the two slides
	// of the section, then the tickets slide.
	function documentHoldsEdited(entries: any[]): void {
		(app as any).impress = {
			partList: [openingFirst, openingSecond, ticketsPart].map((part) => ({
				part: part,
			})),
			getIndexFromPart: (part: string) =>
				[openingFirst, openingSecond, ticketsPart].indexOf(part),
		};
		deliver('slidelinks', { message: { links: entries } });
		sent = [];
		told = [];
	}

	// The sales deck answers the content hash of each slide of "Opening". A
	// slide whose hash is null is one the deck no longer holds.
	function salesSlidesHash(first: string | null, second: string | null): void {
		const slides: any[] = [];
		if (first !== null)
			slides.push({
				guid: firstSourceSlide,
				hash: first,
				section: sourceOpening,
			});
		if (second !== null)
			slides.push({
				guid: secondSourceSlide,
				hash: second,
				section: sourceOpening,
			});
		deliver('remotedoccommandresult', {
			source: 'Sales deck.odp',
			textMsg: 'slidecontenthashes: ' + JSON.stringify({ slides: slides }),
		});
	}

	it('knows which slides were edited here', function () {
		documentHoldsEdited(hashedSection([openingSecond]));
		nodeassert.equal(links.getLink(openingSecond).edited, true);
		nodeassert.equal(links.getLink(openingFirst).edited, false);
		nodeassert.equal(links.getLink(openingSection).edited, false);
	});

	it('asks a plain question and checks nothing when no slide of a section was edited', function () {
		documentHoldsEdited(hashedSection([]));

		links.update(openingSection);
		nodeassert.deepEqual(confirmed, [
			'The section will hold the slides that its section in Sales deck.odp holds now.',
		]);
		nodeassert.deepEqual(warned, []);
		nodeassert.deepEqual(told, []);
		// The update itself asks the source for its hashes, as every update does.
		nodeassert.deepEqual(sent, [hashesOf('Sales deck.odp')]);
	});

	it('updates after a plain question when the edited slide did not change in the source', function () {
		documentHoldsEdited(hashedSection([openingSecond]));

		// The source is asked for its hashes first, and the user is asked
		// nothing until they are in.
		links.update(openingSection);
		nodeassert.deepEqual(confirmed, []);
		nodeassert.deepEqual(told, [checking]);
		nodeassert.deepEqual(sent, [hashesOf('Sales deck.odp')]);

		// The first slide changed in the source and the edited one did not, so
		// nothing made here is lost and the update leaves the edited slide.
		salesSlidesHash(hashOf('3'), hashOf('2'));
		nodeassert.deepEqual(untold, [checking]);
		nodeassert.deepEqual(confirmed, [
			'The section will hold the slides that its section in Sales deck.odp holds now.',
		]);
		nodeassert.deepEqual(warned, []);

		// The update asks for the hashes once more, and then for the changed
		// slide alone.
		nodeassert.deepEqual(sent.slice(1), [hashesOf('Sales deck.odp')]);
		salesSlidesHash(hashOf('3'), hashOf('2'));
		nodeassert.deepEqual(sent.slice(2), [
			exportOf('Sales deck.odp', [firstSourceSlide]),
		]);
		pagesStaged('update.odp');
		nodeassert.equal(
			sent[3],
			updateOf('Sales deck.odp', 'update.odp', 'section', openingSection),
		);
	});

	it('warns of an edited slide whose source slide changed, and updates when the user agrees', function () {
		documentHoldsEdited(hashedSection([openingSecond]));

		links.update(openingSection);
		salesSlidesHash(hashOf('1'), hashOf('4'));

		// The warning names the slide by its number, and Enter leaves the
		// slide as it is: Cancel holds the focus.
		nodeassert.deepEqual(confirmed, []);
		nodeassert.equal(warned.length, 1);
		nodeassert.equal(
			warned[0].message,
			'Slide 2 was changed in this presentation and differs from Sales deck.odp. The update replaces it, and the change made here will be lost.',
		);
		nodeassert.equal(warned[0].focus, 'response-cancel');
		nodeassert.deepEqual(
			warned[0].buttons.map((button: any) => button.text),
			['Cancel', 'Compare', 'Update'],
		);

		// The user agreed, so the update reads the changed slide.
		salesSlidesHash(hashOf('1'), hashOf('4'));
		nodeassert.deepEqual(sent.slice(2), [
			exportOf('Sales deck.odp', [secondSourceSlide]),
		]);
		pagesStaged('update.odp');
		nodeassert.equal(
			sent[3],
			updateOf('Sales deck.odp', 'update.odp', 'section', openingSection),
		);
	});

	it('warns of an edited slide whose source slide changed its master page while the one here does not follow it', function () {
		const entries = hashedSection([openingSecond]);
		entries[2] = { ...entries[2], master: 'master-here' };
		documentHoldsEdited(entries);

		links.update(openingSection);
		salesSlidesHash(hashOf('1'), hashOf('2', 'e'));
		nodeassert.equal(warned.length, 1);
	});

	it('warns that the update removes an edited slide whose source slide left the section', function () {
		documentHoldsEdited(hashedSection([openingSecond]));

		links.update(openingSection);
		salesSlidesHash(hashOf('1'), null);
		nodeassert.equal(
			warned[0].message,
			'Slide 2 was changed in this presentation and Sales deck.odp no longer holds it. The update removes it.',
		);

		// The section holds other slides than its source section now, so the
		// source writes out its whole deck.
		salesSlidesHash(hashOf('1'), null);
		nodeassert.deepEqual(sent.slice(2), [exportOf('Sales deck.odp')]);
		pagesStaged('update.odp');
		nodeassert.equal(
			sent[3],
			updateOf('Sales deck.odp', 'update.odp', 'section', openingSection, true),
		);
	});

	it('leaves the slides as they are when the user cancels the warning', function () {
		warningAnswer = 'response-cancel';
		documentHoldsEdited(hashedSection([openingSecond]));

		links.update(openingSection);
		salesSlidesHash(hashOf('1'), hashOf('4'));
		nodeassert.equal(warned.length, 1);
		nodeassert.deepEqual(sent, [hashesOf('Sales deck.odp')]);
	});

	it('offers no comparison on a tablet or a phone', function () {
		desktop = false;
		documentHoldsEdited(hashedSection([openingSecond]));

		links.update(openingSection);
		salesSlidesHash(hashOf('1'), hashOf('4'));
		nodeassert.deepEqual(
			warned[0].buttons.map((button: any) => button.text),
			['Cancel', 'Update'],
		);
	});

	// The tickets slide linked on its own to the support deck under a content
	// hash, and edited here.
	function editedAlone(): any[] {
		return [
			{
				...slideLink(ticketsPart, 'Support deck.odp', ticketsGuid, 'Tickets'),
				sourceHash: hashOf('t'),
				edited: true,
			},
		];
	}

	function supportSlideHash(hash: string): void {
		deliver('remotedoccommandresult', {
			source: 'Support deck.odp',
			textMsg:
				'slidecontenthashes: ' +
				JSON.stringify({
					slides: [{ guid: ticketsGuid, hash: hash, section: '' }],
				}),
		});
	}

	it('warns before it replaces an edited slide linked on its own', function () {
		documentHoldsEdited(editedAlone());

		links.update(ticketsPart);
		nodeassert.deepEqual(sent, [hashesOf('Support deck.odp')]);
		supportSlideHash(hashOf('u'));
		nodeassert.equal(
			warned[0].message,
			'Slide 3 was changed in this presentation and differs from Support deck.odp. The update replaces it, and the change made here will be lost.',
		);
		// A slide link updated on its own is read whatever its hash.
		nodeassert.deepEqual(sent.slice(1), [
			exportOf('Support deck.odp', [ticketsGuid]),
		]);
	});

	it('updates an edited slide linked on its own with no question when its source slide did not change', function () {
		documentHoldsEdited(editedAlone());

		links.update(ticketsPart);
		supportSlideHash(hashOf('t'));
		nodeassert.deepEqual(warned, []);
		nodeassert.deepEqual(confirmed, []);
		nodeassert.deepEqual(sent.slice(1), [
			exportOf('Support deck.odp', [ticketsGuid]),
		]);
	});

	// The reports of applied decisions, by their text.
	let reported: string[];

	// A mode that records what it is told. It shows every list of conflicts
	// that holds one, until shows is set to false.
	function fakeMode(): any {
		reported = [];
		map.uiManager.showInfoModal = (id: string, title: string, text: string) =>
			reported.push(text);
		const mode: any = {
			opened: [],
			busy: [],
			shown: [],
			closed: 0,
			shows: true,
			open: (conflicts: any[], left: () => void, apply: any) => {
				mode.opened.push(conflicts);
				mode.left = left;
				mode.apply = apply;
				return true;
			},
			// The mode takes a wait it is in already as no change.
			setBusy: (text: string) => {
				if (text !== mode.busy[mode.busy.length - 1]) mode.busy.push(text);
			},
			changedWhileBusy: false,
			updateChangedWhileBusy: () => mode.changedWhileBusy,
			setConflicts: (conflicts: any[], said: string) => {
				mode.shown.push({
					parts: conflicts.map((one) => one.part),
					said: said,
				});
				return mode.shows && conflicts.length > 0;
			},
			close: () => mode.closed++,
			afterClose: (callback: () => void) => callback(),
		};
		(links as any).compare = mode;
		return mode;
	}

	// The user asks for an update of the section with both slides edited, and
	// both changed in the source, and compares them.
	function comparingBoth(): any {
		warningAnswer = 'response-compare';
		documentHoldsEdited(hashedSection([openingFirst, openingSecond]));
		const mode = fakeMode();
		links.update(openingSection);
		salesSlidesHash(hashOf('3'), hashOf('4'));
		sent = [];
		told = [];
		return mode;
	}

	it('compares the slides whose source slides changed', function () {
		const mode = comparingBoth();
		nodeassert.equal(mode.opened.length, 1);
		nodeassert.deepEqual(
			mode.opened[0].map((conflict: any) => [conflict.part, conflict.state]),
			[
				[openingFirst, 'changed'],
				[openingSecond, 'changed'],
			],
		);
		nodeassert.equal(mode.opened[0][1].sourceId, secondSourceSlide);
		nodeassert.deepEqual(sent, []);
	});

	it('applies the decisions as one update that keeps the slides to keep', function () {
		const mode = comparingBoth();

		mode.apply(
			new Map([
				[openingFirst, 'update'],
				[openingSecond, 'keep'],
			]),
		);
		nodeassert.deepEqual(mode.busy, [
			'Updating the slides of Sales deck.odp...',
		]);
		nodeassert.deepEqual(sent, [hashesOf('Sales deck.odp')]);
		salesSlidesHash(hashOf('3'), hashOf('4'));
		// The kept slide is written out as well, so its link records the hash
		// of its source slide.
		nodeassert.deepEqual(sent.slice(1), [
			exportOf('Sales deck.odp', [firstSourceSlide, secondSourceSlide]),
		]);
		pagesStaged('apply.odp');
		nodeassert.equal(
			sent[2],
			updateOf('Sales deck.odp', 'apply.odp', 'section', openingSection) +
				' keepslides=' +
				encodeURIComponent(openingSecond),
		);
		nodeassert.equal(mode.closed, 0);

		refreshEnded('Sales deck.odp', 1, 'section', openingSection);
		nodeassert.equal(mode.closed, 1);
		nodeassert.deepEqual(reported, [
			'1 slide updated from Sales deck.odp. Slide 2 was kept as it is here.',
		]);
		nodeassert.deepEqual(told, []);
	});

	it('reads the conflicts again when the document refuses a slide to keep, and applies nothing', function () {
		const mode = comparingBoth();
		mode.apply(
			new Map([
				[openingFirst, 'keep'],
				[openingSecond, 'keep'],
			]),
		);
		salesSlidesHash(hashOf('3'), hashOf('4'));
		pagesStaged('apply.odp');
		sent = [];

		deliver('slidelinkerror', {
			kind: 'keep',
			source: 'Sales deck.odp',
			unit: 'section',
			id: openingSection,
		});
		nodeassert.deepEqual(told, [checking]);
		nodeassert.deepEqual(sent, [hashesOf('Sales deck.odp')]);

		// The first slide no longer differs, and the second one still does.
		salesSlidesHash(hashOf('1'), hashOf('4'));
		nodeassert.deepEqual(mode.shown.slice(-1), [
			{
				parts: [openingSecond],
				said: 'The slides changed while you compared. Check the decisions and apply again.',
			},
		]);
		nodeassert.equal(sent.length, 1);
		nodeassert.equal(mode.closed, 0);
	});

	it('leaves the slides as they are when the user leaves the comparison', function () {
		const mode = comparingBoth();
		mode.left();
		nodeassert.deepEqual(sent, []);
		nodeassert.deepEqual(reported, []);
	});
});
