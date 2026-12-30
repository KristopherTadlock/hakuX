#!/bin/bash
# Makes the release's class archives (CDS), lib/classes/<mode>.jsa: what Java
# would write at each mode's first end on the device (hakux.c add_class_archive).
#   ready_classes.sh <the release's folder> <time> <the folder it is installed in>
# Run on arm64, with the release's own Java and options and no display. Java
# refuses an archive when a jar's folder or time is another than when it was made:
# so the release is run from the folder it is for, an empty one until then, and
# every file gets the time given (seconds since 1970). lib/classes/made-for has both.
set -eu
top=$(cd "$1" && pwd) time=$2 app=$3
if [ ! -w "$app" ] || [ -n "$(ls -A "$app")" ]; then
  echo "$app has to be an empty folder of yours: sudo install -d -o \$USER $app"; exit 1
fi
work=$(mktemp -d)
trap 'rm -rf "$work"; find "$app" -mindepth 1 -delete' EXIT
rm -rf "$top/lib/classes"
times() { find "$top" -exec touch -h -d "@$time" {} +; }
times
cp -a "$top/." "$app/"

# A game with a title, a picture, mods and cheats, for the classes that read and show them.
mkdir "$work/games"
python3 - "$work/games/A Game (USA).iso" <<'PY'
import struct, sys
xbe = bytearray(0x3000)
def put(at, *words): struct.pack_into("<%dI" % len(words), xbe, at, *words)
xbe[0:4] = b"XBEH"
put(0x104, 0x10000, 0x1000)                         # base address, the headers' size
put(0x118, 0x10200, 1, 0x10400)                     # certificate, sections, their table
put(0x208, 0x54430006)                              # title ID
xbe[0x20C:0x20C + 12] = "A Game".encode("utf-16-le")
put(0x2A0, 1); put(0x2AC, 6)                        # region, version
put(0x40C, 0x1000, 0x2000, 0x10500)                 # the picture's section: place, size, name
xbe[0x500:0x50A] = b"$$XTIMAGE\0"
put(0x1000, 0x30525058, 0x2000, 0x800, 1, 0, 0, 0x1200, 15 | 15 << 12)  # XPR0: 16x16, linear ARGB
xbe[0x1800:0x1C00] = b"\x20\x80\x20\xff" * 256
disc = bytearray(64 * 2048)
disc[0x10000:0x10014] = b"MICROSOFT*XBOX*MEDIA"
struct.pack_into("<II", disc, 0x10014, 36, 2048)    # the root folder
entry = struct.pack("<HHIIBB", 0, 0, 40, len(xbe), 0x80, 11) + b"default.xbe"
disc[36 * 2048:37 * 2048] = entry.ljust(2048, b"\xff")
disc[40 * 2048:40 * 2048 + len(xbe)] = xbe
open(sys.argv[1], "wb").write(disc)
PY

unset JAVA_TOOL_OPTIONS JDK_JAVA_OPTIONS _JAVA_OPTIONS
export HAKUX_HOME="$work/home" HAKUX_GAMES="$work/games" XDG_RUNTIME_DIR="$work"
export SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1

# The library: the game's menu and its settings, then the app's. South is only
# pressed in the menu and in the top row: on the game it would start it.
HAKUX_WINDOW=640x480 HAKUX_SCRIPT="settle; press down; press down; press down; press north; settle;
  press south; settle; press down; press down; press east; settle;
  press up; press right; press right; press right; press right; press south; settle;
  press down; press down; press down; press down; press east; settle;
  report $work/end; quit" timeout 120 "$app/bin/hakux"
test -f "$work/end"
grep -q "^title=A Game" "$HAKUX_HOME"/files/disc_info/*.info
test -f "$(echo "$HAKUX_HOME"/files/disc_info/*.png)"

# A frontend's game: prepared, and then not started, as there is no display (3).
code=0; timeout 60 "$app/bin/hakux" "$work/games/A Game (USA).iso" || code=$?
test $code -eq 3
test "$(cat "$HAKUX_HOME/cache/run/changes.game")" = 54430006.6

mkdir "$top/lib/classes"
for mode in library prepare; do
  install -m 0644 "$HAKUX_HOME"/cache/classes-$mode-*.jsa "$top/lib/classes/$mode.jsa"
done
echo "$time $app" > "$top/lib/classes/made-for"
times
ls -l "$top/lib/classes"
