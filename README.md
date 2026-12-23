<p align="center"><img src="artwork/sources/qink.svg" alt="QInk's icon" width="128"></p>

# QInk

[![Build Status](https://github.com/majd04-ad/qink/actions/workflows/build.yml/badge.svg)](https://github.com/majd04-ad/qink/actions/workflows/build.yml)

> **QInk is based on [MrWriter](https://github.com/unruhschuh/MrWriter) by Thomas Leitz.** It began
> as a fork to modernize MrWriter and was renamed QInk.
>
> **QInk is beta software:** expect bugs, and keep backups of your documents.

## About

Note-taking and blackboard replacement application. Inspired by Xournal. Written in C++/Qt for Linux / Windows / Mac.

QInk saves its documents as `.qink` files. It opens `.moj` files saved by MrWriter, imports Xournal++
(`.xopp`) and Xournal (`.xoj`) files, and exports Xournal++ files.

## Download

Releases on the [Releases page](https://github.com/majd04-ad/qink/releases) come with packages:

* **Linux**: `QInk-<version>-x86_64.AppImage`, for distributions as old as Ubuntu 24.04. Make it
  executable and run it: `chmod +x QInk-*.AppImage && ./QInk-*.AppImage`. It runs on Wayland and
  X11. AppImages need FUSE 2 (`libfuse2` on Debian and Ubuntu, `fuse2` on Arch Linux).
* **Windows** 10 or newer, 64-bit: `QInk-<version>-windows-x64.zip`. Unpack it anywhere and run
  `QInk.exe` in the `QInk` folder. QInk is not signed, so Windows may warn that it protected your
  PC: choose *More info*, then *Run anyway*.
* **macOS** 15 or newer, on Apple silicon Macs: `QInk-<version>-macOS.dmg`. Open it and
  drag QInk to Applications. QInk is not signed with an Apple developer ID, so macOS will not open
  it at first: open it once, then choose *Open Anyway* in *System Settings > Privacy & Security*.
* **Source**: `qink-<version>.tar.gz`, for building QInk yourself or packaging it.

`SHA256SUMS` lists the checksum of each file, to check a download with
`sha256sum --check --ignore-missing SHA256SUMS`.

## Build

### Requirements

* CMake 3.16 or newer
* A C++20 compiler (GCC, Clang, Apple Clang or MSVC 2022)
* Qt 6.8 or newer:
  * Qt Base, for the Core, Gui and Widgets modules, and Test for the tests
  * Qt SVG, a module of its own, for the icons
* zlib
* libzip, for `.qink` files, which are ZIP archives
* poppler with its Qt 6 frontend (poppler-qt6), to read and draw PDFs
* qpdf, to export PDFs with notes over their pages

Get the sources:

```sh
git clone https://github.com/majd04-ad/qink.git
cd qink
```

### Linux

Install the dependencies, for example:

* Arch Linux: `sudo pacman -S --needed base-devel cmake ninja qt6-base qt6-svg zlib libzip poppler-qt6 qpdf`
* Debian 13 or newer, Ubuntu 25.04 or newer: `sudo apt install build-essential cmake ninja-build pkgconf qt6-base-dev qt6-svg-dev libgl-dev zlib1g-dev libzip-dev libpoppler-qt6-dev libqpdf-dev`

Debian 12 and Ubuntu 24.04 ship Qt 6.4, which is too old: install Qt 6.8 or newer with the
[Qt online installer](https://www.qt.io/download-qt-installer) and pass its path to CMake as on macOS.

Then build and run:

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/bin/qink
```

### macOS

Install Qt 6.8 or newer with the [Qt online installer](https://www.qt.io/download-qt-installer) or with Homebrew (`brew install qt cmake ninja`); both come with Qt SVG. Install libzip and qpdf with Homebrew (`brew install libzip qpdf`). poppler-qt6 must be built against that Qt: `.github/scripts/build-poppler.sh <prefix> -DCMAKE_PREFIX_PATH="<Qt path>;$(brew --prefix)"` builds it as CI does, on what `brew install pkgconf freetype fontconfig jpeg-turbo libpng openjpeg little-cms2 boost` installs; add `<prefix>/lib/pkgconfig` to `PKG_CONFIG_PATH`. Where a library is not found while linking (`-ljpeg`), `export LIBRARY_PATH="$(brew --prefix)/lib"`. The app runs on macOS 15 or newer; on an older macOS give CMake its version, as in `-DCMAKE_OSX_DEPLOYMENT_TARGET=14.0`. Then:

```sh
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=/path/to/Qt/6.x.y/macos
cmake --build build
open build/bin/QInk.app
```

With Homebrew's Qt, use `-DCMAKE_PREFIX_PATH="$(brew --prefix qt)"`.

### Windows

Install Qt 6.8 or newer for MSVC 2022 (64-bit) with the [Qt online installer](https://www.qt.io/download-qt-installer) (it comes with Qt SVG), and zlib and libzip with [vcpkg](https://vcpkg.io) (`vcpkg install zlib:x64-windows libzip:x64-windows`).
poppler-qt6 and qpdf are built as CI builds them (`.github/workflows/build.yml`, job `windows`): with the
libraries `vcpkg install freetype libjpeg-turbo libpng openjpeg lcms boost-container pkgconf --triplet x64-windows`
installs, `.github/scripts/build-poppler.sh` and `.github/scripts/build-qpdf.sh` (in Git Bash) put them in
folders to add to `CMAKE_PREFIX_PATH` (qpdf) and `PKG_CONFIG_PATH` (poppler's `lib/pkgconfig`).
vcpkg's `lib` folder goes into `LIB`, for the libraries qpdf names without one.
Then, in a Developer PowerShell for Visual Studio 2022:

```powershell
cmake -B build -DCMAKE_PREFIX_PATH=C:\Qt\6.x.y\msvc2022_64 -DCMAKE_TOOLCHAIN_FILE=C:\path\to\vcpkg\scripts\buildsystems\vcpkg.cmake
cmake --build build --config Release
build\bin\Release\QInk.exe
```

### Packages

`.github/workflows/release.yml` builds the packages listed under [Download](#download) on GitHub
Actions, and for a version tag puts them into a draft release. [docs/releasing.md](docs/releasing.md)
says how a release is made.

To package QInk for a distribution, build the source tarball as above and install it with
`cmake --install build` (`DESTDIR` and `CMAKE_INSTALL_PREFIX` are honored). It installs the
`qink` binary, a desktop entry, AppStream metainfo, the file types and icons, all named after the
app ID `io.github.majd04_ad.QInk`, and the licences, in `share/licenses/qink`. At run time QInk needs Qt Base 6.8 or newer, Qt SVG, zlib, libzip, poppler-qt6 and qpdf.
`-DBUILD_TESTING=OFF` skips the tests, which otherwise need Qt Test.

### Tests

```sh
ctest --test-dir build --output-on-failure
```

With the Visual Studio generator, add `-C Release`.

### Debug output

Debug builds can print what QInk does, by category: `qink.document`, `qink.elements`,
`qink.input` and `qink.ui`. It is off by default; turn it on with `QT_LOGGING_RULES`:

```sh
QT_LOGGING_RULES="qink.*.debug=true" ./build/bin/qink
```

Messages go to the terminal only when QInk runs in one. Started another way, for example from
the application menu, it logs to the systemd journal on Linux (`journalctl --user -t qink`);
`QT_FORCE_STDERR_LOGGING=1` sends them to standard error instead.

## License

QInk is free software under the GNU General Public License, version 3 or later ([LICENSE](LICENSE)).
[NOTICE.txt](NOTICE.txt) names what QInk and its packages contain of others, and under which licences.

## Continuous integration

Every push and pull request is built and tested on Linux, macOS and Windows by GitHub Actions (`.github/workflows/build.yml`). Version tags build the release packages (`.github/workflows/release.yml`).
