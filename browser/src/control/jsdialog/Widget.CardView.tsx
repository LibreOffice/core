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

/*
 * JSDialog.cardView - a row of cards, each a picture with its name below it, of which one is
 * selected. Each card is a radio input in one group, so Tab stops on the group once and the arrow
 * keys move the selection.
 *
 * Example JSON:
 * {
 *     id: 'my-cards',
 *     type: 'cardview',
 *     text: 'Name of the group',
 *     entries: [
 *         { value: 'none', text: 'None', checked: true },   // no image: an empty card
 *         { value: 'first', text: 'First', image: 'images/first.png' },
 *     ],
 * }
 *
 * The input of an entry has the id of the widget, a hyphen and the value of the entry.
 *
 * Selecting a card fires
 *   builder.callback('cardview', 'change', container, value, builder)
 * and a double click or Enter on a card fires the same with 'activate'.
 */

declare var JSDialog: any;

JSDialog.cardView = function (
  parentContainer: Element,
  data: CardViewWidgetJSON,
  builder: JSBuilder,
): boolean {
  const isDisabled = data.enabled === false;
  const groupName = JSDialog.MakeIdUnique(data.id + '-group');

  const container: HTMLElement = (
    <fieldset
      id={data.id}
      class={'ui-cardview ' + builder.options.cssClass}
      disabled={isDisabled}
    >
      <legend class="visuallyhidden">{builder._cleanText(data.text)}</legend>
    </fieldset>
  );

  const report = (eventType: string, value: string) =>
    builder.callback('cardview', eventType, container, value, builder);

  for (const entry of data.entries || []) {
    const input = (
      <input
        type="radio"
        id={data.id + '-' + entry.value}
        name={groupName}
        value={entry.value}
        disabled={entry.enabled === false}
        onChange={() => report('change', entry.value)}
        onKeyDown={(event: KeyboardEvent) => {
          if (event.key !== 'Enter') return;
          event.preventDefault();
          report('activate', entry.value);
        }}
      />
    ) as HTMLInputElement;
    input.checked = entry.checked === true;

    container.appendChild(
      <label
        class="ui-cardview-option"
        onDblClick={() => {
          if (!input.matches(':disabled')) report('activate', entry.value);
        }}
      >
        {input}
        <span class="ui-cardview-card">
          {entry.image ?
            <img src={window.sanitizeUrl(entry.image)} alt="" />
          : <span class="ui-cardview-empty" />}
          <span class="ui-cardview-title">{entry.text}</span>
        </span>
      </label>,
    );
  }

  parentContainer.appendChild(container);

  return false;
};
