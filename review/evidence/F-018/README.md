# F-018: numbers in a file are not checked

`tst_f018_numbers.cpp` is a `Qt6::Test` case; its header comment says what it shows.

## Rerun from a clean checkout of 263abef

Copy the file into `tests/` and add to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f018_numbers QInkCore)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f018_numbers
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f018_numbers
```

## Output at 263abef (wrong)

```
QINFO  : TestF018::whatIsReadHasFiniteBounds(width inf) bounds as read: QRectF(-inf,-inf infxinf)
/home/user/qink/src/core/model/strokeoutline.cpp:57:51: runtime error: inf is outside the range of representable values of type 'int'
SUMMARY: UndefinedBehaviorSanitizer: undefined-behavior /home/user/qink/src/core/model/strokeoutline.cpp:57:51 
FAIL!  : TestF018::whatIsReadHasFiniteBounds(width inf) 'std::isfinite(bounds.x()) && std::isfinite(bounds.y()) && std::isfinite(bounds.width()) && std::isfinite(bounds.height())' returned FALSE. (an element with bounds that are not numbers is in the document)
QINFO  : TestF018::whatIsReadHasFiniteBounds(pressure nan) bounds as read: QRectF(-inf,-inf infxinf)
FAIL!  : TestF018::whatIsReadHasFiniteBounds(pressure nan) 'std::isfinite(bounds.x()) && std::isfinite(bounds.y()) && std::isfinite(bounds.width()) && std::isfinite(bounds.height())' returned FALSE. (an element with bounds that are not numbers is in the document)
QINFO  : TestF018::whatIsReadHasFiniteBounds(points nan and inf) bounds as read: QRectF(nan,nan nanxnan)
FAIL!  : TestF018::whatIsReadHasFiniteBounds(points nan and inf) 'std::isfinite(bounds.x()) && std::isfinite(bounds.y()) && std::isfinite(bounds.width()) && std::isfinite(bounds.height())' returned FALSE. (an element with bounds that are not numbers is in the document)
QINFO  : TestF018::whatIsReadHasFiniteBounds(points 1e308) bounds as read: QRectF(-1e+308,-2 infx1e+308)
/opt/mm/root/envs/qink/include/qt6/QtCore/qrect.h:237:14: runtime error: signed integer overflow: 2147483647 - -2147483648 cannot be represented in type 'int'
SUMMARY: UndefinedBehaviorSanitizer: undefined-behavior /opt/mm/root/envs/qink/include/qt6/QtCore/qrect.h:237:14 
/opt/mm/root/envs/qink/include/qt6/QtCore/qrect.h:240:14: runtime error: signed integer overflow: 2147483647 - -2 cannot be represented in type 'int'
SUMMARY: UndefinedBehaviorSanitizer: undefined-behavior /opt/mm/root/envs/qink/include/qt6/QtCore/qrect.h:240:14 
FAIL!  : TestF018::whatIsReadHasFiniteBounds(points 1e308) 'std::isfinite(bounds.x()) && std::isfinite(bounds.y()) && std::isfinite(bounds.width()) && std::isfinite(bounds.height())' returned FALSE. (an element with bounds that are not numbers is in the document)
QINFO  : TestF018::whatIsReadHasFiniteBounds(text matrix nan) bounds as read: QRectF(nan,nan nanxnan)
FAIL!  : TestF018::whatIsReadHasFiniteBounds(text matrix nan) 'std::isfinite(bounds.x()) && std::isfinite(bounds.y()) && std::isfinite(bounds.width()) && std::isfinite(bounds.height())' returned FALSE. (an element with bounds that are not numbers is in the document)
Totals: 2 passed, 5 failed, 0 skipped, 0 blacklisted, 30ms
```

The two `runtime error` blocks appear only in a build with `-fsanitize=undefined` (here: Clang 18, `-fsanitize=address,undefined`); the five FAIL lines appear in every build. Expected after a fix: every row passes (the element is left out, or its values are made usable, or the file is refused).
