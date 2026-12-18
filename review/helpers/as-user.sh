#!/bin/bash
# Runs a command as the unprivileged user "ubuntu" with the QInk build environment, on the
# offscreen platform, with a fresh private HOME / XDG / temp folder for this one run (so that two
# agents running tests at the same time never share settings, recovery or temp files).
#
# Tests MUST be run through this: as root, permission tests fail falsely and one test
# (tst_fileformat failedSaveKeepsTheFile) replaces the /dev/full device with a regular file.
#
# Usage: /opt/qink-review/as-user.sh <command> [args...]      (runs in the current directory)
#        QINK_KEEP_HOME=1 keeps the private folder and prints its path on stderr.
# Environment variables you set (ASAN_OPTIONS, TSAN_OPTIONS, QT_SCALE_FACTOR, ...) are passed on.
source /opt/qink-env.sh
mkdir -p /opt/qink-review/userhome && chmod 1777 /opt/qink-review/userhome
home=$(mktemp -d /opt/qink-review/userhome/h.XXXXXXXX)
mkdir -p "$home/tmp" && chmod 700 "$home/tmp" && chown -R ubuntu:ubuntu "$home"
runuser -u ubuntu -- env HOME="$home" TMPDIR="$home/tmp" XDG_RUNTIME_DIR="$home/tmp" \
  XDG_CONFIG_HOME="$home/.config" XDG_DATA_HOME="$home/.local/share" XDG_CACHE_HOME="$home/.cache" \
  QT_QPA_PLATFORM=offscreen \
  CMAKE_PREFIX_PATH="$CMAKE_PREFIX_PATH" PKG_CONFIG_PATH="$PKG_CONFIG_PATH" LIBRARY_PATH="$LIBRARY_PATH" \
  PATH="$PATH" "$@"
status=$?
if [ -n "${QINK_KEEP_HOME:-}" ]; then echo "as-user: kept $home" >&2; else rm -rf "$home"; fi
exit $status
