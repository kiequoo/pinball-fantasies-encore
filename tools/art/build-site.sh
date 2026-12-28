#!/bin/bash
# build-site.sh — builds the static site the game fetches from (GitHub Pages of the art
# repository): the set of HD pictures, and the newest release for the "newer release" notice.
#
#   build-site.sh <pictures> <out> [base]
#
#   <pictures>   a folder of PNGs (what optimize-art.sh made of assets/hd)
#   <out>        the folder to build the site in (emptied first)
#   [base]       the site's address, no trailing slash; default the game's own (siteBase())
#   ART_VERSION  the set's number; default 1000 plus the number of commits that changed
#                assets/hd, so it only grows, and is above the numbers upstream's server used
#   ART_FORMAT   default kArtFormat of src/game/Art.h
#   RELEASE_TAG, RELEASE_URL, RELEASE_BODY
#                the newest release (not a draft), for v1/release; none given, none written
#
# Made here: v1/art (the manifest parseArtSet reads: `version N`, `format N`, then
# `<sha256> <size> <name> <url>` for every picture), art/<sha256>.png (a picture is named for
# its content, so an update fetches only what changed) and v1/release.
set -euo pipefail

from="$1"
out="$2"
root="$(cd "$(dirname "$0")/../.." && pwd)"
base="${3:-$(sed -n 's#.*std::string base = "\(https://[^"]*\)";.*#\1#p' "$root/src/game/Online.cpp")}"
base="${base%/}"
[ -n "$base" ] || { echo "no site address given, and none found in src/game/Online.cpp" >&2; exit 1; }
format="${ART_FORMAT:-$(sed -n 's/^constexpr int kArtFormat = \([0-9]*\);.*/\1/p' "$root/src/game/Art.h")}"
[ -n "$format" ] || { echo "no ART_FORMAT, and none found in src/game/Art.h" >&2; exit 1; }
version="${ART_VERSION:-$((1000 + $(git -C "$root" rev-list --count HEAD -- assets/hd)))}"

shopt -s nullglob
pictures=("$from"/*.png)
[ ${#pictures[@]} -gt 0 ] || { echo "no pictures in $from" >&2; exit 1; }

rm -rf "$out"
mkdir -p "$out/v1" "$out/art"
touch "$out/.nojekyll"
manifest="$out/v1/art"
printf 'version %s\nformat %s\n' "$version" "$format" > "$manifest"
for f in "${pictures[@]}"; do
  name=$(basename "$f")
  hash=$(sha256sum "$f" 2>/dev/null | cut -d' ' -f1 || true)
  [ -n "$hash" ] || hash=$(shasum -a 256 "$f" | cut -d' ' -f1)
  size=$(wc -c < "$f" | tr -d ' ')
  cp "$f" "$out/art/$hash.png"
  printf '%s %s %s %s/art/%s.png\n' "$hash" "$size" "$name" "$base" "$hash" >> "$manifest"
done
echo "art set $version (format $format): ${#pictures[@]} pictures"

# The release notice: the text between <!-- game ... --> in the release's notes, one line a
# row, in the game's letters (A-Z 0-9 space . : - ? >), at most 34 wide and 6 rows.
if [ -n "${RELEASE_TAG:-}" ] && [ -n "${RELEASE_URL:-}" ]; then
  tag="${RELEASE_TAG#v}"
  if [[ "$tag" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    {
      printf 'version %s\nurl %s\n' "$tag" "$RELEASE_URL"
      printf '%s\n' "${RELEASE_BODY:-}" | tr -d '\r' |
        awk '/<!--[ \t]*game[ \t]*$/ {on=1; next} on && /-->/ {exit} on {print}' |
        tr 'a-z' 'A-Z' | sed 's/[^A-Z0-9 .:?>-]//g; s/  */ /g; s/^ //; s/ $//' | cut -c1-34 |
        awk 'NF {started=1} started {print}' | head -n 6 | sed 's/^/line /'
    } > "$out/v1/release"
    echo "release $tag"
  else
    echo "release tag '$RELEASE_TAG' is not x.y.z: no release notice" >&2
  fi
fi
cat > "$out/README.md" <<README
# Pinball Mirage Anthology: the art

What [Pinball Mirage Anthology](https://github.com/kiequoo/pinball-mirage-anthology) fetches:
the remastered pictures (\`v1/art\` and \`art/\`) and the newest release (\`v1/release\`). Built
and force-pushed here by that repository's \`publish-art\` workflow: nothing is edited by hand.

The pictures are under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). The
Pinball Fantasies pictures were redrawn by hand for Pinball Fantasies: Encore! by Pedro Catalão;
the Pinball Dreams pictures were redrawn with an AI image model from the originals.
README
