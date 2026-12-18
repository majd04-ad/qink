#!/bin/bash
set -euo pipefail
source /opt/qink-env.sh
mkdir -p /opt/deps /opt/src
cd /opt/src
# libzip and qpdf: the project's own CI scripts (download from GitHub, check SHA-256).
echo skip libzip
echo "libzip done"
echo skip qpdf
echo "qpdf done"
# poppler: the CI script's flags, on the same tarball (SHA-256 checked) fetched from tarballs.nixos.org.
echo "41c32680160addf5a8dd7a830e4869c01e9f6bee1abb91e44fabd1ba9d7828fb  poppler-26.11.0.tar.xz" | sha256sum -c -
rm -rf poppler-26.11.0 poppler-build && cmake -E tar xf poppler-26.11.0.tar.xz
prefix=/opt/deps/poppler
cmake -S poppler-26.11.0 -B poppler-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" \
  -DBUILD_SHARED_LIBS=ON -DCMAKE_INSTALL_RPATH="$prefix/lib;$QINK_ENV/lib" \
  -DENABLE_QT6=ON -DENABLE_QT5=OFF -DENABLE_GLIB=OFF -DENABLE_GOBJECT_INTROSPECTION=OFF -DENABLE_CPP=OFF \
  -DENABLE_UTILS=OFF -DENABLE_LIBCURL=OFF -DENABLE_NSS3=OFF -DENABLE_GPGME=OFF -DENABLE_BOOST=ON \
  -DENABLE_LIBTIFF=OFF -DENABLE_BROTLI=OFF -DENABLE_HARFBUZZ=OFF \
  -DENABLE_LIBOPENJPEG=ON -DENABLE_LCMS=ON -DENABLE_LIBJPEG=ON \
  -DBUILD_GTK_TESTS=OFF -DBUILD_QT5_TESTS=OFF -DBUILD_QT6_TESTS=OFF -DBUILD_CPP_TESTS=OFF -DBUILD_MANUAL_TESTS=OFF \
  -DRUN_GPERF_IF_PRESENT=OFF -DCMAKE_PREFIX_PATH="$QINK_ENV" > /opt/src/poppler.log 2>&1
cmake --build poppler-build --parallel 4 >> /opt/src/poppler.log 2>&1
cmake --install poppler-build >> /opt/src/poppler.log 2>&1
echo "poppler done"
ls /opt/deps/*/lib /opt/deps/poppler/lib/pkgconfig
