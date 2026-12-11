#!/bin/sh
set -eu
export LD_LIBRARY_PATH="$EKA_MESA:$EKA_PACKAGE"
export __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json
export EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=true GALLIUM_DRIVER=llvmpipe LP_NUM_THREADS=2
exec "$EKA_PACKAGE/worker" "$@"
