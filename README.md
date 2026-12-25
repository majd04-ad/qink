<p align="center"><img src="artwork/sources/qink.svg" alt="QInk's icon" width="128"></p>

<h1 align="center">QInk</h1>

<p align="center">A notebook and blackboard for your pen, on Linux, Windows and macOS.</p>

<p align="center">
<a href="https://github.com/majd04-ad/qink/actions/workflows/build.yml"><img src="https://github.com/majd04-ad/qink/actions/workflows/build.yml/badge.svg" alt="Build status"></a>
</p>

Write and draw with a drawing tablet, a tablet computer or an interactive screen; a mouse and your
fingers work too. Take notes in a lecture, write on a PDF, or teach on a screen instead of a blackboard.

<p align="center"><img src="docs/screenshots/notes.png" alt="QInk's window with a handwritten page about projectile motion: formulas on the left, a colored drawing of the flight on the right"></p>

> **QInk is beta software:** expect bugs, and keep backups of your documents.

[Download](#download) · [User manual](docs/QInkDoc.md) · [Report a bug](https://github.com/majd04-ad/qink/issues) · [Build it yourself](#build)

## What it does

* **Pen:** lines follow the pen's pressure, or keep one width if you turn that off. You choose what
  the pen's buttons and its eraser end do, and holding the pen still opens a quick menu where you write.
* **Tools:** highlighter, two erasers, text, pictures, and shapes from lines and arrows to polygons and
  axes. A ruler on the page guides straight lines.
* **Editing:** select with a lasso or a rectangle, then move, turn, resize or recolor. The Side Panel
  keeps drawings you use again and again.
* **Paper:** plain, ruled, graph, dotted, isometric or music staves, set for each page.
* **PDFs:** write on them, and export your notes as PDF. The original pages keep their text and links.
* **Touch:** scroll with one finger, zoom with two. While the pen is near the screen, a resting hand
  does nothing.
* **Unsaved work:** QInk keeps a copy of it, and offers it at the next start after a crash or a power cut.

The [manual](docs/QInkDoc.md) explains all of it and lists every keyboard shortcut. It is also in QInk,
in the **Help** menu.

## Files

| Format | Open | Write |
|:--|:--|:--|
| QInk, `.qink` | yes | yes |
| PDF | yes, to write on | yes, as an export |
| Xournal++, `.xopp` | yes, as an import | yes, as an export |
| Xournal, `.xoj` | yes, as an import | no |
| MrWriter, `.moj` | yes | no, saved as `.qink` |

Xournal++ and QInk do not have all the same features. When an import or export cannot keep something,
QInk says what. The `.qink` format is described in [docs/file-format.md](docs/file-format.md).

## Download

Get QInk from the [Releases page](https://github.com/majd04-ad/qink/releases).

| System | File | To start it |
|:--|:--|:--|
| **Linux**, x86-64, as recent as Ubuntu 24.04 or newer | `QInk-<version>-x86_64.AppImage` | `chmod +x QInk-*.AppImage`, then run it |
| **Windows** 10 (1809) or newer, 64-bit | `QInk-<version>-setup.exe` | Run it, then start QInk from the Start menu |
| **Windows**, without installing | `QInk-<version>-windows-x64.zip` | Unpack it, then run `QInk.exe` in the `QInk` folder |
| **macOS** 15 or newer, Apple silicon | `QInk-<version>-macOS.dmg` | Open it, then drag QInk to Applications |

**QInk is not signed yet, so Windows and macOS warn you the first time:**

* **Windows:** choose *More info*, then *Run anyway*.
* **macOS:** open QInk once, then choose *Open Anyway* in *System Settings > Privacy & Security*.

**On Linux**, QInk runs on Wayland and X11. AppImages need FUSE 2: `libfuse2` on Debian (`libfuse2t64` on
newer releases and on Ubuntu 24.04), `fuse2` on Arch Linux.

To check your download, put `SHA256SUMS` from the same release beside it and run
`sha256sum --check --ignore-missing SHA256SUMS`.

## Build

You need:

* CMake 3.16 or newer, and a C++20 compiler (GCC, Clang, Apple Clang or MSVC 2022)
* Qt 6.8 or newer: Qt Base and Qt SVG
* zlib and libzip
* poppler with its Qt 6 frontend (poppler-qt6), and qpdf, for PDFs

Get the source:

```sh
git clone https://github.com/majd04-ad/qink.git
cd qink
```

### Linux

1. Install what QInk needs.

   Arch Linux:

   ```sh
   sudo pacman -S --needed base-devel cmake ninja qt6-base qt6-svg zlib libzip poppler-qt6 qpdf
   ```

   Debian 13, Ubuntu 25.04, or newer:

   ```sh
   sudo apt install build-essential cmake ninja-build pkgconf qt6-base-dev qt6-svg-dev libgl-dev zlib1g-dev libzip-dev libpoppler-qt6-dev libqpdf-dev
   ```

2. Build and run:

   ```sh
   cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
   cmake --build build
   ./build/bin/qink
   ```

Debian 12 and Ubuntu 24.04 have Qt 6.4, which is too old. Install a newer one with the
[Qt online installer](https://www.qt.io/download-qt-installer) and add
`-DCMAKE_PREFIX_PATH=/path/to/Qt/6.x.y/gcc_64`. poppler-qt6 must be built against that Qt too:
`.github/scripts/build-poppler.sh` does it, as on macOS below.

### macOS

1. Install Qt and the libraries with [Homebrew](https://brew.sh):

   ```sh
   brew install qt cmake ninja libzip qpdf pkgconf freetype fontconfig jpeg-turbo libpng openjpeg little-cms2 boost
   ```

2. Build poppler-qt6 against that Qt, into a folder of your choice:

   ```sh
   .github/scripts/build-poppler.sh "$HOME/qink-poppler" -DCMAKE_PREFIX_PATH="$(brew --prefix qt);$(brew --prefix)"
   export PKG_CONFIG_PATH="$HOME/qink-poppler/lib/pkgconfig:$PKG_CONFIG_PATH"
   ```

3. Build and run:

   ```sh
   cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
   cmake --build build
   open build/bin/QInk.app
   ```

* **Qt from the [Qt online installer](https://www.qt.io/download-qt-installer):** leave out `qt` in step 1
  and give its path, such as `/path/to/Qt/6.x.y/macos`, instead of `$(brew --prefix qt)`.
* **A library is not found while linking** (`-ljpeg`): `export LIBRARY_PATH="$(brew --prefix)/lib"`.
* **macOS older than 15:** add its version, as in `-DCMAKE_OSX_DEPLOYMENT_TARGET=14.0`.

### Windows

1. Install Qt 6.8 or newer for MSVC 2022 (64-bit) with the
   [Qt online installer](https://www.qt.io/download-qt-installer), and the libraries with
   [vcpkg](https://vcpkg.io):

   ```powershell
   vcpkg install zlib libzip freetype libjpeg-turbo libpng openjpeg lcms boost-container pkgconf --triplet x64-windows
   ```

2. In Git Bash, build poppler-qt6 and qpdf with `.github/scripts/build-poppler.sh` and
   `.github/scripts/build-qpdf.sh`. The `windows` job in `.github/workflows/build.yml` has the exact commands.
3. Add qpdf's folder to `CMAKE_PREFIX_PATH`, poppler's and vcpkg's `lib/pkgconfig` to
   `PKG_CONFIG_PATH`, and vcpkg's `lib` to `LIB`. vcpkg's folders are in `installed\x64-windows`. To run QInk, the DLLs of Qt, poppler and vcpkg must be on the `PATH`.
4. In a Developer PowerShell for Visual Studio 2022:

   ```powershell
   cmake -B build -DCMAKE_PREFIX_PATH="C:\Qt\6.x.y\msvc2022_64;C:\path\to\qpdf" -DCMAKE_TOOLCHAIN_FILE=C:\path\to\vcpkg\scripts\buildsystems\vcpkg.cmake -DPKG_CONFIG_EXECUTABLE=C:\path\to\vcpkg\installed\x64-windows\tools\pkgconf\pkgconf.exe
   cmake --build build --config Release
   build\bin\Release\QInk.exe
   ```

### Tests

```sh
ctest --test-dir build --output-on-failure
```

With the Visual Studio generator, add `-C Release`. The tests need Qt Test;
`-DBUILD_TESTING=OFF` leaves them out.

### Debug output

Debug builds can print what QInk does, by category: `qink.document`, `qink.elements`, `qink.input` and
`qink.ui`. It is off until you turn it on:

```sh
QT_LOGGING_RULES="qink.*.debug=true" ./build/bin/qink
```

Started outside a terminal on Linux, QInk logs to the systemd journal (`journalctl --user -t qink`).
`QT_FORCE_STDERR_LOGGING=1` sends the messages to standard error instead.

## Package QInk for a distribution

Build the release's source tarball, `qink-<version>.tar.gz`, as above, then run `cmake --install build`.
`DESTDIR` and `CMAKE_INSTALL_PREFIX` are honored.

* **It installs** the `qink` binary, a desktop entry, AppStream metainfo, file types and icons, all named
  after the app ID `io.github.majd04_ad.QInk`, and the licenses in `share/licenses/qink`.
* **It needs at run time** Qt Base 6.8 or newer, Qt SVG, zlib, libzip, poppler-qt6 and qpdf.

## Take part

Report bugs and suggest features in the [issues](https://github.com/majd04-ad/qink/issues). For a bug, say
which system and QInk version you have (**Help › About**) and which pen or tablet.

GitHub Actions builds and tests every push and pull request on Linux, macOS and Windows. The reasons
behind larger decisions are in [docs/adr](docs/adr), and [docs/releasing.md](docs/releasing.md) says how a
release is made.

## Origin and license

QInk is based on [MrWriter](https://github.com/unruhschuh/MrWriter) by Thomas Leitz. It began as a fork to
modernize MrWriter, which was inspired by Xournal.

It is free software under the GNU General Public License, version 3 or later ([LICENSE](LICENSE)).
[NOTICE.txt](NOTICE.txt) names the work of others that QInk and its packages contain, and its licenses.
