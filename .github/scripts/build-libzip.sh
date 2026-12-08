#!/bin/bash
# SPDX-FileCopyrightText: 2026 Majd Abu Diab
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Builds libzip for CI and the release packages, the same way on Linux, macOS and Windows
# (ADR 0031): a fixed release, checked against its SHA-256, static, with deflate only (no bzip2,
# lzma, zstd or encryption), on the zlib the system or vcpkg provides. QInk links it into its
# binary, so no package carries a libzip library; they carry its licence, installed here as
# <prefix>/share/licenses/libzip/LICENSE.
#
# Usage: build-libzip.sh <prefix> [extra CMake arguments...]
# such as the macOS architectures, or the vcpkg toolchain file and triplet on Windows.
#
# To move to a newer libzip: change LIBZIP_VERSION, download the new release from the URL below,
# and put its `sha256sum` in LIBZIP_SHA256, checked against the one Arch's libzip package has
# (gitlab.archlinux.org/archlinux/packaging/packages/libzip, PKGBUILD).
set -euo pipefail

LIBZIP_VERSION=1.11.4
LIBZIP_SHA256=8a247f57d1e3e6f6d11413b12a6f28a9d388de110adc0ec608d893180ed7097b

prefix=$1
shift
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

archive="$work/libzip-$LIBZIP_VERSION.tar.xz"
curl -fsSL -o "$archive" "https://github.com/nih-at/libzip/releases/download/v$LIBZIP_VERSION/libzip-$LIBZIP_VERSION.tar.xz"
# sha256sum on Linux and in Git's bash on Windows; shasum on macOS.
if command -v sha256sum > /dev/null; then
  echo "$LIBZIP_SHA256  $archive" | sha256sum -c -
else
  echo "$LIBZIP_SHA256  $archive" | shasum -a 256 -c -
fi
# CMake unpacks .tar.xz itself, also on Windows, where Git's tar may lack xz.
(cd "$work" && cmake -E tar xf "$archive")
source="$work/libzip-$LIBZIP_VERSION"

cmake -S "$source" -B "$work/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" \
  -DBUILD_SHARED_LIBS=OFF \
  -DENABLE_BZIP2=OFF -DENABLE_LZMA=OFF -DENABLE_ZSTD=OFF \
  -DENABLE_COMMONCRYPTO=OFF -DENABLE_GNUTLS=OFF -DENABLE_MBEDTLS=OFF -DENABLE_OPENSSL=OFF \
  -DENABLE_WINDOWS_CRYPTO=OFF \
  -DBUILD_TOOLS=OFF -DBUILD_REGRESS=OFF -DBUILD_OSSFUZZ=OFF -DBUILD_EXAMPLES=OFF -DBUILD_DOC=OFF \
  "$@"
cmake --build "$work/build" --config Release --parallel
cmake --install "$work/build" --config Release
mkdir -p "$prefix/share/licenses/libzip"
cp "$source/LICENSE" "$prefix/share/licenses/libzip/LICENSE"
