# F-049: the same document XML is read differently on the reading threads and on one thread

Reviewed commit 263abef932ac753fbeb21389aef1dc2c8160c7e4.

`tst_f049_threads_read_differently.cpp` is a `Qt6::Test` case that links `QInkCore` only. Three
functions, each of which fails:

- `anElementNamedAsTheRootInsideAPage`: `nested_root.xml` read with `ReadThreads::setEnabled(false)`
  and with pieces of one page (`ReadThreads::setPieceBytes(1)`, as the project's own
  `threadedRead*` tests do). The text is 16 points on one thread and 12 in pieces.
- `theSameDocumentSmallAndLarge`: nothing set for tests. The same two pages, once as they are
  (read on one thread, being small) and once with a stroke of 4.5 MB before the text (read in two
  pieces of the default 4 MiB). 16 points in the small file, 12 in the large one.
- `aPrefixedPdfElement`: `prefixed_pdf.xml` is read on one thread and refused in pieces.

## Run it

From a clean checkout, add to `tests/CMakeLists.txt`

    qink_add_test(tst_f049_threads_read_differently QInkCore)

copy the file into `tests/`, then

    cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f049_threads_read_differently
    QT_QPA_PLATFORM=offscreen build/bin/tst_f049_threads_read_differently

## Expected wrong output (`observed.log`, ASan build, 2026-12-19)

    QINFO  : TstF049::anElementNamedAsTheRootInsideAPage() text size on one thread: 16 in pieces: 12
    FAIL!  : TstF049::anElementNamedAsTheRootInsideAPage() Compared doubles are not the same (fuzzy compare)
    QINFO  : TstF049::theSameDocumentSmallAndLarge() text size in the small file: 16 in the large file: 12
    FAIL!  : TstF049::theSameDocumentSmallAndLarge() Compared doubles are not the same (fuzzy compare)
    QINFO  : TstF049::aPrefixedPdfElement() read on one thread: true in pieces: false
    FAIL!  : TstF049::aPrefixedPdfElement() Compared values are not the same
    Totals: 2 passed, 3 failed

## With the fuzz harness

`review/evidence/fuzz-harnesses/fuzz_docxml.cpp` reads every input both ways and compares:

    fuzz_docxml nested_root.xml     ->  PROPERTY BROKEN [threads-differ]: pages differ: ... Sans,16 ... --- ... Sans,12 ...
    fuzz_docxml prefixed_pdf.xml    ->  PROPERTY BROKEN [threads-accept]: one thread 1, pieces 0

Both inputs were written by hand from reading `document.cpp`; ten and then ten more minutes of
fuzzing from the seed documents did not find them.
