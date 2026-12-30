#!/bin/sh
# Plays every kept Dreams recording beside PD.EXE and fails if any of them differs (docs/dreams.md, "A recorded game
# beside PD.EXE"). A game takes about two minutes, so they run together.
#   tools/oracle/check-dreams-replays.sh <build dir> <Deluxe folder> <1993 folder>
# A folder that is not given is not checked: a recording is only played against the PD.EXE of its own rules.
set -u
build=${1:?build directory}; deluxe=${2:-}; classic=${3:-}
here=$(cd "$(dirname "$0")/../.." && pwd)
out=$(mktemp -d); n=0
run() { # folder pattern
  for f in "$here"/tests/recordings/dreams/$2; do
    n=$((n + 1)); ORACLE_LIMIT=60000000 "$build/encore-oracle-dreams" "$1" --replay --all "$f" > "$out/$n.txt" 2>&1 &
  done
}
[ -n "$deluxe" ] && run "$deluxe" '*DELUXE.RPL'
[ -n "$classic" ] && run "$classic" '*1993.RPL'
wait
bad=0
for t in "$out"/*.txt; do
  if grep -q '^the same' "$t"; then echo "same:      $(head -1 "$t")"; else echo "DIFFERENT: $(head -1 "$t")"; bad=1; fi
done
rm -rf "$out"
exit $bad
