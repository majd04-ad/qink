# 54. A Windows installer beside the zip

- Status: Accepted
- Date: 2026-12-25
- Amends: ADR 0012 (the Windows package was a zip only)

## Context

The Windows zip has to be unpacked to a folder the user finds for it. QInk is
then not in the Start menu, `.qink` files open in nothing, and a newer QInk is
one more folder. On Linux and macOS the package or the system sees to all that.

## Decision

**An installer made with Inno Setup** (`artwork/windows/QInk.iss`), from the
same folder as the zip, which stays. NSIS and WiX were the alternatives: the
first needs more script for the same, the second makes an MSI, which is worth
its work for companies that deploy programs. Inno Setup is the one GitHub's
Windows runner has, as vcpkg is.

- **For the user alone, unless they choose everybody.** That needs no
  administrator.
- **It puts QInk in the Start menu, and `.qink` and `.moj` files open in it.**
  PDFs, `.xopp` and `.xoj` files only offer it in Open With, as on Linux: what
  opens them stays. An icon on the desktop is offered, not ticked.
- **A newer version installs over the older one**, found by an `AppId` that
  never changes.
- **It never closes QInk.** Windows can close the programs in an installer's
  way, but QInk would not be asked about unsaved work. While QInk runs, it
  says so and waits; installing silently, it gives up.
- **Uninstalling leaves the user's files**: settings, copies of unsaved work and
  kept drawings.

The release workflow installs, updates and uninstalls QInk with it, both for one
user and for everybody (`.github/scripts/check-installer.ps1`).

## Consequences

- It is not signed, so SmartScreen warns as it does for the zip.
- Whoever installed QInk for themselves and then for everybody has two.
- A file that a newer version no longer has stays in the folder until QInk is
  uninstalled.
