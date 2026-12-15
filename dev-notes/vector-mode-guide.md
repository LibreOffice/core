# Draw and Impress in vector mode - a first overview

In vector mode the client draws the slide from the objects the engine sends, not from
picture tiles. The selection, its handles and what you do with the mouse and the keys are
worked out in the client, and the engine is told the result. This page lists what you can do,
for someone using it the first time.

The slide stands on a lawn, a workspace around it. Objects can lie on the lawn, partly or
wholly outside the slide, and are moved and selected there like any other.


## 0. Switching vector mode on

This guide covers Draw and Impress. Text documents and spreadsheets have a vector mode too, in
which the client does less itself. dev-notes/vector-rendering-modes.md says what each
application draws and handles itself.

### In the desktop application

Start it with the environment variable CODA_VECTOR set to anything, for example:

    CODA_VECTOR=1 ./qt/coda-qt --edit presentation.odp

| Part of the command | What it does |
|---|---|
| CODA_VECTOR=1 | Opens every document in vector mode, text documents and spreadsheets too. Any value that is not empty does. |
| CODA_DELAY=300 | Holds the messages between the page and the engine back by that round trip in milliseconds, as on a slow connection. |
| ACTIVATE_ADVANCED_DIAGRAM_FEATURES=1 | Also needed to work on diagrams one object at a time; without it a diagram is a plain group. Put it in front the same way. |
| --edit | Opens the document ready to edit. Without it the document opens read-only, and no handles are shown. |
| --webgl=on, --webgl=off | Starts with the 3D scenes drawn with WebGL in the page (on), or as the engine's pictures (off), as the switch Client 3D (WebGL) in the debug panel does. Without it they start as the engine's pictures. |
| --debug | Writes trace output to the terminal, for finding faults; not needed to use it. |

A full line for diagrams:

    ACTIVATE_ADVANCED_DIAGRAM_FEATURES=1 CODA_VECTOR=1 ./qt/coda-qt --edit presentation.odp

### In the browser, with a Collabora Office for Web server

Add the parameter vector=true to the address of the page that loads the document. It is the
same parameter the desktop application sets for you. Without the parameter, a server with
experimental features on opens presentations and spreadsheets in vector mode, and drawings and
text documents with tiles. vector=false opens every document with tiles.

Add webgl=true to draw the 3D scenes with WebGL from the start, and messagedelay with a round trip
in milliseconds to try a slow connection.

### At runtime: the debug panel

Ctrl + Shift + Alt + D opens and closes the debug panel. Under "Render", and Multiselection
under "Display":

| Switch | What it does |
|---|---|
| Vector | Switches vector mode on and off for the open document, at once. It starts at what the document was opened with. Switching ends the selection. |
| Vector Overlays | Draws a faint frame round every object, dashed for the objects of the master slide, and the name of the object under the pointer, for checking. It also writes to the console where a connector runs other than the engine runs it. Only with Vector on. |
| Engine copies of a drag | While a drag runs, the engine draws the objects as the drag leaves them, where the client cannot draw them right by itself (see "During a drag"). The field says how long the engine may take to answer, in milliseconds, 500 at first; 0 switches it off, as the switch does. It holds for the session and takes the place of the setting vectorEngineGhosts. Only with Vector on. |
| Multiselection | A list rather than a switch: which handles several selected objects show, the common handles on the frame round all of them, the own handles of each object, or common and own handles. It sets vectorMultiSelection and shows the handles of the selection anew at once. Only for a vector document. |
| Client 3D (WebGL) | Draws the 3D scenes in the browser with WebGL 2 instead of showing the picture the engine renders of them: the same objects, light and shade mode, with smooth edges; the lines of 3D objects as thin lines, or round tubes where they have a width. Gradients, hatches, pictures and transparency on 3D objects are drawn by the client as well. Off by default while it is young; where the browser has no WebGL 2 the engine's picture stays. While it is on in every view of a document, the engine makes no pictures of the 3D scenes; a scene the browser cannot draw after all gets its picture on request. Switched on, the slide previews with 3D scenes are drawn again with WebGL; switched off, they keep their look until their slides have come again with the engine's pictures. Only with Vector on. |


## 1. Moving around in the document

### Changing slides

| Mouse or keys | What it does |
|---|---|
| Click a slide in the slide panel | Shows that slide. |
| Page Up / Page Down | The slide before / after. |
| Home / End (Pos1 / Ende) | The first / the last slide. |

The keys change slides as in the office, while nothing is selected and no text is edited. Home
and End with Ctrl select the first and the last object of the slide instead, also when nothing
is selected (see below).

### Scrolling and zooming

| What | Mouse | Keys |
|---|---|---|
| Scroll | Mouse wheel; Shift + wheel across; the scroll bars | Arrow keys while nothing is selected |
| Zoom | Ctrl + wheel | The zoom control |
| Scroll while dragging | Drag past the edge of the view: the further out, the faster | - |
| Call off a scroll bar drag | Escape while the bar is held puts the view back | - |

Scrolling by arrow key, with nothing selected:

| Modifier | Step |
|---|---|
| none | a twentieth of the view |
| Shift | a quarter of the view |
| Ctrl | half of the view |
| Alt | one pixel |

The zoom you chose and the place you look at are kept when the window is resized.

The lawn grows to take in every object of the slide, so an object a file holds far outside the
slide can still be scrolled to.

### Selecting objects

| Mouse | What it does |
|---|---|
| Click an object | Selects it alone. Inside a group you have not entered, the click selects the group. |
| Click the selected object | Switches the points of a curve or a polygon, or the crop marks of a picture, on and off. Other objects switch nothing. Glue points are switched only by the Connector Entry Points button. See "Editing points" for where the click must land. |
| Click empty space | Selects nothing. Inside a group it leaves the group (see section 3). |
| Shift + click or Ctrl + click | Adds the object to the selection, or takes it out when it is selected. Only objects of the same level go together; an object of another level replaces the selection. |
| Alt + click | Goes through all objects under the mouse, one per click, from the front to the back. A group comes before the objects it holds, so the clicks go into groups. |
| Alt + Shift + click | The same, backwards. |
| Double click | On an object of a group: enters the group one level and selects that object. On a plain object: edits its text. |
| Drag on empty space | Draws a dashed frame and selects every object that lies wholly inside it, at the level you stand at (inside an entered group, its objects). With Shift each object in the frame changes its state: a selected one leaves the selection, the others join it. Escape while dragging drops the frame. Form controls out of design mode are left out. |
| Ctrl + drag on empty space | Draws a lasso: a dashed line where the mouse goes, smooth as a freeform line, closed by a straight edge back to where it began. It selects every object whose drawn shape lies wholly inside it, by the outline you see, not by the rectangle the object is laid out in, at the level you stand at, as the frame does; a text frame counts by its rectangle, as clicks find it. Ctrl over an object, or a press inside the selection, draws no lasso. Ctrl can be let go once the drag runs. With Ctrl + Shift each object in the lasso changes its state, as Shift does for the frame. Escape while dragging drops the lasso. On a Mac Cmd takes the place of Ctrl. |
| Right click | Opens the context menu for the object under the mouse. |

| Keys | What they do |
|---|---|
| Tab / Shift + Tab | Selects the next / the previous object of the level, going round at the end. With nothing selected it starts at the first / the last. |
| Ctrl + Home / Ctrl + End | Selects the first / the last object of the level. |
| Escape | On a page: selects nothing. In a group: selects the group, which leaves it. |
| Enter or F3 | On one selected group: enters it and selects its first object. On another object, Enter starts editing its text. |
| Ctrl + F3 | Leaves the group you stand in and selects it. |
| F2 | Starts editing the text of the selected object, as in the office. |
| Ctrl + A | Selects all objects of the slide, as in the office. |

An object selected by a key is scrolled into view.

While text is edited, every key goes to the text. Escape ends the text edit, and a click
outside the object does too.

The pointer says what a click would do: a text pointer over text, the hand over a link, the move
pointer where something can be dragged, the plain arrow elsewhere. With Ctrl held over empty space
it is a lasso, as a drag there draws one, also when Ctrl is pressed while the mouse stands still.

A click a little beside a thin line still takes the object: 8 screen pixels, whatever the zoom.
The distance can be set in the client's preferences as vectorHitTolerance, in screen pixels.


### Creating a shape by a drag

A shape chosen from the shapes grid - Insert, Shapes in the notebookbar, or Insert, "Shapes ..."
in the compact menu - is not added in the middle of the slide. The pointer turns into a cross,
and the shape is dragged out where it is to go, as in the office:

| What | What happens |
|---|---|
| Before the press | Two lines across the view meet where the drag would begin, snapped as a move snaps, with the place above and to the left of them. A line that meets an edge of another object takes the colour of the snap lines. |
| Press and drag | The shape itself shows, half see-through, in the dragged size, with its width and height beside the corner the mouse holds; towards the upper left they are negative and stand outside it. Until the engine has told how the shape looks, a frame stands in for it, so on a slow connection the drag can begin at once. |
| Shift | The shape is as wide as it is high. The square, the circle, the ring, the circle pie and the rounded square are made so anyway; for them Shift lets the drag go free, as in the office. |
| Alt | The shape is dragged from its middle. |
| Ctrl | Turns the snap over: with the grid off it snaps to the grid, and with the grid on to the edges of other objects. |
| Let go | The shape is made where it was dragged and selected at once, with its handles, as one undo step, also before the engine has answered on a slow connection. The mode is over. |
| Escape, any other key, a click without a drag (less than 3 pixels), a command, a press elsewhere, another slide, a text edit that starts | End the mode without a shape. Any other key then does what it does anywhere. |

Typing straight after letting go edits the text of the new shape at once, also before the engine
has answered: the caret shows in the middle of the shape and what is typed shows there. This holds
while the new shape is selected alone, also where it was moved or sized since; a shape turned or
slanted since shows the text once the engine has answered.

How a shape looks is asked of the engine when the mouse rests on it in the shapes grid, and kept
for the session, so a drag shows it from the first move. The looks of shapes that were created
are also kept in the browser's storage, over documents and restarts, for documents whose new
shapes take the same attributes and the same engine build. Where the attributes new shapes take
change, as by a change of the default drawing style, the kept looks are forgotten at once, and the
shape is asked for again. In the debug panel, "Keep shape looks" under Vector switched off forgets
all looks, the stored ones too, and keeps none until it is switched on again.

Shift, Alt and Ctrl take effect at once, also while the mouse stands still. Positions and sizes are
in the unit of the sidebar's Position and Size. The Shapes deck of the sidebar still adds the shape
in the middle of the slide. Snap to grid is off until you switch it on (View, Snap to Grid). In
vector mode the grid and the snap are kept as your own settings, for every document of the kind.

While a mode is on, a bar at the top of the document says what to do next. Cancel leaves the mode
without an object. Finish, shown where there is something to make, does what Enter does. The
button you chose the mode with stays pressed while the mode is on, and pressing it again finishes
the mode as Enter does.

### Creating a text box

Insert, Text Box - in the notebookbar, the compact menu or the compact toolbar - puts one into the
same mode for text, with the office's text pointer, a cross with a text cursor beside it:

| What | What happens |
|---|---|
| Drag | A text box of the dragged width, which grows downwards with its text; a drag only across is enough. |
| Click on empty space | A text starts at that point and grows to the right while typing, without wrapping. |
| Click on an object that holds text | The mode ends and the text of that object is edited, with the cursor where it was clicked. |

Either new text is in text edit at once, also before the engine has answered: the text shows
selected with the caret in it, and what is typed shows at once. The engine tells how a new text
looks when the mode starts, and that look is kept as the looks of shapes are. Where the engine never
makes the text, it goes again after five seconds, and its edit with it. A text left empty goes
again when its edit ends, and the view is back in the selection; the mode does not stay on for
another text.

### Creating a line

Insert, Line - in the notebookbar or the compact toolbar - puts one into the same mode for a line,
with the cross as pointer. Its arrow opens "Lines and Arrows", a grid of the line kinds: the line
with an arrow at one end or both, with a circle or a square, the plain line, the dimension line,
and the line at 45 degrees. Every one of them, chosen there or anywhere else, is drawn from its
start to its end with two clicks:

| What | What happens |
|---|---|
| Before the first click | The lines across the view and the place, as for a shape. |
| First click | Sets the start where the button goes down. From then on the line runs from it to the mouse, plain and half see-through, with its length and its angle beside the mouse; the angle counts upwards from the right. A dimension line shows as one, with its help lines and the box of its text, and the value it will write beside the mouse. A drag draws no line: the start is where the press was. |
| Shift | The line turns to the nearest multiple of 45 degrees and keeps its length. The line at 45 degrees does so by itself, and Shift lets it go free. |
| Alt | The start is the middle of the line. |
| Ctrl | Turns the snap over, as for a shape. |
| Second click | Sets the end where the button comes up. The line is made from the start to the end and selected at once, also before the engine has answered; its arrows show once the engine has. An arrow at the start stays at the start, whichever way the line runs. The mode is over. A second click too near the start sets no end. |
| Escape, any other key, a command, a press elsewhere, another slide | End the mode without a line. |

### Creating a connector

A connector chosen from the Connectors grid - in the Home tab, or in the grid of Lines in the
Insert tab - or anywhere else puts one into the same mode for a connector. It is drawn from its
start to its end with two clicks, as a line is. Shift and Alt change nothing, and Ctrl turns the
snap over only where no place to tie to is within reach:

| What | What happens |
|---|---|
| Before the first click | The object under the mouse shows the places a connector can tie itself to, its own glue points and the middles of its sides. The one within reach is lit, and the click would start there. |
| After the first click | The connector shows the run it will take from its start to the mouse, round the objects it ties as a standard connector goes, with its length. It is drawn half see-through as a connector of its kind draws its line: width, color, dashes, arrows, and shadow; until the look of its kind is known it shows as a line. After the release it stands in that way, at full strength, until the engine reports it. The object under the mouse shows its places, and the end snaps to the one within reach. The start keeps showing the place it is tied to. Another connector lying over an object does not hide the object's places. |
| Second click | The connector is made, tied at each end as shown: to a glue point of its own, to the middle of a side, or to the object as a whole where an end stands on its middle. An end over none of them stays free. It is selected at once, also before the engine has answered. The mode is over. |
| Escape, any other key, a command, a press elsewhere, another slide | End the mode without a connector. |

### Creating a form control

In Impress, the Form tab, which shows only in vector mode, inserts form controls. Draw has no
Form tab. Every control of its Controls and Fields groups puts one into the same mode as for a
shape, so the control is dragged out where it is to go. Out of design mode, while form controls
are live, the tab grays them out.

| What | What happens |
|---|---|
| Before the press | The lines across the view and the place, as for a shape. |
| Press and drag | The control shows in the dragged rectangle, half see-through, as the view draws form controls, with the values a new one of its kind has: a button, a check box, an option button, a label field and a group box show their names as their label. Shift, Alt and Ctrl work as for a shape. |
| Let go | The control is made in the rectangle and selected at once, also before the engine has answered. The mode is over. |
| Escape, any other key, a click without a drag (less than 3 pixels), a command, a press elsewhere, another slide | End the mode without a control. Any other key then does what it does anywhere. |

### Creating a polygon or a curve

The Curves button of the Insert tab, beside Shapes and Lines, opens a grid of the eight kinds of
the office's Curves and Polygons: the curve, the polygon, the polygon at 45 degrees and the
freeform line, and the filled kind of each; the button itself chooses the curve. Every one of
them, chosen there or anywhere else, puts one into a mode where the object is drawn point by
point, with the cross as pointer, or by hand for the freeform line. One object can hold several
parts:

| What | What happens |
|---|---|
| Before the first point of a part | The lines across the view and the place, as for a shape. |
| Click | Sets a point of a polygon where the button comes up. While the button is down the point follows the mouse, snapped, so it can be corrected. The edge from the last point to the mouse is shown. |
| Press and drag, for a curve | The press sets the point, snapped, and the drag pulls out its two weights: the one ahead follows the mouse, the one behind mirrors it, so the curve runs smoothly through the point. A click without a drag, or a drag back to the point, leaves a corner. The point and its weights show as in point editing, also after the button comes up, and the edge to the mouse leaves along the weight ahead. Shift keeps the weights to steps of 45 degrees. |
| Shift | The edge from the last point keeps to steps of 45 degrees. The kinds at 45 degrees do so by themselves, and Shift lets them go free. |
| Ctrl | Turns the snap over, as for a shape. |
| Alt | Holds the start point of the part off: it draws no mouse onto it and shows no circle, so a point can be set right beside it. |
| Shift, Ctrl or Alt pressed or let go | Takes effect at once, also while the mouse stands still. |
| The start point of the part | Pulls the mouse in when it comes near, and a circle as wide as that reach shows around it. A click there ends the part closed and sets no point there. For a curve a drag there pulls the weights of the start point, so the curve comes back into it along the drag. |
| Right click | Sets the last point and ends the part, for a curve with the weights a drag of the right button pulls. Before the first point of a part it makes the object of the parts ended instead, a drag of it included. No menu opens. |
| Closed or open | A filled kind closes every part. For the kinds that are not filled the first part decides: where it was closed on its start point, every later part closes too, also by a right click or Enter, and the object is closed with no fill; where it ended open, every later part stays open, and the start point of a part pulls no mouse in. |
| Fill | A filled kind shows its fill while it is drawn, half see-through in the colour the object will get: the parts drawn so far and the part being drawn, closed back to its start. A part inside another one shows as a hole, as in the object made. Until the engine has answered, the object shows filled as well. |
| After a part ended | The lines across the view follow the mouse again, and the next click begins the next part of the same object. A part with too few points - one, or two straight ones where it closes - is dropped. |
| Double click, Enter | Make the object of the parts drawn, the part being drawn ending as a right click ends it. The second click of a double click sets no point. The object is selected at once, also before the engine has answered. The mode is over. |
| Backspace | Takes back the last point. Where the part being drawn has none, it takes back the last point of the part before, which is then drawn on. With nothing left the mode ends without an object. |
| Delete | Takes away the part being drawn, then the parts before one by one; the last one ends the mode without an object. |
| Escape | Makes the object of the parts ended and leaves out the part being drawn; with no part ended the mode ends without an object. |
| Delete or Escape during a press | While the button holds a point of a curve, they take it away with its part and end the press, so its release does nothing. |
| Any other key | Ends the mode without an object and then does what it does anywhere: Ctrl+Z undoes, an arrow moves the selection. Enter, Backspace and Delete count as other keys when Shift, Ctrl or Alt is held with them. |
| A command, a press elsewhere, another slide | End the mode without an object. |

A freeform line is drawn by hand, a stroke for every part:

| What | What happens |
|---|---|
| Press and drag | Draws a stroke where the mouse goes, fitted with curves that keep within about 3 pixels of it, already while it is drawn; a turn sharper than 60 degrees stays a corner. The next stroke is the next part. |
| Back to the start | A stroke of the filled kind that comes back to where it began ends there, closed, while the button is still down. |
| Fill | The filled kind shows its fill while it is drawn, as a filled polygon does, the stroke being drawn too; a stroke inside another one shows as a hole at once. |
| Shift, Ctrl | Change nothing: a stroke follows the mouse as it is, not snapped and not in steps. |
| Alt | A stroke of the filled kind that comes back to its start does not end there, so it can go on past it. |
| Click without a drag, Enter, right click | Make the object of the strokes drawn. Enter during a stroke ends the stroke first. A click before any stroke ends the mode with nothing made. |
| Backspace, Delete | Take away the last stroke; the last one ends the mode with nothing made. |
| Escape | Makes the object of the strokes ended; with none ended the mode ends with nothing made. |
| During a stroke | Backspace, Delete and Escape take that stroke away and end the press; Escape then makes the object of the strokes before it, where there are any. |
| Any other key, a command, a press elsewhere, another slide | As for the polygons and curves. |


## 2. Changing objects

### The handles

| Handle | Where | What a drag does |
|---|---|---|
| Eight framing handles | Corners and side middles, a little outside the frame | Scale. A side handle dragged past the opposite side mirrors the object. An object without height, as a level curve, shows only the middles of its left and right sides, its two ends, and its turn handle beside its middle; one without width the middles of its upper and lower sides; a point only the upper left handle. A side shorter than a pixel on the screen counts as none. A key that takes a side exactly onto the other one keeps the keyboard on that side's handle, which stays shown while the keyboard is on it, so the next key goes on past the other side. |
| Turn handle | Above the middle of the upper side | Turns the selection about its middle; in its shearing mode it shears it instead, see "Turning and shearing" below. Shown only where the selection can be turned, not for a table, for example. |
| Yellow handles | On custom shapes | Change the shape (an arrow's head, a corner's size); each runs only where the shape lets it. A shape whose size is held fast, as a node of a diagram, has none; a line held so shows its two ends pale, as nothing else marks it. |
| Corner radius | On a rectangle | Rounds the corners. |
| Line ends | At both ends of a straight line | Move that end; see "Lines" below. |
| Path points | On curves and polygons, while Edit Points is on | Move a point or one of its two weights (curve handles); the curve keeps how it runs through the point. A click opens the menu of the point, see "Editing points" below. A drag on the line of the path, off the points, moves that polygon of the path whole, its points and weights together, as one step to undo; a path of one polygon moves as a whole. A path of two polygons or more shows the number of each, from 1, beside the point it starts at, so their order can be seen. |
| Connector ends | At both ends of a connector | Tie the end to the object or glue point it is dropped on, or leave it free. Another connector lying over the object does not hide it. |
| Connector lines | On the lines between the ends | Move that line, across itself only. |
| Glue points | On the object, while Connector Entry Points is on | Move a point someone added. A click opens the menu of the point, see "Editing points" below. The points the shape makes itself and the four at the middles of the sides stay where they are. |

Pale handles cannot be used: the object does not allow that change (it is protected, or it is
a node of a diagram).

### With the mouse

| Action | How | Modifiers |
|---|---|---|
| Move | Drag the object; it stops at the edge of the lawn, and a move back towards the slide is never stopped | Alt turns the snap over: with the grid on it is off while Alt is held, with the grid off Alt snaps to it. Without the grid the drag lines up with the edges and middles of other objects, and where it stands as far from its neighbor as other objects stand from theirs; the equal gaps show as arrows. Ctrl held when you let go: a copy goes to the new place and the object stays. |
| Scale | Drag a framing handle | A shape: Shift keeps the ratio. A picture or media: keeps the ratio, Shift lets it go. A shape turned off the right angles, or a group, a diagram or several objects with one among them: always keeps the ratio, from a side handle too, as the office does. An object that cannot be sheared, turned in a group or among several, always keeps it too. Ctrl held when you let go: a scaled copy, the object stays. |
| Turn | Drag the turn handle | Snaps to angles counted from the page: Ctrl 45 degrees, Shift 15, Alt 5, no modifier free. The "0" mark beyond the handle stands it upright. |
| Shear | Drag the turn handle in its shearing mode | The same snaps, counted from no slant. The "0" mark takes the slant away. |
| Mirror | Drag a side handle past the opposite side | - |
| Call off | Escape while dragging | Puts everything back; the selection stays. |

A modifier pressed or let go while the mouse stands still takes effect at once. The copy with
Ctrl follows the desktop application's option "Copy when moving" (Impress or Draw, General);
with it off, Ctrl does not copy. A turn and a shear keep Ctrl for their snap and do not copy.

### With the keyboard

| Keys | What they do |
|---|---|
| Arrow keys | Move the selection. It stops at the edge of the lawn. |
| Ctrl + Tab or Alt + Tab | Puts the keyboard on the first handle, then goes to the next one; with Shift to the one before. The handle in use blinks. Many systems take Alt + Tab for switching windows; then use Ctrl + Tab. |
| Ctrl + Home / Ctrl + End | With the keyboard on a handle: the first / the last handle. |
| Arrow keys, keyboard on a handle | Move that handle as a drag would: scale, turn, shape. |
| Escape | Takes the keyboard off the handle. |
| Delete, Backspace, keyboard on a point | Take the point away: a point of the path, a glue point, a point of a motion path (where its part keeps two points). On a weight or a crop mark they do nothing. The object stays. |
| Return, Space, keyboard on a point | Open the menu of the point, as a click on it does. On a weight or a crop mark they do nothing, and no text edit begins. |
| (any change of a path) | A change made from the menu of a point or of a path, or by a key, keeps the keyboard where it was: on the handle at that place, also where the change gave it another number, or on the nearest point where the handle went, as a deleted point. Deleting a glue point, or the whole object, takes it off. |
| 0 | Takes every slant away, where some object is slanted; once none is, every turn, so each object stands upright again, where some object is turned or some line is not level; otherwise it is an ordinary key. So a turned and slanted object loses its slant with the first 0 and its turn with the second. A line is laid level the shorter way. |

The 0 key works on each object by its own angle, around its own middle, also on objects
selected together and on the objects inside a selected group, at any depth. All of it is one
undo step. The result shows at once. A connector tied to the objects is laid out anew when the
engine answers.

Steps for moving an object or a handle by key:

| Modifier | Step |
|---|---|
| none | 1 mm |
| Shift | 10 mm |
| Ctrl | 25 mm |
| Alt | one pixel |

On a very large page the millimetre steps grow by ten for each tenfold of an A4 page.

On the turn handle, Left and Up turn against the clock, Right and Down with it: Ctrl to the
next 45 degrees, Shift 15, Alt 5, no modifier 1. In its shearing mode the same keys slant. The
0 key brings the angle of the handle's mode back to nought, the turn in turning mode and the
slant in shearing mode, and once that is nought the other one. Space switches the mode, and
Return brings up the popup to choose it.

A key step goes exactly where it says: no snap, and no kept ratio except where the object always
keeps it. What the keys change is sent
to the engine when you let the keys go, so a run of steps is one undo step. A key held down
goes on step by step on every handle, also on the ones the engine works out (a corner radius,
the angles of a circle piece, a callout's tail, the points of a custom shape, connectors, glue
points): the handle stands where the keys took it until the engine has answered.

A callout keeps the end of its tail where it is when you move or scale it, as the office does:
the box goes along and the tail is laid out anew to the end, in the ghost already. Dragging the
tail end shows the box and the new tail thin. Scaling a callout or a text box past its other
side lays it out upright on the other side, since neither can be mirrored.

The settings of the tail are in Position and Size on a callout, on its Callout tab: the style,
the spacing, the side it leaves the box at and the length. A connector has its own dialog in the
context menu, "Connector...", for its type, the skew of its lines and the spacing at its ends.

### Turning and shearing

The handle above the selection has two modes: turning, shown as a circle, and shearing, shown
as a rectangle slanted by thirty degrees. A new selection starts in the turning mode. Shearing
is offered only where every selected object can be sheared; a picture cannot.

Switching the mode:

| How | What happens |
|---|---|
| Click the handle | Switches to the other mode. |
| Space, keyboard on the handle | Switches to the other mode. |
| Rest the mouse on the handle for two seconds, hold a press on it for half a second, or Return with the keyboard on it | The popup to choose the mode comes up, see below. |

The popup to choose the mode is a pill of round buttons, one for each mode, each with the
handle's symbol in that mode. It lies along the selection's upper side, with the button of the
mode in use under the pointer, or on the handle where Return brought it; that button is marked
as a pressed tool button is. Where it would stick out of the window it moves in.

- Moving the mouse onto a button lights it; resting there half a second shows its name.
- A click on a button chooses that mode and closes the popup. A press held on the handle may
  slide along the pill and let go on a mode to choose it.
- Left and Right go along the buttons, Return chooses the one lit.
- Esc, a press elsewhere, any other key, or the mouse going more than 48 pixels away for a
  moment closes it with the mode as it was.

The handle above the selection offers Turn and Shear; the 3D turn handle offers its three pairs
of axes, see "Turning in 3D". A handle with one mode, a selection that cannot be sheared, has
no popup.

A shear works as the office's slant does, about the middle of the selection: the upper side
keeps its direction and length, and the other axis turns by the angle the mouse goes round the
middle, keeping its length. Past ninety degrees the selection turns over; the shear itself
stays within 89 degrees either way, as an object holds no more.

A 3D scene turns as the office turns it: what it shows turns about the axis towards the
viewer, and its box stays upright and grows or shrinks to hold the turned content. The middle
of the content stays where the turn puts the middle of the box. A scene is not sheared.
The turn of a scene is how its content leans on the page: the turn about the axis towards the
viewer that stands its own upright axis straight up, or lays its own axis across level where the
upright one points at the viewer. In a perspective that is not quite the angle the axis shows at,
so it is searched for as the engine turns and fits the view. The handle above it stands
at that lean, out from the middle beyond the box, the key steps count from it, and 0 on that
handle turns the content back upright on the page, keeping the rest of its turn in 3D.

While turning or shearing:

- A mark labelled "0" (with a degree sign) stands beyond the handle where there is no turn or
  no slant. With the mouse on it the handle snaps there, so one movement stands the selection
  upright or takes the slant away.
- The angle reached is written below and to the right of the mouse.
- With the keyboard on the handle the arrow keys and the 0 key work as in "With the keyboard"
  above. A run of key steps keeps counting its angle until something else changes the objects,
  but no angle is written while the keys turn or shear.

A single object turns and shears from the angle and slant it has, and so do several objects or
a group whose objects all have the same turn and slant. Otherwise several objects or a group
start from nought each time, on their upright frame, and get one change all alike.

The angle beside the mouse shows only while the handle is dragged. It can be switched off in the
client's preferences: vectorAngleAtMouse. How long the mouse rests before the popup comes up is
vectorOtherModeDelay, in milliseconds.

### Other keys

These work as in the office, through the engine:

| Keys | What they do |
|---|---|
| Delete or Backspace | Deletes what is selected, at once, also before the engine has answered on a slow connection; a group whose members all went goes too. The selection goes to what is left: inside a group it stays in the group. Placeholders of the layout, and a slide's footer, date and slide number, are emptied or switched off by the engine instead, after its answer. |
| Ctrl + Z / Ctrl + Y | Undo / redo. |
| Ctrl + C / Ctrl + X / Ctrl + V | Copy / cut / paste. A node of a diagram is copied as a plain shape. |

### Cropping a picture

Select one picture and press Crop in the toolbar. Crop marks appear on the picture's edge.

- Drag a mark to crop. Shift keeps the ratio of the window.
- A mark snaps to the graphic's edge when it comes close; Alt lets it go closer.
- The handle in the middle moves the window over the picture.
- Crop marks also move by key, like other handles.
- The 0 key takes the crop away: the whole graphic shows again in the size it has now, and the
  picture grows round it.
- Press Crop again to end.
- While cropping, the handles of the object itself are hidden - the eight, the turn handle, the
  yellow ones and those of its motion paths - so only the crop marks act.

### Editing points

The Shape tab of the notebookbar has two buttons for the points of one selected object. Only one
kind of points is shown at a time: showing the one hides the other.

A change of the points shows at once, also before the engine has answered on a slow connection:
the points and a thin outline of the whole path stand as the change leaves them, until the
engine's answer takes over. That holds for deleting and adding a point, a curve or a line, a
corner, smooth or symmetric point, closing or opening, splitting and simplifying. A point added on
a curve can move a little when the answer comes.

| Button | What it does |
|---|---|
| Edit Points | Shown in place of Convert to Polygon when one path is selected, a straight line among them, which is a path of two points. Shows the points and weights of the path, and hides them again. Its arrow opens: Add Point, Eliminate Points, Close Path (closes an open path or opens a closed one), Simplify Curves, Simplify All, and the conversions To Only Curves, To Areas and To Only Lines. |
| Convert to Polygon | Shown for a shape that is not a path. Turns it into a path whose points can be edited: curved edges stay curves, straight ones become lines. Its arrow opens To Lines and Curves, as the button does, then To Only Curves, To Areas, and To Only Lines. |
| Connector Entry Points | Shows the glue points of the selected object in place of its own handles - the eight, the turn handle, the yellow ones and those of its motion paths - and hides them again. The four at the middles of the sides show gray: they cannot be moved, and Ctrl+Tab passes them by. |

A click on the selected object, where the click is no drag, switches its one mode on, and off again.
The object itself shows its own handles: the eight, the turn handle, the yellow ones and those of
its motion paths; the mode hides all of them. The glue points are no mode of the click: only the
Connector Entry Points button switches them on, for all objects at once, so every object selected
while they are on shows its glue points; the button or a selection that becomes empty switches them
off. The points of a path or the crop marks take their place while they are shown.

| Object | The mode a click switches | Where the click must land |
|---|---|---|
| Curve, polygon, line | points | On its line; a click in its fill stays a click on the object |
| Picture | crop marks | Anywhere on it |
| Any other object | none | - |

A double click still edits the text. A connector, a table, a group and a selection of more than one
object switch nothing.

With Add Point the pointer turns into a cross over the object, as with Insert Points in the
office. Every press on the object puts a point on the nearest edge and drags it on with the same
press; letting go places it, as one step to undo, and a click without a drag leaves it on the
edge. Adding goes on for the next press until Escape, Add Point again, or the points are hidden.
Escape during the drag takes the new point away again. While the glue points are shown, a right
click on the object opens a menu with Add Point, which adds a glue point where the click landed.
A right click on a glue point opens its menu, as a click does.

Eliminate Points is a switch, as in the office, and it holds for every path until it is switched
off. While it is on, a point dragged to where its two edges turn by no more than 15 degrees stands
on the line between its two neighbours, where it comes nearest to the mouse, drawn hollow and
crossed out, and when the drag lets go there the point is taken away, as one step to undo. That
holds only for a point whose two edges are straight lines and that is no end of an open path, and
only for the paths of objects, not for motion paths.

A click on a point opens its menu:

| Point | Menu |
|---|---|
| Path point | Delete; To Curve or To Line, for the piece after the point; Corner Point, Smooth Transition, Symmetric Transition; Split Path. |
| Glue point | The ways a connector may leave it: Left, Right, Up, Down; Anchor, a submenu with None, where the point keeps its share of the size of the object, and a grid of the nine places on the object's box it can keep its distance from; Delete. The menu stays open while ways and anchors are chosen. A point the shape makes from its own geometry shows only a line that says it cannot be edited. |

Delete with the keyboard on a point deletes that point, and the object stays. Each change is
one undo step.

### Dimension lines

A dimension line (a measurement) has no frame of eight. It is shaped by its own six handles:

- The start and the end handle sit on the two measured points and move freely. Moving one
  changes the length, and the value shown beside the mouse changes with it.
- The bottom handles sit where the help lines begin, behind the start and end handles and a
  little larger, so they can still be taken hold of: a press inside the small handle takes the
  end point, a press on the rim around it the help line. They move across the measured line
  only.
- The top handles sit at the far ends of the help lines and move the dimension line nearer or
  further, across the measured line only. Taken across the measured line, they move it to the
  other side.

With Shift held while dragging, the handles behave as in the office: the start and end handle
keep the direction of the measured line, the two bottom handles move together, and the top
handles stay where they are. With Ctrl held, a handle snaps to whole units of what the dimension
line shows, for example whole centimetres; with Alt, to tenths of that unit where the value is
written with decimals, and to whole units otherwise. The ends snap
the measured length, the other handles the length they change.

While a handle is dragged or moved by keys, the dimension line is drawn thin as it will be: the
dimension line, the help lines and the box of the text, laid out as the drawing does, with the
text moving beside the line where it no longer fits between the help lines. The other handles
follow at once.

The handle above, 45 pixels beyond the middle of the dimension line, turns it about the middle
of the measured line. A dimension line is turned only, not slanted.

Moving, turning and the arrow keys keep the measured line as it is, whichever way it runs.

### Lines

A straight line, one of two points, has no frame of eight either, whichever way it runs. It is
shaped by its two ends, which move freely; while one is dragged or moved by keys the line is
drawn thin from the other end to it.

- With Shift held, the end keeps the direction of the line, as in the office.
- With Ctrl held, the length snaps to whole centimetres, with Alt to millimetres, also together
  with Shift. On a very large page the steps grow by ten for each tenfold of an A4 page. The
  steps can be set in the client's preferences: vectorLengthSnapControl and
  vectorLengthSnapAlt, in millimetres.

The handle that turns a line stands beside its middle, at the usual distance, on the left of
the way from its first point to its second, so it shows which way the line was drawn. The
angle of a line is the one of that way: 0 degrees for a line drawn level from left to right,
180 for one drawn from right to left. The "0" mark of a turn always stands above the middle,
and the snaps count from the level. A line is turned only, not slanted.

A line or a dimension line without a length, both points on one spot, as a file may bring it,
shows its two ends on that spot and no turn handle. A press takes
the end on top; drag it out to give the object a length. On a dimension line without a length
the help line handles are pale as well, so the press reaches an end.

### The toolbar and the menus

Commands such as Group, Align, Distribute, Arrange (To Front, To Back), Position and Size,
Name, Description, Flip, To Curve, Area and Line are enabled from what is selected, in the
client. To Front is off when the selection is in front already, Flip is off for a text frame,
and so on.

The context menu offers what the desktop offers for the selection, enabled in the client from
what each object tells of itself. Close Object, Protect, and Original Size take their state from
the engine:

| Menu | Entries | Offered when |
|---|---|---|
| Shapes | Combine, Merge, Subtract, Intersect, Equalize Width, Equalize Height, Connect | Two or more objects are selected and each can be made a path or a polygon. |
| Shapes | Split | Some selected object is a path of two or more polygons, or a group of such paths. |
| Shapes | Break | See Break below. |
| Flip, or Rotate or Flip for a picture | Vertically, Horizontally | As Flip in the toolbar. |
| Arrange | Bring Forward and Send Backward as well, Reverse for two or more | As To Front and To Back. Reverse is not offered inside a 3D scene. |
| Distribute Selection | | Three or more objects are selected. |
| Convert | To Polygon, To Contour, To 3D, To 3D Rotation Object, To Bitmap, To Metafile | As on the desktop: To Bitmap is off where every object is a bitmap, a table or an embedded object, To Metafile likewise for metafiles, To 3D where something is 3D already. |
| Group | Enter Group | One group is selected. |
| Curve | Close Object | One open curve or polyline is selected. |
| Picture | Protect (Position, Size), Original Size | One picture is selected. |
| Consolidate Text | | Draw only: two or more objects are selected. |

Combine, Merge, Subtract and Intersect work on the outlines of the shapes: the text and the
line stay text and line. The new shape has the fill and the line of the lowest one and the texts
of all of them, one paragraph after the other. To make a line or a text into polygons, use
Convert > To Contour first. (This differs from the desktop before 2026-12-01, which made the
lines into areas, dropped the line and drew the text as polygons.)

The entries that start a mode needing a further click on the page - In Front of Object, Behind
Object, the point and rotation modes, Crook, interactive transparency and gradient - are not
offered; the handles and To Front and To Back do the same.


## 3. Groups and diagrams

### Groups

A group is selected as one object. To work on what it holds you enter it.

| Enter a group | Leave a group |
|---|---|
| Double click an object of it | Escape (selects the group) |
| Enter or F3 with the group selected | Ctrl + F3 |
| Alt + click through the objects under the mouse | Click empty space |
| The Enter button beside its band | The Leave button beside its band |

- A rounded band goes round each group the selection stands in, one per level, and round each
  selected group. It shows how deep you are. The band always stands upright, also round a
  turned or slanted group.
- Several selected objects get a band of their own round all of them, lighter than a group's
  band, as they are not a group. It stands as far off as a group's band, so where a selected
  group lies at the edge the two bands lie on each other. Its eight handles stand off its outer
  edge as an object's own eight stand off the object, and they and the turn handle above them
  are filled in the band's colour (vectorSelectionColor). A drag of one of them still works
  from the objects' own box, so the objects' edges snap, and the band follows the mouse.
- Each of several selected objects also shows its own eight handles and its own turn handle,
  as the office does now, and its own dashed frame, which helps to see how an object that is no
  rectangle stands. The handles of an object in front lie over those of one behind it, so a
  press takes the front one. While one of them is dragged, the band's handles are hidden.
  A drag of one object's handle is done to every object in its own axes, by what it does to
  that object; an object that cannot have it done stays as it is:
  - The turn handle turns every object by the same angle, each about its own middle.
  - One of the eight makes every object larger or smaller by the same length on the same
    sides, each keeping its opposite side where it is. With Shift the width changes by the same
    length for all, or the height where the handle is at the top or the bottom, and each object
    keeps its own ratio. Alt does not scale about the middle,
    as it does not for a single object either.
  - A click on the turn handle of an object switches to shearing, as on the band's, where every
    object may be sheared. A drag then gives every object the same change of slant, each about
    its own middle and along its own upper side.
  - The keys work the same way: Ctrl + Tab reaches the handles of each object after the band's,
    an arrow key on one of them does the step to every object, and Space on an object's
    turn handle switches between turning and shearing, Return brings up the popup.
  - Each selected 3D scene, or each 3D object selected inside an entered scene, has its own
    handle to turn in 3D in its middle, also where vectorMultiSelection shows the frame's
    handles alone; there is no common one in the middle of all. A drag of one scene's handle
    works out the angles from that scene's size and turns every scene by the same angles, each
    about its own middle, about the pair of axes in use, one step to undo. A click, or Space,
    on it switches the pair for all, the popup chooses one for all, an arrow key turns all by
    a step, also held down, and 0 takes the turns in 3D of all of them away.
  The option vectorMultiSelection picks which handles are shown: the frame's, each object's, or
  both (see the options).
- Inside a group, Tab, Ctrl + Home and Ctrl + End travel the objects of that group.
- Moving, scaling and turning a group changes all the objects it holds.
- While you stand in a group, everything else on the slide is drawn pale, mixed half way to the
  background color of the document, as in the desktop application. The same transparency is used
  for an object in front of a chart being edited (see Charts). An object in front of the group that
  covers part of it is also drawn transparent, so what you edit shows through. The color, how pale,
  and how transparent are settings: vectorGhostColor (the background color of the document, white
  in a light theme), vectorGhostAmount (0.5) and vectorGhostTransparency (0.8).

### Charts

A double click or Return on a chart edits it in place, as in the desktop application. A turned
chart is shown upright while edited, and an object in front of it is drawn transparent.

Inside, the parts of the chart are selected as the chart itself selects them: a click takes the part
under it (a series first, a single data point with the next click), Tab and Shift+Tab go through the
parts of one level in the chart's own order, Return or F3 goes a level down - also from data labels
to a single label - and Escape or Ctrl + F3 a level up; Escape at the top leaves the chart and keeps
it selected. Return on a title starts its text edit.

A part the chart lets you move or resize (title, legend, diagram, a data label, a trend line's
equation, a shape added to the chart) has the eight handles: drag them, or move by arrow key
with the same steps as on the slide (Shift and Ctrl larger, Alt one pixel). A part that can be
neither moved nor resized (a series, its data labels, an axis, a grid) shows a dashed frame and
the chart's own marks, small squares on its data points or labels; a click on a mark takes the
point or label under it. A pie or donut segment is dragged out of its pie only along its own way.
Whatever you move stays inside the chart. Each change is one undo step, as in the chart.

While a part of the chart is selected, the status bar names it as the chart does, for example
"Selection: Data Series 'North'" or the data point with its values. Tab and Shift+Tab pass over
parts that draw nothing, as the axes of a chart whose axes show neither a line nor labels.

In a 3D chart a click takes the bar, the wall or the floor under the pointer, the one in front,
and the pointer outlines the series or the point a click would take by the lines of its 3D
shape. A selected part of a 3D chart is shown by the dashed lines of its 3D shape; the wall,
which the chart lets you resize, shows the eight handles as well. The back and the left wall
are one part, as in the chart. The parts of a 3D chart are not turned, moved or scaled in 3D:
the turn symbol does not show on them, they go by the chart's rules as above.

A click outside on another object leaves the chart and selects that object, and can drag it at
once; a click outside on nothing leaves the chart and keeps it selected.

### Formulas

A double click or Return on a formula edits it in place, in the drawn formula itself: click
where the caret is to go, move it with the arrow keys, type and delete, and undo or redo what you
typed with Ctrl+Z and Ctrl+Y. The formula keeps the size it has on the slide while edited. The
sidebar shows the Elements deck to insert from. Escape or a click outside leaves it.

### Ungroup

Ungroup (toolbar, menu or the button) takes apart, each by one level:

- every selected group and diagram, other objects selected or not;
- with none of them selected, the group you stand in;
- on a node of a diagram, the diagram.

### Turning in 3D

A selected 3D scene, or the 3D objects selected inside an entered one,
show a handle in their middle that shows the pair of axes in use: each axis as a short stub with
a ring and an arrow around it, the way a turn about it goes, seen a little from the side and from
above. A turn about the axis across shows as a tall ring, one about the upright axis as a flat
one, one about the axis into the depth as a nearly round one. A drag anywhere else still moves
the scene; a drag of that handle turns in 3D, as on the desktop:

- Across the whole width of what is selected turns by a quarter about the upright axis, down its
  whole height by a quarter about the axis across. They turn about the handle's place, at the
  depth of the middle of the objects, as the camera sees them. As on the desktop each move turns
  on from where the objects stand, so a drag down after one across tilts the turned objects.
- Ctrl, Shift and Alt snap each angle to 45, 15 and 5 degrees (the settings of the 2D turn),
  counted from where the drag began. Space during the drag, a click on the handle, or Space
  on the handle by keyboard, switches the pair of axes: Y and X, Z and X, Y and Z. The popup
  to choose the mode, as for the turn handle, shows all three. The handle shows the pair in use
  by its two rings.
- While turning, the lines of the turned objects are drawn as the scene will look, and the two
  angles are written beside the mouse (vectorAngleAtMouse). Letting go turns them, one step to
  undo, and the scene grows or shrinks on the slide with what it shows. The lines stay until
  the scene's new picture has arrived.
- With the keyboard on the handle, Left and Right turn about the first axis of the pair, Up and
  Down about the second: one degree, or Alt 5, Shift 15, Ctrl 45. As with other keys, a run of
  steps goes to the engine when the keys are let go, one step to undo; the lines show the turn
  meanwhile.
- 0, with the keyboard on the handle or on the selection, takes the turns in 3D away: of the
  scenes where they are selected, of the selected 3D objects inside an entered one. Each keeps
  its size and place. 0 on the 2D turn handle only stands the content upright on the page, see
  "Turning and shearing". Where 2D objects are selected with the scenes, 0 on the selection
  works on all of them as on 2D objects, the lean of a scene counting as its turn.

### Moving and scaling in 3D

Inside an entered 3D scene, as on the desktop:

- A drag on the selected 3D objects moves them in 3D across the screen, as the camera sees
  them; with Alt the way down goes into the depth, away from the camera or towards it.
- The eight handles scale them in 3D, about the handle facing the one dragged; a handle in the
  middle of a side scales along its own axis only. Shift scales both axes alike, Alt about the
  middle. With the keyboard on one of them, the arrow keys scale as a drag of it by the key
  step would; a run of steps goes to the engine when the keys are let go, one step to undo.
- The arrow keys on the selected 3D objects themselves move them in 3D, by the usual key step,
  as a drag by it would.
- While it runs, the lines of the objects are drawn as the scene will look, and they stay until
  the new picture has arrived. Letting go is one step to undo.

### Break

Break in the context menu takes objects apart as on the desktop:

- a line of several segments or a polygon: into one line per segment;
- a 3D scene whose 3D objects are extrusions or bodies of rotation: into one 2D object each,
  drawn as the scene showed it. Inside an entered scene, Break on a selected 3D object puts the
  2D object on the slide; a scene left empty goes, and you stand on the slide again. Cubes and
  spheres cannot be broken, so a scene holding one offers no Break.

Break also takes SVG and metafile pictures apart into drawing objects, as on the desktop. A
bitmap picture offers no Break.

### 3D Effects

3D Effects in the context menu of a 3D scene, a 3D object, or several objects of which one is 3D,
opens the
desktop's 3D effects as a dialog that stays open: geometry, shading, light, textures and
material, with the preview. The fields follow the selection while the update button is
pressed; Assign puts the values on the selected 3D objects. The light is moved by dragging it on
the ball or by the two sliders; dragging the ball elsewhere turns the ball, as on the desktop.
Where the browser has WebGL 2, it draws both previews itself from the scene the engine sends with
them, sharp at the pixels of your screen, whether Client 3D (WebGL) is on or not. Dragging a
selected light or the ball then runs in the browser alone: the preview follows the mouse at once,
the two sliders go along, and the dialog gets the drag when you let go. Dragging a slider works
the same way: the light or the ball follows the thumb, and the dialog gets the value it is let go
at. This holds after switching between ball and cube too. Without WebGL 2 the engine's pictures
show, and each step of a drag or of a slider waits for the engine.

### Diagrams

A diagram is a set of shapes laid out from data. It is never selected on its own, but through
its objects.

- Click a diagram: its first object is selected, the shape that spans the whole diagram. It
  stands for the diagram: moving, scaling or turning it moves, scales or turns the whole
  diagram.
- Click a node: that node is selected. Nodes show pale handles, since the layout places them.
  Their text, name, description, area and line can be changed.
- Double click a node: edits its text.
- Tab / Shift + Tab: the next / previous object of the diagram; past the last you leave it.
- Escape: from a node to the whole diagram, then out of it.
- Shift + click or Ctrl + click on a node does nothing while you stand in the diagram. On an
  object outside it, it selects the whole diagram with that object.
- A frame or a lasso drawn while you stand in a diagram selects as on the level around the
  diagram, the page or the group holding it, since one object of a diagram is selected at a
  time.
- Copy on a node copies that node as a plain shape.
- Deleting a node lays the diagram out again; names and descriptions of the other nodes stay.

### The buttons beside a band

A column of buttons stands beside the band of the outermost group or diagram that holds the
selection, at any depth. Several selected objects on the page get one column beside their own
band, and the groups and diagrams among them get none of their own.

| Button | For | What it does |
|---|---|---|
| Diagram | a diagram; a group holding one | Opens the diagram dialog. |
| Enter | a group; a 3D scene | Enters the group. Inside a 3D scene it stays pale, as no scene can be made inside one. |
| Leave | a group; a 3D scene | Leaves the group you stand in. |
| Ungroup | a group or a diagram | Takes it apart. A 3D scene has no Ungroup button, as it is never taken apart. |
| Group | several selected objects; a group; a 3D scene | Makes one group of them. Beside the band of several objects it is always on. A group and a 3D scene always show it before Ungroup, so their column keeps its shape; it is on only with two objects or more selected inside, and not when they are all the objects of that group, which are a group already. Inside a 3D scene it stays pale, as 3D objects are not grouped. |

- When the group or diagram itself is selected, its buttons act on it alone: it is selected on
  its own and entered, opened or taken apart.
- When the selection is inside it, the buttons do what the menu commands do.
- Beside the band of several objects, Ungroup is there when a group or a diagram is among
  them, and takes all of those apart, as the menu command does.
- A pale button cannot be pressed now. Resting the pointer on a button shows its name.
- An embedded object (a chart, a formula, a spreadsheet, or one made by another program) is
  shown as a group is when it is selected: with a band and the column Enter, Leave, Group and
  Ungroup. Enter activates it in place, as a double click does. Group stays pale, as nothing
  inside it is grouped. Ungroup says Break and breaks it into shapes from the picture that stands
  for it, one step to undo. Enter and Break are pale in a document that may not be edited and
  for an object whose content the office does not hold.
- While an embedded object is active, its band goes round the upright window it is edited in,
  also when something inside it is selected, and its column has Leave and Break on. Leave ends
  the editing and keeps the object selected, as Escape does. Break ends the editing and breaks
  the object with the changes made in it. What lies around it is shown as around an entered
  group, and no more covered in white.
- A chart breaks into the shapes it draws, a 3D chart into one 3D scene holding its 3D objects.
  Its texts grow with the chart where its picture was stretched to its frame. Several shapes
  come in one group, a group holding just one object is left out. An embedded drawing or
  presentation of one page breaks the same way into all the shapes on its page, with their
  names kept, also those its picture cuts off at its visible area. Any other embedded object, and a drawing or presentation
  of several pages, breaks into what its picture holds, several pieces into one group as well.
- On a low band, buttons that do not fit are left out from the bottom up.
- The column hides while you drag, and comes back where the drag ends.

In the desktop application F3 and Ctrl + F3 do not arrive, so the buttons and the double click
are the ways into and out of a group there.


## 4. Connectors

How glue points are shown, as in the office: a glue point is a small circle. Every way a
connector may leave the object there puts a nose on the circle, a quarter of it replaced by two
lines out to a tip; a point with no way named is a plain circle, and a connector may leave it
in any direction. Small marks beside the circle show which side of the object the point's place
is measured from. The four points an object has at the middles of its sides are drawn in a
color of their own, since they are the object's defaults and not points someone added.

- Drag an end onto an object: it ties to the nearest glue point, or to the best side; the run
  is shown while dragging. Dropped elsewhere, the end stays free.
- A connector tied to an object follows it when the object moves.
- The handles on its lines move one line each, across that line only; the run of the drag is
  the run you get.
- While an end is dragged onto an object, every place it could tie to is marked.


## 5. What you see while you work, and why it is quick

### During a drag

- The objects themselves move with the mouse, drawn as they will be, not as an outline; a group
  or a diagram moves with all it holds.
- The band round a group or a diagram and the buttons beside it hide while the drag runs and
  come back where the drag left the group.
- Lines and dots show where the drag lines up with the edges and middles of other objects.
- Connectors tied to what is dragged are laid out anew at every step and follow along.
- While an end of a connector is dragged, the glue points of the object it is aimed at pop up,
  every place the end could tie to, and the one it would take is marked.
- While a line or an end of a connector is dragged, or an object it is tied to is moved, turned
  or scaled, the run it will get is shown half see-through as the connector draws its line:
  its width, colour, dashes, transparency and joins, and its arrows at the ends with the line
  cut back under them, and its shadow, over the connector as it stands. The ghost is see-through
  as a whole, so the line and its arrows do not show through each other. Its text is not shown.
  A connector with no line shows the run as a thin line.
- While a path point or a weight is dragged, the path is shown as it will be, with thin lines
  to the weights.
- While a picture is cropped, the part of the graphic outside the window is shown faded.
- While a yellow handle of a custom shape is dragged, the shape is shown as the handle leaves
  it, with fat lines, fills and text as they will be, and a thin line along its flat outline over
  it. For a shape with 3D on (extrusion) that line is the flat shape the handle acts on, which
  the 3D picture hides. The shape comes from the engine, so it follows the mouse a moment later,
  on a slow connection less often; the handle itself stays under the mouse. Where the engine
  answers later than the setting "Engine copies of a drag" allows (500 milliseconds by
  default), the drag goes on with the handle alone.
- While another handle the object shapes itself is dragged - the corner radius of a rectangle,
  the angles of a circle piece, the handles of a measurement, a bend of a connector - the object
  is shown from the engine in the same way. The ends of a connector are not, yet.
- A shape filled with the slide background shows the background that lies under it on the page,
  also while it is dragged: moved, turned or scaled, it shows the piece of the background at its
  new place. Beyond the edge of the page the background runs on as its own fill allows.
- A scale or a shear of an object with a visible line width, text, a gradient, a picture fill,
  a shadow, 3D or a custom shape, and a turn of one with a shadow or 3D, shows the object as the
  engine makes it: the line keeps its width, the text flows anew in the new size, the 3D
  picture is drawn anew. Rounded corners, hatches, glow, soft edges and dashed lines are drawn
  by the engine in a scale too, and a measurement also in a turn. Until the engine's first
  answer, and for every other object, the object is shown stretched or turned as a picture,
  which is all it needs.
- What the engine draws for a drag takes the place of the object while the drag runs, as on
  the desktop: the object is not shown a second time under it, so a text does not show twice.
- Dragging past the edge of the view scrolls it: the further out the mouse is, the faster,
  starting gently and growing up to a fast scroll. The drag goes on under the mouse while the
  view moves, so you can drag an object to a place that was out of view. A handle dragged past
  the edge scrolls the view only as far as brings the handle back into view, at each move of
  the mouse.
- A side handle dragged past the opposite side mirrors the object, and the handle stays under
  the mouse; an object is never made thinner than a hair, so it does not vanish on the way.

### Other things you see

- The pointer over a handle says what it does: an arrow in the direction a framing handle
  scales, a hand over a handle that is dragged, the pointing finger over the turn handle and
  over one that is only clicked, such as the select squares of a table, a crop pointer over the
  crop marks and the move pointer over the middle of a crop, a turning pointer over the handle
  that turns in 3D, and a "no" sign where the object cannot be resized.
- The handles stand a little outside the frame and face outwards, also on a turned or mirrored
  object, so they do not hide path points or small objects.
- The handle the keyboard is on blinks larger, so you see which one the arrow keys move.
- The view follows what the keyboard does: a selection made by a key, an object moved by key
  and a handle moved by key are kept in view, at every step of a key held down.
- A dashed outline marks the object under the pointer. It follows the object's own shape, a
  circle round, a curve along its course, without the letters of its text.
- When one object is selected, the motion paths it moves along in the slide show are shown
  as dashed, see-through lines over a white line, so they show on any fill. Each path is
  placed from the middle of the object, or of the paragraph when one paragraph moves alone;
  most start there, but a path drawn by hand can start beside the object, where the slide show
  puts the object when the effect begins. A full dot with a white edge marks where it starts. The first path is gray, and each further
  one has a colour of its own, with the dot in the same colour; paths that start at the same
  place show their dots as rings round each other, the first one in the middle. They move
  with the object while it is dragged, and they are not turned or sized with it, as the
  slide show does. With more than one object selected none are shown. An open path ends in an
  arrow of its colour, two thirds of the size the desktop draws it, just beyond the handle of
  its last point, pointing the way the path runs there.
- Every point of those paths, the one it starts at too, and every weight of a curve has a handle
  in the colour of its path, with the dashed lines from the points to their weights as in point
  editing; a press on the start of a path takes that handle, also at the middle of the object,
  and a press anywhere else on the object still moves the object. A drag moves a point with its
  weights, or a weight, which at a smooth or symmetric point swings the other weight with it,
  and the path follows while it is dragged; when it is let go the path is set, as one step to
  undo. A drag on the line of a path, off its handles, moves that polygon of the path whole, and
  the object stays where it is. A click on a point of a path opens the menu of the point, as in
  point editing; Delete is offered where the part keeps two points at least. Where a path runs
  over the text of its object, the line leaves a press there to the text, so a click on the text
  edits it. A click on the line opens the menu of the path: Add Point (where it was clicked),
  Close Path or Open Path, Simplify Curves and Simplify All. Each change sets the path, as one
  step to undo. A path of two parts or more shows the number of each part, from 1, beside the
  point it starts at. Ctrl+Tab reaches these handles after the object's own, and the arrow keys
  move them as a drag does. Where the effects changed meanwhile, in another view for one, the
  change sets nothing and the paths show as they are now.
- A motion path is drawn from the Animation sidebar as on the desktop: with the object selected,
  Add, then Motion Paths and one of the user paths Curve, Polygon or Freeform Line. The object
  is let go and the path is drawn on the slide as that kind of line is drawn, but of one part:
  a curve or a polygon ends with a double click, a right click or Return, a line drawn by hand
  when the button comes up. A click without a drag on a line drawn by hand, or Escape, makes
  nothing. A choice of a user path replaces the effects selected in the sidebar, as on the
  desktop. The path makes one effect for every object the sidebar named, as one step to undo,
  and the object is selected again once its new path shows; while the effects of the object
  are all of that kind, Add then draws another path of it at once. Where they are mixed, Add
  puts in the first effect of the category, as on the desktop.
- The toolbar and the menus change their states at once with the selection, since the client
  works them out itself.
- The status bar of a presentation or a drawing has the fields of the desktop's: after the
  language the text of the selection, taking the room that is left, then the master slide, and
  the position and the size, each after its symbol, in the unit of the ruler. Position and size
  are always shown: for a selection the upright box round the frames of its objects, which
  follows a drag at every step, and with nothing selected the place of the mouse and a size of 0.
  The client works the two out itself. The text of the selection and the master slide come from
  the engine.
- Changes made by other people editing the same document arrive as they happen. When they
  delete an object you have selected, your selection goes to what is left, staying in the
  group you stood in.
- A 3D scene the client does not draw itself (without WebGL, or with Client 3D off) comes
  first as a small picture, 256 pixels on its longer side by default, which also serves the
  slide previews. It gets sharper as you zoom in, and finer as you zoom far out, so thin lines
  stay visible: the client asks the engine for a picture at the size the zoom needs, in steps,
  so a small zoom step asks for nothing new. The engine keeps the pictures it drew for a while,
  and another person asking for the same one gets it without drawing it again. Deep in, a scene comes in tiles, and
  only the tiles you see are asked for, then a ring round them, so a small move finds its tiles
  there; until they come, the sharpest picture there is lies under them. Beyond a zoom limit,
  400% by default, the pictures of that zoom are shown enlarged. These pictures are kept apart
  from the images of the document, with a room of their own of 64 MB. When a new picture does
  not fit, the one not drawn for longest goes. Pictures asked for ahead take at most half of
  that room. See "Pictures of 3D scenes" under Settings for the limits.
- What a drag of a 3D scene, or of a 3D object in one, shows depends on what the client can draw.
  With Client 3D (WebGL) on, it draws the ghost itself from the 3D objects it holds, so the ghost
  does not wait for the connection, and no pictures of 3D scenes are asked from the engine at all.
  As for a change on the page, the scene a change in 3D draws is left out of the page meanwhile; the
  change draws the whole scene, also where it moves only some 3D objects of an entered scene, so
  they lie in front of or behind the others as they will. It is drawn as it will stand, not
  see-through, as the engine's copies show it, until the engine's answer is drawn. A turn in 3D
  shows the shadows of the objects as they fall with each step, also a 3D shadow thrown along the
  light onto the slanted plane, with their offset, color, blur, and transparence. The tube of a fat
  line throws a shadow close to the engine's, with round ends at the joins. Without WebGL on a fast
  connection a move shows the scene's picture carried along, and a turn or scale, on the page or in
  3D, shows the scene's picture until the engine's copies of the drag, drawn at your zoom, take its
  place. The slower the connection, the less time the engine takes for the scene in each copy: it
  learns how fast it draws scenes now, and where needed draws them without smoothed edges, or
  smaller and shown enlarged, so the copies keep up with the drag. Without WebGL every drag starts
  on the engine's copies; where a copy comes later than the setting "Engine copies of a drag" allows
  (500 milliseconds by default), that drag goes on with thin blue lines of the 3D objects, and where
  the setting is 0 every drag shows them. While a drag or its ghost shows, the pointer outlines no
  object. After a drag that went on with the thin lines, they stay after you let go, in place of the
  scene, until its new picture is there. A key that turns, moves, or scales 3D objects makes one
  step per press or repeat, with the step the modifier keys name: with WebGL the step shows at once.
  Without WebGL a held key works on the engine's copy of the scene, as a drag does, and the objects
  get the change once the key is let go, as one step to undo; where a copy comes later than the same
  setting allows, the thin blue lines show where the keys took the objects for the rest of the hold.

### No waiting for the engine

The drag itself never waits for the engine. The objects, the handles, the snap lines and the
connectors are worked out in the client, from the objects it already holds, so the drag follows
the mouse without delay however far away the engine is. Where the engine draws a copy of the
objects as the drag leaves them (see "During a drag"), one change at a time goes to it, and its
copy shows when it comes. A copy that comes too late is dropped, and the drag goes on as the
client draws it.

When the drag ends, the engine is told the result in one message: the new mapping of each
object, the points that moved, or the new crop window. The client does not wait for the answer.
It lays the change onto its own copy of the objects at once, so nothing jumps back. When the
engine answers, its version takes the place of the client's. Where the two agree, which is the
normal case, nothing visible happens. Where they do not, the engine's version is taken, since
the engine says what the document is.

The engine answers for the objects a change names also where it leaves them as they were, as for
a move of an object whose position is protected, or a turn the object does not allow. The change
laid on then goes, and the objects show as they stand again, handles and all.

Text you type is laid out by the client as well, so it shows at once. Letters go in at the
caret, and the line keeps its alignment. A line that grows past its width wraps the paragraph
again, and the text below moves. Enter breaks the paragraph in two. Backspace at the start of a
paragraph, or Delete at its end, joins two paragraphs. The arrow keys, Home, End, Ctrl + Home and
Ctrl + End move the caret at once.

Some typing still waits for the engine and shows when it answers: Shift + Enter, a tab, pasted
text, text written right to left, turned text, a paragraph with raised or lowered text that has
to wrap again, a field, a character with no width, the bullet or number of a new paragraph, and
a selection over more than one paragraph. Typed letters are measured without kerning, so they
can shift a little when the engine's layout comes. After a key the client does not show itself,
such as Ctrl + A, typing waits for the engine's answer.

A drag is different. When text is scaled or turned with its object, a run of text keeps its
glyphs and only moves and turns with the object until the engine answers. Then the engine's new
layout replaces it.

### Holding a key down

Holding an arrow key repeats the step quickly, and every step is shown at once. What the keys
change is collected and sent to the engine only when the keys are let go, as the last state of
each object. So a long run of steps is one message and one undo step, and the engine is never
flooded with steps it would have to work through one by one. Separate presses stay separate
undo steps. Only a few changes are on their way to the engine at a time, so a slow engine is not
given a queue to catch up on.

This holds for every handle: the frame, the turn handle, the crop, and also the handles the
engine shapes itself - a corner radius, a circle angle, a custom shape point, a callout tail, a
connector end or middle, a glue point, a point or a weight of a path. Those stay where the keys
took them until the engine answers, with the object shown thin as it will be.

Holding Ctrl + Z or Ctrl + Y works the same way: the first undo goes out at once, and the
repeats go out as one undo of that many steps when you let the key go.

### On a slow connection

Selecting does not wait for the engine either. A click, a key like Tab, or a click on another
object inside the frame of the selected one shows the new selection with its handles at once,
and the engine's late reports of earlier selections do not take it back. Clicks on different
objects in quick succession are single clicks, not a double click.

An undo or a redo is the one change the client cannot predict, since only the engine knows its
undo history. While one is on its way, the arrow keys and the 0 key wait, and a drag does not
start. The keys pressed meanwhile are carried out, in order, once the engine has answered, from
where the undo left the objects. If a key or a drag is held back after the undo has been on its
way for more than a second, a short notice below the selection says so ("Waiting for undo..."
or "Waiting for redo..."), and fades away. A change to the points of a path made from its menu
meanwhile is not made at all. Make it again once the undo has come. On a connection of usual speed
the answer comes long before that, and the notice is never seen. The second and how long the
notice is seen can be set (chapter 7).

To try this out, the debug panel has "Delay messages", which holds back every message in both
directions by the round trip you give it, 2000 milliseconds by default. The URL parameter
messagedelay, a round trip in milliseconds, switches it on as the document opens. Next to it,
"Changes in flight" sets how many changes may be on their way at once, 4 by default, and
"Combine typed text" holds typed text back for that many milliseconds, so more of it goes in one
message.

### Like predictive text

This works like predictive text, or like a remote terminal that echoes your typing before the
far end answers: the client predicts what the engine will make of a change, shows the
prediction at once, and checks it against the answer when that arrives. The prediction is
almost always right, because the client does the same geometry the engine does; where it is
not, the answer simply replaces it.


## 6. Object kinds

What each kind of object looks like in vector mode and what you can do with it. The details are
in the sections above.

| Kind | Shown as | What you can do | Different from the office |
|------|----------|-----------------|---------------------------|
| Rectangle, ellipse | As in the office | Eight handles, turn, shear, text; a rectangle's corner radius handle | - |
| Circle section, arc, segment | As in the office | As a rectangle, plus the start and end angle handles | - |
| Line | As in the office | Its two ends, the turn handle beside its middle; 0 lays it level (see Lines). Its two points with Edit Points, where a point added makes it a polyline, and a polyline left with two points becomes a line again | - |
| Polyline, polygon, curve | As in the office | Points and weights with Edit Points, moved by drag and key, and edited by their menu (see Editing points) | - |
| Freehand line | Drawn by hand and fitted with curves (see Creating a polygon or a curve) | As a curve | - |
| Text box, title, outline | As in the office | As a rectangle; double click, typing, F2 or Return edits the text | - |
| Callout | As in the office | As a rectangle, plus the tail end; the tail is laid out live | - |
| Custom shape, Fontwork | As in the office | As a rectangle, plus the yellow handles on their rails; the shape and its flat outline follow a yellow handle while it is dragged | - |
| Dimension line | As in the office | Its ends, help lines and the line itself (see Dimension lines) | - |
| Connector | As in the office | Ends and middle handles, tied to glue points (see section 4) | - |
| Group, diagram | As in the office, with a band | Enter, leave, the band's buttons (see section 3) | - |
| Picture | As in the office | As a rectangle, plus the crop window | Shear by key past 90 degrees mirrors once more |
| Chart | As in the office | Edit in place, its parts (see Charts) | - |
| Formula | As in the office | Edit in place in the drawn formula (see Formulas) | - |
| Table | As in the office | Eight handles; the table markers (see Tables below) | Light lines between cells come and go with the zoom, in the office too |
| Form control | Drawn in Online's look (see below) | In design mode select, move, scale, undo, as any object; out of it they work | Not every kind works yet out of design mode |
| 3D scene | As one picture | Select, move, scale, turn | Hit and hovered where its 3D objects are, as on the desktop: a press beside them goes to what lies behind. The hover draws the 3D object under the mouse by lines that read for its kind: a cube, an extrusion or a 3D polygon by its outline and the edges where its faces meet at an angle, a sphere by eight meridians and five rings, a body of rotation by a profile for each eighth of a turn and the rings of its open ends. A double click enters the scene at the 3D object under the mouse, as do Enter and F3 on a selected scene at its first one; inside, a click selects a 3D object, Alt and a click goes through the ones under the mouse from the front to the back, Shift with it the other way, Tab and Shift+Tab go through them and round, as in a group, Escape and Ctrl+F3 leave it. Deleting all 3D objects of a scene deletes the scene too; undo brings it back at the size it had. Inside an entered scene the selected 3D objects move and scale in 3D, see "Moving and scaling in 3D"; a selected scene, or the 3D objects selected inside one, turn in 3D by the handle in their middle, see "Turning in 3D" |
| Video, audio | As in the office: a video by its preview picture or a dark box with a play sign, a sound by a light bar | Select, move, scale; a selected one shows a player over it | The desktop application on Qt 6.10 may crash when a video is selected |

### Tables

A selected table shows, besides its eight handles, the markers of the table, outside the eight so
that nothing lies on top of another. They are handles like the others: they light up under the
mouse, Ctrl + Tab or Alt + Tab walks over them, and the one the keyboard is on blinks. A table has
no turn handle, as it cannot be turned.

| Marker | Where | What it does |
|---|---|---|
| Anchor | At the upper left corner | Drag it to move the table; the arrow keys on it move the table too. |
| Select square | Above each column, beside each row | A click selects the cells of that column or row; a click on the one selected alone takes the selection away again. With Shift a column or row next to the selection joins it, one at its edge leaves it. Delete deletes that column or row, or all the selected ones it is part of; deleting the last one deletes the table, as elsewhere in Online. The table stays selected after it, with no cell in text edit, so Ctrl+Z takes the delete back at once. |
| Border marker | Above each border between columns and at the right end, beside each border between rows and at the bottom | Drag it to move that border: a line across the table shows where it goes, and it stays a little away from the borders beside it. The arrow keys on it move the border a step. The upper and the left border move with the table and have no marker. |
| Insert bar | At the right and below the table | A click adds a column or a row after the one the text cursor stands in. |

The arrow keys on a select square or an insert bar move the table, as on the anchor. Return or
Space on a marker does what a click does. A click on a marker counts only where the mouse is let
go on the same marker, as with a button.

The edge of the table, a narrow band just inside its outline, takes hold of the table to move it;
the markers go along with it at once. Inside the cells:

| What | What happens |
|---|---|
| Click into a cell | Starts its text edit. Tab goes to the next cell, Shift + Tab to the one before; Tab in the last cell adds a new row, as in the office. |
| Drag from one cell into others | Selects the cells from the cell it started in to the one under the mouse. A drag within one cell selects its text. |
| Shift + click on another cell | Selects the cells from the edited cell, or from where the last selection of cells started, to the clicked one. In the edited cell itself Shift + click selects text. |
| Shift + arrow keys in a cell | Selects cells, as in the office. |
| Escape | Leaves the text edit; a second Escape leaves the table. |

### Form controls

Buttons, check boxes, option buttons, labels, group boxes, text, number, currency, date, time and
pattern fields, file selection, combo and list boxes, image controls, scroll bars, spin buttons,
table controls and navigation bars are drawn in Online's own look, sharp at any zoom, showing
their text, their value and their state as the document holds them. A document opens them in
the mode its file asks for, a new one in design mode. In design mode a click selects a control
like any object, and it is moved, scaled and undone as one. They cannot be turned or sheared, as
in the office.

The properties of a control are set in the office's own dialog, in Online's look:

| How | What happens |
|---|---|
| Double-click a control | Opens its Control Properties. |
| Right-click a control | The menu offers Control Properties and Form Properties, the second for the form the control belongs to. |

Control Properties has two tabs. General holds the label, the font, the colours, the alignment,
whether the control is enabled, the entries of a list and the rest; Events binds macros to what
happens with the control. A change is taken when Return is pressed or the field is left, and the
control on the slide shows it at once; it can be undone like any other change. A label or list
of several lines is edited in the small editor behind the arrow beside it. The dialog stays open
while another control is selected, and then shows that one. A URL is typed; there is no button
to pick a file.

Design mode can be switched on and off. In Draw and in the compact menu the switch shows only in a
document that holds form controls and can be edited, with tiles as well as in vector mode (the
place and the icon of Draw's button are not final). In Impress the Form tab is there in vector
mode in every presentation. Besides the switch it holds Open in Design Mode, Automatic Control
Focus, Control Properties, Form Properties and Activation Order.

| How | What happens |
|---|---|
| Form tab, Design Mode (Impress, notebookbar) | Switches design mode; the button shows whether it is on. The tab is there in vector mode only. |
| Insert tab, Design Mode (Draw, notebookbar) | The same. |
| Tools, Design Mode (compact menu) | The same, with a check mark. |
| Console: app.map.isFormControlDesignMode() | Says whether design mode is on. |
| Console: app.map.setFormControlDesignMode(true or false) | Switches it on or off. |

With design mode off, the controls cannot be selected, as in the office, and a click on one does
not reach what lies behind it. In the vector view the edited slide then shows them as working
controls in Online's look, over the page; they follow scrolling and zoom. What is done with one
goes to the office, which operates its own control, so the form's events and macros run as there.
Working so far: push buttons and image buttons (pressed), check boxes and option buttons, and the
text, formatted, numeric, currency, date, time and pattern fields: click into one and type; Return
or leaving the field sends the text, which the field reads in its own format, and Escape takes
back what was typed. A list box selects the entry clicked; where it takes several, Ctrl+click
adds an entry or takes it away. A list that drops down opens the browser's own list on a click.
A combo box is typed into like a field, and its arrow opens its entries to choose from. A scroll
bar goes a step with its arrows, a page with a click on its track, and follows its thumb when it
is dragged. A spin button adds or takes a step with its arrows; a macro on its adjusting event
does not run yet. A file selection takes a typed path. It shows no Browse button, as there is no
file picker for it. A field with spin buttons steps its value with them, or with the up and down
arrow keys while the cursor is in it; what was typed counts first. The arrow of a date field opens
a calendar of the month of its date, with arrows to the month before and after; a click on a day
sets it. The table control and the navigation bar work on the records of a database and are shown
only. An image control takes a new picture by a double click, and its right-click menu offers to
insert a picture or to delete the one it shows. Tab and Shift + Tab go from control to control in
their order and round. A view that cannot edit shows the controls, but they take no change. The
slide previews, the presentation, and the other users in design mode show the controls drawn.

## 7. Settings

Some values of what you see and of how the mouse and the keys work can be set. They are
client preferences, kept as the other settings of Online are: in the browser's local storage,
with the user's settings on the server, and in the desktop application's own settings.

### Setting a value

There is no dialog for them yet. Open the browser's developer console and write:

    window.prefs.set('vectorKeyStep', 2)

The value counts at once, without a reload, and is kept for the next time. To go back to the
default, set it to nothing:

    window.prefs.set('vectorKeyStep', '')

window.prefs.remove('vectorKeyStep') goes back to the default only in this browser. A value kept
with the user's settings on the server, or in the desktop application, comes back at the next
start.

The desktop application has no console of its own. Start it with
QTWEBENGINE_REMOTE_DEBUGGING=9222 in front, as CODA_VECTOR above, and open
http://localhost:9222 in a Chromium-based browser; its console runs in the page.

A number that is not valid for a setting (nought or below where it must be above nought, a
share outside 0 to 1, a colour that is not #rrggbb) is ignored, and the default counts.
The settings count only in vector mode; with tiles everything stays as it was.

### Moving, scrolling and snapping

A distance in millimetres grows with the page: up to ten times the size of an A4 page it is
as given, from ten times on it is ten times that, from a hundred times on a hundred times
that, and so on. Alt with an arrow key always moves or scrolls by one pixel, and is not a
setting.

| Name | Default | What it is |
|---|---|---|
| vectorKeyStep | 1 | How far an arrow key moves the selection or a handle, in millimetres. |
| vectorKeyStepShift | 10 | The same with Shift, in millimetres. |
| vectorKeyStepControl | 25 | The same with Ctrl, in millimetres. |
| vectorScrollStep | 0.05 | How far an arrow key scrolls the view when nothing is selected, as a share of what is in view. |
| vectorScrollStepShift | 0.25 | The same with Shift. |
| vectorScrollStepControl | 0.5 | The same with Ctrl. |
| vectorLengthSnapControl | 10 | The step the length of a line snaps to while Ctrl is held and one of its ends is dragged, in millimetres. |
| vectorLengthSnapAlt | 1 | The same with Alt, in millimetres. |
| vectorSnapDistance | 10 | How near an edge or the middle of a dragged object comes to one of another object before the drag lines up with it, in screen pixels. 0 never lines up. |

### Turning and shearing

The angles are counted from the page, so a turn snaps to 0, 45, 90 degrees and so on, not to
steps from where the object stood.

| Name | Default | What it is |
|---|---|---|
| vectorTurnSnapControl | 45 | The step a turn or a shear snaps to with Ctrl, in degrees. |
| vectorTurnSnapShift | 15 | The same with Shift, in degrees. |
| vectorTurnSnapAlt | 5 | The same with Alt, in degrees. With no key held the mouse turns freely. |
| vectorKeyTurnStep | 1 | The step an arrow key turns or shears by on the handle above the selection, with no key held, in degrees. With Ctrl, Shift or Alt the key goes to the next step of the three above. |
| vectorOtherModeDelay | 2000 | How long the mouse rests on a handle with modes before the popup to choose one comes up, in milliseconds. 0 shows it at once. |
| vectorAngleAtMouse | true | Shows the angle beside the mouse while turning or shearing. |

### Selecting

| Name | Default | What it is |
|---|---|---|
| vectorHitTolerance | 8 | How far beside a line or an edge a click still hits it, in screen pixels. It is the same at every zoom. |
| vectorHandleSize | 12 | How wide a handle is, in screen pixels, 4 or more. The other kinds of handle (the points of a path, the tie points) and the band round a group keep their size in relation to it. |
| vectorSelectionColor | #E6EFF9 | The color of the band round several selected objects and of its handles, as #rrggbb. |
| vectorMultiSelection | both | Which handles several selected objects show: frame, the common handles (the eight and the turn handle on the band round all of them), each, the own handles (each object's own eight and turn handle), or both. The band and its buttons are there in every case. Takes effect at the next selection; the Multiselection list in the debug panel changes it at once. |

### Waiting for the engine

| Name | Default | What it is |
|---|---|---|
| vectorHoldBackToldAfter | 1000 | How long an undo or a redo has been on its way before a key or a drag held back for it is told by a notice below the selection, in milliseconds. A key held back for less time is held back without a word. |
| vectorHoldBackSeen | 700 | How long that notice is fully seen, in milliseconds. |
| vectorHoldBackFading | 400 | How long it then takes to fade away, in milliseconds, 1 or more. |
| vectorCaretRestDelay | 300 | How long the caret moved in a text rests before the engine is told where it is, in milliseconds. The engine then shows it to the toolbar and the other views. |
| vectorEngineGhosts | 500 | While a handle the object shapes itself is dragged (a yellow handle, a corner radius, a circle angle, ...), or an object that does not just stretch is scaled, sheared or turned, the engine draws the object as the drag leaves it, as long as it answers within this many milliseconds; a drag whose answer takes longer goes on as the client draws it. 0 switches it off. |

### Editing inside a group

While a group or a diagram is entered, the objects outside it are drawn pale, as the office
draws them.

| Name | Default | What it is |
|---|---|---|
| vectorGhostColor | the background of the document | The color the objects outside are mixed towards, as #rrggbb. White in a light theme. |
| vectorGhostAmount | 0.5 | How far they are mixed towards that colour, from 0 (not at all) to 1 (all of it). |
| vectorGhostTransparency | 0.8 | How transparent the objects outside are where they lie in front of the group, from 0 (not at all) to 1 (not seen). |


### Pictures of 3D scenes

These three are settings of the engine, not of the client: they are in the Drawinglayer group of
org.openoffice.Office.Common in the engine's configuration (the expert configuration of the
desktop application, or a registry modification on the server), and the client takes them from
the engine with each slide it loads.

| Name | Default | What it is |
|---|---|---|
| ScenePicturePixelLimit | 562500 | The most pixels of one picture of a 3D scene, 750 by 750. A scene drawn bigger than that comes in tiles. It stays below Quadratic3DRenderLimit, the engine's own limit for pictures of 3D scenes. |
| ScenePictureFirstSize | 256 | The pixels on the longer side of the first picture of a 3D scene, the one that comes with the slide and serves the slide previews. |
| ScenePictureZoomLimit | 400 | The zoom in percent up to which the pictures of a 3D scene get sharper. Deeper in, they are shown enlarged. |

## 8. Not there yet

What is still missing, or only partly there:

- Creating by a drag or by clicks works for the shapes grid, text boxes, lines, connectors,
  polygons, curves, freeform lines and, in design mode, form controls. Our own callouts and vertical
  text are still added in the middle of the slide by default; they are to be created by drags of
  their own. Tables keep their own insert dialog.

- 3D objects and 3D charts: a scene is shown as a picture the engine draws. Drawing it in the
  client with WebGL is the switch Client 3D in the debug panel, and it is off by default. The 3D
  parts of a chart are planned.
- Thin lines: a hairline running across or down can land between two pixels and look pale or
  vanish at some zooms. Placing such lines on whole pixels, as the office does, is planned, and
  drawing the cells of a table without the light seams between them.
- Form controls: a simple look as a setting is planned.
