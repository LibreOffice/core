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
  The bar at the top of the document, under the toolbar, while a mode one was put into is on, as
  creating an object is. It says what to do in the step one is at, and has two buttons: Finish,
  shown where finishing makes what is drawn, which does what Enter does, and Cancel, which drops
  what is drawn and leaves the mode. Without a mouse or keys, as on a touch screen, the buttons
  are the way to end the mode.
*/
class InteractionModeBar {
  /// The id of the bar on the page.
  public static readonly id: string = 'interaction-mode-bar';

  /// The bar, with the parts of it that change; made the first time it is shown.
  private static parts: {
    bar: HTMLElement;
    text: HTMLElement;
    finish: HTMLButtonElement;
  } | null = null;

  /// The step the bar is to show; null while no mode is on.
  private static shown: InteractionModeStep | null = null;

  /// Shows that step in the bar, or takes the bar away for null. The page is changed in a
  /// layouting task, and only when the step changes.
  public static show(step: InteractionModeStep | null): void {
    const shown = InteractionModeBar.shown;
    if (
      shown === step ||
      (shown &&
        step &&
        shown.text === step.text &&
        shown.canFinish === step.canFinish)
    )
      return;
    InteractionModeBar.shown = step;
    app.layoutingService.appendLayoutingTask(() => InteractionModeBar.update());
  }

  private static update(): void {
    const step = InteractionModeBar.shown;
    if (!step) {
      InteractionModeBar.parts?.bar.remove();
      return;
    }
    const container = document.getElementById('document-container');
    if (!container) return;
    const parts = (InteractionModeBar.parts ??= InteractionModeBar.make());
    parts.text.textContent = step.text;
    parts.finish.hidden = !step.canFinish;
    if (parts.bar.parentElement !== container) container.appendChild(parts.bar);
  }

  private static make(): {
    bar: HTMLElement;
    text: HTMLElement;
    finish: HTMLButtonElement;
  } {
    const text = (
      <span class="interaction-mode-step" role="status" aria-live="polite" />
    ) as HTMLElement;
    const finish = (
      <button
        type="button"
        class="button button-primary"
        onClick={() => Interaction.modeOn()?.finish()}
      >
        {_('Finish')}
      </button>
    ) as HTMLButtonElement;
    const bar = (
      <div id={InteractionModeBar.id}>
        {text}
        {finish}
        <button
          type="button"
          class="button"
          onClick={() => Interaction.leaveMode()}
        >
          {_('Cancel')}
        </button>
      </div>
    ) as HTMLElement;
    // a press leaves the keyboard focus on the document
    bar.addEventListener('mousedown', (event: MouseEvent) =>
      event.preventDefault(),
    );
    return { bar: bar, text: text, finish: finish };
  }
}
