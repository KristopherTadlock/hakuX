# hakuX on Linux: the port plan

The port follows Joey64's: one shared core, two thin platform layers, all in
the hakuX fork; Thimsy OS only packages it. Every item is its own branch,
stacked on the one before.

## Goal

hakuX runs on Linux handhelds with the features, screens and behaviour it has
on Android, from the same sources. Android's behaviour does not change.

## State

| Item | Branch | State |
|---|---|---|
| 01 Platform seams in the native core | `linux/01-platform-seams` | builds for Android and Linux; not run on a device |
| 02 Linux native host: `hakux`, CI | `linux/02-native-host` | builds, starts (its usage), host tests pass; no game run yet |
| 03 [Shared Kotlin module](03-shared-app.md) (`:shared`): the app's data, view models and screens | `linux/03-shared-app` | builds for Android and Linux, unit tests pass; the Android app not run since |
| 04 [Linux app](04-linux-shell.md) (`:linuxApp`): supervisor, window, input, Java runtime, tarball | `linux/04-linux-shell` | builds, runs in CI without a display; not run on a device |
| 05 [In-game menu](05-in-game.md), savestates, cheats, players and overlays, in the game program | `linux/05-in-game` | builds, host tests pass; not run on a device |
| 06 Thimsy OS: package, emulator definitions, hotkey profile, Nano's paths | thimsy-os, `hakux-linux` | written, not compiled; waits for the first release |

`linux/06-release` has them all together. A tag `linux-v<version>` there makes the
release that Thimsy OS's package pins (`.github/workflows/ci.yml`).

They meet in [01-run-contract.md](01-run-contract.md). No device has shown a
game yet; the display path below is the port's main risk.

## Shared core and platform layers (native)

| Part | Shared | Android | Linux |
|---|---|---|---|
| Debug properties | `hw/xbox/hle/prop.h` | system properties | files in `HAKUX_PROP_DIR` |
| Presenter | `vk/swapchain.c` over `vk/wsi.h` | `wsi_android.c` (swapchain) | `wsi_kms.c` (scanout buffers) |
| Guest RAM | `uma/uma_check.c`, `vk/guest_ram.c` over `vk/ram_import.h` | `uma_ahb.c`, `ram_import_ahb.c` | `uma_dmabuf.c`, `ram_import_dmabuf.c` |
| Sound | `dev/apu/out.c` over `out_dev.h` | `out_aaudio.c` | `out_sdl.c` (SDL3) |
| Vsync | `dev/nv2a.c` | `vsync_android.c` (Choreographer) | `vsync_linux.c` (vblank waits) |
| A run | `app/session.c`, `app/present.c`, `app/pad_sdl.c` | `app_main.c` (JNI, SDL window) | `linux_main.c` |

CMake picks the files (`native/cmake/hle.cmake`, `app.cmake`).

## The display

Thimsy's Quick Menu, its pause and Dual Screen reach a game through the plane
hook (`libthimsy-plane`, preloaded), which works on libdrm's calls. A Vulkan
driver's own `VK_KHR_display` swapchain passes it by, and Thimsy's SDL has no
Vulkan video. The Quick Menu must always be reachable, so hakuX flips its own
frames: its last pass draws straight into two dumb buffers imported through
`VK_EXT_image_drm_format_modifier` (linear), shown with the legacy page flip.
No copy is added over Android.

- **Pause.** The hook holds the flip; `thimsy_plane_gate_listener` pauses the
  emulation and its sound with it.
- **Rotation.** The presenter turns the picture as it does on Android. The
  definition must not also ask the hook to (`rotation_mode: hook`).
- **Fences.** The program waits for the GPU before each flip (Mali's Vulkan
  driver exports no fence), as `HLE_QUIRK_PRESENT_CPU_WAIT` does on Android.
- **Reboots.** A title's quick reboot executes the program again in the same
  process, the card and the last image kept, as RelaunchActivity holds a frame.

## Known gaps

- **Global shaders** don't reach hakuX: the hook's shader pass needs the
  game's EGL display or GBM device, and hakuX has neither. The hook needs a
  path that imports a frame from its framebuffer alone (Thimsy, item 07).
- **Vulkan on Linux images**: PanVK is needed, with the fork's fixes.
  The RK3566's speed is not measured.
- **Custom drivers** (Turnip through adrenotools) are Android's only.
- **Stacked view** on two panels, and an output unplugged during a game, are
  not handled here.

## To check on a device

1. The scanout buffer imports: its pitch, and PanVK drawing to a linear image.
2. Guest RAM: the system heap's memory passes the write-tracking check, and
   the CPU reads it at memfd's speed.
3. The Quick Menu over a game, on each family's planes, and the pause.
4. Frame pacing at 60 Hz against Android's on the same device.
5. A portrait panel, HDMI, and Dual Screen's lease.
6. Sleep and wake during a game; a title that reboots into another XBE.

## Tests

`tests/hle` (any host): `test_linux_rules` has a case for each rule of the
output's choice, the turn, the buffers' width and the players' numbers.
`tests/native/apu_out` runs the sound path against the real device on either
platform.
