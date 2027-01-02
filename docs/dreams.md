# Pinball Dreams on this engine

Pinball Dreams' four tables: Ignition, Steel Wheel, Beat Box and Nightmare. They are played with
no file of Pinball Fantasies: the game starts with Dreams alone, and its tables are listed in the
menu beside Fantasies' when both are installed. The game files are the player's own (1993 DOS release
or GOG's Deluxe, `PD.EXE` and its data); none are here.
For porting another table, see `dreams-porting.md`.

In the same spirit as Fantasies (`own-engine.md`): what a table does is rewritten by hand,
reading its lists from the player's own program, and a referee compares it with the original.
Since the tables left Party Land's engine, what a Dreams table does is all its own: `DreamsGame`
is the program's flow (players and balls, serving, the drain, the bonus count, the next player,
the game over, name entry and best scores, the tilt, the pause and the quit question), written
from PD.EXE's main loop (`dreams-flow.md`) with `PdRules` and `PdPhysics` inside it, and
`DreamsScreen` draws it. The app talks to either game through `PlayableTable`.

## Making the HD pictures

The pictures for Pinball Dreams' tables (`dream_playfieldN_off/on`, `dream_flipperN_left/right`,
one shared `dream_ball`; N is 1 to 4 for Ignition, Steel Wheel, Beat Box, Nightmare) were made
with an AI image model (Gemini's web app, driven with `playwright-cli` and a signed-in Chrome
profile) from the originals, and are published like the others (see "The art site" in
[building.md](building.md)). What matters if they are made again:

- **Size.** The game's playfield picture is 576 rows: 64 black rows above the table's 512
  (`kTop = 64` in `DreamsData.cpp`). An HD playfield is therefore **960 by 1728** (192 black rows
  on top), like Fantasies'. At 960 by 1536 it is stretched 1.125 times and the flippers and lamps
  are out of line with the sprites.
- **A picture a table is made of tiles**, each one made in its own new chat: a follow-up message in
  the same chat often fails with "I encountered an error". Each result is compared with the
  original (shapes, edges, colours) before it is accepted, and one that has drifted a pixel is made
  again. The lit playfield is built from the original's own lamps, not asked for.
- **Flippers and the ball** are cut from the game's own outlines, so they fit; the ball the model
  drew for three tables had coloured halos, so one ball (Nightmare's) serves all four.
- **The parked ball.** In the original-picture view of a Dreams table in attract mode the ball sits
  in the 64-row strip above the table; `DreamsGame` keeps it hidden until the first ball is served.
- **Pinball Dreams 2's tables** are numbered 5 to 8 (Neptune, Safari, Revenge of the Robot Warriors, Stall Turn) for their pictures:
  `dream_playfield5_off/on` ..., `dream_flipper5_left/right` .... Their bat is 49 by 29 dots (`FLIPPERS.SPR` of `DREAMS2/`); the
  flipper picture is still the 64 by 53 rectangle about the axis the engine draws (the bat at its place inside, the rest clear).
  `DREAMS2_SPRITES=<folder>` with `encore-engine-tests` dumps the bats and prints their places.
- The scripts are not in the repository: they live in the maker's own folder, and the artwork is
  the product.

## The redrawn (HD) pictures

`DreamsScreen::drawHd` makes the frame the renderer draws the redrawn pictures from: the playfield's
map (the unlit and lit pictures blended by `DreamsData::lamps().areas` and the colours the rules
have given the lamps), the two flippers as sprites turned about `flipperAxis` as far as `9c04`/`9c0c`
say, and the ball from the 24-bit place PD.EXE keeps (`9c26`/`9c29`) with what stands over it on the
lower level and a trail of its last fourteen steps. It is drawn only when both flippers have a
picture of their own (`dream_flipperN_left`/`right`); otherwise the original's dots are shown. The
dot display is always in the original's dots. The plunger is PD.EXE's own picture (a coil spring, 9 by 22 dots, `ds:7ec1`, read like the ball's) drawn at its sprite's place (`7cac`/`7cae`, which `pd:131e` moves down as it is drawn back, from the place `pd:0731` gives it); with the redrawn pictures it is `plunger.png`.

The display is a grid of dots a dot wide with a dot between, 160 by 16 of them, at the places the
application reads for the sideways positions (the even dots, from the third row of the strip).

## The physics

The Dreams tables' ball is Pinball Dreams' own (`PdPhysics`): the movement, the flippers, the
bounce, gravity, the nudge and the plunger are PD.EXE's, checked by the referee. `DreamsGame`
runs it at the program's 210 steps a second (three to a frame of the rules, which PD.EXE runs
seventy times a second), counting steps owed out of the 60 frames a second this version shows. A
nudge too many tilts by PD.EXE's count.

The menu's PHYSICS row has the Amiga's too: **PC** (the above), **Amiga PAL** (4 steps a frame at
50 Hz, 200 a second) and **Amiga NTSC** (4 steps at 60 Hz, 240 a second). The Amiga game has one
frame to a vertical-blank interrupt and no PAL/NTSC test (`amiga-comparison.md`), so an NTSC
machine would have run it at 60 Hz; this has not been seen on a real machine.

Fantasies physics is not offered for these tables: the walls, gates and helps it needed were
taken out.

## Where the game around the rules differs

From a comparison with the `pddnative` recompilation (another build of the program, used as a
checklist). The rules themselves are PD.EXE's by the referee. What runs around them is this
engine's Party Land, and does these otherwise:

| | Pinball Dreams | here |
|---|---|---|
| ball waiting at the plunger | the players and ball number, the player's own blinking | the score |
| after a lock | "shoot the ball, player n" | the score |
| bonus count | "bonus x n", a step for each, its own two effects | Party Land's count |
| boosters | counted out on the display with an effect | not shown (they add nothing to the score) |
| no game on | the lamps tour, with the table's tunes | the table's texts, lamps still |
| scrolling | its own | this version's |

The match drawn at the end of a Fantasies game is left out: Pinball Dreams has none.

## What there is

| | |
|---|---|
| `src/engine/dreams/DreamsData` | what is read from the Dreams files: picture, flippers, ball, sounds, maps |
| `src/engine/dreams/PdPhysics` | the ball and the flippers |
| `src/engine/dreams/PdRules` | a frame of the rules: hits, scores, event objects, lamps |
| `src/engine/dreams/DreamsGame` | the game: PD.EXE's flow, with the rules and the ball inside it |
| `src/engine/dreams/DreamsScreen` | the picture, the flippers, the plunger, the ball and the dot display |
| `tools/oracle/dreams.cpp` | the referee for the rules and the ball |

A table scores and lights its lamps, and a game runs to its end: serving, drains, the bonus
count, players and best scores are `DreamsGame`'s, from the flow notes.
The rules and the ball share PD.EXE's data, as in the program; what
the rules score is added to the engine's score. At each new ball the targets, lamps and objects are
put right as PD.EXE does it; a locked ball brings a new one to the plunger and comes back in
place of the next to drain; a held bonus is counted twice; an extra ball is played.

With Pinball Dreams' folder (`DREAMS`) beside `FANTASY`, the anthology menu (`game/Menu`) lists its four tables under
their own heading, after Pinball Fantasies' (tables indented under the game's name; best scores, options and so on
set apart at the edge). F5 to F8 play Ignition to Nightmare, and enter or a controller's button plays the one the cursor
is on. With the redrawn pictures on, the banner of the table the cursor is on (`dream1.png` to `dream4.png`, made by
`tools/dreams_ai_banner.py`, see the README; `table1.png` to `table4.png` for Fantasies) is shown under the list.
Best scores are kept in `TABLE5.HI` (Ignition), `TABLE6.HI` (Steel Wheel), `TABLE7.HI`
(Beat Box) and `TABLE8.HI` (Nightmare).

**Recordings.** A game is kept at its end in `replays/` as `DREAMS-<table>-<initials>-<score>-<when>.RPL` (in
`engine/dreams/DreamsRecording.h`): the table, the balls, the ball's speed, which release's rules, the physics, the
table's best scores and each key with its frame. It is made as Fantasies' are, but with its own file format, so that
Fantasies' recordings and the online ones are as they were, and nothing is sent. A Dreams table has no seed (what PD.EXE
makes random is its own frame clock, which the key timing fixes), and its music never decides what the game does, so
neither is recorded; the pause menu's choices (scrolling, music, size of screen) change only what is seen and heard.
Drop a file on the program, or `encore-play <Pinball Dreams' folder> --replay <file>` (`--verify` for JSON), to play it
again. `tests/recordings/dreams` keeps eight games of a bot that presses keys at random (each table, 1993 and Deluxe rules,
some ending in a name for a best score), made with `ENCORE_WRITE_DREAMS=<folder>`; `kept_dreams_recordings_play_again_exactly`
plays them again and wants the same scores and end. They guard the engine against change; that it plays as PD.EXE does is the referee's.

Steel Wheel, Beat Box and Nightmare have ramps: the ball goes up and comes down where the maps' sensor lines say, and
is hidden under them on the way past below.

Two places where the rules are not PD.EXE's:

- after giving back the last locked ball PD.EXE still says one is locked (its list of locks ends
  in FFFFh, which it reads as a full one); here a real one is looked for
- the boosters' count adds nothing to the score in PD.EXE either (it lands past the score's
  twelve digits), and is left out

## The dot matrix

In play, and between games, the matrix shows what PD.EXE would: its routines for the display
(`pd:2c65`, `pd:2d49`, `pd:3962`) are in `PdRules`, which keeps the twenty characters the
program has on its own display, and `DreamsScreen` draws them, at the bottom or top, as PD.EXE's own letters. `pd:2a9e` draws a letter, whose index is its character
less 2fh, as sixteen segments: the groups of dots at `070c:1900` (a count, the bytes the group
takes, and that many offsets into video memory, 80 bytes to a row; four sets, one for each plane of the
card, so a byte's dot in plane p is the dot at 4 * byte + p), each lit or not by the letter's byte
for it (`070c:1ab8`, 0ffh lit, 0feh not). A letter is 16 dots across and 22 down
(`DreamsData::segments`). Turned on its side, the display is a grid of dots (the repo's 5 by 7
letters) instead, which is what the app's own board reads. So the messages scroll, flash and count up as they did, the hurry-up runs, and
after a while without score the table's own texts come round. The program's marks that the
letters have no shape for are left blank.

The bonus count, the best scores, the tilt and the quit question are `DreamsGame`'s, written as
the flow notes have them.

A message that flashes every frame does so here too, which at 60 frames a second is more
visible than on the original's screen.

## A new ball

As in PD.EXE (`ball_start`): the ball is put at its start in the plunger lane, and the new-ball
jingles play first, with the waits the flow notes give (45, 130 and 45 of PD.EXE's frames).

## Rumble

The controller's shaking (`Feel`, `core/Rumble.h`) is reported by the engine for Fantasies: its
bounce code sees bumpers and slings, its plunger sees the launch. Dreams tables skip that code, so
`PdPhysics::felt` reports the same from PD's own: a kicker that threw the ball (the first kind,
surface `1x`, is taken for the round bumpers and the second, `2x`, for the slings: not checked),
the plunger let go with the ball down the lane, and the nudge starting. `DreamsGame` passes them on. Flippers, drain and tilt were already reported.

## The sound

The module is `LEVEL1.MOD` or `LEVEL2.MOD`, and which of it is played for what is read from PD.EXE: the rules
leave their requests in its data, as the program's do, and `DreamsGame` takes one a frame. The
flow's own (a new game, a ball served, the bonus, the game over) are the program's jingle and
effect numbers, played from the table's module.

A table's effects are all played at the one period PD.EXE gives it (400 for Ignition, 390 for
Steel Wheel). PD.EXE's driver counts a
period in 3,600,000 beats a second, not the Amiga's 3,546,895, so the module and the effects
are played by that clock: a quarter of a semitone higher than a module player has them. The
sound has not been compared with the original running, nor has the matrix.

## The referee

    encore-oracle-dreams <PinballDreams dir> [seeds] [frames] [table: 1 to 4]

PD.EXE's frame of play (`pd:1476`) and ours are given the same ball, and the two data segments
must then be the same byte for byte (but where the program keeps a segment's address). The
routines that only draw or wait are made to return at once. Six seeds of 20000 frames take some
minutes, most of it the countdown, which stands for thousands of frames.

It also compares the twenty characters of the display, frame by frame, and the sound requests
made in each.

It then plays each seed again with the ball moving: from a ball let go anywhere, with keys
pressed at random, both run the ball, the nudge, the plunger and the rules, and the data and
the maps' segment must match after every frame.

It does not yet cover: a ball lost, the bonus count and the next player (`pd:15f4`); and a new
game's resets. `DreamsGame`'s flow is checked by its own tests (`test_dreams_game.cpp`: whole
games on all four tables, name entry, tilt, the Amiga modes) and not yet by the referee. Extending
the referee to the flow is still to do.

### A recorded game beside PD.EXE

    encore-oracle-dreams <PinballDreams dir> --replay [--all] <DREAMS-*.RPL> ...

A recording (see Recordings above) is run through our engine and PD.EXE together. It begins at the start: PD.EXE's own
attract state (`pd:01d1`) is given the start key at the frame the game's was, and ours is run to where its game begins (the
two are compared on frames and on the data, "A game chosen in the attract mode" in dreams-flow.md). The keys are put in PD.EXE's own
time first, by playing the game as it was played and noting the frame of PD.EXE's (`DreamsGame::pdFrames`) at which each
came; then the game is begun in both, and PD.EXE's state (`ds:8f5f`) decides what is run, as its main loop does: the
**serve** (state 3) and a **ball lost** (6) or a **tilt** (9) in one call of PD.EXE's with the waits counted, as the flow's
stages above are, and compared at their end; **play** (5) a frame at a time, compared after each (`pd:0682` against
`probeFrame`). What those stages do not compare (the record pointer, the sprites, the clock...) is made ours from PD.EXE's
after each stage. With `--all` ours takes PD.EXE's value for each byte that differs and goes on, as the table referee
does, and each place is said once, with the frame and the stage; the summary counts them by stage.

Only a game by the rules of the program being run is checked (Deluxe's with the GOG files, 1993's with the files of
the 1993 release), none on the Amiga's physics, and the game stops being followed where it is over or where the recording
ends (the names and the scores shown are the flow's). A key comes at the frame of PD.EXE's it had in the game as played
(the nudge a frame earlier, as it is the loop's last routine). In the serve PD.EXE is given the plunger, the nudge and the
flippers. The start stage's places are listed but do not fail the run (ours has already done the serve's own `pd:0fe0`).
The exit code is 1 if the serve, play, a ball lost or a tilt differs, and `tools/oracle/check-dreams-replays.sh <build>
<Deluxe folder> <1993 folder>` runs every kept recording against the right program, together. About two minutes a game.
What it has found is in the roadmap ("Referee the recorded Dreams games").

### The referee on Deluxe's `PD.EXE`

`encore-oracle-dreams <the DREAMS1 folder of the GOG disc>` runs Deluxe's own program (it knows it by
its size). Deluxe's data segment is `08bd`, so every address the referee uses is 1993's turned into
Deluxe's by the line-up (`deluxeDataAddress`, `deluxeCodeAddress` in `PdRules.cpp`); routines the
line-up cannot tell apart are named by hand in `codeAt`; a word of ours that is an address is taken
as equal to Deluxe's word if it is the same place. Deluxe has what 1993 hard-wires as settings: the
keys (a word for each, `9a9a` to `9aa0`; and the array they index is at `96bc`) and a ball speed
(`9a99`, which adds to gravity: 1 is normal). The referee sets both to what the keys and the normal
speed were in 1993. Set `ORACLE_SETUP=1` to see what two programs have after a table's set-up, and
`ORACLE_ALL=1` for every differing byte of the first frame that differs.

It found what Deluxe plays differently from 1993, which `PdMemory::deluxe` now carries to the rules
and the ball (each is behind that flag; 1993's own behaviour is as it was, checked against 1993's
program):

| what | 1993 | Deluxe |
| --- | --- | --- |
| fastest the ball goes (`pd:26b5`) | 4000 | 3200 |
| a flipper's speed up, a step; and its most | 8; -100 | 9; -115 |
| gravity on the ramps (`pd:217a`) | 17 | 16 |
| ramps' sprite flag (`pd:21a6`) | c0h | ffh |
| Beat Box: where the flippers are mirrored (`9c22`) | 127h | 128h |
| Ignition: the column the booster count ends at (`8e8a`) | 10 | 11 |
| a one-way line (`pd:2138`) | shut by the way the ball moves | by the angle of the line last hit (`pd:1dc1`) |
| the diagonal's second dot (`pd:23bf`) | always added (the error is zeroed just before, so its test never holds) | by the direction it has just made (`pd:204d`) |
| a map row's right half (`pd:1f28`) | starts at least one on | starts where the count says |
| the step's leftovers `9bf4`, `9bf5`, `9bf7` | kept | cleared at each frame (`pd:1176`) |
| a target's sound (`pd:30b5`) | when the ball is in its rectangle | when a target is hit |
| a new ball (`pd:2894`) | keeps the ball's things while a ball is locked | clears them |
| a locked ball given out (`pd:185a`) | held, pending | free, and the drained flag and second sound cleared |

With them the referee, run on Deluxe's `PD.EXE`, agrees on all four tables for 3 seeds of 5000
frames, both in its ball run (the ball, the nudge, the plunger and the rules, random keys, a ball
let go anywhere) and in its rules run (objects pushed at random, players changed, balls lost and
locked balls given back). The seeds that end early do so in Beat Box's prize wheel, which goes round
for ever in PD.EXE (and, in ours, ends: `PdRules::roulette`) if it is begun from a place not in its
list, and in one Nightmare handler (`pd:3c7b`, `3d46`) that `PdRules` does not have; neither is
reached in play. The rules run on Deluxe does not switch the level (Deluxe re-indexes the map, which
that run has not loaded; the ball run does). The 1993 program agrees on all four tables, with the
same two exceptions. The frame flow (ball lost, bonus count, next player) is still not covered.
Deluxe's ball speed (`9a99`, set by its front end; the options' BALL SPEED row, kept as the third
character of `amiga.txt`) adds to gravity at a game's start: 9 + 2 * (speed - 1). The referee agrees
with settings 2 and 3 (`ORACLE_SPEED`) as with 1; the range the front end allows is not known (its
labels are pictures), so the row offers 1 to 3, NORMAL, FAST and FASTER. It has no effect on 1993's
files or on the Amiga's physics.

Which rules a game plays by is the options' DREAMS RULES row (FROM FILES, 1993 or DELUXE; the fourth
character of `amiga.txt`), and BALL SPEED works with either, so any release's files can be played by
either set of rules, at either physics. The tables' pictures and maps are the same in both releases;
the table words that differ are set by the rules, not read from the files. The referee checks each
program with its own rules; a release's files with the other's rules are not checked against anything.

Two more things are seen and not used. The numbers `17h` against `29h` (`pd:14aa`, 1993's `pd:1429`)
are not a frame timer, as first thought: they are the limit of the table's scroll (`9bb0`), and Deluxe
has a second, shorter one for the screen mode its front end passes in `9aa2` (2). And Deluxe's waits
after the serve are 105 and 180 frames against 45 and 130.

How fast Deluxe plays: its frame wait (`pd:4a55`) is either the screen's retrace, as 1993's, or a
tick from the sound driver (`int 66h`, function 4), whose own set-up (`NOSOUND.SDR`, read by hand)
calibrates the timer chip's divisor against the retrace, so that the tick is the screen's refresh.
A frame is still three steps of the ball (`pd:1187`), so Deluxe plays at the refresh of mode 13h,
70 Hz, 210 steps a second, as `DreamsGame` does. The front end's `TIMER.BIN` is a separate speed test
(a count of a loop against the timer, sorted into five classes), whose class the game takes in its
settings; nothing of the rules reads it in the code compared above. Read, not run.

## Pinball Dreams Deluxe (GOG): what a port would take (the spike, before it was done; see "How Deluxe plays" at the end)

A look, with nothing ported yet. GOG's *Pinball Dreams Deluxe* disc holds `DREAMS1/` (Pinball
Dreams), `DREAMS2/` (Pinball Dreams 2) and `DELUXE/` (the front end: `DDPCMAIN.EXE`, `DDPCINTR.EXE`,
the `.FLI` animations, the `.SDR` sound drivers).

**What is the same as 1993.** `FLIPPERS.SPR`, all of `TABLE2M.*` and all of `TBLDET*` are the same
bytes. `LEVEL1.MOD` to `LEVEL4.MOD` differ slightly (two of them are the same length). The
colours' segment of `PD.EXE` (13520 bytes, 1993's `070c`) is in the Deluxe program whole.

**What is not.** `PD.EXE` is 77 KB against 519 KB: most of the 1993 image is buffers that start
as nought (a 196 KB one, four of 64 KB, the maps' 28 KB), which Deluxe sets aside at run time, and
the rest has been rebuilt. It has one code segment (22 KB) where 1993 has two (29 KB and 14 KB).
The sound drivers, the jingles and the front end are separate files now, so the 1993 sound
segment (`1c0d`, which `DreamsData` reads the effect, jingle and tune lists from) has no
counterpart in it that could be found by its contents, and neither does the ball's picture
(`0x12724` of the 1993 image).

**How far the programs line up.** `re/align.py` lines up 5810 of the 11384 instructions of
1993's main code segment with Deluxe's: the table-playing code is in both, the front end and the
drivers 1993 carried are not. The data segments (1993 `0a59`, 40816 bytes; Deluxe `08bd`, 39600)
share 31752 bytes in 496 stretches; the rest are mostly words that hold addresses of the data and
of routines, which the rebuild moved. That matters, because `PdRules` and `PdPhysics` read that
data as the program's memory and know its routines by their 1993 addresses.

**A try at moving the data back to 1993's layout** (as `IntroDeluxe.inc` does for Fantasies'
menu): laying the shared stretches where 1993 has them and mending every word the line-up of the
code explains puts back all but 4697 bytes of the 40816 (about 1000 stretches, many of them one
byte: the half of a word). So the data does not move as a few blocks; each pointer in it has to
be placed.

**The way to do it**, as for Fantasies Deluxe: a map of every address `PdRules`, `PdPhysics` and
`DreamsData` use (about 540 constants), made from the line-up of the code and checked with
`tools/oracle/dreams.cpp`, with the leaks of untranslated addresses found by running the same
recorded game on both builds side by side (`kept_recordings_play_again_exactly` has the method).
The sound lists and the ball would be found in the Deluxe program by structure, not by contents.
It is a job of the size of the Fantasies one; the first piece worth doing is the tracer for
Dreams, for which there are now recordings (above) to compare with.

### How Deluxe plays

Done: see "How Dreams Deluxe plays" in `game-files.md`. `re/genpd.py` takes the variables the code
line-up (`re/align.py`) says moved as marks, keeps the ones that stay in order, lines up the bytes
between two marks at the shifts the marks allow (what looks alike matches a record off otherwise),
and reads the words that hold addresses as 1993's. It writes `PdDeluxe.inc`; `legacyPdExe` and
`PdMemory::load` (`PdRules.cpp`) lay Deluxe's data out as 1993's. With it the four tables serve,
play and end games, and the games score as 1993's do on the same seeds. What is Deluxe's own and
not read: its text strings, the launcher's paths and the front end's tables.

Not found in Deluxe: the list of the demo's and the high-score table's tunes, and the period the
effects are played at (1993's are used). Comparing Deluxe's `LEVEL1..4.MOD` with 1993's shows why
that is safe. The song lists are the same but for position 0, which Deluxe gives to a new pattern
(the old first song moves to the end of the list); no kept tune number is 0, so every one still
names the same song. All 31 samples of each file are byte-identical, and the only difference in
their headers is a loop length of 1 against 0 (both mean no loop), so the period that pitches an
effect for 1993's sample pitches Deluxe's the same. This is a comparison of the data, not a run of
Deluxe's own program (`tools/oracle` stops at the launcher's new services), so what Deluxe really
plays is still unchecked.