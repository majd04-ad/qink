# 8. Rename to QInk, with its own file extension

- Status: Accepted; the PKGBUILD it speaks of is not in the repository
- Date: 2026-12-05

## Context

This project began as a fork that modernizes MrWriter by Thomas Leitz. It has
changed enough to be released under its own name, which also keeps it apart
from upstream MrWriter for users and packagers. A name reaches into the
binary, the desktop entry, the Wayland app ID, the settings folder, the file
extension and the root element of saved documents, so all of them change at
once, before the first beta release and before packaging.

## Decision

- The application is called **QInk**. Its app ID is
  `io.github.majd04_ad.QInk` (reverse DNS of the GitHub account, whose hyphen
  becomes an underscore as the freedesktop rules ask). It names the desktop
  entry, the Wayland app ID, the installed icon and the MIME package. macOS
  bundle IDs do not allow underscores, so the bundle uses
  `io.github.majd04-ad.QInk`.
- The binary is `qink` on Linux, and `QInk.app` and `QInk.exe` on macOS and
  Windows.
- Every internal name changes too: the namespace `QInk`, the `QInkCore` and
  `QInkApp` libraries, `QInkDoc`, the `qink.*` logging categories. Copyright
  and SPDX lines, and earlier ADRs, keep MrWriter's name.
- QInk's own format keeps its content and is saved as `.qink`, with the root
  element `QInk` and `docversion` 2. Files with the root element `MrWriter`
  (`docversion` 0 or 1, usually `.moj`) still open; saving one writes a
  `.qink` file next to it and leaves the old file as it is. A shared-mime-info
  package defines `application/x-qink` for `.qink` and `.moj`.
- Settings move to `QInk.conf` in QInk's configuration folder. On first start
  QInk takes over this project's earlier `MrWriter.conf`, or else upstream
  MrWriter's settings, and removes the old file.
- The app icon is `artwork/sources/qink.svg`; every platform's icon file
  is rendered from it by `artwork/sources/make_app_icons.py`.

## Consequences

- Existing documents and settings carry over without the user doing
  anything, but a `.qink` file does not open in MrWriter: upstream reads only
  the root element `MrWriter`.
- Old `.moj` files stay where they are after saving, so a folder can hold both
  a `.moj` and a `.qink` copy of a document.
- The GitHub repository has to be renamed to `qink` before the new links
  (README, About dialog, saved documents' title) work; GitHub redirects the
  old ones.
- The PKGBUILD and any other packaging must use the new binary, desktop entry
  and icon names.
