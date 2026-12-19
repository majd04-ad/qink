# F-065: a document of empty elements takes five to seven times the memory QInk estimates for it

Reviewed commit 263abef932ac753fbeb21389aef1dc2c8160c7e4.

`tst_f065_memory_estimate.cpp` is a `Qt6::Test` case that links `QInkCore` only. For each row it
writes a gzip-compressed `.qink` whose XML is 10 MB of one short element repeated, opens it with
`Document::loadQInk` on a machine set to 8 GiB (`SizeLimit::setMachineMemoryForTests`), and
compares what `SizeLimit` estimated (`LoadProgress::measured->needed()`, 7 bytes for each byte of
XML) with the bytes the process allocated for the document (glibc's `mallinfo2`, before and after
the open, the document alive). It also counts how often the "very large, open anyway?" question
was asked.

## Run it

From a clean checkout, add to `tests/CMakeLists.txt`

    qink_add_test(tst_f065_memory_estimate QInkCore)

copy the file into `tests/`, then

    cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f065_memory_estimate
    QT_QPA_PLATFORM=offscreen build/bin/tst_f065_memory_estimate

Use a build without sanitizers (they add to every allocation) and glibc 2.33 or newer (the test
skips elsewhere). It takes about 20 seconds and 500 MB.

## Expected wrong output (`observed.log`, GCC Debug build, Qt 6.8.3, 2026-12-19)

    pictures with no data: <image/>   file 14684 bytes, XML 10000087 bytes; estimated 70 MB, taken 480 MB: 48.1 bytes for each byte of XML (the estimate: 7); asked 0 times
    texts with nothing: <text/>       file 14689 bytes, XML 10000091 bytes; estimated 70 MB, taken 330 MB: 33.0 bytes for each byte of XML
    pages: <page/>                    file 14656 bytes, XML 10000053 bytes; estimated 70 MB, taken 365 MB: 36.6 bytes for each byte of XML
    for comparison: strokes of one point   estimated 70 MB, taken 30 MB: 3.0 bytes for each byte of XML   (passes)
    Totals: 3 passed, 3 failed

## What follows for larger files (computed, not run: it would take the machine's memory)

`SizeLimit` asks past 1 GiB unpacked and stops past half the machine's memory *estimated*:

- on a machine with 8 GiB, XML up to 4 GiB / 7 = 613 MB is opened without a question; as
  `<image/>` repeated it takes 613 MB x 48 = 29 GB. The file is 0.9 MB (the XML packs 681:1);
- on a machine with 16 GiB or more, XML up to 1 GiB is opened without a question and takes
  about 50 GB; the file is 1.6 MB.
