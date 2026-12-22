# 03: the shared app

## Problem

The app (library, settings, hard disk, controllers, Insignia, mods, the
game's arguments) was one Android module. Linux needs the same app; a copy
would drift.

## Scope

`android/shared` (Gradle `:shared`): Kotlin Multiplatform with an Android and
a JVM target, Compose Multiplatform 1.8.2. That version is Jetpack Compose
1.8.2 and Material 3 1.3.2 on Android, what `:app`'s BOM has. The Android app
and the Linux shell (`04-linux-shell.md`) both use it; nothing in it is
copied.

Not here: the SDL window, input and text entry (the shell's), the game's
in-game menu on Linux (`native/app/linux_ui.c`), and what stays in `:app`
(below).

## Layers

| | Shared (`jvmCommonMain`) | Android | Linux (`jvmMain`) |
|---|---|---|---|
| Entry | `ui/HakuXRoot`, `ui/AppStart`, `ui/HakuXHost` | `LauncherActivity` | `linux/LinuxApp` |
| Game's arguments | `run/GameRun` | `NativeCoreActivity` adds `vkdriver=` | `linux/PrepareRun` adds `ui=` |
| Files for the game program | `run/UiFile`, `run/MenuChanges` | not used: one app | `cache/run/` |
| Settings stores | `platform/KeyValueStore` (`commonMain`) | `SharedPreferences` | `shared_prefs/<name>.xml`, the same format, written whole |
| Games, picked files | `GamesStorage`: strings | content URIs, SAF permissions | absolute paths |
| Games folders of the system | `providedGamesFolders` | none | `HAKUX_GAMES`, colons between |
| Assets (`mods/`) | `BundledAssets` | the APK's | a folder |
| Controllers | `PadDevices`, `data/Controllers` | `InputDevice`, key codes and `MotionEvent` axes | sysfs, SDL gamepad buttons and axes |
| Texts | `res/R`, made from `androidMain/res/values/strings.xml` | the resources themselves | the same texts, with `jvmMain/strings/strings.xml` over them |
| Pickers, clock | `ui/platform/Platform.kt` | system dialogs | `FileBrowser`, `ClockDialog` |
| Back, focus in dialogs | `BackHandler`, `FocusLayer` | the system's | `BackHandlers`, `FocusLayers` |
| Updates, log export | `data/Updates`, `UpdateInstaller`, `LogExport` | `ApkUpdater`, `Logs` | none: hidden |
| Extra screens | `ui/HostScreens` | on-screen controls' editor, GPU drivers | none: hidden |

`:app` keeps the activities, SDL's Java classes, `PadRouter`, the on-screen
controller, the framework dialogs of the in-game menu and `GpuDriverHelper`.

Shared code imports nothing of `android.*`: the JVM target compiles the same
files, so CI would say so.

`-Phakux.linux=true` leaves `:app` and `:shared`'s Android target out: the
Linux build needs no Android SDK.

## The shell's interface

```kotlin
package com.rfandango.haku_x.platform
class LinuxPlatform(
  home: File,                 // LinuxPlatform.home(): HAKUX_HOME's rule
  assetsDir: File,            // holds mods/
  version: String,
  debug: Boolean = false,
  env: Map<String, String> = System.getenv(),   // HAKUX_GAMES
)

package com.rfandango.haku_x.linux
object PrepareRun {
  /** disc: a path, or "dash". null: next.args is written (exit 10); else why not (exit 1). */
  fun run(platform: LinuxPlatform, disc: String): String?
}

class LinuxApp(platform: LinuxPlatform, font: FontFamily?, exit: (Int) -> Unit) {
  @Composable fun Content()
  fun back(): Boolean
  fun padButton(node: String, button: Int, down: Boolean): Boolean
  fun padAxis(node: String, axis: Int, value: Float): Boolean
  fun padsChanged()
  fun moveFocus(direction: FocusDirection): Boolean
  fun close()
}
```

Everything of `LinuxApp` is called on the thread that is `Dispatchers.Main`.

- **Start of a game.** The screens ask their `HakuXHost`. `LinuxApp`'s makes
  the game's files on `Dispatchers.IO`, then calls `exit(10)`; when they can't
  be made a dialog says why and the app goes on. In `--mode=prepare` the shell
  calls `PrepareRun.run`, which loads no class of Compose, Skia, AWT or
  lifecycle (`PrepareRunTest.nothingOfComposeIsLoaded`).
- **Leaving.** `back()` after no dialog took `Key.Escape`: true, a screen went
  back; false, the shell ends the app with 0.
- **Controllers.** `padButton` and `padAxis` get SDL's gamepad events first,
  the pad named by its node (`/dev/input/eventN`). True: the mapping screen
  took it, and nothing else may act on it. `padsChanged()` for each that comes
  or goes.
- **Focus.** `moveFocus` acts in the topmost dialog or menu, else the screen.
- **Content** brings its theme, lifecycle and view model store. The scene
  provides the rest (density, window size, text input).

## Linux's side of the contract

- `next.args`: `GameRun.arguments` with the disc's path (or `none`), then
  `ui=`. Written last, after `ui` and `changes.game`.
- `changes`: taken in by `PrepareRun.run` and by `LinuxApp` as it is made,
  before anything reads `controllers.json` or `mod_choices.json`, then
  deleted.
- `exit library` for a game chosen in the library, `exit frontend` in
  `--mode=prepare`.
- A pad's keys are made and cut as `native/app/linux_pads.c` does. With no
  mapping saved a pad has `LinuxPads.DEFAULTS`, which must equal
  `native/app/pad_sdl.c`'s.
- Who plays as whom (`Controllers.Config.assign`) is `native/app/pad_slots.h`'s
  rule: chosen controllers, the built-in one, the system's numbers, the rest
  in order. Android reports neither of the middle two, so nothing changes
  there.

## Provided games folders

`HAKUX_GAMES` (Thimsy OS sets it) names folders beside the user's own. Those
that exist count as games folders: listed after the stored ones, scanned, and
enough to skip the first start's setup. They are never stored; the settings
show them with no way to remove them.

## Tests

`:shared:jvmTest`: the arguments (every default, every setting changed,
per-game settings, dashboard, savestate, networks, mods), the ui file, the
changes file, the stores (round trip, a file of Android's, a damaged one), the
pads' keys and default mapping, the players' assignment, the provided
folders, `PrepareRun`'s files and its class loading, and `LinuxApp` in a
Compose test scene (a game from the library, settings and back, the file
browser by keys, a captured binding). The hard disk's tests moved along.

`:app` keeps the test of the overlay editor's rows.

## Known differences on Linux

- The theme setting "Default" is dark: there is no night mode to follow.
- English only, as on Android; sizes and dates are written in one form.
- No update check, log export, GPU driver choice or on-screen controls.
- A web address is shown in a dialog: there is no browser to open it.
- A games folder that is away (its drive out) stays in the settings; Android
  drops one whose permission is gone.
- The game's menu tells of its changes through a file, so the app sees them
  when it next starts, not while the game runs.
