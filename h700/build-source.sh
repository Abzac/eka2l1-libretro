#!/bin/bash
set -eu
cd "$(dirname "$0")"
export EKA_CROSS="$PWD/cross-build-env"
export PATH="$EKA_CROSS/bin:$PATH"
export TMPDIR="$PWD/compiler-tmp"
mkdir -p "$TMPDIR"
mkdir -p "$TMPDIR/host-bin"
for cc in cc gcc; do ln -sf "$EKA_CROSS/bin/x86_64-conda-linux-gnu-gcc" "$TMPDIR/host-bin/$cc"; done
ln -sf "$EKA_CROSS/bin/x86_64-conda-linux-gnu-g++" "$TMPDIR/host-bin/g++"
for bin in nm strip objdump readelf; do
    ln -sf "$EKA_CROSS/bin/aarch64-conda-linux-gnu-$bin" "$TMPDIR/host-bin/$bin"
done
export PATH="$TMPDIR/host-bin:$PATH"
export LC_ALL=C
export PKG_CONFIG_LIBDIR="$EKA_CROSS/aarch64-conda-linux-gnu/sysroot/usr/lib/pkgconfig"
cmake -S .. -B aarch64-build -G Ninja -DCI=ON -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_TOOLCHAIN_FILE="$PWD/h700.cmake" \
    -DEKA2L1_ENABLE_QT_CAMERA=OFF -DEKA2L1_SCRIPTING_LUA=OFF -DEKA2L1_FFMPEG_JOBS="${EKA_BUILD_JOBS:-8}"
cmake --build aarch64-build --parallel "${EKA_BUILD_JOBS:-8}" --target zlibstatic
target_sdk="$EKA_CROSS/aarch64-conda-linux-gnu/sysroot/usr"
mkdir -p "$TMPDIR/target-lib" "$target_sdk/lib"
ln -sf "$PWD/aarch64-build/src/external/libzlibstatic.a" "$target_sdk/lib/libz.a"
ln -sf "$PWD/aarch64-build/src/external/libzlibstatic.a" "$TMPDIR/target-lib/libz.a"
for h in zlib.h zconf.h; do ln -sf "$PWD/../src/external/zlib/$h" "$target_sdk/include/$h"; done
export C_INCLUDE_PATH="$PWD/../src/external/zlib"
export LIBRARY_PATH="$TMPDIR/target-lib"
cmake --build aarch64-build --parallel "${EKA_BUILD_JOBS:-10}" --target eka2l1_libretro
