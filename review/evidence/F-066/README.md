# F-066: an older file's picture that does not decode is dropped without a word, and Save writes the file without it

Reviewed commit 263abef932ac753fbeb21389aef1dc2c8160c7e4. Found by the verifier (v02f) while
checking why the round-trip fuzzers lost an element between opening and saving.

Two `Qt6::Test` cases:

- `tst_f066_inline_picture_lost.cpp` links `QInkCore`. It builds small documents and opens them
  with `Document::loadQInk`:
  - `namedEntryThatDoesNotDecode`: a ZIP `.qink` (docversion 7) whose `images/aa.png` entry is not
    a picture. Refused, the file unchanged. Passes (this is the decided behaviour, ADR 0031).
  - `namedEntryCutShort`: a JPEG entry cut to 60%. Opens with what Qt still decodes, and
    `saveQInk` writes the same bytes back. Passes.
  - `inlinePicture`: an older `.qink` (plain XML, docversion 5, the picture inline as base64, one
    stroke beside it), opened, saved over the file, opened again. Three rows: a PNG of 400 x 300
    (kept: passes); a sound PNG of 8200 x 8200, which Qt 6's reader refuses for its size (F-016);
    the small PNG cut to 70%. The last two fail: the document opens with a picture of no pixels,
    `saveQInk` writes 493 bytes with no picture entry, and the reopened document has no picture.
- `tst_f066_window_says_nothing.cpp` links `QInkApp`. A real `MainWindow` opens the same kind of
  file (gzip-compressed, the 8200 x 8200 picture) with `loadFile` and saves it with `saveFile`. A
  timer counts every `QMessageBox` that shows. Fails: none shows, the status bar is empty, and the
  file on disk has gone from holding the picture to 493 bytes without it.

## Run it

From a clean checkout, add to `tests/CMakeLists.txt`

    qink_add_test(tst_f066_inline_picture_lost QInkCore)
    qink_add_test(tst_f066_window_says_nothing QInkApp)

copy the two files into `tests/`, then

    cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
    cmake --build build --target tst_f066_inline_picture_lost tst_f066_window_says_nothing
    QT_QPA_PLATFORM=offscreen build/bin/tst_f066_inline_picture_lost
    QT_QPA_PLATFORM=offscreen build/bin/tst_f066_window_says_nothing

as an ordinary user. No sanitizer is needed. Each test makes one image of 8200 x 8200 pixels
(270 MB for a moment) to encode the large PNG; a few seconds together.

## Expected wrong output (`observed.log`, GCC Debug build, Qt 6.8.3, 2026-12-19)

    a named picture no decoder takes: refused; the file is unchanged
    a JPEG entry cut to 60% (23785 of 39642 bytes): opened, 1 picture(s), 1 with pixels
    saved again: the picture's bytes are the same
    picture of 5351 bytes in a file of 7404: opened with 1 stroke(s), 1 picture(s), 1 with pixels; saved over the file: 6148 bytes, 5351 of them picture; opened again: 1 picture(s)
    picture of 216428 bytes in a file of 288840: opened with 1 stroke(s), 1 picture(s), 0 with pixels; saved over the file: 493 bytes, 0 of them picture; opened again: 0 picture(s)
    FAIL!  : TstF066::inlinePicture(a sound PNG of 8200 x 8200) ... (the document opened without a word, and Save wrote the file without the picture: its bytes are gone)
    picture of 3745 bytes in a file of 5264: opened with 1 stroke(s), 1 picture(s), 0 with pixels; saved over the file: 493 bytes, 0 of them picture; opened again: 0 picture(s)
    FAIL!  : TstF066::inlinePicture(a PNG cut to 70%) ...
    Totals: 5 passed, 2 failed

    file before: 3062 bytes (picture: 216428 bytes of PNG); message boxes shown: 0; status bar after opening: ""; file after Save: 493 bytes, 0 of them picture
    FAIL!  : TstF066Window::openedAndSavedWithoutAWord() ... (nothing was said, and the saved file holds no picture)
    Totals: 2 passed, 1 failed

The only trace is two lines in the log, which a user does not see: Qt's "Rejecting image as it
exceeds the current allocation limit of 256 megabytes" and QInk's "A picture with no pixels is
left out".
