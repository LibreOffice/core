# Intro documents

The three templates in this folder are the introduction documents of Collabora Office:

- `Writer-Intro-Template.odt`
- `Calc-Intro-Template.ods`
- `Impress-Intro-Template.odp`

A user opens them from File > New.

## Before you save a template

A document stores the view it had when it was saved: the active sheet, the cell cursor of each
sheet, the page or the slide that was showing. The user gets exactly that view when the document
opens. A template that was saved on its last sheet, with the cursor in row 500, opens on that
sheet and scrolled down to that row.

So put the view back to the start, and then save:

- **Spreadsheet**: on every sheet, press Ctrl+Home to move the cursor to cell A1. Then select
  the first sheet, Introduction.
- **Text document**: press Ctrl+Home to move the cursor to the start of the document.
- **Presentation**: select the first slide, in the normal view.

To check the spreadsheet after you saved it:

    unzip -p Calc-Intro-Template.ods settings.xml | grep -oE '(ActiveTable|CursorPosition[XY])"[^<]*'

`ActiveTable` has to name the first sheet, and every `CursorPositionX` and `CursorPositionY`
has to be 0.
