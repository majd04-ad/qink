# F-040: an embedded SVG reads a local image file by path into what the user saves and sends back

`tst_f040_svg_reads_local_file.cpp` is a `Qt6::Test` case (core only, links `QInkCore`). It writes a
private PNG under `Pictures/` of a temporary home, then a `.qink` whose only picture entry
`images/a.png` is really an SVG with `<image xlink:href="/abs/path/Pictures/private.png">` (and a
row for the SVG 2 `href` spelling). It opens the `.qink`, checks whether the private file's pixels
are now in the document, saves the document and checks whether they are in the saved archive.

Needs the `qsvg` image-format plugin. It ships in QInk's 1.0 packages: `QInkApp` links `Qt6::Svg`
(`CMakeLists.txt:268`), so `qtsvg` is present and the deploy tools (`linuxdeploy-plugin-qt`,
`windeployqt`, `macdeployqt` in `.github/workflows/release.yml`) bundle `plugins/imageformats`,
which then includes `libqsvg`. The test `QSKIP`s where no `svg` reader is installed.

## Rerun from a clean checkout of 263abef

Copy the file into `tests/` and add one line to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f040_svg_reads_local_file QInkCore)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f040_svg_reads_local_file
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f040_svg_reads_local_file
```

## Output at 263abef (wrong: both rows fail)

```
QINFO  : ...(xlink:href) "xlink:href" : the local file's pixels are in the opened document: true
QINFO  : ...(xlink:href) "xlink:href" : the local file's pixels are in the saved .qink the sender gets back: true
FAIL!  : ...(xlink:href) '!leakedIntoModel' returned FALSE. (the crafted SVG read /Pictures/private.png into the opened document)
QINFO  : ...(href (SVG 2)) "href" : the local file's pixels are in the opened document: true
QINFO  : ...(href (SVG 2)) "href" : the local file's pixels are in the saved .qink the sender gets back: true
FAIL!  : ...(href (SVG 2)) '!leakedIntoModel' returned FALSE. (the crafted SVG read /Pictures/private.png into the opened document)
Totals: 2 passed, 2 failed, 0 skipped, 0 blacklisted, 11ms
```

Expected after a fix (F-017's fix suffices): pictures in a document are read only as PNG/JPEG by
signature, so the SVG is never rendered, nothing is read from the disk, both rows pass (or QSKIP
where no svg plugin exists).

## Notes observed while verifying (not asserted by the test)

- A `file://` URL in the href was NOT followed by this Qt's qsvg plugin ("Could not create image
  from file:///..."); only a bare path worked. `http(s)://` was not reachable in this environment
  and was not tested; whether QtSvg fetches remote hrefs (an on-open network callout / SSRF) should
  be checked on a machine with network before 1.0.
- The same SVG path is a pixel bomb: `<svg width="8000" height="8000">` of 627 bytes decodes to a
  244 MiB picture (relates to F-021, F-016).
