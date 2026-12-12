#!/bin/sh
# Compile the SP bridge and worker for an already built EKA2L1 libretro core.
set -eu
src=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
out=${1:?directory containing eka2l1_libretro.so and its matching C++ runtime}
cc=${CC:-gcc}
"$cc" -std=gnu11 -O2 -Wall -Wextra -mcpu=cortex-a53 -I"$src" -fPIC -shared "$src/frontend.c" -pthread -Wl,-z,defs -o "$out/eka2l1_library.so"
"$cc" -std=gnu11 -O2 -Wall -Wextra -mcpu=cortex-a53 -I"$src" "$src/worker.c" -L"$out" -l:eka2l1_libretro.so -lEGL -lGL -l:libstdc++.so.6 -Wl,--allow-shlib-undefined '-Wl,-rpath,$ORIGIN' -pthread -o "$out/worker"
