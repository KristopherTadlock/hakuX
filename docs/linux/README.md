# hakuX on Linux

The Linux port runs on arm64 handhelds with no window system (Thimsy OS).
It builds from the same tree as Android's app; the plan and what is done is
in [design/00-plan.md](design/00-plan.md).

## Build (arm64 Linux, or a cross toolchain for it)

clang and lld, CMake 3.20, Ninja, pkg-config, libdrm 2.4.114 or later, zlib,
and SDL3 (3.4) installed where CMake finds it. glibc 2.38 or later.

```
tools/native/fetch-deps.sh <native-deps> linux
cmake -S native -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DNC_DEPS=<native-deps>
ninja -C build/linux hakux-game
```

## Run

```
hakux-game <disc image | none> <hard disk folder> [option...]
```

The options are the app's (`native/app/session.c`, `native/core/options.h`),
and `ui=<file>`, what the in-game menu shows ([design/05-in-game.md](design/05-in-game.md)).
The program needs to be master of the display (no other program showing on
it), and a Vulkan 1.1 driver with `VK_EXT_image_drm_format_modifier` and
`VK_EXT_external_memory_dma_buf`. The environment:

| Variable | What |
|---|---|
| `THIMSY_OUTPUT` | the output to show on, by the kernel's name (`HDMI-A-1`); else the first connected |
| `THIMSY_PANEL_ROTATION` | the panel's rotation, in RetroArch's sense |
| `HAKUX_DRM_CARD` | another card than `/dev/dri/card0` |
| `HAKUX_DMA_HEAP` | another heap for guest RAM than `/dev/dma_heap/system` |
| `HAKUX_FONT` | the in-game menu's font (TrueType); without one it has no text |
| `HAKUX_PROP_DIR` | debug: a folder whose files stand for Android's `debug.hakux.*` properties |

It exits with 0 when the run ended (SIGTERM, or the title left), 1 when it
could not start or go on; the last line on stdout then is `fatal <kind> <why>`.
