# The Amiga version against this one

Working notes. This repo is built from the PC (DOS) game; this file records what the Amiga
Pinball Dreams does differently, so it can be added as a choice for the player.

## Getting at the Amiga game

- Source: IPF images of Pinball Dreams (Europe) (2 disks) and Pinball Fantasies (Europe) (AGA)
  (4 disks).
- IPF needs SPS's `libcapsimg` to read. `disk-analyse` (keirf/disk-utilities, built in a scratch
  directory, not kept here) turns an IPF into an ADF, with `-c .../formats -f "Pinball Dreams"`.
- Tools that worked (all in a scratch directory, nothing kept in the repo):
  - `capsimg` (FrodeSolheim/capsimg): `./bootstrap && ./configure && make` gives
    `libcapsimage.so.5.1`; copy it as `libcapsimage.so` **and link it as `libcapsimage.so.5`** on
    `LD_LIBRARY_PATH` (`disk-analyse` asks for `libcapsimage.so.5` or `.so.4` by name; with only
    `libcapsimage.so` it says "Unable to open libcapsimage.so.5 or libcapsimage.so.4" under `-v`,
    and otherwise just "Failed to probe input file"). `re/amiga/setup.sh` does not make that link.
  - `disk-analyse`: **build it with `make caps=y`**, or it cannot read IPF at all ("Failed to probe
    input file"). Run it with `-c disk-analyse/formats -f "Pinball Dreams"` (or `"Pinball Fantasies AGA"`).
  - `amitools` (pip) for `xdftool <adf> unpack <dir>`; `capstone` (pip) has an m68k disassembler.

## How to resume (read this first)

Everything made from the game's files stays out of the repo (see `.gitignore`). The tools do not:

    re/amiga/setup.sh <work dir> <dir holding the 6 IPF files>

rebuilds, in the work directory: `capsimg`, `disk-analyse` (built `caps=y`), the ADFs, the files
unpacked from the Fantasies disks (`x/pfa1..4`), Ghidra 12.0.1 with BartmanAbyss's Amiga
extension, and for each Fantasies table a Ghidra import plus its decompiled C (`pa.c` Party
Land, `pb.c` Speed Devils, `pc.c` Gameshow, `pd.c` Stones 'n' Bones, with `.funcs` lists).
Also here: `hunks.py` (reads an Amiga hunk file), `m68dis.py` (a plain capstone listing),
`ExportC.java` (the Ghidra script), `messages_vs_pc.py` (the message comparison below; it wants
`PCDIR` set to the folder with the PC `TABLE?.PRG`).

**Ghidra addresses**: the loader places the code hunk at `0x21f000`, so a file offset in hunk 0
is `0x21f000 + offset` (messages at file `0x23422` are Ghidra `0x242422`). Ghidra 12.0.1 only:
the extension is built for that version.

**Pitfalls met**: `disk-analyse` without `caps=y` says "Failed to probe input file"; a script
called `dis.py` shadows Python's own `dis` module and breaks `capstone`; Ghidra finds only 383
functions in Party Land's 303 KB of hunk 0 (14 KB of code, the rest is data among it), so
unreached code needs `Disassemble` by hand from the tables of pointers.

**Where the work stands** is the last section of this file, "Log". Add to it as you go.

Nothing here covers the Amiga game's front-end (the table-select screen and its side panel):
the work so far is the tables' code. A search of the unpacked Fantasies files for the text `ILBM`
found nothing, which says only that no plain IFF picture is stored under that tag; the pictures
may be in the `pinfile?.dat` hunks in another form, or drawn by code. Looking at the screen
itself needs an emulator (not set up here: it needs a Kickstart ROM).

**What the menu looks like on the original A500 release** (seen in RetroArch with the PUAE core,
`Pinball Fantasies (Europe)`, four `.ipf` disks): the side panel holds only the Digital Illusions
logo in a framed box at the top, a dithered strip, the rotated "Pinball Fantasies" title in the
middle, and the 21st Century Entertainment logo in a framed box at the bottom. There is no
Frontline Design logo. The spacing is not even either: the two boxes sit at the top and bottom
edges and the title floats between them (roughly 90 px above it and 120 px below, of 1,350). The
AGA and USA releases boot to a text loader instead (press 1 to 4), so only the A500 one shows the
graphical menu.

**Loading `.ipf` disks in RetroArch:** PUAE reads IPF only if the `capsimg` library is in the
system (BIOS) folder as `capsimg.so`; without it the game stays on Kickstart's "insert disk" hand.
The `libcapsimage.so.5.1` built for `disk-analyse` (see `re/amiga/setup.sh`) works when copied
there under that name. Also unbind RetroArch's keyboard-to-pad keys (a, x, z, s, q, w, Enter, right Shift)
or letters will not type in the AGA copy-protection prompt.

## What is on the disks

**Pinball Fantasies (Europe) (AGA)**, 4 disks, plain AmigaDOS (FFS):

| disk | files |
|---|---|
| 1 | `pinball` (6.7 KB loader), `pinfileb.dat` (810 KB), libs, startup sequence |
| 2 | `pinfilea.dat` (826 KB), installer |
| 3 | `pinfilec.dat` (833 KB) |
| 4 | `pinfiled.dat` (750 KB) |

The four `pinfile?.dat` are Amiga hunk executables (`000003f3`), three hunks each, the first
a code hunk of about 290 KB: one per table. Not packed.

**Pinball Dreams (Europe)**, 2 disks, a custom trackloader (not AmigaDOS): disk 1 holds raw code
and data in custom tracks (`Pinball Dreams` track type, `libdisk/format/amiga/pinball_dreams.c`),
disk 2 is mostly filler. Harder to take apart than Fantasies; its code has to be found on the
raw tracks.

## Prior work (searched 2026-12-18)

- No published disassembly or source of Amiga Pinball Dreams or Fantasies turned up.
- Tools others use for Amiga code: Ghidra with `ghidra_amiga_ldr` (BartmanAbyss's fork is newer),
  IRA, Peasauce, resrc4, `amitools`. See https://tetracorp.github.io/guide/reverse-engineering-amiga.html
  and https://tetracorp.github.io/guide/intro-amiga-ghidra.html. Notes on the Amiga game's
  oddities: https://tcrf.net/Pinball_Dreams_(Amiga).
- libretro PUAE (https://docs.libretro.com/library/puae/) is the emulator core to use if a
  running trace is wanted, in the way `tools/oracle` is used for DOS. `puae_libretro.so` is not
  installed here yet.

## First finding: the two games' messages differ, so their rules do

Amiga Fantasies (AGA, 1993) against `TABLE?.PRG` of PC Fantasies Deluxe (1996). The Amiga's text
is ASCII with `_` for a space; the PC's is ASCII. Tables: `pinfilea`=Party Land (TABLE1),
`pinfileb`=Speed Devils (TABLE2), `pinfilec`=Gameshow (TABLE3), `pinfiled`=Stones 'n' Bones
(TABLE4). Text only shows where the rules differ; it is a pointer, not the proof. Selected
differences (a message on one side and not the other):

| | Amiga | PC |
|---|---|---|
| all tables: cheat | `YOU WILL NOW GET 5 BALLS INSTEAD OF 3` | `YOU WILL NOW GET 7 BALLS DUDE` |
| all tables: tilt | `THE TILT FUNCTION IS NOW DEACTIVATED` | `THE TILT FEATURE IS NOW DISABLED` |
| all tables: bonus | `X2 DOUBLE BONUS X2`, `DOUBLE BONUS ->`, `DOUBLE SCORE ->`, `GET BONUS MULTIPLIER` | `X9 DOUBLE BONUS X9` |
| all tables | `PUSH TABLE WITH SPACE`, `P PAUSES THE GAME`, mouse/Amiga key hints | none |
| Party Land | `ALL TARGETS SCORE`, `LOOPS AND TRAPS SCORE`, `CRAZY LETTER IS LIT`, `CYCLONES X 10` | `CYCLONES X` |
| Speed Devils | `LITES THE JUMP`, `JUMP JUMP JUMP JUMP`, `OFF ROAD TOTAL` | `87 LITES OFF ROAD`, `MILES X`, `TURBOMODE TOTAL` |
| Gameshow | `ALL RAMPS SCORES`, `ALL TARGETS SCORES 50`, `ROUND WE GO`, `EXTRA BALL IS LIT` | `SKILLS X`, `A NICE 5 MILLION DOLLAR BOAT`, `89 LITES EXTRA BALL` |
| Stones 'n' Bones | `ENTER THE VAULT FOR`, `LITES 5 MILLIONS`, `ALL RAMPS AND TRAPS SCORE` | `LOOP COMBO`, `HOLD BONUS`, `GHOST HUNT TOTAL`, `SCREAMS X` |

Caution: the PC release here is the 1995/96 one and the Amiga's is 1993, so some differences
may be revisions of the game, not Amiga against PC. The Amiga's credits text says the source
is "about 13000 lines, each table adds about 3000" and the ball is "recalculated 200 times per
second" with "5 different materials".

## What a selectable Amiga mode would take (the plan; what was built is at the end)

1. The rules in this engine are PC x86 code written out again by hand, over the PC's data
   segment, and checked against a referee that runs the PC programs. The Amiga's are 68000 code
   over Amiga data. Each table's rules would have to be read from the 68000 listing and written
   again, as a second rules class beside each table's, and the player must supply the Amiga
   files (like the PC ones).
2. A 68000 referee, like `tools/oracle`, to check the rewrite: an emulator core (libretro PUAE,
   or Musashi) wrapped the way `Machine.cpp` wraps the 80186.
3. A setting that picks the rules, which also enters the recording format
   (`Recording::kFormat`) so that kept games and the online scores keep playing as they did.
4. Order: Fantasies first (files are plain hunks), then Dreams (needs its code taken off the raw
   tracks).

## Party Land, first look at the Amiga code (`pinfilea.dat`)

What the file is, as far as read so far:

- Hunk 0 (code, 303,608 bytes) holds the program **and** much of its data: message scripts,
  score tables and lists sit among the code (messages at `0x23422` to `0x23790`, the shared
  ones at `0x48d7c` to `0x49900`, Party Land's `HAPPY HOUR TOTAL`/`MEGA LAUGH TOTAL` scripts at
  `0x9f5e` to `0xa090`). Hunks 1 and 2 are data (322,040 and 188,640 bytes: pictures, samples).
  2,802 of the code's relocations point into hunk 0 itself.
- The Amiga's data is **not** laid out as the PC's data segment (nothing here is at the PC's
  addresses, and the PC's 12-digit-bytes numbers `points::k500000` and the like do not appear
  as a table). So the Amiga rules cannot be compared by address, as the four PC tables were
  aligned with each other by `re/align.py`; they have to be read.
- The Amiga adds up scores with BCD (`abcd`), 53 of them in the code, where the PC keeps a digit
  to a byte.
- Display scripts are the same idea on both: a record such as `00 06 00 60 00 0f <text> ff`
  (the Amiga's text with `_` for a space), and a score such as `25.000` is a script of its own
  (`0x233f2`: `25.000`, `50.000`, `75.000`, the orbit's three prizes).
- Linear disassembly (`capstone` M68K, `m68dis.py` in the scratch directory) is noisy because
  data sits among the code; entry is at `0x0`, which calls `0x14` (the AmigaDOS start-up, with
  `exec` calls through `a6`). Recursive disassembly from the entry points (or Ghidra with
  `ghidra_amiga_ldr`) is the next step; the code has to be told apart from its data first.

Not yet done: the rules themselves. The next piece is to find the table's frame routine and its
hit/roll trigger lists, as the PC's are (`cs:5989 runRules` in `re/symbols/table1.txt`), and to
read what each trigger does, starting with the ones the messages point to: the cheat's 5 balls,
the bonus multiplier (`X2 DOUBLE BONUS X2`), the skill shots and the arcade's prizes.

## Log

- 2026-12-18: tools built (see above). Messages compared: they differ (section above). Ghidra
  imports `pinfilea.dat` cleanly: 383 functions, `start` at `0x21f000` calls the AmigaDOS
  start-up at `0x21f014`. Biggest functions: `0x220d3c` (1604 bytes), `0x224d6a`, `0x225034`,
  `0x2254a6`. Nothing yet named or matched against the PC's routines.
- 2026-12-18 (later): Ghidra works end to end (`re/amiga/setup.sh`). **Corrected later the same
  day**: an earlier entry here said that Ghidra `0x220d3c` picks lit prizes and that its numbers
  `0x1a`..`0x28` were the PC's light numbers. That was wrong: `0x220d3c` is the **collision
  probe** (the Amiga's `probeBall`): it goes through the bits of the five words the blitter
  fills in (see Physics below), adds up the probe angles (`0x650`, `0x629`, `0x600`, ...) and
  keeps the index of the last probe that touched (`0x1a`..`0x28`). No light match was made.
- The message texts are not pointed at directly (no 32-bit pointer to `YOU_WILL_NOW_GET_5_BALLS`
  or the others): a display script is a record `00 06 00 <y> 00 0f <text> ff` and the pointer is
  to the record's start. Search for a pointer to the record, not the text.
- Next: find the table's per-frame routine and the roll/hit trigger lists (the PC's `runRules`,
  `rollTriggers`, `hitTriggers`); find where the ball count (3, or 5 with the cheat) is set; then
  compare awards and scores for Party Land one at a time, writing each into a table here.
- 2026-12-18 (later still): **the Amiga's structure, Party Land**. Ghidra addresses; file offset
  = address - `0x21f000`.
  - `0x21f3e4` is the main loop: it calls `jmp table[state]` (`0x21f424`, 6 bytes a state) until
    quit. The state is the byte `0x22789a`: 0..11 used. Routines: 0 `0x2205f2`, 1 `0x21f490`,
    2 `0x21f57e`, 3 `0x21fe08`, 4 `0x2201ac`, **5 `0x220262` = a game in play**, 6 `0x220722`,
    7 `0x2204b8`, 8 `0x22014c` (the start), 9 `0x224146` = paused, 10 `0x220254`, 11 `0x220222`.
    (Exports with `ExportC.java <out> <addr>...` make Ghidra define functions at those
    addresses; the analysis alone does not find them.)
  - State 5 sets up a ball (players' pointers at `0x227d68`), runs 50 and then 25 settling frames
    and then the **frame loop**: `0x2209a8` (frame sync?), `0x22743a`, `0x220c36`, `0x220868`,
    `0x22425e`, `0x225f86`, `0x226eea`; a flag `0x243027` ends the ball (to state 1), `0x243019`
    is the ball's frame done. This is the Amiga's `frameCallback` / `runRules` of `table1.txt`.
  - Keyboard (`0x224634`): Amiga raw keys (space `0x40` plunger/push, down arrow `0x4d`, P `0x19`
    pause, M `0x37` music, Esc `0x45`); the pause (`0x224146`) stores the state in `0x22789e`.
  - Sound: `0x224aac`..`0x224b46` is a ProTracker-style driver on the Paula registers.

## Findings (rules compared with the PC engine)

Each: what the Amiga does (Ghidra address, `file offset = address - 0x21f000`), what the PC engine
does (`src/...`), and whether it differs. **Status** is `same`, `differs` or `unsure`.

### 1. Typed words (cheats). Amiga `0x22425e`, table of 14 at `0x2685bc` (pairs: pattern, routine)

Raw Amiga keycodes are matched one at a time against each pattern (`FUN_0022425e`, key code
`>> 1`, the pattern's first word is how far it has got). PC: `cheats` at `0x373d`, bound in
`EngineGame.cpp` (`bindGame`). **differs**:

| Amiga | PC |
|---|---|
| FAIR PLAY, EARTHQUAKE, EXTRA BALLS | the same three |
| DIGITAL ILLUSIONS, THE SILENTS, ANDREAS, FREDRIK, ULF, OLOF, MARKUS, BARRY, VACUUM CLEANER, HIGHLANDER, TECH STUFF | TECH, TSP, JOHAN, DANIEL, GABRIEL, CHEAT, ROBBAN, STEIN, GREET, SNAIL (they show greetings; not rules) |
| no SNAIL (one physics step a frame) | SNAIL, which changes the ball's pace |

What the three do on the Amiga: EARTHQUAKE clears the flag at file `0x4945c` (no tilt); EXTRA BALLS
sets the flag at `0x4945d` (5 balls); FAIR PLAY sets `0x4945c`, clears `0x4945d`, resets `0x8750`
to 10 and clears two 3,200-byte areas (`0x3b0de`, `0x4d628`: screen memory, not scores). The
ball count is read at file `0x9d8`: bytes `0x248bc` and `0x248bd` are **3 and 5**: 3 balls, 5
with the cheat, the same as the PC engine (`B(at::balls) = 5` / `3`). The PC text says
"7 BALLS DUDE" and its code gives 5: **same**, the difference is the message only.

### 2. Tilt. Amiga: the routine from file `0x57e8` (each frame); PC: `Engine::nudgeKey`, `afterSteps`

- PC: each shake adds `0x3c` to a counter (`tiltCounter`) that falls by 1 a frame
  (`afterSteps`, `cs:59aa`); above `0x3c` the warning, above `0x78` the tilt. So three shakes
  within about 60 frames of each other tilt the table.
- Amiga: the shakes make a bit history in the word at file `0x8858`: a new press (edge: the
  word at `0x881c` against `0x881e`) does `reg = reg*2 + 1`; every 25 frames (`0x885a`) the
  history is halved (`reg >>= 1`). Equal to 3: the warning text (`0x247e0`); equal to **7**: the
  tilt (state 7). `0x4945c` clear (EARTHQUAKE) switches both off.
- **differs** in how fast the shakes must come: on the Amiga a second shake must come in the same
  25-frame stretch as the first, and a third in the same stretch as the second; the PC lets a
  shake count for up to about 60 frames. Which is stricter depends on the frame rates (the
  Amiga's frame wait is on its vertical blank, `0x2209a8`, so 50 Hz on PAL; the PC game's rate is
  in `docs/engine-physics.md`). To settle by playing a recording: no emulator yet.

### Correction to the map above (checked later the same day)

**State 1 (`0x21f490`, file `0x490`) is the frame of a ball in play**, not state 5: it is a
straight list of calls, once a frame (file offsets; add `0x21f000` for Ghidra): `0x19a8` (wait for
the frame), `0x843a`, `0x1c36`, `0x4808`, `0x4518`, `0x5900`, `0x595a`, `0x59de`, `0x6d9e`,
`0x7e40`, `0x5a9a`, `0x713e` (then, while no ball is held, `0x6f86` and the same four again, i.e.
a second ball step), `0x3f0e`, `0x48b6`, `0x7eea`, `0x81e8`, `0x811e`, `0x823a`, `0x818e`,
`0x803e`, `0x8406`, **`0x57e2` (shakes and tilt)**, `0x585a`, `0x441a`, `0x7e7c`, `0x0b88`. A4 is
`0x125dc` (the table's variables). Which of these is the ball's physics, the triggers and the
display is the next thing to find, by their calls: the PC's order is in `table1.txt`
(`frameCallback`, `physicsSteps`, `afterSteps`, `runRules`). State 5 (`0x220262`) is the start of
a ball: it sets the player's records up and runs 50 + 25 settling frames, then a loop of its own.
So the tilt routine `0x57e2` does run every frame of play: the tilt finding above stands.

### The frame in play, labelled (state 1, file offsets; Ghidra = +0x21f000)

`A4` = `0x125dc`, the ball and table block. Seen so far in it: `+4`,`+6` the ball's position (word:
x, y), `+0x14`,`+0x16` the position the trigger lists are searched with, `+0x2e` the list of hit
rectangles (six words each: x0, y0, x1, y1, pointer to the chain of triggers; ends at `ffff`),
`+0x36` a map's address, `+0x3e`/`+0x42` the trigger the ball is in and the object hit,
`+0x4a`..`+0x4d` flags (`+0x4d` = the ball is below the table's bottom). **Sure** = read and
understood; **guess** = from the shape of the code only.

| call | what | sure |
|---|---|---|
| `0x19a8` | waits for the frame (`0x2277e7` is set by the vertical-blank interrupt) | sure |
| `0x843a` | **corrected**: not the ball's moves (those are `0x1c36`, below); it prepares and draws a sprite (`0x8496`, `0x8544` twice) | guess |
| `0x1c36` | **the ball's moves**: 4 sub-steps (3 if the byte `0x874c` is set, 0 in the file); each: probe (`0x1d3c`, then `0x2476` the bounce if it touched), nudge (`0x26d0`), move (`0x267a`), probe set-up (`0x28a0`), sprite (`0x2824`) | sure |
| `0x4808` | counts every light's timer down (`+0x34` of its record; per player bit `1 << player`), blinks it at under 100 | sure |
| `0x4518` | the dot matrix: the queue of display scripts by priority (`0x2278ba`), player digits `+'1'` | sure |
| `0x5900` | the drain: ball `y` (`+6`) of 576 or more (`0x240`): `+0x4d` set; to state 2 (ball lost), or when the display's priority is above 100, the "ball saved" path | sure |
| `0x595a` | reads the ball's surroundings from the map at `0x2ab420` (80 bytes a row) | guess |
| `0x59de` | **hit triggers**: finds the rectangle the ball is in (list `+0x2e`), then the chain of triggers in it whose rectangle (`+0xa`..`+0x10`) holds the ball and whose player mask (`+1`) does not stop it; a type `7` with a count (`+0x12`) is skipped | sure |
| `0x6d9e`, `0x7e40` | runs the trigger that was hit (`0x5dbc`), marks it hit for this player | sure |
| `0x713e` | **corrected**: the bonus/score counter (`0x7216` is the BCD add), repeated while a count (`0x2278da`) runs down | sure |
| `0x3f0e`, `0x48b6`, `0x7eea`, `0x81e8`, `0x811e`, `0x823a`, `0x818e`, `0x803e`, `0x8406` | the trigger chains: sets of lights that are lit together (e.g. PARTY, CRAZY), a count in each type-7 trigger going down | partly |
| `0x57e2` | shakes and tilt (read, see above) | sure |
| `0x585a`, `0x441a`, `0x7e7c`, `0x0b88` | the score/display writes, a blinking light's list, and a table-specific check against the best score | guess |

So the Amiga is the same design as the PC's (lists of rectangles and their trigger chains,
per-player light masks, a display-script queue by priority). What can differ is in the
numbers and the table's own routines, which are what to compare next: start from the trigger
chains' data (`0x228f04`, `0x2291c8`, `0x229092`, `0x228e90` in Ghidra; lists of pointers to
trigger records) and match them to the PC's lights (`party::lights`) and awards.

## Party Land: awards compared (scores and bonuses)

**Method (reuse it for the other tables).** An award on both games is a record of a tune, a
score and a bonus. PC (`Engine::award`, 28 bytes): tune word, score 12 digit-bytes, bonus 12
digit-bytes, script word; the PC's list is `party::awards` in `PartyLand.h`, in the data
segment (file offset = `0xdd7d` + address in `TABLE1.PRG`; look the base up for each table by
searching the file for `points::k7510`'s digits). Amiga: the tune's **pointer** (4 bytes, a
file offset into hunk 0), 2 zero bytes, the score as **6 packed-BCD bytes**, 2 zero bytes, the
bonus as 6 packed-BCD bytes, then pointers to the display script and to the light. Most are in
a table of 50-byte records from `0xa772` to `0xb1a0`, in the **same order as the PC's list**;
the older-style ones are among the table's text at `0x237be`..`0x24100`. `re/amiga/awards_scan.py
<file>` lists all 58 of them; `pc_awards` (the PC side) is made by reading `party::awards` out of
the PC file as above (see the Log for the one-off script).

**Result: every PC award's score and bonus is on the Amiga, with the same order and the same
values**, for: the five PARTY letters (250,000 + 25,000), tunnel 1M/3M/5M (+25,000/250,000/
500,000), demon 250k (+10,030) and 5M (+10,000), snack nope (50,000 + 40), the three orbits
(250k/500k/750k, +10,000), arcade 5M/1M/500k (+25,000), the three snacks (250k+25k, 500k+50k,
1M+100k), the four multi-bonus orbit awards and the two extra balls (10,000 + 5,000), cyclone
(100,000 + 25,000) and cyclone x5 (2,500,000 + 500,000), the duck (7,510 + 750), the top lanes
(20,070 + 1,000), the outlane (50,030), the inlane roll (10,040 + 1,000), the secret
(50,000 + 20,000), the Mad lights and the skyride (100k/250k/500k, bonuses a tenth).

**Not matched, to look at** (a difference, or only how the Amiga keeps it):
1. `arcadeSideExtraBall`, PC 100,000 + 5,000: no such pair on the Amiga.
2. An Amiga record **1,000,000 + 10,000** at `0xb022` (tune `0x24868`, the tunnel 1M's) with no PC counterpart.
3. An Amiga record **15,530 + 500** at `0x23cce` (tune `0x247ba`), and the Amiga's bumper-type
   scores generally: the PC has no 15,530 (it has 10,040 for the inlane roll, which the Amiga
   also has).
4. Not awards on the Amiga, but plain timers' end bonuses: `happyHourEnd` (bonus 1,000,000)
   and `megaLaughEnd` (5,000,000) are there at `0x9f28`/`0x9fe6` (record with score 0, as the PC).

Scores that the PC computes (the jackpot, the bonus count, the arcade's random prize) are not in
these tables and are the next thing to read: see the checklist below.

## Party Land: ball physics (user: "physics is the most important")

PC reference: `docs/engine-physics.md` and `src/engine/table/EnginePhysics.cpp` (`probeBall` =
`cs:8829`, `bounce` = `cs:8e95`, `integrate` = `cs:908f`, `pickGravity` = `cs:59d9`). The Amiga's
ball block is `A4 = 0x125dc`: `+0` contact angle, `+2` spin, `+4/+6` ball x/y, `+8/+0xa` vx/vy,
`+0xc`/`+0x10` x/y as 32-bit fixed point, `+0x1c` the number of probes that touched, `+0x20/+0x22`
the flipper's vx/vy added at a bounce, `+0x4a` a bumper is pending, `+0x4b` the material;
`0x125ca` is the table's velocity (nudge). Constants are in the data at `0x8750..0x875a`:
`0x8752` gain, `0x8754` spin gain (copied per material), `0x8756` the bounce factor, `0x8758`
the least speed to bounce, `0x875a` the most glancing angle. The sine table (2048 x 16384) is at
file `0x2a94`, **the same table as the PC's**; the cosines are the sines offset by a quarter.

### Material table: **same values**

The Amiga's seven records at `0x876c` (8 words each: gain, spin gain, bounce factor, bounce
trade, a flag; then zeros) hold the same numbers as the PC's eight (`ds:231d`, found in the
Deluxe `TABLE1.PRG` at file `0x100ed`): 1792/448/400/-300/38; 1792/448/400/-600/18 (the PC has it
twice, class 1 and 2); 896/224/875/-200/38 (rubber); 1792/448/400/-300/38; 30000/7500/1000/-400/38;
10000/2500/450/-700/38; 10000/2500/400/-500/38. (The PC's doc lists only classes 2, 3, 6, 7 as
used.) The Amiga has one record fewer, the doubled -600/18 one; how its material number maps to
a record is not yet traced (the mapping decides which surface gets which record): **to check**.

### The bounce, Amiga `0x2476`..`0x2678` against PC `bounce`: **same algorithm, instruction for instruction**

- inputs `vx + flipperVx`, `vy + flipperVy + tableVelocity`, each clamped to **-4100..4100** (`0x1004`);
- turned by `(0x800 - angle)*2` into the sine table; `normal = (cos*vx - sin*vy) << 3 >> 16`,
  `along = (sin*vx + cos*vy) << 3 >> 16`; `normal <= 0`: no bounce, the bumper and trigger
  pointers (`+0x3e`, `+0x42`, `+0x4a`) cleared;
- `normal = -normal`; too slow (`>= [0x8758]`) or too glancing (`|along*16/normal| >= [0x875a]`):
  `normal = 0`;
- a pending bumper: material 3 (the kick plate) `normal += -2000` only if `normal <= -300`;
  any other material `normal += -7000` (the PC's `bumperSpeedBoost`/`kickerSpeedBoost`);
  anything not kicked clears the bumper flag and the trigger pointers;
- `normal -= normal*256/[0x8756]`; if `normal >= -1023` both gains are multiplied by
  `(-normal >> 6) + 1` **in 16-bit** (`mulu.w` then `divs.w` uses the low word: the PC's overflow
  quirk, `wholeGains` off, is the Amiga's behaviour too);
- `slip = (spin + tableVelocity - along) * 256`; `along += slip/gain`; `spin -= slip/spinGain`;
  `along = along*0x800/0x801`;
- turned back (`<< 1 >> 16`), the flipper's and the table's velocity taken off, clamped to
  -4100..4100; with 6 or more probes touching the ball is moved a quarter of a dot out along the
  normal (`-256*cos >> 14`, the PC's `-1024*cos >> 16`).

So the **bounce is identical**. Not yet read, and the next things to compare: the ball's
move (`integrate`), gravity and its zones, the probe order and the 44 angles, the material
classification (`probeBall`), the flippers (surface speed, angles, the swing), the nudge
(`tableVelocity` values 600/-200), and the **number of steps per frame** (PC: 3 at about 70 Hz
= 210 a second; the Amiga's credits say 200 a second, which fits 4 at 50 Hz: two in `0x843a`
and two in `0x713e`; to check).

### More of the physics, Party Land: same so far

- **The move (`integrate`)**: Amiga `0x267a`: `fixed += v` (32-bit), position `= fixed >> 10`,
  `vx += [0x46(a4)]`, `vy += [0x48(a4)]` (gravity), spin pulled 2 towards 0. Same as the PC.
  (The PC divides a negative fixed value by 0x400, the Amiga shifts: only different for a
  negative position, which does not happen on the table.)
- **The nudge (`0x26d0`)**: key held: table velocity `+0x258` (600), the accumulator
  (`0x125cc`) takes it, at `0x800` or more the velocity is 0 and the accumulator `0x800`; let go:
  `-200` (`0xff38`), the accumulator stops at 0; lift = accumulator `>> 9` (0..4). Same as the
  PC (`nudgeAndFlippers`), but for `>= 0x800` where the PC has `> 0x800`: not reachable with
  steps of 600 from 0.
- **The flippers' step (`0x275c`..)**: record of `0x30` bytes (the PC's `0x3c`; the Amiga's has no
  draw-state tail), type `0x7e` left, `0x7f` right; `+0x1a` speed, `+0x1c` position, `+0x1e`
  picture, `+0x20` last picture, `+0x22` last position, `+0x24` held accel, `+0x26` let-go
  accel, `+0x28` held speed cap. Held: `speed = min(speed + held, cap)`; let go: `speed += letgo`
  (no cap); `position -= speed`; picture from the position table; `<= 0`: speed and position to 0;
  `>= last picture`: speed 0, position and picture to the last. **Same as the PC.**
- **The flippers' data, Party Land**: the PC's three records (`TABLE1.PRG` file `0x14700`, `0x1473c`,
  `0x14778`) against the Amiga's (`0x246e4` and on): position, box, the ball's box (0..142 x
  400..576 etc.), pivot (95,536 / 204,536 / 27,234), mask step 1272/918, last picture 20/13, last
  position 1100/715, accelerations **-7/4/-68** (-8/4/-68 for the third): **identical**. The
  position-to-picture table (1,300 words, PC `ds:248a`, Amiga `0x4831a`): **identical**.

### Gravity: same values, two small differences (Amiga `0x595a`..`0x59dc`, `0x19e2`..`0x1a3e`)

- Values: default `(0, 10)` (words at `0x874e`/`0x8750`), zones 1..3 at `0x24124`: `(2,14)`, `(-2,14)`,
  `(-4,16)`: **the PC's `(0,10)`, `(2,14)`, `(-2,14)`, `(-4,16)`** (350-line mode).
- How it is picked (once a frame, after the ball's steps; a byte of the map covers eight dots):
  looks at the three byte columns round `x + 8`, and takes the first with nothing solid in it;
  its slope number (the byte at `+0x28`, "the byte minus one", low four bits) gives the zone;
  **slope 0 or no zone = the default again from the next frame's start** (the flag at `+0x4c`).
- **Difference 1: the order of the three columns.** The Amiga looks at the middle column first,
  then the one to its left, then the right one (`c`, `c-1`, `c+1`, with `c = (x+8) >> 3`). The PC
  goes `c-1`, `c`, `c+1` (`pickGravity`: `at = ... - 1`, then `++at`). They differ when the middle
  and the left column are both free and are in different zones (a ball on the edge of a
  zone, such as the plunger lane's or a ramp's).
- **Difference 2: all three columns solid.** The Amiga then takes the default gravity again
  (flag cleared, `0x59d8`); the PC leaves what it had.
- (The PC's `amended` mode already changes this to a lookup of the table's own slope; the
  original-PC behaviour is what is described here.)

### Steps per frame and the collision probe (Party Land)

- **Steps per frame: differs (in time, not in code).** Amiga `0x1c36`: **4 sub-steps** a frame
  (3 if the byte `0x874c` is set; it is 0 in the file and nothing in the program sets it, so it
  is a display/speed option that the shipped build does not use), each: probe, bounce if
  touched, nudge, move, probe set-up, sprite. Frame = the vertical blank, so **50 Hz on PAL**:
  **200 steps a second**, as the credits say. The PC: **3 steps a frame at about 70 Hz = 210 a
  second** (350-line mode), or 4 at 60 Hz = 240 (240-line mode, constants scaled by 5/6;
  `docs/engine-physics.md`). Every constant above is per step and equal, so in real time the
  Amiga's table is slower: gravity about 9% weaker ((200/210)^2 = 0.907), flippers about 5%
  slower, the speed cap 800 against 841 pixels a second, the nudge about 5% slower. The
  Amiga's NTSC rate (60 Hz) would be 240 steps a second; the rate follows the video mode and
  has not been checked: **to check** (is there an NTSC branch, e.g. the `0x874c` byte?).
- **Order inside a step: same.** Probe, bounce, nudge/flippers, move; then the sprite.
- **Probe geometry: same.** The 44 probe points' offsets (Amiga `0x29b4`) are the PC's
  (`kProbes`) plus (8, 8), measured from the ball's top-left corner not its centre; **all 44
  angles are the PC's** (`0x000`, `0x029`, `0x050`, `0x084`, ... `0x7d7`), and **the order they are
  taken in is the PC's `kProbeOrder` exactly** (35, 34, 33, 32, 31, 37, 36, 30, ...; the last to
  touch decides the material).
- **Correction (later, see "The ring" below): `0x28a0` is not the probe.** It loops over the
  0x30-byte flipper records at `0x246e4` and blits their pictures into the map (the PC's
  `stampFlippers`). The probe is `0x23a8` (copy a window) + `0x1d3c` (test the bits).
- **The Amiga does the probing with the blitter**: it copies a window of the map (at `0x4e8e8`)
  with the blitter and keeps the result in five words; `0x1d3c` asks `BZERO` (`btst #5, dmaconr`) whether
  anything touched; `0x220d3c` goes through the bits and sums the angles. The PC tests 44 pixels
  one by one. Same result in principle.
- **Difference 3 (rare): the point due left, angle `0x400` (probe 22).** The Amiga counts it with
  the **third** quarter (`0x400`..`0x5ff`) and not as lower half; the PC (`cs:8a2f`) counts it with the
  **second** quarter and as lower half. Only matters in the correction for touches either side of
  "pointing right" (`kAcrossRight*`, which sums `lowerHalf << 11`): a ball touching the due-left
  point together with points on the right (a 16-dot-wide channel such as the plunger lane): the
  mean angle then differs by `2048/count`.
- **To check**: whether a probe tests the same pixel. PC: `(ballX + 7 + dx, ballY + 7 + dy + lift)`.
  Amiga: the ring starts at `(ballX, ballY + lift)`, giving `(ballX + 8 + dx, ballY + 8 + dy + lift)`,
  one dot to the right and down, if the two games' ball coordinates and wall maps are
  otherwise the same. Settled only by comparing the wall bitmaps (next).

### The maps: **identical** (Party Land)

The six planes the ball's physics reads, from the Amiga against the Deluxe PC `TABLE1.PRG`
(576 rows of 40 bytes, compared bit for bit, with shifts of up to 2 dots tried; the best is
0 and 100.0000%):

| Amiga | PC (segment value in the Deluxe file) | what |
|---|---|---|
| hunk 0, `0x248de`, plane 0 (rows of 160 bytes = 4 planes of 40) | `0x2f7a` | ground walls |
| plane 1 | `0x71a0` | ground slopes (zones of gravity) |
| plane 2 (the ramps' layer is the same block from `+0x50`: pointer `0x2492e`) | `0x3aba` | ramps' walls |
| plane 3 | `0x7ce0` | ramps' slopes |
| **hunk 1**, `0x42228`, plane 0 (rows of 80 = 2 planes of 40) | `0x351a` | ground marks (material) |
| plane 1 | `0x7740` | ramps' marks |

(Note: `0x42228` and some other long constants in the code are relocated into **hunk 1**, not
hunk 0: check the relocation's hunk before reading an address. `re/amiga/hunks.py parse()` gives
it in `h[0][3]`.) So the table is the same table, pixel for pixel, with the same coordinates.
The comparison above used the Deluxe `TABLE1.PRG`, which is **not** the release this repo
supports (sha256 differs). **Re-checked against the supported release** (`TABLE1.PRG` sha256
`3b897533...`, copied from the Odin: `~/.local/share/Encore/Pinball Fantasies/FANTASY/`): all six
planes are again 100.0000% identical. Its segment values (the Deluxe values are in the table
above): ground walls `0x3b74`, ground slopes `0x7194`, ramps' walls `0x46b4`, ramps' slopes
`0x7cd4`, ground marks `0x4114`, ramps' marks `0x7734`. The maps do not depend on the release.

### What the physics comparison comes to so far (Party Land)

Same: the material constants, the bounce, the move, the nudge, the flippers' step and data, the
gravity values, the 44 probes' offsets, angles and order, the six maps. Different:

1. **Steps a second**: 200 (4 at 50 Hz) against the PC's 210 (3 at 70 Hz) in its default mode:
   the Amiga's table plays about 5% slower and its gravity about 9% weaker.
2. **Gravity's three columns** are looked at in the order middle, left, right (PC: left, middle,
   right), and an all-solid triple gives the default pull (PC: unchanged).
3. **The probe due left** counts with another quarter (rare channel cases).
4. **Probably a one-dot offset of the collision ring** (Amiga centre `(x+8, y+8)`, PC `(x+7, y+7)`)
   over identical maps: to be confirmed by checking where each game draws the ball.

### Open items for the physics (where to carry on)

1. **The ring's origin (difference 4 above is unproven).** `0x28a0` blits from the map
   (hunk 1 `0x42228`, the ground marks) with a set-up block at `0x246e4` (`a5`): `+2` x, `+4` y,
   `+6` width in words, `+8` height, `+0xa..+0x10` the box in which the ball is probed, `+0x18`
   the plane stride, `+0x1e` the plane, `+0x2c` the destination. Who fills `+2/+4` was not
   traced (writers: `0x75b0`, `0x760e`, `0x779e`, `0x77c4`, `0x781a`, ...; `0x7db4` waits for the
   blitter). To settle the offset, find where `+2/+4` get the ball's x and y, and the ring's
   own shape in the blitter source. Method that works: read `0x28a0..0x2a00`, then
   compare PC `probeBall`'s pixel `(ballX + dx + 7 [- 1], ballY + dy + 7 [- 1])`
   (`EnginePhysics.cpp`).
2. The material number to record mapping (Amiga `0x876c`, 7 records, PC 8; the PC doubles
   `1792/448/400/-600/18`): see `0x2476..0x2678` for the use, and `0x2260..0x2290` for how the
   probe turns the three plane bits into material 0..7 (it indexes `0x875c + material*16`).
3. The plunger and the ball's start (`0x16f4`, `0x1a10`; the ball starts at `(0x12e, 0x240)`
   with velocity `(0x4b800, 0x90000)`>>10, and again at `(0x12e, 0x216)` at `0x415c`).
4. Whether the Amiga NTSC build runs 60 Hz (240 steps a second).
5. Then the non-physics part: scores computed in code, timers, sequences, tilt's real-time
   thresholds, the two awards without a PC twin.


### The probe's position and the step rate (Party Land), settled as far as the code goes

- **The probe** (`0x23a8` then `0x1d3c`): `0x23a8` copies a 17-row window of the wall plane
  (and the marks) starting at the ball's x rounded down to 16 and at row `y + lift` (`lift` =
  `0x125ce`) into `0x4e8e8`, then the blitter shifts it so that pixel `x` is bit 16. Probe `i`
  tests bit `16 - dx` on row `dy`, where `(dx, dy)` is the PC's `(dx, dy)` + (8, 8). So the Amiga
  tests map pixel **`(x + dx_pc + 8, y + lift + dy_pc + 8)`**; the PC (`probeBall`) tests
  **`(x + dx_pc + 7, y + lift + dy_pc + 7)`**. A one-dot difference in both axes **if** the two games
  give the ball the same coordinates in the same places on the map. Whether that is a physics
  difference or only a different origin for the ball's coordinates depends on where each game
  draws the ball (Amiga sprite at `x + 0x81`, `y + 0x4a - scroll`, `0x2824`); that was not
  settled. Effect on play if real: the whole table's collisions shift by one dot, a constant
  and tiny difference (the ball is 16 wide). **Low priority.**
- **Frame pacing**: one game frame per vertical-blank interrupt (level 3, `0x190c`, tests
  `INTREQR` bit 5 and acknowledges it), with no test for PAL or NTSC anywhere in `pinfilea.dat`
  (no read of `VPOSR`/`$dff004`). So the Amiga's steps a second follow the machine's frame rate:
  **PAL 50 Hz = 200 steps a second** (credits: "recalculated 200 times per second"), **NTSC 60 Hz
  = 240**. Which one the player gets depends on the machine; the Amiga version published for
  Europe was PAL. For the mode, 200 is the one to use.
- **`0x874c`** (the byte that makes a frame 3 steps): read at `0x2de` (set-up) and `0x1c36`
  (the step count). When set, set-up also writes `$90ffc1` to `0x12776`, `0x18a` to `0x8748` and
  `0x46` to `0x874a`. Nothing in this file sets it; it is 0 in the file, so it is probably set by
  the loader or another file (`pinfile*.dat`s' startup) for a slower machine. **Not checked.**

### Timers: a search by value finds nothing (Party Land)

Tried: the PC's frame counts (`PartyLandRules.cpp`: demon `0x19a`, Party-T `0x258`, Party-Pr and skill
shot `0x12c`, tunnel `0x5a0` and `0x2d0`, arcade `0x8c` and `0xb4`) as 68000 immediates, as they
are and scaled by 50/70, 50/60 and 5/6, within one count. Every hit is unrelated (`0x258` at `0x8870`
is an idle countdown reset from `0x4b0`; `0x157` is a probe angle). **So the question is open, not
answered "same"**: the Amiga's rules do not keep these counts as immediates, or keep them in
data or at other values. This cannot be settled by searching for numbers. Method that will:
find the Party Land rule routines the trigger records call (the records' pointers, the same
design as the PC; the award records' tune pointers lead to them), decompile each in `pa.c`,
and compare with the matching routine in `PartyLandRules.cpp` by hand, starting with the
shortest (the PARTY letters, the duck, the demon). Expect the unit to follow the Amiga's 50 Hz
frame; if the counts are equal the real time is 40% longer than the PC's default.

### The other tables: the engine is shared, the data and the rules are not

Checked by comparing the routines' bytes in hunk 0 of `pinfilea..d.dat` (8-byte chunks of
Party Land's routines searched in the other three files): the **engine sits at the same offset in
a, b and c, and 6 bytes later in d**, for the move (`0x267a`, 100% identical), bounce (`0x2476`),
flipper step (`0x275c`), probe (`0x23a8`, `0x1d3c`), gravity (`0x595a`) and nudge (`0x26d0`). The
chunks that do not match are the absolute addresses, which differ per table; e.g. the nudge in b is
the same instructions as in a with the ball block at `0x1604a/0x1604c` for `0x125ca/0x125cc`
(**same logic**). So **the physics code conclusions for Party Land hold for all four tables**,
and the step rate (4 steps a frame, per VBL) as well.

What is *per table* and must be checked table by table (cheap with the scripts for the first
two): the six maps (`0x248de`.. in hunk 0 and `0x42228` in hunk 1, addresses differ per file), the
material and flipper data, the gravity zones; and then the rules (scores, timers, sequences),
which are the table's own code. Not done for b, c, d.

## What was built: PHYSICS MODE (branch `amiga-mode`)

The setting is "PHYSICS: PC or AMIGA", the seventh line of the first options page (kept in `amiga.txt`) and
`Options::amiga`; a game keeps the physics it was started with. It is `Engine::amiga`
(`src/engine/table/Engine.h`), set by `TableGame`. It does what the comparison found worth doing:

| What | How |
|---|---|
| 200 moves a second | frames of 60 hold three, three and four moves in turn: the start of the frame makes two, the middle one, one, one and two (`Engine::frameSteps`) |
| full-speed constants | no 5/6 scaling of the speeds, flippers, plunger and gravity pulls (`fullSpeed()`, `EngineStart.cpp`, `pickGravity`, the plunger pull in `EnginePhysics.cpp`) |
| the due-left probe | counted with the third quarter and not as lower half (`probeBall`) |
| the gains | no `wholeGains`: the PC's 16-bit gains, which the Amiga has too |
| tilt | a row of bits: a shake is `x*2+1`, three warns, seven tilts, halved every 30 frames (25 of the Amiga's, half a second), `nudgeKey` and `afterSteps` |
| recordings | format 4, one byte more after mono, written only for these games; every other recording is written as before, so nothing on the server changes; `cheated()` is true for them, so `verify()` refuses them (not sent online) |

Tests: `the_amiga_moves_the_ball_two_hundred_times_a_second`, `the_amiga_tilts_on_the_third_shake`,
`amiga_games_play_again_and_are_not_sent_online`; the 16 kept recordings still play again exactly.

**Left out, on purpose:** the order the three gravity columns are read (this version reads the
slope under the ball's middle, which is what the Amiga's order gives nearly always); the one-dot
offset of the probe (unproven); the Amiga's texts and cheat words; NTSC's 240 moves a second (the
mode is PAL's). **Not known:** how the Amiga's timers and computed scores compare (see
"Timers"), so the rules are the PC's: *physics and tilt are the Amiga's, the rest of the
game is not claimed to be*. And no emulator has checked how it plays.

## Pinball Dreams (Amiga): getting the code off the disks (started 2026-12-18)

Tools: `re/amiga/pdstream.py` (reads a `.dsk` made by `disk-analyse -f "Pinball Dreams" in.ipf out.dsk`:
track by track, 6,242 bytes of data per custom track), `re/amiga/pd_unlock.py` (below). Needs
`machine68k` (pip, in the venv) for the CPU. The scratch work is in `$SCRATCH/pdraw`, `dsk`.

What the disks are (both disks have the same two normal tracks, then 140 custom ones; the
loader names them *stream offsets* of `0x1862` bytes a track, so offset / 0x1862 = physical track):

1. **Track 0** (normal): the boot block reads this track to `0x7aa00` and jumps to `0x7aa36`.
2. **Copy protection that works by exceptions**: the code sets the vectors from a table, turns
   the trace bit on (`sr = 0xa200`) and XORs `0x7ae1e..0x7b282` with a key, but the *trace
   handler* (`0x7ab62`) also XORs the next two words with the program counter after every
   instruction, and the CHK handler (`0x7ab7a`) resets the key's index, so it only decrypts
   under the trace. `re/amiga/pd_unlock.py` does it by running the code on the Musashi CPU
   (which here does not raise trace exceptions, so the handler's effects are done by hand:
   `mem32[a5] ^= pc_next; d7 = (d7 + pc_next) ^ 0x7ab6c; d0 = 0x7ab6c`); it reaches the loader at
   `0x7ae1e` with `PROT` (`0x50524f54`) in place, in 3,420 steps. Its output (the decrypted
   track 0) is not kept in the repository.
3. **The loader** (`0x7ae1e..`): `load(d0=stream offset, d1=destination, length in the request
   block)` reads custom tracks (sync `0x448a448a`, checksum, bytes with their nibbles swapped:
   `libdisk/format/amiga/pinball_dreams.c`). It loads `0x2800` bytes from stream offset
   `0x30d8` (track 2, byte 20) to `0x100` and jumps there.
4. **Stage 3** at `0x100` (track 2 on): the loader library (jump table at `0x1000`:
   `0x1010` load by 4-letter name, `0x101c` pick a disk, `0x1020`/`0x1180` load by offset, `0x102e`
   ...), then it loads by name `PD00`, `EXTM`, `SMUS`, `SELC`, `HIGH`, `HI00`, `IMUS`, `INTR`,
   `LOAD`, `PDxx` and runs `jsr $3000`. The name lookup is a table at `0x7fef0` of (name,
   offset) the library loads itself; where its data lives on the disk was **not** found yet.
5. **Where the game is**: disk 1 tracks 2..64 and disk 2 tracks 2..138 are all high-entropy data
   (7.0 to 7.9 bits a byte: **compressed**), disk 1 tracks 65..139 are empty, 64 and 156 have
   code. So the program and the tables' code are packed, and unpacked by the loader library.

**Update, same day: the tables' programs are out.** Stream records are `[mode.w]` then, for 1,
`[dest.l][len.l][data]`; 3 is `[address.l]` to call; the first stream, at `0xedbb8` (track 156),
holds the library again (`dest 0x1000`) and the **directory** (`dest 0x7fef0`, 16 entries of
name and stream offset, at `0xee646`; `re/amiga/pdstream.py: directory(), records()`).
Disk 1: `DISK`, `PROT`, `INTR` (intro), `IMUS`, `SELC` (select screen), `HIGH`, `SMUS`, `LOAD`,
`EXTM`. **Disk 2: `PDxA`, `PDxB`, `PDxC`, `PDxD` are the four tables** (Ignition, Steel
Wheel, Beat Box, Nightmare, in that order, as the PC), `HI00` the scores. A table's stream loads
a **PowerPacker 2.0 (`PP20`)** image to `0x2ff8`, loads a tiny music-start stub to `0x7bf9c`,
and calls the library's decruncher `0x1ab6` (`a0` = end of the packed data, `a3` = `0x3000`), and
the program then runs from `0x3000`. `re/amiga/pdpp.py` does the same decrunch in Python (the
two details that matter: the copy of a match is `idx + 2` bytes long, and its source is read
before the pointer's decrement). Unpacked: PDxA 463,012 bytes, PDxB 495,632, PDxC 502,644, PDxD
494,932; a byte at file offset *n* is at address `0x3000 + n`. The stream is read, so no
hardware model was needed after all.

**Next (superseded by the above):** either read the library's track reader and unpacker (`0x138c`, `0x11f4`, `0x16ba`,
`0x16f2`, `0x17a8`, `0x177e` in stage 3) and do the same in Python, or run the whole of stage 3
on the CPU with a small model of the disk hardware (DSKPT, DSKLEN, DSKSYNC, INTREQR, the drive
bits on CIA-B/CIA-A, the tracks given back as raw MFM made with the format's own encoder), and
read the unpacked program from memory. The second is more code but needs no knowledge of the
packer.

## Pinball Dreams (Amiga): first comparison with PdPhysics (Ignition, `PDxA`)

Program from `re/amiga/pdpp.py`; listing by `pdlist.py` (address = `0x3000` + file offset).
Not yet checked against `PdPhysics` line by line; these are the first things read.

- **Frame.** The level-3 vector `0x6c` is `0x3f22` (sets a flag). The main loop (`0x3f32`) waits
  for it, so one frame per vertical blank. The ball routine `0x43be` calls the step `0x4b4c`
  (+ `0x4d9e`, `0x50c4`) **four times** (at `0x43e0`, `0x4406`, `0x4420`, `0x443a`; each skipped if
  `0x4480` says so). So 4 steps a frame = **200 a second on PAL**, where the PC does 210
  (three a frame at 70 Hz).
- **Speed clamp.** ±4000 (`0xfa0`, `0xfffff060`), as the PC.
- **Flippers (`0x4e32`..): different numbers.** Pressed: speed `-7` each step, with a floor
  that jumps straight to **-65** (the PC: `-8`, floor `-100`, from rest it starts at `-8`).
  Released: `+5` each step (the PC: `+6`). The angle bookkeeping is the same: `divs #0x37`, below 1
  reset to `0x37` and speed 0, 16 or more reset to `0x370` and speed 0 (PC `pd:2842`).
  So the Amiga's flippers are slower to fall back and snap up with a harder first kick.
- **Plunger** (`0x4e3e`): `+600` (`0x258`) a step up to `0x800`, `-200` (`0xff38`) a step down.
  PC: 32 steps drawn, thrown 128 times that. To be compared.
- Not yet read: gravity values, the probe and material code, nudge and tilt, the maps.

So for Dreams the **steps a second and the flippers differ**, which is likely what a player feels.
Next: read `0x4b4c` against `PdPhysics::step`, the nudge and tilt, then decide the Dreams option.

### Pinball Dreams: what was built (2026-12-18)

The ball's bounce is the **same algorithm** as PD.EXE (the Amiga `0x4b4c` has `0xe4a8`, `0xf63c`,
`0xfc01`, `0x801`, the same divides), so only these differ, and are in PHYSICS MODE: AMIGA for a Dreams
table (`DreamsTable::playAmiga`, `PdPhysics::amiga`):

- **Steps:** 4 a frame, 200 a second (`0x43be` calls the step four times).
- **Flippers** (`0x4e78..`): pressed, speed `-7` a step with a first step to `-65`; released `+5`.
- **Nudge** (`0x4e32`, a call per step): `0x4aa6`-style key (scancode `0x40`, space) held: push `+600`
  and the displacement `0x9ce2` up to `0x800`, then push 0; released: push `-200` down to 0. The
  push is `0x9ce0`, added to the ball's vertical speed in the bounce, as the PC's `0x9bf0`.
- **Tilt** (`0x757a`, once a frame): the nudge key's **changes** (press and release alike) do
  `history = history*2+1`; the history is halved every 25 frames; `0xf` plays a warning sound
  (PD's warn jingle here) and `0x1f` tilts. So two nudges warn and the third press tilts.

Warning sound: at history `0xf` the Amiga asks for a list of effects (`0xcd20`: effects `0x36`, `1`, `2`, ... a chord, no text). Here it plays PD's "warn" jingle (number 9, the one the engine's own tilt warning, place 49, already maps to), not the Amiga's exact mix, and shows no message. Left out: the table-shake picture's size (`0x9ce4`), the other three tables'
checks (a byte search finds the flipper, nudge, tilt-`0x1f` and 25-frame halving code in all four tables; the warning compare `0xf` is found only in Ignition, which affects the warning sound alone; the ball step itself is not compared in B to D), and
timers and scoring. Test: `dreams_amiga_mode_plays_and_tilts_on_the_third_nudge` (needs `ENCORE_DREAMS`).
