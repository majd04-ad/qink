#!/bin/bash
# SPDX-FileCopyrightText: 2026 Majd Abu Diab
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Builds poppler with its Qt 6 frontend (poppler-qt6) for CI and the release packages, the same way
# on Linux, macOS and Windows: a fixed release, checked against its SHA-256, as shared libraries
# (its own dependencies are shared ones on macOS and Windows anyway, and a static poppler's
# pkg-config file names Qt's libraries, which macOS has as frameworks), against the Qt CI installs (6.8, ADR 0017; give it in CMAKE_PREFIX_PATH), so that no other Qt is linked. Only
# what QInk needs to draw PDF pages: no glib, cpp or Qt 5 frontends, no command line tools, no
# network, signatures or font subsetting. Boost's headers make its drawing quicker. JPEG 2000 pictures (openjpeg, for scanned PDFs) and
# colour profiles (lcms2) are drawn. boost, freetype, libjpeg, libpng, openjpeg, lcms2, zlib and
# fontconfig (not on Windows) come from the system, Homebrew or vcpkg. The packages carry its
# libraries (<prefix>/lib, or <prefix>/bin on Windows) and its licence, installed here as <prefix>/share/licenses/poppler/COPYING.
#
# Usage: build-poppler.sh <prefix> [extra CMake arguments...]
#
# To move to a newer poppler: change POPPLER_VERSION, download the release and its .sig from the
# URL below, check the signature (gpg --verify; Albert Astals Cid's key
# CA262C6C83DE4D2FB28A332A3A6A4DB839EAA6D7, the one Arch's poppler PKGBUILD trusts), and put its
# `sha256sum` in POPPLER_SHA256.
set -euo pipefail

POPPLER_VERSION=26.11.0
POPPLER_SHA256=41c32680160addf5a8dd7a830e4869c01e9f6bee1abb91e44fabd1ba9d7828fb

prefix=$1
shift
work=$(mktemp -d)
# Windows may still hold the build folder for a moment: a folder left in the temp folder is no failure.
trap 'rm -rf "$work" 2> /dev/null || true' EXIT

archive="$work/poppler-$POPPLER_VERSION.tar.xz"
curl -fsSL -o "$archive" "https://poppler.freedesktop.org/poppler-$POPPLER_VERSION.tar.xz"
# sha256sum on Linux and in Git's bash on Windows; shasum on macOS.
if command -v sha256sum > /dev/null; then
  echo "$POPPLER_SHA256  $archive" | sha256sum -c -
else
  echo "$POPPLER_SHA256  $archive" | shasum -a 256 -c -
fi
# CMake unpacks .tar.xz itself, also on Windows, where Git's tar may lack xz.
(cd "$work" && cmake -E tar xf "$archive")
source="$work/poppler-$POPPLER_VERSION"

cmake -S "$source" -B "$work/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" \
  -DBUILD_SHARED_LIBS=ON -DCMAKE_INSTALL_RPATH="$prefix/lib" \
  -DENABLE_QT6=ON -DENABLE_QT5=OFF -DENABLE_GLIB=OFF -DENABLE_GOBJECT_INTROSPECTION=OFF -DENABLE_CPP=OFF \
  -DENABLE_UTILS=OFF -DENABLE_LIBCURL=OFF -DENABLE_NSS3=OFF -DENABLE_GPGME=OFF -DENABLE_BOOST=ON \
  -DENABLE_LIBTIFF=OFF -DENABLE_BROTLI=OFF -DENABLE_HARFBUZZ=OFF \
  -DENABLE_LIBOPENJPEG=ON -DENABLE_LCMS=ON -DENABLE_LIBJPEG=ON \
  -DBUILD_GTK_TESTS=OFF -DBUILD_QT5_TESTS=OFF -DBUILD_QT6_TESTS=OFF -DBUILD_CPP_TESTS=OFF -DBUILD_MANUAL_TESTS=OFF \
  -DRUN_GPERF_IF_PRESENT=OFF \
  "$@"
cmake --build "$work/build" --config Release --parallel
cmake --install "$work/build" --config Release
mkdir -p "$prefix/share/licenses/poppler"
cp "$source/COPYING" "$source/COPYING3" "$prefix/share/licenses/poppler/"
