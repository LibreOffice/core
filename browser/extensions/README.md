# Online JS extensions

An extension is a directory (or zip, for the integrator preset pipeline) containing a
`manifest.json` plus whatever HTML/JS/CSS/icon files it references.

The name of the directory is the extension's ID, e.g. `com.example.wordcount`. It must
consist of ASCII letters, digits, `.`, `_` and `-`, must not start with `.`, and must
be at most 255 characters long.

## manifest.json fields

| Field | Meaning |
|---|---|
| `manifestVersion` | Currently always `"0.2"`. Bumped on backwards-incompatible changes. |
| `name` | Human-readable name shown in the notebookbar tab, menu, and panel header when `entry` is set. Unused for a commands-only extension. |
| `entry` | Path (relative to the manifest) to the HTML page loaded into the sidebar panel's iframe. Omit it for a commands-only extension with no sidebar UI. |
| `icon` | Path (relative to the manifest) to an icon shown in the notebookbar's "Extensions" tab, on the extension's toggle button when `entry` is set, and on the dropdown that offers its `contributes.extensionsMenu` commands. A generic icon stands in when it is absent. See `contributes.commands[].icon` for a per-command icon. |
| `supports` | Array of doc classes: `"text"`, `"spreadsheet"`, `"presentation"`, `"drawing"`. Absent or empty means all. |
| `remote` | Array of paths (relative to the manifest) to the JS files that add to the object `remote` the functions that the panel calls in the kit through `cool.remote`. See "Calling into the kit" below. |
| `contributes` | See below. |

An extension with `entry` gets a toggle button in the notebookbar's "Extensions" tab
and the compact-UI "Extensions" menu; activating it opens `entry` as a foldable
sidebar panel. This is unrelated to `contributes` below and works the same regardless
of whether the extension also declares commands.

## Calling into the kit

The panel runs in an iframe in the browser, and code that works on the document
runs in the kit, with the Apps Script services and the UNO API. The kit only runs
code that is installed with the extension. The files that the manifest's `remote`
field lists add the functions that the panel can call to the object `remote`:

```json
"remote": ["remote.js"]
```

```js
remote.readParagraph = function readParagraph(n) {
    return DocumentApp.getActiveDocument().getBody().getChildren()[n - 1].getText();
};
```

The files run in the order of the list, in one context in which `const remote = {}`
is already declared, so they can use each other's top-level functions, and they
must add to `remote` rather than declare or assign it. (A function expression that
repeats the name, as above, gives the function its name in the stack traces of
errors, which a function assigned to a property does not get otherwise.)

The `remote` files of an installed extension stay on the server, so the panel's pages
cannot load them. In the same way, the pages of an installed Apps Script add-on cannot
load its `.gs` and `.js` files.

The name of such a function must not contain whitespace or lone surrogates, and must not start
with `on`, as such names are kept for functions that the kit calls on its own (like `onStartup`,
see "Running code when a document loads" below).
The panel calls one of them
through `cool.remote`, which returns a promise of the function's return value:

```js
const text = await cool.remote.readParagraph(3);
```

The arguments and the return value travel as JSON. Each call runs the files in a
fresh QuickJS context, so nothing is kept from one call to the next. An exception
in the kit rejects the promise with an error whose stack names the lines of the
`remote` files. `cool.document.onSelectionChanged` and `cool.document.onModified`
take a function in the panel that the kit calls back when the selection or the
document changes.

## Running code when a document loads

The kit calls the function `onStartup` of the object `remote` itself, when the extension has one,
once a document that the extension supports has loaded.  It passes an object `registry`, with which
the function can register what the extension provides for all documents (only a proofreader so far,
see "Proofreading" below).  In Collabora Online, each document has a kit process of its own, so the
function runs once for each document, with the first user who may run extensions in it (and again
when the document loads anew, e.g. after its kit process ended unexpectedly).  In the desktop apps,
one process serves all documents, so the function runs only for the first of them.  It should
therefore only make registrations, and not work on the document or depend on a user.  The kit stops
the function after 10 seconds, and also when it takes more than 256 MiB of memory.

## Proofreading

An extension can proofread the text of Writer documents.  To do so, its `onStartup` should register
a function of `remote` that checks a paragraph, together with the languages that the function
checks, as BCP 47 language tags (where a tag without a region, like `en`, covers that language in
all regions):

```js
remote.onStartup = function onStartup(registry) {
    registry.registerProofreader({ languages: ['de-DE', 'en-US'], check: 'check' });
};

remote.check = function check(text, language) {
    return [{ start: 5, length: 5, message: 'Repeated word', rule: 'repeated-word',
              suggestions: ['is'] }];
};
```

The check function gets the text of a paragraph and its language tag, and should return an array of
findings.  `start` and `length` count UTF-16 code units, as the indexes of a JS string do, and
either `message` or `suggestions` can be left out, as can `rule`.  The kit calls the function for
each paragraph that it proofreads, while the user may be editing, so the function should work on
its arguments alone, and not use the Apps Script services or the UNO API.  It should return within
a few seconds, as the kit stops a call after 10 seconds, and also when it takes more than 256 MiB of
memory.  A registered proofreader takes the place of the built-in one for its languages.

## contributes

Lets an extension put commands directly into the classic menu and/or the
notebookbar, without needing its sidebar panel (if it has one) to ever be opened.
`contributes` is a string naming a separate JSON file (relative to the manifest,
resolved the same way `entry`/`icon` are) holding the object described below -
kept out of `manifest.json` itself so an extension's UI wiring, however long it
gets, never crowds out that file's own metadata.

manifest.json:

```json
{
  "manifestVersion": "0.2",
  "name": "Commands demo",
  "supports": ["text"],
  "remote": ["commands/dates.js"],
  "contributes": "ui.json"
}
```

ui.json:

```json
{
  "commands": [
    { "id": "insertDate", "title": "Insert Date", "icon": "icon.svg" }
  ],
  "menus": {
    "insert": ["insertDate"]
  },
  "notebookbar": [
    {
      "tab": "Commands Demo",
      "insertAfter": "Home",
      "groups": [
        {
          "id": "dateGroup",
          "label": "Date",
          "items": [
            { "type": "button", "command": "insertDate", "size": "large" }
          ]
        }
      ]
    }
  ]
}
```

- `contributes.commands` - choosing a command runs the function of `remote` (see
  "Calling into the kit" above) that has the command's id as its name, in the
  kit, e.g. for commands/dates.js in the extension's `remote` list:

  ```js
  remote.insertDate = function insertDate() {
      var doc = DocumentApp.getActiveDocument();
      // ... call into the document via the API ...
  };
  ```

  A command may instead set `"panel": true`. Choosing it opens
  the extension's sidebar panel (`entry`) if it is not showing and posts the
  command id to the iframe, where `cool.js` calls `cool.onCommand(id)`:

  ```js
  cool.onCommand = function (id) {
      if (id === 'run') runProgram();
  };
  ```

  Use this when the extension's logic lives in the panel (an interpreter, an
  editor, anything with state or UI) rather than in the kit. Panel commands
  still get their label and icon from `contributes.commands` and can be placed
  in the notebookbar, in menus, in the context menu and on key bindings like
  any other command; only the target differs.
  A referenced function runs when its command is chosen from the menu or
  notebookbar. It only has access to the API shown above - no DOM, no network,
  no other browser capability - and it runs without ever loading a visible panel,
  so the command works whether or not the extension has a sidebar UI at all. `icon`
  is optional and shown on a notebookbar button or dropdown entry that references
  this command - the classic menu never renders it.

- `contributes.extensionsMenu` offers commands under the extension's own name, in the
  Extensions menu and as a dropdown in the Extensions notebookbar tab, in the order
  given:

  ```json
  "extensionsMenu": [
    { "command": "insertDate" },
    { "separator": true },
    { "command": "about" }
  ]
  ```

  For an extension whose commands are its whole user interface. An extension that
  wants its commands in a document menu of its own choosing uses `menus` below
  instead; the two are independent, and a command may appear in both.

- `contributes.menus` maps an existing top-level classic-menu id (`file`, `editmenu`,
  `view`, `insert`, `format`, and so on, depending on the document type) to a list of
  command ids appended to the end of that menu.

- `contributes.notebookbar` is a list of brand-new notebookbar tabs the extension adds -
  `{ tab, insertBefore?, insertAfter?, groups }`. `tab` is the new tab's own
  label and must not collide with an existing tab's name (`Home`, `Insert`, `Format`,
  ...). `insertBefore`/`insertAfter` (mutually exclusive) name an *existing* tab to
  position the new one next to; omitting both appends it at the end of the notebookbar.
  There is no way to name an existing tab and land content inside it - an extension
  only ever gets its own tab(s), never a foothold in Home/Insert/etc. - matching how
  Microsoft's modern Office Add-ins platform restricts ribbon extensibility to "your
  own tab, positioned next to a built-in one," rather than the older, more permissive
  model of injecting straight into a built-in tab's own groups.

  `groups` is a closed, three-node schema for what a tab may contain - not raw
  notebookbar layout, and not HTML:

  ```json
  "groups": [
    {
      "id": "dateGroup",
      "label": "Date",
      "items": [
        { "type": "button", "command": "insertDate", "size": "large" },
        { "type": "separator" },
        { "type": "button", "command": "insertTime" },
        {
          "type": "menu",
          "title": "Formats",
          "icon": "formats.svg",
          "items": [
            { "command": "insertIsoDate" },
            { "command": "insertLocaleDate" }
          ]
        }
      ]
    }
  ]
  ```

  A **group** (`{ id, label, items }`) is a labeled cluster, like Writer's "Clipboard"
  or "Font" group - it collapses into a dropdown on its own when the window is too
  narrow, the same as every built-in group. Each entry in `items` is one of exactly
  three kinds:
  - **button** - `{ type: "button", command, size?: "large" | "small" }` (default
    `"small"`). `size` chooses a tall icon-over-label button or a compact
    icon-beside-label one. Label and icon come from the referenced command, not from
    the button itself.
  - **separator** - `{ type: "separator" }`, a vertical divider between items in the
    same group. (A separator is also inserted automatically between groups - not
    something you declare.)
  - **menu** - `{ type: "menu", title, icon?, items: [{ command }, ...] }`, a dropdown
    button. `items` is deliberately flat - one level of commands, no nested menu -
    there is no submenu-of-a-submenu case.

  Nothing else is accepted: no raw containers, comboboxes, checkboxes, or other
  layout primitives. A `command` that isn't declared in `contributes.commands`, or an
  item whose `type` isn't one of the three above, is dropped with a console warning
  rather than breaking the rest of the tab.

- `contributes.contextMenu` is a flat list of `{ command, contexts? }` entries
  added to the document's right-click menu:

  ```json
  "contextMenu": [
    { "command": "insertDate" },
    { "command": "makeBold", "contexts": ["text-selection"] }
  ]
  ```

  Every extension that contributes at least one matching entry gets its own
  group at the end of the menu, after a separator - an entry is never
  inserted among the document's own items, the same "own space only" rule
  `contributes.notebookbar` follows for the notebookbar. `contexts` (optional;
  omitting it, or passing an empty array, always shows the entry) narrows
  which right-click menu the entry appears in, using one of:
  - `"text-selection"` - shown only when text is selected.
  - `"image"` - shown only when an image or other graphic object is
    selected.

  The existing top-level `supports` field still decides which document
  types load the extension at all, so a Calc-only entry belongs in
  `supports: ["spreadsheet"]`, not in `contexts`.

- `contributes.contextToolbar` is a flat list of `{ command }` entries
  added to the floating toolbar that appears over a mouse text selection:

  ```json
  "contextToolbar": [
    { "command": "makeBold" }
  ]
  ```

  That toolbar only ever shows on desktop, outside read-only mode, outside
  Calc, and only while a selection exists, so there is no `contexts` field
  here the way there is for `contributes.contextMenu` - the toolbar's own
  show logic already covers it. All extensions' buttons share one
  separator after the toolbar's own built-in content, the same "own space,
  appended at the end" rule as the other three contribution points.

- `contributes.keybindings` is a flat list of `{ command, key, modifier? }`
  entries binding a command to a key combination:

  ```json
  "keybindings": [
    { "command": "insertDate", "key": "d", "modifier": ["ctrl", "alt", "shift"] }
  ]
  ```

  `modifier` is an array drawn from `"ctrl"`/`"alt"`/`"shift"` - `"ctrl"`
  already means Cmd on macOS, the same as every built-in shortcut. Every
  `key` needs at least `"ctrl"` or `"alt"` in `modifier`: without them a
  letter would fight with ordinary typing, and Enter, Tab, Delete or an F
  key already means something in the document. Such a binding is
  rejected with a console warning. A combination that collides with an
  existing shortcut is also rejected with a console warning rather than
  registered. That covers the editor's own shortcuts, those of the user's
  interface language, the document commands' shortcuts that the editor
  knows about (Ctrl+Alt+D inserts an endnote, for example), and the
  bindings of other extensions. The engine has further shortcuts that
  the editor does not know about, so a combination with all three
  modifiers is the safest choice. Pressing the
  combination in read-only (viewing) mode shows the same "you are in
  view mode" attention animation a built-in shortcut shows, rather than
  running the command.

Command ids are namespaced internally so two extensions can never collide.
A command id must not contain whitespace.

## Localization

Extensions are translated the same way as the rest of COOL: gettext catalogs,
English strings as message ids, translations from Weblate. An extension author
writes English in one place and never edits a translation file.

Where the strings live and how they are picked up:

- `manifest.json` `name`, and in the contributes file every command `title`,
  notebookbar `tab`, group `label` and dropdown menu `title`, are message ids.
  Discovery translates them in place for the UI language, so the notebookbar, menus,
  context menu, selection toolbar and panel header all show translated text.
- Panel and dialog pages are opened as `entry?lang=<UI language>&dir=<ltr|rtl>`.
  `cool.js` exposes `cool.lang` and `cool.dir`, loads the catalog, and offers
  gettext helpers: `cool._('Insert')`, `cool._n('%d word', '%d words', n)`, and
  markup attributes translated on load: `data-l10n` (text content),
  `data-l10n-title`, `data-l10n-placeholder`, `data-l10n-aria-label`.
  `cool.l10n.ready` is a Promise that resolves once the catalog is in, for pages
  that build strings in script; `cool.l10n.apply(element)` translates markup
  added later. `cool.lang` is also the right input for `Intl` formatting.
- Kit-side command functions receive `{ lang, dir }` as their argument.

Files:

- `po/<id>.pot` is the template, generated by `make pot` (which runs
  `util/extension-pot.py <dir>` for every extension). It collects the manifest
  and contributes strings, the `data-l10n*` attributes of HTML files, and
  `cool._()` / `cool._n()` calls in JS files.
- `po/<lang>.po` are the translations, maintained on Weblate like `browser/po`
  (language codes as there: `de`, `pt_BR`, `zh_CN`, `ca_valencia`). Do not edit
  them by hand; `make l10n` updates them to the regenerated template.
- `l10n/<lang>.json` is what runs. The build makes it from the po files with
  `util/po2json.py` when it installs the extension; an integrator shipping a
  zip includes these JSON files directly. The lookup tries `pt_BR` then `pt`
  for a `pt-BR` UI, and English needs no catalog.

`com.collaboraoffice.demo-commands` (notebookbar and menu strings) and
`com.collaboraoffice.demo-wordcloud` (a panel) show the pattern.

## The frame of an extension page

An extension's panel and dialog pages run in sandboxed frames with an origin of their own, as an
HtmlService page has in GAS.  So a page cannot use module scripts, `fetch` the extension's own
files, start a `Worker` from one of them, or use `localStorage`, `sessionStorage` or cookies.  It
should load its scripts with plain `<script src>` elements, can read files with `cool.readFile`,
and can start a worker from a `blob:` URL of the worker's text (as e.g. the
`com.collaboraoffice.librelogo` demo extension does).

## Reading the extension's own files

`cool.readFile(path)` returns a promise of the text of a file of the extension, with `path` relative
to the page as for `fetch`.  (This works when the extension page's frame has an origin of its own
and a `fetch` of the extension's files would fail.)

    const table = JSON.parse(await cool.readFile('l10n/table.json'));

## Saving a generated file

`cool.saveFile(filename, content, mimeType)` hands a file the extension built to
COOL, which saves it the platform way: a download in the browser (Online), a
native save panel in the desktop app (CODA). `content` is a string (text) or a
`Uint8Array` / `number[]` of bytes. It returns a promise resolving to how it was
saved (`"download"`, `"filesystem"`). Only the base name of `filename` is used.

    await cool.saveFile('picture.svg', svgText, 'image/svg+xml');

## Google Apps Script add-ons

A directory holding an `appsscript.json` instead of a `manifest.json` is a
Google Apps Script editor add-on, and COOL runs it without any file of ours
added to it. Discovery synthesizes the manifest such a directory has no room
for: the name comes from
a `setTitle("...")` call or an `APP_TITLE`-style constant in the sources, and
the target document types come from which of `DocumentApp`, `SpreadsheetApp`
and `SlidesApp` the sources mention.

An add-on can have a `_cool-gas-manifest.json` next to its `appsscript.json`, with the fields
`manifestVersion`, `name`, `icon`, `supports` and `contributes` of a native extension's
`manifest.json` (see above).  Each of them is optional, and `name`, `icon` and `supports` take
precedence over what discovery derives.  An empty `supports` stands for all document types, while an
absent one keeps what discovery derives.  (There is no `entry`, as an add-on opens its sidebar
itself.)

The pieces:

| File | Role |
|---|---|
| `gas-wrapper.html` | The page loaded into a sidebar panel. It reads the add-on's server sources and the requested HTML through the main window, and grafts the HTML into itself, expanding `<?!= include('name') ?>`. |
| `gas-shim.js` | Client half. Exposes `google.script.run` as a Proxy, so a leaf call asks the main window to run the named function in the kit, through the kit half. |
| `engine/scriptinterop/js/prelude.js` | Kit half, which the kit runs ahead of every script. It sets up the Apps Script services that work the same for any script (`DocumentApp`, `SlidesApp`, `SpreadsheetApp`, `Utilities`, `Logger`, `Session`), and defines the runner that shims the services that depend on the add-on and then calls the named function. |

The sidebar and dialog frames run in a sandbox without `allow-same-origin`, so
they have an origin of their own, as HtmlService pages do in GAS, and they reach
COOL only through the messages that `gas-shim.js` and `cool.js` send. Their
popups stay in that sandbox, too, so a sign-in popup that an add-on opens has no
cookies of its own, and a sign-in through it cannot complete. All that holds
where COOL is served over http(s). The desktop apps load extensions over
file://, where such a frame could not load its scripts, so there the frames keep
the sandbox of a native extension's frame for now.

An Apps Script project keeps its server code in `.gs` files in the web editor,
which clasp writes out as `.js` on disk. All `.gs` and `.js` files of the add-on's
directory count as its code (even when there are files of both kinds).

### Menu-driven add-ons

An add-on's `onOpen()` builds its menu by calling `createAddonMenu().addItem(...)`.
Extension load asks the runner for that menu through the reserved name
`__coolGasMenu`, which runs `onOpen()` and returns the items its
`createAddonMenu()` built. Each item becomes a contributed command placed in
`contributes.extensionsMenu`. The add-on's items then sit under its own name in
the Extensions menu and in the Extensions notebookbar tab, where an editor
add-on's menu belongs.

Choosing an item runs the item's function in the kit, with the add-on's installed
sources, the same way any contributed command
runs. Messages the add-on passes to `getUi().alert()` then appear in a modal
dialog in the document window, which the script waits on.

### Contributions beyond the menu

Apps Script gives an add-on no way to add to the context menu, the notebookbar
or the keyboard shortcuts. An add-on that wants to can name a file in the
`contributes` field of its `_cool-gas-manifest.json`, with the same content as
the `contributes` file of a native extension (see above). Only its
`extensionsMenu` is not used, as the menu that `onOpen()` builds takes that
place.

Choosing a command runs the add-on's function that has the command's id as its
name, as choosing an item of the add-on's menu runs the function that the item
names. It runs in the kit like the add-on's other server code, with all of the
shimmed services:

```js
function editMath() {
    openEditor('general');
}
```

```json
{
  "commands": [
    { "id": "editMath", "title": "Edit with MathType" }
  ],
  "contextMenu": [
    { "command": "editMath", "contexts": ["image"] }
  ]
}
```

Titles are translated through the add-on's `l10n/<lang>.json`, as for a native
extension.

### What the shims cover

`DocumentApp` and `SpreadsheetApp` (documents, sheets, ranges, the active
selection and cursor), `HtmlService`, `PropertiesService.getUserProperties`
(stored in the main window's `localStorage`) and `getDocumentProperties` (stored
in one custom document property per add-on), `LanguageApp.translate`, `Session`,
`Utilities` and `Logger`. A sidebar or dialog that uses `localStorage` itself gets
the add-on's own entries, which the main window keeps, through the `Storage`
methods only, and its `sessionStorage` lasts as long as the frame.

`getUi().alert()` and `Browser.msgBox()` show a modal dialog in the document
window, as in GAS, and the script waits for the button that closes it. Script
properties, `getUi().prompt()`, the dialog calls and installable triggers all
throw, naming what was missing.

Anything else is simply absent, so an add-on that reaches for it fails naming
the call. That is the point of packaging real add-ons unmodified: what they need
and we do not have shows up as a gap in the shims rather than as a patch to
someone else's sample.

### Where the two spreadsheet models differ

Two differences are in the sheet itself rather than in any call, and an add-on
written for Sheets can be surprised by both.

A sheet here has a fixed grid, a million rows by sixteen thousand columns, and
deleting rows shifts the cells below up and leaves blank rows at the bottom. In
Sheets a grid grows and shrinks, so an add-on that deletes rows to trim a sheet
finds the row count unchanged afterwards.

`getMaxRows()` therefore returns that million, and an add-on that asks for the
values of a range spanning every row gets a million cells read one at a time.
The call works and is slow.

## Local testing

`make -C browser install-demo-extensions` copies every directory under
`extensions/` into the build's `browser/dist/extensions/`. This only works in an
`--enable-debug` build. For COOL, `extensions/index.json` is synthesized at
runtime, so copying extension directories in directly (without the make
target) works too; for CODA, only the make target writes `index.json`, so
copying directories in directly does not.

Extension discovery itself is gated on the `experimental_features` runtime flag.
