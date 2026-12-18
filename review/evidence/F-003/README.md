# F-003: three tests fail when the suite is run as root

```
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build
sudo env QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure -R 'tst_fileformat|tst_settings'
```

(Only in a throwaway container: the first of the three also damages `/dev/full`, see F-001.)

Output on the review machine, as root: `ctest-as-root-tst_fileformat.log`, `ctest-as-root-tst_settings.log`
(2 of 176 fail in tst_fileformat, 1 of 22 in tst_settings). As an unprivileged user all 15 ctest
entries pass.
