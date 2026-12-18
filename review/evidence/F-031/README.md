# F-031: Xournal++ dashes change through QInk

`tst_f031_xopp_dash.cpp` is a `Qt6::Test` case that states what should hold; it fails at the reviewed commit.

A `.xopp` with strokes of width 2 and `style="dash"`, `style="dot"` and `style="cust: 6 3"` is imported and exported again. Fits `tst_xopp`.

## Rerun from a clean checkout of 263abef

Copy the file into `tests/` and add one line to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f031_xopp_dash QInkCore)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f031_xopp_dash
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f031_xopp_dash
```

(The test functions can also be pasted into the `tst_*` file named above; the helpers at the top
of the file are those of `tests/tst_commands.cpp` or trivial.)

## Output at 263abef (wrong: `dash` is exported as `cust: 12 6` and `dot` as `cust: 1 6`, while `cust: 6 3` is exported as `dash`)

Run here against the Clang AddressSanitizer + UBSan build of 263abef (no sanitizer report; the failures are plain test failures).

```
QINFO  : TestF031::xournalppDashStaysDashThroughQInk() patterns in QInk (in pen widths): QList(6, 3) QList(0.5, 3) QList(3, 1.5)
QINFO  : TestF031::xournalppDashStaysDashThroughQInk() exported: <layer><stroke tool="pen" color="#000000ff" width="2" capStyle="round" style="cust: 12 6">10 20 100 20</stroke><stroke tool="pen" color="#000000ff" width="2" capStyle="round" style="cust: 1 6">10 30 100 30</stroke><stroke tool="pen" color="#000000ff" width="2" capStyle="round" style="dash">10 40 100 40</stroke></layer></page></xournal>
FAIL!  : TestF031::xournalppDashStaysDashThroughQInk() '!xml.contains("cust: 12 6")' returned FALSE. (a stroke that was style="dash" in Xournal++ comes back with dashes twice as long)
   Loc: [tst_f031_xopp_dash.cpp(77)]
Totals: 2 passed, 1 failed, 0 skipped, 0 blacklisted, 19ms
```

Expected after a fix: `dash` and `dot` come back as they were.
