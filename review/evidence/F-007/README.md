# F-007: a `.xopp`'s PDF escapes the size estimate

`tst_f007_xopp_pdf_escapes_estimate.cpp` is a `Qt6::Test` case (core only). It writes a PDF of
about 200 KiB beside a `.xopp`, sets the "ask first" size to 100 KiB with
`SizeLimit::setAskAboveForTests`, and imports the `.xopp` with nobody to ask (no `LoadProgress`),
so a document past the size must not be opened. Three spellings of the same `<background>`:

1. as Xournal++ writes it: refused, as ADR 0036 says (passes);
2. `type="&#112;df"`: opened, the PDF read whole (fails);
3. `name="a>b"` before `type="pdf"`: opened, the PDF read whole (fails).

## Rerun from a clean checkout of 263abef

Copy the file into `tests/` and add one line to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f007_xopp_pdf_escapes_estimate QInkCore qink_pdffixtures)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f007_xopp_pdf_escapes_estimate
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f007_xopp_pdf_escapes_estimate
```

## Output at 263abef (wrong: rows 2 and 3 fail)

```
QINFO  : TestF007::thePdfCountsHoweverItsBackgroundIsSpelled(as Xournal++ writes it) opened: false page 1 shows the PDF: false PDF bytes in memory: 0
PASS   : TestF007::thePdfCountsHoweverItsBackgroundIsSpelled(as Xournal++ writes it)
QINFO  : TestF007::thePdfCountsHoweverItsBackgroundIsSpelled(type as a character reference) opened: true page 1 shows the PDF: true PDF bytes in memory: 205662
FAIL!  : TestF007::thePdfCountsHoweverItsBackgroundIsSpelled(type as a character reference) '!hasPdf' returned FALSE. (the PDF was read past the size limit: it was never counted)
QINFO  : TestF007::thePdfCountsHoweverItsBackgroundIsSpelled('>' in an attribute before type) opened: true page 1 shows the PDF: true PDF bytes in memory: 205662
FAIL!  : TestF007::thePdfCountsHoweverItsBackgroundIsSpelled('>' in an attribute before type) '!hasPdf' returned FALSE. (the PDF was read past the size limit: it was never counted)
Totals: 3 passed, 2 failed, 0 skipped, 0 blacklisted, 49ms
```
