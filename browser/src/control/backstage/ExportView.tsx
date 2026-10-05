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
 * Export view: a grid of cards, one per available download format. The
 * card label shows the file extension; clicking dispatches the format's
 * action to the backstage view, which routes it through the dispatcher
 * or a fallback download path. The Save As view reuses the grid with
 * saveas-* actions.
 */

namespace BackstageTemplates {
  const formatActionPrefixes = ['downloadas-', 'saveas-', 'export'];

  export function formatOfAction(action: string): string {
    for (const prefix of formatActionPrefixes) {
      if (action.startsWith(prefix)) return action.substring(prefix.length);
    }
    return '';
  }

  export function exportGrid(
    options: ExportOptionItem[],
    onExport: (action: string, command?: string) => void,
  ): HTMLElement {
    return (
      <div class="backstage-formats-grid">
        {options.map((option) => exportCard(option, onExport))}
      </div>
    );
  }

  function exportCard(
    option: ExportOptionItem,
    onExport: (action: string, command?: string) => void,
  ): HTMLElement {
    const extensionLabel = formatOfAction(option.action).toUpperCase();

    return (
      <div
        class="backstage-format-card"
        onClick={() => onExport(option.action, option.command)}
      >
        <div class="format-icon">{extensionLabel}</div>
        <div class="format-description">{option.text}</div>
      </div>
    );
  }
}
