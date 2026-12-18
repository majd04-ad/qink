# Tools used in the review

Reviewed commit: `263abef932ac753fbeb21389aef1dc2c8160c7e4`. Machine: Ubuntu 24.04.5 (x86-64, 4 cores, 15 GB).

_In progress; filled in as tools are run._

## Build environment

- The distribution's Qt is 6.4.2, older than the 6.8 QInk needs. `aqtinstall` could not be used:
  this machine's network does not allow `download.qt.io`. Qt **6.8.3** was installed from
  conda-forge instead (`qt6-main=6.8.3`, with micromamba 2.10.0), together with the image and font
  libraries poppler needs (freetype, fontconfig, libjpeg-turbo, libpng, openjpeg, lcms2, boost headers, zlib).
- **libzip 1.11.4** and **qpdf 12.4.3** were built by the project's own CI scripts
  (`.github/scripts/build-libzip.sh`, `build-qpdf.sh`), unchanged.
- **poppler 26.11.0** was built with the flags of `.github/scripts/build-poppler.sh` from the same
  release tarball (SHA-256 `41c32680…7828fb`, as the script checks). `poppler.freedesktop.org` is not
  reachable from here, so the tarball came from `tarballs.nixos.org` (addressed by that SHA-256).
- Compilers: GCC 13.3.0 (plain Debug build, as CI's Linux job uses), Clang 18.1.3 (sanitizer and fuzzer builds).
