#!/bin/sh
# Packs the original games' files that the tests and the referee need into one encrypted archive, for the private
# test-data repository (docs/building.md, "The game files in CI"). Run by hand, by whoever has the games:
#   TESTDATA_KEY=<passphrase> tools/ci/pack-testdata.sh <Fantasies 1994 folder> <Fantasies Deluxe folder> \
#                                                      <Dreams Deluxe folder> <Dreams 1993 folder> <Dreams 2 folder> <out: testdata.tar.enc>
# The folders are what the game keeps after an import (FANTASY, DREAMS, DREAMS2): `--import` into a scratch XDG_DATA_HOME makes them.
# The archive holds one folder for each, as fetch-testdata.sh expects. Nothing readable is left behind.
set -eu
[ $# -eq 6 ] || { sed -n 2,8p "$0" | sed 's/^# \{0,1\}//'; exit 2; }
: "${TESTDATA_KEY:?set TESTDATA_KEY to the passphrase (the Actions secret of the same name)}"
out=$6
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
i=0
for name in fantasy-1994 fantasy-deluxe dreams-deluxe dreams-1993 dreams-2; do
  i=$((i + 1))
  eval "src=\${$i}"
  [ -d "$src" ] || { echo "not a folder: $src" >&2; exit 1; }
  cp -R "$src" "$stage/$name"
done
tar -C "$stage" -czf "$stage/testdata.tar.gz" fantasy-1994 fantasy-deluxe dreams-deluxe dreams-1993 dreams-2
openssl enc -aes-256-cbc -pbkdf2 -salt -pass env:TESTDATA_KEY -in "$stage/testdata.tar.gz" -out "$out"
echo "wrote $out ($(wc -c < "$out") bytes)"
