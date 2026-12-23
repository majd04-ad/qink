# SPDX-FileCopyrightText: 2026 Majd Abu Diab
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Sourced by the AppImage before QInk starts, in place of the hook linuxdeploy's Qt plugin writes: that
# asks for a GTK 2 theme on GNOME and Xfce, which Qt 6 does not have.
#
# The desktop's own file dialogs come through its portal. Qt uses it by itself only in Flatpak and
# Snap; the desktop's own Qt theme, which would do it too, is not in the AppImage. Where there is no
# portal Qt shows its own dialogs. A theme the user asked for is kept.
export QT_QPA_PLATFORMTHEME="${QT_QPA_PLATFORMTHEME:-xdgdesktopportal}"
