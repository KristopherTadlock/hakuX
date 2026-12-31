# 04: the app's shell on Linux, and the release

## Problem

The library, settings and the rest of the app are Compose screens, which on
Android an activity shows. The target has no window system, no Android and no
Java. Something has to open the display, draw the screens there, give them
gamepads and text, start the game program in their place and come back; and all
of it has to arrive as one file that an image unpacks.

## Scope

- `bin/hakux`, the supervisor (`android/linuxApp/src/main/c/hakux.c`).
- `:linuxApp`, the Kotlin program that hosts the shared screens (item 03) or
  prepares a game, and its native library `libhakuxshell.so`
  (`src/main/c/shell_jni.c`).
- The release: `hakux-<version>-linux-aarch64.tar.gz`.

Not here: the screens themselves (03), the menu in a game (05), the Thimsy
package (06). Much of the shell is from Joey64's Linux port (GPL-3.0-or-later).

## Processes

As the run contract (01) has them. The supervisor is the only one that stays:

| Step | Program |
|---|---|
| Library | `runtime/bin/java ... --mode=library` |
| One disc | `runtime/bin/java ... --mode=prepare <disc>` |
| Game | `lib/hakux-game` with `cache/run/next.args` |

- The lock is `$XDG_RUNTIME_DIR/hakux.lock`, or `cache/run/hakux.lock`. The
  children don't inherit it.
- `next.args` is deleted before the app starts and once it has been read, so a
  crash never starts the game before.
- SIGTERM, SIGINT and SIGHUP reach the child as SIGTERM at once. A child still
  there 10 s later is killed. They are blocked outside the wait for a child, so
  one that comes between two children ends the run too.
- A supervisor that dies takes its child along (`PR_SET_PDEATHSIG`): nothing is
  left holding the display.
- `prepare` loads no Compose, Skia or SDL class: `Main.kt` names those only in the
  library's own function.
- The tree is only read. All that is written is under `HAKUX_HOME`.

## The window

SDL2 opens a full-screen window with an OpenGL ES 3 context, Skia draws into its
framebuffer, `SDL_GL_SwapWindow` shows it. SDL2 is the image's, not ours:
Thimsy's has the plane hook linked in (the Quick Menu over the app), and shows
Nano's keyboard for text fields.

**Skia's functions.** Skiko's Skia finds OpenGL through `glXGetProcAddress`. The
shell loads a stand-in `libGL.so.1` before it, whose `glXGetProcAddress` asks
EGL. Skiko also needs `libX11.so.6` and `libfontconfig.so.1` to load: stand-ins
answer "none" where the image has neither. glibc finds a library by name among
those loaded, so this takes no `LD_PRELOAD` and no `LD_LIBRARY_PATH`, and the
environment stays what it was for both children.

**Rotation.** Thimsy's SDL2 turns the picture for a portrait panel itself, also
for OpenGL ES, at the swap: the window it reports is the turned one, and changes
size when the user turns the screen. (The task for this item assumed it does so
for SDL's own renderer only; its patches say otherwise.) So:

1. `HAKUX_ROTATION`, when set, is what the app turns by.
2. Else, with `libthimsy-plane.so` loaded and `THIMSY_SDL_ROTATE` not 0, the app
   doesn't turn.
3. Else it turns by `THIMSY_PANEL_ROTATION` (degrees counter-clockwise).

The app turns with Skia's own matrix; there is no second buffer and no copy.
Touches are turned back the same way.

**Density.** The short side is 480 dp, or its pixels when it has fewer.
`HAKUX_DENSITY` sets another scale.

## Frames and idling

A frame is drawn only when the scene asks for one: a change or an animation. At
rest the program sleeps in `epoll_wait`. SDL's own wait polls every millisecond
on KMSDRM, so the shell waits for the `/dev/input` nodes itself (opened a second
time, never grabbed), for new nodes by inotify, and for other threads by an
eventfd; SDL then reads its own copy of the events. Two things don't come from a
node and are looked for on a timer: Nano's keyboard while a text field has the
input (50 ms), and a turned screen under Thimsy (500 ms).

`Dispatchers.Main` is the shell's thread. A failed coroutine or thread ends the
app, as on Android.

## Input

SDL2's game controller API, buttons by position whatever the maker's labels.
Its numbers are SDL3's for everything the contract's bindings use, and it names
the device's node, from which the controllers' keys are made.

1. The controller settings' capture gets every press first, while it is open.
2. Then the screen gets the button as Android's key (`Key.ButtonA`, ...).
3. What no screen takes is what Android makes of it: south is
   `DirectionCenter`, east is back, the D-pad and left stick move the focus and
   repeat when held.

Back goes to an open dialog as Escape, then to the screens; back on the first
screen ends the app with 0.

A text field turns SDL's text input on. Nano's keyboard sends its text at once
and Return, which is the field's own action. After it was cancelled, south on the
field brings it back. On an image without Nano's keyboard, text needs a USB one.

## Memory

`lib/hakux.jvmopts` has Java's options, by tier: under 1.5 GB of memory (128 MB
heap), under 3.5 GB (256 MB), more (384 MB). `HAKUX_TIER=small|medium|large`
chooses one. The serial collector and the quick compiler alone are used.

**Class archives.** Java starts much faster from an archive (CDS) of a mode's
classes. The release brings one for each mode, `lib/classes/<mode>.jsa`, which
`dist/ready_classes.sh` makes on CI's arm64 with the release's own Java, options
and screens. It is only read, and none is written on the device.

Java refuses an archive when a jar's folder, size or time, or Java itself, is not
the one it was made with. So these are good for one folder and one time, which
`lib/classes/made-for` names: `<seconds since 1970> <folder>`, the folder being
`/usr/lib/hakux`. **Who installs the release has to keep both**: the folder (its
real path, no link), and that time on every `lib/app/*.jar`. The other files'
times don't matter to Java. A packer that gives every file one time gives this
one, or sets it afterwards. The memory tiers all use the same archives.

`bin/hakux` compares both before it starts Java. When they differ, or there is no
archive, it does without: a mode writes its own (`cache/classes-<mode>-<id>.jsa`)
when it ends for the first time, and starts from it afterwards. The id is of
`VERSION`, the install's folder and the jars' times; archives with another id are
deleted, and all of them where the release's are used. The first end of each mode
takes that much longer.

Measured in CI (an Arm server, software OpenGL ES, the placeholder screen at
640x480): the first frame after 5.1 s without the archive and 0.54 s with it, then 183 MB PSS,
87 MB of it anonymous.

## The release

`:linuxApp:tarball` makes it, on an arm64 Linux with an empty `/usr/lib/hakux` of
the user's (`sudo install -d -o $USER /usr/lib/hakux`), where the class archives
are made:

    hakux-<version>-linux-aarch64/
      bin/hakux
      lib/hakux-game  lib/libSDL3.so.0  lib/hakux.jvmopts
      lib/classes/library.jsa  prepare.jsa  made-for
      lib/app/*.jar
      lib/native/libhakuxshell.so  libskiko-linux-arm64.so  stubs/
      runtime/                     Java 21, the modules of runtime-modules.txt
      share/hakux/VERSION  SOURCE.txt  fonts/ui.ttf  licenses/*.txt  mods/

`bin/hakux` finds the rest from its own real path, so a link to it works. The
font is Roboto (OFL 1.1), one variable file for the screens and the game's menu.
`hakux-game` has libstdc++ and libgcc inside, and finds SDL3 beside itself. A
licence's file is its name in small letters, `<name>.txt`.

What the image has to have, and `dist/check_elf.py` allows, for a glibc of 2.39
or newer:

| Library | For |
|---|---|
| glibc's | all |
| `libz.so.1` | the game program, Java |
| `libSDL2-2.0.so.0` (2.24 or newer) | the app's window and input |
| `libEGL.so.1`, `libGLESv2.so.2`, `libgbm.so.1` | SDL2's window |
| `libdrm.so.2`, `libvulkan.so.1` | the game program |
| `libasound.so.2`, `libudev.so.1` | SDL's sound and hotplug |

## Environment

| Variable | |
|---|---|
| `HAKUX_HOME` | the app's folder (01) |
| `HAKUX_GAMES` | games folders the system gives, for the shared module; passed on |
| `HAKUX_TIER`, `HAKUX_DENSITY`, `HAKUX_ROTATION` | above |
| `HAKUX_WINDOW=<w>x<h>` | a window of that size, not the whole display |
| `HAKUX_SCRIPT` | a run without hands (`shell/Script.kt`) |
| `HAKUX_MEMINFO` | the supervisor's test |

## Tests

CI's `linux-app` job, on arm64:

- `hakux_test.sh`: the supervisor with stand-ins for Java and the game.
- Unit tests of the pads' focus keys, the presses' order and the screen's sizes.
- `check_elf.py` on the release's folder.
- `smoke.sh`: the tarball itself, unpacked and started on SDL's offscreen driver
  with Mesa's software OpenGL ES. It presses buttons on a virtual gamepad, keeps
  pictures of the screens, fails when a screen at rest draws, and ends one run by
  SIGTERM. It fails too when Java refuses a class archive, in any memory tier
  (`-Xshare:on`, and its own list of where each class came from), when one is
  written although the release's are good, and when jars with another time don't
  lead to one in the cache.

## Known gaps

- The shared screens are not in it yet: `PlaceholderApp.kt` stands for
  `LinuxApp` (03), and `prepare` fails until `PrepareRun` is called.
- No device has run it. Not seen yet: KMSDRM with a Mali GPU, Thimsy's rotation
  and Quick Menu over the app, Nano's keyboard, real gamepads and touch.
- The Quick Menu over a screen at rest relies on the hook showing it over the
  last frame, as the app draws none.
- The font has Latin, Greek and Cyrillic. A game's title in another script shows
  boxes.
- Compose's scene API is internal to it, so its version is pinned.
