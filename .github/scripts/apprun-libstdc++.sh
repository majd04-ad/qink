# SPDX-FileCopyrightText: 2026 Majd Abu Diab
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Sourced by the AppImage's AppRun before QInk starts. The AppImage carries the C++ runtime it was
# built with (libstdc++ and libgcc_s, in usr/optional/libstdc++), newer than the oldest systems it
# runs on have. It is used only where the system's is older: a newer system's runtime, which the
# system's own libraries (graphics drivers, input methods) may need, is never replaced by an older one.

qink_runtime="$APPDIR/usr/optional/libstdc++"

# The minor version of a libstdc++.so.6 (6.0.30 gives 30), from the file its name leads to.
qink_libstdcxx_version() {
    readlink -f "$1" 2> /dev/null | sed -n 's/.*libstdc++\.so\.6\.0\.\([0-9][0-9]*\)$/\1/p'
}

qink_bundled=$(qink_libstdcxx_version "$qink_runtime/libstdc++.so.6")
qink_system=""
for qink_ldconfig in ldconfig /sbin/ldconfig /usr/sbin/ldconfig; do
    qink_path=$("$qink_ldconfig" -p 2> /dev/null | sed -n 's/^[[:space:]]*libstdc++\.so\.6 (libc6,x86-64.*) => //p' | head -n 1)
    if [ -n "$qink_path" ]; then
        qink_system=$(qink_libstdcxx_version "$qink_path")
        break
    fi
done
if [ -n "$qink_bundled" ] && { [ -z "$qink_system" ] || [ "$qink_system" -lt "$qink_bundled" ]; }; then
    export LD_LIBRARY_PATH="$qink_runtime${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi
unset qink_runtime qink_bundled qink_system qink_ldconfig qink_path
unset -f qink_libstdcxx_version
