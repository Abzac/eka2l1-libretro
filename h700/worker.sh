#!/bin/sh
set -eu
export LD_LIBRARY_PATH="$EKA_MESA:$EKA_PACKAGE"
export __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json
export EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=true GALLIUM_DRIVER=llvmpipe LP_NUM_THREADS=2
if [ -n "${EKA_FOLDER_SYSTEM:-}" ]; then
    # TF-1 is FAT. A private mount exposes System directly and disappears on exit.
    exec unshare --mount --propagation private -- /bin/sh -ec '
        mount --bind "$EKA_FOLDER_SYSTEM" "$EKA_SYSTEM/eka2l1/drives/e/System"
        exec "$EKA_PACKAGE/worker" "$@"
    ' ngage-worker "$@"
fi
exec "$EKA_PACKAGE/worker" "$@"
