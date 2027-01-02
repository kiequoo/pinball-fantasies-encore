#!/bin/sh
# Gets the original games' files into <dest> for the tests and the referee, from the private test-data repository, where
# they are one encrypted archive (made by pack-testdata.sh). Without the two secrets (a fork, a pull request from outside)
# it says so and does nothing, and the build goes on without the files, as it always did.
#   TESTDATA_KEY=<passphrase> TESTDATA_DEPLOY_KEY=<private ssh key> TESTDATA_REPO=<owner/name> tools/ci/fetch-testdata.sh <dest>
# For trying it without GitHub: TESTDATA_SOURCE=<folder holding testdata.tar.enc> in place of the deploy key and the repo.
# Prints the variables the tests take (and appends them to $GITHUB_ENV when that is set).
set -eu
dest=${1:?destination folder}
if [ -z "${TESTDATA_KEY:-}" ] || { [ -z "${TESTDATA_SOURCE:-}" ] && { [ -z "${TESTDATA_DEPLOY_KEY:-}" ] || [ -z "${TESTDATA_REPO:-}" ]; }; }; then
  echo "no test data: the secrets are not there (a fork or an outside pull request?); the tests that need the games' files skip"
  exit 0
fi
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
if [ -n "${TESTDATA_SOURCE:-}" ]; then
  cp "$TESTDATA_SOURCE/testdata.tar.enc" "$work/"
  [ ! -f "$TESTDATA_SOURCE/illusions.tar.enc" ] || cp "$TESTDATA_SOURCE/illusions.tar.enc" "$work/"
else
  install -m 700 -d "$work/ssh"
  printf '%s\n' "$TESTDATA_DEPLOY_KEY" > "$work/ssh/key" && chmod 600 "$work/ssh/key"
  ssh-keyscan github.com > "$work/ssh/known_hosts" 2>/dev/null
  GIT_SSH_COMMAND="ssh -i $work/ssh/key -o IdentitiesOnly=yes -o UserKnownHostsFile=$work/ssh/known_hosts" \
    git clone -q --depth 1 "git@github.com:$TESTDATA_REPO.git" "$work/repo"
  cp "$work/repo/testdata.tar.enc" "$work/"
  [ ! -f "$work/repo/illusions.tar.enc" ] || cp "$work/repo/illusions.tar.enc" "$work/"
fi
mkdir -p "$dest"
# (two steps, not a pipe: a pipe's status is the last command's, which would hide a wrong key)
openssl enc -d -aes-256-cbc -pbkdf2 -pass env:TESTDATA_KEY -in "$work/testdata.tar.enc" -out "$work/testdata.tar.gz"
tar -xzf "$work/testdata.tar.gz" -C "$dest"
# (Pinball Illusions' program file is an archive of its own, 49 MB: the tests of the other games do not wait for it)
if [ -f "$work/illusions.tar.enc" ]; then
  openssl enc -d -aes-256-cbc -pbkdf2 -pass env:TESTDATA_KEY -in "$work/illusions.tar.enc" -out "$work/illusions.tar.gz"
  tar -xzf "$work/illusions.tar.gz" -C "$dest"
fi
dest=$(cd "$dest" && pwd)
vars="TESTDATA_FOUND=1
ENCORE_DATA_1994=$dest/fantasy-1994
ENCORE_DATA_DELUXE=$dest/fantasy-deluxe
ENCORE_DREAMS=$dest/dreams-deluxe
ENCORE_DREAMS_1993=$dest/dreams-1993"
# (an archive made before Dreams 2 has no folder of it: the tests of it skip)
[ ! -d "$dest/dreams-2" ] || vars="$vars
ENCORE_DREAMS2=$dest/dreams-2"
[ ! -d "$dest/illusions" ] || vars="$vars
ENCORE_ILLUSIONS=$dest/illusions"
for d in fantasy-1994 fantasy-deluxe dreams-deluxe dreams-1993; do
  [ -d "$dest/$d" ] || { echo "the archive has no $d" >&2; exit 1; }
done
echo "$vars"
[ -z "${GITHUB_ENV:-}" ] || echo "$vars" >> "$GITHUB_ENV"
