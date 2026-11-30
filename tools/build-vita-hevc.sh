#!/bin/sh
# SPDX-License-Identifier: AGPL-3.0-only
# VitaXMB documents ARMv7/NEON cross compilation and larger pthread stacks.
set -eu
: "${VITASDK:?Set VITASDK}"
root="$(cd "$(dirname "$0")/.." && pwd)"
prefix="$1"
mkdir -p "$prefix"
prefix="$(cd "$prefix" && pwd)"
src="$prefix/ffmpeg-source"
test ! -e "$src"
git init "$src"
git -C "$src" remote add origin https://github.com/FFmpeg/FFmpeg.git
git -C "$src" fetch --depth=1 origin f893221c8d89cb798b829bebe71d55e1a3f242fd
git -C "$src" checkout --detach FETCH_HEAD
test "$(git -C "$src" rev-parse HEAD)" = f893221c8d89cb798b829bebe71d55e1a3f242fd
# Preserve the original FFmpeg license and make the patch available with binaries.
python3 "$root/tools/patch-ffmpeg-vita-hevc.py" "$src"
cd "$src"
./configure --prefix="$prefix" --enable-cross-compile \
  --cross-prefix="$VITASDK/bin/arm-vita-eabi-" --arch=armv7-a --cpu=cortex-a9 --target-os=none \
  --disable-shared --enable-static --disable-runtime-cpudetect --disable-armv5te --disable-armv6t2 \
  --disable-everything --disable-programs --disable-doc --disable-debug --disable-network \
  --disable-avformat --disable-avdevice --disable-avfilter --disable-swresample \
  --disable-autodetect --enable-pthreads --enable-neon --enable-optimizations \
  --enable-decoder=hevc --enable-swscale \
  --extra-cflags="-std=gnu11 -O3 -D_BSD_SOURCE -D_GNU_SOURCE -Wno-error=implicit-function-declaration -Wno-error=int-conversion -Wno-error=incompatible-pointer-types" \
  --extra-ldflags="-L$VITASDK/arm-vita-eabi/lib" --pkg-config=false --host-cc=gcc --host-ld=gcc
make -j"${JOBS:-2}"
make install
