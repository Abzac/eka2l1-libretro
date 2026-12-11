#!/bin/sh
set -eu
test -f .ngage-qol-build
mkdir -p mesa
if [ ! -f libstdc++.so.6 ]; then
    dpkg-deb -x runtime.deb runtime
    cp -L runtime/usr/lib/aarch64-linux-gnu/libstdc++.so.6 libstdc++.so.6
fi
ln -sfn /usr/lib/aarch64-linux-gnu/libEGL.so.1.1.0 mesa/libEGL.so.1
ln -sfn /usr/lib/aarch64-linux-gnu/libGL.so.1.7.0 mesa/libGL.so.1
inc=/mnt/mmc/N-Gage-PoC
gcc -std=gnu11 -O2 -Wall -Wextra -mcpu=cortex-a53 -I"$inc" -fPIC -shared frontend.c -pthread -Wl,-z,defs -o eka2l1_library.so
gcc -std=gnu11 -O2 -Wall -Wextra -mcpu=cortex-a53 -I"$inc" worker.c -L. -Lmesa -l:eka2l1_libretro.so -l:libEGL.so.1 -l:libGL.so.1 -l:libstdc++.so.6 -Wl,--allow-shlib-undefined '-Wl,-rpath,$ORIGIN' -pthread -o worker
gcc -O2 -I"$inc" seed.c -L. -l:eka2l1_libretro.so -l:libstdc++.so.6 -Wl,--allow-shlib-undefined '-Wl,-rpath,$ORIGIN' -o seed
arm-linux-gnueabihf-as -march=armv7-a -mthumb -o cores.o cores.S
arm-linux-gnueabihf-ld -e ngage_choices -Ttext=0x3f000 -o cores.elf cores.o
arm-linux-gnueabihf-objcopy -O binary --only-section=.text cores.elf cores.bin
menu_source=/mnt/mmc/N-Gage-Menu/Before-Core-Selector/menu.bin
if [ ! -f "$menu_source" ]; then menu_source=/mnt/mmc/N-Gage-Menu/menu.bin; fi
python3 menu_build.py "$menu_source" cores.bin menu.bin
chmod +x menu.bin
if [ ! -s system/eka2l1/devices.yml ]; then
    mkdir -p system/eka2l1/firmware seed-home
    ln -sfn "$inc/sym.rom" system/eka2l1/firmware/sym.rom
    base=$PWD
    (cd seed-home && HOME="$PWD" XDG_CONFIG_HOME="$PWD" LD_LIBRARY_PATH="$base/mesa:$base" "$base/seed" "$base/system") >seed.log 2>&1
fi
ls -d system/eka2l1/roms/* system/eka2l1/drives/z/* system/eka2l1/resources system/eka2l1/patch
