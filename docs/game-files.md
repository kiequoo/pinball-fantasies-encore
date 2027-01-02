# The game files

The engine reads the original's own data, and it takes it from fixed addresses inside the
1994 MS-DOS release, so it needs **exactly** that release: re-releases and cracked copies
differ, and a folder holding one is refused rather than played wrongly. A cracked copy in
particular has a different `INTRO.PRG`, `TABLE1.PRG` and `TABLE2.PRG`.

Every file below is checked against its SHA-256 sum when the game starts:

```
619723e39acc003c64ae5f10159ae9da6192a28642c348f455bac447a1184967  INTRO.PRG
3b897533f11163934b8e4da038143e8f7339224421803ab4108c9d10f0a7bb4a  TABLE1.PRG
37019f7bd41d896a8f5a6383a2dffc3b3e4fc63fdf1aec1cc15db99110e581eb  TABLE2.PRG
da83ef5a7a471e6a6ad759126907076c81e92ffde6dec8e3de8e6052c6a98858  TABLE3.PRG
88f63edd4c7b50bd057397016d7aa962f0ed1c858f4a746f1ccf976f67494ebf  TABLE4.PRG
aa5003c275b494062f37f44e8c77105b8a420555f4bd6ff53d7698f89c540f21  MOD2.MOD
a0877e4372abe64b70d9e361bf257ea5a84c948771f0eace3433d5f6399060b5  TABLE1.MOD
728629c54311386781271308e181ac0435f0582e90870accff0a42270d467529  TABLE2.MOD
fb7bfd1c96a462cb03999d2e6f843a20d3de69ba05fcbd384a9f1c131b9a563a  TABLE3.MOD
31ad7e671ae77c07c3d075e2f1fecd3d918fd921fa23acd9a1b0b6fc07fbbcea  TABLE4.MOD
```

`INTRO.MOD` is needed as well but is not checked: the DOS game rewrites it as part of its
copy protection, so no two copies agree.

Either game alone is enough to start the game. The game neither includes nor downloads them. Where to put them is in the [README](../README.md);
to point the game at another folder,
`--data <dir>` ([building.md](building.md#command-line)).

## Importing a copy, and the releases that are known

Rather than putting the files in place by hand, let the game do it. With no game files it opens an
**import screen** in its own window (nothing to download first): the places to start from (the folder
looked in last, home, downloads, GOG Games, mounted drives, the game's own folder), then a folder at a
time, listing folders and the files that could be a source (`.sh`, `.exe`, `.zip`, `.iso`, `.bin`,
`.img`, `.cue`, `.gog`). `IMPORT THIS FOLDER` takes the folder as it is. Up/down move, Enter or A takes,
Escape or B goes back, left/right or L1/R1 page; it is all drawn by the game, so a controller does
everything. A result page names each release found and what came of it. The same screen opens later
from MORE OPTIONS › SYSTEM › IMPORT GAME FILES, and what was added (Pinball Dreams, say) is in the menu
when it closes. `--import <path>` does the same without the screen, and so does dropping the folder,
zip, disc image or GOG installer on the window. The game looks inside whatever it is
given, as far as it goes (an installer holds a disc image holds the files), and tells releases
apart by the SHA-256 of their files, never by their names. A folder it has already put a copy in
is not overwritten. A copy that is not whole is named: which release it looks like, and which files
are missing or have other contents. GOG's installer is not needed after it has run: the game
reads the folder it installed too.

| Release | Plays? |
| --- | --- |
| Pinball Fantasies, DOS 1994 | yes |
| Pinball Dreams, DOS 1993 | yes |
| Pinball Fantasies Deluxe (GOG, `PFD/FANTASY`) | yes: the same tables, rebuilt (see below). The first slide of the intro, the publisher's, is another picture there and is left out |
| Pinball Dreams Deluxe (GOG, `DREAMS1/` and `DELUXE/SELECT.VGA`) | yes: `PD.EXE` is a rebuild (77 KB, against 519 KB) with another layout of its data, put back in the 1993 one when it is loaded (see below). The tables' files are the 1993 ones |
| Pinball Dreams 2 (GOG, `DREAMS2/`) | yes, as a release of its own: import its `DREAMS2/` folder (`PD2.EXE` with its four tables, put in the 1993 layout by `Pd2.inc` when loaded); it is not made from 1993 or Deluxe files, and shows only when that folder is there |
| Pinball Illusions (GOG) | recognised only: a single `ILLUSION.EXE`, which this game does not play |

**How Dreams Deluxe plays.** The Dreams engine reads `PD.EXE`'s data segment at the 1993 addresses.
Deluxe's is the same game rebuilt with 39,600 bytes in place of 40,816 and the tables moved, so
`re/genpd.py` lines the two up (the code says where some variables went; the bytes between them are
matched) and writes `src/engine/dreams/PdDeluxe.inc`: the stretches that moved, the words that hold
addresses (read as 1993's), where Deluxe keeps its sound lists and the ball's picture. At load the
Deluxe data is laid out as 1993's and everything else is shared. Differences kept, since GOG's is the
reference: the jingle lists (the plunger's tune is a new place in each `LEVEL*.MOD`), the effects'
samples, and `SELECT.VGA` in place of `PDTIT.VGA` for the table banners. The tunes of the demo and
the high-score table and the effects' period have no list that could be found in Deluxe, so 1993's
are used. `ENCORE_DREAMS` takes either release in the tests.

**How Fantasies Deluxe plays.** Its tables are the 1994 programs rebuilt (TLINK 5.0 for 3.0) from
the same source with small changes, and linked with their parts in another order (the frame table
first, the code last). The art and music are the same bytes. The engine keeps the 1994 program's
addresses and goes through a second map to the Deluxe one (`src/engine/table/MapsDeluxe.inc`,
written by `re/gendeluxe.py` from a line-up of the two programs' instructions); the menu's
`INTRO.PRG` is put back in the 1994 layout when it is loaded (`IntroDeluxe.inc`, `re/genintro.py`).
All 16 kept recordings (`tests/recordings`) play again on it to the same scores, initials and
events as on the 1994 files. What the rebuild changed in behaviour:

- The program no longer checks its own code for changes (the jump after the checksum in
  `newGame` is gone), so a game always counts as played on the unmodified code.
- The launcher answers two more services (`int 65h`, AX=0300 and 0400: the drive the game is on,
  and a read of a file there), which look like plumbing for the CD's audio tracks.
- `INTRO.PRG` is 28 KB smaller: its first slide is a different picture, and its data and code
  moved.

The table of releases and their hashes is `src/data/Releases.cpp`: a new release is a few lines
there. Where GOG sells them: the [Pinball Gold Pack](https://www.gog.com/en/game/pinball_gold_pack).

What a scan will not do, so that a folder of other things is safe to point it at: it reads no
file larger than 512 MB whole (a note says which it left out), stops reading after 2 GB in all,
follows no link out of the folder, and never writes anything outside the game's own folder.

