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
 * LinkSourceRow - one file a document links to, as a row of a list: its name,
 * what else the list says of it, the badge that says how the file is, and the
 * actions on it. The badge is also built on its own, as an icon with the word
 * as its tooltip.
 */

/* global h */

interface LinkSourceRowOptions {
  name: string;
  // The whole name, when the row shows a shorter one.
  title?: string;
  badge: LinkStatusBadge;
  // What stands before the name, and what between the name and the badge.
  leading?: HTMLElement;
  details?: Array<HTMLElement | string | false>;
  // The attributes of the button the name and the badge are on, when the
  // row does something on a click; otherwise they are on no button.
  mainButton?: Record<string, any>;
  // What stands after the name and the badge: the actions on the file.
  trailing?: Array<HTMLElement | string | false>;
}

// The badge that says how a file is: an icon and a word, or an icon with the word as its tooltip.
function buildLinkSourceBadge(
  badge: LinkStatusBadge,
  iconOnly?: boolean,
): HTMLElement {
  if (iconOnly)
    return (
      <span
        class={'slide-import-source-badge icon-only ' + badge.kind}
        role="img"
        aria-label={badge.label}
        data-cooltip={badge.label}
      >
        <span class="slide-import-source-badge-icon" aria-hidden="true" />
      </span>
    ) as HTMLElement;
  return (
    <span class={'slide-import-source-badge ' + badge.kind}>
      <span class="slide-import-source-badge-icon" aria-hidden="true" />
      {badge.label}
    </span>
  ) as HTMLElement;
}

function buildLinkSourceRow(options: LinkSourceRowOptions): HTMLElement {
  const inside = [
    options.leading || '',
    <span class="slide-import-source-name" title={options.title}>
      {options.name}
    </span>,
    ...(options.details || []),
    buildLinkSourceBadge(options.badge),
  ];
  const main =
    options.mainButton ?
      h(
        'button',
        Object.assign(
          { class: 'slide-import-source-main' },
          options.mainButton,
        ),
        ...inside,
      )
    : <span class="slide-import-source-main">{inside}</span>;
  return (
    <div class="slide-import-source-row">
      {main}
      {options.trailing || []}
    </div>
  ) as HTMLElement;
}
