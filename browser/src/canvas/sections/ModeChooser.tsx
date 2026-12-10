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

/// One mode a handle can be in: a name for it, the words that tell it, and its symbol.
interface HandleMode {
  id: string;
  text: string;
  /// lays the symbol of the handle in this mode around that point, as the handle lays itself,
  /// and gives the color it is filled with
  draw(
    context: CanvasRenderingContext2D,
    at: { vX: number; vY: number },
    grown: number,
  ): string;
}

/// The modes one handle can be in, in the order a click goes through them, and the one in use.
interface HandleModes {
  entries(): HandleMode[];
  /// the place of the mode in use among the entries
  current(): number;
  choose(index: number): void;
}

/// How the popup came up: the mouse rested on the handle, a press was held on it, or a key.
type ModeChooserOpening = 'rest' | 'press' | 'key';

/*
	Switches a handle between its modes: a click goes on to the next one, and the popup shows all
	of them to choose from. The popup is a pill of round buttons, one for each mode with the
	handle's symbol in that mode, laid along the selection's upper side. It comes up with the
	button of the mode in use under the pointer, so the mouse has no way to go to it. Hovering a
	button lights it and after a while shows its text, a click on one chooses that mode, and Esc,
	a press elsewhere or the mouse going away closes it with the mode as it was.
*/
class ModeChooser {
  /// goes on to the next mode, after the last to the first; one mode alone stays
  public static next(modes: HandleModes): void {
    const count = modes.entries().length;
    if (count < 2) return;
    modes.choose((modes.current() + 1) % count);
    app.sectionContainer?.requestReDraw();
  }

  /// the popup shown now
  private static shown: ModeChooser | null = null;

  public static isShown(): boolean {
    return ModeChooser.shown !== null;
  }

  /*
		Shows the popup for those modes with the button of the mode in use at that point of the
		page, in CSS pixels, the pill laid at that angle, in radians as the canvas counts them.
		One shown already goes first. A handle with one mode alone has nothing to choose.
	*/
  public static open(
    modes: HandleModes,
    at: { x: number; y: number },
    angle: number,
    opening: ModeChooserOpening,
    belongsTo: string,
  ): void {
    ModeChooser.close();
    if (modes.entries().length < 2) return;
    ModeChooser.shown = new ModeChooser(modes, at, angle, opening);
    ModeChooser.shown.belongsTo = belongsTo;
  }

  /// closes the popup shown where it belongs to anything but that, as another selection
  public static closeUnlessFor(belongsTo: string): void {
    if (ModeChooser.shown && ModeChooser.shown.belongsTo !== belongsTo)
      ModeChooser.close();
  }

  /// closes the popup shown, leaving the mode as it is
  public static close(): void {
    ModeChooser.shown?.end();
  }

  /// the size of a button and the room between two and around them, in CSS pixels
  private static readonly buttonSize: number = 36;
  private static readonly gap: number = 4;

  /// how wide or high the symbol in a button is, whichever is more, in CSS pixels
  private static readonly symbolSize: number = 24;

  /// Paints the symbol of that mode in the middle of the canvas, grown by that much, filled and
  /// edged as the handle on the selection is.
  private static paint(
    context: CanvasRenderingContext2D,
    mode: HandleMode,
    grown: number,
  ): void {
    context.clearRect(0, 0, context.canvas.width, context.canvas.height);
    context.save();
    context.beginPath();
    context.strokeStyle = HandleLook.outlineColour;
    context.fillStyle = mode.draw(
      context,
      { vX: context.canvas.width / 2, vY: context.canvas.height / 2 },
      grown,
    );
    context.closePath();
    context.fill();
    context.stroke();
    context.restore();
  }

  /// how wide or high what was painted on the canvas is, whichever is more, in its pixels
  private static paintedSize(context: CanvasRenderingContext2D): number {
    const width = context.canvas.width;
    const height = context.canvas.height;
    const pixels = context.getImageData(0, 0, width, height).data;
    let left = width,
      right = -1,
      top = height,
      bottom = -1;
    for (let y = 0; y < height; ++y)
      for (let x = 0; x < width; ++x)
        if (pixels[(y * width + x) * 4 + 3] > 0) {
          left = Math.min(left, x);
          right = Math.max(right, x);
          top = Math.min(top, y);
          bottom = Math.max(bottom, y);
        }
    return right < 0 ? 0 : Math.max(right - left, bottom - top) + 1;
  }

  /*
    How much the symbol of that mode is grown, or shrunk where it is less than nought, to be
    that size: the symbols of the handles differ in size, and in the buttons they look alike.
    It is painted on a spare canvas and measured, at nought and at a few pixels, and the growth
    is taken from the line through the last two, a few times, until it is within a pixel. The
    lines keep their width, as the symbol is drawn anew, not stretched.
  */
  private static grownToFit(mode: HandleMode, size: number): number {
    const room = Math.ceil(size * 3);
    const spare = (
      <canvas width={String(room)} height={String(room)} />
    ) as HTMLCanvasElement;
    const context = spare.getContext('2d', { willReadFrequently: true });
    if (!context) return 0;

    let before = 0;
    ModeChooser.paint(context, mode, before);
    let sizeBefore = ModeChooser.paintedSize(context);
    let grown = 4 * (app.dpiScale || 1);
    ModeChooser.paint(context, mode, grown);
    let sizeNow = ModeChooser.paintedSize(context);
    for (
      let round = 0;
      round < 6 && sizeNow !== sizeBefore && Math.abs(sizeNow - size) > 1;
      ++round
    ) {
      const next =
        grown + ((size - sizeNow) * (grown - before)) / (sizeNow - sizeBefore);
      before = grown;
      sizeBefore = sizeNow;
      grown = next;
      ModeChooser.paint(context, mode, grown);
      sizeNow = ModeChooser.paintedSize(context);
    }
    return sizeNow ? grown : 0;
  }

  /// how far the mouse may go from the popup, in CSS pixels, and for how long, in
  /// milliseconds, before it closes
  private static readonly margin: number = 48;
  private static readonly grace: number = 300;

  /// how long the mouse rests on a button before its text shows, in milliseconds
  private static readonly textDelay: number = 500;

  private readonly modes: HandleModes;

  /// what the popup is shown for: the selection whose handle it switches
  private belongsTo: string = '';
  private readonly pill: HTMLElement;
  private readonly buttons: HTMLElement[] = [];

  /// the button the keys are on, which Return chooses
  private lit: number;

  /// a press held on the handle opened it, and its release is still to come
  private heldOpen: boolean;

  /// whether the mouse was on the popup once; one the keys opened stays until it has been
  private mouseCameIn: boolean;

  /// the button a press on the popup began on
  private pressedOn: number | null = null;

  private leaveWait: any = null;
  private textWait: any = null;

  private readonly listeners: [EventTarget, string, (event: any) => void][] =
    [];

  private constructor(
    modes: HandleModes,
    at: { x: number; y: number },
    angle: number,
    opening: ModeChooserOpening,
  ) {
    this.modes = modes;
    this.lit = modes.current();
    this.heldOpen = opening === 'press';
    this.mouseCameIn = opening !== 'key';

    // a pill upside down would turn the symbols over, so it runs the other way then
    let along = angle;
    while (along > Math.PI / 2) along -= Math.PI;
    while (along <= -Math.PI / 2) along += Math.PI;

    const entries = modes.entries();
    const size = ModeChooser.buttonSize;
    const gap = ModeChooser.gap;

    this.pill = (
      <div class="mode-chooser" role="menu" aria-orientation="horizontal" />
    ) as HTMLElement;
    entries.forEach((mode: HandleMode, index: number) => {
      const button = this.buttonFor(mode, index, along);
      this.buttons.push(button);
      this.pill.appendChild(button);
    });

    // the middle of the button in use lies on the point, the pill turned around it
    const toTheMiddle = gap + modes.current() * (size + gap) + size / 2;
    this.pill.style.left = at.x + 'px';
    this.pill.style.top = at.y + 'px';
    this.pill.style.transform =
      'rotate(' +
      along +
      'rad) translate(' +
      -toTheMiddle +
      'px, ' +
      -(gap + size / 2) +
      'px)';
    document.body.appendChild(this.pill);
    this.keepInTheWindow();
    this.showTheLight();

    this.listen(document, 'keydown', (event: KeyboardEvent) =>
      this.onKey(event),
    );
    this.listen(document, 'pointerdown', (event: PointerEvent) =>
      this.onPressAnywhere(event),
    );
    this.listen(document, 'pointerup', (event: PointerEvent) =>
      this.onReleaseAnywhere(event),
    );
    this.listen(document, 'pointermove', (event: PointerEvent) =>
      this.onMouseAnywhere(event),
    );
    this.listen(document, 'wheel', () => this.end());
    this.listen(window, 'resize', () => this.end());
    this.listen(window, 'blur', () => this.end());
  }

  /// a button for that mode, its symbol upright on a pill laid at that angle
  private buttonFor(
    mode: HandleMode,
    index: number,
    along: number,
  ): HTMLElement {
    const size = ModeChooser.buttonSize;
    const scale = app.dpiScale || 1;
    const symbol = (
      <canvas
        class="mode-chooser-symbol"
        width={String(Math.round(size * scale))}
        height={String(Math.round(size * scale))}
        style={{ transform: 'rotate(' + -along + 'rad)' }}
      />
    ) as HTMLCanvasElement;
    const context = symbol.getContext('2d');
    if (context)
      ModeChooser.paint(
        context,
        mode,
        ModeChooser.grownToFit(mode, ModeChooser.symbolSize * scale),
      );

    const current = index === this.modes.current();
    const button = (
      <div
        class={'mode-chooser-button' + (current ? ' current' : '')}
        role="menuitemradio"
        aria-checked={current ? 'true' : 'false'}
        aria-label={mode.text}
        data-cooltip={mode.text}
        onPointerEnter={() => this.onEnter(index)}
        onPointerLeave={() => this.onLeave()}
        onPointerDown={(event: PointerEvent) => this.onPress(index, event)}
        onPointerUp={(event: PointerEvent) => this.onRelease(index, event)}
      >
        {symbol}
      </div>
    ) as HTMLElement;
    return button;
  }

  private listen(
    target: EventTarget,
    type: string,
    listener: (event: any) => void,
  ): void {
    target.addEventListener(type, listener, true);
    this.listeners.push([target, type, listener]);
  }

  /// moves the pill as little as it takes to lie inside the window
  private keepInTheWindow(): void {
    const box = this.pill.getBoundingClientRect();
    const shift = (start: number, end: number, room: number): number =>
      start < 0 ? -start
      : end > room ? Math.max(room - end, -start)
      : 0;
    const across = shift(box.left, box.right, window.innerWidth);
    const down = shift(box.top, box.bottom, window.innerHeight);
    if (!across && !down) return;
    this.pill.style.left = parseFloat(this.pill.style.left) + across + 'px';
    this.pill.style.top = parseFloat(this.pill.style.top) + down + 'px';
  }

  private showTheLight(): void {
    this.buttons.forEach((button: HTMLElement, index: number) =>
      button.classList.toggle('lit', index === this.lit),
    );
  }

  private onEnter(index: number): void {
    this.lit = index;
    this.showTheLight();
    this.waitForTheText(index);
  }

  private onLeave(): void {
    this.dropTheText();
  }

  private waitForTheText(index: number): void {
    this.dropTheText();
    this.textWait = app.timerRegistry.setTimeout(
      'modeChooserText',
      () => {
        this.textWait = null;
        app.map?.tooltip?.show(this.buttons[index]);
      },
      ModeChooser.textDelay,
    );
  }

  private dropTheText(): void {
    if (this.textWait !== null) {
      app.timerRegistry.clearTimeout(this.textWait);
      this.textWait = null;
    }
    // the text of one of its buttons goes, the text of any other widget stays
    this.buttons.forEach((button: HTMLElement) =>
      app.map?.tooltip?.hide(button),
    );
  }

  private onPress(index: number, event: PointerEvent): void {
    this.pressedOn = index;
    event.preventDefault();
    event.stopPropagation();
  }

  /*
		A release on the button the press began on chooses it, as a button does. The release of
		the press held on the handle chooses the button it comes on where that is another mode,
		so a press may slide along the pill to the mode it wants, and leaves the popup up on the
		mode in use.
	*/
  private onRelease(index: number, event: PointerEvent): void {
    event.stopPropagation();
    const held = this.heldOpen;
    this.heldOpen = false;
    const pressed = this.pressedOn;
    this.pressedOn = null;
    if (pressed === index || (held && index !== this.modes.current()))
      this.choose(index);
  }

  /// a release off the buttons ends the press; one on a button is the button's
  private onReleaseAnywhere(event: PointerEvent): void {
    if (this.pill.contains(event.target as Node)) return;
    this.heldOpen = false;
    this.pressedOn = null;
  }

  /// a press off the popup closes it and goes on to what it was pressed on
  private onPressAnywhere(event: PointerEvent): void {
    if (!this.pill.contains(event.target as Node)) this.end();
  }

  /// the mouse going further from the popup than the margin closes it after the grace time
  private onMouseAnywhere(event: PointerEvent): void {
    const box = this.pill.getBoundingClientRect();
    const margin = ModeChooser.margin;
    const near =
      event.clientX >= box.left - margin &&
      event.clientX <= box.right + margin &&
      event.clientY >= box.top - margin &&
      event.clientY <= box.bottom + margin;

    if (near) {
      if (
        event.clientX >= box.left &&
        event.clientX <= box.right &&
        event.clientY >= box.top &&
        event.clientY <= box.bottom
      )
        this.mouseCameIn = true;
      if (this.leaveWait !== null) {
        app.timerRegistry.clearTimeout(this.leaveWait);
        this.leaveWait = null;
      }
      return;
    }

    if (!this.mouseCameIn || this.leaveWait !== null) return;
    this.leaveWait = app.timerRegistry.setTimeout(
      'modeChooserLeave',
      () => {
        this.leaveWait = null;
        this.end();
      },
      ModeChooser.grace,
    );
  }

  /// Left and Right go along the buttons, Return chooses, Esc closes; any other key closes it
  /// and goes on to what it would do.
  private onKey(event: KeyboardEvent): void {
    const count = this.buttons.length;
    if (event.key === 'ArrowLeft' || event.key === 'ArrowRight') {
      this.lit =
        (this.lit + (event.key === 'ArrowLeft' ? count - 1 : 1)) % count;
      this.showTheLight();
    } else if (event.key === 'Enter') {
      this.choose(this.lit);
    } else if (event.key === 'Escape') {
      this.end();
    } else {
      this.end();
      return;
    }
    event.preventDefault();
    event.stopPropagation();
  }

  private choose(index: number): void {
    this.end();
    if (index !== this.modes.current()) this.modes.choose(index);
    app.sectionContainer?.requestReDraw();
  }

  private end(): void {
    if (ModeChooser.shown === this) ModeChooser.shown = null;
    for (const [target, type, listener] of this.listeners)
      target.removeEventListener(type, listener, true);
    this.listeners.length = 0;
    if (this.leaveWait !== null) app.timerRegistry.clearTimeout(this.leaveWait);
    this.leaveWait = null;
    this.dropTheText();
    this.pill.remove();
  }
}
