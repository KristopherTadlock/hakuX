# 05: what is on screen in a game, on Linux

## Problem

On Android the menu in a game, the savestates' list, the cheats, who plays as
whom, the frame rate line and the "can't go on" dialog are views of the game's
activity (NativeCoreActivity, SaveStates) over the picture. On Linux the game
program has the display alone: no activity, no Java, no Compose. It has to show
and do the same by itself.

## Parts

| File | What |
|---|---|
| `native/app/ui/menu.c` | the dialogs, with Android's texts: keys in, a box out, the game behind `UiHost`. Pure |
| `native/app/ui/runfile.c` | the files shared with the app: `ui=` and the changes ([01](01-run-contract.md)). Pure |
| `native/app/ui/canvas.c`, `draw.c` | shapes, pictures and text (stb_truetype), then the boxes and lines. Pure, on the CPU |
| `native/app/linux_ui.c` | `UiHost` for the real game: saves and pictures on a thread of their own, what is on screen now |
| `native/app/linux_pads.c`, `pad_map.c`, `pad_slots.h` | pads: player, mapping, rumble; to the game or to the menu |
| `native/app/linux_keys.c` | keyboards, read from evdev: SDL reads them only with a window |
| `hw/xbox/hle/vk/layers.h` | pictures the presenter draws over the frame, in its last pass |

## What it does

- **Opening.** The guide button (unless the pad's mapping uses it), or Escape,
  Back or Menu on a keyboard. Thimsy's "hakuX Menu" sends Escape. The game and
  its sound stand still while a box is open; the Quick Menu's own pause adds to
  it, and either alone keeps the game paused.
- **After it closes** a pad plays again only once everything on it is let go,
  so the button that closed the menu does nothing in the game.
- **Savestates.** Ten slots with their picture and time, as Android's, in the
  same folder and format. A save is written off the main thread. A load starts
  the program again in the same process, the last image left on screen, as a
  title's own reboot does.
- **Cheats and players** go to the changes file, which the app takes over after
  the game. A run that starts again reads its own changes back first.
- **Players.** A controller chosen for a player first. Then Thimsy's own pad is
  player 1, each pad keeps the player it was, then Thimsy's number for it, then
  the order they came in.
- **Lines.** The frame rate, "Building shaders", a savestate's load, a toast.
- **Can't go on.** The reason is on screen until a button, and on stdout as
  `fatal <kind> <why>`.

## Cost

With nothing on screen the presenter does nothing for the layers. A layer is
drawn on the CPU only when it changes (the frame rate twice a second) and copied
once; the last pass, which draws the game's picture anyway, puts it over.

## Differences from Android

- No on-screen controller, so none of its entries.
- Android's Back opens the menu; here it is the guide button too, as a
  handheld's pad has no Back.
- Text is in `HAKUX_FONT`'s letters only (Roboto: Latin, Greek, Cyrillic).
  Without a font the menu can't be read, so the release has one.

## Tests

- `tests/hle/test_linux_ui.c`: the menu's paths, the files, the mappings, the
  text's breaks. `test_linux_rules.c`: the players and the held buffer.
- `tests/hle/ui_shots.c` draws every box and line to pictures, which CI keeps
  (`in-game-menu`).

## To check on a device

The menu over a game on each panel rotation, a save and a load of each kind of
title, two pads with one unplugged, rumble, and that the frame rate with the
line on is what it is with it off.
