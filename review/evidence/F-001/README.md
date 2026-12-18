# F-001: `failedSaveKeepsTheFile` replaces `/dev/full` when the tests run as root

**Do this only in a throwaway container or VM.** It damages `/dev` until the device node is made again.

```
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_fileformat
ls -l /dev/full                     # crw-rw-rw- 1 root root 1, 7 ...   (a character device)
sudo env QT_QPA_PLATFORM=offscreen build/bin/tst_fileformat failedSaveKeepsTheFile
ls -l /dev/full                     # -rw-rw-rw- 1 root root 3366 ...   (now a regular .qink file)
# repair:  sudo rm /dev/full && sudo mknod -m 666 /dev/full c 1 7
```

Observed on the review machine (Ubuntu 24.04 container, tests first run as root by mistake):

```
FAIL!  : TestFileFormat::failedSaveKeepsTheFile() '!doc.saveQInk(QStringLiteral("/dev/full"))' returned FALSE. ()
   Loc: [/home/user/qink/tests/tst_fileformat.cpp(1037)]

$ ls -la /dev/full
-rw-rw-rw- 1 root root 3366 Dec 18 14:20 /dev/full
```

After `mknod`, and run as an unprivileged user, the test passes and `/dev/full` stays a device.

Why: `Document::saveQInk` -> `writeFileSafely` (`src/core/formats/gzip.cpp:141`) uses `QSaveFile`,
which writes a temporary file beside the target and renames it over the target. An unprivileged
user cannot create a file in `/dev`, so `QSaveFile` falls back to writing `/dev/full` in place
(`setDirectWriteFallback(true)`) and the write fails with ENOSPC, as the test expects. Root can
create the temporary file in `/dev`, so the save succeeds and the rename replaces the device node.
