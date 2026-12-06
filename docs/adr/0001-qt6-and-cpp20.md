# 1. Port to Qt 6 and C++20

- Status: Accepted; the oldest Qt supported is 6.8 since ADR 0017
- Date: 2026-12-04

## Context

Upstream MrWriter was built with Qt 5.15 and C++14. Qt 5 is end of life, and
current Linux distributions ship Qt 6. The fork wants native Wayland support,
fractional HiDPI scaling and current tablet input APIs (`QPointingDevice`),
all of which are better in Qt 6.

## Decision

- Build only against Qt 6, with C++20 required.
- Support Qt 6.4 and newer: 6.4 is what Ubuntu 24.04 ships, and CI builds
  against it so the oldest supported version stays honest. macOS and Windows
  use Qt 6.8 LTS, with a macOS deployment target of 12.0.
- Port without changing behavior: replace removed and deprecated APIs with
  their Qt 6 equivalents (for example `QStringView`, `QPointingDevice`,
  `QEnterEvent`, `position()`/`globalPosition()`).
- Connect signals and slots with pointer-to-member syntax only, so that a
  wrong connection is a compile error instead of a runtime warning.

## Consequences

- Qt 5 builds are no longer possible.
- The port turned up a connection that had silently broken under Qt 6
  (the page size combo box). Pointer-to-member connections prevent this kind
  of breakage.
- Pointer-to-member connections respect access control, so slots that other
  classes connect to must be public.
