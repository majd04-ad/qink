# 2. Plain CMake with system packages, and GitHub Actions for CI

- Status: Accepted; Linux CI builds with Qt 6.8 since ADR 0017
- Date: 2026-12-04

## Context

Upstream fetched Qt 5.15.2 and zlib through Conan (`qt/5.15.2@bincrafters`),
a recipe channel that no longer exists, and built on Travis CI and AppVeyor.
Neither service builds this repository any more.

## Decision

- Drop Conan. CMake finds Qt 6 and zlib with `find_package`, from the
  system or from an installed Qt.
- Run CI on GitHub Actions, building and testing on three platforms:
  - Linux: Ubuntu 24.04 with the distribution's Qt 6.4.
  - macOS 15 and Windows Server 2022: Qt 6.8 from
    `jurplel/install-qt-action`.
  - Windows has no system zlib, so it comes from the vcpkg that GitHub's
    Windows runners provide.
- Install with `GNUInstallDirs`, so that distribution packages can use
  `cmake --install` instead of copying files by hand.

## Consequences

- Building needs only CMake, a C++20 compiler, Qt 6 and zlib.
- Windows builds depend on vcpkg for zlib.
- No release artifacts (AppImage, DMG, installer) are produced yet. Packaging
  is left until the project is stable.
