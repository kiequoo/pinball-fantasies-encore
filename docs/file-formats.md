# Original file formats

Everything below was established by reading the 1994 PC binaries. Offsets are given for
`TABLE1.PRG`; the other tables use the same block types in a slightly different order,
which is why `TableData` classifies blocks by size and signature rather than by position.

## Executables (`INTRO.PRG`, `TABLEn.PRG`)

16-bit MZ executables. We never execute them; the relocation table gives every segment value
the code references, and sorting those values yields the exact block map of the file
(`MzImage::segments()`). File offset = header size (512 bytes for the tables, 1024 for
`INTRO.PRG`) + segment × 16.

Block sequence of a table executable:

| Block | Size | Content |
| --- | --- | --- |
| code | ~40 KB | Engine + table logic, DMD strings near the end |
| shared code | 5248 B | Score/decimal helpers, far-called |
| frame table | ~55 KB | Animation / frame directory (see gfx notes) |
| data segment | ~27 KB | Variables with initial values, element tables, flipper records |
| sprite bank | 45–62 KB | Sprite directory + pixel data |
| ball graphics | 24448 B | Ball sprite data and background save area |
| ramp mask | 24192 B | Upper-level region data |
| collision masks | 3 × 23040 B | 320×576 1-bpp: walls, dynamic elements, ramps |
| flipper stacks | 2 × 9760 B + one smaller | Rotated flipper frames as 1-bpp masks, 64 px (8 B/row) or 48 px (6 B/row) wide |
| image strips | 4 × IFF `FORM PBM ` | 320×144 each, top to bottom = the 320×576 playfield |
| occlusion masks | 3 × 23040 B | 320×576 1-bpp, copied to VRAM by the original for ball compositing |
| small images | 1760 B, 230 B | 8-bit pixel data |

## Pictures

Deluxe Paint IFF. `PBM ` forms are chunky 8-bit with ByteRun1 compression and rows padded
to an even width; `ILBM` forms (intro screens) are planar. Every strip carries a 256-colour
`CMAP` and 16 `CRNG` colour-cycling ranges. `TABLE4.PRG` strip 3 has a corrupt height field
(1219); the decoder derives the true height from the compressed body length.

## Masks

Rows of 40 bytes for 320 pixels, most significant bit first, 1 = solid.

## Music and sound effects

ProTracker `M.K.` modules, 4 channels. Sound effects are samples inside each table's
module (e.g. `BUMPER`, `FLIPPERUPP`, `NEWBALL2`, `UPPSKUTARE` in `TABLE1.MOD`); the original
plays them through the music replayer on one of the four channels, and so do we.

## High scores (`TABLEn.HI`)

64 bytes: four entries of 16 bytes. Bytes 0–11 are the twelve decimal digits of the score,
one digit per byte, most significant first; bytes 12–14 are the three-letter name; byte 15
is zero. The defaults differ per table (`Config::defaults` in `src/game/Config.cpp`): Party Land
TSP 50,000,000 · ICE 25,000,000 · ANY 10,000,000 · J L 5,000,000; Speed Devils TSP 100,000,000 ·
J L 50,000,000 · ICE 25,000,000 · ANY 10,000,000; Billion Dollar Gameshow TSP 50,000,000 ·
ANY 25,000,000 · J L 10,000,000 · ICE 5,000,000; Stones 'n Bones TSP 100,000,000 · ICE 50,000,000 ·
ANY 25,000,000 · J L 10,000,000.

## The long list of best scores (`scores.txt`)

This anthology's own, beside the four of `TABLEn.HI` and never in their place: ten scores a table, in `src/game/ScoreList.{h,cpp}`
(`ScoreBook`). Plain text, one line a score, in order, written after every game and safe to edit with the game closed:

    # Best scores: table (1-8), list (PC or AMIGA), score, "initials", date. ...
    1 PC 000000123456 "RDX" 2026-12-31
    5 AMIGA 000000002000 "TSP" -

The table is numbered as `Config::highScores` is (Fantasies' four, then Dreams'); the score is twelve digits; the initials are
always three characters, between quotes; the date is `-` for a score carried over from the four. The PC's physics and the Amiga's
have a list each (the games differ, and comparing them is unfair). A line that cannot be read is passed over, and a file out
of order is put in order. Without the file (the first run) each table's PC list begins as its `TABLEn.HI`, and its Amiga list
as the four the game is made with, never a player's own PC scores. `TABLEn.HI` was not extended because this app's reader and the tables'
insert code take exactly 64 bytes, the DOS programs very likely do too (not checked: a longer file might be cut back to 64 bytes by
them), and it has no place for a date or the second list.

## Configuration (`PINBALL.CFG`)

Six bytes written by the original setup program; meaning documented in
[engine-system.md](engine-system.md#pinballcfg-six-bytes).

## Recordings (`.RPL`)

This version's own: every game played is kept as one, in `replays/` beside the high scores,
named `FANTASY-<table>-<initials>-[<tag>-]<score>-<when>.RPL` (the table as `PARTYLND`,
`SPDDEVLS`, `GAMESHOW` or `STONBONE`; `---` for initials not typed; the tag is the online
server's). A recording holds what the game started from and what was pressed, not what
happened: played again, it comes to the same end (`src/engine/game/Recording.cpp`). Numbers are
little-endian; scores are twelve bytes, one decimal digit each, most significant first.

| Bytes | What |
| --- | --- |
| 4 | `PFRP` |
| 2 | format, now 3 (4 for a game played on the Amiga's physics, which has one byte more, after mono: 1; those are never sent online): raised whenever a recording would no longer play back the same |
| 1 | table, 0 to 3 |
| 8 | seed: every chance in the game is drawn from it |
| 6 | options: balls (3 or 5), angle (0 low, 1 high, 2 higher), scrolling, screen size (always written as normal and ignored: the viewer's own is used), music off, mono |
| 7 | what the game took over from the table it was started on: no tilt, the other pace, balls, and where the screen was looking (two 16-bit numbers) |
| 4 × 15 | the high scores the table started with: score and three letters each |
| 4 | frames |
| 4, then each | events: frames since the one before (seven bits a byte, low first, the top bit set on all but the last), kind (0 key down, 1 key up, 2 music), and a key (1 byte) or the music's state (4 bytes) |
| 4, then each | games: last frame (4), quit before the end (1), number of players (1), their scores, initials (3) |

## GOG's installers (`gog_*.sh`) and the folder they install

What the importer opens (`src/core/Zip.cpp`, `src/core/CdImage.cpp`, `src/data/Scanner.cpp`); nothing in it
is run.

- **The installer** is a shell script with a zip appended. The zip's offsets count from where it
  begins, not from the start of the file, so a reader finds the start from where the directory ends.
  Inside: `data/noarch/data/game.gog` (the game), `game.ins` (a cue sheet), `MUSIC/TrackNN.ogg` (the
  disc's audio tracks, as Ogg Vorbis), and DOSBox with its start script, which are not used.
- **`game.gog`** is a CD image: raw sectors of 2352 bytes (mode 2, form 1: 16 bytes of sync and
  header, 8 of subheader, then 2048 bytes of data), holding an ISO 9660 disc. A plain `.iso` has
  2048-byte sectors. The volume descriptor is in sector 16; its root folder record is at byte 156.
  The importer reads the files, not the audio.
- **The installed folder** (`~/GOG Games/<game>/` on Linux) keeps the same `game.gog` next to the
  start script, so the installer is not needed once the game is installed.
- What the discs hold, by release, is in [game-files.md](game-files.md).

