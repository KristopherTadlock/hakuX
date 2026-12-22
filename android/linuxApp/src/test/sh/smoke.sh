#!/bin/bash
# The release as it is shipped, started for real with no display: SDL's
# offscreen driver on Mesa's software OpenGL ES.
#   smoke.sh <the release's .tar.gz> <a folder for the pictures and reports>
set -eu
mkdir -p "$2"
out=$(cd "$2" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
tar -C "$work" -xf "$1"
app=$(echo "$work"/hakux-*)
export HAKUX_HOME="$work/home" SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1

# Twice: the first run has no class archive yet, and leaves one.
for run in first second; do
  echo "== the library, $run run"
  HAKUX_WINDOW=640x480 HAKUX_SCRIPT="settle; shot $out/$run-start.png;
    press down; press down; press south; settle; shot $out/$run-pressed.png;
    idle 3000; report $out/$run.txt; quit" "$app/bin/hakux"
  cat "$out/$run.txt"
done
ls -l "$HAKUX_HOME/cache"
ls "$HAKUX_HOME"/cache/classes-library-*.jsa > /dev/null
if cmp -s "$out/second-start.png" "$out/second-pressed.png"; then
  echo "the pad changed nothing on the screen"; exit 1
fi

echo "== a library with a game"
mkdir -p "$work/games"
truncate -s 4M "$work/games/Smoke Test.iso"
HAKUX_GAMES="$work/games" HAKUX_WINDOW=1280x720 HAKUX_SCRIPT="settle; shot $out/library.png; idle 3000; quit" "$app/bin/hakux"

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
