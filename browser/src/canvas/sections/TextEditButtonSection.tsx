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
  The Edit Text button, at the top of the view of the document and in its middle. On a touch screen
  it is there while one object is selected whose text may be edited, and a press starts the text
  edit of that object, as F2 does. Without a mouse or keys the button is the way into the text of a
  shape.
  The section is bound to the tiles, so it covers the view of the document and starts where the
  view starts, under the ruler while there is one. It takes no events itself. The presses on the
  button reach the button, and the rest of the section lets them through to the canvas.
*/
class TextEditButtonSection extends HTMLObjectSection {
  boundToSection: string = app.CSections.Tiles.name;
  documentObject: boolean = false;
  interactable: boolean = false;
  processingOrder: number = app.CSections.TextEditButton.processingOrder;
  drawingOrder: number = app.CSections.TextEditButton.drawingOrder;
  zIndex: number = app.CSections.TextEditButton.zIndex;

  /// Whether a layouting task waits to add the section or take it away.
  private static updatePending: boolean = false;

  /*
    The kinds of object, as the drawing layer numbers them, whose text may be edited: 2 to 13 the
    lines, the rectangles, the ellipses, the polygons and the curves, 16 a text, 20 a title, 21 an
    outline, 22 a picture, 24 a connector, 25 a caption, 26 and 27 the polygons of a path, 29 a
    measurement, 33 a custom shape and 35 a table.
  */
  private static readonly kindsWithText: number[] = [
    2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 16, 20, 21, 22, 24, 25, 26, 27, 29,
    33, 35,
  ];

  /// The width of the section in CSS pixels, as it was last written to the page.
  private widthWritten: number = -1;

  constructor() {
    super(
      app.CSections.TextEditButton.name,
      0,
      0,
      new cool.SimplePoint(0, 0),
      'text-edit-section',
    );
    const div = this.getHTMLObject();
    div.style.height = 'auto';
    div.replaceChildren(
      <button
        type="button"
        class="button button-primary"
        onClick={() => TextEditButtonSection.press()}
      >
        {_('Edit Text')}
      </button>,
    );
    // a press leaves the keyboard focus on the document
    div.addEventListener('mousedown', (event: MouseEvent) =>
      event.preventDefault(),
    );
  }

  /// Adds the section or takes it away, as the selection is now. The sections change in a
  /// layouting task, and only where the section is there and is not wanted, or the other way.
  public static follow(): void {
    if (TextEditButtonSection.updatePending) return;
    if (TextEditButtonSection.isWanted() === TextEditButtonSection.isThere())
      return;
    TextEditButtonSection.updatePending = true;
    app.layoutingService.appendLayoutingTask(() => {
      TextEditButtonSection.updatePending = false;
      TextEditButtonSection.update();
    });
  }

  /// Whether the section is among the sections of the canvas now.
  private static isThere(): boolean {
    return !!app.sectionContainer?.doesSectionExist(
      app.CSections.TextEditButton.name,
    );
  }

  /*
    The button is there on a touch screen, in a presentation, a drawing or a spreadsheet that the
    client draws from the objects, while the document may be edited and no mode is on. Exactly one
    object is selected, of one of the kinds in kindsWithText, outside an object active in place,
    and nobody edits its text. A group, a 3D scene and a chart are of none of those kinds.
  */
  private static isWanted(): boolean {
    if (!window.touch.currentlyUsingTouchscreen()) return false;
    if (!RenderManager.drawsFromObjects()) return false;
    const docType = app.map._docLayer?._docType;
    if (
      docType !== 'presentation' &&
      docType !== 'drawing' &&
      docType !== 'spreadsheet'
    )
      return false;
    if (!app.map.isEditMode() || Interaction.modeOn()) return false;
    if (app.file.textCursor.visible) return false;

    const selected = GraphicSelection.selectedObjectIDs;
    if (selected.length !== 1) return false;
    const object = RenderGeometrySection.objectOf(selected[0]);
    if (
      object?.objectKind === undefined ||
      !TextEditButtonSection.kindsWithText.includes(object.objectKind) ||
      object.textEdit
    )
      return false;
    return Interaction.placeOf(selected).kind !== 'inPlace';
  }

  private static update(): void {
    const container = app.sectionContainer;
    if (!container) return;
    const wanted = TextEditButtonSection.isWanted();
    const there = TextEditButtonSection.isThere();
    if (wanted && !there) container.addSection(new TextEditButtonSection());
    else if (!wanted && there)
      container.removeSection(app.CSections.TextEditButton.name);
  }

  /*
    Starts the text edit of the selected object, as F2 does. A spreadsheet has no command for it
    and answers the key itself, so it gets the key. The keyboard opens once the text cursor shows.
  */
  private static press(): void {
    app.map._textInput.requestKeyboardWhenCaretAppears();
    if (app.map._docLayer._docType === 'spreadsheet') {
      const f2 = (window as any).UNOKey.F2;
      app.map._docLayer.postKeyboardEvent('input', 0, f2);
      app.map._docLayer.postKeyboardEvent('up', 0, f2);
      return;
    }
    app.map.sendUnoCommand('.uno:Text');
  }

  /// The section is as wide as the view of the document, so the button stands in its middle.
  onResize(): void {
    const width = Math.round(this.size[0] / app.dpiScale);
    if (width === this.widthWritten) return;
    this.widthWritten = width;
    app.layoutingService.appendLayoutingTask(() => {
      this.getHTMLObject().style.width = width + 'px';
    });
  }
}

// Whether the document may be edited is part of whether the button is there.
app.events.on('updatepermission', () => TextEditButtonSection.follow());
