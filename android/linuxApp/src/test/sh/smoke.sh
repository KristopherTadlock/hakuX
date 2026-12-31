#!/bin/bash
# The release as it is shipped, started for real with no display: SDL's
# offscreen driver on Mesa's software OpenGL ES.
#   smoke.sh <the release's .tar.gz> <a folder for the pictures and reports>
set -eu
mkdir -p "$2"
out=$(cd "$2" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# Where its class archives are for: an empty folder of ours (dist/ready_classes.sh).
read -r _ app < <(tar -xOf "$1" --wildcards '*/lib/classes/made-for')
if [ ! -w "$app" ] || [ -n "$(ls -A "$app")" ]; then echo "$app isn't an empty folder of ours"; exit 1; fi
trap 'rm -rf "$work"; find "$app" -mindepth 1 -delete' EXIT
tar -C "$app" --strip-components=1 -xf "$1"
export HAKUX_HOME="$work/home" SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1

# Twice: from the release's class archive both times, and none is left in the cache.
for run in first second; do
  echo "== the library, $run run"
  HAKUX_WINDOW=640x480 HAKUX_SCRIPT="settle; shot $out/$run-start.png;
    press down; press down; press south; settle; shot $out/$run-pressed.png;
    idle 3000; report $out/$run.txt; quit" "$app/bin/hakux"
  cat "$out/$run.txt"
done
ls -l "$HAKUX_HOME/cache" "$app/lib/classes"
if ls "$HAKUX_HOME"/cache/classes-*.jsa 2> /dev/null; then echo "a class archive was made again"; exit 1; fi
if cmp -s "$out/second-start.png" "$out/second-pressed.png"; then
  echo "the pad changed nothing on the screen"; exit 1
fi

echo "== a library with a game"
mkdir -p "$work/games"
truncate -s 4M "$work/games/Smoke Test.iso"
HAKUX_GAMES="$work/games" HAKUX_WINDOW=1280x720 HAKUX_SCRIPT="settle; shot $out/library.png; idle 3000; quit" "$app/bin/hakux"

# A disc with a certificate: its tile has the line with the game's numbers. And no font from the system,
# as on a handheld without the one Compose would ask for: the app has to do with its own.
echo "== a disc's numbers, on a system without fonts"
mkdir -p "$work/disc" "$work/nofonts"
python3 - "$work/disc/Disc.iso" <<'EOF'
import struct, sys
xbe = bytearray(0x1000); xbe[0:4] = b"XBEH"
struct.pack_into("<II", xbe, 0x104, 0x10000, 0x1000)      # base address, size of the headers
struct.pack_into("<I", xbe, 0x118, 0x10200)               # the certificate
struct.pack_into("<I", xbe, 0x208, 0x53450036)            # title ID
xbe[0x20C:0x20C + 8] = "Disc".encode("utf-16-le")
struct.pack_into("<II", xbe, 0x2A0, 1, 0)                 # region
struct.pack_into("<I", xbe, 0x2AC, 2)                     # version
entry = struct.pack("<HHIIBB", 0, 0, 40, len(xbe), 0x80, 11) + b"default.xbe"
disc = bytearray(64 * 2048)
disc[0x10000:0x10014] = b"MICROSOFT*XBOX*MEDIA"
struct.pack_into("<II", disc, 0x10014, 36, 2048)          # the root folder
disc[36 * 2048:37 * 2048] = entry.ljust(2048, b"\xff")
disc[40 * 2048:42 * 2048] = xbe
open(sys.argv[1], "wb").write(disc)
EOF
echo "<fontconfig><cachedir>$work/nofonts</cachedir></fontconfig>" > "$work/nofonts/fonts.conf"
FONTCONFIG_FILE="$work/nofonts/fonts.conf" HAKUX_GAMES="$work/disc" HAKUX_WINDOW=640x480 \
  HAKUX_SCRIPT="settle; idle 2000; shot $out/disc.png; quit" "$app/bin/hakux"
grep -rq "^title=Disc" "$HAKUX_HOME/files/disc_info"

# No display here: the game program starts, says so and ends (3: the game didn't start).
echo "== a game, as a frontend starts it"
code=0; "$app/bin/hakux" "$work/games/Smoke Test.iso" > "$out/game.txt" 2>&1 || code=$?
cat "$out/game.txt"
test $code -eq 3
grep -q "^fatal " "$out/game.txt"

echo "== a portrait panel, turned by the app"
HAKUX_WINDOW=720x1280 HAKUX_ROTATION=90 HAKUX_SCRIPT="settle; shot $out/turned.png; quit" "$app/bin/hakux"

echo "== SIGTERM"
HAKUX_WINDOW=640x480 "$app/bin/hakux" & pid=$!
sleep 5
kill -TERM $pid
wait $pid

# Java's own word on the class archives. _JAVA_OPTIONS come after the app's:
# with -Xshare:on it doesn't start when it refuses one.
#   java_reads <name> <0, or 1: most classes come from the mode's archive> <hakux's arguments>
java_reads() {
  local name=$1 want=$2 code=0; shift 2
  _JAVA_OPTIONS="-Xshare:$([ $want = 1 ] && echo on || echo auto) -Xlog:class+load:file=$out/classes-$name.txt" \
    HAKUX_WINDOW=640x480 HAKUX_SCRIPT="settle; quit" "$app/bin/hakux" "$@" > "$out/java-$name.txt" 2>&1 || code=$?
  local top other
  top=$(grep -c 'source: shared objects file (top)' "$out/classes-$name.txt" || true)
  other=$(grep -c 'source: \(file\|jrt\):' "$out/classes-$name.txt" || true)
  echo "$name: exit code $code, $top classes from the archive, $other from jars"
  if [ $((top > 100 && top > 10 * other)) != $want ]; then cat "$out/java-$name.txt"; exit 1; fi
}
for tier in small medium large; do
  echo "== the class archives, $tier"
  HAKUX_TIER=$tier java_reads library-$tier 1
  HAKUX_TIER=$tier java_reads prepare-$tier 1 "$work/games/Smoke Test.iso"
done

# Jars with another time, as an image may give them: the first run starts
# without an archive and leaves one, the second uses it.
echo "== another time"
find "$app/lib/app" -name '*.jar' -exec touch -d @1700000000 {} +
java_reads other-first 0
ls "$HAKUX_HOME"/cache/classes-library-*.jsa
java_reads other-second 1
