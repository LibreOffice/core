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

/*
 * SlideLinkCompare - the mode that shows, before linked slides are updated, each slide that was
 * changed in this presentation beside the slide its source holds now, so that the user decides
 * slide by slide.
 *
 * The mode covers the document area. A rail on its left lists the slides of this presentation
 * by number, and the slides with a conflict are the entries of the rail that can be chosen.
 * Beside the rail a header names the mode and the source, the two slides stand side by side,
 * a bar holds the decisions, and a status line says where the user is and how much is left.
 *
 * A decision is staged: it is recorded here, and the document stays as it is. A slide is
 * marked to be updated from its source, or to be kept as it is here, or it has no decision.
 * A slide the source no longer holds has no source slide to show, and its update removes it.
 * Once every slide has a decision, Apply hands the decisions over to be carried out. The mode
 * stays open and busy while that runs, and closes when nothing is left to compare. Leaving
 * the mode drops the decisions, after a question when some are staged.
 *
 * The conflicts can change while the mode is open: a slide is deleted or moved, a link ends,
 * a further slide is edited. The mode then shows the conflicts it is given anew, keeps the
 * decision of each slide that is still a conflict, and takes back a staged update of a slide
 * whose content changed again.
 *
 * The slide of this presentation is drawn by the document. The source slide is drawn by the
 * source itself, over the live link this document holds to it, so it shows in the design and
 * the size of the source.
 */

/* global app _ JSDialog */

// What the user decided for one conflict: 'update' takes the source slide, or removes a slide
// the source no longer holds, 'keep' leaves the slide as it is here, and an empty string is
// no decision.
type SlideLinkDecision = '' | 'update' | 'keep';

// One conflict of the mode.
interface SlideLinkCompareEntry {
  conflict: SlideLinkConflict;
  // The number of the slide in this presentation, counted from one.
  slideNumber: number;
  decision: SlideLinkDecision;
}

class SlideLinkCompare {
  // The width in CSS pixels that the two slides are asked for.
  private static readonly pictureWidth = 800;
  // The identifier of the request for the slide of this presentation. The requests for source
  // slides count up from it. A source answers a request with a whole number as a preview, and
  // these lie above the number of slides any presentation holds.
  public static readonly firstPictureId = 1000000;

  private map: any;
  private links: SlideLinks;
  // The conflicts on show, in slide order. Empty while the mode is closed.
  private entries: SlideLinkCompareEntry[] = [];
  // The index of the conflict on show.
  private current: number = 0;
  private opened: boolean = false;
  // The element of the mode, or null while it is not in the page.
  private element: HTMLElement | null = null;
  // Whether the element in the page was built for an earlier set of conflicts.
  private stale: boolean = false;
  // The elements the mode made inert, which take part again when it closes.
  private madeInert: HTMLElement[] = [];
  // Called once when the user leaves the mode.
  private onExit: (() => void) | null = null;
  // Called with the decisions, by part, when the user applies them.
  private onApply:
    ((decisions: Map<string, SlideLinkDecision>) => void) | null = null;
  // What the mode is waiting for, as the status line says it, or an empty string. While it
  // waits, nothing in it but Exit can be pressed.
  private busy: string = '';
  // Whether the rail in the page was built for other slides or conflicts.
  private railStale: boolean = false;
  // The slides and the conflicts the rail in the page was built for, as one text.
  private railKey: string = '';
  // Whether the slide of this presentation on show changed since its picture was asked for.
  private deckStale: boolean = false;
  // The sources the mode asked to be connected and that have not listed their slides since.
  private connecting: Set<string> = new Set();
  // What waits for the mode to be out of the page.
  private afterRemoval: (() => void)[] = [];
  // Whether a task that brings the page in step with the state is waiting.
  private pending: boolean = false;
  // Whether the entry of the conflict on show takes the focus at the next draw.
  private focusRail: boolean = false;
  // The identifier of the source slide on show, which a request for its picture carries.
  private pictureId: number = SlideLinkCompare.firstPictureId;
  // The picture of the source slide on show, as a data URL, or an empty string.
  private sourcePicture: string = '';
  // What stands in place of the source slide while no picture of it is on show.
  private sourceNote: string = '';
  // Whether the source slide on show was asked of its source.
  private sourceAsked: boolean = false;
  // Whether the mode waits for updates of the document, which change slides themselves.
  private updating: boolean = false;
  // The parts whose content changed while the mode waited for something other than an
  // update. An empty string stands for every part.
  private changedWhileBusy: Set<string> = new Set();
  // Whether the question about leaving with decisions staged is open.
  private leaveAsked: boolean = false;
  // Whether the picture of the source slide on show was asked for a second time, because
  // the first one could not be drawn.
  private sourceAskedAgain: boolean = false;
  // The size in device pixels that the source slide on show was asked for.
  private sourceSize: [number, number] = [0, 0];
  // The picture of the slide of this presentation on show, or an empty string.
  private deckPicture: string = '';
  // What the last action came to, said in the status line before the position.
  private said: string = '';

  constructor(map: any, links: SlideLinks) {
    this.map = map;
    this.links = links;

    map.on('remotedoccommandresult', this.onRemoteResult, this);
    map.on('tilepreview', this.onDeckPicture, this);
    map.on('invalidatepart', this.onPartInvalid, this);
    app.events.on('slidelink:changed', this.onLinksChanged.bind(this));
  }

  public isOpen(): boolean {
    return this.opened;
  }

  // The decisions staged so far, by the part of each slide.
  public getDecisions(): Map<string, SlideLinkDecision> {
    const decisions = new Map<string, SlideLinkDecision>();
    for (const entry of this.entries)
      decisions.set(entry.conflict.part, entry.decision);
    return decisions;
  }

  // Whether the mode has anything to show for the given conflicts: a slide this view lists.
  public static canShow(conflicts: SlideLinkConflict[]): boolean {
    return conflicts.some(
      (conflict) => SlideLinks.numberOfPart(conflict.part) > 0,
    );
  }

  // The entries for the given conflicts, in slide order. A conflict whose slide this view
  // does not list is left out. A conflict that is among the earlier entries in the same
  // state keeps its decision.
  private static entriesOf(
    conflicts: SlideLinkConflict[],
    earlier: SlideLinkCompareEntry[],
  ): SlideLinkCompareEntry[] {
    return conflicts
      .map((conflict) => {
        const known = earlier.find(
          (entry) =>
            entry.conflict.part === conflict.part &&
            entry.conflict.state === conflict.state,
        );
        return {
          conflict: conflict,
          slideNumber: SlideLinks.numberOfPart(conflict.part),
          decision: known ? known.decision : ('' as SlideLinkDecision),
        };
      })
      .filter((entry) => entry.slideNumber > 0)
      .sort((one, other) => one.slideNumber - other.slideNumber);
  }

  // The slides and the conflicts the rail lists, as one text that differs when they do.
  private keyOfRail(): string {
    return (
      this.slideCount() +
      ' ' +
      this.entries
        .map((entry) => entry.slideNumber + ':' + entry.conflict.part)
        .join(' ')
    );
  }

  // Opens the mode on the given conflicts, with no decision made. A conflict whose slide this
  // view does not list is left out. onExit is called once when the user leaves the mode, and
  // onApply each time the user applies the decisions. False when the mode did not open: it is
  // open already, or no conflict is left to show.
  public open(
    conflicts: SlideLinkConflict[],
    onExit: () => void,
    onApply?: (decisions: Map<string, SlideLinkDecision>) => void,
  ): boolean {
    if (this.opened) return false;
    const entries = SlideLinkCompare.entriesOf(conflicts, []);
    if (entries.length === 0) return false;

    this.entries = entries;
    this.current = 0;
    this.opened = true;
    this.stale = this.element !== null;
    this.railStale = false;
    this.railKey = this.keyOfRail();
    this.onExit = onExit;
    this.onApply = onApply || null;
    this.busy = '';
    this.focusRail = true;
    this.said = '';
    this.askForPictures();
    this.schedule();
    return true;
  }

  // Shows the given conflicts in place of the ones on show, with the slide numbers of now.
  // The conflict on show stays on show while it is among them. The status line says the
  // given sentence, or that changes are gone when some are. False when no conflict is left
  // to show, and the mode then stays as it is.
  public setConflicts(conflicts: SlideLinkConflict[], said: string): boolean {
    if (!this.opened) return false;
    const entries = SlideLinkCompare.entriesOf(conflicts, this.entries);
    if (entries.length === 0) return false;

    const shown = this.entries[this.current].conflict;
    const lost = this.entries.filter(
      (entry) =>
        !entries.some((one) => one.conflict.part === entry.conflict.part),
    ).length;
    let index = entries.findIndex(
      (entry) => entry.conflict.part === shown.part,
    );
    const other = index < 0 || entries[index].conflict.state !== shown.state;
    if (index < 0) index = Math.min(this.current, entries.length - 1);
    this.entries = entries;
    this.current = index;

    if (said) this.said = said;
    else if (lost === 1)
      this.said = _('1 change is no longer there to compare.');
    else if (lost > 1)
      this.said = _('{0} changes are no longer there to compare.').replace(
        '{0}',
        String(lost),
      );
    const key = this.keyOfRail();
    if (key !== this.railKey) {
      this.railKey = key;
      this.railStale = true;
      // A sentence about an earlier decision names a slide number of before.
      if (!said && lost === 0) this.said = '';
    }
    if (other) this.askForPictures();
    this.schedule();
    return true;
  }

  // Says what the mode is waiting for, and nothing in it but Exit can be pressed meanwhile.
  // An empty string ends the wait. updating says that the wait is for updates of the
  // document. A slide whose content changed during any other wait has a staged update taken
  // back when the wait ends.
  public setBusy(busy: string, updating: boolean = false): void {
    if (!this.opened || busy === this.busy) return;
    if (this.busy !== '' && busy === '') this.focusRail = true;
    this.busy = busy;
    this.updating = busy !== '' && updating;
    if (this.updating) this.changedWhileBusy.clear();
    if (busy === '') {
      const changed = Array.from(this.changedWhileBusy);
      this.changedWhileBusy.clear();
      for (const part of changed) this.takeBackUpdate(part);
    }
    this.schedule();
  }

  // Whether the content of a slide with an update staged changed during the wait of now.
  public updateChangedWhileBusy(): boolean {
    return this.entries.some(
      (entry) =>
        entry.decision === 'update' &&
        (this.changedWhileBusy.has('') ||
          this.changedWhileBusy.has(entry.conflict.part)),
    );
  }

  // Leaves the mode. The staged decisions are dropped, so with a decision staged the user is
  // asked first, and Stay holds the focus. A mode that waits is left at once, which ends the
  // wait and nothing else.
  public exit(): void {
    if (!this.opened) return;
    if (this.busy !== '') {
      this.leave();
      return;
    }
    const staged = this.entries.filter((entry) => entry.decision !== '').length;
    if (staged === 0) {
      this.leave();
      return;
    }
    this.leaveAsked = true;
    this.map.uiManager.showModalWithCustomButtons(
      'slidelink-compare-leave',
      _('Leave without applying?'),
      staged === 1 ?
        _('The decision for 1 slide will be dropped, and no slide is updated.')
      : _(
          'The decisions for {0} slides will be dropped, and no slide is updated.',
        ).replace('{0}', String(staged)),
      false,
      [
        { id: 'response-cancel', text: _('Stay') },
        { id: 'response-ok', text: _('Leave') },
      ],
      [
        {
          id: 'response-cancel',
          func_: () => {
            this.leaveAsked = false;
            this.focusRail = true;
            this.schedule();
          },
        },
        {
          id: 'response-ok',
          func_: () => {
            this.leaveAsked = false;
            this.leave();
          },
        },
      ],
      undefined,
      'response-cancel',
    );
  }

  // Closes the mode on the word of the user and drops the staged decisions.
  private leave(): void {
    if (!this.opened) return;
    const onExit = this.onExit;
    this.close();
    if (onExit) onExit();
  }

  // Closes the mode and drops the staged decisions.
  public close(): void {
    if (!this.opened) return;
    this.opened = false;
    this.entries = [];
    this.connecting.clear();
    this.busy = '';
    this.updating = false;
    this.changedWhileBusy.clear();
    // The question about leaving has nothing left to ask.
    if (this.leaveAsked) {
      this.leaveAsked = false;
      this.map.uiManager.closeModal(
        this.map.uiManager.generateModalId('slidelink-compare-leave'),
        true,
      );
    }
    this.sourcePicture = '';
    this.deckPicture = '';
    this.onExit = null;
    this.onApply = null;
    this.schedule();
  }

  // Calls the given function once the mode is out of the page and the focus is back in the
  // document, or at once when the mode is not in the page.
  public afterClose(callback: () => void): void {
    if (this.opened || !this.element) callback();
    else this.afterRemoval.push(callback);
  }

  // Hands the decisions over to be carried out, once every conflict has one.
  public apply(): void {
    if (!this.opened || this.busy !== '') return;
    const left = this.entries.filter((entry) => entry.decision === '').length;
    if (left > 0) {
      this.said =
        left === 1 ?
          _('1 change has no decision yet. Decide it before you apply.')
        : _(
            '{0} changes have no decision yet. Decide them before you apply.',
          ).replace('{0}', String(left));
      this.schedule();
      return;
    }
    if (this.onApply) this.onApply(this.getDecisions());
  }

  // Shows the conflict of the given index, when there is one.
  public show(index: number): void {
    if (!this.opened || this.busy !== '') return;
    if (index < 0 || index >= this.entries.length) return;
    if (index === this.current) return;
    this.current = index;
    this.said = '';
    this.askForPictures();
    this.schedule();
  }

  public showPrevious(): void {
    this.show(this.current - 1);
  }

  public showNext(): void {
    this.show(this.current + 1);
  }

  // Stages a decision for the conflict on show and goes on to the next conflict that has
  // none.
  public decide(decision: 'update' | 'keep'): void {
    if (!this.opened || this.busy !== '') return;
    const entry = this.entries[this.current];
    entry.decision = decision;
    const said = SlideLinkCompare.decisionSentence(entry);

    const next = this.nextUndecided();
    if (next >= 0) this.show(next);
    this.said = said;
    this.schedule();
  }

  // Stages an update for every conflict that has no decision yet.
  public updateAll(): void {
    if (!this.opened || this.busy !== '') return;
    let marked = 0;
    for (const entry of this.entries)
      if (entry.decision === '') {
        entry.decision = 'update';
        marked++;
      }
    this.said =
      marked === 0 ? _('Every slide has a decision already.')
      : marked === 1 ? _('1 more slide will be updated.')
      : _('{0} more slides will be updated.').replace('{0}', String(marked));
    this.schedule();
  }

  // The index of the first conflict after the one on show that has no decision, then of the
  // first one before it, or -1 when every conflict has one.
  private nextUndecided(): number {
    const count = this.entries.length;
    for (let step = 1; step < count; step++) {
      const index = (this.current + step) % count;
      if (this.entries[index].decision === '') return index;
    }
    return -1;
  }

  // What the decision of an entry means for its slide, as one sentence.
  private static decisionSentence(entry: SlideLinkCompareEntry): string {
    const text =
      entry.decision === 'keep' ? _('Slide {0} will be kept as it is here.')
      : entry.conflict.state === 'gone' ? _('Slide {0} will be removed.')
      : _('Slide {0} will be updated from the source.');
    return text.replace('{0}', String(entry.slideNumber));
  }

  // The name of a rail entry, which says the slide, its conflict and its decision.
  private static entryLabel(entry: SlideLinkCompareEntry): string {
    const text =
      entry.decision === 'keep' ? _('Slide {0}, will be kept')
      : entry.decision === 'update' ?
        entry.conflict.state === 'gone' ?
          _('Slide {0}, will be removed')
        : _('Slide {0}, will be updated')
      : entry.conflict.state === 'gone' ?
        _('Slide {0}, no longer in the source, not decided')
      : _('Slide {0}, changed here, not decided');
    return text.replace('{0}', String(entry.slideNumber));
  }

  // Where the user is and how much is left, as the status line says it.
  private statusText(): string {
    const entry = this.entries[this.current];
    const decided = this.entries.filter((one) => one.decision !== '').length;
    const position = _('Slide {0} of {1}.')
      .replace('{0}', String(entry.slideNumber))
      .replace('{1}', String(this.slideCount()));
    const progress = _('{0} decided, {1} left.')
      .replace('{0}', String(decided))
      .replace('{1}', String(this.entries.length - decided));
    return (this.said ? this.said + ' ' : '') + position + ' ' + progress;
  }

  // How many slides this presentation holds, as far as this view lists them.
  private slideCount(): number {
    const list = (app.impress && app.impress.partList) || [];
    const last = this.entries[this.entries.length - 1].slideNumber;
    return Math.max(list.length, last);
  }

  // Asks for the two pictures of the conflict on show.
  private askForPictures(): void {
    this.deckPicture = '';
    this.askForDeckPicture();
    this.askForSourcePicture();
  }

  // Asks the document for the picture of the slide on show, whether or not the slide sorter
  // has that slide in view.
  private askForDeckPicture(): void {
    this.deckStale = false;
    this.map.getPreview(
      SlideLinkCompare.firstPictureId,
      this.entries[this.current].slideNumber - 1,
      SlideLinkCompare.pictureWidth,
      SlideLinkCompare.pictureWidth,
      { autoUpdate: false, always: true },
    );
  }

  // The content of a slide changed, or of every slide when no part is named. A conflict
  // that was to be updated was decided on other content, so its decision is taken back. The
  // picture of the slide on show is drawn again. The updates the mode waits for change
  // slides themselves, so nothing is taken back while it waits for them. A change during
  // any other wait is handled when the wait ends.
  private onPartInvalid(e: { part?: string }): void {
    if (!this.opened) return;
    if (this.busy !== '') {
      if (!this.updating) this.changedWhileBusy.add(e.part || '');
      return;
    }
    this.takeBackUpdate(e.part || '');
    this.schedule();
  }

  // Takes back the staged update of the conflict of the given part, or of every conflict
  // for an empty string, and has the picture of the slide on show drawn again.
  private takeBackUpdate(part: string): void {
    this.entries.forEach((entry, index) => {
      if (part && part !== entry.conflict.part) return;
      if (index === this.current) this.deckStale = true;
      if (entry.decision !== 'update') return;
      entry.decision = '';
      this.said = _('Slide {0} was changed again. Decide again.').replace(
        '{0}',
        String(entry.slideNumber),
      );
    });
  }

  // Asks the source for the source slide of the conflict on show. A slide the source no
  // longer holds is asked of nobody, and neither is one the source has not listed yet.
  private askForSourcePicture(): void {
    const entry = this.entries[this.current];
    this.sourcePicture = '';
    this.sourceAsked = false;
    this.sourceAskedAgain = false;
    // Each conflict that comes on show has an identifier of its own, also one that asks its
    // source for nothing, so a picture that arrives late for an earlier conflict is dropped.
    this.pictureId++;
    if (entry.conflict.state === 'gone') {
      this.sourceNote = _(
        '{0} no longer holds this slide. An update removes it from this presentation.',
      ).replace('{0}', () => this.links.getSourceName(entry.conflict.source));
      return;
    }

    const slide = this.links.sourceSlideOf(
      entry.conflict.source,
      entry.conflict.sourceId,
    );
    if (!slide) {
      // A source that is not connected is asked to connect, once until it has listed its
      // slides, and the picture is asked for when it has.
      const source = entry.conflict.source;
      const waiting =
        this.connecting.has(source) || this.links.connectSource(source);
      if (waiting) this.connecting.add(source);
      // A source that has still to connect or to list its slides is waited for. Only a
      // source that cannot be read, or that lists no such slide, has no picture.
      this.sourceNote =
        this.links.awaitsSourceSlides(source) ?
          _('Loading the source slide...')
        : _('The picture of the source slide is not available.');
      return;
    }
    this.connecting.delete(entry.conflict.source);

    const scale = app.dpiScale || 1;
    const width = Math.round(SlideLinkCompare.pictureWidth * scale);
    const height = Math.max(
      1,
      Math.round((width * slide.height) / slide.width),
    );
    this.sourceNote = _('Loading the source slide...');
    this.sourceAsked = true;
    this.sourceSize = [width, height];
    SlideImportSession.sendRemoteCommand(
      entry.conflict.source,
      'tile nviewid=0 part=' +
        slide.part +
        ' mode=0 width=' +
        width +
        ' height=' +
        height +
        ' tileposx=0 tileposy=0 tilewidth=' +
        slide.width +
        ' tileheight=' +
        slide.height +
        ' id=' +
        this.pictureId,
    );
  }

  // The identifier a tile answer names, or -1 when it names none.
  private static pictureIdOf(textMsg: string): number {
    const found = /(?:^|\s)id=(\d+)(?:\s|$)/.exec(textMsg);
    return found ? parseInt(found[1], 10) : -1;
  }

  // What a source answered. Only the answer to the last request of the mode is taken: the
  // picture as a PNG, or as vector content that is drawn here. An error of the source while
  // its picture is awaited ends the wait.
  private onRemoteResult(e: {
    source: string;
    textMsg: string;
    imgBytes?: Uint8Array;
    imgIndex?: number;
  }): void {
    if (!this.opened || !this.sourceAsked || this.sourcePicture) return;
    if (e.source !== this.entries[this.current].conflict.source) return;
    const textMsg = e.textMsg || '';
    if (textMsg.startsWith('error:')) {
      this.sourceAsked = false;
      this.sourceNote = _('The picture of the source slide is not available.');
      this.schedule();
      return;
    }

    const vector = textMsg.startsWith('zstdvectorthumbnail:');
    if (!e.imgBytes || (!vector && !textMsg.startsWith('tile:'))) return;
    // The first line of a binary answer names the request.
    const asked = this.pictureId;
    if (SlideLinkCompare.pictureIdOf(textMsg.split('\n')[0]) !== asked) return;
    const bytes = e.imgBytes.subarray(e.imgIndex ?? 0);

    if (vector) {
      const thumbnail = VectorThumbnail.decode(bytes);
      if (!thumbnail) {
        this.sourcePictureFailed();
        return;
      }
      // A picture that cannot be drawn ends the wait for it, like one that does not read.
      const failed = () => {
        if (this.opened && this.pictureId === asked) this.sourcePictureFailed();
      };
      VectorThumbnail.draw(
        thumbnail,
        this.sourceSize[0],
        this.sourceSize[1],
      ).then((canvas) => {
        if (!canvas) failed();
        else if (this.opened && this.pictureId === asked)
          this.showSourcePicture(canvas.toDataURL('image/png'));
      }, failed);
      return;
    }

    // The picture is shown from a data address, which the content security policy of the
    // page allows for an image.
    this.showSourcePicture(app.socket.pngDataUrl(bytes));
  }

  // The browser could not draw what the source sent as the picture. The picture is asked
  // for once more, and a second one that does not draw ends the wait.
  private onSourcePictureBroken(): void {
    if (!this.opened || !this.sourcePicture) return;
    window.app.console.warn('slide link compare: a picture does not draw');
    this.sourcePicture = '';
    if (this.sourceAskedAgain) {
      this.sourcePictureFailed();
      return;
    }
    this.askForSourcePicture();
    this.sourceAskedAgain = true;
    this.schedule();
  }

  // The picture of the source slide on show did not come, and the note says so.
  private sourcePictureFailed(): void {
    this.sourceAsked = false;
    this.sourceNote = _('The picture of the source slide is not available.');
    this.schedule();
  }

  private showSourcePicture(picture: string): void {
    this.sourcePicture = '';
    this.sourcePicture = picture;
    this.sourceNote = '';
    this.schedule();
  }

  // The picture the document drew of the slide on show.
  private onDeckPicture(e: any): void {
    if (!this.opened || !e || !e.tile) return;
    if (String(e.id) !== String(SlideLinkCompare.firstPictureId)) return;
    if (e.part !== this.entries[this.current].conflict.part) return;
    this.deckPicture = e.tile.src || '';
    this.schedule();
  }

  // A source that has listed its slides meanwhile can be asked for the source slide. A
  // source that went away while its picture was awaited is asked again once it is back.
  private onLinksChanged(): void {
    if (!this.opened || this.sourcePicture) return;
    const conflict = this.entries[this.current].conflict;
    if (conflict.state === 'gone') return;
    if (
      this.sourceAsked &&
      this.links.sourceSlideOf(conflict.source, conflict.sourceId)
    )
      return;
    this.askForSourcePicture();
    this.schedule();
  }

  // The page follows the state in one layouting task, however many changes led to it.
  private schedule(): void {
    if (this.pending) return;
    this.pending = true;
    app.layoutingService.appendLayoutingTask(() => {
      this.pending = false;
      this.draw();
    });
  }

  private draw(): void {
    if (!this.opened) {
      this.remove();
      const waiting = this.afterRemoval;
      this.afterRemoval = [];
      for (const callback of waiting) callback();
      return;
    }
    if (this.element && this.stale) {
      this.element.remove();
      this.element = null;
    }
    this.stale = false;
    if (!this.element && !this.insert()) {
      // A page with no document area has no room for the mode.
      this.leave();
      return;
    }
    if (this.deckStale) this.askForDeckPicture();
    this.update();
  }

  // Puts the mode over the document area and makes the rest of the page inert, the bars
  // above and below the document area included. False when the page has no document area.
  private insert(): boolean {
    const area = document.getElementById('main-document-content');
    if (!area) return false;

    const others: Element[] = Array.from(area.children);
    for (const selector of ['.main-nav', '#toolbar-wrapper', '#toolbar-down']) {
      const bar = document.querySelector(selector);
      if (bar) others.push(bar);
    }
    for (const other of others) {
      const element = other as HTMLElement;
      if (element.inert) continue;
      element.inert = true;
      this.madeInert.push(element);
    }

    this.element = this.build();
    area.appendChild(this.element);
    document.body.classList.add('slide-link-comparing');
    JSDialog.MakeFocusCycle(this.element);
    return true;
  }

  private remove(): void {
    if (!this.element) return;
    this.element.remove();
    this.element = null;
    for (const element of this.madeInert) element.inert = false;
    this.madeInert = [];
    document.body.classList.remove('slide-link-comparing');
    this.map.focus();
  }

  // One list entry for each slide of this presentation. A slide with a conflict is a button.
  private buildRail(): HTMLElement[] {
    const conflicts = new Map<number, number>();
    this.entries.forEach((entry, index) =>
      conflicts.set(entry.slideNumber, index),
    );
    const rail: HTMLElement[] = [];
    for (let slide = 1; slide <= this.slideCount(); slide++) {
      const index = conflicts.get(slide);
      rail.push(
        <li>
          {index === undefined ?
            <span class="slide-link-compare-rail-slide">{slide}</span>
          : <button
              type="button"
              class="slide-link-compare-rail-conflict"
              data-index={index}
              onClick={() => this.show(index)}
            >
              {slide}
            </button>
          }
        </li>,
      );
    }
    return rail;
  }

  private build(): HTMLElement {
    const picture = (side: string, caption: string) => (
      <figure class={'slide-link-compare-slide ' + side}>
        <figcaption>
          <span class="slide-link-compare-caption">{caption}</span>
          <time class="slide-link-compare-changed" hidden={true}></time>
        </figcaption>
        <div class="slide-link-compare-frame">
          <img
            alt=""
            hidden={true}
            onError={() => {
              if (side === 'source') this.onSourcePictureBroken();
            }}
            onLoad={() => {
              if (side === 'source') this.sourceAskedAgain = false;
            }}
          />
          <p class="slide-link-compare-note"></p>
        </div>
      </figure>
    );

    const applyNote = _('Apply is available once every change has a decision.');
    return (
      <div
        id="slide-link-compare"
        class="slide-link-compare"
        role="dialog"
        aria-modal="true"
        aria-labelledby="slide-link-compare-title"
        tabindex="-1"
        onMouseDown={(e: MouseEvent) => this.onMouseDown(e)}
        onKeyDown={(e: KeyboardEvent) => this.onKeyDown(e)}
        onKeyUp={(e: KeyboardEvent) => e.stopPropagation()}
        onKeyPress={(e: KeyboardEvent) => e.stopPropagation()}
      >
        <nav
          class="slide-link-compare-rail"
          aria-label={_('Slides with changes')}
        >
          <ol>{this.buildRail()}</ol>
        </nav>
        <div class="slide-link-compare-content">
          <div class="slide-link-compare-header">
            <h2 id="slide-link-compare-title">{_('Compare presentations')}</h2>
            <span class="slide-link-compare-source"></span>
            <span class="slide-link-compare-position"></span>
            <button
              type="button"
              class="button button-primary slide-link-compare-apply"
              aria-disabled="true"
              aria-describedby="slide-link-compare-apply-note"
              onClick={() => this.apply()}
            >
              {_('Apply')}
            </button>
            <button
              type="button"
              class="button button-secondary slide-link-compare-exit"
              onClick={() => this.exit()}
            >
              {_('Exit')}
            </button>
            <span id="slide-link-compare-apply-note" hidden={true}>
              {applyNote}
            </span>
          </div>
          <div class="slide-link-compare-slides">
            {picture('source', '')}
            {picture('deck', _('This presentation'))}
          </div>
          <div class="slide-link-compare-bar">
            <div
              class="slide-link-compare-decisions"
              role="group"
              aria-label={_('Decision for this slide')}
            >
              <button
                type="button"
                class="button button-secondary slide-link-compare-update"
                onClick={() => this.decide('update')}
              ></button>
              <button
                type="button"
                class="button button-secondary slide-link-compare-keep"
                onClick={() => this.decide('keep')}
              >
                {_('Keep mine')}
              </button>
            </div>
            <div class="slide-link-compare-steps">
              <button
                type="button"
                class="button button-secondary slide-link-compare-previous"
                onClick={() => this.showPrevious()}
              >
                {_('Previous')}
              </button>
              <button
                type="button"
                class="button button-secondary slide-link-compare-next"
                onClick={() => this.showNext()}
              >
                {_('Next')}
              </button>
            </div>
            <button
              type="button"
              class="button button-secondary slide-link-compare-update-all"
              onClick={() => this.updateAll()}
            >
              {_('Update all')}
            </button>
          </div>
          <p class="slide-link-compare-status" role="status"></p>
        </div>
        <span class="slide-link-compare-badge" aria-hidden="true">
          {_('Comparing')}
        </span>
      </div>
    );
  }

  private find(selector: string): HTMLElement {
    return this.element.querySelector(selector) as HTMLElement;
  }

  // Brings the mode in step with the conflict on show and the decisions.
  private update(): void {
    const entry = this.entries[this.current];
    const gone = entry.conflict.state === 'gone';
    const busy = this.busy !== '';
    const focused = document.activeElement;
    const inside =
      focused instanceof HTMLElement && this.element.contains(focused);

    if (this.railStale) {
      this.railStale = false;
      // The focus stays in the rail when it was there.
      if (inside && focused.closest('.slide-link-compare-rail'))
        this.focusRail = true;
      this.find('.slide-link-compare-rail ol').replaceChildren(
        ...this.buildRail(),
      );
    }

    // While the mode waits, Exit is the one button that can be pressed. A button that
    // cannot be pressed cannot hold the focus, so Exit takes it.
    const exit = this.find('.slide-link-compare-exit');
    if (busy && inside && focused !== exit) exit.focus();
    // The status line says what the mode waits for, so it stays outside of what is busy.
    this.find('.slide-link-compare-slides').setAttribute(
      'aria-busy',
      busy ? 'true' : 'false',
    );
    this.element.querySelectorAll('button').forEach((button) => {
      button.disabled = busy && button !== exit;
    });

    const conflicts = this.element.querySelectorAll(
      '.slide-link-compare-rail-conflict',
    );
    conflicts.forEach((found) => {
      const button = found as HTMLElement;
      const index = parseInt(button.dataset.index, 10);
      const one = this.entries[index];
      const label = SlideLinkCompare.entryLabel(one);
      button.setAttribute('aria-label', label);
      button.title = label;
      button.dataset.decision = one.decision || 'none';
      button.tabIndex = index === this.current ? 0 : -1;
      if (index === this.current) button.setAttribute('aria-current', 'true');
      else button.removeAttribute('aria-current');
    });

    this.find('.slide-link-compare-source').textContent =
      this.links.getSourceName(entry.conflict.source);
    this.find('.slide-link-compare-position').textContent = _(
      'Change {0} of {1}',
    )
      .replace('{0}', String(this.current + 1))
      .replace('{1}', String(this.entries.length));

    this.find(
      '.slide-link-compare-slide.source .slide-link-compare-caption',
    ).textContent = _('Source: {0}').replace('{0}', () =>
      this.links.getSourceName(entry.conflict.source),
    );
    this.showChanged(entry.conflict.source);
    this.showPicture(
      'source',
      this.sourcePicture,
      this.sourceNote,
      _('Slide {0} as the source holds it now').replace(
        '{0}',
        String(entry.slideNumber),
      ),
    );
    this.showPicture(
      'deck',
      this.deckPicture,
      _('Loading the slide...'),
      _('Slide {0} of this presentation').replace(
        '{0}',
        String(entry.slideNumber),
      ),
    );

    const update = this.find('.slide-link-compare-update');
    update.textContent = gone ? _('Remove') : _('Update');
    update.setAttribute(
      'aria-pressed',
      entry.decision === 'update' ? 'true' : 'false',
    );
    this.find('.slide-link-compare-keep').setAttribute(
      'aria-pressed',
      entry.decision === 'keep' ? 'true' : 'false',
    );
    const previous = this.find(
      '.slide-link-compare-previous',
    ) as HTMLButtonElement;
    const next = this.find('.slide-link-compare-next') as HTMLButtonElement;
    const atFirst = this.current === 0;
    const atLast = this.current === this.entries.length - 1;
    // A button that can no longer be pressed cannot hold the focus, so the conflict on show
    // takes it.
    if ((focused === previous && atFirst) || (focused === next && atLast))
      this.focusRail = true;
    previous.disabled = busy || atFirst;
    next.disabled = busy || atLast;

    // Apply stays in the tab order while a decision is missing, and says why it does nothing.
    const decided = this.entries.every((one) => one.decision !== '');
    const apply = this.find('.slide-link-compare-apply');
    apply.setAttribute('aria-disabled', decided ? 'false' : 'true');
    if (decided) {
      apply.removeAttribute('aria-describedby');
      apply.removeAttribute('title');
    } else {
      apply.setAttribute('aria-describedby', 'slide-link-compare-apply-note');
      apply.title = this.find('#slide-link-compare-apply-note').textContent;
    }

    // The status line is a live region, so it is written only when its text changes.
    const status = this.find('.slide-link-compare-status');
    const statusText = busy ? this.busy : this.statusText();
    if (status.textContent !== statusText) status.textContent = statusText;

    if (this.focusRail && !busy) {
      this.focusRail = false;
      this.find('.slide-link-compare-rail-conflict[aria-current]').focus();
    }
  }

  // Shows beside the name of the source how long ago the source was changed, when the
  // storage reports that time.
  private showChanged(source: string): void {
    const changed = this.find('.slide-link-compare-changed') as HTMLTimeElement;
    const time = this.links.sourceTimeOf(source);
    const text = time ? SlideLinkCompare.changedText(time) : '';
    changed.hidden = !text;
    changed.textContent = text;
    if (text) changed.dateTime = time;
    else changed.removeAttribute('datetime');
  }

  // How long ago the given time was, as "changed 2 days ago" in the language of the page, or
  // an empty string for a text that is no time.
  private static changedText(time: string): string {
    const then = new Date(time).getTime();
    if (isNaN(then)) return '';
    const seconds = Math.max(0, (Date.now() - then) / 1000);
    const steps: [number, Intl.RelativeTimeFormatUnit][] = [
      [60, 'second'],
      [3600, 'minute'],
      [86400, 'hour'],
      [2592000, 'day'],
      [31536000, 'month'],
      [Infinity, 'year'],
    ];
    let size = 1;
    for (const [limit, unit] of steps) {
      if (seconds < limit) {
        let format: Intl.RelativeTimeFormat;
        try {
          format = new Intl.RelativeTimeFormat((String as any).locale, {
            numeric: 'auto',
          });
        } catch (error) {
          format = new Intl.RelativeTimeFormat(undefined, { numeric: 'auto' });
        }
        return _('changed {0}').replace('{0}', () =>
          format.format(-Math.floor(seconds / size), unit),
        );
      }
      size = limit;
    }
    return '';
  }

  // Shows one of the two slides: its picture when there is one, and the note otherwise.
  private showPicture(
    side: string,
    picture: string,
    note: string,
    alt: string,
  ): void {
    const frame = this.find('.slide-link-compare-slide.' + side);
    const image = frame.querySelector('img') as HTMLImageElement;
    const text = frame.querySelector('.slide-link-compare-note') as HTMLElement;
    if (picture) {
      if (image.getAttribute('src') !== picture) image.src = picture;
      image.alt = alt;
    } else image.removeAttribute('src');
    image.hidden = !picture;
    text.textContent = picture ? '' : note;
    text.hidden = !!picture;
  }

  // A press on anything but a button leaves the focus where it is, inside the mode, so the
  // keys of the mode go on working.
  private onMouseDown(e: MouseEvent): void {
    if (!(e.target instanceof Element) || !e.target.closest('button'))
      e.preventDefault();
  }

  // Escape leaves the mode. Page Up and Page Down go to the conflict before and after the
  // one on show. Inside the rail the arrow keys, Home and End move between the conflicts,
  // and the focus goes with them. No key reaches the document under the mode. While the mode
  // waits, Escape leaves it and the other keys do nothing.
  private onKeyDown(e: KeyboardEvent): void {
    e.stopPropagation();
    if (this.busy !== '') {
      if (e.key === 'Escape' || e.key === 'PageUp' || e.key === 'PageDown')
        e.preventDefault();
      if (e.key === 'Escape') this.exit();
      return;
    }
    const inRail =
      e.target instanceof HTMLElement &&
      e.target.classList.contains('slide-link-compare-rail-conflict');
    let index = -1;
    if (e.key === 'Escape') {
      e.preventDefault();
      this.exit();
      return;
    } else if (e.key === 'PageUp') index = this.current - 1;
    else if (e.key === 'PageDown') index = this.current + 1;
    else if (inRail && e.key === 'ArrowUp') index = this.current - 1;
    else if (inRail && e.key === 'ArrowDown') index = this.current + 1;
    else if (inRail && e.key === 'Home') index = 0;
    else if (inRail && e.key === 'End') index = this.entries.length - 1;
    else return;

    e.preventDefault();
    this.focusRail = inRail;
    this.show(index);
    this.schedule();
  }
}
