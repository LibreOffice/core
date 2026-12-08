/* -*- js-indent-level: 8; fill-column: 100 -*- */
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
 * JSDialog.progressDots - a row of dots that shows how far along a sequence of steps the user is.
 * There is one dot per step, and the dot of the current step is marked. With bars, there is one bar
 * per step instead, and the bars of the current step and the steps before it are filled. A screen
 * reader reads the same position as text, for example "Step 2 of 5". Selectable dots are buttons
 * named after their steps, and the button of the current step is marked as the current one.
 *
 * Example JSON:
 * {
 *     id: 'my-progress',
 *     type: 'progressdots',
 *     count: 5,     // number of steps
 *     current: 1,   // index of the current step, starting at 0
 *     bars: true,   // optional, one bar per step instead of a dot
 *     selectable: true, // optional, each dot is a button that moves to its step
 * }
 *
 * Selecting a step calls:
 *   builder.callback('progressdots', 'select', container, index, builder)
 */

JSDialog.progressDots = function (
  parentContainer: Element,
  data: ProgressDotsWidgetJSON,
  builder: JSBuilder,
): boolean {
  const count = data.count > 0 ? Math.floor(data.count) : 0;

  // A current step outside the list marks the nearest dot.
  let current = Math.floor(data.current) || 0;
  if (count > 0 && (current < 0 || current >= count)) {
    app.console.warn(
      'progressdots: current step ' +
        data.current +
        ' is outside 0 to ' +
        (count - 1),
    );
    current = Math.min(Math.max(current, 0), count - 1);
  }

  const stepLabel = (step: number) =>
    _('Step %1 of %2')
      .replace('%1', String(step + 1))
      .replace('%2', String(count));

  const dotClass = (i: number) =>
    'ui-progressdots-dot' +
    (i === current ? ' ui-progressdots-current' : '') +
    (data.bars && i < current ? ' ui-progressdots-done' : '');

  let container: HTMLElement;
  const dots: HTMLElement[] = [];
  for (let i = 0; i < count; i++)
    dots.push(
      data.selectable ?
        <button
          type="button"
          class={dotClass(i)}
          aria-label={stepLabel(i)}
          aria-current={i === current ? 'step' : undefined}
          onClick={() =>
            builder.callback('progressdots', 'select', container, i, builder)
          }
        />
      : <span class={dotClass(i)} aria-hidden="true" />,
    );

  const label =
    data.selectable ? null : (
      <span class="visuallyhidden">{stepLabel(current)}</span>
    );

  container = (
    <div
      id={data.id || undefined}
      class={
        'ui-progressdots ' +
        (data.bars ? 'ui-progressdots-bars ' : '') +
        (data.selectable ? 'ui-progressdots-selectable ' : '') +
        builder.options.cssClass
      }
    >
      {dots}
      {label}
    </div>
  );
  parentContainer.appendChild(container);

  return false;
};
