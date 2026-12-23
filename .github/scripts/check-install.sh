#!/bin/bash
# SPDX-FileCopyrightText: 2026 Majd Abu Diab
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Checks what QInk installs on Linux beside its program: the desktop entry, the description for
# software centres, the file types and the licences. Installs a build into a folder of its own to look
# at it, and changes nothing else.
#
# Needs desktop-file-validate (desktop-file-utils), appstreamcli (appstream), update-mime-database
# (shared-mime-info) and gio (libglib2.0-bin).
#
# Usage: check-install.sh <build folder>, from the top of the sources
set -euo pipefail

build=$1
app_id=io.github.majd04_ad.QInk
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
failed=0
fail() {
  echo "::error::$1"
  failed=1
}

DESTDIR="$stage" cmake --install "$build" > /dev/null
share=$(dirname "$(dirname "$(find "$stage" -name "$app_id.desktop")")")

desktop-file-validate "$share/applications/$app_id.desktop" || fail "the desktop entry is not valid"
appstreamcli validate --no-net "$share/metainfo/$app_id.metainfo.xml" || fail "the metainfo is not valid"

# The newest release described is the one src/version.h names.
define() { sed -n "s/^#define $1 \"\{0,1\}\([^\"]*\)\"\{0,1\}\$/\1/p" src/version.h; }
version="$(define MAJOR_VERSION).$(define MINOR_VERSION).$(define PATCH_VERSION)"
suffix=$(define VERSION_SUFFIX)
version+=${suffix/#-/\~}
newest=$(sed -n 's/.*<release version="\([^"]*\)".*/\1/p' "$share/metainfo/$app_id.metainfo.xml" | head -n 1)
[ "$newest" = "$version" ] || fail "the metainfo's newest release is $newest, src/version.h says $version"

# On a system that knows only shared-mime-info's file types and QInk's, every type in the desktop
# entry is known, and files QInk opens have one of them. application/x-xoj is what the old Xournal calls
# its files where it is installed.
cp /usr/share/mime/packages/freedesktop.org.xml "$share/mime/packages/"
XDG_DATA_DIRS="$share" update-mime-database "$share/mime" > /dev/null
types=$(sed -n 's/^MimeType=//p' "$share/applications/$app_id.desktop" | tr ';' ' ')
for type in $types; do
  [ -f "$share/mime/$type.xml" ] || [ "$type" = application/x-xoj ] || fail "the desktop entry names $type, which nothing defines"
done
mkdir "$stage/files" "$stage/home"
cp tests/data/strokes.xoj tests/data/pen_button_menu.moj "$stage/files/"
cp tests/data/pen_button_menu.moj "$stage/files/older.qink" # both are gzipped XML
cp tests/data/strokes.xoj "$stage/files/notes.xopp"
for file in "$stage"/files/*; do
  type=$(XDG_DATA_DIRS="$share" XDG_DATA_HOME="$stage/home" gio info -a standard::content-type "$file" \
    | sed -n 's/.*standard::content-type: //p')
  echo "$(basename "$file"): $type"
  [[ " $types " == *" $type "* ]] || fail "$(basename "$file") is $type, which QInk is not offered for"
done

for licence in LICENSE LICENSE.LGPL-3.0 NOTICE.txt; do
  [ -s "$share/licenses/qink/$licence" ] || fail "$licence is not installed"
done
# The notice names the libraries as the packages build them.
for library in poppler qpdf libzip; do
  built=$(sed -n "s/^${library^^}_VERSION=//p" ".github/scripts/build-$library.sh")
  grep -qxF "$library $built" NOTICE.txt || fail "NOTICE.txt does not name $library $built"
done

exit $failed
