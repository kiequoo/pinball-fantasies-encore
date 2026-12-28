# Pinball Dreams on this engine

Pinball Dreams' tables, as far as they have got: Ignition, Steel Wheel, Beat Box and Nightmare, on a page of their own
in the menu. The
game files are the player's own (1993 DOS release, `PD.EXE` and its data); none are here.
For porting another table, see `dreams-porting.md`.

In the same spirit as Fantasies (`own-engine.md`): what a table does is rewritten by hand,
reading its lists from the player's own program, and a referee compares it with the original.
What the two games have in common is the engine's: players, high scores, the dot matrix, lamps,
sound and pause. A game's own rules and the way its ball moves are its own.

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
  in the 64-row strip above the table; `TableScreen.cpp` hides it there (`!(waiting && dreams_)`).
- The scripts are not in the repository: they live in the maker's own folder, and the artwork is
  the product.

## The physics

The Dreams tables' ball is Pinball Dreams' own (`PdPhysics`), not this engine's Fantasies
physics: the movement, the flippers, the bounce, gravity, the nudge and the plunger are PD.EXE's,
checked by the referee. `DreamsTable` runs it in the place of the engine's moves of the ball
(`Engine::ownPhysics`), at the program's 210 steps a second (three or four to a frame here), and
copies out where the ball and flippers are for the engine to draw. The rules run with it, at the
program's seventy frames a second. A nudge too many tilts by PD.EXE's count; what a tilt then
does is the engine's.

Fantasies physics is not offered for these tables: the walls, gates and helps it needed were
taken out.

### How PD.EXE moves the ball

(Names for the places are in `re/symbols/pd.txt`.)

- A frame is three steps (`pd:1115`, `2276`). A place is 24 bits, in 1024ths of a dot.
- Each step sweeps the flippers to their new pictures, pushing the ball out (`pd:1e15`), then
  walks the ball a dot at a time towards where its speed takes it (`pd:1f6b`).
- A dot is tried against the flippers' shapes, then the collision map (`pd:1f00`). The map's dots
  carry a surface and an angle. The program keeps a row index at the start of the maps' segment
  (`1450`), made again when the ball changes level (`pd:1dda`); the lower map is at `0800` in it,
  the upper at `4680`.
- A dot of kind `f` is a one-way line or a numbered line: gravity (`fc` 17, `fb` 9), up (`fe`) or
  down (`fd`) a level, or an event for the rules (`pd:212a`, `2176`).
- Every surface answers by the same routine (`pd:243d`) with five numbers of its own (from
  `804b`): grip, give, damping, the softest touch and the shallowest slant that bounce. Kickers
  add their kick, flippers their own speed, the nudge its push. Speeds are kept within 4000.
- Flippers gain 8 a step up to 100 and fall back by 6 (`pd:2842`); gravity is added each step.
- The nudge pushes for 4 frames, back for 2, and more than three in 70 frames tilts
  (`pd:11d3`). The plunger draws 32 steps and throws 128 times that (`pd:131e`).

The `pddnative` recompilation was read as a guide. Its build differs: gravity, the top speed and
the flippers' speeds are not the same numbers.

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
| `src/engine/dreams/DreamsTable` | Party Land's class with its rules taken out and those put in |
| `tools/oracle/dreams.cpp` | the referee for the rules and the ball |

A table scores and lights its lamps, and a game runs to its end: serving, drains, the bonus
count, players and best scores are Party Land's own code, and so is the score on the display.
The rules and the ball share PD.EXE's data, as in the program; what
the rules score is added to the engine's score. At each new ball the targets, lamps and objects are
put right as PD.EXE does it; a locked ball brings a new one to the plunger and comes back in
place of the next to drain; a held bonus is counted twice; an extra ball is played.

With Pinball Dreams' folder (`DREAMS`) beside `FANTASY`, the menu has a page of its own for
it, reached from the banners with the left and right arrows: two banners to a page as the four tables
have, Pinball Dreams' own, from `PDTIT.VGA`, the screen its tables are chosen on. Two more
make a second page: space turns to it, and a controller's cursor goes on to it past the second
banner. On the tall screens (full, tall) all four are shown at once. F1 to F4 play Ignition to
Nightmare, wherever they are, as they do the four on the first page; enter or a controller's button
plays the one the cursor is on. The banners' HD pictures are `dream1.png` to `dream4.png`, made by
`tools/dreams_ai_banner.py` (see the README), with the key's label (F1 to F4) drawn on each. While Dreams' page is up the side panel is `dreams_left.png`: the menu's panel with Pinball Dreams' own logo (`PINBALL.VGA`, upscaled by hand and cut out by colour) in place of Fantasies'. The round of pages (best scores, credits) ends with Dreams' banners. Best scores are kept in `TABLE5.HI` (Ignition), `TABLE6.HI` (Steel Wheel), `TABLE7.HI`
(Beat Box) and `TABLE8.HI` (Nightmare). No recording of any is kept or sent.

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
program has on its own display, and `DreamsTable` writes them in Fantasies' letters over whatever
the engine drew. So the messages scroll, flash and count up as they did, the hurry-up runs, and
after a while without score the table's own texts come round. The program's marks that the
letters have no shape for are left blank.

The bonus count, the match, the best scores, the tilt and the quit question are the engine's,
in its own words but for a lost ball's, which says "BALL LOST".

A message that flashes every frame does so here too, which at 60 frames a second is more
visible than on the original's screen.

## A new ball

As in PD.EXE (the recomp's `ball_start`): the ball is put at its start, in the plunger lane, but
is not drawn until the wait for it is over. The engine's own serve parks a ball at Party Land's
spot, which only Party Land's artwork covers, so `DreamsTable` overrides `parkBall`,
`releaseBall` and `ballUnseen`. The length of the wait is the engine's, not PD.EXE's.

## Rumble

The controller's shaking (`Feel`, `core/Rumble.h`) is reported by the engine for Fantasies: its
bounce code sees bumpers and slings, its plunger sees the launch. Dreams tables skip that code, so
`PdPhysics::felt` reports the same from PD's own: a kicker that threw the ball (the first kind,
surface `1x`, is taken for the round bumpers and the second, `2x`, for the slings: not checked),
the plunger let go with the ball down the lane, and the nudge starting. `DreamsTable::ballTime`
passes them on. Flippers, drain and tilt were already reported.

## The sound

The module is `LEVEL1.MOD` or `LEVEL2.MOD`, and which of it is played for what is read from PD.EXE: the rules
leave their requests in its data, as the program's do, and `DreamsTable` takes one a frame. What
the engine itself asks for (a new game, a ball served, the bonus, the game over) is Party
Land's places and samples, which `ForeignModule` (`engine/game/TableMusic.h`) turns into
the table's; its effects for things Dreams has none of are not played.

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
game's resets.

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
Dreams, since there are no recordings of Dreams games kept yet to compare with.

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