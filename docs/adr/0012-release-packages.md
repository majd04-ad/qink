# 12. Release packages: AppImage, source tarball, Windows zip, macOS disk image

- Status: Accepted; the systems the packages run on changed with ADR 0034
  (Ubuntu 24.04, macOS 15 on Apple silicon), CI builds with Qt 6.8 only since
  ADR 0017, Windows has an installer beside the zip since ADR 0054
- Date: 2026-12-05

## Context

Until now QInk had to be built from source. The beta needs downloads for
Linux, Windows and macOS, made the same way for every release.

On Windows and macOS there is little to choose: a folder with the program and
the Qt libraries it needs, as `windeployqt` and `macdeployqt` make them. On
Linux there are many formats. Distributions package from source, and users
of other distributions need one download that runs on most of them.

## Decision

`.github/workflows/release.yml` builds, on GitHub Actions:

- **A source tarball** made with `git archive`, for distributions. GitHub's
  automatic archives were not used, because GitHub does not promise to keep
  their checksums.
- **A Linux AppImage**, built on Ubuntu 24.04 (22.04 until poppler was added,
  ADR 0034; an AppImage runs on systems with its glibc or newer) with Qt 6.8
  from the Qt installer, since Ubuntu's own Qt is too old. linuxdeploy and its Qt plugin bundle the
  libraries and Qt's plugins, with Qt's Wayland platform plugin added to the
  default X11 one: without it QInk would run through XWayland, losing what
  Wayland gives it (fractional scaling, popups placed by the compositor).
- **A Windows zip** of a folder with `QInk.exe`, the compiler's runtime
  (installed by CMake's `InstallRequiredSystemLibraries`) and Qt (from
  `windeployqt`), with the DLLs of vcpkg's libraries (ADR 0034). Not an
  installer.
- **A macOS disk image** of an application for Apple silicon and macOS 15 or
  newer, signed ad hoc. (Until ADR 0034 it ran on Intel Macs and macOS 12
  too: the libraries poppler needs come from Homebrew, which has them for the
  runner's own system only.) Others build QInk from source.

Each package is started once with `--version`, which creates the
application: the AppImage under a headless Wayland compositor and under X11.
Qt loads its other plugins only when it needs them, so the workflow also fails
if one QInk needs is not in the package.

Each package holds, in its folder of licences, those of QInk, of Qt and of the
icons compiled in, with `NOTICE.txt`, which names whose work is in it and where
the sources are, and those of the libraries bundled; the workflow fails without
them. The AppImage sets Qt's portal theme, unless the user chose one, so that
file dialogs are the desktop's own: the desktop's Qt theme is not in it.

A version tag (`v0.1.0`, `v0.1.0-beta.1`) must match `src/version.h`, and puts
the packages with `SHA256SUMS` in a draft GitHub release whose notes are the
tag's message, which it must have. The release is made only if the tests of that
commit pass on every system. A version with a label is marked as a pre-release.

## Consequences

- Neither the Windows nor the macOS package is signed with a developer
  certificate: Windows SmartScreen warns, and macOS opens QInk only after the
  user allows it in System Settings. The README says how. Signing would need
  paid certificates.
- What builds the packages is pinned: GitHub's actions to commits, Qt to 6.8.3,
  linuxdeploy to releases checked against their SHA-256, as libzip, poppler and
  qpdf are. (Until 0.4.0-beta.1 linuxdeploy came from its continuous builds.) A
  newer one is a change to the workflow. The libraries of Ubuntu, vcpkg and
  Homebrew are those of the day; `licenses/versions.txt` in each package names
  them.
- The packages and CI use the same Qt, 6.8 (ADR 0017).
- Releases are published by hand after checking the draft.
