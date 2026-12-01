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
 * LinkedChapters - the files a master document links to, as the storage says
 * they are, on the Master View tab of the navigator above the chapters the
 * document lists, so they are seen without scrolling. Each file is a row as a
 * source of linked slides is, with its badge, and the user can read a chapter,
 * or every one, anew, the way every link is read anew, ask the storage again,
 * and link a chapter to where its file moved. The server tells how the files
 * are in the remote links list, next to the sources of slides, to a view that
 * may change the document, when the storage answers for them.
 */

/* global app _ */

class LinkedChapters {
  private map: any;
  // The element the list is drawn in.
  private container: HTMLElement;
  // The list, or null while there is nothing to show.
  private element: HTMLElement | null = null;

  constructor(map: any, container: HTMLElement) {
    this.map = map;
    this.container = container;

    map.on('remotelinks', this.refresh, this);
    app.events.on('updatepermission', this.refresh.bind(this));
    this.refresh();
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
    if (file.state === 'moved') return { kind: 'outdated', label: _('Moved') };
    if (file.state === 'notchecked')
      return { kind: 'unchecked', label: _('Not checked') };
    if (LinkStatus.isOutdated(file.sourceModifiedTime, file.lastModifiedTime))
      return { kind: 'outdated', label: _('Changed') };
    // Up to date only when both times are known: without them there is nothing to compare.
    if (!file.sourceModifiedTime || !file.lastModifiedTime)
      return { kind: 'linked', label: _('Linked') };
    return { kind: 'linked', label: _('Up to date') };
  }

  // Whether a file can be read anew: the storage has it, or was not asked yet.
  private static isUpdatable(file: LinkedFileStatus): boolean {
    return (
      file.state === 'available' ||
      file.state === 'moved' ||
      file.state === 'notchecked'
    );
  }

  public refresh(): void {
    if (this.element) {
      this.element.remove();
      this.element = null;
    }
    const files: LinkedFileStatus[] = app.linkedFileStatus || [];
    if (!files.length || !this.map.isEditMode()) return;

    this.element = this.build(files);
    this.container.prepend(this.element);
  }

  private build(files: LinkedFileStatus[]): HTMLElement {
    return (
      <section
        id="linked-chapters"
        class="linked-chapters"
        aria-label={_('Linked files')}
      >
        <div class="linked-chapters-header">
          <span class="linked-chapters-title">{_('Linked files')}</span>
          <button
            type="button"
            class="ui-linkbutton linked-chapters-check"
            onClick={() => LinkUpdate.checkFiles()}
          >
            {_('Look again')}
          </button>
          <button
            type="button"
            class="ui-linkbutton linked-chapters-update-all"
            onClick={() => LinkUpdate.updateAll(this.map)}
          >
            {_('Update all')}
          </button>
        </div>
        <ul class="linked-chapters-list">
          {files.map((file) => this.buildRow(file))}
        </ul>
      </section>
    ) as HTMLElement;
  }

  private buildRow(file: LinkedFileStatus): HTMLElement {
    const name = LinkedChapters.fileName(file.id);
    return (
      <li class="linked-chapter" data-id={file.id} data-state={file.state}>
        {buildLinkSourceRow({
          name: name,
          title: file.id,
          badge: LinkedChapters.badge(file),
          // A moved file shows where it is now, which the user reads before reading the file.
          details: [
            file.state === 'moved' && file.newPath && (
              <span class="slide-import-source-count linked-chapter-new-path">
                {_('Now: {0}').replace('{0}', file.newPath)}
              </span>
            ),
          ],
          trailing: [
            LinkedChapters.isUpdatable(file) && (
              <button
                type="button"
                class="ui-linkbutton linked-chapter-update"
                aria-label={_('Update {0}').replace('{0}', name)}
                data-cooltip={
                  file.state === 'moved' && file.newPath ?
                    _('Read the file at {0}').replace('{0}', file.newPath)
                  : undefined
                }
                onClick={() =>
                  LinkUpdate.update(this.map, { kind: 'chapter', id: file.id })
                }
              >
                {_('Update')}
              </button>
            ),
            file.state === 'moved' && file.newPath && (
              <button
                type="button"
                class="ui-linkbutton linked-chapter-relink"
                aria-label={_('Link {0} to {1}')
                  .replace('{0}', name)
                  .replace('{1}', file.newPath)}
                data-cooltip={file.newPath}
                onClick={() =>
                  app.socket.sendMessage(
                    'linkedfile relink id=' +
                      encodeURIComponent(file.id) +
                      ' path=' +
                      encodeURIComponent(file.newPath),
                  )
                }
              >
                {_('Link to new place')}
              </button>
            ),
          ],
        })}
      </li>
    ) as HTMLElement;
  }
}
