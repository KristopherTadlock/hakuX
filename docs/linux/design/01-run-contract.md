# hakuX on Linux: the run contract

Who starts what, and what passes between the app (Kotlin, shared with
Android) and the game program (C). Both sides are written against this file.

## Programs

| Program | What |
|---|---|
| `bin/hakux` | The supervisor (C). Starts the app or the game, one at a time, and passes SIGTERM on. |
| the app | `runtime/bin/java ... --mode=library` (the screens) or `--mode=prepare` (no window: a game's arguments only). |
| `lib/hakux-game` | One game a run (`native/app/linux_main.c`), with its own in-game menu. |

The app and the game never run together: the Java process has ended, and its
memory is free, before the game starts.

```
hakux                    the library
hakux <disc image>       this game, then the program ends
hakux dash               the dashboard, then the program ends
```

`hakux <disc>`: prepare, the game, end. `hakux`: the library; a game chosen
there: the library ends with 10, the game runs, the library starts again.

## Exit codes

| From | Code | Meaning |
|---|---|---|
| the app | 0 | leave |
| | 10 | run the game in `next.args` |
| the game | 0 | it ended (SIGTERM, Exit, or the title left) |
| | 1 | it could not start or go on; it has said why on screen |
| `hakux` | 0 | a normal end |
| | 3 | the game did not start (the game's 1, or prepare failed) |
| | 4 | another `hakux` runs |
| | 70 | a program crashed |

## Folders

`HAKUX_HOME` (else `$XDG_DATA_HOME/hakux`, else `~/.local/share/hakux`):

| Folder | Android's |
|---|---|
| `files/` | `filesDir`: `native/hdd`, `native/states`, `controllers.json`, `mod_choices.json`, ... |
| `shared_prefs/` | `shared_prefs/`: one file a store, the same names, keys and types |
| `cache/` | `cacheDir`, and `cache/run/`: this contract's files |

A disc's "URI" on Linux is its absolute path.

## `cache/run/next.args`

The game's arguments, each ended by a NUL: the disc's path or `none`, the hard
disk's folder, then the options `NativeCoreActivity.getArguments` gives on
Android, without `vkdriver=`, and `ui=<file>`: the next section's file.

## The `ui=` file

UTF-8 lines, fields separated by a tab (tabs and line ends in names become
spaces). Unknown lines are skipped. All are optional.

```
exit      library | frontend            the menu's last entry: "Exit to library" or "Exit"
theme     dark | light
fps       0 | 1                         the frame rate line (show_fps)
states    <folder>                      the game's savestates: slotN.hxs, slotN.jpg
changes   <file>                        where the game writes what its menu changed
player    <1-4>  auto | device | off  <unit key>  <name>
profile   <unit or model key>  <left dead zone>  <right dead zone>  <threshold>
bind      <XInput name>  <binding> [<binding>...]     of the profile above
```

The cheats are the manifest's (`mods=`), whose `cheat` lines have the names.

**Controllers.** A device is `/dev/input/eventN` with, from
`/sys/class/input/eventN/device`: `id/vendor`, `id/product`, `name`, `uniq`.

- model key: `m:<vendor>:<product>:<name>` (four hex digits each)
- unit key: `u:<vendor>:<product>:<uniq, or name when it has none>`

A binding is Android's encoding (`k<code>`, `a<axis>+`, `a<axis>-`) with SDL's
numbers for Android's: `SDL_GamepadButton` and `SDL_GamepadAxis` (the same in
SDL2 and SDL3 for the buttons 0-14 and all axes). A controller with no profile
plays with the default mapping, `nc_pad_read_sdl`'s, which is Android's
`Controllers.defaults`.

## The changes file

Written whole and renamed into place at each change, the latest choices only:

```
cheat     0 | 1  <name>
player    <1-4>  auto | device | off  <unit key>  <name>
```

The app takes it into `mod_choices.json` and `controllers.json` before
anything reads those, at its next start in either mode, and deletes it. The
cheats belong to the game named by `cache/run/changes.game` (the game key),
which the app writes with `next.args`.

## Environment

`docs/linux/README.md` has the game's. `bin/hakux` passes its own environment
on as it is; under Thimsy that includes `LD_PRELOAD` with the plane hook.
