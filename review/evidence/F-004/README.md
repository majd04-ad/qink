# F-004: a crafted `.xopp` makes QInk read any local PDF by path and embed it in what the user saves

`tst_f004_xopp_reads_local_pdf.cpp` is a `Qt6::Test` case (core only). It builds a "home folder"
in a temporary directory with `Documents/payroll.pdf` (the user's own PDF) and
`Downloads/homework.xopp` (the file the user was sent). The `.xopp` has one page whose
`<background type="pdf" domain="absolute" filename="...">` names the PDF by its absolute path
(row 1) or as `../Documents/payroll.pdf` (row 2). The test imports the `.xopp`, saves it as
`.qink`, exports it as `.xopp`, and looks for the PDF's bytes in what was written.

## Rerun from a clean checkout of 263abef

Copy the file into `tests/` and add one line to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f004_xopp_reads_local_pdf QInkCore qink_pdffixtures)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f004_xopp_reads_local_pdf
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f004_xopp_reads_local_pdf
```

## Output at 263abef (wrong: both rows fail)

```
QINFO  : TestF004::pdfOutsideTheXoppsFolderIsNotTakenSilently(absolute path) notices for the user after importing: 0
QINFO  : TestF004::pdfOutsideTheXoppsFolderIsNotTakenSilently(absolute path) page 1 shows a PDF: true
QINFO  : TestF004::pdfOutsideTheXoppsFolderIsNotTakenSilently(absolute path) entries of the saved .qink: QList("mimetype", "document.xml", "pdfs/f78b7e0baceb5f4e1032eabe5ac6e33d186734d96d4450a0897d957bacc53100.pdf")
QINFO  : TestF004::pdfOutsideTheXoppsFolderIsNotTakenSilently(absolute path) PDF beside the exported .xopp is Documents/payroll.pdf: true
FAIL!  : TestF004::pdfOutsideTheXoppsFolderIsNotTakenSilently(absolute path) '!leaked' returned FALSE. (Documents/payroll.pdf is inside the saved .qink, byte for byte, and the user was told nothing)
QINFO  : TestF004::pdfOutsideTheXoppsFolderIsNotTakenSilently(../ out of the folder) notices for the user after importing: 0
QINFO  : TestF004::pdfOutsideTheXoppsFolderIsNotTakenSilently(../ out of the folder) page 1 shows a PDF: true
QINFO  : TestF004::pdfOutsideTheXoppsFolderIsNotTakenSilently(../ out of the folder) entries of the saved .qink: QList("mimetype", "document.xml", "pdfs/f78b7e0baceb5f4e1032eabe5ac6e33d186734d96d4450a0897d957bacc53100.pdf")
QINFO  : TestF004::pdfOutsideTheXoppsFolderIsNotTakenSilently(../ out of the folder) PDF beside the exported .xopp is Documents/payroll.pdf: true
FAIL!  : TestF004::pdfOutsideTheXoppsFolderIsNotTakenSilently(../ out of the folder) '!leaked' returned FALSE. (Documents/payroll.pdf is inside the saved .qink, byte for byte, and the user was told nothing)
Totals: 2 passed, 2 failed, 0 skipped, 0 blacklisted, 89ms
```

The test states the fix as "a PDF from outside the `.xopp`'s own folder is not taken unless the
user agrees". If the project chooses another rule (ask always, or show the path in the import
message), change the last two `QVERIFY`s to that rule; the two rows stay the cases to cover.

Not shown here, because it needs Windows: on Windows `filename="\\host\share\x.pdf"` becomes a
UNC path, and `QFileInfo::isFile()` on it makes the machine contact `host`.
