# Source this before configuring or building QInk on this machine (review of 263abef).
# Qt 6.8.3 and the image/font libraries come from conda-forge; poppler 26.11.0, qpdf 12.4.3 and
# libzip 1.11.4 are built from the same sources and with the same flags as the project's CI scripts.
export QINK_ENV=/opt/mm/root/envs/qink
export QINK_DEPS=/opt/deps
export CMAKE_PREFIX_PATH="$QINK_DEPS/libzip:$QINK_DEPS/qpdf:$QINK_DEPS/poppler:$QINK_ENV"
export PKG_CONFIG_PATH="$QINK_DEPS/poppler/lib/pkgconfig:$QINK_ENV/lib/pkgconfig:$QINK_ENV/share/pkgconfig"
export QT_QPA_PLATFORM=offscreen
# conda's libstdc++ is newer than the system's; the linker must see it when it resolves Qt's own needs.
export LDFLAGS="-Wl,-rpath-link,$QINK_ENV/lib -Wl,-rpath,$QINK_ENV/lib"
# qpdf's CMake package names zlib and libjpeg without their folder (the CI workflow sets LIBRARY_PATH on macOS for the same reason).
export LIBRARY_PATH="$QINK_ENV/lib"
# NOTE for sanitizer builds: when you pass -DCMAKE_EXE_LINKER_FLAGS yourself, append $LDFLAGS to it
# (the rpath to Qt), e.g. -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined $LDFLAGS".
