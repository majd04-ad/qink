# F-061: a tag with very many attributes takes time with the square of their number, and Cancel waits for it

Reviewed commit 263abef932ac753fbeb21389aef1dc2c8160c7e4.

`tst_f061_attribute_time.cpp` is a `Qt6::Test` case that links `QInkCore` only. It writes
gzip-compressed documents to a temporary folder and opens them with `Document::loadQInk` and
`QInkDoc::loadXopp`, each shape at a size and at twice that size, and compares the times:

- `attributesOfOneElement`: a `.qink` whose first `<page>` has 40,000 and 80,000 attributes;
- `namespacesOfTheRoot`: a `.qink` whose root declares 20,000 and 40,000 namespaces, with as many
  empty elements in a page;
- `attributesInAXournalFile`: the first shape as a `.xopp`;
- `cancelWaitsForTheTag`: `LoadProgress::cancel()` from another thread 200 ms into reading a page
  with 60,000 attributes, as the Cancel button of "Opening ..." does.

Each function fails. The files it opens are 50 to 180 KB.

## Run it

From a clean checkout, add to `tests/CMakeLists.txt`

    qink_add_test(tst_f061_attribute_time QInkCore)

copy the file into `tests/`, then

    cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f061_attribute_time
    QT_QPA_PLATFORM=offscreen build/bin/tst_f061_attribute_time

(as an ordinary user; it runs for about 45 seconds). No sanitizer is needed. The checks compare
times with each other (twice the input may take up to three times as long) and one second after
Cancel, so they do not depend much on the machine.

## Expected wrong output (`observed.log`, ASan build with Qt 6.8.3, 2026-12-19)

    attributes: 40000, file of 90257 bytes (XML 318781 bytes): opened after 2324 ms
    attributes: 80000, file of 180718 bytes (XML 672125 bytes): opened after 13429 ms
    namespaces: 20000, file of 49816 bytes (XML 378787 bytes): opened after 318 ms
    namespaces: 40000, file of 100143 bytes (XML 758787 bytes): opened after 1634 ms
    attributes (.xopp): 40000, file of 90306 bytes (XML 318840 bytes): opened after 3631 ms
    attributes (.xopp): 80000, file of 180774 bytes (XML 672184 bytes): opened after 15314 ms
    Cancel after 205 ms, reading came back after 8393 ms (not opened)
    Totals: 2 passed, 4 failed

## Larger sizes

Measured apart from the test, with the GCC build, plain XML through `Document::fromQInkXml`, on
one thread and in pieces alike:

    attributes   XML       time
     20,000      0.2 MB    0.4 s
     40,000      0.4 MB    2.9 s
    100,000      1.1 MB     27 s
    200,000      2.2 MB     97 s

Not run: at four times as long for twice as many, 1,000,000 attributes (11 MB of XML, a file of
about 2.3 MB) take about 40 minutes.

## What the user sees in the window (added by the verifier, v02f)

`tst_f061_cancel_in_window.cpp` links `QInkApp`. A real `MainWindow` opens a `.qink` whose first
page element has 60,000 attributes (`MainWindow::loadFile`), and the test clicks the Cancel button
of "Opening ..." as soon as the dialog shows. Half a second later it looks at the dialog, sends
the window a key press and asks it to close. Add to `tests/CMakeLists.txt`

    qink_add_test(tst_f061_cancel_in_window QInkApp)

copy the file into `tests/`, build the target and run it on the offscreen platform (8 seconds).
Observed (`observed-window.log`, GCC Debug build, Qt 6.8.3, 2026-12-19):

    dialog shown before Cancel: 1; Cancel clicked after 540 ms; loadFile came back after 6488 ms (not opened)
    half a second after Cancel: dialog visible 0, key presses reaching the window 0 of 1, window.close() gave 0
    FAIL!  : ... (the window went on reading for 5948 ms after Cancel)

So Cancel hides the dialog and sets the flag, but the read goes on until the tag is through; in
that time the window takes no input (the application's event filter in
`MainWindow::readInBackground`) and does not close (`MainWindow::closeEvent` waits for the read).

## The cause in Qt 6.8.3 (read by the verifier)

`qtbase/src/corelib/serialization/qxmlstream.cpp`, `QXmlStreamReaderPrivate::resolveTag`, lines
1667-1675: each attribute of a start tag is compared with all earlier ones of that tag ("Attribute
'%1' redefined."). `namespaceForPrefix`, lines 1583-1589: every declaration in scope is walked,
newest first, for each element (line 1646) and each prefixed attribute (line 1663).
