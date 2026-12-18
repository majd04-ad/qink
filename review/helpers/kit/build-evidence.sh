#!/bin/bash
# Builds evidence test programs against a prebuilt QInk build. Nothing in the repo is touched.
#
#   /opt/qink-review/kit/build-evidence.sh <plain|asan|tsan> <out-dir> <test1.cpp> [test2.cpp ...]
#
#   plain -> links /home/user/qink/build       (GCC, Debug, no sanitizer)
#   asan  -> links /home/user/qink/build-asan  (Clang, AddressSanitizer + UBSan)
#   tsan  -> links /home/user/qink/build-tsan  (Clang, ThreadSanitizer)
#
# <out-dir> is YOUR OWN folder outside the repo (for example /opt/qink-review/scratch/<area>/ev1);
# never share it with another agent. Each <name>.cpp becomes <out-dir>/bin/<name>. A Qt Test source
# ends with  #include "<name>.moc"  as the project's tests do. Run the result with
#   /opt/qink-review/as-user.sh <out-dir>/bin/<name>     (unprivileged user, offscreen platform)
set -euo pipefail
kind=$1; out=$2; shift 2
source /opt/qink-env.sh
case "$kind" in
  plain) build=/home/user/qink/build; san=none; cc=gcc; cxx=g++ ;;
  asan)  build=/home/user/qink/build-asan; san=asan; cc=clang; cxx=clang++ ;;
  tsan)  build=/home/user/qink/build-tsan; san=tsan; cc=clang; cxx=clang++ ;;
  *) echo "first argument: plain, asan or tsan" >&2; exit 2 ;;
esac
sources=""
for s in "$@"; do sources="$sources;$(realpath "$s")"; done
sources=${sources#;}
CC=$cc CXX=$cxx cmake -S /opt/qink-review/kit -B "$out" -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DQINK_BUILD="$build" -DQINK_SAN="$san" -DEVIDENCE_SOURCES="$sources" \
  -DCMAKE_EXE_LINKER_FLAGS="$LDFLAGS" > "$out.configure.log" 2>&1 || { tail -30 "$out.configure.log"; exit 1; }
cmake --build "$out" -j2
chmod -R a+rX "$out"
