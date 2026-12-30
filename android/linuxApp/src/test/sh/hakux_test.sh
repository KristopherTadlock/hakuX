#!/bin/bash
# bin/hakux with stand-ins for Java and the game program: which it starts, with
# what, and what it says at the end (docs/linux/design/01-run-contract.md).
#   hakux_test.sh <the hakux program>
set -u
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
app="$work/an install"
mkdir -p "$app/bin" "$app/runtime/bin" "$app/lib/app" "$app/share/hakux" "$work/run"
cp "$1" "$app/bin/hakux"
touch "$app/lib/app/b.jar" "$app/lib/app/a.jar"
printf 'version: 1\n' > "$app/share/hakux/VERSION"
cat > "$app/lib/hakux.jvmopts" <<'OPTS'
# a comment
-Xall
[small]
-Xsmall
[medium]
-Xmedium
[large]
-Xlarge
OPTS

# Each takes a line of its plan: an exit code, "term" (dies of a signal),
# "wait" (ends 0 a second after SIGTERM), or "stubborn" (ignores it).
# "10" writes next.args first, as the app does.
cat > "$work/stand-in" <<'STAND'
#!/bin/bash
name=$1; shift
{ printf '%s' "$name"; printf '|%s' "$@"; printf '\n'; } >> "$WORK/log"
printf '%s' "${LD_PRELOAD-}" > "$WORK/preload.$name"
step=$(head -n 1 "$WORK/plan.$name"); sed -i 1d "$WORK/plan.$name"
case $step in
10) printf '%s\0' "/games/a b.iso" /hdd "title=Tom's" > "$HAKUX_HOME/cache/run/next.args"; exit 10;;
10-without) exit 10;;
term) kill -SEGV $$;;
wait) trap 'sleep 1; echo ended >> "$WORK/log"; exit 0' TERM; echo up >> "$WORK/log"; while :; do sleep 0.1; done;;
stubborn) trap '' TERM; echo up >> "$WORK/log"; while :; do sleep 0.1; done;;
*) exit "$step";;
esac
STAND
chmod +x "$work/stand-in"
printf '#!/bin/bash\nexec "$WORK/stand-in" java "$@"\n' > "$app/runtime/bin/java"
printf '#!/bin/bash\nexec "$WORK/stand-in" game "$@"\n' > "$app/lib/hakux-game"
chmod +x "$app/runtime/bin/java" "$app/lib/hakux-game"

export WORK="$work" HAKUX_HOME="$work/home" XDG_RUNTIME_DIR="$work/run" HAKUX_MEMINFO="$work/meminfo"
printf 'MemTotal:        1010000 kB\n' > "$HAKUX_MEMINFO"
touch "$work/a disc.iso"
failed=0

plan() { : > "$work/log"; printf '%s\n' $1 > "$work/plan.java"; printf '%s\n' $2 > "$work/plan.game"; }
hakux() { "$app/bin/hakux" "$@" 2> "$work/err"; }
start() { "$app/bin/hakux" "$@" 2> "$work/err" & pid=$!; }
is() { # is <what> <expected> <got>
  if [ "$2" = "$3" ]; then echo "ok: $1"; else
    failed=1; echo "FAILED: $1: expected '$2', got '$3'"; cat "$work/err" "$work/log"; fi
}
started() { grep -o '^java\|^game\|--mode=[a-z]*' "$work/log" | tr '\n' ' '; }
until_up() { for _ in $(seq 100); do grep -q "^up" "$work/log" && return; sleep 0.1; done; }

plan "0" ""
hakux; is "the library left" 0 $?
is "only the library ran" "java --mode=library " "$(started)"
is "the jars by name" 1 "$(grep -c "|-cp|$app/lib/app/a.jar:$app/lib/app/b.jar|" "$work/log")"
is "the small tier's options and the common ones" 1 "$(grep -c '|-Xall|-Xsmall|-XX:+AutoCreateSharedArchive|-XX:SharedArchiveFile' "$work/log")"

plan "10 0" "0"
hakux; is "a game from the library" 0 $?
is "the library, the game, the library" "java --mode=library game java --mode=library " "$(started)"
is "the game's arguments whole" "game|/games/a b.iso|/hdd|title=Tom's" "$(grep '^game' "$work/log")"

plan "10 10 0" "term 1"
hakux; is "the library is back after a crash and after a game that did not start" 0 $?

plan "10" "0"
hakux "$work/a disc.iso"; is "one game" 0 $?
is "prepared, played, ended" "java --mode=prepare game " "$(started)"
is "the disc's absolute path" 1 "$(grep -c -- "--mode=prepare|$work/a disc.iso\$" "$work/log")"
plan "10" "0"
(cd "$work" && hakux "a disc.iso"); is "a relative path" 0 $?
is "made absolute" 1 "$(grep -c -- "--mode=prepare|$work/a disc.iso\$" "$work/log")"
plan "10" "0"
hakux dash; is "the dashboard" 0 $?
is "by its name" 1 "$(grep -c -- '--mode=prepare|dash$' "$work/log")"

plan "10" "1"; hakux dash; is "the game could not start" 3 $?
plan "10" "term"; hakux dash; is "the game crashed" 70 $?
plan "1" ""; hakux dash; is "not prepared" 3 $?
plan "10-without" ""; hakux dash; is "prepared without arguments (an old run's are gone)" 3 $?
plan "7" ""; hakux; is "the library crashed" 70 $?
plan "" ""; hakux "$work/none.iso"; is "no such disc" 3 $?
is "nothing was started for it" "" "$(started)"

touch "$HAKUX_HOME/cache/classes-library-00000000.jsa"
plan "0" ""; LD_PRELOAD=libnone-such.so hakux
is "another install's class archive is gone" 0 "$(ls "$HAKUX_HOME/cache" | grep -c 00000000)"
plan "10" "0"; LD_PRELOAD=libnone-such.so hakux dash
is "the environment goes to Java" libnone-such.so "$(cat "$work/preload.java")"
is "the environment goes to the game" libnone-such.so "$(cat "$work/preload.game")"

# The class archives: the release's own where it was made for that folder and the jars' time, else the cache's.
archive() { plan "0" ""; hakux; grep -o -- '|[^|]*AutoCreate[^|]*\||-XX:SharedArchiveFile=[^|]*' "$work/log" | sed "s,$work/,," | tr -d '\n'; }
cached() { ls "$HAKUX_HOME/cache" | grep -c '^classes-'; }
own="|-XX:SharedArchiveFile=an install/lib/classes/library.jsa"
touch -d @1700000000 "$app"/lib/app/*.jar
first=$(archive)
is "none in the release: Java makes one in the cache" 1 "$(grep -c '^|-XX:+AutoCreateSharedArchive|-XX:SharedArchiveFile=home/cache/classes-library-[0-9a-f]*.jsa$' <<< "$first")"
mkdir "$app/lib/classes"; echo "1700000000 $app" > "$app/lib/classes/made-for"
touch "$HAKUX_HOME/cache/classes-library-00000000.jsa"
is "a release without this mode's" "$first" "$(archive)"
touch "$app/lib/classes/library.jsa" "$HAKUX_HOME/cache/classes-library-00000000.jsa"
is "the release's, not to be written" "$own" "$(archive)"
is "the cache's are gone" 0 "$(cached)"
touch -d @1700000001 "$app/lib/app/b.jar"
second=$(archive)
is "a jar with another time: the cache's" 1 "$(grep -c '^|-XX:+Auto.*=home/cache/' <<< "$second")"
is "jars with other times: another archive in the cache" 1 "$([ "$first" != "$second" ]; echo $((1 - $?)))"
touch -d @1700000000 "$app"/lib/app/*.jar
mv "$app" "$work/moved"; app="$work/moved"
moved=$(archive)
is "the install moved: another archive in the cache" 1 "$([ "$first" != "$moved" ] && grep -c '=home/cache/' <<< "$moved")"
mv "$app" "$work/an install"; app="$work/an install"
touch -d @1700000001 "$app"/lib/app/*.jar
is "all jars with another time: the cache's" 1 "$(archive | grep -c '=home/cache/')"
touch -d @1700000000 "$app"/lib/app/*.jar
is "the times put back: the release's" "$own" "$(archive)"
echo "1700000000 /usr/lib/hakux" > "$app/lib/classes/made-for"
is "made for another folder: the cache's" "$first" "$(archive)"
rm "$app/lib/classes/made-for"
is "not said what for: the cache's" "$first" "$(archive)"

for mib in 2000:medium 3700:large; do
  printf 'MemTotal: %d kB\n' $((${mib%:*} * 1024)) > "$HAKUX_MEMINFO"
  plan "0" ""; hakux
  is "${mib%:*} MiB" 1 "$(grep -c -- "|-Xall|-X${mib#*:}|" "$work/log")"
done

plan "wait" ""
start; until_up
"$app/bin/hakux" 2> /dev/null; is "a second one" 4 $?
kill -TERM $pid; wait $pid; is "SIGTERM in the library" 0 $?
is "it ended by itself" 1 "$(grep -c '^ended' "$work/log")"

plan "10 0" "wait"
start; until_up; kill -TERM $pid; wait $pid; is "SIGTERM in a game" 0 $?
is "the game ended by itself, the library stayed away" "java --mode=library game ended" "$(started)$(grep '^ended' "$work/log")"

plan "10" "stubborn"
start dash; until_up; t=$SECONDS; kill -TERM $pid; wait $pid; is "SIGTERM to a game that hangs" 0 $?
t=$((SECONDS - t)); is "killed after 10 s, not much later" 1 $((t >= 9 && t <= 12))

plan "10" "stubborn"
start dash; until_up; kill -KILL $pid; wait $pid 2> /dev/null
is "the lock goes with the supervisor" 0 "$(plan "0" ""; hakux; echo $?)"
pkill -KILL -f "$work/stand-in"

[ $failed = 0 ] && echo "all passed"
exit $failed
