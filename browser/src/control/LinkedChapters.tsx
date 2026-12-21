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
 * LinkedChapters - how the files of the chapters of a master document are on the storage, on the
 * rows of the chapters in the Master View tab of the navigator. A chapter is a section that shows
 * a file, and the server names the sections of each file, so the row of a section gets the status
 * icon of its file. A chapter whose file changed or moved gets a button to read it anew instead,
 * and a moved one a button to link it to where its file is now. The server tells how the files are
 * in the remote links list, to a view that may change the document, when the storage answers.
 * Every row of the tree is one line, and a row whose name is cut shows the whole name in a tooltip.
 */

/* global app _ */

class LinkedChapters {
  private map: any;
  // The element that holds the tree of the Master View.
  private container: HTMLElement;
  // The layouting task that puts the status on the rows, while one is waiting to run.
  private pendingTask: number | null = null;
  // The class of the icon of a row that shows a section, which the rows of indexes and of the text
  // of the master document do not have.
  private static readonly sectionIconClass = 'swressc20235img';

  constructor(map: any, container: HTMLElement) {
    this.map = map;
    this.container = container;

    map.on('remotelinks', this.refresh, this);
    app.events.on('updatepermission', this.refresh.bind(this));
    this.setupNameTooltips();
    this.refresh();
  }

  // The cell of the name of a row of the tree that the target of a pointer event is in, or null.
  private nameCellOf(target: EventTarget | null): HTMLElement | null {
    const element = target as HTMLElement;
    if (!element || !element.closest) return null;
    const cell = element.closest('.ui-treeview-cell-text') as HTMLElement;
    if (!cell || !cell.querySelector('.ui-treeview-cell-text-content'))
      return null;
    const tree = this.container.querySelector('#globaltree');
    return tree && tree.contains(cell) ? cell : null;
  }

  // While the pointer is over the name of a row that is cut, the tooltip shows the whole name. The
  // name is measured when the pointer enters it.
  private setupNameTooltips(): void {
    this.container.addEventListener('mouseover', (event: MouseEvent) => {
      const cell = this.nameCellOf(event.target);
      if (!cell || cell === this.nameCellOf(event.relatedTarget)) return;
      if (!this.map.tooltip || cell.scrollWidth <= cell.clientWidth) return;
      cell.dataset.cooltip = cell.textContent;
      this.map.tooltip.beginShow(cell);
    });
    this.container.addEventListener('mouseout', (event: MouseEvent) => {
      const cell = this.nameCellOf(event.target);
      if (!cell || cell === this.nameCellOf(event.relatedTarget)) return;
      if (this.map.tooltip) this.map.tooltip.beginHide();
    });
  }

  // The name of the file at a path relative to the document.
  public static fileName(id: string): string {
    const slash = id.lastIndexOf('/');
    return slash < 0 ? id : id.substring(slash + 1);
  }

  // What the list says of a file. A file that changed since the document read
  // it, and one that moved, have the outdated badge: both are for the user to
  // act on.
  public static badge(file: LinkedFileStatus): LinkStatusBadge {
    const problem = LinkStatus.problemBadge(file.state);
    if (problem) return problem;
    if (file.state === 'moved')
      return {
        kind: 'outdated',
        label:
          file.newPath ?
            _('Moved to {0}').replace('{0}', file.newPath)
          : _('Moved'),
      };
    if (file.state === 'notchecked')
      return { kind: 'unchecked', label: _('Not checked') };
    if (LinkStatus.isOutdated(file.sourceModifiedTime, file.lastModifiedTime))
      return { kind: 'outdated', label: _('Changed') };
    // Up to date only when both times are known: without them there is nothing to compare.
    if (!file.sourceModifiedTime || !file.lastModifiedTime)
      return { kind: 'linked', label: _('Linked') };
    return { kind: 'linked', label: _('Up to date') };
  }

  // Whether a chapter can be read anew and is not known to be up to date: its file changed or
  // moved, the storage was not asked yet, or the times to compare are not known.
  private static needsUpdate(file: LinkedFileStatus): boolean {
    if (file.state === 'moved' || file.state === 'notchecked') return true;
    if (file.state !== 'available') return false;
    if (!file.sourceModifiedTime || !file.lastModifiedTime) return true;
    return LinkStatus.isOutdated(
      file.sourceModifiedTime,
      file.lastModifiedTime,
    );
  }

  // Why the chapter needs an update, or an empty string when the reason is not known.
  private static updateReason(file: LinkedFileStatus): string {
    if (file.state === 'moved' && file.newPath)
      return _('The file moved to {0}. Read it there.').replace(
        '{0}',
        file.newPath,
      );
    if (file.state === 'moved') return _('The file moved. Update the chapter.');
    if (LinkStatus.isOutdated(file.sourceModifiedTime, file.lastModifiedTime))
      return _('The file changed. Update the chapter.');
    return '';
  }

  // The Master View is shown: the storage is asked whether the files changed or moved, without
  // reading them. The server answers only when what it knows of the files changes.
  public onShown(): void {
    const files: LinkedFileStatus[] = app.linkedFileStatus || [];
    if (!files.length || !this.map.isEditMode()) return;
    LinkUpdate.checkFiles();
  }

  // Puts the status on the rows again, in a layouting task, once the files or the tree changed.
  public refresh(): void {
    if (this.pendingTask !== null)
      app.layoutingService.cancelLayoutingTask(this.pendingTask);
    this.pendingTask = app.layoutingService.appendLayoutingTask(() => {
      this.pendingTask = null;
      this.decorate();
    });
  }

  private decorate(): void {
    const tree = this.container.querySelector('#globaltree');
    if (!tree) return;
    tree
      .querySelectorAll('.linked-chapter-status')
      .forEach((element: Element) => {
        element.parentElement.classList.remove('linked-chapter-cell');
        element.remove();
      });

    const files: LinkedFileStatus[] = app.linkedFileStatus || [];
    if (!files.length || !this.map.isEditMode()) return;

    // Section names are unique in a document, so the name of a section stands for one row of a
    // section. The rows of the text of the master document are named by their text, and the rows
    // of indexes by their titles, which can be the same as the name of a section.
    const fileOfSection = new Map<string, LinkedFileStatus>();
    for (const file of files)
      for (const section of file.sections || [])
        fileOfSection.set(section, file);

    tree.querySelectorAll('.ui-treeview-entry').forEach((row: Element) => {
      if (!row.querySelector('.' + LinkedChapters.sectionIconClass)) return;
      const texts = row.querySelectorAll('.ui-treeview-cell-text-content');
      const text = texts.length ? texts[texts.length - 1] : null;
      const file = text ? fileOfSection.get(text.textContent) : undefined;
      const cell = text ? text.closest('.ui-treeview-cell') : null;
      if (!file || !cell || !cell.parentElement) return;

      const status = this.buildStatus(file);
      cell.parentElement.classList.add('linked-chapter-cell');
      cell.parentElement.appendChild(status);
      status
        .querySelectorAll('[data-cooltip]')
        .forEach((element: Element) =>
          window.L.control.attachTooltipEventListener(element, this.map),
        );
    });
  }

  // A button on a row of the tree, which shows an icon, with its purpose as the tooltip and the
  // accessible name, and what the accessible name leaves out as the accessible description. The
  // row is selected, opened and dragged by the pointer, so the button keeps the events of the
  // pointer to itself. The rows of the tree are reached by the arrow keys, and the button is out
  // of the tab order.
  private static rowButton(
    className: string,
    label: string,
    tooltip: string,
    onClick: () => void,
    description?: string,
  ): HTMLElement {
    const keep = (event: Event) => event.stopPropagation();
    return (
      <button
        type="button"
        class={'linked-chapter-button ' + className}
        tabindex="-1"
        draggable="false"
        aria-label={label}
        aria-description={description}
        data-cooltip={tooltip}
        onMouseDown={keep}
        onPointerDown={keep}
        onDblClick={keep}
        onClick={(event: Event) => {
          event.stopPropagation();
          onClick();
        }}
      />
    ) as HTMLElement;
  }

  private buildStatus(file: LinkedFileStatus): HTMLElement {
    const name = LinkedChapters.fileName(file.id);
    const moved = file.state === 'moved' && file.newPath;
    const updateReason = LinkedChapters.updateReason(file);
    // A file that changed or moved has the Update button in place of its badge, and the button
    // says what happened to the file.
    const badge = LinkedChapters.badge(file);
    return (
      <span
        class="linked-chapter-status"
        data-id={file.id}
        data-state={file.state}
      >
        {badge.kind !== 'outdated' && buildLinkSourceBadge(badge, true)}
        {LinkedChapters.needsUpdate(file) &&
          LinkedChapters.rowButton(
            'linked-chapter-update',
            _('Update {0}').replace('{0}', name),
            updateReason || _('Update'),
            () => LinkUpdate.update(this.map, { kind: 'chapter', id: file.id }),
            // The label names the button already when there is no reason to describe.
            updateReason || undefined,
          )}
        {moved &&
          LinkedChapters.rowButton(
            'linked-chapter-relink',
            _('Link {0} to {1}')
              .replace('{0}', name)
              .replace('{1}', file.newPath),
            _('Link to {0}').replace('{0}', file.newPath),
            () =>
              app.socket.sendMessage(
                'linkedfile relink id=' +
                  encodeURIComponent(file.id) +
                  ' path=' +
                  encodeURIComponent(file.newPath),
              ),
          )}
      </span>
    ) as HTMLElement;
  }
}
