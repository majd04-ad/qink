#!/bin/bash
# SPDX-FileCopyrightText: 2026 Majd Abu Diab
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Builds qpdf for CI and the release packages, the same way on Linux, macOS and Windows: a fixed
# release, checked against its SHA-256, static, with qpdf's own (native) cryptography, on the zlib
# and libjpeg the system, Homebrew or vcpkg provides. QInk links it into its binary to write PDFs
# with notes over the original pages; the packages carry its licence, installed here as
# <prefix>/share/licenses/qpdf/.
#
# Usage: build-qpdf.sh <prefix> [extra CMake arguments...]
#
# To move to a newer qpdf: change QPDF_VERSION, download the new release from the URL below, and
# put its `sha256sum` in QPDF_SHA256, checked against the one Arch's qpdf package has
# (gitlab.archlinux.org/archlinux/packaging/packages/qpdf, PKGBUILD).
set -euo pipefail

QPDF_VERSION=12.4.3
QPDF_SHA256=c65364f01a47bdbbe3347288fcb47974138192b780827ef815fc677429733563

prefix=$1
shift
work=$(mktemp -d)
# Windows may still hold the build folder for a moment: a folder left in the temp folder is no failure.
trap 'rm -rf "$work" 2> /dev/null || true' EXIT

archive="$work/qpdf-$QPDF_VERSION.tar.gz"
curl -fsSL -o "$archive" "https://github.com/qpdf/qpdf/releases/download/v$QPDF_VERSION/qpdf-$QPDF_VERSION.tar.gz"
# sha256sum on Linux and in Git's bash on Windows; shasum on macOS.
if command -v sha256sum > /dev/null; then
  echo "$QPDF_SHA256  $archive" | sha256sum -c -
else
  echo "$QPDF_SHA256  $archive" | shasum -a 256 -c -
fi
(cd "$work" && cmake -E tar xf "$archive")
source="$work/qpdf-$QPDF_VERSION"

cmake -S "$source" -B "$work/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" \
  -DBUILD_SHARED_LIBS=OFF -DBUILD_STATIC_LIBS=ON \
  -DREQUIRE_CRYPTO_NATIVE=ON -DUSE_IMPLICIT_CRYPTO=OFF \
  -DBUILD_DOC=OFF -DINSTALL_EXAMPLES=OFF -DINSTALL_MANUAL=OFF -DINSTALL_CMAKE_PACKAGE=ON \
  -DQPDF_BUILD_TESTS=OFF -DBUILD_TESTING=OFF \
  "$@"
cmake --build "$work/build" --config Release --parallel --target libqpdf
cmake --install "$work/build" --config Release --component lib
cmake --install "$work/build" --config Release --component dev
mkdir -p "$prefix/share/licenses/qpdf"
cp "$source/LICENSE.txt" "$source/NOTICE.md" "$prefix/share/licenses/qpdf/"
