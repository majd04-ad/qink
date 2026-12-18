# F-039: float-to-int overflow in the outline of a very wide stroke

`tst_f039_outline_cast.cpp` is a `Qt6::Test` case (core only; it fits `tests/tst_model.cpp`). It asks
for the outline of a stroke 1e18 wide. The test passes; the proof is the UndefinedBehaviorSanitizer
report, so it needs a build with Clang and `-fsanitize=undefined`.

## Rerun from a clean checkout of 263abef

Copy `tst_f039_outline_cast.cpp` into `tests/` and add to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f039_outline_cast QInkCore)
```

```bash
CXX=clang++ cmake -B build-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer" \
  -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"
cmake --build build-asan --target tst_f039_outline_cast
QT_QPA_PLATFORM=offscreen ./build-asan/bin/tst_f039_outline_cast
```

Run it as an ordinary user, not as root.

## Output at 263abef

```
PASS   : TestF039::initTestCase()
src/core/model/strokeoutline.cpp:57:51: runtime error: inf is outside the range of representable values of type 'int'
PASS   : TestF039::outlineOfAVeryWideStroke()
PASS   : TestF039::cleanupTestCase()
Totals: 3 passed, 0 failed, 0 skipped, 0 blacklisted, 3ms
```
