#!/bin/bash
# SPDX-FileCopyrightText: 2026 Majd Abu Diab
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Builds the libraries poppler and qpdf need for the macOS release, as Homebrew's are for Apple
# silicon and macOS 15 only: freetype, libpng, libjpeg-turbo, openjpeg, lcms2 and fontconfig, each a
# fixed release checked against its SHA-256 (the same as Arch's packages: by Arch's own checksum,
# or, where Arch builds from a signed git tag, against that tag's files or the project's published
# checksum), static, for Apple silicon and Intel, macOS 12. zlib and expat are the macOS SDK's.
# Each library's licence is installed as <prefix>/share/licenses/<name>/.
#
# Usage: build-macos-libs.sh <prefix>
#
# Needs CMake, Ninja, Meson and gperf (fontconfig).
set -euo pipefail

prefix=$1
work=$(mktemp -d)
trap 'rm -rf "$work" 2> /dev/null || true' EXIT

archs="arm64;x86_64"
target=12.0
flags="-arch arm64 -arch x86_64 -mmacosx-version-min=$target"
# What is built here is found here first, never Homebrew's.
export PKG_CONFIG_PATH="$prefix/lib/pkgconfig"
export PKG_CONFIG_LIBDIR="$prefix/lib/pkgconfig"

# fetch <url> <sha256> <archive name>: downloads and checks an archive, unpacks it into $work, and
# prints the folder it unpacked to.
fetch() {
  local archive="$work/$3"
  curl -fsSL -o "$archive" "$1"
  echo "$2  $archive" | shasum -a 256 -c - >&2
  local before
  before=$(ls "$work")
  (cd "$work" && cmake -E tar xf "$archive")
  comm -13 <(echo "$before") <(ls "$work") | grep -v -F "$3" | head -n 1 | sed "s|^|$work/|"
}

# cmake_lib <source> [CMake arguments...]
cmake_lib() {
  local source=$1
  shift
  cmake -S "$source" -B "$source/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" \
    -DCMAKE_PREFIX_PATH="$prefix" -DCMAKE_FIND_USE_SYSTEM_ENVIRONMENT_PATH=OFF \
    -DCMAKE_OSX_ARCHITECTURES="$archs" -DCMAKE_OSX_DEPLOYMENT_TARGET=$target \
    -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DBUILD_SHARED_LIBS=OFF "$@"
  cmake --build "$source/build"
  cmake --install "$source/build"
}

# sdk_pc <name> <library> <header> <version macro...>: a pkg-config file for a library of the macOS SDK, which
# has none, for the libraries here that require it (freetype zlib, fontconfig expat).
sdk_pc() {
  local name=$1 library=$2 header
  header="$(xcrun --show-sdk-path)/usr/include/$3"
  shift 3
  local version="" macro value
  for macro in "$@"; do
    value=$(sed -n "s/^#define $macro *\"\{0,1\}\([0-9.]*\)\"\{0,1\}.*/\1/p" "$header" | head -n 1)
    version="${version:+$version.}$value"
  done
  mkdir -p "$prefix/lib/pkgconfig"
  printf 'Name: %s\nDescription: %s of the macOS SDK\nVersion: %s\nLibs: -l%s\nCflags:\n' \
    "$name" "$name" "$version" "$library" > "$prefix/lib/pkgconfig/$name.pc"
  cat "$prefix/lib/pkgconfig/$name.pc"
}
sdk_pc zlib z zlib.h ZLIB_VERSION
sdk_pc expat expat expat.h XML_MAJOR_VERSION XML_MINOR_VERSION XML_MICRO_VERSION

licences() { # licences <name> <files...>
  local name=$1
  shift
  mkdir -p "$prefix/share/licenses/$name"
  cp "$@" "$prefix/share/licenses/$name/"
}

source=$(fetch https://download-mirror.savannah.gnu.org/releases/freetype/freetype-2.15.0.tar.xz \
  93cd47eb719c325107f2d3cf087d06299e944c3b48a40b55537302304dea1dd5 freetype-2.15.0.tar.xz)
cmake_lib "$source" -DFT_REQUIRE_ZLIB=ON -DFT_DISABLE_BZIP2=ON -DFT_DISABLE_PNG=ON \
  -DFT_DISABLE_HARFBUZZ=ON -DFT_DISABLE_BROTLI=ON
licences freetype "$source/LICENSE.TXT" "$source/docs/FTL.TXT"

source=$(fetch https://download.sourceforge.net/libpng/libpng-1.6.59.tar.xz \
  d80dd2a38a37f803cb9b6ac7b14bd6e74ddc3b654780a8380bdf93523fdb4389 libpng-1.6.59.tar.xz)
cmake_lib "$source" -DPNG_SHARED=OFF -DPNG_STATIC=ON -DPNG_TESTS=OFF -DPNG_TOOLS=OFF -DPNG_FRAMEWORK=OFF \
  -DPNG_HARDWARE_OPTIMIZATIONS=OFF
licences libpng "$source/LICENSE"

# Without SIMD, which is built for one processor at a time.
source=$(fetch https://github.com/libjpeg-turbo/libjpeg-turbo/releases/download/3.2.1/libjpeg-turbo-3.2.1.tar.gz \
  c27ad72a68da151177929aa969ae773a2da5ac2af9ce946079314fdac8cece7f libjpeg-turbo-3.2.1.tar.gz)
cmake_lib "$source" -DENABLE_SHARED=OFF -DENABLE_STATIC=ON -DWITH_SIMD=OFF -DWITH_TURBOJPEG=OFF -DWITH_TOOLS=OFF \
  -DWITH_TESTS=OFF -DCMAKE_INSTALL_LIBDIR=lib
licences libjpeg-turbo "$source/LICENSE.md" "$source/README.ijg"

source=$(fetch https://github.com/uclouvain/openjpeg/archive/v2.5.4.tar.gz \
  a695fbe19c0165f295a8531b1e4e855cd94d0875d2f88ec4b61080677e27188a openjpeg-2.5.4.tar.gz)
cmake_lib "$source" -DBUILD_CODEC=OFF -DBUILD_TESTING=OFF -DBUILD_DOC=OFF
licences openjpeg "$source/LICENSE"

source=$(fetch https://github.com/mm2/Little-CMS/releases/download/lcms2.20/lcms2-2.20.tar.gz \
  18ff5504fa9cc8a2b1f3591180d90ead16c8a2ea78e530523b46eab70e1ca6b9 lcms2-2.20.tar.gz)
(cd "$source" && ./configure --prefix="$prefix" --disable-shared --enable-static --with-pic \
  --disable-dependency-tracking --without-jpeg --without-tiff CFLAGS="$flags -O2" LDFLAGS="$flags" \
  && make -j"$(sysctl -n hw.ncpu)" && make install)
licences lcms2 "$source/LICENSE"

# poppler finds the fonts a PDF does not embed through fontconfig. In the app, without its
# configuration file (it stays here), fontconfig falls back to the macOS font folders and a cache
# in ~/.cache/fontconfig.
source=$(fetch https://gitlab.freedesktop.org/api/v4/projects/890/packages/generic/fontconfig/2.18.4/fontconfig-2.18.4.tar.xz \
  95013637eff5f81d4871dd16cd098c273264c16d0f9f0b27cc43b81b2794bee3 fontconfig-2.18.4.tar.xz)
meson setup "$source/build" "$source" --prefix="$prefix" --libdir=lib --buildtype=release \
  --default-library=static -Db_staticpic=true -Dc_args="$flags" -Dc_link_args="$flags" \
  -Ddoc=disabled -Dnls=disabled -Dtests=disabled -Dtools=disabled -Dcache-build=disabled \
  -Diconv=disabled -Dxml-backend=expat --wrap-mode=nodownload
meson compile -C "$source/build"
meson install -C "$source/build"
licences fontconfig "$source/COPYING"

for library in "$prefix"/lib/*.a; do
  lipo -verify_arch arm64 x86_64 "$library" || { lipo -info "$library"; exit 1; }
done
