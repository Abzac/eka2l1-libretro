# EKA2L1 libretro for the Anbernic RG35XXSP

This experimental H700 branch integrates [WizzardSK/eka2l1-libretro at 27ea009](https://github.com/WizzardSK/eka2l1-libretro/tree/27ea00953f469a1f4c78812a373b89eb9f6ce29e). The H700 frontend and worker provide per-game controls and profiles. The core returns to the launcher when the game exits and waits up to 10 ms for a frame to keep audio supplied. Input delivery and ROM-backed system bitmap handling use the upstream implementations. The reference SP configuration uses llvmpipe.

The SP launcher opens a game's `E/` directly and shares its per-title `C/` directory with NGVM. The optional MMC path still supports installed-card profiles. The companion [ngage-handheld](../../../ngage-handheld) release packages the matched worker, frontend and target C++ runtime.

The [H700 build in GitHub Actions](../../actions/workflows/h700.yml) compiles the core from source and builds the RetroArch bridge and worker on an AArch64 Linux runner. Its `eka2l1-h700-aarch64` artifact contains `eka2l1_libretro.so`, `eka2l1_library.so`, the executable `worker`, their matching C++ runtime and SHA-256 checksums. Extract the tar archive inside the download to preserve the worker's executable permission.

The changes are already applied. For the ARM64 core, initialize the upstream submodules with `git submodule update --init --recursive`, provision the Linux cross toolchain expected by [h700/build-source.sh](h700/build-source.sh), then run that script on Linux. Recreate the reference compiler on x86-64 Linux with `conda create -y -p "$PWD/h700/cross-build-env" --file h700/conda-linux-64.lock` from this checkout. The build uses this AArch64 GCC sysroot and writes into `h700/aarch64-build`. The [H700 integration sources](h700) connect this core to the ngage-handheld launcher. The board-side build script assumes an existing runtime layout. Original project instructions follow.

# EKA2L1 libretro core

A [libretro](https://www.libretro.com/) core of [EKA2L1](https://github.com/EKA2L1/EKA2L1), the Symbian OS and N-Gage emulator, for RetroArch and other libretro frontends.

The emulator is upstream's: this repository follows EKA2L1's `master` and adds the libretro frontend in `src/emu/libretro`. It holds the core only; upstream's Qt, Android and iOS apps, its tests and tools are not part of it (the paths are listed in `.upstream-excluded`). The version the core reports is upstream's, with the upstream commit it is rebased on (`upstream.version`).

## Downloads

Builds for Windows, Linux (x86_64, arm64), macOS (Apple Silicon, Intel) and Android (arm64-v8a) are on the [Releases](https://github.com/WizzardSK/eka2l1-libretro/releases) page.

## Setup

The core needs a device made from a firmware dump of a Symbian phone or an N-Gage, which you have to dump yourself:

- Put the firmware (an RPKG, or a ROM with its ROFS images) into RetroArch's system directory, under `system/eka2l1/firmware/`. The core installs it the first time it starts.
- Nothing else has to be copied: the emulator's own data files (its shaders, MIDI sound banks and patch libraries) are inside the core, which writes them to `system/eka2l1/resources/` and `system/eka2l1/patch/` when it starts.

When more than one device is installed, the core option "Device" chooses which one to run on; it is read when the core starts.

## Controls

| RetroPad | Phone |
| --- | --- |
| D-pad | Up, down, left, right |
| A | OK (the middle key) |
| B | 5 |
| Y | 7 |
| X | 0 |
| L / R | Left / right soft key |
| L2 / R2 | * / # |
| L3 | Menu key |
| R3 | End key (red) |
| Start | Call key (green) |
| Select | Clear key (C) |

The number keys are also on the keyboard (the number row and the keypad, with keypad `*` and `/` for `*` and `#`). The frontend's pointer - the mouse, or a touch screen - is the phone's touch screen.

## Content

- `.n-gage`, `.sis`, `.sisx`: the core installs the package onto the device and launches it.
- A game package contains its card in `E/`, including `E/System/Apps/` and any other original card files. The desktop importer accepts this layout. The RG35XXSP launcher mounts `E/` directly. Optional `cover.png` and `controls.keys` beside `E/` belong to the launcher. Older packages with `System/` directly under the game name are also supported.
- A `.zip`, `.7z` or `.rar` archive can contain a classic N-Gage card. The installer copies its card contents onto E before launching the game.
- `.eka2l1`: a small text file naming an application that is installed already, as `uid: 0x<application UID>`.

How a Symbian title is mapped onto the single file a frontend hands a core is described in [src/emu/libretro/CONTENT_MODEL.md](src/emu/libretro/CONTENT_MODEL.md).

## Changes

What changed in the core is in [CHANGELOG.md](CHANGELOG.md).

## Building

```
git clone --recursive https://github.com/WizzardSK/eka2l1-libretro.git
cd eka2l1-libretro
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCI=ON -DEKA2L1_SCRIPTING_LUA=OFF
cmake --build build --target eka2l1_libretro
```

The core is `build/bin/eka2l1_libretro.so` (`.dll`, `.dylib`). The CI workflow `.github/workflows/libretro.yml` builds every platform.

## License

GPL-3.0, as EKA2L1. See [LICENSE](LICENSE).
