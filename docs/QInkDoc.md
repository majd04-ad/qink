# QInk

QInk is a program aimed at replacing pen and paper for note taking as well as blackboards in schools and universities.
You can find the newest version at [QInk](https://github.com/majd04-ad/qink)

* [User's Guide](#users-guide)
  * [Tools](#tools)
* [Keyboard shortcuts](#keyboard-shortcuts)

## User's Guide

### Tools

**Tools**

QInk shows your desktop's icons where its icon theme has them, and its own where it has none. In QInk's Help, the icons below are the ones QInk shows you; elsewhere they are QInk's own, and yours may look different.

| Icon | Name | Function |
|:----:|:-----|:---------|
| <img src="../artwork/toolbar/draw-freehand.svg" width="32" alt="Pen"> | Pen | Draw freehand lines. If you use a Wacom-style pen, lines change their width with respect to pressure, unless Pressure is off (below). |
| <img src="../artwork/toolbar/draw-highlight.svg" width="32" alt="Highlighter"> | Highlighter | Mark text and drawings with wide, see-through lines in the pen's color, six times as wide as the pen. A line stays even where it crosses itself, and what lies under it stays visible. Pressure does not change its width. Exported to Xournal++, highlights stay highlighter strokes. |
| <img src="../artwork/toolbar/draw-line.svg" width="32" alt="Shapes"> | Shapes | Draw lines, arrows and shapes (below). Choose a shape with the arrow beside the button (below it in a vertical toolbar), or from <b>Tools › Shapes</b>. The button shows the shape chosen last, and a click on it chooses that shape again. |
| <img src="../artwork/toolbar/draw-text.svg" width="32" alt="Text"> | Text | Write text: click or tap on the page to start, with the pen, the mouse or a finger, and click or tap outside the text to finish. Click or tap on existing text to change it. On a touch screen the on-screen keyboard comes up while you write, where your system has one, such as Plasma's, and goes away when you finish. Choose the font with <b>Tools › Select Font…</b>. |
| <img src="../artwork/toolbar/draw-eraser.svg" width="32" alt="Eraser"> | Eraser | Erase the parts of strokes it touches. The square under the pen shows how large it is; zoom in to erase something small. Hold the <kbd>Shift</kbd> key to erase whole strokes. |
| <img src="../artwork/toolbar/draw-eraser-delete-objects.svg" width="32" alt="Stroke Eraser"> | Stroke Eraser | Erase every stroke it touches as a whole. Hold the <kbd>Shift</kbd> key to erase only the parts it touches. |
| <img src="../artwork/toolbar/edit-select-lasso.svg" width="32" alt="Select"> | Select | Draw a loop around what you want to select. Drawn clockwise, it selects everything it touches; drawn counterclockwise, only what lies wholly inside it. A tap selects what is under the pen, and <b>Edit › Select All</b> everything on the page. Selected strokes, text and images can be moved, resized, rotated, copied, cut, and deleted. Let go outside its page, a selection comes back far enough to be seen. |
| <img src="../artwork/toolbar/select-rectangular.svg" width="32" alt="Rectangular Select"> | Rectangular Select | Select with a rectangle. Drag to the right to select only what lies wholly inside it, or to the left to also select what it touches. A tap selects what is under the pen. |
| <img src="../artwork/toolbar/transform-browse.svg" width="32" alt="Hand"> | Hand | Move the document around. |

**Shapes**

Drag a shape from where you put the pen down to where you lift it; the polygon is tapped corner by corner instead. Each shape is drawn in the pen's color, width and line pattern, and stays whole on the page you start it on. A tap adds no shape, nor does dragging back to where you started. Hold <kbd>Shift</kbd> while dragging to keep proportions: lines and arrows turn in steps of 15°, a rectangle becomes a square and an ellipse a circle. The Line was called the Ruler in earlier versions.

| Icon | Shape | How it is drawn |
|:----:|:-----|:---------|
| <img src="../artwork/toolbar/draw-line.svg" width="32" alt="Line"> | Line | A straight line. |
| <img src="../artwork/toolbar/draw-arrow.svg" width="32" alt="Arrow"> | Arrow | A line with an arrowhead where you lift the pen. |
| <img src="../artwork/toolbar/draw-arrow-double.svg" width="32" alt="Double Arrow"> | Double Arrow | A line with an arrowhead at each end. |
| <img src="../artwork/toolbar/draw-rectangle.svg" width="32" alt="Rectangle"> | Rectangle | From one corner to the opposite corner. |
| <img src="../artwork/toolbar/draw-square.svg" width="32" alt="Square"> | Square | From one corner, as wide and as high as your drag is wide or high, whichever is more. |
| <img src="../artwork/toolbar/draw-ellipse.svg" width="32" alt="Ellipse"> | Ellipse | Inside the box from one corner to the opposite corner. |
| <img src="../artwork/toolbar/draw-circle.svg" width="32" alt="Circle"> | Circle | Around where you start, through where you lift the pen. |
| <img src="../artwork/toolbar/draw-triangle3.svg" width="32" alt="Triangle"> | Triangle | Inside the box of your drag, its tip in the middle of the side where you start. |
| <img src="../artwork/toolbar/draw-triangle.svg" width="32" alt="Right Triangle"> | Right Triangle | Inside the box of your drag, its right angle in the corner straight above or below where you start. |
| <img src="../artwork/toolbar/draw-polygon.svg" width="32" alt="Polygon"> | Polygon | Tap each corner in turn, and tap the first corner again to close it. Choosing another tool, or saving, keeps it open as it is. A polygon stays on its page: a tap on another page starts a new one there. |
| <img src="../artwork/toolbar/labplot-xy-plot-two-axes.svg" width="32" alt="Axes"> | Axes | Two axes from where you start, each with an arrowhead: one across to where you lift the pen, one up or down to it. |

**Fill** is chosen at the end of the Shapes list and of <b>Tools › Shapes</b>: <b>No Fill</b>, <b>Light Fill</b> (the pen's color, half see-through) or <b>Solid Fill</b> (the pen's color). It fills the shapes you draw next that have an inside: the rectangle, square, ellipse, circle, both triangles and a polygon you close. Lines, arrows, axes and a polygon left open are not filled. QInk remembers your choice. Filled shapes and flat or square line ends from Xournal++ documents keep their look in QInk and when exported again.

**Color, width, pattern and cursor**

The toolbar has eleven colors: black, red, green, blue, gray, light blue, light green, magenta, orange, yellow and white. <b>Tools › Pen Width</b> has the widths, from Very Fine to Very Thick, and <b>Tools › Line Pattern</b> the lines: solid, dashed, dash and dot, or dotted. They count for what you draw next with the Pen, the Highlighter and the Shapes. While something is selected, choosing a color, a width, a pattern or a font changes the selection too; one undo takes that back.

<b>Tools › Pen Cursor</b> chooses what the pointer looks like with the Pen: a pencil or a dot.

**Working with a selection**

- Drag it to move it. Drag an edge or a corner of the box around it to make it larger or smaller, and the circle above the box to turn it. <b>Edit › Rotate…</b> turns it by the degrees you type. What you wrote and turned together keeps its turned box: select it again, also after saving and opening, and you can turn it back or stretch it along its own sides. Things turned by different angles get an upright box. With <b>View › Snap to Grid</b> on, it moves from one point of the grid to the next and turns in steps of 5°.
- <b>Edit › To the Back</b> puts it under everything else on its page, for example a picture under what you wrote on it.
- <b>Delete</b>, <b>Cut</b> and <b>Copy</b> are in the Edit menu, on the toolbar and in the quick menu. <b>Paste</b> puts what you copied in the middle of the view, selected, so you can move it at once.

**Pictures and text from other programs**

To put a photo of the blackboard on a page, drag its file from your file manager onto the page, or copy the picture in another program and choose <b>Edit › Paste Image</b>. It comes in at half its size and selected, so you can move and resize it at once. QInk reads PNG, JPEG and the other kinds of picture your system's Qt reads; it keeps a JPEG or PNG file as it is, and shows a photo upright.

<b>Edit › Paste Text</b> puts text copied in another program on the page, selected too, so that <b>Tools › Select Font…</b> gives it the font you want.

**Pressure**

<img src="../artwork/toolbar/draw-brush.svg" width="32" alt="Pressure"> **Pressure**, on the toolbar after the pen widths, in <b>Tools › Pen Width</b> and in the quick menu, turns the pen's pressure on and off. With it off, the pen draws every line at the full width chosen, however lightly you press. It changes the lines you draw next; lines already drawn keep their widths. QInk remembers your choice.

**Pen buttons**

Out of the box, the pen's buttons work like this:

- Turn the pen around to erase with its eraser end.
- Press the first side button to open the quick menu where the pen is.
- Hold the second side button and drag with the tip to move the document around as with the Hand.
- Hold the pen tip still on the page for a moment, without drawing, to open the quick menu there. The little the pen drew while you held it disappears. With the Pen and the Highlighter it opens while you hold; with every other tool, where a pause may come before you drag, it opens when you lift the pen without having moved it.

A side button that lends a tool picks it while you hold the button. The toolbar and the cursor show the tool, and the tip draws with it: touch the page and draw, and lift the tip to finish, for example to make a selection. Nothing happens while the pen is in the air. When you let go of the button, or move the pen away from the screen, the tool you had chosen comes back. The eraser end lends its tool while it touches the page. Hold a side button, and the end that touches the page draws with the tool the button lends, whichever end it is.

To change what they do, open <b>Tools › Pen Buttons</b>. It has an entry for each of the eraser end, the first side button, the second side button and Press and Hold. Each can:

- lend a tool while it is held: any but the Polygon;
- open the quick menu;
- undo the last change;
- do nothing.

Your choices apply to every QInk window, and QInk remembers them.

- **Which side button is which:** the first side button is the one that opens the quick menu before you change anything. Your system's tablet settings, such as Plasma's, can swap or remap the buttons before QInk sees them.
- **The mouse:** the right mouse button does what the first side button does, and the middle button what the second does.
- **Press and Hold:** set it to *Nothing* if you pause with the pen on the page while you think. A pen that only writes, as on many 2-in-1 laptops, reaches the quick menu this way.
- **Pens with fewer buttons:** if your pen lacks some of the buttons, their entries simply do nothing.

**Quick menu**

The quick menu opens where the pen is, with what you need most, so that you need not reach for the toolbar:

| | In the quick menu |
|:--|:--|
| Tools | Pen, Highlighter, Line, Circle, Rectangle, Text, Eraser, Stroke Eraser, Select, Rectangular Select, Hand |
| Colors | black, red, green, blue, gray, light blue |
| Edit | Undo, Redo, Cut, Copy, Paste, Delete |
| View and pen | Full Screen, Snap to Grid, Pressure |

Tap beside it to close it without choosing anything.

**Touch and zoom**

On a touch screen, drag one finger to move the document. Pinch two fingers apart or together to zoom in or out around the point between them; moving both fingers moves the page with them, so you can zoom and move in one go. Fingers never draw; with the Text tool, a tap of one finger starts or ends text, as the pen does.

Flick the document with one finger and it glides on after you lift it, slowing down until it stops: a quick flick goes far, a gentle one only a little. A slow drag, or a finger held still before it lifts, stops where you leave it. Put a finger down to catch a glide: it stops at once, and that finger then drags the document as ever (it never starts text). Flick again the same way while it glides and it goes faster, so a few quick flicks take you far. The Hand tool glides the same way with the pen, and so does a touchpad where your system tells QInk when your fingers lift. The pen landing, or coming near the screen, stops a glide, and the pen writes where the page is.

While the pen is near the screen or on it, touch does nothing, so the hand that rests on the screen as you write neither moves nor zooms the page. A touch that began then stays ignored until you lift its fingers, and a touch under way stops when the pen comes near.

Each notch of a mouse wheel moves the document smoothly by your system's scroll step; turn the wheel quickly and each notch goes further, so a quick spin gets you far while single notches stay exact. With a mouse, hold <kbd>Ctrl</kbd> and turn the wheel to zoom around the pointer. On a touchpad, pinch to zoom, if your system passes touchpad gestures on to applications. While you zoom, the pages are stretched; they are drawn sharp a moment after you stop, and you can write on them at once. Very far in on a high-resolution screen, a page stays a little soft, so that it does not fill the memory. QInk draws pages on the side, so that writing and scrolling never wait for them: a page coming into view may show its paper for a moment before its ink. A very long document, of one or two thousand pages and more, zooms in less far than a short one, so that its last page can still be reached; the status bar says so.

You can zoom from 10% to 1000%. At 100%, a page shows at its paper's real size: an A4 page is as wide on the screen as a sheet of A4. QInk reads the size of the screen from your system. If a ruler held against the screen disagrees, choose <b>View › Calibrate Real Size…</b> and move the slider until the line is 10 cm long by the ruler; QInk remembers this for each screen. <b>View › Real Size</b> zooms to 100%.

**Ruler**

<b>View › Ruler</b> (<kbd>Shift</kbd>+<kbd>R</kbd>) lays a ruler on the page in the middle of the view; choose it again to put the ruler away. The ruler lies on its page: it scrolls with the page, and a zoom keeps it on the same spot. It measures the page, numbered 0 to 20 cm and 2.5 cm across, and zooms with it: a line from 0 to 1 along it is 1 cm on the page however far you zoom in or out, and 1 cm on the screen at 100% (if not, calibrate real size, above). Like a ruler on a sheet of paper on a desk, it shows whole wherever it lies, also where it reaches past the page's edge onto the grey around the pages. Its angle is shown in the middle. Drag it with one finger to move it; put two fingers on it and turn them to turn it, and it holds still at every 15° (0°, 15°, 30°, 45° and so on) as you pass. A finger beside it scrolls and zooms as ever, and while the pen is near the screen your fingers leave the ruler where it is.

To draw a straight line, put the pen or the highlighter down close to one of the ruler's long edges, on it or just beside it, and draw along it: the line follows the edge however your hand wobbles, with the pressure you give it, until you lift the pen, even past the ruler's ends. A stroke you start away from the edges is drawn as ever, so the ruler never catches the pen by accident. The other tools ignore the ruler.

The ruler is not part of the document: it is not saved, printed or exported, and starting or opening a document puts it away.

**Pages**

A new document has one page. The <b>Page</b> menu adds pages: <b>New Page Before</b>, <b>New Page After</b>, <b>New Page at Beginning</b> and <b>New Page at End</b>. The <b>Add Page</b> button on the toolbar adds one after the page you are on; its arrow offers the other places. <b>Page › Remove Current Page</b> takes the page away with all that is on it; the last page left cannot be removed. Each is one undo.

<b>First Page</b>, <b>Page Up</b>, <b>Page Down</b> and <b>Last Page</b> on the toolbar go through the document. On the last page, <b>Page Down</b> adds a new page after it, also with the <kbd>Down</kbd> key, so that you can write on without stopping; the button says <b>Page Down (Add Page)</b> there. One undo takes the page away again.

To see every page, and to move, copy and duplicate pages, use the Side Panel (below).

**Paper**

Each page has its own paper, chosen in <b>Page › Page Settings…</b> under <b>Paper</b>. These are Xournal++'s papers, drawn as Xournal++ draws them: Plain, Ruled, Ruled with vertical line (on the left or on the right), Staves, Graph, Dotted, Isometric Dotted, Isometric Graph, and Graph with border (also with every fifth line bold). <b>Spacing</b> sets how far apart the lines or dots are, in millimetres, and <b>Line Color</b> their color. A paper has colors of its own for dark pages: on a page with a dark background color, the line color you choose is the one for dark pages. Check <b>Apply to all pages</b> to give every page the size and paper, but for PDF pages, which keep theirs; one undo gives each page back its own.

A page you add takes the paper of the page next to it. The paper is printed in exported PDFs, and kept when you open or export Xournal++ documents. <b>Snap to Grid</b> snaps to 5 mm whatever the paper. Graph and Dotted space their lines and dots 14.17 points apart, as Xournal++ does, a hair under 5 mm: snapped points stay on them to within 0.1 mm across a page, too little to see, but with another spacing they do not meet.

**Side Panel**

The <img src="../artwork/toolbar/sidebar-expand-left.svg" width="20" alt="Side Panel"> button at the far left of the top toolbar, <b>View › Side Panel</b> or <kbd>F9</kbd> opens the Side Panel beside the pages, and closes it again. It is on the left at first; drag it by its title to the right if you prefer, and QInk remembers where it is, how wide, and whether it is open.

Its <b>Pages</b> tab shows every page of the document, one under another, with its number. The page you are looking at is framed, and the list follows you as you scroll through the document. Tap or click a page to go to it.

To move a page, drag it with the pen or the mouse to where it should go: a line shows where it will land. With a finger, press and hold the page for half a second, until it is framed, then drag it; a quick swipe of a finger scrolls the list instead. Hold the page at the top or bottom of the list to scroll it on. Let go outside the list and the page stays where it was. One undo puts the page back.

Right-click a page, press a button of the pen on it, or press and hold it with a finger and lift without moving, for its menu: <b>Add Page Before</b>, <b>Add Page After</b>, <b>Duplicate</b>, <b>Delete</b> (not the only page), <b>Copy Page</b>, <b>Paste Page Before</b>, <b>Paste Page After</b> and <b>Page Settings…</b>. A copied page comes whole, with its strokes, text, pictures, paper, size and color, and pastes into any QInk window, also one of another QInk you started. Each change is one undo.

Its <b>Saved</b> tab keeps drawings you use again and again, such as a coordinate graph, a formula or your signature, newest first. To keep one, select it and drag the selection onto the Saved tab: it leaves the page as soon as it reaches the Saved list, it stays where it was on the page, and a copy is kept. If the Pages tab is showing, rest on the Saved tab's name for half a second and it opens. Without dragging, <b>Edit › Save to Side Panel</b> keeps the selection and opens the Side Panel on the Saved tab. A selection dragged out anywhere else goes back to where it was; brought back over the page before you lift the pen, it is moved as usual.

To use a kept drawing, drag it onto a page, with the pen or the mouse, or with a finger after pressing and holding it for half a second: it lands at its own size where you let go, selected, so you can move, resize or recolor it at once. Let go beside a page and it lands on the nearest one. One undo takes it away. The drawings stay strokes, text and pictures, and they are the same in every window and every document, and after QInk restarts.

Right-click a kept drawing, press a button of the pen on it, or press and hold it with a finger and lift without moving, for its menu: <b>Copy</b>, after which <b>Edit › Paste</b> pastes it, and <b>Delete…</b>, which asks first, as it cannot be undone.

The eraser end of the pen does nothing in the Side Panel, and while the pen is near the screen your fingers do nothing there either. The thumbnails are drawn on the side once you stop drawing, and never hold up the pen.

**Copying between windows**

What you copy or cut pastes into any QInk window as strokes, text and pictures you can still change, also into one of another QInk you started. Other applications get a picture.

**Status bar**

The status bar at the bottom shows, from left to right: a hint while you select (which strokes the lasso takes, or the angle you turn a selection by); the tool you chose, its color, and what changes how it draws (the pen width, the line pattern unless it is solid, the pressure for the pen, the fill for a shape with an inside, the font and size for text); the page in view out of all pages, its paper (A4, Letter and the other sizes of the page settings, or its size in millimetres) and the zoom; and whether the document is saved: <b>New</b> (nothing to save yet), <b>Saved</b>, <b>Unsaved</b> or <b>Saving…</b>. It only shows: nothing in it can be clicked. A tool a pen button lends while you hold it is not shown. <kbd>S</kbd> shows and hides it.

**Tabs**

A window can hold several documents, each in a tab. <b>File › New File</b> and <b>File › Open File…</b> open theirs beside the one you are in; only a new document you have put nothing in makes room for the next. With one document open there is no tab bar. Click a tab to show its document, drag it to move it, and close it with its button or <b>File › Close Tab</b>, which closes the window with the last one. To move a document to another window, pull its tab off the bar and drop it anywhere on that window; dropped outside QInk's windows, it gets a window of its own. <b>File › Move Tab to Window</b> and <b>File › Move Tab to New Window</b> do the same, also where there is no tab bar, and so does a right click on a tab. Its undo steps, zoom and selection go with it, and a window left without documents closes. A star after the name means unsaved work, and QInk asks before such a tab closes.

A new tab opens at the zoom of the one you were in, so that your pen draws lines of the same width on the screen; from then on, each document keeps its own page, zoom, selection and undo steps. Your pen, color and the other tools are the same in every tab. You can copy in one tab and paste in another.

**Windows**

<b>File › New Window</b> opens an empty window, and <b>File › Clone Window</b> one with a copy of this window's document, at the same place. The copy has no file yet: Save asks where. The windows do not follow each other: what you write in one is not in the other.

<b>Exit</b> closes every window. If any document in them has unsaved work, QInk asks about each first, and closes nothing until all have an answer: <b>Cancel</b> at any of them leaves every window and tab open. Closing a window asks about its tabs in the same way.

<b>View › Toolbar</b>, <b>Status Bar</b> and <b>Full Screen</b> give the page more room. If the toolbar is gone, <kbd>T</kbd> brings it back.

Where the menus are not in the window, as in full screen or with a desktop that shows them elsewhere (Plasma's Global Menu, the menu bar of macOS), the <img src="../artwork/toolbar/application-menu.svg" width="20" alt="Menu"> button at the end of the top toolbar opens them.

**Files**

QInk saves your documents as `.qink` files. A `.qink` file is a ZIP archive: the pages, with their strokes and text, are in one part of it, and each picture and each PDF is a file of its own beside them, kept exactly as it came in (a very large picture is made smaller, see below) and stored once, however often you paste it or however many pages show it. QInk opens `.qink` files saved by older versions, and saves them in the new form. It opens MrWriter's `.moj` files too, but never writes them: the first Save asks for a name for the `.qink` file.

A picture may have up to 67 million pixels, such as 8,192 × 8,192. A larger one is made smaller when you add it, and QInk says so. If a picture in a file is missing, damaged or of a kind QInk does not read, the document opens all the same: a crossed frame is in the picture's place, QInk names the pages, and saving keeps what the file has of the picture. If a picture's part of the file is damaged, <b>Save</b> asks for a new name, so that the damaged file stays as it is.

A page may be up to 5 m (200 inches) long and wide. If a file has something in it that cannot be used, such as a longer page or a point whose place is no number, QInk puts it right or leaves it out, and tells you; <b>Save</b> then asks for a new name, so that the file stays as it is. A PDF with a longer page is not opened.

<b>Save</b> writes the file you named or opened, and no other. If you leave out `.qink` in the name, QInk adds it. If the file has changed since you opened or saved it, because another window, program or computer saved it, QInk asks first: <b>Overwrite</b> replaces it with your document, <b>Save As…</b> keeps both, and <b>Cancel</b> leaves everything as it is. Opening a file that is already open in a tab shows that tab, in whichever window it is; if it is the one you are in, QInk asks about your changes and reads the file again.

Every later version of QInk opens the files this version saves. The other way round, QInk 0.5 to 1.0 open them with a warning and do not save over them, QInk 0.4 opens them with a warning and shows their text in its default font, and QInk 0.3 and older cannot open them.

A file saved by a newer version of QInk opens if this version can show it, and QInk tells you that parts of it may be missing. Such a file is not saved over, as the parts this version does not know would be lost: <b>Save</b> asks for another name.

Saving never holds you up: you can keep writing while QInk writes the file, and the status bar says <b>Saving…</b> until it is written. What you write meanwhile is not in it, so the document stays unsaved. If the file cannot be written, QInk says so, the file stays as it was, and the document keeps its changes, and its copy (below). Closing a document waits for a save under way first.

Opening never holds the window up either: a file that takes a while to open, such as a large PDF or a document of many pages, shows how far it has come, and <b>Cancel</b> stops opening it and leaves what is open as it was (if stopping takes a moment, QInk says "Stopping…"). While a file opens, the windows wait for it, and closing one stops opening the file, then closes the window.

Choose several files in your file manager and open them with QInk, or type `qink lecture.qink notes.pdf` in a terminal: each gets a window of its own. A file that cannot be opened is named, with the reason. `qink --help` and `qink --version` say how to start QInk and which version you have; so does <b>Help › About</b>.

**PDFs**

<b>File › Open File…</b> opens a PDF as a new document to write on: one page for each page of the PDF, at its size, with the PDF under your notes. <b>File › Insert PDF…</b> adds every page of a PDF after the page you are on; one undo takes them away. A document can show any number of PDFs. QInk never changes a PDF: you write over its pages, and its text, pictures and annotations stay as they are.

A document opened from a PDF is not saved yet: Save asks where. The PDF is kept inside the `.qink` file, so the file opens without the PDF beside it. A page you add after a PDF page takes its size, with plain paper; <b>Page Settings…</b> cannot change a PDF page's size or paper. Duplicated, copied and pasted PDF pages keep their PDF, also when pasted into another document.

A PDF with a password asks for it each time it is opened, also when you open a `.qink` file that holds it, or paste one of its pages into another document. QInk never stores the password: not in the file, its settings, its copies of unsaved work or the clipboard.

QInk draws the PDF pages you look at on the side, so that writing and scrolling never wait for them: a page may show its paper for a moment before its PDF appears, and after zooming it sharpens a moment later. Nothing new is drawn into a page while your pen is on it. A PDF page QInk cannot draw shows its paper.

<b>File › Export PDF…</b> writes the document as a PDF: each PDF page is the original page, its text, links and annotations kept, with your notes laid over it; other pages are your notes on their paper. Exported from a PDF with a password, the export needs the same password. A document opened from a PDF and not saved yet is offered the name `<PDF name> annotated.pdf`, beside the PDF; you may choose the PDF itself, which is replaced only once the export is complete. If the export fails, QInk says why.

Exporting, to PDF or to Xournal++, never holds the window up either: an export that takes a while shows how far it has come, and <b>Cancel</b> stops it and leaves no file, and any file of that name as it was. While a document is exported, its window waits for it.

**Xournal++ and Xournal**

<b>File › Import Xournal++ or Xournal File…</b> opens a `.xopp` or `.xoj` file as a new document, and so does <b>File › Open File…</b>; the file itself is never changed. <b>File › Export Xournal++ File…</b> writes the document as a `.xopp` file. QInk and Xournal++ do not have all the same things: layers become one, for example, and recordings and LaTeX formulas are left out or become pictures. Each time something could not be kept, QInk lists what.

A Xournal++ document drawn on a PDF opens with its PDF if the PDF is where the document says, or beside the document under the same name. If that is outside the document's folder, QInk shows you where and asks before it uses the PDF, since a document somebody sent you could name any PDF of yours. Without the PDF those pages come in blank, and QInk says so. Exporting to Xournal++ writes the PDF beside the `.xopp` file, as `<name>.xopp.bg.pdf`, where Xournal++ looks for it. Xournal++ shows one PDF a document: the pages of any other PDF are saved as pictures of their pages, and QInk says so. It also says so when a document has other things Xournal++ cannot keep: turned text, underlined or struck out text, and see-through colors other than the highlighter's.

**Unsaved work is kept**

While a document has changes you have not saved, QInk keeps a copy of it a few seconds after you stop writing, and at least every 45 seconds while you keep going. Your own file changes only when you save. If QInk closes without saving, because it crashed, was killed or the computer lost power, QInk lists the documents at its next start: **Restore** opens each in a window, unsaved, and **Later** keeps them for next time. Opening a file that has such a copy offers the copy first. A restored document keeps its file if the file is as it was; if the file changed since, Save asks where to save, so that the newer file is not overwritten. Saving removes the copy. If QInk cannot write copies, because the disk is full for example, it tells you, and the status bar says <b>No recovery copy</b> for as long as that lasts: save often until it is gone.

The copies are in QInk's data folder, in `recovery`: `~/.local/share/QInk/recovery` on Linux, `~/Library/Application Support/QInk/recovery` on macOS, `%APPDATA%\QInk\recovery` on Windows. When you close a document with **Discard**, or discard a copy QInk offers, the copy moves to `recovery/discarded` and is deleted a week later: if you discarded something by mistake, open it from there. It opens as a document not saved yet, and Save asks where to keep it. Discard closes the document at once, so the copy may lack what you wrote in the last seconds before it. A copy of a document that shows PDFs keeps them in a folder beside it, with the copy's name and `.pdfs` in place of `.qink`, each PDF written once rather than with every copy; the folder goes wherever its copy goes.

**Where QInk keeps things**

| | Linux | macOS | Windows |
|:--|:--|:--|:--|
| Copies of unsaved work | `~/.local/share/QInk/recovery` | `~/Library/Application Support/QInk/recovery` | `%APPDATA%\QInk\recovery` |
| Drawings kept in the Side Panel | `~/.local/share/QInk/snippets` | `~/Library/Application Support/QInk/snippets` | `%APPDATA%\QInk\snippets` |
| Settings | `~/.config/QInk/QInk.conf` | `~/Library/Preferences/QInk/QInk.conf` | `%LOCALAPPDATA%\QInk\QInk.conf` |

Each kept drawing is a `.qink` file of its own. Copy the folder to keep them safe or to take them to another computer; QInk shows what is put there at once.

Uninstalling QInk on Windows leaves all of these and your documents where they are; a newer QInk installed over an older one uses them too.

**Very large documents**

A document that unpacks to more than 1 GB asks before it opens: it may need several GB of memory. **Yes** opens it, **No** leaves everything as it was. A document that needs more than half of your computer's memory is not opened at all, and QInk says how much it needs and how much the computer has. The file is never changed: it still opens on a computer with more memory. QInk decides this before it reads the pages, so you never wait minutes to be told. A picture shown on many pages counts once. The same goes for restoring unsaved work, importing a Xournal++ document and opening or inserting a PDF.

QInk never refuses to save. When you save or export a document that this computer could no longer open, QInk tells you first; **Save** writes it all the same, **Cancel** leaves it unsaved. Saving asks once a document: its later saves are written without asking, until it is small enough again. Exporting to Xournal++ asks each time.

If there is not enough memory left for a file you open, save or export, QInk says so and gives up only that; your windows and what is in them stay. Close other documents or programs, then try again.

## Keyboard shortcuts

QInk makes heavy use of keyboard shortcuts; these tables list all of them. On macOS, press <kbd>Cmd</kbd> where they say <kbd>Ctrl</kbd>.

**Tools**

| Action | Shortcut |
|:-------|:---------|
| Pen | <kbd>1</kbd> |
| Highlighter | <kbd>8</kbd> |
| The shape chosen last (the Line at first) | <kbd>2</kbd> |
| Circle | <kbd>3</kbd> |
| Rectangle | <kbd>4</kbd> |
| Eraser | <kbd>5</kbd> |
| Stroke Eraser | <kbd>Shift</kbd>+<kbd>5</kbd> |
| Select | <kbd>6</kbd> |
| Rectangular Select | <kbd>Shift</kbd>+<kbd>6</kbd> |
| Hand | <kbd>7</kbd> |

Hold <kbd>Shift</kbd> while erasing to swap the two erasers: the Eraser then removes whole strokes, and the Stroke Eraser only the parts it touches.

**Colors**

| Action | Shortcut |
|:-------|:---------|
| Black | <kbd>Q</kbd> |
| Red | <kbd>W</kbd> |
| Green | <kbd>E</kbd> |
| Blue | <kbd>R</kbd> |

**Pen width**

| Action | Shortcut |
|:-------|:---------|
| Very Fine | <kbd>Ctrl</kbd>+<kbd>1</kbd> |
| Fine | <kbd>Ctrl</kbd>+<kbd>2</kbd> |
| Medium | <kbd>Ctrl</kbd>+<kbd>3</kbd> |
| Thick | <kbd>Ctrl</kbd>+<kbd>4</kbd> |
| Very Thick | <kbd>Ctrl</kbd>+<kbd>5</kbd> |

**Files and windows**

| Action | Shortcut |
|:-------|:---------|
| New File | <kbd>Ctrl</kbd>+<kbd>N</kbd> |
| Open File | <kbd>Ctrl</kbd>+<kbd>O</kbd> |
| Save File | <kbd>Ctrl</kbd>+<kbd>S</kbd> |
| Save File As | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>S</kbd> |
| Export PDF | <kbd>Ctrl</kbd>+<kbd>E</kbd> |
| New Window | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>N</kbd> |
| Clone Window | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>C</kbd> |
| Close Tab | <kbd>Ctrl</kbd>+<kbd>W</kbd> |
| Close Window | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>W</kbd> |
| Next Tab | <kbd>Ctrl</kbd>+<kbd>Tab</kbd>, or <kbd>Ctrl</kbd>+<kbd>}</kbd> on macOS |
| Previous Tab | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Tab</kbd>, or <kbd>Ctrl</kbd>+<kbd>{</kbd> on macOS |
| Exit | <kbd>Ctrl</kbd>+<kbd>Q</kbd> (not on Windows) |

**Edit**

| Action | Shortcut |
|:-------|:---------|
| Undo | <kbd>Ctrl</kbd>+<kbd>Z</kbd> |
| Redo | <kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>Z</kbd>, or <kbd>Ctrl</kbd>+<kbd>Y</kbd> on Windows |
| Select All | <kbd>Ctrl</kbd>+<kbd>A</kbd> |
| Copy | <kbd>Ctrl</kbd>+<kbd>C</kbd> |
| Cut | <kbd>Ctrl</kbd>+<kbd>X</kbd> |
| Paste | <kbd>Ctrl</kbd>+<kbd>V</kbd> |
| Delete | <kbd>Del</kbd> |
| Rotate | <kbd>Ctrl</kbd>+<kbd>R</kbd> |

**View**

| Action | Shortcut |
|:-------|:---------|
| Zoom In | <kbd>Ctrl</kbd>+<kbd>+</kbd> |
| Zoom Out | <kbd>Ctrl</kbd>+<kbd>-</kbd> |
| Zoom around the pointer | <kbd>Ctrl</kbd>+mouse wheel |
| Zoom to Fit Width | <kbd>Z</kbd> |
| Zoom to Fit Height | <kbd>X</kbd> |
| Real Size | <kbd>Ctrl</kbd>+<kbd>0</kbd> |
| Page Up | <kbd>Up</kbd> |
| Page Down (on the last page, adds a page) | <kbd>Down</kbd> |
| Toolbar | <kbd>T</kbd> |
| Status Bar | <kbd>S</kbd> |
| Full Screen | <kbd>F</kbd> |
| Maximize | <kbd>M</kbd> |
| Snap to Grid | <kbd>Shift</kbd>+<kbd>G</kbd> |
| Ruler | <kbd>Shift</kbd>+<kbd>R</kbd> |
| Side Panel | <kbd>F9</kbd> |
| Help | <kbd>F1</kbd> |
