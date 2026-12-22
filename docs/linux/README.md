# hakuX on Linux

The Linux port runs on arm64 handhelds with no window system (Thimsy OS).
It builds from the same tree as Android's app; the plan and what is done is
in [design/00-plan.md](design/00-plan.md).

## Build

On arm64 Linux with glibc 2.38 or later (CI: Ubuntu 24.04). For the game
program: clang and lld, CMake 3.20, Ninja, pkg-config, libdrm 2.4.114 or later,
zlib, and SDL3 (3.4) installed where CMake finds it.

```
tools/native/fetch-deps.sh <native-deps> linux
cmake -S native -B build/linux -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DNC_DEPS=<native-deps>
ninja -C build/linux hakux-game
cmake --install build/linux --strip --prefix <game>
```

For the app and the release: a JDK 21 with its `jmods`, SDL2's headers (2.24 or
later), binutils and Python 3 as well. No Android SDK.

```
cd android
./gradlew -Dorg.gradle.java.home=$JAVA_HOME -Phakux.linux=true \
  -Phakux.game=<game> -Phakux.sdl3=<libSDL3.so.0> -Phakux.deps=<native-deps> \
  :linuxApp:tarball
```

That is `android/linuxApp/build/dist/hakux-<version>-linux-aarch64.tar.gz`. Its
layout, and the libraries the system has to have, are in
[design/04-linux-shell.md](design/04-linux-shell.md).

## Run

Unpack the release anywhere; nothing is written in it.

```
bin/hakux                the library
bin/hakux <disc image>   that game, then the end
bin/hakux dash           the dashboard, then the end
```

It exits with 0 at a normal end, 3 when the game did not start, 4 when another
hakux runs, 70 when a program crashed. Its data is in `$HAKUX_HOME`, else
`$XDG_DATA_HOME/hakux`, else `~/.local/share/hakux`. The app's other environment
variables are in design/04-linux-shell.md.

### The game program alone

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
