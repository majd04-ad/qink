# F-002: six warnings when the tests are compiled with Clang

```
CC=clang CXX=clang++ cmake -B build-clang -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build-clang 2>&1 | grep -A4 'warning:'
```

Clang 18.1.3 output (the project's own flags, `-Wall -Wextra -Wpedantic`) is in
`clang-18-warnings.log`: 6 warnings, all in `tests/`. GCC 13.3 gives none.
